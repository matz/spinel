/* analyze_reach.h -- private declarations shared between analyze.c,
 * analyze_method_obj.c, and analyze_reach.c. */
#ifndef SPINEL_ANALYZE_REACH_H
#define SPINEL_ANALYZE_REACH_H

#include "analyze_internal.h"

/* Defined in analyze.c */
int an_seed_is_builtin(const NodeTable *nt, int id);

/* Defined in analyze_reach.c */
extern int g_fwd_any_name;
void analyze_reach_caches_free(void);
int cr_class_is_ancestor(Compiler *c, int sup, int cls);
int cr_has_super(const NodeTable *nt, int id);
int cr_scope_has_super(Compiler *c, int s);
void new_call_conversions(Compiler *c, int id, int *capacity, int *encoding);
int warn_category_may_convert(Compiler *c);

#endif
