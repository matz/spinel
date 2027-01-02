/* analyze_desugar_send.c -- dynamic send (`send`/`__send__`/`public_send`) and
 * dynamic `method`/`instance_method` desugaring, split out of analyze_desugar.c. */
#include <ctype.h>
#include <limits.h>
#include "analyze_desugar_send.h"
#include "analyze_reach.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "sp_buf.h"
#include "value_origin.h"
#include "value_pos.h"

/* Does recv, or a call it is made by, carry a block (`y(o) { |v| v }`,
   `y(o) { |v| [v] }[0]`), or is it a local such a call is written to? */
static int recv_from_block_call(const NodeTable *nt, int recv) {
  for (int w = recv; w >= 0 && nt_kind(nt, w) == NK_CallNode; w = nt_ref(nt, w, "receiver"))
    if (nt_ref(nt, w, "block") >= 0) return 1;
  return nt_kind(nt, recv) == NK_LocalVariableReadNode;
}

/* `recv.send(name_expr, args)` with a NON-literal name and an explicit receiver:
   lower it to a static dispatch over the method names that appear as symbol
   literals in the program. For each candidate name `m` we synthesize an ordinary
   `recv.m(args)` call; analyze types each (honoring arity), and codegen keeps the
   ones that resolve on the receiver's type and emits `name == :m1 ? recv.m1(args)
   : ... : NoMethodError` (result poly). A runtime name that is not one of those
   literals -- or whose call does not resolve on the receiver -- is not
   dispatchable and raises NoMethodError. The literal-name forms are rewritten
   earlier (spinel_parse.c / desugar_implicit_send); this covers a name known only
   at runtime but drawn from the program's closed set of symbol literals. The arm
   node ids are stashed on the send under "dyn_send_arms" for codegen. */
/* A literal that could be a method name: an identifier with an optional
   `?`/`!`/`=` tail, or one of the operator methods. */
static int dsend_method_name_shaped(const char *v) {
  static const char *const ops[] = { "+", "-", "*", "/", "%", "**", "==", "!=", "<", "<=", ">", ">=",
    "<=>", "===", "=~", "!~", "<<", ">>", "&", "|", "^", "~", "!", "[]", "[]=", "+@", "-@", "call", NULL };
  for (int k = 0; ops[k]; k++) if (sp_streq(v, ops[k])) return 1;
  unsigned char ch = (unsigned char)v[0];
  if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch >= 0x80)) return 0;
  size_t i = 1;
  for (; v[i]; i++) {
    ch = (unsigned char)v[i];
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch >= 0x80) continue;
    break;
  }
  /* the tail: `?` or `!`, then `=` (a Struct member `verbose?` has the
     writer `verbose?=`), each optional */
  if (v[i] == '?' || v[i] == '!') i++;
  if (v[i] == '=') i++;
  return v[i] == 0;
}

static void dsend_add_name(char ***names, int *n, int *cap, ANameHash *seen, const char *v) {
  if (!v || !*v || anh_has(seen, v)) return;
  if (is_send_family(v)) return;
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 32; *names = (char **)sp_xrealloc(*names, sizeof(char *) * (size_t)*cap); }
  (*names)[(*n)++] = sp_xstrdup(v);
  anh_add(seen, (*names)[*n - 1]);
}

/* The names an instance of `cls` answers. A receiver typed `cls` may hold
   an instance of any subclass (`self` in a base-class method that sends
   "on_#{ev}" to a hook only the subclass defines), so with `subclasses`
   set every descendant's methods, readers, writers and aliases count too. */
const char *const object_methods[] = { "to_s", "inspect", "class", "hash", "frozen?", "nil?",
  "==", "!=", "equal?", "eql?", "respond_to?", "is_a?", "kind_of?", "instance_of?", "freeze", "dup",
  "itself", "object_id",
  /* (and Kernel's other public methods a value of any class answers, which take its block: then, tap; an arm
     only where the program spells the name, object_method_arm) */
  /* (not clone: its arm compiles a class's initialize_clone for a name the run may never give; nor
     singleton_class, which spinel refuses: a Method's arm of it, `v.method(name)`, refused the program) */
  "then", "yield_self", "tap", "===", "<=>", "!~", "!", "enum_for", "to_enum", "display", NULL };
/* Is object_methods[k] an arm of a run-time name: the first ones always; Kernel's others (then, tap, ===) only
   where a Symbol or String literal of the program is the name or a piece of its start ("ta" + "p"), as an arm of
   tap in every computed send with a block gave the block the receiver, and a block parameter every receiver's
   class */
static int object_method_arm(Compiler *c, int k) {
  static int first_extra = -1;
  if (first_extra < 0)
    for (int i = 0; object_methods[i]; i++) if (sp_streq(object_methods[i], "then")) { first_extra = i; break; }
  if (k < first_extra) return 1;
  AnDesugarCaches *ad = ad_caches(c);
  const NodeTable *nt = c->nt;
  if (!(ad->oma.nt == nt && ad->oma.ver == nt->version && ad->oma.edits == nt->edits)) {
    unsigned bits = 0;
    static const NodeKind kinds[] = { NK_SymbolNode, NK_StringNode };
    for (int q = 0; q < 2; q++)
      NT_FOREACH_KIND(nt, kinds[q], id) {
        const char *v = nt_str(nt, id, q == 0 ? "value" : "content");
        size_t l = v ? strlen(v) : 0;
        if (!l) continue;
        for (int i = first_extra; object_methods[i] && i - first_extra < 32; i++) {
          size_t ml = strlen(object_methods[i]);
          if (l == ml ? strcmp(v, object_methods[i]) == 0 : l >= 2 && l < ml && strncmp(v, object_methods[i], l) == 0)
            bits |= 1u << (i - first_extra);
        }
      }
    ad->oma.nt = nt; ad->oma.ver = nt->version; ad->oma.edits = nt->edits; ad->oma.bits = bits;
  }
  return k - first_extra < 32 && (ad->oma.bits >> (k - first_extra)) & 1u;
}
/* ...and the reflections on ivars, which a name the program computes reaches
   only where it spells one (an_ivar_reflection_spelled): an arm of
   instance_variable_set in every computed send would write any ivar of any
   class, which no ivar's type or nil-ness would then survive. */
const char *const object_ivar_reflections[] = { "instance_variables", "instance_variable_get",
  "instance_variable_set", "instance_variable_defined?", NULL };
static const char *const ivar_reflection_names[] = { "instance_variables", "instance_variable_get",
  "instance_variable_set", "instance_variable_defined?", "remove_instance_variable", NULL };
/* Does the program spell an ivar reflection's name, or a piece of one at
   least "instance_" long ("instance_variable_" + "set", "instance_#{x}",
   "instance" + "_variable_get")? A Symbol or String literal is the only way a
   computed name gets those letters. A shorter piece does not count: aasm
   writes `private :instance`, and its every computed send would get the
   arms back (#14576). */
int an_ivar_reflection_spelled(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  const NodeTable *nt = c->nt;
  if (ad->ir_spelled.ans >= 0 && ad->ir_spelled.nt == nt && ad->ir_spelled.ver == nt->version &&
      ad->ir_spelled.edits == nt->edits)
    return ad->ir_spelled.ans;
  int ans = 0;
  static const NodeKind kinds[] = { NK_SymbolNode, NK_StringNode };
  for (int q = 0; q < 2 && !ans; q++)
    NT_FOREACH_KIND(nt, kinds[q], id) {
      const char *v = nt_str(nt, id, q == 0 ? "value" : "content");
      if (!v) continue;
      while (*v && isspace((unsigned char)*v)) v++;
      size_t l = strlen(v);
      while (l > 0 && isspace((unsigned char)v[l - 1])) l--;   /* "instance_variable_get\n".chomp */
      if (l < 9) continue;
      for (int k = 0; ivar_reflection_names[k] && !ans; k++)
        for (const char *p = ivar_reflection_names[k]; *p && !ans; p++)
          if (strncmp(p, v, l) == 0) ans = 1;
      if (ans) break;
    }
  ad->ir_spelled.nt = nt; ad->ir_spelled.ver = nt->version; ad->ir_spelled.edits = nt->edits; ad->ir_spelled.ans = ans;
  return ans;
}
/* While desugar_dynamic_send runs, each class's names are computed once:
   an untyped receiver's send asks every class, and every such send asked
   again (dsend_receiver_names_uncached walks each class's chain, and the
   plan lists a class by walking the scopes: dsend_cplan_names holds that). The
   memo is dropped if the class or scope table grows meanwhile. Callers own
   what they get back, as before.

   It is kept from one run of the passes to the next while nothing its
   answers read has moved since it was made (dsn_memo_kept): every round of
   the fixpoint asked every class again, about an hour of a Rails
   application's build. Its answers read the scopes' classes and names and
   the chains (the frozen scope index's epoch, no scope moved, the scope
   and class counts, as the chain lookup's memo is kept), the parents and
   aliases (comp_class_shape_gen), and the readers and writers
   (comp_table_gen). */
static void dsend_free_names(char **names, int n) {
  for (int k = 0; k < n; k++) free(names[k]);
  free(names);
}
static void dsn_memo_free(Compiler *c) {
  if (c->dsn.names) {
    for (int i = 0; i < c->dsn.ncls * 2 + 2; i++)
      if (c->dsn.n[i] >= 0) dsend_free_names(c->dsn.names[i], c->dsn.n[i]);
  }
  free(c->dsn.names); free(c->dsn.n);
  dsend_free_names(c->dsn.inames, c->dsn.ninames);
  free(c->dsn.every);
  if (c->dsn.own) {
    for (int i = 0; i < c->dsn.ncls; i++)
      if (c->dsn.nown[i] >= 0) dsend_free_names(c->dsn.own[i], c->dsn.nown[i]);
  }
  free(c->dsn.own); free(c->dsn.nown);
  c->dsn.own = NULL; c->dsn.nown = NULL;
  dsend_free_names(c->dsn.all, c->dsn.nall);
  dsend_free_names(c->dsn.all_any_keys, c->dsn.nall_any);
  anh_free(&c->dsn.all_seen); memset(&c->dsn.all_seen, 0, sizeof c->dsn.all_seen);
  anh_free(&c->dsn.all_any); memset(&c->dsn.all_any, 0, sizeof c->dsn.all_any);
  anh_free_owned(&c->dsn.cm_yes);
  anh_free_owned(&c->dsn.cm_no);
  dsend_free_names(c->dsn.bi, c->dsn.nbi);
  anh_free(&c->dsn.bi_seen); memset(&c->dsn.bi_seen, 0, sizeof c->dsn.bi_seen);
  c->dsn.bi = NULL; c->dsn.nbi = 0; c->dsn.bi_built = 0; c->dsn.nbi_held = 0;
  free(c->dsn.mml); c->dsn.mml = NULL; c->dsn.nmml = 0; c->dsn.mml_built = 0;
  c->dsn.all = NULL; c->dsn.nall = 0; c->dsn.all_built = 0;
  c->dsn.all_any_keys = NULL; c->dsn.nall_any = 0;
  c->dsn.names = NULL; c->dsn.n = NULL; c->dsn.ncls = c->dsn.nscp = 0;
  c->dsn.inames = NULL; c->dsn.ninames = 0;
  c->dsn.every = NULL; c->dsn.nevery = 0;
}
/* Everything Compiler.dsn holds, at the compiler's end */
void dsn_free(Compiler *c) {
  dsn_memo_free(c);
  anh_free(&c->dsn.lits); anh_free(&c->dsn.handed);
  free(c->dsn.by_name); free(c->dsn.by_param);
}
/* The distinct names of the program's instance methods -- a named scope in
   a class, or a top-level def, that is not a class method -- in the order
   the scopes first bear them, less initialize and initialize_copy: the
   names dsend_add_every_object_names asks of Object's chain and the top
   level. They were asked walking every scope once per class, and anew for
   every class of the set (a Rails application: 118,000 scopes, over its
   modules or a class's descendants, for every send on an untyped receiver
   -- most of the pass); the list is one, built once per memo, or once per
   ask without it. */
static char **dsn_inames_build(Compiler *c, int *n) {
  char **in = NULL; int cnt = 0, cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || sc->is_cmethod) continue;
    if (sp_streq(sc->name, "initialize") || sp_streq(sc->name, "initialize_copy")) continue;
    if (anh_has(&seen, sc->name)) continue;
    SP_VEC_ENSURE(in, cap, cnt + 1, 256);
    in[cnt] = sp_xstrdup(sc->name);
    anh_add(&seen, in[cnt]); cnt++;
  }
  anh_free(&seen);
  *n = cnt;
  return in;
}
/* Does an object of class `cls` or of any subclass reach by `m` only a
   compiler's own helper (comp_method_is_private_helper), never a method of
   the program's? (-1: the class is not known, nothing to say) */
static int dsend_name_is_helper(Compiler *c, int cls, const char *m) {
  if (cls < 0 || !comp_method_is_private_helper(c, cls, m)) return 0;
  for (int d = 0; d < c->nclasses; d++)
    if (d != cls && is_descendant(c, d, cls) && comp_method_in_chain(c, d, m, NULL) >= 0 &&
        !comp_method_is_private_helper(c, d, m)) return 0;
  return 1;
}
/* The memo, sized for this table (reset when the table grew) */
static void dsn_memo_sync(Compiler *c) {
  if (c->dsn.ncls == c->nclasses && c->dsn.nscp == c->nscopes && c->dsn.names) return;
  dsn_memo_free(c);
  c->dsn.ncls = c->nclasses; c->dsn.nscp = c->nscopes;
  c->dsn.keyed = comp_scope_index_is_frozen() && !comp_scope_moving();
  c->dsn.sgen = comp_scope_index_gen(); c->dsn.shape = comp_class_shape_gen(); c->dsn.tgen = comp_table_gen;
  c->dsn.names = sp_xcalloc((size_t)(c->dsn.ncls * 2 + 2), sizeof *c->dsn.names);
  c->dsn.n = sp_xmalloc(sizeof *c->dsn.n * (size_t)(c->dsn.ncls * 2 + 2));
  for (int i = 0; i < c->dsn.ncls * 2 + 2; i++) c->dsn.n[i] = -1;
  c->dsn.own = sp_xcalloc((size_t)(c->dsn.ncls + 1), sizeof *c->dsn.own);
  c->dsn.nown = sp_xmalloc(sizeof *c->dsn.nown * (size_t)(c->dsn.ncls + 1));
  for (int i = 0; i <= c->dsn.ncls; i++) c->dsn.nown[i] = -1;
}
/* Has nothing the memo's answers read moved since it was made? */
static int dsn_memo_kept(Compiler *c) {
  return c->dsn.names && c->dsn.keyed && comp_scope_index_is_frozen() && !comp_scope_moving() &&
         c->dsn.sgen == comp_scope_index_gen() && c->dsn.shape == comp_class_shape_gen() &&
         c->dsn.tgen == comp_table_gen && c->dsn.ncls == c->nclasses && c->dsn.nscp == c->nscopes;
}
/* A run of the passes that ask it: the memo on, the one a run before left
   taken up when it still holds, and left for the next when it still does */
static void dsn_memo_begin(Compiler *c) {
  if (!dsn_memo_kept(c)) dsn_memo_free(c);
  c->dsn.on = 1;
}
static void dsn_memo_end(Compiler *c) {
  c->dsn.on = 0;
  if (!dsn_memo_kept(c)) dsn_memo_free(c);
}
/* The instance-method names (dsn_inames_build): the memo's while the pass
   runs, else a list of the asker's own, which it frees (*owned) */
static char **dsn_inames(Compiler *c, int *nin, int *owned) {
  *owned = !c->dsn.on;
  if (*owned) return dsn_inames_build(c, nin);
  dsn_memo_sync(c);
  if (!c->dsn.inames) c->dsn.inames = dsn_inames_build(c, &c->dsn.ninames);
  *nin = c->dsn.ninames;
  return c->dsn.inames;
}
/* What the program defines for every object, in Object or Kernel or at the
   top level, which class cls's own chain does not reach (cls < 0: a
   builtin's receiver, which has no chain of the program's): a known class's
   send(name) raised NoMethodError for the `try` an Object reopening gives
   every object. Not a blank slate's (`< BasicObject`), which has none of
   them. */
/* Is name i of `in` defined for every object: by Object's chain or a
   top-level def (not main's own `def self.k`)? */
static int dsend_every_object_name(Compiler *c, int oc, const char *nm) {
  int tm = comp_name_responder(c, -1, nm, 0);
  return (oc >= 0 && comp_name_responder(c, oc, nm, 0) >= 0) || (tm >= 0 && !c->scopes[tm].is_cmethod);
}
/* ...by a top-level def that may read self, where Object's chain has none of the name */
static int dsend_top_def_reads_self(Compiler *c, int oc, const char *nm) {
  return !(oc >= 0 && comp_name_responder(c, oc, nm, 0) >= 0) && cplan_top_name_reads_class_self(c, nm);
}
static void dsend_add_every_object_names(Compiler *c, int cls, char **in, int nin,
                                         char ***names, int *n, int *cap, ANameHash *seen) {
  if (cls >= 0 && class_is_blank_slate(c, cls)) return;
  int oc = comp_builtin_class_named(c, "Object");
  /* The names are the same for every class: kept with the memo's own
     instance-method names, they are asked once per memo, not once per class
     and per name (most of a held run of the pass). For Object itself its
     chain's names are among the class's own already, and `seen` skips them,
     as the test of `oc != cls` did. */
  if (c->dsn.on && in == c->dsn.inames) {
    if (!c->dsn.every) {
      c->dsn.every = sp_xmalloc(sizeof(int) * (size_t)(nin > 0 ? nin : 1));
      c->dsn.nevery = 0;
      for (int i = 0; i < nin; i++)
        if (dsend_every_object_name(c, oc, in[i])) c->dsn.every[c->dsn.nevery++] = i;
    }
    for (int j = 0; j < c->dsn.nevery; j++) dsend_add_name(names, n, cap, seen, in[c->dsn.every[j]]);
    return;
  }
  for (int i = 0; i < nin; i++)
    if (dsend_every_object_name(c, oc, in[i])) dsend_add_name(names, n, cap, seen, in[i]);
}
static int dsend_receiver_names_uncached(Compiler *c, int cls, int subclasses, char ***out);
static int dsend_receiver_names(Compiler *c, int cls, int subclasses, char ***out) {
  if (!c->dsn.on) return dsend_receiver_names_uncached(c, cls, subclasses, out);
  dsn_memo_sync(c);
  int slot = (cls < 0 ? c->dsn.ncls : cls) * 2 + (subclasses ? 1 : 0);
  if (c->dsn.n[slot] < 0) c->dsn.n[slot] = dsend_receiver_names_uncached(c, cls, subclasses, &c->dsn.names[slot]);
  int n = c->dsn.n[slot];
  char **copy = (char **)sp_xmalloc(sizeof(char *) * (size_t)(n > 0 ? n : 1));
  for (int j = 0; j < n; j++) copy[j] = sp_xstrdup(c->dsn.names[slot][j]);
  *out = copy;
  return n;
}
/* The names a send on a receiver of no known kind dispatches over ahead of
   the program's other names: every class's but a module's
   (dsend_receiver_names, the class's own), in class order, each at its
   first class, send's family left out (dsend_add_name), with the set of
   them (*seen) and the set of every name, send's family among them (*any:
   what the literals of a send are picked by). The memo's, built once
   while the pass runs: 1, and the list in *all; 0 with the memo off, when
   the asker walks the classes itself. Each site walked every class's list
   through its own set to build this: (classes x names) a site, most of
   the pass on an application with a few thousand classes. The list is the
   walk's answer when no class is excluded; a site that excludes some
   walks as before. */
static int dsn_all_names(Compiler *c, char ***all, int *n, const ANameHash **seen, const ANameHash **any) {
  if (!c->dsn.on) return 0;
  dsn_memo_sync(c);
  if (!c->dsn.all_built) {
    int cap = 0, kcap = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (comp_class_is_module(c, &c->classes[k])) continue;
      char **kn = NULL; int nk = dsend_receiver_names(c, k, 0, &kn);
      for (int j = 0; j < nk; j++) {
        dsend_add_name(&c->dsn.all, &c->dsn.nall, &cap, &c->dsn.all_seen, kn[j]);
        if (anh_has(&c->dsn.all_any, kn[j])) { free(kn[j]); continue; }
        SP_VEC_ENSURE(c->dsn.all_any_keys, kcap, c->dsn.nall_any + 1, 256);
        c->dsn.all_any_keys[c->dsn.nall_any++] = kn[j];
        anh_add(&c->dsn.all_any, kn[j]);
      }
      free(kn);
    }
    c->dsn.all_built = 1;
  }
  *all = c->dsn.all; *n = c->dsn.nall; *seen = &c->dsn.all_seen; *any = &c->dsn.all_any;
  return 1;
}
/* The names the call plan lists for one class (cplan_list_candidates): its
   defs, the copies of an included module's, its aliases and the readers and
   writers it introduces, each asked the plan's question, as a call reaches
   them (CT_REACH: a Struct's generated iterators count). A send reaches a
   private one too, so the visibility is not asked. */
typedef struct { char ***names; int *n, *cap; ANameHash *seen; } DsendSink;
static void dsend_note_candidate(void *ud, const char *nm, int vis) {
  const DsendSink *k = ud;
  (void)vis;
  if (is_initialize_family(nm)) return;
  dsend_add_name(k->names, k->n, k->cap, k->seen, nm);
}
static int dsend_class_names_uncached(Compiler *c, int cls, char ***out) {
  char **names = NULL; int n = 0, cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  DsendSink sink = { &names, &n, &cap, &seen };
  cplan_list_candidates(c, cls, CT_REACH, dsend_note_candidate, &sink);
  anh_free(&seen);
  *out = names;
  return n;
}
/* ...held with the memo while the pass runs: every class asks its whole
   chain, and the plan lists a class by walking the scopes once. *out is the
   memo's (valid until it is dropped). */
static int dsend_cplan_names(Compiler *c, int cls, char ***out) {
  dsn_memo_sync(c);
  if (c->dsn.nown[cls] < 0) c->dsn.nown[cls] = dsend_class_names_uncached(c, cls, &c->dsn.own[cls]);
  *out = c->dsn.own[cls];
  return c->dsn.nown[cls];
}
/* A cached list belongs to the plan. Uncached names are ours until
   dsend_add_name has copied the candidates we need. */
static void dsend_add_chain_names(Compiler *c, int cls, int skip_object, char ***names, int *n, int *cap, ANameHash *seen) {
  for (int k = cls; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    char **kn = NULL;
    int nk = c->dsn.on ? dsend_cplan_names(c, k, &kn) : dsend_class_names_uncached(c, k, &kn);
    for (int j = 0; j < nk; j++) {
      if (skip_object && is_object_method_name(kn[j])) continue;
      dsend_add_name(names, n, cap, seen, kn[j]);
    }
    if (!c->dsn.on) dsend_free_names(kn, nk);
  }
}
static int dsend_receiver_names_uncached(Compiler *c, int cls, int subclasses, char ***out) {
  char **names = NULL; int n = 0, cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  int nin = 0, owned; char **in = dsn_inames(c, &nin, &owned);
  for (int d = 0; d < c->nclasses; d++) {
    if (cls < 0 ? comp_class_is_module(c, &c->classes[d]) : d != cls && !(subclasses && is_descendant(c, d, cls))) continue;
    dsend_add_chain_names(c, d, 0, &names, &n, &cap, &seen);
  }
  if (cls >= 0) dsend_add_every_object_names(c, cls, in, nin, &names, &n, &cap, &seen);
  for (int k = 0; object_methods[k]; k++) if (object_method_arm(c, k)) dsend_add_name(&names, &n, &cap, &seen, object_methods[k]);
  if (an_ivar_reflection_spelled(c))
    for (int k = 0; object_ivar_reflections[k]; k++) dsend_add_name(&names, &n, &cap, &seen, object_ivar_reflections[k]);
  anh_free(&seen);
  if (owned) dsend_free_names(in, nin);
  *out = names;
  return n;
}

/* Do two values of a name's local spell the same name shape: one kind, and for an interpolation the same parts,
   its literal ones with the same text? (A split that writes the statement into each of its arms leaves the
   local with copies of one write.) */
static int dsend_name_same_shape(const NodeTable *nt, int a, int b) {
  NodeKind k = nt_kind(nt, a);
  if (a < 0 || b < 0 || k != nt_kind(nt, b)) return 0;
  if (k == NK_StringNode) return sp_streq(nt_str(nt, a, "content"), nt_str(nt, b, "content"));
  if (k == NK_SymbolNode) return sp_streq(nt_str(nt, a, "value"), nt_str(nt, b, "value"));
  if (k == NK_LocalVariableReadNode) return sp_streq(nt_str(nt, a, "name"), nt_str(nt, b, "name"));
  if (k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) return 0;
  int na = 0, nb = 0;
  const int *pa = nt_arr(nt, a, "parts", &na), *pb = nt_arr(nt, b, "parts", &nb);
  if (na != nb) return 0;
  for (int i = 0; i < na; i++) {
    NodeKind pk = nt_kind(nt, pa[i]);
    if (pk != nt_kind(nt, pb[i])) return 0;
    if (pk == NK_StringNode && !sp_streq(nt_str(nt, pa[i], "content"), nt_str(nt, pb[i], "content"))) return 0;
  }
  return 1;
}
/* Follow local copies back to their sources. Walk each local's
   writes once, including when a chain of copies closes a cycle. */
static void dsend_local_sources(Compiler *c, int scope, const char *name, ANameHash *seen) {
  if (anh_has(seen, name)) return;
  int i = seen->n;
  anh_add(seen, name);
  for (; i < seen->n; i++) {
    const char *nm = seen->key[i];
    for (int w = comp_lvw_first_valued(c, scope, nm); w >= 0; w = comp_lvw_next_valued(c, w, scope, nm)) {
      if (nt_kind(c->nt, w) != NK_LocalVariableWriteNode) continue;
      int v = nt_value_unwrap(c->nt, nt_ref(c->nt, w, "value"));
      if (nt_kind(c->nt, v) != NK_LocalVariableReadNode) continue;
      const char *src = nt_str(c->nt, v, "name");
      if (src && !anh_has(seen, src)) anh_add(seen, src);
    }
  }
}
/* The names of the locals a String mutator is called on anywhere (`m.replace(x)`, `m << x`), by the node count they
   were read at. (By name alone, not scope: one walk of the calls serves every send.) */
static int dsend_name_mutated(Compiler *c, const char *vn, int scope) {
  const NodeTable *nt = c->nt;
  AnDesugarCaches *ad = ad_caches(c);
  /* Only a copy actually used as the receiver of a mutator can change
     the original String. Track such copies in the scope that made them. */
  if (ad->dsm.nt != nt || ad->dsm.count > nt->count) {
    anh_free(&ad->dsm.names); memset(&ad->dsm.names, 0, sizeof ad->dsm.names);
    for (int i = 0; i < ad->dsm.cap; i++) anh_free(&ad->dsm.aliases[i]);
    free(ad->dsm.aliases); ad->dsm.aliases = NULL; ad->dsm.cap = 0;
    ad->dsm.nt = nt; ad->dsm.count = 0;
  }
  /* (the table only grows: a new call is read once, not the whole program again per send) */
  for (int id = ad->dsm.count; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int r = nt_ref(nt, id, "receiver");
    if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || !an_str_mutator_name(nt_str(nt, id, "name"))) continue;
    const char *rn = nt_str(nt, r, "name");
    if (!rn) continue;
    if (!anh_has(&ad->dsm.names, rn)) anh_add(&ad->dsm.names, rn);
    int sc = comp_scope_of(c, r)->idx;
    if (sc >= ad->dsm.cap) {
      int old = ad->dsm.cap;
      SP_VEC_ENSURE(ad->dsm.aliases, ad->dsm.cap, sc + 1, 16);
      memset(ad->dsm.aliases + old, 0, (size_t)(ad->dsm.cap - old) * sizeof *ad->dsm.aliases);
    }
    dsend_local_sources(c, sc, rn, &ad->dsm.aliases[sc]);
  }
  ad->dsm.count = nt->count;
  return anh_has(&ad->dsm.names, vn) || (scope >= 0 && scope < ad->dsm.cap && anh_has(&ad->dsm.aliases[scope], vn));
}
/* A parameter can still hold the caller's value, and a mutation
   can give the name a spelling none of the assignments had. */
static int dsend_external_name(Compiler *c, Scope *sc, const char *vn) {
  for (int i = 0; i < sc->nparams; i++)
    if (sc->pnames[i] && sp_streq(sc->pnames[i], vn)) return 1;
  LocalVar *lv = scope_local(sc, vn);
  return (lv && lv->is_block_param) || dsend_name_mutated(c, vn, sc->idx);
}
static int dsend_writes_local(Compiler *c, int id, int scope, const char *vn) {
  if (c->nscope[id] != scope || !comp_is_local_write(nt_kind(c->nt, id))) return 0;
  const char *wn = nt_str(c->nt, id, "name");
  return wn && sp_streq(wn, vn);
}
/* The expression a send's name is: the name itself, or for a local
   written once in its scope (`msg = "plugin_#{name}_init"; send msg`), the
   value it was written; written more than once with values of one shape
   (dsend_name_same_shape), the first. */
static int dsend_name_source(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  /* (the check beside an expanded hook holds the name the call was given in a local of its own, `__featnK`,
     read last in the parentheses that stand for the name: the source is the source of that name) */
  int at = arg;
  if (nt_kind(nt, at) == NK_ParenthesesNode) {
    int body = nt_ref(nt, at, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    if (n > 0) at = st[n - 1];
  }
  if (nt_kind(nt, at) != NK_LocalVariableReadNode) return arg;
  const char *vn = nt_str(nt, at, "name");
  int held = vn && !strncmp(vn, "__featn", 7);
  if (at != arg && !held) return arg;
  int src = -1, nw = 0, same = 1;
  if (!vn) return arg;
  Scope *sc = comp_scope_of(c, at);
  if (!sc || dsend_external_name(c, sc, vn)) return arg;
  int scope = sc->idx;
  /* Not a program's own local written twice: it can be changed through another name or by a method it is passed to,
     which no write spells; the name local desugar_user_send_others writes (us_name, not its spelling) is read by the send alone */
  int own_name = 1;
  /* the scope's writes of the name, from the (scope, name) index: the
     whole table was scanned for them per send asked about */
  for (int id = comp_lvw_first_sc(c, scope, vn); id >= 0; id = comp_lvw_next_sc(c, id)) {
    if (!dsend_writes_local(c, id, scope, vn)) continue;
    if (nt_int(nt, id, "feat_ck_conv", 0)) continue;
    nw++;
    if (!nt_int(nt, id, "us_name", 0)) own_name = 0;
    if (nt_kind(nt, id) != NK_LocalVariableWriteNode) { same = 0; continue; }
    int v = nt_ref(nt, id, "value");
    if (src < 0) src = v;
    else if (!dsend_name_same_shape(nt, src, v)) same = 0;
  }
  if (src < 0 || !(nw == 1 || (same && own_name))) return arg;
  return held ? dsend_name_source(c, src) : src;
}

/* Which names can the literal ends of a computed name spell? A
   conversion to a Symbol preserves the spelling. A concatenation or
   interpolation can fix either end without fixing the whole name. */
static int dsend_name_fits(const char *name, const char *pre, const char *suf) {
  size_t len = strlen(name), pl = pre ? strlen(pre) : 0, sl = suf ? strlen(suf) : 0;
  return len >= pl + sl && (!pl || !strncmp(name, pre, pl)) && (!sl || !strcmp(name + len - sl, suf));
}
static int dsend_may_spell(Compiler *c, int node, const char *name, int via_copy) {
  const NodeTable *nt = c->nt;
  node = nt_value_unwrap(nt, node);
  while (nt_kind(nt, node) == NK_CallNode) {
    int r = nt_value_unwrap(nt, nt_ref(nt, node, "receiver")), n = 0;
    const char *op = nt_str(nt, node, "name");
    if (r < 0 || !op) return 1;
    if (nt_kind(nt, r) == NK_ArrayNode) {
      if (an_reopen_owner(c, node, CORE_ARRAY) >= 0) return 1;
      const int *el = nt_arr(nt, r, "elements", &n);
      if (sp_streq(op, "first") && n) { node = nt_value_unwrap(nt, el[0]); continue; }
      if (!sp_streq(op, "join")) return 1;
      node = r;
      break;
    }
    if (an_reopen_owner(c, node, CORE_STRING) >= 0 || an_reopen_owner(c, node, CORE_SYMBOL) >= 0) return 1;
    if (sp_streq(op, "to_sym") || sp_streq(op, "intern") || sp_streq(op, "to_s") ||
        sp_streq(op, "dup") || sp_streq(op, "+@")) { node = r; continue; }
    if (nt_kind(nt, r) == NK_StringNode && (sp_streq(op, "downcase") || sp_streq(op, "upcase"))) {
      const char *lit = sym_or_str_literal(nt, r);
      for (const unsigned char *p = (const unsigned char *)lit; *p; p++) if (*p >= 128) return 1;
      /* Match the result of the operation. In particular, upcase
         cannot yield a lowercase method name. */
      int up = sp_streq(op, "upcase");
      for (; *lit; lit++, name++) {
        char ch = *lit;
        if (up && ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (!up && ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ch != *name) return 0;
      }
      return !*name;
    }
    if (!sp_streq(op, "+") && !sp_streq(op, "concat")) return 1;
    const int *av = nt_call_args(nt, node, &n);
    const char *suf = n && nt_kind(nt, av[n - 1]) == NK_StringNode ? sym_or_str_literal(nt, av[n - 1]) : NULL;
    if (nt_kind(nt, r) == NK_StringNode) return dsend_name_fits(name, sym_or_str_literal(nt, r), suf);
    /* Across copies, concat aliases a receiver outside the local
       copy chain, which could mutate later. A user + can return any name. */
    if (via_copy && sp_streq(op, "concat")) return 1;
    return !suf || comp_ntype(c, r) != TY_STRING || dsend_name_fits(name, NULL, suf);
  }
  NodeKind k = nt_kind(nt, node);
  if (nt_is_str_or_sym_kind(k)) return sp_streq(name, sym_or_str_literal(nt, node));
  if (k != NK_ArrayNode && k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) return 1;
  int n = 0;
  const int *parts = nt_arr(nt, node, k == NK_ArrayNode ? "elements" : "parts", &n);
  const char *pre = n && nt_kind(nt, parts[0]) == NK_StringNode ? sym_or_str_literal(nt, parts[0]) : NULL;
  const char *suf = n > 1 && nt_kind(nt, parts[n - 1]) == NK_StringNode ? sym_or_str_literal(nt, parts[n - 1]) : NULL;
  return dsend_name_fits(name, pre, suf);
}

static int dsend_name_read_only(Compiler *c, const int *par, int r) {
  const NodeTable *nt = c->nt;
  int p = par[r];
  if (p < 0) return 0;
  if (nt_kind(nt, p) == NK_LocalVariableWriteNode) return nt_ref(nt, p, "value") == r;
  if (nt_kind(nt, p) != NK_ArgumentsNode) return 0;
  int call = par[p], n = 0;
  const int *av = nt_arr(nt, p, "arguments", &n);
  const char *method = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  return n == 1 && av[0] == r && method && is_send_family(method) &&
         !send_family_user_answers(c, call, nt_ref(nt, call, "receiver"), method);
}

/* Only narrow a multiply assigned name if it stays within simple
   local copies and send-name reads. A call or container could mutate
   any copy. Compute those escapes once for this desugaring pass. */
static ANameHash *dsend_escapes(Compiler *c, int nscopes) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  ANameHash *open = sp_xcalloc((size_t)nscopes, sizeof *open);
  /* A lambda parameter can share the enclosing scope's locals
     without appearing among its method parameters. */
  for (int r = 0, end = nt->count; r < end; r++) {
    NodeKind k = nt_kind(nt, r);
    if (k == NK_LocalVariableReadNode) {
      if (dsend_name_read_only(c, par, r)) continue;
    } else if (k == NK_LocalVariableWriteNode) {
      if (an_value_dropped(c, par, r)) continue;
    } else if (!nt_is_param_kind(k)) continue;
    const char *name = nt_str(nt, r, "name");
    Scope *sc = comp_scope_of(c, r);
    int scope = sc ? sc->idx : -1;
    if (name && scope >= 0 && scope < nscopes) dsend_local_sources(c, scope, name, &open[scope]);
  }
  return open;
}

static int dsend_copy_may_spell(Compiler *c, int source, const char *name, ANameHash **open, int nscopes) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, source) != NK_LocalVariableReadNode) return dsend_may_spell(c, source, name, 0);
  Scope *sc = comp_scope_of(c, source);
  int scope = sc ? sc->idx : -1;
  const char *root = nt_str(nt, source, "name");
  if (!root || scope < 0 || scope >= nscopes) return 1;
  if (!*open) *open = dsend_escapes(c, nscopes);
  ANameHash locals = {0};
  dsend_local_sources(c, scope, root, &locals);
  int known = 0, may = 1;
  for (int i = 0; i < locals.n; i++) {
    const char *vn = locals.key[i];
    if (!scope_local(sc, vn) || anh_has(&(*open)[scope], vn) || dsend_external_name(c, sc, vn)) goto done;
    int writes = 0;
    for (int w = comp_lvw_first_sc(c, scope, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
      if (!dsend_writes_local(c, w, scope, vn)) continue;
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) goto done;
      writes++;
      int v = nt_ref(nt, w, "value");
      if (nt_kind(nt, v) == NK_LocalVariableReadNode) continue;
      if (dsend_may_spell(c, v, name, 1)) goto done;
      known = 1;
    }
    if (!writes) goto done;
  }
  may = !known;
done:
  anh_free(&locals);
  return may;
}

/* The name SOURCE reads from a method (`send(nm, x)`): the body of the one def of that name, where that is a single
   interpolated name; else SOURCE */
static int dsend_method_name_source(Compiler *c, int source) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, source) != NK_CallNode || nt_ref(nt, source, "receiver") >= 0 || nt_ref(nt, source, "arguments") >= 0) return source;
  const char *nm = nt_str(nt, source, "name");
  int s = nm ? an_scopes_named_first(c, nm) : -1, n = 0;
  if (s < 0 || an_scopes_named_next(c, nm, s) >= 0) return source;
  int body = c->scopes[s].body;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  NodeKind k = n == 1 ? nt_kind(nt, st[0]) : NK_NONE;
  return k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode ? st[0] : source;
}

/* Add a builtin only where the class did not supply its own arm. */
static void dsend_add_missing(char ***own, int *n, int *cap, const char *name) {
  for (int j = 0; j < *n; j++) if (sp_streq((*own)[j], name)) return;
  SP_VEC_ENSURE(*own, *cap, *n + 1, 32);
  (*own)[(*n)++] = sp_xstrdup(name);
}

/* The local whose writes a send's name is narrowed by: the name's own, or
   for a local written once from another (`t = s`, as `&s` binds the Symbol
   it is passed), that one's, so the copy holds no more names than s does. */
static int dsend_name_local(Compiler *c, int arg) {
  /* (a parenthesized name's value is its last statement's: `send((log; name))`) */
  for (int hop = 0; hop < 8 && arg >= 0 && nt_kind(c->nt, arg) == NK_ParenthesesNode; hop++) {
    int body = nt_ref(c->nt, arg, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &n) : NULL;
    if (n < 1) break;
    arg = st[n - 1];
  }
  for (int hop = 0; hop < 8; hop++) {
    int src = dsend_name_source(c, arg);
    if (src == arg || nt_kind(c->nt, src) != NK_LocalVariableReadNode) break;
    arg = src;
  }
  return arg;
}

