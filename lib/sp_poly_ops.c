/* lib/sp_poly_ops.c -- cold boxed-value operators and dispatch helpers.

   Companion to lib/sp_poly_cold.c: compiled once into the runtime archives
   using SPINEL_EXT_HOST so generated translation units keep only the small
   inline fast paths (e.g. INT/FLT arithmetic and comparisons) in spinel_rt.h.
   Must stay independent of SP_INT_OVERFLOW_MODE_* / SP_TU_BIVAR_USER and
   reach zero writable statics (verified by tools/poly_cold_check.rb). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define SPINEL_EXT_HOST 1
#include "sp_compat.h"
#undef SP_CONSTRUCTOR
#define SP_CONSTRUCTOR SP_UNUSED
#define sp_sym_to_s sp_poly_cold_sym_to_s
#define sp_class_to_s sp_poly_cold_class_to_s
#define sp_sym_intern sp_poly_cold_sym_intern
#define sp_sym_intern_n sp_poly_cold_sym_intern_n
#include "spinel_rt.h"

extern sp_Bigint *sp_bigint_new_u64(uint64_t v);

/* Integer#<< with runtime overflow mode (matches sp_int_shl + promote arm). */
static sp_RbVal sp_poly_int_shl_m(sp_int a, sp_int n, int ov_mode) {
  const sp_int w = (sp_int)(sizeof(sp_int) * 8);
  if (n < 0) {
    sp_int s = (n == INTPTR_MIN) ? INTPTR_MAX : -n;
    return sp_box_int(s >= w ? (a < 0 ? -1 : 0) : (a >> s));
  }
  if (ov_mode == SP_OV_WRAP) {
    return sp_box_int(n >= w ? 0 : (sp_int)((uintptr_t)a << n));
  }
  if (ov_mode == SP_OV_PROMOTE) {
    if (a != 0) {
      sp_int r = n >= w ? 0 : (sp_int)((uintptr_t)a << n);
      if (n >= w || (r >> n) != a)
        return sp_box_bigint(sp_bigint_shl(sp_bigint_new_int(a), n));
      return sp_box_int(r);
    }
    return sp_box_int(0);
  }
  if (n >= w) {
    if (a == 0) return sp_box_int(0);
    sp_raise_cls("RangeError", "integer overflow in <<");
  }
  sp_int r = (sp_int)((uintptr_t)a << n);
  if ((r >> n) != a) sp_raise_cls("RangeError", "integer overflow in <<");
  return sp_box_int(r);
}

/* Big Rational + - * / with runtime overflow mode. */
sp_RbVal sp_poly_brat_op_m(int op, sp_RbVal a, sp_RbVal b, int ov_mode) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_Bigint *an, *ad, *bn, *bd;
  sp_poly_to_brat(a, &an, &ad); SP_GC_ROOT(an); SP_GC_ROOT(ad);
  sp_poly_to_brat(b, &bn, &bd); SP_GC_ROOT(bn); SP_GC_ROOT(bd);
  sp_Bigint *num, *den;
  if (op == 0 || op == 1) {
    sp_Bigint *l = sp_bigint_mul(an, bd); SP_GC_ROOT(l);
    sp_Bigint *r = sp_bigint_mul(bn, ad); SP_GC_ROOT(r);
    num = op == 0 ? sp_bigint_add(l, r) : sp_bigint_sub(l, r);
    SP_GC_ROOT(num);
    den = sp_bigint_mul(ad, bd);
  } else if (op == 2) {
    num = sp_bigint_mul(an, bn); SP_GC_ROOT(num);
    den = sp_bigint_mul(ad, bd);
  } else {
    if (sp_bigint_sign(bn) == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    num = sp_bigint_mul(an, bd); SP_GC_ROOT(num);
    den = sp_bigint_mul(ad, bn);
  }
  return ov_mode == SP_OV_PROMOTE ? sp_box_brat_norm(num, den) : sp_box_brat(num, den);
}

/* Floored Integer#/ with runtime overflow mode (matches sp_idiv). */
static sp_RbVal sp_poly_idiv_m(sp_int a, sp_int b, int ov_mode) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  if (SP_UNLIKELY(b == -1 && a == INTPTR_MIN)) {
    if (ov_mode == SP_OV_WRAP) return sp_box_int(a);
    if (ov_mode == SP_OV_PROMOTE) return sp_box_bigint(sp_bigint_new_u64((uint64_t)((uintptr_t)0 - (uintptr_t)a)));
    sp_raise_cls("RangeError", "integer overflow in /");
  }
  sp_int q = a / b, r = a % b;
  if (r != 0 && (r ^ b) < 0) q--;
  return sp_box_int(q);
}

/* Small Rational + - * / with runtime overflow mode. */
static sp_RbVal sp_poly_rat_op_m(int op, sp_RbVal a, sp_RbVal b, int ov_mode) {
  if (ov_mode == SP_OV_PROMOTE) {
    sp_Rational r;
    if (sp_rational_op_ck(op, sp_poly_as_rational(a), sp_poly_as_rational(b), &r)) return sp_box_rational(r);
    return sp_poly_brat_op_m(op, a, b, ov_mode);
  }
  switch (op) {
    case 0: return sp_box_rational(sp_rational_add(sp_poly_as_rational(a), sp_poly_as_rational(b)));
    case 1: return sp_box_rational(sp_rational_sub(sp_poly_as_rational(a), sp_poly_as_rational(b)));
    case 2: return sp_box_rational(sp_rational_mul(sp_poly_as_rational(a), sp_poly_as_rational(b)));
    default: return sp_box_rational(sp_rational_div(sp_poly_as_rational(a), sp_poly_as_rational(b)));
  }
}

static sp_float sp_poly_flt_op(int op, sp_float x, sp_float y) {
  switch (op) {
    case 0: return x + y;
    case 1: return x - y;
    case 2: return x * y;
    default: return x / y;
  }
}

/* Shared BigRational / small Rational / Bignum dispatch for + (0), - (1), * (2), / (3). */
static int sp_poly_tower_num_op(int op, sp_RbVal a, sp_RbVal b, int ov_mode, sp_RbVal *out) {
  if (sp_poly_brat_pair(a, b)) {
    *out = (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)
      ? sp_box_float(sp_poly_flt_op(op, sp_poly_to_f(a), sp_poly_to_f(b)))
      : sp_poly_brat_op_m(op, a, b, ov_mode);
    return 1;
  }
  if (sp_poly_is_rational(a) || sp_poly_is_rational(b)) {
    *out = (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)
      ? sp_box_float(sp_poly_flt_op(op, sp_poly_to_f_with_rational(a), sp_poly_to_f_with_rational(b)))
      : sp_poly_rat_op_m(op, a, b, ov_mode);
    return 1;
  }
  if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) {
    if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) {
      *out = sp_box_float(sp_poly_flt_op(op, sp_poly_to_f(a), sp_poly_to_f(b)));
      return 1;
    }
    SP_GC_ROOT_RBVAL(b);
    sp_Bigint *ba = sp_poly_as_bigint(a); SP_GC_ROOT(ba);
    sp_Bigint *bb = sp_poly_as_bigint(b); SP_GC_ROOT(bb);
    sp_Bigint *r = op == 0 ? sp_bigint_add(ba, bb) : op == 1 ? sp_bigint_sub(ba, bb) :
                   op == 2 ? sp_bigint_mul(ba, bb) : sp_bigint_div(ba, bb);
    *out = sp_box_bigint(r);
    return 1;
  }
  return 0;
}

