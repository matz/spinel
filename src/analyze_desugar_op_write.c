/* analyze_desugar_op_write.c -- index-assignment, attribute/constant op-write,
   reopened operator-write, and array op-write to_ary desugaring, split out of
   analyze_desugar.c. */
#include "analyze_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "method_table_check.h"
#include "sp_strtab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- `r[k] ||= v` / `r[k] &&= v` / `r[k] op= v` on a USER-class receiver ----
   The index and/or/op-assign emitters lower the builtin containers only; a
   receiver of a program class defining [] and []= (a registry wrapping a
   Hash, Concurrent::Map) was refused. Once the receiver's type is known
   (this runs in the typed fixpoint), such a node is rewritten to what Ruby
   defines it as:
     r[k] ||= v   ->  r[k] || (r[k] = v)          (an OrNode)
     r[k] &&= v   ->  r[k] && (r[k] = v)          (an AndNode)
     r[k] op= v   ->  r[k] = r[k] op v            (a []= call)
   with the receiver and key cloned for their second evaluation, so only a
   receiver and key without side effects (a variable, self, a constant, a
   literal) qualify; anything else stays refused as before. ENV, whose []
   and []= are the environment's, takes any key: one with effects is held
   in a local first, as desugar_index_op_write_user holds it. The store
   answers the value it assigns, as Ruby's op-write does, whatever the []=
   method returns (ix_held_store). */
static int ix_pure(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  switch (nt_kind(nt, n)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_ClassVariableReadNode: case NK_GlobalVariableReadNode:
    case NK_SelfNode: case NK_ConstantReadNode: case NK_ConstantPathNode:
    case NK_SymbolNode: case NK_IntegerNode: case NK_StringNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
      return 1;
    default: return 0;
  }
}
static int ix_index_call(NodeTable *nt, const char *name, int recv, int a0, int a1, int may_private) {
  int na = nt_new_node(nt, "ArgumentsNode"); if (na < 0) return -1;
  int aa[2]; int n = 0; aa[n++] = a0; if (a1 >= 0) aa[n++] = a1;
  nt_node_set_arr(nt, na, "arguments", aa, n);
  int call = nt_new_node(nt, "CallNode"); if (call < 0) return -1;
  nt_set_ignore_visibility(nt, call, may_private);
  nt_node_set_ref(nt, call, "receiver", recv);
  nt_node_set_str(nt, call, "name", name);
  nt_node_set_ref(nt, call, "arguments", na);
  nt_node_set_ref(nt, call, "block", -1);
  return call;
}

/* ---- `all[k] = v` through a reader of the receiver's own ivar ----------
   A registry written as
     class << self
       def all = @all ||= {}
       def register(addon) = all[addon.id] = addon
     end
   The Hash learns what it holds from the stores made into it, and the
   store sites are indexed by the variable a store names: one made through
   the reader call named none, so `@all` stayed an untyped Hash through the
   whole inference, and every Enumerable call over it (`all.values.flat_map`)
   was left without a definition. When the reader is one the same class
   defines, answers the ivar itself (`@x`, `@x ||= v`, or attr_reader) and no
   subclass overrides, the store is that ivar's:
     all[k] = v   ->   (all; @all[k] = v)
   the reader still called first, as Ruby evaluates the receiver first, and
   the store then made into the object it answered. Arguments that write the
   ivar themselves would make the two differ, and keep the call as written. */
static const char *rdw_reader_ivar(Compiler *c, int call, int cls, int cmeth, const char *mname) {
  const NodeTable *nt = c->nt;
  MethodLookup ml = { .def_class = -1 };
  int mi = call_target(c, call, cls, mname, cmeth ? CT_CMETHOD : 0, &ml);
  if (mi < 0) {
    if (cmeth || ml.kind != ML_ATTR) return NULL;
    return ivar_name_of(mname);
  }
  Scope *m = &c->scopes[mi];
  if (m->class_id != cls && !is_descendant(c, cls, m->class_id)) return NULL;
  if (m->nparams > 0 || m->yields || (m->blk_param && m->blk_param[0]) || m->body < 0) return NULL;
  /* no class below this one answers the name otherwise */
  for (int k = 0; k < c->nclasses; k++) {
    if (k == m->class_id || !is_descendant(c, k, m->class_id)) continue;
    if (call_target(c, call, k, mname, CT_OWN | (cmeth ? CT_CMETHOD : 0), NULL) >= 0) return NULL;
  }
  int n = 0; const int *st = nt_arr(nt, m->body, "body", &n);
  if (n != 1 || !st) return NULL;
  NodeKind k = nt_kind(nt, st[0]);
  if (k != NK_InstanceVariableReadNode && k != NK_InstanceVariableOrWriteNode) return NULL;
  return nt_str(nt, st[0], "name");
}
static int rdw_writes_ivar(const NodeTable *nt, int n, const char *iv) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if ((k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode ||
       k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
       k == NK_InstanceVariableTargetNode) && nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), iv)) return 1;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) return 1;   /* a self call may write it */
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (rdw_writes_ivar(nt, _ch, iv)) return 1; }
  return 0;
}
int desugar_reader_index_write(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "[]=")) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || nt_ref(nt, recv, "receiver") >= 0 ||
        nt_ref(nt, recv, "arguments") >= 0 || nt_ref(nt, recv, "block") >= 0) continue;
    const char *rn = nt_str(nt, recv, "name");
    Scope *sc = comp_scope_of(c, id);
    if (!rn || !sc || sc->class_id < 0) continue;
    const char *iv = rdw_reader_ivar(c, recv, sc->class_id, sc->is_cmethod, rn);
    if (!iv) continue;
    char ivn[SP_NAMES_BUF]; snprintf(ivn, sizeof ivn, "%s", iv);
    int args = nt_ref(nt, id, "arguments");
    if (args < 0 || rdw_writes_ivar(nt, args, ivn)) continue;
    int ivr = nt_new_node(nt, "InstanceVariableReadNode");
    int w = nt_new_node(nt, "CallNode");
    int body = nt_new_node(nt, "StatementsNode");
    if (ivr < 0 || w < 0 || body < 0) break;
    nt_node_set_str(nt, ivr, "name", ivn);
    nt_node_set_str(nt, w, "name", "[]=");
    nt_set_attr_write(nt, w, nt_attr_write(nt, id));   /* the store stays the assignment it was */
    nt_node_set_ref(nt, w, "receiver", ivr);
    nt_node_set_ref(nt, w, "arguments", args);
    nt_node_set_int(nt, w, "node_line", nt_int(nt, id, "node_line", 0));
    nt_node_set_int(nt, w, "node_file", nt_int(nt, id, "node_file", 0));
    int seq[2] = { recv, w };
    nt_node_set_arr(nt, body, "body", seq, 2);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_grow_node_arrays(c);
    int encl = c->nscope[id];
    c->nscope[ivr] = encl; c->nscope[w] = encl; c->nscope[body] = encl;
    changed = 1;
  }
  return changed;
}

