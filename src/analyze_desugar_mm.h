/* analyze_desugar_mm.h -- private declarations shared between
 * analyze_desugar.c and analyze_desugar_mm.c. */
#ifndef SPINEL_ANALYZE_DESUGAR_MM_H
#define SPINEL_ANALYZE_DESUGAR_MM_H

#include "analyze_desugar_caches.h"

/* Defined in analyze_desugar.c */
extern const char *const object_methods[];
extern const char *const object_ivar_reflections[];
int block_conversion_call(NodeTable *nt, int expr);
int cdef_local(NodeTable *nt, const char *ty, const char *nm);
int cdef_stmts(NodeTable *nt, int st);
int disp_raise_parts(Compiler *c, const char *name, int em, int recv, int args, int ar, int vcall);
int disp_raise_parts_named(Compiler *c, const char *name, int name_node, int em, int recv, int args, int ar, int vcall);
void dsend_arms_again(NodeTable *nt, int id, const int *arms, int dn, const char *nm);
int dsend_writer_has_class_mm(Compiler *c, int id, int recv);
int dsend_writer_takes_no_block(Compiler *c, int id, int blk, const char *name);
void dtb_mm_name(Compiler *c, int mi, const char *nm);
int enum_name_alias_checks(Compiler *c);
int fwd_builtin_call(NodeTable *nt, int obj, const char *nm, int arg);
int fwd_nil_test(NodeTable *nt, int recv);
int fwd_subtree_writes(const NodeTable *nt, int e, const char *name, int closures, int inside);
int local_read_like_depth(NodeTable *nt, int like, const char *name, int depth);
int local_read_like(NodeTable *nt, int like, const char *name);
void mm_why_mark(NodeTable *nt, int call, int why);
int program_defines_method_named(Compiler *c, const char *name);
int program_defines_name(const NodeTable *nt, int n0, const char *name);
int pum_in(const char *m, const char *const *set);
int rsc_shadowed(char **names, int nn, const char *nm);
int sus_class_const(Compiler *c, int ci);

/* Defined in analyze_desugar_mm.c */
void mm_copy_start(Compiler *c, int mark);
int mm_copy(Compiler *c, NodeTable *nt, int o);
void mm_copy_note(Compiler *c, const NodeTable *nt, int o, int n, int deep);
void mm_copy_facts(Compiler *c, int count);
int mm_if_call(NodeTable *nt, int id, int pred, int yes, int no, int *else_stmts);
int mm_object_builtin_answers(const char *nm);
int mm_path_node(NodeTable *nt, int like, const char *qn);
int nil_split_may_nil(Compiler *c, int n, int depth);
int nil_split_onum_name(const char *nm);
int nil_split_prog_name(Compiler *c, int id, const char *nm);

#endif
