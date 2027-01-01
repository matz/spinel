/* param_layout.h -- Layer 1 parameter layout, keyword planning, arity
   validation, and rebound-read analysis (extracted from codegen_fold.c /
   codegen_util.c for #20000). */
#ifndef SPINEL_PARAM_LAYOUT_H
#define SPINEL_PARAM_LAYOUT_H

#include "compiler.h"
#include "analyze.h"

#include <stddef.h>

/* Anonymous `*` rest parameter forwarding query (pure Layer 1). */
const char *anon_rest_param_name(Compiler *c, int splat);
int scope_params_node(Compiler *c, int mi);

/* Keyword-hash and splat classification. */
const char *kw_splat_bad_cls(Compiler *c, TyKind t);
int kw_splat_user_may_convert(Compiler *c);
int kw_key_computed(const NodeTable *nt, int key);
int kw_same_literal(const NodeTable *nt, int a, int b, const char *field);
int kwh_sources_overlap(const NodeTable *nt, int kwh);
int kwh_elem_dropped(const NodeTable *nt, int kwh, int e);
int kwh_merged(Compiler *c, Scope *m, int kwh);
int kwh_positional_slot(Compiler *c, Scope *m, int kwh, int pos_argc);
int kwh_arg_param(Compiler *c, Scope *m, int pos_argc);
int rest_kwh_tail(Compiler *c, Scope *m, int kwh, int pos_argc);
int rest_bind_argc(Compiler *c, Scope *m, int kwh, int pos_argc);
int kwh_gathers(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc);

/* Keyword plan & error formatting. */
void kw_plan(Compiler *c, Scope *m, int kwh, KwPlan *P);
int kw_plan_error(const KwPlan *P, char *msg, size_t n);

/* Parameter synthesis, default dependencies, and forwarding queries. */
int node_from_source(Compiler *c, int id);
int scope_param_synthesized(Compiler *c, const Scope *m, int i);
int params_synthesized(Compiler *c, const Scope *m);
int default_refs_earlier_param_at(Compiler *c, Scope *m, int i);
int default_refs_earlier_param(Compiler *c, Scope *m);
int *call_site_defaults(Compiler *c, Scope *m, int kwh, int *n);
int scope_has_forwarding_param(const Compiler *c, const Scope *m);
int fwd_slot_base(Compiler *c, Scope *encl);

/* Arity checks and message formatting. */
void arity_expected(char *out, size_t n, int min, int max);
void arity_message(char *out, size_t n, int given, int min, int max, const char *kw);
void arity_kw_suffix(const Compiler *c, int params, char *out, size_t n);
void scope_arity_kw_suffix(Compiler *c, const Scope *m, char *out, size_t n);
int scope_missing_kw_message(Compiler *c, const Scope *m, char *out, size_t n);
int arity_recv_slot(Compiler *c, const Scope *m);
int method_is_sym_proc(Compiler *c, const Scope *m);
int rest_shortfall_required(Compiler *c, Scope *m);
int rest_required_for(Compiler *c, Scope *m);
int params_are_call_args(Compiler *c, const Scope *m);
int bam_variadic_kernel(const Compiler *c, const Scope *m);
int arity_unjudged(Compiler *c, Scope *m);
int splat_operand_is_scalar(TyKind t);
int arity_count_error(Compiler *c, Scope *m, int given, char *msg, size_t n);
int call_arity_may_raise(Compiler *c, Scope *m, int argc, const int *argv);
int fwd_arity_count_error(Compiler *c, Scope *m, int fwd_arg, char *msg, size_t n);
int call_static_arity_error(Compiler *c, Scope *m, int argc, const int *argv, char *msg, size_t n);

/* Shared read-rebound walk (codegen wraps with view_ran_first / self check). */
int read_rebound_by_core(Compiler *c, int x, int after, int self_is_own, int (*is_ran_first)(int));

/* Positional & keyword argument layout queries. */
void arg_layout(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, int inlined, ArgLayout *L);
void arg_layout_untyped(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, ArgLayout *L);
int arg_layout_plain_arg(Compiler *c, Scope *m, int pos_argc, int i);
int arm_arg_param(Compiler *c, Scope *m);
LocalVar *arm_arg_local(Compiler *c, Scope *m, int *index);
int gather_lead_placed(Compiler *c, Scope *m, const int *argv, int argc, int i);
int arg_layout_param_node(Compiler *c, Scope *m, int call, int i, int *spread);
int zsuper_param_source(Compiler *c, Scope *s, Scope *pm, int j);

/* Dispatch arity queries. */
Scope *dispatch_first_arm(Compiler *c, int call, int cid, const char *name);
int dispatch_count_judged(Compiler *c, const Scope *pm, const int *argv, int argc);
int dispatch_count_misfits(Compiler *c, int call, int cid, const char *name);

#endif /* SPINEL_PARAM_LAYOUT_H */
