/* sp_format.c -- cold value-type display helpers (see sp_format.h).
   Self-contained: the shared value types (sp_types.h) + string allocator
   (sp_alloc.h) + libc formatting, and sp_time.c's Time renderer. */
#include "sp_format.h"
#include "sp_alloc.h"   /* sp_str_alloc_raw, sp_raise_cls, <math.h> for cos/sin/sqrt */
#include "sp_dtoa.h"    /* sp_format_float (locale-independent %g) */
#include <stdio.h>
#include <string.h>
#include <limits.h>   /* INT_MAX: the exponent CRuby reads */
#include "sp_time.h"   /* sp_timev_inspect_v / sp_timev_to_s_v */
#include "sp_range.h"  /* sp_range_inspect */

/* Format a non-negative Complex-component magnitude the way MRI does: infinite
   and NaN values become the Ruby names Infinity/NaN (not C's inf/nan), a
   Float-classed component (is_f) renders Ruby-float style ("2.0"), a whole
   Integer-classed value stays integer-looking, else %g. Returns the length.
   `out` is the caller's stack buffer, not a String: it is not rooted (the
   collector's mark read the byte before the array for a tag, and could have
   taken a neighbouring local's byte for one). */
/* A signed 128-bit integer for the exact parts: the compiler's where it has
   one, else two 64-bit halves with the same results (a 32-bit target). */
#if SP_HAVE_INT128
typedef sp_int128 sp_cplx_i128;
static sp_cplx_i128 sp_cplx_w_i64(int64_t v) { return v; }
static int sp_cplx_w_fits_i64(sp_cplx_i128 v) { return v >= INT64_MIN && v <= INT64_MAX; }
static int64_t sp_cplx_w_low(sp_cplx_i128 v) { return (int64_t)v; }
static int sp_cplx_w_eq(sp_cplx_i128 x, sp_cplx_i128 y) { return x == y; }
static sp_cplx_i128 sp_cplx_w_from_d(double d) { return (sp_cplx_i128)d; }
static double sp_cplx_w_to_d(sp_cplx_i128 v) { return (double)v; }
static int sp_cplx_w_add(sp_cplx_i128 x, sp_cplx_i128 y, sp_cplx_i128 *r) { return __builtin_add_overflow(x, y, r); }
static int sp_cplx_w_mul(sp_cplx_i128 x, sp_cplx_i128 y, sp_cplx_i128 *r) { return __builtin_mul_overflow(x, y, r); }
static sp_cplx_i128 sp_cplx_w_neg(sp_cplx_i128 v) { return -v; }
#else
typedef struct { uint64_t lo, hi; } sp_cplx_i128;
static sp_cplx_i128 sp_cplx_w_i64(int64_t v) { sp_cplx_i128 r = { (uint64_t)v, v < 0 ? UINT64_MAX : 0 }; return r; }
static int sp_cplx_w_isneg(sp_cplx_i128 v) { return (int)(v.hi >> 63); }
static sp_cplx_i128 sp_cplx_w_neg(sp_cplx_i128 v) { sp_cplx_i128 r = { ~v.lo + 1, ~v.hi + (v.lo == 0) }; return r; }
static int sp_cplx_w_fits_i64(sp_cplx_i128 v) { return v.hi == ((v.lo >> 63) ? UINT64_MAX : 0); }
static int64_t sp_cplx_w_low(sp_cplx_i128 v) { return (int64_t)v.lo; }
static int sp_cplx_w_eq(sp_cplx_i128 x, sp_cplx_i128 y) { return x.lo == y.lo && x.hi == y.hi; }
/* d toward zero; the caller keeps |d| below 2**127 */
static sp_cplx_i128 sp_cplx_w_from_d(double d) {
  double a = trunc(fabs(d));
  sp_cplx_i128 r;
  r.hi = (uint64_t)(a / 18446744073709551616.0);
  r.lo = (uint64_t)(a - (double)r.hi * 18446744073709551616.0);
  return d < 0 ? sp_cplx_w_neg(r) : r;
}
/* rounded once, to nearest: the bits shifted out only tell whether any is set */
static double sp_cplx_w_to_d(sp_cplx_i128 v) {
  int neg = sp_cplx_w_isneg(v);
  if (neg) v = sp_cplx_w_neg(v);
  double d;
  if (!v.hi) d = (double)v.lo;
  else {
    int s = 64 - __builtin_clzll(v.hi);
    uint64_t top = s == 64 ? v.hi : (v.hi << (64 - s)) | (v.lo >> s);
    uint64_t out = s == 64 ? v.lo : v.lo << (64 - s);
    d = ldexp((double)(top | (out != 0)), s);
  }
  return neg ? -d : d;
}
static int sp_cplx_w_add(sp_cplx_i128 x, sp_cplx_i128 y, sp_cplx_i128 *r) {
  int sx = sp_cplx_w_isneg(x), sy = sp_cplx_w_isneg(y);
  r->lo = x.lo + y.lo;
  r->hi = x.hi + y.hi + (r->lo < x.lo);
  return sx == sy && sp_cplx_w_isneg(*r) != sx;
}
static sp_cplx_i128 sp_cplx_w_umul64(uint64_t x, uint64_t y) {
  uint64_t xl = (uint32_t)x, xh = x >> 32, yl = (uint32_t)y, yh = y >> 32;
  uint64_t ll = xl * yl, lh = xl * yh, hl = xh * yl;
  uint64_t mid = (ll >> 32) + (uint32_t)lh + (uint32_t)hl;
  sp_cplx_i128 r = { (mid << 32) | (uint32_t)ll, xh * yh + (lh >> 32) + (hl >> 32) + (mid >> 32) };
  return r;
}
static int sp_cplx_w_mul(sp_cplx_i128 x, sp_cplx_i128 y, sp_cplx_i128 *r) {
  int neg = sp_cplx_w_isneg(x) != sp_cplx_w_isneg(y);
  if (sp_cplx_w_isneg(x)) x = sp_cplx_w_neg(x);
  if (sp_cplx_w_isneg(y)) y = sp_cplx_w_neg(y);
  if (x.hi && y.hi) return 1;
  if (y.hi) { sp_cplx_i128 t = x; x = y; y = t; }
  sp_cplx_i128 low = sp_cplx_w_umul64(x.lo, y.lo), cross = sp_cplx_w_umul64(x.hi, y.lo);
  if (cross.hi || low.hi + cross.lo < low.hi) return 1;
  low.hi += cross.lo;
  if (low.hi >> 63 && !(neg && low.hi == (UINT64_C(1) << 63) && !low.lo)) return 1;
  *r = neg ? sp_cplx_w_neg(low) : low;
  return 0;
}
#endif
/* ---- exact Integer parts ----
   Each operation computes the doubles, and then makes an Integer part exact
   where each operand part is exact and the result can be held: in the int64
   companion, or past int64 where a double equals the result. Elsewhere the
   part is the rounded double. */
/* The Integer a part holds, where it holds one exactly */
static int sp_cplx_exact(const sp_Complex *c, int im, sp_cplx_i128 *v) {
  if (c->fl & (im ? SP_CPLX_IM_F : SP_CPLX_RE_F)) return 0;
  if (c->xl & (im ? SP_CPLX_IM_X : SP_CPLX_RE_X)) { *v = sp_cplx_w_i64(im ? c->imi : c->rei); return 1; }
  if (c->xl & (im ? SP_CPLX_IM_Q : SP_CPLX_RE_Q)) return 0;
  sp_float d = im ? c->im : c->re;
  if (!(d < SP_CPLX_EXACT && d > -SP_CPLX_EXACT && d == floor(d))) return 0;
  *v = sp_cplx_w_from_d(d);
  return 1;
}
static void sp_cplx_keep(sp_Complex *c, int im, sp_cplx_i128 v);
/* the parts of a result computed in doubles, marked as rounded until
   sp_cplx_keep holds an exact value */
static void sp_cplx_unsure(sp_Complex *c) {
  if (!(c->fl & SP_CPLX_RE_F)) c->xl |= SP_CPLX_RE_Q;
  if (!(c->fl & SP_CPLX_IM_F)) c->xl |= SP_CPLX_IM_Q;
}
static void sp_cplx_keep(sp_Complex *c, int im, sp_cplx_i128 v) {
  unsigned char xb = im ? SP_CPLX_IM_X : SP_CPLX_RE_X;
  int64_t n = 0;
  sp_float d;
  int wide = 0;
  if (sp_cplx_w_fits_i64(v)) {
    n = sp_cplx_w_low(v);
    d = (sp_float)n;
    wide = n >= SP_CPLX_EXACT || n <= -SP_CPLX_EXACT;
  }
  else {
    d = (sp_float)sp_cplx_w_to_d(v);
    if (!(d < 1.7e38 && d > -1.7e38) || !sp_cplx_w_eq(sp_cplx_w_from_d(d), v)) return;
  }
  c->xl &= (unsigned char)~(xb | (im ? SP_CPLX_IM_Q : SP_CPLX_RE_Q));
  if (wide) c->xl |= xb;
  if (im) { c->im = d; c->imi = wide ? n : 0; } else { c->re = d; c->rei = wide ? n : 0; }
}
/* a part negated in place */
static void sp_cplx_negate(sp_Complex *c, int im) {
  sp_cplx_i128 v;
  int exact = sp_cplx_exact(c, im, &v);
  c->xl &= (unsigned char)~(im ? SP_CPLX_IM_X : SP_CPLX_RE_X);
  if (im) c->im = -c->im; else c->re = -c->re;
  if (exact) sp_cplx_keep(c, im, sp_cplx_w_neg(v));
}
sp_bool sp_complex_exact_p(sp_Complex c) {
  sp_cplx_i128 v;
  return sp_cplx_exact(&c, 0, &v) && sp_cplx_exact(&c, 1, &v);
}
/* Complex#+ and #-, per part */
static sp_Complex sp_cplx_addsub(sp_Complex a, sp_Complex b, int sub) {
  sp_Complex c = sp_complex_new(sub ? a.re - b.re : a.re + b.re, sub ? a.im - b.im : a.im + b.im, a.fl | b.fl);
  sp_cplx_unsure(&c);
  for (int im = 0; im < 2; im++) {
    sp_cplx_i128 x, y, r;
    if (!(c.fl & (im ? SP_CPLX_IM_F : SP_CPLX_RE_F)) && sp_cplx_exact(&a, im, &x) && sp_cplx_exact(&b, im, &y) &&
        !sp_cplx_w_add(x, sub ? sp_cplx_w_neg(y) : y, &r))
      sp_cplx_keep(&c, im, r);
  }
  return c;
}
static int sp_complex_mag(char *out, size_t sz, sp_float v, int is_f) {
  if (isinf(v)) return snprintf(out, sz, "Infinity");
  if (isnan(v)) return snprintf(out, sz, "NaN");
  if (is_f) return snprintf(out, sz, "%s", sp_float_to_s(v));
  /* a whole Integer part prints as an Integer whatever its size: past
     2**63 (a product) or past 2**31 (a 32-bit build) through a Bignum.
     v is a finite magnitude here, and the range test comes before the
     cast, since a cast out of range is undefined. */
  if (v == floor(v)) {
    if (v < 9223372036854775808.0) return snprintf(out, sz, "%lld", (long long)v);
    sp_Bigint *b = sp_bigint_new_double(v);
    SP_GC_ROOT(b);
    return snprintf(out, sz, "%s", sp_bigint_to_s(b));
  }
  { char fb[32]; sp_format_float(v, fb, sizeof fb, 'g', -2, '\0'); return snprintf(out, sz, "%s", fb); }
}
/* A part's magnitude as text; answers whether the part is negative (a Float's by its sign bit, a NaN never) */
static int sp_complex_mag_part(char *out, size_t sz, const sp_Complex *c, int im) {
  int is_f = (c->fl & (im ? SP_CPLX_IM_F : SP_CPLX_RE_F)) != 0;
  sp_float v = im ? c->im : c->re;
  if (c->xl & (im ? SP_CPLX_IM_X : SP_CPLX_RE_X)) {
    int64_t e = im ? c->imi : c->rei;
    uint64_t u = e < 0 ? -(uint64_t)e : (uint64_t)e;
    snprintf(out, sz, "%llu", (unsigned long long)u);
    return e < 0;
  }
  int neg = im && is_f ? (signbit(v) && !isnan(v)) : v < 0;   /* an Integer part has no -0 */
  sp_complex_mag(out, sz, im ? (neg ? -v : v) : (v < 0 ? -v : v), is_f);
  return neg;
}
/* Append the imaginary part ("+<mag>i" / "-<mag>i") to buf. MRI inserts a `*`
   before a non-numeric magnitude (Infinity/NaN) so `Infinity*i` stays readable,
   while a plain number is written as `10i`. */
