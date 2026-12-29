/* analyze_desugar_md_guard.c -- class-body `def m ... end unless method_defined?(:m)`
   guard desugaring, split out of analyze_desugar.c. */
#include "analyze_internal.h"
#include "builtin_names.h"
#include <stdlib.h>
#include <string.h>

/* ---- `def m ... end unless method_defined?(:m)` in a class body ----
   The guard runs where it stands: the def happens only when nothing has
   defined the method by then -- an earlier def in this or another body of
   the class (or module), or in a superclass, by the program's text. Each
   guard is answered in program order and replaced by its statements or
   dropped, so a def an earlier guard dropped does not count. A private
   method is not defined to method_defined?. Only a bare or
   `self.` method_defined? / public_method_defined? with a literal name is
   answered; anything else keeps its runtime refusal. */
static const char *dum_top_builtin_name(const NodeTable *nt, const int *par, int cls);

/* True if `site` is lexically at top level or nested directly inside ::Object
   (so bare `class String` or `Object::String` reopens ::String). */
static int dum_in_top_or_object(const NodeTable *nt, const int *par, int site) {
  if (!par) return 1;
  int hdr = elab_lexical_header(nt, par, site);
  if (hdr < 0) return 1;
  const char *hn = dum_top_builtin_name(nt, par, hdr);
  return hn && sp_streq(hn, "Object");
}

static const char *dum_builtin_const_name(const NodeTable *nt, const int *par, int site, int cp) {
  if (cp < 0) return NULL;
  NodeKind ck = nt_kind(nt, cp);
  const char *nm = NULL;
  if (ck == NK_ConstantPathNode) {
    int p = nt_ref(nt, cp, "parent");
    if (p >= 0) {
      NodeKind pk = nt_kind(nt, p);
      int is_obj = (pk == NK_ConstantReadNode &&
                    (nt_int(nt, p, "root_anchored", 0) || dum_in_top_or_object(nt, par, site)) &&
                    nt_name_is(nt, p, SYM_OBJECT)) ||
                   (pk == NK_ConstantPathNode && nt_ref(nt, p, "parent") < 0 &&
                    nt_name_is(nt, p, SYM_OBJECT));
      if (!is_obj) return NULL;
    }
    nm = nt_str(nt, cp, "name");
  } else if (ck == NK_ConstantReadNode) {
    if (!nt_int(nt, cp, "root_anchored", 0) && !dum_in_top_or_object(nt, par, site)) return NULL;
    nm = nt_str(nt, cp, "name");
  }
  return nm && (is_builtin_class_name(nm) || is_builtin_module_name(nm)) ? nm : NULL;
}

static const char *dum_top_builtin_name(const NodeTable *nt, const int *par, int cls) {
  return dum_builtin_const_name(nt, par, cls, nt_ref(nt, cls, "constant_path"));
}

/* Does explicit receiver `recv` at `site` target builtin `target`?
   Returns 1 if definitely ::target, 2 if bare `target` inside a nested scope
   that might shadow it, 0 if it does not name `target`. */
static int dum_recv_matches_builtin(const NodeTable *nt, const int *par, int site, int recv, const char *target) {
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  if (rk == NK_ConstantPathNode) {
    const char *nm = nt_str(nt, recv, "name");
    if (!nm || !sp_streq(nm, target)) return 0;
    int p = nt_ref(nt, recv, "parent");
    if (p < 0) return 1;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ConstantPathNode && nt_ref(nt, p, "parent") < 0 && nt_name_is(nt, p, SYM_OBJECT))
      return 1;
    if (pk == NK_ConstantReadNode && nt_name_is(nt, p, SYM_OBJECT))
      return (nt_int(nt, p, "root_anchored", 0) || dum_in_top_or_object(nt, par, site)) ? 1 : 2;
    return 0;
  }
  if (rk == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, recv, "name");
    if (!nm || !sp_streq(nm, target)) return 0;
    if (nt_int(nt, recv, "root_anchored", 0) || dum_in_top_or_object(nt, par, site)) return 1;
    int hdr = par ? elab_lexical_header(nt, par, site) : -1;
    const char *hn = hdr >= 0 ? dum_top_builtin_name(nt, par, hdr) : NULL;
    if (hn && sp_streq(hn, target)) return 1;
    return 2;
  }
  return 0;
}

static const char *dum_super_builtin_name(const NodeTable *nt, const int *par, int cls) {
  return dum_builtin_const_name(nt, par, cls, nt_ref(nt, cls, "superclass"));
}

static int dum_is_cond_node(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_BeginNode) return nt_ref(nt, id, "rescue_clause") >= 0;
  return k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_CaseMatchNode ||
         k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_AndNode ||
         k == NK_OrNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_RescueNode ||
         k == NK_RescueModifierNode || k == NK_ElseNode || k == NK_WhenNode || k == NK_InNode;
}

/* Is `id` conditionally or lazily executed after accounting for guards already
   folded to keep their arm (`gdec[g] == 1`)? Checks `elab_point_of` (which
   rejects both method bodies and LR_LATE lambdas/deferred blocks) as well as
   `saw_cond`, `elab_point_may`, and `elab_point_partial`. */
static int dum_node_may(Compiler *c, const NodeTable *nt, const int *par, const signed char *gdec, int n0, int id) {
  if (!par || !gdec)
    return elab_point_of(c, id).region < 0 || elab_point_may(c, id) || elab_point_partial(c, id);
  int cur = id, saw_cond = 0, via_kept = -1;
  while (cur >= 0 && cur < n0) {
    int p = par[cur];
    if (p < 0 || p >= n0) break;
    if (gdec[p] == 1 && nt_is_cond_kind(nt_kind(nt, p)) && cur == nt_ref(nt, p, "statements")) {
      if (saw_cond) return 1;
      via_kept = p;
      cur = p;
      continue;
    }
    if (gdec[p] == 2 && nt_kind(nt, p) == NK_IfNode && cur == nt_ref(nt, p, "subsequent")) {
      if (saw_cond) return 1;
      via_kept = p;
      cur = p;
      continue;
    }
    if (nt_kind(nt, p) == NK_ElseNode) {
      int gp = par[p];
      if (gp >= 0 && gp < n0 && gdec[gp] == 2 && nt_is_cond_kind(nt_kind(nt, gp)) &&
          p == nt_ref(nt, gp, nt_kind(nt, gp) == NK_UnlessNode ? "else_clause" : "subsequent")) {
        if (saw_cond) return 1;
        via_kept = gp;
        cur = gp;
        continue;
      }
    }
    if (dum_is_cond_node(nt, p)) saw_cond = 1;
    cur = p;
  }
  if (via_kept >= 0)
    return saw_cond || elab_point_of(c, via_kept).region < 0 ||
           elab_point_may(c, via_kept) || elab_point_partial(c, via_kept);
  return saw_cond || elab_point_of(c, id).region < 0 || elab_point_may(c, id) || elab_point_partial(c, id);
}

