/* value_origin.c -- shared visit/memoization primitive (VoMemo) and
   backwards value-origin walker (VoWalk). See value_origin.h. */

#include "value_origin.h"
#include "analyze_internal.h"
#include "call_plan.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned vo_key_hash(VoKey k) {
  unsigned h = 2166136261u;
  h = (h ^ (unsigned)k.kind) * 16777619u;
  h = (h ^ (unsigned)k.id) * 16777619u;
  h = (h ^ (unsigned)k.sub) * 16777619u;
  if (k.name) {
    for (const unsigned char *p = (const unsigned char *)k.name; *p; p++)
      h = (h ^ *p) * 16777619u;
  }
  return h;
}

int vo_key_eq(VoKey a, VoKey b) {
  if (a.kind != b.kind || a.id != b.id || a.sub != b.sub) return 0;
  if (a.name == b.name) return 1;
  return a.name && b.name && sp_streq(a.name, b.name);
}

static void vo_memo_rehash(VoMemo *m, int nbuckets) {
  free(m->head);
  m->nbuckets = nbuckets;
  m->head = sp_xmalloc(sizeof(int) * (size_t)nbuckets);
  for (int i = 0; i < nbuckets; i++) m->head[i] = -1;
  unsigned mask = (unsigned)(nbuckets - 1);
  for (int i = 0; i < m->n; i++) {
    unsigned b = m->entries[i].hash & mask;
    m->entries[i].next = m->head[b];
    m->head[b] = i;
  }
}

static int vo_memo_append_h(VoMemo *m, VoKey key, unsigned h, int depth, int levels, unsigned char state) {
  if (!m->entries) {
    m->entries = m->small;
    m->cap = VO_SMALL;
  }
  if (m->n >= m->cap) {
    int ncap = m->cap * 2;
    if (m->entries == m->small) {
      VoEntry *heap = sp_xmalloc(sizeof(VoEntry) * (size_t)ncap);
      memcpy(heap, m->small, sizeof(VoEntry) * (size_t)m->n);
      m->entries = heap;
    } else {
      m->entries = sp_xrealloc(m->entries, sizeof(VoEntry) * (size_t)ncap);
    }
    m->cap = ncap;
  }
  int idx = m->n++;
  m->entries[idx] = (VoEntry){ key, h, depth, levels, 0, state, -1 };
  if (m->head) {
    if (m->n * 2 >= m->nbuckets) {
      vo_memo_rehash(m, m->nbuckets * 2);
    } else {
      unsigned b = h & (unsigned)(m->nbuckets - 1);
      m->entries[idx].next = m->head[b];
      m->head[b] = idx;
    }
  } else if (m->n > 16) {
    vo_memo_rehash(m, 64);
  }
  return idx;
}

static int vo_memo_find_h(const VoMemo *m, VoKey key, unsigned h) {
  if (m->head) {
    unsigned b = h & (unsigned)(m->nbuckets - 1);
    for (int i = m->head[b]; i >= 0; i = m->entries[i].next)
      if (m->entries[i].hash == h && vo_key_eq(m->entries[i].key, key)) return i;
    return -1;
  }
  for (int i = 0; i < m->n; i++)
    if (m->entries[i].hash == h && vo_key_eq(m->entries[i].key, key)) return i;
  return -1;
}

void vo_memo_init_collect(VoMemo *m) {
  memset(m, 0, sizeof *m);
  m->entries = m->small;
  m->cap = VO_SMALL;
}

void vo_memo_init_pred(VoMemo *m, int max_depth, int absorb, int capped_val, int cycle_val) {
  memset(m, 0, sizeof *m);
  m->entries = m->small;
  m->cap = VO_SMALL;
  m->scc = m->scc_small;
  m->scc_cap = VO_SMALL;
  m->max_depth = max_depth;
  m->absorb = (unsigned char)(absorb ? 1 : 0);
  m->capped_val = (unsigned char)(capped_val ? 1 : 0);
  m->cycle_val = (unsigned char)(cycle_val ? 1 : 0);
  m->exact_cap = 1;
  m->cur_cyc_min = INT_MAX;
}

void vo_memo_free(VoMemo *m) {
  if (m->entries && m->entries != m->small) free(m->entries);
  if (m->scc && m->scc != m->scc_small) free(m->scc);
  free(m->head);
  m->entries = NULL;
  m->scc = NULL;
  m->head = NULL;
  m->n = m->cap = m->nbuckets = m->scc_n = m->scc_cap = 0;
}

static void vo_scc_push(VoMemo *m, int slot, unsigned char prev_state, int prev_depth, int prev_sub, int prev_stack_idx) {
  if (!m->scc) {
    m->scc = m->scc_small;
    m->scc_cap = VO_SMALL;
  }
  if (m->scc_n >= m->scc_cap) {
    int ncap = m->scc_cap * 2;
    if (m->scc == m->scc_small) {
      VoSccUndo *heap = sp_xmalloc(sizeof(VoSccUndo) * (size_t)ncap);
      memcpy(heap, m->scc_small, sizeof(VoSccUndo) * (size_t)m->scc_n);
      m->scc = heap;
    } else {
      m->scc = sp_xrealloc(m->scc, sizeof(VoSccUndo) * (size_t)ncap);
    }
    m->scc_cap = ncap;
  }
  m->scc[m->scc_n++] = (VoSccUndo){ slot, prev_state, prev_depth, prev_sub, prev_stack_idx };
}