int desugar_index_assign_user_recv(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const NodeKind ikinds[] = {
    NK_IndexOrWriteNode, NK_IndexAndWriteNode, NK_IndexOperatorWriteNode
  };
  int changed = 0;
  for (int ki = 0; ki < 3; ki++)
  NT_FOREACH_KIND(nt, ikinds[ki], id) {
    NodeKind k = ikinds[ki];
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    int v = nt_ref(nt, id, "value");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (recv < 0 || v < 0 || an != 1 || !av || nt_ref(nt, id, "block") >= 0) continue;
    NodeKind rk = nt_kind(nt, recv);
    /* ENV's own [] and []= (no program constant named ENV): a key with
       effects is held in a local, read for both calls */
    int env = rk == NK_ConstantReadNode && nt_name_is(nt, recv, SYM_ENV) && !comp_const(c, "ENV");
    if (env && nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) continue;
    if (!ix_pure(nt, recv) || (!env && !ix_pure(nt, av[0]))) continue;
    const char *get = "[]";
    if (!env && (nt_is_const_ref_kind(rk))) {
      /* `Mod[k] ||= v` on a module or class whose `[]` / `[]=` are its own
         class-level methods (activesupport's IsolatedExecutionState store):
         the same rewrite, calling the constant's methods */
      const char *cn = nt_str(nt, recv, "name");
      int cid = cn ? const_node_class_index(c, recv) : -1;
      if (cid < 0 || cid >= c->nclasses) continue;
      /* (one that lacks either raises CRuby's NoMethodError from the call of it) */
      if (c->classes[cid].is_struct && call_target(c, id, cid, "[]", CT_CMETHOD, NULL) < 0) get = "new";   /* (a Struct's `S[v]`) */
    }
    else if (!env) {
      TyKind rt = comp_ntype(c, recv);
      if (!ty_is_object(rt)) rt = infer_type(c, recv);   /* a local's type lives in its scope slot */
      if (!ty_is_object(rt)) continue;
      int cid = ty_object_class(rt);
      if (cid < 0 || cid >= c->nclasses) continue;
      if (call_target(c, id, cid, "[]", CT_METHODS, NULL) < 0 || call_target(c, id, cid, "[]=", CT_METHODS, NULL) < 0) continue;
    }
    const char *op = k == NK_IndexOperatorWriteNode ? nt_str(nt, id, "binary_operator") : NULL;
    if (k == NK_IndexOperatorWriteNode && !op) continue;
    int key = av[0];
    int base = nt->count;
    char kname[48]; snprintf(kname, sizeof kname, "__ixk_%s", comp_node_tag(c, id));
    int kw = -1;
    if (!ix_pure(nt, key)) {
      kw = nt_new_node(nt, "LocalVariableWriteNode");
      if (kw < 0) continue;
      nt_node_set_str(nt, kw, "name", kname); nt_node_set_int(nt, kw, "depth", 0);
      nt_node_set_ref(nt, kw, "value", key);
      key = ixw_read(nt, kname);
    }
    int recv2 = nt_clone_subtree(nt, recv), key2 = nt_clone_subtree(nt, key);
    if (recv2 < 0 || key2 < 0) continue;
    int read = ix_index_call(nt, get, recv, key, -1, nt_ignore_visibility(nt, id));
    if (read < 0) continue;
    /* a held key makes id `(k = key; <the rewrite>)`, the rewrite a node of its own */
    int tgt = kw >= 0 ? nt_new_node(nt, "CallNode") : id;
    if (tgt < 0) continue;
    /* the store answers the value it assigns (ix_held_store) */
    char vname[48]; snprintf(vname, sizeof vname, "__ixv_%s", comp_node_tag(c, id));
    int vr = ixw_read(nt, vname);
    int set = vr >= 0 ? ix_index_call(nt, "[]=", recv2, key2, vr, nt_ignore_visibility(nt, id)) : -1;
    if (op) {
      /* (v = r[k] op v'; r[k] = v; v) */
      int opc = ix_index_call(nt, op, read, v, -1, 0);
      if (opc < 0 || ix_held_store(nt, vname, opc, set, tgt) < 0) continue;
    }
    else {
      int store = ix_held_store(nt, vname, v, set, -1);
      if (store < 0) continue;
      nt_node_reset(nt, tgt, k == NK_IndexOrWriteNode ? "OrNode" : "AndNode");
      nt_node_set_ref(nt, tgt, "left", read);
      nt_node_set_ref(nt, tgt, "right", store);
    }
    if (kw >= 0) {
      int stmts = nt_new_node(nt, "StatementsNode");
      if (stmts < 0) continue;
      int body[2] = { kw, tgt };
      nt_node_set_arr(nt, stmts, "body", body, 2);
      nt_node_reset(nt, id, "ParenthesesNode");
      nt_node_set_ref(nt, id, "body", stmts);
      scope_local_intern(comp_scope_of(c, id), kname);
    }
    scope_local_intern(comp_scope_of(c, id), vname);
    comp_stamp_nodes_from(c, base, id);
    changed = 1;
  }
  return changed;
}

/* ---- `r[k] = v` on an object whose `[]=` is the program's ----
   An index assignment answers v, whatever `[]=` returns (a `[]=` that
   answers :ok, or one that calls `super(k, v * 2)`). The call answered what
   the method returned. Where the value is taken, the node becomes
     (__ixr_N = r; __ixk_N_0 = k; (__ixv_N = v; __ixr_N[__ixk_N_0] = __ixv_N; __ixv_N))
   so each part runs once, in Ruby's order, and the expression answers the
   held value (ix_held_store). self, a constant and a literal key stay
   where they are; a splat key `*a` is held as `[*a]` and spread from the
   hold. An immediate value is passed and answered as itself.
   The receiver is typed as such a class, or is a box that can hold one,
   or names a class whose own `self.[]=` the call reaches. A key list with
   a block or keywords is left alone, and so is a reopened
   builtin's `[]=`.
   `r.x = v` through a writer that a reopened builtin defines is rewritten
   the same way, and `r&.x = v` with the held receiver asked for nil. */
