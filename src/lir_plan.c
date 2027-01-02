/* lir_plan.c -- value placement, physical C temp allocation, GC root frame
   planning with late frame_block placement, and an independent forward/backward
   plan checker (#20000).

   Compiler-free: links standalone with lir.o + sp_buf.o + sp_xalloc.o. */
#include "lir_internal.h"

#include <stdlib.h>
#include <string.h>

/* ---- planner ----
   A holder is a method local by index [0..fn->nlocals), or a kept SSA value
   by index [fn->nlocals..fn->nlocals + fn->nvalues) during planning (and by
   physical home [fn->nlocals..fn->nlocals + plan->nhomes) in LirPlan). */

typedef struct {
  int holder, block, at, read_at;
  unsigned char writes;
} LirTouch;

typedef struct {
  const LirFunc *fn;
  LirPlan *plan;
  int *order, norder;
  int *nreads;               /* by value: printed readers */
  int *read_block, *read_at; /* by value: reader block (-2 if several) and last step */
  unsigned char *on_edge;    /* by value: passed as a block-parameter edge arg */
  unsigned char *nesting;    /* by value: inline expression nesting depth */
  unsigned char *placed;     /* by block: already processed */
  unsigned char *passed;     /* by value: pointer passed to a collecting call */
  int *next_store, *store_block;   /* by local: next store below current step */
  int next_collect, collect_block; /* next collecting step below current step */
  LirTouch *touches;
  int ntouches, cap_touches;
  unsigned char *rooted;     /* by holder */
} LirPlanner;

static void lir_touch(LirPlanner *pn, int holder, int block, int at, int read_at, int writes) {
  int type = holder < pn->fn->nlocals ? pn->fn->locals[holder].type : pn->fn->value_types[holder - pn->fn->nlocals];
  if (!lir_is_pointer(type)) return;
  pn->touches = lir_grow(pn->touches, pn->ntouches + 1, &pn->cap_touches, sizeof *pn->touches);
  pn->touches[pn->ntouches++] = (LirTouch){ holder, block, at, read_at, writes != 0 };
}

static void lir_note_reads(LirPlanner *pn, const int *list, int n, int block, int at, int nesting) {
  for (int i = 0; i < n; i++) {
    int v = list[i];
    if (!pn->nreads[v]++) { pn->read_block[v] = block; pn->read_at[v] = at; }
    else if (pn->read_block[v] != block) pn->read_block[v] = -2;
    else if (pn->read_at[v] < at) pn->read_at[v] = at;
    pn->nesting[v] = (unsigned char)nesting;
    lir_touch(pn, pn->fn->nlocals + v, block, at, at, 0);
  }
}

static int lir_moves_to_reader(const LirPlanner *pn, const LirStep *step, LirPlacing how, int b) {
  int v = step->value;
  if (pn->nreads[v] != 1 || pn->read_block[v] != b || pn->on_edge[v] || pn->nesting[v] >= LIR_MAX_NESTING) return 0;
  /* Do not defer a pointer nil-check past a collection: that would keep the
     pointer alive across the collection for a boolean that needs no root. */
  if (step->op == LIR_IS_NIL && pn->collect_block == b && pn->next_collect < pn->read_at[v]) return 0;
  /* `x = x + 1` reads before storing, so next_store == read_at is safe. */
  return how != LIR_READS_LOCAL || pn->store_block[step->u.local] != b || pn->next_store[step->u.local] >= pn->read_at[v];
}

static void lir_place_step(LirPlanner *pn, const LirStep *step, int b, int at) {
  const LirFunc *fn = pn->fn;
  LirPlacing how = lir_placing(fn, step);
  int v = step->value, printed_at = at, nesting = 0;
  if (v >= 0) {
    LirPlace place = LIR_HELD;
    if (!pn->nreads[v]) place = LIR_UNREAD;
    else if (how == LIR_COPIES || (how != LIR_STAYS && lir_moves_to_reader(pn, step, how, b))) place = LIR_INLINE;
    pn->plan->place[v] = (unsigned char)place;
    if (place == LIR_UNREAD && how != LIR_STAYS) return;
    if (place == LIR_HELD) lir_touch(pn, fn->nlocals + v, b, at, at, 1);
    if (place == LIR_INLINE && how != LIR_COPIES) { printed_at = pn->read_at[v]; nesting = pn->nesting[v] + 1; }
  }
  if (step->op == LIR_STORE) {
    pn->next_store[step->u.local] = at;
    pn->store_block[step->u.local] = b;
    lir_touch(pn, step->u.local, b, at, at, 1);
  }
  if (step->op == LIR_LOAD) {
    lir_touch(pn, step->u.local, b, at, printed_at, 0);
    if (pn->passed[v] && pn->plan->place[v] == LIR_INLINE) pn->rooted[step->u.local] = 1;
  }
  lir_note_reads(pn, lir_operands(fn, step), step->noperands, b, printed_at, nesting);
  if (!lir_collects(fn, step)) return;
  pn->next_collect = at;
  pn->collect_block = b;
  for (int i = 0; i < step->noperands; i++) {
    int arg = lir_operands(fn, step)[i];
    pn->passed[arg] = (unsigned char)lir_is_pointer(fn->value_types[arg]);
  }
}