static int sp_complex_imag(char *buf, int n, size_t sz, const sp_Complex *c) {   /* buf: a stack buffer, as above */
  if (n < 0 || (size_t)n >= sz) return 0;
  char mag[352];
  /* The sign of a Float part is its sign bit, which is set for -0.0 (that is
     not < 0): "1-0.0i", not "1+-0.0*i". A NaN is written "+NaN*i" whatever
     its sign bit, as CRuby does. An Integer-classed part has no -0. */
  int neg = sp_complex_mag_part(mag, sizeof mag, c, 1);
  const char *sep = (mag[0] >= '0' && mag[0] <= '9') ? "" : "*";
  return snprintf(buf + n, sz - (size_t)n, "%c%s%si", neg ? '-' : '+', mag, sep);
}
const char *sp_complex_inspect(sp_Complex c) {
  char buf[768], re[352];
  int rneg = sp_complex_mag_part(re, sizeof re, &c, 0);
  int n = snprintf(buf, sizeof buf, "(%s%s", rneg ? "-" : "", re);
  if (n < 0) n = 0; else if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  n += sp_complex_imag(buf, n, sizeof buf, &c);
  if (n < (int)sizeof buf) n += snprintf(buf + n, sizeof(buf) - (size_t)n, ")");
  if (n < 0) n = 0; else if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, buf, n);
  r[n] = 0;
  return r;
}
/* Complex#to_s: bare `re+imi` (no surrounding parens, unlike #inspect). */
const char *sp_complex_to_s(sp_Complex c) {
  char buf[768], re[352];
  int rneg = sp_complex_mag_part(re, sizeof re, &c, 0);
  int n = snprintf(buf, sizeof buf, "%s%s", rneg ? "-" : "", re);
  if (n < 0) n = 0; else if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  n += sp_complex_imag(buf, n, sizeof buf, &c);
  if (n < 0) n = 0; else if (n >= (int)sizeof buf) n = (int)sizeof buf - 1;
  char *r = sp_str_alloc_raw(n + 1);
  memcpy(r, buf, n);
  r[n] = 0;
  return r;
}

const char *sp_rational_inspect(sp_Rational r) {
  char buf[64];
  int n = snprintf(buf, sizeof(buf), "(%lld/%lld)", (long long)r.num, (long long)r.den);
  if (n < 0) n = 0;
  char *o = sp_str_alloc_raw(n + 1);
  memcpy(o, buf, n);
  o[n] = 0;
  return o;
}
/* Rational#to_s: bare `num/den` (no parens, unlike #inspect). */
const char *sp_rational_to_s(sp_Rational r) {
  char buf[64];
  int n = snprintf(buf, sizeof(buf), "%lld/%lld", (long long)r.num, (long long)r.den);
  if (n < 0) n = 0;
  char *o = sp_str_alloc_raw(n + 1);
  memcpy(o, buf, n);
  o[n] = 0;
  return o;
}

/* A boxed Range renders as the typed one does: an open side is left out
   ("..3", "1.."). */
const char *sp_Range_inspect(sp_Range *r) {
  return sp_range_inspect(*r);
}

/* A boxed Time renders as an unboxed one does (lib/sp_time.c): its own
   zone kind and offset, the year in Ruby's form. A gmtime + strftime
   rendering here called every Time UTC, and C's %Y left a year below 1000
   unpadded on glibc. */
const char *sp_Time_inspect(sp_Time *t) {SP_GC_ROOT(t); return sp_timev_inspect_v(*sp_time_fix(t)); }
const char *sp_Time_to_s(sp_Time *t)    {SP_GC_ROOT(t); return sp_timev_to_s_v(*sp_time_fix(t)); }

/* ---- Complex arithmetic ---- */
/* Component-class (fl) propagation mirrors CRuby's numeric tower: add/sub act
   per component, so each Float bit carries through independently; mul/div mix
   all four components, so any Float input floats both results. */
/* Complex.polar: CRuby resolves an angle of exactly 0, pi/2, or pi without
   cos/sin (the magnitude keeps its class, the other component is 0.0);
   any other angle computes both components as Floats. m_is_f carries the
   magnitude's static class from codegen. */
sp_Complex sp_complex_polar(sp_float m, sp_float a, int m_is_f) {
  sp_Complex c = {0};
  int mf = m_is_f ? 1 : 0;
  if (a == 0)      { c.re = m;  c.im = 0.0; c.fl = (unsigned char)((mf ? SP_CPLX_RE_F : 0) | SP_CPLX_IM_F); return c; }
  if (a == (sp_float)M_PI_2) { c.re = 0.0; c.im = m;  c.fl = (unsigned char)(SP_CPLX_RE_F | (mf ? SP_CPLX_IM_F : 0)); return c; }
  if (a == (sp_float)M_PI)   { c.re = -m; c.im = 0.0; c.fl = (unsigned char)((mf ? SP_CPLX_RE_F : 0) | SP_CPLX_IM_F); return c; }
  c.re = m * cos(a); c.im = m * sin(a); c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  return c;
}
sp_Complex sp_complex_pair(sp_Complex a, sp_Complex b) {
  sp_Complex z = sp_complex_new(a.re, b.re, ((a.fl & SP_CPLX_RE_F) ? SP_CPLX_RE_F : 0) | ((b.fl & SP_CPLX_RE_F) ? SP_CPLX_IM_F : 0));
  z.xl = (unsigned char)((a.xl & (SP_CPLX_RE_X | SP_CPLX_RE_Q)) | ((b.xl & SP_CPLX_RE_X) ? SP_CPLX_IM_X : 0) | ((b.xl & SP_CPLX_RE_Q) ? SP_CPLX_IM_Q : 0));
  z.rei = a.rei; z.imi = b.rei;
  return z;
}
static sp_Complex sp_complex_neg_real(sp_Complex m) {
  sp_cplx_negate(&m, 0);
  return m;
}
/* Kernel#Complex(a, b) with a Complex argument: z is a + b*i in doubles; its
   Integer parts, a.re - b.im and a.im + b.re, made exact where both terms are */
sp_Complex sp_complex_plus_i(sp_Complex z, sp_Complex a, sp_Complex b) {
  sp_cplx_unsure(&z);
  for (int im = 0; im < 2; im++) {
    sp_cplx_i128 x, y, r;
    if (!(z.fl & (im ? SP_CPLX_IM_F : SP_CPLX_RE_F)) && sp_cplx_exact(&a, im, &x) && sp_cplx_exact(&b, !im, &y) &&
        !sp_cplx_w_add(x, im ? y : sp_cplx_w_neg(y), &r))
      sp_cplx_keep(&z, im, r);
  }
  return z;
}
sp_Complex sp_complex_polar_c(sp_Complex m, sp_float a) {
  sp_Complex zero = sp_complex_new(0.0, 0.0, SP_CPLX_RE_F);
  if (a == 0) return sp_complex_pair(m, zero);
  if (a == (sp_float)M_PI_2) return sp_complex_pair(zero, m);
  if (a == (sp_float)M_PI) return sp_complex_pair(sp_complex_neg_real(m), zero);
  return sp_complex_polar(m.re, a, m.fl & SP_CPLX_RE_F);
}
sp_Complex sp_complex_add(sp_Complex a, sp_Complex b) { return sp_cplx_addsub(a, b, 0); }
/* One product of Complex#*'s formula as CRuby's safe_mul takes it: a part
   times a zero, where the part is a Float other than NaN, is that zero
   signed by the part (the part read as 1.0 or -1.0), so an infinite part
   times a zero is no NaN. af, bf: the part is a Float. */
static double sp_complex_safe_mul(double a, int af, double b, int bf) {
  int az = a == 0, bz = b == 0;
  if (!az && bz && (af || isinf(a)) && !isnan(a)) a = signbit(a) ? -1.0 : 1.0;
  if (!bz && az && (bf || isinf(b)) && !isnan(b)) b = signbit(b) ? -1.0 : 1.0;
  return a * b;
}
/* x*y where it is known exactly (k: the factor is): a factor of exact 0 makes 0 */
static int sp_cplx_term(int kx, sp_cplx_i128 x, int ky, sp_cplx_i128 y, sp_cplx_i128 *r) {
  sp_cplx_i128 zero = sp_cplx_w_i64(0);
  if ((kx && sp_cplx_w_eq(x, zero)) || (ky && sp_cplx_w_eq(y, zero))) { *r = zero; return 1; }
  return kx && ky && !sp_cplx_w_mul(x, y, r);
}
sp_Complex sp_complex_mul(sp_Complex a, sp_Complex b) {
  sp_Complex c = {0};
  int arf = (a.fl & SP_CPLX_RE_F) != 0, aif = (a.fl & SP_CPLX_IM_F) != 0;
  int brf = (b.fl & SP_CPLX_RE_F) != 0, bif = (b.fl & SP_CPLX_IM_F) != 0;
  c.re = sp_complex_safe_mul(a.re, arf, b.re, brf) - sp_complex_safe_mul(a.im, aif, b.im, bif);
  c.im = sp_complex_safe_mul(a.re, arf, b.im, bif) + sp_complex_safe_mul(a.im, aif, b.re, brf);
  c.fl = (a.fl | b.fl) ? (SP_CPLX_RE_F | SP_CPLX_IM_F) : 0;
  sp_cplx_unsure(&c);
  sp_cplx_i128 ar, ai, br, bi, p, q, r;
  if (c.fl) return c;
  int kar = sp_cplx_exact(&a, 0, &ar), kai = sp_cplx_exact(&a, 1, &ai);
  int kbr = sp_cplx_exact(&b, 0, &br), kbi = sp_cplx_exact(&b, 1, &bi);
  if (sp_cplx_term(kar, ar, kbr, br, &p) && sp_cplx_term(kai, ai, kbi, bi, &q) && !sp_cplx_w_add(p, sp_cplx_w_neg(q), &r))
    sp_cplx_keep(&c, 0, r);
  if (sp_cplx_term(kar, ar, kbi, bi, &p) && sp_cplx_term(kai, ai, kbr, br, &q) && !sp_cplx_w_add(p, q, &r))
    sp_cplx_keep(&c, 1, r);
  return c;
}
/* Complex * a real number (Integer, Float or Rational): each part times the
   real, as CRuby's Complex#* does for a real argument, so each part keeps
   its own kind: Complex(1.0, 2) * 3 is (3.0+6i). The Complex * Complex
   formula above made both parts Float when either side had a Float part.
   is_f: the real is a Float (or a Rational, which a part keeps in its Float
   slot). */
sp_Complex sp_complex_mul_ri(sp_Complex a, int64_t n) {
  sp_Complex c = sp_complex_new(a.re * (sp_float)n, a.im * (sp_float)n, a.fl);
  /* an Integer part has no -0 */
  if (!(c.fl & SP_CPLX_RE_F)) c.re += 0.0;
  if (!(c.fl & SP_CPLX_IM_F)) c.im += 0.0;
  sp_cplx_unsure(&c);
  for (int im = 0; im < 2; im++) {
    sp_cplx_i128 x, r;
    if (sp_cplx_exact(&a, im, &x) && !sp_cplx_w_mul(x, sp_cplx_w_i64(n), &r)) sp_cplx_keep(&c, im, r);
  }
  return c;
}
sp_Complex sp_complex_mul_r(sp_Complex a, sp_float v, int is_f) {
  if (!is_f && v <= SP_CPLX_EXACT && v >= -SP_CPLX_EXACT && v == floor(v)) return sp_complex_mul_ri(a, (int64_t)v);
  sp_Complex c = sp_complex_new(a.re * v, a.im * v, a.fl | (is_f ? (SP_CPLX_RE_F | SP_CPLX_IM_F) : 0));
  /* an Integer part has no -0: Complex(-1, 2) * 0 is (0+0i), and its
     parts times 1.0 are 0.0, not -0.0 */
  if (!(c.fl & SP_CPLX_RE_F)) c.re += 0.0;
  if (!(c.fl & SP_CPLX_IM_F)) c.im += 0.0;
  sp_cplx_unsure(&c);
  return c;
}
/* An Integer (evaluated first) times a Complex. CRuby multiplies each part
   only for a Fixnum (-2**62 <= n < 2**62): 3 * Complex(1.0, 2) is (3.0+6i).
   A larger Integer becomes Complex(n, 0) and runs the Complex formula, so a
   Float part makes both parts Float. */
