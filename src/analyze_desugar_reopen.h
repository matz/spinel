/* analyze_desugar_reopen.h -- private declarations shared between
 * analyze_desugar.c and analyze_desugar_reopen.c. */
#ifndef SPINEL_ANALYZE_DESUGAR_REOPEN_H
#define SPINEL_ANALYZE_DESUGAR_REOPEN_H

#include "analyze_internal.h"

/* Defined in analyze_desugar.c */
int *an_build_parent_index(const NodeTable *nt, int n0);
int block_conversion_call(NodeTable *nt, int expr);
int cb_module_own_name(const char *nm);
void cdef_refuse(NodeTable *nt, int id, const char *flag);
void cmx_put(NodeTable *nt, int list, int at, int after, int st);
int enum_def_supers(const NodeTable *nt, int n);
int enum_order_inert(const NodeTable *nt, int st, int hooks);
int fwd_lex_parent(const NodeTable *nt, int id);
int hd_named(const NodeTable *nt, int id, const char *name);
int kr_worded_def(const NodeTable *nt, int st);
int mm_object_builtin_answers(const char *nm);
int mo_inert_body_stmt(const NodeTable *nt, int st, int hooks);
int mo_program_hooks(const NodeTable *nt);
int vn_literal(const NodeTable *nt, int id);
int vn_named_literal(const NodeTable *nt, const int *st, int k, int arg);
int vn_taken(const NodeTable *nt, int n0);

/* Defined in analyze_desugar_reopen.c */
int sclass_self_root(const char *cn);
int body_static_value(Compiler *c, int body, const int *bb, int i, int x, int depth);
int mvis_if(NodeTable *nt, int pred, int then_v, int else_v);

#endif
