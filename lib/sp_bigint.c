/*
** sp_bigint.c - Spinel Bigint API wrapper around imported mruby bigint.c
** (mruby_bigint.inc).
*/

#include "mruby_shim.h"
#include <string.h>
#include <math.h>      /* isinf: early-exit once a limb fold overflows to Infinity */
#include "sp_bigint.h"

/* Defined in spinel_rt.h (linked into the final program); forward-declared
   here so the bigint object can raise without pulling in the whole header. */
extern __attribute__((noreturn)) void sp_raise_cls(const char *cls, const char *msg);
extern char *sp_str_alloc_ext(size_t len);   /* string heap; sp_alloc.h cannot be included here */
extern __attribute__((noreturn)) void sp_oom_die(void);   /* sp_gc.h, same include constraint */
const char *sp_sprintf(const char *fmt, ...);  /* defined in the generated TU */

#include "mruby_bigint.inc"

/* ---- Spinel Bigint API ---- */
/* A Bigint is immutable once built: every operation below computes into a
   fresh mpz and hands it to sp_bigint_seal (sp_bigint_new_int fills its
   limbs in place instead). A small result (the common case:
   a 64-bit mask, a value just past int64) keeps its limbs inline after the
   header, so it is one GC object with no malloc'd limb array and no
   finalizer. A larger one keeps the heap limb array, freed by the finalizer.
   The GC does not move objects, so an inline mpz.p stays valid. */
#define SP_BIGINT_INLINE_LIMBS 4
typedef struct sp_Bigint {
  mpz_t mpz;
  mp_limb inl[];
} sp_Bigint;

/* GC integration: use Spinel's no-collect allocator to avoid GC during nested bigint ops */
extern void *sp_gc_alloc_nogc(size_t sz, void(*fin)(void*), void(*scn)(void*)) __attribute__((weak));

static mpz_ctx_t sp_mpz_ctx_storage;
static mpz_ctx_t *sp_mpz_ctx = NULL;

static void sp_bigint_init_ctx(void) {
  if (!sp_mpz_ctx) {
    static mrb_state dummy_mrb;
    sp_mpz_ctx_storage.mrb = &dummy_mrb;
    sp_mpz_ctx_storage.pool = NULL;
    sp_mpz_ctx = &sp_mpz_ctx_storage;
  }
}

static void sp_bigint_finalizer(void *p) {
  sp_Bigint *b = (sp_Bigint*)p;
  mpz_clear(sp_mpz_ctx, &b->mpz);
}

static sp_Bigint *sp_bigint_alloc(void) {
  sp_bigint_init_ctx();
  sp_Bigint *b = (sp_Bigint *)(sp_gc_alloc_nogc
    ? sp_gc_alloc_nogc(sizeof(sp_Bigint), sp_bigint_finalizer, NULL)
    : calloc(1, sizeof(sp_Bigint)));
  if (!b) sp_oom_die();
  return b;
}

static int sp_bigint_is_inline(sp_Bigint *b) { return b->mpz.p == b->inl; }

/* n inline limbs (n <= SP_BIGINT_INLINE_LIMBS), uninitialized, no finalizer */
static sp_Bigint *sp_bigint_alloc_inline(size_t n) {
  sp_bigint_init_ctx();
  size_t sz = sizeof(sp_Bigint) + n * sizeof(mp_limb);
  sp_Bigint *b = (sp_Bigint*)(sp_gc_alloc_nogc ? sp_gc_alloc_nogc(sz, NULL, NULL) : calloc(1, sz));
  if (!b) sp_oom_die();
  b->mpz.p = n ? b->inl : NULL;
  b->mpz.sz = n;
  b->mpz.sn = 0;
  return b;
}

/* The Bigint for a computed mpz, which this takes over (t is left cleared). */
static sp_Bigint *sp_bigint_seal(mpz_t *t) {
  size_t n = t->sz;
  while (n > 0 && t->p[n - 1] == 0) n--;
  if (n <= SP_BIGINT_INLINE_LIMBS) {
    sp_Bigint *b = sp_bigint_alloc_inline(n);
    for (size_t i = 0; i < n; i++) b->inl[i] = t->p[i];
    b->mpz.sn = n ? t->sn : 0;
    mpz_clear(sp_mpz_ctx, t);
    return b;
  }
  sp_Bigint *b = sp_bigint_alloc();
  b->mpz = *t;
  t->p = NULL; t->sz = 0; t->sn = 0;
  return b;
}

/* |u| with the given sign, built in place: the limbs of a word are known
   without a scratch mpz. */
static sp_Bigint *sp_bigint_new_mag(uint64_t u, int neg) {
  size_t n = 0;
  for (uint64_t u0 = u; u0; u0 >>= DIG_SIZE) n++;
  sp_Bigint *b = sp_bigint_alloc_inline(n);
  for (size_t i = 0; i < n; i++) { b->inl[i] = (mp_limb)LOW(u); u >>= DIG_SIZE; }
  b->mpz.sn = n ? (neg ? -1 : 1) : 0;
  return b;
}

sp_Bigint *sp_bigint_new_int(int64_t v) {
  return v < 0 ? sp_bigint_new_mag((uint64_t)0 - (uint64_t)v, 1) : sp_bigint_new_mag((uint64_t)v, 0);
}