static sp_RbVal sp_poly_mul_repeat(sp_RbVal a, sp_int n) {
  if (sp_rbval_is_string(a))
    return sp_rbval_string_bytes(a) ? sp_box_str_new(sp_str_repeat(sp_rbval_string_bytes(a), n)) : a;
  return sp_box_poly_array(sp_poly_array_repeat(a, n));
}

/* ---- Arithmetic slow/cold tails (plain INT/FLT fast paths stay inline) --- */

sp_RbVal sp_poly_add_cold(sp_RbVal a, sp_RbVal b, int ov_mode) {
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && !sp_poly_is_array_kind(b.cls_id)) {
    SP_GC_ROOT_RBVAL(a);
    b = sp_poly_ary_operand_strict(b);
  }
  if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b)))
    return sp_poly_binop_bad("+", a, b);
  if (SP_UNLIKELY(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p)) {
    sp_Time tv = *(sp_Time *)a.v.p;
    if (b.tag == SP_TAG_INT) return sp_box_timev(sp_timev_add_i(tv, b.v.i));
    if (sp_poly_is_rational(b) && b.v.p)
      return sp_box_timev(sp_timev_add_rat(tv, ((sp_Rational *)b.v.p)->num, ((sp_Rational *)b.v.p)->den, 0));
    if (sp_poly_tower_p(b) && !(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX))
      return sp_box_timev(sp_timev_add_f(tv, sp_poly_to_d_with_rational(b)));
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME) sp_raise_cls("TypeError", "time + time?");
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(b)));
  }
  if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("+", a, b);
  if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_Complex ca = sp_poly_as_complex(a), cb = sp_poly_as_complex(b);
    return sp_box_complex(sp_complex_add(ca, cb));
  }
  sp_RbVal r;
  if (sp_poly_tower_num_op(0, a, b, ov_mode, &r)) return r;
  if (sp_rbval_is_string(a) && sp_rbval_is_string(b))
    return sp_box_str_new(sp_str_concat(sp_rbval_string_bytes(a), sp_rbval_string_bytes(b)));
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa);
    sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
    return sp_box_poly_array(sp_PolyArray_concat(pa, pb));
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_ENUMERATOR && a.v.p) return sp_enum_poly_plus(a, b);
  return sp_poly_binop_bad("+", a, b);
}

sp_RbVal sp_poly_sub_cold(sp_RbVal a, sp_RbVal b, int ov_mode) {
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && !sp_poly_is_array_kind(b.cls_id)) {
    SP_GC_ROOT_RBVAL(a);
    b = sp_poly_ary_operand_strict(b);
  }
  if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b)))
    return sp_poly_binop_bad("-", a, b);
  if (SP_UNLIKELY(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && a.v.p)) {
    sp_Time tv = *(sp_Time *)a.v.p;
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME && b.v.p)
      return sp_box_float(sp_timev_sub_t(tv, *(sp_Time *)b.v.p));
    if (b.tag == SP_TAG_INT) return sp_box_timev(sp_timev_sub_i(tv, b.v.i));
    if (sp_poly_is_rational(b) && b.v.p)
      return sp_box_timev(sp_timev_add_rat(tv, ((sp_Rational *)b.v.p)->num, ((sp_Rational *)b.v.p)->den, 1));
    if (sp_poly_tower_p(b) && !(b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX))
      return sp_box_timev(sp_timev_add_f(tv, -sp_poly_to_d_with_rational(b)));
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s into an exact number", sp_poly_class_name(b)));
  }
  if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("-", a, b);
  if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_Complex ca = sp_poly_as_complex(a), cb = sp_poly_as_complex(b);
    return sp_box_complex(sp_complex_sub(ca, cb));
  }
  sp_RbVal r;
  if (sp_poly_tower_num_op(1, a, b, ov_mode, &r)) return r;
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && b.tag == SP_TAG_OBJ && sp_poly_is_array_kind(b.cls_id)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_PolyArray *pa = sp_poly_to_poly_array(a); SP_GC_ROOT(pa);
    sp_PolyArray *pb = sp_poly_to_poly_array(b); SP_GC_ROOT(pb);
    return sp_box_poly_array(sp_PolyArray_difference(pa, pb));
  }
  return sp_poly_binop_bad("-", a, b);
}

sp_RbVal sp_poly_mul_cold(sp_RbVal a, sp_RbVal b, int ov_mode) {
  int a_rep = !sp_poly_is_user_obj(a) && (sp_rbval_is_string(a) || (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id)));
  if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    const char *js = !sp_poly_is_user_obj(a) && a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) ? sp_poly_check_str(b) : NULL;
    if (js) return sp_box_str_new(sp_poly_join(a, js));
    return a_rep ? sp_poly_mul_repeat(a, sp_poly_arg_int_chk(b)) : sp_poly_binop_bad("*", a, b);
  }
  /* a Bignum count of a String's or an Array's repeat is the count's conversion RangeError */
  if (SP_UNLIKELY(b.tag == SP_TAG_BIGINT) && a_rep) {
    SP_GC_ROOT_RBVAL(a);
    return sp_poly_mul_repeat(a, sp_poly_arg_int_chk(b));
  }
  if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("*", a, b);
  if ((a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) || (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) return sp_box_complex(sp_complex_mul_poly(sp_poly_as_complex(a), b));
    return sp_box_complex(sp_complex_lmul_poly(a, sp_poly_as_complex(b)));
  }
  sp_RbVal r;
  if (sp_poly_tower_num_op(2, a, b, ov_mode, &r)) return r;
  if (a.tag == SP_TAG_OBJ && sp_poly_is_array_kind(a.cls_id) && sp_rbval_is_string(b))
    return sp_box_str_new(sp_poly_join(a, sp_rbval_string_bytes(b) ? sp_rbval_string_bytes(b) : sp_str_empty));
  if (a_rep) {
    if (b.tag == SP_TAG_INT) return sp_poly_mul_repeat(a, b.v.i);
    SP_GC_ROOT_RBVAL(a);
    return sp_poly_mul_repeat(a, sp_poly_arg_int_chk(b));
  }
  return sp_poly_binop_bad("*", a, b);
}

sp_RbVal sp_poly_div_cold(sp_RbVal a, sp_RbVal b, int ov_mode) {
  if (SP_UNLIKELY(sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b))) return sp_poly_binop_bad("/", a, b);
  if (SP_UNLIKELY(!sp_poly_tower_p(a))) return sp_poly_binop_bad("/", a, b);
  if (SP_UNLIKELY(sp_poly_numeric_p(a) && (b.tag == SP_TAG_NIL || b.tag == SP_TAG_BOOL))) return sp_poly_binop_bad("/", a, b);
  if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("/", a, b);
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    return sp_box_complex(sp_complex_div_poly(sp_poly_as_complex(a), b));
  }
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    sp_Complex ca = sp_poly_as_complex(a), cb = sp_poly_as_complex(b);
    return sp_box_complex(sp_complex_div_c(ca, cb));
  }
  sp_RbVal r;
  if (sp_poly_tower_num_op(3, a, b, ov_mode, &r)) return r;
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT)
    return sp_box_float(sp_poly_to_f_with_rational(a) / sp_poly_to_f_with_rational(b));
  return sp_poly_idiv_m(sp_poly_to_i(a), sp_poly_to_i(b), ov_mode);
}

