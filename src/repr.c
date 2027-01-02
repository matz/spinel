/* repr.c -- a value's C representation, read off the analysis's flags
   (see repr.h). Pure: it reads the types and the flags and changes
   nothing. */

#include <string.h>
#include <limits.h>
#include "repr.h"
#include "value_pos.h"
#include "analyze_internal.h"
#include "codegen_internal.h"
#include "holder.h"
#include "call_plan.h"
#include "builtin_ops.h"

/* Whether class `cid` or a class below it answers nil from its class method
   `nm`, the name of call `call`: one with no value, or an Integer one that
   can be nil. */
static int cmethod_sibling_answers_nil(Compiler *c, int call, int cid, const char *nm) {
  for (int k = 0; k < c->nclasses; k++) {
    if (k != cid && !is_descendant(c, k, cid)) continue;
    int smi = cplan_method_target(c, call, k, nm, CT_CMETHOD, NULL);
    if (smi < 0) continue;
    Scope *ss = &c->scopes[smi];
    if (method_is_void(ss) || ss->ret == TY_NIL || method_ret_is_oint(ss)) return 1;
  }
  return 0;
}

TyKind repr_class_switch_ret(Compiler *c, const CplanClassSwitch *p, int *oint) {
  *oint = 0;
  if (!p->n) return TY_UNKNOWN;
  TyKind ret = c->scopes[p->arms[0].mi].ret;
  int any = 0;
  for (int i = 0; i < p->n; i++) {
    const Scope *s = &c->scopes[p->arms[i].mi];
    if ((TyKind)s->ret != ret) return TY_POLY;
    if (oint_kind(ret) && method_ret_is_oint(s)) any = 1;
  }
  *oint = any;
  return ty_is_nil_void_or_unknown(ret) ? TY_POLY : ret;
}

/* An Object or Kernel method can read @x through boxed self. A mutator
   such as << also applies to Arrays, so require a matching String slot. */
int repr_boxed_ivar_mutation(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") >= 0) return 0;
  const char *method = nt_str(nt, n, "name");
  if (!method || !sp_streq(method, "instance_variable_get")) return 0;
  int parent = comp_recv_parent(c, n);
  const char *name = parent >= 0 ? nt_str(nt, parent, "name") : NULL;
  if (!an_str_changing_name(name) || is_freeze_name(name)) return 0;
  int ac = 0, recv = nt_ref(nt, n, "receiver");
  const int *av = nt_call_args(nt, n, &ac);
  if (ac != 1 || nt_kind(nt, av[0]) != NK_SymbolNode ||
      recv < 0 || repr_as_ty(c, recv) != TY_POLY) return 0;
  const char *ivn = nt_str(nt, av[0], "value");
  if (!ivn) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    HolderRef h;
    if (holder_ivar_named(c, k, ivn, IVS_INST | IVS_CLASS, &h) && h.r.handle) return 1;
  }
  return 0;
}

/* The reader method `nm` resolved on class cid: the ivar it answers, when
   that ivar carries a nil bit (its read is an sp_oint). */
static int reader_ivar_has_nilbit(Compiler *c, int cid, const char *nm) {
  MethodLookup ml = { .def_class = -1 };
  if (cid < 0 || cid >= c->nclasses || !nm || !call_attr_target(c, -1, cid, nm, 0, &ml)) return 0;
  int defc = ml.def_class;
  int k = defc >= 0 ? defc : cid;
  int iv = comp_attr_ivar_index(&c->classes[k], comp_resolve_alias(c, cid, nm));
  return iv >= 0 && ivar_has_nilbit(c, k, iv);
}

/* Call `call` on an object of class `cid` dispatches to `mi` or to a
   subclass's own `nm`: can one of them answer nil -- its answer is an oint,
   or it answers nil itself (`def nop = nil` beside an override answering
   7)? The dispatch switch then holds the oint (g_disp_ro). mi is -1 for an
   attr reader, whose own answer is its field's (reader_ivar_has_nilbit). */
static int dispatch_answers_nil(Compiler *c, int call, int cid, const char *nm, int mi) {
  if (mi >= 0 && method_ret_is_oint(&c->scopes[mi])) return 1;
  int any_nil = mi >= 0 && (ty_is_nil_or_void(c->scopes[mi].ret)), overridden = 0;
  int nd = 0; const int *ds = comp_descendants(c, cid, &nd);
  for (int k = 0; k < nd; k++) {
    MethodLookup ml = { .def_class = -1 };
    int omi = call_target(c, call, ds[k], nm, 0, &ml);
    if (omi < 0 || omi == mi || ml.def_class != ds[k]) continue;
    overridden = 1;
    if (method_ret_is_oint(&c->scopes[omi])) return 1;
    if (ty_is_nil_or_void(c->scopes[omi].ret)) any_nil = 1;
  }
  return overridden && any_nil;
}

Repr repr_array_operand(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  if (nt_kind(c->nt, node) == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, node);
    LocalVar *lv = sc ? scope_local(sc, nt_str(c->nt, node, "name")) : NULL;
    if (lv && lv->type != TY_UNKNOWN && comp_ty_ary_root(c, lv->type) < 0) r = repr_of_slot(c, lv);
  }
  return r;
}

/* Dynamic codegen overlay context read by repr queries. All fields take
   neutral defaults in repr_ctx_plain() so pure static queries never touch
   codegen globals or mutate compiler/codegen state. */
typedef struct {
  int ie_class_id;     /* -1 when plain */
  int ie_nil_ivars;    /* 0 when plain */
  int class_body_id;   /* -1 when plain */
  int sn_skip;         /* -1 when plain */
  int io_skip_node;    /* -1 when plain */
  int pd_skip;         /* -1 when plain */
  const char *arm_cls; /* NULL when plain */
  int root_split;      /* 0 when plain */
} ReprQueryCtx;

static inline ReprQueryCtx repr_ctx_plain(void) {
  return (ReprQueryCtx){ -1, 0, -1, -1, -1, -1, NULL, 0 };
}

static inline ReprQueryCtx repr_ctx_codegen(const Compiler *c) {
  return (ReprQueryCtx){
    .ie_class_id = sp_be_ie_class_id(),
    .ie_nil_ivars = sp_be_ie_nil_ivars(),
    .class_body_id = sp_be_class_body_id(),
    .sn_skip = sp_be_sn_skip(),
    .io_skip_node = c->io_builtin_node,
    .pd_skip = g_arm.builtin_arm ? g_arm.pd_skip : -1,
    .arm_cls = g_arm.arm_cls,
    .root_split = g_arm.root_split,
  };
}

static int repr_cg_ctx_is_plain(const Compiler *c, int node) {
  return sp_be_ie_class_id() < 0 && !sp_be_ie_nil_ivars() && sp_be_class_body_id() < 0 &&
         sp_be_sn_skip() < 0 && comp_node_plain(c, node) && !g_arm.builtin_arm && !g_arm.arm_cls;
}

static Repr repr_of_ctx(const Compiler *c, int node, ReprQueryCtx ctx);
static int repr_cache_eligible(const Compiler *c, int node);
static Repr repr_of_plain_cached(const Compiler *c, int node);
static int node_is_oint_ctx(Compiler *c, int node, ReprQueryCtx ctx);
static int node_has_oint_form_ctx(Compiler *c, int node, ReprQueryCtx ctx) {
  return node >= 0 && (nt_kind(c->nt, node) == NK_NilNode || repr_of_ctx(c, node, ctx).kind == RK_OPT);
}

static int block_tail_is_oint(Compiler *c, const NodeTable *nt, int blk, ReprQueryCtx ctx) {
  int bb = nt_ref(nt, blk, "body");
  int bn = 0; const int *bs = bb >= 0 ? nt_arr(nt, bb, "body", &bn) : NULL;
  return bn > 0 && (node_has_oint_form_ctx(c, bs[bn - 1], ctx) || nt_kind(nt, bs[bn - 1]) == NK_NilNode);
}

/* `o.x ||= v` / `o.x &&= v` optional-scalar form. */
static int node_is_oint_call_op_write(Compiler *c, const NodeTable *nt, int node,
                                      NodeKind k, ReprQueryCtx ctx) {
  int r = nt_ref(nt, node, "receiver");
  const char *nm = nt_str(nt, node, "name");
  TyKind rt = r >= 0 ? comp_ntype(c, r) : TY_UNKNOWN;
  if (r < 0 || !nm || !ty_is_object(rt)) return nullable_int_value(c, node);
  int cid = ty_object_class(rt);
  MethodLookup rml = { .def_class = -1 };
  int rmi = call_target(c, node, cid, nm, 0, &rml);
  if (k == NK_CallAndWriteNode && (rmi >= 0 || rml.kind == ML_ATTR)) {
    int v = nt_ref(nt, node, "value");
    if (v >= 0 && (nt_kind(nt, v) == NK_NilNode || node_has_oint_form_ctx(c, v, ctx))) return 1;
  }
  if (rmi >= 0 && k == NK_CallAndWriteNode && ty_is_nil_or_void(c->scopes[rmi].ret)) return 1;
  if (rmi >= 0) return method_ret_is_oint(&c->scopes[rmi]);
  if (rml.kind == ML_ATTR && k == NK_CallOrWriteNode) {
    int v = nt_ref(nt, node, "value");
    return v >= 0 && (nt_kind(nt, v) == NK_NilNode || node_has_oint_form_ctx(c, v, ctx));
  }
  if (rml.kind == ML_ATTR) return reader_ivar_has_nilbit(c, cid, nm);
  return nullable_int_value(c, node);
}

/* Special CallNode forms decided before normal user-method lookup:
   safe-nav, File::Stat, TrueClass/FalseClass sides, setter assign,
   then/synchronize/File.open, typed `[]=`, tap/itself/+@, Proc#call,
   and instance_eval/trampoline splices. Returns 1 if `*ans` is settled. */
static int node_is_oint_call_special(Compiler *c, const NodeTable *nt, int node, const char *nm,
                                     int r, TyKind rt, int blk, const int *av, int an,
                                     CallPlan *kp, ReprQueryCtx ctx, int *ans) {
  if (file_stat_nil_call(c, node)) { *ans = 1; return 1; }
  { int btm, bfm;
    if (r >= 0 && rt == TY_BOOL && cplan_bool_sides(c, node, &btm, &bfm) &&
        ((btm >= 0 && method_ret_is_oint(&c->scopes[btm])) || (bfm >= 0 && method_ret_is_oint(&c->scopes[bfm]))))
      { *ans = 1; return 1; } }
  if (call_is_setter_assign(nt, node)) {
    int snk = ty_is_object(rt) ? comp_native_answer_class(c, ty_object_class(rt), nm) : -1;
    if (snk >= 0 && comp_native_method_find(c, snk, nm, 1, 0) >= 0) { *ans = 0; return 1; }
    if (av && an >= 1) {
      *ans = nt_kind(nt, av[an - 1]) == NK_NilNode || nullable_int_value(c, av[an - 1]);
      return 1;
    }
  }
  *kp = cplan_user(c, node);
  int kernel = kp->mi < 0 && kp->dispatch == CP_NONE;
  if (kernel && is_then_alias(nm) && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    int bb = nt_ref(nt, blk, "body");
    *ans = block_tail_is_oint(c, nt, blk, ctx) || (bb >= 0 && block_jump_may_be_nil(c, bb, VJ_NEXT));
    return 1;
  }
  if (sp_streq(nm, "synchronize") && r >= 0 && (rt == TY_MUTEX || rt == TY_POLY) &&
      an == 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    *ans = block_tail_is_oint(c, nt, blk, ctx); return 1;
  }
  if (file_open_answer_block(c, node) == blk && blk >= 0) {
    *ans = block_tail_is_oint(c, nt, blk, ctx); return 1;
  }
  if (sp_streq(nm, "[]=") && r >= 0 && an >= 2 && av &&
      (rt == TY_INT_ARRAY || rt == TY_FLOAT_ARRAY || rt == TY_STR_INT_HASH || rt == TY_INT_INT_HASH)) {
    int lv = av[an - 1];
    if (lv < 0) { *ans = 0; return 1; }
    if (nt_kind(nt, lv) == NK_NilNode) { *ans = 1; return 1; }
    ReprKind lk = (ReprKind)repr_of_ctx(c, lv, ctx).kind;
    *ans = lk == RK_BOXED || lk == RK_OPT;
    return 1;
  }
  if (kernel && is_tap_name(nm) && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && r >= 0 && oint_kind(rt)) {
    *ans = node_is_oint_ctx(c, r, ctx); return 1;
  }
  /* (a yield is typed nil where this site's block answers nil) */
  if (kernel && is_self_copy(nm) && an == 0 && blk < 0 && r >= 0 && repr_as_ty(c, r) == TY_NIL) { *ans = 1; return 1; }
  if (kernel && is_self_copy(nm) && an == 0 && blk < 0 && r >= 0 && oint_kind(rt)) {
    *ans = node_is_oint_ctx(c, r, ctx); return 1;
  }
  if (sp_streq(nm, "+@") && an == 0 && r >= 0 && oint_kind(rt)) {
    *ans = node_is_oint_ctx(c, r, ctx); return 1;
  }
  if (is_call_or_yield(nm) && r >= 0 && rt == TY_PROC && cplan_core_method(c, node, CORE_PROC, nm) < 0) {
    *ans = 1; return 1;
  }
  TyKind iert = rt;
  if (r < 0) {
    Scope *ies = comp_scope_of(c, node);
    if (ies && ies->class_id >= 0 && !ies->is_cmethod) iert = ty_object(ies->class_id);
  }
  int ieb = blk >= 0 ? resolve_forwarded_block(c, blk) : -1;
  if (is_instance_eval_family(nm) && ieb >= 0 && r >= 0 &&
      (rt == TY_POLY || (rt != TY_UNKNOWN && !ty_is_object(rt))) && nt_kind(nt, ieb) == NK_BlockNode) {
    int bb = nt_ref(nt, ieb, "body");
    int bn = 0; const int *bs = bb >= 0 ? nt_arr(nt, bb, "body", &bn) : NULL;
    *ans = bn > 0 && oint_kind(comp_ntype(c, bs[bn - 1]));
    return 1;
  }
  if (ieb >= 0 && ty_is_object(iert) && nt_kind(nt, ieb) == NK_BlockNode &&
      (is_instance_eval_family(nm)
         ? call_target(c, node, ty_object_class(iert), nm, 0, NULL) < 0
         : comp_trampoline_kind(c, call_target(c, node, ty_object_class(iert), nm, 0, NULL)) != 0)) {
    int bb = nt_ref(nt, ieb, "body");
    int bn = 0; const int *bs = bb >= 0 ? nt_arr(nt, bb, "body", &bn) : NULL;
    ReprQueryCtx sub = ctx;
    if (r >= 0 && is_instance_eval_family(nm) && sub.ie_nil_ivars != node + 1) sub.ie_nil_ivars = 0;
    *ans = (bn > 0 && node_is_oint_ctx(c, bs[bn - 1], sub)) ||
           (bb >= 0 && (block_jump_may_be_nil(c, bb, VJ_NEXT) || block_jump_may_be_nil(c, bb, VJ_BREAK)));
    return 1;
  }
  return 0;
}

/* Program-defined method/attr/reopen/class-method target resolution for
   CallNode optional-scalar form. Returns 1 if `*ans` is settled. */
static int node_is_oint_call_user(Compiler *c, const NodeTable *nt, int node, const char *nm,
                                  int r, TyKind rt, int reads_field, const CallPlan *kp,
                                  ReprQueryCtx ctx, int *ans) {
  int mi = -1;
  int io_bi = (ctx.io_skip_node == node);
  int src = r < 0 && !io_bi && reads_field ? implicit_self_reader_cid(c, node) : -1;
  if (io_bi) ;
  else if (src >= 0) { *ans = reader_ivar_has_nilbit(c, src, nm) || dispatch_answers_nil(c, node, src, nm, -1); return 1; }
  else if (r < 0) mi = comp_self_call_mi(c, node, nm);
  else if (ty_is_object(rt)) {
    int cid = ty_object_class(rt);
    MethodLookup ml = { .def_class = -1 };
    mi = call_target(c, node, cid, nm, 0, &ml);
    if (reads_field && mi < 0 && ml.kind == ML_ATTR) {
      *ans = reader_ivar_has_nilbit(c, cid, nm) || dispatch_answers_nil(c, node, cid, nm, -1);
      return 1;
    }
    if (mi < 0 && cplan_subclass_dispatch(c, node, cid, nm)) {
      int blk = nt_ref(nt, node, "block");
      *ans = nullable_int_value(c, node) || (blk >= 0 && kp->mi >= 0 && an_dispatch_hands_block_nil(c, node, cid, kp->mi, nm));
      return 1;
    }
  }
  else if (nt_is_const_ref_kind(nt_kind(nt, r))) {
    int rci = const_node_class_index(c, r);
    if (rci >= 0) mi = call_target(c, node, rci, nm, CT_CMETHOD, NULL);
    if (mi < 0) mi = class_reopen_cmethod(c, node, r, nm);
  }
  else if (nt_kind(nt, r) == NK_CallNode && nt_name_is(nt, r, SYM_CLASS) &&
           nt_ref(nt, r, "arguments") < 0) {
    int x = nt_ref(nt, r, "receiver");
    TyKind xt = x >= 0 ? comp_ntype(c, x) : TY_UNKNOWN;
    if (nullable_int_value(c, node)) { *ans = 1; return 1; }
    if (ty_is_object(xt)) {
      CplanClassSwitch p = cplan_class_switch(c, node, x, ty_object_class(xt), nm);
      if (p.n) {
        int any;
        repr_class_switch_ret(c, &p, &any);
        free(p.arms);
        *ans = any;
        return 1;
      }
      free(p.arms);
    }
  }
  else if (rt == TY_CLASS && nullable_int_value(c, node)) { *ans = 1; return 1; }

  if (mi < 0 && !io_bi && r >= 0 && !ty_is_untyped(rt) && !ty_is_object(rt))
    mi = comp_builtin_kind_reopen_mi(c, node, rt, nm);
  if (mi < 0 && !io_bi && r >= 0 && !cplan_builtin_call(c, node) &&
      (rt == TY_TIME || rt == TY_RANGE || rt == TY_EXCEPTION)) {
    int ci = comp_core_class(c, core_of_type(rt));
    if (ci >= 0) mi = call_target(c, node, ci, nm, 0, NULL);
  }
  if (mi < 0 && !io_bi && r >= 0 && !ty_is_object(rt))
    mi = cplan_reopen_target(c, *kp);
  /* (an object whose class's chain has none: the one at the roots, Object's) */
  if (mi < 0 && !io_bi && r >= 0 && ty_is_object(rt) && cplan_root_reopen_call(c, node, kp)) mi = kp->mi;
  if (mi < 0 && !io_bi && r < 0 && self_is_main(c, node)) {
    int em = call_target(c, node, -1, nm, CT_TOP | CT_INCLUDED, NULL);
    if (em >= 0 && c->scopes[em].class_id >= 0 && comp_class_is_module(c, &c->classes[c->scopes[em].class_id]))
      mi = em;
  }
  /* (the class a dispatch to a subclass's override goes by: an object
     receiver's, or an instance method's self's) */
  int dcid = -1, dmi = mi >= 0 ? mi : cplan_plan_root_switch(c, kp, kp->owner_ci) ? kp->mi : -1;
  if (dmi >= 0) {
    if (r >= 0 && ty_is_object(rt)) dcid = ty_object_class(rt);
    else if (r < 0) { Scope *self = comp_scope_of(c, node); if (self && !self->is_cmethod) dcid = self->class_id; }
    if (dcid >= 0 && nt_ref(nt, node, "block") >= 0 && oint_kind(comp_ntype(c, node)) &&
        an_dispatch_hands_block_nil(c, node, dcid, dmi, nm)) { *ans = 1; return 1; }
  }
  if (mi >= 0 && ty_is_untyped(c->scopes[mi].ret)) { *ans = nullable_int_value(c, node); return 1; }
  /* (the call of one initialize is of a C void function, though a subclass's own, never built, answers nil) */
  if (mi >= 0 && kp->dispatch == CP_DIRECT && scope_is_initialize(&c->scopes[mi]) && method_is_void(&c->scopes[mi])) { *ans = 0; return 1; }
  if (mi >= 0 && dcid >= 0 && dispatch_answers_nil(c, node, dcid, nm, mi)) { *ans = 1; return 1; }
  if (r < 0) {
    Scope *self = comp_scope_of(c, node);
    if (self && self->is_cmethod && self->class_id >= 0 && cmethod_sibling_answers_nil(c, node, self->class_id, nm)) {
      *ans = 1; return 1;
    }
  }
  if (mi >= 0) { *ans = method_ret_is_oint(&c->scopes[mi]); return 1; }
  return 0;
}