sp_Complex sp_complex_imul(int64_t n, sp_Complex a) {
  if (n < -4611686018427387904LL || n > 4611686018427387903LL) {
    sp_Complex r = sp_complex_new((sp_float)n, 0, 0);
    sp_cplx_keep(&r, 0, sp_cplx_w_i64(n));
    return sp_complex_mul(r, a);
  }
  return sp_complex_mul_ri(a, n);
}
/* A Float or a Rational (evaluated first) times a Complex: CRuby runs the
   Complex formula on Complex(v, 0), so both parts are Float, and:
   - real = v*re - 0*im, imaginary = v*im + 0*re, with an exact Integer 0;
     0 times an Integer part is an exact 0 and changes nothing, 0 times a
     Float part is a 0.0 with that part's sign (NaN for a NaN part), so
     3.0 * Complex(-0.0, -1.0) is (0.0-3.0i) and 3.0 * Complex(NaN, 1) is
     (NaN+NaN*i);
   - a non-NaN Float times a zero (and a zero times a non-NaN Float part)
     uses only the sign of the nonzero side, so Infinity * 0.0 is 0.0, not
     NaN: 0.0 * Complex(Infinity, 1) is (0.0+0.0i). */
static sp_float sp_complex_fmul_term(sp_float v, sp_float p, int p_is_f) {
  if (v != 0 && p == 0 && !isnan(v)) return copysign(1.0, v) * p;
  if (v == 0 && p != 0 && p_is_f && !isnan(p)) return v * copysign(1.0, p);
  return v * p;
}
static sp_float sp_complex_zero_term(sp_float p) { return isnan(p) ? p : copysign(0.0, p); }
sp_Complex sp_complex_fmul(sp_float v, sp_Complex a) {
  int re_f = a.fl & SP_CPLX_RE_F, im_f = a.fl & SP_CPLX_IM_F;
  sp_Complex c = {0};
  c.re = sp_complex_fmul_term(v, a.re, re_f);
  if (im_f) c.re = c.re - sp_complex_zero_term(a.im);
  c.im = sp_complex_fmul_term(v, a.im, im_f);
  if (re_f) c.im = c.im + sp_complex_zero_term(a.re);
  c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  return c;
}
sp_Complex sp_complex_conjugate(sp_Complex a) {
  sp_Complex c = a;
  sp_cplx_negate(&c, 1);
  return c;
}
sp_Complex sp_complex_sub(sp_Complex a, sp_Complex b) { return sp_cplx_addsub(a, b, 1); }
/* With both divisor parts Integers below 2**53, CRuby's exact Rationals for
   f_divide, reduced before each multiplication and converted as Rational#to_f */
typedef struct { uint64_t hi, lo; } sp_cdiv_u128;
static int sp_cdiv_int(sp_float v, sp_float lim) { return fabs(v) < lim && v == floor(v); }
static uint64_t sp_cdiv_gcd(uint64_t a, uint64_t b) { while (b) { uint64_t t = a % b; a = b; b = t; } return a; }
static uint64_t sp_cdiv_mag(sp_float v) { return (uint64_t)fabs(v); }
static sp_cdiv_u128 sp_cdiv_mul(uint64_t a, uint64_t b) {
  uint64_t al = a & 0xffffffffu, ah = a >> 32, bl = b & 0xffffffffu, bh = b >> 32;
  uint64_t ll = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
  uint64_t mid = (ll >> 32) + (lh & 0xffffffffu) + (hl & 0xffffffffu);
  sp_cdiv_u128 r;
  r.lo = (mid << 32) | (ll & 0xffffffffu);
  r.hi = hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
  return r;
}
static sp_cdiv_u128 sp_cdiv_add(sp_cdiv_u128 x, sp_cdiv_u128 y) {
  sp_cdiv_u128 r; r.lo = x.lo + y.lo; r.hi = x.hi + y.hi + (r.lo < x.lo); return r;
}
/* the double nearest x, as a Bignum converts */
static sp_float sp_cdiv_to_f(sp_cdiv_u128 x) {
  if (!x.hi) return (sp_float)x.lo;
  int lz = SP_CLZ64(x.hi);
  uint64_t top = lz ? (x.hi << lz) | (x.lo >> (64 - lz)) : x.hi;
  if (lz ? (x.lo << lz) != 0 : x.lo != 0) top |= 1;   /* the bits below, as one sticky bit */
  return ldexp((sp_float)top, 64 - lz);
}
/* the reduced x / den (den > 0) as Rational#to_f divides it */
static sp_float sp_cdiv_q(int neg, sp_cdiv_u128 x, uint64_t den) {
  sp_float q = sp_cdiv_to_f(x) / (sp_float)den;
  return neg ? -q : q;
}
#define SP_CDIV_LIM 9007199254740992.0   /* 2**53 */
static sp_float sp_cdiv_unsigned(sp_float v) { return v == 0 ? 0.0 : v; }
/* r = num / den, the ratio of the divisor's parts; b_int is 2 on the exact path */
static sp_float sp_complex_div_ratio(int b_int, sp_float num, sp_float den) {
  if (b_int == 2) {
    uint64_t n = sp_cdiv_mag(num), d = sp_cdiv_mag(den), g;
    if (n == 0) return 0.0;
    g = sp_cdiv_gcd(n, d);
    sp_cdiv_u128 x = { 0, n / g };
    return sp_cdiv_q((num < 0) != (den < 0), x, d / g);
  }
  return b_int ? sp_cdiv_unsigned(num / den) : num / den;
}
/* n = den * (1 + r * r), which is (num * num + den * den) / den. With
   g = gcd(num, den), num = g * a, den = g * b and h = gcd(g, b), the reduced
   form is (a * num / h + b * den / h) / (b / h). */
static sp_float sp_complex_div_norm(int b_int, sp_float num, sp_float den, sp_float r) {
  if (b_int == 2) {
    uint64_t n = sp_cdiv_mag(num), d = sp_cdiv_mag(den), g = sp_cdiv_gcd(n, d);
    uint64_t a = n / g, b = d / g, h = sp_cdiv_gcd(g, b);
    sp_cdiv_u128 t = sp_cdiv_add(sp_cdiv_mul(a, n / h), sp_cdiv_mul(b, d / h));
    return sp_cdiv_q(den < 0, t, b / h);
  }
  return b_int ? ((num * num) + (den * den)) / den : den * (1 + r * r);
}
/* a part p of the dividend times r: exact when p and the divisor parts are
   Integers, as Integer * Rational is in CRuby */
static sp_float sp_complex_div_term(sp_float p, int p_int, int b_int, sp_float num, sp_float den, sp_float r) {
  if (p_int && b_int == 2 && sp_cdiv_int(p, 18446744073709551616.0)) {
    uint64_t up = sp_cdiv_mag(p), un = sp_cdiv_mag(num), ud = sp_cdiv_mag(den), g;
    if (up == 0 || un == 0) return 0.0;
    g = sp_cdiv_gcd(un, ud); un /= g; ud /= g;
    g = sp_cdiv_gcd(up, ud); up /= g; ud /= g;
    return sp_cdiv_q(((p < 0) != (num < 0)) != (den < 0), sp_cdiv_mul(up, un), ud);
  }
  return (p_int && b_int) ? sp_cdiv_unsigned((p * num) / den) : p * r;
}
/* x + y or x - y as complex.c's f_add and f_sub. A kind is 0 for an Integer,
   1 for a Rational and 2 for a Float; an Integer 0 operand leaves the other
   one unchanged, and a zero with no Float operand has no sign. */
static sp_float sp_cdiv_addsub(sp_float x, int xk, sp_float y, int yk, int sub) {
  if (yk == 0 && y == 0) return x;
  if (!sub && xk == 0 && x == 0) return y;
  sp_float s = sub ? x - y : x + y;
  return (xk < 2 && yk < 2) ? sp_cdiv_unsigned(s) : s;
}
/* Complex#/ by a Complex, as CRuby's f_divide computes it: Smith's method
   when a part is a Float. With only Integer parts, CRuby returns the exact
   Rational, which the conjugate formula approximates in Floats. */
static sp_Complex sp_complex_div_f(sp_Complex a, sp_Complex b) {
  sp_Complex c = {0};
  if (!(a.fl | b.fl)) {
    sp_float d = (b.re * b.re) + (b.im * b.im);
    c.re = ((a.re * b.re) + (a.im * b.im)) / d; c.im = ((a.im * b.re) - (a.re * b.im)) / d;
    c.fl = 0;
    return c;
  }
  int b_int = !(b.fl & (SP_CPLX_RE_F | SP_CPLX_IM_F));
  if (b_int && sp_cdiv_int(b.re, SP_CDIV_LIM) && sp_cdiv_int(b.im, SP_CDIV_LIM) && (b.re != 0 || b.im != 0)) b_int = 2;
  int re_int = !(a.fl & SP_CPLX_RE_F), im_int = !(a.fl & SP_CPLX_IM_F);
  int re_k = re_int ? 0 : 2, im_k = im_int ? 0 : 2;
  int re_tk = (re_int && b_int) ? 1 : 2, im_tk = (im_int && b_int) ? 1 : 2;
  if (fabs(b.re) > fabs(b.im)) {
    sp_float r = sp_complex_div_ratio(b_int, b.im, b.re);
    sp_float n = sp_complex_div_norm(b_int, b.im, b.re, r);
    c.re = sp_cdiv_addsub(a.re, re_k, sp_complex_div_term(a.im, im_int, b_int, b.im, b.re, r), im_tk, 0) / n;
    c.im = sp_cdiv_addsub(a.im, im_k, sp_complex_div_term(a.re, re_int, b_int, b.im, b.re, r), re_tk, 1) / n;
  }
  else {
    sp_float r = sp_complex_div_ratio(b_int, b.re, b.im);
    sp_float n = sp_complex_div_norm(b_int, b.re, b.im, r);
    c.re = sp_cdiv_addsub(sp_complex_div_term(a.re, re_int, b_int, b.re, b.im, r), re_tk, a.im, im_k, 0) / n;
    c.im = sp_cdiv_addsub(sp_complex_div_term(a.im, im_int, b_int, b.re, b.im, r), im_tk, a.re, re_k, 1) / n;
  }
  c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  return c;
}
/* Complex divided by a real scalar divides each component -- unlike the
   conjugate formula, this yields Infinity (not NaN) when the divisor is 0.0,
   matching MRI's Complex#/ against a Float. */
sp_Complex sp_complex_div_real(sp_Complex a, sp_float b) {
  sp_Complex c = {0}; c.re = a.re / b; c.im = a.im / b; c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F; return c;
}
/* Complex divided by an Integer follows integer zero-division rules: dividing
   by 0 raises ZeroDivisionError, as in MRI (a Float divisor gives Infinity).
   An Integer part stays an Integer when b divides it, else it becomes a
   Rational (Integer#quo), which a Complex keeps in its Float slot with the
   Float flag, as Complex(Rational(5, 2), 0) does: so Complex(5, 9) / 2 is
   eql? to Complex(Rational(5, 2), Rational(9, 2)), and Complex(4, 8) / 2 is
   (2+4i). */
