/* poll_plan.c -- Layer 1 call-graph cycle, pure-region, chunked-loop, and
   no-collection analysis (#7100, #9222). See poll_plan.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "poll_plan.h"
#include "analyze.h"
#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "holder.h"
#include "repr.h"

static PollPlanEnv g_poll_env;
static unsigned g_poll_gen;

static inline int poll_sig_polls(void) {
  return g_poll_env.uses_traps || !g_poll_env.uses_threads;
}
static inline int poll_scope_has_begin(Compiler *c, int si) {
  return !g_poll_env.scope_has_begin || g_poll_env.scope_has_begin(c, si);
}
static inline int poll_dedit_on(Compiler *c) {
  return !g_poll_env.dedit_on || g_poll_env.dedit_on(c);
}
static inline int poll_view_depth(void) {
  return g_poll_env.view_depth ? g_poll_env.view_depth() : 0;
}

/* The program's methods by name, sorted (built once per compile): a call's
   targets taken by name, without a pass over every scope per call. */
typedef struct { const char *name; int scope; } PollName;
static PollName *g_poll_names;
static int g_poll_nnames, g_poll_names_n = -1;
static unsigned char *g_poll_cyc;
static int g_poll_cyc_n = -1;
static unsigned char *g_pure_cand;
/* methods that are pure but for those stores, which a chunked loop may call
   where they are short (no loop, on no cycle) */
static unsigned char *g_chunk_cand;
static signed char *g_pure_short;   /* poll_scope_short's answers, -1 for none yet */
static int g_pure_n = -1;
static unsigned char *g_nc_cand;
static int g_nc_n = -1;

void poll_plan_set_env(const PollPlanEnv *env) {
  if (env) g_poll_env = *env;
  else memset(&g_poll_env, 0, sizeof g_poll_env);
  g_poll_names_n = -1;
  g_poll_cyc_n = -1;
  g_pure_n = -1;
  g_nc_n = -1;
  g_poll_gen++;
}

unsigned poll_plan_gen(void) {
  return g_poll_gen;
}

static int poll_name_cmp(const void *a, const void *b) {
  const PollName *x = a, *y = b;
  int r = strcmp(x->name, y->name);
  return r ? r : x->scope - y->scope;
}
static void poll_names_build(Compiler *c) {
  if (g_poll_names_n == c->nscopes) return;
  free(g_poll_names);
  g_poll_names = sp_xmalloc(sizeof(PollName) * (size_t)(c->nscopes + 1));
  g_poll_nnames = 0;
  for (int t = 0; t < c->nscopes; t++)
    if (c->scopes[t].name && c->scopes[t].def_node >= 0)
      g_poll_names[g_poll_nnames++] = (PollName){ c->scopes[t].name, t };
  qsort(g_poll_names, (size_t)g_poll_nnames, sizeof(PollName), poll_name_cmp);
  g_poll_names_n = c->nscopes;
}
/* The first of the methods named nm in g_poll_names, and how many (*n) */
static int poll_names_of(Compiler *c, const char *nm, int *n) {
  poll_names_build(c);
  int lo = 0, hi = g_poll_nnames;
  while (lo < hi) { int m = (lo + hi) / 2; if (strcmp(g_poll_names[m].name, nm) < 0) lo = m + 1; else hi = m; }
  int e = lo, hi2 = g_poll_nnames;   /* the end of the name's run, by search too: a name every class defines is long */
  while (e < hi2) { int m = (e + hi2) / 2; if (strcmp(g_poll_names[m].name, nm) <= 0) e = m + 1; else hi2 = m; }
  *n = e - lo;
  return lo;
}
int poll_is_method_name(Compiler *c, const char *nm) {
  int n;
  poll_names_of(c, nm, &n);
  return n > 0;
}

/* The methods call n may enter, for the call graph: the plan's list
   (cplan_entries, tg), or where it cannot list them every method of the
   names it bounds them by (cplan_entries_bound_names), as runs of
   g_poll_names. */
typedef struct { int tg[CPT_MAX], ntg, nrun, first[2], cnt[2]; } PollEntries;
static int poll_entries(Compiler *c, int n, PollEntries *e) {
  e->nrun = 0;
  if ((e->ntg = cplan_entries(c, n, e->tg, CPT_MAX)) >= 0) return e->ntg;
  const char *bn[2];
  int nb = cplan_entries_bound_names(c, n, bn), all = 0;
  for (int i = 0; i < nb; i++) { e->first[i] = poll_names_of(c, bn[i], &e->cnt[i]); all += e->cnt[i]; }
  e->nrun = nb;
  return all;
}
/* The i-th of the methods poll_entries found */
static int poll_entry_at(const PollEntries *e, int i) {
  if (e->ntg >= 0) return e->tg[i];
  for (int r = 0; r < e->nrun; i -= e->cnt[r++])
    if (i < e->cnt[r]) return g_poll_names[e->first[r] + i].scope;
  return -1;
}

static void poll_edge(int **ef, int **et, int *ne, int *cap, int from, int to) {
  if (*ne == *cap) { *cap *= 2; *ef = sp_xrealloc(*ef, *cap * sizeof(int)); *et = sp_xrealloc(*et, *cap * sizeof(int)); }
  if (!*ef || !*et) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  (*ef)[*ne] = from; (*et)[*ne] = to; (*ne)++;
}
/* A call that reaches every method of its name (no plan names its
   targets) has one edge, to the name's hub: a node past the methods
   (g_poll_hub_base + the name's first index in g_poll_names) with an edge
   to each method of the name, made once. Reachability, and so every
   strongly connected component's methods, is what an edge per method
   gives, in edges linear in calls plus methods: a name every class
   defines (to_s) made calls x classes edges (#10546). */
