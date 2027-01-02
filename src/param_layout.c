/* param_layout.c -- Layer 1 parameter layout, keyword planning, arity
   validation, and rebound-read analysis (extracted from codegen_fold.c /
   codegen_util.c for #20000). */

#include "param_layout.h"
#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "order_plan.h"
#include "repr.h"
#include "sp_xalloc.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Set while inference asks for a layout (arg_layout_untyped): it types the
   parameters from it, so their types are not settled and are not asked. */
static int layout_untyped;

const char *anon_rest_param_name(Compiler *c, int splat) {
  if (nt_ref(c->nt, splat, "expression") >= 0) return NULL;
  Scope *sc = comp_scope_of(c, splat);
  if (!sc || sc->rest_idx < 0 || sc->rest_idx >= sc->nparams) return NULL;
  return sc->pnames[sc->rest_idx];
}

int scope_has_forwarding_param(const Compiler *c, const Scope *m) {
  int pn = m && m->def_node >= 0 ? nt_ref(c->nt, m->def_node, "parameters") : -1;
  int kwr = pn >= 0 ? nt_ref(c->nt, pn, "keyword_rest") : -1;
  return kwr >= 0 && nt_kind(c->nt, kwr) == NK_ForwardingParameterNode;
}

/* ---- Arity message formatting ---- */

void arity_expected(char *out, size_t n, int min, int max) {
  if (min == max) snprintf(out, n, "%d", min);
  else if (max < 0) snprintf(out, n, "%d+", min);
  else snprintf(out, n, "%d..%d", min, max);
}

void arity_message(char *out, size_t n, int given, int min, int max, const char *kw) {
  char exp[48];
  arity_expected(exp, sizeof exp, min, max);
  snprintf(out, n, "wrong number of arguments (given %d, expected %s%s)", given, exp, kw ? kw : "");
}

static int param_is_required_kw(const NodeTable *nt, int p) {
  return nt_kind(nt, p) == NK_RequiredKeywordParameterNode;
}

static int unwrap_params_node(const NodeTable *nt, int params) {
  if (params >= 0 && nt_kind(nt, params) == NK_BlockParametersNode)
    return nt_ref(nt, params, "parameters");
  return params;
}

/* A define_method keeps its parameters on its block, inside the
   BlockParametersNode. Return -1 if neither form has parameters. */
int scope_params_node(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  if (dn >= 0 && nt_kind(nt, dn) == NK_CallNode) dn = nt_ref(nt, dn, "block");
  int pn = dn >= 0 ? nt_ref(nt, dn, "parameters") : -1;
  return unwrap_params_node(nt, pn);
}

void arity_kw_suffix(const Compiler *c, int params, char *out, size_t n) {
  const NodeTable *nt = c->nt;
  out[0] = 0;
  params = unwrap_params_node(nt, params);
  if (params < 0) return;
  int nk = 0; const int *kws = nt_arr(nt, params, "keywords", &nk);
  int nreq = 0;
  for (int i = 0; i < nk; i++) if (param_is_required_kw(nt, kws[i])) nreq++;
  if (!nreq) return;
  size_t off = (size_t)snprintf(out, n, "; required keyword%s: ", nreq > 1 ? "s" : "");
  for (int i = 0, first = 1; i < nk && off < n; i++) {
    if (!param_is_required_kw(nt, kws[i])) continue;
    const char *kn = nt_str(nt, kws[i], "name") ? nt_wname(nt, kws[i]) : "?";
    off += (size_t)snprintf(out + off, n - off, "%s%s", first ? "" : ", ", kn);
    first = 0;
  }
}

void scope_arity_kw_suffix(Compiler *c, const Scope *m, char *out, size_t n) {
  out[0] = 0;
  if (!m || m->def_node < 0) return;
  arity_kw_suffix(c, nt_ref(c->nt, m->def_node, "parameters"), out, n);
}

int scope_missing_kw_message(Compiler *c, const Scope *m, char *out, size_t n) {
  out[0] = 0;
  if (!m || m->def_node < 0) return 0;
  const NodeTable *nt = c->nt;
  int pn = unwrap_params_node(nt, nt_ref(nt, m->def_node, "parameters"));
  if (pn < 0) return 0;
  int nk = 0; const int *kws = nt_arr(nt, pn, "keywords", &nk);
  char names[400] = "";
  int count = 0;
  for (int i = 0; i < nk; i++) {
    if (!param_is_required_kw(nt, kws[i]) || !nt_str(nt, kws[i], "name")) continue;
    char ki[200];
    kw_key_inspect(nt_wname(nt, kws[i]), 1, ki, sizeof ki);
    kw_names_add(names, sizeof names, &count, ki);
  }
  if (!count) return 0;
  kw_error_message(out, n, "missing", count, names);
  return 1;
}

/* ---- Keyword hash & splat classification ---- */

const char *kw_splat_bad_cls(Compiler *c, TyKind t) {
  if (ty_is_hash(t) || t == TY_NIL) return NULL;
  if (t == TY_BOOL) return "true or false";
  if (t == TY_CLASS) return "Class";
  if (t == TY_RATIONAL) return "Rational";
  if (t == TY_COMPLEX) return "Complex";
  if (ty_is_object(t) && (ty_object_class(t) < 0 ||
      comp_name_responder(c, ty_object_class(t), "method_missing", 0) >= 0)) return NULL;
  return conv_cls_name_of(c, t);
}

int kw_splat_user_may_convert(Compiler *c) {
  return comp_name_answered(c, "method_missing", 0);
}

int kw_key_computed(const NodeTable *nt, int key) {
  return nt_kind(nt, key) != NK_SymbolNode && nt_kind(nt, key) != NK_StringNode;
}

/* A quoted key can contain NUL. Compare all the bytes the symbol table interns. */
int kw_same_literal(const NodeTable *nt, int a, int b, const char *field) {
  if (!field || nt_kind(nt, a) != nt_kind(nt, b)) return 0;
  const char *x = nt_str(nt, a, field), *y = nt_str(nt, b, field);
  size_t len = nt_str_len(nt, a, field);
  return x && y && nt_str_len(nt, b, field) == len && !memcmp(x, y, len);
}

/* A computed key can overwrite any earlier key. Even literal keys may
   repeat, and a later ** spread can replace them at run time. */
int kwh_sources_overlap(const NodeTable *nt, int kwh) {
  if (kwh < 0) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) == NK_AssocNode && kw_key_computed(nt, nt_ref(nt, el[e], "key"))) return 1;
  int nsplat = 0, lit = 0, merge = 0;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) {
      if (nsplat++ || lit) merge = 1;
      continue;
    }
    int key = nt_ref(nt, el[e], "key");
    if (key < 0) return 0;
    lit = 1;
    const char *field = nt_kind(nt, key) == NK_SymbolNode ? "value" :
                        nt_kind(nt, key) == NK_StringNode ? "content" : NULL;
    for (int e2 = 0; e2 < e && !merge && field; e2++)
      if (nt_kind(nt, el[e2]) == NK_AssocNode && kw_same_literal(nt, key, nt_ref(nt, el[e2], "key"), field)) merge = 1;
  }
  return merge;
}

