/* analyze_presence.c -- which ivars of an object are set, and in what order
   a listing of them runs.

   Two facts about a class's ivars, decided once by the analysis, before the
   value types and the layout are picked:
     ivs_kind / ivar_set_kind: whether an ivar is set (the presence flag
       its slot keeps, if any);
     ivar_order: in what order the listings (instance_variables, inspect,
       Marshal.dump) list the ivars: the proven order initialize assigns
       them in, or the ranks a slot keeps at run time.
   The facts are kept in Compiler.pres; codegen reads the answers. The
   observation bits (presence_observed) and the families they are asked of
   (presence_family) are computed in analyze.c (an_presence_*). */
#include "analyze_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "repr.h"

/* ---- Is an object's ivar set? ----
   An object lays out every ivar its class can hold, and a slot nothing has
   written yet reads nil -- which instance_variables, instance_variable_
   defined?, defined?(@x) and the default inspect answered as set. CRuby
   lists an ivar only once it is assigned. ivar_set_kind answers, for ivar
   `ivn` of an object of class `cid`:
     0 -- always set: the initialize the class runs writes it at its top
          level, unconditionally (a `super` there runs the parent's);
     1 -- set exactly when it is not nil: every write the program makes to
          it stores a value that is never nil, so a nil slot is unset;
     2 -- neither can be told; reflection lists it as before;
     3 -- the slot has an explicit presence flag: a reflection-only slot,
          or one a read of presence reaches (ivs_tracked). */
static int ivs_writes_toplevel(Compiler *c, int body, const char *ivn, int mi, int depth, int strict);
static int ivs_may_observe(Compiler *c, int n, int mi, int depth, int lvl);
/* Strict, the write must also come before anything that may see the
   object (ivs_may_observe): an observation inside initialize ahead of it
   finds the ivar unset. */
static int ivs_method_sets(Compiler *c, int mi, const char *ivn, int depth, int strict) {
  if (mi < 0 || depth > 16) return 0;
  Scope *m = &c->scopes[mi];
  if (m->def_node < 0 || nt_kind(c->nt, m->def_node) != NK_DefNode) return 0;
  /* a default of an optional parameter, or of an optional keyword, runs
     before the body: one that may see the object finds the ivar unset */
  int ps = strict ? nt_ref(c->nt, m->def_node, "parameters") : -1;
  for (int a = 0; a < 2 && ps >= 0; a++) {
    int dn = 0; const int *ds = nt_arr(c->nt, ps, a ? "keywords" : "optionals", &dn);
    for (int i = 0; i < dn; i++)
      if (ivs_may_observe(c, nt_ref(c->nt, ds[i], "value"), mi, 0, 0)) return 0;
  }
  return ivs_writes_toplevel(c, nt_ref(c->nt, m->def_node, "body"), ivn, mi, depth, strict);
}
/* ...by every initialize a `new` of class cid may run (cplan_new_initializers) */
static int ivs_init_sets(Compiler *c, int cid, const char *ivn, int depth, int strict) {
  int ms[VER_MAX_ARMS], whole, n = cplan_new_initializers(c, cid, ms, VER_MAX_ARMS, &whole);
  if (!whole) return 0;
  for (int i = 0; i < n; i++)
    if (!ivs_method_sets(c, ms[i], ivn, depth, strict)) return 0;
  return n > 0;
}
/* May code under `n`, run in method scope mi, see the object's ivars:
   self handed on (kept in an ivar of its own, it is not), a reflective read
   or a print of a variable, in it or in a method of the program's it calls
   on self (the override of a class below mi's too) or the parent's
   initialize its `super` runs (the plan's for the scope mi: an included
   module's method shares its nodes with its includers' copies)? lvl counts the calls followed; past the
   levels it follows, or on a call back into a method being walked, it
   answers that it may. */
static int ivs_never_nil(Compiler *c, int v);
static int ivs_print_arg_safe(Compiler *c, int v);
static int ivs_may_observe(Compiler *c, int n, int mi, int depth, int lvl);
/* ... in the body of method scope mi. The answer depends on the method
   alone, not on the ivar asked about, so it is kept per scope
   (Compiler.pres_obs). */
enum { IVO_BUSY = 1, IVO_NO, IVO_MAY };
static int ivs_body_may_observe(Compiler *c, int mi, int lvl) {
  if (mi < 0) return 0;
  Scope *m = &c->scopes[mi];
  if (m->def_node < 0 || nt_kind(c->nt, m->def_node) != NK_DefNode) return 1;
  if (c->pres.obs_n != c->nscopes) {
    free(c->pres.obs);
    c->pres.obs = sp_xcalloc((size_t)(c->nscopes > 0 ? c->nscopes : 1), 1);
    c->pres.obs_n = c->nscopes;
  }
  if (c->pres.obs[mi]) return c->pres.obs[mi] != IVO_NO;
  if (lvl >= 32) return 1;
  c->pres.obs[mi] = IVO_BUSY;
  int r = ivs_may_observe(c, nt_ref(c->nt, m->def_node, "body"), mi, 0, lvl + 1);
  c->pres.obs[mi] = r ? IVO_MAY : IVO_NO;
  return r;
}
/* ... call `call`, named nm, on self in a method of class cid: the method
   cid resolves, or an override in a class below it, which a parent's
   initialize calling a hook runs for a subclass's instance */