static int g_poll_hub_base;
static unsigned char *g_poll_hub_made;
static int poll_hub(Compiler *c, int first, int cnt, int **ef, int **et, int *ne, int *cap) {
  (void)c;
  int h = g_poll_hub_base + first;
  if (!g_poll_hub_made[first]) {
    g_poll_hub_made[first] = 1;
    for (int k = 0; k < cnt; k++) poll_edge(ef, et, ne, cap, h, g_poll_names[first + k].scope);
  }
  return h;
}
/* Edges from method t to what the calls in block body n reach (a block
   nested in it runs inside the method it is handed to, which the caller's
   own walk accounts for). */
static void poll_block_edges(Compiler *c, int n, int t, int **ef, int **et, int *ne, int *cap,
                             unsigned char *dyn, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 200) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode || k == NK_LambdaNode) return;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    if (nm && (is_send_family(nm) ||
               sp_streq(nm, "call") || sp_streq(nm, "instance_exec") || sp_streq(nm, "instance_eval")))
      dyn[t] = 1;
    else if (nm) {
      PollEntries pe;
      int cnt = poll_entries(c, n, &pe);
      if (pe.ntg < 0) {   /* every method of the names it is bound by: one edge to each name's hub */
        for (int r = 0; r < pe.nrun; r++)
          if (pe.cnt[r] > 0) poll_edge(ef, et, ne, cap, t, poll_hub(c, pe.first[r], pe.cnt[r], ef, et, ne, cap));
      }
      else
        for (int i = 0; i < cnt; i++) {
          poll_edge(ef, et, ne, cap, t, pe.tg[i]);
          if (pe.tg[i] == t) g_poll_cyc[t] = 1;
        }
    }
  }
  if (k == NK_YieldNode || ((nt_is_super_kind(k)) && !cplan_core_hook(c, n))) dyn[t] = 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) poll_block_edges(c, _ch, t, ef, et, ne, cap, dyn, depth + 1); }
}
/* Is method scope si on a cycle of the call graph: a call reaches the
   methods the plan says it enters where the receiver's type settles them
   (cplan_entries: a builtin receiver's call reaches none, #9377, and a
   builtin `new` the initialize it runs), else every method of the names
   it bounds them by (an open `new`'s initialize too); a dynamic send, a
   yield, a block's or a proc's call reaches every method? Only such a
   method polls at its entry for a delivered signal (#9222): a call chain that ends returns to a loop
   or a method that polls. A method is on one when its strongly connected
   component has two methods or calls itself, or when it makes a call that
   may reach any method (a cycle through that call enters it again; the
   methods that reach it need not poll). Found once per compile, in time
   linear in the calls. */