/* The names a value can be when it is a Symbol or String literal, nil, or a
   conditional choosing among them (`re ? :assert_match : :assert_equal`),
   added to `names`. 0 for anything else. */
typedef struct {
  Compiler *c;
  char ***names;
  int *n, *cap;
  ANameHash *seen;
  int ok;
} DsendArms;

/* One value position: a nil (a missing arm too), or a literal naming a
   method the program's literals would offer, adds its name; anything else
   fails the walk. */
static int dsend_name_leaf(const VpLeaf *leaf, void *ud) {
  DsendArms *a = ud;
  const NodeTable *nt = a->c->nt;
  if (leaf->kind == VPK_NIL) return 0;
  if (leaf->kind == VPK_EXPR) {
    NodeKind k = nt_kind(nt, leaf->node);
    if (k == NK_NilNode) return 0;
    if (nt_is_str_or_sym_kind(k)) {
      const char *s = k == NK_SymbolNode ? nt_str(nt, leaf->node, "value") : nt_str(nt, leaf->node, "content");
      /* only a name the program's literals would offer: method-shaped, and
         not a send itself or a Method's wrapper (dsend_candidates) */
      if (s && *s && dsend_method_name_shaped(s) && !bam_wrapper_symbol(nt, leaf->node) && !is_send_family(s)) {
        dsend_add_name(a->names, a->n, a->cap, a->seen, s);
        return 0;
      }
    }
  }
  a->ok = 0;
  return 1;
}
static int dsend_literal_names(Compiler *c, int v, char ***names, int *n, int *cap, ANameHash *seen) {
  DsendArms a = { c, names, n, cap, seen, 1 };
  for_each_value_position(c->nt, v, VPS_ALL, dsend_name_leaf, &a);
  return a.ok;
}

/* The names a send's name can be when it is a local each of whose writes in
   its scope is a plain assignment of literal names (dsend_literal_names):
   `err = re ? :assert_match : :assert_equal; send err, ...` reaches those
   two methods, not every name the program spells. A local that is also a
   parameter there (of the method or of a block), or that any other kind of
   write binds (a multiple assignment, an op-assign, a rescue's `=> e`),
   answers 0, and the send keeps the program's literals as its arms. A
   String literal is frozen here (the parser's frozen-string-literal
   default), so the name a write gives cannot change in place. */
/* Is arg `[...][i]`, an element read of an Array literal of names alone (dsend_local_names)? */
static int dsend_lit_elem_read(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  int recv = arg >= 0 && nt_kind(nt, arg) == NK_CallNode ? nt_ref(nt, arg, "receiver") : -1, an = 0, en = 0;
  if (recv < 0 || nt_kind(nt, recv) != NK_ArrayNode || nt_ref(nt, arg, "block") >= 0 || !nt_str(nt, arg, "name") ||
      !sp_streq(nt_str(nt, arg, "name"), "[]"))
    return 0;
  nt_call_args(nt, arg, &an);
  const int *el = nt_arr(nt, recv, "elements", &en);
  int arr_cls = comp_core_class(c, CORE_ARRAY);
  if (an != 1 || en < 1 || !el || (arr_cls >= 0 && call_target(c, arg, arr_cls, "[]", CT_METHODS, NULL) >= 0)) return 0;
  for (int i = 0; i < en; i++)
    if (!nt_is_str_or_sym_kind(nt_kind(nt, el[i]))) return 0;
  return 1;
}
static int dsend_local_names(Compiler *c, int arg, char ***names, int *n) {
  const NodeTable *nt = c->nt;
  *names = NULL; *n = 0;
  /* (a read of an element of an Array of literal names, `[:max_by, :itself][i]`, holds one of them or nil: that
     Array is made where it is read, and nothing else holds it to change it) */
  if (dsend_lit_elem_read(c, arg)) {
    int en = 0, cap = 0, ok = 1;
    const int *el = nt_arr(nt, nt_ref(nt, arg, "receiver"), "elements", &en);
    ANameHash seen; memset(&seen, 0, sizeof seen);
    for (int i = 0; i < en && ok; i++)
      ok = nt_kind(nt, el[i]) != NK_SplatNode && dsend_literal_names(c, el[i], names, n, &cap, &seen);
    anh_free(&seen);
    if (ok && *n > 0) return 1;
    dsend_free_names(*names, *n); *names = NULL; *n = 0;
    return 0;
  }
  if (nt_kind(nt, arg) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, arg, "name");
  int scope = arg < nt->count ? c->nscope[arg] : -1, nw = 0, nparam = 0, pnode = -1, ok = 1, cap = 0;
  if (!vn || scope < 0) return 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  for (int id = 0; id < nt->count && ok; id++) {
    if (c->nscope[id] != scope || id == arg) continue;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_LocalVariableReadNode) continue;
    const char *wn = key_name(c, id);
    if (!wn || !sp_streq(wn, vn)) continue;
    if (nt_is_param_kind(k)) { nparam++; pnode = id; }
    else if (!comp_is_local_write(k)) continue;
    else if (k != NK_LocalVariableWriteNode) ok = 0;
    else { nw++; ok = dsend_literal_names(c, nt_ref(nt, id, "value"), names, n, &cap, &seen); }
  }
  Scope *sc = comp_scope_of(c, arg);
  for (int k = 0; ok && sc && k < sc->nparams; k++)
    if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) ok = 0;
  if (ok && nparam > 0) {
    /* A block parameter of a literal Array iterator (`%w[a b].each { |m| o.send(m) }`)
       holds only that Array's literal elements when never reassigned in the scope. */
    ok = 0;
    if (nw == 0 && nparam == 1 && pnode >= 0 && nt_kind(nt, pnode) == NK_RequiredParameterNode) {
      int arr_cls = comp_core_class(c, CORE_ARRAY);
      for (int id = comp_kind_first(c, NK_CallNode); id >= 0 && !ok; id = comp_kind_next(c, id)) {
        if (c->nscope[id] != scope) continue;
        const char *cn = nt_str(nt, id, "name");
        int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
        if (!cn || blk < 0 || recv < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_kind(nt, recv) != NK_ArrayNode) continue;
        if (!sp_streq(cn, "each") && !sp_streq(cn, "reverse_each") && !is_map_alias(cn) &&
            !sp_streq(cn, "select") && !sp_streq(cn, "filter") && !sp_streq(cn, "reject") && !sp_streq(cn, "find"))
          continue;
        if (nt_ref(nt, id, "arguments") >= 0) continue;
        if (arr_cls >= 0 && call_target(c, id, arr_cls, cn, CT_METHODS, NULL) >= 0) continue;
        int bp = nt_ref(nt, blk, "parameters");
        int ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
        int rn = 0; const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
        if (rn != 1 || !rq || rq[0] != pnode || nt_ref(nt, ps, "rest") >= 0) continue;
        int en = 0; const int *el = nt_arr(nt, recv, "elements", &en);
        if (en < 1 || !el) continue;
        int all_ok = 1;
        for (int ei = 0; ei < en && all_ok; ei++)
          all_ok = nt_kind(nt, el[ei]) != NK_SplatNode && dsend_literal_names(c, el[ei], names, n, &cap, &seen);
        if (all_ok && *n > 0) { ok = 1; nw = 1; }
      }
    }
  }
  anh_free(&seen);
  if (!ok || nw == 0 || *n == 0) {
    dsend_free_names(*names, *n); *names = NULL; *n = 0;
    return 0;
  }
  return 1;
}

/* Is scope si a method_missing whose name is its first parameter, required (a default is a name no call hands it)
   and never assigned in its body (a bare super hands on what it holds)? */
static int dsend_mm_scope_keeps_name(Compiler *c, int si) {
  const NodeTable *nt = c->nt;
  if (si < 0 || si >= c->nscopes) return 0;
  const Scope *sc = &c->scopes[si];
  if (!an_scope_is_mm(c, sc) || sc->nparams < 1 || sc->def_node < 0 ||
      !sc->pnames[0]) return 0;
  const char *vn = sc->pnames[0];
  int ps = nt_ref(nt, sc->def_node, "parameters"), nr = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &nr) : NULL;
  if (nr < 1 || !req || nt_kind(nt, req[0]) != NK_RequiredParameterNode || !sp_streq(nt_str(nt, req[0], "name"), vn))
    return 0;
  for (int id = comp_lvw_first_sc(c, si, vn); id >= 0; id = comp_lvw_next_sc(c, id)) {
    if (c->nscope[id] != si || nt_is_param_kind(nt_kind(nt, id))) continue;
    const char *wn = key_name(c, id);
    if (wn && sp_streq(wn, vn)) return 0;
  }
  int body = nt_ref(nt, sc->def_node, "body");
  return !subtree_writes_var(c, body, vn, VW_LOCAL) && !an_subtree_param_named(nt, body, vn);
}
/* Is local read arg the name a method_missing is given (dsend_mm_scope_keeps_name)? */
static int dsend_is_mm_name_param(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  if (arg < 0 || nt_kind(nt, arg) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, arg, "name");
  int si = c->nscope[arg];
  return vn && dsend_mm_scope_keeps_name(c, si) && sp_streq(c->scopes[si].pnames[0], vn);
}
static int dsend_recv_mm_classes(Compiler *c, int id, int recv, int *out, int cap, int *guard);
/* May send id, by a computed name, hand a method_missing a name: call it by that name, or miss on an object that has
   one? Not `send("#{name}=", v)` on a self whose class and subclasses have none. (self alone: another receiver's type
   may widen after this is asked) */
static int dsend_computed_reaches_mm(Compiler *c, int id, int name) {
  int recv = nt_ref(c->nt, id, "receiver"), mm, guard;
  return dsend_may_spell(c, name, "method_missing", 0) || nt_kind(c->nt, recv) != NK_SelfNode ||
         dsend_recv_mm_classes(c, id, recv, &mm, 1, &guard) != 0;
}
/* The names a method_missing's name parameter can hold (dsend_is_mm_name_param): those the program's calls of
   method_missing hand it as literals, the missing-method splits' among them. A call handing a method_missing's own
   name on (a forwarding send's arm, an explicit call or super with it) adds none past these. Any other name, or a
   :method_missing a send or a Method may call by, answers 0, and the send keeps the program's literals.
   (not every literal: a method_missing forwarding by public_send to a receiver of no known class took an arm per
   name the program spells, each binding untyped arguments to every method of that name) */
/* The names that reach a method_missing with a block, or may (all). */
typedef struct { int known, all; ANameHash with; } DsendMmBlocks;
/* Is blk, a call's block, the one its method was given (`&blk`, its parameter, never assigned)? */
static int dsend_own_block(Compiler *c, int id, int blk) {
  const NodeTable *nt = c->nt;
  int si = id >= 0 && id < nt->count ? c->nscope[id] : -1;
  if (si < 0 || c->scopes[si].def_node < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  const char *bp = c->scopes[si].blk_param;
  int x = nt_ref(nt, blk, "expression");
  if (!bp || !*bp || nt_kind(nt, x) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, x, "name"), bp)) return 0;
  int body = nt_ref(nt, c->scopes[si].def_node, "body");
  return !subtree_writes_var(c, body, bp, VW_LOCAL) && !an_subtree_param_named(nt, body, bp);
}
/* ...and that method a method_missing that keeps its name? */
static int dsend_mm_own_block(Compiler *c, int id, int blk) {
  return id >= 0 && id < c->nt->count && dsend_mm_scope_keeps_name(c, c->nscope[id]) && dsend_own_block(c, id, blk);
}
static void dsend_mm_note_block(DsendMmBlocks *b, const char *name) {
  if (!anh_has(&b->with, name)) anh_add(&b->with, sp_xstrdup(name));
}
static void dsend_mm_blocks_free(DsendMmBlocks *b) {
  anh_free_owned(&b->with);
  b->known = 0; b->all = 0;
}
/* Can no send get at Symbol sy, a method's name the compiler wrote: the value of a conditional def, where nothing reads
   it (`if x; def method_missing...`), or the name in the NoMethodError its dispatcher raises? */
static int dsend_def_name_idle(Compiler *c, int sy) {
  const NodeTable *nt = c->nt;
  const Scope *sc = comp_scope_of(c, sy);
  if (sc && sc->def_node >= 0 && nt_pass_flag(nt, sc->def_node, NT_PF_DISP_MADE)) return 1;
  const int *par = comp_parent_map(c);
  for (int v = sy, up = -1; v >= 0; v = up) {
    if (an_value_dropped(c, par, v)) return 1;
    int top = an_value_top(c, v);
    up = top >= 0 ? par[top] : -1;
    if (up >= 0 && nt_kind(nt, up) == NK_StatementsNode) up = par[up];
    /* (a class body's value is the class statement's) */
    if (up < 0 || !nt_is_module_body_kind(nt_kind(nt, up))) return 0;
  }
  return 0;
}
/* Is Symbol node sy an argument of a word that only marks the method it names (`private :m`, `ruby2_keywords(:m)`),
   which calls none? */
static int dsend_symbol_declares(Compiler *c, int sy) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int a = par[sy], call = a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1;
  const char *m = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "receiver") < 0 ? nt_str(nt, call, "name") : NULL;
  return m && (visibility_of_name(m) || sp_streq(m, "ruby2_keywords"));
}
/* May an object of class k lack its own method nm where a call of it runs: one that an object may exist before, made
   after method_missing's def ran (mm), or one removed again? The entry over its versions then hands the name to
   method_missing, in a call made after the sends here are lowered. */
static int dsend_mm_name_late(Compiler *c, int k, int mm, const char *nm) {
  if (elab_method_at(c, k, nm, 0, elab_point_of(c, c->scopes[mm].def_node), NULL) != ELAB_YES && !elab_instance_has(c, k, nm)) return 1;
  ElabVersion vs[16];
  int nv = elab_history_versions(c, k, 0, nm, vs, 16);
  for (int i = 0; i < nv; i++) if (vs[i].v->kind == LR_REMOVE || vs[i].v->kind == LR_UNDEF) return 1;
  return nv < 0;
}
/* Add nm, which a call may come to hand on, with the block one comes with */
static void dsend_mm_add_late(Compiler *c, const char *nm, char ***names, int *n, int *cap, ANameHash *seen, DsendMmBlocks *blocks) {
  dsend_add_name(names, n, cap, seen, nm);
  for (int id = blocks ? an_calls_named_first(c, nm) : -1; id >= 0; id = an_calls_named_next(id))
    if (nt_ref(c->nt, id, "block") >= 0) { dsend_mm_note_block(blocks, nm); break; }
}
/* The methods dsend_mm_late_names asks about, in the order it adds them */
static struct DsnLate *dsend_mm_late_build(Compiler *c, int *n) {
  /* the methods of each class with a hook, in one walk of the scopes: head by class, next by scope, in program order */
  int nk = c->nclasses, any = 0, cap = 0;
  struct DsnLate *l = NULL;
  int *hook = sp_xmalloc(sizeof(int) * (size_t)(nk + 1)), *head = sp_xmalloc(sizeof(int) * (size_t)(nk + 1));
  *n = 0;
  for (int k = 0; k < nk; k++) {
    hook[k] = comp_class_is_module(c, &c->classes[k]) ? -1 : cplan_mm_owner(c, -1, k, 0).hook;
    if (hook[k] >= 0 && c->scopes[hook[k]].def_node < 0) hook[k] = -1;
    head[k] = -1;
    any |= hook[k] >= 0;
  }
  int *next = any ? sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1)) : NULL;
  for (int s = any ? c->nscopes - 1 : -1; s >= 0; s--) {
    const Scope *sc = &c->scopes[s];
    if (sc->class_id < 0 || sc->class_id >= nk || hook[sc->class_id] < 0 || !sc->name || sc->is_cmethod || sc->def_node < 0) continue;
    next[s] = head[sc->class_id];
    head[sc->class_id] = s;
  }
  for (int k = 0; k < nk; k++)
    for (int s = head[k]; s >= 0; s = next[s]) {
      const char *nm = c->scopes[s].name;
      if (is_method_missing_name(nm) || !dsend_method_name_shaped(nm)) continue;
      SP_VEC_ENSURE(l, cap, *n + 1, 64);
      l[(*n)++] = (struct DsnLate){ nm, k, hook[k], -1 };
    }
  /* (one a class above has, which the class with the hook may undefine) */
  for (int s = 0; any && s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    const char *nm = sc->name;
    if (!nm || sc->is_cmethod || sc->class_id < 0 || sc->class_id >= nk || sc->def_node < 0 || is_method_missing_name(nm) ||
        !elab_name_has_undef(c, nm) || !dsend_method_name_shaped(nm)) continue;
    for (int k = 0; k < nk; k++)
      if (hook[k] >= 0 && is_descendant(c, k, sc->class_id)) {
        SP_VEC_ENSURE(l, cap, *n + 1, 64);
        l[(*n)++] = (struct DsnLate){ nm, k, hook[k], 1 };
        break;
      }
  }
  free(hook); free(head); free(next);
  return l;
}
/* ...the memo's while the pass runs, as each forwarding send asks for them; else the asker's own, which it frees */
static struct DsnLate *dsend_mm_late(Compiler *c, int *n, int *owned) {
  *owned = !c->dsn.on;
  if (*owned) return dsend_mm_late_build(c, n);
  dsn_memo_sync(c);
  ElabStamp st = elab_stamp(c);
  unsigned long hgen = elab_hgen(c);   /* (not the record's version, which every send lowered moves) */
  unsigned shape = comp_class_shape_gen();
  if (!c->dsn.mml_built || c->dsn.mml_hgen != hgen || c->dsn.mml_nhist != st.nhist || c->dsn.mml_recorded != st.recorded ||
      c->dsn.mml_edit != c->scope_edit_gen || c->dsn.mml_name != c->scope_name_gen || c->dsn.mml_shape != shape) {
    free(c->dsn.mml);
    c->dsn.mml = dsend_mm_late_build(c, &c->dsn.nmml);
    c->dsn.mml_built = 1;
    c->dsn.mml_hgen = hgen; c->dsn.mml_nhist = st.nhist; c->dsn.mml_recorded = st.recorded;
    c->dsn.mml_edit = c->scope_edit_gen; c->dsn.mml_name = c->scope_name_gen; c->dsn.mml_shape = shape;
  }
  *n = c->dsn.nmml;
  return c->dsn.mml;
}
static void dsend_mm_late_names(Compiler *c, char ***names, int *n, int *cap, ANameHash *seen, DsendMmBlocks *blocks) {
  int nl, owned;
  struct DsnLate *l = dsend_mm_late(c, &nl, &owned);
  for (int i = 0; i < nl; i++) {
    if (an_calls_named_first(c, l[i].nm) < 0) continue;
    if (l[i].late < 0) l[i].late = dsend_mm_name_late(c, l[i].cls, l[i].hook, l[i].nm);
    if (l[i].late) dsend_mm_add_late(c, l[i].nm, names, n, cap, seen, blocks);
  }
  if (owned) free(l);
}
/* The names the program's captures `x.method(:name)` may hand the method_missing of class k (-1 for any class's): its
   Method calls method_missing by a wrapper made after the sends are lowered. Not a name k has a method of, nor a
   receiver that is no k. With a block, which the Method's call may be given. */
static void dsend_mm_captured_names(Compiler *c, int k, char ***names, int *n, int *cap, ANameHash *seen, DsendMmBlocks *blocks) {
  static const char *const by[] = { "method", "public_method" };
  const NodeTable *nt = c->nt;
  for (int q = 0; q < 2; q++)
    for (int id = an_calls_named_first(c, by[q]); id >= 0; id = an_calls_named_next(id)) {
      int an = 0, recv = nt_ref(nt, id, "receiver"); const int *av = nt_call_args(nt, id, &an);
      if (an != 1 || !nt_is_str_or_sym_kind(nt_kind(nt, av[0]))) continue;
      const char *v = nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_SymbolNode ? "value" : "content");
      if (!v || !dsend_method_name_shaped(v)) continue;
      if (k >= 0) {
        int may = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
        for (int d = 0; d < c->nclasses && !may; d++) may = (d == k || is_descendant(c, d, k)) && !cls_fact_excludes(c, recv, d);
        if (!may || call_target(c, id, k, v, CT_CAPTURE, NULL) >= 0) continue;
      }
      dsend_add_name(names, n, cap, seen, v);
      if (blocks) dsend_mm_note_block(blocks, v);
    }
}
/* (blocks: which of them come with a block. A name handed on comes with the block it came with, where the call hands
   on its method_missing's own) */
static int dsend_mm_param_names(Compiler *c, int arg, char ***names, int *n, DsendMmBlocks *blocks) {
  const NodeTable *nt = c->nt;
  *names = NULL; *n = 0;
  if (!dsend_is_mm_name_param(c, arg) || c->scopes[c->nscope[arg]].is_cmethod) return 0;
  int ok = 1, cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  NT_FOREACH_KIND(nt, NK_SymbolNode, sy) {
    const char *v = nt_str(nt, sy, "value");
    if (v && sp_streq(v, "method_missing") && !dsend_def_name_idle(c, sy) && !dsend_symbol_declares(c, sy)) { ok = 0; break; }
  }
  NT_FOREACH_KIND(nt, NK_StringNode, st) {
    if (!ok) break;
    const char *v = nt_str(nt, st, "content");
    if (v && sp_streq(v, "method_missing")) ok = 0;
  }
  /* A send or a Method by a name the program computes (`method("method_" + "missing")`) may call method_missing,
     through an arm made after this send is lowered; one by a name it does not compute holds a literal, which is
     ":method_missing" only where the scan above found one */
  for (int id = comp_kind_first(c, NK_CallNode); ok && id >= 0; id = comp_kind_next(c, id)) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !(is_send_family(cn) || sp_streq(cn, "method") || sp_streq(cn, "public_method") ||
                 sp_streq(cn, "instance_method"))) continue;
    /* (the names a send's arms leave to its default for a class that misses them, dsend_miss_defer) */
    for (int g = 0; g < DSEND_MISS_MAX; g++)
      for (const char *p = nt_str(nt, id, dsend_miss_names_key[g]); p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char *v = sp_xmalloc(len + 1);
        memcpy(v, p, len); v[len] = 0;
        if (len && dsend_method_name_shaped(v)) {
          dsend_add_name(names, n, &cap, &seen, v);
          if (nt_ref(nt, id, "block") >= 0) dsend_mm_note_block(blocks, v);
        }
        free(v);
        p = e ? e + 1 : NULL;
      }
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av || nt_is_str_or_sym_kind(nt_kind(nt, av[0]))) continue;
    /* (its own name first: whether that is computed asks the method's callers) */
    if (!dsend_is_mm_name_param(c, dsend_name_local(c, av[0])) && an_send_name_is_computed(c, av[0]) &&
        dsend_computed_reaches_mm(c, id, av[0])) ok = 0;
  }
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, fs) {
    if (!ok) break;
    const Scope *ss = comp_scope_of(c, fs);
    if (an_scope_is_mm(c, ss) && !dsend_mm_scope_keeps_name(c, c->nscope[fs]) && !an_scope_dispatches_mm(c, ss)) ok = 0;
    if (nt_ref(nt, fs, "block") >= 0) blocks->all = 1;
  }
  for (int id = an_calls_named_first(c, "method_missing"); ok && id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_METHOD_MISSING)) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av) { ok = 0; break; }
    int x = av[0], blk = nt_ref(nt, id, "block");
    NodeKind xk = nt_kind(nt, x);
    if (xk == NK_SymbolNode || xk == NK_StringNode) {
      const char *v = xk == NK_SymbolNode ? nt_str(nt, x, "value") : nt_str(nt, x, "content");
      if (v && *v && dsend_method_name_shaped(v)) {
        dsend_add_name(names, n, &cap, &seen, v);
        if (blk >= 0) dsend_mm_note_block(blocks, v);
      }
      continue;
    }
    if (blk >= 0 && !dsend_mm_own_block(c, id, blk)) blocks->all = 1;
    if (nt_pass_flag(nt, id, NT_PF_DSEND_MM) && xk == NK_CallNode) x = nt_ref(nt, x, "receiver");
    if (!dsend_is_mm_name_param(c, dsend_name_local(c, x))) ok = 0;
  }
  NT_FOREACH_KIND(nt, NK_SuperNode, su) {
    if (!ok) break;
    const Scope *ss = comp_scope_of(c, su);
    if (!an_scope_is_mm(c, ss)) continue;
    int an = 0; const int *av = nt_call_args(nt, su, &an);
    if (an < 1 || !av) continue;
    NodeKind xk = nt_kind(nt, av[0]);
    int blk = nt_ref(nt, su, "block");
    if (blk >= 0 && xk != NK_SymbolNode && !dsend_mm_own_block(c, su, blk)) blocks->all = 1;
    /* (a super that writes no block hands on the method's own) */
    if (xk == NK_SymbolNode) { const char *v = nt_str(nt, av[0], "value"); if (v && dsend_method_name_shaped(v)) { dsend_add_name(names, n, &cap, &seen, v); dsend_mm_note_block(blocks, v); } }
    else if (!dsend_is_mm_name_param(c, dsend_name_local(c, av[0])) && !an_scope_dispatches_mm(c, ss)) ok = 0;
  }
  if (ok) dsend_mm_late_names(c, names, n, &cap, &seen, blocks);
  /* (with no other name known, the program's literals are the names, a capture's among them) */
  int k = c->scopes[c->nscope[arg]].class_id;
  if (ok && *n) dsend_mm_captured_names(c, k >= 0 && comp_class_is_module(c, &c->classes[k]) ? -1 : k, names, n, &cap, &seen, blocks);
  anh_free(&seen);
  if (!ok || *n == 0) {
    dsend_free_names(*names, *n); *names = NULL; *n = 0;
    return 0;
  }
  return 1;
}

/* The names a method_missing is handed as literals, whatever else may reach it: by the calls the missing-method splits
   made (`list.map`, list a delegator), and those a send leaves to its default. Where a computed name reaches it too,
   dsend_mm_param_names answers none, and the forwarding send must still have an arm of each of these. */
static void dsend_mm_literal_names(Compiler *c, char ***names, int *n) {
  const NodeTable *nt = c->nt;
  int cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  *names = NULL; *n = 0;
  for (int id = an_calls_named_first(c, "method_missing"); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_METHOD_MISSING)) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || !av) continue;
    NodeKind xk = nt_kind(nt, av[0]);
    const char *v = xk == NK_SymbolNode ? nt_str(nt, av[0], "value") : xk == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (v && *v && dsend_method_name_shaped(v)) dsend_add_name(names, n, &cap, &seen, v);
  }
  for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
    if (!is_send_family(nt_str(nt, id, "name"))) continue;
    for (int g = 0; g < DSEND_MISS_MAX; g++)
      for (const char *q = nt_str(nt, id, dsend_miss_names_key[g]); q && *q; ) {
        const char *e = strchr(q, '\n');
        size_t len = e ? (size_t)(e - q) : strlen(q);
        char *v = sp_xmalloc(len + 1);
        memcpy(v, q, len); v[len] = 0;
        if (len && dsend_method_name_shaped(v)) dsend_add_name(names, n, &cap, &seen, v);
        free(v);
        q = e ? e + 1 : NULL;
      }
  }
  dsend_mm_late_names(c, names, n, &cap, &seen, NULL);
  anh_free(&seen);
}

/* The class a Class-valued send receiver names: `self` in a class method,
   or a constant naming one of the program's classes. -1 when unknown. */
/* Does a class below cls (not cls itself) define class method nm? */
static int dsend_subclass_cmethod(Compiler *c, int id, int cls, const char *nm) {
  for (int d = 0; d < c->nclasses; d++)
    if (d != cls && is_descendant(c, d, cls) && call_target(c, id, d, nm, CT_CMETHOD, NULL) >= 0) return 1;
  return 0;
}
/* The modules whose instance methods may take self as their extender: each
   `extend` of one stands in a module body (`module I18n; extend Base`), and no
   body that extends it calls a method of it, which would be a macro run as the
   body is. Held by class, so an alias names its module. Asked once for the
   tree */
static void dsx_off(Compiler *c, int call) {
  AnDesugarCaches *ad = ad_caches(c);
  int ac = 0; const int *av = nt_call_args(c->nt, call, &ac);
  for (int i = 0; i < ac; i++) {
    int k = const_node_class_index(c, av[i]);
    if (k >= 0 && k < ad->dsx.n) ad->dsx.off[k] = 1;
  }
}
static int dsend_module_extends_modules(Compiler *c, int mod_node) {
  const NodeTable *nt = c->nt;
  AnDesugarCaches *ad = ad_caches(c);
  if (ad->dsx.nt != nt || ad->dsx.count != nt->count || ad->dsx.ver != nt->version || ad->dsx.n != c->nclasses) {
    free(ad->dsx.held); free(ad->dsx.off);
    ad->dsx.n = c->nclasses;
    ad->dsx.held = sp_xcalloc((size_t)ad->dsx.n + 1, 1);
    ad->dsx.off = sp_xcalloc((size_t)ad->dsx.n + 1, 1);
    unsigned char *body_extend = sp_xcalloc((size_t)nt->count + 1, 1);   /* (the extends found as a module body's statement) */
    ANameIndex called = { 0 };   /* a name a body calls, with a module it extends */
    NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
      int body = nt_ref(nt, m, "body"), n = 0, took[8], nt_took = 0;
      const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
      for (int i = 0; i < n; i++) {
        if (nt_kind(nt, st[i]) != NK_CallNode || !sp_streq(nt_str(nt, st[i], "name"), "extend")) continue;
        int r = nt_ref(nt, st[i], "receiver"), ac = 0;
        if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) continue;
        body_extend[st[i]] = 1;
        const int *av = nt_call_args(nt, st[i], &ac);
        for (int a = 0; a < ac; a++) {
          int self = nt_kind(nt, av[a]) == NK_SelfNode;
          int k = self ? comp_class_of_def(c, m) : const_node_class_index(c, av[a]);
          if (k < 0 || k >= ad->dsx.n) continue;
          ad->dsx.held[k] = 1;
          if (self) continue;
          if (nt_took < 8) took[nt_took++] = k;
          else ad->dsx.off[k] = 1;   /* (past what one body records: as master) */
        }
      }
      for (int i = 0; nt_took && i < n; i++) {
        if (nt_kind(nt, st[i]) != NK_CallNode || sp_streq(nt_str(nt, st[i], "name"), "extend")) continue;
        int r = nt_ref(nt, st[i], "receiver");
        if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) continue;
        for (int t = 0; t < nt_took; t++) ani_add(&called, nt_str(nt, st[i], "name"), took[t]);
      }
    }
    /* a module defining what a body that extends it calls serves it as a macro */
    ani_sort(&called);
    if (called.n)
      NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
        int k = comp_class_of_def(c, m), body = nt_ref(nt, m, "body"), n = 0;
        if (k < 0 || k >= ad->dsx.n || !ad->dsx.held[k] || body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
        const int *st = nt_arr(nt, body, "body", &n);
        for (int i = 0; i < n; i++) {
          const char *dn = nt_kind(nt, st[i]) == NK_DefNode ? nt_str(nt, st[i], "name") : NULL;
          for (int e = dn ? ani_first(&called, dn) : called.n; e < called.n && sp_streq(called.e[e].name, dn); e++)
            if (called.e[e].v == k) ad->dsx.off[k] = 1;
        }
      }
    ani_free(&called);
    /* an extend anywhere else gives the module to a class or an object */
    for (int id = an_calls_named_first(c, "extend"); id >= 0; id = an_calls_named_next(id))
      if (!body_extend[id]) dsx_off(c, id);
    for (int q = 0; send_family_names[q]; q++)
      for (int id = an_calls_named_first(c, send_family_names[q]); id >= 0; id = an_calls_named_next(id)) {
        int ac = 0; const int *av = nt_call_args(nt, id, &ac);
        if (ac > 1 && nt_kind(nt, av[0]) == NK_SymbolNode && sp_streq(nt_str(nt, av[0], "value"), "extend")) dsx_off(c, id);
      }
    free(body_extend);
    ad->dsx.nt = nt; ad->dsx.count = nt->count; ad->dsx.ver = nt->version;
  }
  int k = comp_class_of_def(c, mod_node);
  return k >= 0 && k < ad->dsx.n && ad->dsx.held[k] && !ad->dsx.off[k];
}
/* Is self the class at `send`: in a `def self.` method, a `def` written in a `class << self` body, or a
   module's instance method that only modules extend, as one of them holds it. A method of `class Module`
   that a class takes on is none: self there is whichever class calls it */
static int dsend_in_cmethod(Compiler *c, int send) {
  const Scope *s = comp_scope_of(c, send);
  if (an_in_def_self(c, send)) return 1;
  if (!s || !s->is_cmethod || s->is_module_function || s->class_id < 0 || s->def_node < 0 ||
      nt_kind(c->nt, s->def_node) != NK_DefNode || nt_ref(c->nt, s->def_node, "receiver") >= 0) return 0;
  const int *par = comp_parent_map(c);
  for (int p = par[s->def_node]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(c->nt, p);
    if (k == NK_SingletonClassNode) {
      int e = nt_ref(c->nt, p, "expression");
      return e >= 0 && nt_kind(c->nt, e) == NK_SelfNode;
    }
    if (k == NK_ModuleNode)
      return !is_builtin_reopen(c->classes[s->class_id].name) && dsend_module_extends_modules(c, p);
    if (k == NK_ClassNode || k == NK_DefNode) return 0;
  }
  return 0;
}
static int dsend_class_recv(Compiler *c, int send, int recv) {
  const NodeTable *nt = c->nt;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_SelfNode && dsend_in_cmethod(c, send)) return comp_scope_of(c, send)->class_id;
  /* (self in a class or module body is that class, as a constant naming it is) */
  if (rk == NK_SelfNode) return class_body_self_ci(c, recv);
  /* `self.class` in an instance method is its class or a subclass, whose
     class methods dsend_class_names gathers; a module's is its includer's */
  if (rk == NK_CallNode && nt_name_is(nt, recv, SYM_CLASS) && nt_ref(nt, recv, "arguments") < 0 &&
      nt_ref(nt, recv, "block") < 0) {
    int sr = nt_ref(nt, recv, "receiver");
    const Scope *sc = comp_scope_of(c, send);
    /* (nor where the program defines `class`, which may answer another
       class, nor in a block an instance_eval or instance_exec may run on
       another object) */
    if ((sr < 0 || nt_kind(nt, sr) == NK_SelfNode) && sc && !sc->is_cmethod && sc->class_id >= 0 &&
        !an_user_defines_method(c, "class") && ie_class_of(c, recv) == -1 &&
        (sr < 0 || (!nt_int(nt, sr, "ie_rself", 0) && ie_class_of(c, sr) == -1)) &&
        sc->class_id < c->nclasses && !comp_class_is_module(c, &c->classes[sc->class_id]))
      return sc->class_id;
  }
  if (nt_is_const_ref_kind(rk)) {
    const char *cn = nt_str(nt, recv, "name");
    return cn ? const_node_class_index(c, recv) : -1;
  }
  return -1;
}

/* Might a computed name hold a Kernel function's name that no arm takes: a Symbol or String literal in the
   expression it comes from (`w = [:puts].first`) that a Kernel row answers and none of the arms is? The dispatch's
   default would raise for it where CRuby runs the function. */
static int dsend_kernel_unarmed(Compiler *c, int node, char **arms, int narms, int argc, int blk) {
  const NodeTable *nt = c->nt;
  NodeKind k = node >= 0 ? nt_kind(nt, node) : NK_NONE;
  const char *s = k == NK_SymbolNode ? nt_str(nt, node, "value") : k == NK_StringNode ? nt_str(nt, node, "content") : NULL;
  if (s && (bop_kernel_answers(s, argc, blk) || kernel_private_method(s) || is_kernel_module_function(s))) {
    int armed = 0;
    for (int j = 0; j < narms && !armed; j++) armed = sp_streq(arms[j], s);
    if (!armed) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, node); node >= 0 && nt_child_next(nt, &it, &ch);)
    if (dsend_kernel_unarmed(c, ch, arms, narms, argc, blk)) return 1;
  return 0;
}

/* The class methods `cls` answers: its own and inherited `def self.m`s.
   `self` in a class method may be a subclass, so every descendant's count
   too (a base's `send("#{x}_hook")` reaching a hook only a subclass has).
   Then what the class reaches as an object through Object, which every
   class does (a blank slate's class too): a top-level def, a reopened
   Object's or Kernel's method (dsend_add_every_object_names). */
/* Is name a `class << self` attr_accessor's reader or writer on cls's chain (sg_readers, sg_writers), which no
   class method's scope holds? */
static int dsend_sg_accessor(Compiler *c, int cls, const char *name) {
  char scratch[256];
  size_t ln = name ? strlen(name) : 0;
  const char *wb = ln > 1 && name[ln - 1] == '=' ? setter_base_of(name, scratch, sizeof scratch) : NULL;
  for (int k = cls; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    ClassInfo *ki = &c->classes[k];
    if (wb ? comp_is_sg_writer(ki, wb) : comp_is_sg_reader(ki, name)) return 1;
  }
  return 0;
}
static int dsend_class_names(Compiler *c, int cls, char ***out) {
  char **names = NULL; int n = 0, cap = 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  /* A captured record constructor has a singleton name but no method
     scope. Its guarded arm decides which definition is live at the send. */
  const ClassInfo *owner = &c->classes[cls];
  for (int i = 0; i < owner->naliases; i++) {
    const char *nm = owner->alias_new[i];
    if (cplan_record_index_alias_node(c, cls, nm) >= 0)
      dsend_add_name(&names, &n, &cap, &seen, nm);
  }
  for (int d = 0; d < c->nclasses; d++) {
    if (d != cls && !is_descendant(c, d, cls)) continue;
    for (int s = 0; s < c->nscopes; s++) {
      const Scope *sc = &c->scopes[s];
      if (!sc->name || !sc->is_cmethod || sc->class_id < 0) continue;
      if (call_target(c, -1, d, sc->name, CT_CMETHOD | CT_SHARED, NULL) >= 0) dsend_add_name(&names, &n, &cap, &seen, sc->name);   /* (a survey of the class side's names: no call's point) */
    }
    /* (and a singleton alias's name, `class << self; alias b a; end`, of the class or an ancestor: no scope
       of that name is made; so is a `class << self` attr_accessor's reader and writer, sg_readers and
       sg_writers) */
    for (int k = d; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
      const ClassInfo *ki = &c->classes[k];
      for (int a = 0; a < ki->nsg_readers; a++) dsend_add_name(&names, &n, &cap, &seen, ki->sg_readers[a]);
      for (int a = 0; a < ki->nsg_writers; a++) {
        char wn[256];
        snprintf(wn, sizeof wn, "%s=", ki->sg_writers[a]);
        dsend_add_name(&names, &n, &cap, &seen, wn);
      }
      for (int a = 0; a < ki->naliases; a++)
        if (ki->alias_sg && ki->alias_sg[a] && ki->alias_new[a] &&
            call_target(c, -1, d, ki->alias_new[a], CT_CMETHOD | CT_SHARED, NULL) >= 0)
          dsend_add_name(&names, &n, &cap, &seen, ki->alias_new[a]);
    }
  }
  int nin = 0, owned, n0 = n;
  char **in = dsn_inames(c, &nin, &owned);
  dsend_add_every_object_names(c, -1, in, nin, &names, &n, &cap, &seen);
  if (owned) dsend_free_names(in, nin);
  anh_free(&seen);
  /* (not a method the compiler made for itself, the enumerator's `__enumw_map` or a builtin's per-site copy, which
     no Ruby name reaches) */
  int w = n0;
  for (int k = n0; k < n; k++)
    if (name_is_synth_method(c, names[k]) || comp_name_is_shadow_copy(c, names[k], SHADOW_PREP)) free(names[k]);
    else names[w++] = names[k];
  n = w;
  *out = names;
  return n;
}

