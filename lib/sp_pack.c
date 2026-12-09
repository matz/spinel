/*
 * sp_pack.c -- Array#pack / String#unpack for Spinel
 *
 * Implements the common Perl/Ruby pack format specifiers. Built
 * as a separate translation unit and linked into libspinel_rt.a;
 * it allocates GC-managed strings and PolyArrays directly through
 * the shared headers (sp_alloc.h), so no sp_ext_* shim is needed.
 *
 * Supported specifiers (initial):
 *   C / c   unsigned / signed 8-bit
 *   n / N   unsigned 16 / 32-bit big-endian
 *   v / V   unsigned 16 / 32-bit little-endian
 *   s / S   signed / unsigned 16-bit native
 *   l / L   signed / unsigned 32-bit native
 *   q / Q   signed / unsigned 64-bit native
 *   a       binary string (NUL-padded on pack)
 *   A       text string (space-padded on pack, space-trimmed on unpack)
 *   Z       NUL-terminated string
 *   x       null byte
 *
 * Counts:  `<spec>N` packs N items; `<spec>*` consumes all remaining.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

/* The shared runtime types (sp_RbVal, sp_IntArray, sp_sym, sp_int, SP_TAG_*) and
   the string allocator (sp_str_alloc / _set_len / _byte_len / sp_str_empty) come
   straight from the shared headers: this separate TU can now allocate GC strings
   directly onto the one shared heap, so no sp_ext_str_* shim is needed. */
#include "sp_alloc.h"   /* string + object allocation, sp_box_*, sp_PolyArray */
#include "sp_str.h"     /* sp_nil_recv for the nil-receiver unpack raise */
#include "sp_string.h"  /* sp_String: a shared String handle element */

/* ---------- Helpers ---------- */

static SP_NOINLINE void pk_reserve_grow(char **buf, size_t *cap, size_t need) {
  if (need > SIZE_MAX - 1) { free(*buf); sp_oom_die(); }
  size_t min_cap = need + 1;
  size_t nc = *cap;
  if (nc == 0) nc = 64;
  while (nc < min_cap) {
    if (nc > SIZE_MAX / 2) { nc = min_cap; break; }
    nc *= 2;
  }
  char *nb = (char *)realloc(*buf, nc);
  if (!nb) { free(*buf); sp_oom_die(); }
  *buf = nb;
  *cap = nc;
}

/* Ensure *buf has space for at least `need` payload bytes plus a trailing NUL. */
static inline void pk_reserve(char **buf, size_t *cap, size_t need) {
  if (SP_UNLIKELY(need >= *cap)) pk_reserve_grow(buf, cap, need);
}

/* Overflow-safe reserve for `len + add` payload bytes plus a trailing NUL. */
static inline void pk_reserve_add(char **buf, size_t *cap, size_t len, size_t add) {
  if (SP_UNLIKELY(add > (SIZE_MAX - 1) - len)) { free(*buf); sp_oom_die(); }
  size_t need = len + add;
  if (SP_UNLIKELY(need >= *cap)) pk_reserve_grow(buf, cap, need);
}

static inline void pk_append(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
  pk_reserve_add(buf, cap, *len, n);
  if (n) memcpy(*buf + *len, src, n);
  *len += n;
}

/* Encode codepoint `v` as UTF-8 (the `U` directive) into out[0..5].
   Mirrors CRuby's permissive scheme: up to 6 bytes for values through
   0x7FFFFFFF. Returns -1 for negative or out-of-range values so the caller
   can free its buffer and raise RangeError, matching CRuby. */
static int pk_utf8(unsigned char *out, int64_t v) {
  if (v < 0) return -1;
  uint64_t uv = (uint64_t)v;
  if (uv <= 0x7F) {
    out[0] = (unsigned char)uv;
    return 1;
  }
  if (uv <= 0x7FF) {
    out[0] = (unsigned char)(0xC0 | (uv >> 6));
    out[1] = (unsigned char)(0x80 | (uv & 0x3F));
    return 2;
  }
  if (uv <= 0xFFFF) {
    out[0] = (unsigned char)(0xE0 | (uv >> 12));
    out[1] = (unsigned char)(0x80 | ((uv >> 6) & 0x3F));
    out[2] = (unsigned char)(0x80 | (uv & 0x3F));
    return 3;
  }
  if (uv <= 0x1FFFFF) {
    out[0] = (unsigned char)(0xF0 | (uv >> 18));
    out[1] = (unsigned char)(0x80 | ((uv >> 12) & 0x3F));
    out[2] = (unsigned char)(0x80 | ((uv >> 6) & 0x3F));
    out[3] = (unsigned char)(0x80 | (uv & 0x3F));
    return 4;
  }
  if (uv <= 0x3FFFFFF) {
    out[0] = (unsigned char)(0xF8 | (uv >> 24));
    out[1] = (unsigned char)(0x80 | ((uv >> 18) & 0x3F));
    out[2] = (unsigned char)(0x80 | ((uv >> 12) & 0x3F));
    out[3] = (unsigned char)(0x80 | ((uv >> 6) & 0x3F));
    out[4] = (unsigned char)(0x80 | (uv & 0x3F));
    return 5;
  }
  if (uv <= 0x7FFFFFFF) {
    out[0] = (unsigned char)(0xFC | (uv >> 30));
    out[1] = (unsigned char)(0x80 | ((uv >> 24) & 0x3F));
    out[2] = (unsigned char)(0x80 | ((uv >> 18) & 0x3F));
    out[3] = (unsigned char)(0x80 | ((uv >> 12) & 0x3F));
    out[4] = (unsigned char)(0x80 | ((uv >> 6) & 0x3F));
    out[5] = (unsigned char)(0x80 | (uv & 0x3F));
    return 6;
  }
  return -1;
}

static int pk_host_big(void) {
  const uint16_t x = 1;
  return *(const unsigned char *)&x == 0;
}

static int pk_allows_endian_mods(char spec) {
  return spec && strchr("sSiIlLqQjJ", spec) != NULL;
}

/* Consume any '<' '>' '!' '_' modifiers after a directive letter, then the
   optional count. CRuby allows these modifiers only after sSiIlLqQjJ
   (ArgumentError otherwise, including float directives d/D/f/F/e/E/g/G) and
   raises RangeError on repeated '<'/'>' modifiers (e.g. "l><", "l<<").
   Without an explicit '<' or '>', *big defaults to the host byte order.
   Frees `buf` (NULL on unpack) before raising. */
static int64_t pk_parse_count_mods(char spec, const char **pp, int *big, char *buf) {
  const char *p = *pp;
  int endian_seen = 0;
  if (big) *big = pk_host_big();
  while (*p == '<' || *p == '>' || *p == '!' || *p == '_') {
    if (!pk_allows_endian_mods(spec)) {
      char mod = *p;
      free(buf);
      sp_raise_cls("ArgumentError", sp_sprintf("'%c' allowed only after types sSiIlLqQjJ", mod));
    }
    if (*p == '>' || *p == '<') {
      if (endian_seen) {
        free(buf);
        sp_raise_cls("RangeError", "Can't use both '<' and '>'");
      }
      endian_seen = 1;
      if (big) *big = (*p == '>');
    }
    p++;
  }
  if (*p == '*') { *pp = p + 1; return -1; }
  if (*p < '0' || *p > '9') { *pp = p; return 1; }
  int64_t n = 0;
  while (*p >= '0' && *p <= '9') { n = n * 10 + (*p - '0'); p++; }
  *pp = p;
  return n;
}
/* `l_` / `l!` (and `L`) are the native long, 8 bytes on LP64, as CRuby packs
   and unpacks them; the plain `l` stays 32-bit. Answers the directive to use,
   peeking at the modifiers after it without consuming them. */
static char pk_native_spec(char spec, const char *p) {
  if ((spec == 'l' || spec == 'L') && sizeof(long) == 8) {
    for (const char *q = p; *q == '<' || *q == '>' || *q == '!' || *q == '_'; q++)
      if (*q == '!' || *q == '_') return spec == 'l' ? 'q' : 'Q';
  }
  return spec;
}
/* Serialize / deserialize an integer as `n` bytes, little- or
   big-endian, via shifts (host-endianness independent, like the
   n/N/v/V paths). pk_put_bits takes the raw unsigned pattern so the
   float directives can pass IEEE-754 bits without a narrowing
   uint64 -> int64 conversion (implementation-defined for values with
   the sign bit set). */
static inline void pk_put_bits(char *out, uint64_t uv, size_t n, int big) {
  for (size_t i = 0; i < n; i++) {
    size_t sh = big ? (n - 1 - i) : i;
    out[i] = (char)((uv >> (8 * sh)) & 0xff);
  }
}
static inline void pk_put_int(char *out, int64_t v, size_t n, int big) {
  pk_put_bits(out, (uint64_t)v, n, big);
}
static inline uint64_t pk_get_int(const unsigned char *u, size_t n, int big) {
  uint64_t v = 0;
  for (size_t i = 0; i < n; i++) {
    size_t sh = big ? (n - 1 - i) : i;
    v |= (uint64_t)u[i] << (8 * sh);
  }
  return v;
}

/* Float/double directives: D/d/F/f native byte order, E/e explicit
   little-endian, G/g explicit big-endian (double for the uppercase-native/
   E/G forms, single precision for f/e/g). The IEEE-754 bit pattern round-
   trips through an integer so the endian-explicit forms can reuse the
   shift-based byte writer (host-endianness independent). */
static inline int pk_is_flt_spec(char spec) {
  return spec == 'D' || spec == 'd' || spec == 'F' || spec == 'f' ||
         spec == 'E' || spec == 'e' || spec == 'G' || spec == 'g';
}
static inline size_t pk_fixed_flt_size(char spec) {
  switch (spec) {
    case 'D': case 'd': case 'E': case 'G': return 8;
    case 'F': case 'f': case 'e': case 'g': return 4;
    default: return 0;
  }
}
static inline void pk_put_fixed_flt(char spec, double v, char *dst) {
  switch (spec) {
    case 'D': case 'd':
      memcpy(dst, &v, 8);
      break;
    case 'E': case 'G': {
      uint64_t bits; memcpy(&bits, &v, 8);
      pk_put_bits(dst, bits, 8, spec == 'G');
      break;
    }
    case 'F': case 'f': {
      float f = isnan(v) ? (float)NAN : (float)v;   /* any NaN is the quiet one, as CRuby VALUE_to_float has it */
      memcpy(dst, &f, 4);
      break;
    }
    case 'e': case 'g': {
      float f = isnan(v) ? (float)NAN : (float)v;   /* any NaN is the quiet one, as CRuby VALUE_to_float has it */
      uint32_t bits; memcpy(&bits, &f, 4);
      pk_put_bits(dst, bits, 4, spec == 'g');
      break;
    }
  }
}
static inline size_t pk_fixed_int_size(char spec) {
  switch (spec) {
    case 'C': case 'c': return 1;
    case 'n': case 'v': case 's': case 'S': return 2;
    case 'N': case 'V': case 'l': case 'L': return 4;
    case 'q': case 'Q': return 8;
    case 'i': case 'I': return sizeof(int);
    case 'j': case 'J': return sizeof(intptr_t);
    default: return 0;
  }
}
static inline void pk_put_fixed_int(char spec, int64_t v, int big, char *dst) {
  switch (spec) {
    case 'C': case 'c':
      dst[0] = (char)(v & 0xff);
      break;
    case 'n':
      dst[0] = (char)((v >> 8) & 0xff); dst[1] = (char)(v & 0xff);
      break;
    case 'N':
      dst[0] = (char)((v >> 24) & 0xff); dst[1] = (char)((v >> 16) & 0xff);
      dst[2] = (char)((v >> 8) & 0xff);  dst[3] = (char)(v & 0xff);
      break;
    case 'v':
      dst[0] = (char)(v & 0xff); dst[1] = (char)((v >> 8) & 0xff);
      break;
    case 'V':
      dst[0] = (char)(v & 0xff);        dst[1] = (char)((v >> 8) & 0xff);
      dst[2] = (char)((v >> 16) & 0xff); dst[3] = (char)((v >> 24) & 0xff);
      break;
    case 's': case 'S':
      pk_put_int(dst, v, 2, big);
      break;
    case 'l': case 'L':
      pk_put_int(dst, v, 4, big);
      break;
    case 'q': case 'Q':
      pk_put_int(dst, v, 8, big);
      break;
    case 'i': case 'I': /* native int, as unpack reads it */
      pk_put_int(dst, v, sizeof(int), big);
      break;
    case 'j': case 'J': /* intptr_t */
      pk_put_int(dst, v, sizeof(intptr_t), big);
      break;
    default:
      break;
  }
}
/* Pack one integer element for the integer directives. Returns 0 when the
   directive consumed no element (x emits a NUL without taking one). */