/* Builtin / container / runtime CallNode rules for optional-scalar form. */
static int node_is_oint_call_builtin(Compiler *c, const NodeTable *nt, int node, const char *nm,
                                     int r, TyKind rt, int blk, const int *av, int an, ReprQueryCtx ctx) {
  if (native_call_ret_plain_num(c, node)) return 0;
  if (sp_streq(nm, "<=>") && an == 1) {
    TyKind at = av ? comp_ntype(c, av[0]) : TY_UNKNOWN;
    if (r >= 0 && !ty_is_untyped(rt) && !ty_is_object(rt) && !oint_kind(rt) &&
        rt != TY_BIGINT && rt != TY_RATIONAL && rt != TY_STRING && rt != TY_SYMBOL && rt != TY_TIME &&
        !ty_is_array(rt)) {
      int oc = comp_core_class(c, CORE_OBJECT);
      int omi = oc >= 0 ? call_target(c, node, oc, nm, 0, NULL) : -1;
      if (omi >= 0) return method_ret_is_oint(&c->scopes[omi]);
    }
    int num_l = rt == TY_INT || rt == TY_FLOAT || rt == TY_BIGINT || rt == TY_RATIONAL;
    int num_r = at == TY_INT || at == TY_FLOAT || at == TY_BIGINT || at == TY_RATIONAL;
    int same = (num_l && num_r && rt != TY_FLOAT && at != TY_FLOAT) ||
               (rt == TY_STRING && at == TY_STRING) || (rt == TY_SYMBOL && at == TY_SYMBOL) ||
               (rt == TY_TIME && at == TY_TIME);
    return same ? nullable_int_value(c, node) : 1;
  }
  if (r >= 0 && ty_is_object(rt) && ((sp_streq(nm, "[]") && an == 1) || (is_dig_name(nm) && an >= 1))) {
    ClassInfo *owner = &c->classes[ty_object_class(rt)];
    if (owner->is_struct || owner->is_data) {
      ClassInfo *top = owner;
      int m = struct_dig_member(c, &owner, av, an, NULL);
      if (m >= 0) return ivar_has_nilbit(c, (int)(owner - c->classes), m);
      owner = top;
      if (is_dig_name(nm) && an == 2 && (m = struct_dig_member(c, &owner, av, 1, NULL)) >= 0 &&
          (owner->ivar_types[m] == TY_INT_ARRAY || owner->ivar_types[m] == TY_FLOAT_ARRAY))
        return 1;
    }
  }
  if ((sp_streq(nm, "instance_variable_get") || sp_streq(nm, "remove_instance_variable")) &&
      an == 1 && av && r >= 0 && ty_is_object(rt)) {
    NodeKind ak = nt_kind(nt, av[0]);
    const char *sn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                   : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (sn) {
      char ivb[300]; snprintf(ivb, sizeof ivb, "%s%s", sn[0] == '@' ? "" : "@", sn);
      int cid = ty_object_class(rt);
      int iv = comp_ivar_index(&c->classes[cid], ivb);
      if (iv >= 0) return ivar_has_nilbit(c, cid, iv);
    }
  }
  if (sp_streq(nm, "instance_variable_set") && an == 2 && r >= 0)
    return av && (nt_kind(nt, av[1]) == NK_NilNode || node_has_oint_form_ctx(c, av[1], ctx));
  if (ctx.sn_skip == node && rt == TY_POLY && an_poly_dispatch_nullable(c, node, nm)) return 1;
  if ((rt == TY_POLY || (r < 0 && !ty_is_object(rt)) ||
       (rt == TY_EXCEPTION && exc_attr_written((Compiler *)c, nm, an))) && ctx.sn_skip != node) {
    if (nullable_int_value_for(c, node, ctx.pd_skip == node ? node : -1)) return 1;
    if (ctx.pd_skip == node && ctx.root_split != node + 1) {
      int omi = cplan_arm_object_target(c, node, ctx.arm_cls);
      if (omi >= 0 && method_ret_is_oint(&c->scopes[omi])) return 1;
    }
  }
  if (r < 0 && (sp_streq(nm, "Integer") || sp_streq(nm, "Float")) && an >= 2 && av &&
      nt_argv_kwh(nt, av, an) >= 0)
    return 1;
  {
    int sgc = -1;
    if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r))) sgc = const_node_class_index(c, r);
    else if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      Scope *ss = comp_scope_of(c, node);
      if (ss && ss->is_cmethod) sgc = ss->class_id;
    }
    if (sgc >= 0 && an == 0 && call_target(c, node, sgc, nm, 0, NULL) < 0) {
      ClassInfo *sgi = &c->classes[sgc];
      const char *rn = comp_resolve_cm_alias_at(c, sgc, nm, NULL);
      if (!rn) rn = nm;
      if (comp_is_sg_reader(sgi, rn) && comp_is_sg_civ(sgi, rn)) {
        int iv = comp_ivar_index(sgi, ivar_name_of(rn));
        return iv >= 0 && civ_is_oint(c, sgc, iv);
      }
    }
  }
  if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) &&
      !oint_kind(rt) && rt != TY_COMPLEX && rt != TY_RATIONAL && rt != TY_BIGINT &&
      !ty_is_array(rt) && !ty_is_hash(rt) && rt != TY_RANGE && rt != TY_STRING &&
      !(ty_is_obj_array(rt) && an == 1 && (sp_streq(nm, "index") || sp_streq(nm, "find_index"))) &&
      !(rt == TY_STR_RANGE && an == 1 && blk < 0 && sp_streq(nm, "find_index")) &&
      !sp_streq(nm, "world_readable?") && !sp_streq(nm, "world_writable?"))
    return 0;
  if ((sp_streq(nm, "bsearch") || sp_streq(nm, "bsearch_index")) && blk >= 0) return 1;
  if ((sp_streq(nm, "nonzero?") && oint_kind(rt)) ||
      (sp_streq(nm, "infinite?") && (rt == TY_FLOAT || rt == TY_INT || rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_BIGINT)))
    return 1;
  if (r >= 0 && rt == TY_METHOD && is_method_invoke(nm)) {
    int mn = method_recv_node(c, r);
    int target = mn >= 0 ? method_obj_target_mi(c, mn) : -1;
    return target >= 0 && method_ret_is_oint(&c->scopes[target]);
  }
  if (r >= 0 && is_bind_call(nm)) {
    CallPlan bp = cplan_method_call(c, node);
    if (bp.method_call && bp.dispatch != CP_SWITCH && bp.mi >= 0) return method_ret_is_oint(&c->scopes[bp.mi]);
  }
  if (rt == TY_STRING && an >= 1 && (sp_streq(nm, "index") || sp_streq(nm, "rindex") ||
                                     sp_streq(nm, "byteindex") || sp_streq(nm, "byterindex"))) return 1;
  if (sp_streq(nm, "getbyte") && r >= 0 && !oint_kind(rt)) return 1;
  if (sp_streq(nm, "exitstatus") || sp_streq(nm, "termsig") || sp_streq(nm, "stopsig") ||
      sp_streq(nm, "world_readable?") || sp_streq(nm, "world_writable?")) return 1;
  if (sp_streq(nm, "pid") && an == 0 && r >= 0 && rt == TY_POLY) return 1;
  if (r >= 0 && ty_is_array(rt) &&
      (sp_streq(nm, "index") || sp_streq(nm, "rindex") || sp_streq(nm, "find_index") ||
       sp_streq(nm, "delete_at") || sp_streq(nm, "delete") ||
       ((sp_streq(nm, "pop") || sp_streq(nm, "shift")) && an == 0))) return 1;
  if (r >= 0 && ty_is_hash(rt) && (sp_streq(nm, "delete") || sp_streq(nm, "find_index"))) return 1;
  if (r >= 0 && ty_is_obj_array(rt) && (sp_streq(nm, "index") || sp_streq(nm, "find_index")) && an == 1) return 1;
  if (r >= 0 && an_matchdata_opt_int(c, node, rt, nm, an)) return 1;
  if (is_range_bound_reader(nm) && r >= 0 && (rt == TY_RANGE || rt == TY_FLOAT_RANGE)) return 1;
  if (r >= 0 && ty_is_num_array(rt)) {
    if (an == 0 && blk < 0 && (sp_streq(nm, "first") || sp_streq(nm, "last") || sp_streq(nm, "sample"))) return 1;
    if (an == 0 && blk < 0 && is_minmax_query(nm))
      return !array_literal_filled(nt, r) || nullable_int_value(c, node);
    if ((sp_streq(nm, "slice!") && an == 1) || sp_streq(nm, "find_index")) return 1;
    if (blk >= 0 && an == 0 && (is_reduce_alias(nm) || sp_streq(nm, "min") || sp_streq(nm, "max"))) return 1;
    if (an == 1 && blk < 0 && sp_streq(nm, "sum") && av &&
        oint_kind(comp_ntype(c, av[0])) && nullable_int_value(c, av[0])) return 1;
  }
  if (r >= 0 && (rt == TY_RANGE || rt == TY_FLOAT_RANGE) && an == 0 && blk < 0 &&
      (sp_streq(nm, "min") || sp_streq(nm, "max"))) return 1;
  if (r >= 0 && rt == TY_STR_RANGE &&
      ((an == 1 && blk < 0 && sp_streq(nm, "find_index")) || (an == 0 && sp_streq(nm, "size")))) return 1;
  if (r >= 0 && sp_streq(nm, "unpack1")) return 1;
  if (r >= 0 && rt == TY_ENUMERATOR && (sp_streq(nm, "find_index") || sp_streq(nm, "index"))) return 1;
  if (r >= 0 && ty_is_hash(rt) && sp_streq(nm, "dig") && an >= 1) return 1;
  if (r >= 0 && (ty_is_array(rt) || ty_is_hash(rt)) && sp_streq(nm, "fetch") && an == 2 && av &&
      (nt_kind(nt, av[1]) == NK_NilNode || node_is_oint_ctx(c, av[1], ctx))) return 1;
  if (r >= 0 && sp_streq(nm, "sum") && comp_safe_nav(c, node) && ctx.sn_skip == node && ty_is_num_array(rt)) return 0;
  if (r >= 0 && sp_streq(nm, "sum") && blk < 0 && (rt == TY_RANGE || rt == TY_FLOAT_RANGE)) {
    if (!(av && an == 1 && nullable_int_value(c, av[0]))) return 0;
  }
  if (r >= 0 && (ty_is_array(rt) || ty_is_hash(rt) || rt == TY_RANGE) &&
      (sp_streq(nm, "[]") || (sp_streq(nm, "slice") && an == 1) || sp_streq(nm, "at") ||
       sp_streq(nm, "fetch") || sp_streq(nm, "dig") ||
       sp_streq(nm, "first") || sp_streq(nm, "last") || sp_streq(nm, "min") || sp_streq(nm, "max") ||
       sp_streq(nm, "sum") || sp_streq(nm, "sample") || sp_streq(nm, "find_index") ||
       is_find_alias(nm) || is_reduce_alias(nm)))
    return nullable_int_value(c, node);
  return 0;
}

static int node_is_oint_ctx(Compiler *c, int node, ReprQueryCtx ctx) {
  const NodeTable *nt = c->nt;
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NilNode) return 1;
  TyKind t = comp_ntype(c, node);
  if (!oint_kind(t)) return 0;
  switch (k) {
  case NK_LocalVariableReadNode: {
    const char *ln = nt_str(nt, node, "name");
    Scope *s = ln ? comp_scope_of(c, node) : NULL;
    LocalVar *lv = s ? scope_local(s, ln) : NULL;
    return lv && slot_is_oint(lv) && nullable_int_value(c, node);
  }
  case NK_InstanceVariableReadNode: {
    int iec = ie_class_of(c, node);
    if (ctx.ie_nil_ivars && iec < 0) return 1;
    Scope *ics = comp_scope_of(c, node);
    if (iec < 0 && ics && ics->class_id < 0 && !ics->is_cmethod) iec = ctx.ie_class_id;
    int icid, iiv;
    if (iec >= 0 && !ivar_node_slot(c, node, &icid, &iiv)) return 1;
    return nullable_int_value(c, node);
  }
  case NK_ClassVariableReadNode:
  case NK_GlobalVariableReadNode:
  case NK_IndexOrWriteNode:
  case NK_IndexAndWriteNode:
    return nullable_int_value(c, node);
  case NK_LocalVariableAndWriteNode: {
    const char *ln = nt_str(nt, node, "name");
    Scope *s = ln ? comp_scope_of(c, node) : NULL;
    LocalVar *lv = s ? scope_local(s, ln) : NULL;
    return lv && slot_is_oint(lv);
  }
  case NK_InstanceVariableWriteNode: {
    int wcid, wiv, v = comp_ivar_write_value(nt, node);
    if (!ivar_read_slot_is_oint(c, node)) {
      HolderRef h;
      return t == TY_INT && holder_of_node_in(c, node, ctx.class_body_id, &h) &&
             (h.r.as_ty == TY_BIGINT || h.r.as_ty == TY_POLY) && node_has_oint_form_ctx(c, v, ctx);
    }
    if (ivar_node_slot(c, node, &wcid, &wiv) == 1 && v >= 0 && nt_kind(nt, v) != NK_NilNode &&
        !ivar_value_carries_nil(c, c->classes[wcid].ivar_types[wiv], v)) return 0;
    return 1;
  }
  case NK_GlobalVariableWriteNode:
  case NK_GlobalVariableOrWriteNode:
  case NK_GlobalVariableAndWriteNode:
  case NK_GlobalVariableOperatorWriteNode: {
    const char *gn = nt_str(nt, node, "name");
    const char *grn = gn && gn[0] == '$' ? comp_resolve_gvar(c, gn + 1) : gn;
    LocalVar *g = grn ? comp_gvar(c, grn) : NULL;
    return g && gvar_is_oint(c, g);
  }
  case NK_ClassVariableWriteNode:
  case NK_ClassVariableOrWriteNode:
  case NK_ClassVariableAndWriteNode:
  case NK_ClassVariableOperatorWriteNode: {
    HolderRef h;
    return holder_of_node_in(c, node, ctx.class_body_id, &h) && cvar_is_oint(c, h.cid, h.idx);
  }
  case NK_ParenthesesNode: {
    int u = nt_paren_single(c->nt, node);
    return u != node && u >= 0 ? node_is_oint_ctx(c, u, ctx) : nullable_int_value(c, node);
  }
  case NK_CallOrWriteNode:
  case NK_CallAndWriteNode:
    return node_is_oint_call_op_write(c, nt, node, k, ctx);
  case NK_CallNode: {
    if (comp_safe_nav(c, node) && ctx.sn_skip != node) {
      if (sn_guard_pending(c, node)) return 1;
      /* a yield is typed nil where this site's block answers nil: the call is
         nil there with no guard, in the form the other sites' answers take */
      int sr = nt_ref(nt, node, "receiver");
      if (sr >= 0 && repr_as_ty(c, sr) == TY_NIL) return 1;
    }
    const char *nm = view_call_name(c, node);
    if (!nm) return 0;
    int blk = nt_ref(nt, node, "block");
    int r = nt_ref(nt, node, "receiver");
    TyKind rt = r >= 0 ? comp_ntype(c, r) : TY_UNKNOWN;
    int an = 0;
    const int *av = nt_call_args(nt, node, &an);
    CallPlan kp = {0};
    int ans = 0;
    if (node_is_oint_call_special(c, nt, node, nm, r, rt, blk, av, an, &kp, ctx, &ans)) return ans;
    TyKind ak = TY_UNKNOWN;
    if (r >= 0 && comp_arysub_call(c, node, rt, &ak) && (ty_is_array(ak) || ty_is_hash(ak) || ak == TY_STRING))
      rt = ak;
    int reads_field = an == 0 || nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_FORWARDING);
    if (node_is_oint_call_user(c, nt, node, nm, r, rt, reads_field, &kp, ctx, &ans)) return ans;
    return node_is_oint_call_builtin(c, nt, node, nm, r, rt, blk, av, an, ctx);
  }
  default:
    return nullable_int_value(c, node);
  }
}

/* the kind a value of type t is held in, before any flag refines it */
static ReprKind repr_kind_of_type(const Compiler *c, TyKind t) {
  switch (t) {
  case TY_UNKNOWN: case TY_VOID:
    return RK_NONE;
  case TY_INT: case TY_FLOAT: case TY_BOOL: case TY_SYMBOL: case TY_NIL:
    return RK_SCALAR;
  case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME:
  case TY_TMS: case TY_COMPLEX: case TY_RATIONAL: case TY_CLASS:
    return RK_STRUCT;
  case TY_POLY:
    return RK_BOXED;
  default:
    break;
  }
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    if (cid >= 0 && cid < c->nclasses && c->classes[cid].is_value_type) return RK_VOBJ;
  }
  return RK_PTR;
}

/* Is the node recv held boxed (repr_of(recv).kind == RK_BOXED)? Only a
   Poly-typed node is, or a local read whose slot settled poly
   (RS_SLOT_POLY); any other node answers no without repr_of's walk, which
   asks the node's own receiver in turn, so asking it of every link of a
   chain (`s << a << b << ...`) re-walked the chain below each link. */
static int repr_recv_boxed(const Compiler *c, int recv) {
  if (comp_ntype(c, recv) != TY_POLY && nt_kind(c->nt, recv) != NK_LocalVariableReadNode) return 0;
  return repr_of(c, recv).kind == RK_BOXED;
}

/* The layout of a value stored as t that its type names and its kind does
   not: every Array and Hash is a pointer, and which container it points to
   -- what an Array holds its elements as (ty_array_elem), what a Hash
   holds its keys and its values as (its variant's row: ty_hash_key,
   ty_hash_val) -- decides the helpers a call on it takes and the C type
   they name; an Integer is an sp_int scalar, and one held big an
   sp_Bigint * pointer, which takes the Bignum helpers. Every Range is a
   by-value struct, and which one -- an sp_Range of Integer bounds, an
   sp_FloatRange of Float ones, an sp_StrRange of Strings -- decides the
   same. A value with no type at all is RK_NONE, as a void one is; untyped
   tells them apart. */
static void repr_layout(Repr *r, TyKind t) {
  /* (a String Array of handles holds each String as its handle) */
  r->elem = ty_is_array(t) || ty_is_obj_array(t) ? ty_array_elem(t) : TY_UNKNOWN;
  r->key = ty_hash_key(t);
  r->val = ty_hash_val(t);
  r->range = t == TY_RANGE ? TY_INT : t == TY_FLOAT_RANGE ? TY_FLOAT
           : t == TY_STR_RANGE ? TY_STRING : TY_UNKNOWN;
  r->big = t == TY_BIGINT;
  r->untyped = t == TY_UNKNOWN;
}

/* What a local's slot says about where its value lives and what it holds,
   beside its type: its cell, a String kept volatile across a setjmp, a box
   proven to hold only a PolyArray or nil. A read of the local says the
   same. */
static void repr_slot_storage(Repr *r, const LocalVar *lv) {
  r->cell = (unsigned char)(lv->is_cell ? RC_HEAP : RC_NONE);
}

