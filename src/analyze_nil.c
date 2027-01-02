/* analyze_nil.c -- whether an object-typed value may be nil (#7444).

   The fact covers an object and a builtin held as a pointer that is NULL
   for nil (a Symbol, a String, an Array, a Hash, an IO, a Regexp: nil_fact_tracked). One fact,
   decided once by the analysis: for every node, and for every
   slot a value is read back from (a local, a parameter, a block parameter,
   a global, a constant, an ivar, a method's value), whether the value may
   be nil. Its readers: the value-type selection (vt_nil_fact_classes,
   analyze.c), where a class an instance of which may be nil keeps its
   pointer layout; the representation (repr_of's may_nil); and the call
   plan's nil target (cplan_nil, call_plan.c), which tests a receiver that
   may be nil ahead of the call, or answers as NilClass does. Parameter
   tracking's obj_nilable (a call hands the parameter nil) seeds it.

   The fact is a may-be-nil over-approximation. Where the analysis cannot
   see what reaches a slot it answers "may be nil": an object a builtin call
   it does not model answers, a parameter a call it cannot see binds (a
   method named in a send or a method(:m), a method the runtime calls back:
   bop_runtime_callback), a block a proc or a define_method takes, a splat's
   element, a pattern's binding, a class-level ivar. Builtin null-return and
   container element-nilness propagation come from the central builtin table
   (bop_nil_kind, bop_elem_nil_kind in builtin_ops.c): bang methods with a
   no-change nil contract (BOPF_SELF_OR_NIL), Array removals (BOPF_TAKEN_NIL),
   nullable builtin readers (BOPF_MAY_NIL: container picks, String/Symbol
   slices, IO#gets/getc/read, ENV lookups, Time#zone, MatchData#[]/match,
   StringRange#begin/end/min/max, Method#source_location), and element-
   preserving Array transforms (BOPF_KEEP_ELEMS, `+`, `|`, `values_at`,
   `map`, `flat_map`). An element a builtin iteration, or a Ruby-defined
   builtin's yield, binds to a block parameter (`boxes.each { |b| }`) is
   taken as not nil unless the Array is one the program stores nil into or
   leaves a gap in (one level in, below: NFW_ELEM_NIL).

   Flow: the slots are flow-insensitive (a slot one write leaves nil may be
   nil at every read), except that a read of a local inside a truthiness
   guard of it (`if b`, `b && b.v`, `return unless b`, `unless b.nil?`) is
   not nil when nothing in the guarded region writes it. A read the
   definite-assignment walk (du_read_maybe_unset) finds can run before any
   write makes its slot may-be-nil, as maybe_unset does for an Integer.

   The slots, the method values and the parameters a call binds feed one
   another, so they are settled by a fixpoint: every round recomputes the
   node facts from the slots and only ever moves a slot's flag ahead in
   NFW_*'s order, so the rounds are bounded by the number of flags times
   the number of sources.

   Each may-be-nil answer carries where its nil comes from (NFW_*: of
   several sources, the first in that enum's order, a nil the program
   writes before one the analysis cannot bound), which the call plan's nil
   target reads (cplan_nil): it tests a nil the program writes, not one the
   fact cannot bound. */

#include "analyze_internal.h"
#include "call_plan.h"
#include "value_pos.h"
#include "value_origin.h"

/* a memo entry whose value is being computed */
#define NF_BUSY 0xff

/* A slot the fact covers: nil_fact_tracked's, and
   the shared String handle a String slot became (#6765), whose NULL is nil
   as the String's is */
static int nf_tracked(const Compiler *c, TyKind t) {
  return nil_fact_tracked(t);
}

/* ---- (class, ivar) and per-name side tables ---- */

typedef struct { int cls; const char *name; unsigned char wr, init, val; int val_round, ewr; } NFIvar;
/* a guarded region's writes of a name, memoized: a long branch read many
   times is scanned once per name */
typedef struct { int region; const char *name; unsigned char w; } NFRegion;
/* forward-pass guard state per (StatementsNode, local name): guarded[i] is 1
   iff an earlier statement b[0..i-1] guards `name` with no intervening write
   of `name`, extended lazily through the queried statement index. */
typedef struct { int stmts; const char *name; unsigned char *guarded; int n, cap; } NFStmtGuard;

typedef struct { const char *name; int cls; } NFReader;
typedef struct {
  Compiler *c;
  const NodeTable *nt;
  unsigned rj;            /* the kinds a walk for `return` asks (elab_return_jumps) */
  int *par;               /* du_parent_map */
  int *stmt_pos;          /* child node id -> index in parent StatementsNode, or -1 */
  unsigned char *memo;    /* per node, this round: nf_code(), NF_BUSY while computed */
  unsigned char *ememo;   /* per node, this round: nf_elem's complete answer + 1 */
  int *def_mi;            /* DefNode id -> its method scope, or -1 */
  NFIvar *iv; int iv_cap, iv_n;
  NFRegion *rg; int rg_cap, rg_n;
  NFStmtGuard *sg; int sg_cap, sg_n;
  int guarded;            /* the read just computed is not nil by a guard */
  int expr_depth;         /* >0 while inside nf_expr_uncached (blocks negative ememo commits) */
  int elem_tainted;       /* nf_elem hit a VoMemo cycle/cap during this nf_expr call */
  VoWalk *elem_walk;      /* active nf_elem VoWalk for re-entrant nf_expr -> nf_elem calls */
  int elem_depth;         /* active nf_elem depth for re-entrant calls */
  int *elem_hit_cap;      /* active nf_elem root hit_cap pointer */
  int *pl_mi;             /* per call node: its plan's method (-2: not asked) */
  short *pl_owner;
  unsigned char *pl_disp;
  int *yield_nil;         /* per method scope: a value its yields may answer is nil */
  int *byname; int nbyname; /* the classes' methods, of both sides, sorted by name */
  NFReader *rdname; int nrdname; /* the attr readers, sorted by name */
  int nil_methods;        /* the program defines a method in NilClass */
  int *kid_head, *kid_next, *kid_to; /* per class: the classes right below it
                             (subclasses, and includers of a module) */
  int *dfs, *seen, stamp; /* nf_ivar's walk: its stack, and the classes it met */
  unsigned char *mod;     /* per class: a module some class includes */
  int round;
  int changed;
  int leaf;               /* new_sets_ivar: the class whose instance is made */
  int all_ivars_nil;      /* an instance_variable_set the program makes */
  ANameHash dyn;          /* method names a send or a method(:m) reaches: a set,
                             asked once per method of the program */
} NF;

/* the (class, name) keys of the slots the side table holds besides an
   instance's ivars: a class variable by name, a top-level ivar */
/* an Array slot's element flag (LocalVar.obj_elem_may_nil, an ivar's ewr):
   the Array may hold nil, and a nil was stored into it through this name,
   which reaches the slots it was read out of (nf_elem_mark_back) */
enum { NF_EL_HOLDS = 1, NF_EL_STORED = 2 };

enum { NF_CVAR = -2, NF_TOP_IVAR = -3,
       NF_ELEM_IVAR = -4, /* an ivar's Array element flag a write no class
                             family carries marks, by name (nf_elem_ivar_op) */
       NF_ELEM_ANY = -5,  /* the same, any write of the name */
       NF_BOXED_READER = -6 /* a reader's value on a boxed receiver, by name */ };

static unsigned nf_ivar_hash(int cls, const char *name) {
  return sp_strhash(name) * 31u + (unsigned)(cls + 1);
}

/* Read-only lookup for an existing (class, ivar) entry; NULL if absent. */
static const NFIvar *nf_ivar_find(const NF *f, int cls, const char *name) {
  if (!f->iv_cap) return NULL;
  unsigned j = nf_ivar_hash(cls, name) & (unsigned)(f->iv_cap - 1);
  while (f->iv[j].name) {
    if (f->iv[j].cls == cls && sp_streq(f->iv[j].name, name)) return &f->iv[j];
    j = (j + 1) & (unsigned)(f->iv_cap - 1);
  }
  return NULL;
}

/* The (class, ivar) entry, made on first need. */
static NFIvar *nf_ivar_slot(NF *f, int cls, const char *name) {
  if (f->iv_n * 2 >= f->iv_cap) {
    int ncap = f->iv_cap ? f->iv_cap * 2 : 256;
    NFIvar *nv = sp_xcalloc((size_t)ncap, sizeof *nv);
    for (int k = 0; k < f->iv_cap; k++) {
      if (!f->iv[k].name) continue;
      unsigned j = nf_ivar_hash(f->iv[k].cls, f->iv[k].name) & (unsigned)(ncap - 1);
      while (nv[j].name) j = (j + 1) & (unsigned)(ncap - 1);
      nv[j] = f->iv[k];
    }
    free(f->iv); f->iv = nv; f->iv_cap = ncap;
  }
  unsigned j = nf_ivar_hash(cls, name) & (unsigned)(f->iv_cap - 1);
  while (f->iv[j].name) {
    if (f->iv[j].cls == cls && sp_streq(f->iv[j].name, name)) return &f->iv[j];
    j = (j + 1) & (unsigned)(f->iv_cap - 1);
  }
  /* The table lives for the whole pass, and some callers build the name in a
     stack buffer (an attr reader's or writer's "@name"): keep a copy. */
  char *own = sp_xstrdup(name);
  f->iv[j].cls = cls; f->iv[j].name = own; f->iv[j].wr = 0; f->iv[j].init = 0;
  f->iv[j].val = 0; f->iv[j].val_round = -1; f->iv[j].ewr = 0;
  f->iv_n++;
  return &f->iv[j];
}

/* A slot's flag holds the source of its nil (NFW_*), 0 when it cannot be
   nil: set it for a nil from source `why` (none when 0). Of two sources it
   keeps the one ahead in NFW_*'s order -- a nil the program writes before
   one the analysis cannot bound -- so a flag only ever moves down that
   order, and the rounds still stop. */
static int nf_or(int a, int b) { return !a ? b : !b ? a : a < b ? a : b; }
static void nf_set(NF *f, int *flag, int why) {
  if (!why || (*flag && *flag <= why)) return;
  *flag = why;
  f->changed = 1;
}
static void nf_set_u8(NF *f, unsigned char *flag, int why) {
  if (!why || (*flag && *flag <= why)) return;
  *flag = (unsigned char)why;
  f->changed = 1;
}
/* can a flag still take a source ahead of its own? */
static int nf_open(int flag) {
  return flag != NFW_NIL;
}
static int nf_slot_why(NF *f, const int *flag) {
  (void)f;
  return *flag;
}

/* Does class y's chain reach class or module x (itself, an ancestor, or a
   module one of them includes)? */
static int nf_class_reaches(Compiler *c, int y, int x) {
  for (int k = y, d = 0; k >= 0 && d < 256; k = c->classes[k].parent, d++) {
    if (k == x) return 1;
    for (int m = 0; m < c->classes[k].nincluded_mods; m++)
      if (c->classes[k].included_mods[m] == x) return 1;
  }
  return 0;
}

/* May a switch whose plan names method mi and class owner (nf_plan) run k, a method of the same name? */
#define NF_ANY_OWNER (-2)   /* a boxed receiver: an object of any class, or any class value */
static int nf_switch_reaches(Compiler *c, int mi, int k, int owner) {
  if (owner == NF_ANY_OWNER) return 1;
  return owner >= 0 && c->scopes[k].is_cmethod == c->scopes[mi].is_cmethod && nf_class_reaches(c, c->scopes[k].class_id, owner);
}

static int nf_expr(NF *f, int v);
static int nf_elem_tracked(TyKind t);
static int nf_elem(NF *f, int v, int depth);

/* Was the variable written a non-nil value before read rd runs, on every
   path of the load phase (the load record)? A read in a method body, a
   lambda or a block run later runs at no known point: no write can be
   shown to run first. A nil write is a source of the slot's own. */
static int nf_written_before(NF *f, int rd, ElabVar kind, const char *name) {
  LoadPoint p = elab_point_of(f->c, rd);
  return p.region >= 0 && elab_written_before(f->c, kind, name, p) == ELAB_YES;
}

/* The user method call node id reaches (cplan_user_fresh), asked once: the
   plan reads the settled types and tables, which the rounds do not change */
static int nf_plan(NF *f, int id, int *owner, int *dispatch) {
  if (!f->pl_mi) {   /* (new_sets_ivar, ahead of the settled types: super and self's methods, by name) */
    const char *nm = nt_str(f->nt, id, "name");
    if (nt_is_super_kind(nt_kind(f->nt, id))) return cplan_super_target(f->c, id, comp_scope_of(f->c, id), NULL);
    return nm ? call_target(f->c, id, f->leaf, nm, 0, NULL) : -1;
  }
  if (f->pl_mi[id] == -2) {
    const CallPlan p = cplan_user_fresh(f->c, id);
    f->pl_mi[id] = p.dispatch == CP_REFUSE ? -1 : p.mi;
    /* (a boxed receiver's switch names its first candidate's class alone) */
    f->pl_owner[id] = p.via == UC_POLY ? NF_ANY_OWNER : p.owner_ci;
    f->pl_disp[id] = p.dispatch;
  }
  if (owner) *owner = f->pl_owner[id];
  if (dispatch) *dispatch = f->pl_disp[id];
  return f->pl_mi[id];
}

/* ---- an ivar initialize sets on every path ---- */

static int nf_ivar_def(NF *f, int n, const char *ivn, int mi, int depth);

/* the method body or list st writes ivar ivn on every path that ends it
   normally: a statement that writes it, before any that can return */
static int nf_ivar_def_list(NF *f, int st, const char *ivn, int mi, int depth) {
  const NodeTable *nt = f->nt;
  if (st < 0) return 0;
  if (nt_kind(nt, st) != NK_StatementsNode) return nf_ivar_def(f, st, ivn, mi, depth);
  int n = 0; const int *b = nt_arr(nt, st, "body", &n);
  for (int i = 0; i < n; i++) {
    if (nf_ivar_def(f, b[i], ivn, mi, depth)) return 1;
    if (vp_first_exit(nt, b[i], f->rj) >= 0) return 0;
  }
  return 0;
}

/* A raise ends no path normally: it writes every ivar. Only raise and fail
   (a throw is caught by the method's caller, which goes on), and only the
   Kernel's: an_call_raises knows a program's own `raise` returns. */
static int nf_raises(NF *f, int n) {
  Compiler *c = f->c;
  const NodeTable *nt = c->nt;
  n = nt_paren_single(nt, n);
  if (n >= 0 && nt_kind(nt, n) == NK_StatementsNode) {
    int bn = 0; const int *b = nt_arr(nt, n, "body", &bn);
    /* (`return if quiet; raise`: a path ends in the return) */
    return bn > 0 && vp_first_exit(nt, n, f->rj) < 0 && nf_raises(f, b[bn - 1]);
  }
  return n >= 0 && an_call_raises(c, n);
}

/* Does evaluating n, in method mi, write ivar ivn of self on every path
   that completes it? It follows `super` into the parent's method and a
   call of one of self's own methods (a `reset`, a `setup`) into its body. */
static int nf_ivar_def(NF *f, int n, const char *ivn, int mi, int depth) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  if (n < 0 || depth > 8) return 0;
  /* (a return in what runs ahead of the arms or the call, `if (return if quiet; true)`, leaves before any write) */
  static const char *const ahead[] = { "predicate", "receiver", "arguments" };
  for (int i = 0; i < 3; i++) {
    int a = nt_ref(nt, n, ahead[i]);
    if (a >= 0 && vp_first_exit(nt, a, f->rj) >= 0) return 0;
  }
  switch (nt_kind(nt, n)) {
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: {
    const char *wn = nt_str(nt, n, "name");
    /* (`@v = (return if quiet; 1)` may leave before its store) */
    if (wn && sp_streq(wn, ivn) && vp_first_exit(nt, nt_ref(nt, n, "value"), f->rj) < 0) return 1;
    return nf_ivar_def(f, nt_ref(nt, n, "value"), ivn, mi, depth);
  }
  case NK_LocalVariableWriteNode:
    return nf_ivar_def(f, nt_ref(nt, n, "value"), ivn, mi, depth);
  case NK_MultiWriteNode: {
    int ln = 0; const int *l = nt_arr(nt, n, "lefts", &ln);
    if (vp_first_exit(nt, nt_ref(nt, n, "value"), f->rj) >= 0) return 0;
    for (int i = 0; i < ln; i++) {
      const char *wn = nt_kind(nt, l[i]) == NK_InstanceVariableTargetNode ? nt_str(nt, l[i], "name") : NULL;
      if (wn && sp_streq(wn, ivn)) return 1;
    }
    return 0;
  }
  case NK_StatementsNode: return nf_ivar_def_list(f, n, ivn, mi, depth);
  case NK_ParenthesesNode: return nf_ivar_def_list(f, nt_ref(nt, n, "body"), ivn, mi, depth);
  case NK_ElseNode: return nf_ivar_def_list(f, nt_ref(nt, n, "statements"), ivn, mi, depth);
  case NK_BeginNode: {
    int en = nt_ref(nt, n, "ensure_clause");
    if (en >= 0 && nf_ivar_def_list(f, nt_ref(nt, en, "statements"), ivn, mi, depth)) return 1;
    /* (a rescued error may come before the body's write: each clause writes it too, or raises) */
    for (int r = nt_ref(nt, n, "rescue_clause"); r >= 0; r = nt_ref(nt, r, "subsequent")) {
      int xn = 0; const int *xs = nt_arr(nt, r, "exceptions", &xn);
      for (int i = 0; i < xn; i++) if (vp_first_exit(nt, xs[i], f->rj) >= 0) return 0;
      int rs = nt_ref(nt, r, "statements");
      if (!nf_raises(f, rs) && !nf_ivar_def_list(f, rs, ivn, mi, depth)) return 0;
    }
    return nf_ivar_def_list(f, nt_ref(nt, n, "statements"), ivn, mi, depth);
  }
  case NK_IfNode: case NK_UnlessNode: {
    if (nf_ivar_def(f, nt_ref(nt, n, "predicate"), ivn, mi, depth)) return 1;
    int st = nt_ref(nt, n, "statements");
    int els = nt_ref(nt, n, nt_kind(nt, n) == NK_IfNode ? "subsequent" : "else_clause");
    if (st < 0 || els < 0) return 0;
    return (nf_raises(f, st) || nf_ivar_def_list(f, st, ivn, mi, depth)) &&
           (nf_raises(f, els) || nf_ivar_def(f, els, ivn, mi, depth));
  }
  case NK_CaseNode: {
    int els = nt_ref(nt, n, "else_clause");
    if (els < 0 || !(nf_raises(f, nt_ref(nt, els, "statements")) || nf_ivar_def(f, els, ivn, mi, depth))) return 0;
    int wn = 0; const int *w = nt_arr(nt, n, "conditions", &wn);
    for (int i = 0; i < wn; i++) {
      int cn = 0; const int *cs = nt_arr(nt, w[i], "conditions", &cn);
      for (int j = 0; j < cn; j++) if (vp_first_exit(nt, cs[j], f->rj) >= 0) return 0;
      int ws = nt_ref(nt, w[i], "statements");
      if (!nf_raises(f, ws) && !nf_ivar_def_list(f, ws, ivn, mi, depth)) return 0;
    }
    return 1;
  }
  case NK_SuperNode: case NK_ForwardingSuperNode: {
    int pmi = nf_plan(f, n, NULL, NULL);
    return pmi >= 0 && pmi != mi && c->scopes[pmi].body >= 0 &&
           nf_ivar_def_list(f, c->scopes[pmi].body, ivn, pmi, depth + 1);
  }
  case NK_CallNode: {
    int r = nt_ref(nt, n, "receiver");
    const char *cn = nt_str(nt, n, "name");
    if (!cn || (r >= 0 && nt_kind(nt, r) != NK_SelfNode)) return 0;
    /* `self.x = v` through an attr writer of x */
    size_t cl = strlen(cn);
    if (cl > 1 && cn[cl - 1] == '=' && !strncmp(cn, ivn + 1, cl - 1) && ivn[cl] == 0 &&
        c->scopes[mi].class_id >= 0 &&
        call_attr_target(c, -1, c->scopes[mi].class_id, ivn + 1, CT_WRITER, NULL))
      return 1;
    /* one of self's own methods, called with no block */
    int tmi = nf_plan(f, n, NULL, NULL);
    if (tmi < 0 || tmi == mi || nt_ref(nt, n, "block") >= 0 || c->scopes[tmi].body < 0) return 0;
    return nf_ivar_def_list(f, c->scopes[tmi].body, ivn, tmi, depth + 1);
  }
  default: return 0;
  }
}