static int pk_int_directive(char spec, int64_t v, int big, char **buf, size_t *len, size_t *cap) {
  size_t esize = pk_fixed_int_size(spec);
  if (esize > 0) {
    pk_reserve_add(buf, cap, *len, esize);
    pk_put_fixed_int(spec, v, big, *buf + *len);
    *len += esize;
    return 1;
  }
  if (spec == 'x') {
    char z = 0;
    pk_append(buf, len, cap, &z, 1);
    return 0;
  }
  if (spec == 'U') {
    unsigned char ub[6];
    int ulen = pk_utf8(ub, v);
    if (ulen < 0) {
      free(*buf);
      sp_raise_cls("RangeError", "pack(U): value out of range");
    }
    pk_append(buf, len, cap, (const char *)ub, (size_t)ulen);
  }
  return 1;
}
/* Decode one float/double element on unpack (4 bytes for f/F/e/g, 8 for
   d/D/E/G -- the caller sizes the read via fsize). */
static inline double uk_get_flt(char spec, const unsigned char *u) {
  if (spec == 'D' || spec == 'd') { double v; memcpy(&v, u, 8); return v; }
  if (spec == 'F' || spec == 'f') { float v; memcpy(&v, u, 4); return (double)v; }
  if (spec == 'E' || spec == 'G') {
    uint64_t bits = pk_get_int(u, 8, spec == 'G');
    double v; memcpy(&v, &bits, 8); return v;
  }
  uint32_t bits = (uint32_t)pk_get_int(u, 4, spec == 'g');
  float v; memcpy(&v, &bits, 4); return (double)v;
}

/* Truncate a double toward zero for the integer directives with CRuby's
   Array#pack semantics: NaN / +-Infinity raise FloatDomainError, and finite
   values outside the int64 range wrap modulo 2^64 (CRuby coerces through an
   exact Integer, and the directive's byte mask keeps only the low bits). A
   plain (int64_t) cast is undefined C for anything outside
   [INT64_MIN, INT64_MAX], including NaN. */
static int64_t pk_flt_to_int(double dv, char *buf) {
  if (isnan(dv)) { free(buf); sp_raise_cls("FloatDomainError", "NaN"); }
  if (isinf(dv)) { free(buf); sp_raise_cls("FloatDomainError", dv > 0 ? "Infinity" : "-Infinity"); }
  if (dv >= -9223372036854775808.0 && dv < 9223372036854775808.0)
    return (int64_t)dv;
  /* Out-of-range finite: |dv| >= 2^63, so the mantissa is shifted left by
     its (positive) binary exponent; the unsigned shift wraps mod 2^64. */
  double a = dv < 0 ? -dv : dv;
  uint64_t bits; memcpy(&bits, &a, 8);
  int sh = (int)((bits >> 52) & 0x7FF) - 1075;   /* a = mant * 2^sh */
  uint64_t mant = (bits & 0xFFFFFFFFFFFFFULL) | (1ULL << 52);
  uint64_t u = sh >= 64 ? 0 : mant << sh;
  return (int64_t)(dv < 0 ? 0 - u : u);
}

/* Convert a Float for the `U` directive without wrapping mod 2^64:
   NaN/Infinity raise FloatDomainError, values outside signed 64-bit raise
   CRuby's bignum RangeError, and anything else outside [0, 0x7FFFFFFF] is
   caught by pk_utf8. */
static int64_t pk_flt_to_u(double dv, char *buf) {
  if (isnan(dv)) { free(buf); sp_raise_cls("FloatDomainError", "NaN"); }
  if (isinf(dv)) { free(buf); sp_raise_cls("FloatDomainError", dv > 0 ? "Infinity" : "-Infinity"); }
  if (dv >= 9223372036854775808.0 || dv < -9223372036854775808.0) {
    free(buf);
    sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
  }
  return (int64_t)dv;
}

/* The wording CRuby uses when a value cannot become an Integer: special
   constants by their inspect (nil / true / false), everything else by class. */
static const char *pk_val_name(sp_RbVal v) {
  switch (v.tag) {
    case SP_TAG_NIL:  return "nil";
    case SP_TAG_BOOL: return v.v.b ? "true" : "false";
    case SP_TAG_SYM:  return "Symbol";
    case SP_TAG_OBJ:
      if (v.cls_id == SP_BUILTIN_STRBUF) return "String";
      if (v.cls_id >= 0 && sp_obj_cls_name_fn) return sp_obj_cls_name_fn((int)v.cls_id);
      return "Object";
    default:          return "Object";
  }
}

int64_t sp_bigint_to_int(sp_Bigint *b);  /* wraps mod 2^64, as pack does */

/* an unpacked integer is a Ruby Integer: sp_int when it fits, a Bignum
   otherwise (a 64-bit quantity on a 32-bit sp_int), as CRuby answers */
static inline sp_RbVal pk_box_i64(int64_t v) {
#if INTPTR_MAX == INT64_MAX
  return sp_box_int((sp_int)v);
#else
  if (v >= (int64_t)INTPTR_MIN && v <= (int64_t)INTPTR_MAX) return sp_box_int((sp_int)v);
  return sp_box_i64(v);
#endif
}

sp_Bigint *sp_bigint_from_le_bytes(int negative, const unsigned char *bytes, size_t n);
/* The same for an UNSIGNED 64-bit quantity, whose top half no int64 holds:
   `Q` above 2**63-1 is a Bignum in CRuby, and reading it as a signed value
   answered a negative number for every such byte pattern. */
#define pk_box_u64 sp_box_u64

/* A complete BER value fits a uint64 until its next seven-bit shift would
   overflow. Larger values use the existing magnitude-byte import in one
   linear pass, rather than repeatedly shifting an ever-growing Bignum. */
static sp_RbVal uk_ber_value(const unsigned char *src, size_t n) {
  uint64_t v = 0;
  size_t i = 0;
  for (; i < n; i++) {
    if (v > (UINT64_MAX >> 7)) break;
    v = (v << 7) | (src[i] & 0x7F);
  }
  if (i == n) return pk_box_u64(v);
  /* Seven-bit digits need at most n bytes; this bound cannot overflow. */
  unsigned char *bytes = (unsigned char *)malloc(n);
  if (!bytes) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  unsigned int bits = 0, digit = 0;
  size_t used = 0;
  for (i = n; i > 0; i--) {
    digit |= (unsigned int)(src[i - 1] & 0x7F) << bits;
    bits += 7;
    if (bits >= 8) {
      bytes[used++] = (unsigned char)digit;
      digit >>= 8;
      bits -= 8;
    }
  }
  if (bits) bytes[used++] = (unsigned char)digit;
  sp_Bigint *b = sp_bigint_from_le_bytes(0, bytes, used);
  free(bytes);
  return sp_box_bigint(b);
}

static int64_t pk_poly_to_int(sp_RbVal v, char *buf) {
  switch (v.tag) {
    case SP_TAG_INT:    return v.v.i;
    case SP_TAG_FLT:    return pk_flt_to_int(v.v.f, buf);
    case SP_TAG_BIGINT: return sp_bigint_to_int((sp_Bigint *)v.v.p);
    case SP_TAG_OBJ:
      /* a user object converts through its compiled #to_int (the generated
         bridge); one without the method falls through to CRuby's TypeError */
      if (v.cls_id >= 0 && v.v.p && sp_obj_to_int_fn) {
        int ok = 0;
        SP_GC_ROOT_RBVAL(v);   /* across the user #to_int */
        int64_t r = sp_obj_to_int_fn((int)v.cls_id, v.v.p, &ok);
        if (ok) return r;
      }
      break;
    default: break;
  }
  free(buf);
  sp_raise_cls("TypeError",
               sp_sprintf("no implicit conversion of %s into Integer", pk_val_name(v)));
  return 0;
}

static int64_t pk_poly_to_u(sp_RbVal v, char *buf) {
  if (v.tag == SP_TAG_FLT) return pk_flt_to_u(v.v.f, buf);
  if (v.tag == SP_TAG_BIGINT) {
    sp_Bigint *b = (sp_Bigint *)v.v.p;
    if (sp_bigint_bit_length(b) > 63) {
      free(buf);
      sp_raise_cls("RangeError", "bignum too big to convert into 'long'");
    }
    return sp_bigint_to_int(b);
  }
  return pk_poly_to_int(v, buf);
}

size_t sp_bigint_byte_len(sp_Bigint *b);
size_t sp_bigint_to_le_bytes(sp_Bigint *b, unsigned char *out, size_t cap);
sp_Bigint *sp_bigint_new_double(double d);

static void pk_ber_int(int64_t sv, char **buf, size_t *len, size_t *cap) {
  if (sv < 0) { free(*buf); sp_raise_cls("ArgumentError", "can't compress negative numbers"); }
  uint64_t v = (uint64_t)sv;
  unsigned char tmp[10]; int ti = 0;
  tmp[ti++] = (unsigned char)(v & 0x7F); v >>= 7;
  while (v > 0) { tmp[ti++] = (unsigned char)((v & 0x7F) | 0x80); v >>= 7; }
  pk_reserve_add(buf, cap, *len, (size_t)ti);
  char *dst = *buf + *len;
  for (int j = ti - 1; j >= 0; j--) *dst++ = (char)tmp[j];
  *len += (size_t)ti;
}

/* BER has no fixed width. Read the existing magnitude serialization in
   seven-bit groups, then reverse just this element's bytes. Unlike the
   fixed-width directives, w must not narrow a Bignum modulo 2^64. */
static void pk_ber_bigint(sp_Bigint *b, char **buf, size_t *len, size_t *cap) {
  if (sp_bigint_sign(b) < 0) { free(*buf); sp_raise_cls("ArgumentError", "can't compress negative numbers"); }
  size_t n = sp_bigint_byte_len(b);
  unsigned char *bytes = (unsigned char *)malloc(n ? n : 1);
  if (!bytes) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  n = sp_bigint_to_le_bytes(b, bytes, n);
  size_t start = *len;
  unsigned int v = 0, bits = 0;
  for (size_t i = 0; i < n; i++) {
    v |= (unsigned int)bytes[i] << bits;
    bits += 8;
    while (bits >= 7) {
      char digit = (char)((v & 0x7F) | 0x80);
      pk_append(buf, len, cap, &digit, 1);
      v >>= 7;
      bits -= 7;
    }
  }
  if (v || *len == start) {
    char digit = (char)(v | 0x80);
    pk_append(buf, len, cap, &digit, 1);
  }
  free(bytes);
  while (*len > start + 1 && (unsigned char)(*buf)[*len - 1] == 0x80) (*len)--;
  (*buf)[start] &= 0x7F;
  for (size_t i = start, j = *len - 1; i < j; i++, j--) {
    char t = (*buf)[i]; (*buf)[i] = (*buf)[j]; (*buf)[j] = t;
  }
}

static void pk_ber_poly(sp_RbVal v, char **buf, size_t *len, size_t *cap) {
  if (v.tag == SP_TAG_BIGINT) {
    pk_ber_bigint((sp_Bigint *)v.v.p, buf, len, cap);
    return;
  }
  if (v.tag == SP_TAG_FLT && isfinite(v.v.f) &&
      (v.v.f >= 9223372036854775808.0 || v.v.f < -9223372036854775808.0)) {
    pk_ber_bigint(sp_bigint_new_double(v.v.f), buf, len, cap);
    return;
  }
  pk_ber_int(pk_poly_to_int(v, *buf), buf, len, cap);
}