int vo_seen_2d_h(VoMemo *m, VoKey key, unsigned h, int depth, int levels) {
  int dom = -1;
  if (m->head) {
    unsigned b = h & (unsigned)(m->nbuckets - 1);
    for (int i = m->head[b]; i >= 0; i = m->entries[i].next) {
      VoEntry *e = &m->entries[i];
      if (e->hash != h || !vo_key_eq(e->key, key)) continue;
      if (e->depth <= depth && e->levels <= levels) return 1;
      if (dom < 0 && depth <= e->depth && levels <= e->levels) dom = i;
    }
  } else {
    for (int i = 0; i < m->n; i++) {
      VoEntry *e = &m->entries[i];
      if (e->hash != h || !vo_key_eq(e->key, key)) continue;
      if (e->depth <= depth && e->levels <= levels) return 1;
      if (dom < 0 && depth <= e->depth && levels <= e->levels) dom = i;
    }
  }
  if (dom >= 0) {
    m->entries[dom].depth = depth;
    m->entries[dom].levels = levels;
    return 0;
  }
  (void)vo_memo_append_h(m, key, h, depth, levels, VOS_NONE);
  return 0;
}

int vo_seen_2d(VoMemo *m, VoKey key, int depth, int levels) {
  return vo_seen_2d_h(m, key, vo_key_hash(key), depth, levels);
}

void vo_pred_note_cap(VoMemo *m) {
  m->cur_hit_cap = 1;
}

VoProbe vo_pred_enter(VoMemo *m, VoKey key, int depth, VoFrame *fr) {
  if (depth > m->max_depth) {
    m->cur_hit_cap = 1;
    if (depth > m->cur_max_depth) m->cur_max_depth = depth;
    return m->capped_val ? VOR_TRUE : VOR_FALSE;
  }
  unsigned h = vo_key_hash(key);
  int slot = vo_memo_find_h(m, key, h);
  if (slot >= 0) {
    VoEntry *e = &m->entries[slot];
    if (e->state == VOS_ACTIVE) {
      if (e->stack_idx < m->cur_cyc_min) m->cur_cyc_min = e->stack_idx;
      if (depth > m->cur_max_depth) m->cur_max_depth = depth;
      return m->cycle_val ? VOR_TRUE : VOR_FALSE;
    }
    if (e->state == VOS_PENDING && e->stack_idx < m->active_depth) {
      if (!m->exact_cap || depth + e->levels <= m->max_depth) {
        if (e->stack_idx < m->cur_cyc_min) m->cur_cyc_min = e->stack_idx;
        if (depth + e->levels > m->cur_max_depth) m->cur_max_depth = depth + e->levels;
        return m->absorb ? VOR_FALSE : VOR_TRUE;
      }
    } else if (e->state == VOS_PENDING_CAPPED && e->stack_idx < m->active_depth) {
      if (depth >= e->depth && m->cycle_val == m->capped_val) {
        if (e->stack_idx < m->cur_cyc_min) m->cur_cyc_min = e->stack_idx;
        m->cur_hit_cap = 1;
        if (depth + e->levels > m->cur_max_depth) m->cur_max_depth = depth + e->levels;
        return m->absorb ? VOR_FALSE : VOR_TRUE;
      }
    } else if (e->state == VOS_FALSE_CAPPED || e->state == VOS_TRUE_CAPPED) {
      if (depth >= e->depth && (m->cycle_val == m->capped_val || m->active_depth == 0)) {
        m->cur_hit_cap = 1;
        if (depth + e->levels > m->cur_max_depth) m->cur_max_depth = depth + e->levels;
        return e->state == VOS_TRUE_CAPPED ? VOR_TRUE : VOR_FALSE;
      }
    } else if (e->state == VOS_FALSE_COMPLETE || e->state == VOS_TRUE_COMPLETE) {
      if (!m->exact_cap || depth + e->levels <= m->max_depth) {
        if (depth + e->levels > m->cur_max_depth) m->cur_max_depth = depth + e->levels;
        return e->state == VOS_TRUE_COMPLETE ? VOR_TRUE : VOR_FALSE;
      }
    }
  } else {
    slot = vo_memo_append_h(m, key, h, depth, 0, VOS_NONE);
  }
  VoEntry *e = &m->entries[slot];
  fr->slot = slot;
  fr->depth = depth;
  fr->stack_idx = m->active_depth++;
  fr->scc_base = m->scc_n;
  fr->saved_cyc_min = m->cur_cyc_min;
  fr->saved_hit_cap = m->cur_hit_cap;
  fr->saved_max_depth = m->cur_max_depth;
  fr->prev_state = e->state;
  fr->prev_depth = e->depth;
  fr->prev_sub = e->levels;
  fr->prev_stack_idx = e->stack_idx;
  e->state = VOS_ACTIVE;
  e->stack_idx = fr->stack_idx;
  m->cur_cyc_min = INT_MAX;
  m->cur_hit_cap = 0;
  m->cur_max_depth = depth;
  return VOR_EXPLORE;
}