int kwh_elem_dropped(const NodeTable *nt, int kwh, int e) {
  if (kwh < 0 || nt_kind(nt, kwh) != NK_KeywordHashNode) return 0;
  int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
  for (int i = 0; i < en; i++)
    if (nt_kind(nt, el[i]) != NK_AssocNode || nt_kind(nt, nt_ref(nt, el[i], "key")) != NK_SymbolNode) return 0;
  int key = nt_ref(nt, el[e], "key");
  for (int i = e + 1; i < en; i++)
    if (kw_same_literal(nt, key, nt_ref(nt, el[i], "key"), "value")) return 1;
  return 0;
}

int kwh_merged(Compiler *c, Scope *m, int kwh) {
  return (callee_declares_kwargs(c, m) || (m && m->kwrest_idx >= 0)) && kwh_sources_overlap(c->nt, kwh);
}

static void kw_plan_clear(KwPlan *P, int kwh) {
  P->kwh = kwh; P->role = KWH_NONE; P->count = KWC_NONE;
  P->literal = P->spread = P->computed = 0;
  P->nmissing = P->nunknown = 0;
  P->missing[0] = P->unknown[0] = P->first_sym[0] = '\0';
  P->args_first = 0;
}

/* What the keyword hash kwh is to callee m (KwPlan.role), which declares keywords or not, whatever keys it holds */
static KwhRole kw_role(Compiler *c, const Scope *m, int kwh, int declares) {
  if (kwh < 0) return KWH_NONE;
  if (scope_refuses_keywords(c, m)) return KWH_REFUSED;
  return declares || m->kwrest_idx >= 0 ? KWH_KEYWORDS : KWH_POSITIONAL;
}
void kw_plan(Compiler *c, Scope *m, int kwh, KwPlan *P) {
  const NodeTable *nt = c->nt;
  kw_plan_clear(P, kwh);
  if (!m) return;
  int en = 0; const int *el = kwh >= 0 ? nt_arr(nt, kwh, "elements", &en) : NULL;
  for (int e = 0; e < en; e++) {
    if (nt_kind(nt, el[e]) == NK_AssocSplatNode) {
      P->spread = 1;
      int v = nt_ref(nt, el[e], "value");
      Repr vr = repr_of(c, v);
      TyKind t = vr.as_ty;
      if (v >= 0 && (vr.kind == RK_BOXED || kw_splat_bad_cls(c, t))) P->args_first = 1;
      continue;
    }
    P->literal = 1;
    int key = nt_ref(nt, el[e], "key");
    if (key >= 0 && kw_key_computed(nt, key)) P->computed = 1;
  }
  scope_param_shape(c, m);
  int pn = m->ps_pn;
  int declares = callee_declares_kwargs(c, m);
  /* CRuby evaluates the arguments in source order before converting a
     spread or reporting a keyword error. Keep those evaluations ahead of
     any checks that need the run-time hash. */
  if (P->spread && declares) P->args_first = 1;
  P->role = kw_role(c, m, kwh, declares);
  if (P->role == KWH_POSITIONAL) P->count = P->literal ? KWC_ONE : KWC_NONEMPTY;
  if (!declares) return;
  int kn = 0; const int *kws = nt_arr(nt, pn, "keywords", &kn);
  /* A spread or computed key could still supply a required keyword. */
  for (int i = 0; i < kn && !P->spread && !P->computed; i++) {
    NodeKind kk = nt_kind(nt, kws[i]);
    const char *kpn = nt_str(nt, kws[i], "name");
    if (kk != NK_RequiredKeywordParameterNode || !kpn || kwh_lookup(nt, kwh, kpn) >= 0) continue;
    char iv[300];
    kw_key_inspect(kpn, 1, iv, sizeof iv);
    kw_names_add(P->missing, sizeof P->missing, &P->nmissing, iv);
  }
  if (m->kwrest_idx >= 0) return;
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, el[e], "key");
    int is_sym = key >= 0 && nt_kind(nt, key) == NK_SymbolNode;
    int is_str = key >= 0 && nt_kind(nt, key) == NK_StringNode;
    const char *kn = is_sym ? nt_str(nt, key, "value") : is_str ? nt_str(nt, key, "content") : NULL;
    if (!kn) continue;
    if (is_sym && callee_param_is_declared_kwarg(c, m, kn)) continue;
    int dup = 0;
    for (int e2 = 0; e2 < e && !dup; e2++) {
      int k2 = nt_ref(nt, el[e2], "key");
      const char *n2 = k2 >= 0 && nt_kind(nt, k2) == nt_kind(nt, key)
                         ? nt_str(nt, k2, is_sym ? "value" : "content") : NULL;
      dup = n2 && sp_streq(n2, kn);
    }
    if (dup) continue;
    char iv[300];
    kw_key_inspect(kn, is_sym, iv, sizeof iv);
    if (is_sym && !P->first_sym[0]) snprintf(P->first_sym, sizeof P->first_sym, "%s", iv);
    if (P->nunknown < 32) P->unknown_el[P->nunknown] = e;
    kw_names_add(P->unknown, sizeof P->unknown, &P->nunknown, iv);
  }
}

/* Report missing keywords first. With a spread the unknown keys must
   come from the merged hash, including any keys the spread adds. */
int kw_plan_error(const KwPlan *P, char *msg, size_t n) {
  if (P->nmissing) {
    kw_error_message(msg, n, "missing", P->nmissing, P->missing);
    return 1;
  }
  if (!P->nunknown || P->spread) return 0;
  if (!P->computed) kw_error_message(msg, n, "unknown", P->nunknown, P->unknown);
  else if (P->first_sym[0]) kw_error_message(msg, n, "unknown", 1, P->first_sym);
  else return 0;
  return 1;
}

static int kwh_consumed_by_kwparam(Compiler *c, Scope *m, int kwh) {
  if (kwh < 0 || !m) return 0;
  KwhRole role = kw_role(c, m, kwh, callee_declares_kwargs(c, m));
  return role == KWH_KEYWORDS || role == KWH_REFUSED;
}

/* When a braceless hash binds positionally, find its slot as the last
   argument. Inference uses this layout to determine the slot type, so
   skip the hash type check while computing the untyped layout. */
int kwh_positional_slot(Compiler *c, Scope *m, int kwh, int pos_argc) {
  if (kwh < 0 || !m || m->kwrest_idx >= 0) return -1;
  if (kwh_consumed_by_kwparam(c, m, kwh)) return -1;
  int slot = kwh_arg_param(c, m, pos_argc);
  if (slot < 0 || slot == m->rest_idx) return -1;
  const char *pn = m->pnames ? m->pnames[slot] : NULL;
  if (!pn || callee_param_is_declared_kwarg(c, m, pn)) return -1;
  LocalVar *p = scope_local(m, pn);
  TyKind pt = p ? p->type : TY_UNKNOWN;
  if (!layout_untyped && !ty_is_hash(pt) && pt != TY_POLY) return -1;
  return slot;
}

