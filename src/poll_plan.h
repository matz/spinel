/* poll_plan.h -- Layer 1 call-graph cycle, pure-region, chunked-loop, and
   no-collection analysis (#7100, #9222).

   Decides from settled Compiler / NodeTable / CallPlan / Repr / HolderRef
   facts:
   - which methods sit on a call-graph cycle (poll_scope_on_cycle);
   - which methods, loops, and counting iterators are pure scalar regions
     (poll_pure_method, poll_pure_wrapped, poll_pure_loop, poll_pure_iter,
     poll_pred_quiet) or chunk-polled regions (poll_chunk_loop,
     poll_chunk_body);
   - which methods and calls cannot trigger a GC collection
     (scope_cannot_collect, call_cannot_collect). */
#ifndef SPINEL_POLL_PLAN_H
#define SPINEL_POLL_PLAN_H

#include "compiler.h"

typedef struct {
  int uses_traps;
  int uses_threads;
  int uses_finalizers;
  int poll_hook_only;   /* uses_finalizers stands for --poll-hook alone: its ticks may be one per chunk */
  int (*scope_has_begin)(Compiler *c, int si);
  int (*dedit_on)(Compiler *c);
  int (*view_depth)(void);
} PollPlanEnv;

/* Configure per-program runtime/codegen predicates and invalidate this
   compiler's cached poll-plan tables. */
void poll_plan_set_env(Compiler *c, const PollPlanEnv *env);
unsigned poll_plan_gen(const Compiler *c);

int poll_is_method_name(Compiler *c, const char *nm);
int poll_scope_on_cycle(Compiler *c, int si);
int poll_pure_method(Compiler *c, int si);
int poll_pure_wrapped(Compiler *c, int si);
int poll_pure_loop(Compiler *c, int id);
int poll_pred_quiet(Compiler *c, int pred);
int poll_chunk_loop(Compiler *c, int id);
int poll_chunk_body(Compiler *c, int body);
int poll_pure_iter(Compiler *c, int id);

/* Can method si, or call n with its operands, never run a collection: no
   allocation and no safe point on the way? */
int scope_cannot_collect(Compiler *c, int si);
int call_cannot_collect(Compiler *c, int n);
int poll_plan_nc_ready(Compiler *c);

#endif