int poll_scope_on_cycle(Compiler *c, int si) {
  if (g_poll_cyc_n != c->nscopes) {
    int ns = c->nscopes;
    const NodeTable *nt = c->nt;
    free(g_poll_cyc); g_poll_cyc = sp_xcalloc((size_t)ns + 1, 1); g_poll_cyc_n = ns;
    unsigned char *dyn = sp_xcalloc(((size_t)ns + 1) * 2, 1);
    unsigned char *forwarded = dyn + ns + 1;
    int cap = 1024, ne = 0; int *ef = sp_xmalloc(cap * sizeof(int)), *et = sp_xmalloc(cap * sizeof(int));
    /* the graph's nodes: the methods, then one hub per name (poll_hub) */
    poll_names_build(c);
    g_poll_hub_base = ns;
    int nv = ns + g_poll_nnames;
    free(g_poll_hub_made); g_poll_hub_made = sp_xcalloc((size_t)g_poll_nnames + 1,
                                                        1);
    NT_FOREACH_KIND(nt, NK_CallNode, n) {
      int from = c->nscope[n];
      if (from < 0 || from >= ns) continue;
      const char *nm = nt_str(nt, n, "name");
      if (!nm) continue;
      if (is_send_family(nm) || sp_streq(nm, "method") ||
          sp_streq(nm, "instance_exec") || sp_streq(nm, "instance_eval") || sp_streq(nm, "define_method") ||
          sp_streq(nm, "call")) { dyn[from] = 1; continue; }
      /* a block that is not a literal (`&blk`) may be any proc: the caller
         and every method of the name, which may yield to it */
      int bk = nt_ref(nt, n, "block");
      if (bk >= 0 && nt_kind(nt, bk) != NK_BlockNode) {
        dyn[from] = 1;
        int cn2, f2 = poll_names_of(c, nm, &cn2);
        for (int k = 0; k < cn2; k++) forwarded[g_poll_names[f2 + k].scope] = 1;
        continue;
      }
      /* a literal block runs inside each method of the name that yields: an
         edge from that method to what the block's body calls (its calls are
         the caller's edges too, as the block shares its scope) */
      PollEntries pe;
      int cnt = poll_entries(c, n, &pe);
      if (bk >= 0) {
        for (int k = 0; k < cnt; k++) {
          int t = poll_entry_at(&pe, k);
          if (!c->scopes[t].yields) continue;
          poll_block_edges(c, nt_ref(nt, bk, "body"), t, &ef, &et, &ne, &cap, dyn, 0);
        }
      }
      if (pe.ntg < 0) {   /* every method of the names it is bound by, through each name's hub */
        for (int r = 0; r < pe.nrun; r++)
          if (pe.cnt[r] > 0) poll_edge(&ef, &et, &ne, &cap, from, poll_hub(c, pe.first[r], pe.cnt[r], &ef, &et, &ne, &cap));
        continue;
      }
      for (int k = 0; k < cnt; k++) {
        poll_edge(&ef, &et, &ne, &cap, from, pe.tg[k]);
        if (pe.tg[k] == from) g_poll_cyc[from] = 1;   /* calls itself */
      }
    }
    NT_FOREACH_KIND(nt, NK_SuperNode, n) { int f = c->nscope[n]; if (f >= 0 && f < ns && !cplan_core_hook(c, n)) dyn[f] = 1; }
    NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, n) { int f = c->nscope[n]; if (f >= 0 && f < ns && !cplan_core_hook(c, n)) dyn[f] = 1; }
    /* the edges by source (CSR), and their reverse */
    int *off = sp_xcalloc((size_t)nv + 2, sizeof(int)), *adj = sp_xmalloc(sizeof(int) * (size_t)(ne + 1));
    int *roff = sp_xcalloc((size_t)nv + 2, sizeof(int)), *radj = sp_xmalloc(sizeof(int) * (size_t)(ne + 1));
    for (int e = 0; e < ne; e++) { off[ef[e] + 1]++; roff[et[e] + 1]++; }
    for (int v = 0; v < nv; v++) { off[v + 1] += off[v]; roff[v + 1] += roff[v]; }
    int *fill = sp_xcalloc((size_t)nv + 1, sizeof(int)), *rfill = sp_xcalloc((size_t)nv + 1, sizeof(int));
    for (int e = 0; e < ne; e++) { adj[off[ef[e]] + fill[ef[e]]++] = et[e]; radj[roff[et[e]] + rfill[et[e]]++] = ef[e]; }
    /* Tarjan's components, without recursion */
    int *idx = sp_xmalloc(sizeof(int) * (size_t)(nv + 1)), *low = sp_xmalloc(sizeof(int) * (size_t)(nv + 1));
    int *stk = sp_xmalloc(sizeof(int) * (size_t)(nv + 1)), *cs = sp_xmalloc(sizeof(int) * (size_t)(nv + 1));
    int *ci = sp_xmalloc(sizeof(int) * (size_t)(nv + 1));
    unsigned char *on = sp_xcalloc((size_t)nv + 1, 1);
    for (int v = 0; v < nv; v++) idx[v] = -1;
    int counter = 0, sp = 0;
    for (int r = 0; r < nv; r++) {
      if (idx[r] >= 0) continue;
      int csp = 0;
      cs[csp] = r; ci[csp] = off[r]; csp++;
      idx[r] = low[r] = counter++; stk[sp++] = r; on[r] = 1;
      while (csp > 0) {
        int v = cs[csp - 1];
        if (ci[csp - 1] < off[v + 1]) {
          int w = adj[ci[csp - 1]++];
          if (idx[w] < 0) {
            idx[w] = low[w] = counter++; stk[sp++] = w; on[w] = 1;
            cs[csp] = w; ci[csp] = off[w]; csp++;
          }
          else if (on[w] && idx[w] < low[v]) low[v] = idx[w];
          continue;
        }
        if (low[v] == idx[v]) {
          int size = 0, top = sp;
          do { int w = stk[--top]; size++; (void)w; } while (stk[top] != v);
          /* (a hub with one method in its component is that method calling its own name) */
          while (1) { int w = stk[--sp]; on[w] = 0; if (size > 1 && w < ns) g_poll_cyc[w] = 1; if (w == v) break; }
        }
        csp--;
        if (csp > 0) { int u = cs[csp - 1]; if (low[v] < low[u]) low[u] = low[v]; }
      }
    }
    /* a method that makes a call that may reach any method, and the
       callers of one that yields, whose body runs spliced into theirs */
    int *q = sp_xmalloc(sizeof(int) * (size_t)(nv + 1)), qh = 0, qt = 0;
    unsigned char *seen = sp_xcalloc((size_t)nv + 1, 1);
    /* A target handed an unknown proc polls itself. That fact belongs to
       that invocation, not to another caller's literal block. Real dynamic
       calls in its body still propagate, and SCC edges still retain cycles. */
    for (int v = 0; v < ns; v++) {
      if (forwarded[v]) g_poll_cyc[v] = 1;
      if (dyn[v]) { seen[v] = 1; q[qt++] = v; }
    }
    while (qh < qt) {
      int v = q[qh++];
      /* a hub passes the walk on to the name's callers */
      if (v < ns) {
        g_poll_cyc[v] = 1;
        if (!c->scopes[v].yields) continue;
      }
      for (int k = roff[v]; k < roff[v + 1]; k++) if (!seen[radj[k]]) { seen[radj[k]] = 1; q[qt++] = radj[k]; }
    }
    free(q); free(seen); free(idx); free(low); free(stk); free(cs); free(ci); free(on);
    free(off); free(adj); free(roff); free(radj); free(fill); free(rfill);
    free(ef); free(et); free(dyn);
  }
  return si >= 0 && si < g_poll_cyc_n ? g_poll_cyc[si] : 1;
}

/* ---- pure regions (#9222) ----
   A method or a loop that only computes on Integers, Floats and booleans,
   reads locals and instance variables, writes scalar ones and calls such
   methods touches nothing of the runtime: no allocation, no collector, no
   stdio, no write barrier. Its only way into the runtime is a raise
   (overflow, a zero division: sp_raise_cls, which leaves the region first).
   A signal there can be raised where it lands, so such code carries no poll:
   a pure method is entered through a wrapper that marks the region
   (sp_sig_async_ok), a pure loop is marked around it, and the C compiler
   keeps the code it would fold or vectorize without the polls.

   It writes nothing that outlives its frame, though: an instance variable,
   an attribute's or a Struct member's writer, a local a proc captured. With
   no call in the loop the C compiler keeps such a slot in a register and
   stores it after the loop, so a raise in the middle left a rescue reading
   the value from before it. A loop that only adds those stores is a chunked
   one (poll_chunk_loop): it polls once per SP_SIG_CHUNK passes, which is a
   call the stores are made ahead of.

   Only the default SIGINT / SIGTERM is raised where it lands, though. A
   trap's proc is Ruby code, which runs at a poll (sp_sig_run_pending), so a
   program that sets one has no pure region: its pure loops are chunked ones
   too, and its pure methods and counting iterators poll as any other. */
