/* codegen_call_array.c -- the builtin-op emitters of the Array family
   (BOP_ANY_ARRAY) that are more than one C text with its placeholders: an
   arm whose typed-array and poly-array forms differ in more than the
   variant's name ($A), or that builds its C in steps. The rest are
   templates in builtin_ops.c. emit_array_call looks the rows up after the
   arms every variant shares, so only an Int, Float, Str or poly array
   reaches these. Each answers 1 when it emitted the call, 0 (having
   emitted nothing) to leave it to the chain after the lookup. */

#include "codegen_internal.h"
#include "implicit_calls.h"
#include "repr.h"
#include "holder.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "order_plan.h"
#include "codegen_call_arms.h"

/* ---- nil out of band: an emitter whose C result is an sp_oint / sp_ofloat
   leaves it bare when the node is one (node_is_oint: the dispatcher's
   consumer takes the oint) and otherwise reads it as the plain scalar through
   sp_oint_arg (TypeError for nil) -- the same wrap the dispatcher applies to an
   oint producer, applied here because this emitter decides the form. */

typedef enum { QK_ALL, QK_ANY, QK_NONE, QK_ONE } QuantKind;
typedef struct {
  const char *method;
  QuantKind kind;
  const char *cmp_op;
  int str_limit;
} QuantArm;

static const QuantArm *quant_arm_find(const char *s) {
  static const QuantArm k_quant_arms[] = {
    { "all?",  QK_ALL,  ">= 0", 0 },
    { "any?",  QK_ANY,  "> 0",  1 },
    { "none?", QK_NONE, "== 0", 1 },
    { "one?",  QK_ONE,  "== 1", 2 },
  };
  if (!s) return NULL;
  for (size_t i = 0; i < sizeof k_quant_arms / sizeof k_quant_arms[0]; i++)
    if (sp_streq(s, k_quant_arms[i].method)) return &k_quant_arms[i];
  return NULL;
}

/* A keyword buffer is an operand, then the destination and the answer.
   Keep a carried handle; value slots take the packed bytes back. */
int emit_op_array_pack_buffer(Compiler *c, const BopCtx *x, Buf *b) {
  int argc, en = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (nt_kind(c->nt, argv[1]) != NK_KeywordHashNode) return 0;
  int ob = struct_kwarg_value(c, argv[1], "buffer");
  const int *el = nt_arr(c->nt, argv[1], "elements", &en);
  if (x->rt == TY_POLY && cplan_boxed_own_arm(c, x->name, argc)) return 0;
  buf_puts(b, "({ ");
  int ta = hold_operand(c, x->recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  int tf = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
  int tb = ++g_tmp, tr = ++g_tmp;
  int kh = -1, kwmark = g_argov.n;
  if (ob < 0 || en != 1) {
    kh = ++g_tmp;
    if (en == 1 && nt_kind(c->nt, el[0]) == NK_AssocSplatNode) {
      int src = nt_ref(c->nt, el[0], "value");
      kh = hold_operand(c, src, TY_POLY, 1, kh, 1, " ", b);
      char hash[32]; snprintf(hash, sizeof hash, "_t%d", kh);
      Buf *save = g_pre; g_pre = b;
      emit_kw_splat_conv_temp(c, hash);
      g_pre = save;
    }
    else {
      emit_args_in_source_order(c, &argv[1], 1, b);
      int th = ++g_tmp;
      emit_poly_kw_all(c, argv[1], th, 1, 1, b);
      emit_root_rbvalf(b, kh, " ", "sp_box_obj(_t%d, SP_BUILTIN_POLY_POLY_HASH)", th);
    }
    buf_printf(b, "sp_poly_ary_chk(_t%d, \"pack\", 0); sp_kwargs_verify(_t%d, (const char *const[]){\"buffer\", NULL}, (const char *const[]){NULL}, (const char *const[]){NULL}, 1); ", ta, kh);
    int sym = comp_sym_intern(c, "buffer");
    emit_root_rbvalf(b, tb, " ", "sp_poly_nil_p(_t%d) || !sp_poly_has_key(_t%d, sp_box_sym((sp_sym)%d)) ? sp_box_nil() : sp_poly_get_sym(_t%d, (sp_sym)%d)", kh, kh, sym, kh, sym);
  }
  Buf ref; memset(&ref, 0, sizeof ref);
  HolderRef h;
  int source = nt_paren_single(c->nt, ob), slot = kh < 0 && holder_of_node(c, source, &h);
  int handle = kh < 0 && strbuf_slot_text(c, slot ? source : ob, &ref);
  slot = !handle && slot && holder_slot_buf(c, &h, &ref);
  if (handle)
    emit_root_rbvalf(b, tb, " ", "sp_box_nullable_obj(%s, SP_BUILTIN_STRBUF)", ref.p);
  else if (kh < 0) tb = hold_operand(c, ob, TY_POLY, 1, tb, 1, " ", b);
  buf_printf(b, "sp_RbVal _t%d = sp_poly_pack_buffer(_t%d, _t%d, _t%d); ", tr, ta, tf, tb);
  view_unbind(kwmark);
  if (slot && (h.r.kind == RK_BOXED || h.r.as_ty == TY_STRING)) {
    char val[32]; snprintf(val, sizeof val, "_t%d", tr);
    buf_printf(b, "if (!sp_poly_nil_p(_t%d)) %s = ", tb, ref.p);
    emit_unbox_repr(c, h.r, val, b);
    buf_puts(b, "; ");
  }
  free(ref.p);
  buf_printf(b, "_t%d; })", tr);
  return 1;
}

/* Array.new's poly fill keeps an existing shared slot's handle. Static
   reads retain String dispatch even when their storage is the handle. */
int array_fill_boxes_handle(Compiler *c, int id, int fill) {
  if (repr_as_ty(c, id) != TY_POLY_ARRAY) return 0;
  return repr_is_strbuf(repr_of(c, fill));
}

/* The element bsearch / bsearch_index hands its block, into the parameter
   `bp` (renamed): a slot that holds its nil (RK_OPT, a number array
   whose elements can be nil) takes the element with it, where a plain read
   wrote an sp_int into the sp_oint (#9204). */
static void emit_bsearch_param(Compiler *c, int recv, int block, const char *bp, const char *k, TyKind rt,
                               int trecv, int tmid, int live) {
  Scope *bsc = comp_scope_of(c, block);
  LocalVar *lv = bsc ? scope_local(bsc, block_param_name(c, block, 0)) : NULL;
  Repr slot = repr_of_slot(c, lv);
  TyKind et = ty_array_elem(rt);
  emit_indent(g_pre, g_indent + 1);
  if (live) {
    if (slot.kind == RK_OPT)
      buf_printf(g_pre, "lv_%s = %s(sp_poly_arr_get(_t%d, _t%d));\n", bp, oint_unbox(slot.as_ty), trecv, tmid);
    else {
      /* (a slot of the element's own type, a String's where the Array holds Strings here: the element unboxed) */
      char src[96];
      Buf u = {0};
      snprintf(src, sizeof src, "sp_poly_arr_get(_t%d, _t%d)", trecv, tmid);
      emit_unbox_repr(c, slot, src, &u);
      buf_printf(g_pre, "lv_%s = %s;\n", bp, u.p ? u.p : src);
      free(u.p);
    }
    return;
  }
  /* (a boxed slot, the block's parameter one a send by a run-time name shares among its arms: the element boxed) */
  if (slot.kind == RK_BOXED && rt != TY_POLY_ARRAY) {
    char an[24], ix[24];
    Buf eb = {0};
    snprintf(an, sizeof an, "_t%d", trecv); snprintf(ix, sizeof ix, "_t%d", tmid);
    emit_elem_boxed_text(c, recv, rt, an, ix, &eb);
    buf_printf(g_pre, "lv_%s = %s;\n", bp, eb.p ? eb.p : "sp_box_nil()");
    free(eb.p);
    return;
  }
  if (slot.kind == RK_OPT) {
    if (rt == TY_POLY_ARRAY)
      buf_printf(g_pre, "lv_%s = %s(sp_PolyArray_get(_t%d, _t%d));\n", bp, oint_unbox(slot.as_ty), trecv, tmid);
    else if (oint_kind(et))
      buf_printf(g_pre, "lv_%s = sp_%sArray_oget(_t%d, _t%d);\n", bp, k, trecv, tmid);
    else buf_printf(g_pre, "lv_%s = %s(sp_%sArray_get(_t%d, _t%d));\n", bp, oint_of(slot.as_ty), k, trecv, tmid);
    return;
  }
  if (et == TY_STRING) {
    int dh = slot.handle;
    buf_printf(g_pre, "lv_%s = %ssp_StrArray_get_e(_t%d, _t%d)%s;\n", bp, str_handle_face_open(dh), trecv, tmid, str_handle_face_close(dh));
  }
  else buf_printf(g_pre, "lv_%s = sp_%sArray_get(_t%d, _t%d);\n", bp, k, trecv, tmid);
}

/* Both searches choose an index. Read the element only after the last
   probe: the block can replace an earlier candidate while searching left. */
int emit_op_array_bsearch(Compiler *c, const BopCtx *x, Buf *b) {
  int id = x->id, recv = x->recv;
  TyKind rt = x->rt;
  if (x->op->block == BF_NONE) {
    buf_puts(b, "sp_poly_bsearch_enum(");
    emit_boxed(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  const char *k = repr_array_cname(rt);
  if (!k) return 0;
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, id, "block");
  int body = nt_ref(nt, block, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (!bn) return 0;

  const char *bp = block_param_name(c, block, 0);
  if (bp) bp = rename_local(bp);
  int live = rt == TY_POLY_ARRAY && g_face_live.recv == recv && g_face_live.box;
  int trecv = live ? g_face_live.box : ++g_tmp;
  int lo = ++g_tmp, hi = ++g_tmp, mid = ++g_tmp, sat = ++g_tmp;
  if (!live) {
    Buf rb = expr_buf(c, recv);
    emit_indent(g_pre, g_indent); emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = %s; ", trecv, rb.p ? rb.p : "NULL"); free(rb.p);
    emit_gc_root_tmp(c, rt, trecv, g_pre); buf_puts(g_pre, "\n");
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = 0, _t%d = ", lo, hi);
  if (live) buf_printf(g_pre, "sp_poly_arr_len(_t%d)", trecv);
  else buf_printf(g_pre, "sp_%sArray_length(_t%d)", k, trecv);
  buf_printf(g_pre, "; sp_bool _t%d = FALSE;\n", sat);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "while (_t%d < _t%d) {\n", lo, hi);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_int _t%d = _t%d + (_t%d - _t%d) / 2;\n", mid, lo, hi, lo);
  if (bp) emit_bsearch_param(c, recv, block, bp, k, rt, trecv, mid, live);
  else if (block_rest_name(c, block) && *block_rest_name(c, block)) {
    /* (a rest, `|*v|`, takes the probed element as the one value: bound to nothing, its reads were nil) */
    Buf eb = {0};
    char an[24], ix[24]; snprintf(an, sizeof an, "_t%d", trecv); snprintf(ix, sizeof ix, "_t%d", mid);
    if (live) buf_printf(&eb, "sp_poly_arr_get(%s, %s)", an, ix);
    else emit_elem_boxed_text(c, recv, rt, an, ix, &eb);
    Buf vals = {0};
    buf_printf(&vals, "sp_yielded_args(0, %s)", eb.p ? eb.p : "sp_box_nil()");
    emit_boxed_step_binds(c, block, vals.p, g_pre, g_indent + 1, 0);
    free(eb.p); free(vals.p);
  }

  /* A next can supply a different kind than the tail. Keep such answers
     and nullable numbers boxed for the Enumerator's Ruby comparison rules. */
  Repr tail = repr_of(c, bb[bn - 1]);
  int scalar = tail.kind == RK_SCALAR &&
               (tail.as_ty == TY_INT || tail.as_ty == TY_BOOL || tail.as_ty == TY_FLOAT);
  int boxed = !scalar || iter_step_needs_frame(c, block);
  IterStep st;
  emit_iter_step_open(c, block, boxed, g_indent + 1, &st);
  Buf cb = {0};
  int sv = g_indent++;
  TyKind t = emit_iter_step_tail(c, &st, &cb);
  g_indent = sv;
  emit_indent(g_pre, g_indent + 1);
  if (t == TY_BOOL) {
    buf_printf(g_pre, "if (%s) { _t%d = TRUE; _t%d = _t%d; }\n",
               cb.p, sat, hi, mid);
    emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "else _t%d = _t%d + 1;\n", lo, mid);
  }
  else if (t == TY_INT || t == TY_FLOAT) {
    int cmp = ++g_tmp;
    buf_printf(g_pre, "%s _t%d = %s;\n", t == TY_INT ? "sp_int" : "sp_float", cmp, cb.p);
    if (t == TY_FLOAT) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (isnan(_t%d)) sp_raise_cls(\"ArgumentError\", SPL(\"comparison of Float with 0 failed\"));\n", cmp);
    }
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d == 0) { _t%d = _t%d; _t%d = TRUE; break; }\n", cmp, lo, mid, sat);
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "if (_t%d < 0) _t%d = _t%d; else _t%d = _t%d + 1;\n", cmp, hi, mid, lo, mid);
  }
  else {
    buf_printf(g_pre, "if (sp_enum_bsearch_narrow(&_t%d, &_t%d, _t%d, %s, &_t%d))"
                      " { _t%d = _t%d; _t%d = TRUE; break; }\n", lo, hi, mid, cb.p, sat, lo, mid, sat);
  }
  free(cb.p);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");

  TyKind et = bop_native_result(x->op, rt);
  int result = ++g_tmp;
  emit_indent(g_pre, g_indent);
  if (oint_kind(et)) buf_puts(g_pre, oint_ctype(et));
  else emit_ctype(c, et, g_pre);
  buf_printf(g_pre, " _t%d = _t%d ? ", result, sat);
  if (x->op->result == TY_INT) buf_printf(g_pre, "sp_oint_of(_t%d)", lo);
  else if (live) buf_printf(g_pre, "sp_poly_arr_get(_t%d, _t%d)", trecv, lo);
  else if (oint_kind(et)) buf_printf(g_pre, "sp_%sArray_oget(_t%d, _t%d)", k, trecv, lo);
  else buf_printf(g_pre, "sp_%sArray_get(_t%d, _t%d)", k, trecv, lo);
  buf_printf(g_pre, " : %s;", oint_kind(et) ? oint_nil(et) : et == TY_POLY ? "sp_box_nil()" : "NULL");
  if (needs_root(et)) { buf_puts(g_pre, " "); emit_gc_root_tmp(c, et, result, g_pre); }
  buf_puts(g_pre, "\n");
  if (oint_kind(et)) oint_open(c, id, et, b);
  buf_printf(b, "_t%d", result);
  if (oint_kind(et)) oint_close(c, id, b);
  return 1;
}

/* shift(n) / pop(n): the removed subarray, via the slice! splice (pop takes
   the tail, shift the head; n clamps to the length). A frozen receiver
   raises before the count converts or is found negative, as in CRuby. */
int emit_op_array_shift_n(Compiler *c, const BopCtx *x, Buf *b) {
  static const CallArmRow k_shift_arms[] = {
    { "pop",   1, 1, 1, NULL, 0 },
    { "shift", 0, 1, 1, NULL, 0 },
  };
  int recv = x->recv, argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_shift_arms, x->name, argc);
  if (!arm) return 0;
  int is_pop = arm->op;
  if (x->rt == TY_POLY_ARRAY) {
    int t = ++g_tmp, tn2 = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
    buf_printf(b, "sp_int _t%d = ", tn2);
    emit_index_after_frozen(c, argv[0], t, x->rt, 1, b);
    buf_printf(b, "; if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\");", tn2);
    buf_printf(b, " if (_t%d > _t%d->len) _t%d = _t%d->len;", tn2, t, tn2, t);
    if (is_pop)
      buf_printf(b, " sp_PolyArray_slice_bang(_t%d, _t%d->len - _t%d, _t%d); })", t, t, tn2, tn2);
    else
      buf_printf(b, " sp_PolyArray_slice_bang(_t%d, 0, _t%d); })", t, tn2);
    return 1;
  }
  const char *k = array_kind(x->rt);
  int t = ++g_tmp, tn2 = ++g_tmp;
  /* rooted across the count, as the poly arm roots its receiver */
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_recv_rooted(c, recv, t, x->rt, b);
  buf_printf(b, "sp_int _t%d = ", tn2); emit_index_after_frozen(c, argv[0], t, x->rt, 1, b);
  buf_printf(b, "; if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\");", tn2);
  buf_printf(b, " if (_t%d > _t%d->len) _t%d = _t%d->len;", tn2, t, tn2, t);
  if (is_pop)
    buf_printf(b, " sp_%sArray_slice_bang(_t%d, _t%d->len - _t%d, _t%d); })", k, t, t, tn2, tn2);
  else
    buf_printf(b, " sp_%sArray_slice_bang(_t%d, 0, _t%d); })", k, t, tn2);
  return 1;
}

/* blockless cycle(n): the receiver repeated n times, materialized. A poly
   one typed as an Enumerator is one (emit_array_call, before the lookup). */
int emit_op_array_cycle_n(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv, argc;
  TyKind rt = x->rt;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (rt == TY_POLY_ARRAY) {
    if (repr_as_ty(c, x->id) == TY_ENUMERATOR) {
      buf_puts(b, "sp_Enumerator_new_cycle("); emit_boxed(c, recv, b);
      buf_puts(b, ", "); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    int t = ++g_tmp, tn2 = ++g_tmp, tr2 = ++g_tmp, tj = ++g_tmp, ti2 = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
    buf_printf(b, "sp_int _t%d = ", tn2); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tr2, tr2);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)", tj, tj, tn2, tj);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)", ti2, ti2, t, ti2);
    buf_printf(b, " sp_PolyArray_push(_t%d, _t%d->data[_t%d]);", tr2, t, ti2);
    buf_printf(b, " _t%d; })", tr2);
    return 1;
  }
  const char *k = array_kind(rt);
  int t = ++g_tmp, tn2 = ++g_tmp, tr2 = ++g_tmp, tj = ++g_tmp, ti2 = ++g_tmp;
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
  buf_printf(b, "; sp_int _t%d = ", tn2); emit_int_expr(c, argv[0], b);
  buf_printf(b, "; sp_%sArray *_t%d = sp_%sArray_new(); SP_GC_ROOT(_t%d);", k, tr2, k, tr2);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++)", tj, tj, tn2, tj);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)", ti2, ti2, t, ti2);
  /* an Integer or Float element is copied with its nil */
  if (ty_is_num_array(rt))
    buf_printf(b, " sp_%sArray_push_o(_t%d, sp_%sArray_oget(_t%d, _t%d));", k, tr2, k, t, ti2);
  else {
    buf_puts(b, " "); emit_elem_entry(b, 0, rt, k, "push", "");
    buf_printf(b, "(_t%d, sp_%sArray_get%s(_t%d, _t%d));", tr2, k, typed_elem_store_sfx(rt), t, ti2);
  }
  buf_printf(b, " _t%d; })", tr2);
  return 1;
}

/* last: a self-contained statement expression, the receiver bound to a
   temp (needed twice, for the length and the index) inside `({ ... })`
   rather than spilled to g_pre. A g_pre decl leaks into an expression
   context when `.last` is itself hoisted -- e.g. as the receiver of a
   following `.call` (`pipe.last.call(x)`), where it landed mid-`_t = ...`
   (#2942). */
int emit_op_array_last(Compiler *c, const BopCtx *x, Buf *b) {
  int t = ++g_tmp;
  Buf rb = expr_buf(c, x->recv);
  /* a receiver that can be nil raises under last, not under the [] its read names */
  int nil_ok = recv_never_nil(c, x->recv);
  const char *pre = nil_ok ? "" : "sp_nil_recv_named(", *post = nil_ok ? "" : ", \"last\")";
  if (x->rt == TY_POLY_ARRAY)
    buf_printf(b, "({ sp_PolyArray *_t%d = %s%s%s; sp_PolyArray_get(_t%d, sp_PolyArray_length(_t%d) - 1); })",
               t, pre, rb.p ? rb.p : "", post, t, t);
  else if (oint_kind(ty_array_elem(x->rt))) {
    /* an Integer or Float element is read with its nil (an empty array,
       a nil element), unwrapped where the consumer wants it plain */
    const char *k = array_kind(x->rt);
    oint_open(c, x->id, ty_array_elem(x->rt), b);
    buf_printf(b, "({ %s _t%d = %s; sp_%sArray_oget(_t%d, sp_%sArray_length(_t%d) - 1); })",
               c_type_name(x->rt), t, rb.p ? rb.p : "", k, t, k, t);
    oint_close(c, x->id, b);
  }
  else {
    const char *k = array_kind(x->rt);
    int rd = typed_elem_read_open(x->rt, x->id, b);
    buf_printf(b, "({ %s _t%d = %s%s%s; sp_%sArray_get%s(_t%d, sp_%sArray_length(_t%d) - 1); })",
               c_type_name(x->rt), t, pre, rb.p ? rb.p : "", post, k, typed_elem_store_sfx(x->rt), t, k, t);
    if (rd) buf_puts(b, ")");
  }
  free(rb.p);
  return 1;
}

/* join / join(sep): with a separator the receiver is held across it, since
   it may allocate; without one nothing runs between the two */
int emit_op_array_join(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv, argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  const char *k = repr_array_cname(x->rt);
  /* an Array of Integers or Floats where the program reopens a
     builtin's #to_s: joined boxed, which converts each element through it */
  int disp = (x->rt == TY_INT_ARRAY || x->rt == TY_FLOAT_ARRAY) && builtin_display_any(c);
  Buf rjn; memset(&rjn, 0, sizeof rjn);
  int cjn = argc == 1 && hold_recv_open(c, recv, disp ? TY_POLY : x->rt, b, &rjn);
  if (disp) buf_puts(b, "sp_poly_join(");
  else buf_printf(b, "sp_%sArray_join(", k);
  if (argc == 1) buf_puts(b, rjn.p); else if (disp) emit_boxed(c, recv, b); else emit_expr(c, recv, b);
  buf_puts(b, ", ");
  /* the separator must be a const char*; a poly separator (e.g. a reader
     whose ivar widened to poly, an element read out of a mixed Array) takes
     CRuby's implicit conversion: nil joins with nothing, a String with its
     bytes, an object with its #to_str, and anything else is the TypeError.
     Its #to_s joined with an object's inspect text. */
  if (argc == 1 && repr_of(c, argv[0]).kind == RK_BOXED) {
    buf_puts(b, "sp_poly_arg_str_or_null("); emit_expr(c, argv[0], b); buf_puts(b, ")");
  }
  /* nil is a legal separator (it means ""); false is not. The raw
     emit_expr passed both straight into the const char* slot, and the
     join then read a NULL as a string -- a segfault for either. */
  else if (argc == 1) emit_str_expr_nilable(c, argv[0], b);
  else buf_puts(b, "sp_str_empty");
  buf_puts(b, ")");
  free(rjn.p);
  if (cjn) buf_puts(b, "; })");
  return 1;
}

/* sort!: in place, answering self; a typed receiver that may hold nil
   checks for it first, as the comparison would raise */
int emit_op_array_sort_bang(Compiler *c, const BopCtx *x, Buf *b) {
  int t = ++g_tmp;
  if (x->rt == TY_POLY_ARRAY) {
    buf_printf(b, "({ sp_PolyArray *_t%d = ", t); emit_expr(c, x->recv, b);
    buf_printf(b, "; sp_PolyArray_sort_bang(_t%d); _t%d; })", t, t);
    return 1;
  }
  const char *k = array_kind(x->rt);
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, t);
  emit_nil_ck_recv(c, x->recv, x->rt, "cmp", 0, b);
  buf_printf(b, "; sp_%sArray_sort_bang(_t%d); _t%d; })", k, t, t);
  return 1;
}

/* slice!(range): normalize begin/length against the live length; the
   receiver is rooted across the range, whose bounds may allocate. A
   beginless bound starts at 0 and an endless one runs to the end, the same
   sentinels Array#[] resolves (#3835). */
int emit_op_array_slice_bang_range(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv, argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int ta = ++g_tmp, tr = ++g_tmp, tf = ++g_tmp, tn = ++g_tmp;
  if (x->rt == TY_POLY_ARRAY) {
    buf_printf(b, "({ sp_PolyArray *_t%d = ", ta); emit_recv_rooted(c, recv, ta, x->rt, b);
    buf_printf(b, "sp_Range _t%d = sp_range_ix(", tr); emit_expr(c, argv[0], b); buf_puts(b, ")");
    buf_printf(b, "; sp_int _t%d = _t%d.nobeg ? 0"
                  " : (_t%d.first < 0 ? _t%d.first + (_t%d ? _t%d->len : 0) : _t%d.first);",
               tf, tr, tr, tr, ta, ta, tr);
    buf_printf(b, " sp_int _t%d = _t%d.noend ? ((_t%d ? _t%d->len : 0) - _t%d)"
                  " : ((_t%d.last < 0 ? _t%d.last + (_t%d ? _t%d->len : 0) : _t%d.last) - _t%d + (_t%d.excl ? 0 : 1));",
               tn, tr, ta, ta, tf, tr, tr, ta, ta, tr, tf, tr);
    /* a start still negative lies before the first element: passed as
       given, the runtime answers nil for it (after its frozen check) */
    buf_printf(b, " sp_PolyArray_slice_bang(_t%d, _t%d < 0 ? _t%d - (_t%d ? _t%d->len : 0) : _t%d,"
                  " _t%d < 0 ? 0 : _t%d); })", ta, tf, tf, ta, ta, tf, tn, tn);
    return 1;
  }
  const char *k = array_kind(x->rt);
  buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_recv_rooted(c, recv, ta, x->rt, b);
  buf_printf(b, "sp_Range _t%d = sp_range_ix(", tr); emit_expr(c, argv[0], b); buf_puts(b, ")");
  buf_printf(b, "; sp_int _t%d = _t%d.nobeg ? 0"
                " : (_t%d.first < 0 ? _t%d.first + (_t%d ? _t%d->len : 0) : _t%d.first);",
             tf, tr, tr, tr, ta, ta, tr);
  buf_printf(b, " sp_int _t%d = _t%d.noend ? ((_t%d ? _t%d->len : 0) - _t%d)"
                " : ((_t%d.last < 0 ? _t%d.last + (_t%d ? _t%d->len : 0) : _t%d.last) - _t%d + (_t%d.excl ? 0 : 1));",
             tn, tr, ta, ta, tf, tr, tr, ta, ta, tr, tf, tr);
  /* (a start still negative lies before the first element, as above) */
  buf_printf(b, " sp_%sArray_slice_bang(_t%d, _t%d < 0 ? _t%d - (_t%d ? _t%d->len : 0) : _t%d, _t%d < 0 ? 0 : _t%d); })",
             k, ta, tf, tf, ta, ta, tf, tn, tn);
  return 1;
}

/* Array#+ / - / & / | with an operand that can never be an Array (nil, a
   boolean, or a builtin with no #to_ary): CRuby raises TypeError "no implicit
   conversion of X into Array". The arms below take only an Array, so the call
   fell through to the unresolved gate and raised NoMethodError for a method
   Array has. Both sides are evaluated first, as CRuby does; a boolean's class
   is read at run time. A boxed operand keeps the runtime check, and a user
   object its #to_ary path, as concat's arm leaves them (codegen_call_recv.c). */
