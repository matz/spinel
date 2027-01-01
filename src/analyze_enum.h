/* analyze_enum.h -- private declarations shared between analyze.c,
 * analyze_body_desugar.c, analyze_method_obj.c, and analyze_enum.c. */
#ifndef SPINEL_ANALYZE_ENUM_H
#define SPINEL_ANALYZE_ENUM_H

#include "analyze_internal.h"

/* Enumerable #each-walk element modes shared with analyze.c. */
enum { EW_NONE, EW_ONE, EW_RAW };

/* Defined in analyze.c */
int ast_bin_logic(NodeTable *nt, const char *type, int left, int right);
int blkp_name_written(Compiler *c, int node, const char *nm);
int cr_has_super(const NodeTable *nt, int id);
int def_takes_argc(const NodeTable *nt, int d, int an);
int read_written_under(const NodeTable *nt, int read, int n);
int sd_quiet_operand(NodeTable *nt, int a);
int sd_hold(Compiler *c, NodeTable *nt, Scope *sc, int id, const char *pfx, int k, int value, int *pre, int *npre);
int sd_safe_nav(NodeTable *nt, int recv, const int *body, int n);
int srange_blockless_enum_name(const char *nm);
int struct_has_member(const ClassInfo *cls, const char *nm);
int struct_iter_written(Compiler *c, int ci, const char *name);
int struct_walks_own_each(Compiler *c, int k);

/* Defined in analyze_enum.c */
const char *enum_walk_helper(int takes);
int desugar_boxed_lazy_search(Compiler *c);
int desugar_class_to_enum(Compiler *c);
int desugar_curry_block_arg(Compiler *c);
int desugar_enum_method_recv(Compiler *c);
int desugar_ewi_pack_values(Compiler *c);
int desugar_for_enumerable(Compiler *c);
int desugar_io_enum_via_each(Compiler *c);
int desugar_lazy_terminal(Compiler *c);
int desugar_method_block_arg(Compiler *c);
int desugar_multi_yield_map_param(Compiler *c);
int desugar_native_open_none(Compiler *c);
int desugar_poly_to_h_block_late(Compiler *c);
int desugar_rangesub_splat(Compiler *c);
int desugar_slice_callable_pattern(Compiler *c);
int desugar_to_enum(Compiler *c);
int desugar_to_enum_run_time_names(Compiler *c);
int desugar_to_enum_size_blocks(Compiler *c);
int desugar_yielder_block_arg(Compiler *c);
int enum_blockless_enumerates(const char *mn, int argc);
void enum_super_calls_again(Compiler *c, int id, int n, const char *mn);
int enum_each_args_name(const char *nm);
int is_array_enum_method(const char *nm);
int store_block_unused(Compiler *c, int id);
int te_args1(NodeTable *nt, int a);
int te_call(NodeTable *nt, int recv, const char *name, int argsnode, int block);
int te_class_test(NodeTable *nt, const char *name);
int te_const(NodeTable *nt, const char *name);
int te_lvread(NodeTable *nt, const char *name);
int te_lvwrite(NodeTable *nt, const char *name, int value);
int te_stmts1(NodeTable *nt, int s);
void an_enum_each_hop_unwrap_late(Compiler *c);
void synth_enum_to_a(Compiler *c);
void synth_to_enum_generators(Compiler *c);

#endif
