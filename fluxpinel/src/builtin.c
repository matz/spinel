/* builtin.c -- the builtin methods of Fluxpinel.

   A call on a receiver tries, in order (fx_builtin_call):

   1. the methods of one kind of receiver (Hash, Array, String, ...);
   2. the methods that take a block (fx_iter), then the prelude;
   3. the core methods below (operators, conversions), written by hand
      because spinel emits them from codegen code, not from bop_rows[];
   4. the sp_poly_* helpers that answer a method as a whole;
   5. the wrappers that tools/bop_gen.c generates from bop_rows[];
   6. the methods of Object, then NoMethodError.

   A call with no receiver that names no `def` goes to fx_kernel. */

#include "fluxpinel.h"

#define FX_IS(s) (!strcmp(name, (s)))

/* The family, variant and TyKind of a value, in the spelling of the
   generated table. Answers 0 for a value outside the table. */
static int fx_kind_of(sp_RbVal v, const char **family, const char **variant) {
  const char *fam = NULL, *var = NULL;
  int kind = FX_TY_POLY;
  switch (v.tag) {
  case SP_TAG_INT: fam = var = "int"; kind = FX_TY_INT; break;
  case SP_TAG_FLT: fam = var = "float"; kind = FX_TY_FLOAT; break;
  case SP_TAG_SYM: fam = var = "symbol"; kind = FX_TY_SYMBOL; break;
  case SP_TAG_BOOL: kind = FX_TY_BOOL; break;
  case SP_TAG_NIL: kind = FX_TY_NIL; break;
  case SP_TAG_OBJ:
    switch (v.cls_id) {
    case SP_BUILTIN_STRBUF: fam = var = "string"; kind = FX_TY_STRING; break;
    case SP_BUILTIN_POLY_ARRAY: fam = "ANY_ARRAY"; var = "poly_array"; kind = FX_TY_POLY_ARRAY; break;
    case SP_BUILTIN_INT_ARRAY: fam = "ANY_ARRAY"; var = "int_array"; kind = FX_TY_INT_ARRAY; break;
    case SP_BUILTIN_FLT_ARRAY: fam = "ANY_ARRAY"; var = "float_array"; kind = FX_TY_FLOAT_ARRAY; break;
    case SP_BUILTIN_STR_ARRAY: fam = "ANY_ARRAY"; var = "str_array"; kind = FX_TY_STR_ARRAY; break;
    case SP_BUILTIN_RANGE: fam = var = "range"; kind = FX_TY_RANGE; break;
    case SP_BUILTIN_FLOAT_RANGE: fam = var = "float_range"; kind = FX_TY_FLOAT_RANGE; break;
    case SP_BUILTIN_STR_RANGE: fam = var = "str_range"; kind = FX_TY_STR_RANGE; break;
    case SP_BUILTIN_OBJ_RANGE: fam = var = "obj_range"; break;
    case SP_BUILTIN_EXCEPTION: fam = var = "exception"; break;
    case SP_BUILTIN_REGEX: fam = var = "regex"; kind = FX_TY_REGEX; break;
    case SP_BUILTIN_MATCHDATA: fam = var = "matchdata"; kind = FX_TY_MATCHDATA; break;
    case SP_BUILTIN_IO: fam = var = "io"; kind = FX_TY_IO; break;
    case SP_BUILTIN_FIBER: fam = var = "fiber"; kind = FX_TY_FIBER; break;
    case SP_BUILTIN_THREAD: fam = var = "thread"; kind = FX_TY_THREAD; break;
    case SP_BUILTIN_ENUMERATOR: fam = var = "enumerator"; kind = FX_TY_ENUMERATOR; break;
    case SP_BUILTIN_QUEUE: fam = var = "queue"; kind = FX_TY_QUEUE; break;
    case SP_BUILTIN_MUTEX: fam = var = "mutex"; kind = FX_TY_MUTEX; break;
    case SP_BUILTIN_CONDVAR: fam = var = "condvar"; kind = FX_TY_CONDVAR; break;
    case SP_BUILTIN_RANDOM: fam = var = "random"; break;
    case SP_BUILTIN_ADDRINFO: fam = var = "addrinfo"; break;
    case SP_BUILTIN_SOCKOPT: fam = var = "sockopt"; break;
    case SP_BUILTIN_TMS: fam = var = "tms"; break;
    case SP_BUILTIN_PROCESS_STATUS: fam = var = "process_status"; break;
    case SP_BUILTIN_TIME: fam = var = "time"; kind = FX_TY_TIME; break;
    case SP_BUILTIN_RATIONAL: fam = var = "rational"; kind = FX_TY_RATIONAL; break;
    case SP_BUILTIN_COMPLEX: fam = var = "complex"; kind = FX_TY_COMPLEX; break;
    case SP_BUILTIN_STR_INT_HASH: fam = "ANY_HASH"; var = "str_int_hash"; kind = FX_TY_STR_INT_HASH; break;
    case SP_BUILTIN_STR_STR_HASH: fam = "ANY_HASH"; var = "str_str_hash"; kind = FX_TY_STR_STR_HASH; break;
    case SP_BUILTIN_INT_INT_HASH: fam = "ANY_HASH"; var = "int_int_hash"; kind = FX_TY_INT_INT_HASH; break;
    case SP_BUILTIN_INT_STR_HASH: fam = "ANY_HASH"; var = "int_str_hash"; kind = FX_TY_INT_STR_HASH; break;
    case SP_BUILTIN_SYM_POLY_HASH: fam = "ANY_HASH"; var = "sym_poly_hash"; kind = FX_TY_SYM_POLY_HASH; break;
    case SP_BUILTIN_STR_POLY_HASH: fam = "ANY_HASH"; var = "str_poly_hash"; kind = FX_TY_STR_POLY_HASH; break;
    case SP_BUILTIN_POLY_POLY_HASH:
      fam = "ANY_HASH";
      var = "poly_poly_hash";
      kind = FX_TY_POLY_POLY_HASH;
      break;
    default: break;
    }
    break;
  default: break;
  }
  if (family) *family = fam;
  if (variant) *variant = var;
  return kind;
}

static int fx_kind_fits(unsigned long long mask, sp_RbVal v) {
  if (!mask) return 1;
  int k = fx_kind_of(v, NULL, NULL);
  return (mask >> k & 1) || (mask >> FX_TY_POLY & 1);
}

/* The rows of the generated table with a wrapper, sorted by name. A
   lookup reads only the rows of one name. */
static const FxBop **fx_bop_index;
typedef struct { int first, count; } FxBopGroup;
static FxBopGroup *fx_bop_groups;
static size_t fx_bop_mask;

static FxBopGroup *fx_bop_group(const char *name) {
  int high;
  size_t i = sp_str_hash_n(name, strlen(name), &high) & fx_bop_mask;
  while (fx_bop_groups[i].count && strcmp(fx_bop_index[fx_bop_groups[i].first]->name, name))
    i = (i + 1) & fx_bop_mask;
  return &fx_bop_groups[i];
}

/* By name, then in the order of the table: the first row that fits wins. */
static int fx_bop_cmp(const void *a, const void *b) {
  const FxBop *x = *(const FxBop *const *)a, *y = *(const FxBop *const *)b;
  int c = strcmp(x->name, y->name);
  return c ? c : (x > y) - (x < y);
}

/* Builds the index at the start, before a Thread can run a lookup. */
static void fx_bop_init(void) {
  fx_bop_index = malloc(sizeof *fx_bop_index * (fx_bop_count + 1));
  if (!fx_bop_index) sp_oom_die();
  int nrows = 0;
  for (int i = 0; i < fx_bop_count; i++)
    if (fx_bop_table[i].fn) fx_bop_index[nrows++] = &fx_bop_table[i];
  qsort(fx_bop_index, nrows, sizeof *fx_bop_index, fx_bop_cmp);

  size_t cap = 1;
  while (cap < 2 * (size_t)nrows) cap <<= 1;
  fx_bop_mask = cap - 1;
  fx_bop_groups = calloc(cap, sizeof *fx_bop_groups);
  if (!fx_bop_groups) sp_oom_die();
  for (int i = 0; i < nrows; i++) {
    FxBopGroup *group = fx_bop_group(fx_bop_index[i]->name);
    if (!group->count) group->first = i;
    group->count++;
  }
}

/* The first row of the index with this name; *n is the count of them. */
static const FxBop **fx_bop_rows(const char *name, int *n) {
  const FxBopGroup *group = fx_bop_group(name);
  *n = group->count;
  return fx_bop_index + group->first;
}

/* Whether a row answers for the program: a row of a library (io/console)
   after its require only, as spinel's bop_row_fits reads. */
static int fx_bop_row_on(const FxBop *b) {
  return !b->feature || fx_feature_required(b->feature);
}

/* The row of the generated table that fits this call, or NULL. *lo and
   *hi take the counts the rows of the name take for the receiver (*hi
   stays -1 for no row). */
static const FxBop *fx_bop_match(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, int *lo, int *hi) {
  const char *fam, *var;
  *lo = 128;
  *hi = -1;
  fx_kind_of(recv, &fam, &var);
  if (!fam) return NULL;
  int n;
  const FxBop **rows = fx_bop_rows(name, &n);
  for (int i = 0; i < n; i++) {
    const FxBop *b = rows[i];
    if (strcmp(b->recv, fam) || strcmp(b->variant, var) || !fx_bop_row_on(b)) continue;
    if (b->argc_min < *lo) *lo = b->argc_min;
    if (b->argc_max > *hi) *hi = b->argc_max;
    if (argc < b->argc_min || argc > b->argc_max) continue;
    if (argc > 0 && !fx_kind_fits(b->arg0, argv[0])) continue;
    if (argc > 1 && !fx_kind_fits(b->arg1, argv[1])) continue;
    return b;
  }
  return NULL;
}

/* The generated wrapper for this call, or NULL. A name whose rows for the
   receiver take no count like this one is CRuby's ArgumentError, with the
   counts of the rows: the walker has no other arity for the method. */
static fx_bop_fn fx_bop_find(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv) {
  int lo, hi;
  const FxBop *b = fx_bop_match(recv, name, argc, argv, &lo, &hi);
  if (b) return b->fn;
  if (hi >= 0 && (argc < lo || argc > hi)) fx_arity_error(argc, lo, hi >= 127 ? 0 : hi - lo, hi >= 127);
  return NULL;
}

/* The wrapper of the generated table (or a core method) answered the
   fx_builtin_call of the current depth: the shadow trace below tells its
   answer from a hand-written one, under the calls a hand-written method
   makes. The depth and the mark live in the frame stack of the fiber: a
   wrapper that waits gives the walker lock up, and the other threads run
   their own calls meanwhile. */
static FxFrameStack *fx_bop_fs(void) {
  return L.fs ? fx_fs() : NULL;   /* no stack yet while the walker starts */
}
static void fx_bop_mark(void) {
  FxFrameStack *s = fx_bop_fs();
  if (s) s->bop_answered = s->bop_depth;
}

/* FX_TRACE_SHADOW=1 reports each call that a method written by hand for
   its receiver (string.c, io.c, ...) answers while a row of the generated
   table fits it too: the hand-written method is a second implementation of
   what spinel gives, and can go. The core methods, which call one sp_poly_*
   function, are no shadow. The oracle (tools/oracle.rb) collects the report
   over the corpus for tools/builtin_census.rb. */
static void fx_trace_shadow(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv) {
  static int on = -1;
  if (on < 0) { const char *e = getenv("FX_TRACE_SHADOW"); on = e && *e && *e != '0'; }
  if (!on) return;
  int lo, hi;
  const FxBop *b = fx_bop_match(recv, name, argc, argv, &lo, &hi);
  if (b) fprintf(stderr, "fluxpinel: shadowed builtin %s/%s#%s/%d\n", b->recv, b->variant, name, argc);
}

static int fx_is_array(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && sp_poly_is_array_kind(v.cls_id);
}

/* An Integer has two forms: a machine word and a Bignum. */
static int fx_is_integer(sp_RbVal v) {
  return v.tag == SP_TAG_INT || v.tag == SP_TAG_BIGINT;
}

/* A word that is a Bignum of CRuby: an Integer past 62 bits. A Bignum is
   no character, so chr, String#<< and String#concat raise the RangeError
   of a Bignum for it, with no number in the message. The check is in 64
   bits: a word of 32 bits is never past them. */
static int fx_int_past_fixnum(sp_RbVal v) {
  const int64_t max = ((int64_t)1 << 62) - 1;
  return v.tag == SP_TAG_INT && ((int64_t)v.v.i > max || (int64_t)v.v.i < -max - 1);
}

/* A String is a handle (STRBUF), frozen or not. */
static int fx_is_string(sp_RbVal v) {
  return v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF;
}