static int emit_array_operand_type_error_1(Compiler *c, const BopCtx *x, Buf *b);
/* ...where the receiver, a variable an Array or nil is in, holds nil: NilClass's `&`, `|` and `^` answer by the
   operand's truth (`n & true` is false), and only an Array receiver raises */
static int emit_array_operand_type_error(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1 || !conv_to_ary_misfit(c, repr_as_ty(c, argv[0]))) return 0;
  if (x->argv || x->id < 0 || nt_kind(c->nt, x->id) != NK_CallNode) return emit_array_operand_type_error_1(c, x, b);
  Buf rb; memset(&rb, 0, sizeof rb);
  if (!emit_array_operand_type_error_1(c, x, &rb)) { free(rb.p); return 0; }
  int open = emit_nil_logic_open(c, x->id, b);
  buf_puts(b, rb.p);
  if (open) buf_puts(b, ")");
  free(rb.p);
  return 1;
}
static int emit_array_operand_type_error_1(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  TyKind at = repr_as_ty(c, argv[0]);
  if (!conv_to_ary_misfit(c, at)) return 0;
  /* a nullable Integer or Float slot (a parameter one call site passes nil)
     names nil or its class by what it holds */
  int nil_rt = repr_opt_kind(c, argv[0]) != TY_UNKNOWN;
  /* and a String slot's nil is NULL */
  int str_rt = at == TY_STRING;
  int tb = ++g_tmp;
  /* The operands are evaluated inside the raise's message argument, so the
     emitted text leads with the raise (text_diverges): a sibling arm of a
     conditional, or a return, then takes it as an expression that never
     returns, whatever placeholder type closes it. */
  buf_puts(b, "({ sp_raise_cls(\"TypeError\", ({ ");
  int tr = emit_fold_recv_hold(c, x->id, x->recv, b);
  if (nil_rt) {
    buf_printf(b, "%s _t%d = (", oint_ctype(at), tb);
    emit_oint_expr(c, argv[0], at, b); buf_puts(b, "); ");
  }
  /* an object names its class at run time (a subclass instance its own,
     a nil one nil) */
  else if (ty_is_object(at)) {
    buf_printf(b, "sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b); buf_puts(b, "; ");
  }
  else if (at == TY_BOOL || str_rt) {
    buf_printf(b, "%s _t%d = (", at == TY_BOOL ? "int" : "const char *", tb);
    emit_expr(c, argv[0], b); buf_puts(b, "); ");
  }
  else { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "); "); }
  emit_fold_recv_test(c, x->id, tr, b);
  if (at == TY_NIL)
    buf_puts(b, "\"no implicit conversion of nil into Array\"; }));");
  else if (at == TY_BOOL)
    buf_printf(b, "_t%d"
                  " ? \"no implicit conversion of true into Array\""
                  " : \"no implicit conversion of false into Array\"; }));", tb);
  else if (str_rt)
    buf_printf(b, "_t%d == NULL"
                  " ? \"no implicit conversion of nil into Array\""
                  " : \"no implicit conversion of String into Array\"; }));", tb);
  else if (ty_is_object(at))
    buf_printf(b, "sp_sprintf(\"no implicit conversion of %%s into Array\", sp_convert_src_name(_t%d)); }));", tb);
  else if (nil_rt)
    buf_printf(b, "_t%d.nil"
                  " ? \"no implicit conversion of nil into Array\""
                  " : \"no implicit conversion of %s into Array\"; }));",
               tb, conv_builtin_class_name(at));
  else
    buf_printf(b, "\"no implicit conversion of %s into Array\"; }));",
               conv_builtin_class_name(at));
  buf_printf(b, " %s; })", raise_tail_value(repr_as_ty(c, x->id)));
  return 1;
}

/* Array#+: the same kind concatenates; another kind boxes both sides into a poly array */
int emit_op_array_plus(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = x->rt;
  Repr a0r = repr_of(c, argc >= 1 ? argv[0] : -1);
  TyKind a0 = a0r.as_ty;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  (void)name; (void)a0; (void)k; (void)block; (void)argv;
  if (emit_array_operand_type_error(c, x, b)) return 1;
  if (!is_plus_op(name) || argc != 1) return 0;
  if (rt == TY_POLY_ARRAY) {
    if (a0r.elem == TY_POLY) {
      /* Spill the receiver: evaluating the operand can allocate, and until
         the concat runs the receiver is in nothing but this temp. */
      int t = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
      buf_printf(b, "sp_PolyArray_concat(_t%d, ", t);
      emit_expr(c, argv[0], b); buf_puts(b, "); })");
      return 1;
    }
    /* poly_array + typed array: box the typed operand to poly, then concat. */
    if (ty_is_array(a0) && a0r.elem != TY_POLY) {
      const char *conv = a0r.elem == TY_INT ? "sp_IntArray_to_poly" :
                         a0r.elem == TY_FLOAT ? "sp_FloatArray_to_poly" :
                         a0r.elem == TY_STRING ? "sp_StrArray_to_poly_fmt" : NULL;
      if (conv) {
        int t = ++g_tmp;
        buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
        buf_printf(b, "sp_PolyArray_concat(_t%d, %s(", t, conv);
        emit_expr(c, argv[0], b); buf_puts(b, ")); })");
        return 1;
      }
    }
    return 0;
  }
  if (a0r.elem == ty_array_elem(rt)) {
    /* array + array of the same kind -> a fresh concatenation */
    buf_printf(b, "sp_%sArray_concat(", k);
    emit_expr(c, recv, b); buf_puts(b, ", ");
    emit_expr(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  if (ty_is_array(a0) && a0r.elem != ty_array_elem(rt)) {
    /* array + different-kind array -> poly_array */
    const char *k2 = (a0r.elem == TY_POLY) ? "Poly" : array_kind(a0);
    if (k2) {
      int tL = ++g_tmp, tR = ++g_tmp, tO = ++g_tmp, ti = ++g_tmp;
      Buf lbuf = expr_buf(c, recv);
      Buf rbuf = expr_buf(c, argv[0]);
      const char *box_l_elem = rt == TY_INT_ARRAY ? "sp_IntArray_box_elem" :
                               rt == TY_FLOAT_ARRAY ? "sp_FloatArray_box_elem" :
                               rt == TY_STR_ARRAY ? "sp_StrArray_box_handle" : NULL;
      const char *box_r_elem = a0r.elem == TY_INT ? "sp_IntArray_box_elem" :
                               a0r.elem == TY_FLOAT ? "sp_FloatArray_box_elem" :
                               a0r.elem == TY_STRING ? "sp_StrArray_box_handle" : NULL;
      emit_indent(g_pre, g_indent);
      emit_root_ptr_kind(g_pre, k, "Array", tL, lbuf.p ? lbuf.p : "", "\n"); free(lbuf.p);
      emit_indent(g_pre, g_indent);
      emit_root_ptr_kind(g_pre, k2, "Array", tR, rbuf.p ? rbuf.p : "", "\n"); free(rbuf.p);
      emit_indent(g_pre, g_indent);
      emit_root_new(g_pre, "sp_PolyArray", tO, "\n");
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++)\n", ti, ti, k, tL, ti);
      emit_indent(g_pre, g_indent + 1);
      if (rt == TY_POLY_ARRAY)
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));\n", tO, tL, ti);
      else if (box_l_elem)
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s(_t%d, _t%d));\n", tO, box_l_elem, tL, ti);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++)\n", ti, ti, k2, tR, ti);
      emit_indent(g_pre, g_indent + 1);
      if (a0r.elem == TY_POLY)
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));\n", tO, tR, ti);
      else if (box_r_elem)
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s(_t%d, _t%d));\n", tO, box_r_elem, tR, ti);
      buf_printf(b, "_t%d", tO);
      return 1;
    }
  }
  return 0;
}

/* A set operation whose operand is an empty literal: an empty Array, since
   the helpers raise for the NULL that is nil. */
static void emit_setop_with_empty(Compiler *c, int recv, const char *k, const char *fn, const char *sfx, Buf *b) {
  int t = ++g_tmp;
  char type[32]; snprintf(type, sizeof type, "sp_%sArray", k);
  buf_puts(b, "({ "); emit_root_ptr_node(c, type, recv, t, "", b);
  buf_printf(b, " %s_%s%s(_t%d, %s_new()); })", type, fn, sfx, t, type);
}

/* the poly runtime's name for a named set operator */
static const char *fn_of_named_setop(const char *name) {
  return is_intersection_alias(name) ? "intersect" : is_union_alias(name) ? "union" : "difference";
}

/* The poly-array form of a set-op operand of kind `t` held in `v`: a poly
   array as it is, a typed one converted, a boxed value coerced (an Array, or
   CRuby's TypeError), an empty literal NULL. 0 for a kind it cannot take. */
static int setop_poly_operand(TyKind t, const char *v, Buf *b) {
  switch (t) {
    case TY_POLY_ARRAY: buf_puts(b, v); break;
    case TY_INT_ARRAY: buf_printf(b, "sp_IntArray_to_poly(%s)", v); break;
    case TY_STR_ARRAY: buf_printf(b, "sp_StrArray_to_poly_fmt(%s)", v); break;
    case TY_FLOAT_ARRAY: buf_printf(b, "sp_FloatArray_to_poly(%s)", v); break;
    case TY_POLY: buf_printf(b, "sp_poly_set_operand(%s)", v); break;
    case TY_UNKNOWN: buf_puts(b, "NULL"); break;
    default: return 0;
  }
  return 1;
}

/* union / intersection / difference(*others) whose operands are not all of
   the receiver's kind (`[1].union(["a"], [2])`, or a boxed element under
   --int-overflow=promote): every operand evaluated in order into a rooted
   temp, then the poly op folded over them from the receiver as a poly
   array. 0 when an operand's kind has no poly form. */
static int emit_setop_fold_poly(Compiler *c, int id, int recv, TyKind rt, const char *fn, Buf *b) {
  int argc; const int *argv = call_args(c->nt, id, &argc);
  Buf chk; memset(&chk, 0, sizeof chk);
  int ok = setop_poly_operand(rt, "", &chk);
  for (int j = 0; j < argc && ok; j++) ok = setop_poly_operand(repr_as_ty(c, argv[j]), "", &chk);
  free(chk.p);
  if (!ok || ty_is_untyped(rt)) return 0;
  int t = ++g_tmp, t0 = g_tmp + 1;
  g_tmp += argc;
  buf_puts(b, "({ ");
  for (int j = -1; j < argc; j++) {
    int n = j < 0 ? recv : argv[j];
    TyKind at = j < 0 ? rt : repr_as_ty(c, n);
    if (at == TY_UNKNOWN) continue;
    char v[24]; snprintf(v, sizeof v, "_t%d", j < 0 ? t : t0 + j);
    emit_ctype(c, at, b); buf_printf(b, " %s = ", v); emit_expr(c, n, b);
    buf_printf(b, at == TY_POLY ? "; SP_GC_ROOT_RBVAL(%s); " : "; SP_GC_ROOT(%s); ", v);
  }
  int ta = ++g_tmp;
  char v[24]; snprintf(v, sizeof v, "_t%d", t);
  buf_printf(b, "sp_PolyArray *_t%d = ", ta); setop_poly_operand(rt, v, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d);", ta);
  for (int j = 0; j < argc; j++) {
    snprintf(v, sizeof v, "_t%d", t0 + j);
    buf_printf(b, " _t%d = sp_PolyArray_%s(_t%d, ", ta, fn, ta);
    setop_poly_operand(repr_as_ty(c, argv[j]), v, b);
    buf_puts(b, ");");
  }
  buf_printf(b, " _t%d; })", ta);
  return 1;
}

/* union / intersection / difference with a `*splat` among the operands
   (`a.union(*others)`): how many operands it gives is known only at run time.
   The per-arity arms read the splat as one operand -- a poly array where an
   sp_RbVal goes, which failed to compile, or a call that raised
   NoMethodError. 1 when argv holds a splat this fold can spread (an
   anonymous `*` needs its rest parameter). */
static int setop_splat_args(Compiler *c, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  int splat = 0;
  for (int j = 0; j < argc; j++) {
    if (nt_kind(nt, argv[j]) != NK_SplatNode) continue;
    splat = 1;
    if (nt_ref(nt, argv[j], "expression") >= 0) continue;
    Buf ab; memset(&ab, 0, sizeof ab);
    int ok = emit_anon_rest_ref(c, argv[j], &ab);
    free(ab.p);
    if (!ok) return 0;
  }
  return splat;
}

/* The operands gathered, then the poly op folded over each into the rooted
   poly array _t<tr>, which holds the receiver's elements; one that is no
   Array is CRuby's TypeError. None at all leaves the receiver's copy,
   deduplicated by union alone (difference_eql, whose nil operand is no
   operand: the public difference raises on one). */
static void emit_setop_splat_fold(Compiler *c, const int *argv, int argc, const char *name, int tr, Buf *b) {
  int ta = ++g_tmp, ti = ++g_tmp;
  const char *fn = fn_of_named_setop(name);
  emit_gather_call_args(c, argv, argc, ta, b);
  buf_printf(b, " if (_t%d->len == 0) _t%d = ", ta, tr);
  if (sp_streq(fn, "union")) buf_printf(b, "sp_PolyArray_uniq(_t%d);", tr);
  else buf_printf(b, "sp_PolyArray_difference_eql(_t%d, NULL);", tr);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++)"
                " _t%d = sp_PolyArray_%s(_t%d, sp_poly_set_operand(_t%d->data[_t%d]));",
             ti, ti, ta, ti, tr, fn, tr, ta, ti);
}

/* a typed array's set op over a splat (setop_splat_args): the receiver taken
   as a poly array. 0 for a call not typed a poly array. */
static int emit_setop_splat(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b) {
  int argc; const int *argv = call_args(c->nt, id, &argc);
  if (!is_named_set_operator(name) || !setop_splat_args(c, argv, argc)) return 0;
  if (repr_as_ty(c, id) != TY_POLY_ARRAY || ty_is_untyped(rt)) return 0;
  Buf rb; memset(&rb, 0, sizeof rb);
  int ok = setop_poly_operand(rt, "", &rb);
  free(rb.p);
  if (!ok) return 0;
  memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  int tr = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = ", tr);
  setop_poly_operand(rt, rb.p ? rb.p : "", b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); ", tr);
  free(rb.p);
  emit_setop_splat_fold(c, argv, argc, name, tr, b);
  buf_printf(b, " _t%d; })", tr);
  return 1;
}

/* Array#& / #| / #- and intersection / union / difference with operands: the
   same kind runs the typed set op; another kind, or a boxed operand, the poly one */