/* Required parameters take priority over optional ones (#4877).
   For `def f(a = {}, b)`, `f(k: 9)` binds the hash to b and leaves a at
   its default. With posts after *rest the last post takes the hash. */
int kwh_arg_param(Compiler *c, Scope *m, int pos_argc) {
  if (m && m->rest_idx >= 0 && m->npost_rest > 0 && pos_argc >= 0)
    return m->rest_idx + m->npost_rest;
  if (!m || pos_argc < 0 || pos_argc >= m->nparams) return -1;
  for (int i = 0; i < m->nparams; i++)
    if (arg_slot_for_param(c, m, i, pos_argc + 1) == pos_argc) return i;
  return -1;
}

/* Only an unclaimed hash enters *rest. For `def f(x = nil, *args)`,
   `f(k: 1)` gives the hash to x once and leaves args empty (#4030). */
int rest_kwh_tail(Compiler *c, Scope *m, int kwh, int pos_argc) {
  if (kwh < 0 || !m || kwh_consumed_by_kwparam(c, m, kwh)) return -1;
  for (int i = 0; i < m->nparams; i++)
    if (m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]) &&
        kwh_lookup(c->nt, kwh, m->pnames[i]) >= 0) return -1;
  if (kwh_positional_slot(c, m, kwh, pos_argc) >= 0) return -1;
  return kwh;
}

/* ---- Parameter synthesis & defaults ---- */

static int param_synthesized(const char *name) {
  return name[0] == '_' && name[1] == '_' && strncmp(name, "__anon_", 7) != 0 && strncmp(name, "__destr_", 8) != 0;
}

int node_from_source(Compiler *c, int id) {
  for (int hop = 0; id >= c->parsed_nodes && hop < 64; hop++) id = nt_clone_source(c->nt, id);
  return id >= 0 && id < c->parsed_nodes;
}

int scope_param_synthesized(Compiler *c, const Scope *m, int i) {
  static const char *const lists[] = { "requireds", "optionals", "posts", "keywords" };
  if (!param_synthesized(m->pnames[i])) return 0;
  int pn = scope_params_node(c, (int)(m - c->scopes));
  for (int l = 0; pn >= 0 && l < 4; l++) {
    int n = 0;
    const int *ps = nt_arr(c->nt, pn, lists[l], &n);
    for (int k = 0; k < n; k++) {
      const char *nm = nt_str(c->nt, ps[k], "name");
      if (nm && sp_streq(nm, m->pnames[i])) return !node_from_source(c, ps[k]);
    }
  }
  for (int l = 0; pn >= 0 && l < 2; l++) {
    int r = nt_ref(c->nt, pn, l ? "keyword_rest" : "rest");
    const char *nm = r >= 0 ? nt_str(c->nt, r, "name") : NULL;
    if (nm && sp_streq(nm, m->pnames[i])) return !node_from_source(c, r);
  }
  return 1;
}

int arity_recv_slot(Compiler *c, const Scope *m) {
  /* (a walk's helper, builtins/enumerator.rb, takes its Enumerator or String first) */
  if (m && m->name && !strncmp(m->name, "__enumw_", 8) && m->nparams > 0) return 1;
  return m && m->def_node >= 0 &&
         (nt_int(c->nt, m->def_node, "enum_bi", -1) >= 0 || nt_int(c->nt, m->def_node, "bx_own", 0)) &&
         m->nparams > 0 && is_reopen_self_name(m->pnames[0]);
}

int params_synthesized(Compiler *c, const Scope *m) {
  if (m->def_node >= 0 && nt_pass_flag(c->nt, m->def_node, NT_PF_COND_DISPATCH)) return 0;
  int rs = arity_recv_slot(c, m);
  for (int i = rs; i < m->nparams && !m->super_behind; i++)
    if (i != m->rest_idx && i != m->kwrest_idx &&
        (!m->pnames[i] || scope_param_synthesized(c, m, i))) return 1;
  return 0;
}

/* Posts count backwards from the end of the argument list. Include
   the trailing hash in that count when it fills a post. */
int rest_bind_argc(Compiler *c, Scope *m, int kwh, int pos_argc) {
  int slot = kwh_positional_slot(c, m, kwh, pos_argc);
  return pos_argc + (m && m->rest_idx >= 0 && slot > m->rest_idx);
}

/* A positional hash made only of ** spreads adds one argument if
   nonempty and none otherwise. In f(1, **h) an empty h can leave
   an optional parameter at its default or move 1 into a post. */
int kwh_gathers(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc) {
  if (!m || !kwh_only_spreads(c->nt, kwh) || m->cs_synth) return 0;
  if (kwh_positional_slot(c, m, kwh, pos_argc) < 0) {
    int spl = nt_argv_has_splat(c->nt, argv, pos_argc);
    if (kwh_consumed_by_kwparam(c, m, kwh) ||
        !(spl || (m->rest_idx < 0 && kwh_arg_param(c, m, pos_argc) < 0))) return 0;
  }
  if (params_synthesized(c, m)) return 0;
  return 1;
}

int default_refs_earlier_param_at(Compiler *c, Scope *m, int i) {
  if (!m->pnames || !m->pdefault || m->pdefault[i] < 0) return 0;
  for (int j = 0; j < i; j++)
    if (m->pnames[j] && (subtree_reads_local(c->nt, m->pdefault[i], m->pnames[j]) ||
                         subtree_writes_var(c, m->pdefault[i], m->pnames[j], VW_LOCAL)))
      return 1;
  return 0;
}

int default_refs_earlier_param(Compiler *c, Scope *m) {
  if (!m->pnames) return 0;
  for (int i = 1; i < m->nparams; i++)
    if (default_refs_earlier_param_at(c, m, i)) return 1;
  return 0;
}

/* Collect defaults that can still run at the call site. The caller
   owns the array and may append one block operand. */
int *call_site_defaults(Compiler *c, Scope *m, int kwh, int *n) {
  int *d = sp_xmalloc(sizeof(int) * (size_t)((m ? m->nparams : 0) + 1)), nd = 0;
  for (int i = 0; m && m->pdefault && i < m->nparams; i++) {
    if (m->pdefault[i] < 0) continue;
    if (kwh >= 0 && m->pnames[i] && callee_has_kwarg(c, m, m->pnames[i]) &&
        kwh_lookup(c->nt, kwh, m->pnames[i]) >= 0) continue;
    d[nd++] = m->pdefault[i];
  }
  *n = nd;
  return d;
}

/* Can evaluating `after` change the value read by `x`? A read already
   saved in a temporary keeps its value. Ask the caller which reads
   it saved so this walk can also run during analysis. */