static int ivs_self_call_may_observe(Compiler *c, int call, int cid, const char *nm, int lvl) {
  int mi = call_target(c, call, cid, nm, 0, NULL);
  if (ivs_body_may_observe(c, mi, lvl)) return 1;
  for (int d = 0; d < c->nclasses; d++) {
    if (d == cid || !is_descendant(c, d, cid)) continue;
    int md = call_target(c, call, d, nm, 0, NULL);
    if (md >= 0 && md != mi && ivs_body_may_observe(c, md, lvl)) return 1;
  }
  return 0;
}
static int ivs_may_observe(Compiler *c, int n, int mi, int depth, int lvl) {
  const NodeTable *nt = c->nt;
  const int cid = c->scopes[mi].class_id;
  if (n < 0) return 0;
  if (depth > 200) return 1;
  switch (nt_kind(nt, n)) {
    case NK_SelfNode: return 1;
    case NK_SuperNode: case NK_ForwardingSuperNode: {
      Scope *s = &c->scopes[mi];
      /* (a class method's super cannot be told) */
      if (!s->name || s->is_cmethod || ivs_body_may_observe(c, cplan_super_target(c, n, s, NULL), lvl)) return 1;
      break;
    }
    case NK_DefinedNode:
      if (nt_kind(nt, nt_ref(nt, n, "value")) == NK_InstanceVariableReadNode) return 1;
      break;
    case NK_InstanceVariableWriteNode:
      if (nt_kind(nt, nt_ref(nt, n, "value")) == NK_SelfNode) return 0;
      break;
    case NK_CallNode: {
      const char *nm = nt_str(nt, n, "name");
      int r = nt_ref(nt, n, "receiver");
      if (!nm) return 1;
      if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) && ivs_self_call_may_observe(c, n, cid, nm, lvl)) return 1;
      if (is_ivar_presence_read(nm) && !is_inspect_print(nm)) return 1;
      if (is_inspect_print(nm) && r < 0) {
        int ac; const int *av = nt_call_args(nt, n, &ac);
        for (int i = 0; i < ac; i++) if (!ivs_print_arg_safe(c, av[i])) return 1;
      }
      break;
    }
    default: break;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (ivs_may_observe(c, _ch, mi, depth + 1, lvl)) return 1; }
  return 0;
}
static int ivs_writes_toplevel(Compiler *c, int body, const char *ivn, int mi, int depth, int strict) {
  const NodeTable *nt = c->nt;
  if (body < 0) return 0;
  NodeKind k = nt_kind(nt, body);
  if (k == NK_StatementsNode) {
    int n = 0; const int *st = nt_arr(nt, body, "body", &n);
    for (int i = 0; i < n; i++) {
      if (ivs_writes_toplevel(c, st[i], ivn, mi, depth, strict)) return 1;
      if (strict && ivs_may_observe(c, st[i], mi, 0, 0)) return 0;
    }
    return 0;
  }
  if (k == NK_ParenthesesNode || k == NK_BeginNode) {
    /* a begin with a rescue may stop before the write */
    if (k == NK_BeginNode && nt_ref(nt, body, "rescue_clause") >= 0) return 0;
    return ivs_writes_toplevel(c, nt_ref(nt, body, k == NK_BeginNode ? "statements" : "body"), ivn, mi, depth, strict);
  }
  if (k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode)
    return sp_streq(nt_str(nt, body, "name"), ivn) && !(strict && ivs_may_observe(c, body, mi, 0, 0));
  if (k == NK_MultiWriteNode) {
    int ln = 0; const int *l = nt_arr(nt, body, "lefts", &ln);
    if (strict && ivs_may_observe(c, nt_ref(nt, body, "value"), mi, 0, 0)) return 0;
    for (int i = 0; i < ln; i++)
      if (nt_kind(nt, l[i]) == NK_InstanceVariableTargetNode && sp_streq(nt_str(nt, l[i], "name"), ivn)) return 1;
    return 0;
  }
  if (nt_is_super_kind(k)) {
    if (strict && ivs_may_observe(c, nt_ref(nt, body, "arguments"), mi, 0, 0)) return 0;
    return !c->scopes[mi].is_cmethod && ivs_method_sets(c, cplan_super_target(c, body, &c->scopes[mi], NULL), ivn, depth + 1, strict);
  }
  return 0;
}
/* The order initialize first assigns the ivars in, for the listings: the
   top-level writes of the initialize class cid runs, a `super` there
   standing for the parent's own, as ivs_writes_toplevel reads them. Each
   ivar of class leaf is entered once, by its index there. It is exact only
   while nothing else could assign one first, so the walk gives up (answers
   0) at a statement before the last first write that is no plain ivar
   write, multiple assignment or super and that could run code of the
   object's own or write an ivar (ivs_order_runs_self: a local write, a
   print, an `if` that writes no ivar pass), and at a value, a super's
   argument or a target that could. */
static int ivs_order_walk(Compiler *c, int body, int mi, int leaf, int *ord, int *n, int depth);
static int ivs_order_runs_self(Compiler *c, int v, int depth);
static int ivs_order_method(Compiler *c, int mi, int leaf, int *ord, int *n, int depth) {
  if (mi == -1) return 1;
  if (mi < 0 || depth > 16) return 0;
  Scope *m = &c->scopes[mi];
  if (m->def_node < 0 || nt_kind(c->nt, m->def_node) != NK_DefNode) return 0;
  /* the defaults of optional parameters and keywords run before the body */
  int ps = nt_ref(c->nt, m->def_node, "parameters");
  for (int a = 0; a < 2 && ps >= 0; a++) {
    int dn = 0; const int *ds = nt_arr(c->nt, ps, a ? "keywords" : "optionals", &dn);
    for (int i = 0; i < dn; i++)
      if (ivs_order_runs_self(c, nt_ref(c->nt, ds[i], "value"), 0)) return 0;
  }
  return ivs_order_walk(c, nt_ref(c->nt, m->def_node, "body"), mi, leaf, ord, n, depth);
}
/* ...of every initialize a `new` of class cid may run
   (cplan_new_initializers), when they all give the one order */
static int ivs_order_init(Compiler *c, int cid, int leaf, int *ord, int *n, int depth) {
  int ms[VER_MAX_ARMS], whole, nm = cplan_new_initializers(c, cid, ms, VER_MAX_ARMS, &whole), n0 = *n;
  if (!whole || nm == 0) return whole;
  if (!ivs_order_method(c, ms[0], leaf, ord, n, depth)) return 0;
  int *o2 = nm > 1 ? sp_xmalloc(sizeof(int) * (size_t)(c->classes[leaf].nivars + 1)) : NULL, ok = 1;
  if (nm > 1 && !o2) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int i = 1; i < nm && ok; i++) {
    int k = n0;
    memcpy(o2, ord, sizeof(int) * (size_t)n0);
    ok = ivs_order_method(c, ms[i], leaf, o2, &k, depth) && k == *n && !memcmp(o2, ord, sizeof(int) * (size_t)k);
  }
  free(o2);
  return ok;
}
static void ivs_order_add(Compiler *c, int leaf, const char *ivn, int *ord, int *n) {
  int ix = comp_inst_ivar_index(&c->classes[leaf], ivn);
  for (int i = 0; ix >= 0 && i < *n; i++) if (ord[i] == ix) return;
  if (ix >= 0) ord[(*n)++] = ix;
}
/* Can the code under v run the object's own code, assign an ivar or leave
   the method: self or a call on it (or none), a super, an ivar write, a
   return? The object is not reachable from any other code while the walk has
   not met one of these, so a call on another receiver, a block, a lambda, a
   yield or the proc a parameter holds (the caller's code, which has no way to
   the object) run none of the object's; a block's body counts as the code it
   holds. A return leaves the later first writes unmade, so no order past it
   is proven. A call of no receiver passes only for a print the program
   defines no method of. */