/* Keep the ordinary loop's inlined conversion with a second packing entry. */
/* An element of a Float directive, as CRuby's rb_to_float takes it: a
   number (a Bignum, a Rational, a Numeric of the program's own by its #to_f,
   sp_num_to_f), and anything else (a String, true, a Symbol, an Object) the
   TypeError "can't convert X into Float". */
sp_float sp_num_to_f(sp_RbVal v);   /* lib/sp_poly_cold.c */
static SP_NOINLINE double pk_poly_to_flt_slow(sp_RbVal v, char *buf) {
  if (!sp_rbval_is_string(v) && (v.tag == SP_TAG_BIGINT || (v.tag == SP_TAG_OBJ && v.v.p)))
    return sp_num_to_f(v);
  free(buf);
  sp_raise_cls("TypeError", sp_sprintf("can't convert %s into Float",
                                       sp_rbval_is_string(v) ? "String" : pk_val_name(v)));
  return 0.0;
}
static inline double pk_poly_to_flt(sp_RbVal v, char *buf) {
  switch (v.tag) {
    case SP_TAG_FLT:  return v.v.f;
    case SP_TAG_INT:  return (double)v.v.i;
    default:          return pk_poly_to_flt_slow(v, buf);
  }
}

const char *sp_poly_class_name(sp_RbVal v);   /* lib/sp_poly_cold.c */

/* The value a conversion TypeError names: nil, true and false by
   themselves, anything else by its class. */
static const char *pk_conv_name(sp_RbVal v) {
  if (v.tag == SP_TAG_NIL) return "nil";
  if (v.tag == SP_TAG_BOOL) return v.v.b ? "true" : "false";
  return sp_poly_class_name(v);
}

/* The bytes one element gives a String directive, as CRuby's pack reads
   them. M takes any value's #to_s (rb_obj_as_string; nil's is ""). The
   others take a String, or a user object's #to_str (StringValue); nil is no
   bytes for a A Z B b H h, which pad it, where m and u have no nil arm.
   Anything else is CRuby's TypeError ("no implicit conversion of Integer
   into String"): the element read as no bytes, so `[1].pack("a*")`
   answered "" and `[1].pack("a")` a NUL. A shared String handle in a poly
   Array is its live bytes; it too read as none. */
static const char *pk_str_elem_bytes(char spec, sp_RbVal v, size_t *n, char *buf) {
  *n = 0;
  if (v.tag == SP_TAG_OBJ && v.cls_id == SP_BUILTIN_STRBUF && v.v.p) {
    sp_String *h = (sp_String *)v.v.p;
    if (!h->data) return "";
    *n = (size_t)h->len;
    return h->data;
  }
  if (spec == 'M') {
    const char *s = v.tag == SP_TAG_NIL ? ""
                  : v.tag == SP_TAG_INT ? sp_int_to_s(v.v.i)
                  : v.tag == SP_TAG_FLT ? sp_float_to_s(v.v.f)
                  : sp_poly_to_s_fn ? sp_poly_to_s_fn(v) : "";
    *n = s ? strlen(s) : 0;
    return s ? s : "";
  }
  if (v.tag == SP_TAG_NIL && spec != 'm' && spec != 'u') return "";
  if (v.tag == SP_TAG_OBJ && v.cls_id >= 0 && v.v.p && sp_obj_to_str_fn) {
    SP_GC_ROOT_RBVAL(v);   /* across the user #to_str */
    const char *r = sp_String_cstr_nil(sp_obj_to_str_handle((int)v.cls_id, v.v.p));
    if (r) { *n = sp_str_byte_len(r); return r; }
  }
  free(buf);
  sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", pk_conv_name(v)));
  return "";
}

/* ---------- Base64 (`m`) and quoted-printable (`M`) encoders ---------- */

/* Standard Base64 (RFC 4648 §4): `+/` alphabet, `=` padding. Encodes one
   run of `n` input bytes directly into pre-reserved `dst` (ceil(n/3)*4 bytes)
   and returns the advanced pointer. */
static char *pk_b64_write_chunk(char *dst, const unsigned char *s, size_t n) {
  static const char B64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t i = 0;
  for (; i + 3 <= n; i += 3) {
    uint32_t v = ((uint32_t)s[i] << 16) | ((uint32_t)s[i + 1] << 8) | s[i + 2];
    dst[0] = B64[(v >> 18) & 63];
    dst[1] = B64[(v >> 12) & 63];
    dst[2] = B64[(v >> 6) & 63];
    dst[3] = B64[v & 63];
    dst += 4;
  }
  size_t rem = n - i;
  if (rem == 1) {
    uint32_t v = (uint32_t)s[i] << 16;
    dst[0] = B64[(v >> 18) & 63];
    dst[1] = B64[(v >> 12) & 63];
    dst[2] = '=';
    dst[3] = '=';
    dst += 4;
  }
  else if (rem == 2) {
    uint32_t v = ((uint32_t)s[i] << 16) | ((uint32_t)s[i + 1] << 8);
    dst[0] = B64[(v >> 18) & 63];
    dst[1] = B64[(v >> 12) & 63];
    dst[2] = B64[(v >> 6) & 63];
    dst[3] = '=';
    dst += 4;
  }
  return dst;
}

/* `m` directive, matching CRuby pack.c: count 0 (`m0`) = one unbroken base64
   string, no trailing newline; a bare `m` (count 1) or `m1`/`m2` wraps every
   45 input bytes; `mN` (N>=3) wraps every N/3*3 bytes. Each wrapped line, and
   the final one, ends with `\n`. An empty input yields the empty string. */
static void pk_emit_base64(char **buf, size_t *len, size_t *cap,
                           const unsigned char *s, size_t sl, int64_t count) {
  if (sl == 0) return;
  size_t groups = sl / 3 + (sl % 3 ? 1 : 0);
  if (groups > SIZE_MAX / 4) { free(*buf); sp_oom_die(); }
  size_t out_n = groups * 4;
  if (count == 0) {
    pk_reserve_add(buf, cap, *len, out_n);
    char *dst = pk_b64_write_chunk(*buf + *len, s, sl);
    *len = (size_t)(dst - *buf);
    return;
  }
  size_t chunk;
  if (count <= 2) {
    chunk = 45;
  } else {
    uint64_t c = (uint64_t)(count / 3) * 3;
    chunk = (c > SIZE_MAX) ? SIZE_MAX - (SIZE_MAX % 3) : (size_t)c;
  }
  if (chunk < 3) chunk = 45;
  size_t lines = (sl - 1) / chunk + 1;
  if (lines > SIZE_MAX - out_n) { free(*buf); sp_oom_die(); }
  pk_reserve_add(buf, cap, *len, out_n + lines);
  char *dst = *buf + *len;
  for (size_t off = 0; off < sl; ) {
    size_t n = (sl - off < chunk) ? (sl - off) : chunk;
    dst = pk_b64_write_chunk(dst, s + off, n);
    *dst++ = '\n';
    off += n;
  }
  *len = (size_t)(dst - *buf);
}

/* `M` directive (quoted-printable), faithful to CRuby pack.c qpencode: a bare
   `M` (count 1) or `M0`/`M1` uses a 72-char soft-wrap; `MN` wraps at N. */
static void pk_emit_qp(char **buf, size_t *len, size_t *cap,
                       const unsigned char *s, size_t sl, int64_t count) {
  static const char HEX[] = "0123456789ABCDEF";
  int64_t line = (count <= 1) ? 72 : count;
  long n = 0;
  int prev = -1;
  for (size_t k = 0; k < sl; k++) {
    unsigned char ch = s[k];
    if (ch > 126 || (ch < 32 && ch != '\n' && ch != '\t') || ch == '=') {
      char o[3] = { '=', HEX[ch >> 4], HEX[ch & 0x0f] };
      pk_append(buf, len, cap, o, 3); n += 3; prev = -1;
    }
    else if (ch == '\n') {
      if (prev == ' ' || prev == '\t') { char e[2] = { '=', '\n' }; pk_append(buf, len, cap, e, 2); }
      pk_append(buf, len, cap, "\n", 1); n = 0; prev = ch;
    }
    else {
      pk_append(buf, len, cap, (const char *)&ch, 1); n++; prev = ch;
    }
    if (n > line) { char e[2] = { '=', '\n' }; pk_append(buf, len, cap, e, 2); n = 0; prev = '\n'; }
  }
  if (n > 0) { char e[2] = { '=', '\n' }; pk_append(buf, len, cap, e, 2); }
}

/* Shared m/M dispatch for the string-directive branch of both pack paths. */
static void pk_str_directive(char spec, int64_t count, const char *s, size_t sl,
                             char **buf, size_t *len, size_t *cap) {
  if (spec == 'm') pk_emit_base64(buf, len, cap, (const unsigned char *)s, sl, count);
  else             pk_emit_qp(buf, len, cap, (const unsigned char *)s, sl, count);
}

/* CRuby's nibble of any byte for H/h pack: an ASCII letter's low bits plus 9
   (mod 16), any other byte's low four bits. */
static const uint8_t pk_nib_tab[256] = {
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0, 10, 11, 12, 13, 14, 15,  0,  1,  2,  3,  4,  5,  6,  7,  8,
   9, 10, 11, 12, 13, 14, 15,  0,  1,  2,  3, 11, 12, 13, 14, 15,
   0, 10, 11, 12, 13, 14, 15,  0,  1,  2,  3,  4,  5,  6,  7,  8,
   9, 10, 11, 12, 13, 14, 15,  0,  1,  2,  3, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
   0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15
};

/* Pack a string element under a byte-producing directive: H/h (hex nibbles),
   B/b (bit string), u (uuencode). Shared by the typed-array and poly-array pack
   entry points. `sl` is the source byte length; `count` (< 0 means `*`) is a
   nibble/bit count for H/h/B/b and unused for u. */
