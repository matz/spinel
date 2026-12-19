/* sp_rbconfig.c -- the tables of `rbconfig/sizeof` (Path B carried C),
   linked on demand when `require "rbconfig/sizeof"` appears.

   CRuby's RbConfig::SIZEOF and RbConfig::LIMITS are generated when Ruby is
   built, from the C compiler's sizeof and <limits.h>/<stdint.h>/<float.h>.
   A compiled program has the same compiler at hand, so this file is that
   generated table, taken by the C the program itself is built with: the
   values are the target's, not the machine that ran spinel. A type or limit
   the platform does not have is left out, as CRuby leaves it out.

   Each table is read once as the package loads, one "NAME\tVALUE" entry per
   index and "" past the end; a value is the decimal integer, or a Float
   spelled with a '.' or an 'e' (it round-trips to the same double). */
#include "spinel/runtime.h"
#include <float.h>
#include <limits.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <wchar.h>
#ifndef _WIN32
#include <wctype.h>
#endif

typedef struct { const char *name; int size; } SpRbSizeof;

#define SZ(t) { #t, (int)sizeof(t) }
static const SpRbSizeof sp_rb_sizeof[] = {
  SZ(int), SZ(short), SZ(long), SZ(long long),
#ifdef __SIZEOF_INT128__
  SZ(__int128),
#endif
  SZ(off_t), SZ(void*), SZ(float), SZ(double), SZ(time_t), SZ(clock_t),
  SZ(size_t), SZ(ptrdiff_t),
#ifndef _WIN32
  SZ(dev_t),
#endif
  SZ(int8_t), SZ(uint8_t), SZ(int16_t), SZ(uint16_t),
  SZ(int32_t), SZ(uint32_t), SZ(int64_t), SZ(uint64_t),
#ifdef __SIZEOF_INT128__
  { "int128_t", (int)sizeof(__int128) }, { "uint128_t", (int)sizeof(unsigned __int128) },
#endif
  SZ(intptr_t), SZ(uintptr_t), SZ(ssize_t),
  SZ(int_least8_t), SZ(int_least16_t), SZ(int_least32_t), SZ(int_least64_t),
  SZ(int_fast8_t), SZ(int_fast16_t), SZ(int_fast32_t), SZ(int_fast64_t),
  SZ(intmax_t), SZ(sig_atomic_t), SZ(wchar_t), SZ(wint_t),
#ifndef _WIN32
  SZ(wctrans_t), SZ(wctype_t),
#endif
  SZ(_Bool), SZ(long double),
#ifndef __STDC_NO_COMPLEX__
  SZ(float _Complex), SZ(double _Complex), SZ(long double _Complex),
#endif
#ifdef __SIZEOF_FLOAT128__
  SZ(__float128),
#endif
#ifdef __DEC32_MANT_DIG__
  SZ(_Decimal32), SZ(_Decimal64), SZ(_Decimal128),
#endif
#ifdef __SIZEOF_FLOAT80__
  SZ(__float80),
#endif
};
#undef SZ

/* An integer limit: the value as a signed or an unsigned max-width integer. */
typedef struct { const char *name; int is_unsigned; intmax_t s; uintmax_t u; } SpRbLimit;

