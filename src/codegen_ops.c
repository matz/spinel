/* codegen_ops.c -- the emitters behind builtin_ops rows.

   emit_builtin_op looks the call up in the builtin-op table and runs the
   row's emitter. It sits where the receiver families it covers sat in
   emit_call_body, so the chain above it still claims what it claimed. */

#include <assert.h>
#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "codegen_call_arms.h"

/* The receiver's C text, emitted once. A row names it as $r, possibly
   more than once; every $r prints the same text, as the arms the rows
   replace did. */
static char *op_recv_text(Compiler *c, const BopCtx *x) {
  if (x->rtext) return sp_xstrdup(x->rtext);
  Buf r; memset(&r, 0, sizeof r);
  emit_expr(c, x->recv, &r);
  if (!r.p) return sp_xstrdup("");
  return r.p;
}

/* A row's C text with its placeholders filled in, each where it stands,
   so the C is emitted in the order the arm the row replaces emitted it:
     $r   the receiver, emitted at its first occurrence (or the text the
          caller rendered, x->rtext); a later $r repeats the same text
     $S   the receiver as a String handle, including a value already held
     $R   the receiver emitted again, for an arm that emitted it twice
     $N   an Integer or Float receiver with its nil beside the value (an
          sp_oint / sp_ofloat, emit_oint_expr): a receiver that can be nil
          hands the row its flag, one that cannot is wrapped as never nil.
          Emitted at its first occurrence, repeated after, as $r is. The
          caller's x->rtext is the plain rendering, so a receiver with an
          oint form is rendered again from the node (as the nil? arm does)
     $O   the suffix of the runtime entry that answers an element as the
          Array holds it: "_o" for an Integer or Float array receiver (its
          twin answers the element with its nil, sp_$AArray_pop$O), "_e"
          for a String Array (the handle), "" for the other kinds
     $<   open and $> close an unwrap of the row's sp_oint / sp_ofloat
          answer where the call's consumer wants it plain (sp_oint_arg, by
          node_is_oint of the call); nothing where it takes the oint; a box
          (sp_box_oint) where its facts type the row's answer boxed
          (BOPX_BOXED_USE, op_row_boxed). The
          kind is the row's result, or the call's type when the row has none.
          For a String Array's element, the handle $O names: the bytes of
          it (sp_strbuf_read) unless the call is the raw read (typed_elem_read_raw)
     $h   the receiver held across the arguments (hold_recv_open, rooted
          in a temp of its C type): the hold opens before anything else is
          emitted or any temp is taken, and closes after the row's text
     $g   the receiver followed by its root in _t$t, "; SP_GC_ROOT(_t$t); "
          (emit_recv_rooted), for an arm that spilled it into $t
     $T   the temp the family took before its arms (emit_builtin_op_tmp)
     $t $u $v $w $x $y $z  temp numbers. The ones a row names are all taken
          (++g_tmp, in that order) before anything is emitted, as the arms
          took them
     $H   a Hash receiver's variant name, for sp_<H>Hash_* (ty_hash_cname)
     $K   a Hash receiver's boxed class id (hash_box_cls)
     $A   an Array receiver's element-kind name, for sp_<A>Array_* ("Poly"
          for a poly array, else array_kind)
     $Y   an Array receiver's boxed class id, for sp_raise_frozen_array_at
          (array_frozen_cls)
     $eN  argument N by emit_expr
     $jN  argument N run for its effect, "(void)(...), ": nothing for a plain read (a variable, self, a literal)
          (sp_srange_first / sp_srange_last)
     $bN  argument N boxed (emit_boxed)
     $fN  argument N as a double (emit_float_expr)
     $FN  argument N as an arithmetic method's Float operand: any other
          class than a Numeric is "X can't be coerced into Float"
          (emit_float_coerce_expr)
     $iN  argument N as an sp_int (emit_int_expr)
     $kN  argument N as an Array mutator's index, an sp_int that converts
          after the frozen check of the receiver in _t$t
          (emit_index_after_frozen)
     $oN  argument N as an IO offset, an sp_int whose nil CRuby words by
          NUM2OFFT (emit_int_expr_offt)
     $sN  argument N as a String (emit_str_expr)
     $cN  argument N as an sp_Complex (emit_complex_coerce)
     $qN  argument N as an sp_Rational (emit_rat_coerce) */
/* The template of an Integer row for a receiver that can never be nil: the
   row's own C text asks for its nil first (an Integer slot some write
   leaves nil in), and a plain Integer needs no such test (#7612). NULL: the
   row has no such variant. */
static const char *int_plain_template(const char *name) {
  static const struct { const char *name, *arg; } rows[] = {
    { "to_s",      "sp_int_to_s($r)" },
    { "inspect",   "sp_int_to_s($r)" },
    { "to_f",      "((sp_float)($r))" },
    { "to_i",      "($r)" },
    { "even?",     "((($r) % 2) == 0)" },
    { "odd?",      "((($r) % 2) != 0)" },
    { "zero?",     "(($r) == 0)" },
    { "positive?", "(($r) > 0)" },
    { "negative?", "(($r) < 0)" },
  };
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    if (!strcmp(name, rows[i].name)) return rows[i].arg;
  return NULL;
}

/* __kw_hash(x), __blk_conv(x): the Hash a `**` operand x stands for, the
   Proc or nil a `&` operand stands for, converted where it is read (the
   row's runtime function, over x boxed and whether a program class may
   answer the conversion by method_missing, which one the call has asked for
   it, conv_asked, may not). */
static int emit_op_conv_user_ok(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  buf_printf(b, "%s(", x->op->arg);
  emit_boxed(c, argv[0], b);
  buf_printf(b, ", %d)", !nt_int(c->nt, x->id, "conv_asked", 0) && kw_splat_user_may_convert(c));
  return 1;
}

/* An operand that is a read of a variable, self or a literal: running it has no
   effect and cannot raise (a quotient or a constant can, so those are not
   plain), so a row that ignores it need not emit it ($jN). */
static int op_operand_is_plain_read(Compiler *c, int id) {
  switch (nt_kind(c->nt, id)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_SelfNode:
    case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode:
    case NK_FalseNode: case NK_SymbolNode:
    case NK_RequiredParameterNode: case NK_OptionalParameterNode:   /* (a bare super's operands) */
      return 1;
    default:
      return 0;
  }
}

/* Expand a plain BuiltinOp row satisfying bop_is_plain_template() for
   pre-rendered receiver, container-kind, and 0..2 argument expressions.
   want_handle=0 emits the row's native return face (unwrapped; still
   sp_String * when bop_returns_handle(row) is true); want_handle=1 promotes a
   bytes-face TY_STRING result to sp_String * via sp_strface_h_bytes(). */
void bop_emit_plain_template(const BuiltinOp *row, const BopPlainArgs *a,
                             int want_handle, Buf *b) {
#ifndef NDEBUG
  BopPlainTmpl pt;
  assert(a && bop_is_plain_template(row, &pt));
  assert(pt.uses_handle ? a->recv_handle != NULL : a->recv_bytes != NULL);
  if (pt.uses_arr) assert(a->arr_cname != NULL);
  if (pt.uses_hash) assert(a->hash_cname != NULL);
  for (int k = 0; k < pt.nargs; k++) assert(a->args[k] != NULL);
#endif
  int wrap_handle = (want_handle && row->result == TY_STRING && !bop_returns_handle(row));
  if (wrap_handle) buf_puts(b, "sp_strface_h_bytes(");
  const char *p = row->arg, *seg = p;
  for (; *p; p++) {
    if (*p != '$') continue;
    char c1 = p[1];
    if (c1 == 'r' || c1 == 'S' || c1 == 'A' || c1 == 'H') {
      if (p > seg) buf_putn(b, seg, (size_t)(p - seg));
      const char *sub = (c1 == 'r') ? a->recv_bytes
                      : (c1 == 'S') ? a->recv_handle
                      : (c1 == 'A') ? a->arr_cname : a->hash_cname;
      buf_puts(b, sub ? sub : "");
      p++;
      seg = p + 1;
    }
    else if ((c1 == 'i' || c1 == 's' || c1 == 'f' || c1 == 'b') &&
             (p[2] == '0' || p[2] == '1')) {
      if (p > seg) buf_putn(b, seg, (size_t)(p - seg));
      const char *sub = a->args[p[2] - '0'];
      buf_puts(b, sub ? sub : "");
      p += 2;
      seg = p + 1;
    }
  }
  if (p > seg) buf_putn(b, seg, (size_t)(p - seg));
  if (wrap_handle) buf_puts(b, ")");
}