static void pk_str_bytes_directive(char spec, int64_t count, const char *s, size_t sl,
                                   char **buf, size_t *len, size_t *cap) {
  if (spec == 'H' || spec == 'h') {
    if (count >= 0 && (uint64_t)count > SIZE_MAX) { free(*buf); sp_oom_die(); }
    size_t n = (count < 0) ? sl : (size_t)count;
    size_t out_n = (n / 2) + (n & 1);
    if (out_n == 0) return;
    pk_reserve_add(buf, cap, *len, out_n);
    char *dst = *buf + *len;
    size_t have = (n < sl) ? n : sl;
    size_t pairs = have / 2;
    const unsigned char *us = (const unsigned char *)s;
    if (spec == 'H') {
      for (size_t i = 0; i < pairs; i++)
        dst[i] = (char)((pk_nib_tab[us[2 * i]] << 4) | pk_nib_tab[us[2 * i + 1]]);
      if (have & 1) dst[pairs] = (char)(pk_nib_tab[us[have - 1]] << 4);
    } else {
      for (size_t i = 0; i < pairs; i++)
        dst[i] = (char)((pk_nib_tab[us[2 * i + 1]] << 4) | pk_nib_tab[us[2 * i]]);
      if (have & 1) dst[pairs] = (char)pk_nib_tab[us[have - 1]];
    }
    size_t written = pairs + (have & 1);
    if (written < out_n) memset(dst + written, 0, out_n - written);
    *len += out_n;
  }
  else if (spec == 'B' || spec == 'b') {
    if (count >= 0 && (uint64_t)count > SIZE_MAX) { free(*buf); sp_oom_die(); }
    size_t n = (count < 0) ? sl : (size_t)count;
    size_t out_n = (n / 8) + ((n & 7) ? 1 : 0);
    if (out_n == 0) return;
    pk_reserve_add(buf, cap, *len, out_n);
    char *dst = *buf + *len;
    size_t have = (n < sl) ? n : sl;
    size_t full_bytes = have / 8;
    if (spec == 'B') {
      for (size_t bi = 0; bi < full_bytes; bi++) {
        const char *q = s + bi * 8;
        dst[bi] = (char)(
          ((q[0] & 1) << 7) | ((q[1] & 1) << 6) | ((q[2] & 1) << 5) | ((q[3] & 1) << 4) |
          ((q[4] & 1) << 3) | ((q[5] & 1) << 2) | ((q[6] & 1) << 1) |  (q[7] & 1));
      }
    } else {
      for (size_t bi = 0; bi < full_bytes; bi++) {
        const char *q = s + bi * 8;
        dst[bi] = (char)(
           (q[0] & 1)       | ((q[1] & 1) << 1) | ((q[2] & 1) << 2) | ((q[3] & 1) << 3) |
          ((q[4] & 1) << 4) | ((q[5] & 1) << 5) | ((q[6] & 1) << 6) | ((q[7] & 1) << 7));
      }
    }
    size_t rem = have & 7;
    size_t written = full_bytes;
    if (rem) {
      const char *q = s + full_bytes * 8;
      unsigned char byte = 0;
      if (spec == 'B') {
        for (size_t j = 0; j < rem; j++) byte |= (unsigned char)((q[j] & 1) << (7 - j));
      } else {
        for (size_t j = 0; j < rem; j++) byte |= (unsigned char)((q[j] & 1) << j);
      }
      dst[written++] = (char)byte;
    }
    if (written < out_n) memset(dst + written, 0, out_n - written);
    *len += out_n;
  }
  else if (spec == 'u') {
    if (sl == 0) return;
    static const char UU[] =
      "`!\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_";
    size_t groups = sl / 3 + (sl % 3 ? 1 : 0);
    size_t lines = (sl - 1) / 45 + 1;
    if (groups > SIZE_MAX / 4 || lines > (SIZE_MAX - groups * 4) / 2) {
      free(*buf);
      sp_oom_die();
    }
    size_t out_n = groups * 4 + lines * 2;
    pk_reserve_add(buf, cap, *len, out_n);
    char *dst = *buf + *len;
    size_t pos = 0;
    while (pos < sl) {
      size_t ll = sl - pos;
      if (ll > 45) ll = 45;
      *dst++ = (char)(ll + 0x20);
      const unsigned char *p = (const unsigned char *)(s + pos);
      size_t i = 0;
      for (; i + 3 <= ll; i += 3) {
        uint32_t v = ((uint32_t)p[i] << 16) | ((uint32_t)p[i + 1] << 8) | p[i + 2];
        dst[0] = UU[(v >> 18) & 63];
        dst[1] = UU[(v >> 12) & 63];
        dst[2] = UU[(v >> 6) & 63];
        dst[3] = UU[v & 63];
        dst += 4;
      }
      if (i < ll) {
        unsigned char b0 = p[i];
        unsigned char b1 = (i + 1 < ll) ? p[i + 1] : 0;
        uint32_t v = ((uint32_t)b0 << 16) | ((uint32_t)b1 << 8);
        dst[0] = UU[(v >> 18) & 63];
        dst[1] = UU[(v >> 12) & 63];
        dst[2] = UU[(v >> 6) & 63];
        dst[3] = UU[0];
        dst += 4;
      }
      *dst++ = '\n';
      pos += ll;
    }
    *len = (size_t)(dst - *buf);
  }
}


static SP_NORETURN void pk_too_few(char *buf) {
  free(buf);
  sp_raise_cls("ArgumentError", "too few arguments");
}

/* The String directives: each takes one element, its count a width. */
static int pk_is_str_spec(char spec) {
  return spec && strchr("aAZmMuHhBb", spec) != NULL;
}

/* One String directive over element `e` (`have` 0: the elements ran out,
   which raises), used by pk_pack_run so a typed Array's element converts
   as a poly one's does. Even a zero byte count consumes one element. */
static void pk_str_spec(char spec, int64_t count, sp_RbVal e, int have,
                        char **buf, size_t *len, size_t *cap) {
  size_t sl = 0;
  if (!have) pk_too_few(*buf);
  const char *s = pk_str_elem_bytes(spec, e, &sl, *buf);
  if (spec == 'a' || spec == 'A' || spec == 'Z') {
    if (count >= 0 && (uint64_t)count > SIZE_MAX) { free(*buf); sp_oom_die(); }
    size_t want = (count < 0) ? sl : (size_t)count;
    if (spec == 'Z' && count < 0) {
      if (sl > SIZE_MAX - 1) { free(*buf); sp_oom_die(); }
      want = sl + 1;
    }
    size_t take = sl < want ? sl : want;
    pk_reserve_add(buf, cap, *len, want);
    if (take) memcpy(*buf + *len, s, take);
    if (take < want) memset(*buf + *len + take, (spec == 'A') ? ' ' : 0, want - take);
    *len += want;
  }
  else if (spec == 'm' || spec == 'M') pk_str_directive(spec, count, s, sl, buf, len, cap);
  else pk_str_bytes_directive(spec, count, s, sl, buf, len, cap);
}

/* ---------- Pack entry points ---------- */

/* X backs the output up; @ pads with NUL to (or truncates to) an absolute
   length. Both were dropped, so the packed bytes came out shifted (#3553).
   Used by pk_pack_run. Returns 1 when it handled the directive (caller
   should `continue`), 0 for any other spec. A star counts zero for X, @
   and x; none of them consumes an array element. */
static inline int pk_cursor_directive(char spec, int64_t count, char **buf, size_t *len, size_t *cap) {
  if (spec == 'X') {
    if (count > 0) {
      if ((uint64_t)count > *len) { free(*buf); sp_raise_cls("ArgumentError", "X outside of string"); }
      *len -= (size_t)count;
    }
    return 1;
  }
  if (spec == '@') {
    if (count <= 0) {
      *len = 0;
      return 1;
    }
    if ((uint64_t)count > SIZE_MAX) { free(*buf); sp_oom_die(); }
    size_t abs = (size_t)count;
    if (abs <= *len) *len = abs;
    else {
      pk_reserve(buf, cap, abs);
      memset(*buf + *len, 0, abs - *len);
      *len = abs;
    }
    return 1;
  }
  if (spec == 'x') {
    if (count > 0) {
      if ((uint64_t)count > SIZE_MAX) { free(*buf); sp_oom_die(); }
      size_t n = (size_t)count;
      pk_reserve_add(buf, cap, *len, n);
      memset(*buf + *len, 0, n);
      *len += n;
    }
    return 1;
  }
  return 0;
}

/* A typed array's nil element (its bit in the array's bitmap) converts to
   neither number: CRuby raises the conversion's TypeError. */
static int pk_int_directive_consumes(char spec) {
  return spec && strchr("CcnNvVsSlLqQiIjJU", spec) != NULL;   /* the ones pk_int_directive packs */
}
static SP_NOINLINE SP_COLD int64_t pk_missing_int(char spec, char *buf) {
  if (pk_int_directive_consumes(spec)) pk_too_few(buf);
  return 0;
}
static SP_NORETURN void pk_nil_elem(int flt, char *buf) {
  free(buf);
  sp_raise_cls("TypeError", flt ? "can't convert nil into Float" : "no implicit conversion of nil into Integer");
}

/* CRuby's pack result encoding: a template of U directives (m, M and u
   alongside them too) answers UTF-8 text, and any other directive makes the
   bytes ASCII-8BIT -- so [233].pack("U") is "\u00e9", one character, where it
   was marked binary and read as two bytes. */
static int pk_fmt_utf8(const char *fmt) {
  int u = 0;
  for (const char *q = fmt; q && *q; q++) {
    char d = *q;
    if (d == '#') { while (q[1] && q[1] != '\n') q++; continue; }   /* (a comment's letters are no directive) */
    if (d == ' ' || d == '\t' || d == '\n' || d == '*' || d == '_' || d == '!' ||
        d == '<' || d == '>' || (d >= '0' && d <= '9')) continue;
    if (d == 'U') u = 1;
    else if (d != 'm' && d != 'M' && d != 'u') return 0;
  }
  return u;
}

/* p: a count of elements, each a String's address (nil's NULL), a
   pointer-sized J as CRuby packs it; P: one, its count the length of what
   it points to (#9349). A boxed element wrote nothing. */
static void pk_ptr_poly(char spec, int64_t count, sp_PolyArray *arr, sp_int *idx, char **buf, size_t *len,
                        size_t *cap) {
  int64_t n = spec == 'P' ? (count == 0 ? 0 : 1) : count < 0 ? arr->len - *idx : count;
  for (int64_t k = 0; k < n; k++) {
    if (*idx >= arr->len) pk_too_few(*buf);
    sp_RbVal e = arr->data[(*idx)++];
    if (!sp_rbval_is_string(e) && e.tag != SP_TAG_NIL) {
      free(*buf);
      sp_raise_cls("TypeError", sp_sprintf("no implicit conversion of %s into String", pk_conv_name(e)));
    }
    pk_int_directive('J', (int64_t)(intptr_t)sp_rbval_string_bytes(e), pk_host_big(), buf, len, cap);
  }
}

/* A pack directive CRuby does not know is its ArgumentError, "unknown pack
   directive 'y' in 'y'" (a NUL or another unprintable byte as \xNN, the
   format quoted as inspect quotes it); `%`, once a checksum, is "% is not
   supported". The directive was skipped, and a NUL ended the format. */
static void pk_check_directive(char spec, const char *fmt, size_t flen, char *buf) {
  if (spec && strchr("aAZBbHhMmPpUuwXx@cCsSlLqQjJiInNvVdDfFeEgG", spec)) return;
  free(buf);
  if (spec == '%') sp_raise_cls("ArgumentError", "% is not supported");
  unsigned char t = (unsigned char)spec;
  const char *q = sp_str_quote_unprintable(fmt, flen, sp_str_is_binary(fmt));
  SP_GC_ROOT_STR(q);
  if (t >= 0x20 && t < 0x7f)
    sp_raise_cls("ArgumentError", sp_sprintf("unknown pack directive '%c' in '%s'", spec, q));
  sp_raise_cls("ArgumentError", sp_sprintf("unknown pack directive '\\x%02x' in '%s'", t, q));
}

typedef enum { PK_SRC_INT, PK_SRC_FLT, PK_SRC_POLY, PK_SRC_STR } PkSrcKind;

static inline sp_int pk_src_len(PkSrcKind kind, const void *arr) {
  switch (kind) {
    case PK_SRC_INT:  return ((const sp_IntArray *)arr)->len;
    case PK_SRC_FLT:  return ((const sp_FloatArray *)arr)->len;
    case PK_SRC_POLY: return ((const sp_PolyArray *)arr)->len;
    case PK_SRC_STR:  return ((const sp_StrArray *)arr)->len;
  }
  return 0;
}

static sp_RbVal pk_src_str_elem(PkSrcKind kind, void *arr, sp_int idx, int have) {
  switch (kind) {
    case PK_SRC_INT:  return have ? sp_IntArray_box_elem((sp_IntArray *)arr, idx) : sp_box_int(0);
    case PK_SRC_FLT:  return have ? sp_FloatArray_box_elem((sp_FloatArray *)arr, idx) : sp_box_float(0.0);
    case PK_SRC_POLY: return have ? ((sp_PolyArray *)arr)->data[idx] : sp_box_nil();
    case PK_SRC_STR:  return SP_SEBOX(have ? sp_StrArray_get_e((sp_StrArray *)arr, idx) : NULL);
  }
  return sp_box_nil();
}

