/* analyze_desugar_caches.h -- per-Compiler desugar cache definitions shared
 * across analyze_desugar*.c translation units. */
#ifndef SPINEL_ANALYZE_DESUGAR_CACHES_H
#define SPINEL_ANALYZE_DESUGAR_CACHES_H

#include "analyze_internal.h"
#include "sp_strtab.h"

/* ---- per-Compiler desugar caches (owned by Compiler.an_desugar) ---- */

typedef struct {
  const NodeTable *nt;
  int count;
  unsigned version;
  unsigned long edits;
} AdNtStamp;
/* The names a method of the program may take (name_makers_read): a def's, those an alias, define_method or a Struct /
   Data member makes, and those an attr_* makes, writers with their `=`; mm: a method_missing def; any, any_attr: a
   maker other than an attr_*, or an attr_*, given a name only the run time knows */
typedef struct { ANameHash defs, made, attrs; int mm, any, any_attr; } NameMakers;

static inline int ad_nt_fresh(const AdNtStamp *s, const NodeTable *nt) {
  return s->nt == nt && s->count == nt->count && s->version == nt->version && s->edits == nt->edits;
}
static inline void ad_nt_set(AdNtStamp *s, const NodeTable *nt) {
  s->nt = nt; s->count = nt->count; s->version = nt->version; s->edits = nt->edits;
}

typedef struct { char **s; int n, cap; } AdNameList;

static inline void ad_namelist_clear(AdNameList *l) {
  for (int i = 0; i < l->n; i++) free(l->s[i]);
  free(l->s);
  l->s = NULL; l->n = l->cap = 0;
}
static inline int ad_namelist_has(const AdNameList *l, const char *v) {
  if (!v) return 0;
  for (int i = 0; i < l->n; i++) if (sp_streq(l->s[i], v)) return 1;
  return 0;
}
static inline void ad_namelist_push(AdNameList *l, const char *v) {
  if (!v) return;
  SP_VEC_ENSURE(l->s, l->cap, l->n + 1, 16);
  l->s[l->n++] = sp_xstrdup(v);
}
static inline void ad_namelist_add(AdNameList *l, const char *v) {
  if (!v || ad_namelist_has(l, v)) return;
  ad_namelist_push(l, v);
}

static inline void ad_anh_free_owned(ANameHash *h) {
  for (int i = 0; i < h->n; i++) free((char *)h->key[i]);
  anh_free(h);
  memset(h, 0, sizeof *h);
}

typedef struct { const char *cls; int pub; int scope, lowered, call, recv, top; char *name; ANameHash names; int *sites, nsites, csites; } DtbHelper;
typedef struct { const char *name; int node, off, len; } FwdWrite;
typedef struct { int id; const LowerRow *r; unsigned char stepped; } EnumWalkCand;
typedef struct { signed char asked, ok; int ns, *sup; } MmSupers;
typedef struct { int *n; int len, cap, scanned; } MmSends;
typedef struct { int id; const char *name; unsigned char always; } NilSplitCand;   /* always: 2 for a NilClass method of the program's */

typedef struct AnDesugarCaches {
  /* cg_builtin_name_written */
  struct { const NodeTable *nt; int n0; char **memo; unsigned char *read; int n; } cg_bi;
  /* cvb_redo / cvb_tryc / cvb */
  struct { const NodeTable *nt; int *v, n, cap; } cvb_redo;
  struct { int *cls, n, cap, made, first[3]; } cvb_tryc;
  struct {
    const NodeTable *nt;
    int frame;
    unsigned long stamp[ELAB_REF_MEMO_N + 12];
    int bval[CORE_N], nb;
    int *calls, ncalls, ccalls;
    int *cvr_calls, ncvr, ccvr;
    int *defv, ndef, cdef;
  } cvb;
  /* ostruct_member_written */
  struct { const NodeTable *nt; int n; unsigned bits; } ostruct_w;
  /* dsend_name_mutated */
  struct { ANameHash names; const NodeTable *nt; int count; ANameHash *aliases; int cap; } dsm;
  /* dsend_module_extends_modules */
  struct { const NodeTable *nt; int count, n; unsigned ver; unsigned char *held, *off; } dsx;
  /* dtb helpers & top-level send routing */
  struct { DtbHelper *v; int n, cap; } dtb;
  struct { int on, nscopes, nclasses; ANameHash names; } dtop;
  struct { int on, *n, cap; ANameHash keys; } dtopk;
  /* program_may_define_print */
  struct { AdNtStamp stamp; int ans; } ppd_print;
  /* desugar_value_callable_forwards (fwm / fwi / fwa) */
  struct { ANameHash seen; char **key; int *val; int n, ck, cv, on; } fwm;
  struct {
    AdNtStamp stamp;
    FwdWrite *w; int nw, cw;
    int *pool; int np, cp;
    int *head, *next, nb;
    unsigned char *reached;
    unsigned char mark;
  } fwi;
  struct { const NodeTable *nt; unsigned char *ans; int n; } fwa;
  /* program_defines_method_named */
  struct { SpStrIntMap names; int n; unsigned idx, edit; } prog_def_m;
  /* Errno namespace walk */
  struct { const NodeTable *nt; int count, n; const char *names[192]; AdNameList owners, bodies; } ew_walk;
  /* Enumerable reopening & site specialization */
  struct { AdNameList names, builtin; int late; } enum_reopen;   /* builtin: of a name Enumerable has (a generic copy) */
  AdNameList enum_alias_bare;
  AdNameList cls_side;   /* desugar_cls_side_helpers */
  int *site_seq;
  int site_seq_n;
  struct { NodeTable *nt; int *g, *b, n, nbdef, nbuiltin; } enum_keep;
  /* sew_param_named */
  struct { const NodeTable *nt; ANameHash params; unsigned ver; int n0; } sew;
  /* desugar_enum_walk_calls */
  struct { AdNtStamp stamp; int n, cap; EnumWalkCand *items; } ew;
  /* value_block_name_free */
  struct { AdNtStamp stamp; int settled, held; NameMakers by; } vbn;
  /* desugar_builtin_enum_calls_held */
  struct { AdNtStamp stamp; int nenum; int *calls, ncalls, ccalls; unsigned char *in_default, *chained; } bec;
  struct { const NodeTable *nt; int *ids, n, cap, upto; } bec_direct;
  /* desugar_builtin_scalar_calls */
  struct { AdNtStamp stamp; int *calls, ncalls, ccalls; } bsc;
  /* bx_instantiate_call_sites */
  struct { char *name[256]; int n[256]; int len; } bx_seq;
  /* bs_def_may_run_block */
  struct { AdNtStamp stamp; ANameHash yes, no; } bs_def_runs;
  /* method_missing super memos, send gather, copy map */
  struct { signed char *memo; int held, n; unsigned long edits; unsigned version; } mm_super;
  struct { MmSupers *memo; int n; unsigned long edits; unsigned version; } mm_supers;
  MmSends mm_sends;
  struct { unsigned char *v; int n; } mm_relowered;
  struct { int *of, cap, hi, mark; } mm_copy;
  /* desugar_nilable_object_nil_methods */
  struct { AdNtStamp stamp; int nclasses, n, cap, head_cap; unsigned long ty_edits; int *head, *node, *next; } ns_new;
  struct { AdNtStamp stamp; int n, cap; NilSplitCand *items; } ns;
  /* desugar_builtin_reopen_self_calls_at */
  struct { AdNtStamp stamp; char cn[128]; char *defs[512]; int nd; } rbself;
} AnDesugarCaches;

AnDesugarCaches *ad_caches(Compiler *c);

#endif