/* An Array the analysis saw a nil stored into: an Integer or Float one's
   mark (`marked`, nullable_int_elem), a pointer one's the nil fact's
   (`pmarked`, obj_elem_may_nil: a nil stored, or a gap left). */
static int repr_elem_nil(TyKind elem, int marked, int pmarked) {
  if (ty_is_int_or_float(elem)) return marked != 0;
  return nil_fact_tracked(elem) && pmarked;
}

/* Numeric marks live on the family owner. Pointer facts belong to the
   actual slot. The storage dump excludes marks reached only through aliases. */
static int repr_ivar_elem_nil(const Compiler *c, int cid, int iv, TyKind elem, int marks) {
  const ClassInfo *ci = &c->classes[cid];
  int marked = 0;
  if (ty_is_int_or_float(elem)) {
    ClassInfo *owner = NULL;
    int slot = nullable_elem_ivar_in(c, cid, ci->ivars[iv], &owner);
    if (slot >= 0 && owner->ivar_nullable_int_elem) marked = owner->ivar_nullable_int_elem[slot] & marks;
  }
  return repr_elem_nil(elem, marked, iv < ci->n_ivar_obj_may_nil && ci->ivar_elem_may_nil &&
                       ci->ivar_elem_may_nil[iv]);
}

int repr_ivar_elem_nil_reach(const Compiler *c, int cid, int iv) {
  TyKind t = c->classes[cid].ivar_types[iv];
  return ty_is_array(t) && repr_ivar_elem_nil(c, cid, iv, ty_array_elem(t), NIE_MARKED | NIE_REACH);
}

int repr_hash_is(Repr r, TyKind key, TyKind val) {
  return r.key != TY_UNKNOWN && r.key == key && r.val == val;
}

/* Two facts of a stored type that depend on its class, found together so the
   class's parent walk (class_is_exc_subclass) runs once. *exc: the type is
   the builtin Exception or a user object of a class below an exception, an
   object laid out as sp_Exception (Repr.exc). The return value: an object
   whose class some other class inherits from, so its static type is only the
   base and its box reads the class from the object (Repr.dyn_cls). */
static int repr_class_facts(const Compiler *c, TyKind t, int *exc) {
  *exc = t == TY_EXCEPTION;
  if (!ty_is_object(t)) return 0;
  int cid = ty_object_class(t);
  if (cid < 0 || cid >= c->nclasses) return 0;
  *exc = class_is_exc_subclass((Compiler *)c, cid);
  /* an exception's object starts with its class name, not a class id, so
     it is boxed with the static id (emit_boxed) */
  if (c->classes[cid].is_value_type || *exc) return 0;
  /* an Array subclass instance is boxed as its Array (arysub_box_id) */
  if (c->classes[cid].ary_root > 0) return 0;
  /* (once the analysis is done, from a table of the classes some class
     inherits from: asked of every stored value, the scan of every class
     grew with the square of the program) */
  if (g_scopes_settled) {
    Compiler *mc = (Compiler *)c;
    unsigned shape = comp_class_shape_gen();
    if (mc->class_inherited_n != c->nclasses || mc->class_inherited_shape != shape) {
      free(mc->class_inherited);
      mc->class_inherited_n = c->nclasses;
      mc->class_inherited_shape = shape;
      mc->class_inherited = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
      for (int k = 0; k < c->nclasses; k++) {
        int p = c->classes[k].parent;
        if (p >= 0 && p < c->nclasses && p != k) mc->class_inherited[p] = 1;
      }
    }
    return mc->class_inherited[cid];
  }
  for (int k = 0; k < c->nclasses; k++)
    if (k != cid && c->classes[k].parent == cid) return 1;
  return 0;
}

int repr_dyn_cls(const Compiler *c, TyKind t) {
  int exc;
  return repr_class_facts(c, t, &exc);
}

/* sets Repr.dyn_cls and Repr.exc for a value stored as type t */
static void repr_set_class_facts(const Compiler *c, Repr *r, TyKind t) {
  int exc;
  r->dyn_cls = repr_class_facts(c, t, &exc);
  r->exc = exc;
}

Repr repr_rendered(const Compiler *c, TyKind type, int handle) {
  Repr r = { .ty = type, .as_ty = type, .narrowed = TY_UNKNOWN };
  repr_layout(&r, type);
  r.handle = type == TY_STRING && handle;
  r.kind = (unsigned char)repr_kind_of_type(c, type);
  repr_set_class_facts(c, &r, type);
  return r;
}

/* The slot a leaf read names, when that slot is an oint: the local, the
   instance ivar with a nil bit, the oint static. */
static int repr_leaf_slot_is_opt_ctx(Compiler *c, int node, ReprQueryCtx ctx) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, node, "name");
    Scope *s = ln ? comp_scope_of(c, node) : NULL;
    return slot_is_oint(s ? scope_local(s, ln) : NULL);
  }
  if (k == NK_InstanceVariableReadNode) return ivar_read_slot_is_oint(c, node);
  if (k == NK_ClassVariableReadNode) {
    HolderRef h;
    return holder_of_node_in(c, node, ctx.class_body_id, &h) && cvar_is_oint(c, h.cid, h.idx);
  }
  if (k == NK_GlobalVariableReadNode) {
    const char *gn = nt_str(nt, node, "name");
    const char *rn = gn ? comp_resolve_gvar(c, gn + 1) : NULL;
    return gvar_is_oint(c, rn ? comp_gvar(c, rn) : NULL);
  }
  return 0;
}

/* An Integer or Float node whose box has to test for nil, as emit_boxed
   decides it: the node has an oint form (node_has_oint_form), the value
   carrying its nil beside it.
   The analysis re-derives a receiver's type (infer_type) to answer, so the
   question is asked as a pure read (an_pure_read_begin): nothing derived is
   recorded, and asking changes nothing codegen reads next.
   Read the producer and slot facts directly here: the public form query
   reads Repr, so calling it would ask this same question again. */

static int repr_nil_scalar_form_ctx(const Compiler *c, int node, TyKind t, ReprQueryCtx ctx, int *producer) {
  Compiler *mc = (Compiler *)c;
  int r = 0;
  an_pure_read_begin();
  if (node >= 0 && (ty_is_int_or_float(t))) {
    int p = node_is_oint_ctx(mc, node, ctx);
    if (producer) *producer = p;
    r = p || repr_leaf_slot_is_opt_ctx(mc, node, ctx);
  }
  an_pure_read_end();
  return r;
}

int repr_nil_scalar(const Compiler *c, int node, TyKind t) {
  return repr_nil_scalar_form_ctx(c, node, t, repr_ctx_codegen(c), NULL);
}

TyKind repr_opt_kind(const Compiler *c, int node) {
  Repr r = repr_of(c, node);
  return r.kind == RK_OPT ? r.as_ty : TY_UNKNOWN;
}

ArrayPushPlan repr_array_push(TyKind array, Repr value) {
  TyKind t = value.as_ty, elem = ty_array_elem(array);
  ArrayPushInput how;
  if (array == TY_POLY_ARRAY) how = AP_BOX;
  else if (value.kind == RK_BOXED || ty_is_array(t) || ty_is_obj_array(t) ||
           ty_is_hash(t) || ty_is_object(t)) how = AP_CHECK;
  else if (value.untyped || t == TY_UNKNOWN) how = AP_UNRESOLVED;
  else if (ty_is_int_or_float(elem) && (ty_is_nil_or_void(t) || value.kind == RK_OPT)) how = AP_OPTIONAL;
  else how = AP_HOLD;
  return (ArrayPushPlan){ array, elem, how };
}

int repr_has_opt(const Compiler *c, int node) {
  return node >= 0 && (nt_kind(c->nt, node) == NK_NilNode || repr_opt_kind(c, node) != TY_UNKNOWN);
}

int repr_has_nil_sentinel(const Compiler *c, int node, TyKind t) {
  return ty_is_int_or_float(t) ? repr_has_opt(c, node) : t == TY_SYMBOL && repr_of(c, node).may_nil;
}

int repr_opt_producer(const Compiler *c, int node) {
  if (node < 0) return 0;
  if (nt_kind(c->nt, node) == NK_NilNode) return 1;
  if (!ty_is_int_or_float(comp_ntype(c, node))) return 0;
  return (int)repr_of(c, node).opt_producer;
}

/* See repr_write_share in repr.h. */
int repr_write_share(const Compiler *c, int node) {
  if (node < 0) return 0;
  Compiler *mc = (Compiler *)c;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  uint32_t tk = nt_kind_traits(k);
  if (nt_is_lvar_only_write_kind(k) || ((tk & NTK_IVAR) && (tk & (NTK_PLAIN_W | NTK_LOGICAL_W)))) {
    HolderRef h;
    return holder_of_node(c, node, &h) && h.r.handle;
  }
  if ((tk & (NTK_GVAR | NTK_CVAR)) && (tk & (NTK_PLAIN_W | NTK_LOGICAL_W)))
    return repr_static_share(c, node);
  /* an attribute assignment (`obj.x = v`): its value is v, the handle an
     attr writer stored in its field, an explicit writer was handed or a
     native binding keeps */
  if (k == NK_CallNode) {
    HolderRef h;
    return attr_assign_slot(mc, node, &h) ? h.r.handle
                                          : user_assign_handle(mc, node) || native_assign_keeps(mc, node) != NULL;
  }
  /* an attribute's `obj.x ||= v` or `obj.x &&= v` through its field: the
     value is what the field holds after it, as an ivar's `||=` is its
     slot's */
  if (k == NK_CallOrWriteNode || k == NK_CallAndWriteNode) {
    HolderRef h;
    return attr_orw_slot(mc, node, &h) && h.r.handle;
  }
  return 0;
}

const char *repr_native_string_symbol(const NativeMethod *m) {
  return m && m->kind == 0 && m->nargs == 0 && !m->rest && (m->share & NSH_ANSWERS)
         ? m->share_csym : NULL;
}

const NativeMethod *repr_native_string_reader(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0) return NULL;
  NodeKind kind = nt_kind(nt, node);
  if (kind != NK_CallNode && kind != NK_SuperNode) return NULL;
  int argc = 0;
  call_args(nt, node, &argc);
  if (argc != 0) return NULL;
  int nm = -1;
  /* (a super's: the binding the plan's arm runs, BSUP_NATIVE) */
  if (kind == NK_SuperNode) nm = cplan_super_native(c, node);
  else {
    int recv = nt_ref(nt, node, "receiver");
    TyKind rt = recv >= 0 ? comp_ntype(c, recv) : TY_UNKNOWN;
    if (!ty_is_object(rt)) return NULL;
    const char *name = nt_str(nt, node, "name");
    int cid = comp_native_answer_class(c, ty_object_class(rt), name);
    if (cid >= 0 && name) nm = comp_native_method_find(c, cid, name, argc, 0);
  }
  const NativeMethod *m = nm >= 0 ? &c->native_methods[nm] : NULL;
  return repr_native_string_symbol(m) ? m : NULL;
}

/* A selected native arm publishes the binding's existing String handle. */
const NativeMethod *repr_native_arm_handle(Compiler *c, int v, int k) {
  const NodeTable *nt = c->nt;
  int recv = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
  if (recv < 0 ||
      nt_ref(nt, v, "arguments") >= 0 || nt_ref(nt, v, "block") >= 0)
    return NULL;
  const char *name = nt_str(nt, v, "name");
  int cid = comp_native_binding_class(c, k, name);
  int nm = cid >= 0 ? comp_native_method_find(c, cid, name, 0, 0) : -1;
  const NativeMethod *m = nm >= 0 ? &c->native_methods[nm] : NULL;
  return repr_native_string_symbol(m) ? m : NULL;
}
/* Is v a boxed receiver's call whose arm, for each class the receiver can
   hold, is such a native binding (`o.string` where o holds a StringIO or a
   class without the method, which raises)? */
static int repr_boxed_native_handle(Compiler *c, int v) {
  int recv = nt_ref(c->nt, v, "receiver");
  const char *nm = nt_str(c->nt, v, "name");
  /* The binding belongs to a class arm. A builtin default reached
     beside it (MatchData#string beside StringIO#string) has its own ABI. */
  if (view_builtin_arm_call(v) || recv < 0 || !nm || !repr_recv_boxed(c, recv)) return 0;
  const PolyPlan p = cplan_poly_arms(c, v);
  int nk = 0, any = 0;
  const int *ks = poly_recv_classes(c, v, &nk);
  if (p.n <= 0 || !ks || nk <= 0) return 0;
  for (int j = 0; j < nk; j++) {
    int arm = -1;
    for (int i = 0; i < p.n && arm < 0; i++)
      if (p.arm[i].key == ks[j]) arm = i;
    /* (a class with no arm and no method_missing raises NoMethodError,
       which answers no String) */
    if (arm < 0) {
      if (ks[j] < 0 || ks[j] >= c->nclasses || call_target(c, v, ks[j], METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0 ||
          call_answers(c, -1, ks[j], nm, 0, NULL))
        return 0;
      continue;
    }
    if (p.arm[arm].kind != PA_NATIVE || !repr_native_arm_handle(c, v, ks[j])) return 0;
    any = 1;
  }
  return any;
}

/* `super(v)` in a method of a subclass of a native class
   whose object keeps a String, reaching the class's binding of the name
   that keeps the String it is handed (`native_share "string=" ...
   "keeps"`), where the instance's own String is shared (#9258): the
   binding's handle form answers the handle it kept. The binding, or NULL. */
const NativeMethod *repr_super_native_keeps(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_SuperNode) return NULL;
  int argc = 0;
  (void)call_args(nt, n, &argc);
  if (argc != 1 || nt_ref(nt, n, "block") >= 0) return NULL;
  /* (the binding the plan's arm runs, BSUP_NATIVE) */
  int nm = cplan_super_native(c, n);
  Scope *ms = comp_scope_of(c, n);
  if (nm < 0 || !c->classes[c->classes[ms->class_id].nsub_root - 1].native_share_keeps) return NULL;
  const NativeMethod *m = &c->native_methods[nm];
  if (m->kind != 0 || !(m->share & NSH_KEEPS) || !m->share_csym || m->rest || m->nargs != 1) return NULL;
  return m;
}

/* repr.h: does method mi answer no value -- every path of its body ends in
   a raise (a receiverless raise or fail the program does not redefine), with
   no `return` leaving it? A base class's NotImplementedError stub, which a
   subclass overrides: its type is the family's, so its return type says
   nothing of it. */
static int repr_leaf_not_raise(const VpLeaf *lf, void *ud) {
  Compiler *c = ud;
  if (lf->kind != VPK_EXPR) return 1;
  int n = lf->node;
  return !cplan_kernel_raise(c, n, ie_class_of(c, n), -1);
}
int scope_always_raises(Compiler *c, int mi) {
  const Scope *s = mi > 0 && mi < c->nscopes ? &c->scopes[mi] : NULL;
  if (!s || s->body < 0) return 0;
  for (int r = comp_ret_first(c, mi); r >= 0; r = comp_ret_next(c, r))
    if (nt_kind(c->nt, r) == NK_ReturnNode && comp_scope_of(c, r) == s) return 0;
  return !for_each_value_position(c->nt, s->body, VPS_ALL, repr_leaf_not_raise, c);
}

/* The ENV fallback can hand the caller an existing String. */
static int repr_env_string_handle(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, v, "receiver");
  if (!env_value_recv(c, recv, comp_ntype(c, recv))) return 0;
  const char *name = nt_str(nt, v, "name");
  if (!is_fetch_name(name) && !is_delete_name(name)) return 0;
  if (nt_ref(nt, v, "block") >= 0) {
    int tail = env_delete_block_value(c, v);
    return tail >= 0 && ty_is_string(repr_as_ty(c, tail));
  }
  int argc = 0; const int *argv = call_args(nt, v, &argc);
  return argc == 2 && repr_is_strbuf(repr_of(c, argv[1]));
}

/* A once-only iterator whose builtin answer is its String receiver has
   the receiver handle it held for the block. A break can give it another
   answer. */
int repr_string_iterator_handle(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) != NK_CallNode || call_plain_argc(c, node) != 0)
    return 0;
  int recv = nt_ref(nt, node, "receiver"), block = nt_ref(nt, node, "block");
  if (recv < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  TyKind rt = comp_ntype(c, recv);
  if (!ty_is_string(rt)) return 0;
  const IterRow *row = iter_row_of(rt, view_call_name(c, node), 0);
  return row && row->runs == IR_ONCE && row->answer == IA_RECV &&
         row->nyield == 1 && row->yield[0] == YS_RECV &&
         !call_breaks(c, node) && !cplan_pinned_vis(c, node) &&
         cplan_user(c, node).dispatch == CP_NONE;
}

/* (a Class value's class method has no arm in cplan_poly_arms: an empty plan is not a builtin's answer) */
static int fact_holds_class_values_only(Compiler *c, int node) {
  const ClsSet *rs = cls_fact_node(c, node);
  return rs && !rs->all && !rs->bv && !rs->os && !rs->pr && !rs->bc && rs->n > 0 && cls_set_next(rs, -1) >= c->nclasses;
}
/* A boxed receiver's call whose planned target is a class nothing constructs: the dispatch builds no
   class arm for it (compute_instantiated), so the builtin row answers alone and its String is the builtin's.
   cplan_poly_arms returns only the class arms (kept in its own memo slot apart from cplan_poly, G481). */
static int repr_boxed_call_no_user_arm(Compiler *c, int v) {
  int r = nt_ref(c->nt, v, "receiver");
  if (r < 0 || comp_ntype(c, r) != TY_POLY || fact_holds_class_values_only(c, r)) return 0;
  const PolyPlan p = cplan_poly_arms(c, v);
  for (int i = 0; i < p.n; i++)
    if (p.arm[i].kind != PA_BUILTIN && p.arm[i].kind != PA_TRIAL) return 0;
  return 1;
}

/* The String a call answers through the program's method mi: that method's handle, or the splice's handle temp
   where a yielding method is spliced into the call. */
static int repr_target_answers_handle(Compiler *c, int mi, TyKind t) {
  return repr_method_ret_is_handle(&c->scopes[mi]) || (c->scopes[mi].yields && t == TY_STRING);
}

/* A call with a native String result has an object to pass to its caller.
   Reflection keeps its callee's signature. A setter expression selects its
   argument independently of what the invoked method returns. */