static const char *pk_pack_run(PkSrcKind kind, void *arr, const char *fmt, const char *initial) {
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack");
  if (!fmt) return sp_str_empty;
  SP_GC_ROOT(arr);
  SP_GC_ROOT_STR(fmt);
  SP_GC_ROOT_STR(initial);
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) sp_oom_die();
  size_t len = 0;
  if (initial) pk_append(&buf, &len, &cap, initial, sp_str_byte_len(initial));
  sp_int idx = 0;
  const char *p = fmt;
  const char *pend = fmt + sp_str_byte_len(fmt);   /* a NUL in the format is a directive, not its end */
  while (p < pend) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (p < pend && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    pk_check_directive(spec, fmt, (size_t)(pend - fmt), buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a/A/Z, m/M, H/h, B/b, u: consume one element, converted as CRuby
       converts it (pk_str_elem_bytes) */
    if (pk_is_str_spec(spec)) {
      int have = idx < pk_src_len(kind, arr);
      pk_str_spec(spec, count, pk_src_str_elem(kind, arr, idx, have), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    if (kind == PK_SRC_STR) {
      sp_StrArray *sa = (sp_StrArray *)arr;
      if (count == 0 || (count < 0 && idx == sa->len)) continue;
      /* `p` takes a count of elements, each its string's address, a
         pointer-sized J as CRuby packs it (nil, NULL); `P`'s count is the
         length of the one structure it points to (#9349) */
      if (spec == 'p') {
        int64_t n = count < 0 ? sa->len - idx : count;
        for (int64_t k = 0; k < n; k++) {
          if (idx >= sa->len) pk_too_few(buf);
          pk_int_directive('J', (int64_t)(intptr_t)sp_StrArray_get(sa, idx), pk_host_big(), &buf, &len, &cap);
          idx++;
        }
        continue;
      }
      if (idx >= sa->len) pk_too_few(buf);
      const char *elem = sp_StrArray_get(sa, idx);
      int is_nil = (sp_StrArray_get_e(sa, idx) == NULL);
      idx++;
      if (spec == 'P') {
        pk_int_directive('J', (int64_t)(intptr_t)elem, pk_host_big(), &buf, &len, &cap);
      } else if (pk_is_flt_spec(spec)) {
        free(buf);
        sp_raise_cls("TypeError", is_nil ? "can't convert nil into Float" : "can't convert String into Float");
      } else if (strchr("cCsSlLqQnNvVjJiIUw", spec)) {
        free(buf);
        sp_raise_cls("TypeError", is_nil ? "no implicit conversion of nil into Integer"
                                         : "no implicit conversion of String into Integer");
      }
      continue;
    }
    /* w: BER-compressed integers (base-128, high bit = continuation). */
    if (spec == 'w') {
      int64_t wc = count < 0 ? pk_src_len(kind, arr) - idx : count;
      for (int64_t k = 0; k < wc; k++) {
        if (kind == PK_SRC_INT) {
          sp_IntArray *ia = (sp_IntArray *)arr;
          if (idx < ia->len && sp_IntArray_elem_nil(ia, idx)) pk_nil_elem(0, buf);
          int64_t sv = (idx < ia->len) ? ia->data[ia->start + idx] : (pk_too_few(buf), 0);
          idx++;
          pk_ber_int(sv, &buf, &len, &cap);
        } else if (kind == PK_SRC_FLT) {
          sp_FloatArray *fa = (sp_FloatArray *)arr;
          if (idx >= fa->len) pk_too_few(buf);
          if (sp_FloatArray_elem_nil(fa, idx)) pk_nil_elem(0, buf);
          pk_ber_poly(sp_box_float(fa->data[idx++]), &buf, &len, &cap);
        } else {
          sp_PolyArray *pa = (sp_PolyArray *)arr;
          if (idx >= pa->len) pk_too_few(buf);
          pk_ber_poly(pa->data[idx++], &buf, &len, &cap);
        }
      }
      continue;
    }
    if (kind == PK_SRC_POLY && (spec == 'p' || spec == 'P')) {
      pk_ptr_poly(spec, count, (sp_PolyArray *)arr, &idx, &buf, &len, &cap);
      continue;
    }
    if (count < 0) count = pk_src_len(kind, arr) - idx;
    if (count <= 0) continue;
    sp_int src_len = pk_src_len(kind, arr);
    int64_t rem = idx < src_len ? (int64_t)(src_len - idx) : 0;
    int64_t avail = count < rem ? count : rem;
    if (pk_is_flt_spec(spec)) {
      size_t esize = pk_fixed_flt_size(spec);
      if (avail > 0) {
        if ((uint64_t)avail > SIZE_MAX / esize) { free(buf); sp_oom_die(); }
        pk_reserve_add(&buf, &cap, len, (size_t)avail * esize);
      }
      if (kind == PK_SRC_FLT && SP_LIKELY(!((sp_FloatArray *)arr)->nilbits)) {
        const sp_float *src = ((sp_FloatArray *)arr)->data + idx;
        char *dst = buf + len;
        for (int64_t k = 0; k < avail; k++, dst += esize) pk_put_fixed_flt(spec, src[k], dst);
        idx += (sp_int)avail;
        len += (size_t)avail * esize;
        if (avail < count) pk_too_few(buf);
      } else if (kind == PK_SRC_INT && SP_LIKELY(!((sp_IntArray *)arr)->nilbits)) {
        sp_IntArray *ia = (sp_IntArray *)arr;
        const sp_int *src = ia->data + ia->start + idx;
        char *dst = buf + len;
        for (int64_t k = 0; k < avail; k++, dst += esize) pk_put_fixed_flt(spec, (double)src[k], dst);
        idx += (sp_int)avail;
        len += (size_t)avail * esize;
        if (avail < count) pk_too_few(buf);
      } else {
        for (int64_t k = 0; k < count; k++) {
          double dv;
          if (kind == PK_SRC_INT) {
            sp_IntArray *ia = (sp_IntArray *)arr;
            if (idx < ia->len && sp_IntArray_elem_nil(ia, idx)) pk_nil_elem(1, buf);
            dv = (idx < ia->len) ? (double)ia->data[ia->start + idx] : (pk_too_few(buf), 0.0);
          } else if (kind == PK_SRC_FLT) {
            sp_FloatArray *fa = (sp_FloatArray *)arr;
            dv = (idx < fa->len) ? fa->data[idx] : (pk_too_few(buf), 0.0);
            if (idx < fa->len && sp_FloatArray_elem_nil(fa, idx)) pk_nil_elem(1, buf);
          } else {
            sp_PolyArray *pa = (sp_PolyArray *)arr;
            if (idx >= pa->len) pk_too_few(buf);
            if (pa->data[idx].tag == SP_TAG_NIL) pk_nil_elem(1, buf);
            dv = pk_poly_to_flt(pa->data[idx], buf);
          }
          idx++;
          pk_reserve_add(&buf, &cap, len, esize);
          pk_put_fixed_flt(spec, dv, buf + len);
          len += esize;
        }
      }
      continue;
    }
    size_t esize = pk_fixed_int_size(spec);
    if (esize > 0) {
      if (avail > 0) {
        if ((uint64_t)avail > SIZE_MAX / esize) { free(buf); sp_oom_die(); }
        pk_reserve_add(&buf, &cap, len, (size_t)avail * esize);
      }
      if (kind == PK_SRC_INT && SP_LIKELY(!((sp_IntArray *)arr)->nilbits)) {
        sp_IntArray *ia = (sp_IntArray *)arr;
        const sp_int *src = ia->data + ia->start + idx;
        char *dst = buf + len;
        switch (spec) {
          case 'C': case 'c':
            for (int64_t k = 0; k < avail; k++) dst[k] = (char)(src[k] & 0xff);
            break;
          case 'n':
            for (int64_t k = 0; k < avail; k++, dst += 2) {
              uint16_t v = (uint16_t)src[k];
              dst[0] = (char)(v >> 8); dst[1] = (char)v;
            }
            break;
          case 'v':
            for (int64_t k = 0; k < avail; k++, dst += 2) {
              uint16_t v = (uint16_t)src[k];
              dst[0] = (char)v; dst[1] = (char)(v >> 8);
            }
            break;
          case 'N':
            for (int64_t k = 0; k < avail; k++, dst += 4) {
              uint32_t v = (uint32_t)src[k];
              dst[0] = (char)(v >> 24); dst[1] = (char)(v >> 16);
              dst[2] = (char)(v >> 8);  dst[3] = (char)v;
            }
            break;
          case 'V':
            for (int64_t k = 0; k < avail; k++, dst += 4) {
              uint32_t v = (uint32_t)src[k];
              dst[0] = (char)v;         dst[1] = (char)(v >> 8);
              dst[2] = (char)(v >> 16); dst[3] = (char)(v >> 24);
            }
            break;
          case 's': case 'S':
            if (big) {
              for (int64_t k = 0; k < avail; k++, dst += 2) {
                uint16_t v = (uint16_t)src[k];
                dst[0] = (char)(v >> 8); dst[1] = (char)v;
              }
            } else {
              for (int64_t k = 0; k < avail; k++, dst += 2) {
                uint16_t v = (uint16_t)src[k];
                dst[0] = (char)v; dst[1] = (char)(v >> 8);
              }
            }
            break;
          case 'l': case 'L':
            if (big) {
              for (int64_t k = 0; k < avail; k++, dst += 4) {
                uint32_t v = (uint32_t)src[k];
                dst[0] = (char)(v >> 24); dst[1] = (char)(v >> 16);
                dst[2] = (char)(v >> 8);  dst[3] = (char)v;
              }
            } else {
              for (int64_t k = 0; k < avail; k++, dst += 4) {
                uint32_t v = (uint32_t)src[k];
                dst[0] = (char)v;         dst[1] = (char)(v >> 8);
                dst[2] = (char)(v >> 16); dst[3] = (char)(v >> 24);
              }
            }
            break;
          case 'q': case 'Q':
            for (int64_t k = 0; k < avail; k++, dst += 8)
              pk_put_int(dst, (int64_t)src[k], 8, big);
            break;
          default:
            for (int64_t k = 0; k < avail; k++, dst += esize)
              pk_put_fixed_int(spec, (int64_t)src[k], big, dst);
            break;
        }
        idx += (sp_int)avail;
        len += (size_t)avail * esize;
        if (avail < count) pk_too_few(buf);
      } else if (kind == PK_SRC_POLY) {
        for (int64_t k = 0; k < count; k++) {
          sp_PolyArray *pa = (sp_PolyArray *)arr;
          if (idx >= pa->len) pk_too_few(buf);
          sp_RbVal ev = pa->data[idx++];
          int64_t v = SP_LIKELY(ev.tag == SP_TAG_INT) ? (int64_t)ev.v.i : pk_poly_to_int(ev, buf);
          pk_reserve_add(&buf, &cap, len, esize);
          pk_put_fixed_int(spec, v, big, buf + len);
          len += esize;
        }
      } else {
        for (int64_t k = 0; k < count; k++) {
          int64_t v;
          if (kind == PK_SRC_INT) {
            sp_IntArray *ia = (sp_IntArray *)arr;
            if (idx >= ia->len) pk_too_few(buf);
            if (sp_IntArray_elem_nil(ia, idx)) pk_nil_elem(0, buf);
            v = ia->data[ia->start + idx];
          } else {
            sp_FloatArray *fa = (sp_FloatArray *)arr;
            if (idx >= fa->len) pk_too_few(buf);
            if (sp_FloatArray_elem_nil(fa, idx)) pk_nil_elem(0, buf);
            v = pk_flt_to_int(fa->data[idx], buf);
          }
          idx++;
          pk_reserve_add(&buf, &cap, len, esize);
          pk_put_fixed_int(spec, v, big, buf + len);
          len += esize;
        }
      }
      continue;
    }
    if (spec == 'U' && avail > 0 && (uint64_t)avail <= SIZE_MAX) {
      pk_reserve_add(&buf, &cap, len, (size_t)avail);
    }
    for (int64_t k = 0; k < count; k++) {
      int64_t v;
      if (kind == PK_SRC_INT) {
        sp_IntArray *ia = (sp_IntArray *)arr;
        v = (idx < ia->len) ? ia->data[ia->start + idx] : pk_missing_int(spec, buf);
        if (idx < ia->len && sp_IntArray_elem_nil(ia, idx) && pk_int_directive_consumes(spec)) pk_nil_elem(0, buf);
      } else if (kind == PK_SRC_FLT) {
        sp_FloatArray *fa = (sp_FloatArray *)arr;
        if (idx < fa->len && sp_FloatArray_elem_nil(fa, idx) && pk_int_directive_consumes(spec)) pk_nil_elem(0, buf);
        v = (idx < fa->len)
            ? (spec == 'U' ? pk_flt_to_u(fa->data[idx], buf) : pk_flt_to_int(fa->data[idx], buf))
            : pk_missing_int(spec, buf);
      } else {
        sp_PolyArray *pa = (sp_PolyArray *)arr;
        v = pk_int_directive_consumes(spec)
            ? (idx < pa->len ? (spec == 'U' ? pk_poly_to_u(pa->data[idx], buf)
                                            : pk_poly_to_int(pa->data[idx], buf))
                             : (pk_too_few(buf), 0))
            : 0;
      }
      idx++;
      if (!pk_int_directive(spec, v, big, &buf, &len, &cap)) idx--;
    }
  }
  /* Hand back via GC-tracked sp_str_alloc so the main file's GC can free it.
     A supplied buffer keeps its encoding unless the template selects UTF-8. */
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  if (!pk_fmt_utf8(fmt) && (!initial || sp_str_is_binary(initial))) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
}

const char *sp_IntArray_pack(sp_IntArray *arr, const char *fmt) {
  return pk_pack_run(PK_SRC_INT, arr, fmt, NULL);
}

const char *sp_FloatArray_pack(sp_FloatArray *arr, const char *fmt) {
  return pk_pack_run(PK_SRC_FLT, arr, fmt, NULL);
}

const char *sp_PolyArray_pack(sp_PolyArray *arr, const char *fmt) {
  return pk_pack_run(PK_SRC_POLY, arr, fmt, NULL);
}

/* Keep ordinary packing on its original entry; only keyword calls seed it. */
const char *sp_PolyArray_pack_buffer(sp_PolyArray *arr, const char *fmt, const char *initial) {
  return pk_pack_run(PK_SRC_POLY, arr, fmt, initial);
}

const char *sp_StrArray_pack(sp_StrArray *arr, const char *fmt) {
  return pk_pack_run(PK_SRC_STR, arr, fmt, NULL);
}

/* ---------- Unpack entry point ---------- */

/* base64 sextet value for a byte, or -1 for a byte outside the alphabet: a
   table, as CRuby's b64_xtable */
static const int8_t uk_b64tab[256] = {
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 62, -1, -1, -1, 63,
  52, 53, 54, 55, 56, 57, 58, 59, 60, 61, -1, -1, -1, -1, -1, -1,
  -1,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
  15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, -1, -1, -1, -1, -1,
  -1, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
  41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};
static inline int uk_b64val(unsigned char ch) { return uk_b64tab[ch]; }
/* `m0`: strict RFC 4648, as CRuby's pack.c and the base64 package's
   b64_dec_strict: a length that is a multiple of 4, `=` only as the padding
   of the last block, and zero in the bits the padding drops */
static char *uk_b64_decode_rfc4648(const char *src, size_t n) {
  if (n % 4 != 0) sp_raise_cls("ArgumentError", "invalid base64");
  char *out = sp_str_alloc((n / 4) * 3);
  size_t o = 0;
  if (n > 0) {
    size_t i = 0;
    for (; i + 4 < n; i += 4) {
      int q0 = uk_b64val((unsigned char)src[i]);
      int q1 = uk_b64val((unsigned char)src[i + 1]);
      int q2 = uk_b64val((unsigned char)src[i + 2]);
      int q3 = uk_b64val((unsigned char)src[i + 3]);
      if (SP_UNLIKELY((q0 | q1 | q2 | q3) < 0))
        sp_raise_cls("ArgumentError", "invalid base64");
      uint32_t v = ((uint32_t)q0 << 18) | ((uint32_t)q1 << 12) | ((uint32_t)q2 << 6) | (uint32_t)q3;
      out[o]     = (char)(v >> 16);
      out[o + 1] = (char)(v >> 8);
      out[o + 2] = (char)v;
      o += 3;
    }
    int q[4], npad = 0;
    for (int k = 0; k < 4; k++) {
      unsigned char ch = (unsigned char)src[i + k];
      if (ch == '=') {
        if (k < 2) sp_raise_cls("ArgumentError", "invalid base64");
        npad++; q[k] = 0;
      }
      else {
        int val = uk_b64val(ch);
        if (npad || val < 0) sp_raise_cls("ArgumentError", "invalid base64");
        q[k] = val;
      }
    }
    if ((npad == 2 && (q[1] & 0xF)) || (npad == 1 && (q[2] & 0x3)))
      sp_raise_cls("ArgumentError", "invalid base64");
    out[o++] = (char)((q[0] << 2) | (q[1] >> 4));
    if (npad < 2) out[o++] = (char)((q[1] << 4) | (q[2] >> 2));
    if (npad < 1) out[o++] = (char)((q[2] << 6) | q[3]);
  }
  out[o] = 0; sp_str_set_len(out, o);
  return out;
}
/* Decode `n` base64 bytes from `src` into a fresh GC string (the `m` directive).
   Non-alphabet bytes (whitespace, newlines) are skipped; `=` ends the data. */
static char *uk_b64_decode(const char *src, size_t n) {
  size_t out_cap = (n / 4) * 3 + ((n % 4) > 1 ? (n % 4) - 1 : 0);
  char *out = sp_str_alloc(out_cap);
  size_t o = 0;
  int quad[4], qi = 0;
  for (size_t i = 0; i < n; ) {
    if (qi == 0) {
      while (i + 4 <= n) {
        int q0 = uk_b64val((unsigned char)src[i]);
        int q1 = uk_b64val((unsigned char)src[i + 1]);
        int q2 = uk_b64val((unsigned char)src[i + 2]);
        int q3 = uk_b64val((unsigned char)src[i + 3]);
        if (SP_UNLIKELY((q0 | q1 | q2 | q3) < 0)) break;
        uint32_t v = ((uint32_t)q0 << 18) | ((uint32_t)q1 << 12) | ((uint32_t)q2 << 6) | (uint32_t)q3;
        out[o]     = (char)(v >> 16);
        out[o + 1] = (char)(v >> 8);
        out[o + 2] = (char)v;
        o += 3;
        i += 4;
      }
      if (i >= n) break;
    }
    unsigned char ch = (unsigned char)src[i++];
    if (ch == '=') break;
    int val = uk_b64val(ch);
    if (val < 0) continue;
    quad[qi++] = val;
    if (qi == 4) {
      out[o++] = (char)((quad[0] << 2) | (quad[1] >> 4));
      out[o++] = (char)((quad[1] << 4) | (quad[2] >> 2));
      out[o++] = (char)((quad[2] << 6) | quad[3]);
      qi = 0;
    }
  }
  if (qi >= 2) {
    out[o++] = (char)((quad[0] << 2) | (quad[1] >> 4));
    if (qi >= 3) out[o++] = (char)((quad[1] << 4) | (quad[2] >> 2));
  }
  out[o] = 0; sp_str_set_len(out, o);
  return out;
}
/* Decode `n` quoted-printable bytes into a fresh GC string (the `M` directive):
   `=XX` is a hex byte, `=\n` (soft line break) is dropped, everything else is
   literal. */
static char *uk_qp_decode(const char *src, size_t n) {
  char *out = sp_str_alloc(n);
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)src[i];
    if (ch == '=' && i + 2 < n) {
      char h1 = src[i + 1], h2 = src[i + 2];
      int d1 = (h1 >= '0' && h1 <= '9') ? h1 - '0' : (h1 >= 'A' && h1 <= 'F') ? h1 - 'A' + 10
             : (h1 >= 'a' && h1 <= 'f') ? h1 - 'a' + 10 : -1;
      int d2 = (h2 >= '0' && h2 <= '9') ? h2 - '0' : (h2 >= 'A' && h2 <= 'F') ? h2 - 'A' + 10
             : (h2 >= 'a' && h2 <= 'f') ? h2 - 'a' + 10 : -1;
      if (d1 >= 0 && d2 >= 0) { out[o++] = (char)((d1 << 4) | d2); i += 2; continue; }
    }
    if (ch == '=' && i + 1 < n && (src[i + 1] == '\n')) { i += 1; continue; }
    if (ch == '=' && i + 2 < n && src[i + 1] == '\r' && src[i + 2] == '\n') { i += 2; continue; }
    out[o++] = (char)ch;
  }
  out[o] = 0; sp_str_set_len(out, o);
  return out;
}

