/* sp_time.c -- libc-backed Time implementations.
 *
 * Sibling to sp_bigint.c / sp_crypto.c. The libc value ops (construct,
 * accessors, shifts) carry no runtime dependency; the formatters
 * (strftime / iso8601 / zone / inspect) return GC-heap strings directly
 * via sp_alloc.h, so the generated TU no longer needs buffer-copying
 * trampolines for them.
 */

#include <ctype.h>
#include <limits.h>
#include "sp_core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sp_time.h"
#include "sp_alloc.h"   /* sp_str_dup_external / sp_str_empty for the GC formatters */

/* Time#floor / #ceil / #round, shared by the typed and the boxed receiver so
   the two cannot drift. The no-argument form is ndigits 0: scale is 10^9 and
   every mode lands the value on a whole second. */
static sp_Time sp_time_round_rem(sp_Time t, int64_t ndigits, int mode);
sp_Time sp_timev_round_to(sp_Time t, int64_t ndigits, int mode) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  /* CRuby names no number here, and a supported method's message is part of
     what it means to be a subset of it. */
  if (ndigits < 0) sp_raise_cls("ArgumentError", "negative ndigits given");
  if (ndigits >= 9) return t.rd ? sp_time_round_rem(t, ndigits, mode) : t;
  int64_t scale = 1;
  for (int64_t k = ndigits; k < 9; k++) scale *= 10;
  int64_t ns = t.tv_nsec;
  /* (what the instant has below the nanosecond rounds a ceil up; a half is
     rounded up with or without it) */
  int below = t.rd != 0;
  t.rn = t.rd = 0;
  if (mode == 0)      ns = ns / scale * scale;
  else if (mode == 1) { if (ns % scale || below) ns = (ns / scale + 1) * scale; }
  else                ns = (ns + scale / 2) / scale * scale;
  if (ns >= 1000000000) { t.tv_sec += 1; ns -= 1000000000; }
  t.tv_nsec = (int32_t)ns;
  return t;
}

sp_Time sp_timev_now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (sp_Time){ ts.tv_sec, (int32_t)ts.tv_nsec, 0 };
}

/* A sub-second argument of a whole unit or more belongs in the seconds
   field, the way CRuby normalises it (#3704). */
sp_Time sp_timev_norm(sp_Time t) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  int64_t ns = (int64_t)t.tv_nsec;
  if (ns >= 1000000000LL || ns < 0) {
    int64_t carry = ns / 1000000000LL;
    ns -= carry * 1000000000LL;
    if (ns < 0) { ns += 1000000000LL; carry--; }
    t.tv_sec += carry;
    t.tv_nsec = (int32_t)ns;
  }
  return t;
}
/* Add a sub-second offset that may exceed a whole second (#3704). */
sp_Time sp_timev_add_nsec(sp_Time t, int64_t ns) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  t.tv_sec += ns / 1000000000LL;
  t.tv_nsec = (int32_t)((int64_t)t.tv_nsec + ns % 1000000000LL);
  return sp_timev_norm(t);
}
/* t + sec seconds and ns nanoseconds, less than a second of either sign: the
   carry goes in first, so that only a second past the word raises */
sp_Time sp_timev_add_split(sp_Time t, int64_t sec, int64_t ns) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  ns += t.tv_nsec;
  int64_t carry = ns < 0 ? -1 : ns >= 1000000000LL ? 1 : 0;
  if (__builtin_add_overflow(sec, carry, &sec) || __builtin_add_overflow(t.tv_sec, sec, &t.tv_sec))
    sp_raise_cls("RangeError", "time out of range");
  t.tv_nsec = (int32_t)(ns - carry * 1000000000LL);
  return t;
}
/* t + n units of ns nanoseconds each (a divisor of a second): the whole
   seconds apart, as a count that fits the word may not in nanoseconds */
sp_Time sp_timev_add_units(sp_Time t, int64_t n, int64_t ns) {
  int64_t per = 1000000000LL / ns;
  return sp_timev_add_split(t, n / per, n % per * ns);
}
sp_Time sp_timev_at_int(int64_t sec) {
  return (sp_Time){ sec, 0, 0 };
}

/* ---- below the nanosecond (sp_Time.rn / rd, sp_time.h) ---- */
#if SP_HAVE_INT128
typedef unsigned __int128 sp_tu128;
static sp_tu128 sp_time_gcd128(sp_tu128 a, sp_tu128 b) {
  while (b) { sp_tu128 r = a % b; a = b; b = r; }
  return a;
}
/* t's remainder becomes n/d of a nanosecond (n < d), reduced; one whose
   denominator does not fit is dropped */
static void sp_time_rem_set(sp_Time *t, sp_tu128 n, sp_tu128 d) {
  t->rn = t->rd = 0;
  if (n == 0 || d == 0) return;
  sp_tu128 g = sp_time_gcd128(n, d);
  n /= g; d /= g;
  if (d > (sp_tu128)INT64_MAX) return;
  t->rn = (int64_t)n; t->rd = (int64_t)d;
}
/* one more nanosecond, carried into the second; 0 where the second count overflows */
static int sp_time_ns_carry(sp_Time *t) {
  if (t->tv_nsec < 999999999) { t->tv_nsec += 1; return 1; }
  if (t->tv_sec == INT64_MAX) return 0;
  t->tv_nsec = 0; t->tv_sec += 1;
  return 1;
}
/* t += n/d of a nanosecond (n < d); 0 where the second count overflows */
static int sp_time_rem_add(sp_Time *t, sp_tu128 n, sp_tu128 d) {
  if (n == 0) return 1;
  if (t->rd == 0) { sp_time_rem_set(t, n, d); return 1; }
  sp_tu128 g0 = sp_time_gcd128(n, d);
  n /= g0; d /= g0;
  if (d > (sp_tu128)INT64_MAX) return 1;                /* (too fine to keep: floored) */
  sp_tu128 g = sp_time_gcd128((sp_tu128)t->rd, d);
  sp_tu128 dq = d / g;                                  /* lcm = rd * dq */
  sp_tu128 den = (sp_tu128)t->rd * dq;
  sp_tu128 num = (sp_tu128)t->rn * dq + n * ((sp_tu128)t->rd / g);
  int ok = 1;
  if (num >= den) { num -= den; ok = sp_time_ns_carry(t); }
  sp_time_rem_set(t, num, den);
  return ok;
}
/* -1, 0, 1: a's remainder against b's */
static int sp_time_rem_cmp(sp_Time a, sp_Time b) {
  if (!a.rd && !b.rd) return 0;
  sp_tu128 x = (sp_tu128)a.rn * (sp_tu128)(b.rd ? b.rd : 1), y = (sp_tu128)b.rn * (sp_tu128)(a.rd ? a.rd : 1);
  return x < y ? -1 : x > y;
}
/* A 256-bit magnitude, enough for a second count in nanoseconds times a
   remainder's denominator. */
typedef struct { uint64_t w[4]; } sp_tu256;
static sp_tu256 sp_time_mul_128_64(sp_tu128 a, uint64_t b) {
  sp_tu256 r = {{0, 0, 0, 0}};
  sp_tu128 lo = (sp_tu128)(uint64_t)a * b, hi = (sp_tu128)(uint64_t)(a >> 64) * b;
  r.w[0] = (uint64_t)lo;
  sp_tu128 mid = (lo >> 64) + (uint64_t)hi;
  r.w[1] = (uint64_t)mid;
  r.w[2] = (uint64_t)((mid >> 64) + (hi >> 64));
  return r;
}
static void sp_time_u256_add(sp_tu256 *r, sp_tu128 v) {
  sp_tu128 c = (sp_tu128)r->w[0] + (uint64_t)v;
  r->w[0] = (uint64_t)c;
  c = (c >> 64) + r->w[1] + (uint64_t)(v >> 64);
  r->w[1] = (uint64_t)c;
  c = (c >> 64) + r->w[2];
  r->w[2] = (uint64_t)c;
  r->w[3] += (uint64_t)(c >> 64);
}
static void sp_time_u256_sub(sp_tu256 *r, sp_tu128 v) {   /* r >= v */
  uint64_t lo = (uint64_t)v, hi = (uint64_t)(v >> 64);
  uint64_t b0 = r->w[0] < lo;
  r->w[0] -= lo;
  uint64_t b1 = r->w[1] < hi || (r->w[1] == hi && b0);
  r->w[1] = r->w[1] - hi - b0;
  uint64_t b2 = r->w[2] < b1;
  r->w[2] -= b1;
  r->w[3] -= b2;
}
/* n / d as the nearest double (ties to even), by long division: d is below 2**126 */
static double sp_time_ratio_to_f(int neg, sp_tu256 n, sp_tu128 d) {
  int top = -1;
  for (int i = 255; i >= 0; i--) if (n.w[i >> 6] >> (i & 63) & 1) { top = i; break; }
  if (top < 0) return 0.0;
  sp_tu128 rem = 0;
  uint64_t q = 0;
  int qbits = 0, low = 0, sticky = 0;
  for (int i = top; i > -1200; i--) {
    int bit = i >= 0 ? (int)(n.w[i >> 6] >> (i & 63) & 1) : 0;
    rem = (rem << 1) | (sp_tu128)bit;
    int qb = rem >= d;
    if (qb) rem -= d;
    if (qbits == 0 && !qb) continue;
    if (qbits < 55) { q = (q << 1) | (uint64_t)qb; qbits++; low = i; }
    else sticky |= qb;
    if (i < 0 && (rem == 0 || qbits >= 55)) break;
  }
  if (rem != 0) sticky = 1;
  if (qbits == 55) {
    unsigned low2 = (unsigned)(q & 3);
    q >>= 2; low += 2;
    if (low2 == 3 || (low2 == 2 && (sticky || (q & 1)))) q++;
  }
  double r = ldexp((double)q, low);
  return neg ? -r : r;
}
/* (a - b) in seconds, b NULL for a itself: exact, then rounded once */
static double sp_time_diff_to_f(sp_Time a, const sp_Time *b) {
  sp_int128 s = (sp_int128)a.tv_sec * 1000000000 + a.tv_nsec;
  uint64_t ad = a.rd ? (uint64_t)a.rd : 1, bd = 1, bn = 0;
  if (b) {
    s -= (sp_int128)b->tv_sec * 1000000000 + b->tv_nsec;
    if (b->rd) { bd = (uint64_t)b->rd; bn = (uint64_t)b->rn; }
  }
  sp_tu128 g = sp_time_gcd128(ad, bd);
  sp_tu128 l = (sp_tu128)ad / g * bd;
  if (l > (sp_tu128)INT64_MAX) {
    /* no common denominator in a word: the remainders as doubles */
    double base = (double)s / 1e9;
    return base + ((double)a.rn / (double)ad - (double)bn / (double)bd) * 1e-9;
  }
  sp_int128 r = (sp_int128)((sp_tu128)a.rn * (l / ad)) - (sp_int128)((sp_tu128)bn * (l / bd));   /* |r| < l */
  int neg = s < 0 || (s == 0 && r < 0);
  sp_tu256 n = sp_time_mul_128_64(neg ? (sp_tu128)(-s) : (sp_tu128)s, (uint64_t)l);
  if (neg) { if (r > 0) sp_time_u256_sub(&n, (sp_tu128)r); else sp_time_u256_add(&n, (sp_tu128)(-r)); }
  else { if (r >= 0) sp_time_u256_add(&n, (sp_tu128)r); else sp_time_u256_sub(&n, (sp_tu128)(-r)); }
  return sp_time_ratio_to_f(neg, n, l * 1000000000);
}
#endif
/* round / floor / ceil to ndigits >= 9 places of a Time with a remainder:
   the remainder to ndigits - 9 places of a nanosecond (past 27 places it
   is kept as it is) */
static sp_Time sp_time_round_rem(sp_Time t, int64_t ndigits, int mode) {
#if SP_HAVE_INT128
  if (ndigits - 9 > 18) return t;
  sp_tu128 p = 1;
  for (int64_t k = 9; k < ndigits; k++) p *= 10;
  sp_tu128 x = (sp_tu128)t.rn * p, d = (sp_tu128)t.rd, q = x / d, m = x % d;
  if (mode == 1 ? m != 0 : mode != 0 && m * 2 >= d) q++;
  t.rn = t.rd = 0;
  if (q >= p) {
    if (!sp_time_ns_carry(&t)) sp_raise_cls("RangeError", "time out of range");
    q -= p;
  }
  sp_time_rem_set(&t, q, p);
#else
  (void)ndigits; (void)mode;
#endif
  return t;
}
double sp_timev_to_f(sp_Time t) {
#if SP_HAVE_INT128
  if (t.rd) return sp_time_diff_to_f(t, NULL);
#endif
  return sp_time_ns_to_f(t.tv_sec, t.tv_nsec);
}
int sp_timev_subsec_parts(sp_Time t, int64_t *num, int64_t *den) {
#if SP_HAVE_INT128
  sp_tu128 d = (sp_tu128)(t.rd ? t.rd : 1), n = (sp_tu128)t.tv_nsec * d + (sp_tu128)t.rn;
  d *= 1000000000;
  sp_tu128 g = sp_time_gcd128(n, d);
  if (g) { n /= g; d /= g; }
  if (d > (sp_tu128)INT64_MAX) return 0;
  *num = (int64_t)n; *den = (int64_t)d;
#else
  int64_t n = t.tv_nsec, d = 1000000000, a = n, b = d;
  while (b) { int64_t r = a % b; a = b; b = r; }
  *num = n / a; *den = d / a;
#endif
  return 1;
}
int sp_timev_to_r_parts(sp_Time t, int64_t *num, int64_t *den) {
  int64_t sn, sd;
  if (!sp_timev_subsec_parts(t, &sn, &sd)) return 0;
#if SP_HAVE_INT128
  sp_int128 n = (sp_int128)t.tv_sec * sd + sn;
  if (n > INT64_MAX || n < INT64_MIN) return 0;
  *num = (int64_t)n;
#else
  if (t.tv_sec > INT64_MAX / sd - 1 || t.tv_sec < INT64_MIN / sd + 1) return 0;
  *num = t.tv_sec * sd + sn;
#endif
  *den = sd;
  return 1;
}
/* the digits of the remainder past the ninth of the fraction, n of them */
static void sp_time_rem_digits(sp_Time t, char *out, int n) {
#if SP_HAVE_INT128
  sp_tu128 r = (sp_tu128)t.rn, d = (sp_tu128)t.rd;
  for (int i = 0; i < n; i++) {
    if (!d) { out[i] = '0'; continue; }
    r *= 10;
    out[i] = (char)('0' + (int)(r / d));
    r %= d;
  }
#else
  (void)t;
  memset(out, '0', (size_t)n);
#endif
}

/* Time.at(Rational): the exact num/den epoch, floored to the nanosecond
   (Time.at(-1r/3) is second -1, nanosecond 666666666). den is positive by
   sp_Rational's normalized-sign invariant. */
sp_Time sp_timev_at_div(int64_t num, int64_t den) {
  if (den == 0) sp_raise_cls("ZeroDivisionError", "divided by 0");
  int64_t sec = num / den;
  int64_t rem = num % den;
  if (rem < 0) { sec -= 1; rem += den; }
  /* rem < den, so rem * 1e9 needs more than 64 bits only when den does:
     a 128-bit product where the compiler has one, long double otherwise
     (a 32-bit build; the quotient is below 1e9 either way) */
#if SP_HAVE_INT128
  sp_tu128 scaled = (sp_tu128)rem * 1000000000;
  int64_t ns = (int64_t)(scaled / (sp_tu128)den);
  sp_Time r = { sec, (int32_t)ns, 0 };
  sp_time_rem_set(&r, scaled % (sp_tu128)den, (sp_tu128)den);   /* what the nanosecond leaves */
  return r;
#else
  int64_t ns = (int64_t)(((long double)rem * 1000000000.0L) / (long double)den);
  return (sp_Time){ sec, (int32_t)ns, 0 };
#endif
}

/* Exact Float -> (sec, nsec) shift. CRuby converts the Float through to_r,
   so the EXACT binary value of the double decides the nanosecond, floored
   (Time.at(100) - 1.3 has usec 699999, not 700000, because the double
   nearest -1.3 is -1.3000000000000000444...). Reproduce that with integer
   math: decompose the double into mantissa * 2^exp via frexp, widen the
   mantissa-nanoseconds product to 128 bits, and arithmetic-shift (which
   floors negatives) instead of multiplying in double precision. Returns 0
   when the second count falls outside int64 (about +-2.9e11 years). */