int repr_native_call_handle(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind k = nt_kind(nt, v);
  if (k != NK_CallNode && k != NK_SuperNode && k != NK_ForwardingSuperNode) return 0;
  TyKind t = comp_ntype_settled(c, v);
  /* a program's reopening of a builtin class answers that method's String (a block that may break wraps the call: its type alone says the answer is the method's) */
  const CallPlan reopen = cplan_user(c, v);
  if (k == NK_CallNode && (ty_is_string(t) || (nt_ref(nt, v, "block") < 0 && repr_of(c, v).kind != RK_BOXED)) && reopen.via == UC_REOPEN && reopen.dispatch == CP_DIRECT && reopen.mi >= 0 && !cplan_builtin_call(c, v) &&
      !repr_boxed_call_no_user_arm(c, v))
    return repr_target_answers_handle(c, reopen.mi, t);
  if (!ty_is_string(t)) return 0;
  if (k == NK_CallNode && call_is_cmethod_class_name(c, v)) return 0;
  if (k == NK_CallNode) {
    if (cplan_builtin_handle_row(c, v)) return 1;
    if (repr_env_string_handle(c, v) || strbuf_io_outbuf(c, v) >= 0) return 1;
    if (call_is_setter_assign(nt, v) || cplan_pinned_builtin(c, v)) return 0;
    const char *name = nt_str(nt, v, "name");
    if (is_method_invoke(name) || is_bind_call(name)) {
      CallPlan method = cplan_method_call(c, v);
      if (method.method_call)
        return method.dispatch != CP_SWITCH && method.mi >= 0 &&
               repr_method_ret_is_handle(&c->scopes[method.mi]);
    }
  }
  /* the call emitted as the builtin default arm of its own dispatch answers the builtin's face (its row's, above), not the dispatch's */
  int builtin_arm = k == NK_CallNode && view_builtin_arm_call(v);
  if (builtin_arm) {
    CplanReopenArm arm = cplan_reopen_arm(c, v);
    if (arm.mi >= 0) return repr_target_answers_handle(c, arm.mi, t);
  }
  const CallPlan plan = cplan_user(c, v);
  /* An exception super can call a Ruby initializer outside the ordinary
     method chain. Its String result still uses the method return ABI. */
  if (nt_is_super_kind(k) && plan.bsuper == BSUP_EXC_INIT) {
    const Scope *s = comp_scope_of(c, v);
    int up = s && s->class_id >= 0 ? exc_super_reopen_initialize(c, s->class_id) : -1;
    if (up >= 0) return repr_target_answers_handle(c, up, t);
  }
  /* a boxed receiver's call that codegen takes as the builtin, where only a
     class method has the name (`K.pack` beside `@a.pack("n*")`): the
     builtin's String, not that method's handle */
  if (k == NK_CallNode && plan.mi >= 0 && c->scopes[plan.mi].is_cmethod) {
    int r = nt_ref(nt, v, "receiver");
    const char *name = nt_str(nt, v, "name");
    if (r >= 0 && comp_ntype(c, r) == TY_POLY && !user_defines_or_reads(c, name) && !fact_holds_class_values_only(c, r)) return 0;
  }
  /* (...unless the planned target is main's own method: it is no class's
     arm, and the dispatch's default calls it, a `send(:shout)` reaching a
     top-level def; its String is the method's handle) */
  int main_target = plan.mi >= 0 && plan.mi < c->nscopes && c->scopes[plan.mi].class_id < 0 && !c->scopes[plan.mi].is_cmethod;
  int user = plan.dispatch != CP_NONE && !(k == NK_CallNode && !main_target && repr_boxed_call_no_user_arm(c, v));
  if (user && plan.dispatch == CP_DIRECT && plan.mi >= 0)
    return repr_target_answers_handle(c, plan.mi, t);
  if (!user || (plan.dispatch != CP_SWITCH && plan.dispatch != CP_PER_ARM)) {
    if (repr_native_string_reader(c, v)) return 1;
    return k == NK_CallNode ? repr_string_iterator_handle(c, v) || repr_boxed_native_handle(c, v)
                            : cplan_builtin_handle_row(c, v) || repr_super_native_keeps(c, v);
  }
  /* The switch has an explicit join even when its target set exceeds
     CPT_MAX. This says nothing about what an unknown arm does with arguments. */
  return t == TY_STRING && !builtin_arm;
}
/* A direct call or a builtin row can supply the native input for
   boxing. A polymorphic join chooses its own result representation. */
int repr_direct_box_handle(Compiler *c, int v) {
  return repr_native_call_handle(c, v) &&
         (cplan_user(c, v).dispatch <= CP_DIRECT || cplan_builtin_handle_row(c, v));
}
int repr_call_returns_handle(Compiler *c, int v) {
  return repr_native_call_handle(c, nt_paren_single(c->nt, v));
}
/* A native result proven non-nil can be used directly, including
   super. Otherwise only String expressions with a handle-producing
   value path can supply a computed receiver. Slot reads and previously
   evaluated operands are handled separately by the emitter. */
int repr_string_receiver_expr(Compiler *c, int recv, int inner, int nil_tested, int *nonnil) {
  Repr r = repr_of(c, recv);
  *nonnil = (!r.may_nil || nil_tested) && repr_native_call_handle(c, inner);
  if (*nonnil) return 1;
  if (!ty_is_string(r.as_ty) || inner < 0) return 0;
  NodeKind k = nt_kind(c->nt, inner);
  return nt_is_cond_kind(k) || k == NK_CaseNode || k == NK_CaseMatchNode ||
         k == NK_OrNode || k == NK_AndNode || k == NK_ParenthesesNode ||
         k == NK_BeginNode || k == NK_RescueModifierNode || k == NK_YieldNode ||
         k == NK_CallNode || nt_is_super_kind(k) || k == NK_CallOrWriteNode || k == NK_CallAndWriteNode ||
         nt_is_write_kind(k);
}

/* A boxed receiver's reader arms already box their shared fields as
   handles. A String demand can take that boxed result without a copy.
   Names with a builtin face keep their own route. */
int repr_boxed_reader_handle(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode ||
      comp_ntype_settled(c, v) != TY_STRING ||
      nt_ref(nt, v, "block") >= 0 ||
      nt_ref(nt, v, "arguments") >= 0) return 0;
  int recv = nt_ref(nt, v, "receiver");
  if (recv < 0 || !repr_recv_boxed(c, recv) ||
      ty_poly_face_owners(nt_str(nt, v, "name"), 0, 0, 1, 1)) return 0;
  const PolyPlan p = cplan_poly_arms(c, v);
  if (p.n == 0) return 0;
  for (int i = 0; i < p.n; i++)
    if (p.arm[i].kind != PA_READER || p.arm[i].vty != TY_STRING) return 0;
  return 1;
}

/* A boxed to_s can answer the String in the box itself. The route takes a
   block-less, argument-less to_s on a boxed receiver, typed as a String.
   Every user method the call can dispatch to must return a String handle;
   a target answering anything else, or one the call cannot resolve,
   declines. Builtin arms are not among those targets, nor is the method
   the call is in (`def to_s = @v.to_s`, whose box may hold another of its
   objects): that arm answers what the method's other tails answer, which
   its own return decides. main's own `to_s` (cplan_main_text_call) answers
   main's text, not a box's String. */
int repr_boxed_to_s_operand(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return -1;
  const char *nm = nt_str(nt, v, "name");
  int recv = nt_ref(nt, v, "receiver");
  if (!(is_to_s_name(nm) || (nm && !strcmp(nm, "to_str"))) || recv < 0 || call_plain_argc(c, v) != 0 ||
      cplan_main_text_call(c, v) ||
      nt_ref(nt, v, "block") >= 0 || repr_of(c, recv).kind != RK_BOXED ||
      comp_ntype_settled(c, v) != TY_STRING) return -1;
  int targets[CPT_MAX], n = cplan_targets(c, v, targets, CPT_MAX);
  if (n < 0) return -1;
  for (int i = 0; i < n; i++) {
    if (c->scopes + targets[i] == comp_scope_of(c, v)) continue;
    if (!repr_method_ret_is_handle(&c->scopes[targets[i]])) return -1;
  }
  return recv;
}

/* The self holder of a String reopening's method stands for the String
   self is; a method of a subclass of a native class has one too, for the
   String its instance keeps (#9258), and self there is the object, never a
   String slot. */
static int scope_self_is_string(const Compiler *c, int scope) {
  if (scope < 0 || scope >= c->nscopes) return 0;
  const Scope *s = &c->scopes[scope];
  return !g_string_self_boxed && !s->is_cmethod && s->class_id >= 0 && s->class_id == comp_core_class(c, CORE_STRING);
}

int repr_self_handle(const Compiler *c, int scope) {
  return scope_self_is_string(c, scope);
}

int repr_self_string_object(const Compiler *c, int scope) {
  if (scope < 0 || scope >= c->nscopes) return 0;
  const Scope *s = &c->scopes[scope];
  return !s->is_cmethod && s->class_id >= 0 && comp_ary_is_str((Compiler *)c, s->class_id);
}

static int repr_class_is_boxed_self(const Compiler *c, int cls_id) {
  if (cls_id < 0 || cls_id >= c->nclasses) return 0;
  static const int cores[] = { CORE_OBJECT, CORE_NUMERIC, CORE_ARRAY, CORE_HASH, CORE_PROC };
  for (size_t i = 0; i < sizeof cores / sizeof cores[0]; i++)
    if (cls_id == comp_core_class(c, cores[i])) return 1;
  /* (a Range's too, where a Range of another kind reaches the reopening's methods: g_range_self_boxed) */
  if (g_string_self_boxed && cls_id == comp_core_class(c, CORE_STRING)) return 1;
  return g_range_self_boxed && cls_id == comp_core_class(c, CORE_RANGE);
}

/* Is self of instance method `scope` a boxed value (sp_RbVal)? It is in a
   reopening of Object, Numeric, Array or Hash: any value of the builtin, or
   an instance of a program class below it, is the receiver. */
int repr_self_boxed(const Compiler *c, int scope) {
  if (scope < 0 || scope >= c->nscopes) return 0;
  const Scope *s = &c->scopes[scope];
  return !s->is_cmethod && repr_class_is_boxed_self(c, s->class_id);
}

int repr_self_shared(const Compiler *c, int node) {
  if (node < 0 || nt_kind(c->nt, node) != NK_SelfNode || nt_pass_flag(c->nt, node, NT_PF_SCLASS_VALUE) ||
      nt_int(c->nt, node, "box_self", 0)) return 0;
  /* (a self an instance_eval block rebinds is its receiver, not the reopening's handle) */
  if (ie_rebound_node((Compiler *)c, node)) return 0;
  Scope *s = comp_scope_of((Compiler *)c, node);
  return s && repr_self_handle(c, (int)(s - c->scopes));
}

/* Is every method call v reaches a String reopening's `def m = self` (no
   parameter, and the self read its whole body)? Such a method answers its
   receiver untouched, as the builtin conversion of its name does. */
static int repr_user_answers_self(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  int tg[CPT_MAX], n = cplan_targets(c, v, tg, CPT_MAX);
  if (n <= 0) return 0;
  for (int i = 0; i < n; i++) {
    const Scope *m = &c->scopes[tg[i]];
    int body = m->body, nb = 1;
    if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) nt_arr(nt, body, "body", &nb);
    int last = scope_body_last(c, tg[i]);
    if (m->def_node < 0 || m->nparams != 0 || nb != 1 || last < 0 || nt_kind(nt, last) != NK_SelfNode ||
        !scope_self_is_string(c, tg[i]))
      return 0;
  }
  return 1;
}
/* Receiver type for method dispatch, coercing untyped empty literals
   (`[].m` -> poly array, `{}.m` -> str-keyed poly hash, the same C type the
   emitters build for the bare literals). */
TyKind comp_recv_type(Compiler *c, int recv) {
  TyKind t = recv >= 0 ? comp_ntype(c, recv) : TY_UNKNOWN;
  if (t != TY_UNKNOWN || recv < 0) return t;
  NodeKind k = nt_kind(c->nt, recv);
  int en = 0;
  if (k == NK_ArrayNode) {
    nt_arr(c->nt, recv, "elements", &en);
    if (en == 0) return TY_POLY_ARRAY;
  }
  else if (nt_is_hash_kind(k)) {
    nt_arr(c->nt, recv, "elements", &en);
    if (en == 0) return TY_STR_POLY_HASH;
  }
  return t;
}

static StrhOp string_element_op(Compiler *c, int v, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (v < 0) return STRH_NONE;
  /* (a parenthesized sequence is its last statement) */
  while (v >= 0 && nt_kind(nt, v) == NK_ParenthesesNode) {
    int body = nt_ref(nt, v, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    v = n >= 1 ? st[n - 1] : -1;
  }
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return STRH_NONE;
  /* (a read whose emitter answers a box, a fetch with a default or a poly
     index's, is no handle source) */
  if (!ty_is_string(comp_ntype(c, v))) return STRH_NONE;
  int recv = nt_ref(nt, v, "receiver");
  if (rt == TY_UNKNOWN && recv >= 0) rt = comp_ntype(c, recv);
  return strh_call_op(c, v, rt);
}

int one_str_elem_call(Compiler *c, int v, TyKind rt) {
  return string_element_op(c, v, rt) != STRH_NONE;
}

/* Returning the stored String does not make the expression a slot.
   Removals, sampling, computed receivers and indices must run once.
   Keep the whole expression for sequences, even when their tail is a
   simple element read. */
int repr_string_element_slot(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  int recv = nt_ref(nt, v, "receiver");
  if (!strh_var_read(nt, recv) || string_element_op(c, v, TY_UNKNOWN) != STRH_ELEM) return 0;
  int argc;
  const int *argv = nt_call_args(nt, v, &argc);
  if (!argc) return nt_name_is2(nt, v, SYM_FIRST, SYM_LAST);
  NodeKind k = nt_kind(nt, argv[0]);
  return k == NK_IntegerNode || k == NK_LocalVariableReadNode || k == NK_StringNode || k == NK_SymbolNode;
}

/* A builtin receiver conversion on a String keeps its handle, and so does
   a reopening's conversion that answers self. The seal, the route emitter
   and boxed-form prediction use the same fact. */
int repr_string_conversion_operand(Compiler *c, int v) {
  v = nt_paren_single(c->nt, v);
  if (v < 0 || nt_kind(c->nt, v) != NK_CallNode) return -1;
  int r = nt_ref(c->nt, v, "receiver");
  return r >= 0 && nt_name_has(c->nt, v, BN_P_IS_RECEIVER_CONVERSION) &&
         call_plain_argc(c, v) == 0 && (nt_ref(c->nt, v, "block") < 0 || nt_int(c->nt, v, "dyn_arm", 0)) &&
         comp_recv_type(c, r) == TY_STRING &&
         (cplan_user(c, v).dispatch == CP_NONE || repr_user_answers_self(c, v)) ? r : -1;
}
/* A String read can come from an actual handle or from a boxed
   local narrowed at this use. The node's type alone cannot tell which.
   A sequence is handled by its value emitter, including any effects. */
static ReprStrSrc repr_strbuf_src(const Compiler *c, int node, const Repr *r, const LocalVar *local) {
  if (repr_self_shared(c, node)) return RS_HANDLE;
  if (r->as_ty != TY_STRING) return RS_NONE;
  NodeKind k = nt_kind(c->nt, node);
  if (k == NK_LocalVariableReadNode) {
    if (local && local->type == TY_POLY && r->narrowed == TY_STRING) return RS_SLOT_POLY;
    return local && repr_of_slot(c, local).handle ? RS_HANDLE : RS_NONE;
  }
  if (k == NK_InstanceVariableReadNode) {
    HolderRef h;
    return holder_of_node(c, node, &h) && h.r.handle ? RS_HANDLE : RS_NONE;
  }
  if (repr_static_read_kind(k)) return repr_static_share(c, node) ? RS_HANDLE : RS_NONE;
  if (k == NK_CallNode && one_str_elem_call((Compiler *)c, node, TY_UNKNOWN)) return RS_HANDLE;
  return repr_write_share(c, node) ? RS_HANDLE : RS_NONE;
}

/* 1 iff t is a user-object type whose class is represented by value (sp_X,
   not a heap pointer). See detect_value_types. */
int repr_value_obj(const Compiler *c, TyKind t) {
  if (!ty_is_object(t)) return 0;
  int cid = ty_object_class(t);
  return cid >= 0 && cid < c->nclasses && c->classes[cid].is_value_type;
}

/* An argument whose boxing must allow nil though its typed reads need no
   nil check: an int ivar read nothing has to assign first, or a parameter
   already bound from one (box_nullable_arg). */
int repr_box_nullable_arg(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  if (nt_kind(nt, v) == NK_InstanceVariableReadNode) {
    Scope *s = comp_scope_of(c, v);
    int cid = s ? s->class_id : -1;
    if (cid < 0) cid = c->toplevel_class;
    if (cid < 0 || cid >= c->nclasses) return 0;
    ClassInfo *ci = &c->classes[cid];
    const char *ivn = nt_str(nt, v, "name");
    int iv = comp_ivar_index(ci, ivn);
    if (iv < 0 || (!ty_is_int_or_float(ci->ivar_types[iv]))) return 0;
    return !ivar_assigned_in_initialize(c, cid, ivn);
  }
  if (nt_kind(nt, v) == NK_LocalVariableReadNode) {
    Scope *s = comp_scope_of(c, v);
    const char *ln = nt_str(nt, v, "name");
    LocalVar *lv = s && ln ? scope_local(s, ln) : NULL;
    return lv && lv->is_param && lv->box_nullable;
  }
  return 0;
}


/* Can a value held as t be nil? A user object, Symbol, or builtin pointer the
   analysis follows (nil_fact_tracked: a Symbol, a String, an Array, a Hash, an IO)
   answer by their nil fact, `fact` (analyze_nil.c, #7444). Any other kind
   whose NULL is its nil (a Bignum, a String buffer, a Proc, a Method, a
   MatchData, ...) has no fact, so it can hold one. */
static int repr_may_nil(TyKind t, int fact) {
  return nil_fact_tracked(t) ? fact : ty_null_is_nil(t);
}

TyKind repr_as_ty(const Compiler *c, int node) {
  if (!comp_node_in(c, node)) return TY_UNKNOWN;
  TyKind t = comp_ntype(c, node);
  /* A begin with no inferred result still carries a boxed Ruby value.
     An enclosing statement sequence exposes the same representation. */
  if (t == TY_UNKNOWN) {
    int value = node;
    NodeKind kind = nt_kind(c->nt, node);
    if (kind == NK_ParenthesesNode || kind == NK_StatementsNode)
      vp_one(c->nt, node, VPS_NONE | VP_PARENS_ONLY, &value);
    if (nt_kind(c->nt, value) == NK_BeginNode) t = TY_POLY;
  }
  return t;
}

static Repr repr_of_ctx(const Compiler *c, int node, ReprQueryCtx ctx) {
  Repr r;
  memset(&r, 0, sizeof r);
  r.ty = r.as_ty = r.narrowed = r.elem = r.key = r.val = r.range = TY_UNKNOWN;
  r.kind = RK_NONE;
  r.untyped = 1;
  if (!comp_node_in(c, node)) return r;
  r.ty = comp_ntype_settled(c, node);
  r.as_ty = repr_as_ty(c, node);
  repr_layout(&r, r.as_ty);
  r.narrowed = comp_nilnarrow_of(c, node);
  r.handle = 0;
  /* a node is boxed as the type it is stored as; a nil-guard narrowing is
     read where the value is used, not where it is boxed */
  TyKind kt = r.as_ty;
  r.kind = (unsigned char)repr_kind_of_type(c, kt);
  repr_set_class_facts(c, &r, kt);
  int opt_producer = 0;
  if (repr_nil_scalar_form_ctx(c, node, kt, ctx, &opt_producer)) {
    r.kind = RK_OPT;
    r.may_nil = 1;
  }
  r.opt_producer = (unsigned)opt_producer;
  LocalVar *local = NULL;
  if (nt_kind(c->nt, node) == NK_LocalVariableReadNode) {
    const char *ln = nt_str(c->nt, node, "name");
    Scope *s = ln ? comp_scope_of((Compiler *)c, node) : NULL;
    local = s ? scope_local(s, ln) : NULL;
    if (local) repr_slot_storage(&r, local);
  }
  r.strbuf_src = (unsigned char)repr_strbuf_src(c, node, &r, local);
  if (r.strbuf_src != RS_NONE) r.kind = RK_PTR;
  /* a pointer or Symbol that can be nil (repr_may_nil); a by-value user object
     the nil fact says may be nil too, whose layout has no nil to hold it in */
  if ((r.kind == RK_PTR || r.kind == RK_VOBJ || kt == TY_SYMBOL) &&
      repr_may_nil(kt, nil_fact_tracked(kt) && nil_fact_node(c, node)))
    r.may_nil = 1;
  return r;
}

static int repr_cache_eligible(const Compiler *c, int node) {
  return c->repr_sealed && c->node_repr && node >= 0 && node < c->node_repr_cap &&
         sp_be_yield_block_id() < 0 && view_depth() == 0 && comp_scope_move_depth() == 0 &&
         !imemo_dep_on && !ivs_in_flight(c) && comp_ty_edits != 0;
}

static inline unsigned repr_cache_epoch(Compiler *c) {
  unsigned long ty_edits = comp_settled_ty_edits();
  unsigned ivs_gen = ivs_flush_gen(c);
  unsigned char hook = (unsigned char)((sp_yield_site_type_hook != NULL) | (g_scopes_settled ? 2 : 0));
  if (c->node_repr_epoch == 0 ||
      c->node_repr_ty_edits != ty_edits ||
      c->node_repr_nt_edits != c->nt->edits ||
      c->node_repr_ivs_gen != ivs_gen ||
      c->node_repr_hook != hook) {
    c->node_repr_ty_edits = ty_edits;
    c->node_repr_nt_edits = c->nt->edits;
    c->node_repr_ivs_gen = ivs_gen;
    c->node_repr_hook = hook;
    if (++c->node_repr_epoch == 0) {
      memset(c->node_repr_ver, 0, sizeof(*c->node_repr_ver) * (size_t)c->node_repr_cap);
      c->node_repr_epoch = 1;
    }
  }
  return c->node_repr_epoch;
}

static Repr repr_of_plain_cached(const Compiler *c, int node) {
  if (!repr_cache_eligible(c, node)) return repr_of_ctx(c, node, repr_ctx_plain());
  Compiler *mc = (Compiler *)c;
  unsigned epoch = repr_cache_epoch(mc);
  if (c->node_repr_ver[node] == epoch) {
    if (g_repr_check) {
      Repr fresh = repr_of_ctx(c, node, repr_ctx_plain());
      if (memcmp(&c->node_repr[node], &fresh, sizeof fresh) != 0)
        fprintf(stderr, "repr-check: conflict: materialized Repr mismatch on node %d (%s)\n",
                node, nt_type(c->nt, node));
    }
    return c->node_repr[node];
  }
  Repr r = repr_of_ctx(c, node, repr_ctx_plain());
  if (repr_cache_epoch(mc) == epoch) {
    mc->node_repr[node] = r;
    mc->node_repr_ver[node] = epoch;
  }
  return r;
}

Repr repr_of(const Compiler *c, int node) {
  if (repr_cg_ctx_is_plain(c, node)) return repr_of_plain_cached(c, node);
  return repr_of_ctx(c, node, repr_ctx_codegen(c));
}

int repr_elem_nil_reach(const Compiler *c, int node) {
  if (!comp_node_in(c, node)) return 0;
  TyKind t = comp_ntype(c, node);
  TyKind elem = ty_is_array(t) || ty_is_obj_array(t) ? ty_array_elem(t) : TY_UNKNOWN;
  if (!ty_is_int_or_float(elem)) return 0;
  an_pure_read_begin();
  int reach = nullable_int_elem_array((Compiler *)c, node) != 0 ||
              elem_nil_reach_expr((Compiler *)c, node) != 0;
  an_pure_read_end();
  return reach;
}

ReprForm repr_box_form(const Compiler *c, Repr r) {
  TyKind t = r.as_ty;
  switch ((ReprKind)r.kind) {
  case RK_NONE:     return RF_NIL_EFFECT;
  case RK_BOXED:    return RF_PASS;
  case RK_OPT: return t == TY_FLOAT ? RF_FLT_NIL : RF_INT_NIL;
  case RK_STRUCT:   return RF_STRUCT;
  case RK_VOBJ:     return RF_VOBJ;
  case RK_SCALAR:
    switch (t) {
    case TY_INT:    return RF_INT;
    case TY_FLOAT:  return RF_FLT;
    case TY_BOOL:   return RF_BOOL;
    case TY_SYMBOL: return RF_SYM;
    default:        return RF_NIL_EFFECT;   /* nil */
    }
  case RK_PTR:
    if (repr_is_strbuf(r)) return RF_STRBUF_HANDLE;
    break;
  default:
    break;
  }
  (void)c;
  if (t == TY_STRING) return RF_STR;
  if (r.big) return RF_BIGINT;
  /* an Array of pointers (objects, nested Arrays, a String Array's handles)
     is stamped with what its elements are */
  if (ty_is_object(r.elem) || ty_is_array(r.elem)) return RF_PTR_ARRAY;
  if (ty_is_object(t)) return r.dyn_cls ? RF_NULLABLE_DYN : RF_NULLABLE;
  return RF_NULLABLE;
}

/* Is node n the frozen String literal itself: a literal of a file whose
   literals are frozen (`fzl`), or a `freeze`, `-@` or `dedup` of one, which
   answer their receiver? Every evaluation answers the one object the
   literal names, so the handle a slot takes for it is that literal's own
   static object (sp_StringLiteral), never a new one. Adjacent literals
   (`"a" "b"`) and a squiggly heredoc of mixed indents parse as an
   interpolated String that emit_interp folds into one literal: that is one
   too (interp_is_literal_fold). A `+"lit"` is a call that copies, and a
   String with a part to evaluate is built each time: neither is one.
   Parentheses are the literal their value is (vp_one): `(x; "lit")` is
   "lit". Its handle is the identity every reader of the literal sees, so the
   fact is Repr's, read from the node table, the value-position walker and
   the String freeze row. */
int repr_frozen_literal(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (vp_one(nt, n, VPS_NONE | VP_PARENS_ONLY, &n) != VP1_NODE) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_StringNode) return nt_int(nt, n, "fzl", 0) != 0;
  if (k == NK_InterpolatedStringNode) return nt_int(nt, n, "fzl", 0) != 0 && interp_is_literal_fold(nt, n);
  if (k != NK_CallNode || nt_ref(nt, n, "arguments") >= 0 || nt_ref(nt, n, "block") >= 0 ||
      (bop_share_named(TY_STRING, nt_str(nt, n, "name")) != BSH_FROZEN && !nt_name_is(nt, n, SYM_FREEZE))) return 0;
  return repr_frozen_literal(c, nt_ref(nt, n, "receiver"));
}
/* ...whose bytes are all ASCII (str_literal_ascii): appended to a text, it
   leaves that text's encoding as it is. */
