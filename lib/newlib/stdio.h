#ifndef SP_NEWLIB_STDIO_H
#define SP_NEWLIB_STDIO_H
#include_next <stdio.h>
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