static void lir_place_values(LirPlanner *pn) {
  const LirFunc *fn = pn->fn;
  for (int i = pn->norder - 1; i >= 0; i--) {
    int b = pn->order[i];
    const LirBlock *bb = &fn->blocks[b];
    if (bb->term.value >= 0) lir_note_reads(pn, &bb->term.value, 1, b, bb->nsteps, 0);
    const LirEdge *edges[2];
    for (int e = lir_edges(&bb->term, edges) - 1; e >= 0; e--) {
      const int *args = lir_edge_args(fn, edges[e]);
      const LirBlock *to = &fn->blocks[edges[e]->target];
      for (int k = 0; k < edges[e]->nargs; k++) {
        if (pn->placed[edges[e]->target] && pn->plan->place[to->first_param + k] == LIR_UNREAD) continue;
        lir_note_reads(pn, &args[k], 1, b, bb->nsteps, 0);
        pn->on_edge[args[k]] = 1;
      }
    }
    for (int at = bb->nsteps - 1; at >= 0; at--) lir_place_step(pn, &bb->steps[at], b, at);
    for (int k = 0; k < bb->nparams; k++) {
      int v = bb->first_param + k;
      pn->plan->place[v] = pn->nreads[v] ? LIR_HELD : LIR_UNREAD;
      pn->read_block[v] = -2;
      lir_touch(pn, fn->nlocals + v, b, -1, -1, 1);
    }
    pn->placed[b] = 1;
  }
}

typedef struct {
  int *first_from, *from;
  int *start, *collects;
  int *written_in, *last_write;
  int *passed_by;
  int *work;
} LirFlow;

static void lir_open_flow(const LirFunc *fn, LirFlow *fl) {
  size_t nb = (size_t)fn->nblocks;
  const LirEdge *edges[2];
  fl->first_from = sp_xcalloc(nb + 1, sizeof(int));
  fl->start = sp_xmalloc(sizeof(int) * (nb + 1));
  fl->start[0] = 0;
  for (int b = 0; b < fn->nblocks; b++) {
    fl->start[b + 1] = fl->start[b] + fn->blocks[b].nsteps;
    for (int e = lir_edges(&fn->blocks[b].term, edges) - 1; e >= 0; e--) fl->first_from[edges[e]->target]++;
  }
  for (int b = 0; b < fn->nblocks; b++) fl->first_from[b + 1] += fl->first_from[b];
  fl->from = sp_xmalloc(sizeof(int) * ((size_t)fl->first_from[nb] + 1));
  fl->collects = sp_xmalloc(sizeof(int) * ((size_t)fl->start[nb] + 1));
  int sum = 0;
  for (int b = 0; b < fn->nblocks; b++) {
    for (int e = lir_edges(&fn->blocks[b].term, edges) - 1; e >= 0; e--) fl->from[--fl->first_from[edges[e]->target]] = b;
    for (int i = 0; i < fn->blocks[b].nsteps; i++) {
      fl->collects[fl->start[b] + i] = sum;
      sum += lir_collects(fn, &fn->blocks[b].steps[i]);
    }
  }
  fl->collects[fl->start[nb]] = sum;
  fl->written_in = sp_xmalloc(sizeof(int) * nb);
  fl->last_write = sp_xmalloc(sizeof(int) * nb);
  fl->passed_by = sp_xmalloc(sizeof(int) * nb);
  fl->work = sp_xmalloc(sizeof(int) * nb);
  for (int b = 0; b < fn->nblocks; b++) fl->written_in[b] = fl->passed_by[b] = -1;
}

static void lir_free_flow(LirFlow *fl) {
  free(fl->first_from); free(fl->from); free(fl->start); free(fl->collects);
  free(fl->written_in); free(fl->last_write); free(fl->passed_by); free(fl->work);
}