static int ixa_literal(const NodeTable *nt, int n) {
  switch (nt_kind(nt, n)) {
    case NK_SymbolNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
      return 1;
    default: return 0;
  }
}
/* `C`, `A::B`, `::C`: a constant whose every segment is one, no call */
static int ixa_const_chain(const NodeTable *nt, int n) {
  for (int d = 0; n >= 0 && d < 64; d++) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_ConstantReadNode) return 1;
    if (k != NK_ConstantPathNode) return 0;
    n = nt_ref(nt, n, "parent");
    if (n < 0) return 1;
  }
  return 0;
}
static int ixa_immediate(const NodeTable *nt, int n) {
  return ixa_literal(nt, n) && nt_kind(nt, n) != NK_StringNode;
}
static int ixa_hold(NodeTable *nt, const char *name, int value) {
  int w = nt_new_node(nt, "LocalVariableWriteNode");
  if (w < 0) return -1;
  nt_node_set_str(nt, w, "name", name); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", value);
  return w;
}
/* Does a builtin's reopening, or a module one can include, define a writer `x=`? */
static int ixa_reopen_writer(Compiler *c) {
  for (int i = 0; i < c->nscopes; i++) {
    const Scope *s = &c->scopes[i];
    if (s->class_id >= 0 && !s->is_cmethod && s->name && name_is_plain_setter(s->name) &&
        (comp_class_is_module(c, &c->classes[s->class_id]) || is_builtin_reopen(c->classes[s->class_id].name))) return 1;
  }
  return 0;
}
/* `held` only for a receiver that is not nil: __ixr.nil? ? nil : held */
static int ixa_unless_nil(NodeTable *nt, const char *rname, int held) {
  int nq = nt_new_node(nt, "CallNode"), nl = nt_new_node(nt, "NilNode"), ts = nt_new_node(nt, "StatementsNode");
  int es = nt_new_node(nt, "StatementsNode"), el = nt_new_node(nt, "ElseNode"), f = nt_new_node(nt, "IfNode");
  int rd = ixw_read(nt, rname);
  if (nq < 0 || nl < 0 || ts < 0 || es < 0 || el < 0 || f < 0 || rd < 0) return -1;
  nt_node_set_str(nt, nq, "name", "nil?");
  nt_node_set_ref(nt, nq, "receiver", rd);
  nt_node_set_ref(nt, nq, "arguments", -1); nt_node_set_ref(nt, nq, "block", -1);
  nt_node_set_arr(nt, ts, "body", &nl, 1);
  nt_node_set_arr(nt, es, "body", &held, 1);
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, f, "predicate", nq);
  nt_node_set_ref(nt, f, "statements", ts);
  nt_node_set_ref(nt, f, "subsequent", el);
  return f;
}
int desugar_index_assign_value(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int n_inst_aset = -1, n_cm_aset = -1;
  const int *inst_aset = comp_name_responders_nodep(c, "[]=", 0, &n_inst_aset);
  comp_name_responders_nodep(c, "[]=", 1, &n_cm_aset);
  const int writers = ixa_reopen_writer(c);
  if (n_inst_aset == 0 && n_cm_aset == 0 && !writers) return 0;
  /* Snapshot ascending `[]=` call ids before rewrites grow/edit nt. */
  int ccap = 0, cn = 0, *cids = NULL;
  for (int id = an_calls_named_first(c, "[]="); id >= 0; id = an_calls_named_next(id)) {
    if (id >= n0) break;
    if (nt_kind(nt, id) != NK_CallNode || !nt_attr_write(nt, id) || nt_safe_nav(nt, id)) continue;
    SP_VEC_ENSURE(cids, ccap, cn + 1, 32);
    cids[cn++] = id;
  }
  for (int id = 0; writers && id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_attr_write(nt, id) || !name_is_plain_setter(nt_str(nt, id, "name"))) continue;
    SP_VEC_ENSURE(cids, ccap, cn + 1, 32);
    cids[cn++] = id;
  }
  if (cn == 0) return 0;
  MtabMark mt_pass = mtab_mark(c);
  for (int ci2 = 0; ci2 < cn; ci2++) {
    int id = cids[ci2];
    mtab_pop(c, mt_pass);
    if (nt_kind(nt, id) != NK_CallNode || !nt_attr_write(nt, id)) continue;
    int safe = nt_safe_nav(nt, id);
    if (safe && !name_is_plain_setter(nt_str(nt, id, "name"))) continue;
    /* Most `h[k] = v` calls are statements whose return value is dropped;
       check parent/value-dropped before calling infer_type or call_target. */
    const int *parent = nt_parents_pin(nt);
    int skip = id >= nt->count || parent[id] < 0 || an_value_dropped(c, parent, id) || nt_kind(nt, parent[id]) == NK_DefinedNode;
    nt_parents_unpin(nt);
    if (skip) continue;
    mtab_push_in(c, id);   /* (what the call's name asks of the tables is the call's) */
    const char *nm = nt_str(nt, id, "name");
    int writer = name_is_plain_setter(nm);
    if (!nm || (!writer && !is_index_assign(nm)) || nt_ref(nt, id, "block") >= 0) continue;
    int recv = nt_ref(nt, id, "receiver");
    int an; const int *av = nt_call_args(nt, id, &an);
    if (!av || (writer ? an != 1 || recv < 0 || nt_kind(nt, av[0]) == NK_SplatNode : an < 2)) continue;
    if (nt_argv_has(nt, av, an, NT_ARG_BLOCK | NT_ARG_KEYWORDS)) continue;
    int user = 0;
    if (writer) {
      TyKind wt = infer_type(c, recv);
      /* (the dispatch of a boxed receiver gives the value itself) */
      if (ty_is_object(wt) || ty_is_untyped(wt) || wt == TY_POLY || wt == TY_CLASS) continue;
      const CallPlan p = cplan_user_fresh(c, id);
      if (p.mi < 0 || c->scopes[p.mi].is_cmethod) continue;
      user = 1;
    }
    else if (recv < 0) {
      /* `self[k] = v` in a class method (the receiver left as self's
         call) of a class whose class-level `[]=` is the program's */
      Scope *rs = comp_scope_of(c, id);
      user = rs && rs->is_cmethod && rs->class_id >= 0 && rs->class_id < c->nclasses &&
             call_target(c, id, rs->class_id, "[]=", CT_CMETHOD, NULL) >= 0;
      if (!user) continue;
    }
    TyKind rt = recv >= 0 && !user ? comp_ntype(c, recv) : TY_UNKNOWN;
    if (recv >= 0 && !user && !ty_is_object(rt)) rt = infer_type(c, recv);   /* a local's type lives in its scope slot */
    if (!user && ty_is_object(rt)) {
      int cid = ty_object_class(rt);
      user = (cid >= 0 && cid < c->nclasses && call_target(c, id, cid, "[]=", CT_METHODS, NULL) >= 0) ||
             cplan_sub_over_builtin_rt(c, id, rt);
    }
    else if (!user && (ty_is_hash(rt) || ty_is_array(rt)))
      user = an_reopen_owner(c, id, ty_is_hash(rt) ? CORE_HASH : CORE_ARRAY) >= 0;
    /* a box that can hold an object of such a class (one with a
       construction site, as desugar_index_op_write_user asks) */
    else if (rt == TY_POLY && n_inst_aset != 0) {
      int n = 0;
      const int *ks = poly_recv_classes(c, id, &n);
      if (ks) {
        for (int i = 0; i < n && !user; i++) {
          int pk = ks[i];
          user = c->classes[pk].ctor_reachable && !is_builtin_reopen(c->classes[pk].name) &&
                 call_target(c, id, pk, "[]=", CT_METHODS, NULL) >= 0;
        }
      }
      else if (n_inst_aset > 0) {
        for (int i = 0; i < n_inst_aset && !user; i++) {
          int pk = inst_aset[2 * i];
          user = c->classes[pk].ctor_reachable && !is_builtin_reopen(c->classes[pk].name) &&
                 call_target(c, id, pk, "[]=", CT_METHODS, NULL) >= 0;
        }
      }
      else {
        for (int pk = 0; pk < c->nclasses && !user; pk++) {
          user = c->classes[pk].ctor_reachable && !is_builtin_reopen(c->classes[pk].name) &&
                 call_target(c, id, pk, "[]=", CT_METHODS, NULL) >= 0;
        }
      }
    }
    /* a class-level `self.[]=` of a class a constant (or a local that
       holds one class) names, as the class method call resolves it */
    if (!user && n_cm_aset != 0) user = class_recv_user_cmethod(c, id, recv, "[]=") >= 0;
    if (!user) continue;
    /* nt_new_node can move the table: copy what is read from it first */
    int nkeys = an - 1;
    int *keys = sp_xmalloc(sizeof(int) * (size_t)an), *body = sp_xmalloc(sizeof(int) * (size_t)(an + 2));
    for (int i = 0; i < an; i++) keys[i] = av[i];
    int val = keys[nkeys];
    int may_private = nt_ignore_visibility(nt, id);
    char *mname = sp_xstrdup(nm);
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    char tag[128]; snprintf(tag, sizeof tag, "%s", comp_node_tag(c, id));
    char rname[128], vname[128], kname[128];
    snprintf(rname, sizeof rname, "__ixr_%s", tag);
    snprintf(vname, sizeof vname, "__ixv_%s", tag);
    Scope *sc = comp_scope_of(c, id);
    int base = nt->count, nb = 0, ok = 1;
    /* self and a constant read the same object twice */
    int self_recv = recv < 0 || (nt_kind(nt, recv) == NK_SelfNode && !safe) ||
                    (!safe && ixa_const_chain(nt, recv) && ixa_immediate(nt, val));
    int recv2 = recv;
    if (!self_recv) {
      int rw = ixa_hold(nt, rname, recv);
      if (rw < 0 || (recv2 = ixw_read(nt, rname)) < 0) ok = 0;
      else { body[nb++] = rw; scope_local_intern(sc, rname); cls_fact_same(c, recv2, recv); }
    }
    for (int i = 0; i < nkeys && ok; i++) {
      if (ixa_literal(nt, keys[i])) continue;
      snprintf(kname, sizeof kname, "__ixk_%s_%d", tag, i);
      /* a splat key holds its Array, `[*a]`, and spreads the hold */
      int spl = nt_kind(nt, keys[i]) == NK_SplatNode;
      int kw = ixa_hold(nt, kname, spl ? ast_array(nt, &keys[i], 1) : keys[i]);
      if (kw < 0 || (keys[i] = ixw_read(nt, kname)) < 0) { ok = 0; break; }
      if (spl) {
        int sn = nt_new_node(nt, "SplatNode");
        nt_node_set_ref(nt, sn, "expression", keys[i]);
        keys[i] = sn;
      }
      body[nb++] = kw;
      scope_local_intern(sc, kname);
    }
    /* an immediate value (nil, true, a Symbol, a number) is passed and
       answered as itself: no held local, whose box an Integer parameter
       another call types would have to unbox */
    int imm = ixa_immediate(nt, val);
    int vr = !ok ? -1 : imm ? val : ixw_read(nt, vname);
    int sa = vr >= 0 ? nt_new_node(nt, "ArgumentsNode") : -1;
    int set = sa >= 0 ? nt_new_node(nt, "CallNode") : -1;
    if (set >= 0) {
      keys[nkeys] = vr;
      nt_node_set_arr(nt, sa, "arguments", keys, nkeys + 1);
      nt_node_set_str(nt, set, "name", mname);
      nt_node_set_ref(nt, set, "receiver", recv2);
      nt_node_set_ref(nt, set, "arguments", sa);
      nt_set_ignore_visibility(nt, set, may_private);
      nt_node_set_int(nt, set, "node_line", line);
      nt_node_set_int(nt, set, "node_file", file);
    }
    /* the holds first, then (v = value; r[k] = v; v), or r[k] = imm; imm */
    int held = set < 0 ? -1 : imm ? ix_store_call(nt, set) : ix_held_store(nt, vname, val, set, -1);
    int ans = held >= 0 && imm ? nt_clone_subtree(nt, val) : -1;
    if (safe && held >= 0) {
      int both[2] = { held, ans }, in = imm ? nt_new_node(nt, "StatementsNode") : held, pn = imm ? nt_new_node(nt, "ParenthesesNode") : held;
      if (imm && in >= 0 && pn >= 0 && ans >= 0) { nt_node_set_arr(nt, in, "body", both, 2); nt_node_set_ref(nt, pn, "body", in); }
      held = pn < 0 || in < 0 ? -1 : ixa_unless_nil(nt, rname, pn);
      imm = 0;
    }
    int st = held >= 0 && (!imm || ans >= 0) ? nt_new_node(nt, "StatementsNode") : -1;
    if (st >= 0) {
      body[nb++] = held;
      if (imm) body[nb++] = ans;
      nt_node_set_arr(nt, st, "body", body, nb);
      nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
      nt_node_set_ref(nt, id, "body", st);
      if (!imm) scope_local_intern(sc, vname);
      changed = 1;
    }
    free(keys); free(body); free(mname);
    comp_stamp_nodes_from(c, base, id);
  }
  mtab_pop(c, mt_pass);
  free(cids);
  return changed;
}

/* ---- `Klass.attr op= v` / `||=` / `&&=` on a class object ----
   The attribute op-assign emitters serve object receivers; a CONSTANT
   receiver (a class-level accessor, `Config.limit += 5`) was refused. The
   receiver evaluates without effect, so the node becomes what Ruby defines:
     Klass.a op= v   ->  Klass.a = Klass.a op v
     Klass.a ||= v   ->  Klass.a || (Klass.a = v)     (&&= likewise) */
static int ca_attr_call(NodeTable *nt, int recv, const char *name, int arg, int may_private) {
  int cl = nt_new_node(nt, "CallNode"); if (cl < 0) return -1;
  nt_set_ignore_visibility(nt, cl, may_private);
  nt_node_set_ref(nt, cl, "receiver", recv); nt_node_set_str(nt, cl, "name", name);
  if (name_is_plain_setter(name)) nt_set_attr_write(nt, cl, 1);
  if (arg >= 0) {
    int args = nt_new_node(nt, "ArgumentsNode"); if (args < 0) return -1;
    nt_node_set_arr(nt, args, "arguments", &arg, 1);
    nt_node_set_ref(nt, cl, "arguments", args);
  }
  else nt_node_set_ref(nt, cl, "arguments", -1);
  nt_node_set_ref(nt, cl, "block", -1);
  return cl;
}
/* `recv&.a op= v` (and `||=`, `&&=`) is nil when recv is: the read, the
   operator and the write all happen only for a receiver that is not nil.
   The op-write lowerings below take the receiver as present, so a nil one
   was called (a segfault through a writer with a body, a refusal for an
   accessor in value position). Before any of them runs it becomes

     (__snw_N = recv).nil? ? nil : __snw_N.a op= v

   with the receiver evaluated once, as CRuby does. The `if` stands where
   the op-write stood, so a statement stays a statement and its write is
   emitted as one. */