enum { DUM_DEF = 1, DUM_VIS = 2, DUM_UNDEF = 3, DUM_REMOVE = 4 };

typedef struct {
  int ord;
  int vis;    /* BVIS_*, or 0 when visibility is uncertain (conditional section word) */
  int kind;
  int may;
} DumEv;

static int dum_node_file(const NodeTable *nt, int id) {
  long long s = nt_int(nt, id, "node_src_file", -1);
  if (s < 0) s = nt_int(nt, id, "node_file", 0);
  return (int)s;
}

/* For each non-entry file f > 0 not yet in region 0 (e.g. a mid-body require
   before prog_settle_files runs), find its unique unconditional LoadNode if one
   exists; -1 if required in multiple places, dynamically/via candidates,
   conditionally, lazily (LR_BODY/LR_LATE), or along a cyclic require chain. */
static int *dum_build_uniq_loads(Compiler *c, int *nfiles_out) {
  const NodeTable *nt = c->nt;
  int nf = nt_nroots(nt);
  if (nfiles_out) *nfiles_out = nf;
  if (nf < 2) return NULL;
  int *u = sp_xmalloc(sizeof(int) * (size_t)nf);
  for (int f = 0; f < nf; f++) u[f] = -1;
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    if (require_is_computed(nt, call)) {
      free(u);
      return NULL;   /* computed require may load any file earlier */
    }
  }
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    if (prog_load_open(nt, ld)) {
      free(u);
      return NULL;   /* open dynamic require may load any file earlier */
    }
    int nc = prog_load_ncand(nt, ld);
    for (int k = 0; k < nc; k++) {
      int cf = prog_load_cand(nt, ld, k);
      if (cf > 0 && cf < nf) u[cf] = -2;
    }
    int tf = (int)nt_int(nt, ld, "target_file", -1);
    if (tf <= 0 || tf >= nf) continue;
    int ok = elab_point_of(c, ld).region >= 0 &&
             !elab_point_may(c, ld) && !elab_point_partial(c, ld);
    if (!ok || u[tf] != -1) u[tf] = -2;   /* ambiguous, conditional, or deferred */
    else u[tf] = ld;
  }
  for (int f = 0; f < nf; f++) if (u[f] < 0) u[f] = -1;
  /* Invalidate any file on or reaching a cycle in u[] so parent chains form a
     strict forest and dum_order is antisymmetric and acyclic. */
  unsigned char *state = sp_xcalloc((size_t)nf, 1); /* 0=new, 1=visiting, 2=ok, 3=cyc */
  int *path = sp_xmalloc(sizeof(int) * (size_t)nf);
  for (int f = 1; f < nf; f++) {
    if (state[f] || u[f] < 0) continue;
    int np = 0, cur = f, bad = 0;
    while (cur > 0 && cur < nf && u[cur] >= 0) {
      if (state[cur] == 1 || state[cur] == 3) { bad = 1; break; }
      if (state[cur] == 2) break;
      state[cur] = 1;
      path[np++] = cur;
      cur = dum_node_file(nt, u[cur]);
    }
    for (int k = 0; k < np; k++) {
      state[path[k]] = bad ? 3 : 2;
      if (bad) u[path[k]] = -1;
    }
  }
  free(path);
  free(state);
  return u;
}

typedef struct {
  int node;
  LoadPoint pt;
} DumChainStep;

/* Build the load chain of `node` from innermost region outward across unique
   unconditional load sites, recording the innermost node in each region. */
static int dum_load_chain(Compiler *c, const int *uniq_load, int nfiles, int node,
                          DumChainStep *out, int cap) {
  const NodeTable *nt = c->nt;
  LoadPoint p = elab_point_from(c, node);
  if (p.region < 0 || cap <= 0) return 0;
  int n = 0;
  out[n++] = (DumChainStep){ node, p };
  int cur = node;
  int seen_f[32], nseen = 0;
  for (int step = 0; step < 32 && uniq_load && p.region > 0 && n < cap; step++) {
    int f = dum_node_file(nt, cur);
    if (f <= 0 || f >= nfiles || uniq_load[f] < 0) break;
    int cyc = 0;
    for (int k = 0; k < nseen; k++) if (seen_f[k] == f) { cyc = 1; break; }
    if (cyc) return 1;   /* defensive: never climb across a cycle */
    seen_f[nseen++] = f;
    cur = uniq_load[f];
    p = elab_point_from(c, cur);
    if (p.region < 0) break;
    int have_reg = 0;
    for (int k = 0; k < n; k++) if (out[k].pt.region == p.region) { have_reg = 1; break; }
    if (!have_reg) out[n++] = (DumChainStep){ cur, p };
  }
  return n;
}

static int dum_order(Compiler *c, const int *uniq_load, int nfiles, int a, int b) {
  if (a == b) return PROG_SAME;
  LoadPoint pa = elab_point_from(c, a), pb = elab_point_from(c, b);
  if (pa.region < 0 || pb.region < 0) return PROG_UNKNOWN;
  if (pa.region == pb.region) return elab_order(c, a, b);
  if (!uniq_load) return PROG_UNKNOWN;
  DumChainStep ca[32], cb[32];
  int na = dum_load_chain(c, uniq_load, nfiles, a, ca, 32);
  int nb = dum_load_chain(c, uniq_load, nfiles, b, cb, 32);
  for (int i = 0; i < na; i++) {
    for (int j = 0; j < nb; j++) {
      if (ca[i].pt.region != cb[j].pt.region) continue;
      if (ca[i].pt.seq != cb[j].pt.seq)
        return ca[i].pt.seq < cb[j].pt.seq ? PROG_BEFORE : PROG_AFTER;
      if (ca[i].node == cb[j].node) return PROG_UNKNOWN;
      return elab_order(c, ca[i].node, cb[j].node);
    }
  }
  return PROG_UNKNOWN;
}

static void dum_sort_by_elab_key(Compiler *c, int *idx, int n, const int *node_of) {
  long long *key = sp_xmalloc(sizeof(long long) * (size_t)n);
  for (int i = 0; i < n; i++) key[i] = elab_sort_key(c, node_of[idx[i]]);
  for (int i = 1; i < n; i++) {
    int ci = idx[i], j = i - 1;
    long long ck = key[i];
    while (j >= 0 && key[j] > ck) {
      idx[j + 1] = idx[j];
      key[j + 1] = key[j];
      j--;
    }
    idx[j + 1] = ci;
    key[j + 1] = ck;
  }
  free(key);
}