int repr_frozen_literal_ascii(Compiler *c, int n) {
  if (!repr_frozen_literal(c, n)) return 0;
  vp_one(c->nt, n, VPS_NONE | VP_PARENS_ONLY, &n);
  if (nt_kind(c->nt, n) == NK_CallNode) return repr_frozen_literal_ascii(c, nt_ref(c->nt, n, "receiver"));
  return str_literal_ascii(c->nt, n);
}
/* ...with nothing run beside it: each parenthesis on the way holds the
   literal alone, `("lit")` or `("lit").freeze`, never `(f; "lit")`, whose
   statements run before the literal answers. */
int repr_frozen_literal_alone(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  n = nt_paren_single(nt, n);
  if (nt_kind(nt, n) == NK_ParenthesesNode || !repr_frozen_literal(c, n)) return 0;
  /* (a freeze of one is one when its receiver is) */
  return nt_kind(nt, n) != NK_CallNode || repr_frozen_literal_alone(c, nt_ref(nt, n, "receiver"));
}
/* A call such as freeze can return a frozen literal while still
   requiring dispatch. Only the literal nodes themselves qualify here. */
int repr_static_string_literal(Compiler *c, int n) {
  n = nt_paren_single(c->nt, n);
  NodeKind k = nt_kind(c->nt, n);
  if (k == NK_SourceFileNode) return nt_int(c->nt, n, "fzl", 0) != 0;
  return (k == NK_StringNode || k == NK_InterpolatedStringNode) && repr_frozen_literal(c, n);
}
/* See repr.h. Every box can, unless its form proves an immediate: an
   Integer, a Float (each with its nil or not), true, false, a Symbol, nil
   and a void value's nil; or a Class, boxed by its id or by its name
   (sp_box_class), whose name the collector marks but every producer
   passes as a literal, so it holds nothing collectable. A by-value
   struct's box is a heap copy of it (a Range, a Rational, Process::Tms),
   whatever the slot that holds the struct needs, and a Time's is its
   object; a builtin pointer the collector does not own (a Regexp's
   compiled pattern: its row roots no slot) is not one. An untyped value
   is boxed by its shape where it has one (an empty `[]` or `{}`, a bare
   Array.new or Hash.new): a new container. A frozen String literal's box
   is its static handle (repr_frozen_literal). */
int repr_box_holds_heap(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  if (repr_frozen_literal(c, node)) return 0;
  switch (repr_box_form(c, r)) {
  case RF_INT: case RF_INT_NIL: case RF_FLT: case RF_FLT_NIL: case RF_BOOL: case RF_SYM:
    return 0;
  case RF_NIL_EFFECT:
    return r.untyped;
  case RF_STRUCT:
    return r.as_ty != TY_CLASS;
  case RF_NULLABLE: {
    const TyTraits *tr = ty_traits_of(r.as_ty);
    return !tr || tr->needs_root;
  }
  default:
    return 1;
  }
}
/* See repr.h. */
int repr_box_allocates(const Compiler *c, Repr r) {
  switch (repr_box_form(c, r)) {
  case RF_PASS: case RF_NIL_EFFECT: case RF_INT: case RF_INT_NIL: case RF_FLT:
  case RF_FLT_NIL: case RF_BIGINT: case RF_BOOL: case RF_SYM:
  case RF_NULLABLE: case RF_NULLABLE_DYN: case RF_STRBUF_HANDLE:
  case RF_PTR_ARRAY:
    return 0;
  case RF_STRUCT:
    /* a struct held by value (a Range, Complex, Rational, Tms) is copied into a
       cell; a Time is held by pointer (its Repr kind says struct, its C type
       says otherwise) and a Class is tagged with its index */
    return ty_is_struct_valued(r.as_ty) && r.as_ty != TY_CLASS;
  default:
    return 1;   /* a copy (RF_VOBJ), a fresh handle, a shape-specific box */
  }
}

const char *repr_form_name(int form) {
  static const char *const names[RF__COUNT] = {
    "PASS", "NIL_EFFECT", "INT", "INT_NIL", "FLT", "FLT_NIL", "BIGINT", "STR",
    "BOOL", "SYM", "STRUCT", "NULLABLE", "NULLABLE_DYN", "VOBJ",
    "STRBUF_HANDLE", "PTR_ARRAY", "YIELD", "SPECIAL",
  };
  return form >= 0 && form < RF__COUNT ? names[form] : "?";
}

/* The C value class of a kind: what C allows between two of them. */
int repr_store_class(const Compiler *c, TyKind t) {
  switch (t) {
    case TY_INT: case TY_FLOAT: case TY_BOOL: case TY_SYMBOL: return SC_ARITH;
    case TY_POLY: return SC_BOXED;
    case TY_UNKNOWN: case TY_VOID: case TY_NIL: return SC_NONE;
    default: break;
  }
  if (ty_is_object(t)) return comp_ty_value_obj(c, t) ? SC_STRUCT : SC_PTR;
  if (ty_is_struct_valued(t)) return SC_STRUCT;
  const TyTraits *tr = ty_traits_of(t);
  return ty_is_obj_array(t) || (tr && tr->ctype) ? SC_PTR : SC_NONE;
}

/* Does a value of kind `from`, written as it is, keep its value in a slot of
   kind `to`? The same C type does; so does an exact arithmetic widening
   (an Integer into a Float slot, a boolean into an Integer one), a nil
   literal's 0 in a pointer slot, which is NULL, and a subclass instance in
   its ancestor's pointer slot. A nil fits as it is only where it is a
   literal (repr_store_nil_fits). An untyped value's C type is whatever its
   emitter chose (a boxed result, the gate's token, a super call's String),
   which the kind does not say, so it is not checked. A void one fits
   nothing. */
/* A nil literal renders as 0, which is a pointer slot's NULL and a boolean's
   false: it is written as it is there, and into an operand a builtin
   converts itself (CO_CONVERT), whose nilable forms read the 0 as they
   always have. Any other nil value -- a call that answers nil, kept for its
   effect -- and a nil into a variable whose nil is not a 0 (an Integer or
   a Float, its nil beside the value; a Symbol) takes the slot's nil. */
static int repr_store_nil_fits(Compiler *c, int node, TyKind slot, int how) {
  return node >= 0 && nt_kind(c->nt, node) == NK_NilNode &&
         (repr_store_class(c, slot) == SC_PTR || slot == TY_BOOL ||
          (how == CO_CONVERT && repr_store_class(c, slot) == SC_ARITH));
}

int repr_values_fit(Compiler *c, Repr source, Repr dest) {
  TyKind from = source.as_ty, to = dest.as_ty;
  if (from == TY_STRING && to == TY_STRING) return source.handle == dest.handle;
  if (from == to || ty_is_unknown_or_void(to) || from == TY_UNKNOWN) return 1;
  int fc = repr_store_class(c, from), tc = repr_store_class(c, to);
  if (from == TY_NIL) return 0;   /* see store_nil_fits */
  if (fc == SC_NONE) return 0;
  if (fc == SC_ARITH && tc == SC_ARITH) return from != TY_FLOAT || to == TY_FLOAT;
  if (ty_is_object(from) && ty_is_object(to) && fc == SC_PTR && tc == SC_PTR)
    return is_descendant(c, ty_object_class(from), ty_object_class(to));
  /* The pointer Array ABI erases its element type. Object layouts
     above have already been judged by their class relationship. */
  if (ty_is_ptr_array(from) && ty_is_ptr_array(to)) return 1;
  const TyTraits *src = ty_traits_of(from), *dst = ty_traits_of(to);
  return src && dst && src->ctype && dst->ctype && sp_streq(src->ctype, dst->ctype);
}
int repr_store_fits(Compiler *c, TyKind from, TyKind to) {
  return repr_values_fit(c, repr_rendered(c, from, 0), repr_rendered(c, to, 0));
}

/* Would emit_empty_literal_as build `v` at the slot's kind? An empty
   literal, a bare Array.new or Hash.new, or a plain freeze/dup/clone of
   one, for an Array or Hash slot it has a constructor for. */
static int repr_empty_lit_as(Compiler *c, int v, TyKind slot) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(c->nt, v);
  const char *vty = v >= 0 ? nt_type(nt, v) : NULL;
  NodeKind vk = nt_kind(nt, v);
  if (!vty) return 0;
  int n = 0;
  if (vk == NK_ArrayNode) {
    nt_arr(nt, v, "elements", &n);
    return !n && (ty_is_ptr_array(slot) || slot == TY_POLY_ARRAY || array_kind(slot));
  }
  if (nt_is_hash_kind(vk)) {
    nt_arr(nt, v, "elements", &n);
    return !n && ty_is_hash(slot) && ty_hash_cname(slot);
  }
  if (vk == NK_CallNode && node_is_empty_container(c, v)) {
    const char *rn = nt_str(nt, nt_ref(nt, v, "receiver"), "name");
    if (rn && sp_streq(rn, "Hash") && ty_is_hash(slot) && ty_hash_cname(slot)) return 1;
    if (rn && sp_streq(rn, "Array"))
      return ty_is_ptr_array(slot) || slot == TY_POLY_ARRAY || array_kind(slot);
  }
  /* `{}.freeze` / `[].freeze` (and `.dup` / `.clone`) when no user override
     replaces the builtin: the receiver is built at the slot's kind and
     frozen where asked. */
  int r = empty_container_copy_recv(c, v, NULL);
  if (r >= 0) return repr_empty_lit_as(c, r, slot);
  return 0;
}

/* Can a Hash of variant `from` widen losslessly into a Hash slot of variant
   `slot`? Same-key value widening (`StrStr`/`StrInt` -> `StrPoly`) and
   widening any Hash into the general `PolyPoly` Hash keep every key and value
   without changing key kinds, but the runtime converters allocate a new
   container. Only provably fresh (unaliased) Hash values may convert here so
   retained or aliased Hashes never lose object identity or mutations. A
   key-kind clash (`SymPoly` -> `StrPoly`) or narrowing (`PolyPoly` ->
   `StrPoly`) is never converted here. */
static int repr_hash_widen_ok(Compiler *c, int node, TyKind from, TyKind slot) {
  if (!ty_is_hash(from) || !ty_is_hash(slot) || from == slot) return 0;
  if (!(slot == TY_STR_POLY_HASH
        ? (from == TY_STR_STR_HASH || from == TY_STR_INT_HASH)
        : slot == TY_POLY_POLY_HASH))
    return 0;
  return an_is_fresh_hash_value(c, node);
}

const char *repr_array_widen_fn(TyKind from) {
  return from == TY_INT_ARRAY ? "sp_PolyArray_from_int_array"
       : from == TY_FLOAT_ARRAY ? "sp_PolyArray_from_float_array"
       : from == TY_STR_ARRAY ? "sp_PolyArray_from_str_array" : NULL;
}

int repr_array_box_lift(const Compiler *c, int node, TyKind t) {
  if (!c || !c->nt || !repr_array_widen_fn(t) || !c->box_lift_arr)
    return 0;
  node = nt_paren_single(c->nt, node);
  if (node < 0 || node >= c->node_cap) return 0;
  if (c->box_lift_arr[node]) return 1;
  /* a sequence (`(f; s.bytes)`) whose value the analysis marked */
  int v = -1;
  return nt_kind(c->nt, node) == NK_ParenthesesNode && vp_one(c->nt, node, VPS_NONE, &v) == VP1_NODE &&
         v >= 0 && v < c->node_cap && c->box_lift_arr[v];
}

int repr_hash_box_lift(const Compiler *c, int node, TyKind t) {
  if (!c || !c->nt || !ty_is_hash(t) || t == TY_POLY_POLY_HASH || !c->box_lift_arr) return 0;
  node = nt_paren_single(c->nt, node);
  return node >= 0 && node < c->node_cap && c->box_lift_arr[node];
}

const char *repr_array_to_poly_fn(TyKind t, int str_handles) {
  switch (t) {
    case TY_INT_ARRAY:   return "sp_IntArray_to_poly";
    case TY_FLOAT_ARRAY: return "sp_FloatArray_to_poly";
    case TY_STR_ARRAY:   return str_handles ? "sp_StrArray_to_poly_handles" : "sp_StrArray_to_poly_fmt";
    default:             return NULL;
  }
}

const char *array_kind(TyKind t) {
  switch (t) {
    case TY_INT_ARRAY:   return "Int";
    case TY_FLOAT_ARRAY: return "Float";
    case TY_STR_ARRAY:   return "Str";
    default:             return NULL;
  }
}

const char *repr_array_cname(TyKind t) {
  return t == TY_POLY_ARRAY ? "Poly" : array_kind(t);
}

const char *array_iter_kind(TyKind t) {
  if (t == TY_POLY_ARRAY) return "Poly";
  if (ty_is_ptr_array(t)) return "Ptr";
  return array_kind(t);
}

int array_has_new_cap(const char *k) {
  return k && (sp_streq(k, "Int") || sp_streq(k, "Float") || sp_streq(k, "Ptr") || sp_streq(k, "Poly"));
}

const char *array_frozen_cls(TyKind rt) {
  return rt == TY_POLY_ARRAY ? "SP_BUILTIN_POLY_ARRAY"
       : rt == TY_INT_ARRAY ? "SP_BUILTIN_INT_ARRAY"
       : rt == TY_FLOAT_ARRAY ? "SP_BUILTIN_FLT_ARRAY"
       : rt == TY_STR_ARRAY ? "SP_BUILTIN_STR_ARRAY"
       : ty_is_ptr_array(rt) ? "SP_BUILTIN_PTR_ARRAY" : NULL;
}

TyKind array_kind_ty(const char *k) {
  static const TyKind arrs[] = { TY_INT_ARRAY, TY_FLOAT_ARRAY, TY_STR_ARRAY };
  for (size_t i = 0; k && i < sizeof arrs / sizeof arrs[0]; i++)
    if (sp_streq(k, array_kind(arrs[i]))) return arrs[i];
  return TY_UNKNOWN;
}

TyKind typed_elem_kind(TyKind rt) {
  return ty_is_hash(rt) ? ty_hash_val(rt) : ty_array_elem(rt);
}

const char *typed_elem_sfx(TyKind rt) {
  const TyTraits *tr = ty_traits_of(rt);
  return tr ? tr->elem_sfx : NULL;
}

const char *typed_elem_store_sfx(TyKind rt) {
  const char *s = typed_elem_sfx(rt);
  return s ? s : "";
}

TyKind typed_elem_held(TyKind rt) {
  const TyTraits *tr = ty_traits_of(rt);
  return tr ? (TyKind)tr->elem_held : TY_UNKNOWN;
}