static int lir_collects_between(const LirFlow *fl, int b, int after, int before) {
  return fl->collects[fl->start[b] + before] > fl->collects[fl->start[b] + after + 1];
}

static int lir_look_before(LirFlow *fl, int holder, int b, int nwork) {
  for (int i = fl->first_from[b]; i < fl->first_from[b + 1]; i++) {
    int p = fl->from[i];
    if (fl->passed_by[p] == holder) continue;
    fl->passed_by[p] = holder;
    fl->work[nwork++] = p;
  }
  return nwork;
}

static int lir_needs_root(const LirFunc *fn, LirFlow *fl, const LirTouch *t, const int *mine, int n) {
  int holder = t[mine[0]].holder, nwork = 0;
  for (int i = 0; i < n; i++) {
    const LirTouch *w = &t[mine[i]];
    if (!w->writes || fl->written_in[w->block] == holder) continue;
    fl->written_in[w->block] = holder;
    fl->last_write[w->block] = w->at;
  }
  for (int i = 0; i < n; ) {
    int b = t[mine[i]].block, last_read = -1;
    for (; i < n && t[mine[i]].block == b; i++) {
      const LirTouch *x = &t[mine[i]];
      if (!x->writes) { if (x->read_at > last_read) last_read = x->read_at; continue; }
      if (last_read >= 0 && lir_collects_between(fl, b, x->at, last_read)) return 1;
      last_read = -1;
    }
    if (last_read < 0) continue;
    if (lir_collects_between(fl, b, -1, last_read)) return 1;
    nwork = lir_look_before(fl, holder, b, nwork);
  }
  while (nwork) {
    int b = fl->work[--nwork], end = fn->blocks[b].nsteps;
    if (fl->written_in[b] == holder) {
      if (lir_collects_between(fl, b, fl->last_write[b], end)) return 1;
      continue;
    }
    if (lir_collects_between(fl, b, -1, end)) return 1;
    nwork = lir_look_before(fl, holder, b, nwork);
  }
  return 0;
}

static void lir_find_roots(LirPlanner *pn) {
  const LirFunc *fn = pn->fn;
  int nholders = fn->nlocals + fn->nvalues;
  int *first = sp_xcalloc((size_t)nholders + 2, sizeof(int));
  int *mine = sp_xmalloc(sizeof(int) * ((size_t)pn->ntouches + 1));
  for (int i = 0; i < pn->ntouches; i++) first[pn->touches[i].holder + 2]++;
  for (int h = 0; h < nholders; h++) first[h + 2] += first[h + 1];
  for (int i = 0; i < pn->ntouches; i++) mine[first[pn->touches[i].holder + 1]++] = i;
  LirFlow fl;
  lir_open_flow(fn, &fl);
  if (!fl.collects[fl.start[fn->nblocks]]) nholders = 0;
  for (int h = 0; h < nholders; h++) {
    int v = h - fn->nlocals;
    if (first[h] == first[h + 1] || (v >= 0 && pn->plan->place[v] != LIR_HELD)) continue;
    pn->rooted[h] |= (unsigned char)((v >= 0 && pn->passed[v]) ||
                                     lir_needs_root(fn, &fl, pn->touches, mine + first[h], first[h + 1] - first[h]));
  }
  lir_free_flow(&fl);
  free(first); free(mine);
}

static int lir_new_home(LirPlan *plan, int type, int *cap) {
  plan->home_types = lir_grow(plan->home_types, plan->nhomes + 1, cap, sizeof *plan->home_types);
  plan->home_types[plan->nhomes] = type;
  return plan->nhomes++;
}

