/* codegen_call_concurrency.c -- the builtin-op emitters of the concurrency
   handles (Fiber, Thread, Queue, Mutex, ConditionVariable) that are more
   than one C expression around the receiver; the rest are templates in
   builtin_ops.c. Each answers 1 when it emitted the call, 0 (having
   emitted nothing) to leave it to the chain after the lookup. */

#include "codegen_internal.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "value_pos.h"

int emit_op_thread_raise(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  /* Thread#raise answers nil (the thread raises, or a dead one does not),
     as the boxed receiver's arm does */
  buf_puts(b, "((void)(");
  emit_concurrency_raise(c, rb.p ? rb.p : "NULL", argc, argv, "sp_thread", 't', "sp_Thread_raise", b);
  buf_puts(b, "), sp_box_nil())");
  free(rb.p);
  return 1;
}

/* Thread#[] / []= / key? by a key that is not a Symbol, and
   thread_variable_get / _set / ?: the key goes through
   sp_thread_local_key */
int emit_op_thread_tls(Compiler *c, const BopCtx *x, Buf *b) {
  const char *name = x->name;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tv_get = sp_streq(name, "thread_variable_get"), tv_set = sp_streq(name, "thread_variable_set"),
      tv_key = sp_streq(name, "thread_variable?");
  /* fetch(key[, default]): the local, the default, or the KeyError */
  if (sp_streq(name, "fetch") && (argc == 1 || argc == 2)) {
    int tt = ++g_tmp, tk = ++g_tmp, tv = ++g_tmp;
    buf_printf(b, "({ sp_thread *_t%d = ", tt); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tt, tk); emit_boxed(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tk, tv);
    if (argc == 2) emit_boxed(c, argv[1], b); else buf_puts(b, "sp_box_nil()");
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Thread_tls_fetch(_t%d, _t%d, %d, _t%d); })", tv, tt, tk, argc == 2, tv);
    return 1;
  }
  if (((sp_streq(name, "[]") || sp_streq(name, "key?") || tv_get || tv_key) && argc == 1) ||
      ((sp_streq(name, "[]=") || tv_set) && argc == 2)) {
    int tt = ++g_tmp, tk = ++g_tmp, tv = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_thread", recv, tt, " ", b);
    emit_root_boxed_node(c, argv[0], tk, "", b);
    if (argc == 2) {
      buf_puts(b, " "); emit_root_boxed_node(c, argv[1], tv, "", b);
    }
    buf_printf(b, " sp_Thread_%s_%s(_t%d, sp_thread_local_key(_t%d)",
               (tv_get || tv_set || tv_key) ? "tvar" : "tls",
               argc == 2 ? "set" : (sp_streq(name, "[]") || tv_get) ? "get" : "key", tt, tk);
    if (argc == 2) buf_printf(b, ", _t%d", tv);
    buf_puts(b, "); })"); return 1;
  }
  return 0;
}

/* #sleep / #sleep(timeout): nil (or no argument) sleeps until #wakeup */
int emit_op_mutex_sleep(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  TyKind st = argc == 1 ? repr_as_ty(c, argv[0]) : TY_NIL;
  int tm = ++g_tmp;
  buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_mutex", recv, tm, " ", b);   /* it may be the only reference while we park */
  if (argc == 0) buf_printf(b, "sp_Mutex_sleep(_t%d, 0, SP_FLT(0.0)); })", tm);
  else if (ty_is_int_or_float(st)) {
    buf_printf(b, "sp_Mutex_sleep(_t%d, 1, (sp_float)(", tm); emit_expr(c, argv[0], b); buf_puts(b, ")); })");
  }
  else if (st == TY_NIL) {
    buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b);
    buf_printf(b, "); sp_Mutex_sleep(_t%d, 0, SP_FLT(0.0)); })", tm);
  }
  else {   /* a boxed timeout: nil means none */
    int ta = ++g_tmp;
    buf_printf(b, "sp_RbVal _t%d = ", ta); emit_boxed(c, argv[0], b);
    buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? sp_Mutex_sleep(_t%d, 0, SP_FLT(0.0))"
                  " : sp_Mutex_sleep(_t%d, 1, sp_poly_time_interval(_t%d)); })", ta, tm, tm, ta);
  }
  return 1;
}

/* wait(mutex): release the mutex, park, re-acquire. The 2-arg
   `wait(mutex, timeout)` form uses the scheduler's deadline queue.
   A nil timeout means no deadline, and non-positive timeouts take the
   existing release-and-reacquire path without parking. The value is
   the runtime's answer: nil on a timeout, else the seconds slept. */
/* The mutex a wait takes: a boxed one (a value an initialize took through a
   dynamic `klass.new(*args)`, say) is unboxed, raising for anything else */