int emit_op_array_setop(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = x->rt;
  Repr a0r = repr_of(c, argc >= 1 ? argv[0] : -1);
  TyKind a0 = a0r.as_ty;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  (void)name; (void)a0; (void)k; (void)block; (void)argv;
  if (emit_setop_splat(c, id, recv, rt, name, b)) return 1;
  if (emit_array_operand_type_error(c, x, b)) return 1;
  /* difference on a receiver that can be nil raises under difference, not
     under the - the functions name (#9347), once every operand has run: the
     receiver and the operands are evaluated into temps, the receiver is
     tested (and seen as tested, nil_tested), and the set op is emitted over
     the temps, so an operand of another element kind is boxed after the test
     and not turned into an empty Array from a NULL receiver */
  if (is_difference_spelling(name) && argc >= 1 && rt != TY_POLY_ARRAY && k &&
      !recv_never_nil(c, recv) && !view_nil_tested(c, recv)) {
    int tr = ++g_tmp;
    Buf rx = expr_buf(c, recv);
    Buf pre; memset(&pre, 0, sizeof pre);
    buf_puts(&pre, "({ "); emit_root_ptr_kind(&pre, k, "Array", tr, rx.p ? rx.p : "", " ");
    free(rx.p);
    int sv = g_argov.n;
    view_bind_temp(recv, tr);
    for (int j = 0; j < argc; j++) {
      Repr ar = repr_of(c, argv[j]);
      if (ar.untyped) continue;
      int ta = ++g_tmp;
      emit_ctype(c, ar.as_ty, &pre);
      buf_printf(&pre, " _t%d = ", ta);
      emit_expr(c, argv[j], &pre);
      buf_puts(&pre, "; ");
      emit_gc_root_tmp(c, ar.as_ty, ta, &pre);
      buf_puts(&pre, " ");
      view_bind_temp(argv[j], ta);
    }
    nil_recv_check(name, tr, &pre);
    int tok = view_push_nil_tested(c, recv, 1);
    Buf inner; memset(&inner, 0, sizeof inner);
    int ok = emit_op_array_setop(c, x, &inner);
    view_pop(c, tok);
    view_unbind(sv);
    if (ok) buf_printf(b, "%s %s; })", pre.p ? pre.p : "", inner.p ? inner.p : "");
    free(pre.p); free(inner.p);
    return ok;
  }
  if (rt == TY_POLY_ARRAY) {
    /* (the receiver is rooted while the argument runs: a fresh receiver, `Gem.path | [d]`, is nobody's root
       between its evaluation and the call, and the argument or its boxing allocates) */
    if (is_set_op(name) && argc == 1 && (a0r.elem == TY_POLY || a0r.untyped)) {
      const char *fn = fn_of_named_setop(name);
      int tl = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, tl, "", b);
      buf_printf(b, " sp_PolyArray_%s(_t%d, ", fn, tl);
      if (a0r.untyped) buf_puts(b, "NULL"); else emit_expr(c, argv[0], b);
      buf_puts(b, "); })"); return 1;
    }
    /* poly-array set-op with a typed-array argument (different element type):
       box the argument to a poly array, then run the poly op. */
    if (is_set_op(name) && argc == 1 &&
        (a0r.elem == TY_INT || a0r.elem == TY_STRING || a0r.elem == TY_FLOAT)) {
      const char *fn = fn_of_named_setop(name);
      const char *conv = a0r.elem == TY_INT ? "sp_IntArray_to_poly" :
                         a0r.elem == TY_STRING ? "sp_StrArray_to_poly_fmt" : "sp_FloatArray_to_poly";
      int tl = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, tl, "", b);
      buf_printf(b, " sp_PolyArray_%s(_t%d, %s(", fn, tl, conv); emit_expr(c, argv[0], b);
      buf_puts(b, ")); })"); return 1;
    }
    /* poly-array receiver, POLY argument: same run-time coercion (#3475) */
    if (is_set_op(name) && argc == 1 &&
        a0r.kind == RK_BOXED) {
      const char *fn = fn_of_named_setop(name);
      int tl = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, tl, "", b);
      buf_printf(b, " sp_PolyArray_%s(_t%d, sp_poly_set_operand(", fn, tl);
      emit_expr(c, argv[0], b); buf_puts(b, ")); })"); return 1;
    }
    /* variadic named set ops on a poly array: fold over each argument */
    if (is_named_set_operator(name) && argc >= 2) {
      int ok = 1;
      for (int j = 0; j < argc; j++) {
        Repr atr = repr_of(c, argv[j]);
        if (atr.elem != TY_POLY && !atr.untyped) { ok = 0; break; }
      }
      if (ok) {
        const char *fn = fn_of_named_setop(name);
        int t = ++g_tmp;
        buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, "", b);
        for (int j = 0; j < argc; j++) {
          buf_printf(b, " _t%d = sp_PolyArray_%s(_t%d, ", t, fn, t);
          if (repr_of(c, argv[j]).untyped) buf_puts(b, "sp_PolyArray_new()");
          else emit_expr(c, argv[j], b);
          buf_puts(b, ");");
        }
        buf_printf(b, " _t%d; })", t);
        return 1;
      }
      return emit_setop_fold_poly(c, id, recv, rt, fn_of_named_setop(name), b);
    }
    return 0;
  }
  if (is_set_op(name) && argc == 1 && (a0r.elem == ty_array_elem(rt) || a0r.untyped)) {
    const char *fn = fn_of_named_setop(name);
    if (a0r.untyped) emit_setop_with_empty(c, recv, k, fn, "", b);
    else { buf_printf(b, "sp_%sArray_%s(", k, fn); emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    return 1;
  }
  /* typed-array receiver, different-kind typed-array or poly-array argument:
     box both operands to poly and run the poly set op (result poly). */
  if (is_set_op(name) && argc == 1 &&
      (a0r.elem == TY_INT || a0r.elem == TY_STRING || a0r.elem == TY_FLOAT || a0r.elem == TY_POLY) && a0r.elem != ty_array_elem(rt)) {
    const char *fn = fn_of_named_setop(name);
    const char *conv_l = rt == TY_INT_ARRAY ? "sp_IntArray_to_poly" :
                         rt == TY_STR_ARRAY ? "sp_StrArray_to_poly_fmt" : "sp_FloatArray_to_poly";
    const char *conv_r = a0r.elem == TY_INT ? "sp_IntArray_to_poly" :
                         a0r.elem == TY_STRING ? "sp_StrArray_to_poly_fmt" :
                         a0r.elem == TY_FLOAT ? "sp_FloatArray_to_poly" : NULL;
    /* the boxed receiver is rooted while the argument is boxed: the two
       conversions allocate, and a nested-call operand is nobody's root
       between its evaluation and the call */
    int tl = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = %s(", tl, conv_l); emit_expr(c, recv, b); buf_printf(b, "); SP_GC_ROOT(_t%d); sp_PolyArray_%s(_t%d, ", tl, fn, tl);
    if (conv_r) { buf_printf(b, "%s(", conv_r); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else emit_expr(c, argv[0], b);  /* already poly */
    buf_puts(b, "); })"); return 1;
  }
  /* typed-array receiver, POLY argument (a value whose static type widened,
     not a poly array): coerce it at run time -- an Array becomes the poly
     array the set-op primitives take, anything else raises the TypeError
     CRuby raises. Without this arm the call had nowhere to go and `&`/`|`
     failed to compile (#3475). */
  if (is_set_op(name) && argc == 1 &&
      a0r.kind == RK_BOXED) {
    const char *fn = fn_of_named_setop(name);
    const char *conv_l = rt == TY_INT_ARRAY ? "sp_IntArray_to_poly" :
                         rt == TY_STR_ARRAY ? "sp_StrArray_to_poly_fmt" : "sp_FloatArray_to_poly";
    int tl = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = %s(", tl, conv_l); emit_expr(c, recv, b);
    buf_printf(b, "); SP_GC_ROOT(_t%d); sp_PolyArray_%s(_t%d, sp_poly_set_operand(", tl, fn, tl); emit_expr(c, argv[0], b);
    buf_puts(b, ")); })"); return 1;
  }
  /* variadic named set ops: union/intersection/difference(*others) fold the
     binary operator over each argument, accumulating in a rooted temp. */
  if (is_named_set_operator(name) && argc >= 2) {
    int ok = 1;
    for (int j = 0; j < argc; j++) {
      Repr atr = repr_of(c, argv[j]);
      if (atr.elem != ty_array_elem(rt) && !atr.untyped) { ok = 0; break; }
    }
    if (ok) {
      const char *fn = fn_of_named_setop(name);
      int t = ++g_tmp;
      buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d);", t);
      for (int j = 0; j < argc; j++) {
        buf_printf(b, " _t%d = sp_%sArray_%s(_t%d, ", t, k, fn, t);
        if (repr_of(c, argv[j]).untyped) buf_printf(b, "sp_%sArray_new()", k);
        else emit_expr(c, argv[j], b);
        buf_puts(b, ");");
      }
      buf_printf(b, " _t%d; })", t);
      return 1;
    }
    return emit_setop_fold_poly(c, id, recv, rt, fn_of_named_setop(name), b);
  }
  return 0;
}

/* Array#intersect? */
int emit_op_array_intersect_p(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = x->rt;
  Repr a0r = repr_of(c, argc >= 1 ? argv[0] : -1);
  TyKind a0 = a0r.as_ty;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  (void)name; (void)a0; (void)k; (void)block; (void)argv;
  if (!is_intersect_name(name) || argc != 1) return 0;
  if (a0r.elem == ty_array_elem(rt) || a0r.untyped) {
    const char *eql = rt == TY_POLY_ARRAY ? "_eql" : "", *ak = rt == TY_POLY_ARRAY ? "Poly" : k;
    if (a0r.untyped) { emit_setop_with_empty(c, recv, ak, "intersect_p", eql, b); return 1; }
    buf_printf(b, "sp_%sArray_intersect_p%s(", ak, eql);
    emit_expr(c, recv, b);
    buf_puts(b, ", ");
    emit_expr(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Ruby has one Array; the storage kinds are ours: an operand of another
     kind goes boxed through the generic comparison. So does one that is no
     Array, which the runtime converts by its #to_ary or raises CRuby's
     TypeError for. The receiver is held across it. */
  int tr = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tr);
  { Buf rb2; memset(&rb2, 0, sizeof rb2); emit_expr(c, recv, &rb2);
    emit_boxed_text(c, rt, rb2.p ? rb2.p : "NULL", b); free(rb2.p); }
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_intersect_p_eql(_t%d, ", tr, tr);
  emit_boxed(c, argv[0], b);
  buf_puts(b, "); })");
  return 1;
}

/* The operand inside the run-time conversion desugar_array_op_to_ary put around it, or `arg` itself */
static int ary_operand_source(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  int n = 0;
  if (nt_kind(nt, arg) != NK_CallNode || nt_ref(nt, arg, "receiver") >= 0 || !cplan_builtin_call(c, arg) ||
      !sp_streq(nt_str(nt, arg, "name"), "__ary_operand")) return arg;
  return call_args(nt, arg, &n)[0];
}
/* Array#replace(other): in place, answering self */
int emit_op_array_replace(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = x->rt;
  Repr a0r = repr_of(c, argc >= 1 ? argv[0] : -1);
  TyKind a0 = a0r.as_ty;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  (void)name; (void)a0; (void)k; (void)block; (void)argv;
  if (!is_replace_name(name) || argc != 1) return 0;
  /* (an operand converted at run time, desugar_array_op_to_ary, is: after the frozen check) */
  int operand = ary_operand_source(c, argv[0]);
  if (rt == TY_POLY_ARRAY) {
    if (operand != argv[0]) {
      int t = ++g_tmp, ts = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = ", t); emit_recv_rooted(c, recv, t, x->rt, b);
      ts = hold_operand(c, operand, TY_POLY, 1, ts, 1, " ", b);
      buf_printf(b, "sp_PolyArray_replace_from(_t%d, _t%d); })", t, ts);
      return 1;
    }
    if (a0r.elem == TY_POLY) {
      buf_puts(b, "sp_PolyArray_replace("); emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* ...and a source of ANOTHER kind, which `[1, 2].replace(["x"])` is:
       the widening makes the receiver poly, and the source is read through
       the boxed accessors rather than needing an arm of its own (#4339). */
    /* (a program object through its #to_ary, where the receiver was an empty literal of no kind yet when
       desugar_array_op_to_ary ran) */
    if (ty_is_array(rt) && (ty_is_array(a0) || a0r.kind == RK_BOXED ||
                            (ty_is_object(a0) && !conv_to_ary_misfit(c, a0)))) {
      buf_puts(b, "sp_PolyArray_replace_from("); emit_expr(c, recv, b);
      buf_puts(b, ", "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    return 0;
  }
  if (a0r.elem == ty_array_elem(rt)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
    buf_printf(b, "; sp_%sArray_replace(_t%d, ", k, t); emit_expr(c, argv[0], b);
    buf_printf(b, "); _t%d; })", t);
    return 1;
  }
  /* A source of another kind into a receiver that kept its own: only a
     true --rbs seed (`@storage: Array[Integer]`) pins it, since the
     mutation otherwise widens the receiver. The source converts to the
     receiver's kind, the way a seeded store converts it; with no arm the
     call fell to NoMethodError. nil or a non-Array is Ruby's TypeError. */
  if ((ty_is_prim_array(rt)) &&
      (a0r.kind == RK_BOXED || a0r.elem == TY_POLY || (ty_is_array(a0) && a0r.elem != ty_array_elem(rt)))) {
    int t = ++g_tmp, ts = ++g_tmp, tc = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_recv_rooted(c, recv, t, x->rt, b);
    ts = hold_operand(c, operand, TY_POLY, 1, ts, 1, " ", b);
    /* (a frozen receiver raises before the operand's to_ary runs) */
    buf_printf(b, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s); _t%d = sp_poly_ary_arg_ck(_t%d); ",
               t, t, t, array_frozen_cls(rt), ts, ts);
    char src[32]; snprintf(src, sizeof src, "_t%d", ts);
    emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", tc); emit_unbox_text(c, rt, src, b);
    buf_printf(b, "; sp_%sArray_replace(_t%d, _t%d); _t%d; })", k, t, tc, t);
    return 1;
  }
  return 0;
}

/* Array#minmax without a block */
static int emit_op_array_minmax_pair(Compiler *c, const BopCtx *x, Buf *b);
int emit_op_array_minmax(Compiler *c, const BopCtx *x, Buf *b) {
  /* (a call the analysis holds boxed, on a receiver only its dispatch arm sees as an Array, `__send__(:minmax)`
     beside a class of the program's own minmax: the pair, boxed) */
  if (repr_of(c, x->id).kind != RK_BOXED || !ty_is_array(x->rt)) return emit_op_array_minmax_pair(c, x, b);
  Buf pb = {0};
  if (!emit_op_array_minmax_pair(c, x, &pb)) { free(pb.p); return 0; }
  emit_boxed_text(c, x->rt, pb.p ? pb.p : "NULL", b);
  free(pb.p);
  return 1;
}
static int emit_op_array_minmax_pair(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  (void)name; (void)k; (void)block; (void)argv;
  if (!is_minmax_pair(name) || argc != 0 || block >= 0) return 0;
  if (rt == TY_POLY_ARRAY) {
    /* minmax (no block): [min, max] via the poly comparator (user `<=>`
       through the cmp hook); incomparable raises the Comparable
       ArgumentError; empty -> [nil, nil]. Both temps rooted: min/max can
       allocate inside sp_poly_cmp (bigint temps) and push reallocs. */
    int t = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_PolyArray_push(_t%d, sp_PolyArray_minmax_side(_t%d, 0));"
                  " sp_PolyArray_push(_t%d, sp_PolyArray_minmax_side(_t%d, 1)); _t%d; })",
               t, o, o, o, t, o, t, o);
    return 1;
  }
  /* The extremes are read before the result is allocated: a fresh
     receiver (a Range's to_a) is held by nothing, and the allocation
     collected it before min/max read it. A number needs nothing held
     after that; a String extreme is one of the receiver's elements, so
     the receiver stays rooted across the allocation. Two pushes never
     grow a fresh array, so the result needs no root. */
  {
    int t = ++g_tmp, o = ++g_tmp;
    int is_str = rt == TY_STR_ARRAY;
    const char *et = is_str ? "sp_String *" : rt == TY_FLOAT_ARRAY ? "sp_ofloat " : "sp_oint ";
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_nil_ck_recv(c, recv, rt, "cmp", 0, b);
    buf_puts(b, ";");
    if (is_str) buf_printf(b, " SP_GC_ROOT(_t%d);", t);
    /* an empty receiver answers [nil, nil]: an Integer or Float pair
       carries those nils in its bitmap */
    /* (a String Array's extremes are elements, taken and pushed as the handles it holds) */
    const char *ms = is_str ? typed_elem_store_sfx(rt) : "_o", *mo = ms;
    buf_printf(b, " %s_mn%d = sp_%sArray_min%s(_t%d); %s_mx%d = sp_%sArray_max%s(_t%d);"
                  " sp_%sArray *_t%d = sp_%sArray_new(); sp_%sArray_push%s(_t%d, _mn%d);"
                  " sp_%sArray_push%s(_t%d, _mx%d); _t%d; })",
               et, t, k, mo, t, et, t, k, mo, t, k, o, k, k, ms, o, t, k, ms, o, t, o);
    return 1;
  }
}

/* Array#sort: a typed receiver checks for a nil element first; the
   poly form is the blockless one */
int emit_op_array_sort(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  if (argc != 0) return 0;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  if (rt == TY_POLY_ARRAY) {
    if (block < 0) {
      buf_puts(b, "sp_PolyArray_sort("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    return 0;
  }
  if (ty_is_prim_array(rt)) {
    buf_printf(b, "sp_%sArray_sort(", k); emit_nil_ck_recv(c, recv, rt, "cmp", 0, b); buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* Array#uniq: the typed runtime call; a poly copy deduplicated in place */
int emit_op_array_uniq(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  if (argc != 0) return 0;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  if (rt == TY_POLY_ARRAY) {
    if (block < 0) {
      /* builds the answer in one pass, rather than uniq! on a copy */
      buf_puts(b, "sp_PolyArray_uniq("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    return 0;
  }
  if (ty_is_prim_array(rt)) {
    buf_printf(b, "sp_%sArray_uniq(", k); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* Array#min(n) / #max(n) without a block */
int emit_op_array_nmin(Compiler *c, const BopCtx *x, Buf *b) {
  static const CallArmRow k_nmin_arms[] = {
    { "min", 0, 1, 1, NULL, 0 },
    { "max", 1, 1, 1, NULL, 0 },
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_nmin_arms, x->name, argc);
  if (!arm || nt_ref(nt, id, "block") >= 0) return 0;
  int want_max = arm->op;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  if (rt == TY_POLY_ARRAY) {
    /* as CRuby's nmin_run computes it (sp_PolyArray_nmin), which checks
       the size first */
    int t = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
    buf_printf(b, "sp_PolyArray_nmin(_t%d, ", t); emit_int_expr(c, argv[0], b);
    buf_printf(b, ", %d); })", want_max);
    return 1;
  }
  /* min(n) / max(n) as CRuby's nmin_run computes them
     (sp_PolyArray_nmin): the size is checked first, and a boxed array
     is cut and sorted by its comparisons. A typed one of plain numbers
     cannot tell the two orders apart and keeps its sort; one that can
     hold nil runs the boxed cut first, which raises where CRuby does
     (an unmarked one only when its may_nil flag says so). */
  {
    int t = ++g_tmp, tn = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_int _t%d = ", t, tn); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; if (_t%d < 0) sp_raise_cls(\"ArgumentError\", sp_sprintf(\"negative size (%%lld)\", (long long)_t%d));",
               tn, tn);
    /* (and so does a Float one that holds a NaN, which compares with no
       Float: the boxed cut raises it where CRuby's comparisons meet it) */
    int nil_sent = ty_is_num_array(rt) && elem_nil_sentinel(c, recv, rt);
    if (nil_sent || rt == TY_FLOAT_ARRAY) {
      if (rt != TY_FLOAT_ARRAY) buf_printf(b, " if (_t%d && SP_MAY_NIL(_t%d))", t, t);
      else if (!nil_sent) buf_printf(b, " if (sp_FloatArray_has_nan(_t%d))", t);
      else buf_printf(b, " if (_t%d && (SP_MAY_NIL(_t%d) || sp_FloatArray_has_nan(_t%d)))", t, t, t);
      buf_printf(b, " (void)sp_PolyArray_nmin(%s(_t%d), _t%d, %d);",
                 rt == TY_INT_ARRAY ? "sp_IntArray_to_poly" : "sp_FloatArray_to_poly", t, tn, want_max);
    }
    /* (a String Array holding nil too; its sort would raise for none of
       them, which compares nothing) */
    if (rt == TY_STR_ARRAY)
      buf_printf(b, " if (sp_StrArray_has_nil(_t%d)) (void)sp_PolyArray_nmin(sp_StrArray_to_poly_handles(_t%d), _t%d, %d);"
                    " _t%d = _t%d ? sp_StrArray_sort(_t%d) : sp_StrArray_new(); SP_GC_ROOT(_t%d);",
                 t, t, tn, want_max, t, tn, t, t);
    else
      buf_printf(b, " _t%d = sp_%sArray_sort(_t%d); SP_GC_ROOT(_t%d);", t, k, t, t);
    if (want_max) buf_printf(b, " sp_%sArray_reverse_bang(_t%d);", k, t);
    buf_printf(b, " sp_%sArray_slice(_t%d, 0, _t%d); })", k, t, tn);
    return 1;
  }
}

/* Array#sum without a seed or a block */
int emit_op_array_sum0(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  if (!is_sum_name(name) || argc != 0 || block >= 0) return 0;
  /* promote typed an Integer sum poly: the total can leave the word */
  if (rt == TY_INT_ARRAY && repr_of(c, id).kind == RK_BOXED) {
    buf_puts(b, "sp_IntArray_fold_v("); emit_expr(c, recv, b); buf_puts(b, ", sp_box_int(0), 0)");
    return 1;
  }
  if (rt == TY_POLY_ARRAY) {
    /* fold via sp_poly_add so a Float (or Rational/Bignum) element promotes
       the result instead of being dropped by the int-only sum (#2627) */
    buf_puts(b, "sp_PolyArray_sum_poly("); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  if (rt == TY_FLOAT_ARRAY) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_FloatArray *_t%d = ", t);
    emit_nil_ck_recv(c, recv, rt, "sum", 0, b);
    buf_printf(b, "; _t%d->len == 0 ? sp_box_int(0) : sp_box_float(sp_FloatArray_sum(_t%d, SP_FLT(0.0))); })", t, t);
    return 1;
  }
  if (rt == TY_INT_ARRAY && g_promote_mode) {
    buf_puts(b, "sp_IntArray_sum_promote("); emit_nil_ck_recv(c, recv, rt, "sum", 0, b); buf_puts(b, ", 0)");
    return 1;
  }
  /* A blockless SEEDLESS sum over Strings adds each element to the implied
     Integer 0, which CRuby rejects with "String can't be coerced into
     Integer". There is no sp_StrArray_sum, so the generic arms emitted a
     call to a function that does not exist and the C compiler stopped on
     its implicit declaration (#4327). An EMPTY receiver adds nothing and
     answers the 0, which is why the test is at run time. A seed of any
     class takes the boxed fold below, which reaches the same raise through
     the operator itself. */
  if (rt == TY_STR_ARRAY) {
    int ts = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_StrArray", recv, ts, " ", b);
    buf_printf(b, "if (sp_StrArray_length(_t%d) != 0) sp_raise_cls(\"TypeError\", \"String can't be coerced into Integer\"); ", ts);
    buf_puts(b, "sp_box_int(0); })");
    return 1;
  }
  buf_printf(b, "sp_%sArray_sum(", k); emit_nil_ck_recv(c, recv, rt, "sum", 0, b); buf_puts(b, ", 0)");
  return 1;
}

/* Array#compact! / #flatten! with no depth: self when changed, nil when a
   no-op (CRuby) */
int emit_op_array_compact_bang(Compiler *c, const BopCtx *x, Buf *b) {
  enum { CB_COMPACT = 1, CB_FLATTEN };
  static const CallArmRow k_cb_arms[] = {
    { "compact!", CB_COMPACT, 0, 0, "sp_PolyArray_compact_bangq", 0 },
    { "flatten!", CB_FLATTEN, 0, 0, "sp_PolyArray_flatten_bangq", 0 },
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_cb_arms, x->name, argc);
  if (!arm) return 0;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  if (rt == TY_POLY_ARRAY) {
    /* value form: self when changed, nil when a no-op (CRuby) */
    buf_printf(b, "%s(", arm->fn); emit_array_frozen_checked(c, recv, rt, b); buf_puts(b, ")");
    return 1;
  }
  if (arm->op == CB_COMPACT && elem_nil_sentinel(c, recv, rt)) {
    /* an Integer or Float array that can hold nil drops its nil
       elements in place, answering self when it did; the no-op fold
       below is for one that cannot */
    int t = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
    buf_printf(b, "; sp_%sArray_compact_bang(_t%d) ? sp_box_obj(_t%d, %s) : sp_box_nil(); })",
               k, t, t, rt == TY_INT_ARRAY ? "SP_BUILTIN_INT_ARRAY" : "SP_BUILTIN_FLT_ARRAY");
    return 1;
  }
  if (arm->op == CB_COMPACT && rt == TY_STR_ARRAY) {
    /* an Array of Strings holds nil as a NULL element (a `map` block's
       `v if c` answers one): dropped in place, self when one was there */
    int t = ++g_tmp;
    buf_printf(b, "({ sp_StrArray *_t%d = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; sp_StrArray_compact_bang(_t%d) ? sp_box_obj(_t%d, SP_BUILTIN_STR_ARRAY) : sp_box_nil(); })", t, t);
    return 1;
  }
  if (ty_is_prim_array(rt)) {
    /* a typed array can hold no sub-arrays, and an Integer or Float one
       no nil where elem_nil_sentinel says so: both bangs are always a
       no-op, and CRuby's no-op contract is nil */
    buf_puts(b, "((void)("); emit_array_frozen_checked(c, recv, rt, b); buf_puts(b, "), sp_box_nil())");
    return 1;
  }
  return 0;
}

/* Array#flatten / #flatten(depth) / #flatten!(depth) */
int emit_op_array_flatten(Compiler *c, const BopCtx *x, Buf *b) {
  enum { FL_COPY = 1, FL_BANG };
  static const CallArmRow k_fl_arms[] = {
    { "flatten",  FL_COPY, 0, 1, NULL, 0 },
    { "flatten!", FL_BANG, 1, 1, NULL, 0 },
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_fl_arms, x->name, argc);
  if (!arm) return 0;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  if (rt == TY_POLY_ARRAY) {
    if (arm->op == FL_COPY) {
      if (argc == 1) {
        /* held across the depth, which may allocate */
        Buf rfl;
        int cfl = hold_recv_open(c, recv, TY_POLY_ARRAY, b, &rfl);
        buf_printf(b, "sp_PolyArray_flatten_n(%s, ", rfl.p);
        /* a nil depth is legal and means "no limit" (flatten_n: < 0) */
        if (repr_as_ty(c, argv[0]) == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), (sp_int)-1)"); }
        else emit_int_expr(c, argv[0], b);
        buf_puts(b, ")");
        free(rfl.p);
        if (cfl) buf_puts(b, "; })");
      }
      else { buf_puts(b, "sp_PolyArray_flatten("); emit_expr(c, recv, b); buf_puts(b, ")"); }
      return 1;
    }
    buf_puts(b, "sp_PolyArray_flatten_bangq_depth("); emit_expr(c, recv, b);
    buf_puts(b, ", "); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
    return 1;
  }
  if (arm->op == FL_COPY && argc == 0) {
    /* a scalar-element array can't nest: flatten is identity, as
       to_a / to_ary / entries / deconstruct are (builtin-op rows). Those
       names run through the generic builtin-op row emitter, which already
       rebuilds a typed-array identity into a poly array when the call's
       own slot (a yield mixed with another site's poly-array kind) asks
       for one; this arm is this op's own emitter, so it has to do the same
       check itself, or a typed array's raw pointer gets assigned straight
       into the shared poly slot -- a C compile error the other names never
       hit, since no typed-array identity at a second site is ever a bare
       `sp_PolyArray *` and a bare typed-array pointer at once.
       The shared helper for that rebuild, emit_array_into_poly_slot, copies
       the receiver's own frozen flag and turns a NULL receiver into an
       empty poly array -- both right for the paths it already serves
       (a widening read, never meant to look like a fresh value), both
       wrong for flatten, which CRuby always returns a fresh, mutable copy
       from (even a frozen receiver's), and which raises NoMethodError on a
       nil receiver (reachable through an out-of-range slice) rather than
       answering an empty array (CodeRabbit, yosefbennywidyo/spinel#43).
       So this arm builds its own conversion instead of reusing that
       helper, with the nil check first and the frozen flag dropped. */
    if (repr_as_ty(c, id) == TY_POLY_ARRAY) {
      const char *lk = rt == TY_INT_ARRAY ? "int" : rt == TY_FLOAT_ARRAY ? "float" : "str";
      int t = ++g_tmp, t2 = ++g_tmp;
      buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
      buf_printf(b, "; if (!_t%d) sp_raise_nomethod(sp_nomethod_msg(\"flatten\", sp_box_nil()));"
                    " sp_PolyArray *_t%d = sp_PolyArray_from_%s_array(_t%d); _t%d->frozen = 0; _t%d; })",
                 t, t2, lk, t, t2, t2);
      return 1;
    }
    /* a new Array, as CRuby's flatten always answers (a frozen receiver's
       too): the receiver itself was answered, and a push onto it raised
       FrozenError or changed the original */
    if (k) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
      buf_printf(b, "; if (!_t%d) sp_raise_nomethod(sp_nomethod_msg(\"flatten\", sp_box_nil()));"
                    " sp_%sArray_dup(_t%d); })", t, k, t);
      return 1;
    }
    emit_expr(c, recv, b); return 1;
  }
  if (argc == 1) {
    /* a typed (scalar-element) array has no nesting: flatten(n) copies,
       flatten!(n) is a no-op returning nil */
    if (arm->op == FL_BANG) {
      /* the receiver, then the depth, then the frozen check: the depth's
         side effects run before the raise, as in CRuby */
      int t = ++g_tmp;
      buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); (void)sp_flatten_level(", t); emit_int_expr(c, argv[0], b);
      buf_printf(b, "); if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s); sp_box_nil(); })",
                 t, t, t, array_frozen_cls(rt));
    }
    else {
      /* the level is still a C int, as CRuby's NUM2INT takes it */
      buf_puts(b, "((void)sp_flatten_level(");
      emit_int_expr(c, argv[0], b);
      buf_printf(b, "), sp_%sArray_dup(", k);
      emit_expr(c, recv, b);
      buf_puts(b, "))");
    }
    return 1;
  }
  return 0;
}

/* Array#insert(i, v...) on a poly array: the inserted values box into the
   sp_RbVal slots */
int emit_op_array_insert_n(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  if (x->rt != TY_POLY_ARRAY || !is_insert_name(x->name) || argc < 2) return 0;
  if (argc == 2) {
    /* poly array (outside the typed-kind block -- array_kind(POLY_ARRAY) is
       NULL): the inserted value boxes into the sp_RbVal slot */
    int t = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = ", t); emit_expr(c, recv, b);
    /* rooted across the index and the value, as the typed arm is */
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray_insert(_t%d, ", t, t);
    emit_index_after_frozen(c, argv[0], t, TY_POLY_ARRAY, 0, b);
    buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_printf(b, "); _t%d; })", t);
    return 1;
  }
  {
    int t = ++g_tmp, ti2 = ++g_tmp, to2 = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_PolyArray", recv, t, " ", b);
    buf_printf(b, "sp_int _t%d = ", ti2);
    emit_index_after_frozen(c, argv[0], t, TY_POLY_ARRAY, 0, b);
    buf_puts(b, ";");
    /* normalize ONCE (per-element normalization would drift as the array
       grows), keeping the too-negative IndexError the helper would raise,
       after a frozen receiver's FrozenError as in CRuby */
    buf_printf(b, " sp_int _t%d = _t%d; if (_t%d < 0) { _t%d += (_t%d ? _t%d->len : 0) + 1;"
                  " if (_t%d < 0) { if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, SP_BUILTIN_POLY_ARRAY);"
                  " sp_raise_cls(\"IndexError\","
                  " sp_sprintf(\"index %%lld too small for array; minimum: %%lld\","
                  " (long long)_t%d, (long long)(-((_t%d ? _t%d->len : 0) + 1)))); } }",
               to2, ti2, ti2, ti2, t, t, ti2, t, t, t, to2, t, t);
    for (int a2 = 1; a2 < argc; a2++) {
      buf_printf(b, " sp_PolyArray_insert(_t%d, _t%d + %d, ", t, ti2, a2 - 1);
      emit_boxed(c, argv[a2], b); buf_puts(b, ");");
    }
    buf_printf(b, " _t%d; })", t);
    return 1;
  }
}

/* Is receiver node recv an Array (or Hash) that is never nil: the nil fact
   (analyze_nil.c, #7444) says it cannot be. */
int recv_never_nil(Compiler *c, int recv) {
  /* ARGV is the program's own Array of Strings (a call to the runtime) */
  if (nt_kind(c->nt, recv) == NK_ConstantReadNode) {
    if (is_argv_const(nt_str(c->nt, recv, "name"))) return 1;
  }
  return !repr_of(c, recv).may_nil;
}

/* A call on a container that can be nil whose Ruby name its function does not
   carry: the compiler's own reads take a NULL container for an empty one, and
   the spellings that share a function (size and count with length; at, first,
   last and dig with []; << and append with push) are not one method to CRuby,
   which says `undefined method 'size' for nil` (#9347). A call with no
   argument passes its receiver through sp_nil_recv_named, which raises under
   the name as written. A call with arguments holds the receiver in a temp, runs
   the tolerant function on it, and tests the temp once the arguments have run,
   as CRuby tests a receiver after evaluating them: nil_recv_open begins the
   statement expression, with `<vt> _vN = ` ahead of the call when it answers a
   value of C type vt (NULL for a call that answers none), and roots the temp
   when root is set, as it must be while an argument can allocate; the caller
   writes the call on `_tN`, and nil_recv_close ends it. A function that does
   not take a NULL (a Hash's has_value, difference) is tested first, with
   nil_recv_check alone, once the arguments have been evaluated into temps. */
int nil_recv_open(Compiler *c, int recv, const char *rtext, const char *ctype, const char *vt, int root, Buf *b) {
  /* the argument-order rewrite may hold the receiver in a rooted temp
     already (`_tN`): that one is the test's, and is not copied and rooted again */
  int t = view_rendered_temp(recv, 0, rtext, NULL);
  buf_puts(b, "({ ");
  if (t < 0) {
    t = ++g_tmp;
    buf_printf(b, "%s _t%d = %s; ", ctype, t, rtext);
    if (root) buf_printf(b, "SP_GC_ROOT(_t%d); ", t);
  }
  if (vt) buf_printf(b, "%s _v%d = ", vt, t);
  return t;
}

void nil_recv_check(const char *name, int t, Buf *b) {
  buf_printf(b, "if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\");", t, name);
}

void nil_recv_close(const char *name, int t, int has_value, Buf *b) {
  buf_puts(b, "; ");
  nil_recv_check(name, t, b);
  if (has_value) buf_printf(b, " _v%d;", t);
  buf_puts(b, " })");
}

/* Array#length, size, count, empty?, to_a and entries (#9347). nil has no
   length, size, count or empty?, nil.to_a is [], and nil has no entries, so a
   receiver that can be nil is read through what says so (sp_*Array_length_m,
   or sp_nil_recv_named under the name as written, _to_a, _entries); one that
   cannot keeps the plain read
   the compiler's own loops use (sp_*Array_length, tolerant of NULL as it
   always was, and to_a's receiver itself), so a program over an Array known
   not to be nil keeps its C and the folding gcc does on it. entries copies,
   whatever the receiver. */
int emit_op_array_nil_recv(Compiler *c, const BopCtx *x, Buf *b) {
  enum { NR_LEN = 0, NR_EMPTY, NR_TO_A, NR_ENTRIES };
  static const CallArmRow k_nr_arms[] = {
    { "empty?",  NR_EMPTY,   0, 0, NULL, 0 },
    { "to_a",    NR_TO_A,    0, 0, NULL, 0 },
    { "entries", NR_ENTRIES, 0, 0, NULL, 0 },
  };
  TyKind rt = x->rt;
  const char *k = array_iter_kind(rt);
  if (!k) return 0;
  /* the Array of shared String handles is an sp_PtrArray for its length */
  const char *lk = k;
  const CallArmRow *arm = CALL_ARM_FIND(k_nr_arms, x->name, 0);
  int kind = arm ? arm->op : NR_LEN;
  int entries = kind == NR_ENTRIES, to_a = kind == NR_TO_A, empty = kind == NR_EMPTY;
  /* a safe navigation has tested the receiver already */
  int plain = recv_never_nil(c, x->recv) || nt_safe_nav(c->nt, x->id);
  /* Integer and Float Arrays have no tolerant length to tell apart from */
  int len_m = !plain && (rt == TY_POLY_ARRAY || rt == TY_STR_ARRAY || ty_is_ptr_array(rt));
  /* the raising length names length: size, count and empty? raise under their own name */
  int named = len_m && is_length_spelling(x->name);
  /* an object Array's raiser already names the call */
  if (!plain && empty && ty_is_ptr_array(rt)) {
    buf_puts(b, "sp_PtrArray_empty(");
    if (x->rtext) buf_puts(b, x->rtext);
    else emit_expr(c, x->recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* a length where the call's slot holds its nil is lifted, as the template did */
  int lift = !to_a && !entries && !empty && repr_opt_producer(c, x->id);
  if (lift) buf_printf(b, "%s(", oint_of(TY_INT));
  if (to_a && plain) { /* the receiver itself */ }
  else if (to_a || entries) buf_printf(b, "sp_%sArray_%s(", k, entries ? "entries" : "to_a");
  else {
    if (empty) buf_puts(b, "(");
    buf_printf(b, "sp_%sArray_length%s(", lk, len_m && !named ? "_m" : "");
    if (named) buf_puts(b, "sp_nil_recv_named(");
  }
  if (x->rtext) buf_puts(b, x->rtext);
  else emit_expr(c, x->recv, b);
  if (named) buf_printf(b, ", \"%s\")", x->name);
  if (!(to_a && plain)) buf_puts(b, ")");
  if (empty) buf_puts(b, " == 0)");
  if (lift) buf_puts(b, ")");
  return 1;
}

/* Array#transpose of a poly array */
int emit_op_array_transpose(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  TyKind rt = x->rt;
  /* transpose of an Array of Integers, Floats or Strings: CRuby converts
     each element to an Array, which a scalar cannot -- TypeError, and an
     empty one answers [] */
  if (ty_is_prim_array(rt)) {
    const char *k = array_kind(rt);
    int t = ++g_tmp;
    const char *en = rt == TY_INT_ARRAY ? "Integer" : rt == TY_FLOAT_ARRAY ? "Float" : "String";
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b);
    buf_printf(b, "; if (!_t%d) sp_raise_nomethod(sp_nomethod_msg(\"transpose\", sp_box_nil()));"
                  " if (sp_%sArray_length(_t%d) > 0) sp_raise_cls(\"TypeError\","
                  " \"no implicit conversion of %s into Array\"); sp_%sArray_new(); })", t, k, t, en, k);
    return 1;
  }
  if (rt != TY_POLY_ARRAY || argc != 0) return 0;
  /* a program object row converts through its to_ary, public or not */
  buf_puts(b, "sp_int_array_transpose(sp_poly_transpose_rows("); emit_expr(c, recv, b); buf_puts(b, "))");
  return 1;
}

/* Array#assoc / #rassoc on a poly array */
int emit_op_array_assoc(Compiler *c, const BopCtx *x, Buf *b) {
  static const CallArmRow k_assoc_arms[] = {
    { "assoc",  1, 1, 1, "sp_PolyArray_assoc",  0 },
    { "rassoc", 2, 1, 1, "sp_PolyArray_rassoc", 0 },
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_assoc_arms, x->name, argc);
  if (!arm) return 0;
  TyKind rt = x->rt;
  /* an array of numbers, Strings, Symbols or booleans holds no Array for
     assoc or rassoc to match: nil, once the receiver and the key are
     evaluated, as CRuby answers */
  if (rt != TY_POLY_ARRAY) {
    TyKind et = ty_array_elem(rt);
    if (et == TY_INT || et == TY_FLOAT || et == TY_STRING || et == TY_SYMBOL || et == TY_BOOL) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), (void)(");
      emit_boxed(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
      return 1;
    }
    return 0;
  }
  buf_printf(b, "%s(", arm->fn); emit_expr(c, recv, b); buf_puts(b, ", ");
  emit_boxed(c, argv[0], b); buf_puts(b, ")");
  return 1;
}

/* The runtime's number for a combination, a permutation or a repeated form (sp_enum_ary_combinator) */
int combinator_kind(const char *name) {
  static const char *const k_combs[4] = {
    "permutation", "combination", "repeated_permutation", "repeated_combination"
  };
  for (int i = 0; i < 4; i++)
    if (sp_streq(name, k_combs[i])) return i;
  return -1;
}

/* Array#combination / #permutation and their repeated forms without a block */
int emit_op_array_combination(Compiler *c, const BopCtx *x, Buf *b) {
  static const CallArmRow k_comb_arms[] = {
    { "combination",          1, 1, 1, "combination",          0 },
    { "permutation",          1, 0, 1, "permutation",          0 },
    { "repeated_permutation", 1, 1, 1, "repeated_permutation", 0 },
    { "repeated_combination", 1, 1, 1, "repeated_combination", 0 },
  };
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  const CallArmRow *arm = CALL_ARM_FIND(k_comb_arms, name, argc);
  if (!arm || nt_ref(nt, id, "block") >= 0) return 0;
  if (x->rt == TY_POLY_ARRAY && repr_as_ty(c, id) != TY_ENUMERATOR) {
    /* a poly-array receiver materializes the tuples where the call on them
       answers alike (an_blockless_tuples_kept) */
    int ta = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = ", ta); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray_%s(_t%d, ", ta, arm->fn, ta);
    if (argc == 1) emit_int_expr(c, argv[0], b);
    else buf_printf(b, "_t%d ? _t%d->len : 0", ta, ta);
    buf_puts(b, "); })");
    return 1;
  }
  /* elsewhere an Enumerator that makes the tuples as it is walked (#3614) */
  int kind = combinator_kind(name);
  int ts = ++g_tmp, tn = ++g_tmp;
  buf_puts(b, "({ "); ts = hold_operand(c, recv, TY_POLY, 1, ts, 1, " ", b);
  buf_printf(b, "sp_int _t%d = ", tn);
  if (argc == 1) emit_int_expr(c, argv[0], b);
  else buf_puts(b, "0");
  buf_printf(b, "; sp_enum_ary_combinator(_t%d, _t%d, %d, %d); })", ts, tn, kind, argc == 0);
  return 1;
}

/* Reserve consecutive temporaries before rendering any operand. Each box
   stays rooted while later operands run and product converts them. */
static int emit_product_tuples(Compiler *c, const BopCtx *x, const int *argv, int argc, int blk, Buf *b) {
  int tr = ++g_tmp, tp = ++g_tmp;
  buf_puts(b, "({ ");
  tr = hold_operand(c, x->recv, TY_POLY, 1, tr, 1, " ", b);
  /* A later argument's setup runs after the earlier operands have
     been captured, including the entries of an expanded splat. */
  Buf *saved = g_pre;
  g_pre = b;
  int spread = nt_argv_has_splat(c->nt, argv, argc);
  int first = g_tmp + 1;
  g_tmp += argc;
  if (spread)
    buf_printf(b, "sp_PolyArray *_tp%d = sp_PolyArray_new(); SP_GC_ROOT(_tp%d); ", tp, tp);
  for (int i = 0; i < argc; i++) {
    int t = first + i;
    if (nt_kind(c->nt, argv[i]) == NK_SplatNode) {
      Buf values = expr_buf(c, argv[i]);
      buf_printf(b, "sp_PolyArray *_t%d = %s; SP_GC_ROOT(_t%d); sp_PolyArray_append_all(_tp%d, _t%d); ",
                 t, values.p, t, tp, t);
      free(values.p);
    } else {
      Buf arg = {0}; emit_boxed(c, argv[i], &arg);
      emit_root_rbval(b, t, arg.p, " ");
      free(arg.p);
      if (spread) buf_printf(b, "sp_PolyArray_push(_tp%d, _t%d); ", tp, t);
    }
  }
  g_pre = saved;
  if (spread) buf_printf(b, "sp_PolyArray *_t%d = sp_poly_product_n(_t%d, _tp%d);", tp, tr, tp);
  else {
    buf_printf(b, "sp_RbVal _tp%d[%d] = { _t%d", tp, argc + 1, tr);
    for (int i = 0; i < argc; i++) buf_printf(b, ", _t%d", first + i);
    buf_printf(b, " }; sp_PolyArray *_t%d = sp_poly_product(_tp%d, %d);", tp, tp, argc + 1);
  }
  if (blk < 0) {
    buf_printf(b, " _t%d; })", tp);
    return 1;
  }

  /* Build the tuples before yielding: block mutations must not change
     the remaining tuples. The call itself answers the original receiver. */
  int ti = ++g_tmp;
  buf_printf(b, " SP_GC_ROOT(_t%d);", tp);
  buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) {",
             ti, ti, tp, ti);
  char tuple[64]; snprintf(tuple, sizeof tuple, "sp_PolyArray_get(_t%d, _t%d)", tp, ti);
  if (!emit_tuple_block_params(c, x->id, blk, tuple, b)) {
    const char *param = block_param_name(c, blk, 0);
    if (param) buf_printf(b, " lv_%s = %s;", rename_local(param), tuple);
  }
  buf_puts(b, " {");
  emit_iter_step_body(c, blk, b, 0);
  buf_puts(b, " } } ");
  char receiver[32]; snprintf(receiver, sizeof receiver, "_t%d", tr);
  Repr result = repr_of(c, x->id);
  if (result.kind == RK_BOXED || result.as_ty == TY_UNKNOWN) buf_puts(b, receiver);
  else emit_unbox_text(c, result.as_ty, receiver, b);
  buf_puts(b, "; })");
  return 1;
}

int emit_op_array_product(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  int blk = nt_ref(nt, id, "block");
  if (nt_argv_has_splat(nt, argv, argc)) return emit_product_tuples(c, x, argv, argc, blk, b);
  /* The typed pair loop can bind its two elements directly. */
  if (argc == 1 && x->rt != TY_POLY_ARRAY) return 0;
  if (blk >= 0 || argc >= 2) return emit_product_tuples(c, x, argv, argc, blk, b);
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  if (rt == TY_POLY_ARRAY) {
    if (argc == 1) {
      /* poly product with one list: all [x, y] pairs (an empty receiver or
         argument yields []). The operand converts as CRuby's to_ary: an
         object answering #to_ary is that Array, and anything else no Array
         is CRuby's TypeError (a Hash read as its pairs, an object with no
         elements as none, answered pairs or []). */
      int pta = ++g_tmp, ptb = ++g_tmp, ptr = ++g_tmp, pti = ++g_tmp, ptj = ++g_tmp, pte = ++g_tmp;
      Buf pra = expr_buf(c, recv);
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_PolyArray", pta, pra.p, "");
      free(pra.p);
      buf_printf(b, " sp_PolyArray *_t%d = sp_poly_set_operand(", ptb);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "); SP_GC_ROOT(_t%d);", ptb);
      buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", ptr, "");
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++)", pti, pti, pta, pti);
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) {", ptj, ptj, ptb, ptj);
      buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                    " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));"
                    " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));"
                    " sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d)); }",
                 pte, pte, pte, pta, pti, pte, ptb, ptj, ptr, pte);
      buf_printf(b, " _t%d; })", ptr);
      return 1;
    }
    if (argc == 0) {
      /* product with no arguments: each element wrapped in its own array */
      int ta = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp, te = ++g_tmp;
      Buf ra = expr_buf(c, recv);
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_PolyArray", ta, ra.p, "");
      free(ra.p);
      buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tr, "");
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++) {", ti, ti, ta, ti);
      buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                    " sp_PolyArray_push(_t%d, sp_PolyArray_get(_t%d, _t%d));"
                    " sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d)); }",
                 te, te, te, ta, ti, tr, te);
      buf_printf(b, " _t%d; })", tr);
      return 1;
    }
    return 0;
  }
  if (argc == 0) {
    /* product with no arguments: each element wrapped in its own array */
    int ta = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp, te = ++g_tmp;
    Buf ra = expr_buf(c, recv);
    buf_puts(b, "({ "); emit_root_ptr_kind(b, k, "Array", ta, ra.p, "");
    free(ra.p);
    buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tr, "");
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_%sArray_length(_t%d); _t%d++) {", ti, ti, k, ta, ti);
    buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); sp_PolyArray_push(_t%d, ", te, te, te);
    char ee[96]; typed_elem_getf(ee, sizeof ee, rt, k, "_t%d, _t%d", ta, ti);
    emit_boxed_text(c, ty_array_elem(rt), ee, b);
    buf_printf(b, "); sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d)); }", tr, te);
    buf_printf(b, " _t%d; })", tr);
    return 1;
  }
  return 0;
}

/* Array#fetch_values with no keys. */
int emit_op_array_fetch_values0(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  TyKind rt = x->rt;
  if (argc != 0) return 0;
  if (rt == TY_POLY_ARRAY) {
    if (an_zero_arg_builtin_shadowed(c, x->name, argc)) return 0;
    int tr = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = ", tr); emit_expr(c, recv, b);
    buf_printf(b, "; if (!_t%d) sp_nil_recv(\"fetch_values\"); sp_PolyArray_new(); })", tr);
    return 1;
  }
  const char *k = array_kind(rt);
  int block = nt_ref(nt, id, "block");
  /* fetch_values with no keys reads nothing: an empty Array; with a block
     (a literal one, or one handed on as `&b`) the call is typed as the
     boxed array the fallback values mix into, as its arms that take keys answer */
  buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_printf(b, "), sp_%sArray_new())", block >= 0 ? "Poly" : k);
  return 1;
}

/* Array#all? / #any? / #none? / #one? with no pattern and no block */
int emit_op_array_pred0(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  call_args(nt, id, &argc);
  const QuantArm *qa = quant_arm_find(x->name);
  if (!qa || argc != 0 || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind rt = x->rt;
  const char *k = array_kind(rt);
  if (rt == TY_POLY_ARRAY) {
    if (qa->kind == QK_ALL) {
      buf_puts(b, "sp_PolyArray_all_truthy("); emit_expr(c, recv, b); buf_puts(b, ")");
    } else if (qa->kind == QK_ANY) {
      buf_puts(b, "sp_PolyArray_any_truthy("); emit_expr(c, recv, b); buf_puts(b, ")");
    } else if (qa->kind == QK_NONE) {
      buf_puts(b, "(!sp_PolyArray_any_truthy("); emit_expr(c, recv, b); buf_puts(b, "))");
    } else {
      buf_puts(b, "sp_PolyArray_one_truthy("); emit_expr(c, recv, b); buf_puts(b, ")");
    }
    return 1;
  }
  /* scalar-element arrays never hold false: predicate is length-based.
     One that can hold nil counts its truthy (non-nil) elements instead. */
  if (rt == TY_STR_ARRAY) {
    /* any String Array can hold nil (sp_StrArray_truthy_count); count
       only as far as the answer needs: any?/none? stop at the first
       String, one? at the second */
    int ta = ++g_tmp;
    buf_printf(b, "({ sp_StrArray *_t%d = ", ta); emit_expr(c, recv, b);
    if (qa->kind == QK_ALL) buf_printf(b, "; sp_StrArray_truthy_count(_t%d, sp_StrArray_length(_t%d)) == sp_StrArray_length(_t%d); })", ta, ta, ta);
    else buf_printf(b, "; sp_StrArray_truthy_count(_t%d, %d) %s; })", ta, qa->str_limit, qa->cmp_op);
    return 1;
  }
  if (elem_nil_sentinel(c, recv, rt)) {
    /* sp_*Array_truthy_count: the length unless the array has a nil bitmap */
    int ta = ++g_tmp, tn = ++g_tmp;
    buf_printf(b, "({ sp_%sArray *_t%d = ", k, ta); emit_expr(c, recv, b);
    buf_printf(b, "; sp_int _t%d = sp_%sArray_truthy_count(_t%d, %d); ", tn, k, ta, elem_nil_marked(c, recv, rt));
    if (qa->kind == QK_ALL) buf_printf(b, "_t%d == sp_%sArray_length(_t%d); })", tn, k, ta);
    else buf_printf(b, "_t%d %s; })", tn, qa->cmp_op);
    return 1;
  }
  buf_printf(b, "(sp_%sArray_length(", k); emit_expr(c, recv, b); buf_printf(b, ") %s)", qa->cmp_op);
  return 1;
}

/* Array#dig with two or more keys on a typed array (a poly one is answered
   ahead of the lookup, which reads a splatted key list) */
int emit_op_array_dig_n(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  if (x->rt == TY_POLY_ARRAY) return 0;
  if (is_dig_name(x->name) && argc >= 2) {
    /* multi-step (one step is arr[i], a builtin-op row): hand the whole
       key list to the runtime walk, which stops at nil and raises
       TypeError on a step that cannot be dug. Chaining index reads
       instead read the scalar the first step answered as if it were an
       array, so `[1].dig(0, 0)` answered 1 where Ruby raises (#3825). */
    Buf rb = {0}; emit_boxed(c, recv, &rb);
    emit_rooted_key_call(c, "sp_poly_dig_n", rb.p, argv, argc, b);
    free(rb.p);
    return 1;
  }
  return 0;
}

/* Array#sum(seed) without a block on a poly array (a typed one reads the
   seed's literal, after the lookup) */
int emit_op_array_sum1(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  if (x->rt != TY_POLY_ARRAY) return 0;
  if (is_sum_name(x->name) && argc == 1 && nt_ref(nt, id, "block") < 0) {
    TyKind init_t = repr_as_ty(c, argv[0]);
    /* an Array initial value concatenates one level ([[1],[2]].sum([])) */
    if (ty_is_array(init_t)) {
      emit_poly_sum_seed(c, recv, argv[0], b);
      return 1;
    }
    /* a String initial value folds by concatenation ([str].sum("")) */
    if (ty_is_string(init_t)) {
      emit_poly_sum_seed(c, recv, argv[0], b);
      return 1;
    }
    /* a Float initial value folds to a Float (bare sp_float, not boxed),
       through sp_poly_sum_seed, the seeded fold the boxed receiver already
       takes: the receiver evaluated before the seed, the seed added first.
       Adding the seed to a plain fold of the elements summed in the wrong
       order and skipped an element that is no number, where CRuby raises
       the seed's own TypeError. */
    if (init_t == TY_FLOAT) {
      /* typed boxed (analyze: a Complex element answers a Complex), the fold's
         own value; a Float slot, if anything still types it so, unboxed */
      if (repr_of(c, id).kind == RK_BOXED) { emit_poly_sum_seed(c, recv, argv[0], b); return 1; }
      buf_puts(b, "sp_poly_to_f("); emit_poly_sum_seed(c, recv, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* an Integer (or poly) seed folds via sp_poly_add so Float/Rational/
       Bignum elements promote the result instead of being dropped by the
       int-only sum (matches the no-arg poly fold above) (#2959).
       The seed starts that fold: an empty array returns it untouched, and
       every element is added to the running total in order. */
    emit_poly_sum_seed(c, recv, argv[0], b);
    return 1;
  }
  return 0;
}

typedef struct {
  Repr repr;
  int boxed, snapshot;
  int conv_mi;     /* the operand's own to_ary, run at its turn; -1 for none */
  TyKind obj_ty;   /* ... and the object's type, which the hold keeps */
  TyKind conv_ty;  /* the dispatch's result, before checking it is an Array */
  CallPlan conversion; /* used for both the result layout and the call */
  int obj_boxed;
  int obj_nil;     /* the object is held as a pointer that may be NULL (nil) */
  int arr;         /* the temp holding the operand's Array */
} ConcatOperand;

/* A program object's no-argument to_ary. The existing dispatch selects a
   subclass override; its result is checked at the operand's turn. */
static int concat_converter_mi(Compiler *c, int host, int op, int cid) {
  if (c->classes[cid].is_value_type) return -1;
  int mi = cplan_to_ary_method(c, host, op, cid);
  /* (one made of method_missing whose result is typed as no Array) */
  if (cplan_made_to_ary(c, mi) && !ty_is_array((TyKind)c->scopes[mi].ret) && c->scopes[mi].ret != TY_POLY) return -1;
  /* Dispatch owns the zero-argument call, including defaults and arity errors. */
  return mi;
}

/* Capture before any later conversion this lowering may perform. Direct
   synthetic to_ary calls have already run as argument expressions. */
static int prepare_concat_operands(Compiler *c, int id, const int *argv, int argc, ConcatOperand *out) {
  int later_conversion = 0;
  for (int i = argc - 1; i >= 0; i--) {
    Repr r = repr_array_operand(c, argv[i]);
    out[i].conv_mi = -1;
    out[i].repr = r;
    out[i].boxed = r.kind == RK_BOXED || !ty_is_array(r.as_ty);
    out[i].snapshot = later_conversion;
    if (out[i].boxed) later_conversion = 1;
    /* An object operand converts through its own to_ary after the frozen
       entry, in turn with the others, as CRuby's to_ary: beside another
       operand the AST rewrite (desugar_array_op_to_ary) does not take it,
       and the call raised NoMethodError. */
    if (ty_is_object(r.as_ty) && !conv_to_ary_misfit(c, r.as_ty)) {
      int host = ic_operand_host(c, argv[i]), cls = ty_object_class(r.as_ty);
      int mi = concat_converter_mi(c, host, argv[i], cls);
      /* A removal proven through the end of argument evaluation
         takes the same boxed check as a missing hook. */
      if (mi < 0) {
        if (cplan_conversion_removed(c, host, cls, "to_ary")) continue;
        refuse_root_container_conv(c, argv[i], cls, "to_ary");
        return 0;
      }
      int cid = ty_object_class(r.as_ty);
      out[i].conversion = cplan_to_ary_conversion(c, id, argv[i], cid, mi);
      /* A switch uses its own base method for the common return layout. */
      if (out[i].conversion.mi >= 0) mi = out[i].conversion.mi;
      out[i].conv_mi = mi;
      out[i].obj_ty = r.as_ty;
      out[i].obj_boxed = r.kind == RK_BOXED;
      out[i].obj_nil = r.kind == RK_PTR && r.may_nil;
      out[i].repr = repr_of_ret(c, &c->scopes[mi]);
      /* A child inheriting a later version cannot widen a direct call. */
      out[i].conv_ty = out[i].conversion.dispatch == CP_DIRECT ? c->scopes[mi].ret
                       : dispatch_ret_over(c, cid, "to_ary", 0, mi, c->scopes[mi].ret, -1);
      out[i].boxed = out[i].repr.kind == RK_BOXED || out[i].repr.may_nil ||
                     !repr_array_cname(out[i].conv_ty) || comp_method_overridden(c, ty_object_class(r.as_ty), "to_ary", 0);
      if (out[i].boxed) out[i].repr.as_ty = TY_POLY;
    }
  }
  return 1;
}

/* A literal or a nested call may put construction in g_pre. Keep that
   prelude beside this input's value, ahead of the next input, rather
   than hoisting all argument construction ahead of the receiver hold. */
static void emit_concat_hold(Compiler *c, int node, TyKind type, int boxed, int fresh, int t, Buf *b) {
  Buf pre = {0}, value = {0};
  Buf *saved_pre = g_pre;
  int saved_indent = g_indent;
  g_pre = &pre;
  g_indent = 0;
  if (fresh) emit_fresh_lift_recv(c, node, &value);
  else if (boxed) emit_boxed(c, node, &value);
  else emit_expr(c, node, &value);
  g_pre = saved_pre;
  g_indent = saved_indent;
  if (pre.p) buf_puts(b, pre.p);
  if (boxed) buf_puts(b, " sp_RbVal");
  else emit_ctype(c, type, b);
  buf_printf(b, " _t%d = %s; SP_GC_ROOT%s(_t%d);", t,
             value.p ? value.p : boxed ? "sp_box_nil()" : "NULL", boxed ? "_RBVAL" : "", t);
  free(pre.p);
  free(value.p);
}

/* The caller has admitted builtin Array#concat, through its typed route
   or a guarded builtin arm. Hold arguments, then guard before the boxed
   conversions performed here; already-desugared direct conversions are
   argument effects upstream. Capture each operand before later callbacks
   and append only when all conversions succeed. bulk admits the single
   Integer block append; it does not change capture policy. */
/* concat on a narrowed pointer array (an Array of typed rows,
   narrow_object_arrays): each operand is a table of the same kind, its row
   pointers appended in order. Every operand runs first, then a frozen
   receiver raises; an operand that is the receiver is copied before the
   first append. 0 when the call is not that. */
int emit_ptr_array_concat(Compiler *c, int id, int recv, const char *name, const int *argv, int argc, Buf *b) {
  if (!name || !is_concat_name(name) || argc < 1 || nt_ref(c->nt, id, "block") >= 0) return 0;
  Repr rr = repr_of(c, recv);
  if (!ty_is_ptr_array(rr.as_ty) || nt_argv_has_splat(c->nt, argv, argc)) return 0;
  for (int a = 0; a < argc; a++)
    if (repr_of(c, argv[a]).as_ty != rr.as_ty) return 0;
  int t = ++g_tmp, base = g_tmp + 1;
  g_tmp += argc;
  buf_printf(b, "({ sp_PtrArray *_t%d = ", t);
  emit_recv_rooted(c, recv, t, rr.as_ty, b);
  for (int a = 0; a < argc; a++) {
    buf_puts(b, " "); emit_root_ptr_node(c, "sp_PtrArray", argv[a], base + a, "", b);
  }
  if (rr.may_nil) buf_printf(b, " if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"concat\");", t);
  buf_printf(b, " if (_t%d->frozen) sp_raise_frozen_array_at(_t%d, SP_BUILTIN_PTR_ARRAY);", t, t);
  for (int a = 0; a < argc; a++) {
    int u = base + a;
    if (repr_of(c, argv[a]).may_nil)
      buf_printf(b, " if (SP_UNLIKELY(!_t%d)) sp_raise_cls(\"TypeError\", \"no implicit conversion of nil into Array\");", u);
    buf_printf(b, " if (_t%d == _t%d) _t%d = sp_PtrArray_dup(_t%d);", u, t, u, u);
  }
  for (int a = 0; a < argc; a++) {
    int u = base + a, i = ++g_tmp;
    buf_printf(b, " for (sp_int _t%d = 0, _n%d = _t%d->len; _t%d < _n%d; _t%d++) sp_PtrArray_push(_t%d, _t%d->data[_t%d]);",
               i, i, u, i, i, i, t, u, i);
  }
  buf_printf(b, " _t%d; })", t);
  return 1;
}
int emit_builtin_array_concat(Compiler *c, int id, int recv, TyKind rt, const int *argv, int argc, int bulk, Buf *b) {
  int boxed_recv = rt == TY_POLY;
  int fresh = an_push_widens_fresh(c, id);
  if (fresh && !boxed_recv) rt = TY_POLY_ARRAY;
  const char *k = repr_array_cname(rt);
  if ((!k && !boxed_recv) || nt_argv_has_splat(c->nt, argv, argc)) return 0;
  ConcatOperand *op = (ConcatOperand *)sp_xcalloc(argc ? argc : 1, sizeof *op);
  if (!op) { perror("calloc"); exit(1); }
  int source = argc == 1 ? ary_operand_source(c, argv[0]) : -1;
  int wrapped = argc == 1 && source != argv[0];
  if (wrapped) argv = &source;
  /* Hold the operand for conversion after the frozen guard. */
  if (wrapped && cplan_concat_boxed_conversion(c, repr_array_operand(c, source).as_ty)) {
    op[0].conv_mi = -1;
    op[0].boxed = 1;
    op[0].repr.as_ty = TY_POLY;
  }
  else if (!prepare_concat_operands(c, id, argv, argc, op)) { free(op); return 0; }
  int int_bulk = bulk && argc == 1 && rt == TY_INT_ARRAY && !op[0].boxed && op[0].conv_mi < 0 &&
                 op[0].repr.as_ty == rt;
  int single_length = argc == 1 && !op[0].boxed && op[0].conv_mi < 0 && !op[0].repr.may_nil;
  int tr = ++g_tmp, base = g_tmp + 1;
  g_tmp += argc;
  int lengths = g_tmp + 1; g_tmp += argc;
  buf_puts(b, "({ ");
  emit_concat_hold(c, recv, rt, boxed_recv, fresh && !boxed_recv, tr, b);
  for (int i = 0; i < argc; i++) {
    op[i].arr = base + i;
    emit_concat_hold(c, argv[i], op[i].conv_mi >= 0 ? op[i].obj_ty : op[i].repr.as_ty,
                     op[i].conv_mi >= 0 ? op[i].obj_boxed : op[i].boxed, 0, base + i, b);
  }
  /* A sole nonnil typed operand has no later conversion. Keep its pure
     length read beside its hold, as on the typed route. A nullable operand
     keeps its length behind the entry-frozen and TypeError checks. */
  if (single_length)
    buf_printf(b, " sp_int _t%d = sp_%sArray_length(_t%d);", lengths, repr_array_cname(op[0].repr.as_ty), base);
  /* Argument expressions have run. This guard precedes the boxed
     conversions below, even for an empty concat. Nonempty appends test
     frozen again if a callback has frozen the receiver. */
  if (boxed_recv) {
    buf_printf(b, " if (!(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)))"
                  " sp_raise_nomethod(sp_nomethod_msg(\"concat\", _t%d));"
                  " if (sp_poly_frozen(_t%d)) sp_raise_frozen_array_v(_t%d);", tr, tr, tr, tr, tr);
  }
  else {
    if (repr_of(c, recv).may_nil) buf_printf(b, " if (!_t%d) sp_nil_recv(\"concat\");", tr);
    buf_printf(b, " if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, %s);", tr, tr, tr, array_frozen_cls(rt));
  }
  for (int i = 0; i < argc; i++) {
    int tv = base + i;
    const char *ak = repr_array_cname(op[i].repr.as_ty);
    if (op[i].conv_mi >= 0) {
      char self[128];
      Buf call = {0};
      if (op[i].obj_boxed)
        snprintf(self, sizeof self, "((sp_%s *)_t%d.v.p)", c->classes[ty_object_class(op[i].obj_ty)].c_name, tv);
      else snprintf(self, sizeof self, "_t%d", tv);
      /* a nil in the operand's slot has no to_ary to run: CRuby's TypeError,
         ahead of the dispatch, which read the object through NULL */
      if (op[i].obj_nil)
        buf_printf(b, " if (SP_UNLIKELY(!_t%d)) sp_raise_cls(\"TypeError\", \"no implicit conversion of nil into Array\");", tv);
      int cid = ty_object_class(op[i].obj_ty), mi = op[i].conv_mi;
      char held[24]; snprintf(held, sizeof held, "_t%d", tv);
      Buf original = {0};
      if (op[i].obj_boxed) buf_puts(&original, held);
      else emit_boxed_text(c, op[i].obj_ty, held, &original);
      if (op[i].conversion.dispatch == CP_DIRECT) {
        /* A missing definition raises before the call. A nil return
           from a present method is checked after the call. */
        CplanCells live;
        if (cplan_conv_live_cells(c, cid, "to_ary", &live)) {
          buf_puts(b, " if (!");
          emit_cells_answer(c, &live, b);
          buf_printf(b, ") sp_raise_cls(\"TypeError\", sp_sprintf(\"no implicit conversion of %%s into Array\","
                        " sp_convert_src_name(%s)));", original.p);
        }
      }
      emit_to_ary_dispatch(c, id, cid, &op[i].conversion, self, b, &call);
      tv = op[i].arr = ++g_tmp;
      buf_puts(b, " "); emit_ctype(c, op[i].repr.as_ty, b);
      buf_printf(b, " _t%d = ", tv);
      if (!op[i].boxed) buf_puts(b, call.p ? call.p : "NULL");
      else if (!is_scalar_ret(op[i].conv_ty)) buf_printf(b, "((void)(%s), sp_box_nil())", call.p);
      else if (op[i].conversion.dispatch == CP_DIRECT) emit_boxed_ret_call(c, &c->scopes[mi], call.p, b);
      else emit_boxed_text(c, op[i].conv_ty, call.p, b);
      buf_printf(b, "; SP_GC_ROOT%s(_t%d);", op[i].boxed ? "_RBVAL" : "", tv);
      if (op[i].boxed) {
        int name = ++g_tmp;
        buf_printf(b, " if (!(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id))) {"
                      " const char *_t%d = sp_poly_class_name(%s);", tv, tv, name, original.p);
        buf_printf(b, " sp_raise_cls(\"TypeError\", sp_sprintf(\"can't convert %%s to Array (%%s#to_ary gives %%s)\","
                      " _t%d, _t%d, sp_poly_class_name(_t%d))); }", name, name, tv);
      }
      free(original.p);
      free(call.p);
    }
    if (op[i].boxed) {
      buf_printf(b, " _t%d = sp_poly_ary_arg_ck(_t%d);", tv, tv);
      if (op[i].snapshot) {
        int tc = ++g_tmp;
        buf_printf(b, " { sp_PolyArray *_t%d = sp_poly_to_poly_array(_t%d);"
                      " if (_t%d == (sp_PolyArray *)_t%d.v.p) _t%d = sp_PolyArray_dup(_t%d);"
                      " _t%d = sp_box_poly_array(_t%d); }", tc, tv, tc, tv, tc, tc, tv, tc);
      }
      buf_printf(b, " sp_int _t%d = sp_poly_length(_t%d);", lengths + i, tv);
    }
    else {
      /* A typed pointer's NULL is Ruby's nil, not an empty operand. */
      if (op[i].repr.may_nil)
        buf_printf(b, " if (!_t%d) sp_raise_cls(\"TypeError\", \"no implicit conversion of nil into Array\");", tv);
      if (op[i].snapshot) buf_printf(b, " _t%d = sp_%sArray_dup(_t%d);", tv, ak, tv);
      if (!single_length) buf_printf(b, " sp_int _t%d = sp_%sArray_length(_t%d);", lengths + i, ak, tv);
    }
  }
  for (int i = 0; i < argc; i++) {
    int tv = op[i].arr;
    TyKind at = op[i].repr.as_ty;
    const char *ak = repr_array_cname(at);
    if (int_bulk) {
      /* One element stays on the inline push; an empty operand does no
         append work. Both choices use the length captured above. */
      buf_printf(b, " if (_t%d == 1) sp_IntArray_push_o(_t%d, sp_IntArray_oget(_t%d, 0));"
                    " else if (_t%d > 1) sp_IntArray_append_o(_t%d, _t%d);",
                 lengths + i, tr, tv, lengths + i, tr, tv);
      continue;
    }
    int boxed_bulk = argc == 1 && rt == TY_INT_ARRAY && op[i].boxed;
    if (boxed_bulk) {
      buf_printf(b, " if (_t%d.cls_id == SP_BUILTIN_INT_ARRAY) {"
                    " if (_t%d == 1) sp_IntArray_push_o(_t%d, sp_IntArray_oget((sp_IntArray *)_t%d.v.p, 0));"
                    " else if (_t%d > 1) sp_IntArray_append_o(_t%d, (sp_IntArray *)_t%d.v.p); }\nelse {",
                 tv, lengths + i, tr, tv, lengths + i, tr, tv);
    }
    int ti = ++g_tmp;
    int same = !op[i].boxed && at == rt;
    int num = ty_is_num_array(rt);
    if (boxed_recv)
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {", ti, ti, lengths + i, ti);
    else
      buf_printf(b, " for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_%sArray_push%s(_t%d, ",
                 ti, ti, lengths + i, ti, k, num ? (same ? "_o" : "_nilable") : typed_elem_store_sfx(rt), tr);
    Buf el = {0};
    /* an element of the same kind is copied as it is held (a String
       Array's handle: the String itself, read and stored by the `_e`
       entries) */
    if (same) buf_printf(&el, "sp_%sArray_%s%s(_t%d, _t%d)", ak, num ? "oget" : "get", num ? "" : typed_elem_store_sfx(rt), tv, ti);
    else if (op[i].boxed) {
      /* The checked Array's numeric kinds retain the iterator's inline
         nil-aware reads. Other kinds need the Array getter: the generic
         iterator does not handle Symbol Arrays. */
      /* Keep the compatible Integer read on the hot path of an Integer
         destination, rather than the Float/error arms of the boxed read. */
      const char *likely = rt == TY_INT_ARRAY ? "SP_LIKELY" : "";
      buf_printf(&el, "(%s(_t%d.cls_id == SP_BUILTIN_INT_ARRAY) ? sp_IntArray_box_elem((sp_IntArray *)_t%d.v.p, _t%d)"
                      " : _t%d.cls_id == SP_BUILTIN_FLT_ARRAY ? sp_FloatArray_box_elem((sp_FloatArray *)_t%d.v.p, _t%d)"
                      " : sp_poly_arr_get(_t%d, _t%d))", likely, tv, tv, ti, tv, tv, ti, tv, ti);
    }
    else if (at == TY_POLY_ARRAY) buf_printf(&el, "sp_PolyArray_get(_t%d, _t%d)", tv, ti);
    else {
      char get[96];
      int onum = ty_is_num_array(at);
      snprintf(get, sizeof get, "sp_%sArray_%s(_t%d, _t%d)", ak, onum ? "oget" : "get", tv, ti);
      if (onum) buf_printf(&el, "%s(%s)", at == TY_INT_ARRAY ? "sp_box_oint" : "sp_box_ofloat", get);
      else emit_boxed_text(c, ty_array_elem(at), get, &el);
    }
    if (boxed_recv) {
      int te = ++g_tmp;
      buf_printf(b, " sp_RbVal _t%d = %s; if (_t%d.cls_id == SP_BUILTIN_SYM_ARRAY)"
                    " sp_IntArray_push((sp_IntArray *)_t%d.v.p, sp_bm_arg_sym(_t%d));"
                    " else sp_poly_ary_append(_t%d, _t%d);", te, el.p, tr, tr, te, tr, te);
    }
    else if (same || rt == TY_POLY_ARRAY) buf_puts(b, el.p);
    else if (rt == TY_INT_ARRAY) buf_printf(b, "sp_poly_elem_i(%s)", el.p);
    else if (rt == TY_FLOAT_ARRAY) buf_printf(b, "sp_poly_elem_f(%s)", el.p);
    else if (typed_elem_is_handle(rt)) buf_printf(b, "sp_poly_elem_e(%s)", el.p);   /* (the handle the Array holds) */
    else emit_unbox_text(c, ty_array_elem(rt), el.p, b);
    free(el.p);
    buf_puts(b, boxed_recv ? " }" : ");");
    if (boxed_bulk) buf_puts(b, " }");
  }
  free(op);
  buf_printf(b, " _t%d; })", tr);
  return 1;
}

int emit_op_array_concat(Compiler *c, const BopCtx *x, Buf *b) {
  /* Inference answers a fresh receiver's widening outside the rows. The
     typed route below the row calls the same lowering for that case. */
  if (an_push_widens_fresh(c, x->id)) return 0;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* emit_builtin_op_ex selected the builtin row in the caller's arm. */
  return emit_builtin_array_concat(c, x->id, x->recv, x->rt, argv, argc, 1, b);
}

/* Array#index(v) / #find_index(v) / #rindex(v) without a block on a poly
   array (a typed one asks for a user ==, after the lookup) */
int emit_op_array_index_v(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  if (x->rt != TY_POLY_ARRAY || argc != 1 || !is_index_query(name)) return 0;
  /* rindex(obj): last matching index, or nil (an sp_oint, matching
     the index/find_index int-or-nil convention). */
  if (is_rindex_name(name)) {
    Buf rb; int ch = hold_recv_open(c, recv, TY_POLY_ARRAY, b, &rb);
    int t = ++g_tmp;
    oint_open(c, id, TY_INT, b);
    buf_printf(b, "({ sp_int _t%d = sp_PolyArray_rindex(%s, ", t, rb.p); free(rb.p);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "); _t%d < 0 ? sp_oint_nil() : sp_oint_of(_t%d); })", t, t);
    if (ch) buf_puts(b, "; })");
    oint_close(c, id, b);
    return 1;
  }
  /* index(v) / find_index(v) on a poly array (no block) -> the first
     position whose element == v (sp_poly_eq), or nil (an sp_oint),
     mirroring the count(v)/any?(v) idiom (doom: @map.sectors.index(sector)). */
  {
    int trecv = ++g_tmp, ta = ++g_tmp, tres = ++g_tmp, ti = ++g_tmp;
    Buf ra = expr_buf(c, recv);
    /* Root the receiver and the boxed needle: sp_poly_eq can allocate
       (bigint promotion), so a collection may run mid-loop. */
    buf_printf(b, "({ sp_PolyArray *_t%d = %s; SP_GC_ROOT(_t%d);", trecv, ra.p ? ra.p : "NULL", trecv); free(ra.p);
    buf_puts(b, " "); emit_root_boxed_node(c, argv[0], ta, "", b);
    buf_printf(b, " sp_oint _t%d = sp_oint_nil();", tres);
    buf_printf(b, " for (sp_int _t%d = 0; _t%d < sp_PolyArray_length(_t%d); _t%d++)", ti, ti, trecv, ti);
    buf_printf(b, " if (sp_poly_rb_equal(sp_PolyArray_get(_t%d, _t%d), _t%d)) { _t%d = sp_oint_of(_t%d); break; }",
               trecv, ti, ta, tres, ti);
    buf_puts(b, " ");
    /* A boxed node is consumed as the sp_oint it is (the yield site boxes it
       with sp_box_oint), so the bare oint stays; unwrapping it to sp_int
       there handed the boxer a plain Integer (the Hash site of a yield beside
       an Array site, K-037). */
    if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "_t%d", tres);
    else { oint_open(c, id, TY_INT, b); buf_printf(b, "_t%d", tres); oint_close(c, id, b); }
    buf_puts(b, "; })");
    return 1;
  }
}

/* The Array arms of emit_call_body's chain that run long before
   emit_array_call, each a row of its own stage looked up where its arm sat:
   stage 3 in emit_blockless_enumerator, stage 4 (Array#* with a String) and
   stage 5 (any?/all?/none?/one? with a Class) in emit_call_body. */

/* arr.cycle with no count and no block: an Enumerator over the elements
   (stage 3) */
int emit_op_array_cycle_endless(Compiler *c, const BopCtx *x, Buf *b) {
  /* the to_a the compiler routes an Enumerator's cycle
     through reads the Enumerator where it is made; one over a String's
     handle cycles as it is pulled instead, each round from the String as
     it is then (sp_poly_cycle, sp_Enumerator_cycle_gen) */
  const NodeTable *nt = c->nt;
  int r = x->recv, rr = r >= 0 && nt_kind(nt, r) == NK_CallNode ? nt_ref(nt, r, "receiver") : -1;
  if (rr >= 0 && ((nt_int(nt, r, "made_to_a", 0) && nt_name_is2(nt, r, SYM_TO_A, SYM_ENTRIES) &&
                   repr_as_ty(c, rr) == TY_ENUMERATOR && str_enum_h_made(c)) ||
                  /* ...and so is any Enumerator's, through the hop the analysis routes it
                     by: a generator runs only as far as the cycle is read */
                  enum_hop_enumerator(c, r) >= 0)) {
    buf_puts(b, "sp_poly_cycle(sp_box_obj(");
    emit_expr(c, rr, b);
    buf_puts(b, ", SP_BUILTIN_ENUMERATOR))");
    return 1;
  }
  int obj = comp_cycle_object(c, r);
  if (obj >= 0) {
    buf_puts(b, "sp_poly_cycle("); emit_boxed(c, obj, b); buf_puts(b, ")");
    return 1;
  }
  int tcy = ++g_tmp;
  buf_printf(b, "({ sp_Enumerator *_t%d = sp_Enumerator_new_cycle_endless(", tcy);
  emit_enum_maker_source(c, x->recv, b);   /* (an Integer Range's own, its inspect's) */
  buf_printf(b, "); _t%d->meth = SPL(\"cycle%s\"); _t%d; })", tcy, nt_int(nt, x->id, "nil_count", 0) ? "(nil)" : "", tcy);
  return 1;
}

/* arr.slice_before(pat) / slice_after(pat) with no block -> a materialized
   Enumerator over the groups (stage 3). CRuby's pattern form matches with
   `pattern === element`: the boxed pattern dispatches through
   sp_poly_case_eq (Range cover / Class is_a / Regexp match / value
   equality, #2847). A Proc pattern would need a stored-proc call per element
   and stays a loud reject. */
int emit_op_array_slice_groups(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  refuse_from_plan(c, x->id, CRF_CALL_SHAPE, "refuse-call-shape");
  buf_printf(b, "sp_enum_size_nil(sp_Enumerator_new_from_items(sp_poly_slice_groups(");
  emit_boxed(c, x->recv, b); buf_puts(b, ", ");
  emit_boxed(c, argv[0], b);
  buf_printf(b, ", %d)))", sp_streq(x->name, "slice_after") ? 1 : 0);
  return 1;
}

/* Array#* (join): arr * sep_str -> the elements joined by the separator
   (stage 4); the receiver is held across the separator */
int emit_op_array_join_str(Compiler *c, const BopCtx *x, Buf *b) {
  TyKind rt = x->rt;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  const char *k = repr_array_cname(rt);
  if (!k) k = "Str";
  /* (boxed where the program reopens a builtin's #to_s, as join is) */
  int disp = (rt == TY_INT_ARRAY || rt == TY_FLOAT_ARRAY) && builtin_display_any(c);
  Buf rb;
  int ch = hold_recv_open(c, x->recv, disp ? TY_POLY : rt, b, &rb);
  if (disp) buf_printf(b, "sp_poly_join(%s, ", rb.p);
  else buf_printf(b, "sp_%sArray_join(%s, ", k, rb.p);
  free(rb.p);
  emit_expr(c, argv[0], b); buf_puts(b, ")");
  if (ch) buf_puts(b, "; })");
  return 1;
}

/* any?/all?/none?/one?(Class) over an array: Class === element membership
   (the value-argument arms compare ==), stage 5. Walks the boxed elements so
   every array kind is covered. The receiver is rooted for the walk: a
   method's return or a chain is held by nothing else, and a collection
   during the loop handed its slot on, so the elements it read were another
   object's. */
int emit_op_array_pred_class(Compiler *c, const BopCtx *x, Buf *b) {
  const char *name = x->name;
  const QuantArm *qa = quant_arm_find(name);
  if (!qa) return 0;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* (a class's own self.=== this call cannot run is refused, never answered by is_a?) */
  if (class_value_eqq_uncalled(c, argv[0], x->id))
    unsupported_feature(c, x->id, "a quantifier given a class whose own self.=== it cannot call (a yielding one, "
                                  "parameters one value does not bind, or one the call may run before, or after another self.===)");
  int ta = ++g_tmp, tc2 = ++g_tmp, tn = ++g_tmp, tcnt = ++g_tmp, ti = ++g_tmp;
  buf_puts(b, "({ "); ta = hold_operand(c, x->recv, TY_POLY, 1, ta, 1, " ", b);
  buf_printf(b, "sp_Class _t%d = ", tc2); emit_expr(c, argv[0], b);
  buf_puts(b, "; "); emit_poly_iter_obj_reject(c, x->id, ta, name, b);
  emit_poly_iter_obj_normalize(c, x->id, ta, b);
  buf_printf(b, "sp_poly_iter_check(_t%d, \"%s\"); ", ta, name);
  /* the walk of emit_poly_quantifier_walk (sp_poly_iter_walk) */
  { int tw = ++g_tmp;
    emit_root_rbvalf(b, tw, " ", "sp_poly_iter_walk(_t%d)", ta);
    ta = tw; }
  /* (and its stop where the answer is settled) */
  char go[64];
  if (qa->kind == QK_ALL) snprintf(go, sizeof go, "_t%d == _t%d", tcnt, tn);
  else snprintf(go, sizeof go, "_t%d < %d", tcnt, qa->str_limit);
  /* `Klass === element`: a class's own class method `===` answers first (sp_poly_case_eq asks
     sp_cmeth_eqq_hook), as a `when Klass` and grep ask it; else the is_a? test */
  const char *test = class_value_may_own_eqq(c, argv[0]) ? "sp_poly_case_eq(sp_box_class(_t%d), sp_poly_each_elem(_t%d, _t%d))"
                                                       : NULL;
  buf_printf(b, "sp_int _t%d = 0; sp_int _t%d = 0;"
                " for (sp_int _t%d = 0; %s && _t%d < sp_poly_arr_len_ex(_t%d); _t%d = ++_t%d) if (",
             tn, tcnt, ti, go, ti, ta, ti, tn);
  if (test) buf_printf(b, test, tc2, ta, ti);
  else buf_printf(b, "sp_poly_is_a(sp_poly_each_elem(_t%d, _t%d), _t%d)", ta, ti, tc2);
  buf_printf(b, ") _t%d++; ", tcnt);
  if (an_program_sees_close(c)) buf_printf(b, "sp_poly_walk_close(_t%d); ", ta);
  if (qa->kind == QK_ALL) buf_printf(b, "_t%d == _t%d; })", tcnt, tn);
  else buf_printf(b, "_t%d %s; })", tcnt, qa->cmp_op);
  return 1;
}

/* `boxed << x` dispatched at run time from receiver temp _t<t> with the boxed
   argument text arg: sp_poly_shl, which knows the builtin values and the user
   classes, after an arm for each native class the box can hold (any the
   program makes, where the walk cannot bound the box) whose binding takes
   `<<` (StringIO#<<, as its typed receiver calls it), answering the
   receiver */
void emit_poly_shl_call(Compiler *c, int id, const int *argv, int t, const char *arg, Buf *b) {
  int nk = 0, ta = -1, tr = -1;
  const int *ks = poly_recv_classes(c, id, &nk);
  TyKind aty = TY_POLY;
  Buf arms; memset(&arms, 0, sizeof arms);
  for (int i = 0; i < (ks ? nk : c->nclasses); i++) {
    int k = ks ? ks[i] : i;
    Buf cb; TyKind mret;
    /* (a reopening's own `<<` is sp_poly_shl's user arm) */
    if (k < 0 || k >= c->nclasses || !c->classes[k].is_native_class || !c->classes[k].instantiated ||
        cplan_has_method(c, id, k, "<<", CT_METHODS))
      continue;
    if (ta < 0) { ta = ++g_tmp; tr = ++g_tmp; }
    if (!poly_native_arm_call(c, k, "<<", 1, argv, &ta, &aty, NULL, t, &cb, &mret, NULL)) continue;
    buf_printf(&arms, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) { %s; _t%d = _t%d; }\nelse ", t, t, k, cb.p, tr, t);
    free(cb.p);
  }
  /* (a `<<` a subclass of String, Array or Hash defines: its method first,
     sp_poly_bsub_op; a super into the builtin's runs the builtin helper) */
  char fn[64];
  if (cplan_builtin_call(c, id)) snprintf(fn, sizeof fn, "sp_poly_shl_builtin(");
  else if (bsub_op_call(c, id, "<<")) snprintf(fn, sizeof fn, "sp_poly_bsub_op(\"<<\", sp_poly_shl, ");
  else snprintf(fn, sizeof fn, "sp_poly_shl(");
  if (arms.p) buf_printf(b, "({ sp_RbVal _t%d = %s; sp_RbVal _t%d; %s_t%d = %s_t%d, _t%d); _t%d; })",
                         ta, arg, tr, arms.p, tr, fn, t, ta, tr);
  else buf_printf(b, "%s_t%d, %s)", fn, t, arg);
  free(arms.p);
}

/* A value position and a statement have different receiver lifetime
   rules, but adapt exactly the same payload. Splat expansion is separate. */
void emit_array_push_arg(Compiler *c, Buf *b, TyKind rt, const char *recv, int arg) {
  ArrayPushPlan p = repr_array_push(rt, repr_of(c, arg));
  Buf v = {0};
  switch (p.input) {
    case AP_BOX:
    case AP_CHECK:
      emit_boxed(c, arg, &v);
      break;
    case AP_OPTIONAL:
      emit_oint_expr(c, arg, p.element, &v);
      break;
    case AP_UNRESOLVED:
      if (ty_is_int_or_float(p.element)) {
        if (call_answers_no_value(c, arg) || call_never_returns(c, arg) ||
            boxed_dispatch_no_value(c, nt_paren_single(c->nt, arg))) {
          buf_puts(&v, "((void)(");
          emit_expr_for_effect(c, arg, &v);
          buf_printf(&v, "), %s)", oint_nil(p.element));
        } else {
          emit_oint_expr(c, arg, p.element, &v);
        }
        break;
      }
      if (p.element == TY_STRING) {
        emit_unresolved_into(c, arg, repr_rendered(c, TY_STRING, 1), &v);
        break;
      }
      /* fall through for any other typed array */
    case AP_HOLD: {
      Buf raw = {0};
      if (p.input == AP_UNRESOLVED) emit_unresolved_coerced(c, arg, p.element, &raw);
      else if (emit_typed_elem_coerce(c, arg, rt, "an Array push", &raw)) {
        v = raw;
        break;
      }
      emit_typed_elem_hold(c, arg, rt, raw.p ? raw.p : "", &v);
      free(raw.p);
      break;
    }
  }
  emit_array_push_call(b, p, recv, v.p ? v.p : "");
  free(v.p);
}

/* `x & y` (or | ^ << >>) on a boxed x where the program gives a builtin's class the operator: the class dispatch, which
   finds it. Two Integers whose class keeps its own take the runtime's helper fn (`tail` ends its arguments) first, as
   in a program that redefines nothing. Answers 0 where the dispatch takes no such call, having written nothing. */
static int emit_reopened_bit_op(Compiler *c, int id, const char *name, int recv, int arg, const char *fn, const char *tail, Buf *b) {
  Repr ar = repr_of(c, arg);
  int boxed = ar.kind == RK_BOXED;
  if (nt_kind(c->nt, arg) == NK_SplatNode || repr_of(c, id).kind != RK_BOXED || !(boxed || (ar.as_ty == TY_INT && ar.kind != RK_OPT && !repr_has_opt(c, arg))) ||
      cplan_core_method(c, id, CORE_INTEGER, name) >= 0) return emit_poly_method_dispatch(c, id, b);
  /* (what the operands hoist goes ahead of the statement only once the dispatch has taken the call) */
  Buf opre = {0}, pre = {0}, call = {0}, ops = {0};
  int ta = ++g_tmp, tb = ++g_tmp;
  Buf *sv = g_pre;
  g_pre = &opre;
  emit_root_boxed_node(c, recv, ta, " ", &ops);
  if (boxed) emit_root_boxed_node(c, arg, tb, " ", &ops);
  else { buf_printf(&ops, "sp_int _t%d = ", tb); emit_expr(c, arg, &ops); buf_puts(&ops, "; "); }
  g_pre = &pre;
  int mark = view_bind_temp(recv, ta);
  view_bind_temp(arg, tb);
  int done = emit_poly_method_dispatch(c, id, &call);
  view_unbind(mark);
  g_pre = sv;
  if (done) {
    if (opre.p && sv) buf_puts(sv, opre.p);
    buf_printf(b, "({ %ssp_RbVal _t%d; if (SP_LIKELY(_t%d.tag == SP_TAG_INT", ops.p ? ops.p : "", ++g_tmp, ta);
    int tr = g_tmp;
    if (boxed) buf_printf(b, " && _t%d.tag == SP_TAG_INT", tb);
    buf_printf(b, ")) _t%d = %s(_t%d, %s_t%d%s%s); else { %s_t%d = %s; } _t%d; })", tr, fn, ta, boxed ? "" : "sp_box_int(", tb,
               boxed ? "" : ")", tail, pre.p ? pre.p : "", tr, call.p ? call.p : "sp_box_nil()", tr);
  }
  free(opre.p); free(pre.p); free(call.p); free(ops.p);
  return done;
}

/* << and push on a poly or array receiver, a splat into an Array mutator, and their poly element stores */
int emit_call_append_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  enum { PAPP_SHL = 1, PAPP_BITOP, PAPP_SETOP, PAPP_SHR };
  static const CallArmRow k_poly_append_arms[] = {
    { "<<",           PAPP_SHL,   1,  1, NULL, 0 },
    { "&",            PAPP_BITOP, 1,  1, NULL, 0 },
    { "|",            PAPP_BITOP, 1,  1, NULL, 1 },
    { "^",            PAPP_BITOP, 1,  1, NULL, 2 },
    { "intersection", PAPP_SETOP, 1, -1, NULL, 0 },
    { "union",        PAPP_SETOP, 1, -1, NULL, 1 },
    { "difference",   PAPP_SETOP, 1, -1, NULL, 2 },
    { ">>",           PAPP_SHR,   1,  1, NULL, 0 },
  };
  if (recv >= 0 && repr_of(c, recv).kind == RK_BOXED) {
    const CallArmRow *arm = CALL_ARM_FIND(k_poly_append_arms, name, argc);
    /* (an operator the program gives a builtin's class, Integer's or true's, is the class dispatch's to find: the
       runtime's helpers ask the program's own classes alone) */
    if (arm && arm->op != PAPP_SETOP && !g_arm.builtin_arm && !cplan_builtin_call(c, id) && cplan_builtin_reopened_defines(c, name)) {
      static const char *const tails[] = { ", 0", ", 1", ", 2" };
      const char *fn = arm->op == PAPP_SHL ? "sp_poly_shl" : arm->op == PAPP_SHR ? "sp_poly_shr" : "sp_poly_bitop";
      if (emit_reopened_bit_op(c, id, name, recv, argv[0], fn, arm->op == PAPP_BITOP ? tails[arm->flag] : "", b)) return 1;
    }
    if (arm) {
      switch (arm->op) {
      case PAPP_SHL: {
        if (emit_poly_reopened_binop(c, id, name, recv, argv[0], b)) { c->args_in_call = recv; return 1; }
        /* `poly_val << x`: runtime dispatch via sp_poly_shl. For an array receiver it
           appends and returns the (same) array; for an integer it returns the shifted
           value. Use sp_poly_shl's RESULT -- returning the receiver would discard the
           shift (e.g. peek16's `hi << 8`).
           The hoisted receiver is rooted across its argument and the dispatch:
           sp_poly_shl can reach a user-defined <<, which can reassign the slot
           the receiver was read from. Boxed Strings are mutable sp_String* handles
           (SP_BUILTIN_STRBUF), so builtin String#<< mutates in place and returns
           the receiver, and a reopened String#<< must not overwrite the receiver
           slot with its return value. */
        int se = 0;
        int t = poly_binop_recv_temp(c, recv, argv[0], b, &se);
        Buf ab; memset(&ab, 0, sizeof ab);
        emit_boxed(c, argv[0], &ab);
        emit_poly_shl_call(c, id, argv, t, ab.p, b);
        free(ab.p);
        buf_puts(b, se ? "; })" : "");
        c->args_in_call = recv;
        return 1;
      }
      case PAPP_BITOP: {
        if (emit_poly_reopened_binop(c, id, name, recv, argv[0], b)) { c->args_in_call = recv; return 1; }
        /* & | ^ dispatch on the runtime tag (nil/bool are boolean ops, ints bitwise; #2401).
           The hoisted receiver is rooted across its argument and the dispatch:
           a heap receiver (an array, a Bignum, a user object whose own operator
           sp_poly_bitop reaches) is held by nothing else while the argument runs. */
        int se = 0;
        int t = poly_binop_recv_temp(c, recv, argv[0], b, &se);
        /* (an operator a subclass of String, Array or Hash defines: its method
           first, sp_poly_bsub_bitop) */
        buf_printf(b, "%s(_t%d, ", bsub_op_call(c, id, name) ? "sp_poly_bsub_bitop" : "sp_poly_bitop", t);
        emit_boxed(c, argv[0], b);
        buf_printf(b, ", %d)%s", arm->flag, se ? "; })" : "");
        c->args_in_call = recv;
        return 1;
      }
      case PAPP_SETOP: {
        /* poly.difference / union / intersection: the named forms of - | & over
           one or more arrays, folded left to right, for an Array receiver only --
           another kind's - or | is no set operation, and it has no such method */
        if (user_defines_or_reads(c, name)) break;
        int splat = nt_argv_has_splat(nt, argv, argc);
        if (splat && setop_splat_args(c, argv, argc)) {
          int t = ++g_tmp, tr = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, recv, b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);"
                        " if (!(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)))"
                        " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));"
                        " sp_PolyArray *_t%d = sp_poly_to_poly_array(_t%d); SP_GC_ROOT(_t%d); ",
                     t, t, t, name, t, tr, t, tr);
          emit_setop_splat_fold(c, argv, argc, name, tr, b);
          buf_printf(b, " sp_box_poly_array(_t%d); })", tr);
          return 1;
        }
        if (!splat) {
          int t = ++g_tmp;
          buf_puts(b, "({ "); emit_root_boxed_node(c, recv, t, " ", b);
          buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id))) sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));", t, t, name, t);
          for (int a = 0; a < argc; a++) {
            if (arm->flag == 2) buf_printf(b, " _t%d = sp_poly_sub(_t%d, ", t, t);
            else buf_printf(b, " _t%d = sp_poly_bitop(_t%d, ", t, t);
            emit_boxed(c, argv[a], b);
            if (arm->flag == 2) buf_puts(b, ");");
            else buf_printf(b, ", %d);", arm->flag);
          }
          buf_printf(b, " _t%d; })", t);
          return 1;
        }
        break;
      }
      case PAPP_SHR: {
        if (emit_poly_reopened_binop(c, id, name, recv, argv[0], b)) { c->args_in_call = recv; return 1; }
        /* `poly >> n`: through sp_poly_shr, which keeps a bignum receiver in bignum
           space. Truncating to int64 here made a positive value past 2^63 negative,
           turning the shift arithmetic and diverging a masked xorshift from CRuby for
           good (#3371). sp_poly_shr also carries the Proc#>> composition arm. */
        int se = 0;
        int t = poly_binop_recv_temp(c, recv, argv[0], b, &se);
        buf_printf(b, "sp_poly_shr(_t%d, ", t);
        emit_boxed(c, argv[0], b);
        buf_puts(b, se ? "); })" : ")");
        c->args_in_call = recv;
        return 1;
      }
      }
    }
  }

  /* `arr << x` / push / append in value position: mutate, then yield the array
     (statement position is handled earlier by emit_array_mutate_stmt). */
  if (recv >= 0 && emit_array_splat_mutator(c, id, b)) return 1;
  if (recv >= 0 && emit_ptr_array_concat(c, id, recv, name, argv, argc, b)) return 1;
  TyKind art = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN;
  ArrayPushKind push = cplan_array_push(c, id, art);
  if (push != CP_PUSH_NONE) {
    /* A narrowed pointer array (int-array-array): push the element pointer
       (an sp_IntArray*) directly into the sp_PtrArray, no boxing. */
    if (ty_is_ptr_array(art)) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_PtrArray *_t%d = ", t);
      if (push_recv_in_slot(c, recv, argc, argv, art)) { emit_expr(c, recv, b); buf_puts(b, "; "); }
      else emit_recv_rooted(c, recv, t, art, b);
      for (int a = 0; a < argc; a++) {
        buf_printf(b, "sp_PtrArray_push(_t%d, ", t); emit_expr(c, argv[a], b); buf_puts(b, "); ");
      }
      buf_printf(b, "_t%d; })", t);
      return 1;
    }
    if (push == CP_PUSH_SPECIAL && an_push_widens_fresh(c, id)) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = ", t);
      emit_fresh_lift_recv(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", t);
      /* a splat gives a count known only at run time: the arguments are gathered first */
      if (nt_argv_has_splat(nt, argv, argc)) {
        int ta = ++g_tmp;
        emit_splat_args(c, ta, 0, argc, argv, b);
        buf_printf(b, "if (_t%d->frozen) sp_raise_frozen_array_at(_t%d, SP_BUILTIN_POLY_ARRAY); ", t, t);
        buf_printf(b, "sp_PolyArray_concat_into(_t%d, sp_box_poly_array(_t%d)); _t%d; })", t, ta, t);
        return 1;
      }
      /* every argument runs before a frozen receiver raises, as in CRuby */
      int vbase = g_tmp + 1; g_tmp += argc;
      for (int a = 0; a < argc; a++) {
        emit_root_boxed_node(c, argv[a], vbase + a, " ", b);
      }
      for (int a = 0; a < argc; a++) buf_printf(b, "sp_PolyArray_push(_t%d, _t%d); ", t, vbase + a);
      buf_printf(b, "_t%d; })", t);
      return 1;
    }
    if (push == CP_PUSH_LIFT_LITERAL) {
      int en = 0;
      const int *els = nt_arr(nt, recv, "elements", &en);
      int t = ++g_tmp;
      buf_puts(b, "({ ");
      /* the fresh array is held by nothing else while the boxed elements
         and arguments run, so it is rooted, as the array-literal emitters
         root theirs */
      emit_root_new(b, "sp_PolyArray", t, " ");
      for (int j = 0; j < en; j++) {
        /* a splat element (`[*a]`) spreads its items, as the literal would */
        if (emit_poly_concat_splat(c, t, els[j], b)) { buf_puts(b, " "); continue; }
        Buf el; memset(&el, 0, sizeof el);
        emit_boxed(c, els[j], &el);
        buf_printf(b, "sp_PolyArray_push(_t%d, %s); ", t, el.p ? el.p : "sp_box_nil()");
        free(el.p);
      }
      for (int a = 0; a < argc; a++) {
        buf_printf(b, "sp_PolyArray_push(_t%d, ", t);
        emit_boxed(c, argv[a], b);
        buf_puts(b, "); ");
      }
      buf_printf(b, "_t%d; })", t);
      return 1;
    }
    int t = ++g_tmp;
    buf_puts(b, "({ ");
    emit_ctype(c, art, b); buf_printf(b, " _t%d = ", t);
    /* The receiver sits in `_tN`, which is not a root, while the arguments
       run. A fresh array from a call is held by nothing else; a local or an
       ivar is held by its slot, but only until an argument overwrites the
       slot, which an argument that writes a variable or runs user code can
       do. So `_tN` is rooted, as the hoisting arms in codegen_call_recv.c
       root theirs, unless the receiver is a slot read and every argument
       keeps the slot (push_recv_in_slot above). The pointer-array form
       above follows the same rule. */
    if (push_recv_in_slot(c, recv, argc, argv, art)) { emit_expr(c, recv, b); buf_puts(b, "; "); }
    else emit_recv_rooted(c, recv, t, art, b);
    char saved[32];
    snprintf(saved, sizeof saved, "_t%d", t);
    for (int a = 0; a < argc; a++) {
      emit_array_push_arg(c, b, art, saved, argv[a]);
      buf_puts(b, "; ");
    }
    /* a nil mixed Array took none of the pushes: it raises, under the name
       as written, once every argument has run */
    if (art == TY_POLY_ARRAY && !recv_never_nil(c, recv))
      buf_printf(b, "if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); ", t, name);
    buf_printf(b, "_t%d; })", t);
    return 1;
  }
  return 0;
}

