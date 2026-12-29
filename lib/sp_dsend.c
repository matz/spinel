/* sp_dsend.c -- the walk of the run-time method table (sp_dsend.h).
 *
 * Compiled into libspinel_rt.a: only a program whose sends by a run-time
 * name go through its table calls sp_dsend_dyn, so only such a program links
 * this file.
 */
#include <stdint.h>
#include <string.h>

#include "sp_alloc.h"   /* sp_raise_cls, sp_box_sym */
#include "sp_exc.h"     /* sp_raise_arity */
#include "sp_dsend.h"

static const sp_DsendTable *sp_dsend_tab;

/* Per-worker direct-mapped method lookup cache (zero locking under SP_THREADS).
 * Keyed by (tab, ci, name) where tab is t->inst or t->meta.
 * Dynamic-guard invariant:
 * - A cached guarded row (SP_DSEND_GUARDED) always re-evaluates r->live() on hit.
 * - If sp_dsend_find encounters any inactive guarded row before falling back to
 *   method_missing (or superclass), the fallback is NOT cached so later
 *   define_method activation on the subclass is immediately observed.
 */
#define SP_DSEND_CACHE_SIZE 256u
#define SP_DSEND_CACHE_MASK (SP_DSEND_CACHE_SIZE - 1u)
typedef struct {
  const sp_DsendClass *tab;
  const sp_DsendRow *row;
  sp_sym name;
  int32_t ci;
  uint8_t is_mm;
} sp_DsendCacheEntry;
static SP_TLS sp_DsendCacheEntry sp_dsend_cache[SP_DSEND_CACHE_SIZE];

static inline unsigned sp_dsend_cache_slot(const sp_DsendClass *tab, int32_t ci, sp_sym name) {
  uintptr_t k = ((uintptr_t)tab >> 4) ^ ((uintptr_t)(uint32_t)ci * 2654435761u) ^ ((uintptr_t)name * 40503u);
  return (unsigned)((k ^ (k >> 8)) & SP_DSEND_CACHE_MASK);
}

void sp_dsend_install(const sp_DsendTable *t) {
  sp_dsend_tab = t;
  memset(sp_dsend_cache, 0, sizeof sp_dsend_cache);
}

/* The row of `name` in class ci's own rows, or NULL. */
static const sp_DsendRow *sp_dsend_own(const sp_DsendClass *k, sp_sym name) {
  int lo = 0, hi = (int)k->n - 1;
  while (lo <= hi) {
    int mid = lo + (hi - lo) / 2;
    sp_sym s = k->rows[mid].sym;
    if (s == name) return &k->rows[mid];
    if (s < name) lo = mid + 1;
    else hi = mid - 1;
  }
  return NULL;
}

/* The first row of `name` from class ci up its superclasses, or NULL. The
   visibility it answers goes to *vis; a guarded row that is not live, and an
   undef, answer NULL (the method is gone, whatever the superclasses hold).
   Sets *saw_guarded = 1 if an inactive guarded row was encountered. */
static const sp_DsendRow *sp_dsend_find(const sp_DsendClass *tab, int32_t ncls, int32_t ci, sp_sym name, int *vis, int *saw_guarded) {
  for (int depth = 0; ci >= 0 && ci < ncls && depth < 4096; depth++) {
    const sp_DsendClass *k = &tab[ci];
    const sp_DsendRow *r = k->n ? sp_dsend_own(k, name) : NULL;
    if (!r) { ci = k->parent; continue; }
    if (r->flags & SP_DSEND_UNDEF) return NULL;
    int v = r->vis;
    if (r->flags & SP_DSEND_GUARDED) {
      v = r->live();
      if (!v) { *saw_guarded = 1; return NULL; }
    }
    *vis = v;
    return r;
  }
  return NULL;
}

/* The program's NoMethodError, with the call's arguments listed for its #args. */
static SP_NOINLINE sp_RbVal sp_dsend_miss(const sp_DsendTable *t, sp_RbVal recv, sp_sym name, int argc,
                                          const sp_RbVal *argv, int why) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(recv);
  sp_RbVal ans;
  if (why == SP_DSEND_MISS_UNDEFINED && sp_OpenStruct_send_missing(recv, name, argc, argv, &ans)) return ans;
  sp_stage_args_msg(NULL, argc, (sp_RbVal *)argv);
  return t->miss(recv, name, why);
}

