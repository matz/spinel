/* analyze_method_obj.h -- private declarations shared between analyze.c,
 * analyze_method_obj.c, and analyze_splat.c. */
#ifndef SPINEL_ANALYZE_METHOD_OBJ_H
#define SPINEL_ANALYZE_METHOD_OBJ_H

#include "analyze_internal.h"

/* Defined in analyze.c */
void new_call_conversions(Compiler *c, int id, int *capacity, int *encoding);
int te_args1(NodeTable *nt, int a);
int te_call(NodeTable *nt, int recv, const char *name, int argsnode, int block);
int te_class_test(NodeTable *nt, const char *name);
int te_const(NodeTable *nt, const char *name);
int te_stmts1(NodeTable *nt, int s);
int ts_arg_may_nil(Compiler *c, int a);
int warn_category_may_convert(Compiler *c);

/* Defined in analyze_method_obj.c */
int an_reads_own_rest(Compiler *c, const Scope *s, int ex);
void analyze_method_obj_caches_free(void);
void bam_unbound_settle(Compiler *c);
int desugar_builtin_method_obj(Compiler *c);
/* `K.method(:at).call(x)` on a builtin class or one below it -> `K.at(x)`, ahead of the passes that rewrite such a call */
void desugar_const_method_calls(Compiler *c);
int desugar_builtin_super_method(Compiler *c);
int desugar_conv_method_missing(Compiler *c);
int desugar_missing_method_obj(Compiler *c);
int name_is_implicit_conv(const char *nm);

#endif