/* Can a typed Array widen into the general `PolyArray` slot? Like Hash
   widening, the runtime converter copies elements into a new Array, so only
   provably fresh (unaliased) Array values may convert here. */
static int repr_array_widen_ok(Compiler *c, int node, TyKind from, TyKind slot) {
  if (slot != TY_POLY_ARRAY ||
      !ty_is_prim_array(from))
    return 0;
  return an_is_fresh_array_value(c, node);
}

/* Does emit_poly_rhs_coerced take a boxed value into a `slot` slot? An
   object through the checked unbox, a scalar or a String through its
   conversion. */
static int repr_poly_rhs_ok(TyKind slot) {
  return ty_is_object(slot) || slot == TY_INT || slot == TY_BOOL || slot == TY_FLOAT ||
         slot == TY_SYMBOL || slot == TY_STRING;
}

int repr_text_conversion(Compiler *c, int node, Repr source, Repr dest, int how) {
  TyKind from = source.as_ty, slot = dest.as_ty;
  if (from == TY_STRING && slot == TY_STRING && source.handle != dest.handle)
    return dest.handle ? CF_STRBUF_HANDLE : CF_STR_BYTES;
  if (repr_values_fit(c, source, dest) || (from == TY_NIL && repr_store_nil_fits(c, node, slot, how)))
    return CF_FIT;
  if (slot == TY_POLY) return CF_BOX;
  if (ty_is_nil_or_void(from)) return CF_NIL_SENT;
  if (slot == TY_BIGINT && from == TY_INT) return CF_INT2BIG;
  if (slot == TY_EXCEPTION && ty_is_object(from)) {
    int cid = ty_object_class(from);
    if (cid >= 0 && cid < c->nclasses && !c->classes[cid].is_value_type && class_is_exc_subclass(c, cid))
      return CF_EXC_UP;
  }
  if (how == CO_HOLD && repr_hash_widen_ok(c, node, from, slot)) return CF_HASH_WIDEN;
  if (how == CO_HOLD && repr_array_widen_ok(c, node, from, slot)) return CF_ARRAY_WIDEN;
  if (how == CO_CONVERT && slot == TY_FLOAT && (from == TY_BIGINT || from == TY_RATIONAL))
    return CF_CONVERT;
  return CF_REFUSE;
}
int repr_coerce_text_form(Compiler *c, int node, TyKind from, TyKind slot, int how) {
  return repr_text_conversion(c, node, repr_rendered(c, from, 0), repr_rendered(c, slot, 0), how);
}

int repr_plan_store(Compiler *c, int node, Repr dest, int how, TyKind *from_out) {
  TyKind slot = dest.as_ty;
  int slot_h = dest.handle;
  if (from_out) *from_out = TY_UNKNOWN;
  if (how == CO_CONVERT && slot == TY_BOOL) return CF_CONVERT;
  TyKind from = store_value_kind(c, node);
  if (from_out) *from_out = from;
  int container = ty_is_array(slot) || ty_is_ptr_array(slot) || ty_is_hash(slot);
  if (from == TY_UNKNOWN && container && repr_empty_lit_as(c, node, slot)) return CF_EMPTY_LIT;
  if (repr_values_fit(c, repr_rendered(c, from, 0), dest) || (from == TY_NIL && repr_store_nil_fits(c, node, slot, how)))
    return CF_FIT;
  if (slot == TY_POLY) return CF_BOX;
  if (container && repr_empty_lit_as(c, node, slot)) return CF_EMPTY_LIT;
  if (from == TY_NIL && nt_kind(c->nt, node) == NK_NilNode) return CF_NIL_SENT;
  if (slot == TY_BIGINT && from == TY_INT) return CF_INT2BIG;
  /* a String into a shared handle slot: the handle the value is, or a fresh
     one around it, as a plain `@x = v` stores it. A frozen literal is the
     handle of its own site, so it keeps one identity and stays frozen */
  if (slot == TY_STRING && slot_h && how == CO_HOLD && from == TY_STRING) return CF_STRBUF_HANDLE;
  if (from == TY_POLY && how == CO_HOLD) {
    if (slot == TY_STRING && slot_h) return CF_CHECKED_UNBOX;
    if (repr_poly_rhs_ok(slot)) return CF_POLY_RHS;
    if (ty_is_array(slot) || ty_is_ptr_array(slot) || ty_is_hash(slot) || slot == TY_BIGINT ||
        slot == TY_CLASS || slot == TY_TIME || (ty_is_object(slot) && !repr_value_obj(c, slot)))
      return CF_CHECKED_UNBOX;
  }
  return repr_text_conversion(c, node, repr_rendered(c, from, 0), dest, how);
}
int repr_coerce_plan(Compiler *c, int node, TyKind slot, int how, TyKind *from_out) {
  return repr_plan_store(c, node, repr_rendered(c, slot, 0), how, from_out);
}

int repr_coerce_form(Compiler *c, int node, TyKind slot, int how) {
  return repr_coerce_plan(c, node, slot, how, NULL);
}

const char *repr_coerce_form_name(int form) {
  static const char *const names[CF__COUNT] = {
    "FIT", "BOX", "EMPTY_LIT", "NIL_SENT", "INT2BIG", "EXC_UP", "POLY_RHS", "CHECKED_UNBOX", "STRBUF_HANDLE",
    "STR_BYTES", "HASH_WIDEN", "ARRAY_WIDEN", "CONVERT", "REFUSE",
  };
  return form >= 0 && form < CF__COUNT ? names[form] : "?";
}

int g_repr_check = 0;

/* repr_of is a pure read: asked anywhere, it changes nothing. Under
   --repr-check codegen asks it of every node it is about to emit, which an
   ordinary compile does not, and repr_check.sh fails when the C then
   differs from the C without the flag: a type recorded while a view was
   open re-materialized a Range from its own temp. */
void repr_check_ask(const Compiler *c, int node) {
  if (node >= 0 && node < c->nt->count) (void)repr_of(c, node);
}

/* A local's slot holds its nil beside the value when the analysis says a
   write can leave nil in it (nullable_int), when only its boxing has to
   answer nil (box_nullable, a parameter bound from an unset ivar), when a
   call passes a literal nil to the proc parameter (nil_passed), or when a
   read can run before any write (or_written / maybe_unset: the slot starts
   nil). A parameter is bound at entry, so the last two do not apply. */
static int slot_is_oint_as(const LocalVar *lv, TyKind type) {
  if (!lv || !oint_kind(type)) return 0;
  /* the receiver parameter of a builtin written in Ruby (`__int_digits(self,
     ...)`, enumerable.rb's inline frames): a nil receiver is a NoMethodError
     naming the method, raised where the call unwraps it (sp_oint_val), so
     the slot itself is plain */
  if (lv->is_param && lv->name && sp_streq(lv->name, "__self")) return 0;
  if (lv->nullable_int || lv->box_nullable || lv->nil_passed) return 1;
  return (lv->or_written || lv->maybe_unset) && !lv->is_param && !lv->is_block_param;
}

int slot_is_oint(const LocalVar *lv) {
  return lv && slot_is_oint_as(lv, lv->type);
}

ReprKind repr_slot_kind_as(const Compiler *c, const LocalVar *lv, TyKind type) {
  if (!lv) return RK_NONE;
  return slot_is_oint_as(lv, type) ? RK_OPT : repr_kind_of_type(c, type);
}

ReprKind repr_slot_kind(const Compiler *c, const LocalVar *lv) {
  return lv ? repr_slot_kind_as(c, lv, lv->type) : RK_NONE;
}
/* Does node v's value come out as an Integer Range held by value (an
   sp_Range), not boxed? A call that takes the Range as one argument
   emits it as that C struct. */
int repr_range_value(const Compiler *c, int v) {
  Repr r = repr_of(c, v);
  return r.as_ty == TY_RANGE && r.kind != RK_BOXED;
}
int repr_class_value(const Compiler *c, int v) {
  Repr r = repr_of(c, v);
  return r.as_ty == TY_CLASS && r.kind != RK_BOXED;
}
int repr_proc_value(const Compiler *c, int v) {
  Repr r = repr_of(c, v);
  return r.as_ty == TY_PROC && r.kind != RK_BOXED;
}

Repr repr_of_slot(const Compiler *c, const LocalVar *lv) {
  Repr r;
  memset(&r, 0, sizeof r);
  r.ty = r.as_ty = r.narrowed = r.elem = r.key = r.val = r.range = TY_UNKNOWN;
  r.kind = RK_NONE;
  r.untyped = 1;
  if (!lv) return r;
  r.ty = lv->type;
  r.as_ty = lv->type;
  /* the layout first, from the type it is stored as, then the handle flag:
     GCC 13's store merging at -O2 drops a flag stored ahead of
     repr_layout's bitfield stores (it dropped the handle of every String
     slot, whose reads then went out as the bare sp_String *) */
  repr_layout(&r, lv->type);
  r.handle = repr_storage_is_handle(r.as_ty);
  ReprKind k = repr_slot_kind(c, lv);
  if (k == RK_OPT) r.may_nil = 1;
  /* a `||=` can read the slot before any write: nil until then */
  if (lv->or_written) r.may_nil = 1;
  /* a pointer slot that can hold nil (repr_may_nil) */
  if (repr_may_nil(r.as_ty, lv->obj_may_nil)) r.may_nil = 1;
  repr_slot_storage(&r, lv);
  r.kind = (unsigned char)k;
  repr_set_class_facts(c, &r, lv->type);
  return r;
}


/* Method and constructor signatures pass a kept &block as sp_Proc *.
   Check the slot as well as expression boxing: a read can infer Proc even
   when a copied parameter's local was left untyped and widened to POLY. */
static void repr_check_block_params(Compiler *c) {
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (!sc->blk_param || !sc->blk_param[0] || sc->yields) continue;
    LocalVar *lv = scope_local(sc, sc->blk_param);
    Repr r = repr_of_slot(c, lv);
    if (!lv || !lv->is_param || r.ty != TY_PROC || r.kind != RK_PTR)
      fprintf(stderr, "repr-check: conflict: method %s block parameter %s: "
              "slot %s, signature sp_Proc *\n", sc->name ? sc->name : "?",
              sc->blk_param, ty_name(r.ty));
  }
}

void repr_seal(Compiler *c) {
  c->repr_sealed = 1;
  int n = c->nt ? c->nt->count : 0;
  free(c->node_repr);
  free(c->node_repr_ver);
  c->node_repr = NULL;
  c->node_repr_ver = NULL;
  c->node_repr_epoch = 0;
  c->node_repr_ty_edits = 0;
  c->node_repr_nt_edits = 0;
  c->node_repr_ivs_gen = 0;
  c->node_repr_hook = 0;
  c->node_repr_cap = 0;
  if (n > 0) {
    c->node_repr = sp_xcalloc((size_t)n, sizeof *c->node_repr);
    c->node_repr_ver = sp_xcalloc((size_t)n, sizeof *c->node_repr_ver);
    c->node_repr_cap = n;
  }
  if (comp_ty_edits == 0) comp_ty_edits = 1;
  if (g_repr_check) repr_check_block_params(c);
}


/* ---- Shared String handles (#6765) ---- */

int repr_static_read_kind(NodeKind k) {
  return k == NK_GlobalVariableReadNode || k == NK_ConstantReadNode || k == NK_ConstantPathNode ||
         k == NK_ClassVariableReadNode;
}
int repr_slot_read_kind(NodeKind k) {
  return k == NK_InstanceVariableReadNode || repr_static_read_kind(k);
}
int repr_var_read_kind(NodeKind k) {
  return k == NK_LocalVariableReadNode || repr_slot_read_kind(k);
}
/* The repr_static_share of a path read off a Class value
   (const_path_on_class_value): the slots the class value can name all hold
   the shared handle, so the read is the handle of whichever class it
   carries. The slots are the constants keyed "<...>__NM" and a top-level
   NM, as emit_constant_value's switch lists them. (Each ask lists the
   constants and allocates; the shape is rare.) */
static int const_class_value_share(const Compiler *c, int id) {
  Compiler *mc = (Compiler *)c;
  const char *nm = const_key_at(mc, id);
  int *cands, n = comp_const_tail_cands(mc, nm, &cands), all = 1, seen = 0;
  for (int i = 0; i < n && all; i++, seen++) {
    all = repr_of_slot(c, &c->consts[cands[i]]).handle;
  }
  free(cands);
  for (int k = 0; k < c->nclasses && all && seen; k++) all = const_class_builtin_type(mc, k, nm) == TY_UNKNOWN;
  LocalVar *top = comp_const(mc, nm);
  if (top && all) {
    all = repr_of_slot(c, top).handle;
    seen++;
  }
  return all && seen > 0;
}
/* Whether a read or write node of a global, a constant or a class variable
   holds a String handle slot. */
int repr_static_share(const Compiler *c, int node) {
  HolderRef h;
  if (node < 0 || !holder_static_node(nt_kind(c->nt, node))) return 0;
  /* `k::BUF` off a Class value has no one holder: it is the handle when
     every slot its class can name is */
  if (nt_kind(c->nt, node) == NK_ConstantPathNode &&
      const_path_on_class_value(c, node, repr_as_ty(c, nt_ref(c->nt, node, "parent"))))
    return const_class_value_share(c, node);
  return holder_of_node(c, node, &h) && h.r.handle;
}


/* Can a slot of type `t` hold a String directly or inside a container/box? */
static int repr_may_hold_string(const Compiler *c, TyKind t) {
  if (ty_is_object(t)) {
    int k = ty_object_class(t);
    if (k < c->nclasses && c->classes[k].nsub_root > 0) k = c->classes[k].nsub_root - 1;
    return k < c->nclasses && c->classes[k].native_share_keeps;
  }
  if (ty_is_obj_array(t)) return 0;
  switch (t) {
  case TY_VOID: case TY_NIL: case TY_INT: case TY_BIGINT: case TY_FLOAT: case TY_SYMBOL:
  case TY_BOOL: case TY_RANGE: case TY_FLOAT_RANGE: case TY_TIME: case TY_COMPLEX:
  case TY_RATIONAL: case TY_MATCHDATA: case TY_REGEX: case TY_EXCEPTION:
  case TY_INT_ARRAY: case TY_FLOAT_ARRAY: case TY_INT_ARRAY_ARRAY: case TY_FLOAT_ARRAY_ARRAY:
  case TY_STR_INT_HASH: case TY_INT_INT_HASH: case TY_PROC: case TY_CURRY: case TY_FIBER:
  case TY_THREAD: case TY_QUEUE: case TY_MUTEX: case TY_CONDVAR: case TY_RANDOM: case TY_DIR:
  case TY_ADDRINFO: case TY_SOCKOPT: case TY_TMS: case TY_PROCESS_STATUS:
  case TY_METHOD: case TY_IO: case TY_ARGF: case TY_CLASS: case TY_TIME_RANGE: case TY_OBJ_RANGE:
    return 0;
  default:
    return 1;
  }
}

int repr_local_may_hold_string(const Compiler *c, const LocalVar *lv) {
  return lv && repr_may_hold_string(c, lv->type);
}

/* ---- --dump-repr (#7501) ----
   One line per slot with the representation chosen for it, sorted, so the
   dumps two compilers give for one program can be diffed. A slot that
   became a shared handle or a box, or left a by-value layout, costs at run
   time without changing any output (#7482), and this is where it shows.
   Locals, parameters, globals and constants are LocalVars and read through
   repr_of_slot. An ivar, a class variable and a method's value are not:
   repr_of_ivar, repr_of_cvar and repr_of_ret read their own flags by the
   same rules. The dump only reads. It is taken once the
   analysis is final and printed once the compile has passed, so a program
   codegen refuses fails as a compile does; no C is written. */
int g_dump_repr = 0;

static const char *repr_kind_name(int k) {
  static const char *const names[] = {
    "none", "scalar", "opt", "struct", "vobj", "ptr", "boxed",
  };
  return k >= 0 && k <= RK_BOXED ? names[k] : "?";
}

/* an ivar's slot: an Integer or Float one keeps its nil in its nil byte
   (ivar_has_nilbit) when some write can leave nil in it, or when it can be
   read before any write (initialize does not write it, Class#allocate
   makes the object), which its reads box nil-aware (box_nullable_arg) */
Repr repr_of_ivar(const Compiler *c, int cid, int iv) {
  const ClassInfo *ci = &c->classes[cid];
  Repr r;
  memset(&r, 0, sizeof r);
  r.ty = ci->ivar_types[iv];
  r.as_ty = r.ty;
  r.narrowed = TY_UNKNOWN;
  repr_layout(&r, r.ty);
  r.handle = repr_storage_is_handle(r.ty);   /* (after the layout: see repr_of_slot) */
  r.kind = (unsigned char)repr_kind_of_type(c, r.ty);
  if (ivar_has_nilbit((Compiler *)c, cid, iv)) {
    r.kind = RK_OPT;
    r.may_nil = 1;
  }
  if (repr_may_nil(r.as_ty, nil_fact_ivar(c, cid, ci->ivars[iv]))) r.may_nil = 1;
  repr_set_class_facts(c, &r, r.ty);
  return r;
}

/* The ivar slot of an attribute assignment `obj.x = v` of one plain value
   that an attr writer makes: its holder in *out, or 0 for any other call.
   The assignment's value is v itself (the slot's String too:
   repr_write_share). */
int attr_assign_slot(Compiler *c, int id, HolderRef *out) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      nt_is_nonpos_arg_kind(nt_kind(nt, argv[0])))
    return 0;
  TyKind rt = repr_as_ty(c, recv);
  size_t ln = strlen(name);
  const char *ivn = NULL;
  char base[256];
  if (ln - 1 >= sizeof base) return 0;
  memcpy(base, name, ln - 1);
  base[ln - 1] = '\0';
  /* a boxed receiver is dispatched on its class
     (emit_boxed_writer_arms); where one class has the writer, an attr
     writer or a Struct member, the slot is that class's */
  if ((ty_is_untyped(rt))) {
    int wmi, wcls;
    if (cplan_boxed_writer_defs(c, id, name, base, &wmi, &wcls) != 1 || wmi >= 0) return 0;
    ivn = ivar_name_of(base);
    return holder_ivar_named(c, wcls, ivn, IVS_INST | IVS_CLASS, out);
  }
  if (!ty_is_object(rt)) return 0;
  int defc;
  if (!cplan_attr_writer_field(c, id, ty_object_class(rt), base, name, &defc)) return 0;
  ivn = ivar_name_of(base);
  return holder_ivar_named(c, defc < 0 ? ty_object_class(rt) : defc, ivn, IVS_INST | IVS_CLASS, out);
}

/* Is call id an attribute assignment of one plain String to an explicit
   `def x=(v)` (one required parameter, the one method the call reaches)?
   Its value is the String the writer was handed, as the handle it is a
   name of, whatever the writer returns (call_is_setter_assign). */
int user_assign_handle(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || argv[0] < 0 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      repr_of(c, argv[0]).kind == RK_BOXED ||
      repr_as_ty(c, argv[0]) != TY_STRING)
    return 0;
  /* a boxed receiver is dispatched on its class, and its arms answer the
     handle the call was given (a safe-navigation link answers nil for a nil
     receiver) */
  TyKind rty = repr_as_ty(c, recv);
  if (ty_is_untyped(rty)) {
    /* ...when user classes have the writer, through a safe-navigation
       link or a plain one: each arm stores the handle the call holds (an
       explicit writer's parameter takes it, or its bytes; an attr writer's
       field, emit_boxed_writer_arms), every explicit writer of one plain
       parameter. One attr writer or Struct member alone is
       attr_assign_slot's. */
    const char *wn = nt_str(nt, id, "name");
    size_t wl = wn ? strlen(wn) : 0;
    char base[256];
    int mi, wcls;
    if (wl < 2 || wl - 1 >= sizeof base) return 0;
    memcpy(base, wn, wl - 1);
    base[wl - 1] = '\0';
    int found = cplan_boxed_writer_defs(c, id, wn, base, &mi, &wcls);
    if (found == 0 || (found == 1 && mi < 0)) return 0;
    return cplan_boxed_writer_plain_one_param(c, id, wn);
  }
  if (!ty_is_object(rty)) return 0;
  const CallPlan p = cplan_user(c, id);
  if (p.dispatch != CP_DIRECT || p.mi < 0) return 0;
  const Scope *m = &c->scopes[p.mi];
  return m->nparams == 1 && m->rest_idx < 0 && m->kwrest_idx < 0 && !m->blk_param;
}

