/* analyze_desugar_send.h -- private declarations shared between
 * analyze_desugar.c and analyze_desugar_send.c. */
#ifndef SPINEL_ANALYZE_DESUGAR_SEND_H
#define SPINEL_ANALYZE_DESUGAR_SEND_H

#include "analyze_desugar_caches.h"

/* Defined in analyze_desugar.c */
int cdef_local(NodeTable *nt, const char *ty, const char *nm);
int cdef_stmts(NodeTable *nt, int st);
int cvb_argument_error(Compiler *c, int argc, const char *expected);
int fpi_has_yield(const NodeTable *nt, int node);
int fwd_arg_hoist(Compiler *c, int id, int k, int a, int early, int late, int after, int expands, int *stm, int *ns);
int fwd_arg_slots(const NodeTable *nt, int a);
int fwd_enum_maker(Compiler *c, int r);
void fwd_hoist_callable(Compiler *c, int id, int blk, const char *prefix, int decl, int *ex, TyKind ty, int order,
                               int ahead_all, int **ahead, int *nahead);
int fwd_local_may_nil_d(Compiler *c, int cx, int depth, int other);
int fwd_split_safe_nav(Compiler *c, int id);
int splat_of_array(Compiler *c, int ex);
int fwd_hoist_temp(Compiler *c, int id, int k, int e, int *stm, int *ns);
int fwd_splat_expands(const NodeTable *nt, const int *av, int ac, int k);
int fwd_stable_operand(Compiler *c, int e);
int fwd_subtree_writes(const NodeTable *nt, int e, const char *name, int closures, int inside);
int mm_if_call(NodeTable *nt, int id, int pred, int yes, int no, int *else_stmts);
int mm_path_node(NodeTable *nt, int like, const char *qn);
int program_defines_name(const NodeTable *nt, int n0, const char *name);
int program_defines_name_off_class(const NodeTable *nt, int n0, const char *name, int recv);
int socket_send_boxed(Compiler *c, const NodeTable *nt, int id, TyKind recv_ty);
int socket_send_untyped(const NodeTable *nt, int id, TyKind recv_ty);

/* Defined in analyze_desugar_send.c */
extern int *g_enum_send_copy;
extern int g_enum_send_copy_n;
extern int g_enum_send_index;
int enum_block_alone(const NodeTable *nt, int call);
extern const char *const object_methods[];
extern const char *const object_ivar_reflections[];
int block_arg_converted(const NodeTable *nt, int blk);
int dsend_slot_hold(Compiler *c, int slot, int *ex);
int dsend_arm_block(Compiler *c, NodeTable *nt, int blk, Scope *sc);
int dsend_poly_builtin_classes(Compiler *c, const char **out, int cap);
void dsend_arms_again(NodeTable *nt, int id, const int *arms, int dn, const char *nm);
int dsend_writer_has_class_mm(Compiler *c, int id, int recv);
int dsend_writer_takes_no_block(Compiler *c, int id, int blk, const char *name);
void dtb_mm_name(Compiler *c, int mi, const char *nm);
#endif