sp_RbVal sp_poly_mod_slow_m(sp_RbVal a, sp_RbVal b, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)) return sp_box_int(sp_imod(a.v.i, b.v.i));
  if (a.tag == SP_TAG_OBJ && a.v.p && (a.cls_id == SP_BUILTIN_RANGE || a.cls_id == SP_BUILTIN_FLOAT_RANGE))
    return sp_poly_range_pct(a, b);
  /* a Range of objects (Dates) steps by its begin's own `+ n`, as its step(n) does */
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_OBJ_RANGE)
    return sp_orange_send_m((sp_ObjRange *)a.v.p, "%", 1, b, add);
  if (a.tag == SP_TAG_OBJ && a.v.p && a.cls_id == SP_BUILTIN_STR_RANGE) return sp_poly_srange_pct(a, b);
  if (a.tag == SP_TAG_FLT && b.tag == SP_TAG_FLT) return sp_box_float(sp_fmod(a.v.f, b.v.f));
  if (sp_rbval_is_string(a)) return sp_poly_str_mod(a, b);
  /* a receiver with no % of its own (nil, an Array) is NoMethodError ahead of the Float arm */
  if (!sp_poly_is_user_obj(a) && !sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a))
    sp_raise_poly_nomethod("%", a);
  sp_poly_complex_divisor(a, b, "%");
  /* user-object arm before float arm: coerce rather than converting user object to 0.0 */
  if (sp_poly_is_user_obj(a) || sp_poly_is_user_obj(b)) return sp_poly_binop_bad("%", a, b);
  if (SP_UNLIKELY(sp_poly_numeric_p(a) && (b.tag == SP_TAG_NIL || b.tag == SP_TAG_BOOL))) return sp_poly_binop_bad("%", a, b);
  if (SP_UNLIKELY(sp_poly_tower_mismatch(a, b))) return sp_poly_binop_bad("%", a, b);
  /* a Rational by a Float is Numeric#% (sp_rat_fmod_f) */
  if (b.tag == SP_TAG_FLT && (sp_poly_is_rational(a) || sp_poly_is_brat(a)))
    return sp_box_float(sp_rat_fmod_f(sp_poly_to_f_with_rational(a), b.v.f));
  if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) return sp_box_float(sp_fmod(sp_poly_to_f(a), sp_poly_to_f(b)));
  /* two exact numbers with a Rational: sp_rat_mod_v */
  if ((sp_poly_is_rat_kind(a) || sp_poly_is_rat_kind(b)) && sp_poly_is_exact_num(a) && sp_poly_is_exact_num(b))
    return sp_rat_mod_v(a, b, 0, NULL);
  if (sp_poly_is_rational(a) || sp_poly_is_rational(b))
    return sp_box_rational(sp_rational_mod(sp_poly_as_rational(a), sp_poly_as_rational(b)));
  if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) {
    SP_GC_ROOT_RBVAL(b);
    sp_Bigint *ba = sp_poly_as_bigint(a); SP_GC_ROOT(ba);
    sp_Bigint *bb = sp_poly_as_bigint(b); SP_GC_ROOT(bb);
    return sp_box_bigint(sp_bigint_mod(ba, bb));
  }
  if (!sp_poly_numeric_p(a) && !sp_poly_is_rational(a) && !sp_poly_is_brat(a)) sp_raise_poly_nomethod("%", a);
  return sp_box_int(sp_imod(sp_poly_to_i(a), sp_poly_to_i(b)));
}

/* ---- Shift and symbol-named binary operators ----------------------------- */

/* Proc/Method composition for << (rev=0: a(b(x))) and >> (rev=1: b(a(x))). */
static int sp_poly_try_compose(sp_RbVal a, sp_RbVal b, int rev, sp_RbVal *out) {
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_PROC) {
    if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_PROC) {
      *out = sp_box_proc(rev ? sp_proc_compose_v(b.v.p, a.v.p) : sp_proc_compose_v(a.v.p, b.v.p));
      return 1;
    }
    if (!sp_poly_is_user_obj(b)) {
      SP_GC_ROOT_RBVAL(a);
      void *bp = sp_poly_to_proc_v(b);
      *out = sp_box_proc(rev ? sp_proc_compose_v(bp, a.v.p) : sp_proc_compose_v(a.v.p, bp));
      return 1;
    }
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_METHOD && a.v.p && !((sp_BoundMethod *)a.v.p)->unbound &&
      !sp_poly_is_user_obj(b)) {
    SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
    void *ap = sp_poly_to_proc_v(a); SP_GC_ROOT(ap);
    void *bp = sp_poly_to_proc_v(b);
    *out = sp_box_proc(rev ? sp_proc_compose_v(bp, ap) : sp_proc_compose_v(ap, bp));
    return 1;
  }
  return 0;
}