int desugar_safe_nav_attr_write_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  return nt_safe_nav(nt, id) && nt_ref(nt, id, "receiver") >= 0 && nt_str(nt, id, "name") &&
         nt_ref(nt, id, "value") >= 0;
}
int desugar_safe_nav_attr_write_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!desugar_safe_nav_attr_write_left(c, lc, id)) return 0;
  const char *ty = nt_type(nt, id);
  int recv = nt_ref(nt, id, "receiver");
  const char *rn = nt_str(nt, id, "name");
  int v = nt_ref(nt, id, "value");
  const char *bop = nt_str(nt, id, "binary_operator");
  char tyb[32], bopb[16];
  snprintf(tyb, sizeof tyb, "%s", ty);
  snprintf(bopb, sizeof bopb, "%s", bop ? bop : "");
  char rnb[256]; snprintf(rnb, sizeof rnb, "%s", rn);
  char tname[48]; snprintf(tname, sizeof tname, "__snw_%s", comp_node_tag(c, id));
  int w = nt_new_node(nt, "LocalVariableWriteNode");
  int pw = nt_new_node(nt, "ParenthesesNode");
  int pws = nt_new_node(nt, "StatementsNode");
  int r2 = nt_new_node(nt, "LocalVariableReadNode");
  int nq = nt_new_node(nt, "CallNode");
  int nil_n = nt_new_node(nt, "NilNode");
  int ts = nt_new_node(nt, "StatementsNode");
  int op = nt_new_node(nt, tyb);
  int es = nt_new_node(nt, "StatementsNode");
  int eln = nt_new_node(nt, "ElseNode");
  if (w < 0 || pw < 0 || pws < 0 || r2 < 0 || nq < 0 || nil_n < 0 || ts < 0 || op < 0 || es < 0 ||
      eln < 0) return 0;
  nt_node_set_str(nt, w, "name", tname); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", recv);
  nt_node_set_arr(nt, pws, "body", &w, 1);
  nt_node_set_ref(nt, pw, "body", pws);
  nt_node_set_str(nt, r2, "name", tname); nt_node_set_int(nt, r2, "depth", 0);
  nt_node_set_str(nt, nq, "name", "nil?");
  nt_node_set_ref(nt, nq, "receiver", pw);
  nt_node_set_ref(nt, nq, "arguments", -1); nt_node_set_ref(nt, nq, "block", -1);
  nt_node_set_arr(nt, ts, "body", &nil_n, 1);
  /* the op-write itself, on the bound receiver, with a plain `.` */
  nt_node_set_ref(nt, op, "receiver", r2);
  nt_set_ignore_visibility(nt, op, nt_ignore_visibility(nt, id));
  nt_node_set_str(nt, op, "name", rnb);
  if (bopb[0]) nt_node_set_str(nt, op, "binary_operator", bopb);
  nt_node_set_ref(nt, op, "value", v);
  /* the source position of the op-write, which a refusal of the rewritten
     one (a receiver that is always nil, a value position) reports */
  long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
  {
    int pos[3] = { op, w, nq };
    for (int k = 0; k < 3 && ln > 0; k++) {
      nt_node_set_int(nt, pos[k], "node_line", ln);
      nt_node_set_int(nt, pos[k], "node_file", fl);
    }
  }
  nt_node_set_arr(nt, es, "body", &op, 1);
  nt_node_set_ref(nt, eln, "statements", es);
  nt_node_reset_keep_loc(nt, id, "IfNode");
  nt_node_set_ref(nt, id, "predicate", nq);
  nt_node_set_ref(nt, id, "statements", ts);
  nt_node_set_ref(nt, id, "subsequent", eln);
  return 1;
}

/* Is self at node id a class or module: a statement of a class or module
   body, or in a `def self.m` or a def of the body's `class << self`, or in
   a class_eval-family block, whose self is the class the call is made on
   (a hook's `base.class_eval do ... end`, spliced into the includer with
   the block still around its statements)? A block of a call that gives its
   block another self (define_method, instance_eval, a class builder's) on
   the way says no, as does `class << obj`; any other block or a lambda
   keeps self. */
static int ca_self_is_class(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  const int *par = lower_parents(c, lc);
  if (!par) return 0;
  int def = -1;
  for (int n = par[id]; n >= 0; n = par[n]) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode) {
      if (def >= 0) return 0;   /* a def inside a def: the outer's self is not it */
      def = n;
      int r = nt_ref(nt, n, "receiver");
      if (r >= 0) return nt_kind(nt, r) == NK_SelfNode;
      continue;
    }
    if (k == NK_SingletonClassNode) {
      int e = nt_ref(nt, n, "expression");
      return def >= 0 && e >= 0 && nt_kind(nt, e) == NK_SelfNode;
    }
    if (nt_is_class_or_mod_kind(k)) return def < 0;
    if (k == NK_BlockNode) {
      int call = par[n];
      const char *cn = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
      if (!cn) return 0;
      if (is_class_eval_family(cn)) return def < 0;   /* Module's: self in the block is the class it is called on */
      if (sp_streq(cn, "instance_eval") || sp_streq(cn, "instance_exec") || sp_streq(cn, "define_method") ||
          sp_streq(cn, "define_singleton_method") || is_new_name(cn) || sp_streq(cn, "define"))
        return 0;
    }
  }
  return 0;
}

int desugar_const_attr_op_assign_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  /* a constant, or self where self is a class: `self.a op= v` in a class
     method reads and writes the class the method was called on, a subclass
     included, which `self.a = self.a op v` does and the attribute emitters,
     which know the object receivers, did not */
  if (!nt_is_const_ref_kind(rk) && !(rk == NK_SelfNode && ca_self_is_class(c, lc, id))) return 0;
  /* the dumper spells the attribute once, as `name`; the writer is name= */
  const char *rn = nt_str(nt, id, "name");
  if (!rn || !rn[0] || nt_ref(nt, id, "value") < 0 || nt_ref(nt, id, "arguments") >= 0) return 0;
  return nt_kind(nt, id) != NK_CallOperatorWriteNode || nt_str(nt, id, "binary_operator") != NULL;
}
int desugar_const_attr_op_assign_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!desugar_const_attr_op_assign_left(c, lc, id)) return 0;
  NodeKind k = nt_kind(nt, id);
  int is_op = k == NK_CallOperatorWriteNode, is_or = k == NK_CallOrWriteNode;
  int recv = nt_ref(nt, id, "receiver"), v = nt_ref(nt, id, "value");
  const char *rn = nt_str(nt, id, "name");
  const char *op = is_op ? nt_str(nt, id, "binary_operator") : NULL;
  char *wn = setter_name_of(rn);   /* this rewrite's copy, freed on every way out */
  int done = 0;
  int recv2 = nt_clone_subtree(nt, recv);
  int read = recv2 >= 0 ? ca_attr_call(nt, recv, rn, -1, nt_ignore_visibility(nt, id)) : -1;
  if (read >= 0 && op) {
    int opc = ca_attr_call(nt, read, op, v, 0);
    int store = opc >= 0 ? ca_attr_call(nt, recv2, wn, opc, nt_ignore_visibility(nt, id)) : -1;
    if (store >= 0) {
      int na = nt_ref(nt, store, "arguments");
      nt_node_reset(nt, id, "CallNode");
      nt_set_ignore_visibility(nt, id, nt_ignore_visibility(nt, store));
      nt_node_set_ref(nt, id, "receiver", recv2); nt_node_set_str(nt, id, "name", wn);
      nt_set_attr_write(nt, id, 1);
      nt_node_set_ref(nt, id, "arguments", na); nt_node_set_ref(nt, id, "block", -1);
      done = 1;
    }
  }
  else if (read >= 0) {
    int store = ca_attr_call(nt, recv2, wn, v, nt_ignore_visibility(nt, id));
    if (store >= 0) {
      nt_node_reset(nt, id, is_or ? "OrNode" : "AndNode");
      nt_node_set_ref(nt, id, "left", read); nt_node_set_ref(nt, id, "right", store);
      done = 1;
    }
  }
  free(wn);
  return done;
}

/* ---- `t op= x` whose operator a program reopened ----
   `t op= x` is `t = t op x`: Ruby calls the value's `op`, and a program
   that reopened a builtin class with its own (`class Integer; def +(o)`)
   gets that method, as `t = t + x` does. The operator-write emitters
   apply the builtin operator, so `v = 1; v += 2` answered 3 where CRuby
   answers the reopening's 42. An operator-write whose operator some
   builtin class's reopening defines becomes the plain write and call:

     v op= x        ->  v = v op x          (a local, ivar, class
                                             variable, global, constant)
     r[k] op= x     ->  r[k] = r[k] op x
     r.a op= x      ->  r.a = r.a op x

   with the receiver and the key evaluated once, through a fresh local
   unless they are variables or literals (ix_pure); a key list other than
   one plain argument is left alone. `||=` and `&&=` call no operator, and
   `r&.a op= x` is already an op-write on a bound receiver
   (desugar_safe_nav_attr_write). From there the calls
   are ordinary calls: this runs before desugar_builtin_scalar_defs, so they
   get the per-call-site copies a written `v + x` gets, and the call plan
   binds the rest the same way. The gate reads the program's text only,
   since no class is registered yet: a top-level builtin class that has the
   operator (builtin_method_known) redefining it via def, alias/alias_method,
   define_method, class_eval/module_eval/class_exec/module_exec, class-method
   helpers (`def self.m`, `class << Builtin`, `def Builtin.m`, `extend`), or a
   transitively prepended/included module (including `Module.new` and
   `included`/`prepended` hooks). The rewrite is what Ruby means for a value
   of any class, so one of a class that did not reopen the operator still gets
   the builtin answer. */