#define LS(n, v) { #n, 0, (intmax_t)(v), 0 }
#define LU(n, v) { #n, 1, 0, (uintmax_t)(v) }
#define LIMS(p, lo, hi) LS(p##_MAX, hi), LS(p##_MIN, lo)
static const SpRbLimit sp_rb_limits[] = {
  /* the Integer the runtime keeps unboxed: CRuby's tagged Fixnum range,
     one bit narrower than a pointer (include/ruby.h's RUBY_FIXNUM_MAX) */
  LS(FIXNUM_MAX, INTPTR_MAX / 2), LS(FIXNUM_MIN, INTPTR_MIN / 2),
  LIMS(CHAR, CHAR_MIN, CHAR_MAX), LIMS(SCHAR, SCHAR_MIN, SCHAR_MAX), LU(UCHAR_MAX, UCHAR_MAX),
  LIMS(WCHAR, WCHAR_MIN, WCHAR_MAX),
  LIMS(SHRT, SHRT_MIN, SHRT_MAX), LU(USHRT_MAX, USHRT_MAX),
  LIMS(INT, INT_MIN, INT_MAX), LU(UINT_MAX, UINT_MAX),
  LIMS(LONG, LONG_MIN, LONG_MAX), LU(ULONG_MAX, ULONG_MAX),
  LIMS(LLONG, LLONG_MIN, LLONG_MAX), LU(ULLONG_MAX, ULLONG_MAX),
  LIMS(INT8, INT8_MIN, INT8_MAX), LU(UINT8_MAX, UINT8_MAX),
  LIMS(INT_LEAST8, INT_LEAST8_MIN, INT_LEAST8_MAX), LU(UINT_LEAST8_MAX, UINT_LEAST8_MAX),
  LIMS(INT_FAST8, INT_FAST8_MIN, INT_FAST8_MAX), LU(UINT_FAST8_MAX, UINT_FAST8_MAX),
  LIMS(INT16, INT16_MIN, INT16_MAX), LU(UINT16_MAX, UINT16_MAX),
  LIMS(INT_LEAST16, INT_LEAST16_MIN, INT_LEAST16_MAX), LU(UINT_LEAST16_MAX, UINT_LEAST16_MAX),
  LIMS(INT_FAST16, INT_FAST16_MIN, INT_FAST16_MAX), LU(UINT_FAST16_MAX, UINT_FAST16_MAX),
  LIMS(INT32, INT32_MIN, INT32_MAX), LU(UINT32_MAX, UINT32_MAX),
  LIMS(INT_LEAST32, INT_LEAST32_MIN, INT_LEAST32_MAX), LU(UINT_LEAST32_MAX, UINT_LEAST32_MAX),
  LIMS(INT_FAST32, INT_FAST32_MIN, INT_FAST32_MAX), LU(UINT_FAST32_MAX, UINT_FAST32_MAX),
  LIMS(INT64, INT64_MIN, INT64_MAX), LU(UINT64_MAX, UINT64_MAX),
  LIMS(INT_LEAST64, INT_LEAST64_MIN, INT_LEAST64_MAX), LU(UINT_LEAST64_MAX, UINT_LEAST64_MAX),
  LIMS(INT_FAST64, INT_FAST64_MIN, INT_FAST64_MAX), LU(UINT_FAST64_MAX, UINT_FAST64_MAX),
  LIMS(INTMAX, INTMAX_MIN, INTMAX_MAX), LU(UINTMAX_MAX, UINTMAX_MAX),
  LIMS(INTPTR, INTPTR_MIN, INTPTR_MAX), LU(UINTPTR_MAX, UINTPTR_MAX),
  LU(SIZE_MAX, SIZE_MAX),
  LIMS(PTRDIFF, PTRDIFF_MIN, PTRDIFF_MAX),
  LS(FLT_RADIX, FLT_RADIX),
  LS(FLT_ROUNDS, 0),   /* read as the entry is (glibc's is a call, no constant) */
#ifdef FLT_EVAL_METHOD
  LS(FLT_EVAL_METHOD, FLT_EVAL_METHOD),
#endif
  LS(FLT_MANT_DIG, FLT_MANT_DIG), LS(DBL_MANT_DIG, DBL_MANT_DIG), LS(LDBL_MANT_DIG, LDBL_MANT_DIG),
  LS(FLT_DIG, FLT_DIG), LS(DBL_DIG, DBL_DIG), LS(LDBL_DIG, LDBL_DIG),
  LS(FLT_MIN_EXP, FLT_MIN_EXP), LS(DBL_MIN_EXP, DBL_MIN_EXP), LS(LDBL_MIN_EXP, LDBL_MIN_EXP),
  LS(FLT_MIN_10_EXP, FLT_MIN_10_EXP), LS(DBL_MIN_10_EXP, DBL_MIN_10_EXP),
  LS(LDBL_MIN_10_EXP, LDBL_MIN_10_EXP),
  LS(FLT_MAX_EXP, FLT_MAX_EXP), LS(DBL_MAX_EXP, DBL_MAX_EXP), LS(LDBL_MAX_EXP, LDBL_MAX_EXP),
  LS(FLT_MAX_10_EXP, FLT_MAX_10_EXP), LS(DBL_MAX_10_EXP, DBL_MAX_10_EXP),
  LS(LDBL_MAX_10_EXP, LDBL_MAX_10_EXP),
#ifdef FLT_DECIMAL_DIG
  LS(FLT_DECIMAL_DIG, FLT_DECIMAL_DIG), LS(DBL_DECIMAL_DIG, DBL_DECIMAL_DIG),
  LS(LDBL_DECIMAL_DIG, LDBL_DECIMAL_DIG),
#endif
#ifdef DECIMAL_DIG
  LS(DECIMAL_DIG, DECIMAL_DIG),
#endif
#ifdef FLT_HAS_SUBNORM
  LS(FLT_HAS_SUBNORM, FLT_HAS_SUBNORM), LS(DBL_HAS_SUBNORM, DBL_HAS_SUBNORM),
  LS(LDBL_HAS_SUBNORM, LDBL_HAS_SUBNORM),
#endif
};
#undef LS
#undef LU
#undef LIMS

