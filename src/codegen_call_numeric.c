/* codegen_call_numeric.c -- the builtin-op emitters of Integer, Float, Complex
   and Rational (plus Bignum) that are more than one C expression around the
   receiver and its operands; the rest are templates in builtin_ops.c. A boxed Integer,
   Float or Dir reaches the rows of its own kind here too (poly_kind_arms_open). Each answers 1
   when it emitted the call, 0 (having emitted nothing) to leave it to the
   chain after the lookup. */

#include "codegen_internal.h"
#include "builtin_ops.h"
#include "codegen_call_arms.h"
#include "repr.h"

/* A Rational rounding call's digit count is a plain Integer (or a Bignum,
   which the Integer conversion takes): any other kind is boxed for
   sp_rational_digits, which raises CRuby's "not an integer" for it. */
static int rat_digits_plain(Compiler *c, int node) {
  TyKind t = repr_as_ty(c, node);
  return (t == TY_INT && !repr_opt_producer(c, node)) || t == TY_BIGINT;
}

/* Rational#round / #floor / #ceil / #truncate with a digit count, a
   `half:` keyword, or both. The arm reads the shape of the arguments (a
   keyword hash, an Integer literal), not their kinds. */
int emit_op_rational_round(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = x->name;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  /* `round(half: mode)` on a Rational, with or without a digit count.
     The mode used to be read as a literal `:even` / `:down` / `:up` and
     nothing else, so a String, a Symbol out of a variable and a `**`
     source were all silently the half-up default, and a digit count
     alongside the keyword had no arm at all (#3047). One reader, shared
     with the Float, Integer and boxed arms, settles what the call said;
     the mode reaches the runtime as the value it was written as. */
  if ((argc == 1 || argc == 2) && nt_argv_kwh(nt, argv, argc) >= 0 &&
      is_round_family(name)) {
    RoundKw kw; round_kw_read(c, argv[argc - 1], &kw);
    /* the class the call answers, chosen exactly as infer_type's Rational
       rule chooses it once the keyword hash is peeled off */
    int nd_lit = (argc == 2 &&
                  nt_kind(nt, argv[0]) == NK_IntegerNode);
    long long nd_val = nd_lit ? nt_int(nt, argv[0], "value", 0) : 0;
    const char *fn = argc == 1  ? "sp_rational_round_half_i"
                   : !nd_lit    ? "sp_rational_round_half_v"
                   : nd_val > 0 ? "sp_rational_round_half_r"
                                : "sp_rational_round_half_i";
    const char *zero = argc == 1  ? "(sp_int)0"
                     : !nd_lit    ? "sp_box_nil()"
                     : nd_val > 0 ? "sp_rational_new(0, 1)"
                                  : "(sp_int)0";
    int tr = ++g_tmp, tn = -1;
    buf_printf(b, "({ sp_Rational _t%d = ", tr); emit_expr(c, recv, b); buf_puts(b, "; ");
    int dplain = argc != 2 || rat_digits_plain(c, argv[0]);
    if (argc == 2) {
      tn = ++g_tmp;
      if (dplain) { buf_printf(b, "sp_int _t%d = ", tn); emit_int_expr(c, argv[0], b); buf_puts(b, "; "); }
      else {
        emit_root_boxed_node(c, argv[0], tn, " ", b);
      }
    }
    /* only #round takes a tie-break mode. CRuby's words for a Rational
       are its own -- `not an integer`, not the Float and Integer paths'
       "no implicit conversion of Hash into Integer" -- and with a digit
       count as well it is the arity it complains about first. The
       receiver, the digit count and the keyword values are all evaluated
       before that: the hash is built before the call rejects it. */
    if (name[0] != 'r') {
      buf_printf(b, "(void)_t%d; ", tr);
      emit_round_kw_effects(c, &kw, b);
      if (argc == 2)
        buf_puts(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments"
                    " (given 2, expected 0..1)\"); ");
      else buf_puts(b, "sp_raise_cls(\"TypeError\", \"not an integer\"); ");
      buf_printf(b, "%s; })", zero);
      return 1;
    }
    int tm = emit_round_kw_binds(c, &kw, b);
    buf_printf(b, "%s(_t%d, ", fn, tr);
    if (tn >= 0) buf_printf(b, dplain ? "_t%d" : "sp_rational_digits(_t%d)", tn); else buf_puts(b, "0");
    if (tm >= 0) buf_printf(b, ", _t%d); })", tm);
    else buf_puts(b, ", sp_box_nil()); })");
    return 1;
  }
  /* round/truncate/floor/ceil with a literal precision: nd > 0 keeps a
     Rational, nd <= 0 realizes the Integer value (.num of the den-1 result). */
  if (is_round_family(name) && argc == 1 &&
      nt_kind(nt, argv[0]) == NK_IntegerNode) {
    long long nd = nt_int(nt, argv[0], "value", 0);
    const char *fn = name[0] == 'r' ? "round"
                   : name[0] == 't' ? "truncate"
                   : name[0] == 'f' ? "floor" : "ceil";
    buf_printf(b, "%ssp_rational_%s_prec(", nd > 0 ? "" : "(", fn);
    emit_expr(c, recv, b);
    buf_printf(b, ", %lld)%s", nd, nd > 0 ? "" : ".num)");
    return 1;
  }
  /* Non-literal precision: the result class depends on the runtime value
     (Rational for nd > 0, Integer otherwise), so box to poly and choose at
     runtime. Both operands are value types -- nothing to GC-root. */
  if (is_round_family(name) && argc == 1) {
    const char *fn = name[0] == 'r' ? "round" : name[0] == 't' ? "truncate"
                   : name[0] == 'f' ? "floor" : "ceil";
    int tr = ++g_tmp, tn = ++g_tmp;
    buf_printf(b, "({ sp_Rational _t%d = ", tr); emit_expr(c, recv, b);
    /* A boxed precision is an sp_RbVal struct, which cannot be C-cast to
       an integer at all -- the generated C stopped compiling the moment
       the argument widened to poly (the same cast Rational()'s own
       constructor had to give up, #3184). */
    buf_printf(b, "; sp_int _t%d = ", tn);
    if (rat_digits_plain(c, argv[0])) emit_int_expr(c, argv[0], b);
    else { buf_puts(b, "sp_rational_digits("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
    buf_printf(b, "; _t%d > 0 ? sp_box_rational(sp_rational_%s_prec(_t%d, _t%d))"
                  " : sp_box_int(sp_rational_%s_prec(_t%d, _t%d).num); })",
               tn, fn, tr, tn, fn, tr, tn);
    return 1;
  }
  return 0;
}

/* Keep Float digits unconverted until the keyword expressions have run, and digits that are not an Integer
   for sure (nil, a boxed value) too: CRuby raises their TypeError after it evaluates every argument.
   1 for a Float, 2 for such a value, 0 for an Integer: emit_round_precision_read reads it */
int emit_round_precision_bind(Compiler *c, int node, int temp, Buf *b) {
  TyKind t = repr_as_ty(c, node);
  int is_float = t == TY_FLOAT, boxed = !is_float && (t == TY_NIL || repr_of(c, node).kind == RK_BOXED);
  if (boxed) {
    emit_root_boxed_node(c, node, temp, " ", b);
    return 2;
  }
  buf_printf(b, "%s _t%d = ", is_float ? "sp_float" : "sp_int", temp);
  if (is_float) emit_scalar_operand(c, node, "0", b);
  else emit_int_expr(c, node, b);
  buf_puts(b, "; ");
  return is_float;
}
void emit_round_precision_read(int how, int temp, Buf *b) {
  buf_printf(b, how == 1 ? "sp_float_arg_i(_t%d)" : how == 2 ? "sp_poly_arg_int_chk(_t%d)" : "_t%d", temp);
}

/* Integer#div / #modulo given an operand with no number in it (a String,
   a Symbol, nil, a boolean, an Array, a Hash, a Class): CRuby's coerce failure,
   over the receiver's text `r`. */
static int int_divisor_coerce_fail(Compiler *c, const char *r, int arg, Buf *b) {
  TyKind at = repr_as_ty(c, arg);
  if (!(at == TY_STRING || at == TY_NIL || at == TY_SYMBOL || at == TY_BOOL || at == TY_CLASS ||
        ty_is_array(at) || ty_is_hash(at))) return 0;
  int ta = ++g_tmp;
  buf_printf(b, "({ (void)(%s); sp_RbVal _t%d = ", r, ta); emit_boxed(c, arg, b);
  buf_printf(b, "; sp_raise_cls(\"TypeError\", sp_sprintf(\"%%s can't be coerced into Integer\", "
                "sp_cmperr_desc(_t%d))); (sp_int)0; })", ta);
  return 1;
}

int emit_op_int_round(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  const NodeTable *nt = c->nt;
  int id = x->id, argc = 0;
  const int *argv = call_args(nt, id, &argc);
  const char *r = x->rtext;
  int is_round = x->name[0] == 'r';
  if ((argc == 1 || argc == 2) && nt_argv_kwh(nt, argv, argc) >= 0) {
    RoundKw kw; round_kw_read(c, argv[argc - 1], &kw);
    int tr = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = (%s); ", tr, r);
    if (argc == 2) {
      int tn = ++g_tmp;
      int nd_float = emit_round_precision_bind(c, argv[0], tn, b);
      if (!is_round) {
        emit_round_kw_effects(c, &kw, b);
        buf_printf(b, "(void)_t%d; (void)_t%d;"
                      " sp_raise_cls(\"ArgumentError\", \"wrong number of"
                      " arguments (given 2, expected 0..1)\"); (sp_int)0; })", tr, tn);
      } else {
        int tm = emit_round_kw_binds(c, &kw, b);
        buf_printf(b, "sp_int_round_half_v(_t%d, ", tr);
        emit_round_precision_read(nd_float, tn, b);
        buf_puts(b, ", ");
        if (tm >= 0) buf_printf(b, "_t%d", tm); else buf_puts(b, "sp_box_nil()");
        buf_puts(b, repr_as_ty(c, id) == TY_POLY ? "); })" : ").v.i; })");
      }
    } else if (!is_round) {
      emit_round_kw_effects(c, &kw, b);
      buf_printf(b, "(void)_t%d; ", tr);
      buf_puts(b, "sp_raise_cls(\"TypeError\", \"no implicit conversion of Hash"
                  " into Integer\"); (sp_int)0; })");
    } else {
      emit_round_kw_effects(c, &kw, b);
      buf_printf(b, "_t%d; })", tr);
    }
    return 1;
  }
  if (argc != 1) return 0;
  if (repr_as_ty(c, id) == TY_POLY) {
    buf_printf(b, "sp_int_round_digits_v('%c', %s, ", x->name[0], r);
    emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  } else {
    buf_printf(b, "sp_int_%s(%s, ", x->name, r);
    emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

int emit_op_int_chr(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  emit_int_chr_enc(c, x->id, b, argv[0], x->rtext);
  return 1;
}

int emit_op_int_aref(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  const char *r = x->rtext;
  if (argc == 1) {
    if (repr_as_ty(c, argv[0]) == TY_RANGE || repr_as_ty(c, argv[0]) == TY_FLOAT_RANGE) {
      /* (the bounds read by to_int, an infinite Float one a FloatDomainError) */
      int trb = ++g_tmp;
      buf_printf(b, "({ sp_Range _t%d = %s(", trb, repr_as_ty(c, argv[0]) == TY_RANGE ? "sp_int_aref_range" : "sp_int_aref_frange");
      emit_expr(c, argv[0], b);
      buf_printf(b, "); sp_int_bit_range_of((%s), _t%d); })", r, trb);
    } else if (repr_of(c, argv[0]).big) {
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_printf(b, "); (sp_int)((%s) < 0 ? 1 : 0); })", r);
    } else {
      Repr ar = repr_of(c, argv[0]);
      if (ar.kind == RK_BOXED && ar.as_ty != TY_FLOAT) {
        buf_printf(b, "sp_int_aref_poly((%s), ", r); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      } else {
        buf_printf(b, "sp_int_bit((%s), ", r);
        if (ar.as_ty == TY_FLOAT || ar.kind == RK_BOXED || node_num_own_to_int(c, argv[0])) {
          buf_puts(b, "sp_poly_bit_index_arg("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
        } else emit_to_int_expr(c, argv[0], b);
        buf_puts(b, ")");
      }
    }
    return 1;
  }
  if (argc == 2) {
    buf_printf(b, "sp_int_bit_range((%s)", r);
    for (int k = 0; k < 2; k++) {
      int own = node_may_own_to_int(c, argv[k]);
      buf_puts(b, own ? ", sp_poly_bit_index_arg(" : ", ");
      if (own) emit_boxed(c, argv[k], b);
      else emit_to_int_expr(c, argv[k], b);
      if (own) buf_puts(b, ")");
    }
    buf_puts(b, ")");
    return 1;
  }
  return 0;
}

int emit_op_int_divmod(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int id = x->id, argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  TyKind ret = repr_as_ty(c, id);
  if (a0 == TY_FLOAT) {
    int tb = ++g_tmp, tq = ++g_tmp, tm = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_float _t%d = ", tb); emit_expr(c, argv[0], b);
    buf_printf(b, "; sp_float _t%d, _t%d; sp_flo_divmod((sp_float)(%s), _t%d, &_t%d, &_t%d);"
                  " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_PolyArray_push(_t%d, sp_box_divmod_q(_t%d));"
                  " sp_PolyArray_push(_t%d, sp_box_float(_t%d)); _t%d; })",
               tq, tm, r, tb, tq, tm, o, o, o, tq, o, tm, o);
  } else if (a0 == TY_COMPLEX) {
    /* the Complex's NoMethodError (sp_poly_complex_divisor) */
    if (ret == TY_POLY_ARRAY) {
      buf_printf(b, "sp_poly_to_poly_array(sp_poly_divmod(sp_box_int(%s), ", r);
      emit_boxed(c, argv[0], b); buf_puts(b, "))");
    } else {
      const char *dv = default_value_from_compiler(c, ret);
      buf_printf(b, "({ (void)sp_poly_divmod(sp_box_int(%s), ", r);
      emit_boxed(c, argv[0], b); buf_printf(b, "); %s; })", dv ? dv : "0");
    }
  } else if (ret == TY_POLY_ARRAY && a0 == TY_INT) {
    buf_printf(b, "sp_poly_to_poly_array(sp_poly_divmod(sp_box_int(%s), ", r);
    emit_boxed(c, argv[0], b); buf_puts(b, "))");
  } else if (repr_of(c, argv[0]).kind == RK_BOXED && ret == TY_POLY_ARRAY) {
    buf_printf(b, "sp_poly_to_poly_array(sp_poly_divmod(sp_box_int(%s), ", r);
    emit_expr(c, argv[0], b); buf_puts(b, "))");
  } else if (a0 == TY_BIGINT && ret == TY_POLY_ARRAY) {
    buf_printf(b, "sp_poly_to_poly_array(sp_poly_divmod(sp_box_int(%s), sp_box_bigint(", r);
    emit_expr(c, argv[0], b); buf_puts(b, ")))");
  } else if (a0 == TY_RATIONAL) {
    int ta = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = (%s); sp_int_rat_divmod(_t%d, ", ta, r, ta);
    emit_expr(c, argv[0], b); buf_puts(b, "); })");
  } else {
    int tr = ++g_tmp, tb = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = (%s); sp_int _t%d = ", tr, r, tb);
    if (!emit_int_opnd_maybe_nil(c, argv[0], 0, b)) emit_int_expr(c, argv[0], b);
    buf_printf(b, "; sp_IntArray *_t%d = sp_IntArray_new(); sp_IntArray_push(_t%d, ", o, o);
    emit_int_divmod_open(c, id, "divmod", "sp_idiv", argv[0], b);
    buf_printf(b, "_t%d, _t%d)); sp_IntArray_push(_t%d, sp_imod(_t%d, _t%d)); _t%d; })", tr, tb, o, tr, tb, o);
  }
  return 1;
}

int emit_op_int_div(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int id = x->id, argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
    int tx = ++g_tmp, tn = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = (%s); sp_float _t%d = ", tx, r, tn);
    emit_expr(c, argv[0], b);
    buf_printf(b, "; sp_float_div_%s((sp_float)_t%d, _t%d); })",
               repr_of(c, id).kind == RK_BOXED ? "v" : "i", tx, tn);
  } else if (repr_of(c, argv[0]).big) {
    emit_int_big_call_held(c, "sp_bigint_to_int(sp_bigint_div(", r, argv[0], "))", b);
  } else if (nt_kind(c->nt, argv[0]) == NK_SplatNode) {
    /* `n.div(*args)` where a program's own `div` kept the splat whole (the
       Integer arm of a send by a computed name): the array holds the one
       divisor, or the call is CRuby's ArgumentError */
    int ta = ++g_tmp, tr = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = (%s); sp_PolyArray *_t%d = ", tr, r, ta);
    emit_expr(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray_length(_t%d) == 1 ? ", ta, ta);
    if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "sp_poly_div_m(sp_box_int(_t%d), sp_PolyArray_get(_t%d, 0)) : (sp_raise_cls(\"ArgumentError\", sp_sprintf(\"wrong number of arguments (given %%lld, expected 1)\", (long long)sp_PolyArray_length(_t%d))), sp_box_nil()); })", tr, ta, ta);
    else buf_printf(b, "sp_int_div_poly(_t%d, sp_PolyArray_get(_t%d, 0)) : (sp_raise_cls(\"ArgumentError\", sp_sprintf(\"wrong number of arguments (given %%lld, expected 1)\", (long long)sp_PolyArray_length(_t%d))), 0); })", tr, ta, ta);
  } else if (repr_of(c, argv[0]).kind == RK_BOXED) {
    if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "sp_poly_div_m(sp_box_int(%s), ", r);
    else buf_printf(b, "sp_int_div_poly(%s, ", r);
    emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else if (int_divisor_coerce_fail(c, r, argv[0], b)) {
  } else {
    emit_int_divmod_open(c, id, "div", "sp_idiv", argv[0], b);
    buf_printf(b, "%s, ", r); emit_int_divisor(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

int emit_op_int_gcd_lcm(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  if (a0 == TY_FLOAT || a0 == TY_STRING || a0 == TY_NIL || a0 == TY_BOOL ||
      a0 == TY_SYMBOL || ty_is_array(a0) || ty_is_hash(a0)) {
    buf_puts(b, "({ (void)(");
    emit_expr_for_effect(c, argv[0], b);
    buf_printf(b, "); sp_raise_cls(\"TypeError\", \"not an integer\"); (sp_int)(%s); })", r);
    return 1;
  }
  int is_gcd = x->op->arg[0] == 'g';
  if (repr_of(c, argv[0]).big) {
    emit_int_big_call_held(c, is_gcd ? "sp_bigint_to_int(sp_bigint_gcd(" : "sp_bigint_lcm(",
                           r, argv[0], is_gcd ? "))" : ")", b);
  } else if (repr_of(c, argv[0]).kind == RK_BOXED && nt_kind(c->nt, argv[0]) != NK_SplatNode) {
    /* (by its value: an Integer of either size, or CRuby's TypeError) */
    int boxed = repr_of(c, x->id).kind == RK_BOXED;
    buf_printf(b, "%ssp_poly_int_%s(sp_box_int(%s), ", boxed ? "" : "sp_poly_arg_int_chk(", x->op->arg, r);
    emit_boxed(c, argv[0], b);
    buf_puts(b, boxed ? ")" : "))");
  } else {
    buf_printf(b, "sp_%s(%s, ", x->op->arg, r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

int emit_op_int_modulo(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int id = x->id, argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  if (a0 == TY_BIGINT && repr_as_ty(c, id) == TY_BIGINT) {
    emit_int_big_call_held(c, "sp_bigint_mod(", r, argv[0], ")", b);
  } else if (int_divisor_coerce_fail(c, r, argv[0], b)) {
  } else if (a0 == TY_FLOAT) {
    buf_printf(b, "sp_fmod((sp_float)(%s), ", r); emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else if (a0 == TY_RATIONAL) {
    buf_printf(b, "sp_int_rat_mod(%s, ", r); emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else if (a0 == TY_COMPLEX && repr_of(c, id).kind == RK_BOXED) {
    /* (the Complex's NoMethodError, sp_poly_complex_divisor) */
    buf_printf(b, "sp_poly_modulo(sp_box_int(%s), ", r); emit_boxed(c, argv[0], b); buf_puts(b, ")");
  } else if (repr_of(c, argv[0]).kind == RK_BOXED) {
    if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "sp_poly_modulo(sp_box_int(%s), ", r);
    else buf_printf(b, "sp_int_modulo_boxed(%s, ", r);
    emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else {
    emit_int_divmod_open(c, id, "modulo", "sp_imod", argv[0], b);
    buf_printf(b, "%s, ", r); emit_int_divisor(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

/* An Integer's remainder or ceildiv by a divisor held boxed (a send by a
   run-time name shares one with its other arms): an Integer divides in C,
   any other value through the boxed method, which coerces it or raises
   CRuby's TypeError. That answer can be no Integer (13.remainder(2.5) is
   0.5), which the call's Integer slot cannot hold: NotImplementedError. */
static void emit_int_boxed_divisor(Compiler *c, const char *r, int arg, const char *ifn, const char *pfn,
                                   const char *mname, Buf *b) {
  int tr = ++g_tmp, tv = ++g_tmp, tq = ++g_tmp;
  buf_printf(b, "({ sp_int _t%d = %s; sp_RbVal _t%d = ", tr, r, tv);
  emit_boxed(c, arg, b);
  buf_printf(b, "; sp_int _t%d; if (_t%d.tag == SP_TAG_INT) _t%d = %s(_t%d, _t%d.v.i); else { "
                "SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _q%d = %s(sp_box_int(_t%d), _t%d); "
                "if (_q%d.tag != SP_TAG_INT) sp_raise_cls(\"NotImplementedError\", "
                "\"spinel: Integer#%s answering other than an Integer where an Integer is compiled\"); "
                "_t%d = _q%d.v.i; } _t%d; })",
             tq, tv, tq, ifn, tr, tv, tv, tq, pfn, tr, tv, tq, mname, tq, tq, tq);
}

int emit_op_int_remainder(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  if (a0 == TY_FLOAT) {
    int tb = ++g_tmp;
    buf_printf(b, "({ sp_float _t%d = ", tb); emit_expr(c, argv[0], b);
    buf_printf(b, "; _t%d == 0 ? (sp_raise_cls(\"ZeroDivisionError\", \"divided by 0\"), 0.0)"
                  " : (sp_float)(%s) - _t%d * trunc((sp_float)(%s) / _t%d); })",
               tb, r, tb, r, tb);
  } else if (a0 == TY_RATIONAL) {
    buf_printf(b, "sp_int_rat_rem(%s, ", r); emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else if (repr_of(c, argv[0]).kind == RK_BOXED || repr_of(c, argv[0]).big) {
    emit_int_boxed_divisor(c, r, argv[0], "sp_iremainder", "sp_poly_remainder", "remainder", b);
  } else {
    buf_printf(b, "sp_iremainder(%s, ", r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

int emit_op_int_gcdlcm(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
    buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
    buf_printf(b, "); (void)(%s); sp_raise_cls(\"TypeError\", \"not an integer\");"
                  " sp_IntArray_new(); })", r);
  } else {
    int ta = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = ", ta); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; sp_IntArray *_t%d = sp_IntArray_new(); sp_IntArray_push(_t%d, sp_gcd(%s, _t%d));"
                  " sp_IntArray_push(_t%d, sp_lcm(%s, _t%d)); _t%d; })", o, o, r, ta, o, r, ta, o);
  }
  return 1;
}

/* An Integer's or a Float's clamp with one argument that is no Range for
   sure (nil, a number, a String, an object): CRuby's TypeError naming its
   class, once the receiver and the argument have run */
static int emit_clamp_not_range(Compiler *c, int id, const char *r, int arg, Buf *b) {
  TyKind t0 = repr_as_ty(c, arg);
  if (repr_of(c, arg).kind == RK_BOXED || ty_is_untyped(t0) || ty_is_range(t0) || t0 == TY_POLY) return 0;
  int ta = ++g_tmp;
  buf_printf(b, "({ (void)(%s); sp_RbVal _t%d = ", r, ta); emit_boxed(c, arg, b);
  buf_printf(b, "; sp_raise_cls(\"TypeError\", sp_sprintf(\"wrong argument type %%s (expected Range)\", sp_convert_src_name(_t%d))); ", ta);
  const char *ct = c_type_name(repr_as_ty(c, id));
  if (repr_of(c, id).kind == RK_BOXED || !ct) buf_puts(b, "sp_box_nil(); })");
  else buf_printf(b, "(%s)0; })", ct);
  return 1;
}

int emit_op_int_clamp(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  const NodeTable *nt = c->nt;
  int id = x->id, argc = 0;
  const int *argv = call_args(nt, id, &argc);
  const char *r = x->rtext;
  if (argc == 2) {
    TyKind t0 = repr_as_ty(c, argv[0]), t1 = repr_as_ty(c, argv[1]);
    if (t0 == TY_NIL || t1 == TY_NIL) {
      buf_printf(b, "sp_num_clamp_open(sp_box_int(%s), ", r); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    } else if (t0 == TY_FLOAT || t1 == TY_FLOAT || t0 == TY_POLY || t1 == TY_POLY ||
               t0 == TY_RATIONAL || t1 == TY_RATIONAL || t0 == TY_BIGINT || t1 == TY_BIGINT) {
      buf_printf(b, "sp_num_clamp(sp_box_int(%s), ", r); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    } else {
      buf_printf(b, "sp_int_clamp_ck(%s, ", r); emit_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_expr(c, argv[1], b); buf_puts(b, ")");
    }
    return 1;
  }
  if (argc == 1 && emit_clamp_not_range(c, id, r, argv[0], b)) return 1;
  if (argc == 1) {
    TyKind t0 = repr_as_ty(c, argv[0]);
    if (t0 == TY_POLY) {
      Buf cb; memset(&cb, 0, sizeof cb);
      buf_printf(&cb, "sp_poly_clamp_range_box(sp_box_int(%s), ", r); emit_boxed(c, argv[0], &cb); buf_puts(&cb, ")");
      if (repr_of(c, id).kind == RK_BOXED) buf_puts(b, cb.p);
      else emit_unbox_text(c, repr_as_ty(c, id), cb.p, b);
      free(cb.p);
      return 1;
    }
    if (t0 == TY_FLOAT_RANGE) {
      int tv3 = ++g_tmp;
      buf_printf(b, "({ sp_int _t%d = (%s); sp_FloatRange _fr%d = ", tv3, r, tv3); emit_expr(c, argv[0], b);
      buf_printf(b, "; (sp_int_flt_cmp(_t%d, _fr%d.first) < 0) ? sp_box_float(_fr%d.first)"
                    " : (sp_int_flt_cmp(_t%d, _fr%d.last) == 1) ? sp_box_float(_fr%d.last)"
                    " : sp_box_int(_t%d); })", tv3, tv3, tv3, tv3, tv3, tv3, tv3);
      return 1;
    }
    if (t0 == TY_RANGE && nt_kind(nt, argv[0]) == NK_RangeNode &&
        ((nt_ref(nt, argv[0], "left") >= 0 && repr_as_ty(c, nt_ref(nt, argv[0], "left")) == TY_FLOAT) ||
         (nt_ref(nt, argv[0], "right") >= 0 && repr_as_ty(c, nt_ref(nt, argv[0], "right")) == TY_FLOAT))) {
      int lo3 = nt_ref(nt, argv[0], "left"), hi3 = nt_ref(nt, argv[0], "right");
      int tv3 = ++g_tmp;
      buf_printf(b, "({ sp_int _t%d = (%s);", tv3, r);
      /* an excluded end cannot clamp, as CRuby says (after the receiver) */
      if (hi3 >= 0 && nt_kind(nt, hi3) != NK_NilNode && nt_range_excl(nt, argv[0]))
        buf_puts(b, " sp_raise_cls(\"ArgumentError\", \"cannot clamp with an exclusive range\");");
      buf_printf(b, " sp_float _lo%d = ", tv3);
      if (lo3 >= 0) emit_float_expr(c, lo3, b); else buf_puts(b, "-HUGE_VAL");
      buf_printf(b, "; sp_float _hi%d = ", tv3);
      if (hi3 >= 0) emit_float_expr(c, hi3, b); else buf_puts(b, "HUGE_VAL");
      buf_printf(b, "; (sp_int_flt_cmp(_t%d, _lo%d) < 0) ? sp_box_float(_lo%d)"
                    " : (sp_int_flt_cmp(_t%d, _hi%d) == 1) ? sp_box_float(_hi%d)"
                    " : sp_box_int(_t%d); })",
                 tv3, tv3, tv3, tv3, tv3, tv3, tv3);
      return 1;
    }
    if (t0 == TY_RANGE && repr_of(c, id).kind == RK_BOXED && an_range_may_fend(c, argv[0])) {
      /* a held Range whose end may be a Float: that Float end for a receiver past it */
      buf_printf(b, "sp_int_clamp_range_box(%s, ", r); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (t0 == TY_RANGE) {
      buf_printf(b, "sp_int_clamp_range_ck(%s, ", r); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
  }
  return 0;
}

int emit_op_int_digits(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  if (repr_of(c, argv[0]).big) {
    int tdb = ++g_tmp, tbb = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tbb); emit_boxed(c, argv[0], b);
    buf_printf(b, "; if ((%s) < 0) sp_raise_cls(\"Math::DomainError\", \"out of domain\");", r);
    buf_printf(b, " if (sp_bigint_sign((sp_Bigint *)_t%d.v.p) < 0) sp_raise_cls(\"ArgumentError\", \"negative radix\");", tbb);
    buf_puts(b, " "); emit_root_new(b, "sp_IntArray", tdb, "");
    buf_printf(b, " sp_IntArray_push(_t%d, %s); _t%d; })", tdb, r, tdb);
  } else {
    buf_printf(b, "sp_int_digits(%s, ", r); emit_to_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

int emit_op_int_bits(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  int mode = x->op->arg[0] - '0';
  if (repr_of(c, argv[0]).big) {
    if (mode == 0) {
      buf_printf(b, "((void)(%s), (void)(", r); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), 0)");
    } else {
      buf_printf(b, "(((%s) & sp_bigint_to_int(", r); emit_expr(c, argv[0], b);
      buf_printf(b, ")) %s 0)", mode == 1 ? "!=" : "==");
    }
  } else if (repr_of(c, argv[0]).kind == RK_BOXED || node_num_own_to_int(c, argv[0])) {
    buf_printf(b, "sp_int_bits_test_arg(%s, ", r); emit_boxed(c, argv[0], b);
    buf_printf(b, ", %d)", mode);
  } else if (mode == 0) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = ", t); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; (((%s) & _t%d) == _t%d); })", r, t, t);
  } else {
    buf_printf(b, "(((%s) & (", r); emit_int_expr(c, argv[0], b);
    buf_printf(b, ")) %s 0)", mode == 1 ? "!=" : "==");
  }
  return 1;
}

int emit_op_int_ceildiv(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
    buf_printf(b, "((sp_int)ceil((sp_float)(%s) / (", r); emit_expr(c, argv[0], b); buf_puts(b, ")))");
  } else if (repr_of(c, argv[0]).kind == RK_BOXED || repr_of(c, argv[0]).big) {
    emit_int_boxed_divisor(c, r, argv[0], "sp_ceildiv", "sp_poly_int_ceildiv", "ceildiv", b);
  } else {
    buf_printf(b, "sp_ceildiv(%s, ", r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
  }
  return 1;
}

/* Only the fixed Integer and Rational answers are emitted directly.
   A large denominator or a dynamic base goes through the boxed power. */
int emit_negative_int_power(Compiler *c, int id, int recv, int exp, const char *r, Buf *b) {
  long long e, base;
  if (repr_of(c, id).kind == RK_BOXED || !an_pow_literal(c->nt, exp, &e) || e >= 0 ||
      !an_pow_literal(c->nt, recv, &base)) return 0;
  if (base == 1 || base == -1) buf_printf(b, "(sp_int)%d", base < 0 && (e & 1) ? -1 : 1);
  else {
    buf_puts(b, "sp_rational_pow(sp_rational_new((sp_int)(");
    if (r) buf_puts(b, r); else emit_expr(c, recv, b);
    buf_printf(b, "), 1), %lldLL)", e);
  }
  return 1;
}

int emit_op_int_pow(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  const NodeTable *nt = c->nt;
  int id = x->id, argc = 0;
  const int *argv = call_args(nt, id, &argc);
  const char *r = x->rtext;
  if (argc == 2) {
    if (repr_of(c, argv[1]).big) {
      if (subtree_may_allocate(c, argv[0]) || operand_may_allocate(c, argv[0]) ||
          subtree_may_allocate(c, argv[1]) || operand_may_allocate(c, argv[1])) {
        int tr = ++g_tmp, te = ++g_tmp, tm = ++g_tmp;
        buf_printf(b, "({ sp_int _t%d = (%s); sp_RbVal _t%d = ", tr, r, te); emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Bigint *_t%d = ", te, tm); emit_expr(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_powmod_arg(sp_bigint_new_int(_t%d), _t%d, _t%d); })", tm, tr, te, tm);
      } else {
        buf_printf(b, "sp_bigint_powmod_arg(sp_bigint_new_int(%s), ", r);
        emit_boxed(c, argv[0], b); buf_puts(b, ", "); emit_expr(c, argv[1], b); buf_puts(b, ")");
      }
    } else if (repr_as_ty(c, argv[0]) != TY_INT ||
               (repr_as_ty(c, argv[1]) != TY_INT && repr_of(c, argv[1]).kind != RK_BOXED)) {
      buf_printf(b, "sp_powmod_box(%s, ", r); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    } else if (repr_of(c, argv[1]).kind == RK_BOXED ||
               (repr_opt_producer(c, argv[1]) && nullable_int_value(c, argv[1]))) {
      buf_printf(b, "sp_powmod_arg(%s, ", r); emit_int_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
    } else {
      buf_printf(b, "sp_powmod(%s, ", r); emit_int_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_int_expr(c, argv[1], b); buf_puts(b, ")");
    }
    return 1;
  }
  if (argc == 1) {
    if (emit_negative_int_power(c, id, x->recv, argv[0], r, b)) return 1;
    if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
      /* (CRuby's fix_pow: a zero base raised to NaN is 0.0, sp_int_pow_float) */
      buf_printf(b, "sp_int_pow_float((sp_int)(%s), ", r); emit_float_expr(c, argv[0], b); buf_puts(b, ")");
    } else if (repr_as_ty(c, argv[0]) == TY_RATIONAL ||
               (repr_as_ty(c, argv[0]) == TY_POLY && repr_as_ty(c, id) == TY_POLY)) {
      /* a Rational exponent: the boxed power, a Rational for a whole one
         and a Float otherwise (the Integer read of the Rational raised to
         its truncation, 1 for 9.pow(1/2r)) */
      buf_printf(b, "sp_poly_pow(sp_box_int(%s), ", r); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    } else if (repr_as_ty(c, id) == TY_BIGINT) {
      buf_printf(b, "sp_bigint_pow(sp_bigint_new_int(%s), (int64_t)(", r); emit_int_expr(c, argv[0], b); buf_puts(b, "))");
    } else if (repr_as_ty(c, argv[0]) == TY_BIGINT) {
      buf_printf(b, "sp_int_pow_big(%s, ", r); emit_bigint_operand(c, argv[0], b); buf_puts(b, ")");
    } else {
      buf_printf(b, "sp_int_pow(%s, ", r); emit_int_expr(c, argv[0], b); buf_puts(b, ")");
    }
    return 1;
  }
  return 0;
}

int emit_op_int_coerce(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  Repr a0r = repr_of(c, argv[0]);
  TyKind a0 = a0r.as_ty;
  if (a0r.big) {
    int ta = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_Bigint *_t%d = ", ta); emit_expr(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_PolyArray_push(_t%d, sp_box_bigint(_t%d));"
                  " sp_PolyArray_push(_t%d, sp_box_bigint(sp_bigint_new_int(%s))); _t%d; })",
               ta, o, o, o, ta, o, r, o);
  } else if (a0 == TY_FLOAT) {
    int ta = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_float _t%d = ", ta); emit_expr(c, argv[0], b);
    buf_printf(b, "; sp_FloatArray *_t%d = sp_FloatArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_FloatArray_push(_t%d, _t%d);"
                  " sp_FloatArray_push(_t%d, (sp_float)(%s)); _t%d; })", o, o, o, ta, o, r, o);
  } else if (a0 == TY_RATIONAL) {
    int ta = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_float _t%d = sp_rational_to_f(", ta); emit_expr(c, argv[0], b);
    buf_printf(b, "); sp_FloatArray *_t%d = sp_FloatArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_FloatArray_push(_t%d, _t%d);"
                  " sp_FloatArray_push(_t%d, (sp_float)(%s)); _t%d; })", o, o, o, ta, o, r, o);
  } else if (a0 == TY_COMPLEX) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b);
    buf_puts(b, "), (sp_raise_cls(\"RangeError\", \"can't convert Complex into Integer\"), (sp_FloatArray *)0))");
  } else if (a0 != TY_INT && a0 != TY_POLY && a0 != TY_UNKNOWN) {
    int o = ++g_tmp;
    buf_printf(b, "({ sp_float _tc%d = sp_poly_Float(", o); emit_boxed(c, argv[0], b);
    buf_printf(b, "); sp_FloatArray *_t%d = sp_FloatArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_FloatArray_push(_t%d, _tc%d);"
                  " sp_FloatArray_push(_t%d, (sp_float)(%s)); _t%d; })", o, o, o, o, o, r, o);
  } else if (a0r.kind == RK_BOXED) {
    int o = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = sp_poly_coerce(sp_box_int(%s), ", o, r);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "); sp_poly_to_poly_array(_t%d); })", o);
  } else {
    int ta = ++g_tmp, o = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = ", ta); emit_int_expr(c, argv[0], b);
    buf_printf(b, "; sp_IntArray *_t%d = sp_IntArray_new();"
                  " sp_IntArray_push(_t%d, _t%d);"
                  " sp_IntArray_push(_t%d, (%s)); _t%d; })", o, o, ta, o, r, o);
  }
  return 1;
}

/* Is argument arg, a boxed value or an optional number, the number r (the
   text of recv) of type ty? A receiver that runs something runs first, and
   whatever the argument is: the test reads it only where the kinds agree. */
static void emit_num_identity(Compiler *c, int recv, int arg, TyKind ty, const char *r, Buf *b) {
  int te = ++g_tmp, tr = subtree_has_side_effect(c, recv) ? ++g_tmp : 0;
  char held[24];
  buf_puts(b, "({ ");
  if (tr) {
    buf_printf(b, "%s _t%d = (%s); ", ty == TY_INT ? "sp_int" : "sp_float", tr, r);
    snprintf(held, sizeof held, "_t%d", tr);
    r = held;
  }
  if (repr_as_ty(c, arg) == ty) {
    buf_printf(b, "%s _t%d = ", oint_ctype(ty), te); emit_oint_expr(c, arg, ty, b);
    buf_printf(b, "; !_t%d.nil && _t%d.v == (%s); })", te, te, r);
    return;
  }
  buf_printf(b, "sp_RbVal _t%d = ", te); emit_boxed(c, arg, b);
  if (ty == TY_INT) buf_printf(b, "; _t%d.tag == SP_TAG_INT && _t%d.v.i == (%s); })", te, te, r);
  else buf_printf(b, "; _t%d.tag == SP_TAG_FLT && _t%d.v.f == (%s); })", te, te, r);
}

int emit_op_int_eql(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  if (repr_has_opt(c, x->recv)) {
    buf_printf(b, "sp_poly_%s(sp_box_oint(", x->op->arg);
    emit_oint_expr(c, x->recv, TY_INT, b); buf_puts(b, "), ");
    emit_boxed(c, argv[0], b); buf_puts(b, ")");
  } else if (a0 == TY_INT && repr_opt_producer(c, argv[0]) && nullable_int_value(c, argv[0])) {
    emit_num_identity(c, x->recv, argv[0], TY_INT, r, b);
  } else if (a0 == TY_INT) {
    buf_printf(b, "((%s) == (", r); emit_expr(c, argv[0], b); buf_puts(b, "))");
  } else if (a0 == TY_POLY) {
    emit_num_identity(c, x->recv, argv[0], TY_INT, r, b);
  } else {
    buf_printf(b, "((void)(%s), (", r); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), 0)");
  }
  return 1;
}

int emit_op_float_to_i(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  buf_printf(b, repr_of(c, x->id).kind == RK_BOXED ? "sp_box_f_to_int(%s)" : "sp_float_to_i_checked(%s)", x->rtext);
  return 1;
}

int emit_op_float_clamp(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  const NodeTable *nt = c->nt;
  int argc = 0;
  const int *argv = call_args(nt, x->id, &argc);
  const char *r = x->rtext;
  if (argc == 1 && emit_clamp_not_range(c, x->id, r, argv[0], b)) return 1;
  if (argc == 1) {
    TyKind t0 = repr_as_ty(c, argv[0]);
    /* a boxed argument: its Range's bounds, at run time, as Integer#clamp reads one */
    if (t0 == TY_POLY) {
      Buf cb; memset(&cb, 0, sizeof cb);
      buf_printf(&cb, "sp_poly_clamp_range_box(sp_box_float(%s), ", r); emit_boxed(c, argv[0], &cb); buf_puts(&cb, ")");
      if (repr_of(c, x->id).kind == RK_BOXED) buf_puts(b, cb.p);
      else emit_unbox_text(c, repr_as_ty(c, x->id), cb.p, b);
      free(cb.p);
      return 1;
    }
    if (t0 == TY_FLOAT_RANGE &&
        nt_type(nt, nt_paren_single(nt, argv[0])) &&
        nt_kind(nt, nt_paren_single(nt, argv[0])) != NK_RangeNode) {
      int tf = ++g_tmp;
      buf_printf(b, "({ sp_float _t%d = (%s); sp_FloatRange _fr%d = ", tf, r, tf); emit_expr(c, argv[0], b);
      buf_printf(b, "; sp_box_float(_t%d < _fr%d.first ? _fr%d.first : (_t%d > _fr%d.last ? _fr%d.last : _t%d)); })",
                 tf, tf, tf, tf, tf, tf, tf);
      return 1;
    }
    if (t0 == TY_RANGE || t0 == TY_FLOAT_RANGE) {
      int rn3 = nt_paren_single(nt, argv[0]);
      int is_lit = rn3 >= 0 && nt_kind(nt, rn3) == NK_RangeNode;
      int flo = is_lit ? nt_ref(nt, rn3, "left") : -1;
      int fhi = is_lit ? nt_ref(nt, rn3, "right") : -1;
      int any_f = is_lit && (t0 == TY_FLOAT_RANGE ||
                             (flo >= 0 && repr_as_ty(c, flo) == TY_FLOAT) ||
                             (fhi >= 0 && repr_as_ty(c, fhi) == TY_FLOAT));
      if (any_f) {
        int excl3 = nt_range_excl(nt, rn3);
        int tf3 = ++g_tmp, tlo = -1, thi = -1;
        int lo_f = flo >= 0 && repr_as_ty(c, flo) == TY_FLOAT;
        int hi_f = fhi >= 0 && repr_as_ty(c, fhi) == TY_FLOAT;
        buf_printf(b, "({ sp_float _t%d = (%s);", tf3, r);
        if (flo >= 0) {
          tlo = ++g_tmp;
          buf_printf(b, " %s _t%d = ", lo_f ? "sp_float" : "sp_int", tlo);
          emit_expr(c, flo, b); buf_puts(b, ";");
        }
        if (fhi >= 0) {
          thi = ++g_tmp;
          buf_printf(b, " %s _t%d = ", hi_f ? "sp_float" : "sp_int", thi);
          emit_expr(c, fhi, b); buf_puts(b, ";");
        }
        if (excl3 && fhi >= 0)
          buf_puts(b, " sp_raise_cls(\"ArgumentError\", \"cannot clamp with an exclusive range\");");
        if (flo >= 0 || fhi >= 0) {
          int nb = flo >= 0 ? tlo : thi, nf = flo >= 0 ? lo_f : hi_f;
          buf_printf(b, " if (_t%d != _t%d) sp_raise_cls(\"ArgumentError\", sp_sprintf(\"comparison of Float with %%s failed\", %s(_t%d)));",
                     tf3, tf3, nf ? "sp_float_to_s" : "sp_int_to_s", nb);
        }
        buf_puts(b, " ");
        if (flo >= 0)
          buf_printf(b, "(_t%d < (sp_float)_t%d) ? %s(_t%d) : ", tf3, tlo,
                     lo_f ? "sp_box_float" : "sp_box_int", tlo);
        if (fhi >= 0)
          buf_printf(b, "(_t%d > (sp_float)_t%d) ? %s(_t%d) : ", tf3, thi,
                     hi_f ? "sp_box_float" : "sp_box_int", thi);
        buf_printf(b, "sp_box_float(_t%d); })", tf3);
      } else {
        int tf2 = ++g_tmp, trg2 = ++g_tmp;
        buf_printf(b, "({ sp_float _t%d = (%s); sp_Range _t%d = ", tf2, r, trg2);
        emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_float_clamp_range(_t%d, _t%d); })", tf2, trg2);
      }
      return 1;
    }
    return 0;
  }
  if (argc == 2) {
    TyKind t0 = repr_as_ty(c, argv[0]), t1 = repr_as_ty(c, argv[1]);
    if (t0 == TY_NIL || t1 == TY_NIL) {
      buf_printf(b, "sp_num_clamp_open(sp_box_float(%s), ", r); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if (t0 == TY_RATIONAL || t1 == TY_RATIONAL || t0 == TY_BIGINT || t1 == TY_BIGINT) {
      buf_printf(b, "sp_num_clamp(sp_box_float(%s), ", r); emit_boxed(c, argv[0], b);
      buf_puts(b, ", "); emit_boxed(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if (t0 == TY_FLOAT && t1 == TY_FLOAT) {
      buf_printf(b, "sp_float_clamp_ck(%s, ", r); emit_expr(c, argv[0], b);
      buf_puts(b, ", "); emit_expr(c, argv[1], b); buf_puts(b, ")");
      return 1;
    }
    if ((t0 == TY_INT || t0 == TY_FLOAT) && (t1 == TY_INT || t1 == TY_FLOAT)) {
      int lo_f2 = t0 == TY_FLOAT, hi_f2 = t1 == TY_FLOAT;
      int tf4 = ++g_tmp, tlo2 = ++g_tmp, thi2 = ++g_tmp;
      buf_printf(b, "({ sp_float _t%d = (%s); %s _t%d = ", tf4, r, lo_f2 ? "sp_float" : "sp_int", tlo2);
      emit_expr(c, argv[0], b);
      buf_printf(b, "; %s _t%d = ", hi_f2 ? "sp_float" : "sp_int", thi2);
      emit_expr(c, argv[1], b);
      buf_printf(b, "; if ((sp_float)_t%d > (sp_float)_t%d)"
                    " sp_raise_cls(\"ArgumentError\", \"min argument must be less than or equal to max argument\");"
                    " (_t%d < (sp_float)_t%d) ? %s(_t%d)"
                    " : (_t%d > (sp_float)_t%d) ? %s(_t%d)"
                    " : sp_box_float(_t%d); })",
                 tlo2, thi2,
                 tf4, tlo2, lo_f2 ? "sp_box_float" : "sp_box_int", tlo2,
                 tf4, thi2, hi_f2 ? "sp_box_float" : "sp_box_int", thi2,
                 tf4);
      return 1;
    }
  }
  return 0;
}

int emit_op_float_fdiv(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  if (repr_as_ty(c, argv[0]) == TY_COMPLEX) {
    buf_printf(b, "sp_complex_div(sp_complex_new((%s), 0, SP_CPLX_RE_F), ", r);
    emit_expr(c, argv[0], b); buf_puts(b, ")");
  } else {
    buf_printf(b, "((%s) / (", r); emit_float_coerce_expr(c, argv[0], b); buf_puts(b, "))");
  }
  return 1;
}

int emit_op_float_eql(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  TyKind a0 = repr_as_ty(c, argv[0]);
  if (repr_has_opt(c, x->recv)) {
    buf_printf(b, "sp_poly_%s(sp_box_ofloat(", x->op->arg);
    emit_oint_expr(c, x->recv, TY_FLOAT, b); buf_puts(b, "), ");
    emit_boxed(c, argv[0], b); buf_puts(b, ")");
  } else if (a0 == TY_FLOAT && repr_opt_producer(c, argv[0]) && nullable_int_value(c, argv[0])) {
    emit_num_identity(c, x->recv, argv[0], TY_FLOAT, r, b);
  } else if (a0 == TY_FLOAT) {
    buf_printf(b, "((%s) == (", r); emit_expr(c, argv[0], b); buf_puts(b, "))");
  } else {
    emit_num_identity(c, x->recv, argv[0], TY_FLOAT, r, b);
  }
  return 1;
}

int emit_op_float_eqq(Compiler *c, const BopCtx *x, Buf *b) {
  if (!x->rtext) return 0;
  int argc = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (argc != 1) return 0;
  const char *r = x->rtext;
  Repr a0qr = repr_of(c, argv[0]);
  TyKind a0q = a0qr.as_ty;
  if (ty_is_int_or_float(a0q)) {
    buf_printf(b, "((%s) == (", r); emit_expr(c, argv[0], b); buf_puts(b, "))");
  } else if (a0q == TY_RATIONAL) {
    int tq = ++g_tmp;
    buf_printf(b, "({ sp_Rational _t%d = ", tq); emit_expr(c, argv[0], b);
    buf_printf(b, "; ((sp_float)_t%d.num / (sp_float)_t%d.den) == (%s); })", tq, tq, r);
  } else if (a0q == TY_COMPLEX) {
    int tq = ++g_tmp;
    buf_printf(b, "({ sp_Complex _t%d = ", tq); emit_expr(c, argv[0], b);
    buf_printf(b, "; sp_complex_im_f(_t%d) == SP_FLT(0.0) && sp_complex_re_f(_t%d) == (%s); })", tq, tq, r);
  } else if (a0qr.kind == RK_BOXED) {
    int tq = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tq); emit_boxed(c, argv[0], b);
    buf_printf(b, "; sp_poly_eq(_t%d, sp_box_float(%s)); })", tq, r);
  } else {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), 0)");
  }
  return 1;
}

/* Bind and root a Bignum receiver before evaluating a second Bignum operand,
   preserving Ruby's left-to-right evaluation order and keeping both rooted. */
static void emit_bigint_binop_call(Compiler *c, Buf *b, const char *r, const char *fn, int arg) {
  int tr = ++g_tmp, ta = ++g_tmp;
  buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tr, r, tr, ta);
  emit_bigint_operand(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); %s(_t%d, _t%d); })", ta, fn, tr, ta);
}

/* Bind and root a Bignum receiver before evaluating an integer operand. */
static void emit_bigint_intop_call(Compiler *c, Buf *b, const char *r, const char *fn, int arg) {
  int tr = ++g_tmp, ta = ++g_tmp;
  buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tr, r, tr, ta);
  emit_int_expr(c, arg, b);
  buf_printf(b, "; %s(_t%d, _t%d); })", fn, tr, ta);
}

/* Bind and root both Bignum operands, then build a 2-element PolyArray from fn1 and fn2. */
static void emit_bigint_pair_call(Compiler *c, Buf *b, const char *r, const char *fn1, const char *fn2, int arg) {
  int tr = ++g_tmp, ta = ++g_tmp, to = ++g_tmp;
  buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tr, r, tr, ta);
  emit_bigint_operand(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                " sp_PolyArray_push(_t%d, sp_box_bigint(%s(_t%d, _t%d)));"
                " sp_PolyArray_push(_t%d, sp_box_bigint(%s(_t%d, _t%d))); _t%d; })",
             ta, to, to, to, fn1, tr, ta, to, fn2, tr, ta, to);
}

typedef enum {
  BG_UNARY,     /* 0-arg expression template: a + receiver + b */
  BG_TEXT,      /* 0-arg to_s / inspect with NULL-nil check (a = nil fallback) */
  BG_ABS2,      /* 0-arg abs2 */
  BG_STEP1,     /* 0-arg next / succ / pred (a = "add" / "sub") */
  BG_CLASS,     /* 0-arg class with nullable check */
  BG_NONZERO,   /* 0-arg nonzero? */
  BG_CHR,       /* 0..1-arg chr (RangeError) */
  BG_DIGITS,    /* 0..1-arg digits */
  BG_STEP_ENUM, /* 1-arg blockless upto / downto (a = "1" / "0") */
  BG_COERCE,    /* 1-arg coerce */
  BG_ROUND1,    /* 1-arg round / floor / ceil / truncate (a = mode or NULL for truncate) */
  BG_INTOP,     /* 1-arg int op: to_s(base), pow(exp) (a = runtime fn) */
  BG_FDIV,      /* 1-arg fdiv */
  BG_MOD,       /* 1-arg modulo / % (a = poly fn, b = bigint fn) */
  BG_REMAINDER, /* 1-arg remainder (a = float fn, b = bigint fn) */
  BG_DIVMOD,    /* 1-arg divmod (a = div fn, b = mod fn) */
  BG_DIV,       /* 1-arg div (b = bigint fn) */
  BG_BINOP,     /* 1-arg bigint binop: gcd / lcm (a = runtime fn) */
  BG_CEILDIV,   /* 1-arg ceildiv */
  BG_BITS,      /* 1-arg allbits? / anybits? / nobits? (a = cmp op or NULL for allbits?) */
  BG_PAIR,      /* 1-arg pair array: gcdlcm (a = fn1, b = fn2) */
  BG_QUO,       /* 1-arg quo */
  BG_INDEX1,    /* 1-arg [] (range slice or single bit) */
  BG_INDEX2,    /* 2-arg [start, len] */
  BG_CLAMP,     /* 2-arg clamp */
  BG_POWMOD,    /* 2-arg pow(exp, mod) */
} BigintOp;

typedef struct {
  const char *m;
  signed char min_argc, max_argc;
  BigintOp op;
  const char *a, *b;
} BigintArm;

static const BigintArm *find_bigint_arm(const char *name, int argc) {
  static const BigintArm arms[] = {
    /* 0-arg unary expression templates (a + receiver + b):
       to_i / to_int / numerator / ord / 0-arg round family return self (#2303, #2319);
       abs / magnitude / queries / bit_length / even? / odd? / to_f / ~ / denominator / size /
       to_r / rationalize (#2318, #2418, #2469). */
    { "to_i",        0, 0, BG_UNARY,     "(",                     ")" },
    { "to_int",      0, 0, BG_UNARY,     "(",                     ")" },
    { "numerator",   0, 0, BG_UNARY,     "(",                     ")" },
    { "ord",         0, 0, BG_UNARY,     "(",                     ")" },
    { "round",       0, 0, BG_UNARY,     "(",                     ")" },
    { "ceil",        0, 0, BG_UNARY,     "(",                     ")" },
    { "floor",       0, 0, BG_UNARY,     "(",                     ")" },
    { "truncate",    0, 0, BG_UNARY,     "(",                     ")" },
    { "abs",         0, 0, BG_UNARY,     "sp_bigint_abs_v(",      ")" },
    { "magnitude",   0, 0, BG_UNARY,     "sp_bigint_abs_v(",      ")" },
    { "zero?",       0, 0, BG_UNARY,     "(sp_bigint_sign(",      ") == 0)" },
    { "positive?",   0, 0, BG_UNARY,     "(sp_bigint_sign(",      ") > 0)" },
    { "negative?",   0, 0, BG_UNARY,     "(sp_bigint_sign(",      ") < 0)" },
    { "integer?",    0, 0, BG_UNARY,     "((void)(",              "), TRUE)" },
    { "bit_length",  0, 0, BG_UNARY,     "sp_bigint_bit_length(", ")" },
    { "even?",       0, 0, BG_UNARY,     "sp_bigint_even_p(",     ")" },
    { "odd?",        0, 0, BG_UNARY,     "(!sp_bigint_even_p(",   "))" },
    { "to_f",        0, 0, BG_UNARY,     "sp_bigint_to_double(",  ")" },
    { "~",           0, 0, BG_UNARY,     "sp_bigint_not(",        ")" },
    { "denominator", 0, 0, BG_UNARY,     "((void)(",              "), (sp_int)1)" },
    { "size",        0, 0, BG_UNARY,     "sp_bigint_int_size(",   ")" },
    { "to_r",        0, 0, BG_UNARY,     "sp_brat_from_bigint(",  ")" },
    { "rationalize", 0, 0, BG_UNARY,     "sp_brat_from_bigint(",  ")" },
    /* 0-arg specialized ops */
    { "to_s",        0, 0, BG_TEXT,      "sp_str_empty",               NULL },
    { "inspect",     0, 0, BG_TEXT,      "(&(\"\\xff\" \"nil\")[1])",  NULL },
    { "abs2",        0, 0, BG_ABS2,      NULL,                         NULL },
    { "next",        0, 0, BG_STEP1,     "add",                        NULL },
    { "succ",        0, 0, BG_STEP1,     "add",                        NULL },
    { "pred",        0, 0, BG_STEP1,     "sub",                        NULL },
    { "class",       0, 0, BG_CLASS,     NULL,                         NULL },
    { "nonzero?",    0, 0, BG_NONZERO,   NULL,                         NULL },
    /* 0..1-arg ops */
    { "chr",         0, 1, BG_CHR,       NULL,                         NULL },
    { "digits",      0, 1, BG_DIGITS,    NULL,                         NULL },
    /* 1-arg ops */
    { "upto",        1, 1, BG_STEP_ENUM, "1",                          NULL },
    { "downto",      1, 1, BG_STEP_ENUM, "0",                          NULL },
    { "coerce",      1, 1, BG_COERCE,    NULL,                         NULL },
    { "round",       1, 1, BG_ROUND1,    "0",                          NULL },
    { "floor",       1, 1, BG_ROUND1,    "1",                          NULL },
    { "ceil",        1, 1, BG_ROUND1,    "2",                          NULL },
    { "truncate",    1, 1, BG_ROUND1,    NULL,                         NULL },
    { "to_s",        1, 1, BG_INTOP,     "sp_bigint_to_s_base",        NULL },
    { "pow",         1, 1, BG_INTOP,     "sp_bigint_pow",              NULL },
    { "fdiv",        1, 1, BG_FDIV,      NULL,                         NULL },
    { "modulo",      1, 1, BG_MOD,       "sp_poly_modulo",             "sp_bigint_mod" },
    { "%",           1, 1, BG_MOD,       "sp_poly_mod",                "sp_bigint_mod" },
    { "remainder",   1, 1, BG_REMAINDER, "sp_fremainder",              "sp_bigint_remainder" },
    { "divmod",      1, 1, BG_DIVMOD,    "sp_bigint_div",              "sp_bigint_mod" },
    { "div",         1, 1, BG_DIV,       NULL,                         "sp_bigint_div" },
    { "gcd",         1, 1, BG_BINOP,     "sp_bigint_gcd",              NULL },
    { "lcm",         1, 1, BG_BINOP,     "sp_bigint_lcm",              NULL },
    { "ceildiv",     1, 1, BG_CEILDIV,   NULL,                         NULL },
    { "allbits?",    1, 1, BG_BITS,      NULL,                         NULL },
    { "anybits?",    1, 1, BG_BITS,      "!=",                         NULL },
    { "nobits?",     1, 1, BG_BITS,      "==",                         NULL },
    { "gcdlcm",      1, 1, BG_PAIR,      "sp_bigint_gcd",              "sp_bigint_lcm" },
    { "quo",         1, 1, BG_QUO,       NULL,                         NULL },
    { "[]",          1, 1, BG_INDEX1,    NULL,                         NULL },
    /* 2-arg ops */
    { "[]",          2, 2, BG_INDEX2,    NULL,                         NULL },
    { "clamp",       2, 2, BG_CLAMP,     NULL,                         NULL },
    { "pow",         2, 2, BG_POWMOD,    NULL,                         NULL },
  };
  for (size_t i = 0; i < sizeof arms / sizeof *arms; i++)
    if (argc >= arms[i].min_argc && argc <= arms[i].max_argc && sp_streq(name, arms[i].m))
      return &arms[i];
  return NULL;
}

/* a Bignum receiver's methods */
int emit_call_bigint_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (recv < 0 || rt != TY_BIGINT) return 0;
  const BigintArm *arm = find_bigint_arm(name, argc);
  if (!arm) return 0;
  if (arm->op == BG_STEP_ENUM && nt_ref(nt, id, "block") >= 0) return 0;
  Buf rs = expr_buf(c, recv);
  const char *r = rs.p ? rs.p : "";
  switch (arm->op) {
    case BG_UNARY:
      buf_puts(b, arm->a); buf_puts(b, r); buf_puts(b, arm->b);
      break;
    case BG_TEXT: {
      /* NULL is this slot's nil: #to_s answers "" and #inspect "nil", the
         way they do for every other nullable pointer type (#4800). */
      int tsv = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; _t%d ? sp_bigint_to_s(_t%d) : %s; })",
                 tsv, r, tsv, tsv, arm->a);
      break;
    }
    case BG_ABS2: {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_bigint_mul(_t%d, _t%d); })",
                 t, r, t, t, t);   /* (#2424) */
      break;
    }
    case BG_STEP1: {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_bigint_%s(_t%d, sp_bigint_new_int(1)); })",
                 t, r, t, arm->a, t);
      break;
    }
    case BG_CLASS:
      /* NULL is the slot's nil */
      if (node_may_be_null_nil(c, recv))
        buf_printf(b, "((sp_Class){(%s) ? %d : %d})", r, cv_builtin_class_id(c, "Integer"), cv_builtin_class_id(c, "NilClass"));
      else buf_printf(b, "((void)(%s), ((sp_Class){%d}))", r, cv_builtin_class_id(c, "Integer"));
      break;
    case BG_NONZERO: {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; sp_bigint_sign(_t%d) != 0 ? sp_box_bigint(_t%d) : sp_box_nil(); })", t, r, t, t);
      break;
    }
    case BG_CHR: {
      /* chr, with or without an encoding. A value typed Bignum may still be
         a Fixnum to CRuby (`(x % 95 + 32).chr` once x may grow past the
         word): that one is Integer#chr. A Bignum to CRuby (bit_length over
         62, or past the word) is no character, its RangeError (the receiver
         and the encoding evaluated first). */
      int t = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_Bigint", t, r, " ");
      /* NULL is the slot's nil, whose #chr is CRuby's NoMethodError (after
         the encoding is evaluated) */
      buf_printf(b, "if (!_t%d) { ", t);
      if (argc == 1) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "); "); }
      buf_puts(b, "sp_raise_cls(\"NoMethodError\", \"undefined method 'chr' for nil\"); } ");
      buf_printf(b, "int _t%d_f = sp_bigint_bit_length(_t%d) <= 62 && sp_bigint_fits_int(_t%d); "
                    "sp_int _t%d_n = _t%d_f ? (sp_int)sp_bigint_to_int(_t%d) : 0; _t%d_f ? ",
                 t, t, t, t, t, t, t);
      char nv[32];
      snprintf(nv, sizeof nv, "_t%d_n", t);
      if (argc == 1) emit_int_chr_enc(c, id, b, argv[0], nv);
      else buf_printf(b, "sp_int_chr(%s)", nv);
      buf_puts(b, " : (");
      if (argc == 1) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), "); }
      buf_puts(b, "sp_raise_cls(\"RangeError\", \"bignum out of char range\"), (const char *)NULL); })");
      break;
    }
    case BG_DIGITS: {
      /* digits: kept only for the poly "face table" re-entry, not reached by
         any static concrete call site any more -- see emit_op_int_digits above
         and desugar_builtin_scalar_calls. */
      if (argc == 1 && repr_as_ty(c, id) != TY_INT_ARRAY && (repr_of(c, argv[0]).big || repr_of(c, argv[0]).kind == RK_BOXED)) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        buf_printf(b, "%ssp_poly_int_digits_v(sp_box_bigint(%s), ", boxed ? "sp_box_poly_array(" : "", r);
        emit_boxed(c, argv[0], b); buf_puts(b, boxed ? "))" : ")");
        break;
      }
      int td = ++g_tmp, tb2 = ++g_tmp, tn2 = ++g_tmp, ti2 = ++g_tmp, tr2 = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tr2, r, tr2, tb2);
      if (argc == 1) emit_int_expr(c, argv[0], b); else buf_puts(b, "10");
      /* the receiver is checked before the radix, as on a Fixnum */
      buf_printf(b, "; if (sp_bigint_sign(_t%d) < 0) sp_raise_cls(\"Math::DomainError\", \"out of domain\");", tr2);
      buf_printf(b, " if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"negative radix\");", tb2);
      buf_printf(b, " if (_t%d < 2) sp_raise_cls(\"ArgumentError\", sp_sprintf(\"invalid radix %%lld\", (long long)_t%d));", tb2, tb2);
      buf_printf(b, " sp_int *_t%d = NULL; sp_int _t%d = sp_bigint_digits_buf(_t%d, _t%d, &_t%d);", ti2, tn2, tr2, tb2, ti2);
      buf_printf(b, " if (_t%d < 0) sp_raise_cls(\"Math::DomainError\", \"out of domain\");", tn2);
      buf_puts(b, " "); emit_root_new(b, "sp_IntArray", td, "");
      buf_printf(b, " for (sp_int _i = 0; _i < _t%d; _i++) sp_IntArray_push(_t%d, _t%d[_i]);", tn2, td, ti2);
      buf_printf(b, " free(_t%d); _t%d; })", ti2, td);
      break;
    }
    case BG_STEP_ENUM: {
      /* Bignum#downto(hi)/#upto(hi) with no block: materialize the Bignum sequence
         as a poly array (a Bignum range has no lazy Enumerator type) (#2305),
         and answer it as the call's Enumerator unless it is kept as the
         array for the call on it (an_int_step_range_chain) */
      int up = arm->a[0] == '1';
      int en = repr_as_ty(c, id) == TY_ENUMERATOR;
      int tr = ++g_tmp, tl = ++g_tmp;
      Repr ar = repr_of(c, argv[0]);
      if (!ar.big && ar.as_ty != TY_INT) {
        /* a limit that is no typed Integer is compared with each value as it is */
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); ", tr, r, tr);
        emit_root_boxed_node(c, argv[0], tl, " ", b);
        if (en) buf_printf(b, "(sp_Enumerator *)sp_poly_upto_enum(sp_box_bigint(_t%d), _t%d, %d).v.p; })", tr, tl, up);
        else buf_printf(b, "sp_bigint_walk_array(_t%d, _t%d, %d); })", tr, tl, up);
        break;
      }
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tr, r, tr, tl);
      if (ar.big) emit_expr(c, argv[0], b);
      else { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", tl);
      if (en)
        buf_printf(b, "sp_RbVal _t%d_l[1] = { sp_box_bigint(_t%d) }; SP_GC_ROOT_RBVAL(_t%d_l[0]); "
                      "sp_enum_step_labeled(sp_Enumerator_new_from(sp_box_poly_array(sp_bigint_range_array(_t%d, _t%d, %d))), sp_box_bigint(_t%d), \"%s\", _t%d_l, 1); })",
                   tl, tl, tl, tr, tl, up, tr, name, tl);
      else buf_printf(b, "sp_bigint_range_array(_t%d, _t%d, %d); })", tr, tl, up);
      break;
    }
    case BG_COERCE: {
      /* coerce(n): [n, self], both boxed (#3129), for an Integer n. Any other
         operand makes both Floats, as CRuby's Integer#coerce does through
         Float(): sp_poly_coerce answers that for a boxed Integer. */
      Repr cr = repr_of(c, argv[0]);
      if (cr.as_ty != TY_INT && !cr.big) {
        int tcr = ++g_tmp, tco = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = sp_box_bigint(%s); SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ",
                   tcr, r, tcr, tco);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_to_poly_array(sp_poly_coerce(_t%d, _t%d)); })",
                   tco, tcr, tco);
      }
      else {
        int tcr = ++g_tmp, tco = ++g_tmp, tca = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tcr, r, tcr, tco);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                      " sp_PolyArray_push(_t%d, _t%d); sp_PolyArray_push(_t%d, sp_box_bigint(_t%d)); _t%d; })",
                   tco, tca, tca, tca, tco, tca, tcr, tca);
      }
      break;
    }
    case BG_ROUND1: {
      int tt = ++g_tmp, tn = ++g_tmp;
      /* a precision past a C int is a RangeError, as on a Fixnum (#6702) */
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tt, r, tt, tn);
      emit_int_expr(c, argv[0], b);
      buf_printf(b, "; sp_int_round_check_ndigits(_t%d); sp_bigint_round_prec(_t%d, _t%d, ", tn, tt, tn);
      if (!arm->a) buf_printf(b, "sp_bigint_sign(_t%d) < 0 ? 2 : 1", tt);
      else buf_puts(b, arm->a);
      buf_puts(b, "); })");
      break;
    }
    case BG_INTOP:
      if (is_pow_name(name) && repr_of(c, id).kind == RK_BOXED) {
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_poly_int_pow(sp_box_bigint(_t%d), ", tr, r, tr, tr);
        emit_boxed(c, argv[0], b);
        buf_puts(b, "); })");
        break;
      }
      emit_bigint_intop_call(c, b, r, arm->a, argv[0]);
      break;
    case BG_FDIV: {
      Repr ar = repr_of(c, argv[0]);
      TyKind at = ar.as_ty;
      buf_printf(b, "(sp_bigint_to_double(%s) / ", r);
      if (ar.big) { buf_puts(b, "sp_bigint_to_double("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (at == TY_FLOAT) { buf_puts(b, "("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else { buf_puts(b, "(sp_float)("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_puts(b, ")");
      break;
    }
    case BG_MOD:
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        buf_printf(b, "sp_fmod(sp_bigint_to_double(%s), ", r);
        emit_expr(c, argv[0], b);
        buf_puts(b, ")");
      }
      else if ((repr_of(c, argv[0]).kind == RK_BOXED || repr_as_ty(c, argv[0]) == TY_RATIONAL) && repr_of(c, id).kind == RK_BOXED) {
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); %s(sp_box_bigint(_t%d), ", tr, r, tr, arm->a, tr);
        emit_boxed(c, argv[0], b);
        buf_puts(b, "); })");
      }
      else emit_bigint_binop_call(c, b, r, arm->b, argv[0]);
      break;
    case BG_REMAINDER:
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        buf_printf(b, "%s(sp_bigint_to_double(%s), ", arm->a, r);
        emit_expr(c, argv[0], b);
        buf_puts(b, ")");
      }
      else emit_bigint_binop_call(c, b, r, arm->b, argv[0]);
      break;
    case BG_DIVMOD:
      /* (a Complex divisor: its NoMethodError, sp_poly_complex_divisor; a
         Rational: the exact pair) */
      if (repr_as_ty(c, argv[0]) == TY_COMPLEX || repr_as_ty(c, argv[0]) == TY_RATIONAL) {
        buf_printf(b, "sp_poly_to_poly_array(sp_poly_divmod(sp_box_bigint(%s), ", r);
        emit_boxed(c, argv[0], b); buf_puts(b, "))");
        break;
      }
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        int tx = ++g_tmp, ty = ++g_tmp, td = ++g_tmp, tm = ++g_tmp, tq = ++g_tmp, tp = ++g_tmp;
        buf_printf(b, "({ sp_float _t%d = sp_bigint_to_double(%s); sp_float _t%d = ", tx, r, ty);
        emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_float _t%d, _t%d;"
                      " if (isnan(_t%d)) _t%d = _t%d = _t%d;"
                      " else { if (_t%d == 0.0) sp_raise_cls(\"ZeroDivisionError\", \"divided by 0\");"
                      " _t%d = (_t%d == SP_FLT(0.0) || (isinf(_t%d) && !isinf(_t%d))) ? _t%d : fmod(_t%d, _t%d);"
                      " _t%d = (isinf(_t%d) && !isinf(_t%d)) ? _t%d : round((_t%d - _t%d) / _t%d);"
                      " if (_t%d * _t%d < 0) { _t%d += _t%d; _t%d -= SP_FLT(1.0); } }"
                      " sp_RbVal _t%d = sp_box_f_to_int(_t%d); SP_GC_ROOT_RBVAL(_t%d);"
                      " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                      " sp_PolyArray_push(_t%d, _t%d); sp_PolyArray_push(_t%d, sp_box_float(_t%d)); _t%d; })",
                   td, tm,
                   ty, td, tm, ty,
                   ty,
                   tm, tx, ty, tx, tx, tx, ty,
                   td, tx, ty, tx, tx, tm, ty,
                   ty, tm, tm, ty, td,
                   tq, td, tq,
                   tp, tp,
                   tp, tq, tp, tm, tp);
      }
      else if ((repr_of(c, argv[0]).kind == RK_BOXED || repr_as_ty(c, argv[0]) == TY_RATIONAL) && repr_of(c, id).elem == TY_POLY) {
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_poly_to_poly_array(sp_poly_divmod(sp_box_bigint(_t%d), ", tr, r, tr, tr);
        emit_boxed(c, argv[0], b);
        buf_puts(b, ")); })");
      }
      else emit_bigint_pair_call(c, b, r, arm->a, arm->b, argv[0]);
      break;
    case BG_DIV:
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        int tx = ++g_tmp, ty = ++g_tmp;
        buf_printf(b, "({ sp_float _t%d = sp_bigint_to_double(%s); sp_float _t%d = ", tx, r, ty);
        emit_expr(c, argv[0], b);
        buf_printf(b, "; if (_t%d == 0.0) sp_raise_cls(\"ZeroDivisionError\", \"divided by 0\");"
                      " sp_box_f_to_int(_t%d / _t%d); })", ty, tx, ty);
      }
      else if (repr_as_ty(c, argv[0]) == TY_RATIONAL) {
        int tr = ++g_tmp, ta = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Rational _t%d = ", tr, r, tr, ta);
        emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_bigint_div_rat(_t%d, _t%d); })", tr, ta);
      }
      else if (repr_of(c, argv[0]).kind == RK_BOXED) {
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_bigint_div_poly(_t%d, ", tr, r, tr, tr);
        emit_expr(c, argv[0], b); buf_puts(b, "); })");
      }
      else emit_bigint_binop_call(c, b, r, arm->b, argv[0]);
      break;
    case BG_BINOP:
      emit_bigint_binop_call(c, b, r, arm->a, argv[0]);
      break;
    case BG_CEILDIV: {
      /* ceil division = -((-a) div b); div is floor division */
      int tr = ++g_tmp, ta = ++g_tmp, tz = ++g_tmp, tn = ++g_tmp, tq = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tr, r, tr, ta);
      emit_bigint_operand(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = sp_bigint_new_int(0); SP_GC_ROOT(_t%d);"
                    " sp_Bigint *_t%d = sp_bigint_sub(_t%d, _t%d); SP_GC_ROOT(_t%d);"
                    " sp_Bigint *_t%d = sp_bigint_div(_t%d, _t%d); SP_GC_ROOT(_t%d);"
                    " sp_bigint_sub(_t%d, _t%d); })",
                 ta, tz, tz, tn, tz, tr, tn, tq, tn, ta, tq, tz, tq);
      break;
    }
    case BG_BITS: {
      if (node_may_own_to_int(c, argv[0])) {
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = sp_box_bigint(%s); SP_GC_ROOT_RBVAL(_t%d); sp_poly_int_bits_test(_t%d, ", tv, r, tv, tv);
        emit_boxed(c, argv[0], b);
        buf_printf(b, ", %d); })", !arm->a ? 0 : arm->a[0] == '!' ? 1 : 2);
        break;
      }
      int tr = ++g_tmp, t = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tr, r, tr, t);
      emit_bigint_operand(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", t);
      if (!arm->a)
        buf_printf(b, "(sp_bigint_cmp(sp_bigint_and(_t%d, _t%d), _t%d) == 0); })", tr, t, t);
      else
        buf_printf(b, "(sp_bigint_sign(sp_bigint_and(_t%d, _t%d)) %s 0); })", tr, t, arm->a);
      break;
    }
    case BG_PAIR:
      emit_bigint_pair_call(c, b, r, arm->a, arm->b, argv[0]);
      break;
    case BG_QUO: {
      /* quo divides as the boxed one does, exactly or as a Float: the
         operand read as a Bignum made a Float or a Rational a truncated
         Integer (sp_poly_as_bigint), and a zero one a (1/0) */
      int t = ++g_tmp, ta = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", t, r, t, ta);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_quo(sp_box_bigint(_t%d), _t%d); })", ta, t, ta);
      break;
    }
    case BG_INDEX1:
      if (repr_of(c, argv[0]).range == TY_INT) {
        /* Bignum bit-slice n[lo..hi]: shift down by lo, mask hi-lo+1 bits (or
           keep everything above lo for an endless range). Mirrors the int-
           receiver Range arm but over bigint ops (#3156). */
        int trv = ++g_tmp, tr = ++g_tmp, ts = ++g_tmp, tw = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Range _t%d = sp_range_ix(", trv, r, trv, tr);
        emit_expr(c, argv[0], b); buf_puts(b, ")");
        buf_printf(b, "; sp_int _lo%d = _t%d.nobeg"
                      " ? (sp_raise_cls(\"ArgumentError\","
                      " \"The beginless range for Integer#[] results in infinity\"), 0)"
                      " : _t%d.first;"
                      " uintptr_t _t%d = (uintptr_t)_t%d.last - (uintptr_t)_lo%d + (_t%d.excl ? 0 : 1);"
                      " if (!_t%d.noend && _t%d.last >= _lo%d && ((!_t%d.excl && _t%d.last == INTPTR_MAX) || _t%d > (uintptr_t)INTPTR_MAX))"
                      " sp_raise_cls(\"RangeError\", \"bignum too big to convert into 'long long'\");"
                      " sp_int _t%d = _lo%d <= -(sp_int)(sizeof(sp_int) * 8) ? (sp_int)0 : (sp_int)sp_bigint_to_int(sp_bigint_shr(_t%d, (int64_t)_lo%d));"
                      " _t%d.noend || _t%d.last < _lo%d || _t%d >= (uintptr_t)(sizeof(sp_int) * 8) ? _t%d"
                      " : (sp_int)((uintptr_t)_t%d & (((uintptr_t)1 << _t%d) - 1)); })",
                   tr, tr, tr,
                   tw, tr, tr, tr,
                   tr, tr, tr, tr, tr, tw,
                   ts, tr, trv, tr,
                   tr, tr, tr, tw, ts,
                   ts, tw);
      }
      else {
        int trv = ++g_tmp, tn = ++g_tmp;
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", trv, r, trv, tn);
        /* a bit index typed Bignum past the word reads past every limb: the
           sign bit, or 0 below bit 0 (sp_bigint_shift_count saturates it) */
        if (repr_of(c, argv[0]).kind != RK_BOXED && repr_as_ty(c, argv[0]) == TY_BIGINT) {
          buf_puts(b, "sp_bigint_shift_count("); emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        /* (and so does a boxed one that holds a Bignum, a local that may hold a String as well) */
        else if (repr_of(c, argv[0]).kind == RK_BOXED) {
          int tv = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", tv);
          emit_boxed(c, argv[0], b);
          buf_printf(b, "; _t%d.tag == SP_TAG_BIGINT && _t%d.v.p ? sp_bigint_shift_count((sp_Bigint *)_t%d.v.p) : sp_poly_arg_int_chk(_t%d); })",
                     tv, tv, tv, tv);
        }
        else emit_int_expr(c, argv[0], b);
        buf_printf(b, "; _t%d < 0 ? (sp_int)0 : (sp_int)(sp_bigint_to_int(sp_bigint_shr(_t%d, _t%d)) & 1); })",
                   tn, trv, tn);
      }
      break;
    case BG_INDEX2: {
      /* Bignum n[start, len]: the len-bit field starting at bit `start`. */
      int trv = ++g_tmp, tst = ++g_tmp, tln = ++g_tmp, tsh = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", trv, r, trv, tst);
      emit_to_int_expr(c, argv[0], b);
      buf_printf(b, "; sp_int _t%d = ", tln); emit_to_int_expr(c, argv[1], b);
      buf_printf(b, "; (_t%d < 0 || _t%d <= 0) ? (sp_int)0 : ({ sp_int _t%d = (sp_int)sp_bigint_to_int(sp_bigint_shr(_t%d, (int64_t)_t%d));"
                    " (uintptr_t)_t%d >= sizeof(sp_int) * 8 ? _t%d"
                    " : (sp_int)((uintptr_t)_t%d & (((uintptr_t)1 << _t%d) - 1)); }); })",
                 tst, tln, tsh, trv, tst,
                 tln, tsh,
                 tsh, tln);
      break;
    }
    case BG_CLAMP: {
      /* clamp(lo, hi): compare in bigint; an sp_int bound promotes (#3129) */
      int tcr = ++g_tmp, tcl = ++g_tmp, tch = ++g_tmp;
      /* receiver and each bound evaluated once in source order and held
         across subsequent evaluations, which can allocate (#4049) */
      buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tcr, r, tcr, tcl);
      emit_bigint_operand(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tcl, tch); emit_bigint_operand(c, argv[1], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_cmp(_t%d, _t%d) < 0 ? _t%d"
                    " : sp_bigint_cmp(_t%d, _t%d) > 0 ? _t%d : _t%d; })",
                 tch, tcr, tcl, tcl, tcr, tch, tch, tcr);
      break;
    }
    case BG_POWMOD: {
      /* An exponent that may be a Bignum, nil or another class (or is only
         known boxed) goes boxed to sp_bigint_powmod_arg, which takes a Bignum
         one through sp_bigint_powmod_big and raises pow's own TypeError for the
         rest; converting it to a word raised RangeError for a Bignum. */
      int tr = ++g_tmp, te = ++g_tmp, tm = ++g_tmp;
      if (repr_as_ty(c, argv[0]) != TY_INT || repr_of(c, argv[0]).big || repr_of(c, argv[0]).kind == RK_BOXED ||
          (repr_opt_producer(c, argv[0]) && nullable_int_value(c, argv[0]))) {
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tr, r, tr, te);
        emit_boxed(c, argv[0], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Bigint *_t%d = ", te, tm);
        emit_bigint_operand(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_powmod_arg(_t%d, _t%d, _t%d); })", tm, tr, te, tm);
      }
      else {
        buf_printf(b, "({ sp_Bigint *_t%d = %s; SP_GC_ROOT(_t%d); sp_int _t%d = ", tr, r, tr, te);
        emit_int_expr(c, argv[0], b);
        buf_printf(b, "; sp_Bigint *_t%d = ", tm);
        emit_bigint_operand(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_powmod(_t%d, _t%d, _t%d); })", tm, tr, te, tm);
      }
      break;
    }
  }
  free(rs.p);
  return 1;
}

