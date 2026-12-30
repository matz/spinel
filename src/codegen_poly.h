/* codegen_poly.h -- the poly dispatch's helpers, shared by the files that
   build and emit it: codegen_call.c, codegen_call_poly.c (the dispatch's
   arms), codegen_poly_plan.c (its plan) and call_plan.c (the resolver).
   Include after codegen_internal.h, whose types they use. */
#ifndef SPINEL_CODEGEN_POLY_H
#define SPINEL_CODEGEN_POLY_H

#include "codegen_internal.h"
#include "call_plan.h"

int  poly_arm_refuses_none(Compiler *c, int mi, char *exp, size_t n);
void emit_poly_arity_raise(Buf *b, const char *msg);
void emit_unbox_poly_ret(Compiler *c, TyKind slot, const char *expr, Buf *b);
void emit_cmethod_block_arg(Compiler *c, int id, Scope *cm, int blk_tmp, Buf *b);
struct PolyPlan_s;
void emit_poly_user_arms0(Compiler *c, int id, const char *name, int argc, TyKind ret, int tv, int tr,
                          int blk_tmp0, const struct PolyPlan_s *p, Buf *b);
void emit_poly_enum_includer_arms0(Compiler *c, int id, const char *name, TyKind ret, int tv, int tr,
                                   int blk_tmp0, const struct PolyPlan_s *p, Buf *b);
/* The keywords of a call on a poly receiver, as its arms read them. */
typedef struct {
  int kwh, kwn, kwall;
  const int *kwels, *kwtmp;
  const TyKind *kwty;
  int kwall_any;   /* kwall is a PolyPolyHash: a `**` may carry a key that is no Symbol */
  /* per keyword, the temp holding the handle its String variable had when
     the value ran, or 0 (emit_poly_kw_handle) */
  const int *kwhtmp;
} PolyKw;
/* The call's arguments as a poly-dispatch arm reads them: each positional
   evaluated once into a temp ahead of the switch (a splat's temp the array
   it spreads, argv tells which), and the keywords split off (PolyKw). */
typedef struct {
  const int *argv;
  int pos_argc;
  const int *atmp;
  const TyKind *atmp_ty;
  const unsigned char *atmp_h;
  const PolyKw *kw;
  /* per positional, the temp holding the handle its String variable had
     when the argument ran, or 0 (emit_poly_shared_arg) */
  const int *htmp;
} PolyArgs;
void poly_arm_layout(Compiler *c, Scope *ms, const PolyArgs *A, ArgLayout *L);
/* Whether a user-class or class-value arm can take the call's evaluated
   argument temps: fit directly or by conversion, unfit for a declared
   (--rbs) parameter (arm raises TypeError), or dropped (unseeded mismatch). */
typedef enum { PAF_FIT = 0, PAF_UNFIT_DECL, PAF_DROP } PolyArgFit;
PolyArgFit cplan_arm_args_fit(Compiler *c, Scope *ks, const ArgLayout *L, int pos_argc,
                              const TyKind *atmp_ty, const PolyKw *kw);
/* a poly dispatch with arguments, as its user-class arms read it */
typedef struct {
  int argc, pos_argc, kwh, kwall, kwall_any, kw_pos, has_splat_arg, splat_a, stk;
  int is_setter_val, blk_tmp2, tv, tr;
  TyKind ret;
  const int *argv, *atmp, *htmp;
  const TyKind *atmp_ty;
  const unsigned char *atmp_h;
  const PolyKw *kw;
  const struct PolyPlan_s *plan;   /* the dispatch's plan (cplan_poly_arms) */
  const unsigned char *skip_cls;   /* classes (by id, 1 = skip) handled by another switch arm */
} PolyUserArgs;
void emit_poly_user_arms_n(Compiler *c, int id, const char *name, const PolyUserArgs *U, Buf *b);
int poly_arm_default_allocates(Compiler *c, Scope *m, int a);
TyKind emit_poly_arm_binding_type(Compiler *c, LocalVar *param, Buf *pre);
void emit_poly_arm_args(Compiler *c, Scope *m, Scope *ms, const ArgLayout *L, const PolyArgs *A, const char *selfd, const char *lead, Buf *pre, Buf *cb);
int poly_native_arm_call(Compiler *c, int k, const char *name, int n, const int *argv, const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, int tv, Buf *cb, TyKind *mret, int *mret_h);
int emit_poly_native_arm_stmt(Compiler *c, const char *call, TyKind mret, int mret_h, TyKind ret, int so, int tr, int is_setter_val, Buf *b);
int emit_poly_native_splat_arm(Compiler *c, int k, int nk, const char *name, int tv, int ta, int tr, TyKind ret, int so,
                               int voidret, const char *kws, Buf *b);