/* unknown_directive in CRuby's pack.c */
static SP_NORETURN void uk_unknown_directive(char type, const char *fmt, size_t flen) {
  unsigned char t = (unsigned char)type;
  const char *q = sp_str_quote_unprintable(fmt, flen, sp_str_is_binary(fmt));
  SP_GC_ROOT_STR(q);
  if (t >= 0x20 && t < 0x7f)
    sp_raise_cls("ArgumentError", sp_sprintf("unknown unpack directive '%c' in '%s'", type, q));
  sp_raise_cls("ArgumentError", sp_sprintf("unknown unpack directive '\\x%02x' in '%s'", t, q));
}
/* One element of an integer directive, read from the bytes at u: the
   directive's value as a signed 64-bit quantity (`Q` and `J`, which
   need the unsigned range, are read by their caller). */
static inline int64_t uk_get_int_spec(char spec, const unsigned char *u, int big) {
  switch (spec) {
    case 'C': return u[0];
    case 'c': return (int8_t)u[0];
    case 'n': return ((int64_t)u[0] << 8) | u[1];
    case 'N': return ((int64_t)u[0] << 24) | ((int64_t)u[1] << 16) | ((int64_t)u[2] << 8) | u[3];
    case 'v': return ((int64_t)u[1] << 8) | u[0];
    case 'V': return ((int64_t)u[3] << 24) | ((int64_t)u[2] << 16) | ((int64_t)u[1] << 8) | u[0];
    case 's': return (int16_t)pk_get_int(u, 2, big);
    case 'S': return (uint16_t)pk_get_int(u, 2, big);
    case 'l': return (int32_t)pk_get_int(u, 4, big);
    case 'L': return (uint32_t)pk_get_int(u, 4, big);
    case 'q': return (int64_t)pk_get_int(u, 8, big);
    case 'i': return (int32_t)pk_get_int(u, 4, big);
    case 'I': return (uint32_t)pk_get_int(u, 4, big);
    case 'j': return (int64_t)(intptr_t)pk_get_int(u, (int)sizeof(intptr_t), big);
    default: return 0;
  }
}

/* Pre-reserve `add` slots in a freshly built unpack PolyArray, preserving
   geometric growth for repeated small directives while allocating once for
   bulk directives. sp_PolyArray_grow_to handles the inline-to-heap transition,
   finalizer installation, and GC byte accounting. */
static inline void uk_poly_reserve(sp_PolyArray *out, size_t add) {
  if (add == 0) return;
  if (add > (size_t)(SP_ARY_MAX_SIZE - out->len)) sp_oom_die();
  sp_int need = out->len + (sp_int)add;
  if (need > out->cap) {
    sp_int doubled = out->cap <= (SP_ARY_MAX_SIZE - 1) / 2 ? (out->cap * 2 + 1) : SP_ARY_MAX_SIZE;
    sp_PolyArray_grow_to(out, need > doubled ? need : doubled);
  }
}

static inline void uk_int_reserve(sp_IntArray *out, size_t add) {
  if (add == 0) return;
  if (add > (size_t)(SP_ARY_MAX_SIZE - out->len)) sp_oom_die();
  sp_int need = out->len + (sp_int)add;
  if (need > out->cap) {
    sp_int doubled = out->cap <= (SP_ARY_MAX_SIZE - 1) / 2 ? (out->cap * 2 + 1) : SP_ARY_MAX_SIZE;
    sp_IntArray_set_cap(out, need > doubled ? need : doubled);
  }
}

/* The UTF-8 character at str[*off] for `U`: its codepoint, with *off moved
   past it. */