/* Expand a zero-arg BuiltinOp row satisfying bop_is_zero_template() for a
   pre-rendered receiver expression. */
void bop_emit_zero_template(const BuiltinOp *row, const char *recv_bytes,
                            const char *recv_handle, int want_handle, Buf *b) {
#ifndef NDEBUG
  int uh = 0;
  assert(bop_is_zero_template(row, &uh));
#endif
  BopPlainArgs pa = { recv_bytes, recv_handle, NULL, NULL, { NULL, NULL } };
  bop_emit_plain_template(row, &pa, want_handle, b);
}

static int op_row_boxed(Compiler *c, const BopCtx *x);
static int emit_op_template(Compiler *c, const BopCtx *x, Buf *b) {
  static const char tnames[] = "tuvwxyz";
  const char *tmpl = x->op->arg;
  if (x->op->recv == TY_INT && x->rt == TY_INT && x->op->name) {
    const char *plain = int_plain_template(x->op->name);
    int pargc = 0;
    call_args(c->nt, x->id, &pargc);
    if (plain && pargc == 0 && int_value_plain(c, x->recv)) tmpl = plain;   /* to_s(2) keeps its row */
  }
  /* Isolate the match from substitutions in the operands. */
  if (view_own_match(c, x->id)) {
    if (sp_streq(tmpl, "sp_str_sub($r, $s0, $s1)")) tmpl = "sp_str_sub_own($r, $s0, $s1)";
    else if (sp_streq(tmpl, "sp_str_gsub($r, $s0, $s1)")) tmpl = "sp_str_gsub_own($r, $s0, $s1)";
  }
  int tn[7] = { 0, 0, 0, 0, 0, 0, 0 };
  Buf hb; memset(&hb, 0, sizeof hb);
  int held = strstr(tmpl, "$h") &&
             hold_recv_open(c, x->recv, x->rt, b, &hb);
  for (int k = 0; k < 7; k++) {
    char pat[3] = { '$', tnames[k], 0 };
    if (strstr(tmpl, pat)) tn[k] = ++g_tmp;
  }
  char *r = NULL, *o = NULL;
  int argc;
  const int *argv = x->argv ? (argc = x->argc, x->argv) : call_args(c->nt, x->id, &argc);
  /* a length row (length, size, count: a plain Integer, never nil) where
     the call's slot holds its nil (a site of a call another receiver of
     which can answer nil): the whole text lifted. Only these names: a row
     can call a C helper that answers the oint itself (IO#getbyte), which
     its text does not show. */
  int tlift = x->op->result == TY_INT && x->op->name &&
              (is_len_alias(x->op->name) || sp_streq(x->op->name, "count")) && repr_opt_producer(c, x->id) &&
              !strstr(tmpl, "$[") && !strstr(tmpl, "$<") && !strstr(tmpl, "$O") && !strstr(tmpl, "$N") &&
              !strstr(tmpl, "oint") && !strstr(tmpl, "_o(") && !strstr(tmpl, "_opt");
  if (tlift) buf_printf(b, "%s(", oint_of(x->op->result));
  BopPlainTmpl pt;
  if (tmpl == x->op->arg && !held &&
      bop_is_plain_template(x->op, &pt) && argc >= pt.nargs) {
    Buf rb = {0}, ab[2] = { {0}, {0} };
    if (pt.uses_handle) {
      if (x->rtext) buf_printf(&rb, x->t0 ? "%s" : "sp_strface_h_bytes(%s)", x->rtext);
      else emit_str_form_handle(c, x->recv, &rb);
    }
    else if (x->rtext) {
      buf_puts(&rb, x->rtext);
    }
    else if (x->rt == TY_STRING) {
      emit_expr_face(c, x->recv, TY_STRING, &rb);
    }
    else {
      emit_expr(c, x->recv, &rb);
    }
    for (int k = 0; k < pt.nargs; k++) {
      if (pt.arg_kind[k] == 'i') emit_int_expr(c, argv[k], &ab[k]);
      else if (pt.arg_kind[k] == 's') emit_str_expr(c, argv[k], &ab[k]);
      else if (pt.arg_kind[k] == 'f') emit_float_expr(c, argv[k], &ab[k]);
      else emit_boxed(c, argv[k], &ab[k]);
    }
    const char *rs = rb.p ? rb.p : "";
    const char *ak_raw = pt.uses_arr ? repr_array_cname(x->rt) : NULL;
    const char *ak = pt.uses_arr ? (ak_raw ? ak_raw : "") : NULL;
    const char *hk = pt.uses_hash ? ty_hash_cname(x->rt) : NULL;
    BopPlainArgs pa = {
      pt.uses_handle ? NULL : rs,
      pt.uses_handle ? rs : NULL,
      ak, hk,
      { ab[0].p ? ab[0].p : "", ab[1].p ? ab[1].p : "" }
    };
    bop_emit_plain_template(x->op, &pa, 0, b);
    free(rb.p); free(ab[0].p); free(ab[1].p);
    if (tlift) buf_puts(b, ")");
    return 1;
  }
  for (const char *p = tmpl; *p; p++) {
    const char *tk = p[0] == '$' && p[1] ? strchr(tnames, p[1]) : NULL;
    if (p[0] == '$' && p[1] == 'r') {
      int rface = x->rt == TY_STRING;
      if (!r && x->rtext) {
        r = sp_xstrdup(x->rtext);
        buf_puts(b, r);
      }
      else if (!r) {
        size_t mark = b->len;
        if (rface) emit_expr_face(c, x->recv, TY_STRING, b);
        else emit_expr(c, x->recv, b);
        r = strndup(b->p ? b->p + mark : "", b->len - mark);
      }
      else buf_puts(b, r);
      p++;
    }
    else if (p[0] == '$' && p[1] == 'S') {
      if (x->rtext) buf_printf(b, x->t0 ? "%s" : "sp_strface_h_bytes(%s)", x->rtext);
      else emit_str_form_handle(c, x->recv, b);
      p++;
    }
    else if (p[0] == '$' && p[1] == 'N') {
      /* a receiver already rendered (rtext) is reused, never emitted again:
         its hoisted preludes and side effects ran once. An unwrapped oint
         (`sp_oint_arg(<x>)`) is <x> itself; a plain value is lifted. */
      if (!o && x->rtext) {
        const char *rt = x->rtext, *ua = oint_arg(x->rt);
        size_t ul = strlen(ua), rl = strlen(rt);
        Buf ob; memset(&ob, 0, sizeof ob);
        int bal = 0, outer = rl > ul + 1 && strncmp(rt, ua, ul) == 0 && rt[ul] == '(' && rt[rl - 1] == ')';
        /* the parenthesis after the name must close at the very end */
        for (size_t q = ul; outer && q < rl; q++) {
          if (rt[q] == '(') bal++;
          else if (rt[q] == ')' && --bal == 0 && q != rl - 1) outer = 0;
        }
        if (outer) buf_printf(&ob, "%.*s", (int)(rl - ul - 2), rt + ul + 1);
        else buf_printf(&ob, "%s(%s)", oint_of(x->rt), rt);
        o = ob.p ? ob.p : sp_xstrdup("");
        buf_puts(b, o);
      }
      else if (!o) {
        size_t mark = b->len;
        emit_oint_expr(c, x->recv, x->rt, b);
        o = strndup(b->p ? b->p + mark : "", b->len - mark);
      }
      else buf_puts(b, o);
      p++;
    }
    else if (p[0] == '$' && p[1] == 'h') {
      buf_puts(b, hb.p ? hb.p : "");
      p++;
    }
    else if (p[0] == '$' && p[1] == 'g') {
      emit_recv_rooted(c, x->recv, tn[0], x->rt, b);
      p++;
    }
    else if (p[0] == '$' && p[1] == 'C') {
      const char *sfx = case_map_suffix(c, argc, argv);
      buf_printf(b, "%s%s", sfx, sp_streq(sfx, "_turkic") ? "_sym" : "");
      p++;
    }
    else if (p[0] == '$' && p[1] == 'H') {
      buf_puts(b, ty_hash_cname(x->rt));
      p++;
    }
    else if (p[0] == '$' && p[1] == 'A') {
      const char *ak = repr_array_cname(x->rt);
      buf_puts(b, ak ? ak : "");
      p++;
    }
    else if (p[0] == '$' && p[1] == 'Y') {
      const char *cls = array_frozen_cls(x->rt);
      buf_puts(b, cls ? cls : "0");
      p++;
    }
    else if (p[0] == '$' && p[1] == 'O') {
      if (ty_is_array(x->rt) && oint_kind(ty_array_elem(x->rt))) buf_puts(b, "_o");
      else buf_puts(b, typed_elem_store_sfx(x->rt));
      p++;
    }
    else if (p[0] == '$' && (p[1] == '<' || p[1] == '>')) {
      TyKind rk = bop_native_result(x->op, x->rt);
      if (!oint_kind(rk)) rk = repr_as_ty(c, x->id);
      /* (a row its facts type boxed for this call, BOPX_BOXED_USE, answers
         the oint boxed: not a row answered boxed by a dispatch that boxes
         the row's own answer, emit_builtin_op_arm_boxed) */
      if (oint_kind(rk) && op_row_boxed(c, x)) buf_printf(b, p[1] == '<' ? "%s(" : ")", oint_box(rk));
      else if (oint_kind(rk) && !repr_opt_producer(c, x->id)) buf_printf(b, p[1] == '<' ? "%s(" : ")", oint_arg(rk));
      /* a String Array's element is its handle: the node's text where it
         is the raw read, else the bytes */
      else if (typed_elem_is_handle(x->rt) && !typed_elem_read_raw(x->rt, x->id))
        buf_puts(b, p[1] == '<' ? "sp_strbuf_read(" : ")");
      p++;
    }
    /* `$[` ... `$]`: a row answering the plain value, lifted (sp_oint_of)
       where the consumer takes the oint (node_is_oint) */
    else if (p[0] == '$' && (p[1] == '[' || p[1] == ']')) {
      TyKind rk = bop_native_result(x->op, x->rt);
      if (!oint_kind(rk)) rk = repr_as_ty(c, x->id);
      if (oint_kind(rk) && repr_opt_producer(c, x->id)) buf_printf(b, p[1] == '[' ? "%s(" : ")", oint_of(rk));
      p++;
    }
    else if (p[0] == '$' && p[1] == 'K') {
      buf_puts(b, hash_box_cls(x->rt));
      p++;
    }
    else if (p[0] == '$' && p[1] == 'T') {
      buf_printf(b, "%d", x->t0);
      p++;
    }
    else if (p[0] == '$' && p[1] == 'R') {
      emit_expr(c, x->recv, b);
      p++;
    }
    else if (tk) {
      buf_printf(b, "%d", tn[tk - tnames]);
      p++;
    }
    else if (p[0] == '$' && p[1] && strchr("ebfFikcoqsj", p[1]) &&
             p[2] >= '0' && p[2] <= '9' && p[2] - '0' < argc) {
      int a = argv[p[2] - '0'];
      switch (p[1]) {
      case 'e': emit_expr(c, a, b); break;
      case 'j':
        if (!op_operand_is_plain_read(c, a)) { buf_puts(b, "(void)("); emit_expr_for_effect(c, a, b); buf_puts(b, "), "); }
        break;
      case 'b': emit_boxed(c, a, b); break;
      case 'f': emit_float_expr(c, a, b); break;
      case 'F': emit_float_coerce_expr(c, a, b); break;
      case 'i': emit_int_expr(c, a, b); break;
      case 'k': emit_index_after_frozen(c, a, tn[0], x->rt, 0, b); break;
      case 'o': emit_int_expr_offt(c, a, b); break;
      case 's': emit_str_expr(c, a, b); break;
      case 'c': emit_complex_coerce(c, a, b); break;
      default:
        if (x->op->name && (is_basic_arith(x->op->name) || sp_streq(x->op->name, "quo") || sp_streq(x->op->name, "div")))
          emit_rat_arith_operand(c, a, b);
        else emit_rat_coerce(c, a, b);
        break;
      }
      p += 2;
    }
    else { char ch[2] = { *p, 0 }; buf_puts(b, ch); }
  }
  free(r); free(o);
  if (tlift) buf_puts(b, ")");
  if (held) buf_puts(b, "; })");
  free(hb.p);
  return 1;
}

