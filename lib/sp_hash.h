#ifndef SP_HASH_H
#define SP_HASH_H
/* sp_hash.h -- cold CRUD-op surface for the 4 non-poly-valued typed hashes
 * (sp_StrIntHash / sp_StrStrHash / sp_IntStrHash / sp_IntIntHash).
 *
 * The struct layouts already live in sp_types.h (shared). None of these
 * four hash types appear in optcarrot's hot loop (0 uses for 3 of them,
 * 4 non-hot uses for IntStrHash -- unlike SymPolyHash/PolyPolyHash, which
 * stay in spinel_rt.h because optcarrot calls their accessors hundreds of
 * times per frame), so the full CRUD surface -- not just the cold
 * materializers -- compiles once into libspinel_rt.a (lib/sp_hash.c)
 * instead of into every generated TU.
 *
 * inspect/to_a/invert functions that bridge to a poly-valued hash
 * (sp_StrPolyHash/sp_PolyPolyHash) or sp_PolyArray stay in spinel_rt.h --
 * moving those would require exposing the poly cluster across the archive
 * boundary, which is excluded (de-inlining poly accessors regresses
 * optcarrot fps ~15%, per project_sp_runtime_lib_eviction).
 */
#include "sp_types.h"   /* sp_StrIntHash / sp_StrStrHash / sp_IntStrHash / sp_IntIntHash */
#include "sp_gc.h"      /* sp_gc_alloc, SP_GC_ROOT, sp_mark_string */
#include "sp_array.h"   /* sp_StrArray / sp_IntArray new/push (keys/values) */
#include "sp_str.h"     /* sp_str_hash / sp_str_eq / _sp_istr_idx */
#include "sp_inspect.h" /* sp_inspect_container for the #inspect wrappers */
#include "sp_string.h"  /* sp_String builder for sp_IntIntHash_inspect */
#include "sp_re.h"      /* mrb_regexp_pattern for sp_re_gsub_str_str_hash/sub_str_str_hash */

/* The slots a Hash's tables take to hold n entries without growing (a
   table grows when an insert finds it half full), four the least: what a
   literal of n pairs starts with (_new_cap), where an empty `{}` (_new)
   takes sixteen whatever it then holds. */
static inline sp_int sp_hash_cap_for(sp_int n){sp_int c=4;while(c<2*n-1)c*=2;return c;}

/* Each buffer reserves cap order entries, but the table grows before
   its length can exceed cap / 2. Use the spare half to slide the live
   window on front deletion (shift, transform_keys!). Keep it contiguous
   for every reader, including Ruby callbacks between a delete and insert.
   The order section follows vals, or hs for a PolyPolyHash. */
static inline void *sp_order_shift(void *base, void *order, sp_int cap, sp_int len, size_t width) {
  char *next = (char *)order + width;
  if (len == 1) return base;
  if ((char *)order != (char *)base + (size_t)(cap / 2) * width) return next;
  return memmove(base, next, (size_t)(len - 1) * width);
}
#define SP_HASH_ORDER_DROP(h, k, drop) do { \
  if ((h)->order[0] == (k)) \
    (h)->order = sp_order_shift((h)->vals + (h)->cap, (h)->order, (h)->cap, (h)->len, sizeof *(h)->order); \
  else drop((h)->order, (h)->len, (k)); \
} while (0)

/* A Hash's insertion order without the entry a delete takes out. The order
   holds what the table holds for the entry -- the key pointer a String-keyed
   Hash stored, the key of an Integer- or Symbol-keyed one, a PolyPolyHash's
   slot -- so the entry is found by that value, not by comparing key bytes,
   and the entries after it move down: a few in a loop, more in one memmove,
   whose call costs more than a short loop. len is the order's length
   before the delete. */
static inline void sp_order_drop_str(const char **order, sp_int len, const char *k) {
  sp_int i = 0;
  while (i < len && order[i] != k) i++;
  if (len - 1 - i > 16) memmove(order + i, order + i + 1, sizeof *order * (size_t)(len - 1 - i));
  else for (; i + 1 < len; i++) order[i] = order[i + 1];
}
static inline void sp_order_drop_int(sp_int *order, sp_int len, sp_int k) {
  sp_int i = 0;
  while (i < len && order[i] != k) i++;
  if (len - 1 - i > 16) memmove(order + i, order + i + 1, sizeof *order * (size_t)(len - 1 - i));
  else for (; i + 1 < len; i++) order[i] = order[i + 1];
}