static void lir_give_homes(LirPlanner *pn) {
  const LirFunc *fn = pn->fn;
  LirPlan *plan = pn->plan;
  int cap = 0, most = 0;
  for (int b = 0; b < fn->nblocks; b++) if (fn->blocks[b].nsteps > most) most = fn->blocks[b].nsteps;
  int *spare = sp_xmalloc(sizeof(int) * 2 * (size_t)fn->ntypes);
  int *next = sp_xmalloc(sizeof(int) * ((size_t)fn->nvalues + 1));
  int *done = sp_xmalloc(sizeof(int) * ((size_t)most + 1));
  int *also = sp_xmalloc(sizeof(int) * ((size_t)fn->nvalues + 1));
  for (int i = 0; i < 2 * fn->ntypes; i++) spare[i] = -1;
  for (int i = 0; i <= most; i++) done[i] = -1;
  for (int b = 0; b < fn->nblocks; b++) {
    const LirBlock *bb = &fn->blocks[b];
    for (int i = 0; i < bb->nparams; i++)
      if (plan->place[bb->first_param + i] == LIR_HELD)
        plan->home[bb->first_param + i] = lir_new_home(plan, fn->value_types[bb->first_param + i], &cap);
    for (int at = 0; at <= bb->nsteps; at++) {
      for (int v = done[at]; v >= 0; v = also[v]) {
        int kind = 2 * fn->value_types[v] + pn->rooted[fn->nlocals + v];
        next[plan->home[v]] = spare[kind];
        spare[kind] = plan->home[v];
      }
      done[at] = -1;
      int v = at < bb->nsteps ? bb->steps[at].value : -1;
      if (v < 0 || plan->place[v] != LIR_HELD) continue;
      int kind = 2 * fn->value_types[v] + pn->rooted[fn->nlocals + v];
      if (pn->read_block[v] != b) { plan->home[v] = lir_new_home(plan, fn->value_types[v], &cap); continue; }
      if (spare[kind] >= 0) { plan->home[v] = spare[kind]; spare[kind] = next[spare[kind]]; }
      else plan->home[v] = lir_new_home(plan, fn->value_types[v], &cap);
      also[v] = done[pn->read_at[v]];
      done[pn->read_at[v]] = v;
    }
  }
  free(spare); free(next); free(done); free(also);
}

static void lir_fill_frame(LirPlanner *pn) {
  const LirFunc *fn = pn->fn;
  LirPlan *plan = pn->plan;
  unsigned char *in = sp_xcalloc((size_t)plan->nhomes + 1, 1);
  plan->frame = sp_xmalloc(sizeof(int) * ((size_t)fn->nlocals + (size_t)plan->nhomes + 1));
  for (int i = 0; i < fn->nlocals; i++) if (pn->rooted[i]) plan->frame[plan->nframe++] = i;
  for (int v = 0; v < fn->nvalues; v++) {
    if (plan->home[v] < 0 || !pn->rooted[fn->nlocals + v] || in[plan->home[v]]) continue;
    in[plan->home[v]] = 1;
    plan->frame[plan->nframe++] = fn->nlocals + plan->home[v];
  }
  free(in);
}

static void lir_place_frame(LirPlanner *pn) {
  const LirFunc *fn = pn->fn;
  if (!pn->plan->nframe) return;
  int *rank = sp_xcalloc((size_t)fn->nblocks, sizeof(int));
  int *loops = sp_xcalloc((size_t)fn->nblocks + 1, sizeof(int));
  int *idom = lir_find_dominators(fn, pn->order, pn->norder, rank);
  int at = -1, names_param = 0;
  for (int i = 0; i < fn->nlocals; i++) names_param |= fn->locals[i].is_param && pn->rooted[i];
  for (int i = 0; i < pn->ntouches; i++) {
    int h = pn->touches[i].holder, b = pn->touches[i].block;
    if (!pn->rooted[h] || (h < fn->nlocals && fn->locals[h].is_param)) continue;
    if (pn->touches[i].at < 0) b = idom[b];
    at = at < 0 ? b : lir_common_dominator(at, b, idom, rank);
  }
  for (int b = 0; names_param && b < fn->nblocks; b++)
    for (int i = 0; i < fn->blocks[b].nsteps; i++) {
      if (!lir_collects(fn, &fn->blocks[b].steps[i])) continue;
      at = at < 0 ? b : lir_common_dominator(at, b, idom, rank);
      break;
    }
  for (int i = 0; i < pn->norder; i++) {
    const LirEdge *edges[2];
    for (int e = lir_edges(&fn->blocks[pn->order[i]].term, edges) - 1; e >= 0; e--) {
      int to = rank[edges[e]->target];
      if (to <= i) { loops[to]++; loops[i + 1]--; }
    }
  }
  for (int i = 1; i < pn->norder; i++) loops[i] += loops[i - 1];
  while (at > 0 && loops[rank[at]]) at = idom[at];
  pn->plan->frame_block = at < 0 ? 0 : at;
  free(rank); free(loops); free(idom);
}

