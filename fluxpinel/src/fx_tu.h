#ifndef FX_TU_H
#define FX_TU_H

#define SP_SHARE_STRING_LITERALS 1
#define SP_SHARE_BOX_HANDLES 1
#ifndef SP_TU_BIVAR_USER
#define SP_TU_BIVAR_USER 1
#endif
#include "spinel_rt.h"

/* Fluxpinel class ids start here, far above the ids that spinel codegen gives
   the classes of an AOT program (0, 1, ...). In the host build, an id from
   0 up to this one is a class of the kernel. */
#define FX_CLS_BASE 0x100000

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

#endif
