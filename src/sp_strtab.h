/* sp_strtab.h -- reusable open-addressed string sets and string->int maps.
 *
 * Replaces repeated hand-rolled linear-probing tables across the compiler.
 * All tables use power-of-2 capacities and sp_strhash/sp_strnhash from types.h.
 */
#ifndef SPINEL_STRTAB_H
#define SPINEL_STRTAB_H

#include "types.h"
#include <stdlib.h>
#include <string.h>

/* ---- SpStrSet: unordered open-addressed string set (owned or borrowed) ---- */
typedef struct {
  char **slots;
  int n, cap;
} SpStrSet;

static inline int sp_strset_has(const SpStrSet *s, const char *k) {
  if (!s->cap || !k) return 0;
  unsigned mask = (unsigned)(s->cap - 1);
  for (unsigned j = sp_strhash(k) & mask; s->slots[j]; j = (j + 1) & mask)
    if (sp_streq(s->slots[j], k)) return 1;
  return 0;
}

static inline void sp_strset_grow(SpStrSet *s, int init_cap) {
  int ncap = s->cap ? s->cap * 2 : (init_cap > 0 ? init_cap : 64);
  char **nv = (char **)sp_xcalloc((size_t)ncap, sizeof(char *));
  unsigned mask = (unsigned)(ncap - 1);
  for (int i = 0; i < s->cap; i++) {
    if (!s->slots[i]) continue;
    unsigned j = sp_strhash(s->slots[i]) & mask;
    while (nv[j]) j = (j + 1) & mask;
    nv[j] = s->slots[i];
  }
  free(s->slots);
  s->slots = nv;
  s->cap = ncap;
}

/* Insert borrowed pointer `k` (caller retains lifetime). Returns 1 if newly added. */
static inline int sp_strset_add_ref(SpStrSet *s, const char *k, int init_cap) {
  if (!k) return 0;
  if (s->n * 2 >= s->cap) sp_strset_grow(s, init_cap);
  unsigned mask = (unsigned)(s->cap - 1);
  unsigned j = sp_strhash(k) & mask;
  while (s->slots[j]) {
    if (sp_streq(s->slots[j], k)) return 0;
    j = (j + 1) & mask;
  }
  s->slots[j] = (char *)k;
  s->n++;
  return 1;
}

/* Insert an owned copy of `k` (freed by sp_strset_clear_owned / sp_strset_free_owned). */
static inline int sp_strset_add_copy(SpStrSet *s, const char *k, int init_cap) {
  if (!k) return 0;
  if (s->n * 2 >= s->cap) sp_strset_grow(s, init_cap);
  unsigned mask = (unsigned)(s->cap - 1);
  unsigned j = sp_strhash(k) & mask;
  while (s->slots[j]) {
    if (sp_streq(s->slots[j], k)) return 0;
    j = (j + 1) & mask;
  }
  s->slots[j] = sp_xstrdup(k);
  s->n++;
  return 1;
}

static inline void sp_strset_clear_owned(SpStrSet *s) {
  for (int i = 0; i < s->cap; i++) { free(s->slots[i]); s->slots[i] = NULL; }
  s->n = 0;
}

static inline void sp_strset_free_owned(SpStrSet *s) {
  sp_strset_clear_owned(s);
  free(s->slots);
  s->slots = NULL;
  s->cap = 0;
}

static inline void sp_strset_free_refs(SpStrSet *s) {
  free(s->slots);
  s->slots = NULL;
  s->n = s->cap = 0;
}

/* ---- SpStrIdxSet: insertion-ordered owned string set with O(1) lookup ---- */
typedef struct {
  char **key;
  int n, cap;
  int *slot;
  int nslot;
} SpStrIdxSet;

static inline int sp_stridx_find(const SpStrIdxSet *s, const char *k) {
  if (!s->nslot || !k) return -1;
  unsigned mask = (unsigned)(s->nslot - 1);
  for (unsigned i = sp_strhash(k) & mask;; i = (i + 1) & mask) {
    int at = s->slot[i];
    if (at < 0) return -1;
    if (sp_streq(s->key[at], k)) return at;
  }
}

static inline void sp_stridx_place(SpStrIdxSet *s, int at) {
  unsigned mask = (unsigned)(s->nslot - 1);
  unsigned i = sp_strhash(s->key[at]) & mask;
  while (s->slot[i] >= 0) i = (i + 1) & mask;
  s->slot[i] = at;
}

