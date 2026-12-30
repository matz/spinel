/* Growable NUL-terminated output buffer (moved from codegen_util.c so
   analysis and Layer 1 modules can format strings without depending on
   codegen_internal.h or codegen_util.o). */
#include "sp_buf.h"
#include "sp_xalloc.h"

#include <stdio.h>
#include <string.h>

static void buf_grow(Buf *b, size_t need) {
  size_t nc = b->cap ? b->cap * 2 : 256;
  while (nc < need) nc *= 2;
  b->p = sp_xrealloc(b->p, nc);
  b->cap = nc;
}
void buf_reserve(Buf *b, size_t extra) {
  size_t need = b->len + extra + 1;
  if (need > b->cap) buf_grow(b, need);
}
void buf_putn(Buf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
  if (n) memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}
void buf_puts(Buf *b, const char *s) { buf_putn(b, s, strlen(s)); }
/* Remove `n` bytes at `off`. Used to take back a prologue line the emitter had
   to write before it could know whether the body would need it. */
void buf_erase(Buf *b, size_t off, size_t n) {
  if (off > b->len || n == 0) return;
  if (off + n > b->len) n = b->len - off;
  memmove(b->p + off, b->p + off + n, b->len - off - n);
  b->len -= n;
  b->p[b->len] = '\0';
}
/* Remove the n ranges r (each at most once, in any order; overlapping or
   repeated ranges count as one span) in one pass: the text between them
   moves once, however many ranges come before it. */
static int buf_range_cmp(const void *x, const void *y) {
  size_t a = ((const BufRange *)x)->off, b = ((const BufRange *)y)->off;
  return a < b ? -1 : a > b ? 1 : 0;
}
void buf_erase_ranges(Buf *b, BufRange *r, int n) {
  if (n <= 0 || !b->p) return;
  if (n > 1) qsort(r, (size_t)n, sizeof *r, buf_range_cmp);
  size_t w = r[0].off < b->len ? r[0].off : b->len, rd = w;
  for (int i = 0; i < n; i++) {
    size_t lo = r[i].off < b->len ? r[i].off : b->len;
    size_t hi = r[i].len > b->len - lo ? b->len : lo + r[i].len;
    if (lo > rd) { memmove(b->p + w, b->p + rd, lo - rd); w += lo - rd; rd = lo; }
    if (hi > rd) rd = hi;
  }
  if (rd < b->len) { memmove(b->p + w, b->p + rd, b->len - rd); w += b->len - rd; }
  b->len = w;
  b->p[b->len] = '\0';
}
/* Insert `text` into `b` at byte offset `at` (at most its length). */
void buf_insert_at(Buf *b, size_t at, const char *text) {
  if (!text || !text[0]) return;
  if (at > b->len) at = b->len;
  size_t tlen = strlen(text);
  if (b->p && text >= b->p && text < b->p + b->cap) {
    char *copy = sp_xmalloc(tlen + 1);
    memcpy(copy, text, tlen + 1);
    buf_insert_at(b, at, copy);
    free(copy);
    return;
  }
  if (b->len + tlen + 1 > b->cap) buf_grow(b, b->len + tlen + 1);
  memmove(b->p + at + tlen, b->p + at, b->len - at);
  memcpy(b->p + at, text, tlen);
  b->len += tlen;
  b->p[b->len] = '\0';
}
/* Fast direct formatter for the specifiers codegen uses almost exclusively
   (%s, %d, %u, %c, %%, %lld, %ld, %zu, %.*s); rolls back and falls back to
   vsnprintf on anything else (width, flags, floats, hex, NULL, self-alias). */
