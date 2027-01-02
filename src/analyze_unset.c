/* analyze_unset.c -- Definite assignment of scalar locals. */
#include "analyze_internal.h"
#include "call_plan.h"

/* ---- a scalar local read before any write ----

   A Ruby local exists from its first assignment in the source, and reads nil
   until a write runs. An Integer or Float slot started at 0 / 0.0, so a read
   no write has reached yet (`x = 5 if c; p x` with c false, a multiple
   assignment under a modifier `if`) answered 0. A read is covered when an
   earlier statement of a list around it writes the local on every path; any
   other read may see the slot unassigned. */
static int du_writes(Compiler *c, int n, const char *nm, int depth);
static int g_du_used_cplan_cur;
static int du_list_writes(Compiler *c, int stmts, const char *nm, int depth) {
  const NodeTable *nt = c->nt;
  int bn = 0; const int *b = stmts >= 0 ? nt_arr(nt, stmts, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) if (du_writes(c, b[i], nm, depth + 1)) return 1;
  return 0;
}
/* Does pattern `n` bind local `nm` when it matches? A pattern that binds
   a name binds it in every alternative it matches by (CRuby refuses a
   binding under `|`), so any target of the name in it is one. */
static int du_pattern_binds(const NodeTable *nt, int n, const char *nm, int depth) {
  if (n < 0 || depth > 64) return 0;
  if (nt_kind(nt, n) == NK_LocalVariableTargetNode) {
    const char *tn = nt_str(nt, n, "name");
    return tn && sp_streq(tn, nm);
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (du_pattern_binds(nt, _ch, nm, depth + 1)) return 1; }
  return 0;
}
/* Does evaluating node `n` write local `nm` on every path through it? */
static int du_writes(Compiler *c, int n, const char *nm, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 64) return 0;
  switch (nt_kind(nt, n)) {
  case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode:
  case NK_LocalVariableAndWriteNode: case NK_LocalVariableOperatorWriteNode:
  case NK_LocalVariableTargetNode: {
    const char *wn = nt_str(nt, n, "name");
    NodeKind wk = nt_kind(nt, n);
    /* `x &&= v` writes only an x already truthy: an unassigned one stays
       nil. (`x ||= v` writes a nil x, and `x += v` raises on one.) */
    if (wn && sp_streq(wn, nm)) return wk != NK_LocalVariableAndWriteNode;
    /* the value of `||=` and `&&=` runs only on one side of the test */
    if (wk == NK_LocalVariableOrWriteNode || wk == NK_LocalVariableAndWriteNode) return 0;
    return du_writes(c, nt_ref(nt, n, "value"), nm, depth + 1);
  }
  case NK_MultiWriteNode: case NK_MultiTargetNode: {
    const char *keys[] = { "lefts", "rights" };
    for (int k = 0; k < 2; k++) {
      int ln = 0; const int *l = nt_arr(nt, n, keys[k], &ln);
      for (int i = 0; i < ln; i++) if (du_writes(c, l[i], nm, depth + 1)) return 1;
    }
    int r = nt_ref(nt, n, "rest");
    if (r >= 0 && du_writes(c, nt_kind(nt, r) == NK_SplatNode ? nt_ref(nt, r, "expression") : r, nm, depth + 1))
      return 1;
    return du_writes(c, nt_ref(nt, n, "value"), nm, depth + 1);
  }
  case NK_StatementsNode: return du_list_writes(c, n, nm, depth);
  /* `case v in ...` (and `v => pat`, lowered to one) writes the name when
     every arm's pattern binds it or its body writes it, and the case has no
     else -- CRuby raises NoMatchingPatternError then -- or an else that
     writes it or raises */
  case NK_CaseMatchNode: {
    if (du_writes(c, nt_ref(nt, n, "predicate"), nm, depth + 1)) return 1;
    int wn = 0; const int *w = nt_arr(nt, n, "conditions", &wn);
    if (wn < 1) return 0;
    for (int i = 0; i < wn; i++)
      if (!du_pattern_binds(nt, nt_ref(nt, w[i], "pattern"), nm, depth + 1) &&
          !du_writes(c, nt_ref(nt, w[i], "statements"), nm, depth + 1)) return 0;
    int els = nt_ref(nt, n, "else_clause");
    if (els < 0) return 1;
    if (du_writes(c, els, nm, depth + 1)) return 1;
    int es = nt_ref(nt, els, "statements");
    int en = 0; const int *eb = es >= 0 ? nt_arr(nt, es, "body", &en) : NULL;
    if (!eb || en < 1 || nt_kind(nt, eb[en - 1]) != NK_CallNode) return 0;
    g_du_used_cplan_cur = 1;
    return cplan_kernel_diverges(c, eb[en - 1], -1, -1);
  }
  /* `v => [a, b]` binds the pattern's names, or raises */
  case NK_MatchRequiredNode:
    return du_writes(c, nt_ref(nt, n, "value"), nm, depth + 1) ||
           du_pattern_binds(nt, nt_ref(nt, n, "pattern"), nm, depth + 1);
  case NK_ParenthesesNode: return du_writes(c, nt_ref(nt, n, "body"), nm, depth + 1);
  /* a literal's elements all run, in order (`a = [r = 1r]`, `{k: (r = 1r)}`) */
  case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: {
    int en = 0; const int *el = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++) if (du_writes(c, el[i], nm, depth + 1)) return 1;
    return 0;
  }
  case NK_AssocNode:
    return du_writes(c, nt_ref(nt, n, "key"), nm, depth + 1) || du_writes(c, nt_ref(nt, n, "value"), nm, depth + 1);
  case NK_AssocSplatNode: return du_writes(c, nt_ref(nt, n, "value"), nm, depth + 1);
  case NK_SplatNode: return du_writes(c, nt_ref(nt, n, "expression"), nm, depth + 1);
  case NK_BeginNode: {
    /* an ensure always runs; a rescue can finish the begin without the
       body's write, but without one an exception skips what follows */
    int en = nt_ref(nt, n, "ensure_clause");
    if (en >= 0 && du_writes(c, nt_ref(nt, en, "statements"), nm, depth + 1)) return 1;
    if (nt_ref(nt, n, "rescue_clause") >= 0) return 0;
    return du_writes(c, nt_ref(nt, n, "statements"), nm, depth + 1);
  }
  case NK_IfNode: case NK_UnlessNode: {
    if (du_writes(c, nt_ref(nt, n, "predicate"), nm, depth + 1)) return 1;
    int els = nt_ref(nt, n, nt_kind(nt, n) == NK_IfNode ? "subsequent" : "else_clause");
    return els >= 0 && du_writes(c, nt_ref(nt, n, "statements"), nm, depth + 1) &&
           du_writes(c, els, nm, depth + 1);
  }
  case NK_ElseNode: return du_writes(c, nt_ref(nt, n, "statements"), nm, depth + 1);
  case NK_CaseNode: {
    if (du_writes(c, nt_ref(nt, n, "predicate"), nm, depth + 1)) return 1;
    int els = nt_ref(nt, n, "else_clause");
    if (els < 0 || !du_writes(c, els, nm, depth + 1)) return 0;
    int wn = 0; const int *w = nt_arr(nt, n, "conditions", &wn);
    for (int i = 0; i < wn; i++)
      if (!du_writes(c, nt_ref(nt, w[i], "statements"), nm, depth + 1)) return 0;
    return 1;
  }
  case NK_AndNode: case NK_OrNode: return du_writes(c, nt_ref(nt, n, "left"), nm, depth + 1);
  case NK_WhileNode: case NK_UntilNode: return du_writes(c, nt_ref(nt, n, "predicate"), nm, depth + 1);
  case NK_CallNode: {
    if (du_writes(c, nt_ref(nt, n, "receiver"), nm, depth + 1)) return 1;
    /* a safe navigation skips its arguments on a nil receiver */
    if (nt_safe_nav(nt, n)) return 0;
    int an; const int *av = nt_call_args(nt, n, &an);
    for (int i = 0; i < an; i++) if (du_writes(c, av[i], nm, depth + 1)) return 1;
    return 0;
  }
  default: return 0;
  }
}
/* Can the read `rd` of local `nm` run before any write of it? Walks out
   through the lists around it to the method (a def is the boundary: a
   local does not cross it), asking each list's statements ahead of the one
   holding the read. A block's body is walked through to the statements
   around the call that carries it. */
