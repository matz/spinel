/* sp_strlist.h -- reusable dynamic string lists (borrowed and owned).
 *
 * Replaces repeated hand-rolled `{ (const) char **v; int n, cap; }`
 * small-list structs and linear-search/append helpers across the compiler.
 */
#ifndef SPINEL_STRLIST_H
#define SPINEL_STRLIST_H

#include "types.h"
#include <stdlib.h>
#include <string.h>

/* ---- SpNameList: dynamic array of borrowed `const char *` pointers ---- */
typedef struct {
  const char **v;
  int n, cap;
} SpNameList;

static inline int sp_namelist_has(const SpNameList *s, const char *nm) {
  if (!nm) return 0;
  for (int i = 0; i < s->n; i++)
    if (sp_streq(s->v[i], nm)) return 1;
  return 0;
}

static inline void sp_namelist_push(SpNameList *s, const char *nm, int init_cap) {
  if (s->n >= s->cap) {
    s->cap = s->cap ? s->cap * 2 : (init_cap > 0 ? init_cap : 8);
    s->v = (const char **)sp_xrealloc(s->v, sizeof(const char *) * (size_t)s->cap);
  }
  s->v[s->n++] = nm;
}

/* Deduplicating append of borrowed pointer `nm` (ignores NULL). Returns 1 if added. */
static inline int sp_namelist_add(SpNameList *s, const char *nm, int init_cap) {
  if (!nm || sp_namelist_has(s, nm)) return 0;
  sp_namelist_push(s, nm, init_cap);
  return 1;
}

static inline void sp_namelist_free(SpNameList *s) {
  free(s->v);
  s->v = NULL;
  s->n = s->cap = 0;
}

/* ---- SpOwnedStrList: dynamic array of owned (heap-allocated) `char *` strings ---- */
typedef struct {
  char **v;
  int n, cap;
} SpOwnedStrList;

static inline int sp_owned_strlist_has(const SpOwnedStrList *s, const char *nm) {
  if (!nm) return 0;
  for (int i = 0; i < s->n; i++)
    if (sp_streq(s->v[i], nm)) return 1;
  return 0;
}

static inline int sp_owned_strlist_has_n(const SpOwnedStrList *s, const char *nm, size_t len) {
  if (!nm) return 0;
  for (int i = 0; i < s->n; i++)
    if (strlen(s->v[i]) == len && memcmp(s->v[i], nm, len) == 0) return 1;
  return 0;
}

static inline void sp_owned_strlist_grow(SpOwnedStrList *s, int init_cap) {
  if (s->n >= s->cap) {
    s->cap = s->cap ? s->cap * 2 : (init_cap > 0 ? init_cap : 8);
    s->v = (char **)sp_xrealloc(s->v, sizeof(char *) * (size_t)s->cap);
  }
}

/* Deduplicating append of a heap copy of `nm` (ignores NULL). Returns 1 if added. */
static inline int sp_owned_strlist_add_copy(SpOwnedStrList *s, const char *nm, int init_cap) {
  if (!nm || sp_owned_strlist_has(s, nm)) return 0;
  sp_owned_strlist_grow(s, init_cap);
  s->v[s->n++] = sp_xstrdup(nm);
  return 1;
}

/* Deduplicating append of a heap copy of slice `nm[0..len)`. Returns 1 if added. */
static inline int sp_owned_strlist_add_copy_n(SpOwnedStrList *s, const char *nm, size_t len, int init_cap) {
  if (!nm || sp_owned_strlist_has_n(s, nm, len)) return 0;
  sp_owned_strlist_grow(s, init_cap);
  char *copy = (char *)sp_xmalloc(len + 1);
  memcpy(copy, nm, len);
  copy[len] = '\0';
  s->v[s->n++] = copy;
  return 1;
}

static inline void sp_owned_strlist_clear(SpOwnedStrList *s) {
  for (int i = 0; i < s->n; i++) free(s->v[i]);
  s->n = 0;
}

static inline void sp_owned_strlist_free(SpOwnedStrList *s) {
  sp_owned_strlist_clear(s);
  free(s->v);
  s->v = NULL;
  s->cap = 0;
}

#endif
