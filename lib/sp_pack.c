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

static void pk_append(char **buf, size_t *len, size_t *cap, const char *src, size_t n) {
  if (*len + n + 1 > *cap) {
    size_t nc = (*len + n + 1) * 2;
    char *nb = (char *)realloc(*buf, nc);
    if (!nb) { perror("realloc"); exit(1); }
    *buf = nb;
    *cap = nc;
  }
  memcpy(*buf + *len, src, n);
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
static void pk_put_bits(char *out, uint64_t uv, size_t n, int big) {
  for (size_t i = 0; i < n; i++) {
    size_t sh = big ? (n - 1 - i) : i;
    out[i] = (char)((uv >> (8 * sh)) & 0xff);
  }
}
static void pk_put_int(char *out, int64_t v, size_t n, int big) {
  pk_put_bits(out, (uint64_t)v, n, big);
}
static uint64_t pk_get_int(const unsigned char *u, size_t n, int big) {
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
static int pk_is_flt_spec(char spec) {
  return spec == 'D' || spec == 'd' || spec == 'F' || spec == 'f' ||
         spec == 'E' || spec == 'e' || spec == 'G' || spec == 'g';
}
static void pk_flt_directive(char spec, double v, char **buf, size_t *len, size_t *cap) {
  char tmp[8];
  switch (spec) {
    case 'D': case 'd':
      memcpy(tmp, &v, 8);
      pk_append(buf, len, cap, tmp, 8);
      break;
    case 'E': case 'G': {
      uint64_t bits; memcpy(&bits, &v, 8);
      pk_put_bits(tmp, bits, 8, spec == 'G');
      pk_append(buf, len, cap, tmp, 8);
      break;
    }
    case 'F': case 'f': {
      float f = isnan(v) ? (float)NAN : (float)v;   /* any NaN is the quiet one, as CRuby VALUE_to_float has it */
      memcpy(tmp, &f, 4);
      pk_append(buf, len, cap, tmp, 4);
      break;
    }
    case 'e': case 'g': {
      float f = isnan(v) ? (float)NAN : (float)v;   /* any NaN is the quiet one, as CRuby VALUE_to_float has it */
      uint32_t bits; memcpy(&bits, &f, 4);
      pk_put_bits(tmp, bits, 4, spec == 'g');
      pk_append(buf, len, cap, tmp, 4);
      break;
    }
  }
}
/* Pack one integer element for the integer directives. Returns 0 when the
   directive consumed no element (x emits a NUL without taking one). */
static int pk_int_directive(char spec, int64_t v, int big, char **buf, size_t *len, size_t *cap) {
  char tmp[8];
  switch (spec) {
    case 'C': case 'c':
      tmp[0] = (char)(v & 0xff);
      pk_append(buf, len, cap, tmp, 1);
      break;
    case 'n':
      tmp[0] = (char)((v >> 8) & 0xff); tmp[1] = (char)(v & 0xff);
      pk_append(buf, len, cap, tmp, 2);
      break;
    case 'N':
      tmp[0] = (char)((v >> 24) & 0xff); tmp[1] = (char)((v >> 16) & 0xff);
      tmp[2] = (char)((v >> 8) & 0xff);  tmp[3] = (char)(v & 0xff);
      pk_append(buf, len, cap, tmp, 4);
      break;
    case 'v':
      tmp[0] = (char)(v & 0xff); tmp[1] = (char)((v >> 8) & 0xff);
      pk_append(buf, len, cap, tmp, 2);
      break;
    case 'V':
      tmp[0] = (char)(v & 0xff);        tmp[1] = (char)((v >> 8) & 0xff);
      tmp[2] = (char)((v >> 16) & 0xff); tmp[3] = (char)((v >> 24) & 0xff);
      pk_append(buf, len, cap, tmp, 4);
      break;
    case 's': case 'S':
      pk_put_int(tmp, v, 2, big);
      pk_append(buf, len, cap, tmp, 2);
      break;
    case 'l': case 'L':
      pk_put_int(tmp, v, 4, big);
      pk_append(buf, len, cap, tmp, 4);
      break;
    case 'q': case 'Q':
      pk_put_int(tmp, v, 8, big);
      pk_append(buf, len, cap, tmp, 8);
      break;
    case 'i': case 'I': /* native int, as unpack reads it */
      pk_put_int(tmp, v, (int)sizeof(int), big);
      pk_append(buf, len, cap, tmp, sizeof(int));
      break;
    case 'j': case 'J': /* intptr_t */
      pk_put_int(tmp, v, (int)sizeof(intptr_t), big);
      pk_append(buf, len, cap, tmp, sizeof(intptr_t));
      break;
    case 'x':
      tmp[0] = 0;
      pk_append(buf, len, cap, tmp, 1);
      return 0;
    case 'U': {
      unsigned char ub[6];
      int ulen = pk_utf8(ub, v);
      if (ulen < 0) {
        free(*buf);
        sp_raise_cls("RangeError", "pack(U): value out of range");
      }
      pk_append(buf, len, cap, (const char *)ub, (size_t)ulen);
      break;
    }
    default:
      break;
  }
  return 1;
}
/* Decode one float/double element on unpack (4 bytes for f/F/e/g, 8 for
   d/D/E/G -- the caller sizes the read via fsize). */
static double uk_get_flt(char spec, const unsigned char *u) {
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
#define pk_box_i64 sp_box_i64

sp_Bigint *sp_bigint_new_u64(uint64_t v);
sp_Bigint *sp_bigint_from_le_bytes(int negative, const unsigned char *bytes, size_t n);
/* The same for an UNSIGNED 64-bit quantity, whose top half no int64 holds:
   `Q` above 2**63-1 is a Bignum in CRuby, and reading it as a signed value
   answered a negative number for every such byte pattern. */
static sp_RbVal pk_box_u64(uint64_t v) {
  if (v > (uint64_t)INT64_MAX) return sp_box_bigint(sp_bigint_new_u64(v));
  return pk_box_i64((int64_t)v);
}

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
  for (int j = ti - 1; j >= 0; j--) pk_append(buf, len, cap, (char *)&tmp[j], 1);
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
static inline double pk_poly_to_flt(sp_RbVal v) {
  if (sp_rbval_is_string(v)) {
    const char *s = sp_rbval_string_bytes(v);
    return s ? strtod(s, NULL) : 0.0;
  }
  switch (v.tag) {
    case SP_TAG_FLT:  return v.v.f;
    case SP_TAG_INT:  return (double)v.v.i;
    case SP_TAG_BOOL: return v.v.b ? 1.0 : 0.0;
    default:          return 0.0;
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
   run of `n` input bytes as ceil(n/3)*4 output chars into the growable buf. */
static void pk_b64_run(char **buf, size_t *len, size_t *cap,
                       const unsigned char *s, size_t n) {
  static const char B64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char o[4];
  size_t i = 0;
  for (; i + 3 <= n; i += 3) {
    uint32_t v = ((uint32_t)s[i] << 16) | ((uint32_t)s[i + 1] << 8) | s[i + 2];
    o[0] = B64[(v >> 18) & 63]; o[1] = B64[(v >> 12) & 63];
    o[2] = B64[(v >> 6) & 63];  o[3] = B64[v & 63];
    pk_append(buf, len, cap, o, 4);
  }
  size_t rem = n - i;
  if (rem == 1) {
    uint32_t v = (uint32_t)s[i] << 16;
    o[0] = B64[(v >> 18) & 63]; o[1] = B64[(v >> 12) & 63]; o[2] = '='; o[3] = '=';
    pk_append(buf, len, cap, o, 4);
  }
  else if (rem == 2) {
    uint32_t v = ((uint32_t)s[i] << 16) | ((uint32_t)s[i + 1] << 8);
    o[0] = B64[(v >> 18) & 63]; o[1] = B64[(v >> 12) & 63];
    o[2] = B64[(v >> 6) & 63];  o[3] = '=';
    pk_append(buf, len, cap, o, 4);
  }
}

/* `m` directive, matching CRuby pack.c: count 0 (`m0`) = one unbroken base64
   string, no trailing newline; a bare `m` (count 1) or `m1`/`m2` wraps every
   45 input bytes; `mN` (N>=3) wraps every N/3*3 bytes. Each wrapped line, and
   the final one, ends with `\n`. An empty input yields the empty string. */
static void pk_emit_base64(char **buf, size_t *len, size_t *cap,
                           const unsigned char *s, size_t sl, int64_t count) {
  if (count == 0) { pk_b64_run(buf, len, cap, s, sl); return; }
  size_t chunk = (count <= 2) ? 45 : (size_t)((count / 3) * 3);
  if (chunk < 3) chunk = 45;
  for (size_t off = 0; off < sl; off += chunk) {
    size_t n = (sl - off < chunk) ? (sl - off) : chunk;
    pk_b64_run(buf, len, cap, s + off, n);
    pk_append(buf, len, cap, "\n", 1);
  }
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

/* Pack a string element under a byte-producing directive: H/h (hex nibbles),
   B/b (bit string), u (uuencode). Shared by the typed-array and poly-array pack
   entry points. `sl` is the source byte length; `count` (< 0 means `*`) is a
   nibble/bit count for H/h/B/b and unused for u. */
static void pk_str_bytes_directive(char spec, int64_t count, const char *s, size_t sl,
                                   char **buf, size_t *len, size_t *cap) {
  if (spec == 'H' || spec == 'h') {
    size_t n = (count < 0) ? sl : (size_t)count;
    for (size_t bi = 0; bi < (n + 1) / 2; bi++) {
      char c0 = (2 * bi < n && 2 * bi < sl) ? s[2 * bi] : '0';
      char c1 = (2 * bi + 1 < n && 2 * bi + 1 < sl) ? s[2 * bi + 1] : '0';
      /* CRuby's nibble of any byte: an ASCII letter's low bits plus 9, any
         other byte's low bits ("z" is 3, a byte of "é" its low four bits) */
      int hi = (((unsigned char)c0 | 0x20) >= 'a' && ((unsigned char)c0 | 0x20) <= 'z') ? ((c0 & 15) + 9) & 15 : c0 & 15;
      int lo = (((unsigned char)c1 | 0x20) >= 'a' && ((unsigned char)c1 | 0x20) <= 'z') ? ((c1 & 15) + 9) & 15 : c1 & 15;
      char byte = (char)((spec == 'H') ? ((hi << 4) | lo) : ((lo << 4) | hi));
      pk_append(buf, len, cap, &byte, 1);
    }
  }
  else if (spec == 'B' || spec == 'b') {
    size_t n = (count < 0) ? sl : (size_t)count;
    for (size_t bi = 0; bi < (n + 7) / 8; bi++) {
      unsigned char byte = 0;
      for (int j = 0; j < 8; j++) {
        size_t k = bi * 8 + j;
        int bit = (k < n && k < sl) ? (s[k] & 1) : 0;
        byte |= (unsigned char)(bit << ((spec == 'B') ? (7 - j) : j));
      }
      pk_append(buf, len, cap, (char *)&byte, 1);
    }
  }
  else if (spec == 'u') {
    size_t pos = 0;
    while (pos < sl) {
      size_t ll = sl - pos; if (ll > 45) ll = 45;
      char lc = (char)(ll + 0x20); pk_append(buf, len, cap, &lc, 1);
      for (size_t i = 0; i < ll; i += 3) {
        unsigned char b0 = (unsigned char)s[pos + i];
        unsigned char b1 = (i + 1 < ll) ? (unsigned char)s[pos + i + 1] : 0;
        unsigned char b2 = (i + 2 < ll) ? (unsigned char)s[pos + i + 2] : 0;
        int e[4] = { b0 >> 2, ((b0 << 4) | (b1 >> 4)) & 0x3F, ((b1 << 2) | (b2 >> 6)) & 0x3F, b2 & 0x3F };
        for (int j = 0; j < 4; j++) { char ch = (char)(e[j] ? e[j] + 0x20 : 0x60); pk_append(buf, len, cap, &ch, 1); }
      }
      char nl = '\n'; pk_append(buf, len, cap, &nl, 1);
      pos += ll;
    }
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
   which raises), shared by the four pack entry points so a typed
   Array's element converts as a poly one's does. Even a zero byte count
   consumes one element. */
static void pk_str_spec(char spec, int64_t count, sp_RbVal e, int have,
                        char **buf, size_t *len, size_t *cap) {
  size_t sl = 0;
  if (!have) pk_too_few(*buf);
  const char *s = pk_str_elem_bytes(spec, e, &sl, *buf);
  if (spec == 'a' || spec == 'A' || spec == 'Z') {
    size_t want = (count < 0) ? sl : (size_t)count;
    if (spec == 'Z' && count < 0) want = sl + 1;
    size_t take = sl < want ? sl : want;
    pk_append(buf, len, cap, s, take);
    if (take < want) {
      char pad = (spec == 'A') ? ' ' : 0;
      for (size_t pi = 0; pi < want - take; pi++) pk_append(buf, len, cap, &pad, 1);
    }
  }
  else if (spec == 'm' || spec == 'M') pk_str_directive(spec, count, s, sl, buf, len, cap);
  else pk_str_bytes_directive(spec, count, s, sl, buf, len, cap);
}

/* ---------- Pack entry points ---------- */

/* X backs the output up; @ pads with NUL to (or truncates to) an absolute
   length. Both were dropped, so the packed bytes came out shifted (#3553).
   Shared by the four pack entry points, whose prologues are otherwise
   identical. Returns 1 when it handled the directive (caller should
   `continue`), 0 for any other spec. A star counts zero for X, @ and x;
   none of them consumes an array element. */
static inline int pk_cursor_directive(char spec, int64_t count, char **buf, size_t *len, size_t *cap) {
  if (spec == 'X') {
    size_t back = count < 0 ? 0 : (size_t)count;
    if (back > *len) { free(*buf); sp_raise_cls("ArgumentError", "X outside of string"); }
    *len -= back;
    return 1;
  }
  if (spec == '@') {
    size_t abs = count < 0 ? 0 : (size_t)count;
    if (abs <= *len) *len = abs;
    else { char _z = 0; while (*len < abs) pk_append(buf, len, cap, &_z, 1); }
    return 1;
  }
  if (spec == 'x') {
    char z = 0;
    for (int64_t i = 0; i < count; i++) pk_append(buf, len, cap, &z, 1);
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

const char *sp_IntArray_pack(sp_IntArray *arr, const char *fmt) {SP_GC_ROOT(arr);
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack"); if (!fmt) return sp_str_empty;
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t len = 0;
  sp_int idx = 0;
  const char *p = fmt;
  while (*p) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (*p && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a String directive converts the element as CRuby does: an Integer
       is no String (TypeError), a nil element (its bit) is nil */
    if (pk_is_str_spec(spec)) {
      int have = idx < arr->len;
      pk_str_spec(spec, count, have ? sp_IntArray_box_elem(arr, idx) : sp_box_int(0), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    /* w: BER-compressed integers (base-128, high bit = continuation). */
    if (spec == 'w') {
      int64_t wc = count < 0 ? arr->len - idx : count;
      for (int64_t k = 0; k < wc; k++) {
        if (idx < arr->len && sp_IntArray_elem_nil(arr, idx)) pk_nil_elem(0, buf);
        int64_t sv = (idx < arr->len) ? arr->data[arr->start + idx] : (pk_too_few(buf), 0); idx++;
        pk_ber_int(sv, &buf, &len, &cap);
      }
      continue;
    }
    if (count < 0) count = arr->len - idx;
    if (count < 0) count = 0;
    if (pk_is_flt_spec(spec)) {
      for (int64_t k = 0; k < count; k++) {
        if (idx < arr->len && sp_IntArray_elem_nil(arr, idx)) pk_nil_elem(1, buf);
        double dv = (idx < arr->len) ? (double)arr->data[arr->start + idx] : (pk_too_few(buf), 0.0);
        idx++;
        pk_flt_directive(spec, dv, &buf, &len, &cap);
      }
      continue;
    }
    for (int64_t k = 0; k < count; k++) {
      int64_t v = (idx < arr->len) ? arr->data[arr->start + idx] : pk_missing_int(spec, buf);
      if (idx < arr->len && sp_IntArray_elem_nil(arr, idx) && pk_int_directive_consumes(spec)) pk_nil_elem(0, buf);
      idx++;
      if (!pk_int_directive(spec, v, big, &buf, &len, &cap)) idx--;
    }
  }
  /* Hand back via GC-tracked sp_str_alloc so the main file's GC
     can free the buffer. */
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  if (!pk_fmt_utf8(fmt)) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
}

/* Pack a Float array: the float/double directives pack the element's
   IEEE-754 encoding directly; the integer directives truncate toward zero
   via pk_flt_to_int (CRuby coerces Float through an exact Integer the same
   way, so [1.5].pack("C") is "\x01" and NaN/Infinity raise
   FloatDomainError). Mirrors sp_IntArray_pack otherwise -- note
   sp_FloatArray has no `start` offset field. */
const char *sp_FloatArray_pack(sp_FloatArray *arr, const char *fmt) {
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack"); if (!fmt) return sp_str_empty;
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t len = 0;
  sp_int idx = 0;
  const char *p = fmt;
  while (*p) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (*p && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a String directive converts the element as CRuby does: a Float is no
       String (TypeError), a nil element (its bit) is nil */
    if (pk_is_str_spec(spec)) {
      int have = idx < arr->len;
      pk_str_spec(spec, count, have ? sp_FloatArray_box_elem(arr, idx) : sp_box_float(0.0), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    if (spec == 'w') {
      int64_t wc = count < 0 ? arr->len - idx : count;
      for (int64_t k = 0; k < wc; k++) {
        if (idx >= arr->len) pk_too_few(buf);
        if (sp_FloatArray_elem_nil(arr, idx)) pk_nil_elem(0, buf);
        sp_float v = arr->data[idx++];
        pk_ber_poly(sp_box_float(v), &buf, &len, &cap);
      }
      continue;
    }
    if (count < 0) count = arr->len - idx;
    if (count < 0) count = 0;
    if (pk_is_flt_spec(spec)) {
      for (int64_t k = 0; k < count; k++) {
        double dv = (idx < arr->len) ? arr->data[idx] : (pk_too_few(buf), 0.0);
        if (idx < arr->len && sp_FloatArray_elem_nil(arr, idx)) pk_nil_elem(1, buf);
        idx++;
        pk_flt_directive(spec, dv, &buf, &len, &cap);
      }
      continue;
    }
    for (int64_t k = 0; k < count; k++) {
      if (idx < arr->len && sp_FloatArray_elem_nil(arr, idx) && pk_int_directive_consumes(spec)) pk_nil_elem(0, buf);
      int64_t v = (idx < arr->len)
                  ? (spec == 'U' ? pk_flt_to_u(arr->data[idx], buf) : pk_flt_to_int(arr->data[idx], buf))
                  : pk_missing_int(spec, buf);
      idx++;
      if (!pk_int_directive(spec, v, big, &buf, &len, &cap)) idx--;
    }
  }
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  if (!pk_fmt_utf8(fmt)) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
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

const char *sp_PolyArray_pack(sp_PolyArray *arr, const char *fmt) {SP_GC_ROOT(arr);
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack"); if (!fmt) return sp_str_empty;
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t len = 0;
  sp_int idx = 0;
  const char *p = fmt;
  while (*p) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (*p && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a/A/Z, m/M, H/h, B/b, u: consume one element, converted as CRuby
       converts it (pk_str_elem_bytes) */
    if (pk_is_str_spec(spec)) {
      int have = idx < arr->len;
      pk_str_spec(spec, count, have ? arr->data[idx] : sp_box_nil(), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    /* w: BER-compressed integers (base-128, high bit = continuation). */
    if (spec == 'w') {
      int64_t wc = count < 0 ? arr->len - idx : count;
      for (int64_t k = 0; k < wc; k++) {
        if (idx >= arr->len) pk_too_few(buf);
        pk_ber_poly(arr->data[idx++], &buf, &len, &cap);
      }
      continue;
    }
    if (spec == 'p' || spec == 'P') {
      pk_ptr_poly(spec, count, arr, &idx, &buf, &len, &cap);
      continue;
    }
    if (count < 0) count = arr->len - idx;
    if (count < 0) count = 0;
    if (pk_is_flt_spec(spec)) {
      for (int64_t k = 0; k < count; k++) {
        /* a poly array's nil is a tagged one, which pk_poly_to_flt reads as
           0.0; it raises here as a typed array's nil bit does */
        if (idx < arr->len && arr->data[idx].tag == SP_TAG_NIL) pk_nil_elem(1, buf);
        double dv = (idx < arr->len) ? pk_poly_to_flt(arr->data[idx]) : (pk_too_few(buf), 0.0);
        idx++;
        pk_flt_directive(spec, dv, &buf, &len, &cap);
      }
      continue;
    }
    for (int64_t k = 0; k < count; k++) {
      /* converted only for a directive that takes the element: `x` packs a
         NUL and leaves it, so a nil under it (`[1, nil].pack("qx")`) is not
         converted, as the typed arrays' nil-bit check already skips it */
      int64_t v = pk_int_directive_consumes(spec)
                  ? (idx < arr->len ? (spec == 'U' ? pk_poly_to_u(arr->data[idx], buf)
                                                   : pk_poly_to_int(arr->data[idx], buf))
                                    : (pk_too_few(buf), 0))
                  : 0;
      idx++;
      if (!pk_int_directive(spec, v, big, &buf, &len, &cap)) idx--;
    }
  }
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  if (!pk_fmt_utf8(fmt)) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
}

/* Keep ordinary packing on its original entry; only keyword calls seed it. */
const char *sp_PolyArray_pack_buffer(sp_PolyArray *arr, const char *fmt, const char *initial) {SP_GC_ROOT(arr);
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack"); if (!fmt) return sp_str_empty;
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t len = 0;
  if (initial) pk_append(&buf, &len, &cap, initial, sp_str_byte_len(initial));
  sp_int idx = 0;
  const char *p = fmt;
  while (*p) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (*p && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a/A/Z, m/M, H/h, B/b, u: consume one element, converted as CRuby
       converts it (pk_str_elem_bytes) */
    if (pk_is_str_spec(spec)) {
      int have = idx < arr->len;
      pk_str_spec(spec, count, have ? arr->data[idx] : sp_box_nil(), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    /* w: BER-compressed integers (base-128, high bit = continuation). */
    if (spec == 'w') {
      int64_t wc = count < 0 ? arr->len - idx : count;
      for (int64_t k = 0; k < wc; k++) {
        if (idx >= arr->len) pk_too_few(buf);
        pk_ber_poly(arr->data[idx++], &buf, &len, &cap);
      }
      continue;
    }
    if (spec == 'p' || spec == 'P') {
      pk_ptr_poly(spec, count, arr, &idx, &buf, &len, &cap);
      continue;
    }
    if (count < 0) count = arr->len - idx;
    if (count < 0) count = 0;
    if (pk_is_flt_spec(spec)) {
      for (int64_t k = 0; k < count; k++) {
        /* a poly array's nil is a tagged one, which pk_poly_to_flt reads as
           0.0; it raises here as a typed array's nil bit does */
        if (idx < arr->len && arr->data[idx].tag == SP_TAG_NIL) pk_nil_elem(1, buf);
        double dv = (idx < arr->len) ? pk_poly_to_flt(arr->data[idx]) : (pk_too_few(buf), 0.0);
        idx++;
        pk_flt_directive(spec, dv, &buf, &len, &cap);
      }
      continue;
    }
    for (int64_t k = 0; k < count; k++) {
      /* converted only for a directive that takes the element: `x` packs a
         NUL and leaves it, so a nil under it (`[1, nil].pack("qx")`) is not
         converted, as the typed arrays' nil-bit check already skips it */
      int64_t v = pk_int_directive_consumes(spec)
                  ? (idx < arr->len ? (spec == 'U' ? pk_poly_to_u(arr->data[idx], buf)
                                                   : pk_poly_to_int(arr->data[idx], buf))
                                    : (pk_too_few(buf), 0))
                  : 0;
      idx++;
      if (!pk_int_directive(spec, v, big, &buf, &len, &cap)) idx--;
    }
  }
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  /* A supplied buffer keeps its encoding unless the template selects UTF-8. */
  if (!pk_fmt_utf8(fmt) && (!initial || sp_str_is_binary(initial))) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
}

/* Pack a String array. Only the string directives are meaningful for String
   elements (CRuby raises TypeError for numeric directives on a String), so we
   handle a/A/Z padding and m/M base64/quoted-printable; other directives emit
   nothing. Reads the real byte length (embedded NULs survive base64). */
const char *sp_StrArray_pack(sp_StrArray *arr, const char *fmt) {
  if (SP_UNLIKELY(!arr)) sp_nil_recv("pack"); if (!fmt) return sp_str_empty;
  size_t cap = 64;
  char *buf = (char *)malloc(cap);
  if (!buf) { perror("malloc"); exit(1); }
  size_t len = 0;
  sp_int idx = 0;
  const char *p = fmt;
  while (*p) {
    char spec = *p++;
    spec = pk_native_spec(spec, p);
    if (spec == ' ' || spec == '\t' || spec == '\n' || spec == '\v' || spec == '\f' || spec == '\r') continue;
    if (spec == '#') { while (*p && *p != '\n') p++; continue; }   /* a comment, to the end of the line */
    int big = 0;
    int64_t count = pk_parse_count_mods(spec, &p, &big, buf);
    if (pk_cursor_directive(spec, count, &buf, &len, &cap)) continue;
    /* a nil element (NULL) is nil to the String directives: padding for
       a A Z B b H h, "" for M, and the TypeError m and u raise */
    if (pk_is_str_spec(spec)) {
      int have = idx < arr->len;
      pk_str_spec(spec, count, SP_SEBOX(have ? sp_StrArray_get_e(arr, idx) : NULL), have, &buf, &len, &cap);
      idx++;
      continue;
    }
    if (count == 0 || (count < 0 && idx == arr->len)) continue;
    /* `p` takes a count of elements, each its string's address, a
       pointer-sized J as CRuby packs it (nil, NULL); `P`'s count is the
       length of the one structure it points to (#9349) */
    if (spec == 'p') {
      int64_t n = count < 0 ? arr->len - idx : count;
      for (int64_t k = 0; k < n; k++) {
        if (idx >= arr->len) pk_too_few(buf);
        pk_int_directive('J', (int64_t)(intptr_t)sp_StrArray_get(arr, idx), pk_host_big(), &buf, &len, &cap);
        idx++;
      }
      continue;
    }
    if (idx >= arr->len) pk_too_few(buf);
    const char *elem = sp_StrArray_get(arr, idx);
    int is_nil = (sp_StrArray_get_e(arr, idx) == NULL);
    idx++;
    if (spec == 'P') {
      pk_int_directive('J', (int64_t)(intptr_t)elem, pk_host_big(), &buf, &len, &cap);
    }
    else if (pk_is_flt_spec(spec)) {
      free(buf);
      sp_raise_cls("TypeError", is_nil ? "can't convert nil into Float" : "can't convert String into Float");
    }
    else if (strchr("cCsSlLqQnNvVjJiIUw", spec)) {
      /* a numeric directive cannot take a String element: CRuby's TypeError
         (the directive was silently dropped before) */
      free(buf);
      sp_raise_cls("TypeError", is_nil ? "no implicit conversion of nil into Integer"
                                       : "no implicit conversion of String into Integer");
    }
  }
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  sp_str_set_len(r, len);
  if (!pk_fmt_utf8(fmt)) sp_str_mark_binary(r);   /* pack answers ASCII-8BIT bytes: inspect them \xNN */
  free(buf);
  return r;
}

/* ---------- Unpack entry point ---------- */

/* base64 sextet value for a byte, or -1 for a byte outside the alphabet: a
   table, as CRuby's b64_xtable */
static const signed char uk_b64tab[256] = {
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
  char *out = sp_str_alloc(n);
  size_t o = 0;
  for (size_t i = 0; i < n; i += 4) {
    int q[4], npad = 0;
    for (int k = 0; k < 4; k++) {
      unsigned char ch = (unsigned char)src[i + k];
      if (ch == '=') {
        if (i + 4 != n || k < 2) sp_raise_cls("ArgumentError", "invalid base64");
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
  char *out = sp_str_alloc(n);   /* decoded size <= input size */
  size_t o = 0;
  int quad[4], qi = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char ch = (unsigned char)src[i];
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
static int64_t uk_get_int_spec(char spec, const unsigned char *u, int big) {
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
      size_t back = count < 0 ? slen - off : (size_t)count;
      if (back > off) sp_raise_cls("ArgumentError", "X outside of string");
      off -= back;
      continue;
    }
    if (spec == '@') {
      size_t abs = count < 0 ? slen : (size_t)count;
      if (abs > slen) sp_raise_cls("ArgumentError", "@ outside of string");
      off = abs;
      continue;
    }
    size_t fsize = 0;
    switch (spec) {
      case 'C': case 'c': case 'x': fsize = 1; break;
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
      size_t avail = (slen - off) * 2;
      size_t n = count < 0 ? avail : (size_t)count;
      if (n > avail) n = avail;
      char *s = sp_str_alloc(n);
      for (size_t i = 0; i < n; i++) {
        unsigned char byte = (unsigned char)str[off + i / 2];
        int nib = (spec == 'H') ? ((i & 1) ? (byte & 15) : (byte >> 4))
                                : ((i & 1) ? (byte >> 4) : (byte & 15));
        s[i] = "0123456789abcdef"[nib];
      }
      s[n] = 0; sp_str_set_len(s, n);
      UK_PUSH(sp_box_str_new(s));
      off += (n + 1) / 2;
      continue;
    }
    /* B/b: bit string (B MSB first, b LSB first). `count` is a bit count. */
    if (spec == 'B' || spec == 'b') {
      size_t avail = (slen - off) * 8;
      size_t n = count < 0 ? avail : (size_t)count;
      if (n > avail) n = avail;
      char *s = sp_str_alloc(n);
      for (size_t i = 0; i < n; i++) {
        unsigned char byte = (unsigned char)str[off + i / 8];
        int bit = (spec == 'B') ? ((byte >> (7 - (i & 7))) & 1) : ((byte >> (i & 7)) & 1);
        s[i] = (char)('0' + bit);
      }
      s[n] = 0; sp_str_set_len(s, n);
      UK_PUSH(sp_box_str_new(s));
      off += (n + 7) / 8;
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
    if (star) count = (slen - off) / fsize;
    for (int64_t k = 0; k < count; k++) {
      if (off + fsize > slen) {
        if (spec == 'x') sp_raise_cls("ArgumentError", "x outside of string");
        if (!one) sp_PolyArray_push(out, sp_box_nil());
        continue;
      }
      const unsigned char *u = (const unsigned char *)(str + off);
      if (pk_is_flt_spec(spec)) {
        UK_PUSH(sp_box_float((sp_float)uk_get_flt(spec, u)));
        off += fsize;
        continue;
      }
      int64_t v = 0;
      switch (spec) {
        default: v = uk_get_int_spec(spec, u, big); break;
        /* a pointer CRuby's own pack did not make: nil for NULL, else it has
           no object to answer */
        case 'p': case 'P':
          if (pk_get_int(u, (int)sizeof(intptr_t), pk_host_big())) sp_raise_cls("ArgumentError", "no associated pointer");
          off += fsize;
          UK_PUSH(sp_box_nil());
          continue;
        /* unsigned, so it does not share the signed boxing below */
        case 'J':
        case 'Q': {
          uint64_t uv = pk_get_int(u, spec == 'J' ? (int)sizeof(intptr_t) : 8, big);
          off += fsize;
          UK_PUSH(pk_box_u64(uv));
          continue;
        }
        case 'x': break;
      }
      off += fsize;
      if (spec != 'x') UK_PUSH(pk_box_i64(v));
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
    if (count < 0) count = (int64_t)((slen - off) / fsize);
    for (int64_t k = 0; k < count; k++) {
      if (off + fsize > slen) { sp_IntArray_push_nil(out); continue; }
      int64_t v = uk_get_int_spec(spec, (const unsigned char *)(str + off), big);
      sp_IntArray_push(out, (sp_int)v);
      off += fsize;
    }
  }
  return out;
}