static void emit_condvar_mutex_arg(Compiler *c, int arg, Buf *b) {
  if (repr_of(c, arg).kind == RK_BOXED) {
    buf_puts(b, "sp_poly_as_mutex("); emit_boxed(c, arg, b); buf_puts(b, ", \"wait\")");
  }
  else emit_expr(c, arg, b);
}
int emit_op_condvar_wait(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int t = ++g_tmp;
  buf_printf(b, "({ sp_condvar *_t%d = ", t); emit_expr(c, recv, b);
  if (argc == 1) {
    buf_printf(b, "; sp_CondVar_wait(_t%d, ", t); emit_condvar_mutex_arg(c, argv[0], b);
    buf_puts(b, "); })");
  }
  else {
    /* argv[0] is the mutex, argv[1] is the timeout */
    int to_arg = argv[1];
    NodeKind ak = nt_kind(c->nt, to_arg);
    Repr tr = repr_of(c, to_arg);
    if (ak == NK_IntegerNode &&
        (int)nt_int(c->nt, to_arg, "value", 0) == 0) {
      buf_printf(b, "; sp_CondVar_wait_nb(_t%d, ", t); emit_condvar_mutex_arg(c, argv[0], b);
      buf_puts(b, "); })");
    }
    else if (nt_kind(c->nt, to_arg) == NK_NilNode) {
      buf_printf(b, "; sp_CondVar_wait(_t%d, ", t); emit_condvar_mutex_arg(c, argv[0], b);
      buf_puts(b, "); })");
    }
    else if (tr.as_ty == TY_NIL) {
      /* A non-literal nil expression (for example, a method returning
         nil) still has to run for its side effects, then means no timeout. */
      int m = ++g_tmp;
      buf_printf(b, "; sp_mutex *_m%d = ", m); emit_condvar_mutex_arg(c, argv[0], b);
      buf_puts(b, "; (void)("); emit_expr_for_effect(c, to_arg, b);
      buf_printf(b, "); sp_CondVar_wait(_t%d, _m%d); })", t, m);
    }
    else {
      int m = ++g_tmp;
      buf_printf(b, "; sp_mutex *_m%d = ", m); emit_condvar_mutex_arg(c, argv[0], b);
      if (tr.kind == RK_BOXED || tr.untyped) {
        int timeout = ++g_tmp;
        buf_printf(b, "; sp_RbVal _timeout%d = ", timeout); emit_boxed(c, to_arg, b);
        buf_printf(b, "; _timeout%d.tag == SP_TAG_NIL ? sp_CondVar_wait(_t%d, _m%d) "
                      ": sp_CondVar_wait_timeout(_t%d, _m%d, sp_poly_to_f_with_rational(_timeout%d)); })",
                   timeout, t, m, t, m, timeout);
      }
      /* an Integer or Float timeout that can be nil: nil waits with no
         timeout, as a boxed nil does */
      else if (tr.kind == RK_OPT) {
        int timeout = ++g_tmp;
        TyKind tk = tr.as_ty;
        buf_printf(b, "; %s _timeout%d = ", oint_ctype(tk), timeout); emit_oint_expr(c, to_arg, tk, b);
        buf_printf(b, "; _timeout%d.nil ? sp_CondVar_wait(_t%d, _m%d) "
                      ": sp_CondVar_wait_timeout(_t%d, _m%d, (sp_float)_timeout%d.v); })",
                   timeout, t, m, t, m, timeout);
      }
      else {
        int timeout = ++g_tmp;
        buf_printf(b, "; sp_float _timeout%d = ", timeout); emit_float_expr(c, to_arg, b);
        buf_printf(b, "; sp_CondVar_wait_timeout(_t%d, _m%d, _timeout%d); })",
                   t, m, timeout);
      }
    }
  }
  return 1;
}

/* Queue.new, and Queue.new(items): a Queue that starts with the elements
   of items, an Array (desugar_queue_new_items wrote the call of to_a), or
   nil for none */