/* Array#first with no count: the element, which for an Integer or Float
   array is read with its nil (an empty array, a nil element) and unwrapped
   where the call's consumer wants it plain. */
static int emit_op_array_first(Compiler *c, const BopCtx *x, Buf *b) {
  char *r = op_recv_text(c, x);
  const char *ak = repr_array_cname(x->rt);
  TyKind et = ty_array_elem(x->rt);
  if (oint_kind(et)) {
    if (!repr_opt_producer(c, x->id)) buf_printf(b, "%s(", oint_arg(et));
    buf_printf(b, "sp_%sArray_oget(%s, 0)", ak ? ak : "", r);
    if (!repr_opt_producer(c, x->id)) buf_puts(b, ")");
  }
  else {
    int rd = typed_elem_read_open(x->rt, x->id, b);
    const char *sfx = typed_elem_store_sfx(x->rt);
    if (recv_never_nil(c, x->recv)) buf_printf(b, "sp_%sArray_get%s(%s, 0)", ak ? ak : "", sfx, r);
    else buf_printf(b, "sp_%sArray_get%s(sp_nil_recv_named(%s, \"first\"), 0)", ak ? ak : "", sfx, r);   /* first, not the [] the read names */
    if (rd) buf_puts(b, ")");
  }
  free(r);
  return 1;
}

/* Array#pop / #shift with no count: the element, nil when the array is
   empty -- an sp_oint / sp_ofloat from the _o runtime call for an Integer
   or Float array (unwrapped where the consumer wants it plain), NULL or a
   boxed nil from the plain call for the other kinds. */
static int emit_op_array_pop_shift(Compiler *c, const BopCtx *x, Buf *b) {
  char *r = op_recv_text(c, x);
  const char *ak = repr_array_cname(x->rt);
  TyKind et = ty_array_elem(x->rt);
  if (oint_kind(et)) {
    if (!repr_opt_producer(c, x->id)) buf_printf(b, "%s(", oint_arg(et));
    buf_printf(b, "sp_%sArray_%s_o(%s)", ak ? ak : "", x->name, r);
    if (!repr_opt_producer(c, x->id)) buf_puts(b, ")");
  }
  else {
    int rd = typed_elem_read_open(x->rt, x->id, b);
    buf_printf(b, "sp_%sArray_%s%s(%s)", ak ? ak : "", x->name, typed_elem_store_sfx(x->rt), r);
    if (rd) buf_puts(b, ")");
  }
  free(r);
  return 1;
}