LirPlan *lir_plan(const LirFunc *fn) {
  size_t nv = (size_t)fn->nvalues + 1, nl = (size_t)fn->nlocals + 1;
  LirPlan *plan = sp_xcalloc(1, sizeof *plan);
  plan->place = sp_xcalloc(nv, 1);
  plan->home = sp_xmalloc(sizeof(int) * nv);
  for (int v = 0; v < fn->nvalues; v++) plan->home[v] = -1;
  LirPlanner pn = { .fn = fn, .plan = plan, .collect_block = -1 };
  pn.order = lir_block_order(fn, &pn.norder);
  pn.nreads = sp_xcalloc(nv, sizeof(int));
  pn.read_block = sp_xmalloc(sizeof(int) * nv);
  pn.read_at = sp_xcalloc(nv, sizeof(int));
  pn.on_edge = sp_xcalloc(nv, 1);
  pn.nesting = sp_xcalloc(nv, 1);
  pn.placed = sp_xcalloc((size_t)fn->nblocks + 1, 1);
  pn.passed = sp_xcalloc(nv, 1);
  pn.next_store = sp_xcalloc(nl, sizeof(int));
  pn.store_block = sp_xmalloc(sizeof(int) * nl);
  pn.rooted = sp_xcalloc(nl + nv, 1);
  for (int i = 0; i < fn->nlocals; i++) pn.store_block[i] = -1;
  lir_place_values(&pn);
  lir_find_roots(&pn);
  lir_give_homes(&pn);
  lir_fill_frame(&pn);
  lir_place_frame(&pn);
  free(pn.order); free(pn.nreads); free(pn.read_block); free(pn.read_at);
  free(pn.on_edge); free(pn.nesting); free(pn.placed); free(pn.passed);
  free(pn.next_store); free(pn.store_block); free(pn.touches); free(pn.rooted);
  return plan;
}

void lir_plan_free(LirPlan *plan) {
  if (!plan) return;
  free(plan->place); free(plan->home); free(plan->home_types); free(plan->frame);
  free(plan);
}

/* ---- independent plan & GC root checker ----
   Walks the method forward as the C printer emits it, independently computing
   which pointer holders could be emptied by any prior collection (lir_find_lost)
   and verifying every read, write, call argument, frame slot, and frame_block. */

typedef struct {
  const LirFunc *fn;
  const LirPlan *plan;
  LirPlaces places;
  int *nsharing;
  int *holds;
  unsigned char *framed;
  int *bit;
  int nframed, nwords;
  unsigned long long *lost;
  unsigned char *printed;
  int block, began, now, collected;
  int *written;
  const char *err;
} LirChecker;

int lir_holder_type(const LirFunc *fn, const LirPlan *plan, int h) {
  return h < fn->nlocals ? fn->locals[h].type : plan->home_types[h - fn->nlocals];
}

static void lir_fail(LirChecker *ck, const char *what) {
  if (!ck->err) ck->err = what;
}

static int lir_has_frame(const LirChecker *ck, int b) {
  return ck->plan->nframe && lir_dominates(&ck->places, ck->plan->frame_block, b);
}

static int lir_time(const LirChecker *ck, int at) { return ck->began + 2 + at; }

static int lir_is_printed(const LirChecker *ck, const LirStep *step) {
  return lir_placing(ck->fn, step) == LIR_STAYS || ck->plan->place[step->value] == LIR_HELD;
}

static int lir_written_by(const LirChecker *ck, const LirStep *step) {
  if (step->op == LIR_STORE) return step->u.local;
  return step->value >= 0 && ck->plan->place[step->value] == LIR_HELD ? ck->fn->nlocals + ck->plan->home[step->value] : -1;
}

static void lir_check_homes(LirChecker *ck) {
  const LirFunc *fn = ck->fn;
  const LirPlan *plan = ck->plan;
  for (int v = 0; v < fn->nvalues && !ck->err; v++) {
    if (ck->places.block[v] < 0) continue;
    if (plan->place[v] > LIR_HELD) { lir_fail(ck, "a value has an unknown place"); continue; }
    if (plan->place[v] != LIR_HELD) continue;
    if (plan->home[v] < 0 || plan->home[v] >= plan->nhomes) lir_fail(ck, "a kept value has no C local");
    else if (plan->home_types[plan->home[v]] != fn->value_types[v]) lir_fail(ck, "a C local has another type than a value it holds");
    else ck->nsharing[plan->home[v]]++;
  }
  for (int b = 0; b < fn->nblocks && !ck->err; b++) {
    const LirBlock *bb = &fn->blocks[b];
    for (int i = 0; i < bb->nparams && !ck->err; i++) {
      int v = bb->first_param + i;
      if (plan->place[v] == LIR_INLINE) lir_fail(ck, "a block's parameter has no place of its own");
      else if (plan->place[v] == LIR_HELD && ck->nsharing[plan->home[v]] > 1) lir_fail(ck, "a block's parameter shares its C local");
    }
    for (int i = 0; i < bb->nsteps && !ck->err; i++)
      if (lir_placing(fn, &bb->steps[i]) == LIR_STAYS && bb->steps[i].value >= 0 && plan->place[bb->steps[i].value] == LIR_INLINE)
        lir_fail(ck, "a step with an effect is moved into its reader");
  }
}

