/* sp_hash.c -- cold CRUD ops for the 4 non-poly-valued typed hashes (see
 * sp_hash.h). None of these types are hot in optcarrot, so the whole
 * surface -- not just materializers -- lives here rather than in
 * spinel_rt.h. sp_gc_alloc / sp_mark_string / sp_str_hash / sp_str_eq /
 * sp_inspect_container are lib-visible. */
#include "sp_hash.h"

/* D3b-ii: a nil VALUE of an Integer-valued typed hash is a bit per slot
   (sp_types.h `vnil`, NULL until the first nil value). The test is one
   pointer load and branch on paths that already probe. */
#define SP_HV_NIL(h, idx) (SP_UNLIKELY((h)->vnil != NULL) && sp_nilbit_get((h)->vnil, (idx)))

/* a plain read met a nil value: the emitter took the hash for nil-free */
SP_NORETURN SP_COLD void sp_raise_hash_nil_value(void) {
  sp_raise_cls("TypeError",
               "nil value read as an Integer from a hash Spinel typed with Integer values "
               "(the hash was not marked for nil values)");
  for (;;) {}
}

/* Open-addressing backward-shift condition on delete: entry at `j` whose
   natural bucket is `nj` must shift back into the vacated slot `idx` when
   `idx` lies cyclically in `[nj, j)`. */
static inline int sp_hash_should_shift(sp_int idx, sp_int j, sp_int nj) {
  return (j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j);
}

/* Pre-size a StrArray to n elements (using inline storage when n <= SP_STRARR_INLINE). */
static sp_StrArray *sp_hash_str_arr_new_cap(sp_int n) {
  sp_StrArray *a = sp_StrArray_new();
  if (n > SP_STRARR_INLINE) {
    if ((uintmax_t)n > SIZE_MAX / sizeof(sp_strelem)) sp_oom_die();
    sp_strelem *nd = (sp_strelem *)sp_pl_alloc(sizeof(sp_strelem) * (size_t)n);
    if (!nd) sp_oom_die();
    a->data = nd;
    a->cap = n;
    sp_gc_payload_resize(a, 0, sizeof(sp_strelem) * (size_t)n);
  }
  return a;
}

/* ---- Key-kind policies (STR: const char * with NULL empty; INT: sp_int with used[]) ---- */

#define SP_HK_STR_TYPE                  const char *
#define SP_HK_STR_HASH(mask, k)         ((sp_int)(sp_str_hash(k) & (mask)))
#define SP_HK_STR_EQ(a, b)              sp_str_probe_eq((a), (b))
#define SP_HK_STR_OCC(h, i)             ((h)->keys[i] != NULL)
#define SP_HK_STR_MARK_OCC(h, i)        ((void)0)
#define SP_HK_STR_CLR_SLOT(h, i)        ((h)->keys[i] = NULL)
#define SP_HK_STR_CLR_ALL(h)            memset((h)->keys, 0, (size_t)(h)->cap * sizeof(*(h)->keys))
#define SP_HK_STR_ORDER_DROP(o, len, k) sp_order_drop_str((o), (len), (k))
#define SP_HK_STR_ALLOC_KEYS(cap)       ((const char **)sp_pl_zalloc((size_t)(cap) * sizeof(const char *)))
#define SP_HK_STR_ALLOC_KEYS_RAW(cap)   ((const char **)sp_pl_alloc((size_t)(cap) * sizeof(const char *)))
#define SP_HK_STR_ALLOC_USED(h)         ((void)0)
#define SP_HK_STR_CLONE_USED(r, h, cap) ((void)0)
#define SP_HK_STR_FREE_USED(h)          ((void)0)
#define SP_HK_STR_SAVE_USED(h, ou)      ((void)0)
#define SP_HK_STR_OLD_OCC(ok, ou, i)    ((ok)[i] != NULL)
#define SP_HK_STR_FREE_OLD_USED(ou)     ((void)0)
#define SP_HK_STR_SLOT_USED             ((size_t)0)
#define SP_HK_STR_ROOT(k)               SP_GC_ROOT_STR(k)
#define SP_HK_STR_WB(h)                 sp_gc_wb((void *)(h))
#define SP_HK_STR_CHECK_KEY(k)          do { if (!(k)) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return; } } while (0)
#define SP_HK_STR_OWN_KEY(h, k)         do { (k) = sp_hash_key_str(k); sp_gc_wb((void *)(h)); } while (0)
#define SP_HK_STR_ARR_TYPE              sp_StrArray
#define SP_HK_STR_ARR_NEW_CAP(n)        sp_hash_str_arr_new_cap(n)
#define SP_HK_STR_ARR_PUSH(a, k)        sp_StrArray_push_e((a), sp_String_key_handle(k))
#define SP_HK_STR_BOX(k)                sp_box_str_new(k)