/* Does `new` on class k leave ivar ivn set: every initialize it may run
   (cplan_new_initializers) writes it on every path? */
static int nf_init_sets(NF *f, int k, const char *ivn) {
  int ms[VER_MAX_ARMS], whole, n = cplan_new_initializers(f->c, k, ms, VER_MAX_ARMS, &whole);
  if (!whole) return 0;
  for (int i = 0; i < n; i++)
    if (f->c->scopes[ms[i]].body < 0 || !nf_ivar_def_list(f, f->c->scopes[ms[i]].body, ivn, ms[i], 0)) return 0;
  return n > 0;
}

/* See analyze_internal.h. */
int new_sets_ivar(Compiler *c, int k, const char *ivn) {
  NF f;
  memset(&f, 0, sizeof f);
  f.c = c; f.nt = c->nt; f.rj = elab_return_jumps(c); f.leaf = k;
  return nf_init_sets(&f, k, ivn);
}

/* A write of ivar `ivn` into an instance of class k may store nil: a write
   in a method of k, of an ancestor, or of a module they include. */
static int nf_chain_writes(NF *f, int k, const char *ivn) {
  Compiler *c = f->c;
  int r = NFW_NONE;
  for (int d = 0; k >= 0 && d < 256 && nf_open(r); k = c->classes[k].parent, d++) {
    const NFIvar *e = nf_ivar_find(f, k, ivn);
    if (e) r = nf_or(r, e->wr);
    for (int m = 0; m < c->classes[k].nincluded_mods && nf_open(r); m++) {
      const NFIvar *me = nf_ivar_find(f, c->classes[k].included_mods[m], ivn);
      if (me) r = nf_or(r, me->wr);
    }
  }
  return r;
}

/* The ivar `ivn` read in a method of class cls, whose self is an instance
   of cls or of a class below it (or including it, for a module): nil until
   a write, unless that class's initialize writes it first; or a write the
   instance's chain makes stores a value that may be nil. */
static int nf_ivar(NF *f, int cls, const char *ivn) {
  Compiler *c = f->c;
  if (!ivn || cls < 0 || cls >= c->nclasses) return NFW_IVAR;
  if (f->all_ivars_nil) return NFW_OPAQUE;
  NFIvar *e = nf_ivar_slot(f, cls, ivn);
  if (e->val_round == f->round) return e->val;
  /* every class whose instances run cls's methods: cls, its subclasses,
     the classes including it, walked down the class tree */
  int r = NFW_NONE, sp = 0;
  f->stamp++;
  f->dfs[sp++] = cls;
  f->seen[cls] = f->stamp;
  while (sp > 0 && nf_open(r)) {
    int k = f->dfs[--sp];
    for (int ed = f->kid_head[k]; ed >= 0; ed = f->kid_next[ed]) {
      int kid = f->kid_to[ed];
      if (f->seen[kid] != f->stamp) { f->seen[kid] = f->stamp; f->dfs[sp++] = kid; }
    }
    if (c->classes[k].is_struct) {
      r = nf_or(r, NFW_OPAQUE);   /* a member `new` was not handed */
      r = nf_or(r, nf_chain_writes(f, k, ivn));
      continue;
    }
    NFIvar *ek = nf_ivar_slot(f, k, ivn);
    if (!ek->init) ek->init = nf_init_sets(f, k, ivn) ? 2 : 1;
    if (ek->init == 1) {
      /* Preserve NFW_IVAR unless an explicit written nil (<= NFW_TAKEN) was
         already found on an ancestor, so cplan_nil_ivar_tested stays armed. */
      if (!r || r > NFW_TAKEN) { r = NFW_IVAR; break; }
      continue;
    }
    r = nf_or(r, nf_chain_writes(f, k, ivn));
  }
  /* the slot table may have moved under e */
  e = nf_ivar_slot(f, cls, ivn);
  e->val = (unsigned char)r; e->val_round = f->round;
  return r;
}

/* ---- the guard a read of a local sits under ---- */

static int nf_is_read_of(const NodeTable *nt, int n, const char *nm) {
  n = nt_paren_single(nt, n);
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k != NK_LocalVariableReadNode && k != NK_LocalVariableWriteNode) return 0;
  const char *rn = nt_str(nt, n, "name");
  return rn && sp_streq(rn, nm);
}
/* A closure can run after a guard even if it was created by a parameter
   default. Nested defs, unlike blocks and lambdas, have their own locals. */
static int guard_writes_local(const NodeTable *nt, int n, const char *nm, int captured_only, int depth) {
  if (n < 0) return 0;
  if (depth > 512) return 1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) return 0;
  if (k == NK_BlockNode || k == NK_LambdaNode) captured_only = 0;
  if (!captured_only && nt_is_lvar_write_kind(k)) {
    const char *wn = nt_str(nt, n, "name");
    if (wn && sp_streq(wn, nm)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (guard_writes_local(nt, ch, nm, captured_only, depth + 1)) return 1;
  return 0;
}
int an_guard_writes_local(const NodeTable *nt, int n, const char *nm, int captured_only) {
  return guard_writes_local(nt, n, nm, captured_only, 0);
}
/* True iff `id` is a static constant reference (`Foo`, `::Foo`, `A::B::C`)
   with no arbitrary expression as a ConstantPathNode parent. */
static int nf_const_path_is_static(const NodeTable *nt, int id) {
  for (int depth = 0; id >= 0 && depth < 64; depth++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_ConstantReadNode) return 1;
    if (k != NK_ConstantPathNode) return 0;
    int p = nt_ref(nt, id, "parent");
    if (p < 0) return 1;
    id = p;
  }
  return 0;
}
/* Could calling `cn` on `nil` (or `!` on the boolean result of a nil test)
   dispatch a user method (defined on NilClass, TrueClass/FalseClass for `!`,
   Object, Kernel, BasicObject, a mixin on them, or main)? For `!=`, also
   checks `==` since BasicObject#!= delegates to `==`. */
int an_nil_pred_reopened(Compiler *c, const char *cn) {
  if (!cn) return 1;
  if (elab_reopen_answers(c, "NilClass", cn) || elab_main_answers(c, cn)) return 1;
  if (sp_streq(cn, "!=") &&
      (elab_reopen_answers(c, "NilClass", "==") || elab_main_answers(c, "==")))
    return 1;
  if (sp_streq(cn, "!") &&
      (elab_reopen_answers(c, "TrueClass", "!") ||
       elab_reopen_answers(c, "FalseClass", "!")))
    return 1;
  return 0;
}
/* `x.is_a?(K)` (kind_of?, instance_of?) is true only for a non-nil x when nil
   is no instance of K: K is a static constant reference naming a program class,
   or a builtin class/exception the program does not reopen (String, Hash,
   StandardError, Errno::ENOENT), not a module (a module may be mixed into
   Object), and not NilClass, Object, BasicObject, or Kernel. Any other
   argument proves nothing, so the read stays may-be-nil. */
static int an_class_excludes_nil(Compiler *c, int p) {
  const NodeTable *nt = c->nt;
  int an = 0;
  const int *av = nt_call_args(nt, p, &an);
  if (an != 1) return 0;
  int arg = nt_paren_single(nt, av[0]);
  if (arg < 0 || !nf_const_path_is_static(nt, arg)) return 0;
  int ci = const_node_class_index(c, arg);
  if (ci >= 0) {
    const ClassInfo *cls = &c->classes[ci];
    if (comp_class_is_module(c, cls) || comp_basic_standin(c, ci)) return 0;
    if (cls->core_slot == CORE_NILCLASS || cls->core_slot == CORE_OBJECT ||
        cls->core_slot == CORE_BASIC_OBJECT || cls->core_slot == CORE_KERNEL) return 0;
    const char *nm = cls->name;
    return nm && !sp_streq(nm, "NilClass") && !sp_streq(nm, "Object") &&
           !sp_streq(nm, "BasicObject") && !sp_streq(nm, "Kernel");
  }
  const char *bn = const_node_builtin_name(c, arg);
  if (!bn) bn = const_node_errno_name(c, arg);
  if (!bn || sp_streq(bn, "NilClass") || sp_streq(bn, "Object") ||
      sp_streq(bn, "BasicObject") || sp_streq(bn, "Kernel")) return 0;
  return (is_builtin_class_name(bn) || is_builtin_exception_name(bn)) &&
         !is_builtin_module_name(bn);
}
/* Classify an atomic non-nil guard test on a local variable:
     x (or `x = expr` when allow_write != 0) -> +1 (truthy => non-nil)
     x.nil?                                  -> -1 (falsy  => non-nil)
     x == nil / nil == x                     -> -1 (falsy  => non-nil)
     x != nil / nil != x                     -> +1 (truthy => non-nil)
     x.is_a?(K) / kind_of?(K) / instance_of?(K) (where K excludes nil)
                                             -> +1 (truthy => non-nil)
   Rejects calls with blocks, safe-navigation calls (`nil&.nil?` and
   `nil&.==(nil)` evaluate to nil, i.e. falsy, so falsy does not prove non-nil),
   and any predicate that NilClass or its ancestors reopen.
   Returns +1 if truthy proves local *out_var is non-nil, -1 if falsy proves it
   is non-nil, or 0 otherwise. */
int an_nil_test_atom(Compiler *c, int node, int allow_write, int *out_var) {
  const NodeTable *nt = c->nt;
  node = nt_paren_single(nt, node);
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_LocalVariableReadNode || (allow_write && k == NK_LocalVariableWriteNode)) {
    if (out_var) *out_var = node;
    return 1;
  }
  if (k != NK_CallNode || nt_ref(nt, node, "block") >= 0 || nt_safe_nav(nt, node)) return 0;
  const char *cn = nt_str(nt, node, "name");
  int r = nt_ref(nt, node, "receiver");
  if (!cn || r < 0) return 0;
  int rp = nt_paren_single(nt, r);
  if (rp < 0) return 0;
  NodeKind rk = nt_kind(nt, rp);
  int an = 0;
  const int *av = nt_call_args(nt, node, &an);
  if (rk == NK_LocalVariableReadNode) {
    if (sp_streq(cn, "nil?")) {
      if (an != 0 || nt_ref(nt, node, "arguments") >= 0 || an_nil_pred_reopened(c, cn)) return 0;
      if (out_var) *out_var = rp;
      return -1;
    }
    if (is_kind_query(cn)) {
      if (an_nil_pred_reopened(c, cn) || !an_class_excludes_nil(c, node)) return 0;
      if (out_var) *out_var = rp;
      return 1;
    }
    if (an == 1 && is_eq_or_ne(cn)) {
      int ap = nt_paren_single(nt, av[0]);
      if (ap >= 0 && nt_kind(nt, ap) == NK_NilNode && !an_nil_pred_reopened(c, cn)) {
        if (out_var) *out_var = rp;
        return sp_streq(cn, "!=") ? 1 : -1;
      }
    }
    return 0;
  }
  if (rk == NK_NilNode && an == 1 && is_eq_or_ne(cn)) {
    int ap = nt_paren_single(nt, av[0]);
    if (ap >= 0 && nt_kind(nt, ap) == NK_LocalVariableReadNode && !an_nil_pred_reopened(c, cn)) {
      if (out_var) *out_var = ap;
      return sp_streq(cn, "!=") ? 1 : -1;
    }
  }
  return 0;
}
static int an_pred_implies_nonnil_d(Compiler *c, int p, Scope *scope, const char *nm,
                                    int when_truthy, int allow_write, int depth) {
  const NodeTable *nt = c->nt;
  p = nt_paren_single(nt, p);
  if (p < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, p);
  if (k == NK_AndNode) {
    int l = nt_ref(nt, p, "left"), r = nt_ref(nt, p, "right");
    if (when_truthy)
      return an_pred_implies_nonnil_d(c, r, scope, nm, 1, allow_write, depth + 1) ||
             (an_pred_implies_nonnil_d(c, l, scope, nm, 1, allow_write, depth + 1) &&
              !an_guard_writes_local(nt, r, nm, 0));
    return an_pred_implies_nonnil_d(c, l, scope, nm, 0, allow_write, depth + 1) &&
           an_pred_implies_nonnil_d(c, r, scope, nm, 0, allow_write, depth + 1);
  }
  if (k == NK_OrNode) {
    int l = nt_ref(nt, p, "left"), r = nt_ref(nt, p, "right");
    if (!when_truthy)
      return an_pred_implies_nonnil_d(c, r, scope, nm, 0, allow_write, depth + 1) ||
             (an_pred_implies_nonnil_d(c, l, scope, nm, 0, allow_write, depth + 1) &&
              !an_guard_writes_local(nt, r, nm, 0));
    return an_pred_implies_nonnil_d(c, l, scope, nm, 1, allow_write, depth + 1) &&
           an_pred_implies_nonnil_d(c, r, scope, nm, 1, allow_write, depth + 1);
  }
  if (k == NK_CallNode && nt_ref(nt, p, "block") < 0 && !nt_safe_nav(nt, p)) {
    const char *cn = nt_str(nt, p, "name");
    int r = nt_ref(nt, p, "receiver");
    if (cn && r >= 0 && sp_streq(cn, "!") && nt_ref(nt, p, "arguments") < 0 &&
        !an_nil_pred_reopened(c, "!"))
      return an_pred_implies_nonnil_d(c, r, scope, nm, !when_truthy, allow_write, depth + 1);
  }
  int var = -1;
  int pol = an_nil_test_atom(c, p, allow_write, &var);
  if (pol == 0 || (when_truthy ? pol < 0 : pol > 0)) return 0;
  const char *vn = nt_str(nt, var, "name");
  if (!vn || !sp_streq(vn, nm)) return 0;
  if (scope && comp_scope_of(c, var) != scope) return 0;
  return 1;
}
int an_pred_implies_nonnil(Compiler *c, int pred, Scope *scope, const char *nm,
                           int when_truthy, int allow_write) {
  return nm && an_pred_implies_nonnil_d(c, pred, scope, nm, when_truthy, allow_write, 0);
}
/* p truthy => local nm is not nil */
static int nf_truthy_implies(Compiler *c, int p, const char *nm) {
  return an_pred_implies_nonnil(c, p, NULL, nm, 1, 1);
}
/* p falsy => local nm is not nil */
static int nf_falsy_implies(Compiler *c, int p, const char *nm) {
  return an_pred_implies_nonnil(c, p, NULL, nm, 0, 1);
}
static int nf_region_writes(NF *f, int region, const char *nm) {
  if (f->rg_n * 2 >= f->rg_cap) {
    int ncap = f->rg_cap ? f->rg_cap * 2 : 256;
    NFRegion *nv = sp_xcalloc((size_t)ncap, sizeof *nv);
    for (int k = 0; k < f->rg_cap; k++) {
      if (!f->rg[k].name) continue;
      unsigned j = (sp_strhash(f->rg[k].name) * 31u + (unsigned)f->rg[k].region) & (unsigned)(ncap - 1);
      while (nv[j].name) j = (j + 1) & (unsigned)(ncap - 1);
      nv[j] = f->rg[k];
    }
    free(f->rg); f->rg = nv; f->rg_cap = ncap;
  }
  unsigned j = (sp_strhash(nm) * 31u + (unsigned)region) & (unsigned)(f->rg_cap - 1);
  while (f->rg[j].name) {
    if (f->rg[j].region == region && sp_streq(f->rg[j].name, nm)) return f->rg[j].w;
    j = (j + 1) & (unsigned)(f->rg_cap - 1);
  }
  int w = an_guard_writes_local(f->nt, region, nm, 0);
  f->rg[j].region = region; f->rg[j].name = nm; f->rg[j].w = (unsigned char)w;
  f->rg_n++;
  return w;
}
/* is a an ancestor of d (or d itself), looking no further out than region? */
static int nf_is_ancestor(NF *f, int a, int d, int region) {
  for (int n = d, g = 0; n >= 0 && g < 4096; n = f->par[n], g++) {
    if (n == a) return 1;
    if (n == region) return 0;
  }
  return 0;
}
/* a construct that can run its body again: the next pass, or a retry,
   reads after a write the pass before made */
static int nf_repeats(NodeKind k) {
  return k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_BlockNode ||
         k == NK_LambdaNode || k == NK_BeginNode;
}
/* Can a write of nm in the guarded region (subtree n) run before the read
   rd of it? A write on an earlier line can; one on the read's own line is
   taken to (the two are not ordered here), unless it is the write whose
   value holds the read (`cur = cur.nxt`: the read runs first); one on a
   later line can only when a loop, a block, a lambda or a begin inside the
   region holds both, whose next pass runs the read after it. */
