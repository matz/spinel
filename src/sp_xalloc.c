/* Checked compiler allocators (see sp_xalloc.h). */
#include "sp_xalloc.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *sp_xmalloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

void *sp_xcalloc(size_t n, size_t sz) {
  void *p = (n == 0 || sz == 0) ? calloc(1, 1) : calloc(n, sz);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

void *sp_xrealloc(void *ptr, size_t n) {
  void *p = realloc(ptr, n ? n : 1);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return p;
}

char *sp_xstrdup(const char *s) {
  size_t len = strlen(s) + 1;
  char *p = malloc(len);
  if (!p) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  memcpy(p, s, len);
  return p;
}

void *sp_vec_grow(void *ptr, int *cap, int need, int init, size_t elem_sz) {
  int nc = *cap > 0 ? *cap : (init > 0 ? init : 8);
  while (nc < need) nc = nc <= INT_MAX / 2 ? nc * 2 : need;
  if (elem_sz > 0 && (size_t)nc > SIZE_MAX / elem_sz) {
    fprintf(stderr, "spinel: out of memory\n");
    exit(1);
  }
  void *p = sp_xrealloc(ptr, (size_t)nc * elem_sz);
  *cap = nc;
  return p;
}