/* May a send of the name node `source` to a class with no class method of its own take Class's methods as its
   arms? Not for an interpolated name (`"attr_#{kind}"`), nor where the program spells a method that changes a
   class, which the arms do not run: the send stays refused. */
static int dsend_bare_class_sends(Compiler *c, int source) {
  static const char *const changes[] = { "attr", "attr_reader", "attr_writer", "attr_accessor", "define_method",
    "alias_method", "remove_method", "undef_method", "include", "extend", "prepend", NULL };
  NodeKind k = source >= 0 ? nt_kind(c->nt, source) : NK_NONE;
  if (k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode) return 0;
  for (int i = 0; changes[i]; i++) if (anh_has(&c->dsn.lits, changes[i])) return 0;
  return 1;
}

/* (the names one ask has gone through, each with what it found: a name reached by more than one alias is asked
   once, and one being asked, or past the list's room, is not excluded) */
typedef struct DsendAritySeen { const char *name[24]; signed char res[24]; int n, inst; } DsendAritySeen;   /* inst: on an instance, which reaches no class method */
static int dsend_arity_excludes_in(Compiler *c, const char *name, int argc, DsendAritySeen *seen);
static int dsend_arity_excludes_at(Compiler *c, const char *name, int argc, DsendAritySeen *seen) {
  for (int i = 0; i < seen->n; i++) if (sp_streq(seen->name[i], name)) return seen->res[i];
  if (seen->n >= 24) return 0;
  int slot = seen->n++;
  seen->name[slot] = name; seen->res[slot] = 0;
  int r = dsend_arity_excludes_in(c, name, argc, seen);
  seen->res[slot] = (signed char)r;
  return r;
}
/* Does every definition of `name` in the program refuse `argc` positional
   arguments? A name the program does not define (a builtin's) is never
   excluded; an attr reader takes none, an attr writer exactly one; an alias
   takes what the method it names takes. */
/* The scopes of the name come off the scopes-by-name index (every named
   scope from 1 up; scope 0 is asked by itself): asked per candidate name of
   every send site, each ask compared the name with every scope of the
   program, 118,000 on a Rails application, a fifth of the pass. */
static int dsend_arity_excludes_in(Compiler *c, const char *name, int argc, DsendAritySeen *seen) {
  int defined = 0;
  for (int s = c->nscopes > 0 ? 0 : -1; s >= 0;
       s = s == 0 ? an_scopes_named_first(c, name) : an_scopes_named_next(c, name, s)) {
    Scope *sc = &c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, name)) continue;
    defined = 1;
    if (seen->inst && sc->is_cmethod) continue;
    if (argc >= sc->nrequired && (sc->rest_idx >= 0 || argc <= sc->nparams)) return 0;
  }
  const char *wbase = NULL;
  int is_w = (wbase = setter_base(name)) != NULL;
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    if (comp_is_reader(cl, name)) { defined = 1; if (argc == 0) return 0; }
    if (is_w && comp_is_writer(cl, wbase)) { defined = 1; if (argc == 1) return 0; }
    /* (an alias of a method of another name: the method's own counts; one the program does not define, a
       builtin's, is never excluded) */
    for (int i = 0; i < cl->naliases; i++) {
      if (!cl->alias_new[i] || !cl->alias_old[i] || !sp_streq(cl->alias_new[i], name)) continue;
      if (sp_streq(cl->alias_old[i], name)) continue;
      defined = 1;
      /* (one that took a builtin's method, alias_builtin, takes what the builtin does, whatever another class
         defines under the name) */
      if (cl->alias_builtin[i] || !dsend_arity_excludes_at(c, cl->alias_old[i], argc, seen)) return 0;
    }
  }
  return defined;
}
static int dsend_defined_arity_excludes(Compiler *c, const char *name, int argc) {
  DsendAritySeen seen = { .n = 0 };
  return dsend_arity_excludes_at(c, name, argc, &seen);
}
/* ...and for a send on self, past the class methods of the name where self is an instance: in an instance method of a
   class of the program's, or of a module nothing extends */
static int dsend_self_arity_excludes(Compiler *c, int id, int recv, const char *name, int argc, int any_side) {
  DsendAritySeen seen = {0};
  const Scope *sc = comp_scope_of(c, id);
  int k = sc ? sc->class_id : -1;
  if (!any_side && recv >= 0 && nt_kind(c->nt, recv) == NK_SelfNode && k >= 0 && k < c->nclasses && !sc->is_cmethod && !sc->is_module_function &&
      ie_class_of(c, id) == -1 && !is_builtin_class_name(c->classes[k].name) && !is_builtin_module_name(c->classes[k].name))
    seen.inst = !comp_class_is_module(c, &c->classes[k]) || !cr_module_extended(c, k, 0);
  return dsend_arity_excludes_at(c, name, argc, &seen);
}

/* The copy of each builtin (or own Enumerable) method that a call a pass
   writes after desugar_builtins takes, made there: one per name, shared by
   every such call, -1 where none was made */
int *g_enum_send_copy = NULL;
int g_enum_send_copy_n = 0;
/* ...and the one a sent `index` takes where it is given a block alone: find_index's, whose walk raises with index */
int g_enum_send_index = -1;

/* Is the call given a block and no argument, or a splat that may hand it none? find_index's definition answers an
   Array#index called so. */
int enum_block_alone(const NodeTable *nt, int call) {
  if (nt_ref(nt, call, "block") < 0 || nt_ref(nt, call, "receiver") < 0) return 0;
  int ac; const int *av = nt_call_args(nt, call, &ac);
  return ac == 0 || (ac == 1 && nt_kind(nt, av[0]) == NK_SplatNode);
}

/* A call written after desugar_builtins -- a dynamic send's arm, a Symbol's
   to_proc made into its call -- of a builtin Enumerable method's name, or
   of one a reopening of Enumerable adds, takes that name's shared copy, as
   a written call takes its site's (desugar_builtin_enum_calls rewrites it
   onto the copy once the receiver's type says the builtin serves it). */
void enum_send_copy_take(NodeTable *nt, int call) {
  if (nt_int(nt, call, "enum_copy", -1) >= 0) return;
  if (g_enum_send_index >= 0 && nt_name_is(nt, call, SYM_INDEX) && enum_block_alone(nt, call)) {
    nt_node_set_int(nt, call, "enum_copy", g_enum_send_index);
    return;
  }
  const char *nm = nt_str(nt, call, "name");
  int bi = builtin_enum_name_index(nm);
  /* collect_concat is flat_map under another name, and detect find
     (LR_ENUM_NAME's rows): the call takes the copy of the name the
     definition has, under that name, as desugar_builtins renames a written
     one; a class with its own method of the alias keeps it, answered by
     the name the call was written with (desugar_builtin_enum_calls); a
     class method keeps the call as written, and a top-level one a call
     it can reach */
  const LowerRow *alias = bi < 0 && nm ? lower_row_named(LR_ENUM_NAME, nm) : NULL;
  if (alias && !program_defines_name_off_class(nt, nt->count, nm, nt_ref(nt, call, "receiver")))
    bi = builtin_enum_name_index(alias->target);
  else alias = NULL;
  if (bi < 0 || bi >= g_enum_send_copy_n || g_enum_send_copy[bi] < 0) return;
  if (alias) {
    nt_node_set_str(nt, call, "orig_name", nm);
    nt_node_set_str(nt, call, "name", alias->target);
  }
  nt_node_set_int(nt, call, "enum_copy", g_enum_send_copy[bi]);
}

/* The blockless call of a bound Method's wrapper, for a name only a reopening of Enumerable has: the shared copy as
   the block lane takes it, the builtin having no blockless lane of its own to keep */
void enum_send_copy_take_own(NodeTable *nt, int call) {
  if (nt_int(nt, call, "enum_copy", -1) >= 0) return;
  int bi = builtin_enum_name_index(nt_str(nt, call, "name"));
  if (bi < 0 || bi >= g_enum_send_copy_n || g_enum_send_copy[bi] < 0) return;
  if (!nt_pass_flag(nt, g_enum_send_copy[bi], NT_PF_ENUM_OWN_DEF)) return;
  enum_send_copy_take(nt, call);
}

/* The send id, whose dn arms are these, is lowered again: they are put by for it to take, but not nm's own (made
   with no block where the name now comes with one) nor a method_missing's */
void dsend_arms_again(NodeTable *nt, int id, const int *arms, int dn, const char *nm) {
  int *keep = sp_xmalloc(sizeof(int) * (size_t)dn), nk = 0;
  for (int i = 0; i < dn; i++) {
    const char *an = nt_str(nt, arms[i], "dyn_name");
    if (nt_pass_flag(nt, arms[i], NT_PF_DSEND_MM) || (nm && an && sp_streq(an, nm))) continue;
    keep[nk++] = arms[i];
  }
  nt_node_set_arr(nt, id, "dyn_send_old_arms", keep, nk);
  free(keep);
  nt_node_set_arr(nt, id, "dyn_send_arms", NULL, 0);
  nt_pass_flag_clear(nt, id, NT_PF_DYN_SEND_COMPLETE);
}
/* What dsend_called_unseen asks of the whole program, read once a pass: the names a literal or a super hands on, and
   the sends and Methods by a name that is no literal. */
static void dsn_unseen_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  anh_free(&c->dsn.handed); memset(&c->dsn.handed, 0, sizeof c->dsn.handed);
  c->dsn.nby_name = 0;
  c->dsn.foreign = (g_ext_classes && *g_ext_classes) || c->n_cext_extensions > 0;
  for (int i = 0; i < c->n_native_funcs && !c->dsn.foreign; i++) c->dsn.foreign = c->native_funcs[i].runtime_ret;
  static const NodeKind lit[] = { NK_SymbolNode, NK_StringNode }, sup[] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int k = 0; k < 2; k++) {
    NT_FOREACH_KIND(nt, lit[k], id) {
      const char *v = nt_str(nt, id, k ? "content" : "value");
      if (v && !anh_has(&c->dsn.handed, v)) anh_add(&c->dsn.handed, v);
    }
    NT_FOREACH_KIND(nt, sup[k], id) {
      const Scope *ss = comp_scope_of(c, id);
      if (ss && ss->name && !anh_has(&c->dsn.handed, ss->name)) anh_add(&c->dsn.handed, ss->name);
    }
  }
  for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
    const char *cn = nt_str(nt, id, "name");
    if (cn && is_local_reflection(cn)) {   /* (a binding may write the method's parameters) */
      const Scope *ss = comp_scope_of(c, id);
      if (ss && ss->name && !anh_has(&c->dsn.handed, ss->name)) anh_add(&c->dsn.handed, ss->name);
    }
    if (!cn || !(is_send_family(cn) || sp_streq(cn, "method") || sp_streq(cn, "public_method") ||
                 sp_streq(cn, "instance_method") || sp_streq(cn, "public_instance_method"))) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an < 1 || nt_is_str_or_sym_kind(nt_kind(nt, av[0]))) continue;
    SP_VEC_ENSURE(c->dsn.by_name, c->dsn.by_name_cap, c->dsn.nby_name + 1, 16);
    c->dsn.by_name[c->dsn.nby_name++] = id;
  }
}
/* Is there a call named `name` other than the arms a send by a run-time name made? */
static int dsend_calls_written(Compiler *c, const char *name) {
  for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id)) {
    const char *nm = nt_kind(c->nt, id) == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
    if (nm && sp_streq(nm, name) && !nt_int(c->nt, id, "dyn_arm", 0)) return 1;
  }
  return 0;
}
/* The closed set of method names a runtime-name send (and respond_to?)
   dispatches over: the symbol and string literals the program spells, and
   the methods it defines, ranked so the names that can be meant survive the
   cap. Answers the names (strdup'd, the caller frees) and their count. */
static char **dsend_candidates_ex(Compiler *c, int *out_n, int *out_ndef) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  /* collect distinct symbol/string-literal names = candidate method names (send
     accepts either; a string name interns to the same symbol at the call).
     Only names shaped like a method name: a log message or a label with a
     space in it is not one. */
  /* The name lookups below go through hashed sets: every literal in the
     program is a candidate, and comparing each against the candidates so far,
     every scope and class, and every call name was (literals x names) per
     round (rubys/roundhouse#72). */
  char **cand = NULL; int ncand = 0, candcap = 0;
  ANameHash cand_set; memset(&cand_set, 0, sizeof cand_set);
  anh_free(&c->dsn.lits); memset(&c->dsn.lits, 0, sizeof c->dsn.lits);
  /* Class/module declaration directives (`alias_method :new, :old`,
     `private :m`, `attr_reader :x`, `undef_method :m`, ...) spell method names
     as declaration arguments, not as runtime values that can flow into a
     literal-name `send(var)`. Excluding their non-escaping literal arguments
     from dsn.lits keeps unrelated literal sends from reaching dead methods
     only named in an alias or visibility directive. */
  unsigned char *decl_lit = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  {
    int mod_cls = comp_core_class(c, CORE_MODULE);
    for (int id = 0; id < n0; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) {
        int b = nt_ref(nt, id, "body");
        if (b < 0 || nt_kind(nt, b) != NK_StatementsNode) continue;
        int sn = 0; const int *st = nt_arr(nt, b, "body", &sn);
        /* Non-final statements of a class/module body have their return value discarded. */
        for (int si = 0; si + 1 < sn; si++) {
          int s = st[si];
          if (s < 0 || s >= n0 || nt_kind(nt, s) != NK_CallNode) continue;
          int rv = nt_ref(nt, s, "receiver");
          if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) continue;
          const char *cn = nt_str(nt, s, "name");
          if (!cn) continue;
          if (!sp_streq(cn, "alias_method") && !sp_streq(cn, "private") && !sp_streq(cn, "protected") &&
              !sp_streq(cn, "public") && !sp_streq(cn, "module_function") && !sp_streq(cn, "undef_method") &&
              !sp_streq(cn, "remove_method") && !sp_streq(cn, "attr_reader") && !sp_streq(cn, "attr_writer") &&
              !sp_streq(cn, "attr_accessor") && !sp_streq(cn, "attr") &&
              !sp_streq(cn, "private_class_method") && !sp_streq(cn, "public_class_method"))
            continue;
          if (mod_cls >= 0 && call_target(c, s, mod_cls, cn, CT_METHODS | CT_OWN, NULL) >= 0) continue;
          int bci = c->node_cbody && s < c->node_cap ? c->node_cbody[s] : -1;
          if (bci >= 0 && call_target(c, s, bci, cn, CT_CMETHOD, NULL) >= 0) continue;
          int ac = 0; const int *av = nt_call_args(nt, s, &ac);
          for (int ai = 0; ai < ac; ai++)
            if (av[ai] >= 0 && av[ai] < n0 && nt_is_str_or_sym_kind(nt_kind(nt, av[ai])))
              decl_lit[av[ai]] = 1;
        }
      }
      else if (k == NK_CallNode) {
        /* Even in value position, `alias_method(:new, :old)` returns :new (never :old),
           and `undef_method` / `remove_method` return self (never their arguments). */
        const char *cn = nt_str(nt, id, "name");
        if (!cn) continue;
        int is_am = sp_streq(cn, "alias_method");
        int is_um = !is_am && (sp_streq(cn, "undef_method") || sp_streq(cn, "remove_method"));
        if (!is_am && !is_um) continue;
        int rv = nt_ref(nt, id, "receiver");
        if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode && !nt_is_const_ref_kind(nt_kind(nt, rv))) continue;
        if (mod_cls >= 0 && call_target(c, id, mod_cls, cn, CT_METHODS | CT_OWN, NULL) >= 0) continue;
        int ac = 0; const int *av = nt_call_args(nt, id, &ac);
        for (int ai = is_am ? 1 : 0; ai < ac; ai++)
          if (av[ai] >= 0 && av[ai] < n0 && nt_is_str_or_sym_kind(nt_kind(nt, av[ai])))
            decl_lit[av[ai]] = 1;
      }
    }
  }
  for (int id = 0; id < n0; id++) {
    if (decl_lit[id]) continue;
    NodeKind ty_k = nt_kind(nt, id);
    const char *v = NULL;
    char joined[128];
    if (ty_k == NK_SymbolNode) v = nt_str(nt, id, "value");
    else if (ty_k == NK_StringNode) v = nt_str(nt, id, "content");
    /* two literals joined (`"ki" + "nd"`), which subtree_builds_name does not count as computed */
    else if (ty_k == NK_CallNode && nt_name_is(nt, id, SYM_PLUS)) {
      int r = nt_ref(nt, id, "receiver"), an = 0;
      const int *av = nt_call_args(nt, id, &an);
      const char *a = r >= 0 && nt_kind(nt, r) == NK_StringNode ? nt_str(nt, r, "content") : NULL;
      const char *b = an == 1 && av && nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (a && b && strlen(a) + strlen(b) < sizeof joined) { snprintf(joined, sizeof joined, "%s%s", a, b); v = joined; }
    }
    if (!v || !*v || !dsend_method_name_shaped(v)) continue;
    int skip = is_send_family(v);  /* avoid send-of-send recursion */
    /* the name of a `x.method(:sym)` wrapper, which the Method's own
       `method(:__bam_N)` spells (the maker stamps the literal): no method
       of the program's, and an arm calling it bound the send's arguments
       to the wrapper's receiver parameter (a nil there made the receiver
       slot hold its nil) */
    if (!skip && bam_wrapper_symbol(nt, id)) skip = 1;
    if (!skip && anh_has(&cand_set, v)) skip = 1;
    if (skip) continue;
    SP_VEC_ENSURE(cand, candcap, ncand + 1, 16);
    cand[ncand++] = sp_xstrdup(v);
    anh_add(&cand_set, cand[ncand - 1]);
    anh_add(&c->dsn.lits, cand[ncand - 1]);
  }
  free(decl_lit);
  /* ... and the names the program DEFINES: its defs, class methods, attr
     readers and writers (as `x=`). A writer reached as `public_send("#{name}=",
     value)` (activesupport's deprecators) or a method named by concatenation
     is spelled by no literal, yet is exactly what the receiver answers; a
     name outside both sets raises NoMethodError at the dispatch. The
     constructor is left out: it is emitted as a void C function whatever
     its body's value, and an arm typed from that body did not compile. */
  {
    for (int s = 0; s < c->nscopes; s++) {
      const char *sn = c->scopes[s].name;
      if (!sn || !*sn || strncmp(sn, "__", 2) == 0 || strchr(sn, '#') || !dsend_method_name_shaped(sn)) continue;
      if (sp_streq(sn, "initialize")) continue;
      int skip = is_send_family(sn);
      if (skip || anh_has(&cand_set, sn)) continue;
      SP_VEC_ENSURE(cand, candcap, ncand + 1, 16);
      cand[ncand++] = sp_xstrdup(sn);
      anh_add(&cand_set, cand[ncand - 1]);
    }
    for (int ci = 0; ci < c->nclasses; ci++) {
      ClassInfo *cl = &c->classes[ci];
      for (int pass = 0; pass < 2; pass++) {
        int n = pass ? cl->nwriters : cl->nreaders;
        char **names = pass ? cl->writers : cl->readers;
        for (int j = 0; j < n; j++) {
          char nm2[200]; snprintf(nm2, sizeof nm2, pass ? "%s=" : "%s", names[j]);
          if (anh_has(&cand_set, nm2) || !dsend_method_name_shaped(nm2)) continue;
          SP_VEC_ENSURE(cand, candcap, ncand + 1, 16);
          cand[ncand++] = sp_xstrdup(nm2);
          anh_add(&cand_set, cand[ncand - 1]);
        }
      }
    }
  }
  /* A method-table listing (`private_instance_methods(false)` in a class
     body, `K.instance_methods(false)`) spells the names of its class's own
     methods as surely as a literal: a table built from one and sent through
     (actionpack's Journey::Visitors fill their DISPATCH_CACHE from the
     private visit_*s) holds those names, so they count among the literals. */
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *rn = nt_str(nt, id, "name");
    if (!rn || !is_instance_method_list(rn)) continue;
    /* A method-table listing inside an unreachable method (such as an unused
       DelegateClass helper) cannot populate any table at run time; adding all
       program methods to dsn.lits from dead code would let literal-only sends
       mark unrelated methods (including Module macros) reachable. */
    if (c->nscopes > 0 && c->scopes[0].reachable) {
      Scope *ms = comp_scope_of(c, id);
      if (ms && !ms->reachable) continue;
    }
    /* (wide 1: a class method's list, of the class that received the call, the
       method's or one above or below it; 2: a list on a class held in a value,
       of a class of the program) */
    int rr = nt_ref(nt, id, "receiver"), rci = -1, wide = 0;
    if (rr < 0 || nt_kind(nt, rr) == NK_SelfNode) {
      /* a statement of a class body (not of a def in it): the body's class */
      Scope *ls = comp_scope_of(c, id);
      if ((!ls || !ls->name) && c->node_cbody && id < c->node_cap) rci = c->node_cbody[id];
      else if (ls && ls->is_cmethod && ls->class_id >= 0) rci = ls->class_id, wide = 1;
    }
    else if (nt_kind(nt, rr) == NK_ConstantReadNode) rci = const_node_class_index(c, rr);
    else if (nt_kind(nt, rr) != NK_ConstantPathNode) wide = 2;
    if (rci < 0 && wide != 2) continue;
    /* (nor is an arm of a send by a run-time name the program's own listing, where the program neither spells nor
       calls the list: a class's every builtin is an arm of `self.class.send(name)`, and one such send made every
       method of the program a literal name. A send of what the arm would list has a computed name.) */
    if (wide == 2 && nt_int(nt, id, "dyn_arm", 0) && !anh_has(&c->dsn.lits, rn) && !dsend_calls_written(c, rn)) continue;
    /* the listed classes' defs, attr readers and (as `x=`) writers */
    ANameHash listed, listed_w;
    memset(&listed, 0, sizeof listed); memset(&listed_w, 0, sizeof listed_w);
    for (int s = 0; s < c->nscopes; s++) {
      const char *sn = c->scopes[s].name;
      int k = c->scopes[s].class_id;
      if (!sn || k < 0 || c->scopes[s].is_cmethod) continue;
      if (wide == 0 ? k != rci : wide == 1 && k != rci && !is_descendant(c, k, rci) && !is_descendant(c, rci, k)) continue;
      anh_add(&listed, sn);
    }
    for (int k = 0; k < c->nclasses; k++) {
      if (wide == 0 ? k != rci : wide == 1 && k != rci && !is_descendant(c, k, rci) && !is_descendant(c, rci, k)) continue;
      for (int j = 0; j < c->classes[k].nreaders; j++) anh_add(&listed, c->classes[k].readers[j]);
      for (int j = 0; j < c->classes[k].nwriters; j++) anh_add(&listed_w, c->classes[k].writers[j]);
    }
    for (int k = 0; k < ncand; k++) {
      if (anh_has(&c->dsn.lits, cand[k])) continue;
      size_t len = strlen(cand[k]);
      char stem[200];
      int hit = anh_has(&listed, cand[k]);
      if (!hit && len > 1 && len < sizeof stem && cand[k][len - 1] == '=') {
        memcpy(stem, cand[k], len - 1); stem[len - 1] = 0;
        hit = anh_has(&listed_w, stem);
      }
      if (hit) anh_add(&c->dsn.lits, cand[k]);
    }
    anh_free(&listed); anh_free(&listed_w);
  }
  dsn_unseen_build(c);
  anh_free(&cand_set);
  int any_computed = 0;
  for (int id = 0; id < n0 && !any_computed; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int a = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    if (ac >= 1 && av && an_send_name_is_computed(c, av[0])) any_computed = 1;
  }
  if (ncand == 0 && !any_computed) { free(cand); if (out_ndef) *out_ndef = 0; return 0; }
  /* The arms are one synthesized call per candidate per send, each typed by
     the fixpoint, so the set is capped. The cap used to be a hard 128 over
     EVERY literal in the program, and a program with 129 unrelated strings
     lost the lowering entirely, with the refusal blaming a runtime name
     (#4649). Rank the candidates instead -- a name the program defines, then
     one it calls somewhere, then the rest -- and cut the tail, so the names
     that can be meant survive whatever else the program spells. */
  if (ncand > 1) {
    int *score = (int *)sp_xcalloc((size_t)ncand, sizeof(int));
    /* the names the program defines: its methods, and its classes' readers
       and writers */
    ANameHash defined; memset(&defined, 0, sizeof defined);
    for (int s = 0; s < c->nscopes; s++)
      if (c->scopes[s].name && !anh_has(&defined, c->scopes[s].name)) anh_add(&defined, c->scopes[s].name);
    for (int ci = 0; ci < c->nclasses; ci++) {
      ClassInfo *cl = &c->classes[ci];
      for (int r = 0; r < cl->nreaders; r++) if (cl->readers[r] && !anh_has(&defined, cl->readers[r])) anh_add(&defined, cl->readers[r]);
      for (int w = 0; w < cl->nwriters; w++) if (cl->writers[w] && !anh_has(&defined, cl->writers[w])) anh_add(&defined, cl->writers[w]);
    }
    ANameHash called; memset(&called, 0, sizeof called);
    for (int id = 0; id < n0; id++) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(nt, id, "name");
      if (nm && !anh_has(&called, nm)) anh_add(&called, nm);
    }
    int ndef = 0;
    for (int k = 0; k < ncand; k++) {
      if (anh_has(&defined, cand[k])) score[k] = 2;
      /* the writer table holds the attribute, so `x=` ranks through `x` */
      { const char *wbase = NULL;
        if (score[k] < 2 && (wbase = setter_base(cand[k])) != NULL && anh_has(&defined, wbase)) score[k] = 2; }
      if (score[k] == 2) ndef++;
      if (score[k] < 2 && !((cand[k][0] >= 'a' && cand[k][0] <= 'z') || cand[k][0] == '_')) score[k] = 1;   /* an operator */
      if (score[k] < 1 && anh_has(&called, cand[k])) score[k] = 1;
    }
    if (out_ndef) *out_ndef = ndef;
    anh_free(&defined); anh_free(&called);
    /* stable sort by score, descending */
    for (int i = 1; i < ncand; i++) {
      char *cv = cand[i]; int cs = score[i]; int j = i - 1;
      while (j >= 0 && score[j] < cs) { cand[j + 1] = cand[j]; score[j + 1] = score[j]; j--; }
      cand[j + 1] = cv; score[j + 1] = cs;
    }
    free(score);
  }
  else if (out_ndef) *out_ndef = 0;
  *out_n = ncand;
  return cand;
}
char **dsend_candidates(Compiler *c, int *out_n) {
  return dsend_candidates_ex(c, out_n, NULL);
}

static void dsend_param_literals(Compiler *c, int name, int rest_first, ANameHash *out) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_kind(nt, name) == NK_LocalVariableReadNode ? nt_str(nt, name, "name") : NULL;
  Scope *sc = comp_scope_of(c, name);
  int pi = -1;
  /* (the rest parameter too, read as the splat a `public_send(*args)` takes its name from: the first argument
     the rest gathers, at the rest's position, is the name -- Active Support's `try(:m, ...)`) */
  for (int k = 0; vn && sc && sc->name && k < sc->nparams; k++)
    if (sc->pnames[k] && sp_streq(sc->pnames[k], vn) && (k != sc->rest_idx || rest_first)) pi = k;
  int post = sc && sc->rest_idx >= 0 && pi > sc->rest_idx ? pi - sc->rest_idx : 0;
  if (pi < 0 || post > sc->npost_rest) return;
  /* (a hidden copy, `__prep N m` of an include or a prepend, is called by the name the program wrote) */
  const char *mn = sc->shadow && sc->shadow_user ? sc->shadow_user : sc->name;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, mn)) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    int ai = post ? ac - sc->npost_rest + post - 1 : pi;
    NodeKind k = ai >= 0 && ai < ac ? nt_kind(nt, av[ai]) : NK_NONE;
    const char *v = k == NK_SymbolNode ? nt_str(nt, av[ai], "value") : k == NK_StringNode ? nt_str(nt, av[ai], "content") : NULL;
    if (v && !anh_has(out, v)) anh_add(out, sp_xstrdup(v));
  }
}

/* The Symbol and String literals spelled inside a send's name expression (`up ? :sharing : :tap`): names the send can
   take whatever the receiver answers. */
static void dsend_expr_literals(const NodeTable *nt, int node, ANameHash *out, int depth) {
  if (node < 0 || depth > 16) return;
  NodeKind k = nt_kind(nt, node);
  const char *v = k == NK_SymbolNode ? nt_str(nt, node, "value") : k == NK_StringNode ? nt_str(nt, node, "content") : NULL;
  if (v && !anh_has(out, v)) anh_add(out, sp_xstrdup(v));
  int ch;
  for (NtChildIter it = nt_children(nt, node); nt_child_next(nt, &it, &ch); ) dsend_expr_literals(nt, ch, out, depth + 1);
}

/* Add name to the newline-separated list b (dyn_arity_miss). */
static void dsend_note_arity_miss(Buf *b, const char *name) {
  buf_puts(b, name);
  buf_puts(b, "\n");
}

/* Might self at send id answer name with a method of the program's: one
   its class's chain reaches, one a subclass of that class defines (self may
   be its instance), or a top-level def. Not a's of another class: one class
   defining `format` leaves every other class's `send(:format)` Kernel's.
   Each is the send's own ask of the plan, at its point: a subclass's def
   is one the send can reach only where the record lets it. An answer for
   a body the fixpoint has not reached yet proves nothing absent, and the
   arm is not remade, so it counts as a definition. */
/* Is class d below self's class k: a class with no superclass written has parent -1 and is Object's subclass. */
static int dsend_class_below(Compiler *c, int d, int k) {
  if (d == k) return 0;
  if (is_descendant(c, d, k)) return 1;
  if (k != comp_core_class(c, CORE_OBJECT) || c->classes[d].unreferenced || c->classes[d].is_singleton_of) return 0;
  int x = d;
  while (c->classes[x].parent >= 0) x = c->classes[x].parent;
  const char *xn = c->classes[x].name;
  return !(xn && sp_streq(xn, "BasicObject"));
}
static int dsend_self_answers(Compiler *c, int id, int cls, const char *name, unsigned flags) {
  MethodLookup ml; memset(&ml, 0, sizeof ml);
  int mi = call_target(c, id, cls, name, flags, &ml);
  /* (a reader a call may run ahead of is a method of the class, which one that surely does leaves Kernel's function) */
  if ((mi >= 0 && !cplan_accessor_unmade(c, id, cls, name, mi)) || ml.unsure) return 1;
  if (cls < 0) return 0;
  /* (a reader too, attr_reader's or a Struct or Data member's, which no scope holds; one the send may run ahead of
     leaves it Kernel's function) */
  if (flags & CT_CMETHOD) return dsend_sg_accessor(c, cls, name) && cplan_reader_live(c, id, cls, name, 1);
  if (flags & CT_OWN) {   /* (one self's class has is not a subclass's own, but a subclass's may stand before it) */
    Scope *sc = comp_scope_of(c, id);
    MethodLookup up = { .def_class = -1 }, own = { .def_class = -1 };
    if (sc && sc->class_id >= 0 && sc->class_id != cls && call_attr_target(c, id, sc->class_id, name, CT_ATTR, &up) &&
        (!call_attr_target(c, id, cls, name, CT_ATTR, &own) || own.def_class == up.def_class)) return 0;
  }
  memset(&ml, 0, sizeof ml);
  if (!call_attr_target(c, id, cls, name, CT_ATTR, &ml)) return ml.unsure;
  return cplan_reader_live(c, id, cls, name, 0);
}
static int dsend_self_may_define(Compiler *c, int id, const char *name) {
  if (dsend_self_answers(c, id, -1, name, CT_TOP)) return 1;
  Scope *sc = comp_scope_of(c, id);
  int k = sc ? sc->class_id : -1;
  if (k < 0 || k >= c->nclasses) return 0;
  unsigned side = sc->is_cmethod ? CT_CMETHOD : 0;
  if (dsend_self_answers(c, id, k, name, side)) return 1;
  /* (a class method's subclass that defines the name runs a copy of the method of its own, specialize_cmethod_for:
     here self's class reaches Kernel's function) */
  if (sc->is_cmethod) return 0;
  for (int d = 0; d < c->nclasses; d++)
    if (dsend_class_below(c, d, k) && dsend_self_answers(c, id, d, name, side | CT_OWN)) return 1;
  return 0;
}
/* Does a send on self of Kernel's private function name, with nrest arguments, reach Kernel's function: self's own
   chain and the top level do not define the name (a subclass's def, or another class's of other arities, is the guard's, not self's) */
static int self_chain_misses(Compiler *c, int id, const char *name) {
  Scope *sc = comp_scope_of(c, id);
  int k = sc ? sc->class_id : -1;
  return k < 0 || k >= c->nclasses || !dsend_self_answers(c, id, k, name, sc->is_cmethod ? CT_CMETHOD : 0);
}
static int dsend_self_reaches_kernel(Compiler *c, int id, int recv, const char *name, int nrest) {
  return recv >= 0 && nt_kind(c->nt, recv) == NK_SelfNode && (is_kernel_module_function(name) || kernel_private_method(name)) &&
         !kernel_fn_too_few(name, nrest) && !dsend_self_answers(c, id, -1, name, CT_TOP) && self_chain_misses(c, id, name);
}
/* Where only subclasses of self's class define name (self's own chain and
   the top level do not), whether self's run-time class reaches one of
   those defs: `self.is_a?(D1) || ...` over the subclasses that define it,
   on the instance side; -1 where self's own chain or the top level
   answers, on a class's side, or where a subclass's path has no node. The
   arm then runs the program's def where the test holds and Kernel's
   function where it does not, as CRuby's lookup of self's class does. */
static int dsend_self_kernel_guard(Compiler *c, int id, int recv, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *sc = comp_scope_of(c, id);
  int k = sc ? sc->class_id : -1;
  if (k < 0 || k >= c->nclasses || sc->is_cmethod) return -1;
  if (dsend_self_answers(c, id, -1, name, CT_TOP) || dsend_self_answers(c, id, k, name, 0)) return -1;
  int guard = -1;
  for (int d = 0; d < c->nclasses; d++) {
    if (!dsend_class_below(c, d, k) || !dsend_self_answers(c, id, d, name, CT_OWN)) continue;
    const char *dn = c->classes[d].name;
    int kp = dn ? mm_path_node(nt, id, dn) : -1;
    int test = kp >= 0 ? fwd_new_call(nt, recv, "is_a?", kp) : -1;
    if (test < 0) return -1;
    nt_mark_builtin_call(nt, test);
    if (guard < 0) { guard = test; continue; }
    int or = nt_new_node(nt, "OrNode");
    if (or < 0) return -1;
    nt_node_set_ref(nt, or, "left", guard);
    nt_node_set_ref(nt, or, "right", test);
    guard = or;
  }
  return guard;
}
/* An arm of a send on another receiver than self for Kernel's exit or rand, which a builtin class has a method of too
   (Thread#exit, Monitor#exit, Random#rand, and the class side of Thread and Random): whether the value is one
   of those, `recv.is_a?(Thread) || ...`, whose method the arm calls, Kernel's private function on every other object.
   -1 for another name, or where the program defines or undefines it. */
static int dsend_kernel_shared_guard(Compiler *c, int id, int recv, const char *name) {
  /* (a class object is one of them where it is that class, no other: `Object.send(:exit)` is Kernel's) */
  static const char *const owners[][5] = { { "exit", "Thread", "Monitor", "=Thread", NULL }, { "rand", "Random", "=Random", NULL } };
  NodeTable *nt = (NodeTable *)c->nt;
  int o = sp_streq(name, "exit") ? 0 : sp_streq(name, "rand") ? 1 : -1;
  if (o < 0 || an_user_defines_or_reads(c, name) || elab_name_has_undef(c, name)) return -1;
  int guard = -1, no = 0;
  while (no < 4 && owners[o][no + 1]) no++;
  /* (and an object with no Kernel, a BasicObject's, whose own lookup raises NoMethodError or asks its method_missing) */
  for (int k = 0; k < no + c->nclasses; k++) {
    const char *on = k < no ? owners[o][k + 1] : cplan_class_kernel(c, k - no) == KERN_LACKS ? c->classes[k - no].name : "";
    if (on && !*on) continue;
    int same = on && *on == '=';
    int kp = on ? mm_path_node(nt, id, on + same) : -1;
    int test = kp >= 0 ? fwd_new_call(nt, recv, same ? "equal?" : "is_a?", kp) : -1;
    if (test < 0) return -1;
    nt_mark_builtin_call(nt, test);
    if (guard < 0) { guard = test; continue; }
    int or = nt_new_node(nt, "OrNode");
    if (or < 0) return -1;
    nt_node_set_ref(nt, or, "left", guard);
    nt_node_set_ref(nt, or, "right", test);
    guard = or;
  }
  nt_node_set_int(nt, guard, "dsend_shared_guard", 1);
  return guard;
}
/* An arm of a send on another receiver than self for Kernel function name, given fewer arguments than the function
   takes (kernel_fn_too_few): the object's own method where its class has one, `recv.respond_to?(:name) ||
   recv.is_a?(K) || ...` over the classes of the program that define it (a private def too), Kernel's private
   function, CRuby's ArgumentError, on every other object. -1 where a top-level def answers the name on every
   object, or a lookup is unsure. */
static int dsend_kernel_short_guard(Compiler *c, int id, int recv, const char *name) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (dsend_self_answers(c, id, -1, name, CT_TOP)) return -1;
  int guard = -1;
  for (int d = 0; d < c->nclasses; d++) {
    MethodLookup ml; memset(&ml, 0, sizeof ml);
    int own = call_target(c, id, d, name, CT_OWN, &ml) >= 0;
    if (ml.unsure) return -1;
    if (!own || is_builtin_reopen(c->classes[d].name) || c->classes[d].is_singleton_of) continue;
    const char *dn = c->classes[d].name;
    int kp = dn ? mm_path_node(nt, id, dn) : -1;
    int test = kp >= 0 ? fwd_new_call(nt, recv, "is_a?", kp) : -1;
    if (test < 0) return -1;
    nt_mark_builtin_call(nt, test);
    if (guard < 0) { guard = test; continue; }
    int or = nt_new_node(nt, "OrNode");
    if (or < 0) return -1;
    nt_node_set_ref(nt, or, "left", guard);
    nt_node_set_ref(nt, or, "right", test);
    guard = or;
  }
  /* (and an object whose class answers the name publicly, a builtin's own select or putc among them) */
  int sy = ast_sym(nt, name);
  nt_node_set_str(nt, sy, "unescaped", name);
  int rt = fwd_new_call(nt, recv, "respond_to?", sy);
  if (rt < 0) return -1;
  nt_mark_builtin_call(nt, rt);
  if (guard < 0) return rt;
  int or = nt_new_node(nt, "OrNode");
  if (or < 0) return -1;
  nt_node_set_ref(nt, or, "left", rt);
  nt_node_set_ref(nt, or, "right", guard);
  return or;
}
/* Does every method a call of `name` may reach take no keywords? No
   builtin of the name takes any (nor counts one it takes as a positional,
   raise's cause:), no method of the program's of the name has a keyword,
   a `**` or a `...` (`kwdefs`, the names of those, made on the first
   ask), and it is no `new`, which runs an initialize. Such a method is
   handed a `**` operand as one more positional, where it is not empty. */