static int poll_scalar_ty(TyKind t) { return t == TY_INT || t == TY_FLOAT || t == TY_BOOL; }
static int poll_pure_op(const char *nm) {
  static const char *const ops[] = { "+", "-", "*", "/", "%", "<", "<=", ">", ">=", "==", "!=", "<=>", "&", "|",
                                     "^", "<<", ">>", "-@", "+@", "!", "~", "abs", "succ", "pred", "even?", "odd?",
                                     "zero?", "positive?", "negative?", "to_f", "to_i", "floor", "ceil", NULL };
  for (int i = 0; ops[i]; i++) if (sp_streq(nm, ops[i])) return 1;
  return 0;
}
static int poll_math_fn(const char *nm) {
  static const char *const fns[] = { "sqrt", "cbrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh",
                                     "cosh", "tanh", "exp", "log", "log2", "log10", "hypot", NULL };
  for (int i = 0; fns[i]; i++) if (sp_streq(nm, fns[i])) return 1;
  return 0;
}
/* stores: judging a chunked loop, whose stores (see above) are allowed */
static int poll_pure_node(Compiler *c, int n, int ret_ok, int stores);
static int poll_has_loop(const NodeTable *nt, int n);
static int poll_scope_short(Compiler *c, int t);
/* Is a local written at n one that outlives the frame: a proc's cell? */
static int poll_local_on_heap(Compiler *c, int n) {
  Scope *sc = comp_scope_of(c, n);
  const char *nm = nt_str(c->nt, n, "name");
  LocalVar *lv = sc && nm ? scope_local(sc, nm) : NULL;
  return !lv || lv->is_cell;
}
static int poll_pure_kids(Compiler *c, int n, int ret_ok, int stores) {
  const NodeTable *nt = c->nt;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (_ch >= 0 && !poll_pure_node(c, _ch, ret_ok, stores)) return 0; }
  return 1;
}
/* Is a call of nm reaching only pure methods (every method of the name)? */
static int poll_pure_targets(Compiler *c, const char *nm, int stores) {
  int cnt, first = poll_names_of(c, nm, &cnt);
  if (cnt == 0) return 0;
  for (int k = 0; k < cnt; k++) {
    int t = g_poll_names[first + k].scope;
    if (!stores) { if (!g_pure_cand[t]) return 0; continue; }
    /* a chunked loop's call: one that may run long would be a pure region
       (or a poll) inside it, so only one that runs short all the way down */
    if (!g_pure_cand[t] && !g_chunk_cand[t]) return 0;
    if (!poll_scope_short(c, t)) return 0;
  }
  return 1;
}
static int poll_pure_node(Compiler *c, int n, int ret_ok, int stores) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, n)) {
  case NK_IntegerNode: return !nt_str(nt, n, "bigval");
  case NK_FloatNode: case NK_TrueNode: case NK_FalseNode: case NK_NilNode: case NK_SelfNode:
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    return 1;
  case NK_LocalVariableWriteNode: case NK_LocalVariableOperatorWriteNode:
    if (!stores && poll_local_on_heap(c, n)) return 0;
    return poll_scalar_ty(comp_ntype_settled(c, n)) && poll_pure_node(c, nt_ref(nt, n, "value"), ret_ok, stores);
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOperatorWriteNode:
    return stores && poll_scalar_ty(comp_ntype_settled(c, n)) && poll_pure_node(c, nt_ref(nt, n, "value"), ret_ok, stores);
  case NK_StatementsNode: case NK_ParenthesesNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode:
  case NK_AndNode: case NK_OrNode: case NK_WhileNode: case NK_UntilNode: case NK_BreakNode: case NK_NextNode:
    return poll_pure_kids(c, n, ret_ok, stores);
  case NK_ReturnNode:
    return ret_ok && poll_pure_kids(c, n, ret_ok, stores);
  case NK_CallNode: {
    const char *nm = nt_str(nt, n, "name");
    if (!nm || nt_ref(nt, n, "block") >= 0) return 0;
    int recv = nt_ref(nt, n, "receiver"), args = nt_ref(nt, n, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if (nt_is_nonpos_arg_kind(ak)) return 0;
      if (!poll_pure_node(c, av[i], ret_ok, stores)) return 0;
    }
    if (recv >= 0 && poll_scalar_ty(comp_ntype_settled(c, recv)) && poll_pure_op(nm))
      return an <= 1 && poll_pure_node(c, recv, ret_ok, stores) && (an == 0 || poll_scalar_ty(comp_ntype_settled(c, av[0])));
    /* a Float power, and Math's functions of Floats: libm, which touches
       nothing of the runtime (an Integer power may grow into a Bignum) */
    if (recv >= 0 && sp_streq(nm, "**") && comp_ntype_settled(c, n) == TY_FLOAT && comp_ntype_settled(c, recv) == TY_FLOAT)
      return an == 1 && poll_pure_node(c, recv, ret_ok, stores) && poll_scalar_ty(comp_ntype_settled(c, av[0]));
    if (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode && sp_streq(key_name(c, recv), "Math") &&
        poll_math_fn(nm) && comp_ntype_settled(c, n) == TY_FLOAT && !an_user_defines_method(c, nm)) {
      for (int i = 0; i < an; i++) if (!poll_scalar_ty(comp_ntype_settled(c, av[i]))) return 0;
      return 1;
    }
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode && nt_kind(nt, recv) != NK_ConstantReadNode &&
        !poll_pure_node(c, recv, ret_ok, stores)) return 0;
    if (!poll_scalar_ty(comp_ntype_settled(c, n))) return 0;
    if (poll_pure_targets(c, nm, stores)) return 1;
    /* an attribute reader of a scalar instance variable */
    TyKind rt = recv >= 0 ? comp_ntype_settled(c, recv) : TY_VOID;
    if (an == 0 && recv >= 0 && ty_is_object(rt)) {
      int cid = ty_object_class(rt);
      int cnt; poll_names_of(c, nm, &cnt);
      return cnt == 0 && cid >= 0 && cid < c->nclasses && comp_is_reader(&c->classes[cid], nm);
    }
    /* ...and, in a chunked loop, its writer storing a value of the
       variable's own scalar type: the store an instance variable write is
       (`obj.levar = (obj.levar ^ i) + 1` on a Struct) */
    const char *base = NULL;
    if (stores && an == 1 && recv >= 0 && ty_is_object(rt) && (base = setter_base(nm))) {
      int cid = ty_object_class(rt);
      int cnt; poll_names_of(c, nm, &cnt);
      if (cnt || cid < 0 || cid >= c->nclasses || !comp_is_writer(&c->classes[cid], base)) return 0;
      const char *ivn = ivar_name_of(base);
      HolderRef h;
      return holder_ivar_named(c, cid, ivn, IVS_INST | IVS_CLASS, &h) &&
             poll_scalar_ty(h.r.as_ty) && h.r.as_ty == comp_ntype_settled(c, av[0]);
    }
    return 0;
  }
  case NK_ArgumentsNode:
    return poll_pure_kids(c, n, ret_ok, stores);
  default:
    return 0;
  }
}
static int poll_pure_shape(Compiler *c, int si) {
  Scope *s = &c->scopes[si];
  if (s->def_node < 0 || !s->name || s->body < 0 || s->yields || s->is_proc_form || s->blk_param) return 0;
  if (s->rest_idx >= 0 || s->kwrest_idx >= 0 || s->nrequired != s->nparams) return 0;
  if (s->ret != TY_INT && s->ret != TY_FLOAT && s->ret != TY_BOOL) return 0;
  ScopeAbi abi = repr_scope_abi(c, si);
  if (abi.ret_void || sp_streq(s->name, "initialize")) return 0;   /* the wrapper returns the value */
  if (poll_scope_has_begin(c, si) || abi.takes_self_cls) return 0;
  if (abi.takes_self) {
    const ClassInfo *ci = &c->classes[s->class_id];
    if (ci->is_value_type || ci->is_struct || ci->is_native_class || abi.self_kind != SA_SELF_PTR) return 0;
  }
  for (int i = 0; i < s->nparams; i++) {
    LocalVar *p = scope_local(s, s->pnames[i]);
    if (!p || p->is_cell || !poll_scalar_ty(p->type)) return 0;
  }
  return 1;
}
int poll_pure_method(Compiler *c, int si) {
  if (g_promote_mode || !poll_sig_polls()) return 0;
  if (g_pure_n != c->nscopes) {
    int ns = c->nscopes;
    free(g_pure_cand); g_pure_cand = sp_xcalloc((size_t)ns + 1, 1); g_pure_n = ns;
    for (int t = 0; t < ns; t++) g_pure_cand[t] = (unsigned char)poll_pure_shape(c, t);
    for (int changed = 1; changed; ) {
      changed = 0;
      for (int t = 0; t < ns; t++)
        if (g_pure_cand[t] && !poll_pure_node(c, c->scopes[t].body, 1, 0)) { g_pure_cand[t] = 0; changed = 1; }
    }
    free(g_pure_short); g_pure_short = sp_xmalloc((size_t)ns + 1);
    memset(g_pure_short, -1, (size_t)ns + 1);
    free(g_chunk_cand); g_chunk_cand = sp_xcalloc((size_t)ns + 1, 1);
    for (int t = 0; t < ns; t++) g_chunk_cand[t] = (unsigned char)(!g_pure_cand[t] && poll_pure_shape(c, t));
    for (int changed = 1; changed; ) {
      changed = 0;
      for (int t = 0; t < ns; t++)
        if (g_chunk_cand[t] && !poll_pure_node(c, c->scopes[t].body, 1, 1)) { g_chunk_cand[t] = 0; changed = 1; }
    }
  }
  return !g_poll_env.uses_traps && si >= 0 && si < g_pure_n && g_pure_cand[si];
}
/* Does node n hold a while / until loop? */
static int poll_has_loop(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_while_or_until_kind(k)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (poll_has_loop(nt, _ch)) return 1; }
  return 0;
}
/* Does every call in node n reach only methods that run short (below)? A
   definition or a block in it is code of its own scope, not n's. */
