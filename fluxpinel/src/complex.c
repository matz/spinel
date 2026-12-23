/* complex.c -- Kernel#Complex and the class methods of Complex.

   spinel's codegen gives each form a function of the runtime (Complex in
   src/codegen_call.c of spinel, and emit_complex_real_args). Fluxpinel
   calls the functions that it gives to a boxed argument. A Complex is an
   sp_Complex of the runtime: two doubles and a flag that says which part
   is a Float. The generated wrappers give its methods. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* Kernel#Complex(a) and Complex(a, b), as codegen gives a boxed argument:
   a Complex combines as a + b*i, a String parses whole, and a real number
   is a part (sp_poly_complex_arg, sp_complex_convert2). With raise 0
   (exception: false), nil, a String that does not parse and a value with
   no conversion give nil. */
static sp_RbVal fx_kernel_complex(int argc, sp_RbVal *argv, int raise) {
  sp_RbVal a = argv[0], b = argc == 2 ? argv[1] : sp_box_int(0);
  if (!raise) {
    for (int i = 0; i < argc; i++) {
      sp_RbVal v = argv[i];
      int real = v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_FLT || sp_poly_is_rat_kind(v);
      if (!real && !fx_is_string(v) && !(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX)) return sp_box_nil();
    }
    sp_convert_soft = 1;
    sp_convert_failed = 0;
    int fa = 0, fb = 0;
    sp_Complex x = sp_poly_complex_arg(a, &fa, argc < 2);
    sp_Complex y = argc < 2 ? sp_complex_ii(0, 0) : sp_poly_complex_arg(b, &fb, 0);
    sp_convert_soft = 0;
    return sp_convert_failed ? sp_box_nil() : sp_box_complex(sp_complex_convert2(x, fa, y, fb));
  }
  /* true and false name themselves, as emit_complex_bool_reject raises */
  if (a.tag == SP_TAG_BOOL || (argc == 2 && b.tag == SP_TAG_BOOL)) sp_complex_reject_bool(a, b, argc);
  if (argc == 1 && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) return a;
  int fa = 0, fb = 0;
  sp_Complex x = sp_poly_complex_arg(a, &fa, argc < 2);
  sp_Complex y = argc < 2 ? sp_complex_ii(0, 0) : sp_poly_complex_arg(b, &fb, 0);
  return sp_box_complex(sp_complex_convert2(x, fa, y, fb));
}

/* An argument of Complex.rect or Complex.polar: a real number, or a
   Complex with an imaginary part of zero (sp_complex_real_chk). The
   answer holds the value in re and the Float flag in SP_CPLX_RE_F. */
static sp_Complex fx_complex_real(sp_RbVal v) {
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p) return sp_complex_real_chk(*(sp_Complex *)v.v.p);
  if (v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_FLT || sp_poly_is_rat_kind(v)) return sp_poly_as_complex(v);
  sp_raise_cls("TypeError", "not a real");
}

static int fx_is_complex(sp_RbVal v) { return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_COMPLEX && v.v.p; }

static int fx_is_real(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT || v.tag == SP_TAG_FLT || sp_poly_is_rat_kind(v);
}

/* A real number as a Complex, as codegen lifts the receiver of
   `Integer op Complex`: each part its kind. */
static sp_Complex fx_complex_lift(sp_RbVal v) {
  return sp_poly_as_complex(v);
}

/* Complex#<=>: the order of the real parts when neither has an imaginary
   part, else nil, as in CRuby. */
static sp_RbVal fx_complex_cmp(sp_Complex a, sp_Complex b) {
  if (sp_complex_im_f(a) != 0 || sp_complex_im_f(b) != 0) return sp_box_nil();
  sp_float x = sp_complex_re_f(a), y = sp_complex_re_f(b);
  return sp_box_int(x < y ? -1 : x > y ? 1 : 0);
}

/* An operator of a real number with a Complex operand: the receiver
   lifted to a Complex, then the operation of two Complexes. Answers 1 and
   sets *out when it handles the call. */