static int nf_write_runs_first(NF *f, int n, const char *nm, int rd, long long rl, int region, int depth) {
  const NodeTable *nt = f->nt;
  if (n < 0 || depth > 512) return 0;
  switch (nt_kind(nt, n)) {
  case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode:
  case NK_LocalVariableAndWriteNode: case NK_LocalVariableOperatorWriteNode:
  case NK_LocalVariableTargetNode: {
    const char *wn = nt_str(nt, n, "name");
    if (wn && sp_streq(wn, nm) && !nf_is_ancestor(f, n, rd, region)) {
      long long wl = nt_int(nt, n, "node_line", 0);
      if (wl <= 0 || wl <= rl) return 1;
      for (int a = f->par[n], g = 0; a >= 0 && g < 4096; a = f->par[a], g++) {
        if (nf_repeats(nt_kind(nt, a)) && nf_is_ancestor(f, a, rd, region)) return 1;
        if (a == region) break;
      }
    }
    break;
  }
  case NK_DefNode: return 0;
  default: break;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (nf_write_runs_first(f, ch, nm, rd, rl, region, depth + 1)) return 1;
  return 0;
}
/* the region's writes of nm, as they bear on its read rd: none, or none
   that can run before the read */
static int nf_region_writes_before(NF *f, int region, const char *nm, int rd) {
  if (!nf_region_writes(f, region, nm)) return 0;
  long long rl = nt_int(f->nt, rd, "node_line", 0);
  if (rl <= 0) return 1;
  return nf_write_runs_first(f, region, nm, rd, rl, region, 0);
}
/* Does the program give nil a method `name` of its own (on NilClass, Object,
   Kernel, BasicObject, or at the top level), for call `call`? Then the call
   on nil raises nothing. */
static int nf_nil_user_method(Compiler *c, int call, const char *name) {
  static const int owners[] = { CORE_NILCLASS, CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
  if (call_target(c, call, -1, name, CT_TOP, NULL) >= 0) return 1;
  for (int i = 0; owners[i] >= 0; i++) {
    int k = comp_core_class(c, owners[i]);
    if (k >= 0 && call_target(c, call, k, name, 0, NULL) >= 0) return 1;
  }
  return 0;
}
/* Does evaluating n call, on every path through it, a method on local nm
   that nil does not answer? Such a call raises NoMethodError for a nil nm
   (the plan's nil target tests it), so a read of nm after it is not nil:
   `if key < t.key` then `t.left` reads a t the comparison dereferenced.
   The parts every evaluation runs: a call's receiver and arguments, a
   write's value, a conditional's or a loop's predicate, a jump's value, the
   left of `&&` and `||`, a list's statements, an Array's elements. */
static int nf_derefs(Compiler *c, int n, const char *nm, int depth) {
  const NodeTable *nt = c->nt;
  n = nt_paren_single(nt, n);
  if (n < 0 || depth > 64) return 0;
  switch (nt_kind(nt, n)) {
  case NK_CallNode: {
    int r = nt_ref(nt, n, "receiver");
    /* (as written: nil answers to_a, not the walk put ahead of it) */
    const char *cn = cplan_call_name(nt, n);
    if (r >= 0 && cn && !nt_safe_nav(nt, n) && nf_is_read_of(nt, r, nm) &&
        nt_kind(nt, nt_paren_single(nt, r)) == NK_LocalVariableReadNode &&
        comp_ntype(c, r) != TY_SYMBOL && !is_nil_method(cn) &&
        !nf_nil_user_method(c, n, cn)) return 1;
    if (r >= 0 && nf_derefs(c, r, nm, depth + 1)) return 1;
    int a = nt_ref(nt, n, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    for (int i = 0; i < an; i++) if (nf_derefs(c, av[i], nm, depth + 1)) return 1;
    return 0;
  }
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
  case NK_LocalVariableOperatorWriteNode: case NK_InstanceVariableOperatorWriteNode:
    return nf_derefs(c, nt_ref(nt, n, "value"), nm, depth + 1);
  case NK_IfNode: case NK_UnlessNode: case NK_WhileNode: case NK_UntilNode:
    return nf_derefs(c, nt_ref(nt, n, "predicate"), nm, depth + 1);
  case NK_AndNode: case NK_OrNode:
    return nf_derefs(c, nt_ref(nt, n, "left"), nm, depth + 1);
  case NK_ReturnNode: case NK_BreakNode: case NK_NextNode: {
    int an; const int *av = nt_call_args(nt, n, &an);
    for (int i = 0; i < an; i++) if (nf_derefs(c, av[i], nm, depth + 1)) return 1;
    return 0;
  }
  case NK_StatementsNode: case NK_ArrayNode: {
    int bn = 0; const int *b = nt_arr(nt, n, nt_kind(nt, n) == NK_ArrayNode ? "elements" : "body", &bn);
    for (int i = 0; i < bn; i++) if (nf_derefs(c, b[i], nm, depth + 1)) return 1;
    return 0;
  }
  default: return 0;
  }
}
/* A statement that leaves the list: `return`, `next`, `break`, `raise` */
static int nf_is_jump(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  s = nt_paren_single(nt, s);
  if (s < 0) return 0;
  if (nt_kind(nt, s) == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, s, "body", &n);
    return n > 0 && nf_is_jump(c, b[n - 1]);
  }
  NodeKind k = nt_kind(nt, s);
  if (k == NK_ReturnNode || k == NK_NextNode || k == NK_BreakNode) return 1;
  return cplan_kernel_diverges(c, s, -1, -1);
}
/* `return unless nm` / `raise ... if nm.nil?`: after it, nm is not nil */
static int nf_exit_guard(Compiler *c, int s, const char *nm) {
  const NodeTable *nt = c->nt;
  s = nt_paren_single(nt, s);
  if (s < 0) return 0;
  NodeKind k = nt_kind(nt, s);
  if (k == NK_OrNode)   /* `nm or return` */
    return nf_is_jump(c, nt_ref(nt, s, "right")) && nf_truthy_implies(c, nt_ref(nt, s, "left"), nm);
  if (!nt_is_cond_kind(k)) return 0;
  int els = nt_ref(nt, s, k == NK_IfNode ? "subsequent" : "else_clause");
  if (els >= 0 || !nf_is_jump(c, nt_ref(nt, s, "statements"))) return 0;
  int p = nt_ref(nt, s, "predicate");
  return k == NK_IfNode ? nf_falsy_implies(c, p, nm) : nf_truthy_implies(c, p, nm);
}

/* Forward-pass guard state for (StatementsNode p, local nm) at statement index
   `at` (0 < at < bn): returns 1 iff an earlier statement b[0..at-1] establishes
   a non-nil guard on nm with no intervening write of nm. Each (p, nm) prefix is
   extended lazily only through the largest `at` queried so reads near the start
   of a long block never classify or cache writes for its unused suffix. */
static int nf_stmt_guarded_at(NF *f, int p, const int *b, int bn, const char *nm, int at) {
  if (f->sg_n * 2 >= f->sg_cap) {
    int ncap = f->sg_cap ? f->sg_cap * 2 : 128;
    NFStmtGuard *ns = sp_xcalloc((size_t)ncap, sizeof *ns);
    for (int k = 0; k < f->sg_cap; k++) {
      if (!f->sg[k].name) continue;
      unsigned j = nf_ivar_hash(f->sg[k].stmts, f->sg[k].name) & (unsigned)(ncap - 1);
      while (ns[j].name) j = (j + 1) & (unsigned)(ncap - 1);
      ns[j] = f->sg[k];
    }
    free(f->sg); f->sg = ns; f->sg_cap = ncap;
  }
  unsigned j = nf_ivar_hash(p, nm) & (unsigned)(f->sg_cap - 1);
  while (f->sg[j].name) {
    if (f->sg[j].stmts == p && sp_streq(f->sg[j].name, nm)) break;
    j = (j + 1) & (unsigned)(f->sg_cap - 1);
  }
  NFStmtGuard *e = &f->sg[j];
  if (!e->name) {
    int cap = at + 1 < 16 ? 16 : at + 1;
    if (cap > bn) cap = bn;
    e->stmts = p;
    e->name = nm;
    e->guarded = sp_xmalloc((size_t)cap);
    e->guarded[0] = 0;
    e->n = 1;
    e->cap = cap;
    f->sg_n++;
  }
  if (at >= e->cap) {
    int ncap = e->cap ? e->cap : 16;
    while (ncap <= at) ncap *= 2;
    if (ncap > bn) ncap = bn;
    e->guarded = sp_xrealloc(e->guarded, (size_t)ncap);
    e->cap = ncap;
  }
  Compiler *c = f->c;
  while (e->n <= at) {
    int i = e->n - 1;
    unsigned char g = e->guarded[i];
    int eg = nf_exit_guard(c, b[i], nm);
    if (eg) g = 1;
    else if (nf_region_writes(f, b[i], nm)) g = 0;
    else if (nf_derefs(c, b[i], nm, 0)) g = 1;
    e->guarded[e->n++] = g;
  }
  return e->guarded[at];
}

/* Is the read rd of local nm (slot lv) under a guard that proves it is not
   nil, with no write of nm between the guard and the read
   (nf_region_writes_before: a write after the read in the guarded region is
   no write between, unless a loop in the region runs the read again)? An
   earlier statement of the same list that calls a method on nm which nil
   does not answer (nf_derefs) is such a guard: it raised for a nil.
   Walks out to the method, a block or a lambda, which may run after the
   slot changed. */
static int nf_local_guarded(NF *f, int rd, const char *nm, const LocalVar *lv) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  if (!f->par || lv->proc_rebinds) return 0;
  int cur = rd;
  for (int guard = 0; guard < 4096; guard++) {
    int p = f->par[cur];
    if (p < 0) return 0;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_DefNode || pk == NK_LambdaNode || pk == NK_BlockNode || pk == NK_ClassNode ||
        pk == NK_ModuleNode || pk == NK_SingletonClassNode) return 0;
    int region = -1;
    if ((nt_is_cond_kind(pk)) && cur != nt_ref(nt, p, "predicate")) {
      int pr = nt_ref(nt, p, "predicate");
      int in_then = cur == nt_ref(nt, p, "statements");
      int then_ok = pk == NK_IfNode ? nf_truthy_implies(c, pr, nm) : nf_falsy_implies(c, pr, nm);
      int else_ok = pk == NK_IfNode ? nf_falsy_implies(c, pr, nm) : nf_truthy_implies(c, pr, nm);
      if (in_then ? then_ok : else_ok) region = cur;
      /* a predicate that dereferenced nm ran before either branch */
      else if (nf_derefs(c, pr, nm, 0)) region = cur;
    }
    else if (pk == NK_AndNode && cur == nt_ref(nt, p, "right") &&
             nf_truthy_implies(c, nt_ref(nt, p, "left"), nm)) region = cur;
    else if (pk == NK_OrNode && cur == nt_ref(nt, p, "right") &&
             nf_falsy_implies(c, nt_ref(nt, p, "left"), nm)) region = cur;
    /* not a loop that tests after its body (`begin ... end while nm`,
       Prism's begin-modifier flag): that body runs once before the test */
    else if (pk == NK_WhileNode && !nt_loop_post(nt, p) && cur == nt_ref(nt, p, "statements") &&
             (nf_truthy_implies(c, nt_ref(nt, p, "predicate"), nm) || nf_derefs(c, nt_ref(nt, p, "predicate"), nm, 0)))
      region = cur;
    else if (pk == NK_UntilNode && !nt_loop_post(nt, p) && cur == nt_ref(nt, p, "statements") &&
             (nf_falsy_implies(c, nt_ref(nt, p, "predicate"), nm) || nf_derefs(c, nt_ref(nt, p, "predicate"), nm, 0)))
      region = cur;
    if (region >= 0) {
      if (!nf_region_writes_before(f, region, nm, rd)) return 1;
    }
    else if (pk == NK_StatementsNode) {
      int bn = 0; const int *b = nt_arr(nt, p, "body", &bn);
      int at = cur >= 0 && cur < nt->count ? f->stmt_pos[cur] : -1;
      if (at < 0 || at >= bn || b[at] != cur) {
        at = -1;
        for (int i = 0; i < bn; i++) if (b[i] == cur) { at = i; break; }
      }
      if (at > 0) {
        if (bn >= 4) {
          if (nf_stmt_guarded_at(f, p, b, bn, nm, at) && !nf_region_writes_before(f, b[at], nm, rd)) return 1;
        }
        else {
          for (int i = at - 1; i >= 0; i--) {
            int exit_guard = nf_exit_guard(c, b[i], nm);
            if (!exit_guard && nf_region_writes(f, b[i], nm)) break;
            if (exit_guard || nf_derefs(c, b[i], nm, 0)) {
              int clean = 1;
              for (int j = i + 1; j <= at && clean; j++)
                clean = j == at ? !nf_region_writes_before(f, b[j], nm, rd) : !nf_region_writes(f, b[j], nm);
              if (clean) return 1;
              break;
            }
          }
          /* (a write of nm here runs after what a statement further out proves: no walk past it) */
          for (int i = at - 1; i >= 0; i--)
            if (nt_kind(nt, b[i]) == NK_LocalVariableWriteNode && nt_str(nt, b[i], "name") && sp_streq(nt_str(nt, b[i], "name"), nm)) return 0;
        }
      }
    }
    cur = p;
  }
  return 0;
}

/* ---- the node fact ---- */

/* the value of a list: its last statement, nil when it is empty */
static int nf_list(NF *f, int st) {
  if (st < 0) return NFW_NIL;
  if (nt_kind(f->nt, st) != NK_StatementsNode) return nf_expr(f, st);
  int n = 0; const int *b = nt_arr(f->nt, st, "body", &n);
  return n == 0 ? NFW_NIL : nf_expr(f, b[n - 1]);
}
/* merge two nil reasons (nf_or is defined above beside nf_set) */

static Compiler *nf_sort_c;
static int nf_byname_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  int r = strcmp(nf_sort_c->scopes[x].name, nf_sort_c->scopes[y].name);
  return r ? r : x - y;
}
/* the first entry of the name index named `name`, or nbyname */
static int nf_byname_first(NF *f, const char *name) {
  int lo = 0, hi = f->nbyname;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (strcmp(f->c->scopes[f->byname[mid]].name, name) < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo;
}

/* the value of a user method mi a call reaches, and of every override a
   switch on the receiver's class may take instead */
static int nf_method_value(NF *f, int mi, int owner, int dispatch, const char *name) {
  Compiler *c = f->c;
  if (mi < 0 || mi >= c->nscopes) return NFW_OPAQUE;
  int r = nf_slot_why(f, &c->scopes[mi].ret_obj_may_nil);
  if ((dispatch == CP_SWITCH || dispatch == CP_PER_ARM) && name && owner != -1)
    for (int j = nf_byname_first(f, name); j < f->nbyname; j++) {
      Scope *s = &c->scopes[f->byname[j]];
      if (!sp_streq(s->name, name)) break;
      if (nf_switch_reaches(c, mi, f->byname[j], owner)) r = nf_or(r, nf_slot_why(f, &s->ret_obj_may_nil));
    }
  return r;
}

static int nf_reader_cmp(const void *a, const void *b) {
  const NFReader *x = a, *y = b;
  int r = strcmp(x->name, y->name);
  return r ? r : x->cls - y->cls;
}
/* the value of attr reader `name` on a boxed receiver: the ivar of each class
   that declares one */
static int nf_boxed_reader(NF *f, const char *name) {
  int lo = 0, hi = f->nrdname;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (strcmp(f->rdname[mid].name, name) < 0) lo = mid + 1;
    else hi = mid;
  }
  if (lo >= f->nrdname || !sp_streq(f->rdname[lo].name, name)) return NFW_NONE;
  const NFIvar *e = nf_ivar_slot(f, NF_BOXED_READER, name);
  if (e->val_round == f->round) return e->val;
  int why = NFW_NONE;
  for (int j = lo; j < f->nrdname && nf_open(why) && sp_streq(f->rdname[j].name, name); j++)
    why = nf_or(why, nf_ivar(f, f->rdname[j].cls, ivar_name_of(name)));
  NFIvar *w = nf_ivar_slot(f, NF_BOXED_READER, name);
  w->val = (unsigned char)why; w->val_round = f->round;
  return why;
}

/* the receiver's class an element read misses on (Array, Hash) */
static int nf_container(TyKind t) {
  return ty_is_array(t) || ty_is_obj_array(t) || ty_is_hash(t) || t == TY_POLY;
}

typedef struct { Compiler *c; const int *av; int an; } NfArgCtx;
static TyKind nf_arg_kind(const void *ud, int i) {
  const NfArgCtx *x = ud;
  return i >= 0 && i < x->an ? comp_ntype(x->c, x->av[i]) : TY_UNKNOWN;
}

static int nf_recv_elem_nil(NF *f, int r, TyKind rt, TyKind res_t) {
  return r >= 0 && res_t == ty_array_elem(rt) && nf_elem_tracked(rt) && nf_elem(f, r, 0);
}

static int nf_next_nil(NF *f, int n, int depth);
static int nf_bop_argc(const NodeTable *nt, const int *av, int an) {
  if (an > 0 && av && nt_kind(nt, av[an - 1]) == NK_KeywordHashNode) an--;
  return an;
}

/* ---- a native object that holds no String (`native_share ... "nil"`) ----
   The native class at or above k, -1 for none */
static int nf_native_root(const Compiler *c, int k) {
  for (int d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++)
    if (c->classes[k].is_native_class) return k;
  return -1;
}
/* Does a binding of native class nk named nm (a constructor when ctor) hold or answer nil, `native_share ... "nil"`? */
static int nf_native_none_binding(const Compiler *c, int nk, const char *nm, int ctor) {
  for (int i = 0; nm && i < c->n_native_methods; i++) {
    const NativeMethod *m = &c->native_methods[i];
    if (m->class_id == nk && m->kind == ctor && (m->share & NSH_NONE) && sp_streq(m->name, nm)) return 1;
  }
  return 0;
}
/* May the first argument of such a constructor be nil? */
static int nf_native_none_arg(NF *f, int a) {
  TyKind at = comp_ntype(f->c, a);
  return at == TY_NIL || at == TY_POLY || (nf_tracked(f->c, at) && nf_expr(f, a) != NFW_NONE);
}
/* A program can make such an object: a constructor handed a String that may
   be nil, or a nil (as the round reads the slots); or an `open` whose block
   lets one out (native_none_open, set before) */
static void nf_native_none_ctors(NF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  int any = 0;
  for (int k = 0; k < c->nclasses && !any; k++) any = c->classes[k].is_native_class;
  if (!any) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    int r = nt_ref(nt, id, "receiver");
    if (!cn || r < 0 || !is_new_name(cn) || !nt_is_const_ref_kind(nt_kind(nt, r))) continue;
    /* (a call in a method the C does not write makes none) */
    const Scope *cs = comp_scope_of(c, id);
    if (cs && !scope_written(c, cs)) continue;
    int nk = nf_native_root(c, const_node_class_index(c, r));
    if (nk < 0 || c->classes[nk].native_none || !nf_native_none_binding(c, nk, "new", 1)) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || av[0] < 0) continue;
    if (nf_native_none_arg(f, av[0])) { c->classes[nk].native_none = 1; f->changed = 1; }
  }
  /* (a subclass's initialize handing its super a nil String: the in-place twin's) */
  NT_FOREACH_KIND(nt, NK_SuperNode, id) {
    const Scope *cs = comp_scope_of(c, id);
    if (!cs || !scope_written(c, cs) || cs->is_cmethod || !cs->name || !is_initialize_name(cs->name)) continue;
    int nk = nf_native_root(c, cs->class_id);
    if (nk < 0 || nk == cs->class_id || c->classes[nk].native_none) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    if (an >= 1 && av[0] >= 0 && nf_native_none_arg(f, av[0])) { c->classes[nk].native_none = 1; f->changed = 1; }
  }
}