void emit_queue_new(Compiler *c, int argc, const int *argv, Buf *b) {
  if (argc != 1) { buf_puts(b, "sp_Queue_new()"); return; }
  int ta = ++g_tmp, tq = ++g_tmp, ti = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = sp_poly_to_a_arr_as(", ta);
  emit_boxed(c, argv[0], b);
  buf_printf(b, ", \"to_a\", 1); SP_GC_ROOT(_t%d); sp_queue *_t%d = sp_Queue_new(); SP_GC_ROOT(_t%d); "
                "for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) "
                "sp_Queue_push(_t%d, sp_PolyArray_get(_t%d, _t%d)); _t%d; })",
             ta, tq, tq, ti, ti, ta, ti, tq, ta, ti, tq);
}

/* The value node of a Queue call's keyword hash written as `timeout: x`
   alone, or -1: a hash of another shape (another key, a second key, a `**`
   source) is read at run time (sp_queue_pop_kw, sp_queue_push_kw) */
static int queue_kw_timeout_only(Compiler *c, int kwh) {
  int n = 0;
  (void)nt_arr(c->nt, kwh, "elements", &n);
  return n == 1 ? struct_kwarg_value(c, kwh, "timeout") : -1;
}

/* fn(queue, [object,] has_non_block, non_block, keyword Hash) for a keyword
   hash of another shape: the receiver, the arguments and the Hash are held
   in source order (the Hash's values run in statements before the call) */
static int emit_queue_kw_call(Compiler *c, const char *fn, int recv, const int *argv, int pos_argc, int nobj, int kwh, Buf *b) {
  int tq = hold_operand_pre(c, recv, TY_QUEUE, 0, ++g_tmp, 1), ta[2] = { -1, -1 };
  for (int k = 0; k < pos_argc; k++) ta[k] = hold_operand_pre(c, argv[k], TY_POLY, 1, ++g_tmp, 1);
  int tk = hold_operand_pre(c, kwh, TY_POLY, 1, ++g_tmp, 1);
  buf_printf(b, "%s(_t%d, ", fn, tq);
  if (nobj) buf_printf(b, "_t%d, ", ta[0]);
  if (pos_argc > nobj) buf_printf(b, "1, _t%d, ", ta[nobj]); else buf_puts(b, "0, sp_box_nil(), ");
  buf_printf(b, "_t%d)", tk);
  return 1;
}

/* Queue#push / << / enq (value, non_block = false, timeout: nil). The
   row's arity counts the keyword hash; one or two positional arguments are
   taken. */
int emit_op_queue_push(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  int kwh = nt_argv_kwh(nt, argv, argc);
  int pos_argc = kwh >= 0 ? argc - 1 : argc;
  int timeout_arg = kwh >= 0 ? queue_kw_timeout_only(c, kwh) : -1;
  if (pos_argc >= 1 && pos_argc <= 2) {
    int timed = timeout_arg >= 0;
    if (kwh >= 0 && !timed) return emit_queue_kw_call(c, "sp_queue_push_kw", recv, argv, pos_argc, 1, kwh, b);
    int t = ++g_tmp;
    /* a timed push returns the queue, or nil when the wait times out: boxed
       where inference typed the call TY_POLY (an_queue_timeout_arg) */
    int boxed = timed && repr_as_ty(c, x->id) == TY_POLY;
    if (boxed) buf_puts(b, "sp_box_nullable_obj((void *)");
    buf_printf(b, "({ sp_queue *_t%d = ", t); emit_expr(c, recv, b);
    int v = ++g_tmp;
    buf_printf(b, "; sp_RbVal _v%d = ", v); emit_boxed(c, argv[0], b);
    if (!timed && pos_argc == 1) {
      buf_printf(b, "; sp_Queue_push(_t%d, _v%d); _t%d; })", t, v, t);
      return 1;
    }
    /* The non_block and timeout expressions below may allocate; the pushed
       value sits only in this C local until the runtime roots it. */
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_v%d)", v);
    int nb = -1;
    if (pos_argc == 2) {
      nb = ++g_tmp;
      buf_printf(b, "; sp_RbVal _nb%d = ", nb); emit_boxed(c, argv[1], b);
    }
    if (!timed) {
      if (nb < 0) buf_printf(b, "; sp_Queue_push(_t%d, _v%d); _t%d; })", t, v, t);
      else buf_printf(b, "; sp_Queue_push_options_check(_t%d, 1, 0); sp_poly_truthy(_nb%d) ? (sp_Queue_push_nb(_t%d, _v%d), _t%d) : (sp_Queue_push(_t%d, _v%d), _t%d); })",
                      t, nb, t, v, t, t, v, t);
      return 1;
    }
    int to = ++g_tmp;
    buf_printf(b, "; sp_RbVal _timeout%d = ", to); emit_boxed(c, timeout_arg, b);
    buf_puts(b, "; ");
    buf_printf(b, "sp_Queue_push_options_check(_t%d, %d, 1); ", t, nb >= 0);
    if (nb >= 0) buf_printf(b, "if (sp_poly_truthy(_nb%d) && sp_poly_truthy(_timeout%d)) sp_raise_cls(\"ArgumentError\", \"can't set a timeout if non_block is enabled\"); ", nb, to);
    buf_printf(b, "_timeout%d.tag == SP_TAG_NIL ? ", to);
    if (nb >= 0) buf_printf(b, "(sp_poly_truthy(_nb%d) ? (sp_Queue_push_nb(_t%d, _v%d), _t%d) : (sp_Queue_push(_t%d, _v%d), _t%d)) : ", nb, t, v, t, t, v, t);
    else buf_printf(b, "(sp_Queue_push(_t%d, _v%d), _t%d) : ", t, v, t);
    buf_printf(b, "(sp_Queue_push_timeout(_t%d, _v%d, sp_queue_timeout_f(_timeout%d)) ? _t%d : NULL); })",
               t, v, to, t);
    if (boxed) buf_puts(b, ", SP_BUILTIN_QUEUE)");
    return 1;
  }
  return 0;
}