SP_NORETURN SP_COLD void sp_raise_hash_nil_value(void);
/* CRuby refuses a new key while the Hash is being iterated, before the key
   goes in. The loop's frame is on the recursion path, so a raise, a throw or
   a break that longjmps out of the loop drops it as the landing restores the
   path, and a return or a C break pops it by the cleanup. */
SP_NORETURN SP_COLD void sp_raise_hash_iter_add(void);
static inline void sp_hash_iter_check_add(const void *h) {
  if (SP_UNLIKELY(sp_poly_recur_seen(SP_POLY_RECUR_HASH_ITER, h, NULL))) sp_raise_hash_iter_add();
}
/* Reject structural operations before they clear entries or change how
   existing keys are found. Replacing a Hash with itself is a no-op. */
static inline void sp_hash_iter_check_change(const void *h, const char *message) {
  if (SP_UNLIKELY(sp_poly_recur_seen(SP_POLY_RECUR_HASH_ITER, h, NULL))) sp_raise_cls("RuntimeError", message);
}
static inline void sp_hash_iter_check_replace(const void *h, const void *other) {
  if (h != other) sp_hash_iter_check_change(h, "can't replace hash during iteration");
}
static inline void sp_hash_iter_leave(int *mark) { sp_poly_recur_pop(*mark); }
void sp_StrIntHash_fin(void*p);
void sp_StrIntHash_scan(void*p);
/* A Hash set up inside a bigger object that starts with it -- a Hash
   subclass instance, whose struct embeds its Hash -- as _new sets a fresh one
   up; the enclosing object is zeroed by its allocation, as _new's is. */
void sp_StrIntHash_init_embedded(sp_StrIntHash*h);
sp_StrIntHash*sp_StrIntHash_new(void);
sp_StrIntHash*sp_StrIntHash_new_cap(sp_int n);
sp_StrIntHash*sp_StrIntHash_new_with_default(sp_int d);
void sp_StrIntHash_grow(sp_StrIntHash*h);
sp_int sp_StrIntHash_get(sp_StrIntHash*h,const char*k);
/* `h[k]` that can miss: the value, or the hash's default (nil when it has none) */
sp_oint sp_StrIntHash_oget(sp_StrIntHash*h,const char*k);
/* h.fetch(k, d): the value, or d (nil included) when k is absent */
sp_oint sp_StrIntHash_fetch_or(sp_StrIntHash*h,const char*k,sp_oint d);
/* h.fetch(k) in one probe: TRUE with the value in *out, FALSE on a miss (no default) */
sp_bool sp_StrIntHash_try_get(sp_StrIntHash*h,const char*k,sp_int*out);
sp_bool sp_StrIntHash_try_vget(sp_StrIntHash*h,const char*k,sp_oint*out);
void sp_StrIntHash_set(sp_StrIntHash*h,const char*k,sp_int v);
/* `h[k] op= v` in one probe: the slot the read finds (-1 on a miss), the
   value there as `h[k]` reads it (the default on a miss), and the store into
   that slot (a set on a miss). Nothing between the read and the store may
   change the hash; an Integer value is no reference, so no barrier. */
sp_int sp_StrIntHash_opw_slot(sp_StrIntHash*h,const char*k);
static inline sp_oint sp_StrIntHash_opw_get(sp_StrIntHash*h,sp_int i){if(i<0)return h->default_nil?sp_oint_nil():sp_oint_of(h->default_v);return(SP_UNLIKELY(h->vnil!=NULL)&&sp_nilbit_get(h->vnil,i))?sp_oint_nil():sp_oint_of(h->vals[i]);}
static inline void sp_StrIntHash_opw_put(sp_StrIntHash*h,sp_int i,const char*k,sp_int v){if(i<0){sp_StrIntHash_set(h,k,v);return;}h->vals[i]=v;if(SP_UNLIKELY(h->vnil!=NULL))sp_nilbit_clr(h->vnil,i);}
sp_bool sp_StrIntHash_has_key(sp_StrIntHash*h,const char*k);
sp_bool sp_StrIntHash_has_value(sp_StrIntHash*h,sp_int v);
sp_int sp_StrIntHash_length(sp_StrIntHash*h);
void sp_StrIntHash_delete(sp_StrIntHash*h,const char*k);
sp_StrArray*sp_StrIntHash_keys(sp_StrIntHash*h);
sp_IntArray*sp_StrIntHash_values(sp_StrIntHash*h);
/* D3b-ii: a nil VALUE (sp_types.h `vnil`). set_nil stores one, oset either;
   vget answers an entry's value with its nil (a miss: nil, no default);
   delete_o answers the deleted value with its nil; has_nil_value is
   value?(nil). _get raises on a nil value: the emitter uses it only where
   it holds the hash nil-free. */