int vo_pred_leave(VoMemo *m, const VoFrame *fr, int result) {
  int res = result ? 1 : 0;
  m->active_depth--;
  VoEntry *e = &m->entries[fr->slot];
  int cyc_min = m->cur_cyc_min;
  int hit_cap = m->cur_hit_cap;
  int max_d = m->cur_max_depth;
  int sub_h = max_d > fr->depth ? max_d - fr->depth : 0;
  int cyc_dep = cyc_min < fr->stack_idx;
  int cyc_matters = cyc_dep && (res != m->absorb || m->cycle_val == m->absorb);
  int cap_matters = hit_cap && (res != m->absorb || m->capped_val == m->absorb);

  if (!m->exact_cap && cyc_matters && res != m->absorb) {
    /* Non-absorbing answer leaned on an active ancestor back-edge: keep it as
       VOS_PENDING while that ancestor stays active so dense cyclic SCCs stay
       O(V+E) instead of re-exploring every permutation. Re-anchor any nested
       pending entries that leaned on this frame to our active ancestor, and
       always record a LIFO undo entry above the caller's scc_base (including
       re-entries at shallower depth) so unwind/re-anchor never misses it. */
    for (int i = fr->scc_base; i < m->scc_n; i++) {
      VoEntry *u = &m->entries[m->scc[i].slot];
      if ((u->state == VOS_PENDING || u->state == VOS_PENDING_CAPPED) && u->stack_idx >= fr->stack_idx) {
        u->stack_idx = cyc_min;
        if (cap_matters) u->state = VOS_PENDING_CAPPED;
      }
    }
    vo_scc_push(m, fr->slot, fr->prev_state, fr->prev_depth, fr->prev_sub, fr->prev_stack_idx);
    e->state = cap_matters ? VOS_PENDING_CAPPED : VOS_PENDING;
    e->depth = fr->depth;
    e->levels = sub_h;
    e->stack_idx = cyc_min;
  } else {
    /* SCC root (!cyc_dep), absorbing answer, exact_cap mode, or absorbing
       cycle dependency: resolve all pending entries pushed inside this frame. */
    int commit_scc = (!cyc_matters && !cap_matters && !m->exact_cap && res != m->absorb);
    unsigned char cstate = res ? VOS_TRUE_COMPLETE : VOS_FALSE_COMPLETE;
    while (m->scc_n > fr->scc_base) {
      VoSccUndo u = m->scc[--m->scc_n];
      VoEntry *ue = &m->entries[u.slot];
      if (ue->state == VOS_PENDING || ue->state == VOS_PENDING_CAPPED) {
        if (commit_scc && ue->state == VOS_PENDING) {
          ue->state = cstate;
        } else {
          ue->state = u.prev_state;
          ue->depth = u.prev_depth;
          ue->levels = u.prev_sub;
          ue->stack_idx = u.prev_stack_idx;
        }
      }
    }
    if (cyc_matters) {
      e->state = fr->prev_state;
      e->depth = fr->prev_depth;
      e->levels = fr->prev_sub;
      e->stack_idx = fr->prev_stack_idx;
    } else if ((fr->prev_state == VOS_FALSE_COMPLETE || fr->prev_state == VOS_TRUE_COMPLETE) && cap_matters) {
      /* Preserve previously proven complete entry rather than downgrading. */
      e->state = fr->prev_state;
      e->depth = fr->prev_depth;
      e->levels = fr->prev_sub;
      e->stack_idx = fr->prev_stack_idx;
    } else {
      e->state = res ? (cap_matters ? VOS_TRUE_CAPPED : VOS_TRUE_COMPLETE)
                     : (cap_matters ? VOS_FALSE_CAPPED : VOS_FALSE_COMPLETE);
      e->depth = fr->depth;
      e->levels = sub_h;
    }
  }

  m->cur_cyc_min = fr->saved_cyc_min;
  if (cyc_matters && cyc_min < m->cur_cyc_min) m->cur_cyc_min = cyc_min;
  m->cur_hit_cap = fr->saved_hit_cap || cap_matters;
  m->cur_max_depth = fr->saved_max_depth;
  if (max_d > m->cur_max_depth) m->cur_max_depth = max_d;
  return res;
}

/* ---- Part B: Flag-driven backwards value-origin walker ---- */

struct VoWalk {
  Compiler *c;
  const VoConfig *cfg;
  VoMemo memo;
  void *ud;
};

VoMemo *vo_walk_memo(VoWalk *w) { return &w->memo; }

int vo_special_none(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)leaf; (void)depth; (void)ud;
  return 0;
}

int vo_special_gave_up(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)depth; (void)ud;
  return leaf->kind == VPK_GAVE_UP ? 1 : 0;
}

int vo_special_nil(VoWalk *w, const VpLeaf *leaf, int depth, void *ud) {
  (void)w; (void)depth; (void)ud;
  return leaf->kind == VPK_NIL ? 1 : 0;
}

static int vo_is_vp_container(NodeKind k) {
  switch (k) {
  case NK_ParenthesesNode: case NK_StatementsNode: case NK_ElseNode:
  case NK_IfNode: case NK_UnlessNode: case NK_CaseNode: case NK_CaseMatchNode:
  case NK_BeginNode: case NK_RescueModifierNode: case NK_AndNode: case NK_OrNode:
    return 1;
  default:
    return 0;
  }
}