sp_RbVal sp_poly_shl_m(sp_RbVal a, sp_RbVal b, int ov_mode) {
  b = sp_arr_res(b);
  sp_RbVal composed;
  if (sp_poly_try_compose(a, b, 0, &composed)) return composed;
  /* a user class's own #<< comes before every builtin reading (#3502) */
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad("<<", a, b);
  /* a generator's yielder captured by a proc */
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_YIELDER) return sp_yielder_push(a, b);
  if (a.tag == SP_TAG_OBJ) {
    if (a.v.p && sp_poly_is_array_kind(a.cls_id) && sp_poly_frozen(a)) sp_raise_frozen_array_v(a);
    a = sp_arr_store_recv(a, b);
    if (a.cls_id == SP_BUILTIN_INT_ARRAY) {
      sp_IntArray_push_o((sp_IntArray *)a.v.p, sp_poly_elem_i(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_POLY_ARRAY) {
      sp_PolyArray_push((sp_PolyArray *)a.v.p, b);
      return a;
    }
    if (a.cls_id == SP_BUILTIN_PTR_ARRAY) {
      sp_PtrArray *pa = (sp_PtrArray *)a.v.p;
      sp_PtrArray_push(pa, sp_PtrArray_elem_unbox(pa, b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_FLT_ARRAY) {
      sp_FloatArray_push_o((sp_FloatArray *)a.v.p, sp_poly_elem_f(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_STR_ARRAY) {
      sp_strelem _es = sp_poly_elem_e(b);
      sp_StrArray_push_e((sp_StrArray *)a.v.p, _es);
      return a;
    }
    if (a.cls_id == SP_BUILTIN_STRBUF && a.v.p) return sp_poly_str_shl(a, b);
    if (a.cls_id == SP_BUILTIN_IO && a.v.p && !sp_poly_io_is_stat(a)) {
      SP_GC_ROOT_RBVAL(a);
      if (sp_rbval_is_string(b)) sp_File_write_bin((sp_File *)a.v.p, sp_rbval_string_bytes(b));
      else sp_File_write((sp_File *)a.v.p, sp_poly_to_s(b));
      return a;
    }
    if (a.cls_id == SP_BUILTIN_QUEUE && a.v.p) {
      sp_Queue_push((sp_queue *)a.v.p, b);
      return a;
    }
    if (a.cls_id >= 0) return sp_poly_binop_bad("<<", a, b);
  }
  if (a.tag != SP_TAG_INT && a.tag != SP_TAG_BIGINT) return sp_poly_binop_bad("<<", a, b);
  if (a.tag == SP_TAG_BIGINT) {
    SP_GC_ROOT_RBVAL(a);
    sp_int shift = sp_poly_bit_operand(b, 1);
    return sp_box_bigint(sp_bigint_shl((sp_Bigint *)a.v.p, shift));
  }
  return sp_poly_int_shl_m(sp_poly_to_i(a), sp_poly_bit_operand(b, 1), ov_mode);
}

sp_RbVal sp_poly_shr_slow_m(sp_RbVal a, sp_RbVal b, int ov_mode) {
  sp_RbVal composed;
  if (sp_poly_try_compose(a, b, 1, &composed)) return composed;
  if (b.tag == SP_TAG_BIGINT && (a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT) &&
      sp_bigint_sign((sp_Bigint *)b.v.p) > 0)
    return sp_box_int(sp_poly_negative_p(a) ? -1 : 0);
  if (a.tag == SP_TAG_BIGINT) {
    SP_GC_ROOT_RBVAL(a);
    int64_t shift = (int64_t)sp_poly_bit_operand(b, 1);
    return sp_box_bigint(sp_bigint_shr((sp_Bigint *)a.v.p, shift));
  }
  if (sp_poly_is_user_obj(a)) return sp_poly_binop_bad(">>", a, b);
  if (a.tag != SP_TAG_INT) return sp_poly_binop_bad(">>", a, b);
  sp_int v = sp_poly_to_i(a), s = sp_poly_bit_operand(b, 1);
  if (s < 0) return sp_poly_shl_m(a, sp_box_int(s == INTPTR_MIN ? INTPTR_MAX : -s), ov_mode);
  return sp_box_int(s >= (sp_int)(sizeof(sp_int) * 8) ? (v < 0 ? -1 : 0) : v >> s);
}

sp_RbVal sp_poly_binop_sym_m(sp_RbVal a, sp_sym op, sp_RbVal b, const sp_PolyModeOps *ops) {
  const char *s = sp_sym_name_fn ? sp_sym_name_fn(op) : sp_str_empty;
  if (s && memchr(s, 0, sp_str_byte_len(s)))
    return sp_raise_nomethod(sp_reduce_missing_op_msg(op, a, b));
  if (s && s[0] && !s[1]) {
    switch (s[0]) {
      case '+': return ops->add(a, b);
      case '-': return ops->sub(a, b);
      case '*': return ops->mul(a, b);
      case '/': return ops->div(a, b);
      case '%': return ops->mod(a, b);
      case '&': return sp_poly_band(a, b);
      case '|': return sp_poly_bor(a, b);
      case '^': return sp_poly_bxor(a, b);
      default: break;
    }
  }
  if (s && strcmp(s, "**") == 0) return sp_poly_pow_m(a, b, ops->ov_mode);
  if (s && strcmp(s, "<<") == 0) return sp_poly_shl_m(a, b, ops->ov_mode);
  if (s && strcmp(s, ">>") == 0) {
    if (SP_LIKELY(a.tag == SP_TAG_INT && b.tag == SP_TAG_INT) && b.v.i >= 0) {
      sp_int n = b.v.i;
      return sp_box_int(n >= (sp_int)(sizeof(sp_int) * 8) ? (a.v.i < 0 ? -1 : 0) : a.v.i >> n);
    }
    return sp_poly_shr_slow_m(a, b, ops->ov_mode);
  }
  return sp_poly_binop_bad(s ? s : "", a, b);
}

/* ---- Comparison, equality, and relational slow paths --------------------- */

sp_RbVal sp_poly_eq_value_slow(sp_RbVal a, sp_RbVal b, int ne) {
  /* (a primitive's reopened == asks the hook under the id of its class: SP_PRIM_CID_*) */
  if (a.tag != SP_TAG_OBJ) {
    int pc = a.tag == SP_TAG_INT ? SP_PRIM_CID_INT : a.tag == SP_TAG_FLT ? SP_PRIM_CID_FLT : a.tag == SP_TAG_SYM ? SP_PRIM_CID_SYM :
             a.tag == SP_TAG_NIL ? SP_PRIM_CID_NIL : a.tag == SP_TAG_BOOL ? (a.v.b ? SP_PRIM_CID_TRUE : SP_PRIM_CID_FALSE) : 0;
    if (pc) {
      sp_RbVal pa = a; pa.cls_id = pc;
      sp_bool h = FALSE;
      sp_RbVal r = sp_user_binop_hook("==", pa, b, &h);
      if (h) return ne ? sp_box_bool(!sp_poly_truthy(r)) : r;
    }
  }
  /* (a Time or Array subclass's object asks its class: sp_poly_bsub_obj) */
  sp_RbVal ua = a.tag == SP_TAG_OBJ && a.cls_id < 0 ? sp_poly_bsub_obj(a) : a;
  /* (a Rational or a Complex asks too: a reopening's == of either is Object's, behind its is_a? arm) */
  if (ua.tag == SP_TAG_OBJ && (ua.cls_id >= 0 || ua.cls_id == SP_BUILTIN_MATCHDATA || ua.cls_id == SP_BUILTIN_STRBUF ||
                               ua.cls_id == SP_BUILTIN_RATIONAL || ua.cls_id == SP_BUILTIN_COMPLEX ||
                               ua.cls_id == SP_BUILTIN_EXCEPTION)) {
    sp_bool h = FALSE;
    if (ne && (ua.cls_id >= 0 || ua.cls_id == SP_BUILTIN_EXCEPTION)) {
      sp_RbVal r = sp_user_binop_hook("!=", ua, b, &h);
      if (h) return r;
    }
    sp_RbVal r = sp_user_binop_hook("==", ua, b, &h);
    if (h) return ne ? sp_box_bool(!sp_poly_truthy(r)) : r;
  }
  if (SP_UNLIKELY(sp_num_nil_eq) && b.tag == SP_TAG_NIL && sp_poly_tower_p(a)) {
    sp_RbVal pn = b; pn.cls_id = SP_PRIM_CID_NIL;
    sp_bool h = FALSE;
    sp_RbVal r = sp_user_binop_hook("==", pn, a, &h);
    if (h) return sp_box_bool(sp_poly_truthy(r) != (ne != 0));
  }
  return sp_box_bool(sp_poly_eq(a, b) != (ne != 0));
}

sp_bool sp_poly_hash_rel(sp_RbVal a, sp_RbVal b, int rel) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (sp_poly_is_user_obj(b) && b.v.p) b = sp_kw_splat_conv(b, 0);
  if (!(b.tag == SP_TAG_OBJ && b.v.p && sp_poly_is_hash_kind(b.cls_id)))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Hash", b.tag == SP_TAG_NIL ? "nil" : sp_poly_class_name(b)));
  return rel < 2 ? sp_poly_hash_subset(a, b, rel == 0) : sp_poly_hash_subset(b, a, rel == 2);
}

sp_int sp_poly_cmp_slow(sp_RbVal a, sp_RbVal b, sp_bool *comparable) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  if (a.tag == SP_TAG_CLASS && b.tag == SP_TAG_CLASS && sp_class_cmp_fn) {
    sp_RbVal _c = sp_class_cmp_fn(a, b);
    *comparable = _c.tag == SP_TAG_INT;
    return *comparable ? _c.v.i : 0;
  }
  if (SP_UNLIKELY(sp_bsub_cls_fn != NULL) && a.tag == SP_TAG_OBJ && a.cls_id < 0) {
    sp_int _sr;
    if (sp_poly_bsub_cmp(a, b, &_sr, comparable)) return _sr;
  }
  if (SP_UNLIKELY(sp_builtin_cmp_fn != NULL) && a.tag == SP_TAG_OBJ &&
      (sp_poly_is_hash_kind(a.cls_id) || sp_poly_is_array_kind(a.cls_id) || a.cls_id == SP_BUILTIN_TIME) &&
      !sp_poly_recur_seen_val(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b)) {
    int _hm = sp_poly_recur_push_val(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b);
    sp_int _hc = 0; sp_bool _hok = FALSE;
    int _hh = sp_builtin_cmp_fn(a, b, &_hc, &_hok);
    sp_poly_recur_pop(_hm);
    if (_hh) { *comparable = _hok; return _hok ? _hc : 0; }
  }
  if (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_TIME || a.cls_id == SP_BUILTIN_RANGE) && sp_obj_cmp_hook &&
      !sp_poly_recur_seen(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(a.cls_id), sp_bhook_op_key("<=>"))) {
    int _bm = sp_poly_recur_push(SP_POLY_RECUR_BHOOK, sp_bhook_cls_key(a.cls_id), sp_bhook_op_key("<=>"));
    sp_bool _bok = FALSE;
    sp_int _br = sp_obj_cmp_hook(a, b, &_bok);
    sp_poly_recur_pop(_bm);
    if (_bok) { *comparable = TRUE; return _br; }
  }
  if (a.tag == SP_TAG_OBJ && (a.cls_id >= 0 || a.cls_id == SP_BUILTIN_MATCHDATA) && sp_obj_cmp_hook)
    return sp_obj_cmp_hook(a, b, comparable);
  if (SP_UNLIKELY(sp_poly_complex_cmp_p(a, b))) {   /* (a max or a sort, whose order is that of <=>) */
    sp_oint _cc = sp_poly_spaceship(a, b);
    *comparable = !_cc.nil;
    return _cc.nil ? 0 : _cc.v;
  }
  if (SP_UNLIKELY(sp_poly_is_user_obj(b)) && sp_poly_tower_p(a) && !(a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_COMPLEX)) {
    sp_float _f;
    if (sp_poly_numeric_obj_f(b, &_f)) return sp_poly_cmp(a, sp_box_float(_f), comparable);
  }
  if (sp_poly_is_brat(a) || sp_poly_is_brat(b) || sp_poly_is_rational(a) || sp_poly_is_rational(b)) {
    if (sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) { *comparable = FALSE; return 0; }
    if (a.tag == SP_TAG_FLT || b.tag == SP_TAG_FLT) {
      sp_float _af = sp_poly_to_f(a), _bf = sp_poly_to_f(b);
      return sp_cmp_float3(_af, _bf, comparable);
    }
    int _oka = sp_poly_is_brat(a) || sp_poly_is_rational(a) || a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT;
    int _okb = sp_poly_is_brat(b) || sp_poly_is_rational(b) || b.tag == SP_TAG_INT || b.tag == SP_TAG_BIGINT;
    if (_oka && _okb) { *comparable = TRUE; return sp_brat_cmp_poly(a, b); }
    *comparable = FALSE; return 0;
  }
  if (a.tag == SP_TAG_OBJ && b.tag == SP_TAG_OBJ && SP_IS_BUILTIN_ARRAY(a.cls_id) && SP_IS_BUILTIN_ARRAY(b.cls_id))
    return sp_poly_arr_cmp(a, b, comparable);
  if (a.tag == SP_TAG_BIGINT || b.tag == SP_TAG_BIGINT) {
    if (sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) { *comparable = FALSE; return 0; }
    if ((a.tag == SP_TAG_BIGINT && b.tag == SP_TAG_FLT) || (b.tag == SP_TAG_BIGINT && a.tag == SP_TAG_FLT)) {
      int _c = a.tag == SP_TAG_BIGINT ? sp_bigint_cmp_f((sp_Bigint *)a.v.p, b.v.f) : sp_bigint_cmp_f((sp_Bigint *)b.v.p, a.v.f);
      *comparable = _c != 2;
      if (_c == 2) return 0;
      return a.tag == SP_TAG_BIGINT ? _c : -_c;
    }
    if (!sp_poly_tower_p(a) || !sp_poly_tower_p(b)) { *comparable = FALSE; return 0; }
    sp_Bigint *ba = sp_poly_as_bigint(a); SP_GC_ROOT(ba);
    sp_Bigint *bb = sp_poly_as_bigint(b); SP_GC_ROOT(bb);
    if (ba && bb) { *comparable = TRUE; return sp_bigint_cmp(ba, bb); }
    if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) {
      sp_float af = sp_poly_to_f(a), bf = sp_poly_to_f(b);
      return sp_cmp_float3(af, bf, comparable);
    }
    *comparable = FALSE; return 0;
  }
  if (sp_poly_numeric_p(a) && sp_poly_numeric_p(b)) {
    sp_float af = sp_poly_to_f(a), bf = sp_poly_to_f(b);
    return sp_cmp_float3(af, bf, comparable);
  }
  if (sp_rbval_is_string(a) && sp_rbval_is_string(b)) {
    if (sp_rbval_string_bytes(a) == NULL || sp_rbval_string_bytes(b) == NULL) {
      *comparable = (sp_rbval_string_bytes(a) == sp_rbval_string_bytes(b));
      return 0;
    }
    *comparable = TRUE;
    return sp_str_cmp_bytes(sp_rbval_string_bytes(a), sp_rbval_string_bytes(b));
  }
  {
    sp_int _sc;
    if (sp_poly_cmp_to_str(a, b, &_sc)) { *comparable = TRUE; return _sc; }
  }
  if (a.tag == SP_TAG_SYM && b.tag == SP_TAG_SYM) {
    *comparable = TRUE;
    if (sp_sym_name_fn) {
      const char *_na = sp_sym_name_fn((sp_sym)a.v.i), *_nb = sp_sym_name_fn((sp_sym)b.v.i);
      int _r = strcmp(_na, _nb);
      if (_r == 0) _r = sp_str_cmp_bytes(_na, _nb);
      return (_r > 0) - (_r < 0);
    }
    return (a.v.i > b.v.i) - (a.v.i < b.v.i);
  }
  if (a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_TIME && b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_TIME && a.v.p && b.v.p) {
    if (SP_UNLIKELY(sp_time_cmp_check_fn != NULL)) sp_time_cmp_check_fn(a, b);
    *comparable = TRUE;
    return sp_timev_cmp(*(sp_Time *)a.v.p, *(sp_Time *)b.v.p);
  }
  if (a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_IO || a.cls_id == SP_BUILTIN_DIR)) {
    sp_RbVal _r = a.cls_id == SP_BUILTIN_IO ? sp_io_cmp((sp_File *)a.v.p, b) : sp_Dir_cmp((sp_Dir *)a.v.p, b);
    *comparable = _r.tag == SP_TAG_INT;
    return *comparable ? _r.v.i : 0;
  }
  if (a.tag == SP_TAG_OBJ && sp_obj_cmp_hook &&
      !((sp_poly_is_hash_kind(a.cls_id) || sp_poly_is_array_kind(a.cls_id)) &&
        sp_poly_recur_seen_val(SP_POLY_RECUR_BCMP_PAIR, a.v.p, b)))
    return sp_obj_cmp_hook(a, b, comparable);
  *comparable = FALSE;
  return 0;
}