static int lir_comes_back(const LirFunc *fn, int b) {
  int *work = sp_xmalloc(sizeof(int) * ((size_t)fn->nblocks + 1)), nwork = 0, back = 0;
  unsigned char *seen = sp_xcalloc((size_t)fn->nblocks, 1);
  work[nwork++] = b;
  while (nwork && !back) {
    const LirEdge *edges[2];
    for (int e = lir_edges(&fn->blocks[work[--nwork]].term, edges) - 1; e >= 0; e--) {
      int to = edges[e]->target;
      if (to == b) back = 1;
      if (!seen[to]) { seen[to] = 1; work[nwork++] = to; }
    }
  }
  free(work); free(seen);
  return back;
}

static void lir_check_frame(LirChecker *ck) {
  const LirPlan *plan = ck->plan;
  if (plan->nframe && (plan->frame_block < 0 || plan->frame_block >= ck->fn->nblocks)) {
    lir_fail(ck, "the frame is set up in a block that does not exist");
    return;
  }
  if (plan->nframe && lir_comes_back(ck->fn, plan->frame_block)) lir_fail(ck, "the frame is set up in a loop");
  for (int i = 0; i < plan->nframe && !ck->err; i++) {
    int h = plan->frame[i];
    if (h < 0 || h >= ck->fn->nlocals + plan->nhomes) lir_fail(ck, "the frame names a C local that does not exist");
    else if (!lir_is_pointer(lir_holder_type(ck->fn, plan, h))) lir_fail(ck, "the frame names a C local that holds no pointer");
    else if (ck->framed[h]) lir_fail(ck, "the frame names a C local twice");
    else ck->framed[h] = 1;
  }
}

static int lir_in_frame(const LirChecker *ck, int h, int b) {
  return ck->framed[h] && lir_has_frame(ck, b);
}

static int lir_frame_clears(const LirChecker *ck, int h) {
  return ck->framed[h] && !(h < ck->fn->nlocals && ck->fn->locals[h].is_param);
}

static void lir_keep_bit(const LirChecker *ck, unsigned long long *set, int h, int b, int collected) {
  if (h >= 0 && ck->bit[h] >= 0 && (!collected || lir_in_frame(ck, h, b)))
    set[ck->bit[h] / 64] |= 1ULL << (ck->bit[h] % 64);
}

static void lir_find_lost(LirChecker *ck) {
  const LirFunc *fn = ck->fn;
  int nholders = fn->nlocals + ck->plan->nhomes, nbits = 0, any = 0, n;
  for (int h = 0; h < nholders; h++) ck->bit[h] = -1;
  for (int i = 0; ck->plan->frame_block && i < ck->plan->nframe; i++) ck->bit[ck->plan->frame[i]] = nbits++;
  ck->nframed = nbits;
  for (int h = 0; h < nholders; h++)
    if (lir_is_pointer(lir_holder_type(fn, ck->plan, h)) && !ck->framed[h]) ck->bit[h] = nbits++;
  ck->nwords = (nbits + 63) / 64;
  size_t words = (size_t)ck->nwords;
  ck->lost = sp_xcalloc((size_t)fn->nblocks * words + 1, sizeof *ck->lost);
  if (!nbits) return;
  unsigned long long *kept = sp_xcalloc((size_t)fn->nblocks * words, sizeof *kept);
  unsigned char *collects = sp_xcalloc((size_t)fn->nblocks, 1);
  for (int b = 0; b < fn->nblocks; b++) {
    const LirBlock *bb = &fn->blocks[b];
    unsigned long long *set = kept + (size_t)b * words;
    for (int i = bb->nsteps - 1; i >= 0; i--) {
      if (!lir_is_printed(ck, &bb->steps[i])) continue;
      lir_keep_bit(ck, set, lir_written_by(ck, &bb->steps[i]), b, collects[b]);
      if (lir_collects(fn, &bb->steps[i])) collects[b] = any = 1;
    }
    for (int i = 0; i < bb->nparams; i++)
      if (ck->plan->place[bb->first_param + i] == LIR_HELD)
        lir_keep_bit(ck, set, fn->nlocals + ck->plan->home[bb->first_param + i], b, collects[b]);
    for (int i = 0; i < ck->nframed && b == ck->plan->frame_block; i++)
      if (lir_frame_clears(ck, ck->plan->frame[i])) lir_keep_bit(ck, set, ck->plan->frame[i], b, collects[b]);
  }
  int *order = lir_block_order(fn, &n);
  for (int changed = any; changed; ) {
    changed = 0;
    for (int i = 0; i < n; i++) {
      size_t b = (size_t)order[i];
      const LirEdge *edges[2];
      for (int e = lir_edges(&fn->blocks[b].term, edges) - 1; e >= 0; e--)
        for (size_t w = 0; w < words; w++) {
          int safe = !lir_has_frame(ck, (int)b) || ck->nframed <= (int)w * 64 ? 0 : ck->nframed - (int)w * 64;
          unsigned long long all = safe >= 64 ? 0 : ~0ULL << safe;
          unsigned long long out = (ck->lost[b * words + w] | (collects[b] ? all : 0)) & ~kept[b * words + w];
          unsigned long long *in = &ck->lost[(size_t)edges[e]->target * words + w];
          if (out & ~*in) { *in |= out; changed = 1; }
        }
    }
  }
  free(order); free(kept); free(collects);
}