static int sp_time_shift_ns(double secs, sp_Time *t) {
  int64_t base_sec = t->tv_sec;
  int32_t base_ns = t->tv_nsec;
  /* CRuby routes the Float through to_r, so a non-finite value raises
     FloatDomainError (Time.at(Float::INFINITY), t + Float::NAN, ...) rather
     than reaching frexp -- where (int64_t)(NaN/Inf * 2^53) would be UB. */
  if (!isfinite(secs))
    sp_raise_cls("FloatDomainError", isnan(secs) ? "NaN" : (secs < 0 ? "-Infinity" : "Infinity"));
  int e;
  double m = frexp(secs, &e);
  int64_t mi = (int64_t)(m * 9007199254740992.0); /* m * 2^53, exact */
  e -= 53;
#if SP_HAVE_INT128
  if (e > 34) return 0;
  sp_int128 ns = (sp_int128)mi * 1000000000;
  if (e > 0) ns <<= e;
  /* Floor toward -inf (arithmetic shift), matching CRuby's #nsec/#usec, which
     truncate the exact rational. What the shift drops is the remainder
     below the nanosecond, kept beside it (sp_Time.rn / rd). */
  sp_tu128 frac = 0, fden = 0;
  if (e < 0) {
    if (-e > 126) ns = ns < 0 ? -1 : 0;
    else {
      fden = (sp_tu128)1 << -e;
      frac = (sp_tu128)ns & (fden - 1);
      ns >>= -e;
    }
  }
  sp_int128 total = ((sp_int128)base_sec * 1000000000 + base_ns) + ns;
  sp_int128 sec128 = total / 1000000000;
  int64_t rem = (int64_t)(total % 1000000000);
  if (rem < 0) { sec128 -= 1; rem += 1000000000; }
  if (sec128 > INT64_MAX || sec128 < INT64_MIN) return 0;
  int64_t sec = (int64_t)sec128;
#else
  /* no 128-bit integer (a 32-bit build): the same in long double, whose
     64-bit mantissa on x86 holds the nanosecond count of any date a
     32-bit sp_int can express; the floor is explicit */
  long double nsd = ldexpl((long double)mi * 1000000000.0L, e);
  long double totd = ((long double)base_sec * 1000000000.0L + (long double)base_ns) + floorl(nsd);
  long double secd = floorl(totd / 1000000000.0L);
  if (!(secd < 9223372036854775808.0L && secd >= -9223372036854775808.0L)) return 0;
  int64_t sec = (int64_t)secd;
  int64_t rem = (int64_t)(totd - (long double)sec * 1000000000.0L);
  if (rem < 0) { sec -= 1; rem += 1000000000; }
#endif
  t->tv_sec = sec;
  t->tv_nsec = (int32_t)rem;
#if SP_HAVE_INT128
  if (frac && !sp_time_rem_add(t, frac, fden)) return 0;
#endif
  return 1;
}

void sp_timev_frac_of_rat(int64_t m, int64_t den, sp_TimeFrac *f) {
  sp_Time t = sp_timev_at_div(m, den);
  f->ns = t.tv_nsec; f->rn = t.rn; f->rd = t.rd;
}
void sp_timev_frac_of_f(double frac, sp_TimeFrac *f) {
  sp_Time t = { 0, 0, 0 };
  (void)sp_time_shift_ns(frac, &t);
  f->ns = t.tv_nsec; f->rn = t.rn; f->rd = t.rd;
}

/* POSIX convention: keep tv_nsec in [0, 1e9). For negative epoch with
   a non-integer fractional part, decrement tv_sec and roll the fraction
   into the positive nsec range -- so Time.at(-0.5).to_i returns -1, not 0. */
sp_Time sp_timev_at_float(double epoch) {
  sp_Time r = { 0, 0, 0 };
  if (!sp_time_shift_ns(epoch, &r))
    sp_raise_cls("RangeError", sp_sprintf("float %.10g out of range of Time", epoch));
  return r;
}

/* Time.new(y[,mo[,d[,h[,mi[,s]]]]]) -- local construction. mktime
   interprets the broken-down value in the host local zone and resolves
   DST itself (tm_isdst=-1). The fixed-offset 7-arg form is a separate
   issue. */
/* CRuby validates each civil component against a fixed range before
   normalizing overflow into neighbouring fields (e.g. Feb 30 -> Mar 1 is
   allowed, but mon 13 / mday 32 / hour 25 raise ArgumentError) (#3099). */
static void sp_time_check_fields(int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) {
  if (mo < 1 || mo > 12) sp_raise_cls("ArgumentError", "mon out of range");
  if (d  < 1 || d  > 31) sp_raise_cls("ArgumentError", "mday out of range");
  if (h  < 0 || h  > 24) sp_raise_cls("ArgumentError", "hour out of range");
  if (mi < 0 || mi > 59) sp_raise_cls("ArgumentError", "min out of range");
  if (s  < 0 || s  > 60) sp_raise_cls("ArgumentError", "sec out of range");
  /* 24:00:00 alone is the next midnight */
  if (h == 24 && mi) sp_raise_cls("ArgumentError", "min out of range");
  if (h == 24 && s) sp_raise_cls("ArgumentError", "sec out of range");
}
/* A number given for a field is first refused by the width CRuby keeps the field in, which its message does not name,
   each in turn; a field of a String (Time.new("2000-01-32 ...")) has no such check */
static void sp_time_check_args(int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) {
  const int64_t v[] = { mo, d, h, mi, s };
  static const int most[] = { 15, 31, 31, 63, 63 };
  for (int i = 0; i < 5; i++) {
    if (v[i] < INT32_MIN || v[i] > INT32_MAX)
      sp_raise_cls("RangeError", sp_sprintf("integer %lld too %s to convert to 'int'", (long long)v[i], v[i] < 0 ? "small" : "big"));
    if (v[i] < 0 || v[i] > most[i]) sp_raise_cls("ArgumentError", "argument out of range");
  }
  sp_time_check_fields(mo, d, h, mi, s);
}

static int64_t sp_time_civil_epoch(int64_t y, int64_t mo, int64_t d,
                                   int64_t h, int64_t mi, int64_t s);

/* localtime/gmtime may share a process-wide buffer. Copying their result
   still races with another OS worker; resolve into caller-owned storage.
   Unlike localtime, POSIX localtime_r need not act as if it called tzset. */
static struct tm *sp_time_local_tm(time_t s, struct tm *bd) {
#ifndef __wasi__  /* WASI has no time zone database and no tzset */
  sp_env_lock();   /* (tzset reads TZ) */
  tzset();
#endif
  struct tm *r = localtime_r(&s, bd);
#ifndef __wasi__
  sp_env_unlock();
#endif
  return r;
}

static int32_t sp_time_tm_offset(const struct tm *l, time_t s) {
  return (int32_t)(sp_time_civil_epoch((int64_t)l->tm_year + 1900, l->tm_mon + 1, l->tm_mday,
                                       l->tm_hour, l->tm_min, l->tm_sec) - (int64_t)s);
}

/* The seconds of 400 Gregorian years: a whole number of weeks, so a second
   moved by a multiple of it keeps its weekday, its place in the year and
   the zone rules that depend on them. */
#define SP_TIME_400Y INT64_C(12622780800)
/* A local second the C library cannot break down (its tm_year is an int):
   the zone offset of the same place in a year between 2000 and 2400, which
   CRuby reads off a compatible year too, or for a second before the zone's
   records the offset they start with (its local mean time, read at year 1).
   Answers 0 where even that fails. */
static int sp_time_far_local(int64_t sec, struct tm *probe, int32_t *off) {
  int64_t base = INT64_C(946684800);   /* 2000-01-01 00:00:00 UTC */
  int64_t r = (sec - base) % SP_TIME_400Y;
  if (r < 0) r += SP_TIME_400Y;
  time_t s = sec < 0 ? (time_t)INT64_C(-62135596800) : (time_t)(base + r);
  if (!sp_time_local_tm(s, probe)) return 0;
  *off = sp_time_tm_offset(probe, s);
  return 1;
}
/* Not mktime(gmtime(s)) - s: macOS mktime answers -1 for any year before 1900. */
static int32_t sp_time_local_offset(time_t s) {
  struct tm local;
  struct tm *l = sp_time_local_tm(s, &local);
  int32_t far = 0;
  if (!l) return sp_time_far_local((int64_t)s, &local, &far) ? far : 0;
  return sp_time_tm_offset(l, s);
}

/* Is local Time t's zone fixed for its second (sp_time.h)? */
static int sp_time_lfixed(sp_Time t) { return t.is_utc == 0 && t.lfix && t.lsec == t.tv_sec; }

/* A zone name kept by a fixed local Time: one copy per name for the life
   of the process (a handful of names in any run), outside the GC, so a
   Time holds it whatever its length. A race that adds a name twice leaves
   two equal copies, which is harmless. */