static int dsend_name_kwless(Compiler *c, const char *name, ANameHash *kwdefs, int *kwdefs_made) {
  const NodeTable *nt = c->nt;
  if (!name || is_new_name(name) || sp_streq(name, "initialize") || sp_streq(name, "method_missing") ||
      builtin_name_takes_keywords(name) || builtin_name_kw_taken(name, 64)) return 0;
  if (!*kwdefs_made) {
    *kwdefs_made = 1;
    for (int si = 0; si < c->nscopes; si++) {
      const Scope *s = &c->scopes[si];
      if (!s->name) continue;
      int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1, kn = 0;
      if (pn >= 0) nt_arr(nt, pn, "keywords", &kn);
      if (s->kwrest_idx >= 0 || kn > 0 || (pn >= 0 && nt_ref(nt, pn, "keyword_rest") >= 0))
        if (!anh_has(kwdefs, s->name)) anh_add(kwdefs, s->name);
    }
  }
  return !anh_has(kwdefs, name);
}
int g_dsend_fwd_arms;
static int desugar_dynamic_send_inner(Compiler *c);
/* `x.is_a?(1)`, kind_of? and instance_of? given a literal that is no class or module: CRuby's TypeError, after the
   receiver runs. A typed receiver had no arm for it (NotImplementedError) and a boxed one answered false; so did a
   send by a run-time name's arm (`v.send(n, 1)`). Not where the program defines the name, nor on a boxed receiver
   where the program names BasicObject, whose instance answers NoMethodError instead. */
static int kind_query_literal_nonclass(NodeKind k) {
  return k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_NilNode ||
         k == NK_TrueNode || k == NK_FalseNode || k == NK_ArrayNode || k == NK_HashNode || k == NK_RangeNode ||
         k == NK_RationalNode || k == NK_ImaginaryNode || k == NK_InterpolatedStringNode;
}
int desugar_kind_query_nonclass(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const names[] = { "is_a?", "kind_of?", "instance_of?", NULL };
  int changed = 0, basic = -1;
  for (int q = 0; names[q]; q++) {
    if (an_user_defines_method(c, names[q])) continue;
    for (int id = an_calls_named_first(c, names[q]), next; id >= 0; id = next) {
      next = an_calls_named_next(id);
      if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) continue;
      int bl = nt_ref(nt, id, "block");
      if (bl >= 0 && nt_kind(nt, bl) != NK_BlockNode) continue;
      int ac = 0;
      const int *av = call_args(nt, id, &ac);
      if (ac != 1 || !av || !kind_query_literal_nonclass(nt_kind(nt, av[0]))) continue;
      int recv = nt_ref(nt, id, "receiver");
      /* (a module's ffi_func of the name is its singleton method) */
      if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) &&
          ffi_find_func_over_builtin(c, const_key_at(c, recv), names[q]) >= 0) continue;
      if (class_self_user_cmethod(c, id, recv, names[q]) >= 0) continue;   /* (the class's own method takes any value) */
      TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
      if (recv >= 0 && (rt == TY_POLY || rt == TY_UNKNOWN)) {
        if (basic < 0) {
          basic = 0;
          NT_FOREACH_KIND(nt, NK_ConstantReadNode, k) if (sp_streq(nt_str(nt, k, "name"), "BasicObject")) { basic = 1; break; }
        }
        if (basic) continue;
      }
      int base = nt->count;
      int ea[2] = { ast_const_read(nt, "TypeError"), ast_str(nt, "class or module required") };
      int rz = ast_call_args(nt, -1, "raise", ea, 2);
      if (rz < 0) continue;
      /* (a false after the raise, which never runs, keeps the query's type: an arm of no type is one the send's
         codegen drops, emit_dynamic_send_arm) */
      int body[3], nb = 0;
      if (recv >= 0) body[nb++] = recv;
      body[nb++] = rz;
      body[nb++] = nt_new_node(nt, "FalseNode");
      int st = ast_stmts(nt, body, nb);
      sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
      nt_node_set_ref(nt, id, "body", st);
      comp_stamp_nodes_from(c, base, id);
      changed = 1;
    }
  }
  return changed;
}
/* May the class method `name` that class cid answers run the block of call id, which hands it argc arguments? One that
   only calls super does where it takes other arguments (the call raises), or a module its class extends has the name:
   super hands that one the block. Past it, the class above is asked. */
static int dsend_vis_own(Compiler *c, int id, int cid, const char *name, int argc) {
  while (cid >= 0) {
    MethodLookup ml = { .def_class = -1 };
    int mi = call_target(c, id, cid, name, CT_CMETHOD, &ml);
    if (mi < 0) return 0;
    if (!send_def_just_supers(c, mi) || !cplan_def_takes_argc(c, mi, argc) || ml.def_class < 0) return 1;
    const ClassInfo *k = &c->classes[ml.def_class];
    for (int i = 0; i < k->nextended_mods; i++)
      if (call_target(c, id, k->extended_mods[i], name, 0, NULL) >= 0) return 1;
    cid = k->parent;
  }
  return 0;
}
/* Has class ci, a class above it or one below, a method of its own that send(word, name) { } in ci's class method may
   run: a send, or one named as a visibility word that `word` may hold? The call's self may be a class below. */
static int dsend_vis_block_reader(Compiler *c, int id, int ci, const char *send) {
  static const struct { int vis; const char *name; } words[] = {
    { BVIS_PRIVATE, "private" }, { BVIS_PUBLIC, "public" }, { BVIS_PROTECTED, "protected" } };
  int an, n;
  const int *av = nt_call_args(c->nt, id, &an);
  int held = dedit_vis_values(c, av[0]);
  const int *below = comp_descendants(c, ci, &n);
  for (int i = -1; i < n; i++) {
    int k = i < 0 ? ci : below[i];
    if (dsend_vis_own(c, id, k, send, 2)) return 1;
    for (int j = 0; j < 3; j++)
      if ((held >> words[j].vis & 1) && dsend_vis_own(c, id, k, words[j].name, 1)) return 1;
  }
  return 0;
}
/* `send(v, name) { }` where v holds one of the visibility words: they run no block, and the send without it is the
   edit of the run's log (dedit_edit_call) the arms would not make. */
static int dsend_drop_vis_block(Compiler *c) {
  static const char *const sends[] = { "send", "__send__" };
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int i = 0; i < 2; i++)
    for (int id = an_calls_named_first(c, sends[i]); id >= 0; id = an_calls_named_next(id)) {
      int blk = nt_ref(nt, id, "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
      nt_node_set_ref(nt, id, "block", -1);
      if (dedit_edit_call(c, id) == DEDIT_VIS && !send_family_user_answers(c, id, nt_ref(nt, id, "receiver"), sends[i]) &&
          !dsend_vis_block_reader(c, id, comp_scope_of(c, id)->class_id, sends[i]))
        changed = 1;
      else nt_node_set_ref(nt, id, "block", blk);
    }
  return changed;
}
/* Is id a send of a name known only at run time, which takes an arm per name? */
static int dsend_runtime_name(const NodeTable *nt, int id) {
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int n = 0;
  const int *av = nm && is_send_family(nm) ? nt_call_args(nt, id, &n) : NULL;
  return n > 0 && av && !nt_is_str_or_sym_kind(nt_kind(nt, av[0]));
}
/* Operand e of send id, its receiver or its name, into a temp where it acts or where one of the operands behind it
   may change what it reads */
static int dsend_hold_ahead(Compiler *c, int id, int k, int e, int *stm, int *ns) {
  const NodeTable *nt = c->nt;
  int hold = bo_may_act(c, e) || !fwd_stable_operand(c, e);
  if (!hold && nt_kind(nt, e) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, e, "name");
    hold = fwd_subtree_writes(nt, nt_ref(nt, id, "arguments"), vn, 0, 0) || fwd_subtree_writes(nt, nt_ref(nt, id, "block"), vn, 0, 0);
  }
  if (!hold) return e;
  int r = fwd_hoist_temp(c, id, k, e, stm, ns);
  cls_fact_same(c, r, e);
  return r;
}
/* The arms of a send share its receiver and its arguments, and one of those that is such a send itself is then under
   each arm: a walk of the program went through the innermost of n nested ones once for each way to it, the arms to the
   power of n. Where operand `last` of send id (0 the receiver, then the arguments, the `&expr` behind them) holds one,
   the operands up to it run into temps ahead of the send, in order, and the arms share the temps' reads. */
enum { DSA_TEMP = 1 << 12 };   /* (its temps' numbers, apart from those the forwards make for the same call) */
static void dsend_hold_operands(Compiler *c, int id, int last) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, encl = c->nscope[id], argc = 0, ns = 0, slots = 5;
  const int *v = nt_call_args(nt, id, &argc);
  int *av = sp_xmalloc(sizeof(int) * (size_t)argc);
  memcpy(av, v, sizeof(int) * (size_t)argc);
  for (int k = 0; k < argc; k++) slots += fwd_arg_slots(nt, av[k]);
  int *stm = sp_xmalloc(sizeof(int) * (size_t)slots);
  int recv = nt_ref(nt, id, "receiver"), safe = recv >= 0 && nt_safe_nav(nt, id), r0 = recv, nilt = -1;
  if (recv >= 0) recv = dsend_hold_ahead(c, id, DSA_TEMP, recv, stm, &ns);
  if (recv != r0) nt_node_set_ref(nt, id, "receiver", recv);
  if (!last || (safe && recv != r0)) {
    comp_stamp_new_scope(c, base, encl);
    fwd_wrap_call(c, id, stm, ns);
    if (!last) { free(av); free(stm); return; }
    id = stm[ns];   /* (the call now: the test reads the temp ahead of it) */
  }
  if (safe) {
    nilt = fwd_new_call(nt, nt_clone_subtree(nt, recv), "nil?", -1);
    nt_mark_builtin_call(nt, nilt);
    nt_set_safe_nav(nt, id, 0);
    ns = 0;
  }
  if (nt_kind(nt, av[0]) != NK_SplatNode) av[0] = dsend_hold_ahead(c, id, DSA_TEMP + 1, av[0], stm, &ns);
  /* (a splat ahead of a held operand is copied, which may change its Array; an anonymous `*` has no name to change) */
  else if (nt_ref(nt, av[0], "expression") >= 0) av[0] = fwd_arg_hoist(c, id, DSA_TEMP + 1, av[0], INT_MAX, 0, -1, 1, stm, &ns);
  for (int k = 1; k < argc && k <= last; k++)
    av[k] = fwd_arg_hoist(c, id, DSA_TEMP + 1 + k, av[k], INT_MAX, 0, -1, k < last || fwd_splat_expands(nt, av, argc, k), stm, &ns);
  if (last == argc) {
    int blk = nt_ref(nt, id, "block");
    nt_node_set_ref(nt, blk, "expression", fwd_hoist_temp(c, id, DSA_TEMP + 1 + argc, nt_ref(nt, blk, "expression"), stm, &ns));
  }
  nt_node_set_arr(nt, nt_ref(nt, id, "arguments"), "arguments", av, argc);
  comp_stamp_new_scope(c, base, encl);
  fwd_wrap_call(c, id, stm, ns);
  if (nilt >= 0) {
    /* (`&.`: neither the name nor an argument runs for nil) */
    int seq = nt_new_node(nt, "ParenthesesNode"), nilv = nt_new_node(nt, "NilNode");
    nt_node_set_ref(nt, seq, "body", nt_ref(nt, id, "body"));
    int one = mm_if_call(nt, id, nilt, nilv, seq, NULL), st = nt_new_node(nt, "StatementsNode");
    nt_node_set_arr(nt, st, "body", &one, 1);
    nt_node_set_ref(nt, id, "body", st);
    comp_stamp_new_scope(c, base, encl);
  }
  free(av); free(stm);
}
/* Holds the operands of each send that has another send of a run-time name in its receiver or an argument */
static int desugar_nested_sends(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, nnew = 0, nsend = 0, *par = NULL, *at = NULL, *at_last = NULL, *at_slot = NULL, nat = 0, cat = 0;
  for (int f = 0; send_family_names[f]; f++)
    for (int id = an_calls_named_first(c, send_family_names[f]); id >= 0 && id < n0; id = an_calls_named_next(id))
      if (dsend_runtime_name(nt, id)) { nsend++; nnew += !nt_int(nt, id, "dsa_seen", 0); }
  if (!nnew) return 0;
  if (nsend > 1) par = du_parent_map(nt);
  for (int f = 0; send_family_names[f]; f++)
    for (int id = an_calls_named_first(c, send_family_names[f]); id >= 0 && id < n0; id = an_calls_named_next(id)) {
      if (!dsend_runtime_name(nt, id) || nt_int(nt, id, "dsa_seen", 0)) continue;
      nt_node_set_int(nt, id, "dsa_seen", 1);
      if (!par) continue;
      /* the nearest such send around it, and the operand of that send it is in */
      int p = id, up = par[id], op = -1;
      for (; up >= 0 && nt_kind(nt, up) != NK_DefNode && !dsend_runtime_name(nt, up); up = par[p]) {
        if (nt_kind(nt, up) == NK_ArgumentsNode) op = p;
        p = up;
      }
      if (up < 0 || nt_kind(nt, up) == NK_DefNode) continue;
      int argc = 0, last = -1, dn = 0;
      const int *av = nt_call_args(nt, up, &argc);
      nt_arr(nt, up, "dyn_send_arms", &dn);
      if (dn > 0) continue;
      if (p == nt_ref(nt, up, "receiver")) last = 0;
      else if (p == nt_ref(nt, up, "arguments")) { for (int k = 1; k < argc; k++) if (av[k] == op) last = k; }
      else if (p == nt_ref(nt, up, "block") && nt_kind(nt, p) == NK_BlockArgumentNode) last = argc;
      if (last < 0) continue;
      int in_defined = 0;
      for (int q = par[up]; q >= 0 && !in_defined && nt_kind(nt, q) != NK_StatementsNode; q = par[q]) in_defined = nt_kind(nt, q) == NK_DefinedNode;
      if (in_defined) continue;
      int slot = -1;
      if (at_slot) slot = up < n0 ? at_slot[up] : -1;
      else for (int k = 0; k < nat; k++) if (at[k] == up) { slot = k; break; }
      if (slot < 0) {
        if (nat == cat) {
          cat = cat ? cat * 2 : 8;
          at = sp_xrealloc(at, sizeof(int) * (size_t)cat);
          at_last = sp_xrealloc(at_last, sizeof(int) * (size_t)cat);
        }
        slot = nat++;
        at[slot] = up;
        at_last[slot] = last;
        if (at_slot) {
          if (up < n0) at_slot[up] = slot;
        } else if (nat == 32 && n0 > 0) {
          at_slot = sp_xmalloc(sizeof(int) * (size_t)n0);
          memset(at_slot, -1, sizeof(int) * (size_t)n0);
          for (int k = 0; k < nat; k++) if (at[k] < n0) at_slot[at[k]] = k;
        }
      } else if (last > at_last[slot]) {
        at_last[slot] = last;
      }
    }
  free(par);
  free(at_slot);
  for (int k = 0; k < nat; k++) dsend_hold_operands(c, at[k], at_last[k]);
  free(at);
  free(at_last);
  return nat > 0;
}
static void dtop_shared_reset(Compiler *c);
/* `k.send(:m)` where k is a class no node names, some class it may be has a class method m, and m is a top-level def's
   name too: `[k, nil][0].send(:m)`, as only a boxed receiver's call tells the class at run time. */
static int desugar_send_class_recv(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_send_marks(nt, id, NT_CF_SEND_BLIND)) continue;
    int recv = nt_ref(nt, id, "receiver");
    const char *name = nt_str(nt, id, "name");
    if (recv < 0 || !name || nt_kind(nt, recv) == NK_SelfNode || nt_ref(nt, id, "block") >= 0 ||
        infer_type(c, recv) != TY_CLASS || dsend_class_recv(c, id, recv) >= 0 ||
        call_target(c, id, -1, name, CT_TOP, NULL) < 0 || send_classes_own(c, id, recv, name) != 1) continue;
    int base = nt->count, pair[2] = { recv, nt_new_node(nt, "NilNode") }, zero = ast_int(nt, 0);
    int box = ast_call_args(nt, ast_array(nt, pair, 2), "[]", &zero, 1);
    nt_mark_builtin_call(nt, box);   /* (not the program's own Array#[]) */
    nt_node_set_ref(nt, id, "receiver", box);
    comp_stamp_nodes_from(c, base, id);
    changed = 1;
  }
  return changed;
}
static void dsend_param_names_again(Compiler *c);
int desugar_dynamic_send(Compiler *c) {
  int changed = dsend_drop_vis_block(c);
  dsend_param_names_again(c);
  changed |= desugar_send_class_recv(c);
  changed |= desugar_nested_sends(c);
  dsn_memo_begin(c);
  dtop_shared_reset(c);
  du_hold(1);
  changed |= desugar_dynamic_send_inner(c);
  du_hold(0);
  dsn_memo_end(c);
  return changed;
}
/* Is receiver recv one a dynamic send evaluates once into a local its arms
   read (): code that runs, whose every value is a
   String or an object some method of the program answers or a variable
   holds, none of which is a typed container's miss? That miss is the
   element type's own C nil (`h["zz"]` on a Hash of Strings is a NULL
   pointer), which a receiver temp keeps the guards of and a local does not.
   Answers 0 for a receiver that is only a variable, self, a constant or a
   literal, which needs no local. *runs is set when code runs. */
typedef struct { Compiler *c; const NodeTable *nt; int root, *runs, ok; } DsendLocalOk;
static int dsend_recv_local_ok_leaf(const VpLeaf *lf, void *ud) {
  DsendLocalOk *w = ud;
  if (lf->kind != VPK_EXPR) { w->ok = 0; return 1; }
  if (lf->cond_depth > 0 || lf->node != w->root) *w->runs = 1;
  int n = lf->node;
  NodeKind k = nt_kind(w->nt, n);
  uint32_t tk = nt_kind_traits(k);
  if (nt_is_read_or_lit_kind(k)) return 0;
  /* (`(w ||= s)`: the variable's old value, a read of it; the value
     written is a leaf of its own, as a plain write's is) */
  if ((tk & NTK_VAR_SLOT) && (tk & NTK_LOGICAL_W)) { *w->runs = 1; return 0; }
  if (k == NK_CallNode) {
    const char *nm = nt_str(w->nt, n, "name");
    *w->runs = 1;
    /* (`klass.new` on a class value only the run time knows has no
       target: its arms then each held their own `klass.new`, and a String
       mutator arm's handle step for it ran ahead of the dispatch. A `new`
       answers an object; a program's own `new` that answers a typed
       container's miss puts a nil in the local, whose arms answer for nil,
       as test/dsend_class_value_new_recv.rb checks) */
    if (nm && (call_target(w->c, n, -1, nm, CT_TOP, NULL) >= 0 || sp_streq(nm, "new"))) return 0;
  }
  w->ok = 0;
  return 1;
}
static int dsend_recv_local_ok(Compiler *c, const NodeTable *nt, int n, int *runs) {
  if (n < 0) return 0;
  DsendLocalOk w = { c, nt, n, runs, 1 };
  for_each_value_position(nt, n, VPS_ALL | VP_AND_LEFT | VP_WRITES, dsend_recv_local_ok_leaf, &w);
  return w.ok;
}

/* Does a send's receiver take its value, through the locals and the joins it
   reads, from an expression whose type the inference has not reached yet
   (`o = [W.from_row(r), 1][0]`, `o = c ? w : 1` with w the answer of a
   method not yet typed)? The type asked here, ahead of the fixpoint, then
   names only the kinds known so far (Integer), not the class the other
   value has. */
static VoAction dsend_recv_unsettled_node(VoWalk *w, int n, int depth, void *ud) {
  Compiler *c = ud;
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, n)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_SymbolNode: case NK_StringNode: case NK_NilNode:
  case NK_TrueNode: case NK_FalseNode: case NK_InterpolatedStringNode: case NK_RangeNode: case NK_HashNode:
    return VO_STOP_0;
  case NK_LocalVariableReadNode:
    /* (a block's parameter has no write to follow: `objs.each { |o| [o, 1][0].send(n) }`) */
    return infer_type(c, n) == TY_UNKNOWN ? VO_STOP_1 : VO_CONT;
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode: case NK_IfNode: case NK_UnlessNode:
  case NK_CaseNode: case NK_CaseMatchNode: case NK_BeginNode: case NK_RescueModifierNode:
  case NK_AndNode: case NK_OrNode:
    return VO_CONT;
  case NK_ArrayNode: {
    int en = 0; const int *ev = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++) if (vo_walk_node(w, ev[i], depth + 1)) return VO_STOP_1;
    return VO_STOP_0;
  }
  case NK_CallNode: {
    /* an element read of an Array the program writes out (`[w, 1][0]`) */
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    if (nm && (sp_streq(nm, "[]") || sp_streq(nm, "first") || sp_streq(nm, "last") || sp_streq(nm, "sample")) &&
        r >= 0 && call_target(c, n, -1, nm, CT_TOP, NULL) < 0)
      return vo_walk_node(w, r, depth + 1) ? VO_STOP_1 : VO_STOP_0;
    return infer_type(c, n) == TY_UNKNOWN ? VO_STOP_1 : VO_STOP_0;
  }
  default:
    return infer_type(c, n) == TY_UNKNOWN ? VO_STOP_1 : VO_STOP_0;
  }
}

/* Is receiver n a parameter of a method (one no statement of it rebinds)
   that a call of the method hands an argument not typed yet: an object of
   another class it may be, which the parameter's type, asked ahead of the
   fixpoint, does not name (`call(g, name)` with g an `id(G.new)` whose
   answer the fixpoint has not reached, beside a `call(O.new, ...)`)? */
static int dsend_param_arg_untyped(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, n, "name");
  Scope *sc = vn ? comp_scope_of(c, n) : NULL;
  if (!sc || !sc->name || sc->def_node < 0 || sc->is_cmethod) return 0;
  int pi = -1;
  for (int k = 0; k < sc->nparams; k++)
    if (sc->pnames[k] && sp_streq(sc->pnames[k], vn)) { pi = k; break; }
  if (pi < 0 || (sc->rest_idx >= 0 && pi >= sc->rest_idx) || (sc->kwrest_idx >= 0 && pi >= sc->kwrest_idx)) return 0;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, vn) && comp_scope_of(c, w) == sc) return 0;
  }
  for (int id = an_calls_named_first(c, sc->name); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    if (pi >= an || nt_argv_has(nt, av, an, NT_ARG_SPLAT)) continue;
    if (infer_type(c, av[pi]) == TY_UNKNOWN) return 1;
  }
  return 0;
}

static int dsend_recv_unsettled(Compiler *c, int n) {
  VoConfig cfg = {
    .flags = VO_FOLLOW_VP | VO_VP_AND_LEFT | VO_FOLLOW_LOCALS | VO_LOCAL_PLAIN_ONLY,
    .max_depth = 8,
    .is_pred = 1,
    .absorb = 1,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = dsend_recv_unsettled_node,
    .on_vp_special = NULL
  };
  return vo_walk_run(c, &cfg, n, c);
}

/* Can the name or an argument of a send (argv[0..argc)) change the variable
   its receiver recv reads: a local one writes, an instance, class or
   global variable one that runs code or writes it? The receiver is the
   value it held when it was evaluated, ahead of them. */
static int dsend_recv_rebound(Compiler *c, const NodeTable *nt, int recv, const int *argv, int argc) {
  NodeKind k = nt_kind(nt, recv);
  const char *nm = nt_str(nt, recv, "name");
  if (!nm) return 0;
  for (int i = 0; i < argc; i++) {
    if (k == NK_LocalVariableReadNode) {
      if (subtree_writes_var(c, argv[i], nm, VW_LOCAL)) return 1;
      /* ...or a proc that assigns it through its cell, which anything that
         may run one calls */
      if (subtree_may_run_proc(c, argv[i])) {
        for (int n = 0; n < nt->count; n++)
          if ((nt_is_block_kind(nt_kind(nt, n))) && subtree_writes_var(c, n, nm, VW_LOCAL)) return 1;
      }
    }
    else if (k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode || k == NK_GlobalVariableReadNode) {
      if (subtree_may_reassign_state(c, argv[i])) return 1;
    }
  }
  return 0;
}

/* The names a builtin `bcls` answers, into the dispatch's arms: the class's
   own rows, then what it inherits -- the methods every object answers and
   the modules it includes -- which a name the program computes reaches as
   well (`s.public_send("#{q}?")` with q "frozen", `a.public_send("#{q}_by")`
   with q "min") -- and the program's own methods there: a reopen of the
   class (`class String; def shout? ...`), of Object, of Numeric, of
   Enumerable for a class that includes it (`module Enumerable; def
   special?` is an Array's, answered through its copy). */
typedef struct { char ***own; int *nown; int *cap; ANameHash *seen; } DsendCoreCtx;
static void dsend_add_core_public(void *ud, const char *m, int vis) {
  DsendCoreCtx *x = ud;
  if (vis == 1) dsend_add_name(x->own, x->nown, x->cap, x->seen, m);
}

/* The builtin block iterators a block-carrying send on a boxed receiver arms (the send's lowering) */
static int dsend_block_iter_name(const char *m) {
  static const char *const it[] = { "each", "each_with_index", "map", "collect", "flat_map", "select", "filter",
                                    "reject", "find", "detect", "sort_by", "min_by", "max_by", "minmax_by",
                                    "group_by", "partition", "filter_map", NULL };
  for (int k = 0; it[k]; k++) if (sp_streq(m, it[k])) return 1;
  return 0;
}
/* Does a send's argument list (past the name) pass keywords? */
static int dsend_has_keywords(const NodeTable *nt, const int *argv, int argc) {
  for (int k = 1; k < argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_KeywordHashNode || ak == NK_HashNode) return 1;
  }
  return 0;
}
/* The builtin classes of a typed receiver builtin_class_of_type names none of: a Boolean's two, a Rational's or
   a Complex's one; into out (two at most, NULL to ask only), how many, 0 for another type */
static int dsend_typed_builtin_classes(TyKind t, const char **out) {
  const char *a = NULL, *b = NULL;
  if (t == TY_BOOL) { a = "TrueClass"; b = "FalseClass"; }
  else if (t == TY_RATIONAL) a = "Rational";
  else if (t == TY_COMPLEX) a = "Complex";
  else return 0;
  if (out) { out[0] = a; out[1] = b; }
  return b ? 2 : 1;
}
static void dsend_add_builtin_names(Compiler *c, const char *bcls, char ***own, int *nown, int *cap,
                                    ANameHash *seen) {
  const char *bnames[512];
  int nb = builtin_method_names(bcls, bnames, 512);
  for (int k = 0; k < nb; k++) dsend_add_name(own, nown, cap, seen, bnames[k]);
  /* (an IO's writers and readers the table's probe leaves uncalled, as they act on the process's I/O: IO#puts is
     public, which a public_send's arm of Kernel's private puts refused) */
  if (sp_streq(bcls, "File") || sp_streq(bcls, "IO")) {
    static const char *const io_extra[] = { "print", "puts", "write", "syswrite", "gets", "readline", "readlines", NULL };
    for (int k = 0; io_extra[k]; k++) if (builtin_io_method_known(io_extra[k])) dsend_add_name(own, nown, cap, seen, io_extra[k]);
  }
  for (int k = 0; object_methods[k]; k++) if (object_method_arm(c, k)) dsend_add_name(own, nown, cap, seen, object_methods[k]);
  if (an_ivar_reflection_spelled(c))
    for (int k = 0; object_ivar_reflections[k]; k++) dsend_add_name(own, nown, cap, seen, object_ivar_reflections[k]);
  const char *anc = core_class_ancestors(bcls);
  int is_enum = anc ? core_ancestry_contains(anc, "Enumerable") : 0;
  int is_num = anc ? core_ancestry_contains(anc, "Numeric") : is_numeric_class_name(bcls);
  DsendCoreCtx cx = { own, nown, cap, seen };
  if (!anc && is_num) anc = "Comparable Numeric";
  /* (the class's own too: the rows above hold no method whose count is not proved, IO#puts) */
  for (const char *p = anc; p && *p;) {
    size_t l; const char *next = core_ancestor_step(p, &l);
    if (l == 6 && !strncmp(p, "Object", 6)) break;
    /* (a class value's are not: undef_method and its like, refused as a call, would refuse the send) */
    if (!(l == 5 && !strncmp(p, "Class", 5)) && !(l == 6 && !strncmp(p, "Module", 6)))
      core_own_methods_each(p, l, dsend_add_core_public, &cx);
    p = next;
  }
  const char *pcls[] = { bcls, "Object", is_num ? "Numeric" : NULL, is_enum ? "Enumerable" : NULL };
  for (int r = 0; r < 4; r++) {
    int pci = pcls[r] ? comp_builtin_class_named(c, pcls[r]) : -1;
    if (pci < 0) continue;
    char **kn = NULL; int nk = dsend_receiver_names(c, pci, 0, &kn);
    for (int j = 0; j < nk; j++) { dsend_add_name(own, nown, cap, seen, kn[j]); free(kn[j]); }
    free(kn);
  }
  /* and the top-level defs, which Object's names above hold only when the
     program reopens Object: `5.send("hel" + "per")` raised NoMethodError */
  if (comp_builtin_class_named(c, "Object") < 0) {
    int nin = 0, owned; char **in = dsn_inames(c, &nin, &owned);
    dsend_add_every_object_names(c, -1, in, nin, own, nown, cap, seen);
    if (owned) dsend_free_names(in, nin);
  }
}

/* ...and what a builtin superclass (Array, Hash, String), Enumerable and Comparable give an instance of class cls, or
   of a subclass (the receiver may hold one): dsend_receiver_names lists the program's methods alone, and `node.send("gr" + "ep", pat)` raised NoMethodError */
static void dsend_add_mixed_names(Compiler *c, int cls, char ***own, int *nown) {
  int en = 0, cmp = 0, dat = 0, sct = 0;
  const char *root = NULL;   /* (one for the class and its subclasses, but where cls is a plain class) */
  for (int d = 0; d < c->nclasses; d++) {
    if (d != cls && !is_descendant(c, d, cls)) continue;
    int self = 0;
    const char *r = root ? NULL : comp_super_builtin_root(c, d, &self);
    int slot = r && !self ? builtin_core_class_slot(r) : -1;
    if (slot == CORE_ARRAY || slot == CORE_HASH || slot == CORE_STRING) root = r;
    en = en || comp_enum_behind(c, d);
    cmp = cmp || class_is_comparable(c, d);
    /* (a Data or Struct class's value answers Data's or Struct's own methods, to_h and with, members and each) */
    for (int k = d; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
      dat = dat || c->classes[k].is_data;
      sct = sct || c->classes[k].is_struct;
    }
  }
  if (!root && !en && !cmp && !dat && !sct) return;
  int cap = *nown; ANameHash seen; memset(&seen, 0, sizeof seen);
  for (int k = 0; k < *nown; k++) anh_add(&seen, (*own)[k]);
  DsendCoreCtx cx = { own, nown, &cap, &seen };
  if (root) dsend_add_builtin_names(c, root, own, nown, &cap, &seen);
  if (en) core_own_methods_each("Enumerable", 10, dsend_add_core_public, &cx);
  if (cmp) core_own_methods_each("Comparable", 10, dsend_add_core_public, &cx);
  if (dat) core_own_methods_each("Data", 4, dsend_add_core_public, &cx);
  if (sct) core_own_methods_each("Struct", 6, dsend_add_core_public, &cx);
  anh_free(&seen);
}

/* Does an instance of class cls answer nm from a builtin (dsend_add_mixed_names), at argc arguments, and not from a
   method of the program? Another class's def of the name says nothing about the count it takes. */
static int dsend_mixed_takes(Compiler *c, int id, int cls, const char *nm, int argc) {
  int lo = 0, hi = -1;
  if (call_target(c, id, cls, nm, 0, NULL) >= 0) return 0;
  /* (`sub(pat) { }` takes one, `sub(pat, rep)` two) */
  int row = nt_ref(c->nt, id, "block") >= 0 ? builtin_name_arity_span(nm, 1, &lo, &hi) : builtin_recv_arity_span(nm, &lo, &hi);
  return row && argc >= lo && (hi < 0 || argc <= hi);
}

/* The names the builtin classes `held` lists answer, as
   dsend_add_builtin_names adds them for each in turn, each name once: the
   memo's, built once while the pass runs, for the list it was built for
   (the list grows with the types the program settles); 1, and the list in
   *all. 0 with the memo off, when the asker walks the classes itself. Each
   site put every held class's names (hundreds, Object's among them for
   each) through its own set to arrive at this: most of a pass's time on an
   application with many computed sends on boxed receivers. */
static int dsn_builtin_names(Compiler *c, const char **held, int nheld, char ***all, int *n) {
  if (!c->dsn.on || nheld > 16) return 0;
  dsn_memo_sync(c);
  int same = c->dsn.bi_built && c->dsn.nbi_held == nheld;
  for (int k = 0; same && k < nheld; k++) same = sp_streq(c->dsn.bi_held[k], held[k]);
  if (!same) {
    dsend_free_names(c->dsn.bi, c->dsn.nbi);
    anh_free(&c->dsn.bi_seen); memset(&c->dsn.bi_seen, 0, sizeof c->dsn.bi_seen);
    c->dsn.bi = NULL; c->dsn.nbi = 0;
    int cap = 0;
    for (int k = 0; k < nheld; k++) {
      c->dsn.bi_held[k] = held[k];
      dsend_add_builtin_names(c, held[k], &c->dsn.bi, &c->dsn.nbi, &cap, &c->dsn.bi_seen);
    }
    c->dsn.nbi_held = nheld;
    c->dsn.bi_built = 1;
  }
  *all = c->dsn.bi; *n = c->dsn.nbi;
  return 1;
}

/* The builtin classes a boxed value can be an instance of, into out (up to
   cap): the kinds a value of no static type is born as anywhere -- an
   element of a mixed literal, a JSON document, a method's widened answer --
   and the others only where some expression of the program has that type,
   since a value is boxed from a typed one (a program that never opens a
   File holds none in a boxed slot). Not Class, whose methods a send on a
   class value reaches through the class's own singleton methods. */
int dsend_poly_builtin_classes(Compiler *c, const char **out, int cap) {
  static const char *const core[] = { "Integer", "Float", "String", "Symbol", "Array", "Hash",
    "Range", "NilClass", NULL };
  int n = 0;
  for (int k = 0; core[k] && n < cap; k++) out[n++] = core[k];
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count && n < cap; id++) {
    TyKind t = comp_ntype_settled(c, id);
    if (t == TY_CLASS) continue;
    const char *b = builtin_class_of_type(t);
    if (!b) continue;
    int seen = 0;
    for (int k = 0; k < n && !seen; k++) seen = sp_streq(out[k], b);
    if (!seen) out[n++] = b;
  }
  return n;
}

/* Is `name` a method only classes the receiver recv never holds define
   (cls_fact_excludes; a class method, by the class's Class object), one no
   builtin answers, and no class it may hold answers through
   method_missing? */
static int dsend_name_only_outside(Compiler *c, int id, int recv, const char *name) {
  int lo = 0, hi = -1;
  /* (`select` has no arity row, being Kernel's private function too, and an Array answers it) */
  if (builtin_name_below_object(name) || builtin_recv_arity_span(name, &lo, &hi) ||
      cplan_core_method(c, id, CORE_OBJECT, name) >= 0) return 0;
  int any = 0;
  for (int k = 0; k < c->nclasses; k++)
    if (!cls_fact_excludes(c, recv, k) && call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    /* (a class method answers on the class itself, a Class object the
       receiver may hold) */
    int inst = call_target(c, id, k, name, CT_OWN, NULL) >= 0, cls = call_target(c, id, k, name, CT_OWN | CT_CMETHOD, NULL) >= 0;
    if (!inst && !cls) continue;
    if (inst && !cls_fact_excludes(c, recv, k)) return 0;
    /* (and on the Class object of every class under k, which inherits it:
       `[A, C][i]` holds A's and C's Class objects, not Base's, and A.hello
       answers Base's `self.hello`) */
    if (cls)
      for (int j = 0; j < c->nclasses; j++)
        if (is_descendant(c, j, k) && !cls_fact_excludes_class_value(c, recv, j)) return 0;
    any = 1;
  }
  return any;
}

/* The classes the receiver recv may hold that define a method_missing of
   the program's, which CRuby's dispatch calls for a name no method answers,
   into out (up to cap); their count, -1 past cap. *guard is set when the
   receiver may also hold a value of another class, which raises
   NoMethodError for the name instead. */
static int dsend_recv_mm_classes(Compiler *c, int id, int recv, int *out, int cap, int *guard) {
  int n = 0;
  TyKind rt = infer_type(c, recv);
  int obj_cls = ty_is_object(rt) && !dsend_recv_unsettled(c, recv) ? ty_object_class(rt) : -1;
  int obj_core = obj_cls >= 0 ? c->classes[obj_cls].core_slot : -1;
  if (obj_cls >= 0 && (comp_class_is_module(c, &c->classes[obj_cls]) ||
                       obj_core == CORE_OBJECT ||
                       obj_core == CORE_BASIC_OBJECT))
    obj_cls = -1;
  for (int k = 0; k < c->nclasses; k++) {
    if (obj_cls >= 0 && !is_descendant(c, k, obj_cls) &&
        !(obj_core == CORE_MODULE && (c->classes[k].core_slot == CORE_CLASS ||
                                      c->classes[k].core_slot == CORE_CLASS_REOPEN))) continue;
    if (!cls_fact_excludes(c, recv, k) && call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0) {
      if (n >= cap) return -1;
      out[n++] = k;
    }
  }
  *guard = !(ty_is_object(rt) && call_target(c, id, ty_object_class(rt), METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0);
  return n;
}

/* The most arms a computed send keeps with all of a boxed receiver's builtin
   names among them; past it, those the program calls or writes. */
#define DSEND_BUILTIN_ARM_CAP 1024

/* A copy of block blk for one arm of a computed send, its locals its own: each local a scope node of the copy
   declares (its parameters, its body's locals, a nested block's) takes the slot of the copy's scope node
   (nt_slot_name), so the arms' blocks are typed apart. A builtin receiver's arms hand the one block values of
   several kinds (map an element, each_slice an Array, inject two), and shared, its parameter widened to a box that
   the arms which inline the block still read as the element. */
typedef struct { int *from, *to, n, fcap, tcap; } DsendBlkPairs;
static void dsend_blk_pairs(const NodeTable *nt, int o, int n, DsendBlkPairs *p) {
  if (o < 0 || n < 0 || nt_kind(nt, o) != nt_kind(nt, n)) return;
  if (nt_is_block_kind(nt_kind(nt, o)) || nt_kind(nt, o) == NK_LambdaNode) {
    SP_VEC_ENSURE(p->from, p->fcap, p->n + 1, 16);
    SP_VEC_ENSURE(p->to, p->tcap, p->n + 1, 16);
    p->from[p->n] = o; p->to[p->n++] = n;
  }
  NtChildIter io = nt_children(nt, o), in = nt_children(nt, n);
  int co, cn;
  while (nt_child_next(nt, &io, &co) && nt_child_next(nt, &in, &cn)) dsend_blk_pairs(nt, co, cn, p);
}
static void dsend_blk_rekey(Compiler *c, NodeTable *nt, Scope *sc, int id, const DsendBlkPairs *p) {
  if (id < 0) return;
  int d = (int)nt_int(nt, id, "decl", -1);
  const char *nm = d >= 0 ? nt_str(nt, id, "name") : NULL;
  for (int i = 0; nm && i < p->n; i++) {
    if (d != p->from[i] && d != p->to[i]) continue;   /* (the copy's decl may name the copy already) */
    if (nt_slot_minted(nt, nm)) {
      const char *now = nt_slot_name(nt, nt_wname(nt, id), comp_node_tag(c, p->to[i]));
      nt_set_local_name(nt, id, now);
      if (sc) scope_local_intern(sc, now);   /* (a body's local is declared by its frame) */
    }
    nt_node_set_int(nt, id, "decl", p->to[i]);
    break;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch);) dsend_blk_rekey(c, nt, sc, ch, p);
}
/* ...the slots of a numbered block's or lambda's `_1`, `_2`, .. and `it`, which no node declares: listed as n1, n2, ..
   on the block's parameters or the lambda (comp_name_locals), and bound by that list */
