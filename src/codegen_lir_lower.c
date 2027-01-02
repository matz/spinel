/* codegen_lir_lower.c -- lower a Spinel method's body to typed LIR steps and print to C.

   Every Ruby semantic decision comes from Layer 1 plans (call_plan.h, repr.h,
   builtin_ops.h, poll_plan.h, holder.h). The adapter also uses codegen
   helpers for C types, signatures, and source locations. What a plan
   answers with more than Step 1's 17 ops can express refuses the whole method
   before emitting a byte or mutating any table, so the legacy emitter writes
   it unchanged. No raw Ruby method-name string comparisons live here. */
#include "codegen_lir_lower.h"
#include "lir.h"
#include "call_plan.h"
#include "builtin_ops.h"
#include "builtin_names.h"
#include "codegen_call_arms.h"
#include "codegen_internal.h"
#include "poll_plan.h"
#include "value_pos.h"
#include "analyze.h"
#include <ctype.h>
#include <stdlib.h>

typedef struct {
  Compiler *c;
  int si;                    /* the method's scope index */
  LirFunc *fn;
  int block;                 /* basic block currently being filled */
  int nloops;                /* enclosing loops around current node */
  int leave, next;           /* innermost loop's break / next target blocks */
  int self_local;            /* LirLocal index of `self` for instance methods, or -1 */
  int self_type;             /* LIR pointer type index of `self`, or LIR_NO_TYPE */
  int *locals;               /* by Scope.locals index: LirLocal index, or -1 */
  int *callees, ncallees;    /* by LirCallee index: target Scope index */
  const char *refused;       /* first refusal reason, or NULL */
} Lowering;

/* First refusal stands; every helper short-circuits once refused. */
static int lower_refuse(Lowering *l, const char *why) {
  if (!l->refused) l->refused = why;
  return -1;
}

/* ---- types and descriptors ---- */

/* Map a settled Layer 1 Repr to a Step 1 LIR type (plain scalars, String
   handles, or plain object pointers). */
static int lower_type(Lowering *l, Repr r) {
  if (r.big || r.cell == RC_HEAP) return lower_refuse(l, "a value the steps do not hold");
  if (r.kind == RK_SCALAR) {
    if (r.as_ty == TY_INT) return LIR_INT;
    if (r.as_ty == TY_FLOAT) return LIR_FLOAT;
    if (r.as_ty == TY_BOOL) return LIR_BOOL;
    return lower_refuse(l, "a value the steps do not hold");
  }
  if (r.kind != RK_PTR || r.exc) return lower_refuse(l, "a value the steps do not hold");
  if (r.as_ty == TY_STRING ? !r.handle : !ty_is_object(r.as_ty))
    return lower_refuse(l, "a value the steps do not hold");
  Buf name = {0};
  emit_result_ctype(l->c, r, &name);
  int type = lir_type_ptr(l->fn, name.p ? name.p : "");
  free(name.p);
  if (type < 0) return lower_refuse(l, "a value the steps do not hold");
  return type;
}

static int lower_node_type(Lowering *l, int id) {
  return lower_type(l, repr_of(l->c, id));
}

static int lower_local(Lowering *l, int id) {
  Scope *s = &l->c->scopes[l->si];
  const char *name = nt_str(l->c->nt, id, "name");
  LocalVar *lv = name && comp_scope_of(l->c, id) == s ? scope_local(s, name) : NULL;
  if (!lv) return lower_refuse(l, "a local of another scope");
  int i = (int)(lv - s->locals);
  if (l->locals[i] >= 0) return l->locals[i];
  if (lv->is_cell || lv->maybe_unset || lv->or_written)
    return lower_refuse(l, "a local that is captured or may be unset");
  int type = lower_type(l, repr_of_slot(l->c, lv));
  if (l->refused) return -1;
  SpName cname = {0};
  l->locals[i] = lir_local(l->fn, type, sp_namef(&cname, "lv_%s", lv->name), lv->is_param);
  sp_name_drop(&cname);
  return l->locals[i];
}

/* Plain user-class instance field on `self` (no nilbit, no assigned mark,
   and for writes no frozen check or RBS pin). */
static int lower_ivar_desc(Lowering *l, int id, int is_write, int *out_type) {
  Compiler *c = l->c;
  const NodeTable *nt = c->nt;
  const Scope *s = &c->scopes[l->si];
  if (l->self_local < 0 || s->class_id < 0 || s->is_cmethod)
    return lower_refuse(l, "an instance variable outside a plain instance method");
  if (!is_write && ie_nil_ivar_read(c, id))
    return lower_refuse(l, "a nil-only instance variable read");
  const char *nm = nt_str(nt, id, "name");
  if (!nm || nm[0] != '@' || !nm[1] || nm[1] == '@')
    return lower_refuse(l, "an instance variable without a plain name");
  HolderRef h;
  if (!holder_of_node(c, id, &h) || h.cls_slot || h.idx < 0)
    return lower_refuse(l, "an instance variable without a plain field");
  int icid = -1, iiv = -1;
  if (ivar_node_slot(c, id, &icid, &iiv) != 1 || icid < 0 || iiv < 0 || ivar_has_nilbit(c, icid, iiv))
    return lower_refuse(l, "an instance variable with a nil bit or non-instance slot");
  if (is_write) {
    if (class_ivar_needs_frozen_check(c, s->class_id, NULL))
      return lower_refuse(l, "an instance variable store needing a frozen check");
    if (class_ivar_pinned(&c->classes[s->class_id], nm))
      return lower_refuse(l, "an instance variable checked at the store");
    char mk[300];
    const char *m = ivar_write_mark(c, id, mk, sizeof mk);
    if (m) {
      if (m != mk) free((char *)m);
      return lower_refuse(l, "an instance variable with an assigned mark");
    }
  }
  int type = lower_type(l, h.r);
  if (l->refused) return -1;
  SpName fnm = {0};
  int iv = lir_ivar(l->fn, l->self_type, type, sp_namef(&fnm, "iv_%s", iv_c(nm + 1)));
  sp_name_drop(&fnm);
  if (iv < 0) return lower_refuse(l, "an instance variable descriptor the steps reject");
  *out_type = type;
  return iv;
}