typedef struct SpZoneName { struct SpZoneName *next; char name[]; } SpZoneName;
static SpZoneName *sp_zone_names;
static const char *sp_zone_name_intern(const char *z) {
  for (SpZoneName *n = __atomic_load_n(&sp_zone_names, __ATOMIC_ACQUIRE); n; n = n->next)
    if (strcmp(n->name, z) == 0) return n->name;
  size_t len = strlen(z);
  SpZoneName *n = (SpZoneName *)malloc(sizeof(SpZoneName) + len + 1);
  if (!n) return "";
  memcpy(n->name, z, len + 1);
  n->next = __atomic_load_n(&sp_zone_names, __ATOMIC_ACQUIRE);
  while (!__atomic_compare_exchange_n(&sp_zone_names, &n->next, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {}
  return n->name;
}

/* A local Time with its zone resolved now, under the process zone: the
   offset, the name and summer time kept for the rest of its life. */
static sp_Time sp_timev_fix(sp_Time t) {
  if (t.is_utc != 0 || sp_time_lfixed(t)) return t;
  time_t s = (time_t)t.tv_sec;
  struct tm b;
  if (!sp_time_local_tm(s, &b)) return t;
  t.utc_off = sp_time_tm_offset(&b, s);
  /* (strftime answers 0 for a name its buffer cannot hold: a larger one, to any length) */
  char zs[SP_TIME_ZBUF], *zn = zs;
  size_t cap = sizeof zs;
  while (strftime(zn, cap, "%Z", &b) == 0 && cap < ((size_t)1 << 20)) {
    if (zn != zs) free(zn);
    cap *= 4;
    if (!(zn = (char *)malloc(cap))) { zn = zs; zs[0] = 0; break; }
  }
  if (cap >= ((size_t)1 << 20)) zn[0] = 0;   /* (a zone that names nothing at all) */
  t.lzn = sp_zone_name_intern(zn);
  if (zn != zs) free(zn);
  t.ldst = (int8_t)(b.tm_isdst > 0);
  t.lfix = 1;
  t.lsec = t.tv_sec;
  return t;
}
/* ... in place, where a field of the heap Time is read */
const sp_Time *sp_time_fix(const sp_Time *t) {
  if (t->is_utc == 0 && !sp_time_lfixed(*t)) *(sp_Time *)t = sp_timev_fix(*t);
  return t;
}

/* A local time that a clock set back shows two times: CRuby answers the
   later one, where mktime picks by the C library. e is one of the two, and
   the other is as far from it as the clock moved. */
static int64_t sp_time_later_twin(int64_t e) {
  int64_t off = sp_time_local_offset((time_t)e), next = sp_time_local_offset((time_t)(e + 10800));
  int64_t back = off - next;
  if (back <= 0 || back > 10800) return e;
  return sp_time_local_offset((time_t)(e + back)) == next ? e + back : e;
}

sp_Time sp_timev_new(int64_t y, int64_t mo, int64_t d,
                    int64_t h, int64_t mi, int64_t s) {
  sp_time_check_args(mo, d, h, mi, s);
  struct tm tm;
  memset(&tm, 0, sizeof(tm));
  /* (a year past what tm_year holds is not mktime's either) */
  int fits = y >= INT_MIN + (int64_t)1900 && y <= INT_MAX;
  tm.tm_year = fits ? (int)(y - 1900) : 0;
  tm.tm_mon  = (int)mo - 1;
  tm.tm_mday = (int)d;
  tm.tm_hour = (int)h;
  tm.tm_min  = (int)mi;
  tm.tm_sec  = (int)s;
  tm.tm_isdst = -1;
  tm.tm_wday = -1;
  sp_env_lock();   /* (mktime reads TZ) */
  time_t e = fits ? mktime(&tm) : (time_t)-1;
  sp_env_unlock();
  if (e == (time_t)-1 && tm.tm_wday == -1) {
    /* Not the -1 epoch: mktime refused the year (macOS, before 1900); resolve via localtime, twice to settle an offset change. */
    int64_t guess = sp_time_civil_epoch(y, mo, d, h, mi, s);
    int64_t epoch = guess - sp_time_local_offset((time_t)guess);
    epoch = guess - sp_time_local_offset((time_t)epoch);
    return sp_timev_fix((sp_Time){ epoch, 0, 0 });
  }
  return sp_timev_fix((sp_Time){ sp_time_later_twin((int64_t)e), 0, 0 });
}

/* Civil (y, mo, d, h, mi, s) -> UTC epoch seconds. Avoid timegm
   (not portable; absent on MSVCRT). Compute the epoch via Howard
   Hinnant's days_from_civil + a manual hour/minute/second add. */
static int64_t sp_time_civil_epoch(int64_t y, int64_t mo, int64_t d,
                                   int64_t h, int64_t mi, int64_t s) {
  int64_t yy = y - (mo <= 2 ? 1 : 0);
  int64_t era = (yy >= 0 ? yy : yy - 399) / 400;
  int64_t yoe = yy - era * 400;
  int64_t doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = era * 146097 + doe - 719468;
  return days * 86400 + h * 3600 + mi * 60 + s;
}

/* Time.utc(y, m, d, h, mi, s) -- UTC construction. */
/* The month argument of the civil constructors accepts an English month name
   as well as a number: Time.utc(2020, "feb", 4). A plain strtoll read those as
   zero and the constructor rejected them (#3703). */
int64_t sp_time_month_arg(const char *s) {
  static const char *const names[12] = {
    "jan", "feb", "mar", "apr", "may", "jun",
    "jul", "aug", "sep", "oct", "nov", "dec" };
  if (!s) return 0;
  if (strlen(s) == 3) {
    char pre[4];
    for (int i = 0; i < 3; i++) {
      char ch = s[i];
      pre[i] = (ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : ch;
    }
    pre[3] = '\0';
    for (int m = 0; m < 12; m++)
      if (strcmp(pre, names[m]) == 0) return (int64_t)(m + 1);
  }
  /* anything else is read as an Integer, and rejected the way Integer() would
     be: CRuby takes only the three-letter abbreviations by name */
  return sp_time_str_field(s);
}
/* A civil field given as a String: CRuby reads it in base 10
   (rb_str_to_inum(s, 10, TRUE)), so "08" is 8, not an octal misread, and
   "0x1" or "abc" are Integer()'s ArgumentError */
int64_t sp_time_str_field(const char *s) {
  return (int64_t)sp_str_to_i_strict_base(s, 10);
}

sp_Time sp_timev_new_utc(int64_t y, int64_t mo, int64_t d,
                        int64_t h, int64_t mi, int64_t s) {
  sp_time_check_args(mo, d, h, mi, s);
  return (sp_Time){ sp_time_civil_epoch(y, mo, d, h, mi, s), 0, 1 };
}

/* A zone argument (`in:`, Time.new's 7th positional, or localtime /
   getlocal's String): CRuby's utc_offset_arg. "UTC" in any case and "Z" are
   UTC; a military letter is a whole-hour offset ("A".."I" +1..+9, "K".."M"
   +10..+12, "N".."Y" -1..-12, no "J"); otherwise "+HH", "+HHMM", "+HHMMSS",
   "+HH:MM" or "+HH:MM:SS", minutes and seconds below 60, where a negative
   zero ("-00:00") is UTC as well. Any other spelling is CRuby's ArgumentError
   naming the forms, and an offset of a day or more its "utc_offset out of
   range" (#3696, #3697, #3698). */
static int64_t sp_time_zone_read(const char *z, int *is_utc_out) {
  *is_utc_out = 0;
  if (!z) sp_raise_cls("ArgumentError", "invalid time zone");
  size_t len = strlen(z);
  const char *min = NULL, *sec = NULL;
  int64_t n = 0;
  switch (len) {
  case 1:
    if (z[0] == 'Z') { *is_utc_out = 1; return 0; }
    if (z[0] >= 'A' && z[0] <= 'I') return (int64_t)(z[0] - 'A' + 1) * 3600;
    if (z[0] >= 'K' && z[0] <= 'M') return (int64_t)(z[0] - 'A') * 3600;
    if (z[0] >= 'N' && z[0] <= 'Y') return (int64_t)('M' - z[0]) * 3600;
    goto invalid;
  case 3:
    if ((z[0] | 0x20) == 'u' && (z[1] | 0x20) == 't' && (z[2] | 0x20) == 'c') { *is_utc_out = 1; return 0; }
    break;                                          /* "+HH" */
  case 9: if (z[6] != ':') goto invalid; sec = z + 7; /* fall through: "+HH:MM:SS" */
  case 6: if (z[3] != ':') goto invalid; min = z + 4; break;   /* "+HH:MM" */
  case 7: sec = z + 5;                              /* fall through: "+HHMMSS" */
  case 5: min = z + 3; break;                       /* "+HHMM" */
  default: goto invalid;
  }
  if (sec) {
    if (!isdigit((unsigned char)sec[0]) || !isdigit((unsigned char)sec[1]) || sec[0] > '5') goto invalid;
    n += (sec[0] - '0') * 10 + (sec[1] - '0');
  }
  if (min) {
    if (!isdigit((unsigned char)min[0]) || !isdigit((unsigned char)min[1]) || min[0] > '5') goto invalid;
    n += ((min[0] - '0') * 10 + (min[1] - '0')) * 60;
  }
  if ((z[0] != '+' && z[0] != '-') || !isdigit((unsigned char)z[1]) || !isdigit((unsigned char)z[2])) goto invalid;
  n += (int64_t)((z[1] - '0') * 10 + (z[2] - '0')) * 3600;
  if (z[0] == '-') {
    if (n == 0) { *is_utc_out = 1; return 0; }
    n = -n;
  }
  return n;
invalid: {
  SP_GC_ROOT_STR(z);
  sp_raise_cls("ArgumentError", sp_sprintf("\"+HH:MM\", \"-HH:MM\", \"UTC\" or \"A\"..\"I\",\"K\"..\"Z\" expected for utc_offset: %s", z));
  return 0;
}
}

int64_t sp_time_zone_arg_off(const char *z, int *is_utc_out) {
  if (z && strlen(z) != sp_str_byte_len(z)) sp_raise_cls("ArgumentError", "string contains null byte");
  int64_t n = sp_time_zone_read(z, is_utc_out);
  if (n <= -86400 || n >= 86400) sp_raise_cls("ArgumentError", "utc_offset out of range");
  return n;
}

/* Re-read a Time in the zone the argument names (#3698). */
sp_Time sp_timev_in_zone_i(sp_Time t, int64_t off) {
  if (off <= -86400 || off >= 86400)
    sp_raise_cls("ArgumentError", "utc_offset out of range");
  t.is_utc = 2; t.utc_off = (int32_t)off; t.lzn = NULL;
  return t;
}
sp_Time sp_timev_in_zone_s(sp_Time t, const char *z) {
  int isu = 0;
  int64_t off = sp_time_zone_arg_off(z, &isu);
  if (isu) { t.is_utc = 1; t.utc_off = 0; }
  else { t.is_utc = 2; t.utc_off = (int32_t)off; t.lzn = NULL; }
  return t;
}

/* Time.new(y, mo, d, h, mi, s, utc_offset) -- the civil value is read in a
   fixed zone off seconds east of UTC, so the epoch is the UTC epoch of the
   same civil value minus that offset. CRuby bounds the offset to a day. */
sp_Time sp_timev_new_off(int64_t y, int64_t mo, int64_t d,
                        int64_t h, int64_t mi, int64_t s, int64_t off) {
  if (off <= -86400 || off >= 86400)
    sp_raise_cls("ArgumentError", "utc_offset out of range");
  sp_time_check_args(mo, d, h, mi, s);
  sp_Time t = { sp_time_civil_epoch(y, mo, d, h, mi, s) - off, 0, 2 };
  t.utc_off = (int32_t)off;
  return t;
}

/* Time.utc/local(y, mo, d, h, mi, s, usec) -- the 7th positional argument is
   microseconds of second. Setting the subsecond part does not change tv_sec,
   so a local Time's fixed zone stays intact. */
sp_Time sp_timev_with_usec(sp_Time t, int64_t usec) {
  if (usec < 0 || usec >= 1000000)
    sp_raise_cls("ArgumentError", "subsecx out of range");
  t.tv_nsec = (int32_t)(usec * 1000);
  t.rn = t.rd = 0;
  return t;
}
/* a Float microsecond argument carries into the nanosecond field (#3092). */
sp_Time sp_timev_with_usec_f(sp_Time t, double usec) {
  if (usec < 0 || usec >= 1000000)
    sp_raise_cls("ArgumentError", "subsecx out of range");
  t.tv_nsec = (int32_t)(usec * 1000.0);
  t.rn = t.rd = 0;
  return t;
}

/* Time.new(String) reads a year of four digits or more, then as many of "-MM", "-DD", " HH:MM:SS" and ".frac" as are
   written (the time is all three fields or none), then one word that names the zone, with blanks around it. A string of
   a year alone, or of a date and a zone, is a time; a date alone is not. Every other shape is CRuby's ArgumentError. A
   string without a zone reads its fields in the default zone `dz`: 0 host-local, 1 UTC, 2 the fixed offset `doff`
   (Time.new(str, in: zone)). */
static sp_Time sp_timev_civil_dz(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t sec,
                                 int dz, int64_t doff) {
  if (dz == 1) return sp_timev_new_utc(y, mo, d, h, mi, sec);
  if (dz == 2) return sp_timev_new_off(y, mo, d, h, mi, sec, doff);
  return sp_timev_new(y, mo, d, h, mi, sec);
}

const char *sp_str_inspect(const char *s);
const char *sp_sprintf(const char *fmt, ...);  /* generated TU */
typedef struct {
  int64_t year; int mon, mday, hour, min, sec;   /* (hour is -1 where no time is written) */
  const char *frac; int nfrac;                   /* the fraction's digits, the first `prec` of them */
  const char *zone; int nzone;
} sp_TimeStr;
/* The two digits of field `name` after *pp, one separator past it, at most `max` */
static int sp_time_str_2(const char **pp, const char *name, int max) {
  const char *p = *pp + 1;
  if (!isdigit((unsigned char)p[0]) || !isdigit((unsigned char)p[1]) || isdigit((unsigned char)p[2])) {
    char after[16] = "";
    if (p[-1] == '-' || p[-1] == ':') snprintf(after, sizeof after, " after '%c'", p[-1]);
    size_t left = strlen(p);
    sp_raise_cls("ArgumentError", sp_sprintf("two digits %s is expected%s: %.*s", name, after,
                                             (int)(left > 10 ? 10 : left) + 1, p - 1));
  }
  *pp = p + 2;
  int v = (p[0] - '0') * 10 + (p[1] - '0');
  if (v > max) sp_raise_cls("ArgumentError", sp_sprintf("%s out of range", name));
  return v;
}
/* The minutes or the seconds after *pp, whose time began at `t0`: `prev` is the field before it */
static int sp_time_str_ms(const char **pp, const char *t0, const char *prev, const char *name) {
  const char *p = *pp;
  int upto = (int)(p - t0) + (*p != 0);
  if (*p == '.') sp_raise_cls("ArgumentError", sp_sprintf("fraction %s is not supported: %.*s", prev, upto, t0));
  if (*p != ':') sp_raise_cls("ArgumentError", sp_sprintf("missing %s part: %.*s", name, (int)(p - t0) + 1, t0));
  return sp_time_str_2(pp, name, 63);
}
static sp_TimeStr sp_time_str_read(const char *s, int64_t prec) {
  sp_TimeStr r = { 0, 1, 1, -1, 0, 0, NULL, 0, NULL, 0 };
  size_t len = strlen(s), nd = 0;
  const char *p = s + (*s == '+' || *s == '-');
  if (sp_str_byte_len(s) != len) sp_raise_cls("ArgumentError", "string contains null byte");
  if (!isdigit((unsigned char)*p) || isspace((unsigned char)s[len - 1]))
    sp_raise_cls("ArgumentError", sp_sprintf("can't parse: %s", sp_str_inspect(s)));
  for (; isdigit((unsigned char)p[nd]); nd++) {
    r.year = r.year * 10 + (p[nd] - '0');
    /* (its seconds from the epoch, in the zone it is of, fit a word) */
    if (r.year > 292277000000) sp_raise_cls("NotImplementedError", "a Time past the year 292277000000 is not supported");
  }
  if (p + nd < s + 4)   /* (its sign counts, as CRuby has it) */
    sp_raise_cls("ArgumentError", sp_sprintf("year must be 4 or more digits: %.*s", (int)(p + nd - s), s));
  if (*s == '-') r.year = -r.year;
  p += nd;
  if (*p == 0) { r.hour = 0; return r; }
  int day = 0;   /* (a time follows a whole date alone) */
  if (*p == '-') {
    r.mon = sp_time_str_2(&p, "mon", 15);
    if (*p == '-') { r.mday = sp_time_str_2(&p, "mday", 31); day = 1; }
  }
  if (day && (*p == ' ' || *p == 'T') && isdigit((unsigned char)p[1])) {
    const char *t0 = p + 1;
    r.hour = sp_time_str_2(&p, "hour", 31);
    r.min = sp_time_str_ms(&p, t0, "hour", "min");
    r.sec = sp_time_str_ms(&p, t0, "min", "sec");
    if (r.hour == 24 && (r.min || r.sec))   /* (24:00:00 alone is the next midnight) */
      sp_raise_cls("ArgumentError", r.min ? "min out of range" : "sec out of range");
    if (*p == '.') {
      r.frac = ++p;
      while (isdigit((unsigned char)p[r.nfrac]) && (prec < 0 || r.nfrac < prec)) r.nfrac++;
      if (r.nfrac == 0) {
        int cl = *p != 0;   /* (the character there, whole) */
        while (cl && ((unsigned char)p[cl] & 0xC0) == 0x80) cl++;
        sp_raise_cls("ArgumentError", sp_sprintf("subsecond expected after dot: %.*s", (int)(p - t0) + cl, t0));
      }
      while (isdigit((unsigned char)*p)) p++;
    }
  }
  while (isspace((unsigned char)*p)) p++;
  r.zone = p;
  while (*p && !isspace((unsigned char)*p)) p++;
  r.nzone = (int)(p - r.zone);
  while (isspace((unsigned char)*p)) p++;
  if (*p) sp_raise_cls("ArgumentError", sp_sprintf("can't parse at: %s", p));
  if (r.nzone == 0 && r.hour < 0) sp_raise_cls("ArgumentError", "no time information");
  if (r.hour < 0) r.hour = 0;
  return r;
}
static sp_Time sp_timev_parse_dz(const char *s, int dz, int64_t doff, int64_t prec) {SP_GC_ROOT_STR(s);
  sp_TimeStr r = sp_time_str_read(s, prec);
  if (r.nzone) {
    int isu = 0;
    const char *z = sp_sprintf("%.*s", r.nzone, r.zone); SP_GC_ROOT_STR(z);
    doff = sp_time_zone_read(z, &isu);
    dz = isu ? 1 : 2;
  }
  sp_time_check_fields(r.mon, r.mday, r.hour, r.min, r.sec);
  /* (a malformed zone is refused before the fields, one out of range after) */
  if (doff <= -86400 || doff >= 86400) sp_raise_cls("ArgumentError", "utc_offset out of range");
  sp_Time t = sp_timev_civil_dz(r.year, r.mon, r.mday, r.hour, r.min, r.sec, dz, doff);
  int64_t sub = 0, below = 0, rd = 1;
  for (int i = 0; i < 9; i++) sub = sub * 10 + (i < r.nfrac ? r.frac[i] - '0' : 0);
  int nf = r.nfrac;
  while (nf > 9 && r.frac[nf - 1] == '0') nf--;
  if (nf > 18) sp_raise_cls("NotImplementedError", "a Time of more than 18 digits after the second is not supported");
  for (int i = 9; i < nf; i++) { below = below * 10 + (r.frac[i] - '0'); rd *= 10; }
  t.tv_nsec = (int32_t)sub;
  if (below) {
    int64_t a = rd, b = below;
    while (b) { int64_t m = a % b; a = b; b = m; }
    t.rn = below / a; t.rd = rd / a;
  }
  return t;
}

sp_Time sp_timev_parse(const char *s) { return sp_timev_parse_dz(s, 0, 0, 9); }
/* Does the string form write its own zone? Then Time.new's `in:` is never
   converted. A string the grammar refuses raises here, ahead of that conversion. */
int sp_time_str_has_zone(const char *s, int64_t prec) { return sp_time_str_read(s, prec).nzone > 0; }
/* (`prec`: how many digits of the fraction count, Time.new's `precision:`; a negative one is no limit) */
sp_Time sp_timev_parse_in(const char *s, int dz, int64_t doff, int64_t prec) { return sp_timev_parse_dz(s, dz, doff, prec); }

sp_Time sp_timev_utc(sp_Time t) {
  t.is_utc = 1;
  return t;
}

sp_Time sp_timev_localtime(sp_Time t) {
  if (t.is_utc != 0) t.lfix = 0;
  t.is_utc = 0;
  return sp_timev_fix(t);
}
/* Time#getlocal(off)/#localtime(off): reinterpret the instant in a fixed zone
   `off` seconds east of UTC, without changing the underlying epoch (#3093). */
sp_Time sp_timev_getlocal_off(sp_Time t, int64_t off) {
  if (off <= -86400 || off >= 86400)
    sp_raise_cls("ArgumentError", "utc_offset out of range");
  t.is_utc = 2;
  t.utc_off = (int32_t)off;
  t.lzn = NULL;
  return t;
}

/* Exact inverse of sp_time_civil_epoch: convert epoch seconds to broken-down
   UTC civil fields in O(1) using Howard Hinnant's civil_from_days algorithm.
   The full year goes to *year (when given): tm_year is an int, which a year
   past about 2.1e9 does not fit, and holds 0 then (the other fields are
   right for any second). */
static void sp_time_epoch_to_tm(int64_t sec, struct tm *bd, int64_t *year) {
  memset(bd, 0, sizeof(*bd));
  /* Floored Euclidean division by 86400; avoids sec - 86399 underflow at INT64_MIN. */
  int64_t days = sec / 86400;
  int64_t rem = sec % 86400;
  if (rem < 0) {
    days--;
    rem += 86400;
  }
  int64_t z = days + 719468;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  int64_t doe = z - era * 146097;                                      /* [0, 146096] */
  int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; /* [0, 399] */
  int64_t y = yoe + era * 400;
  int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);               /* [0, 365] */
  int64_t mp = (5 * doy + 2) / 153;                                    /* [0, 11] */
  int64_t d = doy - (153 * mp + 2) / 5 + 1;                            /* [1, 31] */
  int64_t m = mp + (mp < 10 ? 3 : -9);                                 /* [1, 12] */
  y += (m <= 2);
  int64_t tm_yr = y - 1900;
  if (year) *year = y;
  if (tm_yr < INT_MIN || tm_yr > INT_MAX) tm_yr = 0;

  /* 1970-01-01 was Thursday (wday = 4). Reduce days % 7 first to avoid overflow. */
  int wday = (int)(days % 7) + 4;
  if (wday < 0) wday += 7;
  else if (wday >= 7) wday -= 7;

  /* Convert March-based doy (0..365) to January-based tm_yday (0..365).
     For m >= 3, y == yoe + era * 400 so leap(y) depends only on yoe. */
  int yday;
  if (m <= 2) {
    yday = (int)(doy - 306);
  } else {
    int leap = ((yoe & 3) == 0 && (yoe % 100 != 0 || yoe == 0));
    yday = (int)doy + 59 + leap;
  }

  int r3600 = (int)(rem % 3600);
  bd->tm_year  = (int)tm_yr;
  bd->tm_mon   = (int)(m - 1);
  bd->tm_mday  = (int)d;
  bd->tm_hour  = (int)(rem / 3600);
  bd->tm_min   = r3600 / 60;
  bd->tm_sec   = r3600 % 60;
  bd->tm_wday  = wday;
  bd->tm_yday  = yday;
  bd->tm_isdst = 0;
}

static inline int sp_time_add_off(int64_t sec, int32_t off, int64_t *out) {
  if (off > 0 ? sec > INT64_MAX - off : sec < INT64_MIN - off) return 0;
  *out = sec + (int64_t)off;
  return 1;
}

/* is_utc selects civil conversion vs localtime, off is UTC offset in seconds,
   zbuf is the timezone abbreviation (SP_TIME_ZBUF bytes). The offset is computed
   (sp_time_local_offset), not read from %z: MSVCRT's %z emits the
   timezone name, not ±HHMM. Answers the full year, which tm_year (an int)
   cannot hold past about 2.1e9: bd->tm_year is 0 for such a year. */
int64_t sp_timev_vtm_y(sp_Time t, struct tm *bd, int32_t *off, char *zbuf) {
  int64_t year = 1900;
  if (t.is_utc == 2) {
    /* fixed offset: the civil value is the UTC civil value shifted east */
    int64_t sh;
    if (!sp_time_add_off(t.tv_sec, t.utc_off, &sh)) memset(bd, 0, sizeof(*bd));
    else sp_time_epoch_to_tm(sh, bd, &year);
    if (off) *off = t.utc_off;
    if (zbuf) snprintf(zbuf, SP_TIME_ZBUF, "%s", t.lzn ? t.lzn : "");
  } else if (t.is_utc) {
    sp_time_epoch_to_tm(t.tv_sec, bd, &year);
    if (off) *off = 0;
    if (zbuf) { zbuf[0]='U'; zbuf[1]='T'; zbuf[2]='C'; zbuf[3]=0; }
  } else if (sp_time_lfixed(t)) {
    /* a local Time whose zone was fixed: the UTC civil value shifted by the kept offset */
    int64_t sh;
    if (!sp_time_add_off(t.tv_sec, t.utc_off, &sh)) memset(bd, 0, sizeof(*bd));
    else sp_time_epoch_to_tm(sh, bd, &year);
    bd->tm_isdst = t.ldst;
    if (off) *off = t.utc_off;
    if (zbuf) snprintf(zbuf, SP_TIME_ZBUF, "%s", t.lzn ? t.lzn : "");
  } else {
    time_t s = (time_t)t.tv_sec;
    int ok = sp_time_local_tm(s, bd) != NULL;
    int32_t lo = 0;
    int64_t sh;
    if (ok) {
      year = (int64_t)bd->tm_year + 1900;
      lo = sp_time_tm_offset(bd, s);
      if (zbuf && strftime(zbuf, SP_TIME_ZBUF, "%Z", bd) == 0) zbuf[0] = 0;
    }
    else {
      /* past the C library's years: the civil value shifted by the offset
         the zone has at the same place in a year it does know */
      struct tm probe;
      ok = sp_time_far_local(t.tv_sec, &probe, &lo) && sp_time_add_off(t.tv_sec, lo, &sh);
      if (!ok) { memset(bd, 0, sizeof(*bd)); lo = 0; if (zbuf) zbuf[0] = 0; }
      else {
        sp_time_epoch_to_tm(sh, bd, &year);
        bd->tm_isdst = probe.tm_isdst;
        if (zbuf && strftime(zbuf, SP_TIME_ZBUF, "%Z", &probe) == 0) zbuf[0] = 0;
      }
    }
    if (off) *off = lo;
  }
  return year;
}
void sp_timev_vtm(sp_Time t, struct tm *bd, int32_t *off, char *zbuf) { (void)sp_timev_vtm_y(t, bd, off, zbuf); }

int64_t sp_timev_year(sp_Time t){struct tm b;return sp_timev_vtm_y(t,&b,NULL,NULL);}
int64_t sp_timev_mon(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)(b.tm_mon+1);}
int64_t sp_timev_mday(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)b.tm_mday;}
int64_t sp_timev_hour(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)b.tm_hour;}
int64_t sp_timev_min(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)b.tm_min;}
int64_t sp_timev_sec(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)b.tm_sec;}
int64_t sp_timev_wday(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)b.tm_wday;}
int64_t sp_timev_yday(sp_Time t){struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)(b.tm_yday+1);}
int64_t sp_timev_isdst(sp_Time t){if(t.is_utc)return 0;struct tm b;sp_timev_vtm(t,&b,NULL,NULL);return (int64_t)(b.tm_isdst>0?1:0);}
int64_t sp_timev_utc_offset(sp_Time t){if(t.is_utc==2||sp_time_lfixed(t))return (int64_t)t.utc_off;if(t.is_utc)return 0;return (int64_t)sp_time_local_offset((time_t)t.tv_sec);}