void buf_vappendf(Buf *b, const char *fmt, va_list ap) {
  va_list aq;
  va_copy(aq, ap);
  size_t start_len = b->len;
  const char *p = fmt;
  while (*p) {
    const char *q = p;
    while (*q && *q != '%') q++;
    if (q > p) {
      size_t n = (size_t)(q - p);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      memcpy(b->p + b->len, p, n);
      b->len += n;
    }
    if (!*q) break;
    p = q + 1;
    char ch = *p++;
    if (ch == 's') {
      const char *s = va_arg(ap, const char *);
      if (!s || (b->p && s >= b->p && s < b->p + b->cap)) goto fallback;
      size_t n = strlen(s);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      memcpy(b->p + b->len, s, n);
      b->len += n;
    } else if (ch == 'd') {
      int v = va_arg(ap, int);
      char num[24];
      unsigned int u = v < 0 ? (0u - (unsigned int)v) : (unsigned int)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'c') {
      char c = (char)va_arg(ap, int);
      if (b->len + 2 > b->cap) buf_grow(b, b->len + 2);
      b->p[b->len++] = c;
    } else if (ch == '%') {
      if (b->len + 2 > b->cap) buf_grow(b, b->len + 2);
      b->p[b->len++] = '%';
    } else if (ch == 'u') {
      unsigned int u = va_arg(ap, unsigned int);
      char num[24];
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'l' && p[0] == 'l' && p[1] == 'd') {
      p += 2;
      long long v = va_arg(ap, long long);
      char num[32];
      unsigned long long u = v < 0 ? (0ULL - (unsigned long long)v) : (unsigned long long)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10ULL)); u /= 10ULL; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'l' && p[0] == 'd') {
      p += 1;
      long v = va_arg(ap, long);
      char num[32];
      unsigned long u = v < 0 ? (0UL - (unsigned long)v) : (unsigned long)v;
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10UL)); u /= 10UL; } while (u);
      if (v < 0) num[k++] = '-';
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == 'z' && p[0] == 'u') {
      p += 1;
      size_t u = va_arg(ap, size_t);
      char num[32];
      int k = 0;
      do { num[k++] = (char)('0' + (u % 10u)); u /= 10u; } while (u);
      if (b->len + (size_t)k + 1 > b->cap) buf_grow(b, b->len + (size_t)k + 1);
      char *dst = b->p + b->len;
      for (int i = 0; i < k; i++) dst[i] = num[k - 1 - i];
      b->len += (size_t)k;
    } else if (ch == '.' && p[0] == '*' && p[1] == 's') {
      p += 2;
      int prec = va_arg(ap, int);
      const char *s = va_arg(ap, const char *);
      if (!s || prec < 0 || (b->p && s >= b->p && s < b->p + b->cap)) goto fallback;
      size_t n = strnlen(s, (size_t)prec);
      if (b->len + n + 1 > b->cap) buf_grow(b, b->len + n + 1);
      if (n) memcpy(b->p + b->len, s, n);
      b->len += n;
    } else {
      goto fallback;
    }
  }
  if (!b->p) buf_grow(b, 1);
  b->p[b->len] = '\0';
  va_end(aq);
  return;

fallback:
  b->len = start_len;
  if (b->p) b->p[start_len] = '\0';
  {
    char tmp[512];
    va_list ar;
    va_copy(ar, aq);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ar);
    va_end(ar);
    if (n >= 0) {
      if ((size_t)n < sizeof(tmp)) {
        buf_putn(b, tmp, (size_t)n);
      } else {
        char *big = sp_xmalloc((size_t)n + 1);
        vsnprintf(big, (size_t)n + 1, fmt, aq);
        buf_putn(b, big, (size_t)n);
        free(big);
      }
    }
  }
  va_end(aq);
}
/* Replace `b`'s text with the formatted one, reusing its storage. */
void buf_vsetf(Buf *b, const char *fmt, va_list ap) {
  b->len = 0;
  buf_vappendf(b, fmt, ap);
}
void buf_setf(Buf *b, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  buf_vsetf(b, fmt, ap);
  va_end(ap);
}
void buf_printf(Buf *b, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  buf_vappendf(b, fmt, ap);
  va_end(ap);
}
void emit_c_escaped_n(Buf *b, const char *s, size_t len) {
  for (size_t i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (ch == '\\' || ch == '"') buf_printf(b, "\\%c", ch);
    /* (`??-` is a trigraph, another character, in strict ISO C) */
    else if (ch == '?' && b->len && b->p[b->len - 1] == '?') buf_puts(b, "\\?");
    else if (ch == '\n') buf_puts(b, "\\n");
    else if (ch == '\t') buf_puts(b, "\\t");
    else if (ch == '\r') buf_puts(b, "\\r");
    else if (ch >= 0x20 && ch < 0x7f) buf_printf(b, "%c", ch);
    else buf_printf(b, "\\%03o", ch);
  }
}
void emit_c_escaped(Buf *b, const char *s) {
  if (s) emit_c_escaped_n(b, s, strlen(s));
}