/* Plain user global variable slot (excluding special/runtime globals and
   dropped version cells). */
static int lower_gvar_desc(Lowering *l, int id, int is_write, int *out_type) {
  Compiler *c = l->c;
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || nm[0] != '$' || !(isalpha((unsigned char)nm[1]) || nm[1] == '_'))
    return lower_refuse(l, "a special global variable");
  if (is_runtime_gvar_name(nm + 1) || is_std_stream_global(nm) || is_program_name_global(nm) ||
      is_loaded_features_global(nm) || is_load_path_global(nm) || is_errinfo_gvar_name(nm))
    return lower_refuse(l, "a runtime-backed global variable");
  if (is_write && cplan_cell_write_dropped(c, id))
    return lower_refuse(l, "a dropped version cell write");
  HolderRef gh;
  if (!holder_of_node_in(c, id, -1, &gh) || !gh.lv || gh.runtime_owned)
    return lower_refuse(l, "a global variable without a plain slot");
  int type = lower_type(l, gh.r);
  if (l->refused) return -1;
  SpName cname = {0}, dflag = {0};
  const char *cn = sp_namef(&cname, "gv_%s", gh.lv->name);
  const char *df = gvar_defined_probed(c, gh.lv->name) ? sp_namef(&dflag, "gvdef_%s", gh.lv->name) : NULL;
  int gv = lir_gvar(l->fn, type, cn, df);
  sp_name_drop(&cname);
  sp_name_drop(&dflag);
  if (gv < 0) return lower_refuse(l, "a global variable descriptor the steps reject");
  *out_type = type;
  return gv;
}

/* ---- values, effects, and tests ---- */

static int lower_value(Lowering *l, int id, int type);
static void lower_effect(Lowering *l, int id);
static void lower_test(Lowering *l, int id, int yes, int no);

static int lower_new_block(Lowering *l) { return lir_block(l->fn, NULL, 0); }
static void lower_left(Lowering *l) { l->block = lower_new_block(l); }

static int lower_nil(Lowering *l, int type, int node) {
  if (!lir_is_pointer(type)) return lower_refuse(l, "nil where a plain value is taken");
  return lir_const_nil(l->fn, l->block, type, node);
}

static int lower_no_value(Lowering *l, int type) {
  switch (type) {
    case LIR_INT:   return lir_const_int(l->fn, l->block, 0, -1);
    case LIR_FLOAT: return lir_const_float(l->fn, l->block, 0.0, -1);
    case LIR_BOOL:  return lir_const_bool(l->fn, l->block, 0, -1);
    default:        return lir_const_nil(l->fn, l->block, type, -1);
  }
}

static int lower_body_value(Lowering *l, int id, int type) {
  int n = 0;
  const int *stmts = id >= 0 ? nt_arr(l->c->nt, id, "body", &n) : NULL;
  for (int i = 0; i + 1 < n; i++) lower_effect(l, stmts[i]);
  return n > 0 ? lower_value(l, stmts[n - 1], type) : lower_nil(l, type, id);
}

static void lower_body_effect(Lowering *l, int id) {
  int n = 0;
  const int *stmts = id >= 0 ? nt_arr(l->c->nt, id, "body", &n) : NULL;
  for (int i = 0; i < n; i++) lower_effect(l, stmts[i]);
}

/* ---- conditionals ---- */

typedef struct { int then_stmts, otherwise; } LowerArms;

static LowerArms lower_arms(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  return (LowerArms){ nt_ref(nt, id, "statements"),
                      nt_ref(nt, id, nt_kind(nt, id) == NK_IfNode ? "subsequent" : "else_clause") };
}

static int lower_if_test(Lowering *l, int id, int *other) {
  int first = lower_new_block(l);
  *other = lower_new_block(l);
  int is_if = nt_kind(l->c->nt, id) == NK_IfNode;
  lower_test(l, nt_ref(l->c->nt, id, "predicate"), is_if ? first : *other, is_if ? *other : first);
  return first;
}

static int lower_if_value(Lowering *l, int id, int type) {
  const NodeTable *nt = l->c->nt;
  LowerArms arms = lower_arms(l, id);
  int other, first = lower_if_test(l, id, &other), join = lir_block(l->fn, &type, 1);
  l->block = first;
  int v = lower_body_value(l, arms.then_stmts, type);
  lir_jump(l->fn, l->block, join, &v, 1);
  l->block = other;
  if (arms.otherwise < 0) v = lower_nil(l, type, id);
  else if (nt_kind(nt, arms.otherwise) == NK_ElseNode)
    v = lower_body_value(l, nt_ref(nt, arms.otherwise, "statements"), type);
  else v = lower_value(l, arms.otherwise, type);
  lir_jump(l->fn, l->block, join, &v, 1);
  l->block = join;
  return lir_block_param(l->fn, join, 0);
}