/* The Float limits, as CRuby has them: each widened to a double. */
typedef struct { const char *name; double value; } SpRbFlimit;
static const SpRbFlimit sp_rb_flimits[] = {
  { "FLT_MAX", FLT_MAX }, { "DBL_MAX", DBL_MAX },
  { "FLT_EPSILON", FLT_EPSILON }, { "DBL_EPSILON", DBL_EPSILON },
  { "FLT_MIN", FLT_MIN }, { "DBL_MIN", DBL_MIN },
#ifdef FLT_TRUE_MIN
  { "FLT_TRUE_MIN", FLT_TRUE_MIN }, { "DBL_TRUE_MIN", DBL_TRUE_MIN },
#endif
};

#define SP_RB_N(a) ((sp_int)(sizeof(a) / sizeof((a)[0])))

static char sp_rb_entry[96];

const char *sp_rbconfig_sizeof_entry(sp_int i) {
  if (i < 0 || i >= SP_RB_N(sp_rb_sizeof)) return "";
  snprintf(sp_rb_entry, sizeof sp_rb_entry, "%s\t%d", sp_rb_sizeof[i].name, sp_rb_sizeof[i].size);
  return sp_rb_entry;
}

const char *sp_rbconfig_limits_entry(sp_int i) {
  sp_int ni = SP_RB_N(sp_rb_limits);
  if (i >= 0 && i < ni) {
    const SpRbLimit *l = &sp_rb_limits[i];
    if (strcmp(l->name, "FLT_ROUNDS") == 0) snprintf(sp_rb_entry, sizeof sp_rb_entry, "%s\t%d", l->name, (int)FLT_ROUNDS);
    else if (l->is_unsigned) snprintf(sp_rb_entry, sizeof sp_rb_entry, "%s\t%ju", l->name, l->u);
    else snprintf(sp_rb_entry, sizeof sp_rb_entry, "%s\t%jd", l->name, l->s);
    return sp_rb_entry;
  }
  i -= ni;
  if (i < 0 || i >= SP_RB_N(sp_rb_flimits)) return "";
  /* %.17g gives back the same double; one with no '.' or 'e' gets ".0" */
  int n = snprintf(sp_rb_entry, sizeof sp_rb_entry, "%s\t%.17g", sp_rb_flimits[i].name, sp_rb_flimits[i].value);
  if (!strpbrk(strchr(sp_rb_entry, '\t'), ".e") && n > 0 && n + 2 < (int)sizeof sp_rb_entry)
    memcpy(sp_rb_entry + n, ".0", 3);
  return sp_rb_entry;
}