static void dsend_blk_numbered(Compiler *c, NodeTable *nt, Scope *sc, int scope) {
  int at = nt_kind(nt, scope) == NK_LambdaNode ? scope : nt_ref(nt, scope, "parameters");
  if (at < 0 || (at != scope && nt_kind(nt, at) != NK_NumberedParametersNode)) return;
  int max = (int)nt_int(nt, at, at == scope ? "numbered_max" : "maximum", 0);
  for (int q = 1; q <= max && q <= 9; q++) {
    char key[8];
    snprintf(key, sizeof key, "n%d", q);
    const char *was = nt_str(nt, at, key);
    if (!was || !nt_slot_minted(nt, was)) continue;
    const char *now = nt_slot_name(nt, nt_slot_written(nt, was), comp_node_tag(c, scope));
    nt_node_set_str(nt, at, key, now);
    if (sc) scope_local_intern(sc, now);
  }
}
int dsend_arm_block(Compiler *c, NodeTable *nt, int blk, Scope *sc) {
  int cp = nt_clone_subtree(nt, blk);
  if (cp < 0) return blk;
  comp_grow_node_arrays(c);
  DsendBlkPairs p = { 0 };
  dsend_blk_pairs(nt, blk, cp, &p);
  for (int i = 0; i < p.n; i++) {
    int to = p.to[i];
    /* (a declaration of its own, not a copy of the source's that shares its slots: local_names_check) */
    if (nt_int(nt, to, "clone_of", -1) >= 0) nt_node_set_int(nt, to, "clone_of", to);
    dsend_blk_numbered(c, nt, sc, to);
    int n = 0;
    const char *const *ls = nt_scope_locals(nt, to, &n);
    if (n <= 0) continue;
    const char **out = sp_xmalloc((size_t)n * sizeof *out);
    for (int j = 0; j < n; j++) {
      const char *w = nt_slot_minted(nt, ls[j]) ? nt_slot_written(nt, ls[j]) : NULL;
      out[j] = w ? nt_slot_name(nt, w, comp_node_tag(c, to)) : ls[j];
    }
    nt_scope_locals_set(nt, to, out, n);
    free(out);
  }
  dsend_blk_rekey(c, nt, sc, cp, &p);
  free(p.from); free(p.to);
  return cp;
}

/* The copy of send id's block blk for its arm of `name`: the one a lowering of the send made before (a relowering
   keeps it, listed on the send as dsend_blk_copies, each marked with its name), else a new one */
static int dsend_arm_block_for(Compiler *c, NodeTable *nt, int id, int blk, const char *name) {
  int n = 0;
  const int *had = nt_arr(nt, id, "dsend_blk_copies", &n);
  for (int i = 0; i < n; i++) {
    const char *hn = nt_str(nt, had[i], "dsend_blk_name");
    if (hn && sp_streq(hn, name)) return had[i];
  }
  int cp = dsend_arm_block(c, nt, blk, comp_scope_of(c, id));
  if (cp == blk) return blk;
  nt_node_set_str(nt, cp, "dsend_blk_name", name);
  nt_arr_append(nt, id, "dsend_blk_copies", cp);
  return cp;
}

/* Is blk a block no call refuses: a literal one, `&nil`, or the method's own block parameter, never assigned? Another
   `&x` may hold what is no Proc, which the call that carries it raises TypeError for. */
static int dsend_block_is_sound(Compiler *c, int id, int blk) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, blk) == NK_BlockNode) return 1;
  int x = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  if (x < 0) return 0;
  if (nt_kind(nt, x) == NK_NilNode) return 1;
  const Scope *sc = comp_scope_of(c, id);
  return nt_kind(nt, x) == NK_LocalVariableReadNode && sc && sc->def_node >= 0 && sc->blk_param && *sc->blk_param &&
         sp_streq(nt_str(nt, x, "name"), sc->blk_param) &&
         !subtree_writes_var(c, nt_ref(nt, sc->def_node, "body"), sc->blk_param, VW_LOCAL) &&
         !an_subtree_param_named(nt, nt_ref(nt, sc->def_node, "body"), sc->blk_param);
}
/* Does a def of the program's spell `name`, itself or through an alias (`alias size= store`)? Not the method made of
   an accessor (register_attr_versions: an attr_accessor a computed send may reach), which takes no block either. */
static int dsend_name_has_def(Compiler *c, const char *name, int depth) {
  if (depth > 8) return 1;
  for (int i = 0; i < c->nscopes; i++)
    if (c->scopes[i].name && sp_streq(c->scopes[i].name, name) && !scope_of_accessor(&c->scopes[i])) return 1;
  for (int k = 0; k < c->nclasses; k++)
    for (int a = 0; a < c->classes[k].naliases; a++)
      if (sp_streq(c->classes[k].alias_new[a], name) && !sp_streq(c->classes[k].alias_old[a], name) &&
          dsend_name_has_def(c, c->classes[k].alias_old[a], depth + 1)) return 1;
  return 0;
}
/* Is `name` a writer's (`size=`) no def of the program's spells, so that it takes no block: an attribute's, a Struct
   member's or a builtin's? Its arm is the plain write, which no lowering makes of a call that carries one. */
int dsend_writer_takes_no_block(Compiler *c, int id, int blk, const char *name) {
  size_t n = strlen(name);
  if (n < 2 || name[n - 1] != '=' || !(name[0] == '_' || isalpha((unsigned char)name[0]) || (name[0] & 0x80))) return 0;
  return dsend_block_is_sound(c, id, blk) && !dsend_name_has_def(c, name, 0);
}
int dsend_writer_has_class_mm(Compiler *c, int id, int recv) {
  if (ty_is_object(infer_type(c, recv))) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (call_target(c, id, k, METHOD_MISSING_NAME, CT_CMETHOD, NULL) >= 0 && !cls_fact_excludes_class_value(c, recv, k)) return 1;
  return 0;
}
static int dsend_writer_drops_block(Compiler *c, int id, int recv, int blk, const char *name) {
  if (!dsend_writer_takes_no_block(c, id, blk, name)) return 0;
  /* (a method_missing the receiver may have, a class's own among them, is given the block of the call it misses) */
  int mm, guard;
  if (dsend_writer_has_class_mm(c, id, recv)) return 0;
  return dsend_recv_mm_classes(c, id, recv, &mm, 1, &guard) == 0;
}

/* Stage 5 of the run-time method table (codegen_dsend.c): a send by a
   run-time name on a value of a builtin class, `store.send(meth, *args,
   &block)` with store a Hash, is a switch over the names it may select,
   each case the method's call, at every site and in every copy of the
   method the site is in (a method_missing has its boxed-name copy as well).
   The program holds that switch once for each builtin class instead, in a
   method of no Ruby name,
     def `__dtb send Hash`(r, m, *a, &b) = r.__send__(m, *a, &b)
   (public_send's its own), and the site becomes its call,
   `__dtb send Hash`(store, meth, *args, &block), which evaluates the
   receiver, the name and the arguments in the order the send does. The
   helper's send has an arm of every name its sites have (and of a name
   that reaches a method_missing holding a site later, dtb_mm_name).
   Only a send that splats its arguments, as a forwarder does, where its
   names reach DTB_AUTO_NAMES or SPINEL_DSEND=table is set at compile time
   (never with SPINEL_DSEND=switch); not one with a literal block (whose
   parameters are typed from the site's arms), keywords or `&.`, not one in
   a class below BasicObject alone (the helper is Object's), and not where
   the program defines one of the names where a builtin value finds it. */
enum { DTB_AUTO_NAMES = 64, DTB_TOP_ARGS = 8 };
/* The same for a send of a computed name on a receiver of no known class, whose arms are every class's names: each
   such site held the whole program's (aasm's LiteralInvoker, six sites of 3,500 arms). Its helper is `__dtb send any`,
   whose own send is lowered as the site's would be (dtb_any), so it takes no list of names. A site whose receiver
   the class facts bound keeps its own, fewer, arms. */
enum { DTB_ANY_NAMES = 256 };
/* (one for the sites that pass a block and one for those that pass none: an arm given a block the site has not is no
   plain write of an attribute, and no plain call of a method that takes none) */
static const char dtb_any_cls[] = "any with block", dtb_any_nb_cls[] = "any";
static int dtb_is_any(const char *cls) { return cls == dtb_any_cls || cls == dtb_any_nb_cls; }
/* (top: the helper of the names only a top-level def answers, dtb_top_route) */
static int dtb_find_helper(Compiler *c, AnDesugarCaches *ad, const char *cls, int pub, int top, int run) {
  for (int i = 0; i < ad->dtb.n; i++)
    if (ad->dtb.v[i].top == top && sp_streq(ad->dtb.v[i].cls, cls) && ad->dtb.v[i].pub == pub) {
      if (run && !c->scopes[ad->dtb.v[i].scope].reachable) {
        c->scopes[ad->dtb.v[i].scope].reachable = 1;
        comp_touch_scope(c->scopes[ad->dtb.v[i].scope].idx);
      }
      return i;
    }
  return -1;
}
static void dtb_invalidate_helper(NodeTable *nt, DtbHelper *d) {
  d->lowered = 0;
  nt_node_set_arr(nt, d->call, "dyn_send_arms", NULL, 0);
  nt_pass_flag_clear(nt, d->call, NT_PF_DYN_SEND_COMPLETE);
}
static int dtb_helper(Compiler *c, const char *cls, const char *sn, int run, int site_recv) {
  AnDesugarCaches *ad = ad_caches(c);
  int pub = sp_streq(sn, "public_send");
  int existing = dtb_find_helper(c, ad, cls, pub, 0, run);
  if (existing >= 0) return existing;
  NodeTable *nt = (NodeTable *)c->nt;
  /* (first of the helper's nodes: a fact is given to a node past those that have one) */
  int rr = cdef_local(nt, "LocalVariableReadNode", "__dtb_r");
  if (dtb_is_any(cls)) cls_fact_same(c, rr, site_recv);
  char hn[128];
  snprintf(hn, sizeof hn, "__dtb %s %s", pub ? "public_send" : "send", cls);
  int def = nt_new_node(nt, "DefNode");
  nt_pass_flag_set(nt, def, NT_PF_DISP_MADE);
  int params = nt_new_node(nt, "ParametersNode");
  int req[2] = { cdef_local(nt, "RequiredParameterNode", "__dtb_r"), cdef_local(nt, "RequiredParameterNode", "__dtb_m") };
  nt_node_set_arr(nt, params, "requireds", req, 2);
  nt_node_set_ref(nt, params, "rest", cdef_local(nt, "RestParameterNode", "__dtb_a"));
  int with_blk = cls != dtb_any_nb_cls;
  if (with_blk) nt_node_set_ref(nt, params, "block", cdef_local(nt, "BlockParameterNode", "__dtb_b"));
  int sp = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, sp, "expression", cdef_local(nt, "LocalVariableReadNode", "__dtb_a"));
  int av[2] = { cdef_local(nt, "LocalVariableReadNode", "__dtb_m"), sp };
  int args = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, args, "arguments", av, 2);
  int ba = with_blk ? nt_new_node(nt, "BlockArgumentNode") : -1;
  if (with_blk) nt_node_set_ref(nt, ba, "expression", cdef_local(nt, "LocalVariableReadNode", "__dtb_b"));
  int call = nt_new_node(nt, "CallNode");
  nt_node_set_ref(nt, call, "receiver", rr);
  nt_node_set_str(nt, call, "name", pub ? "public_send" : "__send__");
  nt_node_set_ref(nt, call, "arguments", args);
  if (with_blk) nt_node_set_ref(nt, call, "block", ba);
  nt_pass_flag_set(nt, call, NT_PF_DTB_INNER);
  if (dtb_is_any(cls)) nt_node_set_int(nt, call, "dtb_any", 1);
  nt_node_set_str(nt, def, "name", hn);
  nt_node_set_ref(nt, def, "receiver", -1);
  nt_node_set_ref(nt, def, "parameters", params);
  nt_node_set_ref(nt, def, "body", cdef_stmts(nt, call));
  nt_node_set_int(nt, def, "send_helper", 1);
  int scope = synth_def_scope(c, -1, hn, def, run);
  SP_VEC_ENSURE(ad->dtb.v, ad->dtb.cap, ad->dtb.n + 1, 8);
  memset(&ad->dtb.v[ad->dtb.n], 0, sizeof ad->dtb.v[ad->dtb.n]);
  ad->dtb.v[ad->dtb.n].call = call; ad->dtb.v[ad->dtb.n].recv = rr;
  ad->dtb.v[ad->dtb.n].cls = cls; ad->dtb.v[ad->dtb.n].pub = pub; ad->dtb.v[ad->dtb.n].scope = scope; ad->dtb.v[ad->dtb.n].name = sp_xstrdup(hn);
  return ad->dtb.n++;
}
/* The helper whose send id is (dtb_inner), -1 for none */
static int dtb_helper_of(Compiler *c, int id) {
  if (!nt_pass_flag(c->nt, id, NT_PF_DTB_INNER)) return -1;
  AnDesugarCaches *ad = ad_caches(c);
  const Scope *sc = comp_scope_of(c, id);
  for (int i = 0; sc && i < ad->dtb.n; i++) if (ad->dtb.v[i].scope == sc->idx) return i;
  return -1;
}
/* Whether the program defines `__send__` at the top level, on an instance,
   or on a class, outside a pass-through `super`: a helper calling
   `r.__send__` would dispatch to the override for a site's Kernel#send. */
static int dtb_dunder_send_defined(Compiler *c) {
  int tmi = comp_name_responder(c, -1, "__send__", 0);
  if (tmi >= 0 && c->scopes[tmi].class_id < 0 && !send_def_just_supers(c, tmi)) return 1;
  for (int side = 0; side < 2; side++) {
    int n;
    const int *rs = comp_name_responders(c, "__send__", side, &n);
    if (rs) {
      for (int i = 0; i < n; i++)
        if (!send_def_just_supers(c, rs[2 * i + 1])) return 1;
    }
    else {
      for (int k = 0; k < c->nclasses; k++) {
        int mi = comp_name_responder(c, k, "__send__", CT_OWN | (side ? CT_CMETHOD : 0));
        if (mi >= 0 && !send_def_just_supers(c, mi)) return 1;
      }
    }
  }
  return 0;
}

/* Does a module define the name again, or does the program undefine a method of it? A call the helper
   makes, lowered after the entries over a module's versions are built and at no point of the load, takes the last of the
   definitions and the undef as made, where the site's own arm asks which is in force. */
static int dtb_name_unshared(Compiler *c, const char *n) {
  int si = an_scopes_named_first(c, n);
  if (si >= 0 && elab_name_has_undef(c, n)) return 1;
  if (!elab_method_replaced(c, n)) return 0;
  for (; si >= 0; si = an_scopes_named_next(c, n, si)) {
    int k = c->scopes[si].class_id;
    if (k >= 0 && k < c->nclasses && comp_class_is_module(c, &c->classes[k])) return 1;
  }
  return 0;
}

/* Does send id (of name sn) on recv, whose arms are the names use[0..nuse), go to its receiver class's helper?
   Rewritten into the helper's call where it does. The helper's own send takes every name its sites have arms of
   (desugar_dynamic_send_inner): a site with a name the helper's send, lowered already, has no arm of keeps its
   own. With ask, only the answer. */
static int dtb_route(Compiler *c, int id, int recv, const char *sn, int computed, char **use, int nuse, int ask) {
  NodeTable *nt = (NodeTable *)c->nt;
  int mode = dsend_env_mode();
  if (mode == 2 || (mode != 1 && nuse < DTB_AUTO_NAMES)) return 0;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode || nt_safe_nav(nt, id) || nt_pass_flag(nt, id, NT_PF_DTB_INNER)) return 0;
  if (!is_send_family(sn)) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  if (argc < 1) return 0;
  int spl = 0;
  for (int k = 0; k < argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode || ak == NK_ForwardingArgumentsNode) return 0;
    if (k == 0 && ak == NK_SplatNode) return 0;
    if (ak == NK_SplatNode) spl = 1;
  }
  /* (a send of a count the site knows keeps its arms: each takes the arguments as written, where the helper's
     splat them) */
  if (!spl) return 0;
  TyKind rt = infer_type(c, recv);
  /* (what its receiver may hold, the helper's send asks too: a class whose method_missing takes a name it has not) */
  /* (a lambda made once the types have settled has a parameter with none yet: it takes any value too) */
  int open = rt == TY_POLY || (rt == TY_UNKNOWN && !g_infer_optimistic);
  int any = computed && open && c->cls_fact &&
            (mode == 1 ? cls_fact_node(c, recv) != NULL : nuse >= DTB_ANY_NAMES && cls_fact_unbounded(c, recv));
  /* (the helper sends with __send__, which one of the receivers may answer itself where the site's `send` is Kernel's) */
  if (any && !sp_streq(sn, "public_send") && dtb_dunder_send_defined(c)) return 0;
  if (!any && (rt == TY_CLASS || ty_is_untyped(rt) || !builtin_class_of_type(rt) || dsend_recv_unsettled(c, recv))) return 0;
  /* (nor an Array of one element type that an instance variable or a call gives: the helper's receiver is a general
     Array, and a copy made for it would take a push in the Array's place, refuse_copied_array_arg. A local is widened) */
  if (!any && (rt == TY_INT_ARRAY || rt == TY_STR_ARRAY || rt == TY_FLOAT_ARRAY) &&
      nt_kind(nt, recv) != NK_LocalVariableReadNode && nt_kind(nt, recv) != NK_ArrayNode) return 0;
  /* (not a name the program defines where a builtin value finds it: a top-level def, a method of a builtin class or
     module it reopens, whose arm on the receiver the helper's send does not make as the site's does) */
  for (int k = 0; k < nuse && !any; k++)
    for (int si = an_scopes_named_first(c, use[k]); si >= 0; si = an_scopes_named_next(c, use[k], si)) {
      int k2 = c->scopes[si].class_id;
      if (comp_scope_is_prelude(c, si) || comp_scope_is_private_helper(c, si)) continue;
      /* (nor a bound Method's wrapper, `__bam_<tag>`, a def of the compiler's no Ruby program names) */
      if (k2 < 0 && c->scopes[si].def_node >= 0 && nt_str(nt, c->scopes[si].def_node, "bam_sym")) continue;
      if (k2 < 0 || k2 >= c->nclasses || is_builtin_reopen(c->classes[k2].name) || core_class_ancestors(c->classes[k2].name))
        return 0;
    }
  for (int k = 0; k < nuse && any; k++) if (dtb_name_unshared(c, use[k])) return 0;
  const char *bcls = !any ? builtin_class_of_type(rt) : blk >= 0 ? dtb_any_cls : dtb_any_nb_cls;
  AnDesugarCaches *ad = ad_caches(c);
  int pub = sp_streq(sn, "public_send");
  for (int i = 0; i < ad->dtb.n && any; i++)
    if (ad->dtb.v[i].cls == bcls && ad->dtb.v[i].pub == pub && cls_fact_idx(c, ad->dtb.v[i].recv) != cls_fact_idx(c, recv) &&
        !(cls_fact_unbounded(c, ad->dtb.v[i].recv) && cls_fact_unbounded(c, recv))) return 0;
  for (int i = 0; i < ad->dtb.n && !any; i++)
    if (ad->dtb.v[i].lowered && sp_streq(ad->dtb.v[i].cls, bcls) && ad->dtb.v[i].pub == pub)
      for (int k = 0; k < nuse; k++) if (!anh_has(&ad->dtb.v[i].names, use[k])) return 0;
  const Scope *site = comp_scope_of(c, id);
  /* (the helper is a method of Object's, which a call in a class below BasicObject alone does not find) */
  if (!site || (site->class_id >= 0 && site->class_id < c->nclasses && class_is_blank_slate(c, site->class_id))) return 0;
  if (ask) return 1;
  int h = dtb_helper(c, bcls, sn, site->reachable, recv);
  for (int k = 0; k < nuse && !any; k++) if (!anh_has(&ad->dtb.v[h].names, use[k])) anh_add(&ad->dtb.v[h].names, sp_xstrdup(use[k]));
  { DtbHelper *d = &ad->dtb.v[h];
    int seen = 0;
    for (int k = 0; k < d->nsites && !seen; k++) seen = d->sites[k] == site->idx;
    if (!seen) { SP_VEC_ENSURE(d->sites, d->csites, d->nsites + 1, 4); d->sites[d->nsites++] = site->idx; } }
  int *nv = sp_xmalloc(sizeof *nv * (size_t)(argc + 1));
  nv[0] = recv;
  for (int k = 0; k < argc; k++) nv[k + 1] = argv[k];
  int na = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, na, "arguments", nv, argc + 1);
  free(nv);
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_str(nt, id, "name", ad->dtb.v[h].name);
  nt_node_set_ref(nt, id, "arguments", na);
  nt_set_ignore_visibility(nt, id, 1);
  cplan_ver_pin(c, id, ad->dtb.v[h].scope);
  comp_grow_node_arrays(c);
  return 1;
}

/* A few names that no helper may send (dtb_name_unshared) kept every name of the program at the site. Send id becomes
     m == :to_s ? r.send(m, *a, &b) : <helper>(r, m, *a, &b)
   whose first send has arms of those names alone (dtb_kept, one to a line). r and m are read twice: m a local that
   holds a Symbol, r without a side effect. */
enum { DTB_KEPT_NAMES = 16 };
static int dtb_route_most(Compiler *c, int id, int recv, const char *sn, int computed, char **use, int nuse) {
  NodeTable *nt = (NodeTable *)c->nt;
  int argc = 0, kept[DTB_KEPT_NAMES], nk = 0, nl = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  if (!computed || argc < 1 || recv < 0 || nuse < 2 || nt_kind(nt, argv[0]) != NK_LocalVariableReadNode ||
      infer_type(c, argv[0]) != TY_SYMBOL || subtree_has_side_effect(c, recv)) return 0;
  char **left = sp_xmalloc(sizeof *left * (size_t)nuse);
  for (int k = 0; k < nuse && nk <= DTB_KEPT_NAMES; k++) {
    if (!dtb_name_unshared(c, use[k])) left[nl++] = use[k];
    else if (strchr(use[k], '\n')) { free(left); return 0; }   /* (dtb_kept lists the names one to a line) */
    else if (nk++ < DTB_KEPT_NAMES) kept[nk - 1] = k;
  }
  if (!nk || nk > DTB_KEPT_NAMES || !nl || !dtb_route(c, id, recv, sn, computed, left, nl, 1)) { free(left); return 0; }
  int base = nt->count;
  /* (first of the nodes made: a fact is given to a node past those that have one) */
  int own = nt_clone_subtree(nt, id), test = -1;
  cls_fact_same(c, nt_ref(nt, own, "receiver"), recv);
  Buf names = {0};
  for (int k = 0; k < nk; k++) {
    const char *nm = use[kept[k]];
    comp_sym_intern(c, nm);
    buf_printf(&names, "%s\n", nm);
    /* (the name may be a String by the last round of the types) */
    int as[2] = { ast_sym(nt, nm), ast_str(nt, nm) };
    for (int i = 0; i < 2; i++) {
      int is = ast_call(nt, nt_clone_subtree(nt, argv[0]), "==", ast_args(nt, &as[i], 1));
      nt_mark_builtin_call(nt, is);
      if (test < 0) { test = is; continue; }
      int either = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, either, "left", test);
      nt_node_set_ref(nt, either, "right", is);
      test = either;
    }
  }
  nt_node_set_str(nt, own, "dtb_kept", names.p);
  free(names.p);
  int most = nt_new_node(nt, "CallNode"), blk = nt_ref(nt, id, "block");
  nt_node_set_ref(nt, most, "receiver", recv);
  nt_node_set_str(nt, most, "name", sn);
  nt_node_set_ref(nt, most, "arguments", nt_ref(nt, id, "arguments"));
  if (blk >= 0) nt_node_set_ref(nt, most, "block", blk);
  nt_set_ignore_visibility(nt, most, nt_ignore_visibility(nt, id));
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &most, 1));
  nt_node_set_ref(nt, ifn, "predicate", test);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &own, 1));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, &ifn, 1));
  comp_stamp_nodes_from(c, base, id);
  comp_grow_node_arrays(c);
  dtb_route(c, most, recv, sn, computed, left, nl, 0);
  free(left);
  return 1;
}

/* A name that reaches method_missing mi only now (mm_relower_sends): the helper a send of mi went to takes it too,
   and its send lowers again with it. */
void dtb_mm_name(Compiler *c, int mi, const char *nm) {
  NodeTable *nt = (NodeTable *)c->nt;
  AnDesugarCaches *ad = ad_caches(c);
  for (int i = 0; i < ad->dtb.n; i++) {
    DtbHelper *d = &ad->dtb.v[i];
    int at = 0;
    for (int k = 0; k < d->nsites && !at; k++) at = d->sites[k] == mi;
    if (!at || anh_has(&d->names, nm) || nt_int(nt, d->call, "dyn_send_no_lit_relower", 0)) continue;
    anh_add(&d->names, sp_xstrdup(nm));
    if (!d->lowered) continue;
    dtb_invalidate_helper(nt, d);
  }
}

/* is nm a line of list, names one to a line? */
static int dsend_line_listed(const char *list, const char *nm) {
  size_t n = strlen(nm);
  for (const char *q = list; q && *q; ) {
    const char *e = strchr(q, '\n');
    size_t len = e ? (size_t)(e - q) : strlen(q);
    if (len == n && !strncmp(q, nm, n)) return 1;
    q = e ? e + 1 : NULL;
  }
  return 0;
}
/* may the receiver recv hold a class object of the program's? */
static int dsend_may_hold_class(Compiler *c, int recv) {
  for (int k = 0; k < c->nclasses; k++)
    if (!c->classes[k].is_native_class && !cls_fact_excludes_class_value(c, recv, k)) return 1;
  return 0;
}
/* A send by a slice (`n[2..]`, `$1`) to a receiver a computed name has no
   arms for, a class or a Proc in a parameter (or by a block's parameter, over
   a list that holds a built name): from here on its name is read
   as an element of a table, whose arms are the program's literals. Not while
   the receiver's type may still change. */
static int dsend_slice_as_element(Compiler *c, int id, int name) {
  if (g_infer_optimistic || nt_int(c->nt, id, "dsend_slice_element", 0)) return 0;
  nt_node_set_int((NodeTable *)c->nt, id, "dsend_slice_element", 1);
  if (!an_send_computes_name(c, id, name)) return 1;
  nt_node_set_int((NodeTable *)c->nt, id, "dsend_slice_element", 0);
  return 0;
}
/* Is send id's computed name a slice, which may be read as an element? With strict, a name from outside the program's
   text (ARGV, a list a block walks) is none: its literals hold it only by chance. */
static int dsend_name_is_slice(Compiler *c, int name, int strict) {
  int held = c->send_slices_read;
  c->send_slices_read = strict ? 2 : 1;
  int slice = !an_send_name_is_computed(c, name);
  c->send_slices_read = held;
  return slice;
}
/* Does send id spread a list whose elements have one type, which a parameter
   of some arm may not take, or, on an object of class cls (-1 for another
   receiver), any list where an attribute is among own, n names, whose arm
   takes no splat? */
static int dsend_splat_unfit(Compiler *c, int id, int cls, char **own, int n) {
  int an, splat = 0;
  const int *av = nt_call_args(c->nt, id, &an);
  for (int k = 1; k < an; k++) {
    if (nt_kind(c->nt, av[k]) != NK_SplatNode) continue;
    int list = nt_ref(c->nt, av[k], "expression");
    TyKind lt = list >= 0 ? infer_type(c, list) : TY_POLY_ARRAY;
    if (lt != TY_POLY_ARRAY && lt != TY_POLY) return 1;
    splat = 1;
  }
  for (int k = 0; k < n && splat && cls >= 0; k++) {
    size_t l = strlen(own[k]);
    if (call_attr_target(c, id, cls, own[k], CT_ATTR, NULL)) return 1;
    if (l < 2 || own[k][l - 1] != '=') continue;
    own[k][l - 1] = 0;
    int w = call_attr_target(c, id, cls, own[k], CT_ATTR | CT_WRITER, NULL);
    own[k][l - 1] = '=';
    if (w) return 1;
  }
  return 0;
}
/* Has some class a class method nm of its own? Asked of the classes once
   for a name while the pass runs. */
static int dsend_cmethod_named(Compiler *c, int id, const char *nm) {
  dsn_memo_sync(c);
  if (anh_has(&c->dsn.cm_yes, nm)) return 1;
  if (anh_has(&c->dsn.cm_no, nm)) return 0;
  int has = 0;
  for (int j = 0; j < c->nclasses && !has; j++) has = call_target(c, id, j, nm, CT_OWN | CT_CMETHOD, NULL) >= 0;
  anh_add(has ? &c->dsn.cm_yes : &c->dsn.cm_no, sp_xstrdup(nm));
  return has;
}
/* Does a class method of the program's not take a send's nrest arguments,
   where a builtin's method of its name does? The builtin's arm raises
   NoMethodError for the class, where the literals' arms raise its
   ArgumentError. own: the program's names, n of them. */
static int dsend_cmethod_arity_hidden(Compiler *c, int id, char **own, int n, int nrest) {
  for (int k = 0; k < n; k++) {
    int lo = 0, hi = -1;
    if (!builtin_recv_arity_span(own[k], &lo, &hi) || nrest < lo || (hi >= 0 && nrest > hi) ||
        !dsend_defined_arity_excludes(c, own[k], nrest)) continue;
    if (dsend_cmethod_named(c, id, own[k])) return 1;
  }
  return 0;
}
/* The names of the program's private top-level defs that nothing else
   answers: no class's or module's method, attribute or alias, and no
   builtin. (One a word makes public answers public_send by its receiver.)
   Listed once for a run of the pass, while no scope or class is added. */
static void dtop_drop(ANameHash *h, const char *nm) {
  if (nm && !anh_has(h, nm)) anh_add(h, sp_xstrdup(nm));
}
static const ANameHash *dtop_names(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  if (ad->dtop.on && ad->dtop.nscopes == c->nscopes && ad->dtop.nclasses == c->nclasses) return &ad->dtop.names;
  anh_free_owned(&ad->dtop.names);
  memset(&ad->dtop, 0, sizeof ad->dtop);
  ad->dtop.on = 1; ad->dtop.nscopes = c->nscopes; ad->dtop.nclasses = c->nclasses;
  ANameHash other = {0};
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].class_id >= 0 || c->scopes[s].is_cmethod) {
      dtop_drop(&other, c->scopes[s].name);
      if (c->scopes[s].shadow) dtop_drop(&other, c->scopes[s].shadow_user);
    }
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->nreaders; i++) dtop_drop(&other, ci->readers[i]);
    for (int i = 0; i < ci->nsg_readers; i++) dtop_drop(&other, ci->sg_readers[i]);
    for (int i = 0; i < ci->nwriters; i++) { char *w = setter_name_of(ci->writers[i]); dtop_drop(&other, w); free(w); }
    for (int i = 0; i < ci->nsg_writers; i++) { char *w = setter_name_of(ci->sg_writers[i]); dtop_drop(&other, w); free(w); }
    for (int i = 0; i < ci->naliases; i++) dtop_drop(&other, ci->alias_new[i]);
  }
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->class_id >= 0 || sc->is_cmethod || !sc->name || sc->shadow || sc->def_node < 0 ||
        nt_pass_flag(c->nt, sc->def_node, NT_PF_DISP_MADE) || anh_has(&ad->dtop.names, sc->name) || anh_has(&other, sc->name)) continue;
    if (name_is_synth_method(c, sc->name) || dsend_builtin_name(c, sc->name) || cplan_top_name_reads_class_self(c, sc->name) ||
        !elab_main_always_private(c, sc->name)) continue;
    anh_add(&ad->dtop.names, sp_xstrdup(sc->name));
  }
  anh_free_owned(&other);
  return &ad->dtop.names;
}

/* The helper of the names in dtop for sends of these argument types,
     def `__dtb send top/2 <types>`(r, m, a0, a1) = r.__send__(m, a0, a1)
   made at the first. */
static int dtb_top_helper(Compiler *c, const char *key, int pub, int nrest, int run) {
  AnDesugarCaches *ad = ad_caches(c);
  int existing = dtb_find_helper(c, ad, key, pub, 1, run);
  if (existing >= 0) return existing;
  NodeTable *nt = (NodeTable *)c->nt;
  char hn[256], an[16];
  snprintf(hn, sizeof hn, "__dtb %s %s", pub ? "public_send" : "send", key);
  int def = nt_new_node(nt, "DefNode"), params = nt_new_node(nt, "ParametersNode"), call = nt_new_node(nt, "CallNode");
  int args = nt_new_node(nt, "ArgumentsNode"), req[2 + DTB_TOP_ARGS], av[1 + DTB_TOP_ARGS];
  req[0] = cdef_local(nt, "RequiredParameterNode", "__dtb_r");
  req[1] = cdef_local(nt, "RequiredParameterNode", "__dtb_m");
  av[0] = cdef_local(nt, "LocalVariableReadNode", "__dtb_m");
  for (int k = 0; k < nrest; k++) {
    snprintf(an, sizeof an, "__dtb_a%d", k);
    req[k + 2] = cdef_local(nt, "RequiredParameterNode", an);
    av[k + 1] = cdef_local(nt, "LocalVariableReadNode", an);
  }
  nt_pass_flag_set(nt, def, NT_PF_DISP_MADE);
  nt_node_set_arr(nt, params, "requireds", req, nrest + 2);
  nt_node_set_arr(nt, args, "arguments", av, nrest + 1);
  nt_node_set_ref(nt, call, "receiver", cdef_local(nt, "LocalVariableReadNode", "__dtb_r"));
  nt_node_set_str(nt, call, "name", pub ? "public_send" : "__send__");
  nt_node_set_ref(nt, call, "arguments", args);
  nt_pass_flag_set(nt, call, NT_PF_DTB_INNER);
  nt_node_set_str(nt, def, "name", hn);
  nt_node_set_ref(nt, def, "receiver", -1);
  nt_node_set_ref(nt, def, "parameters", params);
  nt_node_set_ref(nt, def, "body", cdef_stmts(nt, call));
  /* (the program calls it from its first statement on: its calls meet the defs as those of a method written there) */
  int n0 = 0, stmts = prog_root_stmts(c, 0);
  const int *first = stmts >= 0 ? nt_arr(nt, stmts, "body", &n0) : NULL;
  if (n0 > 0) nt_origin_set(nt, def, first[0], 'r', 0);
  int scope = synth_def_scope(c, -1, hn, def, run);
  SP_VEC_ENSURE(ad->dtb.v, ad->dtb.cap, ad->dtb.n + 1, 8);
  ad->dtb.v[ad->dtb.n] = (DtbHelper){ .cls = sp_xstrdup(key), .pub = pub, .scope = scope, .call = call, .top = 1, .name = sp_xstrdup(hn) };
  return ad->dtb.n++;
}

/* The key of the helper a computed send may use, its argument types as text; 0 for a send of another form. */
static int dtb_top_key(Compiler *c, int id, int recv, const char *sn, const int *argv, int argc, char *key, size_t cap) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (argc - 1 > DTB_TOP_ARGS || nt_safe_nav(nt, id) || nt_pass_flag(nt, id, NT_PF_DTB_INNER) || nt_ref(nt, id, "block") >= 0 ||
      nt_int(nt, id, "method_call", 0) || nt_int(nt, id, "reduce_send", 0)) return 0;
  if (!is_send_family(sn)) return 0;
  const Scope *site = comp_scope_of(c, id);
  if (!site || (site->class_id >= 0 && site->class_id < c->nclasses && class_is_blank_slate(c, site->class_id)) ||
      (site->class_id < 0 && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode))) return 0;
  TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_CLASS;
  if (rt != TY_CLASS && !(ty_is_object(rt) && !class_is_blank_slate(c, ty_object_class(rt)))) return 0;
  size_t len = (size_t)snprintf(key, cap, "top/%d%s", argc - 1, sp_streq(sn, "public_send") ? "p" : "");
  for (int k = 0; k < argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (nt_is_nonpos_arg_kind(ak) || ak == NK_ForwardingArgumentsNode) return 0;
    TyKind at = infer_type(c, argv[k]);
    int num = at == TY_INT || at == TY_FLOAT;
    if (k > 0 && !num && (nt_is_str_or_sym_kind(ak) || nt_is_const_ref_kind(ak) || !(at == TY_STRING || at == TY_POLY || ty_is_object(at)))) return 0;
    if (k == 0 && !(at == TY_STRING || at == TY_SYMBOL || at == TY_POLY || at == TY_UNKNOWN)) return 0;
    if (k > 0) len += (size_t)snprintf(key + len, cap - len, " %d", (int)at);
    if (len >= cap) return 0;
  }
  return 1;
}
/* Is there another such send without arms? One send alone keeps its own. */
static int dtop_shared(Compiler *c, const char *key) {
  AnDesugarCaches *ad = ad_caches(c);
  if (!ad->dtopk.on) {
    const NodeTable *nt = c->nt;
    int *calls, n = an_calls_named_any(c, send_family_names, nt->count, &calls);
    ad->dtopk.on = 1;
    for (int i = 0; i < n; i++) {
      char k[160];
      int argc = 0, da = 0;
      const int *argv = nt_call_args(nt, calls[i], &argc);
      nt_arr(nt, calls[i], "dyn_send_arms", &da);
      if (argc < 1 || da > 0 || nt_is_str_or_sym_kind(nt_kind(nt, argv[0])) || nt_int(nt, calls[i], "dyn_arm", 0) ||
          !dtb_top_key(c, calls[i], nt_ref(nt, calls[i], "receiver"), nt_str(nt, calls[i], "name"), argv, argc, k, sizeof k)) continue;
      int at = anh_find(&ad->dtopk.keys, k);
      if (at < 0) {
        at = ad->dtopk.keys.n;
        anh_add(&ad->dtopk.keys, sp_xstrdup(k));
        SP_VEC_ENSURE(ad->dtopk.n, ad->dtopk.cap, at + 1, 8);
        ad->dtopk.n[at] = 0;
      }
      ad->dtopk.n[at]++;
    }
    free(calls);
  }
  int at = anh_find(&ad->dtopk.keys, key);
  if (at >= 0 && ad->dtopk.n[at] > 1) return 1;
  for (int i = 0; i < ad->dtb.n; i++) if (ad->dtb.v[i].top && sp_streq(ad->dtb.v[i].cls, key)) return 1;
  return 0;
}
static void dtop_shared_reset(Compiler *c) {
  AnDesugarCaches *ad = ad_caches(c);
  anh_free_owned(&ad->dtopk.keys);
  ad->dtopk.on = 0;
}
/* A send on an object or a class of the program's reaches each top-level
   def, a private method of Object's, and had an arm of each at its site: K
   sends in a program of K defs made K * K. Those names (dtop) go to one
   helper for the sends of the same argument types, and the site's switch
   calls it in its default (dtb_top_arm). use[0..*nuse) is then rewritten
   to a list, *kept, of the names the site keeps. The helper, or -1: under
   DTB_AUTO_NAMES of them, a send with a block, a splat or keywords, an
   argument written as a literal other than a number (an arm may read it),
   or one of a type an arm reads by its form. */