typedef enum { OW_BODY = 0, OW_SCLASS, OW_EXTMOD, OW_EXTMOD_SCLASS, OW_CMETHOD, OW_HOOK } OwMode;
typedef struct { int node; OwMode mode; } OwFrame;
typedef struct {
  const char **mods; int nmods, capmods;     /* instance-mixin modules (prepend/include) */
  const char **exts; int nexts, capexts;     /* class-method helper modules (extend / sclass mixin) */
  SpStrIntMap mods_seen, exts_seen;          /* O(1) dedup for mods and exts */
  OwFrame *stk;      int nstk, capstk;       /* iterative traversal stack */
} OwCtx;
typedef struct {
  SpStrIntMap head;
  int *id, *next, n, cap;
} OwIdBuckets;

static void ow_bucket_push(OwIdBuckets *b, const char *key, int node_id) {
  if (!key) return;
  if (b->n >= b->cap) {
    int ncap = b->cap ? b->cap * 2 : 16;
    b->id = sp_xrealloc(b->id, sizeof *b->id * (size_t)ncap);
    b->next = sp_xrealloc(b->next, sizeof *b->next * (size_t)ncap);
    b->cap = ncap;
  }
  b->id[b->n] = node_id;
  b->next[b->n] = sp_strint_get(&b->head, key, -1);
  sp_strint_put_ref(&b->head, key, b->n++, 64);
}
static void ow_bucket_free(OwIdBuckets *b) {
  sp_strint_free_refs(&b->head);
  free(b->id);
  free(b->next);
}

static const char *ow_top_const_name(const NodeTable *nt, int id) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ConstantReadNode) return nt_str(nt, id, "name");
  if (k == NK_ConstantPathNode) {
    int p = nt_ref(nt, id, "parent");
    if (p < 0) return nt_str(nt, id, "name");
    if (nt_kind(nt, p) == NK_ConstantReadNode && nt_str(nt, p, "name") && sp_streq(nt_str(nt, p, "name"), "Object"))
      return nt_str(nt, id, "name");
    if (nt_kind(nt, p) == NK_ConstantPathNode && nt_ref(nt, p, "parent") < 0 &&
        nt_str(nt, p, "name") && sp_streq(nt_str(nt, p, "name"), "Object"))
      return nt_str(nt, id, "name");
  }
  return NULL;
}
static int ow_class_is_top_level(const NodeTable *nt, const int *par, int cls_node) {
  int cp = class_def_path(nt, cls_node);
  if (cp < 0) return 0;
  if (nt_kind(nt, cp) == NK_ConstantPathNode) return ow_top_const_name(nt, cp) != NULL;
  if (nt_int(nt, cp, "root_anchored", 0)) return 1;
  for (int p = par[cls_node]; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ClassNode) {
      int pcp = class_def_path(nt, p);
      const char *pn = ow_top_const_name(nt, pcp);
      if (pn && sp_streq(pn, "Object")) {
        if ((pcp >= 0 && nt_kind(nt, pcp) == NK_ConstantPathNode) || nt_int(nt, pcp, "root_anchored", 0)) return 1;
        continue;
      }
      return 0;
    }
    if (pk == NK_ModuleNode || pk == NK_SingletonClassNode) return 0;
  }
  return 1;
}
static const char *ow_mod_leaf(const NodeTable *nt, int id) {
  if (id < 0) return NULL;
  return nt_is_const_ref_kind(nt_kind(nt, id)) ? nt_str(nt, id, "name") : NULL;
}
static void ow_push_name(const char ***arr, int *n, int *cap, SpStrIntMap *seen, const char *mn) {
  if (!mn || sp_strint_get(seen, mn, 0)) return;
  sp_strint_put_ref(seen, mn, 1, 32);
  if (*n >= *cap) *arr = sp_vec_grow(*arr, cap, *n + 1, 8, sizeof **arr);
  (*arr)[(*n)++] = mn;
}
static void ow_push_node(OwCtx *ctx, int node, OwMode mode) {
  if (node < 0) return;
  if (ctx->nstk >= ctx->capstk) ctx->stk = sp_vec_grow(ctx->stk, &ctx->capstk, ctx->nstk + 1, 32, sizeof *ctx->stk);
  ctx->stk[ctx->nstk++] = (OwFrame){ node, mode };
}
static int ow_mode_is_meta(OwMode mode) {
  return mode == OW_SCLASS || mode == OW_EXTMOD || mode == OW_EXTMOD_SCLASS;
}
static int ow_call_checks(const NodeTable *nt, int id, const char *op, OwMode mode, OwCtx *ctx) {
  if (!ow_mode_is_meta(mode) && sce_pending_stmt_defines(nt, id, op)) return 1;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  int an = 0;
  const int *av = nt_call_args(nt, id, &an);
  while (is_send_family(nm) && an >= 1) {
    const char *sn = an_literal_name(nt, av[0]);
    if (!sn) return 0;
    nm = sn; av++; an--;
  }
  if ((mode == OW_BODY || ow_mode_is_meta(mode)) &&
      (sp_streq(nm, "public") || sp_streq(nm, "private") || sp_streq(nm, "protected") ||
       sp_streq(nm, "module_function"))) {
    for (int a = 0; a < an; a++)
      if (nt_kind(nt, av[a]) == NK_DefNode) ow_push_node(ctx, av[a], mode);
    return 0;
  }
  if (ow_mode_is_meta(mode)) {
    if ((mode == OW_SCLASS || mode == OW_EXTMOD) && (sp_streq(nm, "prepend") || sp_streq(nm, "include"))) {
      for (int a = 0; a < an; a++) ow_push_name(&ctx->exts, &ctx->nexts, &ctx->capexts, &ctx->exts_seen, ow_mod_leaf(nt, av[a]));
    } else if (is_class_eval_family(nm)) {
      int blk = nt_ref(nt, id, "block");
      if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) ow_push_node(ctx, nt_ref(nt, blk, "body"), mode);
    }
    return 0;
  }
  if (is_define_method_name(nm) || is_alias_method_name(nm)) {
    const char *tn = an >= 1 ? an_literal_name(nt, av[0]) : NULL;
    return tn && sp_streq(tn, op);
  }
  if (sp_streq(nm, "prepend") || sp_streq(nm, "include")) {
    for (int a = 0; a < an; a++) ow_push_name(&ctx->mods, &ctx->nmods, &ctx->capmods, &ctx->mods_seen, ow_mod_leaf(nt, av[a]));
    return 0;
  }
  if (sp_streq(nm, "extend")) {
    for (int a = 0; a < an; a++) ow_push_name(&ctx->exts, &ctx->nexts, &ctx->capexts, &ctx->exts_seen, ow_mod_leaf(nt, av[a]));
    return 0;
  }
  if (is_class_eval_family(nm)) {
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) ow_push_node(ctx, nt_ref(nt, blk, "body"), OW_BODY);
    return 0;
  }
  return 0;
}
static int ow_drain(const NodeTable *nt, const char *op, OwCtx *ctx) {
  while (ctx->nstk > 0) {
    OwFrame f = ctx->stk[--ctx->nstk];
    int node = f.node;
    OwMode mode = f.mode;
    if (node < 0) continue;
    NodeKind k = nt_kind(nt, node);
    if (k == NK_ClassNode || k == NK_ModuleNode) continue;
    if (k == NK_SingletonClassNode) {
      if (mode == OW_BODY || mode == OW_EXTMOD) {
        int ex = nt_ref(nt, node, "expression");
        if (ex >= 0 && nt_kind(nt, ex) == NK_SelfNode)
          ow_push_node(ctx, nt_ref(nt, node, "body"), mode == OW_EXTMOD ? OW_EXTMOD_SCLASS : OW_SCLASS);
      }
      continue;
    }
    if (k == NK_DefNode) {
      int rv = nt_ref(nt, node, "receiver");
      const char *dnm = nt_str(nt, node, "name");
      if (mode == OW_BODY) {
        if (rv < 0) {
          if (dnm && sp_streq(dnm, op)) return 1;
        } else if (nt_kind(nt, rv) == NK_SelfNode) {
          OwMode dm = dnm && (sp_streq(dnm, "included") || sp_streq(dnm, "prepended")) ? OW_HOOK : OW_CMETHOD;
          ow_push_node(ctx, nt_ref(nt, node, "body"), dm);
        }
      } else if (mode == OW_SCLASS) {
        if (rv < 0) {
          OwMode dm = dnm && (sp_streq(dnm, "included") || sp_streq(dnm, "prepended")) ? OW_HOOK : OW_CMETHOD;
          ow_push_node(ctx, nt_ref(nt, node, "body"), dm);
        }
      } else if (mode == OW_EXTMOD) {
        if (rv < 0) {
          ow_push_node(ctx, nt_ref(nt, node, "body"), OW_CMETHOD);
        } else if (nt_kind(nt, rv) == NK_SelfNode && dnm && sp_streq(dnm, "extended")) {
          ow_push_node(ctx, nt_ref(nt, node, "body"), OW_HOOK);
        }
      } else if (mode == OW_EXTMOD_SCLASS) {
        if (rv < 0 && dnm && sp_streq(dnm, "extended"))
          ow_push_node(ctx, nt_ref(nt, node, "body"), OW_HOOK);
      }
      continue;
    }
    if (k == NK_AliasMethodNode) {
      if (mode == OW_BODY) {
        const char *nn = an_literal_name(nt, nt_ref(nt, node, "new_name"));
        if (nn && sp_streq(nn, op)) return 1;
      }
      continue;
    }
    if (k == NK_CallNode) {
      int rv = nt_ref(nt, node, "receiver");
      int match_recv = mode == OW_HOOK
                           ? (rv < 0 || nt_kind(nt, rv) == NK_SelfNode || nt_kind(nt, rv) == NK_LocalVariableReadNode)
                           : (rv < 0 || nt_kind(nt, rv) == NK_SelfNode);
      if (match_recv) {
        if (ow_call_checks(nt, node, op, mode, ctx)) return 1;
      } else if (!ow_mode_is_meta(mode) && sce_pending_stmt_defines(nt, node, op)) {
        return 1;
      }
      continue;
    }
    if (k == NK_StatementsNode || k == NK_ParenthesesNode || k == NK_IfNode || k == NK_UnlessNode ||
        k == NK_ElseNode || k == NK_BeginNode || k == NK_RescueNode || k == NK_RescueModifierNode ||
        k == NK_EnsureNode || k == NK_CaseNode || k == NK_WhenNode || k == NK_CaseMatchNode ||
        k == NK_InNode || k == NK_AndNode || k == NK_OrNode || k == NK_WhileNode || k == NK_UntilNode ||
        k == NK_ForNode || k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode ||
        k == NK_ClassVariableWriteNode || k == NK_GlobalVariableWriteNode || k == NK_ConstantWriteNode ||
        k == NK_MultiWriteNode) {
      int ch;
      for (NtChildIter it = nt_children(nt, node); nt_child_next(nt, &it, &ch); ) ow_push_node(ctx, ch, mode);
    }
  }
  return 0;
}
static int ow_reopened(const NodeTable *nt, const char *op) {
  OwCtx ctx = {0};
  int hit = 0;
  const int *par = nt_parents((NodeTable *)nt);
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *cn = ow_top_const_name(nt, class_def_path(nt, k));
    if (!cn || !builtin_method_known(cn, op) || !ow_class_is_top_level(nt, par, k)) continue;
    ow_push_node(&ctx, class_def_body(nt, k), OW_BODY);
    if (ow_drain(nt, op, &ctx)) { hit = 1; goto done; }
  }
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) {
    const char *cn = ow_top_const_name(nt, nt_ref(nt, sc, "expression"));
    if (!cn || !builtin_method_known(cn, op)) continue;
    ow_push_node(&ctx, nt_ref(nt, sc, "body"), OW_SCLASS);
    if (ow_drain(nt, op, &ctx)) { hit = 1; goto done; }
  }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *cn = ow_top_const_name(nt, nt_ref(nt, d, "receiver"));
    if (!cn || !builtin_method_known(cn, op)) continue;
    ow_push_node(&ctx, nt_ref(nt, d, "body"), OW_CMETHOD);
    if (ow_drain(nt, op, &ctx)) { hit = 1; goto done; }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = ow_top_const_name(nt, nt_ref(nt, id, "receiver"));
    if (!cn || !builtin_method_known(cn, op)) continue;
    if (ow_call_checks(nt, id, op, OW_BODY, &ctx) || ow_drain(nt, op, &ctx)) { hit = 1; goto done; }
  }
  if (ctx.nmods > 0 || ctx.nexts > 0) {
    /* Index module definitions (including Module.new) and constant-receiver
       calls by leaf name so transitive mixin walks stay strictly O(N). */
    OwIdBuckets mdefs = {0}, ccalls = {0};
    int ndk = 0; const NodeKind *dk = class_def_module_kinds(&ndk);
    for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], m) {
      if (!class_def_is_module(nt, m)) continue;
      ow_bucket_push(&mdefs, class_def_name(nt, m), m);
    }
    NT_FOREACH_KIND(nt, NK_CallNode, id)
      ow_bucket_push(&ccalls, ow_mod_leaf(nt, nt_ref(nt, id, "receiver")), id);
    int mi = 0, ei = 0;
    while (mi < ctx.nmods || ei < ctx.nexts) {
      int is_ext = mi >= ctx.nmods;
      const char *mn = is_ext ? ctx.exts[ei++] : ctx.mods[mi++];
      OwMode mmode = is_ext ? OW_EXTMOD : OW_BODY;
      for (int i = sp_strint_get(&mdefs.head, mn, -1); i >= 0; i = mdefs.next[i]) {
        ow_push_node(&ctx, class_def_body(nt, mdefs.id[i]), mmode);
        if (ow_drain(nt, op, &ctx)) { hit = 1; break; }
      }
      if (hit) break;
      for (int i = sp_strint_get(&ccalls.head, mn, -1); i >= 0; i = ccalls.next[i]) {
        if (ow_call_checks(nt, ccalls.id[i], op, mmode, &ctx) || ow_drain(nt, op, &ctx)) { hit = 1; break; }
      }
      if (hit) break;
    }
    ow_bucket_free(&mdefs);
    ow_bucket_free(&ccalls);
  }
