/* lir_internal.h -- private CFG order and dominator helpers shared between
   src/lir.c and src/lir_plan.c. */
#ifndef SPINEL_LIR_INTERNAL_H
#define SPINEL_LIR_INTERNAL_H

#include "lir.h"

typedef struct {
  int *number, *size;        /* by block: DFS Euler interval on dominator tree */
  int *block, *at;           /* by value: defining block & step (-1 for param) */
} LirPlaces;

void *lir_grow(void *items, int need, int *cap, size_t size);
int *lir_block_order(const LirFunc *fn, int *n);
int lir_common_dominator(int a, int b, const int *idom, const int *rank);
int *lir_find_dominators(const LirFunc *fn, const int *order, int n, int *rank);
void lir_find_places(const LirFunc *fn, const int *order, int n, LirPlaces *pl);
void lir_free_places(LirPlaces *pl);
int lir_dominates(const LirPlaces *pl, int a, int b);

#endif /* SPINEL_LIR_INTERNAL_H */