static int dtb_top_route(Compiler *c, int id, int recv, const char *sn, const int *argv, int argc, char ***use, int *nuse, char ***kept) {
  NodeTable *nt = (NodeTable *)c->nt;
  int mode = dsend_env_mode();
  if (mode == 2 || (mode != 1 && *nuse < DTB_AUTO_NAMES) || argc - 1 > DTB_TOP_ARGS) return -1;
  if (!sp_streq(sn, "public_send") && dtb_dunder_send_defined(c)) return -1;
  char key[160];
  if (recv < 0 || !dtb_top_key(c, id, recv, sn, argv, argc, key, sizeof key)) return -1;
  if (mode != 1 && !dtop_shared(c, key)) return -1;
  const ANameHash *top = dtop_names(c);
  int moved = 0;
  for (int k = 0; k < *nuse; k++) moved += anh_has(top, (*use)[k]);
  if (!moved || (mode != 1 && moved < DTB_AUTO_NAMES)) return -1;
  int h = dtb_top_helper(c, key, sp_streq(sn, "public_send"), argc - 1, comp_scope_of(c, id)->reachable);
  DtbHelper *d = &ad_caches(c)->dtb.v[h];
  char **left = sp_xmalloc(sizeof *left * (size_t)*nuse);
  int nl = 0, grew = 0;
  for (int k = 0; k < *nuse; k++) {
    if (!anh_has(top, (*use)[k])) { left[nl++] = (*use)[k]; continue; }
    if (anh_has(&d->names, (*use)[k])) continue;
    anh_add(&d->names, sp_xstrdup((*use)[k]));
    grew = 1;
  }
  if (grew && d->lowered) dtb_invalidate_helper(nt, d);
  *use = *kept = left; *nuse = nl;
  return h;
}
/* The site's arm with no name for helper h: `<helper>(recv, name.to_sym, *rest)`, the switch's default. */
static int dsend_call_args(NodeTable *nt, const int *lead, int nlead, const int *rest, int nrest);
static int dtb_top_arm(Compiler *c, int id, int recv, int h, const int *rest, int nrest) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ts = nt_new_node(nt, "CallNode"), call = nt_new_node(nt, "CallNode");
  int n; const int *av = nt_call_args(nt, id, &n);
  nt_node_set_str(nt, ts, "name", "to_sym");
  nt_node_set_ref(nt, ts, "receiver", av[0]);
  nt_node_set_int(nt, ts, "dsend_send", id + 1);
  nt_pass_flag_set(nt, ts, NT_PF_MM_SPLIT);
  int lead[2] = { recv, ts }, na = dsend_call_args(nt, lead, 2, rest, nrest);
  nt_node_set_ref(nt, call, "receiver", -1);
  nt_node_set_str(nt, call, "name", ad_caches(c)->dtb.v[h].name);
  nt_node_set_ref(nt, call, "arguments", na);
  nt_node_set_int(nt, call, "dsend_top", 1);
  nt_set_ignore_visibility(nt, call, 1);
  return call;
}

static void dsend_anh_absorb(ANameHash *dst, char **names, int n) {
  for (int k = 0; k < n; k++) {
    if (!anh_has(dst, names[k])) anh_add(dst, names[k]);
    else free(names[k]);
  }
  free(names);
}

static int dsend_has_pending_site(Compiler *c, const NodeTable *nt, int n0, int **out_calls, int *out_ncalls) {
  int *calls = NULL, ncalls = an_calls_named_any(c, send_family_names, n0, &calls);
  int found = 0;
  for (int qi = 0; qi < ncalls && !found; qi++) {
    int id = calls[qi];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !is_send_family(nm)) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (send_family_user_answers(c, id, recv, nm)) continue;
    int is_sock = sp_streq(nm, "send") && recv >= 0 && sp_feature_required("socket");
    TyKind rt = is_sock ? infer_type(c, recv) : TY_UNKNOWN;
    if (is_sock && (rt == TY_IO || socket_send_untyped(nt, id, rt))) continue;
    int dn = 0; nt_arr(nt, id, "dyn_send_arms", &dn);
    if (dn > 0) continue;
    int a = nt_ref(nt, id, "arguments");
    if (a < 0) continue;
    int ac = 0; const int *av = nt_arr(nt, a, "arguments", &ac);
    if (ac < 1 || !av) continue;
    NodeKind a0_k = nt_kind(nt, av[0]);
    if (nt_is_str_or_sym_kind(a0_k) && !(is_sock && socket_send_boxed(c, nt, id, rt)))
      continue;
    found = 1;
  }
  if (found) { *out_calls = calls; *out_ncalls = ncalls; return 1; }
  free(calls);
  return 0;
}

/* May a call by a name the program does not write as a call's reach method owner: a literal that spells it (a send, a
   Method, an alias, a list of names), a call the run time, a C extension or a script makes, a super, or a send of a
   computed name to an object that may answer it? */
static int dsend_called_unseen(Compiler *c, const Scope *owner) {
  const NodeTable *nt = c->nt;
  const char *m = owner->name;
  if (c->dsn.foreign || anh_has(&c->dsn.lits, m) || anh_has(&c->dsn.handed, m) || bop_runtime_callback(m) ||
      builtin_core_method_name(m) || core_class_value_name_any(m)) return 1;
  for (int i = 0; i < c->dsn.nby_name; i++) {
    int id = c->dsn.by_name[i], an = 0;
    const int *av = nt_call_args(nt, id, &an);
    unsigned waits = c->send_name_waits;
    int computed = an > 0 && an_send_name_is_computed(c, av[0]);
    if (!computed && waits != c->send_name_waits) return 1;   /* (not known yet) */
    if (!computed || !dsend_may_spell(c, av[0], m, 0)) continue;
    /* (self's own names: the method is no method of self's class, nor of one below it) */
    int r = nt_ref(nt, id, "receiver");
    const Scope *ss = r < 0 || nt_kind(nt, r) == NK_SelfNode ? comp_scope_of(c, id) : NULL;
    if (!ss || !ss->name || ss->class_id < 0 || ss->is_cmethod || !is_send_family(nt_str(nt, id, "name")) ||
        comp_class_is_module(c, &c->classes[ss->class_id]) || dsend_self_may_define(c, id, m)) return 1;
  }
  return 0;
}
/* The names a method's parameter arg can hold, where every call that reaches the method is one the program writes and
   hands it a literal: `_read_data(io, :gets)` beside `_read_data(io, :read, n)`, whose `io.__send__(method, *rest)`
   had an arm of each name the program spells. */
static int dsend_param_names(Compiler *c, int arg, char ***names, int *n) {
  const NodeTable *nt = c->nt;
  *names = NULL; *n = 0;
  const char *vn = arg >= 0 && nt_kind(nt, arg) == NK_LocalVariableReadNode ? nt_str(nt, arg, "name") : NULL;
  int si = vn ? c->nscope[arg] : -1;
  if (si < 0 || si >= c->nscopes) return 0;
  const Scope *sc = &c->scopes[si];
  if (!sc->name || sc->def_node < 0 || sc->shadow || strchr(sc->name, '#') || !strncmp(sc->name, "__", 2) ||
      is_initialize_name(sc->name)) return 0;
  int ps = nt_ref(nt, sc->def_node, "parameters"), nr = 0, pi = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &nr) : NULL;
  while (pi < nr && !(nt_kind(nt, req[pi]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, req[pi], "name"), vn))) pi++;
  if (pi >= nr) return 0;
  int body = nt_ref(nt, sc->def_node, "body"), cap = 0, ok = 1;
  if (subtree_writes_var(c, body, vn, VW_LOCAL) || an_subtree_param_named(nt, body, vn)) return 0;
  ANameHash seen; memset(&seen, 0, sizeof seen);
  for (int id = an_calls_named_first(c, sc->name); ok && id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode || !sp_streq(nt_str(nt, id, "name"), sc->name)) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    for (int k = 0; ok && k <= pi && k < an; k++) ok = !nt_is_nonpos_arg_kind(nt_kind(nt, av[k]));
    if (!ok || an <= pi) continue;   /* (too few raise at the call) */
    /* (a Symbol: the method may change a String it is handed) */
    const char *v = nt_kind(nt, av[pi]) == NK_SymbolNode ? nt_str(nt, av[pi], "value") : NULL;
    ok = v && *v && dsend_method_name_shaped(v) && !lr_name_makes_code(v);
    if (ok) dsend_add_name(names, n, &cap, &seen, v);
  }
  anh_free(&seen);
  if (ok && *n && !dsend_called_unseen(c, sc)) return 1;
  dsend_free_names(*names, *n);
  *names = NULL; *n = 0;
  return 0;
}
/* ...for the send id, noted for dsend_param_names_again */
static int dsend_param_names_of(Compiler *c, int id, int arg, char ***names, int *n) {
  if (!dsend_param_names(c, arg, names, n)) return 0;
  int at = 0;
  while (at < c->dsn.nby_param && c->dsn.by_param[at].id != id) at++;
  if (at == c->dsn.nby_param) {
    SP_VEC_ENSURE(c->dsn.by_param, c->dsn.by_param_cap, at + 1, 8);
    c->dsn.nby_param++;
  }
  c->dsn.by_param[at].id = id; c->dsn.by_param[at].n = *n;
  return 1;
}
/* A body left out of the analysis till a call reached it (an_reach_park) may hand one of those methods another name,
   or reach it another way: once some were taken back in, a send whose names are more now is lowered again. */
static void dsend_param_names_again(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int woken = an_reach_woken();
  if (woken == c->dsn.woken) return;
  c->dsn.woken = woken;
  if (!c->dsn.nby_param) return;
  dsn_unseen_build(c);
  for (int i = 0; i < c->dsn.nby_param; i++) {
    int id = c->dsn.by_param[i].id, an = 0, dn = 0, n = 0;
    const int *av = nt_call_args(nt, id, &an);
    const int *arms = nt_arr(nt, id, "dyn_send_arms", &dn);
    char **names = NULL;
    if (an < 1 || dn < 1) continue;
    int same = dsend_param_names(c, dsend_name_local(c, av[0]), &names, &n) && n == c->dsn.by_param[i].n;
    dsend_free_names(names, n);
    if (!same) dsend_arms_again(nt, id, arms, dn, NULL);
  }
}

typedef struct {
  int id, recv, splat_src, splat_kwh;
  const char *nm;
  char *sock_name;
  int nrest, rest[64], rest_variadic;
  int computed, fwd_name;
  int class_recv, obj_recv, builtin_recv, nprog, no_lit_relower;
  int self_any_side;   /* no arm left without self's class methods: count them too, an arm that raises */
  unsigned class_only;
  int sblk, blk_by_name, bi_blk;
  TyKind drt;
  int mmk[16], nmmk, cmmk, mm_guard;
  char **own; int nown;
  char **use; int nuse;
} DsendSite;
/* Does no method of the program's named cn take the send's arguments, so that the name needs no arm? A receiver that may
   be a builtin value needs it where the builtin's method takes them: beside a top-level `def size(a)`,
   `"abc".public_send(m)` is String's size. (Not a name of a class method's: dsend_cmethod_arity_hidden.) */
static int dsend_arity_excludes_arm(Compiler *c, const DsendSite *st, const char *cn) {
  if (!dsend_self_arity_excludes(c, st->id, st->recv, cn, st->nrest, st->self_any_side)) return 0;
  int lo = 0, hi = -1;
  if (st->recv < 0 || st->class_recv >= 0 || st->obj_recv >= 0 || !builtin_recv_arity_span(cn, &lo, &hi) ||
      st->nrest < lo || (hi >= 0 && st->nrest > hi)) return 1;
  TyKind rt = infer_type(c, st->recv);
  return rt == TY_CLASS || ty_is_object(rt) || dsend_cmethod_named(c, st->id, cn);
}

/* Non-computed send: select candidates from spelled literals, narrow to local/
   method_missing literal sets when arity fits, and prioritize receiver answers
   above the 256-arm cap. */
static void dsend_pick_literal_candidates(Compiler *c, NodeTable *nt, DsendSite *st, int arg0,
                                          char **cand, int ncand, char **lits, char **picked,
                                          DsendMmBlocks *mm_blocks, const char *held[16], int *nheld_io) {
  int nlit = 0;
  /* (a name made of a few literals alone, `f ? :a : :b`, is one of them: sent_literal_names) */
  const char *only[8];
  int nonly = sent_literal_names(nt, arg0, only, 0, 8);
  for (int q = 0; q < nonly; q++) if (lr_name_makes_code(only[q])) nonly = -1;   /* (a name that hands back code: as before) */
  for (int k = 0; k < ncand; k++) {
    int in = nonly < 0;
    for (int q = 0; q < nonly && !in; q++) in = sp_streq(only[q], cand[k]);
    if (in && anh_has(&c->dsn.lits, cand[k])) lits[nlit++] = cand[k];
  }
  st->use = lits; st->nuse = nlit;
  int nl = dsend_name_local(c, arg0);
  if (dsend_local_names(c, nl, &st->own, &st->nown) ||
      (mm_blocks->known = dsend_mm_param_names(c, nl, &st->own, &st->nown, mm_blocks)) ||
      dsend_param_names_of(c, st->id, nl, &st->own, &st->nown)) {
    if (st->fwd_name && !cls_fact_unbounded(c, st->recv)) {
      ANameHash held_names = {0};
      for (int k = 0; k < c->nclasses; k++) {
        if (comp_class_is_module(c, &c->classes[k]) || cls_fact_excludes(c, st->recv, k)) continue;
        char **kn = NULL; int nk = dsend_receiver_names(c, k, 0, &kn);
        dsend_anh_absorb(&held_names, kn, nk);
      }
      int w = 0;
      for (int k = 0; k < st->nown; k++) {
        if (!anh_has(&held_names, st->own[k]) && dsend_name_only_outside(c, st->id, st->recv, st->own[k])) free(st->own[k]);
        else st->own[w++] = st->own[k];
      }
      st->nown = w;
      anh_free_owned(&held_names);
    }
    /* (a splat among the arguments may hold any number of them) */
    int sn = 0, fits = st->splat_src >= 0;
    const int *sv = nt_call_args(nt, st->id, &sn);
    for (int k = 1; k < sn && !fits; k++) fits = nt_kind(nt, sv[k]) == NK_SplatNode;
    for (int k = 0; k < st->nown && !fits; k++) fits = !dsend_arity_excludes_arm(c, st, st->own[k]);
    if (fits) { st->use = st->own; st->nuse = st->nown; }
    else { dsend_free_names(st->own, st->nown); st->own = NULL; st->nown = 0; }
  }
  if (st->use == lits && nlit > 256) {
    int npick = 0;
    int first = (int)nt_int(nt, st->id, "dsend_first_type", 0);
    TyKind rt = first ? (TyKind)(first - 1) : infer_type(c, st->recv);
    ANameHash answers = {0};
    dsend_param_literals(c, st->splat_src >= 0 ? dsend_name_local(c, st->splat_src) : dsend_name_local(c, arg0), st->splat_src >= 0, &answers);
    int bl = nt_ref(nt, st->id, "block");
    if (bl < 0 || (nt_kind(nt, bl) == NK_BlockNode && nt_ref(nt, bl, "parameters") < 0))
      dsend_expr_literals(nt, arg0, &answers, 0);
    const ANameHash *all_seen = NULL, *all_any = NULL; char **all = NULL; int nall = 0;
    if (ty_is_object(rt)) {
      char **rn = NULL; int nrn = dsend_receiver_names(c, ty_object_class(rt), 1, &rn);
      dsend_anh_absorb(&answers, rn, nrn);
    }
    else if (builtin_class_of_type(rt) || ty_is_untyped(rt)) {
      const char *bh[16]; int nbh = 0;
      if (builtin_class_of_type(rt)) bh[nbh++] = builtin_class_of_type(rt);
      else {
        if (*nheld_io < 0) *nheld_io = dsend_poly_builtin_classes(c, held, 16);
        for (int k = 0; k < *nheld_io; k++) {
          int core = builtin_core_class_slot(held[k]);
          if (core < 0 || cls_fact_may_hold_builtin(c, st->recv, core)) bh[nbh++] = held[k];
        }
      }
      for (int k = 0; k < nbh; k++) {
        char **bn = NULL; int nbn = 0, bcap = 0; ANameHash bs = {0};
        dsend_add_builtin_names(c, bh[k], &bn, &nbn, &bcap, &bs);
        dsend_anh_absorb(&answers, bn, nbn);
        anh_free(&bs);
      }
    }
    if (!ty_is_object(rt) && ty_is_untyped(rt) && !dsn_all_names(c, &all, &nall, &all_seen, &all_any))
      for (int d = 0; d < c->nclasses; d++) {
        if (comp_class_is_module(c, &c->classes[d])) continue;
        char **rn = NULL; int nrn = dsend_receiver_names(c, d, 0, &rn);
        dsend_anh_absorb(&answers, rn, nrn);
      }
    for (int k = 0; k < nlit; k++)
      if (anh_has(&answers, lits[k]) || (all_any && anh_has(all_any, lits[k]))) picked[npick++] = lits[k];
    for (int k = 0; k < nlit && npick < 256; k++)
      if (!anh_has(&answers, lits[k]) && !(all_any && anh_has(all_any, lits[k]))) picked[npick++] = lits[k];
    anh_free_owned(&answers);
    st->use = picked; st->nuse = npick;
  }
}

/* May a literal `method` the program spells be the name of a send only the run knows? Not where it is the name a send
   is written with, or the key a Hash is asked for (`opts.fetch(:method, :post)`, a form's): neither call hands it on.
   A send the program defines may, as may a block that takes the key missed, fetch's or for `[]` the Hash's own.
   A key written in a Hash may be: `attrs.each { |k, v| send(k, v) }`. */
static int dsend_spells_method(Compiler *c) {
  static const NodeKind kinds[] = { NK_SymbolNode, NK_StringNode };
  static const char *const keyed[] = { "fetch", "delete", "key?", "has_key?", "include?", "member?", NULL };
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  int hc = comp_core_class(c, CORE_HASH);
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, kinds[k], id) {
      const char *v = nt_str(nt, id, k ? "content" : "value");
      if (!v || !sp_streq(v, "method")) continue;
      if (!par) par = comp_parent_map(c);
      int a = par[id];
      /* (nor one a rewrite left behind: `x.__send__(:method, n)` is `x.method(n)` by now, its first arguments in no tree) */
      if (a < 0 || (nt_kind(nt, a) == NK_ArgumentsNode && par[a] < 0)) continue;
      int call = nt_kind(nt, a) == NK_ArgumentsNode ? par[a] : -1, n = 0;
      const int *av = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_call_args(nt, call, &n) : NULL;
      const char *cn = av ? nt_str(nt, call, "name") : NULL;
      if (!cn || n < 1 || av[0] != id) return 1;
      int r = nt_ref(nt, call, "receiver"), key = 0;
      if (is_send_family(cn)) {
        if (send_family_user_answers(c, call, r, cn)) return 1;
        continue;
      }
      if (nt_ref(nt, call, "block") >= 0) return 1;
      for (int i = 0; keyed[i] && !key; i++) key = sp_streq(cn, keyed[i]);
      if (!key || r < 0 || !ty_is_hash(infer_type(c, r)) || (hc >= 0 && call_target(c, call, hc, cn, 0, NULL) >= 0)) return 1;
    }
  return 0;
}
/* May the receiver recv of send id hold a class of the program's that the arms of a boxed class do not serve: one
   with a method_missing of its own, or, for a public_method capture made a public_send, a public_send of its own? */
static int dsend_class_unserved(Compiler *c, int id, int recv) {
  int cap = nt_int(c->nt, id, "public_method_call", 0);
  for (int k = 0; k < c->nclasses; k++)
    if (!c->classes[k].is_native_class && !cls_fact_excludes_class_value(c, recv, k) &&
        (call_target(c, id, k, METHOD_MISSING_NAME, CT_CMETHOD, NULL) >= 0 ||
         (cap && call_target(c, id, k, "public_send", CT_CMETHOD, NULL) >= 0))) return 1;
  return 0;
}
/* `[recv, nil][0]`: the class value recv of send id, boxed. A send to a class no node names has the arms of a
   boxed receiver's, which ask the value which class it is. */
static void dsend_box_class(Compiler *c, NodeTable *nt, int id, int recv) {
  int base = nt->count;
  int pair[2] = { recv, nt_new_node(nt, "NilNode") }, zero = ast_int(nt, 0);
  int box = ast_call_args(nt, ast_array(nt, pair, 2), "[]", &zero, 1);
  nt_mark_builtin_call(nt, box);   /* (not the program's own Array#[]) */
  nt_node_set_ref(nt, id, "receiver", box);
  comp_stamp_nodes_from(c, base, id);
}

static void dsend_add_receiver_names(Compiler *c, DsendSite *st, int k, int *cap, ANameHash *seen) {
  char **names = NULL;
  int n = dsend_receiver_names(c, k, 0, &names);
  for (int j = 0; j < n; j++) dsend_add_name(&st->own, &st->nown, cap, seen, names[j]);
  dsend_free_names(names, n);
}

/* Computed send: gather candidate method names for the receiver's type, add
   reachable Kernel/clone names, apply interpolation prefix/suffix shaping,
   validate class receivers, and cap boxed builtin arms. Returns 1 if ready to
   lower, 0 to defer/skip without slice fallback, or -1 if no candidates (caller
   may try dsend_slice_as_element). */
static int dsend_pick_computed_candidates(Compiler *c, NodeTable *nt, DsendSite *st,
                                          const int *argv, int argc, char **cand, int ncand, int ndef,
                                          ANameHash **open_io, int nscopes,
                                          const char *held[16], int *nheld_io) {
  int id = st->id, recv = st->recv;
  TyKind rt = infer_type(c, recv);
  if ((rt == TY_UNKNOWN || rt == TY_VOID || rt == TY_NIL) && g_infer_optimistic) return 0;
  if (g_infer_optimistic && rt != TY_POLY && !ty_is_object(rt) && recv_from_block_call(nt, recv)) return 0;
  if (g_infer_optimistic && ty_is_object(rt) && dsend_param_arg_untyped(c, recv)) return 0;
  if (rt == TY_CLASS && nt_kind(nt, recv) != NK_SelfNode && dsend_class_recv(c, id, recv) < 0) {
    if (dsend_class_unserved(c, id, recv)) return -1;   /* (refused) */
    dsend_box_class(c, nt, id, recv);
    return 0;   /* (the next round lowers it) */
  }
  /* (a method_missing's forwarding send is lowered again at any size: a name a split hands it later has no arm else) */
  int mm_fwd = dsend_is_mm_name_param(c, dsend_name_local(c, argv[0]));
  /* (an Enumerator's names are those of a boxed value: it is one until its walk is typed, and is sent the same) */
  int any = ty_is_untyped(rt) || rt == TY_VOID || rt == TY_ENUMERATOR;
  st->no_lit_relower = !any || (ndef >= 256 && !mm_fwd);

  if (ty_is_object(rt)) {
    st->obj_recv = ty_object_class(rt);
    st->nown = dsend_receiver_names(c, st->obj_recv, 1, &st->own);
    dsend_add_mixed_names(c, st->obj_recv, &st->own, &st->nown);
    /* (Object's `method` too where the program spells the name, as a boxed receiver's candidates have it; not
       a name of dsend_receiver_names, whose every `x.method(name)` would capture `method` itself) */
    for (int k = 0; k < ncand; k++) {
      if (!sp_streq(cand[k], "method")) continue;
      int have = 0;
      for (int j = 0; j < st->nown && !have; j++) have = sp_streq(st->own[j], "method");
      if (have || !dsend_spells_method(c)) break;
      st->own = (char **)sp_xrealloc(st->own, sizeof(char *) * (size_t)(st->nown + 1));
      st->own[st->nown++] = sp_xstrdup("method");
      break;
    }
    /* (and Kernel's functions the program spells, where the name comes from outside its text: `r.send(ARGV[0] || :exit)`
       reaches them by a literal, and the receiver's names hold none) */
    if (dsend_name_is_slice(c, argv[0], 0) && !dsend_name_is_slice(c, argv[0], 1)) {
      int cap = st->nown; ANameHash seen = {0};
      for (int j = 0; j < st->nown; j++) anh_add(&seen, st->own[j]);
      for (int k = 0; k < ncand && k < 256; k++)
        if (kernel_private_method(cand[k]) || is_kernel_module_function(cand[k]))
          dsend_add_name(&st->own, &st->nown, &cap, &seen, cand[k]);
      anh_free(&seen);
    }
  }
  else if (any) {
    int cap = 0; ANameHash seen = {0};
    int excl = 0;
    for (int k = 0; k < c->nclasses && !excl; k++)
      excl = !comp_class_is_module(c, &c->classes[k]) && cls_fact_excludes(c, recv, k);
    char **all = NULL; int nall = 0; const ANameHash *all_seen = NULL, *all_any = NULL;
    if (!excl && dsn_all_names(c, &all, &nall, &all_seen, &all_any)) {
      st->own = sp_xrealloc(st->own, sizeof(char *) * (size_t)(st->nown + nall > 0 ? st->nown + nall : 1));
      cap = st->nown + nall;
      for (int j = 0; j < nall; j++) st->own[st->nown++] = sp_xstrdup(all[j]);
      anh_copy(&seen, all_seen);
    }
    else for (int k = 0; k < c->nclasses; k++) {
      if (comp_class_is_module(c, &c->classes[k]) || cls_fact_excludes(c, recv, k)) continue;
      dsend_add_receiver_names(c, st, k, &cap, &seen);
    }
    int rbound = !cls_fact_unbounded(c, recv);
    /* (the names the program's calls hand the method_missing first: past the limit below, `list.map` of a delegator
       found no arm and raised NoMethodError for an Array) */
    if (mm_fwd) {
      char **mn = NULL; int nmn = 0;
      dsend_mm_literal_names(c, &mn, &nmn);
      for (int k = 0; k < nmn; k++) {
        if (!(rbound && !anh_has(&seen, mn[k]) && dsend_name_only_outside(c, id, recv, mn[k])))
          dsend_add_name(&st->own, &st->nown, &cap, &seen, mn[k]);
        free(mn[k]);
      }
      free(mn);
    }
    /* (the program's own names rank first and are in the list already: those of a program of 256 methods left no
       place for the `map` of `t.send(m)`, so past them the names a literal spells are taken too) */
    for (int k = 0, past = 0; k < ncand && past < 256; k++) {
      if (k >= 256 && !anh_has(&c->dsn.lits, cand[k])) continue;
      if (anh_has(&seen, cand[k]) || (rbound && dsend_name_only_outside(c, id, recv, cand[k]))) continue;
      dsend_add_name(&st->own, &st->nown, &cap, &seen, cand[k]);
      past += k >= 256;
    }
    int plain = st->splat_src < 0 && nt_ref(nt, id, "block") < 0 && nt_kind(nt, recv) != NK_SelfNode;
    for (int k = 1; k < argc && plain; k++)
      plain = !nt_is_nonpos_arg_kind(nt_kind(nt, argv[k]));
    if (plain) {
      st->nprog = st->nown;
      if (*nheld_io < 0) *nheld_io = dsend_poly_builtin_classes(c, held, 16);
      int every = 1;
      for (int k = 0; k < *nheld_io && every; k++) {
        int core = builtin_core_class_slot(held[k]);
        every = core < 0 || cls_fact_may_hold_builtin(c, recv, core);
      }
      char **bi = NULL; int nbi = 0;
      if (every && dsn_builtin_names(c, held, *nheld_io, &bi, &nbi)) {
        for (int j = 0; j < nbi; j++) {
          if (anh_has(&seen, bi[j])) continue;
          SP_VEC_ENSURE(st->own, cap, st->nown + 1, 32);
          st->own[st->nown++] = sp_xstrdup(bi[j]);
        }
      }
      else for (int k = 0; k < *nheld_io; k++) {
        int core = builtin_core_class_slot(held[k]);
        if (core >= 0 && !cls_fact_may_hold_builtin(c, recv, core)) continue;
        dsend_add_builtin_names(c, held[k], &st->own, &st->nown, &cap, &seen);
      }
      /* (and Class's own allocate and new where the receiver may hold a class object of the program's: no
         builtin class the list holds is Class. One no list above named is a class value's arm only) */
      if (dsend_may_hold_class(c, recv)) {
        static const char *const cls_own[] = { "allocate", "new" };
        for (int q = 0; q < 2; q++) {
          int before = st->nown;
          dsend_add_name(&st->own, &st->nown, &cap, &seen, cls_own[q]);
          /* (a literal of the program's the list holds already is one too, where no method of the program has
             the name) */
          if (st->nown > before || !an_user_defines_method(c, cls_own[q])) st->class_only |= 8u << q;
        }
      }
    }
    if (!plain && st->splat_src < 0 && nt_ref(nt, id, "block") < 0 && nt_kind(nt, recv) != NK_SelfNode &&
        !dsend_has_keywords(nt, argv, argc) && dsend_may_hold_class(c, recv)) {
      static const char *const readers[] = { "name", "superclass", "ancestors" };
      st->nprog = st->nown;
      for (int q = 0; q < 3; q++) {
        int before = st->nown;
        dsend_add_name(&st->own, &st->nown, &cap, &seen, readers[q]);
        if (st->nown > before) st->class_only |= 1u << q;
      }
    }
    else if (nt_ref(nt, id, "block") >= 0 && nt_kind(nt, recv) != NK_SelfNode && !dsend_has_keywords(nt, argv, argc)) {
      if (*nheld_io < 0) *nheld_io = dsend_poly_builtin_classes(c, held, 16);
      for (int k = 0; k < *nheld_io; k++) {
        int core = builtin_core_class_slot(held[k]);
        if (core >= 0 && !cls_fact_may_hold_builtin(c, recv, core)) continue;
        char **bn = NULL; int nbn = 0, bcap = 0; ANameHash bseen = {0};
        dsend_add_builtin_names(c, held[k], &bn, &nbn, &bcap, &bseen);
        for (int j = 0; j < nbn; j++) {
          if (dsend_block_iter_name(bn[j])) dsend_add_name(&st->own, &st->nown, &cap, &seen, bn[j]);
          free(bn[j]);
        }
        free(bn);
        anh_free(&bseen);
      }
    }
    anh_free(&seen);
  }
  else if (rt == TY_CLASS && dsend_class_recv(c, id, recv) >= 0) {
    st->class_recv = dsend_class_recv(c, id, recv);
    st->nown = dsend_class_names(c, st->class_recv, &st->own);
    if (st->nown == 0 && !dsend_bare_class_sends(c, dsend_name_source(c, argv[0]))) {
      free(st->own); st->own = NULL;
      return -1;
    }
  }
  else if (rt != TY_CLASS && (builtin_class_of_type(rt) || dsend_typed_builtin_classes(rt, NULL))) {
    const char *bcls[2] = { builtin_class_of_type(rt), NULL };
    int nbcls = bcls[0] ? 1 : dsend_typed_builtin_classes(rt, bcls);
    st->builtin_recv = 1;
    int cap = 0; ANameHash seen = {0};
    for (int q = 0; q < nbcls; q++) dsend_add_builtin_names(c, bcls[q], &st->own, &st->nown, &cap, &seen);
    if (dsend_recv_unsettled(c, recv)) {
      char **all = NULL; int nall = 0; const ANameHash *all_seen = NULL, *all_any = NULL;
      if (dsn_all_names(c, &all, &nall, &all_seen, &all_any))
        for (int j = 0; j < nall; j++) dsend_add_name(&st->own, &st->nown, &cap, &seen, all[j]);
      else for (int k = 0; k < c->nclasses; k++) {
        if (comp_class_is_module(c, &c->classes[k])) continue;
        dsend_add_receiver_names(c, st, k, &cap, &seen);
      }
    }
    else {
      /* Class facts can include a user object before inference widens a builtin result.
         Add only the user class chain's own methods, not Object's operators (==, !=, ===)
         which typed builtin receivers cannot dispatch with arbitrary argument types. */
      const ClsSet *set = cls_fact_node(c, recv);
      if (set && !set->all) {
        for (int k = cls_set_next(set, -1); k >= 0 && k < c->nclasses; k = cls_set_next(set, k)) {
          if (c->classes[k].core_slot >= 0 || comp_class_is_module(c, &c->classes[k]) || is_builtin_reopen(c->classes[k].name)) continue;
          dsend_add_chain_names(c, k, 1, &st->own, &st->nown, &cap, &seen);
        }
      }
    }
    anh_free(&seen);
    if (st->nown == 0) return -1;
  }
  else return -1;

  int source = dsend_name_source(c, argv[0]);
  {
    const char *sn0 = nt_str(nt, id, "name");
    int kern = st->obj_recv >= 0 ? (!class_is_blank_slate(c, st->obj_recv) || elab_class_includes_kernel(c, st->obj_recv))
                                 : (any || st->builtin_recv);
    int cap = st->nown;
    if (kern && st->obj_recv >= 0 && !st->nrest && st->splat_src < 0 &&
        dsend_copy_may_spell(c, source, "clone", open_io, nscopes) &&
        !cplan_undef_before(c, id, st->obj_recv, "clone"))
      dsend_add_missing(&st->own, &st->nown, &cap, "clone");
    if (kern && sn0 && (sp_streq(sn0, "send") || sp_streq(sn0, "__send__"))) {
      for (int k = 0; k < ncand; k++) {
        if (!anh_has(&c->dsn.lits, cand[k]) || !object_private_method_name(cand[k])) continue;
        dsend_add_missing(&st->own, &st->nown, &cap, cand[k]);
      }
    }
  }
  int shaped = 0;
  {
    NodeKind ak = nt_kind(nt, source);
    int pn = 0; const int *ps = (ak == NK_InterpolatedStringNode || ak == NK_InterpolatedSymbolNode)
                                ? nt_arr(nt, source, "parts", &pn) : NULL;
    const char *pre = pn > 1 && nt_kind(nt, ps[0]) == NK_StringNode ? nt_str(nt, ps[0], "content") : NULL;
    const char *suf = pn > 1 && nt_kind(nt, ps[pn - 1]) == NK_StringNode ? nt_str(nt, ps[pn - 1], "content") : NULL;
    if ((pre && *pre) || (suf && *suf)) {
      int kept = 0;
      for (int k = 0; k < st->nown && !kept; k++) kept = dsend_name_fits(st->own[k], pre, suf);
      if (kept > 0) {
        int w = 0, wprog = 0;
        for (int k = 0; k < st->nown; k++) {
          if (dsend_name_fits(st->own[k], pre, suf)) { st->own[w++] = st->own[k]; if (k < st->nprog) wprog++; }
          else free(st->own[k]);
        }
        st->nown = w;
        if (st->nprog >= 0) st->nprog = wprog;
        shaped = 1;
      }
      if (st->class_recv >= 0 && shaped) {
        const char *bn[600];
        int nb = builtin_method_names("Class", bn, 512);
        for (int k = 0; object_methods[k]; k++) bn[nb++] = object_methods[k];
        for (int k = 0; object_ivar_reflections[k]; k++) bn[nb++] = object_ivar_reflections[k];
        for (int k = 0; k < nb && shaped; k++)
          if (dsend_name_fits(bn[k], pre, suf)) shaped = 0;
      }
    }
  }
  if (st->class_recv >= 0) {
    int self_sub = nt_kind(nt, recv) == NK_SelfNode && dsend_in_cmethod(c, id) &&
                   !comp_class_is_module(c, &c->classes[st->class_recv]);
    int whole = !shaped, oc = comp_builtin_class_named(c, "Object");
    for (int k = 0; k < st->nown && (shaped || whole); k++)
      if (cplan_record_index_alias_node(c, st->class_recv, st->own[k]) < 0 &&
          call_target(c, id, st->class_recv, st->own[k], CT_CMETHOD, NULL) < 0 &&
          !dsend_sg_accessor(c, st->class_recv, st->own[k]) &&
          (!dsend_every_object_name(c, oc, st->own[k]) || dsend_top_def_reads_self(c, oc, st->own[k])) &&
          !(self_sub && dsend_subclass_cmethod(c, id, st->class_recv, st->own[k])))
        shaped = whole = 0;
    if (whole) {
      int cap = st->nown; ANameHash seen = {0};
      for (int k = 0; k < st->nown; k++) anh_add(&seen, st->own[k]);
      st->nprog = st->nown;
      dsend_add_builtin_names(c, "Class", &st->own, &st->nown, &cap, &seen);
      anh_free(&seen);
    }
    else if (!shaped) { for (int j = 0; j < st->nown; j++) free(st->own[j]); st->nown = 0; }
    if (st->nown > 0 && dsend_kernel_unarmed(c, dsend_name_source(c, dsend_name_local(c, argv[0])), st->own, st->nown,
                                             st->nrest, nt_ref(nt, id, "block") >= 0)) {
      for (int j = 0; j < st->nown; j++) free(st->own[j]);
      st->nown = 0;
    }
  }
  if (st->nown > DSEND_BUILTIN_ARM_CAP && st->nprog >= 0) {
    /* (a builtin name the program calls or writes stays: a delegator's `t.select { }` reaches the Array by it, and
       without its arm that is a NoMethodError the Array would not raise) */
    int w = st->nprog;
    for (int k = st->nprog; k < st->nown; k++) {
      if (anh_has(&c->dsn.lits, st->own[k]) || dsend_calls_written(c, st->own[k])) st->own[w++] = st->own[k];
      else free(st->own[k]);
    }
    st->nown = w;
  }
  /* (`[:max_by, :itself][i]` holds one of the Array's names or nil: the arms of those it answers alone) */
  int elem = st->nown > 0 ? dsend_name_source(c, dsend_name_local(c, argv[0])) : -1;
  if (elem >= 0 && dsend_lit_elem_read(c, elem)) {
    char **ln = NULL; int nln = 0;
    if (dsend_local_names(c, elem, &ln, &nln)) {
      ANameHash keep; memset(&keep, 0, sizeof keep);
      for (int k = 0; k < nln; k++) anh_add(&keep, ln[k]);
      int w = 0, wprog = 0, kept = 0;
      for (int k = 0; k < st->nown; k++) kept += anh_has(&keep, st->own[k]);
      for (int k = 0; kept && k < st->nown; k++) {
        if (!anh_has(&keep, st->own[k])) { free(st->own[k]); continue; }
        if (k < st->nprog) wprog++;
        st->own[w++] = st->own[k];
      }
      if (kept) { st->nown = w; if (st->nprog >= 0) st->nprog = wprog; }
      anh_free(&keep);
      dsend_free_names(ln, nln);
    }
  }
  if (st->nown == 0) { free(st->own); st->own = NULL; return -1; }
  /* (a shared helper's name is a parameter, which reads as a slice whatever its sites hand it: each was asked) */
  if (!nt_int(nt, id, "dtb_any", 0) && dsend_name_is_slice(c, argv[0], 1) &&
      (dsend_cmethod_arity_hidden(c, id, st->own, st->nprog, st->nrest) ||
       dsend_splat_unfit(c, id, st->obj_recv, st->own, st->nown))) {
    dsend_free_names(st->own, st->nown);
    st->own = NULL; st->nown = 0;
    return -1;
  }
  st->use = st->own; st->nuse = st->nown;
  return 1;
}