/* The first statement of list `stmts` that writes `nm` on every path, or
   the list's length: memoized per (list, name), so a long list read many
   times is scanned once per local (scale-test's flat programs). */
typedef struct { int *pos; char *done; } DUPos;
typedef struct { int stmts; const char *nm; int first; } DUMemo;
static DUMemo *du_memo; static int du_memo_cap, du_memo_n;
static struct {
  const Compiler *c;
  const NodeTable *par_nt, *nt;
  unsigned par_ver, ver;
  unsigned long par_edits, edits;
  int par_probe, in_probe;
  int par_count, count;
  unsigned par_drop_ver;   /* (the table's cuts and renumberings: a held map is rebuilt past one) */
  int *par;
  DUPos dp;
  unsigned char *ans;
  int ans_cap;
  unsigned ans_gen;
} g_du;
static void du_memo_clear(void) {
  if (du_memo && du_memo_n) {
    for (int k = 0; k < du_memo_cap; k++) du_memo[k].stmts = -1;
    du_memo_n = 0;
  }
}
static int du_first_write(Compiler *c, int stmts, const char *nm, int use_memo) {
  const NodeTable *nt = c->nt;
  if (!use_memo) {
    int bn = 0; const int *b = nt_arr(nt, stmts, "body", &bn);
    for (int i = 0; i < bn; i++) if (du_writes(c, b[i], nm, 0)) return i;
    return bn;
  }
  unsigned h = sp_strhash(nm) ^ ((unsigned)stmts * 2654435761u);
  if (du_memo_n * 2 >= du_memo_cap) {
    int ncap = du_memo_cap ? du_memo_cap * 2 : 1024;
    DUMemo *nm2 = sp_xcalloc((size_t)ncap, sizeof *nm2);
    for (int k = 0; k < ncap; k++) nm2[k].stmts = -1;
    for (int k = 0; k < du_memo_cap; k++) {
      if (du_memo[k].stmts < 0) continue;
      unsigned h2 = sp_strhash(du_memo[k].nm) ^ ((unsigned)du_memo[k].stmts * 2654435761u);
      unsigned j = h2 & (unsigned)(ncap - 1);
      while (nm2[j].stmts >= 0) j = (j + 1) & (unsigned)(ncap - 1);
      nm2[j] = du_memo[k];
    }
    free(du_memo); du_memo = nm2; du_memo_cap = ncap;
  }
  unsigned j = h & (unsigned)(du_memo_cap - 1);
  while (du_memo[j].stmts >= 0) {
    if (du_memo[j].stmts == stmts && sp_streq(du_memo[j].nm, nm)) return du_memo[j].first;
    j = (j + 1) & (unsigned)(du_memo_cap - 1);
  }
  int bn = 0; const int *b = nt_arr(nt, stmts, "body", &bn);
  int first = bn;
  int cplan0 = g_du_used_cplan_cur;
  g_du_used_cplan_cur = 0;
  for (int i = 0; i < bn; i++) if (du_writes(c, b[i], nm, 0)) { first = i; break; }
  int hit_cp = g_du_used_cplan_cur;
  g_du_used_cplan_cur = cplan0 | hit_cp;
  /* Skip caching results that consulted cplan_kernel_diverges (rare CaseMatchNode
     else-raise arms) so du_memo stays purely syntactic across fixpoint rounds. */
  if (!hit_cp) {
    du_memo[j].stmts = stmts; du_memo[j].nm = nm; du_memo[j].first = first; du_memo_n++;
  }
  return first;
}
void du_memo_free(void) {
  free(du_memo); du_memo = NULL; du_memo_cap = du_memo_n = 0;
  free(g_du.par); free(g_du.dp.pos); free(g_du.dp.done); free(g_du.ans);
  memset(&g_du, 0, sizeof g_du);
}
/* The parent of each node as the program's tree reaches it: a desugar can
   leave a detached node that still names a live child (the parentheses
   around a rewritten expression), and an_parent_map, which takes whichever
   referrer comes last, then walked a read up into that dead copy and found
   no write ahead of it. A node the program does not reach keeps
   an_parent_map's answer. */