static void dum_sort_by_order(Compiler *c, const int *uniq_load, int nfiles, int *idx, int n, const int *node_of) {
  if (n <= 1) return;
  /* Fast path: when all nodes live in the same placed region (or no cross-file
     unique load map exists), elab_sort_key matches elab_order exactly,
     including BEGIN blocks and settled files. */
  if (!uniq_load) { dum_sort_by_elab_key(c, idx, n, node_of); return; }
  int r0 = elab_point_from(c, node_of[idx[0]]).region;
  if (r0 >= 0) {
    int same_r = 1;
    for (int i = 1; i < n; i++)
      if (elab_point_from(c, node_of[idx[i]]).region != r0) { same_r = 0; break; }
    if (same_r) { dum_sort_by_elab_key(c, idx, n, node_of); return; }
  }
  /* Topological sort over the strict partial order dum_order: use elab_sort_key
     only to choose among elements with no remaining proven predecessor. */
  int *orig = sp_xmalloc(sizeof(int) * (size_t)n);
  long long *key = sp_xmalloc(sizeof(long long) * (size_t)n);
  int *indeg = sp_xcalloc((size_t)n, sizeof(int));
  unsigned char *used = sp_xcalloc((size_t)n, 1);
  for (int i = 0; i < n; i++) {
    orig[i] = idx[i];
    key[i] = elab_sort_key(c, node_of[orig[i]]);
  }
  for (int i = 0; i < n; i++) {
    int ni = node_of[orig[i]];
    for (int j = 0; j < n; j++) {
      if (i == j) continue;
      if (dum_order(c, uniq_load, nfiles, ni, node_of[orig[j]]) == PROG_BEFORE)
        indeg[j]++;
    }
  }
  for (int out = 0; out < n; out++) {
    int best = -1;
    for (int i = 0; i < n; i++) {
      if (used[i]) continue;
      if (best < 0 || indeg[i] < indeg[best] ||
          (indeg[i] == indeg[best] && key[i] < key[best]))
        best = i;
    }
    used[best] = 1;
    idx[out] = orig[best];
    int nb = node_of[orig[best]];
    for (int j = 0; j < n; j++) {
      if (used[j] || indeg[j] <= 0) continue;
      if (dum_order(c, uniq_load, nfiles, nb, node_of[orig[j]]) == PROG_BEFORE)
        indeg[j]--;
    }
  }
  free(orig); free(key); free(indeg); free(used);
}

typedef struct {
  Compiler *c;
  const int *par;
  const signed char *gdec;
  int n0;
  const int *uniq_load;
  int nfiles;
  const char *m;
  int before;
  int placed;
  int same_body;
  int body_may;
  int unknown_order;
  int region_uncertain;
  int sect;
  int sect_may;
  DumEv *evs;
  int nev, cap;
} DumCollect;

static int dum_precedes(const DumCollect *dc, int ord) {
  if (ord == dc->before) return 0;
  if (dc->unknown_order) return 1;
  if (!dc->placed) return dc->same_body && ord < dc->before;
  if (elab_point_from(dc->c, ord).region < 0) return dc->same_body && ord < dc->before;
  return dum_order(dc->c, dc->uniq_load, dc->nfiles, ord, dc->before) == PROG_BEFORE;
}

static void dum_push_ev(DumCollect *dc, int ord, int vis, int kind, int may) {
  if (dc->unknown_order) {
    dc->region_uncertain = 1;
    return;
  }
  if (!dum_precedes(dc, ord)) return;
  SP_VEC_ENSURE(dc->evs, dc->cap, dc->nev + 1, 8);
  dc->evs[dc->nev++] = (DumEv){ ord, vis, kind, may };
}

/* Returns 1 if literal arg/array matches `m`, 0 if all literal elements miss,
   -1 if any element is non-literal (might match `m` at runtime). */
static int dum_arg_match_kind(const NodeTable *nt, int arg, const char *m) {
  int ec = 0;
  const int *el = nt_kind(nt, arg) == NK_ArrayNode ? nt_arr(nt, arg, "elements", &ec) : NULL;
  int matched = 0;
  for (int e = 0; e < (el ? ec : 1); e++) {
    int item = el ? el[e] : arg;
    const char *ln = vis_arg_name(nt, item);
    if (!ln) return -1;
    if (sp_streq(ln, m)) matched = 1;
  }
  return matched;
}

/* Visibility word (private/protected/public/module_function) with no receiver
   or `self.` receiver. */
static int dum_vis_word(const NodeTable *nt, int n) {
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") >= 0) return 0;
  int recv = nt_ref(nt, n, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
  const char *cn = nt_str(nt, n, "name");
  int v = cn ? visibility_of_name(cn) : 0;
  return v == BVIS_MODULE_FUNCTION ? BVIS_PRIVATE : v;
}

/* Does call `n` define `m` via attr_*, define_method, or alias_method?
   Returns 1 for definite literal def (attr_*, define_method),
   -1 if alias_method matches or any argument is non-literal, 0 otherwise. */
static int dum_macro_def_kind(const NodeTable *nt, int n, const char *m) {
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, n, "name");
  if (!cn) return 0;
  int an = 0; const int *av = nt_call_args(nt, n, &an);
  if (is_alias_method_name(cn)) {
    if (an < 1) return 0;
    return dum_arg_match_kind(nt, av[0], m) != 0 ? -1 : 0;
  }
  if (is_define_method_name(cn)) {
    if (an < 1) return 0;
    int mk = dum_arg_match_kind(nt, av[0], m);
    return mk < 0 ? -1 : mk;
  }
  if (!is_attr_name(cn)) return 0;
  if (sp_streq(cn, "attr")) {
    if (an < 1) return 0;
    const char *v = vis_arg_name(nt, av[0]);
    if (!v) return -1;
    if (an == 1) return sp_streq(v, m) ? 1 : 0;
    if (an == 2) {
      NodeKind k2 = nt_kind(nt, av[1]);
      if (k2 == NK_TrueNode || k2 == NK_FalseNode || k2 == NK_NilNode) {
        size_t vl = strlen(v);
        int w = k2 == NK_TrueNode;
        return (sp_streq(v, m) || (w && !strncmp(v, m, vl) && sp_streq(m + vl, "="))) ? 1 : 0;
      }
    }
    return -1;   /* runtime writability flag or multi-name Ruby 3 `attr :a, :b` */
  }
  int w = is_attr_writer_family(cn), r = !sp_streq(cn, "attr_writer");
  int hit = 0;
  for (int a = 0; a < an; a++) {
    const char *v = vis_arg_name(nt, av[a]);
    if (!v) return -1;
    size_t vl = strlen(v);
    if ((r && sp_streq(v, m)) || (w && !strncmp(v, m, vl) && sp_streq(m + vl, "="))) hit = 1;
  }
  return hit;
}

