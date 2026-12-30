/* Growable NUL-terminated output buffer shared across analysis, Layer 1,
   and codegen. */
#ifndef SPINEL_SP_BUF_H
#define SPINEL_SP_BUF_H

#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct { char *p; size_t len, cap; } Buf;
/* A span of a Buf's text: off, len bytes (buf_erase_ranges). */
typedef struct { size_t off, len; } BufRange;

void buf_reserve(Buf *b, size_t extra);
void buf_putn(Buf *b, const char *s, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_erase(Buf *b, size_t off, size_t n);
void buf_erase_ranges(Buf *b, BufRange *r, int n);
void buf_insert_at(Buf *b, size_t at, const char *text);   /* text into b at byte offset at */
void buf_printf(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void buf_setf(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void buf_vappendf(Buf *b, const char *fmt, va_list ap);
void buf_vsetf(Buf *b, const char *fmt, va_list ap);
void emit_c_escaped_n(Buf *b, const char *s, size_t len);
void emit_c_escaped(Buf *b, const char *s);

static inline void buf_drain_to(Buf *src, Buf *dst) {
  if (src->p) { buf_puts(dst, src->p); free(src->p); src->p = NULL; src->len = src->cap = 0; }
}

#endif /* SPINEL_SP_BUF_H */