static int64_t uk_utf8_cp(const char *str, size_t slen, size_t *off) {
  unsigned char b0 = (unsigned char)str[*off];
  int len = b0 < 0x80 ? 1 : (b0 >> 5) == 0x6 ? 2 : (b0 >> 4) == 0xE ? 3 : (b0 >> 3) == 0x1E ? 4 : 0;
  /* A lead byte with no valid length, or a truncated / mis-continued
     sequence, is malformed UTF-8 -- ArgumentError, as in MRI. */
  if (len == 0 || *off + (size_t)len > slen)
    sp_raise_cls("ArgumentError", "malformed UTF-8 character");
  int64_t cp = len == 1 ? b0 : (b0 & (0x7F >> len));
  for (int j = 1; j < len; j++) {
    unsigned char cb = (unsigned char)str[*off + j];
    if ((cb & 0xC0) != 0x80) sp_raise_cls("ArgumentError", "malformed UTF-8 character");
    cp = (cp << 6) | (cb & 0x3F);
  }
  *off += (size_t)len;
  return cp;
}

sp_PolyArray *sp_str_unpack_off(const char *str, const char *fmt, sp_int byteoff);
sp_PolyArray *sp_str_unpack(const char *str, const char *fmt) {SP_GC_ROOT_STR(str);SP_GC_ROOT_STR(fmt); return sp_str_unpack_off(str, fmt, 0); }

/* String#unpack(fmt, offset: n): decode starting at byte offset n. A negative
   offset or one past the end raises ArgumentError, matching MRI. With `one`
   (unpack1) the walk stops at the first value, as CRuby's UNPACK_PUSH does;
   a nil for short input is no value there. */
#define UK_PUSH(v) do { sp_PolyArray_push(out, (v)); if (one) return out; } while (0)
static sp_PolyArray *uk_unpack(const char *str, const char *fmt, sp_int byteoff, int one) {
  if (!str) sp_nil_recv(one ? "unpack1" : "unpack");
  /* Root the source string across every allocation below: `str` is very often a
     fresh, otherwise-unrooted substring (`data[4, 4].unpack1('V')` in doom's
     binary WAD parsing). sp_PolyArray_new and the per-element boxes/pushes can
     each trigger a GC that would sweep the input out from under us (a
     use-after-free read of the freed bytes). Root the result array too. */
  SP_GC_ROOT_STR(str);
  /* `fmt` is walked (via `p`) across the very same allocations, so it is just as
     exposed as `str`: a fresh, unrooted format string (e.g. `unpack1("V" * n)`)
     could be swept mid-parse, leaving `p` dangling. Root it too. NUL-safe. */
  SP_GC_ROOT_STR(fmt);
  sp_PolyArray *out = sp_PolyArray_new();
  SP_GC_ROOT(out);
  if (!str || !fmt) return out;
  /* sp_ext_str_byte_len honors the heap-string header so embedded
     NULs (binary data) don't truncate the source. */
  size_t slen = sp_str_byte_len(str);
  if (byteoff < 0) sp_raise_cls("ArgumentError", "offset can't be negative");
  if ((size_t)byteoff > slen) sp_raise_cls("ArgumentError", "offset outside of string");
  size_t off = (size_t)byteoff;
  const char *p = fmt;
  /* the format's own length: a NUL byte in it is an unknown directive, not
     its end */
  size_t flen = sp_str_byte_len(fmt);
  const char *pend = fmt + flen;
  while (p < pend) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    /* `#` comments to the end of the line */
    if (spec == '#') { while (p < pend && *p != '\n') p++; continue; }
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, NULL);
    /* `%` prefixes a checksum request, which CRuby 4 no longer accepts (#3553) */
    if (spec == '%') sp_raise_cls("ArgumentError", "% is not supported");
    /* X moves the read position back, @ moves it to an absolute offset; both
       were dropped, so every following directive read from the wrong place */
    if (spec == 'X') {
      /* `X*` backs up by what remains past the position, as CRuby counts it */
      if (count >= 0 && (uint64_t)count > off) sp_raise_cls("ArgumentError", "X outside of string");
      size_t back = count < 0 ? slen - off : (size_t)count;
      if (back > off) sp_raise_cls("ArgumentError", "X outside of string");
      off -= back;
      continue;
    }
    if (spec == '@') {
      size_t abs = count < 0 ? slen : (size_t)count;
      if ((count >= 0 && (uint64_t)count > slen) || abs > slen)
        sp_raise_cls("ArgumentError", "@ outside of string");
      off = abs;
      continue;
    }
    if (spec == 'x') {
      if (count < 0) {
        off = slen;
      } else if (count > 0) {
        if ((uint64_t)count > slen - off) sp_raise_cls("ArgumentError", "x outside of string");
        off += (size_t)count;
      }
      continue;
    }
    size_t fsize = 0;
    switch (spec) {
      case 'C': case 'c': fsize = 1; break;
      case 'n': case 'v': case 's': case 'S': fsize = 2; break;
      case 'N': case 'V': case 'l': case 'L': fsize = 4; break;
      case 'f': case 'F': case 'e': case 'g': fsize = 4; break;
      case 'q': case 'Q': fsize = 8; break;
      case 'd': case 'D': case 'E': case 'G': fsize = 8; break;
      /* the native int, intptr and pointer sizes */
      case 'i': case 'I': fsize = 4; break;
      case 'j': case 'J': case 'p': case 'P': fsize = (int)sizeof(intptr_t); break;
      default: fsize = 0; break;
    }
    if (spec == 'a' || spec == 'A' || spec == 'Z') {
      size_t take;
      if (count < 0) {
        take = slen - off;
      }
else {
        take = (size_t)count;
        if (off + take > slen) take = slen - off;
      }
      const char *src = str + off;
      if (spec == 'Z' && count < 0) {
        size_t z = 0;
        while (off + z < slen && src[z]) z++;
        char *s = sp_str_alloc(z);
        memcpy(s, src, z); s[z] = 0; sp_str_set_len(s, z);
        sp_str_mark_binary(s);   /* unpack answers BYTES here: ASCII-8BIT, as CRuby (the b/B/h/H arms build ASCII TEXT and stay on the text side) */
        UK_PUSH(sp_box_str_new(s));
        off += z;
        if (off < slen && str[off] == 0) off++;
      }
else {
        char *s = sp_str_alloc(take);
        memcpy(s, src, take); s[take] = 0;
        size_t real = take;
        if (spec == 'A') {
          while (real > 0 && (s[real - 1] == ' ' || s[real - 1] == 0)) real--;
          s[real] = 0;
        }
else if (spec == 'Z') {
          size_t z = 0;
          while (z < take && s[z]) z++;
          s[z] = 0;
          real = z;
        }
        sp_str_set_len(s, real);
        sp_str_mark_binary(s);   /* unpack answers BYTES here: ASCII-8BIT, as CRuby (the b/B/h/H arms build ASCII TEXT and stay on the text side) */
        UK_PUSH(sp_box_str_new(s));
        off += take;
      }
      continue;
    }
    /* H/h: hex-nibble string (H high nibble first, h low first). `count` is a
       nibble (hex-digit) count; `*` takes every remaining nibble. */
    if (spec == 'H' || spec == 'h') {
      static const char HEX[] = "0123456789abcdef";
      size_t rem_bytes = slen - off;
      size_t max_n = rem_bytes <= SIZE_MAX / 2 ? rem_bytes * 2 : SIZE_MAX;
      size_t n = (count < 0 || (uint64_t)count > max_n) ? max_n : (size_t)count;
      char *s = sp_str_alloc(n);
      const unsigned char *src = (const unsigned char *)(str + off);
      size_t whole = n / 2;
      if (spec == 'H') {
        for (size_t bi = 0; bi < whole; bi++) {
          unsigned char byte = src[bi];
          s[2 * bi]     = HEX[byte >> 4];
          s[2 * bi + 1] = HEX[byte & 15];
        }
        if (n & 1) s[2 * whole] = HEX[src[whole] >> 4];
      } else {
        for (size_t bi = 0; bi < whole; bi++) {
          unsigned char byte = src[bi];
          s[2 * bi]     = HEX[byte & 15];
          s[2 * bi + 1] = HEX[byte >> 4];
        }
        if (n & 1) s[2 * whole] = HEX[src[whole] & 15];
      }
      s[n] = 0; sp_str_set_len(s, n);
      UK_PUSH(sp_box_str_new(s));
      off += whole + (n & 1);
      continue;
    }
    /* B/b: bit string (B MSB first, b LSB first). `count` is a bit count. */
    if (spec == 'B' || spec == 'b') {
      size_t rem_bytes = slen - off;
      size_t max_n = rem_bytes <= SIZE_MAX / 8 ? rem_bytes * 8 : SIZE_MAX;
      size_t n = (count < 0 || (uint64_t)count > max_n) ? max_n : (size_t)count;
      char *s = sp_str_alloc(n);
      const unsigned char *src = (const unsigned char *)(str + off);
      size_t whole = n / 8;
      size_t rem = n & 7;
      char *dst = s;
      if (spec == 'B') {
        for (size_t bi = 0; bi < whole; bi++) {
          unsigned char byte = src[bi];
          dst[0] = (char)('0' + ((byte >> 7) & 1));
          dst[1] = (char)('0' + ((byte >> 6) & 1));
          dst[2] = (char)('0' + ((byte >> 5) & 1));
          dst[3] = (char)('0' + ((byte >> 4) & 1));
          dst[4] = (char)('0' + ((byte >> 3) & 1));
          dst[5] = (char)('0' + ((byte >> 2) & 1));
          dst[6] = (char)('0' + ((byte >> 1) & 1));
          dst[7] = (char)('0' +  (byte       & 1));
          dst += 8;
        }
        if (rem) {
          unsigned char byte = src[whole];
          for (size_t j = 0; j < rem; j++) dst[j] = (char)('0' + ((byte >> (7 - j)) & 1));
        }
      } else {
        for (size_t bi = 0; bi < whole; bi++) {
          unsigned char byte = src[bi];
          dst[0] = (char)('0' +  (byte       & 1));
          dst[1] = (char)('0' + ((byte >> 1) & 1));
          dst[2] = (char)('0' + ((byte >> 2) & 1));
          dst[3] = (char)('0' + ((byte >> 3) & 1));
          dst[4] = (char)('0' + ((byte >> 4) & 1));
          dst[5] = (char)('0' + ((byte >> 5) & 1));
          dst[6] = (char)('0' + ((byte >> 6) & 1));
          dst[7] = (char)('0' + ((byte >> 7) & 1));
          dst += 8;
        }
        if (rem) {
          unsigned char byte = src[whole];
          for (size_t j = 0; j < rem; j++) dst[j] = (char)('0' + ((byte >> j) & 1));
        }
      }
      s[n] = 0; sp_str_set_len(s, n);
      UK_PUSH(sp_box_str_new(s));
      off += whole + (rem ? 1 : 0);
      continue;
    }
    /* m: base64, M: quoted-printable. Both decode the whole remaining input into
       one string (the count/`0` modifier only tweaks strictness, not framing). */
    if (spec == 'm' || spec == 'M') {
      size_t avail = slen - off;
      char *s = (spec == 'M') ? uk_qp_decode(str + off, avail)
              : (count == 0) ? uk_b64_decode_rfc4648(str + off, avail)
                             : uk_b64_decode(str + off, avail);
      sp_str_mark_binary(s);   /* unpack answers BYTES here: ASCII-8BIT, as CRuby (the b/B/h/H arms build ASCII TEXT and stay on the text side) */
      UK_PUSH(sp_box_str_new(s));
      off = slen;
      continue;
    }
    /* u: uuencode. Each line begins with a length byte ((c-0x20)&0x3F decoded
       bytes) followed by 4-char groups that each yield 3 bytes; a zero length
       (or end of input) terminates. */
    if (spec == 'u') {
      char *s = sp_str_alloc(slen - off);   /* decoded <= input */
      size_t o = 0, i = off;
      while (i < slen) {
        int L = (((unsigned char)str[i++]) - 0x20) & 0x3F;
        if (L == 0) break;
        int produced = 0;
        while (produced < L && i < slen) {
          int c[4];
          for (int j = 0; j < 4; j++) c[j] = i < slen ? ((((unsigned char)str[i++]) - 0x20) & 0x3F) : 0;
          if (produced < L) { s[o++] = (char)((c[0] << 2) | (c[1] >> 4)); produced++; }
          if (produced < L) { s[o++] = (char)((c[1] << 4) | (c[2] >> 2)); produced++; }
          if (produced < L) { s[o++] = (char)((c[2] << 6) | c[3]); produced++; }
        }
        while (i < slen && str[i] != '\n') i++;   /* skip to end of line */
        if (i < slen) i++;
      }
      s[o] = 0; sp_str_set_len(s, o);
      sp_str_mark_binary(s);   /* unpack answers BYTES here: ASCII-8BIT, as CRuby (the b/B/h/H arms build ASCII TEXT and stay on the text side) */
      UK_PUSH(sp_box_str_new(s));
      off = slen;
      continue;
    }
    /* U: UTF-8 codepoints as integers. `count` codepoints, `*` all remaining. */
    if (spec == 'U') {
      int64_t got = 0;
      while ((count < 0 || got < count) && off < slen) {
        UK_PUSH(sp_box_int((sp_int)uk_utf8_cp(str, slen, &off)));
        got++;
      }
      continue;
    }
    /* w: BER-compressed integers (base-128, high bit = continuation). */
    if (spec == 'w') {
      int64_t got = 0;
      while ((count < 0 || got < count) && off < slen) {
        size_t start = off;
        while (off < slen && ((unsigned char)str[off++] & 0x80)) {}
        /* A trailing continuation has no value until its final byte arrives. */
        if ((unsigned char)str[off - 1] & 0x80) break;
        UK_PUSH(uk_ber_value((const unsigned char *)str + start, off - start));
        got++;
      }
      continue;
    }
    if (fsize == 0) uk_unknown_directive(spec, fmt, flen);
    /* `*` count is exactly what remains; an explicit count that runs off the end
       pads the remaining slots with nil (MRI: "a".unpack("CC") == [97, nil]). */
    int star = count < 0;
    size_t avail = (slen - off) / fsize;
    if (star) count = (int64_t)avail;
    if (count <= 0) continue;
    size_t fast_n = (uint64_t)count < avail ? (size_t)count : avail;
    if (one) {
      if (fast_n == 0) continue;
      const unsigned char *u = (const unsigned char *)(str + off);
      if (pk_is_flt_spec(spec)) {
        UK_PUSH(sp_box_float((sp_float)uk_get_flt(spec, u)));
      } else if (spec == 'p' || spec == 'P') {
        if (pk_get_int(u, sizeof(intptr_t), pk_host_big()))
          sp_raise_cls("ArgumentError", "no associated pointer");
        UK_PUSH(sp_box_nil());
      } else if (spec == 'J' || spec == 'Q') {
        uint64_t uv = pk_get_int(u, spec == 'J' ? sizeof(intptr_t) : 8, big);
        UK_PUSH(pk_box_u64(uv));
      } else {
        UK_PUSH(pk_box_i64(uk_get_int_spec(spec, u, big)));
      }
    }
    if (fast_n > 0) {
      uk_poly_reserve(out, fast_n);
      const unsigned char *u = (const unsigned char *)(str + off);
      if (pk_is_flt_spec(spec)) {
        sp_RbVal *dst = out->data + out->len;
        for (size_t k = 0; k < fast_n; k++, u += fsize)
          dst[k] = sp_box_float((sp_float)uk_get_flt(spec, u));
        out->len += (sp_int)fast_n;
        off += fast_n * fsize;
      } else if (spec == 'p' || spec == 'P') {
        int host_big = pk_host_big();
        for (size_t k = 0; k < fast_n; k++, u += fsize) {
          if (pk_get_int(u, sizeof(intptr_t), host_big))
            sp_raise_cls("ArgumentError", "no associated pointer");
          out->data[out->len++] = sp_box_nil();
          off += fsize;
        }
      } else if (spec == 'J' || spec == 'Q') {
        size_t nbytes = (spec == 'J') ? sizeof(intptr_t) : 8;
        for (size_t k = 0; k < fast_n; k++, u += fsize) {
          uint64_t uv = pk_get_int(u, nbytes, big);
          off += fsize;
          sp_RbVal bv = pk_box_u64(uv);
          if (SP_UNLIKELY(bv.tag == SP_TAG_BIGINT)) sp_gc_wb((void *)out);
          out->data[out->len++] = bv;
        }
      } else {
#if INTPTR_MAX == INT64_MAX
        sp_RbVal *dst = out->data + out->len;
        switch (spec) {
          case 'C':
            for (size_t k = 0; k < fast_n; k++) dst[k] = sp_box_int((sp_int)u[k]);
            break;
          case 'c':
            for (size_t k = 0; k < fast_n; k++) dst[k] = sp_box_int((sp_int)(int8_t)u[k]);
            break;
          case 'n':
            for (size_t k = 0; k < fast_n; k++, u += 2)
              dst[k] = sp_box_int(((sp_int)u[0] << 8) | u[1]);
            break;
          case 'v':
            for (size_t k = 0; k < fast_n; k++, u += 2)
              dst[k] = sp_box_int(((sp_int)u[1] << 8) | u[0]);
            break;
          case 'N':
            for (size_t k = 0; k < fast_n; k++, u += 4)
              dst[k] = sp_box_int(((sp_int)u[0] << 24) | ((sp_int)u[1] << 16) | ((sp_int)u[2] << 8) | u[3]);
            break;
          case 'V':
            for (size_t k = 0; k < fast_n; k++, u += 4)
              dst[k] = sp_box_int(((sp_int)u[3] << 24) | ((sp_int)u[2] << 16) | ((sp_int)u[1] << 8) | u[0]);
            break;
          case 's':
            for (size_t k = 0; k < fast_n; k++, u += 2)
              dst[k] = sp_box_int((sp_int)(int16_t)pk_get_int(u, 2, big));
            break;
          case 'S':
            for (size_t k = 0; k < fast_n; k++, u += 2)
              dst[k] = sp_box_int((sp_int)(uint16_t)pk_get_int(u, 2, big));
            break;
          case 'l': case 'i':
            for (size_t k = 0; k < fast_n; k++, u += 4)
              dst[k] = sp_box_int((sp_int)(int32_t)pk_get_int(u, 4, big));
            break;
          case 'L': case 'I':
            for (size_t k = 0; k < fast_n; k++, u += 4)
              dst[k] = sp_box_int((sp_int)(uint32_t)pk_get_int(u, 4, big));
            break;
          case 'q':
            for (size_t k = 0; k < fast_n; k++, u += 8)
              dst[k] = sp_box_int((sp_int)(int64_t)pk_get_int(u, 8, big));
            break;
          default:
            for (size_t k = 0; k < fast_n; k++, u += fsize)
              dst[k] = sp_box_int((sp_int)uk_get_int_spec(spec, u, big));
            break;
        }
        out->len += (sp_int)fast_n;
        off += fast_n * fsize;
#else
        for (size_t k = 0; k < fast_n; k++, u += fsize) {
          int64_t v = uk_get_int_spec(spec, u, big);
          off += fsize;
          sp_RbVal bv = pk_box_i64(v);
          if (SP_UNLIKELY(bv.tag == SP_TAG_BIGINT)) sp_gc_wb((void *)out);
          out->data[out->len++] = bv;
        }
#endif
      }
    }
    if (!star && (uint64_t)count > fast_n) {
      for (int64_t k = (int64_t)fast_n; k < count; k++)
        sp_PolyArray_push(out, sp_box_nil());
    }
  }
  return out;
}
#undef UK_PUSH
sp_PolyArray *sp_str_unpack_off(const char *str, const char *fmt, sp_int byteoff) {
  return uk_unpack(str, fmt, byteoff, 0);
}
/* String#unpack1(fmt, offset: n): the first value, or nil */
sp_RbVal sp_str_unpack1_off(const char *str, const char *fmt, sp_int byteoff) {
  return sp_PolyArray_get(uk_unpack(str, fmt, byteoff, 1), 0);
}
sp_RbVal sp_str_unpack1(const char *str, const char *fmt) { return sp_str_unpack1_off(str, fmt, 0); }

