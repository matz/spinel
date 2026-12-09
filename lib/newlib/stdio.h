#ifndef SP_NEWLIB_STDIO_H
#define SP_NEWLIB_STDIO_H
#include_next <stdio.h>
#ifdef __PICOLIBC__
#include <stdio-bufio.h>
_BEGIN_STD_C
FILE *popen(const char *, const char *);
int pclose(FILE *);
void flockfile(FILE *);
void funlockfile(FILE *);
_END_STD_C
#ifndef getc_unlocked
#define getc_unlocked(f) getc(f)
#endif
#ifndef putc_unlocked
#define putc_unlocked(c, f) putc(c, f)
#endif
static inline size_t __freadahead(FILE *fp) {
  size_t n = fp->unget ? 1 : 0;
  if (fp->flags & __SBUF) {
    struct __file_bufio *b = (struct __file_bufio *)fp;
    if (b->dir == __SRD && b->len > b->off) n += (size_t)(b->len - b->off);
  }
  return n;
}
#else
_BEGIN_STD_C
_ssize_t getline(char **, size_t *, FILE *);
_ssize_t getdelim(char **, size_t *, int, FILE *);
_END_STD_C
static inline size_t __freadahead(FILE *fp) {
  size_t n = fp->_r > 0 ? (size_t)fp->_r : 0;
  if (fp->_ub._base && fp->_ur > 0) n += (size_t)fp->_ur;
  return n;
}
#endif
#endif