static int lir_starts_lost(const LirChecker *ck, int h, int b) {
  return (int)((ck->lost[(size_t)b * (size_t)ck->nwords + (size_t)ck->bit[h] / 64] >> (ck->bit[h] % 64)) & 1ULL);
}

static void lir_check_holder(LirChecker *ck, int h) {
  if (lir_frame_clears(ck, h) && !lir_has_frame(ck, ck->block))
    lir_fail(ck, "a C local the frame clears is read before it is set up");
  if (ck->bit[h] < 0) return;
  int since = !lir_in_frame(ck, h, ck->block);
  int lost = ck->written[h] > ck->began ? since && ck->collected > ck->written[h]
             : (since && ck->collected > ck->began) || lir_starts_lost(ck, h, ck->block);
  if (lost) lir_fail(ck, "a pointer is read after a collection it was not in the frame for");
}

static void lir_check_read(LirChecker *ck, int v, int nesting) {
  const LirFunc *fn = ck->fn;
  if (ck->err) return;
  if (ck->plan->place[v] == LIR_UNREAD) { lir_fail(ck, "a value is read that is kept nowhere"); return; }
  if (ck->plan->place[v] == LIR_HELD) {
    int home = ck->plan->home[v];
    if (ck->nsharing[home] > 1) {
      if (ck->places.block[v] != ck->block) lir_fail(ck, "a value read in another block shares its C local");
      else if (ck->holds[home] != v) lir_fail(ck, "a C local is written again before its value is read");
    }
    lir_check_holder(ck, fn->nlocals + home);
    return;
  }
  if (nesting > LIR_MAX_NESTING) { lir_fail(ck, "an expression is nested past the limit"); return; }
  const LirStep *step = &fn->blocks[ck->places.block[v]].steps[ck->places.at[v]];
  LirPlacing how = lir_placing(fn, step);
  if (how == LIR_COPIES) return;
  if (ck->places.block[v] != ck->block) { lir_fail(ck, "a value is computed in another block than its step's"); return; }
  if (ck->printed[v]) { lir_fail(ck, "a value is computed twice"); return; }
  ck->printed[v] = 1;
  if (how == LIR_READS_LOCAL) {
    if (ck->written[step->u.local] > lir_time(ck, ck->places.at[v])) {
      lir_fail(ck, "a local is read after a store its step came before");
      return;
    }
    lir_check_holder(ck, step->u.local);
  }
  for (int i = 0; i < step->noperands; i++) lir_check_read(ck, lir_operands(fn, step)[i], nesting + 1);
}

static void lir_check_passed(LirChecker *ck, const LirStep *step) {
  const LirFunc *fn = ck->fn;
  for (int i = 0; i < step->noperands && !ck->err; i++) {
    int v = lir_operands(fn, step)[i];
    if (!lir_is_pointer(fn->value_types[v])) continue;
    int h = -1;
    if (ck->plan->place[v] == LIR_HELD) h = fn->nlocals + ck->plan->home[v];
    else {
      const LirStep *def = &fn->blocks[ck->places.block[v]].steps[ck->places.at[v]];
      if (def->op == LIR_LOAD) h = def->u.local;
    }
    if (h >= 0 && !lir_in_frame(ck, h, ck->block))
      lir_fail(ck, "a pointer handed to a call that may collect is not in the frame");
  }
}

