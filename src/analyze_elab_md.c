/* analyze_elab_md.c -- Class-body `unless method_defined?` folding and
   module/class `super` owner queries from the load record. */
#include "analyze_elab_internal.h"
#include "call_plan.h"

/* ---- class-body `unless method_defined?` folding during the scope walk ---- */
static int lr_opaque_may_define_before(Compiler *c, int k, const char *name, LoadPoint p) {
  const LrHist *oh = lr_hist(c->lrec, LR_KEY_OPAQUE, lr_const_owner(k), "", 0);
  for (int i = 0; oh && i < oh->n; i++) {
    const LrDef *o = &oh->v[i];
    if (o->kind != LR_OPAQUE || o->vis != LR_OPAQUE_DEFINES) continue;
    if (!o->unplaced && elab_cmp(elab_point_of(c, o->node), p) == PROG_AFTER) continue;
    int node = o->node;
    const char *nm = node >= 0 && nt_kind(c->nt, node) == NK_CallNode ? nt_str(c->nt, node, "name") : NULL;
    if (nm && is_mixin_call(nm)) {
      int ac;
      const int *av = nt_call_args(c->nt, node, &ac);
      int ok = ac > 0;
      for (int q = 0; q < ac && ok; q++) {
        const char *bn = lr_unreopened_builtin_mixin_ref(c, av[q]);
        ok = bn ? lr_builtin_mixin_lacks(bn, name) : lr_class_ref_at(c, av[q], NULL) >= 0;
      }
      if (ok) continue;
    }
    if (nm && is_send_family(nm)) {
      const char *sent = call_sent_name(c->nt, node, NULL);
      if (sent && !lr_defines(c->lrec, sent) && !is_method_naming_call(sent) && !visibility_of_name(sent)) continue;
    }
    return 1;
  }
  return 0;
}
static int lr_md_vis_match(int vis, int mask) {
  return (core_bit_of_vis(vis) & mask) != 0;
}
static int lr_md_core_match(int bv, int mask) {
  return bv > 0 && (bv & mask) != 0;
}
static int lr_md_def_sure(Compiler *c, const LrDef *d, LoadPoint p) {
  if (!d || !lr_may_not_have_run(c, d, p)) return 1;
  LrStmt f;
  const LrStmt *st = lr_form_stmt(c, d->node, &f);
  return nt_int(c->nt, d->node, "cond_all_arms", 0) &&
         !(d->may || (st && (st->may || st->fmay || st->fpartial))) &&
         !(st && prog_load_deferred(c, st->file));
}
/* Does any module transitively prepended or included into `cur` before `p`
   have an opaque definer before `p` that may define/remove `m`? */
static int lr_md_mixins_opaque_before(Compiler *c, int cur, const char *m, LoadPoint p) {
  LoadRecord *r = c->lrec;
  int ncls = c->nclasses;
  if (ncls <= 0) return 0;
  unsigned char *seen = sp_xcalloc((size_t)ncls + 1, 1);
  int *stk = sp_xmalloc(sizeof(int) * ((size_t)ncls + 1));
  int top = 0, hit = 0;
  if (cur >= LR_MAIN && cur < ncls) {
    seen[cur + 1] = 1;
    stk[top++] = cur;
  }
  while (top > 0) {
    int k = stk[--top];
    LrClass *kc = lr_class(r, k);
    for (int i = 0; kc && i < kc->nmix; i++) {
      LrMixin *mx = &kc->mix[i];
      if (mx->kind != LR_PREPEND && mx->kind != LR_INCLUDE) continue;
      if (lr_mixed_before(c, mx, p, 0, elab_mixin_may(c, mx)) == ELAB_NO) continue;
      int mc = lr_mixin_class(c, mx);
      if (mc < 0 || mc >= ncls) continue;
      if (lr_opaque_may_define_before(c, mc, m, p)) { hit = 1; goto done; }
      if (!seen[mc + 1]) { seen[mc + 1] = 1; stk[top++] = mc; }
    }
  }
done:
  free(seen);
  free(stk);
  return hit;
}
/* Check one owner step (cls, optionally with LR_AFTER_MAIN) for method m at p:
   returns 1 (defined & matching vis), 0 (not defined / stopped / non-matching vis),
   -1 (unknown), or -2 (not found on this owner; *vis_over updated if a visibility
   word on this owner overrides inherited visibility). */
static int lr_md_step(Compiler *c, int cur, const char *m, int mask, LoadPoint p, int depth, unsigned extra, int *vis_over) {
  if (lr_opaque_may_define_before(c, cur, m, p) || lr_md_mixins_opaque_before(c, cur, m, p)) return -1;
  const LrDef *d = NULL;
  int unsure = 0;
  int o = lr_search_one(c, cur, 0, m, -1, p, 0, 0, &d, depth, &unsure, LR_MIXIN_STOPS | extra);
  if (o == ELAB_UNKNOWN || unsure) return -1;
  if (o == LR_STOP) return (!d || lr_may_not_have_run(c, d, p)) ? -1 : 0;
  /* remove_method only clears this owner's table; inherited lookup continues up
     the ancestor chain unless the removal itself is uncertain. */
  if (o == ELAB_NO && d && d->kind == LR_REMOVE && lr_may_not_have_run(c, d, p)) return -1;
  if (o == ELAB_YES) {
    if (!lr_md_def_sure(c, d, p)) return -1;
    if (*vis_over >= 0) return lr_md_vis_match(*vis_over, mask);
    const LrDef *vd = NULL;
    int vunsure = 0;
    int vo = lr_search_one(c, cur, 0, m, -1, p, 0, LR_ENTRY_VIS, &vd, depth, &vunsure, LR_MIXIN_STOPS | extra);
    if (vo != ELAB_YES || vunsure || !vd) return -1;
    if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) {
      if (vd != d || !lr_md_def_sure(c, vd, p)) return -1;
    }
    return lr_md_vis_match(vd->vis, mask);
  }
  if (*vis_over < 0) {
    const LrDef *vd = NULL;
    int vunsure = 0;
    int vo = lr_search_one(c, cur, 0, m, -1, p, 0, LR_ENTRY_VIS, &vd, depth, &vunsure, LR_MIXIN_STOPS | extra);
    if (vo == ELAB_UNKNOWN || vunsure) return -1;
    if (vo == ELAB_YES && vd && vd->kind == LR_VIS) {
      if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) return -1;
      *vis_over = vd->vis;
    }
  }
  return -2;
}
typedef struct {
  int *v;
  int n, cap;
} LrMdList;

static int lr_md_list_has(const LrMdList *l, int cls) {
  for (int i = 0; i < l->n; i++)
    if (l->v[i] == cls) return 1;
  return 0;
}

static int lr_md_list_append_dedup(LrMdList *dst, const int *seg, int nseg, int skip_cls, int lim) {
  for (int i = 0; i < nseg; i++) {
    int cls = seg[i];
    if (cls == skip_cls || lr_md_list_has(dst, cls)) continue;
    if (dst->n >= lim) return 0;
    if (dst->n >= dst->cap) {
      int ncap = dst->cap ? dst->cap * 2 : 16;
      dst->v = sp_xrealloc(dst->v, sizeof(int) * (size_t)ncap);
      dst->cap = ncap;
    }
    dst->v[dst->n++] = cls;
  }
  return 1;
}