int read_rebound_by_core(Compiler *c, int x, int after, int self_is_own, int (*is_ran_first)(int)) {
  const NodeTable *nt = c->nt;
  if (after < 0 || (is_ran_first && is_ran_first(x))) return 0;
  switch (nt_kind(nt, x)) {
    case NK_LocalVariableReadNode: {
      const char *nm = nt_str(nt, x, "name");
      if (!nm) return 0;
      if (subtree_writes_var(c, after, nm, VW_LOCAL)) return 1;
      LocalVar *lv = scope_local(comp_scope_of(c, x), nm);
      /* A proc can reassign a captured local through its shared cell. */
      return lv && lv->is_cell && lv->proc_rebinds && subtree_may_run_proc(c, after);
    }
    case NK_InstanceVariableReadNode: {
      if (!subtree_may_reassign_state(c, after)) return 0;
      const char *iv = nt_str(nt, x, "name");
      Scope *xs = comp_scope_of(c, x);
      if (iv && xs && !xs->is_cmethod && xs->class_id >= 0 && xs == comp_scope_of(c, after) && self_is_own)
        return subtree_may_write_ivar(c, after, iv, xs->class_id, 0);
      return subtree_has_side_effect(c, after);
    }
    case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
      return subtree_may_reassign_state(c, after) && subtree_has_side_effect(c, after);
    case NK_ConstantReadNode: {
      const char *nm = nt_str(nt, x, "name");
      return nm && subtree_writes_var(c, after, nm, VW_CONST);
    }
    /* Creating a closure defers its body reads until invocation. */
    case NK_BlockNode: case NK_LambdaNode: return 0;
    default: {
      if (x < 0) return 0;
      int ch;
      for (NtChildIter ci = nt_children(nt, x); nt_child_next(nt, &ci, &ch); )
        if (read_rebound_by_core(c, ch, after, self_is_own, is_ran_first)) return 1;
      return 0;
    }
  }
}

/* ---- Arity checks ---- */

int method_is_sym_proc(Compiler *c, const Scope *m) {
  const NodeTable *nt = c->nt;
  int d = m ? m->def_node : -1;
  if (d < 0) return 0;
  int b = nt_kind(nt, d) == NK_CallNode ? nt_ref(nt, d, "block") : -1;
  return nt_int(nt, d, "sym_proc_method", 0) ||
         (nt_kind(nt, b) == NK_BlockNode && nt_pass_flag(nt, b, NT_PF_SYM_PROC_BLOCK));
}

int rest_shortfall_required(Compiler *c, Scope *m) {
  if (m->rest_idx < 0 || m->kwrest_idx >= 0 || m->cs_synth) return -1;
  int rs = arity_recv_slot(c, m), nreq = rs, sp = method_is_sym_proc(c, m);
  for (int i = rs; i < m->nparams; i++) {
    if (i == m->rest_idx) continue;
    if (!m->pnames[i] || (!sp && scope_param_synthesized(c, m, i)) ||
        callee_has_kwarg(c, m, m->pnames[i])) return -1;
    if (!m->pdefault || m->pdefault[i] < 0) nreq++;
  }
  return nreq;
}

int rest_required_for(Compiler *c, Scope *m) {
  int r = rest_shortfall_required(c, m);
  if (r >= 0 || m->rest_idx < 0 || m->cs_synth) return r;
  if (!callee_declares_kwargs(c, m) && m->kwrest_idx < 0) return -1;
  for (int i = 0; i < m->nparams; i++)
    if (!m->pnames[i] || scope_param_synthesized(c, m, i)) return -1;
  int req = 0, tot = 0;
  positional_arity(c, m, &req, &tot);
  return req;
}

static int arity_conditional_dispatch(Compiler *c, const Scope *m) {
  return m && m->def_node >= 0 && nt_pass_flag(c->nt, m->def_node, NT_PF_COND_LONE_DISP);
}

/* Some synthesized methods forward real arguments one for one.
   Their generated parameter names alone cannot rule out an arity check. */
int params_are_call_args(Compiler *c, const Scope *m) {
  return m->entry || m->super_behind || arity_conditional_dispatch(c, m) || method_is_sym_proc(c, m);
}

/* A Kernel wrapper such as method(:puts) gets its parameter count
   from the observed calls. That count cannot bound a variadic builtin. */
int bam_variadic_kernel(const Compiler *c, const Scope *m) {
  const NodeTable *nt = c->nt;
  if (!bam_kernel_wrapper(c, m->idx) || m->body < 0) return 0;
  int bn = 0;
  const int *bb = nt_arr(nt, m->body, "body", &bn);
  if (bn < 1 || !bb || nt_kind(nt, bb[0]) != NK_CallNode) return 0;
  if (nt_ref(nt, bb[0], "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, bb[0], "name");
  if (!nm) return 0;
  return is_puts_name(nm) || sp_streq(nm, "print") || sp_streq(nm, "p") ||
         sp_streq(nm, "pp") || sp_streq(nm, "Rational") || sp_streq(nm, "Complex");
}

int arity_unjudged(Compiler *c, Scope *m) {
  if (params_are_call_args(c, m)) return 0;
  if (m->cs_synth) return 1;
  for (int i = arity_recv_slot(c, m); i < m->nparams; i++)
    if (m->pnames[i] && scope_param_synthesized(c, m, i) && strncmp(m->pnames[i], "__bam_", 6) != 0) return 1;
  return scope_has_forwarding_param(c, m);
}

int splat_operand_is_scalar(TyKind t) {
  return !ty_is_untyped(t) && t != TY_VOID && !ty_is_array(t) && !ty_is_hash(t);
}

int arity_count_error(Compiler *c, Scope *m, int given, char *msg, size_t n) {
  if (arity_unjudged(c, m)) return 0;
  int nfixed = 0, nreq = 0;
  for (int i = 0; i < m->nparams; i++) {
    if (i == m->kwrest_idx || i == m->rest_idx || callee_param_is_declared_kwarg(c, m, m->pnames[i])) continue;
    nfixed++;
    if (!m->pdefault || m->pdefault[i] < 0) nreq++;
  }
  int over = m->rest_idx < 0 && given > nfixed && !bam_variadic_kernel(c, m);
  if (!over && given >= nreq) return 0;
  int dk = m->name && !m->is_cmethod && m->class_id >= 0 && is_initialize_name(m->name)
           ? data_new_kw_class(c, m->class_id, (int)(m - c->scopes), given) : -1;
  if (dk >= 0 && given > c->classes[dk].nmembers) {
    arity_message(msg, n, given, 0, c->classes[dk].nmembers, NULL);
    return 1;
  }
  if (given == 0 && method_is_sym_proc(c, m)) {
    snprintf(msg, n, "no receiver given");
    return 1;
  }
  char kwsuf[256];
  scope_arity_kw_suffix(c, m, kwsuf, sizeof kwsuf);
  int rs = arity_recv_slot(c, m);
  arity_message(msg, n, given - rs, nreq - rs, m->rest_idx >= 0 ? -1 : nfixed - rs, kwsuf);
  return 1;
}

int call_arity_may_raise(Compiler *c, Scope *m, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int pos_argc = 0;
  int kwh = nt_argv_split_kwh(nt, argv, argc, &pos_argc);
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  if (P.role == KWH_REFUSED) return 1;
  char msg[512];
  if (!nt_argv_has_splat(nt, argv, pos_argc) && P.count != KWC_NONEMPTY &&
      arity_count_error(c, m, pos_argc + P.count, msg, sizeof msg)) return 1;
  return !arity_unjudged(c, m) && kw_plan_error(&P, msg, sizeof msg);
}

int fwd_slot_base(Compiler *c, Scope *encl) {
  int fwd_base = 0;
  while (fwd_base < encl->nparams &&
         (!encl->pnames[fwd_base] ||
          strncmp(encl->pnames[fwd_base], "__fwd_", 6) != 0)) fwd_base++;
  if (fwd_base < encl->nparams) return fwd_base;
  if (scope_has_forwarding_param(c, encl)) return encl->nparams;
  return 0;
}

/* An excess count is conclusive only if all ordinary callers pass
   the same count. A wider sibling call can inflate the forwarding slots. */
static int fwd_all_calls_exact(Compiler *c, const Scope *encl, int fwd_base, int nfwd) {
  const char *enm = encl ? comp_scope_user_name(encl) : NULL;
  if (!enm || !enm[0]) return 0;
  const NodeTable *nt = c->nt;
  int seen = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, enm)) continue;
    int ac = 0;
    const int *av = call_args(nt, id, &ac);
    if (nt_argv_only_forwarding(nt, av, ac)) continue;
    int pos = 0;
    nt_argv_split_kwh(nt, av, ac, &pos);
    if (nt_argv_has_splat(nt, av, pos)) return 0;
    if (pos - fwd_base != nfwd) return 0;
    seen = 1;
  }
  return seen;
}