/* Process::Status#success?: the runtime answers -1 for CRuby's nil, when
   the process did not exit normally */
static int emit_op_pstatus_success(Compiler *c, const BopCtx *x, Buf *b) {
  char *r = op_recv_text(c, x);
  int t = ++g_tmp;
  buf_printf(b, "({ int _t%d = sp_process_status_success_p(sp_process_status_recv(%s, \"success?\")->status);"
                " _t%d < 0 ? sp_box_nil() : sp_box_bool((sp_bool)_t%d); })", t, r, t, t);
  free(r);
  return 1;
}

/* #class of a builtin receiver (BOPE_CLASS_VALUE): the class value of the
   builtin the row's arg names (emit_builtin_class_value), and NilClass's
   for a slot whose NULL is nil ($? before any child was waited for) */
static int emit_op_class_value(Compiler *c, const BopCtx *x, Buf *b) {
  char *r = op_recv_text(c, x);
  int t = ++g_tmp;
  buf_puts(b, "({ "); emit_ctype(c, x->rt, b);
  buf_printf(b, " _t%d = %s; ", t, r);
  if (ty_null_is_nil(x->rt)) {
    buf_printf(b, "_t%d ? ", t); emit_builtin_class_value(c, x->op->arg, b);
    buf_puts(b, " : "); emit_builtin_class_value(c, "NilClass", b);
  }
  else { buf_printf(b, "(void)_t%d; ", t); emit_builtin_class_value(c, x->op->arg, b); }
  buf_puts(b, "; })");
  free(r);
  return 1;
}

/* Process::Status#== / #eql? with no operand: false, the receiver still
   evaluated */
static int emit_op_pstatus_eq(Compiler *c, const BopCtx *x, Buf *b) {
  char *r = op_recv_text(c, x);
  free(r);
  buf_puts(b, "((void)("); emit_boxed(c, x->recv, b); buf_puts(b, "), (sp_bool)0)");
  return 1;
}

/* an argument's kind, for a row's argument guard */
typedef struct { const Compiler *c; const int *argv; } BopArgs;
static TyKind bop_arg_ntype(const void *ud, int i) {
  const BopArgs *a = ud;
  return repr_of(a->c, a->argv[i]).as_ty;
}

/* Does the row answer this call boxed by its facts (an index query in a
   program that reads an Integer as nil would not, BOPX_BOXED_USE)? */
static int op_row_boxed(Compiler *c, const BopCtx *x) {
  if (x->op->result != BOPR_ARRAY_INDEX) return 0;
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  BopArgs a = { c, argv };
  return bop_native_result_args(x->op, x->rt, argc, bop_arg_ntype, &a, an_bop_facts(c, x->op, x->id)) == TY_POLY;
}

/* The same empty-literal seed kind that inference supplied to the row. */
static TyKind bop_seed_ntype(const void *ud, int i) {
  const BopArgs *a = ud;
  return fold_seed_kind(bop_arg_ntype(ud, i), nt_type(a->c->nt, a->argv[i]));
}

/* --plan-check: the row codegen emitted the call with should be the row
   inference answered it with (the same receiver kind, name and result; a
   row guarded on its first argument stands for its unguarded sibling).
   Inside a view the node is being read as another kind on purpose, so only
   calls emitted at view depth 0 are compared, and a node codegen renamed
   is not compared with the row of its original name.
     conflict    inference answered from a different row: the two halves
                 decided the call differently
     unrecorded  inference answered without a row (a rule ahead of the
                 lookup, or a codegen-only row whose result is TY_UNKNOWN
                 and not BOPF_INFERRED)
     respecialized  inference's row is for another receiver kind: the node
                 is emitted more than once with its receiver typed per copy
                 (a yield's value, read per call site), and inference keeps
                 the last copy's answer */
static void plan_check_observe(Compiler *c, int id, TyKind rt, const BuiltinOp *op) {
  if (view_depth() > 0 || !comp_node_plain(c, id) || id < 0 || id >= c->node_cap) return;
  const BuiltinOp *inf = c->bop_inf[id];
  /* A call on a yield's value is emitted once per site of the yield, its
     receiver typed per site, and inference keeps the last site's row (or
     none, when a later pass erased it). The copy is compared with the row
     inference finds for its own site's kind; a copy whose site has no row,
     or another, still reports below. */
  if (!inf || inf->recv != op->recv) {
    int yv = nt_ref(c->nt, id, "receiver");
    TyKind sk;
    if (yv >= 0 && sp_yield_site_type(c, yv, &sk)) inf = an_bop_row_for_kind(c, id, rt);
  }
  /* A row flagged BOPF_INFERRED says inference types the call in a rule of
     its own; inference records no row for it (an_bop_find), so answering
     without one is what the row says. The call still has to have been
     typed: an untyped one stays unrecorded. */
  if (!inf && (op->flags & BOPF_INFERRED) && repr_as_ty(c, id) != TY_UNKNOWN) return;
  /* A different name is a different call: codegen renamed the node to emit
     it (a String bang's value form runs the plain method), so the row
     inference chose for the original name says nothing about this one. */
  if (inf && !sp_streq(inf->name, op->name)) return;
  /* a row whose result turns on the arguments' kinds states it for the
     arguments the call has */
  int argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  BopArgs ba = { c, argv };
  BopArgKind arg_of = op->result == BOPR_ARRAY_SUM_SEED ? bop_seed_ntype : bop_arg_ntype;
  int facts = an_bop_facts(c, op, id);
  if (inf && inf->recv == op->recv && sp_streq(inf->name, op->name) &&
      bop_result_args(inf, rt, argc, arg_of, &ba, facts) == bop_result_args(op, rt, argc, arg_of, &ba, facts)) return;
  /* inference answered from a row that stands for a boxed receiver
     (BOPF_BOXED), and codegen emitted the call typed (the box respecialized,
     a face): the call answers the same whatever the box holds, so the row of
     the kind it was emitted with agrees when it states the same result */
  if (inf && (inf->flags & BOPF_BOXED) && inf->recv != op->recv &&
      bop_result_args(inf, rt, argc, arg_of, &ba, facts) == bop_result_args(op, rt, argc, arg_of, &ba, facts)) return;
  /* a call over a String Range that a pass reached through a `to_a` hop
     (srange_member_hop): inference answered it on the hop's Array of
     Strings, codegen emits the Range's own row. They agree when the two rows
     state the same result */
  if (inf && inf->recv != op->recv) {
    int hv = nt_ref(c->nt, id, "receiver");
    if (hv >= 0 && srange_member_hop(c, hv) >= 0 &&
        bop_result_args(inf, TY_STR_ARRAY, argc, arg_of, &ba, facts) == bop_result_args(op, rt, argc, arg_of, &ba, facts)) return;
  }
  if (inf && inf->recv != op->recv)
    fprintf(stderr, "plan-check: respecialized: node %d %s#%s: codegen row %s, inference row %s\n",
            id, ty_name(rt), op->name, ty_name(op->recv), ty_name(inf->recv));
  else if (inf)
    fprintf(stderr, "plan-check: conflict: node %d %s#%s: codegen row %d..%d -> %s, inference row %s#%s -> %s\n",
            id, ty_name(rt), op->name, op->argc_min, op->argc_max, ty_name(bop_result_args(op, rt, argc, arg_of, &ba, facts)),
            ty_name(inf->recv), inf->name, ty_name(bop_result_args(inf, rt, argc, arg_of, &ba, facts)));
  else
    fprintf(stderr, "plan-check: unrecorded: node %d %s#%s: codegen row %d..%d -> %s, inference answered without a row\n",
            id, ty_name(rt), op->name, op->argc_min, op->argc_max, ty_name(bop_result_args(op, rt, argc, arg_of, &ba, facts)));
}