static void lir_check_early(LirChecker *ck, int h) {
  if (lir_frame_clears(ck, h) && !lir_has_frame(ck, ck->block))
    lir_fail(ck, "a C local the frame names is written before it is set up");
}

static void lir_check_block(LirChecker *ck, int b) {
  const LirFunc *fn = ck->fn;
  const LirBlock *bb = &fn->blocks[b];
  ck->block = b;
  ck->began = ck->now;
  for (int i = 0; i < ck->nframed && b == ck->plan->frame_block; i++) {
    int h = ck->plan->frame[i];
    if (lir_frame_clears(ck, h)) ck->written[h] = ck->began + 1;
    else if (lir_starts_lost(ck, h, b)) lir_fail(ck, "the frame names a parameter after a collection");
  }
  for (int i = 0; i < bb->nparams; i++) {
    if (ck->plan->place[bb->first_param + i] != LIR_HELD) continue;
    int h = fn->nlocals + ck->plan->home[bb->first_param + i];
    lir_check_early(ck, h);
    if (ck->framed[h] && b == ck->plan->frame_block) lir_fail(ck, "the frame clears a parameter of its block");
  }
  for (int i = 0; i < bb->nparams; i++)
    if (ck->plan->place[bb->first_param + i] == LIR_HELD)
      ck->written[fn->nlocals + ck->plan->home[bb->first_param + i]] = ck->began + 1;
  for (int i = 0; i < bb->nsteps && !ck->err; i++) {
    const LirStep *step = &bb->steps[i];
    ck->now = lir_time(ck, i);
    if (!lir_is_printed(ck, step)) continue;
    for (int k = 0; k < step->noperands; k++) lir_check_read(ck, lir_operands(fn, step)[k], 0);
    if (step->op == LIR_LOAD) lir_check_holder(ck, step->u.local);
    if (lir_collects(fn, step)) { lir_check_passed(ck, step); ck->collected = ck->now; }
    int h = lir_written_by(ck, step);
    if (h < 0) continue;
    lir_check_early(ck, h);
    ck->written[h] = ck->now;
    if (h >= fn->nlocals) ck->holds[h - fn->nlocals] = step->value;
  }
  ck->now = lir_time(ck, bb->nsteps);
  if (bb->term.value >= 0) lir_check_read(ck, bb->term.value, 0);
  const LirEdge *edges[2];
  for (int e = lir_edges(&bb->term, edges) - 1; e >= 0; e--)
    for (int i = 0; i < edges[e]->nargs && !ck->err; i++) {
      int v = lir_edge_args(fn, edges[e])[i];
      if (ck->plan->place[fn->blocks[edges[e]->target].first_param + i] != LIR_HELD) continue;
      if (ck->plan->place[v] == LIR_INLINE &&
          lir_placing(fn, &fn->blocks[ck->places.block[v]].steps[ck->places.at[v]]) != LIR_COPIES)
        lir_fail(ck, "an edge's argument is computed while parameters are written");
      lir_check_read(ck, v, 0);
    }
}

const char *lir_check_plan(const LirFunc *fn, const LirPlan *plan) {
  size_t nhomes = (size_t)plan->nhomes + 1, nh = (size_t)fn->nlocals + nhomes;
  LirChecker ck = { .fn = fn, .plan = plan };
  ck.nsharing = sp_xcalloc(nhomes, sizeof(int));
  ck.holds = sp_xcalloc(nhomes, sizeof(int));
  ck.framed = sp_xcalloc(nh, 1);
  ck.bit = sp_xmalloc(sizeof(int) * nh);
  ck.written = sp_xcalloc(nh, sizeof(int));
  ck.printed = sp_xcalloc((size_t)fn->nvalues + 1, 1);
  int n, *order = lir_block_order(fn, &n);
  lir_find_places(fn, order, n, &ck.places);
  free(order);
  lir_check_homes(&ck);
  if (!ck.err) lir_check_frame(&ck);
  if (!ck.err) lir_find_lost(&ck);
  for (int b = 0; b < fn->nblocks && !ck.err; b++) lir_check_block(&ck, b);
  lir_free_places(&ck.places);
  free(ck.nsharing); free(ck.holds); free(ck.framed); free(ck.bit);
  free(ck.lost); free(ck.written); free(ck.printed);
  return ck.err;
}
