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

/* Each active walk resumes after the entries that survived before its cursor. */
#ifdef SP_THREADS
static sp_int sp_hord_shift_next(sp_int next, const void *arg) {
  return next - (*(const sp_int *)arg < next);
}
void sp_hord_shift_cursors(const void *owner, sp_int pos) {
  sp_hash_iter_relocate(owner, sp_hord_shift_next, &pos);
}
#else
void sp_hord_free(void *owner, sp_HOrd *t, sp_int cap) {
  /* Capacity changes compact first, so the bitmap still has cap bits. */
  sp_nilbits_free(owner, t->odead, cap);
  if (t->opos) {
    sp_gc_payload_resize(owner, (size_t)t->opos_cap * sizeof(sp_int), 0);
    sp_pl_free(t->opos);
  }
  *t = (sp_HOrd){0};
}

typedef struct { const sp_HOrd *order; sp_int olen; } sp_hord_move;
static sp_int sp_hord_compact_next(sp_int next, const void *arg) {
  const sp_hord_move *move = arg;
  for (sp_int i = next < move->olen ? next : move->olen; i-- > 0;)
    if (sp_nilbit_get(move->order->odead, i)) next--;
  return next;
}

/* The order without its tombstones: the live places move down in order. The
   places move, so opos is let go (a delete builds it again). */
void sp_hord_compact(void *owner, void *order, size_t esz, sp_int len, sp_HOrd *t, sp_int cap) {
  char *o = (char *)order;
  sp_int olen = len + t->ndead, j = 0;
  sp_hash_iter_relocate(owner, sp_hord_compact_next, &(sp_hord_move){t, olen});
  for (sp_int i = 0; i < olen; i++) {
    if (sp_nilbit_get(t->odead, i)) continue;
    if (j != i) memcpy(o + (size_t)j * esz, o + (size_t)i * esz, esz);
    j++;
  }
  sp_hord_free(owner, t, cap);
}
/* The caller decrements len, so the last place drops out of the order.
   An active iterator counts places and still needs the tombstone. */
void sp_hord_kill(void *owner, sp_HOrd *t, sp_int pos, sp_int olen, sp_int cap) {
  if (pos == olen - 1 && !sp_hash_iter_active(owner)) return;
  if (!t->odead) t->odead = sp_nilbits_new(owner, cap);
  sp_nilbit_set(t->odead, pos);
  t->ndead++;
  if (pos == t->ohead) {
    sp_int i = pos + 1;
    while (i < olen && sp_nilbit_get(t->odead, i)) i++;
    t->ohead = i;
  }
}
/* The first live place from i on (past the last place when none is). */
sp_int sp_hord_next(const sp_HOrd *t, sp_int i, sp_int olen) {
  while (i < olen && sp_nilbit_get(t->odead, i)) i++;
  return i;
}
void sp_hord_resize_opos(void *owner, sp_HOrd *t, sp_int cap) {
  size_t bytes = (size_t)cap * sizeof(sp_int);
  sp_int *opos = (sp_int *)sp_pl_alloc(bytes);
  sp_gc_payload_resize(owner, (size_t)t->opos_cap * sizeof(sp_int), bytes);
  sp_pl_free(t->opos);
  t->opos = opos;
  t->opos_cap = cap;
}
#endif

SP_NORETURN SP_COLD void sp_raise_hash_iter_add(void) {
  sp_raise_cls("RuntimeError", "can't add a new key into hash during iteration");
  for (;;) {}
}

/* Open-addressing backward-shift condition on delete: entry at `j` whose
   natural bucket is `nj` must shift back into the vacated slot `idx` when
   `idx` lies cyclically in `[nj, j)`. */
static inline int sp_hash_should_shift(sp_int idx, sp_int j, sp_int nj) {
  return (j > idx && (nj <= idx || nj > j)) || (j < idx && nj <= idx && nj > j);
}

/* Overflow-checked table capacity for n entries given per-slot byte cost. */
static inline sp_int sp_hash_cap_checked(sp_int n, size_t slot_bytes) {
  if (n <= 2) return 4;
  if (n > INTPTR_MAX / 4) sp_oom_die();
  sp_int c = sp_hash_cap_for(n);
  if ((uintmax_t)c > SIZE_MAX / slot_bytes) sp_oom_die();
  return c;
}

static inline uint64_t sp_int_hash_val(sp_int k) {
  uint64_t x = (uint64_t)(unsigned long long)k * 11400714819323198485ULL;
  return x ^ (x >> 32);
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
#define SP_HK_STR_HASH_VAL(k)           sp_str_hash(k)
#define SP_HK_STR_HASH(mask, k)         ((sp_int)(sp_str_hash(k) & (mask)))
#define SP_HK_STR_IDX_FROM_VAL(mask, k, hv) ((sp_int)((hv) & (mask)))
#define SP_HK_STR_EQ(a, b)              sp_str_probe_eq((a), (b))
#define SP_HK_STR_IS_FROZEN(k) sp_str_slice_arg_frozen(k)
#define SP_HK_INT_IS_FROZEN(k) TRUE
#define SP_HK_STR_SLICE_SNAP(k) ((k) && !sp_str_slice_arg_frozen(k) ? sp_hash_key_from_str(k) : (k))
#define SP_HK_INT_SLICE_SNAP(k) (k)
#define SP_HK_STR_OCC(h, i)             ((h)->keys[i] != NULL)
#define SP_HK_STR_MARK_OCC(h, i)        ((void)0)
#define SP_HK_STR_CLR_SLOT(h, i)        ((h)->keys[i] = NULL)
#define SP_HK_STR_CLR_ALL(h)            memset((h)->keys, 0, (size_t)(h)->cap * sizeof(*(h)->keys))
#define SP_HK_STR_SET_USED(h, p)        ((void)0)
#define SP_HK_STR_ZERO_OCC(h, cap)      memset((h)->keys, 0, (size_t)(cap) * sizeof(const char *))
#define SP_HK_STR_COPY_USED(d, s, cap)  ((void)0)
#define SP_HK_STR_MOVE_USED(d, s)       ((void)0)
#define SP_HK_STR_CLR_USED_PTR(h)       ((void)0)
#define SP_HK_STR_SLOT_USED             ((size_t)0)
#define SP_HK_STR_ROOT(k)               SP_GC_ROOT_STR(k)
#define SP_HK_STR_WB(h)                 sp_gc_wb((void *)(h))
#define SP_HK_STR_CHECK_KEY(k)          do { if (!(k)) { sp_raise_cls("TypeError", "no implicit conversion of nil into String"); return; } } while (0)
#define SP_HK_STR_OWN_KEY(h, k)         do { (k) = sp_hash_key_str(k); sp_gc_wb((void *)(h)); } while (0)
#define SP_HK_STR_ARR_TYPE              sp_StrArray
#define SP_HK_STR_ARR_NEW_CAP(n)        sp_hash_str_arr_new_cap(n)
#define SP_HK_STR_KEYS_FILL(a, h) \
  do { \
    for (sp_int _ki = 0; _ki < (h)->len; _ki++) { \
      sp_strelem _ke = sp_String_key_handle((h)->order[_ki]); \
      sp_gc_wb((void *)(a)); \
      (a)->data[_ki] = _ke; \
      (a)->len = _ki + 1; \
    } \
  } while (0)
#define SP_HK_STR_BOX(k)                sp_box_str_new(k)

#define SP_HK_INT_TYPE                  sp_int
#define SP_HK_INT_HASH_VAL(k)           sp_int_hash_val(k)
#define SP_HK_INT_HASH(mask, k)         _sp_istr_idx((mask), (k))
#define SP_HK_INT_IDX_FROM_VAL(mask, k, hv) _sp_istr_idx((mask), (k))
#define SP_HK_INT_EQ(a, b)              ((a) == (b))
#define SP_HK_INT_OCC(h, i)             ((h)->used[i])
#define SP_HK_INT_MARK_OCC(h, i)        ((h)->used[i] = TRUE)
#define SP_HK_INT_CLR_SLOT(h, i)        ((h)->used[i] = FALSE)
#define SP_HK_INT_CLR_ALL(h)            memset((h)->used, 0, (size_t)(h)->cap * sizeof(*(h)->used))
#define SP_HK_INT_SET_USED(h, p)        ((h)->used = (sp_bool *)(p))
#define SP_HK_INT_ZERO_OCC(h, cap)      memset((h)->used, 0, (size_t)(cap) * sizeof(sp_bool))
#define SP_HK_INT_COPY_USED(d, s, cap)  memcpy((d)->used, (s)->used, (size_t)(cap) * sizeof(sp_bool))
#define SP_HK_INT_MOVE_USED(d, s)       ((d)->used = (s)->used)
#define SP_HK_INT_CLR_USED_PTR(h)       ((h)->used = NULL)
#define SP_HK_INT_SLOT_USED             sizeof(sp_bool)
#define SP_HK_INT_ROOT(k)               ((void)0)
#define SP_HK_INT_WB(h)                 ((void)0)
#define SP_HK_INT_CHECK_KEY(k)          ((void)0)
#define SP_HK_INT_OWN_KEY(h, k)         ((void)0)
#define SP_HK_INT_ARR_TYPE              sp_IntArray
#define SP_HK_INT_ARR_NEW_CAP(n)        sp_IntArray_new_cap(n)
#define SP_HK_INT_KEYS_FILL(a, h) \
  do { \
    if ((h)->len > 0) { \
      memcpy((a)->data, (h)->order, sizeof(sp_int) * (size_t)(h)->len); \
      (a)->len = (h)->len; \
    } \
  } while (0)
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
  /* Lookup for a key read out of h->order[]: pointer/value identity suffices. */ \
  static inline sp_int T##_slot_ord_h(T *h, SP_HK_##KK##_TYPE k, uint64_t hv) { \
    sp_int idx = (sp_int)(hv & (uint64_t)h->mask); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (h->keys[idx] == k) return idx; \
      idx = (idx + 1) & h->mask; \
    } \
    return -1; \
  } \
  static inline sp_int T##_slot_ord(T *h, SP_HK_##KK##_TYPE k) { \
    return T##_slot_ord_h(h, k, SP_HK_##KK##_HASH_VAL(k)); \
  } \
  /* every live place of the order, as the place of its entry's slot */ \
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
    SP_HDENSE(h); \
    SP_HK_##KK##_ARR_TYPE *a = SP_HK_##KK##_ARR_NEW_CAP(h->len); \
    SP_GC_ROOT(a); \
    SP_HK_##KK##_KEYS_FILL(a, h); \
    return a; \
  }