/* Queue#pop / shift / deq (non_block = false, timeout: nil) */
int emit_op_queue_pop(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  int kwh = nt_argv_kwh(nt, argv, argc);
  int pos_argc = kwh >= 0 ? argc - 1 : argc;
  int timeout_arg = kwh >= 0 ? queue_kw_timeout_only(c, kwh) : -1;
  if (pos_argc <= 1) {
    int timed = timeout_arg >= 0;
    if (kwh >= 0 && !timed) return emit_queue_kw_call(c, "sp_queue_pop_kw", recv, argv, pos_argc, 0, kwh, b);
    if (!timed && pos_argc == 0) {
      buf_puts(b, "sp_Queue_pop("); emit_expr(c, recv, b); buf_puts(b, ")"); return 1;
    }
    /* Keep the literal non_block cases on their direct runtime arms. A
       false/nil literal means blocking; true means no_wait. */
    if (!timed && pos_argc == 1) {
      NodeKind ak = nt_kind(nt, argv[0]);
      if (ak == NK_FalseNode || ak == NK_NilNode) {
        int q = ++g_tmp;
        buf_printf(b, "({ sp_queue *_q%d = ", q); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Queue_pop(_q%d); })", q); return 1;
      }
      if (ak == NK_TrueNode) {
        int q = ++g_tmp;
        buf_printf(b, "({ sp_queue *_q%d = ", q); emit_expr(c, recv, b);
        buf_printf(b, "; sp_Queue_pop_nb(_q%d); })", q); return 1;
      }
    }
    int q = ++g_tmp;
    buf_printf(b, "({ sp_queue *_q%d = ", q); emit_expr(c, recv, b);
    int nb = -1;
    if (pos_argc == 1) {
      nb = ++g_tmp;
      buf_printf(b, "; sp_RbVal _nb%d = ", nb); emit_boxed(c, argv[0], b);
    }
    if (!timed) {
      if (nb < 0) buf_printf(b, "; sp_Queue_pop(_q%d); })", q);
      else buf_printf(b, "; sp_poly_truthy(_nb%d) ? sp_Queue_pop_nb(_q%d) : sp_Queue_pop(_q%d); })", nb, q, q);
      return 1;
    }
    int to = ++g_tmp;
    buf_printf(b, "; sp_RbVal _timeout%d = ", to); emit_boxed(c, timeout_arg, b);
    buf_puts(b, "; ");
    if (nb >= 0) buf_printf(b, "if (sp_poly_truthy(_nb%d) && sp_poly_truthy(_timeout%d)) sp_raise_cls(\"ArgumentError\", \"can't set a timeout if non_block is enabled\"); ", nb, to);
    buf_printf(b, "_timeout%d.tag == SP_TAG_NIL ? ", to);
    if (nb >= 0) buf_printf(b, "(sp_poly_truthy(_nb%d) ? sp_Queue_pop_nb(_q%d) : sp_Queue_pop(_q%d)) : ", nb, q, q);
    else buf_printf(b, "sp_Queue_pop(_q%d) : ", q);
    buf_printf(b, "sp_Queue_pop_timeout(_q%d, sp_queue_timeout_f(_timeout%d)); })", q, to);
    return 1;
  }
  return 0;
}

/* Queue's timed pop and push on a boxed receiver (an_queue_timeout_arg): a
   Thread's argument or a Fiber's resume value as the block takes it, or an
   element of a mixed Array. The receiver and the arguments are read once,
   in order, and the runtime asks whether it holds a Queue
   (sp_poly_queue_pop_timeout, sp_poly_queue_push_timeout). The boxed
   dispatch's other arms read the keyword Hash as Array#pop's count or as
   non_block. An Array's push takes the keywords as one more element, a
   Hash, as CRuby's does; its << takes one argument. A keyword Hash of
   another shape (`**h`, another key: an_queue_kw_hash) is read whole by
   the Queue (sp_poly_queue_pop_kw, sp_poly_queue_push_kw), and is the
   Hash an Array's push takes. */