/* a Range literal receiver that still types as the int TY_RANGE (a mixed or beginless / endless string range) */
int emit_call_range_literal_arms(Compiler *c, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0) {
  /* string-range literal methods: the int-only sp_Range struct can't hold
     string bounds, so inline strcmp / char-iteration for a literal
     `("a".."z")` receiver. */
  /* A string-range LITERAL is the distinct sp_StrRange value type now, served
     by emit_range_call; this arm is left for the shapes that still type as the
     int TY_RANGE (a mixed or beginless/endless string range). (#3064) */
  if (recv >= 0 && rt == TY_RANGE &&
      nt_kind(nt, nt_paren_single(c->nt, recv)) == NK_RangeNode) {
    int rnode = nt_paren_single(c->nt, recv);
    int lo = nt_ref(nt, rnode, "left"), hi = nt_ref(nt, rnode, "right");
    if (lo >= 0 && hi >= 0 && repr_as_ty(c, lo) == TY_STRING && repr_as_ty(c, hi) == TY_STRING) {
      int excl = nt_range_excl(nt, rnode);
      if (is_range_membership(name) && argc == 1) {
        if (a0 != TY_STRING) {
          /* a non-string can't be in a string range: false (eval arg) */
          buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), 0)");
        }
        else {
          int ta = ++g_tmp;
          buf_printf(b, "({ const char *_t%d = ", ta); emit_expr(c, argv[0], b);
          buf_puts(b, "; (sp_str_cmp_bytes("); emit_expr(c, lo, b); buf_printf(b, ", _t%d) <= 0 && sp_str_cmp_bytes(_t%d, ", ta, ta);
          emit_expr(c, hi, b); buf_printf(b, ") %s 0); })", excl ? "<" : "<=");
        }
        return 1;
      }
      if (is_to_a_name(name) && argc == 0) {
        /* succ-based string range (handles multi-char: "aa".."ac" etc.) */
        buf_puts(b, "sp_StrArray_from_string_range("); emit_expr(c, lo, b);
        buf_puts(b, ", "); emit_expr(c, hi, b); buf_printf(b, ", %d)", excl);
        return 1;
      }
    }
  }
  return 0;
}