/* an element store in expression position, answering the stored value: Fiber[:k] = v, and h[k] = v / a[i] = v */
int emit_call_store_value_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  /* (and a Hash's store, which the analysis leaves as written where it carries a `&` argument, `h.store(k, v, &f)`,
     where no reopening owns the name and no edit anywhere hides it: the argument runs ahead of the store below) */
  int hash_store = name && sp_streq(name, "store") && ty_is_hash(rt) && recv >= 0 &&
                   nt_ref(nt, id, "block") >= 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode &&
                   an_reopen_owner(c, id, CORE_HASH) < 0 && !elab_method_may_be_hidden(c, name, 0);
  if ((!is_index_assign(name) && !hash_store) || argc != 2 || recv < 0) return 0;
  /* Fiber[:k] = v (expression form) */
  if (fiber_storage_recv(c, nt, recv)) {
    Repr fvtr = repr_of(c, argv[1]);
    TyKind fvt = fvtr.as_ty;
    /* Fiber storage is poly-valued. A nil/void/untyped value has no scalar
       C slot -- carry it boxed (`void _t = nil` is otherwise a type error). */
    int fval_poly = (fvtr.kind == RK_BOXED || ty_is_nil_void_or_unknown(fvt));
    int tf = ++g_tmp;
    buf_puts(b, "({ ");
    emit_ctype(c, fval_poly ? TY_POLY : fvt, b);
    buf_printf(b, " _t%d = ", tf);
    if (fval_poly) emit_boxed(c, argv[1], b);
    else emit_expr(c, argv[1], b);
    buf_puts(b, "; sp_Fiber_storage_set(sp_fiber_current, ");
    emit_fiber_storage_key(c, argv[0], b);
    buf_puts(b, ", ");
    if (!fval_poly) {
      char tfs[32]; snprintf(tfs, sizeof tfs, "_t%d", tf);
      emit_boxed_text(c, fvt, tfs, b);
    }
    else buf_printf(b, "_t%d", tf);
    buf_puts(b, "); ");
    /* (the value in the call's own form: one its slot typed, `[]` beside a typed arm, is not a box there) */
    Repr ar = repr_of(c, id);
    if (fval_poly && ar.kind != RK_BOXED && !ty_is_nil_void_or_unknown(ar.as_ty)) {
      char tfs[32]; snprintf(tfs, sizeof tfs, "_t%d", tf);
      emit_unbox_repr(c, ar, tfs, b);
    }
    else buf_printf(b, "_t%d", tf);
    buf_puts(b, "; })");
    return 1;
  }

  /* `[]=` in expression position: mutate and return the assigned value.
     Ruby's `(h[k] = v)` and `(a[i] = v)` evaluate to v. */
  {
    Repr vr = repr_of(c, argv[1]);
    TyKind vt = vr.as_ty;
    if (ty_is_hash(rt)) {
      const char *hn = ty_hash_cname(rt);
      if (hn) {
        int tv = ++g_tmp;
        int is_poly_hash = (rt == TY_SYM_POLY_HASH || rt == TY_STR_POLY_HASH || rt == TY_POLY_POLY_HASH);
        TyKind hvt = ty_hash_val(rt);
        /* A poly value into a typed-value hash (e.g. a String? guarded non-nil
           stored into a Hash[String, String]): unbox to the value type. */
        int unbox_poly_val = (!is_poly_hash && vr.kind == RK_BOXED &&
                              (hvt == TY_STRING || hvt == TY_INT || hvt == TY_FLOAT));
        /* An UNRESOLVED rhs (a NameError/NoMethodError raise token, emitted
           as a diverging sp_RbVal expression) into a typed-value hash:
           declare the temp with the slot's type and coerce the token, so the
           set argument and the expression's own value typecheck. The raise
           fires before either is read (#3256). */
        int coerce_unknown_val = (!is_poly_hash && vt == TY_UNKNOWN &&
                                  (hvt == TY_STRING || hvt == TY_INT || hvt == TY_FLOAT));
        /* a value that can be nil into an Integer-valued typed hash: held as
           its oint and stored with its nil (_oset, DESIGN.md D3b-ii); the
           expression answers it in the form node_is_oint gives the store */
        int voset = !is_poly_hash && hvt == TY_INT && !unbox_poly_val &&
                    (nt_kind(c->nt, argv[1]) == NK_NilNode || repr_has_opt(c, argv[1]));
        /* ...and a boxed one, which may hold nil at run time: unboxed with its
           nil, and the expression answers it boxed again */
        int vboxo = unbox_poly_val && hvt == TY_INT;
        /* ...and one that can be nil into a Hash of boxed values: held as
           its oint, boxed with its nil (a Float parameter that holds one) */
        TyKind vpt = ty_is_int_or_float(vt) ? vt : TY_UNKNOWN;
        int vpolyo = is_poly_hash && vpt != TY_UNKNOWN && repr_has_opt(c, argv[1]);
        buf_puts(b, "({ ");
        /* A receiver or a key that can allocate goes into a temp ahead of the
           value, in Ruby's order; the receiver is rooted when the key or the
           value can drop the hash, and the key when it can allocate, as the
           statement form roots them. */
        int tr = -1, tk = -1;
        TyKind held_key = TY_UNKNOWN;
        /* (a store's `&` argument runs after the key and the value, ahead of the store: the key is held when it
           runs code) */
        int sblk = hash_store ? nt_ref(c->nt, id, "block") : -1;
        if (sblk >= 0 && nt_kind(c->nt, sblk) != NK_BlockArgumentNode) sblk = -1;
        int sfe = sblk >= 0 ? nt_ref(c->nt, sblk, "expression") : -1;
        if (hash_store_must_hold(c, rt, recv, argv[0], argv[1]) || op_order_of(c, id) ||
            (sfe >= 0 && !order_operand_inert(c, id, sfe, 0))) {
          tr = ++g_tmp; tk = ++g_tmp;
          emit_captured_init(c, CE_EXPR, recv, c_type_name(rt), tr, b);
          emit_index_recv_root(c, rt, id, recv, argv, 2, tr, 0, b);
          held_key = hold_hash_store_key(c, argv[0], rt, tk, b);
        }
        /* For poly hashes with scalar values, store the scalar and box it for the hash call.
           A nil/void rhs (`return @cache[k] = nil`) has no C storage type --
           emit_ctype would print `void` -- so hold it boxed. */
        TyKind vt_eff = (ty_is_nil_or_void(vt)) ? TY_POLY : vt;
        TyKind decl_type = unbox_poly_val ? hvt
                         : coerce_unknown_val ? hvt
                         : (is_poly_hash && !ty_is_untyped(vt_eff)) ? vt_eff
                         : (vt_eff != TY_UNKNOWN ? vt_eff : TY_POLY);
        /* a String into a Hash of String values is held as its handle
           (elem_held, emit_typed_elem_value), the temp built ahead of the
           store; the expression answers it in the face it is typed */
        int vheld = typed_elem_is_handle(rt) && !coerce_unknown_val;
        if (vheld) decl_type = TY_STRING;
        /* When the slot is poly but the rhs has no type yet (e.g. `{}`),
           emit a boxed value so the sp_RbVal temp initialises correctly. */
        Buf vpre = {0}, value = {0}, *saved_pre = cg_pre_capture(&vpre);
        if (vpolyo) emit_oint_expr(c, argv[1], vpt, &value);
        else if (voset) emit_oint_expr(c, argv[1], TY_INT, &value);
        else if (vboxo) { buf_puts(&value, "sp_poly_hval_oi("); emit_expr(c, argv[1], &value); buf_puts(&value, ")"); }
        else if (vheld) emit_typed_elem_value(c, argv[1], rt, &value);
        else if (unbox_poly_val) {
          const char *fn = hvt == TY_INT ? "sp_poly_hval_i" : "sp_poly_hval_f";
          buf_printf(&value, "%s(", fn); emit_expr(c, argv[1], &value); buf_puts(&value, ")");
        }
        else if (coerce_unknown_val) emit_unresolved_coerced(c, argv[1], hvt, &value);
        else if (decl_type == TY_POLY) emit_boxed(c, argv[1], &value);
        else emit_expr_face(c, argv[1], decl_type, &value);
        cg_pre_restore(saved_pre);
        buf_drain_to(&vpre, b);
        if (vpolyo) buf_puts(b, oint_ctype(vpt));
        else if (voset || vboxo) buf_puts(b, "sp_oint"); else emit_repr_ctype(c, repr_rendered(c, decl_type, vheld), b);
        buf_printf(b, " _t%d = ", tv);
        buf_drain_to(&value, b);
        buf_puts(b, "; ");
        if (!voset && !vboxo && !vpolyo) {
          emit_gc_root_tmp_h(c, decl_type, vheld, tv, b); buf_puts(b, " ");
        }
        if (sblk >= 0) { emit_block_arg_check_staged(c, id, b); buf_puts(b, " "); }
        /* (nil has no []=: NoMethodError once the key and the value have run) */
        if (!recv_never_nil(c, recv)) {
          const char *wn = nt_str(c->nt, id, "written_name");
          buf_puts(b, "if (SP_UNLIKELY(!"); emit_node_or_tmp(c, recv, tr, b);
          buf_printf(b, ")) sp_nil_recv(\"%s\"); ", wn && sp_streq(wn, "store") ? "store" : "[]=");
        }
        buf_puts(b, "if (sp_gc_is_frozen("); emit_node_or_tmp(c, recv, tr, b);
        buf_puts(b, ")) sp_raise_frozen_hash_at("); emit_node_or_tmp(c, recv, tr, b); buf_printf(b, ", %s); ", hash_box_cls(rt));
        buf_printf(b, "sp_%sHash_%s%s(", hn, voset || vboxo ? "oset" : "set", voset || vboxo ? "" : typed_elem_store_sfx(rt));
        emit_node_or_tmp(c, recv, tr, b); buf_puts(b, ", ");
        if (tk >= 0) emit_held_hash_store_key(rt, held_key, tk, b);
        else emit_hash_store_key(c, argv[0], rt, b);  /* unbox a poly key to the hash's key type */
        buf_puts(b, ", ");
        char tvn[32]; snprintf(tvn, sizeof tvn, "_t%d", tv);
        if (voset || vboxo) {
          buf_printf(b, "_t%d); ", tv);
          if (vboxo) buf_printf(b, "sp_box_oint(_t%d); })", tv);
          else if (repr_opt_producer(c, id)) buf_printf(b, "_t%d; })", tv);
          else buf_printf(b, "sp_oint_arg(_t%d); })", tv);
          return 1;
        }
        if (vpolyo) {
          buf_printf(b, "%s(_t%d)); %s(_t%d); })", oint_box(vpt), tv, oint_box(vpt), tv);
          return 1;
        }
        if (is_poly_hash && decl_type != TY_POLY) {
          emit_boxed_text(c, decl_type, tvn, b);
        }
        else if (vheld) buf_puts(b, tvn);
        /* A diverging unresolved value still needs a well-typed store. */
        else if (typed_elem_is_handle(rt)) emit_typed_elem_hold(c, argv[1], rt, tvn, b);
        else if (g_promote_mode && hvt == TY_INT && decl_type == TY_BIGINT)
          buf_printf(b, "sp_poly_hval_i(sp_box_bigint(%s))", tvn);
        else if (!is_poly_hash) emit_coerce_text(c, argv[1], decl_type, hvt, CO_HOLD, tvn, "a Hash element store", b);
        else buf_printf(b, "_t%d", tv);
        /* For poly-hash receivers the expression returns the boxed value
           (sp_RbVal); for typed-hash receivers return the raw typed value. */
        if (is_poly_hash) {
          buf_puts(b, "); ");
          if (decl_type == TY_POLY) buf_printf(b, "_t%d; })", tv);
          else { Buf _bx; memset(&_bx, 0, sizeof _bx); emit_boxed_text(c, decl_type, tvn, &_bx); buf_printf(b, "%s; })", _bx.p ? _bx.p : tvn); free(_bx.p); }
        }
        else if (unbox_poly_val) {
          /* value was poly (the `[]=` expression's value type); box the
             unboxed temp back so the expression result stays poly. */
          buf_puts(b, "); "); emit_boxed_repr(c, repr_rendered(c, hvt, vheld), tvn, b); buf_puts(b, "; })");
        }
        /* (one representation: a value held as the handle answers the
           String the expression is typed as) */
        else if (vheld && !native_handle_wanted(c, id) && repr_as_ty(c, id) == TY_STRING) {
          buf_printf(b, "); sp_strbuf_read(_t%d); })", tv);
        }
        else {
          buf_printf(b, "); _t%d; })", tv);
        }
        return 1;
      }
    }
  }
  return 0;
}
/* Is the untyped receiver `recv` an empty Array: the `[]` literal, or a
   local every write of which is one? Only then does an untyped `sum` have
   the empty answer; an untyped call's value (`big.times` under
   --int-overflow=promote) is no empty literal. */
