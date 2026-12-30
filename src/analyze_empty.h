/* analyze_empty.h -- private declarations shared between
 * analyze.c and analyze_empty.c. */
#ifndef SPINEL_ANALYZE_EMPTY_H
#define SPINEL_ANALYZE_EMPTY_H

#include "analyze_internal.h"

/* Defined in analyze.c */
int an_prog_symbol_name(const char *nm);
int blkp_name_written(Compiler *c, int node, const char *nm);
int iter_elem_block_method(const char *n);

/* Defined in analyze_empty.c */
void analyze_empty_caches_free(void);
void mark_empty_array_operands(Compiler *c);
void mark_empty_hash_cmp_peers(Compiler *c);
void mark_empty_hash_const_writes(Compiler *c);
void mark_empty_hash_enum_locals(Compiler *c);
int mark_empty_hash_key_ctx(Compiler *c);
void mark_empty_hash_key_ctx_pre_infer(Compiler *c);
void mark_empty_hash_receivers(Compiler *c);
void mark_empty_literal_args(Compiler *c);
void mark_empty_literal_tails(Compiler *c);
void mark_method_stored_hashes(Compiler *c);
void mark_mixed_key_hash_locals(Compiler *c);
int widen_mixed_key_hash_slots(Compiler *c);

#endif