#define SP_HK_INT_TYPE                  sp_int
#define SP_HK_INT_HASH(mask, k)         _sp_istr_idx((mask), (k))
#define SP_HK_INT_EQ(a, b)              ((a) == (b))
#define SP_HK_INT_OCC(h, i)             ((h)->used[i])
#define SP_HK_INT_MARK_OCC(h, i)        ((h)->used[i] = TRUE)
#define SP_HK_INT_CLR_SLOT(h, i)        ((h)->used[i] = FALSE)
#define SP_HK_INT_CLR_ALL(h)            memset((h)->used, 0, (size_t)(h)->cap * sizeof(*(h)->used))
#define SP_HK_INT_ORDER_DROP(o, len, k) sp_order_drop_int((o), (len), (k))
#define SP_HK_INT_ALLOC_KEYS(cap)       ((sp_int *)sp_pl_alloc((size_t)(cap) * sizeof(sp_int)))
#define SP_HK_INT_ALLOC_KEYS_RAW(cap)   ((sp_int *)sp_pl_alloc((size_t)(cap) * sizeof(sp_int)))
#define SP_HK_INT_ALLOC_USED(h)         ((h)->used = (sp_bool *)sp_pl_zalloc((size_t)(h)->cap * sizeof(sp_bool)))
#define SP_HK_INT_CLONE_USED(r, h, cap) do { (r)->used = (sp_bool *)sp_pl_alloc((size_t)(cap) * sizeof(sp_bool)); memcpy((r)->used, (h)->used, (size_t)(cap) * sizeof(sp_bool)); } while (0)
#define SP_HK_INT_FREE_USED(h)          sp_pl_free((h)->used)
#define SP_HK_INT_SAVE_USED(h, ou)      sp_bool *ou = (h)->used
#define SP_HK_INT_OLD_OCC(ok, ou, i)    ((ou)[i])
#define SP_HK_INT_FREE_OLD_USED(ou)     sp_pl_free(ou)
#define SP_HK_INT_SLOT_USED             sizeof(sp_bool)
#define SP_HK_INT_ROOT(k)               ((void)0)
#define SP_HK_INT_WB(h)                 ((void)0)
#define SP_HK_INT_CHECK_KEY(k)          ((void)0)
#define SP_HK_INT_OWN_KEY(h, k)         ((void)0)
#define SP_HK_INT_ARR_TYPE              sp_IntArray
#define SP_HK_INT_ARR_NEW_CAP(n)        sp_IntArray_new_cap(n)
#define SP_HK_INT_ARR_PUSH(a, k)        sp_IntArray_push((a), (k))
#define SP_HK_INT_BOX(k)                sp_box_int(k)

/* ---- Shared probe / metadata ops (common to all 4 typed hashes) ----
   Hashing and comparing keys allocate nothing, so pure lookups (_slot,
   _has_key, _get, _vget, _oget, _get_e, _fetch_or) need no temporary GC
   roots, including while value? scans the table. */

#define SP_HASH_DEFINE_PROBE(T, KK) \
  static sp_int T##_slot(T *h, SP_HK_##KK##_TYPE k) { \
    if (!h) return -1; \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) return idx; \
      idx = (idx + 1) & h->mask; \
    } \
    return -1; \
  } \
  sp_bool T##_has_key(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("key?"); \
    return T##_slot(h, k) >= 0; \
  } \
  sp_int T##_length(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("length"); \
    return h->len; \
  } \
  SP_HK_##KK##_ARR_TYPE *T##_keys(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("keys"); \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ARR_TYPE *a = SP_HK_##KK##_ARR_NEW_CAP(h->len); \
    SP_GC_ROOT(a); \
    for (sp_int i = 0; i < h->len; i++) SP_HK_##KK##_ARR_PUSH(a, h->order[i]); \
    return a; \
  }

/* ---- Integer-valued typed hashes (sp_StrIntHash, sp_IntIntHash) ----
   Carry `default_nil` (TRUE for {} / {k=>v}, FALSE for Hash.new(N), #801)
   and a lazy `vnil` nil-value bitmap (D3b-ii). */

