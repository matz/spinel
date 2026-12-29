/* Checked compiler allocators: exit(1) with an OOM message on failure.
   Kept separate from types.c so standalone compiler libraries (sp_buf, LIR)
   can link without pulling in the type and analysis tables. */
#ifndef SPINEL_SP_XALLOC_H
#define SPINEL_SP_XALLOC_H

#include <stddef.h>

void *sp_xmalloc(size_t n);
void *sp_xcalloc(size_t n, size_t sz);
void *sp_xrealloc(void *ptr, size_t n);
char *sp_xstrdup(const char *s);
void *sp_vec_grow(void *ptr, int *cap, int need, int init, size_t elem_sz);

#endif /* SPINEL_SP_XALLOC_H */