/* Rewrite `recv.send(*args[, **kw])` into `recv.send(args[0], *args.drop(1)[, **kw])`, which holds its operands as any
   other send does. Its list stays st->splat_src, read back from the name when the calls are made again. A value that
   may be no Array (`send(*@m)` of a Symbol) is made one first, once: `recv.send((all = [*args])[0], *all.drop(1))` */
static void dsend_rewrite_splat_name(Compiler *c, DsendSite *st) {
  NodeTable *nt = (NodeTable *)c->nt;
  int first = nt_clone_subtree(nt, st->splat_src), again;
  if (ty_is_array(infer_type(c, st->splat_src))) again = nt_clone_subtree(nt, st->splat_src);
  else {
    char all[40];
    snprintf(all, sizeof all, "__send_all%d", st->id);
    scope_local_intern(comp_scope_of(c, st->id), all);
    int el = nt_new_node(nt, "SplatNode"), list = nt_new_node(nt, "ArrayNode"), w = nt_new_node(nt, "LocalVariableWriteNode");
    nt_node_set_ref(nt, el, "expression", first);
    nt_node_set_arr(nt, list, "elements", &el, 1);
    nt_node_set_str(nt, w, "name", all);
    nt_node_set_int(nt, w, "depth", 0);
    nt_node_set_ref(nt, w, "value", list);
    first = w;
    again = cdef_local(nt, "LocalVariableReadNode", all);
    nt_copy_loc(nt, again, st->id);
  }
  int name = fwd_new_call(nt, first, "[]", ast_int(nt, 0));
  int sp = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, sp, "expression", fwd_new_call(nt, again, "drop", ast_int(nt, 1)));
  int av[3] = { name, sp, st->splat_kwh };
  st->nrest = st->splat_kwh >= 0 ? 2 : 1;
  for (int k = 0; k < st->nrest; k++) st->rest[k] = av[k + 1];
  nt_node_set_ref(nt, st->id, "arguments", ast_args(nt, av, st->nrest + 1));
  nt_node_set_int(nt, st->id, "dsend_splat_name", 1);
}

/* Does expression x only read a variable or a constant? */
static int dsend_reads(const NodeTable *nt, int x) {
  return x >= 0 && (nt_kind_traits(nt_kind(nt, x)) & NTK_READ) != 0;
}
/* The block of a call a send may make: what only reads is read by a block argument of the call's own, which a pass may
   forward for that call alone. The send converts it, for all of them (dsend_block_source) */
static int dsend_call_block(NodeTable *nt, int sblk) {
  if (nt_kind(nt, sblk) != NK_BlockArgumentNode || !dsend_reads(nt, nt_ref(nt, sblk, "expression"))) return sblk;
  int own = nt_clone_subtree(nt, sblk);
  nt_node_set_int(nt, own, "dsend_call_blk", sblk + 1);
  nt_node_set_int(nt, own, "dsend_slot", 0);   /* (the send's: this one reads it) */
  return own;
}
/* See analyze_internal.h. */
int dsend_block_source(const NodeTable *nt, int blk) {
  return (int)nt_int(nt, blk, "dsend_call_blk", 0) - 1;
}
/* Does block argument blk hand a value that was converted already, a Proc, a Method or nil, though its type is boxed
   (desugar_poly_symbol_block_arg, for a send's call in the send's slot)? */
int block_arg_converted(const NodeTable *nt, int blk) {
  int src = dsend_block_source(nt, blk);
  return (int)nt_int(nt, src >= 0 ? src : blk, "psb_done", 0);
}
/* A node of n's kind over n's own children */
static int dsend_same_node(NodeTable *nt, int n) {
  int r = nt_new_node(nt, nt_type(nt, n));
  nt_copy_loc(nt, r, n);
  nt_copy_strs(nt, r, n);
  nt_copy_ints(nt, r, n);
  nt_copy_refs(nt, r, n);
  nt_copy_arrs(nt, r, n);
  return r;
}
/* Operand a of a send, for one of the calls it may make: a splat, or keywords with their pairs, is a node of the
   call's own over what the calls share, for a pass that holds one call's operands in temps has that call read them */
static int dsend_call_operand(NodeTable *nt, int a) {
  NodeKind k = nt_kind(nt, a);
  if (k != NK_SplatNode && k != NK_KeywordHashNode) return a;
  int r = dsend_same_node(nt, a), n = 0;
  /* (a read of its own too: splat_local_len counts a local's reads against the splats that read it) */
  if (k == NK_SplatNode && dsend_reads(nt, nt_ref(nt, a, "expression")))
    nt_node_set_ref(nt, r, "expression", nt_clone_subtree(nt, nt_ref(nt, a, "expression")));
  const int *el = k == NK_KeywordHashNode ? nt_arr(nt, a, "elements", &n) : NULL;
  if (n <= 0) return r;
  int *own = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(own, el, sizeof(int) * (size_t)n);
  for (int e = 0; e < n; e++) own[e] = dsend_same_node(nt, own[e]);
  nt_node_set_arr(nt, r, "elements", own, n);
  free(own);
  return r;
}
/* The arguments of a call a send may make: the lead ones, then the send's */
static int dsend_call_args(NodeTable *nt, const int *lead, int nlead, const int *rest, int nrest) {
  int args = nt_new_node(nt, "ArgumentsNode"), av[67], n = 0;
  if (args < 0) return -1;
  for (int k = 0; k < nlead; k++) av[n++] = lead[k];
  for (int k = 0; k < nrest; k++) av[n++] = dsend_call_operand(nt, rest[k]);
  nt_node_set_arr(nt, args, "arguments", av, n);
  return args;
}
/* Build (or reuse) one candidate arm for `st->use[k]`. Returns 1 if an arm was
   added, 0 if skipped, -1 on node allocation OOM (stop building arms). */
static int dsend_build_arm(Compiler *c, NodeTable *nt, const DsendSite *st, int k, int arg0,
                           const DsendMmBlocks *mm_blocks, const char *noblk_was,
                           ANameHash **open_io, int nscopes, ANameHash *kwdefs, int *kwdefs_made,
                           const char **kwl_io, Buf *noblk, Buf *amiss,
                           int *arms, int *narm, int *nreused) {
  int id = st->id, recv = st->recv, sblk = st->sblk;
  const char *nm = st->nm, *cn = st->use[k];
  /* (but where the program spells the name as a literal, which the send's name may give, and the send's value is
     thrown away: CRuby's send runs the private method, `Flag.allocate.__send__(Box.new(:initialize).v)`, and
     initialize, a void C function, has no value to answer, refuse_initialize_call_value) */
  if (!st->sock_name && (sp_streq(cn, "initialize") || sp_streq(cn, "initialize_copy")) &&
      !(anh_has(&c->dsn.lits, cn) && an_node_dropped(c, id)))
    return 0;
  if (comp_name_is_shadow_copy(c, cn, SHADOW_PREP)) return 0;
  if (st->computed && (name_is_synth_method(c, cn) || dsend_name_is_helper(c, st->obj_recv, cn))) return 0;

  int record_ctor = st->class_recv >= 0 && cplan_record_index_alias_node(c, st->class_recv, cn) >= 0;
  /* (Class's allocate and new on a class value, whose counts are the class's: not the program's defs') */
  if ((st->class_only & 8u && sp_streq(cn, "allocate")) || (st->class_only & 16u && sp_streq(cn, "new"))) record_ctor = 1;
  if (!record_ctor && st->splat_src < 0 && !st->rest_variadic && !st->builtin_recv && !st->sock_name && st->nprog >= 0) {
    int lo = 0, hi = -1;
    int brow = builtin_recv_arity_span(cn, &lo, &hi);
    int bfits = brow && st->nrest >= lo && (hi < 0 || st->nrest <= hi);
    if (k >= st->nprog ? brow && !bfits
                       : !bfits && dsend_self_arity_excludes(c, id, recv, cn, st->nrest, st->self_any_side) &&
                         !(!sp_streq(nm, "public_send") && dsend_self_reaches_kernel(c, id, recv, cn, st->nrest))) {
      if (k < st->nprog) dsend_note_arity_miss(amiss, cn);
      return 0;
    }
  }
  else if (!record_ctor && st->splat_src < 0 && !st->rest_variadic && !st->builtin_recv && !st->sock_name &&
           !(st->obj_recv >= 0 && dsend_mixed_takes(c, id, st->obj_recv, cn, st->nrest)) &&
           dsend_arity_excludes_arm(c, st, cn) &&
           !(!sp_streq(nm, "public_send") && dsend_self_reaches_kernel(c, id, recv, cn, st->nrest))) {
    dsend_note_arity_miss(amiss, cn);
    return 0;
  }

  /* Reuse an arm made before mm_relower_sends when block presence matches. */
  {
    int on = 0, old = -1; const int *ov = nt_arr(nt, id, "dyn_send_old_arms", &on);
    for (int q = 0; q < on && old < 0; q++) {
      const char *qn = nt_str(nt, ov[q], "dyn_name");
      if (qn && sp_streq(qn, cn)) old = ov[q];
    }
    int want_nb = sblk >= 0 && st->blk_by_name && !anh_has(&mm_blocks->with, cn);
    if (old >= 0 && want_nb == dsend_line_listed(noblk_was, cn)) {
      if (want_nb) { buf_puts(noblk, cn); buf_puts(noblk, "\n"); }
      arms[(*narm)++] = old; (*nreused)++;
      return 1;
    }
  }

  int self_recv = recv >= 0 && nt_kind(nt, recv) == NK_SelfNode;
  int is_kfn = is_kernel_module_function(cn) || kernel_private_method(cn);
  int kpriv = sp_streq(nm, "public_send") && self_recv && !st->sock_name && is_kfn && !dsend_self_may_define(c, id, cn);
  int na = -1;
  if (st->nrest) {
    na = dsend_call_args(nt, NULL, 0, st->rest, st->nrest);
    if (na < 0) return -1;
  }
  int call = nt_new_node(nt, "CallNode"); if (call < 0) return -1;
  int kbare = !kpriv && self_recv && !st->sock_name && is_kfn && !dsend_self_may_define(c, id, cn);
  int sel = -1;
  Scope *sel_sc = !kpriv && self_recv && !st->sock_name && !sp_streq(nm, "public_send") &&
                  sp_streq(cn, "select") && self_chain_misses(c, id, cn) ? comp_scope_of(c, id) : NULL;
  const char *sel_cn = sel_sc && sel_sc->class_id >= 0 && sel_sc->class_id < c->nclasses && !sel_sc->is_cmethod
                       ? c->classes[sel_sc->class_id].name : NULL;
  if (sel_cn && (sp_streq(sel_cn, "Object") || sp_streq(sel_cn, "Kernel"))) {
    int en = mm_path_node(nt, id, "Enumerable");
    sel = en >= 0 ? fwd_new_call(nt, recv, "is_a?", en) : -1;
    if (sel >= 0) { nt_mark_builtin_call(nt, sel); kbare = 0; }
  }
  nt_node_set_ref(nt, call, "receiver", kbare ? -1 : recv);
  if (kpriv) nt_node_set_int(nt, call, "dsend_kernel_priv", 1);
  if (!kbare && recv >= 0 && nt_self_receiver_made(nt, id)) nt_node_set_int(nt, call, "self_made", 1);
  if (kbare) { nt_node_set_int(nt, call, "kernel_recv", 1); nt_mark_builtin_call(nt, call); }
  else if (is_kfn && !st->sock_name && !sp_streq(nm, "public_send") &&
           (self_recv || (recv >= 0 && !st->builtin_recv && !sp_streq(nm, "method") && (sp_streq(cn, "exit") || sp_streq(cn, "rand"))))) {
    int kg = self_recv ? dsend_self_kernel_guard(c, id, recv, cn) : dsend_kernel_shared_guard(c, id, recv, cn);
    if (sel >= 0) {
      int orn = kg >= 0 ? nt_new_node(nt, "OrNode") : -1;
      if (orn >= 0) { nt_node_set_ref(nt, orn, "left", sel); nt_node_set_ref(nt, orn, "right", kg); }
      kg = orn >= 0 ? orn : sel;
      nt_node_set_int(nt, kg, "dsend_obj_guard", 1);
    }
    int kc = kg >= 0 ? nt_new_node(nt, "CallNode") : -1;
    if (kc >= 0) {
      nt_node_set_ref(nt, kc, "receiver", -1);
      nt_node_set_str(nt, kc, "name", cn);
      if (na >= 0) nt_node_set_ref(nt, kc, "arguments", dsend_call_args(nt, NULL, 0, st->rest, st->nrest));
      if (sblk >= 0) nt_node_set_ref(nt, kc, "block", dsend_call_block(nt, sblk));
      if (nt_int(nt, id, "block_arg", 0)) nt_node_set_int(nt, kc, "block_arg", 1);
      nt_node_set_int(nt, kc, "kernel_recv", 1);
      nt_node_set_int(nt, kc, "dyn_arm", 1);
      nt_mark_builtin_call(nt, kc);
      nt_set_send_blind(nt, kc, 1);
      nt_node_set_ref(nt, call, "dsend_kernel_guard", kg);
      nt_node_set_ref(nt, call, "dsend_kernel_else", kc);
    }
  }
  else if (recv >= 0 && !st->sock_name && !st->builtin_recv && st->splat_src < 0 && !st->rest_variadic &&
           !kpriv && is_kfn && kernel_fn_too_few(cn, st->nrest)) {
    int kg = dsend_kernel_short_guard(c, id, recv, cn);
    if (kg >= 0) {
      int kc = cvb_argument_error(c, st->nrest, kernel_fn_too_few(cn, st->nrest));
      nt_node_set_ref(nt, call, "dsend_kernel_guard", kg);
      nt_node_set_ref(nt, call, "dsend_kernel_else", kc);
    }
  }

  int drop_blk = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode && !comp_name_answered(c, cn, 0) &&
                 (builtin_read_ignores_block(cn) || is_ivar_reflection_name(cn));
  int drops = 0;   /* (a writer's arm, which takes no block) */
  int kyield = sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode && !comp_name_answered(c, cn, 0) &&
               (sp_streq(cn, "tap") || sp_streq(cn, "then") || sp_streq(cn, "yield_self"));
  int arm_unused_blk = 0;
  if (sblk >= 0 && st->blk_by_name && !anh_has(&mm_blocks->with, cn)) {
    nt_node_set_int(nt, call, "dsend_no_block", 1);
    buf_puts(noblk, cn); buf_puts(noblk, "\n");
  }
  /* (a literal block no method of the name runs is no part of its arm, as at a written call) */
  else if (sblk >= 0 && nt_kind(nt, sblk) == NK_BlockNode && unused_block_name(cn)) arm_unused_blk = 1;
  else if (sblk >= 0 && !drop_blk && !(drops = dsend_writer_drops_block(c, id, recv, sblk, cn)))
    nt_node_set_ref(nt, call, "block", (st->bi_blk || kyield) && nt_kind(nt, sblk) == NK_BlockNode ? dsend_arm_block_for(c, nt, id, sblk, cn)
                                                                                                     : dsend_call_block(nt, sblk));
  if (nt_int(nt, id, "block_arg", 0)) nt_node_set_int(nt, call, "block_arg", 1);
  nt_node_set_str(nt, call, "name", cn);
  if ((st->class_only & 1u && sp_streq(cn, "name")) || (st->class_only & 2u && sp_streq(cn, "superclass")) ||
      (st->class_only & 4u && sp_streq(cn, "ancestors")) || (st->class_only & 8u && sp_streq(cn, "allocate")) ||
      (st->class_only & 16u && sp_streq(cn, "new")))
    nt_node_set_int(nt, call, "dsend_class_only", 1);
  comp_sym_intern(c, cn);
  if (sblk >= 0 && recv >= 0 && (sp_streq(cn, "transform_keys!") || sp_streq(cn, "transform_values!")))
    nt_node_set_int(nt, call, "tf_wait", 1);
  nt_node_set_int(nt, call, "dyn_arm", 1);
  nt_node_set_str(nt, call, "dyn_name", cn);
  if (st->computed && st->splat_src < 0 && an_scopes_named_top_def(c, cn) >= 0 &&
      !dsend_copy_may_spell(c, dsend_method_name_source(c, dsend_name_source(c, arg0)), cn, open_io, nscopes))
    nt_node_set_int(nt, call, "dsend_unfit", 1);
  if (st->fwd_name) { nt_node_set_int(nt, call, "dyn_fwd", 1); g_dsend_fwd_arms = 1; }
  if (*kwl_io && dsend_name_kwless(c, cn, kwdefs, kwdefs_made)) {
    char qn[128]; snprintf(qn, sizeof qn, "%s", *kwl_io);
    nt_node_set_str(nt, call, "dsend_kwless_args", qn);
    *kwl_io = nt_str(nt, id, "dsend_kwless_args");
  }
  enum_send_copy_take(nt, call);
  if (na >= 0) nt_node_set_ref(nt, call, "arguments", na);
  if (st->computed && nt_ref(nt, id, "block") >= 0 && !drop_blk && !arm_unused_blk && !drops && nt_ref(nt, call, "block") < 0)
    nt_node_set_ref(nt, call, "block", dsend_call_block(nt, sblk));
  /* (a Symbol literal's to_proc is its lambda, as a written one is, desugar_sym_to_proc_lambda_at, whose
     parameters take the boxed values a call of the send's value passes; Symbol#to_proc is public) */
  int first = nt->count, stp = desugar_sym_to_proc_lambda_at(c, NULL, call);
  if (stp) {
    comp_stamp_scope_from(c, first, id);
    nt_node_set_int(nt, call, "stp_boxed", 1);
  }
  else if (sp_streq(nm, "public_send")) nt_set_vis_enforce(nt, call, 1);
  else nt_set_send_blind(nt, call, 1);
  if (!stp) nt_set_ignore_visibility(nt, call, !nt_vis_enforce(nt, call) && nt_ignore_visibility(nt, id));
  int kc = nt_ref(nt, call, "dsend_kernel_else");
  if (kc >= 0 && nt_ref(nt, call, "block") >= 0) nt_node_set_ref(nt, kc, "block", dsend_call_block(nt, nt_ref(nt, call, "block")));
  arms[(*narm)++] = call;
  return 1;
}

/* Build the default `recv.method_missing(name.to_sym, *rest, &blk)` arm and its
   optional `is_a?` class guard chain. */
static void dsend_build_mm_arm(Compiler *c, NodeTable *nt, const DsendSite *st, int use_is_picked,
                               int *arms, int *narm, int mm_tests[16], int *nmm_tests) {
  int id = st->id;
  int ts = nt_new_node(nt, "CallNode"), mm = nt_new_node(nt, "CallNode");
  int sn; const int *sv = nt_call_args(nt, id, &sn);
  if (ts < 0 || mm < 0 || sn <= 0) return;
  nt_node_set_str(nt, ts, "name", "to_sym");
  nt_node_set_ref(nt, ts, "receiver", sv[0]);
  nt_node_set_int(nt, ts, "dsend_send", id + 1);
  {
    char cl[16 * 12]; int o = 0;
    for (int q = 0; q < st->nmmk && o < (int)sizeof cl - 12; q++)
      o += snprintf(cl + o, sizeof cl - (size_t)o, "%s%d", q ? "," : "", st->mmk[q]);
    if (st->cmmk >= 0) snprintf(cl, sizeof cl, "%d", st->cmmk);
    nt_node_set_str(nt, ts, st->cmmk >= 0 ? "dsend_mm_cclasses" : "dsend_mm_classes", cl);
  }
  nt_pass_flag_set(nt, ts, NT_PF_MM_SPLIT);
  int mna = dsend_call_args(nt, &ts, 1, st->rest, st->nrest);
  nt_node_set_str(nt, mm, "name", "method_missing");
  nt_node_set_ref(nt, mm, "receiver", st->recv);
  nt_node_set_ref(nt, mm, "arguments", mna);
  if (st->sblk >= 0) nt_node_set_ref(nt, mm, "block", dsend_call_block(nt, st->sblk));
  if (nt_int(nt, id, "block_arg", 0)) nt_node_set_int(nt, mm, "block_arg", 1);
  nt_pass_flag_set(nt, mm, NT_PF_DSEND_MM);
  nt_node_set_int(nt, mm, "dsend_mm_names", st->fwd_name ? 2 : st->computed || use_is_picked ? 3 : 1);
  int guard = -1;
  for (int q = 0; st->mm_guard && q < st->nmmk; q++) {
    int kp = mm_path_node(nt, id, c->classes[st->mmk[q]].name);
    int test = kp >= 0 ? fwd_new_call(nt, st->recv, "is_a?", kp) : -1;
    if (test < 0) { guard = -1; break; }
    nt_mark_builtin_call(nt, test);
    mm_tests[(*nmm_tests)++] = test;
    if (guard < 0) { guard = test; continue; }
    int orn = nt_new_node(nt, "OrNode");
    nt_node_set_ref(nt, orn, "left", guard);
    nt_node_set_ref(nt, orn, "right", test);
    guard = orn;
  }
  if (!st->mm_guard || guard >= 0) {
    if (guard >= 0) nt_node_set_ref(nt, mm, "dsend_mm_guard", guard);
    arms[(*narm)++] = mm;
  }
  nt_set_ignore_visibility(nt, mm, 1);
}

/* The tests of an arm's guard that ask receiver `from` ask `to` instead */
static void dsend_guard_ask(NodeTable *nt, int g, int from, int to) {
  if (g < 0) return;
  if (nt_kind(nt, g) == NK_OrNode) {
    dsend_guard_ask(nt, nt_ref(nt, g, "left"), from, to);
    dsend_guard_ask(nt, nt_ref(nt, g, "right"), from, to);
  }
  else if (nt_kind(nt, g) == NK_CallNode && nt_ref(nt, g, "receiver") == from) nt_node_set_ref(nt, g, "receiver", to);
}
/* Register dt_names, hoist effectful/rebound String/poly receiver once into
   __dsr_<tag>, stamp new nodes, expand static splats, and lower block-bearing
   min(n)/max(n) arms. */
static void dsend_hoist_recv_and_finalize(Compiler *c, NodeTable *nt, const DsendSite *st,
                                          int base, const int *arms, int narm,
                                          const int *mm_tests, int nmm_tests) {
  int id = st->id;
  for (int k = 0; narm > 0 && !st->sock_name && k < st->nuse; k++) {
    int ni = anh_find(&c->dt_names, st->use[k]);
    if (ni < 0) {
      anh_add(&c->dt_names, sp_xstrdup(st->use[k]));
      ni = c->dt_names.n - 1;
      c->dt_name_sites = sp_xrealloc(c->dt_name_sites, (size_t)c->dt_names.n * sizeof *c->dt_name_sites);
      c->dt_name_sites[ni] = 0;
    }
    c->dt_name_sites[ni]++;
  }
  if (narm > 0 && (st->drt == TY_STRING || st->drt == TY_POLY || st->drt == TY_UNKNOWN || st->drt == TY_NIL || fpi_has_yield(nt, st->recv))) {
    char tname[64]; snprintf(tname, sizeof tname, "__dsr_%s", comp_node_tag(c, id));
    int tw = nt_new_node(nt, "LocalVariableWriteNode"), tp = nt_new_node(nt, "LocalVariableReadNode");
    int ta = nt_new_node(nt, "LocalVariableReadNode");
    int sn = nt_new_node(nt, "StatementsNode"), pr = nt_new_node(nt, "ParenthesesNode");
    if (tw >= 0 && tp >= 0 && ta >= 0 && sn >= 0 && pr >= 0) {
      nt_node_set_str(nt, tw, "name", tname); nt_node_set_int(nt, tw, "depth", 0);
      nt_node_set_ref(nt, tw, "value", st->recv);
      nt_node_set_str(nt, tp, "name", tname); nt_node_set_int(nt, tp, "depth", 0);
      nt_node_set_str(nt, ta, "name", tname); nt_node_set_int(nt, ta, "depth", 0);
      int two[2] = { tw, tp }; nt_node_set_arr(nt, sn, "body", two, 2);
      nt_node_set_ref(nt, pr, "body", sn);
      nt_node_set_int(nt, pr, "dsr_recv", 1);
      scope_local_intern(comp_scope_of(c, id), tname);
      for (int k = 0; k < narm; k++) {
        if (nt_int(nt, arms[k], "dsend_top", 0)) {
          int an = 0, a = nt_ref(nt, arms[k], "arguments");
          const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
          if (an > 0 && av && an <= 2 + DTB_TOP_ARGS) {
            int mv[2 + DTB_TOP_ARGS];
            mv[0] = ta;
            for (int j = 1; j < an; j++) mv[j] = av[j];
            nt_node_set_arr(nt, a, "arguments", mv, an);
          }
          continue;
        }
        nt_node_set_ref(nt, arms[k], "receiver", ta);
      }
      for (int k = 0; k < narm; k++) dsend_guard_ask(nt, nt_ref(nt, arms[k], "dsend_kernel_guard"), st->recv, ta);
      for (int k = 0; k < nmm_tests; k++) nt_node_set_ref(nt, mm_tests[k], "receiver", ta);
      cls_fact_same(c, ta, st->recv);
      cls_fact_same(c, pr, st->recv);   /* (a later pass may hold it in a temp: fwd_hoist_temp) */
      nt_node_set_ref(nt, id, "receiver", pr);
    }
  }
  if (st->computed || narm > 0) nt_pass_flag_set(nt, id, NT_PF_DYN_SEND_COMPLETE);
  comp_stamp_nodes_from(c, base, id);
  expand_static_splat_args(c, base, nt->count);

  int an = 0; const int *av = nt_arr(nt, id, "dyn_send_arms", &an);
  int *aw = an > 0 ? sp_xmalloc(sizeof(int) * (size_t)an) : NULL;
  if (an > 0) memcpy(aw, av, sizeof(int) * (size_t)an);
  for (int k = 0; k < an; k++) {
    int a = aw[k], jn = 0;
    const char *an_nm = nt_str(nt, a, "dyn_name");
    if (nt_kind(nt, a) != NK_CallNode || !an_nm || !nt_str(nt, a, "name") ||
        !(sp_streq(an_nm, "max") || sp_streq(an_nm, "min")) || !sp_streq(nt_str(nt, a, "name"), an_nm) ||
        nt_ref(nt, a, "block") < 0) continue;
    const int *jv = nt_call_args(nt, a, &jn);
    if (jn != 1 || nt_kind(nt, jv[0]) == NK_SplatNode) continue;
    char *dn = sp_xstrdup(an_nm);
    int dfwd = (int)nt_int(nt, a, "dyn_fwd", 0);
    lower_row_visit_at(c, LW_ENUM_CHAIN_SHAPES, a);
    nt_node_set_int(nt, a, "dyn_arm", 1);
    nt_node_set_str(nt, a, "dyn_name", dn);
    if (dfwd) nt_node_set_int(nt, a, "dyn_fwd", dfwd);
    free(dn);
  }
  free(aw);
}

/* Is the block argument &ex of send id of one kind whatever the types come to: its method's own `&b`, or a local whose
   every write stores a Proc, a Method or nil (never a Symbol, so no conversion or Symbol snapshot is needed)? */
static int dsend_block_one_kind(Compiler *c, int id, int blk, int ex) {
  const NodeTable *nt = c->nt;
  if (dsend_own_block(c, id, blk)) return 1;
  if (nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  return !fwd_local_may_nil_d(c, ex, 0, 1) && infer_type(c, ex) != TY_SYMBOL && !psb_may_be_symbol(c, ex);
}
/* Does the block argument of send id go through a slot (dsend_hold_block), which it has not yet? Not what is of one kind,
   nor a Proc made in place, nor in a defined?, which runs nothing. */
static int dsend_slot_due(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_call_block_arg(nt, id), ex = blk >= 0 ? nt_ref(nt, blk, "expression") : -1;
  if (ex < 0 || nt_int(nt, blk, "dsend_slot", 0)) return 0;
  ex = nt_paren_peel((NodeTable *)nt, ex);
  NodeKind xk = nt_kind(nt, ex);
  if (xk == NK_SymbolNode || xk == NK_NilNode || xk == NK_LambdaNode) return 0;
  if (xk == NK_CallNode) {
    TyKind xt = infer_type(c, ex);
    if (xt == TY_PROC || xt == TY_METHOD) return 0;
  }
  return !dsend_block_one_kind(c, id, blk, ex) && !in_defined_operand(c, id);
}
/* Has an operand of send id no type yet? What is held ahead of a conversion, and how, asks whether a splat converts. */
static int dsend_operands_untyped(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int n = 0, recv = nt_ref(nt, id, "receiver");
  const int *av = nt_call_args(nt, id, &n);
  for (int k = 0; k < n; k++) {
    int ex = nt_kind(nt, av[k]) == NK_SplatNode ? nt_ref(nt, av[k], "expression") : -1;
    if (ex >= 0 && !splat_of_array(c, ex) && infer_type(c, ex) == TY_UNKNOWN) return 1;
  }
  return recv >= 0 && infer_type(c, recv) == TY_UNKNOWN;
}
/* Is id a send with a block argument whose calls are not made yet: they wait in the optimistic rounds for its slot? */
int dsend_waits(const NodeTable *nt, int id) {
  int made = 0;
  if (!g_infer_optimistic || !dsend_runtime_name(nt, id) || nt_call_block_arg(nt, id) < 0) return 0;
  nt_arr(nt, id, "dyn_send_arms", &made);
  return !made;
}
/* Block argument blk reads slot, which is written for it alone: a copy of the two still names the ones it was made from
   (dsend_slot) */
static void dsend_slot_pair(NodeTable *nt, int blk, int slot) {
  nt_node_set_int(nt, blk, "dsend_slot", slot + 1);
  nt_node_set_int(nt, slot, "dsend_slot_of", blk + 1);
}
/* The block argument of a send by a run-time name, in a local of the send's own, its slot:

     recv.send(name, arg, &x)   ->   (__dsblk_N = x; recv.send(name, arg, &__dsblk_N))

   The calls the send may make each read the slot, and convert nothing: a conversion of the send's block argument is
   made in the slot's one write (dsend_slot_set), whichever round finds that x needs one. Where x or a conversion may
   run code, what acts in the receiver and the arguments is held ahead of it, in order (fwd_hoist_callable). An
   Enumerator made in the receiver is held too: a pass that walks what it walks takes it apart for one call.
   `a&.send(name, &b)` tests a first, so nothing is read or converted for nil. */
static int dsend_hold_block(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int due = dsend_slot_due(c, id), recv = nt_ref(nt, id, "receiver");
  if (due && g_infer_optimistic && dsend_operands_untyped(c, id)) return 0;
  int split = due && nt_safe_nav(nt, id) && recv >= 0;
  if (split) {
    id = fwd_split_safe_nav(c, id);
    recv = nt_ref(nt, id, "receiver");
  }
  int made = recv >= 0 && fwd_enum_maker(c, recv), base = nt->count, encl = c->nscope[id];
  if (!due && !made) return 0;
  int *ahead = NULL, n = 0, held = -1, nh = 0;
  if (made) nt_node_set_ref(nt, id, "receiver", fwd_hoist_temp(c, id, DSA_TEMP, recv, &held, &nh));
  if (due) {
    int blk = nt_ref(nt, id, "block"), ex = nt_paren_peel(nt, nt_ref(nt, blk, "expression"));
    int decl = an_local_block(nt, id);
    fwd_hoist_callable(c, id, blk, "__dsblk", decl, &ex, TY_UNKNOWN, 1, 1, &ahead, &n);
    dsend_slot_pair(nt, blk, ahead[n - 1]);
  }
  int *stm = sp_xmalloc(sizeof(int) * (size_t)(nh + n + 1));
  if (nh) stm[0] = held;
  if (n) memcpy(stm + nh, ahead, sizeof(int) * (size_t)n);
  comp_stamp_new_scope(c, base, encl);
  fwd_wrap_call(c, id, stm, nh + n);
  free(ahead); free(stm);
  return 1;
}
/* See analyze_internal.h. */
int dsend_slot(Compiler *c, int blk) {
  NodeTable *nt = (NodeTable *)c->nt;
  int w = (int)nt_int(nt, blk, "dsend_slot", 0) - 1;
  if (w < 0) return -1;
  const char *nm = nt_str(nt, nt_ref(nt, blk, "expression"), "name");
  if (!nm) return -1;
  if (nt_int(nt, w, "dsend_slot_of", 0) == blk + 1) return w;
  /* (a copy, of the method or of a literal block around the send: its own write, ahead of the send) */
  const int *par = nt_parents(nt);
  for (int p = par[blk]; p >= 0 && nt_kind(nt, p) != NK_DefNode; p = par[p]) {
    int n = 0;
    const int *st = nt_kind(nt, p) == NK_StatementsNode ? nt_arr(nt, p, "body", &n) : NULL;
    for (int k = 0; k < n; k++)
      if (nt_kind(nt, st[k]) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, st[k], "name"), nm)) {
        dsend_slot_pair(nt, blk, st[k]);
        return st[k];
      }
  }
  return -1;
}
/* See analyze_internal.h. */
int dsend_slot_set(Compiler *c, int slot, int hold, int val, int base) {
  NodeTable *nt = (NodeTable *)c->nt;
  int st[2] = { hold, val };
  if (hold >= 0) {
    int pr = nt_new_node(nt, "ParenthesesNode");
    nt_node_set_ref(nt, pr, "body", ast_stmts(nt, st, 2));
    val = pr;
  }
  nt_node_set_ref(nt, slot, "value", val);
  comp_stamp_new_scope(c, base, c->nscope[slot]);
  return 1;
}
/* The value of a slot in a local the conversion reads by name; *ex becomes its read. The write */
int dsend_slot_hold(Compiler *c, int slot, int *ex) {
  NodeTable *nt = (NodeTable *)c->nt;
  char tn[128];
  snprintf(tn, sizeof tn, "__dsval_%s", comp_node_tag(c, slot));
  int w = ast_lvar_write(nt, tn, *ex);
  scope_local_intern(comp_scope_of(c, slot), tn);
  *ex = ast_lvar_read(nt, tn);
  return w;
}
/* ...of each that has no calls yet: ahead of the passes that convert a block argument */
int desugar_send_block_slots(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int f = 0; send_family_names[f]; f++)
    for (int id = an_calls_named_first(c, send_family_names[f]); id >= 0 && id < n0; id = an_calls_named_next(id)) {
      int dn = 0;
      nt_arr(nt, id, "dyn_send_arms", &dn);
      if (dn == 0 && dsend_runtime_name(nt, id) && nt_call_block_arg(nt, id) >= 0 && !in_defined_operand(c, id) &&
          !send_family_user_answers(c, id, nt_ref(nt, id, "receiver"), send_family_names[f]))
        changed |= dsend_hold_block(c, id);
    }
  return changed;
}
/* Is argument i of a receiverless call of cn only a text, `t("send")` with `def t(label) = puts("#{label}: ...")`: does
   the one def of the name, at the top level, read the parameter in an interpolation or as what puts prints alone? */
static int dsend_label_arg(Compiler *c, const int *par, const char *cn, int i) {
  const NodeTable *nt = c->nt;
  int si = an_scopes_named_first(c, cn);
  if (si < 0 || an_scopes_named_next(c, cn, si) >= 0) return 0;
  const Scope *sc = &c->scopes[si];
  if (sc->class_id >= 0 || sc->is_cmethod || i >= sc->nparams || (sc->rest_idx >= 0 && i >= sc->rest_idx) || !sc->pnames[i]) return 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, rd) {
    if (c->nscope[rd] != si || !sp_streq(nt_str(nt, rd, "name"), sc->pnames[i])) continue;
    int p = par[rd], g = p >= 0 ? par[p] : -1;
    if (p >= 0 && nt_kind(nt, p) == NK_InterpolatedStringNode) continue;
    if (g >= 0 && nt_kind(nt, p) == NK_StatementsNode && nt_kind(nt, g) == NK_EmbeddedStatementsNode) continue;
    if (g >= 0 && nt_kind(nt, p) == NK_ArgumentsNode && nt_kind(nt, g) == NK_CallNode && nt_ref(nt, g, "receiver") < 0 &&
        sp_streq(nt_str(nt, g, "name"), "puts")) continue;
    return 0;
  }
  return 1;
}
/* Is literal id no value a send by a run-time name may get: the name a call or an alias is written with,
   `o.send(:send, :m)`, `alias s send`, an argument of a call since rewritten, a label, or what `==` compares? */
static int dsend_name_written(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int args = par[id], n = 0;
  if (args >= 0 && nt_kind(nt, args) == NK_AliasMethodNode) return 1;
  if (args >= 0 && nt_kind(nt, args) == NK_CallNode && nt_ref(nt, args, "receiver") == id && nt_name_is(nt, args, SYM_EQ)) return 1;
  if (args < 0 || nt_kind(nt, args) != NK_ArgumentsNode) return 0;
  int call = par[args];
  if (call < 0) return 1;
  const char *cn = nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  if (!cn) return 0;
  const int *av = nt_call_args(nt, call, &n);
  int at = 0;
  while (at < n && av[at] != id && nt_kind(nt, av[at]) != NK_SplatNode) at++;
  if (at < n && av[at] == id && nt_ref(nt, call, "receiver") < 0 && dsend_label_arg(c, par, cn, at)) return 1;
  /* (`o.send(:send, :send, :m)`: each is the name of the send before it) */
  for (int k = 0; is_send_family(cn) && k < n; k++) {
    if (av[k] == id) return 1;
    const char *v = an_literal_name(nt, av[k]);
    if (!v || !is_send_family(v)) break;
  }
  return (n > 0 && av[0] == id && (is_bound_method_maker(cn) || sp_streq(cn, "respond_to?") || sp_streq(cn, "attach_function"))) ||
         sp_streq(cn, "==") || sp_streq(cn, "alias_method") || sp_streq(cn, "undef_method") || sp_streq(cn, "remove_method");
}
/* Which of send's own names may a send be given, `o.__send__(n, :m)` with n :send: those the program spells as a
   literal, a bit for each of names. */
static int dsend_spells_send(Compiler *c, char *const *names, int n) {
  const NodeTable *nt = c->nt;
  static const NodeKind lit[] = { NK_SymbolNode, NK_StringNode };
  int set = 0;
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, lit[k], id) {
      const char *v = nt_str(nt, id, k ? "content" : "value");
      for (int i = 0; v && i < n; i++) if (names[i] && sp_streq(v, names[i]) && !dsend_name_written(c, id)) set |= 1 << i;
    }
  return set;
}

/* A send of a computed name that was given its arms while its receiver was known for an object of one class
   (dsend_one_class) has none for the other classes' names, nor for a method_missing of theirs: once the receiver may
   hold any value, its arms are made again. */