/* An argument as a 64-bit integer, as CRuby's NUM2LONG reads it. */
static int64_t fx_num_to_long(sp_RbVal x) {
  SP_GC_ROOT_RBVAL(x);
  if (x.tag == SP_TAG_INT) return x.v.i;
  if (x.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  if (x.tag == SP_TAG_FLT) {
    if (isnan(x.v.f)) sp_raise_cls("RangeError", "float NaN out of range of integer");
    if (isinf(x.v.f))
      sp_raise_cls("RangeError", x.v.f < 0 ? "float -Inf out of range of integer" : "float Inf out of range of integer");
    if (x.v.f >= 9223372036854775808.0 || x.v.f < -9223372036854775808.0)
      sp_raise_cls("RangeError", sp_sprintf("float %.10g out of range of integer", x.v.f));
    return (int64_t)x.v.f;
  }
  if (sp_poly_is_rat_kind(x)) {
    sp_RbVal i = fx_send(x, "to_i", 0, NULL);
    if (L.ctl != FX_CTL_NONE) return 0;
    if (i.tag == SP_TAG_INT) return i.v.i;
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  if (x.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion from nil to integer");
  if (fx_is_string(x)) sp_raise_cls("TypeError", "no implicit conversion of String into Integer");
  sp_RbVal n = fx_try_convert_by(x, "to_int", "Integer", fx_is_integer);
  if (L.ctl != FX_CTL_NONE) return 0;
  if (n.tag == SP_TAG_NIL)
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", sp_poly_class_name(x)));
  if (n.tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  return n.v.i;
}

/* Methods that a runtime helper on boxed values answers as a whole. The
   helper checks the receiver kind and raises as the AOT code does. */
static const struct {
  const char *name;
  sp_RbVal (*fn1)(sp_RbVal);
  sp_RbVal (*fn2)(sp_RbVal, sp_RbVal);
} fx_poly_helpers[] = {
  { "floor", sp_poly_floor, NULL },
  { "ceil", sp_poly_ceil, NULL },
  { "sum", sp_poly_sum, NULL },
  { "gcd", NULL, sp_poly_int_gcd },
};

static int fx_poly_helper(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  for (size_t i = 0; i < sizeof fx_poly_helpers / sizeof fx_poly_helpers[0]; i++) {
    if (strcmp(fx_poly_helpers[i].name, name)) continue;
    if ((name[0] == 'f' || name[0] == 'c') && fx_is_numeric_obj(r)) return 0;   /* (fx_numeric_core) */
    if (argc == 0 && fx_poly_helpers[i].fn1) { *out = fx_poly_helpers[i].fn1(r); return 1; }
    if (argc == 1 && fx_poly_helpers[i].fn2) { *out = fx_poly_helpers[i].fn2(r, argv[0]); return 1; }
  }
  return 0;
}

/* The core methods. Answers 1 and sets *out when it handles the call. */
/* round, floor, ceil and truncate of an Integer or a Float with a digit
   count, and round with half:. The arms are the ones that codegen gives a
   typed receiver: sp_float_prec_op for a Float above the decimal point,
   which compensates the error of the scaled product as CRuby does, the
   exact sp_int_round for an Integer, and sp_float_round_half_v and
   sp_int_round_half_v for half:. sp_poly_round_n of a boxed number scales
   in double, so it answers 64.78199 for 64.781995.round(5) and drops the
   low digits of an Integer past 2**53; it serves the other cases
   (sp_poly_prec_n, a Float at or below the decimal point, a Bignum). A
   Float digit count reads as sp_poly_ndigits_f reads it. With no
   argument, a Float or a Rational rounds and truncates as sp_poly_round
   and sp_poly_truncate do (FloatDomainError for NaN and Infinity); to_i
   and to_int truncate. A Rational with a digit count goes to the helpers
   of a boxed number too. */
/* round, floor, ceil or truncate (op, SP_PREC_*) of a Bignum to n digits,
   exactly (sp_bigint_round_prec). It rounds a half away from zero, as
   CRuby does, so a negative Bignum rounds by its magnitude. */
static sp_RbVal fx_bigint_prec(sp_Bigint *b, sp_int n, int op) {
  sp_int_round_check_ndigits(n);
  if (n >= 0) return sp_box_bigint(b);
  int neg = sp_bigint_sign(b) < 0;
  if (op == SP_PREC_TRUNC) op = neg ? SP_PREC_CEIL : SP_PREC_FLOOR;
  if (op == SP_PREC_ROUND && neg) {
    sp_Bigint *a = sp_bigint_round_prec(sp_bigint_abs_v(b), n, SP_PREC_ROUND);
    SP_GC_ROOT(a);
    return sp_box_bigint(sp_bigint_sub(sp_bigint_new_int(0), a));
  }
  return sp_box_bigint(sp_bigint_round_prec(b, n, op));
}

static int fx_num_prec(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc == 0) {
    if (!strcmp(name, "round")) *out = sp_poly_round(r);
    else if (!strcmp(name, "truncate") || !strcmp(name, "to_i") || !strcmp(name, "to_int")) *out = sp_poly_truncate(r);
    else return 0;
    return 1;
  }
  int round = !strcmp(name, "round");
  int op = !strcmp(name, "floor") ? SP_PREC_FLOOR : !strcmp(name, "ceil") ? SP_PREC_CEIL
         : !strcmp(name, "truncate") ? SP_PREC_TRUNC : -1;
  if (!round && op < 0) return 0;
  sp_RbVal half = sp_box_nil();
  int has_half = 0;
  /* only round takes a keyword: floor, ceil and truncate read the Hash as
     the digit count, and raise for it below */
  if (round && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
    sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
    sp_RbVal k = sp_box_sym(sp_sym_intern("half"));
    /* a key other than half: ArgumentError, though Integer#round of
       CRuby lets it pass */
    sp_int unknown = h->len - (sp_PolyPolyHash_has_key(h, k) ? 1 : 0);
    if (!fx_is_integer(r) && unknown > 0) {
      const char *s = "";
      SP_GC_ROOT_STR(s);
      for (sp_int i = 0; i < SP_HLEN(h); i++) {
        sp_RbVal key = h->keys[h->order[i]];
        if (!sp_poly_eq(key, k)) s = sp_sprintf("%s%s%s", s, *s ? ", " : "", sp_poly_inspect(key));
      }
      sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword%s: %s", unknown > 1 ? "s" : "", s));
    }
    has_half = sp_PolyPolyHash_has_key(h, k);
    if (has_half) half = sp_PolyPolyHash_get(h, k);
    argc--;
  }
  if (argc > 1) fx_arity_error(argc, 0, 1, 0);
  sp_int n = 0;
  /* a Rational takes an Integer count only (sp_poly_round_digits) */
  if (argc == 1)
    n = argv[0].tag == SP_TAG_FLT && !sp_poly_is_rat_kind(r) ? sp_poly_ndigits_f(r, argv[0].v.f)
                                                             : sp_poly_round_digits(r, argv[0]);
  if (r.tag == SP_TAG_BIGINT && !has_half) {
    *out = fx_bigint_prec((sp_Bigint *)r.v.p, n, round ? SP_PREC_ROUND : op);
  } else if (!round && r.tag == SP_TAG_INT) {
    /* a multiple of 10**-n past the word is a Bignum (1.ceil(-20)) */
    *out = sp_int_round_digits_v(op == SP_PREC_FLOOR ? 'f' : op == SP_PREC_CEIL ? 'c' : 't', r.v.i, n);
  } else if (!round) {
    *out = sp_poly_prec_n(r, n, op);
  } else if (r.tag == SP_TAG_FLT && has_half) {
    *out = sp_float_round_half_v(r.v.f, n, half);
  } else if (r.tag == SP_TAG_INT && has_half) {
    /* a boxed answer: it is a Bignum past the word */
    *out = sp_int_round_half_v(r.v.i, n, half);
  } else if (r.tag == SP_TAG_INT) {
    *out = sp_int_round_digits_v('r', r.v.i, n);
  } else {
    *out = has_half ? sp_poly_round_half(r, n, half) : sp_poly_round_n(r, n);
  }
  return 1;
}

/* The queries of a big Rational (a part past sp_int), which has no
   generated wrapper. The helpers of a boxed number answer them, as codegen
   calls them for a receiver of no single type. */
static int fx_brat_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  static const struct {
    const char *name;
    sp_bool (*p)(sp_RbVal);
    sp_RbVal (*fn)(sp_RbVal);
  } q[] = {
    { "finite?", sp_poly_finite_p, NULL }, { "zero?", sp_poly_zero_p, NULL },
    { "positive?", sp_poly_positive_p, NULL }, { "negative?", sp_poly_negative_p, NULL },
    { "real?", sp_poly_real_p, NULL }, { "integer?", sp_poly_integer_p, NULL },
    { "infinite?", NULL, sp_poly_infinite }, { "nonzero?", NULL, sp_poly_nonzero },
    { "abs", NULL, sp_poly_abs }, { "magnitude", NULL, sp_poly_abs }, { "abs2", NULL, sp_poly_abs2 },
    { "numerator", NULL, sp_poly_numerator }, { "denominator", NULL, sp_poly_denominator },
  };
  (void)argv;
  if (!sp_poly_is_brat(r) || argc) return 0;
  for (size_t i = 0; i < sizeof q / sizeof q[0]; i++)
    if (!strcmp(name, q[i].name)) {
      *out = q[i].p ? sp_box_bool(q[i].p(r)) : q[i].fn(r);
      return 1;
    }
  if (!strcmp(name, "to_f")) { *out = sp_box_float(sp_poly_to_f(r)); return 1; }
  return 0;
}

/* The methods of an Integer that no generated wrapper gives: the rows of
   an Integer that codegen emits inline (lcm, pow, between?, ...), and
   nearly all methods of a Bignum, which has no rows. The helpers of a
   boxed number answer them, as codegen calls them for a receiver of no
   single type (SP_NUM_ARM of spinel's codegen_poly_plan.c). */
/* Integer.sqrt: the integer square root, of a Bignum too (sp_bigint_isqrt).
   The argument converts as to_int does. Answers 1 and sets *out when it
   handles the call. */
static int fx_integer_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  /* Integer.try_convert(v): an Integer as it is, the to_int of a Float, a Rational or a Complex, else the to_int of the program */
  if (k->cls_id < 0 && !strcmp(k->name, "Integer") && FX_IS("try_convert")) {
    if (argc == 1 && (argv[0].tag == SP_TAG_FLT || sp_poly_is_rational(argv[0]) ||
                      (argv[0].tag == SP_TAG_OBJ && argv[0].cls_id == SP_BUILTIN_COMPLEX))) {
      *out = fx_send(argv[0], "to_int", 0, NULL);
      return 1;
    }
    return fx_try_convert_call(argc, argv, "to_int", "Integer", fx_is_integer, out);
  }
  if (k->cls_id >= 0 || strcmp(k->name, "Integer") || argc != 1 || !FX_IS("sqrt")) return 0;
  sp_RbVal v = argv[0];
  if (v.tag != SP_TAG_BIGINT) {
    *out = sp_box_int(sp_int_sqrt(sp_poly_arg_int_chk(v)));
    return 1;
  }
  if (sp_bigint_sign((sp_Bigint *)v.v.p) < 0)
    sp_raise_cls("Math::DomainError", "Numerical argument is out of domain - \"isqrt\"");
  *out = sp_box_bigint(sp_bigint_isqrt((sp_Bigint *)v.v.p));
  return 1;
}

/* Symbol.all_symbols: every Symbol interned so far, by id. The ids are
   contiguous, and sp_sym_to_s answers sp_str_empty past the last, as it
   does for the empty Symbol, which is told apart by its id. */
static int fx_symbol_class(const FxClass *k, const char *name, int argc, sp_RbVal *out) {
  if (k->cls_id >= 0 || strcmp(k->name, "Symbol") || argc != 0 || !FX_IS("all_symbols")) return 0;
  sp_PolyArray *a = sp_PolyArray_new();
  SP_GC_ROOT(a);
  sp_sym empty = fx_sym_intern_n(NULL, 0);
  for (sp_sym id = 0; id == empty || sp_sym_to_s(id) != sp_str_empty; id++) sp_PolyArray_push(a, sp_box_sym(id));
  *out = sp_box_poly_array(a);
  return 1;
}

/* Comparable of an Integer or a Float: between?, clamp(min, max) and
   clamp(range), and the clamp(range) of a Rational. A Range side may be
   open; an exclusive Range with an end cannot clamp. */
static int fx_num_cmp(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (!fx_is_integer(r) && r.tag != SP_TAG_FLT && !(argc == 1 && FX_IS("clamp") && sp_poly_is_rational(r))) return 0;
  if (argc == 2 && FX_IS("between?")) {
    *out = sp_box_bool(sp_poly_cmp_ck(r, argv[0]) >= 0 && sp_poly_cmp_ck(r, argv[1]) <= 0);
    return 1;
  }
  if (argc == 2 && FX_IS("clamp")) {
    *out = sp_poly_clamp(r, argv[0], argv[1]);
    return 1;
  }
  if (argc != 1 || !FX_IS("clamp")) return 0;
  sp_RbVal g = argv[0];
  if (g.tag != SP_TAG_OBJ || (g.cls_id != SP_BUILTIN_RANGE && g.cls_id != SP_BUILTIN_FLOAT_RANGE &&
                              g.cls_id != SP_BUILTIN_STR_RANGE))
    fx_range_expected(g);
  SP_GC_ROOT_RBVAL(r);
  SP_GC_ROOT_RBVAL(g);
  /* the values that the Range holds, whatever its methods do */
  sp_RbVal lo = sp_poly_range_begin_v(g);
  SP_GC_ROOT_RBVAL(lo);
  sp_RbVal hi = sp_poly_range_end_v(g);
  SP_GC_ROOT_RBVAL(hi);
  if (hi.tag != SP_TAG_NIL && sp_poly_range_exclude_end_p(g))
    sp_raise_cls("ArgumentError", "cannot clamp with an exclusive range");
  /* a side that is not a number names itself in the error of <=> */
  if (lo.tag != SP_TAG_NIL && !sp_poly_tower_p(lo)) sp_poly_cmp_ck(r, lo);
  if (hi.tag != SP_TAG_NIL && !sp_poly_tower_p(hi)) sp_poly_cmp_ck(r, hi);
  *out = sp_num_clamp_open(r, lo, hi);
  return 1;
}

/* The bits of an Integer from bit start: len of them, or all of them for a
   negative len, as CRuby's Integer#[] reads them, in Bignums. */
static sp_RbVal fx_int_bits(sp_RbVal r, sp_int start, sp_int len) {
  sp_Bigint *x = sp_poly_as_bigint(r);
  SP_GC_ROOT(x);
  sp_Bigint *s = start >= 0 ? sp_bigint_shr(x, start) : sp_bigint_shl(x, -start);
  SP_GC_ROOT(s);
  if (len < 0) return sp_box_bigint(s);
  sp_Bigint *m = sp_bigint_sub(sp_bigint_shl(sp_bigint_new_int(1), len), sp_bigint_new_int(1));
  SP_GC_ROOT(m);
  return sp_box_bigint(sp_bigint_and(s, m));
}

/* Integer#[](start, len) where the word arms of the wrappers do not reach:
   a Bignum receiver, or a start or a length that is not an Integer.
   Answers 1 and sets *out when it handles the call. */
static int fx_int_aref(sp_RbVal r, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (argc != 2 || (r.tag != SP_TAG_BIGINT && argv[0].tag == SP_TAG_INT && argv[1].tag == SP_TAG_INT)) return 0;
  sp_int start = sp_poly_arg_int_chk(argv[0]);
  if (argv[1].tag == SP_TAG_BIGINT) sp_raise_cls("RangeError", "shift width too big");
  *out = fx_int_bits(r, start, sp_poly_arg_int_chk(argv[1]));
  return 1;
}

static int fx_int_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (fx_num_cmp(r, name, argc, argv, out)) return 1;
  if (!fx_is_integer(r)) return 0;
  if (FX_IS("[]") && fx_int_aref(r, argc, argv, out)) return 1;
  sp_Bigint *b = r.tag == SP_TAG_BIGINT ? (sp_Bigint *)r.v.p : NULL;
  if ((b || fx_int_past_fixnum(r)) && argc <= 1 && FX_IS("chr")) sp_raise_cls("RangeError", "bignum out of char range");
  /* chr(encoding): the character of the codepoint in the encoding, an
     Encoding or the name of one, as CRuby checks it (rb_enc_uint_chr): a
     negative codepoint, or one past the widest character of UTF-8, is out
     of char range; one that the encoding has no character for (past 0xFF
     in ASCII-8BIT, past 0x7F in US-ASCII, a surrogate in UTF-8) is an
     invalid codepoint. The runtime keeps UTF-8 and binary Strings, so a
     US-ASCII character is a UTF-8 String here, as force_encoding leaves
     it. Another encoding is a gap. */
  if (argc == 1 && FX_IS("chr")) {
    sp_RbVal enc = argv[0];
    SP_GC_ROOT_RBVAL(enc);
    if (fx_is_string(enc)) {
      const char *given = sp_poly_arg_str_chk(enc);
      SP_GC_ROOT_STR(given);
      enc = sp_encoding_find(enc);
      if (enc.tag != SP_TAG_ENCODING) sp_raise_cls("ArgumentError", sp_sprintf("unknown encoding name - %s", given));
    } else if (enc.tag != SP_TAG_ENCODING) {
      sp_poly_arg_str_chk(enc);
    }
    const char *en = sp_poly_arg_str_chk(fx_send(enc, "to_s", 0, NULL));
    SP_GC_ROOT_STR(en);
    int bin = !strcmp(en, "ASCII-8BIT"), ascii = !strcmp(en, "US-ASCII"), utf8 = !strcmp(en, "UTF-8");
    if (!bin && !ascii && !utf8) fx_gap(sp_sprintf("Integer#chr with the encoding %s", en));
    sp_int cp = r.v.i;
    if (cp < 0 || cp > 0xFFFFFFFFLL || (utf8 && cp > 0x10FFFF))
      sp_raise_cls("RangeError", sp_sprintf("%lld out of char range", (long long)cp));
    if ((bin && cp > 0xFF) || (ascii && cp > 0x7F) || (utf8 && cp >= 0xD800 && cp <= 0xDFFF))
      sp_raise_cls("RangeError", sp_sprintf("invalid codepoint 0x%llX in %s", (long long)cp, en));
    char buf[4];
    int n = utf8 ? sp_utf8_encode((uint32_t)cp, buf) : (buf[0] = (char)cp, 1);
    char *s = (char *)sp_str_from_bytes(buf, (size_t)n);
    if (bin) sp_str_mark_binary(s);
    *out = sp_box_str_new(s);
    return 1;
  }
  if (argc == 0) {
    if (FX_IS("numerator")) *out = r;
    else if (FX_IS("denominator")) *out = sp_box_int(1);
    /* A step past an int64 endpoint can promote to a Bignum. */
    else if (FX_IS("succ") || FX_IS("next")) *out = sp_poly_add(r, sp_box_int(1));
    else if (FX_IS("pred")) *out = sp_poly_sub(r, sp_box_int(1));
    else if (!b) return 0;
    else if (FX_IS("abs") || FX_IS("magnitude")) *out = sp_poly_abs(r);
    else if (FX_IS("abs2")) *out = sp_poly_abs2(r);
    else if (FX_IS("nonzero?")) *out = sp_poly_nonzero(r);
    else if (FX_IS("infinite?")) *out = sp_poly_infinite(r);
    else if (FX_IS("bit_length")) *out = sp_box_int(sp_bigint_bit_length(b));
    else if (FX_IS("size")) *out = sp_box_int(sp_bigint_int_size(b));
    else if (FX_IS("to_f")) *out = sp_box_float(sp_bigint_to_double(b));
    else if (FX_IS("to_i") || FX_IS("to_int") || FX_IS("ord") || FX_IS("round") || FX_IS("floor") ||
             FX_IS("ceil") || FX_IS("truncate"))
      *out = r;
    else if (FX_IS("integer?") || FX_IS("finite?") || FX_IS("real?")) *out = sp_box_bool(1);
    /* a Bignum as a Complex: a real part, an angle of 0 or pi */
    else if (FX_IS("real") || FX_IS("conj") || FX_IS("conjugate")) *out = r;
    else if (FX_IS("imaginary") || FX_IS("imag")) *out = sp_box_int(0);
    else if (FX_IS("arg") || FX_IS("angle") || FX_IS("phase"))
      *out = sp_bigint_sign(b) < 0 ? sp_box_float(M_PI) : sp_box_int(0);
    else if (FX_IS("rectangular") || FX_IS("rect") || FX_IS("polar")) {
      SP_GC_ROOT_RBVAL(r);
      sp_PolyArray *pair = sp_PolyArray_new();
      SP_GC_ROOT(pair);
      int polar = name[0] == 'p';
      sp_PolyArray_push(pair, polar ? sp_poly_abs(r) : r);
      sp_PolyArray_push(pair, polar && sp_bigint_sign(b) < 0 ? sp_box_float(M_PI) : sp_box_int(0));
      *out = sp_box_poly_array(pair);
    }
    else if (FX_IS("zero?")) *out = sp_box_bool(sp_bigint_sign(b) == 0);
    else if (FX_IS("positive?")) *out = sp_box_bool(sp_bigint_sign(b) > 0);
    else if (FX_IS("negative?")) *out = sp_box_bool(sp_bigint_sign(b) < 0);
    else if (FX_IS("even?") || FX_IS("odd?")) *out = sp_box_bool(sp_bigint_even_p(b) == (name[0] == 'e'));
    else if (FX_IS("digits")) *out = sp_box_int_array(sp_poly_int_digits(r, 10));
    else return 0;
    return 1;
  }
  if (argc == 1) {
    sp_RbVal a = argv[0];
    /* gcd, lcm and gcdlcm take an Integer only, and compute in Bignums,
       so lcm does not overflow */
    if (FX_IS("gcd") || FX_IS("lcm") || FX_IS("gcdlcm")) {
      if (!fx_is_integer(a)) sp_raise_cls("TypeError", "not an integer");
      sp_Bigint *x = sp_poly_as_bigint(r);
      SP_GC_ROOT(x);
      sp_Bigint *y = sp_poly_as_bigint(a);
      SP_GC_ROOT(y);
      if (name[0] == 'l') {
        *out = sp_box_bigint(sp_bigint_lcm(x, y));
      } else if (name[3] == 0) {
        *out = sp_box_bigint(sp_bigint_gcd(x, y));
      } else {
        sp_PolyArray *pair = sp_PolyArray_new();
        SP_GC_ROOT(pair);
        sp_PolyArray_push(pair, sp_box_bigint(sp_bigint_gcd(x, y)));
        sp_PolyArray_push(pair, sp_box_bigint(sp_bigint_lcm(x, y)));
        *out = sp_box_poly_array(pair);
      }
      return 1;
    }
    /* ceildiv is -div(0 - other), as in CRuby, which gives its errors */
    if (FX_IS("ceildiv")) {
      *out = sp_poly_sub(sp_box_int(0), sp_poly_div_m(r, sp_poly_sub(sp_box_int(0), a)));
      return 1;
    }
    /* fdiv of a value that is not a real number: the error of a coerce */
    if (FX_IS("fdiv") && !fx_is_integer(a) && a.tag != SP_TAG_FLT && !sp_poly_is_rat_kind(a)) {
      *out = sp_poly_binop_bad("fdiv", r, a);
      return 1;
    }
    if (FX_IS("digits") && a.tag == SP_TAG_NIL) sp_raise_cls("TypeError", "no implicit conversion of nil into Integer");
    /* a Bignum base: the receiver is one digit, unless it is a Bignum */
    if (FX_IS("digits") && a.tag == SP_TAG_BIGINT && !b) {
      if (r.v.i < 0) sp_raise_cls("Math::DomainError", "out of domain");
      if (sp_bigint_sign((sp_Bigint *)a.v.p) > 0) {
        sp_IntArray *d = sp_IntArray_new();
        SP_GC_ROOT(d);
        sp_IntArray_push(d, r.v.i);
        *out = sp_box_int_array(d);
        return 1;
      }
    }
    if (FX_IS("pow")) *out = sp_poly_int_pow(r, a);
    else if (FX_IS("remainder")) *out = sp_poly_remainder(r, a);
    else if (FX_IS("allbits?")) *out = sp_box_bool(sp_poly_int_bits_test(r, a, 0));
    else if (FX_IS("anybits?")) *out = sp_box_bool(sp_poly_int_bits_test(r, a, 1));
    else if (FX_IS("nobits?")) *out = sp_box_bool(sp_poly_int_bits_test(r, a, 2));
    else if (FX_IS("coerce")) *out = sp_poly_coerce(r, a);
    else if (FX_IS("digits")) *out = sp_box_int_array(sp_poly_int_digits(r, sp_poly_arg_int_chk(a)));
    else if (FX_IS("fdiv") && (b || a.tag == SP_TAG_BIGINT)) *out = sp_box_float(sp_poly_fdiv(r, a));
    else if (!b) return 0;
    else if (FX_IS("to_s") || FX_IS("inspect")) {
      sp_int base = sp_poly_arg_int_chk(a);
      if (base < 2 || base > 36) sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
      *out = sp_box_str_new(sp_bigint_to_s_base(b, base));
    } else {
      return 0;
    }
    return 1;
  }
  if (argc == 2) {
    /* a Bignum modulus bounds the answer, not the steps: run it in Bignums */
    if (FX_IS("pow") && argv[1].tag == SP_TAG_BIGINT) {
      sp_Bigint *x = sp_poly_as_bigint(r);
      SP_GC_ROOT(x);
      *out = sp_box_bigint(sp_bigint_powmod_arg(x, argv[0], (sp_Bigint *)argv[1].v.p));
      return 1;
    }
    if (FX_IS("inspect")) sp_raise_cls("ArgumentError", "wrong number of arguments (given 2, expected 0..1)");
    if (!FX_IS("pow")) return 0;
    *out = sp_poly_int_powmod_recv(r, argv[0], argv[1]);
    return 1;
  }
  return 0;
}

/* Float#numerator, #fdiv, #remainder and #coerce, which have no generated
   wrapper: the helpers of a boxed number, and the error of a coerce for a
   value that is not a real number. */
static int fx_float_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (r.tag != SP_TAG_FLT) return 0;
  if (FX_IS("numerator")) {
    if (argc != 0) fx_arity_error(argc, 0, 0, 0);
    *out = sp_float_numerator_v(r.v.f);
    return 1;
  }
  if (argc != 1 || !(FX_IS("fdiv") || FX_IS("remainder") || FX_IS("coerce"))) return 0;
  sp_RbVal a = argv[0];
  if (FX_IS("coerce")) { *out = sp_poly_coerce(r, a); return 1; }
  if (!fx_is_integer(a) && a.tag != SP_TAG_FLT && !sp_poly_is_rat_kind(a)) *out = sp_poly_binop_bad(name, r, a);
  else if (FX_IS("fdiv")) *out = sp_box_float(sp_poly_fdiv(r, a));
  else *out = sp_poly_remainder(r, a);
  return 1;
}

static int fx_eq_reopened(sp_RbVal v) {
  if (!fx_reopened_builtins && !fx_singletons && !fx_bsub_tail(v)) return 0;
  const FxMethod *eq = fx_find_method(fx_lookup_class(v), sp_sym_intern("=="));
  return eq && eq->owner != L.object;
}