/* Prepend elements of `seg[0..nseg-1]` not already in `dst` (or `skip_cls`) to
   the front of `dst`, preserving their relative order — matching CRuby's
   `Module#include` (`include_modules_at`). */
static int lr_md_list_prepend_dedup(LrMdList *dst, const int *seg, int nseg, int skip_cls, int lim) {
  int add[128], nadd = 0;
  for (int i = 0; i < nseg; i++) {
    int cls = seg[i];
    if (cls == skip_cls || lr_md_list_has(dst, cls)) continue;
    int dup = 0;
    for (int j = 0; j < nadd; j++) if (add[j] == cls) { dup = 1; break; }
    if (dup) continue;
    if (nadd >= 128 || dst->n + nadd >= lim) return 0;
    add[nadd++] = cls;
  }
  if (nadd == 0) return 1;
  if (dst->n + nadd > dst->cap) {
    int ncap = dst->cap ? dst->cap * 2 : 16;
    while (ncap < dst->n + nadd) ncap *= 2;
    dst->v = sp_xrealloc(dst->v, sizeof(int) * (size_t)ncap);
    dst->cap = ncap;
  }
  if (dst->n > 0) memmove(dst->v + nadd, dst->v, sizeof(int) * (size_t)dst->n);
  memcpy(dst->v, add, sizeof(int) * (size_t)nadd);
  dst->n += nadd;
  return 1;
}

/* Build module `mod`'s linearized ancestor segment (`prepends -> mod -> includes`)
   at load point `p` in exact CRuby deduplication order. Returns 0 if any active
   mixin is conditional, unresolved, post-inclusion, or too deep. */
static int lr_md_collect_mod_chain(Compiler *c, int mod, LoadPoint p, int parent_mix_node,
                                   int skip_cls, LrMdList *out, int depth) {
  if (depth > 32) return 0;
  if (mod < LR_MAIN) {
    if (!lr_builtin_mod_id(mod)) return 0;
    return lr_md_list_prepend_dedup(out, &mod, 1, skip_cls, 128);
  }
  LrClass *k = lr_class(c->lrec, mod);
  LrMdList pre = {0}, inc = {0};
  int ok = 1;
  for (int i = 0; ok && k && i < k->nmix; i++) {
    LrMixin *mx = &k->mix[i];
    if (mx->kind != LR_PREPEND && mx->kind != LR_INCLUDE) continue;
    int mb = lr_mixed_before(c, mx, p, 0, elab_mixin_may(c, mx));
    if (mb == ELAB_NO) continue;
    if (mb != ELAB_YES) { ok = 0; break; }
    if (parent_mix_node >= 0 && elab_order(c, mx->node, parent_mix_node) != PROG_BEFORE) { ok = 0; break; }
    int mc = lr_mixin_class(c, mx);
    if (mc == LR_UNKNOWN_CLASS) { ok = 0; break; }
    LrMdList sub = {0};
    if (!lr_md_collect_mod_chain(c, mc, p, mx->node, skip_cls, &sub, depth + 1)) {
      free(sub.v); ok = 0; break;
    }
    if (mx->kind == LR_PREPEND) {
      if (!lr_md_list_prepend_dedup(&pre, sub.v, sub.n, mod, 128)) ok = 0;
    } else {
      if (!lr_md_list_prepend_dedup(&inc, sub.v, sub.n, mod, 128)) ok = 0;
    }
    free(sub.v);
  }
  if (ok) {
    LrMdList comb = {0};
    ok = lr_md_list_append_dedup(&comb, pre.v, pre.n, skip_cls, 128) &&
         lr_md_list_append_dedup(&comb, &mod, 1, skip_cls, 128) &&
         lr_md_list_append_dedup(&comb, inc.v, inc.n, skip_cls, 128) &&
         lr_md_list_prepend_dedup(out, comb.v, comb.n, skip_cls, 128);
    free(comb.v);
  }
  free(pre.v);
  free(inc.v);
  return ok;
}

/* Check Object's and LR_MAIN's `include` mixins merged in forward execution
   order with CRuby first-insertion module deduplication, so shared transitive
   modules (e.g. `class Object; include X; include A; end; include B` where `B`
   includes `X`) preserve `X`'s position behind `A`. */
static int lr_md_object_includes(Compiler *c, int oc, const char *m, int mask, LoadPoint p, int depth, int *vis_over) {
  (void)depth;
  if (lr_opaque_may_define_before(c, LR_MAIN, m, p) || lr_md_mixins_opaque_before(c, LR_MAIN, m, p)) return -1;
  if (oc >= 0 && (lr_opaque_may_define_before(c, oc, m, p) || lr_md_mixins_opaque_before(c, oc, m, p))) return -1;
  LrClass *ko = oc >= 0 ? lr_class(c->lrec, oc) : NULL;
  LrClass *km = lr_class(c->lrec, LR_MAIN);
  typedef struct { LrMixin *mx; } ObjInc;
  ObjInc incs[128];
  int ninc = 0;
  for (int side = 0; side < 2; side++) {
    LrClass *ks = side == 0 ? ko : km;
    for (int i = 0; ks && i < ks->nmix; i++) {
      LrMixin *mx = &ks->mix[i];
      if (mx->kind != LR_INCLUDE) continue;
      int mb = lr_mixed_before(c, mx, p, 0, elab_mixin_may(c, mx));
      if (mb == ELAB_NO) continue;
      if (mb != ELAB_YES || ninc >= 128) return -1;
      incs[ninc++].mx = mx;
    }
  }
  if (ninc == 0) return -2;
  /* Sort active includes into forward execution order. */
  for (int i = 1; i < ninc; i++) {
    ObjInc cur = incs[i];
    int j = i - 1;
    while (j >= 0) {
      int ord = elab_order(c, incs[j].mx->node, cur.mx->node);
      if (ord == PROG_BEFORE) break;
      if (ord != PROG_AFTER) return -1;
      incs[j + 1] = incs[j];
      j--;
    }
    incs[j + 1] = cur;
  }
  /* Replay includes in forward order with CRuby deduplication (Kernel is
     already in Object's core ancestor tail and is skipped here). */
  int kc = lr_core(c->lrec, CORE_KERNEL);
  LrMdList anc = {0};
  for (int i = 0; i < ninc; i++) {
    int mc = lr_mixin_class(c, incs[i].mx);
    if (mc == LR_UNKNOWN_CLASS ||
        !lr_md_collect_mod_chain(c, mc, p, incs[i].mx->node, kc, &anc, 0)) {
      free(anc.v);
      return -1;
    }
  }
  int res = -2;
  for (int i = 0; i < anc.n; i++) {
    int mc = anc.v[i];
    if (mc < LR_MAIN) {
      if (!lr_builtin_mixin_lacks(lr_builtin_mixin_name(mc), m)) { res = -1; break; }
      continue;
    }
    if (lr_opaque_may_define_before(c, mc, m, p)) { res = -1; break; }
    const LrDef *d = NULL;
    int unsure = 0;
    int o = lr_search_own(c, mc, 0, m, p, 0, 0, &d, &unsure, 0);
    if (o == ELAB_UNKNOWN || unsure) { res = -1; break; }
    if (o == LR_STOP) { res = (!d || lr_may_not_have_run(c, d, p)) ? -1 : 0; break; }
    if (o == ELAB_NO && d && d->kind == LR_REMOVE && lr_may_not_have_run(c, d, p)) { res = -1; break; }
    if (o == ELAB_YES) {
      if (!lr_md_def_sure(c, d, p)) { res = -1; break; }
      if (*vis_over >= 0) { res = lr_md_vis_match(*vis_over, mask); break; }
      const LrDef *vd = NULL;
      int vunsure = 0;
      int vo = lr_search_own(c, mc, 0, m, p, 0, 1, &vd, &vunsure, 0);
      if (vo != ELAB_YES || vunsure || !vd) { res = -1; break; }
      if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) {
        if (vd != d || !lr_md_def_sure(c, vd, p)) { res = -1; break; }
      }
      res = lr_md_vis_match(vd->vis, mask);
      break;
    }
    if (*vis_over < 0) {
      const LrDef *vd = NULL;
      int vunsure = 0;
      int vo = lr_search_own(c, mc, 0, m, p, 0, 1, &vd, &vunsure, 0);
      if (vo == ELAB_UNKNOWN || vunsure) { res = -1; break; }
      if (vo == ELAB_YES && vd && vd->kind == LR_VIS) {
        if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) { res = -1; break; }
        *vis_over = vd->vis;
      }
    }
  }
  free(anc.v);
  return res;
}
/* Combined Object + LR_MAIN step: checks Object's prepends and combined own
   table (oc merged with LR_MAIN via lr_table_twin), then core Object's own
   table (unless removed), then Object's and LR_MAIN's includes merged in
   reverse execution order. */