static void dsend_widened_again(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int f = 0; send_family_names[f]; f++)
    for (int id = an_calls_named_first(c, send_family_names[f]); id >= 0; id = an_calls_named_next(id)) {
      int recv = nt_ref(nt, id, "receiver");
      if (!nt_int(nt, id, "dsend_one_class", 0) || recv < 0 || infer_type(c, recv) != TY_POLY) continue;
      nt_node_set_int(nt, id, "dsend_one_class", 0);
      nt_node_set_arr(nt, id, "dyn_send_arms", NULL, 0);
      nt_pass_flag_clear(nt, id, NT_PF_DYN_SEND_COMPLETE);
    }
}

static int desugar_dynamic_send_inner(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  dsend_widened_again(c);
  int n0 = nt->count, changed = 0;
  int *scalls = NULL, nscalls = 0;
  if (!dsend_has_pending_site(c, nt, n0, &scalls, &nscalls)) return 0;

  ANameHash *open = NULL;
  int nscopes = c->nscopes, ncand = 0, ndef = 0;
  char **cand = dsend_candidates_ex(c, &ncand, &ndef);
  char **picked = (char **)sp_xmalloc(sizeof(char *) * (size_t)(ncand > 0 ? ncand : 1));
  ANameHash kwdefs = {0}; int kwdefs_made = 0;
  char **lits = (char **)sp_xmalloc(sizeof(char *) * (size_t)(ncand > 0 ? ncand : 1));
  DsendMmBlocks mm_blocks = {0};
  const char *held[16]; int nheld = -1;
  char send_nm[] = "send", usend_nm[] = "__send__", psend_nm[] = "public_send";
  char *again_use[] = { NULL, send_nm, usend_nm, psend_nm };
  /* (ahead of the arms, whose nodes have no scope until they are stamped) */
  const int spells_send = dsend_spells_send(c, again_use, 4);

  for (int qi = 0; qi < nscalls; qi++) {
    int id = scalls[qi];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !is_send_family(nm)) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (send_family_user_answers(c, id, recv, nm)) continue;
    if (recv < 0) {
      Scope *ss = comp_scope_of(c, id);
      if (!ss) continue;
      int sac; const int *sav = nt_call_args(nt, id, &sac);
      if (sac < 1 || !sav || nt_is_str_or_sym_kind(nt_kind(nt, sav[0]))) continue;
      int sn = nt_new_node(nt, "SelfNode");
      if (sn < 0) continue;
      comp_stamp_nodes_from(c, sn, id);
      nt_set_self_receiver(nt, id, sn);
      recv = sn;
      changed = 1;
    }
    int sock = 0;
    if (sp_streq(nm, "send") && recv >= 0 && sp_feature_required("socket")) {
      TyKind rt = infer_type(c, recv);
      if (rt == TY_IO || socket_send_untyped(nt, id, rt)) continue;
      sock = socket_send_boxed(c, nt, id, rt);
    }
    { int dn = 0; nt_arr(nt, id, "dyn_send_arms", &dn);
      if (dn > 0 || dsend_slot_due(c, id)) continue; }
    int args = nt_ref(nt, id, "arguments");
    if (args < 0) continue;
    int argc = 0; const int *argv = nt_arr(nt, args, "arguments", &argc);
    if (argc < 1 || !argv) continue;
    NodeKind a0_k = nt_kind(nt, argv[0]);
    if (a0_k == NK_SymbolNode || (a0_k == NK_StringNode && !sock)) continue;

    DsendSite st;
    memset(&st, 0, sizeof st);
    st.id = id; st.nm = nm; st.recv = recv;
    st.splat_src = st.splat_kwh = st.class_recv = st.obj_recv = st.nprog = st.cmmk = -1;
    char sock_lit[256];
    if (sock && a0_k == NK_StringNode) {
      snprintf(sock_lit, sizeof sock_lit, "%s", nt_str(nt, argv[0], "content"));
      st.sock_name = sock_lit;
    }
    if ((argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode)) &&
        nt_kind(nt, argv[0]) == NK_SplatNode) {
      int se = nt_ref(nt, argv[0], "expression");
      if (se < 0) {
        se = nt_new_node(nt, "LocalVariableReadNode");
        if (se < 0) continue;
        nt_node_set_str(nt, se, "name", "__anon_rest");
        comp_stamp_nodes_from(c, se, id);
        args = nt_ref(nt, id, "arguments"); argv = nt_arr(nt, args, "arguments", &argc);
      }
      if (!nt_is_lvar_or_ivar_read_kind(se >= 0 ? nt_kind(nt, se) : NK_NONE)) continue;
      st.splat_src = se;
      if (argc == 2) st.splat_kwh = argv[1];
    }
    if (nt_int(nt, id, "dsend_splat_name", 0)) st.splat_src = nt_ref(nt, argv[0], "receiver");
    st.nrest = argc - 1;
    if (st.nrest > 64) continue;
    st.use = cand; st.nuse = ncand;
    unsigned waits = c->send_name_waits;
    st.computed = an_send_computes_name(c, id, argv[0]) || nt_int(nt, id, "dtb_any", 0);
    int late = !st.computed && waits != c->send_name_waits;
    if (!nt_int(nt, id, "dsend_first_type", 0) && (late || (st.computed && dsend_name_is_slice(c, argv[0], 0))))
      nt_node_set_int(nt, id, "dsend_first_type", 1 + (int)infer_type(c, recv));
    if (late) continue;
    st.fwd_name = !st.computed && an_missing_name_param_any(c, argv[0]);
    dsend_mm_blocks_free(&mm_blocks);
    AnDesugarCaches *ad = ad_caches(c);
    int inner = dtb_helper_of(c, id);
    if (inner >= 0 && !ad->dtb.v[inner].top) inner = -1;
    if (!st.computed)
      dsend_pick_literal_candidates(c, nt, &st, argv[0], cand, ncand, lits, picked, &mm_blocks, held, &nheld);
    else if (inner < 0) {
      int cr = dsend_pick_computed_candidates(c, nt, &st, argv, argc, cand, ncand, ndef, &open, nscopes, held, &nheld);
      if (nt_ref(nt, id, "receiver") != recv) changed = 1;
      if (cr <= 0) {
        if (cr < 0) qi -= dsend_slice_as_element(c, id, argv[0]);
        continue;
      }
    }

    int h = dtb_helper_of(c, id);
    if (h >= 0 && !dtb_is_any(ad->dtb.v[h].cls)) { st.use = (char **)ad->dtb.v[h].names.key; st.nuse = ad->dtb.v[h].names.n; }
    if (h >= 0) ad->dtb.v[h].lowered = 1;
    char **kept = NULL;
    const char *own_names = nt_str(nt, id, "dtb_kept");
    if (own_names) {   /* (the rest went to a helper, dtb_route_most) */
      int n = 0, np = 0;
      kept = sp_xmalloc(sizeof *kept * (size_t)(st.nuse + 1));
      for (int k = 0; k < st.nuse; k++)
        if (dsend_line_listed(own_names, st.use[k])) { kept[n++] = st.use[k]; np += k < st.nprog; }
      st.use = kept; st.nuse = n;
      if (st.nprog >= 0) st.nprog = np;
      st.no_lit_relower = 1;
    }
    if (!sock && !st.sock_name && !own_names &&
        (dtb_route(c, id, recv, nm, st.computed, st.use, st.nuse, 0) || dtb_route_most(c, id, recv, nm, st.computed, st.use, st.nuse))) {
      dsend_free_names(st.own, st.nown);
      changed = 1;
      continue;
    }
    if (st.computed && recv >= 0) nt_node_set_int(nt, id, "dsend_one_class", ty_is_object(infer_type(c, recv)));
    int top_h = -1;
    if (st.sock_name) { st.use = &st.sock_name; st.nuse = 1; }
    for (int k = 0; k < st.nrest; k++) st.rest[k] = argv[k + 1];
    int arg0 = argv[0];
    st.sblk = nt_ref(nt, id, "block");
    st.blk_by_name = mm_blocks.known && st.use == st.own && !mm_blocks.all && st.sblk >= 0 && dsend_mm_own_block(c, id, st.sblk);
    if (st.sblk >= 0 && nt_kind(nt, st.sblk) == NK_BlockNode && recv >= 0) {
      TyKind brt = infer_type(c, recv);
      st.bi_blk = brt != TY_CLASS && !ty_is_untyped(brt) && builtin_class_of_type(brt) != NULL;
    }
    int drun = 0, dsplat = 0;
    for (int k = 1; k < argc; k++)
      if (nt_kind(nt, argv[k]) == NK_SplatNode && subtree_has_side_effect(c, argv[k])) dsplat = 1;
    st.drt = !dsplat && dsend_recv_local_ok(c, nt, recv, &drun) &&
             (drun || dsend_recv_rebound(c, nt, recv, argv, argc)) ? infer_type(c, recv) : TY_VOID;
    st.nmmk = !sock && !st.sock_name && recv >= 0 && !sp_streq(nm, "method")
              ? dsend_recv_mm_classes(c, id, recv, st.mmk, 16, &st.mm_guard) : 0;
    if (st.nmmk == 0 && !sock && !st.sock_name && recv >= 0 && !sp_streq(nm, "method") &&
        nt_is_const_ref_kind(nt_kind(nt, recv))) {
      int k = const_node_class_index(c, recv);
      if (k >= 0 && k < c->nclasses && !c->classes[k].is_native_class && c->classes[k].core_slot < 0 &&
          call_target(c, id, k, METHOD_MISSING_NAME, CT_CMETHOD, NULL) >= 0) {
        st.cmmk = k; st.mm_guard = 0;
      }
    }
    if (!sock && !st.sock_name && !own_names && !st.fwd_name && st.splat_src < 0 && st.nmmk == 0 && st.cmmk < 0 && inner < 0)
      top_h = dtb_top_route(c, id, recv, nm, argv, argc, &st.use, &st.nuse, &kept);
    int base = nt->count;
    if (st.splat_src >= 0 && !nt_int(nt, id, "dsend_splat_name", 0)) dsend_rewrite_splat_name(c, &st);
    for (int k = 0; k < st.nrest; k++) {
      NodeKind rk = nt_kind(nt, st.rest[k]);
      if (rk == NK_SplatNode || rk == NK_KeywordHashNode) st.rest_variadic = 1;
    }
    int *arms = (int *)sp_xmalloc(sizeof(int) * (size_t)(st.nuse + 4));
    int narm = 0, nreused = 0;
    char *noblk_was = nt_str(nt, id, "dsend_noblk_names") ? sp_xstrdup(nt_str(nt, id, "dsend_noblk_names")) : NULL;
    Buf noblk = {0}, amiss = {0};
    const char *kwl = nt_str(nt, id, "dsend_kwless_args");
    for (int k = 0; k < st.nuse; k++) {
      if (dsend_build_arm(c, nt, &st, k, arg0, &mm_blocks, noblk_was, &open, nscopes,
                          &kwdefs, &kwdefs_made, &kwl, &noblk, &amiss, arms, &narm, &nreused) < 0)
        break;
      /* (with no arm the send would be refused, where CRuby raises as it runs) */
      if (k == st.nuse - 1 && !narm && amiss.len && !st.self_any_side && st.nmmk <= 0 && st.cmmk < 0 && top_h < 0 &&
          recv >= 0 && nt_kind(nt, recv) == NK_SelfNode) {
        st.self_any_side = 1; k = -1; amiss.len = 0;
      }
    }
    /* (an arm that sends again, with the arguments left; that send has no such arm of its own) */
    if (spells_send && !sock && !st.sock_name && recv >= 0 && st.nrest > 0 && !sp_streq(nm, "method") &&
        (!st.own || mm_blocks.known || st.computed) && !nt_int(nt, id, "dsend_again", 0)) {
      DsendSite again = st;
      again.use = again_use; again.nuse = 4; again.nprog = -1;
      for (int k = 1; k < 4; k++)
        if (spells_send & 1 << k &&
            dsend_build_arm(c, nt, &again, k, arg0, &mm_blocks, noblk_was, &open, nscopes,
                            &kwdefs, &kwdefs_made, &kwl, &noblk, &amiss, arms, &narm, &nreused) > 0) {
          nt_node_set_int(nt, arms[narm - 1], "dsend_again", 1);
          /* (`public_send(:send, :m)` reaches a private m, and refuses a private send of the program's) */
          if (k < 3 && !program_defines_name(nt, nt->count, again_use[k]) && !elab_method_versions(c, again_use[k])) nt_set_vis_enforce(nt, arms[narm - 1], 0);
        }
    }
    int mm_tests[16], nmm_tests = 0;
    if (st.nmmk > 0 || st.cmmk >= 0)
      dsend_build_mm_arm(c, nt, &st, st.use == picked, arms, &narm, mm_tests, &nmm_tests);
    if (top_h >= 0) {
      arms[narm++] = dtb_top_arm(c, id, recv, top_h, st.rest, st.nrest);
      cplan_ver_pin(c, arms[narm - 1], ad->dtb.v[top_h].scope);
    }
    nt_node_set_arr(nt, id, "dyn_send_arms", arms, narm);
    if (!nreused)
      for (int g = 0; g < DSEND_MISS_MAX; g++)
        if (nt_str(nt, id, dsend_miss_names_key[g])) nt_node_set_str(nt, id, dsend_miss_names_key[g], "");
    nt_node_set_arr(nt, id, "dyn_send_old_arms", NULL, 0);
    if (noblk.len || noblk_was) nt_node_set_str(nt, id, "dsend_noblk_names", noblk.p ? noblk.p : "");
    free(noblk.p); free(noblk_was);
    if (st.no_lit_relower) nt_node_set_int(nt, id, "dyn_send_no_lit_relower", 1);
    if (sock) nt_node_set_int(nt, id, "sock_send", 1);
    if (amiss.len) nt_node_set_str(nt, id, "dyn_arity_miss", amiss.p);
    free(amiss.p);
    dsend_hoist_recv_and_finalize(c, nt, &st, base, arms, narm, mm_tests, nmm_tests);
    free(arms);
    free(kept);
    dsend_free_names(st.own, st.nown);
    if (narm > 0) changed = 1;
  }
  free(scalls);

  if (open) {
    for (int i = 0; i < nscopes; i++) anh_free(&open[i]);
    free(open);
  }
  dsend_mm_blocks_free(&mm_blocks);
  free(picked); free(lits);
  anh_free(&kwdefs);
  dsend_free_names(cand, ncand);
  return changed;
}

/* `method(name).call(args)` with a NAME known only at run time is
   `send(name, args)`: both reach private methods, and the call is the only
   use of the Method. Rewritten so the runtime-name send lowering dispatches
   it (or refuses it where it cannot, a receiverless one at the top level);
   left alone, the call on an unresolved Method compiled to an unconditional
   NoMethodError raise (#6484). A program defining its own `method` keeps it. */
/* ...and with a literal name, `r.method(:sym).call(args)` where r is a variable and sym is the name of a class
   method of the program's: r may hold a class, whose class method the Method of a typed capture does not find
   where the class is known only at run time; the send dispatches on the class value as on any other receiver */
static int method_call_class_value_lit(Compiler *c, int m, int sym) {
  const NodeTable *nt = c->nt;
  int r = nt_ref(nt, m, "receiver");
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_SelfNode;
  if (rk != NK_LocalVariableReadNode || nt_int(nt, r, "depth", 0) != 0) return 0;
  /* (a parameter of the def the call is in, whose values come from the def's callers) */
  const Scope *sc = comp_scope_of(c, m);
  const char *rn = nt_str(nt, r, "name");
  int param = 0;
  for (int i = 0; sc && sc->def_node >= 0 && nt_kind(nt, sc->def_node) == NK_DefNode && rn && i < sc->nparams; i++)
    if (sc->pnames[i] && sp_streq(sc->pnames[i], rn)) param = 1;
  const char *nm = nt_str(nt, sym, "value");
  if (!param || !nm) return 0;
  /* (a public_method capture keeps its Method capture so capture-time NameError runs ahead of `.call` arguments) */
  if (nt_pass_flag(nt, m, NT_PF_PUBLIC_CAPTURE)) return 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].is_cmethod && c->scopes[s].name && sp_streq(c->scopes[s].name, nm)) return 1;
  return 0;
}
int desugar_method_call_runtime_name(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (an_calls_named_first(c, "method") < 0) return 0;
  int n0 = nt->count, changed = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const char *sn = c->scopes[s].name;
    if (sn && sp_streq(sn, "method")) return 0;
  }
  static const char *const calls_of[] = { "call", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_CALL)) continue;
    int m = nt_ref(nt, id, "receiver");
    if (m < 0 || nt_kind(nt, m) != NK_CallNode || !nt_name_is(nt, m, SYM_METHOD)) continue;
    if (nt_ref(nt, m, "block") >= 0) continue;
    int mac; const int *mav = nt_call_args(nt, m, &mac);
    if (mac != 1 || !mav) continue;
    NodeKind k0 = nt_kind(nt, mav[0]);
    if ((k0 == NK_SymbolNode && !method_call_class_value_lit(c, m, mav[0])) || k0 == NK_StringNode || k0 == NK_SplatNode)
      continue;
    int cac; const int *cav = nt_call_args(nt, id, &cac);
    int *nv = (int *)malloc(sizeof(int) * (size_t)(cac + 1));
    if (!nv) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    /* (the send's own name: the capture left behind is still a capture the builtin's Method desugar sees, which
       retargets its Symbol at the wrapper it makes, and the send then called the wrapper by name with the receiver
       as its self; a name the run time makes is no Symbol that desugar retargets) */
    nv[0] = nt_kind(nt, mav[0]) == NK_SymbolNode ? nt_clone_subtree(nt, mav[0]) : mav[0];
    for (int i = 0; i < cac; i++) nv[i + 1] = cav[i];
    int na = ast_args(nt, nv, cac + 1);
    free(nv);
    comp_grow_node_arrays(c);
    c->nscope[na] = c->nscope[id];
    nt_node_set_ref(nt, id, "receiver", nt_ref(nt, m, "receiver"));
    /* (a public_method reaches only a public one: desugar_public_method) */
    nt_node_set_str(nt, id, "name", nt_pass_flag(nt, m, NT_PF_PUBLIC_CAPTURE) ? "public_send" : "send");
    nt_node_set_ref(nt, id, "arguments", na);
    nt_node_set_int(nt, id, "method_call", 1);
    if (nt_pass_flag(nt, m, NT_PF_PUBLIC_CAPTURE)) nt_node_set_int(nt, id, "public_method_call", 1);
    changed = 1;
  }
  free(calls);
  return changed;
}

/* Is variable read v, splatted into a send, a list whose elements are the arguments: a rest parameter, or an Array? Any
   other value may be the name alone (`r.send(*s)`, s :to_i or [:+, 3]), whose own `[0]` is no name. */
static int send_splat_is_list(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  TyKind t = infer_type(c, v);
  if (ty_is_array(t) || ty_is_obj_array(t)) return 1;
  const char *vn = nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
  return vn && (sp_streq(vn, "__anon_rest") || comp_scope_rest_param_is(comp_scope_of(c, v), vn));
}
/* `r.send(*list, x)`: the name is the first of all the arguments make, `r.send((all = [*list, x])[0], *all.drop(1))`. A
   splat alone of a list (send_splat_is_list) is desugar_dynamic_send's own, one of an Array literal
   expand_static_splat_args'. */
int desugar_send_splat_name(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const sends[] = { "send", "__send__", "public_send", NULL };
  int n0 = nt->count, changed = 0, *calls, ncalls = an_calls_named_any(c, sends, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q], argc = 0;
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    const int *argv = nt_call_args(nt, id, &argc);
    if (!nm || argc < 1 || nt_kind(nt, argv[0]) != NK_SplatNode) continue;
    int kwh = nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode ? argv[argc - 1] : -1, n = argc - (kwh >= 0);
    int from = nt_ref(nt, argv[0], "expression"), recv = nt_ref(nt, id, "receiver");
    if (n == 1 && (from < 0 || nt_kind(nt, from) == NK_ArrayNode ||
                   (nt_is_lvar_or_ivar_read_kind(nt_kind(nt, from)) && send_splat_is_list(c, from)))) continue;
    if ((sp_streq(nm, "send") && sp_feature_required("socket")) || send_family_user_answers(c, id, recv, nm)) continue;
    int plain = 1;
    for (int i = 0; i < n && plain; i++)
      plain = nt_kind(nt, argv[i]) == NK_SplatNode ? nt_ref(nt, argv[i], "expression") >= 0 : !nt_is_nonpos_arg_kind(nt_kind(nt, argv[i]));
    if (!plain) continue;
    char all[40];
    snprintf(all, sizeof all, "__send_all%d", id);
    scope_local_intern(comp_scope_of(c, id), all);
    int *els = sp_xmalloc(sizeof(int) * (size_t)n);   /* (the table's own list may move as nodes are made) */
    memcpy(els, argv, sizeof(int) * (size_t)n);
    int list = fwd_new_node_like(nt, id, "ArrayNode");
    nt_node_set_arr(nt, list, "elements", els, n);
    free(els);
    int w = fwd_new_node_like(nt, id, "LocalVariableWriteNode");
    nt_node_set_str(nt, w, "name", all);
    nt_node_set_int(nt, w, "depth", 0);
    nt_node_set_ref(nt, w, "value", list);
    int name = fwd_new_call(nt, w, "[]", nt_new_int(nt, 0)), sn = fwd_new_node_like(nt, id, "SplatNode");
    nt_mark_builtin_call(nt, name);
    int read = nt_new_local_of(nt, "LocalVariableReadNode", w);
    nt_copy_loc(nt, read, id);
    nt_node_set_int(nt, read, "depth", 0);
    int drop = fwd_new_call(nt, read, "drop", nt_new_int(nt, 1)), nv[3] = { name, sn, kwh };
    nt_mark_builtin_call(nt, drop);
    nt_node_set_ref(nt, sn, "expression", drop);
    nt_node_set_ref(nt, id, "arguments", ast_args(nt, nv, kwh >= 0 ? 3 : 2));
    changed = 1;
    comp_stamp_nodes_from(c, list, id);
  }
  free(calls);
  return changed;
}

/* The builtin class `K.instance_method(name)` asks, K a constant the program gives no class of its own; NULL
   otherwise. *ci is the program's class of the constant (a reopening of the builtin too), -1 for none. */
const char *dyn_instance_method_class(Compiler *c, int id, int *ci) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  *ci = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) ? const_node_class_index(c, recv) : -1;
  const char *kn = *ci >= 0 ? c->classes[*ci].name :
                   recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
  return kn && (*ci < 0 || is_builtin_reopen(kn)) && (core_class_ancestors(kn) || is_builtin_module_name(kn)) ? kn : NULL;
}
/* `K.instance_method(name)` by a name only the run gives, K a constant: an arm `K.instance_method(:m)` per name K's
   instances answer, as desugar_dynamic_method makes a `method`'s. A builtin's names are those the program spells as
   a literal, and the call's default refuses the rest at run time (emit_dyn_instance_method_miss). */
static int desugar_dynamic_instance_method(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *ids, n = an_calls_named_if(c, is_instance_method_name, nt->count, &ids), changed = 0;
  for (int q = 0; q < n; q++) {
    int id = ids[q], argc = 0, dn = 0, ci;
    const int *argv = nt_call_args(nt, id, &argc);
    nt_arr(nt, id, "dyn_send_arms", &dn);
    if (dn > 0 || argc != 1 || !nt_name_is(nt, id, SYM_INSTANCE_METHOD) || method_sym_arg(c, id) ||
        nt_ref(nt, id, "block") >= 0 || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) continue;
    const char *bcls = dyn_instance_method_class(c, id, &ci);
    if ((ci < 0 && !bcls) || (ci >= 0 && call_target(c, id, ci, "instance_method", CT_CMETHOD, NULL) >= 0) ||
        an_user_defines_method(c, "instance_method")) continue;
    char **own = NULL;
    int nown = ci >= 0 ? dsend_receiver_names(c, ci, 0, &own) : 0, cap = nown, kept = 0, ncand = 0, ndef = 0;
    ANameHash seen; memset(&seen, 0, sizeof seen);
    for (int k = 0; k < nown; k++) {
      MethodLookup ml = { .def_class = -1 };
      const char *wb = setter_base(own[k]);
      if (!anh_has(&seen, own[k]) && (call_target(c, -1, ci, own[k], 0, &ml) >= 0 || ml.kind == ML_ATTR ||
                                      (wb && call_attr_target(c, id, ci, wb, CT_ATTR | CT_WRITER, NULL)))) {
        anh_add(&seen, own[k]);
        own[kept++] = own[k];
      }
      else free(own[k]);
    }
    nown = kept;
    /* (a send's candidates leave out the initializers, which a capture takes) */
    static const char *const inits[] = { "initialize", "initialize_copy" };
    for (int k = 0; ci >= 0 && k < 2; k++)
      if (call_target(c, -1, ci, inits[k], 0, NULL) >= 0) dsend_add_name(&own, &nown, &cap, &seen, inits[k]);
    char **cand = bcls ? dsend_candidates_ex(c, &ncand, &ndef) : NULL;
    for (int k = 0; k < ncand; k++) {
      if (builtin_instance_method_known(bcls, cand[k]) || builtin_method_answers(bcls, cand[k], 1)) dsend_add_name(&own, &nown, &cap, &seen, cand[k]);
      free(cand[k]);
    }
    free(cand);
    /* (a class none of whose names is spelled still has the default: the one method every object has carries it) */
    if (nown == 0 && (bcls || !comp_class_is_module(c, &c->classes[ci]))) dsend_add_name(&own, &nown, &cap, &seen, "equal?");
    anh_free(&seen);
    if (nown > 0) {
      int base = nt->count, *arms = sp_xmalloc(sizeof(int) * (size_t)nown), recv = nt_ref(nt, id, "receiver");
      for (int k = 0; k < nown; k++) {
        int sym = ast_sym(nt, own[k]);
        nt_node_set_int(nt, sym, "dyn_sym", 1);
        arms[k] = ast_call(nt, nt_clone_subtree(nt, recv), "instance_method", ast_args(nt, &sym, 1));
        nt_node_set_str(nt, arms[k], "dyn_name", own[k]);
        nt_node_set_int(nt, arms[k], "dyn_of", id);
        comp_sym_intern(c, own[k]);
      }
      nt_node_set_arr(nt, id, "dyn_send_arms", arms, nown);
      free(arms);
      comp_stamp_nodes_from(c, base, id);
      changed = 1;
    }
    dsend_free_names(own, nown);
  }
  free(ids);
  return changed;
}

/* The names only the compiler's own literals spell, into set: such a
   literal has no line. A lowered send's method_missing and a conversion's
   hook name methods the program never does, whose arm on a boxed receiver
   has nothing to call. */
static void dsend_made_names(Compiler *c, ANameHash *set) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = { NK_SymbolNode, NK_StringNode };
  ANameHash src; memset(&src, 0, sizeof src);
  for (int made = 0; made < 2; made++)
    for (int w = 0; w < 2; w++)
      NT_FOREACH_KIND(nt, kinds[w], y) {
        if (nt_int(nt, y, "dyn_sym", 0)) continue;   /* (an arm, of a name taken before) */
        const char *v = (nt_int(nt, y, "node_line", 0) <= 0) == made ? nt_str(nt, y, w ? "content" : "value") : NULL;
        ANameHash *to = made ? set : &src;
        if (v && *v && !anh_has(&src, v) && !anh_has(to, v)) anh_add(to, v);
      }
  anh_free(&src);
}
/* A singleton alias has no scope of its own. Index the names once for
   the captures whose receiver can hold a class. */
static void dsend_class_aliases(Compiler *c, ANameHash *aliases) {
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (!ci->alias_sg) continue;
    for (int a = 0; a < ci->naliases; a++) {
      const char *nm = ci->alias_new[a];
      if (ci->alias_sg[a] && nm && !anh_has(aliases, nm) &&
          call_target(c, -1, k, nm, CT_CMETHOD | CT_SHARED, NULL) >= 0)
        anh_add(aliases, nm);
    }
  }
}
static int dsend_capture_class_method(Compiler *c, const char *name) {
  for (int i = an_scopes_named_first(c, name); i >= 0; i = an_scopes_named_next(c, name, i)) {
    const Scope *sc = &c->scopes[i];
    if (sc->is_cmethod && sc->class_id >= 0 && !name_is_synth_method(c, name)) return 1;
  }
  return 0;
}
static int desugar_dynamic_method_inner(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  ANameHash aliases = {0};
  int aliases_ready = 0;
  int n0 = nt->count, changed = 0;
  static const char *const m_names[] = { "method", NULL };
  int *mcalls = NULL, nmcalls = an_calls_named_any(c, m_names, n0, &mcalls);
  /* bam_split_user_method below can grow n0 to nt->count so the newly split
     builtin arm gets its dispatch arms in the same pass; tail walks [orig_n0, n0). */
  int tail = n0;
  for (int qi = 0; qi < nmcalls || tail < n0; ) {
    int id = qi < nmcalls ? mcalls[qi++] : tail++;
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_METHOD)) continue;
    int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), argc = 0, dn = 0;
    if (args >= 0) nt_arr(nt, args, "arguments", &argc);
    nt_arr(nt, id, "dyn_send_arms", &dn);
    if (argc != 1 || method_sym_arg(c, id) || nt_int(nt, id, "user_method_call", 0)) continue;
    /* (arms made while the receiver was of one type, which the inference has since widened, lack the methods of the
       others: made again) */
    if (dn > 0) {
      TyKind was = (TyKind)nt_int(nt, id, "dyn_method_recv", TY_POLY), now = was != TY_POLY && recv >= 0 ? infer_type(c, recv) : was;
      if (now == was || (now != TY_POLY && !(ty_is_object(was) && ty_is_object(now) &&
                                             is_descendant(c, ty_object_class(was), ty_object_class(now))))) continue;
    }
    if (recv < 0) {
      /* A receiverless `method(name)` in a method is `self.method(name)`, as
         a receiverless send is (desugar_dynamic_send): hashie's
         `method(method_key)` for a key the Mash answers. */
      Scope *ss = comp_scope_of(c, id);
      if (!ss || ss->class_id < 0) continue;
      /* (a call of the class's own `method` is none of Object's, and stays as it is written) */
      if (!cplan_builtin_call(c, id) && call_target(c, id, ss->class_id, "method", ss->is_cmethod ? CT_CMETHOD : CT_METHODS, NULL) >= 0) continue;
      int sn = nt_new_node(nt, "SelfNode");
      if (sn < 0) continue;
      comp_stamp_nodes_from(c, sn, id);
      nt_set_self_receiver(nt, id, sn);
      recv = sn;
      changed = 1;
    }
    TyKind rt = infer_type(c, recv);
    /* (a run-time send's arm named `method` on a class value whose class is unknown only guesses at every class
       method of the program for its capture; skip it as a source capture, as net/protocol's unused
       Protocol.protocol_param is reached through one) */
    if (nt_int(nt, id, "dyn_arm", 0) && rt == TY_CLASS && dsend_class_recv(c, id, recv) < 0) continue;
    /* (the builtin's half, a node past n0, gets its arms in this pass too) */
    if (bam_split_class_method(c, id, recv, NULL, rt)) { changed = 1; n0 = nt->count; continue; }
    if (rt == TY_POLY && bam_split_user_method(c, id, recv, NULL, rt)) { changed = 1; n0 = nt->count; continue; }
    if (nt_int(nt, id, "bcm_kept", 0) && !cplan_builtin_call(c, id)) nt_mark_builtin_call(nt, id);
    int cls = ty_is_object(rt) ? ty_object_class(rt) : -1, own_method = 0;
    if (cls >= 0) own_method = call_target(c, id, cls, "method", CT_METHODS, NULL) >= 0;
    /* the builtin's own (a program `method`'s super, builtin_only): its arms
       are the builtin's too, whatever the class defines */
    int bonly = cplan_builtin_call(c, id);
    /* a class receiver (`self.method(name)` in a `def self.`, doorkeeper's
       `Token.from_request`) answers its own class methods, as its send does */
    int class_recv = rt == TY_CLASS ? dsend_class_recv(c, id, recv) : -1;
    if (class_recv >= 0) own_method = call_target(c, id, class_recv, "method", CT_CMETHOD, NULL) >= 0;
    /* a typed builtin receiver (an Array, a String) answers its class's builtin methods, as a boxed one's arms do */
    /* (true or false: TrueClass and FalseClass answer the same names) */
    const char *tbcls = cls < 0 && rt != TY_POLY && class_recv < 0 && !ty_is_untyped(rt) ?
                        (rt == TY_BOOL ? "TrueClass" : builtin_class_of_type(rt)) : NULL;
    int dynamic_class = rt == TY_CLASS && class_recv < 0;
    if ((cls < 0 && rt != TY_POLY && class_recv < 0 && !tbcls && !dynamic_class) || (own_method && !bonly)) continue;
    char **own = NULL;
    int nown = class_recv >= 0 ? dsend_class_names(c, class_recv, &own) :
               dynamic_class ? 0 : dsend_receiver_names(c, cls, 1, &own);
    int base = nt->count;
    /* a boxed receiver may be a String or an Array as well as an object of the program: a builtin's method the
       program spells as a literal is an arm too (`r.method(:center)` with the name in a variable), as a send's
       candidates are. Not every builtin method, whose arms ran past what a site can hold. */
    /* (a class receiver's too: Class's own, `Foo.method(name)` for :new or :allocate, as its arms beside the class's
       own class methods) */
    int cls_builtin = class_recv >= 0 && !own_method && !bonly;
    if (((rt == TY_POLY || tbcls || dynamic_class) && class_recv < 0 && !own_method) || cls_builtin) {
      const char *held[16];
      int nheld = cls_builtin ? (held[0] = "Class", 1) : tbcls ? (held[0] = tbcls, 1) : dsend_poly_builtin_classes(c, held, 16), bcap = 0, nb = 0, cap = nown;
      /* (a true or false receiver: the facts may hold FalseClass alone, `false.method(name)`, which TrueClass's
         names, the same, were asked under) */
      if (rt == TY_BOOL && tbcls && !cls_builtin) held[nheld++] = "FalseClass";
      char **bn = NULL;
      ANameHash bseen, seen; memset(&bseen, 0, sizeof bseen); memset(&seen, 0, sizeof seen);
      for (int k = 0; k < nheld; k++) {
        int core = builtin_core_class_slot(held[k]);
        if (core >= 0 && !cls_fact_may_hold_builtin(c, recv, core)) continue;
        dsend_add_builtin_names(c, held[k], &bn, &nb, &bcap, &bseen);
      }
      for (int k = 0; k < nown; k++) anh_add(&seen, own[k]);
      int ncand = 0, ndef = 0;
      char **cand = dsend_candidates_ex(c, &ncand, &ndef);
      ANameHash made; memset(&made, 0, sizeof made);
      /* A parameter can hold a class whose own methods are absent from
         the instance list. Use the same names as the computed send. */
      int classes = dynamic_class || (rt == TY_POLY && dsend_may_hold_class(c, recv));
      int computed = classes && an_send_computes_name(c, id, nt_arr(nt, args, "arguments", NULL)[0]);
      if (classes && !aliases_ready) {
        dsend_class_aliases(c, &aliases);
        aliases_ready = 1;
      }
      if (rt == TY_POLY) dsend_made_names(c, &made);
      for (int k = 0; k < ncand; k++) {
        if (classes && (computed || anh_has(&c->dsn.lits, cand[k])) &&
            (dsend_capture_class_method(c, cand[k]) || anh_has(&aliases, cand[k])))
          dsend_add_name(&own, &nown, &cap, &seen, cand[k]);
        if (anh_has(&made, cand[k]) && !an_user_defines_method(c, cand[k])) { free(cand[k]); continue; }
        /* (not a top-level def, Object's private: its arms are the receiver's classes' above. A method of the
           program's of the name is one too where a held class has it, and the dedup keeps it once; a module
           nothing mixes into the builtin does not take the builtin's answer away) */
        /* (a Kernel function's name only where no held class defines its own: Array#select is one) */
        int own_def = 0;
        for (int h = 0; h < nheld && !own_def; h++) {
          int hcore = builtin_core_class_slot(held[h]);
          if (hcore >= 0 && !cls_fact_may_hold_builtin(c, recv, hcore)) continue;
          const char *ow = builtin_method_owner(held[h], cand[k]);
          own_def = ow && !sp_streq(ow, "Kernel") && !sp_streq(ow, "Object") && !sp_streq(ow, "BasicObject");
        }
        int kernel_only = (kernel_private_method(cand[k]) || is_kernel_module_function(cand[k])) && !own_def;
        /* (on a class receiver, Class's own only: new, allocate, superclass; Module's and Kernel's keep their dispatch) */
        if (cls_builtin && !is_new_name(cand[k]) && !sp_streq(cand[k], "allocate") && !sp_streq(cand[k], "superclass") &&
            !sp_streq(cand[k], "subclasses") && !sp_streq(cand[k], "attached_object")) {
          free(cand[k]);
          continue;
        }
        if (anh_has(&bseen, cand[k]) && !kernel_only && call_target(c, id, -1, cand[k], CT_TOP, NULL) < 0)
          dsend_add_name(&own, &nown, &cap, &seen, cand[k]);
        free(cand[k]);
      }
      free(cand);
      anh_free(&made);
      dsend_free_names(bn, nb);
      anh_free(&bseen); anh_free(&seen);
    }
    if (dynamic_class && !nown) { free(own); continue; }
    int *arms = (int *)sp_xmalloc(sizeof(int) * (size_t)(nown > 0 ? nown : 1));
    for (int k = 0; k < nown; k++) {
      int sym = nt_new_node(nt, "SymbolNode"), na = nt_new_node(nt, "ArgumentsNode");
      arms[k] = nt_new_node(nt, "CallNode");
      nt_node_set_str(nt, sym, "value", own[k]);
      nt_node_set_int(nt, sym, "dyn_sym", 1);   /* a candidate's name, not one the program spells */
      nt_node_set_arr(nt, na, "arguments", &sym, 1);
      nt_node_set_ref(nt, arms[k], "receiver", recv);
      nt_node_set_str(nt, arms[k], "name", "method");
      nt_set_ignore_visibility(nt, arms[k], nt_ignore_visibility(nt, id));
      nt_node_set_str(nt, arms[k], "dyn_name", own[k]);
      nt_node_set_int(nt, arms[k], "dyn_of", id);
      if (nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE)) nt_pass_flag_set(nt, arms[k], NT_PF_PUBLIC_CAPTURE);
      if (bonly) nt_mark_builtin_call(nt, arms[k]);
      nt_node_set_ref(nt, arms[k], "arguments", na);
      comp_sym_intern(c, own[k]);
      free(own[k]);
    }
    nt_node_set_arr(nt, id, "dyn_send_arms", arms, nown);
    nt_node_set_int(nt, id, "dyn_method_recv", (int)rt);
    free(arms); free(own);
    comp_stamp_nodes_from(c, base, id);
    changed = 1;
  }
  anh_free(&aliases);
  free(mcalls);
  return changed;
}
/* With the receiver-name memo on, as desugar_dynamic_send has it: the pass
   asks the names a class's instances answer for every `method` call on a
   receiver of the class, or on a boxed one for every module, and asked
   them uncached, each ask walking every method of every class of the set.
   On a Rails application one round's pass was two thirds of a sample. The
   memo's stamps (the class and scope counts) hold here as there. */
int desugar_dynamic_method(Compiler *c) {
  dsn_memo_begin(c);
  int changed = desugar_dynamic_method_inner(c);
  bsu_tab_free();
  changed |= desugar_dynamic_instance_method(c);
  dsn_memo_end(c);
  return changed;
}