/* Time + Numeric / Time - Numeric. secs may be fractional; the shift is
   exact in the double's binary value (see sp_time_shift_ns). The zone kind
   and offset are inherited from the receiver. */
sp_Time sp_timev_add(sp_Time t, double secs) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  sp_Time r = t;
  if (!sp_time_shift_ns(secs, &r))
    sp_raise_cls("RangeError", "time out of range");
  return r;
}

/* strftime returns 0 -- never overruns the buffer -- when the formatted
   result would exceed it, which we surface as "". The 4 KB buffer covers
   any realistic format (CRuby's built-ins are ~25 bytes; this leaves room
   for long literal text or wide fields). A pathological field width
   (`"%1000000000F"`, which CRuby rejects with ERANGE) does not fit and
   yields "" -- a graceful empty string rather than a crash. */
/* Two decimal digits for civil fields (0..99). */
static inline void sp_time_put2(char *p, int v) {
  unsigned uv = (unsigned)v;
  p[0] = (char)('0' + uv / 10);
  p[1] = (char)('0' + uv % 10);
}

/* C-locale English weekday and month names matching CRuby's locale-independent
   Time#strftime, Time#httpdate, and Time#rfc2822. */
static const char sp_wday_abbr[7][4] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const sp_wday_full[7] = {
  "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
};
static const uint8_t sp_wday_full_len[7] = { 6, 6, 7, 9, 8, 6, 8 };
static const char sp_mon_abbr[12][4] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};
static const char sp_mon_abbr_up[12][4] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
  "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};
static const char *const sp_mon_full[12] = {
  "January", "February", "March", "April", "May", "June",
  "July", "August", "September", "October", "November", "December"
};
static const uint8_t sp_mon_full_len[12] = { 7, 8, 5, 5, 3, 4, 4, 6, 9, 7, 8, 8 };

/* Format signed 64-bit integer v in base 10 into buf (must hold >= 22 bytes). */
static size_t sp_time_i64_str(char *buf, int64_t v) {
  char tmp[24];
  size_t n = 0;
  int neg = v < 0;
  uint64_t mag = neg ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
  do {
    tmp[n++] = (char)('0' + (mag % 10));
    mag /= 10;
  } while (mag);
  size_t k = 0;
  if (neg) buf[k++] = '-';
  while (n > 0) buf[k++] = tmp[--n];
  buf[k] = 0;
  return k;
}

/* Format non-negative offset hours: 2-digit fast path for < 100h, variable-length
   decimal digits for >= 100h (possible from local TZif zones). */
static inline size_t sp_time_put_off_hour(char *p, int64_t oh) {
  if (oh < 100) {
    sp_time_put2(p, (int)oh);
    return 2;
  }
  return sp_time_i64_str(p, oh);
}

/* A year as Ruby writes it: zero-padded to four digits with the sign in
   front ("0012", "-0012", "10000"); a positive `width` is the whole field,
   sign included, as in "%4Y" ("-012"). C's %Y is not portable here: glibc
   does not pad it at all, and macOS pads a negative year inside the sign
   ("-012" for "-0012"). Returns the full length that would be written,
   matching snprintf. */
static int sp_time_year_field(char *buf, size_t cap, int64_t yr, int width) {
  int neg = yr < 0;
  uint64_t mag = neg ? (uint64_t)0 - (uint64_t)yr : (uint64_t)yr;
  int digits = width > 0 ? width - neg : 4;
  if (digits < 1) digits = 1;
  char tmp[24];
  int nd = 0;
  do {
    tmp[nd++] = (char)('0' + (mag % 10));
    mag /= 10;
  } while (mag);
  int pad = digits > nd ? digits - nd : 0;
  int total = neg + pad + nd;
  if (cap == 0) return total;
  size_t pos = 0;
  if (neg && pos + 1 < cap) buf[pos++] = '-';
  for (int i = 0; i < pad && pos + 1 < cap; i++) buf[pos++] = '0';
  while (nd > 0 && pos + 1 < cap) buf[pos++] = tmp[--nd];
  buf[pos] = 0;
  return total;
}

static int sp_time_year_str(char *buf, size_t cap, int64_t yr) {
  if (yr >= 0 && yr <= 9999 && cap >= 5) {
    unsigned y = (unsigned)yr;
    buf[0] = (char)('0' + y / 1000);
    buf[1] = (char)('0' + (y / 100) % 10);
    buf[2] = (char)('0' + (y / 10) % 10);
    buf[3] = (char)('0' + y % 10);
    buf[4] = 0;
    return 4;
  }
  return sp_time_year_field(buf, cap, yr, -1);
}

/* Write "<year>-MM-DD<sep>HH:MM:SS" directly from broken-down fields
   (sep is ' ' for to_s/inspect, 'T' for ISO 8601), avoiding strftime
   and snprintf on the common path. */
static size_t sp_time_civil_fmt(char *buf, size_t cap, const struct tm *b, int64_t y, char sep) {
  int year = sp_time_year_str(buf, cap, y);
  if (year < 0 || (size_t)year + 16 > cap) return 0;
  char *p = buf + year;
  p[0] = '-';
  sp_time_put2(p + 1, b->tm_mon + 1);
  p[3] = '-';
  sp_time_put2(p + 4, b->tm_mday);
  p[6] = sep;
  sp_time_put2(p + 7, b->tm_hour);
  p[9] = ':';
  sp_time_put2(p + 10, b->tm_min);
  p[12] = ':';
  sp_time_put2(p + 13, b->tm_sec);
  p[15] = 0;
  return (size_t)year + 15;
}

/* Ruby-compatible strftime: format all common C-locale text, numeric,
   composite, sub-second, epoch, and offset directives directly without
   libc strftime/snprintf, delegating only week-number directives
   (%U/%W/%V/%G/%g) and unfixed-local %Z to libc strftime. (#2635, #2636) */
static const char *sp_timev_strftime_n(sp_Time t, const char *fmt, size_t flen);
const char *sp_timev_strftime(sp_Time t, const char *fmt) { return sp_timev_strftime_n(t, fmt, strlen(fmt)); }
/* a program's format String, a NUL among its bytes: CRuby copies one like
   any other byte, where reading it as a C string ended the format there */