static int nf_call(NF *f, int v) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  const char *nm = nt_str(nt, v, "name");
  /* a call typed nil answers nil, as a `nil` literal does: a method whose
     value is only nil (`def none = nil`, one ending in a loop), `puts`,
     `loop { break }`. Beside an object (`c ? Pt.new : none`) that nil
     reaches the tracked slot the join makes. Not a void call (`raise`, a
     method that only raises): it answers nothing. */
  if (comp_ntype(c, v) == TY_NIL) return NFW_NIL;
  /* only a tracked value's nil: the slots it can reach are tracked */
  if (!nf_tracked(f->c, comp_ntype(c, v))) return NFW_NONE;
  if (nt_safe_nav(nt, v)) return NFW_SAFE_NAV;
  if (!nm) return NFW_OPAQUE;
  int r = nt_ref(nt, v, "receiver");
  int a = nt_ref(nt, v, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  int owner = -1, dispatch = CP_NONE;
  int pmi = nf_plan(f, v, &owner, &dispatch);
  if (pmi >= 0) return nf_method_value(f, pmi, owner, dispatch, nm);
  TyKind rt = comp_ntype(c, r);
  /* a binding that answers nil while its object holds no String, where the program can make one */
  if (r >= 0 && ty_is_object(rt)) {
    int nk = nf_native_root(c, ty_object_class(rt));
    if (nk >= 0 && (c->classes[nk].native_none || c->classes[nk].native_none_open) &&
        nf_native_none_binding(c, nk, nm, 0))
      return NFW_NIL;
  }
  if (is_new_name(nm) || is_allocate_name(nm)) return NFW_NONE;
  /* an attr reader: its ivar */
  if (ty_is_object(rt) || r < 0) {
    int cls = ty_is_object(rt) ? ty_object_class(rt) : -1;
    if (r < 0) {
      Scope *s = comp_scope_of(c, v);
      cls = s && !s->is_cmethod ? s->class_id : -1;
    }
    if (cls >= 0 && call_attr_target(c, -1, cls, nm, 0, NULL)) {
      const char *ivn = NULL;
      ivn = ivar_name_of(nm);
      return nf_ivar(f, cls, ivn);
    }
  }
  /* on a boxed value: the ivar of each class that has the reader (an Array's or a Hash's call raises for
     the nil itself, so its test is worth its time only beside a NilClass method; a String's raises too,
     and beside one its slot would not hold nil's answer of another type) */
  TyKind vt = comp_ntype(c, v);
  if (r >= 0 && rt == TY_POLY && an == 0 && (ty_is_object(vt) || (f->nil_methods && (ty_is_array(vt) || ty_is_hash(vt))))) {
    int why = nf_boxed_reader(f, nm);
    if (why != NFW_NONE) return why;
  }
  int blk = nt_ref(nt, v, "block");
  /* `then` with a literal block answers its block's value,
     which can be the receiver's nil (a route of the shared String, which a
     parameter it is handed may then bind) */
  if (r >= 0 && is_then_alias(nm)) {
    /* the tail's value, or a `next`'s (as a yielded block's value is read) */
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode)
      return nf_or(nf_list(f, nt_ref(nt, blk, "body")), nf_next_nil(f, nt_ref(nt, blk, "body"), 0));
  }
  /* File.open's block form answers its block's last statement too
     (file_open_answer_block: no `next` or `break`) */
  if (blk >= 0 && file_open_answer_block(c, v) == blk) return nf_list(f, nt_ref(nt, blk, "body"));
  int pan = nf_bop_argc(nt, av, an);
  NfArgCtx actx = { c, av, pan };
  TyKind res_t = comp_ntype_settled(c, v);
  BopNilKind nk = bop_nil_kind(r >= 0 ? rt : BOP_KERNEL, nm, pan, blk >= 0, nf_arg_kind, &actx);
  switch (nk) {
  case BOPN_RECV:
    return r >= 0 ? nf_expr(f, r) : NFW_NONE;
  case BOPN_SELF_OR_NIL:
    return NFW_NIL;
  case BOPN_TAKEN:
    if (r >= 0 && ty_is_obj_array(rt)) return NFW_TAKEN;
    return nf_recv_elem_nil(f, r, rt, res_t) ? NFW_ELEM_NIL : NFW_ELEM;
  case BOPN_ELEM_ONLY:
    return nf_recv_elem_nil(f, r, rt, res_t) ? NFW_ELEM_NIL : NFW_NONE;
  case BOPN_MAY_NIL:
    if (nf_recv_elem_nil(f, r, rt, res_t)) return NFW_ELEM_NIL;
    return r >= 0 && (nf_container(rt) || ty_is_string(rt)) ? NFW_ELEM : NFW_NIL;
  case BOPN_NONE:
    return NFW_NONE;
  case BOPN_UNKNOWN:
    break;
  }
  /* the builtin surface: an object-typed answer of a call it does not model
     (send, instance_variable_get, a Method's or a Proc's call, a yield's
     value through then) may be nil; a builtin-typed one is taken as not nil
     (see the header) */
  return ty_is_object(comp_ntype(c, v)) ? NFW_OPAQUE : NFW_NONE;
}

/* ---- one level in: an Array whose elements may be nil ----
   The header's first unproven shape, modeled for the Arrays whose elements
   are pointers (an object's, a String's, an Array's), where nil is NULL: a
   slot's flag (obj_elem_may_nil, an ivar's by its class family) says an
   element may be nil because the program stores a nil it writes into the
   Array -- the nils cplan_nil arms a builtin call for, not one the
   analysis cannot bound -- or leaves a gap a write past the end fills with
   nil (array_mutation_stores, strict: a pointer Array has no run-time flag
   to catch a gap the mark misses, as an Integer Array's may_nil does),
   through any name of it. A block parameter an iteration over such an
   Array binds, and an element a read or a pick takes out of it, may then
   be nil (NFW_ELEM_NIL). An Array built by pushes or a map of values that
   cannot be nil is unmarked, so a hot loop over it pays for no test. */

static LocalVar *nf_local_of(NF *f, int node, const char *nm);
static int nf_next_nil(NF *f, int n, int depth);
typedef struct { NF *f; int max_depth; int hit_cap; } NfElemCtx;
static int nf_next_elem_walk(VoWalk *w, NfElemCtx *ctx, int n, int depth, int edepth);
static int nf_next_elem(NF *f, int n, int depth);
static int nf_unwrap_lowered_enum_call(const NodeTable *nt, int id, const char *cn,
                                       int *recv_out, int *argc_out, char *name_buf, size_t buf_sz);

/* an Array whose elements are pointers, NULL for nil (an Integer or Float
   Array holds the sentinel instead: analyze_nullable.c's nullable_int_elem) */
static int nf_elem_tracked(TyKind t) {
  return (ty_is_array(t) || ty_is_obj_array(t)) && nil_fact_tracked(ty_array_elem(t));
}

/* a nil the program writes, as cplan_nil reads one */
static int nf_written_nil(int why) {
  return why == NFW_NIL || why == NFW_NO_ELSE || why == NFW_SAFE_NAV || why == NFW_UNSET ||
         why == NFW_ELEM_NIL || why == NFW_TAKEN;
}

/* An ivar's element flag sits on the topmost class of the family that
   carries the ivar (nullable_elem_ivar_in, where repr_of_ivar reads it), so
   a store through one class's @items guards that family's reads, not an
   unrelated class's @items. A write no family carries -- in a module, which
   every includer's instances run, a class-level ivar, or an ivar the
   method's own class does not hold -- marks the name (NF_ELEM_IVAR), which
   every family's read of it takes too; a read no family carries takes any
   write of the name (NF_ELEM_ANY). */
static int nf_elem_ivar_root(NF *f, int cls, const char *ivn) {
  ClassInfo *ci = NULL;
  if (cls < 0 || cls >= f->c->nclasses || f->mod[cls] || nullable_elem_ivar_in(f->c, cls, ivn, &ci) < 0 || !ci)
    return -1;
  return (int)(ci - f->c->classes);
}

static void nf_elem_add(NF *f, int *fl, int bits) {
  if ((*fl | bits) != *fl) { *fl |= bits; f->changed = 1; }
}

/* Ivar ivn's element flag (NF_EL_*) as a method of class cls (-1: none)
   reads it, after adding `bits` to it through that method. */
static int nf_elem_ivar_op(NF *f, int cls, const char *ivn, int bits) {
  int root = nf_elem_ivar_root(f, cls, ivn);
  if (bits) {
    nf_elem_add(f, &nf_ivar_slot(f, root >= 0 ? root : NF_ELEM_IVAR, ivn)->ewr, bits);
    nf_elem_add(f, &nf_ivar_slot(f, NF_ELEM_ANY, ivn)->ewr, bits);
  }
  if (root < 0) return nf_ivar_slot(f, NF_ELEM_ANY, ivn)->ewr;
  return nf_ivar_slot(f, root, ivn)->ewr | nf_ivar_slot(f, NF_ELEM_IVAR, ivn)->ewr;
}

/* The element flag (NF_EL_*) of the slot node v reads or writes, after
   adding `bits` to it: a local's, a global's, a constant's, a class
   variable's (by name), an ivar's (nf_elem_ivar_op), or the ivar an attr
   reader hands out. -1 when v names no slot. */
static int nf_elem_slot_op(NF *f, int v, int bits) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  v = nt_paren_single(nt, v);
  if (v < 0) return -1;
  const char *nm = nt_str(nt, v, "name");
  if (!nm) return -1;
  int *fl = NULL;
  switch (nt_kind(nt, v)) {
  case NK_LocalVariableReadNode: case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode:
  case NK_LocalVariableAndWriteNode: {
    LocalVar *lv = nf_local_of(f, v, nm);
    fl = lv ? &lv->obj_elem_may_nil : NULL;
    break;
  }
  case NK_GlobalVariableReadNode: case NK_GlobalVariableWriteNode: case NK_GlobalVariableOrWriteNode:
  case NK_GlobalVariableAndWriteNode: {
    LocalVar *g = nm[0] == '$' ? comp_gvar(c, comp_resolve_gvar(c, nm + 1)) : NULL;
    fl = g ? &g->obj_elem_may_nil : NULL;
    break;
  }
  case NK_ConstantReadNode: case NK_ConstantWriteNode: case NK_ConstantOrWriteNode:
  case NK_ConstantAndWriteNode: {
    LocalVar *k = comp_const_at(c, v);
    fl = k ? &k->obj_elem_may_nil : NULL;
    break;
  }
  case NK_InstanceVariableReadNode: case NK_InstanceVariableWriteNode:
  case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode: {
    /* a class method's ivar is the class's own slot: no family's */
    Scope *s = comp_scope_of(c, v);
    int cls = !s || s->is_cmethod ? -1 : s->class_id >= 0 ? s->class_id : c->toplevel_class;
    return nf_elem_ivar_op(f, cls, nm, bits);
  }
  case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode:
  case NK_ClassVariableAndWriteNode:
    fl = &nf_ivar_slot(f, NF_CVAR, nm)->ewr;
    break;
  case NK_CallNode: {
    int r = nt_ref(nt, v, "receiver");
    TyKind rt = comp_ntype(c, r);
    const char *ivn = NULL;
    MethodLookup rml = { .def_class = -1 };
    if (r < 0 || !ty_is_object(rt) || nt_ref(nt, v, "arguments") >= 0 ||
        !call_attr_target(c, -1, ty_object_class(rt), nm, 0, &rml) || rml.def_class < 0)
      return -1;
    int dc = rml.def_class;
    ivn = ivar_name_of(comp_resolve_alias(c, ty_object_class(rt), nm));
    return nf_elem_ivar_op(f, dc, ivn, bits);
  }
  default:
    return -1;
  }
  if (!fl) return -1;
  nf_elem_add(f, fl, bits);
  return *fl;
}

static void nf_elem_mark(NF *f, int slot_node, int why) {
  if (why) (void)nf_elem_slot_op(f, slot_node, NF_EL_HOLDS);
}

/* An Array is a reference: a nil stored through one name of it (`b = a;
   b << nil`, a parameter, a reader's value) lands where every other name
   reads it. Mark the slots the Array value v is read out of as stored
   into: a slot, the ivar an attr reader or a method's last value hands
   out, the receiver of a mutator that answers it (`a.push(x)`), either
   branch of a choice. A copy (dup, a filter, `+`) is another Array and
   stays unmarked. Only a store goes back: an Array that merely received
   one that holds nil (a parameter bound from it) marks no other caller's. */
static VoAction nf_back_node(VoWalk *w, int v, int depth, void *ud) {
  NF *f = ud;
  const NodeTable *nt = f->nt;
  switch (nt_kind(nt, v)) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_IfNode: case NK_UnlessNode:
  case NK_CaseNode: case NK_CaseMatchNode: case NK_BeginNode: case NK_RescueModifierNode:
  case NK_AndNode: case NK_OrNode:
    return VO_CONT;
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
  case NK_ClassVariableWriteNode: case NK_ConstantWriteNode:
    (void)nf_elem_slot_op(f, v, NF_EL_HOLDS | NF_EL_STORED);
    return VO_CONT;
  case NK_CallNode: {
    if (nf_elem_slot_op(f, v, NF_EL_HOLDS | NF_EL_STORED) >= 0) return VO_STOP_0;
    int pmi = nf_plan(f, v, NULL, NULL);
    /* the depth is passed unchanged: a method body is a structure node (a
       StatementsNode, a BeginNode, parentheses), which costs the level */
    if (pmi >= 0) { (void)vo_walk_node(w, f->c->scopes[pmi].body, depth); return VO_STOP_0; }
    if (mutated_array(f->c, v) != v) (void)vo_walk_node(w, nt_ref(nt, v, "receiver"), depth + 1);
    return VO_STOP_0;
  }
  default:
    (void)nf_elem_slot_op(f, v, NF_EL_HOLDS | NF_EL_STORED);
    return VO_STOP_0;
  }
}

static void nf_elem_mark_back(NF *f, int v, int depth) {
  if (depth > 8) return;
  static const VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT | VO_FOLLOW_WRITES,
    .max_depth = 8,
    .on_node = nf_back_node,
  };
  VoConfig c2 = cfg;
  c2.max_depth = 8 - depth;
  (void)vo_walk_run(f->c, &c2, v, f);
}

/* Mark back Array sources returned via `next expr` in block body n (not inside
   a nested block, lambda, or def). `next *x` and multi-arg `next a, b` build a
   fresh Array rather than aliasing an existing one. */
static void nf_next_mark_back(NF *f, int n, int depth) {
  const NodeTable *nt = f->nt;
  if (n < 0 || depth > 512) return;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_callable_kind(k)) return;
  if (k == NK_NextNode) {
    int an; const int *av = nt_call_args(nt, n, &an);
    if (an == 1 && nt_kind(nt, av[0]) != NK_SplatNode)
      nf_elem_mark_back(f, av[0], 0);
    return;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    nf_next_mark_back(f, ch, depth + 1);
}

/* Can an element of the Array node v's value be nil (NFW_ELEM_NIL, else
   0)? A slot's flag, a literal's elements, what `Array.new` or a map
   fills it with, and the receiver's or the operands' own elements for a
   call that hands them on (a filter, a slice, a copy, a mutator, `+`). */
static int nf_elem_vp_special(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)depth; (void)ud;
  if (leaf->kind == VPK_NIL) return 0;
  return leaf->kind == VPK_GAVE_UP ? 1 : 0;
}

static int nf_elem_body(VoWalk *w, NF *f, int mb, int depth) {
  if (mb < 0 || mb >= f->nt->count) return 0;
  unsigned char em = f->ememo[mb];
  if (em == 1) return 0;
  if (em == 2) return 1;
  VoMemo *m = vo_walk_memo(w);
  VoFrame fr;
  VoProbe pr = vo_pred_enter(m, vo_key_method(mb), depth, &fr);
  if (pr != VOR_EXPLORE) return pr;
  int r = vo_walk_node(w, mb, depth + 1);
  r = vo_pred_leave(m, &fr, r);
  unsigned char st = m->entries[fr.slot].state;
  if (st == VOS_TRUE_COMPLETE) f->ememo[mb] = 2;
  else if (st == VOS_FALSE_COMPLETE && f->expr_depth == 0) f->ememo[mb] = 1;
  return r;
}