static void dum_vis_collect(const NodeTable *nt, int n, DumCollect *dc) {
  if (n < 0 || (n == dc->before && !dc->unknown_order)) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) {
    const char *dn = nt_str(nt, n, "name");
    int ord = (int)nt_int(nt, n, "fw_from", n);
    if (nt_ref(nt, n, "receiver") < 0 && dn && sp_streq(dn, dc->m)) {
      int may = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, ord);
      int ev_vis = is_implicitly_private_name(dn) ? BVIS_PRIVATE : (dc->sect_may ? 0 : dc->sect);
      dum_push_ev(dc, ord, ev_vis, DUM_DEF, may);
    }
    return;
  }
  if (nt_is_module_body_kind(k)) return;
  /* Lambdas and deferred blocks (LR_LATE) do not run eagerly during class
     body evaluation: isolate section visibility and mark inner events `may`. */
  if (k == NK_LambdaNode || (k == NK_BlockNode && elab_point_of(dc->c, n).region < 0)) {
    int sv_sect = dc->sect, sv_smay = dc->sect_may, sv_bmay = dc->body_may;
    dc->body_may = 1;
    for (int j = 0, _nr = nt_num_refs(nt, n); j < _nr; j++) dum_vis_collect(nt, nt_ref_at(nt, n, j), dc);
    for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
      int _an = 0; const int *_ids = nt_arr_at(nt, n, j, &_an);
      for (int q = 0; q < _an; q++) dum_vis_collect(nt, _ids[q], dc);
    }
    dc->sect = sv_sect; dc->sect_may = sv_smay; dc->body_may = sv_bmay;
    return;
  }
  if (k == NK_AliasMethodNode) {
    if (dum_arg_match_kind(nt, nt_ref(nt, n, "new_name"), dc->m) != 0 &&
        (dc->unknown_order || dum_precedes(dc, n)))
      dc->region_uncertain = 1;
    return;
  }
  if (k == NK_UndefNode) {
    int un = 0; const int *uv = nt_arr(nt, n, "names", &un);
    int match = 0;
    for (int q = 0; q < un; q++) {
      int mk = dum_arg_match_kind(nt, uv[q], dc->m);
      if (mk != 0) { match = mk; if (mk < 0) break; }
    }
    if (match < 0) {
      if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
    } else if (match > 0) {
      int umay = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, n);
      dum_push_ev(dc, n, 0, DUM_UNDEF, umay);
    }
    return;
  }
  if (k == NK_CallNode && sce_pending_stmt_has_vis(n)) {
    if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
    return;
  }
  if (k == NK_CallNode && sce_pending_stmt_defines(nt, n, dc->m)) {
    int may = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, n);
    int ev_vis = is_implicitly_private_name(dc->m) ? BVIS_PRIVATE : (dc->sect_may ? 0 : dc->sect);
    dum_push_ev(dc, n, ev_vis, DUM_DEF, may);
    return;
  }
  if (k == NK_CallNode) {
    int recv = nt_ref(nt, n, "receiver");
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      const char *cn = nt_str(nt, n, "name");
      if (cn && (sp_streq(cn, "include") || sp_streq(cn, "prepend"))) {
        if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
        return;
      }
      if (cn && nt_ref(nt, n, "block") < 0 && (sp_streq(cn, "undef_method") || sp_streq(cn, "remove_method"))) {
        int an = 0; const int *av = nt_call_args(nt, n, &an);
        int match = 0;
        for (int q = 0; q < an; q++) {
          int mk = dum_arg_match_kind(nt, av[q], dc->m);
          if (mk != 0) { match = mk; if (mk < 0) break; }
        }
        if (match < 0) {
          if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
        } else if (match > 0) {
          int rmay = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, n);
          dum_push_ev(dc, n, 0, sp_streq(cn, "undef_method") ? DUM_UNDEF : DUM_REMOVE, rmay);
        }
        return;
      }
      int dk = dum_macro_def_kind(nt, n, dc->m);
      if (dk < 0) {
        if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
        return;
      }
      if (dk > 0) {
        int may = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, n);
        int ev_vis = is_implicitly_private_name(dc->m) ? BVIS_PRIVATE : (dc->sect_may ? 0 : dc->sect);
        dum_push_ev(dc, n, ev_vis, DUM_DEF, may);
        return;
      }
    }
  }
  if (nt_is_cond_kind(k) && dc->gdec && n < dc->n0 && dc->gdec[n]) {
    if (dc->gdec[n] == 1) {
      dum_vis_collect(nt, nt_ref(nt, n, "statements"), dc);
    } else if (dc->gdec[n] == 2) {
      int ec = nt_ref(nt, n, k == NK_UnlessNode ? "else_clause" : "subsequent");
      if (ec >= 0 && nt_kind(nt, ec) == NK_ElseNode) dum_vis_collect(nt, nt_ref(nt, ec, "statements"), dc);
      else if (ec >= 0) dum_vis_collect(nt, ec, dc);
    }
    return;
  }
  int vis = dum_vis_word(nt, n);
  if (vis) {
    int an = 0; const int *av = nt_call_args(nt, n, &an);
    int wmay = dc->body_may || dum_node_may(dc->c, nt, dc->par, dc->gdec, dc->n0, n);
    if (an == 0) {
      if (dum_precedes(dc, n)) {
        if (wmay) dc->sect_may = 1;
        else { dc->sect = vis; dc->sect_may = 0; }
      }
      return;
    }
    for (int q = 0; q < an; q++) {
      if (nt_kind(nt, av[q]) == NK_DefNode) {
        const char *dn = nt_str(nt, av[q], "name");
        if (nt_ref(nt, av[q], "receiver") < 0 && dn && sp_streq(dn, dc->m))
          dum_push_ev(dc, av[q], vis, DUM_DEF, wmay);
        continue;
      }
      if (nt_kind(nt, av[q]) == NK_CallNode) {
        int dr = nt_ref(nt, av[q], "receiver");
        if (dr < 0 || nt_kind(nt, dr) == NK_SelfNode) {
          int dk = dum_macro_def_kind(nt, av[q], dc->m);
          if (dk < 0) {
            if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
            continue;
          }
          if (dk > 0) {
            dum_push_ev(dc, av[q], vis, DUM_DEF, wmay);
            continue;
          }
          const char *acn = nt_str(nt, av[q], "name");
          if (acn && (is_attr_name(acn) || is_define_method_name(acn) || is_alias_method_name(acn)))
            continue;
        }
      }
      int mk = dum_arg_match_kind(nt, av[q], dc->m);
      if (mk < 0) {
        if (dc->unknown_order || dum_precedes(dc, n)) dc->region_uncertain = 1;
      } else if (mk > 0) {
        dum_push_ev(dc, n, vis, DUM_VIS, wmay);
      }
    }
    return;
  }
  for (int j = 0, _nr = nt_num_refs(nt, n); j < _nr; j++) dum_vis_collect(nt, nt_ref_at(nt, n, j), dc);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, n, j, &_an);
    for (int q = 0; q < _an; q++) dum_vis_collect(nt, _ids[q], dc);
  }
}