static void lower_if_effect(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  LowerArms arms = lower_arms(l, id);
  int other, first = lower_if_test(l, id, &other), join = lower_new_block(l);
  l->block = first;
  lower_body_effect(l, arms.then_stmts);
  lir_jump(l->fn, l->block, join, NULL, 0);
  l->block = other;
  if (arms.otherwise >= 0 && nt_kind(nt, arms.otherwise) == NK_ElseNode)
    lower_body_effect(l, nt_ref(nt, arms.otherwise, "statements"));
  else if (arms.otherwise >= 0) lower_effect(l, arms.otherwise);
  lir_jump(l->fn, l->block, join, NULL, 0);
  l->block = join;
}

static void lower_branch(Lowering *l, int v, int type, int yes, int no, int node) {
  if (type == LIR_BOOL) lir_branch(l->fn, l->block, v, yes, no, node);
  else if (lir_is_pointer(type)) lir_branch(l->fn, l->block, lir_is_nil(l->fn, l->block, v, node), no, yes, node);
  else lir_jump(l->fn, l->block, yes, NULL, 0);
}

static int lower_and_or_value(Lowering *l, int id, int type) {
  const NodeTable *nt = l->c->nt;
  int left = lower_value(l, nt_ref(nt, id, "left"), type);
  int more = lower_new_block(l), done = lower_new_block(l), join = lir_block(l->fn, &type, 1);
  if (nt_kind(nt, id) == NK_AndNode) lower_branch(l, left, type, more, done, id);
  else lower_branch(l, left, type, done, more, id);
  lir_jump(l->fn, done, join, &left, 1);
  l->block = more;
  int right = lower_value(l, nt_ref(nt, id, "right"), type);
  lir_jump(l->fn, l->block, join, &right, 1);
  l->block = join;
  return lir_block_param(l->fn, join, 0);
}

static void lower_test(Lowering *l, int id, int yes, int no) {
  const NodeTable *nt = l->c->nt;
  if (l->refused) return;
  id = nt_paren_single(nt, id);
  switch (nt_kind(nt, id)) {
    case NK_TrueNode:  lir_jump(l->fn, l->block, yes, NULL, 0); return;
    case NK_FalseNode:
    case NK_NilNode:   lir_jump(l->fn, l->block, no, NULL, 0); return;
    case NK_AndNode:
    case NK_OrNode: {
      int more = lower_new_block(l), is_and = nt_kind(nt, id) == NK_AndNode;
      lower_test(l, nt_ref(nt, id, "left"), is_and ? more : yes, is_and ? no : more);
      l->block = more;
      lower_test(l, nt_ref(nt, id, "right"), yes, no);
      return;
    }
    case NK_CallNode:
      if (cplan_object_test(l->c, id) == COT_NOT) {
        lower_test(l, nt_ref(nt, id, "receiver"), no, yes);
        return;
      }
      break;
    default: break;
  }
  int type = lower_node_type(l, id);
  if (l->refused) return;
  int v = lower_value(l, id, type);
  lower_branch(l, v, type, yes, no, id);
}

/* ---- operators (all classified by Layer 1 CplanScalarOp + bop_arith_lookup) ---- */

static LirBinop lower_binop_of(CplanScalarOp sop) {
  switch (sop) {
    case CSOP_ADD: return LIR_ADD;
    case CSOP_SUB: return LIR_SUB;
    case CSOP_MUL: return LIR_MUL;
    case CSOP_DIV: return LIR_DIV;
    case CSOP_MOD: return LIR_MOD;
    case CSOP_EQ:  return LIR_EQ;
    case CSOP_NE:  return LIR_NE;
    case CSOP_LT:  return LIR_LT;
    case CSOP_LE:  return LIR_LE;
    case CSOP_GT:  return LIR_GT;
    case CSOP_GE:  return LIR_GE;
    default:       return LIR_NBINOPS;
  }
}

static int lower_binary(Lowering *l, CplanScalarOp sop, int a, int atype, int b, int btype, int node) {
  if (l->refused) return -1;
  LirBinop bop = lower_binop_of(sop);
  if (bop == LIR_NBINOPS) return lower_refuse(l, "an operator the steps do not have");
  if (lir_binop_info(bop)->compares) {
    if (lir_is_pointer(atype) || lir_is_pointer(btype) || atype != btype ||
        (atype == LIR_BOOL && bop != LIR_EQ && bop != LIR_NE))
      return lower_refuse(l, "a comparison of two kinds");
    return lir_binop(l->fn, l->block, bop, NULL, a, b, node);
  }
  if (atype > LIR_FLOAT || btype > LIR_FLOAT) return lower_refuse(l, "an operator the steps do not have");
  const char *op_name = cplan_scalar_op_name(sop);
  if (!op_name) return lower_refuse(l, "an operator the steps do not have");
  if (atype != btype) {
    /* Float % Integer is a distinct operation (BARITH_FLOAT_MOD_INT). */
    if (bop_arith_lookup(TY_FLOAT, btype == LIR_INT ? TY_INT : TY_FLOAT, op_name) !=
        bop_arith_lookup(TY_FLOAT, TY_FLOAT, op_name))
      return lower_refuse(l, "an operator the steps do not have");
    if (atype == LIR_INT) a = lir_int_to_float(l->fn, l->block, a, node);
    else b = lir_int_to_float(l->fn, l->block, b, node);
    atype = btype = LIR_FLOAT;
  }
  BopArithOp arith = bop_arith_lookup(atype == LIR_INT ? TY_INT : TY_FLOAT,
                                      btype == LIR_INT ? TY_INT : TY_FLOAT, op_name);
  if (arith == BARITH_NONE) return lower_refuse(l, "an operator the steps do not have");
  return lir_binop(l->fn, l->block, bop, bop_arith_c_fn(arith), a, b, node);
}