static int untyped_empty_array(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  recv = nt_paren_single(c->nt, recv);
  if (recv < 0) return 0;
  if (nt_kind(nt, recv) == NK_ArrayNode) {
    int en = 0;
    nt_arr(nt, recv, "elements", &en);
    return en == 0;
  }
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *ln = nt_str(nt, recv, "name");
  Scope *sc = ln ? comp_scope_of(c, recv) : NULL;
  return sc && local_all_writes_empty_array(c, sc, ln);
}


/* shuffle / shuffle! / sample with `random: g`: the draws come from g, where
   the keyword was dropped (sample) or the call refused (shuffle). A typed
   Array, or a boxed receiver, which is checked to be an Array at run time;
   sample also takes a count before the keyword. */
int emit_array_random_kw(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  enum { RKW_SAMPLE = 1, RKW_SHUFFLE, RKW_SHUFFLE_BANG };
  static const CallArmRow k_rkw_arms[] = {
    { "sample",   RKW_SAMPLE,       1, 2, NULL, 0 },
    { "shuffle",  RKW_SHUFFLE,      1, 1, NULL, 0 },
    { "shuffle!", RKW_SHUFFLE_BANG, 1, 1, NULL, 0 },
  };
  if (recv < 0 || !(ty_is_array(rt) || rt == TY_POLY)) return 0;
  if (!unused_block_held_ok(c, id)) return 0;
  const CallArmRow *arm = CALL_ARM_FIND(k_rkw_arms, name, argc);
  if (!arm) return 0;
  int kw = argv[argc - 1];
  if (nt_kind(nt, kw) != NK_KeywordHashNode) return 0;
  if (rt == TY_POLY && cplan_boxed_own_arm(c, name, argc)) return 0;
  int g = struct_kwarg_value(c, kw, "random");
  int nel = 0; nt_arr(nt, kw, "elements", &nel);
  Repr gtr = repr_of(c, g >= 0 ? g : -1);
  TyKind gt = g >= 0 ? gtr.as_ty : TY_UNKNOWN;
  if (g < 0 || nel != 1 || gt == TY_UNKNOWN) return 0;
  /* a boxed receiver answers in the slot the call was given */
  TyKind et = rt == TY_POLY ? repr_as_ty(c, id) : rt;
  int ta = ++g_tmp, tg = ++g_tmp;
  buf_puts(b, "({ "); ta = hold_operand(c, recv, TY_POLY, 1, ta, 1, " ", b);
  if (rt == TY_POLY) buf_printf(b, "sp_poly_ary_chk(_t%d, \"%s\", 0); ", ta, name);
  int tn = -1;
  /* (a block the run gives is converted before the count's to_int and before the generator is asked for its draws,
     as CRuby converts it ahead of the method: both are held as they are until then) */
  int held = nt_ref(nt, id, "block") >= 0, tnv = -1, tgv = -1;
  if (argc == 2) {
    tn = ++g_tmp;
    if (held && nt_kind(nt, argv[0]) != NK_SplatNode && nt_kind(nt, argv[0]) != NK_IntegerNode) tnv = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
    else { buf_printf(b, "sp_int _t%d = ", tn); emit_int_expr(c, argv[0], b); buf_puts(b, "; "); }
  }
  /* (a generator that is no Random: desugar_random_draws) */
  const char *gn = nt_kind(nt, g) == NK_CallNode ? nt_str(nt, g, "name") : NULL;
  const char *draws = gn && sp_streq(gn, "__sp_random_draws") ? "sp_poly_random_draws" : "sp_poly_random_recv";
  int boxed_g = gt != TY_RANDOM || gtr.kind == RK_BOXED;
  if (!boxed_g) { buf_printf(b, "sp_Random *_t%d = ", tg); emit_expr(c, g, b); buf_puts(b, "; "); }
  else if (held) tgv = hold_operand(c, g, TY_POLY, 1, ++g_tmp, 1, " ", b);
  emit_unused_block_held_check(c, id, b);
  if (tnv >= 0) buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk(_t%d); ", tn, tnv);
  if (boxed_g) {
    /* (nothing else is a generator: the NoMethodError, not a draw from the global one) */
    buf_printf(b, "sp_Random *_t%d = %s(", tg, draws);
    if (tgv >= 0) buf_printf(b, "_t%d", tgv); else emit_boxed(c, g, b);
    buf_puts(b, ", \"rand\"); ");
  }
  char call[96];
  switch (arm->op) {
  case RKW_SHUFFLE_BANG:
    buf_printf(b, "sp_poly_shuffle_bang_r(_t%d, _t%d); ", ta, tg);
    snprintf(call, sizeof call, "_t%d", ta);
    emit_unbox_text(c, et, call, b);
    break;
  case RKW_SHUFFLE:
    /* the copy keeps the receiver's array kind; a boxed call's slot is a
       poly array */
    if (rt == TY_POLY) snprintf(call, sizeof call, "sp_box_poly_array(sp_poly_to_a_arr(sp_poly_shuffle_r(_t%d, _t%d)))", ta, tg);
    else snprintf(call, sizeof call, "sp_poly_shuffle_r(_t%d, _t%d)", ta, tg);
    emit_unbox_text(c, et, call, b);
    break;
  case RKW_SAMPLE: {
    if (tn >= 0) snprintf(call, sizeof call, "sp_poly_sample_n_r(_t%d, _t%d, _t%d)", ta, tn, tg);
    else snprintf(call, sizeof call, "sp_poly_sample_r(_t%d, _t%d)", ta, tg);
    TyKind st = rt == TY_POLY ? et : repr_as_ty(c, id);
    if (st == TY_POLY) buf_puts(b, call);
    /* an element that can be nil (an empty receiver's sample) answers its
       oint where the call is one */
    else if (oint_kind(st) && repr_opt_producer(c, id)) buf_printf(b, "%s(%s)", oint_unbox(st), call);
    else emit_unbox_text(c, st, call, b);
    break;
  }
  }
  buf_puts(b, "; })");
  return 1;
}