/* Is the receiver of a times / upto / downto form held as an sp_int, or boxed
   (an Integer parameter under promote mode)? */
static int int_or_boxed_operand(Compiler *c, int node) {
  Repr tr = repr_of(c, node);
  TyKind t = tr.as_ty;
  return t == TY_INT || tr.kind == RK_BOXED;
}

/* Is a limit a boxed or Bignum value, which the step forms read by its kind? */
static int boxed_or_big_operand(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  return r.kind == RK_BOXED || r.big;
}

/* the Integer and Range iterators in expression position: range.step(n) { }, times / upto / downto / step with a block (answering the receiver), and the blockless forms that answer a Range */
int emit_call_iter_expr_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* range.step(n) { } in expression position: run the loop, evaluate to the
     receiver range (Ruby returns self) (#2415) */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 && is_step_call(name) &&
      (repr_of(c, recv).range == TY_INT || repr_of(c, recv).range == TY_FLOAT)) {
    int slot = g_argov.n, bound = iter_recv_bind_once(c, recv);
    buf_puts(b, "({ ");
    emit_iteration_stmt(c, id, b, 0);
    emit_expr(c, recv, b); buf_puts(b, "; })");
    if (bound) view_unbind(slot);
    return 1;
  }
  /* n.times/upto/downto/step { ... } in expression position: run the loop
     (lowered to a statement) and evaluate to the receiver (Ruby returns self).
     A Rational receiver only steps. */
  if (recv >= 0 && nt_ref(nt, id, "block") >= 0 &&
      (((is_integer_iteration(name)) &&
        repr_as_ty(c, recv) == TY_INT) ||
       /* a Float steps too, and a boxed receiver's Float arm re-enters here
          in expression position (#4763) */
       (is_step_call(name) &&
        (repr_as_ty(c, recv) == TY_RATIONAL || repr_as_ty(c, recv) == TY_FLOAT ||
         repr_of(c, recv).big || an_rat_value(c, recv))))) {
    /* the receiver is read twice, by the loop and as the answer: one that
       acts (`next_n.times { }`) is bound once */
    int slot = g_argov.n, bound = iter_recv_bind_once(c, recv);
    buf_puts(b, "({ ");
    emit_iteration_stmt(c, id, b, 0);
    emit_expr(c, recv, b); buf_puts(b, "; })");
    if (bound) view_unbind(slot);
    return 1;
  }
  if (recv >= 0 && nt_ref(nt, id, "block") < 0 && is_int_step(name) &&
      int_or_boxed_operand(c, recv)) {
    int bounded = is_bounded_int_step(name);
    int up = is_upto_name(name);
    /* ...and where the blockless form is not kept as its Range for the call
       on it (an_int_step_range_chain), the Enumerator CRuby answers, over the
       same Integers, with the receiver read once */
    if (repr_as_ty(c, id) == TY_ENUMERATOR &&
        ((!bounded && argc == 0) || (bounded && argc == 1))) {
      int tr = ++g_tmp;
      buf_printf(b, "({ sp_int _t%d = ", tr);
      if (up) emit_upto_recv(c, recv, argv[0], b);
      else emit_int_recv_named(c, recv, name, b);
      buf_puts(b, "; ");
      if (!bounded) {
        buf_printf(b, "sp_int_step_enum((sp_Range){ .first = 0, .last = _t%d, .excl = 1 }, _t%d, NULL, sp_box_nil()); })", tr, tr);
        return 1;
      }
      int tl = ++g_tmp;
      if (repr_as_ty(c, argv[0]) == TY_FLOAT) {
        /* a Float limit is not truncated: upto floors it, downto ceils it */
        buf_printf(b, "sp_float _t%d = ", tl); emit_expr(c, argv[0], b);
        if (up) buf_printf(b, "; sp_int_step_enum((sp_Range){ .first = _t%d, .last = sp_flt_range_bound(_t%d, 1), .excl = 0 }", tr, tl);
        else buf_printf(b, "; sp_int_step_enum(sp_range_new_step(_t%d, sp_flt_range_bound(_t%d, 0), 0, -1LL)", tr, tl);
        buf_printf(b, ", _t%d, \"%s\", sp_box_float(_t%d)); })", tr, name, tl);
      }
      else if (ty_never_compares_int(repr_as_ty(c, argv[0]))) {
        /* a limit that never compares with an Integer (a String in a local):
           the Enumerator raises the comparison's ArgumentError when walked,
           where the limit was read as an offset */
        int tv = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = ", tv); emit_boxed(c, argv[0], b);
        buf_printf(b, "; (void)_t%d; sp_enum_int_cmp_raise_lazy(_t%d); })", tr, tv);
      }
      else if (boxed_or_big_operand(c, argv[0]) || ty_is_object(repr_as_ty(c, argv[0]))) {
        /* a boxed or Bignum limit, or an object, is labeled as it is, and
           bounds the walk by its kind */
        int tv = ++g_tmp;
        emit_root_boxed_node(c, argv[0], tv, " ", b);
        buf_printf(b, "sp_int _t%d = sp_int_step_lim(_t%d, %d)", tl, tv, up);
        if (up) buf_printf(b, "; sp_int_step_enum((sp_Range){ .first = _t%d, .last = _t%d, .excl = 0 }", tr, tl);
        else buf_printf(b, "; sp_int_step_enum(sp_range_new_step(_t%d, _t%d, 0, -1LL)", tr, tl);
        buf_printf(b, ", _t%d, \"%s\", _t%d); })", tr, name, tv);
      }
      else {
        buf_printf(b, "sp_int _t%d = ", tl); emit_int_expr(c, argv[0], b);
        if (up) buf_printf(b, "; sp_int_step_enum((sp_Range){ .first = _t%d, .last = _t%d, .excl = 0 }", tr, tl);
        else buf_printf(b, "; sp_int_step_enum(sp_range_new_step(_t%d, _t%d, 0, -1LL)", tr, tl);
        buf_printf(b, ", _t%d, \"%s\", sp_box_int(_t%d)); })", tr, name, tl);
      }
      return 1;
    }
    /* n.times / lo.upto(hi) / hi.downto(lo) without block: produce sp_Range for chaining */
    /* A boxed receiver (an Integer parameter under promote mode) is unboxed
       with the argument conversion, which is what the block forms do. */
    if (repr_of(c, id).range == TY_INT) {
      if (!bounded) {
        buf_puts(b, "(sp_Range){ .first = 0, .last = "); emit_int_recv_named(c, recv, name, b); buf_puts(b, ", .excl = 1 }");
        return 1;
      }
      if (argc == 1) {
        /* a boxed or Bignum limit is read by its kind (sp_int_step_range), as
           is one that never compares with an Integer */
        if (boxed_or_big_operand(c, argv[0]) || ty_is_object(repr_as_ty(c, argv[0])) || ty_never_compares_int(repr_as_ty(c, argv[0]))) {
          buf_puts(b, "sp_int_step_range(");
          if (up) emit_upto_recv(c, recv, argv[0], b); else emit_int_recv_named(c, recv, name, b);
          buf_puts(b, ", "); emit_boxed(c, argv[0], b); buf_printf(b, ", %d)", up);
          return 1;
        }
        /* a Float limit is not truncated: upto floors it, downto ceils it;
           descending downto uses step=-1 so .to_a keeps the direction. */
        int lf = repr_as_ty(c, argv[0]) == TY_FLOAT;
        if (up) { buf_puts(b, "(sp_Range){ .first = "); emit_upto_recv(c, recv, argv[0], b); buf_puts(b, ", .last = "); }
        else { buf_puts(b, "sp_range_new_step("); emit_int_recv_named(c, recv, name, b); buf_puts(b, ", "); }
        if (lf) { buf_puts(b, "sp_flt_range_bound("); emit_expr(c, argv[0], b); buf_printf(b, ", %d)", up); }
        else emit_int_expr(c, argv[0], b);
        buf_puts(b, up ? ", .excl = 0 }" : ", 0, -1LL)");
        return 1;
      }
    }
  }
  return 0;
}