static int lower_operator_call(Lowering *l, int id, CplanScalarOp sop) {
  const NodeTable *nt = l->c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  int atype = lower_node_type(l, recv);
  if (l->refused) return -1;
  if (sop == CSOP_NEG) {
    if (argc != 0 || atype > LIR_FLOAT) return lower_refuse(l, "an operator the steps do not have");
    int a = lower_value(l, recv, atype);
    return lir_unop(l->fn, l->block, LIR_NEG, atype == LIR_INT ? "sp_int_neg" : NULL, a, id);
  }
  if (argc != 1) return lower_refuse(l, "an operator the steps do not have");
  int btype = lower_node_type(l, argv[0]);
  if (l->refused) return -1;
  int a = lower_value(l, recv, atype);
  int b = lower_value(l, argv[0], btype);
  return lower_binary(l, sop, a, atype, b, btype, id);
}

/* ---- plain classes and direct calls ---- */

/* Is class `cid` a plain user class represented as `sp_<Class> *` (not a
   module, singleton, value type, struct/data, native class, reopened builtin,
   or builtin subclass)? */
static int lower_plain_user_class(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  int obj_bid = builtin_class_id(core_class_name(CORE_OBJECT));
  for (int k = cid, depth = 0; k >= 0 && k < c->nclasses && depth <= c->nclasses; k = c->classes[k].parent, depth++) {
    const ClassInfo *ci = &c->classes[k];
    if (!ci->name || comp_class_is_module(c, ci) || ci->is_singleton_of || ci->is_value_type ||
        ci->is_struct || ci->is_data || ci->is_native_class || ci->core_slot >= 0 ||
        class_is_builtin_reopen(c, k) || class_is_exc_subclass(c, k) || class_is_exc_reopen(c, k) ||
        io_family_class(c, k) || class_builtin_parent(c, k) != obj_bid ||
        class_builtin_superclass_name(c, k) != NULL)
      return 0;
  }
  return 1;
}

/* Does method `si` have a plain direct-call C signature per Layer 1's
   cplan_callee contract (top-level def or plain user-class instance method)? */
static int lower_callable_plain(Compiler *c, int si, int allow_instance) {
  if (si < 0 || si >= c->nscopes) return 0;
  const Scope *s = &c->scopes[si];
  if (!s->name || s->def_node < 0 || s->body < 0 || s->is_cmethod || s->is_ext_entry) return 0;
  if (s->mixin_guarded || s->guard_behind || s->mixin_conditional || s->super_of || s->alias_of) return 0;
  if (is_initialize_name(s->name) || is_method_missing_method(s->name)) return 0;
  CplanCallee k = cplan_callee(c, si);
  if (!k.plain) return 0;
  if (s->class_id < 0) return !k.abi.takes_self;
  return allow_instance && k.abi.takes_self && k.abi.self_kind == SA_SELF_PTR &&
         lower_plain_user_class(c, s->class_id);
}

/* Lower a direct call to target scope `mi` (with optional leading `self` arg).
   Answers the SSA result value, or -1 for void / refused; sets `*ret`. */
static int lower_direct_call(Lowering *l, int id, int mi, int pass_self, int *ret) {
  Compiler *c = l->c;
  const NodeTable *nt = c->nt;
  Scope *m = &c->scopes[mi];
  if (nt_ref(nt, id, "block") >= 0 || m->yields)
    return lower_refuse(l, "a call with a block");
  if (nt_int(nt, id, "upl_site", 0) != 0)
    return lower_refuse(l, "a call that records an uplevel site");
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (argc != m->nparams ||
      nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING))
    return lower_refuse(l, "arguments that are not one for each parameter");
  int total = argc + (pass_self ? 1 : 0);
  int *types = sp_xcalloc((size_t)total + 1, sizeof *types);
  int *args = sp_xcalloc((size_t)total + 1, sizeof *args);
  int off = 0;
  if (pass_self) {
    types[0] = l->self_type;
    args[0] = lir_load(l->fn, l->block, l->self_local, id);
    off = 1;
  }
  for (int i = 0; i < argc; i++) {
    LocalVar *p = scope_local(m, m->pnames[i]);
    if (!p || p->rbs_box) {
      lower_refuse(l, "a parameter without a plain slot");
      break;
    }
    types[off + i] = lower_type(l, repr_of_slot(c, p));
    if (!l->refused) args[off + i] = lower_value(l, argv[i], types[off + i]);
  }
  ScopeAbi abi = repr_scope_abi(c, mi);
  *ret = abi.ret_void ? LIR_VOID : lower_type(l, abi.ret);
  int v = -1;
  if (!l->refused) {
    int callee = lir_callee(l->fn, mc_method(c, m), *ret, types, total, scope_cannot_collect(c, mi));
    l->callees = sp_xrealloc(l->callees, (size_t)(l->ncallees + 1) * sizeof *l->callees);
    l->callees[l->ncallees++] = mi;
    v = lir_call(l->fn, l->block, callee, args, total, id);
  }
  free(types);
  free(args);
  return v;
}