typedef struct {
  VoWalk *w;
  int depth;
  int res;
  int hit_absorb;
} VoVpCtx;

static int vo_vp_leaf_cb(const VpLeaf *leaf, void *ud) {
  VoVpCtx *ctx = ud;
  VoWalk *w = ctx->w;
  const VoConfig *cfg = w->cfg;
  if (leaf->kind != VPK_EXPR) {
    if (cfg->on_vp_special) {
      int r = cfg->on_vp_special(w, leaf, ctx->depth, w->ud);
      if (cfg->is_pred && r == cfg->absorb) { ctx->res = r; ctx->hit_absorb = 1; return 1; }
      return 0;
    }
    if (leaf->kind == VPK_GAVE_UP) {
      if (cfg->is_pred) {
        vo_pred_note_cap(&w->memo);
        if (cfg->capped_val == cfg->absorb) { ctx->res = cfg->capped_val; ctx->hit_absorb = 1; return 1; }
      } else {
        (void)vo_walk_node(w, leaf->node, ctx->depth + 1);
      }
    }
    return 0;
  }
  int r = vo_walk_node(w, leaf->node, ctx->depth + 1);
  if (cfg->is_pred && r == cfg->absorb) {
    ctx->res = r;
    ctx->hit_absorb = 1;
    return 1;
  }
  return 0;
}

int vo_walk_local(VoWalk *w, Scope *sc, const char *name, int depth) {
  Compiler *c = w->c;
  const NodeTable *nt = c->nt;
  const VoConfig *cfg = w->cfg;
  int def_res = cfg->is_pred ? !cfg->absorb : 0;
  if (!sc || !name) return def_res;
  int si = (int)(sc - c->scopes);
  VoKey key = vo_key_local(si, name);
  VoFrame fr;
  if (cfg->is_pred) {
    VoProbe pr = vo_pred_enter(&w->memo, key, depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
  } else {
    if (depth > cfg->max_depth) return 0;
    if (vo_seen(&w->memo, key, depth)) return 0;
  }
  int res = def_res;
  for (int wi = comp_lvw_first_valued(c, si, name); wi >= 0; wi = comp_lvw_next_valued(c, wi, si, name)) {
    NodeKind wk = nt_kind(nt, wi);
    if (wk == NK_LocalVariableOperatorWriteNode) {
      if (cfg->flags & VO_LOCAL_BAIL_OP) {
        res = cfg->is_pred ? cfg->absorb : 0;
        if (cfg->is_pred) break;
      }
      continue;
    }
    if ((cfg->flags & VO_LOCAL_PLAIN_ONLY) && wk != NK_LocalVariableWriteNode) continue;
    if (wk != NK_LocalVariableWriteNode && wk != NK_LocalVariableOrWriteNode &&
        wk != NK_LocalVariableAndWriteNode) continue;
    int val = nt_ref(nt, wi, "value");
    if (val < 0) continue;
    int r = vo_walk_node(w, val, depth + 1);
    if (cfg->is_pred && r == cfg->absorb) { res = r; break; }
  }
  return cfg->is_pred ? vo_pred_leave(&w->memo, &fr, res) : 0;
}

static int vo_walk_node_keyed(VoWalk *w, int node, int sub, int depth) {
  Compiler *c = w->c;
  const NodeTable *nt = c->nt;
  const VoConfig *cfg = w->cfg;
  int def_res = cfg->is_pred ? !cfg->absorb : 0;
  if (node < 0 || node >= nt->count) return def_res;
  VoKey key = sub ? vo_key_node_sub(node, sub) : vo_key_node(node);
  VoFrame fr;
  if (cfg->is_pred) {
    VoProbe pr = vo_pred_enter(&w->memo, key, depth, &fr);
    if (pr != VOR_EXPLORE) return (int)pr;
  } else {
    if (depth > cfg->max_depth) return 0;
    if (vo_seen(&w->memo, key, depth)) return 0;
  }

  int res = def_res;
  if (cfg->on_node) {
    VoAction act = cfg->on_node(w, node, depth, w->ud);
    if (act != VO_CONT) {
      res = (int)act;
      return cfg->is_pred ? vo_pred_leave(&w->memo, &fr, res) : res;
    }
  }

  NodeKind k = nt_kind(nt, node);
  if ((cfg->flags & VO_FOLLOW_VP) &&
      (vo_is_vp_container(k) || ((cfg->flags & VO_VP_FOLLOW_RETURN) && k == NK_ReturnNode))) {
    unsigned vp_flags = VPS_ALL;
    if (cfg->flags & VO_VP_AND_LEFT) vp_flags |= VP_AND_LEFT;
    if (cfg->flags & VO_VP_BEGIN_BOTH) vp_flags |= VP_BEGIN_BOTH;
    if (cfg->flags & VO_VP_FOLLOW_RETURN) vp_flags |= VP_FOLLOW_RETURN;
    VoVpCtx ctx = { w, depth, def_res, 0 };
    for_each_value_position(nt, node, vp_flags, vo_vp_leaf_cb, &ctx);
    res = ctx.hit_absorb ? ctx.res : def_res;
  } else if ((cfg->flags & VO_FOLLOW_WRITES) &&
             (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode ||
              k == NK_GlobalVariableWriteNode || k == NK_ClassVariableWriteNode ||
              k == NK_ConstantWriteNode)) {
    res = vo_walk_node(w, nt_ref(nt, node, "value"), depth + 1);
  } else if ((cfg->flags & VO_FOLLOW_LOCALS) && k == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, node);
    res = vo_walk_local(w, sc, nt_str(nt, node, "name"), depth);
  } else if ((cfg->flags & VO_FOLLOW_CALLS) && k == NK_CallNode) {
    int targets[CPT_MAX];
    int ntgt = cplan_targets(c, node, targets, CPT_MAX);
    if (ntgt < 0) {
      if (cfg->is_pred) {
        vo_pred_note_cap(&w->memo);
        if (cfg->capped_val == cfg->absorb) res = cfg->capped_val;
      }
    }
    for (int t = 0; t < ntgt; t++) {
      int mi = targets[t];
      if (mi < 0 || mi >= c->nscopes) continue;
      int leaves[64];
      int nl = (cfg->flags & VO_CALLS_NIL_OK)
                 ? method_value_leaves_or_nil(c, mi, leaves, 64)
                 : method_value_leaves(c, mi, leaves, 64);
      if (nl < 0) {
        if (cfg->is_pred) {
          vo_pred_note_cap(&w->memo);
          if (cfg->capped_val == cfg->absorb) { res = cfg->capped_val; break; }
        }
        continue;
      }
      int stop = 0;
      for (int li = 0; li < nl; li++) {
        int r = vo_walk_node(w, leaves[li], depth + 1);
        if (cfg->is_pred && r == cfg->absorb) { res = r; stop = 1; break; }
      }
      if (stop) break;
    }
  }

  return cfg->is_pred ? vo_pred_leave(&w->memo, &fr, res) : res;
}

