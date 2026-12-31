#ifndef SPINEL_SP_DIAG_H
#define SPINEL_SP_DIAG_H

#include <setjmp.h>
#include <stddef.h>
#include "compiler.h"

/* --file-prefix-map OLD=NEW (any number of times): 0 for a spec with no OLD= */
enum { SP_OUT_PATH_MAX = 4352 };   /* the room a mapped path is written into */
int codegen_file_prefix_map(const char *spec);
/* path with a leading OLD a --file-prefix-map gives replaced (into buf), else path itself */
const char *codegen_out_path(const char *path, char *buf, size_t sz);
/* The i-th --file-prefix-map, in the order given; 0 past the last */
int codegen_file_prefix_map_at(int i, const char **old_p, const char **new_p);

/* One refusal: where and what. Recorded in order for --emit-types and counts. */
typedef struct { const char *file; int line; const char *msg; } SpDiag;
typedef struct { SpDiag *items; int n, cap; } CgDiagList;
extern CgDiagList g_diag;
void format_refusal_since(int first, char *msg, size_t cap);
void discard_refusals(int first, int end);

/* SP_COLLECT_ERRORS / --defer-refusals recovery state. */
typedef struct {
  jmp_buf recover;     /* per-unit recovery point, armed by the driver */
  int armed;           /* nonzero while a recovery point is live */
  int quiet;           /* record a refusal without printing it (codegen.c decides) */
  int probe;           /* silent emittability probe (drop a dynamic-send arm) */
  int deferred_diags;  /* the refusals a deferral took */
  int stmt_deferrals;  /* refusals emit_stmt_or_defer turned into a raise in place */
  int mute_lo;         /* refusals g_diag.items[mute_lo, mute_hi) already reported during defer_retry_finer */
  int mute_hi;
} CgUnsupState;
extern CgUnsupState g_unsup;

int defer_refusals(void);
int defer_refusals_at(const Compiler *c, int node);
int collect_emit_anyway(void);
int emit_types_on(void);
int refusals_go_on(void);

const char *unsup_pos(Compiler *c, int id, int *line);
__attribute__((noreturn)) void unsup_leave(const char *file, int line, const char *msg);
__attribute__((noreturn)) void unsupported_feature(Compiler *c, int id, const char *msg);
void unsupported_feature_collect(Compiler *c, int id, const char *msg);
void unsupported_feature_in_place(Compiler *c, int id, const char *msg);
void warn_unrouted_call(Compiler *c, int id, const char *what);

/* Optional --plan-check refusal observation hooks installed by codegen. */
void sp_diag_set_refuse_hooks(void (*on_at)(Compiler *, int), void (*on_obs)(const char *));

#endif