/* Resolve a bare call or explicit `self.m(...)` call to a direct top-level or
   same-class instance call. Returns 1 if matched (possibly setting l->refused
   if argument/type lowering fails), 0 if not a direct self/top call. */
static int lower_self_or_top_call(Lowering *l, int id, int *out_val, int *out_ret) {
  Compiler *c = l->c;
  const NodeTable *nt = c->nt;
  if (nt_safe_nav(nt, id)) return 0;
  int recv = nt_ref(nt, id, "receiver");
  int is_bare = recv < 0;
  int is_self = recv >= 0 && nt_kind(nt, recv) == NK_SelfNode;
  if (!is_bare && !is_self) return 0;
  *out_val = -1;
  *out_ret = LIR_VOID;

  if (l->self_local >= 0) {
    CallPlan pl = cplan_user(c, id);
    if (pl.delegate) return 0;
    if (pl.dispatch == CP_DIRECT && pl.mi >= 0 && pl.via == UC_INST &&
        cplan_call_unguarded(c, id) && c->scopes[pl.mi].class_id == c->scopes[l->si].class_id &&
        lower_callable_plain(c, pl.mi, 1)) {
      *out_val = lower_direct_call(l, id, pl.mi, 1, out_ret);
      return 1;
    }
  }
  if (is_bare) {
    CplanBareTop top;
    if (cplan_bare_top_def(c, id, -1, c->scopes[l->si].class_id, &top) && !top.run_time &&
        cplan_call_unguarded(c, id) && lower_callable_plain(c, top.mi, 0)) {
      *out_val = lower_direct_call(l, id, top.mi, 0, out_ret);
      return 1;
    }
  }
  return 0;
}

static int lower_call_value(Lowering *l, int id, int type) {
  const NodeTable *nt = l->c->nt;
  if (nt_attr_write(nt, id))
    return lower_refuse(l, "a setter assignment used as a value");
  int recv = nt_ref(nt, id, "receiver");
  int v = -1, ret = LIR_VOID;
  if (lower_self_or_top_call(l, id, &v, &ret)) {
    if (l->refused) return -1;
    if (ret == LIR_VOID) return lower_nil(l, type, id);
    return ret == type ? v : lower_refuse(l, "a value of another type than its reader's");
  }
  if (recv < 0) return lower_refuse(l, "a call that is not of one plain function");

  CplanScalarOp sop = cplan_scalar_operator(l->c, id);
  if (sop != CSOP_NONE) {
    v = lower_operator_call(l, id, sop);
    if (l->refused) return -1;
    return l->fn->value_types[v] == type ? v : lower_refuse(l, "a value of another type than its reader's");
  }
  CplanObjectTest ot = type == LIR_BOOL ? cplan_object_test(l->c, id) : COT_NONE;
  if (ot != COT_NONE) {
    int rtype = lower_node_type(l, recv);
    if (l->refused) return -1;
    v = lower_value(l, recv, rtype);
    if (lir_is_pointer(rtype)) return lir_is_nil(l->fn, l->block, v, id);
    if (rtype == LIR_BOOL && ot == COT_NOT) return lir_unop(l->fn, l->block, LIR_NOT, NULL, v, id);
    return lir_const_bool(l->fn, l->block, 0, id);
  }
  return lower_refuse(l, "a call that is not of one plain function");
}

/* ---- writes (locals, ivars, globals) ---- */

static int lower_op_assign_rhs(Lowering *l, int id, int old, int type) {
  const NodeTable *nt = l->c->nt;
  CplanScalarOp sop = cplan_scalar_operator(l->c, id);
  if (sop == CSOP_NONE || sop > CSOP_MOD || lir_is_pointer(type))
    return lower_refuse(l, "an operator the steps do not have");
  int value = nt_ref(nt, id, "value");
  int vtype = lower_node_type(l, value);
  if (l->refused) return -1;
  int rhs = lower_value(l, value, vtype);
  int v = lower_binary(l, sop, old, type, rhs, vtype, id);
  if (!l->refused && l->fn->value_types[v] != type)
    return lower_refuse(l, "a value of another type than its reader's");
  return v;
}

static int lower_local_write(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  int local = lower_local(l, id);
  if (l->refused) return -1;
  int type = l->fn->locals[local].type, v;
  if (nt_kind(nt, id) == NK_LocalVariableWriteNode) v = lower_value(l, nt_ref(nt, id, "value"), type);
  else v = lower_op_assign_rhs(l, id, lir_load(l->fn, l->block, local, id), type);
  if (!l->refused) lir_store(l->fn, l->block, local, v, id);
  return v;
}

static int lower_ivar_write(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  int type = LIR_NO_TYPE;
  int iv = lower_ivar_desc(l, id, 1, &type);
  if (l->refused) return -1;
  int v;
  if (nt_kind(nt, id) == NK_InstanceVariableWriteNode) {
    int rhs = nt_ref(nt, id, "value"), val = comp_ivar_write_value(nt, id);
    if (val != rhs) {
      lower_effect(l, rhs);
      if (l->refused) return -1;
    }
    v = lower_value(l, val, type);
  } else {
    int old = lir_load_ivar(l->fn, l->block, iv, lir_load(l->fn, l->block, l->self_local, id), id);
    v = lower_op_assign_rhs(l, id, old, type);
  }
  if (!l->refused) lir_store_ivar(l->fn, l->block, iv, lir_load(l->fn, l->block, l->self_local, id), v, id);
  return v;
}

