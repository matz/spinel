#include "analyze_internal.h"
#include "value_pos.h"
#include "value_origin.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "repr.h"
#include "holder.h"
#include "builtin_names.h"
#include "implicit_calls.h"
#include "sp_strtab.h"
static int any_method_named(Compiler *c, const char *name);
#include <prism/pack.h>
#include <stdint.h>
#include <limits.h>

/* Per-iteration memo for the (cid, ivname) full-table-scan narrow helpers
   below. Each is O(nodes); they are queried once per `@ivar[i]` expression,
   so on a large input (the self-compile) the naive form is O(nodes^2). The
   result is stable within one fixpoint iteration, so a generation-stamped
   direct-mapped cache collapses the repeats to O(nodes) per (cid, ivar).
   The generation is bumped once per fixpoint iteration (sp_narrow_memo_bump),
   so a stale entry can only survive within an iteration the fixpoint will
   re-run anyway. */
/* Receiver node whose type the boxed-hash face re-inference pretends is the
   general boxed-key/value hash (see infer_call's last resort). -1 when idle;
   set for the duration of one nested infer_call only. */
/* The type a READ of ivar slot `iv` yields. A shared-mutable string slot
   stores an sp_String handle but reads as a plain String (the read copies),
   so every reader -- attr_reader, a `def m = @x` shim, instance_variable_get
   -- reports the value form, exactly as a direct ivar read does. */
/* Does class k, or a class below it, hold a slot for ivar nm? (a subclass
   writing it gives the inherited method's read a value) */
static int infer_ivar_slot_below(Compiler *c, int k, const char *nm) {
  for (int j = 0; nm && j < c->nclasses; j++)
    if ((j == k || is_descendant(c, j, k)) && comp_ivar_index(&c->classes[j], nm) >= 0) return 1;
  return 0;
}

TyKind ivar_value_ty(ClassInfo *ci, int iv) {
  if (iv < 0 || iv >= ci->nivars) return TY_UNKNOWN;
  return ci->ivar_types[iv];
}

/* Codegen unboxes a poly receiver to one concrete kind before re-entering the
   typed emitter (the face table in types.h), and needs the inference to
   answer the same way for the duration -- poking the node's cached type does
   not survive, because anything under the re-emission that asks re-establishes
   it (under a safe-navigation guard the re-emission asks again, and the typed
   emitters then decline the very call they were re-entered to serve). One
   node at a time; -1 clears the pin. */
/* inference's own face pins (the face loop in infer_call), innermost last */
/* Does any program class define a <=> whose answer is typed Bignum? */
static int an_some_cmp_answers_bigint(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++) {
    int mi = comp_name_responder(c, k, "<=>", 0);
    if (mi >= 0 && c->scopes[mi].ret == TY_BIGINT) return 1;
  }
  return 0;
}
static struct { int node; TyKind kind; int soft; } an_pin[16];
static int an_npin;
static void bomemo_new_gen(void);
void an_face_push(int node, TyKind kind) {
  if (an_npin >= 16) { fprintf(stderr, "spinel: internal error: face pins nested too deep\n"); exit(1); }
  /* A nested builtin query can try several faces at the same depth.
     Reuse its argument answers only while the pins stay the same. */
  if (an_builtin_only_p()) bomemo_new_gen();
  an_pin[an_npin].node = node; an_pin[an_npin].kind = kind; an_pin[an_npin].soft = 0; an_npin++;
}
/* A pin that retypes its node and is no face: a Range subclass instance read
   as its Range, boxed. The call is inferred as any call on a boxed value is,
   its own faces included, which a face pin would close (face_active). */
void an_retype_push(int node, TyKind kind) {
  an_face_push(node, kind);
  an_pin[an_npin - 1].soft = 1;
}
void an_face_pop(void) {
  if (an_npin == 0) return;
  an_npin--;
  if (an_builtin_only_p()) bomemo_new_gen();
}
/* node is pinned anywhere in the inference's own stack */
int an_face_pinned(int node) {
  for (int i = 0; i < an_npin; i++) if (an_pin[i].node == node) return 1;
  return 0;
}
TyKind face_of(int node) {
  int fn; TyKind fk;
  /* An inference pin is newer than any codegen face: the emitter opens its
     faces before it asks the inference. Inside the block of an iterator on
     an Array subclass instance, an inference of another read of that
     instance pins its own receiver, and the pin answers for it. */
  /* Every pin on the stack answers, innermost first: an Array method on an
     Array subclass instance given another instance pins both its receiver
     and the argument, each one node. */
  for (int i = an_npin - 1; i >= 0; i--) if (an_pin[i].node == node) return an_pin[i].kind;
  if (view_face_top(&fn, &fk)) return fn == node ? fk : TY_UNKNOWN;
  return TY_UNKNOWN;
}
int face_active(void) {
  int fn; TyKind fk;
  if (view_face_top(&fn, &fk) && !view_face_top_is_retype()) return 1;
  for (int i = 0; i < an_npin; i++) if (!an_pin[i].soft) return 1;
  return 0;
}

/* What a receiver answers universally, as a RAW C scalar, with the type it
   answers. ONE table: the inference below reads it, and so does the
   implicit-self redirect in analyze.c, through an_poly_raw_argc. A second
   hand-kept copy of "what an object answers" goes stale -- the safe-navigation
   emitter carried one and it did (#4070 follow-up: `begin`, `end`, `count` and
   `bytes` missing, `infinite?` with the wrong type), and the redirect's own
   short list did too (#4387). Integer parts retain their rows for the redirect,
   but now answer boxed values to preserve Bigints. */
const struct an_poly_raw_row AN_POLY_RAW[] = {
      { "frozen?", 0, TY_BOOL }, { "nil?", 0, TY_BOOL }, { "zero?", 0, TY_BOOL },
      { "positive?", 0, TY_BOOL }, { "negative?", 0, TY_BOOL },
      { "even?", 0, TY_BOOL }, { "odd?", 0, TY_BOOL }, { "nan?", 0, TY_BOOL },
      { "finite?", 0, TY_BOOL }, { "integer?", 0, TY_BOOL }, { "empty?", 0, TY_BOOL },
      { "eql?", 1, TY_BOOL }, { "equal?", 1, TY_BOOL }, { "instance_of?", 1, TY_BOOL },
      { "bytesize", 0, TY_INT }, { "ord", 0, TY_POLY }, { "bit_length", 0, TY_INT },
      /* Integer parts can themselves be boxed Bigints. */
      { "numerator", 0, TY_POLY }, { "denominator", 0, TY_POLY },
      { "to_i", 0, TY_INT }, { "hash", 0, TY_INT }, { "object_id", 0, TY_INT },
      { "begin", 0, TY_POLY }, { "end", 0, TY_POLY }, { "count", 0, TY_INT },   /* a Range's bound: Integer, Float or nil */
      { "to_f", 0, TY_FLOAT }, { "to_r", 0, TY_POLY }, { "to_c", 0, TY_COMPLEX },   /* to_r: a big Rational too */
      { "class", 0, TY_CLASS }, { "bytes", 0, TY_INT_ARRAY },
      { NULL, 0, TY_UNKNOWN } };

/* The argument count the universal table answers `name` with, or -1 when the
   table does not carry it. */
int an_poly_raw_argc(const char *name) {
  for (int q = 0; AN_POLY_RAW[q].n; q++)
    if (sp_streq(name, AN_POLY_RAW[q].n)) return AN_POLY_RAW[q].ac;
  return -1;
}


/* Per-tree memo for infer_type. The arms of infer_call_inner each re-ask the
   receiver's type, and the receiver of a call is often a call itself: on a
   left-leaning chain (`R0 | R1 | ... | R16`, the OR-of-flags idiom) every
   level multiplied the levels below it and one statement took time
   exponential in the chain's length (#4467). Within ONE top-level infer_type
   tree the answer for a node cannot move -- the tables it is derived from
   only change between trees -- so a generation stamped at each depth-0 entry
   collapses the repeats to one compute per node, and the fixpoint's
   re-inference across trees is untouched because every top-level call opens
   a fresh generation.
   The transient modes are the exception: a pinned face (face_of), the
   builtin-only re-derivation (an_builtin_only), an instance_eval rebind
   (an_ie_class_id) and a `then`-block param pin (g_infer_blv_pin) make the
   SAME node answer differently for their duration, so while any is active
   the memo is neither consulted nor fed.
   An answer can also outlive its tree (#8852): a pass that asks each node of
   a chain re-inferred the chain below it every time, n^2/2 inferences a
   pass. An earlier tree's answer is the one a fresh tree would give while no
   table it was derived from has changed since that tree began. The setters
   of those tables count every change (comp_ty_edits, NodeTable.edits), and
   each marks the owner of the slot it wrote (compiler.h, comp_touch_*); an
   inference records the owners it reads (ImemoDeps, below), and its answer
   is kept while none of them has moved since it began -- a fixpoint's round
   writes thousands of slots, nearly all of them far from any one answer, and
   under the one count every write ended every answer. Each pass and phase
   the analysis runs by name (AN_PASS, AN_PHASE) begins and ends with the
   program's version moved (infer_memo_boundary), so what came before it is
   never in doubt, only its own writes between two of its queries, and those
   go through the setters. SPINEL_IMEMO=tree keeps an answer for its own
   tree only, as before, and SPINEL_IMEMO=shadow computes each kept one
   afresh and reports where it would have differed (`make imemo-shadow-test`). */
static unsigned g_imemo_gen = 0;
static unsigned g_imemo_clean = 1;
static unsigned long g_imemo_edits = 0;
static unsigned *g_imemo_stamp = NULL;
static TyKind *g_imemo_val = NULL;
static int g_imemo_cap = 0;
/* An answer that hit a recursion guard depends on the active query stack. */
static unsigned long g_imemo_recursion_cuts;
void infer_memo_recursion_cut(void) { g_imemo_recursion_cuts++; }
/* The owners each answer read (compiler.h, comp_touch_*): per node, the edit
   count its inference began at and up to IMEMO_DEPS owners -- a scope by
   its index, a class as -(index + 2), the program as -1; more than fit, or
   a reader that reaches every owner, is the program (n = -1). An answer
   stands while no owner it read has a version past its edit count; one that
   read the program stands while nothing was written at all. The owners are
   noted by the lookups that reach a slot (imemo_dep_*), into the record of
   the inference open now (a stack by depth); a nested answer's owners join
   its asker's, kept or computed. */
#define IMEMO_DEPS IMEMO_DEPS_MAX
#define IMEMO_REC_MAX 4096   /* (an inference this deep is a chain of that many links) */
typedef struct { unsigned long at; int n; int dep[IMEMO_DEPS]; } ImemoDeps;
static ImemoDeps *g_imemo_deps = NULL;
typedef struct { int n; int dep[IMEMO_DEPS]; } ImemoRec;
static ImemoRec g_imemo_rec[IMEMO_REC_MAX];
static int g_imemo_rec_n;
int imemo_dep_on;
/* A step's record (imemo_step_open) holds up to IMEMO_STEP_DEPS owners: a
   method's whole derivation reads more than one answer does. Past the
   record's own IMEMO_DEPS they go on in g_step_more. */
static ImemoRec *g_step_rec;
static int g_step_more[IMEMO_STEP_DEPS - IMEMO_DEPS], g_step_more_n;
static void imemo_rec_add(ImemoRec *r, int key) {
  if (r->n < 0) return;
  if (key == -1) { r->n = -1; return; }
  for (int i = 0; i < r->n; i++) if (r->dep[i] == key) return;
  if (r->n == IMEMO_DEPS) {
    if (r != g_step_rec) { r->n = -1; return; }
    for (int i = 0; i < g_step_more_n; i++) if (g_step_more[i] == key) return;
    if (g_step_more_n == IMEMO_STEP_DEPS - IMEMO_DEPS) { r->n = -1; return; }
    g_step_more[g_step_more_n++] = key;
    return;
  }
  r->dep[r->n++] = key;
}
void imemo_dep_scope(int idx) { if (g_imemo_rec_n > 0) imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], idx < 0 ? -1 : idx); }
void imemo_dep_class(int idx) { if (g_imemo_rec_n > 0) imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], idx < 0 ? -1 : -(idx + 2)); }
void imemo_dep_global(void) { if (g_imemo_rec_n > 0) g_imemo_rec[g_imemo_rec_n - 1].n = -1; }
/* The shape owner: its version moves when the stamps the candidate memos
   keep (comp_poly_candidates) move, looked at when an answer is checked */
#define IMEMO_KEY_STRUCT INT_MAX
static Compiler *g_imemo_c;
static unsigned long g_struct_ver;
static struct { unsigned sm, tgen, vgen; int nscopes, nclasses; } g_struct_st;
static unsigned long imemo_struct_ver(void) {
  Compiler *c = g_imemo_c;
  if (c && (g_struct_st.sm != comp_scope_index_gen() || g_struct_st.tgen != comp_table_gen || g_struct_st.vgen != comp_vis_gen ||
            g_struct_st.nscopes != c->nscopes || g_struct_st.nclasses != c->nclasses)) {
    g_struct_st.sm = comp_scope_index_gen(); g_struct_st.tgen = comp_table_gen; g_struct_st.vgen = comp_vis_gen;
    g_struct_st.nscopes = c->nscopes; g_struct_st.nclasses = c->nclasses;
    g_struct_ver = ++comp_ty_edits;
  }
  return g_struct_ver;
}
void imemo_dep_struct(void) { if (g_imemo_rec_n > 0) { imemo_struct_ver(); imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], IMEMO_KEY_STRUCT); } }
/* (a key apart from IMEMO_KEY_STRUCT: scope_edit_gen moving there would drop the class-method answers too) */
#define IMEMO_KEY_SCOPES (INT_MAX - 1)
static unsigned long g_scopes_ver;
static struct { unsigned sm, edit; int nscopes; } g_scopes_st;
static unsigned long imemo_scopes_ver(void) {
  Compiler *c = g_imemo_c;
  if (c && (g_scopes_st.sm != comp_scope_index_gen() || g_scopes_st.edit != c->scope_edit_gen ||
            g_scopes_st.nscopes != c->nscopes)) {
    g_scopes_st.sm = comp_scope_index_gen(); g_scopes_st.edit = c->scope_edit_gen;
    g_scopes_st.nscopes = c->nscopes;
    g_scopes_ver = ++comp_ty_edits;
  }
  return g_scopes_ver;
}
void imemo_dep_scopes(void) { if (g_imemo_rec_n > 0) { imemo_scopes_ver(); imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], IMEMO_KEY_SCOPES); } }
/* Moves with every real node-table edit, wherever it lands: an answer that reads the whole program's call
   sites (a yield's value) cannot name the scopes a later edit adds a site to. */
#define IMEMO_KEY_EDITS (INT_MAX - 2)
static unsigned long g_imemo_edit_ver;
void imemo_dep_edits(void) { if (g_imemo_rec_n > 0) imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], IMEMO_KEY_EDITS); }
/* (group keys count down from below IMEMO_KEY_EDITS: no scope index reaches INT_MAX / 2) */
#define IMEMO_KEY_GROUP_TOP (INT_MAX - 3)
#define IMEMO_KEY_GROUP_MIN (INT_MAX / 2)
/* (a group is a candidate list's (comp_pc_group_ver), or a list of scopes
   of its own: g_grp_sc[i], g_grp_scn[i] where g_grp[i] is NULL) */
static const void **g_grp; static int **g_grp_sc, *g_grp_scn; static int g_grp_n, g_grp_cap, g_grp_sc_cap;
static int imemo_group_add(const void *ent, int *sc, int scn) {
  if (g_grp_n >= IMEMO_KEY_GROUP_TOP - IMEMO_KEY_GROUP_MIN) { free(sc); return -1; }
  SP_VEC_ENSURE(g_grp, g_grp_cap, g_grp_n + 1, 256);
  if (g_grp_sc_cap < g_grp_cap) {
    g_grp_sc = sp_xrealloc(g_grp_sc, sizeof *g_grp_sc * (size_t)g_grp_cap);
    g_grp_scn = sp_xrealloc(g_grp_scn, sizeof *g_grp_scn * (size_t)g_grp_cap);
    for (int i = g_grp_sc_cap; i < g_grp_cap; i++) { g_grp_sc[i] = NULL; g_grp_scn[i] = 0; }
    g_grp_sc_cap = g_grp_cap;
  }
  g_grp[g_grp_n] = ent;
  free(g_grp_sc[g_grp_n]);
  g_grp_sc[g_grp_n] = sc; g_grp_scn[g_grp_n] = scn;
  return IMEMO_KEY_GROUP_TOP - g_grp_n++;
}
int imemo_group_key(const void *ent) { return imemo_group_add(ent, NULL, 0); }
/* See compiler.h. */
int imemo_group_key_scopes(const int *sc, int n, int stride) {
  int *v = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  for (int i = 0; i < n; i++) v[i] = sc[(size_t)i * (size_t)stride];
  return imemo_group_add(NULL, v, n);
}
static unsigned long imemo_group_ver(int i) {
  if (g_grp[i]) return comp_pc_group_ver(g_grp[i]);
  unsigned long v = 0;
  for (int k = 0; k < g_grp_scn[i]; k++) {
    int s = g_grp_sc[i][k];
    unsigned long w = s >= 0 && s < comp_scope_ver_cap ? comp_scope_ver[s] : comp_global_ver;
    if (w > v) v = w;
  }
  return v;
}
void imemo_group_reset(void) { g_grp_n = 0; }
void imemo_dep_group(int key) { if (g_imemo_rec_n > 0) { imemo_struct_ver(); imemo_rec_add(&g_imemo_rec[g_imemo_rec_n - 1], key); } }
static unsigned long imemo_owner_ver(int key) {
  if (key == IMEMO_KEY_STRUCT) return imemo_struct_ver();
  if (key == IMEMO_KEY_SCOPES) return imemo_scopes_ver();
  if (key == IMEMO_KEY_EDITS) return g_imemo_edit_ver;
  if (key >= IMEMO_KEY_GROUP_MIN) {
    int i = IMEMO_KEY_GROUP_TOP - key;
    if (i >= g_grp_n) return ULONG_MAX;
    unsigned long v = imemo_struct_ver(), m = imemo_group_ver(i);
    return v > m ? v : m;
  }
  if (key == -1) return comp_global_ver;
  if (key >= 0) return key < comp_scope_ver_cap ? comp_scope_ver[key] : comp_global_ver;
  int k = -(key + 2);
  return k < comp_class_ver_cap ? comp_class_ver[k] : comp_global_ver;
}
/* does node id's kept answer still stand? */
static int imemo_deps_hold(int id) {
  const ImemoDeps *d = &g_imemo_deps[id];
  if (d->n < 0) return comp_ty_edits <= d->at;
  /* (a probe that took a call's block off and put it back moved the program's version, a transient move: an answer
     from before it stands again after it, but not inside it, and one made inside it is kept for no later tree) */
  if ((g_nt_probe_depth > 0 ? comp_global_ver : g_cver.global_real_ver) > d->at) return 0;
  for (int i = 0; i < d->n; i++)
    if (imemo_owner_ver(d->dep[i]) > d->at) return 0;
  return 1;
}
int imemo_owners_stand(const int *dep, int n, unsigned long at) {
  if (n < 0) return comp_ty_edits <= at;
  if (g_cver.global_real_ver > at) return 0;
  for (int i = 0; i < n; i++)
    if (imemo_owner_ver(dep[i]) > at) return 0;
  return 1;
}
int imemo_step_open(int scope) {
  if (g_imemo_rec_n >= IMEMO_REC_MAX || g_step_rec) return -1;
  int i = g_imemo_rec_n++;
  g_imemo_rec[i].n = 0;
  g_step_rec = &g_imemo_rec[i]; g_step_more_n = 0;
  imemo_dep_on = 1;
  imemo_rec_add(&g_imemo_rec[i], scope);
  return i;
}
int imemo_step_close(int rec, int *dep) {
  if (rec < 0) return -1;
  ImemoRec r = g_imemo_rec[rec];
  int n = r.n < 0 ? -1 : r.n + g_step_more_n;
  if (n > 0) {
    memcpy(dep, r.dep, sizeof(int) * (size_t)r.n);
    memcpy(dep + r.n, g_step_more, sizeof(int) * (size_t)g_step_more_n);
  }
  g_step_rec = NULL; g_step_more_n = 0;
  g_imemo_rec_n = rec;
  imemo_dep_on = g_imemo_rec_n > 0;
  if (g_imemo_rec_n > 0) {
    ImemoRec *up = &g_imemo_rec[g_imemo_rec_n - 1];
    if (n < 0) up->n = -1; else for (int i = 0; i < n; i++) imemo_rec_add(up, dep[i]);
  }
  return n;
}
/* See compiler.h. */
int imemo_sub_open(void) {
  if (g_imemo_rec_n >= IMEMO_REC_MAX) return -1;
  int i = g_imemo_rec_n++;
  g_imemo_rec[i].n = 0;
  imemo_dep_on = 1;
  return i;
}
/* See compiler.h. */
int imemo_sub_close(int rec, int *dep) {
  if (rec < 0) { imemo_deps_join(NULL, -1); return -1; }
  ImemoRec r = g_imemo_rec[rec];
  g_imemo_rec_n = rec;
  imemo_dep_on = g_imemo_rec_n > 0;
  if (r.n > 0) memcpy(dep, r.dep, sizeof(int) * (size_t)r.n);
  imemo_deps_join(r.dep, r.n);
  return r.n;
}
/* See compiler.h. */
void imemo_deps_join(const int *dep, int n) {
  if (g_imemo_rec_n <= 0) return;
  ImemoRec *up = &g_imemo_rec[g_imemo_rec_n - 1];
  if (n < 0) up->n = -1; else for (int i = 0; i < n; i++) imemo_rec_add(up, dep[i]);
}
/* node id's owners join the inference open now */
static void imemo_rec_merge(int id) {
  if (g_imemo_rec_n <= 0) return;
  ImemoRec *r = &g_imemo_rec[g_imemo_rec_n - 1];
  const ImemoDeps *d = &g_imemo_deps[id];
  if (d->n < 0) { r->n = -1; return; }
  for (int i = 0; i < d->n; i++) imemo_rec_add(r, d->dep[i]);
}
/* The builtin-only answers (an_builtin_answer) keep no entry in the memo
   above, so a subtree under a call whose builtin answer is asked was
   inferred again by every asker at every level, exponential in its depth
   (an operator's nested argument beside a program's own operator). This
   memo holds them for one outermost an_builtin_answer, keyed by the
   receiver it pins, while no table changes. */
static unsigned g_bomemo_gen = 1;
static unsigned long g_bomemo_edits;
static unsigned *g_bomemo_stamp;
static int *g_bomemo_recv;
static TyKind *g_bomemo_val;
static ImemoDeps *g_bomemo_deps;
static int g_bomemo_cap;
static void bomemo_new_gen(void) {
  if (++g_bomemo_gen == 0) {
    if (g_bomemo_stamp) memset(g_bomemo_stamp, 0, sizeof(unsigned) * (size_t)g_bomemo_cap);
    g_bomemo_gen = 1;
  }
}
static int bomemo_grow(int id, int count) {
  if (id < g_bomemo_cap) return 1;
  int ncap = count > id + 1 ? count : id + 1;
  unsigned *ns = realloc(g_bomemo_stamp, sizeof(unsigned) * (size_t)ncap);
  if (ns) g_bomemo_stamp = ns;
  int *nr = realloc(g_bomemo_recv, sizeof(int) * (size_t)ncap);
  if (nr) g_bomemo_recv = nr;
  TyKind *nv = realloc(g_bomemo_val, sizeof(TyKind) * (size_t)ncap);
  if (nv) g_bomemo_val = nv;
  ImemoDeps *nd = realloc(g_bomemo_deps, sizeof(ImemoDeps) * (size_t)ncap);
  if (nd) g_bomemo_deps = nd;
  if (!ns || !nr || !nv || !nd) return 0;
  memset(g_bomemo_stamp + g_bomemo_cap, 0, sizeof(unsigned) * (size_t)(ncap - g_bomemo_cap));
  g_bomemo_cap = ncap;
  return 1;
}
enum { IMEMO_TREE, IMEMO_ROUND, IMEMO_SHADOW };
static int g_imemo_mode = -1;
static unsigned long g_imemo_shadow_hits, g_imemo_shadow_bad;
static void imemo_shadow_report(void) {
  fprintf(stderr, "imemo-shadow: %lu kept answers, %lu differ\n", g_imemo_shadow_hits, g_imemo_shadow_bad);
}
/* A pass boundary: once the memo was emptied here, so that what came before
   a pass was never in doubt. The owners carry that now -- every write a pass
   makes, to a slot or to a fact inference reads, moves one -- so an answer
   crosses the boundary while its owners stand; the count still moves for the
   memos keyed on it. */
void infer_memo_boundary(void) {
  comp_ty_edits++;
}
/* Drop the kept answers derived at edit count `at` or later: read off a
   state a pass then put back (infer_write_types' reset locals), which the
   owners' versions, put back with it, no longer tell apart. */
static void table_lv_forget_since(unsigned long at);
void infer_memo_forget_since(unsigned long at) {
  for (int id = 0; id < g_imemo_cap; id++)
    if (g_imemo_stamp[id] && g_imemo_deps[id].at >= at) g_imemo_stamp[id] = 0;
  table_lv_forget_since(at);
}
static void imemo_mode_init(void) {
  const char *m = getenv("SPINEL_IMEMO");
  g_imemo_mode = !m ? IMEMO_ROUND : sp_streq(m, "tree") ? IMEMO_TREE :
                 sp_streq(m, "shadow") ? IMEMO_SHADOW : IMEMO_ROUND;
  if (g_imemo_mode == IMEMO_SHADOW) atexit(imemo_shadow_report);
  if (getenv("SPINEL_IMEMO_WHY")) comp_touch_log = sp_xcalloc(COMP_TOUCH_LOG_CAP, sizeof(int));
}
static int g_infer_depth = 0;
static int g_infer_blv_pin = 0;

#define SP_NMEMO_SZ 16384
static unsigned g_narrow_gen = 1;
static struct { unsigned gen; uint64_t key; signed char val; } g_nmemo[SP_NMEMO_SZ];
/* A user class owns this name as a method, a class method, or an attr / Struct
   / Data reader. The poly String shortcuts must decline to the general dispatch
   when it does, or a reader named after a String method answers that method's
   result on the receiver's #inspect (#3364). Mirrors user_defines_or_reads on
   the codegen side. */
/* `exception: false` on a *_nonblock call: the would-block answer is the
   :wait_readable / :wait_writable marker rather than a raise, so the result is
   boxed (a symbol or the value). So is it for a switch read at run time, which
   may be false (emit_nonblock_exc); only a literal true raises for certain. */
static int an_nonblock_no_exception(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (!av || an == 0) return 0;
  NodeKind lk = nt_kind(nt, av[an - 1]);
  if (lk != NK_KeywordHashNode) return 0;
  int e = kwh_lookup(nt, av[an - 1], "exception");
  return e >= 0 && nt_kind(nt, e) != NK_TrueNode;
}

/* Set while re-deriving a poly-receiver call's type as if no user class owned
   the name: the answer the builtin surface alone would give. A union whose
   receiver provably carries a container needs both that answer and the user
   one, and codegen needs to know the builtin shape to emit its arm (#3459). */
static int an_builtin_only = 0;
int an_builtin_only_p(void) { return an_builtin_only; }
/* Set while a pure read asks (an_pure_read_begin, analyze.h): the answer is
   wanted, but nothing derived on the way is recorded. Codegen asks repr_of
   while a view overrides a node's type, and nullable_int_value re-derives a
   receiver's type: recorded, that answer replaced the view's for the rest
   of the emission (a Range receiver re-entered as the IntArray it was
   materialized into read back as the Range, and was materialized again
   from its own temp). A call's alias resolution renames the node and can
   mark it builtin_only (infer_call_inner): a pure read keeps both for its
   own inference and leaves the node as the analysis left it. */
static int an_pure_reads = 0;
/* a node codegen has pinned to a type for a re-entered emission
   (emit_poly_builtin_default_at): its recomputed answer is not recorded */
static int an_pinned_node = -1;
int an_pin_node(int id) { int sv = an_pinned_node; an_pinned_node = id; return sv; }
/* A builtin query owns a private memo generation even during a
   pure read. Keep nested changes of read mode out of the caller's
   generation. Neither mode publishes builtin answers to node facts. */
void an_pure_read_begin(void) {
  if (an_builtin_only && !an_pure_reads) bomemo_new_gen();
  an_pure_reads++;
}
void an_pure_read_end(void) {
  an_pure_reads--;
  if (an_builtin_only && !an_pure_reads) bomemo_new_gen();
}
int an_read_only_inference(void) { return an_builtin_only || an_pure_reads; }
/* What call `id` would be typed if no user class owned the name: the
   builtin answer alone. Only the private memo is filled. No node's type
   is written (see infer_type), so this is safe to ask after analysis --
   the why-chain asks it of a send on a poly receiver, to tell a result the
   builtin already makes untyped from one a user candidate's return made so. */
/* The receiver of the call being asked. The question is about that call
   alone: the receiver is what it is, and re-derived under the flag a
   receiver that is itself a poly call (`newest(subs).attributes`) lost its
   user answers and left the builtin one unknown (#5116). */
static int an_bo_recv = -1;
int an_builtin_reading(int recv) { return an_builtin_only && recv >= 0 && recv == an_bo_recv; }
/* The mutators that leave a block they are given unused: insert, Array's
   and String's (`__send__(n, *args, &b)` in a method_missing hands one on),
   and pop, shift, clear, compact!, delete_at, flatten!, reverse!, rotate!,
   shuffle! and slice! (Array's, and Hash's, String's and Queue's where they
   have the name). They change the receiver, so a `&x` they leave unused
   still converts by its to_proc, or raises TypeError, before anything
   changes (builtin_ignores_block_at). */
static int builtin_write_ignores_block(const char *nm) {
  static const char *const names[] = { "insert", "pop", "shift", "clear", "compact!", "delete_at", "flatten!",
    "reverse!", "rotate!", "shuffle!", "slice!", "store", NULL };
  for (int k = 0; nm && names[k]; k++) if (sp_streq(nm, names[k])) return 1;
  return 0;
}
/* The Array / Hash / String reads that leave a block they are given unused,
   so the call answers as it would without one, and the named divisions of
   the numeric classes, none of which takes a block (a builtin's Method
   hands its block on to them: desugar_builtin_method_obj), and the mutators
   above. String's and Symbol's start_with? and end_with? leave it unused as
   well, and so do the copies that run none: compact, rotate, flatten,
   transpose, rehash, and Enumerable's lazy and chain, and assoc, rassoc,
   sample, deconstruct and to_ary. */
int builtin_read_ignores_block(const char *nm) {
  static const char *const names[] = { "take", "slice", "first", "last", "drop", "values_at",
    "pack", "at", "dig", "include?", "join", "delete!", "squeeze", "squeeze!", "bytesplice", "match?",
    "start_with?", "end_with?", "strip", "lstrip", "rstrip",
    "compact", "rotate", "flatten", "transpose", "rehash", "lazy", "chain",
    "assoc", "rassoc", "sample", "deconstruct", "to_ary",
    "fdiv", "quo", "div", "divmod", "modulo", "remainder",
    "to_s", "inspect", "digits", "to_r", "dump", "ord", "hex", "oct", "bytesize", "to_sym", "intern", "to_str",
    "encoding", "valid_encoding?", "ascii_only?", "to_c", NULL };
  for (int k = 0; nm && names[k]; k++) if (sp_streq(nm, names[k])) return 1;
  return builtin_write_ignores_block(nm);
}

/* Does call id's `&x` hand a Proc or nil: a Symbol, nil, a lambda, a local
   of those types, or the method's own block parameter, written nowhere in
   the method, that each call of the method hands no block, a literal block,
   or a Proc or nil (an_block_param_callers_callable)? Another value calls
   its to_proc, or raises TypeError, before the method runs. A literal
   block, or none, is 1. */
int call_block_arg_callable(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 1;
  int bx = nt_ref(nt, blk, "expression");
  if (bx < 0) return 0;
  NodeKind bk = nt_kind(nt, bx);
  if (bk == NK_NilNode || bk == NK_SymbolNode || bk == NK_LambdaNode) return 1;
  if (bk != NK_LocalVariableReadNode) return 0;
  /* (a block parameter is typed Proc whatever its callers hand) */
  const Scope *bs = comp_scope_of(c, bx);
  const char *bn = nt_str(nt, bx, "name");
  if (bs && bs->blk_param && bn && sp_streq(bs->blk_param, bn))
    return !an_block_param_written(c, bs, bn) && an_block_param_callers_callable(c, bs);
  TyKind bt = infer_type(c, bx);
  return bt == TY_PROC || bt == TY_NIL;
}
/* builtin_read_ignores_block at call id: a mutator (insert, pop, ...:
   builtin_write_ignores_block) drops a `&x` only where x is a Proc or nil
   (call_block_arg_callable), so another value raises at the call before
   the receiver changes. */
int builtin_ignores_block_at(Compiler *c, int id, const char *nm) {
  return builtin_read_ignores_block(nm) && (!builtin_write_ignores_block(nm) || call_block_arg_callable(c, id));
}

/* json's #to_json of a core value leaves a block unused: `12.to_json { }` is `12.to_json`, a literal
   block or a `&x` that runs nothing and hands a Proc or nil (a bound Method wrapper's `&__bam_b`). */
int json_to_json_drops_block(Compiler *c, int id) {
  if (call_unused_block(c, id) < 0) return 0;
  int blk = nt_ref(c->nt, id, "block");
  int bx = nt_kind(c->nt, blk) == NK_BlockArgumentNode ? nt_ref(c->nt, blk, "expression") : -1;
  /* (the wrapper's block parameter holds the Method call's block or NULL) */
  if (bx >= 0 && nt_kind(c->nt, bx) == NK_LocalVariableReadNode && sp_streq(nt_str(c->nt, bx, "name"), "__bam_b")) return 1;
  return call_block_arg_callable(c, id);
}

/* Does call id read a boxed receiver's builtin row with a block? A `&b` a
   reader leaves unused (`o.take(1, &b)`) reads the blockless row, as the
   counted first and last do; its operand is converted all the same. */
int boxed_row_has_block(Compiler *c, int id, const char *nm) {
  int blk = nt_ref(c->nt, id, "block");
  if (blk < 0) return 0;
  return !(nt_kind(c->nt, blk) == NK_BlockArgumentNode && builtin_ignores_block_at(c, id, nm));
}

/* `recv.take(n, &b)`: the call hands on a block the builtin leaves unused.
   JSON::ParserError#line and #column, json's attr_readers, leave any block
   unused: `e.line { }` on a rescued exception, beside a class of the
   program's with its own #line, has a builtin arm all the same. */
static int an_block_unused_by_builtin(Compiler *c, int id) {
  int blk = nt_kind(c->nt, id) == NK_CallNode ? nt_ref(c->nt, id, "block") : -1;
  const char *nm = blk >= 0 ? nt_str(c->nt, id, "name") : NULL;
  return blk >= 0 && ((nt_kind(c->nt, blk) == NK_BlockArgumentNode && builtin_ignores_block_at(c, id, nm)) ||
                      sp_streq(nm, "line") || sp_streq(nm, "column") ||
                      (an_exc_um_reentry(id) && exc_gated_acc_fn(nm)));
}
/* `x.first(&b)` on a boxed receiver where no class of the program answers the name, nor takes it in a
   method_missing: every receiver that answers is a builtin, and the readers builtin_read_ignores_block names
   leave the block unused, so the call is the blockless one. The caller has the receiver boxed. A `&b` of
   anything but a local or nil runs code, and keeps the call as it is. */
int call_ignored_block_drops(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  if (recv < 0 || blk < 0 || !builtin_read_ignores_block(name)) return 0;
  /* (a block written at the call is never run by such a reader) */
  if (nt_kind(nt, blk) != NK_BlockArgumentNode && nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bx = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (bx >= 0 && nt_kind(nt, bx) != NK_LocalVariableReadNode && nt_kind(nt, bx) != NK_NilNode) return 0;
  /* (a local of another type converts by its to_proc, or raises TypeError,
     before the builtin runs; the method's own `&b` is a Proc or nil. A
     mutator changes its receiver, so it needs that of each caller too) */
  if (bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode) {
    TyKind bt = infer_type(c, bx);
    const Scope *bs = comp_scope_of(c, bx);
    const char *bn = nt_str(nt, bx, "name");
    int own = bs && bs->blk_param && bn && sp_streq(bs->blk_param, bn) && !an_block_param_written(c, bs, bn);
    if (bt != TY_PROC && bt != TY_NIL && !own) return 0;
  }
  if (builtin_write_ignores_block(name) && !call_block_arg_callable(c, id)) return 0;
  if (comp_name_answered(c, name, 0)) return 0;
  return call_block_reaches_no_method_missing(c, id);
}
/* Does the block of call id, a builtin's name no class of the program answers, reach no method_missing of the
   program's? */
int call_block_reaches_no_method_missing(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  /* (the call the missing-method split leaves, mm_split, is no method_missing's: the split sent every class
     that misses the name to its own, with the block, and the classes left answer the name. It is the builtin
     reader's, which leaves the block unused, where the block kept it: no row of the reader takes one, and the
     call answered an always-raise beside the method_missing's value) */
  if (nt_int(nt, id, "mm_split", 0)) return 1;
  /* (a method_missing of a class the receiver may be, or of a builtin's reopening, may take the block: where
     the receiver's classes are not known, any class's. Not a block that is nil at each call: none goes to a
     method_missing either, as `def s(o, m, *a, &b) = o.__send__(m, *a, &b)` called without one hands on) */
  if (an_fwd_block_always_nil(c, id)) return 1;
  const ClsSet *set = cls_fact_node(c, nt_int(nt, recv, "fact_like", 0) ? (int)nt_int(nt, recv, "fact_like", 0) - 1 : recv);
  for (int k = 0; k < c->nclasses; k++) {
    if (set && !set->all && !cls_set_has(set, k) && c->classes[k].core_slot < 0) continue;
    if (cplan_has_method_missing(c, id, k, 0)) return 0;
  }
  return 1;
}
/* The node edits of the probes that took a call's block off and put it back
   with nothing else edited between: the tree after one is the tree before
   it. Counted so that a step whose answers stand on the tree (the edits less
   these) is not taken for one over a changed tree. */
unsigned long g_nt_transient_edits;
static unsigned long g_nt_real_seen = ULONG_MAX;
int g_nt_probe_depth;
/* The call's answer with its block taken off, as a builtin that leaves the
   block unused answers it: the block is put back after. The tree is then
   the tree before, and its edits count as a probe's (g_nt_transient_edits)
   when nothing else was edited between: the probes inside put theirs back
   and count already. */
static TyKind infer_call_without_block(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int blk = nt_ref(nt, id, "block");
  unsigned long e0 = nt->edits;
  unsigned v0 = nt->version;
  g_nt_probe_depth++;
  nt_node_set_ref(nt, id, "block", -1);
  unsigned long r1 = nt->edits, n1 = an_nt_net_edits(nt);
  TyKind t = infer_call(c, id);
  unsigned long n2 = an_nt_net_edits(nt), r2 = nt->edits;
  unsigned v2 = nt->version;
  nt_node_set_ref(nt, id, "block", blk);
  g_nt_probe_depth--;
  if (n2 == n1 && v2 == v0 && nt->version == v0) g_nt_transient_edits += (r1 - e0) + (nt->edits - r2);
  return t;
}
static TyKind an_builtin_answer_form(Compiler *c, int id, int omit_block) {
  int was = an_builtin_only, was_recv = an_bo_recv;
  if (!was) bomemo_new_gen();
  an_builtin_only = 1;
  an_bo_recv = nt_kind(c->nt, id) == NK_CallNode ? nt_ref(c->nt, id, "receiver") : -1;
  /* a block handed on as `&b` to a builtin that leaves it unused
     (`def take(*a, &b) = to_a.take(*a, &b)`): the builtin's answer is the
     call's without it, which the rows know */
  /* (a block's break leaves the call through its wrapper, which holds the
     break's value: the builtin answers what it returns, as the wrapper asks
     of the call's own type) */
  int was_ig = c->an.infer_ignore_brk;
  c->an.infer_ignore_brk = 1;
  TyKind t;
  if (omit_block || an_block_unused_by_builtin(c, id)) {
    t = infer_call_without_block(c, id);
  } else t = infer_call(c, id);
  c->an.infer_ignore_brk = was_ig;
  an_builtin_only = was;
  an_bo_recv = was_recv;
  return t;
}

TyKind an_builtin_answer(Compiler *c, int id) {
  return an_builtin_answer_form(c, id, 0);
}

/* A typed IO's builtin arm runs without the program's reopening.
   The override names the call, so its arguments keep their own reopenings. */
static TyKind io_builtin_answer(Compiler *c, int id) {
  int outer = c->io_builtin_node;
  c->io_builtin_node = id;
  TyKind result = an_builtin_answer(c, id);
  c->io_builtin_node = outer;
  return result;
}

/* A Method pattern is a call of ===. Its receiver determines the target
   and result, while its argument is the subject temp of the active arm.
   Boxed patterns already have a dynamic Method arm. */
static void prepare_when_methods(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  NT_FOREACH_KIND(nt, NK_WhenNode, w) {
    int n = 0;
    const int *conds = nt_arr(nt, w, "conditions", &n);
    for (int i = 0; i < n; i++) {
      int cond = conds[i];
      if (comp_ntype_settled(c, cond) != TY_METHOD) continue;
      if (nt_int(nt, cond, "when_method_call", 0)) continue;
      int base = nt->count;
      int arg = ast_lvar_read(nt, "__spinel_when_subject");
      int call = ast_call_args(nt, cond, "===", &arg, 1);
      comp_stamp_scope_from(c, base, cond);
      comp_set_ntype(c, arg, TY_POLY);
      CallPlan mp = cplan_method_call(c, call);
      TyKind rt = mp.method_call && mp.mi >= 0 && mp.dispatch != CP_SWITCH ? (TyKind)c->scopes[mp.mi].ret : TY_POLY;
      if (ty_is_unknown_or_void(rt)) rt = TY_POLY;
      comp_set_ntype(c, call, rt);
      comp_set_nilnarrow(c, call, rt);
      nt_node_set_int(nt, cond, "when_method_call", call + 1);
    }
  }
}

/* A source-site spread keeps the call's original identity, scope
   and visibility. Its parameters are the boxed elements of the list. */
BuiltinSpread an_spread_operands(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  BuiltinSpread sp = { .call = id, .recv = nt_ref(nt, id, "receiver"),
                       .block = nt_ref(nt, id, "block"), .name = nt_str(nt, id, "name") };
  for (int k = 0; k < 2; k++) sp.el[k] = ast_lvar_read(nt, "__spinel_splat_elem");
  for (int n = 0; n < 3; n++) sp.args[n] = ast_args(nt, sp.el, n);
  comp_grow_node_arrays(c);
  for (int k = 0; k < 2; k++) {
    c->nscope[sp.el[k]] = c->nscope[id];
    comp_set_ntype(c, sp.el[k], TY_POLY);
  }
  for (int n = 0; n < 3; n++) c->nscope[sp.args[n]] = c->nscope[id];
  return sp;
}

static void prepare_spread(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || comp_ntype(c, recv) != TY_POLY) return;
  int argc;
  const int *av = nt_call_args(nt, id, &argc);
  if (argc < 1 || argc > 2 || nt_kind(nt, av[0]) != NK_SplatNode) return;
  const char *name = nt_str(nt, id, "name");
  int lo, hi;
  if (!name || !builtin_name_arity_span(name, 0, &lo, &hi) || hi < 0 || hi > 2 || hi < lo) return;
  BuiltinSpread sp = an_spread_operands(c, id);
  /* The caller can forward &b to a program method even when the
     builtin reader takes no block. Measure the actual builtin form. */
  if (sp.block >= 0 && builtin_read_ignores_block(name)) sp.block = -1;
  sp.lo = lo < 0 ? 0 : lo;
  sp.hi = hi;
  cplan_record_spread(c, sp);
}

/* The operand nodes must exist before representation sealing. Read
   the answers afterwards, alongside the other builtin arm facts. */
static void spread_arm_facts(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  BuiltinSpread *sp;
  for (int i = 0; (sp = cplan_spread_at(c, i)); i++) {
    int args = nt_ref(nt, sp->call, "arguments");
    an_pure_read_begin();
    for (int n = sp->lo; n <= sp->hi; n++) {
      nt_node_set_ref(nt, sp->call, "arguments", sp->args[n]);
      sp->result[n] = an_builtin_answer_form(c, sp->call, sp->block < 0);
    }
    nt_node_set_ref(nt, sp->call, "arguments", args);
    an_pure_read_end();
  }
}

/* A send to a variadic Kernel function (puts, print, p) can fall
   through the program's arms with the entire list. Prepare its bare
   builtin form before sealing, as for the fixed-count spread entries. */
static void prepare_kernel_spread(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!nt_str(nt, id, "send_blind") || nt_str(nt, id, "vis_enforce")) return;
  int argc, lo, hi;
  const int *av = nt_call_args(nt, id, &argc);
  if (argc != 1 || nt_kind(nt, av[0]) != NK_SplatNode) return;
  const char *name = nt_str(nt, id, "name");
  if (!name || !kernel_private_method(name) ||
      !(builtin_kernel_fn_span(name, 0, &lo, &hi) || builtin_name_arity_span(name, 0, &lo, &hi)) || hi >= 0 ||
      (nt_ref(nt, id, "block") >= 0 && !builtin_read_ignores_block(name))) return;

  int base = nt->count;
  int lv = ast_lvar_read(nt, "__spinel_splat_list");
  int sp = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, sp, "expression", lv);
  int call = ast_call_args(nt, -1, name, &sp, 1);
  nt_node_set_int(nt, call, "kernel_recv", 1);
  nt_node_set_int(nt, call, "line", nt_int(nt, id, "line", 0));
  nt_mark_builtin_call(nt, call);
  comp_stamp_scope_from(c, base, id);
  comp_set_ntype(c, lv, TY_POLY_ARRAY);
  comp_set_ntype(c, sp, TY_POLY_ARRAY);
  comp_set_ntype(c, call, TY_POLY);
  nt_node_set_int(nt, id, "kernel_spread", call + 1);
}

/* Materialize only the bounded counts a generic splat entry can
   render. The arguments are the entry's own parameters, independent
   of the original splat and of the source method's local variables. */
void an_prepare_builtin_entries(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    prepare_kernel_spread(c, id);
    if (!an_bi_generic_splat(c, id)) { prepare_spread(c, id); continue; }
    const char *name = nt_str(nt, id, "name");
    if (cplan_bind_builtin_entry(c, id, name)) continue;
    BuiltinEntry entry = { .most = -1 };
    if (!builtin_recv_arity_span(name, &entry.lo, &entry.hi)) continue;
    bop_generic_entry(name, &entry.most);
    entry.maxn = entry.hi < 0 || entry.hi > BI_GENERIC_MAX ? BI_GENERIC_MAX : entry.hi;
    if (entry.most >= 0 && entry.most < entry.maxn) entry.maxn = entry.most;
    if (entry.lo > entry.maxn) continue;

    int sc = c->nscope[id];
    entry.self = ast_lvar_read(nt, "__spinel_bi_self");
    for (int k = 0; k < entry.maxn; k++)
      entry.el[k] = ast_lvar_read(nt, "__spinel_bi_arg");
    for (int n = entry.lo; n <= entry.maxn; n++)
      entry.call[n] = ast_call_args(nt, entry.self, name, entry.el, n);
    comp_grow_node_arrays(c);
    for (int k = -1; k < entry.maxn; k++) {
      int v = k < 0 ? entry.self : entry.el[k];
      c->nscope[v] = sc;
      comp_set_ntype(c, v, TY_POLY);
      comp_set_nilnarrow(c, v, TY_POLY);
    }
    for (int n = entry.lo; n <= entry.maxn; n++) {
      c->nscope[entry.call[n]] = sc;
      int args = nt_ref(nt, entry.call[n], "arguments");
      if (args >= 0) c->nscope[args] = sc;
    }
    cplan_record_builtin_entry(c, id, name, entry);
  }
  prepare_when_methods(c);
}

/* Both the call plan (the settled receiver) and inference (its
   face) must see the owner, including for arity refusals. */
static TyKind face_arm_answer(Compiler *c, int id, int recv, TyKind face) {
  TyKind saved = comp_ntype_settled(c, recv);
  comp_set_ntype(c, recv, face);
  an_face_push(recv, face);
  TyKind answer = an_builtin_answer_form(c, id, face == TY_CLASS && nt_ref(c->nt, id, "block") >= 0);
  an_face_pop();
  comp_set_ntype(c, recv, saved);
  return answer;
}

/* Source arms and a late, rewritten call use the same builtin-only
   inference. Never publish a result for a different list of operands.
   An omitted block gets first refusal before the original form. */
TyKind an_read_builtin_arm(Compiler *c, int id, int omit_block) {
  TyKind t = cplan_builtin_result(c, id, omit_block);
  if (t != TY_UNKNOWN) return t;
  an_pure_read_begin();
  t = an_builtin_answer_form(c, id, omit_block);
  if (omit_block && t == TY_UNKNOWN) {
    t = cplan_builtin_result(c, id, 0);
    if (t == TY_UNKNOWN) t = an_builtin_answer(c, id);
  }
  an_pure_read_end();
  return t;
}

/* Only the dispatch arms that can ask for a separate builtin answer.
   Preserve the original poly result (which can join several arities).
   Keep each concrete collection answer separate from that join. */
void an_builtin_arm_facts(Compiler *c) {
  spread_arm_facts(c);
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    if (recv < 0 || !name || id >= c->node_cap) continue;
    TyKind rt = comp_ntype(c, recv);
    /* Splat lowering widens a non-array answer to the checked Array.
       Retain the unwrapped answer for the actual conversion call. */
    if (nt_int(nt, id, "splat_to_a", 0) && ty_is_object(rt) && !comp_ty_value_obj(c, rt)) {
      an_pure_read_begin();
      TyKind raw = infer_call(c, id);
      an_pure_read_end();
      cplan_record_arm_results(c, id, rt, (CallArmResults){ .conversion = raw });
      continue;
    }
    int hash_face = rt == TY_POLY && ty_poly_hash_face_name(name);
    if (!hash_face && rt != TY_POLY && rt != TY_IO && rt != TY_BOOL &&
        !(g_promote_mode && comp_ntype(c, id) == TY_POLY)) continue;
    int class_face = rt == TY_POLY && (is_class_value_reflection(name) || cplan_class_builtin_arm(c, id, name));
    if (!class_face && !hash_face && rt != TY_IO && !cplan_is_entry_call(c, id) && !an_user_defines_or_reads(c, name) &&
        !(c->poly_builtin_ty && c->poly_builtin_ty[id] != TY_UNKNOWN)) continue;
    an_pure_read_begin();
    TyKind answer = rt == TY_IO ? io_builtin_answer(c, id) : an_builtin_answer(c, id);
    TyKind bare = answer, hash = TY_UNKNOWN;
    if (nt_ref(nt, id, "block") >= 0 && !an_block_unused_by_builtin(c, id))
      bare = an_builtin_answer_form(c, id, 1);
    unsigned owners = 0;
    if (rt == TY_POLY && an_user_defines_or_reads(c, name)) {
      int argc;
      nt_call_args(nt, id, &argc);
      owners = ty_poly_face_owners(name, argc, nt_ref(nt, id, "block") >= 0, nt_call_args_plain(nt, id), 1);
    }
    if (hash_face || (owners & PF_HASH)) hash = face_arm_answer(c, id, recv, TY_POLY_POLY_HASH);
    TyKind array = owners & (PF_ARRAY | PF_ENUM) ? face_arm_answer(c, id, recv, TY_POLY_ARRAY) : TY_UNKNOWN;
    TyKind cls = class_face ? face_arm_answer(c, id, recv, TY_CLASS) : TY_UNKNOWN;
    /* Class#freeze returns the Class itself even beside a wider override. */
    if (cls != TY_UNKNOWN && is_freeze_name(name) && nt_ref(nt, id, "arguments") < 0) cls = TY_CLASS;
    an_pure_read_end();
    cplan_record_arm_results(c, id, rt, (CallArmResults){
      .answer = answer, .bare = bare, .hash = hash, .array = array, .class_value = cls
    });
  }
}

/* What call `id`, on a chain from a yield, answers at a site whose receiver
   is `kind`, for a site the per-site table (ty_recv_builtin_result) does not
   answer. Once a reopen answers one site (`class Array; def size = "arr";
   end`), the other sites need their own answer too, or the yield stays typed
   as one site and the other sites' values land in that site's slot: an
   Array block and a String block wrote the String's Integer size into a
   `const char *`, and an Integer#succ reopen ran for a String block. The
   builtin surface answers them, through the face pin the poly-receiver
   dispatch uses: the call re-inferred with its receiver pinned to `kind`.
   Only where a reopen is in play on the chain, so a program without one
   keeps the typing it had.
   A poly answer that comes from a poly argument is not what the emitter
   produces: it unboxes the argument and emits the concrete result of the
   kind's builtin row (String#include? on a boxed argument is a bool), so
   that row's result answers the site; with no such row the site declines.
   Declined, the yield kept one site's typing and a String site's bool was
   read as an Array reopen's Symbol (`:never` for "abc".include?("b")).
   The answer is computed during analysis and recorded per (call, kind);
   codegen (yield_builtin_method_site_type) and any inference asked after
   analysis read the record, so the two agree and codegen re-infers nothing. */
static int an_bop_records(Compiler *c, int id);  /* defined with an_bop_find */
static struct { int node; TyKind kind, ans; const BuiltinOp *row; } *ysa_tab;
static int ysa_n, ysa_cap;
static int ysa_find(int id, TyKind kind) {
  for (int i = 0; i < ysa_n; i++)
    if (ysa_tab[i].node == id && ysa_tab[i].kind == kind) return i;
  return -1;
}
void ysa_free(void) {
  free(ysa_tab);
  ysa_tab = NULL;
  ysa_n = ysa_cap = 0;
}
/* The builtins whose answer at a yield site is typed per site for every
   receiver kind, not only numeric ones. <=> answers an Integer or nil, which
   a String or Array site gives where an Integer site gives a number: with
   the first site's kind alone the yield stored the nil in an Integer slot
   and raised TypeError at run time (K-031). sort and reverse answer their
   receiver's own kind for an Array, and a String's reverse is a String: a
   Hash or String site beside an Array site failed to compile (K-030b).
   find_index answers an Integer or nil per site, not an element: a Hash
   site's Integer beside an Array site's nil was read as an RbVal (T4).
   cycle answers an Enumerator per site, so a Hash site's endless cycle
   beside an Array site's is answered by each site's own kind (T4). */
static int yield_site_per_kind_name(const char *name) {
  return name && (sp_streq(name, "<=>") || sp_streq(name, "sort") || sp_streq(name, "reverse") ||
                  sp_streq(name, "find_index") || sp_streq(name, "cycle"));
}
int an_yield_site_builtin_answer(Compiler *c, int id, TyKind kind, TyKind *out) {
  const NodeTable *nt = c->nt;
  int at = ysa_find(id, kind);
  if (g_scopes_settled) {
    if (at < 0 || ysa_tab[at].ans == TY_UNKNOWN) return 0;
    *out = ysa_tab[at].ans;
    /* the row the site's answer came from is the call's, as for any call a
       row answers (the last site's stays, codegen emits the node per site) */
    if (ysa_tab[at].row && an_bop_records(c, id)) c->bop_inf[id] = ysa_tab[at].row;
    return 1;
  }
  /* The pinned re-inference can ask this chain's per-site question again
     (promote's `+` asks whether its yield receiver is widened); that inner
     ask is about the pinned kind already, so it declines. */
  static int busy = 0;
  if (busy || face_active()) return 0;
  /* A numeric site is answered per site here even without a reopen on the
     chain: `yield.**(2)` over an Integer block and a Float block typed the
     yield as its first site's kind, so the Float site's value was read as
     an Integer (`2.5 ** 2` printed 4), and `7 ** 2` printed 49.0 (K-030).
     Only numeric kinds take this path: widening a yield over String or
     Hash sites as well (`yield.inspect`) reaches emitters that do not yet
     box a per-site answer into the poly slot, and fails to compile. */
  /* A name in yield_site_per_kind_name is answered per site for every kind
     too (see that function). Other names over non-numeric kinds still take
     the old path: the emitter does not yet box every per-site answer into a
     poly slot, so widening them fails to compile. */
  /* A boxed site (a block answering a String or an Array, or nil) is
     answered per site too: its call is the boxed receiver's own, whose
     answer the slot holds. Declined, the yield kept the other site's kind
     and `yield.succ` stored the boxed site's value into an Integer. */
  if (nt_kind(nt, id) != NK_CallNode || cplan_builtin_call(c, id) ||
      !(comp_yield_chain_reopened(c, id) || ty_is_numeric(kind) || kind == TY_POLY ||
        yield_site_per_kind_name(nt_str(nt, id, "name")))) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  busy = 1;
  const BuiltinOp *rkeep = c->bop_inf[id];
  c->bop_inf[id] = NULL;
  an_face_push(recv, kind);
  TyKind ft = infer_call(c, id);
  an_face_pop();
  /* a boxed site that the pinned inference leaves unanswered (slice!, sort!
     on a value that may be an Array or nil) runs the boxed receiver's
     dynamic dispatch, which answers boxed */
  if (kind == TY_POLY && ft == TY_UNKNOWN) ft = TY_POLY;
  busy = 0;
  const BuiltinOp *srow = c->bop_inf[id];
  c->bop_inf[id] = srow ? srow : rkeep;
  if (ft == TY_VOID) ft = TY_UNKNOWN;
  if (ft == TY_POLY) {
    int ac; const int *av = nt_call_args(nt, id, &ac);
    int poly_arg = 0;
    for (int k = 0; k < ac && av; k++)
      if (comp_ntype(c, av[k]) == TY_POLY) poly_arg = 1;
    if (poly_arg) {
      const BuiltinOp *op = bop_find(kind, nt_str(nt, id, "name"), ac, nt_ref(nt, id, "block") >= 0);
      TyKind rr = op ? bop_result(op, kind) : TY_UNKNOWN;
      ft = (rr == TY_POLY || rr == TY_VOID) ? TY_UNKNOWN : rr;
    }
  }
  if (at < 0) {
    SP_VEC_ENSURE(ysa_tab, ysa_cap, ysa_n + 1, 16);
    at = ysa_n++;
    ysa_tab[at].node = id; ysa_tab[at].kind = kind;
  }
  ysa_tab[at].ans = ft;
  ysa_tab[at].row = srow;
  if (ft == TY_UNKNOWN) return 0;
  *out = ft;
  return 1;
}

/* Name-keyed answer memo, the same shape (and the same staleness argument) as
   udm_ in an_user_defines_method: the question below crosses every class with
   the ancestor chain, and infer_call asks it for every poly-receiver call node
   on every fixpoint iteration -- on a 40k-line program that is hundreds of
   millions of chain walks for a few thousand distinct answers. The answer only
   moves when scope or class shape does, which the (gen, nscopes, nclasses)
   stamp tracks. */
static char **udr_names = NULL;
static signed char *udr_ans = NULL;
static int *udr_next = NULL, *udr_head = NULL;
static int udr_n = 0, udr_cap = 0;
static unsigned udr_gen = (unsigned)-1;
static int udr_nscopes = -1, udr_nclasses = -1;
/* With the memo, the instance-method scopes by name (udc_head by hash,
   udc_next by scope): the classes that own a def of the name are asked
   first, so a name one class defines (`get123`) does not walk every class
   before it. Rebuilt with the memo's stamp. */
static int *udc_head = NULL, *udc_next = NULL;
static int udc_buckets = 0;
/* The names any class could answer an instance call of (udn_*, a set by
   hash): a scope's name, a reader's, an alias's either side, a prepend
   chain link's and a native binding's. A name outside it has no class to
   answer it, so the walk of every class is skipped (built with udc_*;
   SP_UDR_CHECK walks anyway and stops on a disagreement). */
static const char **udn_key = NULL;
static int udn_cap = 0;
static void udn_add(const char *nm) {
  if (!nm || !udn_cap) return;
  unsigned h = sp_strhash(nm) & (unsigned)(udn_cap - 1);
  while (udn_key[h]) { if (sp_streq(udn_key[h], nm)) return; h = (h + 1) & (unsigned)(udn_cap - 1); }
  udn_key[h] = nm;
}
static int udn_has(const char *nm) {
  unsigned h = sp_strhash(nm) & (unsigned)(udn_cap - 1);
  while (udn_key[h]) { if (sp_streq(udn_key[h], nm)) return 1; h = (h + 1) & (unsigned)(udn_cap - 1); }
  return 0;
}
static void udn_build(Compiler *c) {
  int n = c->nscopes + c->n_native_methods;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    n += ci->nreaders + 2 * ci->naliases + 2 * ci->nprep_chain;
  }
  free(udn_key);
  udn_cap = 16;
  while (udn_cap < 2 * n + 16) udn_cap <<= 1;
  udn_key = calloc((size_t)udn_cap, sizeof *udn_key);
  if (!udn_key) { udn_cap = 0; return; }
  for (int sc = 0; sc < c->nscopes; sc++)
    if (!c->scopes[sc].is_cmethod) udn_add(c->scopes[sc].name);   /* (a class method answers no instance call) */
  for (int i = 0; i < c->n_native_methods; i++) udn_add(c->native_methods[i].name);
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->nreaders; i++) udn_add(ci->readers[i]);
    for (int i = 0; i < ci->naliases; i++) { udn_add(ci->alias_new[i]); udn_add(ci->alias_old[i]); }
    for (int i = 0; i < ci->nprep_chain; i++) { udn_add(ci->prep_from[i]); udn_add(ci->prep_to[i]); }
  }
}
static void udc_build(Compiler *c) {
  udn_build(c);
  free(udc_head); free(udc_next);
  udc_buckets = 1;
  while (udc_buckets < 2 * c->nscopes) udc_buckets <<= 1;
  udc_head = malloc(sizeof(int) * (size_t)udc_buckets);
  udc_next = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes > 0 ? c->nscopes : 1));
  if (!udc_head || !udc_next) { free(udc_head); free(udc_next); udc_head = udc_next = NULL; udc_buckets = 0; return; }
  for (int i = 0; i < udc_buckets; i++) udc_head[i] = -1;
  for (int sc = c->nscopes - 1; sc >= 0; sc--) {
    const Scope *m = &c->scopes[sc];
    udc_next[sc] = -1;
    if (!m->name || m->is_cmethod || m->class_id < 0) continue;
    unsigned h = sp_strhash(m->name) & (unsigned)(udc_buckets - 1);
    udc_next[sc] = udc_head[h]; udc_head[h] = sc;
  }
}

/* Does the program spawn a Thread anywhere (`Thread.new` / `.start` /
   `.fork`)? Then a boxed receiver's `join` may be a Thread's, whose answer is
   the thread itself, not the arrays' joined String (#4466 gave the dispatch
   the arm; the call's type still said String, so the thread came back as
   "" and `t.join.value` had nothing to ask). Cached per node table. */
static int an_program_spawns_threads(Compiler *c) {
  static const NodeTable *cached_nt = NULL;
  static int cached_count = -1, cached = 0;
  const NodeTable *nt = c->nt;
  if (cached_nt == nt && cached_count == nt->count) return cached;
  cached_nt = nt; cached_count = nt->count; cached = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "new") && !sp_streq(nm, "start") && !sp_streq(nm, "fork"))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv))) continue;
    if (const_node_core_class(c, recv) == CORE_THREAD) { cached = 1; break; }
  }
  return cached;
}

/* Does a class other than a native one read `name` as an attribute: an
   attr_reader, a Struct/Data member, or an alias of one? Asked the way the
   emitter asks (cplan_boxed_own_arm: the accessor of a class, with no
   site, as a boxed dispatch's arm of any class is), so inference and
   emission take the same arm. */
static int an_class_reads_name(Compiler *c, const char *name) {
  if (an_builtin_only) return 0;   /* deriving the builtin-only answer (#3459) */
  for (int k = 0; k < c->nclasses; k++)
    if (!c->classes[k].is_native_class && call_attr_target(c, -1, k, name, CT_ATTR, NULL)) return 1;
  return 0;
}

/* Does the program define a Struct or a Data class? */
static int an_program_has_struct(Compiler *c) {
  static int memo_ncls = -1, memo_ans;
  if (memo_ncls == c->nclasses) return memo_ans;
  int ans = 0;
  for (int k = 0; k < c->nclasses && !ans; k++)
    if (c->classes[k].is_struct || c->classes[k].is_data) ans = 1;
  memo_ncls = c->nclasses; memo_ans = ans;
  return ans;
}

int an_user_defines_or_reads(Compiler *c, const char *name) {
  if (an_builtin_only) return 0;
  if (!name) return 0;
  /* Outside the frozen fixpoint scope shape can still change without the counts
     moving (a rename), so neither consult nor populate the memo there. */
  int memo = comp_scope_index_is_frozen();
  unsigned b = 0;
  if (memo) {
    unsigned gen = comp_scope_index_gen();
    if (gen != udr_gen || c->nscopes != udr_nscopes || c->nclasses != udr_nclasses) {
      for (int i = 0; i < udr_n; i++) free(udr_names[i]);
      udr_n = 0;
      if (!udr_cap) {
        udr_cap = 4096;
        udr_names = sp_xmalloc(sizeof(char *) * (size_t)udr_cap);
        udr_ans = sp_xmalloc((size_t)udr_cap);
        udr_next = sp_xmalloc(sizeof(int) * (size_t)udr_cap);
        udr_head = sp_xmalloc(sizeof(int) * (size_t)udr_cap);
        if (!udr_names || !udr_ans || !udr_next || !udr_head) udr_cap = 0;
      }
      for (int i = 0; i < udr_cap; i++) udr_head[i] = -1;
      udr_gen = gen; udr_nscopes = c->nscopes; udr_nclasses = c->nclasses;
      udc_build(c);
    }
    if (udr_cap) {
      b = sp_strhash(name) & (unsigned)(udr_cap - 1);
      for (int i = udr_head[b]; i >= 0; i = udr_next[i])
        if (sp_streq(udr_names[i], name)) return udr_ans[i];
    }
    else memo = 0;
  }
  int ans = 0;
  mtab_enter(c);   /* (a scan of every class, as the candidates are) */
  /* (the answer is any class's: the owners of a def of the name first) */
  if (memo && udc_buckets)
    for (int sc = udc_head[sp_strhash(name) & (unsigned)(udc_buckets - 1)]; sc >= 0 && !ans; sc = udc_next[sc]) {
      int k = c->scopes[sc].class_id;
      if (!sp_streq(c->scopes[sc].name, name) || k >= c->nclasses) continue;
      if (comp_poly_arm_defines(c, k, name)) ans = 1;
      else if (!c->classes[k].is_native_class && comp_reader_in_chain(c, k, name, NULL)) ans = 1;
    }
  int none = memo && udn_cap && !udn_has(name);
#ifdef SP_UDR_CHECK
  int walk = 1;
#else
  int walk = !none;
#endif
  for (int k = 0; walk && k < c->nclasses && !ans; k++) {
    /* comp_poly_arm_defines: a native class counts only through its
       declared bindings (#4504) -- counting its Ruby-side defs here made
       every caller stand its builtin arm down, and merely loading
       IO::Buffer turned `h.values` on a poly Hash into NoMethodError. */
    if (comp_poly_arm_defines(c, k, name)) ans = 1;
    else if (!c->classes[k].is_native_class && comp_reader_in_chain(c, k, name, NULL)) ans = 1;
  }
#ifdef SP_UDR_CHECK
  if (none && ans) { fprintf(stderr, "spinel: SP_UDR_CHECK: %s is answered outside the name set\n", name); abort(); }
#endif
  mtab_leave(c);
  /* A CLASS method of the same name is deliberately not consulted: it is only
     reachable through a Class-valued receiver, so it cannot be the answer to
     an instance call. Counting it made `k.downcase` on a String bind to a
     `def self.downcase(s)` elsewhere in the program and compile to the arity
     raise (#3520). A TOP-LEVEL method is out for the same reason one step on:
     it lands on Object as a PRIVATE method, so an explicit receiver can never
     reach it -- CRuby answers `nil.size` after `def size(v)` with "private
     method 'size' called", not with the method. Counting it made every caller
     of this predicate stand its builtin arm down, and `def upcase(v) = v.upcase`
     compiled its own body to an unconditional NoMethodError. */
  if (memo) {
    /* A full memo grows, and its buckets with it: it stopped recording at
       4,096 names, and a Rails program asks after more (4,378 method names
       alone), so every name past the first 4,096 walked every class again
       at each ask, every round. */
    if (udr_n == udr_cap) {
      int ncap = udr_cap * 2;
      char **nn = sp_xrealloc(udr_names, sizeof(char *) * (size_t)ncap);
      signed char *na = sp_xrealloc(udr_ans, (size_t)ncap);
      int *nx = sp_xrealloc(udr_next, sizeof(int) * (size_t)ncap);
      int *nh = sp_xrealloc(udr_head, sizeof(int) * (size_t)ncap);
      if (nn) udr_names = nn;
      if (na) udr_ans = na;
      if (nx) udr_next = nx;
      if (nh) udr_head = nh;
      if (nn && na && nx && nh) {
        udr_cap = ncap;
        for (int i = 0; i < udr_cap; i++) udr_head[i] = -1;
        for (int i = 0; i < udr_n; i++) {
          unsigned h = sp_strhash(udr_names[i]) & (unsigned)(udr_cap - 1);
          udr_next[i] = udr_head[h]; udr_head[h] = i;
        }
        b = sp_strhash(name) & (unsigned)(udr_cap - 1);
      }
    }
    if (udr_n < udr_cap) {
      udr_names[udr_n] = sp_xstrdup(name);
      if (udr_names[udr_n]) {
        udr_ans[udr_n] = (signed char)ans;
        udr_next[udr_n] = udr_head[b]; udr_head[b] = udr_n; udr_n++;
      }
    }
  }
  return ans;
}

/* an_user_defines_or_reads for a call on a receiver of more than one type,
   whose arms are the instantiated classes': a class of the program that is
   never instantiated (nor any class under it) has no object to answer the
   call, so its method of the name leaves the builtin's reading alone. The
   census read is the one the boxed call's return union reads
   (an_poly_class_live: the early census during the fixpoint, which only
   over-marks the arms the dispatch keeps); a module, a reopened builtin
   class and a native class count as before. */
static int an_poly_class_live(Compiler *c, int k);
int an_live_user_defines_or_reads(Compiler *c, const char *name) {
  if (!an_user_defines_or_reads(c, name)) return 0;
  int ans = 0;
  mtab_enter(c);
  for (int k = 0; k < c->nclasses && !ans; k++) {
    ClassInfo *ci = &c->classes[k];
    if (!comp_poly_arm_defines(c, k, name) && (ci->is_native_class || !comp_reader_in_chain(c, k, name, NULL))) continue;
    if (an_poly_class_live(c, k) || ci->is_native_class || is_builtin_reopen(ci->name)) ans = 1;
  }
  mtab_leave(c);
  return ans;
}

void sp_narrow_memo_bump(void) { g_narrow_gen++; }

/* A Hash used directly as a receiver, argument, optional default or
   literal element has no local writes to pick a layout (#3823, #3878).
   Index those uses once per inference round without renaming calls. */
enum { HASH_VALUE = 1, HASH_ARGUMENT = 2 };
static unsigned char *g_box_hash_used;
static unsigned g_box_hash_gen;
static const NodeTable *g_box_hash_nt;
static int g_box_hash_cnt = -1;
static int hash_needs_boxed_layout(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (g_box_hash_gen != g_narrow_gen || g_box_hash_nt != nt || g_box_hash_cnt != nt->count) {
    free(g_box_hash_used);
    g_box_hash_used = sp_xcalloc((size_t)(nt->count > 0 ? nt->count : 1), 1);
    NT_FOREACH_KIND(nt, NK_CallNode, use) {
      int r = nt_ref(nt, use, "receiver");
      if (r >= 0 && r < nt->count) g_box_hash_used[r] |= HASH_VALUE;
      int n;
      const int *av = nt_call_args(nt, use, &n);
      for (int j = 0; j < n; j++)
        if (av[j] >= 0 && av[j] < nt->count) g_box_hash_used[av[j]] |= HASH_ARGUMENT;
    }
    NT_FOREACH_KIND(nt, NK_OptionalParameterNode, a) {
      int v = nt_ref(nt, a, "value");
      if (v >= 0 && v < nt->count) g_box_hash_used[v] |= HASH_ARGUMENT;
    }
    NT_FOREACH_KIND(nt, NK_ArrayNode, a) {
      int en = 0; const int *el = nt_arr(nt, a, "elements", &en);
      for (int k = 0; k < en; k++) if (el[k] >= 0 && el[k] < nt->count) g_box_hash_used[el[k]] |= HASH_VALUE;
    }
    NT_FOREACH_KIND(nt, NK_AssocNode, a) {
      int v = nt_ref(nt, a, "value");
      if (v >= 0 && v < nt->count) g_box_hash_used[v] |= HASH_VALUE;
    }
    g_box_hash_gen = g_narrow_gen; g_box_hash_nt = nt; g_box_hash_cnt = nt->count;
  }
  if (id < 0 || id >= g_box_hash_cnt) return 0;
  /* An argument can force allocation at the receiving parameter's
     layout only when this call reaches the builtin constructor. */
  unsigned use = g_box_hash_used[id];
  return (use & HASH_VALUE) || ((use & HASH_ARGUMENT) && cplan_hash_new(c, id, 1));
}

/* ---- A hash whose values are all one class (#4846) ----
   `@items = {}` filled only by `@items[k] = item` keeps boxed values (there is
   no object-valued hash kind), so every read of a value was poly and every
   call on it a switch over each class answering the name -- the K^2 term of
   #4847's synthetic program. When every value written into such a slot is
   an instance of one class (or nil), and the slot is only ever the receiver
   of a known set of hash operations, the READS are typed as that class: the
   storage stays boxed, and codegen unboxes each read with the class check
   emit_unbox_text already makes.

   A slot is an ivar (keyed by the root class of its hierarchy, which shares
   the storage) or a local (keyed by its scope). It is kept only while:
     - every assignment to it is an empty `{}`;
     - every read of it is the receiver of one of the operations below;
     - every `[]=` / `store` into it writes an object of one class (never nil);
     - for an ivar, no module method, class method or class body names it.
   Computed once per fixpoint round, over the whole table. A slot keeps its
   own copy of the name: the node's string is freed when a pass renames the
   local (subtree_rename_local) before the round ends. */
typedef struct { int kind, owner; char *name; int cls; int bad; int writes; } HvSlot;
static HvSlot *g_hv = NULL;
static int g_hv_n = 0, g_hv_cap = 0;
static unsigned g_hv_gen = 0;
static int g_hv_building = 0;
static const NodeTable *g_hv_nt = NULL;

static int hv_root_class(Compiler *c, int cid) {
  int guard = 0;
  while (cid >= 0 && c->classes[cid].parent >= 0 && guard++ < 1000) cid = c->classes[cid].parent;
  return cid;
}
/* The slot a read or write node names: kind 0 ivar (owner = root class), kind
   1 local (owner = scope). 0 when it is neither, or an ivar outside an
   instance method (poisoned by the caller). */
static int hv_slot_key(Compiler *c, int node, int *kind, int *owner, const char **name, int *outside) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  *outside = 0;
  *name = nt_str(nt, node, "name");
  if (!*name) return 0;
  Scope *sc = comp_scope_of(c, node);
  if (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode ||
      k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode ||
      k == NK_InstanceVariableOperatorWriteNode || k == NK_InstanceVariableTargetNode) {
    if (!sc || !sc->name || sc->is_cmethod || sc->class_id < 0 ||
        comp_class_is_module(c, &c->classes[sc->class_id])) { *outside = 1; return 0; }
    *kind = 0; *owner = hv_root_class(c, sc->class_id); return 1;
  }
  if (nt_is_lvar_kind(k)) {
    if (!sc) return 0;
    *kind = 1; *owner = (int)(sc - c->scopes); return 1;
  }
  return 0;
}
/* slot + 1 by (kind, owner, name), open addressed: every read of a hash
   asks, and a scan of the slots per question was quadratic in them */
static int *g_hv_tab, g_hv_tab_cap, g_hv_tab_n;
static unsigned hv_hash(int kind, int owner, const char *name) {
  return (sp_strhash(name) * 31u + (unsigned)owner) * 2u + (unsigned)kind;
}
static void hv_tab_put(int i) {
  unsigned m = (unsigned)g_hv_tab_cap - 1, h = hv_hash(g_hv[i].kind, g_hv[i].owner, g_hv[i].name) & m;
  while (g_hv_tab[h]) h = (h + 1) & m;
  g_hv_tab[h] = i + 1;
}
static HvSlot *hv_find(int kind, int owner, const char *name, int create) {
  if (g_hv_tab_n != g_hv_n) {
    if (g_hv_tab) memset(g_hv_tab, 0, sizeof(int) * (size_t)g_hv_tab_cap);
    g_hv_tab_n = g_hv_n;
  }
  if (g_hv_tab) {
    unsigned m = (unsigned)g_hv_tab_cap - 1;
    for (unsigned h = hv_hash(kind, owner, name) & m; g_hv_tab[h]; h = (h + 1) & m) {
      HvSlot *e = &g_hv[g_hv_tab[h] - 1];
      if (e->kind == kind && e->owner == owner && sp_streq(e->name, name)) return e;
    }
  }
  if (!create) return NULL;
  SP_VEC_ENSURE(g_hv, g_hv_cap, g_hv_n + 1, 64);
  if (2 * (g_hv_n + 1) > g_hv_tab_cap) {
    g_hv_tab_cap = g_hv_tab_cap ? 2 * g_hv_tab_cap : 256;
    free(g_hv_tab);
    g_hv_tab = sp_xcalloc((size_t)g_hv_tab_cap, sizeof(int));
    for (int i = 0; i < g_hv_n; i++) hv_tab_put(i);
  }
  HvSlot *h = &g_hv[g_hv_n++];
  h->kind = kind; h->owner = owner; h->name = sp_xstrdup(name); h->cls = -1; h->bad = 0; h->writes = 0;
  hv_tab_put(g_hv_n - 1); g_hv_tab_n = g_hv_n;
  return h;
}
/* The hash operations a slot may be the receiver of, with their argument and
   block shapes. `[]=` / `store` are the writes. */
static int hv_op_ok(const NodeTable *nt, int call) {
  const char *nm = nt_str(nt, call, "name");
  if (!nm) return 0;
  int an; const int *av = nt_call_args(nt, call, &an);
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  int blk = nt_ref(nt, call, "block");
  int has_blk = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
  if (blk >= 0 && !has_blk) return 0;
  if ((is_store_alias(nm)) && an == 2 && !has_blk) return 2;
  if ((sp_streq(nm, "[]") || sp_streq(nm, "delete")) && an == 1 && !has_blk) return 1;
  if (sp_streq(nm, "fetch") && an == 1 && !has_blk) return 1;
  if (is_key_query(nm) && an == 1 && !has_blk) return 1;
  if ((is_len_alias(nm) || sp_streq(nm, "empty?") ||
       sp_streq(nm, "keys") || sp_streq(nm, "values") || sp_streq(nm, "clear")) && an == 0 && !has_blk) return 1;
  if (sp_streq(nm, "each_value") && an == 0 && has_blk) return 1;
  return 0;
}
static int hv_is_poly_hash(TyKind t) {
  return t == TY_STR_POLY_HASH || t == TY_SYM_POLY_HASH || t == TY_POLY_POLY_HASH;
}
static void hv_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  g_hv_building = 1;
  for (int i = 0; i < g_hv_n; i++) free(g_hv[i].name);
  g_hv_n = 0; g_hv_tab_n = -1;
  int n = nt->count;
  unsigned char *ok = sp_xcalloc((size_t)(n > 0 ? n : 1), 1);
  /* receivers of allowed operations, and the writes' value classes */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int r = nt_ref(nt, id, "receiver");
    if (r < 0) continue;
    NodeKind rk = nt_kind(nt, r);
    if (!nt_is_lvar_or_ivar_read_kind(rk)) continue;
    int op = hv_op_ok(nt, id);
    if (!op) continue;
    ok[r] = 1;
    if (op != 2) continue;
    int kind, owner, outside; const char *name;
    if (!hv_slot_key(c, r, &kind, &owner, &name, &outside)) continue;
    HvSlot *h = hv_find(kind, owner, name, 1);
    int a = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = nt_arr(nt, a, "arguments", &an);
    TyKind vt = infer_type(c, av[1]);
    h->writes++;
    /* a nil value would reach each_value / values as a NULL the loop body
       then calls on; a hash that ever stores nil stays boxed */
    if (!ty_is_object(vt)) { h->bad = 1; continue; }
    int vc = ty_object_class(vt);
    if (h->cls < 0) h->cls = vc;
    else if (h->cls != vc) h->bad = 1;
  }
  /* every other appearance of a slot: a read that is not such a receiver, or
     an assignment other than an empty `{}`, disqualifies it; an ivar named
     outside an instance method poisons the name */
  for (int id = 0; id < n; id++) {
    NodeKind k = nt_kind(nt, id);
    int is_read = (nt_is_lvar_or_ivar_read_kind(k));
    int is_ivw = (k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode ||
                  k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
                  k == NK_InstanceVariableTargetNode);
    int is_lvw = (nt_is_lvar_write_kind(k));
    if (!is_read && !is_ivw && !is_lvw) continue;
    int kind, owner, outside; const char *name;
    if (!hv_slot_key(c, id, &kind, &owner, &name, &outside)) {
      if (outside && name)
        for (int i = 0; i < g_hv_n; i++)
          if (g_hv[i].kind == 0 && sp_streq(g_hv[i].name, name)) g_hv[i].bad = 1;
      continue;
    }
    HvSlot *h = hv_find(kind, owner, name, 0);
    if (!h) continue;
    if (is_read) { if (!ok[id]) h->bad = 1; continue; }
    int v = (k == NK_InstanceVariableWriteNode || k == NK_LocalVariableWriteNode) ? nt_ref(nt, id, "value") : -1;
    int en = -1;
    if (v >= 0 && nt_kind(nt, v) == NK_HashNode) nt_arr(nt, v, "elements", &en);
    if (en != 0) h->bad = 1;
  }
  /* the name poisoning above only reaches slots already seen; do it again now
     that every slot exists */
  for (int id = 0; id < n; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_InstanceVariableReadNode && k != NK_InstanceVariableWriteNode) continue;
    int kind, owner, outside; const char *name;
    if (!hv_slot_key(c, id, &kind, &owner, &name, &outside) && outside && name)
      for (int i = 0; i < g_hv_n; i++)
        if (g_hv[i].kind == 0 && sp_streq(g_hv[i].name, name)) g_hv[i].bad = 1;
  }
  free(ok);
  g_hv_gen = g_narrow_gen;
  g_hv_nt = nt;
  g_hv_building = 0;
}
/* The class every value of the hash read by `recv` has, or -1. */
int hv_value_class(Compiler *c, int recv) {
  if (recv < 0 || g_hv_building) return -1;
  NodeKind rk = nt_kind(c->nt, recv);
  if (!nt_is_lvar_or_ivar_read_kind(rk)) return -1;
  if (g_hv_gen != g_narrow_gen || g_hv_nt != c->nt) hv_build(c);
  int kind, owner, outside; const char *name;
  if (!hv_slot_key(c, recv, &kind, &owner, &name, &outside)) return -1;
  HvSlot *h = hv_find(kind, owner, name, 0);
  if (!h || h->writes == 0) return -1;
  /* (a slot with writes is answered from its writes' value types over the
     program, kept per round (hv_build): an inferred type that asked it is
     kept only while nothing changes, as a store's value class may settle
     later in any scope) */
  IMEMO_DEP_GLOBAL();
  if (h->bad || h->cls < 0) return -1;
  /* the slot must actually be a boxed-value hash */
  if (kind == 0) {
    Scope *sc = comp_scope_of(c, recv);
    int iv = comp_ivar_index(&c->classes[sc->class_id], name);
    if (iv < 0 || !hv_is_poly_hash(c->classes[sc->class_id].ivar_types[iv])) return -1;
  }
  else {
    /* a parameter is assigned the caller's hash, which may hold values of
       any kind before the method stores its own: only a slot that starts
       as an empty `{}` here is known by its writes */
    LocalVar *lv = scope_local(&c->scopes[owner], name);
    if (!lv || lv->is_param || !hv_is_poly_hash(lv->type)) return -1;
  }
  return h->cls;
}
/* (the key is the whole 64-bit hash, which the table compares in place of the triple: in a 32-bit `long` two
   triples met, `(5, 10891, "")` and `(3, 9401, "")` among them, and one took the other's answer) */
static uint64_t narrow_key(int which, int cid, const char *ivname) {
  uint64_t h = UINT64_C(1469598103934665603) ^ (unsigned)which;
  h = (h * UINT64_C(1099511628211)) ^ (unsigned)cid;
  for (const char *p = ivname; p && *p; p++) h = (h * UINT64_C(1099511628211)) ^ (unsigned char)*p;
  return h & UINT64_C(0x7fffffffffffffff);
}
static int narrow_memo_get(uint64_t key, int *hit) {
  unsigned slot = (unsigned)(key % SP_NMEMO_SZ);
  if (g_nmemo[slot].gen == g_narrow_gen && g_nmemo[slot].key == key) { *hit = 1; return g_nmemo[slot].val; }
  *hit = 0; return 0;
}
static void narrow_memo_put(uint64_t key, int val) {
  if (an_pure_reads) return;
  unsigned slot = (unsigned)(key % SP_NMEMO_SZ);
  g_nmemo[slot].gen = g_narrow_gen; g_nmemo[slot].key = key; g_nmemo[slot].val = (signed char)val;
}

/* Unify the value type of every break/next that leaves the spliced body
   `node` (vp_each_jump: one of a nested loop or block binds there).
   TY_UNKNOWN if none carry a value. Mirrors codegen's ie_splice_value_ty so
   the inferred instance_exec result type matches the slot codegen sizes. */
typedef struct { Compiler *c; TyKind ty; } IeJumpTy;
static int ie_jump_ty(const NodeTable *nt, int jump, void *ud) {
  IeJumpTy *jt = ud;
  int a = nt_ref(nt, jump, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  /* `next *x` delivers the splat-built ARRAY, not the element type that
     infer_type reports for a SplatNode in an array literal; a bare `next`
     yields nil (`[1,2].map { |v| next if v == 1; v }` is [nil, 2]), and so
     does a bare `break`, which leaves a lambda with nil (#8277) */
  TyKind s = an == 0 ? TY_NIL : nt_kind(nt, av[0]) == NK_SplatNode ? TY_POLY_ARRAY : an_jump_value_ty(jt->c, av[0]);   /* (an empty `{}` or `[]`: boxed) */
  if (s != TY_UNKNOWN) jt->ty = jt->ty == TY_UNKNOWN ? s : ty_unify(jt->ty, s);
  return 0;
}
TyKind ie_block_break_next_ty(Compiler *c, int node) {
  IeJumpTy jt = { c, TY_UNKNOWN };
  vp_each_jump(c->nt, node, VJ_BREAK | VJ_NEXT, ie_jump_ty, &jt);
  return jt.ty;
}

/* The array kind a `next <v>` arm hands a `then` block's value slot, joined
   over every arm that binds to this block (one inside a nested loop, block or
   def binds there). Two kinds widen to the poly array, the one both convert
   to. An empty `[]` names no kind: it is built at the slot's kind (#3978). A
   splat delivers the array it builds. Anything but an array is left to the
   tail, as before. TY_UNKNOWN when no arm answers an array. */
static int then_array_kind_joins(TyKind t) {
  return t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY || t == TY_POLY_ARRAY;
}
typedef struct { Compiler *c; TyKind ty; } ThenNextArray;
static int then_next_array_add(const NodeTable *nt, int jump, void *ud) {
  ThenNextArray *na = ud;
  int a = nt_ref(nt, jump, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  if (an != 1) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  TyKind t = ak == NK_SplatNode ? TY_POLY_ARRAY : TY_UNKNOWN;
  if (ak == NK_ArrayNode) {
    int en = 0; nt_arr(nt, av[0], "elements", &en);
    if (en == 0) return 0;
  }
  if (t == TY_UNKNOWN) {
    t = infer_type(na->c, av[0]);
    if (!then_array_kind_joins(t)) return 0;
  }
  na->ty = na->ty == TY_UNKNOWN || na->ty == t ? t : TY_POLY_ARRAY;
  return 0;
}
static TyKind then_next_array_ty(Compiler *c, int body) {
  ThenNextArray na = { c, TY_UNKNOWN };
  vp_each_jump(c->nt, body, VJ_NEXT, then_next_array_add, &na);
  return na.ty;
}

/* The value of a `then` block is its tail, widened to the poly array when a
   `next` arm leaves the block with an array of another kind: the arm's value
   lands in the slot the tail is typed for, and only the poly array holds
   both. Under --int-overflow=promote the tail `[v, v * 2]` is a poly array
   while `next [v]` over the block parameter (an Integer, not widened) is an
   Integer array, so the slot took the tail's kind and the arm did not build.
   The codegen converts the odd one out at its assignment (#4747). */
/* Does a `next` binding to this `then` block (not one in a nested loop,
   block or def) leave with a value the tail's type cannot hold: one of
   another scalar kind, or a bare `next`'s nil? Its value is the block's,
   so the slot boxes it. */
/* (nil_fits: a bare `next`'s nil is the tail's own nil, an array's NULL) */
typedef struct { Compiler *c; TyKind tail; int nil_fits; } ThenNextScalar;
static int then_next_other_add(const NodeTable *nt, int jump, void *ud) {
  ThenNextScalar *ns = ud;
  int a = nt_ref(nt, jump, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  TyKind t = an == 1 ? infer_type(ns->c, av[0]) : TY_NIL;
  if (then_array_kind_joins(t) || t == TY_UNKNOWN) return 0;
  if (ns->nil_fits && t == TY_NIL) return 0;
  return ty_unify(t, ns->tail) != ns->tail || (t == TY_NIL && ns->tail != TY_NIL && ns->tail != TY_POLY);
}
static int then_next_other_scalar(Compiler *c, int body, TyKind tail, int nil_fits) {
  ThenNextScalar ns = { c, tail, nil_fits };
  return vp_each_jump(c->nt, body, VJ_NEXT, then_next_other_add, &ns);
}

TyKind then_block_value_ty(Compiler *c, int body, TyKind tail) {
  if (!then_array_kind_joins(tail)) {
    if (then_next_other_scalar(c, body, tail, 0)) return TY_POLY;
    /* an Array a `next` hands beside a tail of no array kind (nil, when
       the tail is a modifier `if` the `next` is the body of), or an empty
       `[]` / `{}` beside one of another kind (block_next_value_ty): the
       block answers either, which the box holds (the empty literal is
       built boxed). Left to the tail, `next [1] if c; nil` and `next []
       if c` answered nil. */
    TyKind a = then_next_array_ty(c, body);
    if (a == TY_UNKNOWN) {
      TyKind nx = block_next_value_ty(c, body);
      if (ty_is_array(nx) || ty_is_hash(nx) || nx == TY_POLY) return tail == TY_UNKNOWN ? tail : TY_POLY;
      return tail;
    }
    return tail == TY_UNKNOWN ? a : ty_unify(a, tail);
  }
  /* an array tail beside a `next` of a String, a Float or an Integer: only a
     box holds both (an arm's nil is the array's own) */
  if (then_next_other_scalar(c, body, tail, 1)) return TY_POLY;
  TyKind a = then_next_array_ty(c, body);
  if (a == TY_UNKNOWN || a == tail) return tail;
  return TY_POLY_ARRAY;
}


/* Post-backstop return re-derivation must not newly widen a return to poly
   (see infer_return_types); set only around analyze_program's post-pass. */

/* Does `root` hold a `break <value>` that leaves it (vp_each_jump: not one
   of a nested loop, block, lambda or scope)? A valued break makes the loop's
   value the break value rather than nil: without one a while or until
   answers nil (infer_uncached), and codegen gives a loop in value position a
   result slot only for one. */
static int break_has_value(const NodeTable *nt, int jump, void *ud) {
  (void)ud;
  int an = 0;
  nt_call_args(nt, jump, &an);
  return an > 0;
}
int loop_has_valued_break(Compiler *c, int root) {
  return vp_each_jump(c->nt, root, VJ_BREAK, break_has_value, NULL);
}

/* Does node v, a while or until with no `break v` of its own in its body or
   predicate, answer nil? Its type is TY_NIL (infer_uncached), and the nil
   facts take it as they take a `nil` literal. */
int loop_answers_nil(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  return v >= 0 && nt_is_while_or_until_kind(nt_kind(nt, v)) && !loop_has_valued_break(c, v);
}

/* Does the try e of a rescue modifier, typed nil, answer that nil on some
   path rather than only diverge? A value position of it -- through an if's,
   unless's or case's arms and a begin's body, rescues and else (never
   its ensure), so `(x if c)` and `(c ? x : y)` are asked arm by arm -- that is nil by absence (a missing
   else, `()`), a literal nil, a while or until with no `break v`
   (loop_answers_nil), a yield (or a `blk.call`) whose block answers nil, a
   read of an ivar nothing sets (ivar_never_set_in), or a call that reaches
   a method of the program's (call_reaches_program_method: one answering
   such a read, or a literal nil), or a `then` or File.open that answers
   its block's nil (file_open_answer_block). Any other nil-typed position is taken as
   one that diverges (a raise the folder has turned into a call); a walk
   that gives up answers yes, the boxed join. */
typedef struct { Compiler *c; int hit; } RmodNilWalk;
static int rmod_nil_leaf(const VpLeaf *l, void *ud) {
  RmodNilWalk *w = (RmodNilWalk *)ud;
  const NodeTable *nt = w->c->nt;
  int n = l->node;
  if (l->kind == VPK_NIL || l->kind == VPK_GAVE_UP) w->hit = 1;
  else if (l->kind == VPK_EXPR)
    w->hit = is_yield_or_blk_param_call(w->c, n) || nt_kind(nt, n) == NK_NilNode || loop_answers_nil(w->c, n) ||
             nt_kind(nt, n) == NK_InstanceVariableReadNode ||
             (nt_kind(nt, n) == NK_CallNode && call_reaches_program_method(w->c, n)) ||
             file_open_answer_block(w->c, n) >= 0 ||
             (nt_kind(nt, n) == NK_CallNode && nt_str(nt, n, "name") && is_then_alias(nt_str(nt, n, "name")) &&
              nt_ref(nt, n, "block") >= 0 && nt_kind(nt, nt_ref(nt, n, "block")) == NK_BlockNode);
  return w->hit;
}
int rescue_try_answers_nil(Compiler *c, int e) {
  RmodNilWalk w = { c, 0 };
  if (e >= 0) for_each_value_position(c->nt, e, VPS_IF | VPS_UNLESS | VPS_CASE | VPS_BEGIN, rmod_nil_leaf, &w);
  return w.hit;
}

/* Does loop statement `node` never complete normally: `while true` or
   `until false` (a `begin ... end while true` too) with no `break` of its
   own? It is left only by a `return`, a raise or a throw, so it answers no
   value where it stands: a method ending in one answers through its
   `return`s alone. A breaking or finite loop answers nil, or what a break
   carries, as CRuby does. */
int loop_never_completes(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = node >= 0 ? nt_kind(nt, node) : NK_NONE;
  if (!nt_is_while_or_until_kind(k)) return 0;
  int pred = nt_ref(nt, node, "predicate");
  NodeKind pk = pred >= 0 ? nt_kind(nt, pred) : NK_NONE;
  if (pk != (k == NK_WhileNode ? NK_TrueNode : NK_FalseNode)) return 0;
  int body = nt_ref(nt, node, "statements");
  return body < 0 || vp_first_jump(c->nt, body, VJ_BREAK) < 0;
}

/* A call is a break-wrapped iterator when it takes a literal block whose body
   has a top-level break and is either a receiver-bearing builtin iterator or
   a receiverless call resolving to a method of the program (an inline-able
   yielding method's body -- and so the block, at its yield sites -- is
   spliced at this call site, putting the wrapper's setjmp in exactly the
   right C scope). Not only inline-able yielding methods: a block given to any
   other method of the program runs as a proc in its own C function, where a
   bare C `break` does not compile, so it needs the wrapper too. Receiverless
   NON-methods (loop / catch / proc / lambda literals) run their own scopes
   and stay excluded, as does instance_exec/eval (handled inline). */
/* Whether the program's own `kept` (Range or Array), Enumerator or
   Enumerable defines `name`: the kept value would then answer the
   program's method, not the Enumerator's. */
static int kept_enum_reopen_defines(Compiler *c, int id, int kept, const char *name) {
  const int CLS[] = { kept, CORE_ENUMERATOR, CORE_ENUMERABLE, -1 };
  for (int i = 0; CLS[i] >= 0; i++) {
    int ci = comp_core_class(c, CLS[i]);
    if (ci >= 0 && call_target(c, id, ci, name, CT_OWN, NULL) >= 0) return 1;
  }
  return 0;
}
static int range_enum_reopen_defines(Compiler *c, int id, const char *name) {
  return kept_enum_reopen_defines(c, id, CORE_RANGE, name);
}
/* The walks with a block, and the argless readers, whose answer over the
   members laid out ahead is the Enumerator's answer */
static const char *const KEPT_WALK[] = {
  "map", "collect", "flat_map", "collect_concat", "select", "filter",
  "reject", "filter_map", "find", "detect", "find_index", "any?", "all?",
  "none?", "one?", "sum", "count", "min_by", "max_by", "minmax_by", "sort_by",
  "group_by", "partition", "each_with_object", "inject", "reduce",
  "take_while", "drop_while", "uniq", "min", "max", "minmax", "sort", NULL };
static const char *const KEPT_READ0[] = {
  "to_a", "entries", "sum", "count", "min", "max", "minmax", "sort",
  "tally", "uniq", "any?", "all?", "none?", "one?", NULL };
/* A blockless `n.times` / `a.upto(b)` / `b.downto(a)` answers an Enumerator
   (#<Enumerator: 7:times>). It keeps the counted Range it was built as only
   where it is the receiver of a call whose answer is the same over the
   Range as over the Enumerator: a walk with a block whose answer is not its
   receiver, or a reader that answers no Enumerator (not argless `first`:
   an empty Range answers its begin), and neither one the program defines
   on Range or Enumerator. Elsewhere -- a value kept, printed, compared or
   walked with #next -- the Range showed through. `with_index`,
   `with_object` and `each_with_index` stay, and `each { }` whose value is
   dropped: the desugars rewrite them on the Range (desugar_enum_named_call,
   desugar_int_enum_with_index). */
int an_int_step_range_chain(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int p = comp_recv_parent(c, id);
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_paren_single(nt, nt_ref(nt, p, "receiver")) != id ||
      nt_safe_nav(nt, p)) return 0;
  const char *pn = nt_str(nt, p, "name");
  /* the `to_a` hop a desugar puts under an Enumerator's walk (enum_recv)
     is not a reader: the walk answers this receiver */
  if (!pn || nt_str(nt, p, "enum_recv") || range_enum_reopen_defines(c, p, pn)) return 0;
  /* a Bignum limit walks past the Integer word, which a Range of words
     cannot hold: the Enumerator walks it (a boxed one that is a Bignum at
     run time is read by sp_int_step_range) */
  { int ia = nt_ref(nt, id, "arguments"), ac = 0; const int *av = ia >= 0 ? nt_arr(nt, ia, "arguments", &ac) : NULL;
    if (ac == 1 && infer_type(c, av[0]) == TY_BIGINT) return 0; }
  int pblk = nt_ref(nt, p, "block");
  int pac = 0; { int pa = nt_ref(nt, p, "arguments"); if (pa >= 0) nt_arr(nt, pa, "arguments", &pac); }
  if (sp_streq(pn, "with_index") || sp_streq(pn, "with_object") ||
      sp_streq(pn, "each_with_index")) return 1;
  /* a blockless map or select under one of those, or read out whole:
     `n.times.map.with_index { }`, whose Enumerator has no blockless map */
  if (pblk < 0 && pac == 0 && (is_map_alias(pn) ||
                               sp_streq(pn, "select") || sp_streq(pn, "filter") ||
                               sp_streq(pn, "reject") || sp_streq(pn, "flat_map") ||
                               sp_streq(pn, "filter_map"))) {
    int g = comp_recv_parent(c, p);
    if (g < 0 || nt_kind(nt, g) != NK_CallNode || nt_paren_single(nt, nt_ref(nt, g, "receiver")) != p ||
        nt_safe_nav(nt, g)) return 0;
    const char *gn = nt_str(nt, g, "name");
    int gblk = nt_ref(nt, g, "block");
    if (!gn || range_enum_reopen_defines(c, g, gn)) return 0;
    if ((sp_streq(gn, "with_index") || sp_streq(gn, "each_with_index") ||
         sp_streq(gn, "with_object") || sp_streq(gn, "each_with_object")) &&
        gblk >= 0 && nt_kind(nt, gblk) == NK_BlockNode) return 1;
    return gblk < 0 && nt_ref(nt, g, "arguments") < 0 &&
           (sp_streq(gn, "to_a") || sp_streq(gn, "entries"));
  }
  /* `each { }` answers its receiver: the Range only where that is dropped */
  if (sp_streq(pn, "each") && pblk >= 0 && nt_kind(nt, pblk) == NK_BlockNode)
    return comp_value_dropped(c, p);
  if (pblk >= 0 && nt_kind(nt, pblk) == NK_BlockNode) {
    for (int i = 0; KEPT_WALK[i]; i++) if (sp_streq(pn, KEPT_WALK[i])) return 1;
    return 0;
  }
  if (pblk >= 0) return 0;   /* a block argument (&blk) */
  if (pac == 0) {
    for (int i = 0; KEPT_READ0[i]; i++) if (sp_streq(pn, KEPT_READ0[i])) return 1;
    return 0;
  }
  /* first(n) / drop(n) answer an Array; inject(:+) its total. take(n)
     lays its Range out whole, where the Enumerator reads n members, and so
     does first(n) under a boxed limit, which may be a Bignum the Range
     cannot hold. */
  int boxed_lim = 0;
  { int ia = nt_ref(nt, id, "arguments"), ac = 0; const int *av = ia >= 0 ? nt_arr(nt, ia, "arguments", &ac) : NULL;
    boxed_lim = ac == 1 && infer_type(c, av[0]) == TY_POLY; }
  if (pac == 1 && sp_streq(pn, "first") && boxed_lim) return 0;
  if (pac == 1 && (sp_streq(pn, "first") || sp_streq(pn, "drop") ||
                   is_reduce_alias(pn))) return 1;
  return 0;
}

/* A blockless combination, permutation or their repeated forms on a boxed
   or poly Array answers an Enumerator (#<Enumerator: [3, 1, 2]:combination(2)>).
   It keeps the Array of tuples it lays out only where it is the receiver
   of a call whose answer is the same over that Array as over the
   Enumerator, as an_int_step_range_chain keeps a Range: a walk with a
   block that does not answer its receiver, a reader (`size` and `take(n)`
   too, which an Array answers alike), and `each { }` or
   `each_with_index { }` whose value is dropped. A blockless map or select
   (which the Enumerator has no blockless form of) and `each(&blk)` keep the
   Array as before. */
int an_blockless_tuples_kept(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int p = comp_recv_parent(c, id);
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_paren_single(nt, nt_ref(nt, p, "receiver")) != id ||
      nt_safe_nav(nt, p)) return 0;
  const char *pn = nt_str(nt, p, "name");
  /* nor is a `to_a` a desugar puts under a walk (made_to_a): the walk
     reads the Enumerator through it and may answer its source */
  if (!pn || nt_str(nt, p, "enum_recv") || nt_int(nt, p, "made_to_a", 0) ||
      kept_enum_reopen_defines(c, p, CORE_ARRAY, pn)) return 0;
  int pblk = nt_ref(nt, p, "block");
  int pac = 0; { int pa = nt_ref(nt, p, "arguments"); if (pa >= 0) nt_arr(nt, pa, "arguments", &pac); }
  int each = sp_streq(pn, "each"), ewi = sp_streq(pn, "each_with_index");
  if (pblk >= 0 && nt_kind(nt, pblk) == NK_BlockNode) {
    if (each || ewi) {
      if (comp_value_dropped(c, p)) return 1;
      return 0;
    }
    for (int i = 0; KEPT_WALK[i]; i++) if (sp_streq(pn, KEPT_WALK[i])) return 1;
    return 0;
  }
  /* a block argument (`each(&blk)`): only the Array's walk takes one */
  if (pblk >= 0) return each || ewi;
  if (pac == 0) {
    if (sp_streq(pn, "size")) return 1;
    for (int i = 0; KEPT_READ0[i]; i++) if (sp_streq(pn, KEPT_READ0[i])) return 1;
    /* a blockless map or select, which the Enumerator has no blockless
       form of: `combination(2).map.with_index { }` */
    return is_map_alias(pn) || sp_streq(pn, "select") ||
           sp_streq(pn, "filter") || sp_streq(pn, "reject") || sp_streq(pn, "flat_map") ||
           sp_streq(pn, "collect_concat") || sp_streq(pn, "filter_map");
  }
  return pac == 1 && (sp_streq(pn, "first") || sp_streq(pn, "take") || sp_streq(pn, "drop") ||
                      is_reduce_alias(pn) ||
                      sp_streq(pn, "any?") || sp_streq(pn, "all?") ||
                      sp_streq(pn, "none?") || sp_streq(pn, "one?"));
}

/* `poly.upto(lim [, exclusive])` whose receiver may be a String at run
   time: a limit that is a String or boxed, or the exclusive flag only
   String#upto takes. Its own emitter tests the receiver's tag
   (emit_poly_str_upto); with an Integer limit the Integer face keeps it.
   `poly.downto(lim)` with a limit that is boxed or a Bignum likewise: a
   Bignum receiver walks down boxed, where the Integer face converted it
   and raised RangeError (#12801). */
int an_poly_str_upto(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int a = nt_ref(nt, id, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  /* (downto too, which a Bignum receiver walks the same way down: no
     String#downto and no exclusive flag) */
  int down = name && sp_streq(name, "downto");
  if (!name || !(is_upto_name(name) || down) || recv < 0 || an < 1 || an > (down ? 1 : 2)) return 0;
  if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) return 0;
  if (nt_call_has_block_arg(nt, id)) return 0;
  if (infer_type(c, recv) != TY_POLY || an_user_defines_or_reads(c, name)) return 0;
  TyKind lt = infer_type(c, av[0]);
  return an == 2 || lt == TY_STRING || lt == TY_POLY || lt == TY_BIGINT;
}

int call_breaks(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode && !nt_is_super_kind(k)) return 0;
  int block = nt_ref(nt, id, "block");
  if (block < 0) return 0;
  NodeKind bk = nt_kind(nt, block);
  if (bk != NK_BlockNode) return 0;   /* not &proc / &:sym */
  /* a super call's block breaks out of the super call */
  if (k != NK_CallNode) return vp_first_jump(c->nt, nt_ref(nt, block, "body"), VJ_BREAK) >= 0;
  const char *name = nt_str(nt, id, "name");
  if (name && (is_instance_eval_family(name))) return 0;
  if (nt_ref(nt, id, "receiver") < 0 && comp_self_call_mi(c, id, name) < 0) {
    int pk[64], npk = ie_poly_classes_at(c, id, pk, 64), hit = 0;
    for (int i = 0; i < npk && !hit; i++)
      hit = call_target(c, id, pk[i], name, 0, NULL) >= 0;
    if (!hit) return 0;
  }
  return vp_first_jump(c->nt, nt_ref(nt, block, "body"), VJ_BREAK) >= 0;
}

/* CRuby (and lib/sp_pack.c) allows '<' / '>' endian modifiers only after
   sSiIlLqQjJ. Prism's pm_pack_parse already rejects invalid '!' / '_',
   double endianness, unknown directives, and overflowing repeat counts. */
static int an_pack_endian_mod_ok(char d, const char *start, const char *end) {
  if (strchr("sSiIlLqQjJ", d)) return 1;
  for (const char *q = start + 1; q < end; q++)
    if (*q == '<' || *q == '>') return 0;
  return 1;
}

/* str.unpack1(fmt) with a literal single-directive numeric format: the
   directive fixes the extracted value's type, so the result does not need
   to stay poly (`data[4, 4].unpack1('V')` reading a WAD header count in
   doom). Count/endian suffixes ("V2", "l<", "s>*") keep the first value's
   type. Only the numeric directives sp_str_unpack decodes qualify --
   integers to TY_INT, the float/double directives to TY_FLOAT;
   multi-directive, interpolated, and other formats stay TY_POLY. */
static TyKind an_unpack1_lit_type(const NodeTable *nt, int arg) {
  if (nt_kind(nt, arg) != NK_StringNode) return TY_POLY;
  const char *f = nt_str(nt, arg, "content");
  size_t flen = f ? nt_str_len(nt, arg, "content") : 0;
  if (!f || !flen || strlen(f) != flen) return TY_POLY;
  const char *p = f, *end = f + flen;
  pm_pack_type type;
  pm_pack_signed signed_type;
  pm_pack_endian endian;
  pm_pack_size size;
  pm_pack_length_type length_type;
  uint64_t length;
  pm_pack_encoding encoding = PM_PACK_ENCODING_START;
  if (pm_pack_parse(PM_PACK_VARIANT_UNPACK, &p, end, &type, &signed_type,
                    &endian, &size, &length_type, &length, &encoding) != PM_PACK_OK)
    return TY_POLY;
  if (p != end || !an_pack_endian_mod_ok(f[0], f, p)) return TY_POLY;
  /* `Q`/`q`/`j`/`J`, `i`/`I`, and `l!`/`L!` can exceed 32-bit or signed 64-bit
     sp_int bounds (#4588), so keep them boxed as TY_POLY. */
  if (type == PM_PACK_INTEGER &&
      (size == PM_PACK_SIZE_8 || size == PM_PACK_SIZE_16 ||
       size == PM_PACK_SIZE_SHORT || size == PM_PACK_SIZE_32))
    return TY_INT;
  if (type == PM_PACK_FLOAT) return TY_FLOAT;
  return TY_POLY;
}

static int an_unpack_lit_analyze(const NodeTable *nt, int arg, int target_int_bits, int *may_pad) {
  if (may_pad) *may_pad = 0;
  if (nt_kind(nt, arg) != NK_StringNode) return 0;
  const char *p = nt_str(nt, arg, "content");
  size_t flen = p ? nt_str_len(nt, arg, "content") : 0;
  /* a NUL in the format is an unknown directive */
  if (!p || !flen || strlen(p) != flen) return 0;
  const char *end = p + flen;
  pm_pack_encoding encoding = PM_PACK_ENCODING_START;
  while (p < end) {
    const char *start = p;
    pm_pack_type type;
    pm_pack_signed signed_type;
    pm_pack_endian endian;
    pm_pack_size size;
    pm_pack_length_type length_type;
    uint64_t length;
    if (pm_pack_parse(PM_PACK_VARIANT_UNPACK, &p, end, &type, &signed_type,
                      &endian, &size, &length_type, &length, &encoding) != PM_PACK_OK)
      return 0;
    if (!an_pack_endian_mod_ok(start[0], start, p)) return 0;
    if (type == PM_PACK_UTF8) continue;
    if (type != PM_PACK_INTEGER) return 0;
    if (size != PM_PACK_SIZE_8 && size != PM_PACK_SIZE_16 &&
        size != PM_PACK_SIZE_SHORT && size != PM_PACK_SIZE_INT &&
        size != PM_PACK_SIZE_32)
      return 0;
    if (target_int_bits == 32 && signed_type == PM_PACK_UNSIGNED &&
        (size == PM_PACK_SIZE_32 || size == PM_PACK_SIZE_INT))
      return 0;
    if (length_type != PM_PACK_LENGTH_MAX && may_pad) *may_pad = 1;
  }
  return 1;
}

/* str.unpack(fmt) with a literal format of integer directives whose values
   an Integer slot holds (32 bits or fewer, or UTF-8 codepoints), each with
   its count or `*`: an Integer Array, a slot the String is too short for
   nil (sp_str_unpack_ints). The modifiers are those CRuby takes after
   sSiIlL, less `_` / `!` on l and L, which make them 64-bit. A 32-bit
   target's sp_int tops out at 2**31-1, so a format with L, N, V or I stays
   boxed there, where the runtime makes a larger value a Bignum.
   Any other format keeps the boxed Array. */
static TyKind an_unpack_lit_type(const NodeTable *nt, int arg) {
  if (nt_kind(nt, arg) != NK_StringNode) return TY_POLY_ARRAY;
  const char *p = nt_str(nt, arg, "content");
  return p && an_unpack_lit_analyze(nt, arg, sp_target_int_bits, NULL) ? TY_INT_ARRAY : TY_POLY_ARRAY;
}

int an_unpack_lit_may_pad(const NodeTable *nt, int arg) {
  extern int sp_target_int_bits;
  int pad = 0;
  return an_unpack_lit_analyze(nt, arg, sp_target_int_bits, &pad) ? pad : 0;
}

/* Whether every element written into the poly-array ivar `@<ivname>` of class
   `cid` is an int-returning kind: a bound method (a dispatch-table entry, called
   with an int arg returns int), an int array, an int, or nil filler. Mirrors
   legacy's cls_ivar_observed_types check in poly_index_narrow_int. */
/* Classify a value type stored as an element of a dispatch/data table:
   1 = int-returning when indexed/called (int bit, int array get, bound
   method/proc call, or a poly assumed to be such a callable); 2 = neutral
   filler (nil/unknown); 0 = a clearly non-int kind. */
/* The walk of a table's elements through locals and conditionals, a
   depth-first walk over the locals that finds each group of locals reading
   one another (Tarjan's strongly connected components): every local of a
   group reaches the same writes, so the group's verdict is each one's, and
   each local is walked once. idx: a local's visit number while it is in a
   group not yet closed (-1 once it is closed); stk: those locals; low: the
   least visit number the walk reached (-1 when it went deeper than it
   keeps); deps: the owners whose types the walk read (the memo's keys,
   imemo_owner_ver; TLV_ANY: every type), which a kept verdict is checked
   against; refs: the kept verdicts it took, each as the put it was (a
   chain of locals would copy every earlier link's owners into each
   verdict); one visit budget for a table's whole check, charged per write
   and per boxed value visited. */
typedef struct { const LocalVar *lv; unsigned seq; } TlvRef;
typedef struct {
  int budget, depth, low, nvis;
  const LocalVar **hk; int *hv; int hcap, hn;
  const LocalVar **stk; int nstk, stkcap;
  int *deps; int ndeps, depcap, dfloor;
  TlvRef *refs; int nrefs, refcap;
} TableWalk;
static void table_walk_dep(TableWalk *tw, int sc) {
  if (tw->ndeps > tw->dfloor && tw->deps[tw->ndeps - 1] == sc) return;   /* (not into an outer local's) */
  if (tw->ndeps == tw->depcap) {
    tw->depcap = tw->depcap ? tw->depcap * 2 : 64;
    tw->deps = sp_xrealloc(tw->deps, sizeof *tw->deps * (size_t)tw->depcap);
  }
  tw->deps[tw->ndeps++] = sc;
}
#define TLV_ANY INT_MIN
/* (a node of no scope is the program's, whose moves every kept verdict is checked against) */
static void table_walk_dep_node(Compiler *c, TableWalk *tw, int node) {
  int sc = node >= 0 && node < c->node_cap && c->nscope ? c->nscope[node] : TLV_ANY;
  if (sc >= 0 || sc == TLV_ANY) table_walk_dep(tw, sc);
}
static int *table_walk_slot(TableWalk *tw, const LocalVar *lv, int add) {
  if (add && 2 * (tw->hn + 1) > tw->hcap) {
    int oc = tw->hcap; const LocalVar **ok = tw->hk; int *ov = tw->hv;
    tw->hcap = oc ? oc * 2 : 64; tw->hn = 0;
    tw->hk = sp_xcalloc((size_t)tw->hcap, sizeof *tw->hk);
    tw->hv = sp_xcalloc((size_t)tw->hcap, sizeof *tw->hv);
    for (int i = 0; i < oc; i++) if (ok[i]) *table_walk_slot(tw, ok[i], 1) = ov[i];
    free(ok); free(ov);
  }
  if (!tw->hcap) return NULL;
  unsigned h = (unsigned)((uintptr_t)lv >> 4) & (unsigned)(tw->hcap - 1);
  while (tw->hk[h] && tw->hk[h] != lv) h = (h + 1) & (unsigned)(tw->hcap - 1);
  if (!tw->hk[h]) {
    if (!add) return NULL;
    tw->hk[h] = lv; tw->hn++;
  }
  return &tw->hv[h];
}
static void table_walk_free(TableWalk *tw) { free(tw->hk); free(tw->hv); free(tw->stk); free(tw->deps); free(tw->refs); }
/* Each local's verdict, kept over every table's check: an unrolled setup
   storing one local at every site, or into many tables, walked its every
   write per site. A verdict does not depend on the table asking, only on the
   types its walk read, which move between two tables' checks of one round
   (a return a re-narrow round reset and re-derives later in it): it is kept
   with the owners it read, the type edit count its walk began at and the
   kept verdicts it took (as the puts they were), and taken while none of
   those owners has moved since and each verdict it took stands, unchanged
   (a lookup that reads what the walk cannot name: while no type has moved). */
static struct {
  unsigned gen; const NodeTable *nt; int cnt;
  const LocalVar **keys; signed char *vals; unsigned long *stamp, *vat; unsigned *seq;
  int *dofs, *dlen, *rofs, *rlen; unsigned *vis; int cap, n;
  int *pool; int npool, poolcap;
  TlvRef *rpool; int nrpool, rpoolcap;
  unsigned nseq, vgen;
  int *grp; unsigned long *gvat; int ngrp, gcap;   /* (a Tarjan group's members share one verdict: checked once for all) */
  int *vstk, *vidx; int vcap;
} g_tlv;
#define TLV_UNCHECKED ULONG_MAX
static void table_lv_sync(Compiler *c) {
  if (g_tlv.gen == g_narrow_gen && g_tlv.nt == c->nt && g_tlv.cnt == c->nt->count) return;
  if (g_tlv.cap) memset(g_tlv.keys, 0, sizeof *g_tlv.keys * (size_t)g_tlv.cap);
  g_tlv.n = 0; g_tlv.npool = 0; g_tlv.nrpool = 0; g_tlv.ngrp = 0; g_tlv.gen = g_narrow_gen; g_tlv.nt = c->nt; g_tlv.cnt = c->nt->count;
}
/* (a state a pass put back, owners' versions with it: infer_memo_forget_since) */
static void table_lv_forget_since(unsigned long at) {
  for (int h = 0; h < g_tlv.cap; h++)
    if (g_tlv.keys[h] && g_tlv.stamp[h] >= at)
      g_tlv.dlen[h] = -1, g_tlv.stamp[h] = 0, g_tlv.vat[h] = TLV_UNCHECKED, g_tlv.gvat[g_tlv.grp[h]] = TLV_UNCHECKED;
}
static int table_lv_find(const LocalVar *lv) {
  if (!g_tlv.cap) return -1;
  for (unsigned h = (unsigned)((uintptr_t)lv >> 4) & (unsigned)(g_tlv.cap - 1);; h = (h + 1) & (unsigned)(g_tlv.cap - 1)) {
    if (!g_tlv.keys[h]) return -1;
    if (g_tlv.keys[h] == lv) return (int)h;
  }
}
/* Does slot h's verdict stand: its owners unmoved, and every verdict it
   took (and theirs) standing as the put it took? Walked without recursion,
   a chain being as long as the program's; one that stands is not walked
   again until a type moves. */
/* (checked at edit count e, itself or its group) */
static int table_lv_checked(int h, unsigned long e) {
  return g_tlv.vat[h] == e || g_tlv.gvat[g_tlv.grp[h]] == e;
}
static int table_lv_stands(int h0) {
  unsigned long e = comp_ty_edits;
  if (table_lv_checked(h0, e)) return 1;
  unsigned g = ++g_tlv.vgen;
  int n = 0;
  #define TLV_VPUSH(h) do { \
    if (n == g_tlv.vcap) { \
      g_tlv.vcap = g_tlv.vcap ? g_tlv.vcap * 2 : 64; \
      g_tlv.vstk = sp_xrealloc(g_tlv.vstk, sizeof *g_tlv.vstk * (size_t)g_tlv.vcap); \
      g_tlv.vidx = sp_xrealloc(g_tlv.vidx, sizeof *g_tlv.vidx * (size_t)g_tlv.vcap); \
    } \
    g_tlv.vstk[n] = (h); g_tlv.vidx[n++] = -1; g_tlv.vis[h] = g; } while (0)
  TLV_VPUSH(h0);
  while (n) {
    int t = g_tlv.vstk[n - 1];
    if (g_tlv.vidx[n - 1] < 0) {
      if (!imemo_owners_stand(g_tlv.dlen[t] > 0 ? g_tlv.pool + g_tlv.dofs[t] : NULL, g_tlv.dlen[t], g_tlv.stamp[t])) return 0;
      g_tlv.vidx[n - 1] = 0;
    }
    if (g_tlv.vidx[n - 1] < g_tlv.rlen[t]) {
      const TlvRef *r = &g_tlv.rpool[g_tlv.rofs[t] + g_tlv.vidx[n - 1]++];
      int hr = table_lv_find(r->lv);
      if (hr < 0 || g_tlv.seq[hr] != r->seq) return 0;
      if (table_lv_checked(hr, e)) continue;   /* (stands: one two verdicts took, a diamond, checked once) */
      if (g_tlv.vis[hr] == g) return 0;   /* (on the walk's stack: a cycle) */
      TLV_VPUSH(hr);
      continue;
    }
    g_tlv.vat[t] = e; g_tlv.gvat[g_tlv.grp[t]] = e; n--;
  }
  #undef TLV_VPUSH
  return 1;
}
/* The kept verdict of lv while it stands, noted as taken by the walk; -1
   when there is none */
static int table_lv_get(const LocalVar *lv, TableWalk *tw) {
  int h = table_lv_find(lv);
  if (h < 0 || !table_lv_stands(h)) return -1;
  if (tw->nrefs == tw->refcap) {
    tw->refcap = tw->refcap ? tw->refcap * 2 : 32;
    tw->refs = sp_xrealloc(tw->refs, sizeof *tw->refs * (size_t)tw->refcap);
  }
  tw->refs[tw->nrefs++] = (TlvRef){ lv, g_tlv.seq[h] };
  return g_tlv.vals[h];
}
static int table_lv_slot(const LocalVar *lv) {
  if (2 * (g_tlv.n + 1) > g_tlv.cap) {
    int oc = g_tlv.cap; const LocalVar **ok = g_tlv.keys; signed char *ov = g_tlv.vals;
    unsigned long *os = g_tlv.stamp, *ova = g_tlv.vat; unsigned *oq = g_tlv.seq, *ovi = g_tlv.vis;
    int *oo = g_tlv.dofs, *ol = g_tlv.dlen, *oro = g_tlv.rofs, *orl = g_tlv.rlen, *og = g_tlv.grp;
    g_tlv.cap = oc ? oc * 2 : 64; g_tlv.n = 0;
    g_tlv.keys = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.keys);
    g_tlv.vals = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.vals);
    g_tlv.stamp = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.stamp);
    g_tlv.dofs = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.dofs);
    g_tlv.dlen = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.dlen);
    g_tlv.vat = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.vat);
    g_tlv.seq = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.seq);
    g_tlv.vis = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.vis);
    g_tlv.rofs = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.rofs);
    g_tlv.rlen = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.rlen);
    g_tlv.grp = sp_xcalloc((size_t)g_tlv.cap, sizeof *g_tlv.grp);
    for (int i = 0; i < oc; i++) if (ok[i]) {
      int h = table_lv_slot(ok[i]);
      g_tlv.vals[h] = ov[i]; g_tlv.stamp[h] = os[i]; g_tlv.dofs[h] = oo[i]; g_tlv.dlen[h] = ol[i];
      g_tlv.vat[h] = ova[i]; g_tlv.seq[h] = oq[i]; g_tlv.vis[h] = ovi[i]; g_tlv.rofs[h] = oro[i]; g_tlv.rlen[h] = orl[i];
      g_tlv.grp[h] = og[i];
    }
    free(ok); free(ov); free(os); free(oo); free(ol); free(ova); free(oq); free(ovi); free(oro); free(orl); free(og);
  }
  unsigned h = (unsigned)((uintptr_t)lv >> 4) & (unsigned)(g_tlv.cap - 1);
  while (g_tlv.keys[h] && g_tlv.keys[h] != lv) h = (h + 1) & (unsigned)(g_tlv.cap - 1);
  if (!g_tlv.keys[h]) { g_tlv.n++; g_tlv.keys[h] = lv; }
  return (int)h;
}
static int table_dep_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
/* The owners a walk read (deps[0..n), repeats allowed), each once, as a
   slice of the pool: its length in *nd (-1: TLV_ANY among them), its
   offset returned */
static int table_lv_deps(const int *deps, int n, int *nd_out) {
  *nd_out = 0;
  if (n <= 0) return g_tlv.npool;
  if (g_tlv.npool + n > g_tlv.poolcap) {
    while (g_tlv.npool + n > g_tlv.poolcap) g_tlv.poolcap = g_tlv.poolcap ? g_tlv.poolcap * 2 : 1024;
    g_tlv.pool = sp_xrealloc(g_tlv.pool, sizeof *g_tlv.pool * (size_t)g_tlv.poolcap);
  }
  int *d = g_tlv.pool + g_tlv.npool, nd = 0;
  memcpy(d, deps, sizeof *d * (size_t)n);
  qsort(d, (size_t)n, sizeof *d, table_dep_cmp);
  for (int i = 0; i < n; i++) if (!nd || d[nd - 1] != d[i]) d[nd++] = d[i];
  if (nd && d[0] == TLV_ANY) { *nd_out = -1; return g_tlv.npool; }
  int ofs = g_tlv.npool;
  g_tlv.npool += nd; *nd_out = nd;
  return ofs;
}
static int table_ref_cmp(const void *a, const void *b) {
  const TlvRef *x = a, *y = b;
  if (x->lv != y->lv) return (uintptr_t)x->lv < (uintptr_t)y->lv ? -1 : 1;
  return (x->seq > y->seq) - (x->seq < y->seq);
}
/* The verdicts a walk took (refs[0..n), repeats allowed), each once, as a
   slice of the ref pool: its length in *nr, its offset returned */
static int table_lv_refs(const TlvRef *refs, int n, int *nr_out) {
  *nr_out = 0;
  if (n <= 0) return g_tlv.nrpool;
  if (g_tlv.nrpool + n > g_tlv.rpoolcap) {
    while (g_tlv.nrpool + n > g_tlv.rpoolcap) g_tlv.rpoolcap = g_tlv.rpoolcap ? g_tlv.rpoolcap * 2 : 256;
    g_tlv.rpool = sp_xrealloc(g_tlv.rpool, sizeof *g_tlv.rpool * (size_t)g_tlv.rpoolcap);
  }
  TlvRef *r = g_tlv.rpool + g_tlv.nrpool;
  int nr = 0;
  memcpy(r, refs, sizeof *r * (size_t)n);
  qsort(r, (size_t)n, sizeof *r, table_ref_cmp);
  for (int i = 0; i < n; i++) if (!nr || r[nr - 1].lv != r[i].lv || r[nr - 1].seq != r[i].seq) r[nr++] = r[i];
  int ofs = g_tlv.nrpool;
  g_tlv.nrpool += nr; *nr_out = nr;
  return ofs;
}
/* Keep lv's verdict with its pool slice of scopes and the type edit count
   its walk began at */
/* A new group's index, its check not made yet */
static int table_lv_group(void) {
  if (g_tlv.ngrp == g_tlv.gcap) {
    g_tlv.gcap = g_tlv.gcap ? g_tlv.gcap * 2 : 256;
    g_tlv.gvat = sp_xrealloc(g_tlv.gvat, sizeof *g_tlv.gvat * (size_t)g_tlv.gcap);
  }
  g_tlv.gvat[g_tlv.ngrp] = TLV_UNCHECKED;
  return g_tlv.ngrp++;
}
static void table_lv_put(const LocalVar *lv, int v, int ofs, int nd, int rofs, int nr, unsigned long stamp, int grp) {
  int h = table_lv_slot(lv);
  g_tlv.grp[h] = grp;
  g_tlv.vals[h] = (signed char)v; g_tlv.stamp[h] = stamp;
  g_tlv.dofs[h] = ofs; g_tlv.dlen[h] = nd; g_tlv.rofs[h] = rofs; g_tlv.rlen[h] = nr;
  g_tlv.seq[h] = ++g_tlv.nseq; g_tlv.vat[h] = TLV_UNCHECKED;
}
static int table_elem_int_returning_d(Compiler *c, int node, TableWalk *tw);
static int table_elem_int_returning(Compiler *c, int node, TableWalk *tw) {
  tw->depth = 0; tw->low = INT_MAX;
  int k = table_elem_int_returning_d(c, node, tw);
  /* (a group left open went deeper than the walk keeps: walked again) */
  while (tw->nstk) *table_walk_slot(tw, tw->stk[--tw->nstk], 0) = -1;
  return k;
}
/* A local other than a parameter read as a table element: one when each of
   its writes is a plain one of a value that is, whatever type the read has
   so far (a write later in the source, carried back by a loop, may not be in
   it yet). A read of a local of the group being walked adds nothing: the
   group's verdict holds its writes (`e = k == 0 ? method(:peek) : e`). */
/* The define_method blocks that close over each def's locals
   (Scope.env_host), as lists: kid[nscopes + h] is host h's first, kid[b]
   the one after b; -1 ends them. Remade when the scopes move. */
static struct { int *kid; int n; unsigned sm, edit; } g_envk;
static const int *table_env_kids(Compiler *c) {
  if (g_envk.kid && g_envk.n == c->nscopes && g_envk.sm == comp_scope_index_gen() && g_envk.edit == c->scope_edit_gen)
    return g_envk.kid;
  int n = c->nscopes;
  g_envk.kid = sp_xrealloc(g_envk.kid, sizeof *g_envk.kid * (size_t)(2 * n + 1));
  for (int i = 0; i < 2 * n + 1; i++) g_envk.kid[i] = -1;
  for (int b = n - 1; b >= 0; b--) {
    int h = c->scopes[b].env_host - 1;
    if (h >= 0 && h < n && h != b) { g_envk.kid[b] = g_envk.kid[n + h]; g_envk.kid[n + h] = b; }
  }
  g_envk.n = n; g_envk.sm = comp_scope_index_gen(); g_envk.edit = c->scope_edit_gen;
  return g_envk.kid;
}
static int table_local_int_returning(Compiler *c, Scope *s, LocalVar *lv, const char *nm, TableWalk *tw) {
  const NodeTable *nt = c->nt;
  int *at = table_walk_slot(tw, lv, 0);
  if (at && *at >= 0) { if (*at < tw->low) tw->low = *at; return 2; }
  int kept = table_lv_get(lv, tw);
  if (kept >= 0) return kept;
  if (tw->depth == 64) { tw->low = -1; return 0; }
  int me = tw->nvis++, outer_low = tw->low, d0 = tw->ndeps, r0 = tw->nrefs, outer_floor = tw->dfloor;
  unsigned long st0 = comp_ty_edits;   /* (a type the walk itself moves does not count as read before it) */
  tw->dfloor = d0;
  *table_walk_slot(tw, lv, 1) = me;
  if (tw->nstk == tw->stkcap) {
    tw->stkcap = tw->stkcap ? tw->stkcap * 2 : 32;
    tw->stk = sp_xrealloc(tw->stk, sizeof *tw->stk * (size_t)tw->stkcap);
  }
  tw->stk[tw->nstk++] = lv;
  tw->low = INT_MAX; tw->depth++;
  /* (every write that assigns this local: its scope's, a block's, or a
     define_method block's that closes over it, Scope.env_host: in the
     owner's scope and those blocks'; a cell some other closure shares,
     found by name as ibx_local_never_nil finds them. Each write looked at
     is charged, another local's of the name too.) */
  int sc = lv->owner >= 0 && lv->owner < c->nscopes ? lv->owner : (int)(s - c->scopes), k = 2, any = 0;
  int env = c->scopes[sc].has_env_child, by_name = !env && (lv->is_cell || s->env_host > 0);
  const int *kid = env ? table_env_kids(c) : NULL;
  for (int ks = sc; ks >= 0 && k; ks = env ? kid[ks == sc ? c->nscopes + sc : ks] : -1)
    for (int w = by_name ? comp_lvw_first(c, nm) : comp_lvw_first_sc(c, ks, nm); w >= 0 && k;
         w = by_name ? comp_lvw_next(c, w) : comp_lvw_next_sc(c, w)) {
      if (--tw->budget < 0) { k = 0; break; }
      const char *wn = nt_str(nt, w, "name");
      Scope *ws = comp_scope_of(c, w);
      if (!wn || !sp_streq(wn, nm) || !ws || scope_local(ws, nm) != lv) continue;
      int wk = nt_kind(nt, w) == NK_LocalVariableWriteNode ? table_elem_int_returning_d(c, nt_ref(nt, w, "value"), tw) : 0;
      if (wk == 0) k = 0;
      else if (wk == 1) k = 1;
      any = 1;
    }
  tw->depth--;
  if (!any) k = 0;
  /* (the first local of a group closes it, with its verdict for each; one
     out of budget holds only for this walk) */
  if (tw->low >= me) {
    const LocalVar *m;
    int nd = 0, nr = 0;
    int ofs = tw->budget >= 0 && !an_pure_reads ? table_lv_deps(tw->ndeps > d0 ? tw->deps + d0 : NULL, tw->ndeps - d0, &nd) : -1;
    int rofs = ofs >= 0 ? table_lv_refs(tw->nrefs > r0 ? tw->refs + r0 : NULL, tw->nrefs - r0, &nr) : -1;
    int grp = ofs >= 0 ? table_lv_group() : -1;
    do {
      m = tw->stk[--tw->nstk];
      *table_walk_slot(tw, m, 0) = -1;
      if (ofs >= 0) table_lv_put(m, k, ofs, nd, rofs, nr, st0, grp);
    } while (m != lv);
    tw->low = INT_MAX;
  }
  if (outer_low < tw->low) tw->low = outer_low;
  tw->dfloor = outer_floor;
  return k;
}
/* A boxed conditional as a table element (`k == 0 ? method(:peek) : @ram`),
   or a plain write of one (`@fetch[a] = @last = ...`): each arm's value is
   classified as an element of its own. */
typedef struct { Compiler *c; int root, k; TableWalk *tw; } TableArms;
static int table_arm_int_returning(const VpLeaf *leaf, void *ud) {
  TableArms *a = ud;
  if (leaf->kind == VPK_NIL) return 0;
  int k = leaf->kind == VPK_EXPR && leaf->node != a->root
            ? table_elem_int_returning_d(a->c, leaf->node, a->tw) : 0;
  if (k == 0) { a->k = 0; return 1; }
  if (k == 1) a->k = 1;
  return 0;
}
static int table_kind_may_be_entry(TyKind t) {
  return t == TY_POLY || t == TY_UNKNOWN || t == TY_NIL || t == TY_INT || t == TY_INT_ARRAY
      || t == TY_METHOD || t == TY_PROC;
}
/* Whether a receiverless (or self) call of a method of the program
   answers something no dispatch entry is: a String, a box, or an answer
   not typed yet */
static int table_call_ret_no_entry(Compiler *c, int node, TableWalk *tw) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, node, "receiver");
  const char *nm = nt_str(nt, node, "name");
  if (!nm || (r >= 0 && nt_kind(nt, r) != NK_SelfNode) || nt_ref(nt, node, "block") >= 0) return 0;
  Scope *s = comp_scope_of(c, node);
  if (!s || s->class_id < 0 || s->is_cmethod) return 0;
  int mi = comp_name_responder(c, s->class_id, nm, 0);
  if (mi < 0) return 0;
  table_walk_dep(tw, mi);
  TyKind rt = c->scopes[mi].ret;
  /* (a box counts as none, as a typed call answering one does below; an
     answer not typed yet is none either: a pass that types the program
     again may not come back to the read it narrowed) */
  return rt != TY_NIL && (rt == TY_UNKNOWN || rt == TY_POLY || !table_kind_may_be_entry(rt));
}
static int table_elem_int_returning_d(Compiler *c, int node, TableWalk *tw) {
  const NodeTable *nt = c->nt;
  int is_local = nt_kind(nt, node) == NK_LocalVariableReadNode;
  if (is_local) {
    const char *nm = nt_str(nt, node, "name");
    Scope *s = comp_scope_of(c, node);
    LocalVar *lv = nm && s ? scope_local(s, nm) : NULL;
    if (!lv) return 0;
    if (!lv->is_param && !lv->is_block_param) {
      /* (a local its writes made a row of Integers may have grown other
         elements since, `x = [1]; x << "b"`: its type says so) */
      TyKind lt = lv->type, rt = comp_ntype(c, node);
      table_walk_dep(tw, lv->owner); table_walk_dep_node(c, tw, node);
      if (!table_kind_may_be_entry(lt) || !table_kind_may_be_entry(rt)) return 0;
      return table_local_int_returning(c, s, lv, nm, tw);
    }
  }
  TyKind vt = comp_ntype(c, node);
  table_walk_dep_node(c, tw, node);
  /* (a `method(:m)` of a method the program has answers what m answers: an Integer, or anything; one not typed yet
     is taken as the table's, an Integer, until it is) */
  if (vt == TY_METHOD && is_method_obj_call(c, node)) {
    /* (the lookup reads what the receiver's type, `x.method(:m)`, and the
       program's shape make of the name: the owners the memo notes) */
    int dep[IMEMO_DEPS], rec = imemo_sub_open();
    int mi = method_obj_target_mi(c, node);
    int nd = imemo_sub_close(rec, dep);
    if (nd < 0) table_walk_dep(tw, TLV_ANY);
    for (int i = 0; i < nd; i++) table_walk_dep(tw, dep[i]);
    if (mi >= 0) {
      TyKind rt = c->scopes[mi].ret;
      table_walk_dep(tw, mi);
      return rt == TY_INT || rt == TY_UNKNOWN ? 1 : rt == TY_NIL ? 2 : 0;
    }
  }
  if (vt == TY_INT || vt == TY_INT_ARRAY || vt == TY_METHOD || vt == TY_PROC)
    return 1;
  /* a box is taken for a dispatch entry only as a parameter or a block's,
     handed one (`@fetch[a] = peek`), or a conditional whose every arm is one:
     a method's answer that is boxed may be any Array, whose element the
     narrowed read unboxed as 0 */
  if (vt == TY_POLY) {
    if (--tw->budget < 0) return 0;
    if (is_local) return 1;
    TableArms a = { c, node, 2, tw };
    for_each_value_position(nt, node, VP_WRITES | VPS_ALL, table_arm_int_returning, &a);
    return a.k;
  }
  /* (a call of the program's own method not typed here yet, as a pass
     that types the body again leaves it, answers what the method answers:
     a String or a box is no entry, whatever the walk takes it for) */
  if (vt == TY_UNKNOWN && nt_kind(nt, node) == NK_CallNode && table_call_ret_no_entry(c, node, tw)) return 0;
  if (vt == TY_NIL || vt == TY_UNKNOWN) return 2;
  return 0;
}

/* Does code in scope s reach the ivars of an instance of class cid: a
   method of cid, of an ancestor, of a descendant (an instance of which the
   read may hold), or of a module, which any of them may include or an
   instance may extend. A sibling class's store writes another object's
   ivar, and so does a module's own singleton method, the module's. */
static int ivar_scope_reaches(Compiler *c, int cid, const Scope *s) {
  if (!s) return 0;
  int w = s->class_id;
  if (w == cid) return 1;
  if (w < 0 || w >= c->nclasses) return 0;
  if (comp_class_is_module(c, &c->classes[w])) return !s->is_cmethod || s->is_module_function;
  return is_descendant(c, w, cid) || is_descendant(c, cid, w);
}

static int ivar_array_elems_int_returning_impl(Compiler *c, int cid, const char *ivname) {
  const NodeTable *nt = c->nt;
  int saw = 0;
  TableWalk tw __attribute__((cleanup(table_walk_free))) = { .budget = 1 << 20 };
  table_lv_sync(c);
  for (int id = 0; id < nt->count; id++) {
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k == NK_NONE) continue;
    /* element write `@ivar[i] = v` */
    if (ty_k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || (!sp_streq(nm, "[]=") && !sp_streq(nm, "store"))) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0) continue;
      NodeKind rk = nt_kind(nt, recv);
      if (rk != NK_InstanceVariableReadNode) continue;
      const char *rn = nt_str(nt, recv, "name");
      if (!rn || !sp_streq(rn, ivname)) continue;
      Scope *s = comp_scope_of(c, id);
      if (!ivar_scope_reaches(c, cid, s)) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      if (an < 2) continue;
      int k = table_elem_int_returning(c, av[1], &tw);
      if (k == 0) return 0;
      if (k == 1) saw = 1;
      continue;
    }
    /* whole-ivar write `@ivar = [..]` / `@ivar = [x] * n` */
    if (ty_k == NK_InstanceVariableWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, ivname)) continue;
      Scope *s = comp_scope_of(c, id);
      if (!ivar_scope_reaches(c, cid, s)) continue;
      int v = nt_ref(nt, id, "value");
      if (v < 0) continue;
      NodeKind vk = nt_kind(nt, v);
      int arr = -1;   /* the ArrayNode whose elements to inspect */
      if (vk == NK_ArrayNode) arr = v;
      else if (vk == NK_CallNode && nt_name_is(nt, v, SYM_MUL)) {
        int ar = nt_ref(nt, v, "receiver");   /* `[..] * n` */
        if (ar >= 0 && nt_kind(nt, ar) == NK_ArrayNode) arr = ar;
      }
      if (arr < 0) return 0;   /* non-literal whole write: can't verify */
      int en = 0;
      const int *els = nt_arr(nt, arr, "elements", &en);
      for (int e = 0; e < en; e++) {
        int k = table_elem_int_returning(c, els[e], &tw);
        if (k == 0) return 0;
        if (k == 1) saw = 1;
      }
      continue;
    }
  }
  return saw;
}

/* `@table[i][j]` where @table is a poly array of int-returning callables/arrays
   (a method dispatch table) yields an int. Returns 1 if `id` matches that shape
   for the enclosing class. The index types don't matter (they may themselves be
   poly mid-fixpoint); the result type follows from the table's element kinds. */
static int ivar_array_elems_int_returning(Compiler *c, int cid, const char *ivname) {
  IMEMO_DEP_GLOBAL();   /* (as ivar_array_elems_all_int_array) */
  uint64_t k = narrow_key(0, cid, ivname);
  int hit; int v = narrow_memo_get(k, &hit);
  if (hit) return v;
  v = ivar_array_elems_int_returning_impl(c, cid, ivname);
  narrow_memo_put(k, v);
  return v;
}

static int poly_double_index_int(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "[]")) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_RangeNode) return 0;   /* slice, not an element */
  int inner = nt_ref(nt, id, "receiver");
  if (inner < 0) return 0;
  NodeKind ik = nt_kind(nt, inner);
  if (ik != NK_CallNode) return 0;
  const char *inm = nt_str(nt, inner, "name");
  if (!inm || !sp_streq(inm, "[]")) return 0;
  int ian; const int *iav = nt_call_args(nt, inner, &ian);
  if (ian != 1) return 0;
  (void)iav;
  int ivnode = nt_ref(nt, inner, "receiver");
  if (ivnode < 0) return 0;
  NodeKind vk = nt_kind(nt, ivnode);
  if (vk != NK_InstanceVariableReadNode) return 0;
  const char *ivname = nt_str(nt, ivnode, "name");
  Scope *s = comp_scope_of(c, id);
  int cid = s ? s->class_id : -1;
  if (cid < 0 || cid >= c->nclasses || !ivname) return 0;
  int iv = comp_ivar_index(&c->classes[cid], ivname);
  if (iv < 0 || c->classes[cid].ivar_types[iv] != TY_POLY_ARRAY) return 0;
  return ivar_array_elems_int_returning(c, cid, ivname);
}

/* Each node's parent (-1 for a root), for walks that ask where a value
   goes. The caller frees it. */
int *an_parent_map(const NodeTable *nt) {
  int *parent = malloc(sizeof(int) * ((size_t)nt->count + 1));
  if (!parent) return NULL;
#ifdef SP_WORK_COUNT
  g_nt_work += (unsigned long long)nt->count;  /* a copy is still linear */
#endif
  /* Copy the maintained map when available. Calling nt_parents here
     could free a retired map that the caller still borrows. */
  if (nt->par && nt->par_cap >= nt->count) {
    memcpy(parent, nt->par, sizeof(int) * (size_t)nt->count);
    return parent;
  }
  for (int id = 0; id < nt->count; id++) parent[id] = -1;
  for (int id = 0; id < nt->count; id++) {
    int ch;
    for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); )
      if (ch < nt->count) parent[ch] = id;
  }
  return parent;
}

/* Whether the value of `node` is thrown away: a statement that is not the
   value of its sequence, or the last one of a loop body or of the block of
   a call that runs an iterator answering no value of its block
   (cplan_block_value_ignored), climbing from the node through the places a
   value is passed on (vp_climb, over AN_DROP_CLIMB). parent is c->nt's, or
   a lowering's map of it. */
int an_value_dropped(Compiler *c, const int *parent, int node) {
  const NodeTable *nt = c->nt;
  VpUp up;
  VpUpKind ended = vp_climb(nt, parent, node, AN_DROP_CLIMB, &up);
  /* the left operand of `||` is tested, whatever the operator answers */
  if (up.reach) return 0;
  if (ended == VPU_DROPPED || vp_up_loop(nt, &up) >= 0) return 1;
  /* the last statement of the program or of a file it requires: nothing
     reads a file's value */
  if (ended == VPU_ENDED && nt_kind(nt, up.parent) == NK_ProgramNode) return 1;
  /* a begin's body beside an else, and an ensure clause, are run for their effect */
  if (vp_up_effect_clause(nt, &up)) return 1;
  int call = vp_up_block_call(nt, parent, &up);
  return call >= 0 && cplan_block_value_ignored(c, call);
}
int an_node_dropped(Compiler *c, int n) {
  return n >= 0 && n < c->nt->count && an_value_dropped(c, comp_parent_map(c), n);
}
/* The outermost node whose value node n's value is, climbing through the
   arms of conditionals and the right of `&&` or `||` (vp_climb over
   VPS_ALL): n itself when nothing takes it as its own value; -1 when the
   climb crosses the tested left of `||` or gives up. */
int an_value_top(Compiler *c, int n) {
  VpUp up;
  if (n < 0 || n >= c->nt->count) return -1;
  if (vp_climb(c->nt, comp_parent_map(c), n, VPS_ALL, &up) == VPU_GAVE_UP || up.reach) return -1;
  return up.node;
}

/* A row that is an empty container with no kind of its own: `[]`, `{}`, a
   bare `Array.new` or `Hash.new`. It is built boxed, as a poly array or a
   hash, so a table holding one is not a table of Integer Arrays, whose rows
   are read as sp_IntArray without a test. A row whose type is merely not
   settled yet stays open. */
static int an_row_open_empty(Compiler *c, int row) {
  return comp_ntype(c, row) == TY_UNKNOWN && node_is_empty_container(c, row);
}

static int an_elems_int_rows(Compiler *c, int arr, int *saw) {
  int en = 0;
  const int *els = nt_arr(c->nt, arr, "elements", &en);
  for (int e = 0; e < en; e++) {
    TyKind et = comp_ntype(c, els[e]);
    if (et == TY_INT_ARRAY) { *saw = 1; continue; }
    if (an_row_open_empty(c, els[e])) return 0;
    if (et == TY_NIL || et == TY_UNKNOWN) continue;
    return 0;
  }
  return 1;
}

static TyKind infer_empty_array_kind(Compiler *c, int id);
static int an_settled_int(Compiler *c, int n, int depth);

/* Whether every write of constant `name` is a plain `NAME = v` whose value
   is a settled Integer (an_settled_int). */
static int an_settled_int_const(Compiler *c, const char *name, int depth) {
  const NodeTable *nt = c->nt;
  int seen = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *wn = const_key_at(c, w);
    if (!wn || !sp_streq(wn, name)) continue;
    if (!an_settled_int(c, nt_ref(nt, w, "value"), depth + 1)) return 0;
    seen = 1;
  }
  /* any other form of write may assign a value of another kind */
  const NodeKind other[] = { NK_ConstantTargetNode, NK_ConstantOperatorWriteNode,
                             NK_ConstantOrWriteNode, NK_ConstantAndWriteNode };
  for (size_t k = 0; k < sizeof other / sizeof other[0]; k++)
    NT_FOREACH_KIND(nt, other[k], w) {
      const char *wn = nt_str(nt, w, "name");
      if (wn && sp_streq(wn, name)) return 0;
    }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    int tg = nt_ref(nt, w, "target");
    const char *wn = tg >= 0 ? nt_str(nt, tg, "name") : NULL;
    if (wn && sp_streq(wn, name)) return 0;
  }
  return seen;
}

/* Whether `n` is an Integer no later inference can widen: an Integer
   literal, unary minus on one, an Integer constant whose value is one, or
   arithmetic (+ - * / %) over those, parenthesized or not. */
static int an_settled_int(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 8) return 0;
  switch (nt_kind(nt, n)) {
    case NK_IntegerNode: return 1;
    case NK_ParenthesesNode: {
      int body = nt_ref(nt, n, "body");
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      return bn == 1 && an_settled_int(c, bb[0], depth + 1);
    }
    case NK_ConstantReadNode: {
      const char *cn = nt_str(nt, n, "name");
      return cn && an_settled_int_const(c, cn, depth);
    }
    case NK_CallNode: {
      const char *op = nt_str(nt, n, "name");
      int rcv = nt_ref(nt, n, "receiver");
      if (!op || rcv < 0 || nt_ref(nt, n, "block") >= 0) return 0;
      int a = nt_ref(nt, n, "arguments"); int an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (is_unary_minus(op)) return an == 0 && an_settled_int(c, rcv, depth + 1);
      if (!is_int_arith_op(op)) return 0;
      return an == 1 && an_settled_int(c, rcv, depth + 1) && an_settled_int(c, av[0], depth + 1);
    }
    default: return 0;
  }
}

/* Whether array literal `arr` is a table of Integer rows: built as the
   general Array of boxed rows, each row it holds is an Integer array. Each
   row is a literal of settled Integers (an_settled_int): a row whose type
   is decided before the late widening (a call's answer, a global, a
   method's Integer answer) can still turn into an Array of boxed values
   after the table was bound as rows of Integers. A nil or not yet typed
   row does not count, unlike an_elems_int_rows: a parameter bound from the
   row reads it, rather than an index that already answers nil for it. */
int an_literal_int_rows(Compiler *c, int arr) {
  const NodeTable *nt = c->nt;
  int en = 0;
  const int *els = nt_arr(nt, arr, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, els[e]) != NK_ArrayNode || comp_ntype(c, els[e]) != TY_INT_ARRAY) return 0;
    int rn = 0;
    const int *rv = nt_arr(nt, els[e], "elements", &rn);
    if (rn == 0) return 0;
    for (int r = 0; r < rn; r++)
      if (!an_settled_int(c, rv[r], 0)) return 0;
  }
  return en > 0;
}

/* A row read back out of table `@<ivname>` itself (`@t[j]`, `@t.at(j)`, an
   Integer index, Array's own: a reopen's answers what it likes), or a local
   whose every write is one: storing it moves a row the table already
   holds, and says nothing of what the rows are.
   Counted as a store, it made the answer depend on the order of inference:
   a read typed boxed before the rows were known is itself one of the
   stores, so it stays boxed (a signature on a heap's push, typing the
   method early, kept the heap boxed). */
static int an_own_row_read(Compiler *c, int n, const char *ivname, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 1) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int rcv = nt_ref(nt, n, "receiver");
    int an; const int *av = nt_call_args(nt, n, &an);
    if (!nm || !is_element_at_alias(nm) || rcv < 0 || an != 1 || nt_ref(nt, n, "block") >= 0 ||
        nt_kind(nt, rcv) != NK_InstanceVariableReadNode || an_reopen_owner(c, n, CORE_ARRAY) >= 0) return 0;
    const char *rn = nt_str(nt, rcv, "name");
    return rn && sp_streq(rn, ivname) && comp_ntype(c, av[0]) == TY_INT;
  }
  if (k != NK_LocalVariableReadNode) return 0;
  int s = c->nscope[n];
  const char *nm = nt_str(nt, n, "name");
  if (!nm || s < 0 || s >= c->nscopes) return 0;
  LocalVar *lv = scope_local(&c->scopes[s], nm);
  if (!lv || lv->is_param || lv->is_block_param) return 0;
  int seen = 0;
  for (int w = comp_lvw_first_sc(c, s, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (c->nscope[w] != s || !wn || !sp_streq(wn, nm)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode ||
        !an_own_row_read(c, nt_ref(nt, w, "value"), ivname, depth + 1)) return 0;
    seen = 1;
  }
  return seen;
}

/* Whether a value position of stored value `n` (an arm of an `if`, a
   ternary, a `case` or `||`, through parentheses and the value an
   assignment stores, `(x = @m[i])`) has no type yet and is a variable with
   none, a call on self or with no receiver with none (an attribute reader:
   `m[i]`), an attribute read on any receiver with none (`@source.value`),
   or a call on one of those (`@m[i]`, `@m.fetch(i)`, `x.last`, `@m[i][0]`). The loop after the fixpoint clears a boxed ivar or local and
   derives it again, and the tables' stores are checked in between: what the
   value reads may yet be a String. A ternary whose other arm is a row is
   typed as a row meanwhile, so this is asked of a value of any type. */
typedef struct { Compiler *c; int hit; } AnUntypedRead;
static int an_untyped_read_leaf(const VpLeaf *leaf, void *ud) {
  AnUntypedRead *u = ud;
  if (leaf->kind == VPK_GAVE_UP) { u->hit = 1; return 1; }
  if (leaf->kind != VPK_EXPR || infer_type(u->c, leaf->node) != TY_UNKNOWN) return 0;
  const NodeTable *nt = u->c->nt;
  for (int n = leaf->node, d = 0; n >= 0; d++) {
    NodeKind k = nt_kind(nt, n);
    if (nt_is_lvar_or_ivar_read_kind(k)) {
      u->hit = infer_type(u->c, n) == TY_UNKNOWN;
      return u->hit;
    }
    if (k != NK_CallNode) return 0;
    if (d == 8) { u->hit = 1; return 1; }   /* a longer chain: not looked at */
    /* a call on self or with no receiver is where the value comes from: an
       attribute reader of a cleared ivar (`mixed[i]`) has no type either;
       so is an attribute read on any receiver (`@source.value[i]`, no
       arguments and no block) that has none */
    int r = nt_ref(nt, n, "receiver");
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      u->hit = infer_type(u->c, n) == TY_UNKNOWN;
      return u->hit;
    }
    if (nt_ref(nt, n, "arguments") < 0 && nt_ref(nt, n, "block") < 0 && infer_type(u->c, n) == TY_UNKNOWN) {
      u->hit = 1;
      return 1;
    }
    n = r;
  }
  return 0;
}
static int an_row_from_untyped_slot(Compiler *c, int n) {
  AnUntypedRead u = { c, 0 };
  for_each_value_position(c->nt, n, VPS_ALL | VP_WRITES, an_untyped_read_leaf, &u);
  return u.hit;
}

/* The writes and `[]=` / `store` calls of each constant name, in node
   order, for the tree as it is: the question is asked once a round for
   each constant table read, and each walked the whole table */
typedef struct { const NodeTable *nt; unsigned ver; unsigned long edits; int count; ANameHash names; int **ids, *n, cap; } NameNodes;
static void nnodes_free_ids(int **p) { free(*p); }
static int nnodes_cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static void nnodes_add(NameNodes *x, const char *nm, int id) {
  int i = anh_find(&x->names, nm);
  if (i < 0) {
    if (x->names.n == x->cap) {
      x->cap = x->cap ? x->cap * 2 : 64;
      x->ids = sp_xrealloc(x->ids, sizeof(int *) * (size_t)x->cap);
      x->n = sp_xrealloc(x->n, sizeof(int) * (size_t)x->cap);
    }
    i = x->names.n;
    x->ids[i] = NULL; x->n[i] = 0;
    anh_add(&x->names, nm);
  }
  int m = x->n[i];
  if ((m & (m - 1)) == 0) {
    x->ids[i] = sp_xrealloc(x->ids[i], sizeof(int) * (size_t)(m ? 2 * m : 1));
  }
  x->ids[i][x->n[i]++] = id;
}
/* 1 when x must be filled again for the tree as it is (emptied here) */
static int nnodes_stale(NameNodes *x, const NodeTable *nt) {
  if (x->nt == nt && x->ver == nt->version && x->edits == nt->edits && x->count == nt->count) return 0;
  for (int i = 0; i < x->names.n; i++) free(x->ids[i]);
  anh_free(&x->names); memset(&x->names, 0, sizeof x->names);
  x->nt = nt; x->ver = nt->version; x->edits = nt->edits; x->count = nt->count;
  return 1;
}
/* name's nodes, in node order, as a copy the caller frees: a question asked
   while walking them may edit the tree, and the index goes with it */
static int *nnodes_of(NameNodes *x, const char *nm, int *count) {
  int i = anh_find(&x->names, nm);
  *count = i >= 0 ? x->n[i] : 0;
  if (*count == 0) return NULL;
  int *r = sp_xmalloc(sizeof(int) * (size_t)*count);
  memcpy(r, x->ids[i], sizeof(int) * (size_t)*count);
  return r;
}
static void nnodes_sort(NameNodes *x) {
  for (int i = 0; i < x->names.n; i++) qsort(x->ids[i], (size_t)x->n[i], sizeof(int), nnodes_cmp);
}
static NameNodes g_cwr;
static int *const_writes_of(const Compiler *c, const NodeTable *nt, const char *cname, int *count) {
  if (nnodes_stale(&g_cwr, nt)) {
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
      const char *nm = key_name(c, id);
      if (nm) nnodes_add(&g_cwr, nm, id);
    }
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || (!sp_streq(nm, "[]=") && !sp_streq(nm, "store"))) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) continue;
      const char *rn = nt_str(nt, recv, "name");
      if (rn) nnodes_add(&g_cwr, rn, id);
    }
    nnodes_sort(&g_cwr);
  }
  return nnodes_of(&g_cwr, cname, count);
}
/* The same for an ivar name: its stores (the calls the scan below vets) and
   its writes, and apart, its reads and op-writes */
static NameNodes g_ivst, g_ivrd;
static void ivar_nodes_index(const NodeTable *nt) {
  if (!nnodes_stale(&g_ivst, nt)) return;
  nnodes_stale(&g_ivrd, nt);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!is_store_alias(nm) && !sp_streq(nm, "insert") && !sp_streq(nm, "concat") && !is_array_push_family(nm))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_InstanceVariableReadNode) continue;
    const char *rn = nt_str(nt, recv, "name");
    if (rn) nnodes_add(&g_ivst, rn, id);
  }
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm) nnodes_add(&g_ivst, nm, id);
  }
  static const NodeKind rd[] = { NK_InstanceVariableReadNode, NK_InstanceVariableOperatorWriteNode,
                                 NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode };
  for (int k = 0; k < 4; k++)
    NT_FOREACH_KIND(nt, rd[k], id) {
      const char *nm = nt_str(nt, id, "name");
      if (nm) nnodes_add(&g_ivrd, nm, id);
    }
  nnodes_sort(&g_ivst); nnodes_sort(&g_ivrd);
}
/* Whether every element stored into poly-array ivar `@<ivname>` is an int
   array (a nested array of int arrays, e.g. @chr_banks / @nmt_mem). Element
   reads then yield an int array rather than a boxed poly. */
/* The tables whose scan below is running: the scan infers stored values and
   indexes, which can read one of them (`@a[0] = @b[0]` with `@b[0] = @a[1]`,
   `@t[@t[0][0]] = r`). A stored row read out of one of them says nothing of
   what the rows are, as one read out of the table itself does; a table asked
   about again while its scan runs (an index read of it) answers no. A nested
   scan that met either answers on that footing and is not memoized: the
   outermost scan's answer is the one kept. */
static struct { uint64_t k; int cid; const char *iv; } g_allint_scan[32];
static int g_allint_depth, g_allint_cycle;
static int an_scanned_row_read(Compiler *c, int cid, int n) {
  for (int i = 0; i < g_allint_depth; i++)
    if (g_allint_scan[i].cid == cid && an_own_row_read(c, n, g_allint_scan[i].iv, 0)) return 1;
  return 0;
}
static int ivar_array_elems_all_int_array_impl(Compiler *c, int cid, const char *ivname) {
  const NodeTable *nt = c->nt;
  int saw = 0;
  const char *bare = ivname[0] == '@' ? ivname + 1 : ivname;
  ClassInfo *cl = &c->classes[cid];
  if (comp_is_reader(cl, bare) || comp_is_writer(cl, bare)) return 0;
  ivar_nodes_index(nt);
  int nst = 0, nrd = 0;
  int *st __attribute__((cleanup(nnodes_free_ids))) = nnodes_of(&g_ivst, ivname, &nst);
  int *rdv __attribute__((cleanup(nnodes_free_ids))) = nnodes_of(&g_ivrd, ivname, &nrd);
  for (int si = 0; si < nst; si++) {
    int id = st[si];
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      int is_store = is_store_alias(nm);
      int is_insert = sp_streq(nm, "insert");
      int is_concat = sp_streq(nm, "concat");
      int is_append = is_array_push_family(nm);
      if (!is_store && !is_insert && !is_concat && !is_append) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || nt_kind(nt, recv) != NK_InstanceVariableReadNode) continue;
      const char *rn = nt_str(nt, recv, "name");
      if (!rn || !sp_streq(rn, ivname)) continue;
      Scope *s = comp_scope_of(c, id);
      if (!ivar_scope_reaches(c, cid, s)) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      if (is_store && an < 2) continue;
      /* `@t[a..b] = v` splices v's elements in: what it stores is no row */
      if (is_store && an == 2 && an_range_index(c, av[0])) return 0;
      for (int a = is_store || is_insert ? 1 : 0; a < an; a++) {
        NodeKind ak = nt_kind(nt, av[a]);
        if (ak == NK_SplatNode) return 0;
        if (is_concat) {
          if (ak != NK_ArrayNode || !an_elems_int_rows(c, av[a], &saw)) return 0;
          continue;
        }
        /* (a row the table moves, read out of it or out of a table whose
           check is running, says nothing of the rows either way) */
        int own = an_own_row_read(c, av[a], ivname, 0);
        if (!own && !an_scanned_row_read(c, cid, av[a]) && an_row_from_untyped_slot(c, av[a])) return 0;
        TyKind vt = comp_ntype(c, av[a]);
        if (vt == TY_INT_ARRAY) { saw = 1; continue; }
        if (own) continue;
        if (an_row_open_empty(c, av[a])) return 0;
        /* a value with no type yet this pass: in the passes after the
           fixpoint a boxed one (`@rows[0] = @other[i]`, @other holding a
           String) had none yet when the table's reads were typed, and they
           answered Integer rows */
        if (vt == TY_UNKNOWN && an_scanned_row_read(c, cid, av[a])) { g_allint_cycle = 1; continue; }
        if (vt == TY_UNKNOWN) vt = infer_type(c, av[a]);
        if (vt == TY_INT_ARRAY) { saw = 1; continue; }
        if (vt == TY_NIL || vt == TY_UNKNOWN) continue;
        return 0;
      }
      continue;
    }
    if (ty_k == NK_InstanceVariableWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, ivname)) continue;
      Scope *s = comp_scope_of(c, id);
      if (!ivar_scope_reaches(c, cid, s)) continue;
      int v = nt_ref(nt, id, "value");
      if (v < 0) continue;
      NodeKind vk = nt_kind(nt, v);
      int arr = -1;
      if (vk == NK_ArrayNode) arr = v;
      else if (vk == NK_CallNode && nt_name_is(nt, v, SYM_MUL)) {
        int ar = nt_ref(nt, v, "receiver");
        if (ar >= 0 && nt_kind(nt, ar) == NK_ArrayNode) arr = ar;
      }
      else if (vk == NK_CallNode &&
               (nt_name_is(nt, v, SYM_MAP) || nt_name_is(nt, v, SYM_COLLECT))) {
        /* `@x = src.map { ... }`: elements are the block's result type. */
        int blk = nt_ref(nt, v, "block");
        int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
        int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
        if (bn <= 0) return 0;
        TyKind et = comp_ntype(c, bb[bn - 1]);
        if (et == TY_INT_ARRAY) { saw = 1; continue; }
        if (an_row_open_empty(c, bb[bn - 1])) return 0;
        if (et == TY_NIL || et == TY_UNKNOWN) continue;
        return 0;
      }
      if (arr < 0 || !an_elems_int_rows(c, arr, &saw)) return 0;
      continue;
    }
  }
  if (!saw) return 0;
  /* The stores above are only every row when no other reference to the
     table can be appended to: each read must be the receiver of a call
     that answers something other than the table, or of one of the vetted
     stores / `each` whose answer (the table itself) is dropped. A read
     handed on as a value (a `def t = @t` reader, `t = @t`, an argument,
     `@t.itself`, `@t.tap { }`, `@t.push(r).push(r2)`) could be appended to
     where this scan does not look. */
  const int *parent = comp_parent_map(c);
  for (int ri = 0; ri < nrd && saw; ri++) {
    int id = rdv[ri];
    NodeKind k = nt_kind(nt, id);
    int is_read = k == NK_InstanceVariableReadNode;
    if (!is_read && k != NK_InstanceVariableOperatorWriteNode &&
        k != NK_InstanceVariableOrWriteNode && k != NK_InstanceVariableAndWriteNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, ivname)) continue;
    Scope *s = comp_scope_of(c, id);
    if (!ivar_scope_reaches(c, cid, s)) continue;
    if (!is_read) { saw = 0; break; }
    int call = parent[id];
    if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "receiver") != id) { saw = 0; break; }
    const char *cn = nt_str(nt, call, "name");
    /* A program method can replace a row even through a query. Its
       receiver must keep its boxed element type as well as its layout. */
    if (!cn || elab_reopen_answers(c, "Array", cn)) return 0;
    static const char *const answers_other[] = {
      "[]", "at", "fetch", "dig", "first", "last", "size", "length", "count",
      "empty?", "any?", "include?", "index", "map", "collect", "sum", "min", "max",
      "each_slice", "==", "!=", "inspect", "to_s", "hash", "[]=", "store", NULL };
    static const char *const answers_self[] = {
      "<<", "push", "append", "unshift", "prepend", "insert", "concat",
      "each", "each_with_index", "each_index", "reverse_each", NULL };
    int other = 0, self_ans = 0;
    for (int i = 0; answers_other[i]; i++) if (sp_streq(cn, answers_other[i])) { other = 1; break; }
    for (int i = 0; !other && answers_self[i]; i++) if (sp_streq(cn, answers_self[i])) { self_ans = 1; break; }
    if (other) {
      /* a block-less enumerator answer (`@t.map`) is a view of the table */
      if ((is_map_alias(cn) || sp_streq(cn, "each_slice")) &&
          nt_ref(nt, call, "block") < 0) saw = 0;
      continue;
    }
    if (!self_ans) { saw = 0; break; }
    if ((sp_streq(cn, "each") || sp_streq(cn, "each_with_index") || sp_streq(cn, "each_index") ||
         sp_streq(cn, "reverse_each")) && nt_ref(nt, call, "block") < 0) { saw = 0; break; }
    /* the answer is the table: it must be dropped */
    if (!an_value_dropped(c, parent, call)) saw = 0;
  }
  return saw;
}

/* `@nested[i]` (single index) where @nested is a poly array whose every
   element is an int array yields an int array (not a boxed poly). Returns the
   ivar name via *out_iv for codegen, or NULL. */
static int ivar_array_elems_all_int_array(Compiler *c, int cid, const char *ivname) {
  /* (answered from the stores over the program, kept per round in the
     narrow memo: an inferred type that asked is kept only while nothing
     changes, as hv_value_class's, else it outlives a row widened since) */
  IMEMO_DEP_GLOBAL();
  uint64_t k = narrow_key(1, cid, ivname);
  int hit; int v = narrow_memo_get(k, &hit);
  if (hit) return v;
  for (int i = 0; i < g_allint_depth; i++)
    if (g_allint_scan[i].k == k) { g_allint_cycle = 1; return 0; }
  if (g_allint_depth == (int)(sizeof g_allint_scan / sizeof *g_allint_scan)) { g_allint_cycle = 1; return 0; }
  int outer_cycle = g_allint_cycle;
  g_allint_cycle = 0;
  g_allint_scan[g_allint_depth].k = k;
  g_allint_scan[g_allint_depth].cid = cid;
  g_allint_scan[g_allint_depth++].iv = ivname;
  v = ivar_array_elems_all_int_array_impl(c, cid, ivname);
  g_allint_depth--;
  if (!g_allint_cycle || g_allint_depth == 0) narrow_memo_put(k, v);
  g_allint_cycle |= outer_cycle;
  return v;
}

/* Whether every element of poly-array constant `CNAME` is an int array
   (e.g. `WAVE_FORM = [..].map { (0..7).map { .. } }`). Element reads then
   yield sp_IntArray* instead of a boxed poly. All writes to the constant and
   any `CNAME[i] = v` mutation must agree. */
static int const_array_elems_all_int_array_impl(Compiler *c, const char *cname) {
  const NodeTable *nt = c->nt;
  int saw = 0, nw = 0;
  int *ws __attribute__((cleanup(nnodes_free_ids))) = const_writes_of(c, nt, cname, &nw);
  for (int wi = 0; wi < nw; wi++) {
    int id = ws[wi];
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CallNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || (!sp_streq(nm, "[]=") && !sp_streq(nm, "store"))) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) continue;
      const char *rn = nt_str(nt, recv, "name");
      if (!rn || !sp_streq(rn, cname)) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      if (an < 2) continue;
      TyKind vt = comp_ntype(c, av[1]);
      if (vt == TY_INT_ARRAY) { saw = 1; continue; }
      if (an_row_open_empty(c, av[1])) return 0;
      if (vt == TY_NIL || vt == TY_UNKNOWN) continue;
      return 0;
    }
    if (k != NK_ConstantWriteNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, cname)) continue;
    int v = nt_ref(nt, id, "value");
    if (v < 0) return 0;
    /* `CNAME = [...].freeze` binds the same literal */
    if (nt_kind(nt, v) == NK_CallNode &&
        nt_name_is(nt, v, SYM_FREEZE) &&
        nt_ref(nt, v, "receiver") >= 0)
      v = nt_ref(nt, v, "receiver");
    NodeKind vk = nt_kind(nt, v);
    int arr = -1;
    if (vk == NK_ArrayNode) arr = v;
    else if (vk == NK_CallNode &&
             (nt_name_is(nt, v, SYM_MAP) || nt_name_is(nt, v, SYM_COLLECT))) {
      int blk = nt_ref(nt, v, "block");
      int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
      int bn = 0;
      const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      if (bn <= 0) return 0;
      TyKind et = comp_ntype(c, bb[bn - 1]);
      if (et == TY_INT_ARRAY) { saw = 1; continue; }
      return 0;
    }
    if (arr < 0 || !an_elems_int_rows(c, arr, &saw)) return 0;
  }
  return saw;
}

int const_array_elems_all_int_array(Compiler *c, const char *cname) {
  IMEMO_DEP_GLOBAL();   /* (as ivar_array_elems_all_int_array) */
  uint64_t k = narrow_key(2, 0, cname);
  int hit; int v = narrow_memo_get(k, &hit);
  if (hit) return v;
  v = const_array_elems_all_int_array_impl(c, cname);
  narrow_memo_put(k, v);
  return v;
}

/* `CONST[i]` on a poly-array constant of int arrays yields an int array. */
static int const_poly_index_int_array(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "[]")) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_RangeNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) return 0;
  const char *cname = const_key_at(c, recv);
  LocalVar *cv = cname ? comp_const(c, cname) : NULL;
  if (!cv || cv->type != TY_POLY_ARRAY) return 0;
  return const_array_elems_all_int_array(c, cname);
}

static int poly_index_int_array(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "[]")) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_RangeNode) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_InstanceVariableReadNode) return 0;
  const char *ivname = nt_str(nt, recv, "name");
  Scope *s = comp_scope_of(c, id);
  int cid = s ? s->class_id : -1;
  if (cid < 0 || cid >= c->nclasses || !ivname) return 0;
  int iv = comp_ivar_index(&c->classes[cid], ivname);
  if (iv < 0 || c->classes[cid].ivar_types[iv] != TY_POLY_ARRAY) return 0;
  return ivar_array_elems_all_int_array(c, cid, ivname);
}

/* A plain int literal value (not an out-of-int64 bigint literal). */
static int infer_const_int_node(const NodeTable *nt, int id, long long *out) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_IntegerNode) return 0;
  if (nt_str(nt, id, "bigval")) return 0;
  *out = (long long)nt_int(nt, id, "value", 0);
  return 1;
}

/* The keyword Hash of call id in one of Queue's keyword forms: pop / shift
   / deq with at most non_block, or push / enq / << with the object and at
   most non_block, then keywords of any shape (`timeout: x`, `**h`, another
   key). No Array or Hash method takes keywords there, so on a boxed
   receiver the call is the Queue's, and an Array's or a Hash's answer to
   it is the run time's (emit_poly_queue_timeout). The KeywordHashNode, or
   -1. */
int an_queue_kw_hash(const NodeTable *nt, int id) {
  const char *name = nt_str(nt, id, "name");
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  if (!name || nt_argv_has_splat(nt, argv, argc)) return -1;
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (kwh < 0) return -1;
  int pos = argc - 1;
  int pop = is_pop_shift(name) || sp_streq(name, "deq");
  int push = sp_streq(name, "push") || sp_streq(name, "enq") || sp_streq(name, "<<");
  if (!((pop && pos <= 1) || (push && pos >= 1 && pos <= 2))) return -1;
  return kwh;
}

/* Call id in Queue's timed form: a keyword form (an_queue_kw_hash) with
   `timeout:` as the only keyword. The timeout's node, or -1. */
int an_queue_timeout_arg(const NodeTable *nt, int id) {
  int kwh = an_queue_kw_hash(nt, id), n = 0;
  const int *el = kwh >= 0 ? nt_arr(nt, kwh, "elements", &n) : NULL;
  if (n != 1 || nt_kind(nt, el[0]) != NK_AssocNode) return -1;
  int key = nt_ref(nt, el[0], "key");
  if (key < 0 || nt_kind(nt, key) != NK_SymbolNode || !nt_str_is(nt, key, "value", "timeout")) return -1;
  return nt_ref(nt, el[0], "value");
}

int an_pow_literal(const NodeTable *nt, int id, long long *value) {
  return id >= 0 && infer_const_int_node(nt, nt_paren_single(nt, id), value);
}

/* Whether v is outside the target's Integer word (sp_int: 32 bits on
   wasm32-wasi and other 32-bit targets, else 64). */
static int infer_int_past_word(long long v) {
  return sp_target_int_bits == 32 && (v > INT32_MAX || v < INT32_MIN);
}

/* Whether base**exp does not fit the target's word (so it must be a Bignum). */
static int infer_int_pow_overflows(long long base, long long exp) {
  if (exp <= 0) return 0;
  if (base >= -1 && base <= 1) return 0;
  long long r = 1;
  for (long long i = 0; i < exp; i++)
    if (__builtin_mul_overflow(r, base, &r) || infer_int_past_word(r)) return 1;
  return 0;
}

/* What an Integer power is beyond a plain Integer, for the three spellings of
   it: `b ** e` and `b.pow(e)` (recv is the base) and `x **= e` (recv is -1:
   the local holds the base, never a constant). The exponent `exp` is an
   Integer. TY_UNKNOWN: a plain Integer, which the caller's later rules
   type. CRuby answers a Rational for a negative exponent and an Integer for a
   base of 1 or -1, so the answer follows the exponent's sign:
     - a negative literal exponent: Integer for a literal 1 / -1 base,
       Rational for another constant base, boxed for a run-time base (it can
       be 1 or -1: sp_poly_pow resolves it);
     - a constant pair past the target word is a Bignum in every mode;
     - --int-overflow=promote: boxed unless both are constants;
     - a run-time exponent that mark_int_pow_signed found the facts do not
       show >= 0: boxed, and the result is by the exponent's sign at run
       time. An exponent shown >= 0 keeps the plain Integer. */
TyKind infer_int_pow_type(Compiler *c, int id, int recv, int exp) {
  const NodeTable *nt = c->nt;
  long long base, e;
  int cbase = an_pow_literal(nt, recv, &base);
  int cexp = an_pow_literal(nt, exp, &e);
  if (cexp && e < 0) {
    if (!cbase) return TY_POLY;
    if (base == 1 || base == -1) return TY_INT;
    /* A Rational's denominator must fit as a positive word. */
    if (base == LLONG_MIN || e == LLONG_MIN ||
        infer_int_pow_overflows(base < 0 ? -base : base, -e)) return TY_POLY;
    return TY_RATIONAL;
  }
  if (cbase && cexp) return infer_int_pow_overflows(base, e) ? TY_BIGINT : TY_UNKNOWN;
  if (g_promote_mode) return TY_POLY;
  return !cexp && comp_pow_signed(c, id) ? TY_POLY : TY_UNKNOWN;
}

/* Whether base << amount does not fit the target's word (a Bignum in CRuby --
   `1 << 64` is 2**64, not a wrapped/UB C shift). */
static int infer_int_shl_overflows(long long base, long long amount) {
  if (base == 0 || amount <= 0) return 0;
  int top = sp_target_int_bits == 32 ? 31 : 63;
  long long r = base;
  for (long long i = 0; i < amount; i++)
    if (__builtin_mul_overflow(r, 2, &r) || infer_int_past_word(r)) {
      /* a product that lands exactly on 2**63 (`1 << 63`, `3 << 62`'s does
         not; 2**31 on a 32-bit target) has the bit pattern of the word's
         minimum, which is an sp_int: in raise mode the runtime helper raises
         its RangeError, in wrap mode the value is that minimum. Only promote
         mode keeps the Bignum. */
      if (!g_promote_mode && amount <= top && base > 0 &&
          (unsigned long long)base == (1ULL << (top - amount)))
        return 0;
      return 1;
    }
  return 0;
}

/* A blockless `range.each` is an external Enumerator only when used standalone
   or consumed by an enumerator method (#next/#peek/#rewind/#size). When it is
   the receiver of a collection method (.to_a/.map/.select/...), it materializes
   to a typed array instead, so those chains keep the fast unboxed path. */
/* Literal Float::INFINITY as a range endpoint (the infer-side twin of
   codegen's lazy_endpoint_is_infinite; nil/missing ends are checked by the
   callers directly). */
int infer_end_is_float_inf(Compiler *c, int right) {
  const NodeTable *nt = c->nt;
  if (right < 0) return 0;
  NodeKind rk = nt_kind(nt, right);
  if (rk != NK_ConstantPathNode) return 0;
  const char *cpnm = nt_str(nt, right, "name");
  if (!cpnm || !sp_streq(cpnm, "INFINITY")) return 0;
  int par = nt_ref(nt, right, "parent");
  const char *parnm = (par >= 0 &&
                       nt_kind(nt, par) == NK_ConstantReadNode)
                      ? nt_str(nt, par, "name") : NULL;
  return parnm && sp_streq(parnm, "Float");
}

/* A range endpoint that is an infinite Float: the `Float::INFINITY` constant
   or its negation. Such a bound has no sp_int value at all (#3670). */
static int infer_endpoint_is_infinite(Compiler *c, int ep) {
  const NodeTable *nt = c->nt;
  if (ep < 0) return 0;
  if (infer_end_is_float_inf(c, ep)) return 1;
  if (nt_kind(nt, ep) == NK_CallNode && nt_name_is(nt, ep, SYM_UMINUS))
    return infer_end_is_float_inf(c, nt_ref(nt, ep, "receiver"));
  return 0;
}

/* The right endpoint of a literal Range receiver when it was written as a
   finite Float over an Integer begin (1..5.5): that Range keeps the integer
   representation (CRuby iterates it), but its END readers answer the Float the
   caller wrote, which the sp_int fields cannot hold (#3896). */
int range_lit_float_end(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int rnode = range_lit_node(c, recv);
  if (rnode < 0) return -1;
  int lo = nt_ref(nt, rnode, "left"), hi = nt_ref(nt, rnode, "right");
  if (lo < 0 || hi < 0) return -1;
  /* A boxed begin (including a promoted Integer) is checked when
     constructing the Range. A successful construction keeps the Float
     end just as it does with an unboxed Integer begin. */
  TyKind lt = infer_type(c, lo);
  if (lt != TY_INT && lt != TY_POLY) return -1;
  if (infer_type(c, hi) != TY_FLOAT || infer_endpoint_is_infinite(c, hi)) return -1;
  return hi;
}


/* A RangeNode that builds an Integer Range keeping a Float end (fe): an
   Integer begin with a Float end, Float::INFINITY included (1..2.5,
   1..Float::INFINITY, 1..x with x a Float). Read off the types the last
   round stored, so a reader's type asks no inference of its own. */
static int range_node_builds_fend(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int lo = nt_ref(nt, n, "left"), hi = nt_ref(nt, n, "right");
  if (lo < 0 || hi < 0 || nt_kind(nt, lo) == NK_NilNode) return 0;
  if (comp_ntype(c, lo) != TY_INT) return 0;
  /* (a boxed end may hold a Float: sp_range_new_pend keeps it) */
  TyKind ht = comp_ntype(c, hi);
  return ht == TY_FLOAT || ht == TY_POLY || infer_end_is_float_inf(c, hi);
}
/* Does the program build such a Range anywhere? Kept per round. */
static int an_prog_range_fend(Compiler *c) {
  static const Compiler *seen;
  static int seen_count = -1, seen_round = -1, ans;
  const NodeTable *nt = c->nt;
  if (seen == c && seen_count == nt->count && seen_round == g_infer_round) return ans;
  seen = c; seen_count = nt->count; seen_round = g_infer_round;
  ans = 0;
  for (int i = 0; i < nt->count && !ans; i++)
    if (nt_kind(nt, i) == NK_RangeNode && range_node_builds_fend(c, i)) ans = 1;
  return ans;
}
/* See analyze.h: may the Integer Range recv holds carry a Float end? Only
   where the program builds one somewhere; a literal receiver (or a local
   whose sole value is one) says itself. */
int an_range_may_fend(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || !an_prog_range_fend(c)) return 0;
  int rn = nt_paren_single(nt, recv);
  if (rn >= 0 && nt_kind(nt, rn) != NK_RangeNode) {
    int sl = range_lit_node(c, rn);
    if (sl >= 0) rn = sl;
  }
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) return range_node_builds_fend(c, rn);
  return 1;
}
/* A RangeNode that builds a Float Range one of whose bounds is an Integer
   (-Float::INFINITY..5, 1.5..3) or may be one (a boxed bound): its
   readers of that side answer the Integer (SP_FRANGE_INT_* bits). */
static int range_node_frange_int_side(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (comp_ntype(c, n) != TY_FLOAT_RANGE) return 0;
  for (int k = 0; k < 2; k++) {
    int e = nt_ref(nt, n, k ? "right" : "left");
    if (e < 0 || nt_kind(nt, e) == NK_NilNode) continue;
    TyKind et = comp_ntype(c, e);
    if (et == TY_INT || et == TY_POLY) return 1;
  }
  return 0;
}
/* See analyze.h: may the Float Range recv holds have an Integer bound that
   its typed readers would answer as a Float? Only where the program builds
   one somewhere and recv is no literal (or a local whose sole value is
   one), whose bounds' types say it. */
int an_frange_may_int(Compiler *c, int recv) {
  static const Compiler *seen;
  static int seen_count = -1, seen_round = -1, ans;
  const NodeTable *nt = c->nt;
  if (recv < 0) return 0;
  if (!(seen == c && seen_count == nt->count && seen_round == g_infer_round)) {
    seen = c; seen_count = nt->count; seen_round = g_infer_round;
    ans = 0;
    for (int i = 0; i < nt->count && !ans; i++)
      if (nt_kind(nt, i) == NK_RangeNode && range_node_frange_int_side(c, i)) ans = 1;
  }
  if (!ans) return 0;
  int rn = nt_paren_single(nt, recv);
  if (rn >= 0 && nt_kind(nt, rn) != NK_RangeNode) {
    int sl = range_lit_node(c, rn);
    if (sl >= 0) rn = sl;
  }
  return !(rn >= 0 && nt_kind(nt, rn) == NK_RangeNode);
}
/* See analyze.h: #minmax of the Float Range recv holds may pair an Integer
   bound: a literal (or a local's sole one) with an Integer bound, or one
   an_frange_may_int says may have one. */
int an_frange_minmax_poly(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return 0;
  int rn = nt_paren_single(nt, recv);
  if (rn >= 0 && nt_kind(nt, rn) != NK_RangeNode) {
    int sl = range_lit_node(c, rn);
    if (sl >= 0) rn = sl;
  }
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
    for (int k = 0; k < 2; k++) {
      int e = nt_ref(nt, rn, k ? "right" : "left");
      if (e >= 0 && nt_kind(nt, e) != NK_NilNode && (comp_ntype(c, e) == TY_INT || comp_ntype(c, e) == TY_POLY)) return 1;
    }
    return 0;
  }
  return an_frange_may_int(c, recv);
}
/* An endless literal Range with a begin (`(1..)`, `(1.0...)`), written as
   the receiver or held by a local whose only assignment it is. */
static int range_lit_endless_x(Compiler *c, int recv, int inf) {
  const NodeTable *nt = c->nt;
  int rnode = range_lit_node(c, recv);
  if (rnode < 0 || nt_ref(nt, rnode, "left") < 0) return 0;
  int hi = nt_ref(nt, rnode, "right");
  return hi < 0 || (inf && infer_end_is_float_inf(c, hi) && infer_type(c, nt_ref(nt, rnode, "left")) == TY_INT);
}
int range_lit_beginless(Compiler *c, int recv) {
  int node = range_lit_node(c, recv);
  return node >= 0 && nt_ref(c->nt, node, "left") < 0 && nt_ref(c->nt, node, "right") >= 0;
}
int range_lit_endless(Compiler *c, int recv) { return range_lit_endless_x(c, recv, 0); }
/* the same for Range#each, which walks an Integer begin up to Float::INFINITY
   as it does an endless one (a step would yield Floats) */
int range_lit_endless_each(Compiler *c, int recv) { return range_lit_endless_x(c, recv, 1); }
/* A literal Range with an Integer end, written as the receiver or held by a
   local whose only assignment it is: a walk of it stops inside the word.
   (Any other Range may be endless, which walks on past 2**63 - 1.) */
static int range_lit_int_end_node(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int rnode = nt_paren_single(nt, recv);
  if (rnode >= 0 && nt_kind(nt, rnode) != NK_RangeNode) {
    int sl = local_sole_range_shape(c, rnode);
    if (sl >= 0) rnode = sl;
  }
  if (rnode < 0 || nt_kind(nt, rnode) != NK_RangeNode) return -1;
  int hi = nt_ref(nt, rnode, "right");
  return hi >= 0 && nt_kind(nt, hi) != NK_NilNode && infer_type(c, hi) == TY_INT ? rnode : -1;
}
int range_lit_int_end(Compiler *c, int recv) { return range_lit_int_end_node(c, recv) >= 0; }
/* ...and one with a Float end, finite or not (1..2.5, 1..-Float::INFINITY):
   CRuby steps it in Floats from its begin to that end as written */
int range_lit_steps_floats(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int rnode = nt_paren_single(nt, recv);
  if (rnode >= 0 && nt_kind(nt, rnode) != NK_RangeNode) rnode = local_sole_range_scoped(c, rnode);
  int hi = rnode >= 0 && nt_kind(nt, rnode) == NK_RangeNode ? nt_ref(nt, rnode, "right") : -1;
  return hi >= 0 && infer_type(c, hi) == TY_FLOAT;
}
/* A literal Range, written as the receiver or held by a local whose only
   assignment it is, with an end not typed yet or typed an object (each end
   a call a later round types, `W.civil(1)..W.civil(5)`): the Integer Range
   it is taken for meanwhile may come out a Range of objects, so a lowering
   that takes its members for Integers waits. 2 for an endless one (`(w..)`,
   `(w..nil)`), 1 for one with an end. */
int range_lit_ends_pending(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  int rnode = nt_paren_single(nt, recv);
  if (rnode >= 0 && nt_kind(nt, rnode) != NK_RangeNode) {
    int sl = local_sole_range_scoped(c, rnode);
    if (sl >= 0) rnode = sl;
  }
  if (rnode < 0 || nt_kind(nt, rnode) != NK_RangeNode) return 0;
  int hi = nt_ref(nt, rnode, "right");
  int endless = nt_ref(nt, rnode, "left") >= 0 && (hi < 0 || nt_kind(nt, hi) == NK_NilNode);
  for (int e = 0; e < 2; e++) {
    int ep = nt_ref(nt, rnode, e ? "right" : "left");
    if (ep < 0 || nt_kind(nt, ep) == NK_NilNode) continue;
    TyKind t = infer_type(c, ep);
    if (t == TY_UNKNOWN || ty_is_object(t)) return endless ? 2 : 1;
  }
  return 0;
}
/* ...one with an Integer begin too, `(a..b)` or `(a...b)`: it walks by one
   from a up to b, or short of it; -1 for any other, else whether it is
   exclusive */
int range_lit_int_span(Compiler *c, int recv) {
  int rnode = range_lit_int_end_node(c, recv);
  if (rnode < 0) return -1;
  int lo = nt_ref(c->nt, rnode, "left");
  if (lo < 0 || nt_kind(c->nt, lo) == NK_NilNode || infer_type(c, lo) != TY_INT) return -1;
  return nt_range_excl(c->nt, rnode) ? 1 : 0;
}

static int range_each_array_only(const char *m) {
  static const char *const names[] = { "join", "last", "at", "flatten", "values_at", "sample", "shuffle",
    "fetch", "dig", "pack", "rotate", "transpose", "[]", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(m, names[i])) return 1;
  return 0;
}
static int range_each_is_external(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    if (nt_ref(nt, n, "receiver") != id) continue;
    const char *m = nt_str(nt, n, "name");
    if (m && (sp_streq(m, "next") || sp_streq(m, "peek") ||
              sp_streq(m, "rewind") || sp_streq(m, "size") ||
              sp_streq(m, "class") || sp_streq(m, "inspect") ||
              /* Enumerator-only chains (Array has no such method): the each
                 must stay an Enumerator, not materialize to an int array (#3228) */
              sp_streq(m, "with_index") || sp_streq(m, "with_object") ||
              sp_streq(m, "each_with_index") || sp_streq(m, "each_index") ||
              /* the forms that answer the RECEIVER: materializing the each
                 would answer the elements instead (#3857). each_entry is
                 renamed to each, so the recorded self-result marks it. */
              sp_streq(m, "each_entry") || (sp_streq(m, "each") && nt_ref(nt, n, "block") >= 0) ||
              /* (a blockless window too: its Enumerator's each answers
                 the each it regroups, as an Array's or n.times's does) */
              is_each_window(m) ||
              /* (and the reads that may stop before the end: a Range too
                 long to list is pulled only as far as they read) */
              sp_streq(m, "first") || sp_streq(m, "take") ||
              sp_streq(m, "include?") || sp_streq(m, "member?") ||
              sp_streq(m, "lazy") ||
              /* (and Array's own reads an Enumerator has not: `(1..2).each.join` raises NoMethodError, as the
                 Enumerator an Array's blockless each answers does) */
              range_each_array_only(m))) return 1;
    if (nt_int(nt, n, "enum_self_result", -1) == id) return 1;
    /* the drain or window a self-result rewrite interposed: the each stays an
       Enumerator (the call answers it) and the hop reads its elements (#3857) */
    if (m && (sp_streq(m, "to_a") || is_each_window(m)) && nt_str(nt, n, "enum_recv")) return 1;
    return 0;   /* receiver of a collection method -> materialize to an array */
  }
  return 1;     /* standalone -> enumerator */
}

int range_enum_redispatch(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  /* a Range reopen's own method of the name is the call's target, as the
     inference arm for a Range receiver takes it (`class Range; def sum = 0;
     end`), and Enumerable methods on Range dispatch through Range#each when
     Range#each is overridden. */
  if (an_reopen_owner(c, id, CORE_RANGE) >= 0) return 0;
  if (!sp_streq(name, "each") && !sp_streq(name, "reverse_each") && cplan_range_each(c, id) != RANGE_EACH_NATIVE) return 0;
  int block = nt_ref(nt, id, "block");
  int args = nt_ref(nt, id, "arguments"); int argc = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &argc);
  /* Only an integer range materializes faithfully: sp_Range holds sp_int
     bounds, so redispatch only when a literal range receiver has both bounds
     present and typed TY_INT. A float/string bound would truncate or fail to
     compile, and a beginless/endless range (`(1..)`, `(..5)`) has no int array
     to build -- all fall through to the loud `unsupported` reject rather than
     silently miscompiling. (A non-literal receiver, e.g. `r = (1.0..5.0);
     r.find`, is the pre-existing int-only-sp_Range limitation, not detectable
     here.) */
  /* blockless each_entry/select/reject/sort_by/find_index: an Enumerator over the Range
     itself (the blockless arms of emit_range_call), which lists no member,
     so a beginless or endless one is walked as it is read (#3062, #3840) */
  if (block < 0 && argc == 0 &&
      (sp_streq(name, "each_entry") || sp_streq(name, "select") || sp_streq(name, "filter") ||
       sp_streq(name, "find_all") || sp_streq(name, "reject") || sp_streq(name, "sort_by") ||
       sp_streq(name, "find_index"))) return 1;
  int rn = nt_paren_single(nt, nt_ref(nt, id, "receiver"));
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
    int lo = nt_ref(nt, rn, "left"), hi = nt_ref(nt, rn, "right");
    /* an endless integer Range: the run groupings with a block read it as
       the consumer asks (sp_adjacent_enumerator), and list no member */
    if (lo >= 0 && hi < 0 && block >= 0 && argc == 0 && is_run_grouping(name)) {
      TyKind lt = infer_type(c, lo);
      return lt == TY_INT || lt == TY_POLY;
    }
    if (lo < 0 || hi < 0) return 0;
    /* A BOXED bound is fine: the range literal's own emission coerces it to the
       sp_int sp_Range holds, exactly as it does for `(1...m).sum`. Demanding a
       statically int bound refused a destructured block parameter, whose leaf
       binds poly (#3363). A float / string bound still declines. */
    for (int e = 0; e < 2; e++) {
      TyKind bt = infer_type(c, e ? hi : lo);
      if (bt != TY_INT && bt != TY_POLY) return 0;
    }
  }
  /* a Range held in a variable or returned by a call: an integer one, which
     the run groupings with a block read as the consumer asks */
  if (!(rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) && block >= 0 && argc == 0 && is_run_grouping(name)) return 1;
  /* Non-collecting Enumerable methods: their result does not depend on the
     block-produced element type, so materializing the range to an int array is
     transparent. The array-building collectors (chunk_while) are not typed
     there yet, so they stay a clean reject rather than miscompile. */
  if (sp_streq(name, "group_by") || sp_streq(name, "find") ||
      sp_streq(name, "detect") || sp_streq(name, "zip") ||
      sp_streq(name, "tally")) return 1;
  /* each_slice/each_cons: the block form and the blockless Enumerator form
     (.to_a / .map chains) both materialize transparently -- the slices carry
     the range's own ints. */
  if ((is_each_window(name)) && argc >= 1)
    return 1;
  /* so does each_with_object's blockless Enumerator: its each { } is the
     block form, which answers the memo */
  if (sp_streq(name, "each_with_object") && argc == 1 && block < 0)
    return 1;
  /* block-taking Enumerable forms the array emitters serve: partition,
     each_with_index, sort_by, chunk_while, sum { }, and the block forms of
     inject/reduce with an initial value. */
  if (block >= 0 &&
      (sp_streq(name, "partition") || sp_streq(name, "each_with_index") ||
       sp_streq(name, "sort_by") || sp_streq(name, "chunk_while") ||
       sp_streq(name, "slice_when") ||
       sp_streq(name, "chunk") ||
       sp_streq(name, "sum") || sp_streq(name, "each_with_object")))
    return 1;
  if ((is_reduce_alias(name)) && block >= 0)
    return 1;
  /* cycle { }: the array emitter serves both the counted and endless forms;
     the yielded elements are the range's own ints */
  if (sp_streq(name, "cycle") && block >= 0) return 1;
  /* reduce/inject: the explicit symbol / initial-value forms (no block). */
  if ((is_reduce_alias(name)) && argc >= 1 && block < 0) return 1;
  /* count: the block / argument forms (bare count is size, handled natively). */
  if (sp_streq(name, "count")) return block >= 0 || argc >= 1;
  /* take/drop and reverse_each materialize transparently (the results carry
     the range's own ints). */
  if ((is_take_drop(name)) && argc == 1) return 1;
  if (sp_streq(name, "reverse_each")) return 1;
  /* min(n)/max(n)/minmax with a count return arrays of the range's ints */
  if ((is_minmax_query(name)) && argc >= 1) return 1;
  /* blockless all?/any?/none?/one?: a truthiness scan, which the materialized
     int array performs identically (an int is always truthy) (#3859). The
     pattern-argument forms scan the same elements with `===`. */
  if (block < 0 && argc <= 1 &&
      is_quantifier(name)) return 1;
  /* blockless cycle(n): an Enumerator over the range's own ints, which the
     materialized array yields identically (#3840). A countless `cycle` never
     ends, so it keeps its own emitter. */
  if (block < 0 && sp_streq(name, "cycle") && argc == 1) return 1;
  return 0;
}

/* Does Enumerable's method chain hold a find_index the program wrote (an
   Enumerable reopen; the builtin definition carries node_bi)? That method
   then answers a Hash's or an Enumerator's find_index, block and all. */
int an_enum_own_find_index(Compiler *c, int id) {
  int en = comp_core_class(c, CORE_ENUMERABLE);
  int mi = en >= 0 ? call_target(c, id, en, "find_index", 0, NULL) : -1;
  return mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
         !nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0);
}

/* A Hash Enumerable method served by materializing the hash into its
   [key, value] pair array (sp_enum_items_from) and re-dispatching as a poly
   array: reduce/inject and each_with_index block forms. The hash-native
   folds (sum/count/find/map/...) keep their own emitters. */
int hash_enum_redispatch(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  /* a Hash reopen's own method of the name is the call's target, not the
     pair array (`class Hash; def uniq = "mine"; end`) */
  if (an_reopen_owner(c, id, CORE_HASH) >= 0) return 0;
  /* so is an Enumerable reopening's method of a name builtins/ has no
     definition of (desugar_builtin_enum_calls takes the call to it) */
  if ((sp_streq(name, "uniq") || sp_streq(name, "zip") || sp_streq(name, "reverse_each") ||
       sp_streq(name, "find_all") || sp_streq(name, "sort") || sp_streq(name, "min") ||
       sp_streq(name, "max")) && an_enum_prog_method(c, name)) return 0;
  int block = nt_ref(nt, id, "block");
  /* blockless pair-order Enumerables: min/max compare the [k, v] pairs */
  if (block < 0 && (is_extrema_family(name)))
    return 1;
  /* blockless each_with_index: an external Enumerator of [[k, v], i] */
  if (block < 0 && sp_streq(name, "each_with_index")) return 1;
  /* blockless cycle: an Enumerator over the materialized pairs (T4) */
  if (block < 0 && sp_streq(name, "cycle")) return 1;
  /* blockless each_slice / each_cons on a yield (T4): a Hash site beside an
     Array site on one yield rides the pair-array redispatch. A typed Hash
     receiver keeps its own enumerator, whose each answers the Hash (CRuby). */
  if (block < 0 && (sp_streq(name, "each_slice") || sp_streq(name, "each_cons")) &&
      nt_ref(nt, id, "receiver") >= 0 && nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_YieldNode) return 1;
  /* inject(:op) / reduce(:op): the Symbol-operator fold runs over the [k, v]
     pairs, the same materialization the block form below rides (#3830) */
  if (block < 0 && (is_reduce_alias(name))) return 1;
  /* pair-array Enumerables with no dedicated hash emitter: find_index, uniq,
     zip, tally, reverse_each ride the materialized redispatch, block or not
     (#2372) */
  /* (an Enumerable reopen's own find_index is the call's target) */
  if (is_find_index(name) && an_enum_own_find_index(c, id)) return 0;
  if (sp_streq(name, "find_index") || sp_streq(name, "uniq") ||
      sp_streq(name, "zip") || sp_streq(name, "tally") ||
      sp_streq(name, "reverse_each")) return 1;
  if (block < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  /* comparator-block min/max/minmax compare the [k, v] pairs like the
     blockless forms */
  if (is_extrema_family(name)) return 1;
  if (sp_streq(name, "none?") || sp_streq(name, "one?") || sp_streq(name, "find_all")) return 1;
  if (sp_streq(name, "each_with_index")) return 1;
  if (is_reduce_alias(name)) return 1;
  /* comparator-block sort over the [k, v] pairs -> a poly array of pairs */
  if (sp_streq(name, "sort")) return 1;
  /* flat_map keeps its dedicated hash emitter */
  return 0;
}

/* True if a reduce/inject block's tail value flows FROM the accumulator param
   `accp`: a bare read of it (`...; acc`) or a call whose receiver is it
   (`acc << x`, `acc.merge(...)`). Such a tail carries the accumulator's own
   (seed) type even when the param currently infers poly, so it must not trip
   the poly-widening of the fold's result type (#3240). A call of a method
   of the seed's own class (`acc.step(x)`) answers what that method answers
   instead: one known to answer another type is not the accumulator. */
int reduce_tail_from_acc(Compiler *c, int tail, const char *accp, TyKind seed) {
  const NodeTable *nt = c->nt;
  if (tail < 0 || !accp) return 0;
  NodeKind ty_k = nt_kind(nt, tail);
  if (ty_k == NK_NONE) return 0;
  if (ty_k == NK_LocalVariableReadNode)
    return nt_str(nt, tail, "name") && sp_streq(nt_str(nt, tail, "name"), accp);
  if (ty_k == NK_CallNode) {
    /* an element read out of it answers the element, not the accumulator
       (`h[k]` walking a nested hash by a key path) */
    const char *cn = nt_str(nt, tail, "name");
    if (cn && (sp_streq(cn, "[]") || sp_streq(cn, "dig") || sp_streq(cn, "fetch"))) return 0;
    int rcv = nt_ref(nt, tail, "receiver");
    if (rcv < 0 || nt_kind(nt, rcv) != NK_LocalVariableReadNode ||
        !nt_str(nt, rcv, "name") || !sp_streq(nt_str(nt, rcv, "name"), accp)) return 0;
    if (cn && ty_is_object(seed)) {
      int mi = comp_name_responder(c, ty_object_class(seed), cn, 0);
      if (mi >= 0 && c->scopes[mi].ret != TY_UNKNOWN && c->scopes[mi].ret != seed) return 0;
    }
    return 1;
  }
  return 0;
}

/* obj.methods / public_methods / singleton_methods (call id, or -1) on an
   instance of `cid`: listable ahead of time when the class does not define
   the name itself, or the call is the builtin's own (builtin_only: a super's),
   and every ancestor is a user class whose whole method surface spinel knows
   -- not an exception, a native class, or a class whose superclass is a
   builtin. A class's instance-method list (`instance_methods` and its
   forms) also takes a class below an explicit `< BasicObject` whose chain
   surely includes Kernel or surely lacks it (an_blank_slate_kernel). */
int an_object_methods_listable(Compiler *c, int id, int cid, const char *name) {
  const NodeTable *nt = c->nt;
  if (cid < 0 || cid >= c->nclasses || class_is_exc_subclass(c, cid)) return 0;
  int bonly = id >= 0 && cplan_builtin_call(c, id);
  if (!bonly && comp_name_responder(c, cid, name, 0) >= 0) return 0;
  /* nor where it answers the name with a reader of its own: a Struct member
     or an attr named `methods` (#10345) */
  if (call_answers(c, id, cid, name, 0, NULL)) return 0;
  for (int k = cid, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++) {
    if (c->classes[k].is_native_class) return 0;
    if (c->classes[k].parent < 0 && !c->classes[k].is_struct) {
      /* (a class below BasicObject lists its chain, BasicObject's own
         methods and Kernel's where it surely includes Kernel,
         refl_object_methods_vis; an instance of one answers #methods and
         its kin only where it surely includes Kernel, and one whose Kernel
         only the run time decides stays refused) */
      if (class_def_super(nt, c->classes[k].def_node) >= 0) {
        int kern = an_blank_slate_kernel(c, cid);
        if (!(is_instance_method_list(name) ? kern >= 0 : kern == 1)) return 0;
      }
    }
  }
  return 1;
}
/* For class cid below an explicit `< BasicObject` (class_is_blank_slate): 1
   where its chain surely includes Kernel, 0 where it surely lacks it (no
   include that may run brings it in: cplan_class_kernel), -1 for one that
   only the run time decides, and for any other class */
int an_blank_slate_kernel(Compiler *c, int cid) {
  if (!class_is_blank_slate(c, cid)) return -1;
  if (elab_class_includes_kernel(c, cid)) return 1;
  return cplan_class_kernel(c, cid) == KERN_LACKS ? 0 : -1;
}

/* The argument of obj.methods / public_methods / singleton_methods: 1 for
   none or a literal `true` (the whole list), 0 for a literal `false` or
   `nil` (the object's own: its singleton methods, and for public_methods
   its class's own public instance methods too), 2 for any other value, whose
   truth picks one of the two lists at run time; -1 for more than one. */
int an_object_methods_all_arg(Compiler *c, int cid, int argc, const int *argv) {
  (void)cid;
  if (argc == 0) return 1;
  if (argc != 1 || !argv) return -1;
  NodeKind k = nt_kind(c->nt, argv[0]);
  if (k == NK_TrueNode) return 1;
  if (k == NK_FalseNode || k == NK_NilNode) return 0;
  return 2;
}

/* obj.methods / obj.public_methods (no argument, or `true`) on a builtin
   value typed `rt`: the core class whose instance it is, whose whole list
   core_class_methods.inc holds (a class that undefines inherited methods,
   as Complex does, is left out: the list is built from each ancestor's own
   rows, core_own_methods_each, which drops the undefined ones), or ""
   for a boxed receiver, whose class is known only at run time. NULL for any
   other call. A def of the name answers it itself -- one in the class or
   an ancestor the program reopens, or for a boxed receiver one anywhere --
   and self is left alone: in a reopened builtin's body it is the boxed
   value. */
const char *an_value_methods_class(Compiler *c, int recv, TyKind rt, const char *name, int argc,
                                   const int *argv) {
  if (!name || (!sp_streq(name, "methods") && !sp_streq(name, "public_methods") && !sp_streq(name, "private_methods") &&
                !sp_streq(name, "protected_methods")))
    return NULL;
  if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) return NULL;
  if (an_object_methods_all_arg(c, -1, argc, argv) != 1) return NULL;
  const char *cn = rt == TY_NIL ? "NilClass" : rt == TY_BOOL ? "TrueClass"
                 : rt == TY_INT || rt == TY_BIGINT ? "Integer" : rt == TY_FLOAT ? "Float"
                 : ty_is_string(rt) ? "String" : rt == TY_SYMBOL ? "Symbol"
                 : ty_is_range(rt) ? "Range"
                 : rt == TY_REGEX ? "Regexp" : rt == TY_RATIONAL ? "Rational"
                 : rt == TY_PROC ? "Proc" : rt == TY_TIME ? "Time"
                 : ty_is_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash"
                 : rt == TY_POLY ? "" : NULL;
  if (!cn) return NULL;
  if (!cn[0]) return an_user_defines_method(c, name) ? NULL : cn;
  for (const char *p = core_class_ancestors(cn); p && *p;) {
    size_t l;
    const char *next = core_ancestor_step(p, &l);
    char an[64];
    snprintf(an, sizeof an, "%.*s", (int)l, p);
    int uk = comp_builtin_class_named(c, an);
    if (uk >= 0 && comp_name_responder(c, uk, name, CT_OWN) >= 0) return NULL;
    p = next;
  }
  return cn;
}

/* Klass.singleton_methods: listable ahead of time when the class does not
   define the name itself and every ancestor is a user class spinel knows the
   class methods of -- not a Struct/Data (whose generated class methods are
   not scopes), an exception, a native class, or a builtin's subclass. */
static int class_method_list_listable(Compiler *c, int cid, const char *name) {
  const NodeTable *nt = c->nt;
  if (cid < 0 || cid >= c->nclasses || class_is_exc_subclass(c, cid)) return 0;
  /* a class method of the program's under the list's name answers the call */
  if (comp_name_responder(c, cid, name, CT_CMETHOD) >= 0) return 0;
  for (int k = cid, g = 0; k >= 0 && g <= c->nclasses; k = c->classes[k].parent, g++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_native_class || ci->is_struct || ci->is_data) return 0;
    if (ci->parent < 0) {
      if (class_def_super(nt, ci->def_node) >= 0) return 0;
    }
  }
  return 1;
}

/* The list `name` of the class constant `recv` names: a builtin's, unless a
   reopening defines a class method of the name; a program class's where
   class_method_list_listable says. */
static int const_method_list_foldable(Compiler *c, int recv, const char *name) {
  const char *cn = nt_str(c->nt, recv, "name");
  int ci = const_node_class_index(c, recv);
  if (builtin_class_id(cn)) return ci < 0 || comp_name_responder(c, ci, name, CT_CMETHOD) < 0;
  return class_method_list_listable(c, ci, name);
}

/* Klass.singleton_methods (with `all` or not), and a class's methods(false)
   (the same list: its singleton methods) and private_methods(false) (its
   private class methods beside Class's own), asked of a constant or of self
   in the class's body: listable ahead of time, as the singleton methods are
   (a module's private_methods are Module's own, which are not listed). */
int an_class_method_list_foldable(Compiler *c, const char *name, int recv, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (!name || recv < 0 || argc > 1) return 0;
  int single = sp_streq(name, "singleton_methods"), priv = sp_streq(name, "private_methods");
  if (!single && !priv && !sp_streq(name, "methods")) return 0;
  NodeKind ak = argc == 1 ? nt_kind(nt, argv[0]) : NK_FalseNode;
  if (ak != NK_FalseNode && !(single && ak == NK_TrueNode)) return 0;
  if (!single && argc != 1) return 0;
  int ci;
  if (nt_kind(nt, recv) == NK_ConstantReadNode) {
    if (!const_method_list_foldable(c, recv, name)) return 0;
    ci = const_node_class_index(c, recv);
    if (!priv) return 1;
  } else {
    ci = class_body_self_ci(c, recv);
    if (ci < 0 || !class_method_list_listable(c, ci, name)) return 0;
  }
  return !priv || (ci >= 0 && !comp_class_is_module(c, &c->classes[ci]));
}

/* Does the program build Method objects (`method(:x)` / `instance_method(:x)`)?
   Only then can a boxed value answering #name be a Method (#3692). */
int an_program_builds_methods(Compiler *c) {
  static const NodeTable *memo_nt = NULL; static int memo = 0;
  if (memo_nt == c->nt) return memo;
  memo_nt = c->nt; memo = 0;
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    const char *n = nt_str(c->nt, id, "name");
    if (n && (sp_streq(n, "method") || is_instance_method_name(n) ||
              sp_streq(n, "unbind"))) { memo = 1; break; }
  }
  return memo;
}

/* Does code the program may run name NameError or NoMethodError at all, or
   hold an exception it rescued (`rescue => e`, `$!`), which may be one of
   them? A boxed value's #name is then a Symbol or nil for one of them, beside
   a class's String. A method no call reaches, once reachability counts the
   methods a send reaches (Compiler.reach_passes: past the send desugars),
   runs none: a guard entry nothing calls holds its no-method arm's
   NoMethodError, which no run raises. The answer is asked anew where the
   reachability differs from the one it was of: another reach pass, or a
   method made reachable in between (a version a plan runs), as the scopes'
   reachable marks tell it (an_reach_print, which a method made
   unreachable and another made reachable leave apart). */
static unsigned an_reach_print(const Compiler *c) {
  unsigned h = (unsigned)c->nscopes * 2654435761u;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].reachable) h = (h ^ (unsigned)(s + 1)) * 16777619u;
  return h;
}
/* May this rescue clause catch a NameError no code names? One with no class
   list, or one that lists StandardError, Exception or anything but a
   constant; a clause of other classes catches a NameError only through a
   class or module the program ties to NameError by name. */
static int an_rescue_may_hold_name_error(Compiler *c, int rescue) {
  int n = 0;
  const int *ex = nt_arr(c->nt, rescue, "exceptions", &n);
  if (n == 0) return 1;
  for (int i = 0; i < n; i++) {
    if (!nt_is_const_ref_kind(nt_kind(c->nt, ex[i]))) return 1;
    const char *nm = key_name(c, ex[i]);
    if (!nm || sp_streq(nm, "StandardError") || sp_streq(nm, "Exception")) return 1;
    /* (a constant that is no class may hold either of those) */
    if (!is_builtin_exception_name(nm) && const_node_class_index(c, ex[i]) < 0) return 1;
  }
  return 0;
}
int an_program_names_name_error(Compiler *c) {
  unsigned print = c->reach_passes ? an_reach_print(c) : 0;
  if (c->names_name_error && c->names_name_error_at == c->reach_passes && c->names_name_error_reach == print)
    return c->names_name_error == 2;
  int memo = 0;
  for (int id = 0; id < c->nt->count && !memo; id++) {
    int k = nt_kind(c->nt, id);
    /* a rescue that binds what it caught, and `$!`, hold one the runtime
       raised (a call of a missing method) with neither class named */
    int binds = (k == NK_RescueNode && nt_ref(c->nt, id, "reference") >= 0 && an_rescue_may_hold_name_error(c, id)) ||
                (k == NK_GlobalVariableReadNode && nt_name_is(c->nt, id, SYM_GVAR_BANG));
    if (!binds && !nt_is_const_ref_kind(k)) continue;
    int si = c->reach_passes && id < c->node_cap ? c->nscope[id] : 0;
    const Scope *sc = si > 0 && si < c->nscopes ? &c->scopes[si] : NULL;
    if (sc && sc->def_node >= 0 && sc->name && !scope_written(c, sc)) continue;
    if (binds) { memo = 1; break; }
    const char *n = key_name(c, id);
    if (n && (sp_streq(n, "NameError") || sp_streq(n, "NoMethodError"))) memo = 1;
  }
  c->names_name_error = memo ? 2 : 1;
  c->names_name_error_at = c->reach_passes;
  c->names_name_error_reach = print;
  return memo;
}

/* Does this subtree pull from an external Enumerator (`e.next`)? Such a call
   is what ends a break-less `loop` with StopIteration (#3588). */
static int an_subtree_calls_enum_next(Compiler *c, int root) {
  const NodeTable *nt = c->nt;
  if (root < 0) return 0;
  if (nt_kind(nt, root) == NK_CallNode) {
    const char *n = nt_str(nt, root, "name");
    if (n && sp_streq(n, "next") && nt_ref(nt, root, "receiver") >= 0) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, root); nt_child_next(nt, &ci, &ch); )
    if (an_subtree_calls_enum_next(c, ch)) return 1;
  return 0;
}

/* A builtin's name an OpenStruct with a member of the name reads as that
   member, where one can reach a boxed receiver (cls_fact_may_ostruct): the
   containers' arms would answer it for the OpenStruct (size 0, first nil,
   max NoMethodError). These are the names whose builtin arms the poly
   dispatch answers boxed, beside the member; an OpenStruct answers to_s,
   inspect, to_h, dup, clone and freeze itself. */
int ostruct_member_name(const char *n) {
  static const char *const M[] = {
    "size", "length", "count", "empty?", "first", "last", "min", "max", "sum",
    "reverse", "compact", "to_sym", "strip", "chomp", "chop", "upcase", "downcase",
    "capitalize", "swapcase", "succ", "next", "abs", "round", "floor", "ceil", NULL };
  return n && str_in(n, M);
}
/* The names an OpenStruct answers with its own method, Object's or Kernel's,
   rather than with a member of the name: the typed receiver's arms
   (emit_call_openstruct_arms), its type here, and a boxed receiver's member
   reads (ostruct_member_read) all ask this one list. */
int ostruct_keeps_method(const char *n) {
  static const char *const K[] = {
    "class", "nil?", "frozen?", "freeze", "dup", "clone", "hash", "object_id",
    "itself", "tap", "then", "yield_self", "inspect", "to_s", "to_h", "each_pair",
    "send", "__send__", "instance_variables", "methods", "is_a?", "kind_of?",
    "display", NULL };
  return n && str_in(n, K);
}
/* A user class a poly value can be: one whose construction the census
   (compute_instantiated) found in reachable code, or a reopened builtin
   (Object, Integer, IO, an exception...), whose instances the runtime
   makes. The same census drops a class's arms from every poly dispatch, so
   a class it leaves out answers no call and its returns must not widen one
   (a Float `length` in a class nothing builds boxed every `poly.length` in
   the program). A module is outside the census: nothing constructs one,
   so it can answer an instance call only when mixed into (included or
   prepended by, directly or transitively) some live class or core module,
   matching codegen's an_class_can_be_reached / user_defines_or_reads. */
static int an_poly_class_live_base(Compiler *c, int k) {
  return c->classes[k].ctor_reachable ||
         (c->classes[k].core_slot >= 0 && builtin_class_id(c->classes[k].name) != 0) ||
         class_is_prim_reopen(c, k);
}
static int an_poly_mod_live(Compiler *c, int k) {
  static const Compiler *pml_c;
  static int pml_n = -1, pml_ntli = -1;
  static unsigned pml_igen, pml_sgen, pml_mgen, pml_six;
  static unsigned char *pml_live;
  if (k < 0 || k >= c->nclasses) return 0;
  unsigned igen = comp_instantiated_gen, sgen = comp_class_shape_gen();
  unsigned mgen = c->mixin_gen, six = comp_scope_index_gen();
  if (pml_c != c || pml_n != c->nclasses || pml_ntli != c->ntoplevel_includes ||
      pml_igen != igen || pml_sgen != sgen || pml_mgen != mgen || pml_six != six) {
    int nc = c->nclasses ? c->nclasses : 1;
    free(pml_live);
    pml_live = sp_xcalloc((size_t)nc, 1);
    int *work = sp_xmalloc(sizeof(int) * (size_t)nc);
    int top = 0;
    for (int i = 0; i < c->ntoplevel_includes; i++) {
      int m = c->toplevel_includes[i];
      if (m >= 0 && m < c->nclasses && !pml_live[m]) { pml_live[m] = 1; work[top++] = m; }
    }
    for (int j = 0; j < c->nclasses; j++) {
      if (!an_poly_class_live_base(c, j)) continue;
      for (int p = j, h = 0; p >= 0 && p < c->nclasses && h <= c->nclasses; p = c->classes[p].parent, h++) {
        const ClassInfo *pi = &c->classes[p];
        for (int i = 0; i < pi->nincluded_mods; i++) {
          int m = pi->included_mods[i];
          if (m >= 0 && m < c->nclasses && !pml_live[m]) { pml_live[m] = 1; work[top++] = m; }
        }
        for (int i = 0; i < pi->nprepended_mods; i++) {
          int m = pi->prepended_mods[i];
          if (m >= 0 && m < c->nclasses && !pml_live[m]) { pml_live[m] = 1; work[top++] = m; }
        }
      }
    }
    while (top > 0) {
      int cur = work[--top];
      const ClassInfo *mi = &c->classes[cur];
      for (int i = 0; i < mi->nincluded_mods; i++) {
        int m = mi->included_mods[i];
        if (m >= 0 && m < c->nclasses && !pml_live[m]) { pml_live[m] = 1; work[top++] = m; }
      }
      for (int i = 0; i < mi->nprepended_mods; i++) {
        int m = mi->prepended_mods[i];
        if (m >= 0 && m < c->nclasses && !pml_live[m]) { pml_live[m] = 1; work[top++] = m; }
      }
    }
    free(work);
    pml_c = c; pml_n = c->nclasses; pml_ntli = c->ntoplevel_includes;
    pml_igen = igen; pml_sgen = sgen; pml_mgen = mgen; pml_six = six;
  }
  return pml_live[k];
}
static int an_poly_class_live(Compiler *c, int k) {
  return an_poly_class_live_base(c, k) ||
         (comp_class_is_module(c, &c->classes[k]) && an_poly_mod_live(c, k));
}
/* See analyze_internal.h. */
int an_class_live(Compiler *c, int k) {
  return k >= 0 && k < c->nclasses && an_poly_class_live(c, k);
}
/* Whether the census leaves one of candidates pcs a class to answer `name`. */
static int an_poly_cands_live(Compiler *c, const PolyCand *pcs, int npc, const char *name) {
  for (int pi = 0; pi < npc; pi++) {
    int k = pcs[pi].cls;
    if (c->classes[k].is_native_class && comp_native_binding_class(c, k, name) >= 0
          ? c->classes[k].ctor_reachable && comp_native_method_find(c, k, name, 0, 0) >= 0
          : an_poly_class_live(c, k)) return 1;
  }
  return 0;
}
/* Is k a module of the program whose name nothing reads: no include,
   prepend or extend can place it, so no object answers its instance
   methods (a program that may name a constant at run time, const_get or
   eval, may place any). Memoized for the node table as it stands. */
static int an_module_unplaced(Compiler *c, int k) {
  static const NodeTable *memo_nt;
  static int memo_n = -1, memo_ncls, memo_any;
  static unsigned char *memo;
  const NodeTable *nt = c->nt;
  ClassInfo *ci = &c->classes[k];
  if (ci->is_native_class || !comp_class_is_module(c, ci) || !ci->name) return 0;
  if (memo_nt != nt || memo_n != nt->count || memo_ncls != c->nclasses) {
    free(memo);
    memo = sp_xcalloc((size_t)c->nclasses + 1, 1);   /* 1: read */
    memo_nt = nt; memo_n = nt->count; memo_ncls = c->nclasses; memo_any = 0;
    int n = 0;
    const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
    for (int i = 0; i < n && !memo_any; i++) {
      const char *nm = nt_str(nt, v[i], "name");
      memo_any = nm && (sp_streq(nm, "const_get") || sp_streq(nm, "eval") || sp_streq(nm, "instance_eval") ||
                        sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval") || sp_streq(nm, "constants"));
    }
    /* (the name a module or class definition is written under is no read) */
    unsigned char *defp = sp_xcalloc((size_t)nt->count + 1, 1);
    NodeKind dk[2] = { NK_ModuleNode, NK_ClassNode };
    for (int q = 0; q < 2; q++) {
      v = nt_nodes_of_kind(nt, dk[q], &n);
      for (int i = 0; i < n; i++) {
        int cp = nt_ref(nt, v[i], "constant_path");
        if (cp >= 0 && cp < nt->count) defp[cp] = 1;
      }
    }
    NodeKind kinds[2] = { NK_ConstantReadNode, NK_ConstantPathNode };
    for (int q = 0; q < 2 && !memo_any; q++) {
      v = nt_nodes_of_kind(nt, kinds[q], &n);
      for (int i = 0; i < n; i++) {
        const char *nm = nt_str(nt, v[i], "name");
        if (!nm || defp[v[i]]) continue;
        for (int j = 0; j < c->nclasses; j++) {
          /* (a suffix: a nested module's name is qualified, and a read
             that may name it counts) */
          const char *cn = c->classes[j].name;
          size_t cl = cn ? strlen(cn) : 0, nl = strlen(nm);
          if (cl >= nl && !strcmp(cn + cl - nl, nm)) memo[j] = 1;
        }
      }
    }
    free(defp);
  }
  return !memo_any && !memo[k];
}
/* Whether the census leaves `name` a class to answer it. When it leaves
   none, the call is typed from every class that defines the name. */
static int an_poly_name_live(Compiler *c, const char *name) {
  int npc = 0;
  const PolyCand *pcs = comp_poly_candidates(c, name, &npc);
  return an_poly_cands_live(c, pcs, npc, name);
}
/* ...the readers among them, a Struct's or a Data's member or an attr_reader of a class with no method of the name:
   the instance variable's type, unified into *r (the dispatch's arm reads the slot) */
static void an_user_attr_read_ty(Compiler *c, int id, const char *name, int argc, TyKind *r, int *found) {
  if (argc != 0 || !comp_name_reader_any(c, name)) return;
  int recv = nt_ref(c->nt, id, "receiver");
  int live = an_poly_name_live(c, name);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_native_class || cls_fact_excludes(c, recv, k) || (live && !an_poly_class_live(c, k))) continue;
    if (comp_name_responder(c, k, name, 0) >= 0 || !call_attr_target(c, id, k, name, CT_ATTR, NULL)) continue;
    int ix = comp_attr_ivar_index(ci, name);
    IMEMO_DEP_CLASS(k);
    TyKind t = ix >= 0 ? ci->ivar_types[ix] : TY_UNKNOWN;
    if (t == TY_UNKNOWN) continue;
    *r = *found ? ty_unify(*r, t) : t;
    *found = 1;
  }
}
/* The return a user class gives `name` at this arity, unified over every class
   that defines it and the receiver of call `id` can hold (cls_fact_excludes,
   as comp_poly_candidates_at counts the dispatch's arms), or TY_UNKNOWN when
   none does (or none has settled). The poly-dispatch union rules ask this to
   tell a name whose user answer AGREES with the builtin one from a name whose
   answer does not. */
static void an_user_attr_read_ty(Compiler *c, int id, const char *name, int argc, TyKind *r, int *found);
static TyKind an_user_read_ty(Compiler *c, int id, const char *name, int argc) {
  if (an_builtin_only) return TY_UNKNOWN;
  TyKind r = TY_UNKNOWN; int found = 0;
  an_user_attr_read_ty(c, id, name, argc, &r, &found);
  int live = an_poly_name_live(c, name);
  int recv = nt_ref(c->nt, id, "receiver");
  int nr = -1;
  const int *resp = comp_name_responders_nodep(c, name, 0, &nr);
  if (nr >= 0) {
    if (c->n_native_methods > 0) {
      int has_nat = 0;
      for (int i = 0; i < c->n_native_methods; i++)
        if (c->native_methods[i].kind == 0 && c->native_methods[i].name && sp_streq(c->native_methods[i].name, name))
          { has_nat = 1; break; }
      if (has_nat) {
        for (int k = 0; k < c->nclasses; k++) {
          if (!c->classes[k].is_native_class || cls_fact_excludes(c, recv, k)) continue;
          if (comp_native_binding_class(c, k, name) >= 0) {
            int nmk = comp_native_method_find(c, k, name, argc, 0);
            if (nmk >= 0 && native_takes(&c->native_methods[nmk], argc)) {
              TyKind nr2 = sp_streq(c->native_methods[nmk].ret, "self")
                            ? ty_object(k) : native_spec_to_ty(c->native_methods[nmk].ret);
              r = found ? ty_unify(r, nr2) : nr2; found = 1;
            }
          }
        }
      }
    }
    for (int i = 0; i < nr; i++) {
      int k = resp[2 * i], mi = resp[2 * i + 1];
      if (cls_fact_excludes(c, recv, k)) continue;
      if (c->classes[k].is_native_class && comp_native_binding_class(c, k, name) >= 0) continue;
      if (live && !an_poly_class_live(c, k)) continue;
      PolyCand arm = { .cls = k, .mi = mi, .rdcls = -1, .native = 0 };
      mi = cplan_cand_target(c, id, name, &arm, 0);
      if (mi >= 0) {
        IMEMO_DEP_SCOPE(mi);
        if (c->scopes[mi].ret != TY_UNKNOWN) {
          r = found ? ty_unify(r, c->scopes[mi].ret) : (TyKind)c->scopes[mi].ret;
          found = 1;
        }
      }
    }
    return found ? r : TY_UNKNOWN;
  }
  for (int k = 0; k < c->nclasses; k++) {
    if (cls_fact_excludes(c, recv, k)) continue;
    /* (a native class the program constructs answers a def the package
       wrote in Ruby on it as a class of the program does, below: the
       dispatch's arm is that def's, comp_native_binding_class) */
    if (c->classes[k].is_native_class && comp_native_binding_class(c, k, name) >= 0) {
      int nmk = comp_native_method_find(c, k, name, argc, 0);
      if (nmk >= 0 && native_takes(&c->native_methods[nmk], argc)) {
        TyKind nr = sp_streq(c->native_methods[nmk].ret, "self")
                      ? ty_object(k) : native_spec_to_ty(c->native_methods[nmk].ret);
        r = found ? ty_unify(r, nr) : nr; found = 1;
      }
      continue;
    }
    if (live && !an_poly_class_live(c, k)) continue;
    /* the class's arm: the table's candidate, and the method the call runs
       on it (a version, for a name with versions) */
    int mi = comp_name_responder(c, k, name, 0);
    if (mi >= 0) {
      PolyCand arm = { .cls = k, .mi = mi, .rdcls = -1, .native = 0 };
      mi = cplan_cand_target(c, id, name, &arm, 0);
    }
    if (mi >= 0 && c->scopes[mi].ret != TY_UNKNOWN) {
      r = found ? ty_unify(r, c->scopes[mi].ret) : (TyKind)c->scopes[mi].ret;
      found = 1;
    }
  }
  return found ? r : TY_UNKNOWN;
}

/* 1 when a user class defines `name` as an instance method whose return is not
   `want`. The poly dispatch emits that class's arm beside the builtin ones and
   accumulates them all in one C temp, so the call's type has to be one both can
   hold: `Tags#include?` answering an index came back through an sp_bool slot as
   true/false, and `0` -- truthy in Ruby -- arrived as false (#4072). */
int an_user_ret_disagrees(Compiler *c, const char *name, TyKind want) {
  if (!name) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    /* a native class answers by its declared bindings, as the dispatch
       arms do (#4504) -- unless the program constructs it and a def the
       package wrote in Ruby on it answers the name (comp_native_binding_class,
       #9903): that def's arm is counted with the program's classes below */
    if (!c->classes[k].is_native_class || comp_native_binding_class(c, k, name) < 0) continue;
    int nmi = comp_native_method_find(c, k, name, 0, 0);
    if (nmi >= 0) {
      TyKind r = sp_streq(c->native_methods[nmi].ret, "self")
                   ? ty_object(k) : native_spec_to_ty(c->native_methods[nmi].ret);
      if (r != want && r != TY_UNKNOWN) return 1;
    }
  }
  /* the program's classes: those whose chain answers the name */
  int nr; const int *rp = comp_name_responders(c, name, 0, &nr);
  for (int i = 0, k = 0; rp ? i < nr : k < c->nclasses; i++, k++) {
    if (rp) k = rp[2 * i];
    if (c->classes[k].is_native_class && comp_native_binding_class(c, k, name) >= 0) continue;
    /* a class nothing builds has no arm, even where no class answering
       the name is built: the dispatch is then the builtin's alone */
    if (!an_poly_class_live(c, k)) continue;
    int mi = rp ? rp[2 * i + 1] : comp_method_in_chain(c, k, name, NULL);
    if (mi < 0 || mi >= c->nscopes) continue;
    TyKind r = (TyKind)c->scopes[mi].ret;
    if (r != want && r != TY_UNKNOWN) return 1;
  }
  return 0;
}

/* Whether a chunk_while/slice_when/chunk block call is consumed by a `.to_a`
   terminal. Without one it answers a first-class Enumerator; with one, the
   poly array of runs the terminal materializes. Both the typed-receiver arm
   and the poly-receiver arm have to make the same call, or the slot the value
   lands in disagrees with what the emitter renders. */
int an_chunk_family_to_a(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    if (nt_ref(nt, w, "receiver") != id) continue;
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, "to_a") && !nt_str(nt, w, "enum_each_wrap")) return 1;
  }
  return 0;
}

/* Can this type's C slot hold a nil of its own? Integer and Float hold theirs
   beside the value (a nil flag, byte or bit); String, the arrays and every
   reference object have NULL. A bool, a Symbol, a Class, a Rational, a
   Complex, and the by-value Range and Time structs have no such value, so a
   nil in one of those slots has to be boxed.
   Stated once: the `&.` widening below asks the same question, and the two
   copies would drift. */
int an_ty_holds_nil(TyKind t) {
  return !(t == TY_BOOL || t == TY_CLASS || t == TY_SYMBOL ||
           t == TY_RATIONAL || t == TY_COMPLEX ||
           t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE ||
           t == TY_TIME || t == TY_TMS);
}

/* Is the array call `id` answers mutated in place: the receiver of an Array
   mutator, or written to a local that is? Or is its identity asked, by
   equal? on it or of it? */
static int an_to_a_result_mutated(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  {
    const int *par = comp_parent_map(c);
    int up = par && id < nt->count ? par[id] : -1;
    /* (the argument's parent is its ArgumentsNode, whose parent is the call) */
    if (up >= 0 && nt_kind(nt, up) == NK_ArgumentsNode) up = par[up];
    if (up >= 0 && nt_kind(nt, up) == NK_CallNode && nt_name_is(nt, up, SYM_EQUAL_P)) return 1;
  }
  /* the call it is the receiver of, the locals it is written to, and the
     calls on each, off the variable-site index: scanning every call per ask
     (twice over for a written result) made this a large program's hottest
     inference question, and then the scan of every local write for the
     ones it is the value of */
  int p = comp_recv_parent(c, id);
  if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id &&
      array_mutator_name(nt_str(nt, p, "name"))) return 1;
  for (int w = comp_lwrite_of_value(c, id); w >= 0; w = comp_lwrite_next(c, w)) {
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || nt_ref(nt, w, "value") != id) continue;
    const char *wn = nt_str(nt, w, "name");
    Scope *ws = comp_scope_of(c, w);
    if (!wn || !ws) continue;
    for (int e = comp_vsite_first(c, VS_RECV, NK_LocalVariableReadNode, wn, (int)(ws - c->scopes)); e >= 0;
         e = comp_vsite_next(c, e)) {
      int q = comp_vsite_node(c, e);
      if (nt_kind(nt, q) != NK_CallNode) continue;
      int r = nt_ref(nt, q, "receiver");
      if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || comp_scope_of(c, r) != ws) continue;
      const char *rn = nt_str(nt, r, "name");
      if (rn && sp_streq(rn, wn) && array_mutator_name(nt_str(nt, q, "name"))) return 1;
    }
  }
  return 0;
}
/* Is the array call `id` answers, on a parameter of its method, a value the method returns (method_value_leaves: the
   body's tail, a return's value, through an if, a case or an `||`)? An Array's to_ary answers the Array, and
   Array.wrap's `object.to_ary || [object]` hands that object back to its caller. (A receiver of another kind, a lazy
   chain held in a local, has its own emitter.) */
/* (is local rn of method scope sc a parameter, or one every write of which is a parameter's read or nil: `x = o;
   x = nil if c`?) */
static int an_local_holds_param(Compiler *c, int sc, const char *rn) {
  const NodeTable *nt = c->nt;
  LocalVar *lv = rn ? scope_local(&c->scopes[sc], rn) : NULL;
  if (!lv) return 0;
  if (lv->is_param) return 1;
  int any = 0;
  for (int w = comp_lvw_first_sc(c, sc, rn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (comp_scope_of(c, w) != &c->scopes[sc] || !wn || !sp_streq(wn, rn)) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode) return 0;
    int v = nt_ref(nt, w, "value");
    if (nt_kind(nt, v) == NK_NilNode) continue;
    if (nt_kind(nt, v) != NK_LocalVariableReadNode || comp_scope_of(c, v) != &c->scopes[sc]) return 0;
    LocalVar *pv = scope_local(&c->scopes[sc], nt_str(nt, v, "name"));
    if (!pv || !pv->is_param) return 0;
    any = 1;
  }
  return any;
}
static int an_to_a_result_returned(Compiler *c, int id) {
  int sc = id < c->nt->count ? c->nscope[id] : -1, recv = nt_ref(c->nt, id, "receiver");
  if (sc < 0 || sc >= c->nscopes || c->scopes[sc].def_node < 0) return 0;
  /* (a parenthesized sequence's value is its last statement's: `(x = o; x = nil if c; x).to_ary`) */
  for (int d = 0; d < 8 && recv >= 0 && nt_kind(c->nt, recv) == NK_ParenthesesNode; d++) {
    int body = nt_ref(c->nt, recv, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &bn) : NULL;
    recv = bb && bn > 0 ? bb[bn - 1] : body;
  }
  if (recv < 0 || nt_kind(c->nt, recv) != NK_LocalVariableReadNode || comp_scope_of(c, recv) != &c->scopes[sc]) return 0;
  if (!an_local_holds_param(c, sc, nt_str(c->nt, recv, "name"))) return 0;
  return method_returns_node(c, sc, id);
}
/* The answer the poly-receiver section reaches, filtered through the question
   above. Every concrete type that section returns becomes the C type of the ONE
   temp the dispatch accumulates into, and a user class's arm writes its own
   return into that same temp -- so a disagreeing return reads back through the
   wrong union member. `Chain#join` answering a Chain came back through the
   builtin's `const char *` as `.v.s` and printed "" (#4083); `Tags#include?`
   answering an index came back through an sp_bool (#4072). Three arms in that
   section had thought to ask; the rest had not, which is why the answer
   depended on which name you picked. Ask once, on the way out. */
static TyKind an_reader_ret(Compiler *c, int k, int rdcls, const char *name) {
  int iv = comp_attr_ivar_index(&c->classes[rdcls], comp_resolve_alias(c, k, name));
  TyKind r = iv >= 0 ? ivar_value_ty(&c->classes[rdcls], iv) : TY_UNKNOWN;
  return r == TY_POLY && (is_len_alias(name) || sp_streq(name, "to_i")) ? TY_UNKNOWN : r;
}

static TyKind an_poly_concrete(Compiler *c, int id, const char *name, TyKind t) {
  if (ty_is_untyped(t) || !name) return t;
  /* The builtin-only re-derivation asks what this call would be if NO user
     class owned the name, so the union with a user return is the one thing it
     must not take: the dispatch records that answer to shape its BUILTIN arm,
     and a poly there made the arm assign sp_poly_values()'s raw sp_PolyArray *
     into the boxed slot the user arms need. */
  if (an_builtin_only) return t;
  /* the classes answering the name that the receiver can hold (the class
     facts, #8530), as the dispatch counts its arms; memoized: this ran
     comp_method_in_chain over every class on every poly call (#4965) */
  int npc = 0;
  const PolyCand *pcs = comp_poly_candidates_at(c, id, name, &npc);
  for (int pi = 0; pi < npc; pi++) {
    int k = pcs[pi].cls;
    /* A native class's methods are its declared bindings, and that is the
       rule the poly dispatch counts candidates by (codegen's iocand loop,
       #4474): a Ruby-side def on one -- IO::Buffer#read over an IO -- is no
       dispatch arm, so its return must not widen the builtin answer either.
       This loop was the one place still counting them after 97589546 changed
       the codegen half: `[$stdin, nil][0].read(4)` was typed poly here while
       the poly-IO arm answered its raw const char *, and the C did not
       build. an_user_read_ty and the dispatch union already skip them. */
    /* Unlike the bare union, a dead class is skipped even when the census leaves the name no live
       class: t is the builtin answer, so the union is never empty, and the dispatch builds no dead arm. */
    if (c->classes[k].is_native_class || !an_poly_class_live(c, k)) continue;
    int mi = cplan_cand_target(c, id, name, &pcs[pi], 0);   /* (the method its arm calls) */
    if ((mi < 0 || mi >= c->nscopes) && pcs[pi].rdcls < 0) continue;
    TyKind r = mi >= 0 && mi < c->nscopes ? (TyKind)c->scopes[mi].ret : an_reader_ret(c, k, pcs[pi].rdcls, name);
    if (r == t || ty_is_unknown_or_void(r)) continue;
    /* A nil answer FITS a slot that has a nil of its own -- a NULL array is
       nil, and that is exactly why the array trio may stay concrete (#3461).
       Widening those would leave the builtin arm's sp_PolyArray * meeting an
       sp_RbVal, which is the shape #3461 fixed. */
    if (r == TY_NIL && an_ty_holds_nil(t)) continue;
    return TY_POLY;
  }
  return t;
}

/* See analyze_internal.h. */
TyKind an_subclass_dispatch_ret(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  /* (a name a builtin or Object answers has their arms in the dispatch too;
     a block, a method_missing or a runtime name leaves the arms to more
     than the methods' plain returns. A writer's call answers its argument,
     not the method's return; a `&.` call's emitter reads an Integer or Float
     answer through the boxed one's nil) */
  if (an_builtin_only || !name || nt_ref(nt, id, "block") >= 0 ||
      is_writer_name(name) || nt_safe_nav(nt, id) ||
      core_method_name_any(name) || object_instance_method_name(name) ||
      nt_str(nt, id, "dyn_name") || nt_int(nt, id, "dyn_arm", 0) ||
      an_user_defines_or_reads(c, "method_missing")) return TY_POLY;
  int npc = 0;
  const PolyCand *pcs = comp_poly_candidates_at(c, id, name, &npc);
  TyKind r = TY_UNKNOWN;
  for (int pi = 0; pi < npc; pi++) {
    int k = pcs[pi].cls;
    if (!an_poly_class_live(c, k)) continue;
    if (c->classes[k].is_native_class) {
      /* (a native class is a candidate of every name: one with neither a
         binding nor a def of the name -- an IO::Buffer's arm of a base
         class's dispatch to its subclasses' methods -- raises NoMethodError
         there and answers nothing, so it leaves the type to the others) */
      if (pcs[pi].mi < 0 && comp_native_method_find(c, k, name, 0, 0) < 0) continue;
      return TY_POLY;
    }
    TyKind kr;
    if (pcs[pi].rdcls >= 0) {
      /* a reader's arm answers its ivar, as the boxed dispatch's union
         takes it (an_reader_ret); a call passing an argument gets no
         reader arm, only the raise */
      if (nt_ref(nt, id, "arguments") >= 0) return TY_POLY;
      kr = an_reader_ret(c, k, pcs[pi].rdcls, name);
      /* (an Integer or a Float only: their slots carry a nil the ivar may
         hold (poly_dispatch_nullable). Any other answer is read unchecked
         where the nil facts miss a nil -- one a writer through the base,
         instance_variable_set or a subclass's own initialize leaves --
         where the boxed dispatch raised NoMethodError on it) */
      if (kr != TY_INT && kr != TY_FLOAT && kr != TY_UNKNOWN) return TY_POLY;
    } else {
      int mi = cplan_cand_target(c, id, name, &pcs[pi], 0);   /* (the method its arm calls) */
      if (mi < 0 || mi >= c->nscopes) return TY_POLY;
      if (c->scopes[mi].yields) return TY_POLY;
      kr = (TyKind)c->scopes[mi].ret;
    }
    /* (an answer not typed yet waits while inference is optimistic. An
       Integer that may be nil is the boxed dispatch's too: the call's slot
       carries its nil, as nullable_int_value marks the call for it
       (poly_dispatch_nullable, which counts a reader over a scalar ivar),
       settled after these rounds) */
    if (kr == TY_UNKNOWN) return g_infer_optimistic ? TY_UNKNOWN : TY_POLY;
    if (kr == TY_VOID || kr == TY_NIL) return TY_POLY;
    /* (--int-overflow=promote widens an Integer return after these rounds,
       so the answer is boxed there: an Integer typed here would go stale,
       a block parameter fed by it kept Integer) */
    if (kr == TY_INT && g_promote_mode) return TY_POLY;
    /* (an Integer arm beside a Bignum one joins to the Bignum, and the
       dispatch's arms store their answers as they are: the Integer's would
       go into the Bignum slot unconverted) */
    if (r != TY_UNKNOWN && r != kr && (r == TY_BIGINT || kr == TY_BIGINT)) return TY_POLY;
    r = r == TY_UNKNOWN ? kr : ty_unify(r, kr);
  }
  return r == TY_UNKNOWN ? TY_POLY : r;
}

/* Class-value arms share the result slot with the instance and builtin
   arms, even when no instance method owns the name. Only this call's
   targets can widen it; unrelated class methods must not change the slot. */
void an_record_poly_builtin_ty(Compiler *c, int id, TyKind t) {
  if (!an_pure_reads && c->poly_builtin_ty && id < c->node_cap)
    comp_set_poly_builtin_ty(c, id, t);
}

static TyKind an_class_concrete_ret(Compiler *c, int id, TyKind orig, TyKind widened) {
  if (widened != orig) an_record_poly_builtin_ty(c, id, orig);
  return widened;
}

TyKind an_class_concrete(Compiler *c, int id, const char *name, TyKind t) {
  if (an_builtin_only || t == TY_POLY || t == TY_UNKNOWN || t == TY_VOID ||
      !cplan_boxed_cmethod(c, id, name)) return t;
  { int ac = 0;
    call_args(c->nt, id, &ac);
    if (!call_is_setter_assign(c->nt, id) && cplan_boxed_sg_reaches(c, id, name, ac))
      return an_class_concrete_ret(c, id, t, TY_POLY); }
  int targets[CPT_MAX];
  int n = cplan_targets(c, id, targets, CPT_MAX);
  if (n == CPT_UNKNOWN) return an_class_concrete_ret(c, id, t, TY_POLY);
  TyKind j = t;
  for (int i = 0; i < n; i++) {
    Scope *s = &c->scopes[targets[i]];
    if (!s->is_cmethod) continue;
    /* a class method no Class value the receiver holds reaches has no arm
       (poly_cls_value_cands): Shellwords.split beside `{b: Integer}` */
    if (!poly_cls_value_reaches(c, id, s->class_id)) continue;
    /* nor one the dispatch leaves out, a module's own class method no box
       can hold or reach (poly_cls_arm_left_out): `Params.sub` beside a
       String's sub */
    if (poly_cls_arm_left_out(c, id, s->class_id, targets[i])) continue;
    /* nor one that cannot take the call's arguments: it only raises
       (cplan_target_binds), `def self.split(s, keys, values, present)` */
    if (!cplan_target_binds(c, id, targets[i])) continue;
    TyKind r = (TyKind)s->ret;
    if (r == j || ty_is_unknown_or_void(r)) continue;
    if (r == TY_NIL && an_ty_holds_nil(j)) continue;
    /* two Arrays meet in the boxed Array, which holds either: a String's
       split beside a module's `def self.split = [1, s]` (a String Array
       moves in as its handles,
       sp_StrArray_to_poly_handles) */
    if (ty_is_array(r) && ty_is_array(j)) { j = TY_POLY_ARRAY; continue; }
    return an_class_concrete_ret(c, id, t, TY_POLY);
  }
  /* the plan lists the call's target, but the dispatch arms every class
     method of the name the receiver may hold (poly_cls_value_cands): one the
     plan does not name (Splitter.split beside Shellwords.split, with a Class
     value the walk cannot name in the receiver) shares the slot as well */
  int ncc = 0;
  const PolyCand *cc = comp_cmethod_candidates(c, name, &ncc);
  for (int i = 0; i < ncc; i++) {
    int k = cc[i].cls, mi = cplan_cand_target(c, id, name, &cc[i], CT_CMETHOD);
    if (mi < 0 || mi >= c->nscopes || is_builtin_reopen(c->classes[k].name)) continue;
    if (!poly_cls_value_reaches(c, id, k) || poly_cls_arm_left_out(c, id, k, mi) ||
        !cplan_target_binds(c, id, mi)) continue;
    TyKind r = (TyKind)c->scopes[mi].ret;
    if (r == j || ty_is_unknown_or_void(r)) continue;
    if (r == TY_NIL && an_ty_holds_nil(j)) continue;
    if (ty_is_array(r) && ty_is_array(j)) { j = TY_POLY_ARRAY; continue; }
    return an_class_concrete_ret(c, id, t, TY_POLY);
  }
  return an_class_concrete_ret(c, id, t, j);
}

static TyKind infer_call_inner(Compiler *c, int id);

/* A builtin call whose count the arity guard refuses raises before it
   answers, so any type is sound for it; nil lets the shapes that need one
   -- a send candidate, which is dropped when it types unknown, an argument
   -- compile down to the raise instead of a miss. The guard runs after a
   few arms of emit_call, so none of those may claim a call it refuses, or
   the value typed here is not the one emitted. */
/* The type of an implicit-self call to `name` bound to `mi` in scope `self`:
   the method's return unified with every descendant's direct override,
   since codegen's dispatch switches over them all. */
static TyKind cmethod_setter_assign_ty(Compiler *c, int id, int mi);
static TyKind an_self_call_ret(Compiler *c, Scope *self, const char *name, int mi, int id) {
  TyKind r = an_user_call(c, id, mi, c->scopes[mi].is_cmethod ? UC_CMETH : UC_INST, self->class_id);
  /* an assignment through a writer is its argument whichever class's
     writer the dispatch runs, so no override's return widens it */
  if (c->scopes[mi].is_cmethod && cmethod_setter_assign_ty(c, id, mi) != TY_UNKNOWN) return r;
  return dispatch_ret_over(c, self->class_id, name, self->is_cmethod, mi, r, id);
}
/* `k[]` or `k[1, 2, 3]` on a boxed receiver: no builtin `[]` takes that
   many arguments, so the call was left untyped; a Struct or Data class
   value takes it as `new`, which the call's emitter branches to
   (emit_boxed_class_aref), so in a program with such a class the call's
   value is boxed. */
static int boxed_struct_aref_may_construct(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  int recv = nt_ref(c->nt, id, "receiver");
  if (!nm || !sp_streq(nm, "[]") || recv < 0 || comp_ntype(c, recv) != TY_POLY) return 0;
  for (int ci = 0; ci < c->nclasses; ci++)
    if (cplan_aref_builds(c, id, ci)) return 1;
  return 0;
}

/* The right operand of a builtin arithmetic operator (`10 - yield`), or -1. */
static int arith_right_operand(const NodeTable *nt, int n) {
  const char *op = nt_str(nt, n, "name");
  if (!op || !(is_add_sub_mul(op) || is_div_or_mod(op))) return -1;
  int an = nt_ref(nt, n, "arguments"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  return ac == 1 ? nt_paren_single(nt, av[0]) : -1;
}

/* Whether `call`, a builtin on a yield of a method inlined per call site,
   has an answer in ty_recv_builtin_result for every site's block kind: the
   condition under which the yield is widened to poly (YU_RECEIVER below) and
   each site's call is typed from that table at codegen
   (yield_builtin_method_site_type). A proc-form or lowered method runs one
   body for every site, with no per-site typing to lean on. */
/* The yield at the root of a chain of such builtins (`yield.reverse.first`),
   or -1. Each link must be a block-less call. The chain goes on through an
   arithmetic operator's right operand where its receiver leads to no yield
   (`(10 - yield).floor`). */
static int yield_recv_chain_root_in(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth >= 16) return -1;
  if (nt_kind(nt, n) == NK_YieldNode) return n;
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") >= 0) return -1;
  int y = yield_recv_chain_root_in(nt, nt_ref(nt, n, "receiver"), depth + 1);
  return y >= 0 ? y : yield_recv_chain_root_in(nt, arith_right_operand(nt, n), depth + 1);
}
static int yield_recv_chain_root(const NodeTable *nt, int call) {
  return yield_recv_chain_root_in(nt, call, 0);
}
/* arg1's kind and whether a one-argument Range literal's own bound is
   Float-typed -- see the declaration in analyze_internal.h. Only reads
   comp_ntype's already-settled cache, so either of ty_recv_builtin_result's
   two callers (this file's mutable Compiler*, or codegen_util.c's const
   one) can call it identically. */
void ty_recv_call_extra_args(const Compiler *c, const int *av, int argc,
                              TyKind *arg1, int *range_has_float_bound) {
  const NodeTable *nt = c->nt;
  *arg1 = argc >= 2 && av ? comp_ntype(c, av[1]) : TY_UNKNOWN;
  *range_has_float_bound = 0;
  if (argc == 1 && av && comp_ntype(c, av[0]) == TY_RANGE &&
      nt_kind(nt, av[0]) == NK_RangeNode) {
    int l = nt_ref(nt, av[0], "left"), r = nt_ref(nt, av[0], "right");
    if ((l >= 0 && comp_ntype(c, l) == TY_FLOAT) ||
        (r >= 0 && comp_ntype(c, r) == TY_FLOAT))
      *range_has_float_bound = 1;
  }
}
/* `call`'s receiver is the argless, blockless `cycle` (the endless form), so
   the call bounds that infinite enumerator. */
static int yield_is_cycle_recv(const NodeTable *nt, int call) {
  int r = nt_ref(nt, call, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_CallNode || nt_ref(nt, r, "block") >= 0) return 0;
  const char *rn = nt_str(nt, r, "name");
  int ra = nt_ref(nt, r, "arguments");
  int rac = 0; if (ra >= 0) nt_arr(nt, ra, "arguments", &rac);
  return rn && sp_streq(rn, "cycle") && rac == 0;
}
/* What the chain from the yield up to `node` answers at a site whose block
   answers `bt`, by ty_recv_builtin_result one link at a time. */
static int yield_recv_chain_kind(Compiler *c, int node, TyKind bt, TyKind *out) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, node) == NK_YieldNode) { *out = bt; return 1; }
  TyKind rk;
  int recv = nt_ref(nt, node, "receiver"), rhs = arith_right_operand(nt, node);
  int on_recv = yield_recv_chain_root(nt, recv) >= 0;
  int on_rhs = recv >= 0 && yield_recv_chain_root(nt, rhs) >= 0;
  if (on_recv) { if (!yield_recv_chain_kind(c, recv, bt, &rk)) return 0; }
  else if (!on_rhs) return 0;
  else {
    /* `10 - yield` is of the site's kind only where it is typed boxed
       (yield_operator_site_type); elsewhere every site has the node's */
    rk = comp_ntype(c, node);
    if (rk != TY_POLY) { *out = rk; return !ty_is_unknown_or_void(rk); }
    rk = comp_ntype(c, recv);
  }
  int an = nt_ref(nt, node, "arguments"), ac = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  /* first(n) / take(n) over the endless cycle of a site's array: the bounded
     elements, boxed as a poly array beside any other site's (T4). The fold
     (emit_cycle_bounded_expr) boxes them to match. */
  if (rk == TY_ENUMERATOR && (ac == 1 && (nt_name_is(nt, node, SYM_FIRST) ||
      sp_streq(nt_str(nt, node, "name"), "take"))) && yield_is_cycle_recv(nt, node) &&
      comp_builtin_kind_reopen_mi(c, node, TY_ENUMERATOR, nt_str(nt, node, "name")) < 0) { *out = TY_POLY_ARRAY; return 1; }
  /* Was `ac == 1` only (dig/[]/sample's own 1-arg needs); widened to any
     ac >= 1 so clamp's 2-arg form also gets its first bound's kind --
     every other existing arm here only ever matched ac == 1 anyway, so
     this changes no existing answer. */
  TyKind a0 = ac >= 1 && av ? comp_ntype(c, av[0]) : TY_UNKNOWN;
  TyKind a1; int rhfb;
  ty_recv_call_extra_args(c, av, ac, &a1, &rhfb);
  /* The table names the builtin's answer, and a program that reopened the
     kind's class with its own method of the name runs that one instead.
     That reopen is what codegen calls for such a site, so the site answers
     its return type. An Array's or Hash's reopen of a builtin name is
     dispatched too since #7078; declining it here, as before that, left the
     yield typed as one site, and `yield.first` over a Hash reopen and an
     Array block wrote the Array's element into the reopen's Symbol slot (a
     C compile error). */
  { const char *rn = nt_str(nt, node, "name");
    /* a call an alias captured the builtin for (builtin_only) runs the builtin */
    int rmi = cplan_builtin_call(c, node) ? -1 : comp_builtin_kind_reopen_mi(c, node, rk, rn);
    if (rmi >= 0) {
      /* still settling in an early round is not a reason to decline: the
         site is answered by the reopen either way, and codegen reads the
         settled return */
      TyKind rr = method_call_ret(c, rmi, node);
      *out = (rr == TY_UNKNOWN || rr == TY_VOID) ? TY_POLY : rr;
      return 1;
    } }
  if (on_rhs) {
    /* a yield on an operator's right: numbers are answered from both
       operands' kinds at this site, as yield_operator_site_type does */
    const char *op = nt_str(nt, node, "name");
    TyKind at, num;
    if (!yield_recv_chain_kind(c, rhs, bt, &at)) return 0;
    num = comp_number_op_reopened(c, node, rk, op) ? TY_UNKNOWN : ty_scalar_arith_result(op, rk, at);
    if (num != TY_UNKNOWN) {
      *out = num == TY_INT && g_promote_mode && !sp_streq(op, "%") ? TY_POLY : num;
      return 1;
    }
    if (!on_recv) return 0;
  }
  const struct BuiltinOp *row;
  if (ty_recv_builtin_result(nt_str(nt, node, "name"), ac, a0, a1, rhfb, rk, g_promote_mode, out, &row)) {
    /* the row the site's answer came from is the call's, as for any call a
       row answers; the last site's stays (codegen emits the node per site) */
    if (row && an_bop_records(c, node)) c->bop_inf[node] = row;
    return 1;
  }
  return an_yield_site_builtin_answer(c, node, rk, out);
}
static int yield_recv_builtin_every_site(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, call) != NK_CallNode) return 0;
  int y = yield_recv_chain_root(nt, call);
  if (y < 0 || y == call) return 0;
  Scope *ys = comp_scope_of(c, y);
  if (!ys || ys->is_proc_form || ys->is_lowered_yield) return 0;
  int ymi = (int)(ys - c->scopes);
  int tails[32], any = 0;
  int nsite = yield_block_tails(c, ymi, tails, 32);
  for (int s = 0; s < nsite; s++) {
    TyKind bt = tails[s] >= 0 ? infer_type(c, tails[s]) : TY_NIL, rr;
    if (bt == TY_UNKNOWN) continue;
    any = 1;
    if (!yield_recv_chain_kind(c, call, bt, &rr)) return 0;
  }
  return any;
}

static int poly_kind_row_call(Compiler *c, int id);
/* A boxed receiver's Class value answers what the builtin Module and Class
   methods answer for its class (the class-value arms of the plan's
   class-tag switch, cplan_poly_cls_values): asked with the receiver faced a
   Class, where the plan has such an arm. The call is boxed then, the arms
   beside the other values' NoMethodError. */
static int poly_cls_value_answers(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0 || !is_class_value_reflection(nt_str(c->nt, id, "name")) || an_builtin_only || face_active() ||
      comp_ntype(c, recv) != TY_POLY) return 0;
  if (cplan_poly_cls_values(c, id).n == 0) return 0;
  an_face_push(recv, TY_CLASS);
  TyKind kt = infer_call(c, id);
  an_face_pop();
  return !ty_is_unknown_or_void(kt);
}
TyKind infer_call(Compiler *c, int id) {
  /* a boxed receiver's call of a method the program's Integer reopening
     defines answers what its Bignum arm answers too
     (desugar_builtin_scalar_calls' bx_big_call) */
  { static int big_skip = -1;
    int bc = (int)nt_int(c->nt, id, "bx_big_call", -1);
    if (bc >= 0 && big_skip != id && !an_builtin_only) {
      int sv = big_skip;
      big_skip = id;
      TyKind t = infer_call(c, id);
      big_skip = sv;
      TyKind bt = infer_type(c, bc);
      /* (boxed where they differ: the arms assign one slot) */
      return t == TY_UNKNOWN || bt == TY_UNKNOWN || t == bt ? t : TY_POLY;
    } }
  /* (a boxed receiver's reader that leaves its `&b` unused answers the blockless call, as it is emitted) */
  { int r = nt_ref(c->nt, id, "receiver");
    if (r >= 0 && nt_ref(c->nt, id, "block") >= 0 && comp_ntype(c, r) == TY_POLY && call_ignored_block_drops(c, id)) {
      return infer_call_without_block(c, id);
    } }
  /* a receiver that folded to a constant after the early rewrite of a
     singleton alias of a builtin's class method (`k = Integer; k.root(25)`),
     and a call on self in a class method, which the inherited copies made
     since then take from the classes that define the alias's name */
  if (c->has_cm_builtin_alias && !an_pure_reads) rewrite_builtin_cm_alias_call(c, id);
  /* a builtin call a desugar built (desugar_builtin, beside builtin_only)
     answers what the builtin alone answers, as it is emitted: a reopened
     class's own method of the name is no candidate */
  if (!an_builtin_only && nt_pass_flag(c->nt, id, NT_PF_DESUGAR_BUILTIN) && nt_ref(c->nt, id, "receiver") >= 0)
    return an_builtin_answer(c, id);
  /* `klass.instance_method(name).parameters` answered by the reflection table */
  if (refl_im_params_call(c, id)) return TY_POLY_ARRAY;
  /* the class arm of a builtin's receiver test (`__r.is_a?(K) ? __r.m { }
     : ...`, enum_own) answers what the classes' own methods answer, as the
     emitter dispatches it: typed as the builtin (any? is a Boolean), a
     truthy String from `def any? = @v` read as false (#4952). Not the
     builtin's answer alone (an_builtin_answer), which the dispatch's builtin
     arm takes: a Hash's `none? { }` loop beside a class's `none?` answering
     a Symbol was read as the box and assigned its Boolean to the slot. */
  if (!an_builtin_only &&nt_int(c->nt, id, "enum_own", 0)) {
    /* a receiver typed since as an Array (`nested = a.map.with_index { }`)
       is no class's instance: with a block the arm is Array's own loop, as
       the emitter emits it, and answers what that answers */
    /* ...not where the receiver is a builtin only for the moment: an arm of
       a boxed receiver's dispatch pins it to one kind (a face, or a view
       while codegen emits the arm), and the call stays what the arms
       together answer (a Hash's group_by arm boxed its Enumerator twice) */
    { int orv = nt_ref(c->nt, id, "receiver");
      TyKind ort = orv >= 0 ? comp_ntype(c, orv) : TY_UNKNOWN;
      if (ty_is_array(ort) && nt_ref(c->nt, id, "block") >= 0 && !face_active() && view_depth() == 0)
        return infer_call_inner(c, id); }
    const char *on = nt_str(c->nt, id, "name");
    TyKind r = TY_UNKNOWN;
    /* A receiver the site types as one immediate kind (a Symbol behind
       `is_a?(Symbol)`, as the json package tests before `obj.as_json`) is
       that one reopening's instance, and the emitter calls its method
       straight: the arm answers that method alone. Unified over every
       class's own, the arm read boxed while the call it holds answered
       nothing, and `cond ? void_call : value` did not build. */
    int orv1 = nt_ref(c->nt, id, "receiver");
    TyKind ort1 = orv1 >= 0 ? comp_ntype(c, orv1) : TY_UNKNOWN;
    int one_kind = !face_active() && view_depth() == 0 &&
                   (ort1 == TY_SYMBOL || ort1 == TY_STRING || ort1 == TY_INT || ort1 == TY_FLOAT || ort1 == TY_NIL || ort1 == TY_BOOL);
    for (int k = 0; on && k < c->nclasses; k++) {
      /* not Enumerable's own method: the arm never dispatches to it
         (desugar_builtin_enum_calls), its includers' copies answer */
      if (c->classes[k].is_native_class || sp_streq(c->classes[k].name, "Enumerable")) continue;
      if (one_kind && !(is_builtin_reopen_name(c->classes[k].name) && infer_builtin_self(c, k) == ort1)) continue;
      int mi = call_target(c, id, k, on, CT_OWN, NULL);
      if (mi < 0) continue;
      /* A class whose own return has not settled contributes nothing, as
         the poly dispatch's union rule has it: it unifies in on a later
         round once it does. Holding the whole arm unknown until every
         class settled held it forever where one never does (a method that
         reads an ivar no code assigns), and the unknown reached codegen,
         which seeded the dispatch's slot as an Integer while the arms
         stored the Strings and Hashes their methods answer. */
      if (c->scopes[mi].ret == TY_UNKNOWN) continue;
      r = r == TY_UNKNOWN ? (TyKind)c->scopes[mi].ret : ty_unify(r, (TyKind)c->scopes[mi].ret);
    }
    if (r != TY_UNKNOWN) {
      /* the arm shares its slot with the builtin's; a class answering what
         the builtin would keeps that type, any other answer rides boxed */
      TyKind bt = infer_call_inner(c, id);
      return (bt == r || bt == TY_UNKNOWN) ? r : TY_POLY;
    }
  }
  TyKind t = infer_call_inner(c, id);
  /* a call on a boxed receiver that holds a class whose method never answers
     (it only raises, or ends in a throw or an exit), where another class's
     method or reader of the name does: that one is no arm, as the receiver
     never holds its class, but the dispatch is one of a boxed value all the
     same (`1 + o.m`). Where nothing of the name answers, or the receiver's
     classes are not known, the call stays as it is and widens no slot. */
  if ((t == TY_VOID || (t == TY_UNKNOWN && !g_infer_optimistic)) && !an_builtin_only) {
    int vr = nt_ref(c->nt, id, "receiver");
    const char *vn = nt_str(c->nt, id, "name");
    const ClsSet *vs = vn && vr >= 0 && comp_ntype(c, vr) == TY_POLY ? cls_fact_node(c, vr) : NULL;
    int never = 0;
    for (int k = vs && !vs->all ? cls_set_next(vs, -1) : -1; k >= 0 && k < c->nclasses && !never; k = cls_set_next(vs, k)) {
      int m = call_target(c, id, k, vn, 0, NULL);
      never = m >= 0 && ty_is_unknown_or_void((TyKind)c->scopes[m].ret);
    }
    int answers = never && comp_name_reader_any(c, vn);
    for (int m = never && !answers ? an_scopes_named_first(c, vn) : -1; m >= 0 && !answers; m = an_scopes_named_next(c, vn, m))
      answers = c->scopes[m].class_id >= 0 && !ty_is_unknown_or_void((TyKind)c->scopes[m].ret);
    if (answers) t = TY_POLY;
  }
  /* a Class value the boxed receiver holds answers by its class method of
     the name, which the dispatch arms ahead of the builtin's shortcut
     (cplan_cls_value_arm): the slot holds that answer too */
  if (!an_builtin_only && !ty_is_untyped(t) && cplan_cls_value_arm(c, id))
    t = an_class_concrete(c, id, nt_str(c->nt, id, "name"), t);
  if (t == TY_UNKNOWN && boxed_struct_aref_may_construct(c, id)) return TY_POLY;
  /* a boxed receiver's ancestors, included_modules or subclasses has the class value's arm beside the program's
     (poly_class_reflect_arm), an Array: an answer of another type, the program's Array subclass, is boxed with it */
  if (!an_builtin_only && !ty_is_untyped(t) && t != TY_POLY && t != TY_POLY_ARRAY && cplan_poly_reflect_array_arm(c, id)) return TY_POLY;
  int av = t == TY_UNKNOWN ? builtin_arity_violation(c, id, 0) : 0;
  if (av) return av == 2 ? TY_POLY : TY_NIL;
  /* a count every builtin refuses where a method_missing may answer the
     call (the full branch of a `**` split among them): what that answers,
     boxed */
  if (t == TY_UNKNOWN && builtin_count_refused_boxed(c, id)) return TY_POLY;
  if (t == TY_UNKNOWN && poly_kind_row_call(c, id)) return TY_POLY;
  if (t == TY_UNKNOWN && poly_cls_value_answers(c, id)) return TY_POLY;
  /* an Enumerable walk with a literal block on a boxed receiver that nothing
     above typed (`h = Hash.new(0)` that no store typed, filled through a
     tap's block parameter): the emitter drives the block through the
     runtime walk (sp_poly_enum_proc), whose answer is boxed. Typed unknown,
     the call was a NoMethodError, or emitted for its effect and read as nil
     (#12772). */
  if (t == TY_UNKNOWN && !g_infer_optimistic && nt_kind(c->nt, id) == NK_CallNode) {
    const char *wn = nt_str(c->nt, id, "name");
    int wr = nt_ref(c->nt, id, "receiver"), wb = nt_ref(c->nt, id, "block");
    /* (a variable's read: a chain on a blockless call, `kw.transform_values
       .each_with_index { }`, is the Enumerator lowering's) */
    NodeKind wrk = wr >= 0 ? nt_kind(c->nt, nt_paren_single(c->nt, wr)) : NK_NONE;
    int wac = 0; call_args(c->nt, id, &wac);
    if (wn && wb >= 0 && nt_kind(c->nt, wb) == NK_BlockNode && poly_enum_op_for(wn) && wac == 0 && !nt_safe_nav(c->nt, id) &&
        (nt_is_lvar_or_ivar_read_kind(wrk)) && comp_ntype(c, wr) == TY_POLY)
      return TY_POLY;
    /* the same walk with a callable for its block, as the arm of a nil test
       (fwd_nil_test_kept_forward): the conditional's other arm is the
       blockless call, an Enumerator, and an untyped arm left that the type
       of both, where this one's value is boxed */
    if (wn && wb >= 0 && nt_kind(c->nt, wb) == NK_BlockArgumentNode && nt_int(c->nt, wb, "fwd_nil_tested", 0) &&
        poly_enum_op_for(wn) && wr >= 0 && comp_ntype(c, wr) == TY_POLY)
      return TY_POLY;
  }
  return t;
}

/* The call's trailing keyword hash says `exception: false` (the literal:
   the form that asks for nil instead of a raise). */
static int kconv_noraise_kw(Compiler *c, int argc, const int *argv) {
  if (argc < 1) return 0;
  int kw = argv[argc - 1];
  NodeKind kk = nt_kind(c->nt, kw);
  if (kk != NK_KeywordHashNode) return 0;
  int en = 0; const int *el = nt_arr(c->nt, kw, "elements", &en);
  for (int e = 0; e < en; e++) {
    int k = nt_ref(c->nt, el[e], "key"), v = nt_ref(c->nt, el[e], "value");
    const char *kn = (k >= 0 && nt_kind(c->nt, k) == NK_SymbolNode)
                     ? nt_str(c->nt, k, "value") : NULL;
    NodeKind vk = nt_kind(c->nt, v);
    if (kn && sp_streq(kn, "exception") && vk == NK_FalseNode) return 1;
  }
  return 0;
}
/* Kernel#Integer's static kind. Integer, unless the argument is a user
   object whose #to_int or #to_i is typed as answering a Bignum: then the
   answer is carried, not truncated, in a Bignum slot for the strict form
   (which never answers nil; a Bignum slot holds the small values too) and
   in a boxed slot for the `exception: false` form, whose nil a Bignum slot
   cannot hold. A method whose answer the analysis cannot pin keeps the
   Integer slot in the strict form, where a Bignum answer is a loud
   RangeError at run time: typing it as a Bignum would refuse to build every
   site that needs an Integer, a Range bound for one. The `exception: false`
   form of such a call is boxed already, so it carries the answer. The plan
   answers the conversions at the Integer call id. */
static TyKind kconv_integer_kind(Compiler *c, int id, int arg, int has_base, int noraise) {
  static const char *const names[] = { "to_int", "to_i" };
  TyKind at = infer_type(c, arg);
  if (at == TY_BIGINT && !has_base) return noraise ? TY_POLY : TY_BIGINT;
  /* promote mode reads a String too wide for sp_int as a Bignum
     (sp_str_to_i_promote), a String a box holds too */
  if (g_promote_mode && (at == TY_STRING || at == TY_POLY)) return TY_POLY;
  if (!ty_is_object(at)) return TY_INT;
  for (int k = 0; k < 2; k++) {
    int mi = cplan_implied_target(c, id, arg, ty_object_class(at), names[k], 0, NULL);
    /* the same admission as cplan_conv_bridge_hook's (conv_takes_no_args): a method that needs an argument
       or one that yields has no bridge row, so it must not type the slot */
    if (mi < 0 || !conv_takes_no_args(c, mi) || c->scopes[mi].yields) continue;
    if (c->scopes[mi].ret == TY_BIGINT) return noraise ? TY_POLY : TY_BIGINT;
    if (c->scopes[mi].ret == TY_POLY && noraise) return TY_POLY;
    /* a to_int that answers an Integer is the answer: CRuby asks to_i only
       when to_int answers something else (rb_convert_to_integer). Under
       --int-overflow=promote an Integer answer is typed boxed, and the box
       may hold a Bignum, so the call's answer stays boxed. */
    if (c->scopes[mi].ret == TY_INT) {
      /* ...unless to_int raises or answers nil, which a typed Integer does
         not rule out: CRuby then asks to_i, so a to_i that may answer a
         Bignum makes the answer boxed, which holds either */
      int ti = k == 0 ? cplan_implied_target(c, id, arg, ty_object_class(at), "to_i", 0, NULL) : -1;
      if (ti >= 0 && conv_takes_no_args(c, ti) && !c->scopes[ti].yields &&
          (c->scopes[ti].ret == TY_BIGINT || c->scopes[ti].ret == TY_POLY)) return TY_POLY;
      break;
    }
    if (g_promote_mode && c->scopes[mi].ret == TY_POLY) return TY_POLY;
  }
  return TY_INT;
}

/* What Kernel#Hash answers for the argument `arg`, called bare or on a
   receiver that takes it as Kernel's; its #to_hash is the plan's answer at
   the call id. */
static TyKind kconv_hash_kind(Compiler *c, int id, int arg) {
  TyKind at = infer_type(c, arg);
  if (ty_is_hash(at)) return at;                 /* Hash(hash) -> the hash */
  /* a Hash subclass instance is a Hash already: CRuby answers it as it is
     and never calls its own #to_hash. A nil there answers {}, so the value
     is boxed (the nil fact is not known yet). */
  if (ty_is_object(at) && comp_ary_is_hash(c, ty_object_class(at))) return TY_POLY;
  /* an object answers through its own #to_hash (#3721) */
  if (ty_is_object(at)) {
    int hci2 = ty_object_class(at), hmi = cplan_implied_target(c, id, arg, hci2, "to_hash", 0, NULL);
    if (hmi >= 0) return (TyKind)c->scopes[hmi].ret;
  }
  if (at == TY_POLY) return TY_POLY;             /* nil-or-hash decided at runtime */
  return TY_POLY_POLY_HASH;                      /* Hash(nil) / Hash([]) -> {} */
}


/* The type of call id where the plan answers the slot of ci's `class <<
   self` accessor (cplan_sg_accessor); 0 for a call that runs a method. An
   accessor backed by the class-level ivar reads that slot's type; the
   alias table maps a renamed accessor onto it (#3776) */
static int sg_accessor_type(Compiler *c, int id, int ci, const char *name, TyKind *out) {
  ClassInfo *cls = &c->classes[ci];
  const char *rn = NULL;
  if (cplan_sg_accessor(c, id, ci, name, &rn) != CP_SG_SLOT) return 0;
  *out = TY_POLY;
  if (comp_is_sg_civ(cls, rn)) {
    const char *ivn = ivar_name_of(rn);
    int ivi = comp_ivar_index(cls, ivn);
    if (ivi >= 0 && cls->ivar_types[ivi] != TY_UNKNOWN) *out = ivar_value_ty(cls, ivi);
  }
  return 1;
}

/* A program's own Object method on a builtin receiver whose class has no
   method of that name: CRuby's lookup reaches Object after the class itself,
   and the emitter's reopened-Object fallback calls it on the boxed receiver.
   The Time, File and Float-range arms end in a catch-all (Integer, poly,
   unknown) that answered first, so `(Time.at(100) - 100).me` with
   `class Object; def me = self; end` was an int slot around a call answering
   a boxed value: invalid C, or `==` refused. A name the builtin class or
   Object's own surface has stays theirs, as the emitter keeps it. Returns 1
   with the type through `out`. */
/* `k.singleton_class` on a class value k: the class's singleton class, a
   class value of its own (sp_sclass_id); an object's is not modeled, and a
   class method of the name the class answers (`def self.singleton_class`)
   is the call's */
int sclass_value_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_SINGLETON_CLASS) || nt_ref(nt, id, "arguments") >= 0 ||
      nt_ref(nt, id, "block") >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  return recv >= 0 && infer_type(c, recv) == TY_CLASS && class_recv_user_cmethod(c, id, recv, "singleton_class") < 0;
}

/* The type of call `id` bound to the program's method mi of the root class
   (Object, Numeric, NilClass) that the plan found for it. A yielding Object
   method given a block answers what its proc form does, a boxed value
   (#5779). A block that breaks makes the call answer the union of the
   method's result and the break value, poly, as the break check types any
   call (the wrapper asks for the method's own type under c->an.infer_ignore_brk). */
static TyKind an_root_reopen_call(Compiler *c, int id, const CallPlan *p) {
  an_user_call_record(c, id, p->mi, UC_REOPEN, p->owner_ci);
  if (!c->an.infer_ignore_brk && call_breaks(c, id)) return TY_POLY;
  return (c->scopes[p->mi].class_id < 0 || p->owner_ci == comp_core_class(c, CORE_OBJECT)) && c->scopes[p->mi].yields && nt_ref(c->nt, id, "block") >= 0
         ? TY_POLY : an_user_call(c, id, p->mi, UC_REOPEN, p->owner_ci);
}

/* The type of call id, on a typed receiver recv, where a method of the
   program's the plan binds answers it ahead of the builtin rules: one on
   Enumerator, or on a root class (an_root_reopen_call). 0 for any other. */
/* (every plan an_reopen_head_call answers binds a method of a root class, of
   Enumerator or a top-level def: a name none of them answers asks no plan) */
static int reopen_head_name_answered(Compiler *c, const char *name, TyKind hrt) {
  static const int slots[] = { CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, CORE_NILCLASS, CORE_NUMERIC, CORE_ENUMERATOR, CORE_MATCHDATA };
  if (!name) return 1;
  for (size_t i = 0; i < sizeof slots / sizeof slots[0]; i++) {
    if (slots[i] == CORE_ENUMERATOR && hrt != TY_ENUMERATOR) continue;
    if (slots[i] == CORE_MATCHDATA && hrt != TY_MATCHDATA) continue;
    int ci = comp_core_class(c, slots[i]);
    if (ci >= 0 && (call_target(c, -1, ci, name, 0, NULL) >= 0 || call_target(c, -1, ci, "method_missing", 0, NULL) >= 0 ||
                    (slots[i] == CORE_MATCHDATA && (sp_streq(name, "!=") || sp_streq(name, "===")) &&
                     call_target(c, -1, ci, "==", 0, NULL) >= 0))) return 1;
  }
  if (an_scopes_named_top_def(c, name) >= 0) return 1;
  int tm = call_target(c, -1, -1, name, CT_TOP, NULL);
  return tm >= 0 && c->scopes[tm].class_id < 0;
}
static int an_reopen_head_call(Compiler *c, int id, int recv, TyKind *out) {
  TyKind hrt = infer_type(c, recv);
  if (an_builtin_only || ty_is_untyped(hrt) || cplan_builtin_call(c, id)) return 0;
  const char *name = nt_str(c->nt, id, "name");
  if (!reopen_head_name_answered(c, name, hrt)) return 0;
  if (cplan_matchdata_reopen_boxed_rt(c, id, name, recv, hrt)) {
    *out = TY_POLY;
    return 1;
  }
  const CallPlan p = cplan_user_fresh(c, id);
  /* (every answer below is a method the plan binds: with none, the closed
     ask is not made, the walk of the receiver's roots it takes for each
     typed call) */
  if (p.mi < 0) return 0;
  /* (a method closed to the call binds none: the call raises) */
  if (cplan_root_closed(c, id, NULL) >= 0) return 0;
  if (p.mi >= 0 && p.via == UC_REOPEN && (hrt == TY_ENUMERATOR || hrt == TY_MATCHDATA)) {
    *out = an_user_call(c, id, p.mi, p.via, p.owner_ci);
    if (!c->an.infer_ignore_brk && call_breaks(c, id)) *out = TY_POLY;
  }
  else if (p.mi >= 0 && p.owner_ci == comp_core_class(c, CORE_OBJECT) && cplan_nil_scalar_boxed(c, id, nt_str(c->nt, id, "name"), recv, hrt)) {
    an_user_call_record(c, id, p.mi, UC_REOPEN, p.owner_ci);   /* (typed boxed below, but bound) */
    return 0;
  }
  else if (cplan_root_reopen_call(c, id, &p)) *out = an_root_reopen_call(c, id, &p);
  else return 0;
  return 1;
}

/* A boxed receiver's call of a name no builtin class owns that the program
   defines on Object: the poly dispatch's default arm (the plan keeps the
   builtin's names there, so does this reader). */
static int object_reopen_answers(Compiler *c, int call_id, TyKind *out) {
  const char *name = nt_str(c->nt, call_id, "name");
  if (!name || builtin_object_method_known(name)) return 0;
  /* a name a builtin class answers too (Random#rand, Hash#store): the
     receiver may be one, whose method answers its own kind, so the call
     answers boxed; the dispatch still reaches Object's for the rest */
  int shared = builtin_instance_name_known(name);
  int oci = comp_core_class(c, CORE_OBJECT);
  int omi = oci >= 0 ? call_target(c, call_id, oci, name, 0, NULL) : -1;
  if (omi < 0) {
    /* (no method of Object's table: the top level's def the plan binds, which every value answers) */
    CallPlan tp = cplan_user_fresh(c, call_id);
    if (tp.mi < 0 || !cplan_root_reopen_call(c, call_id, &tp) || c->scopes[tp.mi].class_id >= 0) {
      int tmi = cplan_root_top_default(c, call_id, name);
      if (tmi < 0) return 0;
      tp = (CallPlan){ .mi = tmi, .owner_ci = -1, .via = UC_REOPEN, .dispatch = CP_DIRECT };
    }
    *out = shared ? TY_POLY : an_root_reopen_call(c, call_id, &tp);
    return 1;
  }
  const CallPlan p = { .mi = omi, .owner_ci = (short)oci, .via = UC_REOPEN };
  *out = shared ? TY_POLY : an_root_reopen_call(c, call_id, &p);
  return 1;
}

/* A boxed receiver's call of a name a builtin class below Object answers
   too, where the program's root method answers the other values: the poly
   dispatch's default arm (cplan_root_default). The call answers the
   method's answer, joined with the builtin's where a builtin class answers
   ahead. */
static int an_root_default_answers(Compiler *c, int call_id, TyKind *out) {
  const char *ahead[CPLAN_ROOT_AHEAD];
  int nahead = 0, mi = an_builtin_only ? -1 : cplan_root_default(c, call_id, ahead, NULL, CPLAN_ROOT_AHEAD, &nahead);
  if (mi < 0) return 0;
  const CallPlan p = { .mi = mi, .owner_ci = (short)comp_core_class(c, CORE_OBJECT), .via = UC_REOPEN };
  TyKind t = an_root_reopen_call(c, call_id, &p);
  *out = nahead && t != an_builtin_answer(c, call_id) ? TY_POLY : t;
  return 1;
}

/* The row of kind k a boxed value of that kind answers the call from (poly_kind_row_call): an Integer's, a
   Float's, or a Dir handle's where the program makes one, at a count CRuby takes */
const BuiltinOp *poly_kind_row(Compiler *c, TyKind k, const char *name, int argc, int has_block) {
  int mn, mx;
  const char *lo, *hi;
  const char *cls = k == TY_INT ? "Integer" : k == TY_FLOAT ? "Float" : k == TY_DIR && an_program_makes_dir(c) ? "Dir" : NULL;
  if (!cls || !builtin_class_arity_spec(cls, name, &mn, &mx, &lo, &hi) || argc < mn || argc > mx) return NULL;
  const BuiltinOp *op = bop_find(k, name, argc, has_block);
  return op && !ty_is_unknown_or_void(op->result) ? op : NULL;
}

/* A boxed Integer, Float or Dir answers a name its kind's row states, when no rule
   typed the call and no class of the program answers it: the value is
   whichever kind the box holds, so the call is boxed (codegen's tag-guarded
   arms through the rows, poly_kind_arms_open). Typed here, so the
   consumers of the call take a boxed value instead of the raise token an
   untyped call leaves. */
static int poly_kind_row_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *name = nt_str(nt, id, "name");
  if (recv < 0 || !name || an_builtin_only || nt_call_has_block_arg(nt, id) || comp_ntype(c, recv) != TY_POLY) return 0;
  int argc; const int *argv = call_args(nt, id, &argc);
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  int blk = nt_ref(nt, id, "block") >= 0;
  return !an_user_defines_or_reads(c, name) && !cplan_boxed_own_arm(c, name, argc) &&
         (poly_kind_row(c, TY_INT, name, argc, blk) || poly_kind_row(c, TY_FLOAT, name, argc, blk) ||
          poly_kind_row(c, TY_DIR, name, argc, blk));
}

void an_user_call_record(Compiler *c, int id, int mi, int via, int owner_ci) {
  if (!g_plan_check || an_builtin_only || an_pure_reads || id == an_pinned_node ||
      id < 0 || id >= c->node_cap) return;
  /* (a call on an object whose class's descendants give the name other
     visibilities is dispatched boxed, by the object's class: its record is
     the union of their methods, as a boxed receiver's is) */
  if (via == UC_INST && cplan_subclass_vis_differs(c, id)) via = UC_POLY;
  c->ucall_inf[id].mi = mi;
  c->ucall_inf[id].owner_ci = (short)owner_ci;
  c->ucall_inf[id].via = (unsigned char)via;
}

/* `Klass.x = v` through the class's writer is an assignment: its value
   is v as written, whatever the body returns (emit_cmethod_setter_assign),
   as an instance writer's is. TY_UNKNOWN for any other call, and for an
   argument not yet typed, which leaves the call to the method's return
   until the next round revisits it. */
static TyKind cmethod_setter_assign_ty(Compiler *c, int id, int mi) {
  if (!c->scopes[mi].is_cmethod || nt_ref(c->nt, id, "block") >= 0 ||
      !call_is_setter_assign(c->nt, id)) return TY_UNKNOWN;
  int ac; const int *av = nt_call_args(c->nt, id, &ac);
  if (ac != 1 || nt_kind(c->nt, av[0]) == NK_SplatNode) return TY_UNKNOWN;
  TyKind rk = infer_type(c, av[0]);
  return rk;
}

/* Class method mi called on class ci, when it answers ci's instance
   (cmethod_receiver_class): an instance of ci. TY_UNKNOWN otherwise, the
   method's return standing. */
static TyKind cmethod_receiver_ret(Compiler *c, int mi, int ci) {
  int k = cmethod_receiver_class(c, mi, ci);
  return k >= 0 ? ty_object(k) : TY_UNKNOWN;
}

TyKind an_user_call(Compiler *c, int id, int mi, int via, int owner_ci) {
  an_user_call_record(c, id, mi, via, owner_ci);
  if (via == UC_CMETH) {
    TyKind rk = cmethod_setter_assign_ty(c, id, mi);
    if (rk == TY_UNKNOWN) rk = cmethod_receiver_ret(c, mi, owner_ci);
    if (rk != TY_UNKNOWN) return rk;
  }
  /* A yielding reopening is called through its proc form. Its return
     includes the block's boxed answer, also through rescue or ensure. */
  /* (so is a method whose `&b` a block of its body reads, which no call
     splices: the clone takes its parameters boxed, and answers what they
     make, `table.keys` of a boxed Hash a general Array) */
  int pf = (via == UC_REOPEN || c->scopes[mi].blk_captured) && c->scopes[mi].yields ? scope_proc_form_of(c, mi) : -1;
  return method_call_ret(c, pf >= 0 ? pf : mi, id);
}

/* A concrete truth operator keeps its declared return (which may be
   non-Boolean), and records the method that supplied it. */
static TyKind an_user_operator_ret(Compiler *c, int id, int mi, int ci) {
  an_user_call_record(c, id, mi, UC_INST, ci);
  return (TyKind)c->scopes[mi].ret;
}

/* A block's break widens the answer without changing the call's target.
   Other fixed-result shortcuts retain their planned targets the same way,
   including a builtin String-handle row emitted directly ahead of the
   break wrapper. */
static TyKind an_planned_call_ret(Compiler *c, int id, TyKind ret) {
  if (g_plan_check && !an_builtin_only && !an_pure_reads && id != an_pinned_node) {
    const CallPlan p = cplan_user_fresh(c, id);
    if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
    if (an_bop_records(c, id) && !c->bop_inf[id]) {
      const BuiltinOp *op = cplan_builtin_handle_row_fresh(c, id);
      if (op && op->result != TY_UNKNOWN) c->bop_inf[id] = op;
    }
  }
  return ret;
}

static void an_user_union_record(Compiler *c, int id, int recv, TyKind rt) {
  /* --plan-check: a boxed receiver's call is dispatched over every user
     class's method of the name; the first candidate stands for that union
     (an arm below that binds one method records it instead).
     The call plan also includes class methods, on boxed or Class values.
     Constants bind in their own rules below; only a Class value needs
     this union record. */
  /* Concrete protocols likewise keep the target behind their Boolean answer. */
  if (!an_builtin_only && !an_pure_reads && id != an_pinned_node && recv >= 0 &&
      (rt == TY_POLY || (ty_is_object(rt) &&
       builtin_operator_delegate(nt_str(c->nt, id, "name"))) || (rt == TY_CLASS &&
       !nt_is_const_ref_kind(nt_kind(c->nt, recv))))) {
    const CallPlan p = cplan_user_fresh(c, id);
    if (p.mi >= 0) an_user_call_record(c, id, p.mi, rt == TY_CLASS ? UC_POLY : p.via, p.owner_ci);
  }
}

/* Does the row this pass finds for call `id` count as the call's own? Not
   under the builtin-only re-derivation, whose answer is not the call's (a
   user method owns the name there). Except for the call that re-derivation
   was asked about when a desugar built it (infer_call): the builtin answer
   is the answer it has, as it is emitted. */
static int an_bop_records(Compiler *c, int id) {
  if (!g_plan_check || an_pure_reads || id < 0 || id >= c->node_cap) return 0;
  if (!an_builtin_only) return 1;
  int recv = nt_ref(c->nt, id, "receiver");
  return an_builtin_reading(recv) && nt_pass_flag(c->nt, id, NT_PF_DESUGAR_BUILTIN);
}

const BuiltinOp *an_bop_find(Compiler *c, int id, TyKind rt, const char *name,
                             int argc, int has_block) {
  const BuiltinOp *op = bop_find(rt, name, argc, has_block);
  if (op && op->result != TY_UNKNOWN && an_bop_records(c, id))
    c->bop_inf[id] = op;
  return op;
}

const BuiltinOp *an_bop_find_boxed(Compiler *c, int id, TyKind rt, const char *name,
                                   int argc, int has_block) {
  const BuiltinOp *op = bop_find_boxed(rt, name, argc, has_block);
  if (op && op->result != TY_UNKNOWN && an_bop_records(c, id))
    c->bop_inf[id] = op;
  return op;
}

/* an argument's kind for a row's argument guard: what inference makes of it,
   as the arm reading the row would ask */
typedef struct { Compiler *c; const int *argv; } AnBopArgs;
static TyKind an_bop_arg_type(const void *ud, int i) {
  const AnBopArgs *a = ud;
  return infer_type(a->c, a->argv[i]);
}

/* An empty literal seed still carries its container kind. */
static TyKind an_bop_seed_type(const void *ud, int i) {
  const AnBopArgs *a = ud;
  return fold_seed_kind(an_bop_arg_type(ud, i), nt_type(a->c->nt, a->argv[i]));
}

/* an_bop_find over the call's arguments (argv, argc of them): the rows that
   guard an argument's kind are read too, as codegen reads them. An argument
   no guard holds (a user object, a Bignum) finds the unguarded row of its
   arity, or none, and the rules after the lookup answer. */
const BuiltinOp *an_bop_find_arg(Compiler *c, int id, TyKind rt, const char *name,
                                 int argc, const int *argv, int has_block) {
  AnBopArgs a = { c, argv };
  const BuiltinOp *op = bop_find_stage(rt, name, argc, has_block, nt_argv_has_splat(c->nt, argv, argc),
                                       an_bop_arg_type, &a, -1);
  if (op && op->result != TY_UNKNOWN && an_bop_records(c, id))
    c->bop_inf[id] = op;
  return op;
}

/* The row inference finds for call `id` on a receiver of kind `rt`, whatever
   the call's own receiver was typed: the lookup an_bop_find_arg makes, with
   the arguments read as inference reads them, and recording nothing.
   --plan-check asks it for a call emitted once per site of a yield (the
   receiver typed per site), whose recorded row is the last site's. */
const BuiltinOp *an_bop_row_for_kind(Compiler *c, int id, TyKind rt) {
  int argc; const int *argv = nt_call_args(c->nt, id, &argc);
  AnBopArgs a = { c, argv };
  const BuiltinOp *op = bop_find_stage(bop_family_of(rt), nt_str(c->nt, id, "name"), argc,
                                       nt_ref(c->nt, id, "block") >= 0, nt_argv_has_splat(c->nt, argv, argc),
                                       an_bop_arg_type, &a, -1);
  return op && op->result != TY_UNKNOWN ? op : NULL;  /* as an_bop_find records */
}

/* bop_result_args with the call's arguments' kinds from infer_type, for the
   rows whose result turns on them (BOPR_ARRAY_PLUS, BOPR_ARRAY_SETOP,
   BOPR_ARG0, BOPR_ARG1, BOPR_ARG_LAST, BOPR_HASH_REPLACE, BOPR_HASH_STORE); any other row
   answers as bop_result does. Seeded sums also read the seed's literal kind
   and the integer overflow mode. */
TyKind an_bop_result(Compiler *c, const BuiltinOp *op, TyKind rt, int id, int argc, const int *argv) {
  AnBopArgs a = { c, argv };
  BopArgKind arg_of = op->result == BOPR_ARRAY_SUM_SEED ? an_bop_seed_type : an_bop_arg_type;
  return bop_result_args(op, rt, argc, arg_of, &a, an_bop_facts(c, op, id));
}

/* The facts bop_result_args reads beside the operands' kinds: the build
   mode, and for a blockless combination & co. whether its position keeps
   the tuples. Inference and --plan-check ask the same. */
/* Does the program read an Integer with a call nil answers otherwise than
   an Integer does -- `x & y`, `|`, `^` and their op-assigns (false / true
   for nil), `x.method(:m)` (nil's Method), `x.clone(freeze: ...)`, a typed
   Array's `sum(seed) { }` -- by the types inference has so far? Then a typed
   Array's index query answers boxed (BOPX_BOXED_USE), as it did before it
   answered an Integer that may be nil: a nil answer can reach such a call
   through any parameter, ivar, local or element, and the box dispatches it
   as nil, where an Integer result had no room for nil's false or true.
   Boxing those calls wherever an Integer only may be nil instead would box
   the bit operations of hot paths. Once seen it holds for the rest of the
   analysis (a latch): the boxed answers it makes may retype the very
   receiver that showed it, and the fixpoint must not swing back. A
   `method` call latches by its name alone (any receiver), as its helpers
   are laid out before the latch could flip on a type. */
static const NodeTable *g_ibx_nt;
static int g_ibx_latched;
/* (the flip retypes index queries whose kept answers did not read what
   flipped it, so every kept answer goes) */
static int ibx_latch(void) { comp_touch_global(); return g_ibx_latched = 1; }
static int is_bit_op_name(const char *n) { return n && (sp_streq(n, "&") || sp_streq(n, "|") || sp_streq(n, "^")); }
/* An Integer operator whose answer is never nil (one nil's receiver would
   raise on, or a bit operation, whose nil answer is false or true) */
static int ibx_int_op_name(const char *n) {
  static const char *const ops[] = { "+", "-", "*", "/", "%", "**", "&", "|", "^", "<<", ">>", "-@", "~", NULL };
  for (int k = 0; n && ops[k]; k++) if (sp_streq(n, ops[k])) return 1;
  return 0;
}
/* ...and not one the program defines in Integer's chain, which may answer
   anything (`class Integer; def +(o) = nil`) */
static int ibx_int_op(Compiler *c, const char *n) {
  if (!ibx_int_op_name(n)) return 0;
  int ic = comp_core_class(c, CORE_INTEGER);
  return ic < 0 || comp_name_responder(c, ic, n, 0) < 0;
}
/* The LocalVar a write of local `name` at node w assigns: its scope's (a
   block's write of it is its scope's too), or the def's a define_method
   block closes over (Scope.env_host: scope_local answers the host's) */
static LocalVar *ibx_write_local(Compiler *c, int w, const char *name) {
  Scope *ws = comp_scope_of(c, w);
  return ws ? scope_local(ws, name) : NULL;
}
/* Does local `name`, read at node `at`, only ever hold values that are
   never nil? Every write of it that may be this one (its own scope's, any a
   block writes through, or a define_method block's that closes over it)
   gives such a value; a parameter, a block's parameter or a multiple
   assignment's target may hold anything. */
static int ibx_local_never_nil(VoWalk *w, Compiler *c, int at, const char *name, int depth) {
  const NodeTable *nt = c->nt;
  Scope *sc = comp_scope_of(c, at);
  if (!sc || !name) return 0;
  LocalVar *lv = scope_local(sc, name);
  if (!lv || lv->is_block_param) return 0;
  /* a parameter an RBS signature declares Integer, which holds as the word
     (no box reached it, and the slot has no nil): what it is handed is an
     Integer, as declared */
  int int_param = lv->is_param && lv->rbs_seeded && lv->rbs_type == TY_INT && !lv->nullable_int;
  if (lv->is_param && !int_param) return 0;
  int si = (lv->owner >= 0 && lv->owner < c->nscopes) ? lv->owner : (int)(sc - c->scopes);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(si, name), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  int seen = int_param, ok = 1;
  int by_name = lv->is_cell || sc->env_host > 0 || c->scopes[si].has_env_child;
  for (int wi = by_name ? comp_lvw_first(c, name) : comp_lvw_first_sc(c, si, name);
       wi >= 0 && ok;
       wi = by_name ? comp_lvw_next(c, wi) : comp_lvw_next_sc(c, wi)) {
    const char *wn = nt_str(nt, wi, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    if (ibx_write_local(c, wi, name) != lv) continue;
    NodeKind wk = nt_kind(nt, wi);
    if (wk == NK_LocalVariableWriteNode) {
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) ok = 0;
      else seen = 1;
    } else if (wk == NK_LocalVariableOperatorWriteNode) {
      /* (`x op= y` on a local that holds no nil answers an Integer's op, or raises) */
      if (!ibx_int_op(c, nt_str(nt, wi, "binary_operator"))) ok = 0;
    } else if (wk == NK_LocalVariableOrWriteNode) {
      /* (`x ||= y` keeps x or takes y) */
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) ok = 0;
    } else {
      ok = 0;
    }
  }
  return vo_pred_leave(vo_walk_memo(w), &fr, ok && seen);
}
/* Are classes a and b apart -- both classes (no module, which any class
   may take in), neither an ancestor of the other -- so an instance of one
   is never one of the other and their ivars of a name are two? */
static int ibx_classes_apart(Compiler *c, int a, int b) {
  if (a < 0 || b < 0 || a == b || a >= c->nclasses || b >= c->nclasses) return 0;
  if (comp_class_is_module(c, &c->classes[a]) || comp_class_is_module(c, &c->classes[b])) return 0;
  for (int k = c->classes[a].parent, n = 0; k >= 0 && n < c->nclasses; k = c->classes[k].parent, n++) if (k == b) return 0;
  for (int k = c->classes[b].parent, n = 0; k >= 0 && n < c->nclasses; k = c->classes[k].parent, n++) if (k == a) return 0;
  return 1;
}
static int ibx_class_of(Compiler *c, int node) {
  Scope *s = comp_scope_of(c, node);
  return s ? s->class_id : -1;
}
/* The calls that run a block with a self of their own, which may be an
   object of any class (`a.instance_eval { @f = x }` in a class apart from
   a's writes a's @f) */
static const char *const ibx_rebinders[] = { "instance_eval", "instance_exec", "class_eval", "class_exec",
  "module_eval", "module_exec", "define_method", "define_singleton_method", NULL };
/* Is node w inside a block one of them is handed (through any def there:
   `A.class_eval { def m = (@f = x) }`)? */
static int ibx_in_rebound_block(Compiler *c, int w) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int n = w, d = 0; n >= 0 && d < nt->count; n = par[n], d++) {
    int p = par[n];
    if (nt_kind(nt, n) != NK_BlockNode || p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "block") != n) continue;
    const char *nm = nt_str(nt, p, "name");
    for (int k = 0; nm && ibx_rebinders[k]; k++) if (sp_streq(nm, ibx_rebinders[k])) return 1;
  }
  return 0;
}
/* Is one of them handed a block not written out at it (`a.instance_exec(&pr)`),
   or none, so a write anywhere may land in any object? */
static int ibx_rebinder_unseen(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int k = 0; ibx_rebinders[k]; k++)
    for (int cl = an_calls_named_first(c, ibx_rebinders[k]); cl >= 0; cl = an_calls_named_next(cl)) {
      int b = nt_ref(nt, cl, "block");
      if (b < 0 || nt_kind(nt, b) != NK_BlockNode) return 1;
    }
  return 0;
}
/* Is ivar write w one of a class apart from rc's (ibx_classes_apart), so
   it writes another ivar -- and not in a rebinding block, whose self may
   be one of rc's? */
static int ibx_ivar_write_apart(Compiler *c, int rc, int w) {
  return ibx_classes_apart(c, rc, ibx_class_of(c, w)) && !ibx_in_rebound_block(c, w);
}
/* Does ivar `name`, read at node `at`, only ever hold values that are
   never nil? Every write of that name in the reader's class, its ancestors
   and descendants, and any module, gives such a value, and nothing there
   writes it from outside: no attr_writer / attr_accessor of the name, and
   no instance_variable_set in the program. A class apart from the
   reader's (ibx_classes_apart) has an ivar of its own, save in a block
   that runs with a self of its own (ibx_in_rebound_block). */
static int ibx_ivar_never_nil(VoWalk *w, Compiler *c, int at, const char *name, int depth) {
  const NodeTable *nt = c->nt;
  if (!name || name[0] != '@' || name[1] == '@') return 0;
  if (an_calls_named_first(c, "instance_variable_set") >= 0 || ibx_rebinder_unseen(c)) return 0;
  int rc = ibx_class_of(c, at);
  if (rc < 0) return 0;
  VoFrame fr;
  VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_IVAR, rc, name), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  static const char *const writers[] = { "attr_writer", "attr_accessor", NULL };
  int ok = 1, seen = 0;
  for (int k = 0; writers[k] && ok; k++)
    for (int cl = an_calls_named_first(c, writers[k]); cl >= 0 && ok; cl = an_calls_named_next(cl)) {
      if (ibx_ivar_write_apart(c, rc, cl)) continue;
      int n = 0; const int *av = nt_call_args(nt, cl, &n);
      for (int j = 0; j < n; j++) {
        const char *v = nt_kind(nt, av[j]) == NK_SymbolNode ? nt_str(nt, av[j], "value") : NULL;
        if (!v || sp_streq(v, name + 1)) { ok = 0; break; }   /* (a name not written out may be this one) */
      }
    }
  if (ok) {
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, wi) {
      const char *wn = nt_str(nt, wi, "name");
      if (!wn || !sp_streq(wn, name) || ibx_ivar_write_apart(c, rc, wi)) continue;
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) { ok = 0; break; }
      seen = 1;
    }
  }
  if (ok) {
    static const NodeKind other[] = { NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableOrWriteNode,
                                      NK_InstanceVariableAndWriteNode, NK_InstanceVariableTargetNode };
    for (size_t q = 0; q < sizeof other / sizeof other[0] && ok; q++) NT_FOREACH_KIND(nt, other[q], wi) {
      const char *wn = nt_str(nt, wi, "name");
      if (!wn || !sp_streq(wn, name) || ibx_ivar_write_apart(c, rc, wi)) continue;
      if (other[q] == NK_InstanceVariableOperatorWriteNode && ibx_int_op(c, nt_str(nt, wi, "binary_operator"))) continue;
      if (other[q] == NK_InstanceVariableOrWriteNode) {
        int val = nt_ref(nt, wi, "value");
        if (val >= 0 && vo_walk_node(w, val, depth + 1)) continue;
      }
      ok = 0;
      break;
    }
  }
  return vo_pred_leave(vo_walk_memo(w), &fr, ok && seen);
}

static int ibx_return_never_nil(VoWalk *w, Compiler *c, int r, int depth);
static int ibx_vp_special(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  Compiler *c = ud;
  /* a `return` in value position (a method's last statement): what it returns */
  if (leaf->kind == VPK_JUMP && leaf->node >= 0 && nt_kind(c->nt, leaf->node) == NK_ReturnNode)
    return ibx_return_never_nil(w, c, leaf->node, depth);
  return 0; /* VPK_NIL (missing else / empty branch), another jump or VPK_GAVE_UP -> may be nil */
}

/* Does `return` node r answer a value never nil: one such argument, or
   several (an Array)? A bare `return` answers nil. */
static int ibx_return_never_nil(VoWalk *w, Compiler *c, int r, int depth) {
  int an = nt_ref(c->nt, r, "arguments"), n = 0;
  const int *av = an >= 0 ? nt_arr(c->nt, an, "arguments", &n) : NULL;
  if (n > 1) return 1;
  return n == 1 && av && nt_kind(c->nt, av[0]) != NK_SplatNode && vo_walk_node(w, av[0], depth + 1);
}
/* Is every value method mi answers never nil: each value position of its
   body (the left of an `&&` too, whose nil the `&&` answers) and of each
   `return` in it? Walked here rather than through method_value_leaves,
   which leaves an `&&`'s left operand out. */
static int ibx_method_never_nil(VoWalk *w, Compiler *c, int mi, int depth) {
  if (mi < 0 || mi >= c->nscopes) return 0;
  const Scope *m = &c->scopes[mi];
  if (m->body < 0) return 0;
  VoFrame fr;
  VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_method(mi), depth, &fr);
  if (pr != VOR_EXPLORE) return pr == VOR_TRUE;
  int ok = vo_walk_node(w, m->body, depth + 1);
  if (ok) {
    if (comp_scope_index_is_frozen()) {
      for (int r = comp_ret_first(c, mi); r >= 0 && ok; r = comp_ret_next(c, r))
        ok = ibx_return_never_nil(w, c, r, depth);
    } else {
      NT_FOREACH_KIND(c->nt, NK_ReturnNode, r) {
        if (!ok) break;
        if (comp_scope_of(c, r) == m) ok = ibx_return_never_nil(w, c, r, depth);
      }
    }
  }
  return vo_pred_leave(vo_walk_memo(w), &fr, ok);
}

/* Is expression e never nil: an Integer literal, an Integer operator's
   answer, a conditional or parentheses of such, a local that holds only
   such, a call of the program's methods every value of which is such
   (cplan_targets, ibx_method_never_nil), a builtin's Integer answer its row never makes nil and
   that is none of its arguments? Not an assignment call (it answers its
   value) nor a safe-navigation one. A bit operation on one cannot meet an
   index query's nil (an_int_nil_sensitive_use). Shallow on purpose: a
   value it cannot see is not. */
static VoAction ibx_never_nil_node(VoWalk *w, int e, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, e)) {
  case NK_IntegerNode:
    return VO_STOP_1;
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_BeginNode: case NK_RescueModifierNode: case NK_AndNode: case NK_OrNode:
    return VO_CONT;
  case NK_CallNode: {
    int r = nt_ref(nt, e, "receiver");
    /* an ffi_func of an integer return (`Native.width`): the C int it answers */
    if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode) {
      const char *mn = nt_str(nt, r, "name"), *fn = nt_str(nt, e, "name");
      for (int k = 0; mn && fn && k < c->n_ffi_funcs; k++) {
        const FfiFunc *f = &c->ffi_funcs[k];
        if (f->mod && f->name && f->ret && sp_streq(f->mod, mn) && sp_streq(f->name, fn))
          return (sp_streq(f->ret, "int") || sp_streq(f->ret, "long") || sp_streq(f->ret, "size_t"))
                   ? VO_STOP_1 : VO_STOP_0;
      }
    }
    /* (a safe-navigation call answers nil for a nil receiver, `n&.+(1)`;
       an assignment call answers its value, not what the setter returns,
       `(c[0] = a.index(v)) | 1`) */
    if (nt_safe_nav(nt, e) || nt_attr_write(nt, e)) return VO_STOP_0;
    /* (a receiver not typed yet that is itself never nil, `Mod::FLAG | x`,
       answers an Integer's op as well) */
    if (r >= 0 && ibx_int_op(c, nt_str(nt, e, "name")) &&
        (comp_ntype(c, r) == TY_INT || vo_walk_node(w, r, depth + 1)))
      return VO_STOP_1;
    /* methods of the program's, every value each answers such (a call it
       cannot see is not) */
    int tg[CPT_MAX];
    int ntg = cplan_targets(c, e, tg, CPT_MAX);
    if (ntg > 0) {
      for (int t = 0; t < ntg; t++)
        if (!ibx_method_never_nil(w, c, tg[t], depth)) return VO_STOP_0;
      return VO_STOP_1;
    }
    /* a builtin's Integer answer its row never makes nil and that is none
       of the values it was handed (`ARGV.length`; not `h.store(k, v)`) */
    if (ntg == 0 && r >= 0 && comp_ntype(c, e) == TY_INT) {
      TyKind rt = comp_ntype(c, r);
      int argc; const int *av = nt_call_args(nt, e, &argc);
      AnBopArgs a = { c, av };
      if (rt != TY_POLY && rt != TY_UNKNOWN && rt != TY_NIL &&
          bop_share(bop_family_of(rt), nt_str(nt, e, "name")) == BSH_PURE &&
          bop_nil_kind(rt, nt_str(nt, e, "name"), argc, nt_ref(nt, e, "block") >= 0, an_bop_arg_type, &a) == BOPN_NONE)
        return VO_STOP_1;
    }
    return VO_STOP_0;
  }
  case NK_ReturnNode:
    return ibx_return_never_nil(w, c, e, depth) ? VO_STOP_1 : VO_STOP_0;
  case NK_LocalVariableReadNode:
    return ibx_local_never_nil(w, c, e, nt_str(nt, e, "name"), depth) ? VO_STOP_1 : VO_STOP_0;
  case NK_InstanceVariableReadNode:
    return ibx_ivar_never_nil(w, c, e, nt_str(nt, e, "name"), depth) ? VO_STOP_1 : VO_STOP_0;
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    /* every constant of the name, in any namespace (shape alone), is set
       to such a value (`Mod::X` by its last name too) */
    const char *cn = nt_str(nt, e, "name");
    if (!cn || an_calls_named_first(c, "const_set") >= 0) return VO_STOP_0;   /* (`Mod.const_set(:X, v)`) */
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_slot(VOK_CONST, 0, cn), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int seen = 0, ok = 1;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, wi) {
      const char *wn = nt_str(nt, wi, "name");
      if (!wn || !sp_streq(wn, cn)) continue;
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) { ok = 0; break; }
      seen = 1;
    }
    if (ok) {
      NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, wi) {
        int tg = nt_ref(nt, wi, "target");
        const char *wn = tg >= 0 ? nt_str(nt, tg, "name") : NULL;
        if (!wn || sp_streq(wn, cn)) { ok = 0; break; }
      }
    }
    if (ok) {
      static const NodeKind cother[] = { NK_ConstantOperatorWriteNode, NK_ConstantOrWriteNode,
                                         NK_ConstantAndWriteNode, NK_ConstantTargetNode };
      for (size_t q = 0; q < sizeof cother / sizeof cother[0] && ok; q++) NT_FOREACH_KIND(nt, cother[q], wi) {
        const char *wn = nt_str(nt, wi, "name");
        if (!wn || sp_streq(wn, cn)) { ok = 0; break; }
      }
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, ok && seen) ? VO_STOP_1 : VO_STOP_0;
  }
  default:
    return VO_STOP_0;
  }
}

static int ibx_never_nil(Compiler *c, int e) {
  if (e < 0 || e >= c->nt->count) return 0;
  if (nt_kind(c->nt, e) == NK_IntegerNode) return 1;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 8,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = ibx_never_nil_node,
    .on_vp_special = ibx_vp_special
  };
  return vo_walk_run(c, &cfg, e, c);
}

static VoAction ibx_opw_never_nil_node(VoWalk *w, int e, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  if (depth == 0) {
    NodeKind k = nt_kind(nt, e);
    if (k == NK_LocalVariableOperatorWriteNode)
      return ibx_local_never_nil(w, c, e, nt_str(nt, e, "name"), 0) ? VO_STOP_1 : VO_STOP_0;
    if (k == NK_InstanceVariableOperatorWriteNode)
      return ibx_ivar_never_nil(w, c, e, nt_str(nt, e, "name"), 0) ? VO_STOP_1 : VO_STOP_0;
  }
  return ibx_never_nil_node(w, e, depth, ud);
}

static int ibx_opw_never_nil(Compiler *c, int w) {
  if (w < 0 || w >= c->nt->count) return 0;
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 8,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = ibx_opw_never_nil_node,
    .on_vp_special = ibx_vp_special
  };
  return vo_walk_run(c, &cfg, w, c);
}
/* The part no type decides: a `method` call, a method of the program's in
   Integer's chain under a name nil answers, a Symbol naming `& | ^` -- the
   same for a table and its scopes (an_int_nil_sensitive_use) */
static int an_int_nil_sensitive_static(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const char *const by_name[] = { "method", "public_method", NULL };
  /* (`method` by its name alone, from the first round: the bound method's
     helpers are laid out from the receiver's type as it is first seen, and
     a receiver boxed later found none for its class) */
  for (int k = 0; by_name[k]; k++)
    for (int cl = an_calls_named_first(c, by_name[k]); cl >= 0; cl = an_calls_named_next(cl)) {
      int an = nt_ref(nt, cl, "arguments"), n = 0;
      if (an >= 0) nt_arr(nt, an, "arguments", &n);
      if (nt_ref(nt, cl, "receiver") >= 0 && n >= 1) return 1;
    }
  /* a method of the program's that an Integer finds in its chain (Integer's
     own, Numeric's, a module's it includes -- not Object's: a top-level def
     is Object's, and an Integer and nil both call that one) under a name nil
     answers too, a builtin's (`class Integer; def itself = 7`) or one of the
     program's in nil's chain (Object's, NilClass's, a module NilClass
     includes): a nil answer calls nil's own */
  { int ic = comp_core_class(c, CORE_INTEGER), nc = comp_core_class(c, CORE_NILCLASS),
        oc = comp_core_class(c, CORE_OBJECT);
    static const char *const nil_own[] = { "to_a", "to_h", "to_i", "to_f", "to_r", "to_c", "rationalize",
                                          "to_s", "inspect", "nil?", "=~", "!", NULL };
    for (int mi = 1; ic >= 0 && mi < c->nscopes; mi++) {
      const Scope *ms = &c->scopes[mi];
      if (ms->class_id < 0 || ms->is_cmethod || ms->def_node < 0 || !ms->name) continue;
      int imi = comp_name_responder(c, ic, ms->name, 0);
      if (imi < 0 || c->scopes[imi].class_id == oc) continue;
      int own = object_public_method_name(ms->name) || (nc >= 0 && comp_name_responder(c, nc, ms->name, 0) >= 0) ||
                (oc >= 0 && comp_name_responder(c, oc, ms->name, 0) >= 0);
      for (int q = 0; !own && nil_own[q]; q++) own = sp_streq(ms->name, nil_own[q]);
      if (own) return 1;
    } }
  /* `& | ^` named by a Symbol: a fold (`[x, 1].reduce(:&)`) or a block-pass (`&:|`) */
  { static const char *const folds[] = { "reduce", "inject", NULL };
    for (int k = 0; folds[k]; k++)
      for (int cl = an_calls_named_first(c, folds[k]); cl >= 0; cl = an_calls_named_next(cl)) {
        int n; const int *av = nt_call_args(nt, cl, &n);
        for (int j = 0; av && j < n; j++)
          if (nt_kind(nt, av[j]) == NK_SymbolNode && is_bit_op_name(nt_str(nt, av[j], "value"))) return 1;
      }
    NT_FOREACH_KIND(nt, NK_BlockArgumentNode, ba) {
      int e = nt_ref(nt, ba, "expression");
      if (e >= 0 && nt_kind(nt, e) == NK_SymbolNode && is_bit_op_name(nt_str(nt, e, "value"))) return 1;
    } }
  return 0;
}
/* Does the program read an Integer with a call nil answers otherwise than
   an Integer does -- `x & y`, `|`, `^` and their op-assigns (false / true
   for nil), `x.method(:m)` (nil's Method), `x.clone(freeze: ...)`, a typed
   Array's `sum(seed) { }`, a Symbol naming `& | ^`, a method of the
   program's on Integer under a name nil answers -- by the types inference
   has so far? (A bit operation whose receiver ibx_never_nil proves never
   nil does not count.) Then a typed Array's index query answers boxed
   (BOPX_BOXED_USE, save one whose nil an `||` replaces in
   a declared Integer return, an_index_nil_replaced), as it did before it answered an Integer that may be
   nil: a nil answer can reach such a call through any parameter, ivar,
   local or element, and the box dispatches it as nil, where an Integer
   result had no room for nil's false or true. Boxing those calls wherever
   an Integer only may be nil instead would box the bit operations of hot
   paths. Once seen it holds for the rest of the analysis (a latch): the
   boxed answers it makes may retype the very receiver that showed it, and
   the fixpoint must not swing back. Every index query asks it, so the
   part no type decides is kept per table and scope count, and the answer
   per type state (comp_ty_edits). */
static int an_int_nil_sensitive_use(Compiler *c) {
  const NodeTable *nt = c->nt;
  static unsigned st_edits; static int st_nscopes = -1, st_ans;
  static unsigned long dy_ty; static unsigned dy_edits; static int dy_valid;
  if (g_ibx_nt != nt) { g_ibx_nt = nt; g_ibx_latched = 0; st_nscopes = -1; dy_valid = 0; }
  if (g_ibx_latched) return 1;
  /* (not latched yet, the answer reads every scope's calls and types: an
     inferred type that asked it is kept only while nothing changes, as the
     latch may flip on a type any scope settles later) */
  imemo_dep_global();
  if (st_nscopes != c->nscopes || st_edits != nt->edits) {
    st_ans = an_int_nil_sensitive_static(c); st_nscopes = c->nscopes; st_edits = nt->edits; dy_valid = 0;
  }
  if (st_ans) return ibx_latch();
  if (dy_valid && dy_ty == comp_ty_edits && dy_edits == nt->edits) return 0;
  static const char *const names[] = { "&", "|", "^", "clone", "sum", NULL };
  for (int k = 0; names[k]; k++)
    for (int cl = an_calls_named_first(c, names[k]); cl >= 0; cl = an_calls_named_next(cl)) {
      int r = nt_ref(nt, cl, "receiver");
      if (r < 0) continue;
      int n; const int *av = nt_call_args(nt, cl, &n);
      int hit;
      /* (a receiver never nil by its form, `(f ? 1 : 0) | 2`, meets no nil answer) */
      if (k <= 2) hit = n == 1 && comp_ntype(c, r) == TY_INT && !ibx_never_nil(c, r);
      else if (k == 3) hit = n >= 1 && comp_ntype(c, r) == TY_INT;
      else hit = n == 1 && nt_ref(nt, cl, "block") >= 0 && av && comp_ntype(c, av[0]) == TY_INT &&
                 (comp_ntype(c, r) == TY_INT_ARRAY || comp_ntype(c, r) == TY_FLOAT_ARRAY);
      if (hit) return ibx_latch();
    }
  static const NodeKind opw[] = { NK_LocalVariableOperatorWriteNode, NK_InstanceVariableOperatorWriteNode,
                                  NK_ClassVariableOperatorWriteNode, NK_GlobalVariableOperatorWriteNode,
                                  NK_IndexOperatorWriteNode, NK_CallOperatorWriteNode, NK_ConstantOperatorWriteNode };
  for (size_t q = 0; q < sizeof opw / sizeof opw[0]; q++) NT_FOREACH_KIND(nt, opw[q], w) {
    if (is_bit_op_name(nt_str(nt, w, "binary_operator")) && comp_ntype(c, w) == TY_INT &&
        !((opw[q] == NK_LocalVariableOperatorWriteNode || opw[q] == NK_InstanceVariableOperatorWriteNode) &&
          ibx_opw_never_nil(c, w)))   /* (`m = 0; m |= X`, `@m = 0; @m |= X`) */
      return ibx_latch();
  }
  dy_ty = comp_ty_edits; dy_edits = nt->edits; dy_valid = 1;
  return 0;
}

/* Is node v the value of a method whose return --strict-rbs holds to a plain
   Integer (not `Integer?`, whose nil a caller may read): its body's value, or
   a `return`'s that leaves it? */
static int an_is_strict_int_return(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (!g_opt_strict_rbs) return 0;
  const Scope *m = comp_scope_of(c, v);
  if (!m || m->def_node < 0 || nt_kind(nt, m->def_node) != NK_DefNode ||
      m->ret_rbs_type != TY_INT || m->ret_rbs_type_nilable) return 0;
  VpUp up;
  VpUpKind k = vp_climb(nt, comp_parent_map(c), v, VPS_ALL | VP_FOLLOW_RETURN, &up);
  if (k == VPU_JUMP) return vp_jump_leaves(nt, nt_ref(nt, m->def_node, "body"), up.parent);
  return k == VPU_ENDED && vp_up_def(nt, &up) == m->def_node;
}
/* Is index query id the left of an `||` that gives an Integer literal for
   its nil, `a.index(v) || -1`, `a.index(v) || b.index(v) || 0`, as the value
   of a method --strict-rbs holds to Integer? Its answer needs no box
   (BOPX_BOXED_USE): the nil never leaves the `||`, and the method answers an
   Integer to every caller, so none takes the box from it. Anywhere else the
   box also types the slot the `||` lands in (a local, an ivar, an undeclared
   return), where a nil from another write is dispatched by it, `x = nil;
   x = a.index(v) || -1 if f; x | 1`; and without --strict-rbs a signature
   the body's box contradicts gives way to it. */
static int an_index_nil_replaced(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!g_opt_strict_rbs) return 0;
  const int *par = comp_parent_map(c);
  VpUp up;
  for (int n = id; vp_climb(nt, par, n, VPS_NONE, &up) == VPU_ENDED && nt_kind(nt, up.parent) == NK_OrNode; n = up.parent) {
    int d = -1;
    if (up.node == nt_ref(nt, up.parent, "left") &&
        vp_one(nt, nt_ref(nt, up.parent, "right"), VPS_NONE, &d) == VP1_NODE &&
        nt_kind(nt, d) == NK_IntegerNode && !nt_str(nt, d, "bigval"))
      return an_is_strict_int_return(c, up.parent);
  }
  return 0;
}

/* Is call id a Hash literal's replace(obj) whose obj.to_hash answers a Hash
   of another kind than the literal ({a: 1}.replace(o), o.to_hash =
   {"b" => 2})? The row reads only obj's own kind, an object, and kept the
   literal's, which could not hold the pairs. Only a literal: a receiver
   held elsewhere is replaced in place and returned, as it is. */
static int an_replace_to_hash_other(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || nt_kind(nt, recv) != NK_HashNode) return 0;
  TyKind at = infer_type(c, argv[0]), rt = infer_type(c, recv);
  if (!ty_is_object(at) || !ty_is_hash(rt)) return 0;
  int hmi = cplan_implied_target(c, id, argv[0], ty_object_class(at), "to_hash", 0, NULL);
  TyKind hr = hmi >= 0 ? (TyKind)c->scopes[hmi].ret : TY_UNKNOWN;
  return ty_is_hash(hr) && hr != rt;
}
int an_bop_facts(Compiler *c, const BuiltinOp *op, int id) {
  return (g_promote_mode ? BOPX_PROMOTE : 0) |
         (op->result == BOPR_HASH_REPLACE && an_replace_to_hash_other(c, id) ? BOPX_TO_HASH_OTHER : 0) |
         (op->result == BOPR_ARRAY_TUPLES && an_blockless_tuples_kept(c, id) ? BOPX_KEPT : 0) |
         (op->result == BOPR_ARRAY_INDEX && an_int_nil_sensitive_use(c) && !an_index_nil_replaced(c, id) ? BOPX_BOXED_USE : 0);
}

/* Does the program give a builtin class or module (String, Comparable,
   Kernel, Object ...) an instance method of its own, by a def in it or a
   module it includes or prepends? Shape alone, so asked once per scope
   count. */
static int an_prog_extends_builtin(Compiler *c) {
  static const Compiler *seen_c;
  static int seen_n = -1, ans;
  if (seen_c == c && seen_n == c->nscopes) return ans;
  seen_c = c; seen_n = c->nscopes; ans = 0;
  for (int k = 0; k < c->nclasses && !ans; k++)
    if (c->classes[k].is_builtin_const && (c->classes[k].nincluded_mods > 0 || c->classes[k].nprep_chain > 0)) ans = 1;
  for (int s = 0; s < c->nscopes && !ans; s++) {
    int k = c->scopes[s].class_id;
    if (k >= 0 && k < c->nclasses && c->classes[k].is_builtin_const && !c->scopes[s].is_cmethod && c->scopes[s].name) ans = 1;
  }
  return ans;
}

/* Does the dispatch's default write out every count builtin `name` takes
   (emit_poly_builtin_default_spread, up to two)? Those arms convert an
   object of the program's and take an Array, Hash or String subclass, which
   the generic entry refuses. */
static int an_spread_takes_counts(const char *name) {
  int lo, hi;
  return builtin_name_arity_span(name, 0, &lo, &hi) && hi >= 0 && hi <= 2 && lo <= hi;
}

/* May builtin `name`, called at `id`, run a method the program gives a
   builtin class or module: `name` itself, or one it calls back on the values
   it is handed (`<=>` for sort, to_str for center: builtin_callbacks.inc)?
   json's to_json or an Integer#minutes is neither. A builtin the table does
   not cover may call anything. */
static int an_prog_reopens_into(Compiler *c, int id, const char *name) {
  const BopCallback *cbs;
  int n = bop_name_callbacks(name, &cbs);
  if (n < 0 || !bop_core_name(name)) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].is_builtin_const) continue;
    if (call_target(c, id, k, name, 0, NULL) >= 0) return 1;
    for (int i = 0; i < n; i++)
      if (call_target(c, id, k, cbs[i].name, 0, NULL) >= 0) return 1;
  }
  return 0;
}

/* A call on a boxed receiver whose only argument is a splat, of a name a
   builtin answers when called with a receiver: where a user class also
   owns the name, the class-id dispatch's builtin default cannot read the
   list (its emitters take typed arguments of a fixed count), so it calls
   the builtin's generic entry instead (bi_generic_fn), which takes the list
   as (argc, argv) and answers boxed. Object's own methods, and the names
   whose builtin default reads a splat itself (poly_splat_keyed), keep the
   arms they have. */
int an_bi_generic_splat(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0) return 0;
  if (nt_ref(nt, id, "receiver") < 0 || nt_safe_nav(nt, id)) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!name) return 0;
  int an = nt_ref(nt, id, "arguments"), n = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n != 1 || nt_kind(nt, av[0]) != NK_SplatNode) return 0;
  if (object_public_method_name(name) || poly_splat_keyed(name) || !bop_generic_entry(name, NULL)) return 0;
  /* a name that may change a String in place (String's mutators and any
     name ending in `!`, on any receiver, which the call site does not know):
     the default build hands a boxed String to it as a copy, which the
     written-out call loses the change of too, so only a build that shares
     Strings by reference takes the entry */
  /* a name every value answers (an Object row), or one the program defines
     in a subclass of Array, Hash or String, which the dispatch reads as its
     builtin: the entry would run the builtin's own method instead */
  const char *own[64];
  if (builtin_recv_owner_classes(name, own, 64) < 0) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].ary_root > 0 && call_target(c, id, k, name, 0, NULL) >= 0) return 0;
  /* a name the program aliases, undefines, hides or defines by a Symbol
     (`alias center ljust`, `private :center`), and one whose builtin may run
     a method the program gives a builtin class or module (String,
     Comparable, Kernel ...): CRuby's builtin then answers through that
     method (an Integer's own `<=>`), which the entry's arms do not call.
     In any program that gives one a method, a name the count arms serve
     keeps them */
  if (an_prog_meta_names_method(name) ||
      (an_prog_extends_builtin(c) && (an_spread_takes_counts(name) || an_prog_reopens_into(c, id, name)))) return 0;
  int lo, hi;
  return builtin_recv_arity_span(name, &lo, &hi);
}

/* Does some class's chain answer `name` as a class method? From the chain
   memo's by-name list (comp_name_responders) while it can be trusted, class
   by class otherwise. The stat predicates' ask below walked every class for
   every boxed call that reached it, whatever its name. */
static int an_any_class_cmethod(Compiler *c, const char *name) {
  int n;
  comp_name_responders(c, name, 1, &n);
  if (n >= 0) return n > 0;
  for (int k = 0; k < c->nclasses; k++)
    if (comp_cmethod_in_chain(c, k, name, NULL) >= 0) return 1;
  return 0;
}

int an_any_class_cmethod_at(Compiler *c, int id, const char *name) {
  int n;
  comp_name_responders(c, name, 1, &n);
  if (n >= 0) return n > 0;
  for (int k = 0; k < c->nclasses; k++)
    if (call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0) return 1;
  return 0;
}

const AnPolyRule *an_poly_rule_find_h(Compiler *c, AnPolyRuleTable *tbl, const char *name,
                                      unsigned name_hash, int argc, const int *argv, int has_blk) {
  if (!name) return NULL;
  if (!tbl->built) {
    memset(tbl->head, -1, sizeof tbl->head);
    int n = 0;
    while (tbl->rules[n].name) n++;
    if (n > AN_POLY_TBL_MAX) abort();
    for (int i = n - 1; i >= 0; i--) {
      unsigned h = sp_strhash(tbl->rules[i].name) & (AN_POLY_TBL_CAP - 1);
      tbl->next[i] = tbl->head[h];
      tbl->head[h] = (signed char)i;
    }
    tbl->built = 1;
  }
  const NodeTable *nt = c->nt;
  for (int i = tbl->head[name_hash & (AN_POLY_TBL_CAP - 1)]; i >= 0; i = tbl->next[i]) {
    const AnPolyRule *r = &tbl->rules[i];
    if (!sp_streq(name, r->name)) continue;
    if (argc < r->min_ac || argc > r->max_ac) continue;
    unsigned f = r->flags;
    if ((f & APR_NO_BLOCK) && has_blk) continue;
    if ((f & APR_REQ_BLOCK) && !has_blk) continue;
    if ((f & APR_REQ_SOCKET) && !sp_feature_required("socket")) continue;
    if ((f & APR_FEAT_TIME) && !sp_feature_enabled("time")) continue;
    if ((f & APR_NO_SPLAT) && nt_argv_has_splat(nt, argv, argc)) continue;
    if ((f & APR_NO_KWH) && nt_argv_kwh(nt, argv, argc) >= 0) continue;
    if ((f & APR_NO_OWN_ARM) && cplan_boxed_own_arm(c, name, argc)) continue;
    return r;
  }
  return NULL;
}
const AnPolyRule *an_poly_rule_find(Compiler *c, AnPolyRuleTable *tbl, const char *name,
                                    int argc, const int *argv, int has_blk) {
  return name ? an_poly_rule_find_h(c, tbl, name, sp_strhash(name), argc, argv, has_blk) : NULL;
}

/* A container read the poly dispatch may have to serve from a builtin Array
   or Hash, beside the answers of a user class owning the name or an
   OpenStruct's member: record what the builtin surface alone would answer, so
   codegen can shape that arm (its emitters read the node's own type, and the
   node holds the union). Computed once per node. The String surface needs
   the same record, for the same reason: a String reaching the dispatch is
   served by re-entering the emission, whose answer is a raw `const char *`
   for half these names and a boxed value for the other half (#4816). */
static void an_record_poly_builtin(Compiler *c, int id, const char *name) {
  if (an_builtin_only || an_pure_reads || !c->poly_builtin_ty || id >= c->node_cap) return;
  /* ...except a size or count recorded an Integer before the fixpoint saw
     the program make an endless Range: widened to the boxed answer then */
  if (c->poly_builtin_ty[id] != TY_UNKNOWN &&
      !(c->poly_builtin_ty[id] == TY_INT && is_size_or_count(name) &&
        an_poly_size_may_be_inf(c, nt_ref(c->nt, id, "receiver")))) return;
  if (!poly_container_read_p(name) && !poly_string_read_p(name)) return;
  comp_set_poly_builtin_ty(c, id, an_builtin_answer(c, id));
}

/* A lone splat into a builtin that takes no argument or one (`o.last(*a)`
   beside a program class's own last): the builtin answer asked with the
   splat is the one-argument form's, an Array, where the empty list answers
   an element. The join of the two counts, so the call's slot holds both. */
static TyKind an_splat_count_join(Compiler *c, int id, TyKind bt) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (ty_is_unknown_or_void(bt) || bt == TY_POLY) return bt;
  int args = nt_ref(nt, id, "arguments"), argc = 0;
  const int *argv = args >= 0 ? nt_arr(nt, args, "arguments", &argc) : NULL;
  if (argc != 1 || nt_kind(nt, argv[0]) != NK_SplatNode) return bt;
  const char *name = nt_str(nt, id, "name");
  int lo = 0, hi = 0;
  if (!name || poly_splat_keyed(name) ||
      !builtin_name_arity_span(name, 0, &lo, &hi) || lo != 0 || hi < 1) return bt;
  nt_node_set_ref(nt, id, "arguments", -1);
  TyKind t0 = an_builtin_answer(c, id);
  nt_node_set_ref(nt, id, "arguments", args);
  return ty_is_unknown_or_void(t0) || t0 == bt ? bt : TY_POLY;
}

/* Poly method dispatch on a TY_POLY receiver: unify return types across
   candidate user classes and fall back to the builtin answer when applicable. */
static int infer_poly_user_dispatch(Compiler *c, int id, const NodeTable *nt,
                                    const char *name, int recv, int argc,
                                    const int *argv, TyKind *out) {
  /* poly method dispatch: unify the return type over every class that
     defines `name` and the receiver can hold (the runtime cls_id picks
     the impl; the dispatch's arms are the same classes). */
  TyKind r = TY_UNKNOWN; int found = 0, nat_found = 0, refused = 0;
  int npc = 0;
  const PolyCand *pcs = comp_poly_candidates_at(c, id, name, &npc);
  /* The rules ahead of this one leave the call to this union when a
     class of the program defines the name at all, and answer nothing
     for it themselves: with every one of those classes ruled out for
     this receiver, or left only ones the census below drops, the union
     over all of them is still the answer they left it to (the
     dispatch's builtin arm meets their returns). */
  /* ...but where no class of the program that defines the name can be
     built at all (a class nothing instantiates), no arm of the dispatch
     calls one, and the call answers what the builtin alone answers: the
     rules ahead re-derived without the program's methods. An answer
     they leave unknown falls back to the union over every class. A
     name no class defines at all is not this case: the rules below
     answer it, with the row they read. */
  int every = 0;   /* (the candidates are every class's: the census left none) */
  if (!an_poly_cands_live(c, pcs, npc, name)) {
    int nall = 0;
    const PolyCand *all = comp_poly_candidates(c, name, &nall);
    if (nall > 0 && !an_builtin_only && !an_poly_name_live(c, name)) {
      TyKind bt = an_builtin_answer(c, id);
      if (!ty_is_unknown_or_void(bt)) {
        /* (the re-derivation records no row: the boxed receiver's
           row, as the dispatch's builtin default reads it) */
        if (an_bop_records(c, id) && !c->bop_inf[id]) {
          int blk = nt_ref(nt, id, "block") >= 0;
          if (!an_bop_find(c, id, BOP_BOXED_FALLBACK, name, argc, boxed_row_has_block(c, id, name))) an_bop_find(c, id, TY_POLY, name, argc, blk);
        }
        *out = bt; return 1;
      }
    }
    pcs = all; npc = nall;
    every = 1;
  }
  SP_NAME(ivn_same_n);   /* "@name" for a reader under its own name */
  const char *ivn_same = NULL;
  /* A call a desugar marked builtin (nt_mark_builtin_call) answers what the
     builtin alone answers, as it is emitted: no class's own method of the
     name is a candidate (a program's `instance_of?` returning a bool typed
     the compiler's own test one by luck, and an `equal?` of a class its
     union of returns) */
  if (!an_builtin_only && cplan_builtin_call(c, id)) { *out = an_builtin_answer(c, id); return 1; }
  int live = !an_builtin_only && an_poly_name_live(c, name);
  /* (--plan-check: a call the plan binds to one method, main's to
     Object's, keeps that record: no candidate stands for it) */
  int bound = 0;
  if (g_plan_check && !an_builtin_only && cplan_runs_on_main(c, id)) {
    const CallPlan bp = cplan_user_fresh(c, id);
    bound = bp.mi >= 0 && bp.via == UC_REOPEN && bp.dispatch == CP_DIRECT;
  }
  for (int pi = 0; pi < npc; pi++) {
    int k = pcs[pi].cls;
    if (an_builtin_only) continue;   /* the builtin answer alone is wanted */
    /* A native class answers by its bindings -- or, when the program
       constructs it, by a def the package wrote in Ruby on it
       (StringIO#reopen), which the dispatch emits as a class's own arm
       (comp_native_binding_class, #9903): that def's return joins the
       union below as any class's does. Read from the bindings alone, the
       union left the def's StringIO out, and the slot it shared with a
       program class's own `reopen` was that class's pointer. */
    if (c->classes[k].is_native_class && comp_native_binding_class(c, k, name) >= 0) {
      /* A native class no reachable code constructs is no candidate: its
         binding's return type must not widen the union (a dead FFI
         wrapper's Vector2 put a float `x` beside every int `x`, #4460).
         A user class is held to the same census below
         (an_poly_class_live). */
      if (!c->classes[k].ctor_reachable) continue;
      /* The lookup's loose fallback answers a same-name binding of ANY
         arity; one that cannot take this call's arguments is no answer to
         it. StringIO's zero-argument `getbyte` typed `s.getbyte(i)` on a
         boxed String as Integer while the emission was the builtin
         sp_poly_getbyte, whose value is boxed (#4432). */
      int nmk = comp_native_method_find(c, k, name, argc, 0);
      if (nmk >= 0 && native_takes(&c->native_methods[nmk], argc)) {
        TyKind nr = sp_streq(c->native_methods[nmk].ret, "self")
                      ? ty_object(k) : native_spec_to_ty(c->native_methods[nmk].ret);
        r = found ? ty_unify(r, nr) : nr; found = 1; nat_found = 1;
      }
      continue;
    }
    if (live && !an_poly_class_live(c, k)) continue;
    /* (of every class's: not a module nothing can place, whose method no
       object answers) */
    if (every && an_module_unplaced(c, k)) continue;
    /* the method the call plan binds on k, which the dispatch's arm
       calls (cplan_cand_target): for a name with versions, a version or
       rcls's entry, whose else arm's answer joins the union */
    int mi = cplan_cand_target(c, id, name, &pcs[pi], 0);
    /* A method that cannot take this call's arguments is no answer to it,
       as a native one above is not: its arm only raises ArgumentError
       (cplan_target_binds). Joined in, its return stood alone for the
       call while the arms that bind it were not known yet: `@v = x.m`
       took what another class's `m(a, b)` answers, and a parameter handed
       `@v` was bound to that class for good. */
    if (mi >= 0 && !cplan_target_binds(c, id, mi)) { refused = 1; continue; }
    /* A candidate whose own return has not been derived yet contributes
       nothing: "not known yet" is not an answer, and taking it as one is
       permanent. `def zero?; @value.zero?; end` on a union receiver
       resolves to ITSELF -- the only class defining the name -- so the
       union was its own unfinished return and the method came out void,
       answering nil for every receiver. `<=>` did the same and took
       Comparable's operators down with it (#3488, #3490). With the
       candidate skipped the builtin answer for the name applies, and once
       the method's return does settle it unifies in on a later round. */
    /* The dispatch calls a yielding method through its proc form, whose
       body is typed apart: `return list unless block_given?` answers
       there, and the yield form, which takes the block as given,
       answers self alone. A method no call splices (the proc form is its
       only caller) has no return of its own: the proc form's is its
       answer. */
    int pf = mi >= 0 && c->scopes[mi].yields ? scope_proc_form_of(c, mi) : -1;
    if (pf >= 0) IMEMO_DEP_SCOPE(pf);
    int pf_known = pf >= 0 && !ty_is_unknown_or_void(c->scopes[pf].ret);
    if (mi >= 0 && c->scopes[mi].ret == TY_UNKNOWN && !pf_known) continue;
    if (mi >= 0) {
      if (!found && !bound) {
        /* (a module's method stands for no object: where Object
           includes the module, the copy Object holds is what the
           dispatch's default arm calls) */
        int oc = comp_core_class(c, CORE_OBJECT), rmi = mi, rk = k;
        if (g_plan_check && oc >= 0 && comp_class_is_module(c, &c->classes[k])) {
          int om = call_target(c, id, oc, name, 0, NULL);
          if (om >= 0 && c->scopes[om].class_id == oc && c->scopes[om].is_include_copy) { rmi = om; rk = oc; }
        }
        an_user_call_record(c, id, rmi, UC_POLY, rk);
      }
      r = found ? ty_unify(r, c->scopes[mi].ret) : c->scopes[mi].ret; found = 1;
      if (pf_known) r = ty_unify(r, c->scopes[pf].ret);
      continue;
    }
    int rdcls = pcs[pi].rdcls;
    /* A reader takes no argument, so a call that passes one gets no
       reader arm: the arm that answers it is the builtin's or the
       raise. Its ivar's type is no answer, but the call still has the
       boxed slot every such dispatch has, so it answers poly, the same
       where the dispatch is emitted and where its value is read.
       Taken as the ivar's Time, `md.end(1)` beside an
       `attr_reader :end` came out a Time wherever the builtin answer
       below was not asked (under a face pin). */
    if (rdcls >= 0 && argc > 0) { r = TY_POLY; found = 1; continue; }
    if (rdcls >= 0) {
      /* resolve alias so `alias_method :required?, :required` reads the
         backing @required, not a bogus @required? */
      const char *rname = comp_resolve_alias(c, k, name);
      /* the "@name" string once per call, not per candidate class: a
         reader shared by K classes formatted it K times per ask
         (rubys in #5035); an alias names another ivar */
      SP_NAME(ivn);
      const char *ivp = ivn_same;
      if (rname != name || !ivn_same) {
        if (rname == name) ivp = ivn_same = sp_namef(&ivn_same_n, "@%s", rname);
        else ivp = sp_namef(&ivn, "@%s", rname);
      }
      int iv = comp_ivar_index(&c->classes[rdcls], ivp);
      TyKind rt2 = iv >= 0 ? ivar_value_ty(&c->classes[rdcls], iv) : TY_UNKNOWN;
      r = found ? ty_unify(r, rt2) : rt2; found = 1;
    }
  }
  /* (where every method of the name refused the arguments, the call is
     still the dispatch's boxed slot, which its raising arms leave nil) */
  if (!found && refused) { r = TY_POLY; found = 1; }
  /* The dispatch also answers a receiver that is a Class through the class
     methods of the name (the SP_TAG_CLASS arms), into the same result
     slot: their returns join the union. Typed from the instance methods
     alone, `URI::HTTP.build` returned an object into another class's nil
     slot (#4930). */
  if (found && !an_builtin_only) {
    /* A boxed receiver's `new` goes first to emit_call_new_arms (a constructor
       switch over SP_TAG_CLASS, or an SP_TAG_CLASS ? ctor : instance split when
       repr_of(id) is boxed), which always yields sp_RbVal. Leaving the type at
       an instance-`new` return (e.g. TY_STRING when Command#new and Wrapped.new
       both return String) collides sp_RbVal with const char * and suppresses
       the SP_TAG_CLASS instance split. */
    if (is_new_name(name)) { *out = TY_POLY; return 1; }
    int ncc = 0;
    const PolyCand *ccs = comp_cmethod_candidates_at(c, id, name, &ncc);
    for (int ki = 0; ki < ncc; ki++) {
      int cmi = cplan_cand_target(c, id, name, &ccs[ki], CT_CMETHOD);
      if (cmi >= 0 && cmi < c->nscopes && c->scopes[cmi].ret != TY_UNKNOWN)
        r = ty_unify(r, (TyKind)c->scopes[cmi].ret);
    }
    /* A `class << self` accessor of a reachable class also answers through
       the SP_TAG_CLASS pre-arm into the same result slot, boxed. */
    if (r != TY_POLY && !call_is_setter_assign(nt, id) &&
        cplan_boxed_sg_reaches(c, id, name, argc))
      r = TY_POLY;
  }
  /* A call alias (`call`, `()`, `yield`, `[]`) has a pre-arm for a Proc
     or a Method ahead of the user arms (PB_CALLABLE), into the same
     result slot, and its answer is boxed. A `[]` of no argument, which
     no container takes, had only the user return to type the slot:
     `[-> { 5 }, Table.new][0][]` read the Proc's Integer back as
     Table#[]'s String and crashed. A receiver the facts hold to program
     objects, or to no Proc (the `pr` bit), carries none. */
  /* A writer's name called as a method on a union beside a class's own
     `def name=`: an attr_writer of another class answers the value it
     stores, which the dispatch's writer arms put in the boxed result
     slot (emit_boxed_writer_arms beside the method arms) */
  if (found && !an_builtin_only && argc == 1 && name_is_plain_setter(name) &&
      !call_is_setter_assign(nt, id) && nt_ref(nt, id, "block") < 0) {
    const char *wb = NULL;
    if ((wb = setter_base(name)) != NULL && comp_name_writer_any(c, wb))
      for (int k = 0; k < c->nclasses; k++)
        if (comp_is_writer(&c->classes[k], wb) && call_target(c, id, k, name, 0, NULL) < 0) { *out = TY_POLY; return 1; }
  }
  if (found && !an_builtin_only && is_call_alias(name)) {
    const ClsSet *cs = cls_fact_node(c, recv);
    if (!cs || cs->all || cs->pr) { *out = TY_POLY; return 1; }
  }
  /* The receiver is a union. When it provably carries a builtin Array or
     Hash (see infer_container_flow), a container read's value is the user
     return OR the builtin answer -- pinning it to the user return left the
     dispatch no room for the builtin arm, which then raised NoMethodError
     on a genuine Array or Hash (#3459). Poly holds both. Without the
     evidence the slot is a user object the fixpoint has not settled yet,
     and widening it there poisons the class (Set's own @data).
     The builtin answer's own shape is recorded for codegen, which emits
     the builtin arm by re-entering the ordinary emission and has to know
     whether that produces an array pointer or a boxed value. */
  /* a splat the dispatch hands to a builtin's generic entry: its answer
     is boxed, whatever the count the list has at run time */
  if (found && !an_builtin_only && an_bi_generic_splat(c, id))
    { *out = TY_POLY; return 1; }
  if (found && !an_builtin_only && poly_container_read_p(name) &&
      nt_ref(nt, id, "block") < 0 && poly_expr_flows_container(c, recv)) {
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  }
  /* Nor do the blockless ENUMERATOR producers: a boxed receiver can always
     be an Array, which answers them with an Enumerator. A Struct gets one
     of these synthesized, so any program with a Struct in it typed
     `arr.each_with_index` as that Struct (#4021). */
  if (found && !an_builtin_only && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      (is_indexed_each(name))) {
    /* ... but the user arm is in the dispatch too, and both arms share one
       C temp. Typed from the builtin alone, its answer was crammed into an
       sp_Enumerator * -- so when the two disagree the call is poly, which
       is the only thing that holds either. */
    if (an_user_ret_disagrees(c, name, TY_ENUMERATOR)) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
    { *out = an_poly_concrete(c, id, name, TY_ENUMERATOR); return 1; }
  }
  /* `merge` needs no container precondition either: a boxed receiver can
     always be a Hash, and the dispatch ends in the runtime merge that lets
     it answer for itself. Typed from the user arm alone the switch and the
     slot disagreed -- and where that arm was ALSO dropped as
     type-incompatible, the switch came out empty and the call quietly
     answered its zero initializer (#4033). */
  if (found && !an_builtin_only && sp_streq(name, "merge") &&
      nt_ref(nt, id, "block") < 0 && argc >= 1)
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* the numeric surface needs no container precondition: a boxed receiver
     can always be a number (#4012) */
  if (found && !an_builtin_only && argc == 0 && poly_numeric_read_p(name) &&
      nt_ref(nt, id, "block") < 0) {
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  }
  /* A binary operator on a boxed receiver is lowered to sp_poly_<op>,
     whose value is boxed however the runtime dispatches it. Taking the
     user return from this union instead left the type and the emission
     disagreeing, and the two met at the assignment (#3502). */
  if (found && argc == 1 &&
      (is_arith_op(name) || is_int_bit_op(name)))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* The user arms agreed on `r`, and the dispatch writes them into one C
     temp -- but it also emits whatever the BUILTIN surface answers for the
     name, into that same temp. Ask what that would be. `Box#index`
     answering a String pinned the temp to `const char *` while the Array
     and String arms boxed their answers, and the build stopped (#4083).
     The rules above name the cases someone hit one at a time; this asks
     for every name, which is the same question an_poly_concrete asks from
     the other side. */
  /* A user answer that is already poly needs no widening, but the
     dispatch's default arm is still shaped from the builtin answer: not
     recorded, a genuine Hash reaching `slice` beside a NodeSet#slice
     answering an object or an element had no arm and raised (#5114).
     Asked once per node per iteration, like the question below. */
  if (found && !an_builtin_only && !an_pure_reads && r == TY_POLY && recv >= 0 &&
      c->poly_builtin_ty && id < c->node_cap && c->poly_builtin_ty[id] == TY_UNKNOWN &&
      (nat_found || an_user_defines_or_reads(c, name))) {
    uint64_t pk = narrow_key(4, id, "");
    int phit; (void)narrow_memo_get(pk, &phit);
    if (!phit) {
      TyKind pbt = an_builtin_answer(c, id);
      narrow_memo_put(pk, (int)pbt);
      if (!ty_is_unknown_or_void(pbt)) comp_set_poly_builtin_ty(c, id, pbt);
    }
  }
  if (found && !an_builtin_only && !ty_is_untyped(r) &&
      recv >= 0 && (nat_found || an_user_defines_or_reads(c, name))) {
    /* Asking costs a full re-inference of the call, and the same node is
       asked many times inside one fixpoint iteration: counted on a 51k-line
       Rails emit, 294,164 asks over 18k nodes, 96% of them a repeat of a
       node already asked in that same iteration.  Memoize per node on the
       narrow generation, which is bumped once per iteration and so releases
       every answer when the types move.
       The answer is stable across the repeats but not perfectly: on the same
       tree 2 asks of 87,033 saw it change mid-iteration (TY_ENUMERATOR then
       TY_UNKNOWN, for one name).  The memo pins the first answer, so those
       take the earlier one.  It changed no output on either app measured. */
    uint64_t bk = narrow_key(3, id, "");
    int bhit; int bcached = narrow_memo_get(bk, &bhit);
    TyKind bt;
    /* A cached answer is trusted only while it says "no disagreement",
       which is the common case and where the whole win is -- 2 asks of
       87,033 were measured changing mid-iteration, so the rest hit. The
       answer that WIDENS is the consequential one, and the one those two
       were, so confirm it against a fresh ask rather than pinning a stale
       one. Pinning it widened calls that should have stayed typed: a
       concrete object became TY_POLY, its direct call became a runtime
       cls_id switch with a NoMethodError arm, and four rubyspec examples
       went with it (an identity assertion through .equal? cannot survive
       the value boxing). */
    int btrust = bhit && ((TyKind)bcached == TY_UNKNOWN ||
                          (TyKind)bcached == TY_VOID ||
                          (TyKind)bcached == r);
    if (btrust) { bt = (TyKind)bcached; }
    else {
      bt = an_builtin_answer(c, id);
      bt = an_splat_count_join(c, id, bt);
      narrow_memo_put(bk, (int)bt);
    }
    /* Record what the builtin surface alone answers, the way the
       container and String reads above do. It is already computed here
       for every name, and the poly dispatch's default arm needs it to
       shape an arm for a receiver that really is a builtin -- otherwise
       the arm has to be written out by hand, one name at a time, which
       is how the same gap came back three times. Only when it is not
       already set: the reads above ask a narrower question first and
       their answer is the one their arms were built against. */
    if (!ty_is_unknown_or_void(bt) && c->poly_builtin_ty && !an_pure_reads &&
        id < c->node_cap && c->poly_builtin_ty[id] == TY_UNKNOWN)
      comp_set_poly_builtin_ty(c, id, bt);
    if (!ty_is_unknown_or_void(bt) && bt != r) { *out = TY_POLY; return 1; }
  }
  if (found) { *out = r; return 1; }
  /* Every user method of a container-read name is still unsettled -- one
     in a class nothing constructs never settles, its ivars untyped -- so
     the builtin surface is the only answer there is. Waiting left the
     call untyped for good and a genuine Array's pop was dropped for nil
     (#5099). Poly, so a user answer that settles later still fits and the
     dispatch keeps its container arm. */
  if (!an_builtin_only && npc > 0 && recv >= 0 && poly_container_read_p(name) &&
      nt_ref(nt, id, "block") < 0) {
    TyKind bt = an_builtin_answer(c, id);
    if (!ty_is_unknown_or_void(bt)) {
      if (c->poly_builtin_ty && !an_pure_reads && id < c->node_cap &&
          c->poly_builtin_ty[id] == TY_UNKNOWN)
        comp_set_poly_builtin_ty(c, id, bt);
      { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
    }
  }
  /* Numeric queries / rounding / divmod on a boxed value: the sp_poly_*
     helpers dispatch on the runtime tag (a non-numeric tag raises CRuby's
     NoMethodError). abs keeps the receiver's class and floor/... can
     return a bigint unchanged, so those stay boxed. */
  int has_blk = nt_ref(nt, id, "block") >= 0;
  unsigned nh = sp_strhash(name);
  if (argc == 0 && (sp_streq(name, "next_float") || sp_streq(name, "prev_float"))) {
    /* A class method of the name is a boxed Class's, dispatched on the
       class tag (#3215) beside the Float helper: Float while every such
       method answers Float (or is unsettled), poly once one disagrees. */
    int cm_other = 0;
    if (!an_builtin_only) {
      int nr; const int *rp = comp_name_responders(c, name, 1, &nr);
      for (int i = 0, k = 0; !cm_other && (rp ? i < nr : k < c->nclasses); i++, k++) {
        if (rp) k = rp[2 * i];
        int mi = rp ? rp[2 * i + 1] : call_target(c, id, k, name, CT_CMETHOD, NULL);
        if (mi >= 0 && c->scopes[mi].ret != TY_FLOAT && c->scopes[mi].ret != TY_UNKNOWN)
          cm_other = 1;
      }
    }
    *out = an_poly_concrete(c, id, name, cm_other ? TY_POLY : TY_FLOAT);
    return 1;
  }
  static const AnPolyRule AN_POLY_NUM_RULES[] = {
    { "nan?",        0, 0, 0, TY_BOOL }, { "finite?",    0, 0, 0, TY_BOOL },
    { "zero?",       0, 0, 0, TY_BOOL }, { "positive?",  0, 0, 0, TY_BOOL },
    { "negative?",   0, 0, 0, TY_BOOL },
    { "abs",         0, 0, 0, TY_POLY }, { "infinite?",  0, 0, 0, TY_POLY },
    { "floor",       0, 0, 0, TY_POLY }, { "ceil",       0, 0, 0, TY_POLY },
    { "round",       0, 0, 0, TY_POLY }, { "truncate",   0, 0, 0, TY_POLY },
    { "conjugate",   0, 0, 0, TY_POLY }, { "conj",       0, 0, 0, TY_POLY },
    { "abs2",        0, 0, 0, TY_POLY }, { "magnitude",  0, 0, 0, TY_POLY },
    { "numerator",   0, 0, 0, TY_POLY }, { "denominator",0, 0, 0, TY_POLY },
    { "nonzero?",    0, 0, 0, TY_POLY }, { "ord",        0, 0, 0, TY_POLY },
    { "begin",       0, 0, 0, TY_POLY }, { "end",        0, 0, 0, TY_POLY },
    { "bytesize",    0, 0, 0, TY_INT  }, { "bit_length", 0, 0, 0, TY_INT  },
    { "divmod",      1, 1, 0, TY_POLY }, { "modulo",     1, 1, 0, TY_POLY },
    { "quo",         1, 1, 0, TY_POLY }, { "div",        1, 1, 0, TY_POLY },
    { "remainder",   1, 1, 0, TY_POLY }, { "coerce",     1, 1, 0, TY_POLY },
    { NULL, 0, 0, 0, TY_UNKNOWN }
  };
  {
    static AnPolyRuleTable num_tbl = { .rules = AN_POLY_NUM_RULES };
    const AnPolyRule *pr = an_poly_rule_find_h(c, &num_tbl, name, nh, argc, argv, has_blk);
    if (pr) { *out = an_poly_concrete(c, id, name, pr->ret); return 1; }
  }
  /* Numeric#round(ndigits[, half:]) on a boxed value: boxed poly (sp_poly_round_n). */
  if (is_round_family(name) &&
      (argc == 1 || (argc == 2 && nt_argv_kwh(nt, argv, argc) >= 0)))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* shuffle / shuffle! / sample given `random:` (emit_array_random_kw):
     the keyword is not a count, so sample answers one element and shuffle
     an Array; shuffle! answers the receiver, and sample(n, random:) n
     elements */
  if ((argc == 1 || argc == 2) && !has_blk &&
      (sp_streq(name, "sample") || (argc == 1 && (sp_streq(name, "shuffle") || sp_streq(name, "shuffle!"))))) {
    int nkv = 0; int ka = nt_ref(nt, id, "arguments"); const int *kv = ka >= 0 ? nt_arr(nt, ka, "arguments", &nkv) : NULL;
    if (nkv == argc && nt_argv_kwh(nt, kv, nkv) >= 0)
      { *out = an_poly_concrete(c, id, name, (argc == 2 || sp_streq(name, "shuffle")) ? TY_POLY_ARRAY : TY_POLY); return 1; }
  }
  /* String#getbyte on a boxed value: int byte or nil on out-of-range. */
  if (argc == 1 && sp_streq(name, "getbyte")) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* After the random: forms, read the same boxed fallback as emission. */
  {
    const BuiltinOp *op = bop_find_stage(BOP_BOXED_FALLBACK, name, argc, boxed_row_has_block(c, id, name),
                                         nt_argv_has_splat(nt, argv, argc), NULL, NULL, 0);
    if (op && !cplan_boxed_own_arm(c, name, argc)) {
      if (an_bop_records(c, id)) c->bop_inf[id] = op;
      *out = an_poly_concrete(c, id, name, bop_result(op, TY_POLY));
      return 1;
    }
  }
  /* Array reductions, Fiber/Thread/Queue/Mutex/IO boxed fallback surface. */
  static const AnPolyRule AN_POLY_CONC_RULES[] = {
    { "sample",              1, 1,          APR_NO_BLOCK | APR_NO_OWN_ARM, TY_POLY_ARRAY },
    { "values_at",           1, APR_AC_ANY, APR_NO_BLOCK | APR_NO_OWN_ARM, TY_POLY_ARRAY },
    { "sum",                 0, 0,          0, TY_POLY },
    { "min",                 0, 0,          0, TY_POLY },
    { "max",                 0, 0,          0, TY_POLY },
    { "first",               0, 0,          0, TY_POLY },
    { "last",                0, 0,          0, TY_POLY },
    { "sample",              0, 0,          0, TY_POLY },
    { "resume",              0, APR_AC_ANY, 0, TY_POLY },
    { "value",               0, APR_AC_ANY, 0, TY_POLY },
    { "join",                0, APR_AC_ANY, 0, TY_POLY },
    { "status",              0, APR_AC_ANY, 0, TY_POLY },
    { "transfer",            0, APR_AC_ANY, 0, TY_POLY },
    { "kill",                0, 0,          0, TY_POLY },
    { "exit",                0, 0,          0, TY_POLY },
    { "terminate",           0, 0,          0, TY_POLY },
    { "raise",               0, 3,          0, TY_POLY },
    { "deq",                 0, 1,          0, TY_POLY },
    { "enq",                 1, 2,          0, TY_POLY },
    { "num_waiting",         0, 0,          0, TY_INT  },
    { "lock",                0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "unlock",              0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "signal",              0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "broadcast",           0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "try_lock",            0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_BOOL },
    { "locked?",             0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_BOOL },
    { "report_on_exception", 0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_BOOL },
    { "abort_on_exception",  0, 0,          APR_NO_OWN_ARM | APR_DIRECT, TY_BOOL },
    { "sleep",               0, 1,          APR_NO_SPLAT | APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "wait",                1, 2,          APR_NO_SPLAT | APR_NO_OWN_ARM | APR_DIRECT, TY_POLY },
    { "alive?",              0, APR_AC_ANY, 0, TY_BOOL },
    { "dead?",               0, APR_AC_ANY, 0, TY_BOOL },
    { "closed?",             0, APR_AC_ANY, 0, TY_BOOL },
    { "mon_owned?",          0, 0,          0, TY_BOOL },
    { "blocking?",           0, 0,          0, TY_BOOL },
    { "eof?",                0, APR_AC_ANY, 0, TY_BOOL },
    { "tty?",                0, APR_AC_ANY, 0, TY_BOOL },
    { "isatty",              0, APR_AC_ANY, 0, TY_BOOL },
    { "sync",                0, APR_AC_ANY, 0, TY_BOOL },
    { "timeout",             0, 0,          APR_DIRECT, TY_POLY },
    { NULL, 0, 0, 0, TY_UNKNOWN }
  };
  if (sp_streq(name, "max=") && (argc == 1 || !nt_argv_has_splat(nt, argv, argc)))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  {
    static AnPolyRuleTable conc_tbl = { .rules = AN_POLY_CONC_RULES };
    const AnPolyRule *pr = an_poly_rule_find_h(c, &conc_tbl, name, nh, argc, argv, has_blk);
    if (pr) {
      *out = (pr->flags & APR_DIRECT) ? pr->ret : an_poly_concrete(c, id, name, pr->ret);
      return 1;
    }
  }
  /* sync= answers its argument (only its truth sets the mode) */
  if (sp_streq(name, "sync=") && argc == 1)
    { *out = an_poly_concrete(c, id, name, infer_type(c, argv[0])); return 1; }
  /* a library's IO method on a poly-carried handle (io/console's
     winsize, winsize=): what the TY_IO row the boxed dispatch emits
     answers. */
  {
    AnBopArgs ba = { c, argv };
    const BuiltinOp *lop = bop_find_arg(TY_IO, name, argc, has_blk, an_bop_arg_type, &ba);
    if (bop_io_library_row(lop) || io_library_count_refused(c, id, lop, name))
      { *out = an_poly_concrete(c, id, name, an_bop_result(c, lop, TY_IO, id, argc, argv)); return 1; }
  }
  if (((sp_streq(name, "__sp_tty_mode") || sp_streq(name, "__sp_tty_restore")) && (argc == 1 || argc == 4)) ||
      (sp_streq(name, "__sp_tty_set") && argc == 4))
    { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
  /* a boxed socket's methods, as the TY_IO arms type them */
  if (sp_feature_required("socket")) {
    static const AnPolyRule AN_POLY_SOCK_RULES[] = {
      { "getsockopt",            2, 2, 0,            TY_SOCKOPT    },
      { "setsockopt",            3, 3, 0,            TY_INT        },
      { "addr",                  0, 1, 0,            TY_POLY_ARRAY },
      { "peeraddr",              0, 1, 0,            TY_POLY_ARRAY },
      { "shutdown",              0, 1, 0,            TY_INT        },
      { "recv",                  1, 2, APR_NO_SPLAT, TY_STRING     },
      { "recvfrom",              1, 2, APR_NO_SPLAT, TY_POLY_ARRAY },
      { "bind",                  2, 2, APR_NO_SPLAT, TY_INT        },
      { "connect",               2, 2, APR_NO_SPLAT, TY_INT        },
      { "listen",                1, 1, APR_NO_SPLAT, TY_INT        },
      { "local_address",         0, 0, APR_NO_SPLAT, TY_ADDRINFO   },
      { "remote_address",        0, 0, APR_NO_SPLAT, TY_ADDRINFO   },
      { "connect_address",       0, 0, APR_NO_SPLAT, TY_ADDRINFO   },
      { "getsockname",           0, 0, APR_NO_SPLAT, TY_STRING     },
      { "getpeername",           0, 0, APR_NO_SPLAT, TY_STRING     },
      { "do_not_reverse_lookup", 0, 0, 0,            TY_BOOL       },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable sock_tbl = { .rules = AN_POLY_SOCK_RULES };
    const AnPolyRule *sr = an_poly_rule_find_h(c, &sock_tbl, name, nh, argc, argv, has_blk);
    if (sr) { *out = an_poly_concrete(c, id, name, sr->ret); return 1; }
    if (sp_streq(name, "connect_nonblock") && argc >= 1)
      { *out = an_poly_concrete(c, id, name, an_nonblock_no_exception(c, id) ? TY_POLY : TY_INT); return 1; }
    if (sp_streq(name, "accept") && argc == 0)
      { *out = an_poly_concrete(c, id, name, program_makes_socket_class(c) ? TY_POLY : TY_IO); return 1; }
    if (sp_streq(name, "send") && is_socket_send_argc(argc) &&
        !nt_argv_has_splat(nt, argv, argc) && nt_kind(nt, argv[0]) != NK_SymbolNode &&
        (nt_kind(nt, argv[1]) == NK_IntegerNode || nt_kind(nt, argv[1]) == NK_ConstantPathNode))
      { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
    if (sp_streq(name, "recv_nonblock") && !nt_argv_has_splat(nt, argv, argc) &&
        argc - (nt_argv_kwh(nt, argv, argc) >= 0) == 1)
      { *out = an_poly_concrete(c, id, name, an_nonblock_no_exception(c, id) ? TY_POLY : TY_STRING); return 1; }
    if (sp_streq(name, "accept_nonblock"))
      { *out = an_poly_concrete(c, id, name, an_nonblock_no_exception(c, id) || program_makes_socket_class(c)
                                              ? TY_POLY : TY_IO); return 1; }
    if (sp_streq(name, "do_not_reverse_lookup=") && argc == 1)
      { *out = an_poly_concrete(c, id, name, infer_type(c, argv[0])); return 1; }
  }
  /* (a program class with a to_io / reopen of its own among the receiver's
     kinds answers itself: the join is boxed) */
  if (sp_streq(name, "to_io") && argc == 0)
    { *out = an_poly_concrete(c, id, name, an_user_defines_or_reads(c, name) ? TY_POLY : TY_IO); return 1; }
  if (sp_streq(name, "reopen") && argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode)
    { *out = an_poly_concrete(c, id, name, an_user_defines_or_reads(c, name) ? TY_POLY : TY_IO); return 1; }
  /* the descriptor flags' writers answer their argument too */
  if ((sp_streq(name, "autoclose=") || sp_streq(name, "close_on_exec=")) && argc == 1)
    { *out = an_poly_concrete(c, id, name, infer_type(c, argv[0])); return 1; }
  /* the non-blocking pair on a poly-carried handle, typed as the TY_IO arm
     types it: `exception: false` answers a wait symbol / nil as well (#4236/#4237) */
  if (is_nonblock_io(name) && an_nonblock_no_exception(c, id))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* stat handle readers (boxed_stat_reader), typed by their TY_IO rows */
  if (argc == 0 && boxed_stat_reader(name)) {
    const struct BuiltinOp *sop = an_bop_find(c, id, TY_IO, name, 0, 0);
    if (sop) { *out = an_poly_concrete(c, id, name, bop_result(sop, TY_IO)); return 1; }
  }
  /* Dir#seek answers itself; IO#seek answers 0. Keep either in a box. */
  if (sp_streq(name, "seek") && argc == 1 && an_program_makes_dir(c))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  /* an exception of the program defines #path, or the program names
     LoadError or SyntaxError: their #path and an IO's can be read from
     the same receiver, so the result is boxed */
  if (sp_streq(name, "path") && argc == 0 && (exc_subclass_defines(c, "path") || an_program_names_path_exc(c)))
    { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
  static const AnPolyRule AN_POLY_IO_RULES[] = {
    { "read_nonblock",     0, APR_AC_ANY, 0,                          TY_STRING    },
    { "write_nonblock",    0, APR_AC_ANY, 0,                          TY_INT       },
    { "wait_writable",     0, 1,          0,                          TY_IO        },
    { "wait_readable",     0, 1,          0,                          TY_POLY      },
    { "wait_priority",     0, 1,          0,                          TY_POLY      },
    { "read",              0, APR_AC_ANY, 0,                          TY_STRING    },
    { "gets",              0, APR_AC_ANY, 0,                          TY_STRING    },
    { "readline",          0, APR_AC_ANY, 0,                          TY_STRING    },
    { "pread",             0, APR_AC_ANY, 0,                          TY_STRING    },
    { "readpartial",       0, APR_AC_ANY, 0,                          TY_STRING    },
    { "sysread",           0, APR_AC_ANY, 0,                          TY_STRING    },
    { "stat",              0, 0,          0,                          TY_IO        },
    { "seek",              0, APR_AC_ANY, 0,                          TY_INT       },
    { "tell",              0, APR_AC_ANY, 0,                          TY_INT       },
    { "pos",               0, APR_AC_ANY, 0,                          TY_INT       },
    { "pwrite",            0, APR_AC_ANY, 0,                          TY_INT       },
    { "fsync",             0, APR_AC_ANY, 0,                          TY_INT       },
    { "fdatasync",         0, APR_AC_ANY, 0,                          TY_INT       },
    { "write",             0, APR_AC_ANY, 0,                          TY_INT       },
    { "syswrite",          0, APR_AC_ANY, 0,                          TY_INT       },
    { "close",             0, 0,          0,                          TY_POLY      },
    { "close",             0, APR_AC_ANY, 0,                          TY_NIL       },
    { "flush",             0, APR_AC_ANY, 0,                          TY_NIL       },
    { "fileno",            0, APR_AC_ANY, 0,                          TY_INT       },
    { "getbyte",           0, 0,          0,                          TY_POLY      },
    { "external_encoding", 0, 0,          0,                          TY_POLY      },
    { "binmode",           0, 0,          0,                          TY_IO        },
    { "set_encoding",      1, 2,          APR_NO_SPLAT | APR_NO_KWH,  TY_IO        },
    { "close_read",        0, 0,          0,                          TY_NIL       },
    { "close_write",       0, 0,          0,                          TY_NIL       },
    { "getc",              0, 0,          0,                          TY_POLY      },
    { "readchar",          0, 0,          0,                          TY_STRING    },
    { "readbyte",          0, 0,          0,                          TY_INT       },
    { "lineno",            0, 0,          0,                          TY_INT       },
    { "eof",               0, 0,          0,                          TY_BOOL      },
    { "autoclose?",        0, 0,          0,                          TY_BOOL      },
    { "binmode?",          0, 0,          0,                          TY_BOOL      },
    { "close_on_exec?",    0, 0,          0,                          TY_BOOL      },
    { "ungetbyte",         1, 1,          APR_NO_SPLAT,               TY_NIL       },
    { "ungetc",            1, 1,          APR_NO_SPLAT,               TY_NIL       },
    { "path",              0, APR_AC_ANY, 0,                          TY_STRING    },
    { "to_path",           0, APR_AC_ANY, 0,                          TY_STRING    },
    { "readlines",         0, APR_AC_ANY, 0,                          TY_STR_ARRAY },
    { "rewind",            0, APR_AC_ANY, APR_DIRECT,                 TY_POLY      },
    { "puts",              0, APR_AC_ANY, 0,                          TY_NIL       },
    { "print",             0, APR_AC_ANY, 0,                          TY_NIL       },
    { "putc",              0, APR_AC_ANY, APR_DIRECT,                 TY_POLY      },
    { "printf",            0, APR_AC_ANY, APR_DIRECT,                 TY_POLY      },
    { NULL, 0, 0, 0, TY_UNKNOWN }
  };
  {
    static AnPolyRuleTable io_tbl = { .rules = AN_POLY_IO_RULES };
    const AnPolyRule *ir = an_poly_rule_find_h(c, &io_tbl, name, nh, argc, argv, has_blk);
    if (ir) {
      *out = (ir->flags & APR_DIRECT) ? ir->ret : an_poly_concrete(c, id, name, ir->ret);
      return 1;
    }
  }
  /* the descriptor controls, at the arities the poly-IO arm takes them:
     integers, and advise/flock's nil boxed. */
  if ((((sp_streq(name, "pos=") || sp_streq(name, "flock")) && argc == 1) ||
       ((sp_streq(name, "sysseek") || sp_streq(name, "fcntl")) && argc >= 1 && argc <= 2) ||
       (sp_streq(name, "advise") && argc >= 1 && argc <= 3))) {
    int owned = 0;
    char wbase[16] = "";
    if (sp_streq(name, "pos=")) memcpy(wbase, "pos", 4);
    int nr = -1, ncr = -1;
    const int *resp = NULL, *cresp = NULL;
    if (!c->nver_pins && !elab_method_versions(c, name) && !an_native_defines_method(c, name)) {
      resp = comp_name_responders_nodep(c, name, 0, &nr);
      if (nr >= 0) cresp = comp_name_responders_nodep(c, name, 1, &ncr);
    }
    if (nr < 0 || ncr < 0) {
      for (int k = 0; k < c->nclasses && !owned; k++)
        if (comp_poly_arm_defines(c, k, name) || call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0 ||
            (!c->classes[k].is_native_class && comp_is_reader(&c->classes[k], name)) ||
            (wbase[0] && call_attr_target(c, id, k, wbase, CT_ATTR | CT_WRITER, NULL)))
          owned = 1;
    } else {
      for (int i = 0; i < nr && !owned; i++)
        if (comp_poly_arm_defines(c, resp[2 * i], name)) owned = 1;
      for (int i = 0; i < ncr && !owned; i++)
        if (call_target(c, id, cresp[2 * i], name, CT_CMETHOD, NULL) >= 0) owned = 1;
      if (!owned && (comp_name_reader_any(c, name) || an_alias_first(c, name) >= 0)) {
        for (int k = 0; k < c->nclasses && !owned; k++)
          if (!c->classes[k].is_native_class && comp_is_reader(&c->classes[k], name)) owned = 1;
      }
      if (!owned && wbase[0] && comp_name_writer_any(c, wbase)) {
        for (int k = 0; k < c->nclasses && !owned; k++)
          if (call_attr_target(c, id, k, wbase, CT_ATTR | CT_WRITER, NULL)) owned = 1;
      }
    }
    if (!owned) { *out = (sp_streq(name, "advise") || sp_streq(name, "flock")) ? TY_POLY : TY_INT; return 1; }
  }
  /* a stat's mode, numeric fields and predicates, where the poly-IO arm
     emits them (not where a class method may own the name) */
  if (argc == 0 && boxed_stat_name(name) && !an_any_class_cmethod(c, name))
    { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
  if (argc == 0 && (sp_streq(name, "size?") || boxed_stat_pred(name) >= 0) && !an_any_class_cmethod(c, name))
    { *out = an_poly_concrete(c, id, name, sp_streq(name, "size?") ? TY_INT : TY_BOOL); return 1; }
  if (sp_streq(name, "synchronize")) {
    int blk_id = nt_ref(nt, id, "block");
    if (blk_id >= 0) {
      if (nt_kind(nt, blk_id) != NK_BlockNode ||
          nt_subtree_has_kind(nt, blk_id, NK_NextNode) ||
          nt_subtree_has_kind(nt, blk_id, NK_BreakNode)) {
        *out = TY_POLY;
        return 1;
      }
      int bdy = nt_ref(nt, blk_id, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      if (bbn > 0) { *out = infer_type(c, bbb[bbn - 1]); return 1; }
    }
    { *out = an_poly_concrete(c, id, name, TY_NIL); return 1; }
  }
  /* The last resort, after every name's own rule above: no user answer
     is settled yet -- a method answering through this very call (`def
     to_ary = @body.to_ary`, where @body may be another wrapper) never
     settles on its own, and the candidate loop skips it -- but the
     builtin surface has an answer. Poly, as the container reads get, so
     the call has a type and the dispatch a default arm for a genuine
     builtin. Only once the fixpoint has converged without it (not
     g_infer_optimistic): a candidate that settles in a later round would
     otherwise be widened for good. */
  if (!found && npc > 0 && !an_builtin_only && !g_infer_optimistic && recv >= 0 &&
      nt_ref(nt, id, "block") < 0 && (nat_found || an_user_defines_or_reads(c, name))) {
    uint64_t uk = narrow_key(5, id, "");
    int uhit; int ucached = narrow_memo_get(uk, &uhit);
    TyKind ubt = uhit ? (TyKind)ucached : an_builtin_answer(c, id);
    if (!uhit) narrow_memo_put(uk, (int)ubt);
    if (!ty_is_unknown_or_void(ubt)) {
      if (c->poly_builtin_ty && !an_pure_reads && id < c->node_cap &&
          c->poly_builtin_ty[id] == TY_UNKNOWN)
        comp_set_poly_builtin_ty(c, id, ubt);
      { *out = TY_POLY; return 1; }
    }
  }
  return 0;
}

/* A boxed receiver or a boxed first operand (infer_call_inner's rules, in their order) */
static int infer_poly_operand_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0, TyKind *out) {
  /* poly receiver / poly operand: result type of operations on sp_RbVal */
  if (recv >= 0 && (rt == TY_POLY || a0 == TY_POLY)) {
    /* array * n is repetition (yielding the same array type), not poly
       arithmetic, even when the count `n` widened to poly under promote. */
    if ((ty_is_array(rt) || rt == TY_POLY_ARRAY) && sp_streq(name, "*") && argc == 1)
      { *out = rt; return 1; }
    /* String operators with a poly operand are NOT poly arithmetic: `str % x`
       is printf formatting, `str + x` is concatenation, `str * n` is repeat --
       all yield a string. Defer them to the rt==TY_STRING path below. */
    if (!(rt == TY_STRING && (sp_streq(name, "%") || sp_streq(name, "+") || sp_streq(name, "*"))) &&
        is_arith_op(name))
      { *out = TY_POLY; return 1; }
    /* unary numeric operators on a poly receiver: negation/unary-plus stay
       poly, bitwise complement yields int. Resolve them here so the poly
       method-dispatch below does not bind `-@`/`+@` to a user class that
       happens to define one (e.g. `-@cents` with @cents widened to poly must
       not infer the enclosing Money type). */
    if (argc == 0 && (is_unary_sign(name))) { *out = TY_POLY; return 1; }
    /* (a native class's own `~`, IO::Buffer's, answers its object) */
    if (argc == 0 && sp_streq(name, "~")) { *out = (rt == TY_POLY && (cls_fact_may_hold_builtin(c, recv, CORE_REGEXP) || an_native_defines_method(c, name))) ? TY_POLY : TY_INT; return 1; }
    /* The disagreeing arm only matters when the RECEIVER's own identity is
       ambiguous (rt == TY_POLY: it could dynamically be the reopening
       class). A poly ARGUMENT alone, on a receiver whose kind is concrete
       and known (rt == TY_STRING, say), can never reach a method some
       unrelated class reopened -- that concrete kind's own reopen, if any,
       is answered by the built-in-class-reopening arm below instead. Gated
       on a0 too, `yield.include?(poly_arg)` with `Array#include?` reopened
       elsewhere widened every String-site call to poly though the site's
       receiver was always a literal String: codegen's per-site answer
       (yield_builtin_method_site_type) only covers the yield_recv_builtin_
       every_site family (K-024/K-025b), not this arm, so the site's bare
       `bool` landed in the poly slot unboxed and the C did not compile. */
    if (rt == TY_POLY && (is_membership_alias(name)) &&
        an_user_ret_disagrees(c, name, TY_BOOL))
      { *out = TY_POLY; return 1; }   /* the user arm answers something a bool cannot hold */
    /* a user comparison operator answering something other than a bool
       (ruby-vips' Image#> builds an image) makes the boxed call's answer
       that value, not the builtin comparison's bool */
    if (is_cmp_op(name)) {
      /* (the classes whose chain answers the name, or every class while
         the chain memo cannot be trusted) */
      int nr; const int *rp = comp_name_responders(c, name, 0, &nr);
      for (int i = 0, k = 0; rp ? i < nr : k < c->nclasses; i++, k++) {
        if (rp) k = rp[2 * i];
        if (c->classes[k].is_native_class) continue;
        int mi = rp ? rp[2 * i + 1] : call_target(c, id, k, name, 0, NULL);
        if (mi < 0 || mi >= c->nscopes) continue;
        TyKind ur = (TyKind)c->scopes[mi].ret;
        if (ty_is_object(ur) || ur == TY_POLY) { *out = TY_POLY; return 1; }
      }
    }
    /* a program's == answering anything but a bool (a Symbol, nil) answers
       it through the boxed call too, where the boxed-operator dispatch can
       call it (one positional, no rest): sp_poly_eq_value hands it back.
       Only a boxed receiver may be that class: a Float or Integer one with
       a boxed argument is the builtin ==, whose bool codegen emits. */
    if (rt == TY_POLY && sp_streq(name, "==") && argc == 1) {
      int nr; const int *rp = comp_name_responders(c, name, 0, &nr);
      for (int i = 0, k = 0; rp ? i < nr : k < c->nclasses; i++, k++) {
        if (rp) k = rp[2 * i];
        if (c->classes[k].is_native_class) continue;
        int mi = rp ? rp[2 * i + 1] : call_target(c, id, k, name, 0, NULL);
        if (mi < 0 || mi >= c->nscopes) continue;
        TyKind ur = (TyKind)c->scopes[mi].ret;
        if (ur != TY_BOOL && ur != TY_UNKNOWN && ur != TY_VOID &&
            c->scopes[mi].nparams >= 1 && c->scopes[mi].rest_idx < 0) { *out = TY_POLY; return 1; }
      }
    }
    /* a program's nil? or is_a? answering anything but a bool: the boxed
       call can reach it, so its answer is that value, as for == above;
       so does its != (`w.!=(1, 2)` to a `def !=(*a)`), which the dispatch
       calls with the arguments written */
    if (rt == TY_POLY && (sp_streq(name, "nil?") || is_kind_query(name) || sp_streq(name, "!=")) &&
        an_user_ret_disagrees(c, name, TY_BOOL))
      { *out = TY_POLY; return 1; }
    if (sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") ||
        sp_streq(name, ">=") || sp_streq(name, "==") || sp_streq(name, "!=") ||
        sp_streq(name, "nil?") || sp_streq(name, "is_a?") || sp_streq(name, "kind_of?"))
      { *out = TY_BOOL; return 1; }
    /* include? is the receiver's row, or the String row that stands for a
       boxed receiver; a bool where no row has it (a user object) */
    if (sp_streq(name, "include?")) {
      int blk = nt_ref(nt, id, "block") >= 0;
      const BuiltinOp *op = rt == TY_POLY ? an_bop_find_boxed(c, id, TY_STRING, name, argc, blk)
                                          : an_bop_find(c, id, bop_family_of(rt), name, argc, blk);
      { *out = op ? bop_result(op, rt) : TY_BOOL; return 1; }
    }
    if (rt == TY_POLY) {
      /* a user class owning the name answers beside the builtin, whose
         answer the dispatch's builtin arm takes its shape from */
      if (recv >= 0 && nt_ref(nt, id, "block") < 0 && an_user_defines_or_reads(c, name))
        an_record_poly_builtin(c, id, name);
      if (is_text_conversion(name)) { *out = an_poly_concrete(c, id, name, TY_STRING); return 1; }
      if ((is_substitution(name)) && argc == 2) { *out = an_poly_concrete(c, id, name, TY_STRING); return 1; }
      /* a numeric argument makes it Thread#join(limit), whose answer is the
         thread or nil, not a joined string (#4287) */
      if (sp_streq(name, "join") && argc == 1 && ty_is_numeric(infer_type(c, argv[0])))
        { *out = TY_POLY; return 1; }
      /* in a program that spawns threads the receiver may be one, and
         Thread#join answers the thread: the slot has to hold either */
      if (sp_streq(name, "join") && argc == 0 && an_program_spawns_threads(c))
        { *out = TY_POLY; return 1; }
      if (sp_streq(name, "join")) { *out = an_poly_concrete(c, id, name, TY_STRING); return 1; }
      /* The multi-set forms of String#count/#delete/#squeeze, and
         Hash#store, on a boxed value: the runtime helper answers the
         string's (or the hash's) own result, and raises NoMethodError for
         anything else, so the type is the string form's (#4195). delete's
         single-set form has its own rules. */
      /* a Range's count may be Infinity, as its size (above) */
      if (argc == 0 && recv >= 0 && nt_ref(nt, id, "block") < 0 && sp_streq(name, "count") &&
          cls_fact_may_hold_builtin(c, recv, CORE_RANGE) && an_program_makes_open_range(c))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      if (argc >= 1 && nt_ref(nt, id, "block") < 0) {
        if (argc >= 2 && sp_streq(name, "count")) { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
        if ((argc >= 2 && sp_streq(name, "delete")) || sp_streq(name, "squeeze"))
          { *out = an_poly_concrete(c, id, name, TY_STRING); return 1; }
        if (argc == 2 && sp_streq(name, "store")) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
        /* count(v): the value-equality count (sp_poly_count_val). A user
           definition of a class the receiver can be, of any arity, claims
           the call (as codegen's arm does): the dispatch's arm raises
           ArgumentError where it cannot take the argument, and genuine
           Array, Hash and String receivers keep their builtin arms
           (#4195's concern). A count on a class the receiver never is
           leaves the builtin call direct. */
        if (sp_streq(name, "count")) {
          int can1 = 0, nr = -1;
          const int *resp = (!c->nver_pins && !elab_method_versions(c, "count") && !an_native_defines_method(c, "count"))
                            ? comp_name_responders_nodep(c, "count", 0, &nr) : NULL;
          if (nr >= 0) {
            for (int i = 0; i < nr && !can1; i++) {
              int k2 = resp[2 * i];
              if (c->classes[k2].is_native_class) {
                if (comp_poly_arm_defines_n(c, k2, "count", 1)) can1 = 1;
                continue;
              }
              int mi2 = poly_recv_may_be(c, id, k2) ? call_target(c, id, k2, "count", CT_METHODS, NULL) : -1;
              if (mi2 >= 0 && mi2 < c->nscopes) can1 = 1;
            }
          } else {
            for (int k2 = 0; k2 < c->nclasses && !can1; k2++) {
              if (c->classes[k2].is_native_class) {   /* bindings only (#4504) */
                if (comp_poly_arm_defines_n(c, k2, "count", 1)) can1 = 1;
                continue;
              }
              int mi2 = poly_recv_may_be(c, id, k2) ? call_target(c, id, k2, "count", CT_METHODS, NULL) : -1;
              if (mi2 >= 0 && mi2 < c->nscopes) can1 = 1;
            }
          }
          if (!can1) { *out = TY_INT; return 1; }
        }
      }
      /* A length-like read answers an Integer -- unless a user class owns the
         name and answers something else, in which case the call's value is
         that union. The dispatch ALWAYS emits the builtin length arms (a
         symbol, a string, every array and hash kind), so pinning the call to
         Integer left their sp_int and the user arm's own return meeting in one
         slot, and the build stopped. Only a DISAGREEING user return widens it:
         one that answers an Integer already agrees, and widening every
         `poly.size` would box a count the whole program reads as a number. */
      if (sp_streq(name, "to_i") || is_len_alias(name)) {
        TyKind ur = an_user_read_ty(c, id, name, argc);
        /* a Range's or an Enumerator's size may be Infinity (an endless
           Range's), which the Integer cannot hold: boxed where the receiver
           may be one and the program makes one */
        if (sp_streq(name, "size") && argc == 0 && recv >= 0 && nt_ref(nt, id, "block") < 0 &&
            an_poly_size_may_be_inf(c, recv))
          { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
        if (sp_streq(name, "to_i") || ur == TY_UNKNOWN || ur == TY_INT || ur == TY_VOID)
          { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      }
      if (sp_streq(name, "to_f")) { *out = an_poly_concrete(c, id, name, TY_FLOAT); return 1; }
      /* Hash#keys, Hash#values and Thread#thread_variables return a poly array.
         to_a on a poly value follows the same rule: nil -> [], arrays and
         hashes materialize, anything else raises (sp_poly_to_a_arr). A user
         class owning the name is handled by the container-union rule at the
         user lookup below. */
      if ((sp_streq(name, "keys") || sp_streq(name, "values") ||
           sp_streq(name, "thread_variables") || sp_streq(name, "to_a")) && argc == 0) {
        if (!cplan_boxed_own_arm(c, name, argc)) { *out = an_poly_concrete(c, id, name, TY_POLY_ARRAY); return 1; }
      }
      if (sp_streq(name, "clamp")) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }  /* boxed numeric clamp -> poly */
      /* a boxed Encoding value, as the concrete String arm answers. Without a
         type the call is UNKNOWN, and emit_boxed's untyped arm renders
         `(expr, sp_box_nil())` -- it evaluates the answer and throws it away. */
      if (sp_streq(name, "encoding") && argc == 0) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* a boxed Thread's thread variables: the value, boxed (sp_poly_thread_tls) */
      if (nt_ref(nt, id, "block") < 0 &&
          ((argc == 1 && (sp_streq(name, "thread_variable_get") || sp_streq(name, "thread_variable?"))) ||
           (argc == 2 && sp_streq(name, "thread_variable_set"))) &&
          !cplan_boxed_own_arm(c, name, argc)) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* and its priority, stop?, wakeup, run and writers, where no class of
         the program has the method (a class method too); beside a program's
         attr writer the value is the writer arms' own */
      const char *thwb = NULL;
      if (nt_ref(nt, id, "block") < 0 && boxed_thread_method_fn(name, argc) && !nt_argv_has_splat(nt, argv, argc) &&
          !cplan_boxed_own_arm(c, name, argc) && !comp_name_answered(c, name, 1) &&
          !(argc == 1 && (thwb = setter_base(name)) != NULL && comp_name_writer_any(c, thwb))) {
        *out = an_poly_concrete(c, id, name, sp_streq(name, "priority") ? TY_INT : sp_streq(name, "stop?") ? TY_BOOL : TY_POLY);
        return 1;
      }
      /* nil-aware conversions (a nil local widens to poly): boxed results */
      if (nt_ref(nt, id, "block") < 0 &&
          ((argc == 0 && (sp_streq(name, "to_a") || sp_streq(name, "to_h") ||
                          sp_streq(name, "to_r"))) ||
           (argc <= 1 && sp_streq(name, "rationalize")))) {   /* an optional epsilon */
        if (!cplan_boxed_own_arm(c, name, argc)) {
          /* to_a matches the TY_NIL receiver arm, so a local settled on an
             early (pre-widening) pass stays consistent */
          if (sp_streq(name, "to_a")) { *out = an_poly_concrete(c, id, name, TY_POLY_ARRAY); return 1; }
          /* Hash#to_h is the identity, so a boxed receiver keeps whatever
             variant it really holds: narrowing to the symbol-keyed one made
             `opts.to_h` on a String-keyed hash raise (#3972). nil.to_h is the
             empty hash, which the boxed answer covers too. */
          if (sp_streq(name, "to_h")) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
          /* to_r, rationalize: boxed, since the receiver may hold a big
             Rational, which an sp_Rational slot cannot carry */
          { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
        }
      }
      /* to_h with a block (a proc argument too): the pairs it answers, boxed */
      if (argc == 0 && sp_streq(name, "to_h") && nt_ref(nt, id, "block") >= 0 &&
          !cplan_boxed_own_arm(c, name, argc))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      if (argc == 1 && sp_streq(name, "===")) {
        int has_user = cplan_boxed_own_arm(c, name, argc);
        /* A boxed receiver can be a Proc, whose #=== answers the proc's
           return value rather than a boolean (#3818); a poly slot holds the
           booleans every other kind answers just as well. */
        if (!has_user) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      }
      /* & | ^ on a poly receiver dispatch on the runtime tag (nil/bool take
         the boolean ops, ints the bitwise ones) via sp_poly_bitop, whose
         result is a boxed value -- so the static type stays poly (#2401). */
      if (argc == 1 && is_bit_op(name))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* parameters(lambda: true/false/nil), read by proc_parameters_lambda_mode,
         is an Array, as the no-argument call is, unless a class method of the
         name exists (a boxed Class may be the receiver) */
      if (sp_streq(name, "parameters") && proc_parameters_lambda_mode(nt, argc, argv) != -2) {
        if (!an_any_class_cmethod_at(c, id, name)) { *out = an_poly_concrete(c, id, name, TY_POLY_ARRAY); return 1; }
      }
      /* poly.arity on a Method read out of a container: the stamped arity, an
         Integer (#3231). */
      if (argc == 0 && sp_streq(name, "arity")) { *out = an_poly_concrete(c, id, name, TY_INT); return 1; }
      /* the rest of the Proc face on a value read out of a container (#3685) */
      if (argc == 0 && sp_streq(name, "lambda?")) { *out = an_poly_concrete(c, id, name, TY_BOOL); return 1; }
      /* (boxed: [file, line], or nil for a Proc no block of the program made) */
      if (argc == 0 && sp_streq(name, "source_location")) { *out = TY_POLY; return 1; }
      if (argc == 0 && sp_streq(name, "parameters")) { *out = an_poly_concrete(c, id, name, TY_POLY_ARRAY); return 1; }
      if (argc == 0 && sp_streq(name, "curry")) { *out = an_poly_concrete(c, id, name, TY_CURRY); return 1; }
      /* the count form too, but not where a reopened Object or Kernel has a
         curry, which answers for every receiver the Proc arm does not */
      if (argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode && sp_streq(name, "curry") &&
          !(comp_core_class(c, CORE_OBJECT) >= 0 &&
            call_target(c, id, comp_core_class(c, CORE_OBJECT), name, 0, NULL) >= 0) &&
          !(comp_core_class(c, CORE_KERNEL) >= 0 &&
            call_target(c, id, comp_core_class(c, CORE_KERNEL), name, 0, NULL) >= 0))
        { *out = an_poly_concrete(c, id, name, TY_CURRY); return 1; }
      if (argc == 0 && sp_streq(name, "to_proc")) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* Integer#chr(Encoding::X) on a boxed Integer (emit_poly_call) */
      if (argc == 1 && sp_streq(name, "chr") &&
          nt_kind(nt, argv[0]) == NK_ConstantPathNode)
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      {
        const BuiltinOp *op = an_bop_find(c, id, TY_POLY, name, argc, nt_ref(nt, id, "block") >= 0);
        if (op) { *out = an_poly_concrete(c, id, name, bop_result(op, rt)); return 1; }
      }
      /* String transforms on a boxed value: emit_poly_call routes these
         through sp_poly_to_s and re-boxes the result, so the value stays
         poly (mirrors the codegen list in codegen_call_recv.c). */
      if (argc == 0 &&
          (sp_streq(name, "reverse") ||
           sp_streq(name, "succ") || sp_streq(name, "next") || sp_streq(name, "peek") ||
           sp_streq(name, "chr") ||
           /* reverse, succ, next, peek and chr are answered by another
              builtin too (an Array, an Integer, an Enumerator); the
              predicates below are boxed booleans and read as one. The
              String-only transforms are rows (builtin_ops.c, TY_POLY). */
           sp_streq(name, "ascii_only?") ||
           sp_streq(name, "ascii_compatible?") || sp_streq(name, "dummy?") ||
           sp_streq(name, "valid_encoding?")))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* ...and the same names where they take arguments. unpack answers a
         boxed array, byteslice a boxed String or nil; the codegen arm for
         these sits outside its argc==0 block, and this mirrors it. */
      if ((sp_streq(name, "unpack") &&
           (argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode))) ||   /* (fmt, offset: n) too */
          (sp_streq(name, "byteslice") && (argc == 1 || argc == 2)) ||
          (sp_streq(name, "scrub") && argc == 1) ||
          (sp_streq(name, "encode") && argc >= 1 && argc <= 3) ||
          ((is_encoding_mutator(name)) && argc >= 1 && argc <= encoding_mutator_max_argc(name)))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* chomp / chop / delete_prefix / delete_suffix answer a String and are
         served at argc 0 only, so the separator forms -- `line.chomp("|")`,
         which is what a line reader does with its own separator -- fell to
         NoMethodError on a boxed receiver with a clean C build. */
      if (argc == 1 && (sp_streq(name, "chomp") || sp_streq(name, "delete_prefix") ||
                        sp_streq(name, "delete_suffix")))
        { *out = an_poly_concrete(c, id, name, TY_STRING); return 1; }
      /* poly.ljust/rjust/center(width[, pad]): a String read from a container
         widened to poly; emit_poly_call pads via sp_poly_to_s and re-boxes, so
         the result stays poly (#3222). */
      if ((sp_streq(name, "ljust") || sp_streq(name, "rjust") || sp_streq(name, "center")) &&
          (argc == 1 || argc == 2))
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      /* poly.bytes / poly.codepoints on a value that is really a String (a
         binary lump read whose method widened to poly): a concrete int array,
         emitted via sp_str_bytes(sp_poly_to_s(...)) with no boxing. */
      if ((sp_streq(name, "bytes") || sp_streq(name, "codepoints")) && argc == 0 &&
          nt_ref(nt, id, "block") < 0) {
        if (!an_user_defines_or_reads(c, name)) { *out = an_poly_concrete(c, id, name, TY_INT_ARRAY); return 1; }
        /* A user class owns the name too, so the value may be a String (an int
           array) or that class's member (whatever it holds). One C slot cannot
           be both, and letting the member's type win made the String answer 0.
           Box it: the codegen's tag pre-arm fills either side (#3380). */
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      }
      /* poly.unpack1(fmt): String#unpack1 on a value that widened to poly
         (pervasive in doom's binary WAD parsing). Mirrors the rt==TY_STRING
         rule so a single-directive int format stays int, not poly. */
      if (sp_streq(name, "unpack1") &&
          (argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode))) {   /* (fmt, offset: n) too (#7317) */
        /* a user class owning the name puts its own arm in the dispatch, and
           both arms share one C temp: type the call for what both can hold */
        TyKind u1 = an_unpack1_lit_type(nt, argv[0]);
        { *out = an_user_ret_disagrees(c, name, u1) ? TY_POLY : u1; return 1; }
      }
      /* poly.delete(chars): String#delete on a value that widened to poly
         (`data[offset, 8].delete("\x00").upcase` stripping NUL padding off a
         fixed-width WAD name field in doom's texture parser). Resolve it here
         so the poly method-dispatch below does not bind `delete` to whatever
         user class happens to define one: the receiver can still be a string,
         so a user-class `delete` (e.g. the bundled Set's) unifies WITH
         TY_STRING (-> poly) instead of replacing it. No user class keeps the
         concrete TY_STRING, like the rt==TY_STRING rule. */
      if (sp_streq(name, "delete") && argc == 1) {
        /* The answer is whatever the receiver's own kind returns, so it is
           boxed: a Hash gives the deleted value, an Array the object, a
           String the stripped copy. Committing to TY_STRING here made the
           emitter commit to String#delete, which stringified a Hash receiver
           and answered a substring of its inspect text (#3806). The container
           check below stays as documentation of the same conclusion. */
        (void)poly_expr_flows_container;
        { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      }
      if (sp_streq(name, "[]") && argc == 1) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }  /* boxed array element access */
      /* Array#at, the one builtin with the name, reads an element as `[]` does */
      if (sp_streq(name, "at") && argc == 1) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      if (sp_streq(name, "[]") && argc == 2) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }  /* 2-arg poly slice */
      /* fetch on a poly Hash yields a boxed (poly) value, like `[]` -- the
         hash-value type is not statically known through the poly widening. Type
         it here so the boxed dispatch result is not discarded as nil (without
         this, `fetch` fell through to the non-hash `fetch(k, default)` rule or
         to nil, and its value-position result was dropped). */
      if (sp_streq(name, "fetch") && (argc == 1 || argc == 2)) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      if ((sp_streq(name, "timeout=") || sp_streq(name, "winsize=")) && argc == 1) {
        *out = call_is_setter_assign(nt, id) ? infer_type(c, argv[0]) : TY_POLY;
        return 1;
      }
      /* `x = v` through a writer on a poly receiver is the assigned value as
         written, like `[]=` below: the dispatch calls the writer for effect
         and yields the argument's own temp, so no arm's return widens it.
         Only when some class has the writer -- otherwise the call is the
         NoMethodError the dispatch raises. */
      if (argc == 1 && name_is_plain_setter(name) && nt_ref(nt, id, "block") < 0) {
        int has_def = 0, has_user_def = 0, has_writer = 0;
        const char *sbase = setter_base(name);
        int has_base = sbase != NULL;
        int any_writer = has_base && comp_name_writer_any(c, sbase);
        int nm = -1;
        const int *resp = comp_name_responders_nodep(c, name, 0, &nm);
        if (nm >= 0) {
          for (int i = 0; i < nm && !has_user_def; i++) {
            int k = resp[2 * i];
            if (comp_poly_arm_defines_n(c, k, name, argc)) {
              has_def = 1;
              if (!c->classes[k].is_native_class) has_user_def = 1;
            }
          }
          if (!has_user_def && c->n_native_methods > 0) {
            int has_nat = 0;
            for (int i = 0; i < c->n_native_methods; i++)
              if (c->native_methods[i].kind == 0 && c->native_methods[i].name && sp_streq(c->native_methods[i].name, name))
                { has_nat = 1; break; }
            if (has_nat) {
              for (int k = 0; k < c->nclasses && !has_user_def; k++) {
                if (comp_poly_arm_defines_n(c, k, name, argc)) {
                  has_def = 1;
                  if (!c->classes[k].is_native_class) has_user_def = 1;
                }
              }
            }
          }
          if (any_writer) {
            for (int k = 0; k < c->nclasses && !has_writer; k++)
              if (!c->classes[k].is_native_class &&
                  call_attr_target(c, id, k, sbase, CT_ATTR | CT_WRITER, NULL)) has_writer = 1;
          }
        } else {
          for (int k = 0; k < c->nclasses && !(has_user_def && has_writer); k++) {
            if (comp_poly_arm_defines_n(c, k, name, argc)) {
              has_def = 1;
              if (!c->classes[k].is_native_class) has_user_def = 1;
            }
            if (any_writer && !c->classes[k].is_native_class &&
                call_attr_target(c, id, k, sbase, CT_ATTR | CT_WRITER, NULL)) has_writer = 1;
          }
        }
        /* A call the send desugar retargeted (`obj.send(:x=, v)`, and a
           public_send dispatch arm) is a plain call, not an assignment
           (#4921): a hand-written `def x=` answers its body through the
           method dispatch below. An attr writer has no body to answer with
           and stores exactly the argument, so the plain call answers the
           argument as the assignment does: gating it on the assignment shape
           left `d.public_send("silenced=", v)` over a boxed receiver untyped,
           and the dispatch dropped the arm. A native class's binding of the
           name (a StringScanner's `pos=`) is an arm of the writers' switch,
           which answers the argument too; counting it as a method typed
           `h.__send__(a, w)` by the binding's answer while the switch
           yielded the boxed argument. */
        int owned = call_is_setter_assign(nt, id) ? (has_def || has_writer)
                                                  : (has_writer && !has_user_def);
        TyKind at = owned ? infer_type(c, argv[0]) : TY_UNKNOWN;
        if (at != TY_UNKNOWN) { *out = at; return 1; }
        /* an empty `[]` / `{}` (or a bare Array.new / Hash.new) through an
           attr writer is built at each arm's slot kind, and the value is
           that arm's container, boxed (emit_boxed_writer_arms) */
        if (owned && has_writer && an_bare_empty_container(c, argv[0])) { *out = TY_POLY; return 1; }
      }
      /* []= on a poly receiver yields the assigned value, emitted boxed */
      if (sp_streq(name, "[]=") && (argc == 2 || argc == 3)) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      if (sp_streq(name, "dig") && argc >= 1) { *out = an_poly_concrete(c, id, name, TY_POLY); return 1; }
      {
        int blk = nt_ref(nt, id, "block");
        if (blk >= 0 && (ty_iter_shape(name) == TY_ITER_MAP)) {
          int body = nt_ref(nt, blk, "body");
          int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
          TyKind et = bn > 0 ? infer_type(c, bb[bn - 1]) : TY_UNKNOWN;
          TyKind bnt = ie_block_break_next_ty(c, body);
          if (bnt != TY_UNKNOWN) et = (et == TY_UNKNOWN) ? bnt : ty_unify(et, bnt);
          { *out = et != TY_UNKNOWN ? ty_array_of(et) : TY_POLY_ARRAY; return 1; }
        }
        /* flat_map takes each block value in one level flat, of any kind:
           the general Array, which the boxed walk builds (codegen_fold's
           boxed map path). Not where a class of the program defines or reads the
           name: its dispatch answers */
        if (blk >= 0 && (sp_streq(name, "flat_map") || sp_streq(name, "collect_concat")) &&
            !an_user_defines_or_reads(c, name))
          { *out = TY_POLY_ARRAY; return 1; }
      }
      return infer_poly_user_dispatch(c, id, nt, name, recv, argc, argv, out);
    }
  }
  return 0;
}

/* `Array.new(n, v)`: an Array of v's kind. a fill
   stored as the shared handle settles it in its poly form, whose boxes hold
   the handle, as a literal's element does (#6765). */
/* The block of a `new` call id as Array.new takes it: none (-1) for a `&`
   value typed nil, which passes no block, so Array.new(n, &(log; nil))
   builds as Array.new(n) does (block_arg_typed_nil, emit_new_call_arms) */
static int infer_new_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  int fe = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  return fe >= 0 && infer_type(c, fe) == TY_NIL ? -1 : blk;
}
static TyKind infer_array_new_fill(Compiler *c, int fill) {
  TyKind ft = infer_type(c, fill);
  return ty_array_of(ft);
}
/* The object Array the oa pass settled a built Array at `id` as (a
   literal, or Array.new's block form), when its elements, of type e, are
   all of that class; TY_UNKNOWN otherwise. */
static TyKind arr_want_obj_array(const Compiler *c, int id, TyKind e) {
  if (!c->arr_want || id < 0 || id >= c->node_cap || !ty_is_obj_array(c->arr_want[id])) return TY_UNKNOWN;
  return e == ty_array_elem(c->arr_want[id]) ? c->arr_want[id] : TY_UNKNOWN;
}
/* ...unless a store of another kind into a row of a table it builds asked
   for the general Array (widen_nested_literals) */
static TyKind infer_array_new_fill_at(Compiler *c, int id, int fill) {
  if (c->arr_want && id < c->node_cap && c->arr_want[id] == TY_POLY_ARRAY) return TY_POLY_ARRAY;
  return infer_array_new_fill(c, fill);
}
/* Module.new / Class.new in a program that reopens Module or Class: the call
   makes a class (cplan_class_new), the class value emit_op_class_new writes,
   not an instance of the reopened class. Its row is the class's `new`, as
   codegen emits it (plan-check reads the two). */
static int infer_builder_new(Compiler *c, int id, const char *cn, int argc, TyKind *out) {
  if (!cn || !(sp_streq(cn, "Module") || sp_streq(cn, "Class")) || cplan_class_new(c, id, NULL) == CNEW_NONE) return 0;
  const BuiltinClassOp *row = bop_class_find(cn, "new", argc, nt_ref(c->nt, id, "block") >= 0);
  if (row && an_bop_records(c, id)) c->bop_inf[id] = &row->op;
  *out = TY_CLASS;
  return 1;
}
/* A returned Hash can still be narrowed by the caller (#4291, #4304).
   Wait for that evidence before supplying a fallback for a method tail. */
static TyKind infer_hash_new(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "block") >= 0 ||
      (c->hash_want && id < c->node_cap && c->hash_want[id] == TY_POLY_POLY_HASH) ||
      hash_needs_boxed_layout(c, id))
    return TY_POLY_POLY_HASH;
  if (g_infer_optimistic) return TY_UNKNOWN;
  Scope *m = comp_scope_of(c, id);
  if (!m || m->body < 0 || (ty_is_hash(m->ret) && m->ret != TY_POLY_POLY_HASH)) return TY_UNKNOWN;
  int n = 0;
  const int *body = nt_arr(nt, m->body, "body", &n);
  return n && body[n - 1] == id ? TY_POLY_POLY_HASH : TY_UNKNOWN;
}

/* A constructor call: a class's .new, and the builtin constructors (infer_call_inner's rules, in their order) */
static int infer_new_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* Class.new(...) -> an instance of that class; built-in .new constructors */
  if (recv >= 0 && is_new_name(name)) {
    NodeKind rk = nt_kind(nt, recv);
    if (const_recv_is_value(c, recv)) return 0;
    /* a namespaced class (M::Sub) or root-qualified builtin (::Array etc) */
    if (rk == NK_ConstantPathNode) {
      const char *cn = const_recv_builtin_name(c, recv);
      if (!cn) cn = const_key_at(c, recv);
      int ci = cn ? const_node_class_index(c, recv) : -1;
      if (ci >= 0) {
        /* an exception-subclass instance keeps its concrete class (its custom
           methods must dispatch); the exception-shaped queries route through
           the base helpers like a specialized rescue var does */
        if (infer_builder_new(c, id, cn, argc, out)) return 1;
        int ucnew = cplan_user_new(c, id, ci);
        if (class_inherits_builtin_exception(c, ci) && ucnew < 0)
          { *out = ty_object(ci); return 1; }
        if (ucnew >= 0) {
          an_user_call_record(c, id, ucnew, UC_CMETH, ci);
          TyKind rr = cmethod_receiver_ret(c, ucnew, ci);
          *out = rr != TY_UNKNOWN ? rr : (TyKind)c->scopes[ucnew].ret; return 1;
        }
        /* a reopened builtin (`class String; def ...`) keeps its builtin
           representation: `String.new` is a String, not a user object (#3109) */
        if (!class_is_builtin_or_standin(c, ci)) { *out = ty_object(ci); return 1; }
      }
      /* a builtin exception by its whole path (Errno::ENOENT.new) */
      if (cn && (is_builtin_exception_name(cn) || superclass_builtin_exc_name(c, nt, recv)))
        { *out = TY_EXCEPTION; return 1; }
      /* ::Array.new / ::String.new / ::StringIO.new etc. */
      if (is_array_class_name(cn) && argc == 2 && infer_new_block(c, id) < 0)
        { *out = infer_array_new_fill_at(c, id, argv[1]); return 1; }
      if (cn && sp_streq(cn, "Array")) { *out = TY_POLY_ARRAY; return 1; }
      if (cn && (is_object_base_name(cn))) { *out = TY_POLY; return 1; }
      if (cn && sp_streq(cn, "String")) { *out = TY_STRING; return 1; }
      if (cn && sp_streq(cn, "Hash")) { *out = infer_hash_new(c, id); return 1; }
      if (cn && sp_streq(cn, "Regexp")) { *out = TY_REGEX; return 1; }
      if (cn && sp_streq(cn, "Fiber")) { *out = TY_FIBER; return 1; }
      if (cn && sp_streq(cn, "File")) { *out = TY_IO; return 1; }   /* File.new is File.open (#2779) */
      if (cn && sp_streq(cn, "IO")) { *out = TY_IO; return 1; }     /* IO.new(fd) is IO.for_fd */
      if (cn && sp_streq(cn, "Dir")) { *out = TY_DIR; return 1; }   /* Dir.new is an open handle (#2821) */
      /* the socket classes ARE IO handles (#2922) */
      if (cn && (is_socket_class_name(cn)) &&
          sp_feature_required("socket")) { *out = TY_IO; return 1; }
      if (cn && sp_streq(cn, "OpenStruct") && sp_feature_required("ostruct")) { *out = TY_OPENSTRUCT; return 1; }
      /* A Mutex reached through a PATH is the same Mutex. `Thread::Mutex` is
         CRuby's own name for the class, and the bare-constant branch types
         `Mutex.new` TY_MUTEX -- but the path spelling fell into the boxed
         catch-all below, so the local was declared sp_RbVal while the emitter
         still wrote sp_Mutex_new() and the C did not compile (#4421).
         Thread::Queue, Thread::SizedQueue and Thread::ConditionVariable were
         never in that catch-all and have always worked through the path
         spelling, which is what made this one look arbitrary rather than
         missing. */
      if (cn && (sp_streq(cn, "Mutex") || (sp_streq(cn, "Monitor") && sp_feature_enabled("monitor"))))
        { *out = TY_MUTEX; return 1; }
      if (cn && (sp_streq(cn, "Thread") || (sp_streq(cn, "Monitor") && sp_feature_enabled("monitor")) ||
                 sp_streq(cn, "Random") || sp_streq(cn, "IO") ||
                 sp_streq(cn, "GzipReader") || sp_streq(cn, "GzipWriter"))) { *out = TY_POLY; return 1; }
    }
    if (rk == NK_ConstantReadNode || rk == NK_LocalVariableReadNode ||
        (rk == NK_CallNode && class_def_is_record_call(nt, recv))) {  /* inline Data.define(...).new (#2682) */
      const char *cn = rk == NK_ConstantReadNode ? const_recv_builtin_name(c, recv) : NULL;
      if (!cn && rk == NK_ConstantReadNode) cn = const_key_at(c, recv);
      int ci = cn ? const_node_class_index(c, recv) : class_var_static_ci(c, recv);
      if (ci >= 0) {
        /* an exception-subclass instance keeps its concrete class (its custom
           methods must dispatch); the exception-shaped queries route through
           the base helpers like a specialized rescue var does */
        if (infer_builder_new(c, id, cn, argc, out)) return 1;
        int ucnew = cplan_user_new(c, id, ci);
        if (class_inherits_builtin_exception(c, ci) && ucnew < 0)
          { *out = ty_object(ci); return 1; }
        if (ucnew >= 0) {
          an_user_call_record(c, id, ucnew, UC_CMETH, ci);
          TyKind rr = cmethod_receiver_ret(c, ucnew, ci);
          *out = rr != TY_UNKNOWN ? rr : (TyKind)c->scopes[ucnew].ret; return 1;
        }
        /* a reopened builtin keeps its builtin representation (#3109) */
        if (!class_is_builtin_or_standin(c, ci)) { *out = ty_object(ci); return 1; }
      }
      if (cn && is_builtin_exception_name(cn)) { *out = TY_EXCEPTION; return 1; }
      int anblk = infer_new_block(c, id);
      if (is_array_class_name(cn) && argc == 2 && anblk < 0)
        { *out = infer_array_new_fill_at(c, id, argv[1]); return 1; }
      if (cn && sp_streq(cn, "Array")) {
        int blk = anblk;
        /* A sole Array is copied even with a block. For a boxed source,
           the copy and the size/block path need a common representation. */
        if (argc == 1) {
          TyKind at = infer_type(c, argv[0]);
          if (array_new_copies(at)) { *out = at; return 1; }
          if (cplan_to_ary_method(c, id, argv[0], cplan_to_ary_class_of(c, at)) >= 0)
            { *out = TY_POLY_ARRAY; return 1; }
          if (at == TY_POLY || is_empty_array_literal(nt, argv[0], nt->count)) { *out = TY_POLY_ARRAY; return 1; }
          if (at == TY_UNKNOWN && g_infer_optimistic) { *out = at; return 1; }
        }
        if (blk >= 0) {
          /* Array.new(n) { body }: element type from last expression of block body */
          int bbody = nt_ref(nt, blk, "body");
          int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
          if (bn > 0 && bb) {
            TyKind et = infer_type(c, bb[bn - 1]);
            if (vp_first_jump(nt, bbody, VJ_NEXT) >= 0)
              et = block_value_join_ty(c, bbody, et);
            /* ...or the object Array the oa pass settled it as */
            TyKind want = arr_want_obj_array(c, id, et);
            if (want != TY_UNKNOWN) { *out = want; return 1; }
            if (et != TY_UNKNOWN) { *out = ty_array_of(et); return 1; }
            /* Element type unsettled: stay UNKNOWN rather than latch
               POLY_ARRAY. "I do not know what this holds yet" is not "it holds
               anything" -- and the difference is permanent, because a
               POLY_ARRAY binds monotonically into a callee parameter that can
               never un-widen to the INT_ARRAY it really was.

               That matters most where the answer feeds back into what it was
               derived from. An extension-field add is
               `Array.new(4) { |i| Field.add(a[i], b[i]) }`: answering
               POLY_ARRAY on the round before Field.add's own return settles
               makes the caller's accumulator poly, which makes this method's
               own parameters poly, which makes `a[i]` poly -- and the cycle has
               no way back. Waiting one round instead lets the concrete entry
               point (an int-array literal, a zero element) propagate all the
               way round, and the whole field settles on the Integer array.

               The second stage, with g_infer_optimistic cleared, still answers
               POLY_ARRAY for an element that genuinely never settles -- an
               empty `[]`, a heterogeneous block. The narrower rule below is
               what that stage keeps: an index param still being inferred gives
               the element type once it arrives (#3157). */
            if (g_infer_optimistic) { *out = TY_UNKNOWN; return 1; }
            int bpn = a_proc_params_node(c, id);   /* id is the Array.new call */
            int brn = 0; const int *breqs = bpn >= 0 ? nt_arr(nt, bpn, "requireds", &brn) : NULL;
            if (brn > 0 && breqs) {
              Scope *bsc = comp_scope_of(c, bb[bn - 1]);   /* the block's own scope */
              const char *bpname = nt_str(nt, breqs[0], "name");
              LocalVar *bplv = (bsc && bpname) ? scope_local(bsc, bpname) : NULL;
              if (bplv && bplv->type == TY_UNKNOWN) { *out = TY_UNKNOWN; return 1; }
            }
          }
        }
        /* a bare `Array.new` carries no element type; leave it UNKNOWN (like an
           empty `[]`) so the push-promotion pass can narrow it from `<<`/push,
           and give it the kind its use fixes, as `[]` has. */
        /* (with a `&` value typed nil it stays the Array the arm builds) */
        if (argc == 0 && nt_ref(nt, id, "block") < 0) { *out = infer_empty_array_kind(c, id); return 1; }
        { *out = TY_POLY_ARRAY; return 1; }
      }
      if (cn && sp_streq(cn, "Array")) { *out = TY_POLY_ARRAY; return 1; } /* Array.new / Array.new(n) */
      if (cn && (is_object_base_name(cn))) { *out = TY_POLY; return 1; }  /* identity sentinel */
      if (cn && sp_streq(cn, "String")) { *out = TY_STRING; return 1; }
      if (cn && sp_streq(cn, "Hash")) { *out = infer_hash_new(c, id); return 1; }
      if (cn && sp_streq(cn, "Regexp")) { *out = TY_REGEX; return 1; }
      /* Builtin object types */
      if (cn && sp_streq(cn, "Fiber")) { *out = TY_FIBER; return 1; }
      /* Thread.new { block }: an eager green thread (sp_thread) on the scheduler. */
      if (cn && sp_streq(cn, "Thread") && nt_ref(nt, id, "block") >= 0) { *out = TY_THREAD; return 1; }
      if (cn && (is_queue_class_name(cn))) { *out = TY_QUEUE; return 1; }
      if (cn && (sp_streq(cn, "Mutex") || (sp_streq(cn, "Monitor") && sp_feature_enabled("monitor")))) { *out = TY_MUTEX; return 1; }
      if (cn && sp_streq(cn, "ConditionVariable")) { *out = TY_CONDVAR; return 1; }
      if (cn && sp_streq(cn, "Random")) { *out = TY_RANDOM; return 1; }
      if (cn && sp_streq(cn, "File")) { *out = TY_IO; return 1; }   /* File.new is File.open (#2779) */
      if (cn && sp_streq(cn, "IO")) { *out = TY_IO; return 1; }     /* IO.new(fd) is IO.for_fd */
      if (cn && sp_streq(cn, "Dir")) { *out = TY_DIR; return 1; }   /* Dir.new is an open handle (#2821) */
      /* the socket classes ARE IO handles (#2922) */
      if (cn && (is_socket_class_name(cn)) &&
          sp_feature_required("socket")) { *out = TY_IO; return 1; }
      if (cn && sp_streq(cn, "OpenStruct") && sp_feature_required("ostruct")) { *out = TY_OPENSTRUCT; return 1; }
      if (cn && (sp_streq(cn, "Thread") ||
                 sp_streq(cn, "IO") ||
                 sp_streq(cn, "GzipReader") || sp_streq(cn, "GzipWriter"))) { *out = TY_POLY; return 1; }
    }
  }
  return 0;
}

/* A class method called on a builtin class constant: Time, File, IO, Fiber, Thread, Random, Marshal, JSON, Encoding (infer_call_inner's rules, in their order) */
/* A literal Range argument to rand with a Float bound: the draw is a Float
   ((1..2.5) included, which the Integer representation iterates) */
static int rand_lit_range_float(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  NodeKind ak = nt_kind(nt, arg);
  if (ak != NK_RangeNode) return 0;
  int lo = nt_ref(nt, arg, "left"), hi = nt_ref(nt, arg, "right");
  return (lo >= 0 && infer_type(c, lo) == TY_FLOAT) || (hi >= 0 && infer_type(c, hi) == TY_FLOAT);
}

/* Does the program make a Complex: an imaginary literal, the Complex
   constant, Kernel#Complex, a to_c, a Numeric#i, or a **, **= or pow whose
   exponent is not an Integer literal (a negative real ** a fraction)? Asked
   once per compile, for the boxed result of Math.sqrt, so a program with no
   Complex keeps a Float one. */
int an_program_makes_complex(Compiler *c, const NodeTable *nt) {
  static const Compiler *mc_c; static int mc;
  if (mc_c == c) return mc;
  mc_c = c;
  int n = 0;
  nt_nodes_of_kind(nt, NK_ImaginaryNode, &n);
  mc = n > 0;
  static const NodeKind kinds[] = { NK_ConstantReadNode, NK_ConstantPathNode, NK_CallNode };
  for (int k = 0; !mc && k < 3; k++) {
    const int *ids = nt_nodes_of_kind(nt, kinds[k], &n);
    for (int i = 0; !mc && i < n; i++) {
      const char *nm = nt_str(nt, ids[i], "name");
      mc = nm && (sp_streq(nm, "Complex") || (kinds[k] == NK_CallNode && (sp_streq(nm, "to_c") || sp_streq(nm, "i"))));
      if (!mc && nm && kinds[k] == NK_CallNode && (sp_streq(nm, "**") || sp_streq(nm, "pow"))) {
        int ac = 0; const int *av = call_args(nt, ids[i], &ac);
        mc = ac >= 1 && nt_kind(nt, av[0]) != NK_IntegerNode;
      }
    }
  }
  static const NodeKind opw[] = { NK_LocalVariableOperatorWriteNode, NK_InstanceVariableOperatorWriteNode,
                                  NK_ClassVariableOperatorWriteNode, NK_GlobalVariableOperatorWriteNode,
                                  NK_IndexOperatorWriteNode, NK_CallOperatorWriteNode,
                                  NK_ConstantOperatorWriteNode, NK_ConstantPathOperatorWriteNode };
  for (size_t q = 0; !mc && q < sizeof opw / sizeof opw[0]; q++) {
    const int *ids = nt_nodes_of_kind(nt, opw[q], &n);
    for (int i = 0; !mc && i < n; i++) {
      const char *op = nt_str(nt, ids[i], "binary_operator");
      int v = nt_ref(nt, ids[i], "value");
      mc = op && sp_streq(op, "**") && v >= 0 && nt_kind(nt, v) != NK_IntegerNode;
    }
  }
  return mc;
}
/* The nodes that may make an endless or beginless Range, and whether the
   program writes an Enumerator of no fixed size: what the two questions
   below read of the tree and the classes. Every size and count on a boxed
   value or a Range asks them, each round; walked for each, the calls of the
   whole program made the work the product of the two. Kept while the tree
   (but for a node's int fields, which none of this reads) and the classes'
   shape stand. The sides' types are the fixpoint's and are read per ask. */
static struct {
  const Compiler *c; const NodeTable *nt;
  int count, ncls, arysub; unsigned version, shape; unsigned long edits;
  int *lit, nlit, clit;      /* the Range literals with a side that is not written out */
  int *made, nmade, cmade;   /* Range.new and a Range subclass's */
  int inf_enum;              /* a call that may make an Enumerator whose size is Infinity */
} orc;
/* Is a side of a Range literal closed as it is written? */
static int an_range_side_written(const NodeTable *nt, int side) {
  NodeKind k = side >= 0 ? nt_kind(nt, side) : NK_NilNode;
  return k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode;
}
static void an_open_range_sites(Compiler *c) {
  const NodeTable *nt = c->nt;
  unsigned shape = comp_class_shape_gen();
  unsigned long edits = nt->edits - nt->int_edits;
  if (orc.c == c && orc.nt == nt && orc.count == nt->count && orc.version == nt->version && orc.edits == edits &&
      orc.ncls == c->nclasses && orc.arysub == c->has_arysub && orc.shape == shape) return;
  orc.nlit = orc.nmade = orc.inf_enum = 0;
  int n = 0;
  const int *ids = nt_nodes_of_kind(nt, NK_RangeNode, &n);
  for (int i = 0; i < n; i++) {
    if (an_range_side_written(nt, nt_ref(nt, ids[i], "left")) && an_range_side_written(nt, nt_ref(nt, ids[i], "right"))) continue;
    SP_VEC_ENSURE(orc.lit, orc.clit, orc.nlit + 1, 16);
    orc.lit[orc.nlit++] = ids[i];
  }
  for (int id = an_calls_named_first(c, "new"); id >= 0; id = an_calls_named_next(id)) {
    int r = nt_ref(nt, id, "receiver");
    const char *cn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    if (!cn) continue;
    int rng = sp_streq(cn, "Range");
    for (int k = 0; !rng && c->has_arysub && k < c->nclasses; k++)
      rng = comp_ary_is_range(c, k) && c->classes[k].name && sp_streq(c->classes[k].name, cn);
    if (rng) {
      SP_VEC_ENSURE(orc.made, orc.cmade, orc.nmade + 1, 16);
      orc.made[orc.nmade++] = id;
    }
    else if (!orc.inf_enum && sp_streq(cn, "Enumerator")) {
      int ac = 0; (void)nt_call_args(nt, id, &ac);
      orc.inf_enum = ac >= 1;
    }
  }
  static const char *const makers[] = { "loop", "cycle", "produce", "to_enum", "enum_for" };
  for (size_t i = 0; !orc.inf_enum && i < sizeof makers / sizeof makers[0]; i++)
    orc.inf_enum = an_calls_named_first(c, makers[i]) >= 0;
  orc.c = c; orc.nt = nt; orc.count = nt->count; orc.version = nt->version; orc.edits = edits;
  orc.ncls = c->nclasses; orc.arysub = c->has_arysub; orc.shape = shape;
}
/* May the program make an Integer Range that is endless or beginless at
   run time, whose size and count are Infinity: a Range literal with an
   absent side, or a side whose value may be nil (a boxed one, nil) or a
   Float that is not written out (Float::INFINITY, a computed one), or a
   Range.new (of a Range subclass too) given such ends. Read from the
   stored types, which the fixpoint grows; only the nodes to ask are kept
   (orc). */
static int an_range_side_may_open(Compiler *c, int side, int is_end, int infer) {
  if (side < 0) return 1;
  NodeKind k = nt_kind(c->nt, side);
  if (k == NK_NilNode) return 1;
  if (k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode) return 0;
  if (is_end && infer_endpoint_is_infinite(c, side)) return 1;
  TyKind t = comp_ntype(c, side);
  if (t == TY_POLY || t == TY_NIL) return 1;
  /* an Integer that may be nil (the sentinel's slot) */
  if (infer && t == TY_INT && repr_has_opt(c, side)) return 1;
  return is_end && t == TY_FLOAT;
}
int an_range_lit_may_open(Compiler *c, int rn) {
  return an_range_side_may_open(c, nt_ref(c->nt, rn, "left"), 0, 1) ||
         an_range_side_may_open(c, nt_ref(c->nt, rn, "right"), 1, 1);
}
static int an_open_range_scan(Compiler *c, int infer) {
  for (int i = 0; i < orc.nlit; i++) {
    int rn = orc.lit[i];
    if (an_range_side_may_open(c, nt_ref(c->nt, rn, "left"), 0, infer) ||
        an_range_side_may_open(c, nt_ref(c->nt, rn, "right"), 1, infer)) return 1;
  }
  for (int i = 0; i < orc.nmade; i++) {
    int ac = 0; const int *av = nt_call_args(c->nt, orc.made[i], &ac);
    if (ac < 2 || an_range_side_may_open(c, av[0], 0, infer) || an_range_side_may_open(c, av[1], 1, infer)) return 1;
  }
  return 0;
}
/* An end computed from a boxed value's size (`0..(f ? x.size - 1 : 5)`) is
   nilable or not by inference, which asks this of that size again: the inner
   ask opens no Range of its own, and answers no. What the stored types say is
   asked of every Range first, so that no depends on no Range left to look at
   but by its nilable ends. */
int an_program_makes_open_range(Compiler *c) {
  /* (its answer reads every Range of the program) */
  imemo_dep_global();
  static int busy;
  if (busy) { infer_memo_recursion_cut(); return 0; }
  an_open_range_sites(c);
  if (an_open_range_scan(c, 0)) return 1;
  busy = 1;
  int r = an_open_range_scan(c, 1);
  busy = 0;
  return r;
}
/* ...or an Enumerator whose size may be Infinity: one over such a Range,
   or one that loop, cycle, Enumerator.produce, to_enum / enum_for (a size
   block) or Enumerator.new(size) makes */
int an_program_makes_infinite_enum(Compiler *c);
/* May a boxed receiver's size or count be Infinity */
int an_poly_size_may_be_inf(Compiler *c, int recv) {
  return (cls_fact_may_hold_builtin(c, recv, CORE_RANGE) && an_program_makes_open_range(c)) ||
         (cls_fact_may_hold_builtin(c, recv, CORE_ENUMERATOR) && an_program_makes_infinite_enum(c));
}
int an_program_makes_infinite_enum(Compiler *c) {
  an_open_range_sites(c);
  return orc.inf_enum || an_program_makes_open_range(c);
}
enum {
  ACM_NO_SPLAT    = 1u << 0,
  ACM_NO_BLOCK    = 1u << 1,
  ACM_REQ_BLOCK   = 1u << 2,
  ACM_REQ_SOCKET  = 1u << 3,
  ACM_FEAT_MON    = 1u << 4,
  ACM_FILE_TEST   = 1u << 5
};
typedef struct {
  short core;
  const char *name;
  signed char min_ac, max_ac;
  unsigned char flags;
  TyKind ret;
} AnCoreCMethodRule;

typedef struct {
  const char *cls;
  const char *name;
  signed char min_ac, max_ac;
  unsigned char flags;
  TyKind ret;
} AnNamedCMethodRule;

static int an_cmethod_flags_ok(const NodeTable *nt, int argc, const int *argv, int has_blk, unsigned f) {
  if ((f & ACM_NO_BLOCK) && has_blk) return 0;
  if ((f & ACM_REQ_BLOCK) && !has_blk) return 0;
  if ((f & ACM_REQ_SOCKET) && !sp_feature_required("socket")) return 0;
  if ((f & ACM_FEAT_MON) && !sp_feature_enabled("monitor")) return 0;
  if ((f & ACM_NO_SPLAT) && nt_argv_has_splat(nt, argv, argc)) return 0;
  return 1;
}

static TyKind an_core_cmethod_lookup(const NodeTable *nt, const AnCoreCMethodRule *rules,
                                     int bcore, const char *name, int argc, const int *argv, int has_blk) {
  for (const AnCoreCMethodRule *r = rules; r->name; r++) {
    int match = (r->flags & ACM_FILE_TEST) ? (bcore == CORE_FILE || bcore == CORE_FILETEST) : (bcore == r->core);
    if (!match || !sp_streq(name, r->name)) continue;
    if (argc < r->min_ac || argc > r->max_ac) continue;
    if (!an_cmethod_flags_ok(nt, argc, argv, has_blk, r->flags)) continue;
    return r->ret;
  }
  return TY_UNKNOWN;
}

static TyKind an_named_cmethod_lookup(const NodeTable *nt, const AnNamedCMethodRule *rules,
                                      const char *cls, const char *name, int argc, const int *argv, int has_blk) {
  if (!cls) return TY_UNKNOWN;
  for (const AnNamedCMethodRule *r = rules; r->name; r++) {
    if (!sp_streq(cls, r->cls) || !sp_streq(name, r->name)) continue;
    if (argc < r->min_ac || argc > r->max_ac) continue;
    if (!an_cmethod_flags_ok(nt, argc, argv, has_blk, r->flags)) continue;
    return r->ret;
  }
  return TY_UNKNOWN;
}

static int infer_builtin_cmethod_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* StringIO: a native-bound class (packages/stringio); no arms here. .new
     resolves through the class table, .open is Ruby in the package, and
     instance methods use the native_method declarations. */
  if (recv >= 0) {
    const char *rty = nt_type(nt, recv);
    NodeKind rk = nt_kind(nt, recv);
    /* The named rows below also fall back to the spelling of a constant.
       A value slot takes instance dispatch even when named Thread or Fiber. */
    if (const_recv_is_value(c, recv)) return 0;
    int bcore = const_recv_core_class(c, recv);
    const char *bcn = const_recv_builtin_name(c, recv);
    int has_blk = nt_ref(nt, id, "block") >= 0;

    /* Dynamic / argument-dependent core class methods checked ahead of static rows */
    if (time_strict_parser_call(c, id)) { *out = TY_TIME; return 1; }
    if (bcore == CORE_GC && sp_streq(name, "stat"))
      { *out = argc == 1 && nt_kind(nt, argv[0]) != NK_KeywordHashNode ? TY_INT : TY_STR_INT_HASH; return 1; }
    if (bcore == CORE_PROCESS && (sp_streq(name, "clock_gettime") || sp_streq(name, "clock_getres"))) {
      if (argc >= 2 && nt_kind(nt, argv[1]) == NK_SymbolNode) {
        const char *u = nt_str(nt, argv[1], "value");
        if (u && (sp_streq(u, "nanosecond") || sp_streq(u, "microsecond") ||
                  sp_streq(u, "millisecond") || sp_streq(u, "second"))) {
          /* the count is 64 bits wide whatever the target: on a 32-bit
             target epoch milliseconds do not fit sp_int, so it is boxed,
             an Integer or a Bignum by its size */
          *out = sp_target_int_bits == 32 ? TY_POLY : TY_INT; return 1;
        }
      }
      if (argc == 2 && nt_kind(nt, argv[1]) != NK_SymbolNode &&
          nt_kind(nt, argv[1]) != NK_NilNode) { *out = TY_POLY; return 1; }
      *out = TY_FLOAT; return 1;
    }
    /* (under --int-overflow=promote a boxed argument may be a Bignum, whose
       root may be one too: the answer is boxed, sp_poly_isqrt_v) */
    if (bcore == CORE_INTEGER && sp_streq(name, "sqrt")) {
      TyKind at = argc == 1 ? infer_type(c, argv[0]) : TY_UNKNOWN;
      *out = at == TY_BIGINT ? TY_BIGINT : g_promote_mode && at == TY_POLY ? TY_POLY : TY_INT;
      return 1;
    }
    /* Math.sqrt of a Complex is a Complex (rb_math_sqrt); a boxed argument
       that may hold one, in a program that makes one, gives a boxed result */
    if (bcore == CORE_MATH && sp_streq(name, "sqrt") && argc == 1) {
      TyKind at = infer_type(c, argv[0]);
      if (at == TY_COMPLEX) { *out = TY_COMPLEX; return 1; }
      if (at == TY_POLY && an_program_makes_complex(c, nt) && cls_fact_may_hold_builtin(c, argv[0], CORE_COMPLEX)) { *out = TY_POLY; return 1; }
    }
    if (bcore == CORE_DIR && is_dir_blockless_iter(name) && !has_blk &&
        (an_builtin_only || cplan_const_user(c, id, recv, 1).mi < 0))
      { *out = TY_ENUMERATOR; return 1; }
    if (bcore >= 0) {
#define CM0(cc, nm, ty)   { cc, nm, 0, APR_AC_ANY, 0, ty }
#define CMF(nm, ty)       { CORE_FILE, nm, 0, APR_AC_ANY, ACM_FILE_TEST, ty }
      static const AnCoreCMethodRule AN_CORE_CMETHODS[] = {
        /* Time */
        CM0(CORE_TIME, "now", TY_TIME), CM0(CORE_TIME, "at", TY_TIME), CM0(CORE_TIME, "local", TY_TIME),
        CM0(CORE_TIME, "mktime", TY_TIME), CM0(CORE_TIME, "utc", TY_TIME), CM0(CORE_TIME, "gm", TY_TIME),
        CM0(CORE_TIME, "new", TY_TIME), { CORE_TIME, "_load", 1, 1, ACM_NO_SPLAT, TY_TIME },
        /* GC */
        CM0(CORE_GC, "start", TY_NIL), CM0(CORE_GC, "compact", TY_NIL),
        { CORE_GC, "total_time", 0, 0, 0, TY_INT }, { CORE_GC, "count", 0, 0, 0, TY_INT },
        /* Encoding */
        { CORE_ENCODING, "find", 1, 1, 0, TY_POLY },
        { CORE_ENCODING, "default_external",  0, 0, 0, TY_POLY }, { CORE_ENCODING, "default_internal",  0, 0, 0, TY_POLY },
        { CORE_ENCODING, "default_external=", 1, 1, 0, TY_POLY }, { CORE_ENCODING, "default_internal=", 1, 1, 0, TY_POLY },
        { CORE_ENCODING, "compatible?", 2, 2, ACM_NO_SPLAT, TY_POLY }, { CORE_ENCODING, "list", 0, 0, 0, TY_POLY_ARRAY },
        /* Warning */
        CM0(CORE_WARNING, "[]", TY_BOOL), CM0(CORE_WARNING, "[]=", TY_POLY), CM0(CORE_WARNING, "warn", TY_NIL),
        { CORE_WARNING, "categories", 0, 0, 0, TY_POLY_ARRAY },
        /* Process */
        { CORE_PROCESS, "__sp_fork_pid", 0, 0, 0, TY_INT },
        { CORE_PROCESS, "__sp_fork_result", 2, 2, 0, TY_POLY },
        { CORE_PROCESS, "__sp_popen_attach", 2, 2, 0, TY_IO },
        { CORE_PROCESS, "__sp_popen_duplex", 0, 0, 0, TY_POLY_ARRAY },
        { CORE_PROCESS, "times", 0, 0, 0, TY_TMS },
        CM0(CORE_PROCESS, "pid", TY_INT), CM0(CORE_PROCESS, "ppid", TY_INT), CM0(CORE_PROCESS, "uid", TY_INT),
        CM0(CORE_PROCESS, "gid", TY_INT), CM0(CORE_PROCESS, "euid", TY_INT), CM0(CORE_PROCESS, "egid", TY_INT),
        CM0(CORE_PROCESS, "getsid", TY_INT), CM0(CORE_PROCESS, "getpgrp", TY_INT), CM0(CORE_PROCESS, "daemon", TY_INT),
        { CORE_PROCESS, "getpgid", 1, 1, 0, TY_INT }, { CORE_PROCESS, "setpgid", 2, 2, 0, TY_INT },
        { CORE_PROCESS, "setsid", 0, 0, 0, TY_INT }, { CORE_PROCESS, "getpriority", 2, 2, 0, TY_INT },
        { CORE_PROCESS, "groups", 0, 0, 0, TY_INT_ARRAY }, { CORE_PROCESS, "setproctitle", 1, 1, 0, TY_POLY },
        { CORE_PROCESS, "argv0", 0, 0, 0, TY_STRING }, { CORE_PROCESS, "getrlimit", 1, 1, 0, TY_POLY_ARRAY },
        { CORE_PROCESS, "setrlimit", 2, 3, 0, TY_NIL },
        /* Marshal */
        { CORE_MARSHAL, "dump", 1, 1, 0, TY_STRING }, { CORE_MARSHAL, "dump", 2, 2, 0, TY_IO },
        { CORE_MARSHAL, "load", 1, 1, 0, TY_POLY },
        /* Math (plain float functions resolved via shared bop_math_lookup catalog below) */
        CM0(CORE_MATH, "ldexp", TY_FLOAT),
        { CORE_MATH, "lgamma", 1, 1, 0, TY_POLY_ARRAY }, { CORE_MATH, "frexp", 1, 1, 0, TY_POLY_ARRAY },
        /* Dir */
        CM0(CORE_DIR, "exist?", TY_BOOL), CM0(CORE_DIR, "exists?", TY_BOOL),
        CM0(CORE_DIR, "pwd", TY_STRING), CM0(CORE_DIR, "home", TY_STRING),
        CM0(CORE_DIR, "glob", TY_STR_ARRAY), CM0(CORE_DIR, "entries", TY_STR_ARRAY), CM0(CORE_DIR, "children", TY_STR_ARRAY),
        CM0(CORE_DIR, "mkdir", TY_INT), CM0(CORE_DIR, "rmdir", TY_INT), CM0(CORE_DIR, "chdir", TY_INT),
        /* File & FileTest */
        CMF("basename", TY_STRING), CMF("dirname", TY_STRING), CMF("extname", TY_STRING),
        CMF("read", TY_STRING), CMF("binread", TY_STRING), CMF("expand_path", TY_STRING),
        CMF("join", TY_STRING), CMF("realpath", TY_STRING), CMF("realdirpath", TY_STRING),
        CMF("ftype", TY_STRING), CMF("path", TY_STRING), CMF("absolute_path", TY_STRING), CMF("readlink", TY_STRING),
        CMF("exist?", TY_BOOL), CMF("exists?", TY_BOOL), CMF("absolute_path?", TY_BOOL),
        CMF("readable?", TY_BOOL), CMF("directory?", TY_BOOL), CMF("file?", TY_BOOL),
        CMF("zero?", TY_BOOL), CMF("empty?", TY_BOOL), CMF("symlink?", TY_BOOL),
        CMF("writable?", TY_BOOL), CMF("executable?", TY_BOOL), CMF("pipe?", TY_BOOL),
        CMF("readable_real?", TY_BOOL), CMF("writable_real?", TY_BOOL), CMF("executable_real?", TY_BOOL),
        CMF("identical?", TY_BOOL), CMF("fnmatch", TY_BOOL), CMF("fnmatch?", TY_BOOL),
        CMF("owned?", TY_BOOL), CMF("grpowned?", TY_BOOL), CMF("setuid?", TY_BOOL),
        CMF("setgid?", TY_BOOL), CMF("sticky?", TY_BOOL), CMF("socket?", TY_BOOL),
        CMF("blockdev?", TY_BOOL), CMF("chardev?", TY_BOOL),
        CMF("write", TY_INT), CMF("binwrite", TY_INT), CMF("delete", TY_INT), CMF("unlink", TY_INT),
        CMF("rename", TY_INT), CMF("size", TY_INT), CMF("size?", TY_INT), CMF("chmod", TY_INT),
        CMF("truncate", TY_INT), CMF("chown", TY_INT), CMF("symlink", TY_INT), CMF("link", TY_INT),
        CMF("mkfifo", TY_INT), CMF("umask", TY_INT), CMF("utime", TY_INT), CMF("lutime", TY_INT),
        CMF("world_readable?", TY_INT), CMF("world_writable?", TY_INT),
        CMF("mtime", TY_TIME), CMF("atime", TY_TIME), CMF("ctime", TY_TIME), CMF("birthtime", TY_TIME),
        CMF("readlines", TY_STR_ARRAY), CMF("split", TY_STR_ARRAY),
        CMF("stat", TY_IO), CMF("lstat", TY_IO),
        { -1, NULL, 0, 0, 0, TY_UNKNOWN }
      };
#undef CM0
#undef CMF
      TyKind cr = an_core_cmethod_lookup(nt, AN_CORE_CMETHODS, bcore, name, argc, argv, has_blk);
      if (cr != TY_UNKNOWN) { *out = cr; return 1; }
      if (bcore == CORE_MATH && bop_math_lookup(name, -1) != BMATH_NONE) { *out = TY_FLOAT; return 1; }
    }
    /* Encoding.name_list / Encoding.aliases (bare constant only) */
    if (rk == NK_ConstantReadNode &&
        key_name(c, recv) && sp_streq(key_name(c, recv), "Encoding") && argc == 0) {
      if (sp_streq(name, "name_list")) { *out = TY_STR_ARRAY; return 1; }
      if (sp_streq(name, "aliases")) { *out = TY_STR_STR_HASH; return 1; }
    }
    /* Marshal.load / restore through the module as a value (`m = Marshal`) */
    if (rty && !nt_is_const_ref_kind(rk) &&
        (sp_streq(name, "load") || sp_streq(name, "restore")) && argc == 1 &&
        !an_user_defines_method(c, name)) {
      TyKind vrt = infer_type(c, recv);
      if (vrt == TY_POLY || vrt == TY_CLASS) { *out = TY_POLY; return 1; }
    }
    /* File.open / File.new without a block -> a typed IO handle */
    if ((bcore == CORE_FILE || bcore == CORE_FILETEST) && is_open_constructor(name)) {
      int blk = nt_ref(nt, id, "block");
      if (blk < 0) { *out = TY_IO; return 1; }
      const char *bp0 = block_param_name(c, blk, 0);
      Scope *bs = bp0 ? comp_scope_of(c, blk) : NULL;
      LocalVar *blv = (bs && bp0) ? scope_local(bs, bp0) : NULL;
      if (blv && !an_pure_reads) lv_set_type(blv, TY_IO);
      /* File.open's block form answers the block's value (file_open_answer_block):
         its last statement's type, as Mutex#synchronize's. File.new ignores a
         block and answers the file; a block with a `next` or `break`, or an empty
         one (which the predicate does not take), keeps the boxed answer. */
      if (file_open_answer_block(c, id) == blk) {
        int fbd = nt_ref(nt, blk, "body"), fbn = 0;
        const int *fbb = fbd >= 0 ? nt_arr(nt, fbd, "body", &fbn) : NULL;
        if (fbn == 0) { *out = TY_POLY; return 1; }
        /* (an answer not settled yet stays unknown while the fixpoint is
           optimistic; one that never settles takes the boxed answer) */
        TyKind fv = infer_type(c, fbb[fbn - 1]);
        if (!ty_is_unknown_or_void(fv) || (g_infer_optimistic && fv != TY_VOID)) { *out = fv; return 1; }
      }
      *out = TY_POLY; return 1;
    }
    if (sp_feature_required("socket") && is_socket_option_const(c->nt, recv) &&
        (((sp_streq(name, "new") || sp_streq(name, "int") || sp_streq(name, "bool")) && argc == 4) ||
         (sp_streq(name, "linger") && argc == 2)))
      { *out = TY_SOCKOPT; return 1; }
    if (rk == NK_ConstantReadNode && key_name(c, recv) &&
        sp_streq(key_name(c, recv), "Addrinfo") && sp_feature_required("socket")) {
      if (((sp_streq(name, "tcp") || sp_streq(name, "udp")) && argc == 2) ||
          (sp_streq(name, "ip") && argc == 1) ||
          (sp_streq(name, "unix") && (argc == 1 || argc == 2)) ||
          (sp_streq(name, "new") && argc >= 1 && argc <= 4))
        { *out = TY_ADDRINFO; return 1; }
      if (sp_streq(name, "getaddrinfo") && argc >= 2 && argc <= 6) { *out = TY_POLY_ARRAY; return 1; }
    }
    /* BasicSocket.do_not_reverse_lookup, on any socket class; the writer
       answers its argument */
    if (bcn && sp_feature_required("socket") &&
        io_family_name(bcn) && !is_io_class_name(bcn)) {
      int skc = const_node_class_index(c, recv);
      if (skc < 0 || call_target(c, id, skc, name, CT_CMETHOD, NULL) < 0) {
        if (sp_streq(name, "do_not_reverse_lookup") && argc == 0) { *out = TY_BOOL; return 1; }
        if (sp_streq(name, "do_not_reverse_lookup=") && argc == 1) { *out = infer_type(c, argv[0]); return 1; }
        if (sp_streq(name, "for_fd") && argc == 1) { *out = TY_IO; return 1; }
        if (is_socket_pair_alias(name) && argc <= 2 && bcore == CORE_UNIXSOCKET)
          { *out = TY_POLY_ARRAY; return 1; }
        if (sp_streq(name, "getaddress") && argc == 1 &&
            (bcore == CORE_IPSOCKET || bcore == CORE_TCPSOCKET || bcore == CORE_UDPSOCKET))
          { *out = TY_STRING; return 1; }
      }
    }
    if (bcore == CORE_SOCKET && sp_feature_required("socket")) {
      static const AnCoreCMethodRule AN_SOCKET_CMETHODS[] = {
        { CORE_SOCKET, "gethostname",        0, 0,          0,            TY_STRING     },
        { CORE_SOCKET, "unix",               1, 1,          0,            TY_IO         },
        { CORE_SOCKET, "tcp",                2, 2,          0,            TY_IO         },
        { CORE_SOCKET, "pair",               2, APR_AC_ANY, 0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "socketpair",         2, APR_AC_ANY, 0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "getaddrinfo",        2, APR_AC_ANY, 0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "gethostbyname",      1, 1,          0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "getservbyname",      1, 2,          0,            TY_INT        },
        { CORE_SOCKET, "ip_address_list",    0, 0,          0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "__sp_ifaddr_rows",   0, 0,          0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "getnameinfo",        1, 2,          0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "tcp_server_sockets", 1, 2,          ACM_NO_BLOCK, TY_POLY_ARRAY },
        { CORE_SOCKET, "sockaddr_in",        2, 2,          0,            TY_STRING     },
        { CORE_SOCKET, "pack_sockaddr_in",   2, 2,          0,            TY_STRING     },
        { CORE_SOCKET, "sockaddr_un",        1, 1,          0,            TY_STRING     },
        { CORE_SOCKET, "pack_sockaddr_un",   1, 1,          0,            TY_STRING     },
        { CORE_SOCKET, "unpack_sockaddr_in", 1, 1,          0,            TY_POLY_ARRAY },
        { CORE_SOCKET, "unpack_sockaddr_un", 1, 1,          0,            TY_STRING     },
        { -1, NULL, 0, 0, 0, TY_UNKNOWN }
      };
      TyKind sr = an_core_cmethod_lookup(nt, AN_SOCKET_CMETHODS, bcore, name, argc, argv, has_blk);
      if (sr != TY_UNKNOWN) { *out = sr; return 1; }
    }
    /* a builtin class's own methods (IO.pipe, IO.select): its class-side rows */
    if (bcn) {
      const BuiltinClassOp *cop = cplan_builtin_class_row(c, id, bcn);
      if (cop && cop->op.result != TY_UNKNOWN) {
        if (an_bop_records(c, id)) c->bop_inf[id] = &cop->op;
        *out = an_bop_result(c, &cop->op, TY_CLASS, id, argc, argv);
        return 1;
      }
    }

    /* <local>.yield(v) or bare <local>.yield: generator yielder / fiber yield */
    if (sp_streq(name, "yield") && rk == NK_LocalVariableReadNode)
      { *out = TY_POLY; return 1; }
    /* Fiber.new {} / Thread.new {} / Fiber.current / Random.* etc.
       Handles both bare Const and ::Const path forms, plus aliases. */
    if (nt_is_const_ref_kind(rk)) {
      const char *cn2 = bcn ? bcn : key_name(c, recv);
      if (cn2 && sp_streq(cn2, "Random") && sp_streq(name, "rand")) {
        if (argc < 1) { *out = TY_FLOAT; return 1; }
        /* (a splat's length, and so Float or not, is the run's) */
        if (nt_kind(nt, argv[0]) == NK_SplatNode) { *out = TY_POLY; return 1; }
        TyKind rr0 = infer_type(c, argv[0]);
        if (rr0 == TY_POLY) { *out = TY_POLY; return 1; }
        if (rr0 == TY_FLOAT_RANGE || rand_lit_range_float(c, argv[0])) { *out = TY_FLOAT; return 1; }
        *out = rr0 == TY_FLOAT ? TY_FLOAT : rr0 == TY_BIGINT ? TY_BIGINT : TY_INT; return 1;
      }
      static const AnNamedCMethodRule AN_NAMED_CMETHODS[] = {
        { "Enumerator",        "new",                  0, APR_AC_ANY, ACM_REQ_BLOCK, TY_ENUMERATOR },
        { "Enumerator",        "product",              0, APR_AC_ANY, 0,             TY_ENUMERATOR },
        { "Fiber",             "new",                  0, APR_AC_ANY, 0,             TY_FIBER      },
        { "Fiber",             "current",              0, APR_AC_ANY, 0,             TY_FIBER      },
        { "Fiber",             "yield",                0, APR_AC_ANY, 0,             TY_POLY       },
        { "Fiber",             "blocking?",            0, APR_AC_ANY, 0,             TY_POLY       },
        { "Fiber",             "blocking",             0, APR_AC_ANY, 0,             TY_POLY       },
        { "Fiber",             "scheduler",            0, APR_AC_ANY, 0,             TY_POLY       },
        { "Fiber",             "current_scheduler",    0, APR_AC_ANY, 0,             TY_POLY       },
        { "Thread",            "new",                  0, APR_AC_ANY, ACM_REQ_BLOCK, TY_THREAD     },
        { "Thread",            "current",              0, APR_AC_ANY, 0,             TY_THREAD     },
        { "Thread",            "main",                 0, APR_AC_ANY, 0,             TY_THREAD     },
        { "Thread",            "exit",                 0, 0,          0,             TY_THREAD     },
        { "Thread",            "kill",                 1, 1,          0,             TY_THREAD     },
        { "Thread",            "list",                 0, APR_AC_ANY, 0,             TY_POLY_ARRAY },
        { "Thread",            "pass",                 0, APR_AC_ANY, 0,             TY_NIL        },
        { "Thread",            "stop",                 0, APR_AC_ANY, 0,             TY_NIL        },
        { "Thread",            "report_on_exception",  0, APR_AC_ANY, 0,             TY_BOOL       },
        { "Thread",            "abort_on_exception",   0, APR_AC_ANY, 0,             TY_BOOL       },
        { "Thread",            "report_on_exception=", 0, APR_AC_ANY, 0,             TY_POLY       },
        { "Thread",            "abort_on_exception=",  0, APR_AC_ANY, 0,             TY_POLY       },
        { "Thread",            "handle_interrupt",     1, 1,          ACM_REQ_BLOCK, TY_POLY       },
        { "Thread",            "pending_interrupt?",   0, 1,          0,             TY_BOOL       },
        { "Queue",             "new",                  0, APR_AC_ANY, 0,             TY_QUEUE      },
        { "SizedQueue",        "new",                  0, APR_AC_ANY, 0,             TY_QUEUE      },
        { "Mutex",             "new",                  0, APR_AC_ANY, 0,             TY_MUTEX      },
        { "Monitor",           "new",                  0, APR_AC_ANY, ACM_FEAT_MON,  TY_MUTEX      },
        { "ConditionVariable", "new",                  0, APR_AC_ANY, 0,             TY_CONDVAR    },
        { "Random",            "new",                  0, APR_AC_ANY, 0,             TY_RANDOM     },
        { "Random",            "bytes",                0, APR_AC_ANY, 0,             TY_STRING     },
        { "Random",            "random_number",        1, 1,          0,             TY_POLY       },
        { "Random",            "new_seed",             0, APR_AC_ANY, 0,             TY_INT        },
        { "Random",            "urandom",              0, APR_AC_ANY, 0,             TY_STRING     },
        { "Random",            "srand",                0, APR_AC_ANY, 0,             TY_INT        },
        { NULL, NULL, 0, 0, 0, TY_UNKNOWN }
      };
      TyKind nr = an_named_cmethod_lookup(nt, AN_NAMED_CMETHODS, cn2, name, argc, argv, has_blk);
      if (nr != TY_UNKNOWN) { *out = nr; return 1; }
    }
  }
  return 0;
}

/* A Dir's entry or a line of ARGF or an IO is a fresh String its loop binds
   the block parameter `blv` to (emit_line_param_decl). A handle-backed
   String slot stays handle-backed: reset to plain bytes
   here each round, the rule set it back the next and the storage fixpoint
   never settled. */
static void an_bind_line_param(LocalVar *blv) {
  if (!an_read_only_inference() && blv)
    lv_set_type(blv, TY_STRING);
}

/* A runtime handle receiver: Random, ARGF, Dir, Socket::Option and Addrinfo, IO, Time (infer_call_inner's rules, in their order) */
static int infer_handle_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* TY_RANDOM instance methods */
  if (recv >= 0 && rt == TY_RANDOM) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op) { *out = bop_result(op, rt); return 1; }
    if (sp_streq(name, "rand")) {
      if (argc < 1) { *out = TY_FLOAT; return 1; }
      TyKind a0 = infer_type(c, argv[0]);
      if (a0 == TY_FLOAT || a0 == TY_FLOAT_RANGE) { *out = TY_FLOAT; return 1; }   /* rand(Float range) -> Float (#2521) */
      if (a0 == TY_BIGINT) { *out = TY_BIGINT; return 1; }   /* rand(Bignum bound) -> Bigint (#3058) */
      /* a boxed argument draws by its run-time kind (sp_rand_poly) */
      /* (an argument not inferred yet may be one: a poly dispatch arm reads it out of an Array of arguments) */
      if (a0 == TY_POLY || a0 == TY_UNKNOWN) { *out = TY_POLY; return 1; }
      /* rand(Float range) -> Float (#2521), either bound a Float */
      if (rand_lit_range_float(c, argv[0])) { *out = TY_FLOAT; return 1; }
      { *out = TY_INT; return 1; }
    }
    if (sp_streq(name, "class")) { *out = TY_CLASS; return 1; }
    if (is_equality_name(name) && argc == 1)
      { *out = TY_BOOL; return 1; }
  }

  /* ARGF pseudo-IO methods */
  if (recv >= 0 && rt == TY_ARGF) {
    static const AnPolyRule AN_ARGF_RULES[] = {
      { "read",      0, APR_AC_ANY, 0, TY_STRING    }, { "gets",     0, APR_AC_ANY, 0, TY_STRING    },
      { "readline",  0, APR_AC_ANY, 0, TY_STRING    }, { "filename", 0, APR_AC_ANY, 0, TY_STRING    },
      { "path",      0, APR_AC_ANY, 0, TY_STRING    }, { "to_s",     0, APR_AC_ANY, 0, TY_STRING    },
      { "readlines", 0, APR_AC_ANY, 0, TY_STR_ARRAY }, { "to_a",     0, APR_AC_ANY, 0, TY_STR_ARRAY },
      { "eof?",      0, APR_AC_ANY, 0, TY_BOOL      }, { "eof",      0, APR_AC_ANY, 0, TY_BOOL      },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable argf_tbl = { .rules = AN_ARGF_RULES };
    const AnPolyRule *ar = an_poly_rule_find(c, &argf_tbl, name, argc, argv, 0);
    if (ar) { *out = ar->ret; return 1; }
    if (sp_streq(name, "each_line") || sp_streq(name, "each_string") || sp_streq(name, "each")) {
      int blk = nt_ref(nt, id, "block");
      if (blk >= 0) {
        const char *bp0 = block_param_name(c, blk, 0);
        Scope *bs = bp0 ? comp_scope_of(c, blk) : NULL;
        LocalVar *blv = (bs && bp0) ? scope_local(bs, bp0) : NULL;
        an_bind_line_param(blv);
      }
      { *out = TY_ARGF; return 1; }
    }
  }

  /* Dir.new / Dir.open and the Dir handle instance surface (#2821) */
  if (recv >= 0 && const_recv_core_class(c, recv) == CORE_DIR &&
      (is_open_constructor(name)) && argc >= 1) {
    /* (the block's parameter is the handle: infer_block_params_call_arms) */
    if (nt_ref(nt, id, "block") < 0) { *out = TY_DIR; return 1; }
    { *out = TY_POLY; return 1; }   /* block form: the block's boxed value (File.open's rule) */
  }
  if (recv >= 0 && rt == TY_DIR) {
    /* (its builtin-op rows first) */
    const BuiltinOp *dop = an_bop_find(c, id, TY_DIR, name, argc, nt_ref(nt, id, "block") >= 0);
    if (dop && dop->result != TY_UNKNOWN) { *out = an_bop_result(c, dop, TY_DIR, id, argc, argv); return 1; }
    static const AnPolyRule AN_DIR_RULES[] = {
      { "class",    0, APR_AC_ANY, 0, TY_CLASS     },
      { "path",     0, APR_AC_ANY, 0, TY_STRING    },
      { "to_path",  0, APR_AC_ANY, 0, TY_STRING    },
      { "pos",      0, APR_AC_ANY, 0, TY_INT       }, { "tell",    0, APR_AC_ANY, 0, TY_INT       },
      { "fileno",   0, APR_AC_ANY, 0, TY_INT       }, { "pos=",    0, APR_AC_ANY, 0, TY_INT       },
      { "close",    0, APR_AC_ANY, 0, TY_POLY      },
      { "rewind",   0, APR_AC_ANY, 0, TY_DIR       }, { "seek",    0, APR_AC_ANY, 0, TY_DIR       },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    static AnPolyRuleTable dir_tbl = { .rules = AN_DIR_RULES };
    const AnPolyRule *dr = an_poly_rule_find(c, &dir_tbl, name, argc, argv, 0);
    if (dr) { *out = dr->ret; return 1; }
    /* Enumerable#each_entry yields what #each yields (dots included) and
       answers the receiver, so on a Dir it IS #each (#3395). */
    if (sp_streq(name, "each") || sp_streq(name, "each_child") ||
        sp_streq(name, "each_entry")) {
      int dblk3 = nt_ref(nt, id, "block");
      if (dblk3 >= 0) {
        const char *dbp3 = block_param_name(c, dblk3, 0);
        Scope *dbs3 = dbp3 ? comp_scope_of(c, dblk3) : NULL;
        an_bind_line_param((dbs3 && dbp3) ? scope_local(dbs3, dbp3) : NULL);
      }
      { *out = TY_DIR; return 1; }
    }
  }

  /* Socket::Option and Addrinfo readers: builtin-op rows */
  if (recv >= 0 && (rt == TY_SOCKOPT || rt == TY_ADDRINFO)) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  if (recv >= 0 && rt == TY_IO) {
    if (sp_streq(name, "timeout=") && argc == 1) {
      *out = call_is_setter_assign(nt, id) ? infer_type(c, argv[0]) : TY_IO;
      return 1;
    }
    /* io/console's winsize= answers the IO; the assignment yields its operand */
    if (sp_streq(name, "winsize=") && argc == 1 && an_bop_find(c, id, rt, name, argc, 0)) {
      *out = call_is_setter_assign(nt, id) ? infer_type(c, argv[0]) : TY_IO;
      return 1;
    }
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* sync= answers its argument, whatever it is; only its truth sets the mode */
    if (sp_streq(name, "sync=") && argc >= 1) { *out = infer_type(c, argv[0]); return 1; }
    /* socket methods on the IO handle (#2922) */
    if (sp_feature_required("socket")) {
      /* a Socket server's accept answers [Socket, Addrinfo]: boxed where one
         can meet another server's */
      if (sp_streq(name, "accept") && argc == 0)
        { *out = program_makes_socket_class(c) ? TY_POLY : TY_IO; return 1; }
      if ((is_socket_address(name)) && argc <= 1)
        { *out = TY_POLY_ARRAY; return 1; }
      /* the reverse-lookup flag; its writer answers its argument */
      if (sp_streq(name, "do_not_reverse_lookup") && argc == 0) { *out = TY_BOOL; return 1; }
      if (sp_streq(name, "do_not_reverse_lookup=") && argc == 1) { *out = infer_type(c, argv[0]); return 1; }
      if ((sp_streq(name, "local_address") || sp_streq(name, "remote_address") ||
           sp_streq(name, "connect_address")) && argc == 0)
        { *out = TY_ADDRINFO; return 1; }
      if ((sp_streq(name, "getsockname") || sp_streq(name, "getpeername")) && argc == 0)
        { *out = TY_STRING; return 1; }
      /* the non-blocking family: the handle / the bytes / the byte count, each
         nullable so `exception: false` can answer nil */
      if (sp_streq(name, "accept_nonblock") || sp_streq(name, "recv_nonblock") ||
          sp_streq(name, "connect_nonblock"))
        { *out = an_nonblock_no_exception(c, id)
               ? TY_POLY                                  /* :wait_* or the value */
               : sp_streq(name, "accept_nonblock") ? (program_makes_socket_class(c) ? TY_POLY : TY_IO)
               : sp_streq(name, "recv_nonblock") ? TY_STRING : TY_INT; return 1; }
      if (sp_streq(name, "recv") && (argc == 1 || argc == 2)) { *out = TY_STRING; return 1; }
      if (sp_streq(name, "recvfrom") && (argc == 1 || argc == 2)) { *out = TY_POLY_ARRAY; return 1; }
      /* bind and connect take a host and a port, or (Socket's) a packed
         sockaddr */
      if (((sp_streq(name, "bind") || sp_streq(name, "connect")) &&
           (argc == 2 || (argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode))) ||
          (sp_streq(name, "send") && is_socket_send_argc(argc)) ||
          (sp_streq(name, "shutdown") && argc <= 1) ||
          (sp_streq(name, "listen") && argc == 1) ||
          (sp_streq(name, "setsockopt") && argc == 3))
        { *out = TY_INT; return 1; }
      if (sp_streq(name, "getsockopt") && argc == 2) { *out = TY_SOCKOPT; return 1; }
    }
    /* fd-backed IO instance methods (#3038) */
    if ((is_nonblock_io(name)) &&
        an_nonblock_no_exception(c, id))
      { *out = TY_POLY; return 1; }
    if (sp_streq(name, "write_nonblock")) { *out = TY_INT; return 1; }
    if (sp_streq(name, "read_nonblock")) { *out = TY_STRING; return 1; }
    /* IO#raw / IO#noecho's mode switch and restore (desugar_io_console_modes) */
    if ((((sp_streq(name, "__sp_tty_mode") || sp_streq(name, "__sp_tty_restore")) && (argc == 1 || argc == 4)) ||
         (sp_streq(name, "__sp_tty_set") && argc == 4))) { *out = TY_INT; return 1; }
    if (sp_streq(name, "each_line") || sp_streq(name, "each") ||
        sp_streq(name, "each_char") || sp_streq(name, "each_byte") ||
        sp_streq(name, "each_codepoint")) {
      int blk = nt_ref(nt, id, "block");
      if (blk >= 0 && !an_read_only_inference()) {
        const char *bp0 = block_param_name(c, blk, 0);
        Scope *bs = bp0 ? comp_scope_of(c, blk) : NULL;
        LocalVar *blv = (bs && bp0) ? scope_local(bs, bp0) : NULL;
        if (blv && is_byte_codepoint_each(name)) lv_set_type(blv, TY_INT);
        else an_bind_line_param(blv);
      }
      /* without a block, an Enumerator that reads as it is walked */
      if (blk < 0 && argc == 0) { *out = TY_ENUMERATOR; return 1; }
      { *out = TY_IO; return 1; }
    }
    /* tap runs its block and returns the handle, which codegen emits as the
       typed handle */
    if (sp_streq(name, "tap") && nt_ref(nt, id, "block") >= 0) { *out = TY_IO; return 1; }
    /* the handle's test for nil, which codegen emits as a bool */
    if (sp_streq(name, "!") && argc == 0) { *out = TY_BOOL; return 1; }
    { *out = TY_POLY; return 1; }
  }

  /* Time instance methods */
  if (recv >= 0 && rt == TY_TIME) {
    if (sp_streq(name, "-") && argc > 0) {
      TyKind at = infer_type(c, argv[0]);
      /* Time - Time is a Float duration. Time - poly is either: a Time held
         there gives the duration (#2456), a number an earlier Time, which
         only the run time tells apart. An int/float offset keeps the Time
         type via the general `-` arm below. */
      if (at == TY_TIME || comp_ty_is_timesub(c, at)) { *out = TY_FLOAT; return 1; }
      if (at == TY_POLY) { *out = TY_POLY; return 1; }
      /* an argument not typed yet (a parameter whose callers are still
         being read) may turn out poly: answering Time now pins a local
         that later holds the boxed answer */
      if (at == TY_UNKNOWN) { *out = TY_UNKNOWN; return 1; }
    }
    /* builtin-op rows (builtin_ops.c). Every row names a known Time (or
       Object) method, which the Object reopen check below never answers. */
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* the formats the runtime writes once "time" is required, iso8601 with
       its fraction digits too (xmlschema's rows answer above) */
    if (is_time_native_format(name) && (argc == 0 || is_iso8601_alias(name)) && sp_feature_enabled("time"))
      { *out = TY_STRING; return 1; }
    /* Time <=> Time is an Integer; against a non-Time operand it is nil, so
       the result is poly (#2677). */
    if (sp_streq(name, "<=>") && argc == 1)
      { *out = infer_type(c, argv[0]) == TY_TIME ? TY_INT : TY_POLY; return 1; }
    /* predicates (is_a?/kind_of?/instance_of?/between?/...) before the int
       catch-all below swallows them */
    { size_t tnl = strlen(name); if (tnl > 0 && name[tnl - 1] == '?') { *out = TY_BOOL; return 1; } }
    /* year/mon/day/hour/min/sec/wday/yday/to_i/tv_sec/tv_usec/usec/tv_nsec/nsec
       are builtin-op rows, answered above. Any other name is not Time's, and
       answering Integer for it gave a call Spinel refuses (Time#to_date
       without `require "date"`) a type a seeded return then "contradicted". */
  }
  return 0;
}

/* A Range receiver, and a .lazy pipeline over a range or an array (infer_call_inner's rules, in their order) */
static int infer_range_lazy_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* range receiver methods */
  if (recv >= 0 && rt == TY_RANGE) {
    /* a literal string range ("a".."z") yields strings, not ints */
    if (sp_streq(name, "to_a")) {
      int rn = nt_paren_single(nt, recv);
      if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
        int lo = nt_ref(nt, rn, "left"), hi = nt_ref(nt, rn, "right");
        if (lo >= 0 && hi >= 0 && infer_type(c, lo) == TY_STRING && infer_type(c, hi) == TY_STRING)
          { *out = TY_STR_ARRAY; return 1; }
      }
    }
    /* String-endpoint range accessors read/return strings, not ints (#2467) */
    {
      int rn = range_lit_node(c, recv);
      if (rn >= 0) {
        int lo = nt_ref(nt, rn, "left"), hi = nt_ref(nt, rn, "right");
        if (lo >= 0 && hi >= 0 &&
            infer_type(c, lo) == TY_STRING && infer_type(c, hi) == TY_STRING) {
          if (argc == 0 && (sp_streq(name, "begin") || sp_streq(name, "end") ||
                            sp_streq(name, "first") || sp_streq(name, "last") ||
                            sp_streq(name, "min") || sp_streq(name, "max")))
            { *out = TY_STRING; return 1; }
          if (argc == 1 && (is_endpoint_query(name)))
            { *out = TY_STR_ARRAY; return 1; }
        }
      }
    }
    if (is_to_array_alias(name)) { *out = TY_INT_ARRAY; return 1; }  /* (#2414) */
    /* a beginless literal's begin is nil, as an endless one's end is */
    if (argc == 0 && sp_streq(name, "begin")) {
      int rn = nt_paren_single(nt, recv);
      if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
        int lo = nt_ref(nt, rn, "left");
        if (lo < 0 || nt_kind(nt, lo) == NK_NilNode) { *out = TY_POLY; return 1; }
      }
    }
    if (sp_streq(name, "minmax")) { *out = TY_POLY_ARRAY; return 1; }   /* [nil, nil] when empty (#2412) */
    /* An explicit infinity and an absent bound both permit an unbounded
       walk. Only the absent bound answers nil to #end (#3670, #2413). */
    if (argc == 0 && is_range_end_value(name)) {
      if (sp_streq(name, "end")) {
        int rn = nt_paren_single(nt, recv);
        if (nt_kind(nt, rn) == NK_RangeNode) {
          int hi = nt_ref(nt, rn, "right");
          if (hi < 0 || nt_kind(nt, hi) == NK_NilNode) { *out = TY_POLY; return 1; }
          if (infer_endpoint_is_infinite(c, hi)) { *out = TY_FLOAT; return 1; }
        }
      }
      /* Widen the result of a scalar reader while retaining the Integer
         walk for counted readers and iteration. */
      if (nt_ref(nt, id, "block") < 0 && range_may_end_float(c, recv))
        { *out = TY_POLY; return 1; }
    }
    /* step { } in value position returns the receiver range (#2415) */
    if (sp_streq(name, "step") && nt_ref(nt, id, "block") >= 0) { *out = TY_RANGE; return 1; }
    if (sp_streq(name, "include?") || sp_streq(name, "member?") ||
        sp_streq(name, "cover?") || sp_streq(name, "exclude_end?") ||
        sp_streq(name, "eql?") || sp_streq(name, "==") || sp_streq(name, "!=") ||
        sp_streq(name, "overlap?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "step")) {
      /* step with a block walks the range and returns self */
      if (nt_ref(nt, id, "block") >= 0) { *out = rt; return 1; }
      /* read as itself, it is an Enumerator::ArithmeticSequence (desugar_arith_seq_step) */
      if (!face_active() && an_step_answers_aseq(c, id)) { *out = TY_ENUMERATOR; return 1; }
      /* an endless one is walked as it is read: an Enumerator (sp_range_endless_step) */
      if (argc <= 1 && range_lit_endless(c, recv)) { *out = TY_ENUMERATOR; return 1; }
      /* a Rational step yields boxed Rational/Integer values */
      if (rt == TY_RANGE && an_range_step_rat(c, id, 1)) { *out = TY_POLY_ARRAY; return 1; }
      /* a float step, or a literal range with float bounds, yields floats */
      int sfloat = argc >= 1 && infer_type(c, argv[0]) == TY_FLOAT;
      int rn = nt_paren_single(nt, recv);
      int bfloat = 0;
      if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
        int lo = nt_ref(nt, rn, "left"), hi = nt_ref(nt, rn, "right");
        bfloat = (lo >= 0 && infer_type(c, lo) == TY_FLOAT) ||
                 (hi >= 0 && infer_type(c, hi) == TY_FLOAT);
      }
      { *out = (sfloat || bfloat) ? TY_FLOAT_ARRAY : TY_INT_ARRAY; return 1; }
    }
    if (is_quantifier(name)) { *out = TY_BOOL; return 1; }
    /* an endless one cannot materialize: walked as it is read, like step */
    if (sp_streq(name, "each") && nt_ref(nt, id, "block") < 0)
      { *out = (range_each_is_external(c, id) || range_lit_endless_each(c, recv)) ? TY_ENUMERATOR : TY_INT_ARRAY; return 1; }
    if ((is_each_window(name)) &&
        argc == 1 && nt_ref(nt, id, "block") < 0) { *out = TY_ENUMERATOR; return 1; }
    if ((is_endpoint_query(name)) && argc == 1) { *out = TY_INT_ARRAY; return 1; }
    if (sp_streq(name, "sum") || sp_streq(name, "min") || sp_streq(name, "max") ||
        sp_streq(name, "first") || sp_streq(name, "last") ||
        sp_streq(name, "size") || sp_streq(name, "count") ||
        sp_streq(name, "begin") || sp_streq(name, "end"))  { *out = TY_INT; return 1; }
    if (sp_streq(name, "bsearch")) {
      /* a float-bounded range yields a float member (or nil); an int range an
         int member. The bound types are on the receiver's RangeNode. */
      int brn = nt_paren_single(nt, recv);
      /* (a local whose sole value is (1..2.5): the emitter bisects its doubles) */
      if (range_lit_float_end(c, recv) >= 0) { *out = TY_FLOAT; return 1; }
      if (brn >= 0 && nt_kind(nt, brn) == NK_RangeNode) {
        int bl = nt_ref(nt, brn, "left"), br = nt_ref(nt, brn, "right");
        /* both bounds must be real NUMERIC nodes (the float-bisection branch
           needs a finite interval; a beginless/endless bound is nil) and at
           least one float -> a float member */
        TyKind blt = bl >= 0 ? infer_type(c, bl) : TY_NIL;
        TyKind brt = br >= 0 ? infer_type(c, br) : TY_NIL;
        if ((ty_is_int_or_float(blt)) && (ty_is_int_or_float(brt)) &&
            (blt == TY_FLOAT || brt == TY_FLOAT)) { *out = TY_FLOAT; return 1; }
      }
      { *out = TY_INT; return 1; }  /* a member, or nil (nullable int) */
    }
    int block = nt_ref(nt, id, "block");
    /* finite-range Enumerable methods that materialize to an int array in
       codegen: select/reject/filter (fused loop). */
    if ((ty_iter_shape(name) == TY_ITER_SELECT || ty_iter_shape(name) == TY_ITER_REJECT) &&
        block >= 0) { *out = TY_INT_ARRAY; return 1; }
    if (block >= 0 && (ty_iter_shape(name) == TY_ITER_MAP)) { *out = infer_map_block_ty(c, id, block); return 1; }
  }

  /* A lazy chain answers Enumerator::Lazy for #class. The chain itself has no
     runtime value, so this is the one non-forcing call it can serve (#3358). */
  if (sp_streq(name, "class") && argc == 0 && recv >= 0 && chain_is_lazy_valued(c, recv))
    { *out = TY_CLASS; return 1; }
  /* `<lazy chain>.each { }` runs the block on each item the stages pass and
     answers nil (an_lazy_each_fuses); a `break` answers its value instead,
     boxed with the nil */
  if (an_lazy_each_fuses(c, id)) { *out = TY_POLY; return 1; }

  /* (range).lazy[.select/reject{blk}].first(n) / .first. The chain may be held
     in a variable (`p = src.lazy.select{}; p.first(n)`) -- resolve the alias to
     the chain node so the forced type matches emit_lazy_pipeline_expr (#2932). */
  if (is_endpoint_query(name)) {
    int lrecv = lazy_resolve_chain(c, recv);
  if (lrecv >= 0 && nt_kind(nt, lrecv) == NK_CallNode) {
    int lazy_src = -1;
    int grouped = 0;   /* a terminal-adjacent each_cons/each_slice groups the stream */
    {
      /* peel the chain terminal-first: an optional grouping stage, then the
         filtering stages, down to the blockless `lazy` (mirrors the shapes
         emit_lazy_pipeline_expr fuses) */
      int cur9 = lrecv;
      const char *rname9 = nt_str(nt, cur9, "name");
      if (rname9 && (is_each_window(rname9)) &&
          nt_ref(nt, cur9, "block") < 0) {
        grouped = 1;
        cur9 = nt_ref(nt, cur9, "receiver");
      }
      while (cur9 >= 0 && nt_kind(nt, cur9) == NK_CallNode) {
        const char *nm9 = nt_str(nt, cur9, "name");
        if (!nm9) break;
        if (sp_streq(nm9, "lazy") && nt_ref(nt, cur9, "block") < 0) {
          lazy_src = nt_ref(nt, cur9, "receiver");
          break;
        }
        if (is_select_reject(nm9)) {
          cur9 = nt_ref(nt, cur9, "receiver");
          continue;
        }
        break;
      }
    }
    (void)grouped;
    TyKind lst = lazy_src >= 0 ? infer_type(c, lazy_src) : TY_UNKNOWN;
    /* emit_lazy_pipeline_expr collects into a PolyArray; the counted form is
       that array, the bare form its first (boxed) element (#2994). */
    if (lazy_src >= 0 && (lst == TY_RANGE || lst == TY_STR_RANGE))
      { *out = (argc == 1) ? TY_POLY_ARRAY : TY_POLY; return 1; }
    /* An array-source lazy first(n) (e.g. the `arr.lazy.take(n).to_a` that the
       take->first desugar produces) materializes n boxed elements; the bare
       form is that array's first element, exactly as for a range source --
       leaving it out typed `[1,2,3].lazy.first` nil and the pipeline's value
       was discarded (#3357). */
    if (lazy_src >= 0 &&
        (ty_is_array(lst) ||
         (lst == TY_UNKNOWN &&
          nt_kind(nt, lazy_src) == NK_ArrayNode)))
      { *out = (argc == 1) ? TY_POLY_ARRAY : (argc == 0 ? TY_POLY : TY_UNKNOWN); return 1; }
  }
  }

  /* `<source>.lazy.<ops>.size` -> the propagated source size: nil if any stage
     changes the element count, Float::INFINITY for an unbounded endless source,
     else Integer. (#2485) */
  if (sp_streq(name, "size") && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      recv >= 0 && nt_kind(nt, recv) == NK_CallNode) {
    int cur = recv, lazy_src = -1, ok = 1, kill = 0, has_take = 0;
    while (cur >= 0 && nt_kind(nt, cur) == NK_CallNode) {
      const char *nm = nt_str(nt, cur, "name");
      if (!nm) { ok = 0; break; }
      if (sp_streq(nm, "lazy") && nt_ref(nt, cur, "block") < 0) { lazy_src = nt_ref(nt, cur, "receiver"); break; }
      if ((is_take_drop(nm)) && nt_ref(nt, cur, "block") < 0) {
        if (sp_streq(nm, "take")) has_take = 1;
        cur = nt_ref(nt, cur, "receiver"); continue;
      }
      if (nt_ref(nt, cur, "block") < 0) { ok = 0; break; }
      if (is_map_alias(nm)) { cur = nt_ref(nt, cur, "receiver"); continue; }
      if (sp_streq(nm, "select") || sp_streq(nm, "filter") || sp_streq(nm, "find_all") ||
          sp_streq(nm, "reject") || sp_streq(nm, "take_while") || sp_streq(nm, "drop_while") ||
          sp_streq(nm, "filter_map") || sp_streq(nm, "flat_map") || sp_streq(nm, "collect_concat")) {
        kill = 1; cur = nt_ref(nt, cur, "receiver"); continue;
      }
      ok = 0; break;
    }
    /* unwrap `(1..n)` parentheses so the endless check sees the RangeNode */
    switch (vp_one(nt, lazy_src, VPS_NONE | VP_PARENS_ONLY, &lazy_src)) {
    case VP1_NODE: break;
    case VP1_NIL: lazy_src = -1; break;
    case VP1_MANY: lazy_src = -1; break;
    }
    if (ok && lazy_src >= 0) {
      TyKind st = infer_type(c, lazy_src);
      int is_arr_lit = nt_kind(nt, lazy_src) == NK_ArrayNode;
      if (st == TY_RANGE || ty_is_array(st) || is_arr_lit) {
        if (kill) { *out = TY_POLY; return 1; }   /* nil */
        int endless = 0;
        if (st == TY_RANGE && nt_kind(nt, lazy_src) == NK_RangeNode)
          endless = lazy_endpoint_is_infinite(c, nt_ref(nt, lazy_src, "right"));
        if (endless && !has_take) { *out = TY_FLOAT; return 1; }   /* Float::INFINITY */
        /* (a Range value that may be endless: Infinity or an Integer, boxed) */
        if (st == TY_RANGE && nt_kind(nt, lazy_src) != NK_RangeNode && !has_take) { *out = TY_POLY; return 1; }
        { *out = TY_INT; return 1; }
      }
    }
  }

  /* General lazy pipeline: <int range | int array>.lazy.<map/select/reject/
     filter/take_while...>.{first(n) | take(n) | to_a | force} -> an int array. */
  if ((sp_streq(name, "first") ||
       sp_streq(name, "to_a") || sp_streq(name, "force")) &&
      recv >= 0 && nt_type(nt, recv) &&
      (nt_kind(nt, recv) == NK_CallNode ||
       (nt_kind(nt, recv) == NK_LocalVariableReadNode &&
        lazy_alias_chain(c, recv) >= 0)) &&
      nt_ref(nt, id, "block") < 0 &&
      !(sp_streq(name, "first") && argc > 1) &&
      !((is_lazy_force(name)) && argc != 0)) {
    int cur = recv, lazy_src = -1, ok = 1, saw_op = 0;
    /* the chain may be held in a variable (#3012); resolve it like the
       first/last arm above does */
    if (cur >= 0 && nt_kind(nt, cur) == NK_LocalVariableReadNode) {
      int a = lazy_alias_chain(c, cur);
      if (a >= 0) cur = a;
    }
    while (cur >= 0 && nt_kind(nt, cur) == NK_CallNode) {
      const char *nm = nt_str(nt, cur, "name");
      if (!nm) { ok = 0; break; }
      if (sp_streq(nm, "lazy") && nt_ref(nt, cur, "block") < 0) {
        int lrcv9 = nt_ref(nt, cur, "receiver");
        if (chain_is_lazy_valued(c, lrcv9)) { saw_op = 1; cur = lrcv9; continue; }
        lazy_src = lrcv9;
        break;
      }
      /* blockless counter stages fuse into the pipeline (codegen re-validates
         the single integer argument). */
      if ((is_take_drop(nm) ||
           (sp_streq(nm, "each_slice") && cur == recv) ||
           sp_streq(nm, "with_index") || sp_streq(nm, "each_with_index") ||
           sp_streq(nm, "each_cons")) &&
          nt_ref(nt, cur, "block") < 0) {
        saw_op = 1; cur = nt_ref(nt, cur, "receiver");
        if (cur >= 0 && nt_kind(nt, cur) == NK_LocalVariableReadNode) {
          int a9 = lazy_alias_chain(c, cur);
          if (a9 >= 0) cur = a9;
        }
        continue;
      }
      if (nt_ref(nt, cur, "block") < 0) { ok = 0; break; }
      if (!is_map_alias(nm) && !sp_streq(nm, "select") &&
          !sp_streq(nm, "filter") && !sp_streq(nm, "find_all") && !sp_streq(nm, "reject") && !sp_streq(nm, "take_while") &&
          !sp_streq(nm, "drop_while") &&
          !sp_streq(nm, "filter_map") && !sp_streq(nm, "flat_map") &&
          !sp_streq(nm, "collect_concat")) { ok = 0; break; }
      saw_op = 1;
      cur = nt_ref(nt, cur, "receiver");
      if (cur >= 0 && nt_kind(nt, cur) == NK_LocalVariableReadNode) {
        int a = lazy_alias_chain(c, cur);
        if (a >= 0) cur = a;
      }
    }
    /* An endless range needs no `.lazy` to be one: there is no array to
       materialize, so the pipeline over it is the only well-defined reading
       (#3840). */
    if (ok && lazy_src < 0 && saw_op) {
      int rr = nt_paren_single(nt, cur);
      if (rr >= 0 && nt_kind(nt, rr) == NK_RangeNode &&
          nt_ref(nt, rr, "right") < 0 && nt_ref(nt, rr, "left") >= 0)
        lazy_src = rr;
    }
    /* `first` needs no stage between it and the lazy source: `e.lazy.first(2)`
       is as well defined as `e.lazy.map { }.first(2)` (#3586) */
    if (ok && (saw_op || sp_streq(name, "to_a") || sp_streq(name, "force") ||
               sp_streq(name, "first")) && lazy_src >= 0) {
      TyKind st = infer_type(c, lazy_src);
      /* bare `first` unwraps to the single element, not the collected array */
      TyKind res = (sp_streq(name, "first") && argc == 0) ? TY_POLY : TY_POLY_ARRAY;
      if (st == TY_RANGE || st == TY_STR_RANGE || st == TY_INT_ARRAY || st == TY_ENUMERATOR ||
          st == TY_POLY_ARRAY || st == TY_STR_ARRAY || st == TY_FLOAT_ARRAY) { *out = res; return 1; }
      /* a source only known at run time streams as an Enumerator over it
         (sp_poly_lazy_src), unless the program defines a lazy of its own */
      if (st == TY_POLY && !an_user_recv_defines_method(c, "lazy")) { *out = res; return 1; }
      /* an empty array literal has no element type and so types UNKNOWN, but
         the pipeline over it is still well defined -- it yields [] (#2996) */
      if (st == TY_UNKNOWN &&
          nt_kind(nt, lazy_src) == NK_ArrayNode) { *out = res; return 1; }
    }
  }
  return 0;
}

/* A String receiver (infer_call_inner's rules, in their order) */
static int infer_string_recv_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* string receiver methods */
  if (recv >= 0 && rt == TY_STRING) {
    /* promote mode: a String#to_i, #hex or #oct past sp_int is a Bignum
       (sp_str_to_i_promote). It reads the mode, so it sits ahead of the rows. */
    if (g_promote_mode && str_int_promotes(name, argc)) { *out = TY_POLY; return 1; }
    /* ...and so is #to_r past sp_int a big Rational (sp_str_to_r_v) */
    if (g_promote_mode && sp_streq(name, "to_r") && argc == 0) { *out = TY_POLY; return 1; }
    /* builtin-op rows (builtin_ops.c): the calls typed by name, arity, block
       form and, for the rows that guard it, the argument's kind (casecmp's
       and lines' separator) */
    {
      const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
      /* (a row whose answer is an operand's kind, `[]=`'s right-hand
         object, works it out from the arguments: an_bop_result) */
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* casecmp/casecmp? with an argument the rows' guards do not hold (a
       boxed one, a String or an untyped one are theirs): CRuby answers nil
       rather than raising for a statically non-string one, so the call types
       nil (the emitter drops the comparison and evaluates the argument for
       effect). */
    if ((is_casecmp_family(name)) && argc == 1) {
      TyKind at0 = infer_type(c, argv[0]);
      /* an operand that answers #to_str is converted and compared
         (rb_check_string_type). The call is typed POLY, not the Integer or
         boolean a String operand gives, because the conversion can still
         answer nothing: a #to_str answering nil is CRuby's nil casecmp. The
         emitter takes the same shape test, so both agree. */
      if (ty_is_object(at0) && class_has_to_str_shape(c, id, argv[0], ty_object_class(at0)))
        { *out = TY_POLY; return 1; }
      /* a String subclass instance is compared as the String it is */
      if (ty_is_object(at0) && comp_ary_is_str(c, ty_object_class(at0))) { *out = TY_POLY; return 1; }
      { *out = TY_NIL; return 1; }
    }
    if (sp_streq(name, "unpack1") && (argc == 1 || argc == 2)) { *out = an_unpack1_lit_type(nt, argv[0]); return 1; }
    if (sp_streq(name, "unpack") && nt_ref(nt, id, "block") < 0 && (argc == 1 || argc == 2))
      { *out = argc == 1 ? an_unpack_lit_type(nt, argv[0]) : TY_POLY_ARRAY; return 1; }
    /* byteindex/byterindex over a String or Regexp needle -> byte offset or
       nil. A poly needle too: str_arms_poly_pattern dispatches it to the same
       String and Regexp arms, so the call answers the same oint. */
    if ((sp_streq(name, "byteindex") || sp_streq(name, "byterindex")) &&
        (argc == 1 || argc == 2) &&
        (comp_ntype(c, argv[0]) == TY_STRING || comp_ntype(c, argv[0]) == TY_REGEX || comp_ntype(c, argv[0]) == TY_POLY))
      { *out = TY_INT; return 1; }
    if (sp_streq(name, "each_line") && nt_ref(nt, id, "block") < 0 &&
        string_line_args(c, argc, argv))
      { *out = TY_ENUMERATOR; return 1; }
    if (sp_streq(name, "lines") && argc == 2 && infer_type(c, argv[0]) == TY_STRING &&
        nt_kind(nt, argv[1]) == NK_KeywordHashNode)
      { *out = nt_ref(nt, id, "block") >= 0 ? TY_STRING : TY_STR_ARRAY; return 1; }   /* lines(sep, chomp: true) (#3546) */
    if (sp_streq(name, "each_line")) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "lines")) { *out = nt_ref(nt, id, "block") >= 0 ? TY_STRING : TY_STR_ARRAY; return 1; }
    if (sp_streq(name, "scan") && argc == 1) {
      /* the block form iterates and returns self (the receiver string) */
      if (nt_ref(nt, id, "block") >= 0) { *out = TY_STRING; return 1; }
      /* scan with capture groups returns poly_array (array of arrays or
         strings). Whether the rows are whole matches or capture rows is a
         property of the pattern's SOURCE, and the pattern may be reached
         through a name: a constant or a local bound to a literal is exactly as
         visible as the literal, which is what an_regex_lit_src resolves (and
         what codegen's re_lit_node resolves on its side). Reading only a direct
         literal node left the two disagreeing the moment the pattern had a
         name -- a capturing constant compiled to sp_re_scan_poly under a
         str_array type (#3391). */
      const char *rsrc = an_regex_lit_src(c, argv[0]);
      if (rsrc) { *out = an_re_has_captures(rsrc) ? TY_POLY_ARRAY : TY_STR_ARRAY; return 1; }
      /* A regex whose source is not visible at all -- an interpolated literal,
         an inline `Regexp.new(s)`, a method's return -- can only be asked at
         run time whether it captures, so take the shape that answers both:
         sp_re_scan_poly pushes the whole match when the pattern has no groups
         and a captures row when it does (#3389). */
      if (infer_type(c, argv[0]) == TY_REGEX) { *out = TY_POLY_ARRAY; return 1; }
      /* so is a BOXED pattern, a Regexp or a String only at run time, as the
         poly-receiver rule already has it (sp_scan_boxed_poly) */
      if (infer_type(c, argv[0]) == TY_POLY) { *out = TY_POLY_ARRAY; return 1; }
      { *out = TY_STR_ARRAY; return 1; }
    }
    /* blockless gsub(pattern) and gsub!(pattern): an Enumerator of matches,
       for a literal or a pattern held in a value (a Regexp, a String, or
       either one boxed) */
    if ((sp_streq(name, "gsub") || sp_streq(name, "gsub!")) && argc == 1 && nt_ref(nt, id, "block") < 0 &&
        ((nt_kind(nt, argv[0]) == NK_RegularExpressionNode) ||
         infer_type(c, argv[0]) == TY_REGEX || infer_type(c, argv[0]) == TY_STRING ||
         infer_type(c, argv[0]) == TY_POLY))
      { *out = TY_ENUMERATOR; return 1; }
    if (sp_streq(name, "gsub")) { *out = TY_STRING; return 1; }
  }
  return 0;
}

/* An Integer or Float receiver, and a numeric step (infer_call_inner's rules, in their order) */
static int infer_int_float_recv_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* numeric.step(...) without a block materializes the sequence as an array */
  /* a Float's step with a block answers the receiver, as an Integer's does
     (the rule below is inside the Integer arm); it read as nothing, and the
     value printed nil (#4763) */
  if (recv >= 0 && rt == TY_FLOAT && sp_streq(name, "step") && nt_ref(nt, id, "block") >= 0) { *out = TY_FLOAT; return 1; }
  if (recv >= 0 && rt == TY_BIGINT && sp_streq(name, "step") && nt_ref(nt, id, "block") >= 0) { *out = TY_BIGINT; return 1; }   /* #4779 */
  if (recv >= 0 && ty_is_numeric(rt) && sp_streq(name, "step") && nt_ref(nt, id, "block") < 0) {
    /* read as itself, it is an Enumerator::ArithmeticSequence (desugar_arith_seq_step) */
    if (!face_active() && an_step_answers_aseq(c, id)) { *out = TY_ENUMERATOR; return 1; }
    int sc; const int *sv = nt_call_args(nt, id, &sc);
    int isf = (rt == TY_FLOAT) || (sc >= 1 && infer_type(c, sv[0]) == TY_FLOAT) ||
              (sc >= 2 && infer_type(c, sv[1]) == TY_FLOAT);
    /* a Bignum limit or step walks the sequence boxed (#3006) */
    for (int sk = 0; sk < sc; sk++)
      if (infer_type(c, sv[sk]) == TY_BIGINT) { *out = TY_POLY_ARRAY; return 1; }
    /* and so does an Integer's Rational limit or step */
    if (rt == TY_INT && an_int_step_boxed(c, id, 1)) { *out = TY_POLY_ARRAY; return 1; }
    if ((ty_is_int_or_float(rt)) && (sc == 0 || nt_kind(nt, sv[0]) == NK_NilNode)) { *out = TY_ENUMERATOR; return 1; }
    if (rt == TY_INT && !isf && infer_type(c, sv[0]) == TY_POLY) { *out = TY_ENUMERATOR; return 1; }
    { *out = isf ? TY_FLOAT_ARRAY : TY_INT_ARRAY; return 1; }
  }
  /* integer receiver methods */
  if (recv >= 0 && rt == TY_INT) {
    /* round, ceil, floor and truncate with a digit count that may be
       negative round to a multiple of a power of ten, which may pass the
       word (1.ceil(-20) is 10**20): a boxed value, an Integer or a Bignum
       (sp_int_round_digits_v). A count that is a literal 0 or more answers
       the receiver. */
    if (is_round_family(name) && argc == 1 && nt_argv_kwh(nt, argv, argc) < 0 &&
        !(nt_kind(nt, argv[0]) == NK_IntegerNode && nt_int(nt, argv[0], "value", 0) >= 0))
      { *out = TY_POLY; return 1; }
    /* pow(exp, mod) with a Bignum modulus stays in bigint; lcm with a Bignum
       argument is at least that large (#3006) */
    if (sp_streq(name, "pow") && argc == 2 && infer_type(c, argv[1]) == TY_BIGINT)
      { *out = TY_BIGINT; return 1; }
    /* pow by a Rational answers what the Rational makes it: a Rational for
       a whole exponent (4.pow(2r) is (16/1)), a Float otherwise
       (9.pow(1/2r) is 3.0), as sp_poly_pow resolves it (#pow_spec) */
    if (sp_streq(name, "pow") && argc == 1 && infer_type(c, argv[0]) == TY_RATIONAL)
      { *out = TY_POLY; return 1; }
    if (sp_streq(name, "lcm") && argc == 1 && infer_type(c, argv[0]) == TY_BIGINT)
      { *out = TY_BIGINT; return 1; }
    /* div by a Float floors the real quotient into an Integer, which promote
       lets be a Bignum (sp_float_div_v), as Float#div below (#4688) */
    if (g_promote_mode && is_div_name(name) && argc == 1 && infer_type(c, argv[0]) == TY_FLOAT)
      { *out = TY_POLY; return 1; }
    /* and by a divisor known only at run time, whose exact floor (a
       Rational's) can pass the word too */
    if (g_promote_mode && is_div_name(name) && argc == 1 && infer_type(c, argv[0]) == TY_POLY)
      { *out = TY_POLY; return 1; }
    /* divmod and modulo by a divisor known only at run time answer what its
       kind makes them, as `%` does: a Rational's modulo is a Rational and a
       Float's a Float, which an Integer slot cannot hold */
    if (argc == 1 && infer_type(c, argv[0]) == TY_POLY) {
      if (is_divmod_name(name)) { *out = TY_POLY_ARRAY; return 1; }
      if (is_modulo_name(name)) { *out = TY_POLY; return 1; }
    }
    /* --int-overflow=promote: succ / next / pred and abs / magnitude leave
       the word at its bounds (2**63 - 1 + 1, |-2**63|): a receiver that is
       not a known constant inside them promotes (the boxed helpers), as
       `+ 1` and `0 - x` do */
    if (g_promote_mode && argc == 0 && (sp_streq(name, "succ") || sp_streq(name, "next") ||
                                        sp_streq(name, "pred") || sp_streq(name, "abs") ||
                                        sp_streq(name, "magnitude"))) {
      long long pr;
      int exact = infer_const_int_node(nt, recv, &pr) &&
                  ((sp_streq(name, "pred") || sp_streq(name, "abs") || sp_streq(name, "magnitude"))
                     ? pr != (long long)INTPTR_MIN : pr != (long long)INTPTR_MAX);
      if (!exact) { *out = TY_POLY; return 1; }
    }
    /* --int-overflow=promote: -2**63.divmod(-1) is [2**63, 0], past the
       word, so a divmod whose divisor is not a constant other than -1 is
       the boxed pair (sp_poly_divmod promotes its quotient) */
    if (g_promote_mode && sp_streq(name, "divmod") && argc == 1 && infer_type(c, argv[0]) == TY_INT) {
      long long pb;
      if (!(infer_const_int_node(nt, argv[0], &pb) && pb != -1)) { *out = TY_POLY_ARRAY; return 1; }
    }
    /* and -x, x.abs2 and x.div(-1), as `0 - x`, `x * x` and `x / -1` do */
    if (g_promote_mode && argc == 0 && (sp_streq(name, "-@") || sp_streq(name, "abs2"))) {
      long long pr, sq;
      int exact = infer_const_int_node(nt, recv, &pr) &&
                  (sp_streq(name, "-@") ? pr != (long long)INTPTR_MIN
                                        : !__builtin_mul_overflow(pr, pr, &sq) && !infer_int_past_word(sq));
      if (!exact) { *out = TY_POLY; return 1; }
    }
    if (g_promote_mode && is_div_name(name) && argc == 1 && infer_type(c, argv[0]) == TY_INT) {
      long long pa, pb;
      if (!(infer_const_int_node(nt, argv[0], &pb) &&
            (pb != -1 || (infer_const_int_node(nt, recv, &pa) && pa != (long long)INTPTR_MIN))))
        { *out = TY_POLY; return 1; }
    }
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* pow(n) is `**`: the Integer power rule answers a Rational, a boxed
       value or the Bignum where the plain Integer does not hold */
    if (is_pow_name(name) && argc == 1) {
      TyKind et = infer_type(c, argv[0]);
      if (et == TY_FLOAT) { *out = TY_FLOAT; return 1; }
      if (et == TY_INT || (g_promote_mode && et == TY_POLY)) {
        TyKind pt = infer_int_pow_type(c, id, recv, argv[0]);
        if (pt != TY_UNKNOWN) { *out = pt; return 1; }
      }
    }
    if (is_pow_name(name) && argc >= 1) { *out = TY_INT; return 1; }
    /* clamp keeps the applied operand's class: a Float bound can be returned, so
       the mixed int-receiver/float-bound form is poly; pure-int stays Integer. */
    if (sp_streq(name, "clamp")) {
      if (argc == 2) {
        TyKind b0 = infer_type(c, argv[0]), b1 = infer_type(c, argv[1]);
        if (b0 == TY_FLOAT || b1 == TY_FLOAT || b0 == TY_POLY || b1 == TY_POLY) { *out = TY_POLY; return 1; }
      }
      { *out = TY_INT; return 1; }
    }
    if (sp_streq(name, "coerce") && argc == 1) {
      TyKind a0 = infer_type(c, argv[0]);
      if (a0 == TY_BIGINT) { *out = TY_POLY_ARRAY; return 1; }   /* [big, big] boxed pair (#2419) */
      if (a0 == TY_FLOAT || a0 == TY_RATIONAL || a0 == TY_COMPLEX) { *out = TY_FLOAT_ARRAY; return 1; }
      /* Only a NUMBER coerces. Typing anything else as the int pair put the
         argument straight into an sp_int slot, so a String stopped the C build
         and a nil answered a coerced 0 where CRuby raises (#4011). The boxed
         pair carries whatever the runtime decides, including the raise. */
      if (a0 == TY_POLY) { *out = TY_POLY_ARRAY; return 1; }   /* the tag decides at run time */
      /* everything else is the Float() pair (and its errors) */
      if (a0 != TY_INT && a0 != TY_UNKNOWN) { *out = TY_FLOAT_ARRAY; return 1; }
      { *out = TY_INT_ARRAY; return 1; }
    }
  }
  /* float receiver methods */
  if (recv >= 0 && rt == TY_FLOAT) {
    /* --int-overflow=promote: to_r may be a Bignum's Rational (sp_float_to_r_v) */
    if (g_promote_mode && sp_streq(name, "to_r") && argc == 0 && !nullable_int_value(c, recv)) { *out = TY_POLY; return 1; }
    /* ...and so may its denominator (sp_float_denominator_v) */
    if (g_promote_mode && sp_streq(name, "denominator") && argc == 0) { *out = TY_POLY; return 1; }
    /* promote mode promises that an integer result too wide for a machine
       word widens instead of failing, and a Float conversion asks the same
       question: (2.0**70).floor is a Bignum in CRuby, where raise mode
       answers RangeError (#4688). Only the forms whose result IS an Integer
       widen; `round(2)` stays a Float, and raise/wrap keep their sp_int so
       no hot loop boxes for this. */
    if (g_promote_mode) {
      /* A trailing `half:` keyword only picks the tie-break mode, and the arm
         that serves it answers the same Integer, so the same widening
         applies: `f.round(half: :even)` cannot be the one form that fails
         where `f.round` promotes. It is peeled off the positional count.
         floor / ceil / truncate reject a keyword outright and keep the arm
         that raises, so they stay where they were. */
      int pv_kw = nt_argv_kwh(nt, argv, argc) >= 0;
      int pv_round_kw = pv_kw && sp_streq(name, "round");
      if (!pv_kw || pv_round_kw) {
        int pv_argc = argc - (pv_round_kw ? 1 : 0);
        if ((is_to_integer(name)) && argc == 0) { *out = TY_POLY; return 1; }
        /* No argument or a literal digit count <= 0: an Integer, exact past
           the word (a negative count rounds the Float's Bignum,
           sp_float_round_digits_v), so 0.1.ceil(-20) is 10**20. */
        /* Float#div is (self / other).floor, the same Integer */
        if (is_div_name(name) && pv_argc == 1) { *out = TY_POLY; return 1; }
        if (is_round_family(name)) {
          if (pv_argc == 0) { *out = TY_POLY; return 1; }
          if (pv_argc == 1) {
            NodeKind pv_ak = nt_kind(nt, argv[0]);
            if (pv_ak == NK_IntegerNode &&
                nt_int(nt, argv[0], "value", 0) <= 0) { *out = TY_POLY; return 1; }
          }
        }
      }
    }
    /* Float <=> Rational: compare via the rational's float value (#2596) */
    if (sp_streq(name, "<=>") && argc == 1 && comp_ntype(c, argv[0]) == TY_RATIONAL) { *out = TY_INT; return 1; }
    /* Float#fdiv(Complex) is self / c, a Complex */
    if (is_fdiv_name(name) && argc == 1 && comp_ntype(c, argv[0]) == TY_COMPLEX) { *out = TY_COMPLEX; return 1; }
    if (is_fdiv_name(name) && argc == 1) { *out = TY_FLOAT; return 1; }
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    /* clamp with float bounds returns a float (matches codegen in codegen_call.c);
       a mixed/int bound can return the Integer bound, so leave that poly. */
    if (sp_streq(name, "clamp") && argc == 2 &&
        infer_type(c, argv[0]) == TY_FLOAT && infer_type(c, argv[1]) == TY_FLOAT)
      { *out = TY_FLOAT; return 1; }
    if (is_round_family(name)) {
      /* CRuby chooses the return class from the runtime ndigits value: Integer
         when ndigits <= 0, Float when ndigits > 0. With a literal ndigits we
         match it exactly. A NON-literal ndigits can't be classified statically,
         so the result stays Float and the value is still computed exactly (x
         rounded to n places); only #class differs from CRuby when n turns out
         <= 0 -- the documented residual divergence (docs/float-rounding.md). */
      /* a trailing `half:` keyword only picks the tie-break mode; peel it
         off the positional count for the class choice */
      int fr_argc = argc;
      if (nt_argv_kwh(nt, argv, fr_argc) >= 0)
        fr_argc--;
      if (fr_argc == 1) {
        NodeKind ak = nt_kind(nt, argv[0]);
        /* Non-literal ndigits: the class (Integer when <= 0, Float when > 0) is
           only known at runtime, so the result is a boxed poly chosen there. */
        if (ak != NK_IntegerNode) { *out = TY_POLY; return 1; }
        { *out = nt_int(nt, argv[0], "value", 0) > 0 ? TY_FLOAT : TY_INT; return 1; }
      }
      { *out = TY_INT; return 1; }  /* no arg -> self truncated to Integer */
    }
  }
  return 0;
}

/* An arithmetic, comparison, equality or bit operator by its operands' kinds, and a Bignum receiver (infer_call_inner's rules, in their order) */
static int infer_operator_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0, TyKind *out) {
  if (recv >= 0 && argc == 1 && is_arith_op(name)) {
    if (rt == TY_STRING) {
      if (sp_streq(name, "%")) { *out = TY_STRING; return 1; }  /* sprintf (array or single value) */
      if (is_add_or_mul(name)) {
        /* `str + x` / `str * n` always yield a String; a poly operand (which
           holds a string at runtime) is coerced via sp_poly_to_s in codegen. */
        { *out = TY_STRING; return 1; }
      }
      { *out = TY_UNKNOWN; return 1; }
    }
    /* Array repetition accepts Integer and Float counts; String joins. */
    if (sp_streq(name, "*") && (ty_is_array(rt) || rt == TY_POLY_ARRAY) && (ty_is_int_or_float(a0) || a0 == TY_BIGINT)) { *out = rt; return 1; }
    if (sp_streq(name, "*") && (ty_is_array(rt) || rt == TY_POLY_ARRAY) && a0 == TY_STRING) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "*") && (ty_is_array(rt) || rt == TY_POLY_ARRAY) && ty_is_object(a0)) {
      int smi = cplan_implied_target(c, id, argv[0], ty_object_class(a0), "to_str", 0, NULL);
      *out = smi >= 0 && c->scopes[smi].nrequired == 0 ? TY_STRING : rt;
      return 1;
    }
    if (ty_is_numeric(rt) && ty_is_numeric(a0)) {
      if (rt == TY_FLOAT || a0 == TY_FLOAT) { *out = TY_FLOAT; return 1; }
      if (rt == TY_BIGINT || a0 == TY_BIGINT) { *out = TY_BIGINT; return 1; }
      /* --int-overflow=promote: an int `+`, `-` or `*` whose operands are
         not both known constants can escape the word at run time and
         promote to a Bignum (codegen lowers it to sp_poly_add / sub / mul),
         the `<<` and `**` rule. Promotion is otherwise decided per SLOT,
         and a value that never passes through one -- a block parameter, an
         element read, a size -- was typed sp_int at the expression and took
         the raising int helper in the mode whose contract is to promote
         (#4681). `%` cannot leave the word; `/` and `div` only at
         -2**63 / -1, which the rule below keys on. */
      if (g_promote_mode && rt == TY_INT && a0 == TY_INT &&
          (is_add_sub_mul(name) || sp_streq(name, "/") || sp_streq(name, "div"))) {
        long long pa, pb;
        /* a quotient leaves the word only at -2**63 / -1: a divisor the
           program wrote as any other constant keeps the quotient an sp_int */
        if ((sp_streq(name, "/") || sp_streq(name, "div")) &&
            infer_const_int_node(nt, argv[0], &pb) && pb != -1) { *out = TY_INT; return 1; }
        if (!(infer_const_int_node(nt, recv, &pa) && infer_const_int_node(nt, argv[0], &pb)))
          { *out = TY_POLY; return 1; }
        if (sp_streq(name, "/") || sp_streq(name, "div")) {
          if (pb == -1 && pa == (long long)INTPTR_MIN) { *out = TY_POLY; return 1; }
          *out = TY_INT; return 1;
        }
        /* Two constants escape the word too when their result does: `max + 1`
           was typed sp_int and took the raising helper (#4968). Judged in
           the target's word, which a 32-bit target's sp_int is. */
        long long ir;
        if (infer_int_past_word(pa) || infer_int_past_word(pb)) { *out = TY_POLY; return 1; }
        int ovf = sp_streq(name, "+") ? __builtin_add_overflow(pa, pb, &ir)
                : sp_streq(name, "-") ? __builtin_sub_overflow(pa, pb, &ir)
                : __builtin_mul_overflow(pa, pb, &ir);
        if (ovf || infer_int_past_word(ir)) { *out = TY_POLY; return 1; }
      }
      { *out = TY_INT; return 1; }
    }
    /* numeric receiver <op> a coercing user object: the result is what the
       object's own <op> returns (coerce yields a pair of that class). */
    if ((rt == TY_INT || rt == TY_FLOAT || rt == TY_RATIONAL || rt == TY_BIGINT) &&
        ty_is_object(a0)) {
      int acls = ty_object_class(a0);
      if (cplan_implied_target(c, id, argv[0], acls, "coerce", 0, NULL) >= 0) {
        int op_mi = call_target(c, id, acls, name, 0, NULL);
        /* Only when the pair is of the object's own class does its operator
           decide the type. The documented plain-number idiom never reaches
           that method -- the pair's receiver is a Float -- so taking the
           method's return there answered one operator from the class and
           another from the pair. */
        if (op_mi >= 0 && !class_has_coerce_shape(c, id, argv[0], acls))
          { *out = (TyKind)c->scopes[op_mi].ret; return 1; }
        /* The standard idiom answers a pair of plain NUMBERS and defines no
           operator of its own, so the result is whatever the pair computes --
           known only at run time. Left UNKNOWN, the expression emitted a nil
           and `5 + obj` answered nil instead of the coerced sum. The emittable
           test is the one emit_numeric_coerce_call makes, so a #coerce this TU
           cannot call keeps the type it had rather than promising a pair that
           never gets computed. */
        { *out = TY_POLY; return 1; }
      }
      /* ...and an object with no #coerce cannot be coerced: CRuby raises
         TypeError, which codegen raises as an expression of the number's
         type, as for a String or nil operand below (#2471, #3645). Left
         UNKNOWN, a ternary's other arm alone typed the ternary while the
         operation emitted a box (`c ? 1 : 1 + obj` did not compile). */
      else if (rt == TY_INT || rt == TY_BIGINT) { *out = TY_INT; return 1; }
      else if (rt == TY_FLOAT) { *out = TY_FLOAT; return 1; }
    }
    /* a poly operand makes the +,-,*,/ result poly: codegen lowers these to
       sp_poly_<op>, which returns a (boxed) poly, so the static type must agree. */
    if ((rt == TY_POLY || a0 == TY_POLY) &&
        (is_basic_arith(name) ||
         /* every operator codegen lowers the same way. Left out, `>>` took the
            user return from the poly-dispatch union while the emission still
            produced an sp_RbVal, and the two met at the assignment (#3502). */
         sp_streq(name, "%") || sp_streq(name, "**") ||
         sp_streq(name, "<<") || sp_streq(name, ">>") ||
         sp_streq(name, "&") || sp_streq(name, "|") || sp_streq(name, "^")))
      { *out = TY_POLY; return 1; }
    /* An Integer/Bignum arith op with a non-coercible (String/Symbol/nil/bool/
       Array/Hash/Range) argument raises TypeError at run time; type the raising
       expression as int so any value position (p, assignment) can emit it -- the
       codegen raise-expr is int-typed too (#2471). */
    if ((rt == TY_INT || rt == TY_BIGINT) &&
        (a0 == TY_STRING || a0 == TY_SYMBOL || a0 == TY_NIL || a0 == TY_BOOL ||
         ty_is_array(a0) || ty_is_hash(a0) || a0 == TY_RANGE))
      { *out = TY_INT; return 1; }
    /* The same rule on the Float side (codegen_call.c's own "coercion rule
       on the Float side", #3645, already emits this raise as `(sp_float)0`)
       -- missing here, this expression stayed TY_UNKNOWN, which poisoned the
       return type of any GENERIC method whose only live branch for a given
       call-site clone was this one (a Ruby-defined Integer#fdiv's `self.to_f
       / other` in the branch that only Integer/Float ever actually reach:
       the SAME expression, unreachable for an Array-typed `other` at THAT
       clone, still has to type as something other than UNKNOWN or the whole
       method compiled as void and every caller's `_t = fdiv(...)` failed to
       compile with "void value not ignored", found migrating fdiv there). */
    if (rt == TY_FLOAT &&
        (a0 == TY_STRING || a0 == TY_SYMBOL || a0 == TY_NIL || a0 == TY_BOOL ||
         ty_is_array(a0) || ty_is_hash(a0) || a0 == TY_RANGE))
      { *out = TY_FLOAT; return 1; }
    { *out = TY_UNKNOWN; return 1; }
  }
  if (recv >= 0 && argc == 1 && sp_streq(name, "<=>")) {
    /* a boxed receiver may reach a program <=> answering a Bignum, which an
       Integer slot cannot hold */
    if (rt == TY_POLY && an_some_cmp_answers_bigint(c)) { *out = an_planned_call_ret(c, id, TY_POLY); return 1; }
    *out = an_planned_call_ret(c, id, TY_INT); return 1;
  }
  if (recv >= 0 && argc == 1 && is_cmp_op(name)) {
    /* The comparison is Boolean even when the plan routes it through a
       user method returning the ordering value. Keep that target too. */
    if (g_plan_check && !an_builtin_only && !an_pure_reads && id != an_pinned_node &&
        ty_is_object(rt)) {
      const CallPlan p = cplan_user_fresh(c, id);
      if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
    }
    *out = TY_BOOL; return 1;
  }
  if (argc == 1 && is_eq_op(name)) { *out = TY_BOOL; return 1; }

  /* integer bitwise operators */
  if (recv >= 0 && argc == 1 && rt == TY_INT &&
      is_int_bit_op(name)) {
    /* --int-overflow=promote: an int `<<` whose operands are not both known
       constants can escape the word at run time and promote to a Bignum
       (codegen lowers it to sp_poly_shl), so the value is boxed. A
       const-const pair is exact -- an overflowing one answered TY_BIGINT
       above (the infer_int_shl_overflows arm), the rest fit an int. `>>`
       cannot overflow and keeps its int in every mode. */
    if (g_promote_mode && sp_streq(name, "<<")) {
      long long shb, sha;
      if (!(infer_const_int_node(nt, recv, &shb) &&
            infer_const_int_node(nt, argv[0], &sha)))
        { *out = TY_POLY; return 1; }
    }
    /* ...and a `>>` whose count is not a known non-negative constant: a
       negative count shifts left (`1 >> -64` is 2**64) */
    if (g_promote_mode && sp_streq(name, ">>")) {
      long long sha;
      if (!infer_const_int_node(nt, argv[0], &sha) || sha < 0)
        { *out = TY_POLY; return 1; }
    }
    /* `&`, `|` and `^` with an operand that may be a Bignum answer what the
       pair makes, a Bignum too (`-1 ^ a`, a read out of a boxed Array):
       typed an Integer, the answer kept the low 64 bits */
    if (sp_streq(name, "&") || sp_streq(name, "|") || sp_streq(name, "^")) {
      TyKind at = infer_type(c, argv[0]);
      if (at == TY_BIGINT) { *out = TY_BIGINT; return 1; }
      if (at == TY_POLY) { *out = TY_POLY; return 1; }
    }
    { *out = TY_INT; return 1; }
  }
  /* bigint bitwise ops keep arbitrary precision (a `<<` widening that overflows
     int is exactly why the receiver was promoted to bigint; and `bignum & MASK`
     can still exceed int64, e.g. 0x9e37…c16 & ((1<<64)-1)). */
  if (recv >= 0 && argc == 1 && rt == TY_BIGINT &&
      is_int_bit_op(name))
    { *out = TY_BIGINT; return 1; }
  /* Integer#bit_length on a Bignum answers an int (the bit count fits int64). */
  if (recv >= 0 && argc == 0 && rt == TY_BIGINT && sp_streq(name, "bit_length"))
    { *out = TY_INT; return 1; }
  if (recv >= 0 && rt == TY_BIGINT) {
    if ((sp_streq(name, "even?") || sp_streq(name, "odd?")) && argc == 0) { *out = TY_BOOL; return 1; }
    /* chr raises: no Bignum is a character (emit_call_bigint_arms) */
    if (sp_streq(name, "chr") && argc <= 1) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "abs") && argc == 0) { *out = TY_BIGINT; return 1; }
    /* coerce pairs the operand with self; clamp stays in bigint (#3129) */
    if (sp_streq(name, "coerce") && argc == 1) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "clamp") && argc == 2) { *out = TY_BIGINT; return 1; }
    if ((sp_streq(name, "magnitude") || sp_streq(name, "abs2")) && argc == 0) { *out = TY_BIGINT; return 1; }  /* (#2418/#2424) */
    /* Bignum#downto/#upto with no block: its Enumerator over the Bignums,
       laid out ahead, or the poly array of them (#2305) where the call on
       it answers the same over that (an_int_step_range_chain) */
    if ((is_bounded_int_step(name)) && argc == 1 &&
        nt_ref(nt, id, "block") < 0) { *out = an_int_step_range_chain(c, id) ? TY_POLY_ARRAY : TY_ENUMERATOR; return 1; }
    if (sp_streq(name, "to_s") && argc == 1) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "digits") && argc <= 1) { *out = TY_INT_ARRAY; return 1; }   /* face-table fallback only, see codegen_call.c */
    /* #2318 / #2319: query + reflection on a Bignum */
    if ((sp_streq(name, "zero?") || sp_streq(name, "positive?") ||
         sp_streq(name, "negative?") || sp_streq(name, "integer?")) && argc == 0) { *out = TY_BOOL; return 1; }
    /* to_i / to_int is self (the full Bignum, not a truncated int); succ/pred
       stay Bignum */
    if ((sp_streq(name, "to_i") || sp_streq(name, "to_int") || sp_streq(name, "succ") ||
         sp_streq(name, "next") || sp_streq(name, "pred")) && argc == 0) { *out = TY_BIGINT; return 1; }
    if (sp_streq(name, "class") && argc == 0) { *out = TY_CLASS; return 1; }
    if (is_round_family(name) &&
        (argc == 0 || argc == 1)) { *out = TY_BIGINT; return 1; }  /* #2303 */
    /* Integer/Float/bool-returning Bignum methods that need no Rational (#2469).
       to_r/rationalize/quo would need a bigint-backed Rational and stay
       unsupported. */
    if (sp_streq(name, "~") && argc == 0) { *out = TY_BIGINT; return 1; }
    if ((sp_streq(name, "numerator") || sp_streq(name, "ord")) && argc == 0) { *out = TY_BIGINT; return 1; }
    if ((sp_streq(name, "denominator") || sp_streq(name, "size")) && argc == 0) { *out = TY_INT; return 1; }
    if (sp_streq(name, "nonzero?") && argc == 0) { *out = TY_POLY; return 1; }   /* self or nil */
    if (is_fdiv_name(name) && argc == 1) { *out = TY_FLOAT; return 1; }
    if (sp_streq(name, "pow") && argc == 1) { *out = TY_BIGINT; return 1; }
    /* A Float operand divides in floats, as CRuby converts the Bignum to its
       nearest double: modulo and remainder answer a Float, and div the
       Integer floor of the Float quotient, which may or may not fit a word */
    if ((is_remainder_family(name)) &&
        argc == 1 && infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_FLOAT; return 1; }
    if (sp_streq(name, "div") && argc == 1 && infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_POLY; return 1; }
    /* modulo by a divisor known only at run time answers what its kind
       makes it, as `%` does (a Rational's is a Rational) */
    if (is_modulo_name(name) && argc == 1 && infer_type(c, argv[0]) == TY_POLY)
      { *out = TY_POLY; return 1; }
    /* modulo/%/remainder/modular-pow stay Bignum; divmod is a [q, r] pair;
       #[] is a single bit (0/1) (#2594) */
    if ((is_remainder_family(name)) &&
        argc == 1) { *out = TY_BIGINT; return 1; }
    if (sp_streq(name, "pow") && argc == 2) { *out = TY_BIGINT; return 1; }
    if (sp_streq(name, "divmod") && argc == 1) { *out = TY_POLY_ARRAY; return 1; }
    /* #[] is a single bit, a bit-slice (Range or start,len) -- all narrowed to
       int here (a very wide slice truncates, like the int-receiver arm) (#3156) */
    if (sp_streq(name, "[]") && (argc == 1 || argc == 2)) { *out = TY_INT; return 1; }
    if ((sp_streq(name, "div") || sp_streq(name, "gcd") || sp_streq(name, "lcm") ||
         sp_streq(name, "ceildiv")) && argc == 1) { *out = TY_BIGINT; return 1; }
    if (is_bits_query(name) &&
        argc == 1) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "gcdlcm") && argc == 1) { *out = TY_POLY_ARRAY; return 1; }
    /* to_r/rationalize/quo on a Bignum produce a boxed big Rational (#2469) */
    if ((is_to_rational(name)) && argc == 0) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "quo") && argc == 1) { *out = TY_POLY; return 1; }
  }
  /* poly recv bitwise op / `>>`: the runtime keeps a bignum operand in bignum
     space (a positive value past 2^63 must not truncate to a negative int), so
     the result is boxed like the receiver was (#3371). */
  if (recv >= 0 && argc == 1 && rt == TY_POLY &&
      (sp_streq(name, ">>") || sp_streq(name, "&") || sp_streq(name, "|") || sp_streq(name, "^")))
    { *out = TY_POLY; return 1; }
  /* poly recv `<<` is ambiguous (Integer#<< shift vs Array#push append); the
     runtime sp_poly_shl dispatches on the tag and returns a boxed result either
     way, so the static type is poly. A downstream bitwise op coerces it back to
     int, and an append keeps its (boxed) array -- both stay consistent. */
  if (recv >= 0 && argc == 1 && rt == TY_POLY && sp_streq(name, "<<"))
    { *out = TY_POLY; return 1; }
  /* boolean &/|/^ */
  if (recv >= 0 && argc == 1 && rt == TY_BOOL &&
      is_bit_op(name))
    { *out = TY_BOOL; return 1; }
  return 0;
}
/* The `class << self` accessor names of every class, and every alias name,
   kept while the class tables hold still: a boxed receiver's call asks of
   any class, and resolving the name's aliases in every class per call grew
   with the classes times the calls. */
static ANameHash g_sga_names, g_sga_aliases;
/* ... and the names already asked, with their answers by entry: the walk
   past the sets resolved the name's alias in every class and asked each
   whether it is a builtin's reopening, per call, and on a Rails program
   (1,299 classes) that was 9% of a window late in the fixpoint. The answer
   reads the accessor and alias lists, the chain (the aliases hop up it) and
   the required features (a socket class is a builtin once socket is
   loaded), so the sets and the answers go with any of them. */
static ANameHash g_sga_asked;
static signed char *g_sga_ans; static int g_sga_ans_cap;
/* ... and codegen's any-count ask (cls_value_sg_accessor_any), which the analysis makes per boxed call too */
static ANameHash g_sga_any_asked;
static signed char *g_sga_any_ans; static int g_sga_any_ans_cap;
static const Compiler *g_sga_c; static const NodeTable *g_sga_nt;   /* the asked names are its strings */
static unsigned g_sga_gen, g_sga_shape;
static int g_sga_nclasses = -1, g_sga_feats = -1;
static void sga_index(Compiler *c) {
  int nfeats = sp_features_required_count();
  if (g_sga_c == c && g_sga_nt == c->nt && g_sga_gen == comp_table_gen &&
      g_sga_nclasses == c->nclasses && g_sga_shape == comp_class_shape_gen() &&
      g_sga_feats == nfeats) return;
  anh_free(&g_sga_names); memset(&g_sga_names, 0, sizeof g_sga_names);
  anh_free(&g_sga_aliases); memset(&g_sga_aliases, 0, sizeof g_sga_aliases);
  anh_free(&g_sga_asked); memset(&g_sga_asked, 0, sizeof g_sga_asked);
  anh_free(&g_sga_any_asked); memset(&g_sga_any_asked, 0, sizeof g_sga_any_asked);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int j = 0; j < ci->nsg_readers; j++) if (!anh_has(&g_sga_names, ci->sg_readers[j])) anh_add(&g_sga_names, ci->sg_readers[j]);
    for (int j = 0; j < ci->nsg_writers; j++) if (!anh_has(&g_sga_names, ci->sg_writers[j])) anh_add(&g_sga_names, ci->sg_writers[j]);
    for (int j = 0; j < ci->naliases; j++) if (!anh_has(&g_sga_aliases, ci->alias_new[j])) anh_add(&g_sga_aliases, ci->alias_new[j]);
  }
  g_sga_c = c; g_sga_nt = c->nt; g_sga_gen = comp_table_gen; g_sga_nclasses = c->nclasses;
  g_sga_shape = comp_class_shape_gen(); g_sga_feats = nfeats;
}
/* May some class have a `class << self` accessor `name` (`x`, or `x=`)?
   0 when no class holds the name, nor an alias that may stand for one. */
int cls_sg_accessor_name_held(Compiler *c, const char *name) {
  const char *base = NULL;
  int setter = (base = setter_base(name)) != NULL;
  sga_index(c);
  return anh_has(&g_sga_names, setter ? base : name) || anh_has(&g_sga_aliases, name);
}
/* The kept answer of cls_value_sg_accessor_any for `name`, or -1: valid while the index holds, which
   cls_sg_accessor_name_held, asked first, checks. */
int cls_sg_accessor_any_kept(const char *name) {
  int e = anh_find(&g_sga_any_asked, name);
  return e >= 0 ? g_sga_any_ans[e] : -1;
}
void cls_sg_accessor_any_keep(const char *name, int ans) {
  anh_add(&g_sga_any_asked, name);
  int e = anh_find(&g_sga_any_asked, name);
  if (e >= g_sga_any_ans_cap) {
    g_sga_any_ans_cap = e + 256;
    g_sga_any_ans = sp_xrealloc(g_sga_any_ans, (size_t)g_sga_any_ans_cap);
  }
  g_sga_any_ans[e] = (signed char)ans;
}
/* Does some class have a `class << self` accessor `name` (`x`, or `x=` with
   one argument)? */
static int cls_value_sg_accessor_any(Compiler *c, const char *name, int argc) {
  const char *base = setter_base(name);
  int setter = base != NULL;
  if (setter ? argc != 1 : argc != 0) return 0;
  /* no class holds the name, nor an alias that may stand for one */
  sga_index(c);
  if (!anh_has(&g_sga_names, setter ? base : name) && !anh_has(&g_sga_aliases, name)) return 0;
  int e = anh_find(&g_sga_asked, name);
  if (e >= 0) return g_sga_ans[e];
  int ans = 0;
  for (int k = 0; k < c->nclasses && !ans; k++) {
    if (is_builtin_reopen(c->classes[k].name)) continue;
    const char *rn = comp_resolve_cm_alias_at(c, k, name, NULL);
    if (setter ? comp_sg_writer_reached(c, k, name, NULL) : comp_is_sg_reader(&c->classes[k], rn ? rn : name))
      ans = 1;
  }
  anh_add(&g_sga_asked, name); e = anh_find(&g_sga_asked, name);
  if (e >= g_sga_ans_cap) {
    g_sga_ans_cap = e + 256;
    g_sga_ans = sp_xrealloc(g_sga_ans, (size_t)g_sga_ans_cap);
  }
  g_sga_ans[e] = (signed char)ans;
  return ans;
}


/* A Class receiver, Class and Module reflection, and the declarations of a class body (infer_call_inner's rules, in their order) */
/* The class method `===` that class `ci` (or a class above it) defines in
   the program, or -1. A builtin row's own `===` does not count. A `when` or
   `in` arm asks as the implied call its row makes (host, the node that holds
   the row; op its operand); a written `K === x` asks as the call it is (host
   the call, op -1), which binds the version live where it runs; a reader
   that stands behind no such node (a survey of the program's classes)
   passes host -1, the no-site ask, which keeps its read counted as the open
   node's. */
int class_any_cmethod_eqq(Compiler *c, int host, int op, int ci) {
  int mi = -1;
  if (ci >= 0 && host < 0) {
    mtab_enter(c);   /* (a survey of the program's classes, or the dispatcher's arm for each: no call's question) */
    mi = call_target(c, -1, ci, "===", CT_CMETHOD | CT_SHARED, NULL);
    mtab_leave(c);
  }
  else if (ci >= 0)
    mi = op < 0 ? call_target(c, host, ci, "===", CT_CMETHOD, NULL)
                : cplan_implied_target(c, host, op, ci, "===", CT_CMETHOD, NULL);
  if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0 ||
      nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0)) return -1;
  /* (a super in it reaches Module#===, which the call cannot run yet: the
     class test answers as it did) */
  if (scope_calls_super(c, mi)) return -1;
  return mi;
}

/* Can the call give this default in its place, with no frame of the
   method: a literal or a constant read, which reads no local, no self, and
   calls nothing. (An Array or Hash literal is left out: the boxed dispatch
   that grep and a class value use builds no value of its own. A String
   literal too: given in place it is the frozen literal, where the method's
   own default is a new String.) */
static int eqq_default_is_plain(const NodeTable *nt, int node) {
  switch (nt_kind(nt, node)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_SymbolNode: case NK_ConstantReadNode:
      return 1;
    default: return 0;
  }
}

/* Can an implied `===` call the method mi, an instance's `===` (or the `==` Kernel#=== runs) or a class's own
   `self.===`, with the one value: the `when` and `in` arms, a pin, grep and a class value? A first parameter,
   which takes the value (its default, if any, never runs), then only optional ones whose defaults are plain
   (eqq_default_is_plain), which the call passes. Another one (an optional before a required one, a keyword, a
   rest, a default that needs the method's frame) is called only by a written `x === y`, through its call plan. */
int eqq_takes_one(Compiler *c, int mi) {
  Scope *s = &c->scopes[mi];
  if (s->nparams < 1 || s->rest_idx >= 0 || s->kwrest_idx >= 0 || callee_declares_kwargs(c, s) ||
      opt_before_required(c, s)) return 0;
  for (int i = 1; i < s->nparams; i++)
    if (!s->pdefault || s->pdefault[i] < 0 || !eqq_default_is_plain(c->nt, s->pdefault[i])) return 0;
  return 1;
}
/* The same, only for a method those can call (eqq_takes_one), as the scope whose function they call:
   a yielding one's proc-form clone, which they call with no block (block_given? false, as CRuby's call is), -1
   while it has none (make_yield_proc_forms makes it where a site may run it, pf_implied_version_wanted). */
int class_own_cmethod_eqq(Compiler *c, int host, int op, int ci) {
  int mi = class_any_cmethod_eqq(c, host, op, ci);
  if (mi < 0 || !eqq_takes_one(c, mi)) return -1;
  return c->scopes[mi].yields ? scope_proc_form_of(c, mi) : mi;
}

/* Does a class method `===` of the program answer a value other than
   true or false? Then `klass === x`, with the class known only at run time,
   answers a boxed value. */
int class_eqq_answers_value(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++) {
    int mi = class_own_cmethod_eqq(c, -1, -1, k);
    if (mi >= 0 && c->scopes[mi].ret != TY_BOOL && c->scopes[mi].ret != TY_UNKNOWN) return 1;
  }
  return 0;
}

static int infer_class_module_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* k = Struct.new(:a, :b): the value IS the synthesized anonymous struct
     class, as a first-class class object */
  if (anon_struct_ci_for_value(c, id) >= 0) { *out = TY_CLASS; return 1; }

  /* TY_CLASS method dispatch -- .new on a dynamic class variable returns TY_POLY.
     Exception: self.class.new(...) resolves to the enclosing class statically. */
  if (recv >= 0 && rt == TY_CLASS && sp_streq(name, "new") &&
      nt_type(nt, recv) && ((!nt_is_const_ref_kind(nt_kind(nt, recv))) || class_recv_is_dynamic(c, recv))) {
    int _is_self_class = self_class_static_ci(c, recv) >= 0;
    /* a local statically holding one STRUCT class (k = Struct.new(..) /
       k = StructKlass) falls through to the static-class .new arms below --
       its typed member accessors then dispatch statically. A plain class
       stays on the Tier-5 dynamic boxed path (test/dynamic_class_new.rb). */
    int _cvi = _is_self_class ? -1 : class_var_static_ci(c, recv);
    if (!_is_self_class &&
        (_cvi < 0 || !(c->classes[_cvi].is_struct || c->classes[_cvi].is_data)))
      { *out = TY_POLY; return 1; }
  }

  /* `k[..]` on a Class value that may be an Array or Hash subclass: the
     instance it builds, boxed */
  if (cplan_cv_ctor(c, id) == CVC_AREF) { *out = TY_POLY; return 1; }

  if (recv >= 0 && rt == TY_CLASS && !sp_streq(name, "new")) {
    /* (a desugar's own Module query, nt_mark_builtin_call: the builtin's Boolean, past a class's own method) */
    if (cplan_builtin_call(c, id) && (sp_streq(name, "private_method_defined?") || sp_streq(name, "protected_method_defined?")))
      { *out = TY_BOOL; return 1; }
    /* Module#name / to_s / inspect, unless the class answers with a class
       method of its own (`def self.name = Thread.current[:name]`), whose
       dispatch below types the call. A class known only at run time may be
       one with such a method or one without: boxed, either answer. With
       arguments the builtin raises ArgumentError, so its slot stays a String. */
    if (is_name_reader(name) && (argc == 0 || class_name_reader_argc_raises(c, id, name, argc, argv)) &&
        class_recv_user_cmethod(c, id, recv, name) < 0) {
      int ncc = 0, other = 0;
      const PolyCand *pc = NULL;
      if (class_recv_static_ci(c, recv) < 0 && class_recv_is_dynamic(c, recv))
        pc = comp_cmethod_candidates(c, name, &ncc);
      for (int k = 0; k < ncc; k++) {
        TyKind kr = (TyKind)c->scopes[cplan_cand_target(c, id, name, &pc[k], CT_CMETHOD)].ret;
        if (kr != TY_STRING && kr != TY_UNKNOWN) other = 1;
      }
      *out = other ? TY_POLY : TY_STRING; return 1;
    }
    /* Thread.current / Fiber.current through a class value: a boxed handle
       (activesupport's IsolatedExecutionState keeps its scope as the class
       itself); a user class method of that name keeps its dispatch below */
    if (argc == 0 && sp_streq(name, "current") && nt_type(nt, recv) &&
        !nt_is_const_ref_kind(nt_kind(nt, recv))) {
      int ncc = 0; comp_cmethod_candidates(c, name, &ncc);
      if (ncc == 0) { *out = TY_POLY; return 1; }
    }
    /* (the builtin's answers, unless the class answers with a class method of its own, whose dispatch below types
       the call) */
    int own_cm = class_recv_user_cmethod(c, id, recv, name) >= 0;
    if (!own_cm && argc == 0 && sp_streq(name, "nil?")) { *out = TY_BOOL; return 1; }
    if (!own_cm && argc == 0 && sp_streq(name, "singleton_class?")) { *out = TY_BOOL; return 1; }
    if (!own_cm && argc == 0 && sp_streq(name, "singleton_class") && nt_ref(nt, id, "block") < 0) { *out = TY_CLASS; return 1; }
    if (!own_cm && argc == 0 && sp_streq(name, "frozen?")) { *out = TY_BOOL; return 1; }
    /* Module#constants -> sym array, recovered from the AST (#2674) */
    /* Class.const_set(:K, v) stores into the existing constant and yields the
       value; only a literal name whose type matches is emittable (#2675). */
    if (sp_streq(name, "const_set") && argc == 2) {
      NodeKind cs_ak = nt_kind(nt, argv[0]);
      const char *cs_qm = NULL;
      if (cs_ak == NK_SymbolNode) cs_qm = nt_str(nt, argv[0], "value");
      else if (cs_ak == NK_StringNode) cs_qm = nt_str(nt, argv[0], "content");
      const char *key;
      LocalVar *cv = const_set_slot(c, id, cs_qm, &key) == CS_SLOT ? comp_const(c, key) : NULL;
      if (cv && cv->type != TY_UNKNOWN) { *out = cv->type; return 1; }
    }
    if (sp_streq(name, "constants") && argc <= 1 && class_recv_user_cmethod(c, id, recv, name) < 0) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "class_variables") && argc == 0 && class_recv_user_cmethod(c, id, recv, name) < 0) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "included_modules") && argc == 0) { *out = TY_POLY_ARRAY; return 1; }
    if (argc == 0 && sp_streq(name, "class")) { *out = TY_CLASS; return 1; }
    /* #superclass is a (nullable) class value: BasicObject's is the nil-class
       sentinel, carried within TY_CLASS (#2654). */
    if (argc == 0 && sp_streq(name, "superclass")) { *out = TY_CLASS; return 1; }
    /* a class method `===` of the program's own answers what it answers:
       named, that method's answer; a class value, boxed when one of them
       answers more than true or false */
    if (argc == 1 && sp_streq(name, "===")) {
      int eci = nt_is_const_ref_kind(nt_kind(nt, recv))
                ? const_node_class_index(c, recv) : -2;
      int emi = eci >= 0 ? class_any_cmethod_eqq(c, id, -1, eci) : -1;
      if (emi >= 0 && c->scopes[emi].ret != TY_UNKNOWN) { *out = c->scopes[emi].ret; return 1; }
      if (eci == -2 && class_eqq_answers_value(c)) { *out = TY_POLY; return 1; }
    }
    if (argc == 1 && (sp_streq(name, "==") || sp_streq(name, "eql?") || sp_streq(name, "!=") ||
                      sp_streq(name, "==="))) { *out = TY_BOOL; return 1; }
    /* Class ordering is tri-state: true/false when related, nil when the two
       classes have no subclass relationship (CRuby). <=> is -1/0/1 or nil.
       A class that defines the operator itself answers with its own method's
       type, from the class-method dispatch below. */
    if (argc == 1 && (sp_streq(name, "<") || sp_streq(name, ">") || sp_streq(name, "<=") ||
                      sp_streq(name, ">=") || sp_streq(name, "<=>"))) {
      int oci = class_recv_static_ci(c, recv);
      if (oci < 0 || call_target(c, id, oci, name, CT_CMETHOD, NULL) < 0) { *out = TY_POLY; return 1; }
    }
    if (argc == 0 && sp_streq(name, "ancestors")) { *out = TY_POLY_ARRAY; return 1; }
    if (argc == 0 && sp_streq(name, "subclasses")) { *out = TY_POLY_ARRAY; return 1; }
    if (argc == 1 && is_kind_query(name)) { *out = TY_BOOL; return 1; }
    /* the Class rows (Module#include?), unless the class answers with a
       class method of its own */
    if (bop_find(TY_CLASS, name, argc, nt_ref(nt, id, "block") >= 0) && cplan_class_row(c, id, recv, name)) {
      const BuiltinOp *op = an_bop_find_arg(c, id, TY_CLASS, name, argc, argv, nt_ref(nt, id, "block") >= 0);
      *out = an_bop_result(c, op, TY_CLASS, id, argc, argv);
      return 1;
    }
    if (argc == 1 && sp_streq(name, "class_variable_defined?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "class_variable_get") || sp_streq(name, "class_variable_set") ||
        is_cvar_remove_name(name)) { *out = TY_POLY; return 1; }
    if (argc <= 1 && is_instance_method_list(name)) { *out = TY_POLY; return 1; }
    if (an_class_method_list_foldable(c, name, recv, argc, argv)) { *out = TY_POLY; return 1; }
    /* a user class method on a Class-typed value carried in a plain variable
       (`model.table_name`): unify the return types of every user class
       defining it (poly on disagreement). A constant/accessor receiver keeps
       its existing dispatch, so only fire for a variable receiver (#2445). */
    {
      int recv_is_var = class_recv_is_dynamic(c, recv);
      TyKind uret = TY_UNKNOWN, wret = TY_UNKNOWN; int nc = recv_is_var ? 0 : -1000, set = 0;
      int ncc = 0, nblk = 0, nwrong = 0;
      int has_blk = nt_ref(nt, id, "block") >= 0, splat = nt_argv_splat_count(nt, argv, argc);
      const PolyCand *ccs = recv_is_var ? comp_cmethod_candidates(c, name, &ncc) : NULL;
      for (int ki = 0; ki < ncc; ki++) {
        int k = ccs[ki].cls;
        if (!comp_cv_arm_class(c, k) || cplan_before_record_alias(c, id, k, name)) continue;
        int kmi = cplan_cand_target(c, id, name, &ccs[ki], CT_CMETHOD);   /* (the method its arm calls) */
        /* A candidate that yields, takes a block, or has a rest whose array
           the arm cannot hold (cls_switch_rest_arm) has no arm the emitter
           can build, so it kills the whole dispatch. A
           candidate with the WRONG ARITY does not: this call cannot reach it,
           so it neither contributes a return type nor vetoes the others
           (#4129), unless no candidate can take the call: every arm then
           raises, and the call is typed as the methods it names. Codegen's
           arms ask the same cplan_cls_arm_takes.
           A candidate taking a block (a yielding one through its
           proc form) is reached by the poly receiver's class-tag dispatch
           instead, which answers poly. */
        if ((c->scopes[kmi].rest_idx < 0 || cls_switch_rest_arm(c, &c->scopes[kmi])) &&
            (c->scopes[kmi].yields || (c->scopes[kmi].blk_param && c->scopes[kmi].blk_param[0]))) {
          if (cplan_cls_arm_takes(c, id, kmi, argc, splat)) nblk++;
          continue;
        }
        /* a *rest the emitter packs is an arm like any other, keywords
           beside it too: the arm binds them as a direct call does */
        int rest_ok = cls_switch_rest_arm(c, &c->scopes[kmi]);
        if ((c->scopes[kmi].rest_idx >= 0 && !rest_ok) || c->scopes[kmi].yields ||
            (c->scopes[kmi].blk_param && c->scopes[kmi].blk_param[0])) { nc = 0; nblk = 0; nwrong = 0; break; }
        TyKind kr = (TyKind)c->scopes[kmi].ret;
        if (!cplan_cls_arm_takes(c, id, kmi, argc, splat)) {
          wret = nwrong++ == 0 || kr == wret ? kr : TY_POLY;
          continue;
        }
        nc++;
        if (!set) { uret = kr; set = 1; }
        else if (kr != uret) uret = TY_POLY;
      }
      if (nblk > 0) { *out = TY_POLY; return 1; }
      /* a `class << self` accessor of some class: its arm answers boxed,
         alone (emit_cls_value_sg_accessor) or, a reader, beside the classes
         with a class method of the name (emit_cls_value_sg_arms); a writer
         there answers the value it was given, as an assignment does */
      if (recv_is_var && (ncc == 0 || ((nc > 0 || nwrong > 0) && !call_is_setter_assign(nt, id))) &&
          cls_value_sg_accessor_any(c, name, argc)) { *out = TY_POLY; return 1; }
      /* a candidate that answers nothing (a raise-only body) keeps its
         void: the consumer then runs the call for its effect and reads nil,
         as it does for the same call on a constant receiver (#8645) */
      /* `k.label = v` is v whatever the writer's body answers, as on a
         constant receiver: the dispatch calls the writer for effect and
         yields the argument */
      if ((nc > 0 || nwrong > 0) && !has_blk && argc == 1 && call_is_setter_assign(nt, id)) {
        TyKind at = infer_type(c, argv[0]);
        if (at != TY_UNKNOWN) { *out = at; return 1; }
      }
      int has_wrong_fallback = nc == 0 && nwrong > 0 && core_method_vis("Class", name, 1, NULL) != 1;
      if ((nc > 0 || has_wrong_fallback) && !has_blk) {
        if (nc == 0) uret = wret;
        CplanClsFallback f = cplan_cls_value_fallback(c, id, name, argc, splat);
        if (f.kind == CF_CALL && (TyKind)c->scopes[f.mi].ret != uret) uret = TY_POLY;
        if (argc == 0 && is_record_block_self_cmethod(name)) {
          TyKind rty = name[0] == 'm' ? TY_POLY_ARRAY : TY_POLY;
          if (uret != rty) uret = TY_POLY;
        }
        if (!splat && sp_streq(name, "respond_to?") && argc >= 1 && argc <= 2 && uret != TY_BOOL)
          uret = TY_POLY;
        *out = uret == TY_UNKNOWN ? TY_POLY : uret;
        return 1;
      }
      int ie_rci = nt_kind(nt, recv) == NK_SelfNode ? ie_class_eval_target(c, recv) : -1;
      int ie_rec_ok = ie_rci >= 0 && call_target(c, id, ie_rci, name, CT_CMETHOD, NULL) < 0;
      if ((recv_is_var || ie_rec_ok) &&
          !has_blk && argc == 0 && nc <= 0 && nwrong == 0 && nblk == 0 &&
          is_record_block_self_cmethod(name)) {
        TyKind rty = name[0] == 'm' ? TY_POLY_ARRAY : TY_POLY;
        int static_struct = ie_rci >= 0 && c->classes[ie_rci].is_struct && (!c->classes[ie_rci].is_data || name[0] == 'm');
        if (!static_struct) {
          CplanClsFallback f = cplan_cls_value_fallback(c, id, name, argc, splat);
          if (f.mi >= 0) {
            int oc_mi = f.mi, o_ok = f.kind == CF_CALL;
            if (ie_rci >= 0)
              rty = o_ok && (TyKind)c->scopes[oc_mi].ret != TY_UNKNOWN ? (TyKind)c->scopes[oc_mi].ret : TY_POLY;
            else if (o_ok && (TyKind)c->scopes[oc_mi].ret != rty)
              rty = TY_POLY;
          }
        }
        *out = rty;
        return 1;
      }
    }
    if (argc == 1 && is_ivar_access(name) && !is_ivar_set_name(name)) {
      int ci = class_recv_static_ci(c, recv);
      if ((ci < 0 || call_target(c, id, ci, name, CT_CMETHOD, NULL) < 0) &&
          !root_reopen_defines(c, id, name) && !cplan_kernel_def(c, name))
        { *out = TY_POLY; return 1; }
    }
  }

  /* `attr_reader :a` in a class body answers the names it defined */
  if (attr_decl_call(c, id)) { *out = TY_POLY_ARRAY; return 1; }
  /* `private def m ... end` in a class body answers :m */
  switch (vis_decl_call(c, id)) {
    case VIS_DECL_NIL: { *out = TY_NIL; return 1; }
    case VIS_DECL_SYM: { *out = TY_SYMBOL; return 1; }
    case VIS_DECL_STR: { *out = TY_STRING; return 1; }
    case VIS_DECL_ARRAY: { *out = TY_POLY_ARRAY; return 1; }
    case VIS_DECL_SELF: { *out = TY_CLASS; return 1; }
  }

  /* __method__ / __callee__ -> the enclosing method's name (a symbol), or
     nil at the top level, where the enclosing scope has no name (matching
     the codegen, which emits sp_box_nil() there) */
  if (recv < 0 && argc == 0 &&
      (is_current_method(name))) {
    Scope *s = comp_scope_of(c, id);
    /* the name codegen answers (comp_scope_def_name) is a symbol of the
       program's table, which codegen writes before it emits the call */
    if (s && s->name && s->name[0]) comp_sym_intern(c, comp_scope_def_name(c, s));
    { *out = (s && s->name && s->name[0]) ? TY_SYMBOL : TY_NIL; return 1; }
  }

  /* identity methods: return the receiver unchanged (clone also with its
     freeze: keyword argument) */
  int self_tmi, self_fmi;
  if (recv >= 0 &&
      (argc == 0 ||
       (argc == 1 && is_clone_name(name) && argv &&
        nt_kind(nt, argv[0]) == NK_KeywordHashNode)) &&
      is_self_copy(name) &&
      /* nor where the program reopens the receiver's builtin class with a
         method of the name (`class String; def freeze = :mine`): that
         method's value is the call's, as infer_user_method_call types it
         and the emitter calls it (a String kind answered the call instead,
         and its `.class` or chained mutator was emitted on a Symbol) */
      !an_builtin_reopen_answers(c, id, name, recv, rt, 0) &&
      /* a generated READER of the name owns it on a concrete object, as any
         reader does in CRuby: fall through to the member-read rule (#4190);
         so does a method the class defines itself, whose value is what its
         body answers -- `def dup = self.class.new(...)` answers boxed (#5461).
         Not for the builtin's own call (builtin_only: a super's), as the
         emission has it */
      !(!cplan_builtin_call(c, id) && ty_is_object(rt) && call_answers(c, -1, ty_object_class(rt), name, 0, NULL)) &&
      /* (a class known where the call is -- a constant, or self for freeze, dup and clone -- whose own class
         method of the name answers, as the emitter has it) */
      !(!cplan_builtin_call(c, id) && rt == TY_CLASS &&
        (!is_itself_name(name) || nt_is_const_ref_kind(nt_kind(nt, recv))) &&
        class_recv_user_cmethod(c, id, recv, name) >= 0) &&
      !(!cplan_builtin_call(c, id) && rt == TY_POLY && an_user_defines_method(c, name)) &&
      /* (nor where TrueClass or FalseClass defines it: the reopen rule below
         types each value's side, cplan_bool_sides) */
      !(rt == TY_BOOL && cplan_bool_sides(c, id, &self_tmi, &self_fmi))) {
    /* the receiver kind's row answers (the receiver itself, as the rule says
       where no row does) */
    const BuiltinOp *op = an_bop_find(c, id, bop_family_of(rt), name, argc, nt_ref(nt, id, "block") >= 0);
    *out = op && op->result != TY_UNKNOWN ? bop_result(op, rt) : rt;
    return 1;
  }

  /* Object#freeze returns self. In a class body or class method that is
     the class value. A user definition supplies its own result type. */
  if (recv < 0 && argc == 0 && (sp_streq(name, "freeze") || sp_streq(name, "frozen?"))) {
    Scope *s = comp_scope_of(c, id);
    int body = self_class_body(c, id);
    int cid = body >= 0 ? body : s ? s->class_id : -1;
    int cls = body >= 0 || (s && s->is_cmethod);
    if (cid >= 0 && call_target(c, id, cid, name, cls ? CT_CMETHOD : 0, NULL) < 0) {
      *out = sp_streq(name, "frozen?") ? TY_BOOL : cls ? TY_CLASS : ty_object(cid);
      return 1;
    }
  }
  /* `require path` with a path known only at run time (sp_require_search):
     loads a compiled feature or answers false when loaded already, and raises
     LoadError for any other -- a Boolean, so `if require(backend)` is a condition */
  if (recv < 0 && argc == 1 && sp_streq(name, "require") && nt_kind(c->nt, argv[0]) != NK_StringNode &&
      nt_kind(c->nt, argv[0]) != NK_SplatNode && call_target(c, id, -1, name, CT_TOP, NULL) < 0 &&
      !cplan_kernel_owned_in_tree(c, id))
    { *out = TY_BOOL; return 1; }

  /* x.class -> a first-class Class value for every known receiver kind
     (name-backed for builtins, id-backed for user objects) */
  if (recv >= 0 && argc == 0 && is_class_query(name)) {
    const CallPlan p = cplan_user_fresh(c, id);
    if (p.mi >= 0 && rt != TY_POLY) { *out = an_user_call(c, id, p.mi, p.via, p.owner_ci); return 1; }
    if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
    /* empty container literal receivers coerce like everywhere else */
    if (rt == TY_UNKNOWN && nt_type(nt, recv)) {
      NodeKind rty0_k = nt_kind(nt, recv);
      int en0 = 0;
      if (rty0_k == NK_ArrayNode) { nt_arr(nt, recv, "elements", &en0); if (!en0) { *out = TY_CLASS; return 1; } }
      if (nt_is_hash_kind(rty0_k)) { nt_arr(nt, recv, "elements", &en0); if (!en0) { *out = TY_CLASS; return 1; } }
      /* an argument-less `Array.new` is that same empty array (#3613) */
      if (rty0_k == NK_CallNode && nt_name_is(nt, recv, SYM_NEW) && nt_ref(nt, recv, "block") < 0) {
        int arn0 = nt_ref(nt, recv, "receiver");
        int aa0 = nt_ref(nt, recv, "arguments"); int aac0 = 0;
        if (aa0 >= 0) nt_arr(nt, aa0, "arguments", &aac0);
        if (aac0 == 0 && arn0 >= 0 &&
            nt_kind(nt, arn0) == NK_ConstantReadNode &&
            nt_name_is(nt, arn0, SYM_ARRAY))
          { *out = TY_CLASS; return 1; }
      }
      /* top-level `self.class`: self is main (an Object) -> Object (#3035) */
      if (rty0_k == NK_SelfNode) {
        Scope *ss = comp_scope_of(c, id);
        if (!ss || ss->class_id < 0) { *out = TY_CLASS; return 1; }
      }
    }
    /* a member/method literally named `class` (a Data/Struct member) shadows
       Object#class: fall through to the reader/method dispatch (#2975),
       where the accessor answers the call (it has run where the call runs) */
    if (ty_is_object(rt) &&
        !(ty_object_class(rt) >= 0 && call_attr_target(c, id, ty_object_class(rt), name, CT_ATTR, NULL)))
      { *out = TY_CLASS; return 1; }
    if (ty_is_numeric(rt) || rt == TY_STRING || rt == TY_SYMBOL || rt == TY_BOOL ||
        rt == TY_RANGE || rt == TY_TIME || rt == TY_NIL ||
        (rt == TY_POLY && (cplan_builtin_call(c, id) || !an_user_defines_or_reads(c, "class"))) ||
        rt == TY_METHOD || rt == TY_PROC || rt == TY_IO || rt == TY_ARGF ||
        rt == TY_MATCHDATA || rt == TY_REGEX ||
        rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_CURRY ||
        rt == TY_FIBER || rt == TY_ENUMERATOR || rt == TY_TMS ||
        ty_is_array(rt) || ty_is_hash(rt))
      { *out = TY_CLASS; return 1; }
  }

  /* X.class.name / .to_s -> the class-name string (X.class is already that) */
  if (recv >= 0 && argc == 0 && rt == TY_CLASS && (sp_streq(name, "name") || sp_streq(name, "to_s")) &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_CLASS))
    { *out = TY_STRING; return 1; }

  /* <enc>.encoding.name -> the encoding name string */
  if (recv >= 0 && argc == 0 && sp_streq(name, "name") && rt == TY_POLY &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_ENCODING) &&
      !an_user_defines_method(c, name))
    { *out = TY_STRING; return 1; }

  /* Module#constants on a boxed value that is a class answers its names
     (codegen's emit_class_value_constants), as on a typed class value */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "constants") && nt_ref(nt, id, "block") < 0 &&
      (argc == 0 || (argc == 1 && (nt_kind(nt, argv[0]) == NK_TrueNode || nt_kind(nt, argv[0]) == NK_FalseNode))) &&
      !an_user_defines_method(c, name))
    { *out = TY_POLY_ARRAY; return 1; }

  /* ...and so does Module#class_variables (emit_class_value_cvars) */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "class_variables") && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      !an_user_defines_or_reads(c, name))
    { *out = TY_POLY_ARRAY; return 1; }

  /* Module.singleton_writer= / Module.singleton_reader */
  if (recv >= 0 && nt_type(nt, recv) &&
      (nt_is_const_ref_kind(nt_kind(nt, recv)) || class_body_self_ci(c, recv) >= 0)) {
    /* (a class body's self names its class, as the constant would) */
    int bci = class_body_self_ci(c, recv);
    const char *cn = bci >= 0 ? c->classes[bci].name : const_key_at(c, recv);
    int ci = bci >= 0 ? bci : cn ? const_node_class_index(c, recv) : -1;
    TyKind sgt;
    if (ci >= 0 && sg_accessor_type(c, id, ci, name, &sgt)) { *out = sgt; return 1; }
  }
  /* self.singleton_writer= / self.singleton_reader: inside a class method
     or directly in a class/module body (node_cbody). */
  if ((recv >= 0 && nt_kind(nt, recv) == NK_SelfNode && !nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE)) ||
      (recv < 0 && argc == 0)) {
    Scope *_self = comp_scope_of(c, id);
    int _sg_cid = (_self && _self->is_cmethod && _self->class_id >= 0) ? _self->class_id : -1;
    if (_sg_cid < 0 && _self && _self->class_id < 0) _sg_cid = c->node_cbody[id];
    TyKind sgt;
    if (_sg_cid >= 0 && sg_accessor_type(c, id, _sg_cid, name, &sgt)) { *out = sgt; return 1; }
  }

  /* FFI: call on a module that registered ffi_func/ffi_buffer/ffi_read_* */
  if (recv >= 0 && nt_type(nt, recv)) {
    NodeKind rty_ffi_k = nt_kind(nt, recv);
    const char *rcmod = NULL;
    if (rty_ffi_k == NK_ConstantReadNode)
      rcmod = const_key_at(c, recv);
    else if (rty_ffi_k == NK_ConstantPathNode)
      rcmod = const_key_at(c, recv);
    if (rcmod) {
      /* native binding (Path B): a native_func returns its declared type,
         gated by the module's strict-require feature. */
      int nvi = comp_native_find(c, rcmod, name);
      if (nvi >= 0) {
        const char *feat = c->native_funcs[nvi].feat;
        if (!feat || !feat[0] || sp_feature_enabled(feat))
          { *out = native_spec_to_ty(c->native_funcs[nvi].ret); return 1; }
      }
      int fi = ffi_find_func(c, rcmod, name);
      if (fi >= 0) { *out = ffi_ret_to_ty(c->ffi_funcs[fi].ret); return 1; }
      /* ffi_buffer: Module.buf_name returns the static char* (ptr type -> TY_POLY) */
      if (ffi_find_buf(c, rcmod, name) >= 0) { *out = TY_POLY; return 1; }
      /* ffi_read_*: Module.reader_name(buf) returns int, float or ptr */
      int ri = ffi_find_reader(c, rcmod, name);
      if (ri >= 0) {
        const char *kind = c->ffi_readers[ri].kind;
        if (kind && sp_streq(kind, "ptr")) { *out = TY_POLY; return 1; }
        { *out = ffi_scalar_is_float(kind) ? TY_FLOAT : TY_INT; return 1; }
      }
      /* ffi_struct: Name_new -> ptr, Name_get_<f> -> the field's type,
         Name_set_<f> -> nil. */
      int fsi, ffi;
      int fsm = ffi_struct_method(c, rcmod, name, &fsi, &ffi);
      if (fsm == FFI_SM_NEW) { *out = TY_POLY; return 1; }
      if (fsm == FFI_SM_GET) { *out = ffi_spec_to_ty(c->ffi_structs[fsi].fields[ffi].spec); return 1; }
      if (fsm == FFI_SM_SET) { *out = TY_NIL; return 1; }
      /* ffi_write_*: Module.writer_name(buf, val) returns the written value */
      int wi = ffi_find_writer(c, rcmod, name);
      if (wi >= 0) {
        const char *kind = c->ffi_writers[wi].kind;
        if (kind && sp_streq(kind, "ptr")) { *out = TY_POLY; return 1; }
        { *out = ffi_scalar_is_float(kind) ? TY_FLOAT : TY_INT; return 1; }
      }
    }
  }

  /* SomeClass.superclass -> sp_Class value for the parent class */
  if (recv >= 0 && argc == 0 && sp_streq(name, "superclass") &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && const_node_class_index(c, recv) >= 0)
    { *out = TY_CLASS; return 1; }

  /* SomeClass.ancestors -> PolyArray of class objects */
  if (recv >= 0 && argc == 0 && sp_streq(name, "ancestors") &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && const_node_class_index(c, recv) >= 0)
    { *out = TY_POLY_ARRAY; return 1; }

  /* SomeClass.instance_methods / .public_instance_methods -> PolyArray of symbols */
  if (recv >= 0 && argc <= 1 && is_instance_method_list(name) &&
      nt_kind(nt, recv) == NK_ConstantReadNode)
    { *out = TY_POLY_ARRAY; return 1; }

  /* self.class.new(...) in a class no class inherits from -> an instance of it */
  if (recv >= 0 && sp_streq(name, "new") && self_class_static_ci(c, recv) >= 0)
    { *out = ty_object(self_class_static_ci(c, recv)); return 1; }

  /* allocate on the class the method runs for: an instance of that class
     (a subclass's, typed as the base, as a bare `new` in a class method is) */
  {
    int oc = allocate_on_own_class(c, id);
    if (oc >= 0 && !class_is_exc_subclass(c, oc)) { *out = ty_object(oc); return 1; }
  }
  /* (a bare allocate in a reopened builtin's class method: the class value's,
     boxed, as below) */
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && cplan_class_value_allocate(c, id)) { *out = TY_POLY; return 1; }
  /* Class#allocate -> a bare instance of that class (no initialize run). */
  if (recv >= 0 && sp_streq(name, "allocate") && argc == 0) {
    NodeKind rk = nt_kind(nt, recv);
    if (nt_is_const_ref_kind(rk)) {
      int ci = const_node_class_index(c, recv);
      /* (a reopened builtin's constant is the builtin: Hash.allocate in a
         program that reopens Hash is the builtin's empty Hash) */
      if (ci >= 0 && is_builtin_reopen(c->classes[ci].name)) ci = -1;
      /* a class method `allocate` of the program's own (on the class or
         module, its singleton class, or a module it extends) is the call's
         target: the user dispatch types it */
      if (cplan_own_allocate(c, id, ci)) return 0;
      /* a module's allocate raises (no instance of a module): boxed, as the
         raise's expression is (#10751) */
      if (ci >= 0 && comp_class_is_module(c, &c->classes[ci])) { *out = TY_POLY; return 1; }
      /* (Exception subclasses have a dedicated storage layout in the common
         allocator) */
      if (ci >= 0) { *out = ty_object(ci); return 1; }
      const char *bcn = const_recv_builtin_name(c, recv);
      if (!bcn) bcn = const_key_at(c, recv);
      if (bcn && sp_streq(bcn, "String")) { *out = TY_STRING; return 1; }
      if (bcn && sp_streq(bcn, "Array"))  { *out = TY_POLY_ARRAY; return 1; }
      if (bcn && sp_streq(bcn, "Hash"))   { *out = TY_POLY_POLY_HASH; return 1; }
      /* (a Range with no ends yet: boxed, an Integer Range's `nil..nil`) */
      if (bcn && sp_streq(bcn, "Range"))  { *out = TY_POLY; return 1; }
      if (bcn && sp_streq(bcn, "Object")) { *out = TY_POLY; return 1; }
      if (bcn && sp_streq(bcn, "Integer")) { *out = TY_POLY; return 1; }
    }
    /* a class value no constant names (`x.class.allocate`): boxed, as the
       sp_cls_allocate that answers it is (cplan_class_value_allocate) */
    if (cplan_class_value_allocate(c, id)) { *out = TY_POLY; return 1; }
  }
  return 0;
}

/* A call with no receiver (implicit self, a class body's, a free function) and a Kernel conversion sent to an explicit receiver (infer_call_inner's rules, in their order) */
/* The positional count of a call whose last argument may be the keyword hash of exception: false */
static int kernel_kw_argc(const NodeTable *nt, int argc, const int *argv) {
  return argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode ? argc - 1 : argc;
}

static int infer_kernel_numeric(Compiler *c, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out);
/* Kernel's conversions on a receiver, and the backtick's, typed (infer_receiverless_call's) */
static int infer_kernel_conv_recv(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* Kernel conversion with an explicit user-object receiver: obj.send(:Float, x)
     desugars to obj.Float(x); the private Kernel method is available on every
     object, so it types like the receiverless form when the receiver's chain
     does not define the name (mirrors the codegen dispatch).
     The NAME gate must come first: inferring the receiver for every 1/2-arg
     call added an infer_call<->infer_type recursion edge that other arms
     avoid structurally, and looped forever on whole-program shapes with
     zero conversion calls (the tep regression). Only the six capitalized
     conversion names ever pay the receiver inference. */
  /* Kernel#Integer/#Float take `exception: false`; the keyword hash is not one
     of the value arguments, so it must not shift the arity (#3718) */
  int kw_argc = kernel_kw_argc(nt, argc, argv);
  if (recv >= 0 && (kw_argc == 1 || kw_argc == 2) && name[0] >= 'A' && name[0] <= 'Z' &&
      is_kernel_conversion_name(name)) {
    TyKind krt = infer_type(c, recv);
    if (cplan_kernel_conv_reaches(c, id, krt, name)) {
      if (sp_streq(name, "Integer") && (kw_argc == 1 || kw_argc == 2)) {
        /* a Float argument converts to an Integer that promote mode lets be a
           Bignum, as Float#to_i does there (#4688) */
        if (g_promote_mode && infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_POLY; return 1; }
        { *out = kconv_integer_kind(c, id, argv[0], kw_argc == 2, kw_argc < argc && kconv_noraise_kw(c, argc, argv)); return 1; }
      }
      /* (typed as the bare call: a Bignum, a boxed or an exception: false
         operand, or an object whose conversion is a big Rational, is boxed) */
      if (sp_streq(name, "Rational") && infer_kernel_numeric(c, nt, name, -1, argc, argv, out)) return 1;
      if (sp_streq(name, "Rational")) { *out = bop_kernel_fn_named(name)->result; return 1; }
      if (sp_streq(name, "Complex"))  { *out = bop_kernel_fn_named(name)->result; return 1; }
      if (kw_argc == 1) {
        if (sp_streq(name, "Float"))    { *out = bop_kernel_fn_named(name)->result; return 1; }
        if (sp_streq(name, "String"))   { *out = TY_STRING; return 1; }
        /* the emitter takes Hash on such a receiver as Kernel's too
           (codegen_call_kernel.c); left untyped, its value read as nil */
        if (is_hash_const_name(name))   { *out = kconv_hash_kind(c, id, argv[0]); return 1; }
        if (sp_streq(name, "Array")) {
          TyKind kat = infer_type(c, argv[0]);
          if (ty_is_array(kat)) { *out = kat; return 1; }
          if (kat == TY_INT)    { *out = TY_INT_ARRAY; return 1; }
          if (kat == TY_FLOAT)  { *out = TY_FLOAT_ARRAY; return 1; }
          if (kat == TY_STRING) { *out = TY_STR_ARRAY; return 1; }
          /* an object answers through its own to_ary/to_a (#3721) */
          if (ty_is_object(kat)) {
            int aci = ty_object_class(kat), ami = cplan_implied_target(c, id, argv[0], aci, "to_ary", 0, NULL);
            if (ami < 0) ami = cplan_implied_target(c, id, argv[0], aci, "to_a", 0, NULL);
            if (ami >= 0) { *out = (TyKind)c->scopes[ami].ret; return 1; }
          }
        }
      }
    }
  }

  /* Kernel.`("cmd"), or self's Kernel#` in a poly dispatch's builtin
     default: the command's output */
  if (recv >= 0 && sp_streq(name, "`") && argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode &&
      an_kernel_backtick_recv(c, id, recv, 1, an_builtin_reading(recv))) { *out = bop_kernel_fn_named(name)->result; return 1; }
  return 0;
}

/* Can output call id be written as a value: it has no block, or one that can be dropped? Kernel never calls the
   block, so it can be where the block is written here, or is an `&` value that runs nothing and is a block: nil,
   a Symbol, a read of a Proc, or a lambda or proc literal. Not where
   Kernel, Object or the enclosing class defines or undefines the name, or in a BasicObject, where the builtin may
   not answer. */
/* a literal or a variable read: it runs nothing */
static int output_arg_inert(const NodeTable *nt, int a) {
  NodeKind k = nt_kind(nt, a);
  if (k == NK_KeywordHashNode) {
    int n = 0;
    const int *el = nt_arr(nt, a, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, el[i]) != NK_AssocNode || nt_kind(nt, nt_ref(nt, el[i], "key")) != NK_SymbolNode ||
          !output_arg_inert(nt, nt_ref(nt, el[i], "value"))) return 0;
    return 1;
  }
  return k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode ||
         k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode || k == NK_LocalVariableReadNode ||
         k == NK_InstanceVariableReadNode || k == NK_GlobalVariableReadNode;
}
/* The names the program's `undef`s list and the literal names its undef_method and remove_method calls (sent or
   called) pass, and the answers of ct_method_defined. Every output call with a block asks, at each round of
   inference, so the tree is read once per state of it: the table's count, version and edits but an int field's,
   none of which decides a name. */
static struct {
  const NodeTable *nt;
  unsigned ver;
  unsigned long edits;
  int count;
  int undef_any, take_any;   /* a name that is no literal: it may be any */
  ANameHash undefs, takes, given, not_given;
} g_names;
static void program_names_read(const NodeTable *nt) {
  if (g_names.nt == nt && g_names.ver == nt->version && g_names.count == nt->count &&
      g_names.edits == nt->edits - nt->int_edits) return;
  anh_free(&g_names.undefs); anh_free(&g_names.takes); anh_free(&g_names.given); anh_free(&g_names.not_given);
  memset(&g_names, 0, sizeof g_names);
  g_names.nt = nt; g_names.ver = nt->version; g_names.count = nt->count; g_names.edits = nt->edits - nt->int_edits;
  NT_FOREACH_KIND(nt, NK_UndefNode, id) {
    int n = 0;
    const int *names = nt_arr(nt, id, "names", &n);
    for (int i = 0; i < n; i++) {
      const char *s = nt_str(nt, names[i], "value");
      if (s) anh_add(&g_names.undefs, s);
      else g_names.undef_any = 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int argc = 0;
    const int *argv = nt_call_args(nt, id, &argc);
    const char *m = nt_str(nt, id, "name");
    int takes = m && (sp_streq(m, "undef_method") || sp_streq(m, "remove_method"));
    for (int pass = 0; pass < 2; pass++) {   /* whether the call takes a method away, then the names it passes */
      if (pass && !takes) break;
      for (int i = 0; i < argc; i++) {
        NodeKind k = nt_kind(nt, argv[i]);
        const char *s = k == NK_SymbolNode ? nt_str(nt, argv[i], "value")
                      : k == NK_StringNode ? nt_str(nt, argv[i], "content") : NULL;
        int verb = s && (sp_streq(s, "undef_method") || sp_streq(s, "remove_method"));
        if (!pass) takes |= verb;
        else if (!s) g_names.take_any = 1;
        else if (!verb) anh_add(&g_names.takes, s);
      }
    }
  }
}
static int undef_keyword_names(const NodeTable *nt, const char *name) {
  program_names_read(nt);
  return g_names.undef_any || anh_find(&g_names.undefs, name) >= 0;
}
/* does the program define or take away a method `name`, anywhere? */
static int program_gives_or_takes(const NodeTable *nt, const char *name) {
  if (undef_keyword_names(nt, name)) return 1;
  if (anh_find(&g_names.given, name) >= 0) return 1;
  if (anh_find(&g_names.not_given, name) >= 0) return 0;
  int given = ct_method_defined(nt, name);
  anh_add(given ? &g_names.given : &g_names.not_given, name);
  return given;
}
/* does the program take a method `name` away, anywhere: `undef`, undef_method or remove_method, sent or called? */
static int program_takes_away(const NodeTable *nt, const char *name) {
  return undef_keyword_names(nt, name) || g_names.take_any || anh_find(&g_names.takes, name) >= 0;
}
int an_output_block_ok(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return 1;
  const char *name = nt_str(nt, id, "name");
  int ci = comp_scope_of(c, id)->class_id;
  /* (warn also reaches the program's Warning.warn) */
  if (root_reopen_holds(c, name) || program_takes_away(nt, name) ||
      (sp_streq(name, "warn") && program_gives_or_takes(nt, name))) return 0;
  if (ci >= 0) {
    CplanPresence pr;
    cplan_presence(c, id, ci, CT_REACH, name, &pr);
    if (pr.undef) return 0;
  }
  for (int k = ci; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    int super = class_def_super(nt, c->classes[k].def_node);
    const char *sn = super >= 0 ? nt_str(nt, super, "name") : NULL;
    if (sn && sp_streq(sn, "BasicObject")) return 0;
  }
  /* (p, pp and putc answer a program object unboxed, which may not link: left refused) */
  int argc0 = 0;
  const int *argv0 = nt_call_args(nt, id, &argc0);
  /* (putc's value form runs its argument twice and takes no String: an Integer literal or variable only) */
  if (sp_streq(name, "putc")) {
    NodeKind ak = argc0 == 1 ? nt_kind(nt, argv0[0]) : NK_NilNode;
    if ((ak != NK_IntegerNode && ak != NK_LocalVariableReadNode && ak != NK_InstanceVariableReadNode) ||
        infer_type(c, argv0[0]) != TY_INT) return 0;
  }
  /* (a Range or a Bignum answered by p or pp may not build) */
  if (is_inspect_print(name))
    for (int i = 0; i < argc0; i++) {
      TyKind at = infer_type(c, argv0[i]);
      if (ty_is_object(at) || at == TY_RANGE || at == TY_BIGINT) return 0;
    }
  /* (warn writes and evaluates its arguments interleaved, and an object's to_s runs between them) */
  if (sp_streq(name, "warn"))
    for (int i = 0; i < argc0; i++) {
      if (!output_arg_inert(nt, argv0[i])) return 0;
      TyKind at = infer_type(c, argv0[i]);
      if (ty_is_object(at) || ty_is_untyped(at)) return 0;
    }
  /* (only a block written at the call is dropped once to_proc, proc or lambda is the program's to give or take) */
  if ((nt_int(nt, id, "block_arg", 0) || nt_kind(nt, blk) != NK_BlockNode) &&
      (program_gives_or_takes(nt, "to_proc") || program_gives_or_takes(nt, "proc") ||
       program_gives_or_takes(nt, "lambda"))) return 0;
  if (nt_kind(nt, blk) == NK_BlockNode) return 1;
  int e = nt_ref(nt, blk, "expression");
  if (e < 0) return 0;
  NodeKind k = nt_kind(nt, e);
  if (k == NK_NilNode || k == NK_LambdaNode) return 1;
  if (k == NK_SymbolNode) return 1;
  if (k == NK_CallNode) {
    const char *m = nt_str(nt, e, "name");
    int recv = nt_ref(nt, e, "receiver"), lit = nt_ref(nt, e, "block"), argc = 0;
    nt_call_args(nt, e, &argc);
    /* (not Proc.new { }: a program that reopens Proc may give it its own initialize) */
    if (lit >= 0 && nt_kind(nt, lit) == NK_BlockNode && argc == 0 && recv < 0)
      return sp_streq(m, "lambda") || sp_streq(m, "proc");
  }
  if (k != NK_LocalVariableReadNode && k != NK_InstanceVariableReadNode && k != NK_GlobalVariableReadNode) return 0;
  /* (a slot typed nil so far may widen to a Hash or another value with a to_proc of its own) */
  return infer_type(c, e) == TY_PROC;
}

/* Kernel's conversions and functions with no receiver, typed once no method of the program's answers
   (infer_receiverless_call's) */
static int infer_kernel_bare(Compiler *c, int id, const NodeTable *nt, const char *name, int argc, const int *argv, TyKind *out) {
  int kw_argc = kernel_kw_argc(nt, argc, argv);
  /* Kernel#Rational reached here (a send of it) is typed as the bare call,
     before the row's fixed Rational below: a Bignum, a boxed or an
     exception: false operand, or an object converting to a big Rational,
     answers boxed */
  if (sp_streq(name, "Rational") && infer_kernel_numeric(c, nt, name, -1, argc, argv, out)) return 1;
  /* Kernel conversions */
  if (sp_streq(name, "Integer") && (kw_argc == 1 || kw_argc == 2)) {
    if (g_promote_mode && infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_POLY; return 1; }   /* see above (#4688) */
    { *out = kconv_integer_kind(c, id, argv[0], kw_argc == 2, kw_argc < argc && kconv_noraise_kw(c, argc, argv)); return 1; }
  }
  if (sp_streq(name, "Float") && kw_argc == 1) { *out = bop_kernel_fn_named(name)->result; return 1; }
  if (sp_streq(name, "String") && argc == 1) { *out = TY_STRING; return 1; }
  if (sp_streq(name, "Array") && argc == 1) {
    TyKind at = infer_type(c, argv[0]);
    if (ty_is_array(at)) { *out = at; return 1; }
    /* an object answers through its own to_ary/to_a (#3721) */
    if (ty_is_object(at)) {
      int aci2 = ty_object_class(at), ami2 = cplan_implied_target(c, id, argv[0], aci2, "to_ary", 0, NULL);
      if (ami2 < 0) ami2 = cplan_implied_target(c, id, argv[0], aci2, "to_a", 0, NULL);
      /* an answer that is no Array is the conversion's TypeError (or to_a's
         turn, for nil): the call is an Array whatever the method's type says.
         (a method with a parameter is called by the runtime's hook: a poly Array) */
      if (ami2 >= 0) {
        TyKind r = (TyKind)c->scopes[ami2].ret;
        *out = c->scopes[ami2].nparams == 0 && ty_is_array(r) ? r : TY_POLY_ARRAY;
        return 1;
      }
    }
    if (at == TY_INT)    { *out = TY_INT_ARRAY; return 1; }    /* Array(int)   -> [int]   */
    if (at == TY_FLOAT)  { *out = TY_FLOAT_ARRAY; return 1; }  /* Array(float) -> [float] */
    /* The scalar String is one fill element, with Array.new's layout. */
    if (at == TY_STRING) {
      *out = infer_array_new_fill(c, argv[0]);
      return 1;
    }
    if (at == TY_STRING) { *out = TY_STR_ARRAY; return 1; }    /* Array(str)   -> [str]   */
    if (at == TY_RANGE)  { *out = TY_INT_ARRAY; return 1; }    /* Array(range) enumerates */
    /* a boxed value that is an Array is answered as itself, of whatever
       kind it is, as CRuby's Array(arr) is the same object */
    if (at == TY_POLY)   { *out = TY_POLY; return 1; }
    { *out = TY_POLY_ARRAY; return 1; }
  }
  if (is_hash_const_name(name) && argc == 1) { *out = kconv_hash_kind(c, id, argv[0]); return 1; }
  if (sp_streq(name, "`") && argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) { *out = bop_kernel_fn_named(name)->result; return 1; }  /* the command's output */
  /* at_exit answers the Proc it registered, so the handler stays callable (#3727) */
  if (sp_streq(name, "at_exit") && nt_ref(nt, id, "block") >= 0) {
    /* `END { }` (end_once) is nil as a value */
    *out = nt_int(nt, id, "end_once", 0) ? TY_NIL : TY_PROC;
    return 1;
  }
  if (sp_streq(name, "rand")) {
    if (argc == 0) { *out = TY_FLOAT; return 1; }
    if (infer_type(c, argv[0]) == TY_FLOAT_RANGE) { *out = TY_POLY; return 1; }   /* Float, or nil if empty */
    NodeKind atype_k = nt_kind(nt, argv[0]);
    if (atype_k == NK_RangeNode) {
      int lo = nt_ref(nt, argv[0], "left");
      int hi = nt_ref(nt, argv[0], "right");
      if (rand_lit_range_float(c, argv[0])) { *out = TY_POLY; return 1; }   /* Float, or nil if empty */
      if (lo < 0 || hi < 0) { *out = TY_INT; return 1; }   /* open side raises Errno::EDOM */
      /* a statically empty/reversed int range yields nil (#2519) */
      if (nt_kind(nt, lo) == NK_IntegerNode &&
          nt_kind(nt, hi) == NK_IntegerNode) {
        long long lov = nt_int(nt, lo, "value", 0);
        long long hiv = nt_int(nt, hi, "value", 0);
        int excl = nt_range_excl(nt, argv[0]);
        if (excl ? hiv <= lov : hiv < lov) { *out = TY_POLY; return 1; }   /* nil */
        { *out = TY_INT; return 1; }
      }
      { *out = TY_POLY; return 1; }
    }
    /* rand(int range held in a variable): an Integer, or nil if the range is
       empty at runtime -> a poly (#3221). (A Float range in a variable is
       TY_FLOAT_RANGE, handled above.) */
    if (infer_type(c, argv[0]) == TY_RANGE) { *out = TY_POLY; return 1; }
    /* rand(literal 0) is a Float in [0,1) like rand(); nonzero -> Integer */
    if (atype_k == NK_IntegerNode && nt_int(nt, argv[0], "value", 0) == 0)
      { *out = TY_FLOAT; return 1; }
    if (infer_type(c, argv[0]) == TY_BIGINT) { *out = TY_BIGINT; return 1; }   /* rand(Bignum bound) (#3058) */
    /* rand(Float max): CRuby truncates a positive max to an Integer range and
       returns an Integer, but max 0.0 falls back to a Float in [0,1) -- so a
       Float argument is a runtime-chosen poly (#2549). */
    if (infer_type(c, argv[0]) == TY_FLOAT) { *out = TY_POLY; return 1; }
    /* a literal nonzero Integer is an Integer; a dynamic Integer could be 0
       (Float) or nonzero (Integer), so its result is a runtime-chosen poly. */
    if (atype_k == NK_IntegerNode) { *out = TY_INT; return 1; }
    /* Any dynamic (non-literal) argument -- an Integer var, a poly value, a
       destructured tuple element -- may be 0 (a Float [0,1)) or nonzero (an
       Integer), so codegen boxes the result; type it poly to match rather
       than the old TY_INT default, which left `rand(poly) == 0` comparing a
       boxed value with an int (#2897). */
    { *out = TY_POLY; return 1; }
  }
  /* fork without a block: both processes return from the call, the parent with the child's pid and the
     child with nil (the row covers the block form only) */
  if (sp_streq(name, "fork") && argc == 0 && nt_ref(nt, id, "block") < 0 && !cplan_kernel_owned(c, id, -1, -1)) { *out = TY_POLY; return 1; }
  /* the functions whose row fixes the result (format, system, fork, trap, srand, select, sleep, ...): the row's
     count and block form decide, and none answers where the enclosing chain owns the name */
  { const BuiltinOp *kr = bop_kernel_fn(name, argc, nt_ref(nt, id, "block") >= 0, -1);
    /* (a count above the row's is the emitter's, as emission has it; below, the row states no result) */
    if (kr && argc >= kr->argc_min && !(kr->flags & BOPF_INFERRED) && kr->result != TY_UNKNOWN && kr->result != TY_VOID &&
        (int)kr->result >= 0 && !cplan_kernel_owned_in_tree(c, id)) { *out = kr->result; return 1; } }
  /* ARGF's next line, or nil; readline's raises EOFError at the end */
  if (is_line_read(name) && argc == 0 && comp_bare_gets_is_argf(c, id, cplan_send_kernel_fn(c, id)))
    { *out = TY_STRING; return 1; }
  return 0;
}


static int infer_kernel_fallback_ret(Compiler *c, int id, const NodeTable *nt, const char *name, int argc, const int *argv, TyKind *out) {
  if (infer_kernel_bare(c, id, nt, name, argc, argv, out)) return 1;
  if (!an_output_block_ok(c, id)) return 0;
  const BuiltinOp *ko = bop_kernel_fn_named(name);
  if (!ko || ko->emit != BOPE_KERNEL_OUTPUT) return 0;
  if (is_inspect_print(name)) {
    if (argc == 0) { *out = TY_NIL; return 1; }
    if (nt_argv_has_splat(nt, argv, argc)) { *out = TY_POLY; return 1; }
    *out = argc >= 2 ? TY_POLY_ARRAY : infer_type(c, argv[0]);
    return 1;
  }
  if (ko->result == BOPR_ARG0 && argc == 1) { *out = infer_type(c, argv[0]); return 1; }
  if (ko->result == TY_VOID) { *out = TY_NIL; return 1; }
  return 0;
}

static int infer_receiverless_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* `Kernel.sleep(x)` with its receiver dropped (desugar_kernel_recv) is
     Kernel's: no method of self's answers it, as comp_self_call_mi says */
  int kernel = nt_int(nt, id, "kernel_recv", 0) || (recv >= 0 && cplan_send_kernel_fn(c, id));
  /* (a send whose target is Kernel's function is the bare call, as `Kernel.name` is) */
  if (kernel) recv = -1;
  /* implicit-self call inside an instance method */
  if (recv < 0 && !kernel) {
    Scope *self = comp_scope_of(c, id);
    /* (not a block an instance_exec runs on a boxed or rebound non-object self, whose candidates answer below) */
    if (self->class_id >= 0 && ie_class_of(c, id) == -1 && !ie_rebound_node(c, id)) {
      /* inside a class method self is the class, so its class methods come
         first, as comp_self_call_mi and the inline splice resolve the call:
         an instance method or reader of the same name stood in for
         `def self.go` and typed the call by the wrong body */
      if (self->is_cmethod && !sp_streq(name, "new")) {
        int cmi = call_target(c, id, self->class_id, name, CT_CMETHOD, NULL);
        if (cmi >= 0) { *out = an_self_call_ret(c, self, name, cmi, id); return 1; }
      }
      { MethodLookup rml2 = { .def_class = -1 };
        int rdcls2 = -1;
        if (call_attr_target(c, -1, self->class_id, name, 0, &rml2)) {
          rdcls2 = rml2.def_class;
          const char *rname2 = comp_resolve_alias(c, self->class_id, name);
          ClassInfo *rci2 = (rdcls2 >= 0 && rdcls2 < c->nclasses) ? &c->classes[rdcls2] : &c->classes[self->class_id];
          int iv = comp_attr_ivar_index(rci2, rname2);
          if (iv >= 0) {
            /* a def in a subclass overrides the reader for that subclass */
            TyKind rt2 = ivar_value_ty(rci2, iv);
            int base_mi2 = call_target(c, id, self->class_id, name, 0, NULL);
            for (int k = 0; k < c->nclasses; k++) {
              if (k == self->class_id || !is_descendant(c, k, self->class_id)) continue;
              int kmi = call_target(c, id, k, name, 0, NULL);
              if (kmi < 0 || kmi == base_mi2) continue;
              if (g_plan_check) an_user_call_record(c, id, kmi, UC_POLY, k);
              TyKind kr = (TyKind)c->scopes[kmi].ret;
              if (kr != TY_UNKNOWN && kr != rt2) rt2 = ty_unify(rt2, kr);
            }
            if (g_plan_check && nt_ref(nt, id, "block") >= 0) {
              const CallPlan p = cplan_user_fresh(c, id);
              if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
            }
            { *out = rt2; return 1; }
          }
        }
      }
      /* bare `new` inside a class method returns an instance of self's
         class, or what the class's own `self.new` the call reaches answers
         (cplan_user_new: a version entry's arm reaches its version), one
         in that `self.new` itself too, which calls itself as Ruby does */
      if (self->is_cmethod && is_new_name(name)) {
        int un = cplan_user_new(c, id, self->class_id);
        if (un >= 0) { *out = an_self_call_ret(c, self, name, un, id); return 1; }
        if (g_plan_check) {
          const CallPlan p = cplan_user_fresh(c, id);
          if (p.mi >= 0) an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
        }
        *out = ty_object(self->class_id); return 1;
      }
      /* a class method's self is the class: of the instance methods on its
         chain only Object's and Module's are its own (comp_self_call_mi) */
      int mi = self->is_cmethod ? comp_class_self_inst_mi(c, id, self->class_id, name)
                                : call_target(c, id, self->class_id, name, 0, NULL);
      if (mi < 0 && self->is_cmethod)
        mi = call_target(c, id, self->class_id, name, CT_CMETHOD, NULL);
      if (mi >= 0) { *out = an_self_call_ret(c, self, name, mi, id); return 1; }
      /* A reopened Object's method is every object's: a bare call to it from
         an instance method reaches it with self as the receiver (the codegen
         boxes self for it), so the call answers the method's return. Below
         the builtin surface, as Ruby's lookup puts Object last. */
      if (mi < 0 && !self->is_cmethod) {
        int oc = comp_core_class(c, CORE_OBJECT);
        int omi = oc >= 0 && oc != self->class_id ? call_target(c, id, oc, name, 0, NULL) : -1;
        if (omi >= 0 && cplan_self_root_override(c, id, self->class_id, omi)) {
          *out = dispatch_ret_over(c, self->class_id, name, 0, omi, an_user_call(c, id, omi, UC_INST, self->class_id), id);
          return 1;
        }
        if (omi >= 0) { *out = c->scopes[omi].ret; return 1; }
      }
      /* Method defined only in descendants (not in base chain): unify the
         return types of all descendant implementations -- codegen emits a
         cls_id virtual dispatch for exactly this shape, so leaving the node
         UNKNOWN made emit_boxed discard the dispatch's value through the
         effect-comma nil (a Comparable base <=> over int/float subclass
         keys compared nil, #3237). Instance methods included. */
      {
        TyKind r = TY_UNKNOWN; int found = 0;
        int nd = 0; const int *ds = comp_descendants(c, self->class_id, &nd);
        for (int di = 0; di < nd; di++) {
          int k = ds[di];
          int dmi = call_target(c, id, k, name, CT_OWN | (self->is_cmethod ? CT_CMETHOD : 0), NULL);
          if (dmi < 0) continue;
          if (!found) an_user_call_record(c, id, dmi, self->is_cmethod ? UC_CMETH : UC_INST, self->class_id);
          r = found ? ty_unify(r, (TyKind)c->scopes[dmi].ret) : (TyKind)c->scopes[dmi].ret;
          found = 1;
        }
        if (found) { *out = r; return 1; }
      }
    }
  }

  /* bare call inside a module/class body -> class method of that module/class.
     The scope walk records the enclosing class body per node in node_cbody[id]
     (a bare module-body cmethod call, e.g. `take(mk)` where mk is
     `def self.mk`). */
  if (recv < 0 && !kernel) {
    int cbody = self_class_body(c, id);
    if (cbody >= 0) {
      int smi = call_target(c, id, cbody, name, CT_CMETHOD, NULL);
      if (smi >= 0) { *out = an_user_call(c, id, smi, UC_CMETH, cbody); return 1; }
      if (argc == 0 && comp_class_anonymous(c, cbody) && is_name_reader(name))
        { *out = TY_STRING; return 1; }
    }
  }
  /* bare call inside an instance_eval/exec block: dispatch on receiver class */
  if (recv < 0 && !kernel) {
    int iec = ie_class_of(c, id);
    if (iec >= 0) {
      int imi = call_target(c, id, iec, name, 0, NULL);
      if (imi >= 0) { *out = an_user_call(c, id, imi, UC_IE, iec); return 1; }
      TyKind at;
      if (argc == 0 && attr_reader_ty(c, iec, name, &at)) { *out = at; return 1; }
    }
    int pk[64], npk = ie_poly_classes_at(c, id, pk, 64);
    TyKind pr = TY_UNKNOWN;
    for (int i = 0; i < npk; i++) {
      int imi = call_target(c, id, pk[i], name, 0, NULL);
      TyKind t, at;
      /* (an accessor answers as the one-class arm above takes it) */
      if (imi >= 0) t = method_call_ret(c, imi, id);
      else if (argc == 0 && attr_reader_ty(c, pk[i], name, &at)) t = at;
      else continue;
      pr = pr == TY_UNKNOWN ? t : ty_unify(pr, t);
    }
    if (pr != TY_UNKNOWN) {
      /* For a Kernel method overridden by one or more candidate classes (e.g.
         format on Inner beside Kernel#format on nil/Other), unify with Kernel's
         return type so the poly instance_eval slot holds both arms. */
      TyKind kr = TY_UNKNOWN;
      if (ie_kernel_global(name) && infer_kernel_fallback_ret(c, id, nt, name, argc, argv, &kr) && kr != TY_UNKNOWN)
        pr = ty_unify(pr, kr);
      *out = pr; return 1;
    }
  }
  if (infer_kernel_conv_recv(c, id, nt, name, recv, argc, argv, out)) return 1;

  /* user-defined free-function call (no receiver) */
  if (recv < 0) {
    int mi = call_target(c, id, -1, name, CT_TOP | CT_INCLUDED, NULL), fvia = UC_TOP;
    if (mi >= 0 && c->scopes[mi].class_id >= 0 && !c->scopes[mi].is_cmethod) fvia = UC_INCLUDED;   /* (a module main extends or Object includes) */
    /* in a block run by instance_eval, the receiver's own method answers
       before a top-level def of the same name (#7213) */
    { int iec = ie_class_of(c, id);
      if (mi >= 0 && iec >= 0 && iec < c->nclasses && call_target(c, id, iec, name, 0, NULL) >= 0) mi = -1; }
    if (mi < 0) { mi = call_target(c, id, -1, name, CT_INCLUDED, NULL); fvia = UC_INCLUDED; }
    if (mi >= 0) { *out = an_user_call(c, id, mi, fvia, fvia == UC_TOP ? -1 : c->scopes[mi].class_id); return 1; }
    if (infer_kernel_bare(c, id, nt, name, argc, argv, out)) return 1;
  }
  return 0;
}

/* A method the program defines on the receiver (a class method, a Struct's member, a reopened builtin's method) and instance-variable reflection (infer_call_inner's rules, in their order) */
/* Does a reopening of the receiver's builtin class answer call id with a
   method of its own, as infer_user_method_call's reopen lookup finds it? */
int an_builtin_reopen_answers(Compiler *c, int id, const char *name, int recv, TyKind rt, int bonly) {
  if (recv < 0 || bonly || !name) return 0;
  /* (an empty `{}` or `[]` has no element types yet, and so no kind, while the inference asks: it is a Hash or an
     Array all the same, whose reopening's `dup` answers `{}.dup`) */
  int core = core_of_type(rt);
  if (core < 0 && nt_kind(c->nt, recv) == NK_HashNode) core = core_of_type(TY_POLY_POLY_HASH);
  if (core < 0 && nt_kind(c->nt, recv) == NK_ArrayNode) core = core_of_type(TY_POLY_ARRAY);
  if (core < 0) return 0;
  int ci = comp_core_class(c, core);
  int mi = ci >= 0 ? call_target(c, id, ci, name, 0, NULL) : -1;
  return mi >= 0 && !cplan_reopen_runs_builtin(c, id, mi);
}
static int infer_user_method_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, int bonly, TyKind *out) {
  /* The plan keeps an operator override's value alongside the builtin's
     Boolean answer, independently for every receiver arm. */
  TyKind protocol_ret = bonly || an_builtin_only ? TY_UNKNOWN : cplan_poly_operator_ret(c, id);
  if (protocol_ret != TY_UNKNOWN) {
    const CallPlan p = cplan_user_fresh(c, id);
    an_user_call_record(c, id, p.mi, p.via, p.owner_ci);
    *out = protocol_ret; return 1;
  }

  /* Class.cmethod(...) / M::Sub.cmethod(...) -> the class method's return type.
     method_call_ret, not the raw scope ret: a tail-yield class method carries
     THIS call site's block value (the instance/implicit-self arms already
     route through it; the raw ret is the first site's type and a diverging
     second site miscompiled through it). */
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    int sci = self_class_static_ci(c, recv);
    if (sci < 0 && rk == NK_SelfNode) sci = class_body_self_ci(c, recv);   /* a class body's self */
    if (sci >= 0 || (nt_is_const_ref_kind(rk))) {
      int ci = sci >= 0 ? sci : const_node_class_index(c, recv);
      if (ci >= 0) {
        int mi = module_const_class_cmethod(c, id, ci, name);
        if (mi >= 0) { *out = an_user_call(c, id, mi, UC_CMETH, c->scopes[mi].class_id); return 1; }
        mi = call_target(c, id, ci, name, CT_CMETHOD, NULL);
        if (mi >= 0) { *out = an_user_call(c, id, mi, UC_CMETH, ci); return 1; }
      }
      int rmi = class_reopen_cmethod(c, id, recv, name);
      if (rmi >= 0) { *out = an_user_call(c, id, rmi, UC_CMETH, c->scopes[rmi].class_id); return 1; }
    }
    /* obj.class.cmeth(...) -> unify class method return types across hierarchy */
    if (rk == NK_CallNode &&
        nt_name_is(nt, recv, SYM_CLASS)) {
      int robj = nt_ref(nt, recv, "receiver");
      TyKind rrt = robj >= 0 ? infer_type(c, robj) : TY_UNKNOWN;
      if (ty_is_object(rrt)) {
        int cid = ty_object_class(rrt);
        int mi = call_target(c, id, cid, name, CT_CMETHOD, NULL);
        if (mi >= 0) {
          TyKind r = (TyKind)c->scopes[mi].ret;
          for (int k = 0; k < c->nclasses; k++) {
            int _desc = 0;
            for (int _p = c->classes[k].parent; _p >= 0; _p = c->classes[_p].parent)
              if (_p == cid) { _desc = 1; break; }
            if (!_desc) continue;
            int kmi = call_target(c, id, k, name, CT_OWN | CT_CMETHOD, NULL);
            if (kmi >= 0) r = ty_unify(r, (TyKind)c->scopes[kmi].ret);
          }
          { *out = r; return 1; }
        }
        TyKind sgt;
        if (!class_has_subclass(c, cid) && sg_accessor_type(c, id, cid, name, &sgt)) { *out = sgt; return 1; }
      }
    }
  }

  /* Struct instance methods */
  if (recv >= 0 && ty_is_object(rt) && c->classes[ty_object_class(rt)].is_struct &&
      /* a method written in the Struct.new / Data.define block overrides the
         generated one of that name, so its own return type is the answer
         (#3794), and so does a member accessor: Struct.new(:members) reads
         the member, not the member names -- mirrors the same guard in the
         emitter */
      !call_answers(c, -1, ty_object_class(rt), name, 0, NULL)) {
    ClassInfo *sc = &c->classes[ty_object_class(rt)];
    if (sp_streq(name, "with") && sc->is_data) { *out = rt; return 1; }  /* copy-update returns the same type */
    if (sp_streq(name, "to_a") || sp_streq(name, "values") ||
        sp_streq(name, "deconstruct") || sp_streq(name, "members")) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "to_h")) {
      int block = nt_ref(nt, id, "block");
      if (block >= 0) {
        /* to_h { |k,v| [nk, nv] }: hash type from the block's pair */
        int bbody = nt_ref(nt, block, "body");
        int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
        int last = bn > 0 ? bb[bn - 1] : -1;
        if (last >= 0 && nt_kind(nt, last) == NK_ArrayNode) {
          int en = 0; const int *els = nt_arr(nt, last, "elements", &en);
          if (en == 2) {
            TyKind kt = infer_type(c, els[0]), vt = infer_type(c, els[1]);
            if (kt == TY_SYMBOL) { *out = TY_SYM_POLY_HASH; return 1; }
            if (kt == TY_STRING && vt == TY_STRING) { *out = TY_STR_STR_HASH; return 1; }
            if (kt == TY_STRING) { *out = TY_STR_POLY_HASH; return 1; }
            TyKind h = ty_hash_of(kt, vt);
            /* the key is not a String here, so the string-keyed fallback would
               have put whatever the block answers into a const char * slot
               (#3602) */
            { *out = h != TY_UNKNOWN ? h : TY_POLY_POLY_HASH; return 1; }
          }
        }
        /* a block value no pair literal: its pairs are taken apart at run
           time, any kind of key */
        if (last >= 0) { *out = TY_POLY_POLY_HASH; return 1; }
      }
      { *out = TY_SYM_POLY_HASH; return 1; }
    }
    if (is_len_alias(name) && argc == 0) {
      /* a member of that name wins: its generated reader is the method */
      const char *szn = ivar_name_of(name);
      if (comp_inst_ivar_index(sc, szn) < 0) { *out = TY_INT; return 1; }
    }
    if (sp_streq(name, "values_at")) { *out = TY_POLY_ARRAY; return 1; }   /* no keys selects nothing */
    if (sp_streq(name, "hash") && argc == 0) {
      /* a member of that name wins, like size/length above (#4190) */
      const char *hn2 = ivar_name_of(name);
      if (comp_inst_ivar_index(sc, hn2) < 0) { *out = TY_INT; return 1; }
    }
    if (sp_streq(name, "deconstruct_keys") && argc == 1) {
      /* nil, or Symbols written out, key the answer by Symbol; any other
         keys (a String, an index, an Array read at run time) are kept as
         given, so the Hash takes any key */
      int symk = nt_kind(nt, argv[0]) == NK_NilNode || infer_type(c, argv[0]) == TY_NIL;
      if (nt_kind(nt, argv[0]) == NK_ArrayNode) {
        int en = 0; const int *els = nt_arr(nt, argv[0], "elements", &en);
        symk = 1;
        for (int e = 0; e < en; e++) if (nt_kind(nt, els[e]) != NK_SymbolNode) symk = 0;
      }
      *out = symk ? TY_SYM_POLY_HASH : TY_POLY_POLY_HASH; return 1;
    }
    if (is_dig_name(name) && argc >= 1) {
      if (nt_argv_has_splat(nt, argv, argc)) { *out = TY_POLY; return 1; }
      ClassInfo *owner = sc;
      int leaf = struct_dig_member(c, &owner, argv, argc, NULL);
      if (leaf >= 0) { *out = owner->ivar_types[leaf]; return 1; }
      int mi = struct_member_idx(c, sc, argv[0]);
      if (mi >= 0) {
        TyKind mt = sc->ivar_types[mi];
        /* dig(member, key, ...): index into the member's container */
        if (ty_is_hash(mt) && argc == 2) { *out = ty_hash_val(mt); return 1; }
        if (ty_is_array(mt) && argc == 2) { *out = ty_array_elem(mt); return 1; }
        { *out = TY_POLY; return 1; }
      }
      /* a key no literal member matches resolves at run time (#3849) */
      { *out = TY_POLY; return 1; }
    }
    if (sp_streq(name, "[]") && argc == 1) {
      /* struct[:sym] or struct[int]: return specific member type if known */
      int mi = struct_member_idx(c, sc, argv[0]);
      if (mi >= 0) { *out = sc->ivar_types[mi]; return 1; }
      /* integer index: try to resolve literal */
      NodeKind kk = nt_kind(nt, argv[0]);
      if (kk == NK_IntegerNode) {
        long long idx = (long long)nt_int(nt, argv[0], "value", 0);
        if (idx < 0) idx += (long long)sc->nmembers;
        if (idx >= 0 && idx < sc->nmembers) { *out = sc->ivar_types[(int)idx]; return 1; }
      }
      { *out = TY_POLY; return 1; }
    }
    /* `s[k] = v` answers v (a literal member name was rewritten to the
       member's writer); a nil, which has no C value of its own, boxed. The
       first member's type answered it, and a nil or a value of another
       type did not fit the C the call's value was read into. */
    if (is_index_assign(name) && argc == 2) {
      TyKind vt = infer_type(c, argv[1]);
      *out = vt == TY_NIL || vt == TY_UNKNOWN || vt == TY_VOID ? TY_POLY : vt;
      return 1;
    }
  }

  /* built-in class reopening: look up user-defined methods on scalar built-in
     types -- not for an alias that captured the builtin (builtin_only), nor
     for a versioned entry's else arm pinned to the builtin
     (cplan_pinned_builtin), which codegen emits from the builtin's row and
     whose row the lookup below records */
  if (recv >= 0 && !bonly && !cplan_builtin_call(c, id) && !cplan_pinned_builtin(c, id)) {
    /* true and false: each value's own class's method, or the builtin's
       where its class has none; one answer where they agree, else boxed */
    int tmi, fmi;
    if (rt == TY_BOOL && !an_builtin_reading(recv) && cplan_bool_sides(c, id, &tmi, &fmi)) {
      int mi = tmi >= 0 ? tmi : fmi;
      TyKind t = an_user_call(c, id, mi, UC_REOPEN, c->scopes[mi].class_id);
      int other = tmi >= 0 ? fmi : tmi;
      TyKind o = other >= 0 ? method_call_ret(c, other, id) : an_builtin_answer(c, id);
      *out = o == t || o == TY_UNKNOWN || o == TY_VOID ? t : TY_POLY;
      return 1;
    }
    int oc_cn = -1;
    switch (rt) {
    case TY_STRING: case TY_INT: case TY_FLOAT:
    case TY_SYMBOL: case TY_RANGE: case TY_TIME:
    case TY_THREAD: case TY_FIBER: case TY_ENUMERATOR:
    case TY_RANDOM: case TY_IO: case TY_CLASS: case TY_MATCHDATA:
      oc_cn = core_of_type(rt); break;
    case TY_STR_RANGE: case TY_FLOAT_RANGE:
      if (g_range_self_boxed) oc_cn = CORE_RANGE;
      break;
    default: break;
    }
    if (oc_cn >= 0) {
      int oc_ci = rt == TY_IO ? io_reopen_class(c, id, name) : comp_core_class(c, oc_cn);
      if (oc_ci >= 0) {
        int oc_mi = call_target(c, id, oc_ci, name, 0, NULL);
        if (oc_mi >= 0 && rt == TY_IO && cplan_io_result(c, id, name).mixed) { *out = an_planned_call_ret(c, id, TY_POLY); return 1; }
        if (oc_mi >= 0 && !cplan_reopen_runs_builtin(c, id, oc_mi)) { *out = an_user_call(c, id, oc_mi, UC_REOPEN, oc_ci); return 1; }
      }
    }
  }

  /* instance_variable_get(:@x) on a POLY receiver: unify @x's declared type
     across every instantiated class that has the slot (all the same concrete
     type -> that type; mixed or none -> poly). Without this the call fell
     through to an unrelated rule and inferred a bogus type, so the whole
     chain was silently dropped. Codegen dispatches on cls_id per class. */
  /* the same reflection on an exception: one of the program's exception
     classes answers from its layout, a builtin one from the runtime's map,
     which holds any value, so a read is boxed */
  if (recv >= 0 && rt == TY_EXCEPTION && sp_streq(name, "instance_variable_get") && argc == 1 &&
      !exc_class_defines(c, id, name)) {
    *out = TY_POLY; return 1;   /* a literal name, or a computed one (#8219) */
  }
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "instance_variable_get") && argc >= 1) {
    NodeKind a0k = nt_kind(nt, argv[0]);
    /* a class of the program's that defines the method answers it: anything,
       beside the layout's read, so the call is boxed */
    if (poly_recv_defines(c, id, name)) { *out = TY_POLY; return 1; }
    /* a computed name: whichever field it names when it runs, boxed (#8219) */
    if (argc == 1 && !nt_is_str_or_sym_kind(a0k)) { *out = TY_POLY; return 1; }
    if (nt_is_str_or_sym_kind(a0k)) {
      const char *sym = a0k == NK_SymbolNode
                          ? nt_str(nt, argv[0], "value") : nt_str(nt, argv[0], "content");
      if (sym && sym[0] == '@') {
        TyKind uni = TY_UNKNOWN;
        for (int ci = 0; ci < c->nclasses; ci++) {
          if (!c->classes[ci].instantiated && !class_value_escapes(c, ci) &&
              ci != c->toplevel_class) continue;
          int iv = comp_ivar_index(&c->classes[ci], sym);
          if (iv < 0 || (c->classes[ci].is_struct && iv < c->classes[ci].nmembers)) continue;
          TyKind t = ivar_value_ty(&c->classes[ci], iv);
          if (uni == TY_UNKNOWN) uni = t;
          else if (uni != t) { uni = TY_POLY; break; }
        }
        /* A receiver without the slot answers nil. Keep a boxed answer when
           the slot representation has no nil, even if all slots agree. */
        const TyTraits *tr = ty_traits_of(uni);
        if (uni != TY_UNKNOWN && !ty_is_object(uni) && (!tr || (!tr->nil && !tr->null_is_nil))) uni = TY_POLY;
        /* a bare Object can hold any value there (sp_Object_ivar_get), as
           can the table a computed instance_variable_set fills (#8219) */
        if (uni != TY_UNKNOWN && (an_program_news_object(c) || comp_any_computed_ivar_set(c))) uni = TY_POLY;
        { *out = uni == TY_UNKNOWN ? TY_POLY : uni; return 1; }
      }
      { *out = TY_POLY; return 1; }
    }
  }
  /* remove_instance_variable on a POLY receiver: the value the class that
     holds the ivar removed, boxed (emit_poly_ivar_remove) */
  if (recv >= 0 && (rt == TY_POLY || (rt == TY_EXCEPTION && !exc_class_defines(c, id, name))) &&
      is_ivar_remove_name(name) && argc == 1 && nt_ref(nt, id, "block") < 0 && nt_is_str_or_sym_kind(nt_kind(nt, argv[0])))
    { *out = TY_POLY; return 1; }
  /* instance_variable_defined? and instance_variables on a POLY receiver:
     answered per class, a bare Object from its own table */
  if (recv >= 0 && (rt == TY_POLY || (rt == TY_EXCEPTION && !exc_class_defines(c, id, name))) &&
      sp_streq(name, "instance_variable_defined?") && argc == 1) {
    /* a literal name, or a computed one (#8219); a class's own method of the
       name answers what it likes */
    { *out = poly_recv_defines(c, id, name) ? TY_POLY : TY_BOOL; return 1; }
  }
  if (recv >= 0 && (rt == TY_POLY || (rt == TY_EXCEPTION && !exc_class_defines(c, id, name))) &&
      sp_streq(name, "instance_variables") && argc == 0 &&
      nt_ref(nt, id, "block") < 0)
    { *out = poly_recv_defines(c, id, name) ? TY_POLY : TY_POLY_ARRAY; return 1; }

  /* The row supplies the answer (a set's is its value, BOPR_ARG1). A
     builtin class's own ivar access answers the row's whatever the receiver
     kind, and a read of a value whose ivars the runtime's map can hold is
     whatever was stored, once the program can store one. */
  if (recv >= 0 && (ty_builtin_ivar_less(rt) || is_bivar_access(name)) && cplan_core_method(c, id, CORE_OBJECT, name) < 0) {
    const BuiltinOp *op = an_bop_find(c, id, BOP_IVAR_LESS, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && !is_bivar_access(name) && op->result == TY_NIL && c->bivar_table && ty_bivar_keyed(rt))
      { *out = TY_POLY; return 1; }
    if (op) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }

  /* define_singleton_method(:m) { } that register_singleton_defs resolved
     answers the method's name, as CRuby's does */
  if (recv >= 0 && argc == 1 && sp_streq(name, "define_singleton_method") &&
      nt_str(nt, id, "sg_resolved") &&
      (nt_kind(nt, argv[0]) == NK_SymbolNode || nt_kind(nt, argv[0]) == NK_StringNode))
    { *out = TY_SYMBOL; return 1; }

  /* ...and on a class value, the value written, boxed: the class arm
     stores it in whichever class's slot the receiver has, or the runtime's
     map (emit_class_ivar_arm) */
  if (recv >= 0 && rt == TY_CLASS && sp_streq(name, "instance_variable_set") && argc == 2 &&
      nt_is_str_or_sym_kind(nt_kind(nt, argv[0]))) {
    int ncm = 0;
    comp_cmethod_candidates(c, name, &ncm);
    if (!ncm) { *out = TY_POLY; return 1; }
  }
  /* instance_variable_set(:@x, v) on a POLY receiver answers v, boxed (the
     codegen twin stores it per class) */
  if (recv >= 0 && (rt == TY_POLY || (rt == TY_EXCEPTION && !exc_class_defines(c, id, name))) &&
      sp_streq(name, "instance_variable_set") && argc == 2) {
    *out = TY_POLY; return 1;   /* a literal name, or a computed one (#8219) */
  }

  /* nil? on a pointer-backed Enumerator: bool (NULL-as-nil test) */
  if (recv >= 0 && argc == 0 && sp_streq(name, "nil?") && rt == TY_ENUMERATOR)
    { *out = TY_BOOL; return 1; }

  /* frozen? on an immutable value type: constantly-true bool */
  if (recv >= 0 && argc == 0 && sp_streq(name, "frozen?") &&
      (rt == TY_INT || rt == TY_FLOAT || rt == TY_SYMBOL || rt == TY_BOOL ||
       rt == TY_NIL || rt == TY_RANGE || rt == TY_COMPLEX || rt == TY_RATIONAL ||
       rt == TY_BIGINT)) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    *out = op && op->result != TY_UNKNOWN ? bop_result(op, rt) : TY_BOOL;
    return 1;
  }
  return 0;
}

/* A Method or Proc object (method(:x), bind_call, composition, call), with a boxed Time's strftime, which sits between them (infer_call_inner's rules, in their order) */
static int infer_method_proc_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* method(:sym) / <recv>.method(:sym) -> a bound Method object */
  if (name && sp_streq(name, "method") && method_sym_arg(c, id) != NULL &&
      (cplan_builtin_call(c, id) || !method_user_override_recv(c, id))) { *out = TY_METHOD; return 1; }
  /* `k.instance_method(:m).bind_call(obj, args)` on a Class value known only
     at run time: whichever class k holds binds its own `m`, each arm boxing
     its answer. */
  if (recv >= 0 && argc >= 1 && sp_streq(name, "bind_call") &&
      class_value_instance_method_sym(c, recv))
    { *out = TY_POLY; return 1; }
  /* ...and its bind (emit_bind_held): a Method, boxed (no one target to type it by) */
  if (recv >= 0 && argc == 1 && rt == TY_POLY && sp_streq(name, "bind") && an_program_builds_methods(c) &&
      !an_user_defines_method(c, name))
    { *out = TY_POLY; return 1; }
  /* ...and on a boxed UnboundMethod (emit_bind_call_held): whichever method it holds answers, boxed */
  if (recv >= 0 && argc >= 1 && rt == TY_POLY && sp_streq(name, "bind_call") && an_program_builds_methods(c) &&
      !an_user_defines_method(c, name))
    { *out = TY_POLY; return 1; }

  /* <method>.call(args) / [] / bind_call(obj, args) -> the target's return
     type (bind_call = bind(obj).call(args), #3246). */
  if (recv >= 0 && rt == TY_METHOD &&
      (is_call_alias(name) ||
       (sp_streq(name, "===") && argc >= 1) ||
       (sp_streq(name, "bind_call") && argc >= 1))) {
    CallPlan p = cplan_method_call(c, id);
    int mi = p.dispatch == CP_SWITCH ? -1 : p.mi;
    if (mi >= 0) {
      if (g_plan_check) an_user_call_record(c, id, mi, p.via, p.owner_ci);
      /* (a target whose answer has not settled answers nothing yet: an
         Integer guessed here stayed in a global the write typed from it,
         where the method came to answer an Array) */
      *out = c->scopes[mi].ret; return 1;
    }
    /* Unresolved target -- a Method that arrived through a parameter or a
       slot, or a typed-array adapter (`<array>.method(:op)`) with no target
       scope. The value is whatever the target answers, boxed by the return
       kind its bind site stamped, so the call yields poly (#4445); the
       adapter's kind is stamped from method_obj_adapter_ret at the bind site.
       Reading the raw sp_int as an Integer answered a String's pointer.
       Under promote it was always poly: every method is poly-signatured
       there. */
    { *out = TY_POLY; return 1; }
  }
  if (recv >= 0 && rt == TY_METHOD) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* A Method read out of a container answers these from its sp_BoundMethod;
     the value is boxed, so the call is poly (#3692). */
  if (recv >= 0 && argc == 0 && infer_type(c, recv) == TY_POLY &&
      sp_streq(name, "owner") && !an_user_defines_or_reads(c, name))
    { *out = TY_POLY; return 1; }
  /* (and #original_name, a Symbol; a value that is no Method raises) */
  if (recv >= 0 && argc == 0 && infer_type(c, recv) == TY_POLY &&
      sp_streq(name, "original_name") && !an_user_defines_or_reads(c, name))
    { *out = TY_SYMBOL; return 1; }
  /* proc << / >> a Proc read out of a container: a composed Proc (#3655) */
  if (recv >= 0 && argc == 1 && (is_shift_op(name))) {
    TyKind crt = infer_type(c, recv), cat = infer_type(c, argv[0]);
    /* a curried Proc composes like the proc it stands for (#3864) */
    int cr_p = (crt == TY_PROC || crt == TY_CURRY), ca_p = (cat == TY_PROC || cat == TY_CURRY);
    if ((cr_p && (ca_p || cat == TY_POLY)) ||
        (ca_p && crt == TY_POLY && sp_streq(name, ">>")))
      { *out = TY_PROC; return 1; }
    /* a statically non-callable operand still types as the composition:
       the codegen arm raises CRuby's TypeError (callable object is
       expected) in its place. A program that reopens a builtin with its
       own #call disarms the rule -- 5.call works there, so composing a 5
       must too. */
    if ((cr_p || crt == TY_METHOD) && ty_never_callable(cat) &&
        !an_user_defines_or_reads(c, "call"))
      { *out = TY_PROC; return 1; }
  }
  if (recv >= 0 && rt == TY_PROC) {
    const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* Klass.instance_method(:m) -> an (unbound) method object; #bind re-binds
     (#2676); bare in a class method, the class's own (method_obj_lookup) */
  if (sp_streq(name, "instance_method") && method_sym_arg(c, id) != NULL &&
      (method_obj_target_mi(c, id) >= 0 || cplan_missing_instance_class(c, id) >= 0 ||
       (recv >= 0 && cplan_instance_bind_call(c, id) && cplan_boxed_instance_name(c, id, name, rt, argc)))) {
    /* The immediate receiver is an UnboundMethod even when the class
       switch picks its body. An unrelated bind_call cannot own it. */
    *out = TY_METHOD;
    return 1;
  }
  /* Method#receiver is the bound receiver (#2701) */
  if (recv >= 0 && rt == TY_METHOD && argc == 0 && sp_streq(name, "receiver")) {
    int mn = method_receiver_lookup(c, recv);
    int mrecv = mn >= 0 ? nt_ref(nt, mn, "receiver") : -1;
    if (mrecv >= 0) { *out = infer_type(c, mrecv); return 1; }
    /* (one whose lookup the program does not tell, a loop's `sm = sm.super_method`: the Method's own, boxed) */
    *out = TY_POLY; return 1;
  }
  /* <poly>.call(args): a boxed Proc publishes its result through the boxed
     return slot, so the value is genuinely dynamic -- type it poly and let
     the call site read the slot intact (unboxing to int truncated an array
     or string result to garbage). A boxed slot may hold a Proc regardless
     of whether some user class defines `call` (the poly dispatch's callable
     pre-arm routes it through the callable machinery), so the result stays
     dynamic even then; the user methods' return type must not constrain it.
     Proc#yield is the same call. */
  if (recv >= 0 && rt == TY_POLY &&
      (sp_streq(name, "call") || sp_streq(name, "()") || sp_streq(name, "yield")))
    { *out = TY_POLY; return 1; }

  /* strftime on a poly value that is really a Time formats to a String. A
     nilable Time (`created_at : Time?`) is held as a poly sp_RbVal, so the
     call would otherwise infer poly/unknown and the formatted string get
     discarded; the codegen poly dispatch gives it a SP_BUILTIN_TIME arm that
     formats a real Time and raises NoMethodError otherwise, so its non-raising
     result is always a String. Only when no user class supplies strftime, to
     match the codegen guard. Issue #2457 (family2 nilable value-method). */
  if (recv >= 0 && rt == TY_POLY && sp_streq(name, "strftime") && argc == 1 &&
      (infer_type(c, argv[0]) == TY_STRING || infer_type(c, argv[0]) == TY_POLY)) {   /* a boxed format converts or raises */
    int ncand = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (c->classes[k].is_native_class) {   /* bindings only (#4504) */
        if (comp_poly_arm_defines_n(c, k, name, argc)) ncand++;
        continue;
      }
      int mi = call_target(c, id, k, name, 0, NULL);
      if (mi >= 0 && argc >= c->scopes[mi].nrequired) ncand++;
    }
    if (ncand == 0) { *out = TY_STRING; return 1; }
  }

  /* proc {} / lambda {} / Proc.new {} -> a first-class Proc value */
  if (is_proc_literal(c, id)) { *out = TY_PROC; return 1; }

  /* <proc>.call(args) / .() / [] -> the proc's recorded body return type;
     Proc#=== (case/when dispatch) IS a call in CRuby */
  /* Proc#=== answers the proc's return VALUE (#3818). Typing it from the
     proc's body pins it to one shape, and a proc that arrives through a slot
     has no body to read, so the answer is boxed. */
  if (recv >= 0 && rt == TY_PROC &&
      is_call_alias(name)) {
    /* In a proc form, a call on the block parameter is the yield: the block is
       a real proc supplied per call site, so its result is poly uniformly --
       the same reason the YieldNode arm answers poly there. Typing it from any
       one site's block fixes the clone to that site (#3408). */
    { *out = proc_call_ret(c, recv); return 1; }
  }

  /* Proc composition: proc << proc / proc >> proc -> a new Proc. */
  if (recv >= 0 && rt == TY_PROC && argc == 1 &&
      (is_shift_op(name)) &&
      infer_type(c, argv[0]) == TY_PROC)
    { *out = TY_PROC; return 1; }
  return 0;
}

/* Is call id an arm of a run-time-name send (dyn_arm), for a name no builtin
   class and no program method defines, whose receiver may be an instance of a
   class with a method_missing? Such an arm is dropped, and the send's
   method_missing is called for its name, so a name ending in `?` is typed by
   no rule of its shape. */
static int dyn_arm_to_mm(Compiler *c, int id, int recv, TyKind rt) {
  if (recv < 0 || !nt_int(c->nt, id, "dyn_arm", 0)) return 0;
  /* (a name a builtin class or a program method defines is typed as before: the
     arm calls that method where the receiver has it) */
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || builtin_instance_name_known(nm) || builtin_method_known_any(nm) || builtin_object_method_known(nm) ||
      an_user_defines_method(c, nm)) return 0;
  if (ty_is_object(rt)) return call_target(c, id, ty_object_class(rt), METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0;
  if (rt != TY_POLY) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (!cls_fact_excludes(c, recv, k) && call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0) return 1;
  return 0;
}

/* A name any receiver answers by its shape: ===, the unary operators, !, respond_to?, nil?, object_id and hash, between?, match and =~, the operators (infer_operator_call), a ? predicate, a conversion, tap, then, instance_eval (infer_call_inner's rules, in their order) */
static int infer_universal_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0, TyKind *out) {
  /* A boxed receiver's `===` can be a Proc's, whose answer is the proc's
     return value rather than a boolean (#3818). Everything else boxed answers
     a boolean, which a poly slot holds just as well. */
  if (sp_streq(name, "===") && argc == 1 && recv >= 0 && rt == TY_POLY)
    { *out = TY_POLY; return 1; }
  /* /re/ === str -> match boolean */
  if (sp_streq(name, "===") && argc == 1 && recv >= 0 &&
      nt_kind(nt, recv) == NK_RegularExpressionNode)
    { *out = TY_BOOL; return 1; }
  /* Class.===(obj) is bool, but for a class method `===` of the program's
     own, which answers what it answers */
  if (sp_streq(name, "===") && argc == 1 && recv >= 0 &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      class_any_cmethod_eqq(c, id, -1, const_node_class_index(c, recv)) < 0)
    { *out = TY_BOOL; return 1; }

  if ((is_unary_sign(name)) && recv >= 0 && argc == 0) {
    if (rt == TY_STRING) { *out = TY_STRING; return 1; }  /* +str = mutable copy; -str = frozen self */
    { *out = ty_is_numeric(rt) ? rt : rt == TY_POLY ? TY_POLY : TY_UNKNOWN; return 1; }
  }
  /* unary ~: ~int -> int; ~poly -> poly when receiver may hold Regexp (Regexp#~ -> int|nil) */
  if (sp_streq(name, "~") && recv >= 0 && argc == 0 && (rt == TY_INT || rt == TY_POLY))
    { *out = (rt == TY_POLY && (cls_fact_may_hold_builtin(c, recv, CORE_REGEXP) || an_native_defines_method(c, name))) ? TY_POLY : TY_INT; return 1; }
  if (sp_streq(name, "!")) { *out = TY_BOOL; return 1; }
  if (sp_streq(name, "respond_to?") && recv >= 0) { *out = TY_BOOL; return 1; }
  if ((sp_streq(name, "method_defined?") || sp_streq(name, "const_defined?") ||
       sp_streq(name, "public_method_defined?") || sp_streq(name, "private_method_defined?") ||
       sp_streq(name, "protected_method_defined?")) && recv >= 0) { *out = TY_BOOL; return 1; }
  /* a list of instance methods on a boxed value that may hold a class (the class-value switch, cplan_poly_cls_values): an Array */
  if (recv >= 0 && rt == TY_POLY && argc <= 1 && is_instance_method_list(name) && !an_user_defines_method(c, name) &&
      !poly_recv_class_values(c, id))
    { *out = TY_POLY; return 1; }
  /* ...and its UnboundMethod (emit_boxed_class_instance_method), where the walk does not bound the receiver */
  if (recv >= 0 && cplan_boxed_instance_name(c, id, name, rt, argc) && method_obj_target_mi(c, id) < 0)
    { *out = TY_POLY; return 1; }
  /* const_get(:K) with a literal name resolves to the constant's type (codegen
     emits cst_<K>); a literal name that does not resolve raises NameError at
     runtime, so its value type is poly. A dynamic name is left unresolved. */
  if (sp_streq(name, "const_get") && recv >= 0 && argc >= 1 &&
      (nt_kind(nt, argv[0]) == NK_SymbolNode ? nt_str(nt, argv[0], "value") != NULL
                                             : nt_kind(nt, argv[0]) == NK_StringNode && nt_str(nt, argv[0], "content"))) {
    /* a CLASS or module name answers the class object itself (#3969) --
       unless a value constant of that leaf is the receiver's own */
    int cg_cls = -1;
    LocalVar *cv = const_get_literal_const(c, id, &cg_cls);
    if (cg_cls >= 0) { *out = TY_CLASS; return 1; }
    *out = cv && cv->type != TY_UNKNOWN ? cv->type : TY_POLY;
    return 1;
  }
  if (sp_streq(name, "nil?") && recv >= 0 && argc == 0) { *out = TY_BOOL; return 1; }
  /* A generated READER of this name owns it on a concrete object, as it does
     in CRuby -- Data.define(:object_id) answers the member (CRuby warns and
     defines it). Codegen's reader arm already wins there; typing the call
     Integer here split the two halves and the build stopped (#4190). */
  if ((sp_streq(name, "object_id") || sp_streq(name, "__id__")) && recv >= 0 && argc == 0) {
    if (ty_is_object(rt) &&
        call_attr_target(c, -1, ty_object_class(rt), name, 0, NULL))
      { /* fall through to the member-read rule below */ }
    /* a boxed receiver that a class's own method of the name can answer is
       typed by the dispatch's arms, not as the builtin's Integer */
    else if (rt == TY_POLY && cplan_boxed_own_arm(c, name, 0))
      { /* fall through to the dispatch's typing */ }
    else { *out = TY_INT; return 1; }
  }
  /* #hash on a primitive returns an Integer (CRuby's any_hash contract): the
     value is the receiver boxed through sp_rbval_hash_key, the same hashing the
     Hash container uses, so a user `def hash = v.hash` composes consistently. A
     concrete user object is left to its own #hash method dispatch (which may
     return any type -- honored via the sp_obj_hash_hook for keys). */
  if (sp_streq(name, "hash") && recv >= 0 && argc == 0 && !ty_is_object(rt) &&
      !(rt == TY_POLY && cplan_boxed_own_arm(c, name, 0))) { *out = TY_INT; return 1; }
  if (sp_streq(name, "between?") && argc == 2 && (rt == TY_STRING || ty_is_numeric(rt))) { *out = TY_BOOL; return 1; }
  if ((sp_streq(name, "between?") ? argc == 2 : sp_streq(name, "clamp") && (argc == 1 || argc == 2)) && ty_is_hash(rt) &&
      cplan_hash_comparable(c))
    { *out = name[0] == 'b' ? TY_BOOL : TY_POLY; return 1; }
  /* int & | ^ a Bignum operand promotes (#2422). `&` too: a negative receiver
     is sign-extended forever, so `-1 & 0xFFFFFFFFFFFFFFFF` IS that mask. */
  if (recv >= 0 && argc == 1 &&
      is_bit_op(name) &&
      infer_type(c, recv) == TY_INT && infer_type(c, argv[0]) == TY_BIGINT) { *out = TY_BIGINT; return 1; }
  if ((sp_streq(name, "match?") || sp_streq(name, "!~")) && recv >= 0) { *out = TY_BOOL; return 1; }
  if (sp_streq(name, "match") && recv >= 0 && (argc == 1 || argc == 2)) {
    NodeKind rrk = nt_kind(nt, recv), ark = argc > 0 ? nt_kind(nt, argv[0]) : NK_NONE;
    if ((rrk == NK_RegularExpressionNode) ||
        (ark == NK_RegularExpressionNode))
      /* the block form evaluates to the block's value (nil on a miss) */
      { *out = nt_ref(nt, id, "block") >= 0 ? TY_POLY : TY_MATCHDATA; return 1; }
  }
  if (sp_streq(name, "=~") && recv >= 0 && argc == 1) {
    NodeKind rrk = nt_kind(nt, recv), ark = nt_kind(nt, argv[0]);
    TyKind a0t = argc > 0 ? infer_type(c, argv[0]) : TY_UNKNOWN;
    if ((rrk == NK_RegularExpressionNode) ||
        (ark == NK_RegularExpressionNode) ||
        rt == TY_REGEX || a0t == TY_REGEX) { *out = TY_POLY; return 1; }
  }
  if (sp_streq(name, "match") && recv >= 0 && (argc == 1 || argc == 2)) {
    TyKind a0t = argc > 0 ? infer_type(c, argv[0]) : TY_UNKNOWN;
    if (rt == TY_REGEX || a0t == TY_REGEX)
      { *out = nt_ref(nt, id, "block") >= 0 ? TY_POLY : TY_MATCHDATA; return 1; }
    /* String#match with a String pattern (regexp source) -> MatchData */
    if ((ty_is_string(rt)) && a0t == TY_STRING)
      { *out = nt_ref(nt, id, "block") >= 0 ? TY_POLY : TY_MATCHDATA; return 1; }
  }
  /* /re/.source -> String, /re/.options -> Integer (compile-time constants) */
  if (recv >= 0 && argc == 0 && nt_kind(nt, recv) == NK_RegularExpressionNode) {
    if (sp_streq(name, "source")) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "options")) { *out = TY_INT; return 1; }
  }

  /* Array#intersect?(other) -> bool */
  if (recv >= 0 && argc == 1 && sp_streq(name, "intersect?") && ty_is_array(rt))
    { *out = TY_BOOL; return 1; }
  { TyKind r; if (infer_operator_call(c, id, nt, name, recv, argc, argv, rt, a0, &r)) { *out = r; return 1; } }

  /* a boxed receiver's call of a program's own Object method answers what it
     returns, whatever its name says (activesupport's Object#acts_like? gives
     respond_to?'s answer, which a class's own respond_to? may give as any
     value) */
  if (recv >= 0 && rt == TY_POLY) {
    TyKind ort;
    if (an_root_default_answers(c, id, &ort)) { *out = ort; return 1; }
    if (object_reopen_answers(c, id, &ort)) { *out = ort; return 1; }
  }
  size_t nl = strlen(name);
  /* (not a run-time-name send's arm whose receiver's class has a
     method_missing: an arm no method defines is dropped, and the send's
     method_missing is called for its name, as for a name without `?`) */
  /* (nor a respond_to? probe: its type says whether the receiver has the
     method, which the name alone does not, desugar_respond_to_probe) */
  if (nl > 0 && name[nl - 1] == '?' && !dyn_arm_to_mm(c, id, recv, rt) && !nt_int(nt, id, "rt_probe", 0)) { *out = TY_BOOL; return 1; }

  if (sp_streq(name, "to_s") || sp_streq(name, "inspect") ||
      sp_streq(name, "chr") || sp_streq(name, "to_str")) { *out = TY_STRING; return 1; }
  /* a boxed receiver's to_i/to_int in promote: see the universal-table note
     above for why this is the mode-gated one (#4688) */
  if (g_promote_mode && recv >= 0 && rt == TY_POLY && argc == 0 &&
      (is_to_integer(name))) { *out = TY_POLY; return 1; }
  if (sp_streq(name, "to_i") || sp_streq(name, "to_int") ||
      is_len_alias(name) ||
      sp_streq(name, "count") ||
      sp_streq(name, "ord") || sp_streq(name, "abs")) { *out = TY_INT; return 1; }
  if (sp_streq(name, "to_f")) { *out = TY_FLOAT; return 1; }
  if (sp_streq(name, "to_sym")) { *out = TY_SYMBOL; return 1; }

  { const BuiltinOp *vr = bop_kernel_fn_named(name);
    if (vr && vr->result == TY_VOID && recv < 0 && nt_ref(c->nt, id, "block") < 0 && !cplan_kernel_owned_in_tree(c, id)) { *out = TY_VOID; return 1; } }

  /* $stdout/$stderr.puts/print/write return nil (so a value-position use --
     an if/else arm or assignment -- unifies and boxes as nil). */
  if (recv >= 0 && (sp_streq(name, "puts") || sp_streq(name, "print") || sp_streq(name, "write") ||
                    sp_streq(name, "syswrite")) &&
      nt_kind(nt, recv) == NK_GlobalVariableReadNode) {
    const char *gv = nt_str(nt, recv, "name");
    if (gv && (is_standard_output_global(gv)))
      { *out = (is_io_write(name)) ? TY_INT : TY_NIL; return 1; }
  }

  /* tap: run block, return self */
  if (is_tap_name(name) && recv >= 0) {
    int tblk = nt_ref(nt, id, "block");
    LocalVar *blv = tap_empty_array_slot(c, tblk, recv);
    if (blv) {
      /* The tap can be inferred before the pushes in its body (#3200). */
      int bdy = nt_ref(nt, tblk, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      for (int j = 0; j < bbn; j++) infer_subtree(c, bbb[j]);
      if (ty_is_array(blv->type)) { *out = blv->type; return 1; }
    }
    *out = rt;
    return 1;
  }
  /* then / yield_self: run block, return block result -- the builtin's, not
     a program class's own method of the name, which the user-call typing
     answers (and the dispatch's, for a boxed receiver that may hold one) */
  if (is_then_alias(name) &&
      !(recv >= 0 && ty_is_object(rt) && call_target(c, id, ty_object_class(rt), name, 0, NULL) >= 0) &&
      !(recv >= 0 && rt == TY_POLY && an_user_defines_or_reads(c, name))) {
    int blk_id = nt_ref(nt, id, "block");
    /* with NO block it is an enumerator of one element, the receiver (#4028) */
    if (blk_id < 0 && nt_ref(nt, id, "arguments") < 0) { *out = TY_ENUMERATOR; return 1; }
    if (blk_id >= 0) {
      int bdy = nt_ref(nt, blk_id, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      if (bbn <= 0) { *out = TY_NIL; return 1; }
      /* Pin block param to receiver type so body inference uses the right type */
      const char *bp0 = block_param_name(c, blk_id, 0);
      Scope *bs = bp0 ? comp_scope_of(c, blk_id) : NULL;
      LocalVar *blv = (bs && bp0) ? scope_local(bs, bp0) : NULL;
      TyKind saved_blv = blv ? blv->type : TY_UNKNOWN;
      if (blv && rt != TY_UNKNOWN) lv_set_storage_type(blv, rt);
      g_infer_blv_pin++;
      TyKind result = then_block_value_ty(c, bdy, infer_type(c, bbb[bbn - 1]));
      g_infer_blv_pin--;
      if (blv) lv_set_storage_type(blv, saved_blv);
      { *out = result; return 1; }
    }
  }
  if (sp_streq(name, "instance_eval")) {
    int blk_id = nt_ref(nt, id, "block");
    if (blk_id >= 0 && ty_is_object(rt) &&
        comp_method_in_chain(c, ty_object_class(rt), "instance_eval", NULL) < 0) {
      int bdy = nt_ref(nt, blk_id, "body");
      int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
      if (bbn <= 0) { *out = TY_NIL; return 1; }
      int saved_ie = an_ie_class_id;
      an_ie_class_id = ty_object_class(rt);
      TyKind result = infer_type(c, bbb[bbn - 1]);
      an_ie_class_id = saved_ie;
      { *out = result; return 1; }
    }
    { *out = TY_POLY; return 1; }
  }
  if (sp_streq(name, "instance_exec") && rt == TY_POLY && nt_ref(nt, id, "block") >= 0) { *out = TY_POLY; return 1; }
  return 0;
}

/* arr.each.with_index(off).<terminal> / arr.each_with_index.<terminal>:
   a blockless [elem, index]-pair enumerator over an Array consumed by the
   terminal, typed as the chain emitters walk the array.
   (matz/spinel#1481 inject/reduce result; #1483 others.) */
static int infer_indexed_each_terminal(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, TyKind *out) {
  if (recv >= 0 &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_ref(nt, recv, "block") < 0) {
    int chain_arr = an_indexed_each_source(nt, recv);
    TyKind chain_at = chain_arr >= 0 ? infer_type(c, chain_arr) : TY_UNKNOWN;
    if (ty_is_array(chain_at)) {
      TyKind elem = ty_array_elem(chain_at);
      if (is_reduce_alias(name)) {
        int argc; const int *argv = nt_call_args(nt, id, &argc);
        TyKind acc = (argc > 0 && argv) ? infer_type(c, argv[0]) : elem;
        if (acc == TY_NIL) acc = TY_POLY;   /* a nil seed: boxed, as infer_array_reduce's */
        /* an empty `{}` seed is a general boxed-key/value hash builder, like
           each_with_object({}) -- not the element type (#2958) */
        if (acc == TY_UNKNOWN && argc > 0 && argv &&
            nt_kind(nt, argv[0]) == NK_HashNode) {
          int hn = 0; nt_arr(nt, argv[0], "elements", &hn);
          if (hn == 0) acc = TY_POLY_POLY_HASH;
        }
        if (acc == TY_UNKNOWN) acc = elem;
        int blk = nt_ref(nt, id, "block");
        if (blk >= 0) {
          int body = nt_ref(nt, blk, "body");
          int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
          if (bn > 0) {
            TyKind bt = infer_type(c, bb[bn - 1]);
            acc = fold_accumulator_type(acc, bt);
          }
        }
        { *out = acc; return 1; }
      }
      int blk = nt_ref(nt, id, "block");
      int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
      int bn = 0; if (body >= 0) nt_arr(nt, body, "body", &bn);
      /* The codegen path only handles the |v, i| two-param block form; gate the
         result type on it so single-param forms fall to their normal rules. */
      int two_param = blk >= 0 && !block_param_is_multi(c, blk, 0) &&
                      block_param_name(c, blk, 0) && block_param_name(c, blk, 1);
      if (two_param && (is_map_alias(name)))
        { *out = infer_map_block_ty(c, id, blk); return 1; }   /* a valued next's too, as a map's */
      if (is_to_array_alias(name) ||
          (two_param && (is_select_reject(name))))
        { *out = TY_POLY_ARRAY; return 1; }   /* an array of [element, index] pairs */
      if (blk < 0 && sp_streq(name, "to_h")) {
        /* an array of [element, index] pairs collected into {element => index};
           the block form instead maps each pair, so leave it to its own rule. */
        TyKind h = ty_hash_of(elem, TY_INT);
        { *out = h != TY_UNKNOWN ? h : TY_POLY_POLY_HASH; return 1; }
      }
      if (two_param && sp_streq(name, "count")) { *out = TY_INT; return 1; }
      if (two_param && (sp_streq(name, "any?") || sp_streq(name, "all?") || sp_streq(name, "none?")))
        { *out = TY_BOOL; return 1; }
    }
  }
  return 0;
}

/* An enumerator chain (each_slice, with_index, the each family's value form) and an object array's iterators (infer_call_inner's rules, in their order) */
/* An argument that runs no code of the program: a literal or a plain read.
   The object-array fallback copies the receiver before the call runs its
   arguments, so an argument that could change the receiver (`a.last((a.clear;
   1))`) keeps the refusal. Shared with codegen_call_recv.c. */
int oa_args_plain(const NodeTable *nt, int id) {
  int a = nt_ref(nt, id, "arguments"), n = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &n) : NULL;
  for (int i = 0; i < n; i++) {
    switch (nt_kind(nt, av[i])) {
      case NK_IntegerNode: case NK_FloatNode: case NK_SymbolNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
      case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_ConstantReadNode:
        break;
      case NK_StringNode:
        break;
      default: return 0;
    }
  }
  return 1;
}

static int infer_enum_chain_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int args, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* each_slice(n).map/collect { |...| } chain: return array of block result type.
     The blockless each_slice receiver types as TY_ENUMERATOR (a first-class
     enumerator value); the codegen fold still unrolls this chain syntactically,
     so accept that receiver type here too and keep the array result. */
  if (recv >= 0 && (rt == TY_UNKNOWN || rt == TY_ENUMERATOR) && (ty_iter_shape(name) == TY_ITER_MAP) &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is2(nt, recv, SYM_EACH_SLICE, SYM_EACH_CONS) &&
      nt_ref(nt, recv, "block") < 0) {
    int blk_es = nt_ref(nt, id, "block");
    if (blk_es >= 0) {
      int body_es = nt_ref(nt, blk_es, "body");
      int bn_es = 0; const int *bb_es = body_es >= 0 ? nt_arr(nt, body_es, "body", &bn_es) : NULL;
      { *out = ty_array_of(bn_es > 0 ? infer_type(c, bb_es[bn_es - 1]) : TY_UNKNOWN); return 1; }
    }
  }

  /* each_cons(n).with_index(off).map/collect { |...| } chain. The receiver used
     to infer TY_UNKNOWN; a blockless enum.with_index is now itself a
     materialized Enumerator, so accept that type here too -- the chain arm must
     keep winning over the generic enumerator surface. */
  if (recv >= 0 && (rt == TY_UNKNOWN || rt == TY_ENUMERATOR) &&
      (ty_iter_shape(name) == TY_ITER_MAP) &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_WITH_INDEX) &&
      nt_ref(nt, recv, "block") < 0) {
    int wi_recv = nt_ref(nt, recv, "receiver");
    if (wi_recv >= 0 && nt_kind(nt, wi_recv) == NK_CallNode &&
        nt_name_is(nt, wi_recv, SYM_EACH_CONS) &&
        nt_ref(nt, wi_recv, "block") < 0) {
      int blk_wi = nt_ref(nt, id, "block");
      if (blk_wi >= 0) {
        int body_wi = nt_ref(nt, blk_wi, "body");
        int bn_wi = 0; const int *bb_wi = body_wi >= 0 ? nt_arr(nt, body_wi, "body", &bn_wi) : NULL;
        { *out = ty_array_of(bn_wi > 0 ? infer_type(c, bb_wi[bn_wi - 1]) : TY_UNKNOWN); return 1; }
      }
    }
  }

  /* array.{map,each,select,...}.with_index(off) { |x, i| } result: map collects
     the block value (array of body type); each yields the receiver; select/reject
     filter, preserving the receiver's array type. */
  if (recv >= 0 && sp_streq(name, "with_index") &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_ref(nt, recv, "block") < 0) {
    const char *inner = nt_str(nt, recv, "name");
    int arr_recv = nt_ref(nt, recv, "receiver");
    TyKind arr_t = arr_recv >= 0 ? infer_type(c, arr_recv) : TY_UNKNOWN;
    /* an Integer Range source behaves as an int array (materialized by the
       emitter); each.with_index still yields the Range itself (#3228) */
    TyKind arr_t0 = arr_t;
    if (arr_t == TY_RANGE) arr_t = TY_INT_ARRAY;
    if (inner && ty_is_array(arr_t)) {
      if (is_map_alias(inner)) {
        int blk = nt_ref(nt, id, "block");
        if (blk >= 0) { *out = infer_map_block_ty(c, id, blk); return 1; }   /* a valued next's too, as a map's */
      }
      else if (sp_streq(inner, "each") || sp_streq(inner, "select") ||
               sp_streq(inner, "filter") || sp_streq(inner, "reject") ||
               sp_streq(inner, "take_while") || sp_streq(inner, "drop_while") ||
               sp_streq(inner, "map!") || sp_streq(inner, "collect!"))
        { *out = (arr_t0 == TY_RANGE && sp_streq(inner, "each")) ? TY_RANGE
             : arr_t; return 1; }   /* take_while/drop_while keep the element type (subset) */
    }
  }

  { TyKind r; if (infer_indexed_each_terminal(c, id, nt, name, recv, &r)) { *out = r; return 1; } }

  /* homogeneous object array (sp_PtrArray of unboxed sp_X*): the typed
     counterpart of the poly-array block below, for the narrowed TY_OBJ_ARRAY
     type. Only the ops narrow_object_arrays admits appear here. */
  if (recv >= 0 && ty_is_obj_array(rt)) {
    int ecls = ty_obj_array_class(rt);
    if ((is_element_at_alias(name)) && argc == 1) { *out = ty_object(ecls); return 1; }
    if ((is_endpoint_query(name)) && argc == 0) { *out = ty_object(ecls); return 1; }
    if (sp_streq(name, "[]=") && argc == 2) { *out = ty_object(ecls); return 1; }
    if (is_push_alias(name)) { *out = rt; return 1; }
    if (is_len_alias(name) && argc == 0) { *out = TY_INT; return 1; }
    if (sp_streq(name, "empty?") && argc == 0) { *out = TY_BOOL; return 1; }
    /* the removals: an element (NULL-encoded nil when there is none), and
       clear the array */
    if ((sp_streq(name, "pop") || sp_streq(name, "shift") || sp_streq(name, "sample")) && argc == 0) { *out = ty_object(ecls); return 1; }
    if (sp_streq(name, "delete_at") && argc == 1) { *out = ty_object(ecls); return 1; }
    if (sp_streq(name, "clear") && argc == 0) { *out = rt; return 1; }
    /* the searches: delete answers the element it takes out (NULL-encoded
       nil when none), index a position (nil when none) and count a number */
    if (nt_ref(nt, id, "block") < 0 && argc == 1) {
      if (sp_streq(name, "delete")) { *out = ty_object(ecls); return 1; }
      if (is_membership_alias(name)) { *out = TY_BOOL; return 1; }
      if (sp_streq(name, "index") || sp_streq(name, "find_index") || sp_streq(name, "count")) { *out = TY_INT; return 1; }
    }
    /* no-block comparisons (admitted by the narrowing pass only for element
       classes with `<=>`): sort keeps the array type, min/max yield an
       element (NULL-encoded nil when empty). */
    if ((is_sort_family(name)) && argc == 0) { *out = rt; return 1; }
    if ((is_minmax_query(name)) && argc == 0) { *out = ty_object(ecls); return 1; }
    /* the block iterators the narrowing pass admits (nested_row_iter_call):
       each and its kin answer the receiver, map the block's values (#4846),
       a fold its accumulator */
    { int oblk = nt_ref(nt, id, "block");
      if (oblk >= 0 && nt_kind(nt, oblk) == NK_BlockNode) {
        if (is_each_walk_or_with_index(name) && argc == 0)
          { *out = rt; return 1; }
        if ((is_map_alias(name)) && argc == 0)
          { *out = infer_map_block_ty(c, id, oblk); return 1; }
        /* a reduce or an inject folds as over any Array (#4846's walks,
           emit_reduce_block_expr binding the sp_X * element) */
        if (is_reduce_alias(name) && argc <= 1) return infer_array_reduce(c, id, rt, out);
        /* the filters: one with a bang answers the array or nil, boxed,
           and one without a bang a new array of the same class */
        if (is_select_reject_bang(name) && argc == 0) { *out = TY_POLY; return 1; }
        if ((sp_streq(name, "delete_if") || sp_streq(name, "keep_if")) && argc == 0) { *out = rt; return 1; }
        if ((is_select_alias(name) || sp_streq(name, "reject")) && argc == 0) { *out = rt; return 1; }
        /* sort_by answers a new array of the same class and sort_by! the
           array itself (a comparator's sort and sort! are answered above) */
        if ((sp_streq(name, "sort_by") || sp_streq(name, "sort_by!")) && argc == 0) { *out = rt; return 1; }
      } }
    /* An op outside that set, on an array the values route typed (#4846: a
       one-class hash's `values` is an object array whatever is done with
       it): typed as the same call on the array boxed by reference where
       the call takes a block, and on a poly array of its elements
       otherwise, which is the route the emitter takes (emit_array_call_arms).
       A mutator keeps the refusal, as the emitter does. */
    if (!bop_name_mutates(name, BOP_MUT_CONTAINER)) {
      TyKind r;
      if (nt_ref(nt, id, "block") >= 0) { if (infer_poly_call(c, id, TY_POLY, &r)) { *out = r; return 1; } }
      else if (oa_args_plain(nt, id) && infer_array_call(c, id, TY_POLY_ARRAY, &r)) { *out = r; return 1; }
    }
  }
  return 0;
}

/* An exception receiver: an exception class's methods and an exception-shaped instance's queries (infer_call_inner's rules, in their order) */
/* the call infer_exception_call re-infers on the boxed exception
   (exc_user_method_name), -1 outside it */
static int g_exc_um_infer = -1;
int an_exc_um_reentry(int id) { return id >= 0 && id == g_exc_um_infer; }
static int infer_exception_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, TyKind rt, TyKind *out) {
  /* Exception.to_tty? answers whether stderr is a terminal (#2757). */
  if (recv >= 0 && (nt_kind(nt, recv) == NK_ConstantReadNode ||
                     (nt_kind(nt, recv) == NK_ConstantPathNode &&
                      const_node_class_index(c, recv) < 0))) {
    /* by its whole path: Errno::ENOENT.to_tty? */
    const char *ecn = superclass_builtin_exc_name(c, nt, recv);
    if (ecn && is_builtin_exception_name(ecn) && sp_streq(name, "to_tty?")) { *out = TY_BOOL; return 1; }
  }

  /* exception receiver methods */
  /* A specialized rescue var is typed as the exception subclass object, but
     its exception-shaped queries still answer as on a base exception, unless
     the subclass defines its own override (#1415). */
  /* A subclass may override a reopened method. Ask the same boxed
     dispatch that will see the actual receiver before joining reopenings. */
  /* (a face on another node, the `yield.inspect` this call is the block's value of, leaves a write of an attribute
     and a read of one so written as it is) */
  if (recv >= 0 && rt == TY_EXCEPTION && (!face_active() || (face_of(recv) == TY_UNKNOWN && exc_attr_written(c, name, argc))) &&
      exc_user_method_name(c, id, name, argc)) {
    /* (the value assigned, typed outside the boxed face: it may read an exception itself) */
    int sac = 0; const int *sav = nt_call_args(nt, id, &sac);
    if (sac == 1 && exc_subclass_writes(c, name) && nt_kind(nt, sav[0]) != NK_SplatNode) {
      *out = infer_type(c, sav[0]);
      /* (an empty literal is the boxed dispatch's, the nil of `e&.code = nil` stands beside the guard's, and a Bignum
         beside the Integer `e.code ||= 2**70` reads) */
      if (an_bare_empty_container(c, sav[0]) || (*out == TY_NIL && nt_safe_nav(nt, id)) || *out == TY_BIGINT) *out = TY_POLY;
      return 1;
    }
    an_face_push(recv, TY_POLY);
    int sv_um = g_exc_um_infer; g_exc_um_infer = id;
    TyKind ut = infer_call(c, id);
    g_exc_um_infer = sv_um;
    an_face_pop();
    if (ut != TY_UNKNOWN) { *out = ut; return 1; }
  }
  /* a method a reopening of a builtin exception class defined, reached on a
     base-typed exception or on a user subclass instance whose own chain
     lacks it (`class Exception; def as_json`) */
  if (recv >= 0 && (rt == TY_EXCEPTION ||
                    (ty_is_object(rt) && class_is_exc_subclass(c, ty_object_class(rt)) &&
                     call_target(c, id, ty_object_class(rt), name, 0, NULL) < 0))) {
    /* the runtime class picks among several definers, so the call answers
       what they all do, or a boxed value when they disagree */
    int n;
    CplanExcArm *a = cplan_exc_arms(c, id, name, EXC_CALL, -1, &n);
    if (n) {
      TyKind xt = an_user_call(c, id, a[0].mi, UC_REOPEN, a[0].cls);
      for (int q = 1; q < n; q++)
        if (method_call_ret(c, a[q].mi, id) != xt) { xt = TY_POLY; break; }
      free(a);
      *out = xt;
      return 1;
    }
  }
  int exc_shaped = rt == TY_EXCEPTION ||
                   (ty_is_object(rt) && class_is_exc_subclass(c, ty_object_class(rt)) &&
                    call_target(c, id, ty_object_class(rt), name, 0, NULL) < 0);
  if (recv >= 0 && exc_shaped) {
    /* Exception#message is #to_s, so an override answering something other
       than a String carries that value out: the string-typed helper answered
       the stored message (the class name) instead (#3868). */
    if (sp_streq(name, "message") && ty_is_object(rt)) {
      int mi8 = cplan_implied_target(c, id, recv, ty_object_class(rt), "to_s", 0, NULL);
      if (mi8 >= 0 && (TyKind)c->scopes[mi8].ret != TY_STRING &&
          (TyKind)c->scopes[mi8].ret != TY_UNKNOWN)
        { *out = (TyKind)c->scopes[mi8].ret; return 1; }
    }
    /* On a receiver whose class is only known at run time, any exception in the
       program may be the one answering: when some subclass carries a non-String
       out of #message, the query is a union and rides the boxed dispatcher. */
    if (rt == TY_EXCEPTION && (is_exception_message(name)) &&
        exc_has_nonstring_msg_override(c))
      { *out = TY_POLY; return 1; }
    if (sp_streq(name, "message") || sp_streq(name, "to_s") ||
        sp_streq(name, "to_str") || sp_streq(name, "inspect") ||
        sp_streq(name, "full_message") || sp_streq(name, "detailed_message"))
      { *out = TY_STRING; return 1; }
    /* #exception answers an instance of the receiver's own class -- itself
       with no argument, a copy carrying the new message with one; #== is the
       value comparison. Neither had an arm for a user subclass instance, so
       the value was discarded into nil (#3870). */
    if (sp_streq(name, "exception") && argc <= 1) { *out = rt; return 1; }
    if ((is_eq_or_eql(name)) && argc == 1) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "class")) { *out = TY_CLASS; return 1; }  /* a Class object, carried by name */
    if (sp_streq(name, "backtrace")) { *out = TY_STR_ARRAY; return 1; }  /* empty: no frames captured */
    if (sp_streq(name, "set_backtrace") && argc == 1) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "cause")) { *out = TY_EXCEPTION; return 1; }      /* the threaded cause, nil if none */
    /* A gated accessor can fall through to the program's Object method. */
    if (rt == TY_EXCEPTION && argc == 0 && nt_ref(nt, id, "block") < 0 &&
        cplan_exc_object_method(c, id, name) >= 0) {
      /* codegen emits the accessor's row as one arm of the call, beside the
         Object method, so the call is recorded under that row */
      an_bop_find(c, id, rt, name, argc, 0);
      { *out = TY_POLY; return 1; }
    }
    if (rt == TY_EXCEPTION) {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op) { *out = bop_result(op, rt); return 1; }
    }
    if (is_object_copy(name)) { *out = rt; return 1; }  /* a copy keeps the (subclass) type */
    static const AnPolyRule AN_EXC_RULES[] = {
      { "result", 0, APR_AC_ANY, 0, TY_POLY }, { "errno", 0, APR_AC_ANY, 0, TY_POLY },
      { "name", 0, APR_AC_ANY, 0, TY_POLY }, { "path", 0, APR_AC_ANY, 0, TY_POLY },
      { "key", 0, APR_AC_ANY, 0, TY_POLY }, { "receiver", 0, APR_AC_ANY, 0, TY_POLY },
      { "args", 0, APR_AC_ANY, 0, TY_POLY }, { "reason", 0, APR_AC_ANY, 0, TY_POLY },
      { "exit_value", 0, APR_AC_ANY, 0, TY_POLY }, { "tag", 0, APR_AC_ANY, 0, TY_POLY },
      { "value", 0, APR_AC_ANY, 0, TY_POLY },
      { "private_call?", 0, APR_AC_ANY, 0, TY_BOOL }, { "success?", 0, APR_AC_ANY, 0, TY_BOOL },
      { "status", 0, APR_AC_ANY, 0, TY_POLY }, { "signo", 0, APR_AC_ANY, 0, TY_INT },
      { "signm", 0, APR_AC_ANY, 0, TY_STRING },
      { NULL, 0, 0, 0, TY_UNKNOWN }
    };
    {
      static AnPolyRuleTable exc_tbl = { .rules = AN_EXC_RULES };
      const AnPolyRule *er = an_poly_rule_find(c, &exc_tbl, name, argc, NULL, 0);
      if (er) { *out = er->ret; return 1; }
    }
    if (rt == TY_EXCEPTION && sp_streq(name, "exception")) { *out = TY_EXCEPTION; return 1; }  /* self, or a copy carrying a new message */
    if (is_class_compare(name))
      { *out = TY_BOOL; return 1; }
  }
  return 0;
}

/* A runtime value receiver, typed or boxed: Fiber, Thread, Queue, Mutex, a native object's protocol, Process::Tms and Status, OpenStruct, Enumerator (infer_call_inner's rules, in their order) */
static int infer_runtime_value_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* Fiber: builtin-op rows (builtin_ops.c) */
  if (recv >= 0 && rt == TY_FIBER) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }

  /* Object's identity protocol on the native kinds: typed from the same
     decision the codegen arm (emit_native_object_protocol) emits from, so the
     two cannot drift. A user exception subclass's own definition wins, as it
     does in the arm. */
  if (recv >= 0 && nt_ref(c->nt, id, "block") < 0 &&
      ty_object_protocol_answers(rt, argc == 1 ? infer_type(c, argv[0]) : TY_UNKNOWN, name, argc) &&
      !(rt == TY_EXCEPTION && exc_subclass_defines(c, name))) {
    /* record the kind's row of the name, so --plan-check does not report the
       call as answered without one. The answer stays by name: the arm also
       answers the kinds that have no row, and an operand no row's guard names. */
    (void)an_bop_find_arg(c, id, rt, name, argc, argv, 0);
    if (sp_streq(name, "freeze")) { *out = rt; return 1; }
    if (sp_streq(name, "to_s")) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "<=>")) { *out = TY_POLY; return 1; }   /* 0 or nil, boxed */
    { *out = TY_BOOL; return 1; }
  }

  /* Thread, Queue, Mutex and ConditionVariable: builtin-op rows
     (builtin_ops.c), the universal queries (#3124) among them. Queue's,
     Mutex's and ConditionVariable's rules sat below the TY_POLY rules
     that follow, which no handle reaches. */
  /* Mutex#synchronize (and Monitor's) with a literal block answers the
     block's value: its last statement's type, nil for an empty body. A
     `next` or `break` in the block hands another value out, and keeps the
     boxed answer of the row. */
  if (recv >= 0 && rt == TY_MUTEX && argc == 0 && sp_streq(name, "synchronize")) {
    int sblk = nt_ref(nt, id, "block");
    if (sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode &&
        !nt_subtree_has_kind(nt, sblk, NK_NextNode) && !nt_subtree_has_kind(nt, sblk, NK_BreakNode)) {
      int sbd = nt_ref(nt, sblk, "body"), sbn = 0;
      const int *sbb = sbd >= 0 ? nt_arr(nt, sbd, "body", &sbn) : NULL;
      if (sbn == 0) { *out = TY_NIL; return 1; }
      /* (an answer not settled yet stays unknown while the fixpoint is
         optimistic, where the row's boxed answer would stick; one that never
         settles -- a block whose value is the method's own return, through
         a yield -- takes the row's boxed answer once it has converged) */
      TyKind sv = infer_type(c, sbb[sbn - 1]);
      if (!ty_is_unknown_or_void(sv)) { *out = sv; return 1; }
      if (g_infer_optimistic && sv != TY_VOID) { *out = sv; return 1; }
    }
  }
  if (recv >= 0 && (rt == TY_THREAD || rt == TY_QUEUE || rt == TY_MUTEX ||
                    rt == TY_CONDVAR)) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    /* a timed push returns the queue, or nil when the wait times out: typed
       as a boxed value, as on a boxed receiver below (an_queue_timeout_arg) */
    if (op && op->result != TY_UNKNOWN && rt == TY_QUEUE && an_queue_timeout_arg(nt, id) >= 0)
      { *out = TY_POLY; return 1; }
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }

  /* Array#push / #append / #unshift / #prepend answer the RECEIVER, and on a
     boxed receiver that is the poly value itself. Leaving the call untyped made
     the poly dispatch declare an sp_int result temp whose push arm (which only
     assigns for a poly result) never wrote it, so the answer was the temp's
     zero seed: `->(acc) { acc.push(1) }` answered nil (#4320). Poly is also the
     right answer when a user class owns the name -- it is the union of that
     return and the builtin one, which is what every other name on this surface
     already widens to. With no argument, push, append and unshift still
     answer the receiver (prepend may be another class's). */
  if (recv >= 0 && rt == TY_POLY && (argc >= 1 || !sp_streq(name, "prepend")) &&
      (sp_streq(name, "push") || sp_streq(name, "append") ||
       sp_streq(name, "unshift") || sp_streq(name, "prepend")))
    { *out = TY_POLY; return 1; }

  /* Queue's timed pop on a boxed receiver answers a value, or nil when the
     wait times out; its timed push the queue, or nil (an_queue_timeout_arg),
     and so do its keyword forms of another shape (an_queue_kw_hash). Read
     as Array#pop's count, the keyword typed the call an Array. */
  if (recv >= 0 && rt == TY_POLY && an_queue_kw_hash(nt, id) >= 0)
    { *out = TY_POLY; return 1; }

  /* Array#pop(n) / #shift(n) on a boxed array answer an Array of the removed
     elements (#3613) -- unless a program class also answers the name, when
     the dispatch writes that class's result into the same slot, and only a
     boxed one holds both (#4831; the push rule above for the same reason). */
  /* ...but pop(true) / shift(false) is Queue#pop(non_block): an Array's
     pop(true) is a TypeError, so only a Queue answers it, with one value */
  if (recv >= 0 && rt == TY_POLY && argc == 1 &&
      (is_pop_shift(name)) &&
      (infer_type(c, argv[0]) == TY_BOOL || infer_type(c, argv[0]) == TY_POLY))
    { *out = TY_POLY; return 1; }   /* a boxed argument: a Queue's flag or an Array's count */
  if (recv >= 0 && rt == TY_POLY && argc == 1 &&
      (is_pop_shift(name))) {
    if (c->poly_builtin_ty && !an_pure_reads && id < c->node_cap &&
        c->poly_builtin_ty[id] == TY_UNKNOWN)
      comp_set_poly_builtin_ty(c, id, TY_POLY_ARRAY);   /* the dispatch's builtin default */
    /* (a class nothing builds has no arm: an_poly_class_live) */
    for (int k = 0; k < c->nclasses; k++)
      if (comp_poly_arm_defines_n(c, k, name, argc) && (c->classes[k].is_native_class || an_poly_class_live(c, k)))
        { *out = TY_POLY; return 1; }
    { *out = TY_POLY_ARRAY; return 1; }
  }

  /* String#to_i(base) is the only builtin to_i that takes an argument, and
     the poly emitter answers it as an sp_int (the String arm, else
     ArgumentError). A program class's zero-arity to_i does not reach that
     call, so its return must not widen this one: widened, the consumer
     boxed a value the emitter had produced unboxed -- `buf << s.to_i(16)`
     passed an intptr_t where an sp_RbVal was expected. Poly only when a
     program class does answer a one-argument to_i. */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && sp_streq(name, "to_i")) {
    /* what a String answers, for the dispatch's String arm when a class's
       own to_i makes the call poly (emit_poly_str_prearm) */
    if (c->poly_builtin_ty && !an_pure_reads && id < c->node_cap &&
        c->poly_builtin_ty[id] == TY_UNKNOWN)
      comp_set_poly_builtin_ty(c, id, TY_INT);
    for (int k = 0; k < c->nclasses; k++) {
      if (c->classes[k].is_native_class) {
        if (comp_poly_arm_defines_n(c, k, name, argc)) { *out = TY_POLY; return 1; }
        continue;
      }
      int mi = call_target(c, id, k, name, 0, NULL);
      if (mi >= 0 && (c->scopes[mi].nparams >= 1 || c->scopes[mi].rest_idx >= 0))
        { *out = TY_POLY; return 1; }
    }
    { *out = TY_INT; return 1; }
  }

  /* Process::Tms: builtin-op rows (builtin_ops.c), looked up where its
     rule sat, so the rules above still claim first */
  if (recv >= 0 && rt == TY_TMS) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* ENV's value: its identity rows (builtin_ops.c), past the ENV rules above */
  if (recv >= 0 && rt == TY_ENV) {
    const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* Process::Status readers: builtin-op rows (builtin_ops.c) */
  if (recv >= 0 && rt == TY_PROCESS_STATUS) {
    const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }
  /* The same names on a BOXED status -- which is how one normally arrives,
     since waitpid2 answers an Array and its second element is read out of a
     poly container. emit_poly_builtin_method already emits the unboxed scalar
     for exactly these seven, and a Process::Tms's four times (behind a runtime
     cls_id check), so without the
     matching rule here the two sides disagreed: `"exit #{st.exitstatus}"`
     asked sp_poly_to_s for a poly the emitter had produced as an sp_int. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 &&
      !an_user_defines_or_reads(c, name)) {
    int blk = nt_ref(nt, id, "block") >= 0;
    const BuiltinOp *op = bop_find_boxed(TY_PROCESS_STATUS, name, argc, blk);
    /* and a boxed Process::Tms's four CPU times, as on a typed one */
    if (!op) op = bop_find_boxed(TY_TMS, name, argc, blk);
    if (op) { *out = bop_result(op, op->recv); return 1; }
  }
  /* OpenStruct: dynamic members. A member read (any name, arg-less, no
     writer) or `[sym]` returns a boxed value; a writer / `[]=` returns the
     assigned value; the rest is a small fixed surface (#3135). */
  if (recv >= 0 && rt == TY_OPENSTRUCT) {
    if (sp_streq(name, "to_h") && argc == 0) { *out = TY_SYM_POLY_HASH; return 1; }
    if (sp_streq(name, "respond_to?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "__ostruct_deletable") && argc == 1) { *out = TY_BOOL; return 1; }
    if (is_kind_query(name)) { *out = TY_BOOL; return 1; }
    if ((sp_streq(name, "==") || sp_streq(name, "eql?") || sp_streq(name, "!=")) && argc == 1) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "class") && argc == 0) { *out = TY_CLASS; return 1; }
    if (is_text_conversion(name)) { *out = TY_STRING; return 1; }
    if ((is_element_access(name)) ) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "frozen?") || sp_streq(name, "nil?")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "dig")) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "each_pair") || sp_streq(name, "freeze") ||
        sp_streq(name, "itself")) { *out = TY_OPENSTRUCT; return 1; }
    /* any other arg-less name (or a `name=` writer) is a dynamic member; a
       name the OpenStruct answers with its own method (ostruct_keeps_method)
       is typed as that method answers, as its arm emits it */
    if (!(argc == 0 && ostruct_keeps_method(name))) { *out = TY_POLY; return 1; }
  }
  /* TY_ENUMERATOR instance methods */
  if (recv >= 0 && rt == TY_ENUMERATOR) {
    /* an immediate arr.each_with_index / arr.each.with_index chain is typed
       by its chain rule, as the chain emitter walks the array (its `map` an
       Array of the block's values, not the generic Enumerator's boxed one) */
    if (infer_indexed_each_terminal(c, id, nt, name, recv, out)) return 1;
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    if (sp_streq(name, "+") && argc == 1 && infer_type(c, argv[0]) == TY_ENUMERATOR) { *out = TY_ENUMERATOR; return 1; }  /* #2481 */
    /* Stored-enumerator block form returns the underlying each return (the
       boxed source). Immediate chains (arr.each.with_index { } and the
       map/select shapes) keep their own typed arms below -- skip a blockless
       iter-shaped CallNode receiver over an array. */
    if (sp_streq(name, "with_index") && argc <= 1 && nt_ref(nt, id, "block") >= 0) {
      int wchain = 0;
      if (nt_kind(nt, recv) == NK_CallNode &&
          nt_ref(nt, recv, "block") < 0) {
        const char *wnm = nt_str(nt, recv, "name");
        int wrcv = nt_ref(nt, recv, "receiver");
        if (wnm && wrcv >= 0 &&
            (sp_streq(wnm, "each") || ty_iter_shape(wnm) != TY_ITER_NONE) &&
            ty_is_array(infer_type(c, wrcv)))
          wchain = 1;
      }
      if (!wchain) { *out = TY_POLY; return 1; }
    }
  }
  return 0;
}

/* `{}.default` (a Hash or keyword-hash literal) answers nil, boxed. An untyped
   literal has no Hash kind to look the row up by, so the family's row
   states the answer and records it. */
static int infer_literal_hash_default(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, TyKind *out) {
  if (recv < 0 || !sp_streq(name, "default") || argc > 1 || nt_kind(nt, recv) == NK_NONE ||
      !(nt_is_hash_kind(nt_kind(nt, recv))))
    return 0;
  const BuiltinOp *op = an_bop_find(c, id, BOP_ANY_HASH, name, argc, nt_ref(nt, id, "block") >= 0);
  *out = op ? bop_result(op, TY_UNKNOWN) : TY_POLY;
  return 1;
}

/* A nil receiver, and an array conversion at the end of a chain: cycle.first or take, chunk_while or slice_when .to_a, to_a over an enumerator (infer_call_inner's rules, in their order) */
static int infer_nil_chain_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, TyKind rt, TyKind *out) {
  /* (and a String, a Hash or an Array that may be nil: String and Hash have no `&`, `|` or `^`, Array no `^`, so
     the call answers NilClass's or raises, emit_unresolved_call) */
  if (recv >= 0 && nil_logic_recv_lacks(rt, name) && nt_ref(nt, id, "block") < 0 && call_plain_argc(c, id) == 1 &&
      !an_user_defines_method(c, name))
    { *out = TY_BOOL; return 1; }
  if (recv >= 0 && rt == TY_NIL) {
    if (sp_streq(name, "&") || sp_streq(name, "|") || sp_streq(name, "^") ||
        sp_streq(name, "===") || sp_streq(name, "equal?") || sp_streq(name, "eql?") ||
        sp_streq(name, "!~")) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "=~")) { *out = TY_NIL; return 1; }
    if (sp_streq(name, "rationalize")) { *out = TY_RATIONAL; return 1; }
    if (sp_streq(name, "tap")) { *out = TY_POLY; return 1; }  /* the (boxed) nil receiver */
    if ((is_then_alias(name)) &&
        nt_ref(nt, id, "block") < 0) { *out = TY_ENUMERATOR; return 1; }
    if ((is_then_alias(name)) &&
        nt_ref(nt, id, "block") >= 0) {
      int blk9 = nt_ref(nt, id, "block");
      int bd9 = nt_ref(nt, blk9, "body");
      int bn9 = 0; const int *bb9 = bd9 >= 0 ? nt_arr(nt, bd9, "body", &bn9) : NULL;
      if (bn9 >= 1) {
        TyKind bt9 = then_block_value_ty(c, bd9, infer_type(c, bb9[bn9 - 1]));
        { *out = bt9 == TY_NIL ? TY_POLY : bt9; return 1; }
      }
    }
    if (sp_streq(name, "to_c")) { *out = TY_COMPLEX; return 1; }
    if (is_text_conversion(name)) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "nil?") || sp_streq(name, "is_a?") || sp_streq(name, "kind_of?") ||
        sp_streq(name, "instance_of?")) { *out = TY_BOOL; return 1; }
    if (is_to_integer(name)) { *out = TY_INT; return 1; }
    if (sp_streq(name, "to_f")) { *out = TY_FLOAT; return 1; }
    if (sp_streq(name, "to_r")) { *out = TY_RATIONAL; return 1; }
    if (sp_streq(name, "to_a")) { *out = TY_POLY_ARRAY; return 1; }
    if (sp_streq(name, "to_h")) { *out = TY_SYM_POLY_HASH; return 1; }
    if (sp_streq(name, "respond_to?")) { *out = TY_BOOL; return 1; }
  }

  /* <array>.cycle.first(n) / .take(n) -> same array kind (bounded consumer of the
     infinite cycle; the unbounded forms stay a loud reject). */
  if (recv >= 0 && (is_first_or_take(name)) &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "cycle") &&
      nt_ref(nt, recv, "block") < 0) {
    int cargs = nt_ref(nt, recv, "arguments");
    int cac = 0; if (cargs >= 0) nt_arr(nt, cargs, "arguments", &cac);
    int pr = nt_ref(nt, recv, "receiver");
    /* (an Enumerator's cycle, through the to_a hop the analysis routes it
       by, is an Enumerator cycled as it is pulled: Enumerator#first's row
       answers, as codegen's emit_cycle_bounded_expr declines it) */
    int hop = pr >= 0 && nt_kind(nt, pr) == NK_CallNode && nt_str(nt, pr, "enum_hop") &&
              nt_name_is(nt, pr, SYM_TO_A) &&
              nt_ref(nt, pr, "receiver") >= 0 && infer_type(c, nt_ref(nt, pr, "receiver")) == TY_ENUMERATOR;
    if (cac == 0 && pr >= 0 && !hop && comp_builtin_kind_reopen_mi(c, id, TY_ENUMERATOR, name) < 0) {
      TyKind rt2 = infer_type(c, pr); if (ty_is_array(rt2)) { *out = rt2; return 1; }
    }
  }

  /* int_array.chunk_while/slice_when/chunk { |...| } .to_a -> a poly array
     (runs / pairs). Where the chunk call is itself typed as the array of
     runs (an_chunk_family_to_a: the rule below for an Array or a Range, the
     boxed receiver's arm), the `.to_a` on it answers from that array's own
     builtin row, as codegen emits it; this rule answers only for the
     receivers that call is not typed for (a Hash's chunk, an untyped Array
     literal). */
  if (recv >= 0 && sp_streq(name, "to_a") &&
      nt_kind(nt, recv) == NK_CallNode &&
      infer_type(c, recv) != TY_POLY_ARRAY &&
      nt_str(nt, recv, "name") &&
      (sp_streq(nt_str(nt, recv, "name"), "chunk_while") ||
       nt_name_is(nt, recv, SYM_SLICE_WHEN) ||
       nt_name_is(nt, recv, SYM_CHUNK) ||
       nt_name_is(nt, recv, SYM_SLICE_BEFORE) ||
       nt_name_is(nt, recv, SYM_SLICE_AFTER)) &&
      nt_ref(nt, recv, "block") >= 0 &&
      (nt_ref(nt, recv, "arguments") < 0 ||
       (!nt_name_is(nt, recv, SYM_SLICE_BEFORE) &&
        !nt_name_is(nt, recv, SYM_SLICE_AFTER)))) {
    int pr = nt_ref(nt, recv, "receiver");
    if (pr >= 0) {
      TyKind prt = infer_type(c, pr);
      if (prt == TY_INT_ARRAY || prt == TY_POLY_ARRAY || prt == TY_STR_ARRAY ||
          prt == TY_FLOAT_ARRAY ||
          /* a boxed receiver walks whatever sp_poly_arr_recv renders -- a
             hash's [key, value] pairs, an array's elements (#3451) */
          prt == TY_POLY ||
          (prt == TY_UNKNOWN && nt_kind(nt, pr) == NK_ArrayNode) ||
          (prt == TY_RANGE && range_enum_redispatch(c, recv)))
        { *out = TY_POLY_ARRAY; return 1; }
      /* hash.chunk { |k, v| key }.to_a materializes the same way (the chunk
         first-class emitter iterates the hash directly); gated to the named
         two-param block shape the emitter serves. */
      if (ty_is_hash(prt) && nt_name_is(nt, recv, SYM_CHUNK) &&
          block_param_name(c, nt_ref(nt, recv, "block"), 0) &&
          block_param_name(c, nt_ref(nt, recv, "block"), 1))
        { *out = TY_POLY_ARRAY; return 1; }
    }
  }

  /* chunk_while/slice_when/chunk { } standing on its own: a first-class
     Enumerator over the eagerly materialized runs. Where a `.to_a` consumes
     it (an_chunk_family_to_a), the array of runs, as for a boxed receiver:
     the `.to_a` emits the two as one, but where a `&.` stands between them
     (`v&.chunk_while { }&.to_a`) the guard emits the call alone, and the
     two answers have to agree. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 &&
      (sp_streq(name, "chunk_while") || sp_streq(name, "slice_when") ||
       sp_streq(name, "chunk") ||
       ((sp_streq(name, "slice_before") || sp_streq(name, "slice_after")) &&
        nt_ref(nt, id, "arguments") < 0))) {
    TyKind crt = infer_type(c, recv);
    /* (an empty Array literal has no element type of its own, and no type
       yet: its runs are an Array's, as a typed Array's are) */
    int empty_lit = nt_kind(nt, recv) == NK_ArrayNode && crt != TY_POLY;
    if (crt == TY_POLY_ARRAY || crt == TY_INT_ARRAY || crt == TY_FLOAT_ARRAY || crt == TY_STR_ARRAY || empty_lit ||
        (crt == TY_RANGE && range_enum_redispatch(c, id)) || crt == TY_ENUMERATOR) {
      *out = an_chunk_family_to_a(c, id) ? TY_POLY_ARRAY : TY_ENUMERATOR;
      return 1;
    }
  }
  return 0;
}

/* Is node `id` the value scope `mi` returns by falling off its end: its
   body's last statement? A call in parentheses or in a `begin` is not. The
   inlined sites of the method return a bare tail's value themselves, which
   is why the call keeps the first site's type there; a tail in parentheses
   or a `begin` is not returned that way, so a call whose sites answer
   different kinds is boxed, as one whose value is used is. The same answer
   for a tail in an `if`, a `case` or an `||`: the shape is not read. */
int node_is_scope_tail(Compiler *c, int mi, int id) {
  if (mi < 0 || mi >= c->nscopes) return 0;
  return scope_body_last(c, mi) == id;
}

/* A Kernel method that runs its block: loop, catch and throw, instance_eval and instance_exec, a trampoline's block (infer_call_inner's rules, in their order) */
static int infer_block_kernel_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, TyKind rt, TyKind *out) {
  if (env_value_recv(c, recv, rt) &&
      (is_fetch_name(name) || is_delete_name(name))) {
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0) {
      /* The missing-key block has the same tail/next union as a conflict block. */
      TyKind bt = hash_merge_block_value_ty(c, id);
      *out = ty_unify(TY_STRING, bt);
      return 1;
    }
  }
  /* loop { break val } -> the type of the break value */
  /* (Kernel#loop with or without a block: cplan_kernel_loop is the block form) */
  if (recv < 0 && is_loop_name(name) && cplan_bare_kernel(c, id)) {
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0) {
      int body = nt_ref(nt, blk, "body");
      if (body >= 0) {
        TyKind bt = scan_break_type(c, body);
        /* (beside a break's value, the result of a StopIteration, below) */
        if (bt != TY_UNKNOWN) { *out = an_subtree_calls_enum_next(c, body) ? TY_POLY : bt; return 1; }
      }
      /* A loop ended by StopIteration answers that exception's #result -- the
         exhausted enumerator. Only a body that pulls from one can end that
         way; every other break-less loop keeps its nil. */
      if (body >= 0 && an_subtree_calls_enum_next(c, body)) { *out = TY_POLY; return 1; }
      { *out = TY_NIL; return 1; }
    }
    /* blockless `loop` is an infinite Enumerator yielding nil (#3236) */
    { *out = TY_ENUMERATOR; return 1; }
  }

  /* catch(:tag) { ... } -> unify the block's last value with every throw
     value that can target the tag, across method boundaries (the throw need
     not be syntactically inside the body). */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && is_catch_name(name)) {
    int blk = nt_ref(nt, id, "block");
    TyKind result = TY_UNKNOWN;
    if (blk >= 0) {
      int body = nt_ref(nt, blk, "body");
      if (body >= 0) {
        int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
        if (bn > 0) result = infer_type(c, bb[bn - 1]);
        /* a yield there whose blocks answer different kinds: the one slot
           serves them all, boxed (as a forwarded block's value, below) */
        int yn = bn > 0 ? nt_paren_single(nt, bb[bn - 1]) : -1;
        if (yn >= 0 && nt_kind(nt, yn) == NK_YieldNode) {
          Scope *ys = comp_scope_of(c, yn);
          if (ys && yield_value_diverges(c, (int)(ys - c->scopes))) result = TY_POLY;
        }
      }
      const char *tag = NULL;
      int tac; const int *tav = nt_call_args(nt, id, &tac);
      if (tac >= 1 && nt_type(nt, tav[0])) {
        if (nt_kind(nt, tav[0]) == NK_SymbolNode) tag = nt_str(nt, tav[0], "value");
        else if (nt_kind(nt, tav[0]) == NK_StringNode) tag = nt_str(nt, tav[0], "unescaped");
      }
      TyKind tt = scan_throw_type(c, tag);
      if (tt != TY_UNKNOWN) result = ty_unify(result, tt);
      /* rb_throw in a C extension throws a value the analysis cannot see */
      if (c->n_cext_extensions) result = TY_POLY;
    }
    { *out = result == TY_UNKNOWN ? TY_NIL : result; return 1; }
  }

  /* recv.instance_eval/exec { ... } -> the block's last-expression type
     (bare calls inside resolve via the ie node->class map). A trampoline
     method `recv.M { ... }` resolves the same way. */
  int ie_kind = (recv >= 0 && (is_instance_eval_family(name)) &&
                 ty_is_object(rt) && call_target(c, id, ty_object_class(rt), name, 0, NULL) < 0);
  /* a non-object receiver (nil, a scalar, a Class/Module) is served by the
     non-object splice; type it by the block's last-expression or forwarded
     block value the same way (#2956, #13414) */
  /* (...but a boxed receiver that may be an instance of a class defining
     the method itself calls that method for it: the dispatch's value) */
  if (!ie_kind && recv >= 0 && rt == TY_POLY && is_instance_eval_family(name) && cplan_ie_poly_own(c, id)) {
    *out = TY_POLY; return 1;
  }
  if (!ie_kind && recv >= 0 && !ty_is_object(rt) &&
      (is_instance_eval_family(name))) {
    int nblk = nt_ref(nt, id, "block");
    int own_cm = 0;
    if (rt == TY_CLASS) {
      int rci = class_recv_static_ci(c, recv);
      if (rci < 0) rci = self_class_static_ci(c, recv);
      if (rci >= 0 && call_target(c, id, rci, name, CT_CMETHOD, NULL) >= 0) own_cm = 1;
    }
    if (!own_cm && nblk >= 0 && nt_kind(nt, nblk) == NK_BlockNode) ie_kind = 1;
    else if (!own_cm && rt == TY_CLASS && nblk >= 0 && nt_kind(nt, nblk) == NK_BlockArgumentNode) ie_kind = 1;
    else if (nt_int(nt, id, "ie_usite", 0)) { *out = TY_POLY; return 1; }
  }
  if (!ie_kind && recv >= 0 && ty_is_object(rt) && nt_ref(nt, id, "block") >= 0)
    ie_kind = comp_trampoline_kind(c, call_target(c, id, ty_object_class(rt), name, 0, NULL)) != 0;
  /* receiverless instance_eval/exec inside an instance method resolves to self */
  if (!ie_kind && recv < 0 && ie_implicit_self_class(c, id) >= 0) ie_kind = 1;
  if (ie_kind) {
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0) {
      if (nt_call_has_block_arg(nt, id)) {
        /* `instance_exec(args, &b)` forwards the enclosing method's block; the
           value it produces is that method's own forwarded-block value across
           call sites (the method inlines per site, splicing the literal). A
           proc of the call's own (`&lp`) is not that block, and is typed
           poly below. */
        Scope *encl = comp_scope_of(c, id);
        int emi = encl && call_forwards_own_block(c, id) ? (int)(encl - c->scopes) : -1;
        if (emi >= 0) {
          /* sites whose blocks answer different kinds: one node serves them
             all, so the value is boxed, as a yield's is (infer_yield_node);
             the first site's type held the others' values in its slot. As
             the method's own tail it keeps the first site's type, as a bare
             yield tail does: each inlined site returns its own value */
          if (yield_value_diverges(c, emi) && !node_is_scope_tail(c, emi, id)) { *out = TY_POLY; return 1; }
          TyKind ft = yield_value_type(c, emi);
          if (!ty_is_unknown_or_void(ft)) { *out = ft; return 1; }
        }
        /* The forwarded block's value isn't statically pinned here (its call
           sites may not be typed yet during the fixpoint). It is a real boxed
           value, not nil -- poly keeps the result a scalar carrier so the
           enclosing method stays inlinable and the splice yields it per site. */
        { *out = TY_POLY; return 1; }
      }
      int body = nt_ref(nt, blk, "body");
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      if (bn > 0) {
        TyKind bt = infer_type(c, bb[bn - 1]);
        if (bt == TY_VOID) bt = TY_NIL;
        /* A value-carrying break/next can widen the result past the last
           expression (e.g. `next val + 1` poly vs trailing `999` int). */
        TyKind bnt = ie_block_break_next_ty(c, body);
        if (bnt != TY_UNKNOWN)
          bt = (bt == TY_NIL || bt == TY_UNKNOWN) ? bnt : ty_unify(bt, bnt);
        { *out = bt; return 1; }
      }
      { *out = TY_NIL; return 1; }
    }
  }
  return 0;
}

/* The last resorts: a safe-navigation call, a reopened Array, Numeric or Object's own methods, a boxed receiver's face (infer_call_inner's rules, in their order) */
/* A NilClass method on a String, Integer or Float that may be nil and has
   no method of the name but maybe Object's: the call is dispatched boxed
   (cplan_nil_scalar_reach), nil's answer a boxed value. Checked before the
   universal rules, which type a `?` name as a bool. */
static int infer_nil_scalar_call(Compiler *c, int id, const NodeTable *nt, const char *name,
                                 int recv, TyKind rt, TyKind *out) {
  if (recv < 0 || !cplan_nil_scalar_boxed(c, id, name, recv, rt)) return 0;
  *out = TY_POLY;
  return 1;
}

static int infer_last_resort_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, TyKind rt, TyKind *out) {
  /* safe navigation &. with unresolved type: return poly (receiver may be
     nil at runtime). Not a link of a lazy chain whose fused terminal's
     guard tests lazy's receiver (`v&.lazy&.map { }&.first`,
     an_lazy_link_guarded_above): the chain has no value of its own, so the
     link is typed as the chain without `&.` is. Made poly,
     `v&.lazy&.map { }` was an eager map over a boxed value. */
  {
    if (recv >= 0 && nt_safe_nav(nt, id) && !an_lazy_link_guarded_above(c, id)) { *out = TY_POLY; return 1; }
  }

  /* Builtin class reopening: look up user-defined methods on Array/Numeric/Object
     receivers where no builtin method matched. When deriving the builtin-only
     answer for a known builtin method name, skip user reopen fallbacks so the
     face table below derives the builtin surface instead of echoing Object's
     override back as the builtin answer. */
  if (recv >= 0 && !(an_builtin_only && (builtin_instance_name_known(name) || builtin_object_method_known(name)))) {
    /* Array reopening: any array-typed receiver */
    if (ty_is_array(rt)) {
      int oc_mi = cplan_core_method(c, id, CORE_ARRAY, name);
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* Hash reopening: any hash-typed receiver */
    if (ty_is_hash(rt)) {
      int oc_mi = cplan_core_method(c, id, CORE_HASH, name);
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* Numeric reopening: integers and floats */
    if (ty_is_numeric(rt)) {
      int oc_mi = cplan_core_method(c, id, CORE_NUMERIC, name);
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* FalseClass methods (TrueClass already checked earlier for TY_BOOL) */
    if (rt == TY_BOOL) {
      int oc_mi = cplan_core_method(c, id, CORE_FALSECLASS, name);
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* NilClass methods on a receiver known to be nil */
    if (rt == TY_NIL) {
      int oc_mi = cplan_core_method(c, id, CORE_NILCLASS, name);
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* Object reopening: universal fallback for any receiver type */
    {
      /* (the method the call meets at the roots, a private top-level def too:
         its raise is cplan_root_closed's. Two asks: a top-level def is no
         method of Object's table for the plan, only of the top level's, and
         no one question covers both) */
      int oc_ci = comp_core_class(c, CORE_OBJECT);
      int oc_mi = oc_ci >= 0 ? call_target(c, id, oc_ci, name, CT_NOFACE, NULL) : -1;
      if (oc_mi < 0 && oc_ci >= 0) oc_mi = call_target(c, id, -1, name, CT_TOP, NULL);
      /* a yielding one given a block answers what its proc form does,
         a boxed value (#5779) */
      if (oc_mi >= 0 && c->scopes[oc_mi].yields && nt_ref(c->nt, id, "block") >= 0) { *out = TY_POLY; return 1; }
      if (oc_mi >= 0) { *out = c->scopes[oc_mi].ret; return 1; }
    }
    /* A poly receiver may hold a Class at runtime, where `name` is a class
       method (`def self.name`) -- codegen dispatches it on the class tag (#3215).
       Type the call poly (not unknown) so the result flows as a value instead of
       being discarded as a void unresolved call. */
    if (rt == TY_POLY && name) {
      int ncc = 0;
      comp_cmethod_candidates(c, name, &ncc);
      if (ncc > 0) { *out = TY_POLY; return 1; }
      /* ...or a `class << self` accessor of one: its per-class arms answer
         the slot boxed (emit_cls_value_sg_accessor_of) */
      if (cls_value_sg_accessor_any(c, name, argc)) { *out = TY_POLY; return 1; }
    }
  }
  /* Range#initialize called by name (`r.send(:initialize, 0, 1)`) on a
     Range, or on a boxed value that no class's initialize takes: the
     runtime's (sp_range_initialize_poly), which answers nil */
  if (recv >= 0 && name && sp_streq(name, "initialize") &&
      (ty_is_range(rt) ||
       (rt == TY_POLY && (an_builtin_only || !an_user_defines_method(c, name)))))
    { *out = TY_POLY; return 1; }
  /* Thread.current / Fiber.current through a class held in a poly slot:
     a boxed handle (the codegen's gate answers it) */
  if (recv >= 0 && rt == TY_POLY && name && argc == 0 && sp_streq(name, "current") && !an_user_defines_method(c, name))
    { *out = TY_POLY; return 1; }

  /* A boxed HANDLE answering one of its own exclusive names: type the call as
     if the receiver were that handle. Codegen unboxes it back to exactly that
     before re-dispatching, and checks the runtime cls_id first, so a value of
     any other kind still raises NoMethodError (#4158 follow-up). */
  /* (asked for the builtin answer alone, the dispatch's default arm beside a
     class of the program's that defines the name: that arm is the handle's) */
  if (recv >= 0 && rt == TY_POLY && !face_active() &&
      ty_poly_handle_face_args(name, argc) != TY_UNKNOWN &&
      (an_builtin_only || (!an_user_defines_or_reads(c, name) && !an_native_defines_method(c, name)))) {
    an_face_push(recv, ty_poly_handle_face_args(name, argc));
    TyKind kt = infer_call(c, id);
    an_face_pop();
    if (kt != TY_UNKNOWN) { *out = kt; return 1; }
  }
  /* Last resort for a boxed receiver: the face table. Answer as the typed
     call would with the receiver pinned to each owner kind in turn -- codegen
     unboxes to exactly that kind before re-entering the typed emitter, so
     both sides agree on the result slot -- and unify the owners' answers: one
     owner gives the typed call's own type, owners that disagree give poly and
     the emission boxes each arm. A receiver of no owner's kind raises
     NoMethodError there, as it did before (#3449). */
  if (recv >= 0 && rt == TY_POLY && !face_active() && !an_user_defines_or_reads(c, name)) {
    int blk = nt_ref(nt, id, "block") >= 0;
    unsigned own = an_zero_arg_builtin_shadowed(c, name, argc) ? 0
                   : ty_poly_face_owners(name, argc, blk, nt_call_args_plain(nt, id), 1) & PF_OWNERS;
    /* step with no argument: an Enumerator on every owner (sp_poly_step_noarg) */
    if (sp_streq(name, "step") && argc == 0 && !blk && (own & PF_RANGE)) { *out = TY_ENUMERATOR; return 1; }
    if (own) {
      TyKind r = TY_UNKNOWN;
      for (unsigned bit = 1; bit & PF_OWNERS; bit <<= 1) {
        if (!(own & bit)) continue;
        an_face_push(recv, ty_poly_face_kind(bit));
        TyKind ht = infer_call(c, id);
        an_face_pop();
        if (ht == TY_UNKNOWN) continue;
        /* a mutator that answers its receiver answers the box, not the copy
           its emitter worked on (see emit_face_arm) */
        if (ty_poly_face_owner_flags(name, argc, blk, nt_call_args_plain(nt, id), bit) & PF_VAL_SELF) ht = TY_POLY;
        r = r == TY_UNKNOWN ? ht : ty_unify(r, ht);
        /* a blockless step(n) on a Range that is endless at run time answers
           an Enumerator (sp_poly_range_endless_step), which no array slot
           holds: with a Float step every owner's answer is a Float Array,
           and the call was typed one and materialized the endless Range */
        if (sp_streq(name, "step") && argc == 1 && !blk &&
            (ty_poly_face_kind(bit) == TY_RANGE || ty_poly_face_kind(bit) == TY_FLOAT_RANGE))
          r = TY_POLY;
      }
      if (r != TY_UNKNOWN) { *out = r; return 1; }
    }
  }
  return 0;
}

/* A block-taking iterator: the each family's value form, select, filter and reject on a boxed receiver, uniq!, a times chain, find_all (infer_call_inner's rules, in their order) */
static int infer_block_iter_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, TyKind rt, TyKind *out) {
  /* `each_slice(n) { } / each_cons(n) { }` answer the receiver. When the
     receiver is the marked `to_a` hop above, that is the original Hash or
     Range, not the pair array the loop walked (#3842). */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
      ((argc == 1 && (is_each_window(name))) ||
       /* each_entry answers the receiver too, and the value emitter yields it:
          left on the pair array's type the two disagreed and the C compiler
          was handed a hash where an array was declared (#3895). It is
          renamed to each before this point. reverse_each over an Enumerator
          or a Hash reaches the array machinery through the same marked hop,
          and answers that receiver, not the array it walked (#4325).
          each_with_index answers it the same way over a String range's hop. */
       (argc == 0 && is_each_walk_or_with_index(name))) &&
      nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_recv")) {
    int orecv = nt_ref(nt, recv, "receiver");
    if (orecv >= 0) { *out = infer_type(c, orecv); return 1; }
  }
  /* A forwarded proc takes the receiver-valued runtime path: the
     enumerable driver answers the receiver for each, and for every other
     walk its iterator rows say answers it where the plan has the driver
     answer the call (cplan_driver_walks_recv; typed nil, a method answering
     `a.reverse_each(&b)` returned a zero). Keep this structural rule here:
     builtin rows cannot distinguish a block argument from a literal block. */
  /* A typed Array's each the forward desugar did not reach (its slot typed
     after that pass, or an empty `[]` with no element typed only after it)
     also goes to the driver, where the callable is never nil
     (fwd_typed_ary_to_driver), and answers its receiver: the type the
     desugared call takes, so a call the desugar does reach later keeps it.
     So do the other walks that answer the Array they walk (`reverse_each`,
     `each_entry`, `each_with_index`): typed as no answer, the value read
     nil. Not every row that answers its receiver: `select!` and `reject!`
     answer nil where they remove nothing */
  if (recv >= 0 && ty_is_array(rt) && argc == 0 && is_each_walk_or_with_index(name) &&
      (an_fwd_block_is_named_param(c, id) || an_fwd_block_callable_value(c, id)) &&
      an_fwd_block_never_nil(c, id))
    { *out = rt; return 1; }
  /* (each kept with its splat, `s.length > 0 ? r.each(*s, &b) : r.each(&b)`
     (desugar_iter_splat_args), in the copy of a method inlined at a call
     with a block: the walk answers boxed, as the empty splat's arm does) */
  if (recv >= 0 && rt == TY_POLY && argc > 0 && is_each_name(name) && nt_int(nt, id, "isp_kept", 0) &&
      nt_ref(nt, id, "block") >= 0)
    { *out = TY_POLY; return 1; }
  if (recv >= 0 && rt == TY_POLY && argc == 0 && nt_call_has_block_arg(nt, id) &&
      (is_each_name(name) || (poly_enum_op_for(name) && iter_boxed_answers_recv(name) && cplan_driver_answers_boxed(c, id))))
    { *out = TY_POLY; return 1; }
  /* a poly receiver's walk of the iterator a forwarded `&blk` drives hands back the boxed receiver as the literal block's does */
  if (recv >= 0 && argc == 0 && infer_type(c, recv) == TY_POLY && nt_ref(nt, id, "block") >= 0 &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode &&
      (sp_streq(name, "each_index") || sp_streq(name, "each_pair") || sp_streq(name, "each_key") ||
       sp_streq(name, "each_value")))
    { *out = TY_POLY; return 1; }
  /* A block each-family call returns its receiver (each, each_value/each_key/
     each_pair, each_with_index, reverse_each), so the value form composes:
     r = arr.each { }; arr.each { }.map { }. Gated to receivers that define
     the method -- the respond_to? machinery probes a synthesized
     `recv.m { }`, and an unconditional arm would make every type "respond"
     to each. */
  if (recv >= 0 && argc == 0 && nt_ref(nt, id, "block") >= 0 &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode) {
    /* `obj.__enum_to_a.<m> { }` (m in each / each_with_index / reverse_each) is
       the desugared each-family call on a user Enumerable / Struct receiver:
       Ruby returns the enumerable itself, so type it as the original receiver
       obj, not the intermediate member array (#2546/#2547). The codegen value
       form (emit_iter_value_expr) yields obj to match. */
    if (is_each_walk_or_with_index(name) &&
        nt_kind(nt, recv) == NK_CallNode) {
      const char *rnm = nt_str(nt, recv, "name");
      int orecv = rnm && sp_streq(rnm, "__enum_to_a") ? nt_ref(nt, recv, "receiver") : -1;
      if (orecv >= 0) { *out = infer_type(c, orecv); return 1; }
    }
    int enumerable_recv = ty_is_array(rt) || ty_is_hash(rt) ||
                          rt == TY_RANGE || rt == TY_ENUMERATOR;
    /* each_entry belongs here too: Enumerable#each_entry answers the receiver
       exactly as #each does, and typing it nil left `arr.each_entry { }.class`
       reading NilClass (#3395). */
    if (enumerable_recv && is_each_walk_or_with_index(name))
      { *out = rt; return 1; }
    /* (an empty `[]` whose element type nothing has told yet: the walk answers that Array, which is an Array
       whatever its kind, and a parameter it is handed is bound to it, `f([].each { |z| z })`) */
    if (rt == TY_UNKNOWN && is_each_walk_or_with_index(name) && is_empty_array_literal(nt, recv, nt->count))
      { *out = TY_POLY_ARRAY; return 1; }
    /* A poly receiver answers `each` with itself, exactly as the typed kinds
       do -- that is the receiver's own type, so claiming it says nothing the
       receiver did not already say. Left UNKNOWN, a chained
       `h.each { }.length` had nothing to dispatch on and was refused at
       compile time, naming nothing: `JSON.parse("[]").each { }.size` reached
       that even though the value is an Array at run time (#3987). A receiver
       with no `each` raises where it always did, from the run-time dispatch.
       The value form of the iterator (emit_iter_value_expr) yields the
       receiver for a poly one too, so the two agree. */
    if (rt == TY_POLY && nt_ref(nt, id, "block") >= 0 &&
        (is_each_walk_or_with_index(name) ||
         /* each_index's poly arm hands back the boxed receiver as well;
            untyped, its value read as nil */
         sp_streq(name, "each_index") ||
         /* the three Hash walks take the same poly iterator emission, which
            hands back the boxed receiver; typed through the face table they
            read as a Hash and the chained inspect was handed an sp_RbVal,
            a C error (#4485) */
         sp_streq(name, "each_pair") || sp_streq(name, "each_key") ||
         sp_streq(name, "each_value") ||
         /* a String's chars, bytes, codepoints and grapheme_clusters
            answer the String they walked, which the box holds */
         ((sp_streq(name, "chars") || sp_streq(name, "bytes") || sp_streq(name, "codepoints") ||
           sp_streq(name, "grapheme_clusters")) && !an_user_defines_or_reads(c, name))))
      { *out = TY_POLY; return 1; }
    if (ty_is_hash(rt) &&
        (sp_streq(name, "each_value") || sp_streq(name, "each_key") ||
         sp_streq(name, "each_pair")))
      { *out = rt; return 1; }
  }
  /* `recv.sort_by { }` always returns a new Array. For a typed array receiver
     it stays that array's type (arm below); for a hash / poly / not-yet-settled
     receiver it is a generic Array. Without this a hash sort_by whose receiver
     was still poly when the local was typed settled to poly, and a downstream
     `.first(n).each` then had no array to iterate (#2876). */
  if (recv >= 0 && sp_streq(name, "sort_by") && nt_ref(nt, id, "block") >= 0) {
    /* A hash / poly / not-yet-settled receiver yields a generic Array. A typed
       array or a Range keep their own element-typed sort path below. */
    TyKind srt = infer_type(c, recv);
    if (ty_is_hash(srt) || ty_is_untyped(srt)) { *out = TY_POLY_ARRAY; return 1; }
  }
  /* `poly.members` or `poly.keyword_init?` where Object has a method of the
     name: a record class's own answers (a Symbol Array; nil, true or false)
     beside that method's, boxed */
  if (recv >= 0 && is_record_block_self_cmethod(name) && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      an_program_has_struct(c) && infer_type(c, recv) == TY_POLY) {
    int obj = comp_core_class(c, CORE_OBJECT);
    if (obj >= 0 && call_target(c, id, obj, name, 0, NULL) >= 0) { *out = TY_POLY; return 1; }
  }
  /* `poly.members` on a Struct/Data read out of a container: the field-name
     symbols as a generic Array. #deconstruct is the member values (like to_a).
     A class that reads a value of its own as `members` -- an attr_reader, a
     Struct/Data member of that name, or an alias of one -- answers it
     through the dispatch, as the emitter's #members arm stands aside for it
     (cplan_boxed_own_arm), so the answer is not the names. */
  if (recv >= 0 && (sp_streq(name, "members") || sp_streq(name, "deconstruct")) &&
      argc == 0 && nt_ref(nt, id, "block") < 0 && infer_type(c, recv) == TY_POLY &&
      !an_user_recv_defines_method(c, name)) {
    if (!sp_streq(name, "members") || !an_class_reads_name(c, name)) { *out = TY_POLY_ARRAY; return 1; }
    /* ...and when a class does read it, a Struct or Data value in the same
       container (an instance without such a member, or a class) still
       answers its member names: either can come back, boxed. */
    if (an_program_has_struct(c)) { *out = TY_POLY; return 1; }
  }
  /* `poly.reject/select/filter { }` on a value only known to be an array at
     runtime (read out of a poly container): a filtered generic Array. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 0 &&
      (is_map_bang_alias(name)) &&
      infer_type(c, recv) == TY_POLY)
    { *out = TY_POLY_ARRAY; return 1; }
  /* The filtering siblings answer whatever kind the receiver is -- Hash#select
     is a Hash, Array#select an Array -- and only the runtime value says which,
     so the result rides boxed (#3449). */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 0 &&
      (is_select_reject(name)) &&
      infer_type(c, recv) == TY_POLY)
    { *out = TY_POLY; return 1; }
  /* `poly.uniq { }` answers a new Array (the boxed emitter hands it back
     boxed); `uniq! { }` answers the receiver or nil. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 0 &&
      (sp_streq(name, "uniq") || sp_streq(name, "uniq!")) &&
      infer_type(c, recv) == TY_POLY)
    { *out = TY_POLY; return 1; }
  /* a boxed upto whose limit can be a String (an_poly_str_upto) answers the
     receiver boxed with a block, and boxed without one (a String's
     Enumerator or an Integer's Range) */
  if (an_poly_str_upto(c, id)) { *out = TY_POLY; return 1; }
  /* `poly.times { }` / `upto(n) { }` / `downto(n) { }` answer the receiver,
     which codegen unboxes to an sp_int before handing the call to the typed
     emitters. step is left out: a Float owns it too. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 &&
      ((argc == 0 && sp_streq(name, "times")) ||
       (argc == 1 && (is_bounded_int_step(name)))) &&
      infer_type(c, recv) == TY_POLY && !an_user_defines_or_reads(c, name))
    { *out = TY_INT; return 1; }
  /* The blockless forms answer the same range-shaped enumerator the typed
     Integer arm answers below, so a chain on them (`n.times.map { }`) keeps
     its array type. Without this arm a boxed receiver -- every Integer
     parameter under promote mode -- left the chain unknown, and the call on
     its answer was emitted as a NoMethodError (#4677). */
  if (recv >= 0 && nt_ref(nt, id, "block") < 0 &&
      ((argc == 0 && sp_streq(name, "times")) ||
       (argc == 1 && (is_bounded_int_step(name)))) &&
      ((infer_type(c, recv) == TY_POLY && !an_user_defines_or_reads(c, name)) ||
       /* (not where the program's reopen of Integer defines the name, under a run-time condition too: the call is
          the reopen's entry, which answers what the reopen does) */
       (infer_type(c, recv) == TY_INT && comp_builtin_kind_reopen_mi(c, id, TY_INT, name) < 0)))
    { *out = an_int_step_range_chain(c, id) ? TY_RANGE : TY_ENUMERATOR; return 1; }
  /* `poly.find { }` / `detect { }` answer the winning ELEMENT, boxed. Without
     an arm here they fell through to the last-resort Hash face below, which
     types them as the winning [k, v] pair -- and the emitter, which answers
     the element either way, then had its already-boxed value boxed a second
     time under that array type. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 0 &&
      (is_find_alias(name)) &&
      infer_type(c, recv) == TY_POLY && !an_user_defines_or_reads(c, name))
    { *out = TY_POLY; return 1; }
  /* find_all is NOT the third spelling of select: Hash#select answers a Hash,
     Hash#find_all the [k, v] pairs as an Array, whatever the receiver turns
     out to be. (Not where a class of the program defines or reads the
     name: its method's answer is one of the call's, an Integer reader's
     beside the Array.) */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 0 &&
      sp_streq(name, "find_all") && infer_type(c, recv) == TY_POLY && !an_user_defines_or_reads(c, name))
    { *out = TY_POLY_ARRAY; return 1; }
  /* `poly.each_slice(n) { }` / `each_cons(n) { }` answer the receiver, whatever
     kind it turns out to be -- an Array for an Array, the Hash itself for a
     Hash -- so the result rides boxed, like the filtering siblings above. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 1 &&
      (is_each_window(name)) &&
      infer_type(c, recv) == TY_POLY)
    { *out = TY_POLY; return 1; }
  /* `poly.zip(other) { }` / `poly.cycle(n) { }` answer nil, as they do for a
     typed receiver. (Not where the program defines the name on a class of
     its own: that method's answer is one of the call's.) */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && argc == 1 &&
      (sp_streq(name, "zip") || sp_streq(name, "cycle")) &&
      infer_type(c, recv) == TY_POLY && !an_user_recv_defines_method(c, name))
    { *out = TY_NIL; return 1; }
  /* `poly.zip(other...)` on a value only known to be an array at runtime
     (e.g. a row that is a block param of an outer nested-array iterator):
     a poly array of tuples, matching the array-receiver form (#3190). */
  if (recv >= 0 && sp_streq(name, "zip") && argc >= 1 && nt_ref(nt, id, "block") < 0 &&
      infer_type(c, recv) == TY_POLY && !an_user_recv_defines_method(c, name))
    { *out = TY_POLY_ARRAY; return 1; }
  /* `poly_recv.sum { }` (a group_by bucket, a case-merged local) folds the
     block result with sp_poly_add, so the accumulation is a boxed poly value.
     Concrete typed arrays keep their int/float/string sum arms below. (#2872) */
  if (recv >= 0 && sp_streq(name, "sum") && nt_ref(nt, id, "block") >= 0 &&
      infer_type(c, recv) == TY_POLY)
    { *out = TY_POLY; return 1; }
  return 0;
}

/* Regexp and MatchData: Regexp.compile and the class methods, a Regexp receiver, a MatchData receiver (infer_call_inner's rules, in their order) */
static int infer_regexp_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind *out) {
  /* Regexp.compile is an alias for Regexp.new */
  if (recv >= 0 && sp_streq(name, "compile")) {
    if (const_recv_core_class(c, recv) == CORE_REGEXP) { *out = TY_REGEX; return 1; }
  }

  /* StringScanner instance methods */
  /* StringScanner: a native-bound class (packages/strscan); no arms here. */

  /* Regexp class methods */
  if (const_recv_core_class(c, recv) == CORE_REGEXP) {
    if ((sp_streq(name, "escape") || sp_streq(name, "quote")) && argc >= 1) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "union")) { *out = TY_REGEX; return 1; }  /* argc 0 = the never-matching /(?!)/ */
    if (sp_streq(name, "last_match") && argc == 0) { *out = TY_MATCHDATA; return 1; }
    if (sp_streq(name, "last_match") && argc == 1) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "linear_time?") && argc == 1) { *out = TY_BOOL; return 1; }
    if (sp_streq(name, "try_convert") && argc == 1) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "timeout") && argc == 0) { *out = TY_POLY; return 1; }   /* nil */
    if (sp_streq(name, "timeout") && argc == 1) { *out = TY_POLY; return 1; }   /* timeout= returns its arg */
    if (sp_streq(name, "timeout=") && argc == 1) { *out = TY_POLY; return 1; }
  }

  /* Regexp instance methods */
  if (recv >= 0 && rt == TY_REGEX) {
    const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
  }

  /* MatchData instance methods */
  if (recv >= 0 && rt == TY_MATCHDATA) {
    {
      const BuiltinOp *op = an_bop_find(c, id, rt, name, argc, nt_ref(nt, id, "block") >= 0);
      if (op && op->result != TY_UNKNOWN) { *out = an_bop_result(c, op, rt, id, argc, argv); return 1; }
    }
    if (sp_streq(name, "[]") && argc == 1 &&
        (comp_ntype(c, argv[0]) == TY_RANGE ||
         (nt_kind(nt, argv[0]) == NK_RangeNode)))
      { *out = TY_POLY_ARRAY; return 1; }   /* md[range] (#2532) */
    /* a boxed key that may be a Range answers an Array of groups for one
       and a group's String for an index or a name: a value of both kinds */
    if (sp_streq(name, "[]") && argc == 1 && comp_ntype(c, argv[0]) == TY_POLY &&
        cls_fact_may_hold_builtin(c, argv[0], CORE_RANGE))
      { *out = TY_POLY; return 1; }
    /* a splat of a run-time length: a group's String for one key, an Array of groups for two */
    if (sp_streq(name, "[]") && argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode) { *out = TY_POLY; return 1; }
    if (sp_streq(name, "[]") && argc == 1) { *out = TY_STRING; return 1; }
    if (sp_streq(name, "[]") && argc == 2) { *out = TY_POLY_ARRAY; return 1; }   /* md[start, length] (#2507) */
    if (sp_streq(name, "named_captures") && argc == 1) {
      /* symbolize_names: false or nil asks for the string keys (#3640); the
         codegen asks the same helper, so the emitted call matches this type */
      if (kwh_named_captures_string_keys(nt, argv[0])) { *out = TY_STR_POLY_HASH; return 1; }
      { *out = TY_SYM_POLY_HASH; return 1; }   /* symbolize (#2530) */
    }
  }
  return 0;
}

/* A query on a class constant (a Struct class's members and keyword_init?, Math.sqrt, the try_converts) and the container-read pre-arms (infer_call_inner's rules, in their order) */
/* Does every cover? a class of the program's own defines, among those the
   receiver of call `id` may hold, answer a truth value? One not known yet
   counts, as the fixpoint widens it once it is. */
static int user_cover_answers_bool(Compiler *c, int id) {
  int n = 0;
  const char *nm = "cover?";
  const PolyCand *pcs = comp_poly_candidates_at(c, id, nm, &n);
  for (int i = 0; i < n; i++) {
    if (pcs[i].native || pcs[i].mi < 0) continue;
    TyKind r = (TyKind)c->scopes[cplan_cand_target(c, id, nm, &pcs[i], 0)].ret;
    if (r != TY_BOOL && r != TY_UNKNOWN) return 0;
  }
  return 1;
}

static int infer_constant_query_call(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* A user singleton's return type wins over the builtin's, just as its
     call plan wins in emission and sharing. Inference reads a fresh plan. */
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  const char *cn = nt_is_const_ref_kind(rk) ? key_name(c, recv) : NULL;
  if (!an_builtin_only) {
    const CallPlan pl = cplan_const_user(c, id, recv, 1);
    if (pl.mi >= 0) {
      *out = an_user_call(c, id, pl.mi, UC_CMETH, pl.owner_ci);
      return 1;
    }
  }
  /* <StructClass>.members at the class level: symbol array, where the
     call reaches no program `members` (call_target) */
  if (recv >= 0 && sp_streq(name, "members") && argc == 0) {
    int mci = record_recv_class(c, recv);
    if (mci >= 0 && call_target(c, id, mci, name, CT_CMETHOD, NULL) < 0) { *out = TY_POLY_ARRAY; return 1; }
    /* `self.class.members`: codegen switches on the Struct class it holds */
    if (mci < 0 && an_struct_members_of_class_value(c, recv, infer_type(c, recv))) { *out = TY_POLY_ARRAY; return 1; }
  }
  if (recv >= 0 && sp_streq(name, "keyword_init?") && argc == 0) {
    int kci = record_recv_class(c, recv);
    if (kci >= 0 && call_target(c, id, kci, name, CT_CMETHOD, NULL) < 0) { *out = TY_POLY; return 1; }  /* nil/true/false */
  }
  /* Integer.sqrt(Bignum) -> Bignum (#2420) */
  if (recv >= 0 && sp_streq(name, "sqrt") && argc == 1 &&
      rk == NK_ConstantReadNode &&
      cn && sp_streq(cn, "Integer") &&
      infer_type(c, argv[0]) == TY_BIGINT) { *out = TY_BIGINT; return 1; }
  /* Hash[k: v] desugared to a bare hash literal: transparent passthrough */
  if (recv >= 0 && sp_streq(name, "__hash_brackets_kw")) { *out = infer_type(c, recv); return 1; }
  /* Hash[*args]: a hash of whatever kind the list builds at run time */
  if (recv >= 0 && sp_streq(name, "__hash_brackets_splat")) { *out = TY_POLY; return 1; }
  /* Hash[] with no arguments: an empty hash (same C type as a bare {}) */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 0 &&
      rk == NK_ConstantReadNode &&
      cn && sp_streq(cn, "Hash"))
    { *out = TY_STR_POLY_HASH; return 1; }
  /* Array/Integer/String/IO.try_convert(x) -> the value or nil (poly)
     (#2325, #2585) */
  if (recv >= 0 && name && sp_streq(name, "try_convert") && argc == 1 &&
      rk == NK_ConstantReadNode &&
      cn &&
      (sp_streq(cn, "Array") || sp_streq(cn, "Integer") ||
       sp_streq(cn, "String") || sp_streq(cn, "IO")))
    { *out = TY_POLY; return 1; }
  if (recv >= 0 && name && argc == 1 &&
      rk == NK_ConstantReadNode &&
      cn && sp_streq(cn, "Hash")) {
    if (sp_streq(name, "try_convert")) { *out = TY_POLY; return 1; }
  }
  /* container-read builtin pre-arms (#3234). The name/argc gates run
     FIRST: the infer_type(recv) probe recurses through the receiver's
     own call chain, and paying it for EVERY one-arg call re-infers each
     chain suffix once more per level -- exponential on deep chains (a
     Rails-scale tree went 23s -> >10min under it). Gated this way only
     the arm names below ever pay the probe. */
  if (recv >= 0 && argc == 1 &&
      (sp_streq(name, "cover?") || sp_streq(name, "gcdlcm") ||
       sp_streq(name, "sum") || sp_streq(name, "inject") ||
       sp_streq(name, "reduce")) &&
      infer_type(c, recv) == TY_POLY) {
    /* a Range answers a truth value, and so does a class of the program's
       own whose cover? does; one answering anything else ("odd", a boxed
       @v) is answered as it is, so the call is boxed */
    if (sp_streq(name, "cover?")) { *out = user_cover_answers_bool(c, id) ? TY_BOOL : TY_POLY; return 1; }
    if (sp_streq(name, "gcdlcm")) { *out = TY_POLY_ARRAY; return 1; }   /* a Bignum pair stays boxed (#4665) */
    if (sp_streq(name, "sum") && nt_ref(nt, id, "block") < 0) { *out = TY_POLY; return 1; }
    if ((is_reduce_alias(name)) &&
        nt_ref(nt, id, "block") < 0 && infer_type(c, argv[0]) == TY_SYMBOL) { *out = TY_POLY; return 1; }
  }
  return 0;
}

static int infer_send_blind(Compiler *c, int id, int recv, const char *name, TyKind *out) {
  const NodeTable *nt = c->nt;
  /* A retargeted `x.send(:m)` depends on the program's method ancestry and
     yielding scopes, not just the builtin receiver and argument kinds. */
  if ((nt->nodes[id].cflags & NT_CF_SEND_BLIND) && recv >= 0 && nt_ref(nt, id, "block") < 0) {
    int smi = call_target(c, id, -1, name, CT_TOP, NULL);
    if (smi >= 0 && !(smi < c->nscopes && c->scopes[smi].yields)) {
      TyKind srt = infer_type(c, recv);
      if (!send_blind_recv_owns(c, id, recv, srt, name)) { *out = an_user_call(c, id, smi, UC_SEND_BLIND, -1); return 1; }
      /* a boxed receiver answers by its class, the dispatch or the
         top-level def: boxed, as codegen's split hands either back */
      if (srt == TY_POLY) {
        an_user_call_record(c, id, smi, UC_POLY, -1);
        *out = TY_POLY; return 1;
      }
    }
  }

  return 0;
}

/* Symbol#eql? and #equal? state a bool in their rows; the last row of each
   name takes an operand of any other kind, so one is always found */
static TyKind infer_symbol_identity(Compiler *c, int id, const NodeTable *nt, const char *name, const int *argv) {
  const BuiltinOp *op = an_bop_find_arg(c, id, TY_SYMBOL, name, 1, argv, nt_ref(nt, id, "block") >= 0);
  return op && op->result != TY_UNKNOWN ? an_bop_result(c, op, TY_SYMBOL, id, 1, argv) : TY_BOOL;
}

/* A Symbol receiver: the table's rows (casecmp and clamp by the operand's
   kind), then the comparison whose answer turns on the operand
   (infer_call_inner's rules, in their order). TY_UNKNOWN when none answers. */
static TyKind infer_symbol_call(Compiler *c, int id, const NodeTable *nt, const char *name, int argc, const int *argv) {
  TyKind rt = TY_SYMBOL;
  {
    const BuiltinOp *op = an_bop_find_arg(c, id, rt, name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN) return an_bop_result(c, op, rt, id, argc, argv);
  }
  /* Symbol#to_proc answers a Proc whatever the name (desugar_symbol_var_block_arg
     makes it the lambda). A local it is written to is a Proc from the first
     round, so the lambda's `.call` sites type its parameter before the
     Integer default does -- and before a send of a computed name lowers its
     arms for that default. */
  if (sp_streq(name, "to_proc") && argc == 0 && nt_ref(nt, id, "block") < 0) return TY_PROC;
  /* Symbol#<=> is defined only between Symbols; String included, any other
     operand is not comparable and the result is nil (#3081) */
  if (sp_streq(name, "<=>") && argc == 1) {
    TyKind at = infer_type(c, argv[0]);
    if (at == TY_SYMBOL) return TY_INT;
    if (!ty_is_untyped(at)) return TY_NIL;
  }
  return TY_UNKNOWN;
}

/* --int-overflow=promote: an Integer Array's or Range's sum, and its
   inject / reduce with :+ or :*, can leave the word, and CRuby answers the
   Bignum. Typed poly (the boxed fold promotes) unless every operand is a
   constant the program wrote and the exact result fits an sp_int. */
static int promote_red_const(const NodeTable *nt, int n, long long *v) {
  return n >= 0 && nt_kind(nt, n) == NK_IntegerNode && infer_const_int_node(nt, n, v);
}
/* a long long result that is also an sp_int's (the overflow builtins: a
   32-bit build of the compiler has no __int128) */
static int prf_word(long long v) { return v <= (long long)INTPTR_MAX && v >= (long long)INTPTR_MIN; }
static int promote_red_fits(Compiler *c, int recv, int is_mul, int seed, int has_seed) {
  const NodeTable *nt = c->nt;
  int rn = nt_paren_single(nt, recv);
  long long acc = has_seed ? 0 : (is_mul ? 1 : 0);
  if (has_seed) { long long sv; if (!promote_red_const(nt, seed, &sv)) return 0; acc = sv; }
  if (rn >= 0 && nt_kind(nt, rn) == NK_ArrayNode) {
    int en = 0; const int *el = nt_arr(nt, rn, "elements", &en);
    int first = !has_seed;
    for (int i = 0; i < en; i++) {
      long long v; if (!promote_red_const(nt, el[i], &v)) return 0;
      if (first) { acc = v; first = 0; }
      else if (is_mul ? __builtin_mul_overflow(acc, v, &acc) : __builtin_add_overflow(acc, v, &acc)) return 0;
      if (!prf_word(acc)) return 0;
    }
    return 1;
  }
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode && !is_mul) {
    long long lo, hi;
    if (!promote_red_const(nt, nt_ref(nt, rn, "left"), &lo) ||
        !promote_red_const(nt, nt_ref(nt, rn, "right"), &hi)) return 0;
    if (nt_range_excl(nt, rn)) hi--;
    if (hi >= lo) {
      /* (lo + hi) * count / 2: one of the two is even, halved first */
      long long sum, cnt, tri;
      if (__builtin_add_overflow(lo, hi, &sum) || __builtin_sub_overflow(hi, lo, &cnt) ||
          __builtin_add_overflow(cnt, 1LL, &cnt)) return 0;
      if (cnt % 2 == 0 ? __builtin_mul_overflow(sum, cnt / 2, &tri) : __builtin_mul_overflow(sum / 2, cnt, &tri))
        return 0;
      if (__builtin_add_overflow(acc, tri, &acc)) return 0;
    }
    return prf_word(acc);
  }
  return 0;
}
static int infer_promote_reducer(Compiler *c, int id, TyKind rt, TyKind *out) {
  if (!g_promote_mode || (rt != TY_INT_ARRAY && rt != TY_RANGE)) return 0;
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || nt_ref(nt, id, "block") >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  int is_mul = 0, seed = -1;
  /* a Range's count / size: 2**63 + 1 for (-2**63..0) */
  if (rt == TY_RANGE && argc == 0 && (sp_streq(name, "count") || sp_streq(name, "size"))) {
    int rn = nt_paren_single(nt, recv);
    long long lo, hi;
    if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode &&
        promote_red_const(nt, nt_ref(nt, rn, "left"), &lo) &&
        promote_red_const(nt, nt_ref(nt, rn, "right"), &hi) &&
        ({ long long d; !__builtin_sub_overflow(hi, lo, &d) && d < (long long)INTPTR_MAX; })) return 0;
    /* an endless literal's count is Infinity, typed by the Range rules */
    if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode &&
        (nt_ref(nt, rn, "left") < 0 || nt_ref(nt, rn, "right") < 0)) return 0;
    *out = TY_POLY;
    return 1;
  }
  /* a Range's first(n): an endless one walks past 2**63 - 1 into Bignums,
     so only a literal with an end (which stops inside the word) keeps the
     Integer Array */
  if (rt == TY_RANGE && argc == 1 && sp_streq(name, "first")) {
    int rn = nt_paren_single(nt, recv);
    if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
      int hi = nt_ref(nt, rn, "right");
      if (hi >= 0 && nt_kind(nt, hi) != NK_NilNode && infer_type(c, hi) == TY_INT) return 0;
    }
    *out = TY_POLY_ARRAY;
    return 1;
  }
  if (sp_streq(name, "sum")) {
    if (argc > 1) return 0;
    if (argc == 1) { if (infer_type(c, argv[0]) != TY_INT) return 0; seed = argv[0]; }
  }
  else if (is_reduce_alias(name)) {
    if (argc < 1 || argc > 2 || nt_kind(nt, argv[argc - 1]) != NK_SymbolNode) return 0;
    const char *op = nt_str(nt, argv[argc - 1], "value");
    if (!op || !(sp_streq(op, "+") || sp_streq(op, "*"))) return 0;
    is_mul = sp_streq(op, "*");
    if (argc == 2) { if (infer_type(c, argv[0]) != TY_INT) return 0; seed = argv[0]; }
  }
  else return 0;
  if (promote_red_fits(c, recv, is_mul, seed, seed >= 0)) return 0;
  *out = TY_POLY;
  return 1;
}

/* Does class ci or an ancestor declare an alias? One an ancestor declared
   reaches the class too. */
static int chain_has_aliases(Compiler *c, int ci) {
  for (int k = ci; k >= 0 && k < c->nclasses; k = c->classes[k].parent)
    if (c->classes[k].naliases > 0) return 1;
  return 0;
}

/* An Array or Hash reopen that defines a builtin's name owns it, as the
   scalar reopens do: `class Array; def first = "arr"; end` makes
   `[1, 2].first` answer "arr" in CRuby. The builtin rows answered the
   element type, and codegen, which reached the reopen only for a name no
   builtin arm takes, called the builtin. Only a method the reopen itself
   defines: an Object reopen's `first` does not displace Array#first.
   With a block too, for a name the builtin does not have at all (a
   reopen's own `each_twice`): no builtin row types that call; and for a
   builtin's name the reopen defines without yielding (`def each(*a) =
   a.size`), which leaves the block unused, as codegen calls it
   (reopen_override_block_ok). The reopen's method, or -1. */
static int ty_array_or_hash(TyKind t) { return ty_is_array(t) || ty_is_obj_array(t) || ty_is_hash(t); }
/* The program's method of the name a boxed Array's or Hash's lookup finds
   (the class reopened, or a module prepended or included into it), or -1. */
int an_builtin_reopen_owner(Compiler *c, int id, int core, const char *name) {
  int aci = comp_core_class(c, core);
  /* (a call a desugar marked builtin, a lowered super's, is the builtin's) */
  if (aci < 0 || !name || (id >= 0 && cplan_builtin_call(c, id))) return -1;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, id, aci, name, 0, &ml);
  if (mi < 0 || ml.def_class < 0 || ml.def_class == comp_core_class(c, CORE_OBJECT) ||
      ml.def_class == comp_core_class(c, CORE_KERNEL) || cplan_reopen_runs_builtin(c, id, mi))
    return -1;
  /* (the call a super of the method lowers to, in the method's own body: the builtin's) */
  const Scope *es = id >= 0 ? comp_scope_of(c, id) : NULL;
  if (es && es->name && c->scopes[mi].name && es->class_id == c->scopes[mi].class_id &&
      sp_streq(es->name, c->scopes[mi].name))
    return -1;
  return mi;
}
int an_poly_builtin_owner(Compiler *c, int id, const char *name) {
  int mi = an_builtin_reopen_owner(c, id, CORE_ARRAY, name);
  return mi >= 0 ? mi : an_builtin_reopen_owner(c, id, CORE_HASH, name);
}
static int reopen_owner_of(Compiler *c, int id, int cn, const char *name) {
  /* A block-carrying call of a builtin's name is the reopen's only when it
     does not yield; asked first whether the program reopens the class at
     all, counted again only as the class table grows (a lookup before the
     table is frozen scans it, and most such calls are a plain `each`) */
  if (nt_ref(c->nt, id, "block") >= 0 && builtin_method_known(core_class_name(cn), name)) {
    static int ahr_n = -1, ahr_any = 0;
    if (ahr_n != c->nclasses) {
      ahr_n = c->nclasses;
      ahr_any = comp_core_class(c, CORE_ARRAY) >= 0 || comp_core_class(c, CORE_HASH) >= 0 ||
                comp_core_class(c, CORE_RANGE) >= 0 || comp_core_class(c, CORE_SYMBOL) >= 0;
    }
    if (!ahr_any) return -1;
  }
  int aci = comp_core_class(c, cn);
  MethodLookup ml = { .def_class = -1 };
  int ami = aci >= 0 ? call_target(c, id, aci, name, 0, &ml) : -1;
  /* the reopen's own method under this very name: an alias taken before the
     reopen (`alias orig_first first`) still names the builtin. An alias the
     reopen makes of its own method (`alias_method :to_param, :to_query`)
     names that method, ahead of an Object one of the name. */
  if (ami < 0 || ml.def_class != aci || !c->scopes[ami].name) return -1;
  if (!sp_streq(c->scopes[ami].name, name)) {
    int ab = 0;
    const char *an = comp_resolve_alias_ex(c, aci, name, NULL, &ab);
    if (ab || !an || sp_streq(an, name) || !sp_streq(an, c->scopes[ami].name)) return -1;
  }
  if (cplan_reopen_runs_builtin(c, id, ami)) return -1;
  return ami;
}
static int array_hash_reopen_owner(Compiler *c, int id, TyKind rt, const char *name) {
  return reopen_owner_of(c, id, ty_is_hash(rt) ? CORE_HASH : CORE_ARRAY, name);
}
/* The method the program's reopen of builtin core id cn (CORE_ARRAY, CORE_HASH,
   CORE_RANGE or CORE_SYMBOL) defines itself under call id's name, which the call
   reaches over the builtin's (a module the reopen includes does not
   displace the builtin's method). -1 for none, and for a call marked
   builtin_only. A rewrite that turns the call into another builtin's asks
   it first. */
int an_reopen_owner(Compiler *c, int id, int cn) {
  const char *name = nt_str(c->nt, id, "orig_name") ? nt_str(c->nt, id, "orig_name") : nt_str(c->nt, id, "name");
  if (!name || cplan_builtin_call(c, id)) return -1;
  int mi = reopen_owner_of(c, id, cn, name);
  /* (a Symbol or Range one; an Array or Hash one keeps the answer the
     inference arm above gives it) */
  if (mi >= 0 && c->scopes[mi].is_include_copy && builtin_method_known(core_class_name(cn), name) &&
      (cn == CORE_SYMBOL || cn == CORE_RANGE)) return -1;
  return mi;
}
int an_reopen_owner_named(Compiler *c, int id, int cn, const char *name) {
  if (cplan_builtin_call(c, id)) return -1;
  return reopen_owner_of(c, id, cn, name);
}

static TyKind infer_call_prelude(Compiler *c, int id) {
  /* `<proc>.binding.receiver` (proc_binding_selves): the self the proc's
     block was made in, any object; the `binding` between stands for its
     proc, which only the chain reads */
  if (nt_int(c->nt, id, "proc_binding", 0) || nt_int(c->nt, id, "proc_binding_recv", 0)) {
    int b = nt_int(c->nt, id, "proc_binding", 0) ? id : nt_ref(c->nt, id, "receiver");
    int pr = b >= 0 ? nt_ref(c->nt, b, "receiver") : -1;
    TyKind pt = pr >= 0 ? infer_type(c, pr) : TY_UNKNOWN;
    if (pt == TY_PROC || (pt == TY_POLY && !an_proc_binding_poly_user(c)) || pt == TY_CURRY)
      return b == id ? pt : TY_POLY;
  }
  if (an_push_widens_fresh(c, id)) return TY_POLY_ARRAY;
  if (c->n_cext_extensions) {
    if (nt_int(c->nt, id, "cext_const_read", 0)) {
      if (nt_int(c->nt, id, "cext_const_missing", 0)) return TY_POLY;
      int value = nt_int(c->nt, id, "cext_const_node", 0) - 1;
      if (value >= 0) {
        TyKind type = infer_type(c, value);
        return type;
      }
      int recv = nt_ref(c->nt, id, "receiver"), argc = 0, an = nt_ref(c->nt, id, "arguments");
      const int *argv = an >= 0 ? nt_arr(c->nt, an, "arguments", &argc) : NULL;
      TyKind out = TY_POLY;
      infer_universal_call(c, id, c->nt, "const_get", recv, argc, argv, TY_CLASS, TY_UNKNOWN, &out);
      return out;
    }
    const char *cn = nt_str(c->nt, id, "name");
    int synthetic = nt_int(c->nt, id, "cext_synthetic", 0);
    if (synthetic && cn && (sp_streq(cn, "__cext_invoke") || sp_streq(cn, "__cext_constant_value") || sp_streq(cn, "__cext_box") || sp_streq(cn, "__cext_class_key"))) return TY_POLY;
    if (synthetic && cn && sp_streq(cn, "__cext_init")) return TY_NIL;
    if (synthetic && cn && sp_streq(cn, "__cext_share_new_array")) return TY_POLY_ARRAY;
    if (cn && sp_streq(cn, "source_location")) {
      int recv = nt_ref(c->nt, id, "receiver");
      int target = recv >= 0 ? method_obj_target_mi(c, method_recv_node(c, recv)) : -1;
      if (target >= 0 && c->scopes[target].def_node >= 0 && nt_int(c->nt, c->scopes[target].def_node, "cext_extension", 0))
        return TY_NIL;
    }

  }
  /* the call is inferred afresh: only the row this pass answers with counts */
  /* the builtin-only re-derivation (an_builtin_answer) asks what the call
     would be with no user method: not the call's answer, so it neither
     clears nor makes the call's records (the builtin-op one is the call's
     for a desugar-built call, an_bop_records). A pinned emission trial is
     likewise hypothetical: its target must not replace the call's. */
  if (an_bop_records(c, id)) c->bop_inf[id] = NULL;
  if (g_plan_check && !an_builtin_only && !an_pure_reads && id != an_pinned_node &&
      id >= 0 && id < c->node_cap)
    c->ucall_inf[id].via = UC_NONE;

  if (!an_builtin_only && nt_name_has(c->nt, id, BN_IVAR_REFLECTION_NAME)) {
    CallPlan p = cplan_send_arm(c, id);
    if (p.mi >= 0 && p.dispatch == CP_DIRECT)
      return an_user_call(c, id, p.mi, p.via, p.owner_ci);
  }
  return TY_UNKNOWN;
}

/* The exception accessors infer_call_inner types on a poly receiver: the
   ones sp_poly_exc_acc answers with a boxed value. */
static int is_poly_exc_boxed_accessor(Compiler *c, int id, const char *name) {
  return (an_exc_um_reentry(id) && exc_um_only_acc(name)) || exc_own_acc(c, name) || sp_streq(name, "backtrace") || sp_streq(name, "result") || sp_streq(name, "errno") ||
         sp_streq(name, "error_code") || sp_streq(name, "key") || sp_streq(name, "receiver") || sp_streq(name, "matchee") ||
         sp_streq(name, "args") || sp_streq(name, "private_call?") ||
         sp_streq(name, "signo") || sp_streq(name, "signm") ||
         sp_streq(name, "line") || sp_streq(name, "column") ||
         is_enc_error_reader(name);
}
/* ...called with no argument, and #exception with or without a message:
   the receiver or a copy of it, boxed (the emitter's poly arm) */
static int is_poly_exc_boxed_call(Compiler *c, int id, const char *name, int argc) {
  return (argc == 0 && is_poly_exc_boxed_accessor(c, id, name)) || (argc <= 1 && sp_streq(name, "exception"));
}

/* A push onto a typed Array a builtin call just built (`s.scan(/\d+/) << 99`,
   `str.split << x`), given an element of another kind the typed Array cannot
   hold: no variable holds the Array to widen, so the push answers the general
   Array it becomes (the codegen rebuilds the fresh Array as one,
   emit_push_lift). 1 for such a call. */
int an_push_widens_fresh(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  int push = nt_name_has(nt, id, BN_P_IS_PUSH_ALIAS);
  const char *nm = nt_str(nt, id, "name");
  int cat = !push && nm && sp_streq(nm, "concat");
  if (!nm || !(push || cat)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind rt = infer_type(c, recv);
  /* `(a; fresh)` answers its last statement's Array, held by nothing else either */
  while (nt_kind(nt, recv) == NK_ParenthesesNode) {
    int body = nt_ref(nt, recv, "body"), cnt = 0;
    const int *stmts = body >= 0 ? nt_arr(nt, body, "body", &cnt) : NULL;
    if (cnt < 1 || !stmts) break;
    recv = stmts[cnt - 1];
  }
  if (nt_kind(nt, recv) != NK_CallNode) return 0;
  if (!ty_is_prim_array(rt)) return 0;
  /* a program's own Array#push (or <<) answers what it answers */
  if (!cplan_builtin_call(c, id) && array_hash_reopen_owner(c, id, rt, nm) >= 0) return 0;
  /* a fresh Array frozen in the same chain (`str.split.freeze << 1`) is
     still held by nothing else: the general Array it becomes keeps the
     frozen flag, so the push raises CRuby's FrozenError */
  int fr = nt_paren_single(nt, recv);
  int fa = nt_ref(nt, fr, "arguments");
  if (nt_name_is(nt, fr, SYM_FREEZE) &&
      nt_ref(nt, fr, "receiver") >= 0 && fa < 0 && nt_ref(nt, fr, "block") < 0 &&
      !nt_safe_nav(nt, fr) && cplan_user_fresh(c, fr).mi < 0)
    recv = nt_ref(nt, fr, "receiver");
  if (!is_fresh_array(c, recv)) return 0;
  TyKind elem = ty_array_elem(rt);
  int a = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  /* concat splices each argument's elements: a typed Array of another
     kind (an Integer stays an Integer beside Floats, as CRuby keeps it) */
  if (cat) {
    int other = 0;
    for (int k = 0; k < ac; k++) {
      if (nt_kind(nt, av[k]) == NK_SplatNode) return 0;
      TyKind at = infer_type(c, av[k]);
      if (at != TY_STR_ARRAY && at != TY_INT_ARRAY && at != TY_FLOAT_ARRAY && at != TY_POLY_ARRAY) return 0;
      if (at != rt) other = 1;
    }
    return other;
  }
  for (int k = 0; k < ac; k++) {
    if (nt_kind(nt, av[k]) == NK_SplatNode) return 0;
    TyKind at = infer_type(c, av[k]);
    int scalar = at == TY_INT || at == TY_FLOAT || at == TY_STRING || at == TY_SYMBOL || at == TY_BOOL ||
                 at == TY_BIGINT;
    /* (an Integer beside Floats stays an Integer, as CRuby keeps it) */
    if (scalar && at != elem) return 1;
  }
  return 0;
}

/* A push onto the Array a builtin call built for a boxed receiver
   (`name.to_s.scan(/\d+/) << 99`, where another class's to_s and scan make
   the call a dispatch): the String arm answers a typed Array, boxed, and the
   push of another kind could not store into it. The call's builtin arms,
   which build that Array and so hold it alone, box it as the general Array
   when its kind cannot take what the push stores (emit_builtin_arm_boxed); an
   arm of a method of the program's is left as it is, its Arrays widened
   where they are built (widen_boxed_array_sources). Answers the kinds the
   push stores (AN_LIFT_*), 0 for any other call. */
int an_push_lifts_boxed(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  if (!nm || recv < 0 || !is_push_alias(nm) || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
  int r = nt_paren_single(c->nt, recv);
  if (nt_kind(nt, r) != NK_CallNode || nt_ref(nt, r, "receiver") < 0 || nt_safe_nav(nt, r)) return 0;
  const char *rn = nt_str(nt, r, "name");
  if (!fresh_array_builtin_name(rn) || infer_type(c, recv) != TY_POLY) return 0;
  /* (an Array subclass's `dup` is an instance of that class, boxed as its builtin) */
  if (c->has_arysub) return 0;
  /* a program's own Array#push (or <<) answers what it answers */
  if (!cplan_builtin_call(c, id) &&
      (array_hash_reopen_owner(c, id, TY_STR_ARRAY, nm) >= 0 || array_hash_reopen_owner(c, id, TY_POLY_ARRAY, nm) >= 0))
    return 0;
  int a = nt_ref(nt, id, "arguments"), ac = 0, kinds = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  for (int k = 0; k < ac; k++) {
    if (nt_kind(nt, av[k]) == NK_SplatNode) return 0;
    TyKind at = infer_type(c, av[k]);
    if (at == TY_INT) kinds |= AN_LIFT_INT;
    else if (at == TY_FLOAT) kinds |= AN_LIFT_FLOAT;
    else if (ty_is_string(at)) kinds |= AN_LIFT_STRING;
    else if (at == TY_SYMBOL) kinds |= AN_LIFT_SYMBOL;
    else if (at == TY_BOOL || at == TY_BIGINT) kinds |= AN_LIFT_OTHER;
    else if (at != TY_NIL) return 0;
  }
  return kinds;
}

/* The receiverless calls the Enumerator desugaring emits: __enum_chain_of
   and __enum_pairs construct Enumerators, __enum_count_int converts a count,
   and __enum_item projects a yielded step to a boxed Ruby item. */
static int infer_enum_desugar_call(const NodeTable *nt, int id, const char *name, int argc, TyKind *out) {
  if (argc == 2 && an_builtin_enum_item_call(nt, id)) { *out = TY_POLY; return 1; }
  /* (__enum_pairs(pairs, receiver, memo): a blockless each_with_object's) */
  if (argc == 3 && sp_streq(name, "__enum_pairs")) { *out = TY_ENUMERATOR; return 1; }
  /* (__aseq_step(recv, limit, step): a blockless step's Enumerator::ArithmeticSequence) */
  if (argc == 3 && sp_streq(name, "__aseq_step")) { *out = TY_ENUMERATOR; return 1; }
  if (argc != 1) return 0;
  if (sp_streq(name, "__enum_chain_of") || sp_streq(name, "__enum_pairs")) { *out = TY_ENUMERATOR; return 1; }
  if (sp_streq(name, "__enum_count_int")) { *out = TY_INT; return 1; }
  return 0;
}

/* obj.methods / public_methods / singleton_methods the compiler lists: on
   a typed user object (an_object_methods_listable) or a builtin value
   (an_value_methods_class) */
/* See analyze.h: obj.methods / public_methods / singleton_methods on a boxed
   receiver, which the emitter lists per class
   (emit_poly_object_methods_reflection). The arguments are a list's, no
   class the receiver can hold (poly_recv_classes; every instantiated class
   of the program when the walk bounds none) defines a method or a reader
   of the name itself, which the call would reach instead, and some class
   it can hold lists the name (an_object_methods_listable); one that does
   not (an exception, a native class, a class under a builtin) is answered
   with a NotImplementedError naming it, should the receiver be its
   instance. */
int an_poly_object_methods_listable(Compiler *c, int id, const char *name, int argc, const int *argv) {
  if (!name || (!sp_streq(name, "methods") && !sp_streq(name, "public_methods") &&
                !sp_streq(name, "private_methods") && !sp_streq(name, "protected_methods") &&
                !sp_streq(name, "singleton_methods"))) return 0;
  if (nt_ref(c->nt, id, "block") >= 0 || an_object_methods_all_arg(c, -1, argc, argv) < 0 ||
      cplan_core_method(c, id, CORE_OBJECT, name) >= 0) return 0;
  int nk = 0;
  const int *ks = poly_recv_classes(c, id, &nk);
  int n = ks ? nk : c->nclasses, any = 0;
  for (int i = 0; i < n; i++) {
    int k = ks ? ks[i] : i;
    if (k < 0 || k >= c->nclasses || is_builtin_reopen(c->classes[k].name)) continue;
    /* (a class of its own reader or method of the name rules the list out
       whether or not the census has seen it built yet: compute_instantiated
       re-derives types while every class reads as not built, and a list
       typed then stayed where the dispatch's arm answers the reader) */
    if (call_answers(c, id, k, name, 0, NULL)) return 0;
    if (c->classes[k].instantiated && an_object_methods_listable(c, id, k, name)) any = 1;
  }
  return any;
}

/* an_value_methods_class at call id: a boxed receiver's list, unless a
   class the receiver can hold has its own reader of the name,
   an attr or a Struct member (#10345), which the dispatch calls */
const char *an_value_methods_class_at(Compiler *c, int id, int recv, TyKind rt, const char *name, int argc,
                                      const int *argv) {
  const char *cn = an_value_methods_class(c, recv, rt, name, argc, argv);
  if (!cn || cn[0] || an_builtin_only) return cn;
  int nk = 0;
  const int *ks = poly_recv_classes(c, id, &nk);
  for (int i = 0, n = ks ? nk : c->nclasses; i < n; i++) {
    int k = ks ? ks[i] : i;
    /* (built or not yet seen built: see an_poly_object_methods_listable) */
    if (k >= 0 && k < c->nclasses && call_answers(c, id, k, name, 0, NULL))
      return NULL;
  }
  return cn;
}

static int infer_methods_listed(Compiler *c, int id, int recv, TyKind rt, const char *name, int argc,
                                const int *argv) {
  if (recv >= 0 && ty_is_object(rt) &&
      (sp_streq(name, "methods") || sp_streq(name, "public_methods") || sp_streq(name, "private_methods") ||
       sp_streq(name, "protected_methods") || sp_streq(name, "singleton_methods")) &&
      an_object_methods_all_arg(c, ty_object_class(rt), argc, argv) >= 0 &&
      an_object_methods_listable(c, id, ty_object_class(rt), name))
    return 1;
  if (recv >= 0 && rt == TY_POLY && an_poly_object_methods_listable(c, id, name, argc, argv)) return 1;
  /* (the builtin's own answer, the default arm of a boxed call beside a
     class of the program that defines the name itself: a list, of every
     receiver no class's own method took, whatever its arguments pick;
     emit_poly_default_object_list) */
  if (an_builtin_only && recv >= 0 && rt == TY_POLY && nt_kind(c->nt, recv) != NK_SelfNode &&
      nt_ref(c->nt, id, "block") < 0 && an_object_methods_all_arg(c, -1, argc, argv) >= 0 &&
      (sp_streq(name, "methods") || sp_streq(name, "public_methods") || sp_streq(name, "private_methods") ||
       sp_streq(name, "protected_methods") || sp_streq(name, "singleton_methods")))
    return 1;
  return an_value_methods_class_at(c, id, recv, rt, name, argc, argv) != NULL;
}

/* A Kernel#Complex operand whose type is no number and has no conversion
   CRuby would take: anything but a number, a String, nil or a Boolean (which
   have their own arms), such as a Symbol, an Array, a Hash, a Range or one
   of the program's objects that is no Numeric, while no to_c is defined that
   Complex would call. It is CRuby's TypeError, or nil under exception: false. */
/* A Kernel#Complex operand that is one of the program's objects and no
   Numeric: the runtime converts a lone one through its #to_c and answers
   "not a real" for one of two, so it goes boxed */
int an_complex_operand_object(Compiler *c, TyKind t) {
  if (!ty_is_object(t)) return 0;
  int num = comp_builtin_class_named(c, "Numeric");
  return !(num >= 0 && is_descendant(c, ty_object_class(t), num));
}

int an_complex_operand_no_number(Compiler *c, TyKind t) {
  if (ty_is_untyped(t) || ty_is_nil_or_void(t) || t == TY_BOOL || ty_is_numeric(t) || t == TY_STRING ||
      t == TY_COMPLEX || t == TY_RATIONAL)
    return 0;
  if (ty_is_object(t)) {
    int num = comp_builtin_class_named(c, "Numeric");
    if (num >= 0 && is_descendant(c, ty_object_class(t), num)) return 0;
  }
  return !an_user_defines_method(c, "to_c") && !an_user_defines_method(c, "method_missing") &&
         !an_prog_names_method("to_c");
}

/* The program may give some object a to_r or to_int that Kernel#Rational
   would call: it defines either (or method_missing), names either (an
   attr_reader, a Struct or Data member), or has a Numeric subclass, whose
   Numeric#to_int calls its own to_i. */
int an_rational_conv_maybe(Compiler *c) {
  if (an_user_defines_method(c, "to_r") || an_user_defines_method(c, "to_int") ||
      an_user_defines_method(c, "method_missing") ||
      an_prog_names_method("to_r") || an_prog_names_method("to_int")) return 1;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(c->nt, dk[dh], cid) {
    int sup = class_def_is_class(c->nt, cid) ? class_def_super(c->nt, cid) : -1;
    const char *sn = sup >= 0 ? nt_str(c->nt, sup, "name") : NULL;
    if (sn && sp_streq(sn, "Numeric")) return 1;
  }
  return 0;
}

/* A Kernel#Rational operand of one of the program's classes that is boxed
   as itself, with its own class id: it converts through its own #to_r or
   #to_int (sp_kernel_rational_obj, the conversion bridge's rows), and raises
   CRuby's TypeError where it has neither. An Array, Hash, String, Time or
   Range subclass instance is boxed as its builtin (arysub_box_id) and is
   not one. */
int an_rational_operand_own_conv(Compiler *c, TyKind t) {
  return ty_is_object(t) && c->classes[ty_object_class(t)].ary_root <= 0;
}

/* Could a #to_r, #to_int or method_missing the program gives class `o`
   answer for an operand of class `cid` (-1: a builtin's value)? One of a
   module, a reopened builtin or the top level may be any value's; a plain
   class's only its own instances' and its descendants'. */
static int rat_conv_owner_reaches(Compiler *c, int o, int cid) {
  if (o < 0 || o >= c->nclasses) return 1;
  if (comp_class_is_module(c, &c->classes[o])) return 1;
  if (!comp_class_in_namespace(c, o) && is_builtin_reopen(c->classes[o].name)) return 1;
  return cid >= 0 && is_descendant(c, cid, o);
}

/* A Kernel#Rational operand that is no number, in a program that defines a
   #to_r or #to_int (an_rational_conv_maybe) which cannot reach it: an Array,
   a Hash, a Symbol, true, or an object of an Array, Hash, String or Time
   subclass, boxed as its builtin (arysub_box_id). It converts as it does in
   a program with none of them: a String's text parsed (whatever #to_r its
   subclass has, as CRuby reads a String first), a Time through Time#to_r,
   any other the TypeError. */
int an_rational_operand_conv_free(Compiler *c, TyKind t) {
  if (ty_is_untyped(t) || ty_is_nil_or_void(t) || ty_is_numeric(t) || t == TY_STRING || t == TY_RATIONAL ||
      t == TY_COMPLEX || t == TY_TIME)
    return 0;
  int cid = -1;
  if (ty_is_object(t)) {
    cid = ty_object_class(t);
    if (cid < 0 || cid >= c->nclasses || c->classes[cid].ary_root <= 0) return 0;
    if (comp_ary_is_str(c, cid)) cid = -1;   /* read as its String */
  }
  static const char *const conv[] = { "to_r", "to_int", "method_missing", NULL };
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || sc->is_cmethod || !str_in(sc->name, conv)) continue;
    if (rat_conv_owner_reaches(c, sc->class_id, cid)) return 0;
  }
  for (int k = 0; k < c->nclasses; k++)
    for (int r = 0; r < c->classes[k].nreaders; r++)
      if (c->classes[k].readers[r] && str_in(c->classes[k].readers[r], conv) && rat_conv_owner_reaches(c, k, cid))
        return 0;
  return 1;
}

/* A Kernel#Rational operand of a type that is no number Rational takes: not
   a number, a String, nil or a Time (Time#to_r), such as a Symbol, an Array,
   a Range, true or one of the program's objects, while the program cannot
   convert one itself (an_rational_conv_maybe). One is CRuby's TypeError, or
   nil under exception: false. */
int an_rational_operand_no_number(Compiler *c, TyKind t) {
  if (ty_is_untyped(t) || ty_is_nil_or_void(t) || ty_is_numeric(t) || t == TY_STRING || t == TY_RATIONAL ||
      t == TY_COMPLEX || t == TY_TIME)
    return 0;
  return !an_rational_conv_maybe(c);
}

/* Complex(x, exception: false) or Rational(x, exception: false) can answer
   nil: a String x, or a nil, boxed or nullable numeric x beside a keyword
   argument (#3893); a Boolean x, or one that is no number, answers nil under
   Complex too, and an x that is no number under Rational, as does an
   object of the program's classes, whose #to_r or #to_int may fail or be
   missing (an_rational_operand_own_conv). */
static int conv_arg_can_answer_nil(Compiler *c, const NodeTable *nt, const char *name, const int *argv) {
  TyKind a0 = infer_type(c, argv[0]);
  if (a0 == TY_STRING) return 1;
  if (nt_kind(nt, argv[1]) != NK_KeywordHashNode) return 0;
  if (a0 == TY_NIL || a0 == TY_POLY) return 1;
  if (sp_streq(name, "Rational") && an_rational_operand_own_conv(c, a0)) return 1;
  if (sp_streq(name, "Rational") && an_rational_conv_maybe(c) && an_rational_operand_conv_free(c, a0)) return 1;
  if ((a0 == TY_BOOL || an_complex_operand_no_number(c, a0) || an_complex_operand_object(c, a0)) &&
      sp_streq(name, "Complex")) return 1;
  if (sp_streq(name, "Rational") && an_rational_operand_no_number(c, a0)) return 1;
  /* an empty `[]` or `{}`, whose type reads untyped (node_is_empty_container) */
  if (sp_streq(name, "Rational") && ty_is_untyped(a0) && !an_rational_conv_maybe(c) &&
      nt_kind(nt, nt_paren_single(nt, argv[0])) != NK_KeywordHashNode &&
      node_is_empty_container(c, argv[0])) return 1;
  return (ty_is_int_or_float(a0)) && nullable_int_value(c, argv[0]);
}

/* Hash#default_proc: the stored Hash.new{} block as a first-class Proc
   (NULL-encoded nil when the hash has none). The family's row states the
   Proc and is recorded; a call with a block finds no row and answers the
   Proc as well. */
static TyKind infer_hash_default_proc(Compiler *c, int id, TyKind rt) {
  const BuiltinOp *op = an_bop_find(c, id, bop_family_of(rt), "default_proc", 0,
                                    nt_ref(c->nt, id, "block") >= 0);
  return op ? bop_result(op, rt) : TY_PROC;
}

/* Resolve before the boxed-receiver rules: the reader's slot is poly
   even when it holds just one class (#4426). */
static int infer_accessor_call(Compiler *c, int id, TyKind *out) {
  CplanAccessorArms a = cplan_accessor_arms(c, id);
  if (!a.n) return 0;
  CplanAccessorArm first = a.arm[0];
  if (a.n == 1) {
    free(a.arm);
    *out = an_user_call(c, id, first.mi, UC_CMETH, first.cls);
    return 1;
  }
  TyKind r = TY_UNKNOWN;
  for (int k = 0; k < a.n; k++)
    r = ty_unify(r, method_call_ret(c, a.arm[k].mi, id));
  free(a.arm);
  if (r == TY_UNKNOWN) return 0;
  an_user_call_record(c, id, first.mi, UC_CMETH, first.cls);
  *out = r;
  return 1;
}

/* A receiverless builtin the rows name (BOP_KERNEL), where the call plan gives it the call: the row's result. */
static int infer_kernel_row(Compiler *c, int id, const char *name, int argc, const int *argv, TyKind *out) {
  if (!cplan_kernel_row(c, id, name)) return 0;
  const BuiltinOp *kop = an_bop_find_arg(c, id, BOP_KERNEL, name, argc, argv, nt_ref(c->nt, id, "block") >= 0);
  if (!kop || kop->result == TY_UNKNOWN) return 0;
  AnBopArgs a = { c, argv };
  *out = bop_result_args(kop, BOP_KERNEL, argc, an_bop_arg_type, &a, 0);
  return *out != TY_UNKNOWN;
}

/* ENV's setter can answer a String subclass, and an assignment can
   retain a non-String operand that supplied the converted String. */
static TyKind infer_env_store_result(Compiler *c, int argc, const int *argv) {
  if (argc != 2) return TY_POLY;
  TyKind value = infer_type(c, argv[1]);
  return value == TY_STRING || value == TY_NIL ? TY_STRING : TY_POLY;
}

/* A call with NO receiver resolves the way CRuby's ancestry does: the
   enclosing scope's own chain first, then Object -- where a top-level `def`
   lands -- and only then a Kernel builtin. The user-method arm further down
   said the second part already, but the Kernel arms are reached by POSITION
   and several sit above it, so `caller`, `p`, `puts` and `loop` were typed
   from the builtin while codegen called the user's method: the local was
   declared sp_StrArray * and assigned a const char *. One rule, asked before
   any builtin arm, keeps the two halves of the compiler on the same method.
   The type, into *out, where self's chain or Object answers (the join
   infer_call_inner asks before its Kernel arms); 0 where neither does. */
static int an_bare_type(Compiler *c, int id, const char *name, TyKind *out) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "receiver") >= 0) return 0;
  /* (a call the owner raises for, cplan_bare_raises_at, stands for the raise's placeholder: nil boxed,
     emit_raise_placeholder's for a call with no type) */
  if (cplan_bare_raises_at(c, id, ie_class_of(c, id))) return *out = TY_POLY, 1;
  int vis = nt_str(nt, id, "vis_enforce") != NULL;
  if (vis || nt_ref(nt, id, "block") >= 0) return 0;
  int bmi = call_target(c, id, -1, name, CT_TOP | CT_INCLUDED, NULL);
  int bvia = bmi >= 0 && c->scopes[bmi].class_id >= 0 && !c->scopes[bmi].is_cmethod ? UC_INCLUDED : UC_TOP;
  if (bmi >= 0) {
    Scope *bsc = comp_scope_of(c, id);
    /* in a block run by instance_eval, self is the receiver (#7213) */
    int biec = ie_class_of(c, id);
    int bcls = biec >= 0 ? biec : bsc ? bsc->class_id : -1;
    /* (self's chain owns the name ahead of Object, as the codegen twin asks it: cplan_bare_owned) */
    int shadowed = cplan_bare_owned(c, id, cplan_bare_self_at(c, id, biec, -1));
    /* Module#name precedes Object's def even when their return types differ. */
    if (biec < 0 && is_class_name_name(name) && call_is_cmethod_class_name(c, id))
      return *out = TY_STRING, 1;
    /* A callee that yields carries a block parameter in its C signature,
       which the arm below is what establishes: answering here left the call
       site and the definition disagreeing about the signature. */
    /* a top-level def a descendant of self's class overrides: the switch
       on self's class answers any of their returns (cplan_self_root_override) */
    if (!shadowed && bvia == UC_TOP && bsc && biec < 0 && cplan_self_root_override(c, id, bcls, bmi))
      return *out = dispatch_ret_over(c, bcls, name, 0, bmi, an_user_call(c, id, bmi, UC_INST, bcls), id), 1;
    if (!shadowed && !(bmi < c->nscopes && c->scopes[bmi].yields))
      return *out = an_user_call(c, id, bmi, bvia, bvia == UC_TOP ? -1 : c->scopes[bmi].class_id), 1;
  }
  /* ...and the first part of that sentence, which only the per-arm
     `!cplan_kernel_owned` guards said, one name at a time: the
     enclosing chain's OWN method answers before any Kernel builtin, with
     no top-level def of the name anywhere. A module's sibling call is the
     shape that has none -- `module_function; def trap(m) = raise(...)`
     beside a `def div` that calls `trap(...)` -- and the Kernel arms below
     claimed it (#4592). Same ownership test the codegen twin makes. */
  if (bmi < 0 && ie_class_of(c, id) < 0 && cplan_kernel_owned_in_tree(c, id)) {
    Scope *osc = comp_scope_of(c, id);
    int ocls = osc ? osc->class_id : -1;
    int omi = call_target(c, id, ocls, name, osc && osc->is_cmethod ? CT_CMETHOD : 0, NULL);
    /* the same answer the implicit-self arm below gives, overrides
       included: codegen's dispatch switches over every descendant's
       override, so the type must hold each of their returns. Answering
       the base's declared return alone typed `@snap = attributes` a
       Hash where the switch answered sp_RbVal (#4600). */
    /* (a reader nearer than the def it overrides answers instead, as the
       emitted read does: call_target gives no scope there, #7303) */
    if (omi >= 0 && omi < c->nscopes && !c->scopes[omi].yields && osc)
      return *out = an_self_call_ret(c, osc, name, omi, id), 1;
  }
  return 0;
}

/* The type call node id answers, from its receiver, name and arguments:
   the rules below, in their order, the first that knows the call deciding
   it. */
/* A Kernel#Rational operand of the program's classes that converts
   through its own #to_r or #to_int (an_rational_operand_own_conv), where
   that answer may be more than an sp_Rational holds: a #to_r answering a
   boxed value (a big Rational), a #to_int a boxed value or a Bignum. The
   call is then boxed (sp_poly_kernel_rational_v converts it). The methods
   are the ones the call reaches (its site, ic_operand_host). */
static int rat_obj_conv_wide(Compiler *c, int arg) {
  TyKind t = infer_type(c, arg);
  if (!an_rational_operand_own_conv(c, t) || comp_ty_value_obj(c, t)) return 0;
  int cid = ty_object_class(t), site = ic_operand_host(c, arg);
  if (cid < 0 || cid >= c->nclasses) return 0;
  int mi = cplan_implied_target(c, site, arg, cid, "to_r", 0, NULL);
  if (mi >= 0) return c->scopes[mi].ret == TY_POLY;
  mi = cplan_implied_target(c, site, arg, cid, "to_int", 0, NULL);
  return mi >= 0 && (c->scopes[mi].ret == TY_POLY || c->scopes[mi].ret == TY_BIGINT);
}
/* Kernel#Complex and #Rational, typed (infer_call_inner's) */
static int infer_kernel_numeric(Compiler *c, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind *out) {
  /* Exception-suppressed String or nullable conversion can answer nil, so it
     cannot use the unboxed numeric value type (#3893). */
  if (recv < 0 && (sp_streq(name, "Complex") || sp_streq(name, "Rational")) &&
      argc == 2 && conv_arg_can_answer_nil(c, nt, name, argv) &&
      nt_type(nt, argv[1]) &&
      (nt_is_hash_kind(nt_kind(nt, argv[1])))) {
    int kn9 = 0; const int *els9 = nt_arr(nt, argv[1], "elements", &kn9);
    int only_exc9 = kn9 > 0;
    for (int e = 0; e < kn9 && only_exc9; e++) {
      int key9 = els9 ? nt_ref(nt, els9[e], "key") : -1;
      NodeKind kt9_k = nt_kind(nt, key9);
      const char *kn9s = (kt9_k == NK_SymbolNode) ? nt_str(nt, key9, "value") : NULL;
      if (!kn9s || !sp_streq(kn9s, "exception")) only_exc9 = 0;
    }
    if (only_exc9) { *out = TY_POLY; return 1; }
  }
  if (recv < 0 && sp_streq(name, "Complex")) { *out = bop_kernel_fn_named(name)->result; return 1; }
  if (recv < 0 && sp_streq(name, "Rational") && bop_kernel_fn(name, argc, 0, -1)) {
    /* a bignum operand needs the big Rational, which is a boxed value */
    if (infer_type(c, argv[0]) == TY_BIGINT ||
        (argc == 2 && infer_type(c, argv[1]) == TY_BIGINT)) { *out = TY_POLY; return 1; }
    /* ...and so does a boxed operand, which may hold a Bignum or a big
       Rational (sp_poly_kernel_rational_v) */
    if (infer_type(c, argv[0]) == TY_POLY ||
        (argc == 2 && infer_type(c, argv[1]) == TY_POLY)) { *out = TY_POLY; return 1; }
    if (rat_obj_conv_wide(c, argv[0]) || (argc == 2 && rat_obj_conv_wide(c, argv[1]))) { *out = TY_POLY; return 1; }
    *out = bop_kernel_fn_named(name)->result;
    return 1;
  }
  return 0;
}

/* Kernel#__dir__, #caller and #caller_locations, typed (infer_call_inner's); ahead of the lookup of the
   program's methods, so each by name */
static int infer_kernel_stack(Compiler *c, int id, const char *name, int recv, int argc, TyKind *out) {
  /* __dir__ -> the source directory (a string) */
  if (recv < 0 && sp_streq(name, "__dir__") && bop_kernel_fn(name, argc, 0, -1)) { *out = bop_kernel_fn_named(name)->result; return 1; }

  /* Kernel#caller -> the call stack as strings (empty in release builds) */
  if (recv < 0 && sp_streq(name, "caller") && bop_kernel_fn(name, argc, 0, -1) &&
      !cplan_kernel_owned_in_tree(c, id)) { *out = bop_kernel_fn_named(name)->result; return 1; }
  /* caller_locations -> an array of Backtrace::Location objects. AOT builds keep
     no runtime frame stack (like `caller`, which is empty in release), so this is
     an empty array. Returning a poly array (not nil) keeps `&.first&.label`,
     `.each`, `.map`, and `.is_a?(Array)` well-typed and nil-safe. */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && sp_streq(name, "caller_locations") && bop_kernel_fn(name, argc, 0, -1)) { *out = bop_kernel_fn_named(name)->result; return 1; }
  return 0;
}

/* Kernel#p, #pp, #puts, #print, #warn, #printf and #putc as a value, typed (infer_call_inner's) */
/* (send: a send whose target is Kernel's function, cplan_send_kernel_fn, typed as the bare call: no method owns it) */
static int infer_kernel_output(Compiler *c, int id, const NodeTable *nt, const char *name, int recv, int send, int argc,
                               const int *argv, TyKind *out) {
  if (send) recv = -1;
  /* a bare call the plan gives a top-level def (`def printf(t, &b)`) is the def's, as its emission has it
     (emit_kernel_fn): infer_user_method_call types it */
  if (recv < 0 && !send) {
    CallPlan up = cplan_user_fresh(c, id);
    if (up.mi >= 0 && up.mi < c->nscopes && c->scopes[up.mi].class_id < 0 && !c->scopes[up.mi].is_cmethod) return 0;
  }
  if (recv < 0) {
    int pk[64], npk = ie_poly_classes_at(c, id, pk, 64);
    TyKind at;
    for (int i = 0; i < npk; i++)
      if (call_target(c, id, pk[i], name, 0, NULL) >= 0 || (argc == 0 && attr_reader_ty(c, pk[i], name, &at)))
        return 0;
  }
  /* Kernel#p returns its argument (one arg; several return the array), so it
     composes as an expression: x = p(y), f(p(y)). Statement-position p keeps
     its own emitter; this types the value form. */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && (is_inspect_print(name)) && an_output_block_ok(c, id) && argc >= 1) {
    /* a splat among them leaves their count to run time: nil, the one, or the array */
    if (nt_argv_has_splat(nt, argv, argc)) { *out = TY_POLY; return 1; }
    *out = argc >= 2 ? TY_POLY_ARRAY : infer_type(c, argv[0]);   /* p(a, b, ...) returns the array of its arguments */
    return 1;
  }
  /* Kernel#puts / #print return nil; typed so the value form composes. */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && (is_text_print(name)) && an_output_block_ok(c, id)) {
    *out = TY_NIL;
    if (send) return 1;
    const CallPlan p = cplan_user_fresh(c, id);
    if (p.mi >= 0) *out = an_user_call(c, id, p.mi, p.via, p.owner_ci);
    return 1;
  }
  /* a warn's messages rendered as one String, for $stderr's own write
     (desugar_std_stream_bare_warn) */
  if (recv < 0 && sp_streq(name, "warn") && nt_int(nt, id, "warn_text", 0)) { *out = TY_STRING; return 1; }
  /* Kernel#warn / #printf / p() (no args) return nil in value position. */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && (sp_streq(name, "warn") || is_printf_name(name) ||
                   ((is_inspect_print(name)) && argc == 0)) &&
      an_output_block_ok(c, id)) {
    *out = TY_NIL;
    return 1;
  }
  /* Kernel#putc returns its argument. */
  if (recv < 0 && !cplan_kernel_owned_in_tree(c, id) && sp_streq(name, "putc") && argc == 1 && an_output_block_ok(c, id)) {
    *out = infer_type(c, argv[0]);
    return 1;
  }
  return 0;
}

/* Kernel.sleep(seconds) / ::Kernel.sleep, typed (infer_call_inner's) */
static int infer_kernel_sleep(const NodeTable *nt, const char *name, int recv, int argc, TyKind *out) {
  /* Kernel.sleep(seconds) / ::Kernel.sleep -> Integer seconds slept */
  if (recv >= 0 && sp_streq(name, "sleep") && bop_kernel_fn(name, argc, 0, -1)) {
    NodeKind rk = nt_kind(nt, recv);
    if (nt_is_const_ref_kind(rk)) {
      const char *rname = nt_str(nt, recv, "name");
      if (rname && sp_streq(rname, "Kernel")) { *out = bop_kernel_fn_named(name)->result; return 1; }
    }
  }
  return 0;
}


/* A module's ffi_func of a name every module answers with a builtin method
   (`LibC.dup(fd)`): the function's declared return, ahead of the builtin's
   rules in infer_call_inner (emit_const_ffi_call). A module's
   `def self.dup` keeps its own return. */
static int infer_const_ffi_call(Compiler *c, int id, TyKind *out) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (an_builtin_only || recv < 0 || !nt_type(nt, recv) || !nt_is_const_ref_kind(nt_kind(nt, recv))) return 0;
  int fi = ffi_find_func_over_builtin(c, const_key_at(c, recv), nt_str(nt, id, "name"));
  if (fi < 0 || cplan_const_user(c, id, recv, 1).mi >= 0) return 0;
  *out = ffi_ret_to_ty(c->ffi_funcs[fi].ret);
  return 1;
}

/* Results that need an operand value or more than the ordinary
   receiver rules. Reusing the inferred operands avoids another walk
   down the receiver chain (#2707). TY_UNKNOWN falls through. */
static TyKind infer_binary_result(Compiler *c, int id, const char *name,
                                  int recv, TyKind rt, int arg, TyKind at) {
  const NodeTable *nt = c->nt;
  if (rt == TY_BIGINT && (is_pow_op(name) || is_pow_name(name))) {
    /* Both spellings take the same boxed path for reciprocal powers. */
    if (at == TY_INT) {
      long long e;
      if (an_pow_literal(nt, arg, &e) ? e < 0 : (g_promote_mode || comp_pow_signed(c, id)))
        return TY_POLY;
    }
    if (g_promote_mode && at == TY_POLY) return TY_POLY;
  }
  if (is_pow_op(name)) {
    if (rt == TY_INT && at == TY_INT) return infer_int_pow_type(c, id, recv, arg);
    if (rt == TY_INT && at == TY_COMPLEX) return TY_COMPLEX;
    /* The denominator and the base's sign decide Rational, Float or Complex. */
    if (rt == TY_INT && at == TY_RATIONAL) return TY_POLY;
  }
  if (rt == TY_INT && (at == TY_RATIONAL || at == TY_COMPLEX)) {
    if (is_fdiv_name(name)) return TY_FLOAT;
    if (is_div_name(name)) return at == TY_RATIONAL && g_promote_mode ? TY_POLY : TY_INT;
  }
  if (is_shovel_name(name)) {
    long long base, amount;
    if (infer_const_int_node(nt, recv, &base) && infer_const_int_node(nt, arg, &amount) &&
        infer_int_shl_overflows(base, amount))
      return TY_BIGINT;
  }
  /* A nested array read can recover the entry type of a boxed table. */
  if (is_aref_name(name)) {
    if (poly_double_index_int(c, id)) return TY_INT;
    if (poly_index_int_array(c, id) || const_poly_index_int_array(c, id)) return TY_INT_ARRAY;
  }
  return TY_UNKNOWN;
}

static TyKind infer_call_inner(Compiler *c, int id) {
  TyKind prelude = infer_call_prelude(c, id);
  if (prelude != TY_UNKNOWN) return prelude;
  /* a yielder push (`y << v` inside an Enumerator.new generator) lowers to a
     Fiber.yield, whose value is boxed -- never the array append it looks like */
  if (nt_int(c->nt, id, "yielder_push", 0)) return TY_POLY;
  /* the rewrite recorded that this call answers nil whatever it drives (#3589) */
  /* (and a lazy chain's each made eager, which still answers nil: unlike
     nil_result, the each it is may become the method it walks) */
  if (nt_int(c->nt, id, "nil_result", 0) || nt_int(c->nt, id, "lazy_nil_result", 0)) return TY_NIL;
  /* the redirect recorded that this call yields its original receiver (#2981) */
  {
    int sr = nt_int(c->nt, id, "enum_self_result", -1);
    if (sr >= 0) return !c->an.infer_ignore_brk && call_breaks(c, id) ? TY_POLY : infer_type(c, sr);
  }
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  /* Runtime edits on self. A dynamic send has its own result below. */
  switch (dedit_shape(c, id, name)) {
    case DEDIT_SDEF: return TY_SYMBOL;
    case DEDIT_UNDEF: case DEDIT_REMOVE: return TY_CLASS;
    case DEDIT_VIS: if (!is_send_family(name)) return TY_POLY; break;
  }
  /* An Enumerator reached through a marked to_a hop answers the
     generator's body value or the original collection. */
  if (name && is_each_or_index(name) && nt_ref(nt, id, "block") >= 0 &&
      recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "enum_each_wrap")) {
    int source = nt_ref(nt, recv, "receiver");
    if (source >= 0 && infer_type(c, source) == TY_ENUMERATOR) return TY_POLY;
  }
  { TyKind fr; if (infer_const_ffi_call(c, id, &fr)) return fr; }
  /* a dynamic send lowered to a name-dispatch (desugar_dynamic_send) yields one
     of several boxed method results -> poly. */
  { int dn = 0; nt_arr(nt, id, "dyn_send_arms", &dn); if (dn > 0) return TY_POLY; }
  /* and a runtime-name respond_to? (desugar_dynamic_respond_to): true or false */
  { int dn = 0; nt_arr(nt, id, "dyn_rto_arms", &dn); if (dn > 0) return TY_BOOL; }
  /* likewise a runtime-name const_get (desugar_dynamic_const_get): a class
     or a value, whichever arm the name selects */
  { int dn = 0; nt_arr(nt, id, "dyn_cget_arms", &dn); if (dn > 0) return TY_POLY; }
  /* (one only a builtin's own constants can answer: desugar_dynamic_const_get_arms) */
  if (nt_int(nt, id, "dyn_cbt", 0) > 0) return name && sp_streq(name, "const_get") ? TY_POLY : TY_BOOL;
  if (!name) return TY_UNKNOWN;
  int bonly = 0;
  int args = nt_ref(nt, id, "arguments");
  int argc;
  const int *argv = nt_call_args(nt, id, &argc);
  /* a boxed value's enum_for no generator serves (desugar_to_enum) */
  if (sp_streq(name, "__poly_enum_for")) return TY_ENUMERATOR;
  /* a Range of Times answers from its rows, ahead of the Range rules below */
  if (recv >= 0 && (infer_type(c, recv) == TY_TIME_RANGE || infer_type(c, recv) == TY_OBJ_RANGE)) {
    const BuiltinOp *op = an_bop_find_arg(c, id, infer_type(c, recv), name, argc, argv, nt_ref(nt, id, "block") >= 0);
    if (op && op->result != TY_UNKNOWN)
      return !c->an.infer_ignore_brk && call_breaks(c, id) ? an_planned_call_ret(c, id, TY_POLY) : bop_result(op, op->recv);
  }
  /* a receiverless respond_to? in a class method, beside a respond_to? the program gives Object (or Kernel, or a
     module they include): a class is an Object, so the call is that method's, typed by what it returns (not the
     Boolean of the builtin's row), unless a class side of the chain answers first */
  if ((recv < 0 || (nt_kind(nt, recv) == NK_SelfNode && !nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE))) &&
      sp_streq(name, "respond_to?") && !cplan_builtin_call(c, id)) {
    Scope *rs = comp_scope_of(c, id);
    static const int roots[] = { CORE_OBJECT, CORE_KERNEL, -1 };
    /* (not where self is rebound, an instance_eval's receiver, nor where Class's or Module's own respond_to? answers a
       class ahead of Object's) */
    if (ie_class_of(c, id) != -1 || nt_int(nt, id, "ie_rself", 0)) rs = NULL;
    for (int u = 0; rs && u < 2; u++) {
      int cm = comp_core_class(c, u ? CORE_MODULE : CORE_CLASS);
      if (cm >= 0 && call_target(c, id, cm, name, CT_METHODS, NULL) >= 0) rs = NULL;
    }
    for (int u = 0; rs && rs->is_cmethod && rs->class_id >= 0 && roots[u] >= 0; u++) {
      int r = comp_core_class(c, roots[u]), cside = 0;
      for (int k = 0; k < c->nclasses && !cside; k++)
        cside = (k == rs->class_id || is_descendant(c, k, rs->class_id) || is_descendant(c, rs->class_id, k)) &&
                call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0;
      int mi = r >= 0 && !cside ? call_target(c, id, r, name, CT_METHODS, NULL) : -1;
      if (mi >= 0 && mi < c->nscopes && !c->scopes[mi].yields) return an_user_call(c, id, mi, UC_INST, r);
    }
  }
  { TyKind kr; if (infer_kernel_row(c, id, name, argc, argv, &kr)) return kr; }
  { TyKind ar; if (infer_arysub_call(c, id, &ar)) return ar; }   /* Array's, on an Array subclass (#7449) */

  /* Array#to_a and #to_ary answer the receiver itself, and a boxed typed
     array can only hand out a converted copy as an sp_PolyArray. Where that
     answer is mutated in place, keep it boxed, so the mutation reaches the
     array the receiver holds; and where its method returns it, so the
     caller gets that array, not a copy. */
  if (recv >= 0 && argc == 0 && (sp_streq(name, "to_a") || sp_streq(name, "to_ary") || sp_streq(name, "deconstruct")) &&
      nt_ref(nt, id, "block") < 0 && infer_type(c, recv) == TY_POLY &&
      (an_to_a_result_mutated(c, id) || an_to_a_result_returned(c, id))) {
    if (!cplan_boxed_own_arm(c, name, argc)) return TY_POLY;
  }

  /* `alias new old` / `alias_method :new, :old` in a reopened primitive
     (`class String; alias starts_with? start_with?`). The reopen's ClassInfo
     carries the alias, but a call on a String-typed receiver is resolved by
     NAME against the builtin surface, which has never heard of `new`: the
     emitter raised NoMethodError for a builtin target, and named a C
     function that does not exist (sp_String_yell) for a target the reopen
     itself defined. Resolve through the alias table once, on the node, so
     every later pass and the emitter see the target name -- a builtin
     method dispatches as the builtin, a reopen's own def as that def.
     Receiverless inside the reopen (`def shout = up + "!"`) the class is the
     scope's own. Only the primitives the reopen dispatch covers can reach
     here: builtin_class_of_type names no other. */
  {
    int aci = -1;
    if (recv >= 0) {
      const char *bcn = builtin_class_of_type(infer_type(c, recv));
      if (bcn) aci = comp_builtin_class_named(c, bcn);
    }
    else {
      int si = id < c->nt->count ? c->nscope[id] : -1;
      int k = si >= 0 ? c->scopes[si].class_id : -1;
      if (k >= 0 && k < c->nclasses && c->classes[k].name &&
          (sp_streq(c->classes[k].name, "String") || sp_streq(c->classes[k].name, "Integer") ||
           sp_streq(c->classes[k].name, "Float") || sp_streq(c->classes[k].name, "Symbol") ||
           sp_streq(c->classes[k].name, "Time")))
        aci = k;
    }
    /* a program object's alias of an attr_reader is that reader: rename
       the call to it, so the name every object answers (`alias to_s
       wrapped_string`) reads the ivar rather than Object's own method */
    if (aci < 0) {
      int oci = -1;
      if (recv >= 0) { TyKind ort = infer_type(c, recv); if (ty_is_object(ort)) oci = ty_object_class(ort); }
      else { int si = id < c->nt->count ? c->nscope[id] : -1; oci = si >= 0 ? c->scopes[si].class_id : -1; }
      if (chain_has_aliases(c, oci) && !is_builtin_reopen(c->classes[oci].name) &&
          call_target(c, id, oci, name, 0, NULL) < 0) {
        const char *rn = comp_resolve_alias(c, oci, name);
        /* not where a subclass defines either name: over the alias, or
           over the reader the alias captured, which the renamed call would
           reach instead; nor for an alias whose visibility is its own */
        int over = 0, nd = 0;
        const int *ds = comp_descendants(c, oci, &nd);   /* (as is_descendant: less the unreferenced, #10546) */
        for (int di = 0; di < nd && !over; di++) {
          int k = ds[di];
          if (!c->classes[k].unreferenced &&
              (call_target(c, id, k, name, CT_OWN, NULL) >= 0 || (rn && call_target(c, id, k, rn, CT_OWN, NULL) >= 0))) over = 1;
        }
        if (!over && c->classes[oci].naliases > 0 && rn && !sp_streq(rn, name) && call_attr_target(c, -1, oci, rn, CT_ATTR, NULL) &&
            cplan_method_vis(c, id, oci, name, 0, NULL) == SP_VIS_PUBLIC) {
          if (!an_pure_reads) {
            /* the name it was written as stays: nil answers that one
               (cplan_nil), as `nil.to_a` does under `alias to_a children` */
            if (!nt_str(nt, id, "written_name")) {
              char *wn = strdup(name);
              if (!wn) { fprintf(stderr, "out of memory\n"); exit(1); }
              nt_node_set_str((NodeTable *)nt, id, "written_name", wn);
              free(wn);
            }
            nt_node_set_str((NodeTable *)nt, id, "name", rn);
          }
          name = an_pure_reads ? rn : nt_str(nt, id, "name");
        }
        /* an alias that captured an Object / Kernel method
           (`alias original_dup dup`): the builtin's call, past the class's
           own method of the name */
        else if (!over && !cplan_builtin_call(c, id)) {
          int bi = 0;
          const char *brn = comp_resolve_alias_ex(c, oci, name, NULL, &bi);
          if (bi && brn && !sp_streq(brn, name)) {
            char *bn = strdup(brn);
            if (!bn) { fprintf(stderr, "out of memory\n"); exit(1); }
            if (!an_pure_reads) {
              nt_node_set_str((NodeTable *)nt, id, "name", bn);
              nt_mark_builtin_call((NodeTable *)nt, id);
            }
            bonly = 1;
            name = an_pure_reads ? brn : nt_str(nt, id, "name");
            free(bn);
          }
        }
      }
    }
    /* a call already resolved to a captured builtin keeps it: its name is
       the builtin's now, which the class may alias to its own method */
    if (aci >= 0 && c->classes[aci].naliases > 0 && !cplan_builtin_call(c, id)) {
      int bi = 0;
      const char *rn = comp_resolve_alias_ex(c, aci, name, NULL, &bi);
      /* (an alias of the program's own defs made more than once, one of
         them maybe under a condition: which target it names is the
         record's to say where the call runs, so the call keeps its name
         and asks the alias's versions, call_target's entry) */
      ElabVersion avs[2];
      if (rn && !bi && !sp_streq(rn, name) && elab_chain_versions(c, aci, 0, name, avs, 2) >= 2) rn = NULL;
      if (rn && !sp_streq(rn, name)) {
        if (!an_pure_reads) nt_node_set_str((NodeTable *)nt, id, "name", rn);
        name = an_pure_reads ? rn : nt_str(nt, id, "name");
        /* the alias captured the builtin: the class's own method of that
           name, defined or aliased after it, is not this call's */
        if (bi) { bonly = 1; if (!an_pure_reads) nt_mark_builtin_call((NodeTable *)nt, id); }
      }
    }
  }

  /* Kernel#dup / #clone an alias captured on a program object
     (builtin_only), or Kernel#freeze a super is: a copy of the receiver, or
     the receiver, whatever the class's own method of the name answers */
  if ((bonly || cplan_builtin_call(c, id)) && recv >= 0 && (is_object_copy(name) || is_freeze_name(name))) {
    TyKind crt = infer_type(c, recv);
    if (ty_is_object(crt)) return crt;
  }
  /* A compiler-synthesized identity wrapper (`nt_set_itself_call`) or alias
     capturing `Object#itself` is always the receiver itself, regardless of
     any user-defined `itself` method or accessor. */
  if ((bonly || cplan_builtin_call(c, id)) && recv >= 0 && argc == 0 &&
      is_itself_name(name) && nt_ref(nt, id, "block") < 0)
    return infer_type(c, recv);

  /* a method the program defines on Enumerator, or on a class every receiver of
     the type reaches (Object, and Numeric or NilClass ahead of it), answers
     the call (by the name an alias resolved to above) ahead of the builtin
     arms below, as the emitter calls it */
  { TyKind rty; if (recv >= 0 && !bonly && an_reopen_head_call(c, id, recv, &rty)) return rty; }

  TyKind accessor_ret;
  if (infer_accessor_call(c, id, &accessor_ret)) return accessor_ret;

  /* A retargeted `x.send(:m)` that reaches a top-level def is answered here,
     ahead of the boxed-receiver rows below: they type a builtin's answer
     (`hash` as an Integer), which the top-level def need not give. */
  TyKind send_ret;
  if (infer_send_blind(c, id, recv, name, &send_ret)) return send_ret;

  /* A bare reader an OpenStruct can answer with its member
     (ostruct_member_read): the member, which can be any value, joins what
     the receiver's other values answer, and the poly dispatch reads it ahead
     of their arms (#3197). Asked ahead of the rules below, which type the
     name as a builtin or a class answers it. Not in the builtin answer alone
     (an_builtin_answer), which those rules give: it shapes the dispatch's
     builtin arms, whose value is boxed into the call's slot. */
  if (!bonly && !an_builtin_only && recv >= 0 && ostruct_member_read(c, id, infer_type(c, recv))) {
    an_record_poly_builtin(c, id, name);
    return TY_POLY;
  }
  /* delete_field on such a value: the member's value, which can be any
     (ostruct_boxed_delete_call) */
  if (!bonly && !an_builtin_only && recv >= 0) {
    int odk = ostruct_boxed_delete_call(c, id);
    if (odk) return odk == 1 ? TY_POLY : TY_BOOL;
  }
  /* a member writer on it: the value written, boxed */
  if (!bonly && !an_builtin_only && recv >= 0 && ostruct_boxed_member_write(c, id)) return TY_POLY;

  /* The universal predicates and conversions the poly runtime answers as a RAW
     C scalar. The emitters have always known this; the TYPE did not say it, so
     `x&.frozen?` was inferred poly while its value arm rendered an sp_bool, and
     the safe-navigation emitter carried a hand-kept table of these names to
     put the two back together. A table of what a call ANSWERS belongs in the
     inference, where every consumer reads it -- and it went stale as tables do
     (#4070 follow-up: `begin`, `end`, `count` and `bytes` were missing and
     `infinite?` was listed with the wrong type). Guarded the way the emitter
     guarded its table: a user class owning the name answers for itself. */
  if (recv >= 0 && nt_ref(nt, id, "block") < 0 && !an_user_defines_or_reads(c, name) &&
      infer_type(c, recv) == TY_POLY) {
    /* to_i widens in promote only. #4665 answers the boxed Integer surface
       ungated (pred, pow, gcd, lcm, ceildiv), but deliberately left to_i
       raising -- test/poly_bignum_integer_surface.rb pins
       `poly(2**64-1).to_i` to RangeError and the commit calls promoting that
       slot "the wider question of #2024". promote mode is where the answer
       is already promised, so it widens there and nowhere else (#4688). */
    if (g_promote_mode && argc == 0 && sp_streq(name, "to_i")) return TY_POLY;
    /* (a class method of the name on a Class value the box holds is the
       dispatch's to answer beside the String's: an Array answer meets it in
       the boxed Array, as on infer_poly_call's path) */
    /* (a Range's count may be Infinity: see the poly count rule) */
    if (argc == 0 && sp_streq(name, "count") && cls_fact_may_hold_builtin(c, recv, CORE_RANGE) &&
        an_program_makes_open_range(c)) return TY_POLY;
    for (int q = 0; AN_POLY_RAW[q].n; q++)
      if (AN_POLY_RAW[q].ac == argc && sp_streq(name, AN_POLY_RAW[q].n)) {
        TyKind t = AN_POLY_RAW[q].t;
        if (ty_is_array(t) && poly_recv_cls_method_owns(c, id, name)) {
          TyKind w = an_class_concrete(c, id, name, t);
          if (w == TY_POLY_ARRAY) return w;
        }
        return t;
      }
    /* the exception accessors the emitter answers on a poly receiver
       through sp_poly_exc_acc (a rescued exception in a union-typed local, a
       `case msg when ::Exception` subject): a boxed value each, nil when
       the exception has none -- `if msg.backtrace` in the logger gem's
       Formatter was refused as a non-bool condition because the call had
       no type at all */
    if (is_poly_exc_boxed_call(c, id, name, argc)) return an_planned_call_ret(c, id, TY_POLY);
  }

  /* (a receiverless call self's chain or Object answers: an_bare_type) */
  {
    TyKind bt;
    if (an_bare_type(c, id, name, &bt)) return bt;
  }

  /* the accessors every exception carries, on an instance of a user subclass
     (#3732): #exception is self, #cause another exception, #backtrace the
     frames, and the two message renderings strings */
  if (recv >= 0 && argc == 0 && ty_is_object(infer_type(c, recv)) &&
      class_is_exc_subclass(c, ty_object_class(infer_type(c, recv))) &&
      call_target(c, id, ty_object_class(infer_type(c, recv)), name, 0, NULL) < 0) {
    if (sp_streq(name, "exception")) return infer_type(c, recv);
    if (sp_streq(name, "cause")) return TY_EXCEPTION;
    if (sp_streq(name, "backtrace")) return TY_STR_ARRAY;
    if (is_exception_full_message(name)) return TY_STRING;
  }

  /* A copy of a value whose type is only known at run time is itself only known
     at run time: answering UNKNOWN left the slot open to the usage rules, and an
     int-keyed `copy[i] = v` then typed the copy of an Array as a HASH -- the
     method answered `{}` where CRuby answered an Array (#3952). */
  if (recv >= 0 && argc == 0 && is_object_copy(name) &&
      infer_type(c, recv) == TY_POLY) {
    if (c->poly_builtin_ty && !an_pure_reads && id < c->node_cap) comp_set_poly_builtin_ty(c, id, TY_POLY);
    return an_planned_call_ret(c, id, TY_POLY);
  }

  /* `!`, `!=` and `==` are ordinary methods a class may override, so the
     result is whatever its definition answers, not a bool (#3740). `==` joins
     them: a class whose `==` answers something else had every call site typed
     bool, and the value was rendered as true/false. A user `!` or `!=` takes the
     arguments written (`w.!=(1, 2)`), as emit_call_object_override_arms calls it. */
  if (recv >= 0 && (sp_streq(name, "!") || sp_streq(name, "!=") || (sp_streq(name, "==") && argc == 1))) {
    TyKind nrt = infer_type(c, recv);
    if (ty_is_object(nrt)) {
      int nmi = call_target(c, id, ty_object_class(nrt), name, 0, NULL);
      if (nmi >= 0) return an_user_operator_ret(c, id, nmi, ty_object_class(nrt));
    }
  }

  /* $~'s MatchData face over the match registers (codegen reads the same
     backing the back-references use): nullable strings, unless MatchData
     reopens the method (or safe navigation checks nil first). */
  if (recv >= 0 && !nt_safe_nav(nt, id) && nt_type(nt, recv) &&
      (nt_kind(nt, recv) == NK_GlobalVariableReadNode ||
       nt_kind(nt, recv) == NK_BackReferenceReadNode) &&
      nt_name_is(nt, recv, SYM_GVAR_TILDE) &&
      (sp_streq(name, "pre_match") || sp_streq(name, "post_match") || sp_streq(name, "to_s")) &&
      (bonly || cplan_builtin_call(c, id) ||
       comp_core_class(c, CORE_MATCHDATA) < 0 ||
       call_target(c, id, comp_core_class(c, CORE_MATCHDATA), name, 0, NULL) < 0))
    return TY_STRING;

  /* A block with a top-level `break <v>` makes this call return <v>, so its
     result is the union of the normal result and the break value -- poly. The
     break wrapper suppresses this (c->an.infer_ignore_brk) to recover the normal
     result type for the inner emission. */
  if (!c->an.infer_ignore_brk && call_breaks(c, id)) return an_planned_call_ret(c, id, TY_POLY);

  TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  if (g_plan_check) an_user_union_record(c, id, recv, rt);
  /* `r&.m` on a receiver that only ever holds nil answers nil, whatever m
     answers on another value: a nil local is boxed after the fixpoint
     (nil_only), and typed by m's builtin arm the call then answered an
     Integer, which an argument converted as one for a parameter the
     fixpoint had settled on nil */
  if (recv >= 0 && nt_safe_nav(nt, id) && nt_ref(nt, id, "block") < 0 &&
      (rt == TY_NIL || (rt == TY_POLY && nt_kind(nt, recv) == NK_LocalVariableReadNode))) {
    if (rt == TY_NIL) return TY_NIL;
    const char *rn = nt_str(nt, recv, "name");
    Scope *rs = rn ? comp_scope_of(c, recv) : NULL;
    LocalVar *rv = rs ? scope_local(rs, rn) : NULL;
    if (rv && rv->nil_only) return TY_NIL;
  }
  /* respond_to? on a boxed receiver is the compile-time fold
     (emit_call_body) unless a class that can be the value overrides it
     (cplan_respond_to_user_defined: an instantiated class with respond_to? in its
     chain), when the dispatch has that override's arm and its answer is the
     call's. Without such a class the fold answers, a Boolean; typed by the
     union with a class's override that is never made, the call read the
     fold's Boolean as a boxed value. */
  if (recv >= 0 && rt == TY_POLY && argc >= 1 && name && sp_streq(name, "respond_to?")) {
    int own = 0;
    for (int k = 0; k < c->nclasses && !own; k++)
      if ((c->classes[k].instantiated && call_target(c, id, k, name, 0, NULL) >= 0) ||
          call_target(c, id, k, name, CT_CMETHOD, NULL) >= 0)
        own = 1;
    if (!own) return TY_BOOL;
  }
  /* The call on that widened yield is a boxed carrier too, whatever the
     builtin answers on a poly receiver: each site emits its own kind's
     result (an sp_IntArray from one site's sort, an sp_StrArray from the
     other's) and boxes it. Left to the poly-receiver rows, `yield.sort` typed
     an sp_PolyArray slot, which neither site's array fits, and the tail was
     dropped for the slot's nil. */
  if (rt == TY_POLY && yield_recv_builtin_every_site(c, id)) return TY_POLY;
  /* A program's own method on Range / Time / File / Class, ahead of the
     builtin rules for those receivers: the Time block below answers Integer
     for a name it does not know, which typed `t.stamp` as an int slot around
     a String-returning reopen. The scalar reopens (String, Integer, ...) keep
     their place further down, where their rules have long been ordered. */
  int rkind = rt != TY_RANGE && ty_range_reopened(rt);
  if (recv >= 0 && (rt == TY_RANGE || rkind || rt == TY_TIME || rt == TY_IO || rt == TY_CLASS) && !bonly) {
    int eci = rt == TY_IO ? io_reopen_class(c, id, name)
            : comp_core_class(c, rt == TY_RANGE || rkind ? CORE_RANGE : rt == TY_TIME ? CORE_TIME : CORE_CLASS);
    int emi = eci >= 0 ? call_target(c, id, eci, name, 0, NULL) : -1;
    if (emi >= 0 && rt == TY_IO) {
      CplanIOResult io = cplan_io_result(c, id, name);
      if (io.mixed) return an_planned_call_ret(c, id, TY_POLY);
      if (io.leaves_builtin) {
        TyKind ur = an_user_call(c, id, emi, UC_REOPEN, eci);
        TyKind bt = io_builtin_answer(c, id);
        if (bt != TY_UNKNOWN && ur != TY_UNKNOWN && bt != ur) return TY_POLY;
        return ur;
      }
    }
    if (emi >= 0) return an_user_call(c, id, emi, UC_REOPEN, eci);
  }
  if (recv >= 0 && name && ty_array_or_hash(rt) && !bonly && !cplan_builtin_call(c, id)) {
    int ami = array_hash_reopen_owner(c, id, rt, name);
    if (ami >= 0) return an_user_call(c, id, ami, UC_REOPEN, c->scopes[ami].class_id);
  }
  /* A boxed-value hash whose values are all one class: its value reads are
     that class (nil included, as a NULL pointer), and `values` an array of it
     (#4846). */
  if (recv >= 0 && (rt == TY_STR_POLY_HASH || rt == TY_SYM_POLY_HASH || rt == TY_POLY_POLY_HASH)) {
    const char *hn = name;
    int hargs = nt_ref(nt, id, "arguments");
    int hac = 0; if (hargs >= 0) nt_arr(nt, hargs, "arguments", &hac);
    if (hn && nt_ref(nt, id, "block") < 0 &&
        (((sp_streq(hn, "[]") || sp_streq(hn, "fetch") || sp_streq(hn, "delete")) && hac == 1) ||
         (sp_streq(hn, "values") && hac == 0))) {
      int hcls = hv_value_class(c, recv);
      if (hcls >= 0) return !sp_streq(hn, "values") ? ty_object(hcls) : comp_ary_root(c, hcls) >= 0 ? TY_POLY_ARRAY : ty_obj_array(hcls);   /* an Array subclass boxes as its Array (#7449) */
    }
  }
  /* A block call on a poly receiver whose candidates include a YIELDING method
     is served by that method's proc-form clone, which answers poly uniformly
     (its yield is a call on a real proc). This has to precede every
     `poly.<builtin name> { }` rule below: those type the call from the builtin
     alone, so a candidate answering an Integer array landed in a generic-array
     slot with no conversion and the value was read as the wrong container
     (#3399, #3409). */
  /* (the builtin answer alone, an_builtin_answer, asks no candidate) */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") >= 0 && !an_builtin_only &&
      poly_enum_op_for(name)) {
    for (int k = 0; k < c->nclasses; k++) {
      if (!c->classes[k].ctor_reachable) continue;
      if (call_target(c, id, k, name, 0, NULL) >= 0) return TY_POLY;
    }
    /* (an Array or a Hash the program reopens, or prepends a module to, with a method of the name: its
       instances have no `new` of the program's) */
    if (an_poly_builtin_owner(c, id, name) >= 0) return TY_POLY;
  }
  /* Same, for a name outside that surface: only a yielding candidate makes
     the call a dispatch there, since a non-yielding one leaves a
     block-carrying call on the builtin path entirely. */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") >= 0 && !an_builtin_only) {
    for (int k = 0; k < c->nclasses; k++) {
      if (!c->classes[k].ctor_reachable) continue;
      int ymi = call_target(c, id, k, name, 0, NULL);
      if (ymi >= 0 && c->scopes[ymi].yields) return TY_POLY;
    }
  }
  /* ...and for the Array block methods the dispatch's default arm serves
     (poly_ary_blk_default_name), any candidate makes the call a dispatch:
     typed from the builtin alone (an Array), the slot took a class's
     answer of another type (a Symbol into an Array pointer) */
  if (recv >= 0 && rt == TY_POLY && nt_ref(nt, id, "block") >= 0 && !an_builtin_only &&
      poly_ary_blk_default_name(name, argc)) {
    for (int k = 0; k < c->nclasses; k++) {
      if (!c->classes[k].ctor_reachable) continue;
      if (call_target(c, id, k, name, 0, NULL) >= 0) return TY_POLY;
    }
    /* (a Hash or a Range the program reopens with the method has
       instances with no `new` of the program's: a Hash literal beside
       the Array) */
    if (reopen_owner_of(c, id, CORE_HASH, name) >= 0 || reopen_owner_of(c, id, CORE_RANGE, name) >= 0) return TY_POLY;
  }
  /* promote: a reducer whose total can leave the word (above) */
  { TyKind pr; if (infer_promote_reducer(c, id, rt, &pr)) return pr; }
  /* Range receivers (analyze_infer_recv.c). */
  { TyKind rr; if (infer_range_call(c, id, rt, &rr)) return rr; }
  /* A Range Enumerable method spinel serves by materializing to an int array:
     infer it as the array version (the array arms below key on `rt`). */
  if (rt == TY_RANGE && range_enum_redispatch(c, id)) rt = TY_INT_ARRAY;
  /* the block form of each_with_index returns the receiver hash (#2417) */
  if (ty_is_hash(rt) && sp_streq(name, "each_with_index") &&
      nt_ref(nt, id, "block") >= 0) return rt;
  if (ty_is_hash(rt) && hash_enum_redispatch(c, id)) rt = TY_POLY_ARRAY;
  { TyKind r; if (infer_block_iter_call(c, id, nt, name, recv, argc, rt, &r)) return r; }
  TyKind a0 = argc >= 1 ? infer_type(c, argv[0]) : TY_UNKNOWN;
  /* Object#itself is the receiver, whatever its type -- the scattered per-type
     arms below predate this and remain harmless. */
  if (recv >= 0 && argc == 0 && is_itself_name(name) &&
      nt_ref(nt, id, "block") < 0 && !an_user_defines_or_reads(c, "itself") &&
      !(!cplan_builtin_call(c, id) && nt_is_const_ref_kind(nt_kind(nt, recv)) &&
        const_node_class_index(c, recv) >= 0 &&
        call_target(c, id, const_node_class_index(c, recv), name, CT_CMETHOD, NULL) >= 0))
    return infer_type(c, recv);
  /* Object#initialize_copy and its kin on a boxed receiver no class of the program answers for: the receiver
     (an object of the program's), or the miss (emit_unresolved_call) */
  if (recv >= 0 && argc == 1 && rt == TY_POLY && nt_ref(nt, id, "block") < 0 &&
      (sp_streq(name, "initialize_copy") || sp_streq(name, "initialize_dup") || sp_streq(name, "initialize_clone")) &&
      !an_user_defines_or_reads(c, "initialize_copy") && !an_user_defines_or_reads(c, name))
    return TY_POLY;
  /* (...and on true or false, an Integer, a Float or a Symbol: the receiver given itself, else the FrozenError
     (emit_immediate_init_copy)) */
  if (recv >= 0 && argc == 1 && (rt == TY_BOOL || rt == TY_INT || rt == TY_FLOAT || rt == TY_SYMBOL) &&
      nt_ref(nt, id, "block") < 0 && nt_kind(nt, argv[0]) != NK_SplatNode &&
      (nt_ignore_visibility(nt, id) || nt_str(nt, id, "send_blind")) &&
      (sp_streq(name, "initialize_copy") || sp_streq(name, "initialize_dup") || sp_streq(name, "initialize_clone")) &&
      !an_user_defines_or_reads(c, "initialize_copy") && !an_user_defines_or_reads(c, name))
    return rt;

  if (recv >= 0 && argc == 1) {
    TyKind special = infer_binary_result(c, id, name, recv, rt, argv[0], a0);
    if (special != TY_UNKNOWN) return special;
  }

  /* Boxed (poly) receivers: the run of poly-face arms of infer_call (analyze_infer_recv.c). */
  /* A boxed receiver ordered against a class: Module#< and friends answer
     nil for unrelated classes, so the result stays boxed as it does for a
     class-typed receiver. */
  if (recv >= 0 && argc == 1 && rt == TY_POLY && a0 == TY_CLASS &&
      (is_cmp_op(name) || sp_streq(name, "<=>"))) return TY_POLY;
  /* A class method of the name reachable through a Class value the box
     holds meets the builtin's Array answer in the boxed Array, which the
     dispatch's builtin arm fills (#9192). Any other disagreement leaves the
     answer as it is: the String shortcuts a boxed receiver takes
     (`sp_str_sub(sp_poly_recv_s(...))`) build no class arm, and a call they
     answered as a String was widened to a box they did not fill
     (campfire's `options.fetch(:protocol, "http").sub("://", "")` beside a
     seeded `Params.sub`). */
  { TyKind rr;
    if (infer_poly_call(c, id, rt, &rr)) {
      TyKind w = an_class_concrete(c, id, name, rr);
      return w == TY_POLY_ARRAY && ty_is_array(rr) ? w : rr;
    } }
  /* bool/nil <=> : 0 for an equal immediate pair, nil otherwise (#2733) */
  if (recv >= 0 && argc == 1 && sp_streq(name, "<=>") &&
      (rt == TY_BOOL || rt == TY_NIL)) return an_planned_call_ret(c, id, TY_POLY);
  /* __enum_chain(arr): the desugared Enumerable#chain / Enumerator#+ (#2545) */
  if (recv < 0 && sp_streq(name, "__enum_chain") && argc == 1) return TY_ENUMERATOR;
  if (recv < 0 && argc == 1 && sp_streq(name, "__rtm_method_name") && cplan_builtin_call(c, id)) return TY_SYMBOL;
  { TyKind ed; if (recv < 0 && infer_enum_desugar_call(nt, id, name, argc, &ed)) return ed; }
  /* __enum_named(each): its each's value, labeled when it is an
     Enumerator (codegen_call.c) */
  if (recv < 0 && argc == 1 && (sp_streq(name, "__enum_named") || sp_streq(name, "__enum_sizeless"))) return infer_type(c, argv[0]);
  /* __enum_each_answer: what the copy's receiver's each with a block answered, the receiver (__self), or a boxed
     Enumerator's walk's result, boxed as the receiver is */
  if (recv < 0 && argc == 0 && sp_streq(name, "__enum_each_answer")) {
    LocalVar *sv = scope_local(comp_scope_of(c, id), "__self");
    return sv ? sv->type : TY_UNKNOWN;
  }
  /* Dir surface (#2823, #2828, #2830) */
  if (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode &&
      key_name(c, recv) && sp_streq(key_name(c, recv), "Dir") && (an_builtin_only || cplan_const_user(c, id, recv, 1).mi < 0)) {
    if (sp_streq(name, "empty?") && argc == 1) return TY_BOOL;
    if (sp_streq(name, "home") && argc == 1) return TY_STRING;
    if (sp_streq(name, "glob") && (argc == 1 || argc == 2)) return TY_STR_ARRAY;
    if (sp_streq(name, "for_fd") && argc == 1) return TY_DIR;
    if (sp_streq(name, "fchdir") && argc == 1) return TY_INT;
  }
  /* the class value a desugared `exception` is sent to */
  if (recv < 0 && sp_streq(name, "__exc_class") && argc == 1) return TY_CLASS;
  /* whether an instance_eval bound the runtime self of the proc it is in (ie_rself_give_self) */
  if (recv < 0 && sp_streq(name, "__rself_bound") && argc == 0) return TY_BOOL;
  /* a Proc with the self its body reads at run time bound (dmp_runtime_proc) */
  if (recv < 0 && sp_streq(name, "__ie_bind") && argc == 2) return TY_PROC;
  { TyKind r; if (infer_kernel_numeric(c, nt, name, recv, argc, argv, &r)) return r; }
  if (recv >= 0) {
    NodeKind rrk = nt_kind(nt, recv);
    if (rrk == NK_ConstantReadNode && key_name(c, recv) &&
        sp_streq(key_name(c, recv), "Complex") &&
        (sp_streq(name, "polar") || sp_streq(name, "rect") || sp_streq(name, "rectangular")))
      return TY_COMPLEX;
  }
  /* Numeric receivers: the Complex and Rational faces, the mixed Integer/Float x Complex operators, and the curried-Proc accumulator (analyze_infer_recv.c).
     Not for a call an Integer or Float reopening's method answers, which
     infer_user_method_call types below and the emitter calls
     (`class Float; def clamp(a, b) = :c` is no boxed bound) */
  if (!an_builtin_reopen_answers(c, id, name, recv, rt, bonly))
  { TyKind rr; if (infer_numeric_call(c, id, rt, &rr)) return rr; }
  /* nil's to_a, to_h, =~ and !~ (and a Float's &, | and ^), which the
     receiver's class lacks: typed as nil's answer, boxed, whether or not the
     slot turns out able to hold nil. Typed only once the marking had settled
     (after the fixpoint), the call was still unknown to every expression
     around it, and `b.to_a.inspect` raised NoMethodError for the nil. */
  if (scalar_nil_only_call(c, id, rt)) return sp_streq(name, "!~") ? TY_BOOL : TY_POLY;

  /* Safe navigation &. : nil receiver always short-circuits to nil */
  {
    if (recv >= 0 && nt_safe_nav(nt, id) && rt == TY_NIL) return TY_NIL;
  }

  /* nil receiver: type inference for NilClass methods */
  if (recv >= 0 && sp_streq(name, "display") && argc == 0 &&
      !(ty_is_object(rt) &&
        (call_answers(c, -1, ty_object_class(rt), name, 0, NULL))) &&
      !(rt == TY_CLASS && class_recv_user_cmethod(c, id, recv, name) >= 0) &&
      !(rt == TY_POLY && an_user_defines_method(c, name)))
    return TY_NIL;
  if (recv >= 0 && sp_streq(name, "instance_variable_defined?") && argc == 1 &&
      ty_is_object(rt) && !comp_call_reaches_own(c, id, ty_object_class(rt), name)) return TY_BOOL;
  if (recv >= 0 && rt == TY_SYMBOL && argc == 0 && sp_streq(name, "encoding"))
    return TY_POLY;  /* a boxed Encoding value */
  if (recv >= 0 && (rt == TY_BOOL || rt == TY_SYMBOL || rt == TY_FLOAT) && argc == 1 &&
      (is_eql_or_equal(name))) return rt == TY_SYMBOL ? infer_symbol_identity(c, id, nt, name, argv) : TY_BOOL;
  if (recv >= 0 && rt == TY_FLOAT && argc == 1 && sp_streq(name, "===")) return TY_BOOL;  /* (#2400) */
  /* chunk_while and slice_when with no block raise ArgumentError on a
     builtin collection (codegen's emit_blockless_enumerator), and the call
     is typed as the Enumerator its block form answers */
  if (an_blockless_chunk_raises(c, id)) return TY_ENUMERATOR;
  { TyKind r; if (infer_nil_chain_call(c, id, nt, name, recv, rt, &r)) return r; }

  /* an empty array literal used directly as a receiver (`[].flatten`) has no
     usage to fold an element type from; treat it as an empty poly array so
     array methods dispatch instead of falling through to unresolved. */
  if (rt == TY_UNKNOWN && recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    if (rk == NK_ArrayNode) {
      int en = 0; nt_arr(nt, recv, "elements", &en);
      if (en == 0) {
        /* first/last of an empty array is nil, boxed to poly (codegen emits
           sp_box_nil). min/max/pop/shift/sample keep the historical int-0
           shortcut pending their own nil arms. */
        if ((is_element_pick(name)) && argc == 0) return TY_POLY;  /* nil, boxed (#2322) */
        if ((sp_streq(name, "nil?") || sp_streq(name, "empty?")) && argc == 0) return TY_BOOL;
        /* [] + X / [] - X / set-ops keep the OTHER operand's array kind (the
           codegen emits sp_<kind>Array_<op>(NULL, X)); the result type must
           agree with that kind, not the default poly array. */
        if ((sp_streq(name, "+") || sp_streq(name, "-") || sp_streq(name, "&") ||
             sp_streq(name, "|") || sp_streq(name, "union") || sp_streq(name, "difference") ||
             sp_streq(name, "intersection")) && argc == 1) {
          TyKind at = infer_type(c, argv[0]);
          if (ty_is_array(at) || at == TY_POLY_ARRAY) return at;
        }
        if ((sp_streq(name, "min") || sp_streq(name, "max") ||
             sp_streq(name, "pop") || sp_streq(name, "shift")) && argc == 0) return TY_INT;
        rt = TY_POLY_ARRAY;
      }
    }
    /* mirror for an empty HASH literal receiver (`{}.freeze`): without this
       the identity `freeze` stays unresolved, so `CONST = {}.freeze` never
       gets a type and the constant is dropped from codegen entirely -- reads
       then raise "uninitialized constant" or break the C build when the
       constant is a typed ivar's || fallback (#1758). Deliberately
       TY_STR_POLY_HASH, the same C type codegen emits for a bare {}, so the
       declaration, initializer, and readers agree (POLY_POLY would disagree
       with sp_StrPolyHash_new and produce garbage). */
    else if (nt_is_hash_kind(rk)) {
      int en = 0; nt_arr(nt, recv, "elements", &en);
      if (en == 0) {
        /* object query methods on a bare {} fold to a bool (see codegen) */
        if (argc == 0 && (sp_streq(name, "nil?") || sp_streq(name, "frozen?") ||
                          sp_streq(name, "empty?") || sp_streq(name, "any?"))) return TY_BOOL;
        if (argc == 1 && is_kind_query(name)) return TY_BOOL;
        if (argc == 0 && sp_streq(name, "to_h")) return TY_STR_POLY_HASH;   /* (#2410) */
        if (argc <= 1 && sp_streq(name, "sum")) {
          /* the empty collection answers the SEED itself, so the call is the
             seed's type -- except that nil and true/false have no scalar slot
             to be answered in, and ride boxed (`{}.sum(nil)` is nil) */
          TyKind st0 = argc == 1 ? infer_type(c, argv[0]) : TY_INT;         /* (#2416) */
          if (st0 == TY_NIL || st0 == TY_BOOL || st0 == TY_VOID) st0 = TY_POLY;
          return st0;
        }
        if (argc == 0 && (is_minmax_query(name))) return TY_POLY;
        if (argc == 0 && sp_streq(name, "minmax")) return TY_POLY_ARRAY;    /* (#2406) */
        if (argc == 1 && is_cmp_op(name)) return TY_BOOL;  /* (#2399) */
        rt = TY_STR_POLY_HASH;
      }
    }
  }

  /* `<&block-param>.call(...)` inside a yielding method: the explicit-call form
     of yield. Its value is the call-site block's value (resolved like yield). */
  {
    int emi = (int)(comp_scope_of(c, id) - c->scopes);
    if (emi > 0 && is_blk_param_call(c, id, emi)) {
      /* In a proc form the block is a real proc supplied per call site, so the
         call answers poly uniformly -- the same reason the YieldNode arm does.
         Resolving it against one site's block fixes the clone to that site,
         and a method declaring `&blk` reaches the dispatch this way rather
         than through a yield (#3408). */
      if (c->scopes[emi].is_proc_form) return TY_POLY;
      /* The per-site answer is the FIRST concrete block's type, but one body
         is emitted per site and a `&block` method reached from two sites whose
         blocks answer differently (Enumerable's collector and its generator)
         then boxes one of them against the other's type -- the C compiler saw
         an sp_RbVal cast to a pointer. When the sites disagree the value is
         only known at run time (#3793). */
      TyKind bfirst = yield_value_type(c, emi);
      /* (a site on a boxed receiver is one of them too: `x.select { }` on a
         value a method_missing may take hands its block to this body, beside
         a site whose block answers an Integer or nil) */
      { int sv_ua = c->an.yvt_unify_all, sv_pj = c->an.yvt_poly_join;
        c->an.yvt_unify_all = 1;
        c->an.yvt_poly_join = 1;
        TyKind ball = yield_value_type(c, emi);
        c->an.yvt_unify_all = sv_ua;
        c->an.yvt_poly_join = sv_pj;
        if (ball != bfirst && ball != TY_UNKNOWN) return TY_POLY; }
      /* No call site could say what the block answers -- a method that
         declares `&blk` and calls it without ever yielding has none of the
         yield machinery's routes to one, and a module method reached through
         `extend` is called with a proc built at the call site rather than
         spliced into it. Unknown is not an answer here: it degrades, and the
         degrade is silent, `blk.call.to_s` folding to the empty string and
         `blk.call.inspect` to "[]" (the nil-degrade placeholders in
         emit_call). The value is decided at run time, which is poly. */
      if (ty_is_unknown_or_void(bfirst)) return TY_POLY;
      return bfirst;
    }
  }

  { TyKind r; if (infer_kernel_stack(c, id, name, recv, argc, &r)) return r; }

  /* bare `name` inside a class method body -> the class name string */
  if (recv < 0 && sp_streq(name, "name") && argc == 0) {
    Scope *self = comp_scope_of(c, id);
    if (self && self->is_cmethod && self->class_id >= 0) return TY_STRING;
  }
  /* `self.name` / `self.to_s` inside a class method -> the class name string */
  if (recv >= 0 && argc == 0 &&
      is_name_reader(name) &&
      nt_kind(nt, recv) == NK_SelfNode) {
    Scope *self = comp_scope_of(c, id);
    if (self && self->is_cmethod && self->class_id >= 0) return TY_STRING;
  }

  /* `public_instance_methods(true)` on self in a class method: the class's
     method list, boxed as on the constant */
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && argc <= 1 &&
      (sp_streq(name, "instance_methods") || sp_streq(name, "public_instance_methods"))) {
    /* (the class the call plan lists for, which the emitter lists: cplan_self_list_class) */
    const Scope *cm;
    int ci = cplan_self_list_class(c, id, recv, name, &cm);
    if (ci >= 0 && !comp_class_is_module(c, &c->classes[ci])) return TY_POLY;
  }
  /* (a receiverless own list in a block of a class or module body that keeps self: the body's class lists, as
     emit_class_own_instance_methods does, list_cells_shape; one in a class method, the class self is there) */
  if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && list_cells_shape(c, id) == 2 &&
      (list_recv_static_ci(c, id) >= 0 || list_cmethod_class(c, id) >= 0)) return TY_POLY;

  { TyKind r; if (infer_block_kernel_call(c, id, nt, name, recv, rt, &r)) return r; }

  { TyKind r; if (infer_constant_query_call(c, id, nt, name, recv, argc, argv, &r)) return r; }
  { TyKind r; if (infer_method_proc_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }
  if (recv >= 0 && ty_is_hash(rt) && argc == 0 && sp_streq(name, "default_proc"))
    return infer_hash_default_proc(c, id, rt);
  /* default_proc= installs the lambda; the assignment's value is the proc (#2371) */
  if (recv >= 0 && ty_is_hash(rt) && argc == 1 && sp_streq(name, "default_proc="))
    return TY_PROC;

  /* a class method of the program's on a known class answers what it
     answers, not Class's own reflection (`def self.superclass`) */
  int own_cm = cplan_own_class_reflection(c, id, recv, name);
  { TyKind r; if (!own_cm && infer_class_module_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  { TyKind r; if (infer_new_call(c, id, nt, name, recv, argc, argv, &r)) return r; }

  { TyKind r; if (infer_regexp_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  { TyKind r; if (infer_builtin_cmethod_call(c, id, nt, name, recv, argc, argv, &r)) return r; }

  { TyKind r; if (infer_runtime_value_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  /* Object#instance_variables: a static symbol list for a typed object,
     unless the class has its own method of the name (an attr_reader too) */
  if (recv >= 0 && ty_is_object(rt) && argc == 0 &&
      sp_streq(name, "instance_variables") &&
      !comp_call_reaches_own(c, id, ty_object_class(rt), name))
    return TY_POLY_ARRAY;
  if (infer_methods_listed(c, id, recv, rt, name, argc, argv)) return TY_POLY_ARRAY;

  /* a send whose target is Kernel's function (cplan_send_kernel_fn) is typed as the bare call, below: not by its
     receiver's methods (a boxed receiver's, in a dispatch's default arm, are the classes' its arms take) */
  int ksend = recv >= 0 && cplan_send_kernel_fn(c, id);
  { TyKind r; if (infer_kernel_output(c, id, nt, name, recv, ksend, argc, argv, &r)) return r; }
  { TyKind r; if (!ksend && infer_handle_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  { TyKind r; if (!ksend && infer_user_method_call(c, id, nt, name, recv, argc, argv, rt, bonly, &r)) return r; }

  /* obj.method(...) -> the method's return type (walks the superclass chain) */
  /* Object receivers: the user-object face of infer_call (analyze_infer_recv.c). */
  { TyKind rr; if (!ksend && infer_object_call(c, id, rt, &rr)) return rr; }

  { TyKind r; if (infer_receiverless_call(c, id, nt, name, recv, argc, argv, &r)) return r; }
  { TyKind r; if (infer_kernel_sleep(nt, name, recv, argc, &r)) return r; }
  /* ENV's value, the constant or a variable holding it */
  if (env_value_recv(c, recv, rt)) {
      if (sp_streq(name, "class")) return TY_CLASS;
      if (sp_streq(name, "frozen?")) return TY_BOOL;
      if (sp_streq(name, "shift")) return TY_POLY;
      if (is_select_reject_bang(name))
        return TY_POLY;   /* nil when nothing changed (#2844) */
      if (sp_streq(name, "clear") || sp_streq(name, "update") || sp_streq(name, "merge!") ||
          sp_streq(name, "replace") || sp_streq(name, "delete_if") || sp_streq(name, "keep_if"))
        return TY_STR_STR_HASH;   /* filter-block params seed in mark_proc_captures */
    }
  /* Signal.trap / Signal.list / Signal.signame; Process.kill / spawn / exec / wait* (#2735, #2750) */
  if (recv >= 0 && nt_type(nt, recv) && nt_is_const_ref_kind(nt_kind(nt, recv))) {
    static const AnNamedCMethodRule AN_LATE_CMETHODS[] = {
      { "Signal",  "trap",        1, APR_AC_ANY, 0, TY_POLY           },
      { "Signal",  "list",        0, 0,          0, TY_STR_INT_HASH   },
      { "Signal",  "signame",     1, 1,          0, TY_STRING         },
      { "Process", "kill",        2, APR_AC_ANY, 0, TY_INT            },
      { "Process", "spawn",       1, APR_AC_ANY, 0, TY_INT            },
      { "Process", "exec",        1, APR_AC_ANY, 0, TY_NIL            },
      { "Process", "waitpid2",    0, 1,          0, TY_POLY_ARRAY     },
      { "Process", "wait2",       0, 1,          0, TY_POLY_ARRAY     },
      { "Process", "waitall",     0, 0,          0, TY_POLY_ARRAY     },
      { "Process", "last_status", 0, 0,          0, TY_PROCESS_STATUS },
      { "Process", "wait",        0, 1,          0, TY_INT            },
      { "Process", "waitpid",     0, 1,          0, TY_INT            },
      { "Process", "wait",        2, 2,          0, TY_POLY           },
      { "Process", "waitpid",     2, 2,          0, TY_POLY           },
      { "Process", "wait2",       2, 2,          0, TY_POLY           },
      { "Process", "waitpid2",    2, 2,          0, TY_POLY           },
      { NULL, NULL, 0, 0, 0, TY_UNKNOWN }
    };
    TyKind lr = an_named_cmethod_lookup(nt, AN_LATE_CMETHODS, key_name(c, recv), name, argc, argv, 0);
    if (lr != TY_UNKNOWN) return lr;
  }

  /* Fiber storage: Fiber[:k] and Fiber.current[:k] -> poly */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 1 && fiber_storage_recv(c, nt, recv)) return TY_POLY;
  /* Fiber[:k] = v -> returns v's type */
  if (recv >= 0 && sp_streq(name, "[]=") && argc == 2 && fiber_storage_recv(c, nt, recv)) return infer_type(c, argv[1]);
  /* ENV[key] -> string or nil (use TY_STRING; null means nil). ENV.fetch
     answers its default on a miss, so the call is the union of String with
     the default's type: a String or nil default keeps the nullable string,
     anything else boxes. Typed String alone, an Array default was placed in
     the const char * slot as it stood. (The block form is the ENV snapshot's
     Hash#fetch, #2742, and types there.) */
  if (recv >= 0 && argc >= 1 && (sp_streq(name, "[]") || sp_streq(name, "fetch"))) {
    {
      if (env_value_recv(c, recv, rt)) {
        if (sp_streq(name, "fetch") && argc >= 2) {
          TyKind dt = infer_type(c, argv[1]);
          if (ty_is_nil_void_or_unknown(dt)) return TY_STRING;
          return ty_unify(TY_STRING, dt);
        }
        return TY_STRING;
      }
    }
  }
  /* ENV.key?/has_key?/include?/member?(key) -> bool */
  if (recv >= 0 && argc == 1 &&
      is_key_query(name)) {
    {
      if (env_value_recv(c, recv, rt)) return TY_BOOL;
    }
  }
  /* ENV direct arms (#2743, #2746): typed results so p/interp accept them */
  {
    if (env_value_recv(c, recv, rt)) {
      if (sp_streq(name, "to_s")) return TY_STRING;
      /* a non-String key raises TypeError; type the (diverging) call poly */
      if (argc >= 1 &&
          (sp_streq(name, "[]") || sp_streq(name, "fetch") || sp_streq(name, "key?") ||
           sp_streq(name, "has_key?") || sp_streq(name, "include?") || sp_streq(name, "member?") ||
           sp_streq(name, "delete") || sp_streq(name, "store"))) {
        TyKind kt0 = infer_type(c, argv[0]);
        if (kt0 == TY_SYMBOL || kt0 == TY_INT || kt0 == TY_FLOAT ||
            kt0 == TY_BOOL || kt0 == TY_NIL) return TY_POLY;
      }
      /* wrong arity raises ArgumentError; poly likewise */
      if (sp_streq(name, "[]") && argc != 1) return TY_POLY;
      if (sp_streq(name, "fetch") && (argc == 0 || argc > 2)) return TY_POLY;
      if (sp_streq(name, "delete")) return TY_STRING;   /* nullable string: NULL is nil */
      if (is_store_alias(name)) return infer_env_store_result(c, argc, argv);
      if (is_object_copy(name) || sp_streq(name, "freeze")) return TY_POLY;
    }
  }

  { TyKind r; if (infer_enum_chain_call(c, id, nt, name, recv, args, argc, argv, rt, &r)) return r; }

  /* array receiver methods */
  /* Array receivers: the array face of infer_call (analyze_infer_recv.c). */
  { TyKind rr; if (infer_array_call(c, id, rt, &rr)) return rr; }

  { TyKind r; if (infer_exception_call(c, id, nt, name, recv, argc, rt, &r)) return r; }

  /* `<lazy chain>.to_a` (`force`, `first`) is the Lazy's own: no class of
     the program reaches a Lazy, so a `to_a` the program defines cannot
     answer it, nor where the chain is held in a local. A boxed chain went to the poly operand rules below, which
     typed the call poly for the program's `to_a`, while the emitter fused
     the pipeline into an Array and an Array literal took it unboxed (#9137). */
  if (rt == TY_POLY && recv >= 0 && argc <= 1 &&
      (sp_streq(name, "to_a") || sp_streq(name, "force") || sp_streq(name, "first")) &&
      recv_is_lazy_chain(c, recv) &&
      !an_user_recv_defines_method(c, "lazy"))
    { TyKind r; if (infer_range_lazy_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  { TyKind r; if (infer_poly_operand_call(c, id, nt, name, recv, argc, argv, rt, a0, &r)) return an_class_concrete(c, id, name, r); }

  /* symbol receiver methods */
  if (recv >= 0 && rt == TY_SYMBOL) { TyKind st = infer_symbol_call(c, id, nt, name, argc, argv); if (st != TY_UNKNOWN) return st; }

  { TyKind r; if (infer_range_lazy_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  /* hash receiver methods */
  { TyKind r; if (infer_literal_hash_default(c, id, nt, name, recv, argc, &r)) return r; }
  /* a direct Hash.new(d) receiver that
     never narrowed: .default and [] both yield the default (no write can
     have reached it). A stored hash carries its own default. */
  if (recv >= 0 && (ty_is_untyped(rt)) &&
      ((sp_streq(name, "default") && argc <= 1) ||
       (sp_streq(name, "[]") && argc == 1))) {
    int dn = hash_new_direct_default_arg(c, recv);
    if (dn >= 0) return infer_type(c, dn);
  }
  if (recv >= 0 && (ty_is_untyped(rt)) &&
      sp_streq(name, "values_at") && argc >= 1 &&
      hash_new_direct_default_arg(c, recv) >= 0) return TY_POLY_ARRAY;  /* (#2408) */
  /* h.default = v as a value: the assigned value. A Hash receiver's row states
     it (BOPR_ARG0); an untyped {} literal has no Hash kind for a row to
     cover, so it answers here. */
  if (recv >= 0 && sp_streq(name, "default=") && argc == 1 && rt == TY_UNKNOWN &&
      nt_type(nt, recv) &&
      (nt_is_hash_kind(nt_kind(nt, recv))))
    return infer_type(c, argv[0]);
  /* fetch(key, default) on an unknown/empty hash: return the default type */
  if (recv >= 0 && sp_streq(name, "fetch") && argc >= 2 && !ty_is_hash(rt)) {
    TyKind dt = infer_type(c, argv[1]);
    if (dt != TY_UNKNOWN) return dt;
  }
  /* Hash receivers: the hash face of infer_call (analyze_infer_recv.c). */
  { TyKind rr; if (infer_hash_call(c, id, rt, &rr)) return rr; }

  /* <str>.encoding.name -> the encoding name string */
  if (sp_streq(name, "name") && argc == 0 && recv >= 0 &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_ENCODING) &&
      !an_user_defines_method(c, name))
    return TY_STRING;

  { TyKind r; if (infer_string_recv_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }
  /* <int_array>.product(<int_array>)[.to_a].inspect -> a string */
  if (sp_streq(name, "inspect") && argc == 0 && recv >= 0) {
    int pr = recv;
    if (nt_kind(nt, pr) == NK_CallNode &&
        nt_name_is(nt, pr, SYM_TO_A))
      pr = nt_ref(nt, pr, "receiver");
    if (pr >= 0 && nt_kind(nt, pr) == NK_CallNode && nt_str(nt, pr, "name") &&
        (sp_streq(nt_str(nt, pr, "name"), "product") || nt_name_is(nt, pr, SYM_SLICE_BEFORE) ||
         nt_name_is(nt, pr, SYM_SLICE_AFTER) || nt_name_is(nt, pr, SYM_SLICE_WHEN) ||
         nt_name_is(nt, pr, SYM_CHUNK)))
      return TY_STRING;
  }

  { TyKind r; if (infer_int_float_recv_call(c, id, nt, name, recv, argc, argv, rt, &r)) return r; }

  { TyKind r; if (infer_nil_scalar_call(c, id, nt, name, recv, rt, &r)) return r; }

  { TyKind r; if (infer_universal_call(c, id, nt, name, recv, argc, argv, rt, a0, &r)) return r; }

  { TyKind r; if (infer_last_resort_call(c, id, nt, name, recv, argc, rt, &r)) return r; }

  /* A Hash's min_by / max_by with a literal block no desugar reached (an arm a forward's block made after the
     Enumerable calls were lowered: `h.send(m, *args, &blk)`): the [key, value] pair the emitter builds, or nil */
  if (recv >= 0 && ty_is_hash(rt) && argc == 0 && (sp_streq(name, "max_by") || sp_streq(name, "min_by")) &&
      nt_ref(nt, id, "block") >= 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode && !an_user_defines_or_reads(c, name))
    return TY_POLY_ARRAY;
  return TY_UNKNOWN;
}

/* ---- core inference ---- */

/* A branch whose last statement is a bare raise / throw / exit never produces
   a value, so unifying its type into the surrounding case or if widens the
   result for nothing: `case o when Integer then 7 when String then 12 else
   raise end` is an Integer, not a poly. The BeginNode arm has applied the same
   rule to a diverging body since #2739; this generalizes it to the branch
   forms. Parentheses around the call do not make it return a value, and a
   bare call the owner raises for gives none either (cplan_diverges). */
static int stmts_diverge(Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  if (st < 0) return 0;
  int n = 0; const int *b = nt_arr(nt, st, "body", &n);
  return n > 0 && b && cplan_diverges(c, b[n - 1], -1, -1);
}
/* ...and a bare raise or fail that reaches Kernel's, or a bare call the
   owner raises for (cplan_bare_raises_at): what raises into a rescue (a throw is
   caught by a caller that goes on, an exit is not rescued by a plain
   rescue) */
int an_call_raises(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int last = nt_paren_single(nt, id);
  return cplan_kernel_raise(c, id, -1, -1) || cplan_bare_raises_at(c, last, ie_class_of(c, last));
}
/* Does begin id's body end in a call that raises (an_call_raises)? Its
   else clause never runs then: the begin's value is its rescue clauses'
   alone, and the else gives none. */
int an_begin_else_dead(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, id, "statements");
  if (body < 0 || nt_ref(nt, id, "rescue_clause") < 0) return 0;
  int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
  return bn > 0 && bs && an_call_raises(c, bs[bn - 1]);
}
/* Whether call `w`, named `wn`, can run a method the program defines: a
   receiverless call (or one on self) when some user method has the name; a
   user object whose class chain defines it; a class or module whose chain
   has it as a class method; or a receiver the analysis cannot pin (poly,
   unknown), whose dispatch may land on one. A builtin-typed receiver (an
   Array's push, a String's +) runs the builtin, whatever else in the program
   shares the name. The receiver's type is the one recorded so far, not
   inferred afresh: this is asked while a yield is being typed, and inferring
   a receiver that depends on that yield recursed until the stack ran out. */
static int call_may_reach_user_method(Compiler *c, int w, const char *wn) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, w, "receiver");
  if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
    /* in a class method self is the class: `set(k, yield)` in a `def
       self.fetch` reaches its `def self.set` */
    Scope *ws = comp_scope_of(c, w);
    if (ws && ws->is_cmethod && ws->class_id >= 0 && call_target(c, w, ws->class_id, wn, CT_CMETHOD, NULL) >= 0)
      return 1;
    return an_user_defines_method(c, wn);
  }
  NodeKind rk = nt_kind(nt, r);
  if (nt_is_const_ref_kind(rk)) {
    const char *cn = nt_str(nt, r, "name");
    int ci = cn ? const_node_class_index(c, r) : -1;
    if (ci >= 0) return call_target(c, w, ci, wn, CT_CMETHOD, NULL) >= 0;
  }
  TyKind rt = comp_ntype(c, r);
  if (ty_is_object(rt)) return call_target(c, w, ty_object_class(rt), wn, 0, NULL) >= 0;
  if (ty_is_untyped(rt)) return an_user_defines_method(c, wn);
  return 0;
}

/* The value arms value_arm_is follows and yu_collect lists: parentheses,
   statement lists, `if`, `unless` and `else`, and both operands of `||` and
   `&&`. */
enum { YU_ARMS = VP_AND_LEFT | VPS_ALL };

/* Whether `v` answers the value of `node` itself: `v` is `node`, or a
   parenthesized, conditional, `&&`/`||` or statement-list expression one of
   whose value arms is. */
static int value_arm_node(const VpLeaf *lf, void *ud) {
  return lf->kind == VPK_EXPR && lf->node == *(const int *)ud;
}
static int value_arm_is(const NodeTable *nt, int v, int node) {
  if (v < 0) return 0;
  if (v == node) return 1;
  return for_each_value_position(nt, v, YU_ARMS, value_arm_node, &node);
}

/* The places a yield's value can settle a type from the first call site
   alone (see the YieldNode arm of infer_uncached): a variable write, an
   array literal's element, an argument, an operator's receiver, a return's
   value and the last statement of a rescue or ensure frame. Each diverging yield walked
   the whole table for each of them, every round, and #6185's argument walk
   asked call_may_reach_user_method of every call on the way, so the
   typing grew with yields times nodes. Built bottom-up from NK_YieldNode via
   comp_parent_map (falling back to a full scan on DAG-shared nodes) and
   stamped purely on NodeTable syntax state (separating transient probe states),
   each node on a yield's list is still checked as the walk did. */
enum { YU_WRITE, YU_ELEMENT, YU_ARGUMENT, YU_RECEIVER, YU_FRAME, YU_BLOCK, YU_RETURN };
static const NodeKind yu_write_kinds[] = {
  NK_LocalVariableWriteNode, NK_LocalVariableOperatorWriteNode,
  NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode,
  NK_InstanceVariableWriteNode, NK_InstanceVariableOperatorWriteNode,
  NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
  NK_GlobalVariableWriteNode, NK_GlobalVariableOperatorWriteNode,
  NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode,
  NK_ClassVariableWriteNode, NK_ClassVariableOperatorWriteNode,
  NK_ClassVariableOrWriteNode, NK_ClassVariableAndWriteNode };
static int *g_yu_head, *g_yu_next, *g_yu_node;
static unsigned char *g_yu_kind;
static int g_yu_n, g_yu_cap, g_yu_hcap, g_yu_cnt = -1, g_yu_has_yield, g_yu_probe;
static unsigned g_yu_ver;
static unsigned long g_yu_edits;
static const NodeTable *g_yu_nt;
static void yu_add(int y, int w, int kind) {
  if (g_yu_n == g_yu_cap) {
    g_yu_cap = g_yu_cap ? g_yu_cap * 2 : 256;
    g_yu_next = sp_xrealloc(g_yu_next, sizeof(int) * (size_t)g_yu_cap);
    g_yu_node = sp_xrealloc(g_yu_node, sizeof(int) * (size_t)g_yu_cap);
    g_yu_kind = sp_xrealloc(g_yu_kind, (size_t)g_yu_cap);
  }
  g_yu_node[g_yu_n] = w; g_yu_kind[g_yu_n] = (unsigned char)kind;
  g_yu_next[g_yu_n] = g_yu_head[y]; g_yu_head[y] = g_yu_n++;
}
/* Lists `w` for each yield y that value_arm_is(nt, v, y) answers yes for,
   down the same arms (fallback when the parent map cannot uniquely follow a
   DAG-shared node). */
typedef struct { const NodeTable *nt; int w, kind; } YuCollect;
static int yu_collect_leaf(const VpLeaf *lf, void *ud) {
  const YuCollect *y = ud;
  if (lf->kind == VPK_EXPR && nt_kind(y->nt, lf->node) == NK_YieldNode) yu_add(lf->node, y->w, y->kind);
  return 0;
}
static void yu_collect(const NodeTable *nt, int v, int w, int kind) {
  if (v < 0 || v >= nt->count) return;
  YuCollect y = { nt, w, kind };
  for_each_value_position(nt, v, YU_ARMS, yu_collect_leaf, &y);
}
static void yu_build_full(Compiler *c, const NodeTable *nt) {
  for (int wk = 0; wk < (int)(sizeof yu_write_kinds / sizeof yu_write_kinds[0]); wk++)
    NT_FOREACH_KIND(nt, yu_write_kinds[wk], w) yu_collect(nt, nt_ref(nt, w, "value"), w, YU_WRITE);
  NT_FOREACH_KIND(nt, NK_ArrayNode, w) {
    int en = 0; const int *ev = nt_arr(nt, w, "elements", &en);
    for (int e = 0; e < en; e++) yu_collect(nt, ev[e], w, YU_ELEMENT);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, w) {
    int r = nt_ref(nt, w, "receiver");
    if (r >= 0 && r < nt->count && nt_kind(nt, r) == NK_YieldNode) yu_add(r, w, YU_RECEIVER);
    int bk = nt_ref(nt, w, "block");
    if (bk >= 0 && bk < nt->count && nt_kind(nt, bk) == NK_BlockNode)
      yu_collect(nt, nt_ref(nt, bk, "body"), w, YU_BLOCK);
    int an = nt_ref(nt, w, "arguments");
    if (an < 0) continue;
    int ac = 0; const int *av = nt_arr(nt, an, "arguments", &ac);
    for (int e = 0; e < ac; e++) yu_collect(nt, av[e], w, YU_ARGUMENT);
  }
  NT_FOREACH_KIND(nt, NK_RescueModifierNode, w)
    yu_collect(nt, nt_ref(nt, w, "expression"), w, YU_FRAME);
  NT_FOREACH_KIND(nt, NK_ReturnNode, w) {
    int ac; const int *av = nt_call_args(nt, w, &ac);
    if (ac == 1) yu_collect(nt, av[0], w, YU_RETURN);
  }
  /* (and the value a method falls off its end with, where that is no lone yield, which each call site types
     itself: an arm of a conditional, `def t = (yield if c)`) */
  NT_FOREACH_KIND(nt, NK_DefNode, w) {
    int b = nt_ref(nt, w, "body"), last = b;
    if (b >= 0 && nt_kind(nt, b) == NK_StatementsNode) {
      int bn = 0; const int *bs = nt_arr(nt, b, "body", &bn);
      last = bn > 0 ? bs[bn - 1] : -1;
    }
    if (last < 0 || last >= nt->count || nt_kind(nt, last) == NK_YieldNode || block_given_tail_then_last(c, last) >= 0)
      continue;
    yu_collect(nt, last, w, YU_RETURN);
  }
  NT_FOREACH_KIND(nt, NK_BeginNode, w) {
    int st = nt_ref(nt, w, "statements");
    if (st < 0) continue;
    int bn = 0; const int *bs = nt_arr(nt, st, "body", &bn);
    if (bs && bn > 0 && bs[bn - 1] >= 0 && bs[bn - 1] < nt->count &&
        nt_kind(nt, bs[bn - 1]) == NK_YieldNode) yu_add(bs[bn - 1], w, YU_FRAME);
  }
}
/* Build yield_uses bottom-up from each NK_YieldNode via comp_parent_map so the
   cost scales with yields rather than all writes/calls/arrays in the program.
   Returns 0 if any visited node is DAG-shared (par_nref > 1) or cyclic so the
   caller falls back to yu_build_full. */
static int yu_build_bottom_up(Compiler *c, const NodeTable *nt, const int *ys, int ny) {
  const int *par = comp_parent_map(c);
  if (!par || !nt->par_nref) return 0;
  for (int yi = 0; yi < ny; yi++) {
    int y = ys[yi];
    if (y < 0 || y >= nt->count || y >= nt->par_cap || nt->par_nref[y] > 1) return 0;
    /* Direct-only uses of the yield itself (CallNode receiver, BeginNode body tail). */
    int p0 = par[y];
    if (p0 >= 0) {
      NodeKind pk0 = nt_kind(nt, p0);
      if (pk0 == NK_CallNode && nt_ref(nt, p0, "receiver") == y) {
        yu_add(y, p0, YU_RECEIVER);
      } else if (pk0 == NK_StatementsNode) {
        int bn0 = 0; const int *bs0 = nt_arr(nt, p0, "body", &bn0);
        if (bs0 && bn0 > 0 && bs0[bn0 - 1] == y) {
          if (p0 >= nt->par_cap || nt->par_nref[p0] > 1) return 0;
          int gp0 = par[p0];
          if (gp0 >= 0 && nt_kind(nt, gp0) == NK_BeginNode && nt_ref(nt, gp0, "statements") == p0)
            yu_add(y, gp0, YU_FRAME);
        }
      }
    }
    /* Climb YU_ARMS value edges to find enclosing writes, array elements,
       call args/blocks, rescue-modifier frames, returns, and def tails. */
    int cur = y;
    long budget = nt->count;
    for (;;) {
      if (--budget < 0) return 0;
      if (cur < 0 || cur >= nt->count || cur >= nt->par_cap || nt->par_nref[cur] > 1) return 0;
      int p = par[cur];
      if (p < 0) break;
      NodeKind pk = nt_kind(nt, p);
      if (nt_is_var_write_kind(pk)) {
        if (nt_ref(nt, p, "value") == cur) yu_add(y, p, YU_WRITE);
        break;
      }
      if (pk == NK_ArrayNode) {
        int en = 0; const int *ev = nt_arr(nt, p, "elements", &en);
        for (int e = 0; e < en; e++) if (ev[e] == cur) { yu_add(y, p, YU_ELEMENT); break; }
        break;
      }
      if (pk == NK_BlockNode) {
        if (nt_ref(nt, p, "body") == cur) {
          if (p >= nt->par_cap || nt->par_nref[p] > 1) return 0;
          int call = par[p];
          if (call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "block") == p)
            yu_add(y, call, YU_BLOCK);
        }
        break;
      }
      if (pk == NK_ArgumentsNode) {
        if (p >= nt->par_cap || nt->par_nref[p] > 1) return 0;
        int gp = par[p];
        if (gp >= 0) {
          NodeKind gpk = nt_kind(nt, gp);
          if (gpk == NK_CallNode && nt_ref(nt, gp, "arguments") == p) {
            int ac = 0; const int *av = nt_arr(nt, p, "arguments", &ac);
            for (int e = 0; e < ac; e++) if (av[e] == cur) { yu_add(y, gp, YU_ARGUMENT); break; }
          } else if (gpk == NK_ReturnNode && nt_ref(nt, gp, "arguments") == p) {
            int ac = 0; const int *av = nt_arr(nt, p, "arguments", &ac);
            if (ac == 1 && av[0] == cur) yu_add(y, gp, YU_RETURN);
          }
        }
        break;
      }
      if (pk == NK_DefNode) {
        if (nt_ref(nt, p, "body") == cur) {
          int last = cur;
          if (nt_kind(nt, cur) == NK_StatementsNode) {
            int bn = 0; const int *bs = nt_arr(nt, cur, "body", &bn);
            last = bn > 0 ? bs[bn - 1] : -1;
          }
          if (last >= 0 && last < nt->count && nt_kind(nt, last) != NK_YieldNode &&
              block_given_tail_then_last(c, last) < 0)
            yu_add(y, p, YU_RETURN);
        }
        break;
      }
      if (pk == NK_RescueModifierNode && nt_ref(nt, p, "expression") == cur)
        yu_add(y, p, YU_FRAME);
      if (!vp_is_value_edge(nt, p, cur, YU_ARMS)) break;
      cur = p;
    }
  }
  return 1;
}
/* The first entry for yield `y` (follow g_yu_next), -1 for none.
   Stamped purely on NodeTable syntax state (not g_narrow_gen), separating
   transient probe states so balanced probes never collide with real edits. */
static int yield_uses(Compiler *c, int y) {
  const NodeTable *nt = c->nt;
  int in_probe = an_nt_in_probe();
  unsigned long edits = in_probe ? nt->edits : an_nt_net_edits(nt);
  if (g_yu_nt != nt || g_yu_cnt != nt->count || g_yu_ver != nt->version ||
      g_yu_edits != edits || g_yu_probe != in_probe) {
    int ny = 0;
    const int *ys = nt_nodes_of_kind(nt, NK_YieldNode, &ny);
    g_yu_n = 0;
    g_yu_has_yield = ny > 0;
    if (ny > 0) {
      if (nt->count > g_yu_hcap) {
        free(g_yu_head);
        g_yu_head = sp_xmalloc(sizeof(int) * (size_t)nt->count);
        g_yu_hcap = nt->count;
      }
      memset(g_yu_head, -1, sizeof(int) * (size_t)nt->count);
      if (!yu_build_bottom_up(c, nt, ys, ny)) {
        g_yu_n = 0;
        memset(g_yu_head, -1, sizeof(int) * (size_t)nt->count);
        yu_build_full(c, nt);
      }
    }
    g_yu_nt = nt; g_yu_cnt = nt->count; g_yu_ver = nt->version;
    g_yu_edits = edits; g_yu_probe = in_probe;
  }
  return g_yu_has_yield && y >= 0 && y < g_yu_cnt ? g_yu_head[y] : -1;
}

/* Whether a branch node produces no value: a statement list that ends in a
   raise, or an `elsif` chain EVERY arm of which does -- including the arm
   that is not written, so a chain without an `else` never diverges as a
   whole, its fall-through being the implicit nil. Judging the chain by its
   first arm's statements alone typed `if a then 1 elsif b then raise end` as
   the Integer of the `if` arm, and the fall-through emitted a boxed nil
   into that Integer's slot (#4464). */
static int branch_diverges(Compiler *c, int b) {
  if (b < 0) return 0;
  NodeKind k = nt_kind(c->nt, b);
  if (k == NK_ElseNode) return stmts_diverge(c, nt_ref(c->nt, b, "statements"));
  if (nt_is_cond_kind(k)) {
    int sub = nt_ref(c->nt, b, k == NK_UnlessNode ? "else_clause" : "subsequent");
    return stmts_diverge(c, nt_ref(c->nt, b, "statements")) && branch_diverges(c, sub);
  }
  return k == NK_StatementsNode ? stmts_diverge(c, b) : 0;
}

/* `Array.new` answers 1 and `Hash.new` (bare, with a default or a capacity,
   or with a default block) 2: like the empty literals they start with no element type
   of their own, and infer to TY_UNKNOWN until their use settles one. A
   program's own `Array.new` / `Hash.new` answers what it returns, as in
   node_is_empty_container. */
static int an_empty_container_new(Compiler *c, int b) {
  const NodeTable *nt = c->nt;
  if (!nt_name_is(nt, b, SYM_NEW)) return 0;
  int r = nt_ref(nt, b, "receiver");
  int n;
  nt_call_args(nt, b, &n);
  if (n > 1) return 0;
  if (cplan_hash_new(c, b, 1)) return 2;
  return !n && nt_ref(nt, b, "block") < 0 && r >= 0 &&
         nt_kind(nt, r) == NK_ConstantReadNode && const_recv_core_class(c, r) == CORE_ARRAY &&
         !cplan_builtin_new_closed(c, b, r) && (an_builtin_only || cplan_const_user(c, b, r, 1).mi < 0);
}

/* An empty `[]` / `{}` carries no element type of its own, so it caches
   TY_UNKNOWN, and unifying an arm that ends in one DROPS it: the branch then
   answers whatever the other arms said, and the literal's construction is
   emitted into that slot. `if true then [] else 1 end` typed Integer and the
   C compiler refused the program; `... else [] end` typed nil and answered
   nil where CRuby answers []. Answer the container the literal is instead,
   and let the unify see it. TY_UNKNOWN here means "not an empty literal
   tail", which leaves the caller's own answer alone. */
static TyKind an_empty_container_tail(Compiler *c, int stmts) {
  if (stmts < 0) return TY_UNKNOWN;
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *bb = nt_arr(nt, stmts, "body", &n);
  int tail = (bb && n > 0) ? bb[n - 1] : stmts;
  tail = nt_paren_single(nt, tail);   /* `([])` is `[]` */
  if (tail < 0) return TY_UNKNOWN;
  NodeKind tk = nt_kind(nt, tail);
  int len = 0;
  if (tk == NK_ArrayNode) {
    nt_arr(nt, tail, "elements", &len);
    if (len == 0) return TY_POLY_ARRAY;
  }
  else if (tk == NK_HashNode) {
    nt_arr(nt, tail, "elements", &len);
    if (len == 0) return TY_STR_POLY_HASH;
  }
  else if (tk == NK_CallNode) {
    int k = an_empty_container_new(c, tail);
    if (k) return k == 1 ? TY_POLY_ARRAY : TY_STR_POLY_HASH;
  }
  return TY_UNKNOWN;
}

/* infer_type for one branch arm, with the empty-literal tail above given its
   container type. */
static TyKind an_branch_ty(Compiler *c, int stmts) {
  TyKind t = stmts >= 0 ? infer_type(c, stmts) : TY_NIL;
  if (t == TY_UNKNOWN) {
    TyKind e = an_empty_container_tail(c, stmts);
    if (e != TY_UNKNOWN) return e;
  }
  return t;
}

/* 1 when node b is an empty `[]` literal or `Array.new`, 2 for an empty `{}`
   or `Hash.new`: what a value ends in once the wrappers are looked through. */
static int an_empty_container_leaf(Compiler *c, int b) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, b);
  int n = 0;
  if (k == NK_ArrayNode) { nt_arr(nt, b, "elements", &n); return n == 0 ? 1 : 0; }
  if (k == NK_HashNode) { nt_arr(nt, b, "elements", &n); return n == 0 ? 2 : 0; }
  return k == NK_CallNode ? an_empty_container_new(c, b) : 0;
}
/* 1 when a value (a branch arm, a write's right side, a returned value) is
   an empty `[]` literal or `Array.new`, 2 for an empty `{}` or `Hash.new`,
   seen through parentheses, statement lists, an else and an `in` clause
   (which no caller passes). */
int an_empty_container_kind(Compiler *c, int b) {
  if (vp_one(c->nt, b, VPS_NONE, &b) != VP1_NODE) return 0;
  return an_empty_container_leaf(c, b);
}
/* Node b itself (through parentheses around it alone) is an empty `[]` /
   `{}` or an Array.new / Hash.new with no argument and no block: a store
   can build it at its slot's kind (emit_empty_literal_as). */
int an_bare_empty_container(Compiler *c, int b) {
  const NodeTable *nt = c->nt;
  b = nt_paren_single(nt, b);
  if (b < 0 || !an_empty_container_leaf(c, b)) return 0;
  if (nt_kind(nt, b) != NK_CallNode) return 1;
  int a = nt_ref(nt, b, "arguments");
  int an = 0; if (a >= 0) nt_arr(nt, a, "arguments", &an);
  return an == 0 && nt_ref(nt, b, "block") < 0;
}
/* `(a; b)` is its last statement. An empty `[]` / `{}` there reads UNKNOWN
   for want of an element type, and unlike `([])` a sequence is not looked
   through by the slot that takes it: nothing settled a type, the consumer
   took the boxed slot and boxed "no value" into it, so `x = (1; [])`
   assigned nil. It carries a value, as the same tail of a `begin` does:
   poly. */
static TyKind an_paren_ty(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int body = nt_ref(nt, id, "body");
  if (body < 0) return TY_NIL;
  int n = 0;
  const int *b = nt_arr(nt, body, "body", &n);
  if (n <= 0) return TY_NIL;
  TyKind r = infer_type(c, b[n - 1]);
  if (r == TY_UNKNOWN && n > 1 && an_empty_container_kind(c, b[n - 1])) return TY_POLY;
  return r;
}
/* `x || {}` / `x || Hash.new` with a nil (or not yet typed) left: the nil-guard
   fallback, whose value is the empty hash on the right. That producer, else
   -1. */
int an_or_empty_hash_fallback(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_OrNode) return -1;
  int r;
  /* `x || ({})` is `x || {}` */
  switch (vp_one(nt, nt_ref(nt, node, "right"), VPS_NONE | VP_PARENS_ONLY, &r)) {
  case VP1_NODE: break;
  case VP1_NIL: return -1;
  case VP1_MANY: return -1;
  }
  if (nt_kind(nt, r) == NK_ArrayNode || !node_is_empty_container(c, r)) return -1;
  if (nt_kind(nt, r) == NK_CallNode && an_empty_container_new(c, r) != 2) return -1;
  TyKind lt = infer_type(c, nt_ref(nt, node, "left"));
  return (lt == TY_NIL || lt == TY_UNKNOWN) ? r : -1;
}

/* an_empty_container_kind of b, or of the empty container b is a plain
   freeze / dup / clone / itself of (empty_container_copy_recv) */
int an_empty_operand_kind(Compiler *c, int b) {
  int r = empty_container_copy_recv(c, b, NULL);
  return an_empty_container_kind(c, r >= 0 ? r : b);
}
/* the other arm's (or the slot's other writes') settled type is not the
   empty literal's kind of container */
int an_empty_container_disagrees(int kind, TyKind other) {
  if (!kind || other == TY_UNKNOWN || other == TY_NIL || other == TY_VOID || other == TY_POLY) return 0;
  if (kind == 1) return !ty_is_array(other) && !ty_is_obj_array(other);
  return !ty_is_hash(other);
}
/* The join of a settled type other with the value of node v. An empty
   `[]` / `{}` reads UNKNOWN, and ty_unify took other for it: `y = "s";
   y &&= []` held the Array in the String slot. Of another kind than other,
   the join is boxed. */
TyKind an_unify_value(Compiler *c, TyKind other, int v) {
  TyKind vt = v >= 0 ? infer_type(c, v) : TY_NIL;
  if (vt == TY_UNKNOWN && an_empty_container_disagrees(an_empty_container_kind(c, v), other)) return TY_POLY;
  return ty_unify(other, vt);
}
/* The type of the value a break, a throw or a return carries out of
   node v. An empty `[]` / `{}` reads UNKNOWN, and the join of the jumps
   dropped it: `loop do break [] end` answered nil. It carries a value of
   no settled kind, boxed. */
TyKind an_jump_value_ty(Compiler *c, int v) {
  TyKind t = infer_type(c, v);
  return t == TY_UNKNOWN && an_empty_container_kind(c, v) ? TY_POLY : t;
}
/* An empty `[]` / `Array.new` (kind 1) beside an arm typed as an Integer,
   Float or String Array has no element type of its own, so it is that
   Array: the arm emitters build an empty literal at the result's kind.
   Joined as the general Array instead, it boxed both arms, and only when
   it was the arm the type was asked of: `c ? [] : [1, 2]` was boxed where
   `c ? [1, 2] : []` (whose ElseNode the tail check does not open) was not.
   A `(a; [])` is a value of its own (an_paren_ty), not an arm's literal. */
static int an_empty_array_takes(Compiler *c, int b, TyKind other) {
  if (!ty_is_prim_array(other)) return 0;
  /* (a `(a; [])` or `()` is a leaf here, at any level: the arm emitter does
     not build the sequence's literal at the result's kind) */
  if (vp_one(c->nt, b, VPS_NONE | VP_PAREN_ONE, &b) != VP1_NODE) return 0;
  return an_empty_container_leaf(c, b) == 1;
}

/* A conditional's answer where an arm ends in an empty container (its arms
   then_b and else_b, typed tt and et), or TY_UNKNOWN to leave it to the
   unify. An empty `[]` / `{}` arm is still UNKNOWN (its kind comes from its
   use), and the unify took the other arm's type for it: an object, a
   String, a number. It is a container all the same, so a non-container
   other arm makes the answer boxed; `if u then Rel.new else [] end` built
   an sp_IntArray into an sp_Rel slot (#4938). Beside an Integer, Float or
   String Array an empty Array is that Array (an_empty_array_takes). */
/* The kinds (1 << an_empty_container_kind) of the empty containers an arm of a conditional nested in arm b ends in
   (`elsif c then nil else {} end`, whose own join took the nil for the `{}`) */
static unsigned an_nested_empty_kinds(Compiler *c, int b, int depth) {
  const NodeTable *nt = c->nt;
  if (b < 0 || depth > 8 || vp_one(nt, b, VPS_NONE, &b) != VP1_NODE) return 0;
  NodeKind k = nt_kind(nt, b);
  if (k == NK_ElseNode) return an_nested_empty_kinds(c, nt_ref(nt, b, "statements"), depth + 1);
  if (k != NK_IfNode && k != NK_UnlessNode) return depth ? 1u << an_empty_container_leaf(c, b) & 6u : 0;
  return an_nested_empty_kinds(c, nt_ref(nt, b, "statements"), depth + 1) |
         an_nested_empty_kinds(c, nt_ref(nt, b, k == NK_UnlessNode ? "else_clause" : "subsequent"), depth + 1);
}
static TyKind an_empty_arm_join(Compiler *c, int then_b, int else_b, TyKind tt, TyKind et) {
  int tk = an_empty_container_kind(c, then_b), ek = an_empty_container_kind(c, else_b);
  /* (an empty container a conditional nested in one arm ends in, beside another arm's settled type of no such
     container: boxed, as a direct one is) */
  unsigned tn = an_nested_empty_kinds(c, then_b, 0), en = an_nested_empty_kinds(c, else_b, 0);
  if ((en & 2 && an_empty_container_disagrees(1, tt)) || (en & 4 && an_empty_container_disagrees(2, tt)) ||
      (tn & 2 && an_empty_container_disagrees(1, et)) || (tn & 4 && an_empty_container_disagrees(2, et)))
    return TY_POLY;
  if (tk && ek && tk != ek) return TY_POLY;
  if (!ek && an_empty_array_takes(c, then_b, et)) return et;
  if (!tk && an_empty_array_takes(c, else_b, tt)) return tt;
  if (tt == TY_UNKNOWN && tk && ek == 0 && an_empty_container_disagrees(tk, et)) return TY_POLY;
  if (et == TY_UNKNOWN && ek && tk == 0 && an_empty_container_disagrees(ek, tt)) return TY_POLY;
  /* ...and against an arm that settles on no type at all (a call nothing
     answers raises), once the rounds are no longer optimistic, the empty
     literal is the value: `if q then Parser.new.parse(q) else [] end`
     answered nil (#4938) */
  if (!g_infer_optimistic && tt == TY_UNKNOWN && et == TY_UNKNOWN && (tk != 0) != (ek != 0))
    return (tk ? tk : ek) == 1 ? TY_POLY_ARRAY : TY_POLY_POLY_HASH;
  return TY_UNKNOWN;
}

/* The type of the one arm a join keeps where every other arm gives no value (stmts_diverge): an empty `[]` / `{}`
   standing alone is the container once the rounds are no longer optimistic, as an_empty_arm_join answers beside an
   arm that settles on no type. */
static TyKind an_lone_arm_ty(Compiler *c, int b) {
  TyKind t = an_branch_ty(c, b);
  int k = t == TY_UNKNOWN && !g_infer_optimistic ? an_empty_container_kind(c, b) : 0;
  return k ? (k == 1 ? TY_POLY_ARRAY : TY_POLY_POLY_HASH) : t;
}

/* The value of the `super` node id in s that reaches method mi. */
static TyKind super_target_ret(Compiler *c, Scope *s, int mi, int id) {
  /* `super(x) { }`: the literal block is spliced into the yielding parent
     like a call's, so the super answers what that call would */
  int sblk = nt_ref(c->nt, id, "block");
  /* (a parent that only hands the block on to a yielding chain, `def h(c) =
     super()`, is spliced like a yielding one: the block is still this one) */
  if ((c->scopes[mi].yields || method_hands_block_tail(c, mi)) && sblk >= 0 &&
      nt_kind(c->nt, sblk) == NK_BlockNode) {
    return method_call_ret(c, mi, id);
  }
  TyKind sret = (TyKind)c->scopes[mi].ret;
  if (c->scopes[mi].yields && sblk >= 0 &&
      nt_kind(c->nt, sblk) == NK_BlockArgumentNode && !super_forwards_caller_block(c, id)) {
    /* An unrelated proc replaces the caller's block. Its result, not a
       block supplied to this method, is what a yield-tailed parent answers. */
    int last = scope_body_last(c, mi);
    int tl = block_given_tail_then_last(c, last);
    if (tl >= 0) last = tl;
    if (last >= 0 && (nt_kind(c->nt, last) == NK_YieldNode || is_blk_param_call(c, last, mi))) {
      TyKind ret = proc_call_ret(c, nt_ref(c->nt, sblk, "expression"));
      /* A proc argument may be nil, so both arms of the guard stay emitted. */
      if (tl >= 0) ret = ty_unify(ret, (TyKind)c->scopes[mi].ret_noblock);
      if (!ty_is_unknown_or_void(sret) && !ty_is_unknown_or_void(ret) &&
          (tl >= 0 || scope_has_return(c, mi))) return ty_unify(sret, ret);
      return ret;
    }
    return sret;
  }
  /* A yielding parent's return is whatever its yield produces, decided per
     call site, so its own `ret` stays unknown. The block reaching it is the
     one this method is called with, so take that value's type. */
  /* A parent that also leaves through `return` answers those values or its
     yield's, so the two join. */
  int has_ret = c->scopes[mi].yields && !ty_is_unknown_or_void(sret) && scope_has_return(c, mi);
  /* A parent whose tail is its yield is spliced here with this method's
     block, as a call splices it (method_call_ret), and its `ret` is the
     block some other call gave it: `A.new.run { |x| x.to_s }` made the
     super of `C.new.run { |x| x + 1 }` a String, and the Integer was read
     as an empty one. */
  int last = scope_body_last(c, mi), tl = block_given_tail_then_last(c, last);
  if (tl >= 0) last = tl;
  int own_block = last >= 0 && !c->scopes[mi].is_lowered_yield &&
                  (nt_kind(c->nt, last) == NK_YieldNode || is_blk_param_call(c, last, mi) || method_hands_block_tail(c, mi));
  if ((ty_is_unknown_or_void(sret) || has_ret || own_block) && c->scopes[mi].yields) {
    int smi = (int)(s - c->scopes);
    TyKind yt = own_block ? method_block_value(c, smi) : yield_value_type(c, smi);
    /* a middle link in a super chain has no call sites of its own */
    if (ty_is_unknown_or_void(yt)) yt = yield_value_type_via_super(c, smi);
    /* (`block_given? ? yield : other`: a call without a block answers other) */
    if (!ty_is_unknown_or_void(yt) && tl >= 0 && c->scopes[mi].ret_noblock != TY_UNKNOWN && method_may_lack_block(c, smi))
      yt = ty_unify(yt, (TyKind)c->scopes[mi].ret_noblock);
    if (!ty_is_unknown_or_void(yt)) return has_ret ? ty_unify(sret, yt) : yt;
  }
  return sret;
}

/* The type of NM read as a constant of the builtin class or module PAR_NM
   (Float::INFINITY, File::SEPARATOR, Process::WNOHANG), PAR_ID the parent
   node (Math's PI through a program class that includes Math); TY_UNKNOWN
   for a name the compiler does not read there. */
/* Is the IO or File that constant reference PAR_ID has as its name the
   builtin class (a top-level `class IO` reopens the builtin)? A program
   class App::IO has the leaf and is its own class. With PAR_ID -1 the
   caller passes the builtin's name itself. */
/* The builtin classes and modules a Class value may be whose own constant
   NM it reads (`v::INFINITY` where v is Float, `v::ENOENT` where v is
   Errno): their names into owners and the constant's type into tys, at
   most max; the count. *rt: their one type, or TY_POLY where they differ. */
static const char *const BUILTIN_CONST_OWNERS[] = { "Errno", "Float", "Math", "Regexp", "Complex", "Encoding", "File",
                                                     "IO", "Process", NULL };
/* See compiler.h. */
const char *builtin_const_owner_at(int i) {
  return i >= 0 && i < (int)(sizeof BUILTIN_CONST_OWNERS / sizeof *BUILTIN_CONST_OWNERS) ? BUILTIN_CONST_OWNERS[i] : NULL;
}
int builtin_owner_named(const char *n) {
  for (int i = 0; n && BUILTIN_CONST_OWNERS[i]; i++) if (sp_streq(BUILTIN_CONST_OWNERS[i], n)) return 1;
  return 0;
}
int builtin_owners_of_const(Compiler *c, const char *nm, const char **owners, TyKind *tys, int max, TyKind *rt) {
  const char *const *own = BUILTIN_CONST_OWNERS;
  int n = 0;
  *rt = TY_UNKNOWN;
  for (int i = 0; nm && own[i] && n < max; i++) {
    TyKind t = builtin_scoped_const_type(c, -1, own[i], nm);
    char qn[192];
    snprintf(qn, sizeof qn, "%s::%s", own[i], nm);
    if (t == TY_UNKNOWN && (is_builtin_class_name(qn) || is_builtin_module_name(qn) || is_builtin_exception_name(qn)))
      t = TY_CLASS;
    if (t == TY_UNKNOWN) continue;
    owners[n] = own[i]; tys[n++] = t;
    *rt = *rt == TY_UNKNOWN || *rt == t ? t : TY_POLY;
  }
  return n;
}
int builtin_io_par(Compiler *c, int par_id) {
  if (par_id < 0) return 1;
  const char *bn = const_node_builtin_name(c, par_id);
  if (bn) return is_io_class_name(bn);
  const char *rn = nt_is_const_ref_kind(nt_kind(c->nt, par_id)) ? nt_str(c->nt, par_id, "name") : NULL;
  if (!rn || !is_io_class_name(rn)) return 0;
  int k = const_node_class_index(c, par_id);
  const char *kn = k >= 0 ? class_ruby_name(c, k) : NULL;
  return !kn || sp_streq(kn, rn);
}
/* The receiver of a const_get or const_defined? call when it is the builtin
   IO or File, NULL for another */
static const char *io_const_recv_name(Compiler *c, int recv) {
  if (recv < 0 || !builtin_io_par(c, recv)) return NULL;
  const char *bn = const_node_builtin_name(c, recv);
  return bn ? bn : nt_str(c->nt, recv, "name");
}
/* Is builtin constant NM defined on the IO or File receiver RECV itself,
   not inherited from File::Constants or IO: File's three separators in
   File, IO's SEEK_* and event masks in IO? The own-only lookup (false or
   nil) finds these on the receiver itself. */
int builtin_io_const_own(Compiler *c, int recv, const char *nm) {
  return builtin_io_const_own_name(c, io_const_recv_name(c, recv), nm);
}
/* ...by the receiver's name, IO or File */
int builtin_io_const_own_name(Compiler *c, const char *rn, const char *nm) {
  if (!rn || !nm || builtin_scoped_const_type(c, -1, "File", nm) == TY_UNKNOWN) return 0;
  if (sp_streq(nm, "SEPARATOR") || sp_streq(nm, "PATH_SEPARATOR") || sp_streq(nm, "ALT_SEPARATOR"))
    return sp_streq(rn, "File");
  return sp_streq(rn, "IO") && (strncmp(nm, "SEEK_", 5) == 0 || sp_streq(nm, "READABLE") ||
                                sp_streq(nm, "PRIORITY") || sp_streq(nm, "WRITABLE"));
}
/* Is const_get's second argument the own-only lookup of NM: `false`, or
   `nil` for a program class (RK) and for the builtin IO and File? A
   qualified NM ("B::C") with `nil` is resolved segment by segment as before. */
int const_get_own_arg(Compiler *c, int recv, const int *argv, int argc, const char *nm, int rk) {
  NodeKind k = argc >= 2 ? nt_kind(c->nt, argv[1]) : NK_TrueNode;
  if (k != NK_NilNode) return k == NK_FalseNode;
  if (!nm || strstr(nm, "::")) return 0;
  return (rk >= 0 && !c->classes[rk].is_builtin_const) || io_const_recv_name(c, recv) != NULL;
}
enum { SC_FLOAT = 1, SC_MATH, SC_REGEXP, SC_FILE, SC_IO, SC_PROCESS, SC_COMPLEX };
static const struct { unsigned char grp; const char *name; TyKind ty; } AN_SCOPED_CONSTS[] = {
  { SC_FLOAT, "MAX", TY_FLOAT }, { SC_FLOAT, "MIN", TY_FLOAT }, { SC_FLOAT, "EPSILON", TY_FLOAT },
  { SC_FLOAT, "INFINITY", TY_FLOAT }, { SC_FLOAT, "NAN", TY_FLOAT },
  { SC_FLOAT, "DIG", TY_INT }, { SC_FLOAT, "MANT_DIG", TY_INT }, { SC_FLOAT, "RADIX", TY_INT },
  { SC_FLOAT, "MAX_EXP", TY_INT }, { SC_FLOAT, "MIN_EXP", TY_INT },
  { SC_FLOAT, "MAX_10_EXP", TY_INT }, { SC_FLOAT, "MIN_10_EXP", TY_INT },
  { SC_MATH, "PI", TY_FLOAT }, { SC_MATH, "E", TY_FLOAT },
  { SC_COMPLEX, "I", TY_COMPLEX },
  { SC_REGEXP, "IGNORECASE", TY_INT }, { SC_REGEXP, "EXTENDED", TY_INT },
  { SC_REGEXP, "MULTILINE", TY_INT }, { SC_REGEXP, "FIXEDENCODING", TY_INT },
  { SC_REGEXP, "NOENCODING", TY_INT },
  { SC_FILE, "SEPARATOR", TY_STRING }, { SC_FILE, "PATH_SEPARATOR", TY_STRING },
  { SC_FILE, "ALT_SEPARATOR", TY_STRING },
  /* File::Constants / IO flags, whence, event masks, NULL */
  { SC_IO, "RDONLY", TY_INT }, { SC_IO, "WRONLY", TY_INT }, { SC_IO, "RDWR", TY_INT },
  { SC_IO, "CREAT", TY_INT }, { SC_IO, "EXCL", TY_INT }, { SC_IO, "TRUNC", TY_INT },
  { SC_IO, "APPEND", TY_INT }, { SC_IO, "NONBLOCK", TY_INT }, { SC_IO, "BINARY", TY_INT },
  { SC_IO, "NOFOLLOW", TY_INT }, { SC_IO, "NOCTTY", TY_INT }, { SC_IO, "SYNC", TY_INT },
  { SC_IO, "DSYNC", TY_INT }, { SC_IO, "SHARE_DELETE", TY_INT },
  { SC_IO, "LOCK_SH", TY_INT }, { SC_IO, "LOCK_EX", TY_INT },
  { SC_IO, "LOCK_UN", TY_INT }, { SC_IO, "LOCK_NB", TY_INT },
  { SC_IO, "FNM_NOESCAPE", TY_INT }, { SC_IO, "FNM_PATHNAME", TY_INT }, { SC_IO, "FNM_DOTMATCH", TY_INT },
  { SC_IO, "FNM_CASEFOLD", TY_INT }, { SC_IO, "FNM_EXTGLOB", TY_INT },
  { SC_IO, "FNM_SYSCASE", TY_INT }, { SC_IO, "FNM_SHORTNAME", TY_INT },
  { SC_IO, "SEEK_SET", TY_INT }, { SC_IO, "SEEK_CUR", TY_INT }, { SC_IO, "SEEK_END", TY_INT },
  { SC_IO, "READABLE", TY_INT }, { SC_IO, "PRIORITY", TY_INT }, { SC_IO, "WRITABLE", TY_INT },
  { SC_IO, "NULL", TY_STRING },
  { SC_PROCESS, "CLOCK_MONOTONIC", TY_INT }, { SC_PROCESS, "CLOCK_REALTIME", TY_INT },
  { SC_PROCESS, "CLOCK_PROCESS_CPUTIME_ID", TY_INT }, { SC_PROCESS, "CLOCK_THREAD_CPUTIME_ID", TY_INT },
  { SC_PROCESS, "PRIO_PROCESS", TY_INT }, { SC_PROCESS, "PRIO_PGRP", TY_INT },
  { SC_PROCESS, "PRIO_USER", TY_INT }, { SC_PROCESS, "WNOHANG", TY_INT }, { SC_PROCESS, "WUNTRACED", TY_INT },
  { SC_PROCESS, "RLIM_INFINITY", TY_POLY }, { SC_PROCESS, "RLIM_SAVED_MAX", TY_POLY },
  { SC_PROCESS, "RLIM_SAVED_CUR", TY_POLY },
  { 0, NULL, TY_UNKNOWN }
};
/* See compiler.h. */
const char *builtin_scoped_const_name_at(int i) {
  int n = 0;
  while (AN_SCOPED_CONSTS[n].name) n++;
  return i >= 0 && i < n ? AN_SCOPED_CONSTS[i].name : NULL;
}
TyKind builtin_scoped_const_type(Compiler *c, int par_id, const char *par_nm, const char *nm) {
  if (!nm) return TY_UNKNOWN;
  if (par_id >= 0) {
    const char *bn = const_node_builtin_name(c, par_id);
    if (bn) par_nm = bn;
    else if (const_node_class_index(c, par_id) >= 0) par_nm = NULL;
  }
  unsigned char grp = 0;
  if (comp_const_path_on_math(c, par_id) || (par_id < 0 && par_nm && sp_streq(par_nm, "Math"))) grp = SC_MATH;
  else if (par_nm && sp_streq(par_nm, "Float")) grp = SC_FLOAT;
  else if (par_nm && sp_streq(par_nm, "Regexp")) grp = SC_REGEXP;
  else if (par_nm && sp_streq(par_nm, "Complex")) grp = SC_COMPLEX;
  else if (par_nm && sp_streq(par_nm, "Encoding")) {
    if (sp_streq(nm, "UNICODE_VERSION")) return TY_STRING;
    if (encoding_const_name(nm) || sp_streq(nm, "UTF8")) return TY_POLY;
    return TY_UNKNOWN;
  }
  else if (par_nm && is_io_class_name(par_nm) && builtin_io_par(c, par_id))
    grp = sp_streq(par_nm, "File") ? SC_FILE : SC_IO;
  else if (par_nm && sp_streq(par_nm, "Process")) {
    if (process_rlimit_const(nm) || process_clock_const(nm)) return TY_INT;
    grp = SC_PROCESS;
  }
  if (!grp) return TY_UNKNOWN;
  for (int i = 0; AN_SCOPED_CONSTS[i].name; i++) {
    unsigned char rg = AN_SCOPED_CONSTS[i].grp;
    if ((rg == grp || (grp == SC_FILE && rg == SC_IO)) && sp_streq(nm, AN_SCOPED_CONSTS[i].name))
      return AN_SCOPED_CONSTS[i].ty;
  }
  return TY_UNKNOWN;
}

/* A ConstantPathNode (A::B) (infer_uncached's arms, in their order) */
static int infer_constant_path(Compiler *c, int id, const NodeTable *nt, NodeKind nk, TyKind *out) {
  if (!(nk == NK_ConstantPathNode)) return 0;
  /* M::CONST -> resolve by the final path component (constants register
     under their unqualified name) */
  const char *nm = const_key_at(c, id);
  /* An ffi_const is parent-qualified; resolve it BEFORE the leaf-keyed
     plain-constant table, or a same-leaf plain constant in another module
     silently claims the reference (and its type). */
  {
    int fpar = nt_ref(nt, id, "parent");
    NodeKind fpk = nt_kind(nt, fpar);
    /* the qualifying module is the parent's LEAF name, so a nested path
       (Outer::CSql::TEXT) qualifies by CSql -- the same unqualified name
       the ffi decl registered under */
    const char *fpnm = ((nt_is_const_ref_kind(fpk)))
                       ? nt_str(nt, fpar, "name") : NULL;
    if (fpnm && nm)
      for (int fci = 0; fci < c->n_ffi_consts; fci++)
        if (sp_streq(c->ffi_consts[fci].mod, fpnm) &&
            sp_streq(c->ffi_consts[fci].name, nm))
          { *out = TY_INT; return 1; }
  }
  /* `klass::CONST` on a class VALUE: the constant is whichever the runtime
     class owns, so the type is the one they agree on -- not the leaf-named
     constant's, which is a different constant entirely (#4257). Same
     candidate search the emitter makes. */
  {
    int dpar = nt_ref(nt, id, "parent");
    /* (a constant that HOLDS a class rather than naming one is a dynamic
       receiver too, #4259; a leaf bound to one member's slot is that
       constant's: no run-time question; const_path_on_class_value) */
    TyKind prt = dpar >= 0 ? infer_type(c, dpar) : TY_UNKNOWN;
    if (nm && const_path_on_class_value(c, id, prt)) {
      TyKind ct = TY_UNKNOWN; int nc = 0, uniform = 1, boxable = 1;
      int *cands, ncands = comp_const_tail_cands(c, nm, &cands);
      /* (each class's own chain, and Object's top-level one) */
      int obj_k = comp_core_class(c, CORE_OBJECT);
      /* (a constant a value's path writes is read as before: by the classes
         that hold it themselves, then by its name) */
      int through = const_written_through_value(c, nm), dyn_cls1 = -1, nval = 0;
      for (int k = 0; k < c->nclasses; k++) {
        if (k == obj_k) continue;
        int is_cls = 0;
        int ci2 = through ? comp_class_owned_const(c, k, nm, cands, ncands)
                          : const_path_value_or_class(c, k, nm, cands, ncands, &is_cls);
        if (ci2 < 0) continue;
        /* (a class nested under NM in the chain reads as that class) */
        TyKind at = is_cls ? TY_CLASS : c->consts[ci2].type;
        nval += !is_cls;
        if (nc == 0) { ct = at; dyn_cls1 = k; }
        else if (at != ct) uniform = 0;
        if (!ty_boxable(at)) boxable = 0;
        nc++;
      }
      /* (classes alone are the class-path reads' to answer) */
      if (!nval) nc = 0, ct = TY_UNKNOWN, uniform = 1, boxable = 1;
      free(cands);
      /* (`self::NM` in the body of the one class holding NM, as the emitter
         reads it plainly, codegen_expr.c) */
      if (nc == 1 && dpar >= 0 && nt_kind(nt, dpar) == NK_SelfNode && self_class_body(c, dpar) == dyn_cls1 &&
          !elab_const_descendant_writes(c, dyn_cls1, nm)) nc = 0;
      const LocalVar *topc = through ? NULL : const_value_path_top(c, nm);
      if (topc) {
        if (nc == 0) ct = topc->type;
        else if (topc->type != ct) uniform = 0;
        if (!ty_boxable(topc->type)) boxable = 0;
        nc++;
      }
      if (nc > 0 && uniform && ct != TY_UNKNOWN) { *out = ct; return 1; }
      /* constants of different kinds (a holder's Float LIMIT beside a
         subclass's Integer one): the read is their box, whichever the class
         owns (#10787) */
      if (nc > 1 && !uniform && boxable) { *out = TY_POLY; return 1; }
    }
  }
  LocalVar *lv = nm ? comp_const(c, nm) : NULL;
  int keyed = lv != NULL;
  if (lv && !const_path_reaches_leaf_const(c, id)) lv = NULL;
  /* (a parent of the program's that owns the leaf under its whole path, which the key missed: as the emitter reads
     it, codegen_expr.c) */
  if (!keyed && nm && !nt_subtree_has_kind(nt, id, NK_SelfNode)) {
    int opar = nt_ref(nt, id, "parent");
    int pk = opar >= 0 && nt_is_const_ref_kind(nt_kind(nt, opar)) ? const_node_class_index(c, opar) : -1;
    const char *leaf = nt_str(nt, id, "name");
    /* (the parent must write the leaf into its own body: a constant of its singleton class shares the key) */
    int oc = pk >= 0 && pk < c->nclasses && leaf && const_leaf_on_class_table(c, pk, leaf) ? comp_class_owned_const(c, pk, leaf, NULL, 0) : -1;
    if (oc >= 0 && c->consts[oc].type != TY_UNKNOWN) lv = &c->consts[oc];
  }
  /* Same guard the bare ConstantReadNode carries: a registered constant
     whose type never settled (Block = Struct.new(:kind), which registers
     the name before the anonymous class exists) must not shadow the
     class-table fallback below. Without it `Probe::Block` read as a value
     is TY_UNKNOWN, the slot is sp_RbVal, and boxing an unknown kind takes
     the nil tail -- so the class id is emitted and then discarded by a
     comma expression. The bare form was already guarded; only the
     qualified path was not (#4271). */
  /* (a constant whose slot is an sp_String * handle reads
     as a String, as the bare ConstantReadNode does: `A::X`'s storage form
     leaked into a yield's site type and a method's return) */
  if (lv && repr_of_slot(c, lv).handle) { *out = TY_STRING; return 1; }
  if (lv && lv->type != TY_UNKNOWN) { *out = lv->type; return 1; }
  /* A top-level scoped constant `::Name` (no parent) names the same thing as
     the bare constant `Name`; resolve it as a class when it is one so is_a?,
     case/when, etc. treat `::Integer` exactly like `Integer` (#2683). */
  if (nm && nt_ref(nt, id, "parent") < 0 &&
      (const_node_class_index(c, id) >= 0 || is_builtin_class_name(nm) ||
       is_builtin_exception_name(nm)))
    { *out = TY_CLASS; return 1; }
  if (nm && sp_streq(nm, "ARGV")) { IMEMO_DEP_GLOBAL(); *out = c->argv_type; return 1; }
  if (nm && sp_streq(nm, "ARGF")) { *out = TY_ARGF; return 1; }
  /* ENV, unless the program assigns a constant ENV of its own */
  if (nm && is_env_const(nm) && nt_ref(nt, id, "parent") < 0 && !comp_const(c, "ENV")) { *out = TY_ENV; return 1; }
  /* well-known module constants */
  int par_id = nt_ref(nt, id, "parent");
  /* a ::-scoped BUILTIN class (Math::DomainError, Process::Status) is a
     first-class Class value like its bare siblings (#2840) */
  {
    int qpar = par_id;
    NodeKind qpk = nt_kind(nt, qpar);
    const char *qpnm = ((nt_is_const_ref_kind(qpk)))
                       ? nt_str(nt, qpar, "name") : NULL;
    if (qpnm && nm) {
      const char *qbn = qpar >= 0 ? const_node_builtin_name(c, qpar) : NULL;
      if (qbn) qpnm = qbn;
      else if (qpar >= 0) {
        int qci = const_node_class_index(c, qpar);
        if (qci >= 0 && comp_class_in_namespace(c, qci)) qpnm = NULL;
      }
    }
    /* Errno::ENOENT::Errno: the number of the class, read at run time
       since the numbers differ by platform (#4560). Check before the
       builtin exception class match below so Errno::ENOENT::Errno is
       typed TY_INT rather than TY_CLASS. */
    if (nm && sp_streq(nm, "Errno") && qpnm) {
      if (strncmp(qpnm, "Errno::", 7) == 0 && is_builtin_exception_name(qpnm))
        { *out = TY_INT; return 1; }
      if (qpk == NK_ConstantPathNode) {
        int gp = nt_ref(nt, qpar, "parent");
        NodeKind gpk = nt_kind(nt, gp);
        const char *gpnm = gpk == NK_ConstantReadNode ? nt_str(nt, gp, "name") : NULL;
        char eq[160];
        snprintf(eq, sizeof eq, "Errno::%s", qpnm);
        if (gpnm && sp_streq(gpnm, "Errno") && is_builtin_exception_name(eq)) { *out = TY_INT; return 1; }
      }
    }
    if (qpnm && nm) {
      SP_NAME(qbufn);
      const char *qbuf = sp_namef(&qbufn, "%s::%s", qpnm, nm);
      /* id-backed (Math::DomainError) or name-backed: the Errno:: family
         is open, so any Errno::X is an exception Class value */
      if (builtin_class_id(qbuf) != 0 || is_builtin_exception_name(qbuf)) { *out = TY_CLASS; return 1; }
    }
  }
  NodeKind par_k = nt_kind(nt, par_id);
  /* the qualifying module is the parent's leaf name, so a nested / root
     path (`::Float::MAX`) qualifies by `Float` too -- match codegen's
     par_nmc, which already accepts a ConstantPathNode parent here */
  const char *par_nm = ((nt_is_const_ref_kind(par_k)))
                       ? nt_str(nt, par_id, "name") : NULL;
  /* `klass::Errno` on a Class value: the Errno class's number, read at run
     time (emit_constant_value), an Integer; read as the leaf alone it was
     the module Errno, a Class */
  if (nm && sp_streq(nm, "Errno") && par_id >= 0 && !nt_is_const_ref_kind(par_k) && !nt_kind_is_constant(par_k) &&
      !const_written_through_value(c, nm) && (comp_ntype(c, par_id) == TY_CLASS || comp_ntype(c, par_id) == TY_POLY)) {
    int *ecands = NULL, nec = comp_const_tail_cands(c, nm, &ecands);
    free(ecands);
    if (nec == 0) { *out = TY_INT; return 1; }
  }
  { TyKind bt = builtin_scoped_const_type(c, par_id, par_nm, nm); if (bt != TY_UNKNOWN) { *out = bt; return 1; } }
  if (par_nm && sp_streq(par_nm, "Integer")) {
    if (nm && (sp_streq(nm, "MAX") || sp_streq(nm, "MIN"))) { *out = TY_UNKNOWN; return 1; } /* raises NameError */
  }
  /* Socket::<CONST> is an Integer flag; the runtime resolves its value, so
     an unknown name raises NameError there rather than typing here. */
  if (par_nm && sp_streq(par_nm, "Socket") && sp_feature_required("socket") && nm &&
      !is_socket_option_const(c->nt, id) && const_node_class_index(c, id) < 0)
    { *out = TY_INT; return 1; }
  if (nm && const_node_class_index(c, id) >= 0) { *out = TY_CLASS; return 1; }
  /* (a module of the program that includes Errno or Math: the runtime's
     exception class it reaches, Errno::ENOENT for MyErrno::ENOENT) */
  if (nm && par_nm) {
    int pk = const_node_class_index(c, par_id);
    if (pk >= 0 && !c->classes[pk].is_builtin_const && !holder_const(c, -1, nm, NULL) && class_lacks_const(c, pk, nm) &&
        class_reaches_runtime_exc_named(c, pk, nm, NULL, 0))
      { *out = TY_CLASS; return 1; }
  }
  /* a builtin scope holds no top-level builtin (Array::String): it names
     nothing, as String::Foo does */
  {
    /* (const_path_misses_member asks the path's segments' types back
       through infer_cext_builtin_constant: once at a time) */
    static int asking;
    int par = nt_ref(nt, id, "parent");
    if (!asking && nm && is_builtin_class_name(nm) && par >= 0 && nt_kind(nt, par) == NK_ConstantReadNode) {
      asking = 1;
      int miss = const_path_misses_member(c, id);
      asking = 0;
      if (miss) { *out = TY_UNKNOWN; return 1; }
    }
  }
  if (nm && is_builtin_class_name(nm)) { *out = TY_CLASS; return 1; }
  /* a builtin class named by its path (Enumerator::Chain), a Class value
     carried by that name */
  if (par_nm && nm) {
    char qn[256]; snprintf(qn, sizeof qn, "%s::%s", par_nm, nm);
    if (is_builtin_class_name(qn) || is_builtin_module_name(qn)) { *out = TY_CLASS; return 1; }
  }
  /* an exception class with no cls_id of its own (SystemCallError,
     LoadError) is still a first-class Class value, carried by name */
  if (nm && is_builtin_exception_name(nm)) { *out = TY_CLASS; return 1; }
  /* FFI const: Module::NAME -> int */
  if (par_nm && nm) {
    for (int fci = 0; fci < c->n_ffi_consts; fci++) {
      if (sp_streq(c->ffi_consts[fci].mod, par_nm) &&
          sp_streq(c->ffi_consts[fci].name, nm))
        { *out = TY_INT; return 1; }
    }
  }
  /* `v::INFINITY` on a Class value no class of the program answers it for:
     the constant of the builtin v may be (builtin_owners_of_const,
     emit_constant_value) */
  if (nm && par_id >= 0 && ((!nt_kind_is_constant(nt_kind(nt, par_id)) && nt_kind(nt, par_id) != NK_SelfNode) ||
                            (nt_kind(nt, par_id) == NK_ConstantReadNode && nt_int(nt, par_id, "cmx_bi", 0)))) {
    TyKind pt = infer_type(c, par_id), bt;
    const char *ow[16]; TyKind ot[16];
    int no = (pt == TY_CLASS || pt == TY_POLY) ? builtin_owners_of_const(c, nm, ow, ot, 16, &bt) : 0;
    /* (a local every write of which assigns the one builtin, `x = Float`: that builtin's alone) */
    const char *sb = no > 0 ? local_static_builtin(c, par_id) : NULL;
    for (int i = 0; sb && i < no; i++) if (sp_streq(ow[i], sb)) { *out = ot[i]; return 1; }
    /* (or what a class's const_missing answers: desugar_value_const_missing) */
    int dn = 0;
    nt_arr(nt, id, "cm_arms", &dn);
    if (dn > 0 && (pt == TY_CLASS || pt == TY_POLY)) { *out = TY_POLY; return 1; }
    if (no > 0) { *out = bt; return 1; }
  }
  { *out = TY_UNKNOWN; return 1; }
  return 0;
}
int infer_cext_builtin_constant(Compiler *c, int node) {
  TyKind out = TY_UNKNOWN;
  return infer_constant_path(c, node, c->nt, NK_ConstantPathNode, &out) && !ty_is_unknown_or_void(out);
}


/* yield_value_diverges for `ymi`, computed on the first ask (*dv starts -1) */
static int yvd_once(Compiler *c, int ymi, int *dv) {
  if (*dv < 0) *dv = yield_value_diverges(c, ymi);
  return *dv;
}

/* Whether `<recv> op yield`, op an arithmetic operator on an unboxed number of
   kind rt, answers different kinds at two call sites of the yield's method
   ymi (its blocks' `next` values counted). Codegen then types each site's
   operator (yield_operator_site_type) and boxes it. No where some site's
   block answers no number: the raise emitted there does not fit a boxed
   slot. */
static int yield_operand_answers_differ(Compiler *c, int ymi, const char *op, TyKind rt) {
  int local[32], *tails = local, cap = (int)(sizeof local / sizeof local[0]), n, differ = 0;
  int sv = yield_block_tails_next; yield_block_tails_next = 1;
  while ((n = yield_block_tails(c, ymi, tails, cap)) == cap) {
    cap *= 2;
    tails = sp_xrealloc(tails == local ? NULL : tails, (size_t)cap * sizeof *tails);
  }
  yield_block_tails_next = sv;
  TyKind seen = TY_UNKNOWN;
  for (int i = 0; i < n; i++) {
    TyKind t = tails[i] >= 0 ? infer_type(c, tails[i]) : TY_NIL;
    if (ty_is_unknown_or_void(t)) continue;
    TyKind r = t == TY_POLY ? TY_POLY : ty_scalar_arith_result(op, rt, t);
    if (r == TY_UNKNOWN) { differ = 0; break; }
    if (seen != TY_UNKNOWN && r != seen) differ = 1;
    seen = r;
  }
  if (tails != local) free(tails);
  return differ;
}

/* A YieldNode: the block's value at its call sites (infer_uncached's arms, in their order) */
static int infer_yield_node(Compiler *c, int id, const NodeTable *nt, NodeKind nk, TyKind *out) {
  if (!(nk == NK_YieldNode)) return 0;
  int ymi = (int)(comp_scope_of(c, id) - c->scopes);
  /* In a proc form the block is a real proc, so the yield is a call on it:
     poly, uniformly, whatever any individual call site's block answers. That
     is the whole point of the clone -- everything the yield feeds widens with
     it, so one body serves every site (#3399). */
  if (ymi >= 0 && ymi < c->nscopes && c->scopes[ymi].is_proc_form) { *out = TY_POLY; return 1; }
  /* A lowered method's block is a proc as well, and its yield is a call
     on it: poly. Without this a lowered method no site ever gave a block
     (its `if block_given?` arm is dead at every site, but compiled) had an
     UNKNOWN yield in a condition, which the emitter refused. */
  if (ymi >= 0 && ymi < c->nscopes && c->scopes[ymi].is_lowered_yield) { *out = TY_POLY; return 1; }
  /* (the sites' blocks decide it below, and an edit anywhere can add or change a site) */
  imemo_dep_edits();
  /* When the block value diverges across call sites (string block at one,
     int at another) AND this yield is the value of an assignment (its result
     flows into a LOCAL), the local settles its type from the first site and
     the other site miscompiles into that slot. Type the yield poly so the
     local is a boxed carrier and each inlined site boxes its own value. A
     bare-yield tail is handled per-site by emit_block_invoke_coerced /
     method_call_ret and must keep its concrete first-site type. */
  {
    int dv = -1;   /* yield_value_diverges, asked once a use could take it */
    /* Snapshot id's use list before iterating: nested infer_type / probe calls
       in the loop body can rebuild g_yu_* in place. */
    typedef struct { int node; unsigned char kind; } YuSnap;
    YuSnap snap_s[16], *snap = snap_s;
    int nsnap = 0, scap = 16;
    for (int u = yield_uses(c, id); u >= 0; u = g_yu_next[u]) {
      if (nsnap == scap) {
        int ncap = scap * 2;
        if (snap == snap_s) {
          snap = sp_xmalloc(sizeof(YuSnap) * (size_t)ncap);
          memcpy(snap, snap_s, sizeof(YuSnap) * (size_t)nsnap);
        } else {
          snap = sp_xrealloc(snap, sizeof(YuSnap) * (size_t)ncap);
        }
        scap = ncap;
      }
      snap[nsnap++] = (YuSnap){ g_yu_node[u], g_yu_kind[u] };
    }
    int poly = 0;
    for (int si = 0; si < nsnap && !poly; si++) {
      int w = snap[si].node;
      switch (snap[si].kind) {
      case YU_WRITE:
        /* An instance, global or class variable written from the yield, or
           from a conditional one of whose arms is the yield (`@y =
           block_given? ? yield(x) : "nil"`), is in the same position as a
           local: the variable takes one type, the first site's, and the
           other site's value was emitted into it (`@y = yield(x)` with a
           String block, then an Integer one, stopped the build). */
        if (value_arm_is(nt, nt_ref(nt, w, "value"), id)) { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        break;
      case YU_ELEMENT: {
        /* An array literal's element likewise: `[yield(x)]` built its
           array from the first site's element type. */
        int en = 0; const int *ev = nt_arr(nt, w, "elements", &en);
        for (int e = 0; e < en; e++)
          if (value_arm_is(nt, ev[e], id)) { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        break;
      }
      case YU_ARGUMENT: {
        /* An argument to a method the program defines likewise: its
           parameter took the first site's type, and the other site's value
           was converted to it at run time. `show(yield)` with a String
           block at one site and a Float block at another raised TypeError
           where CRuby prints both. Only a call that can reach a user
           method (call_may_reach_user_method): a builtin on the yield
           (`yield + yield`, an Array's `push(yield)`) is lowered per site
           to its concrete form, which a poly operand does not fit, and an
           unrelated class defining a method of the same name does not
           change that. */
        int an = nt_ref(nt, w, "arguments");
        if (an < 0) break;
        const char *wn = nt_str(nt, w, "name");
        /* Hash#merge chooses its result layout from both operands. A
           shared local or return cannot keep the first block's layout. */
        int recv = nt_ref(nt, w, "receiver"), ac = 0;
        const int *av = nt_arr(nt, an, "arguments", &ac);
        if (wn && sp_streq(wn, "merge") && recv >= 0 && ac == 1 &&
            ty_is_hash(infer_type(c, recv)) && value_arm_is(nt, av[0], id) &&
            yvd_once(c, ymi, &dv)) { poly = 1; break; }
        /* `p yield` / `pp yield` answers its one argument: a slot typed
           from the first site's block took the other site's value converted */
        if (wn && is_inspect_print(wn) && recv < 0 && ac == 1 && value_arm_is(nt, av[0], id) && an_output_block_ok(c, w) &&
            yvd_once(c, ymi, &dv)) { poly = 1; break; }
        /* The right operand of a number's arithmetic operator, as its
           receiver below: `12 / yield` with a Float block at one site
           answers a Float, which took the other site's Integer slot. */
        if (wn && ac == 1 && recv >= 0 && nt_paren_single(nt, av[0]) == id &&
            (is_add_sub_mul(wn) || is_div_or_mod(wn)) &&
            !comp_number_op_reopened(c, w, comp_ntype(c, recv), wn) &&
            yield_operand_answers_differ(c, ymi, wn, comp_ntype(c, recv))) { poly = 1; break; }
        /* A store `h[k] = yield` into a Hash likewise: the Hash took its value type from the first site's block,
           and the other site's value was stored into it (an Integer-valued one beside a String-valued one) */
        if (wn && sp_streq(wn, "[]=") && recv >= 0 && ac == 2 && ty_is_hash(infer_type(c, recv)) &&
            value_arm_is(nt, av[1], id) && yvd_once(c, ymi, &dv)) { poly = 1; break; }
        if (!wn || !call_may_reach_user_method(c, w, wn)) break;
        for (int e = 0; e < ac; e++)
          if (value_arm_is(nt, av[e], id)) { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        break;
      }
      case YU_BLOCK: {
        /* The value of a block handed to a method the program defines
           likewise: that method's own yield takes it into a slot typed
           from the first site, so `def run2(x) = run(x) { |u| yield u }`
           with an Integer block at one site and a String one at another
           emitted the String into an sp_int. Poly boxes each site's. */
        const char *wn = nt_str(nt, w, "name");
        if (wn && call_may_reach_user_method(c, w, wn)) { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        if (wn && ((sp_streq(wn, "synchronize") && nt_ref(nt, w, "receiver") >= 0) || file_open_answer_block(c, w) >= 0))
          { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        break;
      }
      case YU_RECEIVER: {
        /* The receiver of a builtin arithmetic operator too: `yield +
           yield` typed its `+`, and the method's return, from the first
           site's block, so a String block at one site and a Float one at
           another put the Float into a `const char *`. Poly makes the
           result a boxed carrier, and codegen types each site's operator
           from that site's block (yield_operator_site_type), so the value
           it emits is boxed into it. Only the operators that helper types:
           for another method on the yield, codegen still emits one site's
           concrete result into the slot unboxed. */
        if (nt_ref(nt, w, "receiver") != id) break;
        /* tap / then with a block hands the yield's value to the block and
           answers it (tap) or the block's (then): a slot typed from the
           first site's block took the other site's value converted, `yield.tap
           { }` answering 1 for a block of 1.5. Poly boxes each site's. */
        if (nt_ref(nt, w, "block") >= 0) {
          const char *tn = nt_str(nt, w, "name");
          if (tn && (is_tap_name(tn) || is_then_alias(tn)) && nt_kind(nt, nt_ref(nt, w, "block")) == NK_BlockNode &&
              yvd_once(c, ymi, &dv)) { poly = 1; break; }
          break;
        }
        const char *op = nt_str(nt, w, "name");
        int an = nt_ref(nt, w, "arguments"), ac = 0;
        if (an >= 0) nt_arr(nt, an, "arguments", &ac);
        if (ac == 1 && op && (sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*") ||
                              sp_streq(op, "/") || sp_streq(op, "%")))
          { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        /* A builtin whose result follows the receiver's kind (yield.abs,
           yield.first, yield.dup): the same mismatch, the slot typed from
           the first site's receiver and the other site's concrete result
           (a double from fabs, a const char * from a String Array's first)
           stored into it. yield_builtin_method_site_type types each site's
           call from ty_recv_builtin_result, so widen only where that table
           answers every site's block kind: a site it does not answer would
           emit its concrete value into the poly slot unboxed, which turned
           a wrong value into C that does not compile when this arm widened
           every method. */
        if (yvd_once(c, ymi, &dv) && yield_recv_builtin_every_site(c, w)) { poly = 1; break; }
        break;
      }
      case YU_RETURN:
        /* A `return yield(x)` likewise: the method's return type took the
           first site's block value, and a call whose block answers another
           type read its result from it (a nil block at one site gave nil
           at another). */
        if (yvd_once(c, ymi, &dv)) poly = 1;
        break;
      case YU_FRAME: {
        /* A yield whose value leaves through an ENSURE frame is in the
           same position as one written to a local, for the same reason:
           the frame carries the value in a slot of its own, and that slot
           settles its type at whichever call site is analyzed first. The
           per-site coercion the comment above relies on handles the
           method's own tail, and does not reach a tail one frame in. So
           `def run; begin; yield 7; ensure; nil; end; end` answered its
           first site's type at its second -- `p run { |x| x == 7 }` then
           `p run { |x| x * 3 }` printed true twice, where CRuby says true
           and 21, and a pair whose types do not share a C slot stopped the
           build instead. Poly makes the slot a boxed carrier, and each
           inlined site boxes its own value. A rescue frame the same: its
           value slot takes the body's value or the rescue arm's, `def
           guarded; yield; rescue; "rescued"; end`. */
        /* A modifier holds its try value in the same kind of result slot. */
        if (nt_kind(nt, w) == NK_RescueModifierNode) {
          if (value_arm_is(nt, nt_ref(nt, w, "expression"), id) && yvd_once(c, ymi, &dv))
            { poly = 1; break; }
          break;
        }
        if (nt_ref(nt, w, "ensure_clause") < 0 && nt_ref(nt, w, "rescue_clause") < 0) break;
        int st = nt_ref(nt, w, "statements");
        if (st < 0) break;
        int bn = 0; const int *bs = nt_arr(nt, st, "body", &bn);
        if (bs && bn > 0 && bs[bn - 1] == id) { if (yvd_once(c, ymi, &dv)) poly = 1; break; }
        break;
      }
      }
    }
    if (snap != snap_s) free(snap);
    if (poly) { *out = TY_POLY; return 1; }
  }
  { *out = yield_value_type(c, ymi); if (*out == TY_UNKNOWN) *out = yield_value_type_via_super(c, ymi); return 1; }
  return 0;
}

static TyKind infer_conditional_attr_write(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  /* `a.v ||= x` evaluates to the attribute's (assigned-or-existing) value:
     the backing ivar's type when the receiver class is known. */
  int recv = nt_ref(nt, id, "receiver");
  const char *attr = nt_str(nt, id, "name");
  TyKind rt2 = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
  if (attr && ty_is_object(rt2)) {
    int cid2 = ty_object_class(rt2);
    /* An explicit `def` reader or writer is a method call, not an ivar
       touch: the value is the reader's answer or the assigned value, and
       neither need be the backing ivar's type (`def v=(x); @v = x * 10; end`
       stores an Integer while the expression answers what was assigned).
       Unify the two arms, the way the emitter does (#4148). */
    CplanAttrPair pair = cplan_attr_pair(c, id, cid2, attr);
    MethodLookup rml = pair.read;
    int rmi2 = pair.reader, wmi2 = pair.writer;
    if (rmi2 >= 0 || wmi2 >= 0) {
      int v3 = nt_ref(nt, id, "value");
      TyKind at = v3 >= 0 ? infer_type(c, v3) : TY_UNKNOWN;
      TyKind rr = rmi2 >= 0 ? (TyKind)c->scopes[rmi2].ret : TY_UNKNOWN;
      if (rml.kind == ML_ATTR) {
        int iv = comp_attr_ivar_index(&c->classes[cid2], attr);
        if (iv >= 0) rr = ivar_value_ty(&c->classes[cid2], iv);
      }
      if (ty_is_unknown_or_void(rr)) return at;
      if (at == TY_UNKNOWN) return rr;
      return ty_unify(rr, at);
    }
    int ii2 = comp_attr_ivar_index(&c->classes[cid2], attr);
    if (ii2 >= 0) return ivar_value_ty(&c->classes[cid2], ii2);
  }
  int v2 = nt_ref(nt, id, "value");
  return v2 >= 0 ? infer_type(c, v2) : TY_UNKNOWN;
}

int g_range_self_boxed;
int ty_range_reopened(TyKind t) {
  return t == TY_RANGE || (g_range_self_boxed && (t == TY_STR_RANGE || t == TY_FLOAT_RANGE));
}
TyKind infer_builtin_self(Compiler *c, int self_cls) {
  const char *cn = c->classes[self_cls].name;
  if (g_range_self_boxed && sp_streq(cn, "Range")) return TY_POLY;
  if (sp_streq(cn, "String"))  return TY_STRING;
  if (sp_streq(cn, "Integer")) return TY_INT;
  if (sp_streq(cn, "Float"))   return TY_FLOAT;
  if (sp_streq(cn, "Symbol"))  return TY_SYMBOL;
  /* a NilClass reopen runs on nil only: self reads as nil, not a bool */
  if (sp_streq(cn, "NilClass")) return TY_NIL;
  if (is_immediate_class_name(cn)) return TY_BOOL;
  /* an Array / Hash reopen takes self boxed (sp_RbVal): the receiver may
     be any element kind. Typing it as the unboxed poly array handed
     sp_PolyArray_length an sp_RbVal (#blank.rb) */
  if (sp_streq(cn, "Array"))   return TY_POLY;
  if (sp_streq(cn, "Hash"))    return TY_POLY;
  if (sp_streq(cn, "Object"))  return TY_POLY;  /* dynamic: called on any receiver type */
  /* a Numeric reopen is called on any number -- an Integer, a Float --
     and takes self boxed, the arithmetic on it dispatching on the value */
  if (sp_streq(cn, "Numeric")) return TY_POLY;
  /* an Enumerator reopen's method is called on the runtime's Enumerator,
     and the C function takes it so (mc_reopen_cls) */
  if (sp_streq(cn, "Enumerator")) return TY_ENUMERATOR;
  if (sp_streq(cn, "MatchData"))  return TY_MATCHDATA;
  TyKind bk = builtin_value_kind(cn);
  /* (File, IO and the sockets only at the top level: `M::File` is the
     program's own class) */
  if (bk == TY_IO && !io_family_class(c, self_cls)) bk = TY_UNKNOWN;
  return bk != TY_UNKNOWN ? bk : ty_object(self_cls);
}

/* The kind of a value of the builtin class named n, which has one of its
   own -- a Time is Spinel's by-value Time -- or TY_UNKNOWN. A reopen's
   `self` and an RBS type naming the class (parse_seed_type) both take it. */
TyKind builtin_value_kind(const char *n) {
  if (!n) return TY_UNKNOWN;
  if (sp_streq(n, "Range"))   return TY_RANGE;
  if (sp_streq(n, "Time"))    return TY_TIME;
  if (sp_streq(n, "Thread"))  return TY_THREAD;
  if (sp_streq(n, "Fiber"))   return TY_FIBER;
  if (sp_streq(n, "Random"))  return TY_RANDOM;
  /* the thread primitives, spelled with or without the Thread:: of CRuby's
     own names (a Monitor is a Mutex only where the monitor feature is on) */
  if (sp_streq(n, "Mutex") || sp_streq(n, "Thread::Mutex")) return TY_MUTEX;
  if (sp_streq(n, "ConditionVariable") || sp_streq(n, "Thread::ConditionVariable")) return TY_CONDVAR;
  if (sp_streq(n, "Queue") || sp_streq(n, "Thread::Queue") || sp_streq(n, "SizedQueue") ||
      sp_streq(n, "Thread::SizedQueue")) return TY_QUEUE;
  if (io_family_name(n))      return TY_IO;   /* File, IO, the sockets: one handle type */
  if (sp_streq(n, "Class"))   return TY_CLASS;
  if (is_builtin_exception_name(n)) return TY_EXCEPTION;
  return TY_UNKNOWN;
}

/* The global names the program writes, as gvar_has_write last read them */
struct GvarWrites { const NodeTable *nt; int count; char **names; int nnames; ANameHash set; };
static void gvar_writes_clear(struct GvarWrites *g) {
  for (int i = 0; i < g->nnames; i++) free(g->names[i]);
  free(g->names);
  g->names = NULL; g->nnames = 0;
  anh_free(&g->set);
  memset(&g->set, 0, sizeof g->set);
}
void gvar_writes_free(Compiler *c) {
  if (!c->gvar_writes) return;
  gvar_writes_clear(c->gvar_writes);
  free(c->gvar_writes);
  c->gvar_writes = NULL;
}
/* Is every write of global `name` (no `$`, resolved) an op-write
   (`$g += v`)? */
static int gvar_only_op_written(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  static const NodeKind WK[] = { NK_GlobalVariableWriteNode, NK_GlobalVariableOrWriteNode,
                                 NK_GlobalVariableAndWriteNode, NK_GlobalVariableTargetNode };
  for (int q = 0; q < 4; q++)
    NT_FOREACH_KIND(nt, WK[q], w) {
      const char *wn = nt_str(nt, w, "name");
      if (wn && wn[0] == '$' && sp_streq(comp_resolve_gvar(c, wn + 1), name)) return 0;
    }
  return 1;
}

/* Is global `name` (resolved, without the `$`) assigned anywhere -- a write,
   an op-write, a multiple-assignment target, an alias of it? */
int gvar_has_write(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  if (!name) return 1;
  if (!c->gvar_writes) c->gvar_writes = sp_xcalloc(1, sizeof *c->gvar_writes);
  struct GvarWrites *g = c->gvar_writes;
  if (g->nt != nt || g->count != nt->count) {
    gvar_writes_clear(g);
    int cap = 0;
    static const NodeKind WK[] = { NK_GlobalVariableWriteNode, NK_GlobalVariableOperatorWriteNode,
                                   NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode,
                                   NK_GlobalVariableTargetNode };
    for (int q = 0; q < 5; q++)
      NT_FOREACH_KIND(nt, WK[q], w) {
        const char *wn = nt_str(nt, w, "name");
        if (!wn || wn[0] != '$') continue;
        const char *rn = comp_resolve_gvar(c, wn + 1);
        if (!rn) continue;
        SP_VEC_ENSURE(g->names, cap, g->nnames + 1, 16);
        g->names[g->nnames++] = sp_xstrdup(rn);
        anh_add(&g->set, g->names[g->nnames - 1]);
      }
    g->nt = nt; g->count = nt->count;
  }
  return anh_has(&g->set, name);
}

/* Does the program store something other than an IO into $stdout / $stderr
   (`nm` with its `$`), so the stream's slot is boxed and reads answer what
   it holds? A program that never assigns the stream, or assigns only IOs,
   keeps the direct stream reads. */
int std_stream_boxed(Compiler *c, const char *nm) {
  if (!nm || !is_standard_output_global(nm)) return 0;
  LocalVar *sv = comp_gvar(c, nm + 1);
  return sv && sv->type == TY_POLY && gvar_has_write(c, nm + 1);
}

/* The program classes a value stored into $stdout / $stderr can be an
   instance of, marked in set: `K.new`, the standard streams and IOs (no
   program class), nil, and locals whose every store is one of those
   (through a multiple assignment's tuple too, the capture_io shape
   `out, err = StringIO.new, StringIO.new`). 0 when it cannot bound them
   (a method's answer, a parameter, an ivar). */
typedef struct { Compiler *c; char *set; } SsvCtx;

static int ssv_local(VoWalk *w, SsvCtx *ctx, int v, int depth) {
  Compiler *c = ctx->c;
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, v, "name");
  Scope *sc = vn ? comp_scope_of(c, v) : NULL;
  if (!vn || !sc) return 0;
  LocalVar *lv = scope_local(sc, vn);
  if (!lv || lv->is_param || lv->is_block_param) return 0;
  int si = (lv->owner >= 0 && lv->owner < c->nscopes) ? lv->owner : (int)(sc - c->scopes);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(si, vn), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  int saw = 0, saw_target = 0, ok = 1;
  int by_name = lv->is_cell || sc->env_host > 0 || c->scopes[si].has_env_child;
  Scope *owner_sc = &c->scopes[si];
  for (int wi = by_name ? comp_lvw_first(c, vn) : comp_lvw_first_sc(c, si, vn);
       wi >= 0 && ok;
       wi = by_name ? comp_lvw_next(c, wi) : comp_lvw_next_sc(c, wi)) {
    const char *wn = nt_str(nt, wi, "name");
    if (!wn || !sp_streq(wn, vn)) continue;
    Scope *ws = comp_scope_of(c, wi);
    if (!ws || (by_name ? scope_local(ws, wn) != lv : ws != owner_sc)) continue;
    NodeKind wk = nt_kind(nt, wi);
    if (wk == NK_LocalVariableWriteNode) {
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) ok = 0;
      else saw = 1;
    } else if (wk == NK_LocalVariableTargetNode) {
      saw_target = 1;
    } else {
      ok = 0;
    }
  }
  if (ok && saw_target) {
    /* a target only of tuple assignments: the tuple's element */
    NT_FOREACH_KIND(nt, NK_MultiWriteNode, m) {
      int ln = 0, rn = 0;
      const int *lefts = nt_arr(nt, m, "lefts", &ln);
      nt_arr(nt, m, "rights", &rn);
      int value = nt_ref(nt, m, "value"), en = 0;
      const int *els = masgn_tuple_rhs(nt, value) ? nt_arr(nt, value, "elements", &en) : NULL;
      for (int i = 0; i < ln && ok; i++) {
        if (nt_kind(nt, lefts[i]) != NK_LocalVariableTargetNode) continue;
        const char *tn = nt_str(nt, lefts[i], "name");
        if (!tn || !sp_streq(tn, vn)) continue;
        Scope *ts = comp_scope_of(c, lefts[i]);
        if (!ts || (by_name ? scope_local(ts, tn) != lv : ts != owner_sc)) continue;
        if (!els || rn || nt_ref(nt, m, "rest") >= 0 || i >= en ||
            els[i] < 0 || !vo_walk_node(w, els[i], depth + 1))
          ok = 0;
      }
      if (!ok) break;
    }
    /* reject targets outside tuple assignments (for-loop index, rescue, pattern) */
    for (int t = by_name ? comp_lvw_first(c, vn) : comp_lvw_first_sc(c, si, vn);
         t >= 0 && ok;
         t = by_name ? comp_lvw_next(c, t) : comp_lvw_next_sc(c, t)) {
      if (nt_kind(nt, t) != NK_LocalVariableTargetNode) continue;
      const char *tn = nt_str(nt, t, "name");
      if (!tn || !sp_streq(tn, vn)) continue;
      Scope *ts = comp_scope_of(c, t);
      if (!ts || (by_name ? scope_local(ts, tn) != lv : ts != owner_sc)) continue;
      int in_masgn = 0;
      NT_FOREACH_KIND(nt, NK_MultiWriteNode, m) {
        int ln = 0; const int *lefts = nt_arr(nt, m, "lefts", &ln);
        for (int i = 0; i < ln && !in_masgn; i++) in_masgn = lefts[i] == t;
        if (in_masgn) break;
      }
      if (!in_masgn) ok = 0;
    }
  }
  return vo_pred_leave(vo_walk_memo(w), &fr, ok && (saw || saw_target));
}

static int ssv_vp_special(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)depth; (void)ud;
  return leaf->kind == VPK_NIL ? 1 : 0; /* nil is a valid bounded stream value */
}

static VoAction ssv_value_node(VoWalk *w, int v, int depth, void *ud) {
  SsvCtx *ctx = ud;
  Compiler *c = ctx->c;
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, v)) {
  case NK_NilNode:
    return VO_STOP_1;
  case NK_ConstantReadNode: {
    const char *cn = nt_str(nt, v, "name");
    return (cn && (sp_streq(cn, "STDOUT") || sp_streq(cn, "STDERR") || sp_streq(cn, "STDIN")))
             ? VO_STOP_1 : VO_STOP_0;
  }
  case NK_GlobalVariableReadNode: {
    const char *gn = nt_str(nt, v, "name");
    /* the other stream's own stores are counted with this one's */
    return (gn && (is_standard_output_global(gn) || sp_streq(gn, "$stdin"))) ? VO_STOP_1 : VO_STOP_0;
  }
  case NK_LocalVariableReadNode:
    return ssv_local(w, ctx, v, depth) ? VO_STOP_1 : VO_STOP_0;
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_BeginNode: case NK_RescueModifierNode: case NK_AndNode: case NK_OrNode:
    return VO_CONT;
  case NK_CallNode: {
    const char *un = nt_str(nt, v, "name");
    int r = nt_ref(nt, v, "receiver");
    if (!un || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode) return VO_STOP_0;
    const char *rn = nt_str(nt, r, "name");
    int ci = rn ? const_node_class_index(c, r) : -1;
    if (sp_streq(un, "new") && ci >= 0) {
      if (cplan_user_new(c, v, ci) >= 0) return VO_STOP_0;
      ctx->set[ci] = 1;
      return VO_STOP_1;
    }
    /* File.open / File.new / IO.open / IO.new without a block returns the IO
       handle; with a block (or `...` forwarding) it returns the block's result,
       which can be any class. */
    if (rn && ci < 0 && (sp_streq(rn, "File") || sp_streq(rn, "IO")) &&
        (sp_streq(un, "open") || sp_streq(un, "new")) &&
        nt_ref(nt, v, "block") < 0) {
      int an = 0; const int *av = nt_call_args(nt, v, &an);
      for (int i = 0; i < an; i++)
        if (nt_kind(nt, av[i]) == NK_ForwardingArgumentsNode) return VO_STOP_0;
      return VO_STOP_1;
    }
    return VO_STOP_0;
  }
  default:
    return VO_STOP_0;
  }
}

static int ssv_value(Compiler *c, int v, char *set) {
  if (v < 0 || v >= c->nt->count) return 0;
  SsvCtx ctx = { c, set };
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT,
    .max_depth = 16,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = ssv_value_node,
    .on_vp_special = ssv_vp_special
  };
  return vo_walk_run(c, &cfg, v, &ctx);
}

int std_stream_value_classes(Compiler *c, char *set) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_GlobalVariableWriteNode, w) {
    const char *gn = nt_str(nt, w, "name");
    if (gn && is_standard_output_global(gn) && !ssv_value(c, nt_ref(nt, w, "value"), set)) return 0;
  }
  static const NodeKind other[] = { NK_GlobalVariableOperatorWriteNode, NK_GlobalVariableOrWriteNode,
                                    NK_GlobalVariableAndWriteNode };
  for (int k = 0; k < 3; k++)
    NT_FOREACH_KIND(nt, other[k], w) {
      const char *gn = nt_str(nt, w, "name");
      if (gn && is_standard_output_global(gn)) return 0;
    }
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, m) {
    int ln = 0, rn = 0;
    const int *lefts = nt_arr(nt, m, "lefts", &ln);
    nt_arr(nt, m, "rights", &rn);
    int value = nt_ref(nt, m, "value"), en = 0;
    const int *els = masgn_tuple_rhs(nt, value) ? nt_arr(nt, value, "elements", &en) : NULL;
    for (int i = 0; i < ln; i++) {
      if (nt_kind(nt, lefts[i]) != NK_GlobalVariableTargetNode) continue;
      const char *gn = nt_str(nt, lefts[i], "name");
      if (!gn || !is_standard_output_global(gn)) continue;
      if (!els || rn || nt_ref(nt, m, "rest") >= 0 || i >= en || !ssv_value(c, els[i], set)) return 0;
    }
  }
  return 1;
}

/* Can $stderr hold an object warn cannot write to: any program object but a
   StringIO, whose own write warn would have to call? Only the classes the
   streams' stores can hold count (std_stream_value_classes); when those
   cannot be bounded, every class of the program does. (A bare puts or print
   writes through such an object's write: sp_poly_puts_to.) */
int std_stream_foreign_writer(Compiler *c) {
  char *set = sp_xcalloc((size_t)c->nclasses + 1, 1);
  int bounded = set && std_stream_value_classes(c, set);
  int sio = comp_core_class(c, CORE_STRINGIO), hit = 0;
  mtab_enter(c);   /* (every class is asked by design, no call's question) */
  for (int k = 0; k < c->nclasses && !hit; k++) {
    if (k == sio || (bounded && !set[k])) continue;
    hit = bounded || comp_method_in_chain(c, k, "write", NULL) >= 0 || (sio >= 0 && c->classes[k].parent == sio);
  }
  mtab_leave(c);
  free(set);
  return hit;
}

/* Does the program assign $stdout / $stderr at all, to an IO or anything
   else? Then a bare puts writes to what was assigned. */
int std_stream_assigned(Compiler *c, const char *nm) {
  if (!nm || !is_standard_output_global(nm)) return 0;
  LocalVar *sv = comp_gvar(c, nm + 1);
  return sv && (sv->type == TY_POLY || sv->type == TY_IO) && gvar_has_write(c, nm + 1);
}

/* A reopening needs its empty receiver's kind during parameter binding and
   proc-form selection, before the late empty-operand marking. */
static TyKind infer_empty_array_reopen(Compiler *c, int id) {
  if (comp_core_class(c, CORE_ARRAY) < 0) return TY_UNKNOWN;
  int call = comp_recv_parent(c, id);
  if (call >= 0 && !cplan_builtin_call(c, call) &&
      comp_builtin_kind_reopen_mi(c, call, TY_POLY_ARRAY, nt_str(c->nt, call, "name")) >= 0)
    return TY_POLY_ARRAY;
  return TY_UNKNOWN;
}

/* (not left to the store's widening: a Symbol of the method's name leaves that walk unbounded, and it widens no literal) */
static TyKind infer_empty_hash_reopen(Compiler *c, int id) {
  if (comp_core_class(c, CORE_HASH) < 0) return TY_UNKNOWN;
  int call = comp_recv_parent(c, id);
  if (call >= 0 && !cplan_builtin_call(c, call) &&
      comp_builtin_kind_reopen_mi(c, call, TY_POLY_POLY_HASH, nt_str(c->nt, call, "name")) >= 0)
    return TY_POLY_POLY_HASH;
  return TY_UNKNOWN;
}

/* Is this BeginNode a method's body (a `def` with rescue/ensure at its own
   level)? Asked per BeginNode while typing; the table is rebuilt when the
   nodes or the scopes grow. */
static int begin_is_def_body(Compiler *c, int id) {
  static const NodeTable *built_for; static int built_n, built_scopes; static unsigned char *mark;
  const NodeTable *nt = c->nt;
  if (built_for != nt || built_n != nt->count || built_scopes != c->nscopes) {
    free(mark);
    mark = sp_xcalloc((size_t)nt->count + 1, 1);
    built_for = nt; built_n = nt->count; built_scopes = c->nscopes;
    /* every method's body (an include's copy has its own), and the last
       statement of one, where the begin sits in a statement list */
    for (int s = 1; s < c->nscopes; s++) {
      int b = c->scopes[s].body;
      if (b < 0 || b >= nt->count) continue;
      mark[b] = 1;
      if (nt_kind(nt, b) == NK_StatementsNode) {
        int bn = 0; const int *bs = nt_arr(nt, b, "body", &bn);
        if (bs && bn > 0 && bs[bn - 1] >= 0 && bs[bn - 1] < nt->count) mark[bs[bn - 1]] = 1;
      }
    }
  }
  return id >= 0 && id < built_n && mark && mark[id];
}

/* Is Range literal `id` the index of an Array or a String (`a[x..y]`,
   `s[x..] = v`, slice!, byteslice; marked by mark_match_ranges)? */
static int range_indexes_seq(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int call = (int)nt_int(nt, id, "index_of", 0) - 1;
  int recv = call >= 0 ? nt_ref(nt, call, "receiver") : -1;
  if (recv < 0) return 0;
  TyKind rt = infer_type(c, recv);
  return ty_is_array(rt) || ty_is_string(rt);
}

/* Is Range end n an element read of a container of boxed values (`a[1]`
   over a mixed Array, `h[:k]` over a Hash of them)? Such an element can be
   a String. A boxed value that --int-overflow=promote makes of an Integer
   cannot, and the receiver of an Integer#[] is no such container. */
/* A boxed end that the class facts show holds objects of the program's
   alone (`Date.new` answers one boxed): no Integer, so under promote too
   the Range is boxed and sp_range_new_box picks a Range of objects. */
/* (a value position of the end that is a String, Symbol, Array, Hash or
   Regexp literal: the end may be no number, so the Range is boxed and
   sp_range_new_box picks its kind at run time; the integer representation
   read `lo = "a"; lo = 1 if c; (lo..hi)` as an Integer Range in promote
   mode and raised "bad value for range") */
typedef struct { const NodeTable *nt; int hit; } RangeEndLeaves;
static int range_end_nonnum_leaf(const VpLeaf *lf, void *ud) {
  RangeEndLeaves *r = ud;
  if (lf->kind != VPK_EXPR) return 0;
  switch (nt_kind(r->nt, lf->node)) {
  case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode: case NK_SymbolNode:
  case NK_ArrayNode: case NK_HashNode: case NK_RegularExpressionNode:
    r->hit = 1; return 1;
  case NK_CallNode: {
    /* (`Object.new`, `BasicObject.new`: never a number, so a Range of it
       is a Range of objects in promote mode too) */
    const char *nm = nt_str(r->nt, lf->node, "name");
    int recv = nt_ref(r->nt, lf->node, "receiver");
    if (nm && sp_streq(nm, "new") && recv >= 0 && nt_kind(r->nt, recv) == NK_ConstantReadNode) {
      const char *cn = nt_str(r->nt, recv, "name");
      if (cn && (sp_streq(cn, "Object") || sp_streq(cn, "BasicObject"))) { r->hit = 1; return 1; }
    }
    return 0;
  }
  default: return 0;
  }
}
static int range_end_nonnum_value(Compiler *c, int n) {
  RangeEndLeaves r = { c->nt, 0 };
  for_each_value_position(c->nt, n, VP_AND_LEFT | VPS_ALL, range_end_nonnum_leaf, &r);
  return r.hit;
}
static int range_end_reads_poly_elem(Compiler *c, int n);
/* Is n an element read of an Array literal whose elements are all Integer
   literals or nil (`[1, nil][i]`)? It is an Integer or nil, which the
   Integer representation holds (and a Rational other end truncates in, where
   the boxed Range refuses it). */
static int range_elem_of_int_literal(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || vp_one(nt, n, VPS_NONE | VP_PARENS_ONLY, &n) != VP1_NODE || nt_kind(nt, n) != NK_CallNode) return 0;
  int recv = nt_ref(nt, n, "receiver");
  if (recv < 0 || vp_one(nt, recv, VPS_NONE | VP_PARENS_ONLY, &recv) != VP1_NODE || nt_kind(nt, recv) != NK_ArrayNode)
    return 0;
  int ne = 0;
  const int *els = nt_arr(nt, recv, "elements", &ne);
  if (ne == 0) return 0;
  for (int i = 0; i < ne; i++)
    if (nt_kind(nt, els[i]) != NK_IntegerNode && nt_kind(nt, els[i]) != NK_NilNode) return 0;
  return 1;
}
/* Is node n inside the subtree of node anc? */
static int range_end_within(const NodeTable *nt, int n, int anc) {
  const int *par = nt_parents((NodeTable *)nt);
  for (int d = 0; par && n >= 0 && d < 4096; n = par[n], d++)
    if (n == anc) return 1;
  return 0;
}
/* Do the class facts of a Range end show it may hold a String or a Symbol
   (a parameter one caller hands a String and another an Integer, an
   instance variable written with both)? The Integer representation would
   refuse it. A builtin part with every class in it is any builtin, which
   says nothing; the answer of a builtin method carries the classes any
   receiver's method of the name answers, so only a parameter and an
   instance variable are asked. */
static int range_end_fact_names_text(const ClsSet *s) {
  if (!s || s->all || !(cls_bk_has(s, CORE_STRING) || cls_bk_has(s, CORE_SYMBOL))) return 0;
  for (int k = 0; k <= CORE_N; k++)
    if (k != CORE_NILCLASS && !cls_bk_has(s, k)) return 1;
  return 0;
}
static int range_end_asking;
/* ...and the answer of a method the program defines (`lo..hi` with
   `lo = pick(c)`, where pick answers a String on one path): the facts of a
   call are its methods' answers. A name a builtin may answer too is not
   asked, as its facts are every receiver's method of the name. */
static int range_end_prog_call_text(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (!nm || !an_prog_names_method(nm) || builtin_method_known_any(nm)) return 0;
  return range_end_fact_names_text(cls_fact_node(c, node));
}
/* The value a tuple assignment's target takes (`a, b = x, y`: x for a),
   -1 where it has no one element (a splat, a rest, no literal tuple) */
static int range_end_masgn_value(const NodeTable *nt, int t) {
  const int *par = nt_parents((NodeTable *)nt);
  int m = par ? par[t] : -1;
  if (m < 0 || nt_kind(nt, m) != NK_MultiWriteNode) return -1;
  int ln = 0, rn = 0, en = 0;
  const int *lefts = nt_arr(nt, m, "lefts", &ln);
  nt_arr(nt, m, "rights", &rn);
  int value = nt_ref(nt, m, "value");
  if (rn || nt_ref(nt, m, "rest") >= 0 || value < 0 || !masgn_tuple_rhs(nt, value)) return -1;
  const int *els = nt_arr(nt, value, "elements", &en);
  for (int i = 0; i < ln && i < en; i++) if (lefts[i] == t) return els[i];
  return -1;
}
static int range_end_no_number(Compiler *c, int node) {
  if (node < 0) return 0;
  const ClsSet *s = cls_fact_node(c, node);
  if (s && !s->all && !s->bv && s->n > 0) return 1;
  if (range_end_nonnum_value(c, node)) return 1;
  /* a local: the values its writes in this scope bind (`lo = "a"; lo = 1 if c`) */
  const NodeTable *nt = c->nt;
  if (vp_one(nt, node, VPS_NONE | VP_PARENS_ONLY, &node) != VP1_NODE) return 0;   /* `((t)..x)` */
  if (nt_kind(nt, node) == NK_InstanceVariableReadNode) return range_end_fact_names_text(cls_fact_node(c, node));
  if (range_end_prog_call_text(c, node)) return 1;
  if (nt_kind(nt, node) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, node, "name");
  Scope *sc = comp_scope_of(c, node);
  if (!vn || !sc) return 0;
  /* a Time (or Complex, ...) parameter boxed for its nil default */
  LocalVar *pv = scope_local(sc, vn);
  if (pv && pv->nil_default_boxed) return 1;
  if (pv && pv->is_param && range_end_fact_names_text(cls_fact_node(c, node))) return 1;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    int val = nt_ref(nt, w, "value");
    /* (a tuple assignment's target: its element, `a, b = x, y`) */
    if (val < 0 && nt_kind(nt, w) == NK_LocalVariableTargetNode) val = range_end_masgn_value(nt, w);
    if (val >= 0 && range_end_nonnum_value(c, val)) return 1;
    /* (a write whose value holds this end, `w += io.syswrite(s.byteslice(w..))`,
       is not asked further: its type, and the answer of the method it calls,
       ask this Range's, which asks it again) */
    if (val < 0 || range_end_within(nt, node, val)) continue;
    if (range_end_prog_call_text(c, val)) return 1;
    /* an element of a container of boxed values (`lo = a[i]`), or a value
       typed a Float or a String (`lo = 0.5; lo = 1 if c`): the Integer
       representation holds neither */
    if (range_end_reads_poly_elem(c, val) && !range_elem_of_int_literal(c, val)) return 1;
    /* (nor is one met again while a write's type is asked) */
    if (range_end_asking) continue;
    range_end_asking = 1;
    TyKind vt = infer_type(c, val);
    range_end_asking = 0;
    if (vt == TY_FLOAT || vt == TY_STRING) return 1;
  }
  return 0;
}
/* Is local read n a parameter of a block around it whose call iterates a
   container of boxed values (`rows.each { |b, e| b..e }` over an Array of
   Arrays, which --int-overflow=promote keeps boxed)? Such a parameter is
   an element, as a `[]` of the container is. */
static int range_end_block_elem(Compiler *c, int n) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *vn = nt_str(nt, n, "name");
  const int *par = nt_parents(nt);
  if (!vn || !par) return 0;
  for (int b = par[n], d = 0; b >= 0 && d < 256; b = par[b], d++) {
    NodeKind bk = nt_kind(nt, b);
    if (bk == NK_DefNode || bk == NK_LambdaNode) return 0;
    if (bk != NK_BlockNode) continue;
    int params = nt_ref(nt, b, "parameters"), np = 0, own = 0;
    int *ids = params >= 0 ? nt_subtree_ids(nt, &params, 1, &np) : NULL;
    for (int i = 0; ids && i < np && !own; i++) {
      NodeKind pk = nt_kind(nt, ids[i]);
      const char *pn = nt_str(nt, ids[i], "name");
      own = pn && sp_streq(pn, vn) && (pk == NK_RequiredParameterNode || pk == NK_OptionalParameterNode);
    }
    free(ids);
    if (!own) continue;
    int call = par[b];
    if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != b) return 0;
    int recv = nt_ref(nt, call, "receiver");
    if (recv < 0) return 0;
    TyKind rt = infer_type(c, recv);
    return rt == TY_POLY_ARRAY || (ty_is_hash(rt) && ty_hash_val(rt) == TY_POLY);
  }
  return 0;
}
/* Is a value position of the body of the method of scope mi (its answer)
   such an element read, a literal of no number, or the answer of another
   such method (`def lo(a) = a[1]`)? depth bounds the methods asked
   through. */
static int range_end_reads_poly_elem_d(Compiler *c, int n, int depth);
typedef struct { Compiler *c; int depth, hit; } RangeEndAnswer;
static int range_end_answer_leaf(const VpLeaf *lf, void *ud) {
  RangeEndAnswer *r = ud;
  if (lf->kind != VPK_EXPR) return 0;
  RangeEndLeaves nl = { r->c->nt, 0 };
  if (range_end_nonnum_leaf(lf, &nl) || range_end_reads_poly_elem_d(r->c, lf->node, r->depth)) { r->hit = 1; return 1; }
  return 0;
}
static int range_end_method_answer(Compiler *c, int mi, int depth) {
  if (mi < 0 || mi >= c->nscopes || c->scopes[mi].def_node < 0) return 0;
  int body = nt_ref(c->nt, c->scopes[mi].def_node, "body");
  if (body < 0) return 0;
  RangeEndAnswer r = { c, depth, 0 };
  for_each_value_position(c->nt, body, VP_FOLLOW_RETURN | VP_AND_LEFT | VPS_ALL, range_end_answer_leaf, &r);
  return r.hit;
}
static int range_end_reads_poly_elem_d(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || vp_one(nt, n, VPS_NONE | VP_PARENS_ONLY, &n) != VP1_NODE) return 0;
  if (nt_kind(nt, n) == NK_LocalVariableReadNode) return range_end_block_elem(c, n);
  if (nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int recv = nt_ref(nt, n, "receiver");
  if (!nm) return 0;
  /* the boxed answer of a method of the program, which may be such an
     element: the method the call's plan binds */
  if (depth < 4 && infer_type(c, n) == TY_POLY) {
    CallPlan p = cplan_user_fresh(c, n);
    if (p.dispatch == CP_DIRECT && range_end_method_answer(c, p.mi, depth + 1)) return 1;
  }
  if (recv < 0) return 0;
  if (!sp_streq(nm, "[]") && !sp_streq(nm, "first") && !sp_streq(nm, "last") &&
      !sp_streq(nm, "fetch") && !sp_streq(nm, "dig"))
    return 0;
  TyKind rt = infer_type(c, recv);
  return rt == TY_POLY_ARRAY || (ty_is_hash(rt) && ty_hash_val(rt) == TY_POLY);
}
static int range_end_reads_poly_elem(Compiler *c, int n) { return range_end_reads_poly_elem_d(c, n, 0); }

/* The kind of an empty `[]`, or of a bare `Array.new`, which carries no
   element type either, from the use that fixes it (mark_empty_array_operands),
   else UNKNOWN. */
static TyKind infer_empty_array_kind(Compiler *c, int id) {
  /* A SPECIFIC kind fixed by the use context outranks the generic poly
     layout: the row of an `Array.new(n) { [] }` table is a block tail
     (marked as a receiver-style empty) and is built as an sp_FloatArray
     once narrow_object_arrays has decided the table's kind (#4484). */
  if (c->arr_want && id < c->node_cap && ty_is_array(c->arr_want[id]) &&
      c->arr_want[id] != TY_POLY_ARRAY)
    return c->arr_want[id];
  if (c->empty_arr_recv && id < c->node_cap && c->empty_arr_recv[id])
    return TY_POLY_ARRAY;
  /* kind fixed by the use context (mark_empty_array_operands) */
  if (c->arr_want && id < c->node_cap && ty_is_array(c->arr_want[id]))
    return c->arr_want[id];
  return infer_empty_array_reopen(c, id);  /* empty: element type comes from usage */
}

static TyKind infer_array_literal(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
    if (nt_int(nt, id, "cext_args", 0)) return TY_POLY_ARRAY;
    int n = 0;
    const int *els = nt_arr(nt, id, "elements", &n);
    if (n == 0) {
      /* An empty `[]` consumed directly as a receiver or interpolation has no
         writes to infer from, so mark_empty_array_operands types it as a poly
         array. An argument may instead take a specific layout through arr_want.
         Elsewhere it stays UNKNOWN so `x = []; x << 1` can back-fill its kind. */
      return infer_empty_array_kind(c, id);
    }
    /* A callee stores elements of another kind into the literal it is
       passed (widen_arg_array); a table of Integer or Float rows is built as
       one where a pass decided it (block_elem_ty, oa_stamp_walked_tables). */
    if (c->arr_want && id < c->node_cap && (c->arr_want[id] == TY_POLY_ARRAY || c->arr_want[id] == TY_INT_ARRAY_ARRAY ||
                                            c->arr_want[id] == TY_FLOAT_ARRAY_ARRAY))
      return c->arr_want[id];
    TyKind e = TY_UNKNOWN;
    for (int k = 0; k < n; k++) {
      TyKind et = infer_type(c, els[k]);
      /* A nested container literal whose own type is still open (an empty
         `[]` / `{}` element) is a non-scalar value all the same: treat it as
         poly, exactly like the HashNode arm below does for `{}`. Otherwise
         UNKNOWN unifies away and `[[], 1]` collapses to an IntArray, whose
         emit pushes the nested array POINTER as an int element (silent
         garbage). A bare `Array.new` / `Hash.new` is that same empty
         container (node_is_empty_container). */
      if (et == TY_UNKNOWN) {
        NodeKind ek = nt_kind(nt, els[k]);
        if (((ek == NK_ArrayNode || ek == NK_HashNode ||
                     ek == NK_KeywordHashNode)) ||
            node_is_empty_container(c, els[k]))
          et = TY_POLY;
      }
      /* a nil element keeps the literal a boxed container, as it always was:
         the String join now absorbs nil (#4567), and a typed array or hash
         is not where a written nil belongs */
      if (et == TY_NIL) et = TY_POLY;
      /* an element stored as the shared handle settles the
         literal in its poly form, whose boxes hold the handle (#6765) */
      e = ty_unify(e, et);
    }
    /* ...unless the local that holds it wants an object Array whose class
       its elements all are: the literal is that Array */
    TyKind want = arr_want_obj_array(c, id, e);
    if (want != TY_UNKNOWN) return want;
    /* ty_array_of holds an all-unknown element type at bottom while the
       fixpoint runs; see its TY_UNKNOWN case. */
    return ty_array_of(e);
}

static int g_self_raw;
TyKind an_self_node_type(Compiler *c, int id) {
  g_self_raw = 1;
  TyKind t = infer_uncached(c, id);
  g_self_raw = 0;
  return t;
}

/* (#10930) the site whose own kind infer_uncached is asked for, under its
   group's; and the join of the two */
static int g_ctr_site_natural = -1;
static TyKind ctr_site_join(TyKind nat, TyKind want) {
  if (nat == TY_UNKNOWN || nat == want) return want;
  if (ty_is_array(nat) && ty_is_array(want)) {
    TyKind a = ty_array_elem(nat), b = ty_array_elem(want);
    TyKind k = ty_array_of(a == b ? a : TY_POLY);
    return k == TY_UNKNOWN ? TY_POLY_ARRAY : k;
  }
  if (ty_is_hash(nat) && ty_is_hash(want)) {
    TyKind k1 = ty_hash_key(nat), k2 = ty_hash_key(want), v1 = ty_hash_val(nat), v2 = ty_hash_val(want);
    TyKind kk = k1 == k2 ? k1 : TY_POLY, vv = v1 == v2 ? v1 : TY_POLY;
    TyKind h = ty_hash_of(kk, vv);
    if (h == TY_UNKNOWN) h = ty_hash_of(kk, TY_POLY);
    return h == TY_UNKNOWN ? TY_POLY_POLY_HASH : h;
  }
  return nat;
}
/* The type a super into a builtin answers, where no method of the program's does: the call plan's arm's
   (CallPlan.bsuper), the one the super emission renders */
static TyKind super_builtin_type(Compiler *c, int id, Scope *s, const char *uname) {
  g_cplan_inferring = 1;
  BsuperArm arm = (BsuperArm)cplan_user_fresh(c, id).bsuper;
  g_cplan_inferring = 0;
  switch (arm) {
  case BSUP_OBJ_TEXT: case BSUP_STRUCT_TEXT: case BSUP_JSON_TEXT: case BSUP_BACKTICK: return TY_STRING;
  case BSUP_CLASS_NEW:
    /* an instance of the receiving class, which is this one or, through an inherited `self.new`, any descendant
       (comp_super_class_new_boxed) */
    return comp_super_class_new_boxed(c, id) ? TY_POLY : ty_object(s->class_id);
  case BSUP_ALLOCATE: case BSUP_DATA_WITH: return ty_object(s->class_id);
  case BSUP_FREEZE: case BSUP_DUP: return repr_self_boxed(c, (int)(s - c->scopes)) ? TY_POLY : ty_object(s->class_id);
  case BSUP_HASH: return TY_INT;
  case BSUP_COMP_BETWEEN: return TY_BOOL;
  case BSUP_COMP_CLAMP: return TY_POLY;
  case BSUP_SUBCLASSES: case BSUP_ANCESTORS: case BSUP_INSTANCE_METHODS: case BSUP_INCLUDED_MODULES: return TY_POLY_ARRAY;
  case BSUP_STRUCT_CONV: return sp_streq(uname, "to_h") ? TY_SYM_POLY_HASH : TY_POLY_ARRAY;
  case BSUP_STRUCT_AREF: case BSUP_STRUCT_ASET: return TY_POLY;
  case BSUP_STRUCT_EQ: return TY_BOOL;
  case BSUP_SUPERCLASS: return TY_CLASS;
  case BSUP_CLASS_TEXT: return TY_STRING;
  /* (a count Class's superclass, subclasses or ancestors does not take raises: typed as the count it takes answers,
     which a caller's other value joins) */
  case BSUP_ARITY:
    if (!s->is_cmethod) return TY_UNKNOWN;
    switch (class_super_arm(uname)) {
    case CSA_SUPERCLASS: return TY_CLASS;
    case CSA_SUBCLASSES: case CSA_ANCESTORS: case CSA_INSTANCE_METHODS: case CSA_INCLUDED_MODULES: return TY_POLY_ARRAY;
    case CSA_INCLUDE_P: case CSA_IVAR_DEFINED_P: return TY_BOOL;
    case CSA_IVAR_GET: case CSA_IVAR_SET: return TY_POLY;
    case CSA_TEXT: return TY_STRING;
    default: return TY_UNKNOWN;
    }
  case BSUP_RESPOND_TO: case BSUP_IS_A: case BSUP_INSTANCE_OF: case BSUP_SAME: case BSUP_FALSE: case BSUP_FROZEN:
  case BSUP_INCLUDE_P: case BSUP_IVAR_DEFINED_P:
    return TY_BOOL;
  case BSUP_IVAR_GET: case BSUP_IVAR_SET:
    return TY_POLY;
  case BSUP_SELF: return repr_self_boxed(c, (int)(s - c->scopes)) ? TY_POLY : ty_object(s->class_id);
  case BSUP_KERNEL_ROW: return bop_result(comp_super_kernel_row(c, s, uname, id), BOP_KERNEL);
  case BSUP_NATIVE_CTOR: return TY_NIL;
  /* Exception#initialize answers the exception (one of a reopening above runs that one's instead) */
  case BSUP_EXC_INIT:
    {
      int up = exc_super_reopen_initialize(c, s->class_id);
      if (up >= 0) {
        IMEMO_DEP_SCOPE(up);
        return c->scopes[up].init_value ? super_target_ret(c, s, up, id) : TY_UNKNOWN;
      }
    }
    /* (in a reopened builtin exception, `class LoadError`, self is the builtin's own value, an Exception:
       the class has no struct of its own to type it by) */
    if (is_builtin_reopen(c->classes[s->class_id].name) &&
        builtin_value_kind(c->classes[s->class_id].name) == TY_EXCEPTION) return TY_EXCEPTION;
    return repr_self_boxed(c, (int)(s - c->scopes)) ? TY_POLY : ty_object(s->class_id);
  /* (Module's and Class's definition hooks answer nil: `super` in an `included` that also answers a Proc or an Array) */
  case BSUP_CORE_HOOK: return TY_NIL;
  case BSUP_NATIVE: {
    int sa = nt_ref(c->nt, id, "arguments"), sac = 0;
    if (sa >= 0) (void)nt_arr(c->nt, sa, "arguments", &sac);
    int nm = comp_native_method_find(c, c->classes[s->class_id].nsub_root - 1, uname, sac, 0);
    if (nm < 0) return TY_UNKNOWN;
    return sp_streq(c->native_methods[nm].ret, "self") ? ty_object(s->class_id) : native_spec_to_ty(c->native_methods[nm].ret);
  }
  /* Exception's message, the String the exception keeps (super_reaches_exc_text), unless its #to_s of the
     program's answers no String; a reopening above picked at run time answers either a Ruby override's value or
     that text, kept boxed */
  case BSUP_EXC_TEXT: return super_reaches_exc_text(c, id, 0) ? TY_STRING : TY_UNKNOWN;
  case BSUP_EXC_REOPEN: return is_exception_message(uname) ? TY_POLY : TY_UNKNOWN;
  default: return TY_UNKNOWN;
  }
}
/* A super node: the program method the call plan binds it to (the next method of the prepend chain, else the parent
   chain's, found from class ml.from; a class method's through the parent's CLASS-method chain), else the builtin's
   (super_builtin_type) */
static TyKind infer_super(Compiler *c, int id) {
  if (g_plan_check && !an_pure_reads && id >= 0 && id < c->node_cap) c->ucall_inf[id].via = UC_NONE;
  Scope *s = comp_scope_of(c, id);
  if (s->class_id < 0 || !s->name) return TY_UNKNOWN;
  MethodLookup ml = { .def_class = -1 };
  int mi = cplan_super_target(c, id, s, &ml);
  if (mi >= 0) IMEMO_DEP_SCOPE(mi);   /* (the method found is what the answer reads next) */
  const Scope *st = comp_super_site(c, s);
  /* a block that breaks answers the break value too, the builtin's super as
     the program's (emit_brk_wrapped_call) */
  int brk = !c->an.infer_ignore_brk && call_breaks(c, id);
  if (mi < 0) {
    if (comp_super_shadow(c, st)) return TY_UNKNOWN;
    TyKind bt = super_builtin_type(c, id, s, comp_super_name(c, ml.from, st));
    return brk ? TY_POLY : bt;
  }
  /* (a yielding shadow is spliced as a parent is) */
  an_user_call_record(c, id, mi, UC_SUPER, ml.from);
  return brk ? TY_POLY : super_target_ret(c, s, mi, id);
}
/* The ivar nm at node id inside an instance_eval/exec block on a boxed
   receiver: the meeting of the slots of the classes the receiver can be,
   nil for one without the slot (*out); 0 when the receiver is not boxed. A
   read is nil also on a receiver no class stands for (poly_recv_builtin),
   which the non-object arm runs the block on. */
static int ie_poly_ivar_ty(Compiler *c, int id, const char *nm, int read, TyKind *out) {
  int v = ie_class_of(c, id);
  if (v >= -1) return 0;
  int call = -2 - v;
  if (read && c->ie_map.poly_else == call + 1) { *out = TY_NIL; return 1; }
  int pk[64], npk = ie_poly_classes_at(c, id, pk, 64);
  TyKind pr = read && npk > 0 && poly_recv_builtin(c, call) ? TY_NIL : TY_UNKNOWN;
  for (int i = 0; i < npk; i++) {
    ClassInfo *pci = &c->classes[pk[i]];
    int piv = comp_ivar_index(pci, nm);
    TyKind t = piv < 0 ? TY_NIL : pci->ivar_types[piv];
    pr = pr == TY_UNKNOWN ? t : ty_unify(pr, t);
  }
  *out = pr;
  return npk > 0;
}
static TyKind infer_if_unless(Compiler *c, int id, NodeKind nk) {
  const NodeTable *nt = c->nt;
  int is_unless = nk == NK_UnlessNode;
  int then_b = nt_ref(nt, id, "statements");
  int else_b = nt_ref(nt, id, is_unless ? "else_clause" : "subsequent");
  /* statically-answered constant or defined? predicate types as its live arm */
  int dpred = nt_ref(nt, id, "predicate");
  int ec = dpred >= 0 && nt_pass_flag(nt, dpred, NT_PF_ENGINE_CHECK) > 0 ? (nt_kind(nt, dpred) == NK_TrueNode) : -1;
  int df = ec >= 0 ? !ec : comp_defined_guard_false(c, dpred);
  int dt = ec >= 0 ? ec : (df ? 0 : comp_defined_guard_true(c, dpred));
  if (df || dt) {
    int take_then = is_unless ? df : dt;
    /* (the live arm alone is the value: an empty `[]` / `{}` there is the
       container, as a lone arm beside a diverging one is) */
    return take_then ? (then_b >= 0 ? an_lone_arm_ty(c, then_b) : TY_NIL) : (else_b >= 0 ? an_lone_arm_ty(c, else_b) : TY_NIL);
  }
  int tdiv = branch_diverges(c, then_b);
  int ediv = branch_diverges(c, else_b);
  /* both arms diverging leaves nothing to type: fall through to the plain
     unify rather than answering UNKNOWN out of nowhere */
  if (tdiv && !ediv) return an_lone_arm_ty(c, else_b);
  if (ediv && !tdiv) return an_lone_arm_ty(c, then_b);
  TyKind tt = an_branch_ty(c, then_b);
  TyKind et = an_branch_ty(c, else_b);
  { TyKind ej = an_empty_arm_join(c, then_b, else_b, tt, et); if (ej != TY_UNKNOWN) return ej; }
  TyKind joined = ty_unify(tt, et);
  /* (the class test a missing-method split makes, whose arms are a method_missing that only raises and a call
     closed to its receiver: no type of their own, and the emitter's value is boxed) */
  if (nt_int(nt, id, "mm_if", 0) && (ty_is_unknown_or_void(joined))) return TY_POLY;
  return joined;
}
/* The one valued write of local nm, when it is a statement ahead of the read id's own in a statement list both are in */
static int lr_sole_prior_write(Compiler *c, int id, Scope *s, const char *nm) {
  const NodeTable *nt = c->nt;
  int si = s ? (int)(s - c->scopes) : -1;
  if (si < 0 || !nm) return -1;
  int w = comp_lvw_first_valued(c, si, nm);
  if (w < 0 || nt_kind(nt, w) != NK_LocalVariableWriteNode || comp_lvw_next_valued(c, w, si, nm) >= 0) return -1;
  const int *par = comp_parent_map(c);
  int wp = par[w];
  if (wp < 0 || nt_kind(nt, wp) != NK_StatementsNode) return -1;
  int a = id;
  while (a >= 0 && par[a] != wp) a = par[a];
  if (a < 0 || a == w) return -1;
  int n = 0; const int *body = nt_arr(nt, wp, "body", &n);
  for (int i = 0; i < n; i++) {
    if (body[i] == w) return w;
    if (body[i] == a) return -1;
  }
  return -1;
}
TyKind infer_uncached(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, id);
  if (!ty) return TY_UNKNOWN;
  NodeKind nk = nt_kind(nt, id);
  /* a multiple assignment's element, read back for desugar_masgn_store_evidence:
     a method returning a fixed tuple answers that element's own type (a
     negative position counts from the end) */
  if (nk == NK_CallNode) {
    if (nt_int(nt, id, "bsm_mixin", 0)) return TY_CLASS;
    long long pos = nt_int(nt, id, "masgn_elem", LLONG_MIN);
    TyKind elems[16];
    int en = pos != LLONG_MIN ? multi_return_elem_types(c, nt_ref(nt, id, "receiver"), elems, 16) : 0;
    if (pos < 0) pos += en;
    if (pos >= 0 && pos < en) return elems[pos];
    /* `x = pair[1]` reads the boxed tuple's element back at its own type */
    TyKind et = tuple_elem_read_unboxed(c, id);
    if (et != TY_UNKNOWN && infer_type(c, nt_ref(nt, id, "receiver")) == TY_POLY_ARRAY) return et;
  }

  if (nk == NK_IntegerNode)             return nt_str(nt, id, "bigval") ? TY_BIGINT : TY_INT;
  if (nk == NK_FloatNode)               return TY_FLOAT;
  if (nk == NK_ImaginaryNode)           return TY_COMPLEX;
  /* a part past sp_int is the big Rational, a boxed value (as Rational(10**30, 3)) */
  if (nk == NK_RationalNode)            return nt_int(nt, id, "rat_big", 0) ? TY_POLY : TY_RATIONAL;
  if (nk == NK_StringNode)              return TY_STRING;
  if (nk == NK_SourceFileNode)          return TY_STRING;
  if (nk == NK_SourceLineNode)          return TY_INT;
  if (nk == NK_SourceEncodingNode)      return TY_POLY;
  if (nk == NK_RegularExpressionNode ||
      nk == NK_InterpolatedRegularExpressionNode) return TY_REGEX;
  /* `/(?<n>..)/ =~ str` -- the value is the `=~` result (match index or nil). */
  if (nk == NK_MatchWriteNode) return TY_POLY;
  if (nk == NK_InterpolatedStringNode)  return TY_STRING;
  if (nk == NK_XStringNode || nk == NK_InterpolatedXStringNode) return TY_STRING;
  if (nk == NK_InterpolatedSymbolNode)  return TY_SYMBOL;
  if (nk == NK_SymbolNode)              return TY_SYMBOL;
  if (nk == NK_TrueNode || nk == NK_LoadNode) return TY_BOOL;   /* a require answers true or false */
  if (nk == NK_FalseNode)               return TY_BOOL;
  if (nk == NK_NilNode)                 return TY_NIL;
  /* A while/until loop evaluates to nil, unless a `break v` leaves it with
     v (a separate gap: such a loop stays poly, the slot holding a boxed
     nil or v). Typed nil, a method ending in one answers nil as one ending
     in `nil` does, and is a void function where no caller reads it. A
     `for` answers its receiver, and stays poly. */
  if (loop_answers_nil(c, id))
    return TY_NIL;
  if (nt_is_loop_kind(nk)) return TY_POLY;
  if (nk == NK_RangeNode) {
    /* infer the bounds so codegen can tell an int range from a string range */
    int lo = nt_ref(nt, id, "left"), hi = nt_ref(nt, id, "right");
    TyKind lt = lo >= 0 ? infer_type(c, lo) : TY_UNKNOWN;
    TyKind ht = hi >= 0 ? infer_type(c, hi) : TY_UNKNOWN;
    /* (t1..t2), (t..), (..t): a Range of Times, its ends the Times themselves */
    int clamp_arg = nt_int(nt, id, "clamp_arg", 0);
    /* a clamp of the program's own receives the Range itself, not its bounds */
    if (clamp_arg) {
      TyKind ct = infer_type(c, nt_ref(nt, clamp_arg - 1, "receiver"));
      if (ty_is_object(ct) && call_target(c, clamp_arg - 1, ty_object_class(ct), "clamp", 0, NULL) >= 0) clamp_arg = 0;
    }
    if (!clamp_arg && (lt == TY_TIME || ht == TY_TIME) &&
        (lo < 0 || lt == TY_TIME || lt == TY_NIL) && (hi < 0 || ht == TY_TIME || ht == TY_NIL))
      return TY_TIME_RANGE;
    /* a Time beside a boxed end (a parameter with a nil default, boxed):
       sp_range_new_box makes the Range of Times, or raises CRuby's
       ArgumentError for an end of another class */
    if (!clamp_arg && ((lt == TY_TIME && ht == TY_POLY) || (lt == TY_POLY && ht == TY_TIME)))
      return TY_POLY;
    /* (d1..d2): ends of one class of the program's that defines <=> (a Date)
       make a Range of objects, its ends boxed; open ranges ((d..), (..d))
       never compare their endpoints, so they need no <=> */
    {
      TyKind ot = ty_is_object(lt) ? lt : ty_is_object(ht) ? ht : TY_UNKNOWN;
      if (!clamp_arg && ot != TY_UNKNOWN && (lo < 0 || lt == ot || lt == TY_NIL) && (hi < 0 || ht == ot || ht == TY_NIL) &&
          (lo < 0 || hi < 0 || lt == TY_NIL || ht == TY_NIL ||
           cplan_implied_target(c, id, ty_is_object(lt) ? lo : hi, ty_object_class(ot), "<=>", 0, NULL) >= 0))
        return TY_OBJ_RANGE;
    }
    /* (1.0..3.0): a BOUNDED range with both endpoints float lowers to the
       distinct sp_FloatRange type. A finite mixed int/float range (1..3.0)
       stays on the ordinary int TY_RANGE path, which serves it well (its
       #to_a, #sum and #cover? are all right there and its iteration is the
       integer one CRuby performs).
       An infinite begin needs the Float representation. An infinite
       end fits the Integer walk with its Float endpoint retained. */
    if (lo >= 0 && hi >= 0 && lt == TY_FLOAT && ht == TY_FLOAT)
      return TY_FLOAT_RANGE;
    /* A FLOAT begin with an Integer end (1.5..5) is a Float range too: it
       cannot be iterated from a Float in CRuby either, and the integer
       representation truncated the begin, which every reader then answered
       (#3896). The mirror case (1..5.5) keeps the integer representation --
       CRuby does iterate it -- and its end readers answer the literal. */
    if (lo >= 0 && hi >= 0 && lt == TY_FLOAT && ht == TY_INT)
      return TY_FLOAT_RANGE;
    /* A Float begin before an end only known at run time (a boxed value,
       which may be nil): (f..x). The integer representation truncated the
       begin and read a nil end as 0. Such a range is never iterated in
       CRuby, whatever the end turns out to be, so the Float representation
       loses nothing; its end decides at run time whether the range is
       endless. A boxed begin before a Float end may hold an Integer that
       CRuby does iterate from, and keeps the integer representation. */
    if (lo >= 0 && hi >= 0 && lt == TY_FLOAT && ht == TY_POLY)
      return TY_FLOAT_RANGE;
    /* A Float bound beside an absent or nil one -- (1.5..), (..2.5),
       (1.5..nil), (nil..2.5) -- is a half-open Float range. The integer
       representation truncated the Float bound: (1.5..) inspected as
       "1..9223372036854775807" and (..2.5).include?(2.2) answered false. */
    {
      int lo_open = lo < 0 || lt == TY_NIL;
      int hi_open = hi < 0 || ht == TY_NIL;
      if ((lt == TY_FLOAT && hi_open) || (ht == TY_FLOAT && lo_open))
        return TY_FLOAT_RANGE;
    }
    /* Only when the BEGIN is the infinite one: `(2..Float::INFINITY)` is the
       canonical lazy source and its integer enumeration is what the fused
       pipeline walks, so that shape keeps the int representation. */
    if (lo >= 0 && hi >= 0 &&
        (ty_is_int_or_float(lt)) && (ty_is_int_or_float(ht)) &&
        infer_endpoint_is_infinite(c, lo))
      return TY_FLOAT_RANGE;
    /* A range that only matches (mark_match_ranges) compares a Float bound
       as written, which only the Float representation holds. */
    if (nt_int(nt, id, "match_only", 0) && (lt == TY_FLOAT || ht == TY_FLOAT) &&
        (lo < 0 || ty_is_int_or_float(lt)) && (hi < 0 || ty_is_int_or_float(ht)))
      return TY_FLOAT_RANGE;
    /* ("a".."e"): both endpoints strings -> the distinct sp_StrRange, so a
       range held in a variable stays a Range rather than materializing into
       its element array (#3064). An endless ("a"..) or beginless (.."e") one
       is a String range too, its missing bound a nil (NULL) endpoint. */
    if ((lo >= 0 || hi >= 0) && (lo < 0 || lt == TY_STRING) && (hi < 0 || ht == TY_STRING))
      return TY_STR_RANGE;
    /* ... and so is a String beside a nil end, written (nil.."e") or a value
       typed nil (an ivar nothing sets, a method answering nil): that end is
       the open bound, where an Integer range read the String as a number */
    if ((lt == TY_STRING && hi >= 0 && ht == TY_NIL) || (ht == TY_STRING && lo >= 0 && lt == TY_NIL))
      return TY_STR_RANGE;
    /* A String beside a boxed end is a String range too: the boxed end can
       only be a String or nil in CRuby, anything else being its ArgumentError
       (sp_srange_new_box checks it at run time). */
    if ((lt == TY_STRING && ht == TY_POLY) || (lt == TY_POLY && ht == TY_STRING))
      return TY_STR_RANGE;
    /* Ends that are both boxed, or one boxed beside an absent or nil one
       (`a[0]..a[1]` over a mixed Array): only the values at run time tell an
       Integer, Float or String range apart. The integer representation read
       a String as a number ("a" as 0), so the Range is boxed and
       sp_range_new_box picks its kind. A boxed end beside an Integer or
       Float one keeps the Integer representation: every end CRuby accepts
       there is a number or nil, and a String is its ArgumentError
       (sp_range_num_end). So do one that indexes an Array or a String
       (index_of, mark_match_ranges), whose ends must be Integers, an
       endless one asked its size (size_recv), Infinity, and every one under
       --int-overflow=promote, where every Integer slot is boxed and the
       Integer representation is what keeps a Range of them fast. An end
       that reads an element of a container of boxed values can be a
       String in promote mode too (range_end_reads_poly_elem), so such a
       Range stays boxed. */
    {
      int lo_open = lo < 0 || lt == TY_NIL;
      int hi_open = hi < 0 || ht == TY_NIL;
      /* (:a..:e), (:a..), (x..:e): a Range of Symbols, which
         sp_range_new_box builds as a String Range of their names (sym); a
         Symbol beside anything but a Symbol or nil is its ArgumentError. */
      if (lt == TY_SYMBOL || ht == TY_SYMBOL) return TY_POLY;
      /* (false..), (..true), (x..y) of booleans: a Range of objects
         (sp_range_new_box), where the Integer representation read them
         as 0 and 1; true beside false is its ArgumentError. */
      if (lt == TY_BOOL || ht == TY_BOOL) return TY_POLY;
      /* ({a: 1}..h), ([1]..[2]): a Range of Hashes or Arrays, a Range of
         objects too (sp_range_new_box), whose ends must compare */
      if (ty_is_hash(lt) || ty_is_hash(ht) || ty_is_array(lt) || ty_is_array(ht)) return TY_POLY;
      if (((lt == TY_POLY && (hi_open || ht == TY_POLY)) || (ht == TY_POLY && lo_open)) &&
          (!g_promote_mode || range_end_reads_poly_elem(c, lo) || range_end_reads_poly_elem(c, hi) ||
           range_end_no_number(c, lo) || range_end_no_number(c, hi)) &&
          !range_indexes_seq(c, id) &&
          !(hi < 0 && nt_int(nt, id, "size_recv", 0)))
        return TY_POLY;
    }
    return TY_RANGE;
  }
  /* A splat inside an array literal (`[*0..10]`, `[*arr]`) contributes the
     element type of the splatted collection, so the literal stays a typed
     array instead of widening to poly_array. The value returned here is the
     would-be element type, which the ArrayNode arm unifies in. */
  if (nk == NK_SplatNode) {
    int inner = nt_ref(nt, id, "expression");
    if (inner < 0) return TY_UNKNOWN;
    NodeKind ik = nt_kind(nt, inner);
    if (nt_int(nt, inner, "splat_value", 0)) return TY_POLY_ARRAY;
    if (ik == NK_RangeNode) {
      int lo = nt_ref(nt, inner, "left");
      return (lo >= 0 && infer_type(c, lo) == TY_STRING) ? TY_STRING : TY_INT;
    }
    TyKind it = infer_type(c, inner);
    if (ty_is_array(it)) return ty_array_elem(it);
    return TY_POLY;
  }
  if (nk == NK_LambdaNode)              return TY_PROC;
  /* an assignment expression evaluates to the assigned value -- but codegen
     lowers `x = expr` to `({ lv_x = ...; lv_x; })`, so the chain value IS the
     slot. Return the local's slot type (when known) so a chained `a = b = expr`
     boxes consistently with the slot, mirroring the ivar-write rule below.
     A handle slot's write, like its read, is the String face. */
  if (nk == NK_LocalVariableWriteNode) {
    const char *lwn = nt_str(nt, id, "name");
    Scope *lws = comp_scope_of(c, id);
    LocalVar *lwv = lwn ? scope_local(lws, lwn) : NULL;
    if (lwv && lwv->type != TY_UNKNOWN) return lwv->type;
    return infer_type(c, nt_ref(nt, id, "value"));
  }
  if (nk == NK_InstanceVariableWriteNode ||
      nk == NK_InstanceVariableOrWriteNode ||
      nk == NK_InstanceVariableAndWriteNode ||
      nk == NK_InstanceVariableOperatorWriteNode) {
    /* expression evaluates to the ivar slot's type (same as a read): codegen
       lowers `@a = expr` to `({ iv_a = ...; iv_a; })`, so the chain value IS the
       slot, and inference must match to keep `@x = @a = expr` boxing consistent. */
    const char *nm = nt_str(nt, id, "name");
    Scope *s = comp_scope_of(c, id);
    /* inside an instance_eval/exec splice the ivar belongs to the rebound
       receiver class: the block's own (ie_class_of), whose slot the store
       writes (emit_expr's write takes it first), else an_ie_class_id where
       the block scope has no class_id */
    int wcls = ie_class_of(c, id) >= 0 ? ie_class_of(c, id) : s->class_id >= 0 ? s->class_id : an_ie_class_id;
    /* ... and on a boxed receiver, the slot of each class it can hold, as a
       read there answers */
    TyKind pw;
    if (nm && ie_poly_ivar_ty(c, id, nm, 0, &pw)) return pw;
    /* a toplevel method's `@x ||= v` / `@x &&= v` / `@x += v` answers the
       Toplevel slot, which the value alone does not type (`(@a ||= []) << 1`,
       a boxed `@i += 1` read back as the slot); so does a plain write of an
       untyped value (`y = (@a = [])`, where a later write made the slot a
       poly array), and of a typed Array the slot holds as the general Array
       (`k.v = @w = [1, 2]` with @w widened: the store converts it, and the
       value handed on is that one Array) */
    if (wcls < 0 && !s->is_cmethod && id < c->node_cap && c->node_cbody[id] < 0) {
      int tl = c->toplevel_class;
      int tiv = tl >= 0 && nm ? comp_ivar_index(&c->classes[tl], nm) : -1;
      TyKind tt = tiv >= 0 ? ivar_value_ty(&c->classes[tl], tiv) : TY_UNKNOWN;
      TyKind vt = nk == NK_InstanceVariableWriteNode ? infer_type(c, nt_ref(nt, id, "value")) : TY_UNKNOWN;
      if (tt != TY_UNKNOWN && (vt == TY_UNKNOWN || (tt == TY_POLY_ARRAY && ty_is_array(vt)))) return tt;
    }
    /* a class or module body's own ivar: the class's slot, which the store
       there writes (the civ_ static) */
    if (wcls < 0 && !s->is_cmethod && id < c->node_cap && c->node_cbody[id] >= 0)
      wcls = c->node_cbody[id];
    if (wcls < 0) return infer_type(c, nt_ref(nt, id, "value"));
    ClassInfo *ci = &c->classes[wcls];
    int iv = nm ? comp_ivar_index(ci, nm) : -1;
    /* an ivar only nil is written to has no slot (it holds nothing): the
       write answers its value, the nil (`def root = @root ||= nil`, which
       typed the method void and its caller's `root.nil?` unknown)
       (register_locals now gives `@x ||= v` a slot, so this is mostly the `&&=` form) */
    /* (an instance method's only: a class body's ivar is the class's own) */
    if (iv < 0 && nk != NK_InstanceVariableOperatorWriteNode && s->class_id >= 0 && !s->is_cmethod &&
        infer_type(c, nt_ref(nt, id, "value")) == TY_NIL && !infer_ivar_slot_below(c, wcls, nm))
      return TY_NIL;
    /* An ivar store has the semantic type of a read from the slot. */
    return ivar_value_ty(ci, iv);
  }
  if (nk == NK_LocalVariableOperatorWriteNode) {
    const char *nm2 = nt_str(nt, id, "name");
    Scope *s2 = comp_scope_of(c, id);
    LocalVar *lv2 = nm2 ? scope_local(s2, nm2) : NULL;
    TyKind ct2 = lv2 ? lv2->type : TY_UNKNOWN;
    TyKind vt2 = infer_type(c, nt_ref(nt, id, "value"));
    /* a String handle local's value is its String face, as its read
       is: the operator answers a new String (`s += x`) */
    if (ty_is_string(ct2)) return TY_STRING;
    if (ty_is_numeric(ct2) && (ty_is_numeric(vt2) || vt2 == TY_POLY))
      return infer_op_assign_type(c, ct2, id);
    /* `cmd += ["-c", dir]` with elements of another kind than the local's
       (a String Array and a boxed one): the concatenation answers a poly
       Array, as `cmd = cmd + [...]` does, and the local widens to hold it */
    { const char *bop2 = nt_str(nt, id, "binary_operator");
      if (bop2 && sp_streq(bop2, "+") && ty_is_array(ct2) &&
          (ty_is_array(vt2) || vt2 == TY_POLY_ARRAY) && vt2 != ct2)
        return TY_POLY_ARRAY; }
    return ct2 != TY_UNKNOWN ? ct2 : vt2;
  }
  if (nk == NK_LocalVariableOrWriteNode || nk == NK_LocalVariableAndWriteNode) {
    const char *nm = nt_str(nt, id, "name");
    Scope *s = comp_scope_of(c, id);
    LocalVar *lv = nm ? scope_local(s, nm) : NULL;
    /* (a handle slot is the String face, as for the plain write) */
    TyKind ct = lv ? lv->type : TY_UNKNOWN;
    return an_unify_value(c, ct, nt_ref(nt, id, "value"));
  }

  if (nk == NK_LocalVariableReadNode) {
    /* a `return .. if p.nil?`-guarded param read: the non-nil type (#1661) */
    if (comp_nilnarrow_of(c, id) != TY_UNKNOWN) return comp_nilnarrow_of(c, id);
    const char *nm = nt_str(nt, id, "name");
    Scope *s = comp_scope_of(c, id);
    /* A kept &block reads as the Proc-or-NULL value passed by the caller. */
    if (nm && s && s->blk_param && s->blk_param[0] && sp_streq(nm, s->blk_param)
        && !s->yields)
      return TY_PROC;
    LocalVar *lv = nm ? scope_local(s, nm) : NULL;
    /* an UNMARKED read of a (phase-3-promoted) mutable string demotes to the
       plain string type: ordinary consumers see the copy-read value exactly
       as before promotion (#3227) */
    if (lv) {
      TyKind lt = lv->type;
      /* Reset-and-re-derive leaves a local UNKNOWN until its own write is
         reached, so a read that precedes it in node order answered UNKNOWN and
         the enclosing unify dropped the arm: `v = if c then 9 else (t = s.upcase; t) end`
         typed v Integer, and the String was converted into an int slot. The
         previous round's answer is the honest one to carry here; hoisting the
         same write out of the arm already gave the right type, which is what
         made the defect depend on node order rather than on the program. */
      /* Only a CONCRETE carry. A stale poly would widen where the old
         behaviour let the other arm's concrete type stand, and that is a
         direction this must not move in: two optcarrot float locals went from
         sp_float to sp_RbVal on it. UNKNOWN is what those sites answered
         before, so declining leaves them exactly as they were.
         A read in the value of a write to its own local (`t = t.alias(n)`)
         carries a poly too: the local is poly because of what that write
         answered over the concrete carry, and declining it dropped the
         write, narrowed the local, carried the concrete type again and
         widened it again, every other round to the cap. */
      /* (an unknown local reads otherwise in the write round than out of
         it, below, which no owner tells apart: such an answer is the
         program's) */
      if (lt == TY_UNKNOWN && !lv->is_param && !lv->is_block_param) IMEMO_DEP_GLOBAL();
      if (lt == TY_UNKNOWN && g_infer_write_round && !lv->is_param &&
          !lv->is_block_param && (TyKind)lv->gc_root != TY_UNKNOWN &&
          ((TyKind)lv->gc_root != TY_POLY || lv == c->an.infer_self_write))
        return (TyKind)lv->gc_root;
      /* (not left UNKNOWN where no carry answers: a hold a desugar writes just ahead of its one read, `(__ugrp = y; __ugrp.m)`, read so took the call for no method's, and the round after for every method_missing's, two rounds to the period) */
      if (lt == TY_UNKNOWN && g_infer_write_round && !lv->is_param && !lv->is_block_param) {
        int w = lr_sole_prior_write(c, id, s, nm);
        if (w >= 0) return infer_type(c, nt_ref(nt, w, "value"));
      }
      return lt;
    }
    return TY_UNKNOWN;
  }
  if (nk == NK_GlobalVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    /* $stdin is the IO handle over the C stdin stream (gets/read/tty?/... via
       the TY_IO dispatch). $stdout/$stderr keep their dedicated AST-shape
       emission arm and stay untyped here. */
    if (nm && (sp_streq(nm, "$stdin") || sp_streq(nm, "$stdout") ||
               sp_streq(nm, "$stderr"))) {
      /* a stream the program stores a non-IO into (a StringIO) reads as
         what its slot holds: the standard stream until the first store */
      if (std_stream_boxed(c, nm)) return TY_POLY;
      return TY_IO;   /* the C stream handles (#2818) */
    }
    /* predefined punctuation globals: $/ defaults to "\n"; $! / $; / $, read nil */
    if (nm && sp_streq(nm, "$/")) return TY_STRING;
    if (nm && sp_streq(nm, "$\\")) return TY_STRING;
    if (nm && sp_streq(nm, "$-i")) return TY_STRING;   /* nil (NULL) unless -i or a write set it */   /* nil (NULL) until assigned */
    /* the Process::Status of the last child waited for, NULL (nil) before
       any; it was an Integer, and `$?.exitstatus` raised NoMethodError */
    if (nm && sp_streq(nm, "$?")) return TY_PROCESS_STATUS;
    if (nm && sp_streq(nm, "$$")) return TY_INT;   /* the process id, Process.pid */
    if (nm && (is_program_name_global(nm))) return TY_STRING;
    if (is_loaded_features_global(nm)) return TY_STR_ARRAY;   /* sp_get_loaded_features() */
    if (is_load_path_global(nm)) return TY_STR_ARRAY;         /* sp_get_load_path() */
    if (is_errinfo_gvar_name(nm)) return TY_EXCEPTION;  /* the exception being handled, or nil (NULL) outside a rescue */
    if (nm && (sp_streq(nm, "$;") || sp_streq(nm, "$,"))) return TY_NIL;
    /* regex match globals: $~ is the last MatchData (NULL = nil); the
       text back-references are nullable strings */
    if (nm && sp_streq(nm, "$~")) return TY_MATCHDATA;
    if (nm && (sp_streq(nm, "$&") || sp_streq(nm, "$`") ||
               sp_streq(nm, "$'") || sp_streq(nm, "$+"))) return TY_STRING;
    const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
    LocalVar *lv = rn ? comp_gvar(c, rn) : NULL;
    /* A global the program never assigns reads nil (the interpreter's own
       flags, false) and is held boxed: it is that from the first round, so
       an && / || or a condition around the read is not typed by its other
       side alone (`backtrace && $DEBUG` cached Boolean, then read the box). */
    if (lv && lv->type == TY_UNKNOWN && !gvar_has_write(c, rn)) return TY_POLY;
    /* a global whose slot is an sp_String * handle reads as a String, as a
       local's or an ivar's does */
    return lv ? (repr_of_slot(c, lv).handle ? TY_STRING : lv->type) : TY_UNKNOWN;
  }
  if (nk == NK_GlobalVariableOperatorWriteNode) {
    /* `$g += v` evaluates to the updated value (the local/ivar op-write forms
       above already do; #1484). */
    const char *nm = nt_str(nt, id, "name");
    const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
    LocalVar *lv = rn ? comp_gvar(c, rn) : NULL;
    TyKind ct = lv ? lv->type : TY_UNKNOWN;
    TyKind vt = infer_type(c, nt_ref(nt, id, "value"));
    /* a global written only by op-writes takes no type from them (each
       keeps the slot's own), so its slot is boxed: nil until one runs */
    if (lv && ct == TY_UNKNOWN && gvar_only_op_written(c, rn)) return TY_POLY;
    if (ct == TY_STRING || (lv && repr_of_slot(c, lv).handle)) return TY_STRING;   /* a handle slot */
    /* a Bignum slot: the value read back is the slot's, a Bignum */
    if (ct == TY_BIGINT) return TY_BIGINT;
    if (ty_is_numeric(ct) && ty_is_numeric(vt))
      return (ct == TY_FLOAT || vt == TY_FLOAT) ? TY_FLOAT : TY_INT;
    return ct != TY_UNKNOWN ? ct : vt;
  }
  if (nk == NK_GlobalVariableWriteNode || nk == NK_GlobalVariableOrWriteNode || nk == NK_GlobalVariableAndWriteNode) {
    /* `$g = v` evaluates to the stored value, which codegen reads back from
       the slot -- the slot's type, as for the ivar and cvar writes above */
    /* `$g ||= v` evaluates to the slot after the guarded write */
    const char *nm = nt_str(nt, id, "name");
    const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
    LocalVar *lv = rn ? comp_gvar(c, rn) : NULL;
    TyKind ct = lv ? lv->type : TY_UNKNOWN;
    if (lv && repr_of_slot(c, lv).handle) return TY_STRING;   /* a handle slot reads as a String */
    return ct != TY_UNKNOWN ? ct : infer_type(c, nt_ref(nt, id, "value"));
  }
  if (nk == NK_ConstantWriteNode) {
    /* `A = v` as a value: the constant, read back after the write. Not for a
       constant the value form leaves out (comp_const_write_valued) */
    LocalVar *lv = comp_const_at(c, id);
    if (comp_const_write_valued(lv)) return lv->type;
  }
  if (nk == NK_ConstantReadNode) {
    const char *nm = const_key_at(c, id);
    LocalVar *lv = nm ? comp_const(c, nm) : NULL;
    /* a registered constant whose type never settled (e.g. an anonymous
       Struct class assignment) must not shadow the class-table fallbacks
       below -- Pt = Struct.new(:x) reads as the class value, not unknown */
    /* a constant whose slot is an sp_String * handle reads as a String */
    if (lv && repr_of_slot(c, lv).handle) return TY_STRING;
    /* a class alias read as the class it names (a receiver, a kind query's or a
       `when`'s builtin): the class, as codegen reads it (emit_constant_value) */
    if (lv && const_alias_reads_as_class(c, id)) return TY_CLASS;
    if (lv && lv->type != TY_UNKNOWN) return lv->type;
    /* `include Math` exposes bare PI/E as Float constants (#2600): a fact
       of the whole program, read for the memo as one */
    if (!lv && nm && (sp_streq(nm, "PI") || sp_streq(nm, "E"))) {
      IMEMO_DEP_GLOBAL();
      if (c->has_include_math) return TY_FLOAT;
    }
    if (is_engine_string_const(nm)) return TY_STRING;
    if (nm && sp_streq(nm, "RUBY_PATCHLEVEL")) return TY_INT;
    if (nm && sp_streq(nm, "ARGV")) { IMEMO_DEP_GLOBAL(); return c->argv_type; }
    if (nm && sp_streq(nm, "ARGF")) return TY_ARGF;
    if (nm && is_env_const(nm) && !comp_const(c, "ENV")) return TY_ENV;
    /* STDOUT/STDERR/STDIN are IO handles wrapping the C standard streams, so
       puts/print/write/flush -- and gets/read/tty? for STDIN -- route through
       the existing TY_IO dispatch. */
    if (nm && (sp_streq(nm, "STDOUT") || sp_streq(nm, "STDERR") ||
               sp_streq(nm, "STDIN"))) return TY_IO;
    if (nm && const_node_class_index(c, id) >= 0) return TY_CLASS;
    if (nm && is_builtin_class_name(nm)) return TY_CLASS;
    /* an exception class with no cls_id of its own (SystemCallError,
       LoadError) is still a first-class Class value, carried by name */
    if (nm && is_builtin_exception_name(nm)) return TY_CLASS;
    return TY_UNKNOWN;
  }
  if (nk == NK_DefinedNode) return TY_STRING;  /* a label string, or nil (NULL) */
  if (nk == NK_NumberedReferenceReadNode) return TY_STRING;  /* $1..$9: capture, or nil (NULL) */
  if (nk == NK_BackReferenceReadNode) return TY_STRING;  /* $&/$`/$'/$~/$+: nullable string */
  { TyKind r; if (infer_constant_path(c, id, nt, nk, &r)) return r; }
  if (nk == NK_SelfNode) {
    int binding = nt_int(nt, id, "ie_rself", 0);
    if (!g_self_raw && binding) {
      if (binding == IE_RSELF_INHERITED && ie_class_eval_target(c, id) >= -1) return TY_CLASS;
      return TY_POLY;
    }
    if (nt_int(nt, id, "main_self", 0)) return TY_POLY;   /* main, a boxed Object (#4926): a split on self names it */
    if (sclass_self_target(c, id) >= 0) return TY_CLASS;
    if (ie_class_eval_target(c, id) >= -1) return TY_CLASS;
    Scope *s = comp_scope_of(c, id);
    int self_cls = s->class_id;
    /* inside a class method, bare `self` is the Class object (#2443) --
       unless an instance_eval/exec block there rebinds it to an object */
    if (self_cls >= 0 && s->is_cmethod) {
      int iec = ie_class_of(c, id);
      if (iec < -1) return TY_POLY;
      if (iec < 0) return TY_CLASS;
      self_cls = iec;
    }
    /* `self` inside an instance_eval/exec block is the rebound receiver, in an
       instance method of another class too: a box where it may be one of
       several (as in a class method above) */
    if (self_cls >= 0 && !s->is_cmethod && ie_class_of(c, id) < -1) return TY_POLY;
    if (self_cls >= 0 && !s->is_cmethod && ie_class_of(c, id) >= 0) self_cls = ie_class_of(c, id);
    if (self_cls < 0) self_cls = (an_ie_class_id >= 0) ? an_ie_class_id : ie_class_of(c, id);
    /* a statement of a class or module body: the class object itself */
    if (self_cls < 0 && self_class_body(c, id) >= 0) return TY_CLASS;
    if (self_cls < 0) return TY_POLY;   /* main, a boxed Object (#4926), or a boxed receiver */
    return infer_builtin_self(c, self_cls);
  }
  if (nk == NK_InstanceVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    Scope *s = comp_scope_of(c, id);
    int cls_id = (s->class_id >= 0) ? s->class_id : an_ie_class_id;
    if (cls_id < 0) cls_id = ie_class_of(c, id);
    /* an instance_eval/exec body in a method reads the receiver's ivar */
    if (ie_class_of(c, id) >= 0) cls_id = ie_class_of(c, id);
    /* ... and on a boxed receiver, the ivar of each class it can hold */
    TyKind pr;
    if (nm && ie_poly_ivar_ty(c, id, nm, 1, &pr)) return pr;
    /* a block or a proc written in a class or module body reads the body
       class's own slot (the civ_ static), as the write rule above and the
       read emitter take it; left to the Toplevel's, a lambda kept in a
       class body for a define_method read its `@datetime` untyped */
    if (cls_id < 0 && !s->is_cmethod && id < c->node_cap && c->node_cbody && c->node_cbody[id] >= 0)
      cls_id = c->node_cbody[id];
    if (cls_id < 0) cls_id = c->toplevel_class;
    if (cls_id < 0) return TY_UNKNOWN;
    ClassInfo *ci = &c->classes[cls_id];
    int iv = nm ? comp_ivar_index(ci, nm) : -1;
    if (iv < 0) {
      /* an instance_eval/exec body reads its receiver's: one the receiver's
         class never writes is nil there, in a method too (emit_expr) */
      int ie = ie_class_of(c, id) >= 0 || (s->class_id < 0 && an_ie_class_id >= 0);
      for (int k = ci->parent; ie && nm && k >= 0; k = c->classes[k].parent)
        if (comp_ivar_index(&c->classes[k], nm) >= 0) ie = 0;
      return ie && nm ? TY_NIL : TY_UNKNOWN;
    }
    /* an ivar the program never sets reads nil: left to the slot, it read
       unknown, the slot fell to poly after the fixpoint (its storage), and
       the poly widened what it was passed to (`self.class.new(@size)`). A
       slot a declaration types keeps that type. */
    if ((ty_is_untyped(ci->ivar_types[iv])) &&
        !class_ivar_pinned(ci, nm) && ivar_never_set_in(c, nm, cls_id)) return TY_NIL;
    /* an UNMARKED read of a shared-mutable string slot demotes to the plain
       string type (copy-read), mirroring the local-read demotion (#3227) */
    return ci->ivar_types[iv];
  }
  if (nk == NK_ClassVariableReadNode) {
    /* a body-level read in a (reopened) class body: the body's class
       (holder_of_node) */
    HolderRef h;
    if (!holder_of_node(c, id, &h) || h.idx < 0) return TY_UNKNOWN;
    /* a class variable whose slot is an sp_String * handle reads as a
       String */
    if (h.r.handle) return TY_STRING;
    return c->classes[h.cid].cvar_types[h.idx];
  }
  if (nk == NK_ClassVariableOperatorWriteNode || nk == NK_ClassVariableWriteNode ||
      nk == NK_ClassVariableOrWriteNode || nk == NK_ClassVariableAndWriteNode) {
    /* `@@x op= v` / `@@x = v` / `@@x ||= v` / `@@x &&= v` write the cvar and yield
       the stored value, which the codegen coerces to the cvar's slot type (poly
       when widened under promote) -- so the expression's type is the cvar's, not
       v's. (For a non-widened cvar this equals v's type, so default mode is
       unchanged.) */
    HolderRef h;
    if (holder_of_node(c, id, &h) && h.idx >= 0)
      return h.r.handle ? TY_STRING : c->classes[h.cid].cvar_types[h.idx];
    return infer_type(c, nt_ref(nt, id, "value"));
  }
  if (nk == NK_IndexOrWriteNode || nk == NK_IndexAndWriteNode ||
      nk == NK_IndexOperatorWriteNode) {
    /* all three yield the slot's (post-write) value, so the expression's type
       is the slot type -- op-write included (`a[i] += x` used as a value, e.g.
       the tail of a block whose proc result is consumed). */
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) return TY_UNKNOWN;
    TyKind rt = infer_type(c, recv);
    if (ty_is_array(rt)) return ty_array_elem(rt);
    if (ty_is_hash(rt)) return ty_hash_val(rt);
    return TY_POLY;
  }
  if (nk == NK_ParenthesesNode) return an_paren_ty(c, id);
  if (nk == NK_StatementsNode) {
    int n = 0;
    const int *b = nt_arr(nt, id, "body", &n);
    return n > 0 ? infer_type(c, b[n - 1]) : TY_NIL;
  }
  if (nk == NK_CaseNode) {
    /* value = unify of each when's body; a missing else means a no-match
       falls through to nil */
    int nw = 0; const int *whens = nt_arr(nt, id, "conditions", &nw);
    int else_c = nt_ref(nt, id, "else_clause");
    TyKind r = TY_UNKNOWN;
    int live = 0, lone = -1;
    for (int w = 0; w < nw; w++) {
      int st = nt_ref(nt, whens[w], "statements");
      if (stmts_diverge(c, st)) continue;
      r = ty_unify(r, an_branch_ty(c, st));
      live++, lone = st;
    }
    if (else_c >= 0) {
      int st = nt_ref(nt, else_c, "statements");
      if (!stmts_diverge(c, st)) r = ty_unify(r, an_branch_ty(c, st)), live++, lone = st;
    }
    if (live == 1 && else_c >= 0) r = an_lone_arm_ty(c, lone);
    if (else_c < 0) r = ty_unify(r, TY_NIL);
    return r;
  }
  if (nk == NK_CaseMatchNode) {
    /* case X; in PATTERN; ... -- value = unify of each arm's body (+ else). */
    int nw = 0; const int *conds = nt_arr(nt, id, "conditions", &nw);
    int else_c = nt_ref(nt, id, "else_clause");
    TyKind r = TY_UNKNOWN;
    for (int w = 0; w < nw; w++) {
      int st = nt_ref(nt, conds[w], "statements");
      if (stmts_diverge(c, st)) continue;
      r = ty_unify(r, an_branch_ty(c, st));
    }
    if (else_c >= 0) {
      int st = nt_ref(nt, else_c, "statements");
      if (!stmts_diverge(c, st)) r = ty_unify(r, an_branch_ty(c, st));
    }
    return r;
  }
  if (nt_is_cond_kind(nk)) return infer_if_unless(c, id, nk);
  if (nk == NK_ElseNode) {
    int s = nt_ref(nt, id, "statements");
    return s >= 0 ? infer_type(c, s) : TY_NIL;
  }
  /* (#10930) a site of a container alias group allocates the kind its
     group's names hold, joined with its own */
  if ((nk == NK_ArrayNode || nk == NK_HashNode || nk == NK_CallNode) && id < c->ctr_site_cap && c->ctr_site_kind_of &&
      c->ctr_site_kind_of[id] != TY_UNKNOWN && id != g_ctr_site_natural) {
    int save = g_ctr_site_natural;
    g_ctr_site_natural = id;
    TyKind nat = infer_uncached(c, id);
    g_ctr_site_natural = save;
    TyKind want = c->ctr_site_kind_of[id];
    /* (a group's walk sets are wider than its types: an Array site keeps
       only an Array kind, a Hash site a Hash kind; Array.new and Hash.new
       by the kind they answer) */
    int arr = nk == NK_ArrayNode || (nk == NK_CallNode && ty_is_array(nat));
    int hsh = nk == NK_HashNode || (nk == NK_CallNode && ty_is_hash(nat));
    if (arr ? !ty_is_array(want) : hsh ? !ty_is_hash(want) : 1) return nat;
    return ctr_site_join(nat, want);
  }
  if (nk == NK_ArrayNode) return infer_array_literal(c, id);
  if (nt_is_hash_kind(nk)) {
    int n = 0;
    const int *els = nt_arr(nt, id, "elements", &n);
    if (n == 0) {
      if (infer_empty_hash_reopen(c, id) != TY_UNKNOWN) return TY_POLY_POLY_HASH;
      /* a bare `{}` used directly as a hash block-method receiver dispatches as
         the STR_POLY hash (mirrors the empty-array-receiver mark) (#2336). */
      if (c->empty_hash_recv && id < c->node_cap && c->empty_hash_recv[id])
        /* (unless a store through what holds it needs the general one: the
           general Hash answers those methods too, and a String-keyed one
           took a Symbol key as a NULL String, `def mk = {}; mk[:x] = 1`) */
        return c->hash_want && c->hash_want[id] == TY_POLY_POLY_HASH ? TY_POLY_POLY_HASH : TY_STR_POLY_HASH;
      /* an empty literal whose use context fixes a variant (compared against a
         hash-typed peer) adopts it, so both sides share a representation and
         the comparison is a real content check (#3040). */
      /* A literal that is ALSO passed to a user method has to be wide enough
         for whatever the callee writes, which the key context cannot see. The
         arg rule therefore wins over the key context rather than the other way
         round: narrowing here left the caller's `{}` and the callee's
         parameter naming different C structs for the same object (#3386). */
      int eh_arg = c->empty_hash_arg && id < c->node_cap && c->empty_hash_arg[id];
      if (eh_arg) return TY_POLY_POLY_HASH;
      if (c->hash_want && id < c->node_cap && ty_is_hash(c->hash_want[id]))
        return c->hash_want[id];
      /* an argument of a call whose receiver is boxed (`[l, 1][0].call({}, 2)`)
         goes to code the run time picks, which no use here describes: the
         general Hash, which every callee may read and fill. Not a write
         (`obj.map = {}`): each class's store builds the empty container at
         its own attribute's kind, and the write answers the one stored */
      const int *par = nt_parents((NodeTable *)nt);
      int pa = par ? par[id] : -1, pc = pa >= 0 && nt_kind(nt, pa) == NK_ArgumentsNode ? par[pa] : -1;
      if (pc >= 0 && nt_kind(nt, pc) == NK_CallNode && nt_ref(nt, pc, "arguments") == pa &&
          !is_writer_name(nt_str(nt, pc, "name"))) {
        int rv = nt_ref(nt, pc, "receiver");
        if (rv >= 0 && infer_type(c, rv) == TY_POLY) return TY_POLY_POLY_HASH;
      }
      return TY_UNKNOWN;
    }
    /* A literal whose local is later given a key of another type has to hold
       both, exactly as a mixed-key literal does (#3927). */
    if (c->hash_want && id < c->node_cap && c->hash_want[id] == TY_POLY_POLY_HASH)
      return TY_POLY_POLY_HASH;
    TyKind kt = TY_UNKNOWN, vt = TY_UNKNOWN;
    int empty_spread = 0;
    TyKind spread_ty = TY_UNKNOWN;   /* a typed hash spread in, when there is one */
    int spread_mixed = 0;            /* spreads of two typed variants */
    for (int k = 0; k < n; k++) {
      NodeKind ak = nt_kind(nt, els[k]);
      if (ak == NK_AssocSplatNode) {
        /* `{ **h, ... }`: merge the spread source's key/value types so the
           rebuilt literal keeps a concrete typed-hash variant instead of
           erasing to UNKNOWN. */
        int src = nt_ref(nt, els[k], "value");
        TyKind sh = src >= 0 ? infer_type(c, src) : TY_UNKNOWN;
        /* `**{}` spreads nothing, so it leaves the key/value types alone */
        int nsrc = -1;
        if (sh == TY_UNKNOWN && src >= 0 && nt_kind(nt, src) == NK_HashNode) nt_arr(nt, src, "elements", &nsrc);
        if (nsrc == 0) { empty_spread = 1; continue; }
        /* A local that only ever holds nil is boxed once inference is done
           (the TY_NIL backstop), and its spread merges at run time into the
           hash of any key, as a poly source's does. Read as spreading nothing
           until then, the literal settled on its pairs' variant -- a String
           to Integer hash -- and the parameter it bound took that type, which
           the merged hash then was not: `m(1, "s" => 2, **h)` with `h = nil`
           did not compile into `def m(*r, a)`, and crashed once splatted. */
        if (sh == TY_NIL && src >= 0 && nt_kind(nt, src) == NK_LocalVariableReadNode) sh = TY_POLY;
        /* nor does an operand of another class: nil carries no keywords, and
           `**true`, `**1` or an object without #to_hash raise CRuby's
           TypeError where they stand (a slot that may be nil, only when it
           is not). A boxed operand, or an object that may still answer
           #to_hash through method_missing, is known only at run time. */
        if (!ty_is_hash(sh) && sh != TY_POLY && sh != TY_UNKNOWN && sh != TY_VOID &&
            !(ty_is_object(sh) && (ty_object_class(sh) < 0 ||
              cplan_implied_target(c, els[k], src, ty_object_class(sh), "to_hash", 0, NULL) >= 0 ||
              cplan_implied_target(c, els[k], src, ty_object_class(sh), "method_missing", 0, NULL) >= 0))) {
          empty_spread = 1;
          continue;
        }
        if (ty_is_hash(sh)) {
          kt = ty_unify(kt, ty_hash_key(sh));
          vt = ty_unify(vt, ty_hash_val(sh));
          if (spread_ty != TY_UNKNOWN && spread_ty != sh) spread_mixed = 1;
          spread_ty = sh;
        }
        else if (sh == TY_POLY || (ty_is_unknown_or_void(sh) && nk == NK_KeywordHashNode &&
                 nt_kind(nt, comp_parent_map(c)[id]) == NK_ArrayNode)) {
          /* A keyword spread in an Array also takes the boxed merge when
             its operand has no result type (raise or an unresolved call).
             The operand still runs at this element, if reached. */
          kt = ty_unify(kt, TY_POLY);
          vt = ty_unify(vt, TY_POLY);
        }
        else {
          return TY_UNKNOWN;  /* unresolved or non-hash splat */
        }
        continue;
      }
      if (ak != NK_AssocNode) return TY_UNKNOWN;
      {
        int knode = nt_ref(nt, els[k], "key");
        TyKind kt_elem = infer_type(c, knode);
        if (kt_elem == TY_NIL) kt_elem = TY_POLY;   /* a nil key keeps the hash poly-keyed (see the value below) */
        /* so does an Integer or Float key that can be nil (nil out of band:
           a typed key slot has no nil) */
        if ((ty_is_int_or_float(kt_elem)) && nullable_int_value(c, knode)) kt_elem = TY_POLY;
        /* ... and a String key a nil the program writes reaches (a String
           slot holds nil as NULL, which a String-keyed Hash has no room for) */
        if (kt_elem == TY_STRING && nil_fact_written(c, knode)) kt_elem = TY_POLY;
        kt = ty_unify(kt, kt_elem);
      }
      int vnode = nt_ref(nt, els[k], "value");
      TyKind vt_elem = infer_type(c, vnode);
      /* an Integer or Float value that can be nil keeps the hash poly-valued */
      if ((ty_is_int_or_float(vt_elem)) && nullable_int_value(c, vnode)) vt_elem = TY_POLY;
      /* A nested hash/array literal whose element kind is unresolved (a bare
         `{}` or `[]`) is still a non-scalar value; treat it as poly so the
         outer hash promotes to a poly-valued variant rather than erasing the
         whole hash to UNKNOWN (which would reject `{ "k" => [] }`). */
      if (vt_elem == TY_UNKNOWN) {
        NodeKind vnode_k = nt_kind(nt, vnode);
        if ((nt_is_hash_kind(vnode_k) ||
                         vnode_k == NK_ArrayNode))
          vt_elem = TY_POLY;
        /* So is a call of a name no class of the program or builtin defines
           (`{ K => arg.to_gid_uri }` under `arg.respond_to?(:to_gid_uri)`):
           it raises NoMethodError where it runs, and no value of its comes
           to settle the type. Through a local or in an Array literal it
           already compiled; here the whole literal went UNKNOWN (#15455). */
        else if (vnode_k == NK_CallNode) {
          const char *vm = nt_str(nt, vnode, "name");
          if (vm && !any_method_named(c, vm)) vt_elem = TY_POLY;
        }
      }
      if (vt_elem == TY_NIL) vt_elem = TY_POLY;   /* a nil value keeps the hash poly-valued (see the array literal) */
      /* a value stored as the shared handle settles the
         hash in its poly form, whose boxes hold the handle (#6765) */
      vt = ty_unify(vt, vt_elem);
    }
    /* symbol keys -> SymPolyHash (boxed values), regardless of value type */
    if (kt == TY_SYMBOL) return TY_SYM_POLY_HASH;
    TyKind hv = ty_hash_of(kt, vt);
    /* No scalar (key,val) variant: the value is poly-stored (a nested hash/
       array/object, or a mix). The key type still selects the hash variant --
       string keys stay a str-keyed poly hash rather than collapsing to a
       fully-poly-keyed one, so the literal matches a `Hash[String, untyped]`
       (StrPolyHash) parameter without a layout-mismatching pointer cast. */
    if (hv == TY_UNKNOWN && vt != TY_UNKNOWN) hv = kt == TY_STRING ? TY_STR_POLY_HASH : TY_POLY_POLY_HASH;
    /* A typed hash spread in merges directly only into a literal of its own
       variant; the hash of any key and value merges every variant at run
       time. `{**h, "s" => nil}` with `h = {"s" => 2}` came out a String-keyed
       poly hash, which a String-to-Integer one cannot be merged into, and was
       refused -- a lambda's keywords, `f.call(**h, "s" => nil)`, too. */
    if (hv != TY_UNKNOWN && spread_ty != TY_UNKNOWN && (spread_mixed || spread_ty != hv))
      return TY_POLY_POLY_HASH;
    /* A literal a constant or a global is assigned, whose `[]=` stores
       widened the slot to the poly-valued Hash of the literal's key
       (fold_named_slot_evidence), is built as that Hash: the slot and the
       literal are one Hash */
    if (hv != TY_UNKNOWN && c->hash_want && id < c->node_cap && ty_is_hash(c->hash_want[id]) &&
        c->hash_want[id] != hv && ty_hash_val(c->hash_want[id]) == TY_POLY &&
        ty_hash_key(c->hash_want[id]) == ty_hash_key(hv))
      return c->hash_want[id];
    if (hv != TY_UNKNOWN) return hv;
    /* keyword arguments are symbol-keyed */
    if (empty_spread && kt == TY_UNKNOWN) return nk == NK_KeywordHashNode ? TY_SYM_POLY_HASH : TY_POLY_POLY_HASH;
    return hv;
  }
  if (nk == NK_DefNode) return TY_SYMBOL;  /* `def` evaluates to :name */
  if (nk == NK_CallOrWriteNode || nk == NK_CallAndWriteNode)
    return infer_conditional_attr_write(c, id);
  if (nk == NK_NextNode) {
    /* `next v` produces the BLOCK's value: its type is v's type (nil when
       bare). Leaving it untyped made a yield whose block ends in `next v`
       infer nil, so the delivered value was discarded at the call site. */
    int nvc; const int *nv = nt_call_args(nt, id, &nvc);
    if (nvc > 0) {
      NodeKind ak = nt_kind(nt, nv[0]);
      /* `next *x` delivers the splat-built ARRAY (the SplatNode arm above
         answers with the ELEMENT type, for array-literal splices). */
      if (ak == NK_SplatNode) return TY_POLY_ARRAY;
      return infer_type(c, nv[0]);
    }
    return TY_NIL;
  }
  { TyKind r; if (infer_yield_node(c, id, nt, nk, &r)) return r; }
  if (nt_is_super_kind(nk)) return infer_super(c, id);
  if (nt_is_logical_op_kind(nk)) {
    int lnd = nt_ref(nt, id, "left"), rnd = nt_ref(nt, id, "right");
    TyKind lt = infer_type(c, lnd);
    TyKind rt = infer_type(c, rnd);
    if (lt == TY_BOOL && rt == TY_BOOL) return TY_BOOL;
    /* An empty `[]` / `{}` on the right carries no element type of its own, so
       it caches UNKNOWN and ty_unify() drops it, answering the LEFT's type.
       That is what typed `true && []` as BOOL: the array construction was
       then emitted into a bool slot, which the C compiler met as a
       pointer/integer mismatch and, for an Integer left, refused outright.
       Give the literal the container type it is before unifying.

       With a nil (or not-yet-typed) left the answer is the container itself
       rather than the union: `nil_valued || []` is the nil-guard fallback,
       where the literal is the value the expression yields and unifying it
       with nil typed the whole thing nil, so `.size` on it raised
       NoMethodError (#3462). An empty `{}` whose slot's key writes chose its
       variant is the same fallback. */
    if (ty_is_hash(rt) && (lt == TY_NIL || lt == TY_UNKNOWN) && an_empty_container_kind(c, rnd) == 2)
      return rt;
    if (rt == TY_UNKNOWN && rnd >= 0) {
      NodeKind rk = nt_kind(nt, rnd);
      int rn = 0;
      if (rk == NK_ArrayNode) {
        nt_arr(nt, rnd, "elements", &rn);
        if (rn == 0 && an_empty_array_takes(c, rnd, lt)) return lt;
        if (rn == 0) rt = TY_POLY_ARRAY;
      }
      else if (rk == NK_HashNode) {
        nt_arr(nt, rnd, "elements", &rn);
        if (rn == 0) rt = TY_STR_POLY_HASH;
      }
      if (rt != TY_UNKNOWN && (lt == TY_NIL || lt == TY_UNKNOWN))
        return lt == TY_UNKNOWN && an_empty_container_disagrees(an_empty_operand_kind(c, lnd), rt) ? TY_POLY : rt;
      /* `Array.new` / `Hash.new` are as untyped as the literals: the nil-guard
         fallback of `||` is the container, and beside a left of another kind
         the answer boxes */
      if (rt == TY_UNKNOWN) {
        if (an_empty_array_takes(c, rnd, lt)) return lt;
        int ek = an_empty_container_kind(c, rnd);
        if (ek && nk == NK_OrNode && (lt == TY_NIL || lt == TY_UNKNOWN)) {
          /* the variant the slot's key writes chose (mark_empty_hash_key_ctx) */
          if (ek == 2 && c->hash_want && rnd < c->node_cap && ty_is_hash(c->hash_want[rnd]))
            return c->hash_want[rnd];
          return ek == 1 ? TY_POLY_ARRAY : TY_STR_POLY_HASH;
        }
        if (an_empty_container_disagrees(ek, lt)) return TY_POLY;
      }
    }
    /* The same literal on the left (`[] || 1`, `{}.itself || K.new`) was
       dropped the same way: the answer took the right's type, and the
       container was emitted into its slot */
    if (lt == TY_UNKNOWN && lnd >= 0) {
      int l = empty_container_copy_recv(c, lnd, NULL);
      int lk = an_empty_operand_kind(c, lnd);
      if (an_empty_array_takes(c, l >= 0 ? l : lnd, rt)) return rt;
      if (an_empty_container_disagrees(lk, rt) || (lk && rt == TY_NIL)) return TY_POLY;
    }
    return ty_unify(lt, rt);  /* value form: a || b -> common type */
  }
  if (nk == NK_BeginNode) {
    /* value = body value unified with each rescue handler's value. With an
       `else` clause the else's value REPLACES the body's on success, so the
       else is the value source; the body's divergence still counts, since a
       body that raises never reaches the else. Typed from the body alone,
       `begin; :sym; rescue; else; false; end` held false in a Symbol slot and
       read it back as symbol number 0. */
    int body = nt_ref(nt, id, "statements");
    int else_c = nt_ref(nt, id, "else_clause");
    int else_st = else_c >= 0 ? nt_ref(nt, else_c, "statements") : -1;
    int vsrc = else_st >= 0 ? else_st : body;
    TyKind r = vsrc >= 0 ? infer_type(c, vsrc) : TY_NIL;
    if (else_c >= 0 && else_st < 0) r = TY_NIL;   /* an empty else is the value: nil */
    /* a value source whose last statement is a `return` leaves the method:
       the begin has no value of its own (not an unsettled one). Not a
       method's own body (`def m ... ensure ... end`): what the method
       answers is followed through that body. */
    if (vsrc >= 0 && !begin_is_def_body(c, id)) {
      int rn = 0; const int *rb = nt_arr(nt, vsrc, "body", &rn);
      if (rb && rn > 0 && nt_kind(nt, rb[rn - 1]) == NK_ReturnNode) r = TY_VOID;
    }
    TyKind body_t = r;
    /* a body whose last statement is a bare raise diverges: the begin's value
       comes from the rescue arms alone, so their type must not widen (#2739),
       and an else never runs (an_begin_else_dead) */
    if (an_begin_else_dead(c, id)) r = TY_VOID;
    /* An empty container body reads UNKNOWN for want of an element type, not
       because it diverges. Left as "no value" the begin took the handler's
       type alone, and the array pointer went into an sp_int slot (#3496).
       It carries a value, so the two arms are a union: poly. */
    if (r == TY_UNKNOWN && vsrc >= 0) {
      int bn2 = 0; const int *bs2 = nt_arr(nt, vsrc, "body", &bn2);
      if (bs2 && bn2 > 0 && an_empty_container_kind(c, bs2[bn2 - 1])) r = TY_POLY;
    }
    /* A body that carries a value of a type not settled yet is not the same as
       a body that carries none: taking the handler's type alone made the whole
       begin an Integer when the body answered an array whose local had not been
       typed at this point in the walk, and the array was coerced into an int
       slot (#3708). Stay UNKNOWN and let a later round settle it. */
    if (r == TY_UNKNOWN && vsrc >= 0) {
      int bn3 = 0; const int *bs3 = nt_arr(nt, vsrc, "body", &bn3);
      /* only for a local read: its slot is typed by a write that comes later
         in the walk, so within this round it reads UNKNOWN however concrete it
         really is. Anything else that answers UNKNOWN here genuinely has no
         value, and the handler's type is the right answer for it. */
      if (bs3 && bn3 > 0 && nt_kind(nt, bs3[bn3 - 1]) == NK_LocalVariableReadNode)
        return TY_UNKNOWN;
      /* A call ON such a local reads UNKNOWN for the same reason: `a << 2`
         answers the array `a`, whose slot the write earlier in this very body
         types only later in the walk. Taking the handler's type made the whole
         begin a Class, and the boxed value was assigned to an sp_Class (#3867).
         The two arms are a union, so poly is the honest answer -- and it is
         also right for the unresolved call this shape covers, whose raise
         leaves only the handler's (boxed-compatible) value. */
      if (bs3 && bn3 > 0 && nt_kind(nt, bs3[bn3 - 1]) == NK_CallNode) {
        int lrcv = nt_ref(nt, bs3[bn3 - 1], "receiver");
        if (lrcv >= 0 && nt_kind(nt, lrcv) == NK_LocalVariableReadNode) r = TY_POLY;
      }
    }
    int have = !ty_is_unknown_or_void(r);
    for (int rs = nt_ref(nt, id, "rescue_clause"); rs >= 0; rs = nt_ref(nt, rs, "subsequent")) {
      int st = nt_ref(nt, rs, "statements");
      TyKind at = st >= 0 ? infer_type(c, st) : TY_NIL;
      /* the same on the handler side: an empty container arm carries a value */
      if (at == TY_UNKNOWN && st >= 0) {
        int an2 = 0; const int *as2 = nt_arr(nt, st, "body", &an2);
        if (as2 && an2 > 0 && an_empty_container_kind(c, as2[an2 - 1])) at = TY_POLY;
      }
      if (ty_is_unknown_or_void(at)) continue;  /* this arm diverges too */
      r = have ? ty_unify(r, at) : at;
      have = 1;
    }
    return have ? r : body_t;
  }
  if (nk == NK_CallNode) {
    TyKind t = infer_call(c, id);
    /* `*obj` read as `obj.to_a` (desugar_splat_to_a): an answer that may be
       no Array is checked, and nil spreads the object itself, so the splat
       takes the Array that check builds (emit_splat_to_a_check_wrap) */
    if (nt_int(nt, id, "splat_to_a", 0) && t != TY_UNKNOWN && !ty_is_array(t)) return TY_POLY_ARRAY;
    return t;
  }

  if (nk == NK_RescueModifierNode) {
    int e = nt_ref(nt, id, "expression");
    int r = nt_ref(nt, id, "rescue_expression");
    TyKind et = e >= 0 ? infer_type(c, e) : TY_NIL;
    TyKind rt = r >= 0 ? infer_type(c, r) : TY_NIL;
    /* a diverging expression (raise, a void writer) yields only the rescue
       arm's value: its type stands. A still-UNRESOLVED try (a mid-fixpoint
       estimate) is different -- committing to the rescue arm's concrete type
       here let a local pin to sp_Class while the try later settled on Integer
       (#3130). Answer the boxed union until the try resolves; if it never
       does (the NoMethodError gate's raise-all token), poly still holds the
       rescue arm's value correctly. */
    /* a try that answers its nil (rescue_try_answers_nil: a literal nil, a
       loop, a yield whose block answers nil, `(x if c)`, ...) is a value,
       nil beside the rescue's: the join the arms of an `if` make (a slot
       that cannot hold a nil, a Range or a bool, is boxed). A Range or
       boolean rescue arm took that nil as its own `0..0`/false. */
    if (et == TY_NIL && !ty_is_unknown_or_void(rt) && rescue_try_answers_nil(c, e)) return ty_unify(et, rt);
    if (ty_is_nil_or_void(et)) return rt;
    /* a KNOWN diverging form never produces a try value however the fixpoint
       settles, nor does a call the owner raises for, whose placeholder is
       boxed (cplan_diverges): the rescue arm is the lone arm (an_lone_arm_ty) */
    if (cplan_diverges(c, e, -1, -1)) return an_lone_arm_ty(c, r);
    if (et == TY_UNKNOWN) {
      /* an empty container carries a value; the union of the two arms is poly */
      if (an_empty_container_kind(c, e)) return TY_POLY;
      return (ty_is_unknown_or_void(rt)) ? rt : TY_POLY;
    }
    return an_unify_value(c, et, r);
  }

  /* MultiWriteNode as expression: value is the RHS array. */
  if (nk == NK_MultiWriteNode) {
    int v = nt_ref(nt, id, "value");
    TyKind vt = infer_type(c, v);
    /* an empty `[]` there is built as a poly array (mark_empty_array_operands) */
    if (vt == TY_UNKNOWN && nt_kind(nt, v) == NK_ArrayNode) {
      int en = 0; nt_arr(nt, v, "elements", &en);
      if (en == 0) return TY_POLY_ARRAY;
    }
    return vt;
  }

  return TY_UNKNOWN;
}

/* Where node `id`, just typed `t`, got a degraded type from: the slot's why
   for a read of a local or parameter, the callee's return for a call bound
   to a user def whose return degraded, else the first child carrying a
   degraded type (the tail statement, for a body), else the node itself --
   the poly was born here. -1 when `t` is not degraded. One rule at the one
   place every node's type lands, rather than a note at each of the rules
   that answer poly (#4509: node-origin, not slot-based). */
/* The value of ivar write `wid` when it writes `nm` in class `cid` and that
   value's type is degraded; -1 otherwise. */
static int why_ivar_write_of(Compiler *c, int wid, const char *nm, int cid) {
  const NodeTable *nt = c->nt;
  const char *wn = nt_str(nt, wid, "name");
  if (!wn || !sp_streq(wn, nm)) return -1;
  Scope *ws = comp_scope_of(c, wid);
  if (!ws || ws->class_id != cid) return -1;
  int v = nt_ref(nt, wid, "value");
  return ty_degraded(comp_ntype_settled(c, v)) ? v : -1;
}

static int why_node_origin(Compiler *c, int id, TyKind t) {
  if (!ty_degraded(t)) return -1;
  const NodeTable *nt = c->nt;
  NodeKind nk = nt_kind(nt, id);
  if (nk == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    Scope *s = comp_scope_of(c, id);
    LocalVar *lv = (nm && s) ? scope_local(s, nm) : NULL;
    if (lv && ty_degraded(lv->type) && lv->why.node >= 0 && lv->why.node != id) return lv->why.node;
    return id;
  }
  if (nk == NK_StatementsNode) {
    int n = 0; const int *body = nt_arr(nt, id, "body", &n);
    if (body && n > 0 && ty_degraded(comp_ntype_settled(c, body[n - 1]))) return body[n - 1];
  }
  if (nk == NK_CallNode) {
    /* a call bound to a user def whose return degraded: the value it
       returns. The receiver: none (self), an object, or a constant naming
       a class or module (a singleton method). */
    int recv = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    /* Mutex#synchronize answers its block's value: the block's last
       statement, where that is degraded */
    if (name && sp_streq(name, "synchronize") && recv >= 0 && comp_ntype_settled(c, recv) == TY_MUTEX) {
      int sblk = nt_ref(nt, id, "block");
      int sbd = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode ? nt_ref(nt, sblk, "body") : -1, sbn = 0;
      const int *sbb = sbd >= 0 ? nt_arr(nt, sbd, "body", &sbn) : NULL;
      if (sbn > 0 && ty_degraded(comp_ntype_settled(c, sbb[sbn - 1]))) return sbb[sbn - 1];
    }
    /* so does File.open's (file_open_answer_block) */
    if (file_open_answer_block(c, id) >= 0) {
      int fbd = nt_ref(nt, nt_ref(nt, id, "block"), "body"), fbn = 0;
      const int *fbb = fbd >= 0 ? nt_arr(nt, fbd, "body", &fbn) : NULL;
      if (fbn > 0 && ty_degraded(comp_ntype_settled(c, fbb[fbn - 1]))) return fbb[fbn - 1];
    }
    if (name && (recv < 0 || !ty_degraded(comp_ntype_settled(c, recv)))) {
      int cid = -1, want_cm = 0;
      if (ty_is_object(comp_ntype_settled(c, recv))) cid = ty_object_class(comp_ntype_settled(c, recv));
      else if (recv >= 0 && (nt_is_const_ref_kind(nt_kind(nt, recv)))) {
        const char *cn = key_name(c, recv);
        cid = cn ? const_node_class_index(c, recv) : -1; want_cm = 1;
      }
      else if (recv < 0) { Scope *cs = comp_scope_of(c, id); cid = cs ? cs->class_id : -1; want_cm = cs ? cs->is_cmethod : 0; }
      for (int si = 1; si < c->nscopes; si++) {
        Scope *m = &c->scopes[si];
        if (!m->name || m->def_node < 0 || !sp_streq(m->name, name)) continue;
        if (m->class_id != cid || (m->is_cmethod != 0) != (want_cm != 0)) continue;
        if (ty_degraded(m->ret) && m->ret_why.node >= 0) return m->ret_why.node;
        break;
      }
    }
  }
  if (nk == NK_InstanceVariableReadNode) {
    /* an instance variable is typed from its writes: the first write of the
       name, in this class, whose value is degraded; the read itself when no
       write is (the ivar's kind is the writes' meeting, or a rule's) */
    const char *nm = nt_str(nt, id, "name");
    Scope *rs = comp_scope_of(c, id);
    int cid = rs ? rs->class_id : -1;
    if (nm) {
      /* the writes of the name: through the shared index (a hash bucket,
         so the name is still checked) while the scope index is frozen --
         the passes that own the fixpoint -- and by the scan elsewhere,
         where the index would rebuild on every ask */
      if (comp_scope_index_is_frozen()) {
        int best = -1, best_w = -1;   /* the bucket is not in table order: the first write is the lowest id */
        for (int r = ivw_shared_first(c, nm); r >= 0; r = ivw_shared_next(r)) {
          int wid = ivw_shared_node(r);
          if (nt_kind(nt, wid) != NK_InstanceVariableWriteNode) continue;
          if (best_w >= 0 && wid > best_w) continue;
          int v = why_ivar_write_of(c, wid, nm, cid);
          if (v >= 0) { best = v; best_w = wid; }
        }
        if (best >= 0) return best;
      }
      else {
        NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, wid) {
          int v = why_ivar_write_of(c, wid, nm, cid);
          if (v >= 0) return v;
        }
      }
    }
    return id;
  }
  /* the first child carrying a degraded type -- among the children the
     node's own type is derived from: an `if`'s, `while`'s or `case`'s
     predicate and a `when`'s conditions decide which arm, not what the
     arm is worth, and a poly there is not where this poly came from */
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) {
    int ch = nt_ref_at(nt, id, i);
    const char *rk = nt_ref_key_at(nt, id, i);
    if (rk && !strcmp(rk, "predicate")) continue;
    if (ch != id && ty_degraded(comp_ntype_settled(c, ch))) return ch;
  }
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    const char *ak = nt_arr_key_at(nt, id, i);
    if (ak && !strcmp(ak, "conditions")) continue;
    int an = 0; const int *ids = nt_arr_at(nt, id, i, &an);
    for (int k = 0; k < an; k++) {
      int ch = ids[k];
      if (ch != id && ty_degraded(comp_ntype_settled(c, ch))) return ch;
    }
  }
  return id;
}

/* Does the program make a bare Object (`Object.new`)? Asked once. */
int an_program_news_object(Compiler *c) {
  static const Compiler *memo_c = NULL;
  static int memo = -1;
  if (memo_c == c && memo >= 0) return memo;
  const NodeTable *nt = c->nt;
  int found = 0;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0 && !found; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode || !nt_name_is(nt, n, SYM_NEW)) continue;
    int r = nt_ref(nt, n, "receiver");
    found = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && key_name(c, r) &&
            sp_streq(key_name(c, r), "Object");
  }
  memo_c = c; memo = found;
  return found;
}

/* The nodes infer_type answered as an Array subclass instance's Array
   (ary_operand, #7449): the emitter casts each to that Array. */
void an_ary_viewed_mark(Compiler *c, int id) {
  if (id >= c->ary_viewed_cap) {
    int cap = c->node_cap > id ? c->node_cap : id + 1;
    c->ary_viewed = sp_xrealloc(c->ary_viewed, (size_t)cap);
    memset(c->ary_viewed + c->ary_viewed_cap, 0, (size_t)(cap - c->ary_viewed_cap));
    c->ary_viewed_cap = cap;
  }
  c->ary_viewed[id] = 1;
}
int an_ary_viewed(Compiler *c, int id) { return id >= 0 && id < c->ary_viewed_cap && c->ary_viewed[id]; }

/* The nodes --int-overflow=promote holds boxed that would be a Rational
   (infer_type), which codegen may still render as an sp_Rational: emit_expr
   boxes those (sp_promote_rat_box). */
static unsigned char *g_rat_boxed;
static int g_rat_boxed_cap;
static void an_rat_boxed_mark(int id) {
  if (id >= g_rat_boxed_cap) {
    int cap = g_rat_boxed_cap ? g_rat_boxed_cap : 1024;
    while (cap <= id) cap *= 2;
    unsigned char *p = sp_xrealloc(g_rat_boxed, (size_t)cap);
    memset(p + g_rat_boxed_cap, 0, (size_t)(cap - g_rat_boxed_cap));
    g_rat_boxed = p; g_rat_boxed_cap = cap;
  }
  g_rat_boxed[id] = 1;
}
int an_rat_boxed(int id) { return id >= 0 && id < g_rat_boxed_cap && g_rat_boxed[id]; }
/* Is node n a Rational: one typed so, or one --int-overflow=promote holds
   boxed (an_rat_value)? infer reads it through infer_type, codegen through
   its settled type. */
static int an_rat_operand(Compiler *c, int n, int infer) {
  TyKind t = infer ? infer_type(c, n) : comp_ntype(c, n);
  return t == TY_RATIONAL || (t == TY_POLY && an_rat_value(c, n));
}

/* A runtime limit can be nil. Converting it to Float before the
   walk has checked for an open end would raise instead. */
/* Evaluate a computed limit before the stride, then check the stride
   before converting the limit. The boxed walk keeps those operations
   separate and treats a computed nil as an open limit. */
int an_float_step_dynamic_limit(Compiler *c, int id) {
  int n;
  const int *av = nt_call_args(c->nt, id, &n);
  if (!n || nt_kind(c->nt, av[0]) == NK_NilNode) return 0;
  TyKind limit = comp_ntype(c, av[0]);
  return !ty_is_numeric(limit) && limit != TY_RATIONAL;
}

/* An Integer's step(limit[, step]) with a Rational limit or step and no
   Float among them: it walks the boxed sequence a Rational receiver walks,
   so `1.step(3, 1r/2)` yields 1, (3/2), (2/1), ... In the Integer loop the
   step 1/2 was the sp_int 0. A nil limit (no end) is left to the endless
   walk.
   A boxed limit or step whose kind is known only at run time (`s = 1;
   s = s + 0.5`, a parameter called with 1 and with 0.5) walks boxed too:
   the walk turns into CRuby's Float walk when one is a Float, where the
   Integer loop cut 1.5 to 1 and 0.5 to 0. Under --int-overflow=promote
   too: an Integer local boxed there is still typed an Integer, so only a
   value of no known kind walks boxed. A nil limit (no end) with such a
   step and a block walks boxed too, as does a Rational or wide stride
   with no limit. */
int an_int_step_boxed(Compiler *c, int id, int infer) {
  const NodeTable *nt = c->nt;
  int sc; const int *sv = nt_call_args(nt, id, &sc);
  if (sc < 1 || sc > 2) return 0;
  int bn = nt_ref(nt, id, "block");
  int blk = bn >= 0 && nt_kind(nt, bn) == NK_BlockNode;
  int open = nt_kind(nt, sv[0]) == NK_NilNode;
  if (open && !blk) return 0;
  TyKind limit = TY_UNKNOWN, stride = sc == 1 ? TY_INT : TY_UNKNOWN;
  int rat = 0, flt = 0, poly = 0;
  for (int k = 0; k < sc; k++) {
    if (nt_kind(nt, sv[k]) == NK_NilNode) continue;
    TyKind t = infer ? infer_type(c, sv[k]) : comp_ntype(c, sv[k]);
    if (k == 0) limit = t;
    else stride = t;
    if (t == TY_FLOAT) flt = 1;
    else if (an_rat_operand(c, sv[k], infer)) rat = 1;
    else if (t == TY_POLY) poly = 1;
  }
  /* Without a limit only the machine Integer pair stays Integer.
     The boxed walk converts a Rational or a wide stride to Float. */
  if (blk && !open && ty_is_nil_or_void(limit)) return 1;
  if (open && stride == TY_BIGINT) return 1;
  /* With an Integer stride and a block, an infinite Float limit yields
     Integers and a finite one yields Floats. Let the boxed walk decide
     at run time unless the literal is finite (1e400 parses as INFINITY). */
  if (blk && limit == TY_FLOAT && stride == TY_INT) {
    if (nt_kind(nt, sv[0]) != NK_FloatNode) return 1;
    const char *v = nt_content(nt, sv[0]);
    if (v && (sp_streq(v, "INFINITY") || sp_streq(v, "-INFINITY"))) return 1;
  }
  /* (without a block, a boxed limit stays with emit_step_boxed_limit: a
     nil one there is an endless Enumerator, and it takes a boxed step) */
  if (!blk && poly && !rat && limit == TY_POLY) return 0;
  return poly || (rat && !flt);
}

/* An Integer Range's step(r) with a Rational r (a literal's bounds both
   Integers, as written): it walks the boxed sequence from the begin,
   (1..2).step(1r/2) yielding 1, (3/2), (2/1). An endless Range is left to
   its Enumerator.
   A boxed step whose kind is known only at run time walks boxed too: the
   walk turns into CRuby's Float walk when it holds a Float, where the
   Integer walk read 0.5 as the step 0. */
int an_range_step_rat(Compiler *c, int id, int infer) {
  const NodeTable *nt = c->nt;
  int sc; const int *sv = nt_call_args(nt, id, &sc);
  /* an Integer step (or none) over a Range that may keep a Float end walks
     boxed too: over the Float end CRuby yields Floats */
  { int rv = nt_ref(nt, id, "receiver");
    if (sc <= 1 && rv >= 0 && (sc == 0 || (infer ? infer_type(c, sv[0]) : comp_ntype(c, sv[0])) == TY_INT) &&
        an_range_may_fend(c, rv) && !range_lit_endless(c, rv)) {
      int rg = comp_core_class(c, CORE_RANGE);
      int mi = rg >= 0 ? comp_method_in_chain(c, rg, "step", NULL) : -1;
      if (!(mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
            !nt_int(nt, c->scopes[mi].def_node, "node_bi", 0))) return 1;
    } }
  if (sc != 1) return 0;
  if (!an_rat_operand(c, sv[0], infer) &&
      (infer ? infer_type(c, sv[0]) : comp_ntype(c, sv[0])) != TY_POLY) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || range_lit_endless(c, recv)) return 0;
  /* a program's own Range#step is not this walk */
  int rg = comp_core_class(c, CORE_RANGE);
  int mi = rg >= 0 ? comp_method_in_chain(c, rg, "step", NULL) : -1;
  if (mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
      !nt_int(nt, c->scopes[mi].def_node, "node_bi", 0)) return 0;
  int rn = nt_paren_single(nt, recv);
  if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode) {
    int lo = nt_ref(nt, rn, "left"), hi = nt_ref(nt, rn, "right");
    if (lo < 0 || hi < 0) return 0;
    for (int k = 0; k < 2; k++) {
      int e = k ? hi : lo;
      if ((infer ? infer_type(c, e) : comp_ntype(c, e)) != TY_INT) return 0;
    }
  }
  return 1;
}

/* Is node n a Rational --int-overflow=promote holds boxed: one infer_type
   boxed (an_rat_boxed), or the read of a local or an instance variable
   whose every write is one. A parameter, or a slot written any other way,
   is not known to be. */
static int an_rat_value_d(Compiler *c, int n, int depth);
static int an_rat_op_own(Compiler *c, const char *cls, const char *op);
static int an_int_literal(const NodeTable *nt, int n) {
  return vp_one(nt, n, VPS_NONE | VP_PARENS_ONLY, &n) == VP1_NODE && nt_kind(nt, n) == NK_IntegerNode;
}
/* Arithmetic on a boxed Rational is one too: `1r / 2`, `x * 5` with x a
   Rational, `-x`. Infer typed the call TY_POLY (the boxed op), so it had
   no an_rat_boxed mark, and `1.step(3, 1r / 2)` walked a step of 0. The
   other operand is an Integer literal or a Rational as well: a Float would
   make a Float, an unknown value maybe one. */
static int an_rat_arith(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int recv = nt_ref(nt, n, "receiver");
  if (!nm || recv < 0 || nt_ref(nt, n, "block") >= 0) return 0;
  int ac; const int *av = nt_call_args(nt, n, &ac);
  /* (the operands are asked first: the program's own operator is looked
     up only for arithmetic that would otherwise be a Rational's) */
  if (sp_streq(nm, "-@") || sp_streq(nm, "+@"))
    return ac == 0 && an_rat_value_d(c, recv, depth + 1) && !an_rat_op_own(c, "Rational", nm);
  if (ac != 1) return 0;
  int bin = sp_streq(nm, "+") || sp_streq(nm, "-") || sp_streq(nm, "*") || sp_streq(nm, "/") || sp_streq(nm, "quo");
  int pw = sp_streq(nm, "**");
  if (!bin && !pw) return 0;
  int rr = an_rat_value_d(c, recv, depth + 1);
  int ai = an_int_literal(nt, av[0]);
  int rat;
  /* Rational ** Integer is a Rational; ** a Rational may be a Float */
  if (pw) rat = rr && ai;
  else {
    int ar = !ai && an_rat_value_d(c, av[0], depth + 1);
    int ri = !rr && an_int_literal(nt, recv);
    rat = (rr && (ai || ar)) || (ar && ri);
  }
  return rat && !an_rat_op_own(c, "Rational", nm) && !an_rat_op_own(c, "Integer", nm);
}
/* The slot key of a local's holder lv read or written at node n: the scope
   whose locals hold it (the node's own first; a block's read of an outer
   local is the outer scope's), or -1. An ivar's key is its class. */
static int an_rat_local_key(Compiler *c, const LocalVar *lv, int n) {
  Scope *own = comp_scope_of(c, n);
  if (own && lv >= own->locals && lv < own->locals + own->nlocals) return (int)(own - c->scopes);
  for (int si = 0; si < c->nscopes; si++)
    if (lv >= c->scopes[si].locals && lv < c->scopes[si].locals + c->scopes[si].nlocals) return si;
  return -1;
}
/* Is the local (local != 0) or instance variable `name` whose slot key is
   `key` written some way the VS_WRITE chain does not hold: `x += v`,
   `x ||= v`, `x, y = ...`? Such a slot may hold anything, so it is no
   Rational. A rewrite whose slot cannot be resolved counts for every slot
   of its name. */
typedef struct { const char *name; int local, key, next; } AnRatRewrite;
typedef struct AnRatRewriteCache {
  NtStamp stamp;
  int ready, nscopes, ie_class_id;
  unsigned ie_cls_ver;
  AnRatRewrite *rw;
  int nn, cap;
  int *head;
  int hcap;
} AnRatRewriteCache;
static int an_rat_slot_rewritten(Compiler *c, int local, const char *name, int key) {
  if (!c->an_rat_rw) {
    c->an_rat_rw = sp_xcalloc(1, sizeof *c->an_rat_rw);
    c->an_rat_rw->nscopes = -1;
    c->an_rat_rw->ie_class_id = -2;
  }
  AnRatRewriteCache *rc = c->an_rat_rw;
  const NodeTable *nt = c->nt;
  int cur_ie = holder_ie_class_id();
  /* NtStamp with renames: CallNode name swaps leave variable-write nodes
     unchanged, avoiding per-call rebuilds. Key also on active
     instance_eval/exec class context so ivar write keys stay valid. */
  if (!rc->ready || rc->nscopes != c->nscopes || rc->ie_class_id != cur_ie ||
      rc->ie_cls_ver != c->ie_map.cls_ver || !nt_stamp_holds(nt, rc->stamp, 1)) {
    rc->stamp = nt_stamp(nt); rc->ready = 1; rc->nscopes = c->nscopes;
    rc->ie_class_id = cur_ie; rc->ie_cls_ver = c->ie_map.cls_ver; rc->nn = 0;
    static const NodeKind ks[] = {
      NK_LocalVariableOperatorWriteNode, NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode,
      NK_LocalVariableTargetNode, NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableOrWriteNode,
      NK_InstanceVariableAndWriteNode, NK_InstanceVariableTargetNode };
    for (size_t i = 0; i < sizeof ks / sizeof *ks; i++)
      NT_FOREACH_KIND(nt, ks[i], w) {
        const char *wn = nt_str(nt, w, "name");
        if (!wn) continue;
        int wl = i < 4, wk = -1;
        HolderRef hw;
        if (holder_of_node(c, w, &hw))
          wk = wl ? (hw.lv ? an_rat_local_key(c, hw.lv, w) : -1) : hw.cid;
        SP_VEC_ENSURE(rc->rw, rc->cap, rc->nn + 1, 16);
        rc->rw[rc->nn++] = (AnRatRewrite){ wn, wl, wk, -1 };
      }
    int need = 64;
    while (need < rc->nn * 2) need *= 2;
    if (need > rc->hcap) {
      rc->head = (int *)sp_xrealloc(rc->head, sizeof(int) * (size_t)need);
      rc->hcap = need;
    }
    if (rc->hcap > 0) memset(rc->head, -1, sizeof(int) * (size_t)rc->hcap);
    unsigned mask = (unsigned)(rc->hcap - 1);
    for (int i = 0; i < rc->nn; i++) {
      unsigned b = (sp_strhash(rc->rw[i].name) ^ (unsigned)rc->rw[i].local) & mask;
      rc->rw[i].next = rc->head[b];
      rc->head[b] = i;
    }
  }
  if (rc->nn == 0) return 0;
  unsigned b = (sp_strhash(name) ^ (unsigned)local) & (unsigned)(rc->hcap - 1);
  for (int i = rc->head[b]; i >= 0; i = rc->rw[i].next)
    if (rc->rw[i].local == local && (rc->rw[i].key < 0 || rc->rw[i].key == key) && sp_streq(rc->rw[i].name, name)) return 1;
  return 0;
}
/* A program's own Rational (or Integer) operator answers what it likes. (A
   `class Rational` reopen lands on Object.) */
static int an_rat_op_own1(Compiler *c, const char *cls, const char *op) {
  int ci = comp_builtin_class_named(c, cls);
  int mi = ci >= 0 ? comp_method_in_chain(c, ci, op, NULL) : -1;
  return mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
         !nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0);
}
static int an_rat_op_own(Compiler *c, const char *cls, const char *op) {
  return an_rat_op_own1(c, cls, op) || an_rat_op_own1(c, "Object", op);
}
int an_rat_value(Compiler *c, int n) {
  if (n < 0) return 0;
  /* Every base case of an_rat_value_d requires either a promote-boxed Rational
     node (g_rat_boxed_cap > 0) or a `to_r` / `rationalize` call in the AST. */
  if (!g_rat_boxed_cap && an_calls_named_first(c, "to_r") < 0 &&
      an_calls_named_first(c, "rationalize") < 0) return 0;
  return an_rat_value_d(c, n, 0);
}
/* `x.to_r` / `x.rationalize`: a Rational in each mode, boxed because x may
   hold a big one (unless the program defines the conversion itself) */
static int an_rat_conversion(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") < 0 || nt_ref(nt, n, "block") >= 0) return 0;
  const char *nm = nt_str(nt, n, "name");
  int args = nt_ref(nt, n, "arguments");
  int ac = 0; if (args >= 0) nt_arr(nt, args, "arguments", &ac);
  if (!nm || !((sp_streq(nm, "to_r") && ac == 0) || (sp_streq(nm, "rationalize") && ac <= 1))) return 0;
  return infer_type(c, n) == TY_POLY && !cplan_boxed_own_arm(c, nm, ac);
}
static int an_rat_value_d(Compiler *c, int n, int depth) {
  if (n < 0 || depth > 8) return 0;
  switch (vp_one(c->nt, n, VPS_NONE | VP_PARENS_ONLY, &n)) {
  case VP1_NODE: break;
  case VP1_NIL: return 0;
  case VP1_MANY: return 0;
  }
  if (an_rat_conversion(c, n)) return 1;
  /* (outside --int-overflow=promote a boxed value is a Rational only as a
     conversion's result, or a slot each write of which is one) */
  if (g_promote_mode && an_rat_boxed(n)) return 1;
  if (an_rat_arith(c, n, depth)) return 1;
  NodeKind k = nt_kind(c->nt, n);
  if (!nt_is_lvar_or_ivar_read_kind(k)) return 0;
  HolderRef h;
  if (!holder_of_node(c, n, &h) || !h.name) return 0;
  int key = -1;
  if (k == NK_LocalVariableReadNode) {
    if (!h.lv || h.lv->is_param) return 0;
    /* the slot is the read's own scope's (holder_of_node resolves it
       there); asking every scope which holds the slot was 17k range
       tests per numeric call site, every round */
    key = an_rat_local_key(c, h.lv, n);
  }
  else key = h.cid;
  if (key < 0) return 0;
  /* (a rewrite of a slot of the same name elsewhere, another scope's local
     or another class's ivar, leaves this one as it is) */
  if (an_rat_slot_rewritten(c, k == NK_LocalVariableReadNode, h.name, key)) return 0;
  int any = 0;
  for (int e = comp_vsite_first(c, VS_WRITE, k, h.name, key); e >= 0; e = comp_vsite_next(c, e)) {
    int w = comp_vsite_node(c, e);
    const char *wn = nt_str(c->nt, w, "name");
    if (!wn || !sp_streq(wn, h.name)) continue;
    NodeKind wk = nt_kind(c->nt, w);
    if (wk != NK_LocalVariableWriteNode && wk != NK_InstanceVariableWriteNode) return 0;
    if (!an_rat_boxed(w)) {
      int value;
      switch (vp_one(c->nt, nt_ref(c->nt, w, "value"), VPS_NONE | VP_PARENS_ONLY, &value)) {
      case VP1_NODE:
        if (!an_rat_boxed(value) && !an_rat_conversion(c, value) && !an_rat_arith(c, value, depth + 1)) return 0;
        break;
      case VP1_NIL: return 0;
      case VP1_MANY: return 0;
      }
    }
    any = 1;
  }
  return any;
}

/* What infer_type's memo is keyed by, and whether it is in use: a memo
   beside it holding an answer derived from inferred types (a block call's
   callee, yvt_callee_index) keeps its entries exactly as long as the memo
   keeps the types they were derived from. */
unsigned long infer_memo_edits(const Compiler *c) {
  return comp_ty_edits + c->nt->edits + c->nt->version;
}
int infer_memo_usable(void) {
  return !face_active() && !an_builtin_only && an_ie_class_id < 0 && g_infer_blv_pin == 0;
}
/* The generation of the top-level inference tree now open (the memo above), 0 outside one or in a transient mode:
   within one tree the tables do not move, so a lookup may keep its answers for the tree (cplan_bare_lookup) */
unsigned an_infer_tree_gen(void) { return g_infer_depth > 0 && infer_memo_usable() ? g_imemo_gen : 0; }

/* Does any method of the program (an instance or a class method) or of a
   builtin class or module (its instances' or its own: `Time.now`) answer
   this name? (The names, made once for the scopes as they are, as
   program_defines_method_named's.) */
static int any_method_named(Compiler *c, const char *name) {
  static SpStrIntMap names;
  static const Compiler *kc;
  static int kn = -1;
  static unsigned kidx, kedit;
  if (builtin_instance_name_known(name) || builtin_object_method_known(name) || builtin_module_method_known(name) ||
      builtin_cmethod_name_any(name))
    return 1;
  if (kc != c || kn != c->nscopes || kidx != comp_scope_index_gen() || kedit != c->scope_edit_gen) {
    sp_strint_free_refs(&names);
    for (int si = 1; si < c->nscopes; si++)
      if (c->scopes[si].name) sp_strint_put_ref(&names, c->scopes[si].name, 1, 1024);
    kc = c; kn = c->nscopes; kidx = comp_scope_index_gen(); kedit = c->scope_edit_gen;
  }
  return sp_strint_get(&names, name, 0);
}

/* A call's receivers, innermost first. Every link of a chain of calls (`s <<
   "a" << "b" ...`) asks its receiver's type, about 1.4 KiB of C frames a link
   by recursion, and a chain of 6000 overflowed an 8 MiB stack. Asked from the
   chain's root up, each link finds its receiver's answer in the memo. An
   inference asks this once per INFER_CHAIN_STEP levels, so a shorter chain is
   inferred by recursion alone. The caller holds an open tree (g_infer_depth)
   and a usable memo: without one the answers would not be there to find. */
#define INFER_CHAIN_STEP 64
static int imemo_answered(int id) {
  if (id >= g_imemo_cap || !g_imemo_stamp[id]) return 0;
  return g_imemo_stamp[id] == g_imemo_gen || (g_imemo_mode == IMEMO_ROUND && imemo_deps_hold(id));
}
__attribute__((noinline)) static void infer_recv_chain(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int *links = NULL, n = 0, cap = 0;
  for (int r = id; nt_kind(nt, r) == NK_CallNode; links[n++] = r) {
    r = nt_ref(nt, r, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_CallNode || imemo_answered(r)) break;
    SP_VEC_ENSURE(links, cap, n + 1, 256);
  }
  while (n > 0) infer_type(c, links[--n]);
  free(links);
}

TyKind infer_type(Compiler *c, int id) {
  if (id < 0 || id >= c->nt->count) return TY_UNKNOWN;
  /* The face re-inference (infer_call's last resort, and codegen's re-entry)
     asks what one call would be with this receiver pinned to one concrete
     kind (the face table in types.h). Only that receiver node, only for the
     duration, and the cache is left untouched so the receiver's own type is
     unaffected. */
  { TyKind fk = face_of(id); if (fk != TY_UNKNOWN) return fk; }
  /* see an_builtin_answer: the asked call's receiver keeps its own type */
  if (an_builtin_only && id == an_bo_recv && comp_ntype_settled(c, id) != TY_UNKNOWN)
    return comp_ntype_settled(c, id);
  int bo_ok = an_builtin_only && an_ie_class_id < 0 && g_infer_blv_pin == 0;
  if (bo_ok) {
    unsigned long e = infer_memo_edits(c);
    if (e != g_bomemo_edits) { g_bomemo_edits = e; bomemo_new_gen(); }
    if (id < g_bomemo_cap && g_bomemo_stamp[id] == g_bomemo_gen && g_bomemo_recv[id] == an_bo_recv) {
      if (g_imemo_rec_n > 0) {
        ImemoRec *r = &g_imemo_rec[g_imemo_rec_n - 1];
        const ImemoDeps *d = &g_bomemo_deps[id];
        if (d->n < 0) r->n = -1; else for (int i = 0; i < d->n; i++) imemo_rec_add(r, d->dep[i]);
      }
      return g_bomemo_val[id];
    }
  }
  /* A depth-0 entry opens a fresh memo generation. A table changed since
     the last look ends what the earlier generations hold: within this tree
     after its own answers, before it with them. */
  if (g_imemo_mode < 0) imemo_mode_init();
  /* the node table's version too: an edit that bumps only it (a rename
     added without its `edits`, #9179's temporary one) still ends what the
     memo holds */
  /* A change of the node table is a change of the scopes of the nodes it
     edited (NodeTable.edited): an answer records its own scope and each it
     reads through a lookup, and moving every owner for each edit ended
     every kept answer, most of a large program's misses. A node appended
     since the last look was in no answer, nor is a tree a probe took apart
     and put back; an edit past the list, of a node in no scope or from
     outside the table moves every owner as before. */
  static unsigned long nt_seen;
  static int nt_seen_count;
  NodeTable *ent = (NodeTable *)c->nt;
  unsigned long nt_now = ent->edits + ent->version;
  if (nt_now != nt_seen) {
    nt_seen = nt_now;
    /* (a node a probe has taken apart, or the tree it put back as it was:
       every owner moves as for any edit, but the move is a transient one) */
    unsigned long net = ent->edits - g_nt_transient_edits + ent->version;
    g_cver.transient = g_nt_probe_depth > 0 || net == g_nt_real_seen;
    if (!g_cver.transient) g_nt_real_seen = net;
    if (!g_cver.transient) g_imemo_edit_ver = ++comp_ty_edits;
    int every = g_cver.transient || ent->edited_over;
    for (int i = 0; i < ent->nedited && !every; i++) {
      int x = ent->edited[i];
      if (x >= nt_seen_count) continue;
      Scope *sc = comp_scope_of(c, x);
      if (!sc) every = 1;
      else comp_touch_scope((int)(sc - c->scopes));
    }
    if (every) comp_touch_global_r(2);
    g_cver.transient = 0;
    nt_edited_reset(ent);
    nt_seen_count = ent->count;
  }
  unsigned long edits = infer_memo_edits(c);
  if (edits != g_imemo_edits) {
    g_imemo_edits = edits;
    /* the last generation stands for its own successor until the wrap */
    g_imemo_clean = g_imemo_gen + 1 ? g_imemo_gen + 1 : g_imemo_gen;
  }
  if (g_infer_depth == 0 && ++g_imemo_gen == 0) {
    if (g_imemo_stamp)
      memset(g_imemo_stamp, 0, sizeof(unsigned) * (size_t)g_imemo_cap);
    g_imemo_gen = 1;
    g_imemo_clean = 1;
  }
  /* an inference deeper than the record stack holds records nothing: its
     answer, and its asker's, depend on the program (kept only while no
     table changes at all, the rule before owners). It still asks the memo:
     a long chain past the stack's depth re-inferred each link below once
     per asker, exponential in the chain's length (#4467) */
  g_imemo_c = c;
  int memo_ok = infer_memo_usable();
  if (g_imemo_rec_n >= IMEMO_REC_MAX) g_imemo_rec[IMEMO_REC_MAX - 1].n = -1;
  int kept = 0;
  TyKind kept_t = TY_UNKNOWN;
  ImemoDeps kept_d = { 0, 0, {0} };
  if (memo_ok && id < g_imemo_cap) {
    unsigned st = g_imemo_stamp[id];
    if (st == g_imemo_gen) {
      imemo_rec_merge(id); return g_imemo_val[id];
    }
    /* an answer of an earlier tree, kept while the owners it read stand */
    if (st && g_imemo_mode != IMEMO_TREE && imemo_deps_hold(id)) {
      if (g_imemo_mode == IMEMO_ROUND) { imemo_rec_merge(id); return g_imemo_val[id]; }
      kept = 1; kept_t = g_imemo_val[id]; kept_d = g_imemo_deps[id];
    }
  }
  /* the record of this inference: what it reads, noted by the lookups */
  unsigned long at0 = comp_ty_edits;
  unsigned long cuts0 = g_imemo_recursion_cuts;
  int rec_i = -1;
  if (g_imemo_rec_n < IMEMO_REC_MAX) {
    rec_i = g_imemo_rec_n++; g_imemo_rec[rec_i].n = 0; imemo_dep_on = 1;
    /* the node's own scope first: its slots (its type, its marks) and its
       neighbours' are read without a lookup */
    imemo_rec_add(&g_imemo_rec[rec_i], id < c->node_cap && c->nscope ? c->nscope[id] : -1);
  }
  g_infer_depth++;
  if (g_infer_depth % INFER_CHAIN_STEP == 0 && memo_ok) infer_recv_chain(c, id);
  MtabMark mt_was = mtab_push(c, id);
#ifdef SP_EMIT_TRACE
  emit_trace_ask(c, id, 't', g_infer_round, NULL);
#endif
  TyKind t = infer_uncached(c, id);
  g_infer_depth--;
  ImemoRec rec = { -1, {0} };
  if (rec_i >= 0) {
    rec = g_imemo_rec[rec_i];
    g_imemo_rec_n = rec_i;
    imemo_dep_on = g_imemo_rec_n > 0;
    /* the owners join the asker's */
    if (g_imemo_rec_n > 0) {
      ImemoRec *up = &g_imemo_rec[g_imemo_rec_n - 1];
      if (rec.n < 0) up->n = -1; else for (int i = 0; i < rec.n; i++) imemo_rec_add(up, rec.dep[i]);
    }
  }
  /* --int-overflow=promote: a Rational is held boxed, where one whose terms
     leave sp_int goes on as a big Rational (sp_poly_rat_op), as an Integer
     goes on as a Bignum */
  if (g_promote_mode && t == TY_RATIONAL) { t = TY_POLY; an_rat_boxed_mark(id); }
  /* an Array subclass instance read where an Array is wanted -- a splat, a
     destructuring, an element write that is no call (marked ary_operand) --
     is its Array (#7449) */
  if (ty_is_object(t) && comp_ty_ary_root(c, t) >= 0 && !comp_ary_is_str(c, ty_object_class(t)) &&
      !comp_ary_is_time(c, ty_object_class(t)) && !comp_ary_is_range(c, ty_object_class(t))) {
    long long op = nt_int(c->nt, id, "ary_operand", 0);
    /* (the `[]` and `[]=` an element write makes are its node's, the operand's parent) */
    int ewn = op == 2 ? comp_parent_map(c)[id] : -1;
    if (op == 1 || (op == 2 && cplan_implied_target(c, ewn, id, ty_object_class(t), "[]", 0, NULL) < 0 &&
                    cplan_implied_target(c, ewn, id, ty_object_class(t), "[]=", 0, NULL) < 0) ||
        (op == 3 && comp_ty_arysub_array(c, t))) {
      t = comp_ary_kind(c, ty_object_class(t));
      an_ary_viewed_mark(c, id);
    }
  }
  mtab_pop(c, mt_was);
  /* The builtin-only re-derivation (see an_builtin_only) asks what this call
     would be if no user class owned the name. That answer is not the node's
     real type, and neither are the child types derived under it, so the cache
     must not record any of them -- leaving them in made the whole analysis
     order-sensitive (#3459). */
  /* `x&.pred?` on a receiver that may be nil answers nil OR a boolean, and a
     C bool has no nil: the two arms of the emitted guard then disagreed about
     their type and the program did not build (#3899). Such a call is poly.
     A bool is not the only such answer -- a Symbol, a Class, a Rational and a
     Complex have no C nil either, and the guard boxed nil into their slot all
     the same. The two rules in infer_uncached that call a `&.` poly are placed
     by POSITION in the inference chain, so a name resolved before them
     (`class`, `to_sym`) never reached one; this one runs after every arm and
     asks the property that actually decides it: can the answer's C type hold
     a nil? Integer and Float hold theirs beside the value, String and the
     arrays and the reference objects have NULL, so those keep their
     concrete type and the guard uses that nil (the array trio of #3461 is
     this same rule).
     The receiver's type does not narrow this. A miss on a specialized
     container is the element type's C nil -- a NULL string, a nil bit --
     not a poly nil, so `h["zz"]&.empty?` reached the guard with a concrete
     receiver and answered `false` where CRuby answers nil (#4070). `&.` is
     the program saying nil is possible; the answer has to be able to hold
     one. */
  if (!an_ty_holds_nil(t) && nt_kind(c->nt, id) == NK_CallNode) {
    int sn_recv = nt_ref(c->nt, id, "receiver");
    if (nt_safe_nav(c->nt, id) && sn_recv >= 0) t = TY_POLY;
  }
  /* Nor is a pure read's answer recorded (an_pure_reads): it is asked after
     the analysis, under whatever view codegen has open. */
  if (!an_builtin_only && !an_pure_reads && id != an_pinned_node) {
    comp_set_ntype(c, id, t);
    /* the origin only when a consumer asked (--warn-widen, --emit-types):
       its ivar arm walks the program's ivar writes per read and its call
       arm scans the scopes by name, +10% analysis on optcarrot and +23% on
       a 2000-ivar class when it ran on every plain compile */
    static int want = -1;
    if (want < 0) want = (g_opt_warn_widen || g_opt_warn_boxed_builtin || g_opt_emit_types) ? 1 : 0;
    if (want && id < c->node_cap) c->norigin[id] = why_node_origin(c, id, t);
  }
  /* (a builtin-only answer, while the tables are those it began with) */
  if (bo_ok && cuts0 == g_imemo_recursion_cuts && infer_memo_edits(c) == g_bomemo_edits && bomemo_grow(id, c->nt->count)) {
    g_bomemo_stamp[id] = g_bomemo_gen;
    g_bomemo_recv[id] = an_bo_recv;
    g_bomemo_val[id] = t;
    ImemoDeps *d = &g_bomemo_deps[id];
    d->at = at0; d->n = rec.n;
    for (int i = 0; i < (rec.n > 0 ? rec.n : 0); i++) d->dep[i] = rec.dep[i];
  }
  /* memo_ok still holds here: every mode section inside infer_uncached
     restores its flag before returning, so t is the mode-free answer. */
  if (memo_ok) {
    if (id >= g_imemo_cap) {
      int ncap = c->nt->count > id + 1 ? c->nt->count : id + 1;
      unsigned *nstamp = sp_xrealloc(g_imemo_stamp, sizeof(unsigned) * (size_t)ncap);
      TyKind *nval = sp_xrealloc(g_imemo_val, sizeof(TyKind) * (size_t)ncap);
      ImemoDeps *ndeps = sp_xrealloc(g_imemo_deps, sizeof(ImemoDeps) * (size_t)ncap);
      /* a grown side is kept either way (the old pointer is gone); the cap
         only moves when all grew, and on failure the memo -- an optimization
         -- just does not record this node */
      if (nstamp) g_imemo_stamp = nstamp;
      if (nval) g_imemo_val = nval;
      if (ndeps) g_imemo_deps = ndeps;
      if (!nstamp || !nval || !ndeps) return t;
      memset(g_imemo_stamp + g_imemo_cap, 0,
             sizeof(unsigned) * (size_t)(ncap - g_imemo_cap));
      g_imemo_cap = ncap;
    }
    g_imemo_stamp[id] = g_imemo_gen;
    g_imemo_val[id] = t;
    /* what the answer read, as of the edit count it began at: a write it
       made itself to one of those owners (its own node's type) is one it has
       to be derived again after, which is what makes the fixpoint's rounds */
    ImemoDeps *d = &g_imemo_deps[id];
    d->at = at0; d->n = rec.n;
    for (int i = 0; i < (rec.n > 0 ? rec.n : 0); i++) d->dep[i] = rec.dep[i];
    if (g_nt_probe_depth > 0 || cuts0 != g_imemo_recursion_cuts) { d->n = -1; d->at = 0; }
  }
  if (kept) {
    g_imemo_shadow_hits++;
    if (kept_t != t) {
      g_imemo_shadow_bad++;
      fprintf(stderr, "imemo-shadow: node %d (%s, line %lld) kept %s, fresh %s\n", id,
              nt_type(c->nt, id) ? nt_type(c->nt, id) : "?", nt_int(c->nt, id, "node_line", 0),
              ty_name(kept_t), ty_name(t));
      /* (the record the kept answer stood on: its owners, their versions,
         the edit count it began at, and the node's own scope) */
      if (getenv("SPINEL_IMEMO_WHY")) {
        const ImemoDeps *d = &kept_d;
        int sci = id < c->node_cap ? c->nscope[id] : -1;
        const char *scn = sci >= 0 && sci < c->nscopes && c->scopes[sci].name ? c->scopes[sci].name : "?";
        const char *cn = nt_kind(c->nt, id) == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
        fprintf(stderr, "  in %s%s%s: kept at edit %lu (now %lu, program %lu), scope %d, owners(%d):", scn,
                cn ? ", call " : "", cn ? cn : "", d->at, comp_ty_edits, comp_global_ver, sci, d->n);
        for (int i = 0; i < (d->n > 0 ? d->n : 0); i++) fprintf(stderr, " %d@%lu", d->dep[i], imemo_owner_ver(d->dep[i]));
        fprintf(stderr, " | fresh owners(%d):", rec.n);
        for (int i = 0; i < (rec.n > 0 ? rec.n : 0); i++) fprintf(stderr, " %d@%lu", rec.dep[i], imemo_owner_ver(rec.dep[i]));
        fprintf(stderr, "\n");
        /* the owners written while the kept answer stood, each once */
        if (comp_touch_log && at0 > d->at && at0 - d->at < COMP_TOUCH_LOG_CAP) {
          int seen[64], nseen = 0, more = 0;
          fprintf(stderr, "  written since:");
          for (unsigned long e = d->at + 1; e <= at0; e++) {
            int key = comp_touch_log[e & (COMP_TOUCH_LOG_CAP - 1)], dup = 0;
            for (int i = 0; i < nseen && !dup; i++) dup = seen[i] == key;
            if (dup) continue;
            if (nseen == 64) { more++; continue; }
            seen[nseen++] = key;
            if (key == -1) fprintf(stderr, " program");
            else if (key >= 0) fprintf(stderr, " scope %d(%s)", key, key < c->nscopes && c->scopes[key].name ? c->scopes[key].name : "?");
            else fprintf(stderr, " class %d(%s)", -(key + 2), -(key + 2) < c->nclasses && c->classes[-(key + 2)].name ? c->classes[-(key + 2)].name : "?");
          }
          fprintf(stderr, "%s\n", more ? " ..." : "");
        }
      }
    }
  }
  return t;
}

/* See analyze.h. Children first, so a parent whose inference reads child
   caches (comp_ntype) sees the refreshed values. */
void infer_subtree(Compiler *c, int id) {
  if (id < 0 || id >= c->nt->count) return;
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, id);
  if (ty_k == NK_NONE) return;
  if (nt_is_class_mod_def_kind(ty_k)) return;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) infer_subtree(c, _ch); }
  infer_type(c, id);
}

/* ---- scope assignment ---- */

/* Room for one more entry in s's pnames and pdefault: both arrays are
   pcap long, however the scope came by them. */
void scope_reserve_param(Scope *s) {
  if (s->nparams < s->pcap) return;
  s->pcap = s->pcap + 8;
  s->pnames = sp_xrealloc(s->pnames, sizeof(char *) * (size_t)s->pcap);
  s->pdefault = sp_xrealloc(s->pdefault, sizeof(int) * (size_t)s->pcap);
}

/* Add parameter `name` to s; wname is the name the program wrote for it
   (nt_wname of its node), NULL for one it did not write */
void scope_add_param(Scope *s, const char *name, const char *wname, int defnode) {
  scope_reserve_param(s);
  s->pdefault[s->nparams] = defnode;
  s->pnames[s->nparams++] = sp_xstrdup(name);
  if (defnode < 0) s->nrequired = s->nparams;
  LocalVar *lv = scope_local_intern(s, name);
  lv->is_param = 1;
  if (wname) lv_set_wname(lv, wname);
}

/* Collect parameters from a DefNode into scope s. */

/* Does `super` node id, in an instance method #message or #to_s of an
   exception subclass, reach no method of the program's own above it? It
   answers Exception's text, the message String the exception keeps (the
   super emitter reads it off self). A builtin reopening that defines the
   name is picked at run time from the builtin ancestry; `reopen` asks that
   none does. */
int super_reaches_exc_text(Compiler *c, int id, int reopen) {
  Scope *s0 = comp_scope_of(c, id);
  const Scope *s = s0 ? comp_super_site(c, s0) : NULL;
  if (!s || s->class_id < 0 || !s->name || s->is_cmethod || comp_super_shadow(c, s) ||
      !class_is_exc_subclass(c, s->class_id))
    return 0;
  MethodLookup ml = { .def_class = -1 };
  if (cplan_super_target(c, id, s0, &ml) >= 0) return 0;
  const char *uname = comp_super_name(c, ml.from, s);
  if (!uname || !is_exception_message(uname)) return 0;
  if (reopen && cplan_exc_reopened(c, uname, s->class_id)) return 0;
  /* (Exception#message answers #to_s: one of the program's own answering
     no String leaves the answer untyped) */
  int mis[16];
  if (is_message_name(uname) && exc_message_super_to_s(c, id, mis, 16) == -2) return 0;
  return 1;
}

/* The #to_s methods of the program's own that `super` node id, reaching
   Exception#message (super_reaches_exc_text), answers through: Exception's
   #message calls #to_s on the receiver, so a #to_s of its class (inherited
   or its own) or of a class below it answers in place of the stored
   message. Their count, into out[0..cap); -1 when a builtin reopening
   defines #to_s too, or there are more than cap; -2 when one answers no
   String. */
int exc_message_super_to_s(Compiler *c, int id, int *out, int cap) {
  Scope *s = comp_scope_of(c, id);
  if (!s || s->class_id < 0) return 0;
  int cid = s->class_id, n = 0, wide = cplan_exc_reopened(c, "to_s", -1);
  for (int k = 0; k < c->nclasses; k++) {
    if (k != cid && !is_descendant(c, k, cid)) continue;
    int mi = cplan_implied_target(c, id, -1, k, "to_s", 0, NULL);
    if (mi < 0) continue;
    if ((TyKind)c->scopes[mi].ret != TY_STRING && (TyKind)c->scopes[mi].ret != TY_UNKNOWN) return -2;
    int seen = 0;
    for (int j = 0; j < n && !seen; j++) seen = out[j] == mi;
    if (seen) continue;
    if (n == cap) wide = 1;
    else out[n++] = mi;
  }
  return wide ? -1 : n;
}

void an_rat_rw_free(Compiler *c) {
  if (!c || !c->an_rat_rw) return;
  free(c->an_rat_rw->rw);
  free(c->an_rat_rw->head);
  free(c->an_rat_rw);
  c->an_rat_rw = NULL;
}

void analyze_infer_caches_free(const Compiler *c) {
  if (!c) return;
  free(g_imemo_stamp); free(g_imemo_val); free(g_imemo_deps);
  g_imemo_stamp = NULL; g_imemo_val = NULL; g_imemo_deps = NULL;
  g_imemo_cap = 0; g_imemo_gen = 0; g_imemo_clean = 1; g_imemo_edits = 0;
  free(g_bomemo_stamp); free(g_bomemo_recv); free(g_bomemo_val); free(g_bomemo_deps);
  g_bomemo_stamp = NULL; g_bomemo_recv = NULL; g_bomemo_val = NULL; g_bomemo_deps = NULL;
  g_bomemo_cap = 0; g_bomemo_gen = 1; g_bomemo_edits = 0;
  for (int i = 0; i < udr_n; i++) free(udr_names[i]);
  free(udr_names); free(udr_ans); free(udr_next); free(udr_head);
  udr_names = NULL; udr_ans = NULL; udr_next = udr_head = NULL;
  udr_n = udr_cap = 0; udr_gen = (unsigned)-1; udr_nscopes = udr_nclasses = -1;
  free(udc_head); free(udc_next); udc_head = udc_next = NULL; udc_buckets = 0;
  free(udn_key); udn_key = NULL; udn_cap = 0;
  if (g_box_hash_nt == c->nt) {
    free(g_box_hash_used); g_box_hash_used = NULL; g_box_hash_nt = NULL; g_box_hash_cnt = -1; g_box_hash_gen = 0;
  }
  if (g_hv_nt == c->nt) {
    for (int i = 0; i < g_hv_n; i++) free(g_hv[i].name);
    free(g_hv); g_hv = NULL; g_hv_n = g_hv_cap = 0;
    free(g_hv_tab); g_hv_tab = NULL; g_hv_tab_cap = g_hv_tab_n = 0;
    g_hv_gen = 0; g_hv_nt = NULL;
  }
  if (g_sga_c == c || g_sga_nt == c->nt) {
    anh_free(&g_sga_names); memset(&g_sga_names, 0, sizeof g_sga_names);
    anh_free(&g_sga_aliases); memset(&g_sga_aliases, 0, sizeof g_sga_aliases);
    anh_free(&g_sga_asked); memset(&g_sga_asked, 0, sizeof g_sga_asked);
    free(g_sga_ans); g_sga_ans = NULL; g_sga_ans_cap = 0;
    anh_free(&g_sga_any_asked); memset(&g_sga_any_asked, 0, sizeof g_sga_any_asked);
    free(g_sga_any_ans); g_sga_any_ans = NULL; g_sga_any_ans_cap = 0;
    g_sga_c = NULL; g_sga_nt = NULL; g_sga_gen = g_sga_shape = 0; g_sga_nclasses = -1; g_sga_feats = -1;
  }
  if (g_yu_nt == c->nt) {
    free(g_yu_head); free(g_yu_next); free(g_yu_node); free(g_yu_kind);
    g_yu_head = g_yu_next = g_yu_node = NULL; g_yu_kind = NULL;
    g_yu_n = g_yu_cap = g_yu_hcap = 0; g_yu_cnt = -1; g_yu_has_yield = 0; g_yu_probe = 0;
    g_yu_ver = 0; g_yu_edits = 0; g_yu_nt = NULL;
  }
  free(g_rat_boxed); g_rat_boxed = NULL; g_rat_boxed_cap = 0;
}
