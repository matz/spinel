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
/* picolibc's getdelim (tinystdio, 1.8.10 and before) answers 0, not -1, at
   the end of the stream, and grows its buffer to the line's length, so a
   line that fills it has its NUL written one byte past the end. The
   runtime's getline and getdelim are this one. */
#include <errno.h>
#include <stdlib.h>
#include <sys/types.h>
static inline ssize_t sp_newlib_getdelim(char **line, size_t *cap, int delim, FILE *fp) {
  size_t len = 0;
  int c;
  if (!line || !cap || !fp) { errno = EINVAL; return -1; }
  if (!*line) *cap = 0;
  while ((c = getc(fp)) != EOF) {
    if (len + 2 > *cap) {
      size_t n = *cap ? *cap * 2 : 128;
      char *p = realloc(*line, n);
      if (!p) {   /* a read error, as glibc's: File#gets raises it */
        fp->flags |= __SERR;
        errno = ENOMEM;
        return -1;
      }
      *line = p;
      *cap = n;
    }
    (*line)[len++] = (char)c;
    if (c == delim) break;
  }
  if (len == 0) return -1;
  (*line)[len] = '\0';
  return (ssize_t)len;
}
#define getdelim(b, n, d, f) sp_newlib_getdelim(b, n, d, f)
#define getline(b, n, f) sp_newlib_getdelim(b, n, '\n', f)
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