/* String#unpack(fmt): an Integer Array for a literal format of integer
   directives (an_unpack_lit_type), the boxed values otherwise */
static int emit_op_string_unpack(Compiler *c, const BopCtx *x, Buf *b) {
  BuiltinOp op = *x->op;
  BopCtx y = *x;
  op.arg = repr_as_ty(c, x->id) == TY_INT_ARRAY ? "sp_str_unpack_ints($r, $s0)" : "sp_str_unpack($r, $s0)";
  y.op = &op;
  return emit_op_template(c, &y, b);
}

/* Array#clone / Hash#clone(freeze: v): the copy of dup, frozen for true; nil
   carries the receiver's flag over as plain clone does (the clone row with no
   operand). A value that is no literal was split into literal arms
   (kwb_clone_split). */
static int emit_op_copy_clone(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc; const int *argv = nt_call_args(nt, x->id, &argc);
  if (!argv || argc != 1 || nt_kind(nt, argv[0]) != NK_KeywordHashNode) return 0;
  int fv = kwh_lookup(nt, argv[0], "freeze");
  NodeKind fk = fv >= 0 ? nt_kind(nt, fv) : NK_NilNode;
  if (fk != NK_TrueNode && fk != NK_FalseNode && fk != NK_NilNode) return 0;
  int hash = x->op->recv == BOP_ANY_HASH;
  BuiltinOp op = *x->op;
  BopCtx y = *x;
  if (fk == NK_NilNode) op = *bop_find(x->op->recv, "clone", 0, 0);
  else if (fk == NK_FalseNode) op.arg = hash ? "sp_$HHash_dup($r)" : "sp_$AArray_dup($r)";
  else op.arg = hash ? "({ sp_$HHash *_t$t = sp_$HHash_dup($r); if (_t$t) sp_gc_freeze(_t$t); _t$t; })"
                     : "({ sp_$AArray *_t$t = sp_$AArray_dup($r); if (_t$t) _t$t->frozen = 1; _t$t; })";
  y.op = &op;
  return emit_op_template(c, &y, b);
}