enum {
  DUM_OWN_UNCERTAIN = -1,
  DUM_OWN_NONE = 0,
  DUM_OWN_DEF = 1,
  DUM_OWN_UNDEF = 2
};

static int dum_vis_matches(int mask, int vis) {
  int bit = vis == BVIS_PUBLIC ? 1 : vis == BVIS_PROTECTED ? 2 : vis == BVIS_PRIVATE ? 4 : 0;
  return (bit & mask) != 0;
}

/* Can `node` execute more than once (inside a loop, block, def, lambda, or a
   `begin` with `rescue` that may `retry`), matching elab_fold_md_guard? */
static int dum_node_can_repeat(Compiler *c, const NodeTable *nt, const int *par, int node) {
  if (elab_point_repeats(c, node)) return 1;
  for (int a = par ? par[node] : -1; a >= 0; a = par[a]) {
    NodeKind ak = nt_kind(nt, a);
    if (nt_is_loop_kind(ak) || ak == NK_BlockNode || ak == NK_DefNode || ak == NK_LambdaNode ||
        (ak == NK_BeginNode && nt_ref(nt, a, "rescue_clause") >= 0))
      return 1;
  }
  return 0;
}

/* Replay all source edits targeting builtin `target` for method `m` before
   `before`. Returns DUM_OWN_DEF (with *vis_out), DUM_OWN_UNDEF, DUM_OWN_NONE
   (with *vis_override_out if a visibility word targeted an inherited/core def),
   or DUM_OWN_UNCERTAIN when execution order or conditionality cannot be proven. */