/* Returns 1 when `k` was not in the set before. */
static inline int sp_stridx_add(SpStrIdxSet *s, const char *k) {
  if (!k || sp_stridx_find(s, k) >= 0) return 0;
  if (s->n == s->cap) {
    s->cap = s->cap ? s->cap * 2 : 64;
    s->key = (char **)sp_xrealloc(s->key, sizeof(char *) * (size_t)s->cap);
  }
  s->key[s->n++] = sp_xstrdup(k);
  if (s->n * 2 > s->nslot) {
    s->nslot = s->nslot ? s->nslot * 2 : 128;
    s->slot = (int *)sp_xrealloc(s->slot, sizeof(int) * (size_t)s->nslot);
    for (int i = 0; i < s->nslot; i++) s->slot[i] = -1;
    for (int i = 0; i < s->n; i++) sp_stridx_place(s, i);
  } else {
    sp_stridx_place(s, s->n - 1);
  }
  return 1;
}

static inline void sp_stridx_free(SpStrIdxSet *s) {
  for (int i = 0; i < s->n; i++) free(s->key[i]);
  free(s->key);
  free(s->slot);
  memset(s, 0, sizeof *s);
}

/* ---- SpStrIntMap: open-addressed string -> int map (supports slice lookup) ---- */
typedef struct {
  const char **key;
  size_t *klen;
  int *val;
  size_t cap, n;
} SpStrIntMap;

static inline int sp_strint_get_n(const SpStrIntMap *m, const char *s, size_t l, int not_found) {
  if (!m->cap || !s) return not_found;
  size_t mask = m->cap - 1;
  size_t i = (size_t)sp_strnhash(s, (unsigned)l) & mask;
  for (; m->key[i]; i = (i + 1) & mask)
    if (m->klen[i] == l && memcmp(m->key[i], s, l) == 0) return m->val[i];
  return not_found;
}

static inline int sp_strint_get(const SpStrIntMap *m, const char *s, int not_found) {
  if (!m->cap || !s) return not_found;
  return sp_strint_get_n(m, s, strlen(s), not_found);
}

static inline void sp_strint_grow(SpStrIntMap *m, size_t init_cap) {
  size_t ncap = m->cap ? m->cap * 2 : (init_cap ? init_cap : 256);
  const char **nk = (const char **)sp_xcalloc(ncap, sizeof *nk);
  size_t *nl = (size_t *)sp_xcalloc(ncap, sizeof *nl);
  int *nv = (int *)sp_xcalloc(ncap, sizeof *nv);
  size_t mask = ncap - 1;
  for (size_t i = 0; i < m->cap; i++) {
    if (!m->key[i]) continue;
    size_t j = (size_t)sp_strnhash(m->key[i], (unsigned)m->klen[i]) & mask;
    while (nk[j]) j = (j + 1) & mask;
    nk[j] = m->key[i]; nl[j] = m->klen[i]; nv[j] = m->val[i];
  }
  free(m->key); free(m->klen); free(m->val);
  m->key = nk; m->klen = nl; m->val = nv; m->cap = ncap;
}

static inline void sp_strint_put_ref(SpStrIntMap *m, const char *s, int v, size_t init_cap) {
  if ((m->n + 1) * 2 > m->cap) sp_strint_grow(m, init_cap);
  size_t l = strlen(s);
  size_t mask = m->cap - 1;
  size_t i = (size_t)sp_strnhash(s, (unsigned)l) & mask;
  for (; m->key[i]; i = (i + 1) & mask)
    if (m->klen[i] == l && memcmp(m->key[i], s, l) == 0) { m->val[i] = v; return; }
  m->key[i] = s; m->klen[i] = l; m->val[i] = v; m->n++;
}

static inline void sp_strint_put_copy(SpStrIntMap *m, const char *s, int v, size_t init_cap) {
  if ((m->n + 1) * 2 > m->cap) sp_strint_grow(m, init_cap);
  size_t l = strlen(s);
  size_t mask = m->cap - 1;
  size_t i = (size_t)sp_strnhash(s, (unsigned)l) & mask;
  for (; m->key[i]; i = (i + 1) & mask)
    if (m->klen[i] == l && memcmp(m->key[i], s, l) == 0) { m->val[i] = v; return; }
  m->key[i] = sp_xstrdup(s); m->klen[i] = l; m->val[i] = v; m->n++;
}

static inline void sp_strint_clear_owned(SpStrIntMap *m) {
  for (size_t i = 0; i < m->cap; i++) { free((char *)m->key[i]); m->key[i] = NULL; }
  m->n = 0;
}

static inline void sp_strint_free_refs(SpStrIntMap *m) {
  free(m->key); free(m->klen); free(m->val);
  memset(m, 0, sizeof *m);
}

static inline void sp_strint_free_owned(SpStrIntMap *m) {
  sp_strint_clear_owned(m);
  sp_strint_free_refs(m);
}

#endif