int fwd_arity_count_error(Compiler *c, Scope *m, int fwd_arg, char *msg, size_t n) {
  Scope *encl = comp_scope_of(c, fwd_arg);
  if (!m || !encl) return 0;
  int fwd_base = fwd_slot_base(c, encl);
  int nfwd = 0;
  if (scope_has_forwarding_param(c, encl)) {
    for (int i = fwd_base; i < encl->nparams; i++)
      if (encl->pnames[i] && strncmp(encl->pnames[i], "__fwd_", 6) == 0) nfwd++;
  } else {
    nfwd = encl->nparams - fwd_base;
  }
  int nreq = 0, ntot = 0;
  positional_arity(c, m, &nreq, &ntot);
  int rs = arity_recv_slot(c, m);
  if (nfwd < nreq - rs) return arity_count_error(c, m, nfwd + rs, msg, n);
  if (m->rest_idx < 0 && nfwd > ntot - rs && fwd_all_calls_exact(c, encl, fwd_base, nfwd))
    return arity_count_error(c, m, nfwd + rs, msg, n);
  return 0;
}

int call_static_arity_error(Compiler *c, Scope *m, int argc, const int *argv, char *msg, size_t n) {
  const NodeTable *nt = c->nt;
  if (!m) return 0;
  if (nt_argv_only_forwarding(nt, argv, argc))
    return fwd_arity_count_error(c, m, argv[0], msg, n);
  int pos_argc = 0;
  int kwh = nt_argv_split_kwh(nt, argv, argc, &pos_argc);
  int has_splat = nt_argv_has_splat(nt, argv, pos_argc);
  KwPlan P;
  kw_plan(c, m, kwh, &P);
  if (P.role == KWH_REFUSED) {
    if (!P.literal || P.args_first) return 0;
    snprintf(msg, n, "no keywords accepted");
    return 1;
  }
  if (!has_splat && !P.args_first && P.count != KWC_NONEMPTY &&
      arity_count_error(c, m, pos_argc + P.count, msg, n))
    return 1;
  if (!has_splat && !P.args_first && !arity_unjudged(c, m) && kw_plan_error(&P, msg, n))
    return 1;
  return 0;
}

/* ---- Argument layout ---- */

/* A splat can shift the trailing positional hash. Every fixed slot it
   can reach must be able to hold it once types have settled. */
static int kwh_rides_gather(Compiler *c, Scope *m, int kwh, const int *argv, int pos_argc) {
  const NodeTable *nt = c->nt;
  if (kwh < 0 || kwh_only_spreads(nt, kwh) || kwh_consumed_by_kwparam(c, m, kwh)) return 0;
  int fk = -1;
  for (int k = 0; k < pos_argc && fk < 0; k++)
    if (nt_kind(nt, argv[k]) == NK_SplatNode) fk = k;
  if (fk < 0) return 0;
  for (int i = 0; i < m->nparams && !layout_untyped; i++) {
    if (i == m->rest_idx || !gather_reaches(c, m, argv, pos_argc, 2, pos_argc, i)) continue;
    LocalVar *p = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
    TyKind pt = p ? p->type : TY_UNKNOWN;
    if (!ty_is_hash(pt) && pt != TY_POLY) return 0;
  }
  return 1;
}

/* In `f(*a, 3)` the length of a decides where 3 binds. For `def f(x, *r)`,
   `f(*[], 3)` gives 3 to x and leaves r empty. Gather the arguments when
   a static slot would assume a particular splat length. */
static int arg_layout_gathers(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, int inlined) {
  const NodeTable *nt = c->nt;
  if (!m || !argv || m->cs_synth) return 0;
  if (params_synthesized(c, m)) return 0;
  if (kwh_gathers(c, m, kwh, argv, pos_argc)) return 1;
  int rides = kwh_rides_gather(c, m, kwh, argv, pos_argc);
  int lead = m->rest_idx >= 0 ? m->rest_idx : m->nparams;
  int nspl = 0, sk = -1, dyn = 0;
  for (int k = 0; k < pos_argc; k++) {
    if (nt_kind(nt, argv[k]) != NK_SplatNode) continue;
    nspl++; sk = k;
    int after = rides;
    for (int j = k + 1; j < pos_argc && !after; j++)
      if (nt_kind(nt, argv[j]) != NK_BlockArgumentNode) after = 1;
    if (after && k < lead) dyn = 1;
  }
  if (nspl == 0) return 0;
  if (!dyn && !inlined && !opt_before_required(c, m) && !default_refs_earlier_param(c, m) &&
      !(m->rest_idx >= 0 && m->npost_rest > 0 && sk >= pos_argc - m->npost_rest))
    return 0;
  if (kwh >= 0 && !rides && !kwh_consumed_by_kwparam(c, m, kwh)) return 0;
  return 1;
}

static int splat_spreads_in_place(Compiler *c, int splat) {
  int inner = nt_ref(c->nt, splat, "expression");
  if (layout_untyped) return 1;
  if (inner < 0) return anon_rest_param_name(c, splat) != NULL;
  TyKind at = repr_as_ty(c, inner);
  return ty_is_untyped(at) || splat_operand_is_scalar(at) || ty_is_array(at) ||
         at == TY_POLY_ARRAY;
}

