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

void sp_dsend_install(const sp_DsendTable *t) {
  sp_dsend_tab = t;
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
   undef, answer NULL (the method is gone, whatever the superclasses hold). */
static const sp_DsendRow *sp_dsend_find(const sp_DsendClass *tab, int32_t ncls, int32_t ci, sp_sym name, int *vis) {
  for (int depth = 0; ci >= 0 && ci < ncls && depth < 4096; depth++) {
    const sp_DsendClass *k = &tab[ci];
    const sp_DsendRow *r = k->n ? sp_dsend_own(k, name) : NULL;
    if (!r) { ci = k->parent; continue; }
    if (r->flags & SP_DSEND_UNDEF) return NULL;
    int v = r->vis;
    if (r->flags & SP_DSEND_GUARDED) {
      v = r->live();
      if (!v) return NULL;
    }
    *vis = v;
    return r;
  }
  return NULL;
}

static sp_RbVal sp_dsend_call(const sp_DsendTable *t, const sp_DsendRow *r, sp_RbVal recv, sp_sym name,
                              int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos) {
  if (r->flags & SP_DSEND_NEEDS_SITE) return t->miss(recv, name, SP_DSEND_MISS_SITE);
  if ((r->flags & SP_DSEND_ARITY) && (argc < r->amin || (r->amax >= 0 && argc > r->amax)))
    sp_raise_arity(argc, r->amin, r->amax, NULL);
  return r->fn(recv, argc, argv, blk, kwpos);
}

sp_RbVal sp_dsend_dyn(sp_RbVal recv, sp_sym name, int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos, int public_only) {
  const sp_DsendTable *t = sp_dsend_tab;
  if (!t) sp_raise_cls("NotImplementedError", "spinel: no method table for a send by a run-time name");
  const sp_DsendClass *tab = NULL;
  int32_t ci = -1;
  /* an object's class (its singleton class after `def obj.m`), a class's
     own class methods; any other value holds none of the program's */
  if (recv.tag == SP_TAG_OBJ && recv.v.p) { tab = t->inst; ci = recv.cls_id; }
  else if (recv.tag == SP_TAG_CLASS) { tab = t->meta; ci = recv.cls_id; }
  int vis = 0;
  const sp_DsendRow *r = tab ? sp_dsend_find(tab, t->ncls, ci, name, &vis) : NULL;
  if (r) {
    if (public_only && vis != SP_DSEND_PUBLIC)
      return t->miss(recv, name, vis == SP_DSEND_PROTECTED ? SP_DSEND_MISS_PROTECTED : SP_DSEND_MISS_PRIVATE);
    return sp_dsend_call(t, r, recv, name, argc, argv, blk, kwpos);
  }
  /* CRuby's dispatch calls the receiver's method_missing, private or not,
     with the name first */
  int mvis = 0;
  const sp_DsendRow *mm = tab && t->mm_sym != (sp_sym)-1 ? sp_dsend_find(tab, t->ncls, ci, t->mm_sym, &mvis) : NULL;
  if (mm) {
    /* (the arguments are the caller's, rooted there; the name is no object) */
    sp_RbVal av[argc + 1];
    av[0] = sp_box_sym(name);
    for (int i = 0; i < argc; i++) av[i + 1] = argv[i];
    return sp_dsend_call(t, mm, recv, t->mm_sym, argc + 1, av, blk, kwpos);
  }
  return t->miss(recv, name, SP_DSEND_MISS_UNDEFINED);
}