/* Is call id an attribute assignment of one plain String to a native class's
   binding that keeps its argument (`native_share ... "keeps"`: StringIO#string=),
   where handle-backed String representation shares the String the object keeps? Its value
   is the String the binding was handed, as the handle it is a name of (the
   binding's handle form answers that handle). The binding, or NULL. */
const NativeMethod *native_assign_keeps(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = call_args(nt, id, &argc);
  if (recv < 0 || argc != 1 || nt_ref(nt, id, "block") >= 0 || !call_is_setter_assign(nt, id) ||
      repr_of(c, argv[0]).kind == RK_BOXED || repr_as_ty(c, argv[0]) != TY_STRING)
    return NULL;
  TyKind rty = repr_as_ty(c, recv), at = repr_as_ty(c, argv[0]);
  if (!ty_is_object(rty)) return NULL;
  /* (a class that has no binding that keeps its argument is the common answer) */
  int nk = comp_native_answer_class(c, ty_object_class(rty), nt_str(nt, id, "name"));
  if (nk < 0 || !c->classes[nk].native_share_keeps) return NULL;
  int nm = comp_native_method_find_typed(c, nk, nt_str(nt, id, "name"), 1, 0, &at);
  const NativeMethod *m = nm >= 0 ? &c->native_methods[nm] : NULL;
  return m && m->kind == 0 && (m->share & NSH_KEEPS) && m->share_csym && !m->rest && m->nargs == 1 ? m : NULL;
}

/* The ivar an InstanceVariableReadNode / write names, by holder_ivar_side:
   the object's field of class `*cid` (kind 1), or the class-level /
   top-level static civ_C_x (kind 2); 0 when the class has no such slot. */
int ivar_node_slot(Compiler *c, int node, int *cid, int *iv) {
  *cid = *iv = -1;
  const char *nm = nt_str(c->nt, node, "name");
  int k, side = nm ? holder_ivar_side(c, node, &k) : 0;
  if (!side) return 0;
  /* an object's field: its class's own, or, for an instance_eval
     receiver, the nearest class above it that lays the name out */
  if (side == IVS_INST) {
    for (; k >= 0; k = c->classes[k].parent) {
      HolderRef h;
      if (holder_ivar_slot(c, k, nm, IVS_INST, &h)) { *cid = k; *iv = h.idx; return 1; }
    }
    return 0;
  }
  HolderRef h;
  if (!holder_ivar_slot(c, k, nm, IVS_CLASS, &h)) return 0;
  *cid = k; *iv = h.idx;
  return 2;
}

/* a class variable's slot, as an ivar's: an Integer or Float one some
   write leaves nil in is an oint (cvar_is_oint) */
static ReprKind repr_cvar_kind(const Compiler *c, int cid, int idx) {
  const ClassInfo *ci = &c->classes[cid];
  TyKind t = ci->cvar_types[idx];
  if (cvar_is_oint((Compiler *)c, cid, idx)) return RK_OPT;
  return repr_kind_of_type(c, t);
}
/* A class variable has no nil fact (analyze_nil.c keeps
   one per ivar): a pointer one may be nil (repr_may_nil), as nil_fact_ivar
   answers for an ivar it has none for. */
Repr repr_of_cvar(const Compiler *c, int cid, int idx) {
  const ClassInfo *ci = &c->classes[cid];
  Repr r;
  memset(&r, 0, sizeof r);
  r.ty = ci->cvar_types[idx];
  r.as_ty = r.ty;
  r.narrowed = r.elem = r.key = r.val = TY_UNKNOWN;
  repr_layout(&r, r.ty);
  r.handle = r.as_ty == TY_STRING;   /* (after the layout: see repr_of_slot) */
  r.kind = (unsigned char)repr_cvar_kind(c, cid, idx);
  if (r.kind == RK_OPT) r.may_nil = 1;
  if (repr_may_nil(r.as_ty, 1)) r.may_nil = 1;
  repr_set_class_facts(c, &r, r.ty);
  return r;
}

/* A heterogeneous receiver switch joins builtin and user arms in the
   universal representation. Its caller reads the selected String object. */
TyKind repr_poly_result_slot(TyKind result) {
  return result == TY_STRING ? TY_POLY : result;
}

Repr repr_result_slot(Compiler *c, int id, TyKind ret, int handle, const Scope *callee) {
  Repr r = {0};
  r.ty = ret;
  r.as_ty = ret;
  r.narrowed = TY_UNKNOWN;
  repr_layout(&r, r.as_ty);
  r.handle = ret == TY_STRING && handle;
  r.kind = (unsigned char)repr_kind_of_type(c, r.as_ty);
  if (oint_kind(ret) && ((callee && method_ret_is_oint(callee)) || (id >= 0 && repr_opt_producer(c, id)))) {
    r.kind = RK_OPT;
    r.opt_producer = 1;
    r.may_nil = 1;
  }
  if ((r.kind == RK_PTR || r.kind == RK_VOBJ || ret == TY_SYMBOL) &&
      repr_may_nil(ret, id < 0 || (nil_fact_tracked(ret) && nil_fact_node(c, id))))
    r.may_nil = 1;
  repr_set_class_facts(c, &r, r.as_ty);
  return r;
}

Repr repr_dispatch_slot(Compiler *c, int id, TyKind ret, int handle) {
  /* A void switch still declares a dummy temp for its statement expression. */
  Repr r = is_scalar_ret(ret) ? repr_result_slot(c, id, ret, handle, NULL)
                             : repr_result_slot(c, -1, TY_INT, 0, NULL);
  r.ty = ret;
  return r;
}

TyKind repr_method_ret_ty(const Scope *sc) {
  /* An initializer called for its effects has no C result, even when
     its last Ruby expression is a String. A super whose caller consumes
     the value has already marked its target init_value. */
  if (!sc->init_value && scope_is_initialize(sc)) return TY_VOID;
  /* (and so is a method whose value no route reads, an_unread_returns) */
  if (sc->ret_unread) return TY_VOID;
  return sc->ret;
}

int repr_method_ret_is_handle(const Scope *sc) {
  return repr_method_ret_ty(sc) == TY_STRING;
}

int method_is_void(const Scope *s) {
  return !is_scalar_ret(repr_method_ret_ty(s));
}

/* A method's Integer or Float return that can be nil (the analysis's
   ret_nullable_int, an RBS `Integer?`) is an sp_oint / sp_ofloat. */
int method_ret_is_oint(const Scope *s) {
  return s && (s->ret_nullable_int || s->ret_rbs_nilable) && oint_kind(repr_method_ret_ty(s));
}

static int class_method_self_by_value(const Compiler *c, int cls_id, int mi) {
  if (cls_id < 0 || cls_id >= c->nclasses || !c->classes[cls_id].is_value_type) return 0;
  if (mi < 0) return 1;
  if (mi >= c->nscopes) return 0;
  const Scope *s = &c->scopes[mi];
  return s->name && !is_initialize_name(s->name);
}

/* Does instance method s of a by-value class take self by value: every one but
   an initialize, which keeps a pointer to populate the fields during
   construction (its version entry, which forwards to the versions, too). */
int scope_takes_self_by_value(const Compiler *c, const Scope *s) {
  if (!s || s->is_cmethod || s->class_id < 0) return 0;
  return class_method_self_by_value(c, s->class_id, (int)(s - c->scopes));
}

ScopeSelfKind repr_self_kind_for(const Compiler *c, int cls_id, int mi) {
  if (cls_id < 0 || cls_id >= c->nclasses) return SA_SELF_NONE;
  const char *cn = c->classes[cls_id].c_name;
  const char *rn = c->classes[cls_id].name;
  if (cls_id == comp_core_class(c, CORE_STRING)) return g_string_self_boxed ? SA_SELF_BOXED : SA_SELF_STRBUF;
  if (cn && is_string_class_name(cn)) return SA_SELF_STR_BYTES;
  if (cn && sp_streq(cn, "Integer")) return SA_SELF_INT;
  if (cn && sp_streq(cn, "Float")) return SA_SELF_FLOAT;
  if (cn && sp_streq(cn, "Symbol")) return SA_SELF_SYM;
  if (cn && sp_streq(cn, "NilClass")) return SA_SELF_NIL;
  if (cn && is_boolean_class_name(cn)) return SA_SELF_BOOL;
  if (repr_class_is_boxed_self(c, cls_id)) return SA_SELF_BOXED;
  if (cn && sp_streq(cn, "Range")) return SA_SELF_RANGE;
  if (cn && sp_streq(cn, "Time")) return SA_SELF_TIME;
  if (rn && sp_streq(rn, "Regexp")) return SA_SELF_REGEX;
  if (cn && sp_streq(cn, "Thread")) return SA_SELF_THREAD;
  if (cn && sp_streq(cn, "Fiber")) return SA_SELF_FIBER;
  if (rn && sp_streq(rn, "Random")) return SA_SELF_RANDOM;
  if (rn && is_exc_name(rn)) return SA_SELF_EXC;
  if (io_family_class((Compiler *)c, cls_id)) return SA_SELF_IO;
  if (cn && sp_streq(cn, "Class")) return SA_SELF_CLASS;
  if (class_method_self_by_value(c, cls_id, mi)) return SA_SELF_VOBJ;
  return SA_SELF_PTR;
}

ScopeParams repr_scope_params(const Compiler *c, int si) {
  ScopeParams sp;
  memset(&sp, 0, sizeof sp);
  if (!c || si < 0 || si >= c->nscopes) return sp;
  const Scope *s = &c->scopes[si];
  int has_block_node = 0, has_destruct = 0;
  int pn = -1;
  if (s->def_node >= 0) {
    if (nt_kind(c->nt, s->def_node) == NK_CallNode) {
      int blk = nt_ref(c->nt, s->def_node, "block");
      int bpn = blk >= 0 ? nt_ref(c->nt, blk, "parameters") : -1;
      if (bpn >= 0 && nt_kind(c->nt, bpn) == NK_BlockParametersNode)
        pn = nt_ref(c->nt, bpn, "parameters");
    } else {
      pn = nt_ref(c->nt, s->def_node, "parameters");
    }
  }
  if (pn >= 0 && nt_kind(c->nt, pn) == NK_ParametersNode) {
    const int *rq = nt_arr(c->nt, pn, "requireds", &sp.nreq);
    nt_arr(c->nt, pn, "optionals", &sp.nopt);
    nt_arr(c->nt, pn, "posts", &sp.npost);
    nt_arr(c->nt, pn, "keywords", &sp.nkw);
    sp.has_rest = nt_ref(c->nt, pn, "rest") >= 0;
    sp.has_kwrest = nt_ref(c->nt, pn, "keyword_rest") >= 0;
    has_block_node = nt_ref(c->nt, pn, "block") >= 0;
    if (sp.nopt == 0 && sp.npost == 0 && sp.nkw == 0 &&
        !sp.has_rest && !sp.has_kwrest && !has_block_node) {
      for (int i = 0; i < sp.nreq; i++)
        if (nt_kind(c->nt, rq[i]) != NK_RequiredParameterNode) { has_destruct = 1; break; }
    }
  }
  sp.plain_positional = (s->def_node >= 0 && s->rest_idx < 0 && s->kwrest_idx < 0 &&
                         sp.nopt == 0 && sp.npost == 0 && sp.nkw == 0 &&
                         !sp.has_rest && !sp.has_kwrest && !has_block_node &&
                         !has_destruct && sp.nreq == s->nparams);
  return sp;
}

ScopeAbi repr_scope_abi(Compiler *c, int si) {
  ScopeAbi abi;
  memset(&abi, 0, sizeof abi);
  abi.ret.ty = abi.ret.as_ty = TY_UNKNOWN;
  if (!c || si < 0 || si >= c->nscopes) return abi;
  Scope *s = &c->scopes[si];
  abi.ret = repr_of_ret(c, s);
  abi.ret_void = !is_scalar_ret(abi.ret.as_ty);
  abi.has_blk_param = (unsigned)(s->blk_param && s->blk_param[0] && !s->yields);
  abi.params = repr_scope_params(c, si);
  if (s->is_cmethod) {
    if (cmethod_takes_self_cls(c, s)) {
      abi.takes_self_cls = 1;
      abi.self_kind = SA_SELF_CLS;
    }
    return abi;
  }
  if (s->class_id >= 0) {
    abi.takes_self = 1;
    abi.self_kind = repr_self_kind_for(c, s->class_id, si);
    abi.self_deref = abi.self_kind == SA_SELF_VOBJ ? "." : "->";
  }
  return abi;
}

/* a method's value: its nilable scalar (ret_nullable_int, or an RBS
   signature's `?`) is an oint */
Repr repr_of_ret(const Compiler *c, const Scope *sc) {
  Repr r;
  memset(&r, 0, sizeof r);
  r.ty = sc->ret;
  r.as_ty = repr_method_ret_ty(sc);
  r.narrowed = TY_UNKNOWN;
  repr_layout(&r, r.ty);
  r.handle = repr_method_ret_is_handle(sc);   /* after the layout, see repr_of_slot */
  r.kind = (unsigned char)repr_kind_of_type(c, r.as_ty);
  if (method_ret_is_oint(sc)) {
    r.kind = RK_OPT;
    r.may_nil = 1;
  }
  if (repr_may_nil(r.ty, sc->ret_obj_may_nil)) r.may_nil = 1;
  repr_set_class_facts(c, &r, r.ty);
  return r;
}

/* a type's name, with the class of a user object or of an object array */
static void repr_dump_ty(const Compiler *c, TyKind t, char *out, size_t n) {
  TyKind e = ty_is_obj_array(t) ? ty_array_elem(t) : t;
  if (ty_is_object(e) && ty_object_class(e) < c->nclasses)
    snprintf(out, n, "%s%s", ty_is_obj_array(t) ? "obj_array:" : "obj:",
             c->classes[ty_object_class(e)].name);
  else snprintf(out, n, "%s", ty_name(t));
}

typedef struct { char **v; int n, cap; } ReprLines;

/* where a local lives, as the dump prints it */
static const char *repr_cell_name(int cell) {
  switch ((ReprCell)cell) {
  case RC_NONE:  return "";
  case RC_HEAP:  return " cell=heap";
  }
  return " cell=?";
}

static void repr_dump_line(const Compiler *c, ReprLines *ls, const char *where, Repr r,
                           int elem_nil, int arr_or_nil) {
  char ty[256], line[1024];
  repr_dump_ty(c, r.ty, ty, sizeof ty);
  snprintf(line, sizeof line, "%s: %s ty=%s%s%s%s%s%s%s", where, repr_kind_name(r.kind), ty,
           r.handle ? " handle" : "", r.may_nil ? " may_nil" : "", r.dyn_cls ? " dyn_cls" : "",
           elem_nil ? " elem_nil" : "", arr_or_nil ? " arr_or_nil" : "",
           repr_cell_name(r.cell));
  SP_VEC_ENSURE(ls->v, ls->cap, ls->n + 1, 64);
  ls->v[ls->n++] = strdup(line);
}

/* A method's name as the dump prints it: Class#m, Class.m for a class
   method, <main> for the top level, and a mark for each copy of a method
   another scope also emits. */
static void repr_scope_label(const Compiler *c, const Scope *sc, char *out, size_t n) {
  const char *cls = sc->class_id >= 0 && sc->class_id < c->nclasses ? c->classes[sc->class_id].name : NULL;
  snprintf(out, n, "%s%s%s%s%s%s", cls ? cls : "", cls ? (sc->is_cmethod ? "." : "#") : "",
           sc->name ? sc->name : "<main>", sc->is_proc_form ? "(proc)" : "",
           sc->is_include_copy ? "(include)" : "", sc->is_extend_copy ? "(extend)" : "");
}

char *repr_dump(const Compiler *c) {
  ReprLines ls = {0};
  char where[1024], label[512];
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *sc = &c->scopes[si];
    /* a method nothing calls is not run */
    if (sc->def_node >= 0 && !sc->reachable) continue;
    repr_scope_label(c, sc, label, sizeof label);
    for (int k = 0; k < sc->nlocals; k++) {
      const LocalVar *lv = &sc->locals[k];
      if (!lv->name) continue;
      snprintf(where, sizeof where, "%s %s %s", lv->is_param ? "param" : "local", label, lv->name);
      Repr r = repr_of_slot(c, lv);
      repr_dump_line(c, &ls, where, r,
                     repr_elem_nil(r.elem, lv->nullable_int_elem & NIE_MARKED, lv->obj_elem_may_nil),
                     lv->arr_or_nil == 1 && lv->type == TY_POLY);
    }
    if (sc->def_node >= 0) {
      snprintf(where, sizeof where, "ret %s", label);
      repr_dump_line(c, &ls, where, repr_of_ret(c, sc), 0, 0);
    }
  }
  for (int cid = 0; cid < c->nclasses; cid++)
    for (int iv = 0; iv < c->classes[cid].nivars; iv++) {
      snprintf(where, sizeof where, "ivar %s %s", c->classes[cid].name, c->classes[cid].ivars[iv]);
      Repr r = repr_of_ivar(c, cid, iv);
      repr_dump_line(c, &ls, where, r, repr_ivar_elem_nil(c, cid, iv, r.elem, NIE_MARKED), 0);
    }
  for (int cid = 0; cid < c->nclasses; cid++)
    for (int cv = 0; cv < c->classes[cid].ncvars; cv++) {
      snprintf(where, sizeof where, "cvar %s %s", c->classes[cid].name, c->classes[cid].cvars[cv]);
      repr_dump_line(c, &ls, where, repr_of_cvar(c, cid, cv), 0, 0);
    }
  for (int k = 0; k < c->ngvars; k++) {
    snprintf(where, sizeof where, "gvar $%s", c->gvars[k].name);
    Repr r = repr_of_slot(c, &c->gvars[k]);
    repr_dump_line(c, &ls, where, r,
                   repr_elem_nil(r.elem, c->gvars[k].nullable_int_elem & NIE_MARKED, c->gvars[k].obj_elem_may_nil),
                   c->gvars[k].arr_or_nil == 1 && c->gvars[k].type == TY_POLY);
  }
  for (int k = 0; k < c->nconsts; k++) {
    snprintf(where, sizeof where, "const %s", c->consts[k].name);
    Repr r = repr_of_slot(c, &c->consts[k]);
    repr_dump_line(c, &ls, where, r,
                   repr_elem_nil(r.elem, c->consts[k].nullable_int_elem & NIE_MARKED, c->consts[k].obj_elem_may_nil),
                   c->consts[k].arr_or_nil == 1 && c->consts[k].type == TY_POLY);
  }
  qsort(ls.v, (size_t)ls.n, sizeof *ls.v, sp_str_ptr_cmp);
  size_t len = 1;
  for (int k = 0; k < ls.n; k++) len += strlen(ls.v[k]) + 1;
  char *out = malloc(len), *o = out;
  for (int k = 0; k < ls.n; k++) {
    size_t n = strlen(ls.v[k]);
    memcpy(o, ls.v[k], n);
    o[n] = '\n';
    o += n + 1;
    free(ls.v[k]);
  }
  *o = 0;
  free(ls.v);
  return out;
}

int repr_cell_capturable(const Compiler *c, const LocalVar *lv) {
  return lv->type == TY_INT || lv->type == TY_BOOL || lv->type == TY_SYMBOL || lv->type == TY_UNKNOWN ||
         lv->type == TY_PROC || lv->type == TY_FLOAT || lv->type == TY_POLY || cell_value_struct(lv->type) != NULL ||
         (proc_slot_is_ptr(lv->type) && !comp_ty_value_obj((Compiler *)c, lv->type));
}