int  poly_arm_count(Compiler *c, Scope *m, int kwh, int pos_argc, int splat, char *exp, size_t n);
int  poly_kw_splat_ok(Compiler *c, int el);
int  poly_kw_any_key(Compiler *c, int kwh);
int  obj_class_unrelated(Compiler *c, int a, int b);
int  native_pattern_pair(Compiler *c, int nm, const NativeMethod **re, const NativeMethod **str);
int  native_pattern_boxes(Compiler *c, int node, TyKind t);
int  poly_native_arm_fits(Compiler *c, int k, const char *name, int n, const int *argv,
                          const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind *mret, int *mret_h);
/* The temp a String dispatch whose answer a pickup takes keeps a user arm's
   publication in, set while its user arms are written (0: none) */
int  poly_pred_kind(const char *name, int argc);
int  poly_exc_cand(Compiler *c, const char *name);
int  hoist_block_proc(Compiler *c, int cblk);
int  emit_held_block_proc(Compiler *c, int blk, Buf *b);
int  hoist_call_block_proc(Compiler *c, int id);
int  hoist_dispatch_blk_proc(Compiler *c, int id, int cblk);
void emit_trailing_blk_arg(Compiler *c, const Scope *m, int id, int blk_tmp, Buf *b);
/* what a zero-argument poly dispatch answers beside its user arms, and its
   user candidates (poly_specials0) */
typedef struct {
  int lengthlike, empty, class_named, class_reflect, cls_members, pred, ostruct, io_rewind,
      poly_to_a, poly_to_h;
  int class_reflect_cls_only;   /* the class arm skips a module value */
  int ncand, ncall_arm;
} PolySpecials0;
void poly_specials0(Compiler *c, int id, const char *name, PolySpecials0 *s);
/* Does a poly dispatch of `name` at call id answer a class value with
   Class's or Module's own method (the class-reflection arm)? */
void emit_boxed_superclass(Compiler *c, int tv, int module_raises, Buf *b);
int poly_class_reflect_arm(Compiler *c, int id, const char *name, int *cls_only);
/* what a poly dispatch with arguments answers beside its user arms, and its
   keyword split and user candidates (poly_specials_n) */
typedef struct {
  int index, fetch, pdelete, pdig, pvalues_at, pfirstn, include, intersect, arr_index, push, unshift, strdel, strpart, strsetop_n, pstore, straset, strsplit, pred, strencode, strftime, pmerge, pjoin, ppack, unpack1, cover, gcdlcm, ctryconv;
  int has_splat_arg, kwh, pos_argc, kw_ds, kw_strkey, kw_pos, ncand;
  PolyStringArm str_arm;
} PolySpecialsN;
void poly_specials_n(Compiler *c, int id, const char *name, int argc, const int *argv, PolySpecialsN *s);
void poly_specials_n_splat(Compiler *c, const int *argv, PolySpecialsN *s, int *splat_a, int *splat_last);
/* a poly dispatch's evaluated arguments, as its arms read them: the
   positional temps and their types, the keyword temps (or the whole hash
   kwall), the result temp and its type, the receiver temp */
typedef struct {
  int argc, pos_argc;
  const int *argv, *atmp;
  const TyKind *atmp_ty;
  const unsigned char *atmp_h;
  int kwall, kwn;
  const int *kwels, *kwtmp;
  const TyKind *kwty;
  TyKind ret;
  int tv, tr;
  const char *idxref;   /* the index as a raw sp_int, for `[]` */
  int id;               /* the call */
  int kwh_tmp;          /* the keyword Hash a callable arm takes, declared ahead
                           of the pre-arms (emit_poly_callable_kwh_decl); 0 for none */
} PolyTemps;
void emit_poly_cls_miss_raise(Compiler *c, int id, const char *name, int argc, const int *argv, const int *atmp,
                              const TyKind *atmp_ty, const unsigned char *atmp_h, int tv, Buf *b);