sp_Bigint *sp_bigint_shl(sp_Bigint *a, int64_t n);   /* fwd: the scale below */
sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n);

/* The exact integer value of a finite Float. Above 2**53 a double IS an
   integer -- its mantissa scaled by a power of two -- so frexp's 53-bit
   mantissa shifted by the remaining exponent loses nothing, and the shift is
   a limb move. The caller checks for NaN/infinity; a value that already fits
   sp_int never needs this. */
sp_Bigint *sp_bigint_new_double(double d) {
  int e = 0;
  double m = frexp(d, &e);              /* d == m * 2**e, 0.5 <= |m| < 1 */
  int64_t mant = (int64_t)ldexp(m, 53); /* exact: a double carries 53 bits */
  int sh = e - 53;
  sp_Bigint *b = sp_bigint_new_int(mant);
  if (sh > 0) return sp_bigint_shl(b, sh);
  if (sh < 0) return sp_bigint_shr(b, -sh);
  return b;
}

sp_Bigint *sp_bigint_new_str(const char *s, int base) {
  sp_bigint_init_ctx();
  mpz_t b_t;
  mpz_init(sp_mpz_ctx, &b_t);
  mpz_init_set_str(sp_mpz_ctx, &b_t, s, (mrb_int)strlen(s), base);
  return sp_bigint_seal(&b_t);
}

/* Serialization helpers for Marshal's `l` (Bignum) form. The magnitude is a
   little-endian limb array; these expose it as little-endian bytes without
   leaking the mpz layout into the main translation unit. */
int sp_bigint_sign(sp_Bigint *b) { return b->mpz.sn; }
size_t sp_bigint_byte_len(sp_Bigint *b) { return b->mpz.sz * sizeof(mp_limb); }
size_t sp_bigint_to_le_bytes(sp_Bigint *b, unsigned char *out, size_t cap) {
  mpz_t *x = &b->mpz;
  size_t k = 0;
  for (size_t i = 0; i < x->sz; i++) {
    mp_limb limb = x->p ? x->p[i] : 0;
    for (size_t j = 0; j < sizeof(mp_limb); j++) { if (k < cap) out[k] = (unsigned char)(limb >> (8 * j)); k++; }
  }
  while (k > 0 && k <= cap && out[k - 1] == 0) k--;  /* minimal length */
  return k;
}
sp_Bigint *sp_bigint_from_le_bytes(int negative, const unsigned char *bytes, size_t n) {
  sp_bigint_init_ctx();
  mpz_t b_t;
  mpz_init(sp_mpz_ctx, &b_t);
  size_t lb = sizeof(mp_limb);
  size_t nlimbs = (n + lb - 1) / lb; if (nlimbs == 0) nlimbs = 1;
  mpz_realloc(sp_mpz_ctx, &b_t, nlimbs);
  for (size_t i = 0; i < nlimbs; i++) b_t.p[i] = 0;
  for (size_t i = 0; i < n; i++) b_t.p[i / lb] |= (mp_limb)((mp_limb)bytes[i] << (8 * (i % lb)));
  b_t.sz = nlimbs;
  while (b_t.sz > 0 && b_t.p[b_t.sz - 1] == 0) b_t.sz--;
  b_t.sn = (short)(b_t.sz == 0 ? 0 : (negative ? -1 : 1));
  return sp_bigint_seal(&b_t);
}

void sp_bigint_free(sp_Bigint *b) {
  if (b) {
    if (!sp_bigint_is_inline(b)) mpz_clear(sp_mpz_ctx, &b->mpz);
    if (!sp_gc_alloc_nogc) free(b);
  }
}