static int ivs_order_runs_self(Compiler *c, int v, int depth) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  if (depth > 200) return 1;
  switch (nt_kind(nt, v)) {
    case NK_SelfNode: case NK_SuperNode: case NK_ForwardingSuperNode: case NK_ReturnNode:
    case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
    case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableTargetNode:
      return 1;
    case NK_CallNode: {
      const char *nm = nt_str(nt, v, "name");
      if (!nm) return 1;
      if (nt_ref(nt, v, "receiver") < 0 && (!(is_text_print(nm) || is_inspect_print(nm)) || an_user_defines_or_reads(c, nm))) return 1;
      break;
    }
    default: break;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, v); nt_child_next(nt, &_ci, &_ch); ) if (ivs_order_runs_self(c, _ch, depth + 1)) return 1; }
  return 0;
}
static int ivs_order_walk(Compiler *c, int body, int mi, int leaf, int *ord, int *n, int depth) {
  const NodeTable *nt = c->nt;
  if (body < 0) return 1;
  NodeKind k = nt_kind(nt, body);
  if (k == NK_StatementsNode) {
    int cnt = 0; const int *st = nt_arr(nt, body, "body", &cnt);
    /* once every ivar has been entered, the rest cannot change the order */
    int ninst = comp_inst_ivar_count(&c->classes[leaf]);
    for (int i = 0; i < cnt && *n < ninst; i++)
      if (!ivs_order_walk(c, st[i], mi, leaf, ord, n, depth)) return 0;
    return 1;
  }
  if (k == NK_ParenthesesNode ||
      (k == NK_BeginNode && nt_ref(nt, body, "rescue_clause") < 0 && nt_ref(nt, body, "ensure_clause") < 0))
    return ivs_order_walk(c, nt_ref(nt, body, k == NK_BeginNode ? "statements" : "body"), mi, leaf, ord, n, depth);
  if (k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode) {
    if (ivs_order_runs_self(c, nt_ref(nt, body, "value"), 0)) return 0;
    ivs_order_add(c, leaf, nt_str(nt, body, "name"), ord, n);
    return 1;
  }
  if (k == NK_MultiWriteNode) {
    int ln = 0; const int *l = nt_arr(nt, body, "lefts", &ln);
    if (nt_ref(nt, body, "rest") >= 0 || ivs_order_runs_self(c, nt_ref(nt, body, "value"), 0)) return 0;
    for (int i = 0; i < ln; i++) {
      if (nt_kind(nt, l[i]) != NK_InstanceVariableTargetNode && nt_kind(nt, l[i]) != NK_LocalVariableTargetNode) return 0;
    }
    int rn = 0; nt_arr(nt, body, "rights", &rn);
    if (rn > 0) return 0;
    for (int i = 0; i < ln; i++)
      if (nt_kind(nt, l[i]) == NK_InstanceVariableTargetNode) ivs_order_add(c, leaf, nt_str(nt, l[i], "name"), ord, n);
    return 1;
  }
  if (nt_is_super_kind(k))
    return !c->scopes[mi].is_cmethod && nt_ref(nt, body, "block") < 0 && !ivs_order_runs_self(c, nt_ref(nt, body, "arguments"), 0) &&
           ivs_order_method(c, cplan_super_target(c, body, &c->scopes[mi], NULL), leaf, ord, n, depth + 1);
  /* any other statement passes when nothing under it can run the object's
     code or write an ivar: it cannot enter one */
  return !ivs_order_runs_self(c, body, 0);
}
/* A value that is never nil: a literal, a constructor of a class with no
   `new` of its own, an interpolation, an operator on a builtin number or
   String (which answers one or raises), or a branching expression whose
   reachable value positions are all such. With for_print != 0 (used to check
   arguments to p/puts/print), containers, Class.new, and VPR_TRUTHY bypasses
   are rejected because inspect/to_s on them could observe self's ivars. */
static int ivs_never_nil_atom(Compiler *c, int v, int for_print) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (vk == NK_NilNode) return 0;
  /* nil out of band: an Integer or Float value the analysis does not mark
     nullable is never nil (a plain slot cannot hold one) */
  if (ty_is_int_or_float(repr_as_ty(c, v)) && !nullable_int_value(c, v) &&
      !repr_has_opt(c, v))
    return 1;
  /* under --int-overflow=promote an Integer slot is widened to the box
     after the analysis (comp_ntype answers poly, infer_type the Integer it
     settled on): a value the analysis proved non-nil is still never nil */
  if (repr_as_ty(c, v) == TY_POLY) {
    an_pure_read_begin();
    TyKind it = infer_type(c, v);
    int nn = ty_is_int_or_float(it) && !nullable_int_value(c, v);
    an_pure_read_end();
    if (nn) return 1;
  }
  if (for_print && (vk == NK_ArrayNode || vk == NK_HashNode || vk == NK_RangeNode))
    return 0;
  if (nt_is_never_nil_expr_kind(vk) || vk == NK_XStringNode || vk == NK_InterpolatedXStringNode)
    return 1;
  if (vk == NK_CallNode && !nt_safe_nav(nt, v)) {
    const char *nm = nt_str(nt, v, "name");
    int r = nt_ref(nt, v, "receiver");
    if (!nm || r < 0) return 0;
    if (!for_print && sp_streq(nm, "new") && nt_kind(nt, r) == NK_ConstantReadNode) {
      int ci = const_node_class_index(c, r);
      return ci < 0 ? 1 : cplan_user_new(c, v, ci) < 0;
    }
    TyKind rt = repr_as_ty(c, r);
    if (rt != TY_INT && rt != TY_FLOAT && rt != TY_STRING) return 0;
    /* A reopening can answer nil. Numeric calls can also delegate to
       an operand's #coerce, so only rely on builtin numeric operands. */
    if (an_builtin_reopen_answers(c, v, nm, r, rt, cplan_builtin_call(c, v))) return 0;
    if (is_unary_sign(nm)) return nt_kind(nt, r) == NK_StringNode;
    if (is_arith_op(nm) || sp_streq(nm, "<<")) {
      int argc;
      const int *av = nt_call_args(nt, v, &argc);
      return argc == 1 && (rt == TY_STRING || ty_is_numeric(repr_as_ty(c, av[0])));
    }
    static const char *const conversions[] = { "to_s", "to_i", "to_f", "to_a", "to_sym", "dup", NULL };
    return str_in(nm, conversions);
  }
  return 0;
}
typedef struct { Compiler *c; int root, for_print, ok; } IvsNilWalk;
static int ivs_never_nil_leaf(const VpLeaf *lf, void *ud) {
  IvsNilWalk *w = ud;
  if (!w->for_print && (lf->reach & VPR_TRUTHY)) return 0;
  if (lf->kind == VPK_JUMP) return 0;
  if (lf->kind == VPK_NIL || lf->kind == VPK_GAVE_UP || lf->node == w->root) {
    w->ok = 0;
    return 1;
  }
  if (!ivs_never_nil_atom(w->c, lf->node, w->for_print)) {
    w->ok = 0;
    return 1;
  }
  return 0;
}
static int ivs_never_nil_core(Compiler *c, int v, int for_print) {
  if (v < 0) return 0;
  if (ivs_never_nil_atom(c, v, for_print)) return 1;
  IvsNilWalk w = { c, v, for_print, 1 };
  for_each_value_position(c->nt, v, VPS_ALL | VP_AND_LEFT, ivs_never_nil_leaf, &w);
  return w.ok;
}
static int ivs_never_nil(Compiler *c, int v) { return ivs_never_nil_core(c, v, 0); }
static int ivs_print_arg_safe(Compiler *c, int v) { return ivs_never_nil_core(c, v, 1); }
/* Does the subtree under `n` write ivar `ivn`? Past the depth it follows,
   it answers that it may. */