done:
  sp_strint_free_refs(&ctx.mods_seen);
  sp_strint_free_refs(&ctx.exts_seen);
  free(ctx.mods);
  free(ctx.exts);
  free(ctx.stk);
  return hit;
}
/* n read twice: n and a clone when it is pure, else two reads of a local
   `__ow<role>_N` that a write appended to pre[] assigns n to */
static void ow_twice(Compiler *c, NodeTable *nt, int id, int n, char role, int *pre, int *npre,
                     int *first, int *second) {
  if (ix_pure(nt, n)) { *first = n; *second = nt_clone_subtree(nt, n); return; }
  char tn[64]; snprintf(tn, sizeof tn, "__ow%c_%s", role, comp_node_tag(c, id));
  int w = nt_new_node(nt, "LocalVariableWriteNode");
  *first = nt_new_node(nt, "LocalVariableReadNode");
  *second = nt_new_node(nt, "LocalVariableReadNode");
  if (w < 0 || *first < 0 || *second < 0) { *first = *second = -1; return; }
  nt_node_set_str(nt, w, "name", tn); nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", n);
  for (int r = 0; r < 2; r++) {
    int rd = r ? *second : *first;
    nt_node_set_str(nt, rd, "name", tn); nt_node_set_int(nt, rd, "depth", 0);
  }
  pre[(*npre)++] = w;
}
/* May the program take a constant away, by the names its text holds? */
static int cov_removes_const(const NodeTable *nt) {
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *s = k == NK_CallNode ? nt_str(nt, id, "name") : k == NK_SymbolNode ? nt_str(nt, id, "value")
                  : k == NK_StringNode ? nt_str(nt, id, "content") : NULL;
    if (s && strstr(s, "remove_const")) return 1;
  }
  return 0;
}
/* Is `v` a literal whose class has the binary operator `op`? */
static int cov_literal_has(const NodeTable *nt, int v, const char *op) {
  switch (nt_kind(nt, v)) {
  case NK_IntegerNode: return 1;
  case NK_FloatNode: return !strpbrk(op, "&|^<>");
  case NK_StringNode: case NK_InterpolatedStringNode: return sp_streq(op, "+") || sp_streq(op, "*") || sp_streq(op, "%");
  case NK_ArrayNode: return sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*") || sp_streq(op, "&") || sp_streq(op, "|");
  default: return 0;
  }
}
/* May a write under `if`, in another body or by a multiple assignment give a
   constant of the name of `id` something else than such a literal? (One this
   pass wrote out reads the constant itself.) */
static int cov_other_write(const NodeTable *nt, int id) {
  const char *name = nt_str(nt, id, "name"), *op = nt_str(nt, id, "binary_operator");
  static const NodeKind OTHER[] = { NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantTargetNode };
  for (int i = 0; i < 3; i++)
    NT_FOREACH_KIND(nt, OTHER[i], w) if (sp_streq(nt_str(nt, w, "name"), name)) return 1;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    int v = nt_ref(nt, w, "value");
    if (!sp_streq(nt_str(nt, w, "name"), name) || cov_literal_has(nt, v, op)) continue;
    int r = nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
    if (nt_kind(nt, r) != NK_ConstantReadNode || !sp_streq(nt_str(nt, r, "name"), name)) return 1;
  }
  return 0;
}
/* Does the operand `n` define a class or hold a jump, so that no value may come? */
static int cov_operand_odd(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_BreakNode || k == NK_NextNode ||
      k == NK_ReturnNode || (k == NK_CallNode && nt_str(nt, n, "name") && is_diverging_call(nt_str(nt, n, "name")))) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) if (cov_operand_odd(nt, ch)) return 1;
  return 0;
}
/* Has the class, module or program body the constant write `id` stands in
   given the same constant a literal with the write's operator ahead of it,
   in a body that runs wherever the program does? */