static int poll_calls_short(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 1;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k) ||
      nt_is_block_kind(k)) return 1;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int cnt, first = nm ? poll_names_of(c, nm, &cnt) : 0;
    if (nm) for (int k = 0; k < cnt; k++) if (!poll_scope_short(c, g_poll_names[first + k].scope)) return 0;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (!poll_calls_short(c, _ch)) return 0; }
  return 1;
}
/* Does method t run short: no loop, on no call cycle, and only calls of
   methods that run short? A chunked loop calls only such (poll_pure_targets):
   one that reached a loop would run that method's pure region in the middle
   of a pass. On no cycle, t is not met again below itself. */
static int poll_scope_short(Compiler *c, int t) {
  if (t < 0 || t >= g_pure_n) return 0;
  if (g_pure_short[t] >= 0) return g_pure_short[t];
  g_pure_short[t] = 0;   /* met again while it is asked: not short */
  int ok = !poll_scope_on_cycle(c, t) && !poll_has_loop(c->nt, c->scopes[t].body) &&
           poll_calls_short(c, c->scopes[t].body);
  return g_pure_short[t] = (signed char)ok;
}
/* A pure method that may run long: on a call cycle or holding a loop. Only
   such a one is entered through the region-marking wrapper; a short one is
   left as it is (it never polled, and a wrapper per call costs more than it
   runs). */
int poll_pure_wrapped(Compiler *c, int si) {
  return poll_pure_method(c, si) && (poll_scope_on_cycle(c, si) || poll_has_loop(c->nt, c->scopes[si].body));
}
/* Is a while / until loop pure: its condition and body (no return) */
int poll_pure_loop(Compiler *c, int id) {
  if (g_promote_mode || !poll_sig_polls() || g_poll_env.uses_traps) return 0;
  (void)poll_pure_method(c, 0);
  const NodeTable *nt = c->nt;
  return poll_pure_node(c, nt_ref(nt, id, "predicate"), 0, 0) && poll_pure_node(c, nt_ref(nt, id, "statements"), 0, 0);
}
/* Is a chunked loop's test one that may be evaluated a second time: pure,
   storing nowhere, writing no local? */