#define SP_HASH_DEFINE_INT_VAL(T, KK, SCAN) \
  SP_HASH_DEFINE_PROBE(T, KK) \
  static const size_t T##_slot_bytes = \
      2 * sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_int) + SP_HK_##KK##_SLOT_USED; \
  void T##_fin(void *p) { \
    T *h = (T *)p; \
    sp_gc_payload_resize(h, (size_t)h->cap * T##_slot_bytes, 0); \
    sp_pl_free(h->keys); \
    sp_pl_free(h->vals); \
    sp_pl_free(h->order); \
    SP_HK_##KK##_FREE_USED(h); \
    sp_pl_free(h->vnil); \
  } \
  static void T##_init_cap(T *h, sp_int cap) { \
    h->cap = cap; \
    h->mask = cap - 1; \
    h->keys = SP_HK_##KK##_ALLOC_KEYS(h->cap); \
    h->vals = (sp_int *)sp_pl_alloc((size_t)h->cap * sizeof(sp_int)); \
    h->order = (SP_HK_##KK##_TYPE *)sp_pl_alloc((size_t)h->cap * sizeof(SP_HK_##KK##_TYPE)); \
    SP_HK_##KK##_ALLOC_USED(h); \
    h->len = 0; \
    h->default_v = 0; \
    h->default_nil = TRUE; \
    h->vnil = NULL; \
    sp_gc_payload_resize(h, 0, (size_t)h->cap * T##_slot_bytes); \
  } \
  void T##_init_embedded(T *h) { T##_init_cap(h, SP_HASH_INIT_CAP); } \
  T *T##_new(void) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_embedded(h); \
    return h; \
  } \
  T *T##_new_cap(sp_int n) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(h, sp_hash_cap_for(n)); \
    return h; \
  } \
  T *T##_new_with_default(sp_int d) { \
    T *h = T##_new(); \
    h->default_v = d; \
    h->default_nil = FALSE; \
    return h; \
  } \
  void T##_grow(T *h) { \
    SP_GC_ROOT(h); \
    sp_int oc = h->cap; \
    SP_HK_##KK##_TYPE *ok = h->keys; \
    sp_int *ov = h->vals; \
    SP_HK_##KK##_SAVE_USED(h, ou); \
    uint64_t *ovn = h->vnil; \
    h->cap *= 2; \
    h->mask = h->cap - 1; \
    h->keys = SP_HK_##KK##_ALLOC_KEYS(h->cap); \
    h->vals = (sp_int *)sp_pl_alloc((size_t)h->cap * sizeof(sp_int)); \
    h->order = (SP_HK_##KK##_TYPE *)sp_pl_realloc(h->order, (size_t)h->cap * sizeof(SP_HK_##KK##_TYPE)); \
    SP_HK_##KK##_ALLOC_USED(h); \
    h->vnil = ovn ? sp_nilbits_new(h, h->cap) : NULL; \
    for (sp_int i = 0; i < oc; i++) { \
      if (!SP_HK_##KK##_OLD_OCC(ok, ou, i)) continue; \
      sp_int idx = SP_HK_##KK##_HASH(h->mask, ok[i]); \
      while (SP_HK_##KK##_OCC(h, idx)) idx = (idx + 1) & h->mask; \
      SP_HK_##KK##_MARK_OCC(h, idx); \
      h->keys[idx] = ok[i]; \
      h->vals[idx] = ov[i]; \
      if (ovn && sp_nilbit_get(ovn, i)) sp_nilbit_set(h->vnil, idx); \
    } \
    sp_pl_free(ok); \
    sp_pl_free(ov); \
    SP_HK_##KK##_FREE_OLD_USED(ou); \
    if (ovn) sp_nilbits_free(h, ovn, oc); \
    sp_gc_payload_resize(h, (size_t)oc * T##_slot_bytes, (size_t)h->cap * T##_slot_bytes); \
  } \
  sp_int T##_get(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int idx = T##_slot(h, k); \
    if (idx >= 0) { \
      if (SP_HV_NIL(h, idx)) sp_raise_hash_nil_value(); \
      return h->vals[idx]; \
    } \
    return h->default_v; \
  } \
  sp_oint T##_vget(T *h, SP_HK_##KK##_TYPE k) { \
    sp_int idx = T##_slot(h, k); \
    if (idx < 0 || SP_HV_NIL(h, idx)) return sp_oint_nil(); \
    return sp_oint_of(h->vals[idx]); \
  } \
  sp_oint T##_oget(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int idx = T##_slot(h, k); \
    if (idx >= 0) return SP_HV_NIL(h, idx) ? sp_oint_nil() : sp_oint_of(h->vals[idx]); \
    return h->default_nil ? sp_oint_nil() : sp_oint_of(h->default_v); \
  } \
  sp_oint T##_fetch_or(T *h, SP_HK_##KK##_TYPE k, sp_oint d) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    if (idx >= 0) return SP_HV_NIL(h, idx) ? sp_oint_nil() : sp_oint_of(h->vals[idx]); \
    return d; \
  } \
  sp_int T##_opw_slot(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    return T##_slot(h, k); \
  } \
  void T##_set(T *h, SP_HK_##KK##_TYPE k, sp_int v) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_HK_##KK##_CHECK_KEY(k); \
    SP_HK_##KK##_WB(h); \
    if (h->len * 2 >= h->cap) T##_grow(h); \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
        h->vals[idx] = v; \
        if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, idx); \
        return; \
      } \
      idx = (idx + 1) & h->mask; \
    } \
    SP_HK_##KK##_OWN_KEY(h, k); \
    SP_HK_##KK##_MARK_OCC(h, idx); \
    h->keys[idx] = k; \
    h->vals[idx] = v; \
    if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, idx); \
    h->order[h->len++] = k; \
  } \
  void T##_set_nil(T *h, SP_HK_##KK##_TYPE k) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    T##_set(h, k, 0); \
    sp_int idx = T##_slot(h, k); \
    if (idx < 0) return; \
    if (!h->vnil) h->vnil = sp_nilbits_new(h, h->cap); \
    sp_nilbit_set(h->vnil, idx); \
  } \
  sp_bool T##_has_value(T *h, sp_int v) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("value?"); \
    if (h->len == 0) return FALSE; \
    if (h->cap <= 32 || h->len * 4 >= h->cap) { \
      for (sp_int i = 0; i < h->cap; i++) { \
        if (SP_HK_##KK##_OCC(h, i) && !SP_HV_NIL(h, i) && h->vals[i] == v) return TRUE; \
      } \
    } else { \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot(h, h->order[i]); \
        if (idx >= 0 && !SP_HV_NIL(h, idx) && h->vals[idx] == v) return TRUE; \
      } \
    } \
    return FALSE; \
  } \
  sp_bool T##_has_nil_value(T *h) { \
    if (!h || !h->vnil || h->len == 0) return FALSE; \
    size_t words = sp_nilbits_words(h->cap); \
    for (size_t w = 0; w < words; w++) { \
      if (h->vnil[w]) return TRUE; \
    } \
    return FALSE; \
  } \
  sp_oint T##_delete_o(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("delete"); \
    uint64_t *vn = h->vnil; \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
        sp_oint removed = (SP_UNLIKELY(vn != NULL) && sp_nilbit_get(vn, idx)) ? sp_oint_nil() : sp_oint_of(h->vals[idx]); \
        SP_HK_##KK##_ORDER_DROP(h->order, h->len, h->keys[idx]); \
        SP_HK_##KK##_CLR_SLOT(h, idx); \
        h->vals[idx] = 0; \
        if (vn) sp_nilbit_clr(vn, idx); \
        h->len--; \
        sp_int j = (idx + 1) & h->mask; \
        while (SP_HK_##KK##_OCC(h, j)) { \
          sp_int nj = SP_HK_##KK##_HASH(h->mask, h->keys[j]); \
          if (sp_hash_should_shift(idx, j, nj)) { \
            h->keys[idx] = h->keys[j]; \
            h->vals[idx] = h->vals[j]; \
            SP_HK_##KK##_MARK_OCC(h, idx); \
            if (vn) { \
              if (sp_nilbit_get(vn, j)) sp_nilbit_set(vn, idx); \
              sp_nilbit_clr(vn, j); \
            } \
            SP_HK_##KK##_CLR_SLOT(h, j); \
            h->vals[j] = 0; \
            idx = j; \
          } \
          j = (j + 1) & h->mask; \
        } \
        return removed; \
      } \
      idx = (idx + 1) & h->mask; \
    } \
    return sp_oint_nil(); \
  } \
  void T##_delete(T *h, SP_HK_##KK##_TYPE k) { \
    (void)T##_delete_o(h, k); \
  } \
  sp_IntArray *T##_values(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("values"); \
    SP_GC_ROOT(h); \
    sp_IntArray *a = sp_IntArray_new_cap(h->len); \
    SP_GC_ROOT(a); \
    for (sp_int i = 0; i < h->len; i++) sp_IntArray_push_o(a, T##_vget(h, h->order[i])); \
    return a; \
  } \
  T *T##_dup(T *h) { \
    if (!h) return NULL; \
    SP_GC_ROOT(h); \
    if (h->len == 0) { \
      T *r = T##_new(); \
      r->default_v = h->default_v; \
      r->default_nil = h->default_nil; \
      return r; \
    } \
    if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) { \
      T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      sp_int cap = h->cap; \
      r->cap = cap; \
      r->mask = h->mask; \
      r->len = h->len; \
      r->keys = SP_HK_##KK##_ALLOC_KEYS_RAW(cap); \
      r->vals = (sp_int *)sp_pl_alloc((size_t)cap * sizeof(sp_int)); \
      r->order = (SP_HK_##KK##_TYPE *)sp_pl_alloc((size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(r->keys, h->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(r->vals, h->vals, (size_t)cap * sizeof(sp_int)); \
      memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_CLONE_USED(r, h, cap); \
      r->default_v = h->default_v; \
      r->default_nil = h->default_nil; \
      r->vnil = NULL; \
      sp_gc_payload_resize(r, 0, (size_t)cap * T##_slot_bytes); \
      if (SP_UNLIKELY(h->vnil != NULL) && T##_has_nil_value(h)) { \
        r->vnil = sp_nilbits_new(r, cap); \
        memcpy(r->vnil, h->vnil, sp_nilbits_words(cap) * sizeof(uint64_t)); \
      } \
      return r; \
    } \
    T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(r, sp_hash_cap_for(h->len)); \
    r->default_v = h->default_v; \
    r->default_nil = h->default_nil; \
    memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
    r->len = h->len; \
    if (SP_UNLIKELY(h->vnil != NULL) && T##_has_nil_value(h)) r->vnil = sp_nilbits_new(r, r->cap); \
    for (sp_int i = 0; i < h->cap; i++) { \
      if (!SP_HK_##KK##_OCC(h, i)) continue; \
      sp_int idx = SP_HK_##KK##_HASH(r->mask, h->keys[i]); \
      while (SP_HK_##KK##_OCC(r, idx)) idx = (idx + 1) & r->mask; \
      SP_HK_##KK##_MARK_OCC(r, idx); \
      r->keys[idx] = h->keys[i]; \
      r->vals[idx] = h->vals[i]; \
      if (r->vnil && sp_nilbit_get(h->vnil, i)) sp_nilbit_set(r->vnil, idx); \
    } \
    return r; \
  } \
  T *T##_merge(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("merge"); \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (a == b) return T##_dup(a); \
    T *r = T##_dup(a); \
    if (b && b->len > 0) { \
      SP_GC_ROOT(r); \
      for (sp_int i = 0; i < b->len; i++) { \
        SP_HK_##KK##_TYPE k = b->order[i]; \
        sp_int bi = T##_slot(b, k); \
        if (bi >= 0) { \
          if (SP_HV_NIL(b, bi)) T##_set_nil(r, k); \
          else T##_set(r, k, b->vals[bi]); \
        } \
      } \
    } \
    return r; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    if (!b || a == b) return; \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    for (sp_int i = 0; i < b->len; i++) { \
      SP_HK_##KK##_TYPE k = b->order[i]; \
      sp_int bi = T##_slot(b, k); \
      if (bi >= 0) { \
        if (SP_HV_NIL(b, bi)) T##_set_nil(a, k); \
        else T##_set(a, k, b->vals[bi]); \
      } \
    } \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h == o) return h; \
    SP_GC_ROOT(h); \
    SP_GC_ROOT(o); \
    SP_HK_##KK##_CLR_ALL(h); \
    if (h->vnil) memset(h->vnil, 0, sp_nilbits_words(h->cap) * sizeof(uint64_t)); \
    h->len = 0; \
    if (o) { \
      for (sp_int i = 0; i < o->len; i++) { \
        SP_HK_##KK##_TYPE k = o->order[i]; \
        sp_int oi = T##_slot(o, k); \
        if (oi >= 0) { \
          if (SP_HV_NIL(o, oi)) T##_set_nil(h, k); \
          else T##_set(h, k, o->vals[oi]); \
        } \
      } \
    } \
    return h; \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    SP_HK_##KK##_CLR_ALL(h); \
    if (h->vnil) memset(h->vnil, 0, sp_nilbits_words(h->cap) * sizeof(uint64_t)); \
    h->len = 0; \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    if (a->len == 0) return TRUE; \
    if (a->cap <= 32 || a->len * 4 >= a->cap) { \
      for (sp_int i = 0; i < a->cap; i++) { \
        if (!SP_HK_##KK##_OCC(a, i)) continue; \
        sp_int bi = T##_slot(b, a->keys[i]); \
        if (bi < 0) return FALSE; \
        int an = SP_HV_NIL(a, i), bn = SP_HV_NIL(b, bi); \
        if (an != bn || (!an && a->vals[i] != b->vals[bi])) return FALSE; \
      } \
    } else { \
      for (sp_int i = 0; i < a->len; i++) { \
        SP_HK_##KK##_TYPE k = a->order[i]; \
        sp_int ai = T##_slot(a, k), bi = T##_slot(b, k); \
        if (ai < 0 || bi < 0) return FALSE; \
        int an = SP_HV_NIL(a, ai), bn = SP_HV_NIL(b, bi); \
        if (an != bn || (!an && a->vals[ai] != b->vals[bi])) return FALSE; \
      } \
    } \
    return TRUE; \
  }

/* ---- String-valued typed hashes (sp_StrStrHash, sp_IntStrHash) ---- */

#define SP_HASH_DEFINE_STR_VAL(T, KK, SCAN, ENV_SET, ENV_DEL, ENV_CLR) \
  SP_HASH_DEFINE_PROBE(T, KK) \
  static const size_t T##_slot_bytes = \
      2 * sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_strelem) + SP_HK_##KK##_SLOT_USED; \
  void T##_fin(void *p) { \
    T *h = (T *)p; \
    sp_gc_payload_resize(h, (size_t)h->cap * T##_slot_bytes, 0); \
    sp_pl_free(h->keys); \
    sp_pl_free(h->vals); \
    sp_pl_free(h->order); \
    SP_HK_##KK##_FREE_USED(h); \
  } \
  static void T##_init_cap(T *h, sp_int cap) { \
    h->cap = cap; \
    h->mask = cap - 1; \
    h->keys = SP_HK_##KK##_ALLOC_KEYS(h->cap); \
    h->vals = (sp_strelem *)sp_pl_alloc((size_t)h->cap * sizeof(sp_strelem)); \
    h->order = (SP_HK_##KK##_TYPE *)sp_pl_alloc((size_t)h->cap * sizeof(SP_HK_##KK##_TYPE)); \
    SP_HK_##KK##_ALLOC_USED(h); \
    h->len = 0; \
    h->default_v = NULL; \
    sp_gc_payload_resize(h, 0, (size_t)h->cap * T##_slot_bytes); \
  } \
  void T##_init_embedded(T *h) { T##_init_cap(h, SP_HASH_INIT_CAP); } \
  T *T##_new(void) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_embedded(h); \
    return h; \
  } \
  T *T##_new_cap(sp_int n) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(h, sp_hash_cap_for(n)); \
    return h; \
  } \
  T *T##_new_with_default_e(sp_strelem d) { \
    SP_GC_ROOT(d); \
    T *h = T##_new(); \
    h->default_v = d; \
    return h; \
  } \
  void T##_grow(T *h) { \
    SP_GC_ROOT(h); \
    sp_int oc = h->cap; \
    SP_HK_##KK##_TYPE *ok = h->keys; \
    sp_strelem *ov = h->vals; \
    SP_HK_##KK##_SAVE_USED(h, ou); \
    h->cap *= 2; \
    h->mask = h->cap - 1; \
    h->keys = SP_HK_##KK##_ALLOC_KEYS(h->cap); \
    h->vals = (sp_strelem *)sp_pl_alloc((size_t)h->cap * sizeof(sp_strelem)); \
    h->order = (SP_HK_##KK##_TYPE *)sp_pl_realloc(h->order, (size_t)h->cap * sizeof(SP_HK_##KK##_TYPE)); \
    SP_HK_##KK##_ALLOC_USED(h); \
    for (sp_int i = 0; i < oc; i++) { \
      if (!SP_HK_##KK##_OLD_OCC(ok, ou, i)) continue; \
      sp_int idx = SP_HK_##KK##_HASH(h->mask, ok[i]); \
      while (SP_HK_##KK##_OCC(h, idx)) idx = (idx + 1) & h->mask; \
      SP_HK_##KK##_MARK_OCC(h, idx); \
      h->keys[idx] = ok[i]; \
      h->vals[idx] = ov[i]; \
    } \
    sp_pl_free(ok); \
    sp_pl_free(ov); \
    SP_HK_##KK##_FREE_OLD_USED(ou); \
    sp_gc_payload_resize(h, (size_t)oc * T##_slot_bytes, (size_t)h->cap * T##_slot_bytes); \
  } \
  sp_strelem T##_get_e(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int idx = T##_slot(h, k); \
    return idx >= 0 ? h->vals[idx] : h->default_v; \
  } \
  const char *T##_fetch_or(T *h, SP_HK_##KK##_TYPE k, const char *d) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    return idx >= 0 ? SP_SEB(h->vals[idx]) : d; \
  } \
  void T##_set_e(T *h, SP_HK_##KK##_TYPE k, sp_strelem v) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_GC_ROOT(v); \
    SP_HK_##KK##_CHECK_KEY(k); \
    ENV_SET(h, k, v); \
    sp_gc_wb((void *)h); \
    if (h->len * 2 >= h->cap) T##_grow(h); \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
        h->vals[idx] = v; \
        return; \
      } \
      idx = (idx + 1) & h->mask; \
    } \
    SP_HK_##KK##_OWN_KEY(h, k); \
    SP_HK_##KK##_MARK_OCC(h, idx); \
    h->keys[idx] = k; \
    h->vals[idx] = v; \
    h->order[h->len++] = k; \
  } \
  sp_bool T##_has_value_e(T *h, sp_strelem value) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("value?"); \
    if (h->len == 0) return FALSE; \
    const char *needle = SP_SEB(value); \
    if (h->cap <= 32 || h->len * 4 >= h->cap) { \
      for (sp_int i = 0; i < h->cap; i++) { \
        if (SP_HK_##KK##_OCC(h, i) && (h->vals[i] == value || sp_str_eq(SP_SEB(h->vals[i]), needle))) return TRUE; \
      } \
    } else { \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot(h, h->order[i]); \
        if (idx >= 0 && (h->vals[idx] == value || sp_str_eq(SP_SEB(h->vals[idx]), needle))) return TRUE; \
      } \
    } \
    return FALSE; \
  } \
  void T##_delete(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("delete"); \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    ENV_DEL(h, k); \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
        SP_HK_##KK##_ORDER_DROP(h->order, h->len, h->keys[idx]); \
        SP_HK_##KK##_CLR_SLOT(h, idx); \
        h->vals[idx] = NULL; \
        h->len--; \
        sp_int j = (idx + 1) & h->mask; \
        while (SP_HK_##KK##_OCC(h, j)) { \
          sp_int nj = SP_HK_##KK##_HASH(h->mask, h->keys[j]); \
          if (sp_hash_should_shift(idx, j, nj)) { \
            h->keys[idx] = h->keys[j]; \
            h->vals[idx] = h->vals[j]; \
            SP_HK_##KK##_MARK_OCC(h, idx); \
            SP_HK_##KK##_CLR_SLOT(h, j); \
            h->vals[j] = NULL; \
            idx = j; \
          } \
          j = (j + 1) & h->mask; \
        } \
        return; \
      } \
      idx = (idx + 1) & h->mask; \
    } \
  } \
  sp_StrArray *T##_values(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("values"); \
    SP_GC_ROOT(h); \
    sp_StrArray *a = sp_hash_str_arr_new_cap(h->len); \
    SP_GC_ROOT(a); \
    for (sp_int i = 0; i < h->len; i++) sp_StrArray_push_e(a, T##_get_e(h, h->order[i])); \
    return a; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    if (!b || a == b) return; \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    for (sp_int i = 0; i < b->len; i++) { \
      SP_HK_##KK##_TYPE k = b->order[i]; \
      sp_int bi = T##_slot(b, k); \
      if (bi >= 0) T##_set_e(a, k, b->vals[bi]); \
    } \
  } \
  T *T##_dup(T *h) { \
    if (!h) return NULL; \
    SP_GC_ROOT(h); \
    if (h->len == 0) { \
      T *r = T##_new(); \
      r->default_v = h->default_v; \
      return r; \
    } \
    if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) { \
      T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      sp_int cap = h->cap; \
      r->cap = cap; \
      r->mask = h->mask; \
      r->len = h->len; \
      r->keys = SP_HK_##KK##_ALLOC_KEYS_RAW(cap); \
      r->vals = (sp_strelem *)sp_pl_alloc((size_t)cap * sizeof(sp_strelem)); \
      r->order = (SP_HK_##KK##_TYPE *)sp_pl_alloc((size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(r->keys, h->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(r->vals, h->vals, (size_t)cap * sizeof(sp_strelem)); \
      memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_CLONE_USED(r, h, cap); \
      r->default_v = h->default_v; \
      sp_gc_payload_resize(r, 0, (size_t)cap * T##_slot_bytes); \
      return r; \
    } \
    T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(r, sp_hash_cap_for(h->len)); \
    r->default_v = h->default_v; \
    memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
    r->len = h->len; \
    for (sp_int i = 0; i < h->cap; i++) { \
      if (!SP_HK_##KK##_OCC(h, i)) continue; \
      sp_int idx = SP_HK_##KK##_HASH(r->mask, h->keys[i]); \
      while (SP_HK_##KK##_OCC(r, idx)) idx = (idx + 1) & r->mask; \
      SP_HK_##KK##_MARK_OCC(r, idx); \
      r->keys[idx] = h->keys[i]; \
      r->vals[idx] = h->vals[i]; \
    } \
    return r; \
  } \
  T *T##_merge(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("merge"); \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (a == b) return T##_dup(a); \
    T *r = T##_dup(a); \
    if (b && b->len > 0) { \
      SP_GC_ROOT(r); \
      for (sp_int i = 0; i < b->len; i++) { \
        SP_HK_##KK##_TYPE k = b->order[i]; \
        sp_int bi = T##_slot(b, k); \
        if (bi >= 0) T##_set_e(r, k, b->vals[bi]); \
      } \
    } \
    return r; \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h == o) return h; \
    SP_GC_ROOT(h); \
    SP_GC_ROOT(o); \
    sp_gc_wb((void *)h); \
    SP_HK_##KK##_CLR_ALL(h); \
    h->len = 0; \
    if (o) { \
      for (sp_int i = 0; i < o->len; i++) { \
        SP_HK_##KK##_TYPE k = o->order[i]; \
        sp_int oi = T##_slot(o, k); \
        if (oi >= 0) T##_set_e(h, k, o->vals[oi]); \
      } \
    } \
    return h; \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    ENV_CLR(h); \
    SP_HK_##KK##_CLR_ALL(h); \
    h->len = 0; \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    if (a->len == 0) return TRUE; \
    if (a->cap <= 32 || a->len * 4 >= a->cap) { \
      for (sp_int i = 0; i < a->cap; i++) { \
        if (!SP_HK_##KK##_OCC(a, i)) continue; \
        sp_int bi = T##_slot(b, a->keys[i]); \
        if (bi < 0) return FALSE; \
        if (a->vals[i] != b->vals[bi] && !sp_str_eq(SP_SEB(a->vals[i]), SP_SEB(b->vals[bi]))) return FALSE; \
      } \
    } else { \
      for (sp_int i = 0; i < a->len; i++) { \
        SP_HK_##KK##_TYPE k = a->order[i]; \
        sp_int ai = T##_slot(a, k), bi = T##_slot(b, k); \
        if (ai < 0 || bi < 0) return FALSE; \
        if (a->vals[ai] != b->vals[bi] && !sp_str_eq(SP_SEB(a->vals[ai]), SP_SEB(b->vals[bi]))) return FALSE; \
      } \
    } \
    return TRUE; \
  }

#define SP_HASH_DEFINE_TO_A(T, KK, BOX_V) \
  sp_PolyArray *T##_to_a(T *h) { \
    SP_GC_ROOT(h); \
    sp_PolyArray *r = sp_PolyArray_new_cap(h ? h->len : 0); \
    SP_GC_ROOT(r); \
    if (!h) return r; \
    for (sp_int i = 0; i < h->len; i++) { \
      sp_PolyArray *p = sp_PolyArray_new(); \
      SP_GC_ROOT(p); \
      sp_PolyArray_push(p, SP_HK_##KK##_BOX(h->order[i])); \
      sp_PolyArray_push(p, BOX_V(h, h->order[i])); \
      sp_PolyArray_push(r, sp_box_poly_array(p)); \
    } \
    return r; \
  }

/* ---- 1. sp_StrIntHash ---- */

void sp_StrIntHash_scan(void *p) {
  sp_StrIntHash *h = (sp_StrIntHash *)p;
  for (sp_int i = 0; i < h->cap; i++) {
    if (h->keys[i]) sp_mark_string(h->keys[i]);
  }
}

SP_HASH_DEFINE_INT_VAL(sp_StrIntHash, STR, sp_StrIntHash_scan)

/* Hash#to_proc lookup fn -- cap is the hash, args[0] the string key. */
sp_int sp_StrIntHash_proc_fn(void *cap, sp_int argc, sp_int *args) {
  if (argc < 1) return 0;
  return sp_StrIntHash_get((sp_StrIntHash *)cap, (const char *)(uintptr_t)args[0]);
}

/* ---- 2. sp_StrStrHash (with ENV write-through hook) ---- */

/* ENV's snapshot as a value (sp_env_value) is told by its finalizer: a
   String stored into it is a frozen copy, as ENV keeps */
static void sp_StrStrHash_env_fin(void *p) { sp_StrStrHash_fin(p); }
/* (lib/sp_cold.c: a marked snapshot's stores go on to the environment) */
void sp_env_write_through(const char *k, const char *v);
void sp_env_clear_through(void);
static int sp_StrStrHash_is_env(sp_StrStrHash *h) {
  return h && ((sp_gc_hdr *)((char *)h - sizeof(sp_gc_hdr)))->finalize == sp_StrStrHash_env_fin;
}
void sp_StrStrHash_mark_env(sp_StrStrHash *h) {
  if (h) ((sp_gc_hdr *)((char *)h - sizeof(sp_gc_hdr)))->finalize = sp_StrStrHash_env_fin;
}
static sp_strelem sp_StrStrHash_env_copy(sp_strelem v) {
  sp_String *c = sp_String_new_inline_len(v->data, v->len);
  if (v->binary) { c->binary = 1; sp_fd_publish(c); }
  return sp_String_freeze(c);
}

void sp_StrStrHash_scan(void *p) {
  sp_StrStrHash *h = (sp_StrStrHash *)p;
  for (sp_int i = 0; i < h->cap; i++) {
    if (h->keys[i]) {
      sp_mark_string(h->keys[i]);
      sp_strelem_mark(h->vals[i]);
    }
  }
  if (h->default_v) sp_strelem_mark(h->default_v);
}

#define SP_STRSTR_ENV_SET(h, k, v) \
  do { \
    if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) { \
      if (v) (v) = sp_StrStrHash_env_copy(v); \
      sp_env_write_through((k), (v) ? SP_SEB(v) : NULL); \
    } \
  } while (0)
#define SP_STRSTR_ENV_DEL(h, k) \
  do { if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) sp_env_write_through((k), NULL); } while (0)