void sp_StrIntHash_set_nil(sp_StrIntHash*h,const char*k);
static inline void sp_StrIntHash_oset(sp_StrIntHash*h,const char*k,sp_oint v){if(SP_UNLIKELY(v.nil))sp_StrIntHash_set_nil(h,k);else sp_StrIntHash_set(h,k,v.v);}
sp_oint sp_StrIntHash_vget(sp_StrIntHash*h,const char*k);
void sp_StrIntHash_slice_into(sp_StrIntHash*dst,sp_StrIntHash*src,const char*k);
sp_bool sp_StrIntHash_has_nil_value(sp_StrIntHash*h);
sp_oint sp_StrIntHash_delete_o(sp_StrIntHash*h,const char*k);
sp_StrIntHash*sp_StrIntHash_merge(sp_StrIntHash*a,sp_StrIntHash*b);
void sp_StrIntHash_update(sp_StrIntHash*a,sp_StrIntHash*b);
sp_StrIntHash*sp_StrIntHash_dup(sp_StrIntHash*h);
sp_StrIntHash*sp_StrIntHash_replace(sp_StrIntHash*h,sp_StrIntHash*o);
void sp_StrIntHash_clear(sp_StrIntHash*h);
sp_bool sp_StrIntHash_eq(sp_StrIntHash*a,sp_StrIntHash*b);
void sp_StrStrHash_fin(void*p);
void sp_StrStrHash_scan(void*p);
void sp_StrStrHash_init_embedded(sp_StrStrHash*h);
sp_StrStrHash*sp_StrStrHash_new(void);
sp_StrStrHash*sp_StrStrHash_new_cap(sp_int n);
sp_StrStrHash*sp_StrStrHash_new_with_default_e(sp_strelem d);
void sp_StrStrHash_grow(sp_StrStrHash*h);
sp_strelem sp_StrStrHash_get_e(sp_StrStrHash*h,const char*k);
void sp_StrStrHash_slice_into(sp_StrStrHash*dst,sp_StrStrHash*src,const char*k);
/* the element's bytes (SP_SEB): what a reader of the String takes; the element as the container keeps it is the _e form, the handle */
static inline const char *sp_StrStrHash_get(sp_StrStrHash*h,const char*k){sp_strelem e=sp_StrStrHash_get_e(h,k);return SP_SEB(e);}
void sp_StrStrHash_set_e(sp_StrStrHash*h,const char*k,sp_strelem v);
void sp_StrStrHash_mark_env(sp_StrStrHash*h);
int sp_StrStrHash_env_p(sp_StrStrHash*h);   /* is h ENV's marked snapshot (sp_StrStrHash_mark_env)? */
sp_bool sp_StrStrHash_has_key(sp_StrStrHash*h,const char*k);
/* h.fetch(k, d) in one probe: the value's bytes, or d when k is absent */
const char *sp_StrStrHash_fetch_or(sp_StrStrHash*h,const char*k,const char*d);
sp_bool sp_StrStrHash_try_get_e(sp_StrStrHash*h,const char*k,sp_strelem*out);
sp_strelem sp_StrStrHash_delete_e(sp_StrStrHash*h,const char*k);
sp_bool sp_StrStrHash_has_value_e(sp_StrStrHash*h,sp_strelem v);
sp_int sp_StrStrHash_length(sp_StrStrHash*h);
void sp_StrStrHash_delete(sp_StrStrHash*h,const char*k);
sp_StrArray*sp_StrStrHash_keys(sp_StrStrHash*h);
sp_StrArray*sp_StrStrHash_values(sp_StrStrHash*h);
sp_StrStrHash*sp_StrStrHash_invert(sp_StrStrHash*h);
void sp_StrStrHash_update(sp_StrStrHash*a,sp_StrStrHash*b);
sp_StrStrHash*sp_StrStrHash_dup(sp_StrStrHash*h);
sp_StrStrHash*sp_StrStrHash_merge(sp_StrStrHash*a,sp_StrStrHash*b);
sp_StrStrHash*sp_StrStrHash_replace(sp_StrStrHash*h,sp_StrStrHash*o);
void sp_StrStrHash_clear(sp_StrStrHash*h);
sp_bool sp_StrStrHash_eq(sp_StrStrHash*a,sp_StrStrHash*b);
void sp_IntStrHash_fin(void*p);
void sp_IntStrHash_scan(void*p);
void sp_IntStrHash_init_embedded(sp_IntStrHash*h);
sp_IntStrHash*sp_IntStrHash_new(void);
sp_IntStrHash*sp_IntStrHash_new_cap(sp_int n);
sp_IntStrHash*sp_IntStrHash_new_with_default_e(sp_strelem d);
void sp_IntStrHash_grow(sp_IntStrHash*h);
void sp_IntStrHash_set_e(sp_IntStrHash*h,sp_int k,sp_strelem v);
sp_strelem sp_IntStrHash_get_e(sp_IntStrHash*h,sp_int k);
void sp_IntStrHash_slice_into(sp_IntStrHash*dst,sp_IntStrHash*src,sp_int k);
static inline const char *sp_IntStrHash_get(sp_IntStrHash*h,sp_int k){sp_strelem e=sp_IntStrHash_get_e(h,k);return SP_SEB(e);}
sp_IntStrHash*sp_IntStrHash_merge(sp_IntStrHash*a,sp_IntStrHash*b);
void sp_IntStrHash_update(sp_IntStrHash*a,sp_IntStrHash*b);
sp_bool sp_IntStrHash_has_key(sp_IntStrHash*h,sp_int k);
const char *sp_IntStrHash_fetch_or(sp_IntStrHash*h,sp_int k,const char*d);
sp_bool sp_IntStrHash_has_value_e(sp_IntStrHash*h,sp_strelem v);
sp_int sp_IntStrHash_length(sp_IntStrHash*h);
sp_IntArray*sp_IntStrHash_keys(sp_IntStrHash*h);
sp_StrArray*sp_IntStrHash_values(sp_IntStrHash*h);
sp_IntStrHash*sp_IntStrHash_dup(sp_IntStrHash*h);
sp_IntStrHash*sp_IntStrHash_replace(sp_IntStrHash*h,sp_IntStrHash*o);
sp_bool sp_IntStrHash_eq(sp_IntStrHash*a,sp_IntStrHash*b);
void sp_IntIntHash_fin(void*p);
void sp_IntIntHash_init_embedded(sp_IntIntHash*h);
sp_IntIntHash*sp_IntIntHash_new(void);
sp_IntIntHash*sp_IntIntHash_new_cap(sp_int n);
sp_IntIntHash*sp_IntIntHash_new_with_default(sp_int d);
void sp_IntIntHash_grow(sp_IntIntHash*h);
void sp_IntIntHash_set(sp_IntIntHash*h,sp_int k,sp_int v);
sp_int sp_IntIntHash_opw_slot(sp_IntIntHash*h,sp_int k);
static inline sp_oint sp_IntIntHash_opw_get(sp_IntIntHash*h,sp_int i){if(i<0)return h->default_nil?sp_oint_nil():sp_oint_of(h->default_v);return(SP_UNLIKELY(h->vnil!=NULL)&&sp_nilbit_get(h->vnil,i))?sp_oint_nil():sp_oint_of(h->vals[i]);}
static inline void sp_IntIntHash_opw_put(sp_IntIntHash*h,sp_int i,sp_int k,sp_int v){if(i<0){sp_IntIntHash_set(h,k,v);return;}h->vals[i]=v;if(SP_UNLIKELY(h->vnil!=NULL))sp_nilbit_clr(h->vnil,i);}
sp_int sp_IntIntHash_get(sp_IntIntHash*h,sp_int k);
/* D3b-ii: as the sp_StrIntHash ones above */
void sp_IntIntHash_set_nil(sp_IntIntHash*h,sp_int k);
static inline void sp_IntIntHash_oset(sp_IntIntHash*h,sp_int k,sp_oint v){if(SP_UNLIKELY(v.nil))sp_IntIntHash_set_nil(h,k);else sp_IntIntHash_set(h,k,v.v);}
sp_oint sp_IntIntHash_vget(sp_IntIntHash*h,sp_int k);
void sp_IntIntHash_slice_into(sp_IntIntHash*dst,sp_IntIntHash*src,sp_int k);
sp_bool sp_IntIntHash_has_nil_value(sp_IntIntHash*h);
sp_oint sp_IntIntHash_delete_o(sp_IntIntHash*h,sp_int k);
sp_IntIntHash*sp_IntIntHash_merge(sp_IntIntHash*a,sp_IntIntHash*b);
void sp_IntIntHash_update(sp_IntIntHash*a,sp_IntIntHash*b);
void sp_IntIntHash_delete(sp_IntIntHash*h,sp_int k);
sp_bool sp_IntStrHash_try_get_e(sp_IntStrHash*h,sp_int k,sp_strelem*out);
sp_strelem sp_IntStrHash_delete_e(sp_IntStrHash*h,sp_int k);
void sp_IntStrHash_delete(sp_IntStrHash*h,sp_int k);
sp_oint sp_IntIntHash_oget(sp_IntIntHash*h,sp_int k);
sp_oint sp_IntIntHash_fetch_or(sp_IntIntHash*h,sp_int k,sp_oint d);
sp_bool sp_IntIntHash_try_get(sp_IntIntHash*h,sp_int k,sp_int*out);
sp_bool sp_IntIntHash_try_vget(sp_IntIntHash*h,sp_int k,sp_oint*out);
sp_bool sp_IntIntHash_has_key(sp_IntIntHash*h,sp_int k);
/* The key-taking ops of an Integer-keyed hash with an sp_oint key. A nil
   key matches no entry -- the emitter passes a key of another class (a
   String into {1 => 2}) as nil, a miss whatever the hash holds -- so each
   answers as its sp_int-key op does for a missing key. */
