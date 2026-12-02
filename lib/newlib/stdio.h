#ifndef SP_NEWLIB_STDIO_H
#define SP_NEWLIB_STDIO_H
#include_next <stdio.h>
_BEGIN_STD_C
_ssize_t getline(char **, size_t *, FILE *);
_ssize_t getdelim(char **, size_t *, int, FILE *);
_END_STD_C
#define __freadahead(fp) ((size_t)((fp)->_r > 0 ? (fp)->_r : 0))
#endif