static int ivs_subtree_writes(const NodeTable *nt, int n, const char *ivn, int depth) {
  if (n < 0) return 0;
  if (depth > 200) return 1;
  if (nt_is_ivar_assign_kind(nt_kind(nt, n)) && sp_streq(nt_str(nt, n, "name"), ivn))
    return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (ivs_subtree_writes(nt, _ch, ivn, depth + 1)) return 1; }
  return 0;
}
/* Is class k one whose objects' slot `cid` describes, or whose methods can
   write it: cid itself, an ancestor or a descendant? */
static int ivs_related(Compiler *c, int k, int cid) {
  return k == cid || is_descendant(c, k, cid) || is_descendant(c, cid, k);
}
/* A slot introduced only by reflection has no ordinary assignment emitter.
   Its setter can keep presence separately even when the assigned value is nil.
   Use the name across classes so inherited layouts agree on the extra field.
   A lowered Object setter can add a slot beside unrelated ordinary writers;
   those classes do not share its layout or assignment emitters. */
/* The kinds of an ivar write (every InstanceVariable node but the read) */
static const NodeKind IVS_WK[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
                                   NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode,
                                   NK_InstanceVariableTargetNode };
/* The nodes of some kinds by the name one of their fields holds: the ivar
   writes by the ivar, the attribute op-writes by the reader and writer
   names. ivs_base_kind asked every write of the program for each ivar of
   each class, N*N for a class of N attributes (#10325). Nodes are only
   appended, so the index takes the new ones as the table grows. */
typedef struct { const char *name; int node, next; } KnEnt;
typedef struct KnIdx {
  const NodeTable *nt;
  int upto;              /* nodes below this are indexed */
  int *head, cap;        /* hash of name -> first entry + 1 */
  KnEnt *e; int n, ecap;
} KnIdx;

static unsigned kn_hash(const char *s) { return sp_strhash(s); }

static int *kn_slot(KnIdx *x, const char *name) {
  unsigned m = (unsigned)x->cap - 1;
  for (unsigned k = kn_hash(name) & m; ; k = (k + 1) & m)
    if (!x->head[k] || sp_streq(x->e[x->head[k] - 1].name, name)) return &x->head[k];
}

static void kn_add(KnIdx *x, const char *name, int node) {
  if (!name) return;
  if ((x->n + 1) * 2 > x->cap) {   /* grow, and put every entry back */
    int cap = x->cap ? x->cap * 2 : 1024;
    while ((x->n + 1) * 2 > cap) cap *= 2;
    free(x->head);
    x->head = sp_xcalloc((size_t)cap, sizeof(int));
    x->cap = cap;
    for (int i = 0; i < x->n; i++) x->e[i].next = -1;
    for (int i = 0; i < x->n; i++) {
      int *h = kn_slot(x, x->e[i].name);
      x->e[i].next = *h ? *h - 1 : -1;
      *h = i + 1;
    }
  }
  SP_VEC_ENSURE(x->e, x->ecap, x->n + 1, 1024);
  int *h = kn_slot(x, name);
  x->e[x->n] = (KnEnt){ name, node, *h ? *h - 1 : -1 };
  *h = ++x->n;
}

/* Bring the index up to the table: kinds ks[0..nk), by field f (and f2) */
static void kn_sync(KnIdx *x, const NodeTable *nt, const NodeKind *ks, int nk, const char *f, const char *f2) {
  if (x->nt != nt || x->upto > nt->count) {
    x->nt = nt; x->upto = 0; x->n = 0;
    if (x->head) memset(x->head, 0, sizeof(int) * (size_t)x->cap);
  }
  for (int id = x->upto; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    for (int q = 0; q < nk; q++)
      if (k == ks[q]) { kn_add(x, nt_str(nt, id, f), id); if (f2) kn_add(x, nt_str(nt, id, f2), id); break; }
  }
  x->upto = nt->count;
}

/* The first entry of name, or -1; KnEnt.next walks the rest */
static int kn_first(const KnIdx *x, const char *name) {
  if (!x->cap || !name) return -1;
  unsigned m = (unsigned)x->cap - 1;
  for (unsigned k = kn_hash(name) & m; x->head[k]; k = (k + 1) & m)
    if (sp_streq(x->e[x->head[k] - 1].name, name)) return x->head[k] - 1;
  return -1;
}

/* (the two indexes live in Compiler.pres, made on the first ask) */
static KnIdx *ivs_index(KnIdx **slot) {
  if (!*slot) *slot = sp_xcalloc(1, sizeof(KnIdx));
  return *slot;
}
void ivs_index_free(Compiler *c) {
  KnIdx **ix[2] = { &c->pres.kn_writes, &c->pres.kn_callwrites };
  for (int i = 0; i < 2; i++)
    if (*ix[i]) { free((*ix[i])->head); free((*ix[i])->e); free(*ix[i]); *ix[i] = NULL; }
}