static sp_Complex sp_complex_div_i(sp_Complex a, sp_int b) {
  if (b == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  sp_Complex c = {0}; c.re = a.re / (sp_float)b; c.im = a.im / (sp_float)b; c.fl = a.fl;
  if (c.re != floor(c.re)) c.fl |= SP_CPLX_RE_F;
  if (c.im != floor(c.im)) c.fl |= SP_CPLX_IM_F;
  return c;
}
/* An Integer part of a quotient, computed in doubles so far: the exact one
   where den divides the exact Integer num, else marked as rounded */
static void sp_cplx_quo(sp_Complex *c, int im, int known, int64_t num, int64_t den) {
  if (known && den == -1) { c->fl &= (unsigned char)~(im ? SP_CPLX_IM_F : SP_CPLX_RE_F); sp_cplx_keep(c, im, sp_cplx_w_neg(sp_cplx_w_i64(num))); }
  else if (known && den != 0 && num % den == 0) { c->fl &= (unsigned char)~(im ? SP_CPLX_IM_F : SP_CPLX_RE_F); sp_cplx_keep(c, im, sp_cplx_w_i64(num / den)); }
  else c->xl |= im ? SP_CPLX_IM_Q : SP_CPLX_RE_Q;
}
sp_Complex sp_complex_div_int(sp_Complex a, sp_int b) {
  sp_Complex c = sp_complex_div_i(a, b);
  for (int im = 0; im < 2; im++) {
    if (a.fl & (im ? SP_CPLX_IM_F : SP_CPLX_RE_F)) continue;
    sp_cplx_i128 x;
    int known = sp_cplx_exact(&a, im, &x);
    sp_cplx_quo(&c, im, known, known ? sp_cplx_w_low(x) : 0, b);
  }
  return c;
}
/* by a Complex: a divisor with no imaginary part divides each part; another
   gives (a * conjugate(b)) / |b|**2 where all three fit int64 */
sp_Complex sp_complex_div(sp_Complex a, sp_Complex b) {
  sp_Complex c = sp_complex_div_f(a, b);
  if (a.fl | b.fl) return c;
  sp_cplx_i128 ar, ai, br, bi, p, q, den, num;
  int ka = sp_cplx_exact(&a, 0, &ar), kb = sp_cplx_exact(&a, 1, &ai);
  int known = sp_cplx_exact(&b, 0, &br) && sp_cplx_exact(&b, 1, &bi);
  if (known && sp_cplx_w_eq(bi, sp_cplx_w_i64(0))) {
    int64_t d = sp_cplx_w_low(br);
    sp_cplx_quo(&c, 0, ka && d != 0, ka ? sp_cplx_w_low(ar) : 0, d);
    sp_cplx_quo(&c, 1, kb && d != 0, kb ? sp_cplx_w_low(ai) : 0, d);
    return c;
  }
  known = known && ka && kb && !sp_cplx_w_mul(br, br, &p) && !sp_cplx_w_mul(bi, bi, &q) && !sp_cplx_w_add(p, q, &den) &&
          sp_cplx_w_fits_i64(den) && !sp_cplx_w_eq(den, sp_cplx_w_i64(0));
  for (int im = 0; im < 2; im++) {
    int k = known && !sp_cplx_w_mul(im ? ai : ar, br, &p) && !sp_cplx_w_mul(im ? ar : ai, bi, &q) &&
            !sp_cplx_w_add(p, im ? sp_cplx_w_neg(q) : q, &num) && sp_cplx_w_fits_i64(num);
    sp_cplx_quo(&c, im, k, k ? sp_cplx_w_low(num) : 0, k ? sp_cplx_w_low(den) : 0);
  }
  return c;
}
sp_Complex sp_complex_neg(sp_Complex a) {
  sp_Complex c = a;
  sp_cplx_negate(&c, 0);
  sp_cplx_negate(&c, 1);
  return c;
}
sp_float sp_complex_abs2(sp_Complex a) { return (a.re * a.re) + (a.im * a.im); }
/* Complex#abs, as CRuby's rb_complex_abs: the other part's magnitude when a
   part is zero, else Math.hypot */
sp_float sp_complex_abs(sp_Complex a) {
  if (a.re == 0.0) return fabs(a.im);
  if (a.im == 0.0) return fabs(a.re);
  return hypot(a.re, a.im);
}
/* Math.sqrt of a Complex, as CRuby's rb_math_sqrt: hypot is the double
   rb_complex_abs returns, and the sign of the imaginary part (f_signbit, no
   sign for NaN) gives the sign of the result's */
sp_Complex sp_complex_math_sqrt(sp_Complex a) {
  int neg = (a.fl & SP_CPLX_IM_F) ? (!isnan(a.im) && signbit(a.im)) : a.im < 0;
  sp_float d = hypot(a.re, a.im);
  sp_Complex c = {0};
  c.im = sqrt((d - a.re) / 2.0);
  c.re = sqrt((d + a.re) / 2.0);
  if (neg) c.im = -c.im;
  c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  return c;
}
/* a part against the other's: two exact Integers exactly, else the doubles,
   as CRuby compares a Complex with a Float part */
static int sp_cplx_part_eq(const sp_Complex *a, const sp_Complex *b, int im) {
  sp_cplx_i128 x, y;
  if (sp_cplx_exact(a, im, &x) && sp_cplx_exact(b, im, &y)) return sp_cplx_w_eq(x, y);
  return im ? a->im == b->im : a->re == b->re;
}
sp_bool sp_complex_eq(sp_Complex a, sp_Complex b) { return sp_cplx_part_eq(&a, &b, 0) && sp_cplx_part_eq(&a, &b, 1); }
/* Integer#fdiv of two Integers, as CRuby's rb_int_fdiv_double: the exact
   quotient, not the receiver's double over the divisor's. Past 2**53 the
   two are divided by their gcd first. A Fixnum (CRuby's, below 2**62) over
   a divisor a double holds exactly, and a Bignum over a Fixnum, divide as
   doubles; anything else is big_fdiv_int's quotient of the receiver scaled
   to 128 bits by the divisor scaled to 64, made here one bit at a time and
   rounded once: the top 54 bits are kept, the rest only tell whether any
   is set. builtins/integer.rb's Integer#fdiv is the same for a typed
   receiver. */
static int sp_fdiv_accurate(uint64_t u) { return u < (UINT64_C(1) << 53); }
static int sp_fdiv_fixnum(int64_t v) { return v >= -(INT64_C(1) << 62) && v < (INT64_C(1) << 62); }
static int sp_fdiv_bits(uint64_t u) { return u ? 64 - __builtin_clzll(u) : 0; }
double sp_int_fdiv(int64_t x, int64_t y) {
  if (y == 0) return (double)x / (double)y;
  uint64_t a = x < 0 ? -(uint64_t)x : (uint64_t)x, b = y < 0 ? -(uint64_t)y : (uint64_t)y;
  int neg = (x < 0) != (y < 0);
  if (!(sp_fdiv_accurate(a) && sp_fdiv_accurate(b))) {
    uint64_t g0 = a, g1 = b;
    while (g1) { uint64_t t = g0 % g1; g0 = g1; g1 = t; }
    if (g0 > 1) { a /= g0; b /= g0; }
  }
  /* (the reduced operands keep their signs: a and b are at most 2**63) */
  int xfix = x < 0 ? a <= (UINT64_C(1) << 62) : a < (UINT64_C(1) << 62);
  int yfix = y < 0 ? b <= (UINT64_C(1) << 62) : b < (UINT64_C(1) << 62);
  if (xfix && yfix && sp_fdiv_accurate(b)) {
    double dx = (double)a, dy = (double)b;
    return neg ? -(dx / dy) : dx / dy;
  }
  if (!xfix && yfix) {
    double dx = (double)a, dy = (double)b;
    return neg ? -(dx / dy) : dx / dy;
  }
  int k = 64 + sp_fdiv_bits(b) - sp_fdiv_bits(a);
  uint64_t m = a / b, r = a % b;
  int drop = 0, sticky = 0;
  while (m >= (UINT64_C(1) << 54)) { sticky |= (int)(m & 1); m >>= 1; drop++; }
  for (int i = 0; i < k; i++) {
    int bit = r >= b - r;
    r = bit ? r - (b - r) : r + r;
    if (drop == 0 && m < (UINT64_C(1) << 53)) m = m + m + (uint64_t)bit;
    else { drop++; sticky |= bit; }
  }
  if (m >= (UINT64_C(1) << 53)) {
    int half = (int)(m & 1);
    m >>= 1; drop++;
    if (half && (sticky || (m & 1))) m++;
  }
  double v = ldexp((double)m, drop - k);
  return neg ? -v : v;
}

/* Complex#fdiv by a Complex, as CRuby's f_divide with f_fdiv: Smith's method
   in Floats, whatever the classes of the parts */
sp_Complex sp_complex_fdiv(sp_Complex a, sp_Complex b) {
  sp_Complex c = {0};
  int re_k = (a.fl & SP_CPLX_RE_F) ? 2 : 0, im_k = (a.fl & SP_CPLX_IM_F) ? 2 : 0;
  if (fabs(b.re) > fabs(b.im)) {
    sp_float r = b.im / b.re, n = b.re * (1 + r * r);
    c.re = sp_cdiv_addsub(a.re, re_k, a.im * r, 2, 0) / n;
    c.im = sp_cdiv_addsub(a.im, im_k, a.re * r, 2, 1) / n;
  }
  else {
    sp_float r = b.re / b.im, n = b.im * (1 + r * r);
    c.re = sp_cdiv_addsub(a.re * r, 2, a.im, im_k, 0) / n;
    c.im = sp_cdiv_addsub(a.im * r, 2, a.re, re_k, 1) / n;
  }
  c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  return c;
}
/* Complex.polar of a Float magnitude and angle, as CRuby's
   f_complex_polar_real: a zero magnitude or angle, and the angles pi, pi/2
   and 3pi/2, give exact parts without cos and sin */
static sp_Complex sp_complex_polar_ff(sp_float x, sp_float y) {
  sp_Complex c = {0}; c.fl = SP_CPLX_RE_F | SP_CPLX_IM_F;
  if (x == 0.0 || y == 0.0) { c.re = x; c.im = 0.0; }
  else if (y == (sp_float)M_PI) { c.re = -x; c.im = 0.0; }
  else if (y == (sp_float)M_PI_2) { c.re = 0.0; c.im = x; }
  else if (y == (sp_float)M_PI_2 + (sp_float)M_PI) {   /* (pi as Math::PI is, a float under SP_USE_FLOAT32) */ c.re = 0.0; c.im = -x; }
  else { c.re = x * cos(y); c.im = x * sin(y); }
  return c;
}
/* z ** e for a real e that is not an Integer, as CRuby's rb_complex_pow:
   the polar form of abs ** e and arg * e */
sp_Complex sp_complex_pow_f(sp_Complex z, sp_float e) {
  return sp_complex_polar_ff(pow(sp_complex_abs(z), e), atan2(z.im, z.re) * e);
}
/* z ** w for a Complex w. An Integer imaginary part of 0 makes w real: an
   integral Integer is the exact integer power, any other the real power.
   Else CRuby's polar form of exp(w.re * log r - w.im * theta) and
   theta * w.re + w.im * log r. */
sp_Complex sp_complex_pow_c(sp_Complex z, sp_Complex w) {
  /* rb_complex_pow treats a zero Complex as an exact zero, whatever the
     classes of its parts, and returns the Integer 1 */
  if (w.re == 0.0 && w.im == 0.0) { sp_Complex one = { 1, 0, 0 }; return one; }
  int real_w = w.im == 0.0 && !(w.fl & SP_CPLX_IM_F);
  if (real_w && w.re == (sp_float)(sp_int)w.re && !(w.fl & SP_CPLX_RE_F))
    return sp_complex_pow(z, (sp_int)w.re);
  if (real_w) return sp_complex_pow_f(z, w.re);
  sp_float lr = log(sp_complex_abs(z));
  sp_float th = atan2(z.im, z.re);
  return sp_complex_polar_ff(exp(w.re * lr - w.im * th), th * w.re + w.im * lr);
}
sp_Complex sp_complex_pow(sp_Complex a, sp_int e) {
  if (e < 0 && a.re == 0.0 && a.im == 0.0)
    sp_raise_cls("ZeroDivisionError", "divided by 0");   /* (#2965) */
  sp_Complex r = { 1, 0, 0 };
  if (e == 0) return r;
  uint64_t k = e < 0 ? (uint64_t)0 - (uint64_t)e : (uint64_t)e;
  sp_Complex base = a;
  int has_r = 0;
  while (k > 0) {
    if (k & 1) { r = has_r ? sp_complex_mul(r, base) : base; has_r = 1; }
    k >>= 1;
    if (k) base = sp_complex_mul(base, base);
  }
  if (e < 0) { sp_Complex one = { 1, 0, 0 }; r = sp_complex_div(one, r); }
  return r;
}
/* Complex ** Rational: a whole-number exponent (den 1) stays exact via the
   integer power; a fractional exponent computes in floats. (#2962) */
sp_Complex sp_complex_pow_rational(sp_Complex z, sp_Rational w) {
  if (w.den == 1) return sp_complex_pow(z, w.num);
  return sp_complex_pow_f(z, sp_rational_to_f(w));
}

/* ---- Rational arithmetic ----
   Intermediate products use a wider type; a result that does not fit back into
   sp_int raises RangeError (mruby promotes to Bigint -- a later phase can too).
   A 128-bit integer covers the 64-bit build (see sp_rat_wide below); int64 covers two int32 operands losslessly. */
/* Lemire's parallel-ctz Stein binary GCD on unsigned magnitudes (v != 0). */
static SP_INLINE uintptr_t sp_rat_ugcd(uintptr_t u, uintptr_t v) {
  if (u == 0) return v;
  if (v == 1) return 1;
  int shift = SP_CTZ64((uint64_t)(u | v));
  u >>= SP_CTZ64((uint64_t)u);
  v >>= SP_CTZ64((uint64_t)v);
  while (u != v) {
    uintptr_t diff = u - v;
    int tz = SP_CTZ64((uint64_t)diff);
    if (u > v) { u = v; v = diff; }
    else { v = (uintptr_t)0 - diff; }
    v >>= tz;
  }
  return u << shift;
}
sp_Rational sp_rational_new(sp_int n, sp_int d) {
  sp_Rational r;
  if (d == 0) { r.num = n; r.den = 0; return r; }
  /* reduced over the magnitudes, taken unsigned, before the sign moves to
     the numerator: negating a -2**63 end first overflowed */
  uintptr_t a = n < 0 ? (uintptr_t)0 - (uintptr_t)n : (uintptr_t)n;
  uintptr_t b = d < 0 ? (uintptr_t)0 - (uintptr_t)d : (uintptr_t)d;
  uintptr_t g = sp_rat_ugcd(a, b);
  if (g > 1) { a /= g; b /= g; }
  uintptr_t neg = (n < 0) != (d < 0);
  if (b > (uintptr_t)INTPTR_MAX || a > (uintptr_t)INTPTR_MAX + neg)
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  r.num = (sp_int)(neg ? (uintptr_t)0 - a : a);
  r.den = (sp_int)b;
  return r;
}
/* Kernel#Rational(String): unlike String#to_r, the whole string must be a
   rational literal -- trailing text, an empty string and a second `/` are all
   ArgumentError, and an exponent is honoured (#3720). The value is built in
   sp_int while it fits; a literal whose digits, scale or exponent do not
   (`Rational("1/12345678901234567890123")`, which wrapped) is valued by
   String#to_r's reader over its text without the `_`s, which answers it
   exactly where the reduced value fits and raises RangeError where not. */
static int sp_rstrict_mul_add(sp_int *v, sp_int mul, sp_int add) {
  intptr_t r;
  if (sp_ckd_mul_iptr(*v, mul, &r) || sp_ckd_add_iptr(r, add, &r)) return 1;
  *v = (sp_int)r;
  return 0;
}
static sp_Rational sp_str_to_r_strict_wide(const char *s) {
  SP_GC_ROOT_STR(s);
  size_t n = strlen(s);
  /* GC string so sp_str_to_r's SP_GC_ROOT_STR reads a valid marker byte and
     an exception (RangeError) cannot leak the copy. */
  char *t = sp_str_alloc(n);
  SP_GC_ROOT_STR(t);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) if (s[i] != '_') t[k++] = s[i];
  t[k] = 0;
  sp_str_set_len(t, k);
  return sp_str_to_r(t);
}
sp_Rational sp_str_to_r_strict(const char *s) { return sp_str_to_r_strict_ex(s, NULL); }
/* ...and with `ovf`, a literal whose value overflows sets *ovf and answers
   0/1 rather than being valued here: --int-overflow=promote values it as
   a big Rational (sp_str_to_r_strict_v) */