static const ClassInfo *layout_data_members(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh) {
  if (!layout_untyped || !argv || kwh >= 0 || !m->name || m->is_cmethod || m->class_id < 0 ||
      !is_initialize_name(m->name)) return NULL;
  if (nt_argv_has(c->nt, argv, pos_argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) return NULL;
  int dk = data_new_kw_class(c, m->class_id, (int)(m - c->scopes), pos_argc);
  return dk >= 0 ? &c->classes[dk] : NULL;
}

/* For a bare super the forwarded arguments can have positions but
   no AST nodes. With a null argv, ARG_NODE still indexes those positions. */
void arg_layout(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, int inlined, ArgLayout *L) {
  const NodeTable *nt = c->nt;
  memset(L, 0, offsetof(ArgLayout, kw));
  kw_plan_clear(&L->kw, kwh);
  L->kwh = kwh; L->pos_argc = pos_argc; L->splat = -1; L->rest_kwh = -1;
  L->n = m ? m->nparams : 0;
  if (L->n == 0) {
    L->from = NULL;
    L->arg = NULL;
  } else if (L->n <= ARG_LAYOUT_INLINE) {
    L->from = L->from_inline;
    L->arg = L->arg_inline;
  } else {
    L->from = sp_xcalloc((size_t)L->n, sizeof *L->from);
    L->arg = sp_xcalloc((size_t)L->n, sizeof *L->arg);
  }
  if (!m) return;
  scope_param_shape(c, m);
  int has_splat = argv && nt_argv_has_splat(nt, argv, pos_argc);
  if (kwh < 0 && !has_splat && m->rest_idx < 0 && m->kwrest_idx < 0 &&
      m->ps_nkw == 0 && !opt_before_required(c, m)) {
    L->kwh_slot = -1;
    L->bind_argc = pos_argc;
    L->rest_argc = pos_argc;
    for (int i = 0; i < L->n; i++) {
      if (i < pos_argc) { L->from[i] = ARG_NODE; L->arg[i] = i; }
      else { L->from[i] = ARG_DEFAULT; L->arg[i] = -1; }
    }
    return;
  }
  L->kwh_slot = kwh_positional_slot(c, m, kwh, pos_argc);
  L->bind_argc = pos_argc + (L->kwh_slot >= 0 ? 1 : 0);
  L->rest_argc = rest_bind_argc(c, m, kwh, pos_argc);
  L->rest_kwh = rest_kwh_tail(c, m, kwh, pos_argc);
  if (kwh >= 0 || m->ps_nkw > 0) kw_plan(c, m, kwh, &L->kw);
  if (kwh >= 0 && has_splat) L->kw.args_first = 1;
  if (L->kw.args_first && kwh_merged(c, m, kwh)) L->kw.args_first = 0;
  if (L->kw.args_first) {
    int neff = 0, spread_eff = 0;
    for (int k = 0; argv && k < pos_argc; k++) {
      int v = nt_kind(nt, argv[k]) == NK_SplatNode ? nt_ref(nt, argv[k], "expression") : argv[k];
      if (v >= 0 && nt_kind(nt, v) != NK_BlockArgumentNode && subtree_has_side_effect(c, v)) neff++;
    }
    int en = 0; const int *el = nt_arr(nt, kwh, "elements", &en);
    for (int e = 0; e < en; e++) {
      int v = nt_ref(nt, el[e], "value"), key = nt_ref(nt, el[e], "key");
      if (key >= 0 && subtree_has_side_effect(c, key)) neff++;
      if (v < 0 || !subtree_has_side_effect(c, v)) continue;
      neff++;
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode) spread_eff++;
    }
    if (neff == 0 || (neff == 1 && spread_eff == 1)) L->kw.args_first = 0;
  }
  L->gather = (has_splat || kwh >= 0) ? arg_layout_gathers(c, m, argv, pos_argc, kwh, inlined) : 0;
  if (L->gather) {
    if (kwh_gathers(c, m, kwh, argv, pos_argc)) L->gather_kwh = 1;
    else if (kwh_rides_gather(c, m, kwh, argv, pos_argc)) L->gather_kwh = 2;
  }
  int counted = inlined || L->gather_kwh == 1 || opt_before_required(c, m) || m->rest_idx >= 0;
  if (has_splat && !L->gather && !inlined)
    for (int k = 0; argv && k < pos_argc; k++) {
      if (nt_kind(nt, argv[k]) != NK_SplatNode) continue;
      int reaches = m->rest_idx >= 0 ? k < m->rest_idx : k < m->nparams;
      if (reaches && splat_spreads_in_place(c, argv[k])) L->splat = k;
      break;
    }
  int ntrail = L->splat >= 0 ? pos_argc - L->splat - 1 : 0;
  int trail_from = m->nparams - ntrail;
  const ClassInfo *dm = m->ps_nkw > 0 ? layout_data_members(c, m, argv, pos_argc, kwh) : NULL;
  int has_declkw = m->ps_nkw > 0;
  int has_anykw = m->ps_nkw > 0 || m->ps_fwd;
  for (int i = 0; i < m->nparams; i++) {
    const char *pn = m->pnames[i];
    int declkw = has_declkw && pn && callee_param_is_declared_kwarg(c, m, pn);
    int kwp = has_anykw && pn && callee_has_kwarg(c, m, pn);
    int is_post = m->rest_idx >= 0 && i > m->rest_idx && i <= m->rest_idx + m->npost_rest;
    L->arg[i] = -1;
    int da = dm && declkw ? data_member_arg(dm, pn, pos_argc) : -1;
    if (da >= 0) { L->from[i] = ARG_NODE; L->arg[i] = da; continue; }
    if (i == m->kwrest_idx || declkw) { L->from[i] = ARG_BY_NAME; continue; }
    if (L->gather) {
      L->from[i] = counted ? ARG_GATHERED : ARG_ELEM;
      L->arg[i] = i;
      continue;
    }
    if (i == m->rest_idx) { L->from[i] = ARG_REST; continue; }
    if (is_post) {
      int aidx = L->rest_argc - m->npost_rest + (i - m->rest_idx - 1);
      if (aidx >= 0 && aidx < L->rest_argc) { L->from[i] = ARG_NODE; L->arg[i] = aidx; }
      else L->from[i] = ARG_DEFAULT;
      continue;
    }
    if (m->rest_idx >= 0 && i > m->rest_idx) { L->from[i] = ARG_BY_NAME; continue; }
    if (L->splat >= 0 && i >= L->splat && !kwp) {
      if (ntrail > 0 && i >= trail_from && trail_from > L->splat) {
        int aidx = L->splat + 1 + (i - trail_from);
        if (aidx < pos_argc) { L->from[i] = ARG_NODE; L->arg[i] = aidx; }
        else L->from[i] = ARG_DEFAULT;
      } else { L->from[i] = ARG_ELEM; L->arg[i] = i - L->splat; }
      continue;
    }
    int slot = arg_slot_for_param(c, m, i, L->bind_argc);
    int lim = m->rest_idx >= 0 ? L->rest_argc - m->npost_rest : pos_argc;
    if (slot >= 0 && slot < lim) { L->from[i] = ARG_NODE; L->arg[i] = slot; }
    else if (i == L->kwh_slot && !kwp) L->from[i] = ARG_KWH;
    else L->from[i] = ARG_DEFAULT;
  }
}