static VoAction nf_elem_node_body(VoWalk *w, int v, int depth, NfElemCtx *ctx) {
  NF *f = ctx->f;
  const NodeTable *nt = f->nt;
  unsigned char em = f->ememo[v];
  if (em == 1) return VO_STOP_0;
  if (em == 2) return VO_STOP_1;
  if (depth >= ctx->max_depth) ctx->hit_cap = 1;
  switch (nt_kind(nt, v)) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_IfNode: case NK_UnlessNode:
  case NK_CaseNode: case NK_CaseMatchNode: case NK_BeginNode: case NK_RescueModifierNode:
  case NK_AndNode: case NK_OrNode:
  case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
  case NK_ClassVariableWriteNode: case NK_ConstantWriteNode:
    return VO_CONT;
  case NK_ArrayNode: {
    int en = 0; const int *ev = nt_arr(nt, v, "elements", &en);
    for (int i = 0; i < en; i++) {
      int hit = nt_kind(nt, ev[i]) == NK_SplatNode
                  ? vo_walk_node(w, nt_ref(nt, ev[i], "expression"), depth + 1)
                  : nf_written_nil(nf_expr(f, ev[i])) != 0;
      if (hit) return VO_STOP_1;
    }
    return VO_STOP_0;
  }
  case NK_CallNode: {
    int fl = nf_elem_slot_op(f, v, 0);
    if (fl >= 0) return fl ? VO_STOP_1 : VO_STOP_0;
    const char *nm = nt_str(nt, v, "name");
    int r = nt_ref(nt, v, "receiver"), blk = nt_ref(nt, v, "block");
    int a = nt_ref(nt, v, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (!nm) return VO_STOP_0;
    if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) blk = -1;
    int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1;
    /* `Array.new(n)`'s nils, `Array.new(n, v)`'s v, a block's values */
    if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && is_array_constructor(nt_str(nt, r, "name"), nm)) {
      if (blk >= 0) return nf_written_nil(nf_or(nf_list(f, body), nf_next_nil(f, body, 0))) ? VO_STOP_1 : VO_STOP_0;
      if (an == 1 && !nf_elem_tracked(comp_ntype(f->c, av[0]))) return VO_STOP_1;
      return (an == 2 && nf_written_nil(nf_expr(f, av[1]))) ? VO_STOP_1 : VO_STOP_0;
    }
    /* a user method's value: its body's last value; a lowered __enum_*
       builtin routes through bop_elem_nil_kind on its receiver and block
       first, falling back to its body when no element rule matches */
    int pmi = nf_plan(f, v, NULL, NULL);
    char ebuf[64];
    int er = -1, ean = 0;
    if (pmi >= 0) {
      if (f->c->scopes[pmi].name &&
          nf_unwrap_lowered_enum_call(nt, v, f->c->scopes[pmi].name, &er, &ean, ebuf, sizeof ebuf)) {
        r = er;
        nm = ebuf;
        av = av ? av + 1 : NULL;
        an = ean;
      } else {
        int mb = f->c->scopes[pmi].body;
        return (mb >= 0 && nf_elem_body(w, f, mb, depth)) ? VO_STOP_1 : VO_STOP_0;
      }
    }
    /* `then` and File.open with a literal block answer the block's value
       (nf_call): their elements are its last value's, and a `next`'s
       (file_open_answer_block takes no block with one) */
    if (blk >= 0 && pmi < 0 && ((r >= 0 && is_then_alias(nm)) || file_open_answer_block(f->c, v) == blk))
      return (vo_walk_node(w, body, depth + 1) || nf_next_elem_walk(w, ctx, body, 0, depth)) ? VO_STOP_1 : VO_STOP_0;
    TyKind rt = r >= 0 ? comp_ntype(f->c, r) : TY_UNKNOWN;
    if (r < 0) return VO_STOP_0;
    int pan = nf_bop_argc(nt, av, an);
    NfArgCtx actx = { f->c, av, pan };
    BopElemNil ek = bop_elem_nil_kind(rt, nm, pan, blk >= 0, nf_arg_kind, &actx);
    if (ek == BOPEL_MAY_NIL) return VO_STOP_1;
    if (ek != BOPEL_MAP && ek != BOPEL_FLAT_MAP && !nf_elem_tracked(rt)) {
      if (pmi >= 0) {
        int mb = f->c->scopes[pmi].body;
        return (mb >= 0 && nf_elem_body(w, f, mb, depth)) ? VO_STOP_1 : VO_STOP_0;
      }
      return VO_STOP_0;
    }
    switch (ek) {
    case BOPEL_MAP:
      return (blk >= 0 && nf_written_nil(nf_or(nf_list(f, body), nf_next_nil(f, body, 0)))) ? VO_STOP_1 : VO_STOP_0;
    case BOPEL_FLAT_MAP:
      if (blk < 0) return VO_STOP_0;
      return (vo_walk_node(w, body, depth + 1) || nf_next_elem_walk(w, ctx, body, 0, depth) ||
              nf_written_nil(nf_or(nf_list(f, body), nf_next_nil(f, body, 0)))) ? VO_STOP_1 : VO_STOP_0;
    case BOPEL_MERGE:
      for (int k = 0; k < an; k++) if (vo_walk_node(w, av[k], depth + 1)) return VO_STOP_1;
      return vo_walk_node(w, r, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    case BOPEL_RECV:
      return vo_walk_node(w, r, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    case BOPEL_MAY_NIL:
      return VO_STOP_1;
    case BOPEL_NONE:
      break;
    }
    if (pmi >= 0) {
      int mb = f->c->scopes[pmi].body;
      return (mb >= 0 && nf_elem_body(w, f, mb, depth)) ? VO_STOP_1 : VO_STOP_0;
    }
    if ((is_slice_alias(nm) && slice_read_call(f->c, v)) || mutated_array(f->c, v) != v)
      return vo_walk_node(w, r, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    return VO_STOP_0;
  }
  default:
    return nf_elem_slot_op(f, v, 0) > 0 ? VO_STOP_1 : VO_STOP_0;
  }
}

static VoAction nf_elem_node(VoWalk *w, int v, int depth, void *ud) {
  NfElemCtx *ctx = ud;
  NF *f = ctx->f;
  VoWalk *saved_w = f->elem_walk;
  int saved_d = f->elem_depth;
  int *saved_cap = f->elem_hit_cap;
  f->elem_walk = w;
  f->elem_depth = depth;
  f->elem_hit_cap = &ctx->hit_cap;
  VoAction act = nf_elem_node_body(w, v, depth, ctx);
  f->elem_walk = saved_w;
  f->elem_depth = saved_d;
  f->elem_hit_cap = saved_cap;
  return act;
}

static int nf_elem(NF *f, int v, int depth) {
  if (v < 0 || v >= f->nt->count || depth > 32) return 0;
  unsigned char m = f->ememo[v];
  if (m == 1) return 0;
  if (m == 2) return NFW_ELEM_NIL;
  /* Re-entrant nf_elem (via nf_expr -> nf_call -> nf_recv_elem_nil): reuse
     the enclosing VoWalk so cycles across nf_expr share the same VoMemo. */
  if (f->elem_walk) {
    int d = f->elem_depth + 1 + depth;
    if (d >= vo_walk_memo(f->elem_walk)->max_depth && f->elem_hit_cap) *f->elem_hit_cap = 1;
    return vo_walk_node(f->elem_walk, v, d) ? NFW_ELEM_NIL : 0;
  }
  int budget = 32 - depth;
  NfElemCtx ctx = { f, budget, 0 };
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT | VO_FOLLOW_WRITES,
    .max_depth = budget,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = nf_elem_node,
    .on_vp_special = nf_elem_vp_special
  };
  int r = vo_walk_run(f->c, &cfg, v, &ctx);
  /* Cache only proven complete root answers: a 1 is always complete since
     absorb=1 and capped_val=cycle_val=0; a 0 is complete only at top-level
     (expr_depth == 0, so no active nf_expr NF_BUSY ancestor can mask a nil)
     and when no depth cap was hit. */
  if (r) f->ememo[v] = 2;
  else if (!ctx.hit_cap && f->expr_depth == 0) f->ememo[v] = 1;
  if (ctx.hit_cap && f->expr_depth > 0) f->elem_tainted = 1;
  return r ? NFW_ELEM_NIL : 0;
}

/* The marks the writes make: a slot written an Array that may hold nil,
   and an Array a mutation stores nil into or leaves a gap in; either goes
   back to the slots the written Array is read out of (nf_elem_mark_back). */
static void nf_elem_writes(NF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  static const NodeKind wk[] = { NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode,
    NK_LocalVariableAndWriteNode, NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
    NK_InstanceVariableAndWriteNode, NK_GlobalVariableWriteNode, NK_GlobalVariableOrWriteNode,
    NK_GlobalVariableAndWriteNode, NK_ClassVariableWriteNode, NK_ClassVariableOrWriteNode,
    NK_ClassVariableAndWriteNode, NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode };
  for (int q = 0; q < (int)(sizeof wk / sizeof *wk); q++)
    NT_FOREACH_KIND(nt, wk[q], w) {
      int val = nt_ref(nt, w, "value");
      /* `Array.new(n) { ... }` whose block can answer nil is typed a
         PolyArray where the slot it fills settles a pointer one; a boxed
         value (a choice between an Array and nil) carries no element fact
         of its own, but a nil stored through its slot still lands in the
         Array it was chosen from */
      int boxed = comp_ntype(c, val) == TY_POLY;
      if (val < 0 || !(nf_elem_tracked(comp_ntype(c, val)) || comp_ntype(c, val) == TY_POLY_ARRAY || boxed)) continue;
      if (!boxed) nf_elem_mark(f, w, nf_elem(f, val, 0));
      int wf = nf_elem_slot_op(f, w, 0);
      if (wf > 0 && (wf & NF_EL_STORED)) nf_elem_mark_back(f, val, 0);
    }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = mutated_array(c, nt_ref(nt, id, "receiver"));
    /* a boxed receiver stores into whichever Array it holds */
    if (recv < 0 || !(nf_elem_tracked(comp_ntype(c, recv)) || comp_ntype(c, recv) == TY_POLY)) continue;
    int from, to, elems;
    int g = array_mutation_stores(c, id, 1, &from, &to, &elems);
    if (g < 0) continue;
    int why = g;
    int an; const int *av = nt_call_args(nt, id, &an);
    for (int k = from; k < to && !why && av; k++)
      why = elems ? nf_elem(f, av[k], 0) : nf_written_nil(nf_expr(f, av[k]));
    /* fill's block fills in its values */
    int blk = nt_ref(nt, id, "block");
    if (!why && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
      int body = nt_ref(nt, blk, "body");
      why = nf_written_nil(nf_or(nf_list(f, body), nf_next_nil(f, body, 0)));
    }
    if (why) nf_elem_mark_back(f, recv, 0);
  }
}

/* block blk's parameter i, or NULL */
static LocalVar *nf_block_param(NF *f, int blk, int i) {
  const char *pn = block_param_name(f->c, blk, i);
  int body = nt_ref(f->nt, blk, "body");
  LocalVar *lv = pn ? nf_local_of(f, body >= 0 ? body : blk, pn) : NULL;
  return lv || !pn ? lv : nf_local_of(f, blk, pn);
}

static int nf_unwrap_lowered_enum_call(const NodeTable *nt, int id, const char *cn,
                                       int *recv_out, int *argc_out, char *name_buf, size_t buf_sz) {
  if (!pivs_enum_iter(cn, name_buf, buf_sz)) return 0;
  int an = 0;
  const int *av = call_args(nt, id, &an);
  if (an < 1 || !av) return 0;
  *recv_out = av[0];
  *argc_out = an - 1;
  return 1;
}

static void nf_bind_elems(NF *f, int id, int blk) {
  const NodeTable *nt = f->nt;
  int recv = -1;
  int np = elem_block_params(f->c, id, &recv);
  if (np) {
    if (nf_elem_tracked(comp_ntype(f->c, recv)) && nf_elem(f, recv, 0)) {
      for (int i = 0; i < np; i++) {
        LocalVar *lv = nf_block_param(f, blk, i);
        if (lv && (nf_tracked(f->c, lv->type) || lv->type == TY_POLY)) nf_set(f, &lv->obj_may_nil, NFW_ELEM_NIL);
      }
    }
    return;
  }
  int r = nt_ref(nt, id, "receiver");
  const char *cn = nt_str(nt, id, "name");
  if (!cn) return;
  char ebuf[64];
  int an = -1;
  if (r < 0) {
    if (!nf_unwrap_lowered_enum_call(nt, id, cn, &r, &an, ebuf, sizeof ebuf)) return;
    cn = ebuf;
  }
  TyKind rt = comp_ntype(f->c, r);
  if (!nf_elem_tracked(rt) || !nf_elem(f, r, 0)) return;
  if (an < 0) call_args(nt, id, &an);
  const IterRow *ir = iter_row_of(rt, cn, an);
  if (!ir) return;
  for (int i = 0; i < ir->nyield; i++) {
    if (ir->yield[i] != YS_ELEM) continue;
    LocalVar *lv = nf_block_param(f, blk, i);
    if (lv && (nf_tracked(f->c, lv->type) || lv->type == TY_POLY)) nf_set(f, &lv->obj_may_nil, NFW_ELEM_NIL);
  }
}

/* An Array a method's yield hands block blk (tap's receiver) and the
   block's parameter are one Array: one that can hold nil makes the
   parameter one, and a nil the block stores through the parameter lands in
   the yielded Array. A yield a parameter list spreads is left alone. */
static void nf_bind_yield_elems(NF *f, int id, int blk, int mi, int from_recv, int **yields, int *nyields) {
  const NodeTable *nt = f->nt;
  for (int i = 0; i < 9 && block_param_name(f->c, blk, i); i++) {
    LocalVar *lv = nf_block_param(f, blk, i);
    if (!lv || !nf_elem_tracked(lv->type)) continue;
    int nsrc = from_recv ? i == 0 : nyields[mi];
    for (int y = 0; y < nsrc; y++) {
      int src = -1;
      if (from_recv) src = nt_ref(nt, id, "receiver");
      else {
        int yn; const int *yv = nt_call_args(nt, yields[mi][y], &yn);
        int splat = nt_argv_has_splat(nt, yv, yn);
        if (!splat && !(yn == 1 && block_param_name(f->c, blk, 1)) && i < yn) src = yv[i];
      }
      if (src < 0) continue;
      if (!(lv->obj_elem_may_nil & NF_EL_HOLDS) && nf_elem(f, src, 0)) nf_elem_add(f, &lv->obj_elem_may_nil, NF_EL_HOLDS);
      if (lv->obj_elem_may_nil & NF_EL_STORED) nf_elem_mark_back(f, src, 0);
    }
  }
}

static int nf_owner_method(NF *f, int n);

typedef struct { NF *f; int root, r; } NfExprWalk;
static int nf_expr_leaf(const VpLeaf *lf, void *ud) {
  NfExprWalk *w = ud;
  if (lf->reach & VPR_TRUTHY) return 0;   /* left of `||`: never nil */
  if (lf->kind == VPK_JUMP) return 0;     /* no value reaches the slot from a jump */
  if (lf->kind == VPK_GAVE_UP) { w->r = nf_or(w->r, NFW_OPAQUE); return 1; }
  if (lf->kind == VPK_NIL) {
    NodeKind pk = lf->parent >= 0 ? nt_kind(w->f->nt, lf->parent) : NK_NONE;
    int why = (pk == NK_IfNode || pk == NK_UnlessNode || pk == NK_CaseNode) ? NFW_NO_ELSE : NFW_NIL;
    w->r = nf_or(w->r, why);
    return 0;
  }
  if (lf->node == w->root) { w->r = nf_or(w->r, NFW_OPAQUE); return 1; }
  w->r = nf_or(w->r, nf_expr(w->f, lf->node));
  return 0;
}

static int nf_expr_uncached(NF *f, int v) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  NodeKind vk = nt_kind(nt, v);
  uint32_t vt = nt_kind_traits(vk);
  if (vk == NK_NilNode) return NFW_NIL;
  if (nt_is_never_nil_expr_kind(vk) || (vt & NTK_JUMP) ||
      vk == NK_SelfNode || vk == NK_XStringNode || vk == NK_InterpolatedXStringNode)
    return NFW_NONE;
  if ((vt & NTK_PLAIN_W) || ((vt & (NTK_VAR_SLOT | NTK_CONST)) && (vt & NTK_OR_W)))
    return nf_expr(f, nt_ref(nt, v, "value"));
  switch (vk) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_BeginNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_AndNode: case NK_OrNode: case NK_RescueModifierNode: {
    NfExprWalk w = { f, v, NFW_NONE };
    for_each_value_position(nt, v, VPS_ALL | VP_AND_LEFT, nf_expr_leaf, &w);
    return w.r;
  }
  case NK_LocalVariableReadNode: {
    const char *nm = nt_str(nt, v, "name");
    Scope *s = nm ? comp_scope_of(c, v) : NULL;
    LocalVar *lv = s ? scope_local(s, nm) : NULL;
    if (!lv) return NFW_OPAQUE;
    if (!lv->obj_may_nil) return NFW_NONE;
    /* a read a guard narrowed (c->nilnarrow, or a truthiness test here) */
    if (comp_nilnarrow_stored(c, v) != TY_UNKNOWN || nf_local_guarded(f, v, nm, lv)) {
      f->guarded = 1;
      return NFW_NONE;
    }
    return nf_slot_why(f, &lv->obj_may_nil);
  }
  case NK_InstanceVariableReadNode: {
    if (comp_nilnarrow_stored(c, v) != TY_UNKNOWN) { f->guarded = 1; return NFW_NONE; }
    Scope *s = comp_scope_of(c, v);
    const char *ivn = nt_str(nt, v, "name");
    /* the main object's ivar: nil until a write the load phase runs ahead of the read */
    if (prog_is_top_scope(c, s) && ivn) {
      int w = nf_ivar_slot(f, NF_TOP_IVAR, ivn)->wr;
      return w ? w : nf_written_before(f, v, ELAB_MAIN_IVAR, ivn) ? NFW_NONE : NFW_GLOBAL;
    }
    if (!s || s->is_cmethod || s->class_id < 0) return NFW_IVAR;   /* a class-level ivar */
    return nf_ivar(f, s->class_id, ivn);
  }
  case NK_ClassVariableReadNode: {
    /* a class variable read ahead of every write raises: a write's value */
    const char *cvn = nt_str(nt, v, "name");
    return cvn ? nf_ivar_slot(f, NF_CVAR, cvn)->wr : NFW_OPAQUE;
  }
  case NK_YieldNode: {
    int mi = nf_owner_method(f, v);
    return mi < 0 ? NFW_OPAQUE : nf_slot_why(f, &f->yield_nil[mi]);
  }
  case NK_GlobalVariableReadNode: {
    const char *gn = nt_str(nt, v, "name");
    LocalVar *g = gn && gn[0] == '$' ? comp_gvar(c, comp_resolve_gvar(c, gn + 1)) : NULL;
    return g ? nf_slot_why(f, &g->obj_may_nil) : NFW_OPAQUE;
  }
  case NK_ConstantReadNode: {
    if (!nf_tracked(f->c, comp_ntype(c, v))) return NFW_NONE;
    LocalVar *k = comp_const_at(c, v);
    return k ? nf_slot_why(f, &k->obj_may_nil) : NFW_OPAQUE;
  }
  case NK_CallNode: return nf_call(f, v);
  case NK_SuperNode: case NK_ForwardingSuperNode: {
    int pmi = nf_plan(f, v, NULL, NULL);
    if (pmi >= 0) return nf_slot_why(f, &c->scopes[pmi].ret_obj_may_nil);
    /* `def self.new(...) = super`: Class#new's instance */
    Scope *s = comp_scope_of(c, v);
    return s && s->is_cmethod && s->name && sp_streq(s->name, "new") ? NFW_NONE : NFW_OPAQUE;
  }
  default:
    /* a while or until with no `break v` answers nil */
    if (loop_answers_nil(c, v)) return NFW_NIL;
    /* a pattern's binding, a valued loop's value, an operator write's: may be
       nil where it is tracked */
    return nf_tracked(f->c, comp_ntype(c, v)) ? NFW_OPAQUE : NFW_NONE;
  }
}

/* A node's fact as stored (c->nil_fact): its status in the low two bits
   (NF_NOT_NIL, NF_MAY_NIL, NF_GUARDED), the source of a nil above them. */
static unsigned char nf_code(int why, int guarded) {
  return (unsigned char)(why ? NF_MAY_NIL | (why << 2) : guarded ? NF_GUARDED : NF_NOT_NIL);
}