const char *sp_time_strftime_s(const sp_Time *t, const char *fmt) {
  int bin = sp_str_is_binary(fmt);
  const char *r = sp_timev_strftime_n(*sp_time_fix(t), fmt, sp_str_byte_len(fmt));
  /* a BINARY format answers a BINARY String, as CRuby's */
  if (bin) sp_str_mark_binary((char *)r);
  return r;
}
static const char *sp_timev_strftime_n(sp_Time t, const char *fmt, size_t flen) {
  if (!fmt) return sp_str_alloc(0);
  const char *fend = fmt + flen;
  /* is_utc is a 3-state kind, not a flag: kind 2 is a fixed offset whose
     civil fields are the UTC ones shifted by utc_off. sp_timev_vtm
     resolves all three kinds. */
  struct tm tmv;
  int32_t tm_off;
  int64_t tm_year64 = sp_timev_vtm_y(t, &tmv, &tm_off, NULL);
  /* libc may shift tm_year by one for the ISO week year before adding 1900.
     Use the same calendar in a safe 400-year cycle, then restore the year. */
  int64_t year_shift = 0;
  if (tm_year64 <= INT_MIN + 1900 || tm_year64 >= INT_MAX) {
    tmv.tm_year = 100 + (int)(tm_year64 % 400);
    year_shift = tm_year64 - (tmv.tm_year + 1900);
  }
  /* one buffer per thread: threads run in parallel, and a shared one
     handed a thread another thread's result (#11352) */
  static SP_TLS char out[8192];
  size_t oi = 0;
  for (const char *p = fmt; p < fend && oi < sizeof(out) - 128; p++) {
    if (*p != '%') { out[oi++] = *p; continue; }
    const char *tok = p++;
    int upcase = 0, downcase = 0, pad0 = 0, padsp = 0, nopad = 0, colon = 0;
    /* the padding the last of `0` `_` `-` asks for, as CRuby keeps one */
    char padc = 0;
    int width = -1;
    for (;;) {
      for (; p < fend; p++) {
        if (*p == '^') upcase = 1; else if (*p == '#') downcase = 1;
        else if (*p == '0') { pad0 = 1; padc = '0'; }
        else if (*p == '_') { padsp = 1; padc = ' '; }
        else if (*p == '-') { nopad = 1; padc = 0; } else break;
      }
      /* the width comes before the colons (`%10:z`), as CRuby reads them */
      if (p < fend && *p >= '0' && *p <= '9') {
        width = 0;
        while (p < fend && *p >= '0' && *p <= '9') {
          if (width < 1000000) width = width * 10 + (*p - '0');
          p++;
        }
      }
      /* CRuby reads four colons and goes on with what follows, flags and
         width included, so `%::::H` is `%H`; four right before `z` are one
         too many */
      for (colon = 0; p < fend && *p == ':' && colon < 4; p++) colon++;
      if (colon < 4 || (p < fend && *p == 'z')) break;
      colon = 0;
    }
    /* CRuby takes one to three colons only right before `z`; any other
       token with them is copied as written */
    int colon_bad = colon && (colon > 3 || p >= fend || *p != 'z');
    if (colon_bad && p >= fend) p = fend - 1;
    /* (a `%` there starts a directive of its own) */
    else if (colon_bad && *p == '%') p--;
    /* the E / O locale modifiers select an alternative representation the C
       locale does not have, so the unmodified directive is what they mean
       (#3705); before a directive that takes none (E: c C x X y Y, O: d e H
       I m M S u U V w W y) the token is copied as written, as CRuby does */
    if (!colon_bad && p + 1 < fend && (*p == 'E' || *p == 'O')) {
      const char *ok = *p == 'E' ? "cCxXyY" : "deHImMSuUVwWy";
      p++;
      if (!strchr(ok, *p)) { colon_bad = 1; if (*p == '%') p--; }
    }
    /* a format ending in a bare `%` is invalid, not a literal one (#3705) */
    if (p >= fend) sp_raise_cls("ArgumentError", sp_sprintf("invalid format: %.*s", (int)flen, fmt));
    char d = colon_bad ? 0 : *p;
    char val[128];
    size_t vl = 0;
    int is_space_pad_num = 0;
    int is_zero_pad_num = 0;
    int width_pad_space = 0;
    switch (d) {
    case '%':
      val[0] = '%'; vl = 1; width_pad_space = 1;
      break;
    case 'n':
      val[0] = '\n'; vl = 1; width_pad_space = 1;
      break;
    case 't':
      val[0] = '\t'; vl = 1; width_pad_space = 1;
      break;
    case 'a': {
      unsigned wd = (unsigned)tmv.tm_wday < 7 ? (unsigned)tmv.tm_wday : 0;
      memcpy(val, sp_wday_abbr[wd], 3); vl = 3; width_pad_space = 1;
      break;
    }
    case 'A': {
      unsigned wd = (unsigned)tmv.tm_wday < 7 ? (unsigned)tmv.tm_wday : 0;
      vl = sp_wday_full_len[wd];
      memcpy(val, sp_wday_full[wd], vl);
      width_pad_space = 1;
      break;
    }
    case 'b':
    case 'h': {
      unsigned mo = (unsigned)tmv.tm_mon < 12 ? (unsigned)tmv.tm_mon : 0;
      memcpy(val, sp_mon_abbr[mo], 3); vl = 3; width_pad_space = 1;
      break;
    }
    case 'B': {
      unsigned mo = (unsigned)tmv.tm_mon < 12 ? (unsigned)tmv.tm_mon : 0;
      vl = sp_mon_full_len[mo];
      memcpy(val, sp_mon_full[mo], vl);
      width_pad_space = 1;
      break;
    }
    case 'p':
      val[0] = tmv.tm_hour < 12 ? 'A' : 'P'; val[1] = 'M'; vl = 2; width_pad_space = 1;
      break;
    case 'P':
      val[0] = tmv.tm_hour < 12 ? 'a' : 'p'; val[1] = 'm'; vl = 2; width_pad_space = 1;
      break;
    case 'T':
    case 'X':
      sp_time_put2(val, tmv.tm_hour);
      val[2] = ':';
      sp_time_put2(val + 3, tmv.tm_min);
      val[5] = ':';
      sp_time_put2(val + 6, tmv.tm_sec);
      vl = 8; width_pad_space = 1; nopad = 0;
      break;
    case 'R':
      sp_time_put2(val, tmv.tm_hour);
      val[2] = ':';
      sp_time_put2(val + 3, tmv.tm_min);
      vl = 5; width_pad_space = 1; nopad = 0;
      break;
    case 'r': {
      int h12 = tmv.tm_hour % 12;
      if (h12 == 0) h12 = 12;
      sp_time_put2(val, h12);
      val[2] = ':';
      sp_time_put2(val + 3, tmv.tm_min);
      val[5] = ':';
      sp_time_put2(val + 6, tmv.tm_sec);
      val[8] = ' ';
      val[9] = tmv.tm_hour < 12 ? 'A' : 'P';
      val[10] = 'M';
      vl = 11; width_pad_space = 1; downcase = 0; nopad = 0;
      break;
    }
    case 'D':
    case 'x': {
      int64_t yr = tm_year64;
      int64_t cen = yr >= 0 ? yr / 100 : (yr - 99) / 100;
      sp_time_put2(val, tmv.tm_mon + 1);
      val[2] = '/';
      sp_time_put2(val + 3, tmv.tm_mday);
      val[5] = '/';
      sp_time_put2(val + 6, (int)(yr - cen * 100));
      vl = 8; width_pad_space = 1; nopad = 0;
      break;
    }
    case 'F': {
      int yn = sp_time_year_str(val, sizeof val, tm_year64);
      if (yn > 0 && (size_t)yn + 7 <= sizeof val) {
        val[yn] = '-';
        sp_time_put2(val + yn + 1, tmv.tm_mon + 1);
        val[yn + 3] = '-';
        sp_time_put2(val + yn + 4, tmv.tm_mday);
        vl = (size_t)yn + 6;
      }
      width_pad_space = 1; nopad = 0;
      break;
    }
    case 'c': {
      unsigned wd = (unsigned)tmv.tm_wday < 7 ? (unsigned)tmv.tm_wday : 0;
      unsigned mo = (unsigned)tmv.tm_mon < 12 ? (unsigned)tmv.tm_mon : 0;
      memcpy(val, sp_wday_abbr[wd], 3);
      val[3] = ' ';
      memcpy(val + 4, sp_mon_abbr[mo], 3);
      val[7] = ' ';
      val[8] = tmv.tm_mday >= 10 ? (char)('0' + tmv.tm_mday / 10) : ' ';
      val[9] = (char)('0' + tmv.tm_mday % 10);
      val[10] = ' ';
      sp_time_put2(val + 11, tmv.tm_hour);
      val[13] = ':';
      sp_time_put2(val + 14, tmv.tm_min);
      val[16] = ':';
      sp_time_put2(val + 17, tmv.tm_sec);
      val[19] = ' ';
      int yn = sp_time_year_str(val + 20, sizeof val - 20, tm_year64);
      vl = yn > 0 && 20 + (size_t)yn < sizeof val ? 20 + (size_t)yn : 20;
      width_pad_space = 1; downcase = 0; nopad = 0;
      break;
    }
    case 'v': {
      /* "%e-%^b-%4Y": the year four wide, sign included */
      unsigned mo = (unsigned)tmv.tm_mon < 12 ? (unsigned)tmv.tm_mon : 0;
      val[0] = tmv.tm_mday >= 10 ? (char)('0' + tmv.tm_mday / 10) : ' ';
      val[1] = (char)('0' + tmv.tm_mday % 10);
      val[2] = '-';
      memcpy(val + 3, sp_mon_abbr_up[mo], 3);
      val[6] = '-';
      int64_t yr = tm_year64;
      int yn = (yr >= 0 && yr <= 9999)
        ? sp_time_year_str(val + 7, sizeof val - 7, yr)
        : sp_time_year_field(val + 7, sizeof val - 7, yr, 4);
      vl = yn > 0 && 7 + (size_t)yn < sizeof val ? 7 + (size_t)yn : 7;
      width_pad_space = 1; downcase = 0; nopad = 0;
      break;
    }
    case 's':
      vl = sp_time_i64_str(val, t.tv_sec);
      break;
    case 'L':
    case 'N': {
      /* a width on %L/%N asks for that many fractional digits, not left
         padding of the millisecond/nanosecond count (#3705) */
      int w = width > 0 ? width : (d == 'L' ? 3 : 9);
      uint32_t ns = (uint32_t)t.tv_nsec;
      char nb[9];
      for (int i = 8; i >= 0; i--) { nb[i] = (char)('0' + ns % 10); ns /= 10; }
      if (w <= 9) {
        memcpy(val, nb, (size_t)w);
        vl = (size_t)w;
      } else {
        int lim = w < 120 ? w : 120;
        memcpy(val, nb, 9);
        sp_time_rem_digits(t, val + 9, lim - 9);
        vl = (size_t)lim;
      }
      width = -1;  /* width consumed by the subsecond precision */
      nopad = padsp = 0;
      break;
    }
    case 'z': {
      /* bare %z computed from the receiver's own offset, never C strftime's
         tm_gmtoff -- that field is filled from the tm's construction path and
         varies by platform, and a fixed-offset time (is_utc == 2) has no tm
         representation at all (#2635) */
      int64_t off = (int64_t)tm_off;
      int64_t a = off < 0 ? -off : off;
      int64_t oh = a / 3600;
      int om = (int)((a / 60) % 60), os = (int)(a % 60);
      /* `-` writes a UTC time's zero offset as -0000, RFC 2822's "no
         information" zone, as CRuby does */
      val[0] = off < 0 || (nopad && t.is_utc == 1) ? '-' : '+';
      size_t pos = 1 + sp_time_put_off_hour(val + 1, oh);
      if (colon == 0) {
        sp_time_put2(val + pos, om);
        pos += 2;
      } else if (colon == 1) {
        val[pos++] = ':';
        sp_time_put2(val + pos, om);
        pos += 2;
      } else if (colon == 2) {
        val[pos++] = ':';
        sp_time_put2(val + pos, om);
        pos += 2;
        val[pos++] = ':';
        sp_time_put2(val + pos, os);
        pos += 2;
      } else {
        /* %:::z collapses to the minimal precision that loses nothing */
        if (os) {
          val[pos++] = ':'; sp_time_put2(val + pos, om); pos += 2;
          val[pos++] = ':'; sp_time_put2(val + pos, os); pos += 2;
        } else if (om) {
          val[pos++] = ':'; sp_time_put2(val + pos, om); pos += 2;
        }
      }
      vl = pos;
      /* the width counts the whole field and never drops below its own
         size; `_` writes the hour unpadded and pads with spaces before the
         sign, anything else pads with zeros after it */
      if (width < (int)vl) width = (int)vl;
      padsp = padc == ' ';
      nopad = 0;
      if (padsp && val[1] == '0') { memmove(val + 1, val + 2, vl - 2); vl--; }
      break;
    }
    case 'Z':
      width_pad_space = 1;
      /* CRuby names a UTC time "UTC", not the C locale's "GMT"; a fixed-offset
         time has no zone NAME at all, so %Z is empty there (Time#zone is nil). */
      if (t.is_utc) {
        if (t.is_utc == 1) { memcpy(val, "UTC", 3); vl = 3; }
        else if (t.lzn && strlen(t.lzn) < sizeof val) { vl = strlen(t.lzn); memcpy(val, t.lzn, vl); }
        else vl = 0;
      } else if (sp_time_lfixed(t)) {
        const char *z = t.lzn ? t.lzn : "";
        size_t zl = strlen(z);
        if (zl < sizeof val) { memcpy(val, z, zl); vl = zl; }
        else {
          size_t avail = oi < sizeof(out) - 2 ? (sizeof(out) - 2) - oi : 0;
          size_t copy = zl < avail ? zl : avail;
          if (copy) { memcpy(out + oi, z, copy); oi += copy; }
          continue;
        }
      } else {
        vl = strftime(val, sizeof val, "%Z", &tmv);
      }
      /* (no zone name is no field at all: a width pads nothing, as CRuby) */
      if (!vl) width = -1;
      break;
    case 'C': {
      int64_t yr = tm_year64;
      int64_t cen = yr >= 0 ? yr / 100 : (yr - 99) / 100;
      if (cen >= 0 && cen <= 99) { sp_time_put2(val, (int)cen); vl = 2; }
      else vl = sp_time_i64_str(val, cen);
      is_zero_pad_num = (cen >= 0);
      break;
    }
    case 'y': {
      int64_t yr = tm_year64;
      int64_t cen = yr >= 0 ? yr / 100 : (yr - 99) / 100;
      sp_time_put2(val, (int)(yr - cen * 100));
      vl = 2;
      is_zero_pad_num = 1;
      break;
    }
    case 'Y':
    case 'G': {
      int64_t yr = tm_year64;
      if (d == 'G') {
        /* the ISO 8601 week-based year: C computes it, Ruby formats it */
        char gb[32];
        if (strftime(gb, sizeof gb, "%G", &tmv)) yr = (int64_t)strtoll(gb, NULL, 10) + year_shift;
      }
      /* the bare directive pads to four digits; a width, `_` or `-` takes
         the signed number and the padding below sizes it (the sign counts
         toward the width, and zeros go after it) */
      if (width > 0 || padsp || nopad) {
        vl = sp_time_i64_str(val, yr);
        if (width <= 0 && padsp) width = 4 + (yr < 0);
      } else {
        int yn = sp_time_year_str(val, sizeof val, yr);
        vl = yn > 0 && (size_t)yn < sizeof val ? (size_t)yn : 0;
      }
      break;
    }
    case 'g': {
      /* the ISO week-based year's last two digits, rounded as %y is */
      char gb[32];
      int64_t gy = strftime(gb, sizeof gb, "%G", &tmv)
        ? (int64_t)strtoll(gb, NULL, 10) + year_shift
        : tm_year64;
      int64_t gc = gy >= 0 ? gy / 100 : (gy - 99) / 100;
      sp_time_put2(val, (int)(gy - gc * 100));
      vl = 2;
      is_zero_pad_num = 1;
      break;
    }
    case 'd':
      sp_time_put2(val, tmv.tm_mday); vl = 2; is_zero_pad_num = 1;
      break;
    case 'm':
      sp_time_put2(val, tmv.tm_mon + 1); vl = 2; is_zero_pad_num = 1;
      break;
    case 'H':
      sp_time_put2(val, tmv.tm_hour); vl = 2; is_zero_pad_num = 1;
      break;
    case 'M':
      sp_time_put2(val, tmv.tm_min); vl = 2; is_zero_pad_num = 1;
      break;
    case 'S':
      sp_time_put2(val, tmv.tm_sec); vl = 2; is_zero_pad_num = 1;
      break;
    case 'I': {
      int h12 = tmv.tm_hour % 12;
      if (h12 == 0) h12 = 12;
      sp_time_put2(val, h12); vl = 2; is_zero_pad_num = 1;
      break;
    }
    case 'e':
      val[0] = tmv.tm_mday >= 10 ? (char)('0' + tmv.tm_mday / 10) : ' ';
      val[1] = (char)('0' + tmv.tm_mday % 10);
      vl = 2; is_space_pad_num = 1; width_pad_space = 1;
      break;
    case 'k':
      val[0] = tmv.tm_hour >= 10 ? (char)('0' + tmv.tm_hour / 10) : ' ';
      val[1] = (char)('0' + tmv.tm_hour % 10);
      vl = 2; is_space_pad_num = 1; width_pad_space = 1;
      break;
    case 'l': {
      int h12 = tmv.tm_hour % 12;
      if (h12 == 0) h12 = 12;
      val[0] = h12 >= 10 ? (char)('0' + h12 / 10) : ' ';
      val[1] = (char)('0' + h12 % 10);
      vl = 2; is_space_pad_num = 1; width_pad_space = 1;
      break;
    }
    case 'j': {
      int yday1 = tmv.tm_yday + 1;
      val[0] = (char)('0' + (yday1 / 100) % 10);
      val[1] = (char)('0' + (yday1 / 10) % 10);
      val[2] = (char)('0' + yday1 % 10);
      vl = 3; is_zero_pad_num = 1;
      break;
    }
    case 'u':
      val[0] = (char)('0' + (tmv.tm_wday ? tmv.tm_wday : 7)); vl = 1;
      break;
    case 'w':
      val[0] = (char)('0' + tmv.tm_wday); vl = 1;
      break;
    case 'U':
    case 'W':
    case 'V': {
      char f2[3] = { '%', d, 0 };
      vl = strftime(val, sizeof val, f2, &tmv);
      is_zero_pad_num = 1;
      break;
    }
    default: {
      /* not a Ruby Time#strftime directive (e.g. `%+`): emit the token
         verbatim -- CRuby does, and a platform's C strftime must not interpret
         it (macOS treats `%+` as date(1), glibc leaves it literal). */
      size_t tl = (size_t)(p - tok) + 1;
      if (tl < sizeof val) { memcpy(val, tok, tl); vl = tl; }
      width = -1; upcase = downcase = 0;
      break;
    }
    }
    /* `%#` changes the field's case as a WHOLE: all-uppercase becomes
       lowercase, anything else becomes uppercase. Runs before `^` so
       `%^#p` -> "pm" and `%^#a` -> "FRI", matching CRuby. */
    if (downcase) {
      int has_lower = 0;
      for (size_t k = 0; k < vl; k++)
        if (val[k] >= 'a' && val[k] <= 'z') { has_lower = 1; break; }
      if (has_lower) {
        for (size_t k = 0; k < vl; k++)
          if (val[k] >= 'a' && val[k] <= 'z') val[k] = (char)(val[k] - 'a' + 'A');
      } else {
        for (size_t k = 0; k < vl; k++)
          if (val[k] >= 'A' && val[k] <= 'Z') val[k] = (char)(val[k] - 'A' + 'a');
      }
    } else if (upcase) {
      for (size_t k = 0; k < vl; k++)
        if (val[k] >= 'a' && val[k] <= 'z') val[k] = (char)(val[k] - 'a' + 'A');
    }
    /* the space-padded fields (%e / %k / %l) take `-` (strip) and `0` (zero
       pad) the same way the zero-padded ones take `-` and `_` (#3705) */
    if (is_space_pad_num && (nopad || pad0) && vl > 0 && val[0] == ' ') {
      size_t sp0 = 0;
      while (sp0 + 1 < vl && val[sp0] == ' ') sp0++;
      if (nopad) { memmove(val, val + sp0, vl - sp0); vl -= sp0; }
      else { for (size_t k = 0; k < sp0; k++) val[k] = '0'; }
    }
    /* the `-` (no-pad) and `_` (space-pad) modifiers rework the default zero
       padding on numeric fields (#3090) */
    if (is_zero_pad_num && (nopad || padsp) && vl > 0) {
      size_t z = 0;
      while (z + 1 < vl && val[z] == '0') z++;  /* keep the last digit */
      if (z > 0) {
        if (nopad) { memmove(val, val + z, vl - z); vl -= z; }
        else { for (size_t k = 0; k < z; k++) val[k] = ' '; }
      }
    }
    size_t v0 = 0;
    if (width > 0 && !nopad && vl < (size_t)width) {
      /* CRuby pads a width with zeros for numbers and with spaces for text,
         composites, blank-padded numbers (%e %k %l), and %n %t %%; a `0` or
         `_` flag overrides the character either way. */
      char pc = padsp ? ' ' : pad0 ? '0' : (width_pad_space ? ' ' : '0');
      /* zeros go after a sign, as CRuby pads "%10s" of -5 to "-000000005"
         and "%10z" to "+000000000"; spaces go before it */
      if (pc == '0' && vl > 0 && (val[0] == '-' || val[0] == '+') && oi < sizeof(out) - 2) {
        out[oi++] = val[0];
        v0 = 1;
      }
      size_t pad_n = (size_t)width - vl;
      size_t avail = oi < sizeof(out) - 2 ? (sizeof(out) - 2) - oi : 0;
      if (pad_n > avail) pad_n = avail;
      if (pad_n) { memset(out + oi, pc, pad_n); oi += pad_n; }
    }
    size_t rem_len = vl - v0;
    size_t avail = oi < sizeof(out) - 2 ? (sizeof(out) - 2) - oi : 0;
    if (rem_len > avail) rem_len = avail;
    if (rem_len) { memcpy(out + oi, val + v0, rem_len); oi += rem_len; }
  }
  char *r = sp_str_alloc(oi);
  if (oi) memcpy(r, out, oi);
  return r;
}

/* RFC 3339 zone suffix: "Z" for a UTC time, "+HH:MM" otherwise. `off` is
   the receiver's own offset as sp_timev_vtm resolved it, so the fixed-offset
   kind carries its utc_off here instead of being mistaken for UTC. Returns
   the number of bytes appended (0 if they would not fit). */
static size_t sp_time_iso_zone(char *buf, size_t n, size_t cap, sp_Time t, int32_t off) {
  if (t.is_utc == 1) {
    if (n + 1 >= cap) return 0;
    buf[n] = 'Z'; buf[n + 1] = 0;
    return 1;
  }
  if (n + 6 >= cap) return 0;
  char sign = off >= 0 ? '+' : '-';
  long a = off < 0 ? -(long)off : (long)off;
  int oh = (int)(a / 3600), om = (int)((a / 60) % 60);
  buf[n++] = sign;
  buf[n++] = (char)('0' + (oh / 10));
  buf[n++] = (char)('0' + (oh % 10));
  buf[n++] = ':';
  buf[n++] = (char)('0' + (om / 10));
  buf[n++] = (char)('0' + (om % 10));
  buf[n] = 0;
  return 6;
}

/* Write "<Wday>, DD <Mon> <Year> HH:MM:SS " (RFC 1123 / RFC 2822 prefix)
   into buf, returning length written (0 on overflow). */
static size_t sp_time_rfc_prefix(char *buf, size_t cap, const struct tm *b, int64_t y) {
  if (cap < 32) return 0;
  unsigned wd = (unsigned)b->tm_wday < 7 ? (unsigned)b->tm_wday : 0;
  unsigned mo = (unsigned)b->tm_mon < 12 ? (unsigned)b->tm_mon : 0;
  char *p = buf;
  memcpy(p, sp_wday_abbr[wd], 3); p += 3;
  *p++ = ',';
  *p++ = ' ';
  sp_time_put2(p, b->tm_mday); p += 2;
  *p++ = ' ';
  memcpy(p, sp_mon_abbr[mo], 3); p += 3;
  *p++ = ' ';
  int yn = sp_time_year_str(p, cap - (size_t)(p - buf), y);
  if (yn <= 0 || (size_t)(p - buf) + (size_t)yn + 11 > cap) return 0;
  p += yn;
  *p++ = ' ';
  sp_time_put2(p, b->tm_hour); p += 2;
  *p++ = ':';
  sp_time_put2(p, b->tm_min); p += 2;
  *p++ = ':';
  sp_time_put2(p, b->tm_sec); p += 2;
  *p++ = ' ';
  return (size_t)(p - buf);
}