static int (*const bop_emitters[BOPE__COUNT])(Compiler *, const BopCtx *, Buf *) = {
  [BOPE_NONE] = NULL,
  [BOPE_RANGE_CLONE] = emit_op_range_clone,
  [BOPE_RANGE_FREEZE] = emit_op_range_freeze,
  [BOPE_COPY_CLONE] = emit_op_copy_clone,
  [BOPE_TEMPLATE] = emit_op_template,
  [BOPE_PSTATUS_SUCCESS] = emit_op_pstatus_success,
  [BOPE_CLASS_VALUE] = emit_op_class_value,
  [BOPE_PSTATUS_EQ] = emit_op_pstatus_eq,
  [BOPE_FLOAT_RATIONALIZE] = emit_op_float_rationalize,
  [BOPE_STRING_SCAN_CHECKED] = emit_op_string_scan_checked,
  [BOPE_STRING_UNPACK] = emit_op_string_unpack,
  [BOPE_STRING_ASET] = emit_op_string_aset,
  [BOPE_STRING_INSERT] = emit_op_string_insert,
  [BOPE_STRING_CLEAR] = emit_op_string_clear,
  [BOPE_STRING_SLICE] = emit_op_string_slice,
  [BOPE_STRING_BYTESPLICE] = emit_op_string_bytesplice,
  [BOPE_STRING_APPEND_AS_BYTES] = emit_op_string_append_as_bytes,
  [BOPE_STRING_CONCAT_LIST] = emit_op_string_concat_list,
  [BOPE_STRING_PREPEND_LIST] = emit_op_string_prepend_list,
  [BOPE_STRING_DEDUP] = emit_op_string_dedup,
  [BOPE_STRING_SCRUB_BLOCK] = emit_op_string_scrub_block,
  [BOPE_STRING_LINES] = emit_op_string_lines,
  [BOPE_STRING_CASECMP] = emit_op_string_casecmp,
  [BOPE_THREAD_RAISE] = emit_op_thread_raise,
  [BOPE_THREAD_TLS] = emit_op_thread_tls,
  [BOPE_MUTEX_SLEEP] = emit_op_mutex_sleep,
  [BOPE_CONDVAR_WAIT] = emit_op_condvar_wait,
  [BOPE_QUEUE_PUSH] = emit_op_queue_push,
  [BOPE_QUEUE_POP] = emit_op_queue_pop,
  [BOPE_FIBER_RESUME] = emit_op_fiber_resume,
  [BOPE_FIBER_TRANSFER] = emit_op_fiber_transfer,
  [BOPE_FIBER_RAISE] = emit_op_fiber_raise,
  [BOPE_RATIONAL_ROUND] = emit_op_rational_round,
  [BOPE_INT_ROUND] = emit_op_int_round,
  [BOPE_INT_CHR] = emit_op_int_chr,
  [BOPE_INT_AREF] = emit_op_int_aref,
  [BOPE_INT_DIVMOD] = emit_op_int_divmod,
  [BOPE_INT_DIV] = emit_op_int_div,
  [BOPE_INT_GCD_LCM] = emit_op_int_gcd_lcm,
  [BOPE_INT_MODULO] = emit_op_int_modulo,
  [BOPE_INT_REMAINDER] = emit_op_int_remainder,
  [BOPE_INT_GCDLCM] = emit_op_int_gcdlcm,
  [BOPE_INT_CLAMP] = emit_op_int_clamp,
  [BOPE_INT_DIGITS] = emit_op_int_digits,
  [BOPE_INT_BITS] = emit_op_int_bits,
  [BOPE_INT_CEILDIV] = emit_op_int_ceildiv,
  [BOPE_INT_POW] = emit_op_int_pow,
  [BOPE_INT_COERCE] = emit_op_int_coerce,
  [BOPE_INT_EQL] = emit_op_int_eql,
  [BOPE_FLOAT_TO_I] = emit_op_float_to_i,
  [BOPE_FLOAT_CLAMP] = emit_op_float_clamp,
  [BOPE_FLOAT_FDIV] = emit_op_float_fdiv,
  [BOPE_FLOAT_EQL] = emit_op_float_eql,
  [BOPE_FLOAT_EQQ] = emit_op_float_eqq,
  [BOPE_POLY_CASE_OPTIONS] = emit_op_poly_case_options,
  [BOPE_STR_SET_N] = emit_op_str_set_n,
  [BOPE_STR_AFFIX_ANY] = emit_op_str_affix_any,
  [BOPE_HASH_PATTERN] = emit_op_hash_pattern,
  [BOPE_HASH_PATTERN_ALL] = emit_op_hash_pattern_all,
  [BOPE_HASH_DEFAULT_PROC] = emit_op_hash_default_proc,
  [BOPE_HASH_TO_PROC] = emit_op_hash_to_proc,
  [BOPE_HASH_AREF] = emit_op_hash_aref,
  [BOPE_HASH_HAS_KEY] = emit_op_hash_has_key,
  [BOPE_HASH_KEY] = emit_op_hash_key,
  [BOPE_HASH_DEFAULT] = emit_op_hash_default,
  [BOPE_HASH_KEYS] = emit_op_hash_keys,
  [BOPE_HASH_DIG] = emit_op_hash_dig,
  [BOPE_ENV_VALUES_AT] = emit_op_env_values_at,
  [BOPE_HASH_VALUES_AT] = emit_op_hash_values_at,
  [BOPE_HASH_SUBSET] = emit_op_hash_subset,
  [BOPE_HASH_FETCH] = emit_op_hash_fetch,
  [BOPE_HASH_TO_S] = emit_op_hash_to_s,
  [BOPE_HASH_COMPACT_BANG] = emit_op_hash_compact_bang,
  [BOPE_HASH_REHASH] = emit_op_hash_rehash,
  [BOPE_HASH_REPLACE] = emit_op_hash_replace,
  [BOPE_HASH_SET_DEFAULT] = emit_op_hash_set_default,
  [BOPE_HASH_MERGE_SOURCES] = emit_op_hash_merge_sources,
  [BOPE_HASH_MERGE_BANG_MANY] = emit_op_hash_merge_bang_many,
  [BOPE_HASH_SHIFT] = emit_op_hash_shift,
  [BOPE_HASH_DELETE] = emit_op_hash_delete,
  [BOPE_HASH_INVERT] = emit_op_hash_invert,
  [BOPE_HASH_FLATTEN] = emit_op_hash_flatten,
  [BOPE_HASH_TO_A] = emit_op_hash_to_a,
  [BOPE_HASH_NIL_RECV] = emit_op_hash_nil_recv,
  [BOPE_HASH_SORT] = emit_op_hash_sort,
  [BOPE_HASH_FIRST] = emit_op_hash_first,
  [BOPE_HASH_TAKE] = emit_op_hash_take,
  [BOPE_HASH_DROP] = emit_op_hash_drop,
  [BOPE_HASH_ASSOC] = emit_op_hash_assoc,
  [BOPE_HASH_COMPACT] = emit_op_hash_compact,
  [BOPE_ARRAY_BSEARCH] = emit_op_array_bsearch,
  [BOPE_ARRAY_SHIFT_N] = emit_op_array_shift_n,
  [BOPE_ARRAY_CYCLE_N] = emit_op_array_cycle_n,
  [BOPE_ARRAY_LAST] = emit_op_array_last,
  [BOPE_ARRAY_FIRST] = emit_op_array_first,
  [BOPE_ARRAY_POP_SHIFT] = emit_op_array_pop_shift,
  [BOPE_ARRAY_JOIN] = emit_op_array_join,
  [BOPE_ARRAY_PACK_BUFFER] = emit_op_array_pack_buffer,
  [BOPE_ARRAY_SORT_BANG] = emit_op_array_sort_bang,
  [BOPE_ARRAY_SLICE_BANG_RANGE] = emit_op_array_slice_bang_range,
  [BOPE_ARRAY_PLUS] = emit_op_array_plus,
  [BOPE_ARRAY_SETOP] = emit_op_array_setop,
  [BOPE_ARRAY_INTERSECT_P] = emit_op_array_intersect_p,
  [BOPE_ARRAY_REPLACE] = emit_op_array_replace,
  [BOPE_ARRAY_MINMAX] = emit_op_array_minmax,
  [BOPE_ARRAY_SORT] = emit_op_array_sort,
  [BOPE_ARRAY_UNIQ] = emit_op_array_uniq,
  [BOPE_ARRAY_FILL] = emit_op_array_fill,
  [BOPE_ARRAY_NMIN] = emit_op_array_nmin,
  [BOPE_ARRAY_SUM0] = emit_op_array_sum0,
  [BOPE_BOXED_ARRAY_COUNT] = emit_op_boxed_array_count,
  [BOPE_BOXED_ARRAY_ONLY] = emit_op_boxed_array_count,
  [BOPE_BOXED_ARRAY_OR_RANGE] = emit_op_boxed_array_count,
  [BOPE_ARRAY_COMPACT_BANG] = emit_op_array_compact_bang,
  [BOPE_ARRAY_FLATTEN] = emit_op_array_flatten,
  [BOPE_ARRAY_INSERT_N] = emit_op_array_insert_n,
  [BOPE_ARRAY_TRANSPOSE] = emit_op_array_transpose,
  [BOPE_ARRAY_NIL_RECV] = emit_op_array_nil_recv,
  [BOPE_ARRAY_ASSOC] = emit_op_array_assoc,
  [BOPE_ARRAY_COMBINATION] = emit_op_array_combination,
  [BOPE_ARRAY_PRODUCT] = emit_op_array_product,
  [BOPE_ARRAY_VALUES_AT] = emit_op_array_values_at,
  [BOPE_ARRAY_FETCH_VALUES] = emit_op_array_fetch_values,
  [BOPE_ARRAY_FETCH_VALUES0] = emit_op_array_fetch_values0,
  [BOPE_ARRAY_PRED0] = emit_op_array_pred0,
  [BOPE_ARRAY_DIG_N] = emit_op_array_dig_n,
  [BOPE_ARRAY_SUM1] = emit_op_array_sum1,
  [BOPE_ARRAY_CONCAT] = emit_op_array_concat,
  [BOPE_ARRAY_BLOCK_INDEX] = emit_op_array_block_index,
  [BOPE_ARRAY_DELETE] = emit_op_array_delete,
  [BOPE_ARRAY_EACH_INDEX] = emit_op_array_each_index,
  [BOPE_ARRAY_EXTREME] = emit_op_array_extreme,
  [BOPE_ARRAY_FIND] = emit_op_array_find,
  [BOPE_ARRAY_PREPEND] = emit_op_array_prepend,
  [BOPE_ARRAY_INDEX_V] = emit_op_array_index_v,
  [BOPE_ARRAY_CYCLE_ENDLESS] = emit_op_array_cycle_endless,
  [BOPE_ARRAY_SLICE_GROUPS] = emit_op_array_slice_groups,
  [BOPE_ARRAY_JOIN_STR] = emit_op_array_join_str,
  [BOPE_IVAR_REFLECTION] = emit_op_ivar_reflection,
  [BOPE_METHOD_UNBIND] = emit_op_method_unbind,
  [BOPE_METHOD_SUPER_METHOD] = emit_op_method_super_method,
  [BOPE_METHOD_BIND] = emit_op_method_bind,
  [BOPE_METHOD_TO_PROC] = emit_op_method_to_proc,
  [BOPE_METHOD_NAME] = emit_op_method_name,
  [BOPE_METHOD_ORIGINAL_NAME] = emit_op_method_original_name,
  [BOPE_METHOD_SOURCE_LOCATION] = emit_op_method_source_location,
  [BOPE_METHOD_PARAMETERS] = emit_op_method_parameters,
  [BOPE_METHOD_OWNER] = emit_op_method_owner,
  [BOPE_METHOD_RECEIVER] = emit_op_method_receiver,
  [BOPE_METHOD_ARITY] = emit_op_method_arity,
  [BOPE_PROC_PARAMETERS] = emit_op_proc_parameters,
  [BOPE_PROC_SOURCE_LOCATION] = emit_op_proc_source_location,
  [BOPE_ARRAY_PRED_CLASS] = emit_op_array_pred_class,
  [BOPE_KERNEL_STRING] = emit_op_kernel_string,
  [BOPE_KERNEL_CONV] = emit_op_kernel_conv,
  [BOPE_KERNEL_NUMERIC] = emit_op_kernel_numeric,
  [BOPE_KERNEL_FORMAT] = emit_op_kernel_format,
  [BOPE_KERNEL_RAND] = emit_op_kernel_rand,
  [BOPE_KERNEL_INPUT] = emit_op_kernel_input,
  [BOPE_KERNEL_PROCESS] = emit_op_kernel_process,
  [BOPE_KERNEL_INTROSPECT] = emit_op_kernel_introspect,
  [BOPE_KERNEL_OUTPUT] = emit_op_kernel_output,
  [BOPE_KERNEL_FLOW] = emit_op_kernel_flow,
  [BOPE_KERNEL_RAISE] = emit_op_kernel_raise,
  [BOPE_KERNEL_REQUIRE] = emit_op_kernel_require,
  [BOPE_CONV_USER_OK] = emit_op_conv_user_ok,
  [BOPE_IO_FOR_FD] = emit_op_io_for_fd,
  [BOPE_IO_SELECT] = emit_op_io_select,
  [BOPE_IO_COPY_STREAM] = emit_op_io_copy_stream,
  [BOPE_IO_SYSOPEN] = emit_op_io_sysopen,
  [BOPE_IO_IOCTL_LIST] = emit_op_io_ioctl_list,
  [BOPE_IO_SET_WINSIZE] = emit_op_io_set_winsize,
  [BOPE_CLASS_NEW] = emit_op_class_new,
};

