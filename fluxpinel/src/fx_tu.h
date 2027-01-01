#ifndef FX_TU_H
#define FX_TU_H

#define SP_SHARE_STRING_LITERALS 1
#define SP_SHARE_BOX_HANDLES 1
#ifndef SP_TU_BIVAR_USER
#define SP_TU_BIVAR_USER 1
#endif
#include "spinel_rt.h"

/* Fluxpinel class ids start here, above the ids that spinel codegen gives
   the classes of an AOT program (0, 1, ...), their singleton classes and the
   classes made at run time (lib/sp_types.h). In the host build, an id from
   0 up to this one is a class of the kernel. */
#define FX_CLS_BASE (4 * SP_SCLASS_OFF)

/* Builtin classes Fluxpinel names that have no numeric id in
   SP_BUILTIN_CLASSES(X) sit at FX_EXTRA_BUILTIN_BASE and down, clear of
   Spinel's SP_BUILTIN_CLASS_ID_LO/SP_BUILTIN_CLASS_ID_SPAN range and
   SP_CLASS_NIL_ID (-900). */
#define FX_EXTRA_BUILTIN_BASE (-500)

/* The ids of the exception classes that only the runtime names (LoadError,
   Math::DomainError, ...) count down from here, below the builtin table. */
#define FX_EXC_CLS_BASE (-1000)

void fx_tu_init(void);
void fx_tu_hooks(void);

/* Convert a freshly allocated typed Hash into a general sp_PolyPolyHash so
   Hash mutators (transform_keys!, []=, delete, merge!, ...) work with any key
   or value type. Preserves nil, already-poly Hashes, defaults, and frozen state. */
static inline sp_RbVal fx_box_poly_hash(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_POLY_POLY_HASH) return v;
  sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(v);
  return h ? sp_box_obj(h, SP_BUILTIN_POLY_POLY_HASH) : v;
}

/* Same as fx_box_poly_hash, preserving receiver identity when a bop returns self. */
static inline sp_RbVal fx_bop_poly_hash(sp_RbVal recv, sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_POLY_POLY_HASH ||
      (recv.tag == SP_TAG_OBJ && v.v.p == recv.v.p))
    return v;
  return fx_box_poly_hash(v);
}

/* Convert a freshly allocated typed Array into a general sp_PolyArray so any
   subsequent Ruby mutator (map!, []=, <<, unshift, replace, ...) can store
   elements of any type. Preserves nil, already-poly Arrays, and frozen state. */
static inline sp_RbVal fx_box_poly_arr(sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_POLY_ARRAY) return v;
  SP_GC_ROOT_RBVAL(v);
  int frozen = sp_poly_frozen(v);
  sp_PolyArray *pa = sp_poly_to_poly_array(v);
  if (frozen) {
    pa->frozen = 1;
    sp_gc_freeze(pa);
  }
  return sp_box_poly_array(pa);
}

/* Same as fx_box_poly_arr, preserving receiver identity when a bop returns
   self (e.g. $LOAD_PATH.clear or $LOAD_PATH.freeze). */
static inline sp_RbVal fx_bop_poly_arr(sp_RbVal recv, sp_RbVal v) {
  if (v.tag != SP_TAG_OBJ || !v.v.p || v.cls_id == SP_BUILTIN_POLY_ARRAY ||
      (recv.tag == SP_TAG_OBJ && v.v.p == recv.v.p))
    return v;
  return fx_box_poly_arr(v);
}

#endif