/* Time#httpdate (RFC 1123, always GMT) and Time#rfc2822, whose UTC time
   is written -0000 as CRuby's time.rb does. */
const char *sp_timev_httpdate(sp_Time t) {
  char buf[64];
  struct tm b;
  int64_t by = sp_timev_vtm_y(sp_timev_utc(t), &b, NULL, NULL);
  size_t n = sp_time_rfc_prefix(buf, sizeof(buf), &b, by);
  if (n == 0 || n + 4 > sizeof(buf)) return sp_str_empty;
  memcpy(buf + n, "GMT", 4);
  n += 3;
  const char *r = sp_str_from_bytes(buf, n);
  sp_str_mark_ascii7(r);
  return r;
}
const char *sp_timev_rfc2822(sp_Time t) {
  char buf[64];
  struct tm b;
  int32_t off;
  int64_t by = sp_timev_vtm_y(t, &b, &off, NULL);
  size_t n = sp_time_rfc_prefix(buf, sizeof(buf), &b, by);
  if (n == 0) return sp_str_empty;
  if (t.is_utc == 1) {
    if (n + 6 > sizeof(buf)) return sp_str_empty;
    memcpy(buf + n, "-0000", 6);
    n += 5;
  } else {
    int64_t a = off < 0 ? -(int64_t)off : (int64_t)off;
    int64_t oh = a / 3600;
    int om = (int)((a / 60) % 60);
    char obuf[16];
    obuf[0] = off < 0 ? '-' : '+';
    size_t olen = 1 + sp_time_put_off_hour(obuf + 1, oh);
    sp_time_put2(obuf + olen, om);
    olen += 2;
    if (n + olen + 1 > sizeof(buf)) return sp_str_empty;
    memcpy(buf + n, obuf, olen);
    n += olen;
    buf[n] = 0;
  }
  const char *r = sp_str_from_bytes(buf, n);
  sp_str_mark_ascii7(r);
  return r;
}

/* RFC 3339 / iso8601. sp_timev_vtm resolves the civil fields and the offset
   for all three zone kinds; the suffix is formatted here because MSVCRT's
   %z renders the timezone name rather than ±HHMM. */
const char *sp_timev_iso8601(sp_Time t) {
  char buf[64];
  size_t cap = sizeof(buf);
  struct tm b;
  int32_t off;
  int64_t by = sp_timev_vtm_y(t, &b, &off, NULL);
  size_t n = sp_time_civil_fmt(buf, cap, &b, by, 'T');
  if (n == 0) return sp_str_empty;
  n += sp_time_iso_zone(buf, n, cap, t, off);
  return sp_str_from_bytes(buf, n);
}

/* iso8601 / xmlschema with a fraction-digits argument: like sp_timev_iso8601
   but inserting `digits` truncated fractional-second places (#3094, #3095). */
const char *sp_timev_iso8601_frac(sp_Time t, int64_t digits) {
  if (digits <= 0) return sp_timev_iso8601(t);
  if (digits > 50) digits = 50;
  char buf[128];
  size_t cap = sizeof(buf);
  struct tm b;
  int32_t off;
  int64_t by = sp_timev_vtm_y(t, &b, &off, NULL);
  size_t n = sp_time_civil_fmt(buf, cap, &b, by, 'T');
  if (n == 0) return sp_str_empty;
  if (n + 1 + (size_t)digits < cap) {
    buf[n++] = '.';
    uint32_t ns = (uint32_t)t.tv_nsec;
    char fb[9];
    for (int i = 8; i >= 0; i--) { fb[i] = (char)('0' + ns % 10); ns /= 10; }
    int64_t copy = digits < 9 ? digits : 9;
    memcpy(buf + n, fb, (size_t)copy);
    n += (size_t)copy;
    if (digits > 9) {
      sp_time_rem_digits(t, buf + n, (int)(digits - 9));
      n += (size_t)(digits - 9);
    }
    buf[n] = 0;
  }
  n += sp_time_iso_zone(buf, n, cap, t, off);
  return sp_str_from_bytes(buf, n);
}

const char *sp_timev_zone(sp_Time t) {
  /* a fixed-offset Time has no zone NAME, and CRuby answers nil for it rather
     than the empty string the broken-down form leaves behind (#3701) */
  if (t.is_utc == 2) return t.lzn ? sp_str_dup_external(t.lzn) : NULL;
  if (t.is_utc) return sp_str_from_bytes("UTC", 3);
  if (sp_time_lfixed(t)) return sp_str_dup_external(t.lzn ? t.lzn : "");
  char buf[SP_TIME_ZBUF];
  struct tm b;
  sp_timev_vtm(t, &b, NULL, buf);
  return sp_str_dup_external(buf);
}

/* Scalar Time inspect. CRuby form: local "YYYY-MM-DD HH:MM:SS +0900",
   UTC "YYYY-MM-DD HH:MM:SS UTC". The poly-box path keeps its own
   sp_Time_inspect; this value-taking variant is for the scalar
   p/puts/to_s codegen path. */
static const char *sp_time_fmt(sp_Time t, int frac) {
  char buf[128];
  size_t cap = sizeof(buf);
  struct tm b;
  int32_t off;
  int64_t by = sp_timev_vtm_y(t, &b, &off, NULL);
  /* Format civil fields directly: Time.utc(1,1,1).to_s is "0001-01-01 ..."
     in CRuby, whereas C's %Y omits leading zeros. */
  size_t n = sp_time_civil_fmt(buf, cap, &b, by, ' ');
  if (n == 0) {
    int fn = snprintf(buf, cap, "Time(%lld)", (long long)t.tv_sec);
    if (fn < 0) return sp_str_empty;
    size_t len = (size_t)fn < cap ? (size_t)fn : cap - 1;
    return sp_str_from_bytes(buf, len);
  }
  if (frac && t.rd) {
    /* a fraction no count of nanoseconds is: the subsec Rational, as CRuby
       writes it */
    int64_t sn, sd;
    if (sp_timev_subsec_parts(t, &sn, &sd)) {
      int fn = snprintf(buf + n, cap - n, " %lld/%lld", (long long)sn, (long long)sd);
      if (fn > 0 && (size_t)fn < cap - n) n += (size_t)fn;
    }
  }
  else if (frac && t.tv_nsec != 0 && n + 11 < cap) {
    /* fractional seconds, trailing zeros trimmed (".123456", ".5") */
    uint32_t ns = (uint32_t)t.tv_nsec;
    buf[n++] = '.';
    for (int i = 8; i >= 0; i--) { buf[n + (size_t)i] = (char)('0' + ns % 10); ns /= 10; }
    n += 9;
    while (buf[n - 1] == '0') n--;
    buf[n] = 0;
  }
  if (n + 10 < cap) {
    if (t.is_utc == 1) {
      buf[n++]=' '; buf[n++]='U'; buf[n++]='T'; buf[n++]='C'; buf[n]=0;
    }
    else {
      char sign = off >= 0 ? '+' : '-';
      long a = off < 0 ? -(long)off : (long)off;
      int oh = (int)(a / 3600);
      int om = (int)((a / 60) % 60);
      int os = (int)(a % 60);
      buf[n++]=' '; buf[n++]=sign;
      sp_time_put2(buf + n, oh); n += 2;
      sp_time_put2(buf + n, om); n += 2;
      if (os && frac) { /* CRuby's inspect renders a sub-minute offset as +HHMMSS; to_s is %z, +HHMM */
        sp_time_put2(buf + n, os); n += 2;
      }
      buf[n]=0;
    }
  }
  return sp_str_from_bytes(buf, n);
}

/* Time#inspect renders fractional seconds; Time#to_s does not. */
const char *sp_timev_inspect_v(sp_Time t) { return sp_time_fmt(t, 1); }
const char *sp_timev_to_s_v(sp_Time t)    { return sp_time_fmt(t, 0); }

/* ---- comparison + shifts (moved from spinel_rt.h; cold) ---- */
int sp_timev_cmp(sp_Time a, sp_Time b) {
  if (a.tv_sec < b.tv_sec) return -1;
  if (a.tv_sec > b.tv_sec) return 1;
  if (a.tv_nsec < b.tv_nsec) return -1;
  if (a.tv_nsec > b.tv_nsec) return 1;
#if SP_HAVE_INT128
  if (a.rd | b.rd) return sp_time_rem_cmp(a, b);
#endif
  return 0;
}
sp_Time sp_timev_add_f(sp_Time t, double secs) {
  return sp_timev_add(t, secs);
}
/* t + num/den seconds, t - num/den with neg: the whole seconds and the
   nanoseconds the fraction falls on, exactly, as CRuby keeps a Rational's
   offset (through a Float, Rational(123456789, 10**9) fell a nanosecond
   short). A denominator whose remainder times 10**9 would overflow takes
   the Float. */
sp_Time sp_timev_add_rat(sp_Time t, int64_t num, int64_t den, int neg) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  if (den <= 0 || num == INT64_MIN
#if !SP_HAVE_INT128
      || den > INT64_MAX / 1000000000
#endif
      )
    return sp_timev_add_f(t, (neg ? -1.0 : 1.0) * (double)num / (double)den);
  if (neg) num = -num;
  int64_t q = num / den, r = num % den;
  if (r < 0) { q -= 1; r += den; }
  sp_Time x = sp_timev_add_i(t, q);
#if SP_HAVE_INT128
  sp_tu128 scaled = (sp_tu128)r * 1000000000;
  int64_t ns = (int64_t)(scaled / (sp_tu128)den);
#else
  int64_t ns = r * 1000000000 / den;
#endif
  int64_t tot = (int64_t)x.tv_nsec + ns;
  if (tot >= 1000000000) { x = sp_timev_add_i(x, 1); tot -= 1000000000; }
  x.tv_nsec = (int32_t)tot;
#if SP_HAVE_INT128
  /* what the nanosecond leaves of the fraction, kept exactly */
  if (!sp_time_rem_add(&x, scaled % (sp_tu128)den, (sp_tu128)den)) sp_raise_cls("RangeError", "time out of range");
#endif
  return x;
}
/* Value hash: equal (tv_sec, tv_nsec) pairs must hash equal regardless of
   zone kind, mirroring Time#== which compares the instant only. */
int64_t sp_timev_hash(sp_Time t) {
  uint64_t h = (uint64_t)t.tv_sec * 1000000007ULL + (uint64_t)(uint32_t)t.tv_nsec;
  if (t.rd) h = (h ^ (uint64_t)t.rn) * 1000003ULL + (uint64_t)t.rd;
  h ^= h >> 33;
  return (int64_t)(h & 0x3fffffffffffffffULL);
}
sp_Time sp_timev_add_i(sp_Time t, int64_t secs) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  if (secs > 0 ? t.tv_sec > INT64_MAX - secs : t.tv_sec < INT64_MIN - secs)
    sp_raise_cls("RangeError", "time out of range");
  sp_Time r = t;
  r.tv_sec = t.tv_sec + secs;
  return r;
}
sp_Time sp_timev_sub_i(sp_Time t, int64_t secs) {
  t.lfix = 0;   /* (another Time: its zone is resolved again, sp_time.h) */
  if (secs > 0 ? t.tv_sec < INT64_MIN + secs : t.tv_sec > INT64_MAX + secs)
    sp_raise_cls("RangeError", "time out of range");
  sp_Time r = t;
  r.tv_sec = t.tv_sec - secs;
  return r;
}
double sp_timev_sub_t(sp_Time a, sp_Time b) {
#if SP_HAVE_INT128
  if (a.rd | b.rd) return sp_time_diff_to_f(a, &b);
#endif
  return sp_time_ns_to_f(a.tv_sec - b.tv_sec, (int64_t)a.tv_nsec - b.tv_nsec);
}

const char *sp_str_inspect(const char *s);
const char *sp_sym_inspect_name(const char *name);
/* The fixed-format parsers' argument as their ArgumentError shows it: the
   Symbol a call passed (sp_time_s_parse_sym), else the String inspected.
   Read once, and only for the name it was set with: a raise of another
   kind inside the parse leaves it set, and a later String's error must
   not show that Symbol (CodeRabbit on #10010). */
static SP_TLS const char *tp_sym_arg;
static const char *tp_inspect_arg(const char *s) {
  const char *sym = tp_sym_arg;
  tp_sym_arg = NULL;
  return sym && sym == s ? sp_sym_inspect_name(sym) : sp_str_inspect(s);
}

/* ---- require "time": Time.httpdate / rfc2822 / xmlschema (iso8601) ----
   The strict class-method parsers, each the format its RFC fixes, read the
   way time.rb's regexps read them: a Time on a match, CRuby's ArgumentError
   otherwise. (Time.parse and Time.strptime, which guess at free-form text,
   are not these.) */