int emit_poly_queue_timeout(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (recv < 0 || rt != TY_POLY) return 0;
  int to_arg = an_queue_timeout_arg(nt, id);
  int kwh = to_arg < 0 ? an_queue_kw_hash(nt, id) : -1;
  if ((to_arg < 0 && kwh < 0) || cplan_boxed_own_arm(c, name, argc)) return 0;
  int push = !is_pop_shift(name) && !sp_streq(name, "deq");
  int pos = argc - 1, has_nb = pos == (push ? 2 : 1);
  int tr = ++g_tmp, tx = push ? ++g_tmp : -1, tn = has_nb ? ++g_tmp : -1, tt = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tr, " ", b);
  if (push) {
    emit_root_boxed_node(c, argv[0], tx, " ", b);
  }
  if (has_nb) {
    emit_root_boxed_node(c, argv[pos - 1], tn, " ", b);
  }
  emit_root_boxed_node(c, kwh >= 0 ? kwh : to_arg, tt, " ", b);
  char nbv[32];
  if (has_nb) snprintf(nbv, sizeof nbv, "_t%d", tn); else snprintf(nbv, sizeof nbv, "sp_box_nil()");
  Buf qv; memset(&qv, 0, sizeof qv);
  const char *kfx = kwh >= 0 ? "kw" : "timeout";
  if (!push)
    buf_printf(&qv, "sp_poly_queue_pop_%s(_t%d, \"%s\", %d, %s, _t%d)", kfx, tr, name, has_nb, nbv, tt);
  else if (!sp_streq(name, "push"))
    buf_printf(&qv, "sp_poly_queue_push_%s(_t%d, \"%s\", _t%d, %d, %s, _t%d)", kfx, tr, name, tx, has_nb, nbv, tt);
  else if (kwh >= 0) {
    /* (an Array's push takes the keyword Hash as one more element) */
    int tv = ++g_tmp;
    buf_printf(&qv, "({ sp_RbVal _t%d; if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) {"
                    " sp_poly_shl(_t%d, _t%d);", tv, tr, tr, tr, tx);
    if (has_nb) buf_printf(&qv, " sp_poly_shl(_t%d, _t%d);", tr, tn);
    buf_printf(&qv, " sp_poly_shl(_t%d, _t%d); _t%d = _t%d; }"
                    " else _t%d = sp_poly_queue_push_kw(_t%d, \"push\", _t%d, %d, %s, _t%d); _t%d; })",
               tr, tt, tv, tr, tv, tr, tx, has_nb, nbv, tt, tv);
  }
  else {
    int tv = ++g_tmp, th = ++g_tmp;
    buf_printf(&qv, "({ sp_RbVal _t%d; if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) {"
                    " sp_poly_shl(_t%d, _t%d);", tv, tr, tr, tr, tx);
    if (has_nb) buf_printf(&qv, " sp_poly_shl(_t%d, _t%d);", tr, tn);
    buf_printf(&qv, " sp_SymPolyHash *_t%d = sp_SymPolyHash_new(); SP_GC_ROOT(_t%d);"
                    " sp_SymPolyHash_set(_t%d, (sp_sym)%d, _t%d);"
                    " sp_poly_shl(_t%d, sp_box_obj(_t%d, SP_BUILTIN_SYM_POLY_HASH)); _t%d = _t%d; }"
                    " else _t%d = sp_poly_queue_push_timeout(_t%d, \"push\", _t%d, %d, %s, _t%d); _t%d; })",
               th, th, th, comp_sym_intern(c, "timeout"), tt,
               tr, th, tv, tr, tv, tr, tx, has_nb, nbv, tt, tv);
  }
  Repr wr = repr_of(c, id);
  if (wr.kind == RK_BOXED) buf_puts(b, qv.p);
  else emit_unbox_text(c, wr.as_ty, qv.p, b);
  buf_puts(b, "; })");
  free(qv.p);
  return 1;
}

/* fn(recv, values, count) for Fiber#resume / #transfer on a typed fiber.
   A receiver that may be a fresh one (`Fiber.new { }.resume(1, 2)`,
   operand_may_allocate) is rooted in a temp first, as the poly arm roots
   its own: the values are packed after it is made, which allocates, and a
   collection there freed the fiber the call then resumed. A local's or an
   ivar's fiber is held already. */
static void emit_fiber_pass_rooted(Compiler *c, const char *fn, int recv, int argc, const int *argv, Buf *b) {
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  if (!operand_may_allocate(c, recv)) emit_fiber_pass_call(c, fn, rb.p ? rb.p : "NULL", argc, argv, b);
  else {
    int tf = ++g_tmp;
    char ft[32]; snprintf(ft, sizeof ft, "_t%d", tf);
    buf_puts(b, "({ "); emit_root_ptr(b, "sp_Fiber", tf, rb.p, " ");
    emit_fiber_pass_call(c, fn, ft, argc, argv, b);
    buf_puts(b, "; })");
  }
  free(rb.p);
}

int emit_op_fiber_resume(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  emit_fiber_pass_rooted(c, "sp_Fiber_resume_n", x->recv, argc, argv, b);
  return 1;
}

int emit_op_fiber_transfer(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  emit_fiber_pass_rooted(c, "sp_Fiber_transfer_n", x->recv, argc, argv, b);
  return 1;
}

int emit_op_fiber_raise(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  Buf rb; memset(&rb, 0, sizeof rb); emit_expr(c, recv, &rb);
  emit_concurrency_raise(c, rb.p ? rb.p : "NULL", argc, argv, "sp_Fiber", 'f', "sp_Fiber_raise", b);
  free(rb.p);
  return 1;
}