/* One number of Kernel#Rational's text, at *pp: digits (`_` between them), a
   fraction and an exponent, as num/den. 0 for no digit; 2 for a zero with an
   exponent past an int, CRuby's "exponent is too large" (a number that is no
   zero overflows, *ovf, and is valued as before). A zero is not scaled: its
   exponent only has to be read. *nz is whether a digit is no zero: once the
   digits overflow they are no longer added up, so *num can be 0 for
   "0.00000000000000000001", which is no zero. */
static int sp_rstrict_number(const char **pp, sp_int *num, sp_int *den, int *ovf, int *nzp) {
  const char *p = *pp;
  int any = 0, nz = 0;
  *num = 0; *den = 1;
  while ((*p >= '0' && *p <= '9') || *p == '_') {
    if (*p != '_') { *ovf |= !*ovf && sp_rstrict_mul_add(num, 10, *p - '0'); any = 1; nz |= *p != '0'; }
    p++;
  }
  if (*p == '.') {
    p++;
    while ((*p >= '0' && *p <= '9') || *p == '_') {
      if (*p != '_') {
        *ovf |= !*ovf && (sp_rstrict_mul_add(num, 10, *p - '0') || sp_rstrict_mul_add(den, 10, 0));
        any = 1; nz |= *p != '0';
      }
      p++;
    }
  }
  if (!any) return 0;
  *nzp = nz;
  if (*p == 'e' || *p == 'E') {
    const char *q = p + 1;
    int esign = 1, anye = 0, big = 0;
    /* in a long long, which holds an int's limits on a build whose sp_int
       is 32 bits: there INT_MAX + 1 was INT_MIN, and every negative exponent
       was past it */
    long long ev = 0;
    if (*q == '+') q++; else if (*q == '-') { esign = -1; q++; }
    while (*q >= '0' && *q <= '9') {
      if (!big && (ev = ev * 10 + (*q - '0')) > (long long)INT_MAX + 1) big = 1;
      q++; anye = 1;
    }
    if (anye) {
      if (big || ev > (esign > 0 ? (long long)INT_MAX : (long long)INT_MAX + 1)) {
        if (!nz) return 2;
        *ovf = 1;
      }
      for (long long k = 0; nz && k < ev && !*ovf; k++) *ovf = sp_rstrict_mul_add(esign > 0 ? num : den, 10, 0);
      p = q;
    }
  }
  *pp = p;
  return 1;
}
static SP_COLD sp_Rational sp_rstrict_fail(const char *cls, const char *msg) {
  if (sp_convert_soft) { sp_convert_failed = 1; return sp_rational_new(0, 1); }
  sp_raise_cls(cls, msg);
  return sp_rational_new(0, 1);
}
static SP_COLD sp_Rational sp_rstrict_bad(const char *s) {
  if (sp_convert_soft) { sp_convert_failed = 1; return sp_rational_new(0, 1); }
  sp_raise_cls("ArgumentError", sp_sprintf("invalid value for convert(): \"%s\"", s));
  return sp_rational_new(0, 1);
}
sp_Rational sp_str_to_r_strict_ex(const char *s, int *ovf_out) {SP_GC_ROOT_STR(s);
  const char *p = s;
  if (!p) return sp_rstrict_fail("TypeError", "can't convert nil into Rational");
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v') p++;
  sp_int sign = 1;
  if (*p == '+') p++;
  else if (*p == '-') { sign = -1; p++; }
  sp_int num = 0, den = 1;
  int ovf = 0, nz = 0;
  int got = sp_rstrict_number(&p, &num, &den, &ovf, &nz);
  if (got == 0) return sp_rstrict_bad(s);
  if (got == 2) return sp_rstrict_fail("ArgumentError", "exponent is too large");
  if (*p == '/') {
    p++;
    /* the denominator is a number of the same form: "1/2.5" is 2/5 */
    sp_int dn = 0, dd = 1;
    /* a zero by its digits, not by dn, which digits past an sp_int leave
       unsummed, and whatever the numerator's overflow */
    int dovf = 0, dnz = 0;
    got = sp_rstrict_number(&p, &dn, &dd, &dovf, &dnz);
    if (got == 0) return sp_rstrict_bad(s);
    if (got == 2) return sp_rstrict_fail("ArgumentError", "exponent is too large");
    if (!dnz) return sp_rstrict_fail("ZeroDivisionError", "divided by 0");
    ovf |= dovf;
    if (!ovf && (sp_rstrict_mul_add(&num, dd, 0) || sp_rstrict_mul_add(&den, dn, 0))) ovf = 1;
  }
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v') p++;
  if (*p) return sp_rstrict_bad(s);
  if (ovf && ovf_out) { *ovf_out = 1; return sp_rational_new(0, 1); }
  /* the text is valid: what the wide reader raises is a value out of range,
     no failed conversion, so exception: false does not soften it, and the
     flag is off before the raise could leave it set */
  if (ovf) { sp_convert_soft = 0; return sp_str_to_r_strict_wide(s); }
  return sp_rational_new(sign * num, den);
}
/* The products of two sp_int fit a 128-bit integer on the 64-bit build and a
   long long on the 32-bit one. A 64-bit build without a 128-bit type
   (sp_compat.h) computes in long long and checks every step, raising the
   RangeError an out-of-range result raises anyway -- earlier than the wide
   type would, for an intermediate the reduction would have brought back. */
#if INTPTR_MAX > 0x7fffffff && SP_HAVE_INT128
typedef sp_int128 sp_rat_wide;
typedef sp_uint128 sp_rat_uwide;
# define SP_RAT_MUL(a, b) ((sp_rat_wide)(a) * (b))
# define SP_RAT_ADD(a, b) ((a) + (b))
# define SP_RAT_SUB(a, b) ((a) - (b))
#elif INTPTR_MAX > 0x7fffffff
typedef long long sp_rat_wide;
typedef unsigned long long sp_rat_uwide;
static void sp_rat_ovf(void) { sp_raise_cls("RangeError", "Rational out of sp_int range"); }
static sp_rat_wide sp_rat_mul_ck(sp_rat_wide a, sp_rat_wide b) {
  intptr_t r; if (sp_ckd_mul_iptr((intptr_t)a, (intptr_t)b, &r)) sp_rat_ovf(); return r;
}
static sp_rat_wide sp_rat_add_ck(sp_rat_wide a, sp_rat_wide b) {
  intptr_t r; if (sp_ckd_add_iptr((intptr_t)a, (intptr_t)b, &r)) sp_rat_ovf(); return r;
}
static sp_rat_wide sp_rat_sub_ck(sp_rat_wide a, sp_rat_wide b) {
  intptr_t r; if (sp_ckd_sub_iptr((intptr_t)a, (intptr_t)b, &r)) sp_rat_ovf(); return r;
}
# define SP_RAT_MUL(a, b) sp_rat_mul_ck((sp_rat_wide)(a), (sp_rat_wide)(b))
# define SP_RAT_ADD(a, b) sp_rat_add_ck(a, b)
# define SP_RAT_SUB(a, b) sp_rat_sub_ck(a, b)
static void sp_rat_mul64_u128(uint64_t a, uint64_t b, uint64_t *hi, uint64_t *lo) {
  uint64_t a0 = (uint32_t)a, a1 = a >> 32;
  uint64_t b0 = (uint32_t)b, b1 = b >> 32;
  uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
  *lo = (p00 & 0xFFFFFFFFu) | (mid << 32);
  *hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
}
#else
typedef long long sp_rat_wide;
typedef unsigned long long sp_rat_uwide;
# define SP_RAT_MUL(a, b) ((sp_rat_wide)(a) * (b))
# define SP_RAT_ADD(a, b) ((a) + (b))
# define SP_RAT_SUB(a, b) ((a) - (b))
#endif
/* -2**63 fits (a numerator or an answer of exactly that value, as CRuby);
   the negations below raise for it rather than overflow */
static sp_int sp_rat_fit(sp_rat_wide v) {
  if (v > (sp_rat_wide)INTPTR_MAX || v < (sp_rat_wide)INTPTR_MIN)
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  return (sp_int)v;
}
/* A rational from a 64-bit numerator and denominator, reduced before it is
   narrowed: Time#to_r's nanoseconds do not fit a 32-bit sp_int, its seconds
   do (1577923200/1), and only a value that stays too wide after the
   reduction raises. */