static int poll_has_local_write(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (comp_is_local_write(k) || k == NK_LocalVariableOperatorWriteNode) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (poll_has_local_write(nt, _ch)) return 1; }
  return 0;
}
int poll_pred_quiet(Compiler *c, int pred) {
  return poll_pure_node(c, pred, 0, 0) && !poll_has_local_write(c->nt, pred);
}
/* Is a while / until loop one that is pure but for its stores to instance
   variables, writers and captured locals (see above)? It is emitted with an
   inner loop of SP_SIG_CHUNK passes, polled ahead of each, so it holds no
   loop (whose own poll would sit in the inner one); emit_while_chunked
   turns down one with a break. A program with threads or finalizers polls
   for those at each pass anyway. */
int poll_chunk_loop(Compiler *c, int id) {
  if (g_promote_mode || !poll_sig_polls() || g_poll_env.uses_threads || g_poll_env.uses_finalizers) return 0;
  (void)poll_pure_method(c, 0);
  const NodeTable *nt = c->nt;
  int pred = nt_ref(nt, id, "predicate"), body = nt_ref(nt, id, "statements");
  if (nt_loop_post(nt, id) || poll_has_loop(nt, pred) || poll_has_loop(nt, body)) return 0;
  return poll_pure_node(c, pred, 0, 1) && (body < 0 || poll_pure_node(c, body, 0, 1));
}
/* May a loop that runs `body`, a block's, poll once per SP_SIG_CHUNK passes: a body as poll_chunk_loop asks for? */
int poll_chunk_body(Compiler *c, int body) {
  if (g_promote_mode || !poll_sig_polls() || g_poll_env.uses_threads || g_poll_env.uses_finalizers) return 0;
  (void)poll_pure_method(c, 0);
  return body < 0 || (!poll_has_loop(c->nt, body) && poll_pure_node(c, body, 0, 1));
}

/* ---- methods that cannot collect ----
   A method whose body only reads and writes Integers, Floats, booleans and
   pointers to the program's objects (locals, instance variables, attribute
   readers and writers), computes on the scalars and calls such methods
   allocates nothing and has no safe point: no collection can run while it
   runs. A caller need not root a temp across a call of it (subtree_allocates),
   and its own roots guard nothing (gc_roots_take_back). It may still raise --
   on nil, an overflow, a zero division -- and a raise does allocate, but it
   leaves the method and the caller's expression for good, as the raise of a
   checked unwrap does.

   A method that polls is not one: a poll runs a collection asked of it
   (sp_gc_poll_run). So it holds no loop, and if it is on a call cycle, only a
   pure one (poll_pure_method), which does not poll. A program with threads
   (each poll a safe point where another thread may collect), finalizers
   (whose poll at each method's entry runs Ruby code), promoted Integers
   (whose arithmetic allocates) or a visibility changed by a name known when
   it runs (whose check at a call builds the ancestors) has none. */
static int nc_node(Compiler *c, int n);
/* A slot of a kind no move into or out of allocates or runs code: a scalar,
   or a pointer to one of the program's objects (NULL for nil) */
static int nc_slot_ty(Compiler *c, TyKind t) {
  return poll_scalar_ty(t) || (ty_is_object(t) && !comp_ty_value_obj(c, t));
}
/* No-collection checks compare the declared slot before codegen has
   chosen an optional scalar form. Keep this a slot-only lookup. */
static TyKind nc_ivar_type(Compiler *c, int cid, const char *name) {
  HolderRef h;
  return holder_ivar_slot(c, cid, name, IVS_INST | IVS_CLASS, &h) ? c->classes[cid].ivar_types[h.idx] : TY_UNKNOWN;
}
/* A value of node n of such a kind, or nil. (Its representation is not
   asked: an Integer or Float that holds its nil beside it is unwrapped with
   a raise and boxed with none, and asked this early the answer is kept for
   the emission, which may hold the value otherwise.) */