/* May a boxed index be a Range: by the form of what is written to it, or by its class facts (an element a send of a
   computed name answers)? */
static int boxed_index_may_be_range(Compiler *c, int node) {
  return index_may_be_range(c, node) || (cls_fact_node(c, node) && cls_fact_may_hold_builtin(c, node, CORE_RANGE));
}
/* `arr[i] = v` whose boxed index may be a Range (boxed_index_may_be_range), and
   whose value both the splice and the element store
   take: a Range splices, anything else stores. Read as an Integer, a Range
   stored at index 0. */
int aset_range_held(Compiler *c, TyKind rt, const int *argv) {
  if (repr_of(c, argv[0]).kind != RK_BOXED || !boxed_index_may_be_range(c, argv[0])) return 0;
  if (rt == TY_POLY_ARRAY) return 1;
  const char *k = array_kind(rt);
  TyKind et = ty_array_elem(rt);
  if (!k || (et != TY_INT && et != TY_FLOAT && et != TY_STRING)) return 0;
  /* a boxed value (promote's Integers) takes the same two arms: the
     splice unboxes it as an element, the store as it stores one */
  if (repr_of(c, argv[1]).kind == RK_BOXED) return 1;
  /* an Integer or Float that can be nil splices and stores with its nil */
  TyKind vt = repr_as_ty(c, argv[1]);
  return vt == et || (vt == TY_NIL && et != TY_STRING);
}
/* The caller has evaluated and rooted the box and tested its tag.
   Range and Regexp use the ordinary representation readers. Strings
   read bytes, and the Array element arm still checks its Integer.
   String#slice! defers its Integer conversion until after frozen? and
   passes the original box instead. */