static int cov_assigned_before(const NodeTable *nt, const int *par, int id) {
  int at = id, stmt = -1, body = -1;
  for (int q = par[id]; q >= 0; at = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (body < 0) {
      if (k == NK_StatementsNode) stmt = at;
      if (k == NK_SingletonClassNode || k == NK_DefinedNode) return 0;
      if ((k == NK_ClassNode || k == NK_ModuleNode || k == NK_ProgramNode) && nt_kind(nt, at) == NK_StatementsNode) body = at;
    }
    else if (k != NK_ClassNode && k != NK_ModuleNode && k != NK_StatementsNode && k != NK_ProgramNode) return 0;
    /* (a required file's body runs where its require does) */
    if (k == NK_ProgramNode && nt_int(nt, q, "load_file", 0) > 0) return 0;
  }
  int n = 0, has = 0;
  const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n && st[i] != stmt; i++)
    if (nt_kind(nt, st[i]) == NK_ConstantWriteNode && sp_streq(nt_str(nt, st[i], "name"), nt_str(nt, id, "name")))
      has = cov_literal_has(nt, nt_ref(nt, st[i], "value"), nt_str(nt, id, "binary_operator"));
  return has;
}
/* Is the value of the constant write id read? A condition reads it, which ct_value_discarded takes as dropped. */
static int cov_value_read(const NodeTable *nt, const int *par, int id) {
  if (!ct_value_discarded(nt, par, id)) return 1;
  for (int cur = id, p = par[id]; p >= 0; cur = p, p = par[p])
    switch (nt_kind(nt, p)) {
    case NK_IfNode: case NK_UnlessNode: return nt_ref(nt, p, "predicate") == cur;
    case NK_StatementsNode: {
      int n = 0;
      const int *st = nt_arr(nt, p, "body", &n);
      if (!n || st[n - 1] != cur) return 0;
      break;
    }
    case NK_ParenthesesNode: break;
    default: return 0;
    }
  return 0;
}
/* A constant's operator write read as a value, `p(X += 1)`, is the write it
   spells, `p(X = X + 1)`. Only where its own body has given X a literal
   already: a write that reads an inherited or an outer X, or that may have
   none to read, stays as it was. */
int desugar_const_op_write_value(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = NULL;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ConstantOperatorWriteNode) continue;
    if (!par) { if (cov_removes_const(nt)) return 0; par = comp_parent_map(c); }
    int v = nt_ref(nt, id, "value");
    const char *bop = nt_str(nt, id, "binary_operator");
    if (!bop || v < 0 || !cov_value_read(nt, par, id) || !cov_assigned_before(nt, par, id) || cov_other_write(nt, id) ||
        cov_operand_odd(nt, v)) continue;
    char op[8]; snprintf(op, sizeof op, "%s", bop);
    int rd = nt_new_node(nt, "ConstantReadNode");
    if (rd < 0) continue;
    nt_node_set_str(nt, rd, "name", nt_str(nt, id, "name"));
    int call = ca_attr_call(nt, rd, op, v, 0);
    if (call < 0) continue;
    nt_node_set_type(nt, id, "ConstantWriteNode");
    nt_node_set_ref(nt, id, "value", call);
    par = comp_parent_map(c);
    changed = 1;
  }
  return changed;
}
/* The constant path `n` (`A`, `A::B`, `::A::B`) after `pre` in buf; 0 when it is more than constants or too long. */
static int cov_path(const NodeTable *nt, int n, const char *pre, char *buf, size_t cap) {
  char up[256];
  if (nt_kind(nt, n) == NK_ConstantPathNode) {
    int p = nt_ref(nt, n, "parent");
    if (p < 0) pre = "";
    else { if (!cov_path(nt, p, pre, up, sizeof up)) return 0; pre = up; }
  }
  else if (nt_kind(nt, n) != NK_ConstantReadNode) return 0;
  const char *name = nt_str(nt, n, "name");
  return name && (size_t)snprintf(buf, cap, "%s::%s", pre, name) < cap;
}
/* The path of the class or module whose body the node `id` stands in, "" at the top level; 0 when it has none. */
static int cov_scope(const NodeTable *nt, const int *par, int id, char *buf, size_t cap) {
  int at = id, q = par[id];
  for (; q >= 0; at = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_SingletonClassNode) return 0;
    if ((k == NK_ClassNode || k == NK_ModuleNode) && nt_ref(nt, q, "body") == at) break;
  }
  if (q < 0) { *buf = 0; return 1; }
  char up[256];
  return cov_scope(nt, par, q, up, sizeof up) && cov_path(nt, nt_ref(nt, q, "constant_path"), up, buf, cap);
}
static int cov_module_at(const NodeTable *nt, const int *par, const char *path) {
  static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode };
  char up[256], full[256];
  if (!*path) return 1;
  for (int i = 0; i < 2; i++)
    NT_FOREACH_KIND(nt, kinds[i], id)
      if (cov_scope(nt, par, id, up, sizeof up) && cov_path(nt, nt_ref(nt, id, "constant_path"), up, full, sizeof full) &&
          sp_streq(full, path)) return 1;
  return 0;
}
/* The scope a constant write is of: that of its body, or the module its path is under, as the body sees it. */
static int cov_owner(const NodeTable *nt, const int *par, int id, char *buf, size_t cap) {
  int t = nt_kind(nt, id) == NK_ConstantPathTargetNode ? id : nt_ref(nt, id, "target");
  char up[256];
  if (!cov_scope(nt, par, id, up, sizeof up)) return 0;
  if (t < 0) return (size_t)snprintf(buf, cap, "%s", up) < cap;
  int p = nt_ref(nt, t, "parent");
  if (p < 0) { *buf = 0; return 1; }
  for (;;) {
    if (cov_path(nt, p, up, buf, cap) && cov_module_at(nt, par, buf)) return 1;
    if (!*up) return 0;
    for (char *e = up + strlen(up); ; ) if (*--e == ':' || e == up) { e[e > up ? -1 : 0] = 0; break; }
  }
}
static int cov_calls(const NodeTable *nt, const char *name) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) if (sp_streq(nt_str(nt, id, "name"), name)) return 1;
  return 0;
}
/* Does the write `w` run wherever `id` does, ahead of it: a statement of the same body, or of a class or module there? */
static int cov_runs_before(const NodeTable *nt, const int *par, int w, int id) {
  for (int at = w, q = par[w]; q >= 0; at = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_ClassNode || k == NK_ModuleNode) continue;
    if (k != NK_StatementsNode) return 0;
    int to = id, n = 0;
    while (to >= 0 && par[to] != q) to = par[to];
    if (to < 0) continue;
    const int *st = nt_arr(nt, q, "body", &n);
    for (int i = 0; i < n && st[i] != to; i++) if (st[i] == at) return 1;
    return 0;
  }
  return 0;
}
/* Is the constant that the write `id` reads the one it writes? It may be an inherited or an outer one, one of
   const_missing or const_set, or a private one, which a path does not read. */
static int cov_reads_own(const NodeTable *nt, const int *par, int id) {
  static const NodeKind plain[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode };
  static const NodeKind other[] = { NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode,
                                    NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode,
                                    NK_ConstantTargetNode, NK_ConstantPathTargetNode, NK_ClassNode, NK_ModuleNode };
  NodeKind k = nt_kind(nt, id);
  int t = nt_ref(nt, id, "target"), elsewhere = 0, proven = 0, or = k == NK_ConstantOrWriteNode || k == NK_ConstantPathOrWriteNode;
  const char *name = nt_str(nt, t >= 0 ? t : id, "name");
  char own[256], at[256];
  if (!name || cov_removes_const(nt) || (t >= 0 && cov_calls(nt, "private_constant")) || !cov_owner(nt, par, id, own, sizeof own)) return 0;
  for (size_t i = 0; i < sizeof plain / sizeof *plain; i++)
    NT_FOREACH_KIND(nt, plain[i], w) {
      int wt = nt_ref(nt, w, "target");
      if (!sp_streq(nt_str(nt, wt >= 0 ? wt : w, "name"), name)) continue;
      if (!cov_owner(nt, par, w, at, sizeof at) || !sp_streq(at, own)) { elsewhere = 1; continue; }
      /* (`||=` does not give a constant that starts as nil its type) */
      if (or && nt_kind(nt, nt_ref(nt, w, "value")) == NK_NilNode) return 0;
      proven |= cov_runs_before(nt, par, w, id);
    }
  if (proven) return 1;
  if (!or || elsewhere || cov_calls(nt, "const_set")) return 0;
  for (size_t i = 0; i < sizeof other / sizeof *other; i++)
    NT_FOREACH_KIND(nt, other[i], w) {
      int wt = nt_ref(nt, w, i < 8 ? "target" : "constant_path");
      if (sp_streq(nt_str(nt, wt >= 0 ? wt : w, "name"), name) &&
          (i >= 8 || !cov_owner(nt, par, w, at, sizeof at) || !sp_streq(at, own))) return 0;
    }
  return 1;
}
/* `M::X &&= v`, `M::X ||= v`, `M::X += v`, `X &&= v` and `X ||= v` read as a value are the write and a read of the
   constant, `(M::X &&= v; M::X)`: a write of these forms is a statement alone. */
