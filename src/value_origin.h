/* value_origin.h -- shared visit/memoization primitive and backwards
   value-origin walker for Spinel's analysis passes.

   Two cleanly layered pieces:
   - VoMemo: stack-first, O(1) hash-indexed visit/memoization table with
     tagged keys (node, local, param, ivar, cvar, gvar, const, method, call,
     elem). Supports:
       * Collect/mark-all walks via 1D/2D Pareto dominance (vo_seen /
         vo_seen_2d): a visit is skipped iff an earlier visit had <= depth
         (and <= levels).
       * Boolean predicate walks via complete-vs-capped + Tarjan lowlink
         cycle propagation (vo_pred_enter / vo_pred_leave): a capped result
         is re-explored whenever a shorter path arrives with more budget,
         and a non-absorbing result tainted by an active cycle back-edge is
         never committed as complete.
   - VoWalk: flag-driven backwards value-origin engine layered over VoMemo,
     for_each_value_position, comp_lvw_first_valued, and method_value_leaves. */

#ifndef SPINEL_VALUE_ORIGIN_H
#define SPINEL_VALUE_ORIGIN_H

#include "compiler.h"
#include "value_pos.h"

typedef enum {
  VOK_NODE   = 1, /* (id = node_id, sub = 0 or mode, name = NULL) */
  VOK_LOCAL  = 2, /* (id = scope_idx, sub = 0 or mode, name = local name) */
  VOK_PARAM  = 3, /* (id = scope_idx, sub = param_idx, name = NULL) */
  VOK_IVAR   = 4, /* (id = class_id, sub = 0 or mode, name = "@x") */
  VOK_CVAR   = 5, /* (id = owner_cid, sub = 0 or mode, name = "@@x") */
  VOK_GVAR   = 6, /* (id = 0, sub = 0 or mode, name = "$x") */
  VOK_CONST  = 7, /* (id = 0, sub = 0 or mode, name = const key) */
  VOK_METHOD = 8, /* (id = scope_idx, sub = 0 or mode, name = NULL) */
  VOK_CALL   = 9, /* (id = call_node_id, sub = 0 or mode, name = NULL) */
  VOK_ELEM   = 10 /* (id = node_id, sub = mode/index, name = NULL) */
} VoKeyKind;

typedef struct {
  unsigned char kind; /* VoKeyKind */
  int id;
  int sub;
  const char *name;   /* NULL for id-only keys; compared via sp_streq */
} VoKey;

static inline VoKey vo_key_node(int n)                       { return (VoKey){ VOK_NODE, n, 0, NULL }; }
static inline VoKey vo_key_node_sub(int n, int sub)          { return (VoKey){ VOK_NODE, n, sub, NULL }; }
static inline VoKey vo_key_local(int si, const char *s)      { return (VoKey){ VOK_LOCAL, si, 0, s }; }
static inline VoKey vo_key_param(int si, int pi)             { return (VoKey){ VOK_PARAM, si, pi, NULL }; }
static inline VoKey vo_key_slot(VoKeyKind k, int cls, const char *s) { return (VoKey){ (unsigned char)k, cls, 0, s }; }
static inline VoKey vo_key_method(int mi)                    { return (VoKey){ VOK_METHOD, mi, 0, NULL }; }
static inline VoKey vo_key_call(int call)                    { return (VoKey){ VOK_CALL, call, 0, NULL }; }
static inline VoKey vo_key_elem(int n, int sub)              { return (VoKey){ VOK_ELEM, n, sub, NULL }; }

typedef enum {
  VOS_NONE = 0,
  VOS_ACTIVE,
  VOS_FALSE_COMPLETE,
  VOS_FALSE_CAPPED,
  VOS_TRUE_COMPLETE,
  VOS_TRUE_CAPPED,
  VOS_PENDING,
  VOS_PENDING_CAPPED
} VoState;

typedef struct {
  int slot;
  unsigned char prev_state;
  int prev_depth;
  int prev_sub;
  int prev_stack_idx;
} VoSccUndo;

typedef struct {
  VoKey key;
  unsigned hash;       /* cached vo_key_hash(key) */
  int depth;           /* visit depth (collect) or best_depth (pred) */
  int levels;          /* 2nd budget dim (collect) or sub_height (pred) */
  int stack_idx;       /* active DFS stack depth when state == VOS_ACTIVE */
  unsigned char state; /* VoState */
  int next;            /* hash bucket chain, -1 at end */
} VoEntry;

enum { VO_SMALL = 32 };

typedef struct {
  VoEntry *entries;
  int n, cap;
  VoEntry small[VO_SMALL];
  int *head, nbuckets;
  /* Predicate-mode configuration & active DFS frame state */
  int max_depth;
  unsigned char absorb;     /* 1 for existential ANY, 0 for universal ALL */
  unsigned char capped_val; /* value returned when depth > max_depth */
  unsigned char cycle_val;  /* value returned when hitting VOS_ACTIVE */
  unsigned char exact_cap;  /* 1: enforce depth + sub_height <= max_depth */
  int active_depth;
  int cur_cyc_min;
  int cur_hit_cap;
  int cur_max_depth;
  VoSccUndo *scc;
  int scc_n, scc_cap;
  VoSccUndo scc_small[VO_SMALL];
} VoMemo;