static int nc_val(Compiler *c, int n) {
  TyKind t = comp_ntype_settled(c, n);
  if (repr_as_ty(c, n) != t) return 0;
  if (t == TY_NIL) return 1;
  if (!nc_slot_ty(c, t)) return 0;
  /* a read narrowed past its slot's type is held in the slot's form */
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, n, "name");
  if (nt_kind(nt, n) == NK_LocalVariableReadNode) {
    Scope *sc = nm ? comp_scope_of(c, n) : NULL;
    LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
    return lv && !lv->is_cell && lv->type == t;
  }
  if (nt_kind(nt, n) == NK_InstanceVariableReadNode) {
    Scope *sc = nm ? comp_scope_of(c, n) : NULL;
    return sc && nc_ivar_type(c, sc->class_id, nm) == t;
  }
  return 1;
}
/* Does a value of type vt go into a slot of type st as it is? */
static int nc_same_slot(Compiler *c, TyKind st, TyKind vt) {
  return nc_slot_ty(c, st) && (vt == st || (vt == TY_NIL && ty_is_object(st)));
}
static int nc_kids(Compiler *c, int n) {
  int ch;
  for (NtChildIter ci = nt_children(c->nt, n); nt_child_next(c->nt, &ci, &ch); ) if (ch >= 0 && !nc_node(c, ch)) return 0;
  return 1;
}
static int nc_op(const char *nm) {
  static const char *const ops[] = { "+", "-", "*", "/", "%", "<", "<=", ">", ">=", "==", "!=", "!", "-@", NULL };
  for (int i = 0; ops[i]; i++) if (sp_streq(nm, ops[i])) return 1;
  return 0;
}
/* Call n, its receiver and its arguments */
static int nc_call(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, n, "name");
  if (!nm || nt_ref(nt, n, "block") >= 0 || nt_safe_nav(nt, n)) return 0;
  int recv = nt_ref(nt, n, "receiver"), args = nt_ref(nt, n, "arguments");
  int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  for (int i = 0; i < an; i++)
    if (nt_is_nonpos_arg_kind(nt_kind(nt, av[i])) || !nc_node(c, av[i]) || !nc_val(c, av[i])) return 0;
  int self_recv = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
  if (!self_recv && (!nc_node(c, recv) || !nc_val(c, recv))) return 0;
  TyKind nty = comp_ntype_settled(c, n), rt = recv >= 0 ? comp_ntype_settled(c, recv) : TY_VOID;
  if (!nc_val(c, n) && !ty_is_nil_or_void(nty)) return 0;
  int tg[CPT_MAX];
  int nt_ = cplan_targets(c, n, tg, CPT_MAX);
  if (nt_ < 0) return 0;
  /* a builtin operator on scalars, or a nil test of an object */
  if (nt_ == 0 && !self_recv && !an_user_defines_method(c, nm) &&
      !(sp_streq(nm, "!=") && an_user_defines_method(c, "=="))) {
    TyKind at = an == 1 ? comp_ntype_settled(c, av[0]) : TY_VOID;
    if ((rt == TY_INT || rt == TY_FLOAT) && nc_op(nm) && an <= 1 && (an == 0 || at == TY_INT || at == TY_FLOAT))
      return 1;
    if (rt == TY_BOOL && ((an == 0 && sp_streq(nm, "!")) ||
                          (an == 1 && at == TY_BOOL && (sp_streq(nm, "==") || sp_streq(nm, "!=")))))
      return 1;
    if (ty_is_object(rt) && an == 0 && (sp_streq(nm, "nil?") || sp_streq(nm, "!"))) return 1;
  }
  /* an attribute reader or writer of the receiver's class: a field */
  int cnt; poll_names_of(c, nm, &cnt);
  if (nt_ == 0 && cnt == 0 && !self_recv && ty_is_object(rt)) {
    int cid = ty_object_class(rt);
    if (cid < 0 || cid >= c->nclasses) return 0;
    ClassInfo *ci = &c->classes[cid];
    if (an == 0 && comp_is_reader(ci, nm)) return 1;
    const char *base = NULL;
    const char *ivn = NULL;
    if (an == 1 && (base = setter_base(nm)) != NULL && comp_is_writer(ci, base)) {
      ivn = ivar_name_of(base);
      return nc_same_slot(c, nc_ivar_type(c, cid, ivn), comp_ntype_settled(c, av[0]));
    }
    return 0;
  }
  /* methods of the program that cannot collect, each given the arguments
     in its parameters' own slots */
  if (nt_ == 0 || an_user_defines_method(c, "method_missing")) return 0;
  if (!self_recv && !ty_is_object(rt)) return 0;
  for (int k = 0; k < nt_; k++) {
    int t = tg[k];
    if (t < 0 || t >= g_nc_n || !g_nc_cand[t]) return 0;
    Scope *s = &c->scopes[t];
    if (s->nparams != an) return 0;
    for (int i = 0; i < an; i++) {
      LocalVar *p = scope_local(s, s->pnames[i]);
      if (!p || !nc_same_slot(c, p->type, comp_ntype_settled(c, av[i]))) return 0;
    }
  }
  return 1;
}
static int nc_node(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, n)) {
  case NK_IntegerNode: return !nt_str(nt, n, "bigval");
  case NK_FloatNode: case NK_TrueNode: case NK_FalseNode: case NK_NilNode: case NK_SelfNode:
  case NK_LocalVariableReadNode:
    return 1;
  case NK_InstanceVariableReadNode:
    return nc_val(c, n);
  case NK_LocalVariableWriteNode: {
    Scope *sc = comp_scope_of(c, n);
    const char *nm = nt_str(nt, n, "name");
    LocalVar *lv = sc && nm ? scope_local(sc, nm) : NULL;
    int v = nt_ref(nt, n, "value");
    if (!lv || lv->is_cell || v < 0) return 0;
    return nc_same_slot(c, lv->type, comp_ntype_settled(c, v)) && nc_node(c, v) && nc_val(c, v);
  }
  case NK_InstanceVariableWriteNode: {
    Scope *sc = comp_scope_of(c, n);
    const char *nm = nt_str(nt, n, "name");
    int v = nt_ref(nt, n, "value");
    return sc && v >= 0 && nc_same_slot(c, nc_ivar_type(c, sc->class_id, nm), comp_ntype_settled(c, v)) &&
           nc_node(c, v) && nc_val(c, v);
  }
  case NK_StatementsNode: case NK_ParenthesesNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode:
  case NK_AndNode: case NK_OrNode: case NK_ReturnNode: case NK_ArgumentsNode:
    return nc_kids(c, n);
  case NK_CallNode:
    return nc_call(c, n);
  default:
    return 0;
  }
}
static int nc_shape(Compiler *c, int si) {
  Scope *s = &c->scopes[si];
  if (s->def_node < 0 || !s->name || s->body < 0 || s->yields || s->is_proc_form || s->blk_param || s->is_cmethod) return 0;
  if (s->rest_idx >= 0 || s->kwrest_idx >= 0 || s->nrequired != s->nparams || s->ps_nkw || s->fwd_target1) return 0;
  if (s->env_host || s->is_ext_entry || s->entry != ENTRY_NONE || s->super_of || s->alias_of || s->is_lowered_yield) return 0;
  if (s->mixin_guarded || s->guard_behind || s->mixin_conditional) return 0;
  if (sp_streq(s->name, "initialize") || sp_streq(s->name, "inspect") || sp_streq(s->name, "to_s") ||
      sp_streq(s->name, "message") || sp_streq(s->name, "method_missing")) return 0;
  if (!method_is_void(s) && !nc_slot_ty(c, s->ret) && s->ret != TY_NIL) return 0;
  if (poll_scope_has_begin(c, si) || poll_has_loop(c->nt, s->body)) return 0;
  ScopeAbi abi = repr_scope_abi(c, si);
  if (abi.takes_self_cls) return 0;
  if (abi.takes_self) {
    if (s->class_id < 0 || s->class_id >= c->nclasses) return 0;
    const ClassInfo *ci = &c->classes[s->class_id];
    if (ci->is_value_type || ci->is_struct || ci->is_native_class || ci->is_singleton_of || abi.self_kind != SA_SELF_PTR) return 0;
  }
  for (int i = 0; i < s->nparams; i++) {
    LocalVar *p = scope_local(s, s->pnames[i]);
    if (!p || p->is_cell || !nc_slot_ty(c, p->type)) return 0;
  }
  /* the poll at the entry of a method on a call cycle */
  if (poll_sig_polls() && poll_scope_on_cycle(c, si) && !poll_pure_method(c, si)) return 0;
  return 1;
}
/* Can method si never collect (above)? */
int scope_cannot_collect(Compiler *c, int si) {
  if (g_promote_mode || g_poll_env.uses_threads || g_poll_env.uses_finalizers || poll_dedit_on(c)) return 0;
  if (g_nc_n != c->nscopes) {
    /* types under a view are one emission's: decide over the analysis's */
    if (poll_view_depth() > 0) return 0;
    int ns = c->nscopes;
    free(g_nc_cand); g_nc_cand = sp_xcalloc((size_t)ns + 1, 1); g_nc_n = ns;
    for (int t = 0; t < ns; t++) g_nc_cand[t] = (unsigned char)nc_shape(c, t);
    for (int changed = 1; changed; ) {
      changed = 0;
      for (int t = 0; t < ns; t++)
        if (g_nc_cand[t] && !nc_node(c, c->scopes[t].body)) { g_nc_cand[t] = 0; changed = 1; }
    }
  }
  return si >= 0 && si < g_nc_n && g_nc_cand[si];
}
int poll_plan_nc_ready(Compiler *c) {
  (void)scope_cannot_collect(c, -1);
  return g_nc_n == c->nscopes;
}
/* Can call n (its receiver and arguments with it) never collect? */
int call_cannot_collect(Compiler *c, int n) {
  (void)scope_cannot_collect(c, -1);
  if (g_nc_n != c->nscopes || g_promote_mode || g_poll_env.uses_threads || g_poll_env.uses_finalizers) return 0;
  return nc_call(c, n);
}
/* Is a statement an Integer or Float counting iterator whose block is pure
   (`(a..b).each { |i| s += i % 7 }`, `n.times`, `a.upto(b)`, `a.downto(b)`,
   `a.step(b, k)`, `(a..b).step(k)`)? Each is emitted as a C for loop over
   scalars, with no allocation, so the whole statement is a pure loop, marked
   around as a pure while is. reverse_each is not one (it builds an Array). */