/* Float#rationalize(eps), shared by the typed route (emit_op_float_rationalize)
   and a nullable Float's: CRuby reads eps.abs. An epsilon of a number kind,
   or boxed, converts; any other raises NoMethodError for #abs (a user
   object's own abs is not called), not a conversion's TypeError. */
int rationalize_eps_is_number(TyKind et) {
  return et == TY_RATIONAL || et == TY_COMPLEX || et == TY_INT || et == TY_FLOAT ||
         et == TY_BIGINT || et == TY_POLY || et == TY_UNKNOWN;
}
void emit_rationalize_eps_raise(Compiler *c, int arg, Buf *b) {
  buf_puts(b, "sp_raise_nomethod(sp_nomethod_msg(\"abs\", ");
  emit_boxed(c, arg, b);
  buf_puts(b, "));");
}
/* The epsilon as the float sp_float_rationalize takes. emit_float_expr casts
   a Rational with (sp_float)(<struct>), which the C compiler rejects, so a
   Rational goes through sp_rational_to_f (#3224). */
void emit_rationalize_eps_float(Compiler *c, int arg, TyKind et, Buf *b) {
  if (et == TY_RATIONAL) { buf_puts(b, "sp_rational_to_f("); emit_expr(c, arg, b); buf_puts(b, ")"); }
  else if (et == TY_COMPLEX) { buf_puts(b, "sp_complex_abs("); emit_expr(c, arg, b); buf_puts(b, ")"); }
  else if (ty_is_untyped(et)) {
    int t = ++g_tmp;
    buf_puts(b, "({ "); t = hold_operand(c, arg, TY_POLY, 1, t, 1, " ", b);
    buf_printf(b, "sp_poly_to_f_with_rational(sp_poly_abs(_t%d)); })", t);
  }
  else emit_float_expr(c, arg, b);
}