#define SP_STRSTR_ENV_CLR(h) \
  do { \
    if (SP_UNLIKELY(sp_StrStrHash_is_env(h))) { \
      SP_GC_ROOT(h); \
      sp_env_clear_through(); \
    } \
  } while (0)

#define SP_NO_ENV_SET(h, k, v) ((void)0)
#define SP_NO_ENV_DEL(h, k)    ((void)0)
#define SP_NO_ENV_CLR(h)       ((void)0)

SP_HASH_DEFINE_STR_VAL(sp_StrStrHash, STR, sp_StrStrHash_scan,
                       SP_STRSTR_ENV_SET, SP_STRSTR_ENV_DEL, SP_STRSTR_ENV_CLR)

sp_StrStrHash *sp_StrStrHash_invert(sp_StrStrHash *h) {
  SP_GC_ROOT(h);
  sp_StrStrHash *r = sp_StrStrHash_new();
  SP_GC_ROOT(r);
  for (sp_int i = 0; i < h->len; i++) {
    const char *k = h->order[i];
    sp_StrStrHash_set_e(r, sp_StrStrHash_get(h, k), sp_String_key_handle(k));
  }
  return r;
}

/* ---- 3. sp_IntStrHash ---- */

void sp_IntStrHash_scan(void *p) {
  sp_IntStrHash *h = (sp_IntStrHash *)p;
  for (sp_int i = 0; i < h->cap; i++) {
    if (h->used[i]) sp_strelem_mark(h->vals[i]);
  }
  if (h->default_v) sp_strelem_mark(h->default_v);
}