static int fx_core(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (fx_brat_core(r, name, argc, argv, out)) return 1;
  if (fx_int_core(r, name, argc, argv, out)) return 1;
  if (fx_float_core(r, name, argc, argv, out)) return 1;
  if (((argc >= 1 && fx_is_integer(r)) || r.tag == SP_TAG_FLT || sp_poly_is_rational(r) || sp_poly_is_brat(r)) &&
      fx_num_prec(r, name, argc, argv, out))
    return 1;
  /* quo, div, modulo, divmod, to_r and rationalize of a number (and to_r
     and rationalize of nil), as the helpers of a boxed number answer them */
  if (fx_is_integer(r) || r.tag == SP_TAG_FLT || sp_poly_is_rational(r) || sp_poly_is_brat(r) ||
      (r.tag == SP_TAG_NIL && strcmp(name, "quo"))) {
    if (argc == 1 && !strcmp(name, "quo")) { *out = sp_poly_quo(r, argv[0]); return 1; }
    /* div, modulo and divmod with an operand that no wrapper takes (a
       Rational) */
    if (argc == 1 && r.tag != SP_TAG_NIL) {
      if (!strcmp(name, "div")) { *out = sp_poly_div_m(r, argv[0]); return 1; }
      if (!strcmp(name, "modulo")) { *out = sp_poly_modulo(r, argv[0]); return 1; }
      if (!strcmp(name, "divmod")) { *out = sp_poly_divmod(r, argv[0]); return 1; }
    }
    /* a Bignum is a big Rational over 1, as codegen makes it */
    if (argc <= 1 && r.tag == SP_TAG_BIGINT && (!strcmp(name, "to_r") || !strcmp(name, "rationalize"))) {
      if (argc && !strcmp(name, "to_r")) return 0;
      *out = sp_box_brat((sp_Bigint *)r.v.p, sp_bigint_new_int(1));
      return 1;
    }
    if (argc == 0 && !strcmp(name, "to_r")) { *out = sp_poly_to_r_m(r); return 1; }
    if (argc <= 1 && !strcmp(name, "rationalize")) {
      *out = sp_poly_rationalize_m(r, argc, argc ? argv[0] : sp_box_nil());
      return 1;
    }
  }
  if ((fx_is_string(r) || r.tag == SP_TAG_SYM) &&
      (!strcmp(name, "start_with?") || !strcmp(name, "end_with?"))) {
    *out = sp_box_bool(sp_poly_str_affix(r, name[0] == 's', argc, argv));
    return 1;
  }
  /* the logic operators of nil, true and false take one value */
  if (argc != 1 && (r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL) && (!strcmp(name, "&") || !strcmp(name, "|") || !strcmp(name, "^")))
    fx_arity_error(argc, 1, 0, 0);
  if (argc == 0) {
    if (!strcmp(name, "!")) { *out = sp_box_bool(!sp_poly_truthy(r)); return 1; }
    if (!strcmp(name, "nil?")) { *out = sp_box_bool(r.tag == SP_TAG_NIL); return 1; }
    /* dup and clone of an immediate value: the value */
    if ((!strcmp(name, "dup") || !strcmp(name, "clone")) &&
        (r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL || r.tag == SP_TAG_INT || r.tag == SP_TAG_FLT || r.tag == SP_TAG_SYM ||
         sp_poly_is_rat_kind(r) || fx_is_complex(r))) {
      *out = r;
      return 1;
    }
    /* the conversions of nil: the empty value of each kind */
    if (r.tag == SP_TAG_NIL) {
      if (!strcmp(name, "to_i")) { *out = sp_box_int(0); return 1; }
      if (!strcmp(name, "to_f")) { *out = sp_box_float(0.0); return 1; }
      if (!strcmp(name, "to_a")) { *out = sp_box_poly_array(sp_PolyArray_new()); return 1; }
      if (!strcmp(name, "to_h")) { *out = sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH); return 1; }
    }
    /* String#to_s answers the String itself, so a change to it shows */
    if (!strcmp(name, "to_s")) { *out = fx_is_string(r) ? r : fx_display_builtin(r, 't'); return 1; }
    if (!strcmp(name, "inspect")) { *out = fx_display_builtin(r, 'i'); return 1; }
    /* the value that a Hash key hashes by; it differs from CRuby's numbers.
       A row of the table (Regexp, MatchData) comes first. */
    if (!strcmp(name, "hash")) {
      fx_bop_fn fn = fx_bop_find(r, name, 0, argv);
      *out = fn ? fn(r, argv) : sp_box_int(sp_rbval_hash_key(r));
      return 1;
    }
    /* (a value of another kind has no -@: the lookup raises NoMethodError) */
    if (!strcmp(name, "-@") && (fx_is_integer(r) || r.tag == SP_TAG_FLT || sp_poly_is_rat_kind(r) ||
                                (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_COMPLEX))) {
      *out = sp_poly_neg(r);
      return 1;
    }
    if (!strcmp(name, "~") && fx_is_integer(r)) {
      *out = r.tag == SP_TAG_INT ? sp_box_int(~r.v.i) : sp_box_bigint(sp_bigint_not((sp_Bigint *)r.v.p));
      return 1;
    }
    /* +str: the String itself when it can change, else a mutable copy
       with the same encoding */
    if (!strcmp(name, "+@") && fx_is_string(r)) {
      if (r.tag == SP_TAG_OBJ && !sp_gc_is_frozen(r.v.p)) { *out = r; return 1; }
      const FxStrSub *sub = fx_strsub_of(r);
      *out = sub ? fx_strsub_bare_copy(r, sub) : sp_box_str_new(sp_str_dup(sp_poly_recv_s(r, name)));
      return 1;
    }
    if (!strcmp(name, "+@") && (fx_is_integer(r) || r.tag == SP_TAG_FLT)) { *out = r; return 1; }
    if ((!strcmp(name, "length") || !strcmp(name, "size")) && (fx_is_array(r) || fx_is_string(r))) {
      *out = sp_box_int(sp_poly_length_m(r));
      return 1;
    }
    if (fx_is_array(r) && !strcmp(name, "first")) { *out = sp_poly_first(r); return 1; }
    if (fx_is_array(r) && !strcmp(name, "last")) { *out = sp_poly_last(r); return 1; }
    return 0;
  }
  if (argc == 1) {
    sp_RbVal a = argv[0];
    /* the logic operators of nil, true and false, which take any value:
       nil & x is false, nil | x and nil ^ x are the truth of x; true & x
       is the truth of x, true | x is true, true ^ x is the untruth of x;
       false & x is false, false | x and false ^ x are the truth of x */
    if ((r.tag == SP_TAG_NIL || r.tag == SP_TAG_BOOL) && (!strcmp(name, "&") || !strcmp(name, "|") || !strcmp(name, "^"))) {
      int self = r.tag == SP_TAG_BOOL && r.v.i, x = sp_poly_truthy(a);
      *out = sp_box_bool(name[0] == '&' ? self && x : name[0] == '|' ? self || x : self != x);
      return 1;
    }
    if (!strcmp(name, "+")) { *out = sp_poly_add(r, a); return 1; }
    if (!strcmp(name, "-")) { *out = sp_poly_sub(r, a); return 1; }
    if (!strcmp(name, "*")) { *out = sp_poly_mul(r, a); return 1; }
    if (!strcmp(name, "/")) { *out = sp_poly_div(r, a); return 1; }
    if (!strcmp(name, "%") && !fx_is_numeric_obj(r)) { *out = sp_poly_mod(r, a); return 1; }   /* (fx_numeric_core) */
    if (!strcmp(name, "**")) { *out = sp_poly_pow(r, a); return 1; }
    /* the bit operators of Integer, which answer a Bignum too */
    if (fx_is_integer(r)) {
      /* sp_poly_band and its pair cut a Bignum to a machine word */
      if ((r.tag == SP_TAG_BIGINT || a.tag == SP_TAG_BIGINT) && fx_is_integer(a)) {
        int op = !strcmp(name, "&") ? 0 : !strcmp(name, "|") ? 1 : !strcmp(name, "^") ? 2 : -1;
        if (op >= 0) { *out = sp_poly_bitop(r, a, op); return 1; }
      }
      if (!strcmp(name, "&")) { *out = sp_poly_band(r, a); return 1; }
      if (!strcmp(name, "|")) { *out = sp_poly_bor(r, a); return 1; }
      if (!strcmp(name, "^")) { *out = sp_poly_bxor(r, a); return 1; }
      if (!strcmp(name, "<<")) { *out = sp_poly_shl(r, a); return 1; }
      if (!strcmp(name, ">>")) { *out = sp_poly_shr(r, a); return 1; }
      /* n[i] and n[range]: a bit, or a bit field */
      if (!strcmp(name, "[]") && (fx_is_integer(a) || a.tag == SP_TAG_FLT || fx_is_range(a))) {
        *out = sp_poly_index_poly(r, a);
        return 1;
      }
    }
    /* str << other on a mutable String: the handle grows in place */
    if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_STRBUF && fx_is_string(a) &&
        (!strcmp(name, "<<") || !strcmp(name, "concat"))) {
      sp_String_append_bin((sp_String *)r.v.p, sp_poly_recv_s(a, name));
      *out = r;
      return 1;
    }
    if (r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_POLY_ARRAY &&
        (!strcmp(name, "<<") || !strcmp(name, "push"))) {
      sp_PolyArray_push((sp_PolyArray *)r.v.p, a);
      *out = r;
      return 1;
    }
    /* String and Symbol define their own === independently of ==. */
    if (!strcmp(name, "===") && (fx_is_string(r) || r.tag == SP_TAG_SYM)) {
      *out = sp_poly_eq_value(r, a, 0);
      return 1;
    }
    /* BasicObject#!= negates the result of the receiver's ==. */
    if (!strcmp(name, "!=") && fx_eq_reopened(r)) {
      *out = sp_box_bool(!sp_poly_truthy(fx_send(r, "==", 1, argv)));
      return 1;
    }
    /* <=>, ==, != and eql? of a receiver with a row of the table (Regexp,
       MatchData, Complex): the row, before the generic arm below */
    if (!strcmp(name, "<=>") || !strcmp(name, "==") || !strcmp(name, "!=") || !strcmp(name, "eql?")) {
      fx_bop_fn fn = fx_bop_find(r, name, 1, argv);
      if (fn) { *out = fn(r, argv); return 1; }
      /* != with no row of its own: the negation of the == row (MatchData) */
      if (!strcmp(name, "!=") && (fn = fx_bop_find(r, "==", 1, argv))) {
        *out = sp_box_bool(!sp_poly_truthy(fn(r, argv)));
        return 1;
      }
    }
    if (!strcmp(name, "<=>")) {
      /* a number asks the #coerce of an object, as its other operators do */
      sp_RbVal u;
      /* NaN is unordered, and an infinite Float asks infinite? first */
      if (r.tag == SP_TAG_FLT && isnan(r.v.f)) { *out = sp_box_nil(); return 1; }
      if (SP_POLY_INFINITE_CMP_P(r, a)) {
        sp_bool asked;
        sp_oint n = sp_poly_spaceship_infinite(r, a, &asked);
        if (asked) { *out = sp_box_oint(n); return 1; }
      }
      if (sp_poly_coerce_binop("<=>", r, a, &u)) { *out = u; return 1; }
      if (fx_is_array(r)) a = argv[0] = fx_to_ary_of(a);
      sp_bool comparable = FALSE;
      sp_int c = sp_poly_cmp(r, a, &comparable);
      /* Object#<=>: 0 for the same object or an == one, else nil; an Array has its own */
      if (comparable) *out = sp_box_int(c);
      else if (fx_is_array(r)) *out = sp_box_nil();
      else *out = sp_poly_truthy(sp_poly_eq_value(r, a, 0)) ? sp_box_int(0) : sp_box_nil();
      return 1;
    }
    if (!strcmp(name, "==") || !strcmp(name, "!=")) {
      int ne = name[0] == '!';
      /* A number asks the other operand for equality when the operand is not numeric. */
      if ((r.tag == SP_TAG_INT || r.tag == SP_TAG_FLT) && !sp_poly_tower_p(a) && !fx_is_fx_object(a) && fx_eq_reopened(a))
        *out = sp_box_bool(sp_poly_truthy(fx_send(a, "==", 1, &r)) != ne);
      else *out = sp_poly_eq_value(r, a, ne);
      return 1;
    }
    /* String#eql? is true only for another String. sp_poly_eql would call
       the == of an operand that has a to_str. */
    if (!strcmp(name, "eql?") && !fx_is_numeric_obj(r)) {
      *out = sp_box_bool((!fx_is_string(r) || fx_is_string(a)) && sp_poly_eql(r, a));
      return 1;
    }
    /* nil =~ x is nil */
    if (r.tag == SP_TAG_NIL && !strcmp(name, "=~")) { *out = sp_box_nil(); return 1; }
    if (!strcmp(name, "<") || !strcmp(name, "<=") || !strcmp(name, ">") || !strcmp(name, ">=")) {
      if (fx_is_string(r) && (fx_reopened_builtins || fx_singletons || fx_bsub_tail(r))) {
        const FxMethod *cmp = fx_find_method(fx_lookup_class(r), sp_sym_intern("<=>"));
        if (cmp && cmp->owner != L.object && fx_comparable(name, r, a, out)) return 1;
      }
      *out = sp_poly_relop_v(name, r, a);
      return 1;
    }
    if (fx_is_array(r) && !strcmp(name, "[]") && a.tag == SP_TAG_INT) {
      *out = sp_poly_arr_get(r, a.v.i);
      return 1;
    }
    if (fx_is_array(r) && !strcmp(name, "include?")) {
      *out = sp_box_bool(sp_PolyArray_include(sp_poly_to_poly_array(r), a));
      return 1;
    }
    /* the String-separator form, as codegen emits it (codegen_call_recv.c) */
    if (fx_is_string(r) && fx_is_string(a) && !strcmp(name, "split")) {
      sp_StrArray *parts = sp_str_split_drop_trailing(sp_poly_recv_s(r, name), sp_poly_recv_s(a, name));
      *out = fx_box_poly_arr(sp_box_nullable_obj((void *)parts, SP_BUILTIN_STR_ARRAY));
      return 1;
    }
    return 0;
  }
  /* n[i, len]: the bit field of len bits from bit i */
  if (argc == 2 && r.tag == SP_TAG_INT && !strcmp(name, "[]") && argv[0].tag == SP_TAG_INT &&
      argv[1].tag == SP_TAG_INT) {
    *out = sp_box_int(sp_int_bit_range(r.v.i, argv[0].v.i, argv[1].v.i));
    return 1;
  }
  if (argc == 2 && fx_is_array(r) && !strcmp(name, "[]=") && argv[0].tag == SP_TAG_INT) {
    sp_poly_arr_set(r, argv[0].v.i, argv[1]);
    *out = argv[1];
    return 1;
  }
  return 0;
}

/* what an instance of a subclass of Fiber takes from the Fiber in it (fiber.c) */
static const char *const fx_fibersub_names[] = { "resume", "transfer", "raise", "kill", "alive?", "storage", "storage=",
                                                 "blocking?", "backtrace", "inspect", "to_s", NULL };

/* Whether a builtin value answers a method, for respond_to?: a core
   method, a helper or a row of the generated table. It knows only the
   methods that Fluxpinel can call, so it answers false for a method of CRuby
   that Fluxpinel lacks. */
static int fx_builtin_responds(sp_RbVal r, const char *name) {
  if (fx_is_stat(r)) return fx_rs_instance("File::Stat", name);
  if (fx_is_numeric_obj(r))
    for (int i = 0; fx_numeric_names[i]; i++)
      if (!strcmp(name, fx_numeric_names[i])) return 1;
  /* an instance of a subclass of Thread::Queue (fiber.c) */
  if (fx_is_fx_object(r) && fx_class_by_id(r.cls_id)->qkind != 1 && fx_queue_kind(fx_class_of(r)) != 1) {
    int kind = fx_queue_kind(fx_class_of(r));
    if (kind >= 6) {
      if (!fx_native_own(name) && fx_builtin_responds(fx_queue_inner(r), name)) return 1;
    } else if (kind != 3 ? fx_native_hit(kind, name) && strcmp(name, "max") && strcmp(name, "max=")
                         : fx_native_hit(kind, name))
      return 1;
  }
  /* io/console on an IO (global.c), once it is required; winsize is a row
     of the generated table */
  if (fx_console_loaded && fx_is_io(r) && (!strcmp(name, "winsize=") || !strcmp(name, "raw") ||
                                           !strcmp(name, "raw!") || !strcmp(name, "noecho") ||
                                           !strcmp(name, "cooked") || !strcmp(name, "cooked!")))
    return 1;
  if (fx_is_io(r) && (!strcmp(name, "close_on_exec=") || !strcmp(name, "autoclose="))) return 1;   /* global.c */
  static const char *const any[] = { "!", "nil?", "to_s", "inspect", "==", "!=", "class", "is_a?", "kind_of?",
                                     "instance_of?", "respond_to?", "send", "__send__", "public_send", "frozen?",
                                     "freeze", "itself", NULL };
  static const char *const num[] = { "+", "-", "*", "/", "%", "**", "<", "<=", ">", ">=", "-@", NULL };
  static const char *const bits[] = { "&", "|", "^", "<<", ">>", "[]", NULL };
  /* and the methods of string.c */
  static const char *const str[] = { "+", "*", "%", "length", "size", "start_with?", "end_with?", "split", "dup",
                                     "clone", "-@", "dedup", "freeze", "frozen?", "to_i", "lines", "clear",
                                     "each_char", "each_byte", "each_line", "each_codepoint", "scrub!", "[]",
                                     "slice", "getbyte", "unpack", "unpack1", "index", "rindex", "byteindex",
                                     "byterindex", "partition", "rpartition", "chomp", "<<", "replace",
                                     "force_encoding", "encode", "between?", "clamp", "center", "ljust", "rjust",
                                     "setbyte", "insert", "[]=", "bytesplice", "slice!", "count", "delete",
                                     "squeeze", "append_as_bytes", "concat", "prepend", "upcase!", "downcase!",
                                     "capitalize!", "swapcase!", "strip!", "lstrip!", "rstrip!", "chomp!", "chop!",
                                     "squeeze!", "tr!", "tr_s!", "delete!", "delete_prefix!", "delete_suffix!",
                                     "succ!", "next!", "reverse!", NULL };
  /* and the methods of array.c */
  static const char *const ary[] = { "length", "size", "first", "last", "include?", "[]", "[]=", "<<", "push", "+",
                                     "empty?", "to_ary", "entries", "pop", "shift", "uniq", "flatten", "minmax",
                                     "transpose", "tally", "sort!", "compact!", "flatten!", "slice", "at",
                                     "member?", "index", "find_index", "rindex", "sample", "replace", "intersect?",
                                     "|", "&", "assoc", "rassoc", "delete", "fetch", "fill", "append", "unshift",
                                     "prepend", "insert", "concat", "union", "intersection", "difference", "dig",
                                     "values_at", "zip", "product", NULL };
  /* the Enumerable methods of iter.c, and the methods of hash.c */
  static const char *const enm[] = { "each", "each_with_index", "each_with_object", "map", "collect", "flat_map",
                                     "select", "filter", "reject", "filter_map", "find", "detect", "count", "any?",
                                     "all?", "none?", "one?", "inject", "reduce", "sum", "min_by", "max_by",
                                     "sort_by", "sort", "min", "max", "partition", "group_by", "to_h", "to_a",
                                     "take_while", "drop_while", "each_slice", "each_cons", "reverse_each", NULL };
  static const char *const hsh[] = { "[]", "[]=", "store", "key?", "has_key?", "include?", "member?", "fetch",
                                     "delete", "keys", "values", "size", "length", "empty?", "each_pair",
                                     "each_key", "each_value", "merge", "merge!", "update", "transform_values",
                                     "transform_keys", "dig", "default", "invert", "key", "compact", NULL };
  const char *const *lists[6] = { any, NULL, NULL, NULL, NULL, NULL };
  int nl = 1;
  if (fx_is_integer(r) || r.tag == SP_TAG_FLT) lists[nl++] = num;
  if (fx_is_integer(r)) lists[nl++] = bits;
  if (fx_is_string(r)) lists[nl++] = str;
  if (fx_is_array(r)) lists[nl++] = ary;
  if (fx_is_array(r) || fx_is_range(r) || fx_is_hash(r)) lists[nl++] = enm;
  if (fx_is_hash(r)) lists[nl++] = hsh;
  if (fx_is_binding(r) && fx_binding_responds(name)) return 1;
  if (fx_is_location(r) && fx_location_responds(name)) return 1;
  if (fx_ostruct_responds(r, name)) return 1;
  for (int l = 0; l < nl; l++)
    for (int i = 0; lists[l][i]; i++)
      if (!strcmp(lists[l][i], name)) return 1;
  for (size_t i = 0; i < sizeof fx_poly_helpers / sizeof fx_poly_helpers[0]; i++)
    if (!strcmp(fx_poly_helpers[i].name, name)) return 1;
  const char *fam, *var;
  fx_kind_of(r, &fam, &var);
  if (!fam) return 0;
  /* one family for each exception: its rows hold StopIteration's result, KeyError's key */
  if (!strcmp(fam, "exception") && (fx_rs_exc_responds(r, name) || fx_rs_exc_listed(r))) return fx_rs_exc_responds(r, name);
  int n;
  const FxBop **rows = fx_bop_rows(name, &n);
  for (int i = 0; i < n; i++)
    if (!strcmp(rows[i]->recv, fam) && !strcmp(rows[i]->variant, var) && fx_bop_row_on(rows[i])) return 1;
  return 0;
}

/* FX_TRACE_MISSING=1 reports each method that Fluxpinel cannot find, before
   it raises NoMethodError. The oracle (tools/oracle.rb) reads the report
   to tell a gap of Fluxpinel from a NoMethodError that the program expects.
   The owner ends with its separator: "Array#" for an instance method,
   "Array." for a method of the class Array. */
static void fx_trace_missing(const char *owner, const char *name, int argc) {
  static int on = -1;
  if (on < 0) { const char *e = getenv("FX_TRACE_MISSING"); on = e && *e && *e != '0'; }
  if (on) fprintf(stderr, "fluxpinel: missing builtin %s%s/%d\n", owner, name, argc);
}

/* A call on a receiver. A method that the program defines comes first: on
   a Fluxpinel object, on a class (a class method), or on a reopened builtin
   class. A top-level def is a private method of Object, so an explicit
   receiver does not reach it. */
static sp_RbVal fx_send(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv) {
  return fx_send_b(recv, name, argc, argv, NULL);
}

/* The names that fx_fast_call answers, as Symbols. */
static struct {
  int ready;
  sp_sym add, sub, mul, div, mod, lt, le, gt, ge, eq, ne, eqq, band, bor, bxor, shl, shr, aref, aset, push, size,
    length, pop, shift, evenp, oddp, zerop;
} fx_ops;