int desugar_const_write_value(Compiler *c) {
  static const NodeKind kinds[] = { NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantPathOrWriteNode,
                                    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = comp_parent_map(c);
  int n0 = nt->count, nid = 0, *ids = NULL;
  for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++)
    NT_FOREACH_KIND(nt, kinds[k], id) {
      if (id >= n0 || par[id] < 0 || nt_kind(nt, par[id]) == NK_DefinedNode || !cov_value_read(nt, par, id) || !cov_reads_own(nt, par, id)) continue;
      int p = nt_ref(nt, id, "target");
      while (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode) p = nt_ref(nt, p, "parent");
      if (p >= 0 && nt_kind(nt, p) != NK_ConstantReadNode) continue;
      ids = sp_xrealloc(ids, sizeof *ids * (size_t)(nid + 2));
      ids[nid++] = id;
      ids[nid++] = par[id];
    }
  for (int i = 0; i < nid; i += 2) {
    /* (the write stays the node the load record lists) */
    int id = ids[i], up = ids[i + 1], t = nt_ref(nt, id, "target"), base = nt->count;
    int rd = t >= 0 ? nt_clone_subtree(nt, t) : nt_new_node(nt, "ConstantReadNode");
    if (t < 0) {
      nt_node_set_str(nt, rd, "name", nt_str(nt, id, "name"));
      nt_copy_loc(nt, rd, id);
    }
    int st = nt_new_node(nt, "StatementsNode"), paren = nt_new_node(nt, "ParenthesesNode"), body[2] = { id, rd };
    nt_copy_loc(nt, paren, id);
    nt_node_set_ref(nt, paren, "body", st);
    an_replace_child(c, up, id, paren);
    nt_node_set_arr(nt, st, "body", body, 2);
    comp_grow_node_arrays(c);
    for (int k = base; k < nt->count; k++) c->nscope[k] = c->nscope[id];
  }
  free(ids);
  return nid > 0;
}

int desugar_reopened_op_write(Compiler *c) {
  static const struct { NodeKind k; const char *write, *read; } vars[] = {
    { NK_LocalVariableOperatorWriteNode,    "LocalVariableWriteNode",    "LocalVariableReadNode" },
    { NK_InstanceVariableOperatorWriteNode, "InstanceVariableWriteNode", "InstanceVariableReadNode" },
    { NK_ClassVariableOperatorWriteNode,    "ClassVariableWriteNode",    "ClassVariableReadNode" },
    { NK_GlobalVariableOperatorWriteNode,   "GlobalVariableWriteNode",   "GlobalVariableReadNode" },
    { NK_ConstantOperatorWriteNode,         "ConstantWriteNode",         "ConstantReadNode" },
  };
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  /* the answer per operator, asked once: a scan of every class body per
     operator-write would grow with the program twice over */
  char memo_op[24][8]; int memo_ans[24], nmemo = 0;
  char *rn = NULL, *wn = NULL;   /* this round's copies, freed by the next */
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    int f = -1, attr = nt_kind(nt, id) == NK_CallOperatorWriteNode;
    for (int j = 0; j < (int)(sizeof vars / sizeof vars[0]); j++) if (vars[j].k == k) f = j;
    if (f < 0 && k != NK_IndexOperatorWriteNode && !attr) continue;
    const char *bop = nt_str(nt, id, "binary_operator");
    int v = nt_ref(nt, id, "value");
    if (!bop || v < 0 || strlen(bop) >= sizeof memo_op[0]) continue;
    int m = 0;
    while (m < nmemo && !sp_streq(memo_op[m], bop)) m++;
    if (m == nmemo) {
      if (nmemo == 24) continue;
      snprintf(memo_op[m], sizeof memo_op[0], "%s", bop);
      memo_ans[m] = ow_reopened(nt, bop);
      nmemo++;
    }
    if (!memo_ans[m]) continue;
    char op[8]; snprintf(op, sizeof op, "%s", bop);
    if (f >= 0) {
      int rd = nt_new_node(nt, vars[f].read);
      if (rd < 0) continue;
      nt_node_set_str(nt, rd, "name", nt_str(nt, id, "name"));
      if (f == 0) nt_local_facts_from(nt, rd, id);
      if (k == NK_LocalVariableOperatorWriteNode) nt_node_set_int(nt, rd, "depth", nt_int(nt, id, "depth", 0));
      int call = ca_attr_call(nt, rd, op, v, 0);
      if (call < 0) continue;
      nt_node_set_type(nt, id, vars[f].write);
      nt_node_set_ref(nt, id, "value", call);
      changed = 1;
      continue;
    }
    int recv = nt_ref(nt, id, "receiver"), pre[3], npre = 0, r1, r2, store = -1;
    if (recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) continue;
    if (k == NK_IndexOperatorWriteNode) {
      int an; const int *av = nt_call_args(nt, id, &an);
      if (an != 1) continue;
      if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) continue;
      int key = av[0], k1, k2;
      ow_twice(c, nt, id, recv, 'r', pre, &npre, &r1, &r2);
      ow_twice(c, nt, id, key, 'k', pre, &npre, &k1, &k2);
      if (r1 < 0 || r2 < 0 || k1 < 0 || k2 < 0) continue;
      int read = ix_index_call(nt, "[]", r1, k1, -1, nt_ignore_visibility(nt, id));
      int opc = read >= 0 ? ix_index_call(nt, op, read, v, -1, 0) : -1;
      store = opc >= 0 ? ix_store_call(nt, ix_index_call(nt, "[]=", r2, k2, opc, nt_ignore_visibility(nt, id))) : -1;
    }
    else {
      const char *an = nt_str(nt, id, "name");
      if (!an) continue;
      free(rn); free(wn);
      rn = name_dup(an);
      wn = setter_name_of(an);
      ow_twice(c, nt, id, recv, 'r', pre, &npre, &r1, &r2);
      if (r1 < 0 || r2 < 0) continue;
      int read = ca_attr_call(nt, r1, rn, -1, nt_ignore_visibility(nt, id));
      int opc = read >= 0 ? ca_attr_call(nt, read, op, v, 0) : -1;
      store = opc >= 0 ? ca_attr_call(nt, r2, wn, opc, nt_ignore_visibility(nt, id)) : -1;
    }
    if (store < 0) continue;
    pre[npre++] = store;
    int st = nt_new_node(nt, "StatementsNode");
    if (st < 0) continue;
    nt_node_set_arr(nt, st, "body", pre, npre);
    nt_node_reset(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", st);
    changed = 1;
  }
  free(rn);
  free(wn);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* `x += obj` (and - | &) on a variable that holds an Array, obj an object with a #to_ary: written out as
   `x = x + obj`, whose operand desugar_array_op_to_ary converts. The slot's type is asked of a read of the
   variable, made once and kept with the node. */
int desugar_array_op_write_to_ary(Compiler *c) {
  static const struct { NodeKind k; const char *write, *read; } vars[] = {
    { NK_LocalVariableOperatorWriteNode,    "LocalVariableWriteNode",    "LocalVariableReadNode" },
    { NK_InstanceVariableOperatorWriteNode, "InstanceVariableWriteNode", "InstanceVariableReadNode" },
    { NK_ClassVariableOperatorWriteNode,    "ClassVariableWriteNode",    "ClassVariableReadNode" },
    { NK_GlobalVariableOperatorWriteNode,   "GlobalVariableWriteNode",   "GlobalVariableReadNode" },
  };
  int n_to_ary = -1, changed = 0;
  (void)comp_name_responders(c, "to_ary", 0, &n_to_ary);
  if (n_to_ary == 0) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int f = 0; f < (int)(sizeof vars / sizeof vars[0]); f++)
    NT_FOREACH_KIND(nt, vars[f].k, id) {
      if (id >= n0) continue;
      const char *bop = nt_str(nt, id, "binary_operator");
      int v = nt_ref(nt, id, "value");
      if (!bop || v < 0 || !(sp_streq(bop, "+") || sp_streq(bop, "-") || sp_streq(bop, "|") || sp_streq(bop, "&")) ||
          !ary_operand_has_to_ary(c, id, v)) continue;
      char op[4]; snprintf(op, sizeof op, "%s", bop);
      int base = nt->count, rd = nt_int(nt, id, "ary_slot_read", -1);
      if (rd < 0) {
        if ((rd = nt_new_node(nt, vars[f].read)) < 0) continue;
        nt_node_set_str(nt, rd, "name", nt_str(nt, id, "name"));
        if (f == 0) {
          nt_local_facts_from(nt, rd, id);
          nt_node_set_int(nt, rd, "depth", nt_int(nt, id, "depth", 0));
        }
        nt_node_set_int(nt, id, "ary_slot_read", rd);
        comp_stamp_scope_from(c, base, id);
      }
      if (!ty_is_array(infer_type(c, rd))) continue;
      base = nt->count;
      int call = ca_attr_call(nt, rd, op, v, 0);
      if (call < 0) continue;
      nt_node_set_type(nt, id, vars[f].write);
      nt_node_set_ref(nt, id, "value", call);
      comp_stamp_scope_from(c, base, id);
      changed = 1;
    }
  return changed;
}