static int dum_replay_own(Compiler *c, const char *target, const char *m,
                          int encl_cls, int before, const int *par,
                          const signed char *gdec, int n0,
                          const int *uniq_load, int nfiles,
                          int *vis_out, int *vis_override_out, const char **super_out) {
  const NodeTable *nt = c->nt;
  int placed = elab_point_from(c, before).region >= 0;
  int can_repeat = dum_node_can_repeat(c, nt, par, before);
  DumCollect dc = { c, par, gdec, n0, uniq_load, nfiles, m, before, placed, 0, 0, 0, 0, BVIS_PUBLIC, 0, NULL, 0, 0 };
  const char *super = NULL;
  int target_is_obj = sp_streq(target, "Object");
  for (int n = 0; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    /* Top-level def/undef/alias/visibility/mutator on main targets Object's own table:
       defer to elab_fold_md_guard which resolves Object + LR_MAIN accurately. */
    if (target_is_obj && (!par || elab_lexical_header(nt, par, n) < 0)) {
      if (k == NK_DefNode && nt_ref(nt, n, "receiver") < 0 && nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), m)) {
        dc.region_uncertain = 1;
        continue;
      }
      if (k == NK_UndefNode) {
        int un = 0; const int *uv = nt_arr(nt, n, "names", &un);
        for (int q = 0; q < un; q++) {
          const char *unm = nt_str(nt, uv[q], "value");
          if (!unm || sp_streq(unm, m)) { dc.region_uncertain = 1; break; }
        }
        continue;
      }
      if (k == NK_AliasMethodNode) {
        int nn = nt_ref(nt, n, "new_name");
        const char *nnm = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
        if (!nnm || sp_streq(nnm, m)) dc.region_uncertain = 1;
        continue;
      }
    }
    if (k == NK_CallNode) {
      int recv = nt_ref(nt, n, "receiver");
      /* Top-level receiverless calls on main target Object. */
      if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && target_is_obj &&
          (!par || elab_lexical_header(nt, par, n) < 0)) {
        const char *mcn = nt_str(nt, n, "name");
        if (mcn && (sp_streq(mcn, "include") || sp_streq(mcn, "prepend"))) {
          if (can_repeat || elab_point_of(c, n).region < 0 || !placed ||
              dum_order(c, uniq_load, nfiles, n, before) != PROG_AFTER)
            dc.region_uncertain = 1;
          continue;
        }
        if (mcn && (visibility_of_name(mcn) > 0 || sp_streq(mcn, "undef_method") || sp_streq(mcn, "remove_method") ||
                    is_define_method_name(mcn) || is_alias_method_name(mcn) || is_attr_name(mcn) || is_send_family(mcn))) {
          dc.region_uncertain = 1;
          continue;
        }
      }
      const char *cn = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode ? nt_str(nt, n, "name") : NULL;
      if (cn) {
        int is_ur = nt_ref(nt, n, "block") < 0 && (sp_streq(cn, "undef_method") || sp_streq(cn, "remove_method"));
        int ev_vis = nt_ref(nt, n, "block") < 0 ? visibility_of_name(cn) : 0;
        if (ev_vis == BVIS_MODULE_FUNCTION) ev_vis = BVIS_PRIVATE;
        int is_mix = sp_streq(cn, "include") || sp_streq(cn, "prepend");
        int is_mac = is_attr_name(cn) || is_define_method_name(cn) || is_alias_method_name(cn);
        int is_snd = is_send_family(cn);
        if (is_ur || ev_vis || is_mix || is_mac || is_snd) {
          int tgt = dum_recv_matches_builtin(nt, par, n, recv, target);
          if (tgt > 0) {
            int match = 0;
            if (is_mix) {
              match = -1;   /* mixin may define or hide `m` */
            } else if (is_snd) {
              int an = 0; const int *av = nt_call_args(nt, n, &an);
              const char *sn = an >= 1 ? vis_arg_name(nt, av[0]) : NULL;
              if (!sn || sp_streq(sn, "include") || sp_streq(sn, "prepend") ||
                  sp_streq(sn, "undef_method") || sp_streq(sn, "remove_method") ||
                  visibility_of_name(sn) > 0 || is_attr_name(sn) ||
                  is_define_method_name(sn) || is_alias_method_name(sn))
                match = -1;
            } else if (is_mac) {
              match = dum_macro_def_kind(nt, n, m) != 0 ? -1 : 0;
            } else {
              int an = 0; const int *av = nt_call_args(nt, n, &an);
              for (int q = 0; q < an; q++) {
                int mk = dum_arg_match_kind(nt, av[q], m);
                if (mk != 0) { match = mk; if (mk < 0) break; }
              }
            }
            if (match != 0) {
              if (placed && elab_point_of(c, n).region >= 0) {
                /* A mutator strictly after `before`, or inside `before`'s own body,
                   cannot run before `before`'s predicate is evaluated — only when
                   `before` cannot repeat (no enclosing loop/block/def/lambda/rescue). */
                if (!can_repeat && nt_subtree_contains(nt, before, n)) continue;
                int ord = dum_order(c, uniq_load, nfiles, n, before);
                if (!can_repeat && ord == PROG_AFTER) continue;
                if (tgt != 2 && match > 0 && ord == PROG_BEFORE) {
                  int rmay = dum_node_may(c, nt, par, gdec, n0, n);
                  int kind = ev_vis ? DUM_VIS : (sp_streq(cn, "undef_method") ? DUM_UNDEF : DUM_REMOVE);
                  dc.unknown_order = 0;
                  dc.same_body = 0;
                  dum_push_ev(&dc, n, ev_vis, kind, rmay);
                  continue;
                }
              }
              dc.region_uncertain = 1;
            }
          }
        }
      }
      continue;
    }
    if (!nt_is_class_or_mod_kind(k)) continue;
    const char *ln = dum_top_builtin_name(nt, par, n);
    if (!ln || !sp_streq(ln, target)) continue;
    int bd = nt_ref(nt, n, "body");
    int same = n == encl_cls || (bd >= 0 && nt_subtree_contains(nt, bd, before));
    int unk_ord = can_repeat;
    if (!same) {
      if (!placed || elab_point_of(c, n).region < 0) {
        unk_ord = 1;
      } else {
        int ord = dum_order(c, uniq_load, nfiles, n, before);
        if (!can_repeat && ord == PROG_AFTER) continue;
        if (ord != PROG_BEFORE) unk_ord = 1;
      }
    }
    dc.same_body = same;
    dc.unknown_order = unk_ord;
    dc.body_may = same ? 0 : dum_node_may(c, nt, par, gdec, n0, n);
    dc.sect = BVIS_PUBLIC;   /* each body starts public */
    dc.sect_may = 0;
    dum_vis_collect(nt, bd, &dc);
    if (!unk_ord && k == NK_ClassNode && !super) super = dum_super_builtin_name(nt, par, n);
  }
  int seen = 0, vis = BVIS_PUBLIC, vis_override = 0, removed = 0, removed_uncertain = 0;
  int uncertain = dc.region_uncertain;
  if (!uncertain && dc.nev > 0) {
    int *idx = sp_xmalloc(sizeof(int) * (size_t)dc.nev);
    int *ord = sp_xmalloc(sizeof(int) * (size_t)dc.nev);
    for (int i = 0; i < dc.nev; i++) { idx[i] = i; ord[i] = dc.evs[i].ord; }
    if (dc.nev > 1) dum_sort_by_order(c, uniq_load, nfiles, idx, dc.nev, ord);
    for (int i = 0; i < dc.nev; i++) {
      DumEv *e = &dc.evs[idx[i]];
      if (e->kind == DUM_DEF) {
        if (e->may) {
          if (!seen || e->vis == 0 || vis != e->vis || removed) uncertain = 1;
        } else if (e->vis == 0) {
          seen = 1; removed = 0; removed_uncertain = 0; vis = 0; vis_override = 0; uncertain = 1;
        } else {
          seen = 1; removed = 0; removed_uncertain = 0; vis = e->vis; vis_override = 0; uncertain = 0;
        }
      } else if (e->kind == DUM_VIS) {
        if (e->may) {
          uncertain = 1;
        } else if (seen) {
          vis = e->vis; uncertain = 0;
        } else if (!removed) {
          vis_override = e->vis;
        }
      } else if (e->kind == DUM_UNDEF) {
        if (e->may) {
          uncertain = 1; removed_uncertain = 1;
        } else {
          seen = 0; removed = 1; removed_uncertain = 0; vis_override = 0; uncertain = 0;
        }
      } else if (e->kind == DUM_REMOVE) {
        if (e->may) {
          uncertain = 1; removed_uncertain = 1;
        } else {
          seen = 0; vis_override = 0;
          removed_uncertain = 1;   /* remove_method may expose an inherited/builtin def */
        }
      }
    }
    free(idx); free(ord);
  }
  free(dc.evs);
  if (super_out) *super_out = super;
  if (vis_out) *vis_out = vis;
  if (vis_override_out) *vis_override_out = vis_override;
  if (uncertain || removed_uncertain) return DUM_OWN_UNCERTAIN;
  if (removed) return DUM_OWN_UNDEF;
  if (seen) return DUM_OWN_DEF;
  return DUM_OWN_NONE;
}

/* Returns 1 if definitely defined before `before`, 0 if definitely not defined,
   -1 if uncertain (conditional definition, visibility change, or cross-region order).
   `mask`: bitmask of matching visibilities (1=public, 2=protected, 4=private,
   3=method_defined?, 7=any visibility for internal ancestor lookup under vis_override). */