static int ivs_reflect_only(Compiler *c, int cid, const char *ivn) {
  const NodeTable *nt = c->nt;
  int found = 0, scoped = 0;
  /* asked per class and ivar: the calls of the name, not every call */
  for (int u = an_calls_named_first(c, "instance_variable_set"); u >= 0; u = an_calls_named_next(u)) {
    if (nt_kind(nt, u) != NK_CallNode || !nt_name_is(nt, u, SYM_INSTANCE_VARIABLE_SET)) continue;
    int ac; const int *av = nt_call_args(nt, u, &ac);
    if (ac != 2) continue;
    const char *sn = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                     nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (sn && sp_streq(sn, ivn)) {
      found = 1;
      Scope *s = comp_scope_of(c, u);
      int r = nt_ref(nt, u, "receiver");
      if (s && !s->is_cmethod && s->class_id >= 0 && is_object_root(c->classes[s->class_id].name) &&
          (r < 0 || nt_kind(nt, r) == NK_SelfNode)) {
        int n = 0; const int *ks = poly_recv_classes(c, u, &n);
        if (!ks) scoped = 1;
        for (int k = 0; ks && k < n && !scoped; k++) scoped = ivs_related(c, ks[k], cid);
      }
    }
  }
  if (!found) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (scoped && !ivs_related(c, k, cid)) continue;
    ClassInfo *ci = &c->classes[k];
    if (comp_is_writer(ci, ivn + 1)) return 0;
    if (ci->is_struct) {
      int iv = comp_ivar_index(ci, ivn);
      if (iv >= 0 && iv < ci->nmembers) return 0;
    }
  }
  for (int q = 0; q < 5; q++)
    NT_FOREACH_KIND(nt, IVS_WK[q], n) {
      if (!sp_streq(nt_str(nt, n, "name"), ivn)) continue;
      int owner = comp_ivar_owner(c, n);
      if (!scoped || owner < 0 || ivs_related(c, owner, cid)) return 0;
    }
  return found;
}
/* The kinds above before ivs_tracked: 0, 1, 2, or 3 for a reflection-only
   slot. */
static int ivs_base_kind(Compiler *c, int cid, const char *ivn) {
  const NodeTable *nt = c->nt;
  ClassInfo *ci = &c->classes[cid];
  int iv = comp_ivar_index(ci, ivn);
  int kind;
  TyKind t = ci->ivar_types[iv];
  if (ivs_init_sets(c, cid, ivn, 0, 0)) kind = 0;
  /* a type with no nil of its own cannot tell an unset slot */
  else if (!(t == TY_INT || t == TY_FLOAT || t == TY_POLY || t == TY_STRING ||
             ty_is_array(t) || ty_is_hash(t) || ty_is_object(t))) kind = 2;
  else {
    kind = 1;
    /* (the answer is whether any write decides it: the order they are
       met in does not matter) */
    KnIdx *kw = ivs_index(&c->pres.kn_writes);
    kn_sync(kw, nt, IVS_WK, 5, "name", NULL);
    for (int ei = kn_first(kw, ivn); ei >= 0 && kind == 1; ei = kw->e[ei].next) {
      int w = kw->e[ei].node;
      NodeKind wk = nt_kind(nt, w);
      Scope *ws = comp_scope_of(c, w);
      if (!ws || ws->is_cmethod) continue;
      /* a write whose owner this cannot name (a top-level method, an
         instance_eval body) may be this object's */
      if (ws->class_id < 0 || !ivs_related(c, ws->class_id, cid)) {
        if (ws->class_id < 0) kind = 2;
        continue;
      }
      if (wk == NK_InstanceVariableTargetNode) { kind = 2; break; }
      if (wk == NK_InstanceVariableOperatorWriteNode) continue;   /* answers a value or raises */
      if (!ivs_never_nil(c, nt_ref(nt, w, "value"))) { kind = 2; break; }
    }
    /* a write from outside: instance_variable_set, a writer, instance_eval.
       Asked per class and ivar, so the calls of those names, not every
       call: any one of them decides */
    SP_NAME(wrn); const char *wr = sp_namef(&wrn, "%s=", ivn + 1);
    const char *const outside[] = { "instance_variable_set", wr, "instance_eval", "instance_exec",
                                    "class_eval", "class_exec" };
    for (int on = 0; on < 6 && kind == 1; on++)
    for (int u = an_calls_named_first(c, outside[on]); u >= 0 && kind == 1; u = an_calls_named_next(u)) {
      const char *un = nt_str(nt, u, "name");
      if (nt_kind(nt, u) != NK_CallNode || !un || !sp_streq(un, outside[on])) continue;
      int ac; const int *av = nt_call_args(nt, u, &ac);
      if (sp_streq(un, "instance_variable_set")) {
        if (cplan_builtin_call(c, u) && !poly_ivar_set_reaches(c, u, cid)) continue;
        int nmok = ac == 2 && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode);
        const char *sn = !nmok ? NULL : nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value")
                                                                            : nt_str(nt, av[0], "content");
        if (!nmok || (sn && sp_streq(sn, ivn) && !ivs_never_nil(c, av[1]))) kind = 2;
      }
      else if (sp_streq(un, wr) && (ac != 1 || !ivs_never_nil(c, av[0]))) kind = 2;
      else if ((sp_streq(un, "instance_eval") || sp_streq(un, "instance_exec") || sp_streq(un, "class_eval") ||
                sp_streq(un, "class_exec")) && nt_ref(nt, u, "block") >= 0) {
        /* its block writes the receiver's ivars */
        if (ivs_subtree_writes(nt, nt_ref(nt, u, "block"), ivn, 0)) kind = 2;
      }
    }
    /* `o.x ||= v` and its kin write through the writer too */
    static const NodeKind CW[] = { NK_CallOrWriteNode, NK_CallAndWriteNode, NK_CallOperatorWriteNode };
    if (kind == 1) {
      KnIdx *kc = ivs_index(&c->pres.kn_callwrites);
      kn_sync(kc, nt, CW, 3, "name", "write_name");
      if (kn_first(kc, ivn + 1) >= 0 || kn_first(kc, wr) >= 0) kind = 2;
    }
  }
  if (kind == 2 && ivs_reflect_only(c, cid, ivn)) kind = 3;
  return kind;
}
/* ---- An assigned flag where presence is read ----
   A class a read of presence reaches (presence_observed) keeps a flag
   beside each ivar the kinds above cannot answer for: one a write may set
   to nil or that has no nil of its own (kind 2), or one its initialize
   sets only after something that may see the object, or that
   remove_instance_variable can unset (kind 0). A store sets the flag after
   its value is computed and a removal clears it. The flag is a field of the
   layout, which the classes above and below share and a module's methods
   write through each including class's, so one answer covers them all:
   tracked when one of them is observed and one needs the flag, unless a
   write no emitter can mark reaches the ivar. */
/* Can a write reach ivar ivn of class k that sets no flag: one the
   analysis noted (Compiler.pres_names), or one a class whose ivars the
   compiler writes itself makes (a Struct's members, which are no ivars,
   among them)? */