void arg_layout_untyped(Compiler *c, Scope *m, const int *argv, int pos_argc, int kwh, ArgLayout *L) {
  layout_untyped = 1;
  arg_layout(c, m, argv, pos_argc, kwh, 0, L);
  layout_untyped = 0;
}

static int positional_layout_is_identity(Compiler *c, Scope *m) {
  scope_param_shape(c, m);
  return m->rest_idx < 0 && m->kwrest_idx < 0 && m->ps_nkw == 0 && !opt_before_required(c, m);
}

int arg_layout_plain_arg(Compiler *c, Scope *m, int pos_argc, int i) {
  if (!m || i < 0 || i >= m->nparams) return -1;
  if (positional_layout_is_identity(c, m)) return i < pos_argc ? i : -1;
  ArgLayout L;
  arg_layout(c, m, NULL, pos_argc, -1, 0, &L);
  int a = i < L.n && L.from[i] == ARG_NODE ? L.arg[i] : -1;
  arg_layout_free(&L);
  return a;
}

int arm_arg_param(Compiler *c, Scope *m) {
  if (!m || m->nparams == 0) return -1;
  if (positional_layout_is_identity(c, m)) return 0;
  ArgLayout L;
  arg_layout(c, m, NULL, 1, -1, 0, &L);
  int pi = -1;
  for (int i = 0; i < L.n; i++)
    if (L.from[i] == ARG_NODE && L.arg[i] == 0) { pi = i; break; }
  arg_layout_free(&L);
  return pi;
}

LocalVar *arm_arg_local(Compiler *c, Scope *m, int *index) {
  int pi = arm_arg_param(c, m);
  if (index) *index = pi;
  return pi >= 0 && m->pnames[pi] ? scope_local(m, m->pnames[pi]) : NULL;
}

int gather_lead_placed(Compiler *c, Scope *m, const int *argv, int argc, int i) {
  const NodeTable *nt = c->nt;
  int pos_argc = 0;
  nt_argv_split_kwh(nt, argv, argc, &pos_argc);
  if (!argv || i < 0 || i >= pos_argc || i >= m->nparams) return 0;
  int nopt = 0;
  for (int k = 0; k <= i; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_SplatNode || ak == NK_BlockArgumentNode || ak == NK_ForwardingArgumentsNode ||
        !m->pnames[k] || k == m->rest_idx || k == m->kwrest_idx ||
        callee_param_is_declared_kwarg(c, m, m->pnames[k])) return 0;
    if (m->pdefault && m->pdefault[k] >= 0) nopt++;
  }
  if (!nopt) return 1;
  int written = 0, nreq = 0;
  for (int k = 0; k < pos_argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak != NK_SplatNode && ak != NK_BlockArgumentNode) written++;
  }
  for (int k = 0; k < m->nparams; k++)
    if (m->pnames[k] && k != m->rest_idx && k != m->kwrest_idx && !(m->pdefault && m->pdefault[k] >= 0) &&
        !callee_param_is_declared_kwarg(c, m, m->pnames[k])) nreq++;
  return written - nreq >= nopt;
}

static int gather_lead_arg(Compiler *c, Scope *m, const int *argv, int argc, int i) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (!gather_lead_placed(c, m, argv, argc, i)) return -1;
  int x = argv[i];
  NodeKind xk = nt_kind(nt, x);
  const char *vn = xk == NK_LocalVariableReadNode ? nt_str(nt, x, "name") : NULL;
  LocalVar *lv = vn ? scope_local(comp_scope_of(c, x), vn) : NULL;
  int nd = 0, *dfl = call_site_defaults(c, m, kwh, &nd), rebound = 0;
  for (int j = i + 1; j < argc + nd && !rebound; j++) {
    int after = j < argc ? argv[j] : dfl[j - argc];
    if (vn) rebound = subtree_writes_var(c, after, vn, VW_LOCAL) ||
                      (lv && lv->is_cell && subtree_has_side_effect(c, after));
    else if (xk == NK_InstanceVariableReadNode) rebound = subtree_has_side_effect(c, after);
    else rebound = read_rebound_by_core(c, x, after, 1, NULL);
  }
  free(dfl);
  return rebound ? -1 : i;
}

typedef struct {
  const int *argv;
  int argc, kwh, pos_argc, nsplat, splat, state;
  ArgLayout L;
} ArgBind;

static void arg_bind_begin(Compiler *c, Scope *m, const int *argv, int argc, ArgBind *B) {
  const NodeTable *nt = c->nt;
  B->argv = argv; B->argc = argc; B->pos_argc = argc; B->kwh = -1; B->splat = -1;
  B->nsplat = 0; B->state = 0;
  if (!m) return;
  B->kwh = nt_argv_split_kwh(nt, argv, argc, &B->pos_argc);
  for (int k = 0; k < B->pos_argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_ForwardingArgumentsNode) return;
    if (ak == NK_SplatNode) { B->nsplat++; B->splat = argv[k]; }
  }
  if (B->kwh < 0 && !B->nsplat && m->rest_idx < 0 && m->kwrest_idx < 0) {
    int plain = 1;
    for (int k = 0; k < m->nparams && plain; k++)
      if ((m->pdefault && m->pdefault[k] >= 0) ||
          (m->pnames[k] && callee_param_is_declared_kwarg(c, m, m->pnames[k]))) plain = 0;
    if (plain) { B->state = 1; return; }
  }
  arg_layout(c, m, argv, B->pos_argc, B->kwh, 0, &B->L);
  B->state = 2;
}

static void arg_bind_end(ArgBind *B) {
  if (B->state == 2) arg_layout_free(&B->L);
}