typedef struct {
  int slot;
  int depth;
  int stack_idx;
  int scc_base;
  int saved_cyc_min;
  int saved_hit_cap;
  int saved_max_depth;
  unsigned char prev_state;
  int prev_depth;
  int prev_sub;
  int prev_stack_idx;
} VoFrame;

typedef enum {
  VOR_EXPLORE = -1,
  VOR_FALSE   = 0,
  VOR_TRUE    = 1
} VoProbe;

void vo_memo_init_collect(VoMemo *m);
void vo_memo_init_pred(VoMemo *m, int max_depth, int absorb, int capped_val, int cycle_val);
void vo_memo_free(VoMemo *m);

/* Collect/mark-all mode: returns 1 if dominated (SKIP), 0 if newly recorded (EXPLORE). */
int vo_seen_2d_h(VoMemo *m, VoKey key, unsigned h, int depth, int levels);
int vo_seen_2d(VoMemo *m, VoKey key, int depth, int levels);
/* A key's hash and equality (the names compared as strings), for a table keyed by visits */
unsigned vo_key_hash(VoKey k);
int vo_key_eq(VoKey a, VoKey b);
static inline int vo_seen(VoMemo *m, VoKey key, int depth) {
  return vo_seen_2d(m, key, depth, 0);
}

/* Predicate mode: returns VOR_FALSE/VOR_TRUE on cache/cycle/cap hit,
   or VOR_EXPLORE with *fr initialized for the matching vo_pred_leave call. */
VoProbe vo_pred_enter(VoMemo *m, VoKey key, int depth, VoFrame *fr);
int     vo_pred_leave(VoMemo *m, const VoFrame *fr, int result);
void    vo_pred_note_cap(VoMemo *m);

/* ---- Part B: Flag-driven backwards value-origin walker ---- */

enum {
  VO_FOLLOW_VP        = 1u << 0, /* AST joins via for_each_value_position(VPS_ALL) */
  VO_VP_AND_LEFT      = 1u << 1, /* pass VP_AND_LEFT to for_each_value_position */
  VO_VP_BEGIN_BOTH    = 1u << 2, /* pass VP_BEGIN_BOTH */
  VO_VP_FOLLOW_RETURN = 1u << 3, /* pass VP_FOLLOW_RETURN */
  VO_FOLLOW_WRITES    = 1u << 4, /* plain variable writes (`x = rhs`) -> follow rhs */
  VO_FOLLOW_LOCALS    = 1u << 5, /* LocalVariableReadNode -> comp_lvw_first_valued */
  VO_LOCAL_PLAIN_ONLY = 1u << 6, /* follow only plain LocalVariableWriteNode */
  VO_LOCAL_BAIL_OP    = 1u << 7, /* return absorb on LocalVariableOperatorWriteNode */
  VO_FOLLOW_CALLS     = 1u << 8, /* CallNode -> cplan_targets + method_value_leaves */
  VO_CALLS_NIL_OK     = 1u << 9  /* use method_value_leaves_or_nil */
};

typedef enum {
  VO_CONT   = -1, /* not handled by hook: let vo_walk apply enabled VO_FOLLOW_* edges */
  VO_STOP_0 = 0,  /* handled: answer 0 (or continue in collect mode) */
  VO_STOP_1 = 1   /* handled: answer 1 (short-circuit if absorb == 1) */
} VoAction;

typedef struct VoWalk VoWalk;

typedef VoAction (*VoNodeFn)(VoWalk *w, int node, int depth, void *ud);
typedef int (*VoVpSpecialFn)(VoWalk *w, const VpLeaf *leaf, int depth, void *ud);

typedef struct {
  unsigned flags;
  int max_depth;
  int is_pred;
  int absorb;
  int capped_val;
  int cycle_val;
  int exact_cap;
  VoNodeFn on_node;
  VoVpSpecialFn on_vp_special;
} VoConfig;

int     vo_walk_run(Compiler *c, const VoConfig *cfg, int root, void *ud);
int     vo_walk_node(VoWalk *w, int node, int depth);
int     vo_walk_local(VoWalk *w, Scope *sc, const char *name, int depth);
VoMemo *vo_walk_memo(VoWalk *w);

/* Common VoVpSpecialFn callbacks for VoConfig.on_vp_special. */
int     vo_special_none(VoWalk *w, const VpLeaf *leaf, int depth, void *ud);
int     vo_special_gave_up(VoWalk *w, const VpLeaf *leaf, int depth, void *ud);
int     vo_special_nil(VoWalk *w, const VpLeaf *leaf, int depth, void *ud);

/* Unit self-test invoked by `--check-value-origin` (0 on pass, 1 on fail). */
int value_origin_check(void);

#endif /* SPINEL_VALUE_ORIGIN_H */