ViewMark bind_boxed_index_arm(Compiler *c, int node, int temp, TyKind kind) {
  ViewMark mark = view_mark();
  Buf read = {0};
  if (kind == TY_INT) buf_printf(&read, "sp_poly_arg_int_chk(_t%d)", temp);
  else if (kind == TY_STRING) buf_printf(&read, "sp_rbval_string_bytes(_t%d)", temp);
  else {
    char value[32];
    snprintf(value, sizeof value, "_t%d", temp);
    if (kind == TY_REGEX) buf_puts(&read, "(");
    emit_unbox_text(c, kind, value, &read);
    if (kind == TY_REGEX) buf_puts(&read, ")");
  }
  view_bind(node, "%s", read.p);
  free(read.p);
  view_push(c, node, kind);
  return mark;
}

void emit_aset_range_held(Compiler *c, int id, int recv, TyKind rt, const int *argv, Buf *b) {
  buf_puts(b, "({ ");
  int tr = hold_operand(c, recv, rt, 0, ++g_tmp, 1, " ", b);
  int rbind = view_bind_temp(recv, tr);
  /* (what the index or the value writes ahead of itself comes after the receiver, `@a[xs.map { }.first] = v`) */
  int ti = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
  /* A boxed value (promote's Integers), or one that runs code and can be nil: held once, each arm takes it boxed
     and is a statement, and the store answers it as the call is read --
     the two arms' own answers (the splice's sp_RbVal, the store's oint)
     do not meet in one conditional */
  int runs = subtree_has_side_effect(c, argv[1]);
  if (rt != TY_POLY_ARRAY && (repr_of(c, argv[1]).kind == RK_BOXED || (runs && repr_opt_producer(c, argv[1])))) {
    int tv = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, 1, " ", b);
    buf_printf(b, "if ((_t%d = sp_poly_frange_ix(_t%d)).tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE) { (void)", ti, ti, ti);
    ViewMark vv = view_bind_typed_temp(c, argv[1], tv, TY_POLY);
    ViewMark v = bind_boxed_index_arm(c, argv[0], ti, TY_RANGE);
    emit_array_splice(c, id, recv, rt, -1, -1, argv[0], argv[1], b);
    view_unwind(v);
    buf_puts(b, "; }\nelse { (void)");
    v = bind_boxed_index_arm(c, argv[0], ti, TY_INT);
    emit_call_array_arms(c, id, b, c->nt, "[]=", recv, 2, argv, rt);
    view_unwind(v);
    view_unwind(vv);
    view_unbind(rbind);
    buf_puts(b, "; } ");
    Repr ir = repr_of(c, id);
    TyKind et = ty_array_elem(rt), it = ir.as_ty;
    char tn[32]; snprintf(tn, sizeof tn, "_t%d", tv);
    if (oint_kind(et) && repr_opt_producer(c, id)) buf_printf(b, "%s(%s)", oint_unbox(et), tn);
    else if (ir.kind == RK_BOXED || it == TY_UNKNOWN) buf_puts(b, tn);
    else emit_unbox_text(c, it, tn, b);
    buf_puts(b, "; })");
    return;
  }
  /* (a value that runs code runs once, before either arm) */
  ViewMark held = view_mark();
  TyKind vt = repr_as_ty(c, argv[1]);
  if (runs && vt != TY_NIL) {
    /* (into a general Array, boxed where it can be nil) */
    int opt = repr_opt_producer(c, argv[1]);
    int tv = hold_operand(c, argv[1], opt ? TY_POLY : vt, opt, ++g_tmp, 1, " ", b);
    if (opt) view_bind_typed_temp(c, argv[1], tv, TY_POLY);
    else view_bind_temp(argv[1], tv);
  }
  buf_printf(b, "((_t%d = sp_poly_frange_ix(_t%d)).tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE) ? ", ti, ti, ti);
  /* (both arms answer the bytes: the splice the String it stored, the store its argument) */
  ViewMark v = bind_boxed_index_arm(c, argv[0], ti, TY_RANGE);
  emit_array_splice(c, id, recv, rt, -1, -1, argv[0], argv[1], b);
  view_unwind(v);
  buf_puts(b, " : ");
  v = bind_boxed_index_arm(c, argv[0], ti, TY_INT);
  emit_call_array_arms(c, id, b, c->nt, "[]=", recv, 2, argv, rt);
  view_unwind(v);
  view_unwind(held);
  view_unbind(rbind);
  buf_puts(b, "; })");
}

/* `arr.slice!(i)` whose boxed index may be a Range (boxed_index_may_be_range),
   typed boxed (infer_array_call): a Range removes the subarray, anything
   else the element. Read as an Integer, a Range raised TypeError. */
static int slice_bang_range_held(Compiler *c, int id, TyKind rt, int argc, const int *argv) {
  if (argc != 1 || repr_of(c, argv[0]).kind != RK_BOXED || repr_of(c, id).kind != RK_BOXED) return 0;
  TyKind et = ty_array_elem(rt);
  if (rt != TY_POLY_ARRAY && et != TY_INT && et != TY_FLOAT && et != TY_STRING) return 0;
  return boxed_index_may_be_range(c, argv[0]);
}
static void emit_slice_bang_range_held(Compiler *c, int id, int recv, TyKind rt, const int *argv, Buf *b) {
  buf_puts(b, "({ ");
  int tr = hold_operand(c, recv, rt, 0, ++g_tmp, 1, " ", b);
  int rbind = view_bind_temp(recv, tr);
  int ti = ++g_tmp;
  buf_printf(b, "sp_RbVal _t%d = ", ti); emit_expr(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ((_t%d = sp_poly_frange_ix(_t%d)).tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE) ? ", ti, ti, ti, ti);
  Buf ab; memset(&ab, 0, sizeof ab);
  ViewMark v = bind_boxed_index_arm(c, argv[0], ti, TY_RANGE);
  emit_call_array_arms(c, id, &ab, c->nt, "slice!", recv, 1, argv, rt);
  view_unwind(v);
  emit_boxed_text(c, rt, ab.p ? ab.p : "NULL", b);
  free(ab.p); memset(&ab, 0, sizeof ab);
  buf_puts(b, " : ");
  v = bind_boxed_index_arm(c, argv[0], ti, TY_INT);
  /* the row that guards no index kind: the Integer index's row states the
     element, and this branch takes the element's nil beside it (oint_box) */
  if (!emit_builtin_op_unguarded(c, id, recv, rt, "slice!", &ab))
    emit_call_array_arms(c, id, &ab, c->nt, "slice!", recv, 1, argv, rt);
  view_unwind(v);
  view_unbind(rbind);
  TyKind et = ty_array_elem(rt);
  const char *e = ab.p ? ab.p : "";
  if (rt == TY_POLY_ARRAY) buf_puts(b, e);
  else if (et == TY_STRING) buf_printf(b, "sp_box_str_new(%s)", e);
  else buf_printf(b, "%s(%s)", oint_box(et), e);
  free(ab.p);
  buf_puts(b, "; })");
}

/* An Array's or a String's index that is a Float Range (`a[r]`, `a[r] = v`,
   `s.slice!(r)`, `a.values_at(r, 1)`) converts each end with to_int, as
   CRuby does: the call reads it as the Integer Range sp_frange_ix makes of
   it, viewed as one. A program's own method of the name takes the Range as
   it is. A conversion that runs code is hoisted, so the receiver and the
   earlier operands are held before it, and a literal's ends are held for
   the arms that read them; under `&.` it waits for the nil
   guard's re-entry. On success save the mark to unwind to. */
int frange_index_view(Compiler *c, int id, ViewMark *save) {
  enum { FRV_STR = 1, FRV_ARY = 2, FRV_VALS = 4 };
  static const CallArmRow k_frv_arms[] = {
    { "[]",        FRV_STR | FRV_ARY,  0, -1, NULL, 0 },
    { "[]=",       FRV_STR | FRV_ARY,  0, -1, NULL, 0 },
    { "slice",     FRV_STR | FRV_ARY,  0, -1, NULL, 0 },
    { "slice!",    FRV_STR | FRV_ARY,  0, -1, NULL, 0 },
    { "byteslice", FRV_STR,            0, -1, NULL, 0 },
    { "values_at", FRV_ARY | FRV_VALS, 0, -1, NULL, 0 },
  };
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *nm = nt_str(nt, id, "name");
  if (recv < 0 || !nm || sn_guard_pending(c, id)) return 0;
  TyKind rt = repr_as_ty(c, recv);
  int str = ty_is_string(rt);
  if (!str && !ty_is_array(rt)) return 0;
  const CallArmRow *arm = CALL_ARM_FIND(k_frv_arms, nm, 0);
  if (!arm || !(arm->op & (str ? FRV_STR : FRV_ARY))) return 0;
  int vals = (arm->op & FRV_VALS) != 0;
  int argc; const int *argv = nt_call_args(nt, id, &argc);
  int n = vals ? argc : argc >= 1 ? 1 : 0, any = 0;
  for (int i = 0; i < n; i++) any |= repr_as_ty(c, argv[i]) == TY_FLOAT_RANGE;
  if (!any) return 0;
  int ci = comp_core_class(c, str ? CORE_STRING : CORE_ARRAY);
  if (ci >= 0 && cplan_has_method(c, id, ci, nm, 0)) return 0;
  ViewMark mark = view_mark();
  int held = subtree_is_pure_read(c, recv), done = 0;
  for (int i = 0; i < n; i++) {
    if (repr_as_ty(c, argv[i]) != TY_FLOAT_RANGE) continue;
    if (!subtree_is_pure_read(c, argv[i]) && g_pre) {
      if (!held) hold_and_bind_pre(c, recv, 1);
      held = 1;
      for (; done < i; done++)
        if (repr_as_ty(c, argv[done]) != TY_FLOAT_RANGE &&
            (!subtree_is_pure_read(c, argv[done]) || read_rebound_by(c, argv[done], argv[i])))
          hold_and_bind_pre(c, argv[done], 1);
      done = i + 1;
      /* (a literal in parentheses too: `(f(1.5)..f(2.5))` left its ends
         to the C argument order, which runs the last first under gcc) */
      int rn = nt_paren_single(nt, argv[i]);
      if (rn >= 0 && nt_kind(nt, rn) == NK_RangeNode)
        for (int e = 0; e < 2; e++) {
          int x = nt_ref(nt, rn, e ? "right" : "left");
          if (x >= 0 && !subtree_is_pure_read(c, x))
            hold_and_bind_pre(c, x, 1);
        }
    }
    Buf ab = expr_buf(c, argv[i]);
    const char *at = ab.p ? ab.p : "";
    if (subtree_is_pure_read(c, argv[i]) && strlen(at) < ARGOV_TEXT_LEN - 16) view_bind(argv[i], "sp_frange_ix(%s)", at);
    else if (g_pre) {
      int t = ++g_tmp;
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_Range _t%d = sp_frange_ix(%s);\n", t, at);
      view_bind_temp(argv[i], t);
    }
    else { free(ab.p); view_unwind(mark); return 0; }
    free(ab.p);
    view_push(c, argv[i], TY_RANGE);
  }
  *save = mark;
  return 1;
}

/* Keep the original operands until the store checks frozen and converts the
   index. A statement also needs these holds when an Integer index can collect
   and its boxed value would otherwise be evaluated beside it. */
int emit_poly_array_ordered_set(Compiler *c, int recv, const int *argv, int statement, Buf *b) {
  int idx = argv[0], value = argv[1];
  Repr ix = repr_of(c, idx);
  int converts = ix.as_ty != TY_INT || ix.kind == RK_BOXED || node_may_be_nil(c, idx);
  if (!converts && !(statement && operand_allocates_beside(c, idx) &&
                     boxed_operand_allocates_beside(c, value)))
    return 0;

  buf_puts(b, "({ ");
  Buf *saved_pre = g_pre;
  g_pre = b;
  int tr = hold_operand(c, recv, TY_POLY_ARRAY, 0, ++g_tmp, 1, " ", b);
  TyKind optional = repr_opt_kind(c, idx);
  int ti = ++g_tmp;
  if (optional) {
    Buf oi; memset(&oi, 0, sizeof oi);
    emit_oint_expr(c, idx, optional, &oi);
    buf_printf(b, "%s _t%d = %s; ", oint_ctype(optional), ti, oi.p);
    free(oi.p);
  }
  else ti = hold_operand(c, idx, ix.as_ty, ix.kind == RK_BOXED, ti, 1, " ", b);
  int tv = hold_operand(c, value, TY_POLY, 1, ++g_tmp, 1, " ", b);
  if (converts) {
    buf_printf(b, "if (_t%d && _t%d->frozen) sp_raise_frozen_array_at(_t%d, SP_BUILTIN_POLY_ARRAY); ", tr, tr, tr);
    Buf index; memset(&index, 0, sizeof index);
    int bind = view_bind_temp_form(idx, ti, optional);
    emit_int_expr(c, idx, &index);
    view_unbind(bind);
    ti = ++g_tmp;
    buf_printf(b, "sp_int _t%d = %s; ", ti, index.p);
    free(index.p);
  }
  g_pre = saved_pre;
  buf_printf(b, "sp_PolyArray_set(_t%d, _t%d, _t%d); _t%d; })", tr, ti, tv, tv);
  return 1;
}

/* an Array receiver: a store in expression position (a[i] = v, a[i, n] = src, a[range] = src),
   sum and the other methods of an empty literal, then the Array emitters (emit_array_call) */
int emit_call_array_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (emit_array_random_kw(c, id, b, nt, name, recv, argc, argv, rt)) return 1;
  /* `arr[i] = v` in expression position: do the store, evaluate to the rhs
     (Ruby []= returns the assigned value). The statement form is emitted
     elsewhere; this covers rvalue chains like `b = arr[i] = v`. */
  if (recv >= 0 && ty_is_array(rt)) {
    enum { AAR_ASET = 1, AAR_SLICE_BANG };
    static const CallArmRow k_aar_arms[] = {
      { "[]=",    AAR_ASET,       2, 3, NULL, 0 },
      { "slice!", AAR_SLICE_BANG, 1, 1, NULL, 0 },
    };
    const CallArmRow *arm = CALL_ARM_FIND(k_aar_arms, name, argc);
    if (arm) {
      switch (arm->op) {
      case AAR_ASET:
        /* arr[start, len] = rhs : a splice (remove `len` at `start`, insert rhs). */
        if (argc == 3) {
          emit_array_splice(c, id, recv, rt, argv[0], argv[1], -1, argv[2], b);
          return 1;
        }
        if (aset_range_held(c, rt, argv)) {
          emit_aset_range_held(c, id, recv, rt, argv, b);
          return 1;
        }
        {
          const char *k = repr_array_cname(rt);
          /* arr[range] = rhs : a splice over the range's (start, length). */
          if (k && repr_of(c, argv[0]).range == TY_INT) {
            emit_array_splice(c, id, recv, rt, -1, -1, argv[0], argv[1], b);
            return 1;
          }
          if (rt == TY_POLY_ARRAY && emit_poly_array_ordered_set(c, recv, argv, 0, b)) return 1;
          if (k) {
            int t = ++g_tmp, ti = ++g_tmp, tv = ++g_tmp;
            buf_printf(b, "({ sp_%sArray *_t%d = ", k, t); emit_expr(c, recv, b); buf_puts(b, "; ");
            emit_index_recv_root(c, rt, id, recv, argv, 2, t, 1, b);
            buf_printf(b, "sp_int _t%d = ", ti); emit_index_after_frozen(c, argv[0], t, rt, 0, b); buf_puts(b, "; ");
            if (rt == TY_POLY_ARRAY) {
              /* (the value's own setup here, after the receiver and the index: below) */
              Buf vpre, vb; memset(&vpre, 0, sizeof vpre); memset(&vb, 0, sizeof vb);
              Buf *sv_pre = cg_pre_capture(&vpre);
              emit_boxed(c, argv[1], &vb);
              cg_pre_restore(sv_pre);
              buf_drain_to(&vpre, b);
              buf_printf(b, "sp_RbVal _t%d = ", tv); buf_drain_to(&vb, b);
            }
            else {
              TyKind et = ty_array_elem(rt);
              int vboxed = repr_of(c, argv[1]).kind == RK_BOXED;
              /* a number that can be nil (a boxed one: sp_poly_elem_i / _f answer
                 an oint; a nullable read, a bound oint temp) travels as its oint
                 into the _nilable store; a plain one into the plain store */
              int voint = oint_kind(et) && nil_store_sfx(c, k, argv[1])[0];
              /* the value is held as the element is (a String Array's handle) */
              TyKind held = typed_elem_held(rt);
              int held_h = typed_elem_is_handle(rt);
              /* the value's own setup (a `begin` value's statements) runs here, after the receiver and
                 the index are held, as CRuby runs the right side after them; a statement's prelude ran it
                 ahead of the receiver read */
              Buf vpre; memset(&vpre, 0, sizeof vpre);
              Buf *sv_pre = cg_pre_capture(&vpre);
              Buf vb; memset(&vb, 0, sizeof vb);
              int is_held = 0;
              if (vboxed && et == TY_INT) { buf_puts(&vb, "sp_poly_elem_i("); emit_expr(c, argv[1], &vb); buf_puts(&vb, ")"); }
              else if (vboxed && et == TY_STRING) { buf_puts(&vb, "sp_poly_elem_s("); emit_expr(c, argv[1], &vb); buf_puts(&vb, ")"); }
              else if (vboxed && et == TY_FLOAT) { buf_puts(&vb, "sp_poly_elem_f("); emit_expr(c, argv[1], &vb); buf_puts(&vb, ")"); }
              else if (voint) emit_oint_expr(c, argv[1], et, &vb);
              else is_held = emit_typed_elem_coerce(c, argv[1], rt, "an Array element store", &vb);
              Buf hb; memset(&hb, 0, sizeof hb);
              if (voint || is_held) buf_puts(&hb, vb.p ? vb.p : "");
              else emit_typed_elem_hold(c, argv[1], rt, vb.p ? vb.p : "", &hb);
              free(vb.p);
              cg_pre_restore(sv_pre);
              buf_drain_to(&vpre, b);
              if (voint) buf_puts(b, oint_ctype(et)); else emit_repr_ctype(c, repr_rendered(c, held != TY_UNKNOWN ? held : et, held_h), b);
              buf_printf(b, " _t%d = ", tv);
              buf_drain_to(&hb, b);
              const char *vsfx = nil_store_sfx(c, k, argv[1]);
              buf_printf(b, "; sp_%sArray_set%s(_t%d, _t%d, _t%d); ", k, vsfx[0] ? vsfx : typed_elem_store_sfx(rt), t, ti, tv);
              /* the store answers the value: with its nil where the consumer takes
                 the oint, and as the String it is typed where it was held as the
                 handle */
              if (voint) { oint_open(c, id, et, b); buf_printf(b, "_t%d", tv); oint_close(c, id, b); buf_puts(b, "; })"); }
              else if (held_h && !native_handle_wanted(c, id) && !repr_of(c, id).handle) buf_printf(b, "sp_strbuf_read(_t%d); })", tv);
              else buf_printf(b, "_t%d; })", tv);
              return 1;
            }
            buf_printf(b, "; sp_%sArray_set%s(_t%d, _t%d, _t%d); _t%d; })", k, nil_store_sfx(c, k, argv[1]), t, ti, tv, tv);
            return 1;
          }
        }
        break;
      case AAR_SLICE_BANG:
        if (slice_bang_range_held(c, id, rt, argc, argv)) {
          emit_slice_bang_range_held(c, id, recv, rt, argv, b);
          return 1;
        }
        break;
      }
    }
  }

  /* array value methods */
  /* empty array literal [] has TY_UNKNOWN; sum returns init or 0. A local bound
     to [] that no push narrowed also stays TY_UNKNOWN, so `a = []; a.sum(0.0)`
     reaches here with a non-literal receiver -- still an empty array. Any
     other untyped receiver is not one: `big.times.sum` under
     --int-overflow=promote answered 0 here (untyped_empty_array). */
  if (recv >= 0 && rt == TY_UNKNOWN && is_sum_name(name) && untyped_empty_array(c, recv)) {
    int call_boxed = repr_of(c, id).kind == RK_BOXED;
    if (argc == 1) {
      if (call_boxed) emit_boxed(c, argv[0], b);
      else emit_expr(c, argv[0], b);
    }
    else {
      if (call_boxed) buf_puts(b, "sp_box_int(0)");
      else buf_puts(b, "0");
    }
    return 1;
  }
  /* take_while/drop_while/each_index/set-ops on empty array literal [] (TY_UNKNOWN receiver) */
  if (recv >= 0 && rt == TY_UNKNOWN && nt_kind(nt, recv) == NK_ArrayNode) {
    int en = 0; nt_arr(nt, recv, "elements", &en);
    if (en == 0) {
      enum { EMP_EACH_INDEX = 1, EMP_EMPTY_POLY, EMP_BIN_OR_NEW };
      static const CallArmRow k_empty_lit_arms[] = {
        { "each_index",   EMP_EACH_INDEX, 0, -1, NULL,         0 },
        { "take_while",   EMP_EMPTY_POLY, 0, -1, NULL,         0 },
        { "drop_while",   EMP_EMPTY_POLY, 0, -1, NULL,         0 },
        { "intersection", EMP_BIN_OR_NEW, 0, -1, "intersect",  0 },
        { "&",            EMP_BIN_OR_NEW, 0, -1, "intersect",  0 },
        { "union",        EMP_BIN_OR_NEW, 0, -1, "union",      0 },
        { "|",            EMP_BIN_OR_NEW, 0, -1, "union",      0 },
        { "+",            EMP_BIN_OR_NEW, 0, -1, "concat",     0 },
        { "difference",   EMP_BIN_OR_NEW, 0, -1, "difference", 0 },
        { "-",            EMP_BIN_OR_NEW, 0, -1, "difference", 0 },
        { "zip",          EMP_BIN_OR_NEW, 0, -1, "difference", 0 },
        { "flatten",      EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
        { "compact",      EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
        { "uniq",         EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
        { "sort",         EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
        { "reverse",      EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
        { "shuffle",      EMP_BIN_OR_NEW, 0, -1, NULL,         0 },
      };
      const CallArmRow *arm = CALL_ARM_FIND(k_empty_lit_arms, name, argc);
      if (arm) {
        switch (arm->op) {
        case EMP_EACH_INDEX:
          /* each_index on [] is a no-op; evaluate receiver for side-effects */
          emit_expr(c, recv, b);
          return 1;
        case EMP_EMPTY_POLY:
          buf_puts(b, "sp_PolyArray_new()");
          return 1;
        case EMP_BIN_OR_NEW: {
          /* set/transform ops on [] receiver: call the runtime with NULL first arg */
          Repr akr = repr_of(c, argc > 0 ? argv[0] : -1);
          TyKind akt = akr.as_ty;
          const char *ek = ty_is_array(akt) ? ((akr.elem == TY_POLY) ? "Poly" : array_kind(akt)) : NULL;
          if (!ek) ek = "Poly";
          if (arm->fn && argc > 0 && !akr.untyped) {
            /* call the real function with NULL receiver (handles empty-self case) */
            buf_printf(b, "sp_%sArray_%s(NULL, ", ek, arm->fn); emit_expr(c, argv[0], b); buf_puts(b, ")");
          }
          else {
            buf_printf(b, "sp_%sArray_new()", ek);
          }
          return 1;
        }
        }
      }
    }
  }
  if (emit_or_take_back(c, id, b, emit_array_call)) return 1;
  return 0;
}

/* methods on an empty array literal or an argument-less Array.new, answered
   against an empty poly array. The receiver's type is unknown when it never
   settled; one whose use gave it a kind (a marked receiver, mark_empty_array_operands)
   answers the counts, empty?, frozen? and class the same way, since it
   is the same empty container whatever its inferred type. */
int emit_call_untyped_array_arms(Compiler *c, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, TyKind rt) {
  (void)nt;
  /* the common methods, answered directly against an empty (poly) array */
  if (recv >= 0 && (rt == TY_UNKNOWN || ty_is_array(rt))) {
    /* an argument-less `Array.new` is the same empty array, and carries the
       same unknown element type (#3613) */
    int empty_recv = node_is_empty_container(c, recv) && an_empty_container_kind(c, recv) == 1;
    /* a receiver typed for its use answers only what no type changes */
    int typed = rt != TY_UNKNOWN;
    if (empty_recv) {
      /* op == 1: also answered for a typed empty receiver; fn == NULL: class query.
         first/last/sample type poly (boxed nil, printable as nil, #2322);
         pop/shift are oint producers (node_is_oint); min/max of the empty literal
         are read plain here, where this arm has no node to ask -- their nil is
         the TypeError of a plain read. */
      static const CallArmRow k_untyped_arr_arms[] = {
        { "length",      1, 0, 0, "0",                          0 },
        { "size",        1, 0, 0, "0",                          0 },
        { "count",       1, 0, 0, "0",                          0 },
        { "empty?",      1, 0, 0, "1",                          0 },
        { "frozen?",     1, 0, 0, "0",                          0 },
        { "class",       1, 0, 0, NULL,                         0 },
        { "first",       0, 0, 0, "sp_box_nil()",               0 },
        { "last",        0, 0, 0, "sp_box_nil()",               0 },
        { "sample",      0, 0, 0, "sp_box_nil()",               0 },
        { "pop",         0, 0, 0, "sp_oint_nil()",              0 },
        { "shift",       0, 0, 0, "sp_oint_nil()",              0 },
        { "min",         0, 0, 0, "sp_oint_arg(sp_oint_nil())", 0 },
        { "max",         0, 0, 0, "sp_oint_arg(sp_oint_nil())", 0 },
        { "inspect",     0, 0, 0, "\"[]\"",                     0 },
        { "to_s",        0, 0, 0, "\"[]\"",                     0 },
        { "join",        0, 0, 1, "(&(\"\\xff\")[1])",          0 },
        { "pack",        0, 0, 1, "(&(\"\\xff\")[1])",          0 },
        { "union",       0, 0, 0, "sp_IntArray_new()",          0 },
        { "flatten",     0, 0, 1, "sp_PolyArray_new()",         0 },
        { "compact",     0, 0, 1, "sp_PolyArray_new()",         0 },
        { "uniq",        0, 0, 1, "sp_PolyArray_new()",         0 },
        { "sort",        0, 0, 1, "sp_PolyArray_new()",         0 },
        { "reverse",     0, 0, 1, "sp_PolyArray_new()",         0 },
        { "dup",         0, 0, 1, "sp_PolyArray_new()",         0 },
        { "clone",       0, 0, 1, "sp_PolyArray_new()",         0 },
        { "to_a",        0, 0, 1, "sp_PolyArray_new()",         0 },
        { "to_ary",      0, 0, 1, "sp_PolyArray_new()",         0 },
        { "deconstruct", 0, 0, 1, "sp_PolyArray_new()",         0 },
        { "entries",     0, 0, 1, "sp_PolyArray_new()",         0 },
      };
      const CallArmRow *arm = CALL_ARM_FIND(k_untyped_arr_arms, name, argc);
      if (arm && (!typed || arm->op)) {
        /* Folding Array.new.size still performs the constructor lookup. */
        int cls;
        const LocalVar *vis = cplan_builtin_new_guard(c, nt_paren_single(nt, recv), &cls);
        if (vis) {
          buf_puts(b, "({ ");
          emit_builtin_new_vis_check(c, nt_paren_single(nt, recv), cls, b);
        }
        if (arm->fn) buf_puts(b, arm->fn);
        else emit_builtin_class_value(c, "Array", b);
        if (vis) buf_puts(b, "; })");
        return 1;
      }
    }
  }
  return 0;
}

/* The scalar case precedes the structural Array arms, as it did before
   joining the transpose row's emitter. */
int emit_scalar_array_transpose(Compiler *c, int id, int recv, TyKind rt,
                                const char *name, int argc, Buf *b) {
  if (!ty_is_prim_array(rt)) return 0;
  const BuiltinOp *op = bop_find(BOP_ANY_ARRAY, name, argc, nt_ref(c->nt, id, "block") >= 0);
  if (!op || op->emit != BOPE_ARRAY_TRANSPOSE) return 0;
  BopCtx x = { id, recv, argc, rt, name, op, NULL, 0 };
  return emit_op_array_transpose(c, &x, b);
}

/* ---- Array subclass instances (#7449) ----
   A call Array answers on an Array subclass instance (comp_arysub_call) is
   Array's call: the receiver is bound to its Array -- the same pointer, since
   the instance starts with its Array -- and the call re-enters the emitters
   under the kind the inference pinned it to (infer_arysub_call), as a boxed
   receiver's face does (emit_face_arm). A call whose answer is its receiver
   answers the instance. */
typedef struct { int bound, vr, vi, nv, views[16]; TyKind nat; int copy, copy_class, trecv, tcls, string_receiver, range_receiver; } ArysubView;
/* The receiver a view reads as its Time, and its Time subclass (-1: none):
   the Time emitters see the face, so they ask here what it stands for */
CgTimesubView g_timesub_view = { -1, -1 };

/* Bind node n, an Array subclass instance, to its Array -- the same pointer
   cast -- evaluating anything but a variable once, ahead of the call. */
static int arysub_bind(Compiler *c, int n, TyKind k, int keep, int *held) {
  int cid = ty_object_class(repr_as_ty(c, n));
  const char *at = arysub_array_ctype(c, cid);
  NodeKind nk = nt_kind(c->nt, n);
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, n, &rb);
  /* a String subclass instance's String: boxed as its handle, or a copy of
     its bytes (comp_arysub_call) */
  if (comp_ary_is_str(c, cid)) {
    int t = ++g_tmp;
    if (held) *held = t;
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_String", t, "\n", "(sp_String *)(%s)", rb.p ? rb.p : "NULL");
    free(rb.p);
    if (k == TY_POLY) {
      /* an lvalue: the poly String arms write a changed String back */
      int bx = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_rbvalf(g_pre, bx, "\n", "sp_box_nullable_obj((void *)_t%d, SP_BUILTIN_STRBUF)", t);
      return view_bind_temp(n, bx);
    }
    /* a method a reopening of String adds (keep): self is the instance,
       as in CRuby; the copy made it another String, so `equal?(self)` was
       false and an ivar it kept was written under the copy and lost */
    if (keep) { ran_first_bind_read(n, t); return g_argov.n - 1; }
    /* (one representation: the read face is the payload itself, which a
       String slot takes back to the instance; the copy is made here, or
       `m.to_s` answered m). The copy is rooted from here: the call may make
       another (`a + b` of two instances) or allocate before it reads it. */
    int tc = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_cstr(g_pre, tc, NULL, "\n");
    return view_bind(n, "(_t%d = sp_strbuf_read_own(_t%d))", tc, t);
  }
  /* a Range subclass instance's Range: boxed under its kind's id, which the
     instance says (sp_box_obj), so the call is a boxed Range's */
  if (comp_ary_is_range(c, cid)) {
    /* (an argument that is a variable is boxed where the call reads it) */
    if (!held && !keep && (nk == NK_LocalVariableReadNode || nk == NK_SelfNode) && rb.len + 64 < sizeof g_argov.text[0]) {
      int slot = view_bind(n, "sp_box_nullable_obj((void *)(%s), SP_BUILTIN_RANGE_SUB)", rb.p ? rb.p : "NULL");
      free(rb.p);
      return slot;
    }
    int t = ++g_tmp, bx = ++g_tmp;
    if (held) *held = t;
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_RangeSub", t, "\n", "(sp_RangeSub *)(%s)", rb.p ? rb.p : "NULL");
    emit_indent(g_pre, g_indent);
    /* (keep: Range's own to_s or inspect, a `super` into it. A box of the
       instance says its class, and the run-time dispatch of the two answers
       with the class's method, the one the super is in: the Range without
       the class answers it) */
    emit_root_rbvalf(g_pre, bx, "\n", "%s((void *)_t%d%s)", keep ? "sp_rangesub_plain" : "sp_box_nullable_obj", t, keep ? "" : ", SP_BUILTIN_RANGE_SUB");
    free(rb.p);
    return view_bind_temp(n, bx);
  }
  /* a Time or Hash subclass instance the call takes boxed, for the to_ary its class may have */
  if (k == TY_POLY && (comp_ary_is_time(c, cid) || comp_ary_is_hash(c, cid))) {
    int bx = ++g_tmp;
    Buf ib; memset(&ib, 0, sizeof ib);
    arysub_box_id(c, repr_as_ty(c, n), &ib);
    emit_indent(g_pre, g_indent);
    emit_root_rbvalf(g_pre, bx, "\n", "sp_box_nullable_obj((void *)(%s), %s)", rb.p ? rb.p : "NULL", ib.p);
    free(ib.p);
    free(rb.p);
    return view_bind_temp(n, bx);
  }
  /* a variable is read through the cast where the call reads it; one whose
     cast is longer than a bound text holds (a long name: a fixed buffer cut
     the cast and bound what was left) goes through a temp, as any other
     receiver does, holding the same pointer */
  int slot;
  Buf cast; memset(&cast, 0, sizeof cast);
  buf_printf(&cast, "((%s *)(%s))", at, rb.p ? rb.p : "NULL");
  if ((nk == NK_LocalVariableReadNode || nk == NK_SelfNode) && cast.len < sizeof g_argov.text[0])
    slot = view_bind(n, "%s", cast.p);
  else {
    int t = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s *_t%d = (%s *)(%s); SP_GC_ROOT(_t%d);\n", at, t, at, rb.p ? rb.p : "NULL", t);
    slot = view_bind_temp(n, t);
  }
  free(cast.p);
  free(rb.p);
  return slot;
}

/* Hold and bind an earlier non-subclass operand ahead of a subclass argument
   bound into g_pre by arysub_view_open, when order_plan marks it AHEAD/HOLD
   (or unvisited code). Returns its binding slot, or -1 if left unbound. */
static int arysub_order_hold_before(Compiler *c, int id, int node) {
  if (node < 0 || g_argov.n >= MAX_ARG_OVERRIDE || view_held(node) || arg_ran_first(node, 0)) return -1;
  const OpSlot *s = op_slot_of(c, id, node);
  if (s ? !(s->at == OPA_AHEAD || s->at == OPA_HOLD)
        : (op_order_visited(c, id) || !order_runs_code(c, node)))
    return -1;
  Repr r = repr_of(c, node);
  if (ty_is_nil_void_or_unknown(r.as_ty) || r.kind == RK_STRUCT) return -1;
  if (r.as_ty == TY_STRING && r.kind != RK_BOXED) {
    Buf hb = {0};
    int slot = hold_string_handle(c, node, &hb);
    if (slot >= 0) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "%s\n", hb.p); }
    free(hb.p);
    return slot;
  }
  hold_and_bind_pre(c, node, 1);
  return g_argov.n - 1;
}

/* Bind and retype the receiver of call `id` when the call is Array's on an
   Array subclass instance, and the arguments the call reads as Arrays
   (comp_arysub_args_viewed); 0 when there is neither. */
static int arysub_view_open(Compiler *c, int id, ArysubView *v) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  TyKind rt = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN, k = TY_UNKNOWN;
  TyKind rt0 = rt;
  v->bound = -1; v->vr = v->vi = -1; v->nv = 0; v->nat = TY_UNKNOWN; v->copy = 0; v->copy_class = 0;
  v->string_receiver = -1; v->range_receiver = 0;
  v->trecv = g_timesub_view.recv; v->tcls = g_timesub_view.cls;
  int str = recv >= 0 && ty_is_object(rt) && comp_ary_is_str(c, ty_object_class(rt));
  int tim = recv >= 0 && ty_is_object(rt) && comp_ary_is_time(c, ty_object_class(rt));
  int rng = recv >= 0 && ty_is_object(rt) && comp_ary_is_range(c, ty_object_class(rt));
  if (comp_arysub_call(c, id, rt, &k) && (array_new_copies(k) || ty_is_hash(k) || str || tim || rng)) {
    int hash = rng ? 4 : tim ? 3 : str ? 2 : ty_is_hash(k) ? 1 : 0;
    if (tim) { g_timesub_view.recv = recv; g_timesub_view.cls = ty_object_class(rt); }
    /* (a method of a String reopening the call reaches, by inheritance from
       the subclass) */
    CallPlan up = str ? cplan_user(c, id) : (CallPlan){ .mi = -1 };
    int sci = comp_core_class(c, CORE_STRING);
    const char *vn = nt_str(nt, id, "name");
    int plain = rng && vn && is_text_conversion(vn) && cplan_builtin_call(c, id);
    v->bound = arysub_bind(c, recv, k, plain || (str && up.mi >= 0 && sci >= 0 && c->scopes[up.mi].class_id == sci), &v->string_receiver);
    v->range_receiver = rng;
    /* (a Range subclass instance is its Range boxed, whose call opens its
       own faces: the face here only keeps the receiver's kind) */
    /* (asked before the face: clamp's reads the receiver's own class) */
    int selfres = comp_arysub_self_result(c, id, hash);
    v->vr = view_push_typed_face(c, recv, k, rng);
    /* a call that answers its receiver: the Array emitter's answer -- the
       Array itself, or boxed where a `!` method answers nil when it
       changed nothing (BOPF_SELF_OR_NIL) -- is turned back into the
       instance below */
    if (selfres) {
      v->nat = (comp_arysub_answer(c, id, hash) & BOPF_SELF_OR_NIL) || k == TY_POLY ? TY_POLY : k;
      v->vi = view_push(c, id, v->nat);
    }
    /* a conversion answering its receiver only when the receiver's class
       is exactly Array (to_a, BOPF_SELF_EXACT) answers a new plain Array
       of the elements: the Array emitter's answer is the instance's own
       Array, copied below */
    else if (comp_arysub_answer(c, id, hash) & BOPF_SELF_EXACT) v->copy = 1;
    /* a Hash method answering a copy of the receiver (merge, compact:
       BOPF_COPY_CLASS) answers an instance of the receiver's class, with its
       instance variables: the Hash emitter's answer is put into a dup */
    else if (hash == 1 && (comp_arysub_answer(c, id, hash) & BOPF_COPY_CLASS)) v->copy_class = 1;
    else if (hash == 3 && comp_timesub_copy_name(c, nt_str(nt, id, "name"))) v->copy_class = 1;
    rt = k;
  }
  int an; const int *av = nt_call_args(nt, id, &an);
  int want = 0;
  for (int i = 0; i < an; i++) want |= comp_ty_ary_root(c, repr_of(c, av[i]).as_ty) >= 0;
  int ary_args = want && comp_arysub_args_viewed(c, id, rt, view_call_name(c, id));
  int rng_args = !ary_args && want && comp_rangesub_args_viewed(c, id, rt0);
  if (ary_args || rng_args) {
    int last_sub = -1;
    for (int i = 0; i < an; i++) {
      TyKind at = repr_of(c, av[i]).as_ty;
      if (ary_args ? comp_ty_ary_root(c, at) >= 0 : comp_ty_is_rangesub(c, at)) last_sub = i;
    }
    if (last_sub >= 0 && v->vr < 0) {
      int rslot = arysub_order_hold_before(c, id, recv);
      if (rslot >= 0 && v->bound < 0) v->bound = rslot;
    }
    for (int i = 0; i < an && v->nv < 16; i++) {
      TyKind at = repr_of(c, av[i]).as_ty;
      int is_sub = ary_args ? comp_ty_ary_root(c, at) >= 0 : comp_ty_is_rangesub(c, at);
      if (!is_sub) {
        if (i < last_sub) {
          int aslot = arysub_order_hold_before(c, id, av[i]);
          if (aslot >= 0 && v->bound < 0) v->bound = aslot;
        }
        continue;
      }
      /* (Array#product converts an operand that is no Array through the to_ary its class may have: boxed, for the runtime to ask) */
      int conv = ary_args && ty_is_array(rt) && !comp_ary_is_array_proper(c, ty_object_class(at)) && sp_streq(view_call_name(c, id), "product");
      TyKind ak = ary_args && !conv ? comp_ary_kind(c, ty_object_class(at)) : TY_POLY;
      int slot = arysub_bind(c, av[i], ak, 0, NULL);
      if (v->bound < 0) v->bound = slot;
      v->views[v->nv++] = view_push(c, av[i], ak);
    }
  }
  return v->bound >= 0;
}
static void arysub_view_close(Compiler *c, ArysubView *v) {
  g_timesub_view.recv = v->trecv; g_timesub_view.cls = v->tcls;
  for (int i = v->nv - 1; i >= 0; i--) view_pop(c, v->views[i]);
  if (v->vi >= 0) view_pop(c, v->vi);
  if (v->vr >= 0) view_pop(c, v->vr);
  view_unbind(v->bound);
}

/* String#+@, #-@ and #dedup on a String subclass instance (BOPF_SELF_CLASS):
   +@ is the receiver, or an unfrozen copy of a frozen one; -@ and dedup are
   the receiver when it is frozen, else a frozen copy. The copy is the
   class's own (sp_X__dup, modes 4 and 5: the bytes, with a new object's
   ivars, as CRuby's), by the class the instance carries. */
static int emit_strsub_self_class(Compiler *c, int id, int recv, TyKind rt, Buf *b) {
  TyKind k = TY_UNKNOWN;
  int an = 0; nt_call_args(c->nt, id, &an);
  if (recv < 0 || an != 0 || !ty_is_object(rt) || !comp_ary_is_str(c, ty_object_class(rt)) ||
      !comp_arysub_call(c, id, rt, &k) || !(comp_arysub_answer(c, id, 2) & BOPF_SELF_CLASS)) return 0;
  /* a method of the program the call reaches (a String reopening's) is its own */
  if (cplan_user(c, id).mi >= 0) return 0;
  const char *name = nt_str(c->nt, id, "name");
  int plus = is_unary_plus(name);
  int cid = ty_object_class(rt), t = ++g_tmp;
  const char *cn = c->classes[cid].c_name;
  buf_printf(b, "({ sp_%s *_t%d = ", cn, t);
  emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); %ssp_gc_is_frozen(_t%d) ? _t%d : ",
             t, t, name, plus ? "!" : "", t, t);
  for (int j = 0; j < c->nclasses; j++)
    if (j != cid && is_descendant(c, j, cid) && c->classes[j].instantiated)
      buf_printf(b, "_t%d->cls_id == %d ? (sp_%s *)sp_%s__dup(_t%d, %d) : ",
                 t, j, cn, c->classes[j].c_name, t, plus ? 4 : 5);
  buf_printf(b, "(sp_%s *)sp_%s__dup(_t%d, %d); })", cn, cn, t, plus ? 4 : 5);
  return 1;
}