/* The source of a nil node v's value may be, or NFW_NONE when it cannot be */
static int nf_expr(NF *f, int v) {
  if (v < 0 || v >= f->nt->count) return NFW_OPAQUE;
  unsigned char m = f->memo[v];
  if (m == NF_BUSY) {
    if (f->elem_walk) {
      vo_pred_note_cap(vo_walk_memo(f->elem_walk));
      f->elem_tainted = 1;
    }
    return NFW_OPAQUE;   /* met again while computed: may be nil */
  }
  if (m) return (m & 3) == NF_MAY_NIL ? m >> 2 : NFW_NONE;
  f->memo[v] = NF_BUSY;
  int sv = f->guarded;
  int sv_tainted = f->elem_tainted;
  f->guarded = 0;
  f->elem_tainted = 0;
#ifdef SP_EMIT_TRACE
  emit_trace_ask(f->c, v, 'n', f->round, NULL);
#endif
  f->expr_depth++;
  int r = nf_expr_uncached(f, v);
  f->expr_depth--;
  VoMemo *em = f->elem_walk ? vo_walk_memo(f->elem_walk) : NULL;
  int tainted = f->elem_tainted || (em && (em->cur_cyc_min < em->active_depth || em->cur_hit_cap));
  if (tainted) {
    /* Do not commit an answer that depended on an optimistic nf_elem cycle or
       depth cap; doing so would poison later nf_elem_body lookups via f->memo. */
    f->memo[v] = 0;
  } else {
    f->memo[v] = nf_code(r, f->guarded);
#ifdef SP_EMIT_TRACE
    emit_trace_fact(f->c, v, 'n', 0, f->memo[v]);
#endif
  }
  f->elem_tainted = sv_tainted || tainted;
  f->guarded = sv;
  return r;
}

/* ---- the slots ---- */

static LocalVar *nf_local_of(NF *f, int node, const char *nm) {
  Scope *s = nm ? comp_scope_of(f->c, node) : NULL;
  return s ? scope_local(s, nm) : NULL;
}

/* The value a target of a multiple assignment takes (`a, b = x, y`), or -2
   when it is not one value as written (a splat, an element of an array
   value, a rescue's exception, a pattern's binding: -3 for the exception,
   which is never nil). */
static int nf_target_value(NF *f, int t) {
  const NodeTable *nt = f->nt;
  int p = f->par ? f->par[t] : -1;
  if (p < 0) return -2;
  NodeKind pk = nt_kind(nt, p);
  if (pk == NK_RescueNode) return -3;
  if (pk != NK_MultiWriteNode) return -2;
  int val = nt_paren_single(nt, nt_ref(nt, p, "value"));
  if (val < 0 || nt_kind(nt, val) != NK_ArrayNode || nt_ref(nt, p, "rest") >= 0) return -2;
  int ln = 0; const int *ls = nt_arr(nt, p, "lefts", &ln);
  int en = 0; const int *es = nt_arr(nt, val, "elements", &en);
  for (int i = 0; i < en; i++) if (nt_kind(nt, es[i]) == NK_SplatNode) return -2;
  for (int i = 0; i < ln; i++)
    if (ls[i] == t) return i < en ? es[i] : -1;
  return -2;
}

static int nf_target_nil(NF *f, int t) {
  int v = nf_target_value(f, t);
  if (v == -3) return NFW_NONE;
  if (v == -1) return NFW_NIL;   /* past the values */
  if (v == -2) return NFW_OPAQUE;
  return nf_expr(f, v);
}

/* the class an ivar write in node's scope fills, or -1 (class level) */
static int nf_ivar_owner(NF *f, int node) {
  Scope *s = comp_scope_of(f->c, node);
  if (prog_is_top_scope(f->c, s)) return NF_TOP_IVAR;
  return s && !s->is_cmethod ? s->class_id : -1;
}

static void nf_ivar_write(NF *f, int cls, const char *ivn, int why) {
  if (!why || (cls < 0 && cls != NF_CVAR && cls != NF_TOP_IVAR) || !ivn) return;
  NFIvar *e = nf_ivar_slot(f, cls, ivn);
  nf_set_u8(f, &e->wr, why);
}

/* The fact of value v stored into a slot a signature pins to type slot_t
   (`pinned`): v's own, and a written nil where v is a box and the slot a
   pointer. The store lets the box's nil through as the pointer's NULL
   (nf_returns says the same of a seeded return). A slot the analysis typed
   itself keeps v's own fact. */
static int nf_stored(NF *f, int v, TyKind slot_t, int pinned) {
  int w = nf_expr(f, v);
  return pinned && w != NFW_NIL && v >= 0 && nf_tracked(f->c, slot_t) && comp_ntype(f->c, v) == TY_POLY ? NFW_NIL : w;
}
/* the type a signature pins class cls's ivar `ivn` to, TY_UNKNOWN where
   none does */
static TyKind nf_ivar_pin_ty(NF *f, int cls, const char *ivn) {
  Compiler *c = f->c;
  if (cls < 0 || cls >= c->nclasses || !ivn) return TY_UNKNOWN;
  const ClassInfo *ci = &c->classes[cls];
  int pinned = 0;
  for (int i = 0; i < ci->n_rbs_orig_ivars && !pinned; i++) pinned = sp_streq(ci->rbs_orig_ivars[i], ivn);
  for (int i = 0; pinned && i < ci->nivars; i++)
    if (sp_streq(ci->ivars[i], ivn)) return ci->ivar_types[i];
  return TY_UNKNOWN;
}

static void nf_writes(NF *f) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  static const NodeKind lw[] = { NK_LocalVariableWriteNode, NK_LocalVariableOrWriteNode,
                                 NK_LocalVariableAndWriteNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, lw[q], w) {
      LocalVar *lv = nf_local_of(f, w, nt_str(nt, w, "name"));
      if (lv && nf_open(lv->obj_may_nil)) nf_set(f, &lv->obj_may_nil, nf_stored(f, nt_ref(nt, w, "value"), lv->type, lv->rbs_seeded && lv->rbs_decl_type != TY_UNKNOWN));
    }
  NT_FOREACH_KIND(nt, NK_LocalVariableTargetNode, w) {
    LocalVar *lv = nf_local_of(f, w, nt_str(nt, w, "name"));
    if (lv && nf_open(lv->obj_may_nil) && nf_tracked(f->c, lv->type)) nf_set(f, &lv->obj_may_nil, nf_target_nil(f, w));
  }
  NT_FOREACH_KIND(nt, NK_LocalVariableOperatorWriteNode, w) {
    LocalVar *lv = nf_local_of(f, w, nt_str(nt, w, "name"));
    if (lv && nf_open(lv->obj_may_nil) && nf_tracked(f->c, lv->type)) nf_set(f, &lv->obj_may_nil, NFW_OPAQUE);
  }
  static const NodeKind iw[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
                                 NK_InstanceVariableAndWriteNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, iw[q], w) {
      int own = nf_ivar_owner(f, w);
      const char *ivn = nt_str(nt, w, "name");
      nf_ivar_write(f, own, ivn, nf_stored(f, nt_ref(nt, w, "value"), nf_ivar_pin_ty(f, own, ivn), 1));
    }
  NT_FOREACH_KIND(nt, NK_InstanceVariableTargetNode, w)
    nf_ivar_write(f, nf_ivar_owner(f, w), nt_str(nt, w, "name"), nf_target_nil(f, w));
  NT_FOREACH_KIND(nt, NK_InstanceVariableOperatorWriteNode, w)
    nf_ivar_write(f, nf_ivar_owner(f, w), nt_str(nt, w, "name"), nf_tracked(f->c, comp_ntype(c, w)) ? NFW_OPAQUE : 0);
  static const NodeKind cw[] = { NK_ClassVariableWriteNode, NK_ClassVariableOrWriteNode,
                                 NK_ClassVariableAndWriteNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, cw[q], w)
      nf_ivar_write(f, NF_CVAR, nt_str(nt, w, "name"), nf_expr(f, nt_ref(nt, w, "value")));
  NT_FOREACH_KIND(nt, NK_ClassVariableTargetNode, w)
    nf_ivar_write(f, NF_CVAR, nt_str(nt, w, "name"), nf_target_nil(f, w));
  NT_FOREACH_KIND(nt, NK_ClassVariableOperatorWriteNode, w)
    nf_ivar_write(f, NF_CVAR, nt_str(nt, w, "name"), nf_tracked(f->c, comp_ntype(c, w)) ? NFW_OPAQUE : 0);
  static const NodeKind gw[] = { NK_GlobalVariableWriteNode, NK_GlobalVariableOrWriteNode,
                                 NK_GlobalVariableAndWriteNode, NK_GlobalVariableTargetNode,
                                 NK_GlobalVariableOperatorWriteNode };
  for (int q = 0; q < 5; q++)
    NT_FOREACH_KIND(nt, gw[q], w) {
      const char *gn = nt_str(nt, w, "name");
      LocalVar *g = gn && gn[0] == '$' ? comp_gvar(c, comp_resolve_gvar(c, gn + 1)) : NULL;
      if (!g || !nf_open(g->obj_may_nil)) continue;
      int why = q == 3 ? nf_target_nil(f, w) : q == 4 ? (nf_tracked(f->c, g->type) ? NFW_OPAQUE : 0)
              : nf_expr(f, nt_ref(nt, w, "value"));
      nf_set(f, &g->obj_may_nil, why);
    }
  static const NodeKind kw[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, kw[q], w) {
      LocalVar *k = comp_const_at(c, w);
      if (k && nf_open(k->obj_may_nil)) nf_set(f, &k->obj_may_nil, nf_expr(f, nt_ref(nt, w, "value")));
    }
}

/* Is method m one a call the analysis cannot see may reach: a name a send
   or a method(:m) carries, or one the runtime calls back with any value? */
static int nf_unseen_callers(NF *f, const Scope *m) {
  if (!m->name || bop_runtime_callback(m->name)) return 1;
  /* (a set: asked for every method of the program, and a Rails application
     has tens of thousands of such names -- the list search was the whole
     of a sample inside the value-types phase) */
  return anh_has(&f->dyn, m->name);
}

/* The parameters of method mi that call `id` (its arguments av[0..an))
   binds: each takes its argument's fact, a default its default's, a value
   the layout spreads or gathers may be nil. */
static void nf_bind_params(NF *f, int id, int mi, const int *av, int an) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  Scope *m = &c->scopes[mi];
  /* only an object or boxed parameter not yet known to take nil, or an
     Array one not yet known to hold one, can learn anything (a boxed one
     hands its nil on: `def w(x) = f(x)` with w(nil) the only call) */
  int open = 0;
  for (int k = 0; k < m->nparams && !open; k++) {
    LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    open = p && ((nf_open(p->obj_may_nil) && (nf_tracked(f->c, p->type) || p->type == TY_POLY)) || nf_elem_tracked(p->type) ||
                 (p->type == TY_POLY && (p->obj_elem_may_nil & NF_EL_STORED)));
  }
  if (!open) return;
  ArgLayout L;
  call_layout(c, m, av, an, &L);
  int kwh = nt_argv_kwh(nt, av, an);
  for (int k = 0; k < m->nparams; k++) {
    LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
    if (!p) continue;
    ArgFrom from = k < L.n ? L.from[k] : ARG_DEFAULT;
    int dflt = m->pdefault && m->pdefault[k] >= 0 ? m->pdefault[k] : -1;
    /* an Array argument that can hold nil makes an Array parameter one,
       and a nil the method stores through the parameter lands in the
       argument's Array */
    if (nf_elem_tracked(p->type) || p->type == TY_POLY) {
      int a = from == ARG_NODE ? layout_plain_arg(c, m, av, &L, k) : from == ARG_DEFAULT ? dflt
              : from == ARG_BY_NAME ? ie_kwhash_value(c, kwh, lv_wname(c->nt, p)) : -1;
      if (a >= 0 && p->type != TY_POLY && !(p->obj_elem_may_nil & NF_EL_HOLDS) && nf_elem(f, a, 0))
        nf_elem_add(f, &p->obj_elem_may_nil, NF_EL_HOLDS);
      if (a >= 0 && (p->obj_elem_may_nil & NF_EL_STORED)) nf_elem_mark_back(f, a, 0);
    }
    if (!nf_open(p->obj_may_nil) || !(nf_tracked(f->c, p->type) || p->type == TY_POLY)) continue;
    int why;
    if (from == ARG_NODE) {
      int a = layout_plain_arg(c, m, av, &L, k);
      why = a < 0 ? NFW_OPAQUE : nf_expr(f, a);
    }
    else if (from == ARG_DEFAULT) why = dflt >= 0 ? nf_expr(f, dflt) : NFW_OPAQUE;
    else if (from == ARG_BY_NAME) {
      int a = ie_kwhash_value(c, kwh, lv_wname(c->nt, p));
      why = a >= 0 ? nf_expr(f, a) : dflt >= 0 ? nf_expr(f, dflt) : NFW_OPAQUE;
    }
    else if (from == ARG_REST) continue;   /* the rest Array the layout gathers is never nil */
    else why = NFW_OPAQUE;   /* a splat's element, a gathered value */
    nf_set(f, &p->obj_may_nil, why);
  }
  arg_layout_free(&L);
  (void)id;
}

static void nf_bind_elem_slot(NF *f, LocalVar *lv, int arg) {
  if (!lv || arg < 0) return;
  if (nf_elem_tracked(lv->type) && !(lv->obj_elem_may_nil & NF_EL_HOLDS) && nf_elem(f, arg, 0))
    nf_elem_add(f, &lv->obj_elem_may_nil, NF_EL_HOLDS);
  if ((nf_elem_tracked(lv->type) || lv->type == TY_POLY) && (lv->obj_elem_may_nil & NF_EL_STORED))
    nf_elem_mark_back(f, arg, 0);
}

static void nf_bind_reduce_elem(NF *f, LocalVar *lv, int seed, int blk) {
  if (!lv) return;
  nf_bind_elem_slot(f, lv, seed);
  int body = nt_ref(f->nt, blk, "body");
  if (body < 0) return;
  if (nf_elem_tracked(lv->type) && !(lv->obj_elem_may_nil & NF_EL_HOLDS) &&
      (nf_elem(f, body, 0) || nf_next_elem(f, body, 0)))
    nf_elem_add(f, &lv->obj_elem_may_nil, NF_EL_HOLDS);
  if ((nf_elem_tracked(lv->type) || lv->type == TY_POLY) && (lv->obj_elem_may_nil & NF_EL_STORED)) {
    nf_elem_mark_back(f, body, 0);
    nf_next_mark_back(f, body, 0);
  }
}

/* The parameters of the block `blk` call `id` passes: what the callee's
   yields hand them, the receiver for tap and then, an accumulator's start;
   a proc's or a lambda's caller is not seen. */
static void nf_bind_block(NF *f, int id, int blk, int mi, int **yields, int *nyields) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  const char *cn = nt_str(nt, id, "name");
  int all = 0, from_recv = 0, acc = -1;
  /* a Ruby-defined builtin (builtins/enumerable.rb's `__enum_minmax`,
     `__enum_each_with_index`, ...) yields its receiver's elements, as a
     builtin iteration does: its own `min = nil` before the first element is
     not what the block sees, while a nil stored in the receiver Array is.
     (A class's streaming helper, `__enum_s_inject` and kin, synth_enum_stream,
     is a method of the class's whose yields its block takes, an
     accumulator's start among them.) */
  if (mi >= 0 && c->scopes[mi].name && !strncmp(c->scopes[mi].name, "__enum_", 7) &&
      strncmp(c->scopes[mi].name, "__enum_s_", 9) != 0) {
    nf_bind_elems(f, id, blk);
    char ebuf[64];
    int er = -1, ean = 0;
    if (nf_unwrap_lowered_enum_call(nt, id, c->scopes[mi].name, &er, &ean, ebuf, sizeof ebuf)) {
      int an = 0;
      const int *av = call_args(nt, id, &an);
      int body = nt_ref(nt, blk, "body");
      if (is_with_object_alias(ebuf) && an >= 2) {
        LocalVar *lv = nf_block_param(f, blk, 1);
        if (lv) {
          if (nf_open(lv->obj_may_nil) && (nf_tracked(c, lv->type) || lv->type == TY_POLY))
            nf_set(f, &lv->obj_may_nil, nf_expr(f, av[1]));
          nf_bind_elem_slot(f, lv, av[1]);
        }
      } else if (is_reduce_alias(ebuf)) {
        LocalVar *lv = nf_block_param(f, blk, 0);
        if (lv) {
          if (nf_open(lv->obj_may_nil) && (nf_tracked(c, lv->type) || lv->type == TY_POLY)) {
            int why = an >= 2 ? nf_expr(f, av[1])
                    : (nf_elem_tracked(comp_ntype(c, er)) && nf_elem(f, er, 0)) ? NFW_ELEM_NIL : NFW_NONE;
            int bwhy = body >= 0 ? nf_or(nf_list(f, body), nf_next_nil(f, body, 0)) : NFW_NONE;
            why = nf_or(why, bwhy);
            if (ty_is_obj_array(comp_ntype(c, er))) why = nf_or(why, NFW_OPAQUE);
            nf_set(f, &lv->obj_may_nil, why);
          }
          nf_bind_reduce_elem(f, lv, an >= 2 ? av[1] : -1, blk);
        }
      }
    }
    return;
  }
  if (mi >= 0) {
    if (!c->scopes[mi].yields) all = 1;
    /* a class's streaming inject(seed) folds as reduce does: its
       accumulator is the seed and the block's values, which a nil stored
       through it reaches */
    if (c->scopes[mi].name && sp_streq(c->scopes[mi].name, "__enum_s_inject")) {
      int an = 0;
      const int *av = call_args(nt, id, &an);
      if (an == 1) nf_bind_reduce_elem(f, nf_block_param(f, blk, 0), av[0], blk);
    }
  }
  else if (cn && iter_hands_recv(cn)) from_recv = 1;
  else if (cn && (is_reduce_alias(cn) || is_with_object_alias(cn))) {
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    /* a fold over an Array of one class (narrow_object_arrays) binds its
       element as the walks do, nil where the Array can hold one; the
       accumulator holds the block's last value, which may be such an
       element, so it may be nil too */
    int r = nt_ref(nt, id, "receiver");
    if (is_reduce_alias(cn) && r >= 0 && ty_is_obj_array(comp_ntype(c, r))) {
      int elem_nil = nf_elem(f, r, 0);
      for (int i = 0; i < 2; i++) {
        LocalVar *lv = nf_block_param(f, blk, i);
        /* (a boxed slot too: the fold binds it typed, as nf_bind_elems says) */
        if (lv && nf_open(lv->obj_may_nil) && (nf_tracked(c, lv->type) || lv->type == TY_POLY))
          nf_set(f, &lv->obj_may_nil, i == 0 ? NFW_OPAQUE : elem_nil ? NFW_ELEM_NIL : NFW_NONE);
      }
      nf_bind_reduce_elem(f, nf_block_param(f, blk, 0), an >= 1 ? av[0] : -1, blk);
      return;
    }
    acc = an >= 1 ? av[0] : -1;
    if (is_reduce_alias(cn)) nf_bind_reduce_elem(f, nf_block_param(f, blk, 0), acc, blk);
    if (acc < 0) return;
    if (is_with_object_alias(cn)) nf_bind_elem_slot(f, nf_block_param(f, blk, 1), acc);
  }
  else if (cn && (sp_streq(cn, "lambda") || sp_streq(cn, "proc") || sp_streq(cn, "new") ||
                  sp_streq(cn, "define_method") || sp_streq(cn, "define_singleton_method") ||
                  sp_streq(cn, "instance_exec") || sp_streq(cn, "class_exec") ||
                  sp_streq(cn, "module_exec") || sp_streq(cn, "to_proc"))) all = 1;
  else {
    /* a builtin iteration: its elements, where they can be nil */
    nf_bind_elems(f, id, blk);
    /* a zip over object arrays binds the receiver's element first, nil
       where the receiver can hold one, and the operand's second, nil past
       the operand's end too (as the boxed ones are) */
    int za = cn && is_zip_name(cn) ? nt_ref(nt, id, "arguments") : -1, zn = 0;
    const int *zv = za >= 0 ? nt_arr(nt, za, "arguments", &zn) : NULL;
    int zr = zn == 1 ? nt_ref(nt, id, "receiver") : -1;
    if (zr >= 0 && ty_is_obj_array(comp_ntype(c, zr)) && nf_elem(f, zr, 0)) {
      LocalVar *lv = nf_block_param(f, blk, 0);
      if (lv && nf_open(lv->obj_may_nil) && (nf_tracked(c, lv->type) || lv->type == TY_POLY))
        nf_set(f, &lv->obj_may_nil, NFW_ELEM_NIL);
    }
    if (zn == 1 && ty_is_obj_array(comp_ntype(c, zv[0]))) {
      LocalVar *lv = nf_block_param(f, blk, 1);
      if (lv && nf_open(lv->obj_may_nil) && (nf_tracked(c, lv->type) || lv->type == TY_POLY))
        nf_set(f, &lv->obj_may_nil, NFW_NIL);
    }
    return;
  }
  if (!all && acc < 0) nf_bind_yield_elems(f, id, blk, mi, from_recv, yields, nyields);
  int bp = nt_ref(nt, blk, "parameters");
  if (bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode) {
    int pn = nt_ref(nt, bp, "parameters");
    /* an optional, a rest's or a keyword's object: may be nil */
    if (pn >= 0) {
      static const char *const other[] = { "optionals", "posts", "keywords", NULL };
      for (int o = 0; other[o]; o++) {
        int n = 0; const int *ps = nt_arr(nt, pn, other[o], &n);
        for (int i = 0; i < n; i++) {
          LocalVar *lv = nf_local_of(f, ps[i], nt_str(nt, ps[i], "name"));
          if (lv && nf_open(lv->obj_may_nil) && (nf_tracked(f->c, lv->type) || lv->type == TY_POLY))
            nf_set(f, &lv->obj_may_nil, NFW_OPAQUE);
        }
      }
    }
  }
  for (int i = 0; i < 9; i++) {
    const char *pn = block_param_name(c, blk, i);
    if (!pn) break;
    int body = nt_ref(nt, blk, "body");
    LocalVar *lv = nf_local_of(f, body >= 0 ? body : blk, pn);
    if (!lv) lv = nf_local_of(f, blk, pn);
    if (!lv || !nf_open(lv->obj_may_nil) || !nf_tracked(f->c, lv->type)) continue;
    int why = NFW_NONE;
    if (all) why = NFW_CALLER;
    else if (from_recv) why = i > 0 ? NFW_NIL : nf_expr(f, nt_ref(nt, id, "receiver"));
    else if (acc >= 0) why = i == 0 ? nf_expr(f, acc) : NFW_NONE;
    else {
      /* every yield of the method: argument i, or nil past its arguments */
      for (int y = 0; y < nyields[mi] && why != NFW_NIL; y++) {
        int yn; const int *yv = nt_call_args(nt, yields[mi][y], &yn);
        int splat = nt_argv_has_splat(nt, yv, yn);
        if (splat || (yn == 1 && block_param_name(c, blk, 1))) why = nf_or(why, NFW_OPAQUE);   /* spread */
        else why = nf_or(why, i >= yn ? NFW_NIL : nf_expr(f, yv[i]));
      }
      if (nyields[mi] == 0) why = NFW_CALLER;
    }
    nf_set(f, &lv->obj_may_nil, why);
  }
}