/* String#unpack for a literal format of integer directives whose values
   fit an Integer slot (an_unpack_lit_type): the same values as
   sp_str_unpack_off, in an Integer Array, with a slot past the end nil. */
sp_IntArray *sp_str_unpack_ints(const char *str, const char *fmt) {
  if (!str) sp_nil_recv("unpack");
  SP_GC_ROOT_STR(str);
  SP_GC_ROOT_STR(fmt);
  sp_IntArray *out = sp_IntArray_new();
  SP_GC_ROOT(out);
  size_t slen = sp_str_byte_len(str);
  size_t off = 0;
  const char *p = fmt;
  const char *pend = fmt + sp_str_byte_len(fmt);
  while (p < pend) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, NULL);
    if (spec == 'U') {
      for (int64_t got = 0; (count < 0 || got < count) && off < slen; got++)
        sp_IntArray_push(out, (sp_int)uk_utf8_cp(str, slen, &off));
      continue;
    }
    size_t fsize = spec == 'C' || spec == 'c' ? 1
                 : spec == 'n' || spec == 'v' || spec == 's' || spec == 'S' ? 2
                 : 4;
    size_t avail = (slen - off) / fsize;
    if (count < 0) count = (int64_t)avail;
    if (count <= 0) continue;
    size_t fast_n = (uint64_t)count < avail ? (size_t)count : avail;
    if (fast_n > 0) {
      uk_int_reserve(out, fast_n);
      const unsigned char *u = (const unsigned char *)(str + off);
      sp_int *dst = out->data + out->len;
      switch (spec) {
        case 'C':
          for (size_t k = 0; k < fast_n; k++) dst[k] = (sp_int)u[k];
          break;
        case 'c':
          for (size_t k = 0; k < fast_n; k++) dst[k] = (sp_int)(int8_t)u[k];
          break;
        case 'n':
          for (size_t k = 0; k < fast_n; k++, u += 2)
            dst[k] = ((sp_int)u[0] << 8) | u[1];
          break;
        case 'v':
          for (size_t k = 0; k < fast_n; k++, u += 2)
            dst[k] = ((sp_int)u[1] << 8) | u[0];
          break;
        case 'N':
          for (size_t k = 0; k < fast_n; k++, u += 4)
            dst[k] = (sp_int)(((uint32_t)u[0] << 24) | ((uint32_t)u[1] << 16) | ((uint32_t)u[2] << 8) | (uint32_t)u[3]);
          break;
        case 'V':
          for (size_t k = 0; k < fast_n; k++, u += 4)
            dst[k] = (sp_int)(((uint32_t)u[3] << 24) | ((uint32_t)u[2] << 16) | ((uint32_t)u[1] << 8) | (uint32_t)u[0]);
          break;
        case 's':
          for (size_t k = 0; k < fast_n; k++, u += 2)
            dst[k] = (sp_int)(int16_t)pk_get_int(u, 2, big);
          break;
        case 'S':
          for (size_t k = 0; k < fast_n; k++, u += 2)
            dst[k] = (sp_int)(uint16_t)pk_get_int(u, 2, big);
          break;
        case 'l': case 'i':
          for (size_t k = 0; k < fast_n; k++, u += 4)
            dst[k] = (sp_int)(int32_t)pk_get_int(u, 4, big);
          break;
        case 'L': case 'I':
          for (size_t k = 0; k < fast_n; k++, u += 4)
            dst[k] = (sp_int)(uint32_t)pk_get_int(u, 4, big);
          break;
        default:
          for (size_t k = 0; k < fast_n; k++, u += fsize)
            dst[k] = (sp_int)uk_get_int_spec(spec, u, big);
          break;
      }
      out->len += (sp_int)fast_n;
      off += fast_n * fsize;
    }
    for (int64_t k = (int64_t)fast_n; k < count; k++)
      sp_IntArray_push_nil(out);
  }
  return out;
}