sp_Bigint *sp_bigint_add(sp_Bigint *a, sp_Bigint *b) {
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_add(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_sub(sp_Bigint *a, sp_Bigint *b) {
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_sub(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_mul(sp_Bigint *a, sp_Bigint *b) {
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_mul(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_div(sp_Bigint *a, sp_Bigint *b) {
  /* Defensive zero check before mini-gmp: udiv()'s assertion at
     line 2856 fires for zero divisors that aren't single-limb,
     bypassing div_limb's mrb_raise path. Routing through
     sp_bigint_raise_zerodiv reaches spinel's longjmp rescue net. */
  if (zero_p(&b->mpz)) sp_bigint_raise_zerodiv("divided by 0");
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_mdiv(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_mod(sp_Bigint *a, sp_Bigint *b) {
  if (zero_p(&b->mpz)) sp_bigint_raise_zerodiv("divided by 0");
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_mmod(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_seal(&r_t);
}

/* Integer#remainder: truncated (toward zero) remainder, which carries the sign
   of the dividend -- unlike sp_bigint_mod (floored, sign of the divisor). They
   agree when the operands share a sign; otherwise remainder = mod - b. */
sp_Bigint *sp_bigint_remainder(sp_Bigint *a, sp_Bigint *b) {
  sp_Bigint *r = sp_bigint_mod(a, b);
  if (sp_bigint_sign(r) != 0 && sp_bigint_sign(a) != sp_bigint_sign(b))
    r = sp_bigint_sub(r, b);
  return r;
}

/* Integer#pow(exp, mod): modular exponentiation (mpz_powm_i handles a large
   exponent without materializing base**exp). */
/* The four entry points below take and return the runtime's sp_int, which
   is intptr_t (lib/sp_types.h) and not mrb_int: the two are one width on a
   64-bit host and not on a 32-bit one, where a caller passing an int read a
   garbage upper half here (#4509's 32-bit lane). */
static sp_Bigint *sp_bigint_powmod_core(sp_Bigint *base, intptr_t exp_i, sp_Bigint *exp_b, sp_Bigint *mod) {
  if (exp_b ? (sp_bigint_sign(exp_b) < 0) : (exp_i < 0))
    sp_raise_cls("RangeError", "Integer#pow() 1st argument cannot be negative when 2nd argument specified");
  if (zero_p(&mod->mpz) || uzero_p(&mod->mpz)) sp_bigint_raise_zerodiv("divided by 0");
  sp_bigint_init_ctx();
  /* As mruby's mrb_bint_powm (1ee6d4619): reduce by |m|, with the base
     first taken into [0, |m|) (the reductions expect it; a negative base gave
     a negative or unreduced result), and a negative modulus moves a nonzero
     result down by |m|, into (m, 0] as Ruby's modulo does. */
  mpz_t c, b;
  mpz_init(sp_mpz_ctx, &c);
  mpz_set(sp_mpz_ctx, &c, &mod->mpz);
  int neg_mod = c.sn < 0;
  if (neg_mod) c.sn = 1;
  trim(&c);
  int mod_one = c.sz == 1 && c.p[0] == 1;
  mpz_init(sp_mpz_ctx, &b);
  mpz_mod(sp_mpz_ctx, &b, &base->mpz, &c);
  if (b.sn < 0 && !uzero_p(&b)) mpz_add(sp_mpz_ctx, &b, &b, &c);
  int exp_pos = exp_b ? (sp_bigint_sign(exp_b) > 0) : (exp_i > 0);
  mpz_t r_t;
  mpz_init_set_int(sp_mpz_ctx, &r_t, (!mod_one && !exp_pos) ? 1 : 0);
  if (!mod_one && exp_pos && !zero_p(&b) && !uzero_p(&b)) {
    if (c.sz > (MRB_BIGINT_BIT_LIMIT / 2) / DIG_SIZE) {
      mpz_clear(sp_mpz_ctx, &r_t);
      mpz_clear(sp_mpz_ctx, &b);
      mpz_clear(sp_mpz_ctx, &c);
      sp_raise_cls("RangeError", "modulus too large");
    }
    if (exp_b) mpz_powm(sp_mpz_ctx, &r_t, &b, &exp_b->mpz, &c);
    else mpz_powm_i(sp_mpz_ctx, &r_t, &b, exp_i, &c);
  }
  if (neg_mod && !zero_p(&r_t) && !uzero_p(&r_t))
    mpz_sub(sp_mpz_ctx, &r_t, &r_t, &c);
  mpz_clear(sp_mpz_ctx, &b);
  mpz_clear(sp_mpz_ctx, &c);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_powmod(sp_Bigint *base, intptr_t exp, sp_Bigint *mod) {
  return sp_bigint_powmod_core(base, exp, NULL, mod);
}

sp_Bigint *sp_bigint_powmod_big(sp_Bigint *base, sp_Bigint *exp, sp_Bigint *mod) {
  return sp_bigint_powmod_core(base, 0, exp, mod);
}

sp_Bigint *sp_bigint_pow(sp_Bigint *base, int64_t exp) {
  /* No Rational: a negative integer exponent raises RangeError rather than
     truncating to 0 (mirrors sp_int_pow). See docs/limitations.md. */
  if (exp < 0) sp_raise_cls("RangeError", "negative exponent");
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_pow(sp_mpz_ctx, &r_t, &base->mpz, exp);
  return sp_bigint_seal(&r_t);
}

int sp_bigint_cmp(sp_Bigint *a, sp_Bigint *b) {
  return mpz_cmp(sp_mpz_ctx, &a->mpz, &b->mpz);
}

/* Integer#round/#floor/#ceil with a negative precision on a Bignum: round to
   the nearest 10^(-ndigits). mode 0=round(half up, away from zero via floored
   division), 1=floor, 2=ceil. ndigits >= 0 returns self (already integral).
   (#2303) */
sp_Bigint *sp_bigint_round_prec(sp_Bigint *b, int64_t ndigits, int mode) {
  if (ndigits >= 0) return b;
  if (ndigits == INT64_MIN) {
    int sn = b ? sp_bigint_sign(b) : 0;
    if (mode == 0 || (mode == 1 && sn >= 0) || (mode == 2 && sn <= 0))
      return sp_bigint_new_int(0);
    sp_raise_cls("RangeError", "integer too big");
  }
  sp_Bigint *base = sp_bigint_pow(sp_bigint_new_int(10), -ndigits);
  sp_Bigint *q = sp_bigint_div(b, base);          /* floored quotient */
  sp_Bigint *qb = sp_bigint_mul(q, base);
  sp_Bigint *rem = sp_bigint_sub(b, qb);           /* in [0, base) */
  if (mode == 1) return qb;                        /* floor */
  int rem_zero = (sp_bigint_sign(rem) == 0);
  sp_Bigint *q1b = sp_bigint_mul(sp_bigint_add(q, sp_bigint_new_int(1)), base);
  if (mode == 2) return rem_zero ? qb : q1b;       /* ceil */
  sp_Bigint *rem2 = sp_bigint_add(rem, rem);       /* round: 2*rem >= base? */
  int c = sp_bigint_cmp(rem2, base);
  /* a tie goes away from zero: up for a positive receiver, down (to the
     floored multiple) for a negative one */
  if (c == 0) return sp_bigint_sign(b) < 0 ? qb : q1b;
  return c > 0 ? q1b : qb;
}


int64_t sp_bigint_to_int(sp_Bigint *b) {
  /* Extract int64 from mpz - for small values.
     Treat NULL as 0 -- a promote-mode method body whose tail is a
     setter / void-shape statement returns NULL (the bigint default),
     and the caller may unwrap with sp_bigint_to_int when its slot
     wants mrb_int. */
  if (b == NULL) return 0;
  mpz_t *z = &b->mpz;
  if (z->sz == 0) return 0;
  /* Assemble in UNSIGNED. A limb is 32 bits and DIG_SIZE is 32, so the second
     limb's top bit shifts into bit 63 -- undefined for a signed left shift, and
     the ordinary `x & 0xFFFFFFFFFFFFFFFF` mask idiom reaches it. Negating is
     the same story: -INT64_MIN overflows. Both are well defined on uint64_t,
     and the final conversion back is the wrap every caller already expects. */
  uint64_t v = 0;
  size_t n = z->sz < 2 ? z->sz : 2;
  for (size_t i = 0; i < n; i++) {
    v |= ((uint64_t)z->p[i]) << (i * DIG_SIZE);
  }
  if (z->sn < 0) v = (uint64_t)0 - v;
  return (int64_t)v;
}

/* IO::Buffer's u64 lane (lib/sp_iobuffer.c): a full unsigned-64 constructor,
   and the magnitude reader its range checks decide from. */
sp_Bigint *sp_bigint_new_u64(uint64_t v) {
  return sp_bigint_new_mag(v, 0);   /* a word fits the inline limbs at either limb width */
}

/* |b| into *out when it fits 64 bits; 0 (out untouched) when it doesn't.
   The sign is the caller's question (sp_bigint_sign). */
int sp_bigint_mag_u64(sp_Bigint *b, uint64_t *out) {
  if (b == NULL) { *out = 0; return 1; }
  mpz_t *z = &b->mpz;
  uint64_t v = 0;
  for (size_t i = 0; i < z->sz; i++) {
    if (i * DIG_SIZE >= 64) {
      if (z->p[i] != 0) return 0;
      continue;
    }
    v |= ((uint64_t)z->p[i]) << (i * DIG_SIZE);
  }
  *out = v;
  return 1;
}

/* Convert a bigint to the nearest double, rounded once as MRI's big2dbl
   rounds (Integer#to_f, Rational#to_f): the magnitude's top 64 bits, the
   lowest of them set when any bit below is, convert to a double with one
   rounding, which the scale by the bits dropped keeps. Folding the limbs in
   one at a time rounded at every limb, a unit in the last place off for a
   value whose rounding a lower limb decides. Values too large for a double
   round to HUGE_VAL (Infinity), as in MRI. */
double sp_bigint_to_double(sp_Bigint *b) {
  if (b == NULL) return 0.0;
  mpz_t *z = &b->mpz;
  size_t sz = z->sz;
  while (sz > 0 && z->p[sz - 1] == 0) sz--;
  if (sz == 0) return 0.0;
  int top = 0;
  for (mp_limb t = z->p[sz - 1]; t; t >>= 1) top++;
  size_t nbits = (sz - 1) * DIG_SIZE + (size_t)top;
  uint64_t v = 0;
  size_t lo = nbits > 64 ? nbits - 64 : 0;   /* the bit v starts at */
  int sticky = 0;
  for (size_t i = 0; i < sz; i++) {
    size_t at = i * DIG_SIZE;   /* this limb's lowest bit */
    uint64_t limb = z->p[i];
    if (at + DIG_SIZE <= lo) { sticky |= limb != 0; continue; }
    if (at < lo) {
      size_t cut = lo - at;
      sticky |= (limb & ((UINT64_C(1) << cut) - 1)) != 0;
      v |= limb >> cut;
    }
    else v |= limb << (at - lo);
  }
  if (sticky) v |= 1;
  double d = lo > 2048 ? HUGE_VAL : ldexp((double)v, (int)lo);
  return z->sn < 0 ? -d : d;
}

/* Bitwise AND/OR/XOR on bigints: mruby-bigint's mpz_and / mpz_or / mpz_xor,
   which follow Ruby's infinite two's complement for a negative operand,
   limb by limb with no scratch copies. NULL stands for 0 (sp_bigint_to_int),
   which the walks take as the zero they are. */
static sp_Bigint *sp_bigint_bitwise(sp_Bigint *a, sp_Bigint *b,
                                    void (*op)(mpz_ctx_t *, mpz_t *, mpz_t *, mpz_t *)) {
  mpz_t zero_mpz, r_t;
  sp_bigint_init_ctx();
  mpz_init(sp_mpz_ctx, &zero_mpz);
  mpz_init(sp_mpz_ctx, &r_t);
  op(sp_mpz_ctx, &r_t, a ? &a->mpz : &zero_mpz, b ? &b->mpz : &zero_mpz);
  return sp_bigint_seal(&r_t);
}
sp_Bigint *sp_bigint_and(sp_Bigint *a, sp_Bigint *b) { return sp_bigint_bitwise(a, b, mpz_and); }
sp_Bigint *sp_bigint_or(sp_Bigint *a, sp_Bigint *b)  { return sp_bigint_bitwise(a, b, mpz_or); }
sp_Bigint *sp_bigint_xor(sp_Bigint *a, sp_Bigint *b) { return sp_bigint_bitwise(a, b, mpz_xor); }

/* Is any of the low `e` bits of |x| set? The question a floored right shift
   has to ask: it is what separates -7 >> 1 from -6 >> 1. */
static int mpz_low_bits_set(const mpz_t *x, int64_t e) {
  size_t digs = (size_t)(e / DIG_SIZE), bs = (size_t)(e % DIG_SIZE);
  size_t whole = digs < x->sz ? digs : x->sz;
  for (size_t i = 0; i < whole; i++) if (x->p[i]) return 1;
  if (bs && digs < x->sz && (x->p[digs] & ((((mp_limb)1) << bs) - 1))) return 1;
  return 0;
}

sp_Bigint *sp_bigint_shl(sp_Bigint *a, int64_t n) {
  if (!a || zero_p(&a->mpz) || uzero_p(&a->mpz)) return sp_bigint_new_int(0);
  if (n == INT64_MIN) return sp_bigint_new_int(a->mpz.sn < 0 ? -1 : 0);
  if (n < 0) return sp_bigint_shr(a, -n);
  if ((uint64_t)n > (uint64_t)MRB_BIGINT_BIT_LIMIT ||
      a->mpz.sz > (MRB_BIGINT_BIT_LIMIT - (size_t)n) / DIG_SIZE)
    sp_raise_cls("RangeError", "shift width too large");
  sp_bigint_init_ctx();
  /* x << n == x * 2^n, but moving limbs rather than building 2^n and running
     a general multiply over it: the old form cost a pow and an O(len^2)
     multiply where the answer is a memmove and a bit rotate. */
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_mul_2exp(sp_mpz_ctx, &r_t, &a->mpz, (mrb_int)n);
  return sp_bigint_seal(&r_t);
}

sp_Bigint *sp_bigint_shr(sp_Bigint *a, int64_t n) {
  if (!a || zero_p(&a->mpz) || uzero_p(&a->mpz)) return sp_bigint_new_int(0);
  if (n == INT64_MIN) sp_raise_cls("RangeError", "shift width too large");
  if (n < 0) return sp_bigint_shl(a, -n);
  if ((uint64_t)n / DIG_SIZE >= (uint64_t)a->mpz.sz)
    return sp_bigint_new_int(a->mpz.sn < 0 ? -1 : 0);
  sp_bigint_init_ctx();
  /* Likewise a limb shift instead of building 2^n and dividing by it. But
     mpz_div_2exp shifts the MAGNITUDE and keeps the sign, so it truncates
     toward zero where Ruby's >> floors: a negative value that lost a set bit
     is one lower (-7 >> 1 is -4, not -3). */
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_div_2exp(sp_mpz_ctx, &r_t, &a->mpz, (mrb_int)n);
  sp_Bigint *r = sp_bigint_seal(&r_t);
  if (a->mpz.sn < 0 && mpz_low_bits_set(&a->mpz, n))
    return sp_bigint_sub(r, sp_bigint_new_int(1));
  return r;
}

sp_Bigint *sp_bigint_not(sp_Bigint *a) {
  /* ~a == -a - 1 for any integer; the earlier sp_bigint_to_int form truncated
     a to 64 bits, so ~(2**100) came back -1 (#2469). */
  return sp_bigint_sub(sp_bigint_sub(sp_bigint_new_int(0), a), sp_bigint_new_int(1));
}

static const char *sp_bigint_format_base(mpz_t *z, intptr_t base) {
  size_t est = mpz_sizeinbase(z, (mrb_int)base) + 4;
  char *buf = (char *)malloc(est);
  if (!buf) sp_oom_die();
  mpz_get_str(sp_mpz_ctx, buf, (mrb_int)est, (mrb_int)base, z);
  size_t len = strlen(buf);
  char *result = sp_str_alloc_ext(len);
  memcpy(result, buf, len);
  free(buf);
  return result;
}

const char *sp_bigint_to_s(sp_Bigint *b) {
  /* Every return is a STRING-HEAP string, marker byte and all. It has to be:
     the result reaches Ruby as an ordinary String (Integer#to_s, poly #to_s /
     #inspect, BigRational#to_s), and sp_str_byte_len reads the byte BEFORE it.
     A bare malloc'd buffer has no such byte, so the length came out of whatever
     preceded the chunk and the next concat memcpy'd that many bytes (#3396).
     Callers must not free it -- the GC owns it. */
  if (!b) {   /* defensive: a NULL bigint surfaces as "0" rather than segfaulting */
    char *z = sp_str_alloc_ext(1);
    z[0] = '0';
    return z;
  }
  sp_bigint_init_ctx();
  mpz_t *z = &b->mpz;
  /* Small number fast path. Two limbs (DIG_SIZE=32) hold up to 64
     unsigned bits, so the int64 cast can wrap for magnitudes in
     [INT64_MAX+1, UINT64_MAX]. Skip the fast path when the high
     limb's top bit is set -- that value can't round-trip through
     sp_bigint_to_int's int64 reassembly. Fall through to mpz_get_str
     instead. (Before this guard, `1e19 = 10_000_000_000_000_000_000`
     printed as `-8446744073709551616` -- the wrap of 1e19 mod 2^64
     reinterpreted as signed int64. Surface for promote-mode runs
     past 2^63.) */
  if (z->sz <= 1 || (z->sz == 2 && (z->p[1] >> (DIG_SIZE - 1)) == 0)) {
    int64_t v = sp_bigint_to_int(b);
    char tmp[24];
    int n = snprintf(tmp, sizeof tmp, "%lld", (long long)v);
    if (n < 0) n = 0;
    char *s = sp_str_alloc_ext((size_t)n);
    memcpy(s, tmp, (size_t)n);
    return s;
  }
  /* Use mpz_get_str which dispatches to:
   * - CPython-style base conversion for medium numbers
   * - Divide-and-conquer (O(n log^2 n)) for large numbers
   * Much faster than the naive repeated-div-by-10 loop. */
  return sp_bigint_format_base(z, 10);
}

/* Integer#size of a value held as a Bignum: CRuby answers sizeof(long) for
   a Fixnum and the byte count of a Bignum's MAGNITUDE (BIGSIZE), which is
   never less. So it is the magnitude's bytes, at least an sp_int's
   (intptr_t, lib/sp_types.h): a small value a Bignum slot holds (2**70 -
   (2**70 - 7)) is 8, and -(2**64) is 9, where the two's-complement
   bit_length (64) would make it 8. */
intptr_t sp_bigint_int_size(sp_Bigint *b) {
  intptr_t bytes = 0;
  if (b) {
    sp_bigint_init_ctx();
    mpz_t *z = &b->mpz;
    size_t n = z->sn == 0 ? 0 : digits(z);
    if (n > 0) {
      int topbits = 0;
      for (mp_limb t = z->p[n - 1]; t; t >>= 1) topbits++;
      bytes = (intptr_t)(((mrb_int)(n - 1) * (mrb_int)DIG_SIZE + topbits + 7) / 8);
    }
  }
  return bytes < (intptr_t)sizeof(intptr_t) ? (intptr_t)sizeof(intptr_t) : bytes;
}
/* Integer#bit_length: the number of bits in the two's-complement representation
   excluding the sign bit -- i.e. the magnitude's bit count for a non-negative
   value, and (|self| - 1)'s bit count for a negative one (a magnitude that is an
   exact power of two loses a bit). Zero has bit_length 0. */
intptr_t sp_bigint_bit_length(sp_Bigint *b) {
  if (!b) return 0;
  sp_bigint_init_ctx();
  mpz_t *z = &b->mpz;
  if (z->sn == 0) return 0;
  size_t n = digits(z);                 /* significant limbs (mpz_sizeinbase over-estimates) */
  if (n == 0) return 0;
  mp_limb top = z->p[n - 1];
  int topbits = 0;
  for (mp_limb t = top; t; t >>= 1) topbits++;
  mrb_int len = (mrb_int)(n - 1) * (mrb_int)DIG_SIZE + topbits;
  /* bit_length measures the TWO'S-COMPLEMENT magnitude, so a negative value
     is (m-1).bit_length rather than m's: (-(2**100)).bit_length is 100 where
     (2**100).bit_length is 101. Subtracting one shortens a magnitude only
     when it is exactly a power of two, which is the test below -- done on
     the limbs rather than by building |b|-1, so the function still allocates
     nothing and cannot collect a caller's unrooted operand. */
  if (sp_bigint_sign(b) < 0) {
    int pow2 = (top & (top - 1)) == 0;
    for (size_t i = 0; pow2 && i + 1 < n; i++) if (z->p[i]) pow2 = 0;
    if (pow2) len--;
  }
  return len;
}

/* --- Bignum receiver conveniences (#2025) ------------------------------- */

/* to_s(base): mpz_get_str renders any base in [2, 36]. A STRING-HEAP
   string, as sp_bigint_to_s answers and for the same reason: the poly
   to_s(base) hands it to Ruby as it is, and a bare malloc'd buffer has no
   marker byte, so its length was read from the byte before the chunk. */
const char *sp_bigint_to_s_base(sp_Bigint *b, intptr_t base) {
  if (base < 2 || base > 36) {
    sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
    return NULL;
  }
  if (!b) { char *z0 = sp_str_alloc_ext(1); z0[0] = '0'; return z0; }
  sp_bigint_init_ctx();
  return sp_bigint_format_base(&b->mpz, base);
}

int sp_bigint_even_p(sp_Bigint *b) {
  if (!b || b->mpz.sn == 0 || !b->mpz.p || b->mpz.sz == 0) return 1;
  return (b->mpz.p[0] & 1) == 0;
}

sp_Bigint *sp_bigint_abs_v(sp_Bigint *b) {
  if (!b) return sp_bigint_new_int(0);
  if (sp_bigint_sign(b) >= 0) return b;
  return sp_bigint_sub(sp_bigint_new_int(0), b);
}

sp_Bigint *sp_bigint_gcd(sp_Bigint *a, sp_Bigint *b) {
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_gcd(sp_mpz_ctx, &r_t, &a->mpz, &b->mpz);
  return sp_bigint_abs_v(sp_bigint_seal(&r_t));   /* Integer#gcd is always non-negative */
}

sp_Bigint *sp_bigint_lcm(sp_Bigint *a, sp_Bigint *b) {
  /* lcm(a, b) = |a| / gcd(a, b) * |b|; 0 when either operand is 0, matching
     Ruby. Dividing before multiplying keeps the intermediate value smaller. */
  if (sp_bigint_sign(a) == 0 || sp_bigint_sign(b) == 0) return sp_bigint_new_int(0);
  sp_Bigint *g = sp_bigint_gcd(a, b);
  sp_Bigint *q = sp_bigint_div(sp_bigint_abs_v(a), g);
  return sp_bigint_mul(q, sp_bigint_abs_v(b));
}

/* Integer.sqrt for a Bignum argument: exact integer square root via mpz (#2420) */
sp_Bigint *sp_bigint_isqrt(sp_Bigint *a) {
  /* a negative one is CRuby's DomainError; mpz_sqrt asserted on it */
  if (sp_bigint_sign(a) < 0)
    sp_raise_cls("Math::DomainError", "Numerical argument is out of domain - \"isqrt\"");
  mpz_t r_t;
  mpz_init(sp_mpz_ctx, &r_t);
  mpz_sqrt(sp_mpz_ctx, &r_t, &a->mpz);
  return sp_bigint_seal(&r_t);
}

/* Integer#digits(base) for a bignum receiver: least-significant first, into
   a malloc'd intptr_t buffer (caller frees *out). Any base >= 2 -- radices
   beyond 36 can't ride the to_s(base) text path. Returns the digit count,
   or -1 for a negative receiver (the caller raises Math::DomainError). */
intptr_t sp_bigint_digits_buf(sp_Bigint *a, intptr_t base, intptr_t **out) {
  *out = NULL;
  if (!a) return 0;
  if (sp_bigint_sign(a) < 0) return -1;
  if (base < 0) sp_raise_cls("ArgumentError", "negative radix");
  if (base < 2) sp_raise_cls("ArgumentError", sp_sprintf("invalid radix %lld", (long long)base));
  sp_bigint_init_ctx();
  size_t nlimbs = (a->mpz.sn == 0 || !a->mpz.p) ? 0 : a->mpz.sz;
  while (nlimbs > 0 && a->mpz.p[nlimbs - 1] == 0) nlimbs--;
  if (nlimbs == 0) {
    intptr_t *buf = (intptr_t *)malloc(sizeof(intptr_t));
    if (!buf) sp_oom_die();
    buf[0] = 0;
    *out = buf;
    return 1;
  }
  const mp_limb *src = a->mpz.p;
  mp_limb top = src[nlimbs - 1];
  unsigned topbits = 0;
  for (mp_limb t = top; t; t >>= 1) topbits++;
  if (nlimbs - 1 > (SIZE_MAX - topbits) / DIG_SIZE) sp_oom_die();
  size_t nbits = (nlimbs - 1) * (size_t)DIG_SIZE + (size_t)topbits;

  uint64_t ubase = (uint64_t)base;
  /* Fast path 1: power-of-2 base (2^k). Extract k-bit slices straight from
     limbs in O(limbs + digits) with zero divisions and zero mpz_t scratch. */
  if ((ubase & (ubase - 1)) == 0) {
    unsigned k = 0;
    for (uint64_t t = ubase; t > 1; t >>= 1) k++;
    size_t ndigits = (nbits - 1) / k + 1;
    if (ndigits > (size_t)INTPTR_MAX || ndigits > SIZE_MAX / sizeof(intptr_t)) sp_oom_die();
    intptr_t *buf = (intptr_t *)malloc(sizeof(intptr_t) * ndigits);
    if (!buf) sp_oom_die();
    if (k <= 32) {
      uint64_t mask = (UINT64_C(1) << k) - 1;
      uint64_t acc = 0;
      unsigned acc_bits = 0;
      size_t n = 0;
      for (size_t i = 0; i < nlimbs; i++) {
        acc |= (uint64_t)src[i] << acc_bits;
        acc_bits += (i + 1 < nlimbs) ? (unsigned)DIG_SIZE : topbits;
        while (acc_bits >= k) {
          buf[n++] = (intptr_t)(acc & mask);
          acc >>= k;
          acc_bits -= k;
        }
      }
      if (acc_bits > 0) buf[n++] = (intptr_t)acc;
      *out = buf;
      return (intptr_t)n;
    } else {
      uint64_t mask = (k >= 64) ? ~UINT64_C(0) : ((UINT64_C(1) << k) - 1);
      for (size_t d = 0; d < ndigits; d++) {
        size_t bit_pos = d * k;
        size_t li = bit_pos / DIG_SIZE;
        unsigned bo = (unsigned)(bit_pos % DIG_SIZE);
        uint64_t val = (uint64_t)src[li] >> bo;
        unsigned got = (unsigned)DIG_SIZE - bo;
        li++;
        while (got < k && li < nlimbs) {
          val |= (uint64_t)src[li] << got;
          got += (unsigned)DIG_SIZE;
          li++;
        }
        buf[d] = (intptr_t)(val & mask);
      }
      *out = buf;
      return (intptr_t)ndigits;
    }
  }

  /* Tight upper bound on digit count: floor(log2(base)) bits per digit. */
  unsigned b_bits = 0;
  for (uint64_t t = ubase; t > 1; t >>= 1) b_bits++;
  size_t cap = (nbits - 1) / b_bits + 1;
  if (cap > (size_t)INTPTR_MAX || cap > SIZE_MAX / sizeof(intptr_t)) sp_oom_die();
  intptr_t *buf = (intptr_t *)malloc(sizeof(intptr_t) * cap);
  if (!buf) sp_oom_die();

  /* Fast path 2: base <= UINT32_MAX (including base 10). Divide limbs in-place
     by the largest power chunk_base = base^chunk_digits <= UINT32_MAX, then
     unpack chunk_digits base-digits per 32-bit remainder. */
  if (ubase <= UINT32_MAX) {
    uint32_t b32 = (uint32_t)ubase;
    uint32_t chunk_base = b32;
    unsigned chunk_digits = 1;
    while (chunk_base <= UINT32_MAX / b32) {
      chunk_base *= b32;
      chunk_digits++;
    }
    mp_limb stack_limbs[64];
    mp_limb *limbs = stack_limbs;
    if (nlimbs > 64) {
      if (nlimbs > SIZE_MAX / sizeof(mp_limb)) { free(buf); sp_oom_die(); }
      limbs = (mp_limb *)malloc(nlimbs * sizeof(mp_limb));
      if (!limbs) { free(buf); sp_oom_die(); }
    }
    memcpy(limbs, src, nlimbs * sizeof(mp_limb));
    size_t rem_limbs = nlimbs;
    size_t n = 0;
    while (rem_limbs > 0) {
      uint64_t rem = 0;
      for (size_t i = rem_limbs; i-- > 0; ) {
        rem = (rem << DIG_SIZE) | limbs[i];
        limbs[i] = (mp_limb)(rem / chunk_base);
        rem %= chunk_base;
      }
      while (rem_limbs > 0 && limbs[rem_limbs - 1] == 0) rem_limbs--;
      uint32_t r32 = (uint32_t)rem;
      if (rem_limbs > 0) {
        for (unsigned j = 0; j < chunk_digits; j++) {
          buf[n++] = (intptr_t)(r32 % b32);
          r32 /= b32;
        }
      } else {
        while (r32 > 0) {
          buf[n++] = (intptr_t)(r32 % b32);
          r32 /= b32;
        }
      }
    }
    if (limbs != stack_limbs) free(limbs);
    *out = buf;
    return (intptr_t)n;
  }

  /* General fallback for base > UINT32_MAX (non-power-of-2). */
  size_t n = 0;
  mpz_t q, bb, next_q, r;
  mpz_init_set(sp_mpz_ctx, &q, &a->mpz);
  usign(&q);
  mpz_init_set_int(sp_mpz_ctx, &bb, (mrb_int)base);
  mpz_init(sp_mpz_ctx, &next_q);
  mpz_init(sp_mpz_ctx, &r);
  while (!zero_p(&q)) {
    udiv(sp_mpz_ctx, &next_q, &r, &q, &bb);
    if (n == cap) {
      if (cap > (size_t)INTPTR_MAX / 2 || cap > SIZE_MAX / (2 * sizeof(intptr_t))) goto oom;
      cap *= 2;
      intptr_t *nb = (intptr_t *)realloc(buf, sizeof(intptr_t) * cap);
      if (!nb) goto oom;
      buf = nb;
    }
    uint64_t dv = 0;
    for (size_t i = 0; i < r.sz && i * DIG_SIZE < 64; i++)
      dv |= ((uint64_t)r.p[i]) << (i * DIG_SIZE);
    buf[n++] = (intptr_t)dv;
    mpz_move(sp_mpz_ctx, &q, &next_q);
    usign(&q);
  }
  mpz_clear(sp_mpz_ctx, &r);
  mpz_clear(sp_mpz_ctx, &next_q);
  mpz_clear(sp_mpz_ctx, &bb);
  mpz_clear(sp_mpz_ctx, &q);
  *out = buf;
  return (intptr_t)n;
oom:
  mpz_clear(sp_mpz_ctx, &r);
  mpz_clear(sp_mpz_ctx, &next_q);
  mpz_clear(sp_mpz_ctx, &bb);
  mpz_clear(sp_mpz_ctx, &q);
  free(buf);
  sp_oom_die();
}