/* ---- Integer-valued typed hashes (sp_StrIntHash, sp_IntIntHash) ----
   Carry `default_nil` (TRUE for {} / {k=>v}, FALSE for Hash.new(N), #801)
   and a lazy `vnil` nil-value bitmap (D3b-ii). */

#define SP_HASH_DEFINE_INT_VAL(T, KK, SCAN) \
  SP_HASH_DEFINE_PROBE(T, KK) \
  static const size_t T##_slot_bytes = \
      2 * sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_int) + SP_HK_##KK##_SLOT_USED; \
  /* Single-block backing layout: [keys | vals | order | used (INT)].
     cap is always a power of two >= 4, so every array offset is a multiple
     of 4 * sizeof(void*) and satisfies every element's alignment; h->keys is
     the base pointer freed by a single sp_pl_free. */ \
  static inline void T##_alloc_buf(T *h, sp_int cap, int zero_occ) { \
    if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / T##_slot_bytes) sp_oom_die(); \
    char *buf = (char *)sp_pl_alloc((size_t)cap * T##_slot_bytes); \
    size_t kb = (size_t)cap * sizeof(SP_HK_##KK##_TYPE); \
    size_t vb = (size_t)cap * sizeof(sp_int); \
    h->keys = (SP_HK_##KK##_TYPE *)buf; \
    h->vals = (sp_int *)(buf + kb); \
    h->order = (SP_HK_##KK##_TYPE *)(buf + kb + vb); \
    SP_HK_##KK##_SET_USED(h, buf + kb + vb + kb); \
    if (zero_occ) SP_HK_##KK##_ZERO_OCC(h, cap); \
  } \
  void T##_fin(void *p) { \
    sp_hash_iter_forget(p); \
    T *h = (T *)p; \
    sp_gc_payload_resize(h, (size_t)h->cap * T##_slot_bytes, 0); \
    sp_pl_free(h->keys); \
    sp_hord_free(h, &h->ho, h->cap); \
    sp_pl_free(h->vnil); \
  } \
  static void T##_init_cap(T *h, sp_int cap) { \
    h->len = 0; \
    h->default_v = 0; \
    h->default_nil = TRUE; \
    h->vnil = NULL; \
    T##_alloc_buf(h, cap, 1); \
    h->cap = cap; \
    h->mask = cap - 1; \
    sp_gc_payload_resize(h, 0, (size_t)cap * T##_slot_bytes); \
  } \
  /* Allocate a GC-owned staging table so any allocation unwind frees the
     buffer obtained without mutating the live receiver. SCAN is NULL
     because every key copied into tmp remains rooted through its source hash. */ \
  static T *T##_stage_alloc(sp_int cap, int zero_occ) { \
    T *tmp = (T *)sp_gc_alloc(sizeof(T), T##_fin, NULL); \
    SP_GC_ROOT(tmp); \
    T##_alloc_buf(tmp, cap, zero_occ); \
    tmp->cap = cap; \
    tmp->mask = cap - 1; \
    sp_gc_payload_resize(tmp, 0, (size_t)cap * T##_slot_bytes); \
    return tmp; \
  } \
  /* Atomically publish staged buffers into h (preserving defaults) and release
     h's previous buffer. Performs no allocations and cannot unwind. */ \
  static void T##_commit_stage(T *h, T *tmp) { \
    SP_HK_##KK##_WB(h); \
    sp_int oc = h->cap; \
    sp_int nc = tmp->cap; \
    SP_HK_##KK##_TYPE *ok = h->keys; \
    uint64_t *ovn = h->vnil; \
    uint64_t *nvn = tmp->vnil; \
    h->cap = nc; \
    h->mask = tmp->mask; \
    h->len = tmp->len; \
    h->keys = tmp->keys; \
    h->vals = tmp->vals; \
    h->order = tmp->order; \
    SP_HK_##KK##_MOVE_USED(h, tmp); \
    h->vnil = nvn; \
    tmp->cap = 0; \
    tmp->mask = 0; \
    tmp->len = 0; \
    tmp->keys = NULL; \
    tmp->vals = NULL; \
    tmp->order = NULL; \
    SP_HK_##KK##_CLR_USED_PTR(tmp); \
    tmp->vnil = NULL; \
    sp_gc_payload_resize(tmp, (size_t)nc * T##_slot_bytes, 0); \
    sp_gc_payload_resize(h, (size_t)oc * T##_slot_bytes, (size_t)nc * T##_slot_bytes); \
    if (nvn) { \
      size_t nnb = sp_nilbits_words(nc) * sizeof(uint64_t); \
      sp_gc_payload_resize(tmp, nnb, 0); \
      sp_gc_payload_resize(h, 0, nnb); \
    } \
    sp_pl_free(ok); \
    if (ovn) sp_nilbits_free(h, ovn, oc); \
  } \
  void T##_init_embedded(T *h) { T##_init_cap(h, SP_HASH_INIT_CAP); } \
  T *T##_new(void) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_embedded(h); \
    return h; \
  } \
  T *T##_new_cap(sp_int n) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(h, sp_hash_cap_checked(n, T##_slot_bytes)); \
    return h; \
  } \
  T *T##_new_with_default(sp_int d) { \
    T *h = T##_new(); \
    h->default_v = d; \
    h->default_nil = FALSE; \
    return h; \
  } \
  static void T##_grow_to(T *h, sp_int new_cap) { \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    T *tmp = T##_stage_alloc(new_cap, 1); \
    SP_GC_ROOT(tmp); \
    if (h->len > 0) { \
      uint64_t *ovn = h->vnil; \
      if (SP_UNLIKELY(ovn != NULL)) tmp->vnil = sp_nilbits_new(tmp, new_cap); \
      memcpy(tmp->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      tmp->len = h->len; \
      for (sp_int i = 0; i < h->cap; i++) { \
        if (!SP_HK_##KK##_OCC(h, i)) continue; \
        sp_int idx = SP_HK_##KK##_HASH(tmp->mask, h->keys[i]); \
        while (SP_HK_##KK##_OCC(tmp, idx)) idx = (idx + 1) & tmp->mask; \
        SP_HK_##KK##_MARK_OCC(tmp, idx); \
        tmp->keys[idx] = h->keys[i]; \
        tmp->vals[idx] = h->vals[i]; \
        if (SP_UNLIKELY(ovn != NULL) && sp_nilbit_get(ovn, i)) sp_nilbit_set(tmp->vnil, idx); \
      } \
    } \
    T##_commit_stage(h, tmp); \
  } \
  void T##_grow(T *h) { \
    if (h->cap > INTPTR_MAX / 2 || (uintmax_t)(h->cap * 2) > SIZE_MAX / T##_slot_bytes) sp_oom_die(); \
    T##_grow_to(h, h->cap * 2); \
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
  /* Hash#slice's one-key copy: one probe, and the matched entry's stored
     key goes into dst with its value (its nil included). Probing twice --
     has_key, then get -- lets a mutable String key move between the two
     probes and stores the moved key against the matched value. */ \
  void T##_slice_into(T *dst, T *src, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!src)) sp_nil_recv("slice"); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HK_##KK##_ROOT(k); \
    k = SP_HK_##KK##_SLICE_SNAP(k); \
    sp_int idx = T##_slot(src, k); \
    if (idx < 0) return; \
    sp_oint v = SP_HV_NIL(src, idx) ? sp_oint_nil() : sp_oint_of(src->vals[idx]); \
    T##_oset(dst, k, v); \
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
  sp_bool T##_try_get(T *h, SP_HK_##KK##_TYPE k, sp_int *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    if (idx < 0) return FALSE; \
    if (SP_HV_NIL(h, idx)) sp_raise_hash_nil_value(); \
    *out = h->vals[idx]; \
    return TRUE; \
  } \
  sp_bool T##_try_vget(T *h, SP_HK_##KK##_TYPE k, sp_oint *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    if (idx < 0) return FALSE; \
    *out = SP_HV_NIL(h, idx) ? sp_oint_nil() : sp_oint_of(h->vals[idx]); \
    return TRUE; \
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
    sp_int idx; \
    for (;;) { \
      /* Frozenness is snapshotted before the hash: a key frozen at the \
         snapshot cannot move under the probe, where a key that freezes \
         mid-probe (an ABA write and back) must still re-walk the chain \
         the first probe compared against its moving bytes. */ \
      sp_bool kf = SP_HK_##KK##_IS_FROZEN(k); \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          h->vals[idx] = v; \
          if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, idx); \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      sp_hash_iter_check_add(h); \
      if (kf) break; \
      SP_HK_##KK##_OWN_KEY(h, k); \
      /* a mutation that raced the key copy moved its hash off the probed \
         bucket: probe again with the copy's own hash. The probe above \
         compared the pre-copy bytes, so a copy under the same hash \
         re-walks the chain before it is stored. */ \
      if (SP_HK_##KK##_HASH_VAL(k) != hv) continue; \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          h->vals[idx] = v; \
          if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, idx); \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      break; \
    } \
    SP_HK_##KK##_MARK_OCC(h, idx); \
    h->keys[idx] = k; \
    h->vals[idx] = v; \
    if (SP_UNLIKELY(h->vnil != NULL)) sp_nilbit_clr(h->vnil, idx); \
    SP_HORD_APPEND(h, idx, k); \
  } \
  void T##_set_nil(T *h, SP_HK_##KK##_TYPE k) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_HK_##KK##_CHECK_KEY(k); \
    SP_HK_##KK##_WB(h); \
    if (h->len * 2 >= h->cap) T##_grow(h); \
    sp_int idx; \
    for (;;) { \
      sp_bool kf = SP_HK_##KK##_IS_FROZEN(k); \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          if (!h->vnil) h->vnil = sp_nilbits_new(h, h->cap); \
          h->vals[idx] = 0; \
          sp_nilbit_set(h->vnil, idx); \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      sp_hash_iter_check_add(h); \
      if (kf) break; \
      SP_HK_##KK##_OWN_KEY(h, k); \
      if (SP_HK_##KK##_HASH_VAL(k) != hv) continue; \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          if (!h->vnil) h->vnil = sp_nilbits_new(h, h->cap); \
          h->vals[idx] = 0; \
          sp_nilbit_set(h->vnil, idx); \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      break; \
    } \
    if (!h->vnil) h->vnil = sp_nilbits_new(h, h->cap); \
    SP_HK_##KK##_MARK_OCC(h, idx); \
    h->keys[idx] = k; \
    h->vals[idx] = 0; \
    sp_nilbit_set(h->vnil, idx); \
    SP_HORD_APPEND(h, idx, k); \
  } \
  sp_bool T##_has_value(T *h, sp_int v) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("value?"); \
    if (h->len == 0) return FALSE; \
    if (h->cap <= 32 || h->len * 4 >= h->cap) { \
      for (sp_int i = 0; i < h->cap; i++) { \
        if (SP_HK_##KK##_OCC(h, i) && !SP_HV_NIL(h, i) && h->vals[i] == v) return TRUE; \
      } \
    } else { \
      SP_HDENSE(h); \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot_ord(h, h->order[i]); \
        if (idx >= 0 && !SP_HV_NIL(h, idx) && h->vals[idx] == v) return TRUE; \
      } \
    } \
    return FALSE; \
  } \
  sp_bool T##_has_nil_value(T *h) { \
    if (!h || !h->vnil || h->len == 0) return FALSE; \
    if (h->cap > 512 && h->len * 128 < h->cap) { \
      uint64_t *vn = h->vnil; \
      SP_HDENSE(h); \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot_ord(h, h->order[i]); \
        if (idx >= 0 && sp_nilbit_get(vn, idx)) return TRUE; \
      } \
      return FALSE; \
    } \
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
        SP_HORD_DROP(h, idx, h->keys[idx], T##_slot_ord); \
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
            SP_HORD_MOVED(h, idx, j); \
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
        SP_HORD_TRIM(h); \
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
    if (h) SP_HDENSE(h); \
    SP_GC_ROOT(h); \
    sp_IntArray *a = sp_IntArray_new_cap(h->len); \
    if (h->len == 0) return a; \
    sp_int *dst = a->data; \
    uint64_t *vn = h->vnil; \
    if (SP_LIKELY(!vn)) { \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot_ord(h, h->order[i]); \
        dst[i] = idx >= 0 ? h->vals[idx] : 0; \
      } \
    } else { \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot_ord(h, h->order[i]); \
        if (idx < 0 || sp_nilbit_get(vn, idx)) { \
          if (!a->nilbits) SP_NILBITS_NEW_A(a); \
          SP_NILBIT_SET_A(a, i); \
          dst[i] = 0; \
        } else { \
          dst[i] = h->vals[idx]; \
        } \
      } \
    } \
    a->len = h->len; \
    return a; \
  } \
  /* Copy all entries of non-empty src into an empty, pre-sized dst.
     If dst->vnil is already present (caller-reused bitmap, cleared to zero),
     reuses it without allocating; otherwise allocates lazily on the first live
     nil entry (avoiding O(src->cap) scans on sparse sources). Returns whether
     any live nil entry was copied. */ \
  static int T##_copy_rehash(T *dst, T *src) { \
    if (src) SP_HDENSE(src); \
    int any_nil = 0; \
    uint64_t *svn = src->vnil; \
    if (src->len * 16 < src->cap) { \
      for (sp_int i = 0; i < src->len; i++) { \
        SP_HK_##KK##_TYPE k = src->order[i]; \
        uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
        sp_int si = T##_slot_ord_h(src, k, hv); \
        if (si < 0) continue; \
        int isnil = SP_UNLIKELY(svn != NULL) && sp_nilbit_get(svn, si); \
        if (SP_UNLIKELY(isnil)) { \
          if (!dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
          any_nil = 1; \
        } \
        sp_int idx = (sp_int)(hv & (uint64_t)dst->mask); \
        while (SP_HK_##KK##_OCC(dst, idx)) idx = (idx + 1) & dst->mask; \
        SP_HK_##KK##_MARK_OCC(dst, idx); \
        dst->keys[idx] = k; \
        dst->vals[idx] = src->vals[si]; \
        if (SP_UNLIKELY(isnil)) sp_nilbit_set(dst->vnil, idx); \
      } \
    } else { \
      for (sp_int i = 0; i < src->cap; i++) { \
        if (!SP_HK_##KK##_OCC(src, i)) continue; \
        int isnil = SP_UNLIKELY(svn != NULL) && sp_nilbit_get(svn, i); \
        if (SP_UNLIKELY(isnil)) { \
          if (!dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
          any_nil = 1; \
        } \
        sp_int idx = SP_HK_##KK##_HASH(dst->mask, src->keys[i]); \
        while (SP_HK_##KK##_OCC(dst, idx)) idx = (idx + 1) & dst->mask; \
        SP_HK_##KK##_MARK_OCC(dst, idx); \
        dst->keys[idx] = src->keys[i]; \
        dst->vals[idx] = src->vals[i]; \
        if (SP_UNLIKELY(isnil)) sp_nilbit_set(dst->vnil, idx); \
      } \
    } \
    memcpy(dst->order, src->order, (size_t)src->len * sizeof(SP_HK_##KK##_TYPE)); \
    dst->len = src->len; \
    return any_nil; \
  } \
  /* Fold src into dst whose capacity already covers dst->len + src->len. */ \
  static void T##_merge_into_presized(T *dst, T *src) { \
    if (dst) SP_HDENSE(dst); \
    if (src) SP_HDENSE(src); \
    SP_HK_##KK##_WB(dst); \
    uint64_t *svn = src->vnil; \
    for (sp_int i = 0; i < src->len; i++) { \
      SP_HK_##KK##_TYPE k = src->order[i]; \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      sp_int si = T##_slot_ord_h(src, k, hv); \
      if (si < 0) continue; \
      sp_int v = src->vals[si]; \
      int isnil = SP_UNLIKELY(svn != NULL) && sp_nilbit_get(svn, si); \
      sp_int di = (sp_int)(hv & (uint64_t)dst->mask); \
      int found = 0; \
      while (SP_HK_##KK##_OCC(dst, di)) { \
        if (SP_HK_##KK##_EQ(dst->keys[di], k)) { \
          if (SP_UNLIKELY(isnil)) { \
            if (!dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
            dst->vals[di] = v; \
            sp_nilbit_set(dst->vnil, di); \
          } else { \
            dst->vals[di] = v; \
            if (SP_UNLIKELY(dst->vnil != NULL)) sp_nilbit_clr(dst->vnil, di); \
          } \
          found = 1; \
          break; \
        } \
        di = (di + 1) & dst->mask; \
      } \
      if (!found) { \
        sp_hash_iter_check_add(dst); \
        if (SP_UNLIKELY(isnil) && !dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
        SP_HK_##KK##_MARK_OCC(dst, di); \
        dst->keys[di] = k; \
        dst->vals[di] = v; \
        if (SP_UNLIKELY(isnil)) { \
          sp_nilbit_set(dst->vnil, di); \
        } else if (SP_UNLIKELY(dst->vnil != NULL)) { \
          sp_nilbit_clr(dst->vnil, di); \
        } \
        dst->order[dst->len++] = k; \
      } \
    } \
  } \
  /* Fold src into dst when dst->len + src->len may exceed dst->cap / 2.
     Overwrites existing keys in place without growing; only grows when a new
     key would cross the half-load threshold. */ \
  static void T##_merge_into_growing(T *dst, T *src) { \
    if (dst) SP_HDENSE(dst); \
    if (src) SP_HDENSE(src); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HK_##KK##_WB(dst); \
    uint64_t *svn = src->vnil; \
    for (sp_int i = 0; i < src->len; i++) { \
      SP_HK_##KK##_TYPE k = src->order[i]; \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      sp_int si = T##_slot_ord_h(src, k, hv); \
      if (si < 0) continue; \
      sp_int v = src->vals[si]; \
      int isnil = SP_UNLIKELY(svn != NULL) && sp_nilbit_get(svn, si); \
      sp_int di = (sp_int)(hv & (uint64_t)dst->mask); \
      int found = 0; \
      while (SP_HK_##KK##_OCC(dst, di)) { \
        if (SP_HK_##KK##_EQ(dst->keys[di], k)) { \
          if (SP_UNLIKELY(isnil)) { \
            if (!dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
            dst->vals[di] = v; \
            sp_nilbit_set(dst->vnil, di); \
          } else { \
            dst->vals[di] = v; \
            if (SP_UNLIKELY(dst->vnil != NULL)) sp_nilbit_clr(dst->vnil, di); \
          } \
          found = 1; \
          break; \
        } \
        di = (di + 1) & dst->mask; \
      } \
      if (!found) { \
        sp_hash_iter_check_add(dst); \
        if (SP_UNLIKELY(dst->len >= (dst->cap >> 1))) { \
          T##_grow(dst); \
          di = (sp_int)(hv & (uint64_t)dst->mask); \
          while (SP_HK_##KK##_OCC(dst, di)) di = (di + 1) & dst->mask; \
        } \
        if (SP_UNLIKELY(isnil) && !dst->vnil) dst->vnil = sp_nilbits_new(dst, dst->cap); \
        SP_HK_##KK##_MARK_OCC(dst, di); \
        dst->keys[di] = k; \
        dst->vals[di] = v; \
        if (SP_UNLIKELY(isnil)) { \
          sp_nilbit_set(dst->vnil, di); \
        } else if (SP_UNLIKELY(dst->vnil != NULL)) { \
          sp_nilbit_clr(dst->vnil, di); \
        } \
        dst->order[dst->len++] = k; \
      } \
    } \
  } \
  T *T##_dup(T *h) { \
    if (!h) return NULL; \
    if (h) SP_HDENSE(h); \
    SP_GC_ROOT(h); \
    if (h->len == 0) { \
      T *r = T##_new(); \
      r->default_v = h->default_v; \
      r->default_nil = h->default_nil; \
      return r; \
    } \
    if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) { \
      T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      SP_GC_ROOT(r); \
      sp_int cap = h->cap; \
      r->default_v = h->default_v; \
      r->default_nil = h->default_nil; \
      r->vnil = NULL; \
      T##_alloc_buf(r, cap, 0); \
      memcpy(r->keys, h->keys, (size_t)cap * (sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_int))); \
      memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_COPY_USED(r, h, cap); \
      r->cap = cap; \
      r->mask = h->mask; \
      r->len = h->len; \
      sp_gc_payload_resize(r, 0, (size_t)cap * T##_slot_bytes); \
      if (SP_UNLIKELY(h->vnil != NULL) && T##_has_nil_value(h)) { \
        r->vnil = sp_nilbits_new(r, cap); \
        memcpy(r->vnil, h->vnil, sp_nilbits_words(cap) * sizeof(uint64_t)); \
      } \
      return r; \
    } \
    T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    SP_GC_ROOT(r); \
    T##_init_cap(r, sp_hash_cap_checked(h->len, T##_slot_bytes)); \
    r->default_v = h->default_v; \
    r->default_nil = h->default_nil; \
    (void)T##_copy_rehash(r, h); \
    return r; \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h) SP_HDENSE(h); \
    if (o) SP_HDENSE(o); \
    if (h == o) return h; \
    SP_GC_ROOT(h); \
    SP_GC_ROOT(o); \
    if (!o || o->len == 0) { \
      if (h->len > 0) { \
        SP_HK_##KK##_CLR_ALL(h); \
        h->len = 0; \
      } \
      if (h->vnil) { sp_nilbits_free(h, h->vnil, h->cap); h->vnil = NULL; } \
      return h; \
    } \
    SP_HK_##KK##_WB(h); \
    if (o->cap <= SP_HASH_INIT_CAP || o->len * 4 >= o->cap) { \
      int has_nil = SP_UNLIKELY(o->vnil != NULL) && T##_has_nil_value(o); \
      sp_int cap = o->cap; \
      if (h->cap == cap) { \
        if (has_nil && !h->vnil) h->vnil = sp_nilbits_new(h, cap); \
        memcpy(h->keys, o->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
        memcpy(h->vals, o->vals, (size_t)cap * sizeof(sp_int)); \
        memcpy(h->order, o->order, (size_t)o->len * sizeof(SP_HK_##KK##_TYPE)); \
        SP_HK_##KK##_COPY_USED(h, o, cap); \
        h->len = o->len; \
        if (has_nil) { \
          memcpy(h->vnil, o->vnil, sp_nilbits_words(cap) * sizeof(uint64_t)); \
        } else if (h->vnil) { \
          sp_nilbits_free(h, h->vnil, cap); \
          h->vnil = NULL; \
        } \
        return h; \
      } \
      T *tmp = T##_stage_alloc(cap, 0); \
      SP_GC_ROOT(tmp); \
      if (has_nil) { \
        tmp->vnil = sp_nilbits_new(tmp, cap); \
        memcpy(tmp->vnil, o->vnil, sp_nilbits_words(cap) * sizeof(uint64_t)); \
      } \
      memcpy(tmp->keys, o->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(tmp->vals, o->vals, (size_t)cap * sizeof(sp_int)); \
      memcpy(tmp->order, o->order, (size_t)o->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_COPY_USED(tmp, o, cap); \
      tmp->len = o->len; \
      T##_commit_stage(h, tmp); \
      return h; \
    } \
    sp_int ncap = sp_hash_cap_checked(o->len, T##_slot_bytes); \
    if (h->cap == ncap) { \
      if (SP_UNLIKELY(o->vnil != NULL)) { \
        if (h->vnil) { \
          memset(h->vnil, 0, sp_nilbits_words(ncap) * sizeof(uint64_t)); \
        } else if (T##_has_nil_value(o)) { \
          h->vnil = sp_nilbits_new(h, ncap); \
        } \
      } \
      SP_HK_##KK##_CLR_ALL(h); \
      int any_nil = T##_copy_rehash(h, o); \
      if (!any_nil && h->vnil) { \
        sp_nilbits_free(h, h->vnil, ncap); \
        h->vnil = NULL; \
      } \
      return h; \
    } \
    T *tmp = T##_stage_alloc(ncap, 1); \
    SP_GC_ROOT(tmp); \
    (void)T##_copy_rehash(tmp, o); \
    T##_commit_stage(h, tmp); \
    return h; \
  } \
  T *T##_merge(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("merge"); \
    if (a) SP_HDENSE(a); \
    if (b) SP_HDENSE(b); \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (!b || b->len == 0 || a == b) return T##_dup(a); \
    if (a->len == 0) { \
      T *r = T##_dup(b); \
      r->default_v = a->default_v; \
      r->default_nil = a->default_nil; \
      return r; \
    } \
    sp_int min_cap = sp_hash_cap_checked(b->len, T##_slot_bytes); \
    T *r = NULL; \
    SP_GC_ROOT(r); \
    if (min_cap <= a->cap && (a->cap <= SP_HASH_INIT_CAP || a->len * 4 >= a->cap)) { \
      r = T##_dup(a); \
    } else { \
      sp_int a_cap = sp_hash_cap_checked(a->len, T##_slot_bytes); \
      sp_int init_cap = min_cap > a_cap ? min_cap : a_cap; \
      r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      T##_init_cap(r, init_cap); \
      r->default_v = a->default_v; \
      r->default_nil = a->default_nil; \
      (void)T##_copy_rehash(r, a); \
    } \
    if (r->len <= (r->cap >> 1) && b->len <= (r->cap >> 1) - r->len) { \
      T##_merge_into_presized(r, b); \
    } else { \
      T##_merge_into_growing(r, b); \
    } \
    return r; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    if (a) SP_HDENSE(a); \
    if (b) SP_HDENSE(b); \
    if (!b || b->len == 0 || a == b) return; \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (a->len == 0) { \
      (void)T##_replace(a, b); \
      return; \
    } \
    sp_int min_cap = sp_hash_cap_checked(b->len, T##_slot_bytes); \
    if (min_cap > a->cap) T##_grow_to(a, min_cap); \
    if (a->len <= (a->cap >> 1) && b->len <= (a->cap >> 1) - a->len) { \
      T##_merge_into_presized(a, b); \
    } else { \
      T##_merge_into_growing(a, b); \
    } \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    if (h) SP_HDENSE(h); \
    if (h->len > 0) { \
      SP_HK_##KK##_CLR_ALL(h); \
      h->len = 0; \
    } \
    if (h->vnil) { sp_nilbits_free(h, h->vnil, h->cap); h->vnil = NULL; } \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    if (a->len == 0) return TRUE; \
    if (a->cap > b->cap) { T *tmp = a; a = b; b = tmp; } \
    if (a->cap <= 32 || a->len * 4 >= a->cap) { \
      for (sp_int i = 0; i < a->cap; i++) { \
        if (!SP_HK_##KK##_OCC(a, i)) continue; \
        sp_int bi = T##_slot(b, a->keys[i]); \
        if (bi < 0) return FALSE; \
        int an = SP_HV_NIL(a, i), bn = SP_HV_NIL(b, bi); \
        if (an != bn || (!an && a->vals[i] != b->vals[bi])) return FALSE; \
      } \
    } else { \
      SP_HDENSE(a); \
      for (sp_int i = 0; i < a->len; i++) { \
        SP_HK_##KK##_TYPE k = a->order[i]; \
        uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
        sp_int ai = T##_slot_ord_h(a, k, hv); \
        sp_int bi = (sp_int)(hv & (uint64_t)b->mask); \
        while (SP_HK_##KK##_OCC(b, bi) && !SP_HK_##KK##_EQ(b->keys[bi], k)) bi = (bi + 1) & b->mask; \
        if (ai < 0 || !SP_HK_##KK##_OCC(b, bi)) return FALSE; \
        int an = SP_HV_NIL(a, ai), bn = SP_HV_NIL(b, bi); \
        if (an != bn || (!an && a->vals[ai] != b->vals[bi])) return FALSE; \
      } \
    } \
    return TRUE; \
  }

/* ---- String-valued typed hashes (sp_StrStrHash, sp_IntStrHash) ---- */

#define SP_HASH_DEFINE_STR_VAL(T, KK, SCAN, IS_ENV, ENV_SET, ENV_DEL, ENV_CLR) \
  SP_HASH_DEFINE_PROBE(T, KK) \
  static const size_t T##_slot_bytes = \
      2 * sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_strelem) + SP_HK_##KK##_SLOT_USED; \
  static inline void T##_alloc_buf(T *h, sp_int cap, int zero_occ) { \
    if (cap <= 0 || (uintmax_t)cap > SIZE_MAX / T##_slot_bytes) sp_oom_die(); \
    char *buf = (char *)sp_pl_alloc((size_t)cap * T##_slot_bytes); \
    size_t kb = (size_t)cap * sizeof(SP_HK_##KK##_TYPE); \
    size_t vb = (size_t)cap * sizeof(sp_strelem); \
    h->keys = (SP_HK_##KK##_TYPE *)buf; \
    h->vals = (sp_strelem *)(buf + kb); \
    h->order = (SP_HK_##KK##_TYPE *)(buf + kb + vb); \
    SP_HK_##KK##_SET_USED(h, buf + kb + vb + kb); \
    if (zero_occ) SP_HK_##KK##_ZERO_OCC(h, cap); \
  } \
  void T##_fin(void *p) { \
    sp_hash_iter_forget(p); \
    T *h = (T *)p; \
    sp_gc_payload_resize(h, (size_t)h->cap * T##_slot_bytes, 0); \
    sp_pl_free(h->keys); \
    sp_hord_free(h, &h->ho, h->cap); \
  } \
  static void T##_init_cap(T *h, sp_int cap) { \
    h->len = 0; \
    h->default_v = NULL; \
    T##_alloc_buf(h, cap, 1); \
    h->cap = cap; \
    h->mask = cap - 1; \
    sp_gc_payload_resize(h, 0, (size_t)cap * T##_slot_bytes); \
  } \
  static T *T##_stage_alloc(sp_int cap, int zero_occ) { \
    T *tmp = (T *)sp_gc_alloc(sizeof(T), T##_fin, NULL); \
    SP_GC_ROOT(tmp); \
    T##_alloc_buf(tmp, cap, zero_occ); \
    tmp->cap = cap; \
    tmp->mask = cap - 1; \
    sp_gc_payload_resize(tmp, 0, (size_t)cap * T##_slot_bytes); \
    return tmp; \
  } \
  static void T##_commit_stage(T *h, T *tmp) { \
    sp_gc_wb((void *)h); \
    sp_int oc = h->cap; \
    sp_int nc = tmp->cap; \
    SP_HK_##KK##_TYPE *ok = h->keys; \
    h->cap = nc; \
    h->mask = tmp->mask; \
    h->len = tmp->len; \
    h->keys = tmp->keys; \
    h->vals = tmp->vals; \
    h->order = tmp->order; \
    SP_HK_##KK##_MOVE_USED(h, tmp); \
    tmp->cap = 0; \
    tmp->mask = 0; \
    tmp->len = 0; \
    tmp->keys = NULL; \
    tmp->vals = NULL; \
    tmp->order = NULL; \
    SP_HK_##KK##_CLR_USED_PTR(tmp); \
    sp_gc_payload_resize(tmp, (size_t)nc * T##_slot_bytes, 0); \
    sp_gc_payload_resize(h, (size_t)oc * T##_slot_bytes, (size_t)nc * T##_slot_bytes); \
    sp_pl_free(ok); \
  } \
  void T##_init_embedded(T *h) { T##_init_cap(h, SP_HASH_INIT_CAP); } \
  T *T##_new(void) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_embedded(h); \
    return h; \
  } \
  T *T##_new_cap(sp_int n) { \
    T *h = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    T##_init_cap(h, sp_hash_cap_checked(n, T##_slot_bytes)); \
    return h; \
  } \
  T *T##_new_with_default_e(sp_strelem d) { \
    SP_GC_ROOT(d); \
    T *h = T##_new(); \
    h->default_v = d; \
    return h; \
  } \
  static void T##_grow_to(T *h, sp_int new_cap) { \
    SP_GC_ROOT(h); \
    SP_HDENSE(h); \
    T *tmp = T##_stage_alloc(new_cap, 1); \
    SP_GC_ROOT(tmp); \
    if (h->len > 0) { \
      memcpy(tmp->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      tmp->len = h->len; \
      for (sp_int i = 0; i < h->cap; i++) { \
        if (!SP_HK_##KK##_OCC(h, i)) continue; \
        sp_int idx = SP_HK_##KK##_HASH(tmp->mask, h->keys[i]); \
        while (SP_HK_##KK##_OCC(tmp, idx)) idx = (idx + 1) & tmp->mask; \
        SP_HK_##KK##_MARK_OCC(tmp, idx); \
        tmp->keys[idx] = h->keys[i]; \
        tmp->vals[idx] = h->vals[i]; \
      } \
    } \
    T##_commit_stage(h, tmp); \
  } \
  void T##_grow(T *h) { \
    if (h->cap > INTPTR_MAX / 2 || (uintmax_t)(h->cap * 2) > SIZE_MAX / T##_slot_bytes) sp_oom_die(); \
    T##_grow_to(h, h->cap * 2); \
  } \
  sp_strelem T##_get_e(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("[]"); \
    sp_int idx = T##_slot(h, k); \
    return idx >= 0 ? h->vals[idx] : h->default_v; \
  } \
  /* Hash#slice's one-key copy, as the Integer-valued one: one probe, the
     matched entry's stored key with its value. */ \
  void T##_slice_into(T *dst, T *src, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!src)) sp_nil_recv("slice"); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    SP_HK_##KK##_ROOT(k); \
    k = SP_HK_##KK##_SLICE_SNAP(k); \
    sp_int idx = T##_slot(src, k); \
    if (idx < 0) return; \
    sp_strelem v = src->vals[idx]; \
    SP_GC_ROOT(v); \
    T##_set_e(dst, k, v); \
  } \
  const char *T##_fetch_or(T *h, SP_HK_##KK##_TYPE k, const char *d) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    return idx >= 0 ? SP_SEB(h->vals[idx]) : d; \
  } \
  sp_bool T##_try_get_e(T *h, SP_HK_##KK##_TYPE k, sp_strelem *out) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("fetch"); \
    sp_int idx = T##_slot(h, k); \
    if (idx < 0) return FALSE; \
    *out = h->vals[idx]; \
    return TRUE; \
  } \
  void T##_set_e(T *h, SP_HK_##KK##_TYPE k, sp_strelem v) { \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    SP_GC_ROOT(v); \
    SP_HK_##KK##_CHECK_KEY(k); \
    ENV_SET(h, k, v); \
    sp_gc_wb((void *)h); \
    if (h->len * 2 >= h->cap) T##_grow(h); \
    sp_int idx; \
    for (;;) { \
      sp_bool kf = SP_HK_##KK##_IS_FROZEN(k); \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          h->vals[idx] = v; \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      sp_hash_iter_check_add(h); \
      if (kf) break; \
      SP_HK_##KK##_OWN_KEY(h, k); \
      if (SP_HK_##KK##_HASH_VAL(k) != hv) continue; \
      idx = SP_HK_##KK##_IDX_FROM_VAL(h->mask, k, hv); \
      while (SP_HK_##KK##_OCC(h, idx)) { \
        if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
          h->vals[idx] = v; \
          return; \
        } \
        idx = (idx + 1) & h->mask; \
      } \
      break; \
    } \
    SP_HK_##KK##_MARK_OCC(h, idx); \
    h->keys[idx] = k; \
    h->vals[idx] = v; \
    SP_HORD_APPEND(h, idx, k); \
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
      SP_HDENSE(h); \
      for (sp_int i = 0; i < h->len; i++) { \
        sp_int idx = T##_slot_ord(h, h->order[i]); \
        if (idx >= 0 && (h->vals[idx] == value || sp_str_eq(SP_SEB(h->vals[idx]), needle))) return TRUE; \
      } \
    } \
    return FALSE; \
  } \
  sp_strelem T##_delete_e(T *h, SP_HK_##KK##_TYPE k) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("delete"); \
    SP_GC_ROOT(h); \
    SP_HK_##KK##_ROOT(k); \
    ENV_DEL(h, k); \
    sp_int idx = SP_HK_##KK##_HASH(h->mask, k); \
    while (SP_HK_##KK##_OCC(h, idx)) { \
      if (SP_HK_##KK##_EQ(h->keys[idx], k)) { \
        sp_strelem removed = h->vals[idx]; \
        SP_HORD_DROP(h, idx, h->keys[idx], T##_slot_ord); \
        SP_HK_##KK##_CLR_SLOT(h, idx); \
        h->vals[idx] = NULL; \
        h->len--; \
        sp_int j = (idx + 1) & h->mask; \
        while (SP_HK_##KK##_OCC(h, j)) { \
          sp_int nj = SP_HK_##KK##_HASH(h->mask, h->keys[j]); \
          if (sp_hash_should_shift(idx, j, nj)) { \
            h->keys[idx] = h->keys[j]; \
            h->vals[idx] = h->vals[j]; \
            SP_HORD_MOVED(h, idx, j); \
            SP_HK_##KK##_MARK_OCC(h, idx); \
            SP_HK_##KK##_CLR_SLOT(h, j); \
            h->vals[j] = NULL; \
            idx = j; \
          } \
          j = (j + 1) & h->mask; \
        } \
        SP_HORD_TRIM(h); \
        return removed; \
      } \
      idx = (idx + 1) & h->mask; \
    } \
    return NULL; \
  } \
  void T##_delete(T *h, SP_HK_##KK##_TYPE k) { \
    (void)T##_delete_e(h, k); \
  } \
  sp_StrArray *T##_values(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("values"); \
    if (h) SP_HDENSE(h); \
    SP_GC_ROOT(h); \
    sp_StrArray *a = sp_hash_str_arr_new_cap(h->len); \
    if (h->len == 0) return a; \
    sp_strelem *dst = a->data; \
    for (sp_int i = 0; i < h->len; i++) { \
      sp_int idx = T##_slot_ord(h, h->order[i]); \
      dst[i] = idx >= 0 ? h->vals[idx] : NULL; \
    } \
    a->len = h->len; \
    return a; \
  } \
  static void T##_copy_rehash(T *dst, T *src) { \
    if (src) SP_HDENSE(src); \
    memcpy(dst->order, src->order, (size_t)src->len * sizeof(SP_HK_##KK##_TYPE)); \
    dst->len = src->len; \
    if (src->len * 16 < src->cap) { \
      for (sp_int i = 0; i < src->len; i++) { \
        SP_HK_##KK##_TYPE k = src->order[i]; \
        uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
        sp_int si = T##_slot_ord_h(src, k, hv); \
        if (si < 0) continue; \
        sp_int idx = (sp_int)(hv & (uint64_t)dst->mask); \
        while (SP_HK_##KK##_OCC(dst, idx)) idx = (idx + 1) & dst->mask; \
        SP_HK_##KK##_MARK_OCC(dst, idx); \
        dst->keys[idx] = k; \
        dst->vals[idx] = src->vals[si]; \
      } \
    } else { \
      for (sp_int i = 0; i < src->cap; i++) { \
        if (!SP_HK_##KK##_OCC(src, i)) continue; \
        sp_int idx = SP_HK_##KK##_HASH(dst->mask, src->keys[i]); \
        while (SP_HK_##KK##_OCC(dst, idx)) idx = (idx + 1) & dst->mask; \
        SP_HK_##KK##_MARK_OCC(dst, idx); \
        dst->keys[idx] = src->keys[i]; \
        dst->vals[idx] = src->vals[i]; \
      } \
    } \
  } \
  static void T##_merge_into_presized(T *dst, T *src) { \
    if (dst) SP_HDENSE(dst); \
    if (src) SP_HDENSE(src); \
    sp_gc_wb((void *)dst); \
    for (sp_int i = 0; i < src->len; i++) { \
      SP_HK_##KK##_TYPE k = src->order[i]; \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      sp_int si = T##_slot_ord_h(src, k, hv); \
      if (si < 0) continue; \
      sp_strelem v = src->vals[si]; \
      sp_int di = (sp_int)(hv & (uint64_t)dst->mask); \
      int found = 0; \
      while (SP_HK_##KK##_OCC(dst, di)) { \
        if (SP_HK_##KK##_EQ(dst->keys[di], k)) { \
          dst->vals[di] = v; \
          found = 1; \
          break; \
        } \
        di = (di + 1) & dst->mask; \
      } \
      if (!found) { \
        sp_hash_iter_check_add(dst); \
        SP_HK_##KK##_MARK_OCC(dst, di); \
        dst->keys[di] = k; \
        dst->vals[di] = v; \
        dst->order[dst->len++] = k; \
      } \
    } \
  } \
  static void T##_merge_into_growing(T *dst, T *src) { \
    if (dst) SP_HDENSE(dst); \
    if (src) SP_HDENSE(src); \
    SP_GC_ROOT(dst); \
    SP_GC_ROOT(src); \
    sp_gc_wb((void *)dst); \
    for (sp_int i = 0; i < src->len; i++) { \
      SP_HK_##KK##_TYPE k = src->order[i]; \
      uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
      sp_int si = T##_slot_ord_h(src, k, hv); \
      if (si < 0) continue; \
      sp_strelem v = src->vals[si]; \
      sp_int di = (sp_int)(hv & (uint64_t)dst->mask); \
      int found = 0; \
      while (SP_HK_##KK##_OCC(dst, di)) { \
        if (SP_HK_##KK##_EQ(dst->keys[di], k)) { \
          dst->vals[di] = v; \
          found = 1; \
          break; \
        } \
        di = (di + 1) & dst->mask; \
      } \
      if (!found) { \
        sp_hash_iter_check_add(dst); \
        if (SP_UNLIKELY(dst->len >= (dst->cap >> 1))) { \
          T##_grow(dst); \
          di = (sp_int)(hv & (uint64_t)dst->mask); \
          while (SP_HK_##KK##_OCC(dst, di)) di = (di + 1) & dst->mask; \
        } \
        SP_HK_##KK##_MARK_OCC(dst, di); \
        dst->keys[di] = k; \
        dst->vals[di] = v; \
        dst->order[dst->len++] = k; \
      } \
    } \
  } \
  T *T##_dup(T *h) { \
    if (!h) return NULL; \
    if (h) SP_HDENSE(h); \
    SP_GC_ROOT(h); \
    if (h->len == 0) { \
      T *r = T##_new(); \
      r->default_v = h->default_v; \
      return r; \
    } \
    if (h->cap <= SP_HASH_INIT_CAP || h->len * 4 >= h->cap) { \
      T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      SP_GC_ROOT(r); \
      sp_int cap = h->cap; \
      r->default_v = h->default_v; \
      T##_alloc_buf(r, cap, 0); \
      memcpy(r->keys, h->keys, (size_t)cap * (sizeof(SP_HK_##KK##_TYPE) + sizeof(sp_strelem))); \
      memcpy(r->order, h->order, (size_t)h->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_COPY_USED(r, h, cap); \
      r->cap = cap; \
      r->mask = h->mask; \
      r->len = h->len; \
      sp_gc_payload_resize(r, 0, (size_t)cap * T##_slot_bytes); \
      return r; \
    } \
    T *r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
    SP_GC_ROOT(r); \
    T##_init_cap(r, sp_hash_cap_checked(h->len, T##_slot_bytes)); \
    r->default_v = h->default_v; \
    T##_copy_rehash(r, h); \
    return r; \
  } \
  T *T##_replace(T *h, T *o) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("replace"); \
    if (h) SP_HDENSE(h); \
    if (o) SP_HDENSE(o); \
    if (h == o) return h; \
    SP_GC_ROOT(h); \
    SP_GC_ROOT(o); \
    if (SP_UNLIKELY(IS_ENV(h))) { \
      sp_gc_wb((void *)h); \
      SP_HK_##KK##_CLR_ALL(h); \
      h->len = 0; \
      if (o) { \
        for (sp_int i = 0; i < o->len; i++) { \
          SP_HK_##KK##_TYPE k = o->order[i]; \
          sp_int oi = T##_slot_ord(o, k); \
          if (oi >= 0) T##_set_e(h, k, o->vals[oi]); \
        } \
      } \
      return h; \
    } \
    if (!o || o->len == 0) { \
      if (h->len > 0) { \
        SP_HK_##KK##_CLR_ALL(h); \
        h->len = 0; \
      } \
      return h; \
    } \
    sp_gc_wb((void *)h); \
    if (o->cap <= SP_HASH_INIT_CAP || o->len * 4 >= o->cap) { \
      sp_int cap = o->cap; \
      if (h->cap == cap) { \
        memcpy(h->keys, o->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
        memcpy(h->vals, o->vals, (size_t)cap * sizeof(sp_strelem)); \
        memcpy(h->order, o->order, (size_t)o->len * sizeof(SP_HK_##KK##_TYPE)); \
        SP_HK_##KK##_COPY_USED(h, o, cap); \
        h->len = o->len; \
        return h; \
      } \
      T *tmp = T##_stage_alloc(cap, 0); \
      SP_GC_ROOT(tmp); \
      memcpy(tmp->keys, o->keys, (size_t)cap * sizeof(SP_HK_##KK##_TYPE)); \
      memcpy(tmp->vals, o->vals, (size_t)cap * sizeof(sp_strelem)); \
      memcpy(tmp->order, o->order, (size_t)o->len * sizeof(SP_HK_##KK##_TYPE)); \
      SP_HK_##KK##_COPY_USED(tmp, o, cap); \
      tmp->len = o->len; \
      T##_commit_stage(h, tmp); \
      return h; \
    } \
    sp_int ncap = sp_hash_cap_checked(o->len, T##_slot_bytes); \
    if (h->cap == ncap) { \
      SP_HK_##KK##_CLR_ALL(h); \
      T##_copy_rehash(h, o); \
      return h; \
    } \
    T *tmp = T##_stage_alloc(ncap, 1); \
    SP_GC_ROOT(tmp); \
    T##_copy_rehash(tmp, o); \
    T##_commit_stage(h, tmp); \
    return h; \
  } \
  T *T##_merge(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("merge"); \
    if (a) SP_HDENSE(a); \
    if (b) SP_HDENSE(b); \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (!b || b->len == 0 || a == b) return T##_dup(a); \
    if (a->len == 0) { \
      T *r = T##_dup(b); \
      sp_gc_wb((void *)r); \
      r->default_v = a->default_v; \
      return r; \
    } \
    sp_int min_cap = sp_hash_cap_checked(b->len, T##_slot_bytes); \
    T *r = NULL; \
    SP_GC_ROOT(r); \
    if (min_cap <= a->cap && (a->cap <= SP_HASH_INIT_CAP || a->len * 4 >= a->cap)) { \
      r = T##_dup(a); \
    } else { \
      sp_int a_cap = sp_hash_cap_checked(a->len, T##_slot_bytes); \
      sp_int init_cap = min_cap > a_cap ? min_cap : a_cap; \
      r = (T *)sp_gc_alloc(sizeof(T), T##_fin, SCAN); \
      T##_init_cap(r, init_cap); \
      r->default_v = a->default_v; \
      T##_copy_rehash(r, a); \
    } \
    if (r->len <= (r->cap >> 1) && b->len <= (r->cap >> 1) - r->len) { \
      T##_merge_into_presized(r, b); \
    } else { \
      T##_merge_into_growing(r, b); \
    } \
    return r; \
  } \
  void T##_update(T *a, T *b) { \
    if (SP_UNLIKELY(!a)) sp_nil_recv("update"); \
    if (a) SP_HDENSE(a); \
    if (b) SP_HDENSE(b); \
    if (!b || b->len == 0 || a == b) return; \
    SP_GC_ROOT(a); \
    SP_GC_ROOT(b); \
    if (SP_UNLIKELY(IS_ENV(a))) { \
      for (sp_int i = 0; i < b->len; i++) { \
        SP_HK_##KK##_TYPE k = b->order[i]; \
        sp_int bi = T##_slot_ord(b, k); \
        if (bi >= 0) T##_set_e(a, k, b->vals[bi]); \
      } \
      return; \
    } \
    if (a->len == 0) { \
      (void)T##_replace(a, b); \
      return; \
    } \
    sp_int min_cap = sp_hash_cap_checked(b->len, T##_slot_bytes); \
    if (min_cap > a->cap) T##_grow_to(a, min_cap); \
    if (a->len <= (a->cap >> 1) && b->len <= (a->cap >> 1) - a->len) { \
      T##_merge_into_presized(a, b); \
    } else { \
      T##_merge_into_growing(a, b); \
    } \
  } \
  void T##_clear(T *h) { \
    if (SP_UNLIKELY(!h)) sp_nil_recv("clear"); \
    if (h) SP_HDENSE(h); \
    ENV_CLR(h); \
    if (h->len > 0) { \
      SP_HK_##KK##_CLR_ALL(h); \
      h->len = 0; \
    } \
  } \
  sp_bool T##_eq(T *a, T *b) { \
    if (a == b) return TRUE; \
    if (!a || !b || a->len != b->len) return FALSE; \
    if (a->len == 0) return TRUE; \
    if (a->cap > b->cap) { T *tmp = a; a = b; b = tmp; } \
    if (a->cap <= 32 || a->len * 4 >= a->cap) { \
      for (sp_int i = 0; i < a->cap; i++) { \
        if (!SP_HK_##KK##_OCC(a, i)) continue; \
        sp_int bi = T##_slot(b, a->keys[i]); \
        if (bi < 0) return FALSE; \
        if (a->vals[i] != b->vals[bi] && !sp_str_eq(SP_SEB(a->vals[i]), SP_SEB(b->vals[bi]))) return FALSE; \
      } \
    } else { \
      SP_HDENSE(a); \
      for (sp_int i = 0; i < a->len; i++) { \
        SP_HK_##KK##_TYPE k = a->order[i]; \
        uint64_t hv = SP_HK_##KK##_HASH_VAL(k); \
        sp_int ai = T##_slot_ord_h(a, k, hv); \
        sp_int bi = (sp_int)(hv & (uint64_t)b->mask); \
        while (SP_HK_##KK##_OCC(b, bi) && !SP_HK_##KK##_EQ(b->keys[bi], k)) bi = (bi + 1) & b->mask; \
        if (ai < 0 || !SP_HK_##KK##_OCC(b, bi)) return FALSE; \
        if (a->vals[ai] != b->vals[bi] && !sp_str_eq(SP_SEB(a->vals[ai]), SP_SEB(b->vals[bi]))) return FALSE; \
      } \
    } \
    return TRUE; \
  }

#define SP_HASH_DEFINE_TO_A(T, KK, BOX_V) \
  sp_PolyArray *T##_to_a(T *h) { \
    SP_GC_ROOT(h); \
    if (h) SP_HDENSE(h); \
    sp_int n = h ? h->len : 0; \
    sp_PolyArray *r = sp_PolyArray_new_cap(n); \
    SP_GC_ROOT(r); \
    sp_RbVal kv = sp_box_nil(); \
    SP_GC_ROOT_RBVAL(kv); \
    sp_RbVal vv = sp_box_nil(); \
    SP_GC_ROOT_RBVAL(vv); \
    for (sp_int i = 0; i < n; i++) { \
      SP_HK_##KK##_TYPE k = h->order[i]; \
      kv = SP_HK_##KK##_BOX(k); \
      vv = BOX_V(h, k); \
      sp_PolyArray *p = sp_PolyArray_new_cap(2); \
      p->data[0] = kv; \
      p->data[1] = vv; \
      p->len = 2; \
      sp_gc_wb((void *)r); \
      r->data[i] = sp_box_poly_array(p); \
      r->len = i + 1; \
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
int sp_StrStrHash_env_p(sp_StrStrHash *h) { return sp_StrStrHash_is_env(h); }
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

#define SP_STRSTR_IS_ENV(h)    sp_StrStrHash_is_env(h)
#define SP_NO_IS_ENV(h)        0

SP_HASH_DEFINE_STR_VAL(sp_StrStrHash, STR, sp_StrStrHash_scan, SP_STRSTR_IS_ENV,
                       SP_STRSTR_ENV_SET, SP_STRSTR_ENV_DEL, SP_STRSTR_ENV_CLR)

sp_StrStrHash *sp_StrStrHash_invert(sp_StrStrHash *h) {
  if (SP_UNLIKELY(!h)) sp_nil_recv("invert");
  SP_GC_ROOT(h);
  SP_HDENSE(h);
  sp_StrStrHash *r = sp_StrStrHash_new_cap(h->len);
  SP_GC_ROOT(r);
  sp_strelem nv = NULL;
  SP_GC_ROOT(nv);
  for (sp_int i = 0; i < h->len; i++) {
    const char *k = h->order[i];
    sp_int idx = sp_StrStrHash_slot_ord(h, k);
    if (idx < 0) continue;
    const char *nk = SP_SEB(h->vals[idx]);
    if (SP_UNLIKELY(!nk)) {
      sp_raise_cls("TypeError", "no implicit conversion of nil into String");
      return r;
    }
    nv = sp_String_key_handle(k);
    /* probe, copy, and re-probe when the copy's hash moved off the probed
       bucket (a concurrent write of the value String); a copy under the
       same hash re-walks the chain, as the probe compared pre-copy bytes.
       nk is read once: re-reading it per round would discard the frozen
       copy and retry without bound under a sustained concurrent write */
    nk = SP_SEB(h->vals[idx]);
    SP_GC_ROOT_STR(nk);
    for (;;) {
      sp_bool kf = sp_str_slice_arg_frozen(nk);
      uint64_t hv = sp_str_hash(nk);
      sp_int ri = (sp_int)(hv & r->mask);
      int found = 0;
      while (r->keys[ri] != NULL) {
        if (sp_str_probe_eq(r->keys[ri], nk)) {
          sp_gc_wb((void *)r);
          r->vals[ri] = nv;
          found = 1;
          break;
        }
        ri = (ri + 1) & r->mask;
      }
      if (found) break;
      if (!kf) {
        nk = sp_hash_key_str(nk);
        if (sp_str_hash(nk) != hv) continue;
        ri = (sp_int)(hv & r->mask);
        while (r->keys[ri] != NULL) {
          if (sp_str_probe_eq(r->keys[ri], nk)) {
            sp_gc_wb((void *)r);
            r->vals[ri] = nv;
            found = 1;
            break;
          }
          ri = (ri + 1) & r->mask;
        }
        if (found) break;
      }
      sp_gc_wb((void *)r);
      r->keys[ri] = nk;
      r->vals[ri] = nv;
      r->order[r->len++] = nk;
      break;
    }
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

SP_HASH_DEFINE_STR_VAL(sp_IntStrHash, INT, sp_IntStrHash_scan, SP_NO_IS_ENV,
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
  SP_HDENSE(h);
  sp_int n = h->len;
  if (n == 0) {
    char *r = sp_str_alloc(2);
    r[0] = '{';
    r[1] = '}';
    (((sp_str_hdr *)(r - 1)) - 1)->size |= SP_STR_SIZE_ASCII7;
    return r;
  }
  /* Small hashes (<= 10 entries: max 2 + 10*44 + 9*2 = 460 bytes) format on
     the stack; larger hashes format into a single pre-sized payload buffer. */
  char sbuf[512];
  char *buf;
  size_t cap;
  if (n <= 10) {
    buf = sbuf;
    cap = sizeof(sbuf);
  } else {
    if ((size_t)n > (SIZE_MAX - 64) / 16) sp_oom_die();
    cap = (size_t)n * 16 + 64;
    buf = (char *)sp_pl_alloc(cap);
    if (!buf) sp_oom_die();
  }
  char *p = buf;
  *p++ = '{';
  uint64_t *vn = h->vnil;
  for (sp_int i = 0; i < n; i++) {
    /* Each entry writes at most 2 (", ") + 20 (key) + 4 (" => ") + 20 (val) = 46 bytes,
       plus 1 byte for the closing '}'. */
    if (SP_UNLIKELY(cap - (size_t)(p - buf) < 48)) {
      size_t used = (size_t)(p - buf);
      size_t ncap = cap <= SIZE_MAX / 2 ? cap * 2 : (used <= SIZE_MAX - 64 ? used + 64 : SIZE_MAX);
      if (ncap - used < 48) { sp_pl_free(buf); sp_oom_die(); }
      char *nb = (char *)sp_pl_realloc(buf, ncap);
      if (!nb) { sp_pl_free(buf); sp_oom_die(); }
      buf = nb;
      p = buf + used;
      cap = ncap;
    }
    if (i > 0) {
      *p++ = ',';
      *p++ = ' ';
    }
    sp_int k = h->order[i];
    p = sp_w_int(p, k);
    memcpy(p, " => ", 4);
    p += 4;
    sp_int idx = sp_IntIntHash_slot_ord(h, k);
    if (idx < 0 || (SP_UNLIKELY(vn != NULL) && sp_nilbit_get(vn, idx))) {
      memcpy(p, "nil", 3);
      p += 3;
    } else {
      p = sp_w_int(p, h->vals[idx]);
    }
  }
  *p++ = '}';
  size_t len = (size_t)(p - buf);
  char *r = sp_str_alloc(len);
  memcpy(r, buf, len);
  if (buf != sbuf) sp_pl_free(buf);
  (((sp_str_hdr *)(r - 1)) - 1)->size |= SP_STR_SIZE_ASCII7;
  return r;
}

static inline sp_RbVal sp_StrIntHash_to_a_val(sp_StrIntHash *h, const char *k) {
  sp_int idx = sp_StrIntHash_slot_ord(h, k);
  return (idx < 0 || SP_HV_NIL(h, idx)) ? sp_box_nil() : sp_box_int(h->vals[idx]);
}
static inline sp_RbVal sp_StrStrHash_to_a_val(sp_StrStrHash *h, const char *k) {
  sp_int idx = sp_StrStrHash_slot_ord(h, k);
  return idx >= 0 ? SP_SEBOX(h->vals[idx]) : sp_box_nil();
}
static inline sp_RbVal sp_IntStrHash_to_a_val(sp_IntStrHash *h, sp_int k) {
  sp_int idx = sp_IntStrHash_slot_ord(h, k);
  return idx >= 0 ? SP_SEBOX(h->vals[idx]) : sp_box_nil();
}

SP_HASH_DEFINE_TO_A(sp_StrIntHash, STR, sp_StrIntHash_to_a_val)
SP_HASH_DEFINE_TO_A(sp_StrStrHash, STR, sp_StrStrHash_to_a_val)
SP_HASH_DEFINE_TO_A(sp_IntStrHash, INT, sp_IntStrHash_to_a_val)