static int lr_md_object_step(Compiler *c, int oc, const char *m, int mask, LoadPoint p, int depth, int *vis_over) {
  if (lr_opaque_may_define_before(c, LR_MAIN, m, p)) return -1;
  int owner = oc >= 0 ? oc : LR_MAIN;
  int st = lr_md_step(c, owner, m, mask, p, depth, LR_SHADOW, vis_over);
  if (st != -2) return st;
  int removed = 0;
  {
    const LrDef *od = NULL;
    int ounsure = 0;
    int oo = lr_search_own(c, owner, 0, m, p, 0, 0, &od, &ounsure, 0);
    if (oo == ELAB_UNKNOWN || ounsure) return -1;
    if (oo == ELAB_NO && od && od->kind == LR_REMOVE) {
      if (lr_may_not_have_run(c, od, p)) return -1;
      removed = 1;
    }
  }
  if (!removed) {
    if (core_method_undefined("Object", m)) return *vis_over >= 0 ? -1 : 0;
    int bv = core_method_vis("Object", m, 0, NULL);
    if (bv > 0) return *vis_over >= 0 ? lr_md_vis_match(*vis_over, mask) : lr_md_core_match(bv, mask);
  }
  return lr_md_object_includes(c, oc, m, mask, p, depth, vis_over);
}
/* Check whether cls's singleton lookup for predicate `pn` (*_method_defined?)
   is completely untouched before p — returning 0 if any program def, alias,
   undef (LR_STOP), visibility edit, or unknown entry stands in front of
   Module#*_method_defined?. When cls < 0 (unreopened core class/module),
   checks the core class's singleton ancestor chain (`core_name`) and the core
   tail. */