static int fx_real_complex_op(sp_RbVal r, const char *name, sp_RbVal c, sp_RbVal *out) {
  int cmp = FX_IS("==") || FX_IS("===") || FX_IS("!=") || FX_IS("<=>");
  if (!cmp && !FX_IS("+") && !FX_IS("-") && !FX_IS("*") && !FX_IS("/") && !FX_IS("quo") && !FX_IS("fdiv") && !FX_IS("**"))
    return 0;
  /* (a Bignum or a big Rational is no Complex part, sp_poly_as_complex's
     RangeError: it compares with the Complex as the runtime's boxed
     comparison does, by the real part where the imaginary one is zero) */
  if (cmp && (r.tag == SP_TAG_BIGINT || (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_BIG_RATIONAL))) {
    if (FX_IS("<=>")) {
      sp_oint o = sp_poly_spaceship(r, c);
      *out = o.nil ? sp_box_nil() : sp_box_int(o.v);
    }
    else {
      int eq = sp_poly_eq(r, c);
      *out = sp_box_bool(name[0] == '!' ? !eq : eq);
    }
    return 1;
  }
  sp_Complex a = fx_complex_lift(r), b = *(sp_Complex *)c.v.p;
  if (FX_IS("+")) *out = sp_box_complex(sp_complex_add(a, b));
  else if (FX_IS("-")) *out = sp_box_complex(sp_complex_sub(a, b));
  else if (FX_IS("*")) *out = sp_box_complex(sp_complex_lmul_poly(r, b));   /* (a Fixnum or a Float times each part) */
  else if (FX_IS("/") || FX_IS("quo") || FX_IS("fdiv")) *out = sp_box_complex(sp_complex_div(a, b));
  else if (FX_IS("**")) *out = sp_box_complex(sp_complex_pow_c(a, b));
  else if (FX_IS("==") || FX_IS("===")) *out = sp_box_bool(sp_complex_eq(a, b));
  else if (FX_IS("!=")) *out = sp_box_bool(!sp_complex_eq(a, b));
  else if (FX_IS("<=>")) *out = fx_complex_cmp(a, b);
  else return 0;
  return 1;
}

/* The methods of a Complex, and of a real number with a Complex operand,
   that the generic arms of fx_core and the wrappers answer wrongly. ==
   compares with any number (sp_complex_eq); a Complex has no order, so <,
   <=, >, >=, between? and clamp are NoMethodError, as in CRuby. Answers 1
   and sets *out when it handles the call. */
static int fx_complex_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  /* a Rational with a Complex operand: the table has + - * / fdiv, and
     == != and === */
  if (argc == 1 && fx_is_real(r) && fx_is_complex(argv[0]) &&
      !(sp_poly_is_rat_kind(r) && (FX_IS("+") || FX_IS("-") || FX_IS("*") || FX_IS("/") || FX_IS("fdiv") ||
                                   FX_IS("==") || FX_IS("!=") || FX_IS("==="))))
    return fx_real_complex_op(r, name, argv[0], out);
  if (!fx_is_complex(r)) return 0;
  /* == and != with an object of the program: the object answers with its
     own ==, as Complex#== asks it. The table has the numbers, and answers
     unequal for any other value. */
  if (argc == 1 && (FX_IS("==") || FX_IS("!=")) && fx_is_fx_object(argv[0])) {
    int eq = sp_poly_truthy(fx_send(argv[0], "==", 1, &r));
    *out = sp_box_bool(name[0] == '!' ? !eq : eq);
    return 1;
  }
  /* a Symbol operand names itself, as rb_num_coerce does */
  if (argc == 1 && argv[0].tag == SP_TAG_SYM &&
      (FX_IS("+") || FX_IS("-") || FX_IS("*") || FX_IS("/") || FX_IS("**") || FX_IS("quo") || FX_IS("fdiv")))
    sp_raise_cls("TypeError", sp_sprintf("%s can't be coerced into Complex", sp_poly_inspect(argv[0])));
  /* fdiv(real) divides each part in Floats; the generator skips that row */
  if (argc == 1 && FX_IS("fdiv") && fx_is_real(argv[0])) {
    *out = sp_box_complex(sp_complex_div_real(*(sp_Complex *)r.v.p, sp_poly_to_f_with_rational(argv[0])));
    return 1;
  }
  if (FX_IS("<") || FX_IS("<=") || FX_IS(">") || FX_IS(">=") || FX_IS("between?") || FX_IS("clamp"))
    sp_raise_nomethod(sp_nomethod_msg(name, r));
  return 0;
}

/* to_c of a real number and of nil: the number as the real part, with
   the Float flag of a Float or a Rational (a Rational is its Float). */
static int fx_to_c(sp_RbVal r, const char *name, int argc, sp_RbVal *out) {
  if (argc || !FX_IS("to_c")) return 0;
  if (r.tag == SP_TAG_NIL || r.tag == SP_TAG_INT || r.tag == SP_TAG_BIGINT) {
    *out = sp_box_complex(r.tag == SP_TAG_NIL ? sp_complex_ii(0, 0) : sp_poly_as_complex(r));
    return 1;
  }
  if (r.tag == SP_TAG_FLT || sp_poly_is_rat_kind(r)) {
    *out = sp_box_complex(sp_poly_as_complex(r));
    return 1;
  }
  return 0;
}

/* A class method of Complex. Answers 1 and sets *out when it handles the
   call. */
static int fx_complex_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Complex") || argc < 1 || argc > 2) return 0;
  int polar = FX_IS("polar");
  if (!polar && !FX_IS("rect") && !FX_IS("rectangular")) return 0;
  sp_Complex a = fx_complex_real(argv[0]), b = argc == 2 ? fx_complex_real(argv[1]) : sp_complex_ii(0, 0);
  if (polar) {
    *out = sp_box_complex(sp_complex_polar(sp_complex_re_f(a), sp_complex_re_f(b), sp_complex_re_is_f(a)));
  } else {
    *out = sp_box_complex(sp_complex_join(a, b));
  }
  return 1;
}