int sp_poly_user_cmp_slow(const char *op, sp_RbVal a, sp_RbVal b, sp_RbVal *out) {
  if (!(a.tag == SP_TAG_OBJ && (a.cls_id == SP_BUILTIN_MATCHDATA || a.cls_id == SP_BUILTIN_RATIONAL || a.cls_id == SP_BUILTIN_COMPLEX ||
                                a.cls_id == SP_BUILTIN_REGEX || a.cls_id == SP_BUILTIN_EXCEPTION)) && !sp_poly_is_user_obj(a) &&
      !sp_poly_is_user_obj(a = sp_poly_bsub_obj(a)) && !sp_poly_kernel_op_recv(a, op)) return 0;
  sp_bool h = FALSE;
  sp_RbVal r = sp_user_binop_hook(op, a, b, &h);
  if (!h) return 0;
  *out = r;
  return 1;
}

SP_COLD sp_oint sp_poly_spaceship_infinite(sp_RbVal a, sp_RbVal b, sp_bool *asked) {
  *asked = FALSE;
  if (!sp_obj_infinite_hook) return sp_oint_nil();
  sp_bool ok = FALSE;
  sp_RbVal r = sp_obj_infinite_hook(b, &ok);
  if (!ok) return sp_oint_nil();
  *asked = TRUE;
  int pos = a.v.f > 0.0;
  if (!sp_poly_truthy(r)) return sp_oint_of(pos ? 1 : -1);
  sp_int s;
  if (r.tag == SP_TAG_INT || r.tag == SP_TAG_BIGINT || r.tag == SP_TAG_FLT ||
      sp_poly_is_rational(r) || sp_poly_is_brat(r)) {
    sp_oint j = sp_spaceship_answer(r);
    s = j.nil ? 0 : j.v;
  }
  else {
    SP_GC_ROOT_RBVAL(r);
    if (sp_poly_gt(r, sp_box_int(0))) s = 1;
    else if (sp_poly_lt(r, sp_box_int(0))) s = -1;
    else s = 0;
  }
  return sp_oint_of(pos ? (s > 0 ? 0 : 1) : (s < 0 ? 0 : -1));
}