static int lr_sg_pred_untouched(Compiler *c, int cls, const char *core_name, const char *pn, LoadPoint p) {
  int cur = cls;
  const char *sg_core = cls < 0 ? core_name : NULL;
  for (int d = 0; cur >= 0 && d <= lr_chain_bound(c); d++) {
    int unsure = 0;
    int o = lr_search_one(c, cur, 1, pn, -1, p, 0, 0, NULL, d, &unsure, LR_MIXIN_STOPS);
    if (o != ELAB_NO || unsure) return 0;
    unsure = 0;
    o = lr_search_one(c, cur, 1, pn, -1, p, 0, 1, NULL, d, &unsure, LR_MIXIN_STOPS);
    if (o != ELAB_NO || unsure) return 0;
    if (lr_core_reopening(c, cur)) {
      if (!comp_class_is_module(c, &c->classes[cur])) sg_core = c->classes[cur].name;
      break;
    }
    int sup = lr_super(c, cur);
    if (sup == LR_MAIN) {
      if (!comp_class_is_module(c, &c->classes[cur])) {
        const char *bsup = lr_builtin_super(c, cur);
        sg_core = bsup ? bsup : "Object";
      }
      break;
    }
    cur = sup;
  }
  /* Walk singleton classes of reopened core superclasses in `sg_core`'s chain
     (e.g. `class Object; def self.method_defined?; ...; end; end` reached by
     `String.method_defined?(:size)`). */
  if (sg_core && !is_builtin_module_name(sg_core)) {
    const char *anc = core_class_ancestors(sg_core);
    size_t alen = 0;
    for (const char *ap = anc && *anc ? anc : NULL, *nx; ap; ap = nx) {
      nx = core_ancestor_step(ap, &alen);
      if (alen == 0 || alen >= 128) return 0;
      char an[128];
      memcpy(an, ap, alen);
      an[alen] = '\0';
      if (is_builtin_module_name(an)) continue;
      int slot = builtin_core_class_slot(an);
      int aci = slot >= 0 ? comp_core_class(c, slot) : -1;
      if (aci < 0 && slot == CORE_CLASS) aci = comp_core_class(c, CORE_CLASS_REOPEN);
      if (aci < 0) continue;
      int unsure = 0;
      if (lr_search_one(c, aci, 1, pn, -1, p, 0, 0, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
      unsure = 0;
      if (lr_search_one(c, aci, 1, pn, -1, p, 0, 1, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
    }
  }
  int tail[LR_TAIL_N];
  int tcls = cls >= 0 ? cls : LR_UNKNOWN_CLASS;
  for (int i = lr_sg_tail_of(c, tcls, tail), end = lr_sg_tail_end(pn); i < end; i++) {
    int t = tail[i];
    if (t < LR_MAIN || (t == LR_MAIN && lr_sg_tail_end(pn) < 5)) continue;
    int unsure = 0;
    int o = lr_search_one(c, t, 0, pn, -1, p, 0, 0, NULL, 0, &unsure, LR_MIXIN_STOPS);
    if (o != ELAB_NO || unsure) return 0;
    unsure = 0;
    o = lr_search_one(c, t, 0, pn, -1, p, 0, 1, NULL, 0, &unsure, LR_MIXIN_STOPS);
    if (o != ELAB_NO || unsure) return 0;
  }
  return 1;
}
/* Check whether `!` on TrueClass / FalseClass (and their ancestors) is untouched before p. */
static int lr_bang_untouched(Compiler *c, LoadPoint p) {
  static const char *const names[5] = { "TrueClass", "FalseClass", "Object", "Kernel", "BasicObject" };
  for (int i = 0; i < 5; i++) {
    int slot = builtin_core_class_slot(names[i]);
    int ci = slot >= 0 ? comp_core_class(c, slot) : -1;
    if (ci < 0) continue;
    int unsure = 0;
    if (lr_search_one(c, ci, 0, "!", -1, p, 0, 0, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
    unsure = 0;
    if (lr_search_one(c, ci, 0, "!", -1, p, 0, 1, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
  }
  {
    int unsure = 0;
    if (lr_search_one(c, LR_MAIN, 0, "!", -1, p, 0, 0, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
    unsure = 0;
    if (lr_search_one(c, LR_MAIN, 0, "!", -1, p, 0, 1, NULL, 0, &unsure, LR_MIXIN_STOPS) != ELAB_NO || unsure) return 0;
  }
  return 1;
}
/* Step for a reopened core class/module `bname` (or LR_MAIN for Object):
   searches prepends + own program table first (LR_SHADOW), then core own table
   (unless the own program table removed `m`), then included modules.
   Returns -2 to continue up the chain, -1 if uncertain, 0/1 for definite answer. */
static int lr_md_core_step(Compiler *c, int cur, const char *bname, const char *m, int mask,
                           LoadPoint p, int depth, unsigned extra, int *vis_over) {
  int st = lr_md_step(c, cur, m, mask, p, depth, extra | LR_SHADOW, vis_over);
  if (st != -2) return st;
  int removed = 0;
  {
    const LrDef *od = NULL;
    int ounsure = 0;
    int oo = lr_search_own(c, cur, 0, m, p, 0, 0, &od, &ounsure, extra);
    if (oo == ELAB_UNKNOWN || ounsure) return -1;
    if (oo == ELAB_NO && od && od->kind == LR_REMOVE) {
      if (lr_may_not_have_run(c, od, p)) return -1;
      removed = 1;
    }
  }
  if (!removed && bname) {
    if (core_method_undefined(bname, m)) return *vis_over >= 0 ? -1 : 0;
    int bv = core_method_vis(bname, m, 0, NULL);
    if (bv > 0) return *vis_over >= 0 ? lr_md_vis_match(*vis_over, mask) : lr_md_core_match(bv, mask);
  }
  return lr_md_step(c, cur, m, mask, p, depth, extra, vis_over);
}
/* Does the statement at `node` sit in a body that can repeat (loop, iterator
   block, or begin with rescue/retry), matching elab_fold_md_guard? */
int elab_point_repeats(Compiler *c, int node) {
  LoadRecord *r = c && c->lrec ? c->lrec : NULL;
  if (!r) return 0;
  LoadPoint p = elab_point_of(c, node);
  if (p.region < 0 || p.seq < 0 || p.seq >= r->nst) return 0;
  return lr_stmt_repeats(r, c->nt, p);
}
/* The LoadNode in the requiring file that entered file `f` during the walk
   (site_load[f] for a site-placed require, else its root's `load_by`). */
static int elab_walk_file_entry(Compiler *c, LoadRecord *r, int f) {
  if (f <= 0) return -1;
  if (f < r->nsite_load && r->site_load[f] >= 0) return r->site_load[f];
  int root = f < nt_nroots(c->nt) ? nt_root(c->nt, f) : -1;
  return root >= 0 ? (int)nt_int(c->nt, root, "load_by", -1) : -1;
}
/* Climb one step from `a` toward the root of `region`, crossing from an
   entered file's ProgramNode to the LoadNode in the requiring file that
   entered it in the same region. */
static int elab_walk_up(Compiler *c, LoadRecord *r, const int *par, int a, int region) {
  if (a < 0) return -1;
  int p = par[a];
  if (p >= 0) return p;
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, a) != NK_ProgramNode) return -1;
  int nroots = nt_nroots(nt);
  for (int f = 1; f < nroots; f++) {
    if (nt_root(nt, f) != a) continue;
    if (!r->walk->entered[f]) return -1;
    int entry = elab_walk_file_entry(c, r, f);
    int er = entry;
    while (er >= 0 && (er >= r->n || r->at[er] < 0)) er = par[er];
    if (er < 0 || r->st[r->at[er]].region != region) return -1;
    return entry;
  }
  return -1;
}
/* During the registration walk (r->walk != NULL), is `node` definitely an
   unvisited statement strictly after `before_p` (either later in an already-
   entered file's statement list, or inside an unentered non-deferred file
   placed in region 0), rather than a subexpression of an already-visited
   statement or a node in an unentered deferred file (such as a file required
   from a method body)? */
int elab_walk_strictly_after(Compiler *c, int node, LoadPoint before_p) {
  LoadRecord *r = c && c->lrec ? c->lrec : NULL;
  if (!r || !r->walk || node < 0) return 0;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par) return 0;
  for (int cur = node; cur >= 0; cur = par[cur]) {
    if (cur < r->n && r->at[cur] >= 0) {
      int e = r->at[cur];
      if (e >= r->frontier) return 1;
      /* `cur` was already visited before the frontier. `node` is strictly
         after `before_p` only if they share an enclosing StatementsNode under
         `cur` (climbing across file-entry LoadNodes from `before_p.node`)
         where `node`'s statement has a strictly larger index than
         `before_p.node`'s statement (not e.g. in an enclosing `if` predicate
         or a BEGIN block). */
      int b = before_p.node;
      if (b < 0) return 0;
      int shared = 0;
      for (int a = elab_walk_up(c, r, par, b, before_p.region), d = 0; a >= 0 && d < 512;
           a = elab_walk_up(c, r, par, a, before_p.region), d++)
        if (a == cur) { shared = 1; break; }
      if (!shared) return 0;
      for (int a = node, ap = -1; a >= 0; ap = a, a = par[a]) {
        if (nt_kind(nt, a) == NK_StatementsNode && ap >= 0 && nt_kind(nt, ap) != NK_PreExecutionNode) {
          for (int ba = b, bap = -1, d = 0; ba >= 0 && d < 512;
               bap = ba, ba = elab_walk_up(c, r, par, ba, before_p.region), d++) {
            if (ba == a && bap >= 0) {
              int bn = 0;
              const int *bb = nt_arr(nt, a, "body", &bn);
              int ni = -1, bi = -1;
              for (int i = 0; bb && i < bn; i++) {
                if (bb[i] == ap) ni = i;
                if (bb[i] == bap) bi = i;
              }
              return ni > bi && bi >= 0;
            }
            if (ba == cur) break;
          }
        }
        if (a == cur) break;
      }
      return 0;
    }
    if (nt_kind(nt, cur) == NK_ProgramNode) {
      int nroots = nt_nroots(nt);
      for (int f = 0; f < nroots; f++)
        if (nt_root(nt, f) == cur)
          return before_p.region == 0 && !r->walk->entered[f] && !prog_load_deferred(c, f);
      return 0;
    }
  }
  return 0;
}
/* During the registration walk (r->walk != NULL), does `node` live in a file
   that has not been entered yet and whose load is deferred/unplaced (e.g. a
   file required from a method body)? */
int elab_node_in_unentered_deferred_file(Compiler *c, int node) {
  LoadRecord *r = c && c->lrec ? c->lrec : NULL;
  if (!r || !r->walk || node < 0) return 0;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  if (!par) return 0;
  for (int cur = node; cur >= 0; cur = par[cur]) {
    if (nt_kind(nt, cur) == NK_ProgramNode) {
      int nroots = nt_nroots(nt);
      for (int f = 0; f < nroots; f++)
        if (nt_root(nt, f) == cur)
          return !r->walk->entered[f] && prog_load_deferred(c, f);
      return 0;
    }
  }
  return 0;
}
/* Unconditional explicit visibility word (`public :puts`, `private :foo`, etc.)
   recorded on `cls` (or its program superclasses when `!own`) for instance
   method `name` in effect at load point `p` (or program-wide when `p.region < 0`),
   ignoring guarded `def` entries themselves. Returns SP_VIS_* or -1 for none/uncertain. */
int elab_explicit_vis_for_builtin_at(Compiler *c, int cls, const char *name, int own, LoadPoint p) {
  LoadRecord *r = c && c->lrec && c->lrec->recorded ? c->lrec : NULL;
  if (!r || cls < 0 || !name) return -1;
  for (int k = cls, d = 0; k >= 0 && d < 64; k = c->classes[k].parent, d++) {
    const LrHist *h = lr_hist(r, k, 0, name, 0);
    for (int i = h ? h->n - 1 : -1; i >= 0; i--) {
      const LrDef *v = &h->v[i];
      if (v->absent) continue;
      if (v->kind == LR_REMOVE || v->kind == LR_UNDEF) {
        if (v->unplaced || v->body) return -1;
        LoadPoint vp = elab_point_of(c, v->node);
        if (vp.region < 0) return -1;
        if (p.region >= 0 && elab_cmp(vp, p) == PROG_AFTER) continue;
        if (p.region >= 0 && (elab_cmp(vp, p) != PROG_BEFORE || lr_may_not_have_run(c, v, p))) return -1;
        if (p.region < 0 && v->may) return -1;
        if (v->kind == LR_UNDEF) return -1;
        break; /* remove_method clears earlier LR_VIS on this class; continue to parent */
      }
      if (v->kind == LR_DEF) {
        if (!v->unplaced && !v->body && !v->may &&
            !nt_pass_flag(c->nt, v->node, NT_PF_COND_LONE_DISP) &&
            !an_in_md_guard(c->nt, comp_parent_map(c), v->node)) {
          LoadPoint vp = elab_point_of(c, v->node);
          if (vp.region >= 0 && (p.region < 0 || (elab_cmp(vp, p) == PROG_BEFORE && !lr_may_not_have_run(c, v, p))))
            return -1; /* unconditional program def supersedes ancestor LR_VIS */
        }
        continue;
      }
      if (v->kind != LR_VIS) continue;
      if (v->unplaced || v->body || lr_word_gated(c, v)) return -1;
      LoadPoint vp = elab_point_of(c, v->node);
      if (vp.region < 0) return -1;
      if (p.region >= 0) {
        int ord = elab_cmp(vp, p);
        if (ord == PROG_AFTER) continue;
        if (ord != PROG_BEFORE || lr_may_not_have_run(c, v, p)) return -1;
      } else {
        if (v->may) return -1;
      }
      return v->vis;
    }
    if (own) break;
  }
  return -1;
}
/* Does statement n stand where nothing can skip it: in class and module bodies at the program's top level, each past
   its start (a `throw` ahead of it, a condition, a block or a rescue may) */
static int lr_stands_at_top(const NodeTable *nt, const int *par, int n) {
  for (int v = n, p; (p = par[v]) >= 0; v = p) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ProgramNode) return 1;
    if (k == NK_StatementsNode) {
      /* (one in the program's own list ends the program) */
      if (par[p] >= 0 && nt_kind(nt, par[p]) == NK_ProgramNode) return 1;
      int m = 0;
      const int *st = nt_arr(nt, p, "body", &m);
      for (int i = 0; i < m && st[i] != v; i++) if (lr_jumps(nt, st[i])) return 0;
    }
    else if (k != NK_ParenthesesNode && k != NK_ArgumentsNode && k != NK_CallNode && !nt_is_class_or_mod_kind(k)) return 0;
  }
  return 0;
}
/* See analyze_internal.h. */
int elab_body_words_sure(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c && c->lrec && c->lrec->recorded ? c->lrec : NULL;
  const LrHist *h = r && cls >= 0 && name ? lr_hist(r, cls, 0, name, 0) : NULL;
  for (int i = 0; h && i < h->n; i++) {
    const LrDef *v = &h->v[i];
    if (v->absent || (v->kind != LR_VIS && v->kind != LR_UNDEF)) continue;
    if (v->node < 0 || v->node >= r->n || v->may || v->unplaced || v->body ||
        !lr_stands_at_top(c->nt, comp_parent_map(c), v->node)) return 0;
  }
  return 1;
}
/* See analyze_internal.h. */
int elab_vis_words_all_after(Compiler *c, int cls, const char *name, LoadPoint p) {
  LoadRecord *r = c && c->lrec && c->lrec->recorded ? c->lrec : NULL;
  const LrHist *h = r && cls >= 0 && name && p.region >= 0 ? lr_hist(r, cls, 0, name, 0) : NULL;
  int n = 0;
  for (int i = 0; h && i < h->n; i++) {
    const LrDef *v = &h->v[i];
    if (v->absent || v->kind != LR_VIS) continue;
    if (v->unplaced || v->body) return 0;
    LoadPoint vp = elab_point_of(c, v->node);
    if (vp.region < 0 || elab_cmp(vp, p) != PROG_AFTER) return 0;
    n++;
  }
  return n > 0;
}
/* Own-table-only query (`inherit == false`), matching CRuby: excludes included/
   prepended modules and superclasses, while honoring own ZSUPER visibility
   overrides (LR_VIS) and own reopened core methods. */
int elab_own_method_bits_at(Compiler *c, int cls, const char *m, LoadPoint p) {
  if (p.region < 0 || !lr_ready(c, p)) return -1;
  if (lr_opaque_may_define_before(c, cls, m, p)) return -1;
  if (cls == lr_core(c->lrec, CORE_OBJECT) && lr_opaque_may_define_before(c, LR_MAIN, m, p)) return -1;
  const LrDef *d = NULL;
  int unsure = 0;
  int o = lr_search_own(c, cls, 0, m, p, 0, 0, &d, &unsure, 0);
  if (o == ELAB_UNKNOWN || unsure) return -1;
  if (o == LR_STOP) return (!d || lr_may_not_have_run(c, d, p)) ? -1 : 0;
  if (o == ELAB_YES) {
    if (!lr_md_def_sure(c, d, p)) return -1;
    const LrDef *vd = NULL;
    int vunsure = 0;
    int vo = lr_search_own(c, cls, 0, m, p, 0, LR_ENTRY_VIS, &vd, &vunsure, 0);
    if (vo != ELAB_YES || vunsure || !vd) return -1;
    if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) {
      if (vd != d || !lr_md_def_sure(c, vd, p)) return -1;
    }
    return core_bit_of_vis(vd->vis);
  }
  const LrDef *vd = NULL;
  int vunsure = 0;
  int vo = lr_search_own(c, cls, 0, m, p, 0, LR_ENTRY_VIS, &vd, &vunsure, 0);
  if (vo == ELAB_UNKNOWN || vunsure) return -1;
  /* A redundant word is proof of absence even on a record class. */
  if (vo == ELAB_NO && vd && vd->inherited == ELAB_YES) return 0;
  if (vo == ELAB_YES && vd && vd->kind == LR_VIS) {
    if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) return -1;
    return core_bit_of_vis(vd->vis);
  }
  /* A word after a removal may already have installed another entry. */
  if (d && d->kind == LR_REMOVE) return lr_may_not_have_run(c, d, p) ? -1 : 0;
  /* Only the builder installs members here. In C < Struct.new(:foo),
     the anonymous parent owns foo until C changes its visibility. */
  if (cls >= 0 && (c->classes[cls].is_native_class || c->classes[cls].nsub_root > 0 || lr_record_class(c, cls))) return -1;
  if (cls >= 0 && (lr_core_reopening(c, cls) || cls == comp_core_class(c, CORE_CLASS_REOPEN))) {
    const char *bn = cls == comp_core_class(c, CORE_CLASS_REOPEN) ? "Class" : c->classes[cls].name;
    if (!core_class_ancestors(bn)) return -1;
    if (core_method_undefined(bn, m)) return 0;
    return core_method_vis(bn, m, 0, NULL);
  }
  return 0;
}
static int lr_md_own_query(Compiler *c, int cls, const char *m, int mask, LoadPoint p) {
  int bits = elab_own_method_bits_at(c, cls, m, p);
  return bits < 0 ? -1 : (bits & mask) != 0;
}
/* Walk core class/module `bname`'s CRuby ancestor list in order, consulting any
   program reopenings (Object + LR_MAIN, Kernel, Enumerable, Comparable, etc.)
   before each ancestor's core table. When `skip_first`, skips `bname` itself
   (already checked by the caller). */
static int lr_md_core_ancestors(Compiler *c, const char *bname, const char *m, int mask,
                                LoadPoint p, int skip_first, int *vis_over) {
  const char *anc = core_class_ancestors(bname);
  if (!anc) return -1;
  size_t alen = 0;
  for (const char *ap = *anc ? anc : NULL, *nx; ap; ap = nx) {
    nx = core_ancestor_step(ap, &alen);
    if (skip_first) { skip_first = 0; continue; }
    if (alen == 0 || alen >= 128) return -1;
    char cur[128];
    memcpy(cur, ap, alen);
    cur[alen] = '\0';
    int slot = builtin_core_class_slot(cur);
    int aci = slot >= 0 ? comp_core_class(c, slot) : -1;
    if (aci < 0 && slot == CORE_CLASS) aci = comp_core_class(c, CORE_CLASS_REOPEN);
    if (slot == CORE_OBJECT) {
      int st = lr_md_object_step(c, aci, m, mask, p, 0, vis_over);
      if (st != -2) return st;
      continue;
    }
    if (aci >= 0) {
      int st = lr_md_core_step(c, aci, cur, m, mask, p, 0, 0, vis_over);
      if (st != -2) return st;
      continue;
    }
    if (core_method_undefined(cur, m)) return *vis_over >= 0 ? -1 : 0;
    int bv = core_method_vis(cur, m, 0, NULL);
    if (bv > 0) return *vis_over >= 0 ? lr_md_vis_match(*vis_over, mask) : lr_md_core_match(bv, mask);
  }
  return 0;
}
/* Query for an unreopened core class/module constant (e.g. `String.method_defined?`),
   consulting any program reopenings of its core ancestors (Object, Kernel, etc.)
   before p when inherit is true, and LR_MAIN when querying Object with inherit=false. */
static int lr_md_query_core(Compiler *c, const char *bname, const char *m, int mask, int inherit, LoadPoint p) {
  if (!core_class_ancestors(bname)) return -1;
  if (!inherit) {
    if (sp_streq(bname, "Class")) {
      int rc = comp_core_class(c, CORE_CLASS_REOPEN);
      if (rc >= 0) return lr_md_own_query(c, rc, m, mask, p);
    }
    if (sp_streq(bname, "Object")) {
      if (lr_opaque_may_define_before(c, LR_MAIN, m, p)) return -1;
      const LrDef *d = NULL;
      int unsure = 0;
      int o = lr_search_own(c, LR_MAIN, 0, m, p, 0, 0, &d, &unsure, 0);
      if (o == ELAB_UNKNOWN || unsure) return -1;
      if (o == LR_STOP) return (!d || lr_may_not_have_run(c, d, p)) ? -1 : 0;
      if (o == ELAB_NO && d && d->kind == LR_REMOVE)
        return lr_may_not_have_run(c, d, p) ? -1 : 0;
      if (o == ELAB_YES) {
        if (!lr_md_def_sure(c, d, p)) return -1;
        const LrDef *vd = NULL;
        int vunsure = 0;
        int vo = lr_search_own(c, LR_MAIN, 0, m, p, 0, 1, &vd, &vunsure, 0);
        if (vo != ELAB_YES || vunsure || !vd) return -1;
        if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) {
          if (vd != d || !lr_md_def_sure(c, vd, p)) return -1;
        }
        return lr_md_vis_match(vd->vis, mask);
      }
      const LrDef *vd = NULL;
      int vunsure = 0;
      int vo = lr_search_own(c, LR_MAIN, 0, m, p, 0, 1, &vd, &vunsure, 0);
      if (vo == ELAB_UNKNOWN || vunsure) return -1;
      if (vo == ELAB_YES && vd && vd->kind == LR_VIS) {
        if (lr_word_gated(c, vd) || lr_may_not_have_run(c, vd, p)) return -1;
        return lr_md_vis_match(vd->vis, mask);
      }
    }
    if (core_method_undefined(bname, m)) return 0;
    return lr_md_core_match(core_method_vis(bname, m, 0, NULL), mask);
  }
  int vis_over = -1;
  return lr_md_core_ancestors(c, bname, m, mask, p, 0, &vis_over);
}
/* Resolve a constant receiver ref of a deferred guard statement `at` at load
   point `p` (where `at` is placed in the record, while `ref` is an unwalked
   child inside `at`'s predicate). */
static int lr_md_const_class(Compiler *c, int at, int ref, LoadPoint p, int *core, int depth) {
  const NodeTable *nt = c->nt;
  if (core) *core = -1;
  if (depth > 16 || ref < 0) return LR_UNKNOWN_CLASS;
  NodeKind k = nt_kind(nt, ref);
  if (!nt_is_const_ref_kind(k)) return LR_UNKNOWN_CLASS;
  const char *nm = lr_written_name(nt, ref);
  if (!nm) return LR_UNKNOWN_CLASS;
  const LrDef *d = NULL;
  int o, pc = LR_MAIN;
  if (k == NK_ConstantReadNode && !lr_root_read(nt, ref)) {
    o = lr_const_at(c, at, nm, p, &d, LR_KEY_CONST);
  } else {
    int par = k == NK_ConstantPathNode ? nt_ref(nt, ref, "parent") : -1;
    if (par >= 0) {
      pc = lr_md_const_class(c, at, par, p, NULL, depth + 1);
      if (pc < LR_MAIN) return LR_UNKNOWN_CLASS;
    }
    o = lr_const_in(c, pc, nm, p, 0, pc == LR_MAIN, &d, 0, LR_KEY_CONST);
  }
  if (o == ELAB_YES) {
    if (!d || lr_may_not_have_run(c, d, p)) return LR_UNKNOWN_CLASS;
    return lr_class_of(c, d, core);
  }
  if (o == ELAB_NO && pc == LR_MAIN &&
      (is_builtin_class_name(nm) || is_builtin_module_const_name(nm) || is_builtin_exception_name(nm))) {
    int slot = builtin_core_class_slot(nm);
    if (core) *core = slot;
    int ci = slot >= 0 ? comp_core_class(c, slot) : -1;
    if (ci < 0 && slot == CORE_CLASS) ci = comp_core_class(c, CORE_CLASS_REOPEN);
    if (ci >= 0) return ci;
    if (lr_reopened(c->lrec, nm)) return LR_LATER;
  }
  return LR_UNKNOWN_CLASS;
}
int elab_method_query_at(Compiler *c, int cls, const char *m, int mask, int inherit, LoadPoint p) {
  if (p.region < 0 || !lr_ready(c, p)) return -1;
  if (!inherit) return lr_md_own_query(c, cls, m, mask, p);
  LoadRecord *r = c->lrec;
  int oc = lr_core(r, CORE_OBJECT), kc = lr_core(r, CORE_KERNEL), bc = lr_core(r, CORE_BASIC_OBJECT);
  int cur = cls, obj_seen = 0, vis_over = -1;
  for (int depth = 0;; depth++) {
    if (depth > lr_chain_bound(c) || cur < LR_MAIN) return -1;
    if (cur == oc) obj_seen = 1;
    if (cur == LR_MAIN || cur == oc) {
      int st = lr_md_object_step(c, oc, m, mask, p, depth, &vis_over);
      if (st != -2) return st;
      return lr_md_core_ancestors(c, "Object", m, mask, p, 1, &vis_over);
    }
    if (cur == bc) {
      int st = lr_md_core_step(c, bc, "BasicObject", m, mask, p, depth, 0, &vis_over);
      return st != -2 ? st : 0;
    }
    if (comp_class_is_module(c, &c->classes[cur])) {
      if (lr_core_reopening(c, cur) || cur == comp_core_class(c, CORE_CLASS_REOPEN)) {
        const char *bn = cur == comp_core_class(c, CORE_CLASS_REOPEN) ? "Class" : c->classes[cur].name;
        if (!core_class_ancestors(bn)) return -1;
        int st = lr_md_core_step(c, cur, bn, m, mask, p, depth, 0, &vis_over);
        if (st != -2) return st;
        return lr_md_core_ancestors(c, bn, m, mask, p, 1, &vis_over);
      }
      int st = lr_md_step(c, cur, m, mask, p, depth, 0, &vis_over);
      return st != -2 ? st : 0;
    }
    if (c->classes[cur].is_native_class || c->classes[cur].nsub_root > 0) {
      int st = lr_md_step(c, cur, m, mask, p, depth, 0, &vis_over);
      if (st != -2) return st;
      return -1;
    }
    /* Struct/Data classes synthesize member accessors after the scope walk */
    const char *rroot = lr_record_root(c, cur);
    if (rroot) {
      int st = lr_md_step(c, cur, m, mask, p, depth, 0, &vis_over);
      if (st != -2) return st;
      const char *own = NULL;
      int bv = core_method_vis(rroot, m, 1, &own);
      if (bv > 0 && own && !sp_streq(own, "Object") && !sp_streq(own, "Kernel") && !sp_streq(own, "BasicObject"))
        return vis_over >= 0 ? lr_md_vis_match(vis_over, mask) : lr_md_core_match(bv, mask);
      return -1;
    }
    if (lr_core_reopening(c, cur) && cur != kc) {
      const char *bn = c->classes[cur].name;
      if (!core_class_ancestors(bn)) return -1;
      int st = lr_md_core_step(c, cur, bn, m, mask, p, depth, 0, &vis_over);
      if (st != -2) return st;
      return lr_md_core_ancestors(c, bn, m, mask, p, 1, &vis_over);
    }
    int st = lr_md_step(c, cur, m, mask, p, depth, 0, &vis_over);
    if (st != -2) return st;
    LrClass *k = lr_class(r, cur);
    if (k && k->has_sup) {
      int sup = lr_later(c, &k->sup, k->sup_ref);
      if (sup >= LR_MAIN) { cur = sup; continue; }
      const char *bsup = lr_builtin_super(c, cur);
      if (!bsup || !core_class_ancestors(bsup)) return -1;
      return lr_md_core_ancestors(c, bsup, m, mask, p, 0, &vis_over);
    }
    cur = oc >= 0 && !obj_seen ? oc : LR_MAIN;
  }
}
/* A guard the walk decided, what it keeps taken out, leaves the program:
   each def and alias in what is left (an alias_method is a call) is marked
   as one that never runs (lr_dropped), and the subtree blanked */
static void elab_drop_branch(NodeTable *nt, int id) {
  int n = 0, *ids = nt_subtree_ids(nt, &id, 1, &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    if (k == NK_DefNode || k == NK_AliasMethodNode || k == NK_CallNode) nt_node_set_int(nt, ids[i], "guard_dropped", 1);
  }
  free(ids);
  nt_subtree_blank(nt, id);
}
int elab_fold_md_guard(Compiler *c, int id, int list, int j, int cls) {
  NodeTable *nt = (NodeTable *)c->nt;
  LoadRecord *r = c->lrec;
  int frame = -1, bn = 0;
  if (!r || !r->walk || cls >= c->nclasses || list < 0 || j < 0) return -1;
  if (elab_stmt_list(c, id, &frame) != list) return -1;
  if (cls >= 0 ? (frame < 0 || !class_def_opens_frame(nt, frame)) : (frame >= 0)) return -1;
  const int *bb = nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &bn) : NULL;
  if (!bb || j >= bn || bb[j] != id) return -1;
  int rk = id >= 0 && id < r->n ? r->at[id] : -1;
  if (rk < r->frontier || rk >= r->nst || r->st[rk].node != id) return -1;
  MdGuardInfo md;
  if (!parse_md_guard(nt, id, &md)) return -1;
  if (cls < 0 && (md.recv < 0 || nt_kind(nt, md.recv) == NK_SelfNode)) return -1;
  LoadPoint p = elab_point_of(c, id);
  if (p.region < 0 || !lr_ready(c, p) || lr_repeat_holds(r, nt, p, -1)) return -1;
  if (cls >= 0 && elab_self_at(c, id) != cls) return -1;
  int tcls = cls, tcore = -1;
  if (md.recv >= 0 && nt_kind(nt, md.recv) != NK_SelfNode) {
    tcls = lr_md_const_class(c, id, md.recv, p, &tcore, 0);
    if (tcls < 0 && tcore < 0) return -1;
  }
  const BuiltinClass *tbc = tcls < 0 && tcore >= 0 ? builtin_class_at(tcore) : NULL;
  if (!lr_sg_pred_untouched(c, tcls >= 0 ? tcls : -1, tbc ? tbc->name : NULL, md.pred, p)) return -1;
  if (md.has_bang && (!lr_bang_untouched(c, p) ||
                      md_has_pending_body_mutator(c, "!", NULL, p, NULL)))
    return -1;
  /* (its Ruby name, `Support::Table`, whose leaf the headers spell: not
     the C stem a namespaced class has, `Table_qcp4`) */
  const char *tname = tcls >= 0 ? class_ruby_name(c, tcls)
                    : tbc ? tbc->name : NULL;
  if (md_has_pending_body_mutator(c, md.method, md.pred, p, tname)) return -1;
  int ans = -1;
  if (tcls >= 0) {
    if (c->classes[tcls].core_slot >= 0 && c->classes[tcls].enclosing_class < 0 &&
        tcls != comp_core_class(c, CORE_CLASS_REOPEN) &&
        !core_class_ancestors(c->classes[tcls].name))
      return -1;
    ans = elab_method_query_at(c, tcls, md.method, md.mask, md.inherit, p);
  } else {
    const BuiltinClass *bc = tcore >= 0 ? builtin_class_at(tcore) : NULL;
    if (!bc || !core_class_ancestors(bc->name)) return -1;
    ans = lr_md_query_core(c, bc->name, md.method, md.mask, md.inherit, p);
  }
  if (ans < 0) return -1;
  int take_then = md.negated ? (ans == 0) : (ans != 0);
  if (!take_then && md.else_clause >= 0 && nt_kind(nt, md.else_clause) == NK_IfNode) {
    /* Splice elsif IfNode directly into list[j] so walk_scope_in folds it next. */
    int elsif = md.else_clause;
    if (!nt_int(nt, elsif, "defer_md_guard", 0))
      nt_node_set_int(nt, elsif, "md_guard_elsif", 1);
    int *out = sp_xmalloc(sizeof(int) * (size_t)bn);
    memcpy(out, bb, sizeof(int) * (size_t)bn);
    out[j] = elsif;
    nt_node_set_arr(nt, list, "body", out, bn);
    free(out);
    nt_node_set_ref(nt, id, "subsequent", -1);
    elab_walk_replace(c, id, elsif);
    elab_drop_branch(nt, id);
    return elsif;
  }
  int take = take_then ? md.then_body
           : (md.else_clause >= 0 ? nt_ref(nt, md.else_clause, "statements") : -1);
  int sn = 0;
  const int *ss = take >= 0 ? nt_arr(nt, take, "body", &sn) : NULL;
  if (!ss || sn == 0) {
    int niln = nt_new_node(nt, "NilNode");
    nt_node_set_int(nt, niln, "node_line", nt_int(nt, id, "node_line", 0));
    nt_node_set_int(nt, niln, "node_file", nt_int(nt, id, "node_file", 0));
    comp_grow_node_arrays(c);
    bb = nt_arr(nt, list, "body", &bn);
    int *out = sp_xmalloc(sizeof(int) * (size_t)bn);
    memcpy(out, bb, sizeof(int) * (size_t)bn);
    out[j] = niln;
    nt_node_set_arr(nt, list, "body", out, bn);
    free(out);
    elab_walk_replace(c, id, niln);
    elab_drop_branch(nt, id);
    return niln;
  }
  int first = ss[0];
  int *out = sp_xmalloc(sizeof(int) * (size_t)(bn - 1 + sn));
  if (j > 0) memcpy(out, bb, sizeof(int) * (size_t)j);
  memcpy(out + j, ss, sizeof(int) * (size_t)sn);
  if (j + 1 < bn) memcpy(out + j + sn, bb + j + 1, sizeof(int) * (size_t)(bn - j - 1));
  nt_node_set_arr(nt, list, "body", out, bn - 1 + sn);
  free(out);
  if (take_then) nt_node_set_ref(nt, id, "statements", -1);
  else nt_node_set_ref(nt, md.else_clause, "statements", -1);
  nt_node_set_arr(nt, take, "body", NULL, 0);
  elab_walk_replace(c, id, first);
  elab_drop_branch(nt, id);
  return first;
}
static void lr_sup_out(LrSup *s, int **reach, int *nreach, int *reader, int *opaque) {
  *reach = s->reach; *nreach = s->nreach; *reader = s->reader; *opaque = s->opaque;
}
int elab_module_super_owners(Compiler *c, int holder, const char *name, int **reach, int *nreach, int *reader, int *opaque) {
  LoadRecord *r = c->lrec;
  int mod = elab_header_class(c, holder, NULL, NULL), bits = 0;
  *reach = NULL; *nreach = 0; *reader = 0; *opaque = 0;
  if (!r || !r->recorded || mod < LR_MAIN) return 1 << MX_UNKNOWN;
  lr_mixed_by(c);
  LrSup s = { c, mod, name, 0, MX_NONE, 0, 0, 0, NULL, 0, 0 };
  LrClass *mk = lr_class(r, mod);
  if (r->mby_unknown || (mk && mk->unheld)) bits |= 1 << MX_UNKNOWN;   /* (a mixin of a module the record cannot name, or onto an object, may be this one) */
  /* the positions: the class sides that mix mod in, directly or through a module that holds it (a subclass's chain
     passes the same segment, so it answers as its superclass does) */
  int n = (c->nclasses > r->ncls ? c->nclasses : r->ncls) + 2;   /* (classes registered after the walk are positions the record does not hold) */
  unsigned char *holds = sp_xcalloc((size_t)n, 1), *pos = sp_xcalloc((size_t)(2 * n), 1);
  int *work = sp_xmalloc(sizeof(int) * (size_t)n), nw = 0;
  holds[mod + 1] = 1; work[nw++] = mod;
  while (nw > 0) {
    int h = work[--nw];
    for (int i = h + 2 <= r->ncls + 1 ? r->mby_at[h + 1] : 0, e = h + 2 <= r->ncls + 1 ? r->mby_at[h + 2] : 0; i < e; i++) {
      int p = r->mby[i], k = p / 2 - 1, sg = p & 1;
      pos[p] = 1;
      if (!sg && k >= LR_MAIN && comp_class_is_module(c, &c->classes[k]) && !holds[k + 1]) { holds[k + 1] = 1; work[nw++] = k; }
    }
  }
  for (int k = LR_MAIN; k < c->nclasses; k++)
    for (int sg = 0; sg < 2; sg++) {
      if (!pos[(k + 1) * 2 + sg] || (!sg && k >= LR_MAIN && comp_class_is_module(c, &c->classes[k]))) continue;
      s.seen = 0; s.ans = MX_NONE; s.depth = 0;
      int got = lr_sup_chain(&s, k, sg);
      bits |= 1 << (s.seen ? (got ? s.ans : MX_NONE) : MX_UNKNOWN);   /* (a position whose chain the walk lost mod in is not read) */
    }
  free(holds); free(pos); free(work);
  lr_sup_out(&s, reach, nreach, reader, opaque);
  return bits;
}
/* The same for the `super` of a def in class cls, or (own) a call of the name on an instance of it: the chain from cls
   on, after cls's own def unless own. One answer: the bits hold a single owner. */
int elab_class_super_owner(Compiler *c, int cls, int own, const char *name, int **reach, int *nreach, int *reader, int *opaque) {
  LoadRecord *r = c->lrec;
  *reach = NULL; *nreach = 0; *reader = 0; *opaque = 0;
  if (!r || !r->recorded || cls < LR_MAIN) return 1 << MX_UNKNOWN;
  LrSup s = { c, own ? LR_UNKNOWN_CLASS : cls, name, own, MX_NONE, 0, 0, 0, NULL, 0, 0 };
  int got = lr_sup_chain(&s, cls, 0);
  lr_sup_out(&s, reach, nreach, reader, opaque);
  return 1 << (got ? s.ans : MX_NONE);
}
