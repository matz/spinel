#ifndef SP_NEWLIB_STDIO_EXT_H
#define SP_NEWLIB_STDIO_EXT_H
#ifdef __PICOLIBC__
#include <stdio.h>
static inline size_t __fpending(FILE *fp) {
  struct __file_bufio *b = (struct __file_bufio *)fp;
  return (fp->flags & __SBUF) && b->dir == __SWR && b->len > 0 ? (size_t)b->len : 0;
}
static inline void __fpurge(FILE *fp) {
  fp->unget = 0;
  if (fp->flags & __SBUF) {
    struct __file_bufio *b = (struct __file_bufio *)fp;
    b->len = 0;
    b->off = 0;
  }
}
#else
#include_next <stdio_ext.h>
#endif
#endif