int vo_walk_node(VoWalk *w, int node, int depth) {
  return vo_walk_node_keyed(w, node, 0, depth);
}

int vo_walk_run(Compiler *c, const VoConfig *cfg, int root, void *ud) {
  VoWalk w;
  w.c = c;
  w.cfg = cfg;
  w.ud = ud;
  if (cfg->is_pred) {
    vo_memo_init_pred(&w.memo, cfg->max_depth, cfg->absorb, cfg->capped_val, cfg->cycle_val);
    w.memo.exact_cap = (unsigned char)(cfg->exact_cap ? 1 : 0);
  } else {
    vo_memo_init_collect(&w.memo);
  }
  int r = vo_walk_node(&w, root, 0);
  vo_memo_free(&w.memo);
  return r;
}

/* ---- Unit self-test (--check-value-origin) ---- */

typedef struct {
  int n;
  int deg[64];
  int edge[64][16];
  int witness[64];
  int visits;
} TestGraph;

static int tg_pred_walk(const TestGraph *g, VoMemo *m, int u, int depth) {
  VoFrame fr;
  VoProbe pr = vo_pred_enter(m, vo_key_node(u), depth, &fr);
  if (pr != VOR_EXPLORE) return (int)pr;
  ((TestGraph *)g)->visits++;
  int res = !m->absorb;
  if (g->witness[u]) {
    res = m->absorb;
  } else {
    for (int i = 0; i < g->deg[u]; i++) {
      int r = tg_pred_walk(g, m, g->edge[u][i], depth + 1);
      if (r == m->absorb) { res = r; break; }
    }
  }
  return vo_pred_leave(m, &fr, res);
}

static void tg_collect_walk(const TestGraph *g, VoMemo *m, int u, int depth, int max_depth) {
  if (depth > max_depth) return;
  if (vo_seen(m, vo_key_node(u), depth)) return;
  ((TestGraph *)g)->visits++;
  for (int i = 0; i < g->deg[u]; i++)
    tg_collect_walk(g, m, g->edge[u][i], depth + 1, max_depth);
}

#define VO_ASSERT(cond, msg) do { \
  if (!(cond)) { fprintf(stderr, "value-origin-check FAIL: %s\n", (msg)); return 1; } \
} while (0)