int sp_poly_lacks_cmp(sp_RbVal v) {
  if (sp_cmp_builtin_open) return 0;
  if (v.tag == SP_TAG_BOOL) return 1;
  if (v.tag != SP_TAG_OBJ || v.cls_id >= 0) return 0;
  switch (v.cls_id) {
    case SP_BUILTIN_PROC: case SP_BUILTIN_RANGE: case SP_BUILTIN_FLOAT_RANGE:
    case SP_BUILTIN_STR_RANGE: case SP_BUILTIN_TIME_RANGE: case SP_BUILTIN_OBJ_RANGE:
    case SP_BUILTIN_OBJECT: case SP_BUILTIN_METHOD:
    case SP_BUILTIN_REGEX: case SP_BUILTIN_MATCHDATA: case SP_BUILTIN_COMPLEX:
      return 1;
    case SP_BUILTIN_EXCEPTION:
      for (int i = 0; sp_cmp_exc_open && sp_cmp_exc_open[i]; i++)
        if (sp_exc_is_a((volatile sp_Exception *)v.v.p, sp_cmp_exc_open[i])) return 0;
      return 1;
    default: break;
  }
  if (sp_poly_is_array_kind(v.cls_id)) return !(sp_bsub_cls_fn && sp_bsub_cls_fn(v) >= 0);
  return 0;
}

/* Module#< / <= / > / >= on a boxed class. */
static int sp_poly_class_ord(sp_RbVal a, sp_RbVal b, sp_int *r) {
  if (a.tag != SP_TAG_CLASS || !sp_class_cmp_fn) return 0;
  if (b.tag != SP_TAG_CLASS) sp_raise_cls("TypeError", "compared with non class/module");
  sp_RbVal c = sp_class_cmp_fn(a, b);
  if (c.tag != SP_TAG_INT) return -1;
  *r = c.v.i;
  return 1;
}

static sp_bool sp_poly_rel_match(sp_int cmp, int rel) {
  switch (rel) {
    case 0: return cmp < 0;
    case 1: return cmp <= 0;
    case 2: return cmp > 0;
    default: return cmp >= 0;
  }
}

/* Shared slow path for < (0), <= (1), > (2), >= (3). */
static sp_RbVal sp_poly_rel_slow(sp_RbVal a, sp_RbVal b, int rel, const char *op) {
  SP_GC_ROOT_RBVAL(a); SP_GC_ROOT_RBVAL(b);
  sp_int cr = 0;
  int ck = sp_poly_class_ord(a, b, &cr);
  if (ck) return sp_box_bool(ck > 0 && sp_poly_rel_match(cr, rel));
  if (a.tag == SP_TAG_INT && b.tag == SP_TAG_INT)
    return sp_box_bool(sp_poly_rel_match((a.v.i > b.v.i) - (a.v.i < b.v.i), rel));
  if (a.tag == SP_TAG_OBJ && a.v.p && sp_poly_is_hash_kind(a.cls_id))
    return sp_box_bool(sp_poly_hash_rel(a, b, rel));
  sp_RbVal value;
  if (sp_poly_user_cmp(op, a, b, &value)) return value;
  SP_POLY_NIL_RECV(op);
  sp_poly_recv_ck(a, op);
  if (sp_poly_coerce_binop(op, a, b, &value)) return value;
  /* an Integer or a Float beside a Complex is coerced to one, which has no such operator but the program's */
  if (b.tag == SP_TAG_OBJ && b.cls_id == SP_BUILTIN_COMPLEX && (a.tag == SP_TAG_INT || a.tag == SP_TAG_BIGINT || a.tag == SP_TAG_FLT)) {
    if (a.tag == SP_TAG_BIGINT) sp_poly_recv_ck(b, op);   /* (a Complex holds no Bignum part) */
    return sp_poly_rel_slow(sp_box_complex(sp_poly_as_complex(a)), b, rel, op);
  }
  /* (a Rational has the operators of Comparable, which raise where its <=> is nil) */
  if ((sp_poly_num_is_nan(a) || sp_poly_num_is_nan(b)) && sp_poly_tower_p(a) && sp_poly_tower_p(b) &&
      !sp_poly_is_rational(a) && !sp_poly_is_brat(a)) return sp_box_bool(FALSE);
  sp_bool comparable;
  sp_int cmp = sp_poly_cmp(a, b, &comparable);
  if (!comparable) cmp = sp_poly_cmp_other(a, b);
  return sp_box_bool(sp_poly_rel_match(cmp, rel));
}