/* A reader of a Method whose capture raises wherever it runs (CallPlan.absent), or where its method is closed to it
   (CallPlan.closed): the capture, its NameError, and the row's type's zero, which nothing reads; where the capture's
   cells tell it at the run (CP_CLOSED_RUN), the capture ahead of the row's own answer. 0 for any other row */
static int emit_absent_method_reader(Compiler *c, const BopCtx *x, Buf *b) {
  if (bop_family_of(x->rt) != TY_METHOD || x->op->emit == BOPE_TEMPLATE || x->recv < 0) return 0;
  CallPlan p = cplan_method_call(c, x->id);
  if (!p.absent && !p.closed) return 0;
  /* These readers evaluate the capture themselves, including its
     visibility check. A second evaluation would repeat its effects. */
  if (p.closed == CP_CLOSED_RUN) {
    switch (x->op->emit) {
      case BOPE_METHOD_NAME: case BOPE_METHOD_ORIGINAL_NAME:
      case BOPE_METHOD_UNBIND: case BOPE_METHOD_RECEIVER: case BOPE_METHOD_SUPER_METHOD:
        return 0;
      default: break;
    }
  }
  size_t at = b->len;
  buf_puts(b, "((void)(");
  emit_expr_for_effect(c, x->recv, b);
  if (p.absent || p.closed != CP_CLOSED_RUN) {
    buf_puts(b, "), ");
    emit_unread_value(c, x->id, b);
    buf_puts(b, ")");
    return 1;
  }
  buf_puts(b, "), ");
  if (!bop_emitters[x->op->emit](c, x, b)) {
    buf_erase(b, at, b->len - at);
    return 0;
  }
  buf_puts(b, ")");
  return 1;
}

static int emit_selected_op(Compiler *c, const BopCtx *x, int observe, Buf *b) {
  const BuiltinOp *op = x->op;
  if (!op || op->emit == BOPE_NONE || !bop_emitters[op->emit]) return 0;
  if (!emit_absent_method_reader(c, x, b) && !bop_emitters[op->emit](c, x, b)) return 0;
  if (g_plan_check && observe) plan_check_observe(c, x->id, x->rt, op);
  return 1;
}

/* Boxed receivers can reach a builtin through either a dispatch fallback
   or a staged operation. Both must deliver the representation the caller reads. */
static int emit_boxed_result(Compiler *c, int id, int recv, const char *name, const BuiltinOp *op,
                             int argc, const char *rtext, TyKind slot, int observe, Buf *b) {
  int ret_h = bop_returns_handle(op);
  int slot_h = slot == TY_STRING && native_handle_wanted(c, id);
  TyKind result = bop_native_result(op, TY_POLY);
  BopCtx x = { id, recv, argc, TY_POLY, name, op, rtext, 0 };
  if (ret_h ? (slot == TY_STRING && slot_h) : (!slot_h && result == slot)) return emit_selected_op(c, &x, observe, b);
  if (ret_h) buf_puts(b, slot == TY_POLY ? "sp_strface_box_h(" : "sp_strbuf_read(");
  else buf_puts(b, slot_h ? "sp_poly_as_strbuf(" : "sp_poly_to_s(");
  emit_selected_op(c, &x, observe, b);
  buf_puts(b, ")");
  return 1;
}

/* A row rendered while the node is the builtin arm of its own boxed send
   split (emit_send_blind) is one arm of that dispatch. The node answers
   what the dispatch answers, so do not compare that row with it. */
static int emit_builtin_op_ex(Compiler *c, int id, int recv, TyKind rt, const char *name,
                              const char *rtext, int t0, int stage, int observe, Buf *b) {
  if (recv < 0 && rt != BOP_KERNEL) return 0;
  /* (grapheme_clusters, renamed chars: emit_scalar_call walks clusters) */
  if (rt == TY_STRING && name && sp_streq(name, "chars") && node_is_grapheme(c->nt, id)) return 0;
  /* reverse_each's to_a hop over a Range of objects: it starts from the end, and there may be none */
  if (rt == TY_OBJ_RANGE && nt_int(c->nt, id, "reverse_hop", 0)) {
    int tr = ++g_tmp;
    buf_printf(b, "({ sp_ObjRange *_t%d = ", tr);
    if (rtext) buf_puts(b, rtext);
    else if (t0) buf_printf(b, "_t%d", t0);
    else emit_expr(c, recv, b);
    buf_printf(b, "; if (_t%d->last.tag == SP_TAG_NIL) sp_raise_cls(\"TypeError\", \"can't iterate from NilClass\");"
                  " sp_orange_to_a(_t%d); })", tr, tr);
    return 1;
  }
  int argc = 0;
  const BuiltinOp *op = cplan_builtin_op_row(c, id, rt, name, stage, &argc);
  if (rt == TY_POLY && stage && op && bop_returns_handle(op)) {
    Repr r = repr_of(c, id);
    TyKind slot = r.kind == RK_BOXED ? TY_POLY : r.as_ty;
    if (slot == TY_POLY || slot == TY_STRING)
      return emit_boxed_result(c, id, recv, name, op, argc, rtext, slot, observe && g_arm.send_split != id, b);
  }
  BopCtx x = { id, recv, argc, rt, name, op, rtext, t0 };
  return emit_selected_op(c, &x, observe && g_arm.send_split != id, b);
}

/* See codegen_internal.h. */
int emit_kernel_fn(Compiler *c, int id, int recv, const char *name, int stage, Buf *b) {
  if (sn_guard_pending(c, id)) return 0;
  int argc;
  call_args(c->nt, id, &argc);
  const BuiltinOp *op = bop_kernel_fn(name, argc, nt_ref(c->nt, id, "block") >= 0, stage);
  /* a receiverless call shadowed by self's chain, an undef, or a block-carrying
     top-level def stands down (cplan_kernel_fn_unshadowed; parser's END stays Kernel's) */
  if (!cplan_kernel_fn_unshadowed(c, id, recv, g_cg.self.ie_class_id, g_cg.self.emitting_class_id))
    return 0;
  /* a send whose target is Kernel's function (cplan_send_kernel_fn) is the bare call, after its receiver, which runs
     first where it runs something */
  int send = recv >= 0 && cplan_send_kernel_fn(c, id);
  BopCtx x = { id, send ? -1 : recv, argc, BOP_KERNEL, name, op, NULL, 0 };
  if (!send || !subtree_has_side_effect(c, recv)) return emit_selected_op(c, &x, 0, b);
  Buf call = {0};
  if (!emit_selected_op(c, &x, 0, &call)) { free(call.p); return 0; }
  buf_puts(b, "((void)(");
  emit_expr_for_effect(c, recv, b);
  buf_printf(b, "), %s)", call.p);
  free(call.p);
  return 1;
}