int emit_op_float_rationalize(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int arg = argv[0];
  /* the receiver: a Float, or a Rational (the Rational row of the same name
     ends here too, and answers through sp_rational_rationalize) */
  Buf rf; memset(&rf, 0, sizeof rf);
  if (x->rtext) buf_puts(&rf, x->rtext);
  else emit_expr(c, x->recv, &rf);
  const char *r = rf.p ? rf.p : "";
  TyKind et = repr_as_ty(c, arg);
  if (!rationalize_eps_is_number(et)) {
    buf_printf(b, "({ (void)(%s); ", r);
    emit_rationalize_eps_raise(c, arg, b);
    buf_puts(b, " sp_float_rationalize0(SP_FLT(0.0)); })");
  }
  else if (x->rt != TY_RATIONAL) {
    buf_printf(b, "sp_float_rationalize(%s, ", r);
    emit_rationalize_eps_float(c, arg, et, b);
    buf_puts(b, ")");
  }
  else if (ty_is_untyped(et)) {
    buf_printf(b, "sp_rational_rationalize_v(%s, ", r);
    emit_boxed(c, arg, b);
    buf_puts(b, ")");
  }
  else {
    buf_printf(b, "sp_rational_rationalize(%s, ", r);
    emit_rationalize_eps_float(c, arg, et, b);
    buf_printf(b, ", %d)", et != TY_FLOAT && et != TY_COMPLEX);
  }
  free(rf.p);
  return 1;
}