/* ---- Pure slot, ivar nil-byte, and nilability queries ---- */

static int ivar_has_nilbit_own(Compiler *c, int cid, int iv);
static int ivar_has_nilbit_walk(Compiler *c, int cid, int iv);

static const int *class_family(Compiler *c, int root, int *n) {
  static const NodeTable *m_nt = NULL;
  static int m_ncls = -1;
  static unsigned m_gen = 0;
  static int *start = NULL, *members = NULL;
  if (m_nt != c->nt || m_ncls != c->nclasses || m_gen != comp_class_shape_gen()) {
    int nc = c->nclasses;
    free(start); free(members);
    start = sp_xcalloc((size_t)nc + 2, sizeof *start);
    members = sp_xmalloc(sizeof *members * (size_t)(nc > 0 ? nc : 1));
    int *roots = sp_xmalloc(sizeof *roots * (size_t)(nc > 0 ? nc : 1));
    for (int k = 0; k < nc; k++) { roots[k] = comp_class_root(c, k); start[roots[k] + 1]++; }
    for (int r = 0; r < nc; r++) start[r + 1] += start[r];
    int *fill = sp_xcalloc((size_t)nc + 1, sizeof *fill);
    for (int k = 0; k < nc; k++) members[start[roots[k]] + fill[roots[k]]++] = k;
    free(fill); free(roots);
    m_nt = c->nt; m_ncls = nc; m_gen = comp_class_shape_gen();
  }
  if (root < 0 || root >= m_ncls) { *n = 0; return NULL; }
  *n = start[root + 1] - start[root];
  return members + start[root];
}

int ivar_has_nilbit(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  if (iv < 0 || iv >= ci->nivars || !oint_kind(ci->ivar_types[iv])) return 0;
  if (!g_scopes_settled) return ivar_has_nilbit_walk(c, cid, iv);
  static signed char **memo = NULL;
  static int *memo_n = NULL, memo_ncls = -1;
  static unsigned memo_shape, memo_flush;
  if (memo_ncls != c->nclasses || memo_shape != comp_class_shape_gen() || memo_flush != ivs_flush_gen(c)) {
    for (int k = 0; k < memo_ncls; k++) free(memo[k]);
    free(memo); free(memo_n);
    memo_ncls = c->nclasses; memo_shape = comp_class_shape_gen(); memo_flush = ivs_flush_gen(c);
    memo = sp_xcalloc((size_t)(memo_ncls > 0 ? memo_ncls : 1), sizeof *memo);
    memo_n = sp_xcalloc((size_t)(memo_ncls > 0 ? memo_ncls : 1), sizeof *memo_n);
  }
  if (memo_n[cid] != ci->nivars) {
    free(memo[cid]);
    memo[cid] = sp_xmalloc((size_t)(ci->nivars > 0 ? ci->nivars : 1));
    memset(memo[cid], -1, (size_t)(ci->nivars > 0 ? ci->nivars : 1));
    memo_n[cid] = ci->nivars;
  }
  if (memo[cid][iv] >= 0) return memo[cid][iv];
  unsigned gen = ivs_flush_gen(c);
  int v = ivar_has_nilbit_walk(c, cid, iv);
  if (gen == ivs_flush_gen(c) && memo_n[cid] == ci->nivars) memo[cid][iv] = (signed char)v;
  return v;
}

static int ivar_has_nilbit_walk(Compiler *c, int cid, int iv) {
  ClassInfo *ci = &c->classes[cid];
  if (ivar_has_nilbit_own(c, cid, iv)) return 1;
  int root = comp_class_root(c, cid), nfam = 0;
  const int *fam = class_family(c, root, &nfam);
  for (int fi = 0; fi < nfam; fi++) {
    int k = fam[fi];
    if (k == cid) continue;
    ClassInfo *ck = &c->classes[k];
    if (iv >= ck->nivars || !ck->ivars[iv] || !ci->ivars[iv] || strcmp(ck->ivars[iv], ci->ivars[iv]) != 0) continue;
    if (comp_class_root(c, k) != root) continue;
    if (ivar_has_nilbit_own(c, k, iv)) return 1;
  }
  return 0;
}

/* The class whose self an `allocate` with no receiver or with self as its
   receiver, call u, runs on: in a class method of a class (`def self.x`,
   `def X.x` of the class's own, a def in its `class << self`), self is the
   class or a subclass, which class_is_allocated reaches by its parent walk.
   -1 where self may be anything else: a block between the call and its def
   (an instance_exec, a Class.new body), a module's (a copy of a module's
   method in a class is the module's), a singleton def of another object. */
static int allocate_self_class(Compiler *c, int u) {
  const NodeTable *nt = c->nt;
  /* (a copy a pass made, a subclass's of its parent's class method: the node it copies, whose class's mark covers
     the subclass) */
  for (int o, hop = 0; hop < 64 && (o = nt_clone_source(nt, u)) >= 0 && o != u; hop++) u = o;
  int r = nt_ref(nt, u, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return -1;
  Scope *s = comp_scope_of(c, u);
  if (!s || !s->is_cmethod || s->class_id < 0 || s->class_id >= c->nclasses || comp_class_is_module(c, &c->classes[s->class_id])) return -1;
  const int *par = comp_parent_map(c);
  int n = u, d = 0;
  for (; n >= 0 && d < 4096 && nt_kind(nt, n) != NK_DefNode; n = par[n], d++)
    if (nt_kind(nt, n) == NK_BlockNode || nt_kind(nt, n) == NK_LambdaNode) return -1;
  if (n < 0 || nt_kind(nt, n) != NK_DefNode) return -1;
  int dr = nt_ref(nt, n, "receiver");
  if (dr >= 0) {
    if (nt_kind(nt, dr) == NK_SelfNode) return s->class_id;
    return nt_kind(nt, dr) == NK_ConstantReadNode && const_node_class_index(c, dr) == s->class_id ? s->class_id : -1;
  }
  for (int p = par[n]; p >= 0 && d < 8192; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_SingletonClassNode) {
      int e = nt_ref(nt, p, "expression");
      return e >= 0 && nt_kind(nt, e) == NK_SelfNode ? s->class_id : -1;
    }
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_DefNode) break;
  }
  return -1;
}
static int class_is_allocated(Compiler *c, int cid) {
  static const NodeTable *memo_nt = NULL;
  static int memo_n = 0, any = 0;
  static unsigned char *named = NULL;
  const NodeTable *nt = c->nt;
  if (memo_nt != nt || memo_n != c->nclasses) {
    memo_nt = nt; memo_n = c->nclasses; any = 0;
    free(named);
    named = sp_xcalloc((size_t)(memo_n > 0 ? memo_n : 1), 1);
    int overridden = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, u) {
      const char *nm = nt_str(nt, u, "name");
      if (!nm || !is_allocate_name(nm)) continue;
      int r = nt_ref(nt, u, "receiver");
      int rc = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? const_node_class_index(c, r) : allocate_self_class(c, u);
      if (rc < 0) any = 1;
      else if (cplan_own_allocate(c, u, rc)) overridden = 1;
      else named[rc] = 1;
    }
    static const NodeKind supers[] = { NK_SuperNode, NK_ForwardingSuperNode };
    for (int i = 0; overridden && !any && i < 2; i++) NT_FOREACH_KIND(nt, supers[i], u) {
      if (!allocate_super_reaches_class(c, u)) continue;
      Scope *sc = comp_scope_of(c, u);
      if (sc && sc->class_id >= 0 && sc->class_id < memo_n) named[sc->class_id] = 1;
    }
  }
  if (any) return 1;
  for (int k = cid, hop = 0; k >= 0 && hop < c->nclasses; k = c->classes[k].parent, hop++)
    if (named[k]) return 1;
  return 0;
}

static int ivar_has_nilbit_own(Compiler *c, int cid, int iv) {
  if (cid < 0 || cid >= c->nclasses) return 0;
  ClassInfo *ci = &c->classes[cid];
  if (!comp_ivar_on(ci, iv, IVS_INST) || !oint_kind(ci->ivar_types[iv])) return 0;
  if (ci->ivar_nullable_int && ci->ivar_nullable_int[iv]) return 1;
  if (class_is_allocated(c, cid)) return 1;
  if ((ci->is_struct || ci->is_data) && iv < ci->nmembers) return 0;
  if (c->pres.seen && ci->presence_family > 0 && ivs_kind(c, cid, ci->ivars[iv]) == 1) return 1;
  return !ivar_assigned_in_initialize(c, cid, ci->ivars[iv]);
}

typedef struct { int *map; int n; int count; } NilByteMap;
static const NilByteMap *class_nilbyte_map(Compiler *c, int cid) {
  static NilByteMap *memo = NULL;
  static int memo_n = -1;
  static const Compiler *memo_c = NULL;
  static const NilByteMap none = { NULL, 0, 0 };
  if (cid < 0 || cid >= c->nclasses) return &none;
  if (memo_n != c->nclasses || memo_c != c) {
    if (memo) for (int i = 0; i < memo_n; i++) free(memo[i].map);
    free(memo);
    memo_n = c->nclasses; memo_c = c;
    memo = sp_xcalloc((size_t)(memo_n > 0 ? memo_n : 1), sizeof(NilByteMap));
    for (int i = 0; i < memo_n; i++) memo[i].count = -1;
  }
  int root = comp_class_root(c, cid);
  NilByteMap *m = &memo[root];
  if (m->count >= 0) return m;
  int nmem = 0;
  const int *mem = class_family(c, root, &nmem);
  int maxn = 0;
  for (int j = 0; j < nmem; j++)
    if (c->classes[mem[j]].nivars > maxn) maxn = c->classes[mem[j]].nivars;
  m->n = maxn;
  m->map = sp_xmalloc(sizeof(int) * (size_t)(maxn > 0 ? maxn : 1));
  for (int iv = 0; iv < maxn; iv++) m->map[iv] = -1;
  int count = 0;
  for (int iv = 0; iv < maxn; iv++) {
    for (int j = 0; j < nmem; j++) {
      int k = mem[j];
      if (iv >= c->classes[k].nivars) continue;
      if (ivar_has_nilbit(c, k, iv)) { m->map[iv] = count++; break; }
    }
  }
  m->count = count;
  return m;
}
int ivar_nilbit_index(Compiler *c, int cid, int iv) {
  const NilByteMap *m = class_nilbyte_map(c, cid);
  return iv >= 0 && iv < m->n ? m->map[iv] : -1;
}
int class_nilbyte_count(Compiler *c, int cid) { return class_nilbyte_map(c, cid)->count; }

int ivar_read_slot_is_oint(Compiler *c, int node) {
  int cid, iv;
  int kind = ivar_node_slot(c, node, &cid, &iv);
  if (kind == 1) return ivar_has_nilbit(c, cid, iv);
  if (kind == 2) return civ_is_oint(c, cid, iv);
  return 0;
}

TyKind cg_natural_type(Compiler *c, int id) {
  an_pure_read_begin();
  TyKind t = infer_uncached(c, id);
  an_pure_read_end();
  return t;
}

int ivar_value_carries_nil(Compiler *c, TyKind t, int v) {
  Repr r = repr_of(c, v);
  return repr_has_opt(c, v) || r.kind == RK_BOXED || ty_is_nil_or_void(r.as_ty) ||
         r.as_ty == TY_UNKNOWN || (oint_kind(r.as_ty) && r.as_ty != t);
}

int node_may_be_nil(Compiler *c, int node) {
  if (node < 0) return 0;
  int slot = view_slot_for(node);
  if (slot >= 0 && !(g_argov.flag[slot] & ARGOV_OINT)) return 0;
  if (nt_kind(c->nt, node) == NK_NilNode) return 1;
  TyKind t = repr_as_ty(c, node);
  if (t == TY_NIL) return 1;
  if (!oint_kind(t)) return 0;
  if (slot >= 0) return nullable_int_value(c, node);
  return repr_of(c, node).opt_producer && nullable_int_value(c, node);
}

int sb_shadowed_reader(const Compiler *c, int node) {
  return view_str_shadow(c, node) != 0;
}

static int jump_may_be_nil(const NodeTable *nt, int jump, void *ud) {
  int a = nt_ref(nt, jump, "arguments"), an = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  return an == 0 || (an == 1 && node_may_be_nil((Compiler *)ud, av[0]));
}
int block_jump_may_be_nil(Compiler *c, int body, unsigned kind) {
  return vp_each_jump(c->nt, body, kind, jump_may_be_nil, c);
}

int attr_orw_slot(Compiler *c, int id, HolderRef *out) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  int recv = nt_ref(nt, id, "receiver");
  const char *attr = nt_str(nt, id, "name");
  if ((k != NK_CallOrWriteNode && k != NK_CallAndWriteNode) || recv < 0 || !attr || nt_ref(nt, id, "value") < 0) return 0;
  TyKind rt = repr_as_ty(c, recv);
  const char *ivn = NULL;
  char wn[300];
  if (!ty_is_object(rt) || (size_t)snprintf(wn, sizeof wn, "%s=", attr) >= sizeof wn) return 0;
  int rc = ty_object_class(rt);
  if (!call_attr_target(c, -1, rc, attr, 0, NULL) || !call_attr_target(c, -1, rc, attr, CT_WRITER, NULL))
    return 0;
  if (!comp_ignore_visibility(c, id) && (method_vis_for_caller(c, id, rc, attr) != SP_VIS_PUBLIC ||
                                        method_vis_for_caller(c, id, rc, wn) != SP_VIS_PUBLIC))
    return 0;
  ivn = ivar_name_of(attr);
  return holder_ivar_named(c, rc, ivn, IVS_INST | IVS_CLASS, out);
}

/* The nonblocking fill row, with its optional exception keyword. The
   output buffer occupies the same positional slot in both result forms. */
int io_read_nonblock_outbuf(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *name = nt_str(nt, id, "name");
  if (!is_nonblock_io(name) || io_output_buffer_pos(name) != 1) return 0;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  if (argc < 2 || nt_kind(nt, argv[1]) == NK_KeywordHashNode) return 0;
  if (argc == 3 && nt_kind(nt, argv[2]) == NK_KeywordHashNode) {
    int nk = 0;
    nt_arr(nt, argv[2], "elements", &nk);
    if (nk != 1 || kwh_lookup(nt, argv[2], "exception") < 0) return 0;
  }
  else if (argc != 2) return 0;
  if (recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_argv_has_splat(nt, argv, argc)) return 0;
  Repr rr = repr_of(c, recv);
  if (rr.as_ty != TY_IO && rr.kind != RK_BOXED) return 0;
  /* Native classes can also define this method in Ruby (StringIO).
     Those arms are not included in cplan_targets. */
  if (rr.kind == RK_BOXED && cplan_boxed_own_arm(c, name, argc)) return 0;
  int targets[CPT_MAX];
  return g_arm.builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0;
}

/* A native IO fill row answers its supplied String or a new String
   when its buffer argument is nil. */
int strbuf_io_outbuf(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return -1;
  const char *name = nt_str(nt, id, "name");
  int ob = io_output_buffer_pos(name);
  if (ob < 0) return -1;
  if (is_nonblock_io(name)) return io_read_nonblock_outbuf(c, id) ? ob : -1;
  int recv = nt_ref(nt, id, "receiver"), argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  if (recv < 0 || argc != ob + 1 || nt_ref(nt, id, "block") >= 0 || nt_argv_has_splat(nt, argv, argc)) return -1;
  Repr rr = repr_of(c, recv);
  if (rr.as_ty != TY_IO && rr.kind != RK_BOXED) return -1;
  int targets[CPT_MAX];
  if (rr.kind == RK_BOXED && !g_arm.builtin_arm && cplan_boxed_own_arm(c, name, argc)) return -1;
  return g_arm.builtin_arm || cplan_targets(c, id, targets, CPT_MAX) == 0 ? ob : -1;
}

int implicit_self_reader_cid(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || nt_ref(nt, id, "receiver") >= 0) return -1;
  Scope *self = comp_scope_of(c, id);
  int ie_cid = sp_be_ie_class_id();
  if (!self || (self->is_cmethod && ie_cid < 0)) return -1;
  int emit_cid = sp_be_emitting_class_id();
  int dispatch_cid = (ie_cid >= 0) ? ie_cid
                   : (emit_cid >= 0) ? emit_cid : self->class_id;
  if (dispatch_cid < 0) return -1;
  if (!call_attr_target(c, id, dispatch_cid, name, 0, NULL)) return -1;
  return dispatch_cid;
}

int sn_guard_pending(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (sp_be_sn_skip() == id) return 0;
  if (!nt_safe_nav(nt, id)) return 0;
  int recv0 = nt_ref(nt, id, "receiver");
  if (recv0 < 0) return 0;
  int src = an_lazy_sn_guard_src(c, id);
  int recv = src >= 0 ? src : recv0;
  Repr rr = repr_of(c, recv);
  if (rr.kind == RK_BOXED) return 1;
  TyKind rt = rr.as_ty;
  for (int k = id; src < 0 && k >= 0 && nt_kind(nt, k) == NK_CallNode; k = nt_ref(nt, k, "receiver"))
    if (nt_name_is(nt, k, SYM_LAZY)) return 0;
  if ((ty_is_object(rt) && rr.kind != RK_VOBJ) || ty_is_string(rt) ||
      ((ty_is_int_or_float(rt)) && repr_has_opt(c, recv)) ||
      ty_is_array(rt) || ty_is_hash(rt) || rt == TY_BIGINT ||
      rt == TY_PROC || rt == TY_CURRY || rt == TY_METHOD || rt == TY_IO ||
      rt == TY_TIME || rt == TY_FIBER || rt == TY_MATCHDATA ||
      rt == TY_REGEX || rt == TY_EXCEPTION || rt == TY_RANDOM || (rt == TY_CLASS && node_may_be_null_nil(c, recv)))
    return 1;
  while (nt_kind(nt, recv) == NK_ParenthesesNode) {
    int body = nt_ref(nt, recv, "body"), bn = 0;
    const int *bv = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (!bv || bn < 1) break;
    recv = bv[bn - 1];
  }
  return nt_kind(nt, recv) == NK_CallNode && sn_guard_pending(c, recv);
}

TyKind yield_site_type(Compiler *c, int node) {
  TyKind u = repr_as_ty(c, node);
  const NodeTable *nt = c->nt;
  int blk_id = sp_be_yield_block_id();
  if (node < 0 || nt_kind(nt, node) != NK_YieldNode || blk_id < 0) return u;
  { TyKind vt; if (sp_be_view_type_top(node, &vt)) return vt; }
  int body = nt_ref(nt, blk_id, "body");
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return u;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  if (!st || n <= 0) return u;
  switch (nt_kind(nt, st[n - 1])) {
    case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
    case NK_BeginNode: case NK_NextNode: case NK_BreakNode: case NK_ReturnNode:
    case NK_RescueModifierNode: case NK_StatementsNode:
      return u;
    default: break;
  }
  TyKind t = repr_as_ty(c, st[n - 1]);
  return (ty_is_nil_void_or_unknown(t)) ? u : t;
}

TyKind store_value_kind(Compiler *c, int node) {
  if (node < 0) return TY_UNKNOWN;
  TyKind t = yield_site_type(c, node);
  if (t == TY_UNKNOWN && nt_kind(c->nt, node) == NK_ParenthesesNode) {
    int in = nt_paren_single(c->nt, node);
    if (in != node) return store_value_kind(c, in);
  }
  NodeKind k = nt_kind(c->nt, node);
  if (t == TY_UNKNOWN && (k == NK_ArrayNode || k == NK_HashNode)) {
    int n = 0;
    nt_arr(c->nt, node, "elements", &n);
    if (n == 0 && k == NK_HashNode) return TY_STR_POLY_HASH;
    TyKind fn_rt = sp_be_fn_ret_type();
    if (n == 0) return ty_is_array(fn_rt) && array_kind(fn_rt) ? fn_rt : TY_INT_ARRAY;
  }
  return t;
}