static int lower_gvar_write(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  int type = LIR_NO_TYPE;
  int gv = lower_gvar_desc(l, id, 1, &type);
  if (l->refused) return -1;
  int v;
  if (nt_kind(nt, id) == NK_GlobalVariableWriteNode) v = lower_value(l, nt_ref(nt, id, "value"), type);
  else v = lower_op_assign_rhs(l, id, lir_load_gvar(l->fn, l->block, gv, id), type);
  if (!l->refused) lir_store_gvar(l->fn, l->block, gv, v, id);
  return v;
}

/* ---- jumps and loops ---- */

static void lower_return(Lowering *l, int id) {
  int argc = 0;
  const int *argv = call_args(l->c->nt, id, &argc);
  if (argc > 1 || nt_argv_has(l->c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) {
    lower_refuse(l, "a return of several values");
    return;
  }
  int ret = l->fn->ret;
  if (ret == LIR_VOID) {
    if (argc) lower_effect(l, argv[0]);
    if (!l->refused) lir_return_void(l->fn, l->block, id);
  } else {
    int v = argc ? lower_value(l, argv[0], ret) : lower_nil(l, ret, id);
    if (!l->refused) lir_return(l->fn, l->block, v, id);
  }
}

static void lower_loop_jump(Lowering *l, int id) {
  if (!l->nloops || nt_ref(l->c->nt, id, "arguments") >= 0) {
    lower_refuse(l, "a jump with a value");
    return;
  }
  lir_jump(l->fn, l->block, nt_kind(l->c->nt, id) == NK_BreakNode ? l->leave : l->next, NULL, 0);
}

static void lower_while(Lowering *l, int id) {
  Compiler *c = l->c;
  int body = nt_ref(c->nt, id, "statements"), is_until = nt_kind(c->nt, id) == NK_UntilNode;
  if (nt_loop_post(c->nt, id) || while_polls(c, id, l->nloops) != WHILE_PASSES) {
    lower_refuse(l, "a loop of another form");
    return;
  }
  int polls = while_pass_polls(c, id, l->nloops);
  int sv_leave = l->leave, sv_next = l->next;
  int test = lower_new_block(l), pass = lower_new_block(l), latch = lower_new_block(l), after = lower_new_block(l);
  lir_jump(l->fn, l->block, test, NULL, 0);
  l->leave = after; l->next = latch; l->nloops++;
  l->block = test;
  lower_test(l, nt_ref(c->nt, id, "predicate"), is_until ? after : pass, is_until ? pass : after);
  l->block = pass;
  lower_body_effect(l, body);
  lir_jump(l->fn, l->block, latch, NULL, 0);
  if (polls) lir_poll(l->fn, latch, sig_poll_stmt(), id);
  lir_jump(l->fn, latch, test, NULL, 0);
  l->leave = sv_leave; l->next = sv_next; l->nloops--;
  l->block = after;
}

static int lower_loop_endless(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  int pred = nt_paren_single(nt, nt_ref(nt, id, "predicate"));
  return nt_kind(nt, pred) == (nt_kind(nt, id) == NK_WhileNode ? NK_TrueNode : NK_FalseNode) &&
         vp_first_jump(nt, nt_ref(nt, id, "statements"), VJ_BREAK) < 0;
}

/* ---- AST dispatch ---- */

static int lower_value(Lowering *l, int id, int type) {
  const NodeTable *nt = l->c->nt;
  if (l->refused) return -1;
  int v = -1;
  switch (nt_kind(nt, id)) {
    case NK_ParenthesesNode: return lower_body_value(l, nt_ref(nt, id, "body"), type);
    case NK_StatementsNode:  return lower_body_value(l, id, type);
    case NK_IfNode:
    case NK_UnlessNode:      return lower_if_value(l, id, type);
    case NK_AndNode:
    case NK_OrNode:          return lower_and_or_value(l, id, type);
    case NK_CallNode:        return lower_call_value(l, id, type);
    case NK_NilNode:
      if (nt_int(nt, id, "reset_blk", 0) > 0) return lower_refuse(l, "a spliced block-local reset");
      return lower_nil(l, type, id);
    case NK_ReturnNode: case NK_BreakNode: case NK_NextNode:
      lower_effect(l, id);
      return l->refused ? -1 : lower_no_value(l, type);
    case NK_WhileNode: case NK_UntilNode:
      lower_effect(l, id);
      if (l->refused) return -1;
      return lower_loop_endless(l, id) ? lower_no_value(l, type) : lower_nil(l, type, id);

    case NK_IntegerNode:
      if (nt_str(nt, id, "bigval")) return lower_refuse(l, "an Integer of more than 64 bits");
      v = lir_const_int(l->fn, l->block, nt_int(nt, id, "value", 0), id);
      break;
    case NK_FloatNode: {
      const char *digits = nt_content(nt, id);
      v = lir_const_float(l->fn, l->block, digits ? strtod(digits, NULL) : 0.0, id);
      break;
    }
    case NK_TrueNode:  v = lir_const_bool(l->fn, l->block, 1, id); break;
    case NK_FalseNode: v = lir_const_bool(l->fn, l->block, 0, id); break;
    case NK_StringNode: {
      if (!repr_frozen_literal(l->c, id)) return lower_refuse(l, "a String literal that is made anew");
      int own = lower_type(l, repr_storage(l->c, TY_STRING));
      if (l->refused) return -1;
      const char *bytes = nt_str(nt, id, "content");
      v = lir_const_str(l->fn, l->block, own, bytes ? bytes : "", bytes ? (int)nt_str_len(nt, id, "content") : 0, id);
      break;
    }
    case NK_SelfNode:
      if (l->self_local < 0) return lower_refuse(l, "self outside a plain instance method");
      v = lir_load(l->fn, l->block, l->self_local, id);
      break;
    case NK_LocalVariableReadNode: {
      int local = lower_local(l, id);
      if (l->refused) return -1;
      v = lir_load(l->fn, l->block, local, id);
      break;
    }
    case NK_InstanceVariableReadNode: {
      int itype = LIR_NO_TYPE;
      int iv = lower_ivar_desc(l, id, 0, &itype);
      if (l->refused) return -1;
      int self_val = lir_load(l->fn, l->block, l->self_local, id);
      v = lir_load_ivar(l->fn, l->block, iv, self_val, id);
      break;
    }
    case NK_GlobalVariableReadNode: {
      int gtype = LIR_NO_TYPE;
      int gv = lower_gvar_desc(l, id, 0, &gtype);
      if (l->refused) return -1;
      v = lir_load_gvar(l->fn, l->block, gv, id);
      break;
    }
    case NK_LocalVariableWriteNode:
    case NK_LocalVariableOperatorWriteNode:
      v = lower_local_write(l, id);
      break;
    case NK_InstanceVariableWriteNode:
    case NK_InstanceVariableOperatorWriteNode:
      v = lower_ivar_write(l, id);
      break;
    case NK_GlobalVariableWriteNode:
    case NK_GlobalVariableOperatorWriteNode:
      v = lower_gvar_write(l, id);
      break;
    default:
      return lower_refuse(l, nt_type(nt, id));
  }
  if (l->refused) return -1;
  return l->fn->value_types[v] == type ? v : lower_refuse(l, "a value of another type than its reader's");
}

static void lower_effect(Lowering *l, int id) {
  const NodeTable *nt = l->c->nt;
  if (l->refused) return;
  switch (nt_kind(nt, id)) {
    case NK_ParenthesesNode: lower_body_effect(l, nt_ref(nt, id, "body")); return;
    case NK_StatementsNode:  lower_body_effect(l, id); return;
    case NK_IfNode:
    case NK_UnlessNode:      lower_if_effect(l, id); return;
    case NK_WhileNode:
    case NK_UntilNode:       lower_while(l, id); return;
    case NK_ReturnNode:      lower_return(l, id); lower_left(l); return;
    case NK_BreakNode:
    case NK_NextNode:        lower_loop_jump(l, id); lower_left(l); return;
    case NK_LocalVariableWriteNode:
    case NK_LocalVariableOperatorWriteNode:
      (void)lower_local_write(l, id);
      return;
    case NK_InstanceVariableWriteNode:
    case NK_InstanceVariableOperatorWriteNode:
      (void)lower_ivar_write(l, id);
      return;
    case NK_GlobalVariableWriteNode:
    case NK_GlobalVariableOperatorWriteNode:
      (void)lower_gvar_write(l, id);
      return;
    case NK_NilNode:
      if (nt_int(nt, id, "reset_blk", 0) > 0) lower_refuse(l, "a spliced block-local reset");
      return;
    case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode:
    case NK_LocalVariableReadNode:
      return;
    case NK_SelfNode:
      if (l->self_local >= 0) return;
      lower_refuse(l, "self outside a plain instance method");
      return;
    case NK_AndNode:
    case NK_OrNode: {
      int is_and = nt_kind(nt, id) == NK_AndNode, more = lower_new_block(l), after = lower_new_block(l);
      lower_test(l, nt_ref(nt, id, "left"), is_and ? more : after, is_and ? after : more);
      l->block = more;
      lower_effect(l, nt_ref(nt, id, "right"));
      lir_jump(l->fn, l->block, after, NULL, 0);
      l->block = after;
      return;
    }
    case NK_CallNode: {
      int v = -1, ret = LIR_VOID;
      if (lower_self_or_top_call(l, id, &v, &ret)) return;
      break;
    }
    default: break;
  }
  int type = lower_node_type(l, id);
  if (!l->refused) (void)lower_value(l, id, type);
}

/* ---- method entry and pipeline ---- */

static const char *lower_program_unfit(Compiler *c) {
  if (g_promote_mode) return "a program whose Integers may become Bignums";
  if (g_debug || g_no_root_elision || g_no_root_frame)
    return "a build that keeps every value where a debugger looks";
  if (g_cgp.uses_threads || g_cgp.uses_finalizers)
    return "a program with threads or finalizers";
  if (dedit_on(c)) return "a program with run-time method edits";
  return NULL;
}

static const char *lower_method_unfit(Compiler *c, int si) {
  const Scope *s = &c->scopes[si];
  if (!lower_callable_plain(c, si, 1)) return "a method that is not one plain function";
  if (s->cs_synth) return "a body the compiler made";
  if (sg_refused_msg(c, s->def_node)) return "a method whose singleton receiver is refused";
  if (s->ret_rbs_cont || s->ret_rbs_seeded) return "a value checked at the return";
  if (s->env_host || s->has_env_child) return "a method that shares its locals";
  if (s->upl_id || method_leaves_pp(c, s)) return "a method that records that it runs";
  if (scope_has_begin(c, si) || scope_creates_returning_proc(c, si)) return "a method a jump comes back to";
  return NULL;
}

static const char *lower_method_label(const Compiler *c, const Scope *s, SpName *buf) {
  const char *nm = s->name ? s->name : "<anon>";
  if (s->class_id >= 0 && s->class_id < c->nclasses && c->classes[s->class_id].name)
    return sp_namef(buf, "%s%s%s", c->classes[s->class_id].name, s->is_cmethod ? "." : "#", nm);
  return nm;
}

static LirFunc *lower_method(Lowering *l) {
  Compiler *c = l->c;
  Scope *s = &c->scopes[l->si];
  SpName lbl = {0};
  l->fn = lir_func_new(lower_method_label(c, s, &lbl));
  sp_name_drop(&lbl);
  lir_set_cannot_collect(l->fn, scope_cannot_collect(c, l->si));
  l->locals = sp_xmalloc(((size_t)s->nlocals + 1) * sizeof *l->locals);
  for (int i = 0; i < s->nlocals; i++) l->locals[i] = -1;

  ScopeAbi abi = repr_scope_abi(c, l->si);
  if (s->class_id >= 0) {
    l->self_type = lower_type(l, repr_storage(c, ty_object(s->class_id)));
    if (!l->refused) l->self_local = lir_local(l->fn, l->self_type, "self", 1);
  }
  int ret = abi.ret_void ? LIR_VOID : lower_type(l, abi.ret);
  for (int i = 0; i < s->nparams && !l->refused; i++) {
    LocalVar *p = scope_local(s, s->pnames[i]);
    if (!p || p->rbs_box) lower_refuse(l, "a parameter checked at the call");
    else (void)lower_type(l, repr_of_slot(c, p));
  }
  if (!l->refused) {
    lir_set_ret_type(l->fn, ret);
    l->block = lower_new_block(l);
    if (method_entry_polls(c, l->si)) lir_poll(l->fn, l->block, sig_poll_stmt(), -1);
    if (ret == LIR_VOID) {
      lower_effect(l, s->body);
      if (!l->refused) lir_return_void(l->fn, l->block, -1);
    } else {
      int v = lower_value(l, s->body, ret);
      if (!l->refused) lir_return(l->fn, l->block, v, -1);
    }
  }
  return l->fn;
}

static void lower_texts(Lowering *l, const LirPlan *plan) {
  Compiler *c = l->c;
  for (int b = 0; b < l->fn->nblocks; b++) {
    for (int i = 0; i < l->fn->blocks[b].nsteps; i++) {
      LirStep *step = &l->fn->blocks[b].steps[i];
      if (step->op == LIR_CALL) {
        int cmi = l->callees[step->u.callee];
        nd_callee(c, step->node, cmi, c->scopes[cmi].class_id, 0);
      }
      if (!lir_takes_text(l->fn, step) || (step->op == LIR_CONST_STR && plan->place[step->value] == LIR_UNREAD))
        continue;
      Buf text = {0};
      int has = 0;
      if (step->op == LIR_CONST_STR) {
        has = emit_frozen_literal_handle(c, step->node, &text);
      } else {
        int argc = 0, value = nt_ref(c->nt, step->node, "value");
        const int *argv = value < 0 ? call_args(c->nt, step->node, &argc) : NULL;
        has = emit_int_div_site(c, value >= 0 ? value : step->node,
                                lir_binop_info(step->u.binop)->c_op,
                                value >= 0 ? value : argv[0], &text);
      }
      if (has) lir_set_text(l->fn, step, text.p);
      free(text.p);
    }
  }
}

static void lower_line(void *context, int node, Buf *out) {
  emit_line_directive((Compiler *)context, node, out);
}

static void lower_broken(const Lowering *l, const char *what) {
  fprintf(stderr, "spinel: internal error: the steps of method '%s': %s\n", l->fn->name, what);
  exit(1);
}

/* See codegen_lir_lower.h. */
int lir_emit_method(Compiler *c, Scope *s, int in_root_context, Buf *out) {
  Lowering l = {
    .c = c,
    .si = (int)(s - c->scopes),
    .leave = -1,
    .next = -1,
    .self_local = -1,
    .self_type = LIR_NO_TYPE
  };
  l.refused = lower_program_unfit(c);
  if (!l.refused) l.refused = lower_method_unfit(c, l.si);
  LirFunc *fn = l.refused ? NULL : lower_method(&l);
  LirPlan *plan = NULL;
  if (!l.refused) {
    const char *err = lir_verify_structure(fn);
    if (!err) {
      lir_simplify(fn);
      err = lir_verify(fn);
    }
    if (err) lower_broken(&l, err);
    plan = lir_plan(fn);
    err = lir_check_plan(fn, plan);
    if (err) lower_broken(&l, err);
    if (in_root_context && plan->nframe)
      lower_refuse(&l, "a frame set up by the caller");
    else if (!decide_fn("typed-steps", decide_method_site(c, s), NULL))
      lower_refuse(&l, "a method the decision list leaves out");
  }
  if (g_lir_dump) {
    Buf text = {0};
    SpName lbl = {0};
    if (l.refused) buf_printf(&text, "%s: refused: %s\n", lower_method_label(c, s, &lbl), l.refused);
    else lir_dump(fn, plan, &text);
    sp_name_drop(&lbl);
    fputs(text.p, stderr);
    free(text.p);
  }
  if (!l.refused) {
    lower_texts(&l, plan);
    emit_line_directive(c, s->def_node, out);
    emit_method_signature(c, s, out);
    const char *err = lir_print(fn, plan, lower_line, c, out);
    if (err) lower_broken(&l, err);
  }
  lir_plan_free(plan);
  if (fn) lir_func_free(fn);
  free(l.locals);
  free(l.callees);
  return !l.refused;
}
