/* analyze_splat.h -- private declarations shared between analyze.c,
 * analyze_method_obj.c, and analyze_splat.c. */
#ifndef SPINEL_ANALYZE_SPLAT_H
#define SPINEL_ANALYZE_SPLAT_H

#include "analyze_internal.h"

/* Defined in analyze.c */
void transform_bang_splice(Compiler *c, int id, int late);

/* Defined in analyze_splat.c */
extern const char *const kwb_rows[][3];
int blockarg_plain_read(const NodeTable *nt, int e);
int desugar_splat_view_scalars(Compiler *c);
int keep_yielder_args(Compiler *c, int id);
int sd_quiet_operand(NodeTable *nt, int a);
void super_clone_keyword(Compiler *c, int id);
int kwb_explicit(NodeTable *nt, const char *kname, const char *dflt, int h, Scope *sc);
int kwb_explicit_split(NodeTable *nt, const char *kname, const char *dflt, int h, Scope *sc, int *pre, int copy);
int kwb_lv(NodeTable *nt, Scope *sc, const char *nm, int value);
int kwb_reject(NodeTable *nt, Scope *sc, const char *xn);
int kwb_row(const char *name);
int kwo_arity_raise(NodeTable *nt, int given, int n, const char *exp);
int sd_bcall(NodeTable *nt, const char *name, int recv, const int *args, int n);
int sd_hold(Compiler *c, NodeTable *nt, Scope *sc, int id, const char *pfx, int k, int value, int *pre, int *npre);
int sd_if(NodeTable *nt, int pred, int then_, int else_);
int sd_safe_nav(NodeTable *nt, int recv, const int *body, int n);
int splat_dispatch_on_length(Compiler *c, int id, const int *argv, int argc, int sp_at, int ex, const int *range);
void desugar_begin_args(Compiler *c);
void desugar_diverging_args(Compiler *c);
void refuse_deferred_splat_forwards(Compiler *c);
void sd_builtin(NodeTable *nt, int cl);
void split_kwsplat_calls(Compiler *c, int from);

#endif