/* The parameters of a lambda literal (`->(v) { }`): its callers are not seen,
   so each object parameter may be nil, as a proc's are (nf_bind_block). */
static void nf_bind_lambda(NF *f, int lam) {
  const NodeTable *nt = f->nt;
  int pn = nt_ref(nt, lam, "parameters");
  if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) return;
  static const char *const kinds[] = { "requireds", "optionals", "posts", "keywords", NULL };
  int body = nt_ref(nt, lam, "body");
  for (int o = 0; kinds[o]; o++) {
    int n = 0; const int *ps = nt_arr(nt, pn, kinds[o], &n);
    for (int i = 0; i < n; i++) {
      const char *nm = nt_str(nt, ps[i], "name");
      LocalVar *lv = nm ? nf_local_of(f, body >= 0 ? body : lam, nm) : NULL;
      if (lv && nf_open(lv->obj_may_nil) && nf_tracked(f->c, lv->type)) nf_set(f, &lv->obj_may_nil, NFW_CALLER);
    }
  }
}

/* a `next` of block body n (not of a block or a method inside it) whose
   value may be nil */
static int nf_next_nil(NF *f, int n, int depth) {
  const NodeTable *nt = f->nt;
  if (n < 0 || depth > 512) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_callable_kind(k)) return 0;
  if (k == NK_NextNode) {
    int an; const int *av = nt_call_args(nt, n, &an);
    return an == 0 ? NFW_NIL : an == 1 ? nf_expr(f, av[0]) : NFW_NONE;
  }
  int ch, r = NFW_NONE;
  for (NtChildIter ci = nt_children(nt, n); nf_open(r) && nt_child_next(nt, &ci, &ch); )
    r = nf_or(r, nf_next_nil(f, ch, depth + 1));
  return r;
}

static int nf_next_elem_walk(VoWalk *w, NfElemCtx *ctx, int n, int depth, int edepth) {
  NF *f = ctx->f;
  const NodeTable *nt = f->nt;
  if (n < 0) return 0;
  if (depth > 512) { ctx->hit_cap = 1; if (w) vo_pred_note_cap(vo_walk_memo(w)); return 0; }
  NodeKind k = nt_kind(nt, n);
  if (nt_is_callable_kind(k)) return 0;
  if (k == NK_NextNode) {
    int an; const int *av = nt_call_args(nt, n, &an);
    if (an == 0) return NFW_ELEM_NIL;
    if (an == 1) {
      int v = nt_kind(nt, av[0]) == NK_SplatNode ? nt_ref(nt, av[0], "expression") : av[0];
      if (v < 0) return NFW_ELEM_NIL;
      return (w ? vo_walk_node(w, v, edepth + 1) : nf_elem(f, v, edepth + 1)) ? NFW_ELEM_NIL : 0;
    }
    for (int j = 0; j < an; j++) {
      int hit;
      if (nt_kind(nt, av[j]) == NK_SplatNode) {
        int e = nt_ref(nt, av[j], "expression");
        hit = e < 0 ? 1 : (w ? vo_walk_node(w, e, edepth + 1) : nf_elem(f, e, edepth + 1) != 0);
      } else {
        hit = nf_written_nil(nf_expr(f, av[j])) != 0;
      }
      if (hit) return NFW_ELEM_NIL;
    }
    return 0;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) {
    int hit = nf_next_elem_walk(w, ctx, ch, depth + 1, edepth);
    if (hit) return hit;
  }
  return 0;
}

static int nf_next_elem(NF *f, int n, int depth) {
  NfElemCtx ctx = { f, 32, 0 };
  return nf_next_elem_walk(NULL, &ctx, n, depth, 0);
}

static void nf_calls(NF *f, int **yields, int *nyields) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  /* a parameter's default, which a call that leaves it out binds: taken
     whether or not a call does, so a call with no argument binds nothing */
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *m = &c->scopes[mi];
    for (int k = 0; m->pdefault && k < m->nparams; k++) {
      if (m->pdefault[k] < 0 || !m->pnames[k]) continue;
      /* (a type clone is called only at its sites: a default none of them
         leaves out is never taken) */
      if (m->ts_source) {
        int taken = 0;
        for (int id = 0; id < c->ts_site_cap && !taken; id++) {
          if (c->ts_site[id] != mi + 1) continue;
          int an; (void)nt_call_args(nt, id, &an);
          taken = an <= k;
        }
        if (!taken) continue;
      }
      LocalVar *p = scope_local(m, m->pnames[k]);
      if (p && nf_open(p->obj_may_nil) && nf_tracked(f->c, p->type)) nf_set(f, &p->obj_may_nil, nf_expr(f, m->pdefault[k]));
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn) continue;
    int r = nt_ref(nt, id, "receiver");
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    int blk = nt_ref(nt, id, "block");
    /* a call with no argument and no block binds nothing */
    if (an == 0 && blk < 0) continue;
    int owner = -1, dispatch = CP_NONE;
    int mi = nf_plan(f, id, &owner, &dispatch);
    /* `W.new(k)` binds initialize's parameters; so does a `new` a class
       method of W calls on its own class (`def self.empty = new(nil, 0)`) */
    if (mi < 0 && sp_streq(cn, "new")) {
      int k = -1;
      if (r >= 0 && (nt_is_const_ref_kind(nt_kind(nt, r))))
        k = const_node_class_index(c, r);
      else if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
        Scope *s = comp_scope_of(c, id);
        if (s && s->is_cmethod && s->class_id >= 0) k = s->class_id;
      }
      if (k >= 0) mi = cplan_hook_target(c, id, k, "initialize", NULL);
      dispatch = CP_DIRECT;
    }
    if (mi >= 0) {
      nf_bind_params(f, id, mi, av, an);
      /* each override a switch may take instead */
      if ((dispatch == CP_SWITCH || dispatch == CP_PER_ARM) && owner != -1)
        for (int j = nf_byname_first(f, cn); j < f->nbyname; j++) {
          int k = f->byname[j];
          if (!sp_streq(c->scopes[k].name, cn)) break;
          if (k != mi && nf_switch_reaches(c, mi, k, owner)) nf_bind_params(f, id, k, av, an);
        }
    }
    else if (r >= 0 && comp_ntype(c, r) == TY_POLY && an > 0) {
      /* a boxed receiver: every method of the name */
      for (int j = nf_byname_first(f, cn); j < f->nbyname; j++) {
        int k = f->byname[j];
        if (!sp_streq(c->scopes[k].name, cn)) break;
        nf_bind_params(f, id, k, av, an);
      }
    }
    else if (r >= 0 && an > 0) {
      /* a String, Integer or Float call that may rebox to NilClass's method
         binds its arguments into NilClass's method too */
      int nmi = cplan_nil_scalar_target(c, id, cplan_call_name(nt, id), comp_ntype(c, r));
      if (nmi >= 0) nf_bind_params(f, id, nmi, av, an);
    }
    /* an attr writer: its ivar */
    const char *base = NULL;
    if (mi < 0 && an == 1 && r >= 0 && ty_is_object(comp_ntype(c, r)) && (base = setter_base(cn)) != NULL) {
      MethodLookup wml = { .def_class = -1 };
      int dc = -1;
      if (call_attr_target(c, -1, ty_object_class(comp_ntype(c, r)), base, CT_WRITER, &wml) &&
          (dc = wml.def_class) >= 0) {
        const char *ivn = ivar_name_of(base);
        nf_ivar_write(f, dc, ivn, nf_stored(f, av[0], nf_ivar_pin_ty(f, dc, ivn), 1));
        /* the ivar and the written Array are one Array */
        if (nf_elem(f, av[0], 0)) (void)nf_elem_ivar_op(f, dc, ivn, NF_EL_HOLDS);
        if (nf_elem_ivar_op(f, dc, ivn, 0) & NF_EL_STORED) nf_elem_mark_back(f, av[0], 0);
      }
    }
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) nf_bind_block(f, id, blk, mi, yields, nyields);
    /* what the method's yields answer: the block's value, or a `next`'s */
    if (mi >= 0 && nf_open(f->yield_nil[mi]) && blk >= 0)
      nf_set(f, &f->yield_nil[mi], nt_kind(nt, blk) != NK_BlockNode ? NFW_CALLER
             : nf_or(nf_list(f, nt_ref(nt, blk, "body")), nf_next_nil(f, nt_ref(nt, blk, "body"), 0)));
  }
  NT_FOREACH_KIND(nt, NK_LambdaNode, id) nf_bind_lambda(f, id);
  /* `super(args)` binds the parent's, a bare `super` hands on the method's own */
  NT_FOREACH_KIND(nt, NK_SuperNode, id) {
    int mi = nf_plan(f, id, NULL, NULL);
    if (mi < 0) continue;
    /* the block a super hands on is its caller's: not seen */
    nf_set(f, &f->yield_nil[mi], NFW_CALLER);
    int an; const int *av = nt_call_args(nt, id, &an);
    nf_bind_params(f, id, mi, av, an);
  }
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, id) {
    int mi = nf_plan(f, id, NULL, NULL);
    Scope *s = comp_scope_of(c, id);
    if (mi < 0 || !s) continue;
    nf_set(f, &f->yield_nil[mi], NFW_CALLER);
    Scope *m = &c->scopes[mi];
    for (int k = 0; k < m->nparams; k++) {
      LocalVar *pp = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
      LocalVar *own = k < s->nparams && s->pnames[k] ? scope_local(s, s->pnames[k]) : NULL;
      if (pp && nf_open(pp->obj_may_nil) && nf_tracked(f->c, pp->type))
        nf_set(f, &pp->obj_may_nil, own ? nf_slot_why(f, &own->obj_may_nil) : NFW_OPAQUE);
    }
  }
}

/* Is a value method m answers a box: its body's last statement, or a
   `return`'s? */
static int nf_ret_boxed(NF *f, Scope *m, const int *rets, int nrets) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  int last = m->body;
  if (last >= 0 && nt_kind(nt, last) == NK_StatementsNode) {
    int bn = 0; const int *bv = nt_arr(nt, last, "body", &bn);
    last = bn > 0 ? bv[bn - 1] : -1;
  }
  if (last >= 0 && comp_ntype(c, last) == TY_POLY) return 1;
  for (int k = 0; k < nrets; k++) {
    int rn; const int *rv = nt_call_args(nt, rets[k], &rn);
    if (rn == 1 && comp_ntype(c, rv[0]) == TY_POLY) return 1;
  }
  return 0;
}

/* A method's value: its body's, or a `return`'s */
static void nf_returns(NF *f, int **rets, int *nrets) {
  Compiler *c = f->c;
  const NodeTable *nt = f->nt;
  for (int mi = 1; mi < c->nscopes; mi++) {
    Scope *m = &c->scopes[mi];
    /* `new` drops initialize's value */
    if (!nf_open(m->ret_obj_may_nil) || m->def_node < 0 || (m->name && sp_streq(m->name, "initialize"))) continue;
    int why = m->body < 0 ? NFW_NIL : nf_list(f, m->body);
    for (int k = 0; k < nrets[mi] && why != NFW_NIL; k++) {
      int rn; const int *rv = nt_call_args(nt, rets[mi][k], &rn);
      why = nf_or(why, rn == 0 ? NFW_NIL : rn == 1 ? nf_expr(f, rv[0]) : NFW_NONE);
    }
    /* a signature types the value as the class and the body answers a box,
       which may hold nil: the return lets the nil through as the pointer's
       NULL, so a call on the value tests for it, as one on a seeded
       parameter a box reaches does (mark_nullable_params_of_call) */
    if (why != NFW_NIL && m->ret_rbs_seeded && m->ret_rbs_type != TY_UNKNOWN && nf_tracked(c, m->ret) && nf_ret_boxed(f, m, rets[mi], nrets[mi]))
      why = NFW_NIL;
    /* A singleton override delegates to its parent on #dup or before the
       definition runs: nil returned by that parent reaches callers through
       the override's slot (disqualifying value-type layout and keeping NULL
       guards on pointer returns). */
    if (why != NFW_NIL) {
      const Scope *ps = sg_override_parent(c, m);
      if (ps) {
        if (ps->ret == TY_NIL || ps->ret == TY_VOID) why = NFW_NIL;
        else why = nf_or(why, nf_slot_why(f, &ps->ret_obj_may_nil));
      }
    }
    nf_set(f, &m->ret_obj_may_nil, why);
  }
}

/* the method scope node n's `return` or `yield` belongs to: its DefNode's,
   or -1 inside a lambda */
static int nf_owner_method(NF *f, int n) {
  for (int cur = n, d = 0; cur >= 0 && d < 4096; cur = f->par[cur], d++) {
    NodeKind k = nt_kind(f->nt, cur);
    if (k == NK_LambdaNode) return -1;
    if (k == NK_DefNode) return f->def_mi[cur];
  }
  return -1;
}

/* collect, per method scope, the nodes of kind k that belong to it */
static void nf_collect(NF *f, NodeKind k, int ***out, int **nout) {
  Compiler *c = f->c;
  int **v = sp_xcalloc((size_t)c->nscopes + 1, sizeof *v);
  int *n = sp_xcalloc((size_t)c->nscopes + 1, sizeof *n);
  int *cap = sp_xcalloc((size_t)c->nscopes + 1, sizeof *cap);
  NT_FOREACH_KIND(f->nt, k, id) {
    int mi = nf_owner_method(f, id);
    if (mi < 0 || mi >= c->nscopes) continue;
    SP_VEC_ENSURE(v[mi], cap[mi], n[mi] + 1, 4);
    v[mi][n[mi]++] = id;
  }
  free(cap);
  *out = v; *nout = n;
}

static void nf_free_lists(Compiler *c, int **v, int *n) {
  for (int i = 0; i <= c->nscopes; i++) free(v[i]);
  free(v); free(n);
}

/* Is read `r` left outside the program's tree: its parents end at neither a
   file's root nor its own scope's def or body, as the arguments of a call a
   lowering rewrote do (`c.delete(n) if c`)? Such a read never runs, and the
   definite-assignment walk, which finds no statement around it, would answer
   that it may run before any write. */
static int nf_read_orphaned(Compiler *c, const int *par, int r) {
  if (!par || r < 0 || r >= c->nt->count) return 0;
  int q = r;
  for (int d = 0; par[q] >= 0 && d < c->nt->count; d++) q = par[q];
  if (nt_kind(c->nt, q) == NK_ProgramNode) return 0;
  Scope *s = comp_scope_of(c, r);
  return !s || (q != s->def_node && q != s->body);
}

