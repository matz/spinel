/* analyze_reach.h -- private declarations shared between analyze.c,
 * analyze_method_obj.c, analyze_pass.c, and analyze_reach.c. */
#ifndef SPINEL_ANALYZE_REACH_H
#define SPINEL_ANALYZE_REACH_H

#include "analyze_internal.h"

/* A bare name shares the reachability worklist with tagged marks. Quote
   leading control bytes (including the quote itself) at the raw-name
   boundary only. An already tagged mark has its own payload. */
static inline const char *cr_name_mark(SpName *buf, const char *name) {
  return name && *name && (unsigned char)*name < 0x20 ? sp_namef(buf, "\x0d%s", name) : name;
}

/* Defined in analyze_reach.c */
int an_fwd_any_name(void);
void analyze_reach_caches_free(void);
int cr_module_extended(Compiler *c, int mod, int depth);   /* does a class or module extend module mod? */
int cr_class_is_ancestor(Compiler *c, int sup, int cls);
int cr_has_super(const NodeTable *nt, int id);
void an_reach_ask(Compiler *c, const ANameHash *also, const unsigned char *roots, unsigned char *live);
int cr_scope_has_super(Compiler *c, int s);
void new_call_conversions(Compiler *c, int id, int *capacity, int *encoding);
int warn_category_may_convert(Compiler *c);

#endif