/* Can an instance_variable_set of a computed name (Compiler.pres_dyn) reach
   a write no emitter marks? A computed set into a class of the program's
   marks the ivar it names (ivar_set_mark, by name at run time); a method of
   the program's of that name that such a call can reach may write anything,
   so a program with one leaves every class unmarked. */
static int ivs_dyn_set_user(Compiler *c) {
  for (int i = 0; i < c->pres.ndyn; i++) {
    int u = c->pres.dyn[i];
    for (int q = 0; q < c->nclasses; q++)
      if (call_target(c, u, q, "instance_variable_set", CT_OWN | CT_CMETHOD, NULL) >= 0 ||
          call_target(c, u, q, "instance_variable_set", CT_OWN, NULL) >= 0) return 1;
  }
  return 0;
}
static int ivs_unmarked_write(Compiler *c, int k, const char *ivn) {
  ClassInfo *ki = &c->classes[k];
  int ix = comp_ivar_index(ki, ivn);
  return ivs_dyn_set_user(c) || (comp_pres_flags(c, ivn) & PRES_UNMARKED) || ki->ncs > 0 || ki->is_native_class ||
         ki->is_data || (ki->is_struct && ix >= 0 && ix < ki->nmembers);
}
/* Does ivar ivn of class cid keep an assigned flag? One answer for its
   family (presence_family): memo (the final kinds) and bmemo (the base
   kinds) take every member's. The flag is needed for an answer of kind 2,
   or of kind 0 that an observation in initialize or a removal can
   contradict. */
static int ivs_tracked(Compiler *c, int cid, const char *ivn, int *memo, int *bmemo) {
  int fam = c->classes[cid].presence_family;
  int seen = 0, needs = 0, set0 = 0, unmarked = 0;
  /* the base kinds of the members, and whether one is observed; only then
     do the costlier checks of initialize's order and of the writes run */
  for (int k = 0; k < c->nclasses && fam > 0; k++) {
    int iv = c->classes[k].presence_family == fam ? comp_inst_ivar_index(&c->classes[k], ivn) : -1;
    if (iv < 0) continue;
    int slot = iv < 64 ? k * 64 + iv : -1;
    int base = slot >= 0 && bmemo[slot] >= 0 ? bmemo[slot] : ivs_base_kind(c, k, ivn);
    if (slot >= 0) bmemo[slot] = base;
    seen |= c->classes[k].presence_observed != 0;
    needs |= base == 2 || base == 3;
    set0 |= base == 0;
  }
  for (int k = 0; k < c->nclasses && seen; k++) {
    int iv = c->classes[k].presence_family == fam ? comp_inst_ivar_index(&c->classes[k], ivn) : -1;
    if (iv < 0) continue;
    int base = iv < 64 ? bmemo[k * 64 + iv] : ivs_base_kind(c, k, ivn);
    if (base == 0 && !needs && !ivs_init_sets(c, k, ivn, 0, 1)) needs = 1;
    unmarked |= ivs_unmarked_write(c, k, ivn);
  }
  if (seen && !needs && set0) needs = (comp_pres_flags(c, ivn) & PRES_REMOVED) != 0;
  int tracked = seen && needs && !unmarked;
  for (int k = 0; k < c->nclasses && fam > 0; k++) {
    int iv = c->classes[k].presence_family == fam ? comp_inst_ivar_index(&c->classes[k], ivn) : -1;
    if (iv >= 0 && iv < 64 && bmemo[k * 64 + iv] >= 0) memo[k * 64 + iv] = tracked ? 3 : bmemo[k * 64 + iv];
  }
  return tracked;
}
/* (ivs_kind's cycle state: the depth of asks in flight, whether one was
   re-entered, and a generation the memos derived from it are kept under) */
int ivs_in_flight(const Compiler *c) { return c->pres.ivs_depth > 0; }
unsigned ivs_flush_gen(const Compiler *c) { return c->pres.ivs_gen; }
int ivs_kind(Compiler *c, int cid, const char *ivn) {
  if (cid < 0 || cid >= c->nclasses || !ivn) return 2;
  ClassInfo *ci = &c->classes[cid];
  int iv = comp_inst_ivar_index(ci, ivn);
  if (iv < 0) return 2;
  int n = c->nclasses * 64;
  if (c->pres.memo_n != n * 2) {
    free(c->pres.memo); c->pres.memo_n = n * 2;
    c->pres.memo = sp_xmalloc(sizeof(int) * (size_t)(c->pres.memo_n > 0 ? c->pres.memo_n : 1));
    for (int i = 0; i < c->pres.memo_n; i++) c->pres.memo[i] = -1;
  }
  int *memo = c->pres.memo;
  int slot = iv < 64 ? cid * 64 + iv : -1;
  if (slot >= 0 && memo[slot] >= 0) return memo[slot];
  /* A value the answer asks after can ask after this ivar again (a
     setter's argument read through its holder's representation, a family
     member's tracking): the ask in flight answers 2, which takes the flag,
     and so does the ask that was re-entered. -2 marks the ask in flight,
     -3 one that was re-entered. */
  if (slot >= 0 && memo[slot] <= -2) { memo[slot] = -3; c->pres.ivs_cycled = 1; return 2; }
  if (slot >= 0) memo[slot] = -2;
  c->pres.ivs_depth++;
  int base = slot >= 0 && memo[n + slot] >= 0 ? memo[n + slot] : ivs_base_kind(c, cid, ivn);
  if (slot >= 0 && memo[slot] == -3) base = 2;
  if (slot >= 0) memo[n + slot] = base;
  int kind = base;
  if (c->pres.seen && ivs_tracked(c, cid, ivn, memo, memo + n)) kind = 3;
  c->pres.ivs_depth--;
  if (slot >= 0 && memo[slot] == -3) kind = base = 2;
  /* the answers memoized while an ask was in flight were derived from the
     provisional 2 one handed out: kept, a field's reads and writes could
     take different answers (one class's store leaving the flag another
     class's layout reads). Dropped once the outermost ask has its own,
     which every ask after it reads. */
  if (c->pres.ivs_cycled && c->pres.ivs_depth == 0) {
    c->pres.ivs_cycled = 0;
    for (int i = 0; i < c->pres.memo_n; i++) memo[i] = -1;
    c->pres.ivs_gen++;
    if (slot >= 0) memo[n + slot] = base;
  }
  if (slot >= 0) memo[slot] = kind;
  return kind;
}
/* ---- The order ivars were first assigned in ----
   CRuby lists an object's ivars in the order they were first assigned.
   ivar_order is the one owner of the answer to "in what order does a
   listing of this class's objects run", asked by every listing, inspect
   and dump; it answers one of
     IVAR_ORD_PROVEN: initialize assigns the class's ivars, all of them
       unconditionally, in one order on every path a `new` may take
       (ivs_order_init: versions that agree on the order stay proven), and
       no object of the class is made without initialize (ivs_noinit);
       the listings walk that order (ivar_listing_order_new);
     IVAR_ORD_RANKS: it is not proven, and a listing reaches the family
       (presence_observed & OBS_ORDER: instance_variables, inspect, a
       format's %p, Marshal.dump; or, where a listing's classes cannot be
       bounded (pres.list_any), any read of presence): every ivar of it keeps the rank of its
       first assignment in place of the flag (a store sets it through
       ivar_set_mark, a removal clears it), and the listings sort by it at
       run time. The layout's order is never the answer where an order is
       observed and unproven;
     IVAR_ORD_REFUSED: that, but a family that cannot keep ranks (an
       exception class, whose layout is the runtime's, a value type, or an
       ivar a write no emitter marks reaches) lists in layout order as before;
     IVAR_ORD_NONE: nothing observes it, or the class has no two ivars.
   The ranks are a fact of the family (its classes share one layout), the
   proof one of the class, both read off the program once: kept in
   Compiler.pres (rank, ord, ordp). A Struct's or Data's ivars have no
   proof (its members are no ivars): they keep ranks only for an ivar some
   path assigns late, as before. */