/* Mutex/Monitor#synchronize { block }: the block run inline */
int emit_call_synchronize_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  /* Mutex/Monitor#synchronize { block }: run block inline (single-threaded) */
  if (sp_streq(name, "synchronize") && nt_ref(nt, id, "block") >= 0) {
    int blk = nt_ref(nt, id, "block");
    int bdy = nt_ref(nt, blk, "body");
    int bbn = 0; const int *bbb = bdy >= 0 ? nt_arr(nt, bdy, "body", &bbn) : NULL;
    Repr rr = repr_of(c, id);
    TyKind res = rr.as_ty;
    int scalar = is_scalar_ret(res) && !ty_is_nil_void_or_unknown(res);
    int rv = ++g_tmp;
    /* A real Mutex#synchronize takes the lock around the block and releases it
       with ensure semantics: the unlock runs on normal completion, on an
       exception in the block (then re-raised), and on a non-local unwind passing
       through it (proc-return / throw, then resumed). A receiver of any other
       static type keeps the inline no-op behaviour. (A bare `return` -- a C return out of the
       inlined body -- is not yet covered; it would need deferred-return plumbing
       like begin..ensure.) */
    /* Full ensure semantics for a Mutex receiver: the unlock runs on normal
       completion, on a `return` out of the block (deferred via the begin..ensure
       g_ensure_stack mechanism), on an exception (then re-raised), and on a
       non-local unwind passing through (proc-return / throw, then resumed). The
       eid names the deferred-return/exception slots that emit_return targets. */
    /* A poly receiver (`LOCKS[i].synchronize { }`, a Mutex read out of a
       container) takes the same lock/ensure shape through a runtime check of
       the boxed value: the inline no-op left the critical section unlocked
       whenever the static type could not see the Mutex (campfire's fragment
       cache shards, a hash corrupted under concurrent writes). The check
       raises CRuby's NoMethodError for a value that is not a Mutex. */
    Repr rtyr = repr_of(c, recv >= 0 ? recv : -1);
    TyKind rty = recv >= 0 ? rtyr.as_ty : TY_UNKNOWN;
    int is_mx = recv >= 0 && (rty == TY_MUTEX || rty == TY_POLY) && g_cg.fn.ensure_depth < MAX_ENSURE_DEPTH;
    int mtmp = 0, eid = 0, has_retval = 0;
    buf_puts(b, "({ ");
    /* result temp is declared before the setjmp so it survives the block scope;
       the body assigns into it. */
    /* (the block's tail can be nil: the result is its oint, node_is_oint) */
    int sync_ro = scalar && oint_kind(res) && repr_opt_producer(c, id);
    if (sync_ro) { emit_res_ctype(c, res, 1, b); buf_printf(b, " _t%d = %s; ", rv, oint_nil(res)); }
    else if (scalar) { emit_ctype(c, res, b); buf_printf(b, " _t%d = %s; ", rv, default_value_from_compiler(c, res)); }
    if (is_mx) {
      mtmp = ++g_tmp; eid = ++g_tmp;
      has_retval = ensure_region_has_retval();
      buf_printf(b, "sp_mutex *_t%d = ", mtmp);
      if (rtyr.kind == RK_BOXED) { buf_puts(b, "sp_poly_mutex_recv("); emit_boxed(c, recv, b); buf_puts(b, ")"); }
      else emit_expr(c, recv, b);
      buf_puts(b, "; ");
      /* a Mutex nothing else names (`Mutex.new.synchronize { }`, one out of
         a call) is held by this temp alone: the body and the exception it
         raises allocate */
      { NodeKind rk = nt_kind(c->nt, recv);
        if (!nt_is_lvar_or_ivar_read_kind(rk) &&
            rk != NK_ConstantReadNode && rk != NK_ConstantPathNode && rk != NK_GlobalVariableReadNode &&
            rk != NK_ClassVariableReadNode)
          buf_printf(b, "SP_GC_ROOT(_t%d); ", mtmp); }
      /* a handler stack that is full raises before the lock, as the runtime's
         synchronize does: a raise after it would leave the mutex held */
      buf_printf(b, "sp_exc_check_room(); sp_Mutex_lock(_t%d); ", mtmp);
      buf_printf(b, "int _retf%d = 0; int _excf%d = 0; const char *_excmsg%d = NULL, *_exccls%d = NULL; ",
                 eid, eid, eid, eid);
      /* the fields a begin..ensure nested in the block hands its deferred
         `next`, `break` and exception object to, as an ordinary ensure frame
         declares them (codegen_stmt.c): without them the nested ensure's
         epilogue named fields this frame did not have (#7342) */
      buf_printf(b, "int _nxtf%d = 0; (void)_nxtf%d; void *_excobj%d = NULL; ", eid, eid, eid);
      emit_redo_region_open(b, eid, 0);
      if (g_cg.loop.c_depth > 0) buf_printf(b, "int _brkf%d = 0; (void)_brkf%d; ", eid, eid);
      if (has_retval) {
        /* a number slot holding its nil beside the value is the oint */
        if (oint_kind(g_cg.fn.ret_type) && g_cg.fn.ret_oint) buf_printf(b, "%s _retv%d = %s; ", oint_ctype(g_cg.fn.ret_type), eid, oint_nil(g_cg.fn.ret_type));
        else { emit_repr_ctype(c, repr_rendered(c, g_cg.fn.ret_type, g_cg.fn.ret_handle), b); buf_printf(b, " _retv%d = %s; ", eid, default_value_from_compiler(c, g_cg.fn.ret_type)); }
      }
      g_eh.ensure[g_cg.fn.ensure_depth++] = (EnsureCtx){ .lid = eid, .has_retval = has_retval, .exc_base = g_cg.fn.exc_frame_depth,
                                                      .retv_ty = g_cg.fn.ret_type, .retv_h = g_cg.fn.ret_handle, .rescue_base = g_cg.fn.rescue_save_depth,
                                                      .retv_o = g_cg.fn.ret_oint, .pr_track = 1, .pr_label = g_cg.fn.method_pr_label };
      buf_puts(b, "sp_exc_check_depth(); sp_exc_rootmark[sp_exc_top] = sp_gc_nroots; ");
      buf_puts(b, "sp_exc_msg[sp_exc_top] = 0; sp_exc_obj[sp_exc_top] = 0; sp_exc_top++; if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) { ");
      g_cg.fn.exc_frame_depth++;
    }
    /* (any other receiver is still evaluated: `Monitor.new` with monitor not required raises NameError there; and
       a builtin value has no synchronize, NoMethodError before the block) */
    else if (recv >= 0) {
      int novalue = rty == TY_INT || rty == TY_FLOAT || rty == TY_STRING || rty == TY_SYMBOL || rty == TY_NIL ||
                    rty == TY_BOOL || rty == TY_RANGE || ty_is_array(rty) || ty_is_hash(rty);
      Buf rb = {0};
      CgPre sv_pre = cg_pre_enter(b, 0);
      if (novalue) emit_nomethod_raise(c, recv, 0, NULL, "synchronize", "0", NULL, &rb);
      else if (!nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)) && nt_kind(nt, recv) != NK_SelfNode) emit_expr_for_effect(c, recv, &rb);
      cg_pre_leave(sv_pre);
      if (rb.p && rb.p[0]) buf_printf(b, "(void)(%s); ", rb.p);
      free(rb.p);
    }
    /* A `next` in the block answers synchronize's value and leaves the
       block, not the loop around it: the body runs in the do{}while(0) a
       collecting block's does, its value into the result temp (#8205).
       A body with a break of its own keeps the plain shape, whose break
       is the enclosing loop's. */
    int via_next = vp_first_jump(c->nt, bdy, VJ_NEXT) >= 0 && vp_first_jump(c->nt, bdy, VJ_BREAK) < 0;
    if (via_next) {
      char dest[32];
      int dv = rv;
      if (!scalar) { dv = ++g_tmp; buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); (void)_t%d; ", dv, dv); }
      snprintf(dest, sizeof dest, "_t%d", dv);
      CgPre sv_pre = cg_pre_enter(b, 0);
      emit_block_value_into(c, blk, dest, !scalar || rr.kind == RK_BOXED, BV_DEST_DEFAULT, 0);
      cg_pre_leave(sv_pre);
    }
    if (!via_next) emit_block_lead(c, bdy, bbn - 1, b, 0);
    if (bbn > 0 && !via_next) {
      Repr ltyr = repr_of(c, bbb[bbn-1]);
      TyKind lty = ltyr.as_ty;
      NodeKind lnk = nt_kind(nt, bbb[bbn - 1]);
      int nil_lit = (lty == TY_NIL && lnk == NK_NilNode);
      int can_expr = (!ty_is_unknown_or_void(lty) && (lty != TY_NIL || nil_lit));
      if (scalar && can_expr) {
        /* The tail is emitted as an EXPRESSION, and an expression's
           statement-shaped setup goes to g_pre -- which at this point is the
           buffer for the whole `lock.synchronize { ... }` line, i.e. OUTSIDE
           the lock. `h[k] += 1` puts its read-modify-write there and leaves
           only the read inside, so concurrent increments lost updates while
           the same thing written as two statements did not (#3387). Catch the
           prelude in a local buffer and flush it inside the critical section,
           where it belongs. */
        Buf tpre = {0}, tval = {0};
        CgPre sv_pre = cg_pre_enter(&tpre, 0);
        if (rr.kind == RK_BOXED && ltyr.kind != RK_BOXED) emit_boxed(c, bbb[bbn-1], &tval);
        else if (sync_ro) emit_oint_expr(c, bbb[bbn-1], res, &tval);
        else if (ltyr.kind == RK_BOXED && rr.kind != RK_BOXED) {
          /* (the reverse: a boxed tail whose call answers a scalar is
             unboxed, checked, into the result's type) */
          Buf bv = {0};
          emit_expr(c, bbb[bbn-1], &bv);
          emit_unbox_text(c, res, bv.p ? bv.p : "sp_box_nil()", &tval);
          free(bv.p);
        }
        else emit_expr(c, bbb[bbn-1], &tval);
        cg_pre_leave(sv_pre);
        buf_drain_to(&tpre, b);
        buf_printf(b, "_t%d = ", rv);
        buf_puts(b, tval.p ? tval.p : "0");
        buf_puts(b, "; ");
        free(tval.p);
      }
      else {
        emit_stmt(c, bbb[bbn-1], b, 0);  /* scalar default already set at rv decl */
      }
    }
    if (is_mx) {
      EnsureCtx region = g_eh.ensure[--g_cg.fn.ensure_depth];
      g_cg.fn.exc_frame_depth--;
      buf_printf(b, "sp_exc_top--; }\nelse { sp_exc_top--; sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; if (sp_unwind_kind == SP_UNWIND_NONE) { _excf%d = 1; _excmsg%d = sp_exc_msg[sp_exc_top]; _exccls%d = sp_exc_cls[sp_exc_top]; _excobj%d = sp_exc_caught_obj(); } } ",
                 eid, eid, eid, eid);
      buf_printf(b, "_ensure%d: ; sp_Mutex_unlock(_t%d); ", eid, mtmp);
      buf_puts(b, "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume(); ");
      emit_redo_region_close(b, &region, 0);
      /* a deferred `next` or `break` a nested ensure handed up, passed on the
         way an ordinary ensure frame passes its own (codegen_stmt.c) */
      if (g_cg.fn.ensure_depth > g_cg.loop.ensure_base) {
        EnsureCtx *o2 = &g_eh.ensure[g_cg.fn.ensure_depth - 1];
        int fp2 = g_cg.fn.exc_frame_depth - o2->exc_base;
        buf_printf(b, "if (_nxtf%d) { _nxtf%d = 1; ", eid, o2->lid);
        if (fp2 > 0) buf_printf(b, "sp_exc_top -= %d; ", fp2);
        emit_rescue_pops_to(b, o2->rescue_base);
        buf_printf(b, "goto _ensure%d; } ", o2->lid);
      }
      else if (g_cg.loop.c_depth > 0) { buf_printf(b, "if (_nxtf%d) { ", eid); emit_loop_unwind(b); buf_puts(b, "continue; } "); }
      if (g_cg.loop.c_depth > 0 && g_cg.fn.ensure_depth > g_cg.loop.ensure_base) {
        EnsureCtx *o3 = &g_eh.ensure[g_cg.fn.ensure_depth - 1];
        int fp3 = g_cg.fn.exc_frame_depth - o3->exc_base;
        buf_printf(b, "if (_brkf%d) { _brkf%d = _brkf%d; ", eid, o3->lid, eid);
        if (fp3 > 0) buf_printf(b, "sp_exc_top -= %d; ", fp3);
        buf_printf(b, "goto _ensure%d; } ", o3->lid);
      }
      else if (g_cg.loop.c_depth > 0) {
        int fpl = g_cg.fn.exc_frame_depth - g_cg.loop.exc_base;
        buf_printf(b, "if (_brkf%d) { ", eid);
        if (fpl > 0) buf_printf(b, "sp_exc_top -= %d; ", fpl);
        buf_printf(b, "sp_rescue_sp -= _brkf%d - 1; break; } ", eid);
      }
      /* the deferred return, as a begin..ensure hands it on (codegen_stmt.c): to an
         enclosing ensure of the method, else out through the method's exit, which
         for a yielding method spliced at its call is the splice's, not the caller's */
      emit_ensure_return(c, &region, eid, has_retval, b, 0);
      if (g_cg.fn.ensure_depth > 0) {
        /* nested inside another begin..ensure / synchronize: hand the unhandled
           exception to the enclosing ensure. */
        EnsureCtx *outer = &g_eh.ensure[g_cg.fn.ensure_depth - 1];
        /* An intervening rescue owns the exception after the unlock, as
           in the begin..ensure epilogue. Its still-live frame distinguishes
           it from a direct handoff to the enclosing ensure. */
        if (g_cg.fn.exc_frame_depth > outer->exc_base + 1 || outer->catches)
          buf_printf(b, "if (_excf%d) { sp_pending_exc_obj = _excobj%d; sp_reraise_continues = 1; sp_raise_cls(_exccls%d, _excmsg%d); } ",
                     eid, eid, eid, eid);
        else
          buf_printf(b, "if (_excf%d) { _excf%d = 1; _excmsg%d = _excmsg%d; _exccls%d = _exccls%d; _excobj%d = _excobj%d; sp_exc_top--; goto _ensure%d; } ",
                     eid, outer->lid, outer->lid, eid, outer->lid, eid, outer->lid, eid, outer->lid);
      }
      else {
        buf_printf(b, "if (_excf%d) { sp_pending_exc_obj = _excobj%d; sp_reraise_continues = 1; sp_raise_cls(_exccls%d, _excmsg%d); } ", eid, eid, eid, eid);
      }
    }
    if (scalar) buf_printf(b, "_t%d; })", rv);
    else buf_puts(b, "0; })");
    return 1;
  }
  return 0;
}

/* the concurrency handles (Fiber, Thread, Queue, Mutex, ConditionVariable): their builtin-op rows (builtin_ops.c) */
int emit_call_handle_op_arms(Compiler *c, int id, Buf *b, const char *name, int recv) {
  /* the concurrency handles: builtin-op rows (builtin_ops.c). nil? and
     itself sat above the Proc arms, which no handle reaches. */
  if (recv >= 0) {
    TyKind hrt = repr_as_ty(c, recv);
    if ((hrt == TY_FIBER || hrt == TY_THREAD || hrt == TY_QUEUE || hrt == TY_MUTEX ||
         hrt == TY_CONDVAR) && emit_builtin_op(c, id, recv, hrt, name, b)) return 1;
  }
  return 0;
}