void emit_poly_class_row(Compiler *c, const char *name, const PolyTemps *T, Buf *b);
int  emit_poly_callable_kwh_decl(Compiler *c, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                                 const PolyKw *kw, Buf *b);
void emit_poly_prearms_n(Compiler *c, int id, const char *name, const PolySpecialsN *ps, const PolyTemps *T, const PolyKw *kw, Buf *b);
void emit_poly_str_aset_prearm(Compiler *c, int recv, const PolySpecialsN *ps, const PolyTemps *T, Buf *b);
void emit_poly_str_aset_recv(Compiler *c, int recv, const PolySpecialsN *ps, const int *argv, Buf *b);
int emit_poly_dispatch_block(Compiler *c, int id, const char *name, int zero_arg, int callable_shape, Buf *b);
void emit_poly_prearms_n_blk(Compiler *c, int id, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                             int *atmp, TyKind *atmp_ty, const PolyKw *kw, const int *htmp, int is_setter_val,
                             int splat_a, int splat_last, int stk, int blk_tmp2, Buf *b);
void emit_kwh_sym_hash(Compiler *c, const PolyKw *kw, Scope *skip_kw, Buf *out);
void emit_poly_fetch_absent(Compiler *c, int argc, const int *atmp, TyKind dty, int dty_h,
                            int key_node, TyKind ret, TyKind trt, Buf *b);
void emit_poly_cases_n(Compiler *c, int id, const char *name, const PolySpecialsN *ps, const PolyTemps *T,
                       const PolyKw *kw, int splat_a, int is_aref, int is_fetch, Buf *b);
void emit_poly_defaults_n(Compiler *c, int id, int recv, const char *name, const PolySpecialsN *ps,
                          const PolyTemps *T, const PolyKw *kw, int splat_a, int is_aref, int is_aref2,
                          int is_fetch, int blk_tmp2, int is_setter_val, Buf *b);
int  poly_num_arm(const char *name, int argc);
void emit_poly_last_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv,
                            const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr,
                            int blk_tmp, int done, Buf *b);
int emit_poly_default_blk_arm(Compiler *c, int id, const char *name, const PolyTemps *T,
                              const PolyKw *kw, int blk_tmp2, Buf *b);
int emit_poly_aset_default(Compiler *c, const char *name, int argc, const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, Buf *b);
void emit_kwh_pos_hash(Compiler *c, const PolyKw *kw, int boxed, Buf *out);
/* May an arm whose parameter of type `kpt` receives the collapsed keyword
   hash stay in the dispatch? The hash is the dispatch's own kind (a
   PolyPolyHash for a key of any kind, a SymPolyHash otherwise); a String-keyed
   Integer / String / poly valued parameter is rebuilt from it at the call
   (sp_StrIntHash_from_poly_hash), and one that takes keys of any class from
   the SymPolyHash (sp_PolyPolyHash_from_poly). Any other hash kind drops the arm. The
   three tests -- cplan_arm_args_fit, poly_cls_value_cands and the poly plan's
   arm_key_incompat -- must stay identical. */
static inline int kwh_param_fits(TyKind kpt, int kwall_any) {
  if (!ty_is_hash(kpt)) return 1;
  if (kpt == TY_POLY_POLY_HASH || (!kwall_any && kpt == TY_SYM_POLY_HASH)) return 1;
  return kwall_any && (kpt == TY_STR_INT_HASH || kpt == TY_STR_STR_HASH || kpt == TY_STR_POLY_HASH);
}
int poly_call_blk_proc(Compiler *c, int id, int have);
int  emit_poly_callable_spread_prearm(Compiler *c, int id, const char *name, int sa, const int *atmp,
                                      const TyKind *atmp_ty, const unsigned char *atmp_h, int st, const char *kwpos, int blk,
                                      int tv, int tr, TyKind ret, Buf *b);
