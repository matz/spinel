/* analyze_body_desugar.h -- private declarations shared between
 * analyze.c and analyze_body_desugar.c. */
#ifndef SPINEL_ANALYZE_BODY_DESUGAR_H
#define SPINEL_ANALYZE_BODY_DESUGAR_H

#include "analyze_internal.h"

/* Defined in analyze.c */
int hash_brackets_desugar(Compiler *c, int id, int late);
int is_socket_constructor_class(const char *n);
int literal_splat_spread(const NodeTable *nt, const int *av, int an, int *out, int cap);
int te_args1(NodeTable *nt, int a);
int te_call(NodeTable *nt, int recv, const char *name, int argsnode, int block);
int te_stmts1(NodeTable *nt, int s);
const char *top_level_const_name(const NodeTable *nt, int n);

/* Defined in analyze_body_desugar.c */
void analyze_body_desugar_caches_free(void);
int const_reads_nested_class(Compiler *c, int n);
void desugar_literal_const_get(Compiler *c);
void desugar_module_nesting(Compiler *c);
void refuse_reinit_mismatch(Compiler *c);

#endif