static int tp_ws(char ch) {
  return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\v' || ch == '\f' || ch == '\r';
}
static const char *tp_skip_ws(const char *p) { while (tp_ws(*p)) p++; return p; }
static int tp_lower(char ch) { return (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch; }
/* is z (zl bytes) the word w, in any ASCII case? */
static int tp_ieq(const char *z, size_t zl, const char *w) {
  size_t l = strlen(w), k = 0;
  if (l != zl) return 0;
  while (k < l && tp_lower(z[k]) == tp_lower(w[k])) k++;
  return k == l;
}
/* the word of `words` (ASCII, any case) at p; its index, *end past it, or -1 */
static int tp_word(const char *p, const char *const *words, int n, const char **end) {
  for (int i = 0; i < n; i++) {
    size_t l = strlen(words[i]), k = 0;
    while (k < l && p[k] && tp_lower(p[k]) == tp_lower(words[i][k])) k++;
    if (k == l) { *end = p + l; return i; }
  }
  return -1;
}
/* min..max decimal digits at p: their value, *end past them, or -1. Leading
   zeros do not count toward the 18 significant digits an int64 holds, so a
   zero-padded year keeps its value (a longer one, tp_year_fits refuses). */
static int64_t tp_digits(const char *p, int min, int max, const char **end) {
  int n = 0, sig = 0; int64_t v = 0;
  while (n < max && p[n] >= '0' && p[n] <= '9') {
    if (sig < 18 && (sig > 0 || p[n] != '0')) { v = v * 10 + (p[n] - '0'); sig++; }
    n++;
  }
  if (n < min) return -1;
  *end = p + n;
  return v;
}
static const char *const tp_wday[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
static const char *const tp_wday_long[7] = { "Monday", "Tuesday", "Wednesday", "Thursday",
                                             "Friday", "Saturday", "Sunday" };
static const char *const tp_mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
/* A year of more digits than an int64 holds: CRuby's Time takes it, sp_Time
   cannot, so say so rather than answer some other year. */
static void tp_year_fits(const char *ys, const char *ye) {
  if (*ys == '-') ys++;
  while (ys < ye - 1 && *ys == '0') ys++;
  if (ye - ys > 18) sp_raise_cls("ArgumentError", "year too big to represent");
}
/* hh:mm:ss at p, two digits each */
static int tp_hms(const char *p, int64_t *h, int64_t *mi, int64_t *s, const char **end) {
  const char *q;
  if ((*h = tp_digits(p, 2, 2, &q)) < 0 || *q != ':') return 0;
  if ((*mi = tp_digits(q + 1, 2, 2, &q)) < 0 || *q != ':') return 0;
  if ((*s = tp_digits(q + 1, 2, 2, &q)) < 0) return 0;
  *end = q;
  return 1;
}

/* time.rb's zone_offset: a zone name or letter, or [+-]HH[[:]MM]. *ok says
   whether the zone was one. */
static int64_t tp_zone_offset(const char *z, size_t zl, int *ok) {
  static const struct { const char *n; int h; } names[] = {
    {"UTC", 0}, {"Z", 0}, {"UT", 0}, {"GMT", 0},
    {"EST", -5}, {"EDT", -4}, {"CST", -6}, {"CDT", -5},
    {"MST", -7}, {"MDT", -6}, {"PST", -8}, {"PDT", -7} };
  *ok = 1;
  if (zl >= 3 && (z[0] == '+' || z[0] == '-')) {
    const char *q;
    int64_t h = tp_digits(z + 1, 2, 2, &q), m = 0;
    if (h >= 0) {
      if (*q == ':') q++;
      if (q < z + zl) m = tp_digits(q, 2, 2, &q);
      if (m >= 0 && q == z + zl) return (z[0] == '-' ? -1 : 1) * (h * 3600 + m * 60);
    }
  }
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (tp_ieq(z, zl, names[i].n)) return (int64_t)names[i].h * 3600;
  if (zl == 1) {   /* military letters: A..I +1..+9, K..M +10..+12, N..Y -1..-12 */
    int ch = tp_lower(z[0]) - 'a' + 'A';
    if (ch >= 'A' && ch <= 'I') return (int64_t)(ch - 'A' + 1) * 3600;
    if (ch >= 'K' && ch <= 'M') return (int64_t)(ch - 'K' + 10) * 3600;
    if (ch >= 'N' && ch <= 'Y') return (int64_t)-(ch - 'N' + 1) * 3600;
  }
  *ok = 0;
  return 0;
}
/* time.rb's zone_utc?: the spellings that mean "UTC, local offset unknown" */
static int tp_zone_utc(const char *z, size_t zl) {
  static const char *const u[] = { "-00:00", "-0000", "-00", "UTC", "Z", "UT" };
  for (size_t i = 0; i < sizeof u / sizeof u[0]; i++)
    if (tp_ieq(z, zl, u[i])) return 1;
  return 0;
}
static int64_t tp_month_days(int64_t y, int64_t mo) {
  static const int md[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (mo < 1 || mo > 12) return 0;
  if (mo == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
  return md[mo - 1];
}
/* time.rb's apply_offset: the civil fields moved by -off, carrying a day
   past the month's end to the 1st of the next month (and a day before the
   1st to the last of the previous one), not on by the overflow */
static void tp_apply_offset(int64_t *y, int64_t *mo, int64_t *d, int64_t *h, int64_t *mi,
                            int64_t *s, int64_t off) {
  if (off == 0) return;
  int neg = off < 0;
  int64_t a = neg ? -off : off, o;
  int64_t *f[3] = { s, mi, h };
  int64_t base[3] = { 60, 60, 24 };
  for (int i = 0; i < 3; i++) {
    o = a % base[i]; a /= base[i];
    if (o == 0) continue;
    int64_t v = *f[i] + (neg ? o : -o);
    int64_t q = v >= 0 ? v / base[i] : -((-v + base[i] - 1) / base[i]);
    *f[i] = v - q * base[i];
    a += neg ? q : -q;
  }
  if (a == 0) return;
  if (neg) {
    *d += a;
    int64_t days = tp_month_days(*y, *mo);
    if (days && days < *d) {
      if (++*mo > 12) { *mo = 1; ++*y; }
      *d = 1;
    }
  }
  else {
    *d -= a;
    if (*d < 1) {
      if (--*mo < 1) { --*y; *mo = 12; }
      *d = tp_month_days(*y, *mo);
    }
  }
}
/* the civil time read in zone z, as time.rb's apply_offset + utc +
   force_zone! leave it: UTC for a UTC spelling, else the host's own zone
   when it has that offset at that instant (a real zone beats an artificial
   one), else that fixed offset */
static sp_Time tp_in_zone(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s,
                          int64_t nsec, const char *z, size_t zl) {
  int ok;
  int64_t off = tp_zone_offset(z, zl, &ok);
  tp_apply_offset(&y, &mo, &d, &h, &mi, &s, off);
  sp_Time t = sp_timev_add_nsec(sp_timev_new_utc(y, mo, d, h, mi, s), nsec);
  if (tp_zone_utc(z, zl)) return t;
  sp_Time l = sp_timev_localtime(t);
  if (sp_timev_utc_offset(l) == off) return l;
  return sp_timev_getlocal_off(t, off);
}

sp_Time sp_timev_s_rfc2822(const char *date) {SP_GC_ROOT_STR(date);
  const char *sp_sprintf(const char *fmt, ...);  /* generated TU */
  if (!date) sp_raise_cls("ArgumentError", "not RFC 2822 compliant date: nil");
  const char *p = tp_skip_ws(date), *q;
  /* an optional "Day," */
  if (tp_word(p, tp_wday, 7, &q) >= 0) {
    q = tp_skip_ws(q);
    if (*q == ',') p = tp_skip_ws(q + 1);
  }
  int64_t day, mon, year, h, mi, s = 0;
  const char *ys, *z;
  if ((day = tp_digits(p, 1, 2, &q)) < 0 || !tp_ws(*q)) goto bad;
  p = tp_skip_ws(q);
  if ((mon = tp_word(p, tp_mon, 12, &q)) < 0 || !tp_ws(*q)) goto bad;
  p = tp_skip_ws(q);
  ys = p;
  if ((year = tp_digits(p, 2, 1 << 30, &q)) < 0 || !tp_ws(*q)) goto bad;
  tp_year_fits(ys, q);
  if (q - ys <= 3) year += year < 50 ? 2000 : 1900;
  p = tp_skip_ws(q);
  if ((h = tp_digits(p, 2, 2, &q)) < 0) goto bad;
  p = tp_skip_ws(q);
  if (*p != ':') goto bad;
  if ((mi = tp_digits(tp_skip_ws(p + 1), 2, 2, &q)) < 0) goto bad;
  p = q;
  { const char *r = tp_skip_ws(p);
    if (*r == ':') {
      const char *r2;
      int64_t sv = tp_digits(tp_skip_ws(r + 1), 2, 2, &r2);
      if (sv >= 0) { s = sv; p = r2; }
    } }
  if (!tp_ws(*p)) goto bad;
  z = tp_skip_ws(p);
  /* [+-]\d{4} | UT | GMT | EST ... PDT | [A-IK-Z], the longest first, and
     nothing has to follow it */
  { size_t zl = 0;
    if ((z[0] == '+' || z[0] == '-') && tp_digits(z + 1, 4, 4, &q) >= 0) zl = 5;
    else {
      static const char *const zn[] = { "GMT", "EST", "EDT", "CST", "CDT", "MST", "MDT",
                                        "PST", "PDT", "UT" };
      int zi = tp_word(z, zn, 10, &q);
      if (zi >= 0) zl = (size_t)(q - z);
      else if (z[0] && z[0] != 'j' && z[0] != 'J' &&
               ((z[0] >= 'a' && z[0] <= 'z') || (z[0] >= 'A' && z[0] <= 'Z'))) zl = 1;
    }
    if (zl == 0) goto bad;
    return tp_in_zone(year, mon + 1, day, h, mi, s, 0, z, zl);
  }
bad:
  sp_raise_cls("ArgumentError", sp_sprintf("not RFC 2822 compliant date: %s", tp_inspect_arg(date)));
  return (sp_Time){0, 0, 1};
}

sp_Time sp_timev_s_httpdate(const char *date) {SP_GC_ROOT_STR(date);
  const char *sp_sprintf(const char *fmt, ...);  /* generated TU */
  if (!date) sp_raise_cls("NoMethodError", "undefined method 'match?' for nil");
  const char *p = tp_skip_ws(date), *q, *end = date + sp_str_byte_len(date);
  int64_t day, mon, year, h, mi, s;
  /* RFC 1123: "Sun, 06 Nov 1994 08:49:37 GMT" */
  if (tp_word(p, tp_wday, 7, &q) >= 0 && q[0] == ',' && q[1] == ' ' &&
      (day = tp_digits(q + 2, 2, 2, &q)) >= 0 && *q == ' ' &&
      (mon = tp_word(q + 1, tp_mon, 12, &q)) >= 0 && *q == ' ' &&
      (year = tp_digits(q + 1, 4, 4, &q)) >= 0 && *q == ' ' &&
      tp_hms(q + 1, &h, &mi, &s, &q) && *q == ' ' &&
      tp_word(q + 1, (const char *const[]){ "GMT" }, 1, &q) >= 0 && tp_skip_ws(q) == end)
    return sp_timev_new_utc(year, mon + 1, day, h, mi, s);
  /* RFC 850: "Sunday, 06-Nov-94 08:49:37 GMT" */
  if (tp_word(p, tp_wday_long, 7, &q) >= 0 && q[0] == ',' && q[1] == ' ' &&
      (day = tp_digits(q + 2, 2, 2, &q)) >= 0 && *q == '-' &&
      (mon = tp_word(q + 1, tp_mon, 12, &q)) >= 0 && *q == '-' &&
      (year = tp_digits(q + 1, 2, 2, &q)) >= 0 && *q == ' ' &&
      tp_hms(q + 1, &h, &mi, &s, &q) && *q == ' ' &&
      tp_word(q + 1, (const char *const[]){ "GMT" }, 1, &q) >= 0 && tp_skip_ws(q) == end)
    return sp_timev_new_utc(year + (year < 50 ? 2000 : 1900), mon + 1, day, h, mi, s);
  /* asctime: "Sun Nov  6 08:49:37 1994" */
  if (tp_word(p, tp_wday, 7, &q) >= 0 && *q == ' ' &&
      (mon = tp_word(q + 1, tp_mon, 12, &q)) >= 0 && *q == ' ') {
    q++;
    if (*q == ' ') day = tp_digits(q + 1, 1, 1, &q);
    else day = tp_digits(q, 2, 2, &q);
    if (day >= 0 && *q == ' ' && tp_hms(q + 1, &h, &mi, &s, &q) && *q == ' ' &&
        (year = tp_digits(q + 1, 4, 4, &q)) >= 0 && tp_skip_ws(q) == end)
      return sp_timev_new_utc(year, mon + 1, day, h, mi, s);
  }
  sp_raise_cls("ArgumentError", sp_sprintf("not RFC 2616 compliant date: %s", tp_inspect_arg(date)));
  return (sp_Time){0, 0, 1};
}

/* Time.xmlschema / Time.iso8601: "2026-10-11T08:49:37.25+09:00"; with no
   zone it is the host's local time */
sp_Time sp_timev_s_xmlschema(const char *str) {SP_GC_ROOT_STR(str);
  const char *sp_sprintf(const char *fmt, ...);  /* generated TU */
  if (!str) sp_raise_cls("ArgumentError", "invalid xmlschema format: nil");
  const char *p = tp_skip_ws(str), *q, *z = NULL, *end = str + sp_str_byte_len(str);
  int neg = 0;
  int64_t year, mon, day, h = 0, mi = 0, s = 0, nsec = 0;
  if (*p == '-') { neg = 1; p++; }
  if ((year = tp_digits(p, 1, 1 << 30, &q)) < 0 || *q != '-') goto bad;
  tp_year_fits(p, q);
  if (neg) year = -year;
  if ((mon = tp_digits(q + 1, 2, 2, &q)) < 0 || *q != '-') goto bad;
  if ((day = tp_digits(q + 1, 2, 2, &q)) < 0) goto bad;
  if (*q != 'T' && *q != 't') goto bad;
  if (!tp_hms(q + 1, &h, &mi, &s, &q)) goto bad;
  {
    if (*q == '.') {
      int nd = 0;
      q++;
      while (q[nd] >= '0' && q[nd] <= '9') { if (nd < 9) nsec = nsec * 10 + (q[nd] - '0'); nd++; }
      if (nd == 0) goto bad;
      for (int k = nd; k < 9; k++) nsec *= 10;
      q += nd;
    }
  }
  size_t zl = 0;
  if (*q == 'Z' || *q == 'z') { z = q; zl = 1; q++; }
  else if ((*q == '+' || *q == '-') && tp_digits(q + 1, 2, 2, &p) >= 0) {
    z = q; q = p;
    if (*q == ':' && tp_digits(q + 1, 2, 2, &p) >= 0) q = p;
    else if (tp_digits(q, 2, 2, &p) >= 0) q = p;
    zl = (size_t)(q - z);
  }
  if (tp_skip_ws(q) != end) goto bad;
  if (z) return tp_in_zone(year, mon, day, h, mi, s, nsec, z, zl);
  return sp_timev_fix(sp_timev_add_nsec(sp_timev_new(year, mon, day, h, mi, s), nsec));
bad:
  sp_raise_cls("ArgumentError", sp_sprintf("invalid xmlschema format: %s", tp_inspect_arg(str)));
  return (sp_Time){0, 0, 1};
}

/* Time.parse(str): the numeric ISO 8601 forms, as time.rb reads them through
   Date._parse: YYYY-MM-DD, optionally a T or blanks and h[h]:mm[:ss[.frac]],
   then optionally a zone after the time (Z, a name such as UTC / GMT / EST,
   or +hh, +hh:mm, +hhmm). A zone puts the instant there as force_zone! does
   (tp_in_zone); without one it is the host local time, a date alone its
   midnight. A blank string has no time information (CRuby ArgumentError).
   Date._parse also reads month names, weekdays, RFC 2822, a time without a
   date and text around a date: those are not read here, and say so with a
   NotImplementedError rather than as an invalid date. */
sp_Time sp_timev_s_parse(const char *str) {SP_GC_ROOT_STR(str);
  const char *sp_sprintf(const char *fmt, ...);  /* generated TU */
  if (!str) sp_raise_cls("TypeError", "no implicit conversion of nil into String");
  const char *p = tp_skip_ws(str), *q, *z = NULL, *end = str + sp_str_byte_len(str);
  if (p == end)
    sp_raise_cls("ArgumentError", sp_sprintf("no time information in %s", sp_str_inspect(str)));
  int64_t year, mon, day, h = 0, mi = 0, s = 0, nsec = 0;
  int timed = 0;
  const char *ys = p;
  if ((year = tp_digits(p, 4, 1 << 30, &q)) < 0 || *q != '-') goto unsupported;
  tp_year_fits(ys, q);
  if ((mon = tp_digits(q + 1, 1, 2, &q)) < 0 || *q != '-') goto unsupported;
  if ((day = tp_digits(q + 1, 1, 2, &q)) < 0) goto unsupported;
  /* the time of day, after a T or blanks */
  { const char *t = (*q == 'T' || *q == 't') ? q + 1 : tp_skip_ws(q), *r;
    int64_t hv;
    if (t > q && (hv = tp_digits(t, 1, 2, &r)) >= 0 && *r == ':' &&
        (mi = tp_digits(r + 1, 2, 2, &r)) >= 0) {
      h = hv;
      q = r;
      timed = 1;
      if (*q == ':') {
        if ((s = tp_digits(q + 1, 2, 2, &q)) < 0) goto unsupported;
        if (*q == '.') {
          int nd = 0;
          q++;
          while (q[nd] >= '0' && q[nd] <= '9') { if (nd < 9) nsec = nsec * 10 + (q[nd] - '0'); nd++; }
          for (int k = nd < 9 ? nd : 9; k < 9; k++) nsec *= 10;
          q += nd;
        }
      }
    }
    else mi = 0;
  }
  /* the zone, if any (Date._parse reads one only after a time of day), then
     nothing but blanks */
  q = tp_skip_ws(q);
  size_t zl = 0;
  if (timed && (*q == '+' || *q == '-')) {
    const char *r, *r2;
    if (tp_digits(q + 1, 2, 2, &r) >= 0) {
      if (*r == ':' && tp_digits(r + 1, 2, 2, &r2) >= 0) r = r2;
      else if (tp_digits(r, 2, 2, &r2) >= 0) r = r2;
      z = q; zl = (size_t)(r - q); q = r;
    }
  }
  else if (timed && ((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z'))) {
    size_t n = 0;
    int ok;
    while ((q[n] >= 'A' && q[n] <= 'Z') || (q[n] >= 'a' && q[n] <= 'z')) n++;
    tp_zone_offset(q, n, &ok);
    if (ok) { z = q; zl = n; q += n; }
  }
  if (tp_skip_ws(q) != end) goto unsupported;
  if (z) return tp_in_zone(year, mon, day, h, mi, s, nsec, z, zl);
  return sp_timev_fix(sp_timev_add_nsec(sp_timev_new(year, mon, day, h, mi, s), nsec));
unsupported:
  sp_raise_cls("NotImplementedError",
               sp_sprintf("Time.parse: spinel reads the ISO 8601 forms (YYYY-MM-DD, "
                          "optionally hh:mm[:ss[.frac]] and a zone), not %s", sp_str_inspect(str)));
  return (sp_Time){0, 0, 1};
}

/* A fixed-format parser handed a Symbol: time.rb matches its regexp against
   the Symbol's name, and a failure shows the Symbol itself */
sp_Time *sp_time_s_parse_sym(sp_Time *(*parse)(const char *), const char *name) {
  tp_sym_arg = name;
  sp_Time *t = parse(name);
  tp_sym_arg = NULL;
  return t;
}

sp_Time *sp_time_ref(sp_Time v) {
  sp_Time *p = (sp_Time *)sp_gc_alloc(sizeof(sp_Time), NULL, NULL);
  *p = v;
  return p;
}
sp_Time *sp_time_dup(const sp_Time *t) { return t ? sp_time_ref(*t) : NULL; }   /* nil's is nil */
/* a change of the zone in place, which a frozen Time refuses */
void sp_time_modify(const sp_Time *t) {
  if (sp_gc_is_frozen((void *)t)) sp_raise_cls("FrozenError", sp_sprintf("can't modify frozen Time: %s", sp_time_inspect_v(t)));
}
/* clone, unlike dup, keeps the receiver frozen */
sp_Time *sp_time_clone(const sp_Time *t) {
  SP_GC_ROOT(t);   /* (a temporary receiver: its header is read after the copy is allocated) */
  sp_Time *p = sp_time_dup(t);
  if (p && sp_gc_is_frozen((void *)t)) ((sp_gc_hdr *)((char *)p - sizeof(sp_gc_hdr)))->frozen = 1;
  return p;
}
sp_Time *sp_time_utc_bang(sp_Time *t) { SP_GC_ROOT(t); if (t->is_utc != 1) sp_time_modify(t); sp_Time v = sp_timev_utc(*t); *t = v; return t; }
sp_Time *sp_time_localtime_bang(sp_Time *t) { SP_GC_ROOT(t); if (t->is_utc != 0) sp_time_modify(t); sp_Time v = sp_timev_localtime(*t); *t = v; return t; }
/* The argument is read first, as CRuby raises for a bad one ahead of FrozenError */
sp_Time *sp_time_getlocal_off_bang(sp_Time *t, int64_t off) { SP_GC_ROOT(t); sp_Time v = sp_timev_getlocal_off(*t, off); sp_time_modify(t); *t = v; return t; }
sp_Time *sp_time_in_zone_s_bang(sp_Time *t, const char *z) {
  SP_GC_ROOT(t); SP_GC_ROOT_STR(z);
  sp_Time v = sp_timev_in_zone_s(*t, z);
  /* a UTC Time asked for UTC changes nothing, frozen or not */
  if (v.is_utc == 1 && t->is_utc == 1) return t;
  sp_time_modify(t); *t = v; return t;
}
sp_Time *sp_time_now(void) { return sp_time_ref(sp_timev_now()); }
sp_Time *sp_time_at_int(int64_t sec) { return sp_time_ref(sp_timev_at_int(sec)); }
sp_Time *sp_time_norm(const sp_Time *t) { return sp_time_ref(sp_timev_norm(*t)); }
sp_Time *sp_time_add_nsec(const sp_Time *t, int64_t ns) { return sp_time_ref(sp_timev_add_nsec(*t, ns)); }
sp_Time *sp_time_add_units(const sp_Time *t, int64_t n, int64_t ns) { return sp_time_ref(sp_timev_add_units(*t, n, ns)); }
sp_Time *sp_time_in_zone_i(const sp_Time *t, int64_t off) { return sp_time_ref(sp_timev_in_zone_i(*t, off)); }
sp_Time *sp_time_in_zone_s(const sp_Time *t, const char *z) { return sp_time_ref(sp_timev_in_zone_s(*t, z)); }
sp_Time *sp_time_at_float(double epoch) { return sp_time_ref(sp_timev_at_float(epoch)); }
sp_Time *sp_time_at_div(int64_t num, int64_t den) { return sp_time_ref(sp_timev_at_div(num, den)); }
sp_Time *sp_time_parse(const char *s) { return sp_time_ref(sp_timev_parse(s)); }
sp_Time *sp_time_parse_in(const char *s, int dz, int64_t doff, int64_t prec) { return sp_time_ref(sp_timev_parse_in(s, dz, doff, prec)); }
sp_Time *sp_time_s_httpdate(const char *s) { return sp_time_ref(sp_timev_s_httpdate(s)); }
sp_Time *sp_time_s_rfc2822(const char *s) { return sp_time_ref(sp_timev_s_rfc2822(s)); }
sp_Time *sp_time_s_xmlschema(const char *s) { return sp_time_ref(sp_timev_s_xmlschema(s)); }
sp_Time *sp_time_s_parse(const char *s) { return sp_time_ref(sp_timev_s_parse(s)); }
sp_Time *sp_time_new(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) { return sp_time_ref(sp_timev_new(y, mo, d, h, mi, s)); }
sp_Time *sp_time_new_utc(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s) { return sp_time_ref(sp_timev_new_utc(y, mo, d, h, mi, s)); }
sp_Time *sp_time_new_off(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s, int64_t off) { return sp_time_ref(sp_timev_new_off(y, mo, d, h, mi, s, off)); }
sp_Time *sp_time_with_usec(const sp_Time *t, int64_t usec) { return sp_time_ref(sp_timev_with_usec(*t, usec)); }
sp_Time *sp_time_with_usec_f(const sp_Time *t, double usec) { return sp_time_ref(sp_timev_with_usec_f(*t, usec)); }
/* Time#_dump: CRuby's time_mdump, two little-endian 32-bit words of the
   UTC broken-down time,
     1 << 31 | utc? << 30 | (year - 1900) << 14 | (mon - 1) << 10 | mday << 5 | hour
     min << 26 | sec << 20 | usec
   (the zone, offset and nanoseconds past the microsecond CRuby keeps as
   the String's instance variables, which the bytes do not hold). A year
   the 16 bits do not hold is refused rather than cut. */
const char *sp_time_mdump(const sp_Time *t) {
  sp_Time u = sp_timev_utc(*t);
  struct tm tm;
  int64_t year = sp_timev_vtm_y(u, &tm, NULL, NULL);
  if (year < 1900 || year >= 1900 + 0xffff) sp_raise_cls("ArgumentError", "year too big to marshal");
  uint32_t p = 1UL << 31 | (uint32_t)(t->is_utc == 1) << 30 | (uint32_t)(year - 1900) << 14 |
               (uint32_t)tm.tm_mon << 10 | (uint32_t)tm.tm_mday << 5 | (uint32_t)tm.tm_hour;
  uint32_t s = (uint32_t)tm.tm_min << 26 | (uint32_t)tm.tm_sec << 20 | (uint32_t)(u.tv_nsec / 1000);
  char *b = sp_str_alloc(8);
  for (int i = 0; i < 4; i++) { b[i] = (char)(p >> (8 * i) & 0xff); b[4 + i] = (char)(s >> (8 * i) & 0xff); }
  b[8] = 0;
  sp_str_set_len(b, 8);
  sp_str_mark_binary(b);
  return b;
}

/* Time.local with its ten arguments: of the two times that a clock set back
   shows, isdst asks for the earlier one, whatever the zone calls summer time.
   It says nothing of a time that comes once. */
sp_Time *sp_time_new_dst(int64_t y, int64_t mo, int64_t d, int64_t h, int64_t mi, int64_t s, int isdst) {
  sp_Time *t = sp_time_new(y, mo, d, h, mi, s);
  if (!isdst) return t;
  int64_t off = sp_time_local_offset((time_t)t->tv_sec), prev = sp_time_local_offset((time_t)(t->tv_sec - 10800));
  int64_t back = prev - off;
  if (back > 0 && back <= 10800 && sp_time_local_offset((time_t)(t->tv_sec - back)) == prev) {
    t->tv_sec -= back;
    *t = sp_timev_fix(*t);
  }
  return t;
}
/* Time._load: CRuby's time_mload over the 8 bytes. With the top bit clear
   the words are the seconds and microseconds of the epoch (the old form),
   a local Time; with it set, the broken-down UTC time time_mdump wrote,
   UTC where its flag says so and local otherwise. */
sp_Time *sp_time_mload(const char *str) {
  if (!str || sp_str_byte_len(str) != 8) sp_raise_cls("TypeError", "marshaled time format differ");
  const unsigned char *q = (const unsigned char *)str;
  uint32_t p = 0, s = 0;
  for (int i = 0; i < 4; i++) { p |= (uint32_t)q[i] << (8 * i); s |= (uint32_t)q[4 + i] << (8 * i); }
  if (!(p & (1UL << 31))) return sp_time_ref(sp_timev_add_nsec(sp_timev_at_int((int64_t)p), (int64_t)s * 1000));
  p &= ~(1UL << 31);
  int gmt = (int)(p >> 30 & 1);
  sp_Time u = sp_timev_new_utc((int64_t)(p >> 14 & 0xffff) + 1900, (int64_t)(p >> 10 & 0xf) + 1, (int64_t)(p >> 5 & 0x1f),
                               (int64_t)(p & 0x1f), (int64_t)(s >> 26 & 0x3f), (int64_t)(s >> 20 & 0x3f));
  u = sp_timev_add_nsec(u, (int64_t)(s & 0xfffff) * 1000);
  return sp_time_ref(gmt ? u : sp_timev_localtime(u));
}
sp_Time *sp_time_utc(const sp_Time *t) { return sp_time_ref(sp_timev_utc(*t)); }
sp_Time *sp_time_localtime(const sp_Time *t) { return sp_time_ref(sp_timev_localtime(*t)); }
void sp_time_vtm(const sp_Time *t, struct tm *bd, int32_t *off, char *zbuf) { sp_timev_vtm(*sp_time_fix(t), bd, off, zbuf); }
int64_t sp_time_year(const sp_Time *t) { return sp_timev_year(*sp_time_fix(t)); }
int64_t sp_time_mon(const sp_Time *t) { return sp_timev_mon(*sp_time_fix(t)); }
int64_t sp_time_mday(const sp_Time *t) { return sp_timev_mday(*sp_time_fix(t)); }
int64_t sp_time_hour(const sp_Time *t) { return sp_timev_hour(*sp_time_fix(t)); }
int64_t sp_time_min(const sp_Time *t) { return sp_timev_min(*sp_time_fix(t)); }
int64_t sp_time_sec(const sp_Time *t) { return sp_timev_sec(*sp_time_fix(t)); }
int64_t sp_time_wday(const sp_Time *t) { return sp_timev_wday(*sp_time_fix(t)); }
int64_t sp_time_yday(const sp_Time *t) { return sp_timev_yday(*sp_time_fix(t)); }
int64_t sp_time_isdst(const sp_Time *t) { return sp_timev_isdst(*sp_time_fix(t)); }
int64_t sp_time_utc_offset(const sp_Time *t) { return sp_timev_utc_offset(*sp_time_fix(t)); }
sp_Time *sp_time_round_to(const sp_Time *t, int64_t ndigits, int mode) { return sp_time_ref(sp_timev_round_to(*t, ndigits, mode)); }
sp_Time *sp_time_add(const sp_Time *t, double secs) { return sp_time_ref(sp_timev_add(*t, secs)); }
int sp_time_cmp(const sp_Time *a, const sp_Time *b) { return sp_timev_cmp(*a, *b); }
int64_t sp_time_hash(const sp_Time *t) { return sp_timev_hash(*t); }
sp_Time *sp_time_add_f(const sp_Time *t, double secs) { return sp_time_ref(sp_timev_add_f(*t, secs)); }
sp_Time *sp_time_add_rat(const sp_Time *t, int64_t num, int64_t den, int neg) { return sp_time_ref(sp_timev_add_rat(*t, num, den, neg)); }
sp_Time *sp_time_add_i(const sp_Time *t, int64_t secs) { return sp_time_ref(sp_timev_add_i(*t, secs)); }
sp_Time *sp_time_sub_i(const sp_Time *t, int64_t secs) { return sp_time_ref(sp_timev_sub_i(*t, secs)); }
double sp_time_sub_t(const sp_Time *a, const sp_Time *b) {
  if (!b) sp_raise_cls("TypeError", "can't convert NilClass into an exact number");
  return sp_timev_sub_t(*a, *b);
}
const char *sp_time_strftime(const sp_Time *t, const char *fmt) { return sp_timev_strftime(*sp_time_fix(t), fmt); }
const char *sp_time_iso8601(const sp_Time *t) { return sp_timev_iso8601(*sp_time_fix(t)); }
const char *sp_time_httpdate(const sp_Time *t) { return sp_timev_httpdate(*sp_time_fix(t)); }
const char *sp_time_rfc2822(const sp_Time *t) { return sp_timev_rfc2822(*sp_time_fix(t)); }
const char *sp_time_iso8601_frac(const sp_Time *t, int64_t digits) { return sp_timev_iso8601_frac(*sp_time_fix(t), digits); }
sp_Time *sp_time_getlocal_off(const sp_Time *t, int64_t off) { return sp_time_ref(sp_timev_getlocal_off(*t, off)); }
const char *sp_time_zone(const sp_Time *t) { return sp_timev_zone(*sp_time_fix(t)); }
const char *sp_time_inspect_v(const sp_Time *t) { return sp_timev_inspect_v(*sp_time_fix(t)); }
const char *sp_time_to_s_v(const sp_Time *t) { return sp_timev_to_s_v(*sp_time_fix(t)); }


/* Marshal's record of a Time (CRuby's time_mdump): the UTC civil fields
   packed in two little-endian words, with what they cannot hold beside them
   (sp_time.h, sp_TimeMar) */
void sp_time_mar_parts(sp_Time t, sp_TimeMar *m) {
  struct tm b;
  int64_t y = 1900;
  memset(m, 0, sizeof *m);
  sp_time_epoch_to_tm(t.tv_sec, &b, &y);
  int64_t yf;
  if (y > 1900 + 0xffff) { m->yext = y - (1900 + 0xffff); yf = 0xffff; }
  else if (y < 1900) { m->yext = 1900 - y; yf = 0; }
  else yf = y - 1900;
  m->utc = t.is_utc == 1;
  int64_t usec = t.tv_nsec / 1000, nsec = t.tv_nsec % 1000;
  uint32_t p = (uint32_t)1 << 31 | (uint32_t)m->utc << 30 | (uint32_t)yf << 14 | (uint32_t)b.tm_mon << 10 |
               (uint32_t)b.tm_mday << 5 | (uint32_t)b.tm_hour;
  uint32_t s = (uint32_t)b.tm_min << 26 | (uint32_t)b.tm_sec << 20 | (uint32_t)usec;
  for (int i = 0; i < 4; i++) { m->head[i] = (unsigned char)(p >> (8 * i)); m->head[4 + i] = (unsigned char)(s >> (8 * i)); }
  /* below the microsecond: the nanoseconds as a fraction (nano_num / nano_den), and its
     three digits packed two to a byte (submicro) */
  int64_t num = nsec, den = 1;
  if (t.rd > 0 && !__builtin_mul_overflow(nsec, t.rd, &num) && !__builtin_add_overflow(num, t.rn, &num)) den = t.rd;
  else num = nsec;
  if (num) { m->has_nano = 1; m->nano_num = num; m->nano_den = den; }
  if (nsec) {
    m->sub[1] = (unsigned char)((nsec % 10) << 4);
    m->sub[0] = (unsigned char)((nsec / 100 % 10) << 4 | (nsec / 10 % 10));
    m->nsub = m->sub[1] ? 2 : 1;
  }
  if (!m->utc) {
    m->has_off = 1;
    m->off = sp_timev_utc_offset(t);
  }
  /* the zone's name: none for a bare offset */
  if (m->utc) snprintf(m->zone, sizeof m->zone, "UTC");
  else if (t.is_utc == 2) { if (t.lzn) snprintf(m->zone, sizeof m->zone, "%s", t.lzn); else m->zone_nil = 1; }
  else {
    struct tm lb;
    sp_timev_vtm(t, &lb, NULL, m->zone);
  }
  /* (one name, one object: CRuby's zone names are shared strings) */
  if (!m->zone_nil) m->zkey = sp_zone_name_intern(m->zone);
}
/* The Time a record makes (CRuby's time_mload): one with an offset keeps it
   fixed, under the zone's name where the record gives one */
sp_Time sp_time_mar_make(const unsigned char *d, const sp_TimeMar *m) {
  uint32_t p = 0, s = 0;
  for (int i = 0; i < 4; i++) { p |= (uint32_t)d[i] << (8 * i); s |= (uint32_t)d[4 + i] << (8 * i); }
  sp_Time t = (sp_Time){0, 0, 0, 0};
  int64_t usec;
  if (!(p & (uint32_t)1 << 31)) {
    t.tv_sec = (int64_t)p;
    usec = (int64_t)s;
  }
  else {
    int64_t yf = (p >> 14) & 0xffff, y = 1900 + yf;
    if (m->yext) y = yf == 0xffff ? y + m->yext : y - m->yext;
    t.tv_sec = sp_time_civil_epoch(y, ((p >> 10) & 0xf) + 1, (p >> 5) & 0x1f, p & 0x1f, (s >> 26) & 0x3f, (s >> 20) & 0x3f);
    usec = s & 0xfffff;
    if ((p >> 30) & 1) t.is_utc = 1;
  }
  int64_t ns = usec * 1000;
  if (m->has_nano && m->nano_den > 0) {
    int64_t q = m->nano_num / m->nano_den, r = m->nano_num % m->nano_den;
    if (r < 0) { r += m->nano_den; q--; }
    ns += q;
    if (r) {
      int64_t a = r, b = m->nano_den;
      while (b) { int64_t c = a % b; a = b; b = c; }
      t.rn = r / a; t.rd = m->nano_den / a;
    }
  }
  else if (m->nsub)
    ns += (m->sub[0] >> 4) * 100 + (m->sub[0] & 0xf) * 10 + (m->nsub > 1 ? m->sub[1] >> 4 : 0);
  t.tv_sec += ns / 1000000000;
  t.tv_nsec = (int32_t)(ns % 1000000000);
  if (!t.is_utc && m->has_off && m->off > -86400 && m->off < 86400) {
    t.is_utc = 2;
    t.utc_off = (int32_t)m->off;
    t.lzn = m->zone_nil || !m->zone[0] ? NULL : sp_zone_name_intern(m->zone);
  }
  return t;
}