int value_origin_check(void) {
  /* 1. 1D dominance + zero-init collect + lazy hash promotion past VO_SMALL */
  {
    VoMemo m = {0};
    VO_ASSERT(!vo_seen(&m, vo_key_node(10), 5), "1d first visit");
    VO_ASSERT(vo_seen(&m, vo_key_node(10), 5), "1d same depth skipped");
    VO_ASSERT(vo_seen(&m, vo_key_node(10), 7), "1d deeper skipped");
    VO_ASSERT(!vo_seen(&m, vo_key_node(10), 3), "1d shallower re-explored");
    VO_ASSERT(vo_seen(&m, vo_key_node(10), 4), "1d tightened bound skips depth 4");
    /* Promote past VO_SMALL (32) with mixed key kinds and string-valued keys */
    char buf1[16] = "foo", buf2[16] = "foo";
    VO_ASSERT(!vo_seen(&m, vo_key_local(1, buf1), 2), "string key first");
    VO_ASSERT(vo_seen(&m, vo_key_local(1, buf2), 3), "string key value-equality");
    VO_ASSERT(!vo_seen(&m, vo_key_local(2, buf2), 3), "different scope distinct");
    for (int i = 0; i < 64; i++)
      VO_ASSERT(!vo_seen(&m, vo_key_node(100 + i), 2), "promote past small");
    VO_ASSERT(m.head != NULL, "hash index built past 16");
    VO_ASSERT(m.entries != m.small, "heap promoted past VO_SMALL");
    VO_ASSERT(vo_seen(&m, vo_key_local(1, buf2), 2), "string key after rehash");
    vo_memo_free(&m);
  }

  /* 2. 2D Pareto dominance */
  {
    VoMemo m;
    vo_memo_init_collect(&m);
    VO_ASSERT(!vo_seen_2d(&m, vo_key_call(7), 4, 2), "2d (4,2) first");
    VO_ASSERT(!vo_seen_2d(&m, vo_key_call(7), 2, 4), "2d (2,4) incomparable");
    VO_ASSERT(vo_seen_2d(&m, vo_key_call(7), 5, 3), "2d (5,3) dominated by (4,2)");
    VO_ASSERT(vo_seen_2d(&m, vo_key_call(7), 3, 5), "2d (3,5) dominated by (2,4)");
    VO_ASSERT(!vo_seen_2d(&m, vo_key_call(7), 1, 1), "2d (1,1) dominates earlier");
    VO_ASSERT(vo_seen_2d(&m, vo_key_call(7), 2, 2), "2d (2,2) dominated by (1,1)");
    vo_memo_free(&m);
  }

  /* 3. Complete-vs-capped invariance: deeper path hits cap first, shorter path
        re-explores and discovers deeper witness (absorb=1, capped=0, cycle=0). */
  {
    TestGraph g = {0};
    /* 0 -> 1 -> 2 -> 3 (long path: 3 at depth 3 == max_depth -> child 4 caps)
       0 -> 3           (short path: 3 at depth 1 -> child 4 at depth 2 -> witness!) */
    g.deg[0] = 2; g.edge[0][0] = 1; g.edge[0][1] = 3;
    g.deg[1] = 1; g.edge[1][0] = 2;
    g.deg[2] = 1; g.edge[2][0] = 3;
    g.deg[3] = 1; g.edge[3][0] = 4;
    g.witness[4] = 1;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 0, 0);
    int r = tg_pred_walk(&g, &m, 0, 0);
    VO_ASSERT(r == 1, "shorter path must re-explore capped node and find witness");
    vo_memo_free(&m);
  }

  /* 4. Conservative-cap invariance (arr_box_other_form: absorb=1, capped=1, cycle=1):
        deeper path hits cap -> TRUE_CAPPED; shorter path re-explores -> FALSE_COMPLETE! */
  {
    TestGraph g = {0};
    /* Node 3 -> 4 (no witness). Path at depth 3 caps (returns 1).
       Direct query at depth 1 re-explores 3 -> 4 (depth 2 <= 3) -> proves 0! */
    g.deg[3] = 1; g.edge[3][0] = 4;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 1, 1);
    VO_ASSERT(tg_pred_walk(&g, &m, 3, 3) == 1, "depth-3 visit caps to 1");
    VO_ASSERT(tg_pred_walk(&g, &m, 3, 1) == 0, "shallower visit re-explores TRUE_CAPPED and proves 0");
    vo_memo_free(&m);
  }

  /* 5. Tarjan SCC cycle non-poisoning:
        A(0) -> B(1) -> A(0), and A(0) -> W(2) [witness].
        Start at A: enters B, B hits active A (returns 0), B MUST NOT cache
        FALSE_COMPLETE; then A visits W (returns 1). Later external C(3) -> B(1)
        must discover B -> A -> W and return 1! */
  {
    TestGraph g = {0};
    g.deg[0] = 2; g.edge[0][0] = 1; g.edge[0][1] = 2;
    g.deg[1] = 1; g.edge[1][0] = 0;
    g.witness[2] = 1;
    g.deg[3] = 1; g.edge[3][0] = 1;
    VoMemo m;
    vo_memo_init_pred(&m, 8, 1, 0, 0);
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "SCC root A finds witness");
    VO_ASSERT(tg_pred_walk(&g, &m, 3, 0) == 1, "external C -> B must not see poisoned FALSE from cycle");
    vo_memo_free(&m);
  }

  /* 6. Exact sub_height parity:
        Subtree 1 -> 2 -> 3 (height 2, no witness). Proved FALSE_COMPLETE at
        depth 0 (max_depth = 3). Reused at depth 1 (1+2 <= 3), NOT falsely
        reused as 0 at depth 2 (2+2 > 3) under capped_val=1. */
  {
    TestGraph g = {0};
    g.deg[1] = 1; g.edge[1][0] = 2;
    g.deg[2] = 1; g.edge[2][0] = 3;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 1, 1);
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 0) == 0, "subtree 1 proven 0 at depth 0");
    int v0 = g.visits;
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 1) == 0 && g.visits == v0, "depth 1 reuses complete entry (1+2<=3)");
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 2) == 1, "depth 2 re-explores and caps (2+2>3)");
    vo_memo_free(&m);
  }

  /* 7. 30-layer diamond DAG stays O(N) in both collect and predicate modes */
  {
    TestGraph g = {0};
    int N = 30;
    for (int i = 0; i < N; i++) {
      g.deg[i] = 2; g.edge[i][0] = i + 1; g.edge[i][1] = i + 1;
    }
    VoMemo mc, mp;
    vo_memo_init_collect(&mc);
    tg_collect_walk(&g, &mc, 0, 0, N);
    VO_ASSERT(g.visits == N + 1, "collect diamond visits O(N)");
    vo_memo_free(&mc);

    g.visits = 0;
    vo_memo_init_pred(&mp, N, 1, 0, 0);
    VO_ASSERT(tg_pred_walk(&g, &mp, 0, 0) == 0, "pred diamond returns 0");
    VO_ASSERT(g.visits == N + 1, "pred diamond visits O(N)");
    vo_memo_free(&mp);
  }

  /* 8. Cached-child height propagation + same-depth helper frame parity */
  {
    TestGraph g = {0};
    /* P1(0) -> C(2) -> L(3), P2(1) -> C(2) -> L(3). C has height 1, P2 has height 2. */
    g.deg[0] = 1; g.edge[0][0] = 2;
    g.deg[1] = 1; g.edge[1][0] = 2;
    g.deg[2] = 1; g.edge[2][0] = 3;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 1, 1);
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 0, "P1 caches C(height=1)");
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 0) == 0, "P2 hits cached C and must record height=2");
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 2) == 1, "P2 at depth 2 must cap (2+2>3), not reuse height=1");
    vo_memo_free(&m);

    /* Same-depth helper frame (VOK_METHOD at depth inside VOK_NODE at depth)
       calling a leaf at depth+1 must record height=1, not 2. */
    vo_memo_init_pred(&m, 2, 1, 1, 1);
    VoFrame fn, fm, fl;
    VO_ASSERT(vo_pred_enter(&m, vo_key_node(10), 0, &fn) == VOR_EXPLORE, "enter outer node");
    VO_ASSERT(vo_pred_enter(&m, vo_key_method(20), 0, &fm) == VOR_EXPLORE, "enter same-depth helper");
    VO_ASSERT(vo_pred_enter(&m, vo_key_node(30), 1, &fl) == VOR_EXPLORE, "enter child leaf");
    VO_ASSERT(vo_pred_leave(&m, &fl, 0) == 0, "leave leaf");
    VO_ASSERT(vo_pred_leave(&m, &fm, 0) == 0, "leave helper");
    VO_ASSERT(vo_pred_leave(&m, &fn, 0) == 0, "leave outer");
    VO_ASSERT(vo_pred_enter(&m, vo_key_node(10), 1, &fn) == VOR_FALSE, "reuses height=1 at depth 1 (1+1<=2)");
    vo_memo_free(&m);
  }

  /* 9. Active-path vs capped reuse when cycle_val != capped_val:
        A(0) -> B(1) -> A(0), max_depth=3, absorb=1, cycle_val=0, capped_val=1.
        Query B at depth 2 -> TRUE_CAPPED. Query A at depth 1 -> B sees active A
        at depth 3 before capping, so A must return 0, not reuse B's cap. */
  {
    TestGraph g = {0};
    g.deg[0] = 1; g.edge[0][0] = 1;
    g.deg[1] = 1; g.edge[1][0] = 0;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 1, 0);
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 2) == 1, "B at depth 2 caps to 1");
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 1) == 0, "A at depth 1 hits active cycle before cap -> 0");
    vo_memo_free(&m);
  }

  /* 10. Absorbing cycle answer must not be cached as depth-independent complete:
         A(0) -> B(1) -> A(0), max_depth=2, absorb=1, cycle_val=1, capped_val=0.
         Query A at depth 0 -> B sees active A (1). Query B at depth 1 ->
         B -> A -> B reaches depth 3 > 2 and caps to 0. */
  {
    TestGraph g = {0};
    g.deg[0] = 1; g.edge[0][0] = 1;
    g.deg[1] = 1; g.edge[1][0] = 0;
    VoMemo m;
    vo_memo_init_pred(&m, 2, 1, 0, 1);
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "A at depth 0 hits cycle -> 1");
    VO_ASSERT(tg_pred_walk(&g, &m, 1, 1) == 0, "B at depth 1 caps before cycle -> 0");
    vo_memo_free(&m);
  }

  /* 11. Dense K10 cyclic SCC stays O(V) (no factorial re-exploration) and
         commits all members when !exact_cap. */
  {
    TestGraph g = {0};
    int N = 10;
    for (int i = 0; i < N; i++)
      for (int j = 0; j < N; j++)
        if (i != j) g.edge[i][g.deg[i]++] = j;
    VoMemo m;
    vo_memo_init_pred(&m, 12, 0, 0, 1);
    m.exact_cap = 0;
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "K10 universal returns 1");
    VO_ASSERT(g.visits == N, "K10 visits each vertex once");
    VO_ASSERT(tg_pred_walk(&g, &m, 5, 0) == 1 && g.visits == N, "K10 sibling reuses committed SCC");
    vo_memo_free(&m);
  }

  /* 12. Nested SCC re-anchoring prevents poisoning a sibling branch:
         0 -> 1, 4, 5[witness]; 1 -> 2; 2 -> 3, 0; 3 -> 2; 4 -> 3.
         After 2 pops to 0, 3's lowlink must be re-anchored from 2 to 0 so
         4 -> 3 does not falsely mark 4 complete before 0 sees witness 5. */
  {
    TestGraph g = {0};
    g.deg[0] = 3; g.edge[0][0] = 1; g.edge[0][1] = 4; g.edge[0][2] = 5;
    g.deg[1] = 1; g.edge[1][0] = 2;
    g.deg[2] = 2; g.edge[2][0] = 3; g.edge[2][1] = 0;
    g.deg[3] = 1; g.edge[3][0] = 2;
    g.deg[4] = 1; g.edge[4][0] = 3;
    g.witness[5] = 1;
    VoMemo m;
    vo_memo_init_pred(&m, 12, 1, 0, 0);
    m.exact_cap = 0;
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "nested SCC root finds witness");
    VO_ASSERT(tg_pred_walk(&g, &m, 4, 0) == 1, "sibling 4 must not be poisoned by nested SCC");
    VO_ASSERT(tg_pred_walk(&g, &m, 3, 0) == 1, "inner node 3 must not be poisoned");
    vo_memo_free(&m);

    vo_memo_init_pred(&m, 12, 0, 0, 1);
    m.exact_cap = 0;
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 0, "universal nested SCC root finds witness");
    VO_ASSERT(tg_pred_walk(&g, &m, 4, 0) == 0, "universal sibling 4 must not be poisoned");
    VO_ASSERT(tg_pred_walk(&g, &m, 3, 0) == 0, "universal inner node 3 must not be poisoned");
    vo_memo_free(&m);
  }

  /* 13. VOS_PENDING_CAPPED must re-explore at shallower depth:
         0 -> 1, 2; 1 -> 2; 2 -> 0, 3; 3 -> 4[witness], max_depth=3.
         First visit 0->1->2->3 caps at 4 (2 becomes PENDING_CAPPED at depth 2);
         shortcut 0->2 arrives at depth 1 and discovers witness 4. */
  {
    TestGraph g = {0};
    g.deg[0] = 2; g.edge[0][0] = 1; g.edge[0][1] = 2;
    g.deg[1] = 1; g.edge[1][0] = 2;
    g.deg[2] = 2; g.edge[2][0] = 0; g.edge[2][1] = 3;
    g.deg[3] = 1; g.edge[3][0] = 4;
    g.witness[4] = 1;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 0, 0);
    m.exact_cap = 0;
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "shorter path re-explores VOS_PENDING_CAPPED and finds witness");
    vo_memo_free(&m);
  }

  /* 14. Re-entered VOS_PENDING_CAPPED at shallower depth must push a fresh undo
         record above the caller's scc_base so re-anchoring does not leave a
         stale stack_idx that poisons a later sibling:
         0->[1,2,6,8[witness]], 1->[7], 7->[3], 3->[2,4], 2->[3,4,0],
         4->[5], 5->[9], 6->[3], max_depth=5. */
  {
    TestGraph g = {0};
    g.deg[0] = 4; g.edge[0][0] = 1; g.edge[0][1] = 2; g.edge[0][2] = 6; g.edge[0][3] = 8;
    g.deg[1] = 1; g.edge[1][0] = 7;
    g.deg[7] = 1; g.edge[7][0] = 3;
    g.deg[3] = 2; g.edge[3][0] = 2; g.edge[3][1] = 4;
    g.deg[2] = 3; g.edge[2][0] = 3; g.edge[2][1] = 4; g.edge[2][2] = 0;
    g.deg[4] = 1; g.edge[4][0] = 5;
    g.deg[5] = 1; g.edge[5][0] = 9;
    g.deg[6] = 1; g.edge[6][0] = 3;
    g.witness[8] = 1;
    VoMemo m;
    vo_memo_init_pred(&m, 5, 1, 0, 0);
    m.exact_cap = 0;
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "root 0 finds witness 8");
    VO_ASSERT(tg_pred_walk(&g, &m, 6, 0) == 1, "sibling 6 must not be poisoned by re-entered pending node 3");
    vo_memo_free(&m);
  }

  /* 15. exact_cap == 1 multi-ancestor back-edge parity:
         0->[1,2], 1->[2,3], 2->[1,0], 3->[4], max_depth=3, absorb=1,
         capped_val=1, cycle_val=0. Path 0->2->1->3->4 hits depth 4 > 3. */
  {
    TestGraph g = {0};
    g.deg[0] = 2; g.edge[0][0] = 1; g.edge[0][1] = 2;
    g.deg[1] = 2; g.edge[1][0] = 2; g.edge[1][1] = 3;
    g.deg[2] = 2; g.edge[2][0] = 1; g.edge[2][1] = 0;
    g.deg[3] = 1; g.edge[3][0] = 4;
    VoMemo m;
    vo_memo_init_pred(&m, 3, 1, 1, 0);
    VO_ASSERT(tg_pred_walk(&g, &m, 0, 0) == 1, "exact_cap=1 must cap along 0->2->1->3->4");
    vo_memo_free(&m);
  }

  return 0;
}