sp_float sp_rational_cmp_flt_opnd(sp_float f) {
  if (SP_UNLIKELY(f != f)) sp_raise_cls("ArgumentError", "comparison of Rational with NaN failed");
  return f;
}

sp_RbVal sp_poly_relop_v(const char *op, sp_RbVal a, sp_RbVal b) {
  int rel = (op[0] == '>' ? 2 : 0) + (op[1] == '=');
  return sp_poly_rel_slow(a, b, rel, op);
}

sp_bool sp_poly_lt_slow(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_rel_slow(a, b, 0, "<")); }
sp_bool sp_poly_le_slow(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_rel_slow(a, b, 1, "<=")); }
sp_bool sp_poly_gt_slow(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_rel_slow(a, b, 2, ">")); }
sp_bool sp_poly_ge_slow(sp_RbVal a, sp_RbVal b) { return sp_poly_truthy(sp_poly_rel_slow(a, b, 3, ">=")); }

/* ---- Standalone cold dispatch helpers ------------------------------------ */

sp_RbVal sp_range_num_end(sp_RbVal v) {
  if (SP_UNLIKELY(sp_rbval_is_string(v) || v.tag == SP_TAG_SYM || v.tag == SP_TAG_BOOL))
    sp_raise_cls("ArgumentError", "bad value for range");
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.v.p && (v.cls_id >= 0 || v.cls_id == SP_BUILTIN_OBJECT))) {
    sp_bool ok = TRUE;
    sp_poly_cmp(v, sp_box_int(0), &ok);
    if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
    sp_raise_cls("NotImplementedError", "a Range with a program object bound decided at run time is not supported by spinel");
  }
  if (SP_UNLIKELY(v.tag == SP_TAG_OBJ && v.v.p && !sp_poly_tower_p(v))) {
    sp_bool ok = TRUE;
    sp_poly_cmp(v, sp_box_int(0), &ok);
    if (!ok) sp_raise_cls("ArgumentError", "bad value for range");
    sp_raise_cls("NotImplementedError", "a Range with a builtin object bound decided at run time is not supported by spinel");
  }
  return v;
}

sp_RbVal sp_poly_set_sym(sp_RbVal v, sp_sym key, sp_RbVal val) {
  v = sp_arr_res(v);
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(val);
  if (sp_poly_is_warning(v)) { sp_warning_aset(sp_warning_sym_name(key), sp_poly_truthy(val)); return val; }
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_THREAD)
    return sp_Thread_tls_set((sp_thread *)v.v.p, key, val);
  sp_poly_coll_chk(v, "[]=");
  if (v.tag == SP_TAG_SYM) sp_raise_poly_nomethod("[]=", v);
  if (v.tag != SP_TAG_OBJ) return val;
  sp_poly_hash_check_mutable(v);
  if (sp_poly_is_array_kind(v.cls_id) && sp_poly_frozen(v)) sp_raise_frozen_array_v(v);
  if (sp_poly_is_array_kind(v.cls_id) || sp_rbval_is_string(v))
    sp_raise_cls("TypeError", SPL("no implicit conversion of Symbol into Integer"));
  switch (v.cls_id) {
    case SP_BUILTIN_SYM_POLY_HASH:  sp_SymPolyHash_set((sp_SymPolyHash*)v.v.p, key, val); break;
    case SP_BUILTIN_POLY_POLY_HASH: sp_PolyPolyHash_set((sp_PolyPolyHash*)v.v.p, sp_box_sym(key), val); break;
    case SP_BUILTIN_STR_POLY_HASH: case SP_BUILTIN_STR_STR_HASH: case SP_BUILTIN_STR_INT_HASH:
    case SP_BUILTIN_INT_INT_HASH: case SP_BUILTIN_INT_STR_HASH:
      sp_poly_set_poly(v, sp_box_sym(key), val); break;
    case SP_BUILTIN_OPENSTRUCT:     sp_OpenStruct_set((sp_OpenStruct*)v.v.p, key, val); break;
    default:
      if (sp_poly_is_user_obj(v) && sp_user_aset_hook) { sp_bool h = FALSE; sp_user_aset_hook(v, sp_box_sym(key), val, &h); if (h) break; }
      sp_poly_aset_none_chk(v);
      break;
  }
  return val;
}

sp_RbVal sp_poly_mutex_sleep(sp_RbVal v, sp_bool has_t, sp_RbVal t) {
  SP_GC_ROOT_RBVAL(v); SP_GC_ROOT_RBVAL(t);
  if (!(v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MUTEX && v.v.p) || ((sp_mutex *)v.v.p)->reentrant)
    sp_raise_cls("NoMethodError", sp_stage_recv_msg(sp_sprintf("private method 'sleep' called for %s", sp_nomethod_recv_desc(v)), v));
  sp_mutex *m = (sp_mutex *)v.v.p;
  int timed = has_t && t.tag != SP_TAG_NIL;
  double s = timed ? sp_poly_time_interval(t) : 0.0;
  if (timed && isinf(s) && s > 0) sp_raise_cls("RangeError", "Inf out of Time range");
#ifdef SP_THREADS
  return sp_Mutex_sleep(m, timed, s);
#else
  if (timed && s != s) sp_raise_cls("RangeError", "NaN out of Time range");
  if (timed && s < 0.0) sp_raise_cls("ArgumentError", "time interval must not be negative");
  sp_Mutex_unlock(m);
  if (timed) sp_sleep(s); else sp_sleep_forever();
  sp_Mutex_lock(m);
  return sp_box_nil();
#endif
}

int sp_orange_step_init_m(const sp_ObjRange *r, sp_RbVal n, int blk, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  SP_GC_ROOT(r); SP_GC_ROOT_RBVAL(n);
  if (r->first.tag == SP_TAG_NIL)
    sp_raise_cls("ArgumentError", blk ? "#step iteration for beginless ranges is meaningless"
                                      : "#step for non-numeric beginless ranges is meaningless");
  if (r->last.tag == SP_TAG_NIL) return 2;
  int dir = sp_orange_step_cmp(r->first, r->last);
  if (dir == 2) return 0;
  if (dir == 0) return r->excl ? 0 : 3;
  if (sp_orange_step_cmp(r->first, add(r->first, n)) != dir) return 0;
  return -dir;
}

int sp_orange_step_next_m(const sp_ObjRange *r, sp_RbVal *v, sp_RbVal n, int st, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  SP_GC_ROOT(r);
  if (st == 3) return 0;
  *v = add(*v, n);
  if (st == 2) return 2;
  int c = sp_orange_step_cmp(*v, r->last);
  if (c == -st) return st;
  return c == 0 && !r->excl ? 3 : 0;
}