/* The keyword is structural, so the Range row delegates its emission here. */
int emit_op_range_clone(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc; const int *argv = nt_call_args(nt, x->id, &argc);
  if (!argv || argc != 1) return 0;
  if (nt_kind(nt, argv[0]) != NK_KeywordHashNode) return 0;
  int fv = kwh_lookup(nt, argv[0], "freeze");
  int fk = fv >= 0 ? nt_kind(nt, fv) : NK_NilNode;
  if (fk != NK_TrueNode && fk != NK_FalseNode && fk != NK_NilNode) return 0;
  int t = ++g_tmp;
  buf_printf(b, "({ %s _t%d = ", c_type_name(x->rt), t);
  emit_expr(c, x->recv, b);
  buf_puts(b, "; ");
  if (fk != NK_NilNode) buf_printf(b, "_t%d.unfrozen = %d; ", t, fk == NK_FalseNode);
  buf_printf(b, "_t%d; })", t);
  return 1;
}

int emit_op_range_freeze(Compiler *c, const BopCtx *x, Buf *b) {
  int t = ++g_tmp;
  int rk = nt_kind(c->nt, x->recv);
  if (nt_is_const_ref_kind(rk)) {
    buf_printf(b, "({ %s *_t%d = ", c_type_name(x->rt), t);
    emit_constant_slot(c, x->recv, b);
    buf_printf(b, "; _t%d->unfrozen = 0; *_t%d; })", t, t);
    return 1;
  }
  buf_printf(b, "({ %s _t%d = ", c_type_name(x->rt), t);
  emit_expr(c, x->recv, b);
  buf_printf(b, "; _t%d.unfrozen = 0; ", t);
  if (nt_is_lvar_or_ivar_read_kind(rk) ||
      rk == NK_ClassVariableReadNode || rk == NK_GlobalVariableReadNode) {
    emit_slot_expr(c, x->recv, b); buf_printf(b, " = _t%d; ", t);
  }
  buf_printf(b, "_t%d; })", t);
  return 1;
}