void an_nil_facts(Compiler *c) {
  const NodeTable *nt = c->nt;
  NF f;
  memset(&f, 0, sizeof f);
  f.c = c; f.nt = nt; f.rj = elab_return_jumps(c);
  f.par = du_parent_map(nt);
  if (!f.par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  f.stmt_pos = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  for (int k = 0; k < nt->count; k++) f.stmt_pos[k] = -1;
  NT_FOREACH_KIND(nt, NK_StatementsNode, sn) {
    int bn = 0; const int *b = nt_arr(nt, sn, "body", &bn);
    for (int i = 0; i < bn; i++)
      if (b[i] >= 0 && b[i] < nt->count) f.stmt_pos[b[i]] = i;
  }
  f.memo = sp_xcalloc((size_t)nt->count + 1, 1);
  f.ememo = sp_xcalloc((size_t)nt->count + 1, 1);
  f.def_mi = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  f.yield_nil = sp_xcalloc((size_t)c->nscopes + 1, sizeof *f.yield_nil);
  f.byname = sp_xmalloc(sizeof(int) * ((size_t)c->nscopes + 1));
  for (int k = 1; k < c->nscopes; k++)
    if (c->scopes[k].name && c->scopes[k].class_id >= 0) f.byname[f.nbyname++] = k;
  nf_sort_c = c;
  qsort(f.byname, (size_t)f.nbyname, sizeof *f.byname, nf_byname_cmp);
  int nrd = 0;
  for (int k = 0; k < c->nclasses; k++) nrd += c->classes[k].nreaders;
  f.rdname = sp_xmalloc(sizeof *f.rdname * ((size_t)nrd + 1));
  for (int k = 0; k < c->nclasses; k++)
    for (int j = 0; j < c->classes[k].nreaders; j++) {
      /* (one its superclass has too is in that class's walk) */
      int up = c->classes[k].parent;
      if (up >= 0 && up < c->nclasses && comp_is_reader(&c->classes[up], c->classes[k].readers[j])) continue;
      f.rdname[f.nrdname++] = (NFReader){ c->classes[k].readers[j], k };
    }
  qsort(f.rdname, (size_t)f.nrdname, sizeof *f.rdname, nf_reader_cmp);
  int nilk = comp_core_class(c, CORE_NILCLASS);
  for (int k = 1; nilk >= 0 && k < c->nscopes && !f.nil_methods; k++)
    f.nil_methods = c->scopes[k].class_id == nilk && !c->scopes[k].is_cmethod && c->scopes[k].def_node >= 0;
  /* the class tree, downwards */
  int nedges = 0;
  for (int k = 0; k < c->nclasses; k++) nedges += 1 + c->classes[k].nincluded_mods;
  f.kid_head = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f.kid_next = sp_xmalloc(sizeof(int) * ((size_t)nedges + 1));
  f.kid_to = sp_xmalloc(sizeof(int) * ((size_t)nedges + 1));
  f.dfs = sp_xmalloc(sizeof(int) * ((size_t)c->nclasses + 1));
  f.seen = sp_xcalloc((size_t)c->nclasses + 1, sizeof *f.seen);
  f.mod = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int k = 0; k < c->nclasses; k++) f.kid_head[k] = -1;
  for (int k = 0, e = 0; k < c->nclasses; k++) {
    int p = c->classes[k].parent;
    if (p >= 0 && p < c->nclasses && p != k) {
      f.kid_to[e] = k; f.kid_next[e] = f.kid_head[p]; f.kid_head[p] = e++;
    }
    for (int m = 0; m < c->classes[k].nincluded_mods; m++) {
      int im = c->classes[k].included_mods[m];
      if (im < 0 || im >= c->nclasses) continue;
      f.mod[im] = 1;
      if (im == k) continue;
      f.kid_to[e] = k; f.kid_next[e] = f.kid_head[im]; f.kid_head[im] = e++;
    }
  }
  f.pl_mi = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  f.pl_owner = sp_xcalloc((size_t)nt->count + 1, sizeof *f.pl_owner);
  f.pl_disp = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int k = 0; k < nt->count; k++) { f.def_mi[k] = -1; f.pl_mi[k] = -2; }
  for (int mi = 1; mi < c->nscopes; mi++) {
    int d = c->scopes[mi].def_node;
    if (d >= 0 && d < nt->count && f.def_mi[d] < 0) f.def_mi[d] = mi;
  }
  /* the slots start from what is known before any value is: a parameter
     some call hands nil (obj_nilable), a slot a read can reach before any
     write, a parameter a call the analysis cannot see binds */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn) continue;
    if (sp_streq(cn, "instance_variable_set")) f.all_ivars_nil = 1;
    if (!sp_streq(cn, "send") && !sp_streq(cn, "__send__") && !sp_streq(cn, "public_send") &&
        !sp_streq(cn, "method") && !sp_streq(cn, "public_method") && !sp_streq(cn, "instance_method") &&
        !sp_streq(cn, "define_method") && !sp_streq(cn, "alias_method"))
      continue;
    int a = nt_ref(nt, id, "arguments"), an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      const char *s = nt_is_str_or_sym_kind(ak) ? nt_str(nt, av[i], ak == NK_SymbolNode ? "value" : "content") : NULL;
      if (!s) continue;
      if (!anh_has(&f.dyn, s)) anh_add(&f.dyn, s);
    }
  }
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *m = &c->scopes[mi];
    m->ret_obj_may_nil = 0;
    int unseen = mi > 0 && m->def_node >= 0 && nf_unseen_callers(&f, m);
    /* a block from a caller not seen: a dynamic call, a proc-form clone's */
    if (unseen || scope_yields_by_proc(m)) nf_set(&f, &f.yield_nil[mi], NFW_CALLER);
    for (int k = 0; k < m->nlocals; k++) m->locals[k].obj_may_nil = m->locals[k].obj_elem_may_nil = 0;
    for (int k = 0; k < m->nlocals; k++) {
      LocalVar *lv = &m->locals[k];
      if (!nf_tracked(c, lv->type) && !(lv->is_param && lv->type == TY_POLY)) continue;
      /* the Array a *rest gathers and the Hash a **kwrest does are never nil, whoever calls */
      int gathers = lv->is_param && lv->name &&
                    ((m->rest_idx >= 0 && m->pnames[m->rest_idx] && sp_streq(lv->name, m->pnames[m->rest_idx])) ||
                     (m->kwrest_idx >= 0 && m->pnames[m->kwrest_idx] && sp_streq(lv->name, m->pnames[m->kwrest_idx])));
      if (lv->is_param && lv->obj_nilable) nf_set(&f, &lv->obj_may_nil, NFW_NIL);
      if (lv->is_param && unseen && !gathers) nf_set(&f, &lv->obj_may_nil, NFW_CALLER);
      if (lv->or_written && !lv->is_param && !lv->is_block_param) nf_set(&f, &lv->obj_may_nil, NFW_UNSET);
    }
  }
  /* (recomputed below: a class whose answer moves is touched at the end) */
  unsigned char *none_was = sp_xcalloc((size_t)c->nclasses + 1, 1);
  for (int k = 0; k < c->nclasses; k++) { none_was[k] = (unsigned char)c->classes[k].native_none; c->classes[k].native_none = 0; }
  for (int g = 0; g < c->ngvars; g++) c->gvars[g].obj_may_nil = c->gvars[g].obj_elem_may_nil = 0;
  for (int k = 0; k < c->nconsts; k++) c->consts[k].obj_may_nil = c->consts[k].obj_elem_may_nil = 0;
  /* a read the definite-assignment walk finds can run before any write */
  {
    static const NodeKind rk[] = { NK_LocalVariableReadNode, NK_LocalVariableAndWriteNode,
                                   NK_LocalVariableOperatorWriteNode };
    for (int q = 0; q < 3; q++)
      NT_FOREACH_KIND(nt, rk[q], r) {
        const char *nm = nt_str(nt, r, "name");
        LocalVar *lv = nf_local_of(&f, r, nm);
        if (!lv || lv->is_param || lv->is_block_param || !nf_open(lv->obj_may_nil) || !nf_tracked(c, lv->type)) continue;
        if (nf_read_orphaned(c, comp_parent_map(c), r)) continue;
        if (du_read_maybe_unset(c, r, nm)) nf_set(&f, &lv->obj_may_nil, NFW_UNSET);
      }
  }
  /* globals are nil until their first write, which a method reading one
     cannot be shown to follow: an object global read in a method or a
     block run later may be nil (a load-phase read ahead of every write too) */
  NT_FOREACH_KIND(nt, NK_GlobalVariableReadNode, r) {
    const char *gn = nt_str(nt, r, "name");
    LocalVar *g = gn && gn[0] == '$' ? comp_gvar(c, comp_resolve_gvar(c, gn + 1)) : NULL;
    if (!g || !nf_open(g->obj_may_nil) || !nf_tracked(c, g->type)) continue;
    if (!nf_written_before(&f, r, ELAB_GVAR, gn + 1)) nf_set(&f, &g->obj_may_nil, NFW_GLOBAL);
  }
  int **yields, *nyields, **rets, *nrets;
  nf_collect(&f, NK_YieldNode, &yields, &nyields);
  nf_collect(&f, NK_ReturnNode, &rets, &nrets);
  /* Every round only sets flags, so it stops; the cap is the backstop
     against a non-monotone round, as mark_nullable_int_locals' is. */
  long rounds_max = c->nscopes + 2 + c->ngvars + c->nconsts + nt->count;
  for (long round = 0; round < rounds_max; round++) {
    f.changed = 0;
    f.round = (int)round;
    memset(f.memo, 0, (size_t)nt->count + 1);
    memset(f.ememo, 0, (size_t)nt->count + 1);
    nf_native_none_ctors(&f);
    nf_writes(&f);
    nf_elem_writes(&f);
    nf_calls(&f, yields, nyields);
    nf_returns(&f, rets, nrets);
    if (!f.changed) break;
  }
  /* the element facts first, from the settled slots, so f.ememo is populated
     for cyclic arrays before the final nf_expr sweep */
  memset(f.memo, 0, (size_t)nt->count + 1);
  memset(f.ememo, 0, (size_t)nt->count + 1);
  f.round++;
  free(c->nil_elem_fact);
  c->nil_elem_fact = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int id = 0; id < nt->count; id++)
    if (nf_elem_tracked(comp_ntype(c, id))) c->nil_elem_fact[id] = (unsigned char)(nf_elem(&f, id, 0) != 0);
  /* the node facts, from the same settled slots; keep any still-tainted
     (e.g. depth-capped) node's result off f.memo during the sweep and publish
     its conservative join nf_or(r, NFW_ELEM_NIL) afterward so written nil
     reasons are preserved for cplan_nil_written instead of collapsing to
     NFW_OPAQUE. */
  unsigned char *tainted_fact = NULL;
  for (int id = 0; id < nt->count; id++) {
    int r = nf_expr(&f, id);
    if (f.memo[id] == 0) {
      if (!tainted_fact) tainted_fact = sp_xcalloc((size_t)nt->count + 1, 1);
      tainted_fact[id] = nf_code(nf_or(r, NFW_ELEM_NIL), 0);
    }
  }
  if (tainted_fact) {
    for (int id = 0; id < nt->count; id++)
      if (f.memo[id] == 0) f.memo[id] = tainted_fact[id];
    free(tainted_fact);
  }
  free(c->nil_fact);
  c->nil_fact = f.memo;
  c->nil_fact_n = nt->count;
  c->nil_fact_gen++;
  /* the ivars, by class */
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    free(ci->ivar_obj_may_nil);
    free(ci->ivar_elem_may_nil);
    ci->ivar_obj_may_nil = sp_xcalloc((size_t)ci->nivars + 1, 1);
    ci->ivar_elem_may_nil = sp_xcalloc((size_t)ci->nivars + 1, 1);
    ci->n_ivar_obj_may_nil = ci->nivars;
    for (int i = 0; i < ci->nivars; i++)
      ci->ivar_obj_may_nil[i] = (unsigned char)(nf_tracked(c, ci->ivar_types[i]) ? nf_ivar(&f, k, ci->ivars[i]) : NFW_NONE);
    /* the element flag a read in k's methods takes */
    for (int i = 0; i < ci->nivars; i++)
      ci->ivar_elem_may_nil[i] = (unsigned char)(nf_elem_tracked(ci->ivar_types[i]) &&
                                                 nf_elem_ivar_op(&f, k, ci->ivars[i], 0));
  }
  /* (--ext-class asks where an ivar's nil comes from, nil_fact_ivar_own: a store that names no ivar, which makes them all
     may-be-nil above, hides the program's own) */
  if (f.all_ivars_nil && g_ext_classes) {
    f.all_ivars_nil = 0; f.round++;
    for (int k = 0; k < c->nclasses; k++)
      for (int i = 0; i < c->classes[k].n_ivar_obj_may_nil; i++) {
        int w = c->classes[k].ivar_obj_may_nil[i] ? nf_ivar(&f, k, c->classes[k].ivars[i]) : NFW_NONE;
        if (w != NFW_NONE) c->classes[k].ivar_obj_may_nil[i] = (unsigned char)w;
      }
  }
  for (int k = 0; k < c->nclasses; k++)
    if (none_was[k] != (unsigned char)c->classes[k].native_none) comp_touch_class(c->classes[k].idx);
  free(none_was);
  nf_free_lists(c, yields, nyields);
  nf_free_lists(c, rets, nrets);
  for (int k = 0; k < f.iv_cap; k++) free((char *)f.iv[k].name);
  for (int k = 0; k < f.sg_cap; k++) free(f.sg[k].guarded);
  free(f.ememo);
  free(f.par); free(f.stmt_pos); free(f.def_mi); free(f.iv); anh_free(&f.dyn); free(f.rg); free(f.sg);
  free(f.pl_mi); free(f.pl_owner); free(f.pl_disp); free(f.yield_nil); free(f.byname); free(f.rdname);
  free(f.kid_head); free(f.kid_next); free(f.kid_to); free(f.dfs); free(f.seen); free(f.mod);
}

int nil_fact_tracked(TyKind t) {
  return ty_is_object(t) || t == TY_STRING || t == TY_SYMBOL || ty_is_array(t) || ty_is_obj_array(t) ||
         ty_is_hash(t) || t == TY_IO || t == TY_METHOD || t == TY_REGEX;
}

int nil_fact_node(const Compiler *c, int node) {
  if (node < 0) return 0;
  if (!c->nil_fact || node >= c->nil_fact_n) return nf_tracked(c, comp_ntype_settled(c, node));
  return (c->nil_fact[node] & 3) == NF_MAY_NIL;
}

int nil_fact_why(const Compiler *c, int node) {
  if (node < 0 || !c->nil_fact || node >= c->nil_fact_n) return NFW_OPAQUE;
  unsigned char m = c->nil_fact[node];
  return (m & 3) == NF_MAY_NIL ? m >> 2 : (m & 3) == NF_GUARDED ? NFW_GUARDED : NFW_NONE;
}


int nil_fact_written(const Compiler *c, int node) {
  int w = nil_fact_why(c, node);
  return w == NFW_NIL || w == NFW_NO_ELSE || w == NFW_SAFE_NAV || w == NFW_UNSET;
}

/* a String key that may be nil: a nil the program writes, or a read of an
   ivar before a write of it */
int nil_fact_string_key(const Compiler *c, int node) {
  return nil_fact_written(c, node) || nil_fact_why(c, node) == NFW_IVAR;
}
/* Is the Hash literal `id`, in parentheses or not, an argument of a `p` or `pp`
   whose value nothing reads? p takes any kind of Hash; a slot it is returned
   to may keep the String-keyed kind. */
int nil_fact_printed(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (id < 0 || id >= nt->count) return 0;
  for (int body; (body = par[id]) >= 0 && nt_kind(nt, body) == NK_StatementsNode && par[body] >= 0 &&
                 nt_kind(nt, par[body]) == NK_ParenthesesNode;) {
    int n = 0; nt_arr(nt, body, "body", &n);
    if (n != 1) return 0;
    id = par[body];
  }
  int a = par[id];
  int call = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, call, "name");
  return nm && (sp_streq(nm, "p") || sp_streq(nm, "pp")) && comp_self_call_mi(c, call, nm) < 0 &&
         ct_value_discarded(nt, par, call);
}

/* Does the program itself give a method the name `nm`, `map` or `collect` (builtins/ defines them too)? Asked once for
   each. */
static int nil_prog_gives(Compiler *c, const char *nm) {
  static const Compiler *of; static int nscopes; static int gives[2];
  if (of != c || nscopes != c->nscopes) {
    of = c; nscopes = c->nscopes;
    gives[0] = an_prog_names_method("map"); gives[1] = an_prog_names_method("collect");
    for (int i = 1; i < c->nscopes; i++) {
      const char *sn = c->scopes[i].name;
      if (sn && (sp_streq(sn, "map") || sp_streq(sn, "collect")) && !comp_scope_is_prelude(c, i)) gives[sn[0] == 'c'] = 1;
    }
  }
  return gives[nm[0] == 'c'];
}

/* Is the Hash literal `id` the value of the block of a `map` or `collect` that is the builtin's: the
   program defines no method of the name? */
int nil_fact_block_value(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int body = id >= 0 && id < nt->count ? par[id] : -1;
  int blk = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? par[body] : -1;
  int call = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? par[blk] : -1;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  if (n <= 0 || st[n - 1] != id) return 0;
  const char *nm = nt_str(nt, call, "name");
  return nm && nt_ref(nt, call, "receiver") >= 0 && (sp_streq(nm, "map") || sp_streq(nm, "collect")) &&
         !nil_prog_gives(c, nm);
}

int nil_fact_ivar(const Compiler *c, int cid, const char *ivn) {
  if (cid < 0 || cid >= c->nclasses || !ivn) return 1;
  ClassInfo *ci = (ClassInfo *)&c->classes[cid];   /* (its index by name is a cache) */
  int i = comp_ivar_index(ci, ivn);
  return i < 0 || i >= ci->n_ivar_obj_may_nil || ci->ivar_obj_may_nil[i];
}

/* Has the program itself nil in that ivar: 1 for one it writes, 2 for one only there until a method other than initialize
   sets it, 0 for none? Its calls on the ivar look for the first (cplan_nil), some for the second, which a fault handler
   answers in the others, and none for a nil the analysis cannot bound. */
int nil_fact_ivar_own(const Compiler *c, int cid, const char *ivn) {
  int i = cid >= 0 && cid < c->nclasses && ivn ? comp_ivar_index((ClassInfo *)&c->classes[cid], ivn) : -1;
  int w = i >= 0 && i < c->classes[cid].n_ivar_obj_may_nil ? c->classes[cid].ivar_obj_may_nil[i] : NFW_NONE;
  return cplan_nil_written(w) ? 1 : w == NFW_IVAR ? 2 : 0;
}

int nil_elem_fact_node(const Compiler *c, int node) {
  return node >= 0 && c->nil_elem_fact && node < c->nil_fact_n && c->nil_elem_fact[node];
}