static int dum_defined_before(Compiler *c, const char *cls, const char *m, int mask, int inherit,
                              int encl_cls, int before, const int *par,
                              const signed char *gdec, int n0,
                              const int *uniq_load, int nfiles, int depth) {
  if (!cls || depth > 16) return 0;
  const char *anc = core_class_ancestors(cls);
  if (!inherit) {
    int own_vis = BVIS_PUBLIC, own_vo = 0;
    int own = dum_replay_own(c, cls, m, encl_cls, before, par, gdec, n0,
                             uniq_load, nfiles, &own_vis, &own_vo, NULL);
    if (own == DUM_OWN_UNCERTAIN) return -1;
    if (own == DUM_OWN_UNDEF) return 0;
    if (own == DUM_OWN_DEF) return dum_vis_matches(mask, own_vis);
    if (own_vo) return dum_vis_matches(mask, own_vo);
    if (!anc) return -1;
    if (core_method_undefined(cls, m)) return 0;
    int bv = core_method_vis(cls, m, 0, NULL);
    return bv > 0 ? ((bv & mask) != 0) : 0;
  }
  if (anc) {
    int vis_override = 0;
    size_t alen = 0;
    for (const char *p = *anc ? anc : NULL, *nx; p; p = nx) {
      nx = core_ancestor_step(p, &alen);
      if (alen == 0 || alen >= 128) return -1;
      char cur[128];
      memcpy(cur, p, alen);
      cur[alen] = '\0';
      int own_vis = BVIS_PUBLIC, own_vo = 0;
      int own = dum_replay_own(c, cur, m, encl_cls, before, par, gdec, n0,
                               uniq_load, nfiles, &own_vis, &own_vo, NULL);
      if (own == DUM_OWN_UNCERTAIN) return -1;
      if (own == DUM_OWN_UNDEF) return vis_override ? -1 : 0;
      if (own == DUM_OWN_DEF)
        return dum_vis_matches(mask, vis_override ? vis_override : own_vis);
      if (!vis_override && own_vo) vis_override = own_vo;
      if (core_method_undefined(cur, m)) return vis_override ? -1 : 0;
      int bv = core_method_vis(cur, m, 0, NULL);
      if (bv > 0) {
        if (vis_override) return dum_vis_matches(mask, vis_override);
        return (bv & mask) != 0;
      }
    }
    return 0;
  }
  /* Unlisted builtin class/module: replay own edits, then check explicit super,
     Object ancestors, and arity tables. */
  int own_vis = BVIS_PUBLIC, vis_override = 0;
  const char *super = NULL;
  int own = dum_replay_own(c, cls, m, encl_cls, before, par, gdec, n0,
                           uniq_load, nfiles, &own_vis, &vis_override, &super);
  if (own == DUM_OWN_UNCERTAIN) return -1;
  if (own == DUM_OWN_UNDEF) return 0;
  if (own == DUM_OWN_DEF) return dum_vis_matches(mask, own_vis);
  if (super) {
    int sr = dum_defined_before(c, super, m, vis_override ? 7 : mask, 1, encl_cls, before, par, gdec, n0, uniq_load, nfiles, depth + 1);
    if (sr < 0) return -1;
    if (sr > 0) return vis_override ? dum_vis_matches(mask, vis_override) : 1;
  }
  if (builtin_method_known(cls, m)) {
    if (vis_override) return dum_vis_matches(mask, vis_override);
    return (mask & 1) ? 1 : -1;
  }
  if (is_builtin_class_name(cls)) {
    int or_ = dum_defined_before(c, "Object", m, vis_override ? 7 : mask, 1, encl_cls, before, par, gdec, n0, uniq_load, nfiles, depth + 1);
    if (or_ < 0) return -1;
    if (or_ > 0) return vis_override ? dum_vis_matches(mask, vis_override) : 1;
    if (builtin_object_method_known(m)) {
      if (vis_override) return dum_vis_matches(mask, vis_override);
      return (mask & 1) ? 1 : -1;
    }
  }
  if (builtin_method_known(cls, NULL)) return (mask & 6) ? -1 : 0;
  return -1;
}
static void dum_mark_defer_chain(NodeTable *nt, int st) {
  for (int cur = st, depth = 0; cur >= 0 && depth < nt->count; depth++) {
    MdGuardInfo md;
    if (!parse_md_guard(nt, cur, &md)) break;
    nt_node_set_int(nt, cur, "defer_md_guard", 1);
    if (md.else_clause >= 0 && nt_kind(nt, md.else_clause) == NK_IfNode) cur = md.else_clause;
    else break;
  }
}
static const char *dum_guard_builtin_target(Compiler *c, const NodeTable *nt, const int *par, int cls, const MdGuardInfo *md) {
  const char *cn = NULL;
  if (md->recv < 0 || nt_kind(nt, md->recv) == NK_SelfNode) {
    if (cls < 0) return NULL;
    cn = dum_top_builtin_name(nt, par, cls);
  } else {
    NodeKind rk = nt_kind(nt, md->recv);
    const char *rn = NULL;
    if (rk == NK_ConstantReadNode && cls < 0) rn = nt_str(nt, md->recv, "name");
    else if (rk == NK_ConstantPathNode && nt_ref(nt, md->recv, "parent") < 0) rn = nt_str(nt, md->recv, "name");
    if (rn && (is_builtin_class_name(rn) || is_builtin_module_name(rn))) cn = rn;
  }
  if (cn && (elab_source_values_const(c, cn) || elab_source_values_const(c, "Object"))) cn = NULL;
  return cn;
}
typedef struct {
  int cls;  /* enclosing ClassNode/ModuleNode, or -1 for top-level ProgramNode */
  int body; /* StatementsNode containing `st` */
  int st;
} DumGuard;
int desugar_def_unless_method_defined(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, spliced_elsif = 0, pass = 0;
  do {
    spliced_elsif = 0;
    int n0 = nt->count;
    const int *par = NULL;
    DumGuard *guards = NULL; int nguards = 0, gcap = 0;
    /* Non-builtin classes/modules and non-root constant receivers defer folding
       to the scope walk (elab_fold_md_guard) -- order-independent, so mark them
       directly without triggering an eager elab_points_walk on programs with no
       builtin guards. */
    for (int owner = 0; owner < n0; owner++) {
      NodeKind ok = nt_kind(nt, owner);
      int is_cls = nt_is_class_or_mod_kind(ok);
      if (!is_cls && ok != NK_ProgramNode) continue;
      int body = nt_ref(nt, owner, is_cls ? "body" : "statements");
      if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
      int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
      int has_guard = 0;
      for (int i = 0; i < bn; i++) {
        MdGuardInfo md;
        if (parse_md_guard(nt, bs[i], &md) && (is_cls || (md.recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, md.recv))))) {
          has_guard = 1;
          break;
        }
      }
      if (!has_guard) continue;
      if (!par) par = comp_parent_map(c);
      int cls = is_cls ? owner : -1;
      for (int i = 0; i < bn; i++) {
        MdGuardInfo md;
        if (!parse_md_guard(nt, bs[i], &md)) continue;
        if (!is_cls && (md.recv < 0 || nt_kind(nt, md.recv) == NK_SelfNode)) continue;
        const char *cn = dum_guard_builtin_target(c, nt, par, cls, &md);
        if (!cn) dum_mark_defer_chain(nt, bs[i]);
        else {
          SP_VEC_ENSURE(guards, gcap, nguards + 1, 8);
          guards[nguards++] = (DumGuard){ cls, body, bs[i] };
        }
      }
    }
    if (nguards > 0) {
      int nfiles = 0;
      int *uniq_load = dum_build_uniq_loads(c, &nfiles);
      int *gidx = sp_xmalloc(sizeof(int) * (size_t)nguards);
      int *gnod = sp_xmalloc(sizeof(int) * (size_t)nguards);
      for (int i = 0; i < nguards; i++) { gidx[i] = i; gnod[i] = guards[i].st; }
      if (nguards > 1) dum_sort_by_order(c, uniq_load, nfiles, gidx, nguards, gnod);
      signed char *gdec = sp_xcalloc((size_t)n0, 1);
      unsigned char *dirty = sp_xcalloc((size_t)n0, 1);
      /* Hold the load map while folding guards so blanking dropped guard arms
         immediately removes detached reopenings without rebuilding per guard. */
      elab_hold(c, 1);
      for (int gi = 0; gi < nguards; gi++) {
        int cls = guards[gidx[gi]].cls, body = guards[gidx[gi]].body, st = guards[gidx[gi]].st;
        if ((cls >= 0 && nt_kind(nt, cls) == NK_NilNode) || !nt_is_cond_kind(nt_kind(nt, st))) continue;
        MdGuardInfo md;
        if (!parse_md_guard(nt, st, &md) || body < 0 || body >= n0) continue;
        const char *cn = dum_guard_builtin_target(c, nt, par, cls, &md);
        if (!cn) { dum_mark_defer_chain(nt, st); continue; }
        LoadPoint sp = elab_point_of(c, st);
        if (sp.region < 0 ||
            md_pred_defined_in_ast(nt, md.pred) ||
            (md.has_bang && md_pred_defined_in_ast(nt, "!")) ||
            md_has_pending_body_mutator(c, md.method, md.pred, sp, cn)) {
          /* Guard inside a deferred body, or predicate/target mutated dynamically:
             defer to elab_fold_md_guard / runtime cells. */
          dum_mark_defer_chain(nt, st);
          continue;
        }
        int ans = dum_defined_before(c, cn, md.method, md.mask, md.inherit, cls, st, par, gdec, n0, uniq_load, nfiles, 0);
        if (ans < 0) {
          /* uncertain: defer past desugar_engine_branches so elab or runtime decides */
          dum_mark_defer_chain(nt, st);
          continue;
        }
        changed = 1;
        comp_def_asked_add(c, md.method);
        int take_then = md.negated ? (ans == 0) : (ans != 0);
        if (take_then) {
          int sn = 0;
          if (md.then_body >= 0) nt_arr(nt, md.then_body, "body", &sn);
          if (sn > 0) {
            gdec[st] = 1;
            if (md.else_clause >= 0) nt_subtree_blank(nt, md.else_clause);
          } else {
            gdec[st] = -1;
            nt_subtree_blank(nt, st);
          }
        } else if (md.else_clause < 0) {
          gdec[st] = -1;
          nt_subtree_blank(nt, st);
        } else if (nt_kind(nt, md.else_clause) == NK_ElseNode) {
          int eb = nt_ref(nt, md.else_clause, "statements"), sn = 0;
          if (eb >= 0) nt_arr(nt, eb, "body", &sn);
          if (sn > 0) {
            gdec[st] = 2;
            if (md.then_body >= 0) nt_subtree_blank(nt, md.then_body);
          } else {
            gdec[st] = -1;
            nt_subtree_blank(nt, st);
          }
        } else {
          /* elsif IfNode */
          gdec[st] = 2;
          spliced_elsif = 1;
          if (md.then_body >= 0) nt_subtree_blank(nt, md.then_body);
        }
        dirty[body] = 1;
      }
      elab_hold(c, 0);
      /* Publish each modified statement list once. */
      for (int body = 0; body < n0; body++) {
        if (!dirty[body] || nt_kind(nt, body) != NK_StatementsNode) continue;
        int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
        int cap = bn + 8, no = 0;
        int *out = sp_xmalloc(sizeof(int) * (size_t)cap);
        for (int i = 0; i < bn; i++) {
          int s = bs[i];
          if (s >= 0 && s < n0 && gdec[s] == -1) {
            /* Keep the blanked NilNode in place so the return value of a
               trailing guard (nil) is preserved. */
            SP_VEC_ENSURE(out, cap, no + 1, 8);
            out[no++] = s;
            continue;
          }
          if (s >= 0 && s < n0 && gdec[s] == 1) {
            int arm = nt_ref(nt, s, "statements");
            int sn = 0; const int *ss = arm >= 0 ? nt_arr(nt, arm, "body", &sn) : NULL;
            SP_VEC_ENSURE(out, cap, no + sn, 8);
            for (int q = 0; q < sn; q++) out[no++] = ss[q];
            nt_node_set_ref(nt, s, "statements", -1);
            if (arm >= 0) nt_node_set_arr(nt, arm, "body", NULL, 0);
            nt_subtree_blank(nt, s);
            continue;
          }
          if (s >= 0 && s < n0 && gdec[s] == 2) {
            NodeKind sk = nt_kind(nt, s);
            int ec = nt_ref(nt, s, sk == NK_UnlessNode ? "else_clause" : "subsequent");
            if (ec >= 0 && nt_kind(nt, ec) == NK_ElseNode) {
              int eb = nt_ref(nt, ec, "statements");
              int sn = 0; const int *ss = eb >= 0 ? nt_arr(nt, eb, "body", &sn) : NULL;
              SP_VEC_ENSURE(out, cap, no + sn, 8);
              for (int q = 0; q < sn; q++) out[no++] = ss[q];
              nt_node_set_ref(nt, ec, "statements", -1);
              if (eb >= 0) nt_node_set_arr(nt, eb, "body", NULL, 0);
              nt_subtree_blank(nt, s);
            } else if (ec >= 0) {
              nt_node_set_ref(nt, s, "subsequent", -1);
              nt_subtree_blank(nt, s);
              if (pass + 1 >= 16) dum_mark_defer_chain(nt, ec);
              SP_VEC_ENSURE(out, cap, no + 1, 8);
              out[no++] = ec;
            }
            continue;
          }
          SP_VEC_ENSURE(out, cap, no + 1, 8);
          out[no++] = s;
        }
        nt_node_set_arr(nt, body, "body", out, no);
        free(out);
      }
      free(dirty); free(gdec); free(gidx); free(gnod); free(uniq_load);
    }
    free(guards);
  } while (spliced_elsif && ++pass < 16);
  return changed;
}