void emit_poly_prearms0(Compiler *c, int id, const char *name, const PolySpecials0 *ps, TyKind ret,
                        int tv, int tr, Buf *b);
void emit_poly_prearms0_blk(Compiler *c, int id, const char *name, const PolySpecials0 *ps, TyKind ret,
                            int tv, int tr, int blk_tmp0, Buf *b);
int  emit_poly_callable_prearm(Compiler *c, int id, const char *name, int argc,
                               const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, const char *guard,
                               int tv, int tr, TyKind ret, int kwpos, int tblk, Buf *b);
int  emit_poly_cls_value_prearm(Compiler *c, int id, const char *name, int argc,
                                const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, const int *htmp,
                                const PolyKw *kw, int tv, int tr, TyKind ret, int blk_tmp, Buf *b);
void emit_builtin_len_cases(Buf *b, int tr, int tv, const char *open, const char *close);
int emit_poly_builtin_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv, const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, int label, Buf *b);
int emit_poly_root_default(Compiler *c, int id, int recv, const char *name, int argc, const int *argv, const int *atmp, const TyKind *atmp_ty, const unsigned char *atmp_h, TyKind ret, int tv, int tr, Buf *b);
int emit_poly_pred_value(Compiler *c, int id, const char *tvref, const char *argref, Buf *b);
void emit_poly_enum_for(Compiler *c, const char *val, Buf *b);
void emit_poly_cases0(Compiler *c, int id, int recv, const char *name, const PolySpecials0 *ps,
                      TyKind ret, int tv, int tr, Buf *b);
int  emit_poly_defaults0(Compiler *c, int id, int recv, const char *name, const PolySpecials0 *ps,
                         TyKind ret, int tv, int tr, int obj_default_done, Buf *b);
int  poly_cls_value_cands(Compiler *c, int id, const char *name, int argc, const PolyArgs *A, int diag,
                          int *ccls8, int *cmi8, char (*cexp8)[600], int *wants_blk);
int  poly_cls_sg_cands(Compiler *c, int id, const char *name, int argc, const PolyArgs *A, int *csg);
int  poly_is_cls_reflect_name(const char *name);
/* Table-driven method-name dispatch for poly dispatch helpers. */
typedef struct {
  const char *method;
  uint8_t op;
  const char *fn;
  uint8_t flag;
} PolyNameArm;
static inline const PolyNameArm *poly_name_arm_find(const PolyNameArm *tbl, size_t n, const char *s) {
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i].method)) return &tbl[i];
  return NULL;
}
static inline int poly_name_in(const char *const *tbl, size_t n, const char *s) {
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i])) return 1;
  return 0;
}
#define POLY_NAME_FIND(tbl, s) poly_name_arm_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))
#define POLY_NAME_IN(tbl, s)   poly_name_in((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))
enum {
  PCR_CLS_ONLY  = 1 << 0, /* Class-only (superclass, subclasses, allocate) */
  PCR_GEN_ANS   = 1 << 1, /* requires g_gen_cls_answers && blockless */
  PCR_BOXED     = 1 << 2, /* helper returns sp_RbVal directly */
  PCR_REC_TEST  = 1 << 3, /* keyword_init?: guarded with emit_cls_record_test */
  PCR_UNBOX_CLS = 1 << 4, /* helper takes sp_unbox_class(_t<tv>) */
  PCR_BOOL      = 1 << 5, /* helper answers a bool, not an Array */
};
const PolyNameArm *poly_cls_reflect_find(const char *s);
int  poly_key_cls0(Compiler *c, int call, const char *name, int argc, int kwh, int pos_argc, int splat_a);
int  poly_key_prim(Compiler *c, int call, const char *name, int argc, int kwh, int pos_argc, int splat_a);
void emit_poly_obj_default_class_guard(Compiler *c, int id, const char *name, int tv, Buf *b);
int  emit_poly_obj_default0(Compiler *c, int id, const char *name, int argc, TyKind ret, int tv, int tr,
                            int *blk_tmp0, Buf *b);