/* Does kind k get an arm of its own in call id's miss (poly_kind_arms_open)? In a boxed dispatch's default the String,
   the Array and the Hash have arms already, and in a computed send, where each name the program may send is the call
   again, every kind for every name is most of the program's text: the scalar kinds and Dir only. */
static int poly_kind_arm_wanted(int id, TyKind k) {
  if (g_arm.dsend) return k == TY_INT || k == TY_FLOAT || k == TY_DIR;
  return g_arm.pd_skip != id || (k != TY_STRING && k != TY_POLY_ARRAY && k != TY_POLY_POLY_HASH);
}

/* The arm of call id for a value of kind k, held in _t<tv>, from k's row. Declined where the row refuses the call or
   stages code ahead of the statement, which would run for every value, ahead of the tag test: the call is re-entered
   then (poly_reentry_arm), its prelude inside its own arm. An operand is converted inside the arm for the same
   reason, not held ahead of the call (ConvHold). */
static int poly_row_arm(Compiler *c, int id, int recv, TyKind k, const char *name, int tv, Buf *b) {
  char box[24]; snprintf(box, sizeof box, "_t%d", tv);
  Buf rd; memset(&rd, 0, sizeof rd);
  Buf pre; memset(&pre, 0, sizeof pre);
  emit_unbox_text(c, k, box, &rd);
  int sv_argov = g_argov.n;
  volatile int ok = 0;
  ArmProbe ap; arm_probe_begin(c, &ap, &pre);
  g_conv.hold = NULL;
  if (setjmp(g_unsup.recover) == 0) {
    argov_reserve();
    view_bind(recv, "%s", rd.p);
    int fv = view_push_typed_face(c, recv, k, 0);
    ok = emit_builtin_op_arm_boxed(c, id, recv, k, name, b) && pre.len == 0;
    view_pop(c, fv);
  }
  else arm_probe_dropped(&ap);
  arm_probe_end(c, &ap, ok);
  view_unbind(sv_argov);
  free(rd.p); free(pre.p);
  return ok;
}