static sp_RbVal sp_dsend_call(const sp_DsendTable *t, const sp_DsendRow *r, sp_RbVal recv, sp_sym name,
                              int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos) {
  if (r->flags & SP_DSEND_NEEDS_SITE) return sp_dsend_miss(t, recv, name, argc, argv, SP_DSEND_MISS_SITE);
  if ((r->flags & SP_DSEND_ARITY) && (argc < r->amin || (r->amax >= 0 && argc > r->amax)))
    sp_raise_arity(argc, r->amin, r->amax, NULL);
  return r->fn(recv, argc, argv, blk, kwpos);
}

sp_RbVal sp_dsend_dyn(sp_RbVal recv, sp_sym name, int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos, int public_only) {
  const sp_DsendTable *t = sp_dsend_tab;
  if (!t) sp_raise_cls("NotImplementedError", "spinel: no method table for a send by a run-time name");
  const sp_DsendClass *tab = NULL;
  int32_t ci = -1;
  /* an object's class (its singleton class after `def obj.m`), the class
     an object of one under a builtin holds (it is boxed as the builtin's
     value), a class's own class methods; any other value holds none of the
     program's */
  if (recv.tag == SP_TAG_OBJ && recv.v.p) {
    tab = t->inst;
    ci = recv.cls_id >= 0 || !sp_bsub_cls_fn ? recv.cls_id : sp_bsub_cls_fn(recv);
  }
  else if (recv.tag == SP_TAG_CLASS) { tab = t->meta; ci = recv.cls_id; }
  if (!tab || ci < 0 || ci >= t->ncls) return sp_dsend_miss(t, recv, name, argc, argv, SP_DSEND_MISS_UNDEFINED);

  sp_DsendCacheEntry *ent = &sp_dsend_cache[sp_dsend_cache_slot(tab, ci, name)];
  if (SP_LIKELY(ent->tab == tab && ent->ci == ci && ent->name == name)) {
    const sp_DsendRow *cr = ent->row;
    if (!ent->is_mm) {
      int vis = cr->vis;
      if (SP_UNLIKELY(cr->flags & SP_DSEND_GUARDED)) {
        vis = cr->live();
        if (!vis) { ent->tab = NULL; goto slow_miss; }
      }
      if (public_only && vis != SP_DSEND_PUBLIC)
        return sp_dsend_miss(t, recv, name, argc, argv, vis == SP_DSEND_PROTECTED ? SP_DSEND_MISS_PROTECTED : SP_DSEND_MISS_PRIVATE);
      return sp_dsend_call(t, cr, recv, name, argc, argv, blk, kwpos);
    } else {
      if (SP_UNLIKELY(cr->flags & SP_DSEND_GUARDED) && !cr->live()) {
        ent->tab = NULL;
        goto slow_miss;
      }
      sp_RbVal av[argc + 1];
      av[0] = sp_box_sym(name);
      for (int i = 0; i < argc; i++) av[i + 1] = argv[i];
      return sp_dsend_call(t, cr, recv, t->mm_sym, argc + 1, av, blk, kwpos);
    }
  }

slow_miss:;
  int vis = 0, saw_guarded = 0;
  const sp_DsendRow *r = sp_dsend_find(tab, t->ncls, ci, name, &vis, &saw_guarded);
  if (r) {
    ent->tab = tab; ent->row = r; ent->ci = ci; ent->name = name; ent->is_mm = 0;
    if (public_only && vis != SP_DSEND_PUBLIC)
      return sp_dsend_miss(t, recv, name, argc, argv, vis == SP_DSEND_PROTECTED ? SP_DSEND_MISS_PROTECTED : SP_DSEND_MISS_PRIVATE);
    return sp_dsend_call(t, r, recv, name, argc, argv, blk, kwpos);
  }
  /* CRuby's dispatch calls the receiver's method_missing, private or not,
     with the name first */
  int mvis = 0, mm_saw_guarded = 0;
  const sp_DsendRow *mm = t->mm_sym != (sp_sym)-1 ? sp_dsend_find(tab, t->ncls, ci, t->mm_sym, &mvis, &mm_saw_guarded) : NULL;
  if (mm) {
    if (!saw_guarded && !mm_saw_guarded) {
      ent->tab = tab; ent->row = mm; ent->ci = ci; ent->name = name; ent->is_mm = 1;
    }
    /* (the arguments are the caller's, rooted there; the name is no object) */
    sp_RbVal av[argc + 1];
    av[0] = sp_box_sym(name);
    for (int i = 0; i < argc; i++) av[i + 1] = argv[i];
    return sp_dsend_call(t, mm, recv, t->mm_sym, argc + 1, av, blk, kwpos);
  }
  return sp_dsend_miss(t, recv, name, argc, argv, SP_DSEND_MISS_UNDEFINED);
}