sp_Rational sp_rational_new_i64(int64_t n, int64_t d);
static SP_INLINE int sp_rat_ctz_uwide(sp_rat_uwide x) {
#if INTPTR_MAX > 0x7fffffff && SP_HAVE_INT128
  uint64_t lo = (uint64_t)x;
  return lo ? SP_CTZ64(lo) : 64 + SP_CTZ64((uint64_t)(x >> 64));
#else
  return SP_CTZ64((uint64_t)x);
#endif
}
static SP_INLINE sp_rat_uwide sp_rat_ugcd_wide(sp_rat_uwide u, sp_rat_uwide v) {
  if (u == 0) return v;
  if (v == 1) return 1;
  int shift = sp_rat_ctz_uwide(u | v);
  u >>= sp_rat_ctz_uwide(u);
  v >>= sp_rat_ctz_uwide(v);
  while (u != v) {
    sp_rat_uwide diff = u - v;
    int tz = sp_rat_ctz_uwide(diff);
    if (u > v) { u = v; v = diff; }
    else { v = (sp_rat_uwide)0 - diff; }
    v >>= tz;
  }
  return u << shift;
}
static sp_Rational sp_rational_new_wide(sp_rat_wide n, sp_rat_wide d) {
  if (d == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  /* reduced over the magnitudes, taken unsigned in sp_rat_wide's full width
     (a 128-bit product is not cut to its low 64 bits, and |-2**63| is no
     long long), before the sign moves to the numerator */
  sp_rat_uwide a = n < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)n : (sp_rat_uwide)n;
  sp_rat_uwide b = d < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)d : (sp_rat_uwide)d;
  sp_rat_uwide g = sp_rat_ugcd_wide(a, b);
  if (g > 1) { a /= g; b /= g; }
  int neg = (n < 0) != (d < 0);
  if (b > (sp_rat_uwide)INTPTR_MAX || a > (sp_rat_uwide)INTPTR_MAX + (sp_rat_uwide)neg)
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  sp_Rational r;
  r.num = (sp_int)(neg ? (uintptr_t)0 - (uintptr_t)a : (uintptr_t)a);
  r.den = (sp_int)b;
  return r;
}
sp_Rational sp_rational_new_i64(int64_t n, int64_t d) { return sp_rational_new_wide((sp_rat_wide)n, (sp_rat_wide)d); }
/* ---- String#to_r ----
   A number is read as CRuby's read_num reads it: digits, an optional `.` and
   digits, an optional exponent (`e`, a sign, digits), a single `_` allowed
   between two digits (and after the zeros that begin a run); a `.` with no
   digit after it is consumed, and so are an `e` and its sign with no digit
   after them. The text is [ws][sign]number[/number]; it stops at the first
   byte that fits nothing, and an unparseable String is 0/1.

   A number is kept as a magnitude m in the wide type and a power of ten e,
   the trailing zeros of its digits counted into e rather than multiplied in,
   so 1.000000000000000000000 and 1000000000000000000000e-21 are 1. The two
   sides meet as (m1/m2) * 10^(e1 - e2) with the gcd of the magnitudes taken
   first and the powers of 2 and 5 of the ten cancelled against the side they
   divide, so 5e40/1e40 is 5 and 5e-19 is 1/(2*10^18). A magnitude past the
   wide type, an exponent past a quarter of it and a result that does not fit
   64 bits are a RangeError (CRuby answers a Bignum Rational or a Float, or
   raises for an exponent it cannot use), raised unless the other side is
   zero: 0/<huge> is 0/1 and <huge>/0 is a ZeroDivisionError. */
#define SP_RATW_TOP ((sp_rat_wide)1 << (sizeof(sp_rat_wide) * 8 - 2))
#define SP_RATW_MAX (SP_RATW_TOP - 1 + SP_RATW_TOP)
/* (ib..ie, fb..fe and eb..ee are the text of the integer digits, the fraction
   digits and the signed exponent, each NULL when the number has none; huge is
   an exponent past the wide type) */
typedef struct { sp_rat_wide m; sp_rat_wide e; int ovf, huge; const char *ib, *ie, *fb, *fe, *eb, *ee; } sp_str_to_r_q;
static sp_rat_wide sp_str_to_r_step(sp_rat_wide m, sp_int add, sp_int mul, int *ovf) {
  if (*ovf) return m;
  if (m > (SP_RATW_MAX - add) / mul) { *ovf = 1; return m; }
  return m * mul + add;
}
static sp_rat_wide sp_str_to_r_gcd(sp_rat_wide a, sp_rat_wide b) {
  while (b) { sp_rat_wide t = a % b; a = b; b = t; }
  return a;
}
/* a run of digits into the magnitude *m, trailing zeros held back in *z */
static const char *sp_str_to_r_run(const char *p, sp_rat_wide *m, sp_int *z, sp_int *nd, int *ovf) {
  if (*p == '0') {
    /* the zeros that begin a run, and a `_` between them, are read together
       (CRuby squeezes them at the start of the integer, the fraction and the
       exponent alike) */
    int us = 0;
    while (*p == '0' || *p == '_') {
      if (*p == '_') {
        if (++us >= 2) break;
      }
      else {
        us = 0;
        (*nd)++;
        if (*m != 0) (*z)++;
      }
      p++;
    }
  }
  while (*p >= '0' && *p <= '9') {
    sp_int d = (sp_int)(*p - '0');
    if (d == 0) {
      if (*m != 0) (*z)++;
    }
    else {
      for (; *z > 0 && !*ovf; (*z)--) *m = sp_str_to_r_step(*m, 0, 10, ovf);
      *z = 0;
      *m = sp_str_to_r_step(*m, d, 10, ovf);
    }
    (*nd)++; p++;
    if (*p == '_' && p[1] >= '0' && p[1] <= '9') p++;
  }
  return p;
}
static int sp_str_to_r_number(const char **pp, sp_str_to_r_q *q) {
  const char *p = *pp;
  sp_rat_wide m = 0;
  sp_int z = 0, nd = 0, fd = 0;
  sp_rat_wide e = 0;
  int ovf = 0, eneg = 0, ehuge = 0;
  q->ib = q->ie = q->fb = q->fe = q->eb = q->ee = NULL;
  if (*p != '.') {
    q->ib = p;
    p = sp_str_to_r_run(p, &m, &z, &nd, &ovf);
    if (!nd) return 0;
    q->ie = p;
  }
  if (*p == '.') {
    p++;
    q->fb = p;
    p = sp_str_to_r_run(p, &m, &z, &fd, &ovf);
    if (!fd) { q->fb = NULL; goto scaled; }
    q->fe = p;
  }
  if ((*p == 'e' || *p == 'E') && p[1]) {
    p++;
    const char *es = p;
    if (*p == '+') p++;
    else if (*p == '-') { eneg = 1; p++; }
    sp_rat_wide ev = 0;
    sp_int ez = 0, ed = 0;
    int eovf = 0;
    const char *t = sp_str_to_r_run(p, &ev, &ez, &ed, &eovf);
    if (ed) {
      q->eb = es; q->ee = t;
      p = t;
      for (; ez > 0 && !eovf; ez--) ev = sp_str_to_r_step(ev, 0, 10, &eovf);
      if (eovf || ev > (SP_RATW_TOP >> 1)) {
        ehuge = 1;
      }
      else {
        e = ev;
      }
    }
  }
scaled:
  *pp = p;
  q->m = 0; q->e = 0; q->ovf = 0; q->huge = ehuge;
  if (m == 0 && !ovf) return 1;
  if (ovf || ehuge) { q->ovf = 1; return 1; }
  q->m = m;
  q->e = (sp_rat_wide)z - fd + (eneg ? -e : e);
  return 1;
}
/* a number's text with no `_`, digits[.digits][e[sign]digits], at *o */
static char *sp_str_to_r_q_text(const sp_str_to_r_q *q, char *o) {
  const char *p;
  if (!q->ib) *o++ = '0';
  for (p = q->ib; p && p < q->ie; p++) if (*p != '_') *o++ = *p;
  if (q->fb) { *o++ = '.'; for (p = q->fb; p < q->fe; p++) if (*p != '_') *o++ = *p; }
  if (q->eb) { *o++ = 'e'; for (p = q->eb; p < q->ee; p++) if (*p != '_') *o++ = *p; }
  return o;
}
/* The text String#to_r read, as the strict reader takes it ([-]number[/number]),
   for a value past sp_int: --int-overflow=promote reads it into a big Rational
   (sp_str_to_r_v). NULL for an exponent past the wide type, which stays the
   RangeError. */
static char *sp_str_to_r_text(const char *s, int neg, const sp_str_to_r_q *a, const sp_str_to_r_q *b) {
  if (a->huge || (b && b->huge)) return NULL;
  /* (the text of s less its `_`s, with a sign and a leading 0 a side may lack) */
  char *t = sp_str_alloc(strlen(s) + 8), *o = t;
  if (neg) *o++ = '-';
  o = sp_str_to_r_q_text(a, o);
  if (b) { *o++ = '/'; o = sp_str_to_r_q_text(b, o); }
  *o = 0;
  sp_str_set_len(t, (size_t)(o - t));
  return t;
}
/* With `big`, a value past sp_int sets *big to its text (sp_str_to_r_text)
   and answers 0/1, where sp_str_to_r raises RangeError. */
sp_Rational sp_str_to_r_ex(const char *s, char **big) {SP_GC_ROOT_STR(s);
  if (!s) return sp_rational_new(0, 1);
  const char *p = s;
  while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v') p++;
  int neg = 0;
  if (*p == '+') p++;
  else if (*p == '-') { neg = 1; p++; }
  sp_str_to_r_q a, b;
  int hb = 0;
  if (!sp_str_to_r_number(&p, &a)) return sp_rational_new(0, 1);
  if (*p == '/') { const char *t = p + 1; hb = sp_str_to_r_number(&t, &b); }
  if (hb && !b.ovf && b.m == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  if (!a.ovf && a.m == 0) return sp_rational_new(0, 1);
#define SP_STR_TO_R_BIG() do { \
    if (big && (*big = sp_str_to_r_text(s, neg, &a, hb ? &b : NULL)) != NULL) return sp_rational_new(0, 1); \
    sp_raise_cls("RangeError", "Rational out of sp_int range"); \
  } while (0)
  if (a.ovf || (hb && b.ovf)) SP_STR_TO_R_BIG();
  sp_rat_wide n = a.m, d = 1;
  sp_rat_wide k = a.e;
  if (hb) {
    sp_rat_wide g = sp_str_to_r_gcd(n, b.m);
    n /= g;
    d = b.m / g;
    k -= b.e;
  }
  int ovf = 0;
  sp_rat_wide c2 = 0, c5 = 0;
  if (k >= 0) {
    while (c2 < k && d % 2 == 0) { d /= 2; c2++; }
    while (c5 < k && d % 5 == 0) { d /= 5; c5++; }
    for (sp_rat_wide i = c2; i < k && !ovf; i++) n = sp_str_to_r_step(n, 0, 2, &ovf);
    for (sp_rat_wide i = c5; i < k && !ovf; i++) n = sp_str_to_r_step(n, 0, 5, &ovf);
  }
  else {
    sp_rat_wide kk = -k;
    while (c2 < kk && n % 2 == 0) { n /= 2; c2++; }
    while (c5 < kk && n % 5 == 0) { n /= 5; c5++; }
    for (sp_rat_wide i = c2; i < kk && !ovf; i++) d = sp_str_to_r_step(d, 0, 2, &ovf);
    for (sp_rat_wide i = c5; i < kk && !ovf; i++) d = sp_str_to_r_step(d, 0, 5, &ovf);
  }
  if (ovf) SP_STR_TO_R_BIG();
  /* -INTPTR_MAX - 1 fits sp_int but not sp_rat_fit's symmetric range */
  sp_Rational r;
  if (sizeof(sp_rat_wide) > sizeof(sp_int) && neg && n - 1 == (sp_rat_wide)INTPTR_MAX) {
    if (d > (sp_rat_wide)INTPTR_MAX) SP_STR_TO_R_BIG();
    r.num = (sp_int)(-INTPTR_MAX - 1); r.den = (sp_int)d;
    return r;
  }
  if (n > (sp_rat_wide)INTPTR_MAX || d > (sp_rat_wide)INTPTR_MAX) SP_STR_TO_R_BIG();
#undef SP_STR_TO_R_BIG
  r.num = neg ? -(sp_int)n : (sp_int)n; r.den = (sp_int)d;
  return r;
}
sp_Rational sp_str_to_r(const char *s) { return sp_str_to_r_ex(s, NULL); }
sp_Rational sp_rational_add(sp_Rational a, sp_Rational b) {
  return sp_rational_new_wide(SP_RAT_ADD(SP_RAT_MUL(a.num, b.den), SP_RAT_MUL(b.num, a.den)),
                              SP_RAT_MUL(a.den, b.den));
}
sp_Rational sp_rational_sub(sp_Rational a, sp_Rational b) {
  return sp_rational_new_wide(SP_RAT_SUB(SP_RAT_MUL(a.num, b.den), SP_RAT_MUL(b.num, a.den)),
                              SP_RAT_MUL(a.den, b.den));
}
sp_Rational sp_rational_mul(sp_Rational a, sp_Rational b) {
  return sp_rational_new_wide(SP_RAT_MUL(a.num, b.num), SP_RAT_MUL(a.den, b.den));
}
sp_Rational sp_rational_div(sp_Rational a, sp_Rational b) {
  if (b.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  return sp_rational_new_wide(SP_RAT_MUL(a.num, b.den), SP_RAT_MUL(a.den, b.num));
}
/* The + - * / of two small Rationals (op 0..3) into *out, answering 0
   rather than raising where the reduced result does not fit sp_int: under
   --int-overflow=promote the boxed arithmetic then goes on as a big
   Rational. A zero divisor still raises. */
int sp_rational_op_ck(int op, sp_Rational a, sp_Rational b, sp_Rational *out) {
  sp_rat_wide n, d;
  switch (op) {
  case 0: n = SP_RAT_ADD(SP_RAT_MUL(a.num, b.den), SP_RAT_MUL(b.num, a.den)); d = SP_RAT_MUL(a.den, b.den); break;
  case 1: n = SP_RAT_SUB(SP_RAT_MUL(a.num, b.den), SP_RAT_MUL(b.num, a.den)); d = SP_RAT_MUL(a.den, b.den); break;
  case 2: n = SP_RAT_MUL(a.num, b.num); d = SP_RAT_MUL(a.den, b.den); break;
  default:
    if (b.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
    n = SP_RAT_MUL(a.num, b.den); d = SP_RAT_MUL(a.den, b.num); break;
  }
  sp_rat_uwide x = n < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)n : (sp_rat_uwide)n;
  sp_rat_uwide y = d < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)d : (sp_rat_uwide)d;
  sp_rat_uwide g = x, h = y;
  while (h) { sp_rat_uwide t = h; h = g % h; g = t; }
  x /= g; y /= g;
  int neg = (n < 0) != (d < 0);
  if (y > (sp_rat_uwide)INTPTR_MAX || x > (sp_rat_uwide)INTPTR_MAX + (sp_rat_uwide)neg) return 0;
  out->num = (sp_int)(neg ? (uintptr_t)0 - (uintptr_t)x : (uintptr_t)x);
  out->den = (sp_int)y;
  return 1;
}
sp_Rational sp_rational_neg(sp_Rational a) { if (a.num == INTPTR_MIN) sp_raise_cls("RangeError", "Rational out of sp_int range"); a.num = -a.num; return a; }
sp_Rational sp_rational_abs(sp_Rational a) { if (a.num == INTPTR_MIN) sp_raise_cls("RangeError", "Rational out of sp_int range"); if (a.num < 0) a.num = -a.num; return a; }
sp_int sp_rational_cmp(sp_Rational a, sp_Rational b) {
  sp_rat_wide l = SP_RAT_MUL(a.num, b.den), r = SP_RAT_MUL(b.num, a.den);
  return l < r ? -1 : (l > r ? 1 : 0);
}
sp_bool sp_rational_eq(sp_Rational a, sp_Rational b) {
  return a.num == b.num && a.den == b.den;
}
sp_float sp_rational_to_f(sp_Rational a) {
  return (sp_float)((double)a.num / (double)a.den);   /* (a float's terms past 2**24 would round apart) */
}
/* 2^e as a wide integer, raising RangeError past the sp_int range. */
static sp_rat_wide sp_rat_pow2(int e) {
  sp_rat_wide r = 1;
  for (int i = 0; i < e; i++) {
    r <<= 1;
    if (r > (sp_rat_wide)INTPTR_MAX) sp_raise_cls("RangeError", "Rational out of sp_int range");
  }
  return r;
}
/* Float#to_r : the exact rational value of the double. A finite double equals
   m * 2^e for a 53-bit integer mantissa m, so the conversion is exact where its
   terms fit in sp_int. A denominator past sp_int (a fraction finer than
   1/2^63, or than 1/2^31 on a 32-bit build, as 1.0e-5 is) has no exact small
   Rational, and a small Rational does not promote to a Bignum's outside
   --int-overflow=promote (whose Float#to_r is sp_float_to_r_v): it raises
   RangeError, as a small Rational's operation past sp_int does, where it
   answered a nearby fraction (1.0e-23 read 0). A magnitude past sp_int raises
   RangeError too, as the Integer it would be does. */