int poll_pure_iter(Compiler *c, int id) {
  if (g_promote_mode || !poll_sig_polls() || g_poll_env.uses_traps) return 0;
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  if (!nm || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || recv < 0 || an_user_defines_method(c, nm)) return 0;
  int is_each = sp_streq(nm, "each"), is_step = sp_streq(nm, "step");
  if (!is_each && !is_step && !sp_streq(nm, "times") && !sp_streq(nm, "upto") && !sp_streq(nm, "downto")) return 0;
  (void)poll_pure_method(c, 0);
  int r = recv;
  while (nt_kind(nt, r) == NK_ParenthesesNode) {
    int bd = nt_ref(nt, r, "body"), bn = 0;
    const int *bb = bd >= 0 ? nt_arr(nt, bd, "body", &bn) : NULL;
    if (bn != 1) return 0;
    r = bb[0];
  }
  if (nt_kind(nt, r) == NK_RangeNode) {
    int lo = nt_ref(nt, r, "left"), hi = nt_ref(nt, r, "right");
    if (lo < 0 || hi < 0 || comp_ntype_settled(c, lo) != TY_INT || comp_ntype_settled(c, hi) != TY_INT) return 0;
    if (!poll_pure_node(c, lo, 0, 0) || !poll_pure_node(c, hi, 0, 0)) return 0;
  }
  else if (is_each || !poll_scalar_ty(comp_ntype_settled(c, r)) || comp_ntype_settled(c, r) == TY_BOOL || !poll_pure_node(c, r, 0, 0)) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; i < an; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (nt_is_nonpos_arg_kind(ak)) return 0;
    if (!poll_scalar_ty(comp_ntype_settled(c, av[i])) || comp_ntype_settled(c, av[i]) == TY_BOOL || !poll_pure_node(c, av[i], 0, 0)) return 0;
  }
  /* the block: plain parameters of a scalar kind, a body that is pure */
  int bp = nt_ref(nt, blk, "parameters");
  if (bp >= 0) {
    int pl = nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
    if (pl < 0) return 0;
    int rn = 0; const int *rq = nt_arr(nt, pl, "requireds", &rn);
    int on = 0; nt_arr(nt, pl, "optionals", &on);
    if (on || nt_ref(nt, pl, "rest") >= 0 || nt_ref(nt, pl, "block") >= 0 || nt_ref(nt, pl, "keyword_rest") >= 0) return 0;
    int kn = 0; nt_arr(nt, pl, "keywords", &kn);
    int pn = 0; nt_arr(nt, pl, "posts", &pn);
    if (kn || pn || rn > 1) return 0;
    Scope *sc = comp_scope_of(c, id);
    for (int i = 0; i < rn; i++) {
      if (nt_kind(nt, rq[i]) != NK_RequiredParameterNode) return 0;
      const char *pnm = nt_str(nt, rq[i], "name");
      LocalVar *lv = sc && pnm ? scope_local(sc, pnm) : NULL;
      if (!lv || lv->is_cell || !poll_scalar_ty(lv->type)) return 0;
    }
  }
  int body = nt_ref(nt, blk, "body");
  return body < 0 || poll_pure_node(c, body, 0, 0);
}