int *du_parent_map(const NodeTable *nt) {
  int *par = an_parent_map(nt);
  if (!par) return NULL;
  char *seen = sp_xcalloc((size_t)nt->count + 1, 1);
  int *stack = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  NT_FOREACH_KIND(nt, NK_ProgramNode, root) {
    if (seen[root]) continue;
    int sp = 0;
    seen[root] = 1; par[root] = -1; stack[sp++] = root;
    while (sp > 0) {
      int n = stack[--sp];
      for (int i = 0; i < nt_num_refs(nt, n); i++) {
        int ch = nt_ref_at(nt, n, i);
        if (ch < 0 || ch >= nt->count || seen[ch]) continue;
        seen[ch] = 1; par[ch] = n; stack[sp++] = ch;
      }
      for (int i = 0; i < nt_num_arrs(nt, n); i++) {
        int an = 0; const int *av = nt_arr_at(nt, n, i, &an);
        for (int k = 0; k < an; k++) {
          int ch = av[k];
          if (ch < 0 || ch >= nt->count || seen[ch]) continue;
          seen[ch] = 1; par[ch] = n; stack[sp++] = ch;
        }
      }
    }
  }
  free(seen); free(stack);
  return par;
}
/* Does block or lambda `blk` take `nm` as a parameter? Its body reads the
   value the call binds; a block-local (`|x; t|`) starts nil, so it is not
   one. */