/* Does the program make objects of class cid without its initialize, which
   then list their ivars in the order they are assigned, not initialize's:
   `K.allocate` of K or of a class below it, a class-level `allocate` of
   the class it runs in (or below), an allocate on a class value the
   program does not name (any class), and the objects a Marshal.load reads
   (the classes a literal stream names, and any class for a stream that is
   not the program's own dump)? */
static void ivs_noinit_mark(Compiler *c, int k) {
  for (int d = 0; k >= 0 && d < c->nclasses; d++)
    if (d == k || is_descendant(c, d, k)) c->pres.noinit[d] = 1;
}
/* ... and the classes a literal stream names: Marshal writes a class's name
   as a symbol, ':' and a length byte (the length + 5, up to 122) ahead of it,
   so the name of A is no part of AB's */
static void ivs_noinit_literal(Compiler *c, const char *s, size_t n) {
  for (int k = 0; k < c->nclasses; k++) {
    /* (qualified as the loader registers it, `M::K`) */
    const char *nm = class_ruby_name(c, k) ? class_ruby_name(c, k) : c->classes[k].name;
    size_t l = nm ? strlen(nm) : 0;
    if (!l || l > n) continue;
    for (size_t i = 0; i + l <= n; i++) {
      if (memcmp(s + i, nm, l) != 0) continue;
      /* (a long name, or one a symbol link points at, is not told by its prefix) */
      if (l > 122 || i < 2 || (s[i - 2] == ':' && (unsigned char)s[i - 1] == l + 5)) { c->pres.noinit[k] = 1; break; }
    }
  }
}
static int ivs_noinit(Compiler *c, int cid) {
  const NodeTable *nt = c->nt;
  if (c->pres.noinit_n != c->nclasses) {
    free(c->pres.noinit);
    c->pres.noinit = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    c->pres.noinit_n = c->nclasses;
    for (int u = an_calls_named_first(c, "allocate"); u >= 0; u = an_calls_named_next(u)) {
      if (nt_kind(nt, u) != NK_CallNode || !nt_name_is(nt, u, SYM_ALLOCATE)) continue;
      int r = nt_ref(nt, u, "receiver");
      if (r >= 0 && (nt_kind(nt, r) == NK_ConstantReadNode || nt_kind(nt, r) == NK_ConstantPathNode))
        ivs_noinit_mark(c, const_node_class_index(c, r));
      else if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
        Scope *s = comp_scope_of(c, u);
        if (s && s->class_id >= 0) ivs_noinit_mark(c, s->class_id);
        else memset(c->pres.noinit, 1, (size_t)c->nclasses);
      }
      else memset(c->pres.noinit, 1, (size_t)c->nclasses);
    }
    int loads = 0;
    /* what the allocates marked */
    unsigned char *alloc = sp_xmalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1));
    memcpy(alloc, c->pres.noinit, (size_t)c->nclasses);
    for (int u = an_calls_named_first(c, "load"); u >= 0; u = an_calls_named_next(u)) {
      int r = nt_kind(nt, u) == NK_CallNode ? nt_ref(nt, u, "receiver") : -1;
      if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !is_marshal_load(key_name(c, r), nt_str(nt, u, "name"))) continue;
      loads = 1;
      /* a stream the compiler sees: this program's own dump, written in place
         (a local holding it may be written otherwise), lists as the dumped
         objects did; a literal names its classes; any other (read from a
         file, held in a variable) may hold an object of any */
      int an = 0, a0 = -1;
      const int *av = nt_ref(nt, u, "arguments") >= 0 ? nt_arr(nt, nt_ref(nt, u, "arguments"), "arguments", &an) : NULL;
      if (an > 0) a0 = av[0];
      int ak = an == 1 ? nt_kind(nt, a0) : NK_NONE;
      if (ak == NK_StringNode) ivs_noinit_literal(c, nt_str(nt, a0, "content"), nt_str_len(nt, a0, "content"));
      else if (ak == NK_CallNode && nt_ref(nt, a0, "receiver") >= 0 &&
               nt_kind(nt, nt_ref(nt, a0, "receiver")) == NK_ConstantReadNode &&
               is_marshal_dump(key_name(c, nt_ref(nt, a0, "receiver")), nt_str(nt, a0, "name"))) ;
      else memset(c->pres.noinit, 1, (size_t)c->nclasses);
    }
    /* a class with marshal_load, or a class method _load (a hook in a module
       reaches the classes that include it, one at the top every class) is
       noinit 2: no proven order (the loader never runs the hook, so no order
       restored from a stream is the hook's), and ranks only where its own
       writes need them (ivs_order_family), as before the loads were looked at */
    for (int si = 0; loads && si < c->nscopes; si++) {
      const Scope *sc = &c->scopes[si];
      if (!sc->name || !is_marshal_load_hook(sc->name, sc->is_cmethod)) continue;
      int hc = sc->class_id;
      int top = hc < 0 || hc == c->toplevel_class || is_object_root(c->classes[hc].name);
      int mod = !top && comp_class_is_module(c, &c->classes[hc]);
      for (int d = 0; d < c->nclasses; d++) {
        int reach = top || (!mod && (d == hc || is_descendant(c, d, hc)));
        for (int a = d; mod && !reach && a >= 0; a = c->classes[a].parent)
          for (int m = 0; m < c->classes[a].nincluded_mods; m++) reach |= c->classes[a].included_mods[m] == hc;
        if (reach) c->pres.noinit[d] = alloc[d] ? 1 : 2;
      }
    }
    free(alloc);
  }
  return cid >= 0 && cid < c->nclasses && c->pres.noinit[cid];
}
/* Is the order initialize assigns class cid's ivars in proven? Then ord[0..n)
   holds it, as indexes into the class's ivars. */