sp_Rational sp_float_to_rational(sp_float f) {
  /* (CRuby names the sign: -Infinity; Float#rationalize does not) */
  if (isnan(f) || isinf(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : f < 0 ? "-Infinity" : "Infinity");
  if (f == 0.0) { sp_Rational z; z.num = 0; z.den = 1; return z; }
  /* the one magnitude past sp_int whose negative fits */
  if (f == (sp_float)INTPTR_MIN) { sp_Rational z; z.num = INTPTR_MIN; z.den = 1; return z; }
  int e;
  double m = frexp((double)f, &e);          /* f = m * 2^e, 0.5 <= |m| < 1 */
  for (int i = 0; i < 53 && m != floor(m); i++) { m *= 2.0; e--; }
  sp_rat_wide num = (sp_rat_wide)m;          /* integer mantissa (fits in 54 bits) */
  if (e >= 0) {
    /* num * 2^e can exceed sp_rat_wide on a 32-bit build (long long); guard the
       product first. p > INTPTR_MAX/|num| is exactly "num*p won't fit sp_int",
       so this raises rather than overflowing. */
    sp_rat_wide p = sp_rat_pow2(e), an = num < 0 ? -num : num;
    if (an != 0 && p > (sp_rat_wide)INTPTR_MAX / an)
      sp_raise_cls("RangeError", "Rational out of sp_int range");
    return sp_rational_new_wide(num * p, 1);
  }
  /* the reduced exact form when it fits: num odd over 2^-e */
  while (e < 0 && (num & 1) == 0) { num /= 2; e++; }
  if (-e < (int)(sizeof(sp_int) * 8 - 1)) return sp_rational_new_wide(num, sp_rat_pow2(-e));
  sp_raise_cls("RangeError", "Rational out of sp_int range");
  sp_Rational z; z.num = 0; z.den = 1; return z;
}
/* Simplest p/q with lo <= p/q <= hi, for 0 < lo <= hi. Classic continued-fraction
   "simplest rational in an interval" recursion; the convergent depth is bounded by
   the interval, so q stays small for sane epsilons. */
static void sp_simplest_pos(double lo, double hi, sp_rat_wide *np, sp_rat_wide *dp) {
  double fl = floor(lo);
  if (fl == lo) { *np = (sp_rat_wide)fl; *dp = 1; return; }   /* lo is an integer */
  if (fl == floor(hi)) {                                       /* no integer in (lo,hi) */
    sp_rat_wide n, d;
    sp_simplest_pos(1.0 / (hi - fl), 1.0 / (lo - fl), &n, &d);
    *np = SP_RAT_ADD(SP_RAT_MUL(fl, n), d);
    *dp = n;
    return;
  }
  *np = (sp_rat_wide)fl + 1; *dp = 1;                          /* fl+1 lies in [lo,hi] */
}
/* Float#rationalize(eps), as CRuby's float_rationalize and
   rb_flt_rationalize_with_prec: on the magnitude x of f, the ends are
   a = x - |eps| and b = x + |eps|. Equal ends answer x's exact value (to_r);
   otherwise nurat_rationalize_internal starts from ceil(a), so an a that is
   not finite raises FloatDomainError, and an a at or below 0 answers
   ceil(a) itself (1.5.rationalize(10) is (-8/1), not 0). */
sp_Rational sp_float_rationalize(sp_float f, sp_float eps) {
  if (isnan(f) || isinf(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : "Infinity");
  int neg = f < 0.0;
  double x = neg ? -(double)f : (double)f;
  double e = eps < 0 ? -eps : eps;
  double a = x - e, b = x + e;
  if (a == b) return sp_float_to_rational(f);
  if (isnan(a) || isinf(a)) sp_raise_cls("FloatDomainError", isnan(a) ? "NaN" : "-Infinity");
  sp_rat_wide n, d;
  if (a <= 0.0) {
    /* ceil(a) < b, as b > 0 */
    double c = ceil(a);
    if (c < (double)INTPTR_MIN) sp_raise_cls("RangeError", "Rational out of sp_int range");
    n = (sp_rat_wide)c; d = 1;
  }
  else {
    /* Any p/q in [a,b] has p >= a*q >= a, so a past sp_int can't fit and
       floor(a) would also overflow the (double->sp_rat_wide) cast. */
    if (a > (double)INTPTR_MAX) sp_raise_cls("RangeError", "Rational out of sp_int range");
    sp_simplest_pos(a, b, &n, &d);
  }
  if (neg && n == (sp_rat_wide)INTPTR_MIN) sp_raise_cls("RangeError", "Rational out of sp_int range");
  return sp_rational_new_wide(neg ? -n : n, d);
}
/* Rational#rationalize(eps) on the Float path: CRuby answers self when the
   ends are equal. A Float eps makes the ends Floats, equal when eps is too
   small to move self's Float value. An exact eps (Integer, Rational) leaves
   them equal only at 0; one too small for a Float interval answers the
   simplest rational with self's Float value, not that Float's exact value. */
sp_Rational sp_rational_rationalize(sp_Rational r, sp_float eps, int exact_eps) {
  sp_float f = sp_rational_to_f(r);
  double x = fabs(f), e = fabs((double)eps);
  if (exact_eps && e == 0.0) return r;
  if (x - e == x + e) return exact_eps ? sp_float_rationalize0(f) : r;
  return sp_float_rationalize(f, eps);
}
/* No-arg rationalize: simplest rational that round-trips to this exact double,
   i.e. lying in the half-ulp interval around f. */
/* No-arg rationalize: the simplest rational whose nearest double is exactly f.
   The continued-fraction convergents of f are, by construction, the simplest
   rationals approximating it in increasing complexity, so the FIRST convergent
   that round-trips to f is the answer. This is robust where a double-precision
   half-ulp interval search is not: computing the interval bounds in `double`
   rounds them back to f for an exactly-representable value (collapsing the
   interval) and amplifies rounding at the ulp scale for others. */
sp_Rational sp_float_rationalize0(sp_float f) {
  if (isnan(f) || isinf(f)) sp_raise_cls("FloatDomainError", isnan(f) ? "NaN" : "Infinity");
  if (f == 0.0) { sp_Rational z; z.num = 0; z.den = 1; return z; }
  int neg = f < 0.0;
  sp_float x = neg ? -(sp_float)f : (sp_float)f;
  double v = x;   /* (the convergents of the float itself, worked out in double) */
  sp_rat_wide h0 = 1, h1 = 0, k0 = 0, k1 = 1;  /* convergent num/den recurrences */
  sp_rat_wide num = 0, den = 1;
  int found = 0;
  for (int i = 0; i < 64 && !found; i++) {
    /* floor(v) out of sp_rat_wide range would make the cast below UB; any such
       convergent exceeds INTPTR_MAX anyway, so bail to the exact-ratio fallback. */
    if (v >= -(double)INTPTR_MIN) break;
    sp_rat_wide a = (sp_rat_wide)floor(v);
    /* guard the convergent against sp_int overflow before forming it (all in
       integer arithmetic: a*h0 + h1 <= INTPTR_MAX). */
    if (a > 0 && (h0 > ((sp_rat_wide)INTPTR_MAX - h1) / a ||
                  k0 > ((sp_rat_wide)INTPTR_MAX - k1) / a))
      break;
    sp_rat_wide h = a * h0 + h1;
    sp_rat_wide k = a * k0 + k1;
    num = h; den = k;
    if (k != 0 && (sp_float)((double)h / (double)k) == x) { found = 1; break; }   /* (a float's h and k past 2**24 would round apart) */
    h1 = h0; h0 = h; k1 = k0; k0 = k;
    double frac = v - a;
    if (frac == 0.0) break;
    v = 1.0 / frac;
  }
  if (!found) return sp_float_to_rational(f);  /* fallback: exact bit ratio */
  return sp_rational_new_wide(neg ? -num : num, den);
}
/* Rational#round with no digits: nearest integer, ties away from zero
   (CRuby's Rational#round default; den > 0 by construction). */
sp_int sp_rational_round_i(sp_Rational a) {
  sp_rat_wide q = a.num / a.den, r = a.num % a.den;
  if (r != 0) {
    sp_rat_uwide ra = r < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)r : (sp_rat_uwide)r;
    if (ra >= (sp_rat_uwide)a.den - ra) q += a.num < 0 ? -1 : 1;
  }
  return sp_rat_fit(q);
}
/* Rational#round(half: :even): ties go to the even neighbor (#3047). */
sp_int sp_rational_round_i_even(sp_Rational a) {
  sp_rat_wide q = a.num / a.den, r = a.num % a.den;
  if (r != 0) {
    sp_rat_uwide ra = r < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)r : (sp_rat_uwide)r;
    sp_rat_uwide rem = (sp_rat_uwide)a.den - ra;
    if (ra > rem) q += a.num < 0 ? -1 : 1;                           /* past the half: round away */
    else if (ra == rem && (q % 2 != 0)) q += a.num < 0 ? -1 : 1;     /* tie: to even */
  }
  return sp_rat_fit(q);
}
/* Rational#round(half: :down): ties go toward zero (#3047). */
sp_int sp_rational_round_i_down(sp_Rational a) {
  sp_rat_wide q = a.num / a.den, r = a.num % a.den;
  if (r != 0) {
    sp_rat_uwide ra = r < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)r : (sp_rat_uwide)r;
    if (ra > (sp_rat_uwide)a.den - ra) q += a.num < 0 ? -1 : 1;      /* past the half: round away */
    /* an exact tie keeps the toward-zero truncated quotient */
  }
  return sp_rat_fit(q);
}
/* Rational#div: floor division to an Integer (CRuby Numeric#div). */
sp_int sp_rational_idiv(sp_Rational a, sp_Rational b) {
  if (b.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  int neg = (a.num < 0) != (b.num < 0);
  sp_rat_uwide an = a.num < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)a.num : (sp_rat_uwide)a.num;
  sp_rat_uwide ad = (sp_rat_uwide)a.den;
  sp_rat_uwide bn = b.num < 0 ? (sp_rat_uwide)0 - (sp_rat_uwide)b.num : (sp_rat_uwide)b.num;
  sp_rat_uwide bd = (sp_rat_uwide)b.den;
  sp_rat_uwide q;
  int rem_nz;
#if INTPTR_MAX > 0x7fffffff && !SP_HAVE_INT128
  /* Avoid overflowing intermediate products when the exact quotient fits sp_int. */
  uint64_t n_hi, n_lo, d_hi, d_lo;
  sp_rat_mul64_u128((uint64_t)an, (uint64_t)bd, &n_hi, &n_lo);
  sp_rat_mul64_u128((uint64_t)ad, (uint64_t)bn, &d_hi, &d_lo);
  if (d_hi == 0 && n_hi >= d_lo)
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  if (n_hi == 0 && d_hi == 0) {
    q = n_lo / d_lo;
    rem_nz = (n_lo % d_lo) != 0;
  } else {
    uint64_t r_hi = 0, r_lo = n_hi;
    q = 0;
    for (int i = 63; i >= 0; i--) {
      r_hi = (r_hi << 1) | (r_lo >> 63);
      r_lo = (r_lo << 1) | ((n_lo >> i) & 1u);
      q <<= 1;
      if (r_hi > d_hi || (r_hi == d_hi && r_lo >= d_lo)) {
        uint64_t borrow = r_lo < d_lo;
        r_lo -= d_lo;
        r_hi -= d_hi + borrow;
        q |= 1;
      }
    }
    rem_nz = (r_hi | r_lo) != 0;
  }
#else
  sp_rat_uwide un = an * bd, ud = ad * bn;
  q = un / ud;
  rem_nz = (un % ud) != 0;
#endif
  if (neg) {
    if (rem_nz) {
      if (q > (sp_rat_uwide)INTPTR_MAX)
        sp_raise_cls("RangeError", "Rational out of sp_int range");
      q++;
    }
    if (q > (sp_rat_uwide)INTPTR_MAX + 1)
      sp_raise_cls("RangeError", "Rational out of sp_int range");
    return (sp_int)((uintptr_t)0 - (uintptr_t)q);
  }
  if (q > (sp_rat_uwide)INTPTR_MAX)
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  return (sp_int)q;
}
/* Rational#round/#truncate with a precision: scale by 10^nd, round or chop to
   an integer, scale back. nd <= 0 yields an integer-valued Rational (den 1);
   codegen realizes the Integer class from the literal precision. */