/* Is the call's answer on a value of kind k the value itself, by a row whose text is its receiver ("$r")? The held value
   is the answer then: a face may read a copy of it, as a typed Hash's to_hash did. */
static int poly_kind_answers_held(TyKind k, const char *name, int argc, int blk) {
  const BuiltinOp *op = bop_find(k == TY_POLY_ARRAY ? BOP_ANY_ARRAY : k == TY_POLY_POLY_HASH ? BOP_ANY_HASH : k, name, argc, blk);
  return op && op->arg && (op->flags & BOPF_SELF) && sp_streq(op->arg, "$r");
}

/* Does poly_kind_arms_open open for call id: is there a kind whose row, or whose class's public method, it asks? */
int poly_kind_arms_wanted(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  if (!name || nt_ref(nt, id, "receiver") < 0 || nt_call_has_block_arg(nt, id) || g_argov.n + 8 > MAX_ARG_OVERRIDE) return 0;
  int argc; const int *argv = call_args(nt, id, &argc);
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS)) return 0;
  int blk = nt_ref(nt, id, "block") >= 0;
  for (const PolyRowKind *p = poly_row_kinds; p->cls; p++)
    if (poly_kind_arm_wanted(id, p->kind) && (poly_kind_row(c, p->kind, name, argc, blk) || poly_kind_answers(c, p, name)))
      return 1;
  return 0;
}

/* A boxed value of one of poly_row_kinds reaches a call no target of the program and
   no family of the boxed dispatch answers. CRuby calls the value's own
   method, and the typed receiver of that kind answers it from its row, so
   each kind with a row for the call (poly_kind_row) gets an arm, tag-guarded, ahead of
   the NoMethodError: the value read as that kind (a view of the receiver),
   the row's own emitter, its answer boxed. The receiver and the arguments
   are held in boxed temps first, in source order, so the arms and the
   default read each once; they stay held until poly_kind_arms_close.
   Answers 1 when it held them (the caller writes the default and closes),
   0 and nothing held when no kind has a row for the call. When arms
   were made b gets `(tag test ? arm : tag test ? arm : `, the close its `)`. */
int poly_kind_arms_open(Compiler *c, int id, PolyKindArms *pa, Buf *b) {
  const NodeTable *nt = c->nt;
  memset(pa, 0, sizeof *pa);
  if (!poly_kind_arms_wanted(c, id)) return 0;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block") >= 0;
  int argc; (void)call_args(nt, id, &argc);
  int tv = hoist_boxed_rooted(c, recv);
  pa->mark = hoist_dispatch_args(c, nt_ref(nt, id, "arguments"), 0);
  argov_reserve();
  view_bind_temp(recv, tv);
  pa->open = 1;
  Buf ab; memset(&ab, 0, sizeof ab);
  for (const PolyRowKind *p = poly_row_kinds; p->cls; p++) {
    if (!poly_kind_arm_wanted(id, p->kind)) continue;
    const BuiltinOp *row = poly_kind_row(c, p->kind, name, argc, blk);
    if (!row && !poly_kind_answers(c, p, name)) continue;
    Buf one; memset(&one, 0, sizeof one);
    int ok = poly_kind_answers_held(p->kind, name, argc, blk);
    if (ok) buf_printf(&one, "_t%d", tv);
    else ok = row && poly_row_arm(c, id, recv, p->kind, name, tv, &one);
    if (!ok) { free(one.p); memset(&one, 0, sizeof one); ok = poly_reentry_arm(c, id, p->kind, tv, &one); }
    if (ok) {
      buf_puts(&ab, "(");
      buf_printf(&ab, p->test, tv, tv, tv);
      buf_printf(&ab, ") ? %s : ", one.p ? one.p : "sp_box_nil()");
      pa->arms++;
    }
    free(one.p);
  }
  if (pa->arms) { buf_puts(b, "("); buf_puts(b, ab.p); }
  free(ab.p);
  return 1;
}

void poly_kind_arms_close(PolyKindArms *pa, Buf *b) {
  if (!pa->open) return;
  if (pa->arms) buf_puts(b, ")");
  view_unwind(pa->mark);
  pa->open = 0;
}