int ivar_order_proven(Compiler *c, int cid, int *ord) {
  ClassInfo *ci = &c->classes[cid];
  int ni = comp_inst_ivar_count(ci), n = 0;
  if (ni < 2 || ci->is_struct || ci->is_data || ivs_noinit(c, cid)) return 0;
  for (int j = 0; j < ci->nivars; j++)
    if (comp_ivar_on(ci, j, IVS_INST) && ivs_kind(c, cid, ci->ivars[j]) != 0) return 0;
  return ivs_order_init(c, cid, cid, ord, &n, 0) && n == ni;
}
/* ... memoised per class: the order is kept in Compiler.pres.ord */
static int ivs_order_proven(Compiler *c, int cid) {
  if (c->pres.ord_n != c->nclasses) {
    for (int i = 0; i < c->pres.ord_n; i++) free(c->pres.ord[i]);
    free(c->pres.ord); free(c->pres.ordp);
    c->pres.ord = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof(int *));
    c->pres.ordp = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    c->pres.ord_n = c->nclasses;
  }
  if (c->pres.ordp[cid]) return c->pres.ordp[cid] == 2;
  c->pres.ordp[cid] = 1;
  int *ord = sp_xmalloc(sizeof(int) * (size_t)(c->classes[cid].nivars > 0 ? c->classes[cid].nivars : 1));
  int yes = ivar_order_proven(c, cid, ord);
  /* (an answer derived while an ivar's kind is asked is provisional, as
     ivs_kind's: it is not kept) */
  if (yes && !ivs_in_flight(c)) { c->pres.ord[cid] = ord; c->pres.ordp[cid] = 2; return 1; }
  free(ord);
  if (ivs_in_flight(c)) c->pres.ordp[cid] = 0;
  return yes;
}
/* The family's answer: ranks, refused, or none (nothing observes it, or each
   class of it has an order that is proven or fewer than two ivars) */
static int ivs_order_family(Compiler *c, int fam) {
  if (c->pres.rank_n != c->nclasses) {
    free(c->pres.rank);
    c->pres.rank = sp_xcalloc((size_t)(c->nclasses + 1), 1);
    c->pres.rank_n = c->nclasses;
  }
  unsigned char *m = &c->pres.rank[fam - 1];
  if (*m) return *m == 1 ? IVAR_ORD_NONE : *m - 2;
  *m = 1;
  int seen = 0, need = 0, ok = 1;
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].presence_family == fam)
      seen |= (c->classes[k].presence_observed & OBS_ORDER) != 0 ||
              (c->pres.list_any && (c->classes[k].presence_observed & OBS_SEEN));
  for (int k = 0; k < c->nclasses && seen; k++) {
    ClassInfo *ki = &c->classes[k];
    if (ki->presence_family != fam) continue;
    ok &= !ki->is_value_type;
    int late = 0;
    for (int j = 0; j < ki->nivars; j++) {
      if (!comp_ivar_on(ki, j, IVS_INST)) continue;
      ok &= !ivs_unmarked_write(c, k, ki->ivars[j]);
      late |= ivs_kind(c, k, ki->ivars[j]) != 0;
    }
    /* an object whose ivars all initialize assigns, unconditionally and
       first, in one order, has its class's; one with a single ivar has no order */
    if (comp_inst_ivar_count(ki) > 1)
      need |= ki->is_struct || ki->is_data || (ivs_noinit(c, k) && c->pres.noinit[k] == 2) ? late : !ivs_order_proven(c, k);
  }
  int ans = !need ? IVAR_ORD_NONE : ok ? IVAR_ORD_RANKS : IVAR_ORD_REFUSED;
  *m = ivs_in_flight(c) ? 0 : (unsigned char)(2 + ans);
  return ans;
}
/* Does a listing observe an order of class cid's family that is not proven,
   whether or not its layout can keep ranks? A value type cannot (the
   analysis that picks them asks it, and gives such a class the pointer
   layout; ivar_order_forget then drops what it derived). It is asked once
   every observation is made (an ask before would find the reads still to
   come missing) and only reads ivs_kind's 0, which no repr decides; the
   first codegen read derives the answers again, from the settled types. */
int ivar_order_wants_ranks(Compiler *c, int cid) {
  int fam = cid >= 0 && cid < c->nclasses && c->pres.seen ? c->classes[cid].presence_family : 0;
  return fam > 0 && ivs_order_family(c, fam) != IVAR_ORD_NONE;
}
void ivar_order_forget(Compiler *c) {
  free(c->pres.memo); c->pres.memo = NULL; c->pres.memo_n = 0;
  free(c->pres.rank); c->pres.rank = NULL; c->pres.rank_n = 0;
  free(c->pres.noinit); c->pres.noinit = NULL; c->pres.noinit_n = 0;
  for (int i = 0; i < c->pres.ord_n; i++) free(c->pres.ord[i]);
  free(c->pres.ord); free(c->pres.ordp); c->pres.ord = NULL; c->pres.ordp = NULL; c->pres.ord_n = 0;
  c->pres.ivs_gen++;
}
int ivar_order(Compiler *c, int cid) {
  /* a class with no ivars has no order, nor a rank to keep */
  if (cid < 0 || cid >= c->nclasses || comp_inst_ivar_count(&c->classes[cid]) == 0) return IVAR_ORD_NONE;
  int fam = c->classes[cid].presence_family;
  int fa = c->pres.seen && fam > 0 ? ivs_order_family(c, fam) : IVAR_ORD_NONE;
  if (fa == IVAR_ORD_RANKS) return IVAR_ORD_RANKS;
  return ivs_order_proven(c, cid) ? IVAR_ORD_PROVEN : fa;
}
int ivar_set_kind(Compiler *c, int cid, const char *ivn) {
  int kind = ivs_kind(c, cid, ivn);
  if (kind == 3 || !c->pres.seen || cid < 0 || cid >= c->nclasses || c->classes[cid].presence_family <= 0 ||
      comp_inst_ivar_index(&c->classes[cid], ivn) < 0) return kind;
  /* (the family's cached answer: the class's own proof is the listing's) */
  return ivs_order_family(c, c->classes[cid].presence_family) == IVAR_ORD_RANKS ? 3 : kind;
}