/* The kinds of receiver of fx_fast_call, with the names that it answers
   for each. A bit of fx_fast_off (1 << the index of the kind) is set while
   the program answers a name of the kind in place of the builtin method. */
enum { FX_FAST_INT = 1, FX_FAST_FLT = 2, FX_FAST_SYM = 4, FX_FAST_ARY = 8, FX_FAST_HASH = 16, FX_FAST_STR = 32,
       FX_FAST_KINDS = 6, FX_FAST_NAMES = 22 };
static const struct {
  const char *cls;
  const char *names[FX_FAST_NAMES];
} fx_fast_kinds[FX_FAST_KINDS] = {
  { "Integer", { "[]", "==", "===", "+", "-", "&", "|", "^", "<<", ">>", "<", "<=", ">", ">=", "!=", "*", "/", "%",
                 "even?", "odd?", "zero?" } },
  { "Float", { "+", "-", "*", "/", "<", "<=", ">", ">=" } },
  { "Symbol", { "==", "===" } },
  { "Array", { "size", "length", "[]", "[]=", "<<", "pop", "shift" } },
  { "Hash", { "[]" } },
  { "String", { "<<" } },
};
static sp_sym fx_fast_syms[FX_FAST_KINDS][FX_FAST_NAMES];
static int fx_fast_off;

static SP_NOINLINE SP_COLD void fx_ops_init(void) {
  fx_ops.add = sp_sym_intern("+");
  fx_ops.sub = sp_sym_intern("-");
  fx_ops.mul = sp_sym_intern("*");
  fx_ops.div = sp_sym_intern("/");
  fx_ops.mod = sp_sym_intern("%");
  fx_ops.lt = sp_sym_intern("<");
  fx_ops.le = sp_sym_intern("<=");
  fx_ops.gt = sp_sym_intern(">");
  fx_ops.ge = sp_sym_intern(">=");
  fx_ops.eq = sp_sym_intern("==");
  fx_ops.ne = sp_sym_intern("!=");
  fx_ops.band = sp_sym_intern("&");
  fx_ops.bor = sp_sym_intern("|");
  fx_ops.bxor = sp_sym_intern("^");
  fx_ops.shl = sp_sym_intern("<<");
  fx_ops.shr = sp_sym_intern(">>");
  fx_ops.aref = sp_sym_intern("[]");
  fx_ops.aset = sp_sym_intern("[]=");
  fx_ops.eqq = sp_sym_intern("===");
  fx_ops.push = sp_sym_intern("<<");
  fx_ops.size = sp_sym_intern("size");
  fx_ops.length = sp_sym_intern("length");
  fx_ops.pop = sp_sym_intern("pop");
  fx_ops.shift = sp_sym_intern("shift");
  fx_ops.evenp = sp_sym_intern("even?");
  fx_ops.oddp = sp_sym_intern("odd?");
  fx_ops.zerop = sp_sym_intern("zero?");
  for (int k = 0; k < FX_FAST_KINDS; k++)
    for (int i = 0; fx_fast_kinds[k].names[i]; i++) fx_fast_syms[k][i] = sp_sym_intern(fx_fast_kinds[k].names[i]);
  fx_ops.ready = 1;
}

/* Whether name is a name that fx_fast_call answers for a kind of receiver. */
static int fx_fast_name(sp_sym name) {
  if (SP_UNLIKELY(!fx_ops.ready)) fx_ops_init();
  for (int k = 0; k < FX_FAST_KINDS; k++)
    for (int i = 0; fx_fast_kinds[k].names[i]; i++)
      if (fx_fast_syms[k][i] == name) return 1;
  return 0;
}

/* Sets fx_fast_off from the methods of the program. A kind is off when the
   lookup of fx_send_v gives one of its names to the program: a method that
   the builtin method of the class does not shadow (fx_builtin_shadows), or
   an undef. */
static SP_NOINLINE SP_COLD void fx_fast_recheck(void) {
  fx_fast_dirty = 0;
  fx_fast_off = 0;
  for (int k = 0; k < FX_FAST_KINDS; k++) {
    const char *cls = fx_fast_kinds[k].cls;
    const FxClass *c = fx_builtin(cls);
    for (int i = 0; fx_fast_kinds[k].names[i]; i++) {
      sp_sym s = fx_fast_syms[k][i];
      const FxMethod *m = fx_find_method(c, s);
      if (m && (m->owner == L.object ||
                (m->owner->is_module && !fx_method_before(c, m) && fx_rs_own_of(cls, fx_fast_kinds[k].names[i]))))
        m = NULL;
      if (m || fx_undef_in(c, s, 0)) {
        fx_fast_off |= 1 << k;
        break;
      }
    }
  }
}

/* Whether fx_fast_call answers for the Array, Hash or String r, of the kind
   bit: a value with a singleton class can have its own [], << or size. */
static inline int fx_fast_obj(sp_RbVal r, int bit) {
  return !(fx_fast_off & bit) && !(SP_UNLIKELY(fx_fast_singletons) && fx_singleton_of(r, 0));
}

static inline int fx_plain_array(sp_RbVal r) {
  return r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_POLY_ARRAY && r.v.p && r.v.p != fx_lp.key &&
         !fx_fast_dirty && fx_fast_obj(r, FX_FAST_ARY) && !fx_bsub_tail(r) && fx_kernel_bsub(r) < 0;
}

/* The commonest calls, answered before the name walks the chain of
   fx_builtin_call:
   - the operators of two Integers or two Floats, and Integer#[]
   - == and === of two Symbols
   - Array#[] and #[]= with an Integer index, Array#<<, size, length, pop and shift
   - Hash#[]
   - String#<< with a String
   A call passes the name as a Symbol. The answers are the ones of that
   chain. Answers 0 for any other call, and for the calls of a kind of
   receiver whose names the program answers (fx_fast_off). */
static int fx_fast_call(sp_RbVal r, sp_sym s, int argc, sp_RbVal *argv, sp_RbVal *out) {
  /* an instance of a subclass of Array, Hash or String can have its own [], << or size */
  if (argc > 2 || fx_bsub_tail(r) || fx_kernel_bsub(r) >= 0) return 0;
  if (SP_UNLIKELY(!fx_ops.ready)) fx_ops_init();
  if (SP_UNLIKELY(fx_fast_dirty)) fx_fast_recheck();
  if (argc == 0) {
    if (r.tag == SP_TAG_INT && !(fx_fast_off & FX_FAST_INT)) {
      if (s == fx_ops.evenp) { *out = sp_box_bool((r.v.i & 1) == 0); return 1; }
      if (s == fx_ops.oddp) { *out = sp_box_bool(r.v.i & 1); return 1; }
      if (s == fx_ops.zerop) { *out = sp_box_bool(r.v.i == 0); return 1; }
    }
    if ((s == fx_ops.size || s == fx_ops.length) && r.tag == SP_TAG_OBJ && sp_poly_is_array_kind(r.cls_id) &&
        r.v.p && fx_fast_obj(r, FX_FAST_ARY)) {
      if (SP_UNLIKELY(r.v.p == fx_lp.key)) fx_load_path_touch();
      *out = sp_box_int(sp_poly_length(r));
      return 1;
    }
    if ((s == fx_ops.pop || s == fx_ops.shift) && r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_POLY_ARRAY &&
        r.v.p && fx_fast_obj(r, FX_FAST_ARY) && !sp_gc_is_frozen(r.v.p) && !sp_poly_array_frozen(r)) {
      if (SP_UNLIKELY(r.v.p == fx_lp.key)) fx_load_path_touch();
      *out = s == fx_ops.pop ? sp_poly_pop(r) : sp_poly_shift(r);
      return 1;
    }
    return 0;
  }
  sp_RbVal a = argv[0];
  if (argc == 1 && r.tag == SP_TAG_INT && a.tag == SP_TAG_INT) {
    if (fx_fast_off & FX_FAST_INT) return 0;
    sp_int x = r.v.i, y = a.v.i;
    if (s == fx_ops.aref) { *out = sp_box_int(sp_int_bit(x, y)); return 1; }
    if (s == fx_ops.eq || s == fx_ops.eqq) { *out = sp_box_bool(x == y); return 1; }
    if (s == fx_ops.add) { *out = sp_poly_add(r, a); return 1; }
    if (s == fx_ops.sub) { *out = sp_poly_sub(r, a); return 1; }
    if (s == fx_ops.band) { *out = sp_box_int(x & y); return 1; }
    if (s == fx_ops.bor) { *out = sp_box_int(x | y); return 1; }
    if (s == fx_ops.bxor) { *out = sp_box_int(x ^ y); return 1; }
    if (s == fx_ops.shl) { *out = sp_poly_shl(r, a); return 1; }
    if (s == fx_ops.shr) { *out = sp_poly_shr(r, a); return 1; }
    if (s == fx_ops.lt) { *out = sp_box_bool(x < y); return 1; }
    if (s == fx_ops.le) { *out = sp_box_bool(x <= y); return 1; }
    if (s == fx_ops.gt) { *out = sp_box_bool(x > y); return 1; }
    if (s == fx_ops.ge) { *out = sp_box_bool(x >= y); return 1; }
    if (s == fx_ops.ne) { *out = sp_box_bool(x != y); return 1; }
    if (s == fx_ops.mul) { *out = sp_poly_mul(r, a); return 1; }
    /* by 0: the call that makes a record, as the backtrace has Integer#/ */
    if (y == 0) return 0;
    if (s == fx_ops.div) { *out = sp_poly_div(r, a); return 1; }
    if (s == fx_ops.mod) { *out = sp_poly_mod(r, a); return 1; }
    return 0;
  }
  if (argc == 1 && r.tag == SP_TAG_FLT && a.tag == SP_TAG_FLT) {
    if (fx_fast_off & FX_FAST_FLT) return 0;
    sp_float x = r.v.f, y = a.v.f;
    if (s == fx_ops.add) { *out = sp_box_float(x + y); return 1; }
    if (s == fx_ops.sub) { *out = sp_box_float(x - y); return 1; }
    if (s == fx_ops.mul) { *out = sp_box_float(x * y); return 1; }
    if (s == fx_ops.div) { *out = sp_box_float(x / y); return 1; }
    if (s == fx_ops.lt) { *out = sp_box_bool(x < y); return 1; }
    if (s == fx_ops.le) { *out = sp_box_bool(x <= y); return 1; }
    if (s == fx_ops.gt) { *out = sp_box_bool(x > y); return 1; }
    if (s == fx_ops.ge) { *out = sp_box_bool(x >= y); return 1; }
    return 0;
  }
  if (argc == 1 && r.tag == SP_TAG_SYM && a.tag == SP_TAG_SYM && (s == fx_ops.eq || s == fx_ops.eqq)) {
    if (fx_fast_off & FX_FAST_SYM) return 0;
    *out = sp_box_bool(r.v.i == a.v.i);
    return 1;
  }
  if (r.tag != SP_TAG_OBJ || !r.v.p) return 0;
  if (r.cls_id == SP_BUILTIN_STRBUF && argc == 1 && s == fx_ops.shl &&
      a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_STRBUF && a.v.p && !fx_bsub_tail(a) && fx_fast_obj(r, FX_FAST_STR)) {
    if (sp_String_is_frozen((sp_String *)r.v.p)) sp_raise_frozen_str(sp_String_cstr((sp_String *)r.v.p));
    *out = sp_poly_str_shl_builtin(r, a);
    return 1;
  }
  if (sp_poly_is_array_kind(r.cls_id)) {
    if (!fx_fast_obj(r, FX_FAST_ARY)) return 0;
    if (SP_UNLIKELY(r.v.p == fx_lp.key)) fx_load_path_touch();
    if (a.tag == SP_TAG_INT && argc == 1 && s == fx_ops.aref) { *out = sp_poly_arr_get_hash(r, a.v.i); return 1; }
    if (a.tag == SP_TAG_INT && argc == 2 && s == fx_ops.aset) {
      sp_poly_arr_set(r, a.v.i, argv[1]);
      *out = argv[1];
      return 1;
    }
    /* a frozen Array takes the chain, which raises */
    if (argc == 1 && s == fx_ops.push && r.cls_id == SP_BUILTIN_POLY_ARRAY && !sp_gc_is_frozen(r.v.p)) {
      sp_PolyArray_push((sp_PolyArray *)r.v.p, a);
      *out = r;
      return 1;
    }
    return 0;
  }
  if (argc == 1 && s == fx_ops.aref && r.cls_id == SP_BUILTIN_POLY_POLY_HASH && fx_fast_obj(r, FX_FAST_HASH)) {
    *out = sp_PolyPolyHash_get((sp_PolyPolyHash *)r.v.p, a);
    return 1;
  }
  return 0;
}

/* v === s through fx_fast_call, for a when clause. */
static int fx_fast_eqq(sp_RbVal v, sp_RbVal s, sp_RbVal *out) {
  if (SP_UNLIKELY(!fx_ops.ready)) fx_ops_init();
  return fx_fast_call(v, fx_ops.eqq, 1, &s, out);
}

/* The builtin methods of a value, without the methods of the program:
   for a call, and for super from a method of the program. A builtin
   method that takes a block is one of fx_iter; Fluxpinel stops at any other
   one, since the generated wrappers would drop the block. */
/* The methods of String that take a String argument by to_str: an object
   of the program with a to_str stands for its String there, as CRuby's
   implicit conversion. The functions of the runtime for a boxed receiver
   convert in some of them (include?, index) and not in others (+, <<,
   concat), where spinel emits the conversion at the call. */