/* (no negation or sum of the terms: either overflows near the sp_int ends) */
sp_int sp_rational_floor_i(sp_Rational a) {
  sp_int q = a.num / a.den;
  return a.num < 0 && a.num % a.den != 0 ? q - 1 : q;
}
sp_int sp_rational_ceil_i(sp_Rational a) {
  sp_int q = a.num / a.den;
  return a.num > 0 && a.num % a.den != 0 ? q + 1 : q;
}
/* Rational#round's tie-break rule as the 0 even / 1 up / 2 down code the
   other numeric paths take, so a mode read at run time reaches the same
   three answers the named forms give. */
sp_int sp_rational_round_i_mode(sp_Rational a, int md) {
  if (md == 0) return sp_rational_round_i_even(a);
  if (md == 2) return sp_rational_round_i_down(a);
  return sp_rational_round_i(a);
}
enum { SP_RAT_PREC_ROUND, SP_RAT_PREC_FLOOR, SP_RAT_PREC_CEIL, SP_RAT_PREC_TRUNC };
/* n/d (d > 0) to an integer the way op rounds it, md the tie rule of a
   round: in the wide type, as the scaled value need not fit an sp_Rational
   (Rational(1, 10**18).round(-1) scales to 1/10**19, whose denominator
   no sp_int holds, and the answer is 0) */
static sp_rat_wide sp_rat_quot_wide(sp_rat_wide n, sp_rat_wide d, int op, int md) {
  sp_rat_wide q = n / d, r = n % d;
  if (r == 0 || op == SP_RAT_PREC_TRUNC) return q;
  if (op == SP_RAT_PREC_FLOOR) return n < 0 ? q - 1 : q;
  if (op == SP_RAT_PREC_CEIL) return n > 0 ? q + 1 : q;
  sp_rat_wide ra = r < 0 ? -r : r, rem = d - ra;
  if (ra > rem || (ra == rem && (md == 1 || (md == 0 && q % 2 != 0)))) q += n < 0 ? -1 : 1;
  return q;
}
/* A precision whose power of ten passes sp_int, in Bignums: the answer may
   still fit (Rational(1, 3).truncate(-20) is 0, Rational(1, 2).round(20) is
   1/2). Past sizeof(sp_int) * 8 - 1 digits the answer is the one at that
   many: a negative precision scales the value below 1/2 there, and a
   positive one answers a whose denominator divides 10**e, else a
   denominator no sp_int holds. */
static sp_Rational sp_rational_prec_big(sp_Rational a, sp_int nd, uintptr_t e, int op, int md) {
  if (e > sizeof(sp_int) * 8 - 1) e = sizeof(sp_int) * 8 - 1;
  sp_Bigint *ten = sp_bigint_new_int(10); SP_GC_ROOT(ten);
  sp_Bigint *p = sp_bigint_new_int(1); SP_GC_ROOT(p);
  for (uintptr_t i = 0; i < e; i++) p = sp_bigint_mul(p, ten);
  sp_Bigint *n = sp_bigint_new_int(a.num); SP_GC_ROOT(n);
  sp_Bigint *d = sp_bigint_new_int(a.den); SP_GC_ROOT(d);
  if (nd >= 0) n = sp_bigint_mul(n, p); else d = sp_bigint_mul(d, p);
  sp_Bigint *q = sp_bigint_div(n, d); SP_GC_ROOT(q);   /* floors */
  sp_Bigint *qd = sp_bigint_mul(q, d); SP_GC_ROOT(qd);
  sp_Bigint *r = sp_bigint_sub(n, qd); SP_GC_ROOT(r);
  int up = 0;
  if (sp_bigint_sign(r) != 0) {
    if (op == SP_RAT_PREC_CEIL) up = 1;
    else if (op == SP_RAT_PREC_TRUNC) up = sp_bigint_sign(n) < 0;
    else if (op == SP_RAT_PREC_ROUND) {
      sp_Bigint *r2 = sp_bigint_add(r, r); SP_GC_ROOT(r2);
      int c = sp_bigint_cmp(r2, d);
      up = c > 0 || (c == 0 && (md == 1 ? sp_bigint_sign(n) > 0
                                : md == 2 ? sp_bigint_sign(n) < 0
                                          : !sp_bigint_even_p(q)));
    }
  }
  if (up) q = sp_bigint_add(q, sp_bigint_new_int(1));
  sp_Bigint *rn = q, *rd = sp_bigint_new_int(1); SP_GC_ROOT(rn); SP_GC_ROOT(rd);
  if (nd < 0) rn = sp_bigint_mul(q, p);
  else {
    sp_Bigint *g = sp_bigint_gcd(q, p); SP_GC_ROOT(g);
    rn = sp_bigint_div(q, g);
    rd = sp_bigint_div(p, g);
  }
  if (sp_bigint_bit_length(rn) > (intptr_t)(sizeof(sp_int) * 8 - 1) ||
      sp_bigint_bit_length(rd) > (intptr_t)(sizeof(sp_int) * 8 - 1))
    sp_raise_cls("RangeError", "Rational out of sp_int range");
  sp_Rational res;
  res.num = (sp_int)sp_bigint_to_int(rn); res.den = (sp_int)sp_bigint_to_int(rd);
  return res;
}
static sp_Rational sp_rational_prec_op(sp_Rational a, sp_int nd, int op, int md) {
  uintptr_t e = nd < 0 ? (uintptr_t)0 - (uintptr_t)nd : (uintptr_t)nd;
  sp_rat_wide p = 1;
  for (uintptr_t i = 0; i < e; i++) {
    if (p > (sp_rat_wide)INTPTR_MAX / 10) return sp_rational_prec_big(a, nd, e, op, md);
    p *= 10;
  }
  sp_rat_wide q = nd >= 0 ? sp_rat_quot_wide(SP_RAT_MUL(a.num, p), a.den, op, md)
                          : sp_rat_quot_wide(a.num, SP_RAT_MUL(a.den, p), op, md);
  return nd >= 0 ? sp_rational_new_wide(q, p) : sp_rational_new_wide(SP_RAT_MUL(q, p), 1);
}
sp_Rational sp_rational_round_prec_mode(sp_Rational a, sp_int nd, int md) {
  return sp_rational_prec_op(a, nd, SP_RAT_PREC_ROUND, md);
}
sp_Rational sp_rational_round_prec(sp_Rational a, sp_int nd) {
  return sp_rational_prec_op(a, nd, SP_RAT_PREC_ROUND, 1);
}
sp_Rational sp_rational_mod(sp_Rational a, sp_Rational b) {
  sp_int q = sp_rational_idiv(a, b);
  return sp_rational_sub(a, sp_rational_mul(b, sp_rational_new(q, 1)));
}
sp_Rational sp_rational_rem(sp_Rational a, sp_Rational b) {
  sp_Rational d = sp_rational_div(a, b);
  sp_int q = d.num / d.den;   /* toward zero */
  return sp_rational_sub(a, sp_rational_mul(b, sp_rational_new(q, 1)));
}
sp_Rational sp_rational_floor_prec(sp_Rational a, sp_int nd) {
  return sp_rational_prec_op(a, nd, SP_RAT_PREC_FLOOR, 0);
}
sp_Rational sp_rational_ceil_prec(sp_Rational a, sp_int nd) {
  return sp_rational_prec_op(a, nd, SP_RAT_PREC_CEIL, 0);
}
sp_Rational sp_rational_truncate_prec(sp_Rational a, sp_int nd) {
  return sp_rational_prec_op(a, nd, SP_RAT_PREC_TRUNC, 0);
}
static sp_rat_wide sp_rat_ipow(sp_rat_wide base, uintptr_t e) {
  if (e == 0 || base == 1) return 1;
  if (base == -1) return (e & 1) ? -1 : 1;
  if (base == 0) return 0;
  sp_rat_wide r = 1;
  for (uintptr_t i = 0; i < e; i++) {
    r = SP_RAT_MUL(r, base);
    if (r > (sp_rat_wide)INTPTR_MAX || r < (sp_rat_wide)INTPTR_MIN)
      sp_raise_cls("RangeError", "Rational out of sp_int range");
  }
  return r;
}
sp_Rational sp_rational_pow(sp_Rational a, sp_int e) {
  if (e >= 0) return sp_rational_new_wide(sp_rat_ipow(a.num, (uintptr_t)e), sp_rat_ipow(a.den, (uintptr_t)e));
  if (a.num == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  uintptr_t ue = (uintptr_t)0 - (uintptr_t)e;
  return sp_rational_new_wide(sp_rat_ipow(a.den, ue), sp_rat_ipow(a.num, ue));
}

/* |part| and the sum of the parts' squares, as a Complex with that real part */
sp_Complex sp_complex_part_abs(sp_Complex a, int im) {
  sp_Complex c = sp_complex_new(fabs(im ? a.im : a.re), 0, 0);
  sp_cplx_i128 v;
  if (sp_cplx_exact(&a, im, &v)) sp_cplx_keep(&c, 0, sp_cplx_w_to_d(v) < 0 ? sp_cplx_w_neg(v) : v);
  return c;
}
sp_Complex sp_complex_abs2_c(sp_Complex a) {
  sp_Complex c = sp_complex_new(sp_complex_abs2(a), 0, 0);
  sp_cplx_i128 r, i, p, q, v;
  if (sp_cplx_exact(&a, 0, &r) && sp_cplx_exact(&a, 1, &i) && !sp_cplx_w_mul(r, r, &p) && !sp_cplx_w_mul(i, i, &q) &&
      !sp_cplx_w_add(p, q, &v))
    sp_cplx_keep(&c, 0, v);
  return c;
}
