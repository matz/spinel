/* analyze_desugar_builtins.h -- private declarations shared between
 * analyze_desugar.c and analyze_desugar_builtins.c. */
#ifndef SPINEL_ANALYZE_DESUGAR_BUILTINS_H
#define SPINEL_ANALYZE_DESUGAR_BUILTINS_H

#include "analyze_desugar_caches.h"

typedef struct { const char *nw, *od; int stmt, rank, off, od_member, od_later; } EnumNameAlias;
typedef struct { signed char known[6], on_class[6]; } EvalDefs;

enum { FWD_MODULES = 1, FWD_EXACT = 2 };

/* Defined in analyze_desugar.c */
const char *od_const_leaf(const NodeTable *nt, int n);
extern int *g_enum_send_copy;
extern int g_enum_send_copy_n;
extern int g_enum_send_index;
int enum_block_alone(const NodeTable *nt, int call);
int *an_build_parent_index(const NodeTable *nt, int n0);
int call_block_shared(const NodeTable *nt, int id, int blk);
void cdef_stmt_arms(const NodeTable *nt, int n, int **out, int *nout);
int disp_missing_call(Compiler *c, int recv, const char *nm, const int *argv, int argc);
int dsend_poly_builtin_classes(Compiler *c, const char **out, int cap);
EnumNameAlias *ena_find(const char *nm);
int enum_name_alias_checks(Compiler *c);
int enum_order_inert(const NodeTable *nt, int st, int hooks);
int find_index_program_own(const NodeTable *nt);
void fwd_move_call(Compiler *c, int id, int call, const char *kind);
void copy_nscope_along(Compiler *c, int orig, int copy);
int fwd_body_def(const NodeTable *nt, int st);
void fwd_key_add(char *key, size_t cap, const char *seg);
int fwd_lex_parent(const NodeTable *nt, int id);
int fwd_nil_test_after_operands(Compiler *c, int id, int blk, int ex);
void fwd_ns_key(const NodeTable *nt, int id, char *key, size_t cap);
int fwd_resolve_const(const NodeTable *nt, const char *ctx, int ref, const char *refname,
                      int flags, char *out, size_t cap, int *is_module);
int hwi_lread(NodeTable *nt, const char *nm);
int hwi_lwrite(NodeTable *nt, const char *nm, int val, int model);
int hwi_new_int(NodeTable *nt, long long v);
int mm_if_call(NodeTable *nt, int id, int pred, int yes, int no, int *else_stmts);
int mo_program_hooks(const NodeTable *nt);
int range_leaving_walk(Compiler *c, int id);
int nil_split_may_nil(Compiler *c, int n, int depth);
int nil_split_onum_name(const char *nm);
int nil_split_prog_name(Compiler *c, int id, const char *nm);
int obj_range_stop_walk(const NodeTable *nt, int id);
int recv_may_reach_program_method(Compiler *c, int call, TyKind rt, const char *name);
int subtree_has_super(const NodeTable *nt, int id);
int sus_class_const(Compiler *c, int ci);
int ty_is_strsub(Compiler *c, TyKind t);
int unused_block_local_ok(Compiler *c, int e);
int xs_body_extends_self(const NodeTable *nt, int mod);

/* Defined in analyze_desugar_builtins.c */
int bi_is_rebind_call(const char *cn);
int body_vis_word(const NodeTable *nt, int n);
int def_at_top_level(const NodeTable *nt, int n0, int def);
int enum_is_a_named(Compiler *c, const char *rn, const char *cls);
int enum_reopen_unsure(Compiler *c, int id, TyKind rt, const char *name);
int enum_sym_proc_block(const NodeTable *nt, int blk);
int enum_walk_reserves_zip(Compiler *c, int id, int recv);
int module_answers_own_defs(const NodeTable *nt, int mod);
int poly_recv_cmethod_answers(Compiler *c, int id, const char *qn);
int program_defines_eval(const NodeTable *nt, int n0, const char *nm, EvalDefs *own);
int program_defines_name(const NodeTable *nt, int n0, const char *name);
int program_defines_name_off_class(const NodeTable *nt, int n0, const char *name, int recv);
int program_evals_class(const NodeTable *nt, int n0, const char *nm, EvalDefs *own);
int spl_arity_raise(NodeTable *nt, const char *rest, int lo, const char *lo_exp, const char *hi_exp);
int spl_sub_leaves_builtin(Compiler *c, int id, int k, const char *nm);

#endif
