/* analyze_nullable.h -- private declarations shared between
 * analyze.c and analyze_nullable.c. */
#ifndef SPINEL_ANALYZE_NULLABLE_H
#define SPINEL_ANALYZE_NULLABLE_H

#include "analyze_internal.h"

/* The scopes of a name, ascending: the first, and the next after s (-1 at
   the end). Maintained incrementally on Compiler.scopes_by_name and stamped
   on c->scope_name_gen (bumped by comp_scope_set_name on any rename), so both
   pre-freeze and frozen lookups answer in O(1) without scanning all scopes. */
struct ScopesByName { ANameHash names; int *first, *last, *next, nfirst, cap, stamp_n; unsigned stamp_name_gen; };

/* Defined in analyze.c */
struct ScopesByName *an_sbn(Compiler *c);
int an_sbn_find(Compiler *c, const char *nm);
int an_call_targets_scope(Compiler *c, int u, int mi2, Scope *m2);
void iai_memo_free(AnMainCaches *am);
int nil_default_maybe_taken(Compiler *c, Scope *sc, int i);
int nil_default_boxes(Compiler *c, Scope *sc, int i, TyKind t);

/* Defined in analyze_nullable.c */
int arg_reads_nil_default_param(Compiler *c, int a);
int block_jumps_d(const NodeTable *nt, int id, NodeKind k, int **out, int *n, int *cap, int depth);
int mark_int_pow_signed(Compiler *c);
void mark_nullable_int_locals(Compiler *c);
void sync_captured_nullable(Compiler *c);
int widen_nil_keyed_stores(Compiler *c);
void widen_nullable_keyed_hash_literals(Compiler *c);
void analyze_nullable_caches_free(void);

#endif