sp_RbVal sp_orange_send_m(sp_ObjRange *r, const char *n, int argc, sp_RbVal a0, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  SP_GC_ROOT(r);
  if (argc == 0) {
    if (!strcmp(n, "begin")) return r->first;
    if (!strcmp(n, "first")) return sp_orange_first(r);
    if (!strcmp(n, "end")) return r->last;
    if (!strcmp(n, "last")) return sp_orange_last(r);
    if (!strcmp(n, "min")) return sp_orange_min(r);
    if (!strcmp(n, "max")) return sp_orange_max(r);
    if (!strcmp(n, "minmax")) {
      sp_PolyArray *mm = sp_PolyArray_new(); SP_GC_ROOT(mm);
      sp_PolyArray_push(mm, sp_orange_min(r));
      sp_PolyArray_push(mm, sp_orange_max(r));
      return sp_box_poly_array(mm);
    }
    if (!strcmp(n, "to_a") || !strcmp(n, "entries")) return sp_box_poly_array(SP_ORANGE_WALK(r));
    if (!strcmp(n, "count")) return r->last.tag == SP_TAG_NIL || r->first.tag == SP_TAG_NIL ? sp_box_float(HUGE_VAL) : sp_box_int(SP_ORANGE_WALK(r)->len);
    if (!strcmp(n, "exclude_end?")) return sp_box_bool(r->excl != 0);
    if (!strcmp(n, "to_s")) return sp_box_str_new(sp_orange_to_s(r));
    if (!strcmp(n, "inspect")) return sp_box_str_new(sp_orange_inspect(r));
    if (!strcmp(n, "hash")) return sp_box_int(sp_orange_hash(r));
    if (!strcmp(n, "frozen?")) return sp_box_bool(!r->unfrozen || sp_gc_is_frozen((void *)r));
  }
  if (argc == 1) {
    if (!strcmp(n, "cover?")) return sp_box_bool(sp_orange_cover(r, a0));
    if (!strcmp(n, "include?") || !strcmp(n, "member?")) return sp_box_bool(sp_orange_include(r, a0));
    if (!strcmp(n, "==="))
      return sp_box_bool(!(a0.tag == SP_TAG_OBJ && a0.cls_id == SP_BUILTIN_OBJ_RANGE) && sp_orange_cover(r, a0));
    if (!strcmp(n, "==") || !strcmp(n, "eql?"))
      return sp_box_bool(a0.tag == SP_TAG_OBJ && a0.cls_id == SP_BUILTIN_OBJ_RANGE &&
                         (n[0] == 'e' ? sp_orange_eql : sp_orange_eq)(r, (sp_ObjRange *)a0.v.p));
    if (!strcmp(n, "overlap?")) return sp_box_bool(sp_orange_overlap_v(sp_box_obj(r, SP_BUILTIN_OBJ_RANGE), a0));
    if (!strcmp(n, "first")) return sp_box_poly_array(sp_orange_first_n(r, sp_poly_to_i(a0)));
    if ((!strcmp(n, "step") || !strcmp(n, "%")) && r->last.tag != SP_TAG_NIL) {
      SP_GC_ROOT_RBVAL(a0);
      sp_PolyArray *items = sp_PolyArray_new(); SP_GC_ROOT(items);
      sp_RbVal x = r->first; SP_GC_ROOT_RBVAL(x);
      for (int st = sp_orange_step_init_m(r, a0, 0, add); st; st = sp_orange_step_next_m(r, &x, a0, st, add))
        sp_PolyArray_push(items, x);
      sp_Enumerator *e = sp_Enumerator_new_from(sp_box_poly_array(items)); SP_GC_ROOT(e);
      const char *li = sp_poly_inspect(a0); SP_GC_ROOT_STR(li);
      const char *m = sp_sprintf("%s(%s)", n, li);
      sp_gc_wb((void *)e);
      e->source = sp_box_obj(r, SP_BUILTIN_OBJ_RANGE); e->size_nil = 1; e->meth = m;
      return sp_box_obj(e, SP_BUILTIN_ENUMERATOR);
    }
  }
  sp_raise_cls("NoMethodError", sp_sprintf("undefined method '%s' for an instance of Range", n));
  return sp_box_nil();
}

sp_RbVal sp_poly_struct_enum_proc_m(sp_RbVal recv, int op, sp_Proc *blk, sp_RbVal (*add)(sp_RbVal, sp_RbVal)) {
  SP_GC_ROOT_RBVAL(recv); SP_GC_ROOT(blk);
  /* (Enumerable's walk an #each the program writes; select is Struct's own) */
  sp_RbVal values = op == SP_PENUM_SELECT ? sp_box_nil() : sp_obj_each_elems(recv); SP_GC_ROOT_RBVAL(values);
  if (values.tag == SP_TAG_OBJ) {
    values = sp_poly_enum_proc_add(values, op, blk, add);
    return op == SP_PENUM_REVERSE_EACH ? recv : values;
  }
  values = sp_poly_struct_values(recv);
  if (!blk || op == SP_PENUM_SUM || op == SP_PENUM_MIN || op == SP_PENUM_MAX) return sp_poly_enum_proc_add(values, op, blk, add);
  if (op == SP_PENUM_REVERSE_EACH) {   /* (Enumerable's walks the Array it reads the members into; the Struct answers) */
    for (sp_int i = sp_poly_arr_len(values) - 1; i >= 0; i--) sp_penum_call1(blk, sp_poly_arr_get(values, i));
    return recv;
  }
  sp_EqlSet seen = { NULL }; SP_GC_ROOT(seen.vals); SP_GC_ROOT(seen.tbl);
  if (op == SP_PENUM_UNIQ) sp_eqlset_init(&seen);
  sp_PolyArray *out = sp_PolyArray_new(); SP_GC_ROOT(out);
  sp_PolyArray *keys = sp_PolyArray_new(); SP_GC_ROOT(keys);
  sp_int n = sp_poly_arr_len(values);
  for (sp_int i = 0; i < n; i++) {
    values = sp_poly_struct_values(recv);
    sp_RbVal e = sp_poly_arr_get(values, i); SP_GC_ROOT_RBVAL(e);
    sp_RbVal k = sp_penum_call1(blk, e); SP_GC_ROOT_RBVAL(k);
    if (op == SP_PENUM_EACH_ENTRY) continue;
    if (op == SP_PENUM_UNIQ) { if (sp_eqlset_insert(&seen, k)) sp_PolyArray_push(out, e); continue; }
    if (op == SP_PENUM_MAP) sp_PolyArray_push(out, k);
    else if (op == SP_PENUM_SORT_BY) { sp_PolyArray_push(out, e); sp_PolyArray_push(keys, k); }
    else if (sp_poly_truthy(k) == (op != SP_PENUM_REJECT)) {
      if (op == SP_PENUM_SELECT) { values = sp_poly_struct_values(recv); e = sp_poly_arr_get(values, i); }
      sp_PolyArray_push(out, e);
    }
  }
  if (op == SP_PENUM_EACH_ENTRY) return recv;
  return sp_box_poly_array(op == SP_PENUM_SORT_BY ? sp_PolyArray_by_keys_ck(out, keys) : out);
}