int emit_builtin_handle_call(Compiler *c, int id, Buf *b) {
  if (sn_guard_pending(c, id)) return 0;
  const BuiltinOp *op = cplan_builtin_handle_row(c, id);
  if (!op || op->emit == BOPE_NONE) return 0;
  size_t at = b->len;
  Buf *pre = g_pre;
  size_t pre_at = pre ? pre->len : 0;
  ViewMark mark = view_mark();
  int recv = nt_ref(c->nt, id, "receiver"), argc;
  call_args(c->nt, id, &argc);
  int explicit_kernel = op->recv == BOP_KERNEL && recv >= 0 && nt_kind(c->nt, recv) != NK_SelfNode;
  if (explicit_kernel) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); }
  Repr r = repr_of(c, id);
  int box = !native_handle_wanted(c, id) && r.kind == RK_BOXED;
  /* (the row's handle read as its bytes where the call is: no native handle asked for) */
  int wrap_b = !box && call_handle_read_as_bytes(c, id);
  if (box) buf_puts(b, "sp_strface_box_h(");
  else if (wrap_b) buf_puts(b, "sp_strbuf_read(");
  TyKind rt = op->recv == BOP_BOXED_FALLBACK ? TY_POLY : op->recv;
  BopCtx x = { id, recv, argc, rt, op->name, op, NULL, 0 };
  if (!emit_selected_op(c, &x, g_arm.send_split != id, b)) {
    buf_erase(b, at, b->len - at);
    if (pre && pre != b) buf_erase(pre, pre_at, pre->len - pre_at);
    view_unwind(mark);
    return 0;
  }
  if (box || wrap_b) buf_puts(b, ")");
  if (explicit_kernel) buf_puts(b, ")");
  return 1;
}

/* The result of the actual boxed fallback, adapted to the containing
   call or switch's result slot. A dynamic display may answer any Ruby
   value. The Symbol-only id2name arm answers a String handle or raises. */
int emit_builtin_boxed_fallback(Compiler *c, int id, int recv, const char *name,
                               const char *rtext, TyKind slot, Buf *b) {
  int argc;
  const BuiltinOp *op = cplan_boxed_fallback_row(c, id, name, slot, &argc);
  if (!op) return 0;
  return emit_boxed_result(c, id, recv, name, op, argc, rtext, slot, 0, b);
}

int emit_builtin_op_text(Compiler *c, int id, int recv, TyKind rt, const char *name,
                         const char *rtext, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, rtext, 0, 0, 1, b);
}

/* A row rendered as one arm of a boxed dispatch: the node answers what the
   dispatch answers, so the row is not compared with inference's for the
   node (--plan-check). t0 is the dispatch's temp for the row's $T, or 0 */
int emit_builtin_op_arm_text(Compiler *c, int id, int recv, TyKind rt, const char *name,
                             const char *rtext, int t0, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, rtext, t0, 0, 0, b);
}

/* With no class-side switch, the Class row takes the dispatch's held
   operands. Only a row asking for a Class reads one out of a box. The
   boxed Module#include? row must see nil so it can raise TypeError. */
void emit_poly_class_row(Compiler *c, const char *name, const PolyTemps *T, Buf *b) {
  int recv = nt_ref(c->nt, T->id, "receiver"), argc;
  if (recv < 0) return;
  const BuiltinOp *op = cplan_builtin_op_row(c, T->id, TY_CLASS, name, 0, &argc);
  if (!op || op->emit == BOPE_NONE || argc != T->pos_argc) return;
  char crt[48];
  snprintf(crt, sizeof crt, "sp_unbox_class(_t%d)", T->tv);
  BopCtx x = { T->id, recv, argc, TY_CLASS, name, op, crt, T->tv };
  int mark = g_argov.n;
  for (int i = 0; i < argc; i++) {
    BopKinds guard = i == 0 ? op->arg0 : i == 1 ? op->arg1 : 0;
    if (guard == BOP_K(TY_CLASS) && T->atmp_ty[i] == TY_POLY)
      view_bind_temp_read(T->argv[i], "sp_unbox_class", T->atmp[i]);
    else view_bind_temp(T->argv[i], T->atmp[i]);
  }
  Buf cb = {0};
  if (emit_selected_op(c, &x, 0, &cb))
    buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS) _t%d = %s%s%s;\nelse ", T->tv, T->tr,
               T->ret == TY_POLY ? "sp_box_bool(" : "", cb.p ? cb.p : "0", T->ret == TY_POLY ? ")" : "");
  view_unbind(mark);
  free(cb.p);
}

/* A row rendered as one arm of a boxed dispatch whose answer is a boxed
   value: the call through the row of kind rt (the receiver read as that
   kind, by a view), its answer boxed by the row's result kind. 0 and
   nothing written when no row has the call, its emitter declines, or its
   answer is a kind with nothing to box it by. */
int emit_builtin_op_arm_boxed(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b) {
  if (recv < 0 && rt != BOP_KERNEL) return 0;
  int argc;
  const BuiltinOp *op = cplan_builtin_op_row(c, id, rt, name, 0, &argc);
  if (!op || op->emit == BOPE_NONE) return 0;
  int n;
  const int *argv = call_args(c->nt, id, &n);
  BopArgs a = { c, argv };
  TyKind res = bop_native_result_args(op, rt, argc, bop_arg_ntype, &a, an_bop_facts(c, op, id));
  const TyTraits *tr = ty_traits_of(res);
  if (ty_is_unknown_or_void(res)) return 0;   /* a kind inference types in a rule of its own */
  if (res != TY_POLY && res != TY_STRING && !(tr && tr->box_text)) return 0;
  Buf ab; memset(&ab, 0, sizeof ab);
  BopCtx x = { id, recv, argc, rt, name, op, NULL, 0 };
  if (!emit_selected_op(c, &x, 0, &ab)) { free(ab.p); return 0; }
  if (res == TY_POLY) buf_puts(b, ab.p ? ab.p : "sp_box_nil()");
  else emit_boxed_repr(c, repr_rendered(c, res, bop_returns_handle(op)), ab.p ? ab.p : "", b);
  free(ab.p);
  return 1;
}

int emit_builtin_kernel_dispatch_arm(Compiler *c, int id, const char *name, TyKind slot, Buf *b) {
  if (slot == TY_POLY) return emit_builtin_op_arm_boxed(c, id, -1, BOP_KERNEL, name, b);
  int argc;
  const BuiltinOp *op = cplan_builtin_op_row(c, id, BOP_KERNEL, name, 0, &argc);
  if (!op) return 0;
  BopCtx x = { id, -1, argc, BOP_KERNEL, name, op, NULL, 0 };
  int read = slot == TY_STRING && bop_returns_handle(op);
  if (read) {
    Buf arm = {0};
    int emitted = emit_selected_op(c, &x, 0, &arm);
    if (emitted) buf_printf(b, "sp_strbuf_read(%s)", arm.p);
    free(arm.p);
    return emitted;
  }
  return emit_selected_op(c, &x, 0, b);
}

int emit_builtin_op_tmp(Compiler *c, int id, int recv, TyKind rt, const char *name,
                        int t0, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, NULL, t0, 0, 1, b);
}

int emit_builtin_op_operands(Compiler *c, int id, const BuiltinOp *op, const int *argv, int argc, Buf *b) {
  if (!op) return 0;
  BopCtx x = { id, -1, argc, op->recv, op->name, op, NULL, 0, argv };
  return emit_selected_op(c, &x, 0, b);
}

int emit_builtin_op(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, NULL, 0, 0, 1, b);
}

int emit_builtin_op_stage(Compiler *c, int id, int recv, TyKind rt, const char *name,
                          int stage, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, NULL, 0, stage, 1, b);
}

/* See codegen_internal.h. */
int emit_builtin_class_op(Compiler *c, int id, const char *cls, const char *name, Buf *b) {
  int argc;
  call_args(c->nt, id, &argc);
  const BuiltinClassOp *cop = cplan_builtin_class_row(c, id, cls);
  BopCtx x = { id, nt_ref(c->nt, id, "receiver"), argc, TY_CLASS, name, cop ? &cop->op : NULL, NULL, 0 };
  return emit_selected_op(c, &x, 1, b);
}

/* The call emitted through the row of its name that guards no argument kind,
   whatever the arguments are read as: a boxed index that may be a Range is
   viewed as an Integer to emit the element branch, and the row of an
   Integer index would state a result the held branch does not take. */
int emit_builtin_op_unguarded(Compiler *c, int id, int recv, TyKind rt, const char *name, Buf *b) {
  return emit_builtin_op_ex(c, id, recv, rt, name, NULL, 0, -1, 1, b);
}
