/* codegen_call_poly.c -- boxed-receiver (poly) call arms and method dispatch
   helpers (emit_poly_builtin_method, emit_poly_method_dispatch, pd_hoist*,
   and supporting pre-arm/default emitters), split out of codegen_call.c. */

/* memmem: glibc before 2.38 declares it only for _GNU_SOURCE */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define SP_CODEGEN_ALLOW_CALL_TARGET
#define SP_CODEGEN_ALLOW_NODE_MUT
#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "repr.h"

static void emit_boxed_array_read(Compiler *c, int id, int receiver, const char *name, int count_node,
                                  const char *fn, BopEmit op, int default_count, Buf *b) {
  int array_only = op == BOPE_BOXED_ARRAY_ONLY;
  /* last(n) with a count typed Bignum: the Integer Range's emptiness and a
     Float Range's iteration are asked before the count is converted, as
     CRuby does (sp_poly_arr_last_n_big) */
  int big_count = count_node >= 0 && !array_only && sp_streq(fn, "sp_poly_arr_last_n") &&
                  repr_of(c, count_node).kind != RK_BOXED && repr_as_ty(c, count_node) == TY_BIGINT;
  if (big_count) fn = "sp_poly_arr_last_n_big";
  /* Check and root the receiver before converting a nullable or boxed count.
     The conversion may raise or call the program's to_int. */
  int hold = array_only || (count_node >= 0 &&
                          (repr_has_opt(c, count_node) || repr_of(c, count_node).kind == RK_BOXED));
  int held = hold ? ++g_tmp : -1;
  int has_count_view = 0;
  ViewMark count_mark = {0};
  Buf call = {0};
  Buf recv = {0};
  emit_expr(c, receiver, &recv);
  const char *receiver_text = recv.p ? recv.p : "sp_box_nil()";
  if (hold) buf_printf(&call, "({ sp_RbVal _t%d = ", held);
  else buf_printf(&call, "%s(", fn);
  if (array_only) {
    buf_printf(&call, "%s; SP_GC_ROOT_RBVAL(_t%d); ", receiver_text, held);
    /* Ruby evaluates the raw count before looking up the method. Hold it
       here so even a lone scalar-producing expression runs before the
       guard. The checked Integer conversion below reads the held value. */
    int splat = count_node >= 0 && nt_kind(c->nt, count_node) == NK_SplatNode;
    int operand = splat ? nt_ref(c->nt, count_node, "expression") : count_node;
    if (operand >= 0) {
      Buf *saved_pre = g_pre;
      g_pre = &call;
      int temp = ++g_tmp;
      if (splat) {
        Buf items = {0};
        emit_splat_operand_array(c, operand, &items);
        emit_root_rbvalf(&call, temp, " ", "sp_box_poly_array(%s)", items.p);
        free(items.p);
      }
      else temp = hold_operand(c, operand, TY_POLY, 1, temp, 1, " ", &call);
      g_pre = saved_pre;
      count_mark = view_bind_typed_temp(c, operand, temp, TY_POLY);
      has_count_view = 1;
    }
    buf_printf(&call, "if (!sp_poly_face_array_ok(_t%d)) sp_raise_poly_nomethod(\"%s\", _t%d); %s(_t%d",
               held, name, held, fn, held);
  }
  else {
    buf_puts(&call, "sp_poly_enum_chk(");
    if (op == BOPE_BOXED_ARRAY_OR_RANGE)
      buf_printf(&call, "sp_poly_ary_chk(%s, \"%s\", 1)", receiver_text, name);
    else buf_puts(&call, receiver_text);
    buf_printf(&call, ", \"%s\")", name);
  }
  free(recv.p);
  if (hold && !array_only) buf_printf(&call, "; SP_GC_ROOT_RBVAL(_t%d); %s(_t%d", held, fn, held);
  if (count_node >= 0) {
    Buf count = {0};
    if (big_count) emit_expr(c, count_node, &count);
    else emit_int_expr(c, count_node, &count);
    buf_puts(&call, ", ");
    buf_puts(&call, count.p ? count.p : "0");
    free(count.p);
  }
  else if (default_count) buf_puts(&call, ", 1");
  if (has_count_view) view_unwind(count_mark);
  buf_puts(&call, hold ? "); })" : ")");
  emit_unbox_text(c, repr_as_ty(c, id), call.p, b);
  free(call.p);
}

int emit_op_boxed_array_count(Compiler *c, const BopCtx *x, Buf *b) {
  if (cplan_boxed_own_arm(c, x->name, x->argc)) return 0;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  emit_boxed_array_read(c, x->id, x->recv, x->name, argc ? argv[0] : -1,
                        x->op->arg, x->op->emit, x->op->argc_max > 0, b);
  return 1;
}

/* builtin methods on a poly receiver the runtime answers by the value it holds: inject / reduce(:op), the Array reductions and slices, values_at, Fiber's resume / transfer / raise, Queue's enq / deq */
/* An argument of a boxed sync call into the boxed temp _t<tn>, rooted,
   with what it hoists placed here, after the receiver's temp, rather than
   ahead of the whole statement (emit_poly_arg_temp's capture) */
static void poly_sync_arg_after_recv(Compiler *c, int node, int tn, Buf *mv) {
  Buf pre = {0}, val = {0};
  Buf *sv_pre = g_pre;
  if (subtree_has_side_effect(c, node)) g_pre = &pre;
  emit_boxed(c, node, &val);
  g_pre = sv_pre;
  buf_drain_to(&pre, mv);
  emit_root_rbval(mv, tn, val.p, " ");
  free(val.p);
}

typedef enum {
  PBM_NONE = 0,
  PBM_SUM,
  PBM_SAMPLE,
  PBM_VALUES_AT,
  PBM_THREAD_TLS,
  PBM_FIBER_PASS,
  PBM_FIBER_RAISE,
  PBM_ZERO_DIRECT,
  PBM_QUEUE_DEQ,
  PBM_QUEUE_ENQ,
  PBM_QUEUE_NUM_WAITING,
  PBM_QUEUE_SET_MAX,
  PBM_SYNC_ZERO,
  PBM_MUTEX_SLEEP,
  PBM_CONDVAR_WAIT
} PolyBuiltinKind;

enum {
  PBMF_BOOL    = 1 << 0,
  PBMF_TLS_SET = 1 << 1
};

typedef struct {
  const char *name;
  PolyBuiltinKind kind;
  const char *fn;
  unsigned char flags;
} PolyBuiltinRow;

static const PolyBuiltinRow *poly_builtin_lookup(const char *m) {
  static const PolyBuiltinRow T[] = {
    /* Array / Enumerable reductions and slices */
    {"sum",                 PBM_SUM,               "sp_poly_sum",                0},
    {"min",                 PBM_ZERO_DIRECT,       "sp_poly_min",                0},
    {"max",                 PBM_ZERO_DIRECT,       "sp_poly_max",                0},
    {"first",               PBM_ZERO_DIRECT,       "sp_poly_first",              0},
    {"last",                PBM_ZERO_DIRECT,       "sp_poly_last",               0},
    {"sample",              PBM_SAMPLE,            "sp_poly_sample",             0},
    {"values_at",           PBM_VALUES_AT,         NULL,                         0},
    /* Thread TLS */
    {"thread_variable_get", PBM_THREAD_TLS,        NULL,                         0},
    {"thread_variable?",    PBM_THREAD_TLS,        NULL,                         0},
    {"thread_variable_set", PBM_THREAD_TLS,        NULL,                         PBMF_TLS_SET},
    /* Fiber / Thread lifecycle and transfer */
    {"resume",              PBM_FIBER_PASS,        "sp_Fiber_resume_n",          0},
    {"transfer",            PBM_FIBER_PASS,        "sp_Fiber_transfer_n",        0},
    {"raise",               PBM_FIBER_RAISE,       NULL,                         0},
    {"value",               PBM_ZERO_DIRECT,       "sp_poly_fiber_value",        0},
    {"join",                PBM_ZERO_DIRECT,       "sp_poly_fiber_join",         0},
    {"alive?",              PBM_ZERO_DIRECT,       "sp_poly_fiber_alive",        PBMF_BOOL},
    {"status",              PBM_ZERO_DIRECT,       "sp_poly_thread_status",      0},
    {"report_on_exception", PBM_ZERO_DIRECT,       "sp_poly_thread_report",      PBMF_BOOL},
    {"abort_on_exception",  PBM_ZERO_DIRECT,       "sp_poly_thread_abort",       PBMF_BOOL},
    {"kill",                PBM_ZERO_DIRECT,       "sp_poly_thread_kill",        0},
    {"exit",                PBM_ZERO_DIRECT,       "sp_poly_thread_exit",        0},
    {"terminate",           PBM_ZERO_DIRECT,       "sp_poly_thread_terminate_m", 0},
    {"blocking?",           PBM_ZERO_DIRECT,       "sp_poly_fiber_blocking",     PBMF_BOOL},
    /* Queue / SizedQueue */
    {"deq",                 PBM_QUEUE_DEQ,         "sp_poly_queue_deq",          0},
    {"enq",                 PBM_QUEUE_ENQ,         "sp_poly_queue_enq",          0},
    {"num_waiting",         PBM_QUEUE_NUM_WAITING, "sp_poly_queue_num_waiting",  0},
    {"max=",                PBM_QUEUE_SET_MAX,     NULL,                         0},
    /* Mutex / Monitor / ConditionVariable */
    {"lock",                PBM_SYNC_ZERO,         "sp_poly_mutex_lock",         0},
    {"unlock",              PBM_SYNC_ZERO,         "sp_poly_mutex_unlock",       0},
    {"try_lock",            PBM_SYNC_ZERO,         "sp_poly_mutex_try_lock",     PBMF_BOOL},
    {"locked?",             PBM_SYNC_ZERO,         "sp_poly_mutex_locked",       PBMF_BOOL},
    {"mon_owned?",          PBM_SYNC_ZERO,         "sp_poly_mutex_mon_owned",    PBMF_BOOL},
    {"sleep",               PBM_MUTEX_SLEEP,       NULL,                         0},
    {"wait",                PBM_CONDVAR_WAIT,      NULL,                         0},
    {"signal",              PBM_SYNC_ZERO,         "sp_poly_condvar_signal",     0},
    {"broadcast",           PBM_SYNC_ZERO,         "sp_poly_condvar_broadcast",  0},
  };
  if (!m) return NULL;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].name, m)) return &T[i];
  return NULL;
}

static void emit_poly_sync_ret(Compiler *c, int id, const char *expr, int is_bool, Buf *b) {
  Repr wr = repr_of(c, id);
  if (is_bool && wr.kind == RK_BOXED) buf_printf(b, "sp_box_bool(%s)", expr);
  else if (is_bool || wr.kind == RK_BOXED) buf_puts(b, expr);
  else emit_unbox_text(c, wr.as_ty, expr, b);
}

/* raise on a boxed Fiber (or a boxed Thread read back out of a Hash's keys):
   raised in that thread answering nil, or forwarded to sp_Fiber_raise */
static int emit_poly_fiber_raise(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  if (argc > 3) return 0;
  Buf fv; memset(&fv, 0, sizeof fv);
  int tv = ++g_tmp, tf = ++g_tmp, tr = ++g_tmp;
  buf_puts(&fv, "({ "); emit_root_boxed_node(c, recv, tv, " ", &fv);
  buf_printf(&fv, "sp_RbVal _t%d; if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_THREAD) { (void)(", tr, tv, tv);
  char tt[48]; snprintf(tt, sizeof tt, "((sp_thread *)_t%d.v.p)", tv);
  emit_concurrency_raise(c, tt, argc, argv, "sp_thread", 't', "sp_Thread_raise", &fv);
  buf_printf(&fv, "); _t%d = sp_box_nil(); } else { sp_Fiber *_t%d = sp_poly_as_fiber(_t%d, \"raise\"); "
                  "SP_GC_ROOT(_t%d); _t%d = ", tr, tf, tv, tf, tr);
  char ft[32]; snprintf(ft, sizeof ft, "_t%d", tf);
  emit_concurrency_raise(c, ft, argc, argv, "sp_Fiber", 'f', "sp_Fiber_raise", &fv);
  buf_printf(&fv, "; } _t%d; })", tr);
  emit_unbox_text(c, repr_of(c, id).as_ty, fv.p, b);
  free(fv.p);
  return 1;
}

/* The send of Kernel's raise on a boxed receiver (cplan_send_kernel_fiber_split): the receiver held, a Thread's or a
   Fiber's own raise where the value is one, Kernel's for every other value. One arm runs, so each emits the arguments,
   with what they hoist ahead of it. 0 and nothing written where either arm declines. */
static int emit_kernel_fiber_split(Compiler *c, int id, int recv, const char *name, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!cplan_send_kernel_fiber_split(c, id) || nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK)) return 0;
  Buf hb = {0}, pre[2] = {{0}, {0}}, arm[2] = {{0}, {0}};
  Buf *saved_pre = g_pre;
  ViewMark vmark = view_mark();
  g_pre = &hb;
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", &hb);
  ViewMark bindings = view_bind_typed_temp(c, recv, tr, TY_POLY);
  g_pre = &pre[0];
  int ok = emit_poly_fiber_raise(c, id, recv, argc, argv, &arm[0]);
  g_pre = &pre[1];
  int sk = g_kernel_send_arm; g_kernel_send_arm = id;
  if (ok) ok = emit_call_raise_arms(c, id, &arm[1], nt, name, recv);
  g_kernel_send_arm = sk;
  g_pre = saved_pre;
  view_unwind(ok ? bindings : vmark);
  if (ok) {
    buf_printf(b, "({ %s", hb.p ? hb.p : "");
    /* (an instance of a class without Kernel's function raises NoMethodError, as in emit_kernel_io_split) */
    int lack[16], nl = cplan_kernel_lacking_classes(c, recv, name, lack, 16);
    for (int k = 0; k < nl; k++)
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); else ",
                 tr, tr, lack[k], name, tr);
    /* (Kernel's does not return, so the value is the other's) */
    buf_printf(b, "if (_t%d.tag != SP_TAG_OBJ || (_t%d.cls_id != SP_BUILTIN_THREAD && _t%d.cls_id != SP_BUILTIN_FIBER)) "
                  "{ %s (void)(%s); } %s %s; })", tr, tr, tr, pre[1].p ? pre[1].p : "", arm[1].p,
               pre[0].p ? pre[0].p : "", arm[0].p);
  }
  free(hb.p);
  for (int k = 0; k < 2; k++) { free(pre[k].p); free(arm[k].p); }
  return ok;
}

static int emit_poly_zero_direct(Compiler *c, int id, int recv, int argc, const PolyBuiltinRow *row, Buf *b) {
  if (argc != 0 || poly_ostruct_member_call(c, id)) return 0;
  Repr wr = repr_of(c, id);
  int is_bool = (row->flags & PBMF_BOOL) != 0;
  if (is_bool && wr.kind == RK_BOXED) buf_puts(b, "sp_box_bool(");
  buf_printf(b, "%s(", row->fn); emit_expr(c, recv, b); buf_puts(b, ")");
  if (is_bool && wr.kind == RK_BOXED) buf_puts(b, ")");
  return 1;
}

/* The Queue names no other builtin answers, on a boxed Queue (one taken
   out of an Array or an ivar): #enq, #deq, #num_waiting and SizedQueue#max=.
   Anything else in the slot raises NoMethodError at run time. */
static int emit_poly_queue_call(Compiler *c, int id, const NodeTable *nt, int recv, int argc, const int *argv,
                                const PolyBuiltinRow *row, Buf *b) {
  Buf qv; memset(&qv, 0, sizeof qv);
  switch (row->kind) {
  case PBM_QUEUE_DEQ:
    if (argc == 0) {
      buf_printf(&qv, "%s(", row->fn); emit_boxed(c, recv, &qv); buf_puts(&qv, ")");
    }
    else if (argc == 1) {   /* deq(non_block) */
      buf_puts(&qv, "sp_poly_queue_pop_flag("); emit_boxed(c, recv, &qv);
      buf_puts(&qv, ", \"deq\", sp_poly_truthy("); emit_boxed(c, argv[0], &qv); buf_puts(&qv, "))");
    }
    else return 0;
    break;
  case PBM_QUEUE_ENQ:
    if (argc == 1) {
      buf_printf(&qv, "%s(", row->fn); emit_boxed(c, recv, &qv);
      buf_puts(&qv, ", "); emit_boxed(c, argv[0], &qv); buf_puts(&qv, ")");
    }
    else if (argc == 2) {   /* enq(obj, non_block) */
      buf_puts(&qv, "sp_poly_queue_push_flag("); emit_boxed(c, recv, &qv);
      buf_puts(&qv, ", \"enq\", "); emit_boxed(c, argv[0], &qv);
      buf_puts(&qv, ", sp_poly_truthy("); emit_boxed(c, argv[1], &qv); buf_puts(&qv, "))");
    }
    else return 0;
    break;
  case PBM_QUEUE_NUM_WAITING:
    if (argc != 0) return 0;
    buf_printf(&qv, "%s(", row->fn); emit_boxed(c, recv, &qv); buf_puts(&qv, ")");
    break;
  case PBM_QUEUE_SET_MAX: {  /* the receiver first, then the arguments or the splat */
    if (argc != 1 && nt_argv_has_splat(nt, argv, argc)) return 0;
    int splat = argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode;
    int tv = ++g_tmp, ta = g_tmp + 1;
    g_tmp += argc ? argc : 1;
    buf_puts(&qv, "({ "); emit_root_boxed_node(c, recv, tv, " ", &qv);
    if (splat) {
      int ax = nt_ref(nt, argv[0], "expression");
      if (ax >= 0) poly_sync_arg_after_recv(c, ax, ta, &qv);
      else buf_printf(&qv, "sp_RbVal _t%d = sp_box_nil(); ", ta);
      buf_printf(&qv, "sp_poly_queue_set_max_splat(_t%d, _t%d); })", tv, ta);
    }
    else {
      for (int k = 0; k < argc; k++) poly_sync_arg_after_recv(c, argv[k], ta + k, &qv);
      buf_printf(&qv, "sp_poly_queue_set_max_n(_t%d, %d, ", tv, argc);
      if (!argc) buf_puts(&qv, "NULL");
      else {
        buf_puts(&qv, "(sp_RbVal[]){");
        for (int k = 0; k < argc; k++) buf_printf(&qv, "%s_t%d", k ? ", " : "", ta + k);
        buf_puts(&qv, "}");
      }
      buf_puts(&qv, "); })");
    }
    break;
  }
  default:
    return 0;
  }
  emit_poly_sync_ret(c, id, qv.p, 0, b);
  free(qv.p);
  return 1;
}

/* a boxed Mutex's #sleep and a boxed ConditionVariable's #wait, where
   the call has an explicit receiver (a receiverless sleep is Kernel's) */
static int emit_poly_sync_wait(Compiler *c, int id, const NodeTable *nt, int recv, int argc, const int *argv,
                               int is_wait, Buf *b) {
  if (!is_wait && argc > 1) return 0;
  if ((is_wait && (argc < 1 || argc > 2)) || nt_argv_has_splat(nt, argv, argc) || nt_argv_kwh(nt, argv, argc) >= 0) {
    if (!is_wait) return 0;
    /* (an IO's #wait takes any count; a ConditionVariable's says so where it runs) */
    int tr = ++g_tmp, tl = ++g_tmp;
    Buf wv; memset(&wv, 0, sizeof wv);
    buf_puts(&wv, "({ "); emit_root_boxed_node(c, recv, tr, " ", &wv);
    emit_root_new(&wv, "sp_PolyArray", tl, " ");
    emit_push_arg_list(c, argv, argc, tl, &wv);
    buf_printf(&wv, "sp_poly_wait_args(_t%d, _t%d); })", tr, tl);
    emit_poly_sync_ret(c, id, wv.p, 0, b);
    free(wv.p);
    return 1;
  }
  int tv = ++g_tmp, ta = ++g_tmp, tt = ++g_tmp;
  Buf mv; memset(&mv, 0, sizeof mv);
  buf_puts(&mv, "({ "); emit_root_boxed_node(c, recv, tv, " ", &mv);
  /* each argument's own prelude (a boxed values_at's pushes) runs after
     the receiver's temp, as emit_poly_arg_temp places it */
  if (is_wait) poly_sync_arg_after_recv(c, argv[0], ta, &mv);
  int targ = is_wait ? 1 : 0;
  if (argc > targ) poly_sync_arg_after_recv(c, argv[targ], tt, &mv);
  else buf_printf(&mv, "sp_RbVal _t%d = sp_box_nil(); ", tt);
  if (is_wait) buf_printf(&mv, "sp_poly_condvar_wait(_t%d, _t%d, %d, _t%d); })", tv, ta, argc == 2, tt);
  else buf_printf(&mv, "sp_poly_mutex_sleep(_t%d, %d, _t%d); })", tv, argc == 1, tt);
  emit_poly_sync_ret(c, id, mv.p, 0, b);
  free(mv.p);
  return 1;
}

int emit_call_poly_builtin_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  /* Array-reduction methods on a boxed array element of a poly array (e.g.
     `runs.map { |r| r.sum }` over chunk_while runs). The runtime helper switches
     on the element's cls_id. Skipped when a user class defines the same method
     (it falls through to the general poly dispatch below). */
  /* inject/reduce(:op) on a container-read poly iterable (#3234). An operator
     not typed a Symbol is asked at run time (sp_poly_inject_op: a String's
     Symbol, or CRuby's TypeError), the receiver read first */
  if (recv >= 0 && rt == TY_POLY && argc == 1 && nt_ref(nt, id, "block") < 0 && is_reduce_alias(name) && repr_as_ty(c, argv[0]) != TY_UNKNOWN) {
    if (!cplan_boxed_own_arm(c, name, argc)) {
      if (repr_as_ty(c, argv[0]) == TY_SYMBOL) {
        buf_puts(b, "sp_poly_inject_sym("); emit_expr(c, recv, b); buf_puts(b, ", ");
        emit_expr(c, argv[0], b); buf_puts(b, ")");
        return 1;
      }
      /* (an Object.new has no inject: its NoMethodError comes before the
         operator's TypeError) */
      int tr = ++g_tmp, ta = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tr); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tr, ta);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_plain_obj_enum_chk(_t%d, \"%s\", 1, &_t%d);"
                    " sp_poly_inject_sym(_t%d, sp_poly_inject_op(_t%d)); })", ta, tr, name, ta, tr, ta);
      return 1;
    }
  }
  /* inject/reduce(init, op) with the operator not written as a Symbol (a
     local, `a.inject(10, op)`): the same fold from the initial value, where
     the call answers a boxed value. A literal Symbol's fold is written out
     below, and a fold over a program class's objects
     (`credits.reduce(Fixed.new(0), :+)`) is typed by that class and takes
     the dispatch. */
  if (recv >= 0 && rt == TY_POLY && argc == 2 && nt_ref(nt, id, "block") < 0 && is_reduce_alias(name) && nt_kind(nt, argv[1]) != NK_SymbolNode &&
      repr_as_ty(c, argv[1]) != TY_UNKNOWN && repr_as_ty(c, id) == TY_POLY) {
    if (!cplan_boxed_own_arm(c, name, argc)) {
      int tr = ++g_tmp, ti = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tr); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tr, ti); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", ti);
      if (repr_as_ty(c, argv[1]) == TY_SYMBOL) {
        buf_printf(b, "sp_poly_inject_init_sym(_t%d, _t%d, ", tr, ti); emit_expr(c, argv[1], b);
      } else {
        /* (Object.new's NoMethodError before the operator's TypeError) */
        int ta = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d[2]; _t%d[0] = _t%d; _t%d[1] = ", ta, ta, ti, ta); emit_boxed(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d[1]); sp_poly_plain_obj_enum_chk(_t%d, \"%s\", 2, _t%d);"
                      " sp_poly_inject_init_sym(_t%d, _t%d, sp_poly_inject_op(_t%d[1])", ta, tr, name, ta, tr, ti, ta);
      }
      buf_puts(b, "); })");
      return 1;
    }
  }
  const PolyBuiltinRow *row = recv >= 0 && rt == TY_POLY ? poly_builtin_lookup(name) : NULL;
  /* The key-list reader evaluates an ignored block pass after its keys.
     Preserve the block node until that staging point. */
  int block = nt_ref(nt, id, "block");
  int key_pass = row && row->kind == PBM_VALUES_AT && nt_kind(nt, block) == NK_BlockArgumentNode;
  if (block >= 0 && !key_pass) row = NULL;
  /* sum(seed) on a container-read row: numeric-tower accumulation from the
     boxed seed (#3234). In a count's arm of a splatted call the dispatch
     has taken the values of the program's classes already. */
  if (row && row->kind == PBM_SUM && argc == 1) {
    int ncand9 = 0;
    for (int k = 0; !g_arm.count_arm && k < c->nclasses; k++)
      if (comp_poly_arm_defines_n(c, k, name, argc)) ncand9++;
    if (ncand9 == 0) {
      emit_poly_sum_seed(c, recv, argv[0], b);
      return 1;
    }
  }
  /* shuffle / sample given `random:` on a boxed Array (emit_array_random_kw):
     the count arm below read the keyword hash as the count */
  if (emit_array_random_kw(c, id, b, nt, name, recv, argc, argv, rt)) return 1;
  /* and Queue's `timeout:` (emit_poly_queue_timeout), read as Array#pop's
     count or as non_block below */
  if (emit_poly_queue_timeout(c, id, b, nt, name, recv, argc, argv, rt)) return 1;
  if (rt == TY_POLY && emit_builtin_op(c, id, recv, BOP_BOXED_FALLBACK, name, b)) return 1;
  if (recv < 0 || rt != TY_POLY || (block >= 0 && !key_pass)) return 0;
  /* a boxed Thread's priority, stop?, wakeup, run and its writers
     name=, report_on_exception= and priority= (sp_poly_thread_*), the
     receiver read first, where no class of the program has the method,
     instance or class side (`def self.run` on a boxed Class value) */
  if (!row) {
    const char *fn = boxed_thread_method_fn(name, argc);
    if (fn && !nt_argv_has_splat(nt, argv, argc) && !cplan_boxed_own_arm(c, name, argc) &&
        (g_arm.builtin_arm || !comp_name_answered(c, name, 1))) {
      Buf fv; memset(&fv, 0, sizeof fv);
      if (argc == 0) { buf_printf(&fv, "%s(", fn); emit_boxed(c, recv, &fv); buf_puts(&fv, ")"); }
      else {
        int tv = ++g_tmp, ta = ++g_tmp;
        buf_puts(&fv, "({ "); emit_root_boxed_node(c, recv, tv, " ", &fv);
        poly_sync_arg_after_recv(c, argv[0], ta, &fv);
        buf_printf(&fv, "%s(_t%d, _t%d); })", fn, tv, ta);
      }
      if (repr_opt_producer(c, id)) emit_unbox_nilable_text(c, repr_of(c, id).as_ty, fv.p, b);
      else emit_unbox_text(c, repr_of(c, id).as_ty, fv.p, b);
      free(fv.p);
      return 1;
    }
    return 0;
  }
  /* Attr readers count as user definitions too: `attr_accessor :value`
     must shadow the builtin helper exactly like `def value` does, or the
     reader call is hijacked (e.g. sp_poly_fiber_value on a Node). The
     general poly dispatch below emits reader arms, so it handles them. */
  if (cplan_boxed_own_arm(c, name, argc)) return 0;
  switch (row->kind) {
  case PBM_SAMPLE:
    /* The keyword arm can decline sample(random: ...). Preserve its legacy
       fallback until keyword dispatch can handle all the accepted shapes. */
    if (argc == 1) {
      emit_boxed_array_read(c, id, recv, name, argv[0], "sp_poly_arr_sample_n", BOPE_BOXED_ARRAY_ONLY, 0, b);
      return 1;
    }
    return emit_poly_zero_direct(c, id, recv, argc, row, b);
  case PBM_SUM:
  case PBM_ZERO_DIRECT:
    return emit_poly_zero_direct(c, id, recv, argc, row, b);
  case PBM_VALUES_AT:
    return emit_boxed_key_list_call(c, id, recv, argc, argv, "sp_poly_arr_values_at", b);
  case PBM_THREAD_TLS: {
    /* the thread variables of a boxed Thread (a local the program also writes
       another value): read at run time, a value that is no Thread raising */
    int want_argc = (row->flags & PBMF_TLS_SET) ? 2 : 1;
    if (argc != want_argc) return 0;
    Buf fv; memset(&fv, 0, sizeof fv);
    int tv = ++g_tmp, tk = ++g_tmp, tz = ++g_tmp;
    buf_printf(&fv, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, &fv);
    buf_printf(&fv, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tv, tk); emit_boxed(c, argv[0], &fv);
    buf_printf(&fv, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tk, tz);
    if (argc == 2) emit_boxed(c, argv[1], &fv); else buf_puts(&fv, "sp_box_nil()");
    buf_printf(&fv, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_thread_tls(_t%d, \"%s\", _t%d, %d, _t%d); })", tz, tv, name, tk, argc == 2, tz);
    emit_unbox_text(c, repr_as_ty(c, id), fv.p, b);
    free(fv.p);
    return 1;
  }
  case PBM_FIBER_RAISE:
    if (argc <= 3 && emit_kernel_fiber_split(c, id, recv, name, argc, argv, b)) return 1;
    return emit_poly_fiber_raise(c, id, recv, argc, argv, b);
  case PBM_FIBER_PASS: {
    /* resume / transfer on a boxed Fiber (one read out of an Array, or a local
       that was nil first). Anything else in the slot raises NoMethodError. */
    Buf fv; memset(&fv, 0, sizeof fv);
    int tf = ++g_tmp;
    buf_printf(&fv, "({ sp_Fiber *_t%d = sp_poly_as_fiber(", tf);
    emit_boxed(c, recv, &fv);
    buf_printf(&fv, ", \"%s\"); SP_GC_ROOT(_t%d); ", name, tf);
    char ft[32]; snprintf(ft, sizeof ft, "_t%d", tf);
    emit_fiber_pass_call(c, row->fn, ft, argc, argv, &fv);
    buf_puts(&fv, "; })");
    emit_unbox_text(c, repr_of(c, id).as_ty, fv.p, b);
    free(fv.p);
    return 1;
  }
  case PBM_QUEUE_DEQ:
  case PBM_QUEUE_ENQ:
  case PBM_QUEUE_NUM_WAITING:
  case PBM_QUEUE_SET_MAX:
    return emit_poly_queue_call(c, id, nt, recv, argc, argv, row, b);
  case PBM_SYNC_ZERO: {
    /* a boxed Mutex (#lock, #unlock, #try_lock, #locked?, Monitor#mon_owned?)
       or ConditionVariable (#signal, #broadcast). #owned? is File::Stat's too
       and goes through the boxed stream arm. */
    if (argc != 0) return 0;
    Buf mv; memset(&mv, 0, sizeof mv);
    buf_printf(&mv, "%s(", row->fn);
    emit_boxed(c, recv, &mv);
    buf_puts(&mv, ")");
    emit_poly_sync_ret(c, id, mv.p, (row->flags & PBMF_BOOL) != 0, b);
    free(mv.p);
    return 1;
  }
  case PBM_MUTEX_SLEEP:
    return emit_poly_sync_wait(c, id, nt, recv, argc, argv, 0, b);
  case PBM_CONDVAR_WAIT:
    return emit_poly_sync_wait(c, id, nt, recv, argc, argv, 1, b);
  case PBM_NONE:
    return 0;
  }
  return 0;
}

/* Can the value of node, held as t, be a nil that t's slot keeps as NULL
   (a Symbol's as its nil id)? A user object's is asked by its own arms. */
/* (a Time is nil only in a local no write has reached, or one a write of
   which stores such a local or nil: `y = x`; the value of `(a; x)` is x's) */
static int time_read_may_be_nil(Compiler *c, int node, int depth) {
  const NodeTable *nt = c->nt;
  for (int d = 0; d < 16 && nt_kind(nt, node) == NK_ParenthesesNode; d++) {
    int body = nt_ref(nt, node, "body"), cnt = 0;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &cnt) : NULL;
    if (cnt < 1) return 1;
    node = st[cnt - 1];
  }
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NilNode) return 1;
  if (k != NK_LocalVariableReadNode || depth > 8) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (du_read_maybe_unset(c, node, nm)) return 1;
  Scope *sc = comp_scope_of(c, node);
  int si = sc ? (int)(sc - c->scopes) : -1;
  for (int w = si >= 0 && nm ? comp_lvw_first_valued(c, si, nm) : -1; w >= 0; w = comp_lvw_next_valued(c, w, si, nm))
    if (nt_kind(nt, w) == NK_LocalVariableWriteNode && time_read_may_be_nil(c, nt_ref(nt, w, "value"), depth + 1))
      return 1;
  return 0;
}
int class_test_null_nil(Compiler *c, int node, TyKind t) {
  if (t == TY_TIME) return time_read_may_be_nil(c, node, 0);
  return (t == TY_SYMBOL || (ty_null_is_nil(t) && !ty_is_object(t))) &&
         node_may_be_null_nil(c, node) && nt_kind(c->nt, node) != NK_SymbolNode && repr_of(c, node).may_nil;
}
/* Is a class test of nil against cn only known at run time: a module that a
   reopened builtin class (Object, NilClass) includes? */
int nil_class_test_asks(Compiler *c, const char *cn, int mod, int exact) {
  return mod >= 0 && !exact && ty_matches_class(c, TY_NIL, cn, mod, exact) < 0 && builtin_reopen_includes_module(c, mod);
}
/* A class test (is_a?, kind_of?, instance_of?, Class ===) of an Integer,
   Float or String value, or of another builtin's that can be nil. Such a slot
   can hold nil (its nil flag, or NULL), which the static type
   cannot say, so the test reads that nil
   the way `nil?` does: nil is a NilClass and not an Integer, and only the
   universal classes hold for both. A literal is never nil and keeps the
   constant. Answers 0 (nothing emitted) for any other operand or class. */
int emit_scalar_class_test(Compiler *c, int node, TyKind t, const char *cn, int mod, int exact, Buf *b) {
  const NodeTable *nt = c->nt;
  int ptr = t == TY_METHOD || class_test_null_nil(c, node, t);
  if ((t != TY_INT && t != TY_FLOAT && t != TY_STRING && !ptr) || !cn) return 0;
  NodeKind nk = nt_kind(nt, node);
  if (nk == NK_IntegerNode || nk == NK_FloatNode || nk == NK_StringNode) return 0;
  int yes = ty_matches_class(c, t, cn, mod, exact);
  if (yes < 0) return 0;
  /* a String slot may hold an instance of a String subclass (self in a
     method added to String), which is no instance of String itself */
  if (t == TY_STRING && exact && yes == 1 && program_has_strsub(c)) {
    int ts = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", ts); emit_boxed(c, node, b);
    buf_printf(b, "; _t%d.tag != SP_TAG_NIL && !sp_poly_is_str_subclass(_t%d); })", ts, ts);
    return 1;
  }
  int nilyes = ty_matches_class(c, TY_NIL, cn, mod, exact);
  if (nilyes < 0) {
    if (nil_class_test_asks(c, cn, mod, exact)) {
      g_cgp.needs_class_machinery = 1;
      int tn = ++g_tmp;
      buf_puts(b, "({ "); emit_res_ctype(c, t, oint_kind(t), b); buf_printf(b, " _t%d = ", tn);
      if (oint_kind(t)) emit_oint_expr(c, node, t, b); else emit_expr(c, node, b);
      buf_puts(b, "; ");
      if (oint_kind(t)) buf_printf(b, "_t%d.nil", tn);
      else buf_printf(b, t == TY_SYMBOL ? "_t%d == (sp_sym)-1" : "_t%d == NULL", tn);
      buf_printf(b, " ? sp_poly_is_a(sp_box_nil(), ((sp_Class){%d, NULL})) : %d; })", mod, yes);
      return 1;
    }
    return 0;
  }
  int univ = !exact && is_object_root(cn);
  if (univ || yes == nilyes) return 0;   /* equal answers need no nil test */
  int tn = ++g_tmp;
  buf_puts(b, "({ "); emit_res_ctype(c, t, oint_kind(t), b); buf_printf(b, " _t%d = ", tn);
  if (oint_kind(t)) emit_oint_expr(c, node, t, b); else emit_expr(c, node, b);
  buf_printf(b, "; %s(", nilyes ? "" : "!");
  if (oint_kind(t)) buf_printf(b, "_t%d.nil", tn);
  else buf_printf(b, t == TY_SYMBOL ? "_t%d == (sp_sym)-1" : "_t%d == NULL", tn);
  buf_puts(b, "); })");
  return 1;
}

/* Emit the boolean VALUE of a universal predicate on a poly receiver already
   held in `tvref` (an sp_RbVal lvalue like "_t42"). `argref` is the BOXED
   argument expression for the binary forms (eql?/equal?); the class forms read
   their class straight from the call's argument node. Returns 1 on success.
   Consumed as the switch's default arm so builtin scalars and un-overridden
   objects answer these alongside the per-class user arms. */
/* The name a boxed value's class answers for builtin class cn, for an
   exact instance_of? test: Mutex, Queue, SizedQueue and ConditionVariable
   name Thread's own, whose values' class is Thread::Mutex and so on. */
const char *iof_builtin_class_name(const char *cn, char *buf, size_t n) {
  static const char *const thread_own[] = { "Mutex", "Queue", "SizedQueue", "ConditionVariable", NULL };
  for (int i = 0; cn && thread_own[i]; i++)
    if (sp_streq(cn, thread_own[i])) { snprintf(buf, n, "Thread::%s", cn); return buf; }
  return cn;
}
int emit_poly_pred_value(Compiler *c, int id, const char *tvref,
                                const char *argref, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int argc;
  const int *argv = call_args(nt, id, &argc);
  if (argc == 0 && sp_streq(name, "frozen?")) { buf_printf(b, "sp_poly_frozen(%s)", tvref); return 1; }
  if (argc == 0 && is_nil_query(name))    { buf_printf(b, "sp_poly_nil_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "zero?"))     { buf_printf(b, "sp_poly_zero_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "positive?")) { buf_printf(b, "sp_poly_positive_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "negative?")) { buf_printf(b, "sp_poly_negative_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "finite?"))   { buf_printf(b, "sp_poly_finite_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "nan?"))      { buf_printf(b, "sp_poly_nan_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "real?"))     { buf_printf(b, "sp_poly_real_p(%s)", tvref); return 1; }
  if (argc == 0 && sp_streq(name, "integer?"))  { buf_printf(b, "sp_poly_integer_p(%s)", tvref); return 1; }
  if (argc == 1 && sp_streq(name, "eql?"))    { buf_printf(b, "sp_poly_eql(%s, %s)", tvref, argref); return 1; }
  if (argc == 1 && is_equal_name(name))  { buf_printf(b, "sp_poly_equal(%s, %s)", tvref, argref); return 1; }
  int is_isa = argc == 1 && (sp_streq(name, "is_a?") || sp_streq(name, "kind_of?"));
  int is_iof = argc == 1 && is_instance_of_query(name);
  if (is_isa || is_iof) {
    int arg = argv[0];
    char qbuf[192];
    int target;   /* a user class in this program? */
    const char *cn = isa_match_class(c, arg, qbuf, sizeof qbuf, &target);
    if (cn) {
      if (is_iof) {   /* exact class match by name (builtin or user class) */
        char tb[208];
        buf_printf(b, "(strcmp(sp_poly_class_name(%s), \"%s\") == 0)", tvref,
                   target < 0 ? iof_builtin_class_name(cn, tb, sizeof tb) : cn);
        return 1;
      }
      /* a program module may be mixed into a builtin by reopening it, so a
         builtin value answers it too: the ancestor walk, which reads those */
      if (target >= 0 && comp_class_is_module(c, &c->classes[target])) {
        buf_printf(b, "sp_poly_is_a(%s, (sp_Class){%d})", tvref, target);
        return 1;
      }
      /* a reopened builtin (`class Module` with a method added) is a class of
         the program too, but its values are the builtin's */
      if (target >= 0 && class_is_builtin_class_reopen(c, target) && !sp_streq(cn, "Hash") && !sp_streq(cn, "Array") &&
          (is_builtin_reopen(c->classes[target].name) || builtin_class_id(c->classes[target].name))) {
        buf_printf(b, "sp_poly_kind_of_builtin(%s, \"%s\")", tvref, cn);
        return 1;
      }
      /* any other class: the test a poly value takes outside a dispatch
         (emit_poly_isa_test). A Hash or Array subclass's instance is boxed as
         its builtin, so its cls_id is the builtin's: the class test reads
         sp_bsub_cls_of, and Hash and Array test the builtin's ids, where
         a chain check on cls_id and sp_poly_kind_of_builtin both answered
         false for it beside a class's own is_a? */
      return emit_poly_isa_test(c, cn, target, tvref, 0, b);
    }
    /* Runtime class value (a method param, a non-literal): resolve by the
       class's name at runtime. `argref` is the boxed class; when absent (the
       standalone caller), box the arg node here. A class value takes
       sp_poly_is_a, as outside a dispatch: the name misses a Hash or Array
       subclass's instance, which is boxed as its builtin. */
    int tk = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tk);
    if (argref) buf_puts(b, argref);
    else emit_boxed(c, arg, b);
    if (is_iof) buf_printf(b, "; sp_poly_is_a_dyn(%s, _t%d, 1); })", tvref, tk);
    else buf_printf(b, "; _t%d.tag == SP_TAG_CLASS ? sp_poly_is_a(%s, sp_unbox_class(_t%d)) : sp_poly_is_a_dyn(%s, _t%d, 0); })",
                    tk, tvref, tk, tvref, tk);
    return 1;
  }
  return 0;
}

/* Builtin methods on a poly value that holds a specific builtin type (a Range /
   Proc / Time / Integer / Hash read out of a container or a widened slot). The
   poly dispatch only knows user-class arms, so these fell to NoMethodError.
   Emitted as a runtime tag/cls_id check; declined when a user class defines the
   name so the general dispatch (which then has arms) wins. (#3162) */
int base_arg_may_gc(Compiler *c, int arg) {
  NodeKind k = nt_kind(c->nt, arg);
  return repr_as_ty(c, arg) != TY_INT || (k != NK_IntegerNode && k != NK_LocalVariableReadNode);
}

void emit_base_arg(Compiler *c, int arg, int t, char *bv, size_t n, Buf *b) {
  int ib = repr_as_ty(c, arg) == TY_INT && !repr_opt_producer(c, arg);
  snprintf(bv, n, ib ? "_t%d" : "sp_poly_arg_int_chk(_t%d)", t);
  buf_printf(b, ib ? "; sp_int _t%d = " : "; sp_RbVal _t%d = ", t);
  if (ib) emit_int_expr(c, arg, b);
  else emit_boxed(c, arg, b);
}

/* Hold the receiver and every argument before the runtime tries the first
   candidate. The conversions themselves are conditional on earlier misses. */
static void emit_poly_string_affix(Compiler *c, const char *name, int recv, const int *argv, int argc, Buf *b) {
  buf_puts(b, "({ ");
  int tv = emit_rooted_arg_list(c, &recv, 1, ROOT_ARG_BOXED, NULL, b);
  /* a splat spreads its elements among the candidates */
  if (nt_argv_has_splat(c->nt, argv, argc)) {
    int ta = ++g_tmp;
    emit_gather_call_args(c, argv, argc, ta, b);
    buf_printf(b, " sp_poly_str_affix(_t%d, %d, _t%d->len, _t%d->data); })",
               tv, sp_streq(name, "start_with?"), ta, ta);
    return;
  }
  int first = emit_rooted_arg_list(c, argv, argc, ROOT_ARG_BOXED, NULL, b);
  buf_printf(b, "sp_poly_str_affix(_t%d, %d, %d, (sp_RbVal[]){", tv, sp_streq(name, "start_with?"), argc);
  for (int j = 0; j < argc; j++) buf_printf(b, "%s_t%d", j ? ", " : "", first + j);
  buf_puts(b, "}); })");
}

/* The index of a boxed pop(n), shift(n), delete_at(i) or insert(i, ...)
   converts only once the receiver is known to take it: anything but a plain
   Integer (nil, a Float, an object's #to_int) goes to the runtime boxed and
   converts after the receiver's check (sp_poly_ary_index_recv_chk). A typed
   Array's mutator converts it after its frozen check the same way
   (emit_index_after_frozen). */
int poly_index_converts(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  if (nt_kind(c->nt, node) == NK_SplatNode) return 0;
  return !(r.kind == RK_SCALAR && r.as_ty == TY_INT && !r.big && !r.may_nil);
}

/* Emit `({ sp_RbVal _t<tv> = <recv>; _t<tv>.tag == SP_TAG_OBJ && _t<tv>.cls_id == <cls_id>
   ? <body_tmpl> : (<cty>)(sp_raise_nomethod(sp_nomethod_msg("<name>", _t<tv>)), <miss>); })`,
   substituting `_tR` in `body_tmpl` with `_t<tv>`, optionally wrapped in `wrap(...)`. */
static void emit_poly_cls_guard(Compiler *c, int recv, const char *name, const char *cls_id,
                                const char *body_tmpl, const char *cty, const char *miss,
                                const char *wrap, Buf *b) {
  int tv = ++g_tmp;
  if (wrap) buf_printf(b, "%s(", wrap);
  buf_printf(b, "({ sp_RbVal _t%d = ", tv);
  emit_expr(c, recv, b);
  buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %s ? ", tv, tv, cls_id);
  for (const char *q = body_tmpl; *q; ) {
    const char *hit = strstr(q, "_tR");
    if (!hit) { buf_puts(b, q); break; }
    buf_printf(b, "%.*s_t%d", (int)(hit - q), q, tv);
    q = hit + 3;
  }
  if (cty) buf_printf(b, " : (%s)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), %s); })", cty, name, tv, miss);
  else buf_printf(b, " : (sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), %s); })", name, tv, miss);
  if (wrap) buf_puts(b, ")");
}

/* Process::Status and Process::Tms accessors on a boxed value. */
static int emit_poly_process_method(Compiler *c, int id, const char *name, int recv, int argc, Buf *b) {
  if (argc != 0) return 0;
  static const struct { const char *name, *fn; } ps_bool[] = {
    { "signaled?", "sp_process_status_signaled_p" },
    { "exited?",   "sp_process_status_exited_p" },
    { "coredump?", "sp_process_status_coredump_p" },
    { "stopped?",  "sp_process_status_stopped_p" },
  };
  for (size_t i = 0; i < sizeof ps_bool / sizeof *ps_bool; i++) {
    if (!sp_streq(name, ps_bool[i].name)) continue;
    char body[96];
    snprintf(body, sizeof body, "(sp_bool)%s(((sp_ProcessStatus *)_tR.v.p)->status)", ps_bool[i].fn);
    emit_poly_cls_guard(c, recv, name, "SP_BUILTIN_PROCESS_STATUS", body, "sp_bool", "0", NULL, b);
    return 1;
  }
  static const struct { const char *name, *fn; } ps_int[] = {
    { "exitstatus", "sp_process_status_exitstatus" },
    { "termsig",    "sp_process_status_termsig" },
    { "stopsig",    "sp_process_status_stopsig" },
  };
  for (size_t i = 0; i < sizeof ps_int / sizeof *ps_int; i++) {
    if (!sp_streq(name, ps_int[i].name)) continue;
    char body[96];
    snprintf(body, sizeof body, "%s(((sp_ProcessStatus *)_tR.v.p)->status)", ps_int[i].fn);
    emit_poly_cls_guard(c, recv, name, "SP_BUILTIN_PROCESS_STATUS", body, NULL, "sp_oint_nil()",
                        repr_opt_producer(c, id) ? NULL : "sp_oint_arg", b);
    return 1;
  }
  if (sp_streq(name, "success?")) {
    /* success? is nil when the process did not exit normally; SystemExit answers it too. */
    int tv = ++g_tmp, tr2 = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; int _t%d = _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROCESS_STATUS"
                  " ? sp_process_status_success_p(((sp_ProcessStatus *)_t%d.v.p)->status)"
                  " : _t%d.tag == SP_TAG_OBJ && (_t%d.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(_t%d.cls_id)) && _t%d.v.p"
                  " && sp_exc_cls_matches(((sp_Exception *)_t%d.v.p)->cls_name, \"SystemExit\")"
                  " ? (int)sp_exc_success_acc((sp_Exception *)_t%d.v.p)"
                  " : (int)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), 0);"
                  " _t%d < 0 ? sp_box_nil() : sp_box_bool((sp_bool)_t%d); })",
               tr2, tv, tv, tv, tv, tv, tv, tv, tv, tv, name, tv, tr2, tr2);
    return 1;
  }
  if (sp_streq(name, "pid")) {
    /* Process::Status or IO child pid, unwrapped when the call answers plain. */
    int tv = ++g_tmp, io = repr_opt_producer(c, id);
    if (!io) buf_puts(b, "sp_oint_arg(");
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROCESS_STATUS"
                  " ? sp_oint_of(sp_process_status_pid_of((sp_ProcessStatus *)_t%d.v.p))"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p"
                  " ? sp_unbox_oint(sp_io_popen_pid((sp_File *)_t%d.v.p))"
                  " : (sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), sp_oint_nil()); })",
               tv, tv, tv, tv, tv, tv, tv, name, tv);
    if (!io) buf_puts(b, ")");
    return 1;
  }
  /* Process::Tms: the four Float fields behind a run-time class check. */
  if ((sp_streq(name, "utime") || sp_streq(name, "stime") ||
       sp_streq(name, "cutime") || sp_streq(name, "cstime")) &&
      (repr_as_ty(c, id) == TY_FLOAT || g_arm.builtin_arm) &&
      !reopened_owns(c, id, "Object", name) && !reopened_owns(c, id, "Kernel", name)) {
    char body[64];
    snprintf(body, sizeof body, "((sp_Tms *)_tR.v.p)->%s", name);
    emit_poly_cls_guard(c, recv, name, "SP_BUILTIN_TMS", body, "sp_float", "0.0",
                        repr_opt_producer(c, id) ? "sp_ofloat_of" : NULL, b);
    return 1;
  }
  return 0;
}

/* Emit Time zone-shift methods (0-arg utc/gmtime/getutc/getgm/localtime/getlocal
   and 1-arg localtime(zone)/getlocal(zone)) on a boxed Time. */
static void emit_poly_time_zone_shift(Compiler *c, const char *name, int recv, int argc,
                                      const int *argv, const char *fn, int mutates, Buf *b) {
  int tv = ++g_tmp, ov = argc == 1 ? ++g_tmp : -1;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d)", tv);
  if (ov >= 0) {
    buf_printf(b, "; sp_RbVal _t%d = ", ov); emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d)", ov);
  }
  buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_TIME ? ", tv, tv);
  char call[128];
  if (ov >= 0) snprintf(call, sizeof call, "%s%s((sp_Time *)_t%d.v.p, _t%d, 1)", fn, mutates ? "_bang" : "", tv, ov);
  else snprintf(call, sizeof call, "%s%s((sp_Time *)_t%d.v.p)", fn, mutates ? "_bang" : "", tv);
  if (mutates && program_has_arysub(c)) {
    /* a frozen Time subclass instance raises FrozenError first (time_modify) */
    char utc_ck[64] = "";
    if (ov < 0 && sp_streq(fn, "sp_time_utc"))
      snprintf(utc_ck, sizeof utc_ck, " && ((sp_Time *)_t%d.v.p)->is_utc != 1", tv);
    buf_printf(b, "((sp_bsub_cls_of(_t%d) >= 0 && sp_gc_is_frozen(_t%d.v.p)%s ? (sp_raise_cls(\"FrozenError\", "
                  "sp_str_concat(sp_str_concat((&(\"\\xff\" \"can't modify frozen \")[1]), sp_poly_class_name(_t%d)), "
                  "sp_str_concat((&(\"\\xff\" \": \")[1]), sp_Time_inspect((sp_Time *)_t%d.v.p)))), 0) : 0), "
                  "%s, _t%d)", tv, tv, utc_ck, tv, tv, call, tv);
  } else if (mutates) {
    buf_printf(b, "(%s, _t%d)", call, tv);
  } else if (program_has_timesub(c)) {
    buf_printf(b, "sp_box_time(sp_timesub_copy(sp_bsub_cls_of(_t%d), %s))", tv, call);
  } else {
    buf_printf(b, "sp_box_time(%s)", call);
  }
  buf_printf(b, " : (sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), sp_box_nil()); })", name, tv);
}

/* Time accessors, zone shifts, and formatters on a boxed value. */
static int emit_poly_time_method(Compiler *c, int id, const char *name, int recv, int argc,
                                 const int *argv, Buf *b) {
  if (argc <= 1 && sp_streq(name, "_dump")) {
    emit_poly_cls_guard(c, recv, "_dump", "SP_BUILTIN_TIME", "sp_time_mdump((sp_Time *)_tR.v.p)",
                        "const char *", "NULL", NULL, b);
    return 1;
  }
  if (argc == 1 && is_local_time(name)) {
    emit_poly_time_zone_shift(c, name, recv, argc, argv, "sp_time_in_zone_v", sp_streq(name, "localtime"), b);
    return 1;
  }
  if (argc == 1 && is_iso8601_alias(name) && sp_feature_enabled("time")) {
    int tv = ++g_tmp, dv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_int _t%d = ", tv, dv); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_TIME"
                  " ? sp_time_iso8601_frac((sp_Time *)_t%d.v.p, _t%d)"
                  " : (const char *)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), NULL); })",
               tv, tv, tv, dv, name, tv);
    return 1;
  }
  if (argc != 0) return 0;

  if (sp_streq(name, "tv_sec")) {
    emit_poly_cls_guard(c, recv, "tv_sec", "SP_BUILTIN_TIME", "(sp_int)((sp_Time *)_tR.v.p)->tv_sec",
                        "sp_int", "0", repr_opt_producer(c, id) ? "sp_oint_of" : NULL, b);
    return 1;
  }
  if (sp_streq(name, "subsec")) {
    emit_poly_cls_guard(c, recv, "subsec", "SP_BUILTIN_TIME", "sp_time_subsec_box((sp_Time *)_tR.v.p)",
                        NULL, "sp_box_nil()", NULL, b);
    return 1;
  }
  static const struct { const char *name, *alias, *fn; } time_int_fns[] = {
    { "year", NULL, "year" },   { "mon", "month", "mon" }, { "mday", "day", "mday" },
    { "hour", NULL, "hour" },   { "sec", NULL, "sec" },    { "wday", NULL, "wday" },
    { "yday", NULL, "yday" },
  };
  for (size_t i = 0; i < sizeof time_int_fns / sizeof *time_int_fns; i++) {
    if (!sp_streq(name, time_int_fns[i].name) &&
        !(time_int_fns[i].alias && sp_streq(name, time_int_fns[i].alias))) continue;
    TyKind ct = repr_as_ty(c, id);
    const char *wrap = ct == TY_POLY ? "sp_box_int" : (oint_kind(ct) && repr_opt_producer(c, id) ? "sp_oint_of" : NULL);
    char body[64];
    snprintf(body, sizeof body, "sp_time_%s((sp_Time *)_tR.v.p)", time_int_fns[i].fn);
    emit_poly_cls_guard(c, recv, name, "SP_BUILTIN_TIME", body, "sp_int", "0", wrap, b);
    return 1;
  }
  if (sp_streq(name, "utc") || sp_streq(name, "gmtime") || sp_streq(name, "getutc") || sp_streq(name, "getgm")) {
    emit_poly_time_zone_shift(c, name, recv, 0, NULL, "sp_time_utc",
                              is_utc_alias(name), b);
    return 1;
  }
  if (is_local_time(name)) {
    emit_poly_time_zone_shift(c, name, recv, 0, NULL, "sp_time_localtime", sp_streq(name, "localtime"), b);
    return 1;
  }
  const char *expr = NULL;
  TyKind raw = TY_UNKNOWN;
  char wday_buf[64];
  static const char *const wdays[7] = {
    "sunday?", "monday?", "tuesday?", "wednesday?", "thursday?", "friday?", "saturday?"
  };
  for (int i = 0; i < 7 && !expr; i++) {
    if (sp_streq(name, wdays[i])) {
      snprintf(wday_buf, sizeof wday_buf, "(sp_time_wday((sp_Time *)_tR.v.p) == %d)", i);
      expr = wday_buf; raw = TY_BOOL;
    }
  }
  if (expr) { }
  else if (sp_streq(name, "tv_usec") || sp_streq(name, "usec"))
    { expr = "((sp_int)((sp_Time *)_tR.v.p)->tv_nsec / 1000)"; raw = TY_INT; }
  else if (sp_streq(name, "tv_nsec") || sp_streq(name, "nsec"))
    { expr = "((sp_int)((sp_Time *)_tR.v.p)->tv_nsec)"; raw = TY_INT; }
  else if (sp_streq(name, "utc_offset") || sp_streq(name, "gmt_offset") || sp_streq(name, "gmtoff"))
    { expr = "sp_time_utc_offset((sp_Time *)_tR.v.p)"; raw = TY_INT; }
  else if (sp_streq(name, "utc?") || sp_streq(name, "gmt?"))
    { expr = "(((sp_Time *)_tR.v.p)->is_utc == 1)"; raw = TY_BOOL; }
  else if (sp_streq(name, "dst?") || sp_streq(name, "isdst"))
    { expr = "(sp_time_isdst((sp_Time *)_tR.v.p) != 0)"; raw = TY_BOOL; }
  else if (sp_streq(name, "zone"))
    { expr = "sp_time_zone((sp_Time *)_tR.v.p)"; raw = TY_STRING; }
  else if ((sp_streq(name, "asctime") || sp_streq(name, "ctime")) &&
           (repr_as_ty(c, id) == TY_STRING || g_arm.builtin_arm) &&
           !cplan_poly_root_override(c, id, name))
    { expr = "sp_time_strftime((sp_Time *)_tR.v.p, \"%a %b %e %H:%M:%S %Y\")"; raw = TY_STRING; }
  else if (is_iso8601_alias(name) && sp_feature_enabled("time"))
    { expr = "sp_time_iso8601((sp_Time *)_tR.v.p)"; raw = TY_STRING; }
  else if (sp_streq(name, "httpdate") && sp_feature_enabled("time"))
    { expr = "sp_time_httpdate((sp_Time *)_tR.v.p)"; raw = TY_STRING; }
  else if (is_rfc2822_alias(name) && sp_feature_enabled("time"))
    { expr = "sp_time_rfc2822((sp_Time *)_tR.v.p)"; raw = TY_STRING; }
  if (!expr) return 0;

  TyKind want = repr_as_ty(c, id);
  const char *cty  = raw == TY_INT ? "sp_int" : raw == TY_BOOL ? "sp_bool" : "const char *";
  const char *miss = raw == TY_INT ? "0" : raw == TY_BOOL ? "FALSE" : "NULL";
  const char *wrap = want == TY_POLY ? (raw == TY_STRING ? "sp_box_str_new" : ty_box_fn(raw))
                   : raw == TY_INT && repr_opt_producer(c, id) ? "sp_oint_of" : NULL;
  emit_poly_cls_guard(c, recv, name, "SP_BUILTIN_TIME", expr, cty, miss, wrap, b);
  return 1;
}

/* Proc / Method / Curry / Yielder introspection and conversion methods on a boxed value. */
static int emit_poly_callable_method(Compiler *c, int id, const char *name, int recv, int argc,
                                     const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (argc == 0 && sp_streq(name, "arity")) {
    int tv = ++g_tmp;
    TyKind want = repr_as_ty(c, id);
    const char *wrap = want == TY_POLY ? ty_box_fn(TY_INT) : repr_opt_producer(c, id) ? "sp_oint_of" : NULL;
    if (wrap) buf_printf(b, "%s(", wrap);
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? ((sp_Proc *)_t%d.v.p)->arity"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD ? ((sp_BoundMethod *)_t%d.v.p)->arity"
                  " : (sp_int)(sp_raise_nomethod(sp_nomethod_msg(\"arity\", _t%d)), 0); })",
               tv, tv, tv, tv, tv, tv, tv);
    if (wrap) buf_puts(b, ")");
    return 1;
  }
  if (argc == 0 && is_source_location_name(name)) {
    buf_puts(b, "sp_poly_source_location("); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  if (argc == 0 && sp_streq(name, "lambda?")) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? (sp_bool)((sp_Proc *)_t%d.v.p)->lambda_p"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_CURRY"
                  " ? (sp_bool)(((sp_Curry *)_t%d.v.p)->target ? ((sp_Curry *)_t%d.v.p)->target->lambda_p : 0)"
                  " : (sp_bool)(sp_raise_nomethod(sp_nomethod_msg(\"lambda?\", _t%d)), 0); })",
               tv, tv, tv, tv, tv, tv, tv, tv);
    return 1;
  }
  if (argc == 0 && is_to_proc_name(name)) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? _t%d"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD"
                  " ? sp_box_obj(sp_method_to_proc((sp_BoundMethod *)_t%d.v.p), SP_BUILTIN_PROC)"
                  " : _t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id)"
                  " ? sp_box_obj(sp_poly_hash_to_proc(_t%d), SP_BUILTIN_PROC)"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_YIELDER ? sp_yielder_to_proc(_t%d)"
                  " : (sp_raise_nomethod(sp_nomethod_msg(\"to_proc\", _t%d)), sp_box_nil()); })",
               tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv);
    return 1;
  }
  if (argc == 0 && is_unbind_name(name)) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD"
                  " && !((sp_BoundMethod *)_t%d.v.p)->unbound"
                  " ? sp_box_obj(sp_bm_unbind((sp_BoundMethod *)_t%d.v.p), SP_BUILTIN_METHOD)"
                  " : (sp_raise_nomethod(sp_nomethod_msg(\"unbind\", _t%d)), sp_box_nil()); })",
               tv, tv, tv, tv, tv, tv);
    return 1;
  }
  if (argc == 0 && sp_streq(name, "parameters")) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? sp_proc_parameters_of((sp_Proc *)_t%d.v.p, -1, (sp_sym)%d, (sp_sym)%d)"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD"
                  " ? sp_bm_parameters((sp_BoundMethod *)_t%d.v.p)"
                  " : (sp_PolyArray *)(sp_raise_nomethod(sp_nomethod_msg(\"parameters\", _t%d)), (void *)0); })",
               tv, tv, tv, tv, comp_sym_intern(c, "req"), comp_sym_intern(c, "opt"), tv, tv, tv, tv);
    return 1;
  }
  if (sp_streq(name, "parameters")) {
    int pmode = proc_parameters_lambda_mode(nt, argc, argv);
    if (pmode != -2 && !cplan_any_cmethod_at(c, id, name) && repr_of(c, id).elem == TY_POLY) {
      int tv = ++g_tmp;
      buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 0, tv, 1, " ", b);
      buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                    " ? sp_proc_parameters_of((sp_Proc *)_t%d.v.p, %d, (sp_sym)%d, (sp_sym)%d)"
                    " : (sp_PolyArray *)(sp_raise_nomethod(sp_nomethod_msg(\"parameters\", _t%d)), (void *)0); })",
                 tv, tv, tv, pmode, comp_sym_intern(c, "req"), comp_sym_intern(c, "opt"), tv);
      return 1;
    }
    return 0;
  }
  if (argc == 0 && sp_streq(name, "curry")) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? sp_curry_new((sp_Proc *)_t%d.v.p)"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_CURRY ? sp_curry_copy((sp_Curry *)_t%d.v.p)"
                  " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p && !((sp_BoundMethod *)_t%d.v.p)->unbound"
                  " ? sp_curry_new(sp_method_to_proc((sp_BoundMethod *)_t%d.v.p))"
                  " : (sp_Curry *)(sp_raise_nomethod(sp_nomethod_msg(\"curry\", _t%d)), (void *)0); })",
               tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv, tv);
    return 1;
  }
  if (argc == 1 && sp_streq(name, "curry") && nt_kind(nt, argv[0]) != NK_SplatNode &&
      repr_as_ty(c, id) == TY_CURRY && !cplan_poly_root_override(c, id, name)) {
    int tv = ++g_tmp, tn = ++g_tmp;
    buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 0, tv, 1, " ", b);
    tn = hold_operand(c, argv[0], TY_POLY, 1, tn, 1, " ", b);
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_CURRY"
                  " ? (_t%d.tag == SP_TAG_NIL ? sp_curry_copy((sp_Curry *)_t%d.v.p) : sp_curry_new_v(sp_curry_to_proc((sp_Curry *)_t%d.v.p), _t%d, -1)) : ",
               tv, tv, tn, tv, tv, tn);
    buf_printf(b, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC"
                  " ? sp_curry_new_v((sp_Proc *)_t%d.v.p, _t%d,"
                  " sp_proc_curry_max((sp_Proc *)_t%d.v.p, (sp_sym)%d, (sp_sym)%d, (sp_sym)%d,"
                  " (sp_sym)%d, (sp_sym)%d, (sp_sym)%d))"
                  " : (sp_Curry *)(sp_raise_nomethod(sp_nomethod_msg(\"curry\", _t%d)), (void *)0); })",
               tv, tv, tv, tn, tv, comp_sym_intern(c, "req"), comp_sym_intern(c, "opt"),
               comp_sym_intern(c, "rest"), comp_sym_intern(c, "key"), comp_sym_intern(c, "keyreq"),
               comp_sym_intern(c, "keyrest"), tv);
    c->args_in_call = recv;
    return 1;
  }
  return 0;
}

/* In-place String handle mutators (bytesplice, concat, prepend) on a boxed value. */
static int emit_poly_strbuf_mutator(Compiler *c, const char *name, int recv, int argc,
                                    const int *argv, Buf *b) {
  int is_bs = sp_streq(name, "bytesplice") && bytesplice_form_ok(c, argv, argc);
  int is_cat = !is_bs && argc >= 1 && is_concat_name(name);
  int is_pre = !is_bs && !is_cat && argc >= 1 && is_prepend_name(name);
  if (!is_bs && !is_cat && !is_pre) return 0;

  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv);
  emit_expr(c, recv, b);
  buf_printf(b, "; sp_RbVal _r%d; if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_STRBUF) {"
                " sp_String *_m%d = (sp_String *)_t%d.v.p; ",
             tv, tv, tv, tv, tv);
  if (is_bs) {
    char rs[48], hm[24];
    snprintf(rs, sizeof rs, "sp_String_cstr(_m%d)", tv);
    snprintf(hm, sizeof hm, "_m%d", tv);
    buf_puts(b, "(void)");
    emit_bytesplice_in_place(c, argv, argc, rs, hm, b);
    buf_puts(b, "; ");
  } else if (is_cat) {
    char rf[24];
    snprintf(rf, sizeof rf, "_m%d", tv);
    for (int j = 0; j < argc; j++) {
      Buf ab = {0};
      emit_str_expr(c, argv[j], &ab);
      emit_str_append_text(c, argv[j], b, rf, ab.p ? ab.p : "sp_str_empty");
      free(ab.p);
      buf_puts(b, "; ");
    }
  } else {
    buf_printf(b, "sp_String_set_bin(_m%d, ", tv);
    for (int j = 0; j < argc; j++) buf_puts(b, j ? "sp_str_concat(" : "sp_str_prepend_concat(");
    emit_str_expr(c, argv[0], b);
    for (int j = 1; j < argc; j++) { buf_puts(b, ", "); emit_str_expr(c, argv[j], b); buf_puts(b, ")"); }
    buf_printf(b, ", sp_String_cstr(_m%d))); ", tv);
  }
  buf_printf(b, "_r%d = _t%d; }\nelse { sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); _r%d = sp_box_nil(); } _r%d; })",
             tv, tv, name, tv, tv, tv);
  return 1;
}

static void emit_poly_unbox_if_scalar(Compiler *c, int id, const char *expr, Buf *b) {
  Repr wr = repr_of(c, id);
  if (wr.kind == RK_BOXED) buf_puts(b, expr);
  else emit_unbox_text(c, wr.as_ty, expr, b);
}

/* Wrap a boxed pop/shift/delete_at call when the call site expects a plain String or Integer. */
static void emit_poly_pop_result_wrap(Compiler *c, int id, const char *expr, Buf *b) {
  TyKind want = repr_as_ty(c, id);
  if (want == TY_STRING || want == TY_INT) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _sv%d = %s; ", tv, expr);
    if (want == TY_STRING) buf_printf(b, "_sv%d.tag == SP_TAG_NIL ? NULL : sp_poly_to_s(_sv%d); })", tv, tv);
    else buf_printf(b, "sp_unbox_oint(_sv%d); })", tv);
  } else {
    buf_puts(b, expr);
  }
}

/* Container and String builtin methods (merge, affix, clear, pop/shift, insert, delete_at)
   on a boxed value. */
static int emit_poly_collection_method(Compiler *c, int id, const char *name, int recv, int argc,
                                       const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (sp_streq(name, "merge") && argc >= 1) {
    int boxed = repr_of(c, id).kind == RK_BOXED;
    if (boxed) buf_puts(b, "sp_box_nullable_obj((void *)(");
    if (argc == 1) {
      buf_puts(b, "sp_poly_hash_merge_m("); emit_boxed(c, recv, b);
      buf_puts(b, ", "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    } else {
      int tm = g_tmp + 1;
      g_tmp += argc + 1;
      buf_puts(b, "({ ");
      for (int i = 0; i <= argc; i++)
        emit_root_boxed_node(c, i ? argv[i - 1] : recv, tm + i, " ", b);
      buf_printf(b, "_t%d = sp_box_obj(sp_poly_hash_merge_m(_t%d, _t%d), SP_BUILTIN_POLY_POLY_HASH);", tm, tm, tm + 1);
      for (int i = 2; i <= argc; i++)
        buf_printf(b, " _t%d = sp_box_obj(sp_poly_hash_merge(_t%d, sp_poly_hash_merge_arg(_t%d)), SP_BUILTIN_POLY_POLY_HASH);", tm, tm, tm + i);
      buf_printf(b, " (sp_PolyPolyHash *)_t%d.v.p; })", tm);
    }
    if (boxed) buf_puts(b, "), SP_BUILTIN_POLY_POLY_HASH)");
    return 1;
  }
  if (is_affix_query(name) && argc >= 1 && argv) {
    emit_poly_string_affix(c, name, recv, argv, argc, b);
    return 1;
  }
  if (is_clear_name(name) && argc == 0) {
    int wb = nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv));
    if (wb) { buf_puts(b, "("); emit_recv_lvalue(c, recv, b); buf_puts(b, " = "); }
    buf_puts(b, "sp_poly_clear("); emit_expr(c, recv, b); buf_puts(b, ")");
    if (wb) buf_puts(b, ")");
    return 1;
  }
  /* (a splat, kept whole beside a method of the program's, is spread by the dispatch's default) */
  if (is_pop_shift(name) && argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) {
    if (repr_as_ty(c, argv[0]) == TY_BOOL) {
      Buf qv = {0};
      buf_puts(&qv, "sp_poly_queue_pop_flag("); emit_expr(c, recv, &qv);
      buf_printf(&qv, ", \"%s\", ", name); emit_expr(c, argv[0], &qv); buf_puts(&qv, ")");
      emit_poly_unbox_if_scalar(c, id, qv.p, b);
      free(qv.p);
      return 1;
    }
    if (repr_of(c, argv[0]).kind == RK_BOXED) {
      Buf qv = {0};
      buf_puts(&qv, "sp_poly_pop_any("); emit_expr(c, recv, &qv); buf_puts(&qv, ", ");
      emit_expr(c, argv[0], &qv); buf_printf(&qv, ", %d)", sp_streq(name, "shift") ? 1 : 0);
      emit_poly_unbox_if_scalar(c, id, qv.p, b);
      free(qv.p);
      return 1;
    }
    int conv = poly_index_converts(c, argv[0]);
    buf_puts(b, conv ? "sp_poly_pop_n_any(" : "sp_poly_pop_n(");
    emit_expr(c, recv, b); buf_puts(b, ", ");
    if (conv) emit_boxed(c, argv[0], b); else emit_int_expr(c, argv[0], b);
    buf_printf(b, ", %d)", sp_streq(name, "shift") ? 1 : 0);
    return 1;
  }
  if (is_pop_shift(name) && argc == 0) {
    Buf pv = {0};
    buf_printf(&pv, "sp_poly_%s(", sp_streq(name, "pop") ? "pop" : "shift");
    emit_expr(c, recv, &pv); buf_puts(&pv, ")");
    emit_poly_pop_result_wrap(c, id, pv.p, b);
    free(pv.p);
    return 1;
  }
  if (is_insert_name(name) && argc >= 1) {
    int wb = nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv));
    if (wb) { buf_puts(b, "("); emit_recv_slot(c, recv, b); buf_puts(b, " = "); }
    int conv = poly_index_converts(c, argv[0]);
    if (argc == 2) {
      buf_puts(b, conv ? "sp_poly_insert_any(" : "sp_poly_insert(");
      emit_expr(c, recv, b); buf_puts(b, ", ");
      if (conv) emit_boxed(c, argv[0], b); else emit_int_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    } else {
      int tr = ++g_tmp, ti = ++g_tmp, ta = ++g_tmp;
      buf_puts(b, "({ "); tr = hold_operand(c, recv, TY_POLY, 0, tr, 1, " ", b);
      if (conv) ti = hold_operand(c, argv[0], TY_POLY, 1, ti, 1, "", b);
      else { buf_printf(b, "sp_int _t%d = ", ti); emit_int_expr(c, argv[0], b); buf_puts(b, ";"); }
      buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
      for (int k = 1; k < argc; k++) {
        buf_printf(b, " sp_PolyArray_push(_t%d, ", ta); emit_boxed(c, argv[k], b); buf_puts(b, ");");
      }
      buf_printf(b, " sp_poly_insert_n%s(_t%d, _t%d, _t%d); })", conv ? "_any" : "", tr, ti, ta);
    }
    if (wb) buf_puts(b, ")");
    return 1;
  }
  if (sp_streq(name, "delete_at") && argc == 1) {
    Buf dv = {0};
    int conv = poly_index_converts(c, argv[0]);
    buf_puts(&dv, conv ? "sp_poly_delete_at_any(" : "sp_poly_delete_at(");
    emit_expr(c, recv, &dv); buf_puts(&dv, ", ");
    if (conv) emit_boxed(c, argv[0], &dv); else emit_int_expr(c, argv[0], &dv);
    buf_puts(&dv, ")");
    emit_poly_pop_result_wrap(c, id, dv.p, b);
    free(dv.p);
    return 1;
  }
  return 0;
}

int emit_poly_builtin_method(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = view_swap_name(c, id);
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || repr_of(c, recv).kind != RK_BOXED || !name) return 0;
  /* a block is no bar to a reader that leaves it unused (`public_send(*args, &blk)` reaching to_s) */
  if (nt_ref(nt, id, "block") >= 0 && !builtin_ignores_block_at(c, id, name)) return 0;
  int argc; const int *argv = call_args(nt, id, &argc);
  if (user_answers_call(c, id, name)) return 0;   /* a user class owns the name */
  /* (nor where a class method answers beside the def of a class no code makes an object of: the dispatch arms it,
     cplan_cls_value_arm) */
  if (cplan_boxed_own_arm(c, name, argc) && cplan_boxed_cmethod(c, id, name)) return 0;

  if (emit_poly_process_method(c, id, name, recv, argc, b)) return 1;
  if (emit_poly_time_method(c, id, name, recv, argc, argv, b)) return 1;
  if (emit_poly_callable_method(c, id, name, recv, argc, argv, b)) return 1;

  /* Integer#to_s(base) / #inspect(base) on a poly integer (including Bignum). */
  if (is_text_conversion(name) && argc == 1) {
    int tv = ++g_tmp, tb = ++g_tmp;
    char bv[48];
    Buf sb = {0}, *ob = repr_of(c, id).kind == RK_BOXED ? &sb : b;
    buf_printf(ob, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, ob);
    if (base_arg_may_gc(c, argv[0])) buf_printf(ob, "; SP_GC_ROOT_RBVAL(_t%d)", tv);
    emit_base_arg(c, argv[0], tb, bv, sizeof bv, ob);
    buf_printf(ob, "; _t%d.tag == SP_TAG_INT ? sp_int_to_s_base(_t%d.v.i, %s)"
                   " : _t%d.tag == SP_TAG_BIGINT ? sp_bigint_to_s_base(sp_poly_as_bigint(_t%d), %s)"
                   " : (const char *)(sp_raise_cls(\"ArgumentError\","
                   " \"wrong number of arguments (given 1, expected 0)\"), (void *)0); })",
               tv, tv, bv, tv, tv, bv);
    if (ob == &sb) { emit_boxed_text(c, TY_STRING, sb.p ? sb.p : "NULL", b); free(sb.p); }
    return 1;
  }

  if (emit_poly_strbuf_mutator(c, name, recv, argc, argv, b)) return 1;
  if (emit_poly_collection_method(c, id, name, recv, argc, argv, b)) return 1;

  /* Integer#gcd / #lcm on poly operands (#3184). */
  if ((sp_streq(name, "gcd") || sp_streq(name, "lcm")) && argc == 1) {
    int tv = ++g_tmp, tw = ++g_tmp;
    int box = repr_of(c, id).kind == RK_BOXED;
    if (box) buf_puts(b, "sp_box_int(");
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b);
    buf_printf(b, "; sp_RbVal _t%d = ", tw); emit_boxed(c, argv[0], b);
    buf_printf(b, "; (_t%d.tag == SP_TAG_INT && _t%d.tag == SP_TAG_INT)"
                  " ? sp_%s(_t%d.v.i, _t%d.v.i)"
                  " : (sp_int)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), 0); })",
               tv, tw, name, tv, tw, name, tv);
    if (box) buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* Build the sym-keyed hash a braceless keyword list collapses to, from the
   per-key temps the dispatch already evaluated. `skip_kw` (an arm, or NULL)
   drops the keys that arm's declared keyword parameters took. Written once:
   the kwrest collection, the *rest tail, the positional collapse and the
   builtin Hash arm all want the same object. With `any`, `th` is a hash of
   any key instead, for a `**kwrest` that takes one (kwrest_any_key). */
static void emit_kwh_sym_fill(Compiler *c, int th, const PolyKw *kw, Scope *skip_kw, int any, Buf *out) {
  const NodeTable *nt = c->nt;
  if ((!kw || (kw->kwall < 0 && kw->kwn == 0)) && skip_kw && skip_kw->kwrest_idx >= 0) emit_kw_left_out(c, skip_kw, any, th, out);
  if (!kw) return;
  if (kw->kwall >= 0) {
    if (any && kw->kwall_any) buf_printf(out, " sp_PolyPolyHash_update(_t%d, _t%d);", th, kw->kwall);
    else if (any) buf_printf(out, " sp_kw_merge_any(_t%d, sp_box_obj(_t%d, SP_BUILTIN_SYM_POLY_HASH));", th, kw->kwall);
    else if (kw->kwall_any)
      buf_printf(out, " sp_kwrest_merge_poly(_t%d, sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH));", th, kw->kwall);
    else buf_printf(out, " sp_SymPolyHash_update(_t%d, _t%d);", th, kw->kwall);
    if (c->bivar_table) {   /* (kwall has instance variables where it is `**h` alone) */
      char tn[24];
      snprintf(tn, sizeof tn, "_t%d", kw->kwall);
      emit_kw_lone_copy(c, any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH, th, kw->kwall_any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH, tn, out);
    }
    int pn = skip_kw && skip_kw->def_node >= 0 ? nt_ref(nt, skip_kw->def_node, "parameters") : -1;
    int kn = 0; const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
    for (int k = 0; k < kn; k++) {
      const char *kpn = nt_str(nt, kws[k], "name");
      if (kpn) buf_printf(out, any ? " sp_PolyPolyHash_delete(_t%d, sp_box_sym((sp_sym)%d));"
                                   : " sp_SymPolyHash_delete(_t%d, (sp_sym)%d);", th, comp_sym_intern(c, kpn));
    }
    return;
  }
  for (int e = 0; e < kw->kwn; e++) {
    int key = nt_ref(nt, kw->kwels[e], "key");
    const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
    if (!kn || kwh_elem_dropped(nt, kw->kwh, e)) continue;
    if (skip_kw && callee_param_is_declared_kwarg(c, skip_kw, kn)) continue;
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", kw->kwtmp[e]);
    Buf eb; memset(&eb, 0, sizeof eb);
    if (kw->kwty[e] == TY_STRING && kw->kwhtmp && kw->kwhtmp[e])
      buf_printf(&eb, "sp_box_nullable_obj(_t%d, SP_BUILTIN_STRBUF)", kw->kwhtmp[e]);
    else if (kw->kwty[e] == TY_POLY) buf_puts(&eb, tn);
    else emit_boxed_text(c, kw->kwty[e], tn, &eb);
    buf_printf(out, any ? " sp_PolyPolyHash_set(_t%d, sp_box_sym((sp_sym)%d), %s);"
                        : " sp_SymPolyHash_set(_t%d, (sp_sym)%d, %s);", th,
               comp_sym_intern(c, kn), eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
  }
}

void emit_kwh_sym_hash(Compiler *c, const PolyKw *kw, Scope *skip_kw, Buf *out) {
  int th = ++g_tmp;
  buf_puts(out, "({ "); emit_root_new(out, "sp_SymPolyHash", th, "");
  emit_kwh_sym_fill(c, th, kw, skip_kw, 0, out);
  buf_printf(out, " _t%d; })", th);
}

/* The collapsed keyword hash as the one Hash a positional parameter, a
   rest's tail or a builtin takes, boxed for a poly slot. One of any key is
   the dispatch's own kwall, built fresh for this call: a copy into a
   Symbol-keyed hash raised a TypeError for a key such as "a", which a
   method without keywords takes in its Hash as CRuby does. */
void emit_kwh_pos_hash(Compiler *c, const PolyKw *kw, int boxed, Buf *out) {
  if (kw->kwall_any) {
    buf_printf(out, boxed ? "sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH)" : "_t%d", kw->kwall);
    return;
  }
  if (boxed) buf_puts(out, "sp_box_obj(");
  emit_kwh_sym_hash(c, kw, NULL, out);
  if (boxed) buf_puts(out, ", SP_BUILTIN_SYM_POLY_HASH)");
}

/* Keyword `e` (a String value, held as its bytes in `tn`) into an arm's
   keyword parameter that is a shared handle: the handle taken where the
   value ran (kwhtmp: the handle its String variable had, as a direct call's
   binder passes the slot's handle itself so the callee's appends land in the
   caller's String, or a new one around any other value; a frozen literal's
   is its own). Every such keyword has one; the wrap is for a keyword the
   dispatch did not hold. */
static void emit_poly_kw_handle(const PolyKw *kw, int e, const char *tn, Buf *pa) {
  if (kw->kwhtmp && kw->kwhtmp[e]) buf_printf(pa, "_t%d", kw->kwhtmp[e]);
  else buf_printf(pa, "sp_strface_h_bytes(%s)", tn);
}

/* Effects of evaluating an arm argument after its input was held.
   A rest or rebuilt Hash must survive even a callee's first allocation.
   Other allocations compete with the other arguments of the C call. */
typedef enum { AA_MISSING, AA_HELD, AA_ALLOC, AA_ROOT } ArmArgEffect;

static void emit_poly_temp_as(Compiler *c, TyKind pt, int pt_h, const LocalVar *pv, int tmp,
                              TyKind at, int at_h, int root, Buf *pa);

static ArmArgEffect arm_conversion_effect(Compiler *c, TyKind at, int at_h, TyKind pt, int pt_h) {
  if (pt == TY_POLY && at != TY_POLY)
    return repr_box_allocates(c, repr_rendered(c, at, at_h)) ? AA_ALLOC : AA_HELD;
  /* Unboxing can rebuild a typed container. A String handle may have
     to be materialized from bytes. */
  if (at == TY_POLY && !ty_is_untyped(pt)) return AA_ALLOC;
  if (pt == TY_POLY_ARRAY && ty_is_prim_array(at)) return AA_ALLOC;
  if (seeded_array_kind_mismatch(pt, at)) return AA_ALLOC;
  if (ty_is_hash(pt) && ty_is_hash(at) && pt != at) return AA_ALLOC;
  if (pt_h && at == TY_STRING && !at_h) return AA_ALLOC;
  if (pt == TY_BIGINT && at != TY_BIGINT && ty_is_numeric(at)) return AA_ALLOC;
  return AA_HELD;
}

/* A default can be a plain read whose conversion for the parameter
   builds a container, a boxed cell or a String handle. Both dispatch
   paths ask in the receiver context used to emit the default. */
int poly_arm_default_allocates(Compiler *c, Scope *m, int a) {
  if (a == m->rest_idx || a == m->kwrest_idx) return 1;
  int dv = m->pdefault ? m->pdefault[a] : -1;
  if (dv < 0) return 0;
  if (subtree_may_allocate(c, dv)) return 1;
  LocalVar *p = m->pnames && m->pnames[a] ? scope_local(m, m->pnames[a]) : NULL;
  Repr dst = p ? repr_of_slot(c, p) : (Repr){ .as_ty = TY_POLY };
  TyKind pt = dst.as_ty == TY_UNKNOWN ? TY_POLY : dst.as_ty;
  if (arg_read_converts_h(c, pt, dst.handle, dv)) return 1;
  Repr src = repr_of(c, dv);
  return arm_conversion_effect(c, src.as_ty, src.handle, pt, dst.handle) == AA_ALLOC;
}

static ArmArgEffect emit_poly_kw_param(Compiler *c, Scope *ms, int a, const PolyKw *kw,
                              const char *selfp, Buf *pa) {
  const NodeTable *nt = c->nt;
  const char *pnm = ms->pnames ? ms->pnames[a] : NULL;
  /* ... and is an empty hash when the call passed none: the default
     below has nothing to give it, and the arm handed the callee NULL */
  if (a == ms->kwrest_idx) {
    LocalVar *krp = pnm ? scope_local(ms, pnm) : NULL;
    if (kwrest_any_key(c, ms)) {
      /* a rest some call brings a key of another class takes any key */
      int th = ++g_tmp;
      buf_puts(pa, "({ "); emit_root_new(pa, "sp_PolyPolyHash", th, "");
      emit_kwh_sym_fill(c, th, kw, ms, 1, pa);
      buf_printf(pa, " _t%d; })", th);
      return AA_ROOT;
    }
    if (krp && krp->type == TY_POLY) buf_puts(pa, "sp_box_obj(");
    emit_kwh_sym_hash(c, kw, ms, pa);
    if (krp && krp->type == TY_POLY) buf_puts(pa, ", SP_BUILTIN_SYM_POLY_HASH)");
    return AA_ROOT;
  }
  /* a declared keyword param binds by NAME from the split-off keyword
     hash; unmatched keywords fall back to the param default (#3268) */
  if (!pnm || !callee_param_is_declared_kwarg(c, ms, pnm)) return AA_MISSING;
  /* the default runs on the receiver, so its bare calls are the callee
     class's methods, not the caller's */
  CgSelfBind sv_sb = selfp ? cg_self_bind(selfp, g_cg.self.self_deref, ms->class_id)
                           : (CgSelfBind){ g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
  /* a key written twice binds its last value, as CRuby binds it; each
     value already ran once, in order, into its temp */
  int e_found = -1;
  for (int e = 0; kw && e < kw->kwn; e++) {
    int key = nt_ref(nt, kw->kwels[e], "key");
    const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
    if (kn && sp_streq(kn, pnm)) e_found = e;
  }
  ArmArgEffect effect;
  if (kw && kw->kwall >= 0) {
    effect = AA_ALLOC;
    emit_ds_param_extract(c, ms, a, kw->kwall, kw->kwall_any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH, pa);
  }
  else if (e_found >= 0) {
    LocalVar *kpv = scope_local(ms, pnm);
    Repr kpr = kpv ? repr_of_slot(c, kpv) : (Repr){ .as_ty = TY_POLY };
    TyKind kpt = kpr.as_ty == TY_UNKNOWN ? TY_POLY : kpr.as_ty;
    int kpt_h = kpr.handle;
    TyKind at = kw->kwty[e_found];
    int kval = nt_ref(nt, kw->kwels[e_found], "value");
    effect = arm_conversion_effect(c, at, 0, kpt, kpt_h);
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", kw->kwtmp[e_found]);
    /* a String keyword the arm holds as the shared handle */
    if (at == TY_STRING && kpt_h) {
      emit_poly_kw_handle(kw, e_found, tn, pa);
    }
    else {
      if (kval >= 0 && kpt == TY_POLY_ARRAY && ty_is_prim_array(at))
        refuse_copied_array_arg(c, ms, a, kval, at);
      if (kval >= 0 && kpv && kpv->rbs_seeded && seeded_array_kind_mismatch(kpt, at))
        refuse_copied_poly_array_arg(c, ms, a, kval, kpt);
      if (kval >= 0 && kpt == TY_POLY_POLY_HASH && ty_is_hash(at) && at != TY_POLY_POLY_HASH)
        refuse_copied_hash_arg(c, ms, a, kval);
      emit_poly_temp_as(c, kpt, kpt_h, kpv, kw->kwtmp[e_found], at, 0, 1, pa);
    }
  }
  else effect = AA_MISSING;  /* Use the same default path as a positional. */
  cg_self_unbind(sv_sb);
  return effect;
}

/* The checks of an arm's keywords that only the run time can make, on the
   hash of `**` spreads (kwall): the keys a `**` brings against the
   declared keywords, a `**nil` callee refusing a key, and one more
   positional where no parameter is left for a non-empty hash (a gathered
   layout counts it itself). */
static void emit_poly_kw_arm_checks(Compiler *c, Scope *m, Scope *ms, const PolyKw *kw,
                                    int pos_argc, int gathered, Buf *b) {
  if (!kw || kw->kwall < 0) return;
  if (scope_refuses_keywords(c, ms)) {
    buf_printf(b, "if (_t%d->len > 0) ", kw->kwall);
    emit_poly_arity_raise(b, "no keywords accepted");
    buf_puts(b, " ");
    return;
  }
  emit_kwhash_verify(c, ms, kw->kwall, kw->kwall_any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH, b);
  if (!gathered && kwh_only_spreads(c->nt, kw->kwh) && !callee_declares_kwargs(c, ms) &&
      ms->kwrest_idx < 0 && kwh_positional_slot(c, ms, kw->kwh, pos_argc) < 0) {
    char exp[600];
    if (poly_arm_count(c, m, -1, pos_argc + 1, -1, exp, sizeof exp) < 0) {
      buf_printf(b, "if (_t%d->len > 0) ", kw->kwall);
      emit_poly_arity_raise(b, exp);
      buf_puts(b, " ");
    }
  }
}

/* 1 when a collapsed keyword hash funds one positional parameter of `m`, so
   the arity tests below count it the way Ruby does. */
static int kwh_fills_slot(Compiler *c, Scope *m, int kwh, int pos_argc) {
  return (m && kwh_positional_slot(c, m, kwh, pos_argc) >= 0) ? 1 : 0;
}

/* How many of `m`'s DECLARED keyword parameters the call's keyword hash
   names. A method taking only required keywords has nrequired counting
   them, and the candidate filter compared that against pos_argc alone --
   so `resume(user_agent:, ip_address:)` looked arity-impossible for
   `s.resume(user_agent: ..., ip_address: ...)`, every arm dropped, and the
   call lowered to the unresolved raise (#4205). A key written twice names
   its parameter once. */
static int kwh_named_kwarg_fills(Compiler *c, Scope *m, int kwh) {
  if (!m || kwh < 0) return 0;
  const NodeTable *nt = c->nt;
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  int n = 0;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, els[e]) == NK_AssocSplatNode)
      return repr_scope_params(c, m->idx).nkw;
    int key = nt_ref(nt, els[e], "key");
    const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
    for (int e2 = 0; kn && e2 < e; e2++) {
      int k2 = nt_ref(nt, els[e2], "key");
      if (k2 >= 0 && nt_str(nt, k2, "value") && sp_streq(nt_str(nt, k2, "value"), kn)) kn = NULL;
    }
    if (kn && callee_param_is_declared_kwarg(c, m, kn)) n++;
  }
  return n;
}

/* Append one positional parameter's C ABI type token (eight chars) to `out`.
   Each scalar kind gets its own small token (TY_UNKNOWN keeps 0 as the
   wildcard), so a bool parameter never accepts an int and a symbol never
   accepts a nil; every other kind uses 100000 + TyKind off the scalar range.
   A bare pointer kind therefore keeps its own number -- a String parameter
   never accepts an IntArray argument and an sp_Foo* is never handed an
   sp_Bar* -- and an object kind already encodes its class id in TyKind.
   Eight decimal digits leave room for 100000 + (TY_OBJ_ARRAY_BASE +
   class_id), so a homogeneous object array never collides with a plain object
   class. The same width and encoding are assumed by sp_bm_sig_pos_match in
   lib/sp_proc.h. */
void abi_sig_token(TyKind t, char *out) {
  int code;
  switch (t) {
    case TY_UNKNOWN: code = 0;     break;   /* wildcard over the scalar kinds */
    case TY_INT:     code = 1;     break;
    case TY_BOOL:    code = 2;     break;
    case TY_SYMBOL:  code = 3;     break;
    case TY_NIL:     code = 4;     break;
    default:         code = 100000 + (int)t; break;
  }
  snprintf(out, 9, "%08d", code);
}

/* Classify the C function a statically-bound Method points at for the legacy
   `sp_int (*)(void *, sp_int...)` cast the poly callable path uses, reading
   the target's parameter/return types the dynamic call site cannot see. The
   Method arm boxes the sp_int C return with sp_bm_box_ret, and every target
   whose C return fits the register records its kind there (a plain Integer,
   String, Bigint, nil, bool, Symbol, typed array, or user object; the
   synthesized typed-array adapters record theirs too), so the return-kind
   arms below accept each of those and decline the rest.
   Otherwise: 0 declines; 1 means the target is callable
   with *out_sig holding a per-position C ABI type token sequence and
   *out_fixed the number of fixed positional C slots. A rest parameter,
   keyword parameter, or a class method that needs its receiving class all
   decline. *out_rest stays 0 (rest parameters never ride the cast; the field
   and the runtime rest-form check are kept for a future caller that could
   supply the trailing array). An optional/defaulted parameter is
   callable only at full arity -- the C signature still reads that slot, so a
   shorter call would take garbage -- and the runtime check enforces the exact
   fixed count. The poly path reads the value back off the Method object at
   run time (#4395). */
/* How the raw C return of a bound-Method target boxes: the SP_BM_RET_*
   kind, shared by the legacy sp_int classifier and the poly-ABI one. A
   method whose C return is not a register value with a box arm declines
   (returns 0): TY_NIL/TY_UNKNOWN are emitted as `void` (the cast reads an
   undefined register) unless the body is void-shaped (SP_BM_RET_NIL), a
   float returns in a different register, and a by-value struct is not a
   register value at all. The kinds that DO ride: Integer; a String return
   is a nullable sp_String *; a Bigint is a nullable pointer;
   bool (the low byte) and Symbol get their own arms so true does not box
   as a garbage Integer nor :sym as its id; a poly return is an sp_RbVal in
   two registers with its own cast; the typed-array and user-object kinds
   are pointers boxed by their recorded class. */
static int method_bm_ret_kind(Compiler *c, Scope *m, int *out_ret) {
  /* an sp_oint return (method_ret_is_oint) is a by-value struct: a cast to
     an sp_int return reads its .v and boxes a nil as 0, so it declines to
     the thunk, which calls the target as an oint */
  if (m->ret == TY_INT && method_ret_is_oint(m)) return 0;
  if (m->ret == TY_INT) { if (out_ret) *out_ret = 0; /* SP_BM_RET_INT */ }
  else if (repr_method_ret_is_handle(m)) { if (out_ret) *out_ret = 11; /* SP_BM_RET_STRBUF */ }
  else if (m->ret == TY_BIGINT) { if (out_ret) *out_ret = 10; /* SP_BM_RET_BIGINT */ }
  else if (method_is_void(m)) { if (out_ret) *out_ret = 4; /* SP_BM_RET_NIL */ }
  else if (m->ret == TY_POLY) { if (out_ret) *out_ret = 5; /* SP_BM_RET_POLY */ }
  else if (m->ret == TY_BOOL) { if (out_ret) *out_ret = 6; /* SP_BM_RET_BOOL: the low byte */ }
  else if (m->ret == TY_SYMBOL) { if (out_ret) *out_ret = 7; /* SP_BM_RET_SYM */ }
  else if (m->ret == TY_INT_ARRAY) { if (out_ret) *out_ret = 2; /* SP_BM_RET_INT_ARRAY */ }
  else if (m->ret == TY_STR_ARRAY) { if (out_ret) *out_ret = 3; /* SP_BM_RET_STR_ARRAY */ }
  else if (ty_is_object(m->ret) && !comp_ty_value_obj(c, m->ret)) {
    int ocid = ty_object_class(m->ret);
    int dyn = class_has_subclass(c, ocid) && !class_is_exc_subclass(c, ocid);
    if (out_ret) *out_ret = dyn ? 9 /* SP_BM_RET_OBJ_DYN */ : (8 | (ocid << 8)) /* SP_BM_RET_OBJ_OF(ocid) */;
  }
  else return 0;
  return 1;
}

static int method_def_has_keywords(Compiler *c, const Scope *m) {
  ScopeParams sp = repr_scope_params(c, m->idx);
  return sp.nkw > 0 || sp.has_kwrest;
}

/* A receiver-bound __bam_ wrapper's __bam_r slot is an sp_oint (bm_self_ctype). */
static int bam_self_is_oint(Scope *m) {
  LocalVar *rv = m->pnames && m->pnames[0] ? scope_local(m, m->pnames[0]) : NULL;
  return rv && rv->type == TY_INT && slot_is_oint(rv);
}
/* What both cast ABIs ask of a target first: the return is a boxable kind
   (stamped in *out_ret) and every C parameter past the receiver's is a fixed
   positional. Answers how many there are, the first at *out_start, or -1. */
static int method_abi_fixed_params(Compiler *c, int mi, int recv_bound, int *out_start, int *out_ret) {
  Scope *m = &c->scopes[mi];
  /* A synthesized __bam_ wrapper declares its bound receiver as its first
     parameter; the poly path passes that receiver in the leading self slot,
     so it is not a call argument and must not be classified (counting it
     would shift every real argument by one and make the wrapper look
     mixed/pointer -- #4395). A RECEIVERLESS Kernel wrapper (`method(:String)`,
     desugar_builtin_method_obj's KFN0 set) is bound with self NULL, so its
     __bam_r IS a real argument: only a receiver-bound wrapper's first
     parameter rides the self slot (recv_bound is the bind site's "this
     Method carries a receiver" flag). */
  int is_bam = bam_is_wrapper(c, mi);
  int pstart = (is_bam && recv_bound && m->nparams > 0) ? 1 : 0;
  /* both casts pass that receiver as `void *`; an Integer one holding its nil
     is an sp_oint, two registers, and only the thunk passes it as one */
  if (pstart && bam_self_is_oint(m)) return -1;
  /* (a reopening of Object takes self boxed, which the raw self slot is not) */
  if (recv_bound && repr_self_boxed(c, mi)) return -1;
  if (!method_bm_ret_kind(c, m, out_ret)) return -1;
  /* An explicit `&blk` adds a trailing sp_Proc* C parameter the legacy cast
     does not supply, so the callee would read garbage for it. */
  if (m->blk_param && m->blk_param[0] && !m->yields) return -1;
  /* A class method whose C signature leads with `sp_Class _sp_cls` because a
     descendant exists and the body reads self/name (cmethod_takes_self_cls)
     would take the first real argument as that class -- every argument shifts
     by one. The poly Method path passes no such leading argument (#4395). */
  if (cmethod_takes_self_cls(c, m)) return -1;
  /* A keyword-rest or post-rest parameter changes the arity the C signature
     reads: a call passing fewer args than the signature has leaves the callee
     reading an undefined register instead of raising. */
  if (m->kwrest_idx >= 0 || m->npost_rest > 0) return -1;
  /* A rest parameter's C slot is ONE sp_PolyArray*, not one sp_int per
     call-site argument: the callee signature has an extra trailing pointer
     the legacy cast cannot supply. Even when the body never reads the rest
     variable, the callee prologue roots the parameter unconditionally
     (emit_scope_decls emits SP_GC_ROOT(lv_<rest>)), so the garbage register
     the cast left there is handed to the collector on the next allocation
     and sp_gc_mark dereferences it -- a segfault. Supplying a real rest array
     would require dispatching on the target's fixed arity at run time, which
     the static cast cannot do, so decline every rest parameter (named or
     anonymous). */
  if (m->rest_idx >= 0) return -1;
  /* Any keyword parameter (optional or required) is matched by name in
     CRuby; the positional legacy ABI would feed it a positional argument
     or nothing. */
  if (method_def_has_keywords(c, m)) return -1;
  *out_start = pstart;
  return m->nparams - pstart;
}
int method_legacy_int_abi(Compiler *c, int mi, int recv_bound, char *out_sig, size_t sigcap,
                                 int *out_fixed, int *out_rest, int *out_ret) {
  if (sigcap) out_sig[0] = 0;
  *out_fixed = 0;
  *out_rest = 0;
  if (out_ret) *out_ret = 0;   /* SP_BM_RET_INT */
  if (mi < 0) return 0;
  int pstart, nfixed = method_abi_fixed_params(c, mi, recv_bound, &pstart, out_ret);
  if (nfixed < 0) return 0;
  Scope *m = &c->scopes[mi];
  /* Classify every fixed parameter against the sp_int register the legacy
     cast writes. All-scalar (int/bool/symbol/nil/untyped) and all-pointer
     (heap object / Proc) targets are each safe for a matching argument list;
     a float or by-value struct does not fit the register at all, so those
     decline. The call site knows each argument's class, so the target's
     per-position C type is stamped as a token in *out_sig and compared
     positionally -- a mixed list is callable when each position's type
     agrees (a pointer argument fed to an untyped `sp_int` parameter, or a
     pointer of the wrong kind, is still declined -- #4395). */
  /* The fixed positional C slots: every parameter. A rest parameter always
     declined above, so none reaches here and the trailing rest pointer the
     cast cannot supply is never a factor. */
  if (nfixed > 62) return 0;   /* no room in the signature */
  int off = 0;
  /* eight chars per token; see abi_sig_token */
  for (int k = pstart; k < pstart + nfixed; k++) {
    TyKind pt = TY_INT;
    if (m->pnames && m->pnames[k]) {
      LocalVar *lv = scope_local(m, m->pnames[k]);
      pt = lv ? lv->type : TY_INT;
      if (pt == TY_POLY || pt == TY_FLOAT || proc_slot_via_poly(c, pt)) return 0;
      if (!proc_slot_is_direct(pt) && pt != TY_PROC && !proc_slot_is_ptr(pt)) return 0;
      /* an sp_oint parameter is two registers; the cast supplies one */
      if (lv && slot_is_oint(lv)) return 0;
    }
    abi_sig_token(pt, out_sig + off);
    off += 8;
  }
  out_sig[off] = 0;
  *out_fixed = nfixed;
  *out_rest = 0;
  return 1;
}

/* Whether the target can ride the promote poly ABI: its C signature is
   `RET fn([void *self,] sp_RbVal...)` -- every fixed parameter slot is
   TY_POLY and the return is one of the SP_BM_RET_* boxable kinds (stamped
   into the shared ret slot) -- with the same structural declines as the
   legacy classifier above (an explicit &blk, a leading _sp_cls, any rest/
   keyword/post-rest parameter, and full arity only: the C signature reads
   every fixed slot, so a defaulted parameter is only safe when supplied).
   Stamped onto the Method at bind time (sp_bm_set_abi's poly pair); the
   promote poly-call arms gate on sp_bm_poly_abi_ok instead of assuming
   every target is poly-signatured -- a Float-parameter target read the
   sp_RbVal registers as garbage there, and wasm's signature-checked
   indirect calls trap outright. */
int method_poly_abi(Compiler *c, int mi, int recv_bound, int *out_fixed, int *out_ret) {
  *out_fixed = 0;
  if (out_ret) *out_ret = 0;
  if (mi < 0) return 0;
  /* the return may be any boxable kind, not only sp_RbVal: promote leaves a
     bool/Symbol/typed-array/user-object return un-widened over boxed
     parameters (optcarrot's poke_* family), and each such kind has its cast
     and box arm in the callers, exactly as on the legacy side */
  int pstart, nfixed = method_abi_fixed_params(c, mi, recv_bound, &pstart, out_ret);
  if (nfixed < 0) return 0;
  Scope *m = &c->scopes[mi];
  if (nfixed > SP_PROC_ARG_SLOTS) return 0;   /* the boxed slots the side channel carries */
  for (int k = pstart; k < pstart + nfixed; k++) {
    if (!m->pnames || !m->pnames[k]) return 0;
    LocalVar *lv = scope_local(m, m->pnames[k]);
    if (!lv || lv->type != TY_POLY) return 0;
  }
  *out_fixed = nfixed;
  return 1;
}

/* The per-target thunk a bind site stamps on its Method (#4542): emitted
   once per (target, receiver binding) as `_bmt_<scope>_<rb>` through the
   shared trampoline emitter in its boxed-source mode, so a Method that
   travels through a poly slot can be called with any argument count its
   signature binds -- a Float parameter, an omitted optional, a rest, a
   mixed promote signature -- where the two ABI stamps decline. Answers the
   function name, or NULL when the target's shape declines (keywords, a
   builtin's __bam_ wrapper, more than 16 parameters), with the count range
   it binds. A class method taking its receiving class
   (cmethod_takes_self_cls) has one per class it is bound on, self_cls (the
   class `K.method(:m)` names: method_node_recv_class), `_bmt_<scope>_c<class>`,
   which passes that class first; with no self_cls it declines. */
static char **g_bmt_name = NULL;   /* per (scope * 2 + rb): the thunk's name, "" when declined, NULL untried */
static int *g_bmt_min = NULL, *g_bmt_max = NULL;
static int g_bmt_cap = 0;
const char *emit_method_thunk(Compiler *c, int mi, int recv_bound, int self_cls, int *out_min, int *out_max) {
  if (mi < 0 || mi >= c->nscopes) return NULL;
  Scope *ts = &c->scopes[mi];
  if (cmethod_takes_self_cls(c, ts)) {
    char nm[48];
    if (self_cls < 0 || ts->body < 0 || !ts->name || ts->cs_synth) return NULL;
    snprintf(nm, sizeof nm, "_bmt_%d_c%d", mi, self_cls);
    struct BmtCls *t = NULL;
    for (int i = 0; i < c->nbmt_cls && !t; i++) if (c->bmt_cls[i].mi == mi && c->bmt_cls[i].cls == self_cls) t = &c->bmt_cls[i];
    if (!t) {
      if (!(c->nbmt_cls & (c->nbmt_cls - 1)))
        c->bmt_cls = sp_xrealloc(c->bmt_cls, sizeof *c->bmt_cls * (size_t)(c->nbmt_cls ? 2 * c->nbmt_cls : 1));
      t = &c->bmt_cls[c->nbmt_cls++];
      *t = (struct BmtCls){ mi, self_cls, 0, 0, 0, name_dup(nm) };
      int ok, tmin = 0, tmax = 0, ix = (int)(t - c->bmt_cls);
      ok = emit_method_tramp_fn(c, ts, 0, nm, 1, self_cls, &tmin, &tmax);   /* (may bind more: t moves) */
      t = &c->bmt_cls[ix];
      t->ok = ok; t->tmin = tmin; t->tmax = tmax;
      if (ok) buf_printf(&g_pbuf.proc_protos, "static sp_int %s(void *cap, sp_int argc, sp_int *args);\n", nm);
    }
    if (!t->ok) return NULL;
    if (out_min) *out_min = t->tmin;
    if (out_max) *out_max = t->tmax;
    return t->name;
  }
  int key = mi * 2 + (recv_bound ? 1 : 0);
  if (key >= g_bmt_cap) {
    int nc = c->nscopes * 2 + 16;
    g_bmt_name = sp_xrealloc(g_bmt_name, sizeof(char *) * (size_t)nc);
    g_bmt_min = sp_xrealloc(g_bmt_min, sizeof(int) * (size_t)nc);
    g_bmt_max = sp_xrealloc(g_bmt_max, sizeof(int) * (size_t)nc);
    for (int i = g_bmt_cap; i < nc; i++) { g_bmt_name[i] = NULL; g_bmt_min[i] = 0; g_bmt_max[i] = 0; }
    g_bmt_cap = nc;
  }
  if (!g_bmt_name[key]) {
    Scope *tm = &c->scopes[mi];
    int shift = (recv_bound && tm->class_id < 0 && !tm->is_cmethod) ? 1 : 0;
    int ok = 0, tmin = 0, tmax = 0;
    char nm[48]; snprintf(nm, sizeof nm, "_bmt_%d_%d", mi, recv_bound ? 1 : 0);
    if (!cmethod_takes_self_cls(c, tm) && tm->body >= 0 && tm->name && !tm->cs_synth)
      ok = emit_method_tramp_fn(c, tm, shift, nm, 1, -1, &tmin, &tmax);
    g_bmt_name[key] = sp_xstrdup(ok ? nm : "");
    g_bmt_min[key] = tmin; g_bmt_max[key] = tmax;
    if (ok) buf_printf(&g_pbuf.proc_protos, "static sp_int %s(void *cap, sp_int argc, sp_int *args);\n", nm);
  }
  if (!g_bmt_name[key][0]) return NULL;
  if (out_min) *out_min = g_bmt_min[key];
  if (out_max) *out_max = g_bmt_max[key];
  return g_bmt_name[key];
}
/* Emit the runtime test for a bound Method that may ride the legacy sp_int
   path. `tmp` holds the boxed receiver; `arg_sig` is the call site's
   per-position ABI type token sequence. A fixed signature requires exactly
   argc arguments; the target was already vetted in method_legacy_int_abi.
   The per-position type comparison lives in sp_bm_legacy_abi_ok. */
void emit_bm_legacy_ok(Buf *b, int tmp, int argc, const char *arg_sig) {
  buf_printf(b, "sp_bm_legacy_abi_ok((sp_BoundMethod *)_t%d.v.p, %d, \"%s\")",
             tmp, argc, arg_sig);
}
/* Compute a call site's per-position ABI type tokens (see abi_sig_token).
   Returns 0 when an argument cannot ride the legacy slot at all (poly /
   float / by-value struct), so the caller knows the Method arm cannot be
   claimed. */
int call_arg_sig(Compiler *c, const int *argv, int argc, char *out, size_t cap) {
  if (argc > 62) return 0;   /* no room in the signature */
  if ((size_t)(argc * 8 + 1) > cap) return 0;
  for (int k = 0; k < argc; k++) {
    Repr ar = repr_of(c, argv[k]);
    TyKind at = ar.as_ty;
    if (ar.kind == RK_BOXED || at == TY_FLOAT || proc_slot_via_poly(c, at)) return 0;
    abi_sig_token(at, out + 8 * k);
  }
  out[8 * argc] = 0;
  return 1;
}
/* Append `, recv_bound, abi, sig, fixed, rest, ret)` closing a
   sp_bm_set_abi(...) around a just-emitted sp_bound_method_new* constructor.
   `rb` is a C expression for the receiver-bound flag (a literal, or a copy
   from another Method in super_method's case). */
void emit_bm_abi_args(Buf *b, const char *rb, int abi, const char *sig, int fixed, int rest, int ret,
                             int poly, int pfixed, const char *thunk, int tmin, int tmax) {
  /* `ret` (the SP_BM_RET_* kind) is stamped whenever EITHER classifier
     accepted the target: the poly arms box their casts by the same kind the
     legacy arms do. The thunk closes the sp_bm_set_thunk( the caller opened. */
  if (abi && sig) buf_printf(b, ", %s, %d, \"%s\", %d, %d, %d, %d, %d)", rb, abi, sig, fixed, rest, ret, poly, pfixed);
  else buf_printf(b, ", %s, 0, NULL, 0, 0, %d, %d, %d)", rb, ret, poly, pfixed);
  if (thunk) buf_printf(b, ", (sp_int)(uintptr_t)&%s, %d, %d)", thunk, tmin, tmax);
  else buf_puts(b, ", 0, 0, 0)");
}

/* The test that boxed value _t<tv> is a Proc or a Curry that call id runs as the builtin does. A method `name` that the
   program gives Proc (`class Proc; def call`) takes a call written in the program through the dispatch's default arm,
   from where its def has run (the marks in "mo_proc_ran", an empty one for a def ahead of any call); a call made of a
   yield or of a `&x` runs the Proc itself. */
static void emit_builtin_proc_test(Compiler *c, int id, const char *name, int tv, Buf *b) {
  /* (a prepended module's `call` stands in class Proc itself and has no marks) */
  if (sp_streq(name, "call") && nt_int(c->nt, id, "wr_call", 0) && cplan_core_method(c, -1, CORE_PROC, name) >= 0) {
    buf_puts(b, "0");
    return;
  }
  const char *ran = cplan_proc_guard_ran(c, id, name);
  if (ran && (*ran == ',' || strstr(ran, ",,"))) { buf_puts(b, "0"); return; }
  if (ran) {
    buf_puts(b, "(!(0");
    for (const char *e = ran; *e; e += strcspn(e, ",") + 1) {
      char mark[48];
      snprintf(mark, sizeof mark, "%.*s", (int)strcspn(e, ",") - 1, e + 1);   /* (without its `$`) */
      HolderRef gh;
      int g_boxed = holder_gvar(c, mark, &gh) && gh.r.kind == RK_BOXED;
      buf_printf(b, g_boxed ? " || sp_poly_truthy(gv_%s)" : " || gv_%s", mark);
    }
    buf_puts(b, ") && (");
  }
  buf_printf(b, "_t%d.cls_id == SP_BUILTIN_PROC || _t%d.cls_id == SP_BUILTIN_CURRY%s", tv, tv, ran ? "))" : "");
}
/* A poly slot can hold a boxed callable: a Proc, a curried Proc, or a bound
   Method. When some user class ALSO defines `call` (or `[]`), the cls_id
   switch in emit_poly_method_dispatch below carries an arm per user class
   only -- a boxed callable matches none of them and hit the NoMethodError
   default, which is how `Defer#call` over an untyped @blocks array raised
   `undefined method 'call' for an instance of Proc`. Route a callable
   receiver through the existing callable machinery ahead of the switch, the
   same way the class-value / container pre-arms do. Applies to `call`, `()`
   and `[]` (Proc#[] IS #call). Positional only: a keyword split (kwh >= 0)
   has arguments already matched against a specific user candidate and keeps
   falling through to the user arms, and a splatted argument is left to the
   pre-existing (unsupported) dispatch path here rather than published as one
   argument -- the fast path with no user `call` spreads a splat through
   sp_poly_callable_spread, but this pre-arm's positional publish sequence has
   no way to spread an array into per-position slots. kwpos says what the
   trailing argument is (_sp_proc_kwpos). Emits
   `if (<tag/cls is callable>) { <tr> = <expr>; }\nelse ` and returns 1 when
   emitted, 0 (nothing written) otherwise. */
int emit_poly_callable_prearm(Compiler *c, int id, const char *name, int argc,
                              const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, const char *guard,
                              int tv, int tr, TyKind ret, int kwpos, int tblk, Buf *b) {
  if (!name || !is_call_or_yield(name)) return 0;
  /* A Curry reads its arguments from the one-global _sp_proc_poly_args
     channel, so publish the boxed args as a comma sequence immediately in
     front of the call. It is collected (not emitted as a standalone
     statement) because an argument that is itself a call clobbers the
     channel, and its callee's prologue then clears it (#4059, #4333). */
  Buf pubs = {0}, holds = {0};
  if (argc > 0) {
    g_cgp.needs_proc_poly_argslot = 1;
    /* (past the channel's slots, into the call's wide store, opened for it) */
    if (argc > SP_PROC_ARG_SLOTS) buf_printf(&pubs, "sp_proc_wide_open(%d), ", argc);
    for (int k = 0; k < argc; k++) {
      char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[k]);
      if (k < SP_PROC_ARG_SLOTS) buf_printf(&pubs, "_sp_proc_poly_args[%d] = ", k);
      else buf_printf(&pubs, "sp_proc_arg_set(%d, ", k);
      if (atmp_ty[k] == TY_POLY) buf_puts(&pubs, tn);
      else emit_proc_arg_boxed_h(c, atmp_ty[k], atmp_h && atmp_h[k], tn, proc_arg_box_hold(c, atmp_ty[k], &holds, 0), &pubs);
      buf_puts(&pubs, k < SP_PROC_ARG_SLOTS ? ", " : "), ");
    }
  }
  /* Build the boxed callable expression once, then assign (unboxing when the
     slot the dispatch writes is concrete) so both result shapes share it. */
  Buf eb; memset(&eb, 0, sizeof eb);
  if (pubs.p) { buf_puts(&eb, "("); buf_puts(&eb, pubs.p); }
  int mabi_poly = g_promote_mode;
  /* Whether a bound Method may take the direct legacy cast at this site:
     every argument's static kind must ride the sp_int slot (see the note
     below the arm). Computed ahead of the arm text, which gates on it. */
  int method_ok = 1;
  char method_sig[8 * 64 + 1];
  method_sig[0] = 0;
  if (!mabi_poly) {
    if (argc > 62) method_ok = 0;
    for (int k = 0; method_ok && k < argc; k++) {
      TyKind _at = atmp_ty[k];
      if (_at == TY_POLY || _at == TY_FLOAT || proc_slot_via_poly(c, _at)) {
        method_ok = 0;
        break;
      }
      abi_sig_token(_at, method_sig + 8 * k);
    }
    if (method_ok) method_sig[8 * argc] = 0;
  }
  const char *aty = mabi_poly ? "sp_RbVal" : "sp_int";
  /* The sp_int slot the legacy Proc ABI reads: a Proc/Curry callee reads the
     real boxed value back from the side channel, so a poly slot is laundered
     to an int, a pointer rides as an integer, and a float / poly-riding slot
     passes 0. A bound Method reads none of that side channel: it is a plain C
     function, so those same slots would hand it 0 or an int where it expects
     a float / by-value struct. method_ok below therefore keeps METHOD out of
     the outer test whenever an argument cannot ride the sp_int ABI. */
  /* A bound Method's legacy slot really is the int it reads, so an object
     there converts (or raises) through sp_poly_to_i. A Proc reads a poly
     parameter from the boxed channel, so its slot is speculative and must
     not raise for an object without #to_int: sp_poly_slot_i. */
  const char *pa_conv = "sp_poly_to_i";
  #define PA_SLOT(k) do { \
    TyKind _at = atmp_ty[k]; \
    if (_at == TY_POLY) buf_printf(&eb, "%s(_t%d)", pa_conv, atmp[k]); \
    else if (_at == TY_STRING && atmp_h && atmp_h[k]) buf_printf(&eb, "(sp_int)(uintptr_t)(_t%d ? sp_String_cstr(_t%d) : NULL)", atmp[k], atmp[k]); \
    else if (proc_slot_is_ptr(_at) || _at == TY_PROC) buf_printf(&eb, "(sp_int)(uintptr_t)_t%d", atmp[k]); \
    else if (_at == TY_FLOAT || proc_slot_via_poly(c, _at)) buf_puts(&eb, "0"); \
    else buf_printf(&eb, "_t%d", atmp[k]); \
  } while (0)
  /* Under promote the bound Method is poly-signatured, so it takes boxed
     arguments (already hoisted into atmp) rather than the legacy slots. */
  #define PA_MARG(k) do { \
    if (mabi_poly) { \
      if (atmp_ty[k] == TY_POLY) buf_printf(&eb, "_t%d", atmp[k]); \
      else { char _tn[24]; snprintf(_tn, sizeof _tn, "_t%d", atmp[k]); \
             emit_boxed_repr(c, repr_rendered(c, atmp_ty[k], atmp_h && atmp_h[k]), _tn, &eb); } \
    } \
    else if ((ty_is_string(atmp_ty[k]))) \
      buf_printf(&eb, (atmp_h && atmp_h[k]) ? "(sp_int)(uintptr_t)_t%d" : "(sp_int)(uintptr_t)sp_strface_h_bytes(_t%d)", atmp[k]); \
    else PA_SLOT(k); \
  } while (0)
  /* The bound Method may wrap an instance method (self-ful: fn(self, args))
     or a top-level def (self-less: fn(args), NULL self); pick at run time so a
     top-level Method is not handed a spurious leading self. Both the legacy
     sp_int result and the promote sp_RbVal result are boxed to sp_RbVal so
     the Proc arm and the Method arm have one C type. The legacy box is
     sp_bm_box_ret, which reads the Method's stamped Ruby return kind, so a
     typed-array adapter that answers an array/string is not mis-tagged as an
     Integer (#4395). */
  char boxopen[64];
  snprintf(boxopen, sizeof boxopen, "sp_bm_box_ret((sp_BoundMethod *)_t%d.v.p, ", tv);
  /* Two casts per receiver shape under the legacy ABI: the sp_int one, boxed
     by the stamped kind, and the sp_RbVal one for a poly-returning target,
     whose struct return no sp_int cast can read; the Method's stamp picks at
     run time. Under promote every target returns sp_RbVal already. */
  /* A Method that resolved no target (`self.class.method(:m)`, a class value
     that is not a statically-known constant) carries a NULL fn. Under promote
     there is no sp_bm_legacy_abi_ok gate, so the cast below would jump through
     NULL; test fn here and fall to sp_poly_callable_call's NoMethodError. */
  /* The stamped ABI gate is repeated here, inside the arm: the outer test
     also admits a Method on its THUNK alone (#4542), and such a Method must
     take the callable helper's else branch below (whose generic trampoline
     runs the thunk), not the direct cast. */
  { char _pg[200]; _pg[0] = 0;
    if (mabi_poly)   /* the promote poly-ABI stamp gate; see the fast path */
      snprintf(_pg, sizeof _pg, " && sp_bm_poly_abi_ok((sp_BoundMethod *)_t%d.v.p, %d)", tv, argc);
    else if (method_ok)
      snprintf(_pg, sizeof _pg, " && sp_bm_legacy_abi_ok((sp_BoundMethod *)_t%d.v.p, %d, \"%s\")", tv, argc, method_sig);
    else snprintf(_pg, sizeof _pg, " && 0");
    buf_printf(&eb, "(_t%d.cls_id == SP_BUILTIN_METHOD && ((sp_BoundMethod *)_t%d.v.p)->fn"
                    "%s ? (((sp_BoundMethod *)_t%d.v.p)->recv_bound ? ", tv, tv, _pg, tv); }
  /* Three passes in BOTH modes, keyed on the shared runtime ret kind: the
     nil (void) cast, the sp_int cast boxed by the stamp, and the sp_RbVal
     cast for a poly return. Only the ARGUMENT slots differ by mode (aty). */
  for (int bound = 1; bound >= 0; bound--) {
    if (!bound) buf_puts(&eb, " : ");
    for (int pi = 0; pi < 3; pi++) {
      int pass = pi == 0 ? 2 : pi == 1 ? 0 : 1;   /* nil (void), int, poly */
      const char *rty = pass == 2 ? "void" : (pass == 0) ? "sp_int" : "sp_RbVal";
      const char *bo = (pass == 0) ? boxopen : "";
      if (pass != 1)
        buf_printf(&eb, pass == 2 ? "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret == SP_BM_RET_NIL ? (" : "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret != SP_BM_RET_POLY ? ", tv);
      buf_printf(&eb, "%s((%s (*)(", bo, rty);
      if (bound) {
        buf_puts(&eb, "void *");
        for (int k = 0; k < argc; k++) buf_printf(&eb, ", %s", aty);
        buf_printf(&eb, "))(uintptr_t)((sp_BoundMethod *)_t%d.v.p)->fn)((void *)((sp_BoundMethod *)_t%d.v.p)->self", tv, tv);
        for (int k = 0; k < argc; k++) { buf_puts(&eb, ", "); PA_MARG(k); }
      } else {
        for (int k = 0; k < argc; k++) buf_printf(&eb, "%s%s", k ? ", " : "", aty);
        if (argc == 0) buf_puts(&eb, "void");
        buf_printf(&eb, "))(uintptr_t)((sp_BoundMethod *)_t%d.v.p)->fn)(", tv);
        for (int k = 0; k < argc; k++) { if (k) buf_puts(&eb, ", "); PA_MARG(k); }
      }
      buf_printf(&eb, ")%s", pass == 2 ? ", sp_box_nil())" : pass == 0 ? ")" : "");
      buf_puts(&eb, pass != 1 ? " : " : "))");
    }
  }
  buf_puts(&eb, ")");
  /* Proc/Curry go through the callable helper, which raises NoMethodError for
     anything that is not a Proc rather than reading it as one. */
  buf_printf(&eb, " : sp_poly_callable_call_kw(_t%d, %d, (sp_int[%d]){", tv, argc, argc > 16 ? argc : 16);
  pa_conv = "sp_poly_slot_arg";
  for (int k = 0; k < argc; k++) { if (k) buf_puts(&eb, ", "); PA_SLOT(k); }
  if (argc == 0) buf_puts(&eb, "0");
  buf_printf(&eb, "}, %d))", kwpos);
  /* A call with a block (tblk, its proc): the direct casts above hand a
     Method none, so a Method enters its thunk with the block and a Proc
     takes it on the block channel, through sp_poly_callable_call_blk. */
  if (tblk >= 0) {
    eb.len = 0; if (eb.p) eb.p[0] = 0;
    if (pubs.p) { buf_puts(&eb, "("); buf_puts(&eb, pubs.p); }
    buf_printf(&eb, "sp_poly_callable_call_blk(_t%d, %d, (sp_int[%d]){", tv, argc, argc > 16 ? argc : 16);
    for (int k = 0; k < argc; k++) { if (k) buf_puts(&eb, ", "); PA_SLOT(k); }
    if (argc == 0) buf_puts(&eb, "0");
    buf_printf(&eb, "}, %d, _t%d)", kwpos, tblk);
  }
  if (pubs.p) buf_puts(&eb, ")");
  #undef PA_SLOT
  #undef PA_MARG
  /* Under promote the Method is poly-signatured, so PA_MARG passes it boxed
     values and the legacy-slot limitation does not apply. Otherwise a Method
     can be claimed when the call-site argument classes match the target's
     stamped per-position class: an sp_int scalar rides the slot, a bare
     pointer rides the (sp_int)(uintptr_t) launder, and a mixed list is fine
     as long as each position agrees. A float / by-value struct / poly argument
     cannot be classified and declines. The target property is stamped by
     method_legacy_int_abi at bind time; the call site cannot see it. A Method
     that fails either test falls through to the dispatch's NoMethodError
     default rather than being called with an ABI it cannot read. */
  /* a yielder read as a value (a Class value's Enumerator.new hands its
     block one, an_pin_value_enum_yielders; a static generator's is read back
     out of an Array or `(x; y)`): `y.yield(...)` is the generator's step */
  if (sp_streq(name, "yield") && tblk < 0) {
    Buf yb = {0}, yh = {0};
    buf_printf(&yb, "sp_yielder_yield_v(%d, ", argc);
    if (argc == 0) buf_puts(&yb, "NULL");
    else {
      buf_puts(&yb, "(sp_RbVal[]){");
      for (int k = 0; k < argc; k++) {
        char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[k]);
        if (k) buf_puts(&yb, ", ");
        if (atmp_ty[k] == TY_POLY) buf_puts(&yb, tn);
        else emit_proc_arg_boxed_h(c, atmp_ty[k], atmp_h && atmp_h[k], tn, proc_arg_box_hold(c, atmp_ty[k], &yh, 0), &yb);
      }
      buf_puts(&yb, "}");
    }
    buf_puts(&yb, ")");
    buf_printf(b, "if (%s_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_YIELDER && sp_yielder_live(_t%d)) { %s_t%d = ",
               guard ? guard : "", tv, tv, tv, yh.p ? yh.p : "", tr);
    if (ret == TY_POLY) buf_puts(b, yb.p);
    else emit_unbox_poly_ret(c, ret, yb.p, b);
    buf_puts(b, "; }\nelse ");
    free(yb.p); free(yh.p);
  }
  buf_printf(b, "if (%s_t%d.tag == SP_TAG_OBJ && (", guard ? guard : "", tv);
  emit_builtin_proc_test(c, id, name, tv, b);
  /* a Method is admitted on its stamped ABI, or on the thunk its bind site
     synthesized for any count the signature binds (#4542) */
  if (is_call_alias(name)) {
    buf_printf(b, " || (_t%d.cls_id == SP_BUILTIN_METHOD && (", tv);
    if (method_ok) {
      if (mabi_poly)
        buf_printf(b, "(((sp_BoundMethod *)_t%d.v.p)->fn"
                      " && sp_bm_poly_abi_ok((sp_BoundMethod *)_t%d.v.p, %d))", tv, tv, argc);
      else emit_bm_legacy_ok(b, tv, argc, method_sig);
      buf_puts(b, " || ");
    }
    buf_printf(b, "sp_bm_thunk_ok((sp_BoundMethod *)_t%d.v.p, %d)))", tv, argc);
  }
  buf_printf(b, ")) { %s_t%d = ", holds.p ? holds.p : "", tr);
  if (ret == TY_POLY) buf_puts(b, eb.p ? eb.p : "");
  else emit_unbox_poly_ret(c, ret, eb.p ? eb.p : "", b);
  buf_puts(b, "; }\nelse ");
  free(pubs.p); free(eb.p); free(holds.p);
  return 1;
}

int emit_poly_callable_spread_prearm(Compiler *c, int id, const char *name, int sa,
                                            const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, int st,
                                            const char *kwpos, int blk, int tv, int tr, TyKind ret, Buf *b) {
  if (!name || !is_call_or_yield(name)) return 0;
  g_cgp.needs_proc_poly_argslot = 1;
  int ta = ++g_tmp;
  buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && (", tv);
  emit_builtin_proc_test(c, id, name, tv, b);
  if (is_call_alias(name)) buf_printf(b, " || _t%d.cls_id == SP_BUILTIN_METHOD", tv);
  buf_printf(b, ")) { sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
  for (int k = 0; k < sa; k++) {
    char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[k]);
    buf_printf(b, " sp_PolyArray_push(_t%d, ", ta);
    if (atmp_ty[k] == TY_POLY) buf_puts(b, tn);
    else emit_boxed_repr(c, repr_rendered(c, atmp_ty[k], atmp_h && atmp_h[k]), tn, b);
    buf_puts(b, ");");
  }
  buf_printf(b, " sp_PolyArray_append_all(_t%d, _t%d); _t%d = ", ta, st, tr);
  char call[128];
  if (blk >= 0)
    snprintf(call, sizeof call, "sp_poly_callable_spread_blk(_t%d, sp_box_poly_array(_t%d), %s, _t%d)", tv, ta, kwpos, blk);
  else
    snprintf(call, sizeof call, "sp_poly_callable_spread(_t%d, sp_box_poly_array(_t%d), %s)", tv, ta, kwpos);
  if (ret == TY_POLY) buf_puts(b, call);
  else emit_unbox_poly_ret(c, ret, call, b);
  buf_puts(b, "; }\nelse ");
  return 1;
}

/* The setup statements a re-entered builtin emission spilled into g_pre
   since `mark`, taken out of it: they belong inside the arm that runs the
   emission, not ahead of the dispatch, where they would run for every
   receiver and before the receiver is in its temp. NULL when nothing
   spilled. */
static char *poly_arm_take_pre(size_t mark) {
  if (!g_pre || g_pre->len <= mark) return NULL;
  char *t = sp_xstrdup(g_pre->p + mark);
  g_pre->len = mark; g_pre->p[mark] = 0;
  return t;
}

/* Is argument v held boxed by the poly dispatch for its nil alone, an
   Integer or a Float that can be nil (emit_poly_method_dispatch)? A builtin
   arm that re-enters the call reads it as that oint (bind_poly_arg_temp),
   and converts it where the method does. */
static int poly_arg_held_oint(Compiler *c, int v, TyKind held) {
  return held == TY_POLY && oint_kind(repr_as_ty(c, v)) && repr_has_opt(c, v);
}
/* Bind argument v of a re-entered builtin arm to the dispatch's temp _t<tn>
   (held as `held`): the temp as it is, or one held boxed for its nil as the
   oint it holds. */
int bind_poly_arg_temp(Compiler *c, int v, TyKind held, int tn) {
  if (poly_arg_held_oint(c, v, held))
    return view_bind_o(v, "%s(_t%d)", oint_unbox(repr_as_ty(c, v)), tn);
  return view_bind_temp(v, tn);
}

/* The receiver of the push being emitted whose builtin arms box their new
   Array as the general one (an_push_lifts_boxed), and the kinds the push
   stores */
int g_lift_recv = -1, g_lift_kinds = 0;
/* Resolve the answer while the arm's receiver, call name and result type
   are pinned. The box may be emitted after those views have been restored. */
static Repr emit_builtin_arm_result(Compiler *c, int id, TyKind bt, Buf *b) {
  Repr result = repr_rendered(c, bt, bt == TY_STRING && repr_native_call_handle(c, id));
  /* The enclosing dispatch can itself be asked for a handle. That
     request belongs to the join, never to a byte-producing arm. */
  int nh = bt == TY_STRING ? view_push_native_handle(result.handle ? id : -1) : -1;
  emit_expr(c, id, b);
  if (nh >= 0) view_pop(c, nh);
  return result;
}

/* A builtin arm's answer `text`, typed bt, boxed. The Array a builtin of a
   name that builds one (fresh_array_builtin_name) answers for the receiver
   of such a push is held by nothing else: one whose kind cannot take what
   the push stores is boxed as the general Array, which can. */
static void emit_builtin_arm_boxed(Compiler *c, int id, Repr source, const char *text, Buf *b) {
  TyKind bt = source.as_ty;
  int fits = bt == TY_INT_ARRAY ? AN_LIFT_INT : bt == TY_FLOAT_ARRAY ? (AN_LIFT_INT | AN_LIFT_FLOAT)
           : bt == TY_STR_ARRAY ? AN_LIFT_STRING : 0;
  /* (...and one the analysis marked, whose box a store of another kind reaches: widen_boxed_array_sources) */
  int marked = repr_array_box_lift(c, id, bt);
  const char *to_pa = fits && ((id == g_lift_recv && (g_lift_kinds & ~fits)) || marked) &&
                      nt_name_has(c->nt, id, BN_FRESH_ARRAY_BUILTIN_NAME) ? repr_array_to_poly_fn(bt, 1) : NULL;
  if (!to_pa) {
    emit_boxed_repr(c, source, text, b);
    return;
  }
  Buf t; memset(&t, 0, sizeof t);
  buf_printf(&t, "%s(%s)", to_pa, text);
  emit_boxed_text(c, TY_POLY_ARRAY, t.p, b);
  free(t.p);
}

static int poly_prearm_args_fit(Compiler *c, int id, int argc, const int *argv,
                                const TyKind *atmp_ty, const unsigned char *atmp_h) {
  for (int a = 0; a < argc; a++) {
    if (nt_kind(c->nt, argv[a]) == NK_SplatNode) {
      if (atmp_ty[a] != TY_POLY_ARRAY) return 0;
      continue;
    }
    if (poly_arm_reads_arg_temp(c, id, argv[a]) &&
        (repr_as_ty(c, argv[a]) != atmp_ty[a] || (atmp_h && atmp_h[a])) &&
        !poly_arg_held_oint(c, argv[a], atmp_ty[a]))
      return 0;
  }
  return 1;
}

/* A genuine String reaching the poly method dispatch because a user class
   happens to own the name. The switch below has an arm per user class and
   none for a String, so the call raised NoMethodError for a method String has
   -- openssl's buffering.rb defines `getbyte`, and `require "openssl"` then
   broke every `str.getbyte(i)` on a run-time-typed receiver in the program
   (#4816).

   The invariant is the container arm's, one paragraph down: a user class
   owning a name must not change what a builtin receiver does. So rather than
   grow the tag tables above one name at a time, re-enter the ordinary call
   emission with g_poly_builtin_arm set -- inside the arm the value IS a
   String, so the user classes owning the name are not candidates and the poly
   String surface serves the call exactly as it would in a program with no
   user class of that name. The receiver is handed over as the guarded temp,
   which is a value with no side effects, so an emitter that reads it twice is
   safe.

   The call's own type is the slot the dispatch assigns into (both are
   comp_ntype of the node), so the re-entered emission needs no conversion:
   the poly String arms already shape their answer to it. */
static int emit_poly_str_prearm(Compiler *c, int id, int recv, const char *name,
                                int argc, const int *argv, const int *atmp,
                                const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr,
                                Buf *b) {
  const NodeTable *nt = c->nt;
  /* `to_i(base)` is String's alone: the radix form, which the other
     builtins' zero-argument to_i refuses */
  if (recv < 0 || !name || !(poly_string_read_p(name) || (argc == 1 && is_to_i_name(name)))) return 0;
  if (nt_ref(nt, id, "block") >= 0) return 0;
  if (argc > 0 && (!atmp || !atmp_ty)) return 0;
  if (g_arm.pd_skip == id || g_argov.n + argc + 1 > MAX_ARG_OVERRIDE) return 0;
  /* The program's own String method of the name (`class String; def b`) is a class arm of the switch: this arm, ahead of
     it, ran the builtin. */
  { MethodLookup ml = { .def_class = -1 };
    int sci = comp_core_class(c, CORE_STRING);
    if (sci >= 0 && cplan_method_target(c, id, sci, name, 0, &ml) >= 0 && ml.def_class == sci) return 0; }
  /* The arguments were hoisted into temps ahead of the arms, so the arm has
     to read THOSE and not re-emit the expressions: an argument with a side
     effect would otherwise run twice, once per arm. Each temp was declared
     with emit_ctype of its node's own type, so the substitution is
     type-correct wherever the emission reads it -- except for the boxed
     fallback a nil/void/unresolved argument takes, whose temp is an sp_RbVal
     the node's type does not describe. Decline those; one held boxed for
     its nil alone is read as its oint (bind_poly_arg_temp), and a String
     held as its handle as the handle's bytes (ran_first_bind_read). */
  if (!poly_prearm_args_fit(c, id, argc, argv, atmp_ty, NULL)) return 0;
  /* The emitters read the node's own type to pick their shape, and this node
     was widened to poly to hold both answers. Restore the builtin-only type
     analyze recorded (`lstrip` lowers to a boxed value, `sub` to a raw
     `const char *`), then box the result back into the dispatch's slot. */
  TyKind bt = (c->poly_builtin_ty && id < c->node_cap)
                ? c->poly_builtin_ty[id] : TY_UNKNOWN;
  /* The arm and the user arms share one C temp, so the builtin answer has to
     fit the slot the dispatch assigns into: either the slot is poly and the
     answer is boxed into it, or the two already agree. */
  if (bt == TY_UNKNOWN) return 0;
  if (ret != TY_POLY && bt != ret) return 0;
  /* A pre-arm above may already have recognised the String tag for this very
     receiver (`encode` and `unpack1` have one of their own). The temp is
     unique to this dispatch, so its name is what tells them apart: a second
     arm on the same tag is unreachable, and the one already there is the more
     specific. */
  { char seen[48];
    snprintf(seen, sizeof seen, "if (sp_rbval_is_string(_t%d))", tv);
    if (b->p && strstr(b->p, seen)) return 0; }
  view_bind_temp(recv, tv);
  int pa_kept = 0;
  /* Only an argument that can RUN something, or a read a later one can
     change, needs the hoisted temp (poly_arm_reads_arg_temp): a literal
     re-emits identically, and for a pattern argument the emitter needs the
     literal itself, which it compiles into a static regexp -- handed the temp
     instead, `str.match("x")` matched nothing. */
  int nov = 0;
  for (int a = 0; a < argc; a++) {
    if (!poly_arm_reads_arg_temp(c, id, argv[a])) continue;
    if (atmp_h && atmp_h[a]) ran_first_bind_read(argv[a], atmp[a]);
    else bind_poly_arg_temp(c, argv[a], atmp_ty[a], atmp[a]);
    nov++;
  }
  /* the result slot's form, as the dispatch seeded it: an Integer / Float
     answer that can be nil is held as the oint */
  int slot_o = oint_kind(ret) && repr_opt_producer(c, id);
  int va = view_push_arm(id, g_arm.prbd_skip, 1);
  g_arm.arm_cls = "String";
  /* Some of these arms hoist a statement into the prelude -- the `const char
     *_tN = sp_poly_recv_s(recv, "<name>")` that roots the receiver's bytes
     across the call. Ahead of the dispatch that statement would run for
     EVERY receiver, and before the dispatch assigns the receiver its temp,
     so it moves into the arm (poly_arm_take_pre). */
  size_t sv_pre = g_pre ? g_pre->len : 0;
  int vw = view_push(c, id, bt);
  Buf ib; memset(&ib, 0, sizeof ib);
  /* `to_i(base)`: String's own, read off the tagged receiver -- the call
     re-read over the still-boxed receiver reaches the program's to_i, not
     String's */
  if (argc == 1 && is_to_i_name(name) && bt == TY_INT) {
    Buf nb; memset(&nb, 0, sizeof nb);
    buf_printf(&nb, "sp_str_to_i_base(sp_poly_recv_s(_t%d, \"to_i\"), ", tv);
    emit_int_expr(c, argv[0], &nb); buf_puts(&nb, ")");
    if (ret == TY_POLY) emit_boxed_text(c, bt, nb.p, &ib);
    else if (slot_o) buf_printf(&ib, "sp_oint_of(%s)", nb.p);
    else buf_puts(&ib, nb.p);
    free(nb.p);
  }
  else if (ret == TY_POLY && bt != TY_POLY) {
    Buf nb; memset(&nb, 0, sizeof nb);
    Repr source = emit_builtin_arm_result(c, id, bt, &nb);
    /* a raise token stays bare, for the test below */
    if (nb.p && (emitted_no_method(nb.p) || strncmp(nb.p, "sp_raise_poly_nomethod(", 23) == 0))
      buf_puts(&ib, nb.p);
    else emit_builtin_arm_boxed(c, id, source, nb.p ? nb.p : "0", &ib);
    free(nb.p);
  }
  /* into an oint slot the String's answer goes in its own form, lifted
     when it is plain (node_is_oint asks the builtin alone in the arm) */
  else if (slot_o) emit_oint_expr(c, id, ret, &ib);
  else emit_expr(c, id, &ib);
  view_pop(c, vw);
  view_pop(c, va);
  view_unbind(g_argov.n - (nov + 1));
  char *arm_pre = poly_arm_take_pre(sv_pre);
  /* an emission that fell through to the raise token adds nothing: leave the
     String tag on the switch's own default so the message is the same */
  if (!ib.p || emitted_no_method(ib.p) ||
      strncmp(ib.p, "sp_raise_poly_nomethod(", 23) == 0) {
    free(ib.p); free(arm_pre);
    if (g_plan_check) pa_observe_at(id, PA_TRIAL, PA_KEY_TRIAL + PT_STR, -1, TY_UNKNOWN, pa_kept);
    return 0;
  }
  /* The guard selects the builtin String arm for eligible handle boxes. */
  buf_puts(b, "if ("); emit_str_kind_test(c, name, STROWN_PUBLIC, b, "_t%d", tv);
  buf_printf(b, ") { %s _t%d = %s; }\nelse ", arm_pre ? arm_pre : "", tr, ib.p);
  free(ib.p); free(arm_pre);
  if (g_plan_check) pa_observe_at(id, PA_TRIAL, PA_KEY_TRIAL + PT_STR, -1, TY_UNKNOWN, 1);
  return 1;
}

/* Pass the dispatch's block proc and evaluated arguments to the copy,
   with the receiver in its first positional slot. */
static int emit_poly_bigint_block(Compiler *c, int id, int bc, int argc, const PolyArgs *A, int blk_tmp,
                                  TyKind ret, int tv, int tr, Buf *b) {
  const NodeTable *nt = c->nt;
  int ban = 0; const int *bav = nt_call_args(nt, bc, &ban);
  int mi = call_target(c, bc, -1, nt_str(nt, bc, "name"), CT_TOP, NULL);
  if (mi < 0 || !bav || ban != argc + 1 || tr < 0) return 0;
  if (c->scopes[mi].yields && (mi = scope_proc_form_of(c, mi)) < 0) return 0;
  Scope *ks = &c->scopes[mi];
  TyKind kr = repr_method_ret_ty(ks);
  int slot_o = oint_kind(ret) && repr_opt_producer(c, id);
  if (!method_is_void(ks) && ret != TY_POLY && (kr != ret || slot_o || method_ret_is_oint(ks))) return 0;
  int n = A->pos_argc + 1;
  int *tmps = sp_xcalloc((size_t)n * 2, sizeof *tmps), *htmps = tmps + n;
  TyKind *tys = sp_xmalloc(sizeof *tys * (size_t)n);
  unsigned char *hs = sp_xcalloc((size_t)n, 1);
  tmps[0] = ++g_tmp; tys[0] = TY_BIGINT;
  for (int a = 1; a < n; a++) {
    tmps[a] = A->atmp[a - 1]; tys[a] = A->atmp_ty[a - 1];
    hs[a] = A->atmp_h && A->atmp_h[a - 1]; htmps[a] = A->htmp ? A->htmp[a - 1] : 0;
  }
  PolyArgs args = { bav, n, tmps, tys, hs, A->kw, htmps };
  Buf cb = {0}, pre = {0};
  buf_puts(&cb, mc_method(c, ks));
  buf_puts(&cb, "(");
  ArgLayout L;
  poly_arm_layout(c, ks, &args, &L);
  emit_poly_arm_args(c, ks, ks, &L, &args, NULL, "", &pre, &cb);
  arg_layout_free(&L);
  emit_cmethod_block_arg(c, id, ks, blk_tmp, &cb);
  buf_puts(&cb, ")");
  buf_printf(b, "if (_t%d.tag == SP_TAG_BIGINT) { sp_Bigint *_t%d = (sp_Bigint *)_t%d.v.p; %s ", tv, tmps[0], tv, pre.p ? pre.p : "");
  if (method_is_void(ks)) buf_puts(b, cb.p);
  else {
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY && kr != TY_POLY) emit_boxed_ret_call(c, ks, cb.p, b);
    else buf_puts(b, cb.p);
  }
  buf_puts(b, "; }\nelse ");
  free(cb.p); free(pre.p); free(tmps); free(tys); free(hs);
  return 1;
}

/* A Bignum reaching a dispatch of a method the program's Integer reopening
   defines. The switch's Integer arm is the class's method over a machine
   Integer, and a Bignum's tag keyed to no arm, so the builtin of the name
   answered (`bit_length`) or NoMethodError was raised. The call carries a
   call of its copy typed for a Bignum self (bx_big_call,
   desugar_builtin_scalar_calls): emitted with the box's Bignum in the
   receiver's place and the arguments' temps, it is the Bignum's arm. */
static int emit_poly_bigint_copy_arm(Compiler *c, int id, int argc, const PolyArgs *A, int blk_tmp,
                                     TyKind ret, int tv, int tr, Buf *b) {
  const NodeTable *nt = c->nt;
  int bc = (int)nt_int(nt, id, "bx_big_call", -1);
  if (bc < 0 || g_arm.pd_skip == id) return 0;
  if (nt_int(nt, bc, "bx_big_block", 0))
    return emit_poly_bigint_block(c, id, bc, argc, A, blk_tmp, ret, tv, tr, b);
  const int *argv = A->argv, *atmp = A->atmp;
  const TyKind *atmp_ty = A->atmp_ty;
  const unsigned char *atmp_h = A->atmp_h;
  int ban = 0; const int *bav = nt_call_args(nt, bc, &ban);
  if (!bav || ban != argc + 1 || g_argov.n + argc + 1 > MAX_ARG_OVERRIDE) return 0;
  if (argc > 0 && (!atmp || !atmp_ty)) return 0;
  /* (the arguments are read from the temps the dispatch evaluated them
     into, as the String pre-arm reads them) */
  if (!poly_prearm_args_fit(c, id, argc, argv, atmp_ty, atmp_h)) return 0;
  TyKind bt = repr_as_ty(c, bc);
  int slot_o = oint_kind(ret) && repr_opt_producer(c, id);
  if (bt == TY_UNKNOWN || (ret != TY_POLY && (bt != ret || slot_o))) return 0;
  ViewMark mark = view_mark();
  view_bind(bav[0], "((sp_Bigint *)_t%d.v.p)", tv);
  for (int a = 0; a < argc; a++)
    if (nt_kind(nt, argv[a]) == NK_SplatNode)
      view_bind_typed_temp(c, nt_ref(nt, argv[a], "expression"), atmp[a], TY_POLY_ARRAY);
    else if (poly_arm_reads_arg_temp(c, id, argv[a])) bind_poly_arg_temp(c, argv[a], atmp_ty[a], atmp[a]);
  size_t sv_pre = g_pre ? g_pre->len : 0;
  Buf nb; memset(&nb, 0, sizeof nb);
  emit_expr(c, bc, &nb);
  view_unwind(mark);
  char *arm_pre = poly_arm_take_pre(sv_pre);
  Buf ib; memset(&ib, 0, sizeof ib);
  if (ret == TY_POLY && bt != TY_POLY) emit_boxed_text(c, bt, nb.p ? nb.p : "0", &ib);
  else buf_puts(&ib, nb.p ? nb.p : "0");
  buf_printf(b, "if (_t%d.tag == SP_TAG_BIGINT) { %s _t%d = %s; }\nelse ", tv, arm_pre ? arm_pre : "", tr, ib.p);
  free(nb.p); free(ib.p); free(arm_pre);
  return 1;
}
/* C methods on Integer can take the boxed Bignum directly. */
static int emit_poly_bigint_prearm(Compiler *c, int id, int argc, const PolyArgs *A, int blk_tmp,
                                   TyKind ret, int tv, int tr, Buf *b) {
  const NodeTable *nt = c->nt;
  if (emit_poly_bigint_copy_arm(c, id, argc, A, blk_tmp, ret, tv, tr, b)) return 1;
  const int *argv = A->argv, *atmp = A->atmp;
  const TyKind *atmp_ty = A->atmp_ty;
  const unsigned char *atmp_h = A->atmp_h;
  if (!c->n_cext_extensions || ret != TY_POLY || g_arm.pd_skip == id || nt_ref(nt, id, "block") >= 0 ||
      (argc > 0 && (!atmp || !atmp_ty))) return 0;
  int k = comp_core_class(c, CORE_INTEGER);
  int mi = k >= 0 ? cplan_method_target(c, id, k, nt_str(nt, id, "name"), CT_METHODS, NULL) : -1;
  int def = mi >= 0 ? c->scopes[mi].def_node : -1;
  if (def < 0) return 0;
  int slot = (int)nt_int(nt, def, "cext_function", -1);
  int ext = (int)nt_int(nt, def, "cext_extension", 0) - 1;
  if (slot < 0 || ext < 0 || ext >= c->n_cext_extensions) return 0;
  int arity = (int)nt_int(nt, def, "cext_arity", 0);
  for (int a = 0; a < argc; a++) {
    int kind = nt_kind(nt, argv[a]);
    if (kind == NK_KeywordHashNode || kind == NK_SplatNode || kind == NK_ForwardingArgumentsNode) return 0;
  }
  const int ta = ++g_tmp;
  buf_printf(b, "if (_t%d.tag == SP_TAG_BIGINT) { SP_GC_SAVE(); ", tv);
  emit_root_new(b, "sp_PolyArray", ta, "");
  /* (an argument which the dispatch evaluated into a temp is boxed from the temp) */
  for (int a = 0; a < argc; a++) {
    buf_printf(b, " sp_PolyArray_push(_t%d, ", ta);
    if (poly_arm_reads_arg_temp(c, id, argv[a])) {
      char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[a]);
      emit_boxed_repr(c, repr_rendered(c, atmp_ty[a], atmp_h && atmp_h[a]), tn, b);
    }
    else emit_boxed(c, argv[a], b);
    buf_puts(b, ");");
  }
  buf_printf(b, " _t%d = sp_cext_invoke(&_sp_cext_%d, %d, %d, _t%d, _t%d, NULL); }\nelse ", tr,
             ext, slot, arity, tv, ta);
  return 1;
}

/* Last resort before the switch's raising default: ask the ordinary call
   emission what a builtin receiver would answer, and make that the default
   arm. The dispatch is only reached because a user class owns the name, so
   inside the arm the value is NOT one of those classes -- g_poly_builtin_arm
   says so, and user_defines_or_reads then answers 0 for every guard that
   consults it, which is what lets the builtin surface serve the call exactly
   as it would in a program with no user class of that name.

   This is the same re-entry the container arm (#3459) and the String tag
   pre-arm (#4816) use. Having it here is what stops the numeric table above
   from needing a row per name: a name the table does not carry gets whatever
   the surface serves, and a name it does carry keeps the table's arm, which
   is the one measured against.

   Cost, since it is paid at every dispatch that would otherwise raise: 2212
   such sites across the 3827-program corpus, 0.6 per program, against 3.05s
   to emit the whole corpus. The ask is one expression emission into a
   throwaway buffer.

   Both dispatches call it, the one with arguments only where no arm has
   written the `default:` label yet (#4831). The builtin answer is asked
   whenever the analysis did not record one: it records it only for a name
   some user method answers at the call's arity, and `a.fill(v, 1, 2)`
   beside a five-argument user fill has none.

   Like the String pre-arm, it moves whatever the emission hoists into the
   prelude into the arm itself -- the `sp_poly_array_recv` an Array mutator
   works on, the write-back after it -- since ahead of the switch it would run
   for every receiver. An argument with a side effect reads the temp the
   dispatch already hoisted rather than run twice; a block is spliced into
   the arm by the builtin emission, as a user arm takes it as a proc, and
   only one of them runs. It declines where the emission is a raise token,
   which adds nothing over the default already there, and where the slot the
   switch assigns is typed for something the builtin answer is not. */
/* The methods every object has, which take no block: a forwarder
   (`def respond_to?(*, **, &) = target.respond_to?(*, **, &)`) hands them
   its arguments as one splatted list. */
static int universal_object_method(const char *name) {
  static const char *const U[] = { "respond_to?", "is_a?", "kind_of?", "instance_of?",
    "inspect", "to_s", "==", "!=", "eql?", "equal?", "hash", "nil?", "frozen?",
    "class", "object_id", "===", NULL };
  for (int k = 0; U[k]; k++) if (sp_streq(name, U[k])) return 1;
  return 0;
}
/* an anonymous `**` / `&` handed on: no operand, or the local the
   parser's desugar gave the anonymous parameter (`__anon_kwrest`, ...) */
static int anon_forward_ref(const NodeTable *nt, int v) {
  if (v < 0) return 1;
  const char *nm = nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
  return nm && strncmp(nm, "__anon_", 7) == 0;
}
/* Set while the spread default re-reads a splat-forwarded call that keeps
   its block (emit_poly_builtin_default_spread), whose block the dispatch
   built once: only there do the iterators below take the builtin's arm. */
int g_spread_blk_arm;
/* The iterators that answer their receiver, boxed into a call answering a
   box: `h.each_pair(*, &)` forwarded beside a program class's own each_pair. */
static int poly_recv_iter_name(const char *name) {
  return is_each_name(name) || sp_streq(name, "each_pair") || sp_streq(name, "each_value") ||
         sp_streq(name, "each_key") || sp_streq(name, "each_with_index") || sp_streq(name, "reverse_each");
}
static int emit_poly_builtin_default_at(Compiler *c, int id, int recv, const char *name,
                                        int argc, const int *argv, const int *atmp,
                                        const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr,
                                        int label, Buf *b);
/* A lone splat (`*`, `*args`, the `...`/`(*, **, &)` forward) into one of
   those methods, whose list length only the run time knows: the builtin
   answer for each count the method can take, chosen by the list's length.
   The elements stand in as fresh nodes bound to the list's slots, the call
   read with them as its arguments; a `**` beside the splat (an anonymous
   forward, empty for a method that takes no keywords) and the `&` are left
   out of that reading. Any other length is CRuby's ArgumentError. */
static void bi_generic_owner_test(const char *cls, const char *name, int tv, Buf *b);   /* below */
/* ...or, each after a `||`, an instance of a program class whose `name` is Enumerable's, walked by the class's each */
static void bi_enum_class_tests(Compiler *c, const char *name, int tv, Buf *b) {
  if (core_method_vis("Enumerable", name, 0, NULL) <= 0) return;
  for (int k = 0; k < c->nclasses; k++)
    if (comp_enum_reaches(c, k) > 0 && !cplan_undefined(c, k, 0, name) && cplan_enum_helper_hook(c, k, "__enum_to_a").mi >= 0)
      buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)", tv, tv, k);
}
/* Does the builtin `name` leave its block unused where it is given two arguments: `x.inject(10, :+) { }`,
   `x.sub("a", "b") { }`? */
static int poly_pair_unreads_block(const char *name) {
  return is_reduce_alias(name) || is_substitution(name);
}
/* the Enumerable predicates, whose one argument is a pattern: on the universal names' route */
static int spread_pattern_pred(const char *name) {
  return is_quantifier(name);
}
/* The bare Kernel function `name` given the list in temp `lt` as its splat, its answer boxed into `_t<tr>`: a
   dispatch's default (emit_poly_builtin_default_spread). An instance of a class in lack[0..nlack) raises
   NoMethodError, as the default did. With `io`, a receiver `_t<tv>` that is an IO takes IO's puts or print of each
   element instead. 0 where the function's emission refuses. */
static int emit_kernel_fn_whole_splat(Compiler *c, int kc, const char *name, int io, int tv, int lt, int tr,
                                      int label, const int *lack, int nlack, Buf *b) {
  const NodeTable *nt = c->nt;
  if (!sp_streq(nt_str(nt, kc, "name"), name)) return 0;
  int argc;
  const int *args = nt_call_args(nt, kc, &argc);
  if (argc != 1) return 0;
  int lv = nt_ref(nt, args[0], "expression");
  int slot = view_substitute_temp(lv, lt);
  Buf one; memset(&one, 0, sizeof one);
  Buf *sv_pre = g_pre, pre; memset(&pre, 0, sizeof pre);
  g_pre = &pre;
  emit_boxed(c, kc, &one);
  g_pre = sv_pre;
  view_unbind(slot);
  if (!one.p) { free(pre.p); return 0; }
  if (label) buf_puts(b, " default:");
  for (int k = 0; k < nlack; k++)
    buf_printf(b, " if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) { sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break; }",
               tv, tv, lack[k], name, tv);
  if (io) {
    int puts = is_puts_name(name);
    buf_printf(b, " if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && _t%d.v.p) {"
                  " for (sp_int _i = 0; _i < _t%d->len; _i++) %s(_t%d, sp_PolyArray_get(_t%d, _i));",
               tv, tv, tv, lt, puts ? "sp_poly_puts_to" : "sp_poly_print_to", tv, lt);
    if (puts) buf_printf(b, " if (_t%d->len == 0) sp_poly_puts_nl_to(_t%d);", lt, tv);
    else if (g_cgp.uses_ors) buf_printf(b, " sp_File_print_ors((sp_File *)_t%d.v.p);", tv);
    buf_printf(b, " _t%d = sp_box_nil(); break; }", tr);
  }
  buf_printf(b, " { %s_t%d = %s; } break;", pre.p ? pre.p : "", tr, one.p);
  free(pre.p); free(one.p);
  return 1;
}
static int emit_poly_builtin_default_spread(Compiler *c, int id, int recv, const char *name,
                                            int argc, const int *argv, const int *atmp,
                                            TyKind ret, int tv, int tr, int label, Buf *b) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (and the Enumerable predicates, whose one argument is a pattern: a program class's own `none?` beside an Array
     or a Hash in the receiver left only the class's arm, and the builtin's raised NoMethodError) */
  int pred = spread_pattern_pred(name);
  if (argc < 1 || argc > 2) return 0;
  if (nt_kind(nt, argv[0]) != NK_SplatNode) return 0;
  /* (and any builtin name whose counts CRuby's tables give, up to two: a
     dispatch beside a program class's own method of the name, `o.first(*a)`
     through a send with a class that defines first, reached this default
     with the splat, which no count's builtin reads, and raised NoMethodError
     for an Array. Not the key-list readers, which read the list themselves) */
  int uni = universal_object_method(name) || pred, lo = 0, hi = 2;
  /* (a predicate's counts are the builtin's: a count past them is CRuby's
     ArgumentError, where an arm for it was some class's emitter, an Array's
     none? given two raising NoMethodError) */
  int pspan = pred && builtin_name_arity_span(name, 0, &lo, &hi) && hi >= 0 && hi <= 2 && lo <= hi;
  if (pred && !pspan) { lo = 0; hi = 2; }
  /* (a boxed Array slot takes each count's Array answer as one:
     `o.take(*a)` beside a class's own take answering an Array) */
  /* (and a Kernel function's, where the call reaches a private one: a send's arm, `t.__send__(:Integer, *args)`
     beside a program class's own Integer, whose other receivers take Kernel's as the fixed-count call does. Its
     counts are the function's: the instance methods' table lists Integer as Object's, of any count) */
  int kfn = !uni && !nt_vis_enforce(nt, id) && nt_send_blind(nt, id) &&
            builtin_kernel_fn_span(name, 0, &lo, &hi);
  /* (a Kernel function of any count, `t.__send__(:puts, *list)` beside a program class's own puts, the list longer
     than the arms per count: the bare function given the whole list, Kernel's on every receiver but an IO, which
     takes IO's own puts or print. It raised NoMethodError for the receivers that do not define it, where CRuby's
     send runs Kernel's) */
  int kc = (int)nt_int(nt, id, "kernel_spread", 0) - 1;
  if (!uni && !kfn && argc == 1 && ret == TY_POLY && tr >= 0 && kc >= 0) {
    const char *own[8];
    int no = builtin_recv_owner_classes(name, own, 8);
    int io = no == 1 && sp_streq(own[0], "IO") && is_text_print(name);
    /* (an instance of a class without Kernel's function, a blank slate or one that undefines it, raises as the
       default did: the test ahead of the arm) */
    int lack[16], nl = cplan_kernel_lacking_classes(c, recv, name, lack, 16);
    if (nl >= 0 && (no == 0 || io) && emit_kernel_fn_whole_splat(c, kc, name, io, tv, atmp[0], tr, label, lack, nl, b))
      return 1;
  }
  if (!uni && ((ret != TY_POLY && ret != TY_POLY_ARRAY && !is_match_p_name(name)) || poly_splat_keyed(name) ||
               (!kfn && !builtin_name_arity_span(name, 0, &lo, &hi)) || hi < 0 || hi > 2 || lo > hi))
    return 0;
  /* (written keywords, `x.round(*a, half: :up)`, are each count's last argument, read from the temps the dispatch
     evaluated their values into) */
  int kw = spread_written_keywords(nt, id);
  if (argc == 2 && kw < 0) {
    if (nt_kind(nt, argv[1]) != NK_KeywordHashNode) return 0;
    int ne = 0; const int *el = nt_arr(nt, argv[1], "elements", &ne);
    if (ne != 1 || nt_kind(nt, el[0]) != NK_AssocSplatNode || !anon_forward_ref(nt, nt_ref(nt, el[0], "value"))) return 0;
  }
  int blk = nt_ref(nt, id, "block");
  /* (a forwarded `&b` too, a local, to a reader that leaves it unused) */
  int bx = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  int blk_unused = bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode && builtin_read_ignores_block(name);
  /* (a predicate's list that is not empty, quant_splat_block_split: the
     pattern's form at every count, where the block goes unused) */
  int pat_only = pred && nt_int(nt, id, "qsplat_nonempty", 0);
  int fwd_absent = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode &&
                   resolve_forwarded_block(c, blk) < 0 && !forwarded_real_proc(blk, -1);
  /* (a block the method reads, a literal or a forwarded `&`, goes on with
     each count's call: `def each_pair(*, &) = h.each_pair(*, &)` beside a
     program class's own each_pair answered without running it, and a named
     or literal block raised NoMethodError) */
  int keep_blk = blk >= 0 && !pat_only && !blk_unused && !fwd_absent && !builtin_read_ignores_block(name);
  /* (a forwarded `&b` is nil where the method was called with no block, and each count's call then has none: held is
     the proc to test, or the body is inlined at such a call and it is gone) */
  Buf held; memset(&held, 0, sizeof held);
  int gone = fwd_absent && !pat_only && !blk_unused && !builtin_read_ignores_block(name);
  if (keep_blk && bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode && an_fwd_block_may_be_nil(c, id)) {
    int given = resolve_forwarded_block(c, blk);
    const char *ref = forwarded_real_proc(blk, given);
    int gx = given >= 0 && nt_kind(nt, given) == NK_BlockArgumentNode ? nt_ref(nt, given, "expression") : -1;
    if (ref) buf_puts(&held, ref);
    else if (gx >= 0 && nt_kind(nt, gx) == NK_LocalVariableReadNode && repr_as_ty(c, gx) == TY_PROC) emit_expr(c, gx, &held);
  }
  if (blk >= 0 && !pat_only && !keep_blk && !fwd_absent && (nt_kind(nt, blk) != NK_BlockArgumentNode || (!anon_forward_ref(nt, bx) && !blk_unused))) return 0;
  const BuiltinSpread *prepared = cplan_spread(c, id);
  /* A call synthesized after analysis has no source entry. Keep its
     private operands out of the settled table. */
  BuiltinSpread spread = prepared ? *prepared : an_spread_operands(c, id);
  int *el = spread.el, *an = spread.args;
  Buf arms; memset(&arms, 0, sizeof arms);
  int any = 0;
  /* (keywords a builtin takes as a Hash are one of its counts) */
  int counted = kw >= 0 && spread_keywords_count(name);
  /* (blo..bhi: the counts taken where the block is there. inject takes none with one, and at least one without) */
  int blo = lo, bhi = hi;
  if (keep_blk && !uni && !kfn) builtin_span_join_block(name, &blo, &bhi);
  int n0 = blo - counted < 0 ? 0 : blo - counted;
  for (int n = pat_only && n0 < 1 ? 1 : n0; n <= bhi - counted; n++) {
    int blk_only = n + counted < lo || n + counted > hi;
    /* the text conversions with no argument: the runtime's own answer for
       the value (re-entered, the emission folds the empty forward) */
    if (n == 0 && kw < 0 && is_text_conversion(name) &&
        (ret == TY_POLY || ret == TY_STRING)) {
      buf_printf(&arms, " if (_t%d->len == 0) { _t%d = sp_poly_%s%s(_t%d); break; }", atmp[0], tr,
                 name, ret == TY_POLY ? "_box" : "", tv);
      any = 1;
      continue;
    }
    if (n == 0 && kw < 0 && !keep_blk && sp_streq(name, "transform_keys!") && (ret == TY_POLY || ret == TY_ENUMERATOR)) {
      buf_printf(&arms, " if (_t%d->len == 0) { _t%d = %ssp_enum_bang_new(_t%d, SPL(\"transform_keys!\"))%s; break; }",
                 atmp[0], tr, ret == TY_POLY ? "sp_box_nullable_obj((void *)(" : "", tv,
                 ret == TY_POLY ? "), SP_BUILTIN_ENUMERATOR)" : "");
      any = 1;
      continue;
    }
    if (((n == 1 && kw < 0) || (n == 0 && kw >= 0)) && !keep_blk && is_transform_keys_family(name) &&
        (ret == TY_POLY || ty_is_hash(ret))) {
      int bang = sp_streq(name, "transform_keys!");
      Buf mb = {0}, cb = {0};
      if (kw >= 0) {
        Buf kpre = {0}, kv = {0};
        Buf *sv = cg_pre_capture(&kpre);
        emit_boxed(c, kw, &kv);
        cg_pre_restore(sv);
        buf_puts(&mb, "({ "); buf_drain_to(&kpre, &mb);
        buf_printf(&mb, "%s; })", kv.p ? kv.p : "sp_box_nil()");
        free(kv.p);
      } else {
        buf_printf(&mb, "sp_PolyArray_get(_t%d, 0)", atmp[0]);
      }
      buf_printf(&cb, "sp_poly_transform_keys%s_mapping(_t%d, %s, NULL)",
                 bang ? "_bang" : "", tv, mb.p ? mb.p : "sp_box_nil()");
      buf_printf(&arms, " if (_t%d->len == %d) { _t%d = ", atmp[0], n, tr);
      if (ret == TY_POLY) buf_puts(&arms, cb.p); else emit_unbox_text(c, ret, cb.p, &arms);
      buf_puts(&arms, "; break; }");
      free(mb.p); free(cb.p);
      any = 1;
      continue;
    }
    /* (find_index of a value, a family of its own in the fixed-count dispatch (PB_ND_FIND_INDEX): the block, if any,
       goes unused) */
    if (n == 1 && kw < 0 && ret == TY_POLY && is_find_index(name)) {
      int t = ++g_tmp;
      buf_printf(&arms, " if (_t%d->len == 1 && _t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) {"
                        " _t%d = sp_box_oint(sp_poly_arr_index_val(_t%d, sp_PolyArray_get(_t%d, 0), 0)); break; }",
                 atmp[0], tv, tv, tr, tv, atmp[0]);
      buf_printf(&arms, " if (_t%d->len == 1) { sp_oint _t%d; if (sp_poly_enum_find_index_val(_t%d, sp_PolyArray_get(_t%d, 0), &_t%d))"
                        " { _t%d = sp_box_oint(_t%d); break; } }", atmp[0], t, tv, atmp[0], t, tr, t);
      any = 1;
    }
    int slot = g_argov.n;
    for (int k = 0; k < n; k++) view_bind(el[k], "sp_PolyArray_get(_t%d, %d)", atmp[0], k);
    int atok = view_push_ref(c, id, "arguments", an[n]);
    int eatmp[3] = { atmp[0], atmp[0], 0 }, eargv[3] = { el[0], el[1], -1 }, en = n;
    TyKind ety[3] = { TY_POLY, TY_POLY, TY_UNKNOWN };
    if (kw >= 0) { eargv[n] = kw; eatmp[n] = 0; ety[n] = TY_UNKNOWN; en++; }
    /* (one[0] with the block, one[1] without; a walk that answers its Enumerator without one tests the block itself) */
    Buf one[2]; memset(one, 0, sizeof one);
    int ok[2] = { 0, 0 }, bare = (held.p || gone) && !(n == 0 && enum_proc_blockless_enum(name));
    /* (beyond the universal names, the answer recorded for the call is the
       splatted form's: each count asks its own, boxed where the slot is) */
    int sv_ca = g_arm.count_arm;
    if (!uni && ret == TY_POLY) g_arm.count_arm = 1;
    int sv_sb = g_spread_blk_arm;
    /* (a value or an operator given is what these read, `inject(10, :+) { }`: the block goes unused) */
    int unread = (n == 1 && is_find_index(name)) || (n == 2 && poly_pair_unreads_block(name));
    for (int w = bare && gone; w < 1 + (bare && !blk_only); w++) {
      g_spread_blk_arm = keep_blk && !w && !unread;
      int btok = !g_spread_blk_arm ? view_push_ref(c, id, "block", -1) : -1;
      /* (an Enumerator, in a call typed as the program's method answers: no builtin value is among its receivers) */
      if (!(w && ret != TY_POLY && ret != TY_ENUMERATOR && enum_call_blockless_enumerator(nt, id)))
        ok[w] = emit_poly_builtin_default_at(c, id, recv, name, en, en ? eargv : NULL, en ? eatmp : NULL,
                                             en ? ety : NULL, NULL, ret, tv, tr, 0, &one[w]) && one[w].p;
      if (btok >= 0) view_pop(c, btok);
    }
    g_spread_blk_arm = sv_sb;
    g_arm.count_arm = sv_ca;
    view_pop(c, atok);
    view_unbind(slot);
    if (ok[1]) buf_printf(&arms, " if (_t%d->len == %d && !(%s)) {%s }", atmp[0], n, gone ? "0" : held.p, one[1].p);
    if (ok[0] && blk_only && held.p) buf_printf(&arms, " if (_t%d->len == %d && (%s)) {%s }", atmp[0], n, held.p, one[0].p);
    else if (ok[0]) buf_printf(&arms, " if (_t%d->len == %d) {%s }", atmp[0], n, one[0].p);
    any |= ok[0] | ok[1];
    free(one[0].p); free(one[1].p);
  }
  if (!any) { free(held.p); free(arms.p); return 0; }
  if (label) buf_puts(b, " default:");
  /* (a receiver of a class with no such builtin raises NoMethodError
     before its arguments are counted, as the generic entry has it) */
  if (!uni) {
    const char *own[64];
    int no = builtin_recv_owner_classes(name, own, 64);
    if (no > 0) {
      buf_puts(b, " if (!(");
      for (int k = 0; k < no; k++) { if (k) buf_puts(b, " || "); bi_generic_owner_test(own[k], name, tv, b); }
      bi_enum_class_tests(c, name, tv, b);
      buf_printf(b, ")) { sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break; }", name, tv);
    }
  }
  buf_puts(b, arms.p);
  if (uni && !pspan)
    buf_printf(b, " sp_raise_cls(\"ArgumentError\", sp_sprintf(\"wrong number of arguments (given %%lld) for %s\","
                  " (long long)_t%d->len)); break;", c_fmt_text(name), atmp[0]);
  /* (CRuby's message for a count outside the counts the builtins take, with a block or without) */
  else {
    if (held.p && (blo != lo || bhi != hi))
      buf_printf(b, " if (!(%s)) sp_raise_arity(_t%d->len%s, %d, %d, 0);", held.p, atmp[0], counted ? " + 1" : "", lo, hi);
    buf_printf(b, " sp_raise_arity(_t%d->len%s, %d, %d, 0); break;", atmp[0], counted ? " + 1" : "", blo, bhi);
  }
  free(held.p);
  free(arms.p);
  return 1;
}
/* (g_arm.count_arm, set while a count's arm of a builtin's generic entry
   is emitted, bi_generic_fn: the answer the analysis recorded for the call
   is the splatted form's, so each count asks its own.) */
static int emit_poly_builtin_default_generic(Compiler *c, int id, int recv, const char *name,
                                             int argc, const int *argv, const int *atmp,
                                             const TyKind *atmp_ty, TyKind ret, int tv, int tr,
                                             int label, Buf *b);
/* Only Array supplies the builtin instance method. Collection checks
   would also admit MatchData and some Ranges that happen to have []. */
void emit_at_owner_check(Buf *b, int tv) {
  buf_printf(b, "if (SP_UNLIKELY(!sp_poly_face_array_ok(_t%d))) sp_raise_poly_nomethod(\"at\", _t%d); ", tv, tv);
}

int emit_poly_builtin_default(Compiler *c, int id, int recv, const char *name,
                                     int argc, const int *argv, const int *atmp,
                                     const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr,
                                     int label, Buf *b) {
  /* a bare puts or print of a splat (sbo_splat_output): each value through the object's write, as one without a splat */
  if (argc == 1 && atmp && ret == TY_POLY && tr >= 0 && nt_int(c->nt, id, "kernel_out", 0) &&
      nt_kind(c->nt, argv[0]) == NK_SplatNode) {
    int puts = is_puts_name(name);
    buf_printf(b, "%s for (sp_int _i = 0; _i < _t%d->len; _i++) %s(_t%d, sp_PolyArray_get(_t%d, _i));", label ? " default:" : "",
               atmp[0], puts ? "sp_poly_puts_to" : "sp_poly_print_to", tv, atmp[0]);
    if (puts) buf_printf(b, " if (!_t%d->len) sp_poly_puts_nl_to(_t%d);", atmp[0], tv);
    else if (g_cgp.uses_ors) buf_printf(b, " sp_poly_print_ors_to(_t%d);", tv);
    buf_printf(b, " _t%d = sp_box_nil(); break;", tr);
    return 1;
  }
  /* a Kernel row's name (respond_to_missing?): the row's answer for a receiver no arm took (the operands ran ahead) */
  Buf rb; memset(&rb, 0, sizeof rb);
  if (cplan_dispatch_row(c, id) && emit_dispatch_row_answer(c, id, atmp, argc, ret, &rb)) {
    buf_printf(b, "%s _t%d = %s; break;", label ? " default:" : "", tr, rb.p ? rb.p : "0");
    free(rb.p);
    return 1;
  }
  free(rb.p);
  /* Blockless transform_keys! / transform_values! on a boxed Hash returns a
     mutating Enumerator holding the receiver (sp_enum_bang_new), and so do the
     in-place iterators that store only what the receiver holds. */
  if (recv >= 0 && name && (is_hash_transform_bang(name) || is_select_reject_bang(name) || sp_streq(name, "keep_if") ||
                            sp_streq(name, "delete_if") || sp_streq(name, "sort_by!")) &&
      argc == 0 && nt_ref(c->nt, id, "block") < 0 && (ret == TY_POLY || ret == TY_ENUMERATOR)) {
    buf_printf(b, "%s _t%d = %ssp_enum_bang_new(_t%d, SPL(\"%s\"))%s; break;",
               label ? " default:" : "", tr,
               ret == TY_POLY ? "sp_box_nullable_obj((void *)(" : "", tv, name,
               ret == TY_POLY ? "), SP_BUILTIN_ENUMERATOR)" : "");
    return 1;
  }
  /* Hash#transform_keys(mapping) with no block, left to the dispatch for the program's own method of the name
     (desugar_transform_wait): a Hash's new keys from the mapping, a key it leaves out kept; any other value's
     NoMethodError (sp_poly_transform_keys_mapping) */
  if (recv >= 0 && name && is_transform_keys_family(name) &&
      argc == 1 && atmp && atmp_ty &&
      nt_ref(c->nt, id, "block") < 0 && nt_kind(c->nt, argv[0]) != NK_SplatNode &&
      (ret == TY_POLY || ty_is_hash(ret))) {
    char at[24]; snprintf(at, sizeof at, "_t%d", atmp[0]);
    Buf mb = {0}, cb = {0};
    /* (a keyword form's mapping is no argument temp: its Hash is built from the keyword values the dispatch
       holds, as a program's method's arm builds it) */
    if (nt_kind(c->nt, argv[0]) == NK_KeywordHashNode) {
      Buf kpre = {0}, kv = {0};
      Buf *sv = cg_pre_capture(&kpre);
      emit_boxed(c, argv[0], &kv);
      cg_pre_restore(sv);
      buf_puts(&mb, "({ "); buf_drain_to(&kpre, &mb);
      buf_printf(&mb, "%s; })", kv.p ? kv.p : "sp_box_nil()");
      free(kv.p);
    }
    else if (atmp_ty[0] == TY_POLY) buf_puts(&mb, at);
    else emit_boxed_repr(c, repr_rendered(c, atmp_ty[0], atmp_h ? atmp_h[0] : 0), at, &mb);
    buf_printf(&cb, "sp_poly_transform_keys%s_mapping(_t%d, %s, NULL)",
               sp_streq(name, "transform_keys!") ? "_bang" : "", tv, mb.p ? mb.p : "sp_box_nil()");
    buf_printf(b, "%s _t%d = ", label ? " default:" : "", tr);
    if (ret == TY_POLY) buf_puts(b, cb.p); else emit_unbox_text(c, ret, cb.p, b);
    buf_puts(b, "; break;");
    free(mb.p); free(cb.p);
    return 1;
  }
  /* A wrong-count #at has no builtin result type for the value trial
     below. Only the Array arm owes ArgumentError, after the arguments
     have run. This also covers **{} after the empty keywords drop out. */
  if (recv >= 0 && is_at_name(name) && argc != 1 &&
      !nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK)) {
    if (label) buf_puts(b, " default: ");
    emit_at_owner_check(b, tv);
    buf_printf(b, "sp_raise_arity(%d, 1, 1, NULL); break;", argc);
    return 1;
  }
  if (recv >= 0 && name && is_transform_keys_family(name) &&
      argc > 1 && !nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT)) {
    if (label) buf_puts(b, " default: ");
    buf_printf(b, "if (SP_UNLIKELY(!(_t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id)))) "
                  "sp_raise_poly_nomethod(\"%s\", _t%d); sp_raise_arity(%d, 0, 1, NULL); break;",
               tv, tv, name, tv, argc);
    return 1;
  }
  int spl = recv >= 0 && name && argc > 0 && atmp && nt_kind(c->nt, argv[0]) == NK_SplatNode;
  if (spl && (universal_object_method(name) || spread_pattern_pred(name)) &&
      emit_poly_builtin_default_spread(c, id, recv, name, argc, argv, atmp, ret, tv, tr, label, b))
    return 1;
  int sv_kd = g_kernel_send_default; g_kernel_send_default = id;
  int dat = emit_poly_builtin_default_at(c, id, recv, name, argc, argv, atmp, atmp_ty, atmp_h, ret, tv, tr, label, b);
  g_kernel_send_default = sv_kd;
  if (dat) return 1;
  if (emit_poly_builtin_default_generic(c, id, recv, name, argc, argv, atmp, atmp_ty, ret, tv, tr, label, b))
    return 1;
  /* (any other builtin name, where neither took the splat: by the list's length) */
  return spl && !universal_object_method(name) && !spread_pattern_pred(name) &&
         emit_poly_builtin_default_spread(c, id, recv, name, argc, argv, atmp, ret, tv, tr, label, b);
}
/* Emits call `id` through fn under the silent probe the dynamic-send arms
   use, so an emitter that refuses drops the arm and not the build, with the
   node pinned (an infer_type the emission asks must not record its answer
   over the node's own type) and the prelude it hoists captured into
   *arm_pre for the arm (NULL when there is none). Answers whether the
   emission finished; when it did not, what it wrote is rolled back. */
int poly_arm_probe(Compiler *c, int id, PolyProbeFn fn, void *ctx, Buf *nb, char **arm_pre) {
  /* on the heap: the probe may longjmp back after an emitter wrote to it */
  Buf *pb = sp_xcalloc(1, sizeof *pb);
  Buf *sv_gpre = g_pre;
  int sv_probe = g_unsup.probe, sv_open_defaults = g_cg.fn.open_defaults;
  ConvHold *sv_hold = g_conv.hold;
  jmp_buf sv_jb; memcpy(sv_jb, g_unsup.recover, sizeof(jmp_buf));
  volatile int ok = 1;
  EmitUnitState *sv_state = emit_state_snapshot(c);
  g_pre = pb; g_unsup.probe = 1;
  int sv_pin = an_pin_node(id);
  if (setjmp(g_unsup.recover) == 0) fn(c, id, ctx, nb);
  else ok = 0;
  an_pin_node(sv_pin);
  emit_state_release(c, sv_state, !ok);
  memcpy(g_unsup.recover, sv_jb, sizeof(jmp_buf));
  g_conv.hold = sv_hold; g_cg.fn.open_defaults = sv_open_defaults;
  g_unsup.probe = sv_probe; g_pre = sv_gpre;
  *arm_pre = ok && pb->p && pb->len ? pb->p : NULL;
  if (!*arm_pre) free(pb->p);
  free(pb);
  return ok;
}
typedef struct { const char *name; int argc; TyKind ret, bt; int slot_o, box_o, root_mi; Repr result; } BuiltinDefaultProbe;
/* The names whose builtin default reads a splatted operand itself: the
   key-list readers, a String's start_with? and end_with?, and the line
   readers (gets, readline: the boxed IO arm gathers their separator, limit
   and `chomp:` from the list at run time). */
int poly_splat_keyed(const char *name) {
  static const char *const splat_keyed[] = {
    "slice", "values_at", "fetch_values", "dig", "except", "delete", "start_with?", "end_with?", NULL };
  if (is_line_read(name)) return 1;
  for (int k = 0; splat_keyed[k]; k++) if (sp_streq(name, splat_keyed[k])) return 1;
  return 0;
}
static void builtin_default_probe_fn(Compiler *c, int id, void *ctx, Buf *nb) {
  BuiltinDefaultProbe *pr = ctx;
  /* a boxed slot takes an Integer / Float answer that can be nil (a boxed
     Enumerator's size) boxed with its nil -- asked under the pin: unpinned,
     the question records the node's poly type over the view, and the
     emission below answers boxed (boxed again by the arm) */
  pr->box_o = pr->ret == TY_POLY && oint_kind(pr->bt) && repr_opt_producer(c, id);
  /* (the program's root method, the default arm's for a value no builtin answers ahead: cplan_root_default) */
  if (pr->root_mi >= 0)
    emit_root_reopen_call(c, id, nb, c->nt, nt_ref(c->nt, id, "receiver"),
                          c->scopes[pr->root_mi].class_id >= 0 ? comp_core_class(c, CORE_OBJECT) : -1, pr->root_mi);
  /* `to_i(base)` on a kind other than String (whose pre-arm answers it):
     every builtin to_i takes no radix, as the boxed fold answers */
  else if (pr->argc == 1 && is_to_i_name(pr->name) && pr->bt == TY_INT)
    buf_puts(nb, "(sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 1, expected 0)\"), (sp_int)0)");
  else if (pr->slot_o) emit_oint_expr(c, id, pr->ret, nb);
  else if (pr->box_o) emit_oint_expr(c, id, pr->bt, nb);
  else if (pr->ret == TY_POLY && pr->bt != TY_POLY)
    pr->result = emit_builtin_arm_result(c, id, pr->bt, nb);
  else emit_expr(c, id, nb);
}
/* The Array / Hash methods that take a block and no argument and change
   their receiver in place, answering it or nil */
static int poly_block_mutator_name(const char *name) {
  static const char *const names[] = {
    "map!", "collect!", "select!", "filter!", "reject!", "delete_if", "keep_if", "sort_by!",
    "uniq!", "transform_values!", "transform_keys!", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(name, names[i])) return 1;
  return 0;
}
/* Does the builtin arm `text` raise NoMethodError for method `name` itself
   (the re-entered emission found no such builtin)? A raise for another
   name -- a call inside the block the arm runs, on a value with no such
   method -- is the block's own, and the arm stands. */
static int arm_raises_nomethod_for(const char *text, const char *name) {
  static const char tok[] = "sp_raise_cls(\"NoMethodError\"";
  char quoted[300];
  snprintf(quoted, sizeof quoted, "'%s'", name);
  for (const char *p = strstr(text, tok); p; p = strstr(p + 1, tok)) {
    const char *q = strstr(p, quoted), *e = strchr(p + sizeof tok - 1, ')');
    if (q && (!e || q < e)) return 1;
    /* a message built at run time names no method here: keep the old reading */
    if (!strstr(p, "method '") || (e && strstr(p, "method '") > e)) return 1;
  }
  return 0;
}
/* Is the value of the C expression `text` a call of the function fn: the whole of it, or the last statement of the
   statement expressions around it (`({ T _t1 = ...; fn(_t1, ...); })`)? */
static int text_value_calls(const char *text, const char *fn) {
  const char *e = text + strlen(text);
  for (;;) {
    while (e > text && (e[-1] == ' ' || e[-1] == ';')) e--;
    if (e - text < 2 || e[-1] != ')' || e[-2] != '}') break;
    e -= 2;
  }
  if (e == text || e[-1] != ')') return 0;
  /* back to the parenthesis that opens the call's arguments, past the string literals */
  int depth = 0;
  const char *p = e;
  while (p > text) {
    char ch = *--p;
    if (ch == '"') {
      while (p > text && !(*--p == '"' && (p == text || p[-1] != '\\'))) {}
    }
    else if (ch == ')') depth++;
    else if (ch == '(' && --depth == 0) break;
  }
  size_t n = strlen(fn);
  if (depth || (size_t)(p - text) < n || strncmp(p - n, fn, n) != 0) return 0;
  for (p -= n; p > text && (p[-1] == ' ' || p[-1] == '\n'); p--) {}
  return p == text || p[-1] == ';' || p[-1] == '{' || p[-1] == '}';
}
/* Is the builtin arm `text` of call id a call of the program's own String method of the name (the re-entered emission
   reads the receiver as a String, whose reopen answers), and does that method answer boxed? */
static int arm_calls_boxed_reopen(Compiler *c, int id, const char *name, const char *text) {
  int smi = comp_builtin_kind_reopen_mi(c, id, TY_STRING, name);
  return smi >= 0 && c->scopes[smi].ret == TY_POLY && !mc_version_unkept(&c->scopes[smi]) &&
         text_value_calls(text, mc_method(c, &c->scopes[smi]));
}
/* The builtin default's re-entered emission of call id with its receiver
   bound to _t<tv> (emit_poly_builtin_default_at): the arm's text into nb,
   what it hoists into *arm_pre. 0 when the probe declined. */
static int poly_default_is_root(Compiler *c, int id, const char *name);
/* Does the typed emitter behind the boxed face spread this call's operands
   itself, in a row for the spread call alone (PF_SPREAD_ONLY: merge)? The
   default arm then re-enters it over the list the dispatch holds, ahead of
   the generic entry (bi_generic_fn), which writes out a few counts and which
   a program that reopens a builtin class may not have. Not a mutator's row,
   whose write-back through the box only the face does (emit_face_arm), nor a
   call with a block, whose re-entry reads the list as one operand. */
static int poly_default_face_spreads(Compiler *c, int id, const char *name, int argc) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, id, "block") >= 0 || nt_call_args_plain(nt, id)) return 0;
  unsigned fl = ty_poly_face_owners(name, argc, 0, 0, 0);
  return (fl & PF_SPREAD_ONLY) && !(fl & PF_MUT);
}

/* A program method can keep Array#at from being lowered to [] in
   desugaring. Only the builtin arm reads it as an index. The node keeps
   the name for user dispatch and for NoMethodError. */
int at_index_view(Compiler *c, int id, const char *name, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  if (!is_at_name(name) || argc != 1 || nt_kind(nt, argv[0]) == NK_SplatNode ||
      nt_ref(nt, id, "block") >= 0 || nt_int(nt, id, "was_at", 0) || view_target(c, id, 0)) return -1;
  TyKind t = repr_as_ty(c, argv[0]);
  if (ty_is_range(t) && repr_of(c, nt_ref(nt, id, "receiver")).kind != RK_BOXED) return -1;
  return view_push_target(c, id, "[]", TARGET_DELEGATE);
}

/* The index of call id's last splat argument, or -1 */
static int poly_last_splat(const NodeTable *nt, int argc, const int *argv) {
  int last = -1;
  for (int a = 0; a < argc; a++)
    if (nt_kind(nt, argv[a]) == NK_SplatNode) last = a;
  return last;
}
static int kwh_values_held(const NodeTable *nt, int kwh) {
  int en = 0;
  const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++)
    if (!arg_ran_first(nt_ref(nt, el[e], "value"), 0)) return 0;
  return 1;
}
/* A splatted key list (values_at, dig, ...) whose operand runs code: the
   default arm reads the list the dispatch already holds, which the ordinary
   re-entry would build a second time (`h.values_at(*ks.map { })`). */
static int poly_default_splat_held(Compiler *c, const char *name, int arg) {
  return nt_kind(c->nt, arg) == NK_SplatNode && poly_splat_keyed(name) && !is_line_read(name) &&
         subtree_has_side_effect(c, arg);
}
static int bi_default_probe(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                            const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, TyKind bt, int slot_o,
                            int omit_block, int gathered, int tv, int root_mi, Buf *nb, char **arm_pre, int *box_o, Repr *result) {
  const NodeTable *nt = c->nt;
  ViewMark mark = view_mark();
  view_bind_temp(recv, tv);
  /* (the temp is boxed; `self`, whose class an infer_type of the arm's records over the box, is pinned so) */
  if (nt_kind(nt, recv) == NK_SelfNode) view_push_typed_face(c, recv, TY_POLY, 0);
  /* a splat into Object's own method (cplan_poly_default_obj_spreads) spreads the
     list the dispatch already flattened into its temp, a boxed Array: its
     operand is not read a second time */
  int spread = gathered || cplan_poly_default_obj_spreads(c, id, name) || root_mi >= 0;
  int last_splat = spread ? poly_last_splat(nt, argc, argv) : -1;
  for (int a = 0; a < argc; a++) {
    if (nt_kind(nt, argv[a]) == NK_SplatNode && (spread || poly_default_splat_held(c, name, argv[a]))) {
      int ex = nt_ref(nt, argv[a], "expression");
      if (ex >= 0) view_bind_typed_temp(c, ex, atmp[a], spread ? TY_POLY_ARRAY : atmp_ty[a]);
      continue;
    }
    /* an argument ahead of such a splat is the value the dispatch read
       before the splat's operand ran, held in its temp: a splat operand
       that writes what the argument reads (`w(@x, *side)`) does not
       change it (poly_default_arg_held) */
    if ((a < last_splat || gathered) && nt_kind(nt, argv[a]) != NK_KeywordHashNode) {
      if (atmp_h && atmp_h[a])
        ran_first_bind_read(argv[a], atmp[a]);
      else bind_poly_arg_temp(c, argv[a], atmp_ty[a], atmp[a]);
      continue;
    }
    /* (a held handle is the argument's value, which a writer arm takes:
       ran_first_handle) */
    if (argc == 1 && call_is_setter_assign(nt, id) && atmp_h && atmp_h[a] &&
        repr_as_ty(c, argv[a]) == TY_STRING) {
      ran_first_bind_read(argv[a], atmp[a]);
      continue;
    }
    if (!poly_arm_reads_arg_temp(c, id, argv[a])) continue;
    /* (a keyword hash whose values are all held reads them, as the arm
       check above takes it; atmp holds no temp of the hash itself) */
    if (nt_kind(nt, argv[a]) == NK_KeywordHashNode && kwh_values_held(nt, argv[a])) continue;
    /* one the dispatch bound with its handle keeps that
       binding (ran_first_handle), the same temp */
    if (ran_first_handle(argv[a]) >= 0) continue;
    /* (a temp that holds the argument's handle: the arm's String reads are
       that handle's String, its handle reads the handle itself) */
    if (atmp_h && atmp_h[a]) { ran_first_bind_read(argv[a], atmp[a]); continue; }
    bind_poly_arg_temp(c, argv[a], atmp_ty[a], atmp[a]);
  }
  int va = view_push_arm(id, g_arm.prbd_skip, 1);
  int vw = view_push(c, id, bt);
  /* Under the silent probe the dynamic-send arms use: a builtin emitter
     that refuses these arguments (Array#join given a user object, a
     separator no String can be) drops the arm, not the build -- the call
     never reaches that emitter in a run where the receiver is not the
     builtin. What the emission hoists is captured, for the arm. */
  BuiltinDefaultProbe pr = { .name = name, .argc = argc, .ret = ret, .bt = bt, .slot_o = slot_o, .root_mi = root_mi,
                             .result = repr_rendered(c, bt, 0) };
  /* a forwarded `&b` the builtin leaves unused is left out of its arm, whose
     emitters take the call without one (the plan records the same form); the
     program's root method takes it */
  int dblk = nt_ref(nt, id, "block");
  int drop_blk = root_mi >= 0 ? 0 : omit_block || (dblk >= 0 && nt_kind(nt, dblk) == NK_BlockArgumentNode && builtin_ignores_block_at(c, id, name) &&
                                                    !poly_default_is_root(c, id, name));
  int btok = drop_blk ? view_push_ref(c, id, "block", -1) : -1;
  /* Array#at, kept by name where a program class owns it */
  int as_at = at_index_view(c, id, name, argc, argv);
  int ok = poly_arm_probe(c, id, builtin_default_probe_fn, &pr, nb, arm_pre);
  if (result) *result = pr.result;
  if (as_at >= 0) view_pop(c, as_at);
  if (btok >= 0) view_pop(c, btok);
  *box_o = pr.box_o;
  view_pop(c, vw);
  view_pop(c, va);
  view_unwind(mark);
  return ok;
}
/* Is the builtin default of call id's dispatch the program's method on Object, which no builtin class answers ahead
   of (cplan_root_default leaves it to that default)? */
static int poly_default_is_root(Compiler *c, int id, const char *name) {
  return cplan_object_default(c, id, name) >= 0 && !builtin_object_method_known(name) && !cplan_builtin_row_ahead(c, id, name);
}
static int emit_poly_builtin_default_at(Compiler *c, int id, int recv, const char *name,
                                     int argc, const int *argv, const int *atmp,
                                     const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr,
                                     int label, Buf *b) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || !name) return 0;
  /* a program object has no builtin walk to fall to: a name Object lacks is its NoMethodError,
     where the walk's block would be handed values its parameter was not typed for */
  if (nt_ref(nt, id, "block") >= 0 && !is_object_method_name(name) && poly_recv_only_objects(c, id)) return 0;
  /* a `&b` forwarding the block of an inlined body whose caller passed none
     (resolve_forwarded_block, and no real proc the inline was handed): the
     call is blockless here, and its builtin answers as one (a Hash's
     each_pair its Enumerator) */
  /* The builtin text method accepts a block and leaves it unused. Its
     Ruby override has already received the block through the dispatch.
     So do JSON::ParserError#line and #column, json's attr_readers, which
     a block call on a rescued exception reaches through this arm when a
     class of the program's defines the name (exc_user_method_name). */
  int omit_block = 0;
  { int fb0 = nt_ref(nt, id, "block");
    /* (Object's method of the program's, with no builtin ahead of it, takes the block whatever a builtin class of the
       name, which this receiver is not, would do with one: `add` beside Set's) */
    int root = fb0 >= 0 && poly_default_is_root(c, id, name);
    omit_block = fb0 >= 0 && ((nt_kind(nt, fb0) == NK_BlockArgumentNode &&
                 resolve_forwarded_block(c, fb0) < 0 && !forwarded_real_proc(fb0, -1)) || (!root &&
                (is_exception_message(name) ||
                sp_streq(name, "line") || sp_streq(name, "column") ||
                (exc_um_reentered(id) && exc_gated_acc_fn(name)) ||
                /* (a reader that leaves any block unused, `x.first(&b)` with a block given or
                   `x.take(2) { }`: its arm is the blockless call, as bi_default_probe emits it) */
                builtin_ignores_block_at(c, id, name) ||
                /* (json's #to_json of a core value, json_to_json_drops_block) */
                (sp_streq(name, "to_json") && sp_feature_required("json") && json_to_json_drops_block(c, id)) ||
                /* (and the searches given the value to find, which CRuby
                   reads in place of the block: `x.count(3) { }`) */
                (argc > 0 && (sp_streq(name, "count") || sp_streq(name, "index") ||
                              is_find_index(name) || is_rindex_name(name) ||
                              /* (and the predicates' pattern: `x.none?(Array) { }`) */
                              is_quantifier(name))) ||
                (argc == 2 && poly_pair_unreads_block(name))))); }
  /* a block call without arguments takes the builtin's arm only for the
     in-place mutators, which answer the receiver (or nil), and the Array
     iterators the analysis types boxed beside a class's method of the name
     (poly_ary_blk_default_name: sort, rindex, zip, ...), into a call
     answering a box, or run for its effect alone (a statement's, whose
     type the analysis may record as the builtin's own): the others' answer
     (a count, a truth value) is not of the type the analysis recorded for
     the builtin, and their arm did not build. Every value's methods that
     hand the block the receiver (iter_hands_recv: tap, then) answer it or
     the block's value, the type the analysis records, checked below. The
     predicates' loop answers a Boolean, boxed into a call answering a box
     (a class's own `none?` beside a Hash's). */
  const BuiltinOp *row = cplan_builtin_op_row(c, id, BOP_BOXED_FALLBACK, name, 0, NULL);
  /* (an operand row that takes the list, or the face's own spread row) */
  int gathered = (row && (row->flags & BOPF_ARGV)) || poly_default_face_spreads(c, id, name, argc);
  if (nt_ref(nt, id, "block") >= 0 && argc == 0 && !omit_block && !gathered && !iter_hands_recv(name) &&
      !((poly_block_mutator_name(name) || poly_ary_blk_default_name(name, 0) || is_quantifier(name) ||
         /* A zero-argument spread arm can use the boxed Enumerable driver
            with the forwarded block, just like a direct call. */
         (g_spread_blk_arm && (poly_recv_iter_name(name) || poly_enum_op_for(name)))) &&
        (ret == TY_POLY || (ret == TY_BOOL && is_quantifier(name)) || comp_value_dropped(c, id))) &&
      /* (and a Hash's transforms, whose new Hash goes into a box) */
      !(g_spread_blk_arm && is_hash_transform(name) && ret == TY_POLY) &&
      /* (an in-place mutator the analysis typed as the boxed Array it
         answers, `v.map! { }` on an Array is_a? narrows out of a box: the
         arm's answer is checked against it below) */
      !(poly_block_mutator_name(name) && ret == TY_POLY_ARRAY) &&
      !(is_step_call(name) && ret == TY_POLY)) return 0;
  if (g_arm.pd_skip == id || g_argov.n + argc + 1 > MAX_ARG_OVERRIDE) return 0;
  if (argc > 0 && (!atmp || !atmp_ty)) return 0;
  /* A variadic operand row uses the splat's held list directly. The key-list
     and line readers (gets, readline: the boxed IO arm gathers separator, limit and
     `chomp:` from the list at run time), spread a splatted operand
     themselves, so their arm spreads it again, as the ordinary call would
     (#7051); that is sound only where reading the operand twice reads the
     same value -- a constant, a local -- so one with a side effect still
     declines. Any other emitter takes a splat as one boxed argument
     (`pop(*a)` handed the whole PolyArray), and declines too. */
  int obj_spread = cplan_poly_default_obj_spreads(c, id, name);
  int ns_obj = 0;
  if (obj_spread) {
    for (int a = 0; a < argc; a++) ns_obj += nt_kind(nt, argv[a]) == NK_SplatNode;
    if (ns_obj > POLY_OBJ_SPREAD_MAX) obj_spread = 0;
  }
  int splat_ok = poly_splat_keyed(name) || obj_spread || gathered;
  for (int a = 0; a < argc; a++) {
    int is_splat = nt_kind(nt, argv[a]) == NK_SplatNode;
    if (is_splat && !splat_ok) return 0;
    /* a keyword hash whose every value the dispatch already holds (pack's
       operand ordering, or the per-key temps) is read from those */
    if (nt_kind(nt, argv[a]) == NK_KeywordHashNode) {
      if (kwh_values_held(nt, argv[a])) continue;
    }
    /* (a String argument the dispatch held as its handle, ahead of the arms -- an assignment's right-hand side,
       the __mm_v value of an index store the method_missing split holds, an element read: the re-entry reads
       the String of that handle, bi_default_probe, where the argument rendered again would run a second time) */
    int held_h = atmp_h && atmp_h[a] && (gathered || repr_as_ty(c, argv[a]) == TY_STRING);
    /* a line reader handed a splat walks the keywords beside it again
       (`**kw` would run twice), so they count as the splat does */
    int rereads = is_splat || (splat_ok && is_line_read(name) && nt_kind(nt, argv[a]) == NK_KeywordHashNode);
    /* (one held boxed for its nil alone is read as its oint:
       bind_poly_arg_temp) */
    /* (a splat into Object's own method reads the list its temp holds:
       bi_default_probe; another argument with a side effect beside it
       would be read again, and declines) */
    if (is_splat && (obj_spread || gathered || poly_default_splat_held(c, name, argv[a]))) continue;
    if (obj_spread && ns_obj > 0 && subtree_has_side_effect(c, argv[a])) return 0;
    /* (one ahead of the last splat is read from its temp, bi_default_probe:
       a temp of another type than the argument is no value it can read) */
    if (obj_spread && a < poly_last_splat(nt, argc, argv) && nt_kind(nt, argv[a]) != NK_KeywordHashNode &&
        (repr_as_ty(c, argv[a]) != atmp_ty[a] || (atmp_h && atmp_h[a])) && !poly_arg_held_oint(c, argv[a], atmp_ty[a]))
      return 0;
    /* A nil argument held boxed also fits the radix arm: emit_base_arg
       reads the box, so a side effect runs once and conversion still
       happens after the receiver's arity check. */
    int boxed_nil = argc == 1 && repr_as_ty(c, argv[a]) == TY_NIL && atmp_ty[a] == TY_POLY &&
                    (is_eq_or_ne(name) || is_text_conversion(name));
    if (poly_arm_reads_arg_temp(c, id, argv[a]) && !boxed_nil &&
        (rereads || ((repr_as_ty(c, argv[a]) != atmp_ty[a] || (atmp_h && atmp_h[a])) && !held_h &&
                     !poly_arg_held_oint(c, argv[a], atmp_ty[a]))))
      return 0;
  }
  TyKind bt = cplan_builtin_default(c, id, name, argc, omit_block, g_arm.count_arm);
  if (bt == TY_UNKNOWN) bt = an_read_builtin_arm(c, id, omit_block);
  /* an upto a String may take answers boxed, as without the program's (emit_poly_str_upto) */
  if (ret == TY_POLY && is_upto_name(name) && an_poly_str_upto_emits(c, id)) bt = TY_POLY;
  /* a reflective read of a String ivar beside a user arm
     answers the slot's box, a shared String's handle's, boxed as it is
     (its bytes boxed anew are another String) */
  if (ret == TY_POLY && bt == TY_STRING && is_ivar_access(name) && !is_ivar_set_name(name))
    bt = TY_POLY;
  /* a reflection the program defines on Object is every object's, the
     arm's receivers included: the arm is that method, and answers what it
     does */
  int object_mi = cplan_object_default(c, id, name);
  if (is_ivar_reflection_name(name) && object_mi >= 0)
    bt = (TyKind)c->scopes[object_mi].ret;
  /* (so is a name no builtin of a value has: the answer recorded for the arm was read before the method's own type
     settled, an Integer where `def one(n) = n + 1` came to answer a box; a String answered as its handle is boxed as
     recorded. A class of CRuby's tables alone, whose instances no box holds, is none: Gem::SourceFetchProblem's
     `error`) */
  else if (object_mi >= 0 && !builtin_object_method_known(name) && !cplan_builtin_row_ahead(c, id, name) &&
           !ty_is_unknown_or_void((TyKind)c->scopes[object_mi].ret) && !repr_method_ret_is_handle(&c->scopes[object_mi]))
    bt = (TyKind)c->scopes[object_mi].ret;
  /* a writer's arm run for its effect (tr < 0), whose value is its
     argument's temp: the synthesized writers take the argument as it is,
     whatever the analysis recorded for an answer nothing reads */
  if (bt == TY_UNKNOWN && tr < 0 && argc == 1 && call_is_setter_assign(nt, id)) bt = atmp_ty[0];
  if (bt == TY_UNKNOWN && ((argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode) || (g_spread_blk_arm && argc == 0)) && is_transform_keys_family(name))
    bt = TY_POLY;
  if (bt == TY_UNKNOWN) return 0;
  /* a String the program reopens with the name under a run-time condition: the re-entered call is the
     reopen's entry, which answers boxed whichever version runs, not the builtin row's type (json's to_json is the
     generator's text on every value, a String: emit_to_json_arm) */
  if (ret == TY_POLY && bt != TY_POLY && !(sp_streq(name, "to_json") && sp_feature_required("json"))) {
    int smi = comp_builtin_kind_reopen_mi(c, id, TY_STRING, name);
    /* (a reopen every run has made has no entry: the default's text is the builtin's answer, or a call of the
       reopen's method, which arm_calls_boxed_reopen tells) */
    if (smi >= 0 && c->scopes[smi].ret == TY_POLY && c->scopes[smi].entry != ENTRY_NONE) bt = TY_POLY;
  }
  /* an operator on an instance of a builtin's subclass (`class S < String`): re-entered on the boxed receiver it is
     the boxed operator, whose answer is boxed too */
  if (ret == TY_POLY && argc == 1 && repr_of(c, recv).kind == RK_BOXED && (ty_is_string(bt) || ty_is_array(bt)) &&
      poly_binop_answers_boxed(name)) bt = TY_POLY;
  /* (an arm run for its effect, a setter's whose value is
     its argument's temp (tr < 0), answers into no slot of the call's type:
     a setter read as the handle keeps its synthesized writers'
     default arm) */
  /* a typed Array answer into the boxed Array the call joined it in
     (an_class_concrete): a String's split(sep, limit) beside a module's
     `def self.split(s, n) = [1, s]` */
  const char *to_pa = ret == TY_POLY_ARRAY && tr >= 0 ? repr_array_to_poly_fn(bt, 1) : NULL;
  if (ret != TY_POLY && bt != ret && !(tr < 0) && !to_pa) return 0;
  /* the result slot's form, as the dispatch seeded it: an Integer / Float
     answer that can be nil is held as the oint */
  int slot_o = oint_kind(ret) && repr_opt_producer(c, id);
  Buf *nb = sp_xcalloc(1, sizeof *nb);
  char *arm_pre = NULL;
  int box_o = 0;
  Repr result;
  int ok = bi_default_probe(c, id, recv, name, argc, argv, atmp, atmp_ty, atmp_h, ret, bt, slot_o, omit_block, gathered, tv, -1, nb, &arm_pre, &box_o, &result);
  Buf ib; memset(&ib, 0, sizeof ib);
  if (ok && nb->p) {
    /* a raise token is no value to box: the test below reads it bare */
    /* (as is a refusal's of a wrong count, which ends in the boxed nil it never answers) */
    int is_raise = strncmp(nb->p, "sp_raise_", 9) == 0 || (ret == TY_POLY && text_ends_boxed_nil(nb->p));
    if (box_o && !is_raise) buf_printf(&ib, "%s(%s)", bt == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint", nb->p);
    else if (ret == TY_POLY && bt != TY_POLY && !is_raise && !arm_calls_boxed_reopen(c, id, name, nb->p))
      emit_builtin_arm_boxed(c, id, result, nb->p, &ib);
    else if (to_pa && !is_raise)
      buf_printf(&ib, "%s(%s)", to_pa, nb->p);
    /* an arm typed boxed (a generic entry's, or the builtin arm of a send
       split, whose call joins the top-level def's answer) is boxed by the C
       type it has (a boxed IO's puts or print already answers nil) */
    else if ((g_arm.count_arm || g_arm.send_split == id || g_arm.root_split == id + 1) && ret == TY_POLY && bt == TY_POLY && !is_raise)
      buf_printf(&ib, "SP_BI_BOX(%s)", nb->p);
    else buf_puts(&ib, nb->p);
  }
  free(nb->p); free(nb);
  /* A NoMethodError naming the method may be a call of the same name in
     the block the arm runs (`x.map!` inside a `map!` block): the arm is
     emitted again with the block's body left out, and only a raise that
     stays is the arm's own */
  int own_raise = ib.p && arm_raises_nomethod_for(ib.p, name);
  { int blk = nt_ref(nt, id, "block");
    int body = own_raise && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
    if (body >= 0) {
      int btok = view_push_ref(c, blk, "body", -1);
      Buf *nb2 = sp_xcalloc(1, sizeof *nb2);
      char *pre2 = NULL;
      int box2 = 0;
      int ok2 = bi_default_probe(c, id, recv, name, argc, argv, atmp, atmp_ty, atmp_h, ret, bt, slot_o, omit_block, gathered, tv, -1,
                                 nb2, &pre2, &box2, NULL);
      view_pop(c, btok);
      if (ok2 && nb2->p && !arm_raises_nomethod_for(nb2->p, name)) own_raise = 0;
      free(nb2->p); free(nb2); free(pre2);
    } }
  /* ...unless what the arm hoists raises first: the builtin's own check of
     its arguments (Array#delete given none) is its answer, ahead of the
     NoMethodError the re-entry ends in for the other values */
  int pre_raises = arm_pre && strstr(arm_pre, "sp_raise_cls(\"ArgumentError\"");
  if (!ib.p || ((emitted_no_method(ib.p) ||
      strncmp(ib.p, "sp_raise_poly_nomethod(", 23) == 0 || own_raise) && !pre_raises)) {
    free(ib.p); free(arm_pre); return 0;
  }
  /* the re-entered emission can land on Object's own method, which may
     answer nothing (void): run it for its effect */
  int void_obj = object_mi >= 0 && method_is_void(&c->scopes[object_mi]) &&
                 strncmp(ib.p, "sp_Object_", 10) == 0;
  const char *lb = label ? " default:" : "";
  if (arm_pre) buf_printf(b, "%s { %s", lb, arm_pre);
  else buf_puts(b, lb);
  /* a writer's dispatch (`x.body = v`) declares no result slot -- its value
     is the argument's temp -- so tr < 0 says to run the arm for its effect */
  /* a nil answer into a nil slot carries no value: the slot keeps its
     initializer, whatever form the emission wrote the nil in (IO#close
     answers a boxed one) */
  if (void_obj || tr < 0 || (ret == TY_NIL && bt == TY_NIL)) buf_printf(b, " %s;", ib.p);
  else buf_printf(b, " _t%d = %s;", tr, ib.p);
  buf_puts(b, arm_pre ? " } break;" : " break;");
  free(ib.p); free(arm_pre);
  return 1;
}

/* Which values a split default (cplan_root_split0) gives the root method, by kind: bits for sp_poly_kind_in, of the
   kinds that surely go there and of those only the run-time class tells (a boxed IO may be a File). The instances of
   program classes that differ from the rest of them are listed in `odd`, a C condition's text. */
struct RootKinds {
  char *name, *sig, *odd;
  int mi, nclasses, ntab, odd_root;
  unsigned shape, tags, may_tags;
  unsigned long long kinds, may_kinds;
  unsigned long long need;   /* the classes a value of the unsure kinds may be of: a bit for each guard class, then each one ahead */
};
static size_t g_root_body = 0;   /* the length of the last root method's call emit_poly_root_default wrote */
static const char *rk_leaf(const char *n) { return strncmp(n, "Thread::", 8) ? n : n + 8; }
static int rk_is_a(const char *n, const char *anc) {
  if (sp_streq(anc, "BasicObject")) return 1;
  if (sp_streq(anc, "Object") ? !sp_streq(n, "BasicObject") : sp_streq(rk_leaf(n), rk_leaf(anc))) return 1;
  const char *a;
  for (int i = 0; (a = builtin_ancestor_at(n, i)); i++) if (sp_streq(rk_leaf(a), rk_leaf(anc))) return 1;
  return 0;
}
/* the builtin class above program class k */
static const char *rk_above(Compiler *c, int k) {
  int r = class_chain_root(c, k);
  const char *n = r >= 0 ? class_builtin_superclass_name(c, r) : NULL;
  if (!n) n = builtin_class_name_of_id(class_builtin_parent(c, k));
  return n ? n : "Object";
}
/* 1: a value of builtin class n takes the root method; 0: the builtin's; -1: one of a class below n may differ */
static int rk_takes_root(Compiler *c, const char *n, int below, const char *const *guard, int ng,
                         const char *const *ahead, const int *ahead_ci, int nahead) {
  if (sp_streq(n, "BasicObject")) return 0;
  for (int i = 0; i < ng; i++) if (rk_is_a(n, guard[i])) return 1;
  for (int i = 0; i < nahead; i++) if (ahead_ci[i] < 0 && rk_is_a(n, ahead[i])) return 0;
  for (int i = 0; i < nahead; i++) {
    if (ahead_ci[i] < 0 ? below && rk_is_a(ahead[i], n) : rk_is_a(rk_above(c, ahead_ci[i]), n) && !sp_streq(n, "Object")) return -1;
  }
  return 1;
}
/* the bits of RootKinds.need for a value of class n, or of one below it */
static unsigned long long rk_need(const char *n, const char *const *guard, int ng, const char *const *ahead, const int *ahead_ci, int nahead) {
  unsigned long long m = 0;
  for (int i = 0; n && i < ng + nahead; i++) {
    const char *a = i < ng ? guard[i] : ahead[i - ng];
    if ((i >= ng && ahead_ci[i - ng] >= 0) || rk_is_a(n, a) || rk_is_a(a, n)) m |= 1ull << i;
  }
  return m;
}
static const struct RootKinds *root_kinds_at(Compiler *c, const char *name, int mi, const char *const *guard, int ng,
                                             const char *const *ahead, const int *ahead_ci, int nahead) {
  /* (the SP_BUILTIN_* ids, negated; `below`: a value of the kind may be of a class below the one given) */
  static const struct { int id; const char *cls, *also; int below; } K[] = {
    { 1, "Array", NULL, 0 }, { 2, "Array", NULL, 0 }, { 3, "Array", NULL, 0 }, { 6, "Array", NULL, 0 },
    { 7, "Array", NULL, 0 }, { 12, "Array", NULL, 0 }, { 13, "Hash", NULL, 0 }, { 14, "Hash", NULL, 0 },
    { 15, "Hash", NULL, 0 }, { 18, "Hash", NULL, 0 }, { 19, "Hash", NULL, 0 }, { 20, "Hash", NULL, 0 },
    { 34, "Hash", NULL, 0 }, { 9, "Proc", NULL, 0 }, { 44, "Proc", NULL, 0 }, { 10, "Range", NULL, 0 },
    { 36, "Range", NULL, 0 }, { 42, "Range", NULL, 0 }, { 52, "Range", NULL, 0 }, { 53, "Range", NULL, 0 },
    { 11, "Time", NULL, 0 }, { 21, "Object", NULL, 0 }, { 22, "Fiber", NULL, 0 }, { 23, "IO", "File::Stat", 1 },
    { 24, "Method", "UnboundMethod", 0 }, { 26, "Complex", NULL, 0 }, { 27, "Rational", NULL, 0 },
    { 35, "Rational", NULL, 0 }, { 28, "Exception", NULL, 1 }, { 29, "Thread", NULL, 0 },
    { 30, "Thread::Queue", "Thread::SizedQueue", 1 }, { 31, "Thread::Mutex", "Monitor", 1 },
    { 32, "Thread::ConditionVariable", NULL, 0 }, { 33, "Regexp", NULL, 0 }, { 37, "BasicObject", NULL, 0 },
    { 38, "Dir", NULL, 0 }, { 39, "Process::Tms", NULL, 0 }, { 40, "String", NULL, 0 }, { 43, "MatchData", NULL, 0 },
    { 45, "Enumerator", NULL, 1 }, { 48, "Process::Status", NULL, 0 }, { 50, "Random", NULL, 0 },
    { 25, "FFI::Pointer", NULL, 0 }, { 41, "OpenStruct", NULL, 0 }, { 46, "Addrinfo", NULL, 0 },
    { 47, "Socket::Option", NULL, 0 }, { 49, "Enumerator::Yielder", NULL, 0 }, { 51, "ARGF.class", NULL, 0 },
    { 54, "Object", NULL, 0 },
  };
  static const struct { int tag; const char *cls, *also; } T[] = {
    { 0, "Integer", NULL }, { 9, "Integer", NULL }, { 2, "Float", NULL }, { 3, "TrueClass", "FalseClass" },
    { 4, "NilClass", NULL }, { 6, "Symbol", NULL }, { 7, "Class", "Module" }, { 8, "Encoding", NULL },
  };
  Buf sig = {0};
  buf_printf(&sig, "%d|", ng);
  for (int i = 0; i < ng; i++) buf_printf(&sig, "%s,", guard[i] ? guard[i] : "");
  buf_printf(&sig, "|%d|", nahead);
  for (int i = 0; i < nahead; i++)
    buf_printf(&sig, "%d:%s,", ahead_ci[i], ahead[i] ? ahead[i] : "");
  unsigned shape = comp_class_shape_gen();
  struct RootKinds *e = NULL;
  for (int i = 0; i < c->nroot_kinds && !e; i++)
    if (sp_streq(c->root_kinds[i].name, name) && sp_streq(c->root_kinds[i].sig, sig.p))
      e = &c->root_kinds[i];
  if (e && e->mi == mi && e->nclasses == c->nclasses && e->shape == shape &&
      e->ntab == (int)comp_table_gen) {
    free(sig.p);
    return e;
  }
  if (!e) {
    SP_VEC_ENSURE(c->root_kinds, c->croot_kinds, c->nroot_kinds + 1, 16);
    e = &c->root_kinds[c->nroot_kinds++];
    memset(e, 0, sizeof *e);
    e->name = sp_xstrdup(name);
    e->sig = sig.p;
  }
  else free(sig.p);
  free(e->odd);
  e->odd = NULL;
  e->mi = mi; e->nclasses = c->nclasses; e->shape = shape; e->ntab = (int)comp_table_gen;
  e->tags = e->may_tags = e->need = 0;
  e->kinds = 0;
  e->may_kinds = 0;
  for (size_t i = 0; i < sizeof K / sizeof K[0]; i++) {
    int r = rk_takes_root(c, K[i].cls, K[i].below, guard, ng, ahead, ahead_ci, nahead);
    if (K[i].id == 51 && is_text_conversion(name)) r = 0;   /* (ARGF's own, which no table lists) */
    if (K[i].also && rk_takes_root(c, K[i].also, 0, guard, ng, ahead, ahead_ci, nahead) != r) r = -1;
    if (r < 0) {
      e->may_kinds |= 1ULL << K[i].id;
      e->need |= rk_need(K[i].cls, guard, ng, ahead, ahead_ci, nahead) | rk_need(K[i].also, guard, ng, ahead, ahead_ci, nahead);
    }
    if (r > 0) e->kinds |= 1ULL << K[i].id;
  }
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
    int r = rk_takes_root(c, T[i].cls, 0, guard, ng, ahead, ahead_ci, nahead);
    if (T[i].also && rk_takes_root(c, T[i].also, 0, guard, ng, ahead, ahead_ci, nahead) != r) r = -1;
    if (r > 0) e->tags |= 1u << T[i].tag;
    if (r < 0) {
      e->may_tags |= 1u << T[i].tag;
      e->need |= rk_need(T[i].cls, guard, ng, ahead, ahead_ci, nahead) | rk_need(T[i].also, guard, ng, ahead, ahead_ci, nahead);
    }
  }
  /* the program's classes: the lesser part of them by index */
  char *root = sp_xcalloc(c->nclasses > 0 ? (size_t)c->nclasses : 1, 1);
  int n[2] = { 0, 0 };
  for (int k = 0; k < c->nclasses; k++) {
    root[k] = 2;
    if (comp_class_is_module(c, &c->classes[k]) || class_is_builtin_class_reopen(c, k)) continue;
    const char *up = rk_above(c, k);
    int r = -1;
    for (int i = 0; i < ng && r < 0; i++) {
      if (rk_is_a(up, guard[i])) r = 1;
      for (int j = k; j >= 0 && r < 0; j = c->classes[j].parent) if (sp_streq(c->classes[j].name, guard[i])) r = 1;
    }
    for (int i = 0; i < nahead && r < 0; i++)
      if (ahead_ci[i] >= 0 ? class_isa_user(c, k, ahead_ci[i]) : rk_is_a(up, ahead[i])) r = 0;
    root[k] = r != 0;
    n[(unsigned char)root[k]]++;
  }
  e->odd_root = n[1] < n[0];
  if (n[e->odd_root] > 8) {
    e->may_tags |= 1u << 5;
    e->need = ~0ull;
  }
  else {
    if (!e->odd_root) e->tags |= 1u << 5;
    Buf o = {0};
    for (int k = 0; k < c->nclasses; k++)
      if (root[k] == e->odd_root) buf_printf(&o, "%s%%s.cls_id == %d", o.p ? " || " : "", k);
    e->odd = o.p;
  }
  free(root);
  return e;
}
void root_kinds_free(Compiler *c) {
  for (int i = 0; i < c->nroot_kinds; i++) {
    free(c->root_kinds[i].name);
    free(c->root_kinds[i].sig);
    free(c->root_kinds[i].odd);
  }
  free(c->root_kinds); c->root_kinds = NULL; c->nroot_kinds = c->croot_kinds = 0;
}
/* The test of a split default, `if (` and all but its last `)`: by kind, then for the kinds only the run-time class
   tells by `full`, the is_a? tests. */
static void emit_root_kind_test(const struct RootKinds *e, const char *v, const char *full, Buf *b) {
  buf_puts(b, "if (");
  if (e->odd && !e->odd_root) buf_puts(b, "(");
  if (e->tags || e->kinds) buf_printf(b, "sp_poly_kind_in(%s, 0x%xu, 0x%llxull)", v, e->tags, e->kinds);
  else buf_puts(b, "0");
  if (e->odd) {
    buf_printf(b, e->odd_root ? " || (%s.tag == SP_TAG_OBJ && (" : ") && !(%s.tag == SP_TAG_OBJ && (", v);
    for (const char *p = e->odd; *p; p++) {
      if (p[0] == '%' && p[1] == 's') { buf_puts(b, v); p++; }
      else buf_putn(b, p, 1);
    }
    buf_puts(b, "))");
  }
  if (e->may_tags || e->may_kinds)
    buf_printf(b, " || (sp_poly_kind_in(%s, 0x%xu, 0x%llxull) && (%s))", v, e->may_tags, e->may_kinds, full);
}

/* See codegen_internal.h. */
int emit_root_builtin_test(Compiler *c, const char *name, int mi, const char *v, Buf *b) {
  const char *ahead[CPLAN_ROOT_AHEAD];
  int ci[CPLAN_ROOT_AHEAD], n = cplan_root_rows(c, name, ahead, CPLAN_ROOT_AHEAD);
  if (n < 0) return 0;
  for (int i = 0; i < n; i++) ci[i] = -1;
  /* (a method that holds a builtin class's def as a branch, Rational's to_s, is that class's too) */
  const char *guard[8];
  int ng = root_guard_classes(c, name, guard);
  const struct RootKinds *e = root_kinds_at(c, name, mi, guard, ng, ahead, ci, n);
  buf_printf(b, "sp_poly_kind_in(%s, 0x%xu, 0x%llxull)", v, e->tags & ~(1u << 5), e->kinds);
  return 1;
}

/* The root default of a boxed receiver's dispatch with arguments, as the
   plan decides it (cplan_root_default): the program's root method,
   re-entered with the receiver and the arguments the dispatch holds, for
   every value but those of the classes that answer the name ahead of
   Object, which go on to the builtin default after it. Written after the
   default label: `if (!(<is_a? each>)) { ...; break; }`, 1; where no class
   answers ahead it is the whole default, `{ ... } break;`, 2. 0 where the
   plan has none, or the re-entered emission refuses. */
int emit_poly_root_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                           const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, Buf *b) {
  const char *ahead[CPLAN_ROOT_AHEAD];
  int ahead_ci[CPLAN_ROOT_AHEAD];
  /* (a writer's dispatch, `o.name = v`, has no result slot, tr < 0: the arm runs the root method for its effect,
     the argument's temp being the value) */
  int nahead = 0, mi = cplan_root_default(c, id, ahead, ahead_ci, CPLAN_ROOT_AHEAD, &nahead);
  if (mi < 0) return 0;
  Buf *nb = sp_xcalloc(1, sizeof *nb);
  char *arm_pre = NULL;
  int box_o = 0;
  /* (run for its effect: the root method's answer is taken as whatever it is, no slot holds it) */
  TyKind pt = tr < 0 ? TY_POLY : ret;
  int ok = bi_default_probe(c, id, recv, name, argc, argv, atmp, atmp_ty, atmp_h, pt, pt, 0, 0, 0, tv, mi, nb, &arm_pre, &box_o, NULL);
  if (!ok || !nb->p) {
    free(nb->p); free(nb); free(arm_pre);
    return 0;
  }
  char v[32];
  snprintf(v, sizeof v, "_t%d", tv);
  buf_puts(b, " ");
  /* (a method moved from a guard class's reopening is that class's own, though a builtin above the class has the name) */
  const char *guard[8];
  int ng = nahead ? root_guard_classes(c, name, guard) : 0;
  const struct RootKinds *rk = nahead && !argc ? root_kinds_at(c, name, mi, guard, ng, ahead, ahead_ci, nahead) : NULL;
  unsigned long long need = rk ? rk->need : ~0ull;
  Buf full = {0};
  int na = 0;
  for (int i = 0; i < ng; i++) {
    if (!(need >> i & 1)) continue;
    emit_poly_isa_test(c, guard[i], -1, v, 0, &full);
    buf_puts(&full, " || ");
  }
  for (int i = 0; i < nahead; i++) {
    if (!(need >> (ng + i) & 1)) continue;
    buf_puts(&full, na++ ? " || " : "!(");
    emit_poly_isa_test(c, ahead[i], ahead_ci[i], v, 0, &full);
  }
  buf_puts(&full, na ? ")" : "1");
  if (rk) emit_root_kind_test(rk, v, full.p, b);
  else if (nahead) buf_printf(b, "if (%s", full.p);
  free(full.p);
  char asg[32];
  if (tr >= 0) snprintf(asg, sizeof asg, "_t%d = ", tr);
  else snprintf(asg, sizeof asg, "(void)");
  /* (a slot that another class's nil makes nullable takes this method's plain number wrapped, where the call's own
     form has not wrapped it: emit_root_reopen_call) */
  if (tr >= 0 && oint_kind(ret) && repr_method_ret_ty(&c->scopes[mi]) == ret && !method_ret_is_oint(&c->scopes[mi]) &&
      repr_opt_producer(c, id) && strncmp(nb->p, oint_of(ret), strlen(oint_of(ret)))) {
    Buf w = {0};
    buf_printf(&w, "%s(%s)", oint_of(ret), nb->p);
    free(nb->p);
    *nb = w;
  }
  g_root_body = strlen(nb->p) + strlen(asg) + (arm_pre ? strlen(arm_pre) : 0);
  if (nahead) buf_printf(b, ") { %s %s%s; break; }", arm_pre ? arm_pre : "", asg, nb->p);
  else if (arm_pre) buf_printf(b, "{ %s %s%s; } break;", arm_pre, asg, nb->p);
  else buf_printf(b, "%s%s; break;", asg, nb->p);
  Scope *ms = &c->scopes[mi];
  TyKind rs = repr_method_ret_ty(ms);
  int conv = method_is_void(ms) ? PC_VOID : ret == TY_POLY && rs != TY_POLY ? PC_BOX
           : ret != TY_POLY && rs == TY_POLY ? PC_UNBOX : PC_SAME;
  if (g_plan_check) pa_observe(PA_USER, PA_KEY_DEFAULT, mi, rs, conv);
  free(nb->p); free(nb); free(arm_pre);
  return nahead ? 1 : 2;
}

/* `x[k] = v` where a user class owns `[]=`: a receiver that is really an
   Array or a Hash stores through the runtime, which dispatches on the
   container's own kind (#4879). Written after the default label. A Range
   index is no key the runtime store reads: it splices, which the builtin's
   own default (emit_poly_builtin_default) writes, so it is left to that. */
int emit_poly_aset_default(Compiler *c, const char *name, int argc, const int *atmp,
                                  const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, Buf *b) {
  if (argc != 2 || !name || !is_index_assign(name) || !atmp || !atmp_ty) return 0;
  if (atmp_ty[0] == TY_RANGE) return 0;
  char k0[24], v0[24];
  snprintf(k0, sizeof k0, "_t%d", atmp[0]);
  snprintf(v0, sizeof v0, "_t%d", atmp[1]);
  Buf kb = {0}, vb = {0};
  emit_boxed_repr(c, repr_rendered(c, atmp_ty[0], atmp_h && atmp_h[0]), k0, &kb);
  emit_boxed_repr(c, repr_rendered(c, atmp_ty[1], atmp_h && atmp_h[1]), v0, &vb);
  buf_printf(b, " sp_poly_set_poly(_t%d, %s, %s); _t%d = ", tv, kb.p, vb.p, tr);
  if (ret == atmp_ty[1] && !(atmp_h && atmp_h[1])) buf_puts(b, v0);
  else if (ret == TY_POLY) buf_puts(b, vb.p);
  else emit_unbox_text(c, is_scalar_ret(ret) ? ret : TY_INT, vb.p, b);
  buf_puts(b, "; break;");
  free(kb.p); free(vb.p);
  return 1;
}

/* Out-of-line poly dispatch (#4847 B1). A boxed receiver's dispatch is a
   cls_id switch written inline at every call site, and a large program
   repeats the same switch -- the same arms calling the same methods -- at
   thousands of sites: 40% of campfire's C was such switches. pd_hoist moves
   the switch a site has just written into a static function taking the
   receiver and the argument temps, and shares one function among every site
   whose switch reads the same once its temps are numbered from the
   function's own parameters.

   The region is b[from..], starting at the result temp's declaration and
   ending inside the switch, before its closing brace. It moves only when it
   is self-contained: every temp it reads that it does not declare is one of
   the parameters, and it names nothing of its enclosing function -- a local,
   self, a frame slot, a label or a return. Anything else stays inline, as
   before. A small switch stays inline too: the call would cost more than the
   bytes it saves. */
typedef struct { char *key; int fn; } PdEntry;
static PdEntry *pd_tab; static int pd_cap, pd_count, pd_fns;
static char **pd_proto, **pd_def; static int pd_def_cap;
/* pd_sites[fn]: the calls the finished program holds of a site's own dispatch
   (pd_hoist_h) the C compiler may inline, counted by pd_emit_used */
enum { PD_NO_SITE = -1,     /* another kind of function: its prototype is written whole */
       PD_KEPT_OUT = -2 };  /* a site's dispatch, out of line however many sites it has */
static int *pd_sites;
/* pd_owner[fn]: the def, lambda or block such a dispatch's site stands in, or
   the program's node. Past PD_INLINE_MAX of them in one, the rest stay out:
   the time the C compiler takes over one function grows far faster than the
   switches it takes in. */
static int *pd_owner;
enum { PD_INLINE_MAX = 32 };
/* A dispatch function is named by its key's hash (`sp_pd_1a2b3c4d`), not by
   the order it was first wanted in, so one a method newly needs renames none
   another calls; two keys with one hash
   are told apart by `_<n>`. pd_name[fn] is the text after `sp_pd_`. */
static char (*pd_name)[24]; static unsigned *pd_nhash; static int pd_name_cap;
static const char *pd_fn_name(int fn) { return fn >= 0 && fn < pd_fns ? pd_name[fn] : "none"; }
/* The name is the hash of what the function dispatches (the method's name
   and its C signature), not of its arms: an arm that changes its type
   changes the function's body, and its callers keep calling it by the same
   name. A second body for one name is told apart by the hash of its body
   (`_<hash>`), so adding or removing another variant renames none of the
   rest; `_<n>` is left for two bodies whose hashes meet too. */
static void pd_name_set(int fn, const char *nm_key, unsigned body_h) {
  if (fn >= pd_name_cap) {
    int nc = pd_name_cap ? pd_name_cap * 2 : 1024;
    while (nc <= fn) nc *= 2;
    pd_name = sp_xrealloc(pd_name, sizeof *pd_name * (size_t)nc);
    pd_nhash = sp_xrealloc(pd_nhash, sizeof *pd_nhash * (size_t)nc);
    pd_name_cap = nc;
  }
  unsigned h = sp_strhash(nm_key);
  pd_nhash[fn] = h;
  int dup = 0;
  for (int k = 0; k < fn && !dup; k++) if (pd_nhash[k] == h) dup = 1;
  if (!dup) { snprintf(pd_name[fn], sizeof pd_name[fn], "%08x", h); return; }
  snprintf(pd_name[fn], sizeof pd_name[fn], "%08x_%08x", h, body_h);
  for (int n = 1, k = 0; k < fn; k++)
    if (!strcmp(pd_name[k], pd_name[fn])) { snprintf(pd_name[fn], sizeof pd_name[fn], "%08x_%08x_%d", h, body_h, n++); k = -1; }
}
/* The function a `sp_pd_<name>` in the text names, or -1. */
static int pd_find_name(const char *nm, size_t n) {
  for (int k = 0; k < pd_fns; k++)
    if (strlen(pd_name[k]) == n && !memcmp(pd_name[k], nm, n)) return k;
  return -1;
}

/* Mark every sp_pd_<name> the text calls, and count the calls. `self`: the
   function whose definition the text is (its own name there is no call), or -1. */
static void pd_mark_refs(const char *t, int self, char *used, int *stack, int *sp) {
  for (const char *q = t ? strstr(t, "sp_pd_") : NULL; q; q = strstr(q + 6, "sp_pd_")) {
    if (q > t && (q[-1] == '_' || (q[-1] >= 'a' && q[-1] <= 'z') || (q[-1] >= 'A' && q[-1] <= 'Z') || (q[-1] >= '0' && q[-1] <= '9'))) continue;
    const char *d = q + 6, *e = d;
    while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f') || *e == '_') e++;
    int n = pd_find_name(d, (size_t)(e - d));
    if (n < 0 || n == self) continue;
    if (pd_sites[n] >= 0) pd_sites[n]++;
    if (used[n]) continue;
    used[n] = 1; stack[(*sp)++] = n;
  }
}

/* May the C compiler inline the dispatch of call `id`, if no other site shares
   it? It moved out to be shared (pd_hoist), so with one site the call to it
   buys nothing, and in a loop it is paid on every pass. Anywhere else the
   function stays out of line: the call is lost beside the rest, and hundreds
   of switches taken into one C function cost the C compiler far more than
   they save. So it does
   - where user code may run on a fiber's stack (fi_fiber_stack_risk), or a
     host this program does not show calls it (--ext-init), unless the loop is
     the program's own top level: inlined, the locals of every arm join the
     frame of the method, and a recursion that holds it overflows such a stack
     far sooner. A block given to a method the program defines is not the top
     level's own: that method may keep it, and the block call itself;
   - on wasm, whose stack is small, and where with exceptions each call a
     function with a setjmp takes in costs tens of stores
     (method_noinline_sjlj);
   - under --incremental, where a second site would change the prototype every
     unit that calls it carries.
   Answers the node it stands in (pd_owner), or -1. */
static int pd_inline_owner(Compiler *c, int id) {
  if (g_incremental || g_target_wasi) return -1;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int small_stack = fi_fiber_stack_risk(c) || g_ext_init_name, looped = 0;
  for (int n = id; par && n >= 0; n = par[n]) {
    NodeKind k = nt_kind(nt, n);
    if (nt_is_loop_kind(k)) looped = 1;
    else if (k == NK_ProgramNode) return looped ? n : -1;
    else if (k == NK_DefNode || k == NK_LambdaNode) return looped && !small_stack ? n : -1;
    else if (k == NK_BlockNode) {
      const char *m = par[n] >= 0 && nt_kind(nt, par[n]) == NK_CallNode ? nt_str(nt, par[n], "name") : NULL;
      int iter = m && (is_block_value_dropped_iter(m) || iter_elem_block_method(m));
      if (iter) looped = 1;
      if (!iter || (small_stack && an_scopes_named_first(c, m) >= 0)) return looped && !small_stack ? n : -1;
    }
  }
  return -1;
}
/* Is fn one the C compiler may inline: a dispatch with one site, among the
   first PD_INLINE_MAX of the node it stands in? */
static int pd_inlined(int fn) {
  if (pd_sites[fn] != 1) return 0;
  int before = 0;
  for (int k = 0; k < fn && before < PD_INLINE_MAX; k++) before += pd_sites[k] == 1 && pd_owner[k] == pd_owner[fn];
  return before < PD_INLINE_MAX;
}

/* Write out the out-of-line dispatch functions the program calls: those the
   texts name, and those their own bodies name in turn. */
void pd_emit_used(const char *const *texts, int ntexts, Buf *protos, Buf *defs) {
  if (pd_fns == 0) return;
  char *used = sp_xcalloc((size_t)pd_fns, 1);
  int *stack = sp_xmalloc(sizeof(int) * (size_t)pd_fns);
  int sp = 0;
  for (int n = 0; n < pd_fns && n < pd_def_cap; n++) if (pd_sites[n] > 0) pd_sites[n] = 0;
  for (int i = 0; i < ntexts; i++) pd_mark_refs(texts[i], -1, used, stack, &sp);
  while (sp > 0) { int n = stack[--sp]; pd_mark_refs(pd_def[n], n, used, stack, &sp); }
  for (int n = 0; n < pd_fns; n++) {
    if (!used[n]) continue;
    /* (a site's own dispatch, written without: pd_hoist_h) */
    if (pd_sites[n] == PD_NO_SITE) buf_puts(protos, pd_proto[n]);
    else buf_printf(protos, "static SP_UNUSED %s%s", pd_inlined(n) ? "" : "SP_NOINLINE ", pd_proto[n]);
    buf_puts(defs, pd_def[n]);
  }
  free(used); free(stack);
}

/* SPINEL_NO_PD_HOIST keeps every switch inline (for comparing the two) */
static int pd_disabled(void) {
  static int v = -1;
  if (v < 0) v = getenv("SPINEL_NO_PD_HOIST") ? 1 : 0;
  return v;
}

static int pd_idch(char ch) { return ch == '_' || (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'); }

static int pd_lookup_or_add(const char *key, const char *nm_key, int *is_new) {
  if (pd_count * 2 >= pd_cap) {
    int ncap = pd_cap ? pd_cap * 2 : 1024;
    PdEntry *nt = sp_xcalloc((size_t)ncap, sizeof *nt);
    for (int i = 0; i < pd_cap; i++) {
      if (!pd_tab[i].key) continue;
      unsigned h = sp_strhash(pd_tab[i].key);
      int j = (int)(h & (unsigned)(ncap - 1));
      while (nt[j].key) j = (j + 1) & (ncap - 1);
      nt[j] = pd_tab[i];
    }
    free(pd_tab); pd_tab = nt; pd_cap = ncap;
  }
  unsigned h = sp_strhash(key);
  int j = (int)(h & (unsigned)(pd_cap - 1));
  while (pd_tab[j].key) {
    if (strcmp(pd_tab[j].key, key) == 0) { *is_new = 0; return pd_tab[j].fn; }
    j = (j + 1) & (pd_cap - 1);
  }
  pd_tab[j].key = sp_xstrdup(key); pd_tab[j].fn = pd_fns++; pd_count++;
  pd_name_set(pd_tab[j].fn, nm_key, h);
  *is_new = 1;
  return pd_tab[j].fn;
}

static void pd_ensure_def_cap(int fn) {
  if (fn < pd_def_cap) return;
  int nc = pd_def_cap ? pd_def_cap * 2 : 1024;
  while (nc <= fn) nc *= 2;
  pd_proto = sp_xrealloc(pd_proto, sizeof(char *) * (size_t)nc);
  pd_def = sp_xrealloc(pd_def, sizeof(char *) * (size_t)nc);
  pd_sites = sp_xrealloc(pd_sites, sizeof(int) * (size_t)nc);
  pd_owner = sp_xrealloc(pd_owner, sizeof(int) * (size_t)nc);
  for (int i = pd_def_cap; i < nc; i++) { pd_proto[i] = NULL; pd_def[i] = NULL; pd_sites[i] = PD_NO_SITE; pd_owner[i] = -1; }
  pd_def_cap = nc;
}

/* See codegen_internal.h. */
const char *pd_helper(Compiler *c, const char *key, void (*make)(Compiler *c, void *ud, const char *fname, Buf *proto, Buf *def), void *ud) {
  int is_new = 0;
  int fn = pd_lookup_or_add(key, key, &is_new);
  pd_ensure_def_cap(fn);
  if (is_new) {
    Buf pb; memset(&pb, 0, sizeof pb);
    Buf db; memset(&db, 0, sizeof db);
    make(c, ud, pd_fn_name(fn), &pb, &db);
    pd_proto[fn] = pb.p; pd_def[fn] = db.p;
  }
  return pd_fn_name(fn);
}

/* The temps a region of emitted C names, in order of first appearance, each
   with whether the region declares it (a type word or `*` before it, `=` or
   `;` after it), into *tnum_out / *tdecl_out / *nt_out (the caller frees the
   two arrays). 0 when the region reaches into the function it was written
   in, which a function of its own could not see: self, a local (lv_), a
   jump or a label, a setjmp, a `_` name other than a temp, a frozen-literal
   guard (_fzl_) or the runtime's own (_sp_), or a #line directive unless
   line_ok. */
/* (the generic entry's arms only: an emitter's local list there moves with
   the arm, which is the whole function) */
static int pd_allow_alocal;
/* (pd_emit_shared's statements: names of their emitter's own, declared there or passed with the receiver) */
static int pd_allow_own;
int pd_region_temps(const char *r, size_t rn, int line_ok, int **tnum_out, char **tdecl_out, int *nt_out) {
  int cap = 64, nt = 0;
  int *tnum = sp_xmalloc(sizeof(int) * (size_t)cap);
  char *tdecl = sp_xmalloc((size_t)cap);
  /* (the temps seen so far, by number: a dispatch over many classes names
     a temp or more per arm, and a scan of the list per name made the
     region's walk the square of its arms) */
  int hcap = 128, *hix = sp_xmalloc(sizeof(int) * (size_t)hcap);
  if (!tnum || !tdecl || !hix) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int k = 0; k < hcap; k++) hix[k] = -1;
  int ok = 1;
  for (size_t i = 0; i < rn && ok; ) {
    char ch = r[i];
    if (ch == '"' || ch == '\'') {
      char q = ch; i++;
      while (i < rn && r[i] != q) { if (r[i] == '\\') i++; i++; }
      i++;
      continue;
    }
    if (ch == '#' && line_ok && rn - i > 5 && memcmp(r + i, "#line", 5) == 0) {
      while (i < rn && r[i] != '\n') i++;
      continue;
    }
    if (ch == '#') { ok = 0; break; }
    if (!pd_idch(ch) || (ch >= '0' && ch <= '9')) { i++; continue; }
    size_t st = i;
    while (i < rn && pd_idch(r[i])) i++;
    size_t len = i - st;
    const char *w = r + st;
#define PD_IS(lit) (len == sizeof(lit) - 1 && memcmp(w, lit, len) == 0)
    /* a member name (`->self`, `.v`) is not a variable of the enclosing scope */
    if ((st >= 2 && r[st - 2] == '-' && r[st - 1] == '>') || (st >= 1 && r[st - 1] == '.')) continue;
    /* (a class method's self is its `_sp_cls` parameter, and an inline
       eval's receiver its `_sp_rself` local: frame names, not the
       runtime's, that the `_sp_` test below would let through -- a
       boxed `x.prepend(self)` in a class method hoisted an arm reading
       `_sp_cls` into a function that has no such parameter) */
    if (PD_IS("self") || PD_IS("_sp_cls") || PD_IS("_sp_rself") ||
        PD_IS("goto") || PD_IS("return") || PD_IS("continue") ||
        PD_IS("setjmp") || PD_IS("__label__") || (len > 3 && memcmp(w, "lv_", 3) == 0)) { ok = 0; break; }
    if (w[0] != '_') continue;
    int is_t = len > 2 && w[1] == 't';
    for (size_t k = 2; k < len && is_t; k++) if (w[k] < '0' || w[k] > '9') is_t = 0;
    if (!is_t) {
      int fzl = len > 5 && memcmp(w, "_fzl_", 5) == 0;
      int spn = len > 4 && (memcmp(w, "_sp_", 4) == 0 || memcmp(w, "_SP_", 4) == 0);
      /* an emitter's own local list (`_a<n>`, `_a<n>_<k>`) the region
         declares itself: `sp_RbVal _a4_0 = ...`, `sp_String *const _a6[] = ...` */
      int al = 0;
      if (!fzl && !spn && pd_allow_alocal && len > 2 && w[1] == 'a') {
        al = 1;
        for (size_t k = 2; k < len && al; k++) if (!((w[k] >= '0' && w[k] <= '9') || (w[k] == '_' && k > 2))) al = 0;
        if (al) {
          char dk[80]; int found = 0;
          if (len < 60) {
            for (int f = 0; f < 2 && !found; f++) {
              int dl = snprintf(dk, sizeof dk, f ? " %.*s[] = " : " %.*s = ", (int)len, w);
              found = memmem(r, rn, dk, (size_t)dl) != NULL;
            }
          }
          al = found;
        }
      }
      if (!fzl && !spn && !al && !pd_allow_own) { ok = 0; break; }
      continue;
    }
    int num = atoi(w + 2);
    int seen = -1;
    unsigned h = (unsigned)num * 2654435761u & (unsigned)(hcap - 1);
    for (; hix[h] >= 0; h = (h + 1) & (unsigned)(hcap - 1))
      if (tnum[hix[h]] == num) { seen = hix[h]; break; }
    /* a declaration: a type word (or `*`) before it, `=` or `;` after it */
    int decl = 0;
    if (seen < 0) {
      size_t p = st;
      while (p > 0 && r[p - 1] == ' ') p--;
      if (p > 0 && r[p - 1] == '*') { p--; while (p > 0 && r[p - 1] == ' ') p--; }
      size_t e = p;
      while (p > 0 && pd_idch(r[p - 1])) p--;
      if (e > p && !(r[p] >= '0' && r[p] <= '9')) {
        size_t wl = e - p; const char *pw = r + p;
        int kw = (wl == 4 && memcmp(pw, "else", 4) == 0) || (wl == 2 && memcmp(pw, "do", 2) == 0) ||
                 (wl == 4 && memcmp(pw, "case", 4) == 0) || (wl == 6 && memcmp(pw, "return", 6) == 0);
        size_t q = i;
        while (q < rn && r[q] == ' ') q++;
        if (!kw && q < rn && ((r[q] == '=' && (q + 1 >= rn || r[q + 1] != '=')) || r[q] == ';')) decl = 1;
      }
      if (nt == cap) { cap *= 2; tnum = sp_xrealloc(tnum, sizeof(int) * (size_t)cap); tdecl = sp_xrealloc(tdecl, (size_t)cap); }
      tnum[nt] = num; tdecl[nt] = (char)decl;
      hix[h] = nt++;
      if (nt * 2 >= hcap) {
        hcap *= 2;
        hix = sp_xrealloc(hix, sizeof(int) * (size_t)hcap);
        for (int k = 0; k < hcap; k++) hix[k] = -1;
        for (int k = 0; k < nt; k++) {
          unsigned g = (unsigned)tnum[k] * 2654435761u & (unsigned)(hcap - 1);
          while (hix[g] >= 0) g = (g + 1) & (unsigned)(hcap - 1);
          hix[g] = k;
        }
      }
    }
#undef PD_IS
  }
  free(hix);
  *tnum_out = tnum; *tdecl_out = tdecl; *nt_out = nt;
  return ok;
}

/* The region r with every name `_<letters><number>` numbered from 0, tv first and the others as they appear, so that two
   sites' regions read alike */
static void pd_renumber(const Buf *r, int tv, Buf *out) {
  int cap = 64, n = 1, *num = sp_xmalloc(sizeof(int) * (size_t)cap);
  num[0] = tv;
  for (size_t i = 0; i < r->len; ) {
    size_t st = i;
    char ch = r->p[i];
    if (ch == '"' || ch == '\'') {
      for (i++; i < r->len && r->p[i] != ch; i++) if (r->p[i] == '\\') i++;
      i++;
    }
    else if (pd_idch(ch)) {
      while (i < r->len && pd_idch(r->p[i])) i++;
      size_t d = st + 1;
      while (d < i && r->p[d] >= 'a' && r->p[d] <= 'z') d++;
      size_t e = d;
      while (e < i && r->p[e] >= '0' && r->p[e] <= '9') e++;
      if (ch == '_' && d > st + 1 && e > d && e == i && !(st >= 1 && (r->p[st - 1] == '.' || r->p[st - 1] == '>'))) {
        /* (tv, or one of the last class's: from the end, so the names of many classes are not walked for each) */
        int v = atoi(r->p + d), k = v == tv ? 0 : n - 1;
        while (k > 0 && num[k] != v) k--;
        if (!k && v != tv) {
          if (n == cap) num = sp_xrealloc(num, sizeof(int) * (size_t)(cap *= 2));
          num[k = n++] = v;
        }
        buf_putn(out, r->p + st, d - st);
        buf_printf(out, "%d", k);
        continue;
      }
    }
    else i++;
    buf_putn(out, r->p + st, i - st);
  }
  free(num);
}
/* The least length of a region pd_emit_shared moves out: a shorter one is a switch over a few classes, and a program
   that has one site of it would pay the function's own lines for nothing */
enum { PD_SHARED_MIN = 8192 };
/* See codegen_internal.h. */
void pd_emit_shared(Compiler *c, const char *name, const char *ret, const char *res, const char *init, const PdParam *ps, int np,
                    int tv, const Buf *r, Buf *b) {
  int nt = 0, *tnum = NULL, out = r->len >= PD_SHARED_MIN && !pd_disabled();
  const char *sp = ret && ret[strlen(ret) - 1] == '*' ? "" : " ";
  char *tdecl = NULL;
  /* (it names no local, self or label of the function the site is in, and no temp but the receiver and its own) */
  if (out) {
    pd_allow_own = 1;
    out = pd_region_temps(r->p, r->len, 0, &tnum, &tdecl, &nt);
    pd_allow_own = 0;
    for (int k = 0; k < nt && out; k++) out = tdecl[k] || tnum[k] == tv;
    free(tnum); free(tdecl);
  }
  if (!out) {
    if (ret) buf_printf(b, "%s%s%s%d = %s; ", ret, sp, res, tv, init);
    buf_puts(b, r->p ? r->p : "");
    return;
  }
  Buf sig = {0}, body = {0}, key = {0}, nmk = {0};
  buf_printf(&sig, "%s%ssp_pd_%%s(", ret ? ret : "void", sp);
  for (int a = 0; a < np; a++) buf_printf(&sig, "%s%s %s0", a ? ", " : "", ps[a].ctype, ps[a].stem);
  buf_puts(&sig, ")");
  pd_renumber(r, tv, &body);
  buf_printf(&key, "%s|%s|%s{%s", name, res ? res : "", sig.p, body.p);
  buf_printf(&nmk, "%s|%s", name, sig.p);
  int is_new = 0, fn = pd_lookup_or_add(key.p, nmk.p, &is_new);
  if (is_new) {
    pd_ensure_def_cap(fn);
    Buf pb = {0}, db = {0};
    buf_puts(&pb, "static SP_UNUSED SP_NOINLINE ");
    buf_printf(&pb, sig.p, pd_fn_name(fn));
    buf_puts(&pb, ";\n");
    buf_printf(&db, "/* %s, by class */\nstatic ", name);
    buf_printf(&db, sig.p, pd_fn_name(fn));
    buf_puts(&db, " {\n  ");
    if (strstr(body.p, "SP_GC_ROOT")) buf_puts(&db, "SP_GC_SAVE(); ");
    if (ret) buf_printf(&db, "%s%s%s0 = %s;\n  ", ret, sp, res, init);
    buf_puts(&db, body.p);
    if (ret) buf_printf(&db, "\n  return %s0;", res);
    buf_puts(&db, "\n}\n");
    pd_proto[fn] = pb.p; pd_def[fn] = db.p;
  }
  if (ret) buf_printf(b, "%s%s%s%d = ", ret, sp, res, tv);
  buf_printf(b, "sp_pd_%s(", pd_fn_name(fn));
  for (int a = 0; a < np; a++) buf_printf(b, "%s%s%d", a ? ", " : "", ps[a].stem, tv);
  buf_puts(b, "); ");
  free(sig.p); free(body.p); free(key.p); free(nmk.p);
}

/* the hoisted function's result type when the dispatch's slot is an sp_oint /
   sp_ofloat (nil out of band): set by the dispatcher around its pd_hoist */
static const char *g_pd_ret_ctype = NULL;
/* the text a split default added to the region, which has no say in whether it moves: a loop's small dispatch stays
   in the loop (emit_poly_root_split0) */
static size_t g_pd_extra = 0;
/* ...and its parameters' C types, as text, where the caller has them so
   (pd_hoist_typed); NULL: from the TyKinds it passes */
static const char *const *g_pd_param_ctypes = NULL;
static int pd_hoist_h(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tr, TyKind rct,
                      const int *pid, const TyKind *pty, const unsigned char *pty_h, int np) {
  /* GCC 13 at -O2 can lose boxed parameters from index 256 on during
     IPA-SRA. Count the helper's actual parameters, including the receiver,
     and leave wider dispatches at the call site. */
  if (np > 256 || pd_disabled() || !b->p || b->len <= from) return 0;
  /* a line directive written since the region began (or one the line map
     would have written, when it is off) keeps the region in place: its text
     decides with the map on, and this count decides the same with it off,
     so --no-line-map does not move out what the mapped build keeps */
  if (g_lm_moves != lm) return 0;
  /* the region is keyed by its text, and a mark would lengthen it */
  const char *r = b->p + from;
  size_t rn = b->len - from;
  if (rn < 320 + g_pd_extra) return 0;
  /* the temps the region names, in order of first appearance */
  int nt = 0, *tnum = NULL;
  char *tdecl = NULL;
  int ok = pd_region_temps(r, rn, 0, &tnum, &tdecl, &nt);
  /* every temp the region does not declare must be a parameter */
  for (int k = 0; k < nt && ok; k++) {
    if (tdecl[k]) continue;
    int is_p = 0;
    for (int a = 0; a < np; a++) if (pid[a] == tnum[k]) is_p = 1;
    if (!is_p) ok = 0;
  }
  if (!ok) { free(tnum); free(tdecl); return 0; }
  /* canonical numbering: the parameters first, then the region's own temps */
  int *canon = sp_xmalloc(sizeof(int) * (size_t)(nt > 0 ? nt : 1));
  int next = np;
  for (int k = 0; k < nt; k++) {
    canon[k] = -1;
    for (int a = 0; a < np; a++) if (pid[a] == tnum[k]) canon[k] = a;
    if (canon[k] < 0) canon[k] = next++;
  }
  int tr_canon = -1;
  for (int k = 0; k < nt; k++) if (tnum[k] == tr) tr_canon = canon[k];
  /* tr < 0: a region of statements, moved into a void function */
  if ((tr >= 0 && tr_canon < 0) || !decide_node(c->nt, id, "pd-hoist", name)) { free(tnum); free(tdecl); free(canon); return 0; }
  Buf body; memset(&body, 0, sizeof body);
  for (size_t i = 0; i < rn; ) {
    char ch = r[i];
    if (ch == '"' || ch == '\'') {
      size_t st = i; char q = ch; i++;
      while (i < rn && r[i] != q) { if (r[i] == '\\') i++; i++; }
      i++;
      buf_putn(&body, r + st, i - st);
      continue;
    }
    if (pd_idch(ch) && !(ch >= '0' && ch <= '9')) {
      size_t st = i;
      while (i < rn && pd_idch(r[i])) i++;
      size_t len = i - st;
      int is_t = len > 2 && r[st] == '_' && r[st + 1] == 't';
      for (size_t k = st + 2; k < i && is_t; k++) if (r[k] < '0' || r[k] > '9') is_t = 0;
      if (is_t) {
        int num = atoi(r + st + 2), cn = -1;
        for (int k = 0; k < nt; k++) if (tnum[k] == num) { cn = canon[k]; break; }
        buf_printf(&body, "_t%d", cn);
      }
      else buf_putn(&body, r + st, len);
      continue;
    }
    if (ch >= '0' && ch <= '9') {   /* a number: copy it whole (not a temp) */
      size_t st = i;
      while (i < rn && pd_idch(r[i])) i++;
      buf_putn(&body, r + st, i - st);
      continue;
    }
    buf_putn(&body, r + i, 1); i++;
  }
  Buf sig; memset(&sig, 0, sizeof sig);
  if (g_pd_ret_ctype) buf_puts(&sig, g_pd_ret_ctype); else emit_ctype(c, rct, &sig);
  buf_puts(&sig, " sp_pd_%s(");
  for (int a = 0; a < np; a++) {
    if (a) buf_puts(&sig, ", ");
    if (g_pd_param_ctypes) buf_puts(&sig, g_pd_param_ctypes[a]);
    else emit_repr_ctype(c, repr_rendered(c, pty[a], pty_h && pty_h[a]), &sig);
    buf_printf(&sig, " _t%d", a);
  }
  buf_puts(&sig, ")");
  Buf key; memset(&key, 0, sizeof key);
  buf_puts(&key, sig.p); buf_puts(&key, "{"); buf_puts(&key, body.p ? body.p : "");
  Buf nmk; memset(&nmk, 0, sizeof nmk);
  buf_puts(&nmk, name ? name : "?"); buf_puts(&nmk, "|"); buf_puts(&nmk, sig.p);
  int is_new = 0;
  int fn = pd_lookup_or_add(key.p, nmk.p, &is_new);
  free(nmk.p);
  if (is_new) {
    /* kept aside: a site can be written into a buffer the emitter then
       throws away, so only the functions the finished program calls are
       written out (pd_emit_used) */
    pd_ensure_def_cap(fn);
    Buf pb; memset(&pb, 0, sizeof pb);   /* (its storage class and attributes: pd_emit_used) */
    buf_printf(&pb, sig.p, pd_fn_name(fn)); buf_puts(&pb, ";\n");
    Buf db; memset(&db, 0, sizeof db);
    emit_current_line_directive(c, &db);   /* the first site it came from */
    buf_puts(&db, "static ");
    buf_printf(&db, sig.p, pd_fn_name(fn));
    buf_printf(&db, " { %s", body.p ? body.p : "");
    /* a dispatch's region stops inside its switch; statements are whole */
    if (tr >= 0) buf_printf(&db, " } return _t%d; }\n", tr_canon);
    else buf_puts(&db, " }\n");
    pd_proto[fn] = pb.p; pd_def[fn] = db.p;
    pd_sites[fn] = 0;
  }
  /* (one site that must keep it out does so for all: which of them the finished program holds is not known here) */
  if (pd_sites[fn] >= 0) {
    pd_owner[fn] = pd_inline_owner(c, id);
    if (pd_owner[fn] < 0) pd_sites[fn] = PD_KEPT_OUT;
  }
  /* the site: the result temp from the call */
  b->len = from; b->p[from] = 0;
  /* the temp takes the plan's own slot type: its oint where the plan answers one */
  if (tr >= 0) {
    if (g_pd_ret_ctype) buf_puts(b, g_pd_ret_ctype); else emit_ctype(c, rct, b);
    buf_printf(b, " _t%d = ", tr);
  }
  buf_printf(b, "sp_pd_%s(", pd_fn_name(fn));
  for (int a = 0; a < np; a++) buf_printf(b, "%s_t%d", a ? ", " : "", pid[a]);
  buf_puts(b, ");");
  free(tnum); free(tdecl); free(canon); free(body.p); free(sig.p); free(key.p);
  return 1;
}
int pd_hoist(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tr, TyKind rct,
                    const int *pid, const TyKind *pty, int np) {
  return pd_hoist_h(c, id, name, b, from, lm, tr, rct, pid, pty, NULL, np);
}
/* The refusals a boxed receiver is checked for before its dispatch, one arm a
   class, written alike at every site of the name: moved out of line, so that
   K sites on K classes do not write K * K arms. */
void pd_hoist_vis(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tv) {
  const TyKind pty = TY_POLY;
  g_pd_ret_ctype = "void";
  pd_hoist_h(c, id, name, b, from, lm, -1, TY_POLY, &tv, &pty, NULL, 1);
  g_pd_ret_ctype = NULL;
}
/* See codegen_internal.h. */
int pd_hoist_typed(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tr,
                   const char *ret_ctype, const int *pid, const char *const *pct, int np) {
  const char *sv_r = g_pd_ret_ctype;
  const char *const *sv_p = g_pd_param_ctypes;
  TyKind *pty = sp_xcalloc((size_t)(np > 0 ? np : 1), sizeof *pty);
  g_pd_ret_ctype = ret_ctype; g_pd_param_ctypes = pct;
  int r = pd_hoist_h(c, id, name, b, from, lm, tr, TY_INT, pid, pty, NULL, np);
  g_pd_ret_ctype = sv_r; g_pd_param_ctypes = sv_p;
  free(pty);
  return r;
}

/* ---- Generic builtin entries ----

   A builtin reached through a boxed receiver is C written inline at the
   call site, specialized to its arguments' count and types. A call whose
   arguments are one splat (`io.read(*args)` beside a user `read`) has
   neither until the run, so the class-id dispatch's builtin default had
   nothing to write and raised NoMethodError.

   The generic entry is that builtin as a function of its own: it takes the
   receiver and the list boxed, as (argc, argv), and answers boxed. Its body
   is one arm per count the name takes, each the same re-entered emission
   the builtin default writes for a call of that many boxed arguments, on a
   call node of its own so no site's facts shape it. One function per name,
   shared by every site that needs it, and written out only when the
   finished program calls it (pd_emit_used). The analysis types such a call
   boxed (an_bi_generic_splat). */

/* The runtime test that boxed _t<tv> is of builtin class `cls`, one that
   has `name`: by its tag or class id for the common classes, by the
   runtime's own is_a? for the rest (a program object, a Struct's among
   them, has arms of its own), and for an IO handle by what its kind
   answers (File's rows stand for IO's methods too). */
#define BI_GENERIC_OWNERS 64
static void bi_generic_owner_test(const char *cls, const char *name, int tv, Buf *b) {
  if (sp_streq(cls, "String")) buf_printf(b, "sp_rbval_is_string(_t%d)", tv);
  else if (sp_streq(cls, "Integer")) buf_printf(b, "_t%d.tag == SP_TAG_INT || _t%d.tag == SP_TAG_BIGINT", tv, tv);
  else if (sp_streq(cls, "Float")) buf_printf(b, "_t%d.tag == SP_TAG_FLT", tv);
  else if (sp_streq(cls, "Symbol")) buf_printf(b, "_t%d.tag == SP_TAG_SYM", tv);
  else if (sp_streq(cls, "NilClass")) buf_printf(b, "_t%d.tag == SP_TAG_NIL", tv);
  else if (sp_streq(cls, "Array")) buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id))", tv, tv);
  else if (sp_streq(cls, "Hash")) buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id))", tv, tv);
  else if (sp_streq(cls, "File") || sp_streq(cls, "IO"))
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_IO && sp_poly_responds_builtin(_t%d, \"%s\"))",
               tv, tv, tv, name);
  else buf_printf(b, "((_t%d.tag != SP_TAG_OBJ || _t%d.cls_id < 0) && sp_poly_kind_of_builtin(_t%d, \"%s\"))",
                  tv, tv, tv, cls);
}

/* The generic entry of `name`, built from the arms the builtin surface
   writes for a boxed receiver: sp_pd_<fn>, or -1 when no count has one. */
static int bi_generic_fn(Compiler *c, const char *name, BuiltinEntry entry) {
  CodegenCallCaches *cc = cg_call_caches(c);
  for (int i = 0; i < cc->bi_n; i++) if (sp_streq(cc->bi_tab[i].name, name)) return cc->bi_tab[i].fn;
  int lo = entry.lo, hi = entry.hi, most = entry.most, maxn = entry.maxn;
  int self = entry.self;
  const int *el = entry.el;
  int tv = ++g_tmp, tr = ++g_tmp;
  RenPark rp = ren_park(0);
  Buf arms; memset(&arms, 0, sizeof arms);
  int any = 0;
  for (int n = lo; n <= maxn; n++) {
    int slot = g_argov.n;
    for (int k = 0; k < n; k++) view_bind(el[k], "_sp_bi_a[%d]", k);
    int call = entry.call[n];
    int eatmp[BI_GENERIC_MAX];
    TyKind ety[BI_GENERIC_MAX];
    for (int k = 0; k < BI_GENERIC_MAX; k++) { eatmp[k] = tv; ety[k] = TY_POLY; }
    Buf one; memset(&one, 0, sizeof one);
    int sv = g_arm.count_arm;
    g_arm.count_arm = 1;
    int ok = emit_poly_builtin_default_at(c, call, self, name, n, n ? el : NULL, n ? eatmp : NULL,
                                          n ? ety : NULL, NULL, TY_POLY, tv, tr, 0, &one);
    g_arm.count_arm = sv;
    view_unbind(slot);
    /* an arm that reads anything of the site's function cannot move here */
    int self_contained = 0;
    if (ok && one.p) {
      int ntm = 0, *tnum = NULL;
      char *tdecl = NULL;
      pd_allow_alocal = 1;
      self_contained = pd_region_temps(one.p, one.len, 1, &tnum, &tdecl, &ntm);
      pd_allow_alocal = 0;
      for (int k = 0; k < ntm && self_contained; k++)
        if (!tdecl[k] && tnum[k] != tv && tnum[k] != tr) self_contained = 0;
      free(tnum); free(tdecl);
    }
    /* a class that refuses the count raises CRuby's ArgumentError first, as
       the dispatch's own arity guard does for a written-out call */
    buf_printf(&arms, "  case %d:", n);
    bi_generic_arity_raise(c, name, n, tv, NULL, &arms);
    if (self_contained) {
      buf_printf(&arms, "%s\n", one.p);
      any = 1;
    }
    /* a count the surface has no arm for raises what the dispatch raised
       before there was an entry */
    else buf_printf(&arms, " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;\n", name, tv);
    free(one.p);
  }
  ren_unpark(&rp);
  int fn = -1;
  if (any) {
    char key[300];
    snprintf(key, sizeof key, "bi:%s", name);
    int is_new = 0;
    fn = pd_lookup_or_add(key, key, &is_new);
    pd_ensure_def_cap(fn);
    Buf pb; memset(&pb, 0, sizeof pb);
    buf_printf(&pb, "static SP_UNUSED SP_NOINLINE sp_RbVal sp_pd_%s(sp_RbVal _sp_bi_self, sp_int _sp_bi_argc, "
                    "const sp_RbVal *_sp_bi_argv);\n", pd_fn_name(fn));
    Buf db; memset(&db, 0, sizeof db);
    buf_printf(&db, "/* %s(*args) on a builtin: the generic entry */\n", name);
    buf_printf(&db, "static sp_RbVal sp_pd_%s(sp_RbVal _sp_bi_self, sp_int _sp_bi_argc, const sp_RbVal *_sp_bi_argv) {\n"
                    "  SP_GC_SAVE();\n  sp_RbVal _t%d = _sp_bi_self; sp_RbVal _t%d = sp_box_nil();\n"
                    "  SP_GC_ROOT_RBVAL(_t%d); SP_GC_ROOT_RBVAL(_t%d);\n", pd_fn_name(fn), tv, tr, tv, tr);
    /* the arguments copied out of the caller's list and rooted: an arm
       allocates while it reads them */
    if (maxn > 0) {
      buf_printf(&db, "  sp_RbVal _sp_bi_a[%d];\n  for (int _sp_k = 0; _sp_k < %d; _sp_k++) "
                      "_sp_bi_a[_sp_k] = _sp_k < _sp_bi_argc ? _sp_bi_argv[_sp_k] : sp_box_nil();\n ", maxn, maxn);
      for (int k = 0; k < maxn; k++) buf_printf(&db, " SP_GC_ROOT_RBVAL(_sp_bi_a[%d]);", k);
      buf_puts(&db, "\n");
    }
    /* a receiver of a class that has no such method raises NoMethodError
       before an argument is read, as CRuby does: the arms are the builtin
       default's emission, which takes the receiver for one of the classes
       that have it */
    const char *own[BI_GENERIC_OWNERS];
    int no = builtin_recv_owner_classes(name, own, BI_GENERIC_OWNERS);
    buf_puts(&db, "  if (!(");
    for (int k = 0; k < no; k++) {
      if (k) buf_puts(&db, " ||\n        ");
      bi_generic_owner_test(own[k], name, tv, &db);
    }
    if (no <= 0) buf_puts(&db, "0");
    bi_enum_class_tests(c, name, tv, &db);
    buf_puts(&db, ")");
    /* nor an instance of an Array, Hash or String subclass, boxed as its
       builtin: CRuby's builtin calls the subclass's own methods (an `each`
       of its own), which the arms do not */
    if (program_has_arysub(c)) buf_printf(&db, " || sp_bsub_cls_of(_t%d) >= 0", tv);
    buf_printf(&db, ") sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));\n", name, tv);
    /* an argument the program's own class made is converted by its own
       methods (to_str, to_int, <=>), which CRuby calls in an order the arms
       do not keep, so a list holding one is not supported */
    if (maxn > 0)
      buf_printf(&db, "  for (int _sp_k = 0; _sp_k < _sp_bi_argc && _sp_k < %d; _sp_k++)\n"
                      "    if ((_sp_bi_a[_sp_k].tag == SP_TAG_OBJ && _sp_bi_a[_sp_k].cls_id >= 0)%s)\n"
                      "      sp_raise_cls(\"NotImplementedError\", \"spinel: a splat holding an object of a program class into %s is not supported\");\n",
                 maxn, program_has_arysub(c) ? " || sp_bsub_cls_of(_sp_bi_a[_sp_k]) >= 0" : "", name);
    buf_printf(&db, "  switch (_sp_bi_argc) {\n%s", arms.p);
    /* a count no class takes: each class's own range, then the counts
       they take together */
    char fb[96];
    snprintf(fb, sizeof fb, "sp_raise_arity(_sp_bi_argc, %d, %d, NULL);", lo, hi);
    buf_puts(&db, "  default:");
    if (lo > 0) {
      buf_printf(&db, " if (_sp_bi_argc < %d) {", lo);
      bi_generic_arity_raise(c, name, lo - 1, tv, fb, &db);
      buf_puts(&db, " }");
    }
    /* past the counts written out, where a builtin takes more (any number,
       or a fixed count past them): the inline length dispatch's refusal
       for the same call on a receiver it can type (splat_dispatch_on_length),
       or, past the counts the table checked, the NoMethodError the dispatch
       raised before there was an entry */
    if ((hi < 0 || hi > maxn) && most >= 0 && maxn == most)
      buf_printf(&db, " if (%s_sp_bi_argc <= %d) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));",
                 hi < 0 ? "1 || " : "", hi, name, tv);
    else if (hi < 0 || hi > maxn)
      buf_printf(&db, " if (%s_sp_bi_argc <= %d) sp_raise_cls(\"NotImplementedError\", \"spinel: a splat of more "
                      "than %d arguments into %s is not supported\");", hi < 0 ? "1 || " : "", hi, maxn, name);
    if (hi >= 0) bi_generic_arity_raise(c, name, hi + 1, tv, fb, &db);
    buf_puts(&db, " break;\n");
    buf_printf(&db, "  }\n  return _t%d;\n}\n", tr);
    pd_proto[fn] = pb.p; pd_def[fn] = db.p;
  }
  free(arms.p);
  SP_VEC_ENSURE(cc->bi_tab, cc->bi_cap, cc->bi_n + 1, 16);
  cc->bi_tab[cc->bi_n].name = sp_xstrdup(name); cc->bi_tab[cc->bi_n].fn = fn; cc->bi_n++;
  return fn;
}

/* The dispatch's builtin default for a lone splat no arm reads: the
   generic entry, handed the list the dispatch already flattened. */
static int emit_poly_builtin_default_generic(Compiler *c, int id, int recv, const char *name,
                                             int argc, const int *argv, const int *atmp,
                                             const TyKind *atmp_ty, TyKind ret, int tv, int tr,
                                             int label, Buf *b) {
  (void)recv;
  if (argc != 1 || !atmp || !atmp_ty || tr < 0 || !argv || nt_kind(c->nt, argv[0]) != NK_SplatNode) return 0;
  if (ret != TY_POLY || atmp_ty[0] != TY_POLY_ARRAY) return 0;
  BuiltinEntry entry;
  if (!cplan_builtin_entry(c, id, name, &entry)) return 0;
  int fn = bi_generic_fn(c, name, entry);
  if (fn < 0) return 0;
  buf_printf(b, "%s _t%d = sp_pd_%s(_t%d, _t%d->len, _t%d->data); break;",
             label ? " default:" : "", tr, pd_fn_name(fn), tv, atmp[0], atmp[0]);
  return 1;
}

/* An argument of a poly dispatch into its temp `_tN`, declared as `ty`
   (boxed when `boxed`: 2 for an `equal?` operand, as the box its identity
   is held in, emit_identity_operand_box), where the arguments run. An
   argument that builds (an Array or Hash literal) or runs statements ahead
   of its value writes them to the prelude, which runs ahead of the whole
   dispatch: ahead of the receiver and of every argument written before
   it. An argument with an
   effect of its own, once something has run (`ran`), holds its prelude and
   writes it here, in its place; any other's is not observable where it runs.
   One the nil arm's head ran is its temp already (head_held_read): nothing
   is written. Answers the temp the arms read. */
/* A String argument that hands on a shared handle,
   for a poly call whose arms may take it: the handle into _t<th>, rooted,
   and the argument's read of it into _t<tn>, as emit_poly_arg_temp
   declares the value the other arms take. */
static void emit_poly_route_arg(Compiler *c, int node, TyKind ty, int th, int tn, int ran, Buf *b) {
  Buf pre = {0}, val = {0};
  Buf *sv_pre = g_pre;
  if (ran) g_pre = &pre;
  emit_strbuf_handle_of(c, node, &val);
  g_pre = sv_pre;
  buf_drain_to(&pre, b);
  emit_root_ptr(b, "sp_String", th, val.p, " ");
  emit_ctype(c, ty, b);
  buf_printf(b, " _t%d = sp_strbuf_read(_t%d); ", tn, th);
  free(val.p);
}
static int emit_poly_arg_temp(Compiler *c, int node, TyKind ty, int ty_h, int boxed, int tn, int ran, Buf *b) {
  Buf pre = {0}, val = {0};
  Buf *sv_pre = g_pre;
  if (ran) g_pre = &pre;
  Repr nr = repr_of(c, node);
  if (!boxed && ty_h && nr.strbuf_src == RS_HANDLE)
    emit_strbuf_handle_of(c, node, &val);
  else if (boxed) emit_boxed(c, node, &val);
  else emit_expr(c, node, &val);
  g_pre = sv_pre;
  buf_drain_to(&pre, b);
  int held = head_held_read(c, node, val.p);
  if (held < 0) {
    if (boxed) buf_puts(b, "sp_RbVal"); else emit_repr_ctype(c, repr_rendered(c, ty, ty_h), b);
    buf_printf(b, " _t%d = %s; ", tn, val.p ? val.p : "");
  }
  free(val.p);
  return held >= 0 ? held : tn;
}

/* The kind the dispatch's temp holds positional argument v of a call of
   `name` in: boxed where the value has no concrete C storage (nil, void,
   unresolved), or is an Integer or a Float that can be nil, which the arm
   converts; its storage kind otherwise. The argument loop of
   emit_poly_method_dispatch and the writer gate on both sides
   (poly_writer_attr_arms: the plan's cpoly_user_arms, the emitter) read
   this one answer: asked the storage's kind on one side and the temp's on
   the other, the gate took the attr-writer arms for the plan alone, and a
   subclass whose attr_accessor overrides an inherited writer was left with
   no arm for an Integer that can be nil. */
TyKind poly_arg_temp_ty(Compiler *c, const char *name, int pos_argc, int v) {
  (void)name; (void)pos_argc;
  TyKind at = cplan_poly_arg_storage(c, v);
  if (ty_is_nil_void_or_unknown(at) || (oint_kind(at) && repr_has_opt(c, v)))
    return TY_POLY;
  return at;
}

/* `sp_raise_cls("ArgumentError", msg);` with msg a C string literal: a
   keyword's #inspect in it (`unknown keyword: "s"`) carries quotes. */
void emit_poly_arity_raise(Buf *b, const char *msg) {
  buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\");", msg ? c_lit_text(msg) : "");
}

/* How a poly-dispatch arm takes the call's argument count: 1 binds it, -1
   refuses it (the arm raises ArgumentError with `exp`, in CRuby's words and
   order: a `**nil` callee given a keyword, the positional count, a missing
   keyword, an unknown one), 0 drops the arm. What the keyword hash is and
   what it adds to the count are the plan's (kw_plan), as for every other
   call path: the arm judged the hash by its own rules, so a missing required
   keyword dropped the arm and the call answered NoMethodError, and a `**nil`
   callee given a key did too. A splat (`splat` >= 0) leaves the count to the
   run time, which the arm's gather judges ahead of the keywords
   (emit_poly_arm_args). Synthesized parameters keep the old judgement. */
int poly_arm_count(Compiler *c, Scope *m, int kwh, int pos_argc, int splat,
                   char *exp, size_t n) {
  int judged = !m->cs_synth, need = m->nrequired;
  for (int i = 0; i < m->nparams; i++) {
    const char *pn = m->pnames ? m->pnames[i] : NULL;
    int dflt = m->pdefault && m->pdefault[i] >= 0;
    int slot = i == m->rest_idx || i == m->kwrest_idx;
    if ((slot || dflt) && i < m->nrequired) need--;
    if (!slot && (!pn || scope_param_synthesized(c, m, i))) judged = 0;
  }
  if (!judged) {
    if (splat >= 0) return 1;
    int fills = kwh_fills_slot(c, m, kwh, pos_argc);
    int named = fills ? 0 : kwh_named_kwarg_fills(c, m, kwh);
    return pos_argc + fills + named >= need ? 1 : 0;
  }
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  if (P.role == KWH_REFUSED && P.literal) {
    snprintf(exp, n, "no keywords accepted");
    return -1;
  }
  if (splat >= 0) return 1;
  /* a hash of `**` spreads alone counts by what the run time finds in it:
     the arm's gather, or its keyword checks, judge it */
  if (P.count != KWC_NONEMPTY) {
    int req = 0, tot = 0;
    positional_arity(c, m, &req, &tot);
    int given = pos_argc + P.count;
    if (given < req || (m->rest_idx < 0 && given > tot)) {
      char kw[256];
      scope_arity_kw_suffix(c, m, kw, sizeof kw);
      arity_message(exp, n, given, req, m->rest_idx >= 0 ? -1 : tot, kw);
      return -1;
    }
  }
  return kw_plan_error(&P, exp, n) ? -1 : 1;
}

/* A zero-argument call that method `mi` refuses by count: its poly-dispatch
   arm raises ArgumentError (`exp` holds its message) where the arm
   used to be dropped for a nonzero nrequired, which answered NoMethodError.
   nrequired is an index, not a count: `def h(a = {}, c)` has 2. */
int poly_arm_refuses_none(Compiler *c, int mi, char *exp, size_t n) {
  return mi >= 0 && poly_arm_count(c, &c->scopes[mi], -1, 0, -1, exp, n) < 0;
}

/* The positional layout of the call into one arm's callee (arg_layout). The
   arm has no in-place spread -- its arguments are temps, not nodes -- so,
   as for an inlined call, any splat gathers. A hash the callee takes as
   keywords, or refuses, is no positional at all: the layout is the
   positionals', and the plan judges the hash (poly_arm_count). */
void poly_arm_layout(Compiler *c, Scope *ms, const PolyArgs *A, ArgLayout *L) {
  int kwh = A->kw ? A->kw->kwh : -1;
  KwPlan P;
  kw_plan(c, ms, kwh, &P);
  arg_layout(c, ms, A->argv, A->pos_argc, P.role == KWH_POSITIONAL ? kwh : -1, 1, L);
  L->kw = P;
}

/* Temp `tmp` of type `at` as a parameter of type `pt`. */
static void emit_poly_temp_as(Compiler *c, TyKind pt, int pt_h, const LocalVar *pv, int tmp, TyKind at, int at_h, int root, Buf *pa) {
  if (pv && pt == pv->type) { Repr pr = repr_of_slot(c, pv); pt = pr.as_ty; pt_h = pr.handle; }
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", tmp);
  if (pt == TY_POLY && at != TY_POLY) emit_boxed_repr(c, repr_rendered(c, at, at_h), tn, pa);
  /* a boxed argument may be nil, which an Integer or Float parameter slot
     holding its nil takes as the oint; a plain slot takes the value (a nil
     raised, not read as the zero under the tag) */
  else if (at == TY_POLY && !ty_is_untyped(pt)) {
    if (oint_kind(pt) && !(pv && slot_is_oint(pv))) emit_unbox_text(c, pt, tn, pa);
    else emit_unbox_nilable_repr(c, repr_rendered(c, pt, pt_h), tn, pa);
  }
  /* a plain number into a parameter slot that holds its nil: lifted */
  else if (oint_kind(pt) && pv && slot_is_oint(pv) && at == pt) buf_printf(pa, "%s(%s)", oint_of(pt), tn);
  else if (pt == TY_FLOAT && pv && slot_is_oint(pv) && at == TY_INT) buf_printf(pa, "sp_ofloat_of((sp_float)%s)", tn);
  else if (oint_kind(pt) && pv && slot_is_oint(pv) && at == TY_NIL) buf_puts(pa, oint_nil(pt));
  /* A held shared handle into a plain String parameter takes its read
     face. Keep that copy rooted across the other parameters' reads and
     defaults, in the arm's prelude where those allocations run.
     The last read needs none when the remaining bindings cannot allocate;
     an earlier-parameter default's binding supplies its own root. */
  else if (at_h && pt == TY_STRING && !pt_h) {
    int t = ++g_tmp;
    buf_printf(g_pre, "const char *_t%d = sp_strbuf_read(%s); ", t, tn);
    if (root) { emit_gc_root_tmp(c, TY_STRING, t, g_pre); buf_puts(g_pre, " "); }
    buf_printf(pa, "_t%d", t);
  }
  /* a typed Array into a general Array parameter: rebuilt with boxed
     elements (a raw pass reads its elements as another layout), rooted
     across the other parameters' reads, as the String copy above */
  else if (pt == TY_POLY_ARRAY && ty_is_prim_array(at)) {
    int t = ++g_tmp;
    buf_printf(g_pre, "sp_PolyArray *_t%d = ", t);
    emit_array_lifted_text(at, tn, g_pre);
    buf_printf(g_pre, "; SP_GC_ROOT(_t%d); ", t);
    buf_printf(pa, "_t%d", t);
  }
  /* an Integer into an Integer parameter that may hold a Bignum: widened, as a direct call widens it, rooted
     across the other parameters' reads */
  else if (pt == TY_BIGINT && at == TY_INT) {
    int t = ++g_tmp;
    buf_printf(g_pre, "sp_Bigint *_t%d = sp_bigint_new_int(%s); SP_GC_ROOT(_t%d); ", t, tn, t);
    buf_printf(pa, "_t%d", t);
  }
  /* an Array of another kind into a seed-pinned typed Array parameter:
     boxed, then read back through the parameter's converting entry, as
     emit_array_store_value converts a store (cplan_arm_args_fit keeps the arm) */
  else if (pv && pv->rbs_seeded && seeded_array_kind_mismatch(pt, at)) {
    Buf bx; memset(&bx, 0, sizeof bx);
    emit_boxed_repr(c, repr_rendered(c, at, at_h), tn, &bx);
    emit_unbox_text(c, pt, bx.p ? bx.p : "sp_box_nil()", pa);
    free(bx.p);
  }
  /* a typed String-keyed Hash into a StrPolyHash parameter (`Hash[String, untyped]`):
     rebuilt with boxed values (a raw pass reinterprets the struct layout),
     preserving NULL and rooted across the other parameters' reads and defaults */
  else if (pt == TY_STR_POLY_HASH && (at == TY_STR_STR_HASH || at == TY_STR_INT_HASH)) {
    int t = ++g_tmp;
    const char *fn = at == TY_STR_STR_HASH ? "sp_StrPolyHash_from_str_str_hash"
                                           : "sp_StrPolyHash_from_str_int_hash";
    buf_printf(g_pre, "sp_StrPolyHash *_t%d = %s ? %s(%s) : NULL; SP_GC_ROOT(_t%d); ", t, tn, fn, tn, t);
    buf_printf(pa, "_t%d", t);
  }
  /* any typed Hash into a general PolyPolyHash parameter: boxed and converted
     via sp_poly_as_poly_poly_hash, preserving NULL, frozen state, and default */
  else if (pt == TY_POLY_POLY_HASH && ty_is_hash(at) && at != TY_POLY_POLY_HASH) {
    int t = ++g_tmp;
    Buf bx = {0};
    emit_boxed_repr(c, repr_rendered(c, at, at_h), tn, &bx);
    buf_printf(g_pre, "sp_PolyPolyHash *_t%d = sp_poly_as_poly_poly_hash(%s); SP_GC_ROOT(_t%d); ",
               t, bx.p ? bx.p : "sp_box_nil()", t);
    free(bx.p);
    buf_printf(pa, "_t%d", t);
  }
  /* a Hash of another kind into a seed-pinned Hash parameter: boxed, then
     read back through the parameter's converting entry, rooted in g_pre */
  else if (pv && pv->rbs_seeded && ty_is_hash(pt) && ty_is_hash(at) && pt != at) {
    int t = ++g_tmp;
    Buf bx = {0}, cv = {0};
    emit_boxed_repr(c, repr_rendered(c, at, at_h), tn, &bx);
    emit_unbox_text(c, pt, bx.p ? bx.p : "sp_box_nil()", &cv);
    const char *hn = ty_hash_cname(pt);
    buf_printf(g_pre, "sp_%sHash *_t%d = %s; SP_GC_ROOT(_t%d); ",
               hn ? hn : "PolyPoly", t, cv.p ? cv.p : "NULL", t);
    free(bx.p); free(cv.p);
    buf_printf(pa, "_t%d", t);
  }
  /* a subclass argument into an ancestor-typed parameter: layout-compatible,
     but C wants it spelled (#3418) */
  else { emit_obj_upcast_prefix(c, pt, at, pa); buf_puts(pa, tn); }
}

/* The checks in vc, with stage in place of each VIS_STAGE_HERE: most calls have no class that refuses, so the
   list's text is made only once a check is written. */
void emit_vis_staged(const Buf *vc, const char *stage, Buf *b) {
  const char *p = vc->p;
  for (const char *q; (q = strchr(p, VIS_STAGE_HERE[0])) != NULL; p = q + 1) {
    buf_printf(b, "%.*s", (int)(q - p), p);
    buf_puts(b, stage);
  }
  buf_puts(b, p);
}
static int emit_poly_boxed_shared_arg(Compiler *c, const PolyArgs *A, int k, Buf *pa);
/* Gather the positionals from the dispatch's temps, expanding each
   splat and appending the keyword hash when it rides as a positional. */
static int emit_poly_gather_args(Compiler *c, const PolyArgs *A, int gather_kwh, Buf *b) {
  const PolyKw *kw = A->kw;
  int ct = ++g_tmp;
  emit_root_new(b, "sp_PolyArray", ct, "");
  for (int k = 0; k < A->pos_argc; k++) {
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", A->atmp[k]);
    if (nt_kind(c->nt, A->argv[k]) == NK_SplatNode) {
      buf_printf(b, " sp_PolyArray_append_all(_t%d, %s);", ct, tn);
      continue;
    }
    Buf eb; memset(&eb, 0, sizeof eb);
    /* a String variable that is the shared handle rides as the handle, as
       a direct call's gather boxes it: its temp holding the String's value
       boxed a copy, and a parameter the gather funds appended to that */
    if (A->atmp_ty[k] == TY_POLY) buf_puts(&eb, tn);
    else if (A->atmp_ty[k] != TY_STRING || (A->atmp_h && A->atmp_h[k]) || !emit_poly_boxed_shared_arg(c, A, k, &eb))
      emit_boxed_repr(c, repr_rendered(c, A->atmp_ty[k], A->atmp_h && A->atmp_h[k]), tn, &eb);
    buf_printf(b, " sp_PolyArray_push(_t%d, %s);", ct, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
  }
  if (gather_kwh == 2) {
    buf_printf(b, " sp_PolyArray_push(_t%d, ", ct);
    emit_kwh_pos_hash(c, kw, 1, b);
    buf_puts(b, ");");
  }
  else if (gather_kwh == 1 && kw && kw->kwall >= 0)
    buf_printf(b, " if (_t%d->len > 0) sp_PolyArray_push(_t%d, sp_box_obj(_t%d, %s));", kw->kwall, ct,
               kw->kwall, kw->kwall_any ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
  buf_puts(b, "\n");
  return ct;
}

/* A rest the static layout funds: the positionals from its own index up to
   its posts, and a keyword hash no parameter took at its tail
   (rest_kwh_tail) -- `r.order(id: :desc)` reaching `def order(*parts)` ran
   with no arguments at all before that tail (#3528). */
static void emit_poly_arm_rest(Compiler *c, Scope *ms, int a, const ArgLayout *L, const PolyArgs *A,
                               Buf *pa) {
  const PolyKw *kw = A->kw;
  int rt = ++g_tmp;
  buf_puts(pa, "({ "); emit_root_new(pa, "sp_PolyArray", rt, "");
  for (int k = a; k < L->rest_argc - ms->npost_rest && k < A->pos_argc; k++) {
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", A->atmp[k]);
    Buf eb; memset(&eb, 0, sizeof eb);
    if (A->atmp_ty[k] == TY_POLY) buf_puts(&eb, tn);
    else emit_boxed_repr(c, repr_rendered(c, A->atmp_ty[k], A->atmp_h && A->atmp_h[k]), tn, &eb);
    buf_printf(pa, " sp_PolyArray_push(_t%d, %s);", rt, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
  }
  if (L->rest_kwh >= 0 && kw) {
    if (kw->kwall >= 0 && kwh_only_spreads(c->nt, kw->kwh)) buf_printf(pa, " if (_t%d->len > 0)", kw->kwall);
    buf_printf(pa, " sp_PolyArray_push(_t%d, ", rt);
    emit_kwh_pos_hash(c, kw, 1, pa);
    buf_puts(pa, ");");
  }
  buf_printf(pa, " _t%d; })", rt);
}

/* Does an argument of the call besides positional `k` run anything -- a
   positional or the keyword hash `kwh` (-1 for none)? One that does can
   give the variable `k` reads another String before an arm runs. */
static int poly_other_arg_runs(Compiler *c, const int *argv, int pos_argc, int kwh, int k) {
  if (kwh >= 0 && subtree_has_side_effect(c, kwh)) return 1;
  for (int j = 0; j < pos_argc; j++)
    if (j != k && subtree_has_side_effect(c, argv[j])) return 1;
  return 0;
}

/* Does an operand after `k` of ops[0..n), or the keyword hash `kwh` (-1
   for none), run anything once `k`'s value is taken? One that does can grow
   the String `k` holds, moving its bytes, before the call binds it. */
int later_operand_runs(Compiler *c, const int *ops, int n, int kwh, int k) {
  if (kwh >= 0 && subtree_has_side_effect(c, kwh)) return 1;
  for (int j = k + 1; j < n; j++)
    if (subtree_has_side_effect(c, ops[j])) return 1;
  return 0;
}

/* Is `key` a hash key whose #hash and #eql? are the builtin ones: a
   Symbol, String or Integer, read or written, that runs nothing itself? */
static int poly_key_inert(Compiler *c, int key) {
  if (key < 0 || !poly_inert(c, key)) return 0;
  TyKind kt = repr_as_ty(c, nt_paren_single(c->nt, key));
  return kt == TY_SYMBOL || kt == TY_STRING || kt == TY_INT;
}

/* See codegen_internal.h. A read, a literal, an operator on scalars, and
   Arrays and Hashes of these. They may allocate, but write no variable.
   Anything else is taken to run code, implicitly as well as explicitly: an
   interpolation calls #to_s, a hash key #hash, a `*` #to_a, a `**`
   #to_hash, a Range's ends #<=>. */
int poly_inert(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (view_ran_first(node)) return 1;
  node = nt_paren_single(c->nt, node);
  if (node < 0 || view_ran_first(node)) return 1;
  int n = 0; const int *els;
  NodeKind k = nt_kind(nt, node);
  uint32_t tk = nt_kind_traits(k);
  if (((tk & NTK_READ) && !(tk & NTK_CONST_SLOT)) || (tk & NTK_SIMPLE_LIT) || k == NK_SelfNode)
    return 1;
  switch (k) {
  /* (a constant read that runs an autoload or a presence check is code) */
  case NK_ConstantReadNode:
    return an_const_effect_runs_nothing(an_const_read_effect(c, node));
  case NK_ConstantPathNode:
    return an_const_effect_runs_nothing(an_const_read_effect(c, node)) && poly_inert(c, nt_ref(nt, node, "parent"));
  case NK_ArrayNode:
    els = nt_arr(nt, node, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, els[i]) == NK_SplatNode || !poly_inert(c, els[i])) return 0;
    return 1;
  case NK_HashNode: case NK_KeywordHashNode:
    els = nt_arr(nt, node, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, els[i]) != NK_AssocNode || !poly_key_inert(c, nt_ref(nt, els[i], "key")) ||
          !poly_inert(c, nt_ref(nt, els[i], "value")))
        return 0;
    return 1;
  case NK_CallNode: {
    /* `i + 1`: no user code as long as the operand is a scalar too
       (`1 == obj` asks obj). An operator the program reopens on Integer
       or Float is renamed to its method before this (`__int_^__N`), so
       it is a call like any other here. */
    if (!scalar_op_over_scalars(c, node) || !poly_inert(c, nt_ref(nt, node, "receiver"))) return 0;
    return poly_inert(c, call_args(nt, node, &n)[0]);
  }
  default:
    return 0;
  }
}

/* The index of the last of the `n` in `args` that is not inert, -1 for
   none: an argument before it has code run after its temp is made.
   Under sharing, an argument already evaluated by the operand holder is
   just its temp here (poly_inert); it cannot rebind an earlier handle's
   source. */
static int poly_last_live(Compiler *c, const int *args, int n) {
  for (int j = n - 1; j >= 0; j--)
    if (!poly_inert(c, args[j])) return j;
  return -1;
}

/* Is the argument a read of something that already holds its value -- a
   variable, a constant, self -- or a literal that allocates nothing? Its
   temp is then a second name for a held value. Any other argument (a call,
   a container literal, a conditional whose arm boxes, a backtick, the copy
   a shared-mutable String's read makes) may have built a value only the
   temp holds. */
static int poly_arg_held(Compiler *c, int node, TyKind held, int held_h) {
  (void)held;
  node = nt_paren_single(c->nt, node);
  if (node < 0) return 0;
  /* The handle read copies nothing; its slot holds it until a later
     argument or default can rebind that slot. The byte read allocates.
     Answer 2 when the existing frame slot holds it even across later code. */
  int handle = held_h && repr_of(c, node).strbuf_src == RS_HANDLE;
  if (handle && (read_unbound_in_stmt(c, node) || read_of_fixed_param(c, node))) return 2;
  if (!handle && operand_may_allocate(c, node)) return 0;
  return nt_is_read_or_lit_kind(nt_kind(c->nt, node));
}

static LocalVar *poly_anon_kwrest(Compiler *c, int node);

/* Can building the call's keyword hash `kwh` run code, after the
   positional temps are made? A value or key that is not inert (poly_inert,
   poly_key_inert: a user object's #hash runs as it is stored), and a `**`
   operand that is not a Hash of Symbols, Strings or Integers: another
   object converts through #to_hash (sp_kw_splat_conv), and a Hash of keys
   of any class hashes each key as it merges. An anonymous `**` is the
   enclosing method's keyword rest, asked the same of its type. */
static int poly_kw_runs(Compiler *c, int kwh) {
  if (kwh < 0) return 0;
  int en = 0; const int *els = nt_arr(c->nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    if (nt_kind(c->nt, els[e]) != NK_AssocSplatNode) {
      if (!poly_key_inert(c, nt_ref(c->nt, els[e], "key")) ||
          !poly_inert(c, nt_ref(c->nt, els[e], "value")))
        return 1;
      continue;
    }
    int src = nt_ref(c->nt, els[e], "value");
    LocalVar *kl = src < 0 ? poly_anon_kwrest(c, els[e]) : NULL;
    if (src < 0 && !kl) return 1;
    if (src >= 0 && !poly_inert(c, src)) return 1;
    TyKind st = src >= 0 ? repr_as_ty(c, src) : kl->type;
    TyKind kt = ty_is_hash(st) ? ty_hash_key(st) : TY_UNKNOWN;
    if (st != TY_NIL && kt != TY_SYMBOL && kt != TY_STRING && kt != TY_INT) return 1;
  }
  return 0;
}

/* Does `m` fill in a default that runs code for a parameter this call
   leaves out: an optional positional one when the call may pass fewer
   positionals than `m` takes, or a keyword one the call does not name? */
static int poly_default_runs(Compiler *c, Scope *m, int pos_argc, int splat, int kwh) {
  if (!m->pdefault) return 0;
  int npos = 0;
  for (int i = 0; i < m->nparams; i++) {
    const char *pn = m->pnames ? m->pnames[i] : NULL;
    if (i != m->rest_idx && i != m->kwrest_idx && !(pn && callee_has_kwarg(c, m, pn))) npos++;
  }
  for (int i = 0; i < m->nparams; i++) {
    if (m->pdefault[i] < 0 || poly_inert(c, m->pdefault[i])) continue;
    const char *pn = m->pnames ? m->pnames[i] : NULL;
    if (pn && callee_has_kwarg(c, m, pn)) {
      if (kwh_lookup(c->nt, kwh, pn) < 0) return 1;
    }
    else if (splat || pos_argc < npos) return 1;
  }
  return 0;
}

/* Can an arm of the call run code of the program's own after the argument
   temps and before its callee binds them? A default the arm fills in for a
   parameter the call leaves out is spelled at the call site
   (emit_arg_or_default), and can write the variable a plain argument was
   read from (`def m(a, b = drop!)` with drop! clearing the caller's @x, for
   `o.m(@x)`). Asked of the instance methods of the classes that have
   instances, as the zero-argument dispatch counts its arms (#4460), and of
   the class methods a Class receiver takes, for the defaults the call may
   leave out (poly_default_runs; it errs toward rooting). */
static int poly_arm_runs_code(Compiler *c, const char *name, int pos_argc, int splat, int kwh) {
  int n = 0;
  const PolyCand *pc = comp_poly_candidates(c, name, &n);
  for (int i = 0; i < n; i++) {
    int k = pc[i].cls;
    if (pc[i].mi < 0 || !(c->classes[k].instantiated || class_is_prim_reopen(c, k))) continue;
    if (poly_default_runs(c, &c->scopes[pc[i].mi], pos_argc, splat, kwh)) return 1;
  }
  pc = comp_cmethod_candidates(c, name, &n);
  for (int i = 0; i < n; i++)
    if (pc[i].mi >= 0 && poly_default_runs(c, &c->scopes[pc[i].mi], pos_argc, splat, kwh)) return 1;
  return 0;
}

/* Does any method of this name take a parameter as the shared handle? Only
   then can a poly dispatch's arm want an argument's handle. */
int poly_name_takes_handle(Compiler *c, const char *name) {
  for (int i = 1; name && i < c->nscopes; i++) {
    Scope *s = &c->scopes[i];
    if (!s->name || !sp_streq(s->name, name)) continue;
    for (int j = 0; j < s->nparams; j++) {
      LocalVar *q = s->pnames[j] ? scope_local(s, s->pnames[j]) : NULL;
      if (q && q->is_param && repr_of_slot(c, q).handle) return 1;
    }
  }
  return 0;
}

/* Positional `k` into an arm whose parameter is a shared handle.
   The temp holds the argument's String VALUE -- the other
   arms take that -- so a handle argument passes its slot's handle itself,
   the way a direct call's binder does (emit_arg_or_default_fill), and the
   callee's appends land in the caller's String; anything else wraps a fresh
   handle. Read at the arm, the slot is the one the temp was read from as
   long as no argument can write it in between. */
static ArmArgEffect emit_poly_shared_arg(Compiler *c, const PolyArgs *A, int k, Buf *pa) {
  TyKind at = A->atmp_ty[k];
  if (!ty_is_string(at)) return AA_MISSING;
  /* the handle taken where the argument ran, beside one that runs */
  if (A->htmp && A->htmp[k]) {
    buf_printf(pa, "_t%d", A->htmp[k]);
    return AA_HELD;
  }
  /* a temp that holds the handle is the String the argument read, before
     anything the arm runs (a default that assigns the variable, `b =
     drop!`) can change the slot */
  if (A->atmp_h && A->atmp_h[k]) { buf_printf(pa, "_t%d", A->atmp[k]); return AA_HELD; }
  int an = A->argv[k];
  NodeKind ak = nt_kind(c->nt, an);
  Buf sref; memset(&sref, 0, sizeof sref);
  int quiet = !poly_other_arg_runs(c, A->argv, A->pos_argc, A->kw ? A->kw->kwh : -1, k);
  if (quiet && (nt_is_lvar_or_ivar_read_kind(ak)) &&
      strbuf_slot_text(c, an, &sref)) {
    buf_puts(pa, sref.p);
    free(sref.p);
    return AA_HELD;
  }
  buf_printf(pa, "sp_String_new_shared(_t%d)", A->atmp[k]);
  return AA_ALLOC;
}

/* Positional `k` into a boxed rest gather: a String variable that is the
   shared handle goes over as the handle, boxed, so appends through the rest
   reach the caller's String. 0 for anything else, which boxes the temp. */
static int emit_poly_boxed_shared_arg(Compiler *c, const PolyArgs *A, int k, Buf *pa) {
  TyKind at = A->atmp_ty[k];
  if (!ty_is_string(at)) return 0;
  if (A->htmp && A->htmp[k]) {
    buf_printf(pa, "sp_box_nullable_obj(_t%d, SP_BUILTIN_STRBUF)", A->htmp[k]);
    return 1;
  }
  int an = A->argv[k];
  if (nt_kind(c->nt, an) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(c->nt, an, "name");
  Scope *vs = vn ? comp_scope_of(c, an) : NULL;
  LocalVar *lv = vs ? scope_local(vs, vn) : NULL;
  if (!repr_of_slot(c, lv).handle) return 0;
  if (poly_other_arg_runs(c, A->argv, A->pos_argc, A->kw ? A->kw->kwh : -1, k)) return 0;
  Buf sref; memset(&sref, 0, sizeof sref);
  if (!strbuf_slot_text(c, an, &sref)) return 0;
  buf_printf(pa, "sp_box_nullable_obj(%s, SP_BUILTIN_STRBUF)", sref.p);
  free(sref.p);
  return 1;
}

/* Parameter `a` of an arm, from where the layout says: a keyword by name
   from the split-off hash (emit_poly_kw_param), an argument's temp, the
   keyword hash as one more positional, the rest, the gather, or the
   default. `ct` is the gather's temp. */
static ArmArgEffect emit_poly_arm_param(Compiler *c, Scope *ms, int a, const ArgLayout *L,
                                const PolyArgs *A, int ct, const char *selfd, int read_root, Buf *pa) {
  const char *pnm = ms->pnames ? ms->pnames[a] : NULL;
  LocalVar *pv = pnm ? scope_local(ms, pnm) : NULL;
  /* a parameter inference left unknown is spelled sp_RbVal in the signature
     (emit_method's rule), so the argument arrives boxed (#4499) */
  Repr pslot = pv ? repr_of_slot(c, pv) : (Repr){ .as_ty = TY_POLY };
  TyKind pt = pslot.as_ty;
  int pt_h = pslot.handle;
  if (pt == TY_UNKNOWN) pt = TY_POLY;
  switch (L->from[a]) {
  case ARG_BY_NAME: {
    ArmArgEffect effect = emit_poly_kw_param(c, ms, a, A->kw, selfd, pa);
    if (effect != AA_MISSING) return effect;
    break;
  }
  case ARG_NODE:
    /* the argument past the positionals is the keyword hash, where it binds
       as a rest's last post (rest_bind_argc) */
    if (L->arg[a] < A->pos_argc) {
      int k = L->arg[a];
      TyKind at = A->atmp_ty[k];
      int at_h = A->atmp_h && A->atmp_h[k];
      if (pt_h) {
        ArmArgEffect effect = emit_poly_shared_arg(c, A, k, pa);
        if (effect != AA_MISSING) return effect;
      }
      /* an argument held as its bytes beside the handle it ran as (htmp: a
         sequence in parentheses ending in a shared String variable) goes
         over as that handle, boxed, nil as nil: the bytes boxed were a
         copy, and the arm's changes stayed in it */
      if (pt == TY_POLY && A->htmp && A->htmp[k] && at == TY_STRING && !at_h) {
        buf_printf(pa, "sp_box_nullable_obj(_t%d, SP_BUILTIN_STRBUF)", A->htmp[k]);
        return AA_HELD;
      }
      /* the general Array the arm rebuilds (emit_poly_temp_as) is a copy */
      if (pt == TY_POLY_ARRAY && ty_is_prim_array(at))
        refuse_copied_array_arg(c, ms, a, A->argv[k], at);
      if (pv && pv->rbs_seeded && seeded_array_kind_mismatch(pt, at))
        refuse_copied_poly_array_arg(c, ms, a, A->argv[k], pt);
      if (pt == TY_POLY_POLY_HASH && ty_is_hash(at) && at != TY_POLY_POLY_HASH)
        refuse_copied_hash_arg(c, ms, a, A->argv[k]);
      emit_poly_temp_as(c, pt, pt_h, pv, A->atmp[k], at, at_h, read_root, pa);
      return arm_conversion_effect(c, at, at_h, pt, pt_h);
    }
    /* fall through */
  case ARG_KWH:
    if (A->kw->kwall_any && (pt == TY_STR_INT_HASH || pt == TY_STR_STR_HASH || pt == TY_STR_POLY_HASH)) {
      /* a String-keyed braceless hash into a concrete Hash parameter */
      buf_printf(pa, "sp_%sHash_from_poly_hash(_t%d)", ty_hash_cname(pt), A->kw->kwall);
      return AA_ROOT;
    }
    if (!A->kw->kwall_any && pt == TY_POLY_POLY_HASH) {
      /* a Symbol-keyed braceless hash into a parameter another call gave a
         Hash with keys of any class */
      buf_puts(pa, "sp_PolyPolyHash_from_poly(");
      emit_kwh_pos_hash(c, A->kw, 1, pa);
      buf_puts(pa, ")");
      return AA_ROOT;
    }
    emit_kwh_pos_hash(c, A->kw, pt == TY_POLY, pa);
    return A->kw->kwall_any ? AA_HELD : AA_ALLOC;
  case ARG_REST:
    if (pt == TY_POLY) {
      /* (a rest parameter inference left unknown is spelled sp_RbVal as well, and takes the array boxed) */
      Buf rb; memset(&rb, 0, sizeof rb);
      emit_poly_arm_rest(c, ms, a, L, A, &rb);
      emit_boxed_text(c, TY_POLY_ARRAY, rb.p ? rb.p : "sp_PolyArray_new()", pa);
      free(rb.p);
    }
    else emit_poly_arm_rest(c, ms, a, L, A, pa);
    return AA_ROOT;
  case ARG_ELEM:
  case ARG_GATHERED: {
    CgSelfBind sv_sb = selfd ? cg_self_bind(selfd, g_cg.self.self_deref, ms->class_id)
                             : (CgSelfBind){ g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
    emit_gathered_param(c, ms, a, ct, pa);
    cg_self_unbind(sv_sb);
    return a == ms->rest_idx ? AA_ROOT : AA_ALLOC;
  }
  case ARG_DEFAULT:
    break;
  }
  CgSelfBind sv_sb = selfd ? cg_self_bind(selfd, g_cg.self.self_deref, ms->class_id)
                           : (CgSelfBind){ g_cg.self.self, g_cg.self.self_deref, g_cg.self.emitting_class_id };
  emit_arg_or_default(c, ms, a, -1, pa);
  ArmArgEffect effect = poly_arm_default_allocates(c, ms, a) ? AA_ALLOC : AA_HELD;
  cg_self_unbind(sv_sb);
  return effect;
}

/* The last handle read needs no root before a callee roots its parameters
   when the other bindings just pass held values. A default, gather or
   conversion that may allocate keeps the read rooted across the call's
   arguments, whose C evaluation order is unspecified. */
static int poly_arm_last_read(Compiler *c, Scope *ms, const ArgLayout *L, const PolyArgs *A) {
  int last = -1;
  for (int a = 0; a < ms->nparams; a++) {
    LocalVar *pv = ms->pnames && ms->pnames[a] ? scope_local(ms, ms->pnames[a]) : NULL;
    Repr pr = repr_of_slot(c, pv);
    /* A captured parameter allocates its cell before storing the value. */
    if (pr.cell == RC_HEAP) return ms->nparams;
    if (L->from[a] != ARG_NODE || L->arg[a] >= A->pos_argc) return ms->nparams;
    TyKind at = A->atmp_ty[L->arg[a]];
    int at_h = A->atmp_h && A->atmp_h[L->arg[a]];
    if (pr.as_ty == at && pr.handle == at_h) continue;
    if (pr.as_ty == TY_STRING && at_h) { last = a; continue; }
    Repr ar = repr_of(c, A->argv[L->arg[a]]);
    if (pr.kind == RK_BOXED && ar.kind != RK_STRUCT && ar.kind != RK_VOBJ) continue;
    return ms->nparams;
  }
  return last;
}

/* Both kinds of binding below hold an argument already converted for
   the callee. Keep its slot layout, including the nil bit of a numeric
   parameter. A parameter with no settled slot stays boxed. */
TyKind emit_poly_arm_binding_type(Compiler *c, LocalVar *param, Buf *pre) {
  if (param && param->type != TY_UNKNOWN) {
    emit_slot_ctype(c, param, pre);
    return param->type;
  }
  emit_ctype(c, TY_POLY, pre);
  return TY_POLY;
}

/* An arm's arguments into `cb`, the first after `lead`, each parameter as
   the layout says; what they need ahead of the call into `pre`: the gather
   and its count, then the keywords' checks (the count first, as CRuby
   judges it; a keyword error the plan found after a splat is raised there),
   and a default's hoists. A default reading an earlier parameter (`def g(u,
   v = u.upcase)`) is evaluated in the callee, where that parameter is bound;
   the arm spells it at the call site, so each argument binds to a named
   local first and the parameter is renamed to it (#4431), a rest and a
   **kwrest too, so a keyword default can read them. */
void emit_poly_arm_args(Compiler *c, Scope *m, Scope *ms, const ArgLayout *L,
                               const PolyArgs *A, const char *selfd, const char *lead,
                               Buf *pre, Buf *cb) {
  Buf *sv_pre = g_pre;
  g_pre = pre;
  int ct = -1;
  if (L->gather) {
    ct = emit_poly_gather_args(c, A, L->gather_kwh, g_pre);
    emit_gather_arity_check(c, ms, ct);
  }
  char msg[600];
  if (L->gather && kw_plan_error(&L->kw, msg, sizeof msg)) emit_poly_arity_raise(pre, msg);
  emit_poly_kw_arm_checks(c, m, ms, A->kw, A->pos_argc, L->gather, pre);
  int pd_arm = default_refs_earlier_param(c, ms);
  int last_read = pd_arm ? -1 : poly_arm_last_read(c, ms, L, A);
  int pd_uid = pd_arm ? ++g_tmp : 0, ren_base = g_ren.n;
  /* Render each argument once. Dependent defaults need the bindings
     of earlier parameters while rendering. Other arms can count the
     allocating arguments before deciding which results to hold. */
  typedef struct { Buf text; ArmArgEffect effect; } ArmArg;
  ArmArg *args = NULL;
  int allocating = 0;
  if (!pd_arm && ms->nparams > 1) {
    args = sp_xcalloc((size_t)ms->nparams, sizeof *args);
    for (int a = 0; a < ms->nparams; a++) {
      args[a].effect = emit_poly_arm_param(c, ms, a, L, A, ct, selfd, a < last_read, &args[a].text);
      if (args[a].effect != AA_HELD) allocating++;
    }
  }
  for (int a = 0; a < ms->nparams; a++) {
    buf_puts(cb, a ? ", " : lead);
    Buf pa = {0};
    ArmArgEffect effect;
    if (args) { pa = args[a].text; effect = args[a].effect; }
    else effect = emit_poly_arm_param(c, ms, a, L, A, ct, selfd, a < last_read, &pa);
    if (!pd_arm && (effect == AA_ROOT || (effect == AA_ALLOC && allocating > 1))) {
      const char *pnm = ms->pnames ? ms->pnames[a] : NULL;
      LocalVar *pv = pnm ? scope_local(ms, pnm) : NULL;
      int tf = ++g_tmp;
      TyKind pt = emit_poly_arm_binding_type(c, pv, pre);
      buf_printf(pre, " _t%d = %s; ", tf, pa.p);
      if (needs_root(pt))
        buf_printf(pre, pt == TY_POLY ? "SP_GC_ROOT_RBVAL(_t%d); " : "SP_GC_ROOT(_t%d); ", tf);
      buf_printf(cb, "_t%d", tf);
      free(pa.p);
      continue;
    }
    const char *pnm = ms->pnames ? ms->pnames[a] : NULL;
    if (pd_arm && pnm) {
      LocalVar *pv = scope_local(ms, pnm);
      TyKind pt = emit_poly_arm_binding_type(c, pv, pre);
      buf_printf(pre, " lv__pd%d_%d = %s; ", pd_uid, a, pa.p ? pa.p : default_value_from_compiler(c, pt));
      if (needs_root(pt))
        buf_printf(pre, pt == TY_POLY ? "SP_GC_ROOT_RBVAL(lv__pd%d_%d); " : "SP_GC_ROOT(lv__pd%d_%d); ", pd_uid, a);
      buf_printf(cb, "lv__pd%d_%d", pd_uid, a);
      /* a captured parameter is read by a later default through its cell */
      char pdn[48]; snprintf(pdn, sizeof pdn, "_pd%d_%d", pd_uid, a);
      emit_pd_cell_alias_into(c, pv, pdn, pre, 0);
      /* registered AFTER the binding so only a LATER default reads it */
      ren_push(pnm, "_pd%d_%d", pd_uid, a);
    }
    else buf_puts(cb, pa.p ? pa.p : "");
    free(pa.p);
  }
  free(args);
  g_ren.n = ren_base;
  g_pre = sv_pre;
}

/* The enclosing method's anonymous keyword rest, which a bare `**` forwards,
   or NULL outside such a method. */
static LocalVar *poly_anon_kwrest(Compiler *c, int node) {
  Scope *sc = comp_scope_of(c, node);
  if (!sc || sc->kwrest_idx < 0 || sc->kwrest_idx >= sc->nparams || !sc->pnames) return NULL;
  const char *nm = sc->pnames[sc->kwrest_idx];
  return nm && sp_streq(nm, "__anon_kwrest") ? scope_local(sc, nm) : NULL;
}

static int poly_kw_empty_literal(const NodeTable *nt, int src) {
  int n = 0;
  if (nt_kind(nt, src) != NK_HashNode) return 0;
  nt_arr(nt, src, "elements", &n);
  return n == 0;
}

/* A `**` operand that brings no keywords: nil, or one of another class,
   which is converted where it stands (emit_kw_splat_operand_inline) and
   raises CRuby's TypeError unless it is nil at run time. */
static int poly_kw_brings_none(Compiler *c, int src) {
  return repr_as_ty(c, src) == TY_NIL || kw_splat_checked_boxed(c, src) || kw_splat_raises(c, src);
}

/* Can the keyword hash's `**` element be merged into the arms' one
   keyword hash: a named hash, an anonymous `**`, or a literal? A hash of
   any key merges too: a key that is no Symbol is an unknown keyword to an
   arm, which the arm's check raises, where the whole hash degraded to a
   positional and every keyword-only arm raised `wrong number of arguments`.
   So does an operand that brings no keywords (poly_kw_brings_none). */
int poly_kw_splat_ok(Compiler *c, int el) {
  const NodeTable *nt = c->nt;
  int src = nt_ref(nt, el, "value");
  if (src < 0) return poly_anon_kwrest(c, el) != NULL;
  if (poly_kw_empty_literal(nt, src)) return 1;
  TyKind st = repr_as_ty(c, src);
  return st == TY_POLY || ty_is_hash(st) || poly_kw_brings_none(c, src);
}

/* 1 when a `**` of the keyword hash may carry a key that is no Symbol, so
   the arms' keyword hash has to hold any key. */
int poly_kw_any_key(Compiler *c, int kwh) {
  const NodeTable *nt = c->nt;
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    int src = nt_kind(nt, els[e]) == NK_AssocSplatNode ? nt_ref(nt, els[e], "value") : -1;
    if (src < 0 || poly_kw_empty_literal(nt, src) || poly_kw_brings_none(c, src)) continue;
    Repr sr = repr_of(c, src);
    if (sr.as_ty == TY_POLY || sr.key != TY_SYMBOL) return 1;
  }
  return 0;
}

/* `node` boxed (or as itself) into `val`, its prelude written to `b` ahead
   of the statement using it once something has run (`ran`), as
   emit_poly_arg_temp holds an argument's. */
static void poly_kw_held(Compiler *c, int node, int boxed, int ran, Buf *b, Buf *val) {
  Buf pre; memset(&pre, 0, sizeof pre);
  Buf *sv_pre = g_pre;
  if (ran) g_pre = &pre;
  if (boxed) emit_boxed(c, node, val); else emit_expr(c, node, val);
  g_pre = sv_pre;
  buf_drain_to(&pre, b);
}

/* The call's keywords as one hash, in order, so a later key wins as it does
   in CRuby: Symbol-keyed, or of any key when poly_kw_any_key. `ran` says
   the receiver or an argument ahead of them has run something. */
void emit_poly_kw_all(Compiler *c, int kwh, int th, int any, int ran, Buf *b) {
  const NodeTable *nt = c->nt;
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  const char *hk = any ? "PolyPoly" : "SymPoly";
  emit_root_new_kind(b, hk, "Hash", th, " ");
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, els[e]) != NK_AssocSplatNode) {
      int key = nt_ref(nt, els[e], "key"), val = nt_ref(nt, els[e], "value");
      Buf vb; memset(&vb, 0, sizeof vb);
      if (nt_kind(nt, key) != NK_SymbolNode) {
        /* a String or computed key, only in a hash of any key, run where
           it stands: into a temp first, as C runs a call's arguments in
           no set order and the value's run may collect the key */
        int tk = ++g_tmp;
        Buf kb; memset(&kb, 0, sizeof kb);
        poly_kw_held(c, key, 1, ran, b, &kb);
        emit_root_rbval(b, tk, kb.p, " ");
        free(kb.p);
        ran |= subtree_has_side_effect(c, key);
        poly_kw_held(c, val, 1, ran, b, &vb);
        buf_printf(b, "sp_PolyPolyHash_set(_t%d, _t%d, %s); ", th, tk, vb.p ? vb.p : "sp_box_nil()");
      }
      else {
        poly_kw_held(c, val, 1, ran, b, &vb);
        buf_printf(b, any ? "sp_PolyPolyHash_set(_t%d, sp_box_sym((sp_sym)%d), %s); "
                          : "sp_SymPolyHash_set(_t%d, (sp_sym)%d, %s); ", th,
                   comp_sym_intern(c, nt_str(nt, key, "value")), vb.p ? vb.p : "sp_box_nil()");
      }
      free(vb.p);
      ran |= subtree_has_side_effect(c, val);
      continue;
    }
    int src = nt_ref(nt, els[e], "value");
    if (src >= 0 && poly_kw_brings_none(c, src)) {
      emit_kw_splat_operand_inline(c, src, b);
      ran |= subtree_has_side_effect(c, src);
      continue;
    }
    if (any) {
      /* each source, the anonymous `**` too, merged by the walk that keeps
         a key of any class */
      Buf sb; memset(&sb, 0, sizeof sb);
      if (src >= 0 && poly_kw_empty_literal(nt, src)) continue;
      if (src >= 0) poly_kw_held(c, src, 1, ran, b, &sb);
      else {
        LocalVar *kl = poly_anon_kwrest(c, els[e]);
        Buf lr; memset(&lr, 0, sizeof lr);
        emit_local_ref(c, els[e], "__anon_kwrest", &lr);
        emit_boxed_text(c, kl->type, lr.p ? lr.p : "0", &sb);
        free(lr.p);
      }
      if (en == 1 && kw_lone_on(c)) {
        emit_kw_lone_merge(c, TY_POLY_POLY_HASH, th, TY_POLY, sb.p, b);
        free(sb.p);
        continue;
      }
      buf_printf(b, "sp_kw_merge_any(_t%d, %s); ", th, sb.p ? sb.p : "sp_box_nil()");
      free(sb.p);
      if (src >= 0) ran |= subtree_has_side_effect(c, src);
      continue;
    }
    if (src < 0) {
      LocalVar *kl = poly_anon_kwrest(c, els[e]);
      Buf lr; memset(&lr, 0, sizeof lr);
      emit_local_ref(c, els[e], "__anon_kwrest", &lr);
      if (en == 1 && c->bivar_table) emit_kw_lone_merge(c, TY_SYM_POLY_HASH, th, kl->type, lr.p, b);
      else if (kl->type == TY_SYM_POLY_HASH)
        buf_printf(b, "sp_SymPolyHash_update(_t%d, %s); ", th, lr.p ? lr.p : "NULL");
      else {
        buf_printf(b, "sp_kwrest_merge_poly(_t%d, ", th);
        emit_boxed_text(c, kl->type, lr.p ? lr.p : "0", b);
        buf_puts(b, "); ");
      }
      free(lr.p);
      continue;
    }
    if (poly_kw_empty_literal(nt, src)) continue;
    Buf sb; memset(&sb, 0, sizeof sb);
    int sym = repr_hash_is(repr_of(c, src), TY_SYMBOL, TY_POLY);
    poly_kw_held(c, src, !sym, ran, b, &sb);
    if (en == 1 && c->bivar_table) emit_kw_lone_merge(c, TY_SYM_POLY_HASH, th, sym ? TY_SYM_POLY_HASH : TY_POLY, sb.p, b);
    else buf_printf(b, sym ? "sp_SymPolyHash_update(_t%d, %s); " : "sp_kwrest_merge_poly(_t%d, %s); ",
               th, sb.p ? sb.p : (sym ? "NULL" : "sp_box_nil()"));
    free(sb.p);
    ran |= subtree_has_side_effect(c, src);
  }
}

/* Does native class k's binding of name take a poly arm's n argument
   temps of types atmp_ty? Its index into native_methods, or -1, with the
   value type it answers in *mret. */
int poly_native_arm_fits(Compiler *c, int k, const char *name, int n, const int *argv,
                         const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind *mret, int *mret_h) {
  if (mret_h) *mret_h = 0;
  /* by the argument types too: puts(Array) takes the [:any] binding, not
     the [:string] one declared first */
  /* a subclass of a native class takes the class's bindings (#9269) */
  int nk = comp_native_binding_class(c, k, name);
  int nmi = comp_native_method_find_typed(c, nk >= 0 ? nk : k, name, n, 0, atmp_ty);
  if (nmi < 0 || !native_takes(&c->native_methods[nmi], n)) return -1;
  NativeMethod *nmet = &c->native_methods[nmi];
  const NativeMethod *mre, *mstr;
  for (int ai = 0; ai < nmet->nargs; ai++) {
    const char *spec = nmet->args[ai];
    if (!spec || sp_streq(spec, "any")) continue;
    if (sp_streq(spec, "regexp")) {
      /* a boxed pattern picks the Regexp or the String binding at run time */
      if (native_pattern_boxes(c, argv[ai], atmp_ty[ai]) && native_pattern_pair(c, nmi, &mre, &mstr)) continue;
      if (re_lit_index(c, argv[ai]) < 0 && atmp_ty[ai] != TY_REGEX) return -1;
      continue;
    }
    /* a write payload takes any operand, as its #to_s */
    if (sp_streq(spec, "text")) continue;
    TyKind aw = ffi_spec_to_ty(spec);
    if (aw == TY_UNKNOWN) return -1;
    /* (an :int or :string converts any other class, or raises, at run time) */
    if (!(atmp_ty[ai] == TY_POLY || atmp_ty[ai] == aw || sp_streq(spec, "int") || sp_streq(spec, "string") ||
          (aw == TY_FLOAT && atmp_ty[ai] == TY_INT)))
      return -1;
  }
  int keeps = nmet->kind == 0 && (nmet->share & NSH_KEEPS) && nmet->share_csym &&
              nmet->nargs == 1 && !nmet->rest && n == 1 &&
              ((atmp_h && atmp_h[0]) || atmp_ty[0] == TY_POLY);
  *mret = keeps ? TY_STRING : comp_native_ret_ty(c, nmi, k);
  if (mret_h) *mret_h = keeps;
  return nmi;
}

/* Does a binding's :int or :string slot convert an operand held as t (#to_int, #to_str, or the TypeError)? */
static int native_temp_converts(const char *spec, TyKind t) {
  return spec && ((sp_streq(spec, "int") && t != TY_INT) || (sp_streq(spec, "string") && t != TY_STRING));
}
int poly_native_arm_call(Compiler *c, int k, const char *name, int n, const int *argv,
                                const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, int tv,
                                Buf *cb, TyKind *mret, int *mret_h) {
  memset(cb, 0, sizeof *cb);
  int keeps = 0;
  int nmi = poly_native_arm_fits(c, k, name, n, argv, atmp_ty, atmp_h, mret, &keeps);
  if (nmi < 0) return 0;
  if (mret_h) *mret_h = keeps;
  NativeMethod *nmet = &c->native_methods[nmi];
  /* a binding that keeps its String argument from then on
     (`native_share ... "keeps"`), handed a shared handle or a box that holds
     one, keeps that handle through its handle form; its plain form would
     keep the handle's bytes, which move as the String grows */
  const char *cs = c->classes[nmet->class_id].c_struct, *hs = nmet->share_csym;
  if (keeps && (nmet->share & NSH_KEEPS)) {
    int a = atmp[0];
    buf_printf(cb, "%s((%s *)_t%d.v.p, ", hs, cs, tv);
    if (atmp_h && atmp_h[0]) buf_printf(cb, "_t%d)", a);
    else buf_printf(cb, "sp_poly_arg_str_handle(_t%d))", a);
    return 1;
  }
  /* a boxed pattern: the binding its value takes, as the call on a typed
     receiver picks it (emit_native_pattern_poly) */
  const NativeMethod *mre, *mstr;
  int pair = n == 1 && native_pattern_boxes(c, argv[0], atmp_ty[0]) &&
             native_pattern_pair(c, nmi, &mre, &mstr);
  if (pair && atmp_ty[0] != TY_POLY) {   /* no Regexp: its #to_str, or the TypeError */
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[0]);
    buf_printf(cb, "%s((%s *)_t%d.v.p, sp_poly_arg_str_chk(", mstr->csym, cs, tv);
    emit_boxed_repr(c, repr_rendered(c, atmp_ty[0], atmp_h && atmp_h[0]), tn, cb);
    buf_puts(cb, ")");
  }
  else if (pair) {
    int a = atmp[0];
    buf_printf(cb, "((_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX)"
                   " ? %s((%s *)_t%d.v.p, (mrb_regexp_pattern *)_t%d.v.p)"
                   " : %s((%s *)_t%d.v.p, sp_poly_arg_str_chk(_t%d))",
               a, a, mre->csym, cs, tv, a, mstr->csym, cs, tv, a);
  }
  else buf_printf(cb, "%s((%s *)_t%d.v.p", nmet->csym, cs, tv);
  int ok = 1, nconv = 0;
  /* (two conversions or more run in the arguments' order ahead of the call, as emit_native_call_on has them) */
  Buf pre; memset(&pre, 0, sizeof pre);
  for (int ai = 0; ai < nmet->nargs && !pair; ai++) nconv += native_temp_converts(nmet->args[ai], atmp_ty[ai]);
  for (int ai = 0; ai < nmet->nargs && ok && !pair; ai++) {
    const char *spec = nmet->args[ai];
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[ai]);
    buf_puts(cb, ", ");
    size_t at = cb->len;
    if (!spec || sp_streq(spec, "any")) {
      if (atmp_ty[ai] == TY_POLY) buf_puts(cb, tn);
      else emit_boxed_repr(c, repr_rendered(c, atmp_ty[ai], atmp_h && atmp_h[ai]), tn, cb);
    }
    else if (sp_streq(spec, "regexp")) {
      /* a :regexp binds a regex literal at the site or a value
         typed Regexp, the same pattern pointer (#5360) */
      int rl = re_lit_index(c, argv[ai]);
      if (rl >= 0) buf_printf(cb, "%s", re_pat_name(rl));
      else if (atmp_ty[ai] == TY_REGEX) buf_puts(cb, tn);
      else { ok = 0; break; }
    }
    else {
      TyKind aw = ffi_spec_to_ty(spec), ffi = aw;
      if (sp_streq(spec, "text")) aw = TY_STRING;
      if (aw == TY_UNKNOWN) { ok = 0; break; }
      /* a write payload (`:text`, which the FFI types not) is the boxed
         operand's #to_s, as the typed call's (emit_to_s_expr): unboxed as
         a String, an Integer's was read as a pointer */
      if (atmp_ty[ai] == TY_POLY && aw != ffi) buf_printf(cb, "sp_poly_to_s(%s)", tn);
      /* (a typed operand other than a String: its #to_s, through its box) */
      else if (aw != ffi && atmp_ty[ai] != TY_STRING) {
        buf_puts(cb, "sp_poly_to_s(");
        emit_boxed_repr(c, repr_rendered(c, atmp_ty[ai], atmp_h && atmp_h[ai]), tn, cb);
        buf_puts(cb, ")");
      }
      /* a boxed operand in a String slot: its String, or CRuby's TypeError
         naming its class (unboxed as a String, an Integer was a pointer) */
      else if (atmp_ty[ai] == TY_POLY && aw == TY_STRING) buf_printf(cb, "sp_poly_arg_str_chk(%s)", tn);
      else if (atmp_ty[ai] == TY_POLY && aw == TY_INT) buf_printf(cb, "sp_poly_arg_int_chk(%s)", tn);
      else if (atmp_ty[ai] == TY_POLY) emit_unbox_text(c, aw, tn, cb);
      /* a shared handle into a String parameter: the String it holds */
      else if (aw == TY_STRING && atmp_h && atmp_h[ai]) buf_printf(cb, "(%s ? sp_String_cstr(%s) : NULL)", tn, tn);
      else if (atmp_ty[ai] == aw) buf_puts(cb, tn);
      else if (aw == TY_FLOAT && atmp_ty[ai] == TY_INT) buf_printf(cb, "(sp_float)%s", tn);
      /* a typed operand of another class: its box's implicit conversion, a
         Float truncated and CRuby's TypeError for the rest (`io.pos = 1.7`) */
      else if (sp_streq(spec, "int") || sp_streq(spec, "string")) {
        buf_puts(cb, aw == TY_INT ? "sp_poly_arg_int_chk(" : "sp_poly_arg_str_chk(");
        emit_boxed_repr(c, repr_rendered(c, atmp_ty[ai], atmp_h && atmp_h[ai]), tn, cb);
        buf_puts(cb, ")");
      }
      else { ok = 0; break; }
    }
    if (nconv > 1 && native_temp_converts(spec, atmp_ty[ai])) {
      int t = ++g_tmp;
      if (sp_streq(spec, "int")) buf_printf(&pre, "sp_int _t%d = %s; ", t, cb->p + at);
      else emit_root_cstrf(&pre, t, " ", "%s", cb->p + at);
      cb->len = at; cb->p[at] = 0;
      buf_printf(cb, "_t%d", t);
    }
  }
  if (!ok) { free(cb->p); free(pre.p); memset(cb, 0, sizeof *cb); return 0; }
  if (nmet->rest) {
    buf_printf(cb, ", %d, ", n - nmet->nargs);
    if (n == nmet->nargs) buf_puts(cb, "NULL");
    else {
      buf_puts(cb, "(sp_RbVal[]){");
      for (int ai = nmet->nargs; ai < n; ai++) {
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", atmp[ai]);
        if (ai > nmet->nargs) buf_puts(cb, ", ");
        if (atmp_ty[ai] == TY_POLY) buf_puts(cb, tn);
        else emit_boxed_repr(c, repr_rendered(c, atmp_ty[ai], atmp_h && atmp_h[ai]), tn, cb);
      }
      buf_puts(cb, "}");
    }
  }
  buf_puts(cb, ")");
  if (pre.p) {
    Buf wb; memset(&wb, 0, sizeof wb);
    buf_printf(&wb, "({ %s%s; })", pre.p, cb->p);
    free(cb->p); free(pre.p); *cb = wb;
  }
  if (sp_streq(nmet->ret, "string?")) {
    Buf wb; memset(&wb, 0, sizeof wb);
    buf_printf(&wb, "sp_box_str_new(%s)", cb->p ? cb->p : "");
    free(cb->p); *cb = wb;
  }
  *mret = comp_native_ret_ty(c, nmi, k);
  if (mret_h) *mret_h = 0;
  return 1;
}

/* the conversion it applied (PolyConv). so: the result slot holds its nil
   beside the value (an sp_oint / sp_ofloat): a plain answer goes in as
   never nil, a boxed one unboxed with its nil. */
int emit_poly_native_arm_stmt(Compiler *c, const char *call, TyKind mret, int mret_h, TyKind ret, int so,
                                     int tr, int is_setter_val, Buf *b) {
  int conv = PC_SAME;
  /* a writer in `x = v` is called for effect, as the user-class arms
     below call it: the value is v, and the setter form declares no
     result temp to assign */
  if (mret == TY_NIL || is_setter_val) {
    buf_puts(b, call ? call : ""); conv = PC_VOID;
    /* a :void binding answers nil, which the result slot does not hold yet */
    if (!is_setter_val && ret == TY_POLY) buf_printf(b, "; _t%d = sp_box_nil()", tr);
  }
  else {
    buf_printf(b, "_t%d = ", tr);
    if (ret == TY_POLY && mret != TY_POLY) { emit_boxed_repr(c, repr_rendered(c, mret, mret_h), call, b); conv = PC_BOX; }
    else if (so && mret == TY_POLY) { buf_printf(b, "%s(%s)", oint_unbox(ret), call ? call : ""); conv = PC_UNBOX; }
    else if (ret != TY_POLY && mret == TY_POLY) {
      emit_unbox_text(c, is_scalar_ret(ret) ? ret : TY_INT, call, b);
      conv = PC_UNBOX;
    }
    else if (ret == TY_STRING && mret_h) buf_printf(b, "sp_strbuf_read(%s)", call);
    else if (so) buf_printf(b, "%s(%s)", oint_of(ret), call ? call : "");
    else buf_puts(b, call ? call : "");
  }
  buf_puts(b, ";");
  return conv;
}

void emit_builtin_len_cases(Buf *b, int tr, int tv, const char *open, const char *close) {
  buf_printf(b, " case SP_BUILTIN_INT_ARRAY: case SP_BUILTIN_SYM_ARRAY: _t%d = %ssp_IntArray_length((sp_IntArray *)_t%d.v.p)%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_STR_ARRAY: _t%d = %ssp_StrArray_length((sp_StrArray *)_t%d.v.p)%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_FLT_ARRAY: _t%d = %ssp_FloatArray_length((sp_FloatArray *)_t%d.v.p)%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_POLY_ARRAY: _t%d = %ssp_PolyArray_length((sp_PolyArray *)_t%d.v.p)%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_PTR_ARRAY: _t%d = %ssp_PtrArray_length((sp_PtrArray *)_t%d.v.p)%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_POLY_POLY_HASH: _t%d = %s((sp_PolyPolyHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_SYM_POLY_HASH: _t%d = %s((sp_SymPolyHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_STR_POLY_HASH: _t%d = %s((sp_StrPolyHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  /* scalar-valued str/int-keyed hashes (a `params = {}` filled with a
     computed String key is a StrStrHash) reach a poly `.length` dispatch
     once any user `#length` exists -- without these arms the switch missed
     the cls_id and returned the seed 0 (#1614). */
  buf_printf(b, " case SP_BUILTIN_STR_STR_HASH: _t%d = %s((sp_StrStrHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_STR_INT_HASH: _t%d = %s((sp_StrIntHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_INT_STR_HASH: _t%d = %s((sp_IntStrHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
  buf_printf(b, " case SP_BUILTIN_INT_INT_HASH: _t%d = %s((sp_IntIntHash *)_t%d.v.p)->len%s; break;", tr, open, tv, close);
}

/* A builtin Hash shares the user arms' receiver, arguments and Proc.
   Re-emitting the call would evaluate them again. */
static int emit_poly_merge_default(Compiler *c, int id, const char *name, const PolyTemps *T,
                                   const PolyKw *kw, int blk_tmp, Buf *b) {
  /* (a `&b` that resolves to no block and no Proc is a call without one) */
  int tp = nt_ref(c->nt, id, "block") >= 0 ? poly_call_blk_proc(c, id, blk_tmp) : -1;
  PolyArgs args = { T->argv, T->pos_argc, T->atmp, T->atmp_ty, T->atmp_h, kw, NULL };
  int kwh = kw->kwh < 0 ? 0 : kw->kwall >= 0 ? 1 : 2;
  int copy = sp_streq(name, "merge");
  buf_printf(b, " _t%d = %s({ ", T->tr, copy ? "sp_box_obj(" : "");
  /* The conflict block can change the array a single splat came
     from as well. Iterate over the gathered arguments in every case. */
  int list = emit_poly_gather_args(c, &args, kwh, b);
  int count = ++g_tmp, data = ++g_tmp;
  buf_printf(b, "sp_int _t%d = _t%d->len; sp_RbVal *_t%d = _t%d->data; ", count, list, data, list);
  emit_hash_merge_held(c, name, TY_POLY, T->tv, count, data, tp, b);
  buf_printf(b, " })%s; break;", copy ? ", SP_BUILTIN_POLY_POLY_HASH)" : "");
  return 1;
}

/* Builtin answers for sum, fetch and the Hash merge family alongside
   user methods of the same name. */
int emit_poly_default_blk_arm(Compiler *c, int id, const char *name, const PolyTemps *T,
                              const PolyKw *kw, int blk_tmp2, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, id, "block") >= 0;
  /* (a to_hash the program gives a builtin class is not the runtime's conversion of an operand) */
  if (is_hash_merge(name) &&
      (block || (nt_argv_has_splat(nt, T->argv, T->argc) && !an_prog_reopens_into(c, id, name))))
    return emit_poly_merge_default(c, id, name, T, kw, blk_tmp2, b);

  /* Both sum's initial value and fetch's key are one held positional. */
  int sum = is_sum_name(name);
  if (!sum && !(block && is_fetch_name(name))) return 0;
  /* (a `&b` in a body inlined for a caller that gave no block passes none: the fetch without one) */
  if (!sum && blk_tmp2 < 0 && !g_cg.yield.proc_ref && resolve_forwarded_block(c, nt_ref(nt, id, "block")) < 0) {
    if ((T->argc != 1 && T->argc != 2) || T->atmp[0] <= 0 || nt_argv_has_splat(nt, T->argv, T->argc)) return 0;
    buf_printf(b, " _t%d = sp_poly_fetch(_t%d, ", T->tr, T->tv);
    for (int k = 0; k < T->argc; k++) {
      char tn[32]; snprintf(tn, sizeof tn, "_t%d", T->atmp[k]);
      if (k) buf_puts(b, ", 1, ");
      if (T->atmp_ty[k] == TY_POLY) buf_puts(b, tn);
      else emit_boxed_repr(c, repr_rendered(c, T->atmp_ty[k], T->atmp_h && T->atmp_h[k]), tn, b);
    }
    buf_puts(b, T->argc == 2 ? "); break;" : ", 0, sp_box_nil()); break;");
    return 1;
  }
  if (T->argc != 1 || T->atmp[0] <= 0 || nt_argv_has_splat(nt, T->argv, 1)) return 0;
  int tp = block ? poly_call_blk_proc(c, id, blk_tmp2) : -1;
  if (block && tp < 0) return 0;
  const char *fn = !sum ? "sp_poly_fetch_blk" : block ? "sp_poly_sum_init_proc" : "sp_poly_sum_seed";
  char tn[32]; snprintf(tn, sizeof tn, "_t%d", T->atmp[0]);
  buf_printf(b, " _t%d = %s(", T->tr, fn);
  /* (sum of a Struct adds up its members) */
  int nwalk = 0;
  for (int k = 0; sum && g_cgp.gen_obj_struct_values && k < c->nclasses; k++)
    if (poly_struct_walks(c, id, k, name)) {
      if (!nwalk++) buf_printf(b, "_t%d.tag == SP_TAG_OBJ && (", T->tv);
      else buf_puts(b, " || ");
      buf_printf(b, "_t%d.cls_id == %d", T->tv, k);
    }
  if (nwalk) buf_printf(b, ") ? sp_poly_struct_values(_t%d) : ", T->tv);
  buf_printf(b, "_t%d, ", T->tv);
  if (T->atmp_ty[0] == TY_POLY) buf_puts(b, tn);
  else emit_boxed_repr(c, repr_rendered(c, T->atmp_ty[0], T->atmp_h && T->atmp_h[0]), tn, b);
  if (block) buf_printf(b, ", _t%d", tp);
  buf_puts(b, "); break;");
  return 1;
}

/* Where the switch's own `default:` label ends in arms, the text of its cases: -1 when it has none. A label inside
   an arm (a nested switch) or a literal is not the switch's. */
static long switch_default_end(const char *arms) {
  int depth = 0;
  for (const char *p = arms; p && *p; p++) {
    if (*p == '"' || *p == '\'') {
      char q = *p;
      for (p++; *p && *p != q; p++) if (*p == '\\' && p[1]) p++;
      if (!*p) return -1;
    }
    else if (strchr("({[", *p)) depth++;
    else if (strchr(")}]", *p)) depth--;
    else if (!depth && !strncmp(p, " default:", 9)) return (long)(p + 9 - arms);
  }
  return -1;
}
/* The defaults of a zero-argument dispatch of a name a builtin answers ahead of the program's root method
   (cplan_root_split0): the root method for the values it is for, then the builtin default. 0 where the plan has no
   such split or the root method's call does not emit. */
static int emit_poly_root_split0(Compiler *c, int id, int recv, const char *name, const PolySpecials0 *ps, TyKind ret,
                                 int tv, int tr, int blk_tmp0, Buf *b) {
  if (!cplan_root_split0(c, id, ret)) return 0;
  Buf root = {0}, rest = {0};
  /* (a call with a block: the root method alone was its default, behind the same guard) */
  if (nt_ref(c->nt, id, "block") >= 0) { buf_puts(&root, " "); emit_poly_obj_default_class_guard(c, id, name, tv, &root); }
  int ok = emit_poly_root_default(c, id, recv, name, 0, NULL, NULL, NULL, NULL, ret, tv, tr, &root) == 1;
  if (ok) {
    size_t body = g_root_body;
    int sv_split = g_arm.root_split;
    g_arm.root_split = id + 1;
    int done = emit_poly_defaults0(c, id, recv, name, ps, ret, tv, tr, 0, &rest);
    emit_poly_last_default(c, id, recv, name, 0, NULL, NULL, NULL, NULL, ret, tv, tr, blk_tmp0, done, &rest);
    g_arm.root_split = sv_split;
    long at = switch_default_end(rest.p);
    if (at < 0) buf_printf(b, "%s default:%s break;", rest.p ? rest.p : "", root.p);
    else buf_printf(b, "%.*s%s%s", (int)at, rest.p, root.p, rest.p + at);
    /* the text past the root method's own, which would be the whole default without the split */
    g_pd_extra = (rest.p ? strlen(rest.p) : 0) + strlen(root.p) - body;
  }
  free(root.p); free(rest.p);
  return ok;
}


static TyKind poly_dispatch_ret_slot(Compiler *c, int id, int *string_result) {
  TyKind ret = repr_as_ty(c, id);
  /* A call typed as no value (unknown, void, nil) answers boxed: every
     other emitter renders such a value as an sp_RbVal, and its consumers
     evaluate it for its effect. */
  if (!is_scalar_ret(ret)) ret = TY_POLY;
  *string_result = ret == TY_STRING;
  return repr_poly_result_slot(ret);
}

static void emit_poly_ret_decl_open(Compiler *c, TyKind ret, int tr, int tr_o, Buf *b) {
  if (tr_o) buf_puts(b, oint_ctype(ret));
  else emit_ctype(c, is_scalar_ret(ret) ? ret : TY_INT, b);
  buf_printf(b, " _t%d = ", tr);
}

static void emit_poly_string_result_close(Compiler *c, int id, int tr, Buf *b) {
  buf_printf(b, " %s(_t%d); })",
             native_handle_wanted(c, id) || repr_native_call_handle(c, id)
               ? "sp_poly_as_strbuf" : "sp_poly_unbox_s", tr);
}

static int poly_dispatch_name_taken(Compiler *c, int id, const char *name) {
  return user_answers_call(c, id, name) || poly_cmethod_collision(c, id, name);
}

/* An argument error never reads the machine Integer payload, so a
   Bignum can share the reopening's error arm. */
static void emit_poly_method_key(Compiler *c, int id, const PolyPlan *plan, int tv, const char *name, Buf *b) {
  if (plan->flags & PPF_KEY_PRIM) {
    int k = comp_core_class(c, CORE_INTEGER);
    for (int i = 0; k >= 0 && i < plan->n; i++) {
      const PolyArm *a = &plan->arm[i];
      if (a->key == k && a->kind == PA_ARITY && a->mi >= 0) {
        buf_printf(b, "_t%d.tag == SP_TAG_BIGINT ? %d : ", tv, k);
        break;
      }
    }
  }
  emit_poly_plan_key(c, id, plan->flags & ~PPF_SEEN, tv, name, b);
}

static int emit_poly_method_dispatch0(Compiler *c, int id, const char *name,
                                      int recv, int argc, Buf *b) {
  PolySpecials0 ps;
  poly_specials0(c, id, name, &ps);
  /* Open the switch if any candidate matches, any user class owns the name
     (even at a different arity), or any special builtin arm applies. */
  if (!((ps.ncand > 0 && !cplan_facts_builtin(c, id)) || poly_dispatch_name_taken(c, id, name) || cplan_writer_misses(c, id, name) || ps.lengthlike || ps.pred ||
        ps.class_named || ps.class_reflect || ps.ostruct || ps.io_rewind ||
        ps.poly_to_a || ps.poly_to_h || boxed_stat_reader(name)))
    return 0;
  int string_result = 0;
  TyKind ret = poly_dispatch_ret_slot(c, id, &string_result);
  int tv = ++g_tmp, tr = ++g_tmp;
  /* The plan supplies receiver holding, switch keys and arms. */
  const PolyPlan pform = cplan_poly_arms(c, id);
  unsigned form = pform.flags & ~PPF_SEEN;
  if (g_plan_check) cplan_served("poly-form0");
  int root_recv = (form & PPF_ROOT) != 0 && !poly_recv_held_unrooted(id);
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b); buf_puts(b, "; ");
  if (root_recv) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", tv);
  int blk_tmp0 = emit_poly_dispatch_block(c, id, name, 1, 1, b);
  emit_poly_vis_precheck(c, id, tv, "(void)sp_stage_args_msg(NULL, 0, NULL); ", b);
  size_t pd_from = b->len;   /* the region pd_hoist may move out of line */
  unsigned long pd_lm = g_lm_moves;
  int tr_o = oint_kind(ret) && repr_opt_producer(c, id);
  emit_poly_ret_decl_open(c, ret, tr, tr_o, b);
  buf_printf(b, "%s; ", tr_o ? oint_nil(ret) : is_scalar_ret(ret) ? default_value_from_compiler(c, ret) : "0");
  int pa_frame0 = g_plan_check ? pa_begin(id) : -1;
  int sv_csd0 = g_cg.fn.cls_tag_skip;
  emit_poly_prearms0(c, id, name, &ps, ret, tv, tr, b);
  emit_poly_prearms0_blk(c, id, name, &ps, ret, tv, tr, blk_tmp0, b);
  emit_poly_str_prearm(c, id, recv, name, 0, NULL, NULL, NULL, NULL, ret, tv, tr, b);
  emit_poly_bigint_prearm(c, id, 0, &(PolyArgs){0}, blk_tmp0, ret, tv, tr, b);
  buf_puts(b, "switch ("); emit_poly_method_key(c, id, &pform, tv, name, b); buf_puts(b, ") {");
  if (g_plan_check) { pa_resume(pa_frame0); pa_flags(form); }
  emit_poly_user_arms0(c, id, name, argc, ret, tv, tr, blk_tmp0, &pform, b);
  emit_poly_enum_includer_arms0(c, id, name, ret, tv, tr, blk_tmp0, &pform, b);
  if (g_plan_check) pa_resume(pa_frame0);
  emit_poly_cases0(c, id, recv, name, &ps, ret, tv, tr, b);
  if (g_plan_check) pa_resume(pa_frame0);
  g_pd_extra = 0;
  if (!emit_poly_root_split0(c, id, recv, name, &ps, ret, tv, tr, blk_tmp0, b)) {
    int obj_default_done = emit_poly_obj_default0(c, id, name, argc, ret, tv, tr, &blk_tmp0, b);
    if (g_plan_check) pa_resume(pa_frame0);
    obj_default_done = emit_poly_defaults0(c, id, recv, name, &ps, ret, tv, tr, obj_default_done, b);
    if (g_plan_check) pa_resume(pa_frame0);
    emit_poly_last_default(c, id, recv, name, 0, NULL, NULL, NULL, NULL, ret, tv, tr, blk_tmp0, obj_default_done, b);
  }
  g_cg.fn.cls_tag_skip = sv_csd0;
  if (g_plan_check) pa_end(c, pa_frame0, cplan_poly(c, id));
  int pid0[2] = { tv, blk_tmp0 };
  TyKind pty0[2] = { TY_POLY, TY_PROC };
  g_pd_ret_ctype = tr_o ? oint_ctype(ret) : NULL;
  int hoisted0 = pd_hoist(c, id, name, b, pd_from, pd_lm, tr, is_scalar_ret(ret) ? ret : TY_INT, pid0, pty0, blk_tmp0 >= 0 ? 2 : 1);
  g_pd_ret_ctype = NULL;
  g_pd_extra = 0;
  if (!hoisted0) buf_puts(b, " }");
  if (string_result) emit_poly_string_result_close(c, id, tr, b);
  else buf_printf(b, " _t%d; })", tr);
  return 1;
}

typedef struct {
  int *atmp;
  TyKind *atmp_ty;
  unsigned char *atmp_h;
  int *htmp;
  int *kwtmp, *kwhtmp;
  TyKind *kwty;
  PolyKw kw;
  int stk;
  int tv, tr, trn_o;
  TyKind ret;
  int string_result, is_setter_val, setter_late;
  int splat_a, splat_last;
  int ran, takes_handle, arm_runs, pos_live, block_pass, later_runs;
} PolyDispatchN;

static void emit_poly_eval_pos_args(Compiler *c, const NodeTable *nt, const char *name,
                                    const int *argv, int argc, const PolySpecialsN *ps,
                                    PolyDispatchN *D, Buf *b) {
  int pos_argc = ps->pos_argc, kwh = ps->kwh, has_splat_arg = ps->has_splat_arg;
  for (int a = 0; a < pos_argc; a++) {
    D->atmp[a] = ++g_tmp;
    if (nt_kind(nt, argv[a]) == NK_SplatNode) {
      D->atmp_ty[a] = TY_POLY_ARRAY;
      Buf spre = {0}, sval = {0};
      Buf *sv_pre = g_pre;
      if (a > 0 || D->ran) g_pre = &spre;
      emit_expr(c, argv[a], &sval);
      g_pre = sv_pre;
      buf_drain_to(&spre, b);
      /* a later argument that runs code can change the list the splat handed over */
      int splat_later = D->block_pass;
      for (int z = a + 1; z < argc && !splat_later; z++)
        splat_later = nt_kind(nt, argv[z]) == NK_SplatNode || subtree_has_side_effect(c, argv[z]);
      emit_root_ptrf(b, "sp_PolyArray", D->atmp[a], " ", "%s%s%s",
                     splat_later ? "sp_PolyArray_dup(" : "", sval.p ? sval.p : "NULL", splat_later ? ")" : "");
      free(sval.p);
      D->ran = 1;
      continue;
    }
    Repr ar = repr_of(c, argv[a]);
    TyKind at = cplan_poly_arg_storage(c, argv[a]);
    int at_h = cplan_poly_arg_is_handle(c, argv[a]);
    int held = poly_arg_held(c, argv[a], at, at_h);
    TyKind tt = poly_arg_temp_ty(c, name, pos_argc, argv[a]);
    /* A set's to_str can rebind the slots holding this and later sets. */
    if (ps->strsetop_n && ps->str_arm == CP_STR_BUILTIN && !ty_is_string(tt)) D->arm_runs = 1;
    if (tt == TY_POLY && at != TY_POLY) {
      D->atmp_ty[a] = TY_POLY;
      D->atmp[a] = emit_poly_arg_temp(c, argv[a], TY_POLY, 0, 1, D->atmp[a], D->ran, b);
    } else {
      D->atmp_ty[a] = at;
      D->atmp_h[a] = (unsigned char)at_h;
      Buf sref = {0};
      NodeKind ak = nt_kind(nt, argv[a]);
      if (ty_is_string(at) &&
          (ak == NK_LocalVariableReadNode || ak == NK_InstanceVariableReadNode) &&
          (D->block_pass || poly_other_arg_runs(c, argv, pos_argc, kwh, a)) &&
          (D->takes_handle >= 0 ? D->takes_handle : (D->takes_handle = poly_name_takes_handle(c, name))) &&
          strbuf_slot_text(c, argv[a], &sref)) {
        D->htmp[a] = ++g_tmp;
        buf_printf(b, "sp_String *_t%d = %s; ", D->htmp[a], sref.p);
        free(sref.p);
        if (!at_h || (held != 2 && (a < D->pos_live || D->later_runs ||
            (D->arm_runs >= 0 ? D->arm_runs : (D->arm_runs = poly_arm_runs_code(c, name, pos_argc, has_splat_arg, kwh)))))) {
          emit_gc_root_tmp_h(c, TY_STRING, 1, D->htmp[a], b); buf_puts(b, " ");
        }
        if (at_h) D->atmp[a] = D->htmp[a];
        else D->atmp[a] = emit_poly_arg_temp(c, argv[a], at, 0, 0, D->atmp[a], D->ran, b);
      } else if (at == TY_STRING && !at_h && (D->setter_late ||
                 (ak != NK_StringNode && !arg_ran_first(argv[a], 0) &&
                  later_operand_runs(c, argv, pos_argc, kwh, a)))) {
        D->htmp[a] = ++g_tmp;
        emit_poly_route_arg(c, argv[a], at, D->htmp[a], D->atmp[a], D->ran, b);
      } else {
        D->atmp[a] = emit_poly_arg_temp(c, argv[a], at, at_h, ar.narrowed == TY_STRING, D->atmp[a], D->ran, b);
      }
    }
    D->ran |= subtree_has_side_effect(c, argv[a]);
    if (held != 2 && ty_gc_holds_refs(c, D->atmp_ty[a]) && D->atmp[a] != D->htmp[a] &&
        D->atmp[a] != head_held_temp(c, argv[a]) &&
        !(D->htmp[a] > 0 && D->atmp_ty[a] == TY_STRING && !D->atmp_h[a]) &&
        (!held || a < D->pos_live || D->later_runs ||
         (D->arm_runs >= 0 ? D->arm_runs : (D->arm_runs = poly_arm_runs_code(c, name, pos_argc, has_splat_arg, kwh))))) {
      if (D->atmp_h[a]) emit_gc_root_tmp_h(c, TY_STRING, 1, D->atmp[a], b);
      else emit_gc_root_tmp_refs(c, D->atmp_ty[a], D->atmp[a], b);
      buf_puts(b, " ");
    }
  }
}

/* Keyword values, evaluated once like the positionals (#3268), plus optional
   splat+keyword merge into D->stk. */
static void emit_poly_eval_kw_args(Compiler *c, int id, const NodeTable *nt, const char *name,
                                   int argc, const PolySpecialsN *ps, PolyDispatchN *D, Buf *b) {
  int kwh = ps->kwh, pos_argc = ps->pos_argc, kw_ds = ps->kw_ds, has_splat_arg = ps->has_splat_arg;
  int kwn = 0, kwall = -1;
  const int *kwels = NULL;
  int *kwtmp = NULL, *kwhtmp = NULL;
  TyKind *kwty = NULL;
  if (kw_ds && bop_is_array_pack_buffer(name)) emit_args_in_source_order(c, &kwh, 1, b);
  int kwall_any = kw_ds && (ps->kw_strkey || poly_kw_any_key(c, kwh));
  if (kw_ds) {
    kwall = D->atmp[pos_argc] = ++g_tmp;
    D->atmp_ty[pos_argc] = kwall_any ? TY_POLY_POLY_HASH : TY_SYM_POLY_HASH;
    emit_poly_kw_all(c, kwh, kwall, kwall_any, D->ran, b);
  } else if (kwh >= 0) {
    kwels = nt_arr(nt, kwh, "elements", &kwn);
    int kw_live = -1;
    for (int e = kwn - 1; e >= 0 && kw_live < 0; e--)
      if (!poly_inert(c, nt_ref(nt, kwels[e], "value"))) kw_live = e;
    size_t cap = (size_t)(kwn > 0 ? kwn : 1);
    kwtmp = sp_xmalloc(sizeof(int) * cap);
    kwhtmp = sp_xcalloc(cap, sizeof(int));
    kwty = sp_xmalloc(sizeof(TyKind) * cap);
    for (int e = 0; e < kwn; e++) {
      int val = nt_ref(nt, kwels[e], "value");
      int kwrooted = 0;
      kwtmp[e] = ++g_tmp;
      TyKind at = val >= 0 ? repr_as_ty(c, val) : TY_NIL;
      if (ty_is_nil_void_or_unknown(at) || (val >= 0 && oint_kind(at) && repr_has_opt(c, val))) {
        kwty[e] = TY_POLY;
        if (val >= 0) kwtmp[e] = emit_poly_arg_temp(c, val, TY_POLY, 0, 1, kwtmp[e], D->ran, b);
        else buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", kwtmp[e]);
      } else {
        kwty[e] = at;
        Buf ksref = {0};
        NodeKind vk = nt_kind(nt, val);
        int kwneeds = at == TY_STRING &&
                      ((nt_ref(nt, id, "block") >= 0 && is_hash_merge(name)) ||
                       (D->takes_handle >= 0 ? D->takes_handle : (D->takes_handle = poly_name_takes_handle(c, name))));
        if (kwneeds && nt_is_lvar_or_ivar_read_kind(vk) && strbuf_slot_text(c, val, &ksref)) {
          kwhtmp[e] = ++g_tmp;
          buf_printf(b, "sp_String *_t%d = %s; ", kwhtmp[e], ksref.p);
          emit_gc_root_tmp_h(c, TY_STRING, 1, kwhtmp[e], b); buf_puts(b, " ");
        }
        free(ksref.p);
        kwtmp[e] = emit_poly_arg_temp(c, val, at, 0, 0, kwtmp[e], D->ran, b);
        if (kwneeds && !kwhtmp[e]) {
          if (kwtmp[e] != head_held_temp(c, val)) {
            emit_gc_root_tmp_refs(c, kwty[e], kwtmp[e], b); buf_puts(b, " ");
            kwrooted = 1;
          }
          kwhtmp[e] = ++g_tmp;
          buf_printf(b, "sp_String *_t%d = sp_String_new_shared(_t%d); ", kwhtmp[e], kwtmp[e]);
          emit_gc_root_tmp_h(c, TY_STRING, 1, kwhtmp[e], b); buf_puts(b, " ");
        }
      }
      if (val >= 0) D->ran |= subtree_has_side_effect(c, val);
      if (val >= 0 && !kwrooted && ty_gc_holds_refs(c, kwty[e]) && kwtmp[e] != head_held_temp(c, val) &&
          (!poly_arg_held(c, val, kwty[e], 0) || e < kw_live ||
           (D->arm_runs >= 0 ? D->arm_runs : (D->arm_runs = poly_arm_runs_code(c, name, pos_argc, has_splat_arg, kwh))))) {
        emit_gc_root_tmp_refs(c, kwty[e], kwtmp[e], b); buf_puts(b, " ");
      }
    }
    /* Hold the keyword hash as atmp[pos_argc] for builtin arms that read it as
       the last positional argument (cplan_poly_kwh_operand, index/delete/dig/values_at). */
    if (cplan_poly_kwh_operand(name, argc) || ps->arr_index ||
        ps->pdelete || ps->pdig || ps->pvalues_at) {
      D->atmp[pos_argc] = ++g_tmp;
      D->atmp_ty[pos_argc] = TY_SYM_POLY_HASH;
      buf_printf(b, "sp_SymPolyHash *_t%d = ", D->atmp[pos_argc]);
      emit_kwh_sym_hash(c, &(PolyKw){ .kwh = kwh, .kwn = kwn, .kwall = -1, .kwels = kwels, .kwtmp = kwtmp, .kwty = kwty }, NULL, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", D->atmp[pos_argc]);
    }
  }
  D->kwtmp = kwtmp; D->kwhtmp = kwhtmp; D->kwty = kwty;
  D->kw = (PolyKw){ kwh, kwn, kwall, kwels, kwtmp, kwty, kwall_any, kwhtmp };
  D->stk = -1;
  if (D->splat_last && kwh >= 0) {
    D->stk = ++g_tmp;
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_PolyArray_append_all(_t%d, _t%d); ", D->stk, D->stk, D->stk, D->atmp[D->splat_a]);
    if (kwall >= 0)
      buf_printf(b, "if (_t%d->len > 0) sp_PolyArray_push(_t%d, sp_box_obj(_t%d, %s)); ",
                 kwall, D->stk, kwall, kwall_any ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
    else {
      buf_printf(b, "sp_PolyArray_push(_t%d, sp_box_obj(", D->stk);
      emit_kwh_sym_hash(c, &D->kw, NULL, b);
      buf_puts(b, ", SP_BUILTIN_SYM_POLY_HASH)); ");
    }
  }
}

/* A private or protected method raises once its arguments have run, as CRuby
   evaluates them before the visibility check. */
static void emit_poly_vis_stage_args(Compiler *c, int id, const NodeTable *nt,
                                     const int *argv, const PolySpecialsN *ps,
                                     const PolyDispatchN *D, Buf *b) {
  PolyArgs va = { argv, ps->pos_argc, D->atmp, D->atmp_ty, D->atmp_h, &D->kw, D->htmp };
  Buf vc = {0}, vs = {0};
  emit_poly_vis_precheck(c, id, D->tv, VIS_STAGE_HERE, &vc);
  if (vc.len) {
    for (int k = 0; k < ps->pos_argc; k++) {
      if (D->atmp_h && D->atmp_h[k]) emit_gc_root_tmp_h(c, D->atmp_ty[k], 1, D->atmp[k], &vs);
      else if (ty_gc_holds_refs(c, D->atmp_ty[k])) emit_gc_root_tmp_refs(c, D->atmp_ty[k], D->atmp[k], &vs);
    }
    for (int k = 0; k < D->kw.kwn; k++)
      if (D->kw.kwtmp && D->kw.kwtmp[k] > 0 && ty_gc_holds_refs(c, D->kw.kwty[k]))
        emit_gc_root_tmp_refs(c, D->kw.kwty[k], D->kw.kwtmp[k], &vs);
    int kwh = ps->kwh;
    int vl = emit_poly_gather_args(c, &va, kwh < 0 ? 0 : D->kw.kwall >= 0 && kwh_only_spreads(nt, kwh) ? 1 : 2, &vs);
    buf_printf(&vs, "sp_exc_stage_key(sp_box_poly_array(_t%d)); ", vl);
    emit_vis_staged(&vc, vs.p, b);
  }
  free(vc.p); free(vs.p);
}

static void emit_poly_result_seed_n(Compiler *c, const int *argv, int argc,
                                    const PolySpecialsN *ps, const PolyDispatchN *D, Buf *b) {
  emit_poly_ret_decl_open(c, D->ret, D->tr, D->trn_o, b);
  if (ps->fetch && argc == 2) {
    char dn[40]; snprintf(dn, sizeof dn, "_t%d", D->atmp[1]);
    int dt_h = D->atmp_h[1];
    TyKind dt = dt_h ? TY_STRING : D->atmp_ty[1] == TY_POLY ? TY_POLY : repr_as_ty(c, argv[1]);
    if (D->ret == TY_POLY) emit_boxed_repr(c, repr_rendered(c, dt, dt_h), dn, b);
    else if (D->trn_o && dt == TY_NIL) buf_puts(b, oint_nil(D->ret));
    else if (D->trn_o && dt == TY_POLY) buf_printf(b, "%s(%s)", oint_unbox(D->ret), dn);
    else if (D->trn_o && !repr_opt_producer(c, argv[1])) buf_printf(b, "%s(%s)", oint_of(D->ret), dn);
    else buf_puts(b, dn);
  } else {
    buf_puts(b, D->trn_o ? oint_nil(D->ret) : is_scalar_ret(D->ret) ? default_value_from_compiler(c, D->ret) : "0");
  }
  buf_puts(b, "; ");
}

static int emit_poly_hoist_n(Compiler *c, int id, const char *name, int argc,
                             const PolySpecialsN *ps, const PolyDispatchN *D,
                             size_t pd_from, unsigned long pd_lm, int blk_tmp2, Buf *b) {
  int npd = 3 + argc + D->kw.kwn;
  int *pid = sp_xmalloc(sizeof(int) * (size_t)npd);
  TyKind *pty = sp_xmalloc(sizeof(TyKind) * (size_t)npd);
  unsigned char *pty_h = sp_xcalloc((size_t)npd, 1);
  int n = 0;
  pid[n] = D->tv; pty[n++] = TY_POLY;
  for (int a = 0; a < ps->pos_argc; a++) { pid[n] = D->atmp[a]; pty_h[n] = D->atmp_h[a]; pty[n++] = D->atmp_ty[a]; }
  if (ps->kwh >= 0 && (ps->kw_ds || cplan_poly_kwh_operand(name, argc))) {
    pid[n] = D->atmp[ps->pos_argc]; pty[n++] = D->atmp_ty[ps->pos_argc];
  }
  for (int e = 0; e < D->kw.kwn; e++) { pid[n] = D->kw.kwtmp[e]; pty[n++] = D->kw.kwty[e]; }
  if (D->stk >= 0) { pid[n] = D->stk; pty[n++] = TY_POLY_ARRAY; }
  if (blk_tmp2 >= 0) { pid[n] = blk_tmp2; pty[n++] = TY_PROC; }
  g_pd_ret_ctype = D->trn_o ? oint_ctype(D->ret) : NULL;
  int pd_done = pd_hoist_h(c, id, name, b, pd_from, pd_lm, D->tr,
                           is_scalar_ret(D->ret) ? D->ret : TY_INT, pid, pty, pty_h, n);
  g_pd_ret_ctype = NULL;
  free(pid); free(pty); free(pty_h);
  return pd_done;
}

static void emit_poly_close_n(Compiler *c, int id, const int *argv, const Repr *rr,
                              const PolyDispatchN *D, int pd_done, Buf *b) {
  if (!pd_done) buf_puts(b, " }");
  if (!pd_done && D->setter_late && D->htmp[0]) {
    buf_printf(b, " sp_strbuf_read(_t%d); })", D->htmp[0]);
  } else if (!pd_done && D->is_setter_val && D->atmp_h[0] && rr->as_ty == TY_STRING) {
    char sref[32]; snprintf(sref, sizeof sref, "_t%d", D->atmp[0]);
    buf_puts(b, " "); emit_strbuf_node_read(c, id, sref, b); buf_puts(b, "; })");
  } else if (!pd_done && D->is_setter_val && oint_kind(D->ret) && (D->trn_o || D->atmp_ty[0] == TY_POLY)) {
    char sref[32]; snprintf(sref, sizeof sref, "_t%d", D->atmp[0]);
    buf_puts(b, " ");
    if (D->atmp_ty[0] == TY_POLY && D->trn_o) buf_printf(b, "%s(%s)", oint_unbox(D->ret), sref);
    else if (D->atmp_ty[0] == TY_POLY) emit_unbox_text(c, D->ret, sref, b);
    else buf_printf(b, "%s(%s)", oint_of(D->ret), sref);
    buf_puts(b, "; })");
  } else if (!pd_done && D->is_setter_val && rr->kind == RK_BOXED && D->atmp_ty[0] != TY_POLY &&
             D->atmp_ty[0] != TY_UNKNOWN && !repr_has_opt(c, argv[0])) {
    char sref[32]; snprintf(sref, sizeof sref, "_t%d", D->atmp[0]);
    buf_puts(b, " ");
    emit_boxed_repr(c, repr_rendered(c, D->atmp_ty[0], D->atmp_h[0]), sref, b);
    buf_puts(b, "; })");
  } else if (D->string_result && !D->is_setter_val) {
    emit_poly_string_result_close(c, id, D->tr, b);
  } else {
    buf_printf(b, " _t%d; })", pd_done || !D->is_setter_val ? D->tr : D->atmp[0]);
  }
}

static int emit_poly_method_dispatch_n(Compiler *c, int id, const NodeTable *nt, const char *name,
                                       int recv, int argc, const int *argv, Buf *b) {
  PolySpecialsN ps;
  poly_specials_n(c, id, name, argc, argv, &ps);
  if (!(ps.ncand > 0 || poly_dispatch_name_taken(c, id, name) || cplan_writer_misses(c, id, name) || ps.index || ps.pdelete ||
        ps.pdig || ps.pvalues_at || ps.pfirstn || ps.include || ps.fetch || ps.push ||
        ps.unshift || ps.pjoin || ps.ppack || ps.pred || ps.strftime || ps.intersect ||
        ps.arr_index || ps.cover || ps.gcdlcm || ps.pmerge || ps.ctryconv || ps.strsetop_n ||
        (is_neq_name(name) && class_ne_uses_poly_dispatch(c, id))))
    return 0;
  PolyDispatchN D = { .stk = -1, .splat_a = -1, .takes_handle = -1, .arm_runs = -1 };
  poly_specials_n_splat(c, argv, &ps, &D.splat_a, &D.splat_last);
  Repr rr = repr_of(c, id);
  D.ret = poly_dispatch_ret_slot(c, id, &D.string_result);
  D.tv = ++g_tmp; D.tr = ++g_tmp;
  D.is_setter_val = argc == 1 && !ps.has_splat_arg && call_is_setter_assign(nt, id) &&
                    nt_ref(nt, id, "block") < 0;
  D.atmp = sp_xcalloc((size_t)argc, sizeof(int));
  D.atmp_ty = sp_xcalloc((size_t)argc, sizeof(TyKind));
  D.atmp_h = sp_xcalloc((size_t)argc, 1);
  D.htmp = sp_xcalloc((size_t)argc, sizeof(int));
  D.pos_live = poly_last_live(c, argv, ps.pos_argc);
  int block = nt_ref(nt, id, "block");
  D.block_pass = block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode &&
                 nt_ref(nt, block, "expression") >= 0;
  D.later_runs = D.block_pass || poly_kw_runs(c, ps.kwh);
  buf_printf(b, "({ sp_RbVal _t%d = ", D.tv); emit_poly_str_aset_recv(c, recv, &ps, argv, b);
  buf_puts(b, "; ");
  if (!poly_recv_held_unrooted(id)) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", D.tv);
  D.ran = subtree_has_side_effect(c, recv);
  D.setter_late = D.is_setter_val && rr.as_ty == TY_STRING &&
                  user_assign_handle(c, id) && writers_change_param(c, id);
  emit_poly_eval_pos_args(c, nt, name, argv, argc, &ps, &D, b);
  int kwmark = g_argov.n;
  emit_poly_eval_kw_args(c, id, nt, name, argc, &ps, &D, b);
  int blk_tmp2 = emit_poly_dispatch_block(c, id, name, 0, !ps.has_splat_arg || D.splat_last, b);
  emit_poly_vis_stage_args(c, id, nt, argv, &ps, &D, b);
  size_t pd_from = b->len;
  unsigned long pd_lm = g_lm_moves;
  D.trn_o = oint_kind(D.ret) && repr_opt_producer(c, id);
  if (!D.is_setter_val) emit_poly_result_seed_n(c, argv, argc, &ps, &D, b);
  char idxref[64] = "";
  if (ps.index && D.atmp_ty[0] == TY_POLY) snprintf(idxref, sizeof idxref, "sp_poly_arg_int_chk(_t%d)", D.atmp[0]);
  else if (ps.index) snprintf(idxref, sizeof idxref, "_t%d", D.atmp[0]);
  for (int a = 0; a < ps.pos_argc; a++)
    if (D.htmp[a] > 0 && D.atmp[a] != D.htmp[a] && D.atmp_ty[a] == TY_STRING && !D.atmp_h[a])
      buf_printf(b, "_t%d = sp_strbuf_read(_t%d); ", D.atmp[a], D.htmp[a]);
  PolyTemps ptemps = { argc, ps.pos_argc, argv, D.atmp, D.atmp_ty, D.atmp_h, D.kw.kwall, D.kw.kwn,
                       D.kw.kwels, D.kw.kwtmp, D.kw.kwty, D.ret, D.tv, D.tr, idxref, id, 0 };
  int pa_frame = g_plan_check ? pa_begin(id) : -1;
  if (D.setter_late && D.htmp[0]) {
    if (D.atmp_h && D.atmp_h[0]) ran_first_bind_read(argv[0], D.htmp[0]);
    else ran_first_bind(argv[0], D.atmp[0], D.htmp[0]);
  }
  const char *wbase = NULL;
  int wr_kw = argc == 1 && ps.pos_argc == 0 && ps.kwh >= 0;
  /* (one the analysis typed as the general Array or Hash, as the attributes are then, is stored as it is: the builtin
     default would build another) */
  int wr_empty = D.is_setter_val && ps.pos_argc == 1 && D.splat_a < 0 &&
                 (D.atmp_ty[0] == TY_POLY || D.atmp_ty[0] == TY_POLY_ARRAY || D.atmp_ty[0] == TY_POLY_POLY_HASH) &&
                 an_bare_empty_container(c, argv[0]);
  int attr_wr = poly_writer_attr_arms(c, id, name, argc, ps.pos_argc, ps.kwh, D.splat_a, D.ret,
                                      ps.pos_argc == 1 ? poly_arg_temp_ty(c, name, ps.pos_argc, argv[0]) : TY_POLY,
                                      D.is_setter_val && !wr_empty, &wbase);
  int wr_spl = attr_wr && D.splat_a == 0;
  int wr_src = attr_wr ? (wr_kw || wr_spl ? ++g_tmp : D.atmp[0]) : -1;
  TyKind wr_ty = wr_kw || wr_spl ? TY_POLY : attr_wr ? D.atmp_ty[0] : TY_UNKNOWN;
  int wr_h = !wr_kw && !wr_spl && attr_wr && D.atmp_h[0];
  int wr_arr = wr_spl ? (D.stk >= 0 ? D.stk : D.atmp[0]) : -1;
  if (wr_spl)
    buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_get(_t%d, 0); SP_GC_ROOT_RBVAL(_t%d); ", wr_src, wr_arr, wr_src);
  if (attr_wr && wr_kw) {
    buf_printf(b, "sp_RbVal _t%d = ", wr_src); emit_kwh_pos_hash(c, &D.kw, 1, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", wr_src);
  }
  if (attr_wr && !D.is_setter_val) {
    char an[32]; snprintf(an, sizeof an, "_t%d", wr_src);
    buf_printf(b, "_t%d = ", D.tr);
    if (wr_ty == TY_POLY && D.ret != TY_POLY && oint_kind(D.ret)) buf_printf(b, "%s(%s)", oint_unbox(D.ret), an);
    else if (D.trn_o && wr_ty != TY_POLY) buf_printf(b, "%s(%s)", oint_of(D.ret), an);
    else if (wr_ty == TY_POLY || D.ret != TY_POLY) buf_puts(b, an);
    else emit_boxed_repr(c, repr_rendered(c, wr_ty, wr_h), an, b);
    buf_puts(b, "; ");
  }
  ptemps.kwh_tmp = emit_poly_callable_kwh_decl(c, name, &ps, &ptemps, &D.kw, b);
  emit_poly_prearms_n(c, id, name, &ps, &ptemps, &D.kw, b);
  int sv_csd2 = g_cg.fn.cls_tag_skip;
  emit_poly_prearms_n_blk(c, id, name, &ps, &ptemps, D.atmp, D.atmp_ty, &D.kw, D.htmp,
                          D.is_setter_val, D.splat_a, D.splat_last, D.stk, blk_tmp2, b);
  const PolyPlan pform = cplan_poly_arms(c, id);
  unsigned form = pform.flags & ~PPF_SEEN;
  if (g_plan_check) cplan_served("poly-form-n");
  if (ps.kw_pos) emit_poly_str_aset_prearm(c, recv, &ps, &ptemps, b);
  if (ps.kw_pos && !ps.has_splat_arg && ps.str_arm == CP_STR_BUILTIN) {
    const PolyPlan prearms = ps.strsetop_n || ps.strencode ? cplan_poly(c, id) : (PolyPlan){0};
    if (!cplan_poly_has_family(&prearms, PB_STR_SETOP) && !cplan_poly_has_family(&prearms, PB_STR_ENCODE))
      emit_poly_str_prearm(c, id, recv, name, argc, argv, D.atmp, D.atmp_ty, D.atmp_h, D.ret, D.tv, D.tr, b);
  }
  PolyArgs big_args = { argv, ps.pos_argc, D.atmp, D.atmp_ty, D.atmp_h, &D.kw, D.htmp };
  emit_poly_bigint_prearm(c, id, argc, &big_args, blk_tmp2, D.ret, D.tv, D.tr, b);
  buf_puts(b, "switch (");
  size_t sw_start = b->len;
  emit_poly_method_key(c, id, &pform, D.tv, name, b);
  buf_puts(b, ") {");
  if (g_plan_check) { pa_resume(pa_frame); pa_flags(form); }
  { PolyUserArgs U = { argc, ps.pos_argc, ps.kwh, D.kw.kwall, D.kw.kwall_any, ps.kw_pos, ps.has_splat_arg,
                       D.splat_a, D.stk, D.is_setter_val, blk_tmp2, D.tv, D.tr, D.ret, argv, D.atmp, D.htmp,
                       D.atmp_ty, D.atmp_h, &D.kw, &pform, NULL };
    unsigned char *skip = NULL;
    if (attr_wr) {
      skip = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
      for (int k = 0; k < c->nclasses; k++) skip[k] = (unsigned char)cplan_boxed_writer_attr_wins(c, id, k, wbase);
    }
    U.skip_cls = skip;
    emit_poly_user_arms_n(c, id, name, &U, b);
    free(skip);
  }
  if (attr_wr) {
    char an[96], objp[32];
    if (wr_spl) snprintf(an, sizeof an, "({ sp_arity_check(_t%d->len, 1, 1, NULL); _t%d; })", wr_arr, wr_src);
    else snprintf(an, sizeof an, "_t%d", wr_src);
    snprintf(objp, sizeof objp, "_t%d.v.p", D.tv);
    emit_boxed_writer_arms_h(c, wbase, name, objp, an, wr_ty, wr_h, wr_kw ? -1 : argv[0], D.tv, wr_src, 0, 0, -1,
                             1, wr_empty && D.atmp_ty[0] == TY_POLY ? argv[0] : -1, b);
  }
  int is_aref = is_aref_name(name) && argc == 1 && D.splat_a < 0;
  int is_aref2 = is_aref_name(name) && argc == 2 && D.splat_a < 0;
  int is_fetch_arm = is_fetch_name(name) && (argc == 1 || argc == 2) && D.splat_a < 0 &&
                     nt_ref(nt, id, "block") < 0;
  if (g_plan_check) pa_resume(pa_frame);
  emit_poly_cases_n(c, id, name, &ps, &ptemps, &D.kw, D.splat_a, is_aref, is_fetch_arm, b);
  if (g_plan_check) pa_resume(pa_frame);
  emit_poly_defaults_n(c, id, recv, name, &ps, &ptemps, &D.kw, D.splat_a, is_aref, is_aref2, is_fetch_arm,
                       blk_tmp2, D.is_setter_val, b);
  if (g_plan_check) pa_resume(pa_frame);
  if (!D.is_setter_val && !strstr(b->p + sw_start, " default:"))
    emit_poly_last_default(c, id, recv, name, argc, argv, D.atmp, D.atmp_ty, D.atmp_h, D.ret, D.tv, D.tr, blk_tmp2, -1, b);
  if (g_plan_check) pa_end(c, pa_frame, cplan_poly(c, id));
  int pd_done = !D.is_setter_val ? emit_poly_hoist_n(c, id, name, argc, &ps, &D, pd_from, pd_lm, blk_tmp2, b) : 0;
  emit_poly_close_n(c, id, argv, &rr, &D, pd_done, b);
  free(D.atmp); free(D.atmp_ty); free(D.atmp_h); free(D.htmp);
  free(D.kwtmp); free(D.kwhtmp); free(D.kwty);
  view_unbind(kwmark);
  c->args_in_call = recv;
  g_cg.fn.cls_tag_skip = sv_csd2;
  return 1;
}

int emit_poly_method_dispatch(Compiler *c, int id, Buf *b) {
  /* Re-entered from this very dispatch's builtin-container arm: decline (#3459). */
  if (g_arm.pd_skip == id) return 0;
  if (emit_or_take_back(c, id, b, emit_range_literal_cover)) return 1;
  const NodeTable *nt = c->nt;
  const char *name = view_swap_name(c, id);
  int recv = nt_ref(nt, id, "receiver");
  int argc;
  const int *argv = call_args(nt, id, &argc);
  int rt_boxed = repr_of(c, recv).kind == RK_BOXED;
  /* A boxed relational comparison with no planned class arm uses its builtin path directly. */
  if (rt_boxed && argc == 1 && is_cmp_op(name) && !cplan_user_fresh(c, id).delegate &&
      sp_streq(name, view_call_name(c, id)) && cplan_poly_arms(c, id).n == 0)
    return 0;
  if (recv < 0 || !rt_boxed) return 0;
  /* A super into String's each_line or lines, whose self is boxed to keep a line that is the instance itself: the
     builtin's loop (emit_poly_string_lines_split), with no class to pick */
  if (is_str_line_method(name) && cplan_builtin_call(c, id)) return 0;
  if (argc == 0) return emit_poly_method_dispatch0(c, id, name, recv, argc, b);
  if (argc > 0) return emit_poly_method_dispatch_n(c, id, nt, name, recv, argc, argv, b);
  return 0;
}

void codegen_call_poly_caches_free(void) {
  for (int i = 0; i < g_bmt_cap; i++) free(g_bmt_name[i]);
  free(g_bmt_name); free(g_bmt_min); free(g_bmt_max);
  g_bmt_name = NULL; g_bmt_min = g_bmt_max = NULL; g_bmt_cap = 0;
  for (int i = 0; i < pd_cap; i++) free(pd_tab[i].key);
  free(pd_tab); pd_tab = NULL; pd_cap = pd_count = 0;
  for (int i = 0; i < pd_fns && i < pd_def_cap; i++) { free(pd_proto[i]); free(pd_def[i]); }
  free(pd_proto); free(pd_def); free(pd_sites); free(pd_owner); pd_proto = pd_def = NULL; pd_sites = pd_owner = NULL; pd_def_cap = 0;
  free(pd_name); free(pd_nhash); pd_name = NULL; pd_nhash = NULL; pd_name_cap = 0;
  pd_fns = 0;
  g_lift_recv = -1; g_lift_kinds = 0; g_spread_blk_arm = 0; g_root_body = 0;
  pd_allow_alocal = 0; g_pd_ret_ctype = NULL; g_pd_extra = 0; g_pd_param_ctypes = NULL;
}