static inline sp_int sp_IntIntHash_get_okey(sp_IntIntHash*h,sp_oint k){if (SP_UNLIKELY(!h)) sp_nil_recv("[]");if(SP_UNLIKELY(k.nil))return h->default_v;return sp_IntIntHash_get(h,k.v);}
static inline sp_oint sp_IntIntHash_oget_okey(sp_IntIntHash*h,sp_oint k){if(SP_UNLIKELY(k.nil))return(!h||h->default_nil)?sp_oint_nil():sp_oint_of(h->default_v);return sp_IntIntHash_oget(h,k.v);}
static inline sp_oint sp_IntIntHash_fetch_or_okey(sp_IntIntHash*h,sp_oint k,sp_oint d){if(SP_UNLIKELY(k.nil))return d;return sp_IntIntHash_fetch_or(h,k.v,d);}
static inline sp_bool sp_IntIntHash_has_key_okey(sp_IntIntHash*h,sp_oint k){return !k.nil&&sp_IntIntHash_has_key(h,k.v);}
static inline void sp_IntIntHash_delete_okey(sp_IntIntHash*h,sp_oint k){if(!k.nil)sp_IntIntHash_delete(h,k.v);}
static inline sp_bool sp_IntIntHash_try_get_okey(sp_IntIntHash*h,sp_oint k,sp_int*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");if(SP_UNLIKELY(k.nil))return FALSE;return sp_IntIntHash_try_get(h,k.v,out);}
static inline sp_bool sp_IntIntHash_try_vget_okey(sp_IntIntHash*h,sp_oint k,sp_oint*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");if(SP_UNLIKELY(k.nil))return FALSE;return sp_IntIntHash_try_vget(h,k.v,out);}
static inline sp_oint sp_IntIntHash_delete_o_okey(sp_IntIntHash*h,sp_oint k){if(SP_UNLIKELY(!h))sp_nil_recv("delete");if(SP_UNLIKELY(k.nil))return sp_oint_nil();return sp_IntIntHash_delete_o(h,k.v);}
static inline sp_strelem sp_IntStrHash_get_okey_e(sp_IntStrHash*h,sp_oint k){if (SP_UNLIKELY(!h)) sp_nil_recv("[]");if(SP_UNLIKELY(k.nil))return h->default_v;return sp_IntStrHash_get_e(h,k.v);}
static inline const char *sp_IntStrHash_get_okey(sp_IntStrHash*h,sp_oint k){sp_strelem e=sp_IntStrHash_get_okey_e(h,k);return SP_SEB(e);}
static inline sp_bool sp_IntStrHash_has_key_okey(sp_IntStrHash*h,sp_oint k){return !k.nil&&sp_IntStrHash_has_key(h,k.v);}
static inline const char *sp_IntStrHash_fetch_or_okey(sp_IntStrHash*h,sp_oint k,const char*d){if(SP_UNLIKELY(k.nil))return d;return sp_IntStrHash_fetch_or(h,k.v,d);}
static inline void sp_IntStrHash_delete_okey(sp_IntStrHash*h,sp_oint k){if(!k.nil)sp_IntStrHash_delete(h,k.v);}
static inline sp_bool sp_IntStrHash_try_get_okey_e(sp_IntStrHash*h,sp_oint k,sp_strelem*out){if(SP_UNLIKELY(!h))sp_nil_recv("fetch");if(SP_UNLIKELY(k.nil))return FALSE;return sp_IntStrHash_try_get_e(h,k.v,out);}
static inline sp_strelem sp_IntStrHash_delete_okey_e(sp_IntStrHash*h,sp_oint k){if(SP_UNLIKELY(!h))sp_nil_recv("delete");if(SP_UNLIKELY(k.nil))return NULL;return sp_IntStrHash_delete_e(h,k.v);}
sp_int sp_IntIntHash_length(sp_IntIntHash*h);
sp_IntArray*sp_IntIntHash_keys(sp_IntIntHash*h);
sp_IntArray*sp_IntIntHash_values(sp_IntIntHash*h);
sp_bool sp_IntIntHash_has_value(sp_IntIntHash*h,sp_int v);
sp_bool sp_IntIntHash_eq(sp_IntIntHash*a,sp_IntIntHash*b);
sp_IntIntHash*sp_IntIntHash_dup(sp_IntIntHash*h);
sp_IntIntHash*sp_IntIntHash_replace(sp_IntIntHash*h,sp_IntIntHash*o);
void sp_IntIntHash_clear(sp_IntIntHash*h);
const char*sp_StrIntHash_inspect(sp_StrIntHash*h);
sp_int sp_StrIntHash_proc_fn(void *cap, sp_int argc, sp_int *args);
const char*sp_StrStrHash_inspect(sp_StrStrHash*h);
const char*sp_IntStrHash_inspect(sp_IntStrHash*h);
const char*sp_IntIntHash_inspect(sp_IntIntHash*h);

sp_PolyArray*sp_StrIntHash_to_a(sp_StrIntHash*h);
sp_PolyArray*sp_StrStrHash_to_a(sp_StrStrHash*h);
sp_PolyArray*sp_IntStrHash_to_a(sp_IntStrHash*h);

/* ---- sp_str_sub_str_str_hash relocated from spinel_rt.h (0 optcarrot uses). ---- */
const char *sp_str_sub_str_str_hash(const char *str, const char *pat, sp_StrStrHash *h);
const char *sp_str_gsub_str_str_hash(const char *str, const char *pat, sp_StrStrHash *h);

/* ---- Regexp#gsub/#sub with a replacement Hash: relocated from
   spinel_rt.h (0 optcarrot uses). Needs mrb_regexp_pattern/re_exec
   (sp_re.h, included by lib/sp_cold.c already). ---- */
const char *sp_re_gsub_str_str_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h);
const char *sp_re_sub_str_str_hash(mrb_regexp_pattern *pat, const char *str, sp_StrStrHash *h);
/* The same with a Hash of any keys, read with its #[] (a default proc runs)
   on each match as a String, the value as its to_s (sp_poly_cold.c). */
typedef struct sp_PolyPolyHash sp_PolyPolyHash;
const char *sp_re_gsub_poly_hash(mrb_regexp_pattern *pat, const char *str, sp_PolyPolyHash *h);
const char *sp_re_sub_poly_hash(mrb_regexp_pattern *pat, const char *str, sp_PolyPolyHash *h);
const char *sp_PolyPolyHash_repl(sp_PolyPolyHash *h, const char *key);
const char *sp_PolyPolyHash_repl_bytes(sp_PolyPolyHash *h, const char *m, size_t mlen, int m_bin);

/* ---- sp_IntStrHash_clear: missed in the original CRUD batch
   (present for the other 3 hash types, overlooked for this one). ---- */
void sp_IntStrHash_clear(sp_IntStrHash*h);

#endif