static int arg_bind_param(Compiler *c, Scope *m, ArgBind *B, int i, int *spread) {
  const NodeTable *nt = c->nt;
  const int *argv = B->argv;
  int argc = B->argc, kwh = B->kwh, pos_argc = B->pos_argc, nsplat = B->nsplat, splat = B->splat;
  if (spread) *spread = -1;
  if (!m || i < 0 || i >= m->nparams || B->state == 0) return -1;
  if (B->state == 1) return i < argc ? argv[i] : -1;
  ArgLayout *L = &B->L;
  int a = -1;
  const char *pn = m->pnames[i];
  int lead = L->gather ? gather_lead_arg(c, m, argv, argc, i) : -1;
  if (L->from[i] == ARG_NODE) a = argv[L->arg[i]];
  else if (L->from[i] == ARG_KWH) a = kwh;
  else if (lead >= 0) a = argv[lead];
  else if (L->from[i] == ARG_ELEM || L->from[i] == ARG_GATHERED) {
    if (nsplat == 1 && spread) *spread = nt_ref(nt, splat, "expression");
    int flat_n = 0, ok = 1;
    for (int k = 0; k < pos_argc && ok; k++) {
      if (nt_kind(nt, argv[k]) != NK_SplatNode) { flat_n++; continue; }
      int lit = nt_ref(nt, argv[k], "expression");
      int en = 0; const int *el = lit >= 0 && nt_kind(nt, lit) == NK_ArrayNode ? nt_arr(nt, lit, "elements", &en) : NULL;
      if (!el && !(lit >= 0 && nt_kind(nt, lit) == NK_ArrayNode)) { ok = 0; break; }
      for (int e = 0; e < en; e++) if (nt_kind(nt, el[e]) == NK_SplatNode) ok = 0;
      flat_n += en;
    }
    if (ok) {
      int *flat = sp_xmalloc(sizeof(int) * (size_t)(flat_n + 1)), f = 0;
      for (int k = 0; k < pos_argc; k++) {
        if (nt_kind(nt, argv[k]) != NK_SplatNode) { flat[f++] = argv[k]; continue; }
        int en = 0; const int *el = nt_arr(nt, nt_ref(nt, argv[k], "expression"), "elements", &en);
        for (int e = 0; e < en; e++) flat[f++] = el[e];
      }
      if (kwh >= 0) flat[f] = kwh;
      ArgLayout F;
      arg_layout(c, m, flat, flat_n, kwh, 0, &F);
      if (F.from[i] == ARG_NODE) a = flat[F.arg[i]];
      arg_layout_free(&F);
      free(flat);
    }
  } else if (L->from[i] == ARG_BY_NAME && i != m->kwrest_idx && pn &&
             callee_has_kwarg(c, m, pn)) {
    int en = 0; const int *el = kwh >= 0 ? nt_arr(nt, kwh, "elements", &en) : NULL;
    int nds = 0, ds = -1;
    for (int e = 0; e < en; e++)
      if (nt_kind(nt, el[e]) == NK_AssocSplatNode) { nds++; ds = el[e]; }
    if (!kwh_merged(c, m, kwh)) a = kwh_lookup(nt, kwh, pn);
    if (a < 0 && nds == 1 && spread) *spread = nt_ref(nt, ds, "value");
  }
  return a;
}

int arg_layout_param_node(Compiler *c, Scope *m, int call, int i, int *spread) {
  if (spread) *spread = -1;
  if (!m || i < 0 || i >= m->nparams) return -1;
  int argc = 0;
  const int *argv = call_args(c->nt, call, &argc);
  ArgBind B;
  arg_bind_begin(c, m, argv, argc, &B);
  int a = arg_bind_param(c, m, &B, i, spread);
  arg_bind_end(&B);
  return a;
}

static int positional_offset_from_end(Compiler *c, Scope *m, int j) {
  int end = 0, fixed = m->rest_idx < 0;
  while (end < m->nparams && end != m->kwrest_idx &&
         !callee_param_is_declared_kwarg(c, m, m->pnames[end])) {
    if (m->pdefault && m->pdefault[end] >= 0) fixed = 0;
    end++;
  }
  if (j < 0 || j >= end || j == m->rest_idx) return 0;
  return fixed || j >= end - m->npost_rest ? end - j : 0;
}

/* Map a parent parameter back to the slot bare super forwards.
   Keywords match by name. A rest can change the number of positionals,
   so match guaranteed trailing arguments by their distance from the end. */
int zsuper_param_source(Compiler *c, Scope *s, Scope *pm, int j) {
  if (!s || !pm || j < 0 || j >= pm->nparams || !pm->pnames[j] || j == pm->kwrest_idx) return -1;
  if (callee_param_is_declared_kwarg(c, pm, pm->pnames[j])) {
    if (!callee_param_is_declared_kwarg(c, s, pm->pnames[j])) return -1;
    for (int k = 0; k < s->nparams; k++)
      if (s->pnames[k] && sp_streq(s->pnames[k], pm->pnames[j])) return k;
    return -1;
  }
  int npos = 0;
  while (npos < s->nparams && npos != s->rest_idx && npos != s->kwrest_idx &&
         !callee_param_is_declared_kwarg(c, s, s->pnames[npos])) npos++;
  if (s->rest_idx >= 0) {
    int lead = j;
    if (pm->rest_idx < 0 && opt_before_required(c, pm))
      for (int k = 0; k <= j && lead >= 0; k++)
        if (pm->pdefault && pm->pdefault[k] >= 0) lead = -1;
    if (j < npos && j != pm->rest_idx && !(pm->rest_idx >= 0 && j > pm->rest_idx) && lead >= 0)
      return j;
    int off = positional_offset_from_end(c, pm, j);
    int s_kw = s->kwrest_idx >= 0;
    for (int k = npos; k < s->nparams && !s_kw; k++)
      if (k != s->rest_idx && callee_param_is_declared_kwarg(c, s, s->pnames[k])) s_kw = 1;
    if (off < 1 || off > s->npost_rest || !s->pnames[s->rest_idx] ||
        (s_kw && !callee_declares_kwargs(c, pm) && pm->kwrest_idx < 0)) return -1;
    return s->rest_idx + s->npost_rest + 1 - off;
  }
  return arg_layout_plain_arg(c, pm, npos, j);
}

/* ---- Dispatch arity queries ---- */

Scope *dispatch_first_arm(Compiler *c, int call, int cid, const char *name) {
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid)) continue;
    int kmi = cplan_method_target(c, call, k, name, 0, NULL);
    if (kmi >= 0 && scope_has_callable_symbol(c, kmi)) return &c->scopes[kmi];
  }
  return NULL;
}

int dispatch_count_judged(Compiler *c, const Scope *pm, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  if (!pm || (!argv && argc)) return 0;
  for (int k = 0; k < argc; k++) {
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_ForwardingArgumentsNode || ak == NK_BlockArgumentNode) return 0;
  }
  if (params_are_call_args(c, pm)) return 1;
  for (int i = 0; i < pm->nparams; i++)
    if (pm->pnames[i] && scope_param_synthesized(c, pm, i)) return 0;
  return 1;
}

static int dispatch_accessor_answers(Compiler *c, int call, int cid, const char *name) {
  const char *wbase = NULL;
  int is_wr = (wbase = setter_base(name)) != NULL;
  for (int k = 0; k < c->nclasses; k++) {
    if (!is_descendant(c, k, cid) || dispatch_arm_scope(c, cplan_method_target(c, call, k, name, 0, NULL)) >= 0) continue;
    if (call_attr_target(c, -1, k, name, CT_ATTR, NULL) || (is_wr && call_attr_target(c, -1, k, wbase, CT_ATTR | CT_WRITER, NULL))) return 1;
  }
  return 0;
}

int dispatch_count_misfits(Compiler *c, int call, int cid, const char *name) {
  const NodeTable *nt = c->nt;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || !sp_streq(nt_str(nt, call, "name"), name) ||
      cplan_dispatch_miss(c, call, cid) == CM_NONE || dispatch_accessor_answers(c, call, cid, name))
    return 0;
  Scope *pm = dispatch_first_arm(c, call, cid, name);
  int argc = 0;
  const int *argv = call_args(nt, call, &argc);
  return dispatch_count_judged(c, pm, argv, argc) && call_arity_may_raise(c, pm, argc, argv);
}