static int du_param_binds(const NodeTable *nt, int n, const char *nm, int depth) {
  if (n < 0 || depth > 32) return 0;
  NodeKind ty_k = nt_kind(nt, n);
  if (ty_k == NK_BlockLocalVariableNode) return 0;
  if (nt_is_param_kind(ty_k)) {
    const char *pn = nt_str(nt, n, "name");
    if (pn && sp_streq(pn, nm)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (du_param_binds(nt, _ch, nm, depth + 1)) return 1; }
  return 0;
}
/* Where each statement sits in the list it belongs to (its parent in `par`),
   filled one list at a time on first need: asked by a scan of the list for
   every read, a long body read many times cost its length per read. -1 for
   a node not in its parent's list. */
static int du_stmt_index(const NodeTable *nt, const int *par, DUPos *dp, int p, int cur) {
  if (!dp->done[p]) {
    int bn = 0; const int *b = nt_arr(nt, p, "body", &bn);
    for (int i = 0; i < bn; i++)
      if (b[i] >= 0 && b[i] < nt->count && par[b[i]] == p && dp->pos[b[i]] < 0) dp->pos[b[i]] = i;
    dp->done[p] = 1;
  }
  return dp->pos[cur];
}
/* While held, the parent map is kept as it is for the nodes it covers and
   extended over the ones added since, instead of being rebuilt after every
   edit of the table: a pass that rewrites one call and then asks about a
   read beside it, site after site (the dynamic send's arms), adds
   statements ahead of the read and moves none of the writes the read
   follows, so the program as it was read answers. A node added since takes
   the parent the table holds for it, and a list a new statement joined is
   read again for its positions. Holds nest. */
static int du_hold_depth;
void du_hold(int on) {
  if (on) du_hold_depth++;
  else if (du_hold_depth > 0) du_hold_depth--;
}
static void du_extend_par(const NodeTable *nt, unsigned pver, unsigned long pedits) {
  int n0 = g_du.par_count, n1 = nt->count;
  if (n1 > n0) {
    const int *tpar = nt_parents((NodeTable *)nt);
    g_du.par = sp_xrealloc(g_du.par, sizeof(int) * ((size_t)n1 + 1));
    g_du.dp.pos = sp_xrealloc(g_du.dp.pos, sizeof(int) * ((size_t)n1 + 1));
    g_du.dp.done = sp_xrealloc(g_du.dp.done, (size_t)n1 + 1);
    for (int i = n0; i < n1; i++) { g_du.par[i] = tpar ? tpar[i] : -1; g_du.dp.pos[i] = -1; g_du.dp.done[i] = 0; }
    for (int i = n0; i < n1; i++) {
      int p = g_du.par[i];
      if (p < 0 || p >= n0 || !g_du.dp.done[p]) continue;
      int bn = 0; const int *b = nt_arr(nt, p, "body", &bn);
      for (int k = 0; k < bn; k++) if (b[k] >= 0 && b[k] < n1) g_du.dp.pos[b[k]] = -1;
      g_du.dp.done[p] = 0;
    }
    /* (a node the map covers that a new node took as a child, a receiver moved
       under the sequence that stands for its call: the new node is its parent
       now, and the list it left reads its positions again) */
    for (int p = n0; p < n1; p++) {
      int ch;
      for (NtChildIter it = nt_children(nt, p); nt_child_next(nt, &it, &ch); ) {
        if (ch < 0 || ch >= n0 || g_du.par[ch] == p) continue;
        int old = g_du.par[ch];
        g_du.par[ch] = p; g_du.dp.pos[ch] = -1;
        if (old >= 0 && old < n1) g_du.dp.done[old] = 0;
      }
    }
  }
  /* (the children the swaps since handed to the other node: the one this map
     named as a child's parent gives way to the other, and the lists it left
     and joined read again for their positions) */
  for (int i = 0; i < nt->nswaps; i++) {
    int ch = nt->swaps[3 * i], from = nt->swaps[3 * i + 1], to = nt->swaps[3 * i + 2];
    if (ch < 0 || ch >= n1 || to < 0 || to >= n1 || g_du.par[ch] != from) continue;
    g_du.par[ch] = to; g_du.dp.pos[ch] = -1; g_du.dp.done[to] = 0; g_du.dp.done[from] = 0;
  }
  nt_swap_watch((NodeTable *)nt);
  g_du.par_ver = pver; g_du.par_edits = pedits; g_du.par_count = n1; g_du.par_drop_ver = nt->kind_drop_ver;
}
/* The walk needs the parent map to prove that a write covers a read. */
static void du_ensure_par(const NodeTable *nt) {
  unsigned pver = nt->version;
  int in_probe = an_nt_in_probe();
  unsigned long pedits = (in_probe ? nt->edits : an_nt_net_edits(nt)) - nt->int_edits;
  if (g_du.par && g_du.par_nt == nt && g_du.par_ver == pver &&
      g_du.par_edits == pedits && g_du.par_probe == in_probe && g_du.par_count == nt->count)
    return;
  if (du_hold_depth > 0 && g_du.par && g_du.par_nt == nt && g_du.par_probe == in_probe &&
      (g_du.par_drop_ver == nt->kind_drop_ver ||
       /* (drops that were swaps, each logged: the map trades their children below) */
       (!nt->swaps_over && g_du.par_drop_ver + (unsigned)nt->nswap_events == nt->kind_drop_ver)) &&
      nt->count >= g_du.par_count) {
    du_extend_par(nt, pver, pedits);
    return;
  }
  free(g_du.par); free(g_du.dp.pos); free(g_du.dp.done);
  g_du.par = du_parent_map(nt);
  if (!g_du.par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  g_du.dp.pos = sp_xmalloc(sizeof(int) * ((size_t)nt->count + 1));
  g_du.dp.done = sp_xcalloc((size_t)nt->count + 1, 1);
  for (int k = 0; k < nt->count; k++) g_du.dp.pos[k] = -1;
  g_du.par_nt = nt; g_du.par_ver = pver; g_du.par_edits = pedits;
  g_du.par_probe = in_probe; g_du.par_count = nt->count; g_du.par_drop_ver = nt->kind_drop_ver;
  nt_swap_watch((NodeTable *)nt);
}
int du_read_maybe_unset(Compiler *c, int rd, const char *nm) {
  const NodeTable *nt = c->nt;
  if (rd < 0 || rd >= nt->count) return 1;
  du_ensure_par(nt);
  int use_memo = cplan_plain_ctx() && an_ie_class_id < 0 && !c->ie_map.poly_else;
  int can_cache_ans = 0;
  unsigned ag = 0;
  if (use_memo) {
    int in_probe = an_nt_in_probe();
    unsigned long nedits = in_probe ? nt->edits : an_nt_net_edits(nt);
    if (g_du.c != c || g_du.nt != nt || g_du.ver != nt->version ||
        g_du.edits != nedits || g_du.in_probe != in_probe || g_du.count != nt->count) {
      du_memo_clear();
      if (nt->count > g_du.ans_cap) {
        free(g_du.ans);
        int ncap = g_du.ans_cap ? g_du.ans_cap * 2 : 1024;
        while (ncap < nt->count) ncap *= 2;
        g_du.ans = sp_xcalloc((size_t)ncap, 1);
        g_du.ans_cap = ncap;
      } else if (g_du.ans && nt->count > 0) {
        memset(g_du.ans, 0, (size_t)nt->count);
      }
      g_du.c = c; g_du.nt = nt; g_du.ver = nt->version;
      g_du.edits = nedits; g_du.in_probe = in_probe; g_du.count = nt->count;
      g_du.ans_gen++;
    }
    const char *rn = nt_str(nt, rd, "name");
    can_cache_ans = rn && nm && sp_streq(rn, nm);
    if (can_cache_ans && g_du.ans && g_du.ans[rd]) return g_du.ans[rd] - 1;
    ag = g_du.ans_gen;
  }
  const int *par = g_du.par;
  DUPos *dp = &g_du.dp;
  g_du_used_cplan_cur = 0;
  int res = 1;
  int cur = rd, below = -1;
  for (int guard = 0; guard < 4096; guard++) {
    int p = par[cur];
    if (p < 0) { res = 1; break; }
    NodeKind pk = nt_kind(nt, p);
    if (nt_is_scope_owner_kind(pk)) { res = 1; break; }
    /* a block's body reads what the call bound to its parameters, the
       parameter a loop the block was lowered into writes */
    if ((nt_is_block_kind(pk)) && nt_ref(nt, p, "body") == cur &&
        du_param_binds(nt, nt_ref(nt, p, "parameters"), nm, 0)) { res = 0; break; }
    /* `if x in [a, b]`: the then-branch runs after the match bound */
    if (pk == NK_IfNode && nt_ref(nt, p, "statements") == cur) {
      int pr = nt_ref(nt, p, "predicate");
      if (pr >= 0 && nt_kind(nt, pr) == NK_MatchPredicateNode &&
          du_pattern_binds(nt, nt_ref(nt, pr, "pattern"), nm, 0)) { res = 0; break; }
    }
    /* an `in` arm's body, and its guard (`in n if n > 5`), run after its
       pattern bound */
    if (pk == NK_InNode && du_pattern_binds(nt, nt_ref(nt, p, "pattern"), nm, 0)) {
      int pat = nt_ref(nt, p, "pattern");
      if (nt_ref(nt, p, "statements") == cur) { res = 0; break; }
      if (pat == cur && (nt_is_cond_kind(nt_kind(nt, pat))) &&
          nt_ref(nt, pat, "predicate") == below) { res = 0; break; }
    }
    if (pk == NK_StatementsNode) {
      int bn = 0;
      const int *b = nt_arr(nt, p, "body", &bn);
      int at = du_stmt_index(nt, par, dp, p, cur), near = 0;
      /* (a held map's node the list no longer holds, a call a rewrite moved under a sequence of its own: the list
         says nothing of the read, which climbs on) */
      if (at < 0 && du_hold_depth > 0) { below = cur; cur = p; continue; }
      /* (a copy's locals are written just ahead of their reads, in a list that may hold a thousand copies) */
      for (int i = at - 1; i >= 0 && i >= at - 8 && !near; i--) near = du_writes(c, b[i], nm, 0);
      if (near) { res = 0; break; }
      int first = du_first_write(c, p, nm, use_memo);
      /* the read inside or before that write's own statement is not covered */
      if (at >= 0 && at <= first) first = -1;
      if (first >= 0 && first < bn) { res = 0; break; }   /* a write ahead of the read's statement */
    }
    below = cur;
    cur = p;
  }
  int end_probe = an_nt_in_probe();
  if (use_memo && !g_du_used_cplan_cur && g_du.ans_gen == ag &&
      can_cache_ans && g_du.ans && rd < g_du.ans_cap &&
      g_du.ver == nt->version && g_du.in_probe == end_probe &&
      g_du.edits == (end_probe ? nt->edits : an_nt_net_edits(nt)) &&
      g_du.count == nt->count)
    g_du.ans[rd] = (unsigned char)(res + 1);
  return res;
}