/* shared between codegen_call.c and codegen_call_poly.c */
typedef struct { char *cn; char *name; int next; } SingletonDef;
typedef struct { char *name; char reader, answer; } PlainKept;
typedef struct { char *name; int fn; } BiGenericEntry;

typedef struct CodegenCallCaches {
  /* class_def_nodes cache */
  int *cdn_ids, cdn_n, cdn_cap, cdn_count;
  const NodeTable *cdn_nt;
  unsigned cdn_kv, cdn_cv;
  /* dsend_kernel_fn_spelled memo */
  const NodeTable *dsend_kfn_nt;
  int dsend_kfn_n;
  signed char dsend_kfn_memo[64];
  /* bi_generic_fn table */
  BiGenericEntry *bi_tab;
  int bi_n, bi_cap;
  /* singleton_def_of index */
  SingletonDef *sdefs;
  int nsdefs, csdefs;
  int *sdefs_head, sdefs_nb;
  const NodeTable *sdefs_nt;
  int sdefs_count;
  unsigned sdefs_version;
  /* vis_words_always_run and vis_name_may_refuse caches */
  int vis_words_seen, vis_words_always;
  const char **pvr_name;
  int pvr_cap, pvr_nclasses;
  /* plain_* memos */
  const NodeTable *plain_parsed_nt;
  int plain_parsed_unseen;
  const NodeTable *plain_nt;
  int plain_gen;
  int plain_unseen_gen, plain_unseen_val;
  PlainKept *plain_kept;
  int plain_kept_used, plain_kept_cap, plain_kept_gen;
  /* eval_name_written memo */
  const NodeTable *eval_nt;
  int eval_count;
  signed char eval_written[3];
  /* ooo_declined cache */
  const NodeTable *ooo_nt;
  unsigned char *ooo_declined;
  int ooo_n;
} CodegenCallCaches;

CodegenCallCaches *cg_call_caches(Compiler *c);
typedef void (*PolyProbeFn)(Compiler *c, int id, void *ctx, Buf *nb);
#define VIS_STAGE_HERE "\x01"
extern int g_lift_recv, g_lift_kinds;
extern int g_spread_blk_arm;
int  poly_recv_only_objects(Compiler *c, int id);
int  poly_recv_held_unrooted(int id);
int  poly_cmethod_collision(Compiler *c, int id, const char *name);
int  poly_arm_reads_arg_temp(Compiler *c, int id, int v);
/* Does emit_poly_count_raises need the runtime block temp for call id (to
   choose between bare-form and block-form expected ranges when `&t` may be nil)? */
int  poly_count_needs_blk(Compiler *c, int id, const char *name);
/* At the head of the default of call id's dispatch, the receiver in _t<tv>: the ArgumentError of each builtin class that
   has the method and refuses the call's count, in that class's range. Nothing where every class takes the count. */
void emit_poly_count_raises(Compiler *c, int id, const char *name, int tv, int blk_tmp, Buf *b);
void bi_generic_arity_raise(Compiler *c, const char *name, int rep, int tv, const char *fallback, Buf *b);
int  emit_range_literal_cover(Compiler *c, int id, Buf *b);
const char *iof_builtin_class_name(const char *cn, char *buf, size_t n);
int  emit_poly_builtin_method(Compiler *c, int id, Buf *b);
void emit_at_owner_check(Buf *b, int tv);
int  poly_arm_probe(Compiler *c, int id, PolyProbeFn fn, void *ctx, Buf *nb, char **arm_pre);
int  at_index_view(Compiler *c, int id, const char *name, int argc, const int *argv);
int  pd_region_temps(const char *r, size_t rn, int line_ok, int **tnum_out, char **tdecl_out, int *nt_out);
int  pd_hoist(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tr, TyKind rct,
              const int *pid, const TyKind *pty, int np);
void pd_hoist_vis(Compiler *c, int id, const char *name, Buf *b, size_t from, unsigned long lm, int tv);
void emit_vis_staged(const Buf *vc, const char *stage, Buf *b);
int  poly_name_takes_handle(Compiler *c, const char *name);
void codegen_call_poly_caches_free(void);

#endif