SP_HASH_DEFINE_STR_VAL(sp_IntStrHash, INT, sp_IntStrHash_scan,
                       SP_NO_ENV_SET, SP_NO_ENV_DEL, SP_NO_ENV_CLR)

/* ---- 4. sp_IntIntHash ---- */

SP_HASH_DEFINE_INT_VAL(sp_IntIntHash, INT, NULL)

/* ---- inspect & to_a ---- */

const char *sp_StrIntHash_inspect(sp_StrIntHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_STR_INT_HASH)) : SPL("nil");
}
const char *sp_StrStrHash_inspect(sp_StrStrHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_STR_STR_HASH)) : SPL("nil");
}
const char *sp_IntStrHash_inspect(sp_IntStrHash *h) {
  SP_GC_ROOT(h);
  return h ? sp_inspect_container(sp_box_obj(h, SP_BUILTIN_INT_STR_HASH)) : SPL("nil");
}
const char *sp_IntIntHash_inspect(sp_IntIntHash *h) {
  SP_GC_ROOT(h);
  if (!h) return SPL("nil");
  sp_String *s = sp_String_new("{");
  SP_GC_ROOT(s);
  for (sp_int i = 0; i < h->len; i++) {
    if (i > 0) sp_String_append(s, ", ");
    sp_String_append(s, sp_int_to_s(h->order[i]));
    sp_String_append(s, " => ");
    sp_oint o = sp_IntIntHash_vget(h, h->order[i]);
    sp_String_append(s, o.nil ? "nil" : sp_int_to_s(o.v));
  }
  sp_String_append(s, "}");
  return sp_str_dup(s->data);
}

#define SP_TO_A_OINT(h, k)   sp_box_oint(sp_StrIntHash_vget((h), (k)))
#define SP_TO_A_STRSTR(h, k) SP_SEBOX(sp_StrStrHash_get_e((h), (k)))
#define SP_TO_A_INTSTR(h, k) SP_SEBOX(sp_IntStrHash_get_e((h), (k)))

SP_HASH_DEFINE_TO_A(sp_StrIntHash, STR, SP_TO_A_OINT)
SP_HASH_DEFINE_TO_A(sp_StrStrHash, STR, SP_TO_A_STRSTR)
SP_HASH_DEFINE_TO_A(sp_IntStrHash, INT, SP_TO_A_INTSTR)