static int fx_str_takes_to_str(const char *name) {
  static const char *const names[] = {
    "+", "<<", "concat", "prepend", "replace", "insert", "sub", "sub!", "gsub", "gsub!", "split", "scan",
    "partition", "rpartition", "index", "rindex", "byteindex", "byterindex",
    "include?", "delete", "delete!", "count", "squeeze", "squeeze!", "tr", "tr!", "tr_s", "tr_s!", "center",
    "ljust", "rjust", "casecmp", "casecmp?", "chomp", "chomp!", "delete_prefix", "delete_prefix!",
    "delete_suffix", "delete_suffix!", "unpack", "unpack1", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

/* The String that the to_str of the object v answers, or v itself for a
   class with no to_str; an answer that is no String is CRuby's TypeError. */
static sp_RbVal fx_to_str_arg(sp_RbVal v) {
  FxMethod *m = fx_find_method(fx_lookup_class(v), sp_sym_intern("to_str"));
  if (!m) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal s = fx_invoke(m, v, 0, NULL);
  SP_GC_ROOT_RBVAL(s);
  if (!fx_is_string(s)) (void)sp_obj_to_str_answer(s, sp_poly_class_name(v));
  return s;
}

/* The block of gsub, sub or scan on an instance of a subclass of String: the call runs on a plain copy, and a
   change of the instance that the block made is CRuby's "string modified". */
typedef struct { const FxBlock *inner; sp_RbVal recv, plain; } FxStrGuard;

static sp_RbVal fx_strsub_guard_step(void *ctx, int argc, sp_RbVal *argv) {
  FxStrGuard *g = (FxStrGuard *)ctx;
  sp_RbVal r = fx_yield(g->inner, argc, argv);
  if (L.ctl != FX_CTL_NONE) return r;
  const char *a = sp_String_cstr((sp_String *)g->recv.v.p), *b = sp_String_cstr((sp_String *)g->plain.v.p);
  if (sp_str_byte_len(a) != sp_str_byte_len(b) || strcmp(a, b)) sp_raise_cls("RuntimeError", "string modified");
  return r;
}

static int fx_object_fallback_ok(sp_RbVal recv, const char *name);

static int fx_builtin_call_2(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out);

/* The methods of a Range and of an Integer that take a count or an index
   by to_int, where the functions of the runtime take an Integer only. */
static int fx_takes_to_int(sp_RbVal recv, const char *name) {
  if (recv.tag == SP_TAG_INT) return !strcmp(name, "[]");
  if (recv.tag != SP_TAG_OBJ || !(recv.cls_id == SP_BUILTIN_RANGE || recv.cls_id == SP_BUILTIN_FLOAT_RANGE ||
                                  recv.cls_id == SP_BUILTIN_STR_RANGE))
    return 0;
  static const char *const names[] = { "first", "last", "take", "drop", "min", "max", "each_slice", "each_cons", NULL };
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  return 0;
}

static int fx_enumerable_name(const char *name);

/* min and max with no argument and no block, where CRuby asks the new
   element (`v <=> best`): of an Array literal and of Enumerable. Array#min
   and Array#max ask the extreme so far (sp_poly_min, sp_poly_max). */
static int fx_newest_extreme(sp_RbVal a, const char *name, int argc, const FxBlock *blk, sp_RbVal *out) {
  if (argc || blk || (strcmp(name, "min") && strcmp(name, "max"))) return 0;
  if (a.tag != SP_TAG_OBJ || a.cls_id != SP_BUILTIN_POLY_ARRAY || !a.v.p) return 0;
  *out = sp_PolyArray_minmax_lit((sp_PolyArray *)a.v.p, name[1] == 'a');
  return 1;
}
/* A method of Enumerable over a, the Array of the elements. */
static sp_RbVal fx_send_items(sp_RbVal a, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  sp_RbVal out;
  if (!argc && !blk && !strcmp(name, "minmax") && a.tag == SP_TAG_OBJ && a.cls_id == SP_BUILTIN_POLY_ARRAY && a.v.p)
    return sp_box_poly_array(sp_PolyArray_minmax_enum((sp_PolyArray *)a.v.p));
  return fx_newest_extreme(a, name, argc, blk, &out) ? out : fx_send_b(a, name, argc, argv, blk);
}

/* A method of Enumerable with no block, on an Enumerator that no builtin
   of Fluxpinel takes it for: the Array of the elements takes it. */
static int fx_enum_via_array(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  static const char *const names[] = { "max", "min", "minmax", "sort", "tally", "uniq", "zip", "drop", "none?",
                                       "one?", "all?", "any?", "reverse_each", NULL };
  if (recv.tag != SP_TAG_OBJ || recv.cls_id != SP_BUILTIN_ENUMERATOR || !recv.v.p) return 0;
  int i = 0;
  while (names[i] && strcmp(name, names[i])) i++;
  if (!names[i]) return 0;
  SP_GC_ROOT_RBVAL(recv);
  /* a predicate can stop early, so one of an Enumerator with no size
     stays a gap; the other methods read each element in CRuby too */
  if (name[strlen(name) - 1] == '?' && !fx_is_integer(fx_send(recv, "size", 0, NULL))) return 0;
  sp_RbVal a = fx_send(recv, "to_a", 0, NULL);
  SP_GC_ROOT_RBVAL(a);
  if (!fx_is_array(a)) return 0;
  *out = fx_send_items(a, name, argc, argv, NULL);
  return 1;
}

/* slice_before, slice_after, slice_when and chunk_while on an Enumerable
   receiver: check Enumerable membership before validating arguments so
   non-Enumerable receivers raise NoMethodError. */
static int fx_enum_slice(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (strcmp(name, "slice_before") && strcmp(name, "slice_after") && strcmp(name, "slice_when") &&
      strcmp(name, "chunk_while"))
    return 0;
  if (!fx_is_a(recv, fx_builtin("Enumerable"))) return 0;
  return fx_slice_enum(recv, name, argc, argv, blk, out);
}

/* Enumerable#zip with no element asks each operand for each, where Array#zip,
   which takes the elements, does not. The operands are asked here and the
   answer is given here, so that each is converted once. */
static int fx_zip_empty(sp_int n, int argc, sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  if (n) return 0;
  for (int i = 0; i < argc; i++) {
    sp_RbVal o = fx_to_ary_of(argv[i]);
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (fx_is_array(o)) continue;
    SP_GC_ROOT_RBVAL(o);
    /* (a respond_to? of the program is asked with the name alone, as rb_respond_to asks it) */
    sp_RbVal each = sp_box_sym(sp_sym_intern("each"));
    FxMethod *rt = fx_find_hook(o, "respond_to?");
    int has = sp_poly_truthy(rt ? fx_invoke(rt, o, 1, &each) : fx_respond_to(o, each, sp_box_bool(0)));
    if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
    if (!has) sp_raise_cls("TypeError", sp_sprintf("wrong argument type %s (must respond to :each)", sp_poly_class_name(o)));
  }
  *out = blk ? sp_box_nil() : sp_box_poly_array(sp_PolyArray_new());
  return 1;
}

/* zip on a Hash, a Range with an end or an Enumerator: the Array of the
   elements takes it. */
static int fx_zip_via_array(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            sp_RbVal *out) {
  if (strcmp(name, "zip") || fx_is_array(recv)) return 0;
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal a;
  if (fx_is_range(recv) ||
      (recv.tag == SP_TAG_OBJ && recv.v.p &&
       (recv.cls_id == SP_BUILTIN_STR_RANGE || recv.cls_id == SP_BUILTIN_OBJ_RANGE))) {
    if (fx_send(recv, "end", 0, NULL).tag == SP_TAG_NIL) return 0;
    a = fx_send(recv, "to_a", 0, NULL);
  } else if (fx_is_hash(recv) || (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_ENUMERATOR && recv.v.p)) {
    a = fx_send(recv, "to_a", 0, NULL);
  } else {
    return 0;
  }
  SP_GC_ROOT_RBVAL(a);
  if (!fx_is_array(a)) return 0;
  if (fx_zip_empty(sp_poly_length(a), argc, argv, blk, out)) return 1;
  *out = fx_send_b(a, name, argc, argv, blk);
  return 1;
}

/* A method of Enumerable with a block, on a receiver that no builtin of
   Fluxpinel takes it for: the Array of the elements takes it. The receiver
   is a Hash, a Range with an end or an Enumerator of a known finite size;
   another one stays a gap, as its to_a may not end. The methods that
   answer their receiver answer it here too. */
static int fx_block_via_array(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                              sp_RbVal *out) {
  static const char *const self_names[] = { "each_entry", "each_slice", "each_cons", "each_with_index",
                                            "reverse_each", NULL };
  /* with_object is each_with_object of an Enumerator */
  int with_object = recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_ENUMERATOR && !strcmp(name, "with_object");
  if (!with_object && !fx_enumerable_name(name)) return 0;
  if (fx_is_array(recv)) return 0;
  /* (an Enumerator of these would be over the Array, not over recv) */
  if (!blk && argc == 0 && fx_blockless_name(name)) return 0;
  SP_GC_ROOT_RBVAL(recv);
  if (fx_is_range(recv) || (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_STR_RANGE && recv.v.p)) {
    if (fx_send(recv, "end", 0, NULL).tag == SP_TAG_NIL) return 0;
  } else if (recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_ENUMERATOR && recv.v.p) {
    sp_RbVal size = fx_send(recv, "size", 0, NULL);
    if (!fx_is_integer(size)) return 0;
  } else if (!fx_is_hash(recv)) {
    return 0;
  }
  sp_RbVal a = fx_send(recv, "to_a", 0, NULL);
  SP_GC_ROOT_RBVAL(a);
  if (!fx_is_array(a)) return 0;
  *out = fx_send_b(a, with_object ? "each_with_object" : name, argc, argv, blk);
  for (int i = 0; self_names[i]; i++)
    if (!strcmp(name, self_names[i])) { *out = recv; break; }
  return 1;
}

static int fx_block_ignored(sp_RbVal recv, const char *name);
/* Whether a builtin method does not read the block of the call, as in
   CRuby: the call goes on as one with no block. count, index, find_index
   and rindex read their argument and not the block. */
static int fx_block_unused(sp_RbVal recv, const char *name, int argc) {
  static const char *const names[] = {
    "start_with?", "end_with?",
    "push", "append", "unshift", "prepend", "concat", "slice", "[]", "clear", "replace", "eql?", "equal?",
    "to_a", "entries", "first", "last", "key", "receiver", "upcase", "downcase", "capitalize", "swapcase", "upcase!",
    "downcase!", "capitalize!", "swapcase!", "strip!", "lstrip!", "rstrip!", "casecmp", "casecmp?", "size",
    "length", "puts", "print", "write", "printf", "putc", NULL
  };
  static const char *const with_arg[] = { "count", "index", "find_index", "rindex", NULL };
  (void)recv;
  for (int i = 0; names[i]; i++)
    if (!strcmp(name, names[i])) return 1;
  if (argc >= 1)
    for (int i = 0; with_arg[i]; i++)
      if (!strcmp(name, with_arg[i])) return 1;
  return 0;
}

/* A builtin call. A String receiver first gets the String of each
   argument that is an object of the program with a to_str, and a count
   or an index of a Range or an Integer converts by its to_int. */
static sp_RbVal fx_index_end(sp_RbVal v);
static int fx_builtin_call_1(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out) {
  if ((argc == 1 || argc == 2) && fx_is_fx_object(argv[0]) && fx_takes_to_int(recv, name)) {
    sp_RbVal conv[2] = { sp_box_int(sp_poly_arg_int_chk(argv[0])), argc == 2 ? argv[1] : sp_box_nil() };
    return fx_builtin_call_2(recv, name, argc, conv, blk, out);
  }
  int objs = 0;
  if (argc >= 1 && argc <= 4 && fx_is_string(recv))
    for (int i = 0; i < argc; i++) objs |= fx_is_fx_object(argv[i]);
  if (!objs || !fx_str_takes_to_str(name)) return fx_builtin_call_2(recv, name, argc, argv, blk, out);
  if (fx_re_is_subst(name) && (argc == 2 || (argc == 1 && blk))) return fx_re_subst_objs(recv, name, argc, argv, blk, out);
  int chars = !strcmp(name, "index") || !strcmp(name, "rindex");
  int bytes = !strcmp(name, "byteindex") || !strcmp(name, "byterindex");
  /* (a search takes one or two arguments: a third is an ArgumentError
     before to_str or to_int is called; the builtin path, given the
     unconverted pattern, would answer NoMethodError) */
  if ((chars || bytes) && argc > 2)
    sp_raise_cls("ArgumentError", sp_sprintf("wrong number of arguments (given %d, expected 1..2)", argc));
  SP_GC_SAVE();   /* the roots of conv go at the return */
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal conv[4];
  for (int i = 0; i < argc; i++) {
    conv[i] = argv[i];
    _sp_gc_root_push((void **)((uintptr_t)&conv[i] | (uintptr_t)1));
  }
  /* (only the pattern of a search takes to_str; the offset converts by
     its to_int) */
  for (int i = 0; i < argc; i++) {
    if (!fx_is_fx_object(conv[i])) continue;
    if (chars && i > 0) {
      /* (a negative offset counts from the length before to_int, which
         can change the String: CRuby's String#index and #rindex) */
      sp_int slen = sp_str_length(sp_poly_arg_str_chk(recv));
      sp_int pos = fx_index_end(conv[i]).v.i;
      if (pos < 0 && (pos += slen) < 0) {
        /* (a Regexp search before the start clears $~) */
        if (conv[0].tag == SP_TAG_OBJ && conv[0].cls_id == SP_BUILTIN_REGEX) sp_re_clear_last_match();
        *out = sp_box_nil();
        return 1;
      }
      conv[i] = sp_box_int(pos);
      continue;
    }
    conv[i] = bytes && i > 0 ? fx_index_end(conv[i]) : fx_to_str_arg(conv[i]);
  }
  return fx_builtin_call_2(recv, name, argc, conv, blk, out);
}

static int fx_builtin_call_2(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                               sp_RbVal *out) {
  /* IO#printf and StringIO#printf: Kernel#printf to the receiver, which
     needs a format */
  if (!blk && !strcmp(name, "printf")) {
    int is_io = recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_IO;
    if (!is_io && fx_is_native_obj(recv))
      for (const FxClass *c = fx_class_of(recv); c && !is_io; c = c->super)
        is_io = !strcmp(c->name, "StringIO");
    if (is_io) {
      if (argc == 0) sp_raise_cls("ArgumentError", "too few arguments");
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      sp_PolyArray_push(a, recv);
      for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
      return fx_kernel(name, (int)a->len, a->data, out);
    }
  }
  if (fx_singleton_core(recv, name, argc, argv, blk, out)) return 1;
  /* An instance of a subclass of String: to_s and to_str are a plain
     String of its bytes, as CRuby's String#to_s. The comparisons of the
     runtime read the class of the receiver, and take an instance for an
     object of the program, so they run on that plain String. */
  /* A String block call on an instance of a subclass of String runs on a plain String of its bytes. The methods that
     answer the receiver answer the instance. Kernel/Object/BasicObject block methods (tap, then, instance_eval,
     define_singleton_method, ...) stay on the instance itself so self and yielded values keep the subclass. gsub and
     scan raise when the block changes the receiver. */
  if (blk && fx_strsub_of(recv) && fx_rs_own_of("String", name)) {
    size_t nl = strlen(name);
    if (name[nl - 1] != '!') {
      int self_ret = !strcmp(name, "each_line") || !strcmp(name, "each_char") || !strcmp(name, "each_byte") ||
                     !strcmp(name, "each_codepoint") || !strcmp(name, "each_grapheme_cluster") || !strcmp(name, "upto") ||
                     !strcmp(name, "scan") || !strcmp(name, "chars") || !strcmp(name, "bytes") || !strcmp(name, "lines") ||
                     !strcmp(name, "codepoints") || !strcmp(name, "grapheme_clusters") || !strcmp(name, "split");
      int guard = !strcmp(name, "gsub") || !strcmp(name, "scan");
      sp_RbVal plain = sp_box_str_new(sp_str_dup(sp_String_cstr((sp_String *)recv.v.p)));
      SP_GC_ROOT_RBVAL(plain);
      FxStrGuard g = { .inner = blk, .recv = recv, .plain = plain };
      FxBlock gb = { .cfn = fx_strsub_guard_step, .ctx = &g, .lambda = blk->lambda };
      if (fx_builtin_call_1(plain, name, argc, argv, guard ? &gb : blk, out)) {
        if (self_ret && L.ctl == FX_CTL_NONE) *out = recv;
        return 1;
      }
    }
  }
  if (!blk && fx_strsub_of(recv)) {
    int to_s = argc == 0 && (!strcmp(name, "to_s") || !strcmp(name, "to_str"));
    int cmp = argc == 1 && (!strcmp(name, "==") || !strcmp(name, "!=") || !strcmp(name, "eql?") ||
                            !strcmp(name, "===") || !strcmp(name, "<=>"));
    if (to_s || cmp) {
      sp_RbVal plain = sp_box_str_new(sp_str_dup(sp_String_cstr((sp_String *)recv.v.p)));
      if (to_s) { *out = plain; return 1; }
      SP_GC_ROOT_RBVAL(plain);
      return fx_builtin_call_1(plain, name, argc, argv, blk, out);
    }
  }
  /* dup and clone of an instance of a subclass of Array or Hash keep its
     class; to_a and to_h are a plain Array or Hash of its elements; merge
     and compact of a Hash answer an instance of the class, as in CRuby */
  if (!blk && fx_hashsub_of(recv) && ((!strcmp(name, "merge") && argc >= 1) || (!strcmp(name, "compact") && argc == 0))) {
    SP_GC_ROOT_RBVAL(recv);
    sp_RbVal plain = fx_hash_box(fx_hash_dup((sp_PolyPolyHash *)recv.v.p));
    SP_GC_ROOT_RBVAL(plain);
    sp_RbVal r = fx_send(plain, name, argc, argv);
    SP_GC_ROOT_RBVAL(r);
    /* the entries of the result, the ivars of the receiver */
    sp_RbVal obj = fx_bsub_like(recv);
    SP_GC_ROOT_RBVAL(obj);
    fx_hashsub_fill(obj, r);
    *out = obj;
    return 1;
  }
  /* dup and clone of an instance of a class of the kernel under Array, Hash
     or String: the runtime's, which copies the object of the kernel */
  if (!blk && argc == 0 && (!strcmp(name, "dup") || !strcmp(name, "clone")) && fx_kernel_bsub(recv) >= 0) {
    SP_GC_ROOT_RBVAL(recv);
    sp_RbVal cp;
    FX_UNLOCKED_ROOT(cp = name[0] == 'd' ? sp_poly_dup(recv, 0) : sp_poly_clone_freeze(recv, -1), SP_GC_ROOT_RBVAL(cp));
    if (name[0] == 'c') fx_singleton_copy(recv, cp);
    *out = cp;
    return 1;
  }
  if (!blk && fx_bsub_tail(recv)) {
    int ckw = argc == 1 && fx_timesub_of(recv) && !strcmp(name, "clone") && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash;
    if (argc == ckw && (!strcmp(name, "dup") || !strcmp(name, "clone"))) {
      *out = fx_bsub_copy_kw(recv, name[0] == 'c', ckw ? argv[0] : sp_box_nil());
      return 1;
    }
    if (argc == 0 && !strcmp(name, "to_h") && fx_hashsub_of(recv)) {
      *out = fx_hash_box(fx_hash_dup((sp_PolyPolyHash *)recv.v.p));
      return 1;
    }
    if (argc == 0 && !strcmp(name, "to_a") && fx_arysub_of(recv)) {
      SP_GC_ROOT_RBVAL(recv);
      sp_PolyArray *a = sp_PolyArray_new();
      SP_GC_ROOT(a);
      sp_int n = sp_poly_length(recv);
      for (sp_int i = 0; i < n; i++) sp_PolyArray_push(a, sp_poly_arr_get(recv, i));
      *out = sp_box_poly_array(a);
      return 1;
    }
  }
  if (fx_eval_block(recv, name, argc, argv, blk, out)) return 1;
  if (fx_record_first(recv, name, argc, argv, blk, out)) return 1;
  if (fx_enum_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_env_core(recv, name, argc, argv, blk, out)) return 1;
  if (!fx_data_enum_to_h(recv, name) && fx_record_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_is_rt_proc(recv)) {
    /* a Proc that compiled code made answers through its Proc of the walker */
    sp_RbVal pr = fx_proc_in(recv);
    SP_GC_ROOT_RBVAL(pr);
    if (fx_proc_core(pr, name, argc, argv, blk, out)) return 1;
  }
  /* Symbol#to_proc: the lambda that &:sym passes */
  if (recv.tag == SP_TAG_SYM && argc == 0 && !blk && !strcmp(name, "to_proc")) {
    FxBlock b = { .sym = (sp_sym)recv.v.i, .lambda = 1 };
    *out = fx_block_proc(&b);
    return 1;
  }
  /* Symbol#encoding: US-ASCII for a Symbol of ASCII bytes, UTF-8 for one
     with other bytes, as CRuby answers (a Symbol of the runtime keeps no
     encoding of its own) */
  if (recv.tag == SP_TAG_SYM && argc == 0 && !blk && !strcmp(name, "encoding")) {
    int ascii = 1;
    for (const unsigned char *p = (const unsigned char *)sp_sym_to_s((sp_sym)recv.v.i); *p; p++)
      if (*p >= 0x80) { ascii = 0; break; }
    *out = ascii ? sp_encoding_find(sp_box_str_fresh("US-ASCII")) : sp_box_encoding(sp_encoding_utf8());
    return 1;
  }
  if (fx_is_method_value(recv) && fx_method_value_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_is_binding(recv) && fx_binding_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_is_location(recv) && fx_location_core(recv, name, argc, argv, blk, out)) return 1;
  if (!blk && fx_range_core(recv, name, argc, argv, out)) return 1;
  if (fx_hash_core(recv, name, argc, argv, blk, out)) return 1;
  if (!blk && fx_array_hash(recv, name, argc, out)) return 1;
  /* Array#to_a: the Array itself (spinel types it away, with no wrapper) */
  if (!blk && argc == 0 && fx_is_array(recv) && !strcmp(name, "to_a")) { *out = recv; return 1; }
  /* Array#join: to_s of each element, and a nested Array joined in turn */
  if (!blk && argc <= 1 && fx_is_array(recv) && !strcmp(name, "join")) {
    const char *sep = argc && argv[0].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[0]) : "";
    SP_GC_ROOT_STR(sep);
    *out = sp_box_str_new(sp_poly_join(recv, sep));
    return 1;
  }
  if (fx_array_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_exc_core(recv, name, argc, argv, out)) return 1;
  if (fx_re_call(recv, name, argc, argv, blk, out)) return 1;
  if (fx_string_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_fiber_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_io_console(recv, name, argc, argv, blk, out)) return 1;
  if (!blk && fx_io_core(recv, name, argc, argv, out)) return 1;
  if (fx_dir_core(recv, name, argc, argv, blk, out)) return 1;
  if (fx_argf_core(recv, name, argc, argv, blk, out)) return 1;
  if (!blk && fx_time_core(recv, name, argc, argv, out)) return 1;
  if (!blk && fx_random_core(recv, name, argc, argv, out)) return 1;
  if (!blk && fx_addrinfo_core(recv, name, argc, out)) return 1;
  if (!blk && fx_process_status_core(recv, name, argc, out)) return 1;
  if (fx_ostruct_core(recv, name, argc, argv, blk, out)) return 1;
  if (!blk && fx_ostruct_member(recv, name, argc, argv, out)) return 1;
  /* to_enum and enum_for of any value; a block is the size */
  if (!strcmp(name, "to_enum") || !strcmp(name, "enum_for")) { *out = fx_to_enum_b(recv, argc, argv, blk); return 1; }
  if (!blk && fx_complex_core(recv, name, argc, argv, out)) return 1;
  if (!blk && fx_to_c(recv, name, argc, out)) return 1;
  if (!blk && fx_encoding_core(recv, name, argc, argv, out)) return 1;
  if (fx_iter(recv, name, argc, argv, blk, out)) return 1;
  /* a value with no singleton class of its own: nil, true and false take
     the method in their class, and any other raises TypeError */
  if (!strcmp(name, "define_singleton_method") && (blk ? argc == 1 : argc == 2)) {
    *out = fx_define_proc_method(fx_extend_target(recv), 0, FX_VIS_PUBLIC, argc, argv, blk);
    return 1;
  }
  if (blk) {
    if (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send")) return 0;
    /* a method that does not read its block, by the table of CRuby's */
    if (fx_block_ignored(recv, name)) {
      if (recv.tag != SP_TAG_CLASS) return fx_builtin_call_1(recv, name, argc, argv, NULL, out);
      if (fx_class_core(NULL, recv, name, argc, argv, NULL, out)) return 1;
      return fx_builtin_call_1(recv, name, argc, argv, NULL, out);
    }
    if (fx_prelude_call(recv, name, argc, argv, blk, out)) return 1;
    /* a method of no builtin, with a hook that takes it */
    if (!fx_object_method_name(name) && fx_find_hook(recv, "method_missing")) return 0;
    /* a method that CRuby does not give the receiver either: the caller
       goes on as for a call with no block (a top-level def, else
       NoMethodError) */
    if (!fx_rs_known(recv, name)) return 0;
    /* a method of Object (a top-level def) that no builtin of the receiver
       has: fx_send_v finds it after this call, unless the receiver or its
       class has undefined the name */
    if (fx_object_fallback_ok(recv, name) &&
        fx_find_method(L.object, fx_name_sym(name)))
      return 0;
    /* a private method of Kernel that the receiver has no public method
       for: the caller knows whether the call can reach it (fx_send_v) */
    if (fx_kernel_private(name) && fx_rs_lacks(recv, name)) return 0;
    /* the module function Kernel.fork */
    if (argc == 0 && !strcmp(name, "fork")) { *out = fx_fork(blk); return 1; }
    /* min(n), max(n), min_by(n) and max_by(n) with a block: a value that
       is no Array goes by its to_a, and min and max of an Array take the
       ends of its sort by the block */
    if (argc == 1 && (!strcmp(name, "min") || !strcmp(name, "max") || !strcmp(name, "min_by") || !strcmp(name, "max_by"))) {
      int by = name[3] == '_';
      /* a count of 0 answers before any walk, as CRuby does */
      if (argv[0].tag == SP_TAG_INT && argv[0].v.i == 0) { *out = sp_box_poly_array(sp_PolyArray_new()); return 1; }
      if (!fx_is_array(recv)) {
        sp_RbVal a = fx_send(recv, "to_a", 0, NULL);
        SP_GC_ROOT_RBVAL(a);
        if (fx_is_array(a)) { *out = fx_send_b(a, name, argc, argv, blk); return 1; }
      } else if (!by) {
        sp_int n = sp_poly_arg_int_chk(argv[0]);
        if (n < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative size (%lld)", (long long)n));
        if (n == 0) { *out = sp_box_poly_array(sp_PolyArray_new()); return 1; }
        /* max: the sort of the reverse, reversed, so that equal elements
           keep their order */
        int max = name[1] == 'a';
        sp_RbVal s = max ? fx_send(recv, "reverse", 0, NULL) : recv;
        SP_GC_ROOT_RBVAL(s);
        s = fx_send_b(s, "sort", 0, NULL, blk);
        /* a break or a return of the block is on its way out */
        if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
        if (max) s = fx_send(s, "reverse", 0, NULL);
        sp_RbVal cnt = sp_box_int(n);
        *out = fx_send(s, "first", 1, &cnt);
        return 1;
      }
    }
    /* first(n) and take(n) end the walk after n elements, with no call of the block */
    if (!strcmp(name, "first") || !strcmp(name, "take")) return fx_builtin_call_1(recv, name, argc, argv, NULL, out);
    if (fx_enum_slice(recv, name, argc, argv, blk, out)) return 1;
    if (fx_zip_via_array(recv, name, argc, argv, blk, out)) return 1;
    if (fx_block_via_array(recv, name, argc, argv, blk, out)) return 1;
    /* a method that does not read its block: the call with no block */
    if (fx_block_unused(recv, name, argc)) return fx_builtin_call_1(recv, name, argc, argv, NULL, out);
    fx_gap(sp_sprintf("block for the builtin %s#%s", sp_poly_class_name(recv), name));
  }
  if (fx_timesub_of(recv) && !fx_timesub_of(recv)->inited && fx_rs_own_of("Time", name))
    fx_timesub_check(recv);
  /* an operator that an object has only through its method_missing: the caller asks the hook */
  if (argc == 1 && fx_is_fx_object(recv) && !isalpha((unsigned char)name[0]) && strcmp(name, "==") && strcmp(name, "!=") &&
      !fx_rs_known(recv, name) && fx_find_hook(recv, "method_missing"))
    return 0;
  /* the core methods and the helpers call one sp_poly_* function of the
     runtime, as a wrapper does: no shadow (fx_trace_shadow) */
  if (fx_core(recv, name, argc, argv, out)) { fx_bop_mark(); return 1; }
  if (fx_poly_helper(recv, name, argc, argv, out)) { fx_bop_mark(); return 1; }
  fx_bop_fn fn = fx_bop_find(recv, name, argc, argv);
  if (fn) { *out = fn(recv, argv); fx_bop_mark(); return 1; }
  if (fx_enum_slice(recv, name, argc, argv, NULL, out)) return 1;
  if (fx_zip_via_array(recv, name, argc, argv, NULL, out)) return 1;
  if (fx_enum_via_array(recv, name, argc, argv, out)) return 1;
  return fx_object_core(recv, name, argc, argv, out);
}

/* fx_builtin_call_1, with the shadow trace: a call with no block that a
   hand-written method answered, while a row of the generated table fits
   it. (A wrapper drops the block, so a call with one is no shadow.) */
/* An end of a Range that a String or an Array takes as an index: nil, an
   Integer, or the Integer that to_int of the value answers, as CRuby
   converts it (TypeError for a value with no to_int). */
static sp_RbVal fx_index_end(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL || v.tag == SP_TAG_INT) return v;
  /* a Bignum converts when the word holds it (-2**63), else is CRuby's
     RangeError, by itself or from to_int */
  if (v.tag == SP_TAG_BIGINT) return sp_box_int(sp_poly_arg_int_chk(v));
  if (!sp_poly_truthy(fx_respond_to(v, sp_box_sym(sp_sym_intern("to_int")), sp_box_bool(1))))
    sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Integer", fx_class_of(v)->name));
  sp_RbVal n = fx_send(v, "to_int", 0, NULL);
  if (n.tag == SP_TAG_BIGINT) return sp_box_int(sp_poly_arg_int_chk(n));
  if (n.tag != SP_TAG_INT)
    sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer (%s#to_int gives %s)", fx_class_of(v)->name,
                                         fx_class_of(v)->name, fx_class_of(n)->name));
  return n;
}

/* Whether the method of a String or of an Array takes a Range of indexes. */
static int fx_takes_index_range(sp_RbVal recv, const char *name) {
  if (!fx_is_string(recv) && !fx_is_array(recv)) return 0;
  return !strcmp(name, "[]") || !strcmp(name, "slice") || !strcmp(name, "byteslice") || !strcmp(name, "[]=") ||
         !strcmp(name, "slice!");
}

static int fx_builtin_call_0(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
static int fx_is_orange(sp_RbVal r);   /* iter.c */

/* A Range of objects as an index of a String or of an Array (`s[a..b]`,
   byteslice): the ends convert by to_int first, in the order of the ends,
   and the method takes the Range of Integers, as CRuby reads the ends
   before the receiver. */
static int fx_builtin_call_h(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
/* Whether a builtin method passes the mark of kept keywords on (fx_flagged_kw):
   the calls that CRuby's VM makes itself do, a method written in C does not. */
static int fx_passes_kept(sp_RbVal recv, const char *name) {
  if (!strcmp(name, "send") || !strcmp(name, "__send__")) return 1;
  if (!strcmp(name, "new")) return fx_class_value(recv) != NULL;
  return recv.tag == SP_TAG_OBJ && recv.cls_id == SP_BUILTIN_PROC &&
         (!strcmp(name, "call") || !strcmp(name, "()") || !strcmp(name, "yield") || !strcmp(name, "===") ||
          !strcmp(name, "[]"));
}
static int fx_builtin_call_k(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out);
/* A builtin method of $LOAD_PATH. Its block, or a == of its argument, can run
   compiled code while the method changes the Array. */
static SP_COLD SP_NOINLINE int fx_load_path_call(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv,
                                                 const FxBlock *blk, sp_RbVal *out) {
  const void *const kept = fx_flagged_kw;
  if (kept && !fx_passes_kept(recv, name)) fx_flagged_kw = NULL;
  fx_load_path_touch();
  const size_t nl = strlen(name);
  const int place = nl && (name[nl - 1] == '!' || !strcmp(name, "delete") || !strcmp(name, "delete_if") ||
                           !strcmp(name, "keep_if") || !strcmp(name, "fill"));
  const int in = place && !fx_lp.in;
  if (place && fx_lp.in && fx_lp.in != fx_fs()) fx_lp.loose = 1;   /* (one of another Fiber or Thread is under way) */
  if (in) {
    fx_lp.in_at = __builtin_frame_address(0);
    fx_lp.in = fx_fs();
  }
  const int r = fx_builtin_call_k(recv, name, argc, argv, blk, out);
  if (!r) fx_flagged_kw = kept;
  if (in) fx_lp.in = NULL;
  if (r && (place || !strcmp(name, "to_enum") || !strcmp(name, "enum_for")) && out->tag == SP_TAG_OBJ &&
      out->cls_id == SP_BUILTIN_ENUMERATOR) fx_lp.loose = 1;
  fx_lp.touched = 1;
  return r;
}
static int fx_builtin_call(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                           sp_RbVal *out) {
  const void *const kept = fx_flagged_kw;
  if (SP_UNLIKELY(fx_lp.own != NULL)) {
    if (recv.v.p == fx_lp.key) return fx_load_path_call(recv, name, argc, argv, blk, out);
    for (int i = 0; i < argc; i++)
      if (argv[i].v.p == fx_lp.key) fx_load_path_touch();
  }
  const void *const none = L.kwnone;
  if (SP_LIKELY(!kept && !none) || fx_passes_kept(recv, name)) return fx_builtin_call_k(recv, name, argc, argv, blk, out);
  fx_flagged_kw = NULL;
  L.kwnone = NULL;
  if (fx_builtin_call_k(recv, name, argc, argv, blk, out)) return 1;
  fx_flagged_kw = kept;   /* (no such builtin method: method_missing gets the mark) */
  L.kwnone = none;
  return 0;
}
static int fx_builtin_call_k(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  /* (a File::Stat has the methods of a stream in the table of the runtime) */
  if (SP_UNLIKELY(fx_is_stat(recv)) && !fx_rs_instance("File::Stat", name)) return 0;
  const int ckw = argc == 1 && !strcmp(name, "clone") && fx_is_hash(argv[0]) && argv[0].v.p == L.kwhash;
  if (argc != ckw || (blk && !fx_block_ignored(recv, name)) || (strcmp(name, "dup") && strcmp(name, "clone")) ||
      !(fx_is_array(recv) || fx_is_hash(recv) || fx_is_string(recv) || fx_is_md(recv) || fx_is_plain_time(recv)))
    return fx_builtin_call_h(recv, name, argc, argv, blk, out);
  /* the copy of an Array, a Hash, a String, a MatchData or a Time runs the initialize_dup or initialize_clone of the
     program, else its initialize_copy, as dup and clone of an object of the program do; clone keeps the singleton
     methods and the frozen flag, which freeze: sets or clears */
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal fz = ckw ? fx_clone_kwargs(argv[0]) : sp_box_nil();
  /* (the frozen flag and the freezing are the builtin's: a subclass that overrides frozen? or freeze changes neither) */
  sp_RbVal tmp = sp_box_nil();
  int was_frozen = 0;
  if (name[0] == 'c' && fz.tag == SP_TAG_NIL && fx_builtin_call_0(recv, "frozen?", 0, NULL, NULL, &tmp))
    was_frozen = sp_poly_truthy(tmp);
  const int refreeze = name[0] == 'c' && (fz.tag == SP_TAG_NIL ? was_frozen : fz.v.b);
  if (!fx_builtin_call_h(recv, "dup", 0, NULL, NULL, out)) return 0;
  SP_GC_ROOT_RBVAL(*out);
  if (name[0] == 'c') fx_singleton_copy(recv, *out);
  FxClass *lk = fx_lookup_class(*out);
  const char *hook = name[0] == 'd' ? "initialize_dup" : "initialize_clone";
  /* (an undefined hook of a MatchData or a Time is sent too: NoMethodError, as for an instance of a subclass) */
  const int ptime = fx_is_plain_time(recv), undefs = ptime || fx_is_md(recv);
  if (ptime) fx_time_fresh_add(*out);
  if (fx_find_method(lk, sp_sym_intern(hook)) || (undefs && fx_undef_in(lk, sp_sym_intern(hook), 0))) {
    sp_RbVal av[2] = { recv, ckw ? argv[0] : sp_box_nil() };
    if (fz.tag != SP_TAG_NIL) L.kwhash = argv[0].v.p;
    fx_send(*out, hook, fz.tag != SP_TAG_NIL ? 2 : 1, av);
  } else if (fx_find_method(lk, sp_sym_intern("initialize_copy")) || (undefs && fx_undef_in(lk, sp_sym_intern("initialize_copy"), 0))) {
    fx_send(*out, "initialize_copy", 1, &recv);
  }
  if (refreeze) fx_builtin_call_0(*out, "freeze", 0, NULL, NULL, &tmp);
  return 1;
}
static int fx_builtin_call_h(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  int ranged = 0;
  if (fx_is_fx_object(recv) && fx_class_by_id(recv.cls_id)->qkind != 1 && fx_queue_delegate(recv, name, argc, argv, blk, out))
    return 1;
  /* byteslice takes an offset or a length of the program by to_int too */
  int offsets = fx_is_string(recv) && !strcmp(name, "byteslice");
  if (argc > 0 && fx_takes_index_range(recv, name))
    for (int i = 0; i < argc; i++) ranged |= fx_is_orange(argv[i]) || (offsets && fx_is_fx_object(argv[i]));
  if (!ranged) return fx_builtin_call_0(recv, name, argc, argv, blk, out);
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(recv);
  /* A String with one Range (`s[a..b]`, byteslice(a..b)): CRuby reads the
     length of the receiver before the ends convert (rb_range_beg_len), so
     an end whose to_int changes the receiver does not move the slice. The
     ends convert here against that length, and the method takes the
     offset and the count. */
  if (argc == 1 && fx_is_string(recv) && fx_is_orange(argv[0]) && strcmp(name, "[]=") && strcmp(name, "slice!")) {
    sp_RbVal rng = argv[0];
    SP_GC_ROOT_RBVAL(rng);
    sp_RbVal lenv = fx_send(recv, !strcmp(name, "byteslice") ? "bytesize" : "length", 0, NULL);
    sp_int len = lenv.v.i;
    sp_RbVal lo = fx_index_end(((const sp_ObjRange *)rng.v.p)->first);
    sp_RbVal hi = fx_index_end(((const sp_ObjRange *)rng.v.p)->last);
    sp_int beg = lo.tag == SP_TAG_NIL ? 0 : lo.v.i, end = hi.tag == SP_TAG_NIL ? -1 : hi.v.i;
    int excl = hi.tag != SP_TAG_NIL && ((const sp_ObjRange *)rng.v.p)->excl != 0;
    if (beg < 0) beg += len;
    if (beg < 0 || beg > len) { *out = sp_box_nil(); return 1; }
    if (end < 0) end += len;
    if (!excl) end++;
    if (end > len) end = len;
    sp_RbVal two[2] = { sp_box_int(beg), sp_box_int(end > beg ? end - beg : 0) };
    return fx_builtin_call_0(recv, name, 2, two, blk, out);
  }
  sp_RbVal args[argc];
  for (int i = 0; i < argc; i++) {
    args[i] = argv[i];
    SP_GC_ROOT_RBVAL(args[i]);
  }
  for (int i = 0; i < argc; i++) {
    if (offsets && fx_is_fx_object(args[i])) { args[i] = fx_index_end(args[i]); continue; }
    if (!fx_is_orange(args[i])) continue;
    sp_RbVal lo = fx_index_end(((const sp_ObjRange *)args[i].v.p)->first);
    SP_GC_ROOT_RBVAL(lo);
    sp_RbVal hi = fx_index_end(((const sp_ObjRange *)args[i].v.p)->last);
    args[i] = fx_range_make(lo, hi, ((const sp_ObjRange *)args[i].v.p)->excl != 0, 0, NULL);
  }
  return fx_builtin_call_0(recv, name, argc, args, blk, out);
}

static int fx_builtin_call_0(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                             sp_RbVal *out) {
  FxFrameStack *s = fx_bop_fs();
  if (!s) return fx_builtin_call_1(recv, name, argc, argv, blk, out);
  int depth = ++s->bop_depth;
  s->bop_answered = 0;   /* the mark of the call before, at the same depth, goes */
  int r = fx_builtin_call_1(recv, name, argc, argv, blk, out);
  if (r && !blk && s->bop_answered != depth) fx_trace_shadow(recv, name, argc, argv);
  s->bop_depth = depth - 1;
  /* dup and clone of a builtin value, and Hash#merge (a dup that takes
     the other entries): the copy takes the ivars that the map of the
     runtime keeps for the receiver */
  if (r && recv.tag == SP_TAG_OBJ && (name[0] == 'd' || name[0] == 'c' || name[0] == 'm') &&
      (!strcmp(name, "dup") || !strcmp(name, "clone") || !strcmp(name, "merge")))
    sp_bivar_copy(recv, *out);
  return r;
}

/* The same, with the block of the call. */
static sp_RbVal fx_send_b(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk) {
  return fx_send_v(recv, name, argc, argv, blk, 0, NULL);
}

/* Whether a builtin method of the receiver r has the name in CRuby, by
   the modules ahead of Object: Kernel, Comparable and Enumerable. A miss
   of such a name is a gap of Fluxpinel, which a top-level def must not
   take. */
/* Whether name is a method of Enumerable in CRuby. */
static int fx_enumerable_name(const char *name) {
  static const char *const enumerable[] = {
    "all?", "any?", "chain", "chunk", "chunk_while", "collect", "collect_concat", "compact", "count", "cycle",
    "detect", "drop", "drop_while", "each_cons", "each_entry", "each_slice", "each_with_index",
    "each_with_object", "entries", "filter", "filter_map", "find", "find_all", "find_index", "first", "flat_map",
    "grep", "grep_v", "group_by", "include?", "inject", "lazy", "map", "max", "max_by", "member?", "min",
    "min_by", "minmax", "minmax_by", "none?", "one?", "partition", "reduce", "reject", "reverse_each", "select",
    "slice_after", "slice_before", "slice_when", "sort", "sort_by", "sum", "take", "take_while", "tally", "to_a",
    "to_h", "to_set", "uniq", "zip", NULL
  };
  for (int i = 0; enumerable[i]; i++) if (!strcmp(name, enumerable[i])) return 1;
  return 0;
}

static int fx_builtin_module_name(sp_RbVal r, const char *name) {
  static const char *const comparable[] = { "between?", "clamp", "<", "<=", ">", ">=", "==", NULL };
  if (fx_object_method_name(name)) return 1;
  for (int i = 0; comparable[i]; i++)
    if (!strcmp(name, comparable[i])) return fx_is_a(r, fx_builtin("Comparable"));
  if (fx_enumerable_name(name)) return fx_is_a(r, fx_builtin("Enumerable"));
  return 0;
}

/* Whether a method of Object (a top-level def) can answer name on recv
   after the builtin methods: not on a program object (which fx_find_method
   already looked up), not when recv has a builtin method of the name in
   CRuby (or is a builtin class with no responds row), and not for a method
   of Kernel, Comparable or Enumerable that Fluxpinel may lack. */
static int fx_object_fallback_ok(sp_RbVal recv, const char *name) {
  if (fx_is_fx_object(recv) || fx_builtin_module_name(recv, name)) return 0;
  if (recv.tag == SP_TAG_CLASS) {
    FxClass *rc = fx_class_value(recv);
    if (rc && rc->cls_id < FX_CLS_BASE && (!fx_rs_has_row(rc->name) || fx_rs_responds(recv, name))) return 0;
  }
  return !fx_rs_responds(recv, name);
}

/* Why a call with check (fx_send_v) cannot reach m, or 0 when it can. */
static int fx_vis_denied(const FxMethod *m, int check, const sp_RbVal *caller) {
  if (!check || m->vis == FX_VIS_PUBLIC) return 0;
  if (m->vis == FX_VIS_PRIVATE) return FX_MISS_PRIVATE;
  if (check != 1 || !caller) return FX_MISS_PROTECTED;
  /* a protected class method (protected under class << self): the caller
     is the class that defines it or a class under that one, whose
     singleton class is under the one of the owner; a class that extends the
     module does not reach it */
  if (fx_table_get(&m->owner->smethods, m->name) == m) {
    if (caller->tag == SP_TAG_CLASS)
      for (const FxClass *k = fx_class_value(*caller); k; k = k->super)
        if (k == m->owner) return 0;
    return FX_MISS_PROTECTED;
  }
  if (fx_is_a(*caller, m->owner)) return 0;
  return FX_MISS_PROTECTED;
}

/* A call that cannot reach the method for the reason why goes to the
   method_missing hook, as in CRuby, else raises. */
static sp_RbVal fx_denied(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk, int why) {
  sp_RbVal out;
  if (fx_method_missing(recv, name, argc, argv, blk, why, &out)) return out;
  fx_no_method_args(recv, name, argc, argv, why);
}

/* The same, with the visibility of the method. check is 0 for a call
   that reaches any method (send, a call from the runtime), 1 for a call
   with a receiver, from *caller, and 2 for public_send. */
/* The builtin class of the receiver of a builtin method, for its entry in
   the backtrace (fx_bt_builtin_enter), or NULL for a call that CRuby
   shows no frame for or that reads the frames itself: a call of a Proc or
   a Method, send and its kin, the eval family, new. *singleton is set for
   a method of a builtin class itself (File.open). The name lives on: a
   literal, or the name of a class. */
static const char *fx_bt_builtin_cls(sp_RbVal recv, const char *name, int *singleton) {
  static const char *const skip[] = { "send", "__send__", "public_send", "method_missing", "respond_to?",
                                      "instance_eval", "instance_exec", "class_eval", "module_eval", "class_exec",
                                      "module_exec", "new", "allocate", "binding", "define_method", NULL };
  /* this runs at each builtin call of the walker: the first letter tells
     most names from the list, and the tag and the class id tell the class
     with no read of the value */
  switch (name[0]) {
  case 's': case '_': case 'p': case 'm': case 'r': case 'i': case 'c': case 'n': case 'a': case 'b': case 'd':
    for (int i = 0; skip[i]; i++)
      if (!strcmp(name, skip[i])) return NULL;
  }
  switch (recv.tag) {
  case SP_TAG_INT: return "Integer";
  case SP_TAG_FLT: return "Float";
  case SP_TAG_SYM: return "Symbol";
  case SP_TAG_NIL: return "NilClass";
  case SP_TAG_CLASS: {
    const FxClass *k = fx_class_value(recv);
    if (!k || k->cls_id >= FX_CLS_BASE || k->anon) return NULL;
    *singleton = 1;
    return k->name;
  }
  case SP_TAG_OBJ:
    /* an instance of a subclass of Array, Hash or String has the class id
       of its builtin class, which owns the builtin method */
    switch (recv.cls_id) {
    case SP_BUILTIN_POLY_ARRAY: return "Array";
    case SP_BUILTIN_POLY_POLY_HASH: return "Hash";
    case SP_BUILTIN_STRBUF: return "String";
    case SP_BUILTIN_EXCEPTION: return "Exception";
    case SP_BUILTIN_PROC: case SP_BUILTIN_METHOD: return NULL;
    }
    if (recv.cls_id >= FX_CLS_BASE) return "Object";
    if (fx_is_binding(recv) || fx_is_location(recv)) return NULL;
    break;
  }
  return sp_poly_class_name(recv);
}

static sp_RbVal fx_send_v(sp_RbVal recv, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                            int check, const sp_RbVal *caller) {
  sp_RbVal out;
  FxMethod *m = NULL;
  if (fx_is_fx_object(recv)) {
    m = fx_find_method(fx_lookup_class(recv), fx_name_sym(name));
  } else if (recv.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(recv);
    m = k ? fx_find_smethod(k, fx_name_sym(name)) : NULL;
    if (!m && k && k->is_module &&
        (!strcmp(name, "append_features") || !strcmp(name, "prepend_features") || !strcmp(name, "extend_object"))) {
      /* the builtin feature methods are private, and an undef hides them */
      if (fx_undef_hides(recv, fx_name_sym(name))) fx_no_method(recv, name, FX_MISS_METHOD);
      if (check) return fx_denied(recv, name, argc, argv, blk, FX_MISS_PRIVATE);
    }
    /* the builtin const_added is private too */
    int hidden;
    if (!m && k && check && !strcmp(name, "const_added") && !fx_const_added_hook(k, &hidden) && !hidden)
      return fx_denied(recv, name, argc, argv, blk, FX_MISS_PRIVATE);
    /* inherited and its kin are private and do nothing, unless the program
       defines or undefines one in Class or Module */
    if (!m && k && fx_class_hook_name(k, name) && !fx_find_hook(recv, name) && !fx_undef_hides(recv, fx_name_sym(name))) {
      if (check) return fx_denied(recv, name, argc, argv, blk, FX_MISS_PRIVATE);
      if (argc != 1) fx_arity_error(argc, 1, 0, 0);
      return sp_box_nil();
    }
    if (!m) {
      /* a method of a builtin class itself is in the backtrace too */
      int singleton = 0;
      /* a singleton or reopened undef of the name hides the builtin method of Class too */
      if (fx_undef_hides(recv, fx_name_sym(name)) ||
          (fx_undef_in(fx_class_of(recv), fx_name_sym(name), 0) && fx_rs_instance("Class", name))) {
        if (fx_method_missing(recv, name, argc, argv, blk, FX_MISS_METHOD, &out)) return out;
        fx_no_method_args(recv, name, argc, argv, FX_MISS_METHOD);
      }
      const char *cls = caller ? fx_bt_builtin_cls(recv, name, &singleton) : NULL;
      int d __attribute__((cleanup(fx_bt_builtin_exit))) = cls ? fx_bt_builtin_enter(cls, name, singleton) : -1;
      if (fx_class_core(NULL, recv, name, argc, argv, blk, &out)) return out;
      /* a method of a reopened Class or Module, unless a singleton undef hides it; one of Object comes after
         the builtin methods, below, and so does one of Kernel or
         BasicObject for a name that Module or Class has itself */
      m = fx_undef_hides(recv, fx_name_sym(name)) ? NULL : fx_find_method(fx_lookup_class(recv), fx_name_sym(name));
      if (m && (m->owner == L.object ||
                ((!strcmp(m->owner->name, "Kernel") || !strcmp(m->owner->name, "BasicObject")) &&
                 (fx_rs_instance("Module", name) || fx_rs_instance("Class", name))))) m = NULL;
    }
  } else if (fx_is_kernel_object(recv)) {
    /* an object of the kernel: the methods of its class are the rows of
       the table of --ext-class (host.c), before the builtin methods */
    m = fx_find_method(fx_lookup_class(recv), fx_name_sym(name));
  } else if (fx_reopened_builtins || fx_is_exc(recv) || fx_bsub_tail(recv) || fx_kernel_bsub(recv) >= 0 ||
             fx_singleton_of(recv, 0)) {
    /* a reopened builtin class, an exception of a class of the program, an
       instance of a subclass of Array or Hash, or a value with a singleton
       class */
    m = fx_find_method(fx_lookup_class(recv), fx_name_sym(name));
    if (m && (m->owner == L.object || fx_builtin_shadows(recv, m, name))) m = NULL;
  }
  if (m) {
    int why = fx_vis_denied(m, check, caller);
    if (why) return fx_denied(recv, name, argc, argv, blk, why);
    return fx_invoke_b(m, recv, argc, argv, blk);
  }
  /* an undef of the name hides the builtin method too */
  if (fx_undef_hides(recv, fx_name_sym(name))) {
    if (fx_method_missing(recv, name, argc, argv, blk, FX_MISS_METHOD, &out)) return out;
    fx_no_method_args(recv, name, argc, argv, FX_MISS_METHOD);
  }
  /* A send can reach the private initializer, including one that takes a block. */
  if (!check && !strcmp(name, "initialize") && fx_has_builtin_initialize(recv))
    return fx_builtin_initialize(recv, argc, argv, blk);
  /* an instance of a subclass of BasicObject has no builtin method of
     Kernel or Object: method_missing, or a NoMethodError */
  if (fx_basic_only(recv, name)) {
    if (fx_method_missing(recv, name, argc, argv, blk, FX_MISS_METHOD, &out)) return out;
    fx_no_method_args(recv, name, argc, argv, FX_MISS_METHOD);
  }
  /* a call of the walker (caller): the builtin method is in the backtrace
     while it runs */
  if (caller) {
    int singleton = 0;
    const char *cls = fx_bt_builtin_cls(recv, name, &singleton);
    int d __attribute__((cleanup(fx_bt_builtin_exit))) = cls ? fx_bt_builtin_enter(cls, name, singleton) : -1;
    /* a method of Enumerable with a block walks the each of the receiver,
       which CRuby shows above it (`Array#each` above `Enumerable#inject`) */
    if (cls && blk && !singleton && !strcmp(fx_rs_owner(cls, name), "Enumerable")) fx_bt_builtin_enter(cls, "each", 0);
    if (fx_builtin_call(recv, name, argc, argv, blk, &out)) return out;
  } else if (fx_builtin_call(recv, name, argc, argv, blk, &out)) {
    return out;
  }
  if ((!argc || blk) && (!strcmp(name, "send") || !strcmp(name, "__send__") || !strcmp(name, "public_send"))) {
    if (!argc) sp_raise_cls("ArgumentError", "no method name given");
    if (name[0] == 'p') fx_flagged_kw = L.kwnone = NULL;   /* (fx_passes_kept) */
    return fx_send_v(recv, fx_name_arg(argv[0]), argc - 1, argv + 1, blk, name[0] == 'p' ? 2 : 0, NULL);
  }
  /* a method of Object (a top-level def) after the builtin methods of
     the receiver, which come first in its ancestors; a builtin class can
     have a class method of the name that Fluxpinel lacks (Time.at) */
  if (fx_object_fallback_ok(recv, name) &&
      (m = fx_find_method(L.object, fx_name_sym(name))) && m->kind != FX_M_UNDEF) {
    if (recv.tag == SP_TAG_CLASS && fx_undef_in(fx_class_of(recv), fx_name_sym(name), 0)) {
      if (fx_method_missing(recv, name, argc, argv, blk, FX_MISS_METHOD, &out)) return out;
      fx_no_method(recv, name, FX_MISS_METHOD);
    }
    int why = fx_vis_denied(m, check, caller);
    if (why) return fx_denied(recv, name, argc, argv, blk, why);
    return fx_invoke_b(m, recv, argc, argv, blk);
  }
  /* a private method of Kernel, on a receiver whose class has no public
     builtin of the name in CRuby (fx_rs_lacks); on any other one, the miss
     is a gap of Fluxpinel (File.open, Array#select) */
  int plain = recv.tag == SP_TAG_INT || recv.tag == SP_TAG_FLT || recv.tag == SP_TAG_NIL || recv.tag == SP_TAG_BOOL ||
              (fx_is_fx_object(recv) && !fx_is_native_obj(recv) && !fx_record_of(fx_class_of(recv)));
  int priv = fx_kernel_private(name) && (plain || fx_rs_lacks(recv, name));
  if (check && priv) return fx_denied(recv, name, argc, argv, blk, FX_MISS_PRIVATE);
  /* fork { }: the self of any method of the program (an instance, a
     class, a module, a Struct) reaches it, and a send does */
  if (blk && priv && argc == 0 && !strcmp(name, "fork")) return fx_fork(blk);
  if (blk && priv && !strcmp(name, "open")) return fx_kernel_open(argc, argv, blk);
  /* the methods of Kernel that take the block of the call, by a send or on self: a def of the program in
     Object comes first */
  const int with_blk = !check && priv && (!strcmp(name, "loop") || !strcmp(name, "proc") || !strcmp(name, "lambda") ||
                                          !strcmp(name, "catch") || !strcmp(name, "at_exit"));
  if (with_blk && (m = fx_find_method(L.object, fx_name_sym(name))) && m->kind != FX_M_UNDEF)
    return fx_invoke_b(m, recv, argc, argv, blk);
  /* loop with no block (`&nil`) returns its Enumerator */
  if (with_blk && argc == 0 && !strcmp(name, "loop")) return blk ? fx_loop(blk) : fx_loop_enum(recv);
  if (with_blk && (blk || !strcmp(name, "proc") || !strcmp(name, "lambda")) &&
      fx_kernel_block(NULL, name, argc, argv, blk, &out))
    return out;
  if (!check && fx_timesub_of(recv) && !strcmp(name, "initialize_copy")) {
    if (argc != 1) fx_arity_error(argc, 1, 1, 0);
    fx_timesub_copy_init(recv, argv[0]);
    return recv;
  }
  /* a send reaches it: obj.send(:puts, "x"). A builtin class with a public
     method of the name that Fluxpinel lacks keeps its gap. */
  const int no_blk = !blk || fx_kernel_drops_block(name);
  if (!check && no_blk && fx_kernel_private(name) && (plain || !fx_builtin_responds(recv, name))) {
    if (fx_kernel(name, argc, argv, &out)) return out;
    if ((!strcmp(name, "require") || !strcmp(name, "load")) &&
        fx_load_call(NULL, recv, 1, name, argc, argv, &out))
      return out;
  }
  /* Kernel.send(:require, path) and Kernel.send(:load, path) */
  if (!check && no_blk && (!strcmp(name, "require") || !strcmp(name, "load")) && fx_is_kernel(recv) &&
      fx_load_call(NULL, recv, 1, name, argc, argv, &out))
    return out;
  if (blk && priv) fx_gap(sp_sprintf("block for the builtin %s#%s", sp_poly_class_name(recv), name));
  /* A builtin that declined the argument count still owns the call. */
  if (!priv && fx_object_method_name(name)) {
    int arity;
    if (fx_builtin_arity("Kernel", name, 0, &arity) && arity >= 0 && argc != arity)
      fx_arity_error(argc, arity, 0, 0);
    if (!blk && !strcmp(name, "tap")) sp_raise_cls("LocalJumpError", "no block given (yield)");
  }
  fx_prelude_gap(name, argc, argv);
  if (fx_method_missing(recv, name, argc, argv, blk, FX_MISS_METHOD, &out)) return out;
  FxClass *rk = recv.tag == SP_TAG_CLASS ? fx_class_value(recv) : NULL;
  fx_trace_missing(rk ? sp_sprintf("%s.", rk->name) : sp_sprintf("%s#", sp_poly_class_name(recv)), name, argc);
  fx_no_method_args(recv, name, argc, argv, FX_MISS_METHOD);
}

static void fx_write_line(sp_RbVal so, sp_RbVal str);
static int fx_writes_by_write(sp_RbVal so);

/* p/pp line to the object that $stdout holds: its write takes the inspect
   and a newline, or each of them when it is a one-argument write of the
   program, as CRuby calls a write of one argument. */
static void fx_p_str_to(sp_RbVal so, const char *s) {
  SP_GC_ROOT_RBVAL(so);
  SP_GC_ROOT_STR(s);
  sp_RbVal line[2] = { sp_box_nil(), sp_box_nil() };
  SP_GC_ROOT_RBVAL(line[0]);
  SP_GC_ROOT_RBVAL(line[1]);
  line[0] = sp_box_str_new(sp_str_dup(s));
  if (fx_writes_by_write(so)) { fx_write_line(so, line[0]); return; }
  line[1] = fx_new_string((const uint8_t *)"\n", 1);
  fx_send(so, "write", 2, line);
}

/* Kernel#puts, #print, #p and #pp on an object of the program in $stdout, by
   the calls CRuby's rb_io_puts and rb_io_print make on its write. */

static sp_RbVal fx_text(const char *s) { return fx_new_string((const uint8_t *)s, strlen(s)); }
/* A String of the bytes of a heap string, which the allocation must not free */
static sp_RbVal fx_text_of(const char *s) {
  SP_GC_ROOT_STR(s);
  return fx_new_string((const uint8_t *)s, sp_str_byte_len(s));
}

/* Whether puts and putc call the object by their own names: an IO or a
   StringIO, a BasicObject, or an object with such a method. Another one has
   Kernel's, which writes by the object's write. */
static int fx_is_delegator(sp_RbVal so) {
  if (!fx_is_fx_object(so)) return 0;
  for (const FxClass *k = fx_class_of(so); k; k = k->super)
    if (k->cls_id >= FX_CLS_BASE && !strcmp(k->name, "Delegator")) return 1;
  return 0;
}

static int fx_has_output(sp_RbVal so, const char *name) {
  /* a class or a module has a method of its own as a singleton method or one
     of the program's in Class, Module or Object; Kernel's own is private and
     would come back here */
  if (so.tag == SP_TAG_CLASS) return fx_output_method(so, name) != NULL;
  if (so.tag == SP_TAG_OBJ && !fx_has_kernel(fx_class_of(so))) return 1;   /* a BasicObject */
  if (!fx_is_fx_object(so))
    return fx_builtin_responds(so, name) || fx_find_method(fx_lookup_class(so), sp_sym_intern(name)) != NULL;
  if (fx_find_method(fx_lookup_class(so), sp_sym_intern(name))) return 1;
  for (const FxClass *k = fx_class_of(so)->super; k; k = k->super)
    if (k->cls_id < 0 && (!strcmp(k->name, "IO") || !strcmp(k->name, "StringIO"))) return 1;
  return 0;
}

static void fx_write1(sp_RbVal so, sp_RbVal v) {
  SP_GC_ROOT_RBVAL(v);
  fx_send(so, "write", 1, &v);
}

/* Whether p, pp and print go by the write or << of so itself: what is no
   IO and no builtin stream. */
static int fx_writes_by_write(sp_RbVal so) {
  if (fx_is_io(so)) return 0;
  return fx_is_fx_object(so) || so.tag == SP_TAG_CLASS || !fx_builtin_responds(so, "puts");
}

/* A line and its newline to the write of so: in one call, or in two where the
   program's write takes one argument, as CRuby's. */
static void fx_write_line(sp_RbVal so, sp_RbVal str) {
  sp_RbVal line[2] = { str, sp_box_nil() };
  SP_GC_ROOT_RBVAL(so);
  SP_GC_ROOT_RBVAL(line[0]);
  SP_GC_ROOT_RBVAL(line[1]);
  line[1] = fx_new_string((const uint8_t *)"\n", 1);
  sp_sym write = sp_sym_intern("write");
  sp_RbVal m;
  int one = fx_output_method(so, "write") && fx_method_value_new(so, sp_box_sym(write), 0, &m) &&
            fx_method_value_arity((const FxMethodValue *)m.v.p) == 1;
  if (!one) fx_send(so, "write", 2, line);
  else { fx_send(so, "write", 1, &line[0]); fx_send(so, "write", 1, &line[1]); }
}

/* to_s as CRuby's rb_obj_as_string: a result that is no String gives the
   object's default. */
static sp_RbVal fx_as_string(sp_RbVal v) {
  if (fx_is_string(v)) return v;
  SP_GC_ROOT_RBVAL(v);
  sp_RbVal s = fx_send(v, "to_s", 0, NULL);
  if (fx_is_string(s)) return s;
  if (fx_is_fx_object(v)) return fx_text_of(sp_str_dup(fx_default_to_s(v.cls_id, v.v.p)));
  /* a builtin value, a class or a module: its class and its address */
  const void *at = v.tag == SP_TAG_CLASS ? (const void *)fx_class_value(v) : v.v.p;
  return fx_text_of(sp_sprintf("#<%s:0x%016llx>", sp_poly_class_name(v), (unsigned long long)(uintptr_t)at));
}

/* Values and Arrays being written, a cycle producing "[...]". */
typedef struct FxPutsSeen { int tag; const void *p; const struct FxPutsSeen *up; } FxPutsSeen;

static void fx_puts_item(sp_RbVal so, sp_RbVal v, const FxPutsSeen *up) {
  SP_GC_ROOT_RBVAL(v);
  if (!fx_is_string(v)) {
    for (const FxPutsSeen *s = up; s; s = s->up)
      if (s->tag == v.tag && s->p == v.v.p) {
        fx_write_line(so, fx_text("[...]"));
        return;
      }
    sp_RbVal ary = fx_try_convert_by(v, "to_ary", "Array", fx_is_array);
    SP_GC_ROOT_RBVAL(ary);
    if (fx_is_array(ary)) {
      for (const FxPutsSeen *s = up; s; s = s->up)
        if (s->tag == ary.tag && s->p == ary.v.p) {
          fx_write_line(so, fx_text("[...]"));
          return;
        }
      const FxPutsSeen seen_v = { v.tag, v.v.p, up };
      const FxPutsSeen seen_a = { ary.tag, ary.v.p, (v.tag == ary.tag && v.v.p == ary.v.p) ? up : &seen_v };
      /* the elements themselves: no [], size or each of a subclass runs */
      for (sp_int i = 0; i < sp_poly_length(ary); i++) fx_puts_item(so, sp_poly_arr_get(ary, i), &seen_a);
      return;
    }
    v = v.tag == SP_TAG_NIL ? fx_text("") : fx_as_string(v);
  }
  const char *s = sp_poly_arg_str_chk(v);
  size_t len = sp_str_byte_len(s);
  if (!len) fx_write1(so, fx_text("\n"));
  else if (s[len - 1] == '\n') fx_write1(so, v);
  else fx_write_line(so, v);
}

/* Kernel#puts, #print and #putc on an object of the program that $stdout
   holds. */
static int fx_output_to_object(sp_RbVal so, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int puts = !strcmp(name, "puts"), putc_ = !strcmp(name, "putc");
  /* a BasicObject has no puts or putc of Kernel's */
  if ((puts || putc_) && so.tag == SP_TAG_OBJ && !fx_has_kernel(fx_class_of(so)) &&
      !fx_find_method(fx_lookup_class(so), sp_sym_intern(name))) {
    if (!fx_method_missing(so, name, argc, argv, NULL, FX_MISS_METHOD, out))
      fx_no_method_args(so, name, argc, argv, FX_MISS_METHOD);
    return 1;
  }
  /* Delegator inherits Object in Fluxpinel (in CRuby, BasicObject): when its
     target responds to puts or putc, dispatch publicly to Delegator#method_missing */
  if ((puts || putc_) && fx_is_delegator(so) &&
      !fx_find_method(fx_lookup_class(so), sp_sym_intern(name))) {
    SP_GC_ROOT_RBVAL(so);
    sp_RbVal sym = sp_box_sym(sp_sym_intern(name));
    if (sp_poly_truthy(fx_send(so, "respond_to?", 1, &sym))) {
      *out = fx_send_v(so, name, argc, argv, NULL, 1, NULL);
      return 1;
    }
  }
  if (!fx_writes_by_write(so) || ((puts || putc_) && fx_has_output(so, name))) return 0;
  SP_GC_ROOT_RBVAL(so);
  *out = sp_box_nil();
  if (puts) {
    if (!argc) fx_write1(so, fx_text("\n"));
    for (int i = 0; i < argc; i++) fx_puts_item(so, argv[i], NULL);
  }
  else if (putc_) {
    sp_RbVal c = argv[0];
    if (fx_is_string(c)) c = sp_box_str_new(sp_str_sub_range(sp_poly_arg_str_chk(c), 0, 1));
    else {
      /* a byte, as CRuby's NUM2CHR: #to_int, and RangeError past int */
      sp_RbVal n = c;
      /* #to_int is called once; with none, the conversion below raises */
      if (fx_is_fx_object(c) && !fx_is_integer(c) && fx_check_funcall(c, "to_int", 0, NULL, &n) && !fx_is_integer(n))
        sp_raise_cls("TypeError", sp_sprintf("can't convert %s to Integer (%s#to_int gives %s)", fx_class_of(c)->name,
                                             fx_class_of(c)->name, sp_poly_class_name(n)));
      sp_int i = sp_poly_arg_int_chk(n);
      if (i < INT32_MIN || i > INT32_MAX)
        sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", (long long)i, i < 0 ? "small" : "big"));
      char byte = (char)(i & 0xff);
      char *raw = sp_str_alloc(1);
      raw[0] = byte;
      raw[1] = '\0';
      sp_str_mark_binary(raw);
      if ((unsigned char)byte < 0x80) sp_str_mark_ascii7(raw);
      c = sp_box_str_new(raw);
    }
    fx_write1(so, c);
    *out = argv[0];
  }
  else {
    /* $, between the arguments and $\ after them; no argument is $_ */
    for (int i = 0; i < argc || (!argc && !i); i++) {
      sp_RbVal sep = fx_gvar_get("$,");
      if (i && sep.tag != SP_TAG_NIL) fx_write1(so, sep);
      fx_write1(so, argc ? argv[i] : fx_gvar_get("$_"));
    }
    sp_RbVal end = fx_gvar_get("$\\");
    if (end.tag != SP_TAG_NIL) fx_write1(so, end);
  }
  return 1;
}

/* The keyword exception: of Integer(), Rational() and Complex(): 0 for
   false, else 1. A value that is not true or false is the ArgumentError
   of CRuby. */
static int fx_kw_exception(sp_RbVal kw) {
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(kw);
  sp_RbVal k = sp_box_sym(sp_sym_intern("exception"));
  if (!sp_PolyPolyHash_has_key(h, k)) return 1;
  sp_RbVal v = sp_PolyPolyHash_get(h, k);
  if (v.tag != SP_TAG_BOOL)
    sp_raise_cls("ArgumentError", sp_sprintf("expected true or false as exception: %s", sp_poly_inspect(v)));
  return v.v.b;
}

/* Kernel#Rational. With raise 0 (exception: false), returns nil for nil,
   an invalid String, a Complex with imaginary part, or an unconvertible
   value, matching CRuby's Float/String check order before object conversion. */
static sp_RbVal fx_kernel_rational(int argc, sp_RbVal *argv, int raise) {
  sp_RbVal a = argv[0], b = argc == 2 ? argv[1] : sp_box_int(1);
  SP_GC_ROOT_RBVAL(a);
  SP_GC_ROOT_RBVAL(b);
  if (!raise) {
    if (a.tag == SP_TAG_NIL || b.tag == SP_TAG_NIL) return sp_box_nil();
    for (int i = 0; i < argc; i++) {
      sp_RbVal *v = i ? &b : &a;
      if (v->tag == SP_TAG_FLT && !isfinite(v->v.f))
        sp_raise_cls("FloatDomainError", isnan(v->v.f) ? "NaN" : v->v.f > 0 ? "Infinity" : "-Infinity");
      if (fx_is_string(*v)) {
        sp_convert_soft = 1;
        sp_convert_failed = 0;
#ifdef SP_INT_OVERFLOW_MODE_PROMOTE
        *v = sp_str_to_r_strict_v(sp_poly_arg_str_chk(*v));
#else
        *v = sp_box_rational(sp_str_to_r_strict(sp_poly_arg_str_chk(*v)));
#endif
        sp_convert_soft = 0;
        if (sp_convert_failed) return sp_box_nil();
      } else if (argc == 2 && sp_poly_is_user_obj(*v) && v->v.p) {
        *v = sp_kernel_rational_obj_step(*v, 0);
      }
    }
    for (int i = 0; i < argc; i++) {
      sp_RbVal *v = i ? &b : &a;
      if (sp_poly_is_user_obj(*v) && v->v.p) {
        if (argc == 2) {
          *v = sp_kernel_rational_obj_step(*v, 2);
          if (sp_poly_is_user_obj(*v)) return sp_box_nil();
        } else {
          *v = sp_kernel_rational1_obj_v_m(*v, 2, SP_OV_MODE);
          if (v->tag == SP_TAG_NIL) return sp_box_nil();
        }
      } else if (sp_poly_no_rational(*v)) {
        return sp_box_nil();
      } else if (v->tag == SP_TAG_OBJ && v->cls_id == SP_BUILTIN_COMPLEX && v->v.p &&
                 sp_complex_im_f(*(sp_Complex *)v->v.p) != 0.0) {
        return sp_box_nil();
      }
    }
  }
  return sp_poly_kernel_rational_v(a, b, argc, 1);
}

/* Kernel methods. Answers 1 and sets *out when it handles the call. */
/* Kernel#String(v): a String as it is, else to_str, else to_s; an object
   that has neither (a BasicObject) is TypeError, as CRuby's */
static sp_RbVal fx_kernel_String(sp_RbVal v) {
  if (fx_is_string(v)) return v;
  if (fx_is_fx_object(v)) {
    FxClass *k = fx_lookup_class(v);
    if (fx_find_method(k, sp_sym_intern("to_str"))) return fx_send(v, "to_str", 0, NULL);
    if (!fx_is_a(v, L.object) && !fx_find_method(k, sp_sym_intern("to_s")))
      sp_raise_cls("TypeError", sp_sprintf("can't convert %s into String", fx_class_of(v)->name));
  }
  return fx_send(v, "to_s", 0, NULL);
}

/* dig into v with the rest of the keys: a value that has no dig (an
   Integer, a String) raises TypeError, as CRuby's rb_obj_dig does */
static sp_RbVal fx_dig_rest(sp_RbVal v, int argc, sp_RbVal *argv) {
  if (argc == 0 || v.tag == SP_TAG_NIL) return v;
  SP_GC_ROOT_RBVAL(v);   /* respond_to? can remove v from its container before the send */
  if (!fx_is_array(v) && !fx_is_hash(v)) {
    /* Even a primitive can have a program-defined dig. Ask
       respond_to?(:dig, true), including the program's own hook. */
    sp_RbVal av[2] = { sp_box_sym(sp_sym_intern("dig")), sp_box_bool(1) };
    FxMethod *rt = fx_find_hook(v, "respond_to?");
    int responds = sp_poly_truthy(rt ? fx_invoke(rt, v, fx_respond_to_two_args(rt) ? 2 : 1, av)
                                    : fx_respond_to(v, av[0], av[1]));
    /* A respond_to? that says yes with no method behind it is still a miss. */
    if (!responds || (!fx_find_hook(v, "dig") && !fx_find_hook(v, "method_missing") &&
                      !fx_responds_builtin(v, "dig"))) {
      const FxClass *k = fx_class_value(v);
      const char *cls = k && !k->is_module ? sp_sprintf("#<Class:%s>", k->name) : sp_poly_class_name(v);
      SP_GC_ROOT_STR(cls);
      sp_raise_cls("TypeError", sp_sprintf("%s does not have #dig method", cls));
    }
  }
  return fx_send(v, "dig", argc, argv);
}

static int fx_kernel(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  if (fx_fiber_kernel(name, argc, argv, out)) return 1;   /* sleep */
  if (fx_random_kernel(name, argc, argv, out)) return 1;
  if (fx_process_kernel(name, argc, argv, out)) return 1;
  /* Kernel.exit, exit!, abort, raise and throw, and Kernel.trap with a
     handler: the module functions of the names (the block form of trap is
     in fx_class_core) */
  if (fx_exc_kernel(name, argc, argv, out)) return 1;
  if (!strcmp(name, "trap")) {
    *out = fx_trap(argc, argv, NULL);
    return 1;
  }
  /* Kernel#gem: fall back to Gem::Specification for an unknown name. */
  if (argc >= 1 && !strcmp(name, "gem") && fx_gems) {
    if (!fx_is_string(argv[0]))
      sp_raise_cls("ArgumentError", sp_sprintf("dependency name must be a String, was %s", sp_poly_inspect(argv[0])));
    /* a gem of CRuby's default or bundled gems is found by its gem name, not by a library's name, and
       activates once: true the first time, false after (a requirement's version is not checked) */
    const char *gem = sp_poly_recv_s(argv[0], name);
    SP_GC_ROOT_STR(gem);
    if (fx_gem_known(gem) || fx_gem_installed(gem)) {
      *out = sp_box_bool(fx_gem_activate(gem));
      return 1;
    }
    sp_RbVal g;
    if (fx_const_lookup(L.object, sp_sym_intern("Gem"), &g) && fx_class_value(g)) {
      sp_RbVal sp;
      if (fx_const_lookup(fx_class_value(g), sp_sym_intern("Specification"), &sp)) {
        *out = fx_send(sp, "find_by_name", argc, argv);
        *out = sp_box_bool(1);
        return 1;
      }
    }
  }
  if (argc == 0 && !strcmp(name, "global_variables")) {
    *out = fx_global_names();
    return 1;
  }
  if (!strcmp(name, "open")) {
    *out = fx_kernel_open(argc, argv, NULL);
    return 1;
  }
  /* Kernel#select is IO.select */
  if (!strcmp(name, "select") && argc >= 1 && argc <= 4) {
    *out = fx_io_select(argc, argv);
    return 1;
  }
  /* warn(*msgs, uplevel: nil, category: nil): each message on a line, as
     puts lays them out, in one call of Warning.warn; nothing when $VERBOSE
     is nil. An uplevel puts "path:line: warning: " before the text, the
     location of the frame uplevel levels out from the caller; a category
     that is off in Warning[] writes nothing. */
  if (!strcmp(name, "warn")) {
    sp_RbVal up = sp_box_nil(), cat = sp_box_nil();
    SP_GC_ROOT_RBVAL(cat);
    if (argc > 0 && fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[argc - 1]);
      for (sp_int i = 0; i < SP_HLEN(h); i++) {
        sp_RbVal key = h->keys[h->order[i]];
        const char *kn = key.tag == SP_TAG_SYM ? sp_sym_to_s((sp_sym)key.v.i) : "";
        if (!strcmp(kn, "uplevel")) up = h->vals[h->order[i]];
        else if (!strcmp(kn, "category")) cat = h->vals[h->order[i]];
        else sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(key)));
      }
      argc--;
    }
    *out = sp_box_nil();
    /* the category is checked first: an unknown one raises, and one that is
       off ends the call, before the output guard and the uplevel */
    if (cat.tag != SP_TAG_NIL) {
      if (fx_is_string(cat)) cat = sp_box_sym(sp_sym_intern(sp_poly_recv_s(cat, name)));
      if (cat.tag != SP_TAG_SYM)
        sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into Symbol", sp_poly_class_name(cat)));
      sp_RbVal warning;
      if (!fx_const_lookup(L.object, sp_sym_intern("Warning"), &warning))
        sp_raise_cls("NameError", "uninitialized constant Kernel::Warning");
      SP_GC_ROOT_RBVAL(warning);
      if (!sp_poly_truthy(fx_send(warning, "[]", 1, &cat))) return 1;
    }
    if (argc == 0 || fx_gvar_get("$VERBOSE").tag == SP_TAG_NIL) return 1;
    const char *prefix = "";
    SP_GC_ROOT_STR(prefix);
    if (up.tag != SP_TAG_NIL) {
      sp_int lev = sp_poly_arg_int_chk(up);
      if (lev < 0) sp_raise_cls("ArgumentError", sp_sprintf("negative level (%lld)", (long long)lev));
      /* the frame of Kernel#warn is in the backtrace of a call that has one */
      FxFrameStack *fs = fx_fs();
      int own = fx_bt_top_builtin(fs, fs->depth, "warn");
      /* a level past the outermost frame has no location */
      int line = -1;
      const char *path = lev < (sp_int)fs->depth + 1 ? fx_bt_site(fs, fs->depth, (int)lev + own, &line) : NULL;
      if (path) prefix = line >= 0 ? sp_sprintf("%s:%d: warning: ", path, line) : sp_sprintf("%s: warning: ", path);
      else prefix = "warning: ";
    }
    sp_PolyArray *a = sp_PolyArray_new();
    SP_GC_ROOT(a);
    for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
    sp_PolyArray *flat = sp_PolyArray_flatten(a);
    SP_GC_ROOT(flat);
    sp_String *text = sp_String_new(prefix);
    SP_GC_ROOT(text);
    for (sp_int i = 0; i < flat->len; i++) {
      const char *s = sp_poly_to_s(flat->data[i]);
      SP_GC_ROOT_STR(s);
      size_t n = sp_str_byte_len(s);
      sp_String_append_n(text, s, n);
      /* a C literal has no String header, which sp_String_append_n reads */
      if (!n || s[n - 1] != '\n') sp_String_append(text, "\n");
    }
    sp_RbVal msg[2];
    msg[0] = sp_box_str_new(sp_String_cstr(text));
    SP_GC_ROOT_RBVAL(msg[0]);
    msg[1] = sp_box_nil();
    SP_GC_ROOT_RBVAL(msg[1]);
    sp_RbVal warning;
    /* without the constant, the message goes to $stderr as it is */
    if (!fx_const_lookup(L.object, sp_sym_intern("Warning"), &warning)) {
      sp_RbVal so = fx_gvar_get("$stderr");
      SP_GC_ROOT_RBVAL(so);
      fx_send(so, "write", 1, &msg[0]);
      return 1;
    }
    SP_GC_ROOT_RBVAL(warning);
    int n = 1;
    /* a Warning.warn of one parameter takes no category, as in CRuby */
    sp_RbVal wsym = sp_box_sym(sp_sym_intern("warn")), wm = fx_send(warning, "method", 1, &wsym);
    SP_GC_ROOT_RBVAL(wm);
    sp_RbVal arity = fx_send(wm, "arity", 0, NULL);
    if (cat.tag != SP_TAG_NIL && !(arity.tag == SP_TAG_INT && arity.v.i == 1)) {
      sp_PolyPolyHash *kw = sp_PolyPolyHash_new();
      sp_PolyPolyHash_set(kw, sp_box_sym(sp_sym_intern("category")), cat);
      msg[1] = sp_box_obj(kw, SP_BUILTIN_POLY_POLY_HASH);
      L.kwhash = kw;
      n = 2;
    }
    /* a Warning.warn that raises leaves no keyword Hash marked */
    const int depth = fx_fs()->depth;
    FX_TRY_PUSH();
    if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
      fx_send(warning, "warn", n, msg);
      sp_exc_top--;
    } else {
      FX_TRY_LANDED(depth);
      L.kwhash = NULL;
      if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();
      fx_reraise(fx_caught());
    }
    L.kwhash = NULL;
    return 1;
  }
  /* Integer(v), Integer(s, base) and exception: false */
  if (!strcmp(name, "Integer") && argc >= 1 && argc <= 3) {
    int raise = 1;
    if (argv[argc - 1].tag == SP_TAG_OBJ && argv[argc - 1].v.p == L.kwhash && sp_poly_is_hash_kind(argv[argc - 1].cls_id)) {
      raise = fx_kw_exception(argv[argc - 1]);
      argc--;
    }
    sp_int base = argc == 2 && argv[1].tag == SP_TAG_INT ? argv[1].v.i : 0;
    *out = sp_kernel_Integer_val(argv[0], base, raise);
    return 1;
  }
  if (!strcmp(name, "Float") && argc == 1) {
    fx_timesub_check(argv[0]);
    *out = sp_box_float(sp_poly_Float(argv[0]));
    return 1;
  }
  /* Float(v, exception: false): nil for a value that does not convert */
  if (!strcmp(name, "Float") && argc == 2 && fx_is_hash(argv[1]) && argv[1].v.p == L.kwhash) {
    sp_ofloat f = sp_poly_Float_ex(argv[0], fx_kw_exception(argv[1]));
    *out = f.nil ? sp_box_nil() : sp_box_float(f.v);
    return 1;
  }
  /* Array(v), Hash(v) and String(v), as the helpers of the runtime and
     CRuby convert them */
  if (!strcmp(name, "Array") && argc == 1) {
    sp_RbVal v = argv[0];
    /* (a MatchData's to_a may be the program's, which the runtime does not see) */
    if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_MATCHDATA) {
      sp_RbVal a = fx_try_convert_by(v, "to_ary", "Array", fx_is_array);
      if (a.tag == SP_TAG_NIL && L.ctl == FX_CTL_NONE) a = fx_try_convert_by(v, "to_a", "Array", fx_is_array);
      if (a.tag == SP_TAG_NIL) {
        sp_PolyArray *w = sp_PolyArray_new(); SP_GC_ROOT(w);
        sp_PolyArray_push(w, v);
        a = sp_box_poly_array(w);
      }
      *out = a;
    }
    else {
      /* (the runtime asks an object for its to_a, and wraps a class) */
      sp_RbVal a = v.tag == SP_TAG_CLASS ? fx_hook_to_a_u(v) : sp_box_nil();
      *out = sp_box_poly_array(sp_kernel_array(a.tag == SP_TAG_NIL ? v : a));
    }
    return 1;
  }
  if (!strcmp(name, "Hash") && argc == 1) { *out = sp_kernel_hash(argv[0]); return 1; }
  if (!strcmp(name, "String") && argc == 1) { *out = fx_kernel_String(argv[0]); return 1; }
  /* Rational(a), Rational(a, b) and exception: false */
  if (!strcmp(name, "Rational") && argc >= 1 && argc <= 3) {
    fx_timesub_check(argv[0]);
    int raise = 1;
    if (fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
      raise = fx_kw_exception(argv[argc - 1]);
      argc--;
    }
    if (argc < 1 || argc > 2) return 0;
    *out = fx_kernel_rational(argc, argv, raise);
    return 1;
  }
  /* Complex(a), Complex(a, b) and exception: false */
  if (!strcmp(name, "Complex") && argc >= 1 && argc <= 3) {
    int raise = 1;
    if (fx_is_hash(argv[argc - 1]) && argv[argc - 1].v.p == L.kwhash) {
      raise = fx_kw_exception(argv[argc - 1]);
      argc--;
    }
    if (argc < 1 || argc > 2) return 0;
    *out = fx_kernel_complex(argc, argv, raise);
    return 1;
  }
  /* format and sprintf: the format of String#% (sp_str_format_polyarr)
     over the rest of the arguments. printf writes it to $stdout, or to an
     IO that comes first. */
  if (((!strcmp(name, "format") || !strcmp(name, "sprintf")) && argc >= 1) || !strcmp(name, "printf")) {
    if (argc == 0) { *out = sp_box_nil(); return 1; }
    sp_RbVal io = sp_box_nil();
    if (name[0] == 'p' && !fx_is_string(argv[0])) {
      io = argv[0];
      argc--;
      argv++;
      if (argc == 0) { *out = sp_box_nil(); return 1; }
    }
    SP_GC_ROOT_RBVAL(io);
    const char *fmt = sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(fmt);
    sp_PolyArray *rest = sp_PolyArray_new();
    SP_GC_ROOT(rest);
    for (int i = 1; i < argc; i++) sp_PolyArray_push(rest, argv[i]);
    sp_RbVal s = sp_box_str_new(sp_str_format_polyarr(fmt, rest));
    if (name[0] != 'p') {
      *out = s;
      return 1;
    }
    SP_GC_ROOT_RBVAL(s);
    sp_RbVal so;
    if (io.tag != SP_TAG_NIL) fx_send(io, "write", 1, &s);
    else if (fx_gvar_stdout(&so)) fx_send(so, "write", 1, &s);
    else FX_UNLOCKED(sp_poly_print(s));
    *out = sp_box_nil();
    return 1;
  }
  /* after `$stdout = obj`, puts, print and p write to obj */
  sp_RbVal so;
  if ((!strcmp(name, "puts") || !strcmp(name, "print")) && fx_gvar_stdout(&so)) {
    SP_GC_ROOT_RBVAL(so);
    if (fx_output_to_object(so, name, argc, argv, out)) return 1;
    *out = fx_send(so, name, argc, argv);
    return 1;
  }
  /* a write of stdout parks the thread when stdout is a pipe or a
     terminal: the walker lock is given up for its time */
  if (!strcmp(name, "puts")) {
    if (argc == 0) FX_UNLOCKED(sp_puts_str_line(sp_str_empty));
    for (int i = 0; i < argc; i++) FX_UNLOCKED(sp_poly_puts(argv[i]));
    *out = sp_box_nil();
    return 1;
  }
  if (!strcmp(name, "print")) {
    for (int i = 0; i < argc; i++) FX_UNLOCKED(sp_poly_print(argv[i]));
    *out = sp_box_nil();
    return 1;
  }
  /* putc(ch): one byte of an Integer or the first character of a String
     to $stdout; returns the argument (sp_File_putc) */
  if (!strcmp(name, "putc") && argc == 1) {
    if (fx_gvar_stdout(&so)) {
      SP_GC_ROOT_RBVAL(so);
      if (!fx_output_to_object(so, name, argc, argv, out)) *out = fx_send(so, "putc", 1, argv);
    }
    else FX_UNLOCKED_ROOT(*out = sp_File_putc(sp_io_stdout(), argv[0]), SP_GC_ROOT_RBVAL(*out));
    return 1;
  }
  /* pp prints as p does: Fluxpinel does not wrap a wide value */
  if (!strcmp(name, "p") || !strcmp(name, "pp")) {
    const int pp = name[1] == 'p';
    for (int i = 0; i < argc; i++) {
      const char *s = pp ? sp_pp_inspect(argv[i]) : sp_poly_inspect(argv[i]);
      SP_GC_ROOT_STR(s);
      if (fx_gvar_stdout(&so)) {
        SP_GC_ROOT_RBVAL(so);
        /* pp writes by <<, as CRuby's printer, in one << for the text and one
           for the newline, and wraps no long line */
        if (pp && fx_writes_by_write(so)) {
          sp_RbVal text = fx_text_of(s);
          SP_GC_ROOT_RBVAL(text);
          fx_send(so, "<<", 1, &text);
          sp_RbVal nl = fx_text("\n");
          SP_GC_ROOT_RBVAL(nl);
          fx_send(so, "<<", 1, &nl);
        } else {
          fx_p_str_to(so, s);
        }
      } else {
        /* the write of a line can wait (a full pipe), so it runs with no
           walker lock; the text is rooted, as a lock on its way back can
           collect */
        FX_UNLOCKED(sp_puts_str_line(s));
      }
    }
    if (argc == 0) *out = sp_box_nil();
    else if (argc == 1) *out = argv[0];
    else {
      sp_PolyArray *a = sp_PolyArray_new();
      for (int i = 0; i < argc; i++) sp_PolyArray_push(a, argv[i]);
      *out = sp_box_poly_array(a);
    }
    return 1;
  }
  return 0;
}

/* fx_find_hook, and for a class or a module the methods of Class or Module
   past its singleton class */
static FxMethod *fx_output_method(sp_RbVal so, const char *name) {
  FxMethod *m = fx_find_hook(so, name);
  return m || so.tag != SP_TAG_CLASS ? m : fx_find_method(fx_class_of(so), sp_sym_intern(name));
}