/* `x.__sp_range_set(r)`, what a Range subclass's construction and the
   `super` of its initialize are made into (rewrite_array_subclass_new,
   arysub_super_into): Range#initialize on the instance x, which takes the
   ends of the Range r as its own and answers x. */
static int rangesub_set_call(Compiler *c, int id, TyKind rt) {
  const char *n = nt_kind(c->nt, id) == NK_CallNode ? nt_str(c->nt, id, "name") : NULL;
  return n && (sp_streq(n, "__sp_range_set") || is_initialize_name(n)) && ty_is_object(rt) &&
         comp_ary_is_range(c, ty_object_class(rt));
}
static int emit_rangesub_set(Compiler *c, int id, TyKind rt, Buf *b) {
  if (!rangesub_set_call(c, id, rt)) return 0;
  int an; const int *av = nt_call_args(c->nt, id, &an);
  const char *cn = c->classes[ty_object_class(rt)].c_name;
  /* Range#initialize called by name (`r.send(:initialize, 1, 2)`), which
     the class does not define: the ends it is given, checked as CRuby
     checks them */
  if (nt_name_is(c->nt, id, SYM_INITIALIZE)) {
    for (int i = 0; i < an; i++)
      if (nt_kind(c->nt, av[i]) == NK_SplatNode || nt_kind(c->nt, av[i]) == NK_KeywordHashNode || nt_kind(c->nt, av[i]) == NK_BlockArgumentNode) return 0;
    int t = ++g_tmp, x[3];
    buf_printf(b, "({ sp_%s *_t%d = ", cn, t);
    emit_expr(c, nt_ref(c->nt, id, "receiver"), b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); ", t);
    for (int i = 0; i < 3; i++) {
      x[i] = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = ", x[i]);
      if (i < an) emit_boxed(c, av[i], b);
      else buf_puts(b, i == 2 ? "sp_box_bool(0)" : "sp_box_nil()");
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", x[i]);
    }
    /* (arguments past the third are evaluated, and counted) */
    for (int i = 3; i < an; i++) { buf_puts(b, "(void)("); emit_boxed(c, av[i], b); buf_puts(b, "); "); }
    /* (which answers nil, as Range#initialize does) */
    buf_printf(b, "sp_rangesub_initialize((void *)_t%d, %d, _t%d, _t%d, _t%d); ", t, an, x[0], x[1], x[2]);
    TyKind it = repr_as_ty(c, id);
    buf_puts(b, it == TY_POLY ? "sp_box_nil(); })" : it == TY_NIL ? "0; })" : "(void *)0; })");
    return 1;
  }
  if (an != 1) return 0;
  int t = ++g_tmp, a = ++g_tmp;
  buf_printf(b, "({ sp_%s *_t%d = ", cn, t);
  emit_expr(c, nt_ref(c->nt, id, "receiver"), b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", t, a);
  emit_boxed(c, av[0], b);
  buf_printf(b, "; (sp_%s *)sp_rangesub_set((void *)_t%d, _t%d); })", cn, t, a);
  return 1;
}

int emit_arysub_call(Compiler *c, int id, Buf *b) {
  if (!c->has_arysub) return 0;
  if (id != g_cg.loop.brk_skip_id && call_breaks(c, id)) return 0;
  int ka = comp_arysub_kernel_array(c, id);
  if (ka >= 0 && comp_ty_arysub_array(c, repr_as_ty(c, ka))) { emit_expr(c, ka, b); return 1; }
  int recv = nt_ref(c->nt, id, "receiver");
  TyKind rt = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN;
  if (emit_strsub_self_class(c, id, recv, rt, b)) return 1;
  /* A singleton method's test of self, sg_body_else_super. */
  if (nt_int(c->nt, id, "sg_has", 0)) {
    buf_printf(b, "sp_class_le((sp_Class){%s%scls_id}, (sp_Class){%d})", g_cg.self.self, g_cg.self.self_deref,
               comp_scope_of(c, id)->class_id);
    return 1;
  }
  /* the view below retypes the call as the Array's own: a name that answers
     its oint there (last, pop, ...) is plain to the consumer outside the
     view, which sees the subclass receiver, so the answer is unwrapped */
  int outer_o = repr_opt_producer(c, id);
  if (emit_rangesub_set(c, id, rt, b)) return 1;
  ArysubView v;
  if (!arysub_view_open(c, id, &v)) return 0;
  int inner_o = repr_opt_producer(c, id) && oint_kind(repr_as_ty(c, id)) && !outer_o;
  const char *cn = recv >= 0 && ty_is_object(rt) ? c->classes[ty_object_class(rt)].c_name : NULL;
  /* an unwrap's offer for this call (emit_oint_unwrap_ck, `a[0] + 1`): the
     Array's read takes it and answers the plain value, with the unwrap's
     own error for nil, so it is not unwrapped again */
  Buf *ob = b, side; memset(&side, 0, sizeof side);
  int offered = inner_o && g_ck.node == id && !g_ck.done;
  if (offered) ob = &side;
  else if (inner_o) buf_printf(b, "%s(", oint_arg(repr_as_ty(c, id)));
  if (v.vi >= 0 && v.range_receiver && v.string_receiver >= 0) {
    /* the Range's call answers the Range it ran on: the instance */
    buf_puts(ob, "((void)("); emit_call(c, id, ob);
    buf_printf(ob, "), (sp_%s *)_t%d)", cn, v.string_receiver);
  }
  else if (v.vi >= 0 && v.nat == TY_POLY) {
    int t = ++g_tmp;
    buf_printf(ob, "({ sp_RbVal _t%d = ", t);
    emit_call(c, id, ob);
    buf_printf(ob, "; _t%d.tag == SP_TAG_NIL ? NULL : (sp_%s *)_t%d.v.p; })", t, cn, t);
  }
  else if (v.vi < 0 && v.string_receiver >= 0 && cn && sp_streq(nt_str(c->nt, id, "name"), "encode") &&
           cplan_user(c, id).mi < 0 && comp_strsub_encode_builtin(c)) {
    /* a new instance of the receiver's class, with a new object's ivars,
       holding the bytes the builtin answers */
    int cid = ty_object_class(rt), t = ++g_tmp, d = ++g_tmp;
    buf_printf(ob, "({ const char *_t%d = ", t);
    emit_call(c, id, ob);
    buf_printf(ob, "; SP_GC_ROOT_STR(_t%d); sp_%s *_t%d = ", t, cn, d);
    for (int j = 0; j < c->nclasses; j++)
      if (j != cid && is_descendant(c, j, cid) && c->classes[j].instantiated)
        buf_printf(ob, "((sp_%s *)_t%d)->cls_id == %d ? (sp_%s *)sp_%s__dup(_t%d, 4) : ", cn, v.string_receiver, j, cn,
                   c->classes[j].c_name, v.string_receiver);
    buf_printf(ob, "(sp_%s *)sp_%s__dup(_t%d, 4); SP_GC_ROOT(_t%d); sp_String_set_bin_enc(&_t%d->ary, _t%d); _t%d; })",
               cn, cn, v.string_receiver, d, d, t, d);
  }
  else if (v.vi >= 0 && v.string_receiver >= 0 && v.nat == TY_STRING) {
    /* The builtin reads bytes, but its self answer is the retained object. */
    buf_puts(ob, "((void)("); emit_call(c, id, ob);
    buf_printf(ob, "), (sp_%s *)_t%d)", cn, v.string_receiver);
  }
  else if (v.copy && cn && comp_ary_is_str(c, ty_object_class(rt))) {
    /* The inherited conversion returns a fresh, unfrozen base String.
       A frozen receiver's read can borrow its original buffer. */
    buf_puts(ob, "sp_str_dup("); emit_call(c, id, ob); buf_puts(ob, ")");
  }
  else if (v.copy) {
    buf_printf(ob, "%s_dup(", arysub_array_ctype(c, ty_object_class(rt)));
    emit_call(c, id, ob);
    buf_puts(ob, ")");
  }
  else if (v.copy_class && cn && comp_ary_is_time(c, ty_object_class(rt))) {
    /* a copy of the Time, as a fresh instance of the receiver's runtime class
       (a descendant's, when the receiver is one), without its ivars */
    int t = ++g_tmp;
    buf_printf(ob, "({ sp_Time *_t%d = ", t);
    emit_call(c, id, ob);
    buf_printf(ob, "; SP_GC_ROOT(_t%d); (sp_%s *)sp_timesub_copy(sp_bsub_cls_of(sp_box_obj((void *)(%s), SP_BUILTIN_TIME)), _t%d); })",
               t, cn, g_argov.text[v.bound], t);
  }
  else if (v.copy_class) {
    const char *at = arysub_array_ctype(c, ty_object_class(rt));
    int t = ++g_tmp, d = ++g_tmp;
    buf_printf(ob, "({ %s *_t%d = ", at, t);
    emit_call(c, id, ob);
    buf_printf(ob, "; SP_GC_ROOT(_t%d); sp_%s *_t%d = (sp_%s *)sp_%s__dup((void *)%s, 0); SP_GC_ROOT(_t%d); "
                  "%s_replace(&_t%d->ary, _t%d); _t%d; })",
               t, cn, d, cn, cn, g_argov.text[v.bound], d, at, d, t, d);
  }
  else {
    if (v.vi >= 0) buf_printf(ob, "((sp_%s *)(", cn);
    emit_call(c, id, ob);
    if (v.vi >= 0) buf_puts(ob, "))");
  }
  if (offered) {
    if (g_ck.done) buf_puts(b, side.p ? side.p : "0");
    else buf_printf(b, "%s(%s)", oint_arg(repr_as_ty(c, id)), side.p ? side.p : "0");
    free(side.p);
  }
  else if (inner_o) buf_puts(b, ")");
  arysub_view_close(c, &v);
  return 1;
}

/* The statement form: the statement emitters' own Array paths (the in-place
   mutators, the loops) take it. */
int emit_arysub_call_stmt(Compiler *c, int id, Buf *b, int indent) {
  if (!c->has_arysub) return 0;
  int recv = nt_kind(c->nt, id) == NK_CallNode ? nt_ref(c->nt, id, "receiver") : -1;
  if (recv >= 0 && rangesub_set_call(c, id, repr_as_ty(c, recv))) {
    emit_indent(b, indent);
    buf_puts(b, "(void)");
    if (!emit_rangesub_set(c, id, repr_as_ty(c, recv), b)) return 0;
    buf_puts(b, ";\n");
    return 1;
  }
  /* (the call's own path refuses it, ahead of the view) */
  if (recv >= 0 && builtin_reopen_call_closed(c, id)) return 0;
  ArysubView v;
  if (!arysub_view_open(c, id, &v)) return 0;
  emit_stmt_inner(c, id, b, indent);
  arysub_view_close(c, &v);
  return 1;
}
