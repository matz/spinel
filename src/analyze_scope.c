#include "analyze_internal.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "value_pos.h"
#include "value_origin.h"
#include "holder.h"
#include "method_table_check.h"
#include "sp_strtab.h"
#include "ct_eval.h"
#include <stdint.h>
#include <ctype.h>
#include <stdio.h>
#include <unistd.h>   /* access: ffi_lib_flag */
#include <stdlib.h>

/* `...` forwards the caller's args verbatim, so rather than a rest array we
   synthesize concrete positional params whose count is the widest positional
   arg count across this method's call sites (the compiler already knows the
   args it receives). Returns that count. Matches call sites by name -- the
   common free-function / single-definition forwarding case (#1288). */
static int forwarding_call_arity(Compiler *c, const char *mname) {
  const NodeTable *nt = c->nt;
  int maxarg = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_CallNode) continue;
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, mname)) continue;
    int a = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    if (an == 0) continue;
    /* a `foo(...)` forwarding call is not a concrete arg count */
    if (nt_argv_only_forwarding(nt, av, an)) continue;
    int pos = an;
    if (nt_argv_kwh(nt, av, an) >= 0) pos = an - 1;
    if (pos > maxarg) maxarg = pos;
  }
  return maxarg;
}

static void add_kwhash_key_params(const NodeTable *nt, Scope *s, int kwh) {
  int en = 0; const int *els = nt_arr(nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    int key = nt_ref(nt, els[e], "key");
    NodeKind kk = nt_kind(nt, key);
    const char *kn = (kk == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
    if (!kn) continue;
    int dup = 0;
    for (int p = 0; p < s->nparams; p++) if (s->pnames[p] && sp_streq(s->pnames[p], kn)) { dup = 1; break; }
    if (!dup) scope_add_param(s, kn, NULL, -1);
  }
}

/* The required, then the optional parameters of ParametersNode pn, each
   with its default. */
static void collect_positional_params(Compiler *c, int pn, Scope *s) {
  if (pn < 0) return;
  int rn = 0;
  const int *reqs = nt_arr(c->nt, pn, "requireds", &rn);
  for (int i = 0; i < rn; i++) {
    const char *pname = nt_str(c->nt, reqs[i], "name");
    if (pname) scope_add_param(s, pname, nt_wname(c->nt, reqs[i]), -1);
  }
  int on = 0;
  const int *opts = nt_arr(c->nt, pn, "optionals", &on);
  for (int i = 0; i < on; i++) {
    const char *pname = nt_str(c->nt, opts[i], "name");
    int dv = nt_ref(c->nt, opts[i], "value");
    if (pname) scope_add_param(s, pname, nt_wname(c->nt, opts[i]), dv);
  }
}

/* The parameters of each method scope the walk made of a def that took `...`
   (it left them to the forwarding lowering, which runs after the walk, on the
   record): collected once that lowering has given the def its shape */
void scope_forwarding_params(Compiler *c) {
  const NodeTable *nt = c->nt;
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    int dn = sc->def_node;
    if (!sc->params_later || dn < 0 || dn >= nt->count) continue;
    sc->params_later = 0;
    collect_def_params(c, dn, sc);
    comp_touch_scope(sc->idx);
  }
}
void collect_def_params(Compiler *c, int def_id, Scope *s) {
  int pn = nt_ref(c->nt, def_id, "parameters");
  if (pn < 0) return;
  collect_positional_params(c, pn, s);
  int rp = nt_ref(c->nt, pn, "rest");
  if (rp >= 0) {
    NodeKind rpk = nt_kind(c->nt, rp);
    if (rpk == NK_RestParameterNode) {
      const char *rname = nt_str(c->nt, rp, "name");
      /* An anonymous `*` (Ruby 3.0 `def m(a, *) = f(a, *)`) has no name; give it
         a synthetic one so it is a real rest local, and the anonymous `*` at the
         forwarding call site resolves to it (the same name-independent model the
         anonymous `&` block forward uses). */
      if (!rname) rname = "__anon_rest";
      if (rname) {
        scope_reserve_param(s);
        s->pdefault[s->nparams] = -1;
        s->pnames[s->nparams++] = sp_xstrdup(rname);
        LocalVar *lv = scope_local_intern(s, rname);
        lv->is_param = 1;
        lv_set_wname(lv, nt_wname(c->nt, rp));
        slot_rule(c, lv, TY_POLY_ARRAY, -1, "by construction: a splat parameter holds the extra arguments of every call, untyped");
        s->rest_idx = s->nparams - 1;
      }
    }
  }
  /* post-splat required parameters (Prism "posts" array) */
  int postn = 0;
  const int *posts = nt_arr(c->nt, pn, "posts", &postn);
  for (int i = 0; i < postn; i++) {
    const char *pname = nt_str(c->nt, posts[i], "name");
    if (pname) scope_add_param(s, pname, nt_wname(c->nt, posts[i]), -1);
  }
  if (postn > 0) s->npost_rest = postn;
  int kn = 0;
  const int *kws = nt_arr(c->nt, pn, "keywords", &kn);
  for (int i = 0; i < kn; i++) {
    NodeKind pk = nt_kind(c->nt, kws[i]);
    if (pk == NK_NONE) continue;
    const char *pname = nt_str(c->nt, kws[i], "name");
    int dv = pk == NK_OptionalKeywordParameterNode ? nt_ref(c->nt, kws[i], "value") : -1;
    if (pname) scope_add_param(s, pname, nt_wname(c->nt, kws[i]), dv);
  }
  int kwrp = nt_ref(c->nt, pn, "keyword_rest");
  if (kwrp >= 0) {
    NodeKind kwrpk = nt_kind(c->nt, kwrp);
    if (kwrpk == NK_KeywordRestParameterNode) {
      const char *kwrname = nt_str(c->nt, kwrp, "name");
      /* An anonymous `**` (`def m(**) = f(**)`) has no name; give it a synthetic
         one so it is a real kwrest local that the anonymous `**` at the forwarding
         call site resolves to (mirrors __anon_rest for positional `*`). */
      if (!kwrname) kwrname = "__anon_kwrest";
      if (kwrname) {
        LocalVar *lv = scope_local_intern(s, kwrname);
        lv->is_param = 1;
        lv_set_wname(lv, nt_wname(c->nt, kwrp));
        lv_set_type(lv, TY_SYM_POLY_HASH);
        scope_reserve_param(s);
        s->pdefault[s->nparams] = -1;
        s->pnames[s->nparams++] = sp_xstrdup(kwrname);
        s->kwrest_idx = s->nparams - 1;
      }
    }
  }
  int bp = nt_ref(c->nt, pn, "block");
  if (bp >= 0 && nt_kind(c->nt, bp) == NK_BlockParameterNode) {
    const char *bn = nt_str(c->nt, bp, "name");
    s->blk_param = sp_xstrdup(bn ? bn : "");
    /* Register the &block param as a local so mark_proc_captures can find it
       and mark it is_cell when a nested proc body captures it. */
    if (bn && bn[0]) {
      LocalVar *blv = scope_local_intern(s, bn);
      blv->is_param = 1;
      lv_set_wname(blv, nt_wname(c->nt, bp));
      lv_set_type(blv, TY_PROC);
    }
  }
  /* `def foo(...)`: Prism attaches a ForwardingParameterNode as keyword_rest.
     Synthesize concrete positional params __fwd_0.. (arity from the call
     sites); their types fall out of the normal call-site param seeding and a
     `bar(...)` body forwards them directly -- no rest/splat machinery (#1288). */
  {
    if (def_takes_forwarding(c->nt, def_id) && s->name) {
      /* Concrete leading params (`def f(a, ...)`) consume the first call args;
         only the remainder is forwarded, so synthesize one __fwd_ slot per
         forwarded arg, not per total arg. The zero-leading case (`def f(...)`)
         is unchanged (fwd_base == 0). */
      int fwd_base = s->nparams;
      int arity = forwarding_call_arity(c, s->name);
      int nfwd = arity - fwd_base; if (nfwd < 0) nfwd = 0;
      for (int i = 0; i < nfwd; i++) {
        char nm[24]; snprintf(nm, sizeof nm, "__fwd_%d", i);
        scope_add_param(s, nm, NULL, -1);
      }
      /* Keyword args ride the same model: spinel compiles keyword params as
         positional C params mapped at the call site by name, so synthesizing a
         param named after each forwarded key lets the positional forward carry
         it (#1288). Collect the union of keys across the call sites. */
      const NodeTable *nt = c->nt;
      for (int id = 0; id < nt->count; id++) {
        NodeKind k = nt_kind(nt, id);
        if (k != NK_CallNode || !nt_str(nt, id, "name") ||
            !sp_streq(nt_str(nt, id, "name"), s->name)) continue;
        int an; const int *av = nt_call_args(nt, id, &an);
        if (nt_argv_kwh(nt, av, an) < 0) continue;
        add_kwhash_key_params(nt, s, av[an - 1]);
      }
    }
  }
}

/* True if `s` is a `def m(...)` forwarding method (keyword_rest is a
   ForwardingParameterNode). */
static int scope_is_forwarding(Compiler *c, Scope *s) {
  return s && def_takes_forwarding(c->nt, s->def_node);
}

/* The method `s`'s body forwards `...` to (a `callee(...)` call, `super(...)`
   or a bare `super`). Returns the callee scope index of the first such call
   that resolves, or -1 if none does. `*sole`, when asked, says whether every
   forwarding call resolves, and to that one scope. */
static int forwarding_target_scan(Compiler *c, Scope *s, int *sole) {
  const NodeTable *nt = c->nt;
  int first = -1, one = 1;
  for (int id = 0; id < nt->count; id++) {
    const char *ty = nt_type(nt, id);
    NodeKind k = nt_kind(nt, id);
    if (!ty || comp_scope_of(c, id) != s) continue;
    int is_super = k == NK_ForwardingSuperNode;
    if (!is_super) {
      if (k != NK_CallNode && k != NK_SuperNode) continue;
      int a = nt_ref(nt, id, "arguments");
      int an = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (!nt_argv_only_forwarding(nt, av, an)) continue;
      is_super = k == NK_SuperNode;
    }
    int mi = -1;
    if (is_super) {
      const Scope *st = comp_super_site(c, s);
      if (st->class_id >= 0 && !st->is_cmethod && st->name)
        mi = cplan_super_target(c, id, s, NULL);
    }
    else {
      const char *cn = nt_str(nt, id, "name");
      /* a receiver-qualified target is not resolved here */
      if (cn && nt_ref(nt, id, "receiver") < 0) {
        mi = call_target(c, id, -1, cn, CT_TOP, NULL);
        if (mi < 0 && s->class_id >= 0) mi = call_target(c, id, s->class_id, cn, 0, NULL);
        if (mi < 0 && s->class_id >= 0) mi = call_target(c, id, s->class_id, cn, CT_CMETHOD, NULL);
      }
    }
    if (mi < 0 || (first >= 0 && mi != first)) one = 0;
    if (first < 0 && mi >= 0) first = mi;
  }
  if (sole) *sole = one && first >= 0;
  return first;
}
static int forwarding_target_idx(Compiler *c, Scope *s) {
  return forwarding_target_scan(c, s, NULL);
}

/* A `Klass.new(...)` call whose receiver names a class that constructs
   through `init` (its `initialize` resolves to that scope). */
static int new_site_reaches(Compiler *c, int id, int init) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, id, "name");
  if (!cn || !sp_streq(cn, "new")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  NodeKind rk = nt_kind(nt, recv);
  if (!nt_is_const_ref_kind(rk))
    return 0;
  int cid = const_node_class_index(c, recv);
  return cid >= 0 && cplan_hook_target(c, id, cid, "initialize", NULL) == init;
}

/* `def initialize(...)` is reached through `Klass.new(...)`, never a call named
   `initialize`, so its forwarded params come from the `new` sites. */
static void initialize_forwarding_params(Compiler *c, int init) {
  Scope *s = &c->scopes[init];
  const NodeTable *nt = c->nt;
  int lead = 0;
  while (lead < s->nparams && (!s->pnames[lead] || strncmp(s->pnames[lead], "__fwd_", 6) != 0)) lead++;
  int nfwd = 0;
  for (int p = 0; p < s->nparams; p++)
    if (s->pnames[p] && strncmp(s->pnames[p], "__fwd_", 6) == 0) nfwd++;
  /* The synthesized parameters are as many as the widest `new` site passes,
     and a narrower site fills the rest with nil, which the forward then
     hands to the parent in place of a default it should have left alone
     (`B.new(1)` beside `B.new(1, 5)` into `initialize(a, b = 2)` gave
     [1, nil]); a splat has no count to size them by, and a parent *rest
     takes what remains. None of these has a right answer in this model, so
     they are refused rather than compiled wrong. */
  int pos_min = -1, pos_max = -1;
  for (int id = 0; id < nt->count; id++) {
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k != NK_CallNode || !new_site_reaches(c, id, init)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (nt_argv_only_forwarding(nt, av, an)) continue;
    int kwh = nt_argv_kwh(nt, av, an);
    int pos = kwh >= 0 ? an - 1 : an;
    for (int k = 0; k < pos; k++)
      if (nt_kind(nt, av[k]) == NK_SplatNode)
        unsupported_feature(c, id, "a splat argument to `new` of a class whose initialize forwards `...`: "
                                   "the forward's parameters are sized from the call's argument count");
    if (pos_min < 0 || pos < pos_min) pos_min = pos;
    if (pos > pos_max) pos_max = pos;
    if (pos_min != pos_max)
      unsupported_feature(c, id, "`new` sites passing different numbers of arguments to a class whose "
                                 "initialize forwards `...`: a shorter call would pass nil where the parent "
                                 "expects its default");
    while (nfwd < pos - lead) {
      char nm[24]; snprintf(nm, sizeof nm, "__fwd_%d", nfwd++);
      scope_add_param(s, nm, NULL, -1);
    }
    if (kwh >= 0) add_kwhash_key_params(nt, s, kwh);
  }
  {
    int tgt = forwarding_target_idx(c, s);
    if (tgt >= 0 && tgt != init && c->scopes[tgt].rest_idx >= 0)
      unsupported_feature(c, s->def_node, "an initialize forwarding `...` to a parent initialize with a *rest "
                                          "parameter: the forward's fixed parameters cannot fill a rest");
  }
}

/* Chained `...`: a forwarding method called only via another `f(...)` forward
   has no concrete call site, so its call-site arity is 0. Top its synthesized
   positional params up to its forwarding target's arity, to a fixpoint, so
   `def h(...); f(...); end; def f(...); g(a,b); end` propagates g's arity back
   through f and h (#1288). */
void topup_forwarding_arity(Compiler *c) {
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->name && sp_streq(sc->name, "initialize") && !sc->is_cmethod &&
        sc->class_id >= 0 && scope_is_forwarding(c, sc))
      initialize_forwarding_params(c, s);
  }
  int changed = 1;
  for (int iter = 0; iter < 32 && changed; iter++) {
    changed = 0;
    for (int s = 1; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      if (!scope_is_forwarding(c, sc)) continue;
      int sole = 0;
      int tgt = forwarding_target_scan(c, sc, &sole);
      if (tgt < 0 || tgt == s) continue;
      /* a forwarder whose every `...` reaches one method keeps its keyword
         policy (scope_refuses_keywords); one that picks among several
         cannot say which will take the keywords, so none is recorded:
         `def w(c, ...) = c ? m(...) : n(...)` must not refuse `n`'s
         keywords because `m` says `**nil` */
      sc->fwd_target1 = sole ? tgt + 1 : 0;
      int want = c->scopes[tgt].nparams;
      while (sc->nparams < want) {
        char nm[24]; snprintf(nm, sizeof nm, "__fwd_%d", sc->nparams);
        scope_add_param(sc, nm, NULL, -1);
        changed = 1;
      }
    }
  }
}

/* The edges node_value_used_in_body climbs: the conditionals, a rescue modifier,
   a begin and its rescue clauses, and the one value of a `return`. A
   begin's body is a value only when no else follows it. Not `||` or `&&`:
   the C of an operator whose operand is the void call of initialize does
   not compile, so a `super` there stays refused. */
enum { SUPER_CLIMB = VPS_IF | VPS_UNLESS | VPS_CASE | VPS_CASE_IN | VPS_BEGIN | VPS_RESCUE_MOD | VP_FOLLOW_RETURN };

/* Does the climb from `v` to `top` cross a rescue modifier and, with it,
   parentheses, or end at a `return`'s argument (`return begin super rescue
   nil end`)? Such a modifier is emitted as a conditional expression whose
   operand is the void call of initialize, which does not compile: the bare
   modifier is a statement and does, the other stays refused (as does a
   parenthesized `if`, which master cannot emit either). */
static int super_modifier_in_expression(const NodeTable *nt, const int *par, int v, int top, VpUpKind ended) {
  int modifier = 0, parens = 0;
  for (int n = v; n != top && n >= 0;) {
    n = par[n];
    NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
    modifier |= k == NK_RescueModifierNode;
    parens |= k == NK_ParenthesesNode;
  }
  return modifier && (parens || ended == VPU_JUMP);
}

/* Is def node d an instance method's initialize, whose last value `new`
   drops? */
static int def_drops_value(Compiler *c, int d) {
  const NodeTable *nt = c->nt;
  if (nt_ref(nt, d, "receiver") >= 0 || !nt_name_is(nt, d, SYM_INITIALIZE)) return 0;
  int si = elab_def_scope_of(c, d);
  if (si > 0 && si < c->nscopes) return !c->scopes[si].is_cmethod;
  int body = nt_ref(nt, d, "body");
  const Scope *sc = body >= 0 ? comp_scope_of(c, body) : NULL;
  if (sc && sc->def_node == d) return !sc->is_cmethod;
  return 1;
}

/* Is node v's value used? A statement list, a branch, a begin and a rescue
   pass it on to whatever holds them (vp_climb). A statement before a list's
   last, a loop body, an ensure clause, a method body and the block of an
   iterator that ignores its block's value throw it away, and so does a
   defined? or a respond_to? probe that asks about it without running it. A
   method's own last value is used, as its callers' (not followed to them),
   except an initialize's, which `new` drops. */
static int node_value_used_in_body(Compiler *c, const int *par, int v) {
  const NodeTable *nt = c->nt;
  VpUp up;
  VpUpKind ended = vp_climb(nt, par, v, SUPER_CLIMB, &up);
  if (super_modifier_in_expression(nt, par, v, up.node, ended)) return 1;
  switch (ended) {
  case VPU_ROOT:
  case VPU_DROPPED:
    return 0;
  case VPU_GAVE_UP:
    return 1;
  case VPU_JUMP:
    /* `return super` leaves initialize, whose value `new` drops; a
       lambda's return and another method's hand the value on. */
    for (int q = par[up.parent]; q >= 0; q = par[q]) {
      if (nt_kind(nt, q) == NK_LambdaNode) return 1;
      if (nt_kind(nt, q) == NK_BlockNode && par[q] >= 0 && nt_kind(nt, par[q]) == NK_CallNode) {
        const char *cn = nt_str(nt, par[q], "name");
        if (cn && is_lambda_constructor(cn) && nt_ref(nt, par[q], "receiver") < 0) return 1;
      }
      if (nt_kind(nt, q) == NK_DefNode) return !def_drops_value(c, q);
    }
    return 0;
  case VPU_ENDED:
    break;
  }
  /* a loop body, a begin's body beside an else and an ensure clause are run
     for their effect */
  if (vp_up_loop(nt, &up) >= 0 || vp_up_effect_clause(nt, &up)) return 0;
  int p = up.parent;
  switch (nt_kind(nt, p)) {
  case NK_DefNode:
    return !def_drops_value(c, p);
  case NK_DefinedNode:   /* defined?(x) asks about x and never runs it */
    return 0;
  case NK_CallNode: {   /* ...nor does respond_to? run the probes it keeps (desugar_respond_to_probe) */
    int pn = 0;
    const int *pr = nt_arr(nt, p, "rt_probes", &pn);
    for (int i = 0; pr && i < pn; i++)
      if (pr[i] == up.node) return 0;
    /* an arm of a dynamic send (e.g. a boxed socket send's literal arm)
       hands its value to the send itself */
    int dn = 0;
    const int *da = nt_arr(nt, p, "dyn_send_arms", &dn);
    for (int i = 0; da && i < dn; i++)
      if (da[i] == up.node) return node_value_used_in_body(c, par, p);
    return 1;
  }
  case NK_BlockNode: {
    int call = vp_up_block_call(nt, par, &up);
    if (call < 0) return 1;
    if (cplan_block_value_ignored(c, call)) return 0;
    const char *cn = nt_str(nt, call, "name");
    if (cn && is_tap_name(cn)) {
      int tg[CPT_MAX], n = cplan_entries(c, call, tg, CPT_MAX);
      if (n == 0) return 0;
    }
    return 1;
  }
  default:
    return 1;
  }
}

/* $LOAD_PATH ($:, $-I) and $LOADED_FEATURES ($") each name one Array the
   runtime holds, which the program changes in place. CRuby raises NameError
   for an assignment to one ("$: is a read-only variable"); here it would
   bind an ordinary global that no read of the name sees, so it is refused.
   So is an alias with one of them on either side: after `alias $LOAD_PATH
   $mine` CRuby reads the program's own global through the name, and after
   `alias $mine $LOAD_PATH` the new name reads the runtime's Array, where
   here either would bind an ordinary global instead. */
void refuse_readonly_global_write(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = { NK_GlobalVariableWriteNode, NK_GlobalVariableOperatorWriteNode,
                                    NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode,
                                    NK_GlobalVariableTargetNode, NK_AliasGlobalVariableNode };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
    int cnt = 0;
    const int *ids = nt_nodes_of_kind(nt, kinds[k], &cnt);
    for (int i = 0; i < cnt; i++) {
      const char *nm = nt_str(nt, ids[i], "name");
      if (kinds[k] == NK_AliasGlobalVariableNode) {
        int nn = nt_ref(nt, ids[i], "new_name"), on = nt_ref(nt, ids[i], "old_name");
        nm = nn >= 0 ? nt_str(nt, nn, "name") : NULL;
        const char *old = on >= 0 ? nt_str(nt, on, "name") : NULL;
        if (!is_load_path_global(nm) && !is_loaded_features_global(nm)) nm = old;
      }
      if (!is_load_path_global(nm) && !is_loaded_features_global(nm)) continue;
      char msg[160];
      if (kinds[k] == NK_AliasGlobalVariableNode)
        snprintf(msg, sizeof msg, "unsupported alias of `%s` to another global: it names the runtime's own "
                 "Array here", nm);
      else
        snprintf(msg, sizeof msg, "unsupported assignment to `%s`: it is a read-only variable "
                 "(CRuby raises NameError); change its Array in place instead", nm);
      unsupported_feature(c, ids[i], msg);
    }
  }
}

/* Each node's parent in the tree as it stands (-1 for a root), for
   node_value_used_in_body. The caller frees it. */
static int *node_parent_map(const NodeTable *nt) {
  int *par = malloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
  if (!par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int n = 0; n < nt->count; n++) par[n] = -1;
  for (int p = 0; p < nt->count; p++) {
    int nr = nt_num_refs(nt, p), na = nt_num_arrs(nt, p);
    for (int r = 0; r < nr + na; r++) {
      int n = 1, one = r < nr ? nt_ref_at(nt, p, r) : -1;
      const int *kids = r < nr ? &one : nt_arr_at(nt, p, r - nr, &n);
      for (int j = 0; kids && j < n; j++)
        if (kids[j] >= 0 && kids[j] < nt->count) par[kids[j]] = p;
    }
  }
  return par;
}

/* initialize is emitted as a void C function (method_is_void), so `super`
   in a subclass's initialize has no value to give when the parent's
   initialize is one the program wrote: `c = super` assigned the void call.
   CRuby answers the parent's last value. A super whose value is used --
   `c = super`, but also the last statement of a branch or a begin whose
   value is used -- is refused rather than compiled into C that does not
   build. */
void refuse_super_init_value(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  static const NodeKind kinds[] = { NK_SuperNode, NK_ForwardingSuperNode };
  /* (the pass only reads: each super's lookups up its chain, and the
     top-level defs a super that reaches Object asks about, share one walk of
     the scopes per name instead of a scan per super) */
  comp_scope_batch_begin(c);
  for (int k = 0; k < 2; k++) {
    int cnt = 0;
    const int *ids = nt_nodes_of_kind(nt, kinds[k], &cnt);
    for (int i = 0; i < cnt; i++) {
      int v = ids[i];
      Scope *s0 = comp_scope_of(c, v);
      const Scope *s = s0 ? comp_super_site(c, s0) : NULL;
      if (!s || s->is_cmethod || s->class_id < 0 || !s->name || !sp_streq(s->name, "initialize")) continue;
      if (cplan_super_target(c, v, s0, NULL) < 0) continue;
      if (!par) par = comp_parent_map(c);
      if (!node_value_used_in_body(c, par, v)) continue;
      comp_scope_batch_end();   /* (a refusal does not come back here) */
      unsupported_feature(c, v, "unsupported value of `super` in initialize: initialize is compiled to "
                                "return nothing, so the parent's last value is not there to answer "
                                "(see docs/limitations.md)");
    }
  }
  comp_scope_batch_end();
}

/* An explicit call of initialize that binds one of the program's
   (cplan_init_call_void) is the void call of a constructor body, as a
   `super` in initialize is above: where its value is used and is not nil
   (a call typed nil answers its nil beside the void call), it is refused
   rather than compiled into C that does not build. CRuby answers the
   method's last value. Asked on the settled types; a call in a method
   that never runs (comp_scope_may_run), whose body codegen leaves out, is
   not asked. */
void refuse_initialize_call_value(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  for (int id = an_calls_named_first(c, INITIALIZE_NAME); id >= 0; id = an_calls_named_next(id)) {
    const Scope *in = comp_scope_of(c, id);
    if (in && !comp_scope_may_run(c, (int)(in - c->scopes))) continue;
    if (comp_ntype(c, id) == TY_NIL || !cplan_init_call_void(c, id)) continue;
    if (!par) par = comp_parent_map(c);
    if (!node_value_used_in_body(c, par, id)) continue;
    unsupported_feature(c, id, "unsupported value of a call of initialize: initialize is compiled to return "
                               "nothing, so its last value is not there to answer (see docs/limitations.md)");
  }
}

/* `super(...)` in a Struct or Data initialize reaches the built-in one that
   sets the members, which has no method scope to forward into. Spell the
   forward out from the synthesized params, `super(__fwd_0, .., k: k)`, so it
   sets the members as the same explicit super would. */
void expand_struct_forwarding_super(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_SuperNode) continue;
    int args = nt_ref(nt, id, "arguments");
    int an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an == 0 || nt_kind(nt, av[an - 1]) != NK_ForwardingArgumentsNode) continue;
    int si = id < c->node_cap ? c->nscope[id] : -1;
    if (si <= 0 || si >= c->nscopes) continue;
    Scope *s = &c->scopes[si];
    if (s->is_cmethod || s->class_id < 0 || !s->name || !is_initialize_name(s->name) ||
        !scope_is_forwarding(c, s)) continue;
    ClassInfo *cls = &c->classes[s->class_id];
    if (!cls->is_struct && !cls->is_data) continue;
    if (cls->parent >= 0 && call_target(c, -1, cls->parent, "initialize", 0, NULL) >= 0) continue;
    int pn = nt_ref(nt, s->def_node, "parameters");
    int nreq = 0, nopt = 0;
    nt_arr(nt, pn, "requireds", &nreq);
    nt_arr(nt, pn, "optionals", &nopt);
    int first = nt->count;
    int *na = sp_xmalloc(sizeof(int) * (size_t)(an + s->nparams + 1));
    int *kels = sp_xmalloc(sizeof(int) * (size_t)(s->nparams + 1));
    if (!na || !kels) { free(na); free(kels); continue; }
    int nn = 0, nk = 0;
    for (int a = 0; a < an - 1; a++) na[nn++] = av[a];
    for (int p = nreq + nopt; p < s->nparams; p++) {
      const char *nm = s->pnames[p];
      if (!nm || p == s->rest_idx || p == s->kwrest_idx) continue;
      int lr = ast_lvar_read(nt, nm);
      nt_node_set_int(nt, lr, "depth", 0);
      if (strncmp(nm, "__fwd_", 6) == 0) { na[nn++] = lr; continue; }
      int sy = ast_sym(nt, nm);
      int as = nt_new_node(nt, "AssocNode");
      nt_node_set_ref(nt, as, "key", sy);
      nt_node_set_ref(nt, as, "value", lr);
      kels[nk++] = as;
    }
    if (nk > 0) {
      int kwh = nt_new_node(nt, "KeywordHashNode");
      nt_node_set_arr(nt, kwh, "elements", kels, nk);
      na[nn++] = kwh;
    }
    nt_node_set_arr(nt, args, "arguments", na, nn);
    free(na); free(kels);
    comp_stamp_new_scope(c, first, si);
  }
}


/* Where the scope walk is: the scope and class a node is walked in, the
   proc it is under (-1 outside one) and whether it is in an arm that never
   runs; the class whose body encloses it (cbody, which node_cbody keeps)
   and the one whose body it is directly in (direct, where `self` is the
   class: -1 inside a method or a block, mirroring codegen's
   g_class_body_id so a self/bare `class_eval` reopen is recognized
   identically by analyze and codegen); the class whose header lexically
   encloses it (hdr), the enclosing class of a record class a constant
   write there makes; and whether it is a
   define_method of a `class << X` body, which defines a class method. pos:
   where the load phase stands there (analyze_elab.c), as the load record's
   walk, which this walk is, enters it; e -1 in a walk after it. slot: the
   node's index in its statement list, plus one (0 for none), where a form
   of the walk splices. */
typedef struct {
  int scope, cls, proc, dead;
  int cbody, direct, hdr, dm_sclass;
  int bclass1;   /* at a class builder's call: the class its write made, plus one (0 for none) */
  int cblock;    /* the class body the node is in is a block, which opens no constant scope: a class builder's, or one rewritten to a header (block_made_body) */
  ElabPos pos;
  int slot;
} WalkCtx;

static void walk_scope_in(Compiler *c, int id, WalkCtx w);

/* Make call node rc `raise <cls>, msg`, its nodes at line ln of file fl
   (0: none given); 0 when a node could not be made */
static int exc_raise_node(NodeTable *nt, int rc, const char *cls, const char *msg, long long ln, long long fl) {
  int ra = nt_new_node(nt, "ArgumentsNode");
  int ne = nt_new_node(nt, "ConstantReadNode"), sn = nt_new_node(nt, "StringNode");
  if (ra < 0 || ne < 0 || sn < 0) return 0;
  nt_node_set_str(nt, ne, "name", cls);
  nt_node_set_str(nt, sn, "content", msg);
  nt_node_set_str(nt, sn, "unescaped", msg);
  int av[2] = { ne, sn };
  nt_node_set_arr(nt, ra, "arguments", av, 2);
  nt_node_set_str(nt, rc, "name", "raise");
  nt_node_set_ref(nt, rc, "arguments", ra);
  int all[4] = { rc, ra, ne, sn };
  for (int k = 0; k < 4; k++) {
    if (ln) nt_node_set_int(nt, all[k], "node_line", ln);
    if (fl) nt_node_set_int(nt, all[k], "node_file", fl);
  }
  return 1;
}
static int name_error_raise(NodeTable *nt, int rc, const char *msg, long long ln, long long fl) {
  return exc_raise_node(nt, rc, "NameError", msg, ln, fl);
}

/* A child the walk enters at w.pos: a statement of the load phase when
   that makes it one, which the record places as the walk reaches it */
static void walk_child(Compiler *c, int ch, WalkCtx w) {
  int e = elab_walk_enter(c, ch, &w.pos);
  walk_scope_in(c, ch, w);
  elab_walk_leave(c, e);
}

/* A walk of a node the walk reaches apart from its tree walk (a statement
   of a `class << X` body, an unrolled define_method's body), at pos, in
   `scope` and `cls`: it is under no proc and in no dead arm, and keeps the
   class bodies of `w`, where it is reached. */
static void walk_scope_from(Compiler *c, int id, const WalkCtx *w, ElabPos pos, int scope, int cls, int dm_sclass) {
  walk_child(c, id, (WalkCtx){ .scope = scope, .cls = cls, .proc = -1, .cbody = w->cbody,
                               .direct = w->direct, .hdr = w->hdr, .dm_sclass = dm_sclass, .pos = pos });
}

/* String form of an int/string/symbol literal node, for compile-time
   `define_method` name interpolation. Returns malloc'd, or NULL. */
static char *dm_lit_str(Compiler *c, int lit) {
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, lit);
  NodeKind k = nt_kind(nt, lit);
  if (!ty) return NULL;
  if (k == NK_IntegerNode) {
    char buf[32]; snprintf(buf, sizeof buf, "%lld", (long long)nt_int(nt, lit, "value", 0));
    return sp_xstrdup(buf);
  }
  if (k == NK_StringNode) {
    const char *s = nt_str(nt, lit, "content");
    if (!s) s = nt_str(nt, lit, "unescaped");
    return s ? sp_xstrdup(s) : NULL;
  }
  if (k == NK_SymbolNode) { const char *s = nt_str(nt, lit, "value"); return s ? sp_xstrdup(s) : NULL; }
  return NULL;
}

/* Evaluate a `define_method(<name-expr>)` name with the each-loop variable
   `bv` bound to literal `lit`. Handles string/symbol literals, a bare loop
   variable, and (interpolated) string/symbol nodes. Returns malloc'd name
   or NULL when not statically resolvable. */
char *dm_eval_name(Compiler *c, int node, const char *bv, int lit) {
  const NodeTable *nt = c->nt;
  const char *ty = nt_type(nt, node);
  NodeKind ty_k = nt_kind(nt, node);
  if (!ty) return NULL;
  if (ty_k == NK_StringNode) {
    const char *s = nt_str(nt, node, "content");
    if (!s) s = nt_str(nt, node, "unescaped");
    return s ? sp_xstrdup(s) : NULL;
  }
  if (ty_k == NK_SymbolNode) { const char *s = nt_str(nt, node, "value"); return s ? sp_xstrdup(s) : NULL; }
  if (ty_k == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, node, "name");
    if (nm && bv && sp_streq(nm, bv)) return dm_lit_str(c, lit);
    return NULL;
  }
  if (ty_k == NK_EmbeddedStatementsNode) {
    int body = nt_ref(nt, node, "statements");
    int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn != 1) return NULL;
    if (nt_kind(nt, bb[0]) == NK_IntegerNode) return dm_lit_str(c, bb[0]);   /* (`"#{n}#{0}"`, an unrolled loop's index) */
    return dm_eval_name(c, bb[0], bv, lit);
  }
  if (ty_k == NK_InterpolatedStringNode || ty_k == NK_InterpolatedSymbolNode) {
    int pn = 0; const int *parts = nt_arr(nt, node, "parts", &pn);
    char *out = sp_xstrdup("");
    for (int k = 0; k < pn; k++) {
      char *p = dm_eval_name(c, parts[k], bv, lit);
      if (!p) { free(out); return NULL; }
      size_t no = strlen(out) + strlen(p) + 1;
      char *merged = sp_xmalloc(no); snprintf(merged, no, "%s%s", out, p);
      free(out); free(p); out = merged;
    }
    return out;
  }
  return NULL;
}

/* TyKind of an int/frozen-string/symbol literal node (for the unrolled
   method's subst-var type and return type). Only frozen String literals
   (`fzl != 0`) are substituted, so every cloned read resolves to the single
   shared frozen String handle rather than allocating a new String per read. */
static TyKind dm_lit_type(Compiler *c, int lit) {
  const char *ty = nt_type(c->nt, lit);
  NodeKind k = nt_kind(c->nt, lit);
  if (!ty) return TY_UNKNOWN;
  if (k == NK_IntegerNode) return TY_INT;
  if (k == NK_StringNode)  return nt_int(c->nt, lit, "fzl", 0) ? TY_STRING : TY_UNKNOWN;
  if (k == NK_SymbolNode)  return TY_SYMBOL;
  return TY_UNKNOWN;
}

/* Does parameter subtree `node` declare a parameter or block-local named `nm`?
   Default-value expressions (e.g. `|x = n|`) are not declarations and do not shadow `nm`. */
static int dm_params_bind(const NodeTable *nt, int node, const char *nm) {
  if (node < 0 || !nm) return 0;
  switch (nt_kind(nt, node)) {
  case NK_RequiredParameterNode:
  case NK_OptionalParameterNode:
  case NK_RestParameterNode:
  case NK_RequiredKeywordParameterNode:
  case NK_OptionalKeywordParameterNode:
  case NK_KeywordRestParameterNode:
  case NK_BlockParameterNode:
  case NK_BlockLocalVariableNode:
  case NK_LocalVariableTargetNode: {
    const char *pn = nt_str(nt, node, "name");
    return pn && sp_streq(pn, nm);
  }
  case NK_BlockParametersNode:
  case NK_ParametersNode:
  case NK_MultiTargetNode:
  case NK_SplatNode: {
    int ch;
    for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
      if (dm_params_bind(nt, ch, nm)) return 1;
    return 0;
  }
  default:
    return 0;
  }
}

/* Does `node`'s subtree contain an unshadowed local write to `nm`? */
static int dm_writes_var(const NodeTable *nt, int node, const char *nm) {
  if (node < 0 || !nm) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return 0;
  if (k == NK_SingletonClassNode) return dm_writes_var(nt, nt_ref(nt, node, "expression"), nm);
  if (nt_is_block_kind(k) && dm_params_bind(nt, nt_ref(nt, node, "parameters"), nm)) return 0;
  if (nt_is_lvar_write_kind(k)) {
    const char *wn = nt_str(nt, node, "name");
    if (wn && sp_streq(wn, nm)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (dm_writes_var(nt, ch, nm)) return 1;
  return 0;
}

static int dm_is_defined_var(NodeTable *nt, int ch, const char *nm) {
  if (ch < 0 || nt_kind(nt, ch) != NK_DefinedNode) return 0;
  int v = nt_paren_single(nt, nt_ref(nt, ch, "value"));
  if (v < 0 || nt_kind(nt, v) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, v, "name");
  return rn && sp_streq(rn, nm);
}

static int dm_make_local_var_str(NodeTable *nt) {
  int s = nt_new_node(nt, "StringNode");
  nt_node_set_str(nt, s, "content", "local-variable");
  nt_node_set_int(nt, s, "fzl", 1);
  return s;
}

/* Replace every unshadowed LocalVariableReadNode of `nm` in `node`'s subtree
   with a fresh clone of literal `lit`, and fold direct `defined?(nm)` /
   `defined?((nm))` to the frozen String `"local-variable"` so nested lambdas
   or blocks do not retain an uncaptured read of the unrolled loop variable.
   Stops at inner defs/classes/modules and at blocks/lambdas whose parameters
   bind `nm`. */
static void dm_subst_var(NodeTable *nt, int node, const char *nm, int lit) {
  if (node < 0 || !nm || lit < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode) return;
  if (k == NK_SingletonClassNode) {
    int expr = nt_ref(nt, node, "expression");
    if (expr >= 0) {
      if (dm_is_defined_var(nt, expr, nm)) { nt_replace_child(nt, node, expr, dm_make_local_var_str(nt)); return; }
      if (nt_kind(nt, expr) == NK_LocalVariableReadNode) {
        const char *rn = nt_str(nt, expr, "name");
        if (rn && sp_streq(rn, nm)) { nt_replace_child(nt, node, expr, nt_clone_subtree(nt, lit)); return; }
      }
      dm_subst_var(nt, expr, nm, lit);
    }
    return;
  }
  if (nt_is_block_kind(k) && dm_params_bind(nt, nt_ref(nt, node, "parameters"), nm)) return;
  int nr = nt_num_refs(nt, node);
  for (int j = 0; j < nr; j++) {
    int ch = nt_ref_at(nt, node, j);
    if (ch < 0) continue;
    if (dm_is_defined_var(nt, ch, nm)) {
      nt_replace_child(nt, node, ch, dm_make_local_var_str(nt));
      continue;
    }
    if (nt_kind(nt, ch) == NK_LocalVariableReadNode) {
      const char *rn = nt_str(nt, ch, "name");
      if (rn && sp_streq(rn, nm)) {
        nt_replace_child(nt, node, ch, nt_clone_subtree(nt, lit));
        continue;
      }
    }
    dm_subst_var(nt, ch, nm, lit);
  }
  int na = nt_num_arrs(nt, node);
  for (int j = 0; j < na; j++) {
    int an = 0; const int *ids0 = nt_arr_at(nt, node, j, &an);
    if (an <= 0) continue;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)an);
    memcpy(ids, ids0, sizeof(int) * (size_t)an);
    int changed = 0;
    for (int m = 0; m < an; m++) {
      int ch = ids[m];
      if (ch < 0) continue;
      if (dm_is_defined_var(nt, ch, nm)) {
        ids[m] = dm_make_local_var_str(nt);
        changed = 1;
        continue;
      }
      if (nt_kind(nt, ch) == NK_LocalVariableReadNode) {
        const char *rn = nt_str(nt, ch, "name");
        if (rn && sp_streq(rn, nm)) {
          ids[m] = nt_clone_subtree(nt, lit);
          changed = 1;
          continue;
        }
      }
      dm_subst_var(nt, ch, nm, lit);
    }
    if (changed) {
      const char *key = nt_arr_key_at(nt, node, j);
      if (key) nt_node_set_arr(nt, node, key, ids, an);
    }
    free(ids);
  }
}

/* Detect `[lit, ...].each { |v| define_method("m_#{v}") { body } }` in a
   class body and synthesize one method scope per literal element, each with
   `v` substituted by a clone of that element's literal in its block AST. In a
   Struct.new block class_id is still -1; the load record's body gives the
   scopes their class (lr_unrolled_owners). The loop itself still
   runs in the walk's scope, binding `v` to each element there, so `v` is a
   local of that scope too: a class body's is the program's, but a method's
   (a class method that defines them when called) had no such local. Returns
   1 if handled. */
static int collect_dm_each_unroll(Compiler *c, int id, const WalkCtx *w) {
  const NodeTable *nt = c->nt;
  int class_id = w->cls, scope_idx = w->scope;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "each")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_ArrayNode) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return 0;
  /* block parameter name */
  int pn = nt_ref(nt, blk, "parameters");
  int inner = pn >= 0 ? nt_ref(nt, pn, "parameters") : -1;
  int pnode = inner >= 0 ? inner : pn;
  int rnp = 0; const int *reqs = pnode >= 0 ? nt_arr(nt, pnode, "requireds", &rnp) : NULL;
  if (rnp < 1) return 0;
  const char *bv = nt_str(nt, reqs[0], "name");
  if (!bv) return 0;
  /* block body must be a single define_method call (after the writes that
     keep a Proc value it runs, dmp_runtime_proc, which the loop runs) */
  int body = nt_ref(nt, blk, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  int b0 = 0;
  while (b0 < bn - 1 && nt_int(nt, bb[b0], "dmp_write", 0)) b0++;
  if (bn - b0 != 1) return 0;
  int dc = bb[b0];
  if (nt_kind(nt, dc) != NK_CallNode) return 0;
  const char *dcn = nt_str(nt, dc, "name");
  if (!dcn || !sp_streq(dcn, "define_method") || nt_ref(nt, dc, "receiver") >= 0) return 0;
  int dan; const int *dav = nt_call_args(nt, dc, &dan);
  if (dan < 1) return 0;
  int dblk = nt_ref(nt, dc, "block");
  if (dblk < 0) return 0;
  /* Keyword parameters are bound only by a DefNode's parameters (see
     desugar_define_method_keywords), which an unrolled scope does not
     have: a call's `k: 5` would bind the whole Hash to k. Leave those. */
  { int dpn0 = nt_ref(nt, dblk, "parameters");
    int dps0 = dpn0 >= 0 ? nt_ref(nt, dpn0, "parameters") : -1;
    int dkn0 = 0;
    if (dps0 >= 0) (void)nt_arr(nt, dps0, "keywords", &dkn0);
    if (dkn0 > 0) return 0; }
  /* If the define_method block writes the loop variable (unshadowed), it
     mutates a captured variable rather than reading a constant literal. */
  if (dm_writes_var(nt, dblk, bv)) return 0;
  /* A block in a def's body that closes over that def's locals is a scope of its own that reads them through the
     environment its definer stores (scope_env_link), one definer a method each: the unrolled copies have no
     definer of their own to store it, so such a loop is left to the refusal */
  if (scope_idx > 0 && c->scopes[scope_idx].def_node >= 0 && nt_kind(nt, c->scopes[scope_idx].def_node) == NK_DefNode) {
    ANameSet names = {0};
    int yields;
    an_block_env(nt, dblk, &names, &yields);
    int other = 0;
    for (int i = 0; i < names.n; i++) other |= !sp_streq(names.v[i], bv);
    free(names.v);
    if (other) return 0;
  }
  /* iterate the array literal's elements */
  int en = 0; const int *elems = nt_arr(nt, recv, "elements", &en);
  if (en == 0) return 1;  /* an empty loop defines nothing */
  /* define_method(v) names the method v itself: CRuby raises TypeError for
     anything but a Symbol or String, so leave such a loop to the refusal */
  if (nt_kind(nt, dav[0]) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, dav[0], "name"), bv))
    for (int k = 0; k < en; k++)
      if (nt_kind(nt, elems[k]) != NK_SymbolNode && nt_kind(nt, elems[k]) != NK_StringNode) return 0;
  /* every element must name a method before any scope is made */
  char **names = sp_xcalloc((size_t)en, sizeof *names);
  for (int k = 0; k < en; k++) {
    char *mname = dm_lit_type(c, elems[k]) != TY_UNKNOWN ? dm_eval_name(c, dav[0], bv, elems[k]) : NULL;
    if (!mname) {
      for (int j = 0; j < k; j++) free(names[j]);
      free(names);
      return 0;
    }
    names[k] = mname;
  }
  if (scope_idx >= 0 && scope_idx < c->nscopes) scope_local_intern(&c->scopes[scope_idx], bv);
  /* Snapshot element node ids and variable name before mutating NodeTable.
     Clone dblk for k > 0 BEFORE substituting into kblks[0] == dblk so every
     method starts from the untouched template and no orphaned AST remains. */
  int *el = sp_xmalloc(sizeof(int) * (size_t)en);
  memcpy(el, elems, sizeof(int) * (size_t)en);
  char *bv_copy = sp_xstrdup(bv);
  int *kblks = sp_xmalloc(sizeof(int) * (size_t)en);
  kblks[0] = dblk;
  for (int k = 1; k < en; k++) kblks[k] = nt_clone_subtree((NodeTable *)nt, dblk);
  for (int k = 0; k < en; k++) dm_subst_var((NodeTable *)nt, kblks[k], bv_copy, el[k]);
  comp_grow_node_arrays(c);
  free(el);
  free(bv_copy);
  for (int k = 0; k < en; k++) {
    /* each method gets its own copy of the block: the methods' bodies are
       typed apart (`|v| options[n] = v` stores an Integer in one and false
       in the next) */
    int kblk = kblks[k];
    int kbody = nt_ref(nt, kblk, "body");
    Scope *ms = comp_scope_new(c, names[k], dc);
    free(names[k]);
    { ms->body = kbody; comp_touch_scope(ms->idx); }
    { ms->class_id = class_id; comp_touch_scope_shape(c, ms->idx); }
    /* the define_method block's parameters are the method's, as for a
       literal name (`|*args|`, `|w, fill = "-"|`): left out, the body read
       parameters the method did not have */
    int dpn = nt_ref(nt, kblk, "parameters");
    if (dpn >= 0 && nt_kind(nt, dpn) == NK_BlockParametersNode) {
      collect_def_params(c, dpn, ms);
      int dps = nt_ref(nt, dpn, "parameters"), drn = 0;
      if (dps >= 0) (void)nt_arr(nt, dps, "requireds", &drn);
      ms->nrequired = drn;
    }
    int ms_idx = c->nscopes - 1;
    if (kbody >= 0) walk_scope_from(c, kbody, w, (ElabPos){ .e = -1 }, ms_idx, class_id, 0);
    /* the body is a method's: its `next` is a `return` */
    method_body_next_to_return((NodeTable *)nt, kbody);
  }
  free(kblks);
  free(names);
  return 1;
}

/* The class name a TyKind denotes (for `<x>.class` alias resolution). */
const char *builtin_class_of_type(TyKind t) {
  switch (t) {
  case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_ENUMERATOR:
  case TY_RATIONAL: case TY_COMPLEX: case TY_PROC: case TY_QUEUE: case TY_MUTEX: case TY_EXCEPTION: return NULL;
  default: return ty_is_obj_array(t) ? NULL : core_class_name(core_of_type(t));
  }
}

/* The class name of a type whose calls fall back to a program's own Object
   method (cplan_root_reopen): builtin_class_of_type's names plus the
   kinds nothing else asks a name of. builtin_class_of_type stays as it was,
   since the dynamic-send desugar and the other readers resolve through it.
   This helper returns that class's core id, or -1 when there is none. */
int object_fallback_class_of_type(TyKind t) {
  if (t == TY_RATIONAL || t == TY_COMPLEX || t == TY_PROC || t == TY_QUEUE || t == TY_EXCEPTION ||
      t == TY_FLOAT_RANGE || t == TY_STR_RANGE) return core_of_type(t);
  return builtin_class_of_type(t) ? core_of_type(t) : -1;
}

/* The class constant local read `v` holds when every write of that local
   in the program that can hold a class assigns that one constant
   (`q = Module.new do ... end`, by now a read of the module the call
   defines); NULL otherwise. A write of a literal that is no class (`q = 7
   if flag`, a program's dead branch) names no other class: where it ran,
   the constant written from q would hold no module, and its include would
   be CRuby's TypeError, not another module's methods. */
static int local_write_no_class(const NodeTable *nt, int wv) {
  if (wv < 0) return 0;
  switch (nt_kind(nt, wv)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode: case NK_NilNode:
  case NK_TrueNode: case NK_FalseNode: case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
  case NK_InterpolatedStringNode: case NK_RegularExpressionNode:
    return 1;
  default: return 0;
  }
}
static const char *local_holds_class_ci(Compiler *c, int v, int *out_ci) {
  const NodeTable *nt = c->nt;
  const char *ln = nt_str(nt, v, "name"), *held = NULL;
  int held_ci = -1;
  if (!ln) return NULL;
  static const NodeKind WK[] = { NK_LocalVariableWriteNode, NK_LocalVariableTargetNode,
    NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode, NK_LocalVariableOperatorWriteNode };
  for (int k = 0; k < 5; k++)
    NT_FOREACH_KIND(nt, WK[k], w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, ln)) continue;
      int wv = WK[k] == NK_LocalVariableWriteNode ? nt_ref(nt, w, "value") : -1;
      if (WK[k] == NK_LocalVariableWriteNode && local_write_no_class(nt, wv)) continue;
      const char *vn = wv >= 0 && nt_kind(nt, wv) == NK_ConstantReadNode ? nt_str(nt, wv, "name") : NULL;
      int wci = vn ? const_node_class_index(c, wv) : -1;
      if (!vn || wci < 0 || (held && held_ci != wci)) return NULL;
      held = vn; held_ci = wci;
    }
  if (out_ci) *out_ci = held_ci;
  return held;
}

/* The expression a value answers where it is a call that answers one of its own operands or a constant: an element
   of an Array literal at a literal index (`[Class.new { }][0]`), or a receiverless call of the program's one def of
   the name, with no default, rest, keyword or block parameter, whose body is one expression answering a constant
   (`def mk = Class.new { }`, a constant once the anonymous class is named) or one of its parameters (`def id(v) = v`),
   the call's argument there; -1 otherwise */
/* (a header's question, which the class a builder's call makes at each evaluation answers: the header reopens the
   site class, and a read of the constant still holds the class the run made) */
static int g_alias_header;
static int alias_value_through(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0) return -1;
  const char *nm = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver"), ac = 0;
  const int *av = nt_call_args(nt, v, &ac);
  if (!nm) return -1;
  if (r >= 0 && nt_kind(nt, r) == NK_ArrayNode && sp_streq(nm, "[]") && ac == 1 && nt_kind(nt, av[0]) == NK_IntegerNode) {
    int en = 0; const int *ev = nt_arr(nt, r, "elements", &en);
    long long i = nt_int(nt, av[0], "value", -1);
    for (int k = 0; k < en; k++) if (nt_kind(nt, ev[k]) == NK_SplatNode) return -1;
    return i >= 0 && i < en ? ev[i] : -1;
  }
  if (r >= 0) return -1;
  for (int k = 0; k < ac; k++)
    if (nt_kind(nt, av[k]) == NK_SplatNode || nt_kind(nt, av[k]) == NK_KeywordHashNode || nt_kind(nt, av[k]) == NK_BlockArgumentNode)
      return -1;
  int d = -1;
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *dn = nt_str(nt, id, "name");
    if (!dn || !sp_streq(dn, nm)) continue;
    if (d >= 0) return -1;
    d = id;
  }
  if (d < 0 || nt_ref(nt, d, "receiver") >= 0) return -1;
  int ps = nt_ref(nt, d, "parameters"), nreq = 0;
  const int *req = NULL;
  if (ps >= 0) {
    static const char *const other[] = { "optionals", "posts", "keywords" };
    for (int k = 0; k < 3; k++) { int n = 0; nt_arr(nt, ps, other[k], &n); if (n) return -1; }
    if (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0) return -1;
    req = nt_arr(nt, ps, "requireds", &nreq);
  }
  if (nreq != ac) return -1;
  int body = nt_ref(nt, d, "body"), bn = 0;
  const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1) return -1;
  NodeKind bk = nt_kind(nt, bs[0]);
  if (nt_is_const_ref_kind(bk)) return bs[0];
  /* (a builder each call of the def evaluates, whose class is the site's: the one class, where this call is the
     program's only mention of the name) */
  if (bk == NK_CallNode && elab_builder_kind(c, bs[0]) == EB_RT_SITE) {
    NT_FOREACH_KIND(nt, NK_CallNode, id)
      if (id != v && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), nm)) return -1;
    NT_FOREACH_KIND(nt, NK_SymbolNode, id)
      if (nt_str(nt, id, "value") && sp_streq(nt_str(nt, id, "value"), nm)) return -1;
    return bs[0];
  }
  if (bk != NK_LocalVariableReadNode || nt_int(nt, bs[0], "depth", 0) != 0) return -1;
  const char *ln = nt_str(nt, bs[0], "name");
  for (int k = 0; ln && k < nreq; k++)
    if (nt_kind(nt, req[k]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, req[k], "name"), ln)) return av[k];
  return -1;
}

/* The class name a constant write's value v holds, when it is a class
   (`CONST = SomeClass`, `CONST = <expr>.class`, `CONST = q` where the
   local q only ever holds one class): a constant reference's class, as
   the load record resolves it at the write's point (elab_class_ref_at,
   which follows an alias chain), or where the record does not know, the
   class or builtin class of its path; NULL for any other value. */
static const char *resolve_alias_value_ci(Compiler *c, int v, int *out_ci) {
  const NodeTable *nt = c->nt;
  if (out_ci) *out_ci = -1;
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  if (nt_is_const_ref_kind(vk)) {
    int ci = elab_class_ref_at(c, v, NULL);
    if (ci < 0) ci = elab_class_ref_one(c, v);
    if (ci >= 0) { if (out_ci) *out_ci = ci; return c->classes[ci].name; }
    char path[512] = "";
    if (vk == NK_ConstantPathNode) {
      const char *en = const_node_errno_name(c, v);
      if (en) return en;
      const_path_written(nt, v, path, sizeof path);
    }
    if (path[0]) {
      ci = comp_class_at_ruby_path(c, path);
      if (ci >= 0) { if (out_ci) *out_ci = ci; return c->classes[ci].name; }
    }
    const char *vn = nt_str(nt, v, "name");
    if (vn && (vk == NK_ConstantReadNode || (vk == NK_ConstantPathNode && nt_ref(nt, v, "parent") < 0))) {
      int lex_ambig = 0;
      if (vk == NK_ConstantReadNode) {
        Scope *vsc = comp_scope_of(c, v);
        for (int ec = vsc ? vsc->class_id : -1, d = 0;
             ec >= 0 && ec != c->toplevel_class && ec != comp_core_class(c, CORE_OBJECT) && d < 16;
             ec = c->classes[ec].enclosing_class, d++) {
          const char *ern = class_ruby_name(c, ec);
          if (!ern) continue;
          char qn[512];
          snprintf(qn, sizeof qn, "%s::%s", ern, vn);
          if (comp_class_at_ruby_path(c, qn) >= 0) { lex_ambig = 1; break; }
        }
      }
      if (!lex_ambig) {
        ci = comp_class_at_ruby_path(c, vn);
        if (ci >= 0) { if (out_ci) *out_ci = ci; return c->classes[ci].name; }
        if (is_builtin_class_name(vn)) {
          if (out_ci) *out_ci = comp_builtin_class_named(c, vn);
          return vn;
        }
      }
    }
    int ec = comp_node_explicit_class(c, v);
    if (ec >= 0) { if (out_ci) *out_ci = ec; return c->classes[ec].name; }
    const char *kn = key_name(c, v);
    if (kn && comp_class_c_name_exists(c, kn)) {
      if (out_ci) *out_ci = comp_class_at_ruby_path(c, kn);
      return kn;
    }
    return NULL;
  }
  if (vk == NK_LocalVariableReadNode) return local_holds_class_ci(c, v, out_ci);
  int through = alias_value_through(c, v);
  if (through >= 0 && nt_kind(nt, through) == NK_CallNode) {
    if (!g_alias_header) return NULL;
    int site = elab_builder_site(c, through), ci = site >= 0 ? comp_class_of_def(c, site) : -1;
    if (ci < 0) return NULL;
    if (out_ci) *out_ci = ci;
    return c->classes[ci].name;
  }
  if (through >= 0) return resolve_alias_value_ci(c, through, out_ci);
  const char *nm = vk == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  int r = nm && is_class_query(nm) ? nt_ref(nt, v, "receiver") : -1;
  const char *bn = r >= 0 ? builtin_class_of_type(infer_type(c, r)) : NULL;
  if (bn && out_ci) *out_ci = comp_builtin_class_named(c, bn);
  return bn;
}
static const char *resolve_alias_value(Compiler *c, int v) {
  return resolve_alias_value_ci(c, v, NULL);
}

/* If `cname` is a constant assigned a class value (resolve_alias_value),
   return the underlying class name so `class CONST` reopens that class.
   Returns NULL if `cname` is a plain new class name. */
/* The first constant write of each key, in node order (cw_first): the two
   readers below asked every write of the program at each question, a
   rescan per constant read that made a program of many constants quadratic
   (scale-test's splices, a constant per block: #11387). A write's key is
   its ConstId's (elab_const_keys) or its name (const_key_at), so the index
   stands while the table's count and version and the keys' generation do,
   which count every node added, every string rewritten, and every keying. */
static struct { const NodeTable *nt; int cnt; unsigned ver; int gen; int cap; const char **key; int *id; } g_cwk;
static unsigned cwk_slot(const char *k, int cap) { return sp_strhash(k) & (unsigned)(cap - 1); }
static int cw_first(Compiler *c, const char *cname) {
  const NodeTable *nt = c->nt;
  if (!cname) return -1;
  if (g_cwk.nt != nt || g_cwk.cnt != nt->count || g_cwk.ver != nt->version || g_cwk.gen != elab_const_keys_gen(c)) {
    int nw = 0;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) { (void)id; nw++; }
    int cap = 16;
    while (cap < 2 * nw + 2) cap *= 2;
    free(g_cwk.key); free(g_cwk.id);
    g_cwk.key = sp_xcalloc((size_t)cap, sizeof *g_cwk.key);
    g_cwk.id = sp_xmalloc(sizeof *g_cwk.id * (size_t)cap);
    g_cwk.cap = cap;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
      const char *k = const_key_at(c, id);
      if (!k) continue;
      unsigned h = cwk_slot(k, cap);
      while (g_cwk.key[h] && !sp_streq(g_cwk.key[h], k)) h = (h + 1) & (unsigned)(cap - 1);
      if (!g_cwk.key[h]) { g_cwk.key[h] = k; g_cwk.id[h] = id; }
      else g_cwk.id[h] = -2;   /* reassigned: not a single-write class alias */
    }
    g_cwk.nt = nt; g_cwk.cnt = nt->count; g_cwk.ver = nt->version; g_cwk.gen = elab_const_keys_gen(c);
  }
  for (unsigned h = cwk_slot(cname, g_cwk.cap); g_cwk.key[h]; h = (h + 1) & (unsigned)(g_cwk.cap - 1))
    if (sp_streq(g_cwk.key[h], cname)) return g_cwk.id[h] >= 0 ? g_cwk.id[h] : -1;
  return -1;
}
const char *resolve_class_alias(Compiler *c, const char *cname) {
  int id = cw_first(c, cname);
  return id >= 0 ? resolve_alias_value(c, nt_ref(c->nt, id, "value")) : NULL;
}
int resolve_class_alias_id(Compiler *c, const char *cname) {
  int id = cw_first(c, cname), ci = -1;
  if (id >= 0) resolve_alias_value_ci(c, nt_ref(c->nt, id, "value"), &ci);
  return ci;
}

/* The constant `cname` is assigned from, when its write's value is a
   constant (`Outer = Inner`), whatever that one holds: one link of an
   alias chain, which resolve_class_alias, answering only a class it
   knows, does not follow. NULL otherwise. */
const char *const_alias_source(Compiler *c, const char *cname) {
  const NodeTable *nt = c->nt;
  int id = cw_first(c, cname);
  if (id < 0) return NULL;
  int v = nt_ref(nt, id, "value");
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  return nt_is_const_ref_kind(vk) ? const_key_at(c, v) : NULL;
}

/* resolve_class_alias through a chain of aliases (`B = A`, `A = Shout`):
   each link is followed (const_alias_source) until one names a class it
   knows, at most once per constant, so a cycle ends. */
const char *resolve_class_alias_chain(Compiler *c, const char *cname) {
  for (int d = 0; cname && d <= c->nconsts; d++) {
    const char *real = resolve_class_alias(c, cname);
    if (real) return real;
    cname = const_alias_source(c, cname);
  }
  return NULL;
}

/* compiler_state_* class macros: declare a bag of typed instance variables
   and auto-synthesize init/dump/set methods.
   The CRuby shim that would define these via define_method is dead code under
   RUBY_ENGINE != "ruby"; spinel recognizes the macros natively here. */
static const char *cs_macro_kind(const char *nm) {
  if (!nm) return NULL;
  if (sp_streq(nm, "compiler_state_int")) return "int";
  if (sp_streq(nm, "compiler_state_str")) return "str";
  if (sp_streq(nm, "compiler_state_sa"))  return "sa";
  if (sp_streq(nm, "compiler_state_ia"))  return "ia";
  return NULL;
}
static TyKind cs_field_type(const char *kind) {
  if (sp_streq(kind, "str")) return TY_STRING;
  if (sp_streq(kind, "sa"))  return TY_STR_ARRAY;
  if (sp_streq(kind, "ia"))  return TY_INT_ARRAY;
  return TY_INT;
}
static void cs_synth_method(Compiler *c, int class_id, int def_node, const char *name,
                            int cs_synth, TyKind ret, const char **pnames,
                            const TyKind *ptypes, int nparams) {
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].class_id == class_id && c->scopes[s].name &&
        sp_streq(c->scopes[s].name, name)) return;  /* already present */
  Scope *s = comp_scope_new(c, name, def_node);
  { s->class_id = class_id; comp_touch_scope_shape(c, s->idx); }
  s->cs_synth = cs_synth;
  scope_set_ret(s, ret);
  { s->body = -1; comp_touch_scope(s->idx); }
  for (int i = 0; i < nparams; i++) {
    scope_add_param(s, pnames[i], NULL, -1);
    LocalVar *lv = scope_local(s, pnames[i]);
    if (lv) lv_set_type(lv, ptypes[i]);
  }
}
static int collect_compiler_state(Compiler *c, int id, int class_id) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  const char *kind = cs_macro_kind(name);
  if (!kind || nt_ref(nt, id, "receiver") >= 0 || nt_ref(nt, id, "block") >= 0) return 0;
  LoadPoint p = elab_point_of(c, id);
  if (p.region < 0 || elab_stmt_list(c, id, NULL) < 0 || elab_self_at(c, id) != class_id ||
      elab_method_at(c, class_id, name, 1, p, NULL) != ELAB_NO ||
      elab_name_body_held(c, name, class_id)) return 0;
  int an; const int *argv = nt_call_args(nt, id, &an);
  if (!an) return 0;
  for (int a = 0; a < an; a++)
    if (nt_kind(nt, argv[a]) != NK_SymbolNode) return 0;
  ClassInfo *ci = &c->classes[class_id];
  /* The dump needs the full set of fields and methods (synth_state_dumps). */
  { const char *p2i[] = {"name", "val"}; TyKind t2i[] = {TY_STRING, TY_INT};
    const char *p2s[] = {"name", "val"}; TyKind t2s[] = {TY_STRING, TY_STRING};
    const char *p2sa[] = {"name", "val"}; TyKind t2sa[] = {TY_STRING, TY_STR_ARRAY};
    const char *p2ia[] = {"name", "val"}; TyKind t2ia[] = {TY_STRING, TY_INT_ARRAY};
    cs_synth_method(c, class_id, id, "init_compiler_state", CS_INIT, TY_INT, NULL, NULL, 0);
    cs_synth_method(c, class_id, id, "compiler_state_set_int", CS_SET_INT, TY_INT, p2i, t2i, 2);
    cs_synth_method(c, class_id, id, "compiler_state_set_str", CS_SET_STR, TY_INT, p2s, t2s, 2);
    cs_synth_method(c, class_id, id, "compiler_state_set_sa", CS_SET_SA, TY_INT, p2sa, t2sa, 2);
    cs_synth_method(c, class_id, id, "compiler_state_set_ia", CS_SET_IA, TY_INT, p2ia, t2ia, 2);
  }
  for (int a = 0; a < an; a++) {
    const char *fname = nt_str(nt, argv[a], "value");
    if (!fname) continue;
    char ivn[256]; snprintf(ivn, sizeof ivn, "@%s", fname);
    int iv = comp_ivar_intern(ci, ivn, IVS_INST);
    ivar_set_type(ci, iv, cs_field_type(kind));
    if (ci->ncs >= ci->ccs) {
      ci->ccs = ci->ccs ? ci->ccs * 2 : 16;
      ci->cs_names = sp_xrealloc(ci->cs_names, sizeof(char *) * (size_t)ci->ccs);
      ci->cs_kinds = sp_xrealloc(ci->cs_kinds, sizeof(char *) * (size_t)ci->ccs);
    }
    ci->cs_names[ci->ncs] = sp_xstrdup(fname);
    ci->cs_kinds[ci->ncs] = sp_xstrdup(kind);
    ci->ncs++;
  }
  /* The declaration was consumed here. It has no run-time send. */
  nt_subtree_blank((NodeTable *)nt, id);
  return 1;
}

/* The define_method call of `[...].each { |v| define_method(...) { } }`, else -1. */
int dm_each_inner(const NodeTable *nt, int call) {
  const char *nm = nt_str(nt, call, "name");
  int blk = nt_ref(nt, call, "block");
  if (!nm || !sp_streq(nm, "each") || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  int body = nt_ref(nt, blk, "body");
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1 || nt_kind(nt, bb[0]) != NK_CallNode) return -1;
  const char *dn = nt_str(nt, bb[0], "name");
  return dn && sp_streq(dn, "define_method") ? bb[0] : -1;
}

/* The literal name a receiverless `define_method(:m, ...)` call defines, else NULL. */
static const char *dm_defined_name(const NodeTable *nt, int call) {
  const char *nm = nt_str(nt, call, "name");
  if (!nm || !sp_streq(nm, "define_method") || nt_ref(nt, call, "receiver") >= 0) return NULL;
  int an; const int *argv = nt_call_args(nt, call, &an);
  if (an < 1) return NULL;
  NodeKind ak = nt_kind(nt, argv[0]);
  if (ak == NK_SymbolNode) return nt_str(nt, argv[0], "value");
  if (ak == NK_StringNode) return nt_str(nt, argv[0], "content");
  return NULL;
}

/* If `id` is a receiverless `define_method(:lit) { }` that walk_scope will
   register as a method scope, return that literal method name; else NULL.
   walk_scope only registers when the name is a literal symbol/string AND a block
   is present, so this mirrors that exact gate. Keeping class_eval_reopen_class's
   purity test in lockstep with it prevents a `define_method` that the registrar
   silently skips (blockless, or a dynamic name) from making the block look like a
   pure reopen -- which would no-op the whole call and drop it without a diagnostic. */
static const char *dm_registerable_name(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode || nt_ref(nt, id, "block") < 0) return NULL;
  return dm_defined_name(nt, id);
}

/* A visibility word as a statement of a class_eval block, which it is in a
   class body: bare (`private`, the methods after it), around a def
   (`private def m`) or naming methods by literal (`private :m`). It
   declares, as the defs do. */
static int ce_visibility_stmt(Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 0;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || visibility_of_name(nm) <= BVIS_MODULE_FUNCTION) return 0;
  int an = 0; const int *av = nt_call_args(nt, st, &an);
  for (int i = 0; i < an; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    if (ak == NK_DefNode ? an != 1 || nt_ref(nt, av[i], "receiver") >= 0
                         : ak != NK_SymbolNode && ak != NK_StringNode)
      return 0;
  }
  return 1;
}

/* `Klass.class_eval { ... }` / `Klass.module_eval { ... }` (and the bare/`self.`
   forms inside a class body) where the target is a known class and the block body
   is purely method definitions (`def` or a registerable `define_method`). Returns
   the target's class index, else -1.

   The receiver may be a constant (`Klass` / `M::Klass`), resolved by short name;
   or `self`/absent, or another receiver that names the body's own class
   (class_eval_on_body_self: a local of the body holding it), which reopens
   `enclosing_class` -- the class whose body we are directly in (analyze
   passes its walk's direct class, codegen g_class_body_id, both -1 inside method bodies). Restricting to definition-only blocks keeps a
   class_eval that runs other code falling through to the normal (unsupported) path
   instead of being silently dropped. Used by both analyze (to register the methods
   on the target) and codegen (to emit the call as a no-op). */
int class_eval_reopen_class(Compiler *c, int id, int enclosing_class) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, id);
  if (ty_k != NK_CallNode) return -1;
  const char *nm = nt_str(nt, id, "name");
  /* (`K.instance_eval { defs }` too, #10785: its defs are K's class methods,
     which the walk records on K's singleton and the scope pass places there
     after the walk, elab_def_definee; the statement runs nothing either) */
  if (!nm || !(is_class_eval_family(nm) || (is_instance_eval_family(nm) && nt_ref(nt, id, "arguments") < 0))) return -1;
  /* a literal block: a `&blk` argument has no body to register, and is a
     call that runs it */
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  int recv = nt_ref(nt, id, "receiver");
  NodeKind recv_k = nt_kind(nt, recv);
  int ci;
  if (recv < 0 || recv_k == NK_SelfNode ||
      (!nt_is_const_ref_kind(recv_k) && class_eval_on_body_self(c, id))) {
    /* bare / `self.` receiver reopens the enclosing class -- but only at
       class-body level, where `self` is the class object. */
    if (enclosing_class < 0) return -1;
    ci = enclosing_class;
  }
  else if ((nt_is_const_ref_kind(recv_k))) {
    const char *recv_name = key_name(c, recv);
    if (!recv_name) return -1;
    ci = const_node_class_index(c, recv);
    if (ci < 0) return -1;
  }
  else {
    return -1;
  }
  int body = nt_ref(nt, blk, "body");
  int n = 0; const int *stmts = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    NodeKind sk = nt_kind(nt, stmts[k]);
    if (sk == NK_DefNode) continue;
    if (dm_registerable_name(nt, stmts[k])) continue;
    if (ce_visibility_stmt(c, stmts[k])) continue;
    /* (the store of a define_method's Proc value, which the call makes
       where it stands, dmp_runtime_proc) */
    if (nt_int(nt, stmts[k], "dmp_write", 0)) continue;
    /* (a block on the body's own class, in that body, runs its other
       statements as the body's own: codegen emits them where the call
       stands, #10785) */
    if (ci == enclosing_class && class_eval_block(nt, id) == blk && nt_ref(nt, blk, "parameters") < 0) continue;
    return -1;  /* a non-definition statement: not a pure reopen */
  }
  return ci;
}

int is_class_const(const NodeTable *nt, int id) {
  return id >= 0 && nt_kind(nt, id) == NK_ConstantReadNode &&
         nt_name_is(nt, id, SYM_CLASS_CLS);
}

/* A `class Module` reopening (the builtin's, not a module of the program's own named so), or -1 */
int module_reopen_class(Compiler *c) {
  int k = comp_core_class(c, CORE_MODULE);
  return k >= 0 && sp_streq(c->classes[k].name, "Module") && c->classes[k].enclosing_class < 0 ? k : -1;
}
/* ...the class-side copy reopening k (the Class one or the Module one) holds of
   an instance method of Class, or of Module, which register_extends makes on it
   as on every class and module: name's, or -1. Not a `def self.x` of the
   reopening's, which Class or Module itself answers and no other class or
   module does. own: an instance method of k's alone (the Class reopening's own,
   not its copy of Module's) */
int reopen_copy_cmethod(Compiler *c, int call, int k, const char *name, int own) {
  int mi = k >= 0 && name ? call_target(c, call, k, name, CT_OWN | CT_CMETHOD, NULL) : -1;
  if (mi < 0) return -1;
  int r[2] = { comp_core_class(c, CORE_CLASS_REOPEN), module_reopen_class(c) };
  for (int i = 0; i < 2; i++) {
    if (r[i] < 0 || (own && r[i] != k)) continue;
    int src = call_target(c, -1, r[i], name, 0, NULL);
    if (src >= 0 && c->scopes[src].def_node == c->scopes[mi].def_node) return mi;
  }
  /* (a module prepended or included into the reopening, which its copies
     stand for too; not one the reopening extends, which is Class's or
     Module's own singleton method, as a `def self.x` is) */
  const Scope *s = &c->scopes[mi];
  int om = s->origin_module_ci - 1;
  if (own || !s->is_extend_copy || om < 0 || om == k) return -1;
  const ClassInfo *kc = &c->classes[k];
  for (int e = 0; e < kc->nextended_mods; e++) if (kc->extended_mods[e] == om) return -1;
  return mi;
}
/* ...a method the program adds to Class, or to Module, on a builtin class
   constant (a builtin module's, Module's alone): the reopening's own copy,
   which register_extends makes on it, as on each class and module of the
   program's */
int class_reopen_cmethod(Compiler *c, int call, int recv, const char *name) {
  int cm = comp_core_class(c, CORE_CLASS_REOPEN), mm = module_reopen_class(c);
  if ((cm < 0 && mm < 0) || !name) return -1;
  int is_mod = 0;
  if (recv >= 0) {
    NodeKind rk = nt_kind(c->nt, recv);
    const char *cn = nt_is_const_ref_kind(rk) ? nt_str(c->nt, recv, "name") : NULL;
    /* (a path naming a builtin whole, `Errno::ENOENT` or `File::Stat`: its leaf is no builtin's name) */
    const char *qn = cn ? const_reopen_builtin_name(c, recv) : NULL;
    if (qn) cn = qn;
    int ci = cn ? const_node_class_index(c, recv) : -1;
    if (!cn || !(qn || builtin_class_known(cn)) || (ci >= 0 && call_target(c, call, ci, name, CT_CMETHOD, NULL) >= 0)) return -1;
    is_mod = is_builtin_module_name(cn);
    /* (`Class.x`: the Class reopening's own singleton method too, a `def self.x` or a module it extends) */
    if (cm >= 0 && sp_streq(cn, "Class")) {
      int own = call_target(c, call, cm, name, CT_OWN | CT_CMETHOD, NULL);
      if (own >= 0) return own;
    }
  }
  int r = cm >= 0 && !is_mod ? reopen_copy_cmethod(c, call, cm, name, 0) : -1;
  return r >= 0 || mm < 0 ? r : reopen_copy_cmethod(c, call, mm, name, 0);
}
/* `Module.x` where the Class reopening and the Module reopening both give
   x: Module is a Class, so Class's answers ahead of Module's, whose copy on
   the Module reopening stands for a builtin module's (register_extends).
   The Class reopening's own copy, or -1 where the receiver is not Module,
   Module's own singleton method answers, or Class's has none */
int module_const_class_cmethod(Compiler *c, int call, int ci, const char *name) {
  int mm = module_reopen_class(c), cm = comp_core_class(c, CORE_CLASS_REOPEN);
  if (ci < 0 || ci != mm || cm < 0 || !name) return -1;
  int own = call_target(c, call, mm, name, CT_OWN | CT_CMETHOD, NULL);
  int src = call_target(c, -1, mm, name, CT_OWN, NULL);
  /* (a copy of Module's instance method, not a `def self.x` of the reopening's) */
  if (own >= 0 && (src < 0 || c->scopes[own].def_node != c->scopes[src].def_node)) return -1;
  return call_target(c, call, cm, name, CT_OWN | CT_CMETHOD, NULL);
}
/* Is scope si the Class reopening's or the Module reopening's own copy of
   one of its methods (the one a builtin class or module constant runs,
   class_reopen_cmethod)? */
int class_reopen_own_cmethod(Compiler *c, int si) {
  if (si < 0 || si >= c->nscopes || !c->scopes[si].is_cmethod || !c->scopes[si].name) return 0;
  int k = c->scopes[si].class_id;
  if (k < 0 || (k != comp_core_class(c, CORE_CLASS_REOPEN) && k != module_reopen_class(c))) return 0;
  return call_target(c, -1, k, c->scopes[si].name, CT_OWN | CT_CMETHOD, NULL) == si;
}

static int is_class_eval_name(const char *nm) {
  return nm && is_class_eval_family(nm);
}

/* Statement s of the top level, or of an if/unless/else there (`unless
   $loaded; class Class; ...; end; end`, as a flattened program guards a
   file it may load twice): a `class Class` or a `Class.class_eval { }`
   becomes the reopening. Left a class named Class, its methods were taken
   for a user class's, with a struct self, which a Class value is not. */
static void class_reopen_stmt(Compiler *c, int s, int depth);
static void class_reopen_stmts(Compiler *c, int body, int depth) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) class_reopen_stmt(c, st[i], depth);
}
static void class_reopen_stmt(Compiler *c, int s, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (s < 0 || depth > 64) return;
  NodeKind sk = nt_kind(nt, s);
  if (sk == NK_IfNode || sk == NK_UnlessNode || sk == NK_ElseNode) {
    class_reopen_stmts(c, nt_ref(nt, s, "statements"), depth + 1);
    if (sk == NK_IfNode) class_reopen_stmt(c, nt_ref(nt, s, "subsequent"), depth + 1);
    if (sk == NK_UnlessNode) class_reopen_stmt(c, nt_ref(nt, s, "else_clause"), depth + 1);
    return;
  }
  /* (and the body of a `begin ... end` there, which runs as the top
     level's own statements do) */
  if (sk == NK_BeginNode) {
    class_reopen_stmts(c, nt_ref(nt, s, "statements"), depth + 1);
    return;
  }
  if (sk == NK_ClassNode) {
    int cp = nt_ref(nt, s, "constant_path");
    if (!is_class_const(nt, cp)) return;
    if (nt_ref(nt, s, "superclass") >= 0)
      unsupported_feature(c, s, "`class Class < ...` is not supported: reopen Class without a superclass");
    nt_node_set_type(nt, s, "ModuleNode");
    nt_node_set_str(nt, cp, "qc_orig_name", key_name(c, cp));   /* the name the program wrote */
    nt_node_set_str(nt, cp, "name", CLASS_REOPEN_NAME);
    return;
  }
  if (sk != NK_CallNode || !is_class_eval_name(nt_str(nt, s, "name"))) return;
  int recv = nt_ref(nt, s, "receiver"), blk = nt_ref(nt, s, "block");
  if (!is_class_const(nt, recv)) return;
  /* top-level already: what is not supported is the shape, so say that
     rather than the placement message below (from the #5078 review) */
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode ||
      nt_ref(nt, blk, "parameters") >= 0 || nt_ref(nt, s, "arguments") >= 0) {
    char msg[256];
    snprintf(msg, sizeof msg, "Class.%s adds methods to Class only with a literal block and "
                              "no block parameters or arguments", nt_str(nt, s, "name"));
    unsupported_feature(c, s, msg);
    return;
  }
  int bbody = nt_ref(nt, blk, "body");
  nt_node_set_ref(nt, blk, "body", -1);
  nt_node_reset_keep_loc(nt, s, "ModuleNode");
  nt_node_set_ref(nt, s, "constant_path", recv);
  nt_node_set_ref(nt, s, "body", bbody);
  nt_node_set_str(nt, recv, "qc_orig_name", nt_str(nt, recv, "name"));
  nt_node_set_str(nt, recv, "name", CLASS_REOPEN_NAME);
}

/* A `class Class` the top level holds elsewhere than as a statement (in a block, a lambda, a value), which names
   the builtin Class there too: left a class of the program's named Class, its methods and mixins were given to
   modules as well, so it is refused as Class.class_eval there is. One in a class or module body names a constant
   of that body's. */
static void class_reopen_misplaced(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || depth > 4096) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ClassNode && is_class_const(nt, nt_ref(nt, n, "constant_path")))
    unsupported_feature(c, n, "`class Class` is not supported here: methods are added to Class only by a top-level "
                              "`class Class` or `Class.class_eval { ... }`");
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefNode) return;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) class_reopen_misplaced(c, ch, depth + 1);
}
void desugar_class_reopen(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* The reopening is carried under a name of its own, which the extension
     pass later finds by that name: a declaration the program itself writes
     under it would be taken for the reopening (from the #5078 review). */
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ClassNode && k != NK_ModuleNode && k != NK_ConstantWriteNode) continue;
    int cp = k == NK_ConstantWriteNode ? id : nt_ref(nt, id, "constant_path");
    const char *cn = cp >= 0 ? key_name(c, cp) : NULL;
    if (cn && sp_streq(cn, CLASS_REOPEN_NAME))
      unsupported_feature(c, id, "the constant name Class__reopen is reserved by the compiler");
  }
  for (int i = 0; i < nt_nroots(nt); i++) class_reopen_stmts(c, prog_root_stmts(c, i), 0);
  for (int i = 0; i < nt_nroots(nt); i++) class_reopen_misplaced(c, prog_root_stmts(c, i), 0);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!is_class_eval_name(nm) || !is_class_const(nt, nt_ref(nt, id, "receiver"))) continue;
    char msg[256];
    snprintf(msg, sizeof msg, "Class.%s is not supported here: methods are added to Class only "
                              "by a top-level `class Class` or `Class.class_eval { ... }`", nm);
    unsupported_feature(c, id, msg);
  }
}

/* Keep the receiver and lexical class for the existing reopen diagnostic;
   unused definitions are ignored once compute_reachable has settled. */
static void singleton_reopen_mark(Compiler *c, int def, int recv, int class_id) {
  nt_node_set_int((NodeTable *)c->nt, def, "singleton_reopen", recv);
  nt_node_set_int((NodeTable *)c->nt, def, "singleton_reopen_class", class_id);
}

/* A statement of a `class << self` body: a def is a class method of
   `target_class`, also one inside an if/unless/else there (`class << self;
   if cond; def m; end; else; def m; end; end`, as Loofah defines its entry
   points, #5358). A define_method there is a class method too. Anything
   else is walked as usual. */
static void sclass_walk_stmt(Compiler *c, int s, const WalkCtx *w, int target_class, int depth, int reopen_recv, int reopen_class);

/* Child ch of node p (whose context is w) as a statement of a `class <<
   self` body is walked: placed in the load record as walk_child places one */
static void sclass_walk_child(Compiler *c, int p, int ch, const WalkCtx *w, int target_class, int depth, int reopen_recv, int reopen_class) {
  if (ch < 0) return;
  WalkCtx cw = *w;
  cw.pos = elab_child(c, p, ch, &w->pos);
  int e = elab_walk_enter(c, ch, &cw.pos);
  sclass_walk_stmt(c, ch, &cw, target_class, depth, reopen_recv, reopen_class);
  elab_walk_leave(c, e);
}

static void sclass_walk_stmt(Compiler *c, int s, const WalkCtx *w, int target_class, int depth, int reopen_recv, int reopen_class) {
  const NodeTable *nt = c->nt;
  int scope_idx = w->scope;
  if (s < 0 || s >= nt->count) return;
  NodeKind k = nt_kind(nt, s);
  if (k == NK_CallNode) {
    int dm_rv = nt_ref(nt, s, "receiver");
    const char *dm_sn = nt_str(nt, s, "name");
    int self_dm = dm_rv >= 0 && nt_kind(nt, dm_rv) == NK_SelfNode && dm_sn &&
                  sp_streq(dm_sn, "define_method") && nt_ref(nt, s, "block") >= 0;
    if (dm_registerable_name(nt, s) || self_dm) {
      if (reopen_recv >= 0 && (dm_rv < 0 || self_dm))
        singleton_reopen_mark(c, s, reopen_recv, reopen_class);
      walk_scope_from(c, s, w, w->pos, scope_idx, target_class, 1);
      return;
    }
  }
  /* `private def m` / `protected def m` / `public def m`: the def is the
     visibility call's argument, and still a class method */
  if (k == NK_CallNode && nt_ref(nt, s, "receiver") < 0 && nt_ref(nt, s, "block") < 0) {
    const char *vn = nt_str(nt, s, "name");
    int va = nt_ref(nt, s, "arguments");
    int vc = 0; const int *vv = va >= 0 ? nt_arr(nt, va, "arguments", &vc) : NULL;
    if (vn && visibility_of_name(vn) > BVIS_MODULE_FUNCTION &&
        vc == 1 && nt_kind(nt, vv[0]) == NK_DefNode && nt_ref(nt, vv[0], "receiver") < 0) {
      c->nscope[s] = scope_idx;
      c->node_cbody[s] = w->cbody;
      c->nscope[va] = scope_idx;
      c->node_cbody[va] = w->cbody;
      WalkCtx aw = *w;
      aw.pos = elab_child(c, s, va, &w->pos);
      sclass_walk_child(c, va, vv[0], &aw, target_class, depth + 1, reopen_recv, reopen_class);
      return;
    }
  }
  if (k == NK_DefNode && nt_ref(nt, s, "receiver") < 0) {
    if (reopen_recv >= 0) singleton_reopen_mark(c, s, reopen_recv, reopen_class);
    const char *name = nt_str(nt, s, "name");
    if (!name) return;
    Scope *sc = comp_scope_new(c, name, s);
    int new_idx = c->nscopes - 1;
    elab_def_scope(c, s, new_idx);
    { sc->body = nt_ref(nt, s, "body"); comp_touch_scope(sc->idx); }
    { sc->class_id = target_class; comp_touch_scope_shape(c, sc->idx); }
    { sc->is_cmethod = 1; comp_touch_scope_shape(c, sc->idx); }
    if (def_takes_forwarding(nt, s)) sc->params_later = 1;   /* (scope_forwarding_params) */
    else collect_def_params(c, s, sc);
    /* Assign scope to the def node and its body */
    c->nscope[s] = new_idx;
    c->node_cbody[s] = w->cbody;
    /* the parameters too, as the generic def walk does: a default value
       (`def open(path = default_path)`) is evaluated in the method, whose self
       is the class -- unwalked, its receiverless call resolved in the caller's
       self and raised NameError there */
    int pn = nt_ref(nt, s, "parameters");
    if (pn >= 0) walk_scope_from(c, pn, w, elab_child(c, s, pn, &w->pos), new_idx, target_class, 0);
    if (sc->body >= 0) walk_scope_from(c, sc->body, w, elab_child(c, s, sc->body, &w->pos), new_idx, target_class, 0);
    return;
  }
  NodeKind ty_k = nt_kind(nt, s);
  int cond = k == NK_IfNode || k == NK_UnlessNode || k == NK_StatementsNode ||
             (ty_k == NK_ElseNode);
  if (!cond || depth > 64) { walk_scope_from(c, s, w, w->pos, scope_idx, target_class, 0); return; }
  c->nscope[s] = scope_idx;
  c->node_cbody[s] = w->cbody;
  if (k == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, s, "body", &n);
    for (int i = 0; i < n; i++) sclass_walk_child(c, s, b[i], w, target_class, depth + 1, reopen_recv, reopen_class);
    return;
  }
  int pr = nt_ref(nt, s, "predicate");
  if (pr >= 0) walk_scope_from(c, pr, w, elab_child(c, s, pr, &w->pos), scope_idx, target_class, 0);
  sclass_walk_child(c, s, nt_ref(nt, s, "statements"), w, target_class, depth + 1, reopen_recv, reopen_class);
  sclass_walk_child(c, s, nt_ref(nt, s, "subsequent"), w, target_class, depth + 1, reopen_recv, reopen_class);
  sclass_walk_child(c, s, nt_ref(nt, s, "else_clause"), w, target_class, depth + 1, reopen_recv, reopen_class);
}

/* The name of the C-built class that `class cname` would reopen, else NULL.
   These classes have C names of their own, so a reopening would make a second,
   empty class (or drop the methods). A bare name reopens at the top level, in
   `class Object`, and (for the Thread four) in `class Thread`; `::Name` always
   does; `Thread::Name` does for the Thread four only. Any other path or
   enclosing module names a new class in CRuby. OpenStruct is builtin only with
   require "ostruct". */
static const char *reopened_native_class(Compiler *c, int cp, int class_id, const char *leaf) {
  static const char *const native[] = { "Monitor", "Mutex", "Queue", "SizedQueue",
    "ConditionVariable", "OpenStruct", "Encoding", NULL };
  if (cp < 0 || !str_in(leaf, native)) return NULL;
  if (sp_streq(leaf, "OpenStruct") && !sp_feature_required("ostruct")) return NULL;
  NodeKind k = nt_kind(c->nt, cp);
  int only_thread = 0;
  if (k == NK_ConstantReadNode) {
    const char *en = class_id >= 0 ? c->classes[class_id].name : NULL;
    if (class_id < 0 || (en && sp_streq(en, "Object"))) return leaf;
    if (!en || !sp_streq(en, "Thread")) return NULL;
    only_thread = 1;
  }
  else if (k == NK_ConstantPathNode) {
    int par = nt_ref(c->nt, cp, "parent");
    if (par >= 0) {
      const char *pn = nt_kind(c->nt, par) == NK_ConstantReadNode ? nt_str(c->nt, par, "name") : NULL;
      if (class_id >= 0 || !pn || !sp_streq(pn, "Thread")) return NULL;
      only_thread = 1;
    }
  }
  else return NULL;
  return only_thread && !is_thread_class_name(leaf) ? NULL : leaf;
}


/* Is a class's body a block, which opens no constant scope: a class
   builder's (`X = Class.new do ... end`), or an anonymous one's rewritten
   to a header (block_made_body)? */
static int block_body_class(const NodeTable *nt, int def_node) {
  return nt_int(nt, def_node, "block_made_body", 0) || class_def_builder(nt, def_node) >= 0;
}

/* Does class or module header id take a qualified `Outer__Leaf` name, so
   that its C name is its own, not the builtin's (a leaf the builtin's own
   checks match: the rule qualifies such a header wherever it is nested,
   qc_rule_nested)? Not
   when the body the header is in is a `Class.new do ... end` or
   `Module.new do ... end` block (in_block, also when rewritten to a header):
   a block opens no constant scope, so the name is the builtin's there, as
   CRuby reads it. A header reopening a builder's class (`class A::B` after
   `A::B = Class.new do ... end`) opens one, whatever made the class. */
static int header_qualified(Compiler *c, int id, int cp, int in_block) {
  if (id < 0 || cp < 0 || in_block) return 0;
  return qc_rule_nested(c, id);
}

/* Class bodies and direct singleton definitions obey the same reopen limits. */
static void refuse_native_class_reopen(Compiler *c, int id, int hdr, int cp, int class_id, int in_block, const char *leaf) {
  const char *nat = reopened_native_class(c, cp, class_id, leaf);
  if (!nat && is_untabled_native_class_name(leaf) && !header_qualified(c, hdr, cp, in_block)) {
    int ln = (int)nt_int(c->nt, id, "node_line", 0);
    const char *file = c->nt->source_file ? c->nt->source_file : "source.rb";
    fprintf(stderr, "spinel: %s:%d: unsupported class name '%s': "
                    "collides with the builtin class of that name\n", file, ln, leaf);
    exit(1);
  }
  if (nat) {
    int ln = (int)nt_int(c->nt, id, "node_line", 0);
    const char *file = c->nt->source_file ? c->nt->source_file : "source.rb";
    fprintf(stderr, "spinel: %s:%d: reopening the builtin class %s is not supported\n",
            file, ln, nat);
    exit(1);
  }
}

/* A singleton definition can reopen a builtin without a class body.
   A refused native reopening returns -2 and waits for its method's reachability. */
static int singleton_const_class(Compiler *c, int recv, int class_id) {
  if (!nt_is_static_const_ref(c->nt, recv)) return -1;
  const char *name = key_name(c, recv);
  if (reopened_native_class(c, recv, class_id, name) || is_untabled_native_class_name(name)) return -2;
  int ci = const_node_class_index(c, recv);
  if (ci < 0 && (is_builtin_class_name(name) || is_builtin_module_const_name(name))) {
    comp_class_new(c, name, -1);
    ci = c->nclasses - 1;
  }
  return ci;
}


void refuse_native_singleton_reopen(Compiler *c, Scope *s) {
  if (!s->reachable || !s->is_cmethod || s->def_node < 0) return;
  int recv = (int)nt_int(c->nt, s->def_node, "singleton_reopen", -1);
  if (recv < 0) return;
  int ci = (int)nt_int(c->nt, s->def_node, "singleton_reopen_class", -1);
  int encl = ci >= 0 && ci < c->nclasses ? c->classes[ci].def_node : -1;
  refuse_native_class_reopen(c, s->def_node, -1, recv, ci, encl >= 0 && block_body_class(c->nt, encl), nt_str(c->nt, recv, "name"));
}

/* Where the program defines or aliases a method `name` of its own (a def,
   a singleton def, `alias` or `alias_method`) -- a definer's (define_method,
   attr_*, define_singleton_method) or method_missing -- which then answers
   a receiverless call of that name in place of the builtin's: the UDM_
   kinds, by the self such a call could reach it from. A `def self.m`, one
   in a `class << self`, or one in a reopened Module or Class answers the
   self of a class body or a class method (UDM_CLASS_SELF); one in an
   ordinary class's body answers an instance of that class, the self of its
   instance methods (UDM_INSTANCE_SELF); a module's (extended or included), a
   reopened Object's or BasicObject's, a top-level def's (Object's private
   method), an alias and a definer's literal name (define_method, attr_*) answer either (UDM_ANY_SELF; a definer
   in a class body as a def there is). Asked once per name
   and compile: the first ask scans the node table and the kinds are kept on
   the Compiler (user_methods, for the first few names). */
/* ...the kinds a method defined in the body around node d is reached from (a def's in its class body, a definer
   call's): by the class, module or singleton class body it stands in */
static int udm_body_kind(Compiler *c, const NodeTable *nt, const int *par, int d) {
  int h = par[d];
  while (h >= 0 && nt_kind(nt, h) != NK_ClassNode && nt_kind(nt, h) != NK_ModuleNode &&
         nt_kind(nt, h) != NK_SingletonClassNode) h = par[h];
  const char *k = h >= 0 && nt_kind(nt, h) == NK_ClassNode ? const_key_at(c, nt_ref(nt, h, "constant_path")) : NULL;
  if (h < 0 || nt_kind(nt, h) == NK_ModuleNode) return UDM_ANY_SELF;
  if (nt_kind(nt, h) == NK_SingletonClassNode) return UDM_CLASS_SELF;
  if (is_module_const_name(k) || is_class_const_name(k)) return UDM_CLASS_SELF;
  return k && is_object_base_name(k) ? UDM_ANY_SELF : UDM_INSTANCE_SELF;
}
typedef struct { const char *name; unsigned hash; int kinds; } UmkSlot;
static UmkSlot *g_umk_tab;
static int g_umk_cap, g_umk_used, g_umk_count;
static const Compiler *g_umk_c;
static const NodeTable *g_umk_nt;
static NtStamp g_umk_stamp;
static unsigned long g_umk_edits;

static void umk_put(const char *name, int kinds) {
  if (!name || !kinds) return;
  if ((g_umk_used + 1) * 3 > g_umk_cap) {
    int ncap = g_umk_cap ? g_umk_cap * 2 : 512;
    UmkSlot *ntab = sp_xcalloc((size_t)ncap, sizeof *ntab);
    unsigned nmask = (unsigned)(ncap - 1);
    for (int i = 0; i < g_umk_cap; i++) {
      if (!g_umk_tab[i].name) continue;
      unsigned j = g_umk_tab[i].hash & nmask;
      while (ntab[j].name) j = (j + 1) & nmask;
      ntab[j] = g_umk_tab[i];
    }
    free(g_umk_tab);
    g_umk_tab = ntab;
    g_umk_cap = ncap;
  }
  unsigned h = sp_strhash(name), mask = (unsigned)(g_umk_cap - 1), j = h & mask;
  while (g_umk_tab[j].name) {
    if (g_umk_tab[j].hash == h && (g_umk_tab[j].name == name || sp_streq(g_umk_tab[j].name, name))) {
      g_umk_tab[j].kinds |= kinds;
      return;
    }
    j = (j + 1) & mask;
  }
  g_umk_tab[j] = (UmkSlot){ name, h, kinds };
  g_umk_used++;
}

/* The names CallNode k puts in the table (an alias_method's new name, a
   definer's literal names), put when `put`; 1 when it has any */
static int umk_call(Compiler *c, const NodeTable *nt, const int **par, int k, int put) {
  int an = nt_ref(nt, k, "arguments"), ac = 0, used = 0, any = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (ac <= 0) return 0;
  const char *cn = nt_str(nt, k, "name");
  if (cn && is_alias_method_name(cn)) {
    const char *v = nt_str(nt, av[0], "value");
    if (v) { any = 1; if (put) umk_put(v, UDM_ANY_SELF); }   /* (a computed new name is none) */
  }
  /* (a definer's literal name, as a def's: define_method's first argument, an attr_*'s each, through a send of
     it; a receiver or a send leaves the self open) */
  const char *dn = call_sent_name(nt, k, &used);
  for (int i = used; dn && (is_define_method_name(dn) || is_attr_name(dn)) && i < ac && (i == used || is_attr_name(dn)); i++) {
    const char *a = vis_arg_name(nt, av[i]);
    if (!a) continue;
    any = 1;
    if (!put) continue;
    if (used || nt_ref(nt, k, "receiver") >= 0) { umk_put(a, UDM_ANY_SELF); continue; }
    if (!*par) *par = comp_parent_map(c);
    umk_put(a, udm_body_kind(c, nt, *par, k));
  }
  return any;
}

static void umk_sync(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_umk_c == c && g_umk_nt == nt && nt_stamp_holds(nt, g_umk_stamp, 0) &&
      nt->count >= g_umk_count &&
      nt->edits == g_umk_edits + (unsigned long)(nt->version - g_umk_stamp.version) &&
      nt_appended_only_local_reads(nt, g_umk_count)) {
    g_umk_count = nt->count; g_umk_stamp = nt_stamp(nt); g_umk_edits = nt->edits;
    return;
  }
  if (g_umk_tab && g_umk_cap) memset(g_umk_tab, 0, sizeof *g_umk_tab * (size_t)g_umk_cap);
  g_umk_used = 0;
  g_umk_c = c; g_umk_nt = nt; g_umk_count = nt->count; g_umk_stamp = nt_stamp(nt); g_umk_edits = nt->edits;
  const int *par = NULL;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (!dn) continue;
    if (nt_ref(nt, d, "receiver") >= 0) { umk_put(dn, UDM_CLASS_SELF); continue; }
    if (!par) par = comp_parent_map(c);
    umk_put(dn, udm_body_kind(c, nt, par, d));
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a) {
    int nn = nt_ref(nt, a, "new_name");
    const char *v = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (v) umk_put(v, UDM_ANY_SELF);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) umk_call(c, nt, &par, k, 1);
}

/* Does the subtree at n put nothing in the table: no def, no alias, no call
   that puts a name (umk_call)? Then cutting it from the tree, which moves
   only the parents its nodes reach their class bodies by, leaves the table
   what a scan would make */
static int umk_subtree_none(Compiler *c, const NodeTable *nt, int n, int depth) {
  if (n < 0) return 1;
  if (depth > 4096) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode || k == NK_AliasMethodNode) return 0;
  if (k == NK_CallNode && umk_call(c, nt, NULL, n, 0)) return 0;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (!umk_subtree_none(c, nt, ch, depth + 1)) return 0;
  return 1;
}
/* An edit of call `call` that leaves it no definer and cuts its arguments
   and block from the tree, appending no node (the define_method of a
   computed name made a NameError, below): 1 when the table is current and
   the call and what it holds put nothing in it, so umk_edit_end keeps the
   table across the edit rather than scanning the program again for each
   such call. Without it, a body that holds N of them scanned it N times */
static int umk_edit_begin(Compiler *c, int call) {
  const NodeTable *nt = c->nt;
  return g_umk_c == c && g_umk_nt == nt && g_umk_count == nt->count && g_umk_stamp.version == nt->version &&
         g_umk_stamp.renames == nt->rename_version && g_umk_edits == nt->edits && umk_subtree_none(c, nt, call, 0);
}
static void umk_edit_end(Compiler *c, int kept) {
  const NodeTable *nt = c->nt;
  if (!kept || g_umk_c != c || g_umk_nt != nt || g_umk_count != nt->count) return;
  g_umk_stamp = nt_stamp(nt); g_umk_edits = nt->edits;
}

int an_user_method_kinds(Compiler *c, const char *name) {
  if (!name) return 0;
  umk_sync(c);
  if (!g_umk_cap) return 0;
  unsigned h = sp_strhash(name), mask = (unsigned)(g_umk_cap - 1), j = h & mask;
  while (g_umk_tab[j].name) {
    if (g_umk_tab[j].hash == h && (g_umk_tab[j].name == name || sp_streq(g_umk_tab[j].name, name)))
      return g_umk_tab[j].kinds;
    j = (j + 1) & mask;
  }
  return 0;
}
/* ...one that a receiverless call of `name` whose self is a class
   (class_self: a class body's or a class method's) or an instance could
   reach */
int an_user_method_reaches(Compiler *c, const char *name, int class_self) {
  int kinds = an_user_method_kinds(c, name);
  return (kinds & UDM_ANY_SELF) || (kinds & (class_self ? UDM_CLASS_SELF : UDM_INSTANCE_SELF));
}
/* Can an instance of program class cid be no module or class: cid is no
   module, no reopened Object or BasicObject (whose methods every object,
   a class too, has), and neither Module nor Class is on its chain, as a
   class of it or as the superclass its root names? */
static int an_instances_plain(Compiler *c, int cid) {
  if (cid < 0 || cid >= c->nclasses || comp_class_is_module(c, &c->classes[cid]) ||
      (c->classes[cid].name && is_object_base_name(c->classes[cid].name)))
    return 0;
  for (int k = cid, h = 0; k >= 0 && k < c->nclasses && h <= c->nclasses; k = c->classes[k].parent, h++) {
    int sc = c->classes[k].parent < 0 && c->classes[k].def_node >= 0 ? class_def_super(c->nt, c->classes[k].def_node) : -1;
    const char *sn = sc >= 0 && (nt_is_const_ref_kind(nt_kind(c->nt, sc)))
                     ? key_name(c, sc) : NULL;
    if (is_module_const_name(c->classes[k].name) || is_class_const_name(c->classes[k].name) ||
        is_module_const_name(sn) || is_class_const_name(sn) || (sc >= 0 && !sn))
      return 0;
  }
  return 1;
}
/* Is call -- a define_method or attr_* on self in scope s, the method whose
   body it stands in -- one where self is an object: in the block of the
   define_method (elab_body_self_object) that made s (or of one of these in
   s's body), an instance method of
   a class whose instances are plain objects (an_instances_plain), which no
   method of the program's answers: none of its name, nor a method_missing,
   an instance can reach (an_user_method_reaches)? Those are Module's
   methods, which an object does not have: CRuby raises NoMethodError where
   the call runs (cplan_missing), and the call defines nothing (walk_scope
   registers no method for it). define_singleton_method there is the
   object's own, and is left as it is. */
int an_object_definer_missing(Compiler *c, int call, const Scope *s) {
  const NodeTable *nt = c->nt;
  const char *nm = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
  int rv = nm ? nt_ref(nt, call, "receiver") : -1;
  if (!nm || !s || s->is_cmethod || (!is_define_method_name(nm) && !is_attr_name(nm)) || nt_vcall(nt, call) ||
      (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || !an_instances_plain(c, s->class_id))
    return 0;
  /* (the define_method whose block it is in made s, or is itself one of these, whose block never runs) */
  int dm = elab_body_self_object(c, call);
  return dm >= 0 && (dm == s->def_node || an_object_definer_missing(c, dm, s)) && !an_user_method_reaches(c, nm, 0) &&
         !an_user_method_reaches(c, METHOD_MISSING_NAME, 0);
}

/* Does nothing in the program name the method `name`: no call of it, and no
   Symbol or String spelling it (send, method, respond_to?, alias)? Then a
   method of that name never runs, and what its body would do at run time
   never happens. */
static int method_never_named(Compiler *c, const char *name) {
  if (!name || sp_streq(name, "initialize") || method_name_implicitly_invoked(name)) return 0;
  if (g_ext_entries && strstr(g_ext_entries, name)) return 0;
  const NodeTable *nt = c->nt;
  /* (the calls by name: a scan of every call per method asked grew as the methods times the calls) */
  for (int k = an_calls_named_first(c, name); k >= 0; k = an_calls_named_next(k)) {
    const char *nm = nt_kind(nt, k) == NK_CallNode ? nt_str(nt, k, "name") : NULL;
    if (nm && sp_streq(nm, name)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_SymbolNode, k) {
    const char *v = nt_str(nt, k, "value");
    if (v && sp_streq(v, name)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_StringNode, k) {
    const char *v = nt_str(nt, k, "content");
    if (v && sp_streq(v, name)) return 0;
  }
  return 1;
}

/* A subtree no longer in the tree -- the arguments and block of a
   define_method replaced by its NameError (below) -- filed under a scope
   nothing calls, so it is never reachable. Left unwalked, its nodes kept
   the top level's scope, and a whole-program walk read the body's
   runtime-name send as live code: every method then took UNKNOWN Strings
   (the share facts' dyn_all), though the body can never run. */
int scope_is_detached(const Scope *s) {
  return s && s->name && sp_streq(s->name, "__spinel_detached") && s->def_node < 0;
}
static int detached_scope(Compiler *c) {
  for (int s = 1; s < c->nscopes; s++)
    if (scope_is_detached(&c->scopes[s]))
      return s;
  Scope *ds = comp_scope_new(c, "__spinel_detached", -1);
  { ds->class_id = -1; comp_touch_scope_shape(c, ds->idx); }
  return c->nscopes - 1;
}
static void file_detached(Compiler *c, int n, int ds, int depth) {
  const NodeTable *nt = c->nt;
  if (n < 0 || n >= nt->count || depth > 4096) return;
  c->nscope[n] = ds;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) file_detached(c, _ch, ds, depth + 1); }
}

/* The Ruby path a class header's parent PAR is written as (`A::B` for
   `class A::B::C`), into OUT. 0 when it is no plain constant path. */
static int header_parent_path(const NodeTable *nt, int par, char *out, size_t cap) {
  char chain[QC_MAXDEPTH + 1][64];
  int abs_anchor = 0, n = qc_read_chain(nt, par, chain, &abs_anchor);
  out[0] = '\0';
  for (int i = 0; i < n; i++) {
    if (i) strncat(out, "::", cap - strlen(out) - 1);
    strncat(out, chain[i], cap - strlen(out) - 1);
  }
  return n > 0;
}

/* Whether Ruby name NAME is PATH or ends in `::PATH`. */
static int ruby_path_ends_with(const char *name, const char *path) {
  size_t nl = strlen(name), pl = strlen(path);
  if (nl == pl) return sp_streq(name, path);
  return nl > pl + 1 && sp_streq(name + nl - pl, path) && name[nl - pl - 1] == ':';
}

/* The program class whose Ruby name is PATH, among those that carry it
   (a class whose leaf collided is keyed by a qualified name), or -1. */
static int class_by_ruby_path(Compiler *c, const char *path) {
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].ruby_name_cache && sp_streq(c->classes[k].ruby_name_cache, path)) return k;
  return -1;
}

/* `class A::B` names B in A wherever it is written: A encloses it, as
   `module A; class B` does, and its name is A::B (#8369). An A whose leaf
   collided is found by the path the header writes. Under a builtin
   (`module Comparable::Ext`) the class is modelled outside it, and its
   name keeps the builtin's path, as CRuby's does. */
void header_parent_encloses(Compiler *c, int par, int child, const char *leaf, int named) {
  char path[256];
  int has_path = header_parent_path(c->nt, par, path, sizeof path);
  int pc = has_path ? class_by_ruby_path(c, path) : -1;
  if (pc < 0) pc = const_node_class_index(c, par);
  /* a leaf match that carries another path is another module of that leaf
     (`Integer::Box` for `Right::Box` whose leaf collided) */
  const char *pn = pc >= 0 ? c->classes[pc].ruby_name_cache : NULL;
  if (pn && has_path && !ruby_path_ends_with(pn, path)) pc = -1;
  if (pc >= 0 && pc != child && !c->classes[pc].is_builtin_const) {
    comp_class_nested(c, child, pc); comp_class_path_moved();
    return;
  }
  char head[64];
  snprintf(head, sizeof head, "%.*s", (int)strcspn(path, ":"), path);
  if (!has_path || named || !leaf || !(is_builtin_class_name(head) || is_builtin_module_name(head))) return;
  char rn[320];
  snprintf(rn, sizeof rn, "%s::%s", path, leaf);
  c->classes[child].ruby_name_cache = sp_xstrdup(rn);
  comp_class_path_moved();
}


static void wcn_add(char *out, size_t cap, const char *t) { strncat(out, t, cap - strlen(out) - 1); }
/* The qualified C name of the class the header or builder `id` opens (its
   name node `np`), as elab_prov_apply gives it after the walk: salt
   leading underscores, then the class's owner, as the record holds it,
   and the owner's enclosing chain, each by the last name of its Ruby
   path, then the leaf, joined by `__` (`_Outer__Foo`). A compact header
   under a builtin the program has not opened (`module Comparable::Ext`)
   takes the builtin's name for its owner's (Comparable__Ext). Its Ruby
   path in rb when asked (A::B::Foo). The owner the name is built from. */
int scope_qualified_name(Compiler *c, int id, int np, int salt, char *out, size_t cap, char *rb, size_t rcap) {
  const NodeTable *nt = c->nt;
  int owner = -2;
  elab_header_class(c, id, &owner, NULL);
  NodeKind nk = nt_kind(nt, np);
  int par = nk == NK_ConstantPathNode || nk == NK_ConstantPathTargetNode ? nt_ref(nt, np, "parent") : -1;
  /* an owner the record does not hold (a path under a builtin it has no
     class for): the class the path names, as registration nests it
     (header_parent_encloses) */
  if (owner < -1 && par >= 0) {
    char path[256];
    int pc = header_parent_path(nt, par, path, sizeof path) ? class_by_ruby_path(c, path) : -1;
    if (pc < 0) pc = const_node_class_index(c, par);
    owner = pc >= 0 && !c->classes[pc].is_builtin_const ? pc : -1;
  }
  out[0] = 0;
  for (int k = 0; k < salt; k++) wcn_add(out, cap, "_");
  const char *seg[QC_MAXDEPTH + 1]; int ns = 0;
  for (int k = owner; k >= 0 && ns <= QC_MAXDEPTH; k = c->classes[k].enclosing_class) {
    const char *rn = class_ruby_name(c, k), *q = rn;
    for (const char *p = strstr(rn, "::"); p; p = strstr(p + 2, "::")) q = p + 2;
    seg[ns++] = q;
  }
  int bcore = elab_header_core_owner(c, id);
  const char *bown = bcore >= 0 && builtin_class_at(bcore) ? builtin_class_at(bcore)->name : NULL;
  if (bown) { wcn_add(out, cap, bown); wcn_add(out, cap, "__"); }
  while (ns > 0) { wcn_add(out, cap, seg[--ns]); wcn_add(out, cap, "__"); }
  const char *leaf = nt_str(nt, np, "name");
  if (leaf) wcn_add(out, cap, leaf);
  /* and its Ruby path, when asked: the owner's, then the leaf */
  if (rb && rcap > 1) {
    rb[0] = 0;
    if (bown) { wcn_add(rb, rcap, bown); wcn_add(rb, rcap, "::"); }
    if (owner >= 0) { wcn_add(rb, rcap, class_ruby_name(c, owner)); wcn_add(rb, rcap, "::"); }
    if (leaf) wcn_add(rb, rcap, leaf);
  }
  return owner;
}

/* `module A::B` where B is a class, `class A::B` where it is a module, or
   either where B holds a value (elab_header_clash): CRuby raises TypeError
   there, "B is not a module" with the line of the earlier definition,
   before the body runs. The header becomes that raise, as a header whose
   superclass names nothing does (class_superclass_missing). A header
   with a bare name is left to the declaration check
   (check_class_redeclarations), which refuses the program. */
/* A path header `module A::B` (or `class A::B`) where A makes B a private
   constant reads B through A's scope, as `A::B` does (const_path_private):
   CRuby's NameError, "private constant A::B referenced", there. */
static int header_reopen_raises(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int cp = nt_ref(nt, id, "constant_path");
  const char *leaf = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  if (!leaf) return 0;
  char msg[700];
  const char *cls = "TypeError";
  int value = 0, fd = nt_kind(nt, cp) == NK_ConstantPathNode ? elab_header_clash(c, id, &value) : -1;
  if (fd >= 0) {
    const char *fp = nt_file_path(nt, (int)nt_int(nt, fd, "node_file", 0));
    snprintf(msg, sizeof msg, "%s is not a %s\n%s:%lld: previous definition of %s was here", leaf,
             nt_kind(nt, id) == NK_ModuleNode ? "module" : "class", fp && *fp ? fp : "source.rb",
             nt_int(nt, fd, "node_line", 0), leaf);
  }
  else if (nt_kind(nt, cp) == NK_ConstantPathNode && const_path_private(c, cp, msg, sizeof msg))
    cls = "NameError";
  else return 0;
  long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
  nt_subtree_blank(nt, cp);
  if (nt_kind(nt, id) == NK_ClassNode) nt_subtree_blank(nt, class_def_super(nt, id));
  nt_subtree_blank(nt, nt_ref(nt, id, "body"));
  nt_node_reset_keep_loc(nt, id, "CallNode");
  int made = exc_raise_node(nt, id, cls, msg, ln, fl);
  comp_grow_node_arrays(c);
  return made;
}

/* `class C < S` (or `C = Class.new(S) do ... end`) where the constant S
   names nothing where the header stands (elab_const_ref_at): CRuby raises
   NameError there, before the class exists or its body runs. The header
   becomes that raise, and its parts become nil nodes, as a replaced
   subtree does. */
static int class_superclass_missing(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int sc = class_def_super(nt, id), owner = -1;
  NodeKind sk = sc >= 0 ? nt_kind(nt, sc) : NK_NilNode;
  const char *miss = NULL;
  if ((!nt_is_const_ref_kind(sk)) ||
      elab_const_ref_at(c, sc, id, &miss, &owner) != ELAB_NO) return 0;
  char msg[600];
  const char *in = owner >= 0 ? class_ruby_name(c, owner) : NULL;
  if (in) snprintf(msg, sizeof msg, "uninitialized constant %s::%s", in, miss);
  else snprintf(msg, sizeof msg, "uninitialized constant %s", miss);
  /* said at build time too, as a read of a constant defined nowhere is */
  {
    const char *fp = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    long long wl = nt_int(nt, id, "node_line", 0);
    if (wl <= 0) wl = nt_int(nt, sc, "node_line", 0);
    char at[600];
    if (wl > 0) snprintf(at, sizeof at, "%s:%lld: ", fp && *fp ? fp : "source.rb", wl);
    else at[0] = 0;
    fprintf(stderr, "spinel: %swarning: the superclass %s names no constant where the class header stands "
                    "(raises NameError when reached)\n", at, msg + strlen("uninitialized constant "));
  }
  long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
  if (class_def_builder(nt, id) >= 0)   /* (its call, with the superclass and block) */
    nt_subtree_blank(nt, nt_ref(nt, id, "value"));
  else {
    nt_subtree_blank(nt, nt_ref(nt, id, "constant_path"));
    nt_subtree_blank(nt, sc);
    nt_subtree_blank(nt, nt_ref(nt, id, "body"));
  }
  nt_node_reset_keep_loc(nt, id, "CallNode");
  int made = name_error_raise(nt, id, msg, ln, fl);
  comp_grow_node_arrays(c);
  return made;
}

/* The class whose constants a statement in class cls's body writes: cls,
   or for a body that is a block (cblock: a class builder's write,
   `X = Class.new do ... end`), which opens no constant scope, the class
   around the write, which the class was made with as its enclosing class
   (for a write to a plain constant; a path write's is the path's parent).
   The class's definition does not say which body it is: a header over a
   builder's class (`class A::B`) is a body of its own. */
static int class_cref(Compiler *c, int cls, int cblock) {
  return cls >= 0 && cblock ? c->classes[cls].enclosing_class : cls;
}

/* Is node `recv` a read of a parameter of the method it stands in? A block
   parameter or block-local that shadows it was renamed before the walk, so a
   read of that name inside a block of the method is the method's too. */
static int recv_is_method_param(Compiler *c, int recv, int scope_idx) {
  if (scope_idx <= 0 || nt_kind(c->nt, recv) != NK_LocalVariableReadNode || c->scopes[scope_idx].def_node < 0 ||
      nt_kind(c->nt, c->scopes[scope_idx].def_node) != NK_DefNode)
    return 0;
  const char *rn = nt_str(c->nt, recv, "name");
  LocalVar *lv = rn ? scope_local(&c->scopes[scope_idx], rn) : NULL;
  return lv && lv->is_param;
}

/* The record class a write of `Struct.new(...)` / `Data.define(...)` makes
   where the walk reaches it, in walk order: a constant's is named as the
   write names it, in the class whose header lexically encloses the write
   (hdr), and is the class of that name when the program has one (a header
   before it, an earlier write of the name); a local's is anonymous, named
   StructAnon_<write> and keyed to the write. The node -> class map holds
   it from here on; register_structs gives it its members once the walk is
   done. -1 for a constant whose name no C identifier spells. */
static int record_write_class(Compiler *c, int id, int hdr) {
  int ci = elab_header_class(c, id, NULL, NULL);
  if (ci >= 0) return ci;   /* a subtree two lists share, walked again */
  if (nt_kind(c->nt, id) == NK_ConstantWriteNode) {
    const char *cname = nt_str(c->nt, id, "name");
    return cname && is_c_ident(cname) ? elab_rec_open(c, id, -1, cname, NULL, hdr) : -1;
  }
  /* (`Geo::Point = Struct.new(:x)`: named by the path, as a builder's write) */
  if (nt_kind(c->nt, id) == NK_ConstantPathWriteNode) {
    const char *cname = class_def_key(c, id);
    int t = nt_ref(c->nt, id, "target");
    return cname && t >= 0 ? elab_rec_open(c, id, t, cname, NULL, hdr) : -1;
  }
  char an[128];
  snprintf(an, sizeof an, "StructAnon_%s", comp_node_tag(c, id));
  ClassInfo *cls = comp_class_new(c, an, id);
  cls->is_anon_struct = 1;
  c->anon_struct_ids_valid = 0;
  elab_header_opened(c, id, cls->idx, 1);
  return cls->idx;
}

/* Is call a define_singleton_method that replaces the method it stands in,
   in a module's instance method that an extend copies onto a class's
   singleton (`def m; x = ..; define_singleton_method(:m) { x }; x; end`):
   on self, with a literal name, a block of no parameters, a statement of
   body (the body of a method scope of def node d: a copy's is a copy of the
   def's), a def of the same name with no receiver and no parameters (no
   block it yields to or asks block_given? of). The block's method is registered under
   a name of its own (dsm_memo_name), which the method's copy on each class
   runs from its start once the class, or the nearest superclass, has run
   the call (cplan_dsm_memo, emit_method) */
/* (a `block_given?` in the method: its copy answers the block's method from its start, which no block reaches) */
static NtWalkAction dsm_block_given_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  const char *n = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  return n && sp_streq(n, "block_given?") ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
int dsm_memo_form(const Compiler *c, int call, int d, int body) {
  const NodeTable *nt = c->nt;
  if (call < 0 || d < 0 || nt_kind(nt, call) != NK_CallNode || nt_kind(nt, d) != NK_DefNode) return 0;
  const char *nm = nt_str(nt, call, "name"), *dn = nt_str(nt, d, "name");
  int rv = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block"), ac = 0;
  if (!nm || !dn || !is_define_singleton_method_name(nm) || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return 0;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) return 0;
  const int *av = nt_call_args(nt, call, &ac);
  if (ac != 1 || nt_kind(nt, av[0]) != NK_SymbolNode || !nt_str(nt, av[0], "value") ||
      !sp_streq(nt_str(nt, av[0], "value"), dn))
    return 0;
  if (nt_ref(nt, d, "receiver") >= 0 || nt_ref(nt, d, "parameters") >= 0) return 0;
  int bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  int in = 0;
  for (int i = 0; i < bn && !in; i++) in = bb[i] == call;
  return in && !nt_subtree_has_kind(nt, body, NK_YieldNode) && !nt_walk_preorder(nt, body, dsm_block_given_cb, NULL);
}
/* ...the hidden name of the method its block makes (a copy the caller keeps) */
const char *dsm_memo_name(const char *nm) {
  size_t n = strlen(nm ? nm : "") + 8;
  char *b = sp_xmalloc(n);
  snprintf(b, n, "__memo %s", nm ? nm : "");
  return b;
}
/* ...the definer call in the body of method scope si, -1 for none */
int dsm_memo_call(const Compiler *c, int si) {
  const NodeTable *nt = c->nt;
  if (si <= 0 || si >= c->nscopes) return -1;
  int d = c->scopes[si].def_node, body = c->scopes[si].body, bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) if (dsm_memo_form(c, bb[i], d, body)) return bb[i];
  return -1;
}
/* ...the method scope that call made on class side scope si's class (si a copy of that def on a class's singleton),
   -1 for none */
int dsm_memo_companion(Compiler *c, int si) {
  if (si <= 0 || si >= c->nscopes || !c->scopes[si].is_cmethod || c->scopes[si].class_id < 0) return -1;
  int call = dsm_memo_call(c, si);
  if (call < 0) return -1;
  for (int t = 1; t < c->nscopes; t++)
    if (c->scopes[t].is_cmethod && c->scopes[t].class_id == c->scopes[si].class_id && c->scopes[t].def_node == call &&
        c->scopes[t].name && strncmp(c->scopes[t].name, "__memo ", 7) == 0)
      return t;
  return -1;
}

/* A define_method or define_singleton_method block in a def's body closes over that def's locals: a lookup of one of
   them in the block's scope answers the def's own LocalVar (Scope.env_host, scope_local), whatever node asks, and the
   capture marking makes those heap cells (mark_env_captures). The block's own parameters and locals are not the
   def's (a local's depth tells them apart). */
static void scope_env_link(Compiler *c, Scope *dm, int host, int blk) {
  const Scope *hs = &c->scopes[host];
  ANameSet names = {0};
  int yields;
  if (host <= 0 || hs->def_node < 0 || nt_kind(c->nt, hs->def_node) != NK_DefNode) return;
  an_block_env(c->nt, blk, &names, &yields);
  if (!names.n) { free(names.v); return; }
  dm->env_host = host + 1;
  dm->env_names = names.v;
  dm->nenv_names = names.n;
  c->scopes[host].has_env_child = 1;
}

/* The leaf name of the module a spliced mixin hook def d belongs to
   (an_is_spliced_hook_def's forms): `def self.included` in `module M`,
   `def included` in its `class << self`, or in `class << M` */
static const char *hook_module_leaf(const NodeTable *nt, const int *par, int d) {
  int holder = par[d], owner = holder >= 0 ? par[holder] : -1;
  if (owner >= 0 && nt_kind(nt, owner) == NK_SingletonClassNode) {
    int ex = nt_ref(nt, owner, "expression");
    if (ex >= 0 && nt_is_const_ref_kind(nt_kind(nt, ex))) return nt_str(nt, ex, "name");
    int sh = par[owner];
    owner = sh >= 0 ? par[sh] : -1;
  }
  int cp = owner >= 0 && nt_kind(nt, owner) == NK_ModuleNode ? class_def_path(nt, owner) : -1;
  return cp >= 0 && nt_is_const_ref_kind(nt_kind(nt, cp)) ? nt_str(nt, cp, "name") : NULL;
}
/* May constant `an` name the module of leaf `leaf`? */
static int const_may_name(Compiler *c, const char *an, const char *leaf) {
  /* (a constant aliasing the module names it too, through a chain of them:
     `AliasM = M`; the constants are not counted yet when the walk asks, so
     the chain is bounded by a fixed depth, a longer one taken to name it) */
  for (int d = 0; an && d < 64; d++) {
    if (sp_streq(an, leaf)) return 1;
    an = const_alias_source(c, an);
  }
  return an != NULL;
}
/* Does any argument of call k name the module of leaf `leaf` (a constant
   that may, const_may_name), or is any but a splat not a constant at all
   (it may hold the module)? */
static int call_args_may_name(Compiler *c, int k, const char *leaf) {
  const NodeTable *nt = c->nt;
  int ac = 0;
  const int *av = nt_call_args(nt, k, &ac);
  for (int i = 0; i < ac; i++) {
    NodeKind ak = nt_kind(nt, av[i]);
    /* (a splat runs no mixin of a module: an include of one is refused, the
       mixin being resolved at compile time) */
    if (ak == NK_SplatNode) continue;
    if (!nt_is_const_ref_kind(ak)) return 1;
    const char *an = nt_str(nt, av[i], "name");
    if (!an || const_may_name(c, an, leaf)) return 1;
  }
  return 0;
}
/* May string s (or the interpolated string it is a part of) be text an
   eval runs: an argument of eval, class_eval, module_eval or
   instance_eval, or a value written to a variable or a constant, which
   such a call may read later? A string handed to any other call (a
   raise's message, a puts) is not. */
static int string_is_eval_text(const NodeTable *nt, const int *par, int s) {
  int up = par[s];
  while (up >= 0 && (nt_kind(nt, up) == NK_InterpolatedStringNode || nt_kind(nt, up) == NK_ArgumentsNode))
    up = par[up];
  if (up < 0) return 1;
  NodeKind uk = nt_kind(nt, up);
  if (uk == NK_LocalVariableWriteNode || uk == NK_InstanceVariableWriteNode || uk == NK_ClassVariableWriteNode ||
      uk == NK_GlobalVariableWriteNode || uk == NK_ConstantWriteNode || uk == NK_ConstantPathWriteNode)
    return 1;
  const char *cn = uk == NK_CallNode ? nt_str(nt, up, "name") : NULL;
  return cn && (sp_streq(cn, "eval") || sp_streq(cn, "class_eval") || sp_streq(cn, "module_eval") ||
                sp_streq(cn, "instance_eval"));
}
/* Is every firing of mixin hook d (parameter param) a copy of its body
   into the mixing class's body, which lr_fire_mixin makes, and never a
   call of the hook: so that the hook's own `base.class_eval` block is
   none of the module's? Asked once per hook, of the program as written,
   ahead of the walk's firings (each copy a firing splices in has its
   original in the tree). Every mixin of the module (an include, extend or
   prepend, as the hook's name says, of a constant of the module's leaf
   name) must be a statement of a class or module body with no receiver
   (lr_mixin_body_site), and the hook copies there (lr_hook_body_copies)
   and holds no super; the module defines the hook once; and nothing else
   may run it: no call of the hook's name with an argument, no send naming
   it or a mixin, no mixin of an argument that is no constant, no string
   naming the module (eval text). Any of those keeps the block as the
   module's (its defs its instance methods, as before). */
static int hook_always_copied(Compiler *c, int d, const char *param) {
  NodeTable *nt = (NodeTable *)c->nt;
  int memo = (int)nt_int(nt, d, "hook_copied_memo", 0);
  if (memo) return memo == 2;
  int ok = 0;
  const int *par = comp_parent_map(c);
  const char *hn = nt_str(nt, d, "name"), *leaf = hook_module_leaf(nt, par, d);
  const char *mix = !hn ? NULL : sp_streq(hn, "included") ? "include" : sp_streq(hn, "extended") ? "extend"
                  : sp_streq(hn, "prepended") ? "prepend" : NULL;
  int hb = nt_ref(nt, d, "body");
  if (leaf && mix && !lr_hook_has_super(nt, hb) && lr_hook_body_copies(nt, d, hb, param, -1)) {
    ok = 1;
    int defs = 0;
    NT_FOREACH_KIND(nt, NK_DefNode, k) {
      const char *kn = nt_str(nt, k, "name");
      const char *kl = kn && sp_streq(kn, hn) && an_is_spliced_hook_def(nt, par, k) ? hook_module_leaf(nt, par, k) : NULL;
      if (kl && sp_streq(kl, leaf)) defs++;
    }
    if (defs != 1) ok = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, k) {
      if (!ok) break;
      const char *kn = nt_str(nt, k, "name");
      if (!kn) continue;
      int ac = 0;
      const int *av = nt_call_args(nt, k, &ac);
      if (sp_streq(kn, hn)) { if (ac > 0) ok = 0; continue; }
      if (is_send_family(kn) || is_method_object_maker(kn)) {
        /* (a send naming the hook or a mixin, or handing the module over; a
           Method made of one the same, whose call runs it:
           `Opts.method(:included).call(K)`. A name it computes is no such
           firing: one that reaches the hook runs it as a call, whose
           `base.class_eval` on a run-time class is refused, and none
           reaches Module#include, which a send of a computed name answers
           with NoMethodError) */
        for (int i = 0; i < ac && ok; i++) {
          NodeKind ak = nt_kind(nt, av[i]);
          const char *sv = ak == NK_SymbolNode ? nt_str(nt, av[i], "value")
                         : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
          if (sv && (sp_streq(sv, hn) || sp_streq(sv, mix))) ok = 0;
          else if (nt_is_const_ref_kind(ak) && (!nt_str(nt, av[i], "name") || const_may_name(c, nt_str(nt, av[i], "name"), leaf)))
            ok = 0;
        }
        continue;
      }
      if (!sp_streq(kn, mix) || !call_args_may_name(c, k, leaf)) continue;
      int st = par[k], frame = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? par[st] : -1;
      if (frame < 0 || !lr_mixin_body_site(nt, k, frame) || class_def_builder(nt, frame) >= 0) ok = 0;
      else {
        int cp = class_def_path(nt, frame);
        if (cp < 0 || !nt_is_const_ref_kind(nt_kind(nt, cp))) ok = 0;
      }
    }
    NT_FOREACH_KIND(nt, NK_StringNode, k) {
      if (!ok) break;
      const char *sv = nt_str(nt, k, "content");
      if (!sv) sv = nt_str(nt, k, "unescaped");
      if (sv && strstr(sv, leaf) && string_is_eval_text(nt, par, k)) ok = 0;
    }
  }
  nt_node_set_int(nt, d, "hook_copied_memo", ok ? 2 : 1);
  return ok;
}

/* Is block b the literal block of `base.class_eval do ... end` (or
   class_exec, module_eval, module_exec), a statement of a mixin hook the
   load walk splices (an_is_spliced_hook_def) whose one parameter is base?
   The walk runs a copy of it in each mixing class's body, with that class
   for base: the hook's own block stands for no class, and its defs are
   none of the module's methods. */
static int hook_base_eval_block(Compiler *c, int b) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, b) != NK_BlockNode || nt_ref(nt, b, "parameters") >= 0) return 0;
  const int *par = comp_parent_map(c);
  int call = par[b];
  if (call < 0 || class_eval_block(nt, call) != b) return 0;
  int rv = nt_ref(nt, call, "receiver");
  int st = par[call], d = st >= 0 ? par[st] : -1;
  if (rv < 0 || nt_kind(nt, rv) != NK_LocalVariableReadNode || st < 0 || nt_kind(nt, st) != NK_StatementsNode ||
      d < 0 || !an_is_spliced_hook_def(nt, par, d))
    return 0;
  int ps = nt_ref(nt, d, "parameters"), nr = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &nr) : NULL;
  const char *pn = nr == 1 ? nt_str(nt, rq[0], "name") : NULL, *rn = nt_str(nt, rv, "name");
  return pn && rn && sp_streq(pn, rn) && hook_always_copied(c, d, pn);
}

/* What the scope walk does at node id before its children: 1 with the context
   they are walked in (*kids), where the load phase stands after it (wp->pos)
   and a builder's block (*bblk, -1 for none), or 0 where it walked them
   itself. A function of its own, done before walk_scope_in goes down, so that
   its large frame is not kept at each level of a deep tree: a chain of 4600
   calls overflowed an 8 MiB stack on Linux. */
/* `obj.define_singleton_method(:m) { |a, k: 1| ... }` -> `def obj.m(a, k: 1) ... end`, in place, and a class body's
   `define_method(:m) { |k:| ... } if c` -> `def m(k:) ... end`. Call sites bind keywords from a DefNode's parameters,
   which a define_method scope has not: it dropped them, so the body read each as nil. A body's own statement on self is
   a def by now (desugar_define_method_keywords). A block that reads a local of the code around it is no def, and is
   left as it is; so is one on a method's parameter, which no scope is made of (walk_scope_enter). */
static void dm_keywords_to_def(Compiler *c, int id, const WalkCtx *w) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *cn = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int dsm = is_define_singleton_method_name(cn);
  if (w->dead || (!dsm && !is_define_method_name(cn))) return;
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  int bp = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "parameters") : -1;
  int pn = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1, kn = 0;
  if (pn >= 0) (void)nt_arr(nt, pn, "keywords", &kn);
  int an; const int *av = nt_call_args(nt, id, &an);
  if (!kn || an != 1) return;
  const char *name = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value")
                   : nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  if (!name) return;
  if (rk == NK_SelfNode) {
    if (w->direct < 0) return;
  }
  else if (!dsm || recv_is_method_param(c, recv, w->scope) ||
           !(nt_is_const_ref_kind(rk) || nt_is_lvar_or_ivar_read_kind(rk) ||
             rk == NK_ClassVariableReadNode || rk == NK_GlobalVariableReadNode)) return;
  /* (a definer of the program's own takes the block as a block) */
  if (an_user_method_kinds(c, cn) || an_block_captures(nt, blk, 0)) return;
  char *mname = sp_xstrdup(name);
  int body = nt_ref(nt, blk, "body");
  if (dsm && recv < 0) {   /* (the name's node, which the def has no use for: the walk appends none) */
    recv = av[0];
    nt_node_reset_keep_loc(nt, recv, "SelfNode");
  }
  nt_node_reset_keep_loc(nt, id, "DefNode");
  nt_node_set_str(nt, id, "name", mname);
  nt_node_set_ref(nt, id, "receiver", dsm ? recv : -1);
  nt_node_set_ref(nt, id, "parameters", pn);
  nt_node_set_ref(nt, id, "body", body);
  method_body_next_to_return(nt, body);
  nt_rekey_scope(nt, id, blk, id);   /* the block's own variables are the def's: plain names */
  nt_node_reset(nt, blk, "NilNode");
  free(mname);
}

__attribute__((noinline)) static int walk_scope_enter(Compiler *c, int id, WalkCtx *wp, WalkCtx *kids, int *bblk) {
  WalkCtx w = *wp;
  if (id < 0 || id >= c->nt->count) return 0;
  int scope_idx = w.scope, class_id = w.cls, proc = w.proc, dead = w.dead;
  /* (the hook's own `base.class_eval` block: its copies in the mixing
     classes' bodies are the methods; this one, filed under a scope nothing
     calls, defines none of the module's) */
  if (hook_base_eval_block(c, id)) {
    file_detached(c, id, detached_scope(c), 0);
    return 0;
  }
  c->nscope[id] = scope_idx;
  c->node_cbody[id] = w.cbody;
  dm_keywords_to_def(c, id, &w);
  int refused_builder = nt_int(c->nt, id, "class_new_capture", 0) || elab_builder_kind(c, id) != EB_NONE;
  if (proc >= 0 && nt_kind(c->nt, id) == NK_CallNode &&
      (refused_builder || is_ivar_access(nt_str(c->nt, id, "name"))))
    nt_node_set_int((NodeTable *)c->nt, id, "refusal_proc", proc);
  if (dead && nt_kind(c->nt, id) == NK_CallNode) {
    const char *name = nt_str(c->nt, id, "name");
    const char *sent = call_sent_name(c->nt, id, NULL);
    if (refused_builder || is_define_method_name(name) || is_ivar_access(name) ||
        (sent && is_mixin_call(sent)))
      nt_node_set_int((NodeTable *)c->nt, id, "refusal_dead", 1);
  }
  if (nt_kind(c->nt, id) == NK_DefNode) proc = -1;
  else if (is_proc_create(c, id)) proc = id;
  NodeKind ty_k = nt_kind(c->nt, id);
  int child = scope_idx;
  int child_class = class_id, builder_class = -1;
  if (ty_k == NK_LoadNode) elab_walk_site(c, id, &w.pos);   /* a require that places its file runs it here */

  /* `class << self; def X; ...; end; end` -- treat body defs as class methods. */
  if (ty_k == NK_SingletonClassNode) {
    /* `class << self` inside a class body defines class methods on the
       enclosing class; `class << Const` (a constant naming a class/module)
       defines them on that named class instead. A singleton-class block on an
       arbitrary object (`class << obj`) has no per-object dispatch here, so
       only the resolvable receivers are special-cased; anything else falls
       through to the generic walk and is rejected loudly during codegen. */
    int target_class = class_id;
    int supported = 0, native_reopen = 0;
    int sexpr = nt_ref(c->nt, id, "expression");
    NodeKind exk = nt_kind(c->nt, sexpr);
    if (exk == NK_SelfNode) {
      supported = 1;
      /* inside an instance method, self is whichever instance runs it, and
         the body's defs are that one object's, which stand here as class
         methods no call on the object reaches: marked, and a call that
         would reach one is refused (refuse_self_singleton_calls, #11157) */
      Scope *es = scope_idx >= 0 ? &c->scopes[scope_idx] : NULL;
      if (es && es->def_node >= 0 && nt_kind(c->nt, es->def_node) == NK_DefNode && !es->is_cmethod && class_id >= 0) {
        int sb = nt_ref(c->nt, id, "body"), nsb = 0;
        const int *sbs = sb >= 0 && nt_kind(c->nt, sb) == NK_StatementsNode ? nt_arr(c->nt, sb, "body", &nsb) : NULL;
        for (int i = 0; i < nsb; i++)
          if (nt_kind(c->nt, sbs[i]) == NK_DefNode) nt_node_set_int((NodeTable *)c->nt, sbs[i], "sg_self_in_method", 1);
      }
    }
    else if (nt_is_const_ref_kind(nt_kind(c->nt, sexpr))) {
      elab_place_path(c, id, sexpr, &w.pos);   /* (the record names the class there) */
      int ci = singleton_const_class(c, sexpr, class_id);
      native_reopen = ci == -2;
      if (ci >= 0 || native_reopen) {
        target_class = ci >= 0 ? ci : -1;
        supported = 1;
      }
    }
    if (supported) {
      /* the load record still places the receiver, which this walk does
         not enter, and a body with rescue clauses, whose statements it
         does not register */
      elab_walk_rest(c, sexpr, elab_child(c, id, sexpr, &w.pos));
      int sbody = nt_ref(c->nt, id, "body");
      if (sbody >= 0) {
        nt_node_set_int((NodeTable *)c->nt, sbody, "singleton_body", 1);
        WalkCtx bw = w;
        bw.pos = elab_child(c, id, sbody, &w.pos);
        if (nt_kind(c->nt, sbody) != NK_StatementsNode) elab_walk_rest(c, sbody, bw.pos);
        /* read again at each step: the hooks its definitions call are
           spliced after them (elab_fire_after) */
        for (int k = 0;; k++) {
          int n = 0;
          const int *stmts = nt_arr(c->nt, sbody, "body", &n);
          if (k >= n) break;
          int s = stmts[k];
          const char *sty = nt_type(c->nt, s);
          if (!sty) continue;
          sclass_walk_child(c, sbody, s, &bw, target_class, 0, native_reopen ? sexpr : -1, class_id);
          if (nt_kind(c->nt, sbody) == NK_StatementsNode) elab_fire_after(c, sbody, k);
        }
        c->nscope[id] = scope_idx;
        c->nscope[sbody] = scope_idx;
      }
      return 0;
    }
    /* Unsupported receiver: fall through to the generic walk below. */
  }

  if ((ty_k == NK_ClassNode || class_def_builder(c->nt, id) >= 0) && class_superclass_missing(c, id)) {
    walk_scope_in(c, id, w);   /* the raise the header became */
    return 0;
  }
  if (nt_is_class_or_mod_kind(ty_k)) {
    int cp = nt_ref(c->nt, id, "constant_path");
    int alias = elab_header_entity(c, id, &w.pos);
    if ((ty_k == NK_ClassNode || ty_k == NK_ModuleNode) && header_reopen_raises(c, id)) {
      walk_scope_in(c, id, w);   /* the raise the header became */
      return 0;
    }
    const char *cname = cp >= 0 ? key_name(c, cp) : NULL;
    int cls_toplevel = class_id < 0 && cp >= 0 &&
                       nt_kind(c->nt, cp) == NK_ConstantReadNode;
    /* An earlier pass mangles a nested name to `Outer__Inner`: test the leaf. */
    const char *cls_leaf = cname;
    if (cname && !cls_toplevel) {
      for (const char *q = strstr(cname, "__"); q; q = strstr(q + 1, "__")) cls_leaf = q + 2;
    }
    /* `module String` reopening a builtin CLASS is CRuby's TypeError; reject
       with that message instead of colliding with the runtime's sp_<Name> C
       type (a raw C error). A lexically nested or path-qualified
       `module A::Encoding` names a fresh constant in CRuby, but the generated
       C type is the bare tail name and still collides -- refuse that loudly
       too, as unsupported rather than TypeError. */
    if (ty_k == NK_ModuleNode && cname &&
        ((is_builtin_class_name(cname) && !is_builtin_module_name(cname) && !qc_rule_nested(c, id)) ||
         (is_untabled_native_class_name(cls_leaf) && !header_qualified(c, id, cp, w.cblock)))) {
      int ln = (int)nt_int(c->nt, id, "node_line", 0);
      const char *file = c->nt->source_file ? c->nt->source_file : "source.rb";
      if (cls_toplevel)
        fprintf(stderr, "spinel: %s:%d: %s is not a module (TypeError)\n", file, ln, cname);
      else
        fprintf(stderr, "spinel: %s:%d: unsupported module name '%s': "
                        "collides with the builtin class of that name\n", file, ln, cname);
      exit(1);
    }
    /* The reverse: `class Comparable` reopens a builtin MODULE as a class,
       which CRuby refuses with a TypeError. So does `class ::Comparable`
       anywhere, and a `class Kernel` in a Class.new block, which opens no
       constant scope of its own. Any other nested or path-qualified name
       (`R::Warning`) is a fresh constant, whose generated C name carries its
       namespace, so it is a class like any other. */
    int names_root = cls_toplevel ||
                     (cp >= 0 && nt_kind(c->nt, cp) == NK_ConstantPathNode && nt_ref(c->nt, cp, "parent") < 0) ||
                     (cp >= 0 && nt_kind(c->nt, cp) == NK_ConstantReadNode && class_id >= 0 && w.cblock);
    if (nt_kind(c->nt, id) == NK_ClassNode && cname && is_builtin_module_const_name(cls_leaf) && names_root) {
      int ln = (int)nt_int(c->nt, id, "node_line", 0);
      const char *file = c->nt->source_file ? c->nt->source_file : "source.rb";
      fprintf(stderr, "spinel: %s:%d: %s is not a class (TypeError)\n", file, ln, cls_leaf);
      exit(1);
    }
    /* `class CONST` where CONST aliases an existing class reopens that class:
       the alias is the write the load record holds of the header's name in
       its owner, before it (elab_header_entity). Rewrite the AST name so
       every later pass (registration, includes) agrees. */
    if (cname && alias >= 0) {
      g_alias_header = 1;
      const char *real = resolve_alias_value(c, nt_ref(c->nt, alias, "value"));
      g_alias_header = 0;
      if (real && nt_kind(c->nt, id) == NK_ClassNode && cls_toplevel && is_builtin_module_const_name(real)) {
        int ln = (int)nt_int(c->nt, id, "node_line", 0);
        const char *file = c->nt->source_file ? c->nt->source_file : "source.rb";
        fprintf(stderr, "spinel: %s:%d: %s is not a class (TypeError)\n", file, ln, cname);
        exit(1);
      }
      if (real) {
        char buf[256]; snprintf(buf, sizeof buf, "%s", real);  /* copy: set frees cname */
        nt_set_str((NodeTable *)c->nt, cp, "name", buf);
        cname = key_name(c, cp);
        cls_leaf = cname;  /* the old leaf pointed into the freed name */
      }
    }
    if (nt_kind(c->nt, id) == NK_ClassNode && cname)
      refuse_native_class_reopen(c, id, id, cp, class_id, w.cblock, cls_leaf);
    child_class = elab_rec_open(c, id, cp, cname, NULL, class_cref(c, class_id, w.cblock));
  }
  /* `X = Class.new(S) do ... end`, `A::B = Module.new do ... end`: the class
     is made at the write, as a header's, and the block is walked with the
     class as self and definee (bclass1); its constants stay the cref's */
  else if (class_def_builder(c->nt, id) >= 0) {
    int cp = class_def_path(c->nt, id);
    elab_builder_entity(c, id, &w.pos);
    const char *bname = class_def_key(c, id);
    builder_class = elab_rec_open(c, id, cp == id ? -1 : cp, bname, NULL, class_cref(c, class_id, w.cblock));
  }
  /* `P = Struct.new(:a) do ... end`, `k = Data.define(:a)`: likewise */
  else if (class_def_record(c->nt, id) >= 0) {
    elab_builder_entity(c, id, &w.pos);
    builder_class = record_write_class(c, id, w.hdr);
  }
  else if (ty_k == NK_DefNode) {
    const char *name = nt_str(c->nt, id, "name");
    Scope *s = comp_scope_new(c, name, id);
    int new_idx = c->nscopes - 1;
    elab_def_scope(c, id, new_idx);
    { s->body = nt_ref(c->nt, id, "body"); comp_touch_scope(s->idx); }
    { s->class_id = class_id; comp_touch_scope_shape(c, s->idx); }   /* instance method of the enclosing class */
    /* `def self.foo` / `def Klass.foo`: a class (singleton) method. */
    int defrecv = nt_ref(c->nt, id, "receiver");
    if (defrecv >= 0) {
      { s->is_cmethod = 1; comp_touch_scope_shape(c, s->idx); }
      defrecv = nt_def_receiver(c->nt, defrecv);
      /* `def Klass.foo` with an explicit constant receiver (typically defined
         outside the class body, where the enclosing class_id is -1) attaches
         to that class's singleton chain rather than becoming a top-level free
         function. `def self.foo` keeps the enclosing class. */
      if (nt_is_const_ref_kind(nt_kind(c->nt, defrecv))) {
        int rci = singleton_const_class(c, defrecv, class_id);
        if (rci >= 0) { s->class_id = rci; comp_touch_scope_shape(c, s->idx); }
        else if (rci == -2) singleton_reopen_mark(c, id, defrecv, class_id);
      }
    }
    if (def_takes_forwarding(c->nt, id)) s->params_later = 1;   /* (scope_forwarding_params) */
    else collect_def_params(c, id, s);
    child = new_idx;
  }
  else if (ty_k == NK_CallNode) {
    /* `Thread.attr_accessor :x`: the reopening it means, in its place and
       walked next, or at its file's end (handle_attr_form) */
    {
      int first = handle_attr_form(c, id, w.slot ? w.pos.list : -1, w.slot - 1, w.slot && !dead, w.pos.file >= 0 ? w.pos.file : 0);
      if (first >= 0) { walk_scope_in(c, first, w); return 0; }
      if (first == -2) return 0;
    }
    /* Top-level explicit-receiver mixin on a builtin class/module
       (`String.prepend(M)`, `::Math.singleton_class.prepend(M)`), or
       bare top-level `include M` (Object.include) in any unconditionally
       loaded file: ensure the builtin ClassInfo exists before the load
       record records the statement. */
    if (w.slot && !dead && class_id < 0 && w.pos.file >= 0 && scope_idx == c->file_scope[w.pos.file] &&
        w.pos.list >= 0 && w.pos.list == prog_root_stmts(c, w.pos.file)) {
      const char *bleaf = builtin_explicit_mixin_name(c->nt, id, NULL);
      if (bleaf) {
        elab_ensure_builtin_mixin_class(c, id, bleaf);
      } else if (!w.pos.may && !w.pos.partial && !prog_load_deferred(c, w.pos.file) &&
                 toplevel_include_object_eligible(c, id)) {
        elab_ensure_builtin_mixin_class(c, id, "Object");
        nt_node_set_int((NodeTable *)c->nt, id, "toplevel_include_object", 1);
      }
    }
    /* a class-body macro the walk runs: what it defines stands in its
       place, walked from the first statement on */
    if (w.slot && class_id >= 0 && !dead) {
      int first = ct_macro_form(c, id, w.pos.list, w.slot - 1);
      if (first >= 0) { walk_scope_in(c, first, w); return 0; }
      /* and a table loop that makes no class (#10791) */
      first = ct_table_loop_form(c, id, w.pos.list, w.slot - 1);
      if (first >= 0) { walk_scope_in(c, first, w); return 0; }
    }
    /* a block the call hands to a method that drops it never runs
       (elab_block_never_runs): what it holds defines nothing, as the dead
       arm of a literal condition does not (desugar_engine_branches), so
       the walk leaves its body out */
    if (!dead && elab_block_never_runs(c, id, w.direct)) {
      int blk = nt_ref(c->nt, id, "block");
      nt_subtree_blank((NodeTable *)c->nt, nt_ref(c->nt, blk, "body"));
      nt_node_set_ref((NodeTable *)c->nt, blk, "body", -1);
    }
    /* `Klass.class_eval/module_eval { defs }` (and the bare/`self.` forms in a
       class body) reopens the class: its block body's `def` and `define_method`
       become instance methods on it, exactly like a `class Klass ... end` reopen.
       Set child_class to the target so the generic recursion below registers them
       there (and register_locals interns any ivars first assigned inside those
       methods). The walk's direct class gives the enclosing class for bare/self
       receivers. */
    {
      int ce_ci = class_eval_reopen_class(c, id, w.direct);
      if (ce_ci >= 0) child_class = ce_ci;
    }
    /* [lits].each { |v| define_method("m_#{v}") { body } } -- unroll into one
       method per element. Handled wholesale; skip the generic recursion so
       the inner define_method isn't also processed as a normal call. */
    if (class_id >= 0 && collect_dm_each_unroll(c, id, &w)) { elab_walk_rest(c, id, w.pos); return 0; }
    /* compiler_state_int/str/sa/ia :fields -- declare ivars + synthesize the
       init/dump/set methods (the metaprogramming is native, not define_method).
       Only direct class/module body statements placed in the load record
       qualify (never non-frame blocks, skipped blocks, method bodies, or
       post-elab cloned method re-walks). */
    if (w.slot && !dead && proc < 0 && w.pos.e >= 0 && w.pos.kind == EP_SPINE &&
        !w.pos.blk && !w.pos.skip && class_id >= 0 && collect_compiler_state(c, id, class_id)) {
      elab_walk_rest(c, id, w.pos);
      return 0;
    }
    /* define_method(:literal_name) { ... }: register as a method scope.
       At class scope it becomes an instance method; at top level a free
       function (class_id stays -1), matching `def`. */
    const char *dm_cn = nt_str(c->nt, id, "name");
    int dm_recv = nt_ref(c->nt, id, "receiver");
    if (is_define_method_name(dm_cn) && (scope_idx > 0 || w.direct >= 0) &&
        (dm_recv < 0 || nt_kind(c->nt, dm_recv) == NK_SelfNode)) {
      int an = nt_ref(c->nt, id, "arguments"), ac = 0;
      const int *av = an >= 0 ? nt_arr(c->nt, an, "arguments", &ac) : NULL;
      /* `&` of a Proc that desugar_define_method_proc_arg did not turn into
         the call's block (a constant, a parameter, a call's result): the
         body is a value only the run time holds */
      int bk = nt_ref(c->nt, id, "block");
      int bx = bk >= 0 && nt_kind(c->nt, bk) == NK_BlockArgumentNode ? nt_ref(c->nt, bk, "expression") : -2;
      int proc_ref = ac == 1 && bx != -2 && (bx < 0 || nt_kind(c->nt, bx) != NK_SymbolNode);
      /* so is a body held in a local and passed as the second argument in a
         class body (`reader = lambda { ... }; define_method(:a, reader)`):
         compiled as a plain proc of the body it sat in, its ivars read the
         class's slots where the defined method's read the instance's. A
         Method or UnboundMethod a call answers (`define_method(:esc,
         ERB::Escape.instance_method(:html_escape))`, Rack::Utils) is left to
         the routes that take it, as before. (In a method body the
         define_method is refused as one; see codegen's "in a method body"
         rule) */
      if (ac == 2 && bx == -2 && scope_idx == 0 && nt_kind(c->nt, av[1]) == NK_LocalVariableReadNode) proc_ref = 1;
      if (ac > 0 && (proc_ref || (nt_kind(c->nt, av[0]) != NK_SymbolNode && nt_kind(c->nt, av[0]) != NK_StringNode)) &&
          !an_user_method_reaches(c, dm_cn, scope_idx == 0 || c->scopes[scope_idx].is_cmethod)) {
        NodeTable *nt = (NodeTable *)c->nt;
        int umk_kept = umk_edit_begin(c, id);
        int ds = detached_scope(c);
        file_detached(c, nt_ref(nt, id, "block"), ds, 0);
        file_detached(c, an, ds, 0);
        nt_node_set_int(nt, id, "define_method_name", proc_ref ? 2 : 1);
        /* what the call was, for a class-body macro whose body it is
           (ct_macro_form): its name, arguments and block */
        nt_node_set_str(nt, id, "dm_name", dm_cn);
        nt_node_set_int(nt, id, "dm_args", an);
        nt_node_set_int(nt, id, "dm_block", bk);
        nt_node_set_str(nt, id, "name", "raise");
        nt_node_set_ref(nt, id, "receiver", -1);
        nt_node_set_ref(nt, id, "block", -1);
        nt_node_set_ref(nt, id, "arguments", -1);
        umk_edit_end(c, umk_kept);
        dm_cn = nt_str(nt, id, "name");
      }
    }
    int dm_is_dm  = dm_cn && sp_streq(dm_cn, "define_method") &&
                    (dm_recv < 0 || (nt_kind(c->nt, dm_recv) == NK_SelfNode &&
                                     class_id >= 0 && (scope_idx == 0 || c->scopes[scope_idx].is_cmethod) &&
                                     !an_user_method_reaches(c, "define_method", 1)));
    int dm_is_dsm = dm_cn && sp_streq(dm_cn, "define_singleton_method");
    /* define_singleton_method registers a class method on the resolved target:
       a class constant receiver, `self` in a class body, or no receiver (the
       enclosing class). An arbitrary-instance singleton has no compile-time
       class, so it is not registered (the later call rejects). */
    int dm_cmethod = dm_is_dm && w.dm_sclass, dm_cls = class_id, dm_ok = dm_is_dm;
    if (dm_is_dsm) {
      dm_cmethod = 1;
      NodeKind dsm_rk = nt_kind(c->nt, dm_recv);
      if (dm_recv < 0) dm_cls = class_id;
      else if (nt_is_const_ref_kind(dsm_rk)) {
        elab_place_path(c, id, dm_recv, &w.pos);   /* (the record names the class there) */
        dm_cls = singleton_const_class(c, dm_recv, class_id);
      }
      else if (dsm_rk == NK_SelfNode) dm_cls = class_id;
      else dm_cls = -1;
      dm_ok = dm_cls >= 0 || dm_cls == -2;
      if (dm_cls == -2) {
        singleton_reopen_mark(c, id, dm_recv, class_id);
        dm_cls = -1;
      }
      /* A const or variable receiver that is NOT a class is an object
         singleton method: still create the scope (as an instance method,
         class_id deferred to -1), so register_singleton_defs can reattach it
         to the synthesized subclass. A method's own parameter holds what its
         callers pass, never one `new` that pass traces: nothing would
         reattach the scope, and left at the top level it answers a bare call
         and `respond_to?` at main, where CRuby defines the method on the
         receiver at run time (`def self.included(base)` in a hook). */
      if (!dm_ok && dm_recv >= 0 && !recv_is_method_param(c, dm_recv, scope_idx) &&
          (dsm_rk == NK_ConstantReadNode || dsm_rk == NK_LocalVariableReadNode ||
           dsm_rk == NK_InstanceVariableReadNode || dsm_rk == NK_ClassVariableReadNode ||
           dsm_rk == NK_GlobalVariableReadNode)) {
        dm_ok = 1; dm_cmethod = 0; dm_cls = -1;
      }
    }
    /* A define_method in a method's body defines its method when that method
       runs. When nothing in the program calls the method (minitest's
       `make_my_diffs_pretty!` replaces `mu_pp` this way), the method it
       would define does not exist: registering it would answer every call
       of that name from the start, in place of the method that does. */
    /* A define_method in a branch that never runs (`if false`) defines
       nothing, so nothing is registered for it. */
    if (dead && dm_is_dm) dm_ok = 0;
    /* Nor does one whose self is an object, in a define_method's block
       (an_object_definer_missing): it is CRuby's NoMethodError. */
    if (dm_ok && dm_is_dm && an_object_definer_missing(c, id, &c->scopes[scope_idx])) dm_ok = 0;
    int dm_in_def = dm_ok && dm_is_dm && scope_idx > 0 && c->scopes[scope_idx].def_node >= 0 &&
                    nt_kind(c->nt, c->scopes[scope_idx].def_node) == NK_DefNode;
    /* A method a host can call through --ext-class (one an exported class
       answers, of a shape the thunk calls) runs though nothing in the
       program names it: its define_method stays registered as an
       --ext-entry's does (method_never_named). */
    if (dm_in_def && !ext_scope_host_callable(c, scope_idx) && method_never_named(c, c->scopes[scope_idx].name))
      dm_ok = 0;
    if (dm_ok) {
      int dm_na; const int *dm_argv = nt_call_args(c->nt, id, &dm_na);
      if (dm_na >= 1) {
        NodeKind dm_ak = nt_kind(c->nt, dm_argv[0]);
        const char *dm_mname = NULL;
        if (dm_ak == NK_SymbolNode)
          dm_mname = nt_str(c->nt, dm_argv[0], "value");
        else if (dm_ak == NK_StringNode)
          dm_mname = nt_str(c->nt, dm_argv[0], "content");
        int dm_blk = nt_ref(c->nt, id, "block");
        /* Explicit `self.define_method` bypasses desugar_define_method_keywords,
           so do not silently drop keyword parameters: leave unregistered to refuse. */
        if (dm_is_dm && dm_recv >= 0 && dm_blk >= 0) {
          int dm_pn0 = nt_ref(c->nt, dm_blk, "parameters");
          int dm_ps0 = dm_pn0 >= 0 && nt_kind(c->nt, dm_pn0) == NK_BlockParametersNode
                     ? nt_ref(c->nt, dm_pn0, "parameters") : -1;
          int dm_kn0 = 0;
          if (dm_ps0 >= 0) (void)nt_arr(c->nt, dm_ps0, "keywords", &dm_kn0);
          if (dm_kn0 > 0) dm_blk = -1;
        }
        /* (one that replaces the method it stands in, of a module's: under a name of its own, dsm_memo_form) */
        if (dm_mname && dm_is_dsm && scope_idx > 0 && dsm_memo_form(c, id, c->scopes[scope_idx].def_node, c->scopes[scope_idx].body))
          dm_mname = dsm_memo_name(dm_mname);
        if (dm_mname && dm_blk >= 0) {
          nt_rekey_scope((NodeTable *)c->nt, dm_blk, dm_blk, dm_blk);   /* the block is a method's body: its variables are the method's own, plain */
          Scope *dm_s = comp_scope_new(c, dm_mname, id);
          int dm_new_idx = c->nscopes - 1;
          elab_def_scope(c, id, dm_new_idx);
          { dm_s->body = nt_ref(c->nt, dm_blk, "body"); comp_touch_scope(dm_s->idx); }
          /* the block is a method's body from here on: its `next` is a `return` */
          method_body_next_to_return((NodeTable *)c->nt, dm_s->body);
          { dm_s->class_id = dm_cls; comp_touch_scope_shape(c, dm_s->idx); }
          { dm_s->is_cmethod = dm_cmethod; comp_touch_scope_shape(c, dm_s->idx); }
          /* the block's params are the defined method's params (e.g. the
             `&:to_s`-rewritten `{ |_spx| _spx.to_s }`'s _spx), all of
             them: a define_method that desugar_define_method_keywords
             leaves as a call (one nested in a `begin`, an `if` or an
             iterator's block, or in a method's body) keeps its rest, post,
             keyword-rest and `&block` parameters, as the def that row
             makes of a body's own statement does. A defined method takes
             its parameters with METHOD semantics, so a defaulted one is a
             real parameter with that default, and the required count is
             what a call must supply (#3752). Keyword parameters stay out:
             the call sites bind them from a DefNode's parameters, which
             this scope has not, so such a block registers its required and
             optional ones only, as before. */
          int dm_pn = nt_ref(c->nt, dm_blk, "parameters");
          int dm_ps = dm_pn >= 0 && nt_kind(c->nt, dm_pn) == NK_BlockParametersNode
                    ? nt_ref(c->nt, dm_pn, "parameters") : -1;
          int dm_rn = 0, dm_kn = 0;
          if (dm_ps >= 0) {
            (void)nt_arr(c->nt, dm_ps, "requireds", &dm_rn);
            (void)nt_arr(c->nt, dm_ps, "keywords", &dm_kn);
          }
          if (dm_kn == 0) collect_def_params(c, dm_pn, dm_s);
          else collect_positional_params(c, dm_ps, dm_s);
          dm_s->nrequired = dm_rn;
          scope_env_link(c, dm_s, scope_idx, dm_blk);
          child = dm_new_idx;
        }
      }
    }
  }
  else if (nt_is_cond_kind(ty_k) && w.slot &&
           (w.direct >= 0 || (prog_is_top_scope(c, &c->scopes[scope_idx]) && class_id < 0)) &&
           !dead && nt_int(c->nt, id, "defer_md_guard", 0)) {
    int first = elab_fold_md_guard(c, id, w.pos.list, w.slot - 1, w.direct);
    if (first >= 0) { walk_scope_in(c, first, w); return 0; }
  }

  WalkCtx cw = { .scope = child, .cls = child_class, .proc = proc, .dead = dead,
                 .cbody = w.cbody, .direct = w.direct, .hdr = w.hdr,
                 .bclass1 = builder_class + 1 };
  *bblk = ty_k == NK_CallNode && w.bclass1 ? nt_ref(c->nt, id, "block") : -1;
  int hc = nt_is_class_or_mod_kind(ty_k) ? elab_header_class(c, id, NULL, NULL) : -1;
  if (hc >= 0) cw.hdr = hc;
  if (child_class >= 0) cw.cbody = child_class;
  /* a header opens a constant scope, unless it is a block rewritten to one */
  cw.cblock = nt_is_class_or_mod_kind(ty_k) ? nt_int(c->nt, id, "block_made_body", 0) != 0 : w.cblock;
  /* direct is the class whose body we are *directly* in (where `self` is the
     class). A method/block scope is entered exactly when `child` was
     reassigned (DefNode/define_method/block); there `self` is no longer the class,
     so clear it. ClassNode/ModuleNode leave child == scope_idx. */
  if (child != scope_idx) cw.direct = -1;
  else if (child_class >= 0) cw.direct = child_class;
  wp->pos = w.pos;
  *kids = cw;
  return 1;
}

static void walk_scope_in(Compiler *c, int id, WalkCtx w) {
  WalkCtx cw;
  int bblk;
  if (!walk_scope_enter(c, id, &w, &cw, &bblk)) return;
  int dead = w.dead;
  int pred = -1, then_body = -1, else_body = -1;
  NodeKind kind = nt_kind(c->nt, id);
  if (nt_is_cond_kind(kind)) {
    pred = nt_pred_const(c->nt, nt_ref(c->nt, id, "predicate"));
    if (pred >= 0 && kind == NK_UnlessNode) pred = !pred;
    then_body = nt_ref(c->nt, id, "statements");
    else_body = nt_ref(c->nt, id, kind == NK_UnlessNode ? "else_clause" : "subsequent");
  }
  else if (kind == NK_RescueNode) {   /* a clause that never runs, as a branch that never does (prog_rescue_runs) */
    pred = prog_rescue_runs(c->nt, id);
    then_body = nt_ref(c->nt, id, "statements");
  }
  /* the parts in the order they run: the refs, the arrays, then the refs
     that run after them, a case's else and a begin's ensure (elab_ref_last),
     each where the load phase stands there (elab_child) */
  int nr = nt_num_refs(c->nt, id), na = nt_num_arrs(c->nt, id);
  for (int pass = 0; pass < 3; pass++) {
    for (int i = 0; pass != 1 && i < nr; i++) {
      int r = nt_ref_at(c->nt, id, i);
      if (r < 0 || elab_ref_last(c->nt, id, r) != (pass == 2)) continue;
      WalkCtx rw = cw;
      rw.dead = dead || (pred == 0 && r == then_body) || (pred == 1 && r == else_body);
      rw.pos = elab_child(c, id, r, &w.pos);
      if (r == bblk) { rw.cls = rw.cbody = rw.direct = w.bclass1 - 1; rw.cblock = 1; }
      walk_child(c, r, rw);
    }
    for (int i = 0; pass == 1 && i < na; i++) {
      /* read again at each step: a form splices into the array, and the
         statements it puts at j + 1.. are the ones reached next */
      for (int j = 0;; j++) {
        int n = 0;
        const int *ids = nt_arr_at(c->nt, id, i, &n);
        if (j >= n) break;
        int ch = ids[j];
        if (ch < 0) continue;
        WalkCtx aw = cw;
        aw.pos = elab_child(c, id, ch, &w.pos);
        aw.slot = kind == NK_StatementsNode ? j + 1 : 0;
        walk_child(c, ch, aw);
        /* the hooks its definitions call stand next in the list */
        if (kind == NK_StatementsNode) elab_fire_after(c, id, j);
      }
    }
  }
}

/* A walk of `id` from outside any class body */
void walk_scope(Compiler *c, int id, int scope_idx, int class_id) {
  walk_scope_in(c, id, (WalkCtx){ .scope = scope_idx, .cls = class_id, .proc = -1, .cbody = -1, .direct = -1, .hdr = -1, .pos = { .e = -1 } });
}

/* Statement k of a file's top level, entered by the load record's walk at
   pos (analyze_elab.c): in the file's scope, outside any class body */
void walk_scope_stmt(Compiler *c, int stmt, int k, int scope_idx, ElabPos pos) {
  walk_child(c, stmt, (WalkCtx){ .scope = scope_idx, .cls = -1, .proc = -1, .cbody = -1, .direct = -1, .hdr = -1, .pos = pos, .slot = k + 1 });
}

static void mf_mark(Compiler *c, int mi) {
  { c->scopes[mi].is_cmethod = 1; comp_touch_scope_shape(c, c->scopes[mi].idx); }
  c->scopes[mi].is_module_function = 1;
}

/* Length of the base name of a conditional def's arm (`m#__cond2` -> 1),
   or -1 when `nm` is not an arm. desugar_conditional_defs names them. */
int mf_arm_base_len(const char *nm) {
  const char *p = nm ? strstr(nm, "#__cond") : NULL;
  return p ? (int)(p - nm) : -1;
}

/* Is `s` a bare `name` call (no receiver, no arguments)? */
static int mf_bare_call(const NodeTable *nt, int s, const char *name) {
  if (nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, s, "name");
  return nm && sp_streq(nm, name) && nt_ref(nt, s, "arguments") < 0;
}

/* Is def `d` an arm of `base` (its first `len` bytes)? */
static int mf_arm_of(const NodeTable *nt, int d, const char *base, int len) {
  if (nt_kind(nt, d) != NK_DefNode || nt_ref(nt, d, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, d, "name");
  return mf_arm_base_len(nm) == len && !strncmp(nm, base, (size_t)len);
}

/* The branch after `node` in an if/elsif/else or unless/else chain. */
static int mf_next_branch(const NodeTable *nt, int node) {
  NodeKind k = nt_kind(nt, node);
  if (k == NK_IfNode) return nt_ref(nt, node, "subsequent");
  if (k == NK_UnlessNode) return nt_ref(nt, node, "else_clause");
  return -1;
}

/* Does code at `node` call `__callee__`? An arm's would answer its
   `m#__condN`, so such arms stay refused. */
static int mf_uses_callee(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  const char *nm = nt_kind(nt, node) == NK_CallNode ? nt_str(nt, node, "name") : NULL;
  if (nm && sp_streq(nm, "__callee__")) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (mf_uses_callee(nt, _ch)) return 1; }
  return 0;
}

/* Does no arm of `base` in the chain at `node` use __callee__? */
static int mf_chain_ok(const NodeTable *nt, int node, const char *base, int len) {
  for (; node >= 0; node = mf_next_branch(nt, node)) {
    int st = nt_ref(nt, node, "statements"), n = 0;
    const int *b = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (mf_arm_of(nt, b[i], base, len) && mf_uses_callee(nt, b[i])) return 0;
  }
  return 1;
}

/* The module ModuleNode `dn` opens, or -1. */
static int mf_module_of(Compiler *c, int dn) {
  int k = comp_class_of_def(c, dn);
  if (k >= 0) return k;
  /* a ModuleNode names its module through constant_path, not a "name" */
  int ci = elab_header_class(c, dn, NULL, NULL);
  return ci >= 0 ? ci : -1;
}

/* Does module body code at `node` (not the defs, classes and modules in
   it) do what the arms' marking does not follow: change a visibility,
   alias, undef or define a method (an accessor, or a def of `base`, its
   first `len` bytes, nested in other code), reach or list one by name, or
   call `base` at all? */
static int mf_body_blocks(const NodeTable *nt, int node, const char *base, int len) {
  static const char *const names[] = { "public", "private", "protected", "private_class_method",
    "public_class_method", "alias_method", "remove_method", "undef_method", "define_method",
    "send", "__send__", "public_send", "instance_eval", "class_eval", "module_eval",
    "method", "instance_method", "respond_to?", "methods", "singleton_methods",
    "public_methods", "instance_methods", "public_instance_methods", "method_defined?",
    "public_method_defined?", "private_method_defined?", "attr", "attr_reader", "attr_writer",
    "attr_accessor", NULL };
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) {
    const char *dn = nt_ref(nt, node, "receiver") < 0 ? nt_str(nt, node, "name") : NULL;
    return dn && (int)strlen(dn) == len && !strncmp(dn, base, (size_t)len);
  }
  if (nt_is_module_body_kind(k)) return 0;
  if (k == NK_AliasMethodNode || k == NK_UndefNode) return 1;
  const char *nm = k == NK_CallNode ? nt_str(nt, node, "name") : NULL;
  for (int i = 0; nm && names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  if (nm && (int)strlen(nm) == len && !strncmp(nm, base, (size_t)len)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (mf_body_blocks(nt, _ch, base, len)) return 1; }
  return 0;
}

/* mf_body_blocks over the statements of every body of module `ci`,
   reopenings included. A def that is itself a body statement is the
   method as written (the dispatcher among them), not one to block on. */
static int mf_module_blocks(Compiler *c, int ci, const char *base, int len) {
  const NodeTable *nt = c->nt;
  for (int dn = 0; dn < nt->count; dn++) {
    if (!class_def_is_module(nt, dn) || mf_module_of(c, dn) != ci) continue;
    int body = class_def_body(nt, dn), n = 0;
    const int *b = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, b[i]) != NK_DefNode && mf_body_blocks(nt, b[i], base, len)) return 1;
  }
  return 0;
}

/* A def chosen under a run-time condition is lowered to a dispatcher `m`
   and arms `m#__cond1`, `m#__cond2`, ... that stay inside the `if`. When
   body statement `node` is an if/else chain module_function covers and
   every branch defines `m`, mark its arms (`only`: just those of that
   name) so `M.m` reaches them, unless the module's body code could change
   the answer (mf_body_blocks). Other shapes stay refused, as before. */
static void mf_mark_cond_arms(Compiler *c, int ci, int node, const char *only) {
  const NodeTable *nt = c->nt;
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (!nt_is_cond_kind(k)) return;
  int st = nt_ref(nt, node, "statements"), n = 0;
  const int *b = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    const char *nm = nt_kind(nt, b[i]) == NK_DefNode ? nt_str(nt, b[i], "name") : NULL;
    int len = mf_arm_base_len(nm);
    if (len < 0 || !mf_arm_of(nt, b[i], nm, len)) continue;
    if (only && ((int)strlen(only) != len || strncmp(nm, only, (size_t)len))) continue;
    /* (a chain with no else, or a branch with no arm, may run none: the
       dispatcher's NoMethodError then names the module it ran on) */
    if (!mf_chain_ok(nt, node, nm, len) || mf_module_blocks(c, ci, nm, len)) continue;
    for (int br = node; br >= 0; br = mf_next_branch(nt, br)) {
      int bs = nt_ref(nt, br, "statements"), bn = 0;
      const int *bb = bs >= 0 ? nt_arr(nt, bs, "body", &bn) : NULL;
      for (int j = 0; j < bn; j++) {
        if (!mf_arm_of(nt, bb[j], nm, len)) continue;
        for (int mi = 0; mi < c->nscopes; mi++)
          if (c->scopes[mi].def_node == bb[j] && c->scopes[mi].class_id == ci) mf_mark(c, mi);
      }
    }
  }
}

/* A `module_function` call of module `ci`'s body: 1 when `s` is one. Given
   names (`module_function :m1, :m2`), it also marks the arms of theirs in
   `prev`, the `nprev` body statements before the call. The methods the call
   copies to the module are the record's copies (mf_copy_entries). */
static int mf_call_apply(Compiler *c, int ci, int s, const int *prev, int nprev) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, s, "name");
  if (!nm || !sp_streq(nm, "module_function")) return 0;
  int an = 0;
  int anode = nt_ref(nt, s, "arguments");
  const int *aargs = anode >= 0 ? nt_arr(nt, anode, "arguments", &an) : NULL;
  for (int ai = 0; ai < an; ai++) {
    NodeKind ak = nt_kind(nt, aargs[ai]);
    const char *aval = NULL;
    if (ak == NK_SymbolNode) aval = nt_str(nt, aargs[ai], "value");
    else if (ak == NK_DefNode && nt_ref(nt, aargs[ai], "receiver") < 0)
      aval = nt_str(nt, aargs[ai], "name");
    if (!aval) continue;
    for (int pi = 0; pi < nprev; pi++) mf_mark_cond_arms(c, ci, prev[pi], aval);
  }
  return 1;
}

static void mf_copy_entries(Compiler *c);

/* Mark a module's module functions as class-level (is_cmethod=1, no self
   param). This lets them be called as bare functions when their module is
   included at the top level. The record's copies name them (mf_copy_entries);
   what it does not hold is the arms of a conditional def, which this reads
   from the tree. (`extend self` is an extend of the module on itself, which
   the record holds and register_extends copies, not a module function.) */
void register_module_functions(Compiler *c) {
  const NodeTable *nt = c->nt;
  mf_copy_entries(c);
  /* Every module BODY, not just the one recorded as the module's def_node: a
     module reopened in a second file (a gem's version.rb naming the module,
     then its main file) keeps the first body as def_node, so the reopen's
     `module_function` was never seen and its methods stayed instance-level --
     `M.helper(x)` then had no callee and refused to compile (#3969). */
  for (int dn = 0; dn < nt->count; dn++) {
    if (!class_def_is_module(nt, dn)) continue;
    int ci = mf_module_of(c, dn);
    if (ci < 0) continue;
    int body = class_def_body(nt, dn);
    if (body < 0) continue;
    int bn = 0;
    const int *stmts = nt_arr(nt, body, "body", &bn);
    int arms_mf = 0;
    for (int k = 0; k < bn; k++) {
      int s = stmts[k];
      const char *sty = nt_type(nt, s);
      if (!sty) continue;
      /* arms take only a bare module_function of this body, earlier */
      if (mf_bare_call(nt, s, "module_function")) arms_mf = 1;
      if (mf_call_apply(c, ci, s, stmts, k)) continue;
      if (arms_mf) mf_mark_cond_arms(c, ci, s, NULL);
    }
  }
}

/* Only complete names can be looked up in C-string method tables.
   A literal with an embedded NUL must retain its Ruby byte length. */
const char *vis_arg_name(const NodeTable *nt, int arg) {
  NodeKind ak = nt_kind(nt, arg);
  const char *key;
  if (ak == NK_SymbolNode) key = "value";
  else if (ak == NK_StringNode) key = nt_str(nt, arg, "content") ? "content" : "unescaped";
  else return NULL;
  const char *s = nt_str(nt, arg, key);
  return s && nt_str_len(nt, arg, key) == strlen(s) ? s : NULL;
}

static int vis_order_cmp(const void *a, const void *b) {
  const long long *x = a, *y = b;
  return x[0] < y[0] ? -1 : x[0] > y[0];
}

/* Each class side's method visibility, from the load record: the
   visibility each name has as the load phase ends (elab_class_surface), in
   the order the names first get one, which the reflection lists keep. */
void register_method_visibility(Compiler *c) {
  for (int ci = 0; ci < c->nclasses; ci++)
    for (int sg = 0; sg < 2; sg++) {
      int n = 0, k = 0;
      const ElabSurface *v = elab_class_surface(c, ci, sg, &n);
      long long (*at)[2] = n ? sp_xmalloc(sizeof *at * (size_t)n) : NULL;
      for (int i = 0; i < n; i++)
        if (v[i].vis >= 0) { at[k][0] = elab_sort_key(c, v[i].first); at[k][1] = i; k++; }
      if (k > 1) qsort(at, (size_t)k, sizeof *at, vis_order_cmp);
      for (int i = 0; i < k; i++) {
        const ElabSurface *e = &v[at[i][1]];
        if (sg) comp_cmethod_vis_set(&c->classes[ci], e->name, e->vis);
        else comp_method_vis_set(&c->classes[ci], e->name, e->vis);
      }
      free(at);
    }
}

void register_locals(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* (an ivar of a block an instance_eval/exec runs on a receiver of its own
     is that receiver's, which infer_ivar_types interns once its class is
     known, holder_ivar_side: the structure's rebound marks) */
  const unsigned char *rb = ie_rebound_marks(c);
  int any_dead_locals = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE) continue;
    if (nt_is_lvar_kind(k)) {
      const char *nm = nt_str(nt, id, "name");
      if (nm) {
        LocalVar *lv = scope_local_intern(comp_scope_of(c, id), nm);
        if (k == NK_LocalVariableOrWriteNode) lv->or_written = 1;
      }
    }
    const char *dl = nt_str(nt, id, "dead_locals");
    if (dl && *dl) {
      any_dead_locals = 1;
      Scope *ds = comp_scope_of(c, id);
      for (const char *p = dl; *p; ) {
        const char *comma = strchr(p, ',');
        size_t len = comma ? (size_t)(comma - p) : strlen(p);
        if (len > 0) {
          char sbuf[256];
          char *nm = len < sizeof sbuf ? sbuf : sp_xmalloc(len + 1);
          if (nm) {
            memcpy(nm, p, len);
            nm[len] = '\0';
            scope_local_intern(ds, nm);
            if (nm != sbuf) free(nm);
          }
        }
        p = comma ? comma + 1 : p + len;
      }
    }
    if (k == NK_InstanceVariableWriteNode ||
        k == NK_InstanceVariableReadNode ||
        k == NK_InstanceVariableOperatorWriteNode ||
        /* `@x ||= v` always writes on its first run (the ivar starts nil),
           so it defines the ivar as a plain write does: `@c ||= nil` alone
           left the class no slot, and instance_variables, inspect and
           instance_variable_defined? never saw @c. (`@x &&= v` writes only
           a truthy ivar, which some other write made.) */
        k == NK_InstanceVariableOrWriteNode ||
        /* the multi-assign target form (`@a, @b = ...`) also defines the ivar,
           so it must be interned for the struct field (#3273). */
        k == NK_InstanceVariableTargetNode) {
      const char *nm = nt_str(nt, id, "name");
      Scope *s = comp_scope_of(c, id);
      if (nm && s->class_id >= 0 && !(id < c->ie_map.cap && (rb[id] & IE_RB_OWN)))
        comp_ivar_intern(&c->classes[s->class_id], nm, s->is_cmethod ? IVS_CLASS : IVS_INST);
    }
  }
  /* A local written ONLY inside a pruned constant-guard branch has value `nil`
     on every execution; pinning it to TY_NIL now lets enclosing arrays and
     constants see its real type from pass 1 instead of narrowing around
     TY_UNKNOWN and colliding after an_phase_late_widen. Locals with any live
     write or parameter binding stay untouched (zero widening). */
  if (any_dead_locals && c->nscopes > 0) {
    int *off = sp_xmalloc(sizeof(int) * (size_t)c->nscopes);
    int total = 0;
    if (off) {
      for (int s = 0; s < c->nscopes; s++) { off[s] = total; total += c->scopes[s].nlocals; }
      unsigned char *live_w = total > 0 ? sp_xcalloc((size_t)total, 1) : NULL;
      if (live_w) {
        for (int id = 0; id < nt->count; id++) {
          NodeKind k = nt_kind(nt, id);
          if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
              k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
              k == NK_LocalVariableAndWriteNode || k == NK_RequiredParameterNode ||
              k == NK_OptionalParameterNode || k == NK_RestParameterNode ||
              k == NK_BlockParameterNode || k == NK_KeywordRestParameterNode ||
              k == NK_RequiredKeywordParameterNode || k == NK_OptionalKeywordParameterNode) {
            const char *nm = nt_str(nt, id, "name");
            Scope *sc = comp_scope_of(c, id);
            LocalVar *lv = nm && sc ? scope_local(sc, nm) : NULL;
            if (lv) {
              int si = (int)(sc - c->scopes), li = (int)(lv - sc->locals);
              if (si >= 0 && si < c->nscopes && li >= 0 && li < sc->nlocals) live_w[off[si] + li] = 1;
            }
          }
        }
        for (int id = 0; id < nt->count; id++) {
          const char *dl = nt_str(nt, id, "dead_locals");
          if (!dl || !*dl) continue;
          Scope *ds = comp_scope_of(c, id);
          int si = ds ? (int)(ds - c->scopes) : -1;
          if (si < 0 || si >= c->nscopes) continue;
          for (const char *p = dl; *p; ) {
            const char *comma = strchr(p, ',');
            size_t len = comma ? (size_t)(comma - p) : strlen(p);
            if (len > 0) {
              char sbuf[256];
              char *nm = len < sizeof sbuf ? sbuf : sp_xmalloc(len + 1);
              if (nm) {
                memcpy(nm, p, len); nm[len] = '\0';
                LocalVar *lv = scope_local(ds, nm);
                if (lv && !lv->is_param && lv->type == TY_UNKNOWN) {
                  int li = (int)(lv - ds->locals);
                  if (li >= 0 && li < ds->nlocals && !live_w[off[si] + li]) lv_set_type(lv, TY_NIL);
                }
                if (nm != sbuf) free(nm);
              }
            }
            p = comma ? comma + 1 : p + len;
          }
        }
        free(live_w);
      }
      free(off);
    }
  }
  /* Parameters are bound on entry, so their `||=` never sees the slot
     unassigned. A definite write elsewhere does not settle it: it may come
     after the `||=`, or in a branch not taken. */
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    for (int li = 0; li < s->nlocals; li++) {
      LocalVar *lv = &s->locals[li];
      lv->or_written = lv->or_written && !lv->is_param && !lv->is_block_param;
    }
  }
}

/* `Const = Struct.new(:a, :b)` / `Const = Data.define(:a, :b)` defines a
   class named Const whose positional members are attr_accessors. Register
   it as a class with one ivar + reader + writer per member. */
int is_c_ident(const char *s);

/* The class definition readers below take a definition node: a class's
   def_node, or a node a pass found by walking the tree. They answer from the
   node table alone, so the passes ahead of the scope walk, which have no
   record yet, ask them too. A definition form that is not a ClassNode or
   ModuleNode joins here, in one place per fact. */

/* The node kinds a definition can be, in the order a pass that iterates
   every definition takes them: kind by kind (NT_FOREACH_KIND over each,
   its ids ascending), the class headers, the module headers, then the
   constant and constant path writes a builder's class may be
   (class_def_builder). A loop
   over them asks each node the fact it needs (class_def_opens_frame,
   class_def_opens_cref, class_def_is_class, class_def_is_module). *n
   receives the count. */
const NodeKind *class_def_kinds(int *n) {
  static const NodeKind kinds[] = { NK_ClassNode, NK_ModuleNode, NK_ConstantWriteNode, NK_ConstantPathWriteNode };
  *n = (int)(sizeof kinds / sizeof kinds[0]);
  return kinds;
}

/* ...of those, the kinds a module's definition can be (the kinds whose
   node class_def_is_module can answer yes: a module header, a Module.new
   builder's constant or path write): a loop that looks for modules only
   takes these, and asks each node class_def_is_module still, so it does
   not meet every class of the program per question. */
const NodeKind *class_def_module_kinds(int *n) {
  static const NodeKind kinds[] = { NK_ModuleNode, NK_ConstantWriteNode, NK_ConstantPathWriteNode };
  *n = (int)(sizeof kinds / sizeof kinds[0]);
  return kinds;
}

/* The key of constant read `read`. While the walk runs, a read of a class
   the program nests under a name it collides on has no key yet
   (qualify_colliding_reads keys it after the walk): the record answers
   which class the read names (elab_class_ref_at), and a program class's
   name is the key. */
static Compiler *g_read_key_c;
void scope_read_keys_from(Compiler *c) { g_read_key_c = c; }
static const char *read_key_name(const NodeTable *nt, int read) {
  if (g_read_key_c && qualify_reads_pending()) {
    int core = -1, ci = elab_class_ref_at(g_read_key_c, read, &core);
    if (ci >= 0 && core < 0) return g_read_key_c->classes[ci].name;
  }
  return nt_key_name(nt, read);
}
/* The Class.new or Module.new call a constant write holds as its value
   (`X = Class.new(S) do ... end`, `A::B = Module.new do ... end`), the
   write being the class's definition: the call, -1 for any other node. Its
   block is the class's body and its first argument the superclass; the
   block opens a frame (self and definee are the class) but no cref. A path
   write defines its class only where mark_path_builders marked it, under a
   namespace the program defines before it; any other path write stays a
   value. */
static int builder_call_of(const NodeTable *nt, int def_node, int *module) {
  int val = nt_ref(nt, def_node, "value"), recv = val >= 0 ? nt_ref(nt, val, "receiver") : -1;
  if (recv < 0 || nt_kind(nt, val) != NK_CallNode || nt_kind(nt, recv) != NK_ConstantReadNode) return -1;
  const char *mn = nt_str(nt, val, "name");
  int blk = nt_ref(nt, val, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  const char *raw = nt_key_name(nt, recv);
  if (!is_module_new(raw, mn) && !is_class_new(raw, mn)) return -1;
  const char *rn = read_key_name(nt, recv);
  *module = is_module_new(rn, mn);
  if (!*module && !is_class_new(rn, mn)) return -1;
  if (nt_kind(nt, def_node) == NK_ConstantPathWriteNode && !nt_str(nt, def_node, "ns_defined_before")) return -1;
  return val;
}
/* The builder call of a constant or constant path write (-1: none), and in
   *module whether it is Module.new. The loops over class_def_kinds ask
   every such write, per question, so the answer is found once per write
   while the table holds (NtBuilders); -1 for any other node. */
static int builder_call(const NodeTable *nt, int def_node, int *module) {
  *module = 0;
  NodeKind k = def_node >= 0 ? nt_kind(nt, def_node) : NK_NONE;
  if (k != NK_ConstantWriteNode && k != NK_ConstantPathWriteNode) return -1;
  NodeTable *m = (NodeTable *)nt;   /* the index is the table's own */
  struct NtBuilders *b = m->builders;
  if (!b) b = m->builders = sp_xcalloc(1, sizeof *b);
  if (b->ver != nt->version || b->edits != (unsigned long)nt->edits || b->cnt != nt->count) {
    if (nt->count > b->cap) {
      int cap = b->cap > 0 ? b->cap : 1024;
      while (cap < nt->count) cap *= 2;
      int *call = sp_xrealloc(b->call, sizeof(int) * (size_t)cap);
      unsigned char *mod = call ? sp_xrealloc(b->module, (size_t)cap) : NULL;
      unsigned *st = mod ? sp_xrealloc(b->stamp, sizeof(unsigned) * (size_t)cap) : NULL;
      b->call = call; b->module = mod; b->stamp = st;
      memset(b->stamp + b->cap, 0, sizeof(unsigned) * (size_t)(cap - b->cap));
      b->cap = cap;
    }
    if (++b->cur == 0) { memset(b->stamp, 0, sizeof(unsigned) * (size_t)b->cap); b->cur = 1; }
    b->ver = nt->version; b->edits = (unsigned long)nt->edits; b->cnt = nt->count;
  }
  if (b->stamp[def_node] != b->cur) {
    int is_mod = 0;
    b->call[def_node] = builder_call_of(nt, def_node, &is_mod);
    b->module[def_node] = (unsigned char)(b->call[def_node] >= 0 && is_mod);
    b->stamp[def_node] = b->cur;
  }
  *module = b->module[def_node];
  return b->call[def_node];
}
int class_eval_block(const NodeTable *nt, int call) {
  if (nt_kind(nt, call) != NK_CallNode || !nt_name_has(nt, call, BN_CLASS_EVAL_FAMILY) || nt_ref(nt, call, "arguments") >= 0) return -1;
  int blk = nt_ref(nt, call, "block");
  return blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? blk : -1;
}
int class_def_builder(const NodeTable *nt, int def_node) {
  int module;
  return builder_call(nt, def_node, &module);
}

/* The constant node a definition writes: a header's path, a builder's
   write itself (`X = Class.new`) or its path target (`A::B = Class.new`) */
int class_def_path(const NodeTable *nt, int def_node) {
  /* (a record's path write, `A::B = Struct.new(:a)`: its target, as a builder's) */
  if (nt_kind(nt, def_node) == NK_ConstantPathWriteNode && class_def_is_record_call(nt, nt_ref(nt, def_node, "value")))
    return nt_ref(nt, def_node, "target");
  if (class_def_builder(nt, def_node) < 0) return nt_ref(nt, def_node, "constant_path");
  return nt_kind(nt, def_node) == NK_ConstantPathWriteNode ? nt_ref(nt, def_node, "target") : def_node;
}

/* A mixin statement: a receiverless `include` or `prepend` call st. Its
   argument count (the arguments in *av), -1 for any other node; *prepend
   says which of the two it is. (The record's lr_call reads the wider
   forms, with a receiver or through send, by lr_mix_kind.) */
int mixin_stmt_args(const NodeTable *nt, int st, int *prepend, const int **av) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0) return -1;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || (!is_include_name(nm) && !is_prepend_name(nm))) return -1;
  int a = nt_ref(nt, st, "arguments"), an = 0;
  *prepend = is_prepend_name(nm);
  *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
  return *av ? an : 0;
}

/* The constant name a definition writes: its path's last name (a header's
   C spelling, which elab_prov_apply may have set as qc_name); NULL for none. */
const char *class_def_name(const NodeTable *nt, int def_node) {
  int cp = class_def_path(nt, def_node);
  return cp >= 0 ? nt_key_name(nt, cp) : NULL;
}

/* ...when the definition writes it as a plain constant (`class X`,
   `X = Class.new`), not under a path (`class A::X`, `A::X = Class.new`):
   NULL otherwise. */
const char *class_def_bare_name(const NodeTable *nt, int def_node) {
  int cp = class_def_path(nt, def_node);
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NONE;
  return k == NK_ConstantReadNode || k == NK_ConstantWriteNode ? nt_key_name(nt, cp) : NULL;
}

/* See analyze.h. */
const char *class_def_key(const Compiler *c, int def_node) {
  return class_def_name(c->nt, def_node);
}
const char *class_def_bare_key(const Compiler *c, int def_node) {
  return class_def_bare_name(c->nt, def_node);
}

/* The body a definition's statements go in, set by a pass that rebuilds
   it (a statement placed first, an accessor added): a header's "body", a
   builder's block's. The write half of class_def_body. */
void class_def_set_body(NodeTable *nt, int def_node, int body) {
  int b = class_def_builder(nt, def_node);
  if (b >= 0) nt_node_set_ref(nt, nt_ref(nt, b, "block"), "body", body);
  else nt_node_set_ref(nt, def_node, "body", body);
}

/* Is `val` the call `Struct.new(...)` / `Data.define(...)`, the call that
   makes a record class? It takes a call node, not a definition node. It
   reads the node shape (a call on a plain constant) and asks
   is_record_class_builder for the names; the sites ask it of a write's
   value, a receiver, a superclass, or a call they walked to. */
int class_def_is_record_call(const NodeTable *nt, int val) {
  if (val < 0 || nt_kind(nt, val) != NK_CallNode) return 0;
  const char *mn = nt_str(nt, val, "name");
  int vr = nt_ref(nt, val, "receiver");
  if (vr < 0 || nt_kind(nt, vr) != NK_ConstantReadNode || !is_record_class_builder(nt_key_name(nt, vr), mn)) return 0;
  return is_record_class_builder(read_key_name(nt, vr), mn);
}

/* The `Struct.new(...)` / `Data.define(...)` call a constant or local write
   holds: the write is the definition of a record class (`P = Struct.new(:a)`,
   `k = Data.define(:a) do ... end`). -1 for any other node. */
int class_def_record(const NodeTable *nt, int def_node) {
  NodeKind k = def_node >= 0 ? nt_kind(nt, def_node) : NK_NONE;
  int v = k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode || k == NK_ConstantPathWriteNode ? nt_ref(nt, def_node, "value") : -1;
  return class_def_is_record_call(nt, v) ? v : -1;
}

/* Is the record call `call` (class_def_is_record_call) `Data.define(...)`,
   whose class is a Data class? The node's answer, there from the parse on:
   ClassInfo.is_data is set only once the walk is done (register_structs). */
int class_def_record_is_data(const NodeTable *nt, int call) {
  int vr = class_def_is_record_call(nt, call) ? nt_ref(nt, call, "receiver") : -1;
  return vr >= 0 && is_data_class_builder(nt_str(nt, vr, "name"), nt_str(nt, call, "name"));
}

/* The class body a definition node carries: a ClassNode's or ModuleNode's
   own, or the block of `Name = Struct.new(...) do ... end` (and
   Data.define) or of a class builder's write, the class's def_node.
   Reading "body" off that write found nothing, so an `include` / `extend` /
   `prepend` in the block was dropped. -1 when there is none. */
int class_def_body(const NodeTable *nt, int def_node) {
  if (def_node < 0) return -1;
  NodeKind k = nt_kind(nt, def_node);
  if (k != NK_ConstantWriteNode && k != NK_LocalVariableWriteNode && k != NK_ConstantPathWriteNode)
    return nt_ref(nt, def_node, "body");
  int val = nt_ref(nt, def_node, "value");
  if (class_def_builder(nt, def_node) < 0 && !class_def_is_record_call(nt, val)) return -1;
  int blk = nt_ref(nt, val, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  int bb = nt_ref(nt, blk, "body");
  return bb >= 0 && nt_kind(nt, bb) == NK_StatementsNode ? bb : -1;
}

/* The superclass reference a definition node carries: a ClassNode's `< S`,
   a class builder's first argument; -1 for a module, a Struct write or
   none. */
int class_def_super(const NodeTable *nt, int def_node) {
  if (def_node < 0) return -1;
  NodeKind k = nt_kind(nt, def_node);
  if (k == NK_ClassNode) return nt_ref(nt, def_node, "superclass");
  if (k == NK_ModuleNode) return -1;
  int b = class_def_builder(nt, def_node);
  if (b < 0) return nt_ref(nt, def_node, "superclass");
  int ac; const int *av = nt_call_args(nt, b, &ac);
  return class_def_is_class(nt, def_node) && ac >= 1 ? av[0] : -1;
}

/* Was this definition written as a module (`module M`, `M = Module.new`)? */
int class_def_is_module(const NodeTable *nt, int def_node) {
  if (def_node < 0) return 0;
  NodeKind k = nt_kind(nt, def_node);
  if (k == NK_ModuleNode) return 1;
  if (k == NK_ClassNode) return 0;
  int module;
  return builder_call(nt, def_node, &module) >= 0 ? module : 0;
}

/* Was this definition written as a class (`class X`, `X = Class.new`): not
   a module, a Struct or Data write, or none? */
int class_def_is_class(const NodeTable *nt, int def_node) {
  if (def_node < 0) return 0;
  NodeKind k = nt_kind(nt, def_node);
  if (k == NK_ClassNode) return 1;
  if (k == NK_ModuleNode) return 0;
  int module;
  return builder_call(nt, def_node, &module) >= 0 ? !module : 0;
}

/* Does this definition open a frame whose self and definee are the class: a
   class or module body, a class builder's block. What the passes that move
   defs, ivars, self, attr_* and include / extend / prepend ask of a node
   they found. A Struct or Data block's body opens one too, but a Struct
   write answers no here: the passes reach that body through their own
   Struct arms (and class_def_body). */
int class_def_opens_frame(const NodeTable *nt, int def_node) {
  return class_def_is_class(nt, def_node) || class_def_is_module(nt, def_node);
}

/* Does this definition open a constant scope (its cref): a class or module
   body. What the passes that qualify, key or look up constants ask of a
   node. Kept apart from class_def_opens_frame: a block that builds a class
   takes the class as self, but its constants are the enclosing scope's. */
int class_def_opens_cref(const NodeTable *nt, int def_node) {
  NodeKind k = nt_kind(nt, def_node);
  return nt_is_class_or_mod_kind(k);
}

static int rsl_own_method(const NodeTable *nt, const char *cls, const char *name);
/* The Symbol or String expression `node` answers when the compiler can run
   it ahead of time (ct_eval: an element of a literal Array, a conditional
   over literals, a `to_sym` of a literal String, ...), or NULL; *str is set
   when the answer is a String. A core method the run took that the program
   reopens may answer something else. */
static const char *member_symbol_fold(Compiler *c, int node, int *str) {
  const NodeTable *nt = c->nt;
  CtEnv e; memset(&e, 0, sizeof e);
  CtVal v;
  const char *r = NULL;
  if (ct_eval(nt, &e, node, &v) && v.k == CT_VALUE &&
      (v.mv.k == MV_SYM || v.mv.k == MV_STR) && v.mv.s && strlen(v.mv.s) == v.mv.slen) {
    int own = 0;
    for (int i = 0; i < e.nran && !own; i++) {
      const char *rc = e.ran[i].cls, *rm = e.ran[i].meth;
      own = !rc || !rm || rsl_own_method(nt, rc, rm) ||
            (sp_streq(rc, "Kernel") && rsl_own_method(nt, "Object", rm));
    }
    if (!own) {
      int id = comp_sym_intern_n(c, v.mv.s, strlen(v.mv.s));   /* (may move c->symbols) */
      r = c->symbols[id];
      if (v.mv.k == MV_STR) *str = 1;
    }
  }
  ct_env_free(&e);
  return r;
}

/* Register the symbol members of a Struct.new(...) call onto `cls`. */
/* Resolve a Struct.new / Data.define member argument to its symbol name: a
   SymbolNode directly, an expression the compiler runs ahead of time
   (member_symbol_fold: `[:a, 1][0]`, or a String, which names the member
   too), or a local variable whose writes in the same scope all resolve to
   the SAME name (compile-time const propagation, so a
   `name = :port; Struct.new(name)` still names the member) (#3112). A
   local with any other or conflicting write is unresolvable -> NULL. *str
   is set when some answer is a String. */
static const char *resolve_member_symbol_d(Compiler *c, int node, int depth, int *str);
/* Is node n written at the file's top level, where self is main: under no
   class, module or singleton class body, def, block or lambda? (par:
   comp_parent_map) */
static int member_at_main_top(const NodeTable *nt, const int *par, int n) {
  for (int p = par[n]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ProgramNode) return 1;
    if (nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode || k == NK_DefNode ||
        k == NK_BlockNode || k == NK_LambdaNode) return 0;
  }
  return 1;
}
/* A receiverless call of main's method that answers a member name
   (`def name = :n; Data.define(name)`): the call written at the top level,
   the program's only def of the name a plain one of the file's top level
   written ahead of it, with no parameters and one expression the compiler
   resolves. A Symbol or String of the name anywhere (define_method,
   alias_method, private :name, send) may make or change the method, so it
   leaves the name to the run time, as another def of it does. */
static const char *member_symbol_main_def(Compiler *c, int node, int depth, int *str) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, node, "receiver");
  const char *nm = nt_str(nt, node, "name");
  if (!nm || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) || nt_ref(nt, node, "arguments") >= 0 ||
      nt_ref(nt, node, "block") >= 0)
    return NULL;
  const int *par = comp_parent_map(c);
  if (!member_at_main_top(nt, par, node)) return NULL;
  int def = -1;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (!dn || !sp_streq(dn, nm)) continue;
    if (def >= 0) return NULL;
    def = d;
  }
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) {
    const char *yv = nt_str(nt, y, "value");
    if (yv && sp_streq(yv, nm)) return NULL;
  }
  NT_FOREACH_KIND(nt, NK_StringNode, y) {
    const char *yv = nt_str(nt, y, "unescaped");
    if (!yv) yv = nt_str(nt, y, "content");
    if (yv && sp_streq(yv, nm)) return NULL;
  }
  if (def < 0 || nt_ref(nt, def, "receiver") >= 0 || nt_ref(nt, def, "parameters") >= 0) return NULL;
  /* a statement of the top level itself (not under an if), written first */
  int st = par[def];
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode || par[st] < 0 || nt_kind(nt, par[st]) != NK_ProgramNode) return NULL;
  if (nt_int(nt, def, "node_file", 0) != nt_int(nt, node, "node_file", 0)) return NULL;
  long long ld = nt_int(nt, def, "node_line", 0), ln = nt_int(nt, node, "node_line", 0);
  if (!(ld < ln || (ld == ln && nt_int(nt, def, "node_col", 0) < nt_int(nt, node, "node_col", 0)))) return NULL;
  int body = nt_ref(nt, def, "body"), bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1) return NULL;
  return resolve_member_symbol_d(c, bb[0], depth + 1, str);
}
static const char *resolve_member_symbol_d(Compiler *c, int node, int depth, int *str) {
  const NodeTable *nt = c->nt;
  if (node < 0 || nt_kind(nt, node) == NK_NONE || depth > 8) return NULL;
  if (nt_kind(nt, node) == NK_SymbolNode) return nt_str(nt, node, "value");
  if (nt_kind(nt, node) == NK_CallNode) {
    const char *sm = member_symbol_main_def(c, node, depth, str);
    if (sm) return sm;
  }
  if (nt_kind(nt, node) != NK_LocalVariableReadNode) return member_symbol_fold(c, node, str);
  const char *vn = nt_str(nt, node, "name");
  if (!vn) return NULL;
  Scope *scp = comp_scope_of(c, node);
  const char *found = NULL;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != scp) continue;
    const char *sm = resolve_member_symbol_d(c, nt_ref(nt, w, "value"), depth + 1, str);
    if (!sm) return NULL;   /* a write of another value: not resolvable */
    if (found && !sp_streq(found, sm)) return NULL;  /* conflicting writes */
    found = sm;
  }
  return found;
}
static const char *resolve_member_symbol(Compiler *c, int node, int *str) {
  *str = 0;
  return resolve_member_symbol_d(c, node, 0, str);
}

/* Resolve a node to a compile-time list of symbol member names (`out`, up to
   `cap`), returning the count or -1 when not statically resolvable. Follows
   a symbol-array literal, a single-array-literal-write local, and the
   order-preserving/deterministic array transforms whose result is still a
   fixed symbol list -- so `%i[a b].reverse` and `keys = %i[a b]; keys.reverse`
   register their members in the right order (#3135). */
/* (while set, a list of String literals counts too: the receiver of a
   `.map(&:to_sym)`, below) */
static int rsl_strings;
/* The name a block `{ |x| x.m }` sends to its one parameter, or NULL */
static const char *rsl_block_sends_to_self(const NodeTable *nt, int bk) {
  int params = nt_ref(nt, bk, "parameters");
  int inner = params >= 0 && nt_kind(nt, params) == NK_BlockParametersNode ? nt_ref(nt, params, "parameters") : -1;
  int rn = 0; const int *rq = inner >= 0 ? nt_arr(nt, inner, "requireds", &rn) : NULL;
  if (rn != 1) return NULL;
  const char *pn = nt_str(nt, rq[0], "name");
  int body = nt_ref(nt, bk, "body");
  int sn = 0; const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &sn) : NULL;
  if (sn != 1 || nt_kind(nt, st[0]) != NK_CallNode || nt_ref(nt, st[0], "arguments") >= 0 || nt_ref(nt, st[0], "block") >= 0) return NULL;
  int r = nt_ref(nt, st[0], "receiver");
  const char *rv = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  return pn && rv && sp_streq(pn, rv) ? nt_str(nt, st[0], "name") : NULL;
}
/* Can the program's own method answer `name` for a receiver of the
   builtin class cls (Array, String or Symbol)? The builtin has its own
   method of each name asked here, so only a reopen of that class can
   change it, or a module put into it. So: a `class cls` body with a
   statement that may make or remove the name (rsl_stmt_defines), or an
   include, prepend, class_eval, define_method, undef_method and the like
   called on cls (what such a module or block holds is not looked at). `class String; def
   to_sym ...` turns `%w[a b].map(&:to_sym)` into other names, so that
   list is not the literal's. (The scopes are not built yet here.) */
static int rsl_is_const(const NodeTable *nt, int n, const char *cls) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ConstantPathNode && nt_ref(nt, n, "parent") >= 0) return 0;
  return (nt_is_const_ref_kind(k)) &&
         nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), cls);
}
static int rsl_sym_is(const NodeTable *nt, int n, const char *name) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  /* a name the compiler cannot read may be this one */
  if (!nt_is_str_or_sym_kind(k)) return 1;
  const char *v = nt_str(nt, n, k == NK_SymbolNode ? "value" : "unescaped");
  return !v || sp_streq(v, name);
}
/* may statement st of a class body make the method name? Only a plain
   def or alias of another name, a constant write, or a visibility call
   over such is passed over; any other statement (a begin, an if, a
   receiverless class_eval or define_method, an include, an undef, a
   block) counts, as what it does is not looked at. */
static int rsl_stmt_defines(const NodeTable *nt, int st, const char *name) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_DefNode)
    return nt_ref(nt, st, "receiver") < 0 && (!nt_str(nt, st, "name") || sp_streq(nt_str(nt, st, "name"), name));
  if (k == NK_AliasMethodNode) return rsl_sym_is(nt, nt_ref(nt, st, "new_name"), name);
  if (k == NK_ConstantWriteNode) return 0;
  if (k != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 1;
  const char *cn = nt_str(nt, st, "name");
  int an; const int *av = nt_call_args(nt, st, &an);
  if (!cn) return 1;
  /* `private def m`, `public :m`, `private`: a def among its arguments
     counts as above; a visibility change of the name itself counts */
  if (sp_streq(cn, "private") || sp_streq(cn, "public") || sp_streq(cn, "protected")) {
    for (int i = 0; i < an; i++)
      if (nt_kind(nt, av[i]) == NK_DefNode ? rsl_stmt_defines(nt, av[i], name) : rsl_sym_is(nt, av[i], name)) return 1;
    return 0;
  }
  /* alias_method, attr_reader and the like: the names they make */
  if (sp_streq(cn, "alias_method") && an >= 1) return rsl_sym_is(nt, av[0], name);
  if (is_attr_name(cn)) {
    for (int i = 0; i < an; i++) if (rsl_sym_is(nt, av[i], name)) return 1;
    return 0;
  }
  return 1;
}
static int rsl_own_method(const NodeTable *nt, const char *cls, const char *name) {
  NT_FOREACH_KIND(nt, NK_ClassNode, d) {
    if (!rsl_is_const(nt, nt_ref(nt, d, "constant_path"), cls)) continue;
    int body = class_def_body(nt, d), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (rsl_stmt_defines(nt, bb[i], name)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *cn = nt_str(nt, k, "name");
    if (!cn || !rsl_is_const(nt, nt_ref(nt, k, "receiver"), cls)) continue;
    if (sp_streq(cn, "include") || sp_streq(cn, "prepend") || sp_streq(cn, "class_eval") ||
        sp_streq(cn, "class_exec") || sp_streq(cn, "module_eval") || sp_streq(cn, "send") ||
        sp_streq(cn, "__send__") || sp_streq(cn, "public_send") || sp_streq(cn, "define_method") ||
        sp_streq(cn, "alias_method") || sp_streq(cn, "undef_method") || sp_streq(cn, "remove_method") ||
        sp_streq(cn, "instance_eval") || sp_streq(cn, "instance_exec")) return 1;
  }
  return 0;
}
/* Can the program change the Array a member-list local or constant holds,
   so that the list its one write made is not the list a later
   `Struct.new(*keys)` reads? Each read of it (by name: `name`, a local of
   scope `scp`, or a constant when scp is NULL) must leave the Array as it
   is and must not hand it on (rsl_read_keeps_list). */
static int rsl_no_own_method(const NodeTable *nt, const char *m) {
  return !rsl_own_method(nt, "Array", m) && !rsl_own_method(nt, "Object", m) &&
         !rsl_own_method(nt, "Kernel", m);
}
/* Can a receiverless call of m reach a method the program writes? A def
   of that name anywhere (`def self.print(keys)` in a class body), or a
   Symbol of it (define_method, alias_method), counts. */
static int rsl_name_written(const NodeTable *nt, const char *m) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && sp_streq(dn, m)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) {
    const char *yv = nt_str(nt, y, "value");
    if (yv && sp_streq(yv, m)) return 1;
  }
  return 0;
}
/* the reads that answer the Array itself: `keys.each { }.push(:c)` */
static int rsl_answers_self(const char *m) {
  return sp_streq(m, "each") || sp_streq(m, "each_with_index") || sp_streq(m, "freeze") || is_to_a_name(m);
}
/* Does read r of the list leave its Array as it is? It may be:
   - the receiver of an Array read (BOP_READ_ARRAY_INTACT) the program does
     not define again; a read that answers the Array itself
     (`keys.each { }`, `*keys.freeze`) only where its value is dropped
     or is itself such a read;
   - a splat operand (`*keys` passes the elements);
   - an interpolation (`"#{keys}"` makes a new String);
   - the argument of puts, print, p or pp (p only where its value is
     dropped or is such a read, as p answers its argument). */
static int rsl_read_keeps_list(Compiler *c, const int *par, int r) {
  const NodeTable *nt = c->nt;
  int p = par[r];
  if (p < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  if (pk == NK_SplatNode) return 1;
  if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == r) {
    const char *m = nt_str(nt, p, "name");
    /* collect: map's other name, a transform resolve_symbol_list reads */
    return m && (bop_name_has_reader(m, BOP_READ_ARRAY_INTACT) || sp_streq(m, "collect")) && rsl_no_own_method(nt, m) &&
           (!rsl_answers_self(m) || comp_value_dropped(c, p) || rsl_read_keeps_list(c, par, p));
  }
  if (pk == NK_StatementsNode) {
    int bn = 0; nt_arr(nt, p, "body", &bn);
    return bn == 1 && par[p] >= 0 && nt_kind(nt, par[p]) == NK_EmbeddedStatementsNode &&
           rsl_no_own_method(nt, "to_s") && rsl_no_own_method(nt, "inspect");
  }
  if (pk == NK_ArgumentsNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_CallNode) {
    int k = par[p], an = 0;
    nt_arr(nt, p, "arguments", &an);
    const char *m = nt_str(nt, k, "name");
    if (an != 1 || !m || nt_ref(nt, k, "receiver") >= 0 || nt_ref(nt, k, "block") >= 0) return 0;
    if (rsl_name_written(nt, m) || !rsl_no_own_method(nt, "inspect") || !rsl_no_own_method(nt, "to_s")) return 0;
    if (sp_streq(m, "puts") || sp_streq(m, "print")) return 1;
    return is_inspect_print(m) && (comp_value_dropped(c, k) || rsl_read_keeps_list(c, par, k));
  }
  return 0;
}
static int rsl_list_may_change(Compiler *c, const char *name, Scope *scp) {
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  /* (`X::KEYS` reaches the constant by another node kind; the parent of a
     path read, `KEYS` in `KEYS::X`, is a read of another constant) */
  for (int ri = 0; ri < (scp ? 1 : 2); ri++)
    NT_FOREACH_KIND(nt, scp ? NK_LocalVariableReadNode : ri ? NK_ConstantPathNode : NK_ConstantReadNode, r) {
      const char *rn = nt_str(nt, r, "name");
      if (!rn || !sp_streq(rn, name) || (scp && comp_scope_of(c, r) != scp)) continue;
      if (!par) par = comp_parent_map(c);
      if (!scp && par[r] >= 0 && nt_kind(nt, par[r]) == NK_ConstantPathNode && nt_ref(nt, par[r], "parent") == r) continue;
      if (!rsl_read_keeps_list(c, par, r)) return 1;
    }
  return 0;
}

/* `%i[a b].freeze`: a list no one can change, whatever its reads do (a
   change raises FrozenError) */
static int rsl_frozen_literal(const NodeTable *nt, int v) {
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  const char *mn = nt_str(nt, v, "name");
  int r = nt_ref(nt, v, "receiver");
  return mn && sp_streq(mn, "freeze") && nt_ref(nt, v, "arguments") < 0 && r >= 0 &&
         nt_kind(nt, r) == NK_ArrayNode && !rsl_own_method(nt, "Array", "freeze");
}
/* The program's own Hash method of the name, or one of Object's or
   Kernel's, answers in place of the builtin's */
static int rsl_no_own_hash_method(const NodeTable *nt, const char *m) {
  return !rsl_own_method(nt, "Hash", m) && !rsl_own_method(nt, "Object", m) && !rsl_own_method(nt, "Kernel", m);
}
/* Does read r of a literal Hash constant leave the Hash as it is? A call on
   it that only reads it (keys, size, key?, ...), one that answers a value
   of it (`[]`, fetch, dig, values), or a `**` of it. With values, the
   values the read answers must be lists it keeps (rsl_read_keeps_list: a splat, a transform the resolver
   reads), so the symbol lists it holds stay as written too. A `[]` or
   fetch of a symbol key whose value in literal h is a scalar (a number, a
   symbol, nil, true, false) answers a value nothing can change in place. */
static int rsl_scalar_at(const NodeTable *nt, int h, int p) {
  int an; const int *av = nt_call_args(nt, p, &an);
  const char *want = an == 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
  int hn = 0, val = -1;
  const int *els = want ? nt_arr(nt, h, "elements", &hn) : NULL;
  for (int e = 0; e < hn; e++) {
    int key = nt_ref(nt, els[e], "key");
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn) return 0;
    if (sp_streq(kn, want)) val = nt_ref(nt, els[e], "value");
  }
  NodeKind vk = val >= 0 ? nt_kind(nt, val) : NK_NilNode;
  return val >= 0 && (vk == NK_IntegerNode || vk == NK_FloatNode || vk == NK_SymbolNode || vk == NK_NilNode ||
                      vk == NK_TrueNode || vk == NK_FalseNode);
}
static int rsl_read_keeps_hash(Compiler *c, const int *par, int r, int h, int values) {
  const NodeTable *nt = c->nt;
  int p = par[r];
  /* (`**OPTS` copies the pairs into a new Hash) */
  if (!values && p >= 0 && nt_kind(nt, p) == NK_AssocSplatNode) return 1;
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != r || nt_ref(nt, p, "block") >= 0) return 0;
  const char *m = nt_str(nt, p, "name");
  static const char *const READ[] = { "keys", "size", "length", "empty?", "key?", "has_key?", "include?", "member?", NULL };
  static const char *const VALUE[] = { "[]", "fetch", "dig", "values", NULL };
  if (!m || !rsl_no_own_hash_method(nt, m)) return 0;
  for (int i = 0; READ[i]; i++) if (sp_streq(m, READ[i])) return 1;
  if ((sp_streq(m, "[]") || sp_streq(m, "fetch")) && rsl_scalar_at(nt, h, p)) return 1;
  for (int i = 0; VALUE[i]; i++) if (sp_streq(m, VALUE[i])) return !values || rsl_read_keeps_list(c, par, p);
  return 0;
}
/* `Lock::DEFAULTS` (#11729): does the path read node reach the constant
   wnode writes? The one write of the name stands in the body of a class
   or module the path's parent names by its last name, or at a file's top
   level for `::DEFAULTS`; a path to another namespace is not read (CRuby
   answers it with a NameError, or with an ancestor's) */
static int rsl_path_reaches_write(Compiler *c, int node, int wnode) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int pp = nt_ref(nt, node, "parent"), owner = -1;
  for (int a = par[wnode]; a >= 0 && owner < 0; a = par[a])
    if (nt_is_class_or_mod_kind(nt_kind(nt, a))) owner = a;
    else if (nt_kind(nt, a) == NK_DefNode || nt_kind(nt, a) == NK_BlockNode || nt_kind(nt, a) == NK_SingletonClassNode) return 0;
  if (pp < 0) { if (owner >= 0) return 0; }
  else {
    /* the class the path's parent names where the read runs, as the load
       record resolves the reference (elab_class_ref_at: none for a name
       written only later), is the one the write's body opened
       (elab_header_class): `Outer::Lock::DEFAULTS` does not read a
       top-level Lock's, whatever the last names are */
    NodeKind pk = nt_kind(nt, pp);
    int core = -1;
    int pc = nt_is_const_ref_kind(pk) ? elab_class_ref_at(c, pp, &core) : -1;
    if (core >= 0) pc = -1;
    int oc = owner >= 0 ? elab_header_class(c, owner, NULL, NULL) : -1;
    if (pc < 0 || oc < 0 || pc != oc) return 0;
  }
  return 1;
}
/* The literal Hash (a HashNode) that node stands for: the literal, its
   `.freeze`, or a constant the program writes once with one, whose every
   read leaves it as written (rsl_read_keeps_hash, with values: the lists
   it holds as well; `X::OPTS` reaches it by another node kind). -1 for
   anything else, or a literal with a `**`. */
static int rsl_hash_literal(Compiler *c, int node, int depth, int values) {
  const NodeTable *nt = c->nt;
  if (node < 0 || depth > 8) return -1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_HashNode) {
    int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
    for (int e = 0; e < en; e++) if (nt_kind(nt, els[e]) != NK_AssocNode) return -1;
    return node;
  }
  if (k == NK_CallNode) {
    const char *mn = nt_str(nt, node, "name");
    if (!mn || !sp_streq(mn, "freeze") || nt_ref(nt, node, "arguments") >= 0 || nt_ref(nt, node, "block") >= 0 ||
        !rsl_no_own_hash_method(nt, "freeze")) return -1;
    return rsl_hash_literal(c, nt_ref(nt, node, "receiver"), depth + 1, values);
  }
  if (!nt_is_const_ref_kind(k)) return -1;
  const char *cn = nt_str(nt, node, "name");
  int src = -1, wnode = -1;
  for (int w = 0; cn && w < nt->count; w++) {
    NodeKind wk = nt_kind(nt, w);
    if (wk != NK_ConstantWriteNode && wk != NK_ConstantOperatorWriteNode && wk != NK_ConstantOrWriteNode &&
        wk != NK_ConstantAndWriteNode && wk != NK_ConstantTargetNode) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, cn)) continue;
    if (src >= 0 || wk != NK_ConstantWriteNode) return -1;
    src = nt_ref(nt, w, "value");
    wnode = w;
  }
  if (src < 0) return -1;
  const int *par = comp_parent_map(c);
  if (k == NK_ConstantPathNode && !rsl_path_reaches_write(c, node, wnode)) return -1;
  int h = rsl_hash_literal(c, src, depth + 1, values);
  /* every read of it, bare or by a path (a path that is a write's target,
     `Lock::DEFAULTS = ...`, is no read that keeps it) */
  static const NodeKind READS[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int ri = 0; h >= 0 && ri < 2; ri++)
    NT_FOREACH_KIND(nt, READS[ri], r) {
      const char *rn = nt_str(nt, r, "name");
      if (!rn || !sp_streq(rn, cn)) continue;
      /* (the parent of a path read, `Outer::Lock` in `Outer::Lock::X`, is a
         read of another constant) */
      if (ri == 0 && par[r] >= 0 && nt_kind(nt, par[r]) == NK_ConstantPathNode && nt_ref(nt, par[r], "parent") == r) continue;
      if (ri == 1 && par[r] >= 0 && nt_kind(nt, par[r]) == NK_ConstantPathNode && nt_ref(nt, par[r], "parent") == r) continue;
      if (!rsl_read_keeps_hash(c, par, r, h, values)) return -1;
    }
  return h;
}
int resolve_symbol_list(Compiler *c, int node, const char **out, int cap, int depth) {
  const NodeTable *nt = c->nt;
  if (node < 0 || depth > 8) return -1;
  NodeKind ty_k = nt_kind(nt, node);
  if (ty_k == NK_NONE) return -1;
  if (ty_k == NK_ArrayNode) {
    int en = 0; const int *els = nt_arr(nt, node, "elements", &en);
    if (en > cap) return -1;
    for (int e = 0; e < en; e++) {
      if (rsl_strings && nt_kind(nt, els[e]) == NK_StringNode) {
        out[e] = nt_str(nt, els[e], "unescaped");
        if (!out[e]) out[e] = nt_str(nt, els[e], "content");
        if (!out[e]) return -1;
        continue;
      }
      if (nt_kind(nt, els[e]) != NK_SymbolNode) return -1;
      out[e] = nt_str(nt, els[e], "value");
      if (!out[e]) return -1;
    }
    return en;
  }
  if (nt_kind(nt, node) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    Scope *scp = comp_scope_of(c, node);
    /* A single-write local resolves to its value. A reassigned local
       (`keys = keys.reverse`) would need node-order dataflow to pick the
       write that reaches this read, and its RHS reads the same name -- that
       is copy-propagation territory, out of scope for this static resolver,
       so a multiply-written local stays unresolved. The transform can still
       be applied inline at the Struct.new (`Struct.new(*keys.reverse)`). */
    int src = -1;
    for (int w = 0; vn && w < nt->count; w++) {
      NodeKind wk = nt_kind(nt, w);
      if (!comp_is_local_write(wk)) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != scp) continue;
      /* `keys += [:c]`, `keys ||= ...`, `keys, x = ...`: a second write */
      if (src >= 0 || wk != NK_LocalVariableWriteNode) return -1;
      src = nt_ref(nt, w, "value");
    }
    if (src < 0) return -1;
    /* the one write's Array, changed in place after it (`keys << :c`) */
    if (!rsl_frozen_literal(nt, src) && rsl_list_may_change(c, vn, scp)) return -1;
    return resolve_symbol_list(c, src, out, cap, depth + 1);
  }
  /* a constant the program writes once (`KEYS = %i[a b].freeze`, regexp_parser's
     `Token = Struct.new(*TOKEN_KEYS)`) resolves to its value, as a local does,
     and so does a path to it, `Struct.new(*Regexp::TOKEN_KEYS)`, when the
     path reaches that write (rsl_path_reaches_write) */
  if (nt_kind(nt, node) == NK_ConstantReadNode || nt_kind(nt, node) == NK_ConstantPathNode) {
    const char *cn = nt_str(nt, node, "name");
    int src = -1, wnode = -1;
    for (int w = 0; cn && w < nt->count; w++) {
      NodeKind wk = nt_kind(nt, w);
      if (wk != NK_ConstantWriteNode && wk != NK_ConstantOperatorWriteNode && wk != NK_ConstantOrWriteNode &&
          wk != NK_ConstantAndWriteNode && wk != NK_ConstantTargetNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, cn)) continue;
      /* `KEYS += [:c]`, `KEYS ||= ...`, `KEYS, X = ...`: a second write */
      if (src >= 0 || wk != NK_ConstantWriteNode) return -1;
      src = nt_ref(nt, w, "value");
      wnode = w;
    }
    if (src < 0) return -1;
    if (nt_kind(nt, node) == NK_ConstantPathNode && !rsl_path_reaches_write(c, node, wnode)) return -1;
    if (!rsl_frozen_literal(nt, src) && rsl_list_may_change(c, cn, NULL)) return -1;
    return resolve_symbol_list(c, src, out, cap, depth + 1);
  }
  /* a receiverless method on a resolvable symbol list that yields another
     fixed symbol list: freeze (the same list), reverse (order flip),
     sort/sort_by/uniq (deterministic reorder), rotate (fixed shift). The member NAMES and their order are all
     compile-time known, so the Struct is still statically typed. */
  if (ty_k == NK_CallNode) {
    int recv = nt_ref(nt, node, "receiver");
    if (recv < 0) return -1;
    const char *mn = nt_str(nt, node, "name");
    if (!mn) return -1;
    int args = nt_ref(nt, node, "arguments");
    int an = 0; if (args >= 0) nt_arr(nt, args, "arguments", &an);
    /* `%w[a b].map(&:to_sym)` (or `&:intern`): a fixed list of String
       literals turned into the same names (#11342) */
    if ((is_map_alias(mn)) && an == 0) {
      int bk = nt_ref(nt, node, "block");
      int bx = bk >= 0 && nt_kind(nt, bk) == NK_BlockArgumentNode ? nt_ref(nt, bk, "expression") : -1;
      const char *bs = bx >= 0 && nt_kind(nt, bx) == NK_SymbolNode ? nt_str(nt, bx, "value") : NULL;
      /* (the `&:to_sym` is a block `{ |x| x.to_sym }` by now) */
      if (!bs && bk >= 0 && nt_kind(nt, bk) == NK_BlockNode) bs = rsl_block_sends_to_self(nt, bk);
      if (!bs || !(is_symbol_conversion(bs))) return -1;
      /* the program's own Array#map, String#to_sym or Symbol#to_sym (the
         list may hold Symbols), or Symbol#to_proc for `&:to_sym` (a block
         by now, so asked for either form), makes other names */
      if (rsl_own_method(nt, "Array", mn) || rsl_own_method(nt, "String", bs) ||
          rsl_own_method(nt, "Symbol", bs) ||
          rsl_own_method(nt, "Symbol", "to_proc")) return -1;
      int was = rsl_strings;
      rsl_strings = 1;
      int n = resolve_symbol_list(c, recv, out, cap, depth + 1);
      rsl_strings = was;
      return n;
    }
    /* `*OPTS.keys` and `*OPTS[:name]` of a literal Hash (#11711): its
       symbol keys, in order, or the symbol list one symbol key holds */
    if ((sp_streq(mn, "keys") && an == 0) || (sp_streq(mn, "[]") && an == 1)) {
      int h = nt_ref(nt, node, "block") < 0 && rsl_no_own_hash_method(nt, mn) ? rsl_hash_literal(c, recv, depth + 1, an == 1) : -1;
      if (h >= 0) {
        int hn = 0; const int *els = nt_arr(nt, h, "elements", &hn);
        if (an == 0) {
          int w = 0;
          for (int e = 0; e < hn; e++) {
            int key = nt_ref(nt, els[e], "key");
            const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
            if (!kn) return -1;
            int dup = 0;
            for (int j = 0; j < w; j++) if (sp_streq(out[j], kn)) { dup = 1; break; }
            if (dup) continue;
            if (w >= cap) return -1;
            out[w++] = kn;
          }
          return w;
        }
        const int *av = nt_arr(nt, args, "arguments", &an);
        const char *want = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
        int val = -1;
        for (int e = 0; want && e < hn; e++) {
          int key = nt_ref(nt, els[e], "key");
          const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
          if (!kn) return -1;   /* (a key of another kind may equal it) */
          if (sp_streq(kn, want)) val = nt_ref(nt, els[e], "value");   /* the last one wins */
        }
        return val >= 0 ? resolve_symbol_list(c, val, out, cap, depth + 1) : -1;
      }
    }
    int n = resolve_symbol_list(c, recv, out, cap, depth + 1);
    if (n < 0) return -1;
    /* the program's own Array method of the name answers something else,
       and sort asks each element's <=> (a Symbol's, or a String's ahead of
       a map(&:to_sym)), which the program may define */
    if (rsl_own_method(nt, "Array", mn)) return -1;
    if (sp_streq(mn, "sort") && (rsl_own_method(nt, "Symbol", "<=>") ||
                                 (rsl_strings && rsl_own_method(nt, "String", "<=>")))) return -1;
    if (sp_streq(mn, "freeze") && an == 0) return n;
    if (sp_streq(mn, "reverse") && an == 0) {
      for (int i = 0; i < n / 2; i++) { const char *t = out[i]; out[i] = out[n-1-i]; out[n-1-i] = t; }
      return n;
    }
    if (sp_streq(mn, "uniq") && an == 0) {
      int w = 0;
      for (int i = 0; i < n; i++) {
        int dup = 0;
        for (int j = 0; j < w; j++) if (sp_streq(out[i], out[j])) { dup = 1; break; }
        if (!dup) out[w++] = out[i];
      }
      return w;
    }
    if (sp_streq(mn, "sort") && an == 0 && nt_ref(nt, node, "block") < 0) {
      for (int i = 1; i < n; i++) {
        const char *k = out[i]; int j = i - 1;
        while (j >= 0 && strcmp(out[j], k) > 0) { out[j+1] = out[j]; j--; }
        out[j+1] = k;
      }
      return n;
    }
    return -1;   /* a transform that does not preserve a fixed symbol list */
  }
  return -1;
}

/* The string-named form `Struct.new("Foo", ...)` registers a `Struct::Foo`
   constant -- a legacy pattern spinel deliberately drops (see limitations.md).
   Reject it with a pointer to the modern `Foo = Struct.new(...)` form rather
   than leaving `Struct::Foo` untyped and failing with a raw C error (#3080). */
static void refuse_struct_string_name(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  int ln = (int)nt_int(nt, val, "node_line", 0);
  const char *file = nt->source_file ? nt->source_file : "source.rb";
  fprintf(stderr, "spinel: %s:%d: Struct.new with a string name (the Struct::Name "
                  "form) is not supported; use `Name = Struct.new(...)`\n", file, ln);
  exit(1);
}

/* The member names contributed by one record argument, as registration
   reads it. A leading String names a Struct, not its first member. */
static int struct_arg_members(Compiler *c, int arg, int first_struct, const char **names) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, arg);
  if (k == NK_KeywordHashNode || (first_struct && k == NK_NilNode)) return 0;
  if (k == NK_SplatNode) {
    int se = nt_ref(nt, arg, "expression");
    return se >= 0 ? resolve_symbol_list(c, se, names, 128, 0) : -1;
  }
  int str = 0;
  names[0] = resolve_member_symbol(c, arg, &str);
  return names[0] && !(first_struct && str);
}

/* Names registration cannot read are left for it to refuse. */
int struct_member_names(Compiler *c, int val, const char **out, int cap) {
  int an; const int *argv = nt_call_args(c->nt, val, &an);
  int data = class_def_record_is_data(c->nt, val), n = 0;
  for (int a = 0; a < an && n < cap; a++) {
    const char *names[128];
    int count = struct_arg_members(c, argv[a], !a && !data, names);
    for (int i = 0; i < count && n < cap; i++) if (names[i]) out[n++] = names[i];
  }
  return n;
}

/* The builder installs its accessors before running the block. The load
   record can ask before register_struct_members has filled the class. */
int struct_member_accessor(Compiler *c, int val, const char *name) {
  int an; const int *argv = nt_call_args(c->nt, val, &an);
  int data = class_def_record_is_data(c->nt, val);
  size_t len = strlen(name);
  int writer = !data && is_writer_name(name);
  for (int a = 0; a < an; a++) {
    const char *names[128];
    int count = struct_arg_members(c, argv[a], !a && !data, names);
    for (int i = 0; i < count; i++) {
      if (!names[i]) continue;
      /* A reader can itself end in '=', as with Struct.new(:[]=). */
      if (sp_streq(names[i], name)) return 1;
      if (writer && strlen(names[i]) == len - 1 && !memcmp(name, names[i], len - 1)) return 1;
    }
  }
  return 0;
}

void register_struct_members(Compiler *c, ClassInfo *cls, int val) {
  const NodeTable *nt = c->nt;
  cls->is_struct = 1;
  c->has_record = 1;
  if (class_def_record_is_data(nt, val)) cls->is_data = 1;
  int an; const int *argv = nt_call_args(nt, val, &an);
  /* (a String names a member of Data.define) */
  if (an >= 1 && argv && nt_kind(nt, argv[0]) == NK_StringNode && !cls->is_data)
    refuse_struct_string_name(c, val);
  for (int a = 0; a < an; a++) {
    /* trailing `keyword_init: true` -> the members are keyword-initialized;
       Struct#keyword_init? reports it (a KeywordHashNode holds the pairs). */
    if (nt_kind(nt, argv[a]) == NK_KeywordHashNode) {
      int en = 0; const int *elems = nt_arr(nt, argv[a], "elements", &en);
      for (int e = 0; e < en; e++) {
        int key = nt_ref(nt, elems[e], "key");
        const char *kn = key >= 0 ? nt_str(nt, key, "unescaped") : NULL;
        if (!kn) kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
        if (kn && sp_streq(kn, "keyword_init")) {
          int kv = nt_ref(nt, elems[e], "value");
          NodeKind kvk = nt_kind(nt, kv);
          /* any truthy value makes a keyword_init Struct, not only `true`
             (`keyword_init: 1`): keyword_init? answers true and `new` takes
             keywords alone; nil is unspecified and false explicit, as CRuby
             reads them, and a later pair of the name replaces an earlier one.
             A truthy literal of any kind: a number, a String, a Symbol, a
             Regexp, an Array or Hash, a Range, a lambda. A value only the run
             time knows leaves it unspecified. */
          if (kvk == NK_NilNode) cls->kw_init = 0;
          else if (kvk == NK_FalseNode) cls->kw_init = -1;  /* explicit false */
          else if ((nt_kind_traits(kvk) & (NTK_LITERAL | NTK_CONTAINER)) || kvk == NK_InterpolatedStringNode ||
                   kvk == NK_InterpolatedSymbolNode || kvk == NK_InterpolatedRegularExpressionNode ||
                   kvk == NK_RangeNode || kvk == NK_LambdaNode) cls->kw_init = 1;
          else cls->kw_init = 0;   /* a value only the run time knows: unspecified, whatever an earlier pair said */
        }
      }
      continue;
    }
    /* `Data.define(*syms)` / `Struct.new(*syms)`: a splatted member list whose
       source is a literal symbol array (directly, or a local's sole array-
       literal write) resolves at compile time to the member names (#2973). */
    if (nt_kind(nt, argv[a]) == NK_SplatNode) {
      int se = nt_ref(nt, argv[a], "expression");
      const char *syms[128];
      int en = se >= 0 ? resolve_symbol_list(c, se, syms, 128, 0) : -1;
      /* names only the run time knows: the class would have no members,
         and `new` reject every one, so refuse it here (#11342) */
      if (en < 0)
        unsupported_feature(c, val, cls->is_data
          ? "Data.define with member names known only at run time (a splat of a list the compiler cannot read): write the names, or a constant of literal symbols"
          : "Struct.new with member names known only at run time (a splat of a list the compiler cannot read): write the names, or a constant of literal symbols");
      for (int e = 0; e < en; e++) {
        const char *sm = syms[e];
        if (!sm) continue;
        char siv[256]; snprintf(siv, sizeof siv, "@%s", sm);
        comp_member_intern(cls, siv);
        comp_add_reader(cls, sm);
        if (!cls->is_data) comp_add_writer(cls, sm);
      }
      continue;
    }
    /* a SymbolNode directly, an expression the compiler runs, or a local
       that const-propagates to one (#3112). A name only the run time knows
       would leave the class a member short, so it is refused like the
       splat above. A String names a member, but Struct.new's first one
       names the class, and a leading nil there leaves the class anonymous
       (`Struct.new(nil, :foo)`). */
    if (a == 0 && !cls->is_data && nt_kind(nt, argv[a]) == NK_NilNode) continue;
    int str = 0;
    const char *m = resolve_member_symbol(c, argv[a], &str);
    if (m && str && a == 0 && !cls->is_data) refuse_struct_string_name(c, val);
    if (!m)
      unsupported_feature(c, val, cls->is_data
        ? "Data.define with a member name known only at run time (an argument the compiler cannot compute): write the names, or a constant of literal symbols"
        : "Struct.new with a member name known only at run time (an argument the compiler cannot compute): write the names, or a constant of literal symbols");
    char ivn[256]; snprintf(ivn, sizeof ivn, "@%s", m);
    comp_member_intern(cls, ivn);
    comp_add_reader(cls, m);
    /* a Data member is read-only: no `x=` to call, answer or list */
    if (!cls->is_data) comp_add_writer(cls, m);
  }
}

/* Singleton methods on a constant/local that statically holds one user
   object (def CONST.m / def x.m). CRuby gives the object a hidden singleton
   class; the AOT analogue is a synthesized anonymous subclass carrying those
   methods, with the binding's type retargeted to it. The subclass masquerades
   as its parent everywhere Ruby-visible (see singleton_visible_ci). Only a
   statically-traceable receiver qualifies: a constant or local with exactly
   one `= <UserClass>.new(...)` write. Others keep today's behavior (the def is
   left unattached and the later call rejects).

   Resolve `Recv.new`'s constant name to a user-class index (no builtins). */
static int sg_new_class_ci(Compiler *c, int val) {
  const NodeTable *nt = c->nt;
  if (val < 0 || nt_kind(nt, val) != NK_CallNode) return -1;
  const char *nm = nt_str(nt, val, "name");
  if (!nm || !sp_streq(nm, "new")) return -1;
  int recv = nt_ref(nt, val, "receiver");
  if (recv < 0) return -1;
  /* `K.new`, or `k.new` with a local holding one class (an anonymous
     `k = Class.new { }` is such a local, of the class it became) */
  const char *cn = nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
  if (cn && sp_streq(cn, "Object")) return -2;
  if (cn && sp_streq(cn, "BasicObject")) return -3;
  int ci = nt_kind(nt, recv) == NK_ConstantReadNode ? const_node_class_index(c, recv)
         : nt_kind(nt, recv) == NK_LocalVariableReadNode ? class_var_static_ci(c, recv) : -1;
  if (ci < 0) return -1;
  /* Other object-base names and native/exception/struct classes do not have
     layouts a synthesized subclass can carry. */
  const char *cname = c->classes[ci].name;
  if (cname && is_object_base_name(cname)) return -1;
  if (c->classes[ci].is_native_class || c->classes[ci].is_struct ||
      c->classes[ci].is_data || class_is_exc_subclass(c, ci)) return -1;
  return ci;
}

/* What a singleton node's receiver names: a local, a constant, an instance,
   class or global variable. */
enum { SG_LOCAL, SG_CONST, SG_IVAR, SG_CVAR, SG_GVAR };

/* Every kind of write to a binding of kind `bk`, for the variables whose
   writes all count; the plain write is the one that can define it. */
static int sg_var_write_kind(int bk, NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  uint32_t slot = bk == SG_IVAR ? NTK_IVAR : bk == SG_CVAR ? NTK_CVAR : NTK_GVAR;
  return (t & slot) != 0 && (t & NTK_ANY_WRITE) != 0;
}

static int sg_contains_in(const NodeTable *nt, int root, int id, int depth, int skip_defs);

/* The topmost user class above class k. This runs before resolve_parents,
   so a class's superclass is read off its own definition. */
static int sg_class_root(Compiler *c, int k) {
  for (int d = 0; k >= 0 && d < 64; d++) {
    int p = c->classes[k].parent;
    if (p < 0) {
      int sc = class_def_super(c->nt, c->classes[k].def_node);
      NodeKind sk = sc >= 0 ? nt_kind(c->nt, sc) : NK_NilNode;
      const char *sn = nt_is_const_ref_kind(sk) ? nt_str(c->nt, sc, "name") : NULL;
      p = sn ? const_node_class_index(c, sc) : -1;
    }
    if (p < 0 || p == k) return k;
    k = p;
  }
  return k;
}

/* Can an instance variable written in class wc (-1: the top level) share a
   slot with the one a def in class oc reads: a class of the same hierarchy
   (a sibling subclass writes the base's slot too), or a module, which any
   class can include? */
static int sg_ivar_related(Compiler *c, int wc, int oc) {
  if (wc == oc) return 1;
  if (wc >= 0 && comp_class_is_module(c, &c->classes[wc])) return 1;
  return wc >= 0 && oc >= 0 && sg_class_root(c, wc) == sg_class_root(c, oc);
}

/* Whose instance variable an `@x` at node n is: 1 in a class's instance
   method (the object's), 2 at the top level (main's), 3 in a top-level def,
   0 anywhere else -- a module's method (whose object is any includer's), a
   class or module body or a class method (whose `@x` is the class's own). */
static int sg_ivar_home(Compiler *c, int n) {
  Scope *s = comp_scope_of(c, n);
  if (!prog_is_top_scope(c, s)) {
    if (s->def_node < 0 || s->is_cmethod || s->is_proc_form) return 0;
    if (s->class_id < 0) return 3;
    return comp_class_is_module(c, &c->classes[s->class_id]) ? 0 : 1;
  }
  const NodeTable *nt = c->nt;
  for (int k = 0; k < nt->count; k++) {
    int kb = nt_kind(nt, k) == NK_SingletonClassNode ? nt_ref(nt, k, "body")
             : class_def_opens_frame(nt, k) ? class_def_body(nt, k) : -1;
    if (kb >= 0 && sg_contains_in(nt, kb, n, 0, 1)) return 0;
  }
  return 2;
}

/* The class or module whose body holds node n itself (not inside a def), or -1. */
static int sg_body_class(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  int best = -1;
  for (int k = 0; k < nt->count; k++) {
    if (!class_def_opens_frame(nt, k) || !sg_contains_in(nt, class_def_body(nt, k), n, 0, 1))
      continue;
    if (best < 0 || sg_contains_in(nt, class_def_body(nt, best), k, 0, 1)) best = k;
  }
  int ci = elab_header_class(c, best, NULL, NULL);
  return ci >= 0 ? ci : -1;
}

/* Does call w write instance variable `name` (with its '@'), of an object a
   def in class oc may read it on? An attr_writer / attr_accessor of it in a
   related class (sg_ivar_related), an instance_variable_set of it, or one
   whose name is not a literal on self in a related class. */
static int sg_call_writes_ivar(Compiler *c, int w, const char *name, int oc) {
  const NodeTable *nt = c->nt;
  const char *cn = nt_str(nt, w, "name");
  if (!cn) return 0;
  int acc = sp_streq(cn, "attr_writer") || sp_streq(cn, "attr_accessor");
  if (!acc && !sp_streq(cn, "instance_variable_set")) return 0;
  int an; const int *av = nt_call_args(nt, w, &an);
  int r = nt_ref(nt, w, "receiver");
  int self_recv = r < 0 || nt_kind(nt, r) == NK_SelfNode;
  for (int j = 0; j < an && (acc || j == 0); j++) {
    NodeKind ak = nt_kind(nt, av[j]);
    const char *v = ak == NK_SymbolNode ? nt_str(nt, av[j], "value")
                  : ak == NK_StringNode ? nt_str(nt, av[j], "content") : NULL;
    if (acc) {
      if ((!v || sp_streq(v, name + 1)) && self_recv && sg_ivar_related(c, sg_body_class(c, w), oc)) return 1;
    }
    else if (v ? sp_streq(v, name) : self_recv && sg_ivar_related(c, comp_scope_of(c, w)->class_id, oc))
      return 1;
  }
  return 0;
}

/* The single defining write of a binding `name` of kind `bk`: a local of scope
   `owner_scope`, a constant, an instance variable of `owner_scope`'s class, or
   a class variable or a global of that name anywhere (for the variables every
   kind of write counts, so an `||=` or a multiple assignment makes it more
   than one). Returns the write node if there is exactly one and
   its value is `<UserClass>.new(...)`, else -1; *out_ci gets the class. */
static int sg_single_new_write(Compiler *c, const char *name, int bk,
                               Scope *owner_scope, int use, int *out_ci) {
  const NodeTable *nt = c->nt;
  int write = -1, ci = -1, count = 0;
  /* $_ is a method frame's own (desugar_lastline_frame_local): a write in
     another frame is another variable's, and a `def $_.m` at the top level
     and one in a method each trace their own frame's one `new` */
  int *ll_par = bk == SG_GVAR && (sp_streq(name, "$_") || sp_streq(name, "$LAST_READ_LINE")) ? an_parent_map(nt) : NULL;
  int ll_frame = ll_par ? ll_frame_def(nt, ll_par, use) : -1;
  for (int w = 0; w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    if (ll_par && sg_var_write_kind(bk, k) && ll_frame_def(nt, ll_par, w) != ll_frame) continue;
    if (bk == SG_CONST) { if (k != NK_ConstantWriteNode) continue; }
    else if (bk == SG_IVAR && k == NK_CallNode) {
      if (sg_call_writes_ivar(c, w, name, owner_scope->class_id)) { count++; write = w; }
      continue;
    }
    else if (bk != SG_LOCAL) { if (!sg_var_write_kind(bk, k)) continue; }
    /* a local's `||=`, `+=`, multiple assignment or `rescue => o` writes it
       too, and then it is not the one `new` */
    else if (!nt_is_lvar_write_kind(k)) continue;
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, name)) continue;
    if (bk == SG_LOCAL && comp_scope_of(c, w) != owner_scope) continue;
    /* an instance variable is the object's: a subclass's, a superclass's or
       a module's method writes the same one */
    if (bk == SG_IVAR && !sg_ivar_related(c, comp_scope_of(c, w)->class_id, owner_scope->class_id))
      continue;
    count++;
    write = w;
  }
  free(ll_par);
  if (count != 1) return -1;
  if (bk == SG_LOCAL && nt_kind(nt, write) != NK_LocalVariableWriteNode) return -1;
  if (bk == SG_IVAR && nt_kind(nt, write) != NK_InstanceVariableWriteNode) return -1;
  /* the write and the def read the same object's variable: both in instance
     methods, or both at the top level */
  if (bk == SG_IVAR && (!sg_ivar_home(c, write) || sg_ivar_home(c, write) != sg_ivar_home(c, use))) return -1;
  if (bk == SG_CVAR && nt_kind(nt, write) != NK_ClassVariableWriteNode) return -1;
  if (bk == SG_GVAR && nt_kind(nt, write) != NK_GlobalVariableWriteNode) return -1;
  ci = sg_new_class_ci(c, nt_ref(nt, write, "value"));
  if (ci == -1) return -1;
  *out_ci = ci;
  return write;
}

/* Does the subtree rooted at `root` contain node `id`? With `skip_defs`, a
   nested def's body is not searched. */
static int sg_contains_in(const NodeTable *nt, int root, int id, int depth, int skip_defs) {
  if (root < 0 || root >= nt->count || depth > 300) return 0;
  if (root == id) return 1;
  if (skip_defs && depth > 0 && nt_kind(nt, root) == NK_DefNode) return 0;
  for (int i = 0, _nr = nt_num_refs(nt, root); i < _nr; i++)
    if (sg_contains_in(nt, nt_ref_at(nt, root, i), id, depth + 1, skip_defs)) return 1;
  for (int i = 0, _na = nt_num_arrs(nt, root); i < _na; i++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, root, i, &_an);
    for (int j = 0; j < _an; j++)
      if (sg_contains_in(nt, _ids[j], id, depth + 1, skip_defs)) return 1;
  }
  return 0;
}

static int sg_contains(const NodeTable *nt, int root, int id, int depth) {
  return sg_contains_in(nt, root, id, depth, 0);
}

/* Is `n` a hand-off to the method's block: a `yield`, or `blk.call` on its
   `&blk` parameter? */
static int sg_block_handoff(const NodeTable *nt, int n, const char *blk) {
  NodeKind k = nt_kind(nt, n);
  if (k == NK_YieldNode) return 1;
  if (k != NK_CallNode || !blk) return 0;
  const char *cn = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  if (!cn || !sp_streq(cn, "call") || r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) return 0;
  const char *rn = nt_str(nt, r, "name");
  return rn && sp_streq(rn, blk);
}

/* Does the initialize of class `ci` a `new` (call id) runs there hand its
   block the new object, and nothing else: every hand-off in it passes
   `self` first? */
static int sg_initialize_yields_self(Compiler *c, int id, int ci) {
  const NodeTable *nt = c->nt;
  int mi = cplan_hook_target(c, id, ci, "initialize", NULL);
  if (mi < 0 || c->scopes[mi].body < 0) return 0;
  const char *blk = c->scopes[mi].blk_param;
  if (blk && !blk[0]) blk = NULL;
  int body = c->scopes[mi].body, found = 0;
  for (int n = 0; n < nt->count; n++) {
    /* a def nested in initialize yields to its own caller's block */
    if (!sg_block_handoff(nt, n, blk) || !sg_contains_in(nt, body, n, 0, 1)) continue;
    int na; const int *av = nt_call_args(nt, n, &na);
    if (na < 1 || nt_kind(nt, av[0]) != NK_SelfNode) return 0;
    found = 1;
  }
  return found;
}

/* `K.new { |x| def x.m ... }`: a block parameter of a user class's `new`
   whose initialize yields the new object. The `.new` call is the binding's
   one defining write, as `x = K.new` would be. Returns the `.new` call, or -1;
   *out_ci gets the class. */
static int sg_block_param_new(Compiler *c, int id, const char *name, int *out_ci) {
  const NodeTable *nt = c->nt;
  int blk = -1;
  NT_FOREACH_KIND(nt, NK_BlockNode, b) {
    int pn = nt_ref(nt, b, "parameters");
    int inner = pn >= 0 ? nt_ref(nt, pn, "parameters") : -1;
    int pnode = inner >= 0 ? inner : pn;
    int np = 0; const int *reqs = pnode >= 0 ? nt_arr(nt, pnode, "requireds", &np) : NULL;
    if (np < 1 || nt_kind(nt, reqs[0]) != NK_RequiredParameterNode) continue;
    const char *bv = nt_str(nt, reqs[0], "name");
    if (!bv || !sp_streq(bv, name)) continue;
    if (!sg_contains(nt, nt_ref(nt, b, "body"), id, 0)) continue;
    /* the innermost block that names the parameter is the one it reads */
    if (blk < 0 || sg_contains(nt, blk, b, 0)) blk = b;
  }
  if (blk < 0) return -1;
  /* a def between the block and the singleton def is a new local scope */
  int body = nt_ref(nt, blk, "body");
  for (int n = 0; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode && n != id && sg_contains(nt, n, id, 0) &&
        sg_contains(nt, body, n, 0)) return -1;
    /* any write to the parameter makes it more than the new object */
    if ((nt_is_lvar_write_kind(k)) &&
        nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), name) &&
        sg_contains(nt, body, n, 0)) return -1;
  }
  int call = -1;
  for (int n = 0; n < nt->count; n++)
    if (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "block") == blk) { call = n; break; }
  if (call < 0) return -1;
  int ci = sg_new_class_ci(c, call);
  if (ci < 0 || !sg_initialize_yields_self(c, call, ci)) return -1;
  *out_ci = ci;
  return call;
}

/* Point the `= <Class>.new(...)` of write `wnode` at class `snm`, so the
   binding's type becomes it and `.new` builds it. A local receiver becomes
   the constant: it held that class's parent and nothing else. `wnode` may
   also be the `.new` call itself (a block parameter's binding). The
   constant carries the class it names (made_class: its index + 1), which
   no constant of the program holds by that name. */
static void sg_retarget(Compiler *c, int wnode, const char *snm, int ci) {
  NodeTable *nt = (NodeTable *)c->nt;
  int newcall = nt_kind(nt, wnode) == NK_CallNode ? wnode : nt_ref(nt, wnode, "value");
  int wrecv = nt_ref(nt, newcall, "receiver");
  if (nt_kind(nt, wrecv) != NK_ConstantReadNode) {
    nt_node_reset_keep_loc(nt, wrecv, "ConstantReadNode");
  }
  nt_node_set_str(nt, wrecv, "name", snm);
  comp_node_set_class(c, wrecv, ci);
}

/* wnode -> synthesized subclass index map, so every singleton def/extend on
   one binding shares one subclass. A lookup by name cannot be trusted mid-pass
   (its index excludes classes added during this pass). */
typedef struct { int *wkey, *wci, n, cap, seq; } SgMap;
/* The subclass a binding currently ends at, or -1. */
static int sg_map_last(SgMap *m, int wnode) {
  for (int i = 0; i < m->n; i++) if (m->wkey[i] == wnode) return m->wci[i];
  return -1;
}

/* Add a LINK to the binding's singleton chain. Each extended module gets its
   own link so the modules stack the way CRuby's ancestry does -- B1's `tag`
   overrides A1's and its `super` reaches A1's, where one shared subclass kept
   whichever module got there first and dropped the rest. `is_singleton_of`
   keeps naming the ORIGINAL user class, which is what `class` and
   `instance_of?` answer; `parent` is the previous link. */
static int sg_chain_link(Compiler *c, SgMap *m, int wnode, int parent_ci) {
  int prev = sg_map_last(m, wnode);
  /* `parent_ci` is re-derived from the `.new` receiver, which an earlier link
     already retargeted -- chase back to the class the PROGRAM wrote, which is
     what `class` and `instance_of?` answer and what the names read from. */
  int orig = parent_ci;
  while (orig >= 0 && orig < c->nclasses && c->classes[orig].is_singleton_of)
    orig = c->classes[orig].is_singleton_of - 1;
  char snm[128];
  snprintf(snm, sizeof snm, "%s__sg_%s_%d",
           c->classes[orig].name ? c->classes[orig].name : "Obj", comp_node_tag(c, wnode), m->seq++);
  ClassInfo *sc = comp_class_new(c, snm, wnode);
  int newci = (int)(sc - c->classes);
  sc->parent = prev >= 0 ? prev : orig;
  comp_class_shape_changed();
  sc->is_singleton_of = orig + 1;
  /* the binding's type is the LAST link: retarget on every addition */
  sg_retarget(c, wnode, snm, newci);
  for (int i = 0; i < m->n; i++) if (m->wkey[i] == wnode) { m->wci[i] = newci; return newci; }
  if (m->n >= m->cap) {
    m->cap = m->cap ? m->cap * 2 : 8;
    m->wkey = sp_xrealloc(m->wkey, sizeof(int) * (size_t)m->cap);
    m->wci = sp_xrealloc(m->wci, sizeof(int) * (size_t)m->cap);
  }
  m->wkey[m->n] = wnode; m->wci[m->n] = newci; m->n++;
  return newci;
}

static int sg_get_or_make(Compiler *c, SgMap *m, int wnode, int parent_ci) {
  int cur = sg_map_last(m, wnode);
  if (cur >= 0) return cur;
  char snm[128];
  snprintf(snm, sizeof snm, "%s__sg_%s", c->classes[parent_ci].name ? c->classes[parent_ci].name : "Obj", comp_node_tag(c, wnode));
  ClassInfo *sc = comp_class_new(c, snm, wnode);
  int newci = (int)(sc - c->classes);
  sc->parent = parent_ci;
  comp_class_shape_changed();
  sc->is_singleton_of = parent_ci + 1;
  /* retarget the `= Parent.new(...)` receiver to the synthesized class so the
     binding's type becomes ty_object(newci) and .new builds it. */
  sg_retarget(c, wnode, snm, newci);
  if (m->n >= m->cap) { m->cap = m->cap ? m->cap * 2 : 8; m->wkey = sp_xrealloc(m->wkey, sizeof(int) * (size_t)m->cap); m->wci = sp_xrealloc(m->wci, sizeof(int) * (size_t)m->cap); }
  m->wkey[m->n] = wnode; m->wci[m->n] = newci; m->n++;
  return newci;
}

/* The binding a singleton node targets: fills *bk / *rn / *owner (the
   enclosing scope, but for a constant) and returns the receiver node, or -1. */
static int sg_binding(Compiler *c, int id, int recv, int *bk, const char **rn, Scope **owner) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return -1;
  NodeKind rk = nt_kind(nt, recv);
  switch (rk) {
    case NK_ConstantReadNode: *bk = SG_CONST; break;
    case NK_LocalVariableReadNode: *bk = SG_LOCAL; break;
    case NK_InstanceVariableReadNode: *bk = SG_IVAR; break;
    case NK_ClassVariableReadNode: *bk = SG_CVAR; break;
    case NK_GlobalVariableReadNode: *bk = SG_GVAR; break;
    default: return -1;
  }
  *rn = key_name(c, recv);
  if (!*rn) return -1;
  if (*bk == SG_CONST && const_node_class_index(c, recv) >= 0) return -1;  /* class method */
  /* the local's binding scope is the node's ENCLOSING scope (the receiver read
     is walked under the method/call scope, so its own nscope is wrong). */
  *owner = *bk == SG_CONST ? NULL : comp_scope_of(c, id);
  return recv;
}

static void ensure_module_attr_defs(Compiler *c, int mod_id);
static void class_note_included_mod(Compiler *c, int ci, int mod_ci) {
  ClassInfo *cif = &c->classes[ci];
  for (int m = 0; m < cif->nincluded_mods; m++)
    if (cif->included_mods[m] == mod_ci) return;
  SP_VEC_ENSURE(cif->included_mods, cif->cincluded_mods, cif->nincluded_mods + 1, 4);
  cif->included_mods[cif->nincluded_mods++] = mod_ci;
  c->mixin_gen++;
}
static void class_note_prepended_mod(Compiler *c, int ci, int mod_ci) {
  ClassInfo *cif = &c->classes[ci];
  for (int m = 0; m < cif->nprepended_mods; m++)
    if (cif->prepended_mods[m] == mod_ci) return;
  SP_VEC_ENSURE(cif->prepended_mods, cif->cprepended_mods, cif->nprepended_mods + 1, 4);
  cif->prepended_mods[cif->nprepended_mods++] = mod_ci;
  c->mixin_gen++;
}

/* The name the program wrote for slot lv of scope scope_idx: a parameter's
   (scope_add_param), else the written name of the first local write of the
   slot the program has, else the slot's own. A local is interned by name, so
   no one place gives its LocalVar the name; the write nodes carry it. */
const char *scope_local_wname(Compiler *c, int scope_idx, const LocalVar *lv) {
  if (lv->wname) return lv->wname;
  for (int id = comp_lvw_first_sc(c, scope_idx, lv->name); id >= 0; id = comp_lvw_next_sc(c, id)) {
    const char *nm = nt_str(c->nt, id, "name");
    if (c->nscope[id] == scope_idx && nm && sp_streq(nm, lv->name)) return nt_wname(c->nt, id);
  }
  return lv->name;
}

/* Copy the method shape of src into the clone dst: its yield flag, its
   parameter layout (names, defaults, required count, rest/post/kwrest slots),
   its &block, and the define_method loop substitution. Runs once the clone
   exists, before its body is walked (a proc-form clone's) or after (an
   include's); the parameters are interned as param locals so
   infer_param_types can update their types. The copies an include, a
   prepend, an extend, a class-method specialization, an alias and a
   yielding method's proc-form clone make take the whole shape from here:
   listing the fields by hand, they dropped the loop substitution, and the
   body read the loop variable as an unset local (nil) instead of the
   literal. */
void scope_copy_method_shape(Scope *dst, Scope *src) {
  dst->yields = src->yields;
  dst->nrequired = src->nrequired;
  dst->rest_idx = src->rest_idx;
  dst->kwrest_idx = src->kwrest_idx;
  /* a block's closure over its definer's def's locals is part of its shape (scope_env_link) */
  if (src->env_host && !dst->env_host) {
    dst->env_host = src->env_host;
    dst->nenv_names = src->nenv_names;
    dst->env_names = sp_xmalloc(sizeof *dst->env_names * (size_t)src->nenv_names);
    memcpy(dst->env_names, src->env_names, sizeof *dst->env_names * (size_t)src->nenv_names);
  }
  dst->accessor_of = src->accessor_of;
  dst->super_of = src->super_of;
  /* (a copy of a method the compiler wrote is one the program did not write either) */
  dst->unwritten = src->unwritten;
  dst->alias_of = src->alias_of ? sp_xstrdup(src->alias_of) : NULL;
  /* A copied &block has the same Proc-or-NULL ABI as the original. It is
     outside pnames, so copying the positional/keyword locals does not
     register it. Seed it before inference; otherwise the body walk leaves an
     ordinary UNKNOWN local which late widening turns into POLY. Reassignments
     already use a separate local from desugar_blk_param_writes. */
  if (src->blk_param) {
    dst->blk_param = sp_xstrdup(src->blk_param);
    if (dst->blk_param[0]) {
      LocalVar *lv = scope_local_intern(dst, dst->blk_param);
      const LocalVar *sb = scope_local(src, src->blk_param);
      lv->is_param = 1;
      lv_set_wname(lv, sb ? sb->wname : NULL);
      lv_set_type(lv, TY_PROC);
    }
  }
  { dst->nparams = src->nparams; comp_touch_scope(dst->idx); }
  /* the posts after a rest are part of the layout: a copy without them laid
     `super(1)` into an included `def m(*r, p1)` out as if the rest came
     last, the 1 into the rest and p1 left its zero */
  dst->npost_rest = src->npost_rest;
  if (src->nparams <= 0) return;
  dst->pnames = sp_xmalloc(sizeof(char *) * (size_t)src->nparams);
  dst->pdefault = sp_xmalloc(sizeof(int) * (size_t)src->nparams);
  dst->pcap = src->nparams;
  for (int p = 0; p < src->nparams; p++) {
    dst->pnames[p] = src->pnames[p] ? sp_xstrdup(src->pnames[p]) : NULL;
    dst->pdefault[p] = src->pdefault ? src->pdefault[p] : -1;
  }
  for (int p = 0; p < src->nparams; p++) {
    if (dst->pnames[p]) {
      LocalVar *lv = scope_local_intern(dst, dst->pnames[p]);
      const LocalVar *sp = scope_local(src, dst->pnames[p]);
      lv->is_param = 1;
      lv_set_wname(lv, sp ? sp->wname : NULL);
      /* A splat / double-splat parameter is typed by construction when the
         source scope is built (a poly array / a hash), not by any call site,
         so nothing re-derives it for the clone: carry it over. Left UNKNOWN,
         `*args` in a method transplanted by `extend`/`include` typed every
         use of args as nothing and the method's return with it. */
      if (p == src->rest_idx || p == src->kwrest_idx) {
        LocalVar *sv = scope_local(src, dst->pnames[p]);
        /* (a rest typed from the calls that splice the source is the source's
           own, spliced_rest_join: the copy's calls decide the copy's) */
        int spliced = sv && p == src->rest_idx && !sv->rbs_seeded &&
                      (sv->type == TY_INT_ARRAY || sv->type == TY_FLOAT_ARRAY || sv->type == TY_STR_ARRAY);
        if (sv && lv->type == TY_UNKNOWN) lv_set_type(lv, spliced ? TY_POLY_ARRAY : sv->type);
      }
    }
  }
}

typedef enum {
  SCM_NONE             = 0,
  SCM_FAIL_ON_CLONE    = 1 << 0, /* return -1 without creating scope if body clone fails */
  SCM_COPY_SHADOW      = 1 << 1, /* comp_scope_copy_shadow(c, dst_idx, src_idx, NULL) */
  SCM_DESUGAR_BUILTIN  = 1 << 2, /* desugar_included_self_class/bare_builtin before walk_scope */
  SCM_MARK_INC_CLONE   = 1 << 3, /* set g_inc_did_clone = 1 when body or defaults are cloned */
  SCM_COPY_REACHABLE   = 1 << 4, /* dst->reachable = src->reachable */
  SCM_SET_REACHABLE    = 1 << 5, /* dst->reachable = 1 */
  SCM_COPY_PARAM_TYPES = 1 << 6, /* seed dst param locals with src param types */
} ScopeCloneFlags;

/* Clone method scope `src_idx` into class `dst_ci` under `dst_name` (instance
   or class method per `is_cmethod`): allocate the new scope, clone and re-walk
   its body under `dst_ci`, copy its parameter/method shape, and clone its
   default expressions into the new scope. Returns the new scope index, or -1
   when SCM_FAIL_ON_CLONE is set and body cloning fails. */
static int scope_clone_method(Compiler *c, int src_idx, int dst_ci,
                              const char *dst_name, int is_cmethod,
                              unsigned flags) {
  NodeTable *nt = (NodeTable *)c->nt;
  int src_body = c->scopes[src_idx].body;
  int nb = -1;
  if (flags & SCM_FAIL_ON_CLONE) {
    if (src_body >= 0) {
      nb = nt_clone_subtree(nt, src_body);
      if (nb < 0) return -1;
    }
    comp_grow_node_arrays(c);
  }
  Scope *dst = comp_scope_new(c, dst_name, c->scopes[src_idx].def_node);
  int dst_idx = (int)(dst - c->scopes);
  Scope *src = &c->scopes[src_idx];   /* comp_scope_new may realloc */
  if (flags & SCM_COPY_SHADOW) comp_scope_copy_shadow(c, dst_idx, src_idx, NULL);
  if (!(flags & SCM_FAIL_ON_CLONE) && src->body >= 0) {
    nb = nt_clone_subtree(nt, src->body);
    if (nb >= 0) {
      comp_grow_node_arrays(c);
      src = &c->scopes[src_idx];
      dst = &c->scopes[dst_idx];
    }
  }
  if (nb >= 0) {
    dst->body = nb;
    dst->class_id = dst_ci;
    dst->is_cmethod = is_cmethod;
    comp_touch_scope_shape(c, dst->idx);
    if ((flags & SCM_DESUGAR_BUILTIN) && is_builtin_reopen(c->classes[dst_ci].name)) {
      desugar_included_self_class(c, nb, c->classes[dst_ci].name);
      desugar_included_bare_builtin(c, nb, c->classes[dst_ci].name);
    }
    walk_scope(c, nb, dst_idx, dst_ci);
    src = &c->scopes[src_idx];
    dst = &c->scopes[dst_idx];
    if (flags & SCM_MARK_INC_CLONE) c->an.inc_did_clone = 1;
  } else {
    dst->body = src->body;
    dst->class_id = dst_ci;
    dst->is_cmethod = is_cmethod;
    comp_touch_scope_shape(c, dst->idx);
  }
  if (flags & SCM_COPY_REACHABLE) { dst->reachable = src->reachable; comp_touch_scope(dst->idx); }
  else if (flags & SCM_SET_REACHABLE) { dst->reachable = 1; comp_touch_scope(dst->idx); }
  scope_copy_method_shape(dst, src);
  if (flags & SCM_COPY_PARAM_TYPES) {
    /* The copy's parameter locals carry the original's types. A method
       that just hands its parameter to `super` reads none of them
       (`def render(text) = "[#{super}]"`), so nothing in the cloned body
       types them; the caller then passed the argument's own type, which the
       emitted signature, typed poly, did not accept (#3951). */
    for (int p = 0; p < dst->nparams; p++) {
      if (!dst->pnames[p]) continue;
      LocalVar *sp_lv = scope_local(src, dst->pnames[p]);
      LocalVar *dp = scope_local(dst, dst->pnames[p]);
      if (sp_lv && dp && dp->type == TY_UNKNOWN) lv_set_type(dp, sp_lv->type);
    }
  }
  if (scope_own_defaults(c, dst_idx) && (flags & SCM_MARK_INC_CLONE)) c->an.inc_did_clone = 1;
  return dst_idx;
}

/* A copy of instance method scope ms in class newci under the name nm: its
   body cloned and walked under newci, so implicit-self calls (and ivar
   reads) re-attribute to it, not to the class the method is in (a shared
   body would resolve `name` against that one), with the original's shape
   and defaults. The new scope's index. */
static int scope_copy_to_class(Compiler *c, int ms, int newci, const char *nm, int sg) {
  return scope_clone_method(c, ms, newci, nm, sg,
                            SCM_COPY_SHADOW | SCM_COPY_REACHABLE | SCM_COPY_PARAM_TYPES);
}

/* Copy module `mod_ci`'s instance methods onto subclass `newci` (obj.extend). */
static void sg_transplant_module(Compiler *c, int mod_ci, int newci) {
  /* Record the membership the way `include` does, so the extended object
     answers is_a?(Mod) -- it reported false, because only the methods were
     transplanted and nothing said the synthesized subclass was a member
     (#4080). */
  class_note_included_mod(c, newci, mod_ci);
  if (mod_ci >= 0 && mod_ci < c->nclasses && newci >= 0 && newci < c->nclasses) {
    ClassInfo *mod = &c->classes[mod_ci];
    ClassInfo *dst = &c->classes[newci];
    for (int r = 0; r < mod->nreaders; r++) {
      char ivname[256];
      snprintf(ivname, sizeof ivname, "@%s", mod->readers[r]);
      comp_ivar_intern(dst, ivname, IVS_INST);
      comp_add_reader(dst, mod->readers[r]);
    }
    for (int w = 0; w < mod->nwriters; w++) {
      char ivname[256];
      snprintf(ivname, sizeof ivname, "@%s", mod->writers[w]);
      comp_ivar_intern(dst, ivname, IVS_INST);
      comp_add_writer(dst, mod->writers[w]);
    }
  }
  int snap = c->nscopes;
  for (int ms = 0; ms < snap; ms++) {
    Scope *src = &c->scopes[ms];
    if (src->class_id != mod_ci || src->is_cmethod || !src->name) continue;
    if (comp_method_in_class(c, newci, src->name) >= 0) continue;
    char *nm = sp_xstrdup(src->name);
    int dst_idx = scope_copy_to_class(c, ms, newci, nm, 0);
    free(nm);
    src = &c->scopes[ms];
    src->is_transplanted_source = 1;   /* the module original is copied away */
    { c->scopes[dst_idx].origin_module_ci = mod_ci + 1; comp_touch_scope(c->scopes[dst_idx].idx); }  /* #owner names the module (#3662) */
  }
}

/* The program modules an `extend` of module `mod_ci` puts in front of the object's class, nearest first, appended to
   out[0..*n): the modules it prepends (the latest first, each with its own), itself, then the modules it includes
   (the latest first, each with its own), each once. Read from the load record: this pass runs ahead of
   register_includes, which fills included_mods. */
static void sg_module_ancestry(Compiler *c, int mod_ci, int **out, int *n, int *cap, int depth) {
  if (mod_ci < 0 || mod_ci >= c->nclasses || depth > c->nclasses) return;
  for (int i = 0; i < *n; i++)
    if ((*out)[i] == mod_ci) return;
  int nm = 0;
  const LrMixin *mx = elab_class_mixins(c, mod_ci, &nm);
  for (int i = nm - 1; i >= 0; i--)
    if (mx[i].kind == LR_PREPEND && !mx[i].cond) sg_module_ancestry(c, elab_mixin_module(c, &mx[i]), out, n, cap, depth + 1);
  SP_VEC_ENSURE(*out, *cap, *n + 1, 8);
  (*out)[(*n)++] = mod_ci;
  mx = elab_class_mixins(c, mod_ci, &nm);
  for (int i = nm - 1; i >= 0; i--)
    if (mx[i].kind == LR_INCLUDE && !mx[i].cond) sg_module_ancestry(c, elab_mixin_module(c, &mx[i]), out, n, cap, depth + 1);
}

/* Stamp the node that BRINGS a synthesized singleton subclass into being with
   that subclass's index. Codegen emits the runtime activation there (the object
   carries its parent's cls_id until then, #4084) and cannot re-derive which
   subclass from the receiver: a `def obj.m` receiver is not an ordinary
   expression and carries no inferred type, which is the same reason the dsm
   call already needed its own mark. */
static void sg_mark_activation(NodeTable *nt, int id, int newci) {
  char buf[16];
  snprintf(buf, sizeof buf, "%d", newci);
  nt_node_set_str(nt, id, "sg_activates", buf);
}

/* Does this `def <recv>.m` body need a `self` -- an ivar of its own, or the
   receiver itself? Without a synthesized subclass the def falls through to the
   ordinary emitter, which gives it no self: such a body then reads its @ivars
   as the ENCLOSING class's and names an undeclared `self`. A body that touches
   neither compiles as a plain function, dead or not, which is what several
   ruby/spec examples rely on -- so only the ones that cannot are refused. */
static int sg_def_needs_self(Compiler *c, int def_id) {
  const NodeTable *nt = c->nt;
  int sc = -1;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].def_node == def_id) { sc = s; break; }
  if (sc < 0) return 0;
  for (int n = 0; n < nt->count && n < c->node_cap; n++) {
    if (c->nscope[n] != sc) continue;
    NodeKind k = nt_kind(nt, n);
    if (k == NK_SelfNode ||
        k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode ||
        k == NK_InstanceVariableOperatorWriteNode ||
        k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode ||
        k == NK_InstanceVariableTargetNode)
      return 1;
  }
  return 0;
}

/* The class an `Object.new` binding's singleton subclass stands on. Object
   has no user class to subclass, so one empty root class takes its place,
   shared by every such binding, and answers as the builtin Object wherever
   Ruby can see it (Compiler.object_standin). */
static int sg_object_standin(Compiler *c, int wnode) {
  if (c->object_standin) return c->object_standin - 1;
  ClassInfo *b = comp_class_new(c, "Object__sg_base", wnode);
  b->ruby_name_cache = sp_xstrdup("Object");
  c->object_standin = (int)(b - c->classes) + 1;
  return c->object_standin - 1;
}

/* Does the subtree at `node`, `level` blocks inside a define_method or
   define_singleton_method block, read or write a local of the code around
   that block, or yield to its block? A local's depth counts the blocks
   between it and its scope. */
static int an_block_env_walk(const NodeTable *nt, int node, int level, ANameSet *names, int *yields) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_YieldNode) {
    if (!yields) return 1;
    *yields = 1;
  }
  if ((k == NK_LocalVariableReadNode || k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode ||
       k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode || k == NK_LocalVariableTargetNode) &&
      nt_int(nt, node, "depth", 0) >= level) {
    if (!names) return 1;
    aname_add(names, nt_str(nt, node, "name"));
  }
  int inner = (nt_is_block_kind(k)) ? level + 1 : level;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (an_block_env_walk(nt, _ch, inner, names, yields)) return 1; }
  return 0;
}
int an_block_captures(const NodeTable *nt, int node, int level) {
  return an_block_env_walk(nt, node, level, NULL, NULL);
}
/* ...the names of those locals into `names`, and in *yields whether the subtree yields
   (the environment a define_method block closes over: scope_env_link). The names one
   block binds carry the block's tag (a slot), so a name the block reads from the
   method is never one it binds too. */
void an_block_env(const NodeTable *nt, int block, ANameSet *names, int *yields) {
  *yields = 0;
  (void)an_block_env_walk(nt, block, 0, names, yields);
}
const char *an_block_env_gap(const NodeTable *nt, int block) {
  ANameSet none = {0};
  int yields;
  an_block_env(nt, block, &none, &yields);
  free(none.v);
  return yields ? "yields to that method's block" : NULL;
}

/* Can `obj.define_singleton_method(name) { ... }` become a method of the
   object's synthesized class? Its name has to be written out (a Symbol or a
   String literal), and its block becomes a method body, which has none of
   the locals or the block of the code around the call. */
static int sg_dsm_transplantable(const NodeTable *nt, int id) {
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode))
    return 0;
  return !an_block_captures(nt, nt_ref(nt, id, "block"), 0);
}

/* Is `v` an expression whose value is a class: a class's own constant, or a
   builder of one (Class.new, Module.new, Struct.new, Data.define)? */
static int sg_class_value(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  NodeKind k = nt_kind(nt, v);
  if (nt_is_const_ref_kind(k)) {
    const char *cn = nt_str(nt, v, "name");
    return cn && (const_node_class_index(c, v) >= 0 || is_builtin_class_name(cn));
  }
  if (k != NK_CallNode) return 0;
  int r = nt_ref(nt, v, "receiver");
  NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NilNode;
  return (nt_is_const_ref_kind(rk)) &&
         is_class_builder(nt_str(nt, r, "name"), nt_str(nt, v, "name"));
}

/* Does constant `name` hold a class, whose `def NAME.m` is a class method:
   is every write of it in the program a plain `NAME = <class>`
   (sg_class_value)? One the program never writes is a builtin's: a class
   (Mutex, Encoding) but for the objects ARGV, ENV, the standard streams and
   RUBY_*. */
static int sg_const_holds_class(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  int writes = 0;
  for (int w = 0; w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    const char *wn;
    if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode ||
        k == NK_ConstantOperatorWriteNode || k == NK_ConstantTargetNode)
      wn = nt_str(nt, w, "name");
    else if (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
             k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode ||
             k == NK_ConstantPathTargetNode) {
      /* `M::NAME = ...` names the same constant a `def NAME.m` in M reads */
      int t = nt_ref(nt, w, "target");
      wn = t >= 0 ? nt_str(nt, t, "name") : nt_str(nt, w, "name");
    }
    else continue;
    if (!wn || !sp_streq(wn, name)) continue;
    if ((k != NK_ConstantWriteNode && k != NK_ConstantPathWriteNode) ||
        !sg_class_value(c, nt_ref(nt, w, "value"))) return 0;
    writes++;
  }
  if (writes) return 1;
  return !is_runtime_const_name(name);
}

/* The innermost `def` whose body holds `id`, or -1 */
static int sg_enclosing_def(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  Scope *s = comp_scope_of(c, id);
  /* the scope walk_scope gave the node: a method's, or a body's; it read
     every node of the program per `def self.m` before, quadratic in the
     program (make scale-test) */
  return (s && s->def_node >= 0 && s->def_node != id && nt_kind(nt, s->def_node) == NK_DefNode) ? s->def_node : -1;
}

/* The class a singleton definition on a receiver no binding traces lands on:
   no object is of it, so no call reaches the method (the definition is the one
   object's, whichever that is), and a bare call of its name at the top level
   is the NameError it is in CRuby. Made when the first is parked. Named from
   the node, as the other classes the pass synthesizes are (sg_get_or_make), so
   a class the program writes cannot share its C name. */
static int sg_parked_class(Compiler *c, int node) {
  if (!c->sg_parked) {
    char nm[128];
    snprintf(nm, sizeof nm, "Object__sg_parked_%s", comp_node_tag(c, node));
    ClassInfo *k = comp_class_new(c, nm, node);
    k->ruby_name_cache = sp_xstrdup("Object");
    c->sg_parked = (int)(k - c->classes) + 1;
  }
  return c->sg_parked - 1;
}

/* Move the method scope whose def_node is `node` onto class ci as an instance
   method. */
static void sg_reattach_scope(Compiler *c, int node, int ci) {
  for (int ds = 1; ds < c->nscopes; ds++) {
    if (c->scopes[ds].def_node == node) {
      { c->scopes[ds].class_id = ci; comp_touch_scope_shape(c, c->scopes[ds].idx); }
      { c->scopes[ds].is_cmethod = 0; comp_touch_scope_shape(c, c->scopes[ds].idx); }
      break;
    }
  }
}

/* A plain def of name on the object after a `private def` of it (in the
   same body, a later `class << obj`, `def obj.m`, define_singleton_method)
   is public again: the passes visit the nodes in program order, so the last
   one sets the visibility, as CRuby's last definition does. */
static void sg_vis_public(Compiler *c, int ci, const char *name) {
  if (!name || comp_method_vis(&c->classes[ci], name) == SP_VIS_PUBLIC) return;
  comp_method_vis_set(&c->classes[ci], name, SP_VIS_PUBLIC);
  comp_class_shape_changed();
}

/* `private def m` / `protected def m` / `public def m` as a statement of a
   `class << obj` body: the def is the visibility call's argument. It moves
   onto the traced singleton class with the visibility the call gives it, so
   the method stays the object's own. Inside a method of the body the call
   runs only when that method runs, so the def stays where the walk filed it. */
static void sg_reattach_vis_def(Compiler *c, int node, int ci, int self_obj) {
  const NodeTable *nt = c->nt;
  if (self_obj || nt_ref(nt, node, "receiver") >= 0 || nt_ref(nt, node, "block") >= 0) return;
  const char *vn = nt_str(nt, node, "name");
  int bv = vn ? visibility_of_name(vn) : 0;
  if (bv <= BVIS_MODULE_FUNCTION) return;
  int vc; const int *vv = nt_call_args(nt, node, &vc);
  if (vc != 1 || nt_kind(nt, vv[0]) != NK_DefNode || nt_ref(nt, vv[0], "receiver") >= 0) return;
  const char *dn = nt_str(nt, vv[0], "name");
  if (!dn) return;
  sg_reattach_scope(c, vv[0], ci);
  comp_method_vis_set(&c->classes[ci], dn,
                      bv == BVIS_PRIVATE ? SP_VIS_PRIVATE : bv == BVIS_PROTECTED ? SP_VIS_PROTECTED : SP_VIS_PUBLIC);
  comp_class_shape_changed();
}

/* Move each def the body of a `class << obj` makes, wherever in it the def
   stands (under an `if`); a class or module body in it has its own. A def
   that is a visibility call's argument (`private def m`) moves with the
   visibility the call gives it (sg_reattach_vis_def); a def in any other
   call stays where the walk filed it, except on the parked class. A def
   with a receiver (`def Foo.m` in a method of the body, which defines
   Foo's own class method when the method runs) moves only onto the parked
   class too: on a traced
   singleton class it is no instance method of the object and would lose
   Foo.m. Nothing of a parked body runs, so there all of it goes. But a
   `def self.m` in a method that moved (`self_obj`: the innermost def around
   it is a method of the object) defines the object's own method when that
   method runs, so it moves with it; directly in the body its self is the
   singleton class, and in `def Foo.m` it is Foo. */
static void sg_reattach_body_defs(Compiler *c, int node, int ci, int top, int self_obj) {
  const NodeTable *nt = c->nt;
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (!top && (nt_is_module_body_kind(k))) return;
  if (k == NK_CallNode && ci != c->sg_parked - 1) {
    sg_reattach_vis_def(c, node, ci, self_obj);
    return;
  }
  if (k == NK_DefNode) {
    int recv = nt_ref(nt, node, "receiver"), top_obj = self_obj;
    self_obj = recv < 0 || ci == c->sg_parked - 1 ||
               (self_obj && nt_kind(nt, nt_def_receiver(nt, recv)) == NK_SelfNode);
    if (self_obj) sg_reattach_scope(c, node, ci);
    if (recv < 0 && !top_obj && ci != c->sg_parked - 1) sg_vis_public(c, ci, nt_str(nt, node, "name"));
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) sg_reattach_body_defs(c, _ch, ci, 0, self_obj); }
}

/* Move the method scopes a singleton node made onto class ci: the scope whose
   def_node is the node (a def, a define_singleton_method), or each def in the
   body of a `class << obj` (as instance methods, like the def obj.m they
   spell). */
static void sg_reattach_scopes(Compiler *c, int id, int ci, int is_scls) {
  if (is_scls) sg_reattach_body_defs(c, nt_ref(c->nt, id, "body"), ci, 1, 0);
  else {
    sg_reattach_scope(c, id, ci);
    if (ci == c->sg_parked - 1) return;
    const NodeTable *nt = c->nt;
    int a = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "arguments") : -1, an = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
    NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NONE;
    sg_vis_public(c, ci, nt_kind(nt, id) == NK_DefNode ? nt_str(nt, id, "name") :
                         ak == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                         ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL);
  }
}

void register_singleton_defs(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  /* not const: the pass marks a resolved dsm call on the node itself */
  NodeTable *nt = (NodeTable *)c->nt;
  SgMap m = {0};
  /* Find `def <recv>.m`, `<recv>.define_singleton_method(:m){}`, and
     `<recv>.extend(Mod)` whose receiver is a constant or local that statically
     holds one user object. Group by the binding so they share one synthesized
     subclass; a non-traceable receiver keeps today's behavior. */
  for (int id = 0; id < nt->count; id++) {
    NodeKind idk = nt_kind(nt, id);
    int recv, is_extend = 0, is_dsm = 0, is_scls = 0, dsm_stays = 0;
    if (idk == NK_DefNode) {
      recv = nt_ref(nt, id, "receiver");
      /* `def (obj).m` is `def obj.m`: a variable, or a constant that may
         hold an object, binds the same way unwrapped. Self and a class's
         constant stay as the walk filed them.
         `def (self).m`, `def (Foo).m`: the receiver inside its parentheses
         has one direct-expression body; inner parentheses hold statements. */
      int ur = nt_def_receiver(nt, recv);
      NodeKind uk = ur >= 0 && ur != recv ? nt_kind(nt, ur) : NK_NilNode;
      if (nt_is_lvar_or_ivar_read_kind(uk) ||
          uk == NK_ClassVariableReadNode || uk == NK_GlobalVariableReadNode ||
          (uk == NK_ConstantReadNode && nt_str(nt, ur, "name") &&
           const_node_class_index(c, ur) < 0 &&
           !sg_const_holds_class(c, nt_str(nt, ur, "name")))) {
        nt_node_set_ref(nt, id, "receiver", ur);
        recv = ur;
      }
    }
    else if (idk == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      if (cn && sp_streq(cn, "define_singleton_method")) {
        recv = nt_ref(nt, id, "receiver"); is_dsm = 1;
        /* only a real dsm with a block is a singleton def, and only one
           whose block can stand as a method of the object's class joins it */
        if (nt_ref(nt, id, "block") < 0) continue;
        dsm_stays = !sg_dsm_transplantable(nt, id);
      }
      else if (cn && sp_streq(cn, "extend")) { recv = nt_ref(nt, id, "receiver"); is_extend = 1; }
      else continue;
    }
    else if (idk == NK_SingletonClassNode) {
      /* `class << obj; def m; ...; end; end` -- the block form of def obj.m.
         `class << self` / `class << <Class>` are class-method sugar handled in
         walk_scope; only an instance const/local receiver routes here. */
      recv = nt_ref(nt, id, "expression"); is_scls = 1;
    }
    else continue;

    int bk = SG_LOCAL; const char *rn = NULL; Scope *owner = NULL;
    if (sg_binding(c, id, recv, &bk, &rn, &owner) < 0) {
      /* `def (expr).m`: the value of an expression, a call's or an element
         read out of a collection, has no binding to trace to a `new` at all.
         The walk filed the def as a method of the enclosing class, which no
         call on the object reaches. Left alone: self, a class's constant and
         `self.class`, in parentheses or not, which name that class. */
      if (recv < 0) continue;
      int ur = nt_def_receiver(nt, recv);
      NodeKind rk = ur >= 0 ? nt_kind(nt, ur) : NK_SelfNode;
      const char *un = rk == NK_CallNode ? nt_str(nt, ur, "name") : NULL;
      int self_class = un && sp_streq(un, "class") &&
                       (nt_ref(nt, ur, "receiver") < 0 || nt_kind(nt, nt_ref(nt, ur, "receiver")) == NK_SelfNode);
      if (idk == NK_DefNode && rk != NK_SelfNode && rk != NK_ConstantReadNode &&
          rk != NK_ConstantPathNode && !self_class)
        nt_pass_flag_set(nt, id, NT_PF_SG_UNTRACED_REFUSED);
      /* `def self.m` in an instance method of a reopened builtin (String,
         Array) is the one object's: the walk filed it as a class method,
         which no call on the object reaches. In a user class's instance
         method it is marked, and a call that would reach it is refused
         (refuse_self_singleton_calls, #11157); the def itself compiles,
         as a method nobody calls does. */
      if (idk == NK_DefNode && rk == NK_SelfNode && !nt_int(nt, id, "bce_class_self", 0)) {
        int ed = sg_enclosing_def(c, id), es = -1;
        for (int k = 0; ed >= 0 && k < c->nscopes && es < 0; k++) if (c->scopes[k].def_node == ed) es = k;
        int eci = es >= 0 ? c->scopes[es].class_id : -1;
        if (eci >= 0 && !c->scopes[es].is_cmethod && c->classes[eci].name &&
            is_builtin_class_name(c->classes[eci].name))
          nt_pass_flag_set(nt, id, NT_PF_SG_UNTRACED_REFUSED);
        else if (eci >= 0 && !c->scopes[es].is_cmethod)
          nt_node_set_int(nt, id, "sg_self_in_method", 1);
      }
      continue;
    }
    int parent_ci = -1;
    int wnode = sg_single_new_write(c, rn, bk, owner, id, &parent_ci);
    /* the call on one object is refused where it runs, and the method the walk
       made of its block is no method of the top level or of the class around it */
    if (dsm_stays) {
      if (!(bk == SG_CONST ? sg_const_holds_class(c, rn) : is_reopen_self_name(rn)) &&
          (parent_ci < 0 || comp_method_in_chain(c, parent_ci, "define_singleton_method", NULL) < 0))
        sg_reattach_scopes(c, id, sg_parked_class(c, id), 0);
      continue;
    }
    if (wnode < 0 && bk == SG_LOCAL && parent_ci != -2 && parent_ci != -3)
      wnode = sg_block_param_new(c, id, rn, &parent_ci);
    if (parent_ci == -2 || parent_ci == -3) {
      const char *mn = idk == NK_DefNode ? nt_str(nt, id, "name") : NULL;
      if (idk == NK_DefNode && mn && sp_streq(mn, "to_a")) {
        int si = -1;
        for (int ds = 1; ds < c->nscopes; ds++)
          if (c->scopes[ds].def_node == id) { si = ds; break; }
        if (si < 0 || c->scopes[si].nparams != 0 || c->scopes[si].blk_param ||
            c->scopes[si].yields || sg_def_needs_self(c, id)) {
          unsupported_feature(c, id, "BasicObject singleton to_a with arguments, a block, or self");
          continue;
        }
        char scope_id[16]; snprintf(scope_id, sizeof scope_id, "%d", si);
        nt_node_set_str(nt, id, "sg_basic_to_a", scope_id);
        char symbol[64]; snprintf(symbol, sizeof symbol, "sg_basic_to_a_%d_body", si);
        c->scopes[si].c_name = sp_xstrdup(symbol);
        continue;
      }
      /* An Object.new gets the same synthesized subclass as a user object,
         standing on a class that answers as Object. BasicObject.new has no
         such class: it lacks Object's methods, which a user class inherits.
         Nor does a program whose reopened Object or BasicObject defines
         initialize, which Object.new runs and the stand-in's constructor
         would not. Its
         `extend` stays refused: a module's own hooks and includes are not
         carried onto the object (sg_transplant_module). Let the usual
         untraceable receiver path reject methods that need a real self. */
      int oci = comp_core_class(c, CORE_OBJECT), bci = comp_core_class(c, CORE_BASIC_OBJECT);
      if (parent_ci == -2 && wnode >= 0 && !is_extend &&
          (oci < 0 || comp_method_in_class(c, oci, "initialize") < 0) &&
          (bci < 0 || comp_method_in_class(c, bci, "initialize") < 0))
        parent_ci = sg_object_standin(c, wnode);
      else {
        parent_ci = -1;
        wnode = -1;
      }
    }
    /* an earlier `def obj.m` has already pointed an Object.new at its
       singleton class: its extend stays refused all the same */
    if (wnode >= 0 && is_extend && c->object_standin) {
      int root = parent_ci;
      for (int d = 0; d < 64 && root >= 0 && c->classes[root].is_singleton_of; d++)
        root = c->classes[root].is_singleton_of - 1;
      if (root == c->object_standin - 1) wnode = -1;
    }
    if (wnode < 0) {
      /* Not traceable to one `new` of a user class, so there is no subclass to
         synthesize. A `def <recv>.m` then fell through to the ordinary def
         emitter, which has no singleton to attach it to: the body came out as
         a plain function of the enclosing scope, with `self` undeclared and
         its `@ivars` read as the enclosing class's. Say so here rather than
         letting the C compiler report it against generated code (#4169).
         extend / define_singleton_method keep their own fallbacks. */
      /* Refused where it is emitted -- the def statement and the method's
         own body (sg_refused_def) -- so --defer-refusals defers it to the
         method that defines it: refused here, ahead of emission, it stopped
         the build of a program that never runs the line (activerecord's
         Explain#exec_explain, `def str.inspect; self; end`). */
      /* A body that needs no self compiled before as a plain function that
         nothing calls, so the program ran on as if the def were not there:
         `def str.==(o) = false` and then `str == other` answered String's
         own true. CRuby calls the singleton method, so that is a wrong
         answer, refused the same way. A constant that holds a class
         (`def Mutex.helper`, sg_const_holds_class) takes a class method;
         `__self` is a builtin reopening's own receiver: its class in the
         class body, one instance inside a method (`def self.m` there). */
      /* a constant that holds a class, or a builtin reopening's receiver
         (`__self`), keeps the class-method filing the walk gave it */
      int class_side = bk == SG_CONST ? sg_const_holds_class(c, rn) : is_reopen_self_name(rn);
      int refused = 0;
      if (idk == NK_DefNode && !is_extend && !is_dsm && !is_scls) {
        if (sg_def_needs_self(c, id)) {
          nt_node_set_int(nt, id, "sg_needs_self_refused", 1);
          refused = 1;
        }
        else if (!class_side || (bk != SG_CONST && sg_enclosing_def(c, id) >= 0)) {
          nt_pass_flag_set(nt, id, NT_PF_SG_UNTRACED_REFUSED);
          refused = 1;
        }
      }
      /* ...and the method it made does not stay a method of the top level or
         of the enclosing class, where a bare call or respond_to? finds a
         method CRuby defines on the one object only */
      if (refused || ((is_dsm || is_scls) && !class_side))
        sg_reattach_scopes(c, id, sg_parked_class(c, id), is_scls);
      continue;   /* not statically traceable: left to the refusals above */
    }
    /* `def @a.m` / `def @@a.m` / `def a.m`: the receiver is read where the
       def stands, as the activation reads it, not in the method the walk put
       it under, whose class is now the singleton (a local a block captures
       is a cell there) */
    if ((bk == SG_IVAR || bk == SG_CVAR) && recv < c->node_cap) c->nscope[recv] = c->nscope[id];
    /* a user-defined method of the singleton name is that method, not the
       machinery (#2652). */
    if (is_dsm && comp_method_in_chain(c, parent_ci, "define_singleton_method", NULL) >= 0) continue;

    if (is_extend) {
      /* A user-defined `extend`/`define_singleton_method` of the same name is
         that method, not the singleton machinery (#2652) -- leave it alone. */
      if (comp_method_in_chain(c, parent_ci, "extend", NULL) >= 0) continue;
      /* Every argument must be a known module/class constant; otherwise this is
         not a compile-time-resolvable extend (a runtime value, an Integer). */
      int an; const int *args = nt_call_args(nt, id, &an);
      if (an == 0) continue;
      int all_mods = 1;
      for (int j = 0; j < an; j++) {
        NodeKind ak = nt_kind(nt, args[j]);
        if ((!nt_is_const_ref_kind(ak)) ||
            const_node_class_index(c, args[j]) < 0) { all_mods = 0; break; }
        /* the module's `self.extended` hook runs at the call, which a
           compile-time transplant has no place for */
        if (comp_cmethod_in_chain(c, const_node_class_index(c, args[j]), "extended", NULL) >= 0) {
          all_mods = 0; break;
        }
      }
      if (!all_mods) continue;
      /* One link per module, in argument order, so `extend(A, B)` leaves B
         nearest the object -- CRuby's ancestry. The statement activates the
         last link; the earlier ones are reached through it. */
      /* `extend(A, B)` leaves A nearest the object (CRuby inserts the list so
         the FIRST argument ends up closest), so build the links back to front:
         the last one made is the one the binding points at. */
      /* A module the extended one includes or prepends gets a link of its own too, behind it or in front of it as
         in CRuby's ancestry, so a `super` from one reaches the next. */
      int newci = -1;
      for (int j = an - 1; j >= 0; j--) {
        int *anc = NULL, na = 0, acap = 0;
        sg_module_ancestry(c, const_node_class_index(c, args[j]), &anc, &na, &acap, 0);
        for (int i = na - 1; i >= 0; i--) {
          newci = sg_chain_link(c, &m, wnode, parent_ci);
          sg_transplant_module(c, anc[i], newci);
        }
        free(anc);
      }
      sg_mark_activation(nt, id, newci);
      continue;
    }
    int newci = sg_get_or_make(c, &m, wnode, parent_ci);
    sg_mark_activation(nt, id, newci);
    /* reattach every DefNode in a singleton-class body, or the scope of a def
       or a dsm. The generic walk already created each as a (receiverless)
       scope; only class_id/is_cmethod need flipping, exactly like def obj.m. */
    sg_reattach_scopes(c, id, newci, is_scls);
    if (is_scls) continue;
    /* Mark the dsm CALL as compile-time resolved. The emitter cannot re-derive
       this from the receiver's type: a local that also carries a `def obj.m`
       widens to poly, and reading it back as "not a singleton subclass" sent
       the call to the unsupported-feature diagnostic, which stopped the build
       on a form the constant spelling compiles. */
    if (is_dsm) {
      nt_node_set_str(nt, id, "sg_resolved", "1");
      /* the call answers its name as a Symbol, a String one too */
      int an; const int *av = nt_call_args(nt, id, &an);
      if (an == 1 && nt_kind(nt, av[0]) == NK_StringNode && nt_str(nt, av[0], "content"))
        comp_sym_intern(c, nt_str(nt, av[0], "content"));
    }
  }
  free(m.wkey); free(m.wci);
  mtab_leave(c);
}

/* Is record call VAL the value of a constant path write (`A::B = Struct.new(:a)`)? */
/* The members of the record classes (`Const = Struct.new(:a, :b)`, `k =
   Data.define(:a)`), which the walk made at their writes (record_write_class):
   one ivar, reader and (Struct) writer per member, onto the class the node ->
   class map holds for the write. A class an earlier write of its name, or a
   header, already made a Struct or Data keeps the members it has. */
void register_structs(Compiler *c) {
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  for (int id = 0; id < nt->count; id++) {
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k == NK_NONE) continue;
    if (ty_k == NK_ConstantWriteNode || ty_k == NK_LocalVariableWriteNode || ty_k == NK_ConstantPathWriteNode) {
      int val = class_def_record(nt, id), ci = val >= 0 ? elab_header_class(c, id, NULL, NULL) : -1;
      if (ci < 0) continue;
      ClassInfo *cls = &c->classes[ci];
      if (!cls->is_struct && !cls->is_data) register_struct_members(c, cls, val);
    }
    /* Inline `Data.define(...).method(...)` / `Struct.new(...).method(...)`: the
       struct/data call is the receiver of another call, with no name to hold it.
       Synthesize an anon class keyed to the call node itself so the receiver
       resolution (.new / .members / .class) can find it. #2682 */
    else if (ty_k == NK_CallNode && class_def_is_record_call(nt, id)) {
      /* ...or used as a VALUE anywhere else (`p Struct.new(:a)`, an element,
         a return): the class still has to exist to be printed or passed, and
         with none registered the call reported `Struct.new` as undefined
         (#4031). Only a call some name already holds is skipped -- the
         constant and local arms above register those, keyed by the write. */
      if (!par) par = comp_parent_map(c);
      int p = par[id];
      NodeKind pk = p >= 0 ? nt_kind(nt, p) : NK_ProgramNode;
      int is_recv = p >= 0 && pk == NK_CallNode && nt_ref(nt, p, "receiver") == id;
      int is_write_value = p >= 0 &&
          (pk == NK_ConstantWriteNode || pk == NK_LocalVariableWriteNode || class_def_is_class(nt, p) ||
           (pk == NK_ConstantPathWriteNode && elab_header_class(c, p, NULL, NULL) >= 0)) &&
          (nt_ref(nt, p, "value") == id || class_def_super(nt, p) == id);
      if (is_recv || !is_write_value) {
        char an[128];
        snprintf(an, sizeof an, "StructAnon_%s", comp_node_tag(c, id));
        /* `Ns::S = Struct.new(:a)` or a branch of a constant's write
           (`S = k.new(:x)` with k a Class value that may be Struct, split on
           it): the write names the class it holds when it runs. */
        /* (so does a constant written with what a call answers, the class passed to it: `P = id(Struct.new(:a))`,
           whose method may answer its argument) */
        if (!is_recv) {
          VpUp up;
          int at = id;
          for (int hop = 0; hop < 4 && vp_climb(nt, par, at, VPS_ALL | VP_AND_LEFT, &up) == VPU_ENDED && up.parent >= 0; hop++) {
            NodeKind ak = nt_kind(nt, up.parent);
            if ((ak == NK_ConstantWriteNode || ak == NK_ConstantPathWriteNode) &&
                nt_ref(nt, up.parent, "value") == up.node) {
              nt_node_set_int((NodeTable *)nt, id, "class_new_anonymous", 2);
              break;
            }
            int call = ak == NK_ArgumentsNode ? par[up.parent] : -1;
            if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "arguments") != up.parent) break;
            at = call;
          }
        }
        ClassInfo *cls = comp_class_new(c, an, id);
        cls->is_anon_struct = 1;
        c->anon_struct_ids_valid = 0;
        register_struct_members(c, cls, id);
      }
    }
    /* class X < Struct.new(:a, :b); ... end */
    else if (class_def_is_class(nt, id)) {
      int sup = class_def_super(nt, id);
      if (!class_def_is_record_call(nt, sup)) continue;
      int ci = elab_header_class(c, id, NULL, NULL);
      if (ci >= 0) register_struct_members(c, &c->classes[ci], sup);
    }
  }
}

/* A body statement that is, or holds under an if / unless, a write of `ivname` */
static int body_stmt_assigns_civ(Compiler *c, const NodeTable *nt, int n, const char *ivname) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableTargetNode ||
      k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode ||
      k == NK_InstanceVariableOperatorWriteNode)
    return nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), ivname);
  /* `@a, @b = 1, 2`: each target, nested ones too */
  if (k == NK_MultiWriteNode || k == NK_MultiTargetNode) {
    static const char *const parts[] = { "lefts", "rights", NULL };
    for (int p = 0; parts[p]; p++) {
      int m = 0; const int *t = nt_arr(nt, n, parts[p], &m);
      for (int i = 0; i < m; i++) if (body_stmt_assigns_civ(c, nt, t[i], ivname)) return 1;
    }
    int rest = nt_ref(nt, n, "rest");
    if (rest >= 0 && nt_kind(nt, rest) == NK_SplatNode) rest = nt_ref(nt, rest, "expression");
    return body_stmt_assigns_civ(c, nt, rest, ivname);
  }
  if (k == NK_StatementsNode) {
    int m = 0; const int *st = nt_arr(nt, n, "body", &m);
    for (int i = 0; i < m; i++) if (body_stmt_assigns_civ(c, nt, st[i], ivname)) return 1;
    return 0;
  }
  if (k == NK_IfNode)
    return body_stmt_assigns_civ(c, nt, nt_ref(nt, n, "statements"), ivname) ||
           body_stmt_assigns_civ(c, nt, nt_ref(nt, n, "subsequent"), ivname);
  if (k == NK_UnlessNode)
    return body_stmt_assigns_civ(c, nt, nt_ref(nt, n, "statements"), ivname) ||
           body_stmt_assigns_civ(c, nt, nt_ref(nt, n, "else_clause"), ivname);
  if (k == NK_ElseNode) return body_stmt_assigns_civ(c, nt, nt_ref(nt, n, "statements"), ivname);
  /* a class_eval block on the body's own class: its statements are the
     body's (#10785) */
  int blk = k == NK_CallNode ? class_eval_block(nt, n) : -1;
  if (blk >= 0) {
    if (class_eval_on_body_self(c, n) && nt_ref(nt, blk, "parameters") < 0)
      return body_stmt_assigns_civ(c, nt, nt_ref(nt, blk, "body"), ivname);
  }
  return 0;
}

/* Does a body of class ci assign the class-level ivar `ivname` as one of its
   own statements (`class OK < Status; @code = 200; end`), under an if or
   unless included? */
static int body_assigns_civ(Compiler *c, int ci, const char *ivname) {
  int nb = 0;
  const LrOpen *o = elab_class_bodies(c, ci, &nb);
  for (int b = 0; b < nb; b++) {
    if (o[b].body < 0) continue;
    int n = 0; const int *st = nt_arr(c->nt, o[b].body, "body", &n);
    for (int k = 0; k < n; k++)
      if (body_stmt_assigns_civ(c, c->nt, st[k], ivname)) return 1;
  }
  /* ...or inside a statement whose value is read (`y = (@x = 9)`,
     `(@x = 9).tap { }`): a write whose way up to the body crosses no
     def, class, module or block, whose self is another */
  static const NodeKind kinds[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
                                    NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode };
  const NodeTable *nt = c->nt;
  const int *par = NULL;
  for (size_t q = 0; q < sizeof kinds / sizeof kinds[0]; q++)
    NT_FOREACH_KIND(nt, kinds[q], id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, ivname)) continue;
      if (!par) par = comp_parent_map(c);
      for (int up = par[id], hops = 0; up >= 0 && hops < 64; up = par[up], hops++) {
        NodeKind uk = nt_kind(nt, up);
        if (uk == NK_DefNode || uk == NK_ClassNode || uk == NK_ModuleNode || uk == NK_SingletonClassNode ||
            uk == NK_BlockNode || uk == NK_LambdaNode || uk == NK_ProgramNode) break;
        int hit = 0;
        for (int b = 0; b < nb && !hit; b++) hit = o[b].body == up;
        if (hit) return 1;
      }
    }
  return 0;
}

static int cmethod_names_ivar(Compiler *c, int ci, const char *ivname) {
  const NodeTable *nt = c->nt;
  static const NodeKind kinds[] = { NK_InstanceVariableReadNode, NK_InstanceVariableWriteNode,
                                    NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
                                    NK_InstanceVariableOperatorWriteNode };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
    NT_FOREACH_KIND(nt, kinds[k], id) {
      int si = c->nscope[id];
      const char *nm = nt_str(nt, id, "name");
      if (si >= 0 && si < c->nscopes && c->scopes[si].is_cmethod &&
          c->scopes[si].class_id == ci && nm && sp_streq(nm, ivname)) return 1;
    }
  return 0;
}

/* Each accessor version of a history that mixes accessors and defs
   (elab_replaced_attrs) as the method it is, `def x = @x` or
   `def x=(value) = (@x = value)` (`def self.x` on the class side), walked
   beside the call that declares it: its scope is the version's
   (elab_attr_scope), which the plan binds a call to where the accessor is
   live. On the class side the class's slot stands in at that call
   (cplan_sg_accessor); on the instance side the call is a call of the
   method. Its `@x` makes the slot the class-level ivar's on the class
   side (register_attrs), the one the def writes, and goes into the
   class's ivars now, which declare that slot, whatever the rest of the
   program names. A Struct's or a Data's member has no attr_* call and is
   not made one. */
void register_attr_versions(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0;
  ElabEntry *a = elab_replaced_attrs(c, &n);
  for (int i = 0; i < n; i++) {
    if (a[i].scope) continue;
    int w = a[i].kind == LR_WRITER, e = c->nscopes;
    char base[256], ivname[260];
    if (w ? !setter_base_name(a[i].name, base, sizeof base) : snprintf(base, sizeof base, "%s", a[i].name) >= (int)sizeof base) continue;
    snprintf(ivname, sizeof ivname, "@%s", base);
    if (comp_member_index(&c->classes[a[i].cls], ivname) >= 0) continue;   /* (a Struct's or a Data's member) */
    int def = attr_as_def(nt, a[i].node, base, w);
    if (def < 0) continue;
    if (a[i].sg) nt_node_set_ref(nt, def, "receiver", nt_new_node(nt, "SelfNode"));
    /* (a builtin's reopening keeps its value's instance variables apart from
       any class's fields: the def reads and writes them as the reopening's
       own defs do) */
    else desugar_builtin_ivars_def(c, c->classes[a[i].cls].name, def);
    comp_grow_node_arrays(c);
    walk_scope(c, def, c->nscope[a[i].node], a[i].cls);
    if (e >= c->nscopes || c->scopes[e].def_node != def) continue;
    if (elab_attr_mixed(c, &a[i])) { c->scopes[e].attr_version = 1; comp_touch_scope(c->scopes[e].idx); }
    /* (one no def replaces, whose class side's visibility a method body's word sets, is the name's method, found
       by name, as an alias's of an accessor is: Scope.accessor_of) */
    else if (elab_attr_lone(c, &a[i])) { c->scopes[e].accessor_of = a[i].node + 1; comp_touch_scope_shape(c, c->scopes[e].idx); }
    comp_ivar_intern(&c->classes[a[i].cls], ivname, a[i].sg ? IVS_CLASS : IVS_INST);
    elab_attr_scope(c, &a[i], e);
  }
  free(a);
}

/* The load record holds x or x=. Keep the complete @x spelling and
   use the same allocation for the base name at offset one. */
static char *attr_ivar_name(const ElabEntry *entry) {
  size_t len = strlen(entry->name) - (entry->kind == LR_WRITER);
  char *ivar = sp_xmalloc(len + 2);
  ivar[0] = '@';
  memcpy(ivar + 1, entry->name, len);
  ivar[len + 1] = '\0';
  return ivar;
}

/* Each class side's attr readers and writers, from the load record
   (elab_entries), in the order the load phase defines them: an instance
   side's with their backing ivars, a singleton side's with the call that
   declares them. A singleton accessor whose name a body of the class
   assigns as `@x`, or one of its class methods names, is the class-level
   ivar's, which `def self.m; @x; end` reads too: both spellings share
   civ_<Class>_<x> (#3776). */
void register_attrs(Compiler *c) {
  int n = 0;
  ElabEntry *a = elab_entries(c, 1u << LR_READER | 1u << LR_WRITER, &n);
  for (int i = 0; i < n; i++) {
    if (a[i].cls < 0) continue;   /* main's: methods of Object, no class table's */
    ClassInfo *k = &c->classes[a[i].cls];
    int w = a[i].kind == LR_WRITER;
    char *ivname = attr_ivar_name(&a[i]);
    const char *base = ivname + 1;
    if (a[i].sg) {
      if (w) comp_add_sg_writer(k, base);
      else comp_add_sg_reader(k, base);
      comp_add_sg_decl(k, base, w, a[i].node);
      /* the declaring call is a definition the class body emits nothing
         for, also when its receiver is `singleton_class` (lr_call) */
      nt_node_set_int((NodeTable *)c->nt, a[i].node, "sg_attr_decl", 1);
    } else {
      comp_ivar_intern(k, ivname, IVS_INST);
      if (w) comp_add_writer(k, base);
      else comp_add_own_reader(k, base);
    }
    free(ivname);
  }
  for (int i = 0; i < n; i++) {
    if (a[i].cls < 0 || !a[i].sg) continue;
    ClassInfo *k = &c->classes[a[i].cls];
    char *ivname = attr_ivar_name(&a[i]);
    const char *base = ivname + 1;
    if (!comp_is_sg_civ(k, base) && (body_assigns_civ(c, a[i].cls, ivname) || cmethod_names_ivar(c, a[i].cls, ivname)))
      comp_add_sg_civ(k, base);
    free(ivname);
  }
  free(a);
}

/* Walk node n of a class method of a builtin class: each receiverless `new`
   becomes `self.new`, which it is in Ruby (a nested def or class body is
   another self). */
static void bare_new_self(Compiler *c, int n, int *changed) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode || class_def_opens_frame(nt, n) || k == NK_SingletonClassNode) return;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_name_is(nt, n, SYM_NEW)) {
    int self = nt_new_node(nt, "SelfNode");
    if (self >= 0) {
      comp_grow_node_arrays(c);
      c->nscope[self] = c->nscope[n];   /* (the class method's self, not main's) */
      nt_node_set_int(nt, self, "node_line", nt_int(nt, n, "node_line", -1));
      nt_node_set_int(nt, self, "node_file", nt_int(nt, n, "node_file", -1));
      nt_set_self_receiver(nt, n, self);
      *changed = 1;
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) bare_new_self(c, nt_ref_at(nt, n, i), changed);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, n, i, &m);
    int *cp = m > 0 ? sp_xmalloc(sizeof(int) * (size_t)m) : NULL;
    if (m > 0) memcpy(cp, ids, sizeof(int) * (size_t)m);
    for (int j = 0; j < m; j++) bare_new_self(c, cp[j], changed);
    free(cp);
  }
}
/* A builtin class's own class method (`class String; def self.blank =
   new("")`): a bare `new` there is the builtin's, built through the
   class-value `self.new` the receiver form takes. The constructor path a
   program class's bare `new` takes wrote the program-class constructor,
   with no initialize to take the argument: the C did not build. (A
   module's method a builtin class extends, copied in as its class method,
   keeps the module's body and is not taken here.) */
void register_builtin_bare_new(Compiler *c) {
  int changed = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *m = &c->scopes[s];
    if (!m->is_cmethod || m->class_id < 0 || m->class_id >= c->nclasses || m->def_node < 0) continue;
    const ClassInfo *k = &c->classes[m->class_id];
    if (!is_builtin_class_name(k->name) || k->is_native_class) continue;
    /* (the class's own `def self.x`, not a module's method an extend
       copies in, whose body is the module's) */
    if (nt_ref(c->nt, m->def_node, "receiver") < 0) continue;
    bare_new_self(c, nt_ref(c->nt, m->def_node, "body"), &changed);
  }
  if (changed) comp_grow_node_arrays(c);
}

/* A `class << self` accessor's slot is the class-level ivar's (sg_civ) where
   a class method names `@x`, register_attrs and the inheritance pass ask
   before the mixins are copied: a module's method the class extends, copied
   in as one of its class methods (register_extends), reads and writes the
   class-level ivar too, and the accessor kept its own slot, so
   `self.k = v` through the accessor was not the `@k` the extended method
   read. Asked again once the extends are copied. */
void register_sg_civ_after_extends(Compiler *c) {
  for (int i = 0; i < c->nclasses; i++) {
    ClassInfo *k = &c->classes[i];
    for (int j = 0; j < k->nsg_readers + k->nsg_writers; j++) {
      const char *base = j < k->nsg_readers ? k->sg_readers[j] : k->sg_writers[j - k->nsg_readers];
      char ivname[260];
      snprintf(ivname, sizeof ivname, "@%s", base);
      if (!comp_is_sg_civ(k, base) && cmethod_names_ivar(c, i, ivname)) comp_add_sg_civ(k, base);
    }
  }
}

/* Collect `alias new old` (AliasMethodNode) and `alias_method :new, :old`
   (CallNode) statements in class bodies into the class alias table. */
/* A name an alias bound while a `def` of that same name is still to come in
   the class: up to that def the name means the aliased body, after it the def
   does, so the alias table (which would outlive the def) cannot hold it. */
typedef struct { int cid; char *name; char *target; int until, cm; } AliasPending;
static AliasPending *g_alias_pending;
static int g_nalias_pending, g_calias_pending;

/* The first `def name` of class cid after node `at`, or -1, an instance
   method's or, for cm, a class method's (`def self.name`, a `class << self`
   def). Matched by the DefNode's own name, which outlives a capture's rename
   of the scope. */
static int alias_def_after(Compiler *c, int cid, const char *name, int at, int cm) {
  const NodeTable *nt = c->nt;
  int first = -1;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id != cid || !scope_on_side(sc, cm) || sc->def_node < 0) continue;
    if (nt_kind(nt, sc->def_node) != NK_DefNode) continue;
    const char *dn = nt_str(nt, sc->def_node, "name");
    if (!dn || !sp_streq(dn, name)) continue;
    if (prog_cmp_run(c, sc->def_node, at, at, "the alias reading") <= 0) continue;
    if (first < 0 || prog_cmp_run(c, sc->def_node, first, at, "the alias reading") < 0) first = sc->def_node;
  }
  return first;
}

static const char *alias_pending_target(Compiler *c, int cid, const char *name, int at, int cm) {
  const char *t = NULL;
  for (int i = 0; i < g_nalias_pending; i++) {
    AliasPending *ap = &g_alias_pending[i];
    if (ap->cid == cid && ap->cm == cm && sp_streq(ap->name, name) && prog_cmp_run(c, at, ap->until, at, "the alias reading") < 0) t = ap->target;
  }
  return t;
}

/* Bind alias `nw` to method name `target`: an alias-table entry, or, when the
   class defines `nw` again later, a pending binding that ends at that def. */
static void alias_bind(Compiler *c, ClassInfo *cls, int cid, const char *nw, const char *target, int alias_node, int cm) {
  int redef = alias_def_after(c, cid, nw, alias_node, cm);
  if (redef < 0) { comp_add_alias_from(cls, nw, target, alias_node); return; }
  SP_VEC_ENSURE(g_alias_pending, g_calias_pending, g_nalias_pending + 1, 8);
  AliasPending *ap = &g_alias_pending[g_nalias_pending++];
  ap->cid = cid; ap->name = sp_xstrdup(nw); ap->target = sp_xstrdup(target); ap->until = redef; ap->cm = cm;
}

/* An alias captures the definition in effect where it appears. When the target
   is redefined LATER in the same body, a name mapping would resolve to the new
   definition, so the earlier one is renamed to the alias instead (#3737), and
   later aliases of that definition map to that name. When the class defines
   the alias's own name again later, the definition is renamed to
   `<name>#<n>` instead, a name no Ruby `def` can take, so redefining that
   alias leaves the other aliases on the captured body; the alias itself is
   bound only until its redefinition. Returns 1 when it registered the alias
   itself. */
static int alias_capture_earlier_def(Compiler *c, ClassInfo *cls,
                                     const char *nw, const char *od, int alias_node, int cm) {
  if (!nw || !od || !cls->name) return 0;
  int cid = (int)(cls - c->classes);
  const char *pending = alias_pending_target(c, cid, od, alias_node, cm);
  if (pending) {
    char *pt = sp_xstrdup(pending);
    alias_bind(c, cls, cid, nw, pt, alias_node, cm);
    free(pt);
    return 1;
  }
  const NodeTable *nt = c->nt;
  int before = -1, after = 0, candidates = 0, lone = -1;
  /* A lone target has no other version to capture. Count after filtering,
     then order only when selecting among multiple versions. */
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id != cid || !scope_on_side(sc, cm) || sc->is_proc_form || !sc->name) continue;
    const char *dn = sc->def_node >= 0 && nt_kind(nt, sc->def_node) == NK_DefNode
                     ? nt_str(nt, sc->def_node, "name") : NULL;
    if (!sp_streq(sc->name, od) && !(dn && sp_streq(dn, od))) continue;
    candidates++;
    lone = si;
  }
  if (candidates == 1) before = lone;
  else {
    for (int si = 1; si < c->nscopes; si++) {
      Scope *sc = &c->scopes[si];
      if (sc->class_id != cid || !scope_on_side(sc, cm) || sc->is_proc_form || !sc->name) continue;
      const char *dn = sc->def_node >= 0 && nt_kind(nt, sc->def_node) == NK_DefNode
                       ? nt_str(nt, sc->def_node, "name") : NULL;
      if (!sp_streq(sc->name, od) && !(dn && sp_streq(dn, od))) continue;
      if (sc->def_node >= 0 && prog_cmp_run(c, sc->def_node, alias_node, alias_node, "the alias reading") < 0) {
        if (before < 0 || prog_cmp_run(c, sc->def_node, c->scopes[before].def_node, alias_node, "the alias reading") > 0) before = si;
      }
      else after = 1;
    }
  }
  /* a module function is the module's own method under its name too: the
     alias keeps naming it, as an alias of the name */
  if (before >= 0 && after && !cm && c->scopes[before].is_module_function) return 0;
  if (before < 0 || !after) {
    if (alias_def_after(c, cid, nw, alias_node, cm) < 0) return 0;
    alias_bind(c, cls, cid, nw, before >= 0 ? c->scopes[before].name : od, alias_node, cm);
    return 1;
  }
  if (sp_streq(c->scopes[before].name, od)) {
    int nw_redef = alias_def_after(c, cid, nw, alias_node, cm) >= 0;
    char hidden[512];
    snprintf(hidden, sizeof hidden, "%s#%s", od, comp_node_tag(c, alias_node));
    free(c->scopes[before].name);
    c->scopes[before].name = sp_xstrdup(nw_redef ? hidden : nw);
    comp_touch_scope_shape(c, c->scopes[before].idx);
    if (!nw_redef) return 1;
  }
  char *target = sp_xstrdup(c->scopes[before].name);
  alias_bind(c, cls, cid, nw, target, alias_node, cm);
  free(target);
  return 1;
}

/* The primitives whose reopen a call on a typed receiver -- or on self in
   the reopen -- is dispatched for, and so where an alias may capture the
   builtin method itself. */
/* Array and Hash too, since their reopens own a builtin name for a concrete
   receiver: `alias orig_first first` ahead of `def first` keeps naming the
   builtin, where it otherwise resolved to the reopen's own `first`. */
static int alias_prim_class(const char *cn) {
  return cn && (sp_streq(cn, "String") || sp_streq(cn, "Integer") || sp_streq(cn, "Float") ||
                sp_streq(cn, "Symbol") || sp_streq(cn, "Time") ||
                sp_streq(cn, "Array") || sp_streq(cn, "Hash"));
}
/* Did the program define `od` in class cid -- a def, or an alias of that
   name -- before node `at`? */
static int alias_target_defined_before(Compiler *c, ClassInfo *cls, int cid, const char *od, int at, int singleton) {
  const NodeTable *nt = c->nt;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id != cid || sc->is_cmethod != singleton || sc->def_node < 0) continue;
    const char *dn = nt_kind(nt, sc->def_node) == NK_DefNode ? nt_str(nt, sc->def_node, "name") : NULL;
    if (((sc->name && sp_streq(sc->name, od)) || (dn && sp_streq(dn, od))) &&
        prog_cmp_run(c, sc->def_node, at, at, "the alias reading") < 0) return 1;
  }
  /* ... of the same side: an instance alias of the name is no singleton one */
  for (int i = 0; i < cls->naliases; i++)
    if (cls->alias_node[i] >= 0 && !cls->alias_sg[i] == !singleton && sp_streq(cls->alias_new[i], od) &&
        prog_cmp_run(c, cls->alias_node[i], at, at, "the alias reading") < 0) return 1;
  return 0;
}

/* Only lower a direct call when [] still meant the constructor at the
   alias. Leave the class method table intact for dynamic receivers. */
int an_record_index_alias(Compiler *c, int ci, int i, ElabRecordAlias *out) {
  ClassInfo *cl = &c->classes[ci];
  if (!cl->is_struct || !cl->alias_sg[i] || !is_aref_name(cl->alias_old[i])) return 0;
  /* A singleton prepend can answer either name ahead of the class. */
  int n;
  const LrMixin *mx = elab_class_mixins(c, ci, &n);
  for (int j = 0; j < n; j++)
    if (mx[j].kind == LR_SG_PREPEND) return 0;
  return elab_record_alias(c, ci, cl->alias_new[i], cl->alias_node[i], out);
}

/* The class or module body node `n` stands in, innermost first, or -1 at the
   top level: its nearest class or module ancestor. (A class body was the id
   range under its node, which held only while node ids ran through one
   program text.) */
static int are_enclosing_class(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int a = n >= 0 && n < nt->count ? par[n] : -1; a >= 0; a = par[a])
    if (nt_is_class_or_mod_kind(nt_kind(nt, a))) return a;
  return -1;
}

/* An alias binds for the whole program, because the method tables are static.
   Class-body code that runs between a `def a` and a later `alias a b` meets the
   def in CRuby and would meet the alias here, silently: a call of `a` made in the
   class body before the alias is refused (#7690). A singleton alias (cm)
   rebinds a class method, so it meets the `def self.name` before it, and an
   instance `def` of the name is none of its business. */
static void alias_refuse_early_call(Compiler *c, ClassInfo *cls, const char *nw, int alias_node, int cm) {
  if (!nw || alias_node < 0 || !cls->name) return;
  const NodeTable *nt = c->nt;
  int cid = (int)(cls - c->classes);
  int defn = -1;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id != cid || !scope_on_side(sc, cm) || sc->is_proc_form || sc->def_node < 0 ||
        nt_kind(nt, sc->def_node) != NK_DefNode) continue;
    const char *dn = nt_str(nt, sc->def_node, "name");
    if (dn && sp_streq(dn, nw) && prog_cmp_run(c, sc->def_node, alias_node, alias_node, "the alias reading") < 0 &&
        (defn < 0 || prog_cmp_run(c, sc->def_node, defn, alias_node, "the alias reading") > 0)) defn = sc->def_node;
  }
  if (defn < 0) return;
  for (int n = comp_kind_first(c, NK_CallNode); n >= 0; n = comp_kind_next(c, n)) {
    if (nt_kind(nt, n) != NK_CallNode) continue;
    const char *nm = nt_str(nt, n, "name");
    if (!nm || !sp_streq(nm, nw)) continue;
    /* code run where the alias is: in its scope, or a file's top level as
       the alias is (a class body runs in its file's top-level scope, and
       a reopening in another file has another) */
    Scope *ns = &c->scopes[c->nscope[n]], *as = &c->scopes[c->nscope[alias_node]];
    if (ns != as && !(prog_is_top_scope(c, ns) && prog_is_top_scope(c, as))) continue;
    /* class-body code of this class (any reopening of it): a call of the
       same name in another class's body, or at the top level of a flattened
       program, is no call of this class's method */
    int ec = are_enclosing_class(c, n);
    if (elab_header_class(c, ec, NULL, NULL) != cid) continue;
    if (prog_cmp_run(c, n, defn, alias_node, "the alias reading") <= 0 || prog_cmp_run(c, n, alias_node, alias_node, "the alias reading") >= 0) continue;
    char msg[300];
    snprintf(msg, sizeof msg, "`%s` is called in the class body before an alias rebinds it: an alias binds for the "
             "whole program here, so the call would run the aliased body, not the `def %s` Ruby runs at that point. "
             "Call it after the alias, or give the alias another name", nw, nw);
    unsupported_feature(c, n, msg);
  }
}

static const char *builtin_value_superclass(Compiler *c, int sc);
int class_super_index(Compiler *c, int i, int *wr);
/* The builtin an Array or Hash subclass derives from (`class X < Hash`, or
   `class X < Base` over `class Base < Hash`), or NULL: the alias pass runs
   before the class chains are resolved, so it reads each declaration
   (class_super_index). A class between them that has a method of od's name
   is where the alias reaches, not the builtin. */
static const char *alias_embedding_parent(Compiler *c, ClassInfo *cls, const char *od) {
  int i = (int)(cls - c->classes);
  for (int hop = 0; hop < 16 && i >= 0 && i < c->nclasses; hop++) {
    ClassInfo *k = &c->classes[i];
    if (!class_def_is_class(c->nt, k->def_node)) return NULL;
    if (hop > 0) {
      if (call_target(c, -1, i, od, CT_OWN, NULL) >= 0 || comp_is_reader(k, od)) return NULL;
      for (int a = 0; a < k->naliases; a++) if (sp_streq(k->alias_new[a], od)) return NULL;
    }
    const char *par = builtin_value_superclass(c, class_def_super(c->nt, k->def_node));
    if (par) return sp_streq(par, "Array") || sp_streq(par, "Hash") || sp_streq(par, "String") ? par : NULL;
    int wr = -1, p = class_super_index(c, i, &wr);
    if (p == i) return NULL;
    i = p;
  }
  return NULL;
}
/* The Object / Kernel methods an alias in a program class can capture: a
   call through the alias runs the builtin's own (builtin_only), as CRuby's
   alias keeps the body in effect where it appeared, whatever the class
   defines of the name after it (`alias original_dup dup; def dup = self`). */
static int alias_object_builtin(const char *od) {
  static const char *const names[] = { "dup", "clone", "inspect", "to_s", "hash", "==", "!=",
    "eql?", "equal?", "freeze", "frozen?", "object_id", "is_a?", "kind_of?", "instance_of?",
    "itself", "respond_to?", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(od, names[i])) return 1;
  return 0;
}
/* ... of which a call still runs the builtin when the class defines its own
   method of the name after the alias; for the rest that is refused */
static int alias_object_builtin_past_own(const char *od) {
  return is_object_copy(od);
}
/* the entries alias statement s registered are singleton ones */
static void alias_mark_sg(ClassInfo *cls, int s, int singleton) {
  if (!singleton || s < 0) return;
  for (int i = 0; i < cls->naliases; i++)
    if (cls->alias_node[i] == s) { cls->alias_sg[i] = 1; comp_class_shape_changed(); }
}
static void alias_register(Compiler *c, ClassInfo *cls, const char *nw, const char *od, int s, int singleton) {
  alias_refuse_early_call(c, cls, nw, s, singleton);
  int cid = cls->name ? (int)(cls - c->classes) : -1;
  if (singleton && cid >= 0) {
    /* Kernel's module functions are not called through the constant as a
       builtin: a def of the name later in the module takes the aliased
       call too, which then calls itself */
    if (is_kernel_module_name(cls->name) && builtin_cmethod_known(cls->name, od) &&
        comp_cmethod_in_class(c, cid, od) >= 0 &&
        !alias_target_defined_before(c, cls, cid, od, s, 1)) {
      char msg[512];
      snprintf(msg, sizeof msg, "%s.%s: alias of a builtin singleton method that is later overridden is not supported; see docs/limitations.md", cls->name, od);
      unsupported_feature(c, s, msg);
    }
    for (int i = 0; i < cls->naliases; i++)
      if (cls->alias_builtin[i] == 2 && sp_streq(cls->alias_old[i], nw)) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s.%s: rebinding a builtin singleton method captured by an alias is not supported; see docs/limitations.md", cls->name, nw);
        unsupported_feature(c, s, msg);
      }
  }
  /* a singleton alias's names are class methods: the capture reads those,
     where it read the instance methods, and an instance method of the new
     name defined later ended the alias (`class << self; alias_method :snake,
     :Camel; end` beside `def snake`, #9177) */
  if (alias_capture_earlier_def(c, cls, nw, od, s, singleton)) {
    alias_mark_sg(cls, s, singleton);
    /* an alias of an alias whose own name the class defines again later
       (`alias stamp now; alias stamp2 stamp; def stamp`) took the builtin
       the first named */
    for (int i = cls->naliases - 1; singleton && s >= 0 && cid >= 0 && i >= 0; i--)
      if (cls->alias_node[i] == s && sp_streq(cls->alias_new[i], nw)) {
        if (builtin_cmethod_known(cls->name, cls->alias_old[i]) &&
            !alias_target_defined_before(c, cls, cid, cls->alias_old[i], s, 1)) {
          cls->alias_builtin[i] = 2; c->has_cm_builtin_alias = 1; comp_class_shape_changed();
        }
        break;
      }
    return;
  }
  comp_add_alias_from(cls, nw, od, s);
  alias_mark_sg(cls, s, singleton);
  if (singleton && cls->is_struct && is_aref_name(od)) c->has_cm_builtin_alias = 1;
  /* In a reopened primitive, an alias of a name the program has not defined
     there yet names the builtin method: it keeps naming it when the class
     later defines or re-aliases that name (`alias_method :plus_without, :+`
     ahead of `alias_method :+, :plus_with`). */
  /* So in an Array, Hash or String subclass, of a method of the builtin: its
     instance is the builtin's (`alias_method :regular_writer, :[]=` ahead of
     its own `def []=`, as activesupport's HashWithIndifferentAccess has, or
     `alias original_concat concat` ahead of SafeBuffer's own concat) */
  const char *ep = singleton ? NULL : alias_embedding_parent(c, cls, od);
  /* ...and in a program class's singleton, of `new`, the allocation every
     class answers: `alias_method :create, :new` ahead of its own `def new`
     (activesupport's TimeZone, whose new looks a zone up and whose create
     builds one) keeps naming the allocation */
  int class_new = singleton && sp_streq(od, "new") && !is_builtin_reopen(cls->name) && !comp_class_is_module(c, cls);
  /* A class may also alias a Class or Module instance method on
     its singleton. Respect earlier overrides on the entire chain. */
  int class_word = 0;
  if (singleton && cid >= 0 && s >= 0 && class_object_universal_method(od) && !class_new) {
    LoadPoint point = elab_point_of(c, s);
    class_word = cplan_class_builtin_has(c, cid, od) && elab_builtin_cmethod_at(c, cid, od, point) &&
                 elab_method_at(c, cid, od, 1, point, NULL) == ELAB_NO;
  }
  if (s >= 0 && cid >= 0 &&
      (singleton ? builtin_cmethod_known(cls->name, od) || class_new || class_word :
       alias_prim_class(cls->name) || (ep && builtin_instance_method_known(ep, od))) &&
      !alias_target_defined_before(c, cls, cid, od, s, singleton)) {
    for (int i = cls->naliases - 1; i >= 0; i--)
      if (cls->alias_node[i] == s && sp_streq(cls->alias_new[i], nw)) { cls->alias_builtin[i] = singleton ? 2 : 1; c->has_cm_builtin_alias |= singleton; comp_class_shape_changed(); break; }
  }
  /* In a program class, of an Object / Kernel method it has not defined
     there yet: the builtin's, unless an ancestor or a module turns out to
     define it (settle_object_builtin_aliases, once the chains are known) */
  else if (s >= 0 && cid >= 0 && !singleton && !alias_prim_class(cls->name) && !ep &&
           !is_builtin_reopen(cls->name) && !comp_class_is_module(c, cls) && alias_object_builtin(od) &&
           !alias_target_defined_before(c, cls, cid, od, s, 0)) {
    for (int i = cls->naliases - 1; i >= 0; i--)
      if (cls->alias_node[i] == s && sp_streq(cls->alias_new[i], nw)) { cls->alias_builtin[i] = 3; comp_class_shape_changed(); break; }
  }
}

/* Does the body of class k include or prepend module mi before node `at`? */
static int alias_module_included_before(Compiler *c, int k, int mi, int at) {
  const NodeTable *nt = c->nt;
  const char *mn = c->classes[mi].name;
  if (!mn || !c->node_cbody) return 0;
  const char *leaf = strrchr(mn, ':');
  leaf = leaf ? leaf + 1 : mn;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int prep; const int *av;
    int an = mixin_stmt_args(nt, id, &prep, &av);
    if (an < 0 || id >= c->node_cap || c->node_cbody[id] != k) continue;
    for (int j = 0; j < an; j++) {
      const char *an_ = nt_str(nt, av[j], "name");
      if (an_ && sp_streq(an_, leaf) && prog_cmp_run(c, id, at, at, "the alias reading") < 0) return 1;
    }
  }
  return 0;
}

/* Is an instance method `od` of class k in effect at node `at`, where an
   alias of it appears: one the class defines before it, or a copy of a
   module's that the class included before it? `own` 1 for the alias's own
   class, whose own definitions are no ancestor's. *later is set for a
   definition that comes after the alias. */
static int alias_method_in_effect(Compiler *c, int k, const char *od, int at, int own, int *later) {
  int found = 0;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id != k || sc->is_cmethod || !sc->name || !sp_streq(sc->name, od)) continue;
    int copy = sc->is_include_copy || sc->origin_module_ci > 0;
    int before = sc->def_node >= 0 && prog_cmp_run(c, sc->def_node, at, at, "the alias reading") < 0 &&
                 (!copy || alias_module_included_before(c, k, sc->origin_module_ci - 1, at));
    if (!before) *later = 1;
    else if (copy || !own) found = 1;
  }
  return found;
}

/* An alias that took an Object / Kernel method (alias_builtin 3) names the
   program's method instead where an ancestor or an included module defined
   the name before the alias appeared. One that stays the builtin's, in a
   class whose chain defines the name after it (the class itself, a module
   it includes later, a reopened ancestor), is refused but for dup and
   clone, whose builtin call on a program object the emitter serves past
   the class's own. */
void settle_object_builtin_aliases(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *cls = &c->classes[k];
    for (int i = 0; i < cls->naliases; i++) {
      if (!cls->alias_builtin || cls->alias_builtin[i] != 3) continue;
      const char *od = cls->alias_old[i];
      int at = cls->alias_node[i] >= 0 ? cls->alias_node[i] : cls->def_node;
      int inherited = 0, later = 0;
      for (int p = k; p >= 0 && !inherited; p = c->classes[p].parent)
        inherited = alias_method_in_effect(c, p, od, at, p == k, &later);
      if (inherited) { cls->alias_builtin[i] = 0; comp_class_shape_changed(); continue; }
      if (later && !alias_object_builtin_past_own(od)) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s#%s: alias of the builtin %s that the class later overrides is not supported; "
                 "see docs/limitations.md", cls->name, cls->alias_new[i], od);
        unsupported_feature(c, at, msg);
      }
    }
  }
  mtab_leave(c);
}

/* An alias names the method in effect where it appears. The alias table
   names a method by its name, which the class's chain answers as it stands
   at the end of the program: a module included or prepended after the
   alias, or a def of the name after it over an included module's method,
   took the alias too (`include A; alias_method :hello, :hi; include B`
   called B's hi). Such an alias names the class's copy of the method in
   effect instead (an include or prepend keeps one under a shadow name). It
   is refused when the class has no copy, and where a subclass's own include
   or prepend still answers the alias with another method. */

/* The copy in class k, under a shadow name (`__inc <n> od`), of k's own
   method whose def is `want`, or NULL. CRuby's alias keeps the body in
   effect where it appears: a subclass's later def of the old name does not
   take the alias. The table names a method by name, which the subclass's
   chain answers with its own def, so the alias names this copy instead, a
   name no subclass defines. (An inherited body is not copied: its super
   would start from k rather than from the class that defines it.) */
static const char *alias_body_copy(Compiler *c, int k, int want, const char *od) {
  int si = -1, other = -1;
  for (int s = 1; s < c->nscopes && si < 0; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->class_id != k || sc->is_cmethod || sc->def_node != want || !sc->name) continue;
    if (sp_streq(comp_scope_user_name(sc), od)) si = s;
    else if (other < 0) other = s;
  }
  /* (od may itself be an alias, `alias to_a children; alias parts to_a`:
     the body is then the def's own scope, under the def's name) */
  if (si < 0) si = other;
  if (si < 0) return NULL;
  const char *un = comp_scope_user_name(&c->scopes[si]);
  char nm[256], unb[256];
  snprintf(unb, sizeof unb, "%s", un ? un : od);
  snprintf(nm, sizeof nm, "__inc %d %s", c->classes[k].prep_shadow_count++, unb);
  int di = scope_clone_method(c, si, k, nm, 0, SCM_SET_REACHABLE);
  comp_scope_set_shadow(c, di, SHADOW_INC, unb);
  Scope *src = &c->scopes[si], *dst = &c->scopes[di];
  dst->is_include_copy = src->is_include_copy;
  { dst->origin_module_ci = src->origin_module_ci; comp_touch_scope(dst->idx); }
  c->an.inc_did_clone = 1;
  return c->scopes[di].name;
}

/* Module function `name` of module cls that copies scope si, a method the
   module holds under another name (the def an alias captured) or not at all
   (an included module's): CRuby's module_function copies the method found
   under the name, so M.name runs a body of its own, as an include's copy
   does. The body is cloned and walked under the module as a class-level
   scope. */
static void mf_copy_scope(Compiler *c, int cls, int si, const char *name) {
  (void)scope_clone_method(c, si, cls, name, 1, SCM_NONE);
}

/* The arms of the conditional def whose dispatcher, scope disp, module
   cls copies at node `at`: the copy calls them on the module's side, so the
   module gets them, once the record answers one of them surely made where
   the copy is (until an arm has run, the dispatcher's NoMethodError names
   an instance, and CRuby's names the module). A module function made of
   the dispatcher itself (own) is one scope for both sides, and so is each
   arm (mf_mark); a copy of it under another name leaves the instance
   method as it is, and each arm gets a class-level copy of its own once
   (mf_copy_scope), unless it is a module function already. */
static void mf_copy_arms(Compiler *c, int cls, int disp, int at, int own) {
  const NodeTable *nt = c->nt;
  const char *base = c->scopes[disp].name;
  if (c->scopes[disp].class_id != cls || !base || !nt_int(nt, c->scopes[disp].def_node, "cond_lone_disp", 0)) return;
  int len = (int)strlen(base), sure = 0, n0 = c->nscopes;
  LoadPoint p = elab_point_of(c, at);
  for (int mi = 0; mi < n0 && !sure; mi++)
    sure = c->scopes[mi].class_id == cls && !c->scopes[mi].is_cmethod && mf_arm_of(nt, c->scopes[mi].def_node, base, len) &&
           elab_own_method_at(c, cls, c->scopes[mi].name, p) == ELAB_YES;
  for (int mi = 0; sure && mi < n0; mi++) {
    const Scope *s = &c->scopes[mi];
    if (s->class_id != cls || s->is_cmethod || !mf_arm_of(nt, s->def_node, base, len)) continue;
    if (own) { mf_mark(c, mi); continue; }
    int had = 0;
    for (int k = 0; k < c->nscopes && !had; k++)
      had = c->scopes[k].class_id == cls && c->scopes[k].is_cmethod && c->scopes[k].def_node == s->def_node;
    if (!had) mf_copy_scope(c, cls, mi, s->name);
  }
}

/* A module's module functions, from the load record's copies to its
   singleton (elab_entries), each with the scope of the method it copies
   (the copy's .scope, which the record keeps for the named form as well,
   lr_copy_scopes): a def's own scope when the module defines it
   under that name, else the module function the name stood for (an alias
   of one is a singleton alias of it) or a copy of the method it stood for.
   A define_method under the bare word gets a copy too, and its instance
   method stays one: the method is the includer's to send. A copy under
   a run-time condition is taken as made, as the tree reading took it. The arms of a conditional
   def (`m#__cond1`, ...) are not taken from the record: a copy of the
   dispatcher gives the module its arms (mf_copy_arms), and so does a
   bare module_function over an if/else chain every branch of which
   defines one (mf_mark_cond_arms). */
static void mf_copy_entries(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  int n = 0;
  ElabEntry *a = elab_entries(c, 1u << LR_COPY | ELAB_ENTRY_MAY, &n);
  int *src = n ? sp_xmalloc(sizeof *src * (size_t)n) : NULL;
  for (int i = 0; i < n; i++) {
    src[i] = -1;
    if (!a[i].sg || a[i].cls < 0 || !comp_class_is_module(c, &c->classes[a[i].cls])) continue;
    if (a[i].node >= 0 && nt_int(c->nt, a[i].node, "cond_arm", 0)) continue;
    src[i] = a[i].scope > 0 ? a[i].scope : -1;
    /* Named `module_function :x` on an attr_reader/attr_writer: materialize the
       captured accessor so the module's singleton copy is registered now rather
       than skipped before ensure_module_attr_defs runs. */
    if (src[i] < 0 && !a[i].body) {
      ElabEntry orig;
      if (elab_copy_attr_origin(c, &a[i], &orig)) {
        int e = orig.scope > 0 ? orig.scope : -1;
        int had_inst_def = (orig.cls == a[i].cls && sp_streq(orig.name, a[i].name) &&
                            comp_method_in_class(c, a[i].cls, a[i].name) >= 0);
        if (e < 0) {
          NodeTable *nt = (NodeTable *)c->nt;
          int w = orig.kind == LR_WRITER;
          char base[256], ivname[260];
          if (w ? setter_base_name(orig.name, base, sizeof base)
                : snprintf(base, sizeof base, "%s", orig.name) < (int)sizeof base) {
            snprintf(ivname, sizeof ivname, "@%s", base);
            int loc = orig.node >= 0 ? orig.node
                    : (c->classes[orig.cls].def_node >= 0 ? c->classes[orig.cls].def_node : 0);
            int def = attr_as_def(nt, loc, base, w);
            if (def >= 0) {
              comp_grow_node_arrays(c);
              int psc = (loc >= 0 && loc < c->node_cap && c->nscope[loc] >= 0) ? c->nscope[loc] : 0;
              int se = c->nscopes;
              walk_scope(c, def, psc, orig.cls);
              if (se < c->nscopes && c->scopes[se].def_node == def) {
                e = se;
                comp_ivar_intern(&c->classes[orig.cls], ivname, IVS_INST);
                elab_attr_scope(c, &orig, e);
              }
            }
          }
        }
        if (e >= 0) {
          elab_copy_set_scope(c, &a[i], e);
          if (had_inst_def) {
            c->scopes[e].is_cmethod = 1;
            comp_touch_scope_shape(c, c->scopes[e].idx);
            continue;
          }
          src[i] = e;
        }
      }
    }
    /* (a method body's copy is a method of the module's singleton of its own, there once the word ran, and the
       instance method keeps its def: no def it copies is the one the record tells, lr_body_copy_scope, where two
       or more may be live at the word; none where the program defines no method of the name, whose word raises
       NameError where it runs, emit_vis_word_absent) */
    if (a[i].body) {
      if (src[i] < 0 && an_user_defines_method(c, a[i].name)) {
        char msg[512];
        snprintf(msg, sizeof msg, "%s.%s: a module_function that runs after the load (in a method, a block or a lambda), where more than one def of the method may be live, is not supported",
                 c->classes[a[i].cls].name, a[i].name);
        unsupported_feature(c, a[i].node, msg);
      }
      continue;
    }
    /* (a copy whose name more than one def may answer where the word runs, one of a mixin that may not have run
       among them: the copy has no one body, and a run-time choice of it is not followed) */
    if (src[i] < 0 && a[i].target && a[i].node >= 0 && an_user_defines_method(c, a[i].target) &&
        elab_method_at(c, a[i].cls, a[i].target, 0, elab_point_of(c, a[i].node), NULL) == ELAB_UNKNOWN) {
      char msg[512];
      snprintf(msg, sizeof msg, "%s.%s: a module_function where more than one def of the method may be live (a mixin that may not have run in front of it) is not supported",
               c->classes[a[i].cls].name, a[i].name);
      unsupported_feature(c, a[i].node, msg);
      continue;
    }
    int dm = a[i].scope > 0 && a[i].node == c->scopes[a[i].scope].def_node && nt_kind(c->nt, a[i].node) != NK_DefNode;
    if (src[i] >= 0 && !dm && c->scopes[src[i]].class_id == a[i].cls && c->scopes[src[i]].name &&
        sp_streq(c->scopes[src[i]].name, a[i].name)) {
      mf_mark(c, src[i]);
      mf_copy_arms(c, a[i].cls, src[i], a[i].node, 1);
      src[i] = -1;
    }
  }
  /* ...after every own def is one, so an alias finds its target marked */
  for (int i = 0; i < n; i++) {
    if (src[i] < 0) continue;
    const Scope *s = &c->scopes[src[i]];
    if (s->is_module_function && s->class_id == a[i].cls && s->is_cmethod) {
      alias_register(c, &c->classes[a[i].cls], a[i].name, s->name, a[i].node, 1);
      continue;
    }
    /* a super in the copied body runs along the singleton's chain in the
       copy and along the includer's in the method the copy is of, neither
       of which a body copied from a module follows */
    if (scope_calls_super(c, src[i])) {
      char msg[512];
      snprintf(msg, sizeof msg, "%s.%s: a module_function copy of %s, a method that calls super, is not supported",
               c->classes[a[i].cls].name, a[i].name, s->name);
      unsupported_feature(c, a[i].node, msg);
    }
    /* (two body words that copy one def make one method: a version of it each) */
    int had = 0;
    for (int k = 0; a[i].body && k < c->nscopes && !had; k++)
      had = c->scopes[k].class_id == a[i].cls && c->scopes[k].is_cmethod && c->scopes[k].def_node == s->def_node &&
            c->scopes[k].name && sp_streq(c->scopes[k].name, a[i].name);
    if (had) continue;
    mf_copy_arms(c, a[i].cls, src[i], a[i].node, 0);
    mf_copy_scope(c, a[i].cls, src[i], a[i].name);
  }
  free(src);
  free(a);
  mtab_leave(c);
}

void settle_mixin_aliases(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *cls = &c->classes[k];
    if (comp_class_is_module(c, cls) || is_builtin_reopen(cls->name)) continue;
    for (int i = 0; i < cls->naliases; i++) {
      if ((cls->alias_sg && cls->alias_sg[i]) || (cls->alias_builtin && cls->alias_builtin[i]) ||
          cls->alias_node[i] < 0) continue;
      const char *nw = cls->alias_new[i];
      int at = cls->alias_node[i];
      /* a later alias or def of the same name replaces this one */
      int replaced = alias_def_after(c, k, nw, at, 0) >= 0;
      for (int j = 0; j < cls->naliases && !replaced; j++)
        replaced = j != i && !(cls->alias_sg && cls->alias_sg[j]) && cls->alias_node[j] >= 0 && sp_streq(cls->alias_new[j], nw) &&
                   prog_cmp_run(c, cls->alias_node[j], at, at, "the alias reading") > 0;
      if (replaced) continue;
      int fm = comp_method_in_chain(c, k, nw, NULL);
      if (fm < 0) continue;
      char od[256];
      snprintf(od, sizeof od, "%s", cls->alias_old[i]);
      /* the def the alias captures: the version live at its point, which
         the plan answers (CT_CAPTURE at the alias node); an entry's arms
         are the run time's */
      MethodLookup cap = { .def_class = -1 };
      int cmi = call_target(c, at, k, od, CT_CAPTURE, &cap);
      int want = cmi >= 0 && cap.kind != ML_ENTRY ? c->scopes[cmi].def_node : -1;
      if (want < 0) continue;
      /* (a later prepend whose def may not run copies its method in front
         of the class's own, and the plan answers that copy at the alias
         as well: the record's version live there, a def of the class's
         own, is the one the alias names) */
      {
        const LrDef *live = NULL;
        int lv = elab_method_at(c, k, od, 0, elab_point_of(c, at), &live) == ELAB_YES && live ? live->node : -1;
        int own = 0;
        for (int si = 1; lv >= 0 && lv != want && si < c->nscopes && !own; si++)
          own = c->scopes[si].class_id == k && !c->scopes[si].is_cmethod && c->scopes[si].def_node == lv;
        if (own) want = lv;
      }
      int ok = c->scopes[fm].def_node == want;
      if (!ok) {
        int copy = -1;
        for (int si = 1; si < c->nscopes && copy < 0; si++) {
          Scope *sc = &c->scopes[si];
          if (sc->class_id == k && !sc->is_cmethod && sc->def_node == want && sc->name &&
              !sp_streq(sc->name, nw)) copy = si;
        }
        if (copy >= 0) {
          free(cls->alias_old[i]);
          cls->alias_old[i] = sp_xstrdup(c->scopes[copy].name);
          { c->scopes[copy].reachable = 1; comp_touch_scope(c->scopes[copy].idx); }
          comp_class_shape_changed();
          fm = comp_method_in_chain(c, k, nw, NULL);
          ok = fm >= 0 && c->scopes[fm].def_node == want;
        }
      }
      /* a subclass that mixes in a module of the name answers the alias
         through its own chain (`class B < A; include N; end`) */
      int sub = -1;
      for (int d = 0; d < c->nclasses && ok && sub < 0; d++) {
        if (d == k || !is_descendant(c, d, k) || alias_def_after(c, d, nw, -1, 0) >= 0) continue;
        int dalias = 0;
        for (int j = 0; j < c->classes[d].naliases && !dalias; j++)
          dalias = !(c->classes[d].alias_sg && c->classes[d].alias_sg[j]) && sp_streq(c->classes[d].alias_new[j], nw);
        if (dalias) continue;
        /* (and one between d and k that defines or aliases the name answers
           it for d: k's alias is not what d resolves. activesupport aliases
           to_formatted_s in Date and again in DateTime over its own to_fs,
           and tzinfo's DateTimeWithOffset < DateTime includes a module) */
        int between = 0;
        for (int a = c->classes[d].parent; a >= 0 && a != k && !between; a = c->classes[a].parent) {
          between = alias_def_after(c, a, nw, -1, 0) >= 0;
          for (int j = 0; j < c->classes[a].naliases && !between; j++)
            between = !(c->classes[a].alias_sg && c->classes[a].alias_sg[j]) && sp_streq(c->classes[a].alias_new[j], nw);
        }
        if (between) continue;
        /* (a module's own method of the name answers it in the subclass) */
        int dm = comp_method_in_chain(c, d, nw, NULL);
        int dd = dm >= 0 ? c->scopes[dm].def_node : -1;
        const char *ddn = dd >= 0 && nt_kind(c->nt, dd) == NK_DefNode ? nt_str(c->nt, dd, "name") : NULL;
        if (dd >= 0 && dd != want && !(ddn && sp_streq(ddn, nw))) sub = d;
      }
      if (ok && sub < 0) continue;
      /* the body in effect is the class's own: the alias names a copy of
         it that no later def or subclass takes */
      const char *bc = alias_body_copy(c, k, want, od);
      if (bc) {
        free(cls->alias_old[i]);
        cls->alias_old[i] = sp_xstrdup(bc);
        comp_class_shape_changed();
        continue;
      }
      char msg[512];
      snprintf(msg, sizeof msg, "%s#%s: an alias of %s that a later include, prepend or def%s%s changes is not "
               "supported: the alias would call the later method, not the one in effect where it appears",
               cls->name, nw, od,
               sub >= 0 ? " in subclass " : "", sub >= 0 ? c->classes[sub].name : "");
      unsupported_feature(c, at, msg);
    }
  }
  mtab_leave(c);
}

/* The accessor an instance alias e names at its point, an attr_* version
   the record has there (the class's own, a superclass's or a module's) that
   surely ran and that no def has replaced; NULL for any other target. A
   query of the record needs the point map, which a node made since stales
   and a query rebuilds, so register_aliases asks every alias before any
   method is made. */
static const LrDef *alias_accessor_version(Compiler *c, const ElabEntry *e) {
  LoadPoint p = elab_point_of(c, e->node);
  const LrDef *d = NULL;
  /* (on a class side only an alias whose visibility a method body's word sets: the slot the alias table renames
     answers any other) */
  if ((e->sg && !elab_method_body_word(c, e->name, 1)) || p.region < 0 ||
      elab_method_at(c, e->cls, e->target, e->sg, p, &d) != ELAB_YES || !d ||
      (d->kind != LR_READER && d->kind != LR_WRITER) || d->may || d->unplaced) return NULL;
  return d;
}

/* An alias of an attr_* accessor is the method made of the accessor
   version the record has at the alias's point (alias_accessor_version),
   `def w = @v` (`def w=(value) = (@v = value)` for a writer), the way
   register_attr_versions makes a class-side accessor a def replaces: a name
   mapping would meet whatever the name means at the end of the load (a def
   the class gives it later, a subclass's), where CRuby's alias keeps the
   accessor. The def keeps the accessor's own name, which is the alias's
   #original_name; its scope is the alias's, linked to the alias's version
   (elab_attr_scope) for the call plan (ct_def_version). 0 where the walk
   made no method, which alias_register then binds. A Struct or Data member
   is the class's own writer, no attr_* call of the program's: at is the
   alias statement and the method has no accessor_of (the member's store is
   `@a = value` there as well). */
static int alias_accessor_method(Compiler *c, const ElabEntry *e, int w, int at, int accessor) {
  NodeTable *nt = (NodeTable *)c->nt;
  int s = c->nscopes;
  char base[256], ivname[260];
  if (w ? !setter_base_name(e->target, base, sizeof base) : snprintf(base, sizeof base, "%s", e->target) >= (int)sizeof base) return 0;
  int def = attr_as_def(nt, at, base, w);
  if (def < 0) return 0;
  if (e->sg) nt_node_set_ref(nt, def, "receiver", nt_new_node(nt, "SelfNode"));
  comp_grow_node_arrays(c);
  walk_scope(c, def, c->nscope[e->node], e->cls);
  if (s >= c->nscopes || c->scopes[s].def_node != def) return 0;
  free(c->scopes[s].name);
  { c->scopes[s].name = sp_xstrdup(e->name); c->scopes[s].accessor_of = accessor; comp_touch_scope_shape(c, c->scopes[s].idx); }
  snprintf(ivname, sizeof ivname, "@%s", base);
  comp_ivar_intern(&c->classes[e->cls], ivname, e->sg ? IVS_CLASS : IVS_INST);
  /* (a class side's: the method's `@x` is the class-level ivar, which the reader then reads too, register_attrs) */
  if (e->sg && !comp_is_sg_civ(&c->classes[e->cls], base)) comp_add_sg_civ(&c->classes[e->cls], base);
  elab_attr_scope(c, e, s);
  return 1;
}
/* The scope of the def an alias e names at its point, which the alias is
   a copy of (register_alias_methods), found through the record the way
   ct_def_version follows it (past the aliases made on the way, each at its
   own point): an ancestor class's def, or an initialize,
   the class's own too; -1 for any other target: another def of the
   class's own, a builtin's, a version that may not have run. initialize is
   compiled to answer nothing (scope_is_initialize), so its alias bound by
   name answered nothing where CRuby answers its last value; the copy is a
   method under the alias's name, compiled with its value. Asked before any
   method is made, as alias_accessor_version is. */
static int alias_copy_source(Compiler *c, const ElabEntry *e) {
  LoadPoint p = elab_point_of(c, e->node);
  const LrDef *d = NULL;
  const char *t = e->target;
  int cls = e->cls;
  /* (a def of the alias's name later in the class stands newest by name where
     the copy made now would: the alias is bound by name there, until that def) */
  if (alias_def_after(c, e->cls, e->name, e->node, e->sg) >= 0 || (e->sg && comp_class_is_module(c, &c->classes[e->cls]))) return -1;
  for (int hop = 0; p.region >= 0 && hop < 32; hop++) {
    if (elab_method_at(c, cls, t, e->sg, p, &d) != ELAB_YES || !d || d->may || d->unplaced) return -1;
    if (d->kind != LR_ALIAS) break;
    if (!d->target) return -1;
    p = elab_point_of(c, d->node);
    cls = c->node_cbody[d->node];
    t = d->target;
    if (cls < 0) return -1;
  }
  if (!d || (d->kind != LR_DEF && d->kind != LR_DEFINE_METHOD)) return -1;
  int q = c->node_cbody[d->node], si = elab_def_scope_of(c, d->node);
  /* (the class's own def is bound by name, but for initialize, and for an alias that takes the original's visibility
     as the run has it where the alias runs (elab_alias_vis_runtime): a method of its own, whose visibility is its
     own cell's) */
  if (q < 0 || si <= 0 || (q == e->cls && !scope_is_initialize(&c->scopes[si]) &&
                           (e->sg || !elab_alias_vis_runtime(c, e->cls, e->name, e->node))) ||
      c->scopes[si].class_id != q || c->scopes[si].def_node != d->node) return -1;
  /* the side the alias names: a class method of the ancestor's own, or on the class side an instance method of a
     module the ancestry extends (the class's singleton holds a copy of it, as an extend makes) */
  if (!c->scopes[si].is_cmethod != !e->sg && !(e->sg && comp_class_is_module(c, &c->classes[q]))) return -1;
  return si;
}

static int alias_writer_unresolved(Compiler *c, const ElabEntry *e);

/* Does an entry after a[i] on its class side declare the alias's name again
   (an attr that does replaces the alias, as a later definition does in
   CRuby)? */
static int alias_replaced_later(const ElabEntry *a, int n, int i) {
  for (int j = i + 1; !a[i].sg && j < n && a[j].cls == a[i].cls && a[j].sg == a[i].sg; j++)
    if (a[j].kind != LR_ALIAS && sp_streq(a[j].name, a[i].name)) return 1;
  return 0;
}

/* Each class side's aliases and the top level's (on the Toplevel
   pseudo-class, made only when there is one), found through the load
   record (elab_entries): `alias`, `alias_method` also wrapped in a
   visibility word, in `class << self` and `class << Const` bodies and in
   the arm a constant condition takes. An attr that declares the alias's
   name later on that class side replaces it, as the later definition does
   in CRuby. An alias of an accessor is a method of its own
   (alias_accessor_method), and so is an alias of an ancestor class's def
   (register_alias_methods, once the classes have their parents); binding
   any other is alias_register's. */
void register_aliases(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  int n = 0, tl = -1;
  ElabEntry *a = elab_entries(c, 1u << LR_ALIAS | 1u << LR_READER | 1u << LR_WRITER, &n);
  const LrDef **acc = sp_xcalloc((size_t)(n ? n : 1), sizeof *acc);
  unsigned char *inh = sp_xcalloc((size_t)(n ? n : 1), 1);
  for (int i = 0; i < n; i++) {
    if (a[i].kind != LR_ALIAS || !a[i].target || a[i].cls < 0 || alias_replaced_later(a, n, i)) continue;
    acc[i] = alias_accessor_version(c, &a[i]);
    /* Struct and Data install [] on the singleton itself. An extend or
       singleton include sits behind it, so do not copy that module's
       implementation into the alias. A prepend still comes first. */
    int record = a[i].sg && c->classes[a[i].cls].is_struct && is_aref_name(a[i].target) &&
                 elab_builtin_cmethod_at(c, a[i].cls, "[]", elab_point_of(c, a[i].node));
    int si = acc[i] || record ? -1 : alias_copy_source(c, &a[i]);
    /* (the def is kept on the alias for register_alias_methods, which makes
       its copy: asked again there, a method made since, an accessor alias's
       `def foo = @foo` under another name, reads as a later def of the
       alias's name, and the alias would get neither the copy nor a binding) */
    if (si >= 0) nt_node_set_int((NodeTable *)c->nt, a[i].node, "alias_copy_src", si + 1);
    inh[i] = si >= 0 || (!acc[i] && alias_writer_unresolved(c, &a[i]));
  }
  for (int i = 0; i < n; i++)
    if (acc[i] && !alias_accessor_method(c, &a[i], acc[i]->kind == LR_WRITER, acc[i]->node, acc[i]->node + 1)) acc[i] = NULL;
  for (int top = 0; top < 2; top++)
    for (int i = 0; i < n; i++) {
      if (a[i].kind != LR_ALIAS || !a[i].target || (a[i].cls < 0) != top || acc[i] || inh[i] || alias_replaced_later(a, n, i)) continue;
      if (top && tl < 0) tl = comp_toplevel_class_make(c);
      alias_register(c, &c->classes[top ? tl : a[i].cls], a[i].name, a[i].target, a[i].node, a[i].sg);
    }
  free(acc);
  free(inh);
  free(a);
  mtab_leave(c);
}

/* Does instance alias e name a writer that the record has no version of at
   the alias's point: the writer of a Struct or Data member, which the
   classes' parents may say (alias_of_member_writer), or a builtin's? The
   alias is bound once the classes have their parents
   (register_alias_methods). */
static int alias_writer_unresolved(Compiler *c, const ElabEntry *e) {
  char base[256];
  const LrDef *d = NULL;
  LoadPoint p;
  if (e->kind != LR_ALIAS || !e->target || e->sg || e->cls < 0 || !setter_base_name(e->target, base, sizeof base)) return 0;
  p = elab_point_of(c, e->node);
  return p.region < 0 || (elab_method_at(c, e->cls, e->target, 0, p, &d) != ELAB_YES && !d);
}

/* ...and does the class's chain give it a Struct or Data member's writer? */
static int alias_of_member_writer(Compiler *c, const ElabEntry *e) {
  char base[256];
  int dc = -1;
  return setter_base_name(e->target, base, sizeof base) && comp_writer_in_chain(c, e->cls, base, &dc) && dc >= 0 &&
         (c->classes[dc].is_struct || c->classes[dc].is_data);
}

/* Does a module the chain of the class method hold's class extends define the name hold's super asks for? */
static int alias_super_in_extended(Compiler *c, int hold) {
  const Scope *hs = &c->scopes[hold];
  const char *nm = comp_scope_def_name(c, hs);
  for (int k = hs->class_id, g = 0; nm && k >= 0 && g < c->nclasses; k = c->classes[k].parent, g++) {
    for (int e = 0; e < c->classes[k].nextended_mods; e++) {
      int m = c->classes[k].extended_mods[e];
      if (m >= 0 && m < c->nclasses && call_target(c, -1, m, nm, CT_OWN, NULL) >= 0) return 1;
    }
    if (k == c->classes[k].parent) break;
  }
  return 0;
}

/* The class method an extend put in the singleton ancestry of class cls as
   the copy of the module's def at node dn (the nearest one up the parents),
   or -1: where a super in an alias of that module method starts. The def's
   scopes are the chain of its node (a method's body and its copies). */
static int alias_extend_copy(Compiler *c, int cls, int dn) {
  int best = -1, bd = c->nclasses + 1;
  for (int si = comp_def_oldest(c, dn); si >= 0; si = comp_def_newer(c, si)) {
    const Scope *sc = &c->scopes[si];
    if (!sc->is_cmethod || !sc->is_extend_copy) continue;
    int d = 0;
    for (int k = cls; k >= 0 && d < bd; k = c->classes[k].parent, d++) {
      if (k == sc->class_id) { best = si; bd = d; break; }
      if (k == c->classes[k].parent) break;
    }
  }
  return best;
}

/* A copy of an initialize answers its last value, which may be a super
   into the initialize above it: each initialize a super reaches up the
   chain from copy di answers its value too (init_value), whether the
   super is the last value or not. */
static void alias_init_super_values(Compiler *c, int di) {
  for (int s = di, g = 0; s >= 0 && g < c->nscopes && scope_calls_super(c, s); g++) {
    int t = cplan_super_target(c, -1, &c->scopes[s], NULL);
    if (t < 0 || !scope_is_initialize(&c->scopes[t]) || c->scopes[t].init_value) break;
    c->scopes[t].init_value = 1;
    s = t;
  }
}

/* A String reader alias can capture the builtin before any Ruby body is
   installed. Give that version a scope the call plan can arm. */
static int alias_string_reader_scope(Compiler *c, const ElabEntry *e) {
  const LrDef *d = NULL;
  const char *target = e->target;
  LoadPoint p = elab_point_of(c, e->node);
  int found = elab_method_at(c, e->cls, target, 0, p, &d);
  if (found == ELAB_YES && d && d->kind == LR_ALIAS && d->scope > 0) {
    const Scope *original = &c->scopes[d->scope];
    if (original->class_id != e->cls || !original->alias_of ||
        !nt_int(c->nt, original->def_node, "alias_forwarder", 0)) return 0;
    target = original->alias_of;
  }
  else if (found != ELAB_NO || d) return 0;
  int arity = string_boxed_reader_arity(target);
  if (arity < 0) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int call;
  int def = disp_string_reader_def(nt, e->node, target, arity, &call);
  nt_node_set_int(nt, def, "alias_forwarder", 1);
  int scope = c->nscopes;
  comp_grow_node_arrays(c);
  walk_scope(c, def, c->nscope[e->node], e->cls);
  Scope *alias = &c->scopes[scope];
  free(alias->name);
  alias->name = sp_xstrdup(e->name);
  comp_touch_scope_shape(c, alias->idx);
  alias->alias_of = sp_xstrdup(target);
  comp_touch_scope(alias->idx);
  elab_attr_scope(c, e, scope);
  return 1;
}

/* An alias of an ancestor class's def, or of an initialize, the class's own
   too (alias_copy_source, which register_aliases asks before any method is
   made and keeps on the alias as alias_copy_src), is a method of the
   alias's class made of that def: a copy of its scope under the alias's
   name, the way an include puts a module's methods in its includer, so the
   class has the method the alias is, which a call through self from an
   inherited method reaches by dispatch where a name mapping met the
   ancestor's own. The scope keeps the def, whose name is the alias's
   #original_name, and is linked to the alias's version for the call plan
   (ct_def_version). Run once the classes have their parents, which the
   copy's body is walked under (an ivar it names is the ancestor's). A body
   that calls super keeps its owner's: the copy's super is that of the
   method the def is in the alias's class's ancestry (Scope.super_of). A
   copy of an initialize is not named initialize, so it is compiled with
   its value, and so is each initialize its super reaches
   (alias_init_super_values). An alias in a module is a method of the
   module's table, which an include copies, so the modules' go first
   (modules), before the includes; the copy of a module's method has no
   ancestry yet for a super to start from, and its alias is bound by
   name. */
void register_alias_methods(Compiler *c, int modules) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  int n = 0;
  ElabEntry *a = elab_entries(c, 1u << LR_ALIAS | 1u << LR_READER | 1u << LR_WRITER, &n);
  int *src = sp_xmalloc(sizeof *src * (size_t)(n ? n : 1));
  for (int i = 0; i < n; i++)
    src[i] = a[i].kind == LR_ALIAS && a[i].target && a[i].cls >= 0 && !alias_replaced_later(a, n, i) &&
             !comp_class_is_module(c, &c->classes[a[i].cls]) == !modules ? (int)nt_int(c->nt, a[i].node, "alias_copy_src", 0) - 1 : -1;
  int copied = 0;
  int string_cls = modules ? -1 : comp_core_class(c, CORE_STRING);
  for (int i = 0; i < n; i++) {
    if (string_cls >= 0 && a[i].cls == string_cls && !a[i].sg && a[i].kind == LR_ALIAS &&
        a[i].target && alias_string_reader_scope(c, &a[i])) {
      copied = 1;
      continue;
    }
    if (src[i] < 0 && a[i].kind == LR_ALIAS && a[i].target && a[i].cls >= 0 && !alias_replaced_later(a, n, i) &&
        !comp_class_is_module(c, &c->classes[a[i].cls]) == !modules && alias_writer_unresolved(c, &a[i])) {
      /* a member's store is the method; any other writer, or a failure to make it, is bound by name as it was */
      if (!modules && alias_of_member_writer(c, &a[i]) && alias_accessor_method(c, &a[i], 1, a[i].node, 0)) copied = 1;
      else alias_register(c, &c->classes[a[i].cls], a[i].name, a[i].target, a[i].node, a[i].sg);
      continue;
    }
    if (src[i] < 0) continue;
    if (modules && scope_calls_super(c, src[i])) {
      alias_register(c, &c->classes[a[i].cls], a[i].name, a[i].target, a[i].node, a[i].sg);
      continue;
    }
    /* (the def's method in the class's ancestry is looked up before the copy exists: the copy is a scope of the
       same def, and a link from it to itself is no ancestry) */
    int hold = -1, calls_super = scope_calls_super(c, src[i]);
    if (calls_super) {
      int dn = c->scopes[src[i]].def_node;
      hold = comp_shadowed_body(c, a[i].cls, a[i].sg, dn, NULL);
      if (hold < 0) hold = comp_method_version(c, a[i].cls, c->scopes[src[i]].name, a[i].sg, dn, NULL);
      if (hold < 0 && a[i].sg) hold = alias_extend_copy(c, a[i].cls, dn);
    }
    int di = scope_copy_to_class(c, src[i], a[i].cls, a[i].name, a[i].sg);
    c->scopes[di].alias_of = sp_xstrdup(comp_scope_user_name(&c->scopes[src[i]]));
    if (calls_super) {
      /* the def's method in the class's ancestry: a prepend's copy of it,
         else a mixin's or the owner's own */
      /* a class method whose super reaches a module the class extends, behind a later def of its name: the plan finds
         no method of that body for the copy's super to start from */
      if (hold >= 0 && a[i].sg && cplan_super_target(c, -1, &c->scopes[hold], NULL) < 0 &&
          alias_super_in_extended(c, hold)) {
        char msg[400];
        snprintf(msg, sizeof msg, "%s.%s: alias of an inherited class method whose `super` reaches a module the class "
                 "extends, behind a later definition of the name, is not supported; see docs/limitations.md",
                 c->classes[a[i].cls].name, a[i].name);
        unsupported_feature(c, a[i].node, msg);
      }
      c->scopes[di].super_of = (hold >= 0 ? hold : src[i]) + 1;
      if (scope_is_initialize(&c->scopes[src[i]])) alias_init_super_values(c, di);
    }
    elab_attr_scope(c, &a[i], di);
    copied = 1;
  }
  if (!modules) {
    int nb = 0;
    ElabEntry *b = elab_body_aliases(c, &nb);
    for (int i = 0; i < nb; i++) {
      int src_mi = !b[i].body ? b[i].scope
                 : call_target(c, -1, b[i].cls, b[i].target, b[i].sg ? CT_CMETHOD : 0, NULL);
      if (src_mi < 0 || c->scopes[src_mi].mixin_guarded || c->scopes[src_mi].entry != ENTRY_NONE ||
          c->scopes[src_mi].is_proc_form || c->scopes[src_mi].def_node < 0 ||
          (!b[i].body && !cplan_guard_kept_alias(c, b[i].node, b[i].cls, b[i].target, c->scopes[src_mi].def_node))) {
        if (!b[i].body) unsupported_feature(c, b[i].node, "cannot guard the method captured by a saved singleton alias");
        continue;
      }
      int hold = -1, calls_super = scope_calls_super(c, src_mi);
      if (calls_super) {
        int dn = c->scopes[src_mi].def_node;
        hold = comp_shadowed_body(c, b[i].cls, b[i].sg, dn, NULL);
        if (hold < 0) hold = comp_method_version(c, b[i].cls, c->scopes[src_mi].name, b[i].sg, dn, NULL);
        if (hold < 0 && b[i].sg) hold = alias_extend_copy(c, b[i].cls, dn);
      }
      int di = scope_copy_to_class(c, src_mi, b[i].cls, b[i].name, b[i].sg);
      const char *orig = c->scopes[src_mi].alias_of ? c->scopes[src_mi].alias_of : comp_scope_user_name(&c->scopes[src_mi]);
      c->scopes[di].alias_of = sp_xstrdup(orig);
      if (calls_super) {
        if (hold >= 0 && b[i].sg && cplan_super_target(c, -1, &c->scopes[hold], NULL) < 0 &&
            alias_super_in_extended(c, hold)) {
          char msg[400];
          snprintf(msg, sizeof msg, "%s.%s: alias of an inherited class method whose `super` reaches a module the class "
                   "extends, behind a later definition of the name, is not supported; see docs/limitations.md",
                   c->classes[b[i].cls].name, b[i].name);
          unsupported_feature(c, b[i].node, msg);
        }
        c->scopes[di].super_of = (hold >= 0 ? hold : src_mi) + 1;
        if (scope_is_initialize(&c->scopes[src_mi])) alias_init_super_values(c, di);
      }
      elab_attr_scope(c, &b[i], di);
      copied = 1;
    }
    free(b);
  }
  /* the copies' locals and ivars (register_locals ran before them) */
  if (copied) register_locals(c);
  free(src);
  free(a);
  mtab_leave(c);
}

/* Does an undef take name from class cls's class side where call id runs: the version of it the call meets there,
   down the class side's chain (a singleton undef of cls's or of a superclass's, an extended module's), is an undef
   (1), or the call's window holds one beside other versions, which it may meet (2)? 0 where no undef is met. */
int class_side_undef(Compiler *c, int id, int cls, const char *name) {
  ElabMeet m;
  const LrDef *ds[8];
  elab_call_meet(c, id, cls, name, 1, 0, &m, ds, 8);
  if (m.at == ELAB_NO) return m.d && m.d->kind == LR_UNDEF;
  if (m.at == ELAB_YES || m.win != ELAB_YES) return m.at == ELAB_YES ? 0 : 2;
  int undefs = 0;
  for (int i = 0; i < m.n && i < 8; i++) undefs += ds[i] && ds[i]->kind == LR_UNDEF;
  return !undefs ? 0 : undefs == m.n && m.n <= 8 ? 1 : 2;
}

/* Each class's undefs, from the load record (elab_entries), in the order
   the load phase runs them: a definition of the name on the same class side
   after the undef defines it again (`undef a; def a = 10`), so only an undef
   no later definition follows leaves the class without the method. */
void register_undefs(Compiler *c) {
  int n = 0;
  ElabEntry *a = elab_entries(c, 1u << LR_UNDEF | 1u << LR_DEF | 1u << LR_DEFINE_METHOD |
                                 1u << LR_READER | 1u << LR_WRITER | 1u << LR_ALIAS, &n);
  for (int i = 0; i < n; i++) {
    if (a[i].kind != LR_UNDEF || a[i].cls < 0) continue;
    if (a[i].sg) { c->classes[a[i].cls].has_cm_undef_remove = 1; continue; }
    int later = 0;
    for (int j = i + 1; j < n && !later; j++)
      later = a[j].kind != LR_UNDEF && a[j].cls == a[i].cls && a[j].sg == a[i].sg && sp_streq(a[j].name, a[i].name);
    if (!later) comp_add_undef(&c->classes[a[i].cls], a[i].name);
  }
  free(a);
}

/* Each class's removes, from the load record, as register_undefs takes the
   undefs: a remove_method of an instance method that no later definition of
   the name on the class follows leaves the table without the class's own,
   and a lookup goes on past the class (an undef stops it). On the class
   side, record that the class has a singleton removal/undef so call sites
   consult the load record at their point. */
void register_removes(Compiler *c) {
  int n = 0;
  ElabEntry *a = elab_entries(c, 1u << LR_REMOVE | 1u << LR_DEF | 1u << LR_DEFINE_METHOD |
                                 1u << LR_READER | 1u << LR_WRITER | 1u << LR_ALIAS, &n);
  for (int i = 0; i < n; i++) {
    if (a[i].kind != LR_REMOVE || a[i].cls < 0) continue;
    if (a[i].sg) { c->classes[a[i].cls].has_cm_undef_remove = 1; continue; }
    int later = 0;
    for (int j = i + 1; j < n && !later; j++)
      later = a[j].kind != LR_REMOVE && a[j].cls == a[i].cls && a[j].sg == a[i].sg && sp_streq(a[j].name, a[i].name);
    if (!later) comp_add_remove(&c->classes[a[i].cls], a[i].name);
  }
  free(a);
}

int is_c_ident(const char *s) {
  if (!s || !*s) return 0;
  for (const char *p = s; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || *p == '_')) return 0;
  return 1;
}

/* Register global variables ($g) and top-level constants (FOO). */
void register_globals_consts(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* Pass 1: collect alias $copy $orig mappings first so pass 2 can skip them. */
  NT_FOREACH_KIND(nt, NK_AliasGlobalVariableNode, id) {
    int nw_id  = nt_ref(nt, id, "new_name");
    int old_id = nt_ref(nt, id, "old_name");
    const char *nw  = nw_id  >= 0 ? nt_str(nt, nw_id,  "name") : NULL;
    const char *old = old_id >= 0 ? nt_str(nt, old_id, "name") : NULL;
    if (nw && nw[0] == '$' && is_c_ident(nw + 1) &&
        old && old[0] == '$' && is_c_ident(old + 1)) {
      /* (an alias names the global its old name stands for where it is
         made: `alias $c $a` after `alias $a $b` is $b too) */
      const char *to = comp_resolve_gvar(c, old + 1);
      if (sp_streq(to, nw + 1)) continue;
      comp_gvar_intern(c, to);             /* intern the original */
      comp_add_gvar_alias(c, nw + 1, to); /* $new -> $old */
    }
  }
  /* `$-v` and `$-w` are the interpreter's other names for `$VERBOSE`, and
     `$-d` for `$DEBUG`: they read and write the one flag. */
  comp_add_gvar_alias(c, "-v", "VERBOSE");
  comp_add_gvar_alias(c, "-w", "VERBOSE");
  comp_add_gvar_alias(c, "-d", "DEBUG");
  /* Pass 2: intern all other globals (skipping alias names). */
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE) continue;
    if (k == NK_GlobalVariableWriteNode || k == NK_GlobalVariableReadNode ||
        k == NK_GlobalVariableOperatorWriteNode || k == NK_GlobalVariableTargetNode ||
        k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      /* skip alias names - they resolve to the original and need no separate slot */
      /* (not $0 / $PROGRAM_NAME: the program name is sp_program_name, no slot) */
      if (nm && is_program_name_global(nm)) { }
      else if (nm && nm[0] == '$' && is_c_ident(nm + 1) &&
          sp_streq(nm + 1, comp_resolve_gvar(c, nm + 1)))
        comp_gvar_intern(c, nm + 1);
      else if (nm && nm[0] == '$' && nm[1] == '-' && !sp_streq(nm + 1, comp_resolve_gvar(c, nm + 1)))
        comp_gvar_intern(c, comp_resolve_gvar(c, nm + 1));
    }
    else if (k == NK_AliasGlobalVariableNode) {
      /* already handled in pass 1 */
    }
    else if (nt_is_const_target_kind(k)) {
      /* target in a multi-write: A, B = expr (a definite write); a path
         target (`Mod::A, ::B = ...`) interns its leaf name flat, as the
         path write does */
      const char *nm = const_key_at(c, id);
      if (nm && is_c_ident(nm) && !comp_class_c_name_exists(c, nm))
        comp_const_intern(c, nm)->const_def_write = 1;
    }
    else if (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
             k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode) {
      /* `Mod::X = v` / `Mod::X ||= v`: register the leaf constant by name so it
         gets a runtime slot. The module path is not modeled as a namespace; the
         leaf name is interned flat like a top-level constant. */
      int tgt = nt_ref(nt, id, "target");
      const char *nm = tgt >= 0 ? const_key_at(c, tgt) : NULL;
      if (nm && is_c_ident(nm) && !comp_class_c_name_exists(c, nm) && class_def_builder(nt, id) < 0) {
        LocalVar *cv = comp_const_intern(c, nm);
        if (k == NK_ConstantPathWriteNode) cv->const_def_write = 1;
      }
    }
    else if (k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode ||
             k == NK_ConstantOperatorWriteNode) {
      /* `CONST ||= v` (and friends) may be the constant's only definition */
      const char *nm = const_key_at(c, id);
      if (nm && is_c_ident(nm) && !comp_class_c_name_exists(c, nm))
        comp_const_intern(c, nm);
    }
    else if (k == NK_ConstantWriteNode) {
      const char *nm = const_key_at(c, id);
      /* a constant bound to a regex literal is resolved at compile time to a
         precompiled pattern, not stored as a runtime value */
      int rv = nt_ref(nt, id, "value");
      if (rv >= 0 && nt_kind(nt, rv) == NK_CallNode &&
          nt_name_is(nt, rv, SYM_FREEZE))
        rv = nt_ref(nt, rv, "receiver");
      int is_regex_const = rv >= 0 && nt_kind(nt, rv) == NK_RegularExpressionNode;
      /* regex constants: store with type TY_REGEX so call-type inference works */
      if (nm && is_regex_const) {
        LocalVar *cv = comp_const_intern(c, nm);
        lv_set_type(cv, TY_REGEX);
      }
      /* Do NOT skip when the name collides with a module: M::V = "str" is a
         value constant even though top-level `module V` exists. A class
         builder's write (`X = Class.new do ... end`) names the class, as a
         header does: no value constant. */
      if (nm && is_c_ident(nm) && !is_regex_const && class_def_builder(nt, id) < 0) {
        LocalVar *cv = comp_const_intern(c, nm);
        cv->const_def_write = 1;
        /* `CONST = SomeClass.new(...)`: reads of CONST during the new()
           (i.e. inside initialize or anything it calls) must raise
           NameError, since CONST is not yet bound. */
        int v = nt_ref(nt, id, "value");
        NodeKind vk = nt_kind(nt, v);
        if (vk == NK_CallNode && nt_name_is(nt, v, SYM_NEW)) {
          int vr = nt_ref(nt, v, "receiver");
          if (vr >= 0 && nt_kind(nt, vr) == NK_ConstantReadNode &&
              key_name(c, vr) && const_node_class_index(c, vr) >= 0)
            cv->init_guarded = 1;
        }
      }
    }
  }
}

/* Extract a symbol or string literal text from a node, or NULL. */
/* The link flag for an ffi_lib name, into out (#11363): a path (one with a
   '/') goes to the linker as it is; a library file name ("libz.so.1",
   "libz.1.dylib") is `-l:<file>` for GNU ld and lld, and on macOS, whose
   system libraries link from the SDK's stubs, `-l<name>` of its base name;
   a bare name ("z") is `-l<name>`. With `found` set, 1 only for a name this
   machine has a library file for (an Array's candidates are tried in order,
   as the ffi gem tries them), else 1 for any name. */
static int ffi_lib_exists_in_dirs(const char *file) {
  static const char *const dirs[] = { "/usr/lib", "/usr/local/lib", "/lib", "/usr/lib64", "/lib64",
    "/usr/lib/x86_64-linux-gnu", "/lib/x86_64-linux-gnu", "/usr/lib/aarch64-linux-gnu", "/lib/aarch64-linux-gnu",
    "/opt/homebrew/lib", "/opt/local/lib", NULL };
  char p[1024];
  for (int i = 0; dirs[i]; i++) {
    snprintf(p, sizeof p, "%s/%s", dirs[i], file);
    if (access(p, F_OK) == 0) return 1;
  }
  return 0;
}
static int ffi_lib_flag(const char *name, char *out, size_t cap, int found) {
  if (!name || !*name) return 0;
  size_t n = strlen(name);
  if (strchr(name, '/')) {
    if (found && access(name, F_OK) != 0) return 0;
    snprintf(out, cap, "%s", name);
    return 1;
  }
  int file = n > 3 && strncmp(name, "lib", 3) == 0 &&
             (strstr(name, ".so") || strstr(name, ".dylib") || strstr(name, ".a") || strstr(name, ".tbd"));
  if (file) {
#ifdef __APPLE__
    /* libz.1.dylib -> z */
    const char *dot = strchr(name + 3, '.');
    size_t bl = dot ? (size_t)(dot - (name + 3)) : n - 3;
    if (bl == 0) return 0;
    if (found) {
      char f[512];
      snprintf(f, sizeof f, "lib%.*s.dylib", (int)bl, name + 3);
      char sdk[640]; snprintf(sdk, sizeof sdk, "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/lib%.*s.tbd", (int)bl, name + 3);
      if (!ffi_lib_exists_in_dirs(name) && !ffi_lib_exists_in_dirs(f) && access(sdk, F_OK) != 0) return 0;
    }
    snprintf(out, cap, "-l%.*s", (int)bl, name + 3);
#else
    if (found && !ffi_lib_exists_in_dirs(name)) return 0;
    snprintf(out, cap, "-l:%s", name);
#endif
    return 1;
  }
  if (found) {
    char f[512]; int any = 0;
    static const char *const ext[] = { ".so", ".a", ".dylib", ".tbd", NULL };
    for (int i = 0; ext[i] && !any; i++) { snprintf(f, sizeof f, "lib%s%s", name, ext[i]); any = ffi_lib_exists_in_dirs(f); }
#ifdef __APPLE__
    if (!any) { char sdk[640]; snprintf(sdk, sizeof sdk, "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/lib/lib%s.tbd", name); any = access(sdk, F_OK) == 0; }
#endif
    if (!any) return 0;
  }
  snprintf(out, cap, "-l%s", name);
  return 1;
}

static const char *ffi_arg_str(const NodeTable *nt, int nid) {
  if (nid < 0) return NULL;
  NodeKind k = nt_kind(nt, nid);
  if (k == NK_NONE) return NULL;
  if (k == NK_SymbolNode) return nt_str(nt, nid, "value");
  if (k == NK_StringNode) return nt_str(nt, nid, "content");
  return NULL;
}

/* Resolve an ffi type-list argument to the ArrayNode it names, folding the
   compile-time forms a real adapter writes: `[:float].freeze`, a constant
   holding the list, and `[:float] * 24` (which the 24- and 25-parameter
   geometry entry points are written as). Answers the array node and, for the
   repeat form, how many times to repeat it. -1 when it is not constant. */
static int ffi_type_array_node(Compiler *c, int nid, int *out_repeat, int depth) {
  const NodeTable *nt = c->nt;
  *out_repeat = 1;
  if (nid < 0 || depth > 8) return -1;
  NodeKind k = nt_kind(nt, nid);
  if (k == NK_NONE) return -1;
  if (k == NK_ArrayNode) return nid;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, nid, "name");
    int recv = nt_ref(nt, nid, "receiver");
    if (!nm || recv < 0) return -1;
    if (sp_streq(nm, "freeze") || sp_streq(nm, "dup") || sp_streq(nm, "to_a"))
      return ffi_type_array_node(c, recv, out_repeat, depth + 1);
    if (sp_streq(nm, "*")) {
      int an; const int *av = nt_call_args(nt, nid, &an);
      if (an != 1 || !av) return -1;
      int n = ffi_arg_int(nt, av[0]);
      if (n < 0 || n > 4096) return -1;
      int inner_rep = 1;
      int arr = ffi_type_array_node(c, recv, &inner_rep, depth + 1);
      if (arr < 0) return -1;
      *out_repeat = n * inner_rep;
      return arr;
    }
    return -1;
  }
  if (k == NK_ConstantReadNode) {
    const char *cn = nt_str(nt, nid, "name");
    if (!cn) return -1;
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
      const char *wn = const_key_at(c, w);
      if (!wn || !sp_streq(wn, cn)) continue;
      return ffi_type_array_node(c, nt_ref(nt, w, "value"), out_repeat, depth + 1);
    }
  }
  return -1;
}

/* Extract an integer literal value, or -1. */
int ffi_arg_int(const NodeTable *nt, int nid) {
  if (nid < 0) return -1;
  NodeKind k = nt_kind(nt, nid);
  if (k == NK_NONE) return -1;
  if (k == NK_IntegerNode) return (int)nt_int(nt, nid, "value", 0);
  return -1;
}

/* Map an FFI spec string to the Spinel TyKind used for return types. */
TyKind ffi_spec_to_ty(const char *spec) {
  const FfiSpecInfo *info = ffi_spec_lookup(spec);
  return info ? info->ty : TY_UNKNOWN;
}

/* The type of an ffi_func's answer. A fixed 64-bit integer whose range the
   target's Integer does not hold -- an :int64 where sp_int is 32 bits, a
   :uint64 on any target -- is boxed, so the call answers an Integer or a
   Bignum (sp_box_i64 / sp_box_u64) and keeps every value C returns, as
   the ffi gem does. Any other spec is ffi_spec_to_ty's. */
int ffi_int64_boxes(const char *spec) {
  FfiInt64Kind k = ffi_spec_int64(spec);
  return k == FFI_U64 || (k == FFI_I64 && sp_target_int_bits < 64);
}
TyKind ffi_ret_to_ty(const char *spec) {
  return ffi_int64_boxes(spec) ? TY_POLY : ffi_spec_to_ty(spec);
}

/* Loud reject of an FFI declaration called with too few arguments. Arity is
   purely syntactic, so unlike a non-literal argument (which the DSL may fold
   from a compile-time string/int form -- see test/i1011.rb) a missing argument
   is always an author error: report it against its source line and stop,
   instead of silently dropping the decl and surfacing an opaque `unsupported`
   at the eventual call site. This is an analyze-phase error -- `unsupported`
   is a codegen primitive whose recovery context is not armed here. */
__attribute__((noreturn)) static void ffi_decl_error(Compiler *c, int node, const char *msg) {
  const NodeTable *nt = c->nt;
  int ln  = (int)nt_int(nt, node, "node_line", 0);
  int fid = (int)nt_int(nt, node, "node_file", 0);
  const char *file = nt_file_path(nt, fid);
  if (!file || !*file) file = nt->source_file;
  if (!file || !*file) file = "source.rb";
  fprintf(stderr, "spinel: %s:%d: %s\n", file, ln, msg);
  exit(1);
}

/* Lexically collapse "." and ".." segments of an absolute-or-relative path,
   in place (the folded-string buffer is ours). Mirrors File.expand_path's
   lexical behavior for the compile-time folds below. */
static void ffi_path_collapse(char *p, size_t size) {
  char out[1024]; size_t o = 0;
  int abs = p[0] == '/';
  const char *s = p;
  while (*s) {
    while (*s == '/') s++;
    const char *seg = s;
    while (*s && *s != '/') s++;
    size_t sl = (size_t)(s - seg);
    if (sl == 0) continue;
    if (sl == 1 && seg[0] == '.') continue;
    if (sl == 2 && seg[0] == '.' && seg[1] == '.') {
      /* A relative path keeps a leading ".." (nothing precedes it to pop),
         and stacks further ".." onto an already-leading ".." run -- lexical
         cleanpath, like Pathname#cleanpath. An absolute path's ".." above
         root is dropped. */
      int prev_dotdot = o >= 3 && out[o - 1] == '.' && out[o - 2] == '.' && out[o - 3] == '/';
      if (!abs && (o == 0 || prev_dotdot)) {
        if (o + 4 >= sizeof out) return;
        out[o++] = '/'; out[o++] = '.'; out[o++] = '.';
      }
      else {
        while (o > 0 && out[o - 1] != '/') o--;  /* pop the previous segment */
        if (o > 0) o--;
      }
      continue;
    }
    if (o + 1 + sl + 1 >= sizeof out) return;  /* too long: leave as-is */
    out[o++] = '/';
    memcpy(out + o, seg, sl); o += sl;
  }
  out[o] = 0;
  if (abs) snprintf(p, size, "%s", o ? out : "/");
  else snprintf(p, size, "%s", o ? out + 1 : ".");
}

/* Fold a compile-time string expression for FFI decl arguments: a plain
   literal, adjacent literals ("a" "b"), String#+ of foldable halves,
   __dir__, and File.expand_path(<foldable>[, <foldable>]). Returns a
   malloc'd string, or NULL when the expression is not compile-time
   foldable. (test/i1011.rb pins the contract.) */
static char *ffi_fold_str(Compiler *c, int nid) {
  const NodeTable *nt = c->nt;
  if (nid < 0) return NULL;
  const char *ty = nt_type(nt, nid);
  NodeKind k = nt_kind(nt, nid);
  if (!ty) return NULL;
  if (k == NK_StringNode) {
    const char *s = nt_str(nt, nid, "content");
    if (!s) s = nt_str(nt, nid, "unescaped");
    return s ? sp_xstrdup(s) : NULL;
  }
  if (k == NK_InterpolatedStringNode) {
    /* adjacent literals fold; any embedded expression does not */
    int pn = 0; const int *parts = nt_arr(nt, nid, "parts", &pn);
    size_t total = 1;
    for (int i = 0; i < pn; i++) {
      if (nt_kind(nt, parts[i]) != NK_StringNode) return NULL;
      const char *p = nt_str(nt, parts[i], "content");
      if (!p) p = nt_str(nt, parts[i], "unescaped");
      if (!p) return NULL;
      total += strlen(p);
    }
    char *r = sp_xmalloc(total);
    if (!r) { perror("malloc"); exit(1); }
    r[0] = 0;
    for (int i = 0; i < pn; i++) {
      const char *p = nt_str(nt, parts[i], "content");
      if (!p) p = nt_str(nt, parts[i], "unescaped");
      strcat(r, p);
    }
    return r;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, nid, "name");
    int rcv = nt_ref(nt, nid, "receiver");
    int an; const int *av = nt_call_args(nt, nid, &an);
    if (nm && sp_streq(nm, "+") && rcv >= 0 && an == 1) {
      char *l = ffi_fold_str(c, rcv);
      char *r = l ? ffi_fold_str(c, av[0]) : NULL;
      if (l && r) {
        size_t n = strlen(l) + strlen(r) + 1;
        char *j = sp_xmalloc(n);
        if (!j) { perror("malloc"); exit(1); }
        snprintf(j, n, "%s%s", l, r);
        free(l); free(r);
        return j;
      }
      free(l); free(r);
      return NULL;
    }
    if (nm && sp_streq(nm, "__dir__") && rcv < 0 && an == 0) {
      /* the source file's directory (same convention as the codegen fold);
         in a required file, that file's own (#4839) */
      char dir[1024];
      an_node_dir(nt, nid, dir, sizeof dir);
      return sp_xstrdup(dir);
    }
    if (nm && sp_streq(nm, "expand_path") && rcv >= 0 && (an == 1 || an == 2) &&
        nt_kind(nt, rcv) == NK_ConstantReadNode &&
        nt_name_is(nt, rcv, SYM_FILE)) {
      char *rel = ffi_fold_str(c, av[0]);
      if (!rel) return NULL;
      char *base = NULL;
      if (an == 2) { base = ffi_fold_str(c, av[1]); if (!base) { free(rel); return NULL; } }
      /* A relative path with no base is relative to the working directory,
         as CRuby's File.expand_path has it: here the compile's, where the
         link that takes it runs. Kept relative, `ffi_lib
         File.expand_path("libfoo.so")` linked as `-l:libfoo.so`, searched on
         the library path instead of read from that directory. `~` and a
         drive-letter path stay as written. */
      char joined[1024], cwd[1024];
      int abs = rel[0] == '/' || rel[0] == '\\' || rel[0] == '~' ||
                (((rel[0] | 0x20) >= 'a' && (rel[0] | 0x20) <= 'z') && rel[1] == ':');
      if (abs) snprintf(joined, sizeof joined, "%s", rel);
      else if (base) snprintf(joined, sizeof joined, "%s/%s", base, rel);
      else if (getcwd(cwd, sizeof cwd)) snprintf(joined, sizeof joined, "%s/%s", cwd, rel);
      else snprintf(joined, sizeof joined, "%s", rel);
      free(rel); free(base);
      ffi_path_collapse(joined, sizeof joined);
      return sp_xstrdup(joined);
    }
  }
  return NULL;
}

/* The absolute path a whole-file read in a required library names, built
   only from an absolute literal or File.expand_path("...", __dir__)
   (malloc'd), or NULL. In particular a relative path resolved against the
   working directory must still use the working directory of the running
   program. */
char *an_library_read_path(Compiler *c, int nid) {
  const NodeTable *nt = c->nt;
  /* File zero is the entry program. A require_relative child has no
     library tier, but still has its own root in the load graph. */
  if (nid < 0) return NULL;
  /* A source marker changes the displayed file, not where the read runs. */
  long long fid = nt_int(nt, nid, "node_src_file", -1);
  if (fid < 0) fid = nt_int(nt, nid, "node_file", -1);
  if (fid <= 0 || fid >= nt->nfile_roots) return NULL;
  if (nt_kind(nt, nid) == NK_StringNode) {
    const char *lit = nt_str(nt, nid, "content");
    if (!lit || lit[0] != '/' || strlen(lit) != nt_str_len(nt, nid, "content")) return NULL;
    return sp_xstrdup(lit);
  }
  if (nt_kind(nt, nid) != NK_CallNode || !nt_str_is(nt, nid, "name", "expand_path")) return NULL;
  int n, recv = nt_ref(nt, nid, "receiver");
  const int *args = nt_call_args(nt, nid, &n);
  if (n != 2 || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode || !nt_name_is(nt, recv, SYM_FILE) ||
      nt_kind(nt, args[0]) != NK_StringNode || nt_kind(nt, args[1]) != NK_CallNode ||
      nt_ref(nt, args[1], "receiver") >= 0 || !nt_str_is(nt, args[1], "name", "__dir__")) return NULL;
  const char *rel = nt_str(nt, args[0], "content");
  if (!rel || strlen(rel) != nt_str_len(nt, args[0], "content") || rel[0] == '~') return NULL;
  char dir[1024];
  an_node_dir(nt, args[1], dir, sizeof dir);
  if (strlen(dir) + strlen(rel) + 2 > sizeof dir) return NULL;
  return ffi_fold_str(c, nid);
}

/* Append `add` to a semicolon-joined per-module list, allocating the string or
   growing it in place. The ffi_lib and ffi_cflags merges share this. */
void ffi_semi_append(char **slot, const char *add) {
  if (!*slot) { *slot = sp_xstrdup(add); if (!*slot) { perror("strdup"); exit(1); } return; }
  size_t n = strlen(*slot) + 1 + strlen(add) + 1;
  char *merged = sp_xmalloc(n);
  if (!merged) { perror("malloc"); exit(1); }
  snprintf(merged, n, "%s;%s", *slot, add);
  free(*slot);
  *slot = merged;
}

void *ffi_grow(void *p, int n, int *cap, int init, size_t sz) {
  if (n < *cap) return p;
  *cap = *cap ? *cap * 2 : init;
  p = sp_xrealloc(p, sz * (size_t)*cap);
  if (!p) { perror("realloc"); exit(1); }
  return p;
}

/* 1 + the index of the ffi_struct `spec` names in module `mod`, 0 when it
   names none: a type spec of the table, or a callback, is never a struct. */
static int ffi_struct_spec(Compiler *c, const char *mod, const char *spec) {
  if (!spec || ffi_spec_lookup(spec) || ffi_find_callback(c, mod, spec) >= 0) return 0;
  for (int i = 0; i < c->n_ffi_structs; i++)
    if (sp_streq(c->ffi_structs[i].mod, mod) && sp_streq(c->ffi_structs[i].name, spec)) return i + 1;
  return 0;
}

/* An ffi_func arg or return spec naming an ffi_struct of its module passes
   that struct by value (raylib's Color, Vector2, Rectangle). Resolved once
   every declaration is in, since a struct may be declared after the function
   using it. The spec becomes "ptr" -- the Ruby side holds the struct's
   pointer, as Name_new answers it -- and arg_struct / ret_struct keep the
   struct for the C side: the extern's prototype, the dereference of the
   argument, the copy of the answer (codegen). */
static void ffi_resolve_struct_specs(Compiler *c) {
  for (int fi = 0; fi < c->n_ffi_funcs; fi++) {
    FfiFunc *f = &c->ffi_funcs[fi];
    if (f->via_fp) continue;   /* the ffi package's own attach: its types are its own */
    int rs = ffi_struct_spec(c, f->mod, f->ret);
    if (rs) { free(f->ret); f->ret = sp_xstrdup("ptr"); f->ret_struct = rs; }
    for (int ai = 0; ai < f->nargs; ai++) {
      int as = ffi_struct_spec(c, f->mod, f->args[ai]);
      if (!as) continue;
      if (!f->arg_struct) f->arg_struct = sp_xcalloc((size_t)f->nargs, sizeof(int));
      free(f->args[ai]); f->args[ai] = sp_xstrdup("ptr");
      f->arg_struct[ai] = as;
    }
    if ((f->arg_struct || f->ret_struct) && f->offload)
      ffi_decl_error(c, f->offload - 1, "`offload: true` on an ffi_func passing an ffi_struct by value is not supported");
  }
}

/* Register a ffi_func / ffi_const / ffi_buffer / ffi_read_* declared in
   module bodies. Called during analyze_program before fixpoint. */
/* A native_func is a module function of its module: a bare call to it in one
   of the module's own singleton methods (`hexdigest(x)` in `def self.twice`)
   is the call on the module, as `Hasher.hexdigest(x)` is (#7205). The
   module's own def of that name, if it has one, is what the call reaches;
   the def standing in for the native_func (desugar_native_func_defs) is not
   one. */
static void bare_native_func_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (c->n_native_funcs == 0) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || nt_ref(nt, id, "receiver") >= 0) continue;
    Scope *sc = comp_scope_of(c, id);
    if (!sc || !sc->is_cmethod || sc->class_id < 0) continue;
    const char *mod = c->classes[sc->class_id].name;
    if (comp_native_find(c, mod, nm) < 0) continue;
    int mi = call_target(c, id, sc->class_id, nm, CT_CMETHOD, NULL);
    if (mi >= 0 && !comp_scope_native_twin(c, mi)) continue;
    int cr = nt_new_node(nt, "ConstantReadNode");
    if (cr < 0) continue;
    nt_node_set_str(nt, cr, "name", mod);
    comp_node_set_class(c, cr, sc->class_id);
    comp_grow_node_arrays(c);
    c->nscope[cr] = c->nscope[id];
    nt_node_set_ref(nt, id, "receiver", cr);
  }
}

/* A `native_share` kind word ("keeps", "answers"): its NSH_* bit, or 0 */
static unsigned native_share_kind(const char *kind) {
  static const char *const words[] = { "keeps", "answers" };
  static const unsigned bits[] = { NSH_KEEPS, NSH_ANSWERS };
  for (int i = 0; kind && i < 2; i++)
    if (strcmp(kind, words[i]) == 0) return bits[i];
  return 0;
}

static int ffi_decl_in_package(Compiler *c, int node) {
  int fid = (int)nt_int(c->nt, node, "node_file", -1);
  return nt_file_tier(c->nt, fid) == SP_LIB_PACKAGE;
}

void register_ffi_decls(Compiler *c) {
  const NodeTable *nt = c->nt;
  int ndk = 0; const NodeKind *dk = class_def_module_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    const char *mname = class_def_is_module(nt, id) ? class_def_key(c, id) : NULL;
    if (!mname) continue;
    /* A module that extends FFI::Library is the ffi gem's: its ffi_lib,
       attach_function, callback and typedef are runtime calls into the
       bundled package (packages/ffi), not this compile-time DSL. */
    if (comp_ffi_library_module(nt, mname)) {
      /* (but for its literal attaches of scalar types, which a constant
         calls through the pointer the attach resolves: ffi_attach_direct) */
      int fb = class_def_body(nt, id), fn = 0;
      const int *fst = fb >= 0 ? nt_arr(nt, fb, "body", &fn) : NULL;
      for (int k = 0; k < fn; k++) {
        const char *fname = NULL, *csym = NULL, *ret = NULL;
        int arr = -1;
        if (!ffi_attach_direct_stmt(nt, fb, fst[k]) || !ffi_attach_direct(nt, fst[k], &fname, &csym, &arr, &ret)) continue;
        if (ffi_find_func(c, mname, fname) >= 0) continue;
        int en = 0;
        const int *els = nt_arr(nt, arr, "elements", &en);
        char **specs = sp_xmalloc(sizeof(char *) * (size_t)(en + 1));
        if (!specs) { perror("malloc"); exit(1); }
        for (int ei = 0; ei < en; ei++) specs[ei] = sp_xstrdup(ffi_spec_canon(nt_str(nt, els[ei], "value")));
        c->ffi_funcs = ffi_grow(c->ffi_funcs, c->n_ffi_funcs, &c->c_ffi_funcs, 16, sizeof(FfiFunc));
        FfiFunc *f = &c->ffi_funcs[c->n_ffi_funcs++];
        memset(f, 0, sizeof *f);
        f->mod = sp_xstrdup(mname);
        f->name = sp_xstrdup(fname);
        f->csym = csym ? sp_xstrdup(csym) : NULL;
        f->ret = sp_xstrdup(ffi_spec_canon(ret));
        f->args = specs;
        f->nargs = en;
        f->via_fp = 1;
        f->mod_cid = elab_header_class(c, id, NULL, NULL);
      }
      continue;
    }
    int body = class_def_body(nt, id);
    int sn = 0;
    const int *stmts = body >= 0 ? nt_arr(nt, body, "body", &sn) : NULL;
    /* Pre-scan for `native_lib "feat"`: its strict-require feature name is
       stamped onto every native_func of this module regardless of order. */
    const char *mod_feat = NULL;
    for (int k = 0; k < sn; k++) {
      int s = stmts[k];
      NodeKind sk = nt_kind(nt, s);
      if (sk != NK_CallNode) continue;
      if (nt_ref(nt, s, "receiver") >= 0) continue;
      const char *dn = nt_str(nt, s, "name");
      if (dn && sp_streq(dn, "native_lib")) {
        int a = nt_ref(nt, s, "arguments");
        int na = 0;
        const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &na) : NULL;
        if (na >= 1) mod_feat = ffi_arg_str(nt, av[0]);
        break;
      }
    }
    /* Pre-scan for `native_struct "Name", "sp_CStruct"[, "free_sym"]`: registers
       Name as a native (C-backed) class so native_new/native_method below can
       bind to its class index, regardless of declaration order.

       Every declaration in the module is registered, not just the first: with
       two of them the second class did not exist at all, and its `native_new`
       and `native_method` bound to the first one's index -- the emitted extern
       gave `sp_Second_new` the return type of `sp_First`. `native_cid` seeds
       from the FIRST, which is what a `native_new` written ahead of its own
       `native_struct` binds to; the walk below re-points it as each
       declaration is passed, so several classes in one module bind in
       declaration order. */
    int native_cid = -1;
    for (int k = 0; k < sn; k++) {
      int s = stmts[k];
      NodeKind sk = nt_kind(nt, s);
      if (sk != NK_CallNode) continue;
      if (nt_ref(nt, s, "receiver") >= 0) continue;
      const char *dn = nt_str(nt, s, "name");
      if (!dn || !sp_streq(dn, "native_struct")) continue;
      int a = nt_ref(nt, s, "arguments");
      int na = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &na) : NULL;
      if (na < 2) continue;
      const char *clsname = ffi_arg_str(nt, av[0]);
      const char *cstruct = ffi_arg_str(nt, av[1]);
      const char *freesym = na >= 3 ? ffi_arg_str(nt, av[2]) : NULL;
      if (!clsname || !cstruct) continue;
      /* A qualified declaration ("IO::Buffer") registers by its LEAF -- the
         constant-path lookups are leaf-keyed throughout -- and keeps the
         qualified spelling as the Ruby-visible name (class_ruby_name), so
         `b.class` and sp_class_to_s render it as CRuby does. */
      const char *leaf = strrchr(clsname, ':');
      leaf = leaf ? leaf + 1 : clsname;
      int ex = comp_class_at_ruby_path(c, clsname);
      /* Any class body spelled under the BARE leaf (`class Buffer`) shares
         the leaf key with a qualified declaration ("IO::Buffer"), and the
         leaf-keyed class table would silently merge the user's class into
         the native one (native flag, c_struct, display name all
         overwritten -- whichever registers first). Refuse that loudly. A
         reopen spelled with the same qualified path (the binding's own
         `class IO::Buffer ... end`) is the class and passes. */
      if (leaf != clsname) {
        int nck = 0; const NodeKind *ck = class_def_kinds(&nck);
        for (int dj = 0; dj < nck; dj++) NT_FOREACH_KIND(nt, ck[dj], ucn) {
          int ucp = class_def_is_class(nt, ucn) ? nt_ref(nt, ucn, "constant_path") : -1;
          NodeKind ucpk = nt_kind(nt, ucp);
          const char *ucpn = ucp >= 0 ? key_name(c, ucp) : NULL;
          if (!ucpn || !sp_streq(ucpn, leaf) || nt_str(nt, ucp, "qc_name")) continue;
          /* a class the collision qualifier already registered under its
             own path (`Cache::Store` beside "OpenSSL::X509::Store") is a
             distinct class, not a merge: its registered name is no longer
             the leaf */
          { const char *reg = nt_str(nt, ucn, "name");
            if (reg && !sp_streq(reg, leaf)) continue; }
          /* rebuild the definition's own qualified spelling; a bare
             `class Buffer`, a differently-qualified `class Other::Buffer`,
             and a root-anchored `class ::Buffer` all share the leaf key
             without BEING this class */
          char qn[256];
          qn[0] = 0;
          if (ucpk == NK_ConstantPathNode) {
            const char *segs[8];
            int nseg = 0, ok = 1;
            for (int par = nt_ref(nt, ucp, "parent"); par >= 0 && ok; ) {
              const char *pty = nt_type(nt, par);
              NodeKind pk = nt_kind(nt, par);
              const char *pn = nt_str(nt, par, "name");
              if (!pty || !pn || nseg >= 8) { ok = 0; break; }
              segs[nseg++] = pn;
              if (pk == NK_ConstantReadNode) break;
              if (pk != NK_ConstantPathNode) { ok = 0; break; }
              par = nt_ref(nt, par, "parent");   /* -1 = root anchor: done */
            }
            if (ok) {
              for (int si = nseg - 1; si >= 0; si--) {
                if (qn[0]) strncat(qn, "::", sizeof qn - strlen(qn) - 1);
                strncat(qn, segs[si], sizeof qn - strlen(qn) - 1);
              }
              if (qn[0]) strncat(qn, "::", sizeof qn - strlen(qn) - 1);
            }
          }
          strncat(qn, leaf, sizeof qn - strlen(qn) - 1);
          if (!sp_streq(qn, clsname))
            ffi_decl_error(c, ucn,
                           "this class shares its name with a native class declared under a "
                           "qualified path (constant lookups are leaf-keyed, so the two would "
                           "merge); rename the class");
        }
      }
      int cid;
      if (ex >= 0) cid = ex;
      else { comp_class_new(c, leaf, -1); cid = c->nclasses - 1; }
      if (native_cid < 0) native_cid = cid;
      ClassInfo *nc = &c->classes[cid];
      nc->is_native_class = 1;
      if (!nc->native_decl) nc->native_decl = s + 1;
      if (leaf != clsname && !nc->ruby_name_cache) { nc->ruby_name_cache = sp_xstrdup(clsname); comp_class_path_moved(); }
      free(nc->c_struct); nc->c_struct = sp_xstrdup(cstruct);
      if (freesym) { free(nc->native_free); nc->native_free = sp_xstrdup(freesym); }
    }
    for (int k = 0; k < sn; k++) {
      int s = stmts[k];
      NodeKind sk = nt_kind(nt, s);
      if (sk != NK_CallNode) continue;
      if (nt_ref(nt, s, "receiver") >= 0) continue;
      const char *dname = nt_str(nt, s, "name");
      if (!dname) continue;
      int an; const int *args = nt_call_args(nt, s, &an);

      /* native_func :name, [arg_specs], ret_spec, "c_symbol" (Path B).
         Specs are the spinel type language (any/string/int/float/bool). */
      if (sp_streq(dname, "native_func")) {
        if (an < 4) continue;
        const char *fname = ffi_arg_str(nt, args[0]);
        NodeKind arr_k = nt_kind(nt, args[1]);
        const char *ret_spec = ffi_arg_str(nt, args[2]);
        const char *csym = ffi_arg_str(nt, args[3]);
        if (!fname || !ret_spec || !csym || arr_k != NK_ArrayNode) continue;
        int en = 0;
        const int *elems = nt_arr(nt, args[1], "elements", &en);
        char **arg_specs = sp_xmalloc(sizeof(char *) * (size_t)(en + 1));
        for (int ei = 0; ei < en; ei++) {
          const char *spec = ffi_arg_str(nt, elems[ei]);
          arg_specs[ei] = sp_xstrdup(spec ? spec : "");
        }
        c->native_funcs = ffi_grow(c->native_funcs, c->n_native_funcs, &c->c_native_funcs, 16, sizeof(NativeFunc));
        int ni = c->n_native_funcs++;
        c->native_funcs[ni].mod  = sp_xstrdup(mname);
        c->native_funcs[ni].name = sp_xstrdup(fname);
        c->native_funcs[ni].ret  = sp_xstrdup(ret_spec);
        c->native_funcs[ni].csym = sp_xstrdup(csym);
        c->native_funcs[ni].feat = sp_xstrdup(mod_feat ? mod_feat : "");
        c->native_funcs[ni].args = arg_specs;
        c->native_funcs[ni].nargs = en;
        continue;
      }

      /* native_new [arg_specs], "csym"  and
         native_method :name, [arg_specs], ret_spec, "csym"
         bind a native class's constructor / instance methods to C symbols. */
      if ((sp_streq(dname, "native_new") || sp_streq(dname, "native_method")) && native_cid >= 0) {
        int is_ctor = sp_streq(dname, "native_new");
        int need = is_ctor ? 2 : 4;
        if (an < need) continue;
        const char *mname_m = is_ctor ? "new" : ffi_arg_str(nt, args[0]);
        int arr_i = is_ctor ? 0 : 1;
        NodeKind arr_k = nt_kind(nt, args[arr_i]);
        const char *ret_spec = is_ctor ? "" : ffi_arg_str(nt, args[2]);
        const char *csym = ffi_arg_str(nt, args[is_ctor ? 1 : 3]);
        if (!mname_m || !csym || !ret_spec || arr_k != NK_ArrayNode) continue;
        int en = 0;
        const int *elems = nt_arr(nt, args[arr_i], "elements", &en);
        char **arg_specs = sp_xmalloc(sizeof(char *) * (size_t)(en + 1));
        for (int ei = 0; ei < en; ei++) {
          const char *spec = ffi_arg_str(nt, elems[ei]);
          arg_specs[ei] = sp_xstrdup(spec ? spec : "");
        }
        c->native_methods = ffi_grow(c->native_methods, c->n_native_methods, &c->c_native_methods, 16, sizeof(NativeMethod));
        int mi = c->n_native_methods++;
        c->native_methods[mi].class_id = native_cid;
        c->native_methods[mi].kind = is_ctor ? 1 : 0;
        c->native_methods[mi].name = sp_xstrdup(mname_m);
        c->native_methods[mi].ret  = sp_xstrdup(ret_spec);
        c->native_methods[mi].csym = sp_xstrdup(csym);
        c->native_methods[mi].args = arg_specs;
        c->native_methods[mi].rest = en > 0 && sp_streq(arg_specs[en - 1], "rest");
        c->native_methods[mi].nargs = c->native_methods[mi].rest ? en - 1 : en;
        c->native_methods[mi].share = 0;
        c->native_methods[mi].share_csym = NULL;
        continue;
      }
      /* native_share "name", [arg_specs], "kind"[, "csym"]  (or "name",
         "kind" for every binding of the name): what the bindings declared
         above do with the String their object keeps.
         "new" names the constructors; kind is "keeps" or "answers", and csym
         the form taking or answering that String as the shared handle.
         Strings, not Symbols: a Symbol in a binding joins the program's own. */
      if (is_native_share_decl(dname) && native_cid >= 0 && an >= 2) {
        const char *sname = ffi_arg_str(nt, args[0]);
        int has_specs = nt_kind(nt, args[1]) == NK_ArrayNode;
        int ki = has_specs ? 2 : 1;
        const char *kind = ki < an ? ffi_arg_str(nt, args[ki]) : NULL;
        const char *hsym = ki + 1 < an ? ffi_arg_str(nt, args[ki + 1]) : NULL;
        unsigned bit = native_share_kind(kind);
        if (!sname || !bit) continue;
        int sn = 0;
        const int *se = has_specs ? nt_arr(nt, args[1], "elements", &sn) : NULL;
        for (int k = 0; k < c->n_native_methods; k++) {
          NativeMethod *m = &c->native_methods[k];
          if (m->class_id != native_cid || m->kind != is_new_name(sname) || !sp_streq(m->name, sname)) continue;
          int same = !has_specs || (m->nargs == sn && !m->rest);
          for (int ei = 0; same && has_specs && ei < sn; ei++) {
            const char *spec = ffi_arg_str(nt, se[ei]);
            same = spec && sp_streq(spec, m->args[ei]);
          }
          if (!same) continue;
          m->share |= bit;
          if (bit == NSH_KEEPS) c->classes[native_cid].native_share_keeps = 1;
          if (hsym && !m->share_csym) {
            m->share_csym = sp_xstrdup(hsym);
          }
        }
        continue;
      }
      /* The classes themselves are registered in the pre-scan above; what this
         pass takes from a `native_struct` is which class the declarations that
         follow it belong to. */
      if (sp_streq(dname, "native_struct")) {
        const char *sname = an >= 1 ? ffi_arg_str(nt, args[0]) : NULL;
        int scid = sname ? comp_class_at_ruby_path(c, sname) : -1;
        if (scid >= 0) native_cid = scid;
        continue;
      }

      /* native_subclass "header", "scan": the class may be subclassed (#9269) */
      if (sp_streq(dname, "native_subclass") && native_cid >= 0) {
        const char *hdr = an >= 1 ? ffi_arg_str(nt, args[0]) : NULL;
        const char *scan = an >= 2 ? ffi_arg_str(nt, args[1]) : NULL;
        if (!hdr || !scan) continue;
        ClassInfo *nc = &c->classes[native_cid];
        free(nc->native_sub_header); nc->native_sub_header = sp_xstrdup(hdr);
        free(nc->native_sub_scan); nc->native_sub_scan = sp_xstrdup(scan);
        continue;
      }
      /* native_obj_reflect: the package consumes the generic object->hash
         reflection (sp_obj_to_hash); codegen installs it when Structs exist. */
      if (sp_streq(dname, "native_obj_reflect")) { c->native_obj_reflect = 1; continue; }

      /* native_obj "packages/<pkg>/<file>.o": a carried C object linked only
         when this module's strict-require feature is present (Path B). */
      if (sp_streq(dname, "native_obj")) {
        if (an < 1) continue;
        const char *objp = ffi_arg_str(nt, args[0]);
        for (int k = 0; objp && k < c->n_native_objs; k++) if (sp_streq(c->native_objs[k].path, objp)) objp = NULL;
        if (!objp) continue;
        c->native_objs = ffi_grow(c->native_objs, c->n_native_objs, &c->c_native_objs, 8, sizeof(NativeObj));
        int oi = c->n_native_objs++;
        c->native_objs[oi].mod  = sp_xstrdup(mname);
        c->native_objs[oi].path = sp_xstrdup(objp);
        c->native_objs[oi].feat = sp_xstrdup(mod_feat ? mod_feat : "");
        continue;
      }

      if (sp_streq(dname, "ffi_lib")) {
        if (an < 1) ffi_decl_error(c, s, "`ffi_lib` needs a library name");
        /* the link flag of a name, a file name or a path, or of the first
           of an Array's candidates found here (ffi_lib_flag, #11363) */
        /* Each name folds as an ffi_cflags string does (__dir__,
           File.expand_path, String#+), and one that does not fold is a
           loud error: a dropped name surfaces only as an undefined symbol
           at link. A constant (the ffi gem's FFI::Library::LIBC or
           CURRENT_PROCESS) names what every program links already, and
           adds nothing. */
        static const char *const lib_fold_msg =
          "`ffi_lib` expects a compile-time string (a literal, adjacent "
          "literals, String#+, __dir__, or File.expand_path of those), "
          "or an Array of them";
        const char *libname = NULL;
        char flag[1024];
        if (nt_kind(nt, args[0]) == NK_ArrayNode) {
          /* every candidate folds, the ones after the library found here
             too, so whether a name is refused does not depend on what this
             machine has installed; an Array of constants only adds nothing,
             as one constant does */
          int en = 0; const int *els = nt_arr(nt, args[0], "elements", &en);
          char *first = NULL;
          int nconst = 0;
          for (int e = 0; e < en; e++) {
            if (nt_kind_is_constant(nt_kind(nt, els[e]))) { nconst++; continue; }
            char *nm = ffi_fold_str(c, els[e]);
            if (!nm) ffi_decl_error(c, s, lib_fold_msg);
            if (!libname && ffi_lib_flag(nm, flag, sizeof flag, 1)) libname = flag;
            if (!first) first = nm;
            else free(nm);
          }
          if (!libname && first && ffi_lib_flag(first, flag, sizeof flag, 0)) libname = flag;
          int consts_only = !first && nconst > 0;
          free(first);
          if (consts_only) continue;
          if (!libname) ffi_decl_error(c, s, "`ffi_lib` with an Array needs String library names");
        }
        else if (nt_kind_is_constant(nt_kind(nt, args[0]))) continue;
        else {
          char *nm = ffi_fold_str(c, args[0]);
          if (!nm) ffi_decl_error(c, s, lib_fold_msg);
          if (ffi_lib_flag(nm, flag, sizeof flag, 0)) libname = flag;
          free(nm);
        }
        if (!libname) continue;  /* an empty name: nothing to link */
        /* find or create the per-module lib entry, then semicolon-merge */
        int mi = -1;
        for (int li = 0; li < c->n_ffi_libs; li++)
          if (sp_streq(c->ffi_libs[li].mod, mname)) { mi = li; break; }
        if (mi < 0) {
          c->ffi_libs = ffi_grow(c->ffi_libs, c->n_ffi_libs, &c->c_ffi_libs, 8, sizeof(FfiLib));
          c->ffi_libs[c->n_ffi_libs].mod   = sp_xstrdup(mname);
          c->ffi_libs[c->n_ffi_libs].names = sp_xstrdup(libname);
          c->n_ffi_libs++;
        }
        else ffi_semi_append(&c->ffi_libs[mi].names, libname);
        continue;
      }

      if (sp_streq(dname, "ffi_cflags")) {
        if (an < 1) ffi_decl_error(c, s, "`ffi_cflags` needs a flag string");
        char *cflag = ffi_fold_str(c, args[0]);
        /* A flag string that silently vanishes fails the LINK with an opaque
           error much later; a non-foldable argument is a loud analyze error
           instead (adjacent literals, String#+, __dir__ and
           File.expand_path all fold). */
        if (!cflag)
          ffi_decl_error(c, s, "`ffi_cflags` expects a compile-time string "
                               "(a literal, adjacent literals, String#+, __dir__, "
                               "or File.expand_path of those)");
        /* find or create the per-module cflag entry, then semicolon-merge */
        int mi = -1;
        for (int ci = 0; ci < c->n_ffi_cflags; ci++)
          if (sp_streq(c->ffi_cflags[ci].mod, mname)) { mi = ci; break; }
        if (mi < 0) {
          c->ffi_cflags = ffi_grow(c->ffi_cflags, c->n_ffi_cflags, &c->c_ffi_cflags, 8, sizeof(FfiCflag));
          c->ffi_cflags[c->n_ffi_cflags].mod = sp_xstrdup(mname);
          c->ffi_cflags[c->n_ffi_cflags].val = sp_xstrdup(cflag);
          c->n_ffi_cflags++;
        }
        else ffi_semi_append(&c->ffi_cflags[mi].val, cflag);
        free(cflag);
        continue;
      }

      if (sp_streq(dname, "ffi_source")) {
        if (an < 1) ffi_decl_error(c, s, "`ffi_source` needs a C source string");
        char *source = ffi_fold_str(c, args[0]);
        if (!source)
          ffi_decl_error(c, s, "`ffi_source` expects a compile-time string "
                               "(a literal, heredoc, adjacent literals, String#+, "
                               "__dir__, or File.expand_path of those)");
        c->ffi_sources = ffi_grow(c->ffi_sources, c->n_ffi_sources, &c->c_ffi_sources, 4, sizeof(FfiSource));
        c->ffi_sources[c->n_ffi_sources].mod = sp_xstrdup(mname);
        c->ffi_sources[c->n_ffi_sources].val = source;
        c->n_ffi_sources++;
        continue;
      }

      if (sp_streq(dname, "ffi_func") || sp_streq(dname, "attach_function")) {
        /* ffi-gem compat: `attach_function :name, [types], :ret` is
           `ffi_func`; the gem's 4-arg rename form
           `attach_function :ruby_name, :c_name, [types], :ret` supplies
           the C symbol separately. */
        if (an < 3) {
          char emsg[128];
          snprintf(emsg, sizeof emsg, "`%s` needs a name, an argument-type array, and a return type", dname);
          ffi_decl_error(c, s, emsg);
        }
        /* a trailing `blocking: true` (the ffi gem's own keyword): the call
           leaves the world while it runs, see FfiFunc.blocking */
        int blocking = 0, offload = 0;
        if (nt_argv_kwh(nt, args, an) >= 0) {
          int kn = 0; const int *kel = nt_arr(nt, args[an - 1], "elements", &kn);
          for (int ki = 0; ki < kn; ki++) {
            int kk = nt_ref(nt, kel[ki], "key"), kv = nt_ref(nt, kel[ki], "value");
            const char *ks = kk >= 0 ? ffi_arg_str(nt, kk) : NULL;
            if (ks && sp_streq(ks, "blocking") && kv >= 0 && nt_kind(nt, kv) == NK_TrueNode)
              blocking = 1;
            /* spinel's own `offload: true`: the call runs on another OS thread */
            if (ks && sp_streq(ks, "offload") && kv >= 0 && nt_kind(nt, kv) == NK_TrueNode)
              offload = 1;
          }
          an--;
        }
        int a_arr = args[1], a_ret = args[2], a_csym = -1;
        if (sp_streq(dname, "attach_function") && an >= 4) {
          a_csym = args[1]; a_arr = args[2]; a_ret = args[3];
        }
        const char *fname = ffi_arg_str(nt, args[0]);
        if (!fname) continue;  /* non-literal name: tolerate */
        /* arg type array: an array literal, or one of the constant-valued
           forms an adapter writes for a long list. Anything else used to be
           dropped in silence, and the failure surfaced at the first CALL of
           the undeclared function, naming a line nowhere near it (#3804). */
        int rep = 1;
        int arr_node = ffi_type_array_node(c, a_arr, &rep, 0);
        if (arr_node < 0) {
          char emsg[192];
          snprintf(emsg, sizeof emsg,
                   "`%s`'s argument-type list must be an array of type names "
                   "(an array literal, a constant holding one, or `[...] * n`)", dname);
          ffi_decl_error(c, s, emsg);
        }
        int base_n = 0;
        const int *elems = nt_arr(nt, arr_node, "elements", &base_n);
        int en = base_n * rep;
        char **arg_specs = sp_xmalloc(sizeof(char*) * (size_t)(en + 1));
        if (!arg_specs) { perror("malloc"); exit(1); }
        for (int ei = 0; ei < en; ei++) {
          const char *spec = ffi_arg_str(nt, elems[ei % (base_n ? base_n : 1)]);
          arg_specs[ei] = sp_xstrdup(spec ? spec : "");
        }
        const char *ret_spec = ffi_arg_str(nt, a_ret);
        if (!ret_spec) {
          for (int ei = 0; ei < en; ei++) free(arg_specs[ei]);
          free(arg_specs);
          continue;
        }
        const char *csym = a_csym >= 0 ? ffi_arg_str(nt, a_csym) : NULL;
        /* grow array */
        c->ffi_funcs = ffi_grow(c->ffi_funcs, c->n_ffi_funcs, &c->c_ffi_funcs, 16, sizeof(FfiFunc));
        int fi = c->n_ffi_funcs++;
        c->ffi_funcs[fi].mod  = sp_xstrdup(mname);
        c->ffi_funcs[fi].name = sp_xstrdup(fname);
        c->ffi_funcs[fi].csym = csym ? sp_xstrdup(csym) : NULL;
        c->ffi_funcs[fi].ret   = sp_xstrdup(ffi_spec_canon(ret_spec));
        for (int ei = 0; ei < en; ei++) {
          const char *cs = ffi_spec_canon(arg_specs[ei]);
          if (cs != arg_specs[ei]) { free(arg_specs[ei]); arg_specs[ei] = sp_xstrdup(cs); }
        }
        c->ffi_funcs[fi].args  = arg_specs;
        c->ffi_funcs[fi].nargs = en;
        c->ffi_funcs[fi].blocking = blocking || offload;
        c->ffi_funcs[fi].offload = offload ? s + 1 : 0;   /* (its declaration, for the refusal below) */
        c->ffi_funcs[fi].via_fp = 0;
        c->ffi_funcs[fi].arg_struct = NULL;
        c->ffi_funcs[fi].ret_struct = 0;
        c->ffi_funcs[fi].mod_cid = elab_header_class(c, id, NULL, NULL);
        continue;
      }

      if (sp_streq(dname, "ffi_const")) {
        if (an < 2) ffi_decl_error(c, s, "`ffi_const` needs a name and an integer value");
        const char *kname = ffi_arg_str(nt, args[0]);
        if (!kname) continue;  /* non-literal name: tolerate */
        int val = ffi_arg_int(nt, args[1]);
        c->ffi_consts = ffi_grow(c->ffi_consts, c->n_ffi_consts, &c->c_ffi_consts, 16, sizeof(FfiConst));
        int ci2 = c->n_ffi_consts++;
        c->ffi_consts[ci2].mod  = sp_xstrdup(mname);
        c->ffi_consts[ci2].name = sp_xstrdup(kname);
        c->ffi_consts[ci2].val  = val;
        continue;
      }

      if (sp_streq(dname, "ffi_buffer")) {
        if (an < 2) ffi_decl_error(c, s, "`ffi_buffer` needs a name and a byte size");
        const char *bname = ffi_arg_str(nt, args[0]);
        if (!bname) continue;  /* non-literal name: tolerate */
        int bsize = ffi_arg_int(nt, args[1]);
        if (bsize <= 0) continue;  /* non-literal or non-positive size: tolerate */
        c->ffi_bufs = ffi_grow(c->ffi_bufs, c->n_ffi_bufs, &c->c_ffi_bufs, 8, sizeof(FfiBuf));
        int bi = c->n_ffi_bufs++;
        c->ffi_bufs[bi].mod  = sp_xstrdup(mname);
        c->ffi_bufs[bi].name = sp_xstrdup(bname);
        c->ffi_bufs[bi].size = bsize;
        continue;
      }

      if (!strncmp(dname, "ffi_read_", 9)) {
        if (an < 2) ffi_decl_error(c, s, "`ffi_read_*` needs a name and a byte offset");
        const char *rname = ffi_arg_str(nt, args[0]);
        if (!rname) continue;  /* non-literal name: tolerate */
        int roff = ffi_arg_int(nt, args[1]);
        if (roff < 0) roff = 0;  /* non-literal or negative offset: clamp (pre-existing) */
        const char *kind = dname + 9;  /* a scalar width, or "ptr" */
        /* Reject a typoed or unsupported suffix rather than registering it and
           reading some default width at codegen, which is what the write side
           has always done (#3928). */
        if (!sp_streq(kind, "ptr") && !ffi_scalar_ctype(kind)) continue;
        c->ffi_readers = ffi_grow(c->ffi_readers, c->n_ffi_readers, &c->c_ffi_readers, 8, sizeof(FfiReader));
        int ri = c->n_ffi_readers++;
        c->ffi_readers[ri].mod    = sp_xstrdup(mname);
        c->ffi_readers[ri].name   = sp_xstrdup(rname);
        c->ffi_readers[ri].offset = roff;
        c->ffi_readers[ri].kind   = sp_xstrdup(kind);
        continue;
      }

      /* ffi_callback :name, [arg_specs], ret_spec -- declares a C
         function-pointer type usable as an ffi_func arg spec. */
      if (sp_streq(dname, "ffi_callback") || sp_streq(dname, "callback")) {
        if (an < 3) continue;
        const char *cbname = ffi_arg_str(nt, args[0]);
        NodeKind arr_k = nt_kind(nt, args[1]);
        const char *ret_spec = ffi_arg_str(nt, args[2]);
        if (!cbname || !ret_spec || arr_k != NK_ArrayNode) continue;
        int en = 0; const int *elems = nt_arr(nt, args[1], "elements", &en);
        char **arg_specs = sp_xmalloc(sizeof(char *) * (size_t)(en + 1));
        if (!arg_specs) { perror("malloc"); exit(1); }
        for (int ei = 0; ei < en; ei++) {
          const char *spec = ffi_arg_str(nt, elems[ei]);
          arg_specs[ei] = sp_xstrdup(spec ? spec : "");
        }
        arg_specs[en] = NULL;  /* the allocated sentinel slot */
        c->ffi_callbacks = ffi_grow(c->ffi_callbacks, c->n_ffi_callbacks, &c->c_ffi_callbacks, 8, sizeof(FfiCallback));
        int ci = c->n_ffi_callbacks++;
        c->ffi_callbacks[ci].mod       = sp_xstrdup(mname);
        c->ffi_callbacks[ci].name      = sp_xstrdup(cbname);
        c->ffi_callbacks[ci].arg_specs = arg_specs;
        c->ffi_callbacks[ci].nargs     = en;
        c->ffi_callbacks[ci].ret_spec  = sp_xstrdup(ret_spec);
        c->ffi_callbacks[ci].in_package = ffi_decl_in_package(c, s);
        continue;
      }

      /* ffi_struct :Name, [[:field, :spec], ...] -- a named C struct with
         generated field accessors: Name_new / Name_get_<f> / Name_set_<f>. */
      if (sp_streq(dname, "ffi_struct")) {
        if (an < 2) continue;
        const char *sname = ffi_arg_str(nt, args[0]);
        NodeKind arr_k = nt_kind(nt, args[1]);
        if (!sname || arr_k != NK_ArrayNode) continue;
        int en = 0; const int *elems = nt_arr(nt, args[1], "elements", &en);
        FfiField *fields = sp_xmalloc(sizeof(FfiField) * (size_t)(en > 0 ? en : 1));
        if (!fields) { perror("malloc"); exit(1); }
        int nf = 0;
        for (int ei = 0; ei < en; ei++) {
          NodeKind pk = nt_kind(nt, elems[ei]);
          if (pk != NK_ArrayNode) continue;
          int pn = 0; const int *pair = nt_arr(nt, elems[ei], "elements", &pn);
          if (pn < 2) continue;
          const char *fn = ffi_arg_str(nt, pair[0]);
          const char *fs = ffi_arg_str(nt, pair[1]);
          if (!fn || !fs) continue;
          /* a member's spec is an FFI type (ffi_spec.c); any other word had
             no C type and the member was emitted as `void` (#9092: :string?,
             the native DSL's spelling, which no ffi_struct member has) */
          TyKind fty = ffi_spec_to_ty(fs);
          if (fty == TY_UNKNOWN || fty == TY_NIL) {
            char msg[256];
            snprintf(msg, sizeof msg, "ffi_struct %s member :%s has type :%s, which is no FFI type "
                     "(use :str for a C string, :ptr for a pointer)", sname, fn, fs);
            ffi_decl_error(c, pair[1], msg);
          }
          fields[nf].name = sp_xstrdup(fn);
          fields[nf].spec = sp_xstrdup(fs);
          nf++;
        }
        if (nf == 0) { free(fields); continue; }
        c->ffi_structs = ffi_grow(c->ffi_structs, c->n_ffi_structs, &c->c_ffi_structs, 8, sizeof(FfiStruct));
        int sidx = c->n_ffi_structs++;
        c->ffi_structs[sidx].mod     = sp_xstrdup(mname);
        c->ffi_structs[sidx].name    = sp_xstrdup(sname);
        c->ffi_structs[sidx].fields  = fields;
        c->ffi_structs[sidx].nfields = nf;
        continue;
      }

      /* ffi_write_u32/i32/ptr :name, <offset> -- symmetric to ffi_read_*:
         Module.name(buf, val) stores val at `offset` bytes into buf. */
      if (!strncmp(dname, "ffi_write_", 10)) {
        if (an < 2) continue;
        const char *wname = ffi_arg_str(nt, args[0]);
        if (!wname) continue;
        int woff = ffi_arg_int(nt, args[1]);
        if (woff < 0) woff = 0;
        const char *kind = dname + 10;  /* a scalar width, or "ptr" */
        /* reject a typoed/unsupported suffix rather than silently registering
           it and falling back to some default store at codegen. */
        if (!sp_streq(kind, "ptr") && !ffi_scalar_ctype(kind)) continue;
        c->ffi_writers = ffi_grow(c->ffi_writers, c->n_ffi_writers, &c->c_ffi_writers, 8, sizeof(FfiReader));
        int wi = c->n_ffi_writers++;
        c->ffi_writers[wi].mod    = sp_xstrdup(mname);
        c->ffi_writers[wi].name   = sp_xstrdup(wname);
        c->ffi_writers[wi].offset = woff;
        c->ffi_writers[wi].kind   = sp_xstrdup(kind);
        continue;
      }
    }
  }
  ffi_resolve_struct_specs(c);
  bare_native_func_calls(c);
}

/* Determine whether any ffi_callback is active in the program: every callback
   declared outside bundled packages/ files is active, and a callback declared
   inside a bundled package (such as OpenSSL::AlpnCallback) is active once a
   reachable call invokes an ffi_func taking a callback parameter. When active,
   reject `offload: true` declarations because an offloaded call runs on
   another OS thread where a callback from C cannot run Ruby. */
void ffi_check_active_callbacks(Compiler *c) {
  c->has_active_ffi_callback = 0;
  if (c->n_ffi_callbacks > 0) {
    for (int ci = 0; ci < c->n_ffi_callbacks; ci++) {
      if (!c->ffi_callbacks[ci].in_package) {
        c->has_active_ffi_callback = 1;
        break;
      }
    }
    if (!c->has_active_ffi_callback) {
      const NodeTable *nt = c->nt;
      NT_FOREACH_KIND(nt, NK_CallNode, id) {
        Scope *encl = comp_scope_of(c, id);
        if (encl && !encl->reachable) continue;
        int recv = nt_ref(nt, id, "receiver");
        if (recv < 0) continue;
        if (!nt_is_const_ref_kind(nt_kind(nt, recv))) continue;
        const char *rcmod = key_name(c, recv);
        const char *name = nt_str(nt, id, "name");
        if (!rcmod || !name) continue;
        int fi = ffi_find_func(c, rcmod, name);
        if (fi < 0) continue;
        for (int ai = 0; ai < c->ffi_funcs[fi].nargs; ai++) {
          if (ffi_find_callback(c, rcmod, c->ffi_funcs[fi].args[ai]) >= 0) {
            c->has_active_ffi_callback = 1;
            break;
          }
        }
        if (c->has_active_ffi_callback) break;
      }
    }
  }
  for (int fi = 0; c->has_active_ffi_callback && fi < c->n_ffi_funcs; fi++)
    if (c->ffi_funcs[fi].offload)
      ffi_decl_error(c, c->ffi_funcs[fi].offload - 1, "`offload: true` in a program with an ffi_callback is not supported: "
                     "the C function runs on another OS thread, where a callback cannot run Ruby");
}

/* Resolve Module.<method> against ffi_struct declarations. See compiler.h. */
int ffi_struct_method(Compiler *c, const char *mod, const char *method, int *si, int *fi) {
  for (int i = 0; i < c->n_ffi_structs; i++) {
    if (!sp_streq(c->ffi_structs[i].mod, mod)) continue;
    const char *nm = c->ffi_structs[i].name;
    size_t nl = strlen(nm);
    if (strncmp(method, nm, nl) != 0 || method[nl] != '_') continue;
    const char *rest = method + nl + 1;
    if (sp_streq(rest, "new")) { *si = i; *fi = -1; return FFI_SM_NEW; }
    int isget = !strncmp(rest, "get_", 4);
    int isset = !strncmp(rest, "set_", 4);
    if (isget || isset) {
      const char *field = rest + 4;
      for (int f = 0; f < c->ffi_structs[i].nfields; f++)
        if (sp_streq(c->ffi_structs[i].fields[f].name, field)) {
          *si = i; *fi = f; return isget ? FFI_SM_GET : FFI_SM_SET;
        }
    }
  }
  return FFI_SM_NONE;
}

/* Look up an ffi_callback by (module, name). Returns index or -1. */
int ffi_find_callback(Compiler *c, const char *mod, const char *name) {
  for (int i = 0; i < c->n_ffi_callbacks; i++)
    if (sp_streq(c->ffi_callbacks[i].mod, mod) && sp_streq(c->ffi_callbacks[i].name, name))
      return i;
  return -1;
}

/* The IO::Buffer native class, whose instances an ffi_func pointer argument
   takes by base address. Returns its class id, or -1 when the program never
   loads it. */
int ffi_iobuffer_class(Compiler *c) {
  for (int i = 0; i < c->nclasses; i++)
    if (c->classes[i].is_native_class && c->classes[i].c_struct &&
        sp_streq(c->classes[i].c_struct, "sp_IOBuffer"))
      return i;
  return -1;
}

/* Look up an FFI writer by (module, name). Returns index or -1. */
int ffi_find_writer(Compiler *c, const char *mod, const char *name) {
  for (int i = 0; i < c->n_ffi_writers; i++)
    if (sp_streq(c->ffi_writers[i].mod, mod) && sp_streq(c->ffi_writers[i].name, name))
      return i;
  return -1;
}

/* Look up an FFI func by (module, name). Returns index or -1. */
int ffi_find_func(Compiler *c, const char *mod, const char *name) {
  for (int i = 0; i < c->n_ffi_funcs; i++)
    if (sp_streq(c->ffi_funcs[i].mod, mod) && sp_streq(c->ffi_funcs[i].name, name))
      return i;
  return -1;
}

/* Look up an FFI func by (module, name) whose name every module also
   answers with a builtin method (Object#dup, Module#name). Returns index
   or -1. */
int ffi_find_func_over_builtin(Compiler *c, const char *mod, const char *name) {
  if (!mod || !name || c->n_ffi_funcs == 0) return -1;
  if (!builtin_every_object_answers(name, 1) && !core_class_value_answers("Module#", name)) return -1;
  return ffi_find_func(c, mod, name);
}

/* Look up an FFI buffer by (module, name). Returns index or -1. */
int ffi_find_buf(Compiler *c, const char *mod, const char *name) {
  for (int i = 0; i < c->n_ffi_bufs; i++)
    if (sp_streq(c->ffi_bufs[i].mod, mod) && sp_streq(c->ffi_bufs[i].name, name))
      return i;
  return -1;
}

/* Look up an FFI reader by (module, name). Returns index or -1. */
int ffi_find_reader(Compiler *c, const char *mod, const char *name) {
  for (int i = 0; i < c->n_ffi_readers; i++)
    if (sp_streq(c->ffi_readers[i].mod, mod) && sp_streq(c->ffi_readers[i].name, name))
      return i;
  return -1;
}

/* The nodes that store into a hash at a key: the three index op-writes and
   the calls named `[]=` or `store`, from their chains (each in node order)
   merged into the order a walk of the whole table meets them. The walks
   below asked every node of the table, for each slot an empty hash gives a
   type, each round. idx_store_begin fills the five cursors;
   idx_store_next answers the next node, -1 past the last. */
static void idx_store_begin(Compiler *c, int cur[5]) {
  cur[0] = comp_kind_first(c, NK_IndexOrWriteNode);
  cur[1] = comp_kind_first(c, NK_IndexAndWriteNode);
  cur[2] = comp_kind_first(c, NK_IndexOperatorWriteNode);
  cur[3] = an_calls_named_first(c, "[]=");
  cur[4] = an_calls_named_first(c, "store");
}
static int idx_store_next(Compiler *c, int cur[5]) {
  int q = -1;
  for (int i = 0; i < 5; i++)
    if (cur[i] >= 0 && (q < 0 || cur[i] < cur[q])) q = i;
  if (q < 0) return -1;
  int w = cur[q];
  cur[q] = q < 3 ? comp_kind_next(c, w) : an_calls_named_next(w);
  return w;
}

/* `$g = {}` / `$g = Hash.new` followed by `$g[k] = v` elsewhere: an empty hash
   producer has no key/value type of its own, so the global's inferred type
   stays UNKNOWN and it gets no file-scope slot at all -- every reference then
   fails to compile (`gv_g` undeclared). Derive the variant from the global's
   index-writes, defaulting to the widest hash when they are inconclusive so the
   global is always declarable (#3205). Returns UNKNOWN if the global has no
   `[]=` usage (leave the type alone). */
/* The hash variant a global's or a constant's own `[]=` writes (and read-
   modify-write forms) imply for an empty-producer RHS, `rk` being the
   receiver node kind that names the slot and `sname` its name as the read
   node spells it (without the `$` for a global). */
static TyKind slot_hash_variant_from_writes(Compiler *c, NodeKind rk, const char *sname, int dflt) {
  const NodeTable *nt = c->nt;
  TyKind kt = TY_UNKNOWN, vt = TY_UNKNOWN;
  int saw = 0;
  int cur[5]; idx_store_begin(c, cur);
  for (int w; (w = idx_store_next(c, cur)) >= 0; ) {
    NodeKind wk = nt_kind(nt, w);
    /* `$g[k] += v`, `||=` and `&&=` key the same slot `[]=` does and count for
       the KEY, as the local scan counts them (#3397). Their value lives in a
       `value` ref rather than a second argument and is a read-modify-write of
       what the hash already holds, so it is not taken for the value type. */
    int is_owr = (wk == NK_IndexOperatorWriteNode || wk == NK_IndexOrWriteNode ||
                  wk == NK_IndexAndWriteNode);
    if (wk != NK_CallNode && !is_owr) continue;
    if (!is_owr) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || (!sp_streq(wn, "[]=") && !sp_streq(wn, "store"))) continue;
    }
    int wr = nt_ref(nt, w, "receiver");
    if (wr < 0 || nt_kind(nt, wr) != rk) continue;
    /* a constant's slot goes by its key (`B__Map` where another constant or
       class shares the leaf `Map`), which its reads carry beside their name */
    const char *rn = rk == NK_ConstantReadNode ? const_key_at(c, wr) : nt_str(nt, wr, "name");
    if (!rn || !sp_streq(rk == NK_GlobalVariableReadNode ? rn + 1 : rn, sname)) continue;
    int wan; const int *wav = nt_call_args(nt, w, &wan);
    if (wan < (is_owr ? 1 : 2)) continue;
    /* an Integer or Float key or value that can be nil widens the slot to
       the boxed kind: a typed key or value slot has no nil (nil out of band) */
    { TyKind wkt = infer_type(c, wav[0]);
      if ((ty_is_int_or_float(wkt)) && nullable_int_value(c, wav[0])) wkt = TY_POLY;
      kt = ty_unify(kt, wkt); }
    if (!is_owr) {
      TyKind wvt = infer_type(c, wav[1]);
      if ((ty_is_int_or_float(wvt)) && nullable_int_value(c, wav[1])) wvt = TY_POLY;
      vt = ty_unify(vt, wvt);
    }
    saw = 1;
  }
  /* The default is a value the hash answers, so it is part of the value type:
     `Hash.new(0)` filled only by `+=` has no `[]=` to learn Integer from, and a
     default of another kind than the writes widens the value to poly, where
     the boxed default is carried, rather than being cast into an Integer slot. */
  if (dflt >= 0) { vt = ty_unify(vt, hash_default_value_ty(c, dflt)); saw = 1; }
  if (!saw) return TY_UNKNOWN;
  TyKind want = (kt == TY_SYMBOL) ? TY_SYM_POLY_HASH
              : (kt == TY_UNKNOWN) ? TY_POLY_POLY_HASH : ty_hash_of(kt, vt);
  if (!ty_is_hash(want)) want = (kt == TY_STRING) ? TY_STR_POLY_HASH : TY_POLY_POLY_HASH;
  return want;
}

/* `$g = x || {}` (or `Hash.new`): the fallback hash takes the variant the
   slot's own `[]=` writes imply, as a bare `{}` does, and answers it. Else
   TY_UNKNOWN. */
static TyKind cvar_hash_variant_from_writes(Compiler *c, const char *cvname, int dflt);
static TyKind fallback_hash_variant(Compiler *c, int vnode, NodeKind rk, const char *sname, int *changed) {
  int fb = an_or_empty_hash_fallback(c, vnode);
  if (fb < 0 || !c->hash_want || fb >= c->node_cap) return TY_UNKNOWN;
  TyKind hv = rk == NK_ClassVariableReadNode ? cvar_hash_variant_from_writes(c, sname, -1)
                                             : slot_hash_variant_from_writes(c, rk, sname, -1);
  if (!ty_is_hash(hv)) return TY_UNKNOWN;
  if (c->hash_want[fb] != hv) { comp_set_hash_want(c, fb, hv); *changed = 1; }
  return hv;
}

/* 1 iff `node` is an empty-hash producer: a bare `{}` or `Hash.new` (with no
   size/default args, or a single default/capacity arg), or a local whose every
   same-scope write is one, which yields no key/value type of its own. */
static int node_is_direct_empty_hash(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind nk = nt_kind(nt, node);
  if (nt_is_hash_kind(nk)) {
    int en = 0; nt_arr(nt, node, "elements", &en);
    return en == 0;
  }
  /* A default or capacity supplies no key type. The slot's writes
     still determine it. A block needs the default Proc's own layout. */
  return nk == NK_CallNode && nt_ref(nt, node, "block") < 0 && an_empty_container_kind(c, node) == 2;
}

/* (ud: an EmptyHashWalk; with nil_ok a nil may be written too, and saw_hash tells an empty Hash was) */
typedef struct { Compiler *c; int nil_ok, saw_hash; } EmptyHashWalk;
static VoAction empty_hash_producer_node(VoWalk *w, int node, int depth, void *ud) {
  EmptyHashWalk *en = ud;
  Compiler *c = en->c;
  const NodeTable *nt = c->nt;
  if (en->nil_ok && nt_kind(nt, node) == NK_NilNode) return VO_STOP_1;
  if (nt_kind(nt, node) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    Scope *sc = vn ? comp_scope_of(c, node) : NULL;
    LocalVar *lv = sc ? scope_local(sc, vn) : NULL;
    if (!sc || !lv || lv->is_param || lv->is_block_param || lv->is_cell) return VO_STOP_0;
    int sid = (int)(sc - c->scopes);
    if (lv->owner != sid || sc->has_env_child) return VO_STOP_0;
    VoFrame fr;
    VoProbe pr = vo_pred_enter(vo_walk_memo(w), vo_key_local(sid, vn), depth, &fr);
    if (pr != VOR_EXPLORE) return pr ? VO_STOP_1 : VO_STOP_0;
    int saw = 0, ok = 1;
    for (int wi = comp_lvw_first_sc(c, sid, vn); wi >= 0; wi = comp_lvw_next_sc(c, wi)) {
      const char *wn = nt_str(nt, wi, "name");
      if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, wi) != sc) continue;
      if (nt_kind(nt, wi) != NK_LocalVariableWriteNode) { ok = 0; break; }
      int val = nt_ref(nt, wi, "value");
      if (val < 0 || !vo_walk_node(w, val, depth + 1)) { ok = 0; break; }
      saw = 1;
    }
    return vo_pred_leave(vo_walk_memo(w), &fr, ok && saw) ? VO_STOP_1 : VO_STOP_0;
  }
  if (!node_is_direct_empty_hash(c, node)) return VO_STOP_0;
  en->saw_hash = 1;
  return VO_STOP_1;
}

static int empty_hash_walk(Compiler *c, int node, EmptyHashWalk *en);
static int node_is_empty_hash_producer(Compiler *c, int node) {
  EmptyHashWalk en = { c, 0, 0 };
  return empty_hash_walk(c, node, &en);
}
/* ...or, nil_ok, a local every write of which is such a value or nil, one of them an empty Hash (`h = Hash.new(0)`
   with `h = nil if c` later) */
static int node_is_empty_hash_or_nil_local(Compiler *c, int node) {
  EmptyHashWalk en = { c, 1, 0 };
  return node >= 0 && node < c->nt->count && nt_kind(c->nt, node) == NK_LocalVariableReadNode &&
         empty_hash_walk(c, node, &en) && en.saw_hash;
}
static int empty_hash_walk(Compiler *c, int node, EmptyHashWalk *en) {
  if (node < 0 || node >= c->nt->count) return 0;
  if (nt_kind(c->nt, node) != NK_LocalVariableReadNode)
    return node_is_direct_empty_hash(c, node);
  VoConfig cfg = {
    .flags = 0,
    .max_depth = 16,
    .is_pred = 1,
    .absorb = 0,
    .capped_val = 0,
    .cycle_val = 0,
    .on_node = empty_hash_producer_node,
    .on_vp_special = NULL
  };
  return vo_walk_run(c, &cfg, node, en);
}

/* The type a write of `vt` from `vnode` brings to a slot now typed `slot`. An
   empty `[]` / `{}` has no type of its own yet, and unified it took the
   slot's: `@x = 1; @x = {}` stored the hash pointer in an Integer slot.
   Against a slot of another kind it is a container all the same, so the slot
   boxes, as an if/else with an empty-literal arm does. */
static TyKind empty_container_write(Compiler *c, int vnode, TyKind vt, TyKind slot) {
  if (vt == TY_UNKNOWN && an_empty_container_disagrees(an_empty_container_kind(c, vnode), slot))
    return TY_POLY;
  return vt;
}

/* The type a slot holding `cur` takes when it is also written nil. A slot
   whose C form has a nil of its own (NULL, or an Integer/Float slot's nil
   beside the value) keeps its type; a bool, a Symbol, a Class, a Rational
   and a Complex have no spare value, so the nil boxes the slot -- the join
   ty_unify gives a local written both. The ivar, cvar and gvar write passes
   skipped every nil write, so such a slot kept the bare type and its nil
   read back as false (or the zero Symbol): `@v.nil?` folded to false and
   `p @v` printed false. */
/* 1 iff a write of `vt` leaves a slot typed `cur` as it is: a slot an element
   write widened to the general Array takes any array written into it as one
   (the write converts it), where the join of two array kinds is the scalar
   poly box. */
static int keep_general_array(TyKind cur, TyKind vt) {
  return cur == TY_POLY_ARRAY && ty_is_array(vt);
}

static TyKind nil_write_type(TyKind cur) {
  return an_ty_holds_nil(cur) ? cur : TY_POLY;
}
/* ...for a global's write of nil: a slot no other write has typed yet holds
   nil (TY_NIL), as a local's does (local_write_ty), so a read of it is nil to
   whatever it flows into. Left untyped, the read was no evidence: a local
   that took it and a `false` was typed Boolean, and read the nil as false.
   A nil-only global boxes after the fixpoint (an_phase_reconcile_check).
   Not while another write of it brings no type (`untyped`,
   gvar_has_untyped_write): the global is not written only nil, and TY_NIL
   settled what read it at nil (`$a = nil; pr = proc { $a }; $a = {}`). */
static TyKind gvar_nil_write_type(TyKind cur, int untyped) {
  return cur == TY_UNKNOWN && !untyped ? TY_NIL : nil_write_type(cur);
}
/* ...and the join of a global's slot with a write's type vt: on a slot only
   nil has reached so far, vt as a nil write after it would leave it
   (nil_write_type), so the order of the writes does not change the slot:
   `$p = nil; $p = proc { }` is the nullable Proc `$p = proc { }; $p = nil`
   makes, where the general join would box it */
static TyKind gvar_join(TyKind cur, TyKind vt) {
  if (cur == TY_NIL && vt != TY_UNKNOWN && vt != TY_NIL) return nil_write_type(vt);
  return ty_unify(cur, vt);
}

/* The first point at which something could read global gname, in the order
   the load phase runs (the load record): a read or update of it (also
   through an alias), or a call that may reach a method of the program,
   whose body may read it: one of a name the program defines a method by
   anywhere, as the load record reads them (elab_names_method: a def's, an
   alias's, an attr form's, a define_method's or an alias_method's, any name
   when one is computed). A definition form (a mixin, attr_*, a visibility
   word, define_method, alias_method, ...) reaches one when the load record
   finds one it runs there (elab_form_runs: its own name's, or a hook it
   fires, Module#included and its kin). A method body runs only when
   it is called; a block or a lambda no earlier than the statement that
   makes it. Region -1 when nothing could; a point in a file no load places
   as soon as something there could, since no write is known to run
   first. */
static LoadPoint gvar_first_read(Compiler *c, const char *gname) {
  static const NodeKind rk[] = { NK_GlobalVariableReadNode, NK_GlobalVariableOperatorWriteNode,
                                 NK_GlobalVariableOrWriteNode, NK_GlobalVariableAndWriteNode };
  const NodeTable *nt = c->nt;
  LoadPoint best = { -1, -1, -1 };
  for (int q = 0; q < 4; q++)
    NT_FOREACH_KIND(nt, rk[q], n) {
      const char *nm = nt_str(nt, n, "name");
      if (!nm || !*nm || !sp_streq(comp_resolve_gvar(c, nm + 1), gname) || elab_in_method_body(c, n)) continue;
      LoadPoint p = elab_point_from(c, n);
      if (p.region > 0) return p;
      if (p.region == 0 && (best.region < 0 || p.seq < best.seq)) best = p;
    }
  int init_named = -1;   /* elab_names_method of `initialize`, asked once */
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm || elab_in_method_body(c, n)) continue;
    LoadPoint p = elab_point_from(c, n);
    if (p.region < 0 || (p.region == 0 && best.region == 0 && p.seq >= best.seq)) continue;
    if (is_new_name(nm)) {   /* `new` runs `initialize` */
      if (init_named < 0) init_named = elab_names_method(c, "initialize");
      if (!init_named) continue;
    } else if (is_method_naming_call(nm) || visibility_of_name(nm) || is_mixin_call(nm) ? elab_form_runs(c, n) == ELAB_NO
                                                                                       : !elab_names_method(c, nm))
      continue;
    if (p.region > 0) { best = p; break; }
    best = p;
  }
  return best;
}

/* Is global `gname` written a non-nil value before anything could read it,
   on every path of the load phase (the load record, asked at
   gvar_first_read)? Until its first write a global is nil, so a slot with
   no nil of its own has to box unless this holds. A write through an alias
   of it counts. Asked once per global: the answer is kept on its slot. */
int gvar_seeded_before_read(Compiler *c, const char *gname) {
  LocalVar *g = comp_gvar(c, gname);
  if (g && g->gvar_seeded) return g->gvar_seeded == 2;
  /* (a name the record has no write of, its own or an alias's, is seeded by none wherever the first read
     is: the slot of a constant, which gvar_is_oint asks as a global's and no global's memo keeps, walked
     every call of the program for that point, once per constant written) */
  int any = elab_written_ever(c, ELAB_GVAR, gname);
  for (int i = 0; !any && i < c->ngvar_aliases; i++)
    any = sp_streq(c->gvar_alias_to[i], gname) && elab_written_ever(c, ELAB_GVAR, c->gvar_alias_from[i]);
  int yes = 0;
  if (any) {
    LoadPoint p = gvar_first_read(c, gname);
    yes = elab_written_before(c, ELAB_GVAR, gname, p) == ELAB_YES;
    for (int i = 0; !yes && i < c->ngvar_aliases; i++)
      yes = sp_streq(c->gvar_alias_to[i], gname) && elab_written_before(c, ELAB_GVAR, c->gvar_alias_from[i], p) == ELAB_YES;
  }
  if (g) g->gvar_seeded = yes ? 2 : 1;
  return yes;
}

/* A global with no nil of its own that something could read before its first
   assignment boxes, as one written nil does: the read is nil. The interpreter's
   own flags keep their preset value. */
static int gvar_implicit_nil_writes(Compiler *c) {
  int changed = 0;
  for (int g = 0; g < c->ngvars; g++) {
    LocalVar *lv = &c->gvars[g];
    if (!lv->name || nil_write_type(lv->type) == lv->type) continue;
    if (comp_gvar_is_interp_flag(lv->name)) continue;
    char g0 = lv->name[0];
    if (!((g0 >= 'a' && g0 <= 'z') || (g0 >= 'A' && g0 <= 'Z') || g0 == '_')) continue;
    if (gvar_seeded_before_read(c, lv->name)) continue;
    lv_set_type(lv, nil_write_type(lv->type));
    changed = 1;
  }
  return changed;
}

/* A Hash literal written to a global or a constant that a store widened to
   the general Hash (infer_write_types: `TABLE["k"] = v` into a Symbol-keyed
   one, `TABLE.merge!(other)` of a Hash keyed by anything) is built as that
   Hash: joined with the slot, its own variant made the slot the scalar box,
   whose Symbol-keyed Hash took no key of another class. */
static TyKind lit_takes_general_hash(Compiler *c, const LocalVar *lv, int vnode, TyKind vt, int *changed) {
  if (!lv || lv->type != TY_POLY_POLY_HASH || !ty_is_hash(vt) || vt == TY_POLY_POLY_HASH) return vt;
  if (!c->hash_want || vnode < 0 || vnode >= c->node_cap || nt_kind(c->nt, vnode) != NK_HashNode) return vt;
  if (c->hash_want[vnode] != TY_POLY_POLY_HASH) { comp_set_hash_want(c, vnode, TY_POLY_POLY_HASH); *changed = 1; }
  return TY_POLY_POLY_HASH;
}

/* The type a write of `vnode` brings to the global `rn` (slot `lv`), for a
   plain `$g = v` and for `$g ||= v` / `$g &&= v` alike. An empty `{}` /
   `Hash.new` RHS leaves the value UNKNOWN (no element type): adopt the
   variant implied by the global's `[]=` writes so it gets a slot. An empty
   `[]` RHS is as untyped; a global still needs a concrete slot to be
   declared and iterated, so give it a poly array (it can hold anything
   pushed later) (#3263). */
static TyKind gvar_write_value_type(Compiler *c, const char *rn, LocalVar *lv, int vnode, int *changed) {
  const NodeTable *nt = c->nt;
  TyKind vt = infer_type(c, vnode);
  if (!ty_is_hash(vt) && rn && node_is_empty_hash_producer(c, vnode)) {
    /* A local holding an untyped Hash.new(...) allocates a PolyPolyHash; keep
       the global as TY_POLY_POLY_HASH so assignment aliases without copying or
       dropping its default. */
    if (nt_kind(nt, vnode) == NK_LocalVariableReadNode) vt = TY_POLY_POLY_HASH;
    else {
      TyKind hv = slot_hash_variant_from_writes(c, NK_GlobalVariableReadNode, rn, hash_new_default_arg(c, vnode));
      if (ty_is_hash(hv)) vt = hv;
    }
  }
  /* (...and one that may also hold nil, `h = nil if c` written later: the global is boxed, the Hash it is given
     keeping its default, where the read's own type was the nil's) */
  else if (!ty_is_hash(vt) && rn && node_is_empty_hash_or_nil_local(c, vnode)) vt = TY_POLY;
  if (rn) {
    TyKind hv = fallback_hash_variant(c, vnode, NK_GlobalVariableReadNode, rn, changed);
    if (ty_is_hash(hv)) vt = hv;
  }
  if (vt == TY_UNKNOWN && rn && nt_kind(nt, vnode) == NK_ArrayNode) {
    int en = 0; nt_arr(nt, vnode, "elements", &en);
    if (en == 0) vt = TY_POLY_ARRAY;
  }
  if (lv) vt = empty_container_write(c, vnode, vt, lv->type);
  return lit_takes_general_hash(c, lv, vnode, vt, changed);
}

/* Does a write of the global `lv` other than a nil one (`$g = v`, `$g ||= v`,
   `$g &&= v`) bring no type yet: gvar_write_value_type answers TY_UNKNOWN,
   for an empty `{}` no `[]=` of the global types, or a value not inferred
   yet? The slots with such a write are collected once a round, on the first
   ask, into *set (*nset of them; *nset < 0 until then; the caller frees it). */
static int gvar_has_untyped_write(Compiler *c, LocalVar *lv, LocalVar ***set, int *nset, int *changed) {
  const NodeTable *nt = c->nt;
  if (*nset < 0) {
    int cap = 0;
    *nset = 0;
    for (int id = 0; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      if (k != NK_GlobalVariableWriteNode && k != NK_GlobalVariableOrWriteNode && k != NK_GlobalVariableAndWriteNode)
        continue;
      const char *nm = nt_str(nt, id, "name");
      const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
      LocalVar *g = rn ? comp_gvar(c, rn) : NULL;
      if (!g || gvar_write_value_type(c, rn, g, nt_ref(nt, id, "value"), changed) != TY_UNKNOWN) continue;
      int seen = 0;
      for (int i = 0; i < *nset && !seen; i++) seen = (*set)[i] == g;
      if (seen) continue;
      if (*nset == cap) {
        cap = cap ? cap * 2 : 8;
        *set = sp_xrealloc(*set, (size_t)cap * sizeof **set);
      }
      (*set)[(*nset)++] = g;
    }
  }
  for (int i = 0; i < *nset; i++)
    if ((*set)[i] == lv) return 1;
  return 0;
}

/* Set while the store passes below run again after the late nullable marks
   (infer_changed_store_types): they then join only the stores whose input
   has widened since these types, and leave the rest as they settled. */
static const NodeTypes *g_store_before;
static int store_unchanged(Compiler *c, int id) {
  return g_store_before && !an_store_widened(c, id, g_store_before);
}

int infer_global_const_types(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  LocalVar **untyped = NULL;   /* gvar_has_untyped_write's slots */
  int nuntyped = -1;
  static struct {
    const NodeTable *nt;
    NtStamp st;
    int count;
    unsigned long edits;
    int *ids;
    int n, cap;
  } igct_cache;
  if (igct_cache.nt != nt || !nt_stamp_holds(nt, igct_cache.st, 0) ||
      nt->count < igct_cache.count ||
      (nt->edits - igct_cache.edits) != 2u * (unsigned)(nt->count - igct_cache.count)) {
    igct_cache.n = 0;
    for (int id = 0; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      int keep = (k == NK_GlobalVariableWriteNode || k == NK_GlobalVariableOperatorWriteNode ||
                  k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode ||
                  k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
                  k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode ||
                  k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
                  k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode ||
                  k == NK_MultiWriteNode);
      if (!keep && k == NK_CallNode) {
        const char *cnm = nt_str(nt, id, "name");
        if (cnm && (is_push_alias(cnm) || sp_streq(cnm, "[]="))) {
          int crecv = nt_ref(nt, id, "receiver");
          if (crecv >= 0 && nt_kind(nt, crecv) == NK_ConstantReadNode) keep = 1;
        }
      }
      if (!keep) continue;
      SP_VEC_ENSURE(igct_cache.ids, igct_cache.cap, igct_cache.n + 1, 128);
      igct_cache.ids[igct_cache.n++] = id;
    }
    igct_cache.nt = nt;
    igct_cache.st = nt_stamp(nt);
    igct_cache.count = nt->count;
    igct_cache.edits = nt->edits;
  }
  else if (nt->count > igct_cache.count) {
    igct_cache.st = nt_stamp(nt);
    igct_cache.count = nt->count;
    igct_cache.edits = nt->edits;
  }
  for (int gi = 0; gi < igct_cache.n; gi++) {
    int id = igct_cache.ids[gi];
    const char *ty = nt_type(nt, id);
    NodeKind ty_k = nt_kind(nt, id);
    if (!ty || store_unchanged(c, id)) continue;
    LocalVar *lv = NULL;
    TyKind vt = TY_UNKNOWN;
    int gslot = 0;   /* lv is a global's slot (the joins below) */
    if (ty_k == NK_GlobalVariableWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
      if (rn) lv = comp_gvar(c, rn);
      gslot = 1;
      int vnode = nt_ref(nt, id, "value");
      vt = gvar_write_value_type(c, rn, lv, vnode, &changed);
      if (vt == TY_NIL) {
        TyKind nw = lv ? gvar_nil_write_type(lv->type, lv->type == TY_UNKNOWN &&
                                                  gvar_has_untyped_write(c, lv, &untyped, &nuntyped, &changed)) : TY_UNKNOWN;
        if (lv && nw != lv->type) { lv_set_type(lv, nw); changed = 1; }
        continue;
      }
    }
    else if (ty_k == NK_GlobalVariableOperatorWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
      if (rn) lv = comp_gvar(c, rn);
      gslot = 1;
      TyKind cur = lv ? lv->type : TY_UNKNOWN;
      TyKind v = infer_type(c, nt_ref(nt, id, "value"));
      if (cur == TY_STRING) vt = TY_STRING;
      else if (cur == TY_INT && v == TY_INT)
        vt = infer_op_assign_type(c, cur, id);   /* (`$x **= e` may be boxed) */
      else if (ty_is_numeric(cur) && ty_is_numeric(v))
        /* an Integer past 64 bits on either side widens the slot to Bignum,
           as a local's `x -= 2**63` does: kept an Integer, the Bignum operand
           had no slot to land in */
        vt = (cur == TY_FLOAT || v == TY_FLOAT) ? TY_FLOAT
           : (cur == TY_BIGINT || v == TY_BIGINT) ? TY_BIGINT : TY_INT;
      else vt = cur;
    }
    else if (ty_k == NK_GlobalVariableOrWriteNode || ty_k == NK_GlobalVariableAndWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      const char *rn = nm ? comp_resolve_gvar(c, nm + 1) : NULL;
      if (rn) lv = comp_gvar(c, rn);
      gslot = 1;
      /* `$g ||= []` writes the slot as `$g = []` does: typed only by its
         UNKNOWN value, the global `$stores = nil; $stores ||= []` stayed
         nil-typed, so `($stores || []).each` was typed from the literal
         alone while the slot, boxed, held the array it was later pushed to;
         the typed dispatch assigned another arm's object into the array
         slot and the C did not build. */
      vt = gvar_write_value_type(c, rn, lv, nt_ref(nt, id, "value"), &changed);
      if (vt == TY_NIL) {
        TyKind nw = lv ? gvar_nil_write_type(lv->type, lv->type == TY_UNKNOWN &&
                                                  gvar_has_untyped_write(c, lv, &untyped, &nuntyped, &changed)) : TY_UNKNOWN;
        if (lv && nw != lv->type) { lv_set_type(lv, nw); changed = 1; }
        continue;
      }
    }
    else if (ty_k == NK_ConstantWriteNode) {
      const char *nm = const_key_at(c, id);
      if (nm) lv = comp_const(c, nm);
      int vnode = nt_ref(nt, id, "value");
      vt = infer_type(c, vnode);
      /* `COUNTS = Hash.new(0)`: the same empty-producer rule the global arm
         applies. Without it the RHS typed as nothing, the `[]=` writes made
         the constant an int ARRAY, and the C did not build. */
      if (!ty_is_hash(vt) && nm && node_is_empty_hash_producer(c, vnode)) {
        if (nt_kind(nt, vnode) == NK_LocalVariableReadNode) vt = TY_POLY_POLY_HASH;
        else {
          TyKind hv = slot_hash_variant_from_writes(c, NK_ConstantReadNode, nm, hash_new_default_arg(c, vnode));
          if (ty_is_hash(hv)) vt = hv;
        }
      }
      /* (one that may also hold nil: boxed, as the global's, gvar_write_value_type) */
      else if (!ty_is_hash(vt) && nm && node_is_empty_hash_or_nil_local(c, vnode)) vt = TY_POLY;
      vt = lit_takes_general_hash(c, lv, vnode, vt, &changed);
    }
    else if (ty_k == NK_ConstantOrWriteNode || ty_k == NK_ConstantAndWriteNode ||
             ty_k == NK_ConstantOperatorWriteNode) {
      lv = comp_const_at(c, id);
      int is_orand = ty_k != NK_ConstantOperatorWriteNode;
      /* An or/and-write-only constant has no definite value before its first
         use, so it must default to nil (poly) for the truthiness check. */
      if (is_orand && lv && !lv->const_def_write)
        vt = TY_POLY;
      else
        vt = infer_type(c, nt_ref(nt, id, "value"));
      vt = lit_takes_general_hash(c, lv, nt_ref(nt, id, "value"), vt, &changed);
    }
    else if (ty_k == NK_ConstantPathWriteNode || ty_k == NK_ConstantPathOrWriteNode ||
             ty_k == NK_ConstantPathAndWriteNode || ty_k == NK_ConstantPathOperatorWriteNode) {
      int tgt = nt_ref(nt, id, "target");
      lv = tgt >= 0 ? comp_const_at(c, tgt) : NULL;
      int is_orand = ty_k == NK_ConstantPathOrWriteNode || ty_k == NK_ConstantPathAndWriteNode;
      /* An or/and-write-only constant has no definite value before its first
         use, so it must default to nil (poly) for the truthiness check. */
      if (is_orand && lv && !lv->const_def_write)
        vt = TY_POLY;
      else
        vt = infer_type(c, nt_ref(nt, id, "value"));
      vt = lit_takes_general_hash(c, lv, nt_ref(nt, id, "value"), vt, &changed);
    }
    else if (ty_k == NK_MultiWriteNode) {
      int ln = 0;
      const int *lefts = nt_arr(nt, id, "lefts", &ln);
      int value = nt_ref(nt, id, "value");
      int en = 0;
      const int *els = masgn_tuple_rhs(nt, value) ? nt_arr(nt, value, "elements", &en) : NULL;
      int rn_count = 0;
      nt_arr(nt, id, "rights", &rn_count);
      for (int i = 0; i < ln; i++) {
        NodeKind lty2_k = nt_kind(nt, lefts[i]);
        if (lty2_k != NK_GlobalVariableTargetNode) continue;
        const char *gnm = nt_str(nt, lefts[i], "name");
        const char *rn2 = gnm ? comp_resolve_gvar(c, gnm + 1) : NULL;
        LocalVar *glv = rn2 ? comp_gvar(c, rn2) : NULL;
        if (!glv) continue;
        TyKind vt2 = (els && i < en) ? infer_type(c, els[i]) : TY_UNKNOWN;
        if (vt2 == TY_NIL || vt2 == TY_UNKNOWN) continue;
        TyKind merged2 = gvar_join(glv->type, vt2);
        if (merged2 != glv->type) { lv_set_type(glv, merged2); changed = 1; }
      }
      /* handle splat-rest global target (*$rest = ...) */
      int rest_nid2 = nt_ref(nt, id, "rest");
      if (rest_nid2 >= 0) {
        NodeKind rsty2_k = nt_kind(nt, rest_nid2);
        int rest_inner2 = (rsty2_k == NK_SplatNode) ? nt_ref(nt, rest_nid2, "expression") : -1;
        NodeKind rinty2_k = nt_kind(nt, rest_inner2);
        if (rinty2_k == NK_GlobalVariableTargetNode) {
          const char *gnm2 = nt_str(nt, rest_inner2, "name");
          const char *rn3 = gnm2 ? comp_resolve_gvar(c, gnm2 + 1) : NULL;
          LocalVar *glv2 = rn3 ? comp_gvar(c, rn3) : NULL;
          if (glv2 && els) {
            TyKind rest_elem = TY_UNKNOWN;
            for (int i = ln; i < en - rn_count; i++)
              rest_elem = ty_unify(rest_elem, infer_type(c, els[i]));
            TyKind rest_arr_t = (rest_elem != TY_UNKNOWN) ? ty_array_of(rest_elem) : TY_UNKNOWN;
            if (rest_arr_t != TY_UNKNOWN) {
              TyKind merged3 = gvar_join(glv2->type, rest_arr_t);
              if (merged3 != glv2->type) { lv_set_type(glv2, merged3); changed = 1; }
            }
          }
        }
      }
      continue;
    }
    else if (ty_k == NK_CallNode) {
      /* CONST << v / CONST.push(v) / CONST.append(v): infer CONST as an
         array whose element type comes from v's type. Only applies when
         the receiver is a direct ConstantReadNode. */
      const char *cnm = nt_str(nt, id, "name");
      if (!cnm) continue;
      int is_push = is_push_alias(cnm);
      /* `CONST[i] = v` is the other way a constant bound to an empty literal
         gets filled -- the table-building shape (`DISPATCH[opcode] = args`).
         Without it the constant stayed UNKNOWN, which reads as "defined
         nowhere" and raises NameError on every reference (#4051). */
      int is_iset = sp_streq(cnm, "[]=");
      if (!is_push && !is_iset) continue;
      int crecv = nt_ref(nt, id, "receiver");
      if (crecv < 0) continue;
      NodeKind rk = nt_kind(nt, crecv);
      if (rk != NK_ConstantReadNode) continue;
      lv = comp_const_at(c, crecv);
      if (!lv || lv->type != TY_UNKNOWN) continue;
      int cac; const int *cav = nt_call_args(nt, id, &cac);
      if (cac < (is_iset ? 2 : 1) || !cav) continue;
      /* the stored value is the last argument: `push(v)` / `[]=(i, v)` */
      TyKind et = infer_type(c, cav[is_iset ? 1 : 0]);
      if (et == TY_UNKNOWN || et == TY_NIL) continue;
      vt = ty_array_of(et);
      if (vt == TY_UNKNOWN) vt = TY_POLY_ARRAY;
      lv->store_typed = 1;
      lv->store_rest = TY_UNKNOWN;
    }
    else {
      continue;
    }
    if (!lv) continue;
    /* a constant an element store typed first (`ROWS = rows`, a method
       typed later, then `ROWS[1] = 3`) is the container its write assigns:
       joined with the store's guess it was a boxed value, and the store
       went into a copy. The store widens the container as evidence
       (fold_named_slot_evidence). What its other writes joined meanwhile
       (store_rest: a `ROWS = nil`, which a pass over the changed stores
       does not join again) stays in the type. */
    if (lv->store_typed && ty_k != NK_CallNode && (ty_is_array(vt) || ty_is_hash(vt))) {
      TyKind rt = (TyKind)lv->store_rest;
      rt = rt == TY_UNKNOWN ? vt : ty_unify(vt, rt);
      lv->store_typed = 0;
      if (rt != lv->type) { lv_set_type(lv, rt); changed = 1; }
      continue;
    }
    if (lv->store_typed && ty_k != NK_CallNode)
      lv->store_rest = lv->store_rest == TY_UNKNOWN ? (int)vt : (int)ty_unify((TyKind)lv->store_rest, vt);
    /* A constant narrow_object_arrays made an object table keeps that kind,
       as a narrowed local does: the pass vetted every write of it, and a
       write of `Array.new(n) { Obj.new }` is built at the slot's kind
       (emit_ptr_array_build) although its own type is the poly array.
       Unifying with that type widened the constant every round and the
       narrowing put it back, so the fixpoint never settled. */
    if (ty_is_obj_array(lv->oa_pin) && lv->type == lv->oa_pin && ty_is_array(vt)) continue;
    /* (a constant keeps the general join: its nil write, `K = nil`, joins
       through it too, the same in either order, where a global's takes
       gvar_nil_write_type) */
    TyKind merged = keep_general_array(lv->type, vt) ? lv->type
                  : gslot ? gvar_join(lv->type, vt) : ty_unify(lv->type, vt);
    if (merged != lv->type) { lv_set_type(lv, merged); changed = 1; }
  }
  free(untyped);
  if (g_store_before) return changed;
  changed |= gvar_implicit_nil_writes(c);
  /* $stdout / $stderr start out holding the standard stream, so a program
     that stores anything else into one (a StringIO, an object with its own
     write) gets a slot that holds either: the IO the read answers before the
     first assignment, or what was stored. Typed as only the stored class,
     the read before the assignment had no value to give, and the stream
     reads fell back to the real one. */
  static const char *const std_streams[] = { "stdout", "stderr" };
  for (int k = 0; k < 2; k++) {
    LocalVar *sv = comp_gvar(c, std_streams[k]);
    if (!sv || sv->type == TY_UNKNOWN || sv->type == TY_IO || sv->type == TY_POLY) continue;
    lv_set_type(sv, TY_POLY);
    changed = 1;
  }
  return changed;
}

/* Re-infer constants assigned via multi-write with a call/variable RHS.
   The existing infer_write_types pass widened them to TY_POLY early (before
   block params converged); this pass overrides with the now-stable element
   type once it is known and not poly. */
int infer_multiwrite_const_types(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, id) {
    int value = nt_ref(nt, id, "value");
    if (value < 0) continue;
    NodeKind vk = nt_kind(nt, value);
    if (vk == NK_ArrayNode) continue; /* literal handled in infer_write_types */
    TyKind st = infer_type(c, value);
    if (!ty_is_array(st)) continue;
    TyKind elem = ty_array_elem(st);
    if (ty_is_untyped(elem)) continue; /* not yet settled */
    int ln = 0;
    const int *lefts = nt_arr(nt, id, "lefts", &ln);
    for (int i = 0; i < ln; i++) {
      if (!nt_is_const_target_kind(nt_kind(nt, lefts[i]))) continue;
      LocalVar *cv = comp_const_at(c, lefts[i]);
      if (!cv || cv->type == elem) continue;
      lv_set_type(cv, elem); changed = 1;
    }
    int rn = 0;
    const int *rights = nt_arr(nt, id, "rights", &rn);
    for (int j = 0; j < rn; j++) {
      if (!nt_is_const_target_kind(nt_kind(nt, rights[j]))) continue;
      LocalVar *cv = comp_const_at(c, rights[j]);
      if (!cv || cv->type == elem) continue;
      lv_set_type(cv, elem); changed = 1;
    }
  }
  return changed;
}

/* The two redeclarations CRuby refuses to LOAD. Both built here with nothing
   said, and each answered whatever its FIRST declaration was written with, so
   the later one was silently dropped -- bodies and all (#4309).

   A constant declared `class` in one place and `module` in another, and a
   class reopened with a different superclass. Neither can be a running Ruby
   program: CRuby raises TypeError as it loads the file. Reported here, at the
   second declaration, with the position of the first.

   Only an EXPLICIT superclass on both sides counts: a bare reopen (`class Foo`
   with no `<`) is how a class is normally added to, and a computed one
   (`class K < Struct.new(:a)`) has no name to compare. */
/* Is this expression a class or a module -- or something this cannot judge?
   Answers 1 for both of those, and 0 ONLY when the value is certainly neither.
   The asymmetry is deliberate: this drives a refusal, so an expression whose
   kind is not obvious must not be refused. A literal is the certain case. */
static int const_value_is_class_like(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, v)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode:
    case NK_SymbolNode: case NK_ArrayNode: case NK_HashNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    case NK_RangeNode: case NK_RegularExpressionNode:
    case NK_InterpolatedStringNode:
      return 0;
    default:
      return 1;   /* Struct.new, Data.define, Class.new, another constant, a call */
  }
}

/* A method's `&block` parameter is read-only in spinel. Assigning to it is
   refused at compile time, with the rewrite that does the same thing.

   Why it is refused rather than compiled: a method that yields is inlined
   at each call site, and there its block is not a value -- it is the
   caller's block CODE, pasted in at the yields. Every read of the name is
   answered statically from whether this site passed one, and a write has no
   variable to land in: `b = nil` emitted an assignment to an lv_b that
   nothing declares, and the C build stopped with an error naming it. A
   method that does not yield has a real proc variable, and could take the
   write; but which of the two a method is depends on whether a `yield`
   appears anywhere in its body, so allowing it there would make an
   unrelated `b = ...` line stop compiling the day someone adds a yield
   elsewhere. One rule, checkable on the line itself, is the usable one.

   Little is lost. In CRuby a reassigned block parameter does not change
   what `yield` or `block_given?` see -- only later reads of the local --
   so in a yielding method the write rarely means what it looks like. And
   the idiom it serves, a default block (`b ||= proc { ... }`), is the same
   program written against a fresh local: `blk = b || proc { ... }`.

   A write from inside a nested block (`each { b = nil }`) reaches the
   parameter too, unless that block -- or one between it and the def --
   declares its own `b`, as a block parameter or a block-local (`|b|`,
   `|x; b|`): a block's `locals` lists exactly those, and past one that
   names it the search stops. A nested def is a scope of its own and is not
   searched at all. (The node table does not carry prism's `depth`, which
   would say this directly.) */
static void check_blk_param_writes_in(Compiler *c, int node, const char *bp,
                                      const char *meth) {
  const NodeTable *nt = c->nt;
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return;
  /* a block that declares its own `bp` shadows the parameter for everything
     inside it */
  if ((nt_is_block_kind(k)) &&
      nt_scope_has_local(nt, node, bp)) return;
  if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode ||
      k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode ||
      k == NK_LocalVariableTargetNode) {
    const char *wn = nt_str(nt, node, "name");
    if (wn && sp_streq(wn, bp)) {
      char msg[512];
      snprintf(msg, sizeof msg,
               "assignment to the block parameter &%s of `%s` is not supported: "
               "a block parameter is read-only in spinel "
               "(assign to a new local instead, e.g. `blk = %s || proc { ... }`)",
               bp, meth ? meth : "?", bp);
      unsupported_feature(c, node, msg);
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    check_blk_param_writes_in(c, ch, bp, meth);
}

static void check_blk_param_writes(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    int pn = nt_ref(nt, id, "parameters");
    if (pn < 0) continue;
    int bpn = nt_ref(nt, pn, "block");
    if (bpn < 0 || nt_kind(nt, bpn) != NK_BlockParameterNode) continue;
    const char *bn = nt_str(nt, bpn, "name");
    if (!bn || !bn[0]) continue;   /* an anonymous `&` has no name to assign */
    check_blk_param_writes_in(c, nt_ref(nt, id, "body"), bn, nt_str(nt, id, "name"));
  }
}

static void check_class_redeclarations(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = nt->count;
  /* Both searches below walked the whole table per declaration: the constant
     writes (now their kind list, ascending) and the first declaration of the
     name (now a name -> first id map built on the way). rubys/roundhouse#72 */
  ANameHash decl_names; memset(&decl_names, 0, sizeof decl_names);
  int *decl_first = NULL, ndecl = 0, capdecl = 0;
  int ncw = 0; const int *cws = nt_nodes_of_kind(nt, NK_ConstantWriteNode, &ncw);
  /* The constant writes by the name each is keyed by (key_name), each name's in the list's order: a declaration
     asks the writes of its own name, where a scan of every write per declaration grew as the declarations times
     the writes. */
  ANameHash cw_names; memset(&cw_names, 0, sizeof cw_names);
  int *cw_first = NULL, *cw_last = NULL, ncwn = 0, capcwn = 0, *cw_next = sp_xmalloc(sizeof(int) * (size_t)(ncw + 1));
  for (int ci = 0; ci < ncw; ci++) {
    int cw = cws[ci];
    if (cw >= n) break;
    cw_next[ci] = -1;
    const char *wn = nt_kind(nt, cw) == NK_ConstantWriteNode ? key_name(c, cw) : NULL;
    if (!wn) continue;
    int wi = anh_find(&cw_names, wn);
    if (wi >= 0) { cw_next[cw_last[wi]] = ci; cw_last[wi] = ci; continue; }
    if (ncwn == capcwn) {
      capcwn = capcwn ? 2 * capcwn : 64;
      cw_first = sp_xrealloc(cw_first, sizeof(int) * (size_t)capcwn);
      cw_last = sp_xrealloc(cw_last, sizeof(int) * (size_t)capcwn);
    }
    cw_first[ncwn] = cw_last[ncwn] = ci; ncwn++;
    anh_add(&cw_names, wn);
  }
  for (int id = 0; id < n; id++) {
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_class_or_mod_kind(k)) continue;
    int cp = nt_ref(nt, id, "constant_path");
    /* (the name qualify keys a colliding header by, else the one written) */
    const char *nm = cp >= 0 ? key_name(c, cp) : nt_str(nt, id, "name");
    /* registered before any skip below: a qualified or unnamed-skip
       declaration still counts as an earlier one, as the scan it replaces
       counted every declaration ahead of this node */
    int first_prev = -1;
    if (nm) {
      int di = anh_find(&decl_names, nm);
      if (di >= 0) first_prev = decl_first[di];
      else {
        SP_VEC_ENSURE(decl_first, capdecl, ndecl + 1, 64);
        decl_first[ndecl++] = id;
        anh_add(&decl_names, nm);
      }
    }
    if (!nm || !*nm) continue;
    /* The same name also ASSIGNED a value. CRuby refuses to load the file when
       the value is not the kind the declaration says -- `A = 1` then `class A`
       is "A is not a class" -- and warns, then lets the value win, in the other
       order. spinel said nothing either way, and worse, resolved the name TWO
       ways in one file: `p T` read the constant while `T.inspect` and
       `T.only_class` read the class (#4318).
       Only a disagreement is refused. `Foo = Struct.new(:a)` followed by
       `class Foo` is an ordinary idiom -- the value IS a class and the
       declaration reopens it -- and stays legal, which is why this asks what
       the value is rather than whether one exists. */
    /* Same NAME is not the same constant: `module A; module B; C = 7; end; end`
       and `module M; class C; end; end` share a leaf and nothing else. Compare
       the enclosing class, and stand aside entirely for a qualified
       declaration (`class M::C`), whose namespace this leaf match cannot
       judge. Both shapes are in the suite, and both tripped the first cut. */
    if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode) continue;
    { int dcid = (c->node_cbody && id < c->node_cap) ? c->node_cbody[id] : -1;
    int wi0 = anh_find(&cw_names, nm);
    for (int ci = wi0 >= 0 ? cw_first[wi0] : -1; ci >= 0; ci = cw_next[ci]) {
      int cw = cws[ci];
      if (((c->node_cbody && cw < c->node_cap) ? c->node_cbody[cw] : -1) != dcid) continue;
      int v = nt_ref(nt, cw, "value");
      if (v < 0 || const_value_is_class_like(c, v)) continue;   /* a class/module, or unknown */
      char msg[512];
      snprintf(msg, sizeof msg,
               "%s is not a %s: it is assigned a value on line %d, and declared "
               "with %s on line %d",
               nm, k == NK_ModuleNode ? "module" : "class",
               (int)nt_int(nt, cw, "node_line", 0),
               k == NK_ModuleNode ? "module" : "class",
               (int)nt_int(nt, id, "node_line", 0));
      unsupported_feature(c, cw, msg);
    } }
    /* the FIRST declaration of this name; nothing to say if this is it */
    int first = first_prev;
    if (first < 0) continue;
    int fline = (int)nt_int(nt, first, "node_line", 0);
    if (nt_kind(nt, first) != k) {
      char msg[512];
      snprintf(msg, sizeof msg,
               "%s is not a %s (the first declaration, at line %d, is a %s)",
               nm, k == NK_ModuleNode ? "module" : "class", fline,
               nt_kind(nt, first) == NK_ModuleNode ? "module" : "class");
      unsupported_feature(c, id, msg);
    }
    if (k != NK_ClassNode) continue;
    int sc = nt_ref(nt, id, "superclass"), fs = nt_ref(nt, first, "superclass");
    if (sc < 0 || fs < 0) continue;
    NodeKind sk = nt_kind(nt, sc), fk = nt_kind(nt, fs);
    if (!(nt_is_const_ref_kind(sk))) continue;
    if (!(nt_is_const_ref_kind(fk))) continue;
    const char *sn = key_name(c, sc), *fn = key_name(c, fs);
    if (!sn || !fn || sp_streq(sn, fn)) continue;
    char msg[512];
    snprintf(msg, sizeof msg,
             "superclass mismatch for class %s (%s here, %s at line %d)",
             nm, sn, fn, fline);
    unsupported_feature(c, id, msg);
  }
  anh_free(&decl_names); free(decl_first);
  anh_free(&cw_names); free(cw_first); free(cw_last); free(cw_next);
}

/* Resolve each class's superclass index from its ClassNode. */
/* Forwardable's def_delegator / def_delegators are lowered during the load
   phase into forwarding defs when their arguments are a literal symbol list
   (desugar_forwardable_delegators, analyze_desugar.c). A call that is still
   here is one that lowering does not take -- a splatted or computed name list,
   a string receiver -- and the bundled Forwardable module is empty, so it
   defined nothing and every delegated call raised NoMethodError at run time
   (#4822). Refuse it where it is written instead. */
static void check_unrewritten_delegators(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (nt_ref(nt, id, "receiver") >= 0) continue;
    const char *nm = nt_str(nt, id, "name");
    /* the def_* spellings only: `delegate` is an ordinary name elsewhere */
    if (!an_forwardable_delegator_kind(nm, NULL, NULL))
      continue;
    /* a program that defines the name itself is calling its own method */
    int user = 0;
    for (int k = 0; k < c->nclasses && !user; k++)
      if (call_target(c, id, k, nm, CT_OWN | CT_CMETHOD, NULL) >= 0 || call_target(c, id, k, nm, CT_OWN, NULL) >= 0) user = 1;
    if (user) continue;
    char msg[256];
    snprintf(msg, sizeof msg,
             "%s with arguments other than a literal symbol list is not supported "
             "(write the names as symbols: `%s :@target, :name, ...`)", nm, nm);
    unsupported_feature(c, id, msg);
  }
}

/* The builtin class a superclass expression names, when instances of that
   builtin carry a representation of their own that a program class cannot
   take on, else NULL. A subclass of one is built as a plain object: none of
   the parent's methods reach it, its constructor takes none of the parent's
   arguments, and p / to_s / == / respond_to? answer as for an Object (#7075).
   `::Hash` and `Thread::Queue` name the builtin too; any other path is a
   namespace of the program's own. A bare name that some class of the
   program's own nests under a namespace (`M::Queue`) is left alone: the
   lexical lookup may well find that class instead. Object, BasicObject, the
   exceptions, Struct / Data, Numeric, and package classes written in Ruby
   (Set, Date, ...) are absent: a subclass of those works. OpenStruct is a
   type of the runtime's own here, so it is listed with the builtins, and so
   is Monitor, a Mutex underneath. Array,
   Hash and String are listed too, but a subclass of one is no longer
   refused: its instances are real Arrays, Hashes or Strings (#7449,
   mark_array_subclasses). */
static const char *builtin_value_superclass_at(Compiler *c, int sc, int depth) {
  static const char *const refused[] = {
    "Array", "Hash", "String", "Range", "Proc", "Method", "UnboundMethod",
    "Integer", "Float", "Symbol", "Rational", "Complex",
    "NilClass", "TrueClass", "FalseClass", "Regexp", "MatchData", "Time",
    "Random", "Enumerator", "IO", "File", "Dir", "Thread", "Fiber", "Mutex",
    "Queue", "SizedQueue", "ConditionVariable", "OpenStruct", "Monitor",
    "BasicSocket", "IPSocket", "TCPSocket", "TCPServer", "UDPSocket",
    "UNIXSocket", "UNIXServer", "Socket", NULL };
  /* a socket class is the builtin only in a program that requires socket */
  static const char *const sockets[] = {
    "BasicSocket", "IPSocket", "TCPSocket", "TCPServer", "UDPSocket",
    "UNIXSocket", "UNIXServer", "Socket", NULL };
  const NodeTable *nt = c->nt;
  if (sc < 0) return NULL;
  NodeKind k = nt_kind(nt, sc);
  if (!nt_is_const_ref_kind(k)) return NULL;
  int sci = const_node_class_index(c, sc);
  if (sci >= 0) {
    const char *srn = class_ruby_name(c, sci);
    int is_thread_reopen = (!comp_class_in_namespace(c, sci) && c->classes[sci].name && is_thread_class_name(c->classes[sci].name)) ||
                           (srn && !strncmp(srn, "Thread::", 8) && is_thread_class_name(srn + 8));
    if (!is_thread_reopen && (comp_class_in_namespace(c, sci) || !is_builtin_reopen(c->classes[sci].name)))
      return NULL;
  }
  const char *nm = key_name(c, sc);
  if (!nm) return NULL;
  /* a constant that holds one (`Impl = ::Hash; class H < Impl`), written once, followed to it
     (const_single_write, as superclass_alias_target follows a class of the program) */
  if (!str_in(nm, refused)) {
    if (sci >= 0 && c->classes[sci].name && str_in(c->classes[sci].name, refused)) {
      const char *rn = c->classes[sci].name;
      return (str_in(rn, sockets) && !io_family_name(rn)) ? NULL : rn;
    }
    int top = k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, sc, "parent") < 0);   /* (`Impl` or `::Impl`) */
    int w = top && depth < 8 && sci < 0 ? const_single_write(c, nm) : -1;
    return w >= 0 ? builtin_value_superclass_at(c, nt_ref(nt, w, "value"), depth + 1) : NULL;
  }
  if (str_in(nm, sockets) && !io_family_name(nm)) return NULL;
  if (k == NK_ConstantPathNode) {
    int par = nt_ref(nt, sc, "parent");
    if (par >= 0) {
      const char *pn = nt_kind(nt, par) == NK_ConstantReadNode ? nt_str(nt, par, "name") : NULL;
      if (!pn || !sp_streq(pn, "Thread") ||
          !is_thread_class_name(nm))
        return NULL;
    }
    return nm;
  }
  for (int i = 0; i < c->nclasses; i++) {
    if (!c->classes[i].name || !sp_streq(c->classes[i].name, nm)) continue;
    const char *rn = class_ruby_name(c, i);
    if (rn && !sp_streq(rn, nm)) return NULL;
  }
  return nm;
}
static const char *builtin_value_superclass(Compiler *c, int sc) { return builtin_value_superclass_at(c, sc, 0); }

static const char *refused_builtin_superclass(Compiler *c, int sc) {
  const char *nm = builtin_value_superclass(c, sc);
  return is_embedding_builtin(nm) ? NULL : nm;
}

/* A program class whose superclass is a builtin of that kind, or a class a
   package binds to C (StringIO), is refused where it is declared: it would
   build and then answer differently from CRuby (#7075). The fix is a real
   subclass -- an instance that IS a Hash with the subclass's methods
   dispatched on it -- which Array, Hash and String have (#7449) and the
   others do not yet;
   rewriting the class into one that delegates to a wrapped value answers
   differently too (`is_a?`, `==`, `p`), so wrapping is left to the program.
   `Class.new(Hash)` without a block is the same class spelled as a call (the
   block form arrives here already rewritten into a ClassNode). */
static void refuse_builtin_subclass(Compiler *c, int at, const char *what, const char *par) {
  char msg[512];
  snprintf(msg, sizeof msg,
           "%s: subclassing %s is not supported yet (a subclass would answer "
           "differently from CRuby); wrap a%s %s in an instance variable instead",
           what, par,
           strchr("AEIOU", par[0]) ? "n" : "",
           par);
  unsupported_feature(c, at, msg);
}

static void check_builtin_subclasses(Compiler *c) {
  const NodeTable *nt = c->nt;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    int sc = class_def_is_class(nt, id) ? class_def_super(nt, id) : -1;
    if (sc < 0) continue;
    int cp = nt_ref(nt, id, "constant_path");
    /* a qualified class by its Ruby path (`A::OpenStruct`, not its key) */
    int hc = cp >= 0 && nt_str(nt, cp, "qc_name") ? elab_header_class(c, id, NULL, NULL) : -1;
    const char *cn = hc >= 0 ? class_ruby_name(c, hc) : class_def_key(c, id);
    const char *par = refused_builtin_superclass(c, sc);
    /* a reopen of an IO-family builtin with its own superclass
       (`class Socket < BasicSocket`); `Socket = Class.new(BasicSocket) {}`
       makes a new class */
    if (par && cn && io_family_name(cn) && io_super_name(cn) && sp_streq(io_super_name(cn), par) &&
        class_def_builder(nt, id) < 0)
      continue;
    /* an Array or Hash subclass is supported (mark_array_subclasses), beside
       a reopen of its builtin too: the reopen's methods are the builtin's
       (comp_arysub_reopen) */
    if (!par && builtin_value_superclass(c, sc) != NULL) continue;
    if (!par) {
      NodeKind sk = nt_kind(nt, sc);
      if (!nt_is_const_ref_kind(sk)) continue;
      int p = const_node_class_index(c, sc);
      if (p < 0 || !c->classes[p].is_native_class) continue;
      /* a native class whose package declares native_subclass (#9269) */
      if (c->classes[p].native_sub_header) continue;
      par = c->classes[p].name;
    }
    char what[300];
    snprintf(what, sizeof what, "class %s < %s", cn ? cn : "?", par);
    /* the superclass node: a ClassNode rewritten from `Foo = Class.new(Hash)
       do ... end` carries no position of its own */
    refuse_builtin_subclass(c, sc, what, par);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "new") || nt_ref(nt, id, "block") >= 0) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) continue;
    const char *rn = key_name(c, recv);
    if (!rn || !sp_streq(rn, "Class")) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    if (!av || ac != 1) continue;
    const char *par = builtin_value_superclass(c, av[0]);
    if (is_embedding_builtin(par)) {
      /* no class of the program's own stands for a class made by the call */
      char msg[300];
      snprintf(msg, sizeof msg, "Class.new(%s) without a block is not supported yet "
               "(the call makes its class at run time); declare it as `class Name < %s`", par, par);
      unsupported_feature(c, id, msg);
    }
    else if (par) {
      char what[64];
      snprintf(what, sizeof what, "Class.new(%s)", par);
      refuse_builtin_subclass(c, id, what, par);
    }
  }
}


/* A class whose superclass is an anonymous class (`class A < Class.new(B)`,
   `class S < Struct.new(:a)`, `< Data.define(:a)`), or a descendant of one:
   no class object stands for the anonymous class, so `superclass` and
   `ancestors` would name the wrong class (Base, Struct, Object) where CRuby
   answers the anonymous one. */
static int anon_super_class(Compiler *c, int k) {
  for (int x = k, g = 0; x >= 0 && x < c->nclasses && g < 256; x = c->classes[x].parent, g++) {
    int dn = c->classes[x].def_node;
    if (!class_def_is_class(c->nt, dn)) continue;
    if (nt_int(c->nt, dn, "anon_super", 0)) return 1;
    int sc = class_def_super(c->nt, dn);
    if (sc >= 0 && nt_kind(c->nt, sc) == NK_CallNode) return 1;
  }
  return 0;
}
static int is_anon_reflect_name(const char *n) {
  return n && (sp_streq(n, "superclass") || sp_streq(n, "ancestors"));
}
/* Mark `superclass` / `ancestors` that can reach such a class: on a
   constant naming one, on self inside one, and on any receiver the program
   does not name statically while one exists. The mark is 1 for
   `superclass` and 2 for `ancestors`; the call plan refuses a marked call
   that codegen emits (cplan_feature_why). */
static void mark_anon_superclass_reflection(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0;
  for (int k = 0; k < c->nclasses && !any; k++) any = anon_super_class(c, k);
  if (!any) return;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    const char *what = NULL;
    if (is_anon_reflect_name(nm)) what = nm;
    else if (nm && (is_send_or_method(nm))) {
      int a = nt_ref(nt, id, "arguments"), ac = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
      if (ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode && is_anon_reflect_name(nt_str(nt, av[0], "value")))
        what = nt_str(nt, av[0], "value");
    }
    if (!what) continue;
    int k = -1, known = 0;
    if (recv >= 0 && (nt_is_const_ref_kind(nt_kind(nt, recv)))) {
      k = const_node_class_index(c, recv);
      known = 1;   /* a module or a builtin class: not one of these */
    }
    else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      Scope *s = comp_scope_of(c, id);
      if (s && s->class_id >= 0 && s->is_cmethod) { k = s->class_id; known = 1; }
      else if (c->node_cbody[id] >= 0 && (!s || !s->name)) { k = c->node_cbody[id]; known = 1; }
    }
    if (known && (k < 0 || !anon_super_class(c, k))) continue;
    nt_node_set_int(nt, id, "anon_reflect", sp_streq(what, "superclass") ? 1 : 2);
  }
}

/* The classes whose chain reaches the builtin Array, Hash or String (#7449): each
   records the root of its chain, the class right below the builtin, whose
   instances and its descendants' share one embedded kind. Where the
   program reopens the builtin, resolve_parents makes the reopen the root's
   parent; the root is the class right below it. */
static void mark_array_subclasses(Compiler *c) {
  /* the program's reopens of Array and Hash, which a subclass's chain
     reaches above its root */
  int aro = comp_core_class(c, CORE_ARRAY), hro = comp_core_class(c, CORE_HASH);
  int sro = comp_core_class(c, CORE_STRING), tro = comp_core_class(c, CORE_TIME);
  int rro = comp_core_class(c, CORE_RANGE);
  for (int i = 0; i < c->nclasses; i++) {
    int r = i;
    for (int g = 0; c->classes[r].parent >= 0 && c->classes[r].parent != r &&
                    c->classes[r].parent != hro && c->classes[r].parent != aro &&
                    c->classes[r].parent != sro && c->classes[r].parent != tro &&
                    c->classes[r].parent != rro && g < 256; g++)
      r = c->classes[r].parent;
    if (r == hro || r == aro || r == sro || r == tro || r == rro) continue;
    if (!class_def_is_class(c->nt, c->classes[r].def_node)) continue;
    const char *par = builtin_value_superclass(c, class_def_super(c->nt, c->classes[r].def_node));
    if (is_embedding_builtin(par)) {
      c->classes[i].ary_root = r + 1;
      c->classes[i].ary_hash = sp_streq(par, "Hash");
      c->classes[i].ary_str = sp_streq(par, "String");
      if (c->classes[i].ary_str) { c->classes[r].ary_kind = TY_STRING; comp_touch_class(c->classes[r].idx); }
      c->classes[i].ary_time = sp_streq(par, "Time");
      if (c->classes[i].ary_time) { c->classes[r].ary_kind = TY_TIME; comp_touch_class(c->classes[r].idx); }
      c->classes[i].ary_range = sp_streq(par, "Range");
      if (c->classes[i].ary_range) { c->classes[r].ary_kind = TY_POLY; comp_touch_class(c->classes[r].idx); }
      c->has_arysub = 1;
    }
  }
}

/* See compiler.h. */
int const_single_write(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  int w = -1, nw = 0;
  if (!name) return -1;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
    const char *n = const_key_at(c, id);
    if (n && sp_streq(n, name)) { w = id; nw++; }
  }
  /* (and every other write of the name: `||=`, `&&=`, `op=`, and a path write `::Impl = v` by its last name) */
  static const NodeKind other[] = { NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode };
  for (int k = 0; k < 3 && nw <= 1; k++)
    NT_FOREACH_KIND(nt, other[k], id) {
      const char *n = const_key_at(c, id);
      if (n && sp_streq(n, name)) nw++;
    }
  if (nw == 1) NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, id) {
    int t = nt_ref(nt, id, "target");
    const char *n = t >= 0 ? nt_str(nt, t, "name") : NULL;
    if (n && sp_streq(n, name)) nw++;
  }
  return nw == 1 ? w : -1;
}
/* The class a superclass constant that names no class of its own holds:
   `Impl = Base; class Sub < Impl`, a chain of such constants followed to
   the class. -1 where it is not one constant the program writes once (a
   builtin's name, or a name written twice), -2 (with the write in *wr)
   where the value is something else (a case, an if, a call): a class only
   the run time picks. */
static int superclass_alias_target(Compiler *c, const char *name, int depth, int *wr) {
  const NodeTable *nt = c->nt;
  if (!name || depth > 8) return -1;
  int w = const_single_write(c, name);
  if (w < 0) return -1;
  int v = nt_ref(nt, w, "value");
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  if (nt_is_const_ref_kind(vk)) {
    const char *vn = nt_str(nt, v, "name");
    int k = vn ? const_node_class_index(c, v) : -1;
    return k >= 0 ? k : superclass_alias_target(c, vn, depth + 1, wr);
  }
  *wr = w;
  return -2;
}

/* The class of the program that class i's definition names as its
   superclass, -1 for none (no superclass, a builtin), -2 (with the write in
   *wr) for a constant whose class only the run time picks. `class R <
   Options.new(:a)` / `R = Options.new(:a)`: the Struct.new class's parent
   is Options (#9292). A superclass constant (`class Child < Handler`,
   `class Child < M::Handler`) is the class the load record resolved it to
   where the header stands. Where the record does not know, it is the class
   registered under the constant's last name ("Handler"), as classes are
   registered under their bare last name. A constant holding a class
   (`class Sub < Impl` after `Impl = Base`) is that class: the record
   follows the alias where the header stands (elab_class_super); where it
   does not know, superclass_alias_target follows it by name, until the
   class lookups read the record. */
int class_super_index(Compiler *c, int i, int *wr) {
  const NodeTable *nt = c->nt;
  int spn = c->classes[i].def_node >= 0 ? (int)nt_int(nt, c->classes[i].def_node, "struct_parent_node", -1) : -1;
  if (spn >= 0) return const_node_class_index(c, spn);
  int sc = class_def_super(nt, c->classes[i].def_node);
  if (sc < 0) return -1;
  NodeKind sk = nt_kind(nt, sc);
  if (!nt_is_const_ref_kind(sk)) return -1;
  int p = elab_class_super(c, i);
  /* (a name whose class the run picks, `class Foo < Foo` where an enclosing module's Foo is opened under an if) */
  if (p < 0 && elab_class_super_by_run(c, i)) { *wr = -1; return -2; }
  if (p < 0) p = const_node_class_index(c, sc);
  if (p < 0 && !builtin_value_superclass(c, sc)) p = superclass_alias_target(c, nt_str(nt, sc, "name"), 0, wr);
  return p;
}

/* The superclass of class k, read from its definition while the passes
   still place classes (ClassInfo.parent may not be set yet) */
int an_class_parent(Compiler *c, int k) {
  if (c->classes[k].parent >= 0) return c->classes[k].parent;
  /* (the class its definition names, as resolve_parents reads it: `<
     Base`, `< Other::Base`, `< Impl` after `Impl = Base`) */
  int wr = -1, q = class_super_index(c, k, &wr);
  return q == k || q < 0 ? -1 : q;
}

void resolve_parents(Compiler *c) {
  check_class_redeclarations(c);
  check_blk_param_writes(c);
  check_unrewritten_delegators(c);
  check_builtin_subclasses(c);
  const NodeTable *nt = c->nt;
  for (int i = 0; i < c->nclasses; i++) {
    int wr = -1;
    int p = class_super_index(c, i, &wr);
    /* (one whose class only the run time picks is refused, where the
       parent was left unset with no word) */
    if (p == -2) {
      int sc = class_def_super(nt, c->classes[i].def_node);
      char msg[400];
      snprintf(msg, sizeof msg, "class %s < %s: the superclass is a constant whose class is chosen at run time "
               "(a case, an if or a call); write the class it holds, or assign it a class constant",
               c->classes[i].name, nt_str(nt, sc, "name"));
      unsupported_feature(c, sc, msg);
    }
    if (p >= 0 && p != i) { c->classes[i].parent = p; comp_class_shape_changed(); }
  }
  /* (a desugar ahead of this may have asked for a class's descendants
     already, an inference of a splat call's receiver: those lists were
     made before any parent link, and the class count, which alone renews
     them, need not move again) */
  comp_descendants_reset();
  mark_array_subclasses(c);
  /* A class whose chain reaches a native class that may be subclassed
     (native_subclass, #9269): its instances embed that class's struct */
  for (int i = 0; i < c->nclasses; i++) {
    if (c->classes[i].is_native_class) continue;
    for (int k = c->classes[i].parent, g = 0; k >= 0 && g < 256; k = c->classes[k].parent, g++) {
      if (c->classes[k].is_native_class) {
        if (c->classes[k].native_sub_header) c->classes[i].nsub_root = k + 1;
        break;
      }
      if (k == c->classes[k].parent) break;
    }
  }
  /* An initialize of such a class that never calls super leaves the native
     object unset, which CRuby's first use answers with an error (StringIO's
     IOError "uninitialized stream", StringScanner's ArgumentError
     "uninitialized StringScanner object"); here it would be an empty one */
  for (int i = 0; i < c->nclasses; i++) {
    if (c->classes[i].nsub_root <= 0) continue;
    int im = call_target(c, -1, i, "initialize", CT_OWN, NULL);
    if (im < 0 || c->scopes[im].def_node < 0) continue;
    int dn = c->scopes[im].def_node, has_super = 0;
    /* the def's own body, not a def nested in it */
    int stack[256], sp = 0;
    stack[sp++] = nt_ref(c->nt, dn, "body");
    while (sp > 0 && !has_super) {
      int n = stack[--sp];
      if (n < 0) continue;
      NodeKind k = nt_kind(c->nt, n);
      if (nt_is_super_kind(k)) { has_super = 1; break; }
      if (k == NK_DefNode) continue;
      int ch;
      for (NtChildIter ci = nt_children(c->nt, n); sp < 256 && nt_child_next(c->nt, &ci, &ch); )
        stack[sp++] = ch;
    }
    if (has_super) continue;
    char msg[400];
    snprintf(msg, sizeof msg, "%s#initialize does not call super: the %s it is would be left unset, where CRuby "
             "raises an error on its first use; call super in initialize",
             c->classes[i].name, c->classes[c->classes[i].nsub_root - 1].name);
    unsupported_feature(c, dn, msg);
  }
  /* A bare `super` in an instance method of such a class that reaches the
     native class: its arguments written out, the method's positional
     parameters, as the native constructor's and binding's emitters take
     argument nodes; a rest passed on as a splat, which the binding's emitter
     spreads by its run-time length. A method with a keyword or block
     parameter keeps its bare super. */
  {
    NodeTable *ntw = (NodeTable *)c->nt;
    int n0 = ntw->count;
    for (int id = 0; id < n0; id++) {
      if (nt_kind(ntw, id) != NK_ForwardingSuperNode || nt_ref(ntw, id, "block") >= 0) continue;
      Scope *s = comp_scope_of(c, id);
      if (!s || s->class_id < 0 || !s->name || s->is_cmethod || c->classes[s->class_id].nsub_root <= 0) continue;
      int par = c->classes[s->class_id].parent;
      if (par >= 0 && call_target(c, id, par, s->name, CT_METHODS | CT_REACH, NULL) >= 0) continue;
      int pnd = s->def_node >= 0 ? nt_ref(ntw, s->def_node, "parameters") : -1, nkw = 0;
      if (pnd >= 0) (void)nt_arr(ntw, pnd, "keywords", &nkw);
      if (s->kwrest_idx >= 0 || nkw > 0 || s->blk_param || s->nparams > 64) continue;
      int ids[64], rd = -1;
      for (int i = 0; i < s->nparams; i++) {
        int rv = nt_new_node(ntw, "LocalVariableReadNode");
        nt_node_set_str(ntw, rv, "name", s->pnames[i]);
        nt_node_set_int(ntw, rv, "depth", 0);
        ids[i] = rv;
        if (i == s->rest_idx) {
          ids[i] = nt_new_node(ntw, "SplatNode");
          nt_node_set_ref(ntw, ids[i], "expression", rv);
          rd = rv;
        }
      }
      int an = nt_new_node(ntw, "ArgumentsNode");
      comp_grow_node_arrays(c);
      for (int i = 0; i < s->nparams; i++) c->nscope[ids[i]] = c->nscope[id];
      if (rd >= 0) c->nscope[rd] = c->nscope[id];
      c->nscope[an] = c->nscope[id];
      nt_node_set_arr(ntw, an, "arguments", ids, s->nparams);
      nt_node_set_type(ntw, id, "SuperNode");
      nt_node_set_ref(ntw, id, "arguments", an);
    }
  }
  /* A `class << self; attr_accessor :x` is a method of the singleton class,
     and a subclass's singleton class inherits it: the accessor answers
     through the subclass, on the subclass's own slot (nil until assigned),
     and a class method the subclass inherits reads that slot bare. Each
     descendant gets the ancestor's names as its own (the adders skip a name
     the class already declares, so an override keeps its own); the storage
     is declared per (class, name), so every class has one. A class method
     the subclass runs -- its own, or one inherited from any ancestor --
     naming `@x` reads the subclass's class-level ivar, so the inherited
     accessor shares that slot (sg_civ), as the declaring class's own does. */
  for (int i = 0; i < c->nclasses; i++) {
    for (int k = c->classes[i].parent, guard = 0; k >= 0 && guard < 256; k = c->classes[k].parent, guard++) {
      ClassInfo *pc = &c->classes[k];
      for (int j = 0; j < pc->nsg_readers + pc->nsg_writers; j++) {
        int is_w = j >= pc->nsg_readers;
        const char *base = is_w ? pc->sg_writers[j - pc->nsg_readers] : pc->sg_readers[j];
        int own = is_w ? comp_is_sg_writer(&c->classes[i], base)
                       : comp_is_sg_reader(&c->classes[i], base);
        if (!is_w) comp_add_sg_reader(&c->classes[i], base);
        else comp_add_sg_writer(&c->classes[i], base);
        if (!own) comp_add_sg_inh(&c->classes[i], base);
        if (comp_is_sg_civ(&c->classes[i], base)) continue;
        char ivname[256];
        snprintf(ivname, sizeof ivname, "@%s", base);
        /* the subclass's own body assigning `@x` sets what the inherited
           reader answers through it */
        if (body_assigns_civ(c, i, ivname)) { comp_add_sg_civ(&c->classes[i], base); continue; }
        for (int a = i, g2 = 0; a >= 0 && g2 < 256; a = c->classes[a].parent, g2++) {
          if (cmethod_names_ivar(c, a, ivname)) { comp_add_sg_civ(&c->classes[i], base); break; }
          if (a == c->classes[a].parent) break;
        }
      }
      if (k == c->classes[k].parent) break;
    }
  }
  resolve_inherited_aliases(c);
  mark_anon_superclass_reflection(c);
}

/* The site classes of the Class.new and Module.new calls evaluated more than
   once (desugar_class_new_blocks, class_new_anonymous 3): each evaluation
   makes a class of its own, a record at run time with the site class's code
   and layout, where nothing in the site class's chain lays its instances out
   as a builtin or a builder does. A chain that reaches an exception, a
   Struct or Data class, an Array, Hash, String or Time subclass, or a native
   or extension class keeps the one class the site makes, and so does a body
   that runs more than declarations (body_only_declares), the hooks the
   record fires there and the included hooks inlined into it among them: it
   runs once, with the site class as self. A site whose superclass chain has
   an `inherited` the program defines is one: the record fires it in the
   body (lr_fire_inherited), and the site keeps its one class.
   Where such a site has a block, or a block the desugar gave one class
   repeats (class_new_static_repeat: a builtin superclass, a constant's
   class), every evaluation answers that one class, so
   the program does not answer class identity per evaluation
   (Compiler.rt_identity_per_eval), and its calls with a superclass written
   and no block are no run-time sites (cplan_rt_site), refused as before
   they made classes: the program they kept from compiling would otherwise
   show the block site's one class. */
void register_rt_sites(Compiler *c) {
  ANameHash defnames = {0};
  int named = 0, per_eval = 1;
  for (int i = 0; i < c->nclasses; i++) {
    int def = c->classes[i].def_node, bare = nt_int(c->nt, def, "rt_bare", 0);
    int rec = c->classes[i].is_struct || c->classes[i].is_data ? class_def_record(c->nt, def) : -1;
    if (nt_int(c->nt, def, "class_new_static_repeat", 0) || (rec >= 0 && nt_int(c->nt, rec, "class_new_static_repeat", 0)))
      per_eval = 0;
    if (nt_int(c->nt, def, "class_new_anonymous", 0) != 3) continue;
    if (!named) { program_def_names(c->nt, &defnames); named = 1; }
    int ok = !class_inherits_builtin_exception(c, i) && body_only_declares(c->nt, class_def_body(c->nt, def), &defnames);
    for (int k = i, g = 0; ok && k >= 0 && g < 256; k = c->classes[k].parent, g++) {
      const ClassInfo *a = &c->classes[k];
      ok = !a->is_struct && !a->is_data && !a->is_anon_struct && !a->ary_root && !a->ary_hash && !a->ary_str &&
           !a->ary_time && !a->c_struct && !a->is_native_class && !a->nsub_root && !a->cext_layout;
      if (k == a->parent) break;
    }
    if (ok) c->classes[i].rt_site = bare ? RT_SITE_BARE : RT_SITE_OWN;
    else if (!bare) per_eval = 0;
  }
  c->rt_identity_per_eval = per_eval;
  for (int i = 0; i < c->nclasses; i++) {
    if (!cplan_rt_site(c, i)) continue;
    c->has_rt_classes = 1;
    for (int k = i, g = 0; k >= 0 && g < 256 && !(k != i && c->classes[k].rt_family); k = c->classes[k].parent, g++) {
      c->classes[k].rt_family = 1;
      if (k == c->classes[k].parent) break;
    }
  }
  anh_free(&defnames);
}

/* Does class p define method od before node `at` -- a class method for a
   singleton alias (sg), an instance method otherwise? */
static int inherited_alias_def_before(Compiler *c, int p, const char *od, int at, int sg) {
  for (int si = 1; si < c->nscopes; si++) {
    Scope *sc = &c->scopes[si];
    if (sc->class_id == p && !sc->is_cmethod == !sg && sc->name && sp_streq(sc->name, od) &&
        sc->def_node >= 0 && prog_cmp_run(c, sc->def_node, at, at, "the alias reading") < 0) return 1;
  }
  return 0;
}

/* Does the load record place the original an alias names, a version of it at
   the alias's point? Where it does not (a define_method whose name is
   computed), nothing says which body the alias took. */
static int alias_original_placed(Compiler *c, int ci, int a) {
  ClassInfo *cls = &c->classes[ci];
  const LrDef *d = NULL;
  LoadPoint p = elab_point_of(c, cls->alias_node[a]);
  return p.region >= 0 && elab_method_at(c, ci, cls->alias_old[a], cls->alias_sg && cls->alias_sg[a], p, &d) == ELAB_YES &&
         d && !d->may && !d->unplaced;
}

/* An ancestor's method an alias took is the body in effect where the alias
   appears; one of the ancestors up to the owner `p` that defines the name
   again after it would take its place here, where CRuby keeps the earlier
   body, so that is refused. This is the alias bound by name whose original
   the record does not place (a define_method whose name is computed; a
   placed one is a method of its class) */
static void inherited_alias_refuse_later_def(Compiler *c, int ci, int a, int p) {
  ClassInfo *cls = &c->classes[ci];
  int at = cls->alias_node[a];
  /* a `class << self` alias took a class method, and only another of
     those takes its place */
  int sg = cls->alias_sg && cls->alias_sg[a];
  for (int q = cls->parent; q >= 0; q = c->classes[q].parent) {
    for (int si = 1; si < c->nscopes; si++) {
      Scope *sc = &c->scopes[si];
      if (sc->class_id != q || !sc->is_cmethod != !sg || !sc->name || !sp_streq(sc->name, cls->alias_old[a]) ||
          sc->def_node < 0 || prog_cmp_run(c, sc->def_node, at, at, "the alias reading") <= 0) continue;
      char msg[512];
      snprintf(msg, sizeof msg, "%s%s%s: alias of an inherited method that %s defines again after it is not supported; "
               "see docs/limitations.md", cls->name, sg ? "." : "#", cls->alias_new[a], c->classes[q].name);
      unsupported_feature(c, at, msg);
      return;
    }
    if (q == p) return;
  }
}

/* The forwarder an alias of an inherited method becomes (the hidden alias
   `nw#inherited`, desugar_inherited_aliases) takes the visibility of the
   method it names, as an alias does, unless the body declares one for it. */
static void inherited_alias_vis(Compiler *c, int ci, int a) {
  ClassInfo *cls = &c->classes[ci];
  const char *an = cls->alias_new[a], *hash = strchr(an, '#');
  if (!hash || strcmp(hash, "#inherited") != 0 || cls->parent < 0) return;
  char nw[256];
  int nl = (int)(hash - an);
  if (nl >= (int)sizeof nw) return;
  memcpy(nw, an, (size_t)nl); nw[nl] = '\0';
  for (int i = 0; i < cls->nvis; i++) if (sp_streq(cls->vis_names[i], nw)) return;
  int vis = comp_method_vis_in_chain(c, cls->parent, cls->alias_old[a]);
  if (vis != SP_VIS_PUBLIC) { comp_method_vis_set(cls, nw, vis); comp_class_shape_changed(); }
}

/* An alias of a method this class only INHERITS names the ancestor's body: a
   redefinition later in the same class, by a def or by another alias, must
   not capture it. Record where the lookup resumes, now that superclasses are
   wired (they are not at the point the alias itself is registered). The
   same-class case -- a definition earlier in this very body -- is already
   handled by renaming that definition. */
void resolve_inherited_aliases(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cls = &c->classes[ci];
    if (c->classes[ci].parent < 0) continue;
    for (int a = 0; a < cls->naliases; a++) {
      if (!cls->alias_node || cls->alias_node[a] < 0) continue;
      const char *od = cls->alias_old[a];
      int sg = cls->alias_sg && cls->alias_sg[a];
      int later = 0, own = 0;
      for (int si = 1; si < c->nscopes; si++) {
        Scope *sc = &c->scopes[si];
        if (sc->class_id != ci || !sc->is_cmethod != !sg || !sc->name || !sp_streq(sc->name, od)) continue;
        if (sc->def_node >= 0 && prog_cmp_run(c, sc->def_node, cls->alias_node[a], cls->alias_node[a], "the alias reading") < 0) { own = 1; break; }
        later = 1;
      }
      for (int b = 0; !own && !later && b < cls->naliases; b++)
        if (b != a && cls->alias_node[b] >= 0 && !(cls->alias_sg && cls->alias_sg[b]) == !sg &&
            sp_streq(cls->alias_new[b], od) &&
            prog_cmp_run(c, cls->alias_node[b], cls->alias_node[a], cls->alias_node[a], "the alias reading") > 0) later = 1;
      if (own) continue;
      inherited_alias_vis(c, ci, a);
      /* Not only where the class redefines the name after the alias: the
         body the alias took is the ancestor's defined before it, whatever a
         subclass overrides the name with. The table holds `class << self`
         aliases too: an ancestor's class method is the body such an alias
         took. */
      for (int p = c->classes[ci].parent; p >= 0; p = c->classes[p].parent) {
        int before = inherited_alias_def_before(c, p, od, cls->alias_node[a], cls->alias_sg && cls->alias_sg[a]);
        if (!before && !(later && comp_method_in_class(c, p, od) >= 0) && comp_cmethod_in_class(c, p, od) < 0)
          continue;
        if (cls->alias_cls[a] != p) { cls->alias_cls[a] = p; comp_class_shape_changed(); }
        if (before && !alias_original_placed(c, ci, a)) inherited_alias_refuse_later_def(c, ci, a, p);
        break;
      }
    }
  }
  mtab_leave(c);
}

/* True if the method scope's body contains a `super` (an explicit-arg SuperNode
   or a bare ForwardingSuperNode). */
/* The super nodes of the table (sbs_*), found once and extended by the
   nodes appended since: the question is asked for every class method a
   pass meets, and each ask read every node of the program. A node's scope
   is read at the ask (nscope), so a node moved to another scope answers
   for that one. SP_SBS_CHECK reads every node as well and stops on a
   disagreement. */
static const NodeTable *sbs_nt;
static int sbs_scanned, *sbs_ids, sbs_n, sbs_cap;
static int scope_body_has_super(Compiler *c, int scope_idx) {
  const NodeTable *nt = c->nt;
  if (sbs_nt != nt || sbs_scanned > nt->count) { sbs_nt = nt; sbs_scanned = 0; sbs_n = 0; }
  for (; sbs_scanned < nt->count; sbs_scanned++) {
    NodeKind k = nt_kind(nt, sbs_scanned);
    if (!nt_is_super_kind(k)) continue;
    SP_VEC_ENSURE(sbs_ids, sbs_cap, sbs_n + 1, 64);
    sbs_ids[sbs_n++] = sbs_scanned;
  }
  int ans = 0;
  for (int i = 0; i < sbs_n && !ans; i++) {
    int id = sbs_ids[i];
    NodeKind k = nt_kind(nt, id);
    if (c->nscope[id] == scope_idx && (nt_is_super_kind(k))) ans = 1;
  }
#ifdef SP_SBS_CHECK
  int full = 0;
  for (int id = 0; id < nt->count && !full; id++) {
    if (c->nscope[id] != scope_idx) continue;
    NodeKind k = nt_kind(nt, id);
    if (nt_is_super_kind(k)) full = 1;
  }
  if (full != ans) { fprintf(stderr, "spinel: SP_SBS_CHECK: scope %d: %d, the scan %d\n", scope_idx, ans, full); abort(); }
#endif
  return ans;
}

/* Does something reach the super of method scope mi, cls's method of
   name: a super in its body, or the entry of cls's open history of the
   name (call_plan.c, ver_named_kind), whose else arm, run before any
   version has, is super when it reaches a method (elab_history_absent:
   no version of it surely ran)? The include path keeps the module method
   that would be that super target only then. */
static int inc_super_reached(Compiler *c, int mi, int cls, const char *name) {
  return scope_body_has_super(c, mi) || elab_history_absent(c, cls, 0, name);
}
/* Does the program reach module method ms behind class ci's own method
   own of its name (on the class side when sg): a super in own's body, or
   a call that meets the module's version before own replaces it
   (elab_version_called: the call plan maps that version to the copy)? An
   include or an extend keeps the copy, under a hidden name, behind own
   in the class's chain only then. */
static int mixin_reached_behind_own(Compiler *c, int ci, int sg, int own, int ms) {
  /* (on the class side, an alias that captures the version reaches it as
     well, elab_version_met: `alias n m` in a subclass's singleton, whose
     copy's super starts from the extend's copy) */
  if (sg) return scope_body_has_super(c, own) || elab_version_met(c, ci, sg, c->scopes[ms].name, c->scopes[ms].def_node);
  return scope_body_has_super(c, own) || elab_version_called(c, ci, sg, c->scopes[ms].name, c->scopes[ms].def_node);
}

/* Give a copied method its own default values: clone each one and walk it
   into the copy. Shared, a default reading an earlier parameter
   (`def m(p1 = 51, p2 = p1)`) was typed against the source method's
   parameter, an Integer nothing widens, while the copy's took the values its
   own callers pass; the default then boxed an sp_RbVal as an sp_int and the
   C compiler refused it. Returns 1 when it cloned any. */
int scope_own_defaults(Compiler *c, int di) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0;
  for (int p = 0; p < c->scopes[di].nparams; p++) {
    int od = c->scopes[di].pdefault ? c->scopes[di].pdefault[p] : -1;
    if (od < 0) continue;
    int nd = nt_clone_subtree(nt, od);
    if (nd < 0) continue;
    comp_grow_node_arrays(c);
    c->scopes[di].pdefault[p] = nd;
    walk_scope(c, nd, di, c->scopes[di].class_id);
    any = 1;
  }
  return any;
}

static void intern_scope_ivars(Compiler *c, int ms, int ci) {
  const NodeTable *nt = c->nt;
  const unsigned char *rb = ie_rebound_marks(c);   /* (as register_locals) */
  for (int id2 = 0; id2 < nt->count; id2++) {
    if (c->nscope[id2] != ms) continue;
    NodeKind bk = nt_kind(nt, id2);
    if (bk == NK_NONE) continue;
    if (bk == NK_InstanceVariableWriteNode ||
        bk == NK_InstanceVariableReadNode ||
        bk == NK_InstanceVariableOperatorWriteNode ||
        bk == NK_InstanceVariableOrWriteNode) {
      const char *ivnm = nt_str(nt, id2, "name");
      if (ivnm && !(id2 < c->ie_map.cap && (rb[id2] & IE_RB_OWN)))
        comp_ivar_intern(&c->classes[ci], ivnm, c->scopes[ms].is_cmethod ? IVS_CLASS : IVS_INST);
    }
  }
}

/* Process include calls in a single class body, creating scope copies for each
   included module method. We copy (not mutate) so multiple classes can include
   the same module independently. */
/* Does module `mod` alias its method `m` (`alias_method :a, :m`)? */
static int module_aliases_name(const ClassInfo *mod, const char *m) {
  for (int a = 0; a < mod->naliases; a++)
    if (sp_streq(mod->alias_old[a], m)) return 1;
  return 0;
}

/* Does class cls alias its instance method m? Then an include keeps a copy
   of the module's m under a shadow name where the class defines m too: the
   alias may name the module's (settle_mixin_aliases). With from, only an
   alias at or after that point counts: one before it names what stood there,
   and a copy the include made later would change that (the include's own
   refusal asks the record). */
static int class_aliases_name(Compiler *c, const ClassInfo *cls, const char *m, const LoadPoint *from) {
  for (int a = 0; a < cls->naliases; a++) {
    if ((cls->alias_sg && cls->alias_sg[a]) || !sp_streq(cls->alias_old[a], m)) continue;
    if (!from || cls->alias_node[a] < 0 || elab_cmp(elab_point_of(c, cls->alias_node[a]), *from) != PROG_BEFORE) return 1;
  }
  return 0;
}

/* The method module `mod` defines that its alias `m` names at last: through
   its aliases of aliases (`alias_method :z, :y` after `alias_method :y, :x`
   names x), or `m` itself */
static const char *module_alias_root(const ClassInfo *mod, const char *m) {
  for (int hops = 0; hops < mod->naliases; hops++) {
    int a = 0;
    while (a < mod->naliases && !(!(mod->alias_sg && mod->alias_sg[a]) &&
                                  sp_streq(mod->alias_new[a], m) && !sp_streq(mod->alias_old[a], m))) a++;
    if (a == mod->naliases) break;
    m = mod->alias_old[a];
  }
  return m;
}

/* The copy in class ci of module mod's method `m` under a shadow name
   (`__inc <n> m`), which an alias the module makes of m names when the
   class overrides m, or NULL */
static const char *include_shadow_copy(Compiler *c, int ci, int mod, const char *m) {
  int src = comp_method_in_class(c, mod, m);
  if (src < 0) return NULL;
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->class_id == ci && !sc->is_cmethod && (sc->shadow == SHADOW_INC || (sc->shadow && !sc->mixin_guarded && sc->is_include_copy)) &&
        sc->def_node == c->scopes[src].def_node && sp_streq(sc->shadow_user, m)) {
      { sc->reachable = 1; comp_touch_scope(sc->idx); }
      return sc->name;
    }
  }
  return NULL;
}

/* Does class ci's own table carry a visibility for name? */
static int class_declares_vis(const ClassInfo *ci, const char *name) {
  for (int i = 0; i < ci->nvis; i++)
    if (sp_streq(ci->vis_names[i], name)) return 1;
  return 0;
}

static int prepend_cell(Compiler *c, int *cell);
static void prepend_copy_name(Compiler *c, int mi);
/* The method a later include's copy of `name` stands in front of, when
   the class answered `name` with nothing of its own before the include:
   a hidden `def <shadow>(<the copy's parameters>) = super` in class ci,
   at like's place (the module method's def), so that until the include has
   run a call reaches what the class's superclass answers, or raises
   NoMethodError, as in CRuby. It takes the parameters of the method it
   stands in front of (the superclass's; with none of the program's there,
   the builtin's that answers, as CRuby lists them, disp_builtin_params;
   else the module method's), so the guard entry keeps that arity, as a
   later prepend's does: a call that passes them by position reaches it as
   it reached the method. The entry's else arm calls it by its hidden name. */
static int mixin_method_behind(Compiler *c, int ci, const char *name, int like, int builtin_arity) {
  NodeTable *nt = (NodeTable *)c->nt;
  char shadow[320];
  comp_shadow_name(c, ci, name, shadow, sizeof shadow);
  int line = (int)nt_int(nt, like, "node_line", 0);
  int call, def;
  if (builtin_arity >= 0) {
    def = disp_string_reader_def(nt, -1, name, builtin_arity, &call);
  }
  else {
    call = nt_new_node(nt, "ForwardingSuperNode");
    /* (the super stands for the program's own call of the name, which the guard entry's else arm hands on: a
       builtin no route takes raises its gap there, as the call would, an_written_call) */
    nt_node_set_int(nt, call, "stands_written", 1);
    /* Forward the parent's parameters, even when the prepended method
       accepts a different number of arguments. */
    int pc = c->classes[ci].parent;
    int sm = pc >= 0 ? call_target(c, -1, pc, name, 0, NULL) : -1, self = 0;
    const char *root = sm < 0 ? comp_super_builtin_root(c, ci, &self) : NULL, *bo = root ? builtin_super_owner(root, name, self) : NULL;
    int bp = bo ? disp_builtin_params(nt, bo, name) : -2;
    /* (BasicObject#initialize, which the facts do not list, takes no arguments: `new` with the module's is the
       ArgumentError it raises, and `new` with none runs it) */
    if (bp == -2 && bo && sp_streq(bo, "BasicObject") && sp_streq(name, "initialize")) bp = -1;
    int lp = nt_ref(nt, sm >= 0 ? c->scopes[sm].def_node : like, "parameters");
    /* (a send's re-sends a name of the send family itself: the run-time-name send its super is lists none) */
    def = disp_def_build(nt, like, name, 0, 0, 0, NULL, 0, bp >= 0 && is_send_family(name) ? disp_send_behind_body(nt, call) : call);
    nt_node_set_int(nt, def, "behind_super", call + 1);
    nt_node_set_ref(nt, def, "parameters", bp != -2 ? bp : lp >= 0 ? nt_clone_subtree(nt, lp) : -1);
  }
  nt_node_set_int(nt, call, "node_line", line);
  nt_node_set_int(nt, nt_ref(nt, def, "body"), "node_line", line);
  int e = c->nscopes;
  comp_grow_node_arrays(c);
  walk_scope(c, def, c->nscope[like], ci);
  if (e >= c->nscopes) return -1;
  free(c->scopes[e].name);
  c->scopes[e].name = sp_xstrdup(shadow);
  comp_touch_scope_shape(c, c->scopes[e].idx);
  comp_scope_set_shadow(c, e, SHADOW_PREP, name);
  { c->scopes[e].class_id = ci; comp_touch_scope_shape(c, c->scopes[e].idx); }
  { c->scopes[e].reachable = 1; comp_touch_scope(c->scopes[e].idx); }
  c->scopes[e].super_behind = builtin_arity < 0;
  c->scopes[e].unwritten = 1;
  c->an.inc_did_clone = 1;
  return e;
}

/* The name in class ci of the copy of src, a hidden copy a module holds:
   one of ci's own hidden names of the same kind, as the module's spelling
   may be taken there */
static void mixin_shadow_name(Compiler *c, int ci, const Scope *src, char *out, size_t size) {
  if (src->shadow == SHADOW_PREP) comp_shadow_name(c, ci, src->shadow_user, out, size);
  else snprintf(out, size, "__inc %d %s", c->classes[ci].prep_shadow_count++, src->shadow_user);
}

/* The copy class ci already holds of src, a hidden copy a module holds,
   from a mixin of the same kind (LR_INCLUDE, LR_PREPEND, LR_EXTEND) of the
   snap scopes before this one: a module mixed in before brought the same
   method, which the ancestors hold once, so the module's chain reaches
   that copy (include_chain_copy keeps the class's chain then). -1 when
   there is none. */
static int mixin_copy_held(Compiler *c, int ci, const Scope *src, int snap, LrMixKind kind) {
  for (int s = 0; s < snap; s++) {
    const Scope *k = &c->scopes[s];
    if (k->class_id != ci || k->def_node != src->def_node) continue;
    int same = kind == LR_EXTEND ? k->is_extend_copy && k->is_cmethod
             : kind == LR_PREPEND ? k->is_prepend_copy && !k->is_cmethod
             : k->is_include_copy && !k->is_prepend_copy && !k->is_cmethod;
    if (same) return s;
  }
  return -1;
}

/* Does module m bring module mod with it: m is mod, or mod is among the
   modules m includes, at any depth? seen marks the modules asked already,
   so a lattice of includes is walked once. */
static int mixin_brings(Compiler *c, int m, int mod, char *seen) {
  if (m < 0 || m >= c->nclasses || seen[m]) return 0;
  if (m == mod) return 1;
  seen[m] = 1;
  const ClassInfo *k = &c->classes[m];
  for (int i = 0; i < k->nincluded_mods; i++)
    if (mixin_brings(c, k->included_mods[i], mod, seen)) return 1;
  return 0;
}

/* Is module mod among the ancestors an include (kind LR_INCLUDE), a
   prepend (LR_PREPEND) or an extend (LR_EXTEND) of it into class ci would
   add it to, through the n mixins of that kind mods[] that came before:
   one of them is mod or brings it? CRuby leaves the ancestors as they are
   then. An include also looks at the class's prepends and at what its
   superclasses mix in; a prepend does not look at its includes, as a
   module included before is listed again behind the class. */
static int mixin_already_brought(Compiler *c, int ci, int mod, LrMixKind kind, const int *mods, int n, const Scope *method, int stmt) {
  char *seen = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  int brought = 0;
  for (int m = 0; m < n && !brought; m++) brought = mixin_brings(c, mods[m], mod, seen);
  /* (an include also looks at the class's prepends, and at what its
     superclasses mix in) */
  for (int k = ci; kind == LR_INCLUDE && k >= 0 && !brought; k = c->classes[k].parent) {
    const ClassInfo *cls = &c->classes[k];
    for (int m = 0; k != ci && m < cls->nincluded_mods && !brought; m++)
      brought = mixin_brings(c, cls->included_mods[m], mod, seen);
    for (int m = 0; m < cls->nprepended_mods && !brought; m++)
      brought = mixin_brings(c, cls->prepended_mods[m], mod, seen);
  }
  free(seen);
  /* A method of the module (an include at statement stmt asks it of each): the module is among Object's
     ancestors there, the class's chain reaches Object (no blank slate, whose chain stops at BasicObject), and it
     answers the method's name at that point with another definition than the module's (a superclass's, another
     module's in front, a top-level def already run): the include adds nothing for it, as for a module among the
     ancestors */
  if (!brought && method && kind == LR_INCLUDE && stmt >= 0 && !comp_class_is_module(c, &c->classes[ci]) &&
      ci != comp_core_class(c, CORE_OBJECT) && !class_is_blank_slate(c, ci) && method->name) {
    LoadPoint at = elab_point_of(c, stmt);
    const LrDef *d = NULL;
    const char *nm = comp_scope_user_name(method);
    /* (an alias the module makes, or the class makes of the name, goes with its original: the alias's copy reads
       the original's by name in the class, so the original keeps its copy) */
    brought = !module_aliases_name(&c->classes[mod], nm) && sp_streq(module_alias_root(&c->classes[mod], nm), nm) &&
              !class_aliases_name(c, &c->classes[ci], nm, &at) &&
              elab_mixed_at(c, comp_core_class(c, CORE_OBJECT), 0, mod, at) == ELAB_YES &&
              elab_method_at(c, ci, nm, 0, at, &d) == ELAB_YES && d && d->node != method->def_node;
  }
  return brought;
}

/* The module whose own method src copies (a hidden copy's inner module:
   the one that defines it, however many includes deep); -1 when none.
   Found once per copy (Scope.def_module_ci). */
static int mixin_def_module(Compiler *c, Scope *src) {
  for (int s = 0; s < c->nscopes && !src->def_module_ci; s++) {
    const Scope *k = &c->scopes[s];
    if (k->def_node == src->def_node && !k->is_include_copy && !k->is_extend_copy && !k->shadow && k->class_id >= 0 &&
        comp_class_is_module(c, &c->classes[k->class_id]))
      src->def_module_ci = k->class_id + 1;
  }
  if (!src->def_module_ci) src->def_module_ci = -1;
  return src->def_module_ci > 0 ? src->def_module_ci - 1 : -1;
}

/* The method class ci's chain (cm: of its class methods, keyed
   "self.<name>") reaches from `name` at its end, or `stop` once it gets
   there */
static const char *mixin_chain_end(Compiler *c, int ci, int cm, const char *name, const char *stop) {
  char key[320];
  const char *next;
  for (int hops = 0; hops < c->classes[ci].nprep_chain && !(stop && sp_streq(name, stop)); hops++, name = next) {
    snprintf(key, sizeof key, "%s%s", cm ? "self." : "", name);
    if (!(next = comp_prep_chain_target(c, ci, key))) break;
  }
  return name;
}

/* The module's chain (what a super in one of its methods reaches among the
   module's own copies: a module it includes, one it prepends), carried into
   class ci by the copies an include, prepend or extend (cm: ci's class
   methods) made: made[s] is 1 + the copy of the module's scope s, of the
   snap scopes before it. `super` in the copy of M#m then reaches the copy
   of what M's m reached, the module M includes, as CRuby's ancestors put it
   after M. Where ci's chain already sends the copy on (to a module mixed in
   before, behind M, or the class's own method behind a prepend), the
   module's chain goes first and the end of it reaches that, unless what M's
   m reached is behind that already: a module mixed in before brings the
   same one, which the ancestors hold once, behind it. */
static void include_chain_copy(Compiler *c, int ci, int mod_id, const int *made, int snap, int cm) {
  ClassInfo *mod = &c->classes[mod_id];
  for (int k = 0; k < mod->nprep_chain; k++) {
    int sf = -1, st = -1;
    for (int s = 0; s < snap && (sf < 0 || st < 0); s++) {
      const Scope *sc = &c->scopes[s];
      if (sc->class_id != mod_id || sc->is_cmethod || !sc->name || !made[s]) continue;
      if (sp_streq(sc->name, mod->prep_from[k])) sf = s;
      if (sp_streq(sc->name, mod->prep_to[k])) st = s;
    }
    if (sf < 0 || st < 0) continue;
    char from[320], key[320];
    const char *to = c->scopes[made[st] - 1].name;
    snprintf(from, sizeof from, "%s%s", cm ? "self." : "", c->scopes[made[sf] - 1].name);
    ClassInfo *cls = &c->classes[ci];
    int q = 0;
    while (q < cls->nprep_chain && !sp_streq(cls->prep_from[q], from)) q++;
    if (q == cls->nprep_chain) { comp_prep_chain_add(cls, from, to); continue; }
    const char *old = cls->prep_to[q];
    if (sp_streq(mixin_chain_end(c, ci, cm, old, to), to)) continue;
    const char *end = mixin_chain_end(c, ci, cm, to, NULL);
    snprintf(key, sizeof key, "%s%s", cm ? "self." : "", end);
    if (!sp_streq(end, old)) comp_prep_chain_add(cls, key, old);
    free(cls->prep_to[q]);
    cls->prep_to[q] = sp_xstrdup(to);
  }
}

/* The copy class ci holds, from this include (made, of the snap scopes
   before it), of an earlier version of module mod_id's method ms: a def
   of the same name and side the module made before (a reopening's, or
   one more in the same body), -1 for none. CRuby's module holds one
   method of the name at a time, so a later version is a version of that
   copy, under its name: the record orders them (elab_mark_versions,
   ct_def_version), and the super of each reaches past the module. */
static int mixin_inst_side(const Scope *k) { return !k->is_cmethod || k->is_module_function; }
static int mixin_prev_version(Compiler *c, int mod_id, int ms, const int *made) {
  const Scope *src = &c->scopes[ms];
  for (int s = ms - 1; s >= 0; s--) {
    const Scope *k = &c->scopes[s];
    /* (a module function's instance side and an instance def of the name
       are one history, whichever came first: a later one is a version of
       the earlier, whose super reaches past the module as each version's
       does; a class method that is no module function is not on it) */
    int same = mixin_inst_side(k) == mixin_inst_side(src) && (k->is_cmethod == src->is_cmethod || k->is_module_function || src->is_module_function);
    if (k->class_id != mod_id || k->shadow || !same || !k->name || !sp_streq(k->name, src->name)) continue;
    /* (a form of the other side the include left out, a guarded one's:
       the version before it is the one this follows) */
    if (!made[s] && k->is_module_function != src->is_module_function) continue;
    return made[s] ? made[s] - 1 : -1;
  }
  return -1;
}
/* Does a super reach any version of module mod_id's method `name`
   (inc_super_reached)? The include keeps what the module stands in
   front of when one does. */
static int mixin_versions_super_reached(Compiler *c, int mod_id, const char *name) {
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *k = &c->scopes[s];
    if (k->class_id == mod_id && !k->shadow && mixin_inst_side(k) && k->name && sp_streq(k->name, name) && inc_super_reached(c, s, mod_id, name)) return 1;
  }
  return 0;
}
/* A later mixin's copy takes the name `own` stands under in class ci:
   `own` goes to the hidden name `shadow` (Scope.shadow `kind`, standing
   for `user`), and where it is a mixin's copy, so do the copies of its
   module's other versions of the name that mixin made, which are versions
   of it (mixin_prev_version): the copies of the same module, side, kind
   and guard under the copy's own name. A hidden copy the earlier module
   brought keeps its own name, which the earlier copy's super calls.
   `keep` 0: nothing reaches the renamed copies now, but, with `met`, one
   a call meets the version of before the later mixin runs
   (elab_version_met). */
static void mixin_copies_rename(Compiler *c, int ci, int own, const char *shadow, int kind, const char *user, int keep, int met) {
  const Scope *o = &c->scopes[own];
  int om = o->origin_module_ci, og = o->mixin_guarded, ob = o->guard_behind, side = o->is_cmethod;
  int inc = o->is_include_copy, ext = o->is_extend_copy;
  char oname[256];
  snprintf(oname, sizeof oname, "%s", o->name);
  for (int v = 0; v < c->nscopes; v++) {
    Scope *k = &c->scopes[v];
    if (v != own && (!(inc || ext) || k->class_id != ci || k->is_cmethod != side || k->entry || k->is_include_copy != inc ||
                     k->is_extend_copy != ext || k->origin_module_ci != om || k->mixin_guarded != og ||
                     k->guard_behind != ob || !k->name || !sp_streq(k->name, oname))) continue;
    free(k->name);
    k->name = sp_xstrdup(shadow);
    comp_scope_set_shadow(c, v, kind, user);
    k = &c->scopes[v];
    if (!keep && !(met && elab_version_met(c, ci, k->is_cmethod, user, k->def_node))) { k->reachable = 0; comp_touch_scope(k->idx); }
  }
}

/* Does the program remove a method by a form the class's own list (ClassInfo.removes) does not hold: a remove_method or
   undef_method through send, __send__ or public_send, or with a splat or a name that is no literal? Where it does,
   no class's copy can be proved to stay behind its removal. Answered once per program. */
static int program_removes_dynamically(Compiler *c) {
  static const NodeTable *seen;
  static int answer;
  if (seen == c->nt) return answer;
  const NodeTable *nt = c->nt;
  int dyn = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || dyn) continue;
    int an = nt_ref(nt, id, "arguments"), n = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    if (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send")) {
      if (n < 1) continue;
      NodeKind k = nt_kind(nt, av[0]);
      if (k != NK_SymbolNode && k != NK_StringNode) continue;
      const char *sn = nt_str(nt, av[0], "value");
      if (!sn || sp_streq(sn, "remove_method") || sp_streq(sn, "undef_method")) dyn = 1;
    }
    else if (sp_streq(nm, "remove_method") || sp_streq(nm, "undef_method")) {
      for (int i = 0; i < n; i++) {
        NodeKind k = nt_kind(nt, av[i]);
        if (k != NK_SymbolNode && k != NK_StringNode) dyn = 1;
      }
    }
  }
  seen = nt;
  answer = dyn;
  return dyn;
}
/* May a removal of the forms program_removes_dynamically counts remove method `name` of class ci? Not one written
   in the body of another class or module with no receiver, nor one whose names are literals other than `name`. */
static int class_removed_dynamically(Compiler *c, int ci, const char *name) {
  if (!program_removes_dynamically(c)) return 0;
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  const char *cn = c->classes[ci].name, *tail = cn ? strrchr(cn, ':') : NULL;
  tail = tail ? tail + 1 : cn;
  int hit = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || hit) continue;
    int an = nt_ref(nt, id, "arguments"), n = 0, first = 0;
    const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
    if (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send")) {
      if (n < 1) continue;
      NodeKind k = nt_kind(nt, av[0]);
      if (k != NK_SymbolNode && k != NK_StringNode) continue;
      const char *sn = nt_str(nt, av[0], "value");
      if (sn && !sp_streq(sn, "remove_method") && !sp_streq(sn, "undef_method")) continue;
      first = 1;
    }
    else if (!sp_streq(nm, "remove_method") && !sp_streq(nm, "undef_method")) continue;
    else {
      int lit = 1;
      for (int i = 0; i < n; i++) {
        NodeKind k = nt_kind(nt, av[i]);
        if (k != NK_SymbolNode && k != NK_StringNode) lit = 0;
      }
      if (lit) continue;   /* (the class's own list holds it) */
    }
    /* (the names, where each is a literal) */
    int named = n > first, same = 0;
    for (int i = first; i < n; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      const char *t = k == NK_SymbolNode ? nt_str(nt, av[i], "value") : k == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (!t) named = 0;
      else if (sp_streq(t, name)) same = 1;
    }
    if (named && !same) continue;
    /* (the class, where the call has no receiver and stands in a class or module body) */
    if (nt_ref(nt, id, "receiver") < 0) {
      int q = par[id];
      while (q >= 0 && nt_kind(nt, q) != NK_ClassNode && nt_kind(nt, q) != NK_ModuleNode && nt_kind(nt, q) != NK_DefNode &&
             nt_kind(nt, q) != NK_BlockNode && nt_kind(nt, q) != NK_LambdaNode && nt_kind(nt, q) != NK_SingletonClassNode)
        q = par[q];
      if (q >= 0 && (nt_kind(nt, q) == NK_ClassNode || nt_kind(nt, q) == NK_ModuleNode)) {
        int cp = nt_ref(nt, q, "constant_path");
        const char *qn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
        if (qn && tail && !sp_streq(qn, tail)) continue;
      }
    }
    hit = 1;
  }
  return hit;
}
/* Has the mixin statement that made cell `cell` run, whenever it runs at all, before statement stmt does? */
static int mixin_cell_set_before(Compiler *c, int cell, int stmt) {
  const struct CellWrites *cw = &c->cell_writes;
  int at = cell > 0 && cell < cw->nat ? cw->at[cell] : -1;
  if (at < 0 || stmt < 0 || elab_point_may(c, at) || elab_point_partial(c, at)) return 0;
  return elab_cmp(elab_point_of(c, at), elab_point_of(c, stmt)) == PROG_BEFORE;
}
/* Copy module mod_id's instance methods into class ci, one clone per
   includer, as `include` does (process_include_body). guard: an include a
   reopening runs after the class's first body; the copy that becomes the
   class's method is then a guarded copy (Scope.mixin_guarded) of the cell
   cells[m] of m, the module whose method it copies (mod_id, or one mod_id
   brings), standing in front of what the class answered until then.
   plain: an include that may not run whose copies are not guarded
   (process_include_body): they are made as an unguarded include's were
   before the module's versions were told apart, a later version of a
   module's method a layer of its own in front of the earlier one's
   renamed copy (no version of it: mixin_prev_version), as the call before
   the include cannot be told from the call after it. */
static void include_module_methods(Compiler *c, int ci, int mod_id, int guard, int plain, int *cells, int stmt) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  const NodeTable *nt = c->nt;
  /* snapshot count before adding new scopes to avoid re-scanning them */
  int snap = c->nscopes;
  /* the copies made, by their source, for a module's own guarded copies:
     a clone of one stands in front of the clone of what it stood in front of */
  int *made = sp_xcalloc((size_t)(snap > 0 ? snap : 1), sizeof(int));
  int mod_mf = 0;   /* (the module has a module function) */
  for (int ms = 0; ms < snap && !mod_mf; ms++) mod_mf = c->scopes[ms].class_id == mod_id && c->scopes[ms].is_module_function;
  for (int ms = 0; ms < snap; ms++) {
    Scope *src = &c->scopes[ms];
    if (src->class_id != mod_id || !src->name) continue;
    /* a module function is the module's private instance method too, so
       an includer gets a copy, as of an instance method; every other
       class-level method stays module-side */
    if (src->is_cmethod && !src->is_module_function)
      continue;
    /* (a module function and an instance def of the name, either replacing
       the other, both come over, each a version of the includer's method:
       a call reaches the one that is live when it runs, the module
       function's instance side private, the def public. Not under a
       guarded include, a later body's, whose copies stand under hidden
       names behind the class's own: there the name's last form alone comes
       over, as before) */
    if (guard && !src->shadow) {
      int live = comp_self_method_in_chain(c, mod_id, src->name, NULL);
      if (live >= 0 && live != ms && (src->is_cmethod ? !c->scopes[live].is_cmethod : (mod_mf && c->scopes[live].is_module_function)))
        continue;
    }
    const char *dst_name = src->name;
    char inc_shadow[256];
    /* a hidden copy the module holds (what its own include or prepend put
       behind one of its methods, which its chain names) comes over under a
       hidden name of this class's own, as the class's spelling of the same
       name may be taken, standing in front of nothing; include_chain_copy
       carries the chain */
    /* (a module's own module function is its instance method too, in front
       of what the module includes; a top-level def is Object's own private
       method, main's singleton method is not) */
    int oc = -1, own = src->shadow ? -1 : comp_self_method_in_chain(c, ci, src->name, &oc), behind = -1;
    /* (a hidden copy the module holds stands behind the module's method of its own name: where the class defines that
       name itself and nothing reaches the module's version before the def, the class's def answers and the copies
       are never reached, as a method of the module the def overrides is not) */
    /* (...but where the module aliases it, the one such copy comes over for the alias alone, include_shadow_copy,
       unguarded: no call of the name reaches it) */
    int alias_only = 0;
    const char *un = src->name;
    int viasuper = 0;
    if (src->shadow) {
      const char *usr = comp_scope_user_name(src);
      int uoc = -1, uown = comp_self_method_in_chain(c, ci, usr, &uoc);
      /* (a name the class removes leaves the copy the answer) */
      int removed = class_removed_dynamically(c, ci, usr) || (c->classes[ci].nremoves && name_list_has(c->classes[ci].removes, c->classes[ci].nremoves, usr));
      /* (a method of the module's own of the name stands in front of the copy: the def's super reaches that method,
         whose chain holds the copy) */
      int mod_own = 0;
      for (int k = 0; k < snap && !mod_own; k++)
        mod_own = c->scopes[k].class_id == mod_id && !c->scopes[k].shadow && !c->scopes[k].is_cmethod && c->scopes[k].name &&
                  sp_streq(c->scopes[k].name, usr);
      if (!removed && uoc == ci && uown >= 0 && !c->scopes[uown].is_include_copy && !c->scopes[uown].shadow) {
        if (scope_calls_super(c, uown)) {
          /* (a def that calls super reaches the module's copy: the live copy comes behind the def as an unguarded
             include's does, and the stand-in of the guard's other arm is never reached) */
          if (src->mixin_guarded && !mod_own) { own = uown; oc = ci; un = usr; viasuper = 1; }
        }
        else if (src->mixin_guarded && !elab_history_absent(c, ci, 0, usr) && !mixin_reached_behind_own(c, ci, 0, uown, ms)) {
          if (!module_aliases_name(&c->classes[mod_id], usr)) continue;
          /* (one such copy alone: of two, which the alias names only the run tells) */
          int ng = 0;
          for (int k = 0; k < snap; k++)
            if (c->scopes[k].class_id == mod_id && c->scopes[k].shadow && c->scopes[k].mixin_guarded && !c->scopes[k].is_cmethod &&
                sp_streq(comp_scope_user_name(&c->scopes[k]), usr))
              ng++;
          alias_only = ng == 1;
        }
      }
    }
    if (oc != ci) own = -1;
    if (own < 0 && !src->shadow && ci == comp_core_class(c, CORE_OBJECT)) {
      int top = comp_method_index(c, src->name);
      if (top >= 0 && !c->scopes[top].is_cmethod) own = top;
    }
    /* (a method the class has no def of its own of, where the include adds nothing for it) */
    if ((own < 0 || c->scopes[own].is_include_copy) && !src->is_cmethod && !src->shadow && mixin_already_brought(c, ci, mod_id, LR_INCLUDE, NULL, 0, src, stmt)) {
      if (!src->is_module_function) src->is_transplanted_source = 1;
      continue;
    }
    int guarded = guard && !src->is_cmethod && !src->shadow;
    if (viasuper) guarded = 0;
    /* (a module's guarded copy under a guarded include that runs after the module's own: the include's cell is the
       later of the two, and the class's copy is guarded by it) */
    int late_inc = guard && src->shadow && mixin_cell_set_before(c, src->mixin_guarded, stmt);
    if (src->shadow) {
      /* (one the class has already, from the module mixed in before that
         brings the method: the module's chain reaches that copy, as the
         module is in the ancestors once) */
      int have = mixin_copy_held(c, ci, src, snap, LR_INCLUDE);
      if (have >= 0) { made[ms] = have + 1; continue; }
      /* (none where its inner module is among the ancestors already,
         through the class's prepends or its superclasses' mixins: CRuby's
         include skips that module, so the module's chain ends there and a
         super falls through to what the class's own super reaches) */
      if (mixin_already_brought(c, ci, mixin_def_module(c, src), LR_INCLUDE, NULL, 0, NULL, -1)) continue;
      if (!viasuper) {
        mixin_shadow_name(c, ci, src, inc_shadow, sizeof inc_shadow);
        dst_name = inc_shadow;
      }
    }
    /* an include of a module whose method the class already has from the
       same definition (reached through another module included before) is
       Ruby's no-op: the copy stands as it is */
    if (own >= 0 && c->scopes[own].is_include_copy && c->scopes[own].def_node == src->def_node) continue;
    /* a later version of a method of the module's: a version of the
       earlier one's copy, by its name, where that stands under the real
       name (mixin_prev_version) */
    int prev = src->shadow || plain ? -1 : mixin_prev_version(c, mod_id, ms, made), vguard = -1;
    /* (a module function's copy does not stand under a guarded copy's
       hidden name: its private instance side goes by its own name) */
    if (prev >= 0 && src->is_module_function && c->scopes[prev].mixin_guarded) prev = -1;
    if (prev >= 0 && c->scopes[prev].mixin_guarded && c->scopes[prev].guard_behind >= 0 &&
        sp_streq(comp_scope_user_name(&c->scopes[prev]), src->name)) {
      /* (a guarded copy's: under its hidden name, with its guard) */
      snprintf(inc_shadow, sizeof inc_shadow, "%s", c->scopes[prev].name);
      dst_name = inc_shadow;
      own = -1, guarded = 0, vguard = prev;
    }
    else if (prev >= 0 && !c->scopes[prev].shadow && sp_streq(c->scopes[prev].name, src->name)) own = -1, guarded = 0;
    else if (own >= 0 && c->scopes[own].is_include_copy) {
      /* An earlier include of another module put this name here. Ruby's MRO
         puts the LAST include first, so this module supersedes it: rename
         the earlier copy to a shadow (carrying its own super target with
         it) and let this one take the real name, with its super, if any,
         reaching the earlier copy (#3731). */
      ClassInfo *cif = &c->classes[ci];
      snprintf(inc_shadow, sizeof inc_shadow, "__inc %d %s",
               cif->prep_shadow_count++, src->name);
      /* (its chain entry goes by the name it stands under: a guarded
         copy's is its hidden one, `__prep N name`, which kept the entry
         when the copy was renamed and left its super reaching nothing) */
      const char *own_name = c->scopes[own].name;
      for (int kk = 0; kk < cif->nprep_chain; kk++)
        if (sp_streq(cif->prep_from[kk], own_name)) {
          free(cif->prep_from[kk]); cif->prep_from[kk] = sp_xstrdup(inc_shadow);
          break;
        }
      /* (with the copies of the earlier module's other versions of the
         name, which are versions of the renamed copy: mixin_prev_version;
         a plain copy's super alone, as its versions are layers) */
      int reached = plain ? inc_super_reached(c, ms, mod_id, src->name) : mixin_versions_super_reached(c, mod_id, src->name);
      /* (a guarded copy's entry runs the earlier copy until the include
         has run) */
      mixin_copies_rename(c, ci, own, inc_shadow, SHADOW_INC, src->name, reached || guarded, 0);
      src = &c->scopes[ms];
      if (reached) comp_prep_chain_add(cif, src->name, inc_shadow);
      if (guarded) behind = own;
      own = -1;
    }
    else if (guarded && own < 0) {
      behind = mixin_method_behind(c, ci, src->name, src->def_node, -1);
      src = &c->scopes[ms];   /* inc_super_behind's comp_scope_new may realloc */
    }
    /* A builtin class's own method comes before an included module's, as
       the class's own def does (`class String; include M; end` with M#size:
       "abc".size is 3): the module's copy is shadowed, unless an alias the
       module or the class makes of it names it */
    if (own < 0 && is_builtin_reopen_name(c->classes[ci].name) &&
        builtin_method_known(c->classes[ci].name, src->name) &&
        !module_aliases_name(&c->classes[mod_id], src->name) && !class_aliases_name(c, &c->classes[ci], src->name, NULL)) {
      if (!src->is_module_function) src->is_transplanted_source = 1;
      continue;
    }
    if (own >= 0) {
      /* The class overrides the module method. If the override calls super,
         the module method is the super target: copy it under a shadow name
         and chain to it so emit_super reaches it via the prepend-super path.
         A call that meets the module's version before the override's def
         runs (mixin_reached_behind_own) reaches it too, which the call plan
         maps that version to: then it is chained the same way, as the
         override's super would reach it, so it is reached wherever the
         name is (compute_reachable), as an extend's copy is. An alias the
         module makes of it reaches it too: then it is copied under a
         shadow name only, which the alias names (register_include_attrs).
         Otherwise the module method is simply shadowed -- nothing to emit. */
      int behind_own = elab_history_absent(c, ci, 0, un) || mixin_reached_behind_own(c, ci, 0, own, ms);
      if (!behind_own && !module_aliases_name(&c->classes[mod_id], un) &&
          !class_aliases_name(c, &c->classes[ci], un, NULL)) {
        if (!src->is_module_function) src->is_transplanted_source = 1;
        continue;
      }
      const char *existing = behind_own ? comp_prep_chain_target(c, ci, un) : NULL;
      /* spaces keep the shadow unwritable in Ruby source, so an explicit
         `obj.__inc_0_tag` finds nothing and raises; mc() folds them back
         to underscores, so the C symbol is unchanged (#3738) */
      snprintf(inc_shadow, sizeof inc_shadow, "__inc %d %s",
               c->classes[ci].prep_shadow_count++, un);
      /* (a guarded include's copy behind the override is guarded too: the
         override's super reaches it through its guard entry, and until the
         include has run what the super reached before it, the earlier
         include's copy or the hidden `= super`: super_guard_entry) */
      /* (so is the copy of a module's guarded copy, by the module's guard: until the module's include has run, the
         override's super reaches what it reached before it) */
      if ((guarded || viasuper) && behind_own && existing) behind = comp_method_in_class(c, ci, existing);
      else if ((guarded || viasuper) && behind_own) {
        behind = mixin_method_behind(c, ci, un, src->def_node, -1);
        src = &c->scopes[ms];
      }
      if (existing) {
        /* Another included module already supplies the super target for this
           method. A later include takes precedence (Ruby MRO: C -> Mlast ->
           ... -> Mfirst), so retarget the class's super to this module's copy
           and chain this copy to the previously included one:
           name -> new_shadow -> earlier_shadow. */
        char *prev = sp_xstrdup(existing);  /* stable copy: the slot is freed below */
        ClassInfo *cif = &c->classes[ci];
        for (int kk = 0; kk < cif->nprep_chain; kk++)
          if (sp_streq(cif->prep_from[kk], un)) {
            free(cif->prep_to[kk]);
            cif->prep_to[kk] = sp_xstrdup(inc_shadow);
            break;
          }
        comp_prep_chain_add(cif, inc_shadow, prev);
        free(prev);
      }
      else if (behind_own) {
        comp_prep_chain_add(&c->classes[ci], un, inc_shadow);
      }
      dst_name = inc_shadow;
    }
    /* Clone UNCONDITIONALLY into class ci: a shared body carries ONE node-type
       cache and ONE scope attribution across every includer, so divergent
       includer call sites produce C signature/body mismatches (#2008). */
    int dst_idx = scope_clone_method(c, ms, ci, dst_name, 0,
                                     SCM_DESUGAR_BUILTIN | SCM_MARK_INC_CLONE | SCM_COPY_REACHABLE);
    src = &c->scopes[ms];
    Scope *dst = &c->scopes[dst_idx];
    if (vguard >= 0) comp_scope_copy_shadow(c, dst_idx, vguard, NULL);
    else if (dst_name == inc_shadow) comp_scope_set_shadow(c, dst_idx, src->shadow && !viasuper ? src->shadow : SHADOW_INC, comp_scope_user_name(src));
    else comp_scope_copy_shadow(c, dst_idx, ms, NULL);
    { dst->origin_module_ci = src->class_id + 1; comp_touch_scope(dst->idx); }  /* #owner names it (#3662) */
    dst->is_include_copy = 1;
    /* ...but a module_function original keeps its module-side spelling:
       `Rt.peek` is a real call whoever also includes Rt, so the source is
       not copied AWAY, only copied FROM. */
    if (!src->is_module_function) src->is_transplanted_source = 1;
    /* the includer's copy of a module_function is private, unless the
       includer declares the name's visibility itself */
    else if (!class_declares_vis(&c->classes[ci], dst_name))
      comp_method_vis_set(&c->classes[ci], dst_name, SP_VIS_PRIVATE);
    src = &c->scopes[ms]; dst = &c->scopes[dst_idx];
    /* a copy a later include makes: a call reaches the method behind it
       until the include's statement has run (Scope.mixin_guarded), and the
       copy is named apart, as a later prepend's is, the table answering its
       guard entry by the public name; a clone of a module's own guarded copy
       keeps its cell (its behind, cloned too, is set below) */
    if (dst_name == src->name && behind >= 0) {
      int dm = mixin_def_module(c, src);
      dst->mixin_guarded = prepend_cell(c, &cells[dm >= 0 ? dm : mod_id]); dst->guard_behind = behind;
      prepend_copy_name(c, dst_idx);
      src = &c->scopes[ms]; dst = &c->scopes[dst_idx];
    }
    else if (dst_name == inc_shadow && behind >= 0) {
      int dm = mixin_def_module(c, src);
      dst->mixin_guarded = viasuper && !late_inc ? src->mixin_guarded : prepend_cell(c, &cells[dm >= 0 ? dm : mod_id]); dst->guard_behind = behind;
    }
    else if (vguard >= 0) { dst->mixin_guarded = c->scopes[vguard].mixin_guarded; dst->guard_behind = c->scopes[vguard].guard_behind; }
    else if (src->mixin_guarded && !alias_only && !viasuper) {
      int dm = mixin_def_module(c, src);
      dst->mixin_guarded = late_inc ? prepend_cell(c, &cells[dm >= 0 ? dm : mod_id]) : src->mixin_guarded; dst->guard_behind = -1 - src->guard_behind;
    }
    /* (a clone of the module's method behind its guarded copies is one too: a lookup past it finds what the class's
       own super does, guard_behind_finds_none) */
    if (src->super_behind) dst->super_behind = src->super_behind;
    made[ms] = dst_idx + 1;
    /* Scan source body for ivar accesses and register them in the
       destination class so codegen's struct layout includes them. */
    intern_scope_ivars(c, ms, ci);
  }
  /* a clone of a guarded copy stands in front of the clone of its behind */
  for (int d = snap; d < c->nscopes; d++) {
    Scope *m = &c->scopes[d];
    if (m->class_id != ci || !m->mixin_guarded || m->guard_behind >= -1) continue;
    int b = -1 - m->guard_behind;
    m->guard_behind = b >= 0 && b < snap && made[b] ? made[b] - 1 : -1;
    if (m->guard_behind < 0) m->mixin_guarded = 0;   /* (nothing to stand in front of: unguarded) */
    comp_touch_scope_shape(c, d);
  }
  include_chain_copy(c, ci, mod_id, made, snap, 0);
  free(made);
  mtab_leave(c);
}

static int module_prepend_list(Compiler *c, int mod_id, int *out, int max);
/* One module a mixin call in a class body brings: the call, the argument
   naming it (-1 for one a module it names prepends), the module's class
   (-1 for none of the program's) and the LrMixKind. */
typedef struct { int stmt, ref, mod, kind, list, conditional, body, ubranch; } BodyMix;   /* ubranch: an unplaced body's mixin under a branch of its own (LrMixin.unplaced and cond), whose cell is seeded as a body mixin's */

/* The builtin readers have an explicit fallback. Ordinary names use the
   same inherited lookup as a later prepend onto a program class. */
static int string_reader_prepend(Compiler *c, int cls, int mod) {
  if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) return 0;
  int mixins;
  elab_class_mixins(c, mod, &mixins);
  const ClassInfo *module = &c->classes[mod];
  if (mixins || module->nreaders || module->nwriters || module->naliases) return 0;
  int found = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *method = &c->scopes[s];
    if (method->class_id != mod) continue;
    const char *name = comp_scope_user_name(method);
    if (method->is_cmethod) {
      if (name && (is_module_hook_name(name) || is_hook_protocol_name(name))) return 0;
      continue;
    }
    if (!name || (!is_string_boxed_reader(name) &&
                  (is_initialize_hook_name(name) || builtin_instance_method_known(c->classes[cls].name, name)))) return 0;
    found = 1;
  }
  return found;
}
/* Master's handling of a class body's conditional include or prepend (left
   out of the body's mixin list, as if it never ran), kept for exactly the
   programs where a respond_to_missing? may answer through a singleton: one
   a singleton class defines (def obj.respond_to_missing?), or a module's
   where the program extends some object. The respond_to? split dispatches
   such a hook by the static singleton, before the extend or the def has
   run, so it cannot yet test whether the hook is live; until it can, the
   include's guarded copies would answer what CRuby does not. */
static int rtm_singleton_reach(Compiler *c) {
  int extends = an_calls_named_first(c, EXTEND_NAME) >= 0;
  for (int s = an_scopes_named_first(c, RESPOND_TO_MISSING_NAME); s >= 0; s = an_scopes_named_next(c, RESPOND_TO_MISSING_NAME, s)) {
    const Scope *m = &c->scopes[s];
    const ClassInfo *k = m->class_id >= 0 ? &c->classes[m->class_id] : NULL;
    if (!k || m->is_cmethod) continue;
    if (k->is_singleton_of || (extends && comp_class_is_module(c, k))) return 1;
  }
  return 0;
}
/* The mixins of kinds `kinds` (1 << LrMixKind) the load record holds as
   statements of body `body` of class ci, in the order the passes take
   them: statement by statement, a call's arguments the last first, `include
   A, B` as `include B` then `include A` (elab_class_mixins). An include or
   an extend of a module that prepends others brings those right after it,
   the front one last (`include M` where M prepends P acts as `include P, M`).
   *n of them; the caller frees the array. */
/* Is statement list `list` the statements of a begin of `body` (through begins and their lists alone)? */
static int par_list_in_body(Compiler *c, int list, int body) {
  const int *par = comp_parent_map(c);
  const NodeTable *nt = c->nt;
  for (int v = list, d = 0; v >= 0 && d < 32; v = par[v], d++) {
    if (v == body) return 1;
    NodeKind k = nt_kind(nt, v);
    if (k != NK_StatementsNode && k != NK_BeginNode) return 0;
  }
  return 0;
}
static BodyMix *body_mixins(Compiler *c, int ci, int body, int only_stmt, unsigned kinds, int *n) {
  int nmx = 0, nb = 0, k = 0, cap = 0, open = -1;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  const LrOpen *ob = nmx ? elab_class_bodies(c, ci, &nb) : NULL;
  if (body < 0) {
    if (nb > 0 && ob[0].body < 0) open = ob[0].node;
  } else {
    for (int b = 0; b < nb && open < 0; b++)
      if (ob[b].body == body) open = ob[b].node;
  }
  int foreign = 0;
  if (open < 0 && nmx && body >= 0 && (open = elab_foreign_mixin_open(c, ci, body, only_stmt)) >= 0) foreign = 1;
  BodyMix *v = NULL;
  int string_prepend = kinds == (1u << LR_PREPEND) && ci >= 0 && ci == comp_core_class(c, CORE_STRING);
  for (int i = only_stmt >= 0 ? elab_class_mixin_stmt_first(c, ci, only_stmt) : 0;
       i >= 0 && i < nmx;
       i = only_stmt >= 0 ? elab_class_mixin_stmt_next(c, ci, i) : i + 1) {
    if (!(kinds >> mx[i].kind & 1) || open < 0 || mx[i].open != open) continue;
    if (foreign && !nt_int(c->nt, mx[i].node, "mixin_by_record", 0)) continue;
    int mod = elab_mixin_module(c, &mx[i]), pre[64], np = 0;
    int list = body;
    if (!mx[i].applied) {
      /* (a conditional include or prepend, or a method-body extend, in the list it runs in:
         its copies are guarded by a cell set there, where it runs) */
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND &&
          !(mx[i].kind == LR_EXTEND && mx[i].body > 0)) continue;
      if (mx[i].kind != LR_EXTEND && rtm_singleton_reach(c)) continue;   /* (master's handling, where a singleton's hook may answer) */
      list = elab_conditional_mixin_list(c, &mx[i]);
      /* (in a block a method of the class's may run at a time the record does not prove: the class would lack the
         module where it ran) */
      if (list < 0 && elab_mixin_block_run(c, &mx[i]) == ELAB_MIXBLK_UNPROVED)
        unsupported_feature(c, mx[i].node, "include or prepend in a block given to a method of the class whose use of the "
                                           "block the compiler cannot follow; write it as a statement of the class body "
                                           "(see docs/limitations.md)");
      if (list < 0 || (ci == comp_core_class(c, CORE_STRING) && !(string_prepend && string_reader_prepend(c, ci, mod)))) continue;
    }
    else {
      /* (one in a begin of the body, `begin; include C; ensure; end`: the list it stands in, where its cells are
         set; String's prepends all take theirs) */
      int actual = elab_stmt_list(c, mx[i].node, NULL);
      if (actual >= 0 && (string_prepend || (body >= 0 && actual != body && par_list_in_body(c, actual, body)))) list = actual;
    }
    if (mod < 0) mod = -1;
    if (mx[i].kind != LR_PREPEND) np = module_prepend_list(c, mod, pre, 64);
    if (k + 1 + np > cap) {
      cap = (k + 1 + np) * 2;
      v = sp_xrealloc(v, sizeof *v * (size_t)cap);
    }
    v[k++] = (BodyMix){ mx[i].node, mx[i].ref, mod, mx[i].kind, list, !mx[i].applied, mx[i].body, mx[i].unplaced && mx[i].cond };
    for (int q = np - 1; q >= 0; q--) v[k++] = (BodyMix){ mx[i].node, -1, pre[q], mx[i].kind, list, !mx[i].applied, mx[i].body, mx[i].unplaced && mx[i].cond };
    /* (...and one the module prepends under a condition its body decides (`prepend P if c`): brought as a
       conditional include of P whose cell is set where the module's prepend runs, in the list it runs in) */
    if ((mx[i].kind == LR_INCLUDE || mx[i].kind == LR_PREPEND) && mx[i].applied && mod >= 0 &&
        comp_class_is_module(c, &c->classes[mod])) {
      int cnm = 0;
      const LrMixin *cm = elab_class_mixins(c, mod, &cnm);
      for (int q = 0; q < cnm; q++) {
        if (cm[q].kind != LR_PREPEND || cm[q].applied || cm[q].body > 0) continue;
        int pm = elab_mixin_module(c, &cm[q]), cl = pm >= 0 && pm != mod ? elab_conditional_mixin_list(c, &cm[q]) : -1;
        if (cl < 0) continue;
        if (k + 1 > cap) { cap = (k + 1) * 2; v = sp_xrealloc(v, sizeof *v * (size_t)cap); }
        v[k++] = (BodyMix){ cm[q].node, -1, pm, mx[i].kind, cl, 1, 0 };
      }
    }
  }
  *n = k;
  return v;
}

static void prepend_cell_write(Compiler *c, int late, int list, int after, int cell);
static int prepend_cell_write_at(Compiler *c, int late, int list, int stmt, int cell, int after);
static int prepend_cell(Compiler *c, int *cell);
static void cell_writes_defer(Compiler *c);
static void cell_writes_flush(Compiler *c);
static void prepend_cell_set(Compiler *c, int list, int after, int cell);
static int prepend_cell_set_at(Compiler *c, int list, int stmt, int cell, int after);
/* The class or module body `body` of ci, where its statement reopens it
   after its first body ran (`class Dog; end; d.speak; class Dog; include
   Loud; end`, at a file's top level or in a module's body): that
   reopening's node, or -1. The first body's mixins are the class's from
   the start; a reopening's include runs when its statement does, and an
   object made before then has the methods the class had (CRuby's call
   picks by whether the include has run), so the copies such an include
   makes are guarded copies of a cell the statement sets, as a later
   prepend's are (prepend_late_stmt), wherever the record orders the
   reopening after the first body, which is where the refusal rule asks
   (refuse_mixin_after_calls counts a call in an earlier statement's lambda
   too, though no code runs between the two bodies). *unplaced: a class's
   reopening whose order to the first body the record does not fix (one in
   a block): its include changes the class's chain at a point no guard
   sees. */
/* Does a top-level statement that runs code lie between places lo and hi?
   A module's reopening is guarded only then (include_late_stmt). Cached as a
   sorted rank list so repeated reopening checks are O(log N) instead of
   rebuilding prog_top_seq per reopening. */
static struct {
  const Compiler *c;
  const NodeTable *nt;
  unsigned ver;
  int builds, n, cap;
  int *ranks;
} g_tcr;

static int tcr_int_cmp(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}

static int top_code_runs_between(Compiler *c, int lo, int hi) {
  if (lo + 1 >= hi) return 0;
  const NodeTable *nt = c->nt;
  int builds = elab_map_builds(c);
  if (g_tcr.c != c || g_tcr.nt != nt || g_tcr.builds != builds ||
      (!c->cell_writes.defer && g_tcr.ver != nt->version)) {
    int n = 0, *st = prog_top_seq(c, &n, NULL), nr = 0;
    if (n > g_tcr.cap) {
      int cap = g_tcr.cap ? g_tcr.cap : 64;
      while (cap < n) cap *= 2;
      g_tcr.ranks = sp_xrealloc(g_tcr.ranks, sizeof(int) * (size_t)cap);
      g_tcr.cap = cap;
    }
    for (int q = 0; q < n; q++) {
      NodeKind qk = nt_kind(nt, st[q]);
      if (qk == NK_ClassNode || qk == NK_ModuleNode || qk == NK_DefNode || qk == NK_LoadNode) continue;
      int f, r;
      elab_top_place(c, st[q], &f, &r);
      if (r >= 0) g_tcr.ranks[nr++] = r;
    }
    free(st);
    if (nr > 1) qsort(g_tcr.ranks, (size_t)nr, sizeof(int), tcr_int_cmp);
    g_tcr.c = c; g_tcr.nt = nt; g_tcr.ver = nt->version; g_tcr.builds = builds; g_tcr.n = nr;
  }
  int l = 0, r = g_tcr.n;
  while (l < r) {
    int m = l + (r - l) / 2;
    if (g_tcr.ranks[m] <= lo) l = m + 1;
    else r = m;
  }
  return l < g_tcr.n && g_tcr.ranks[l] < hi;
}
/* The first of class ci's record-taken mixins (mixin_by_record) in list
   body, a frame that is none of ci's bodies, when the class's first body is
   known to run before it: that statement, from which its copies are
   guarded, as a reopening's are; -1 otherwise */
static int body_stmt_calls(const NodeTable *nt, int node);
static int foreign_late_stmt(Compiler *c, int ci, int body, int only_stmt, const LrOpen *ob, int nb, unsigned kinds) {
  if (elab_foreign_mixin_open(c, ci, body, only_stmt) < 0) return -1;
  for (int k = 0; k < nb; k++) if (ob[k].body == body) return -1;
  /* the first of them in the list (the record's list of each statement,
     elab_stmt_list: not a scan of the list, which a top level of N such
     statements made N^2). When ob[0] exists, pick the earliest matching
     statement that is not strictly ahead of ob[0] (so an earlier `include`
     in the same top-level list does not hide a later `Object.prepend`). */
  int nmx = 0, s = -1, s_last = -1, s_after = -1;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  LoadPoint p0 = nb >= 1 ? elab_point_of(c, ob[0].node) : (LoadPoint){ -1, -1 };
  for (int j = only_stmt >= 0 ? elab_class_mixin_stmt_first(c, ci, only_stmt) : 0;
       j >= 0 && j < nmx;
       j = only_stmt >= 0 ? elab_class_mixin_stmt_next(c, ci, j) : j + 1) {
    if (kinds && !((1u << mx[j].kind) & kinds)) continue;
    if (!nt_int(c->nt, mx[j].node, "mixin_by_record", 0) || elab_stmt_list(c, mx[j].node, NULL) != body) continue;
    int nd = mx[j].node;
    if (s < 0 || elab_sort_key(c, nd) < elab_sort_key(c, s)) s = nd;
    if (s_last < 0 || elab_sort_key(c, nd) > elab_sort_key(c, s_last)) s_last = nd;
    if (nb >= 1) {
      LoadPoint p1 = elab_point_of(c, nd);
      int o = elab_cmp(p0, p1);
      if (o == PROG_BEFORE || (o == PROG_UNKNOWN && p0.region >= 0 && p1.region >= 0)) {
        if (s_after < 0 || elab_sort_key(c, nd) < elab_sort_key(c, s_after)) s_after = nd;
      }
    }
  }
  if (s < 0) return -1;
  LoadPoint p1 = elab_point_of(c, s);
  /* A builtin class or module exists before the program starts even with no
     explicit `class`/`module` body (nb == 0): a placed top-level mixin
     statement takes effect where it runs. */
  if (nb < 1) return c->classes[ci].is_builtin_const && p1.region >= 0 ? s : -1;
  /* A `class << self` (or `class_eval`) inside ci's own first body ob[0]:
     late only when a statement ahead of it in ob[0] or in `body` runs a
     call (matching prepend_after_call). */
  const int *par = comp_parent_map(c);
  if (par && ob[0].body >= 0) {
    int in_ob0 = 0, ob0_stmt = -1;
    for (int p = s, prev = -1; p >= 0 && p < c->nt->count; prev = p, p = par[p]) {
      if (p == ob[0].body) { in_ob0 = 1; ob0_stmt = prev; break; }
      if (p == ob[0].node) { in_ob0 = 1; break; }
    }
    if (in_ob0) {
      int after_call = 0;
      if (ob0_stmt >= 0) {
        int obn = 0;
        const int *obb = nt_arr(c->nt, ob[0].body, "body", &obn);
        for (int i = 0; i < obn && obb[i] != ob0_stmt; i++)
          if (body_stmt_calls(c->nt, obb[i])) { after_call = 1; break; }
      }
      if (!after_call) {
        int bn = 0;
        const int *bb = nt_arr(c->nt, body, "body", &bn);
        for (int i = 0; i < bn && bb[i] != s_last; i++)
          if (body_stmt_calls(c->nt, bb[i])) { after_call = 1; break; }
      }
      if (!after_call) return -1;
      int f, rank;
      elab_top_place(c, s, &f, &rank);
      return f >= 0 ? s : -1;
    }
  }
  return s_after >= 0 ? s_after : (c->classes[ci].is_builtin_const && p1.region >= 0 ? s : -1);
}
static int include_late_stmt(Compiler *c, int ci, int body, int only_stmt, int *unplaced) {
  const NodeTable *nt = c->nt;
  int nb = 0;
  *unplaced = 0;
  if (body < 0) return -1;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  int fl = foreign_late_stmt(c, ci, body, only_stmt, ob, nb, 1u << LR_INCLUDE);
  if (fl >= 0) {
    if (nb < 1 || !comp_class_is_module(c, &c->classes[ci])) return fl;
    int f0, r0, f1, r1;
    elab_top_place(c, ob[0].node, &f0, &r0);
    elab_top_place(c, fl, &f1, &r1);
    return r0 < 0 || r1 < 0 || top_code_runs_between(c, r0, r1) ? fl : -1;
  }
  for (int k = 1; k < nb; k++) {
    int s = ob[k].node;
    if ((nt_kind(nt, s) != NK_ClassNode && nt_kind(nt, s) != NK_ModuleNode) || nt_ref(nt, s, "body") != body) continue;
    /* the guard answers unless the header is known to come first: another
       region's runs at a time the record does not fix */
    LoadPoint p0 = elab_point_of(c, ob[0].node), p1 = elab_point_of(c, s);
    int o = elab_cmp(p0, p1);
    int is_mod = comp_class_is_module(c, &c->classes[ci]);
    if (!(o == PROG_BEFORE || (o == PROG_UNKNOWN && p0.region >= 0 && p1.region >= 0))) {
      *unplaced = !is_mod && o == PROG_UNKNOWN;
      return -1;
    }
    /* (a module's reopening only where code runs between its bodies: the
       hidden method a guarded copy falls back to is not carried into the
       module's includers, so a module guarded with nothing run between
       called a function no one defined) */
    if (!is_mod) return s;
    int f0, r0, f1, r1;
    elab_top_place(c, ob[0].node, &f0, &r0);
    elab_top_place(c, s, &f1, &r1);
    /* (a place the record does not rank is guarded, as it may run anywhere) */
    return r0 < 0 || r1 < 0 || top_code_runs_between(c, r0, r1) ? s : -1;
  }
  return -1;
}
/* The statement a conditional include or prepend in class ci's body
   `body` is late from, where no reopening makes it late: the body's own
   statement, a top-level one of its file. Its copies are guarded from
   there by the cell the mixin sets where it runs (-1: none) */
static int mixin_cond_late_stmt(Compiler *c, int ci, int body) {
  int nb = 0, f, rank;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  for (int k = 0; k < nb; k++) {
    if (ob[k].body != body) continue;
    elab_top_place(c, ob[k].node, &f, &rank);
    return f >= 0 && comp_parent_map(c)[ob[k].node] == prog_root_stmts(c, f) ? ob[k].node : -1;
  }
  return -1;
}
/* Same for a method-body mixin (LrMixin.body > 0): ob[k].node works for
   nested classes too since prepend_cell_seed only reads its file via
   elab_top_place. */
static int mixin_body_late_stmt(Compiler *c, int ci, int body) {
  int nb = 0, f, rank;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  if (body < 0) {
    if (nb > 0 && ob[0].body < 0) {
      elab_top_place(c, ob[0].node, &f, &rank);
      return f >= 0 ? ob[0].node : -1;
    }
    return -1;
  }
  for (int k = 0; k < nb; k++) {
    if (ob[k].body != body) continue;
    elab_top_place(c, ob[k].node, &f, &rank);
    return f >= 0 ? ob[k].node : -1;
  }
  return -1;
}
/* Has another conditional include of mod in class ci, which the class's
   list of modules leaves out (class_note_included_mod), made guarded
   copies of mod's methods there? An include at stmt then brings nothing
   new and sets their cells where it runs, as one the list holds does. The
   copies are looked for only where the record holds such an include, and
   not where an include of another module stands between the two (the
   record's order): where that one did not run, CRuby's include at stmt
   puts mod in front of the other, which the copies behind it cannot
   answer, so stmt makes copies of its own */
static int mixin_cond_brought(Compiler *c, int ci, int mod, int stmt) {
  int nmx = 0, any = 0;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  for (int i = 0, before = 1; i < nmx; i++) {
    if (mx[i].node == stmt) before = 0;
    if (mx[i].kind != LR_INCLUDE || mx[i].node == stmt) continue;
    if (elab_mixin_module(c, &mx[i]) == mod) any |= !mx[i].applied;
    else if (before) any = 0;
  }
  for (int s = 0; any && s < c->nscopes; s++)
    if (c->scopes[s].class_id == ci && c->scopes[s].is_include_copy && c->scopes[s].mixin_guarded &&
        c->scopes[s].origin_module_ci == mod + 1) return 1;
  return 0;
}
static Compiler *g_list_has_c;   /* (register_includes / register_prepends: list_has_stmt asks the record) */
/* Is `stmt` one of statement list `list`'s own statements? (where the
   cell's write goes, after it) */
static int list_has_stmt(const NodeTable *nt, int list, int stmt) {
  if (list < 0 || nt_kind(nt, list) != NK_StatementsNode) return 0;
  /* a statement the record placed in the list (a record-taken mixin's,
     in a top level of many): answered without the scan */
  if (nt_int(nt, stmt, "mixin_by_record", 0) && g_list_has_c && elab_stmt_list(g_list_has_c, stmt, NULL) == list) return 1;
  int n = 0;
  const int *st = nt_arr(nt, list, "body", &n);
  for (int i = 0; i < n; i++) if (st[i] == stmt) return 1;
  return 0;
}

/* An include (a prepend, with prepend) of module mod into class ci,
   statement `after` of list `list`, of a module an earlier late one of the
   same kind that may not have run brought already: it adds the module to
   the ancestors where it runs if that one did not, so it sets the cells
   that one's copies of the methods of mod, and of the modules mod brings,
   are guarded by (Scope.mixin_guarded, one per module whose methods they
   are) */
static void mixin_cells_set(Compiler *c, int ci, int mod, int prepend, int list, int after) {
  char *seen = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  char *set = sp_xcalloc((size_t)c->n_prepend_cells + 1, 1);
  for (int s = 0; s < c->nscopes; s++) {
    Scope *k = &c->scopes[s];
    if (k->class_id != ci || !k->is_include_copy || k->is_prepend_copy != prepend || !k->mixin_guarded || set[k->mixin_guarded]) continue;
    memset(seen, 0, (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    if (!mixin_brings(c, mod, mixin_def_module(c, k), seen)) continue;
    set[k->mixin_guarded] = 1;
    prepend_cell_set(c, list, after, k->mixin_guarded);
  }
  free(seen); free(set);
}

/* May reopening `late` not run, or run more than once: does the load
   record place it under a condition or in an iterator's block (may,
   partial), or not place it? A reopening in another class's or module's
   body runs where that body does. */
static int reopening_may_not_run(Compiler *c, int late) {
  return elab_point_from(c, late).region < 0 || elab_point_may(c, late) || elab_point_partial(c, late);
}
/* Does an include or prepend of module mod into class ci from reopening
   `late`, one that may not run, bring a module another include or prepend
   of ci mixes in again, one with a method mod's chain answers ahead of it
   (`module V; include B; def a`, B#a)? That copy of B's method stands
   hidden behind V's, where the other mixin's cells cannot reach it when
   this one did not run: such a mixin makes plain copies, as an unguarded
   one does, and a call made before it is refused as there. */
static int mixin_rebrought_behind(Compiler *c, int ci, int mod, int late) {
  int nmx = 0, hit = 0;
  if (!reopening_may_not_run(c, late)) return 0;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  char *seen = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  for (int i = 0; i < nmx && !hit; i++) {
    int b = mx[i].kind == LR_INCLUDE || mx[i].kind == LR_PREPEND ? elab_mixin_module(c, &mx[i]) : -1;
    memset(seen, 0, (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    if (b < 0 || b == mod || !mixin_brings(c, mod, b, seen)) continue;
    for (int s = 0; s < c->nscopes && !hit; s++) {
      const Scope *m = &c->scopes[s];
      if (m->class_id != b || m->is_cmethod || !m->name || m->shadow || m->entry || m->is_include_copy) continue;
      int mi = comp_method_in_chain(c, mod, m->name, NULL);
      hit = mi >= 0 && c->scopes[mi].def_node != m->def_node;
    }
  }
  free(seen);
  return hit;
}
/* Does a mixin of module mod into class ci put a copy in front of a plain
   copy that an include or prepend that may not run made
   (Scope.mixin_plain_late)? Its guard entry would run that copy as the
   method behind where the earlier mixin has not run: such a mixin makes
   plain copies too, as an unguarded one does. */
static int mixin_meets_plain_late(Compiler *c, int ci, int mod) {
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *m = &c->scopes[s];
    if (m->class_id != mod || m->is_cmethod || !m->name || m->shadow || m->entry) continue;
    int mi = comp_method_in_chain(c, ci, m->name, NULL);
    if (mi >= 0 && c->scopes[mi].mixin_plain_late) return 1;
  }
  return 0;
}
/* Does an include or prepend `stmt` of module mod into class ci from
   reopening `late`, one that may not run, meet another late include or
   prepend of ci (a reopening's) whose module answers one of mod's names
   with another method (a layer of its own: the same module mixed in again
   is the same layer), where either one's method of the name calls super? A
   super is bound to one method (cplan_super_target), past the cells of the
   layers between: such a mixin makes plain copies, as an unguarded one
   does, and leaves them unmarked (Scope.mixin_plain_late), so the mixins
   over them keep their guards and the chain answers as it did before
   mixins that may not run were guarded. */
static int mixin_layers_call_super(Compiler *c, int ci, int mod, int late, int stmt) {
  int nmx = 0, nb = 0, hit = 0;
  if (!reopening_may_not_run(c, late)) return 0;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  for (int i = 0; i < nmx && !hit; i++) {
    int b = mx[i].kind == LR_INCLUDE || mx[i].kind == LR_PREPEND ? elab_mixin_module(c, &mx[i]) : -1;
    if (b < 0 || mx[i].node == stmt || nb < 1 || mx[i].open == ob[0].node) continue;
    for (int s = 0; s < c->nscopes && !hit; s++) {
      const Scope *m = &c->scopes[s];
      if (m->class_id != b || m->is_cmethod || !m->name || m->shadow || m->entry) continue;
      int mi = call_target(c, -1, mod, m->name, 0, NULL), bi = call_target(c, -1, b, m->name, 0, NULL);
      hit = mi >= 0 && bi >= 0 && c->scopes[mi].def_node != c->scopes[bi].def_node &&
            (scope_calls_super(c, mi) || scope_calls_super(c, bi));
    }
  }
  return hit;
}
/* A builtin module with no class of its own that class ci includes, by name (`IO::WaitReadable`, `Math`), once. */
static void class_note_mod_name(ClassInfo *ci, const char *name) {
  for (int m = 0; m < ci->nincluded_mod_names; m++)
    if (sp_streq(ci->included_mod_names[m], name)) return;
  SP_VEC_ENSURE(ci->included_mod_names, ci->cincluded_mod_names, ci->nincluded_mod_names + 1, 4);
  ci->included_mod_names[ci->nincluded_mod_names++] = sp_xstrdup(name);
}
/* class_note_mod_name for the module path `arg` (leaf mname), by its
   qualified name. */
static void class_note_path_mod_name(Compiler *c, int ci, int arg, const char *mname) {
  const NodeTable *nt = c->nt;
  char segs[8][64]; int nseg = 0;
  int qpar = nt_ref(nt, arg, "parent");
  while (qpar >= 0 && nseg < 8) {
    NodeKind pk = nt_kind(nt, qpar);
    const char *pn = nt_str(nt, qpar, "name");
    if (pk == NK_ConstantReadNode && pn) {
      snprintf(segs[nseg++], sizeof segs[0], "%s", pn);
      break;
    }
    if (pk == NK_ConstantPathNode) {
      if (pn) snprintf(segs[nseg++], sizeof segs[0], "%s", pn);
      qpar = nt_ref(nt, qpar, "parent");
      continue;
    }
    break;
  }
  char qual[256]; qual[0] = 0;
  for (int q = nseg - 1; q >= 0; q--) {
    strncat(qual, segs[q], sizeof qual - strlen(qual) - 1);
    strncat(qual, "::", sizeof qual - strlen(qual) - 1);
  }
  strncat(qual, mname, sizeof qual - strlen(qual) - 1);
  class_note_mod_name(&c->classes[ci], qual);
}
/* Does the builtin root of class ci's chain have builtin module `mod` among its ancestors already (Kernel, under
   Object)? CRuby's include of it is then a no-op, and the class's own ancestry does not gain it. */
static int mod_in_root_ancestors(Compiler *c, int ci, const char *mod) {
  const char *root = comp_super_builtin_root(c, ci, NULL);
  int rs = root ? builtin_core_class_slot(root) : -1, ms = builtin_core_class_slot(mod);
  return rs >= 0 && ms >= 0 && builtin_core_is_a(rs, ms);
}
void process_include_body(Compiler *c, int ci, int body_node, int only_stmt) {
  const NodeTable *nt = c->nt;
  /* (a core class's or module's reopening keeps its includes as they were:
     the core's methods are not the program's copies a guard entry can
     hold, Enumerable's above all, which is materialized on its own; so
     does a reopening of Class, the module Class__reopen every class
     extends, and one of Module, whose copies every class and module
     takes, register_extends: an include a later reopening runs left its
     copies under guarded hidden names, which no call on a class reached) */
  const char *cn = c->classes[ci].name;
  int core = is_builtin_reopen_name(cn) || is_builtin_module_name(cn) || sp_streq(cn, CLASS_REOPEN_NAME) || ci == module_reopen_class(c);
  int unplaced = 0, late = core ? -1 : include_late_stmt(c, ci, body_node, only_stmt, &unplaced);
  int sc = class_def_super(nt, c->classes[ci].def_node);
  NodeKind sk = sc >= 0 ? nt_kind(nt, sc) : NK_NONE;
  if ((nt_is_const_ref_kind(sk)) &&
      is_comparable_builtin_name(key_name(c, sc)))
    c->classes[ci].cmp_inc_at = 1;
  int n = 0, cond_late = -2;
  BodyMix *mx = body_mixins(c, ci, body_node, only_stmt, 1u << LR_INCLUDE | 1u << LR_PREPEND, &n);
  for (int j = 0; j < n; j++) {
    int arg = mx[j].ref, mod_id = mx[j].mod;
    /* (a conditional prepend is the prepend pass's alone; a conditional
       include is late from its body where no reopening makes it so. A
       module's too: its includers' clones of the guarded copies keep the
       include's cell, include_module_methods) */
    if (mx[j].conditional && (mx[j].kind == LR_PREPEND || core || mod_id < 0))
      continue;
    if (mx[j].conditional && late < 0 && cond_late == -2)
      cond_late = mx[j].body > 0 || mx[j].ubranch ? mixin_body_late_stmt(c, ci, body_node) : mixin_cond_late_stmt(c, ci, body_node);
    int jlate = mx[j].conditional && late < 0 ? (mx[j].body > 0 || mx[j].ubranch ? mixin_body_late_stmt(c, ci, body_node) : cond_late) : late, list = mx[j].list;
    NodeKind ak = arg >= 0 ? nt_kind(nt, arg) : NK_NONE;
    const char *mname = arg < 0 ? c->classes[mod_id].name
                      : nt_is_const_ref_kind(ak) ? key_name(c, arg) : NULL;
    if (mx[j].kind == LR_PREPEND) {
      if (is_comparable_module_name(mname)) c->classes[ci].cmp_prepended = 1;
      else if (!c->classes[ci].cmp_prepended && comp_comparable_reaches(c, mod_id))
        c->classes[ci].cmp_prepended = 2;
      if (is_enumerable_module_name(mname)) c->classes[ci].enum_prepended = 1;
      if (mod_id >= 0) class_note_prepended_mod(c, ci, mod_id);
      else if (ak == NK_ConstantPathNode && mname) class_note_path_mod_name(c, ci, arg, mname);
      continue;
    }
    if (is_comparable_module_name(mname) && !c->classes[ci].cmp_inc_at)
      c->classes[ci].cmp_inc_at = c->classes[ci].nincluded_mods + 1;
    /* where Enumerable sits among the includes (a later include goes in
       front): after the program's modules included so far */
    if (!c->classes[ci].enum_inc_at && is_enumerable_module_name(mname))
      c->classes[ci].enum_inc_at = c->classes[ci].nincluded_mods + 1;
    if (mod_id < 0) {
      /* A module with no class of its own -- a builtin named through its
         path, `include IO::WaitReadable`. The AST name is the leaf, so the
         qualified string is rebuilt from the parent chain; that string is
         what `rescue IO::WaitReadable` compares against, since the module
         match is by name. Silently dropping these left the include with no
         effect at all (#1054, read_nonblock). */
      if (ak == NK_ConstantPathNode && mname) class_note_path_mod_name(c, ci, arg, mname);
      /* (a builtin module named bare, `include Math`: the class's fact as the path form is, unless its builtin root has it
         among its ancestors already, where CRuby's include is a no-op (`include Kernel`); Comparable and Enumerable
         have their own flags above) */
      else if (ak == NK_ConstantReadNode && mname && is_builtin_module_const_name(mname) && !is_comparable_module_name(mname) &&
               !is_enumerable_module_name(mname)) {
        if (!mod_in_root_ancestors(c, ci, mname)) class_note_mod_name(&c->classes[ci], mname);
      }
      continue;
    }
    /* a module the class included or prepended before, or one such a
       module brings, is among the class's ancestors: CRuby's include of it
       again changes nothing, so the copies the earlier one made stand
       (`include M, then include Base` where M includes Base keeps M#g in
       front; `include M` twice runs M#g once) */
    int brought = mixin_already_brought(c, ci, mod_id, LR_INCLUDE, c->classes[ci].included_mods,
                                        c->classes[ci].nincluded_mods, NULL, -1);
    /* (one only an earlier conditional include brought, whose copies the
       list leaves out: brought where this include can set their cells, in
       its list, a first body's too; else it makes copies of its own) */
    int cbrought = !brought && list_has_stmt(nt, list, mx[j].stmt) && mixin_cond_brought(c, ci, mod_id, mx[j].stmt);
    brought |= cbrought;
    /* (one an earlier late include that may not have run brought: this
       include sets that include's cells too, where it runs) */
    if (brought && (jlate >= 0 || cbrought) && list_has_stmt(nt, list, mx[j].stmt)) {
      if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
      mixin_cells_set(c, ci, mod_id, 0, list, mx[j].stmt);
    }
    /* an include a reopening runs after the first body, also one that may
       not run (under a condition, in a block): the cell its copies' guard
       entries read is set where the include runs, if it does */
    int here = !brought && jlate >= 0 && list_has_stmt(nt, list, mx[j].stmt);
    int layered = here && mixin_layers_call_super(c, ci, mod_id, jlate, mx[j].stmt);
    int guard = here && !mixin_rebrought_behind(c, ci, mod_id, jlate) && !mixin_meets_plain_late(c, ci, mod_id) && !layered;
    /* (a conditional include with no guard is left out, as one that may not run) */
    if (mx[j].conditional && !guard && !brought) {
      if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_declined", 1);
      continue;
    }
    /* record membership for `rescue M` matching (dedup across reopenings;
       not a conditional one's, which may not have run) */
    if (!mx[j].conditional) class_note_included_mod(c, ci, mod_id);
    if (brought) {
      if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
      continue;
    }
    int *cells = guard ? sp_xcalloc((size_t)c->nclasses, sizeof(int)) : NULL;
    /* (a conditional include's copies are the module's method scopes, guarded by the include's cell: its attributes
       are no member of the class's table, register_include_attrs, but methods of the module to copy, as an extend's) */
    if (mx[j].conditional) ensure_module_attr_defs(c, mod_id);
    int s0 = c->nscopes;
    int plain = (here && !guard) || unplaced;
    include_module_methods(c, ci, mod_id, guard, plain, cells, mx[j].stmt);
    for (int s = s0; plain && s < c->nscopes; s++)
      if (c->scopes[s].class_id == ci && c->scopes[s].is_include_copy) { c->scopes[s].mixin_unversioned = 1; comp_touch_scope_shape(c, s); }
    for (int s = s0; here && !guard && !layered && s < c->nscopes; s++)
      if (c->scopes[s].class_id == ci && c->scopes[s].is_include_copy) c->scopes[s].mixin_plain_late = 1;
    /* the writes that set the cells its copies' guard entries read, one
       per module whose methods they are, so that a later include of one
       of them sets that one's alone */
    for (int k = 0; cells && k < c->nclasses; k++)
      if (cells[k]) prepend_cell_write_at(c, jlate, list, mx[j].stmt, cells[k], mx[j].body > 0 ? 0 : 1);
    if (guard && mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
    free(cells);
  }
  free(mx);
}

/* For each class, find `include M` declarations in ALL class bodies
   (including reopenings) and transplant M's instance methods into the
   class so they are reachable via comp_method_in_chain. */
/* The class indices a body's `include` statements name (the ones that resolve
   to a class of the program), for the ordering below. Prepends also wait
   for their modules so Comparable membership sees every reopening.
   Read readiness directly: a bounded list missed later include arguments. */
static void inc_heap_push(int *h, int *n, int v) {
  int i = (*n)++;
  while (i > 0) {
    int p = (i - 1) >> 1;
    if (h[p] <= v) break;
    h[i] = h[p]; i = p;
  }
  h[i] = v;
}
static int inc_heap_pop(int *h, int *n) {
  int top = h[0], last = h[--(*n)], i = 0, m = *n;
  for (;;) {
    int l = (i << 1) + 1, r = l + 1, s = i;
    if (l < m && h[l] < last) s = l;
    if (r < m && h[r] < (s == i ? last : h[s])) s = r;
    if (s == i) break;
    h[i] = h[s]; i = s;
  }
  if (m > 0) h[i] = last;
  return top;
}

/* A module no class includes, prepends or extends, through any chain of
   modules, has no object its instance methods run on (an include through an
   explicit receiver or into a live object is refused, so every mixin is one
   of these). Its methods, and the copies a module it includes made in it, are
   copied away with no copy left: reached by a name some class calls, they
   were compiled with the module as self and refused the calls the module
   leaves to its includers (`module Helpers; include StoreLocation; end`, which
   nothing includes, made StoreLocation's methods Helpers' own). The top
   level's includes still run as themselves (comp_scope_copied_away), and a
   module whose instance_method is taken keeps its methods. */
static void unbound_module_methods_away(Compiler *c) {
  const NodeTable *nt = c->nt;
  char *bound = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int e = 0; e < ci->nextended_mods; e++)
      if (ci->extended_mods[e] >= 0 && ci->extended_mods[e] < c->nclasses) bound[ci->extended_mods[e]] = 1;
    if (!comp_class_is_module(c, ci) || ci->is_builtin_const || ci->is_native_class || ci->cext_extension ||
        (ci->name && is_builtin_reopen(ci->name)))
      bound[k] = 1;
  }
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (c->toplevel_includes[i] >= 0 && c->toplevel_includes[i] < c->nclasses) bound[c->toplevel_includes[i]] = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (sp_streq(nm, "instance_method") || sp_streq(nm, "public_instance_method")) {
      int k = recv >= 0 && (nt_kind(nt, recv) == NK_ConstantReadNode || nt_kind(nt, recv) == NK_ConstantPathNode)
                ? const_node_class_index(c, recv) : -1;
      /* (on self, or bare: in a module's own class method or body, self is
         the module) */
      if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
        const Scope *es = comp_scope_of(c, id);
        if (es && es->is_cmethod) k = es->class_id;
        else if ((!es || !es->name) && c->node_cbody && id < c->node_cap) k = c->node_cbody[id];
      }
      if (k >= 0 && k < c->nclasses) bound[k] = 1;
      /* (on a value, any module with an instance method of the name may be the one it captures from) */
      const char *sym = k < 0 && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode ? method_sym_arg(c, id) : NULL;
      for (int t = 1; sym && t < c->nscopes; t++) {
        const Scope *ts = &c->scopes[t];
        if (!ts->is_cmethod && ts->class_id >= 0 && ts->class_id < c->nclasses && ts->name && sp_streq(ts->name, sym))
          bound[ts->class_id] = 1;
      }
      continue;
    }
    /* a mixin the walk does not record (one under a condition, `extend M
       if ...`) may still run: its module is bound. (A module's own include
       of another binds that one too, which is harmless: that one's methods
       are copied away into the including module, whose own binding is
       what decides.) */
    if (!(sp_streq(nm, "extend") || sp_streq(nm, "include") || sp_streq(nm, "prepend"))) continue;
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    for (int a = 0; a < argc; a++) {
      NodeKind ak = nt_kind(nt, argv[a]);
      int k = nt_is_const_ref_kind(ak) ? const_node_class_index(c, argv[a]) : -1;
      if (k >= 0 && k < c->nclasses) bound[k] = 1;
    }
  }
  for (int changed = 1; changed;) {
    changed = 0;
    for (int k = 0; k < c->nclasses; k++) {
      if (!bound[k]) continue;
      const ClassInfo *ci = &c->classes[k];
      for (int m = 0; m < ci->nincluded_mods + ci->nprepended_mods; m++) {
        int md = m < ci->nincluded_mods ? ci->included_mods[m] : ci->prepended_mods[m - ci->nincluded_mods];
        if (md >= 0 && md < c->nclasses && !bound[md]) { bound[md] = 1; changed = 1; }
      }
    }
  }
  for (int s = 1; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (sc->class_id < 0 || sc->class_id >= c->nclasses || bound[sc->class_id] || !sc->name || sc->is_cmethod ||
        sc->is_module_function)
      continue;
    sc->is_transplanted_source = 1;
  }
  free(bound);
}

/* An include or prepend of a class's or a module's body that may not run
   where its statement does (under a run-time condition of the body,
   LrMixin.cond; in a rescued `begin` or an iterator's block, may or not
   applied), or one a query can run ahead of (in a reopening,
   elab_mixin_anc_late), is among the ancestors only once it ran, as in CRuby:
   `include?`, `ancestors`, `is_a?` and `===` read a cell of its own, set
   where it runs (the call's node carries it, "mixin_anc_cell", for the
   ancestors walk). Only for a module of the program in a class or module
   of the program (not a builtin's reopening), the mixin in the list it runs
   in (elab_conditional_mixin_list, or its own statement list for one that
   surely runs); any other stays as it was, one under a
   condition left out. */
static void mixin_ancestry_cells(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int undefs = 0;
  for (int k = 0; k < c->nclasses && !undefs; k++) undefs = c->classes[k].nundefs;
  for (int ci = 0; ci < c->nclasses; ci++) {
    const ClassInfo *k = &c->classes[ci];
    if (!k->name || sp_streq(k->name, CLASS_REOPEN_NAME)) continue;
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      const LrMixin *m = &mx[i];
      /* (an unplaced body's mixin under a branch of its own, `include M if c` in a class body in a Proc: it runs
         where it stands, in the branch's list, whenever the code around it does) */
      int ubranch = m->unplaced && m->cond;
      if ((m->kind != LR_INCLUDE && m->kind != LR_PREPEND) || (m->unplaced && !m->body && !ubranch) || m->node < 0 ||
          nt_int(nt, m->node, "mixin_anc_cell", 0)) continue;
      /* A prepend can put Enumerable back ahead of an undef even
         within a class's first opening, after an earlier call. */
      int late = elab_mixin_anc_late(c, ci, m);
      if (!late && !(undefs && m->kind == LR_PREPEND)) continue;
      int mod = elab_mixin_module(c, m);
      int core = undefs && m->kind == LR_PREPEND && m->ref >= 0 && is_enumerable_module_name(key_name(c, m->ref));
      if (!core && (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod]) ||
                    (!late && !comp_enum_reaches(c, mod)))) continue;
      int list = elab_conditional_mixin_list(c, m), frame = -1;
      if (list < 0 && !m->cond && !m->may && m->applied && (list = elab_stmt_list(c, m->node, &frame)) >= 0 && frame != m->open &&
          (frame >= 0 || nt_is_class_or_mod_kind(nt_kind(nt, m->open)))) list = -1;
      if (list < 0 || !list_has_stmt(nt, list, m->node)) continue;
      int cell = 0;
      prepend_cell(c, &cell);
      /* (a body's mixin under a branch of its own runs where it stands, as a placed one does) */
      int at_open = m->body > 0 && !ubranch;
      prepend_cell_write_at(c, at_open ? m->open : m->node, list, m->node, cell, at_open ? 0 : 1);
      nt_node_set_int(nt, m->node, "mixin_anc_cell", cell);
    }
  }
}

void register_includes(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  g_list_has_c = c;
  cell_writes_defer(c);
  c->an.inc_did_clone = 0;
  /* Every class body that can carry an `include`: the definition first, then
     each reopening in source order. A body is processed only once every
     module it includes has had ALL of its own bodies processed, because the
     transplant copies the module's method list as it stands: with
     `module M; include Inner; end` in a reopening that came after
     `class C; include M; end` in the walk, C copied M before M had Inner's
     methods and could not reach them (#4517). A cycle (mutual includes)
     falls back to source order. */
  int nb = 0;
  ElabBody *bo = elab_all_bodies(c, &nb);
  if (nb > 0) {
    int nc = c->nclasses;
    int *remaining = sp_xcalloc((size_t)(nc > 0 ? nc : 1), sizeof(int));
    int *cls_last = sp_xmalloc(sizeof(int) * (size_t)(nc > 0 ? nc : 1));
    int *wait_head = sp_xmalloc(sizeof(int) * (size_t)(nc > 0 ? nc : 1));
    int *seen_mod = sp_xcalloc((size_t)(nc > 0 ? nc : 1), sizeof(int));
    char *seen_empty = sp_xcalloc((size_t)(nc > 0 ? nc : 1), 1);
    for (int i = 0; i < nc; i++) cls_last[i] = wait_head[i] = -1;
    int *cls_next = sp_xmalloc(sizeof(int) * (size_t)nb);
    int *unmet = sp_xcalloc((size_t)nb, sizeof(int));
    char *done = sp_xcalloc((size_t)nb, 1);
    for (int b = 0; b < nb; b++) {
      int cls = bo[b].cls;
      remaining[cls]++;
      cls_next[b] = -1;
      if (cls_last[cls] >= 0) { cls_next[cls_last[cls]] = b; unmet[b]++; }
      cls_last[cls] = b;
    }
    int *wait_body = NULL, *wait_next = NULL, nwait = 0, cwait = 0;
    for (int b = 0; b < nb; b++) {
      int n = 0;
      BodyMix *mx = body_mixins(c, bo[b].cls, bo[b].body, bo[b].only_stmt, 1u << LR_INCLUDE | 1u << LR_PREPEND, &n);
      for (int j = 0; j < n; j++) {
        int m = mx[j].mod;
        if (m < 0 || m >= nc || m == bo[b].cls || remaining[m] <= 0 || seen_mod[m] == b + 1) continue;
        seen_mod[m] = b + 1;
        unmet[b]++;
        if (nwait == cwait) {
          cwait = cwait ? cwait * 2 : 32;
          wait_body = sp_xrealloc(wait_body, sizeof(int) * (size_t)cwait);
          wait_next = sp_xrealloc(wait_next, sizeof(int) * (size_t)cwait);
        }
        wait_body[nwait] = b;
        wait_next[nwait] = wait_head[m];
        wait_head[m] = nwait++;
      }
      free(mx);
    }
    /* Two min-heaps reproduce the exact forward-sweep pass order in
       O((B + E) log B): newly ready bodies with index > b run in the current
       sweep, while those with index < b wait for the next sweep. */
    int *cur_h = sp_xmalloc(sizeof(int) * (size_t)nb), cur_n = 0;
    int *nxt_h = sp_xmalloc(sizeof(int) * (size_t)nb), nxt_n = 0;
    for (int b = 0; b < nb; b++)
      if (unmet[b] == 0) inc_heap_push(cur_h, &cur_n, b);
    int left = nb, cyc = 0;
    while (left > 0) {
      if (cur_n == 0 && nxt_n > 0) {
        int *tmp = cur_h; cur_h = nxt_h; nxt_h = tmp;
        cur_n = nxt_n; nxt_n = 0;
      }
      int b, from_cyc = 0;
      if (cur_n > 0) {
        b = inc_heap_pop(cur_h, &cur_n);
        if (done[b]) continue;
      } else {   /* a cycle: take the first body left and start a new sweep */
        while (cyc < nb && done[cyc]) cyc++;
        if (cyc >= nb) break;
        b = cyc;
        from_cyc = 1;
      }
      int skip_empty = 0;
      if (bo[b].body < 0) {
        if (seen_empty[bo[b].cls]) skip_empty = 1;
        else seen_empty[bo[b].cls] = 1;
      }
      if (!skip_empty) process_include_body(c, bo[b].cls, bo[b].body, bo[b].only_stmt);
      done[b] = 1; left--;
      int cls = bo[b].cls;
      if (cls_next[b] >= 0 && !done[cls_next[b]] && --unmet[cls_next[b]] == 0) {
        int w = cls_next[b];
        if (from_cyc || w > b) inc_heap_push(cur_h, &cur_n, w);
        else inc_heap_push(nxt_h, &nxt_n, w);
      }
      if (--remaining[cls] == 0) {
        for (int e = wait_head[cls]; e >= 0; e = wait_next[e]) {
          int w = wait_body[e];
          if (!done[w] && --unmet[w] == 0) {
            if (from_cyc || w > b) inc_heap_push(cur_h, &cur_n, w);
            else inc_heap_push(nxt_h, &nxt_n, w);
          }
        }
      }
    }
    free(remaining); free(cls_last); free(wait_head); free(seen_mod); free(seen_empty);
    free(cls_next); free(unmet); free(done);
    free(wait_body); free(wait_next); free(cur_h); free(nxt_h);
  }
  free(bo);
  mixin_ancestry_cells(c);
  cell_writes_flush(c);
  /* What the program adds to Struct or Data by reopening it, every
     Struct.new / Data.define class answers, each with its own self: copied
     like an include into the root of each record class (a subclass reaches
     it through its parent). The class's own methods still win. */
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (!c->classes[ci].is_struct) continue;
    int par = c->classes[ci].parent;
    if (par >= 0 && c->classes[par].is_struct) continue;
    /* the Struct.new class below a class of the program that is a Struct
       (#9292): what that class and the classes up to Struct define is
       answered with this class's members, as a reopening of Struct is */
    for (int k = par, g = 0; k >= 0 && g < 64; k = c->classes[k].parent, g++) {
      include_module_methods(c, ci, k, 0, 0, NULL, -1);
      if (k == c->classes[k].parent) break;
    }
    int base = comp_core_class(c, c->classes[ci].is_data ? CORE_DATA : CORE_STRUCT);
    if (base >= 0 && base != ci && !c->classes[base].is_struct)
      include_module_methods(c, ci, base, 0, 0, NULL, -1);
  }
  /* A reopening of Struct in a program with no Struct.new class (activesupport's
     core_ext/object/json gives Struct an #as_json): a Struct value is always a
     record class's instance, so nothing can receive what the reopening
     defines, and Struct itself has no C representation (each record class has
     its own; the other reopenable builtins are runtime typedefs). Its methods
     are copied away with no copy left, as a module's shadowed method is, so
     that neither a definition typed on an undeclared `sp_Struct` nor a
     dispatch arm of a dynamic send reaching it is emitted. */
  int sbase = comp_core_class(c, CORE_STRUCT);
  if (sbase >= 0 && !c->classes[sbase].is_struct) {
    int any_record = 0;
    for (int ci = 0; ci < c->nclasses && !any_record; ci++)
      any_record = c->classes[ci].is_struct && !c->classes[ci].is_data;
    if (!any_record)
      for (int s = 1; s < c->nscopes; s++) {
        Scope *sc = &c->scopes[s];
        if (sc->class_id != sbase || !sc->name || sc->is_cmethod) continue;
        sc->is_transplanted_source = 1;
      }
  }
  unbound_module_methods_away(c);
  if (c->an.inc_did_clone) register_locals(c);
  mtab_leave(c);
}

int cmethod_needs_specialization(Compiler *c, int mi, int ci, int def_cls, int *has_new);
/* The table answers the general entry. Copies keep their own super
   chain under a shadow name; argument-specific entries stay hidden. */
static void prepend_copy_name(Compiler *c, int mi) {
  Scope *m = &c->scopes[mi];
  ClassInfo *cl = &c->classes[m->class_id];
  char shadow[320], key[340], renamed[340];
  comp_shadow_name(c, m->class_id, m->name, shadow, sizeof shadow);
  snprintf(key, sizeof key, "%s%s", m->is_cmethod ? "self." : "", m->name);
  snprintf(renamed, sizeof renamed, "%s%s", m->is_cmethod ? "self." : "", shadow);
  for (int k = 0; k < cl->nprep_chain; k++)
    if (sp_streq(cl->prep_from[k], key)) { free(cl->prep_from[k]); cl->prep_from[k] = sp_xstrdup(renamed); break; }
  char *user = m->name;
  m->name = sp_xstrdup(shadow);
  comp_touch_scope_shape(c, m->idx);
  comp_scope_set_shadow(c, mi, SHADOW_PREP, user);
  free(user);
}
static void specialize_cmethod_for(Compiler *c, int mi, const char *as, int def_cls, int ci, int cell, int behind);
static void cmethod_copy_into(Compiler *c, int mi, const char *as, int def_cls, int ci, int cell, int behind);
static const char *cm_call_next_name(Compiler *c, int id, int cls, int *it, int raw);
static int prepend_late_stmt(Compiler *c, int ci, int body, int only_stmt, int nested, int string_readers, unsigned kinds);
static int prepend_cell(Compiler *c, int *cell);
static void prepend_cell_write(Compiler *c, int late, int list, int after, int cell);

/* attr_reader/attr_accessor/attr_writer and alias_method in a MODULE body
   belong to every class that includes it, just like a plain def. The transplant
   copies method scopes only, so carry the declarative surface across too: the
   reader/writer names (with their backing ivars) and the alias table (#3774).
   A module takes its own includes' surface in the same walk, and one can come
   after a class that includes it (a module nested in its includer), so the
   walk repeats until no class gains a name. */
/* The module class cls includes that answers name m first (the one included
   last, as CRuby puts it first among the ancestors), by a method, reader or
   writer it has, or else by an alias it makes (*by_alias); -1 for none */
static int include_answers_last(Compiler *c, const ClassInfo *cls, const char *m, int *by_alias) {
  size_t ml = strlen(m);
  for (int k = cls->nincluded_mods - 1; k >= 0; k--) {
    int md = cls->included_mods[k];
    if (md < 0 || md >= c->nclasses) continue;
    const ClassInfo *mod = &c->classes[md];
    int own = comp_method_in_class(c, md, m) >= 0;
    for (int r = 0; !own && r < mod->nreaders; r++) own = sp_streq(mod->readers[r], m);
    for (int w = 0; !own && w < mod->nwriters; w++)
      own = ml > 1 && m[ml - 1] == '=' && strlen(mod->writers[w]) == ml - 1 && !strncmp(mod->writers[w], m, ml - 1);
    if (own) { *by_alias = 0; return md; }
    for (int a = 0; a < mod->naliases; a++)
      if (!(mod->alias_sg && mod->alias_sg[a]) && sp_streq(mod->alias_new[a], m)) { *by_alias = 1; return md; }
  }
  return -1;
}

/* Is alias a of module mod the last one it makes of its name (a later alias of
   the name replaces it)? */
static int module_alias_is_last(const ClassInfo *mod, int a) {
  for (int b = a + 1; b < mod->naliases; b++)
    if (!(mod->alias_sg && mod->alias_sg[b]) && sp_streq(mod->alias_new[b], mod->alias_new[a])) return 0;
  return 1;
}

void register_include_attrs(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  /* a class's own def of a name answers before an alias of it a module
     brings (CRuby looks in the class before its modules): the alias is not
     copied over it */
  int grew = 1;
  while (grew) {
  grew = 0;
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cls = &c->classes[ci];
    int n0 = cls->nreaders + cls->nwriters + cls->naliases;
    for (int k = 0; k < cls->nincluded_mods; k++) {
      int mi = cls->included_mods[k];
      if (mi < 0 || mi >= c->nclasses || mi == ci) continue;
      ClassInfo *mod = &c->classes[mi];
      for (int r = 0; r < mod->nreaders; r++) {
        char ivname[256];
        snprintf(ivname, sizeof ivname, "@%s", mod->readers[r]);
        comp_ivar_intern(cls, ivname, IVS_INST);
        comp_add_reader(cls, mod->readers[r]);
      }
      for (int w = 0; w < mod->nwriters; w++) {
        char ivname[256];
        snprintf(ivname, sizeof ivname, "@%s", mod->writers[w]);
        comp_ivar_intern(cls, ivname, IVS_INST);
        comp_add_writer(cls, mod->writers[w]);
      }
      for (int a = 0; a < mod->naliases; a++) {
        /* a singleton alias names a class method of the module, which an
           include does not bring (#9177) */
        if (mod->alias_sg && mod->alias_sg[a]) continue;
        if (elab_defines(c, ci, mod->alias_new[a])) {
          /* ...but the def's super reaches it: the module's body of the name the
             alias names, its copy under a shadow name where the class overrides
             that name too, else the include's copy of it. Of the modules the
             class includes, the one included last answers first: the alias counts
             only where no later module answers the name, and it stands in front
             of an earlier module's copy the chain already names; of two aliases a
             module makes of the name, the later one */
          const char *nw = mod->alias_new[a];
          int own = comp_method_in_class(c, ci, nw), by_alias = 0;
          if (own < 0 || c->scopes[own].is_include_copy || !scope_calls_super(c, own) ||
              include_answers_last(c, cls, nw, &by_alias) != mi || !by_alias || !module_alias_is_last(mod, a))
            continue;
          const char *have = comp_prep_chain_target(c, ci, nw);
          int hv = have ? comp_method_in_class(c, ci, have) : -1;
          if (have && (hv < 0 || !c->scopes[hv].is_include_copy || c->scopes[hv].shadow != SHADOW_INC ||
                       c->scopes[hv].origin_module_ci == mi + 1))
            continue;
          const char *old_nm = module_alias_root(mod, mod->alias_old[a]);
          int at = comp_method_in_class(c, ci, old_nm);
          const char *body = at < 0 ? NULL
                             : c->scopes[at].is_include_copy && c->scopes[at].origin_module_ci == mi + 1 ? old_nm
                             : include_shadow_copy(c, ci, mi, old_nm);
          if (!body) continue;
          if (!have) { comp_prep_chain_add(cls, nw, body); continue; }
          for (int q = 0; q < cls->nprep_chain; q++)
            if (sp_streq(cls->prep_from[q], nw)) { free(cls->prep_to[q]); cls->prep_to[q] = sp_xstrdup(body); break; }
          continue;
        }
        /* the module's body of the name, where the class has one of its own;
           an alias of an alias names the module's method below both */
        const char *old_nm = module_alias_root(mod, mod->alias_old[a]);
        const char *shadow = comp_method_in_class(c, ci, old_nm) >= 0
                             ? include_shadow_copy(c, ci, mi, old_nm) : NULL;
        comp_add_alias(cls, mod->alias_new[a], shadow ? shadow : old_nm);
      }
    }
    if (cls->nreaders + cls->nwriters + cls->naliases != n0) grew = 1;
  }
  }
  mtab_leave(c);
}

/* The class a `super` from class `ci`'s method `mname` lands on answers it with
   an attribute: attr_reader/writer/accessor or a Struct member, declared there
   or by a module it includes. A reader or writer is copied down into every
   subclass (inherit_members), so the class that declares it is the highest one
   still holding it; a `def` found on the way up answers first, as the plan
   answers super `id`'s reach of each class's own table. */
static int super_lands_on_attr(Compiler *c, int id, int ci, const char *base, int want_write) {
  char mname[300];
  snprintf(mname, sizeof mname, want_write ? "%s=" : "%s", base);
  ClassInfo *self_cls = &c->classes[ci];
  /* `class T < Struct.new(:a)` is the struct itself, but its member
     accessors are the anonymous superclass's -- readers only for a
     `Data.define(:a)`, whose members have no writer */
  if (refl_member_of_struct_superclass(c, ci, base) && !(want_write && self_cls->is_data)) return 1;
  for (int k = 0; k < self_cls->nincluded_mods; k++) {
    int mi = self_cls->included_mods[k];
    if (mi < 0 || mi >= c->nclasses || mi == ci) continue;
    ClassInfo *mod = &c->classes[mi];
    if (want_write ? comp_is_writer(mod, base) : comp_is_reader(mod, base)) return 1;
  }
  for (int k = self_cls->parent; k >= 0; k = c->classes[k].parent) {
    if (call_target(c, id, k, mname, CT_OWN | CT_REACH, NULL) >= 0) return 0;
    ClassInfo *kc = &c->classes[k];
    if (!(want_write ? comp_is_writer(kc, base) : comp_is_reader(kc, base))) continue;
    int up = kc->parent;
    if (up < 0 || !(want_write ? comp_is_writer(&c->classes[up], base)
                               : comp_is_reader(&c->classes[up], base)))
      return 1;
  }
  return 0;
}

/* Does class ci's own body declare the accessor uname (a writer as `x=`),
   still the class's last version of the name as the load phase ends? A
   prepended module's copy with no def of the class behind it (no shadow)
   reaches that accessor with `super`: CRuby looks in the class itself
   right after the prepended module. A Struct's or a Data's member, which no
   call declares, counts where the class builds the record itself (a Data
   member has no writer). */
static int class_own_attr_live(Compiler *c, int ci, const char *uname, const char *base, int want_write) {
  ClassInfo *k = &c->classes[ci];
  if (k->is_struct && !(want_write && k->is_data) && !(k->parent >= 0 && c->classes[k->parent].is_struct)) {
    char iv[260];
    snprintf(iv, sizeof iv, "@%s", base);
    if (comp_member_index(k, iv) >= 0) return !elab_inst_attr_replaced(c, ci, uname);
  }
  int n = 0;
  const ElabSurface *v = elab_class_surface(c, ci, 0, &n);
  for (int i = 0; i < n; i++)
    if (sp_streq(v[i].name, uname) && (want_write ? v[i].writer : v[i].reader))
      return !elab_inst_attr_replaced(c, ci, uname);
  return 0;
}

/* `super` from a method overriding an attribute calls the generated reader or
   writer, which has no function of its own: it reads or writes the backing
   ivar. Rewrite the super into that ivar access in place, so the write types
   the ivar like any other and the value is the written argument. Left alone,
   the super found no method in the chain and raised NoMethodError. */
void rewrite_attr_supers(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    NodeKind nk = nt_kind(nt, id);
    if (!nt_is_super_kind(nk)) continue;
    if (nt_ref(nt, id, "block") >= 0) continue;
    /* defined?(super) runs nothing: it asks whether the super reaches a
       method, which the attribute is */
    int asked = 0;
    NT_FOREACH_KIND(nt, NK_DefinedNode, d) if (nt_ref(nt, d, "value") == id) asked = 1;
    if (asked) continue;
    Scope *s0 = comp_scope_of(c, id);
    const Scope *s = s0 ? comp_super_site(c, s0) : NULL;
    if (!s || !s->name || s->class_id < 0 || s->is_cmethod) continue;
    ClassInfo *cls = &c->classes[s->class_id];
    if (comp_class_is_module(c, cls)) continue;
    if (comp_prep_chain_target(c, s->class_id, s->name)) continue;
    const char *uname = comp_scope_user_name(s);
    char base[256];
    int is_write = name_is_plain_setter(uname);
    if (is_write) { if (!setter_base_name(uname, base, sizeof base)) continue; }
    else if (snprintf(base, sizeof base, "%s", uname) >= (int)sizeof base) continue;
    /* the value a writer's super passes: the one explicit argument, or the
       method's one plain positional parameter for a bare super */
    int val = -1;
    const char *fwd_name = NULL;
    if (nk == NK_SuperNode) {
      int an; const int *av = nt_call_args(nt, id, &an);
      if (an != (is_write ? 1 : 0)) continue;
      if (is_write) {
        if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) continue;
        val = av[0];
      }
    }
    else {
      int dn = s->def_node;
      int params = dn >= 0 ? nt_ref(nt, dn, "parameters") : -1;
      int nkw = 0, nopt = 0, nreq = 0, npost = 0;
      if (params >= 0) {
        nt_arr(nt, params, "keywords", &nkw);
        nt_arr(nt, params, "optionals", &nopt);
        nt_arr(nt, params, "requireds", &nreq);
        nt_arr(nt, params, "posts", &npost);
        if (nt_ref(nt, params, "rest") >= 0 || nt_ref(nt, params, "keyword_rest") >= 0 ||
            nt_ref(nt, params, "block") >= 0 || nkw || npost)
          continue;
      }
      if (nreq + nopt != (is_write ? 1 : 0) || s->nparams != nreq + nopt) continue;
      if (is_write) fwd_name = s->pnames[0];
    }
    /* (a prepended module's copy reaches the class's own accessor first) */
    if (!(s->is_prepend_copy && class_own_attr_live(c, s->class_id, uname, base, is_write)) &&
        !super_lands_on_attr(c, id, s->class_id, base, is_write)) continue;
    char ivn[260];
    snprintf(ivn, sizeof ivn, "@%s", base);
    int line = (int)nt_int(nt, id, "node_line", 0);
    int file = (int)nt_int(nt, id, "node_file", 0);
    if (fwd_name) {
      val = nt_new_node(nt, "LocalVariableReadNode");
      if (val < 0) continue;
      nt_node_set_str(nt, val, "name", fwd_name);
      nt_node_set_int(nt, val, "depth", 0);
      if (line) nt_node_set_int(nt, val, "node_line", line);
      if (file) nt_node_set_int(nt, val, "node_file", file);
      comp_grow_node_arrays(c);
      c->nscope[val] = c->nscope[id];
    }
    nt_node_reset(nt, id, is_write ? "InstanceVariableWriteNode" : "InstanceVariableReadNode");
    nt_node_set_str(nt, id, "name", ivn);
    if (is_write) nt_node_set_ref(nt, id, "value", val);
    if (line) nt_node_set_int(nt, id, "node_line", line);
    if (file) nt_node_set_int(nt, id, "node_file", file);
    comp_ivar_intern(cls, ivn, IVS_INST);
  }
}

/* `self.items = []` through an attribute writer is `@items = []`: the writer
   only stores its argument. An empty literal has no type of its own until
   its uses decide one, and through the writer's parameter they never did --
   the ivar stayed boxed, where `@items = []` became an Array of what was
   pushed, and the Enumerable methods written in Ruby (group_by, ...) were not
   routed to a receiver of no known type:

     attr_accessor :results
     def initialize = self.results = []
     def report = results.group_by { |r| r.class }   # NoMethodError

   Only where the name is the attribute's in every class self can be: no def
   of the writer in the chain or in a subclass, and no prepend. */
void rewrite_self_attr_empty_writes(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) != NK_SelfNode) continue;
    if (nt_ref(nt, id, "block") >= 0) continue;
    if (nt_safe_nav(nt, id)) continue;
    const char *name = nt_str(nt, id, "name");
    char base[256];
    if (!name || !name_is_plain_setter(name) || !setter_base_name(name, base, sizeof base)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 1) continue;
    NodeKind vk = nt_kind(nt, av[0]);
    int en = 0;
    if (vk == NK_ArrayNode) nt_arr(nt, av[0], "elements", &en);
    else if (vk == NK_HashNode) nt_arr(nt, av[0], "elements", &en);
    else continue;
    if (en != 0) continue;
    Scope *s = comp_scope_of(c, id);
    if (!s || s->class_id < 0 || s->is_cmethod) continue;
    int ci = s->class_id;
    ClassInfo *cls = &c->classes[ci];
    if (comp_class_is_module(c, cls) || cls->is_struct || cls->is_native_class) continue;
    if (!call_attr_target(c, id, ci, base, CT_WRITER, NULL)) continue;
    if (comp_prep_chain_target(c, ci, name)) continue;
    int over = 0;
    for (int k = 0; k < c->nclasses && !over; k++)
      if (k != ci && is_descendant(c, k, ci) && call_target(c, id, k, name, CT_OWN, NULL) >= 0) over = 1;
    if (over) continue;
    char ivn[260];
    snprintf(ivn, sizeof ivn, "@%s", base);
    int val = av[0];
    int line = (int)nt_int(nt, id, "node_line", 0);
    int file = (int)nt_int(nt, id, "node_file", 0);
    nt_node_reset(nt, id, "InstanceVariableWriteNode");
    nt_node_set_str(nt, id, "name", ivn);
    nt_node_set_ref(nt, id, "value", val);
    if (line) nt_node_set_int(nt, id, "node_line", line);
    if (file) nt_node_set_int(nt, id, "node_file", file);
    comp_ivar_intern(cls, ivn, IVS_INST);
  }
}

/* A module method named by `Mod.instance_method(:m)` / `Mod.method(:m)` is
   referenced directly, so its own function must be emitted even though an
   include copied it into a class (which marks the source transplanted and
   skips it -- the Method object then named an undeclared symbol, #3659). */
void unmark_referenced_module_sources(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "instance_method") && !sp_streq(nm, "method"))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;
    if (!nt_is_const_ref_kind(nt_kind(nt, recv))) continue;
    const char *cn = nt_str(nt, recv, "name");
    int ci = cn ? const_node_class_index(c, recv) : -1;
    if (ci < 0) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 1 || !av || nt_kind(nt, av[0]) != NK_SymbolNode) continue;
    const char *mn = nt_str(nt, av[0], "value");
    if (!mn) continue;
    for (int si = 1; si < c->nscopes; si++) {
      Scope *sc = &c->scopes[si];
      if (sc->class_id != ci || sc->is_cmethod || !sc->name || !sp_streq(sc->name, mn)) continue;
      sc->is_transplanted_source = 0;
      { sc->reachable = 1; comp_touch_scope(sc->idx); }
    }
  }
}

/* An instance alias in module mod_id of `name`, which the class ci that
   extends the module defines as its own class method (`alias copied
   original` in the module, `def self.original` in the class): the alias
   keeps the module's body, which no class method of ci holds, so it is
   refused. */
static void extend_alias_refuse_own(Compiler *c, int mod_id, int ci, const char *name) {
  ClassInfo *m = &c->classes[mod_id];
  for (int i = 0; i < m->naliases; i++) {
    if ((m->alias_sg && m->alias_sg[i]) || !sp_streq(m->alias_old[i], name)) continue;
    /* the class's own class method of the alias's name answers instead; a
       copy an earlier extend made does not, this module coming first */
    int own = comp_cmethod_in_class(c, ci, m->alias_new[i]);
    if (own >= 0 && !c->scopes[own].is_extend_copy) continue;
    char msg[512];
    snprintf(msg, sizeof msg, "%s.%s: alias in the extended module %s of a class method %s defines itself is not "
             "supported; see docs/limitations.md", c->classes[ci].name, m->alias_new[i], m->name, c->classes[ci].name);
    unsupported_feature(c, m->alias_node[i] >= 0 ? m->alias_node[i] : c->classes[ci].def_node, msg);
    return;
  }
}

/* `inherited`: a superclass already extends mod_id, so the module is among
   the singleton's ancestors. CRuby ignores the extend for the lookup: the
   module stays behind the superclass, and it supersedes no earlier module's
   copy here. */
/* `prepend`: the module goes in front of the class's own class methods
   (`singleton_class.prepend M`), as a later extend goes in front of an
   earlier one's copy.
   `cell`: the run-time cell of a prepend that a later top-level reopening
   makes (prepend_late_stmt), NULL otherwise; a call reaches the copies once
   that statement has run and the method behind them until then, as a
   prepend's do (Scope.mixin_guarded).
   `plain`: an extend in a reopening that may not run, whose copies are
   made as an include's that may not run and is not guarded are
   (include_module_methods): a later version of a module's method is a
   layer of its own in front of the earlier one's renamed copy. */
/* Class-side stand-in behind a guarded method-body `extend` copy when neither
   ci nor its parent chain defines the class method yet (mirrors inc_super_behind). */
/* ...or, for an accessor a `class << self` of an ancestor declares (ivar: its @name), the accessor's read of ci's
   own class-level @ivar, which a call of the name on ci runs until the body has run */
static int cmethod_super_behind(Compiler *c, int ci, const char *name, int like, const char *ivar) {
  NodeTable *nt = (NodeTable *)c->nt;
  char shadow[256];
  comp_shadow_name(c, ci, name, shadow, sizeof shadow);
  int line = like >= 0 ? (int)nt_int(nt, like, "node_line", 0) : 0;
  int call = nt_new_node(nt, ivar ? "InstanceVariableReadNode" : "ForwardingSuperNode");
  if (ivar) nt_node_set_str(nt, call, "name", ivar);
  else nt_node_set_int(nt, call, "stands_written", 1);
  int lp = like >= 0 && !ivar ? nt_ref(nt, like, "parameters") : -1;
  int def = disp_def_build(nt, like, name, 0, 0, 0, NULL, 0, call);
  if (!ivar) nt_node_set_int(nt, def, "behind_super", call + 1);
  nt_node_set_ref(nt, def, "parameters", lp >= 0 ? nt_clone_subtree(nt, lp) : -1);
  int recv = nt_new_node(nt, "SelfNode");
  nt_node_set_int(nt, recv, "node_line", line);
  nt_node_set_ref(nt, def, "receiver", recv);
  nt_node_set_int(nt, call, "node_line", line);
  nt_node_set_int(nt, nt_ref(nt, def, "body"), "node_line", line);
  int e = c->nscopes;
  comp_grow_node_arrays(c);
  walk_scope(c, def, like >= 0 ? c->nscope[like] : 0, ci);
  if (e >= c->nscopes) return -1;
  free(c->scopes[e].name);
  c->scopes[e].name = sp_xstrdup(shadow);
  c->scopes[e].is_cmethod = 1;
  comp_touch_scope_shape(c, c->scopes[e].idx);
  comp_scope_set_shadow(c, e, SHADOW_PREP, name);
  c->scopes[e].class_id = ci;
  comp_touch_scope_shape(c, c->scopes[e].idx);
  c->scopes[e].reachable = 1;
  comp_touch_scope(c->scopes[e].idx);
  c->scopes[e].super_behind = !ivar;
  c->scopes[e].unwritten = 1;
  return e;
}
/* An extend of module mod into class ci at statement `stmt` of list `list`,
   when an earlier guarded extend brought mod (directly or through a module
   that includes it): sets the per-module guard cells of ONLY the modules mod
   brings, leaving any sibling module from a multi-argument or outer extend
   untouched. */
static int extend_cells_set(Compiler *c, int ci, int mod, int list, int stmt, int after) {
  int first = -1;
  char *seen = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  char *set = sp_xcalloc((size_t)c->n_prepend_cells + 1, 1);
  for (int s = 0; s < c->nscopes; s++) {
    Scope *k = &c->scopes[s];
    if (k->class_id != ci || !k->is_extend_copy || !k->mixin_guarded || set[k->mixin_guarded]) continue;
    int dm = mixin_def_module(c, k);
    if (dm < 0 && k->origin_module_ci > 0) dm = k->origin_module_ci - 1;
    if (dm < 0) continue;
    memset(seen, 0, (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    if (!mixin_brings(c, mod, dm, seen)) continue;
    set[k->mixin_guarded] = 1;
    int g = prepend_cell_set_at(c, list, stmt, k->mixin_guarded, after);
    if (first < 0) first = g;
  }
  free(seen); free(set);
  return first;
}
static int cmethod_reaches_class_ivar(Compiler *c, int mi, int def_cls, int depth);
static int cmethod_copy_behind_extend(Compiler *c, int mi, int def_cls, int ci, const char *name);
/* Next singleton method name along ci's prep_chain from `from_name`, or NULL. */
static const char *cprep_chain_next_name(const ClassInfo *cif, const char *from_name) {
  char akey[320];
  snprintf(akey, sizeof akey, "self.%s", from_name);
  for (int kk = 0; kk < cif->nprep_chain; kk++)
    if (sp_streq(cif->prep_from[kk], akey))
      return cif->prep_to[kk];
  return NULL;
}
/* Retarget the singleton super-chain link leaving `old_name` so it leaves `new_name`. */
static void cprep_chain_retarget(ClassInfo *cif, const char *old_name, const char *new_name) {
  char key[320];
  snprintf(key, sizeof key, "self.%s", old_name);
  for (int kk = 0; kk < cif->nprep_chain; kk++)
    if (sp_streq(cif->prep_from[kk], key)) {
      free(cif->prep_from[kk]);
      snprintf(key, sizeof key, "self.%s", new_name);
      cif->prep_from[kk] = sp_xstrdup(key);
      break;
    }
}
/* Move an existing class-method copy `own` at `as_name` onto a shadow name so
   a newer extend/prepend copy of `ms` can take `as_name` ahead of it. */
static void extend_supersede_copy(Compiler *c, int ci, int mod_id, int ms, int own, const char *as_name,
                                  int prepend, int *cells, int cell_owner, int *out_guard, int *out_behind) {
  ClassInfo *cif = &c->classes[ci];
  char shadow[256];
  snprintf(shadow, sizeof shadow, "__inc %d %s", cif->prep_shadow_count++, as_name);
  cprep_chain_retarget(cif, c->scopes[own].name, shadow);
  int reached = scope_body_has_super(c, ms);
  if (cells) {
    *out_guard = prepend_cell(c, &cells[cell_owner]);
    *out_behind = own;
    reached = 1;
  }
  if (reached) comp_cprep_chain_add(cif, as_name, shadow);
  for (int as = 0; prepend && as < c->nscopes; as++) {
    Scope *ac = &c->scopes[as];
    if (ac->class_id != mod_id || ac->is_cmethod || !ac->name || sp_streq(ac->name, as_name) ||
        ac->def_node < 0 || nt_kind(c->nt, ac->def_node) != NK_DefNode ||
        !sp_streq(nt_str(c->nt, ac->def_node, "name"), as_name) || !scope_body_has_super(c, as)) continue;
    comp_cprep_chain_add(cif, ac->name, shadow);
    reached = 1;
  }
  mixin_copies_rename(c, ci, own, shadow, SHADOW_INC, as_name, reached, 1);
}
/* Materialize attr_reader/attr_writer entries on an extended module as
   instance defs on the module (once per module), so extend_class_with
   transplants them onto the extending class's singleton side with full
   support for guards, super chains, subclass specialization, and civ
   sharing. */
static void ensure_module_attr_defs(Compiler *c, int mod_id) {
  if (mod_id < 0 || mod_id >= c->nclasses) return;
  ClassInfo *mod = &c->classes[mod_id];
  if (!mod->nreaders && !mod->nwriters) return;
  NodeTable *nt = (NodeTable *)c->nt;
  for (int w = 0; w < 2; w++) {
    int n = w ? mod->nwriters : mod->nreaders;
    for (int i = 0; i < n; i++) {
      const char *base = w ? mod->writers[i] : mod->readers[i];
      if (!base) continue;
      char *setter = w ? setter_name_of(base) : NULL;
      const char *mn = w ? setter : base;
      int cm = comp_cmethod_in_class(c, mod_id, mn);
      int defined = comp_method_in_class(c, mod_id, mn) >= 0 || (cm >= 0 && c->scopes[cm].is_module_function);
      int anode = defined ? -1 : elab_accessor_node(c, mod_id, mn);
      free(setter);
      if (defined) continue;
      int loc = anode >= 0 ? anode : (mod->def_node >= 0 ? mod->def_node : 0);
      int def = attr_as_def(nt, loc, base, w);
      if (def < 0) continue;
      comp_grow_node_arrays(c);
      int psc = (loc >= 0 && loc < c->node_cap && c->nscope[loc] >= 0) ? c->nscope[loc] : 0;
      int e = c->nscopes;
      walk_scope(c, def, psc, mod_id);
      if (e < c->nscopes && c->scopes[e].def_node == def) {
        c->scopes[e].is_transplanted_source = 1;
        if (anode >= 0) {
          int owner = anode < c->node_cap && c->node_cbody[anode] >= 0 ? c->node_cbody[anode] : mod_id;
          if (owner == mod_id) {
            ElabEntry ee = { .cls = mod_id, .sg = 0, .kind = w ? LR_WRITER : LR_READER, .node = anode, .name = nt_str(nt, def, "name") };
            elab_attr_scope(c, &ee, e);
          }
        }
      }
      mod = &c->classes[mod_id];
    }
  }
}
static int extend_class_with(Compiler *c, int ci, int mod_id, int inherited, int prepend, int plain, int *cells, int body_ext) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  ensure_module_attr_defs(c, mod_id);
  int did_clone = 0;
  int snap = c->nscopes;
  int *made = sp_xcalloc((size_t)(snap > 0 ? snap : 1), sizeof(int));
  for (int ms = 0; ms < snap; ms++) {
    Scope *src = &c->scopes[ms];
    /* Only transplant instance methods; self.* on the module stay on it.
       A module_function method is registered class-level on the module
       but is an instance method of it too, so `extend` hands it to the
       extending class like any other; skipped, a bare call to it from
       one of that class's own class methods fell to the INSTANCE copy an
       `include` of the same module had made, with the class object cast
       to an instance pointer (#4648). */
    if (src->class_id != mod_id || (src->is_cmethod && !src->is_module_function) || !src->name) continue;
    /* an accessor the singleton class declares itself (`class << self;
       attr_reader :x`) answers before any module the class extends; only a
       singleton prepend goes in front of it */
    if (!prepend && comp_sg_accessor_own(c, ci, src->name)) continue;
    /* a hidden copy the module holds comes over under one of ci's own
       hidden names, in front of nothing (include_chain_copy), unless a
       module extended before brought the same one */
    char hidden[256];
    if (src->shadow) {
      int have = mixin_copy_held(c, ci, src, snap, LR_EXTEND);
      if (have >= 0) { made[ms] = have + 1; continue; }
      mixin_shadow_name(c, ci, src, hidden, sizeof hidden);
      specialize_cmethod_for(c, ms, hidden, mod_id, ci, 0, -1);
      int cp = comp_cmethod_in_class(c, ci, hidden);
      if (cp >= 0) { c->scopes[cp].is_extend_copy = prepend ? 2 : 1; made[ms] = cp + 1; }
      c->scopes[ms].is_transplanted_source = 1;
      did_clone = 1;
      continue;
    }
    int own = comp_cmethod_in_class(c, ci, src->name);
    if (own >= 0 && inherited) continue;
    /* a later version of a method of the module's: a version of the
       earlier one's copy, by its name (mixin_prev_version) */
    int prev = plain ? -1 : mixin_prev_version(c, mod_id, ms, made);
    int ver = prev >= 0 && !c->scopes[prev].shadow && sp_streq(c->scopes[prev].name, src->name);
    /* (a guarded copy's: under its hidden name, with its guard) */
    int gver = !ver && prev >= 0 && c->scopes[prev].mixin_guarded && sp_streq(comp_scope_user_name(&c->scopes[prev]), src->name);
    if (ver || gver) own = -1;
    /* The class's own class method comes first, and a module it extends
       sits behind it: a super in the own method reaches the module's,
       copied in under a shadow name, in front of any module extended
       earlier. So does a call that meets the module's version before the
       own method replaces it: the call plan maps that version to the copy
       (mixin_reached_behind_own). With neither, nothing can reach the copy. */
    char *own_name = NULL;
    int guard = 0, behind_mi = -1;
    int dm = cells ? mixin_def_module(c, src) : -1;
    int cell_owner = dm >= 0 && dm < c->nclasses ? dm : mod_id;
    char behind[256] = "";
    if (own >= 0 && (!c->scopes[own].is_extend_copy || c->scopes[own].is_extend_copy == 2) && !prepend) {
      ClassInfo *cif = &c->classes[ci];
      /* A singleton prepend (is_extend_copy == 2) sits ahead of both the
         class's own def and any extended module; walk past any prepends and
         the class's own def so a later extend inserts right behind them in
         Ruby's singleton MRO. */
      int anchor = own, anchor_next = -1;
      int max_steps = cif->nprep_chain + 1;
      for (int step = 0; step < max_steps && c->scopes[anchor].is_extend_copy == 2; step++) {
        const char *nn = cprep_chain_next_name(cif, c->scopes[anchor].name);
        int next = nn ? comp_cmethod_in_class(c, ci, nn) : -1;
        if (next < 0 || c->scopes[next].is_extend_copy == 1) { anchor_next = next; break; }
        anchor = next;
      }
      if (anchor_next < 0) {
        const char *nn = cprep_chain_next_name(cif, c->scopes[anchor].name);
        if (nn) anchor_next = comp_cmethod_in_class(c, ci, nn);
      }
      if (!c->scopes[anchor].is_extend_copy) extend_alias_refuse_own(c, mod_id, ci, src->name);
      else if (c->scopes[anchor].is_extend_copy == 2) {
        /* Preserve E's captured body for any alias of src->name on mod_id
           when a singleton prepend occupies src->name on ci. */
        ClassInfo *mm = &c->classes[mod_id];
        for (int ak = 0; ak < mm->naliases; ak++) {
          if ((mm->alias_sg && mm->alias_sg[ak]) || !mm->alias_new[ak] || !mm->alias_old[ak] ||
              !sp_streq(mm->alias_old[ak], src->name))
            continue;
          char aname[256];
          snprintf(aname, sizeof aname, "%s", mm->alias_new[ak]);
          int aown = comp_cmethod_in_class(c, ci, aname);
          if (aown >= 0 && c->scopes[aown].is_extend_copy != 1) continue;
          int aguard = 0, abehind_mi = -1;
          if (aown >= 0) {
            extend_supersede_copy(c, ci, mod_id, ms, aown, aname, 0, cells, cell_owner, &aguard, &abehind_mi);
          } else if (cells) {
            if (c->classes[ci].parent >= 0)
              abehind_mi = comp_cmethod_in_chain(c, c->classes[ci].parent, aname, NULL);
            if (abehind_mi < 0) abehind_mi = cmethod_super_behind(c, ci, aname, src->def_node, NULL);
            if (abehind_mi >= 0) aguard = prepend_cell(c, &cells[cell_owner]);
          }
          src = &c->scopes[ms];  /* realloc-safe */
          mm = &c->classes[mod_id];
          cif = &c->classes[ci];
          specialize_cmethod_for(c, ms, aname, mod_id, ci, aguard, abehind_mi);
          src = &c->scopes[ms];
          mm = &c->classes[mod_id];
          cif = &c->classes[ci];
          int acp = comp_cmethod_in_class(c, ci, aname);
          if (acp >= 0) {
            c->scopes[acp].is_extend_copy = 1;
            comp_cmethod_extend_vis_set(&c->classes[ci], aname, comp_method_vis(mm, aname));
          }
        }
      }
      if (!mixin_reached_behind_own(c, ci, 1, own, ms)) continue;
      if (cells) {
        if (anchor_next >= 0) behind_mi = anchor_next;
        else if (c->classes[ci].parent >= 0)
          behind_mi = comp_cmethod_in_chain(c, c->classes[ci].parent, src->name, NULL);
        if (behind_mi < 0) behind_mi = cmethod_super_behind(c, ci, src->name, src->def_node, NULL);
        src = &c->scopes[ms];  /* realloc-safe */
        cif = &c->classes[ci];
        if (behind_mi >= 0) guard = prepend_cell(c, &cells[cell_owner]);
      }
      snprintf(behind, sizeof behind, "__inc %d %s", cif->prep_shadow_count++, src->name);
      cprep_chain_retarget(cif, c->scopes[anchor].name, behind);
      comp_cprep_chain_add(cif, c->scopes[anchor].name, behind);
      /* aside while the copy takes the name, then back */
      own_name = c->scopes[own].name;
      c->scopes[own].name = sp_xstrdup("\x01own");
      comp_touch_scope_shape(c, c->scopes[own].idx);
    }
    else if (own >= 0) {
      /* An earlier extend put this name here. The later module comes first
         among the singleton's ancestors, so it supersedes: the earlier copy
         takes a shadow name, carrying its own super target with it, and a
         super in this module's copy reaches it, as include does (#3731).
         A prepended module supersedes the class's own method so. */
      extend_supersede_copy(c, ci, mod_id, ms, own, src->name, prepend, cells, cell_owner, &guard, &behind_mi);
      src = &c->scopes[ms];
    }
    else if (!ver && !gver && cells && c->classes[ci].parent >= 0 &&
             (behind_mi = comp_cmethod_in_chain(c, c->classes[ci].parent, src->name, NULL)) >= 0 &&
             !(body_ext && cmethod_reaches_class_ivar(c, behind_mi, c->scopes[behind_mi].class_id, 0))) {
      /* no class method of the class's own, but one it inherits: until the
         reopening's statement has run, a call reaches that one, which the
         copy's super reaches */
      guard = prepend_cell(c, &cells[cell_owner]);
      /* (one that reads class-level @ivars, ci's when it runs with self ci: ci's copy of it, behind the name) */
      if (cmethod_reaches_class_ivar(c, behind_mi, c->scopes[behind_mi].class_id, 0)) {
        int cp = cmethod_copy_behind_extend(c, behind_mi, c->scopes[behind_mi].class_id, ci, src->name);
        if (cp >= 0) behind_mi = cp;
        src = &c->scopes[ms];
      }
    }
    else if (!ver && !gver && cells && body_ext) {
      /* method-body extend with no class method behind it, or an inherited one that reads class-level @ivars
         (which are ci's when it runs with self ci): a super stand-in so the guard entry's else arm raises
         NoMethodError / calls method_missing / runs the inherited method until the body runs */
      char uname[256], ivar[260];
      snprintf(uname, sizeof uname, "%s", src->name);
      snprintf(ivar, sizeof ivar, "@%s", uname);
      int reader = comp_is_sg_reader(&c->classes[ci], uname) && comp_is_sg_civ(&c->classes[ci], uname);
      behind_mi = cmethod_super_behind(c, ci, uname, src->def_node, reader ? ivar : NULL);
      /* (its super runs a parent's method with self ci, whose class-level @ivars are ci's: a copy of that method
         in ci behind the stand-in, which the stand-in's super reaches, as specialize_super_cmethod makes for a
         class's own super) */
      int par = behind_mi >= 0 && !reader ? comp_super_parent(c, ci, 1) : -1;
      MethodLookup pml = { .def_class = -1 };
      int pm = par >= 0 ? call_target(c, -1, par, uname, CT_CMETHOD | CT_REACH, &pml) : -1;
      if (pm >= 0 && pml.def_class >= 0 && !scope_body_has_super(c, pm) && cmethod_reaches_class_ivar(c, pm, pml.def_class, 0)) {
        char inc[256];
        snprintf(inc, sizeof inc, "__inc %d %s", c->classes[ci].prep_shadow_count++, uname);
        specialize_cmethod_for(c, pm, NULL, pml.def_class, ci, 0, -1);
        int cp = comp_cmethod_in_class(c, ci, uname);
        if (cp >= 0 && cp != behind_mi) {
          free(c->scopes[cp].name);
          c->scopes[cp].name = sp_xstrdup(inc);
          comp_touch_scope_shape(c, c->scopes[cp].idx);
          comp_scope_set_shadow(c, cp, SHADOW_INC, uname);
          comp_cprep_chain_add(&c->classes[ci], c->scopes[behind_mi].name, inc);
        }
      }
      src = &c->scopes[ms];
      if (behind_mi >= 0) guard = prepend_cell(c, &cells[cell_owner]);
    }
    /* Always a clone re-walked against `ci`, as include does: a shared
       body kept the module's attribution, so `self`, the block and the
       parameter types resolved against the module, not the class.
       The ivars the body names become class-level ivars of the
       extending class, and their storage is declared from its ivar
       list -- register them even when nothing assigns one there. */
    { const NodeTable *nt2 = c->nt;
      NT_FOREACH_KIND(nt2, NK_InstanceVariableReadNode, ivid)
        if (c->nscope[ivid] == ms && nt_str(nt2, ivid, "name"))
          comp_ivar_intern(&c->classes[ci], nt_str(nt2, ivid, "name"), IVS_CLASS);
      NT_FOREACH_KIND(nt2, NK_InstanceVariableWriteNode, ivid)
        if (c->nscope[ivid] == ms && nt_str(nt2, ivid, "name"))
          comp_ivar_intern(&c->classes[ci], nt_str(nt2, ivid, "name"), IVS_CLASS);
      /* `@memo ||= v` / `&&=` / `+=` name the ivar too, and may be
         the body's only mention of it */
      static const NodeKind ow[] = { NK_InstanceVariableOrWriteNode,
                                     NK_InstanceVariableAndWriteNode,
                                     NK_InstanceVariableOperatorWriteNode };
      for (int k = 0; k < 3; k++)
        NT_FOREACH_KIND(nt2, ow[k], ivid)
          if (c->nscope[ivid] == ms && nt_str(nt2, ivid, "name"))
            comp_ivar_intern(&c->classes[ci], nt_str(nt2, ivid, "name"), IVS_CLASS); }
    int vat = c->nscopes;
    if (gver) {
      char vname[256];
      snprintf(vname, sizeof vname, "%s", c->scopes[prev].name);
      cmethod_copy_into(c, ms, vname, mod_id, ci, c->scopes[prev].mixin_guarded, c->scopes[prev].guard_behind);
      comp_scope_copy_shadow(c, vat, prev, NULL);
    }
    else if (ver) cmethod_copy_into(c, ms, src->name, mod_id, ci, 0, -1);
    else specialize_cmethod_for(c, ms, NULL, mod_id, ci, guard, behind_mi);
    src = &c->scopes[ms];  /* realloc-safe */
    { int cp = gver ? vat : comp_cmethod_in_class(c, ci, src->name);
      if (cp >= 0) {
        c->scopes[cp].is_extend_copy = prepend ? 2 : 1;
        if (guard && body_ext) c->scopes[cp].mixin_conditional = 1;
        made[ms] = cp + 1;
      }
      /* The copy keeps the module's visibility, and a later extend wins. A
         copy behind the class's own method leaves the name's visibility to
         that method: a call reaches the copy only by the module's version
         (elab_version_met), and the tables hold one visibility per name. */
      if (cp >= 0 && !own_name)
        comp_cmethod_extend_vis_set(&c->classes[ci], src->name, src->is_module_function && ci != mod_id
                                    ? SP_VIS_PRIVATE : comp_method_vis_in_chain(c, mod_id, src->name));
      if (own_name) {
        if (cp >= 0) { free(c->scopes[cp].name); c->scopes[cp].name = sp_xstrdup(behind); comp_touch_scope_shape(c, c->scopes[cp].idx); comp_scope_set_shadow(c, cp, SHADOW_INC, src->name); }
        free(c->scopes[own].name);
        c->scopes[own].name = own_name;
        comp_touch_scope_shape(c, c->scopes[own].idx);
      } }
    if (guard && !own_name) prepend_copy_name(c, comp_cmethod_in_class(c, ci, src->name));
    did_clone = 1;
    /* a module_function stays callable on the module itself
       (`Coordinates.countdown(1)`), so its source is not dead */
    if (!src->is_module_function) src->is_transplanted_source = 1;
  }
  /* an instance alias of the module is the class's class method too (the
     class side reads it, resolve_alias_side), with the module's visibility
     of it: `private :b`, or `module_function :b` of the alias */
  ClassInfo *m = &c->classes[mod_id];
  for (int i = 0; i < m->naliases && !inherited; i++) {
    if ((m->alias_sg && m->alias_sg[i]) || !m->alias_new[i] || comp_cmethod_in_class(c, ci, m->alias_new[i]) >= 0) continue;
    int v = comp_method_vis(m, m->alias_new[i]);
    if (v != SP_VIS_PUBLIC) comp_cmethod_extend_vis_set(&c->classes[ci], m->alias_new[i], v);
  }
  include_chain_copy(c, ci, mod_id, made, snap, 1);
  free(made);
  mtab_leave(c);
  return did_clone;
}

static int class_is_root(Compiler *c, int ci) {
  ClassInfo *k = &c->classes[ci];
  if (k->is_native_class || is_builtin_reopen(k->name) || comp_class_is_module(c, k)) return 0;
  if (k->parent < 0) return 1;
  ClassInfo *p = &c->classes[k->parent];
  return p->is_native_class || is_builtin_reopen(p->name);
}

/* For each class, find `extend M` declarations and transplant M's instance
   methods as class methods (is_cmethod=1) so they are callable as C.m. */
/* The module a constant argument of `extend` names, or -1. */
static int extend_arg_module(Compiler *c, int arg) {
  const NodeTable *nt = c->nt;
  NodeKind ak = nt_kind(nt, arg);
  const char *mname = NULL;
  if (ak == NK_ConstantReadNode) mname = nt_str(nt, arg, "name");
  else if (ak == NK_ConstantPathNode) mname = nt_str(nt, arg, "name");
  return mname ? const_node_class_index(c, arg) : -1;
}

/* Whether a body of class ci has a bare `extend` naming mod_id. */
static int class_extends_module(Compiler *c, int ci, int mod_id) {
  const NodeTable *nt = c->nt;
  int nb = 0;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  for (int b = 0; b < nb; b++) {
    int n = 0;
    const int *stmts = ob[b].body >= 0 ? nt_arr(nt, ob[b].body, "body", &n) : NULL;
    for (int k = 0; k < n; k++) {
      int s = stmts[k];
      if (nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "receiver") >= 0) continue;
      const char *nm = nt_str(nt, s, "name");
      if (!nm || !is_extend_name(nm)) continue;
      int an; const int *args = nt_call_args(nt, s, &an);
      for (int j = 0; j < an; j++)
        if (extend_arg_module(c, args[j]) == mod_id) return 1;
    }
  }
  return 0;
}

/* The modules a module prepends in its bodies, front first, as the
   module's ancestors list them: `prepend A, B` puts A before B, and a later
   `prepend C` goes in front of both; so does the `class Module` reopening,
   a class whose prepends go in front of its copies on every class and
   module (register_extends). At most `max`; returns the count. */
static int module_prepend_list(Compiler *c, int mod_id, int *out, int max) {
  if (mod_id < 0 || (!comp_class_is_module(c, &c->classes[mod_id]) && mod_id != module_reopen_class(c))) return 0;
  int n = 0, nmx = 0, nb = 0;
  const LrMixin *mx = elab_class_mixins(c, mod_id, &nmx);
  const LrOpen *ob = nmx ? elab_class_bodies(c, mod_id, &nb) : NULL;
  /* the record has a call's arguments the last first: each goes in front */
  for (int i = 0; i < nmx && n < max; i++) {
    int in = 0;
    for (int b = 0; b < nb && !in && mx[i].kind == LR_PREPEND && mx[i].applied; b++) in = mx[i].open == ob[b].node;
    if (!in && mx[i].kind == LR_PREPEND && mx[i].applied && nt_int(c->nt, mx[i].node, "mixin_by_record", 0)) in = 1;
    int pm = in ? elab_mixin_module(c, &mx[i]) : -1;
    if (pm < 0 || pm == mod_id) continue;
    memmove(out + 1, out, sizeof(int) * (size_t)n);
    out[0] = pm;
    n++;
  }
  return n;
}

/* Conditional non-body `extend` / singleton `prepend` calls that may not run
   carry their own ancestry cell (`mixin_anc_cell`), matching
   `mixin_ancestry_cells` for `include`/`prepend`, so leaf classes that also
   method-body-extend an overlapping module combine ancestor and leaf runtime
   guards rather than omitting the ancestor extension. */
static void extend_ancestry_cells(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int ci = 0; ci < c->nclasses; ci++) {
    const ClassInfo *k = &c->classes[ci];
    if (!k->name || builtin_class_id(k->name) || is_builtin_reopen_name(k->name) ||
        is_builtin_module_name(k->name) || sp_streq(k->name, CLASS_REOPEN_NAME)) continue;
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
    for (int i = 0; i < nmx; i++) {
      const LrMixin *m = &mx[i];
      if ((m->kind != LR_EXTEND && m->kind != LR_SG_PREPEND) || m->body > 0 ||
          !(m->cond || m->may || !m->applied) || m->unplaced || m->node < 0 ||
          nt_int(nt, m->node, "mixin_anc_cell", 0)) continue;
      int mod = elab_mixin_module(c, m);
      if (mod < 0 || mod >= c->nclasses || !comp_class_is_module(c, &c->classes[mod])) continue;
      int list = elab_conditional_mixin_list(c, m);
      if (list < 0 || !list_has_stmt(nt, list, m->node)) continue;
      int tf = -1, tr = 0;
      elab_top_place(c, m->node, &tf, &tr);
      if (tf < 0) continue;
      int cell = 0;
      prepend_cell(c, &cell);
      prepend_cell_write_at(c, m->node, list, m->node, cell, 1);
      nt_node_set_int(nt, m->node, "mixin_anc_cell", cell);
    }
  }
}

/* Mark every module reachable from `start` via include/prepend closures. */
static void mark_mod_closure(Compiler *c, int start, unsigned char *seen, int *stk) {
  if (start < 0 || start >= c->nclasses) return;
  int top = 0;
  seen[start] = 1;
  stk[top++] = start;
  while (top > 0) {
    int cur = stk[--top];
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, cur, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      int sub = elab_mixin_module(c, &mx[i]);
      if (sub >= 0 && sub < c->nclasses && !seen[sub]) { seen[sub] = 1; stk[top++] = sub; }
    }
    const ClassInfo *km = &c->classes[cur];
    for (int i = 0; i < km->nincluded_mods; i++) {
      int sub = km->included_mods[i];
      if (sub >= 0 && sub < c->nclasses && !seen[sub]) { seen[sub] = 1; stk[top++] = sub; }
    }
    for (int i = 0; i < km->nprepended_mods; i++) {
      int sub = km->prepended_mods[i];
      if (sub >= 0 && sub < c->nclasses && !seen[sub]) { seen[sub] = 1; stk[top++] = sub; }
    }
  }
}

/* Do modules m1 and m2 share any module in their include/prepend closures? */
static int mods_share_module(Compiler *c, int m1, int m2) {
  if (m1 < 0 || m1 >= c->nclasses || m2 < 0 || m2 >= c->nclasses) return 0;
  if (m1 == m2) return 1;
  unsigned char *seen1 = sp_xcalloc((size_t)c->nclasses, 1);
  unsigned char *seen2 = sp_xcalloc((size_t)c->nclasses, 1);
  int *stk = sp_xmalloc(sizeof(int) * (size_t)c->nclasses);
  mark_mod_closure(c, m1, seen1, stk);
  mark_mod_closure(c, m2, seen2, stk);
  int hit = 0;
  for (int i = 0; i < c->nclasses; i++) {
    if (seen1[i] && seen2[i]) { hit = 1; break; }
  }
  free(seen1);
  free(seen2);
  free(stk);
  return hit;
}

/* Does `ci` or any class in its superclass chain (including Object /
   BasicObject) have a conditional/unapplied non-body `extend` or singleton
   `prepend` overlapping `mod` that lacks a runtime `mixin_anc_cell`? */
static int body_extend_ancestor_unguarded(Compiler *c, int ci, int mod) {
  int chain[68], nc = 0, seen_obj = 0, seen_bo = 0;
  int obj_ci = comp_core_class(c, CORE_OBJECT), bo_ci = comp_core_class(c, CORE_BASIC_OBJECT);
  for (int k = ci, d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++) {
    chain[nc++] = k;
    if (k == obj_ci) seen_obj = 1;
    if (k == bo_ci) seen_bo = 1;
  }
  if (ci >= 0 && ci < c->nclasses && !comp_class_is_module(c, &c->classes[ci])) {
    if (obj_ci >= 0 && !seen_obj && !class_is_blank_slate(c, ci)) chain[nc++] = obj_ci;
    if (bo_ci >= 0 && !seen_bo) chain[nc++] = bo_ci;
  }
  for (int i = 0; i < nc; i++) {
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, chain[i], &nmx);
    for (int j = 0; j < nmx; j++) {
      if (mx[j].body > 0 || (mx[j].kind != LR_EXTEND && mx[j].kind != LR_SG_PREPEND)) continue;
      if (!mx[j].cond && !mx[j].may && !mx[j].unplaced && mx[j].applied) continue;
      int cell = mx[j].node >= 0 ? (int)nt_int(c->nt, mx[j].node, "mixin_anc_cell", 0) : 0;
      if (cell > 0 && cell <= c->n_prepend_cells) continue;
      int em = elab_mixin_module(c, &mx[j]);
      if (em >= 0 && !mods_share_module(c, mod, em)) continue;
      return 1;
    }
  }
  return 0;
}

/* Is constant reference `ref` (an argument of method-body `extend` call
   `call_id`, or a parent segment of one) either runtime-checked before
   activation or statically guaranteed present before the enclosing method
   can execute? */
static int body_extend_const_ref_ok(Compiler *c, int call_id, int ref, int depth) {
  if (ref < 0 || depth > 32) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, ref);
  if (!nt_is_const_ref_kind(k)) return 0;
  if (k == NK_ConstantPathNode) {
    int par = nt_ref(nt, ref, "parent");
    if (par >= 0 && !body_extend_const_ref_ok(c, call_id, par, depth + 1)) return 0;
  }
  ConstReadEffect ce = an_const_read_effect(c, ref);
  if (ce.class_presence) return 1;
  LocalVar *lv = comp_const_at(c, ref);
  LoadPoint mp = elab_point_from(c, ref);
  if (lv) {
    if (lv->const_early)
      return k != NK_ConstantPathNode || const_path_reaches_leaf_const(c, ref);
    if (mp.region < 0) return 0;
    int early = 0, first = elab_const_first_write(c, lv->name, &early);
    if (early || first < 0) return 0;
    LoadPoint dp = elab_point_done(c, first);
    return dp.region == 0 && !elab_point_may(c, first) && !elab_in_method_body(c, first) &&
           elab_cmp(dp, mp) == PROG_BEFORE;
  }
  int ci = const_node_class_index(c, ref);
  if (ci < 0 || ci >= c->nclasses) return 0;
  const ClassInfo *ki = &c->classes[ci];
  if (ki->is_builtin_const || (ki->name && (builtin_class_id(ki->name) ||
      is_builtin_module_name(ki->name) || is_builtin_exception_name(ki->name))))
    return 1;
  const Scope *sc = comp_scope_of(c, call_id);
  for (int own = sc ? sc->class_id : -1; own >= 0; own = c->classes[own].enclosing_class)
    if (own == ci) return 1;
  if (mp.region < 0) return 0;
  int def = ki->def_node;
  if (def >= 0) {
    NodeKind dk = nt_kind(nt, def);
    LoadPoint dp = (dk == NK_ConstantWriteNode || dk == NK_ConstantPathWriteNode)
                     ? elab_point_done(c, def) : elab_point_of(c, def);
    if (dp.region == 0 && !elab_point_may(c, def) && !elab_in_method_body(c, def) &&
        elab_cmp(dp, mp) == PROG_BEFORE)
      return 1;
  }
  int nb = 0;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  for (int i = 0; i < nb; i++) {
    int h = ob[i].node;
    if (h < 0 || !nt_is_class_or_mod_kind(nt_kind(nt, h))) continue;
    LoadPoint hp = elab_point_of(c, h);
    if (hp.region == 0 && !elab_point_may(c, h) && !elab_in_method_body(c, h) &&
        elab_cmp(hp, mp) == PROG_BEFORE)
      return 1;
  }
  return 0;
}

static int body_extend_args_ok(Compiler *c, int call_id) {
  int ac = 0;
  const int *av = nt_call_args(c->nt, call_id, &ac);
  if (ac <= 0 || !av) return 0;
  for (int i = 0; i < ac; i++)
    if (!body_extend_const_ref_ok(c, call_id, av[i], 0)) return 0;
  return 1;
}

static void sn_begin(void);
static void sn_end(void);

typedef struct {
  int idx, own_bi, fbody, list, conditional;
  long long key;
} ExtRaw;
static int ext_raw_cmp(const void *a, const void *b) {
  const ExtRaw *x = a, *y = b;
  if (x->key != y->key) return x->key < y->key ? -1 : 1;
  return (x->idx > y->idx) - (x->idx < y->idx);
}
typedef struct {
  int stmt, ref, mod, kind, list, conditional, body, open, fbody, own_bi;
} ExtMix;
/* All singleton mixins (extend / singleton_class.prepend / class << self /
   class << K / K.extend / method-body extends / bsm_mixin) of class ci, in
   exact load execution order (elab_sort_key), deduplicated against ci's own
   bodies and expanded with module_prepend_list. */
/* Is statement stmt reached from the class body list `body` only through the arms of conditions (if, unless, a
   ternary, `&&`, `||`, parentheses): no loop, block, rescue or other construct between? */
static int ext_under_branches(Compiler *c, int stmt, int body) {
  const int *par = comp_parent_map(c);
  if (!par || body < 0) return 0;
  for (int n = par[stmt], d = 0; n >= 0 && d < 64; n = par[n], d++) {
    if (n == body) return 1;
    switch (nt_kind(c->nt, n)) {
      case NK_StatementsNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_ParenthesesNode:
      case NK_AndNode: case NK_OrNode: break;
      default: return 0;
    }
  }
  return 0;
}
static ExtMix *class_extend_mixins(Compiler *c, int ci, const LrOpen *ob, int nb, int *n) {
  int nmx = 0;
  const LrMixin *mx = elab_class_mixins(c, ci, &nmx);
  if (!nmx) { *n = 0; return NULL; }
  ExtRaw *raw = sp_xmalloc(sizeof *raw * (size_t)nmx);
  int nraw = 0;
  for (int i = 0; i < nmx; i++) {
    if (mx[i].kind != LR_EXTEND && mx[i].kind != LR_SG_PREPEND) continue;
    int own_bi = -1;
    if (mx[i].open >= 0)
      for (int b = 0; b < nb && own_bi < 0; b++)
        if (ob[b].node == mx[i].open) own_bi = b;
    int foreign = own_bi < 0;
    if (foreign && !nt_int(c->nt, mx[i].node, "mixin_by_record", 0)) continue;
    int fbody = own_bi >= 0 ? ob[own_bi].body
              : mx[i].open >= 0 ? elab_stmt_list(c, mx[i].node, NULL) : -1;
    int list = fbody;
    if (!mx[i].applied) {
      /* (a method-body extend, or a class-body one under a condition, `extend M if c`: not one in a loop or a block,
         which may run several times or none, ext_under_branches) */
      /* (an extend in a block a method of the class's runs, or may run: the class would lack the module's methods) */
      if (mx[i].kind == LR_EXTEND && mx[i].body <= 0 && elab_mixin_block_run(c, &mx[i]) != ELAB_MIXBLK_NONE)
        unsupported_feature(c, mx[i].node, "extend in a block given to a method of the class; write it as a statement of "
                                           "the class body (see docs/limitations.md)");
      if (mx[i].kind != LR_EXTEND || (mx[i].body <= 0 && !ext_under_branches(c, mx[i].node, fbody))) continue;
      list = elab_conditional_mixin_list(c, &mx[i]);
      if (list < 0 || ci == comp_core_class(c, CORE_STRING)) continue;
    }
    long long skey = nt_int(c->nt, mx[i].node, "bsm_mixin", 0) ? (1LL << 60) + i : elab_sort_key(c, mx[i].node);
    raw[nraw++] = (ExtRaw){ i, own_bi, fbody, list, !mx[i].applied, skey };
  }
  if (nraw > 1) qsort(raw, (size_t)nraw, sizeof *raw, ext_raw_cmp);
  ExtMix *v = NULL;
  int k = 0, cap = 0;
  for (int r = 0; r < nraw; r++) {
    int i = raw[r].idx;
    int mod = elab_mixin_module(c, &mx[i]), pre[64], np = 0;
    if (mod < 0) mod = -1;
    np = module_prepend_list(c, mod, pre, 64);
    if (k + 1 + np > cap) {
      cap = (k + 1 + np) * 2;
      v = sp_xrealloc(v, sizeof *v * (size_t)cap);
    }
    v[k++] = (ExtMix){ mx[i].node, mx[i].ref, mod, mx[i].kind, raw[r].list, raw[r].conditional,
                       mx[i].body, mx[i].open, raw[r].fbody, raw[r].own_bi };
    for (int q = np - 1; q >= 0; q--)
      v[k++] = (ExtMix){ mx[i].node, -1, pre[q], mx[i].kind, raw[r].list, raw[r].conditional,
                         mx[i].body, mx[i].open, raw[r].fbody, raw[r].own_bi };
  }
  free(raw);
  *n = k;
  return v;
}

void register_extends(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  g_list_has_c = c;
  /* (each copy asks of a class method's body, cmethod_needs_specialization:
     by its scope's chain of nodes, as specialize_inherited_cls_new's do,
     where each step scanned the node table) */
  sn_begin();
  int did_clone = 0;
  cell_writes_defer(c);
  extend_ancestry_cells(c);
  int cls_mod = comp_core_class(c, CORE_CLASS_REOPEN), mod_mod = module_reopen_class(c);
  int nseen = 0, nuncond = 0, nseen_prep = 0, capseen = 8, capseen_prep = 8;
  int *seen = sp_xmalloc(sizeof(int) * (size_t)capseen);
  int *uncond_seen = sp_xmalloc(sizeof(int) * (size_t)capseen);
  int *seen_prep = sp_xmalloc(sizeof(int) * (size_t)capseen_prep);
  for (int ci = 0; ci < c->nclasses; ci++) {
   nseen = 0;
   nuncond = 0;
   nseen_prep = 0;
   /* Class's own methods first: a module the class extends sits in front
      of Class among the singleton's ancestors, so its copies, made after,
      take the place of these */
   /* Module's methods first, behind Class's: every class and module is a
      Module, so a reopening's methods answer on each of them (the class
      value's, which its subclasses inherit, and each module's) */
   if (mod_mod >= 0 && (ci == mod_mod || ci == cls_mod || class_is_root(c, ci) ||
                        (comp_class_is_module(c, &c->classes[ci]) && !sp_streq(c->classes[ci].name, CLASS_REOPEN_NAME)))) {
     did_clone |= extend_class_with(c, ci, mod_mod, 0, 0, 0, NULL, 0);
     int pre[64];
     int np = module_prepend_list(c, mod_mod, pre, 64);
     for (int q = np - 1; q >= 0; q--) did_clone |= extend_class_with(c, ci, pre[q], 0, 0, 0, NULL, 0);
   }
   /* (not the Module reopening itself: its copies stand for a builtin module's, class_reopen_cmethod) */
   if (cls_mod >= 0 && (ci == cls_mod || (class_is_root(c, ci) && ci != mod_mod))) {
     did_clone |= extend_class_with(c, ci, cls_mod, 0, 0, 0, NULL, 0);
     /* `class Class; prepend P; end`: P in front of the reopening, as an
        `extend` of it would put it (see body_mixins) */
     int pre[64];
     int np = module_prepend_list(c, cls_mod, pre, 64);
     for (int q = np - 1; q >= 0; q--) did_clone |= extend_class_with(c, ci, pre[q], 0, 0, 0, NULL, 0);
   }
   /* All singleton mixins of ci across own bodies, `class << self`, `class << K`,
      `K.extend`, `K.singleton_class.include/prepend`, and method-body extends,
      processed in exact load execution order so interleaved mixins keep Ruby's
      precedence without double-processing own-body `singleton_class.*`. */
   int nb = 0, n = 0;
   const LrOpen *ob = elab_class_bodies(c, ci, &nb);
   ExtMix *mx = class_extend_mixins(c, ci, ob, nb, &n);
   int stmt_late = -2;
   int *cells = NULL, body_stmt_guarded = 0, body_stmt_declined = 0, first_write = -1;
   for (int j = 0; j < n; j++) {
      int s = mx[j].stmt, mod_id = mx[j].mod;
      int is_body = mx[j].body > 0;
      int body = mx[j].fbody;
      int own_bi = mx[j].own_bi;
      /* Comparable, a builtin module with no class of its own, put on the
         singleton chain unconditionally: the class (and each subclass) is
         then a Comparable itself, `K.is_a?(Comparable)` */
      if (mod_id < 0 && !is_body && !mx[j].conditional && mx[j].ref >= 0 &&
          nt_is_const_ref_kind(nt_kind(c->nt, mx[j].ref)) && is_comparable_module_name(key_name(c, mx[j].ref)))
        c->classes[ci].cmp_extended = 1;
      /* (a class-body extend under a condition the run decides: its copies are guarded by a cell set in the list it
         runs in, as a method-body extend's are) */
      int cond_stmt = !is_body && mx[j].conditional;
      int list = is_body || cond_stmt ? mx[j].list : body;
      int set_list = list;
      if (!is_body && !list_has_stmt(c->nt, set_list, s)) {
        int actual = elab_stmt_list(c, s, NULL);
        if (actual >= 0) set_list = actual;
      }
      int has_stmt = list_has_stmt(c->nt, set_list, s);
      if (j == 0 || mx[j - 1].stmt != s) {
        stmt_late = -2;
        body_stmt_declined = 0;
        first_write = -1;
        if (is_body) {
          if (!has_stmt || mixin_body_late_stmt(c, ci, body) < 0 || !body_extend_args_ok(c, s))
            body_stmt_declined = 1;
          for (int q = j; q < n && mx[q].stmt == s && !body_stmt_declined; q++)
            if (mx[q].mod >= 0 && body_extend_ancestor_unguarded(c, ci, mx[q].mod))
              body_stmt_declined = 1;
          if (body_stmt_declined)
            nt_node_set_int((NodeTable *)c->nt, s, "body_extend_declined", 1);
        }
      }
      if (is_body && body_stmt_declined) continue;
      /* extending a module the class already extends, or one such a module
         brings, is a no-op: it stays where it was, and a second copy in
         front would hide the later one. A singleton prepend sits ahead of the
         class itself, so an earlier extend of the same module does not
         suppress the first prepend (while a prior prepend covers both). */
      int sprep = mx[j].kind == LR_SG_PREPEND;
      int again = mod_id < 0 || mixin_already_brought(c, ci, mod_id, LR_EXTEND,
                                                      sprep ? seen_prep : seen,
                                                      sprep ? nseen_prep : nseen, NULL, -1);
      int uncond_again = mod_id < 0 || mixin_already_brought(c, ci, mod_id, LR_EXTEND, uncond_seen, nuncond, NULL, -1);
      /* An ordinary class-body extend must not be dropped as a repeat when
         only a guarded method-body extend brought the module and we cannot
         place a cell write at its statement. */
      if (!is_body && again && !uncond_again && !has_stmt) again = 0;
      int jlate = stmt_late;
      if (is_body) jlate = mixin_body_late_stmt(c, ci, body);
      if (!again) {
        if (nseen == capseen || nuncond == capseen) {
          capseen *= 2;
          seen = sp_xrealloc(seen, sizeof(int) * (size_t)capseen);
          uncond_seen = sp_xrealloc(uncond_seen, sizeof(int) * (size_t)capseen);
        }
        seen[nseen++] = mod_id;
        if (sprep) {
          if (nseen_prep == capseen_prep) {
            capseen_prep *= 2;
            seen_prep = sp_xrealloc(seen_prep, sizeof(int) * (size_t)capseen_prep);
          }
          seen_prep[nseen_prep++] = mod_id;
        }
        { ClassInfo *xc = &c->classes[ci];
          int dup_ext = 0;
          for (int e = 0; e < xc->nextended_mods && !dup_ext; e++) dup_ext = xc->extended_mods[e] == mod_id;
          if (!dup_ext) {
            SP_VEC_ENSURE(xc->extended_mods, xc->cextended_mods, xc->nextended_mods + 1, 4);
            xc->extended_mods[xc->nextended_mods++] = mod_id;
          } }
        int inherited = 0;
        for (int p = c->classes[ci].parent; p >= 0 && !inherited; p = c->classes[p].parent)
          inherited = class_extends_module(c, p, mod_id);
        int sclass_open = mx[j].open >= 0 && nt_kind(c->nt, mx[j].open) == NK_SingletonClassNode;
        /* (a record-taken extend, `K.extend(M)` at the top level, is the
           record's where it runs: its copies need no guard, foreign_late_stmt) */
        if (cond_stmt && stmt_late == -2) stmt_late = jlate = mixin_body_late_stmt(c, ci, body);
        else if (!is_body && stmt_late == -2)
          stmt_late = jlate = (sprep || own_bi >= 0 || sclass_open) && body >= 0
                              ? prepend_late_stmt(c, ci, body, -1, 1, 0, (1u << LR_EXTEND) | (1u << LR_SG_PREPEND)) : -1;
        int guard = jlate >= 0;
        int cond_ext = is_body || cond_stmt || (guard && reopening_may_not_run(c, jlate));
        if (!cond_ext) uncond_seen[nuncond++] = mod_id;
        int plain = !guard && !is_body && own_bi > 0 && reopening_may_not_run(c, ob[own_bi].node);
        if (guard && !cells) cells = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), sizeof(int));
        int s0 = c->nscopes;
        did_clone |= extend_class_with(c, ci, mod_id, inherited, sprep, plain, guard ? cells : NULL, cond_ext);
        if (is_body && guard) body_stmt_guarded = 1;
        for (int k = s0; plain && k < c->nscopes; k++)
          if (c->scopes[k].class_id == ci && c->scopes[k].is_cmethod) { c->scopes[k].mixin_unversioned = 1; comp_touch_scope_shape(c, k); }
      } else if (mod_id >= 0 && has_stmt) {
        /* A repeat extend (either another method-body extend or a later
           class-body extend after an earlier method-body extend) sets the
           per-module guard cells of only the modules brought by mod_id. */
        if (!is_body && !uncond_again && !elab_point_may(c, s) && !elab_point_partial(c, s)) {
          if (nuncond == capseen) {
            capseen *= 2;
            seen = sp_xrealloc(seen, sizeof(int) * (size_t)capseen);
            uncond_seen = sp_xrealloc(uncond_seen, sizeof(int) * (size_t)capseen);
          }
          uncond_seen[nuncond++] = mod_id;
        }
        int gw = extend_cells_set(c, ci, mod_id, set_list, s, is_body ? 0 : 1);
        if (is_body && gw >= 0 && first_write < 0) first_write = gw;
        if (is_body && jlate >= 0) body_stmt_guarded = 1;
      }
      /* after the call's last module, emit per-module cell writes and, for a
         method-body extend, a dedicated ancestry cell for this statement */
      if (j + 1 == n || mx[j + 1].stmt != s) {
        if (cells) {
          for (int k = 0; k < c->nclasses; k++)
            if (cells[k]) {
              int gw = prepend_cell_write_at(c, jlate, set_list, s, cells[k], is_body ? 0 : 1);
              if (is_body && gw >= 0 && first_write < 0) first_write = gw;
            }
          free(cells);
          cells = NULL;
        }
        if (is_body && body_stmt_guarded && jlate >= 0 && has_stmt) {
          int anc_cell = 0;
          prepend_cell(c, &anc_cell);
          int gw = prepend_cell_write_at(c, jlate, set_list, s, anc_cell, 0);
          if (gw >= 0 && first_write < 0) first_write = gw;
          nt_node_set_int((NodeTable *)c->nt, s, "mixin_anc_cell", anc_cell);
          nt_node_set_int((NodeTable *)c->nt, s, "body_extend_guarded", 1);
          if (first_write >= 0)
            nt_node_set_int((NodeTable *)c->nt, first_write, "body_extend_const_check", s + 1);
        }
        body_stmt_guarded = 0;
      }
   }
   free(mx);
  }
  /* A send replaced on Kernel or BasicObject runs with the receiving
     class as self. Specialize the exact definition selected at the word,
     just as for a Module reopening. */
  if (c->has_record) {
    int *calls, n = an_calls_named_any(c, send_family_names, c->nt->count, &calls);
    for (int j = 0; j < n; j++) {
      int mi = nt_int(c->nt, calls[j], "vis_send_source", 0);
      if (mi <= 0) continue;
      int cls = nt_int(c->nt, calls[j], "vis_send_class", 0) - 1;
      int src = c->scopes[mi].class_id;
      if (src < 0 || cls < 0) continue;
      specialize_cmethod_for(c, mi, NULL, src, cls, 0, -1);
      did_clone = 1;
    }
    free(calls);
  }
  /* The cloned bodies introduced new local nodes, and register_locals ran
     before this pass: a local first assigned in the clone had no slot, so
     it was never declared and every read of it answered nil (#4535). The
     include and inherited-class-method clones re-register the same way. */
  free(seen);
  free(uncond_seen);
  free(seen_prep);
  sn_end();
  cell_writes_flush(c);
  g_list_has_c = NULL;
  if (did_clone) register_locals(c);
  mtab_leave(c);
}

/* The nodes of each scope, chained in node order, while
   specialize_inherited_cls_new runs: its questions read one class method's
   body (the nodes whose scope it is), and scanned the whole program for it
   per call naming an inherited class method, which grew with the square of
   the program (each class body's DSL calls, each asking of a method the whole
   tree). The chains take the nodes a clone appends as they are asked
   (walk_scope has given them their scope by then); no node changes its scope
   during the pass. Off, a question scans the table as before. */
static struct { int on, upto, ns, ncap; int *head, *tail, *next; } g_sn;
static void sn_extend(Compiler *c) {
  int n = c->nt->count;
  if (c->nscopes > g_sn.ns) {
    int ns = c->nscopes;
    g_sn.head = sp_xrealloc(g_sn.head, sizeof(int) * (size_t)ns);
    g_sn.tail = sp_xrealloc(g_sn.tail, sizeof(int) * (size_t)ns);
    for (int k = g_sn.ns; k < ns; k++) g_sn.head[k] = g_sn.tail[k] = -1;
    g_sn.ns = ns;
  }
  if (n <= g_sn.upto) return;
  if (n > g_sn.ncap) {
    g_sn.ncap = n * 2;
    g_sn.next = sp_xrealloc(g_sn.next, sizeof(int) * (size_t)g_sn.ncap);
  }
  for (int id = g_sn.upto; id < n; id++) {
    int si = id < c->node_cap ? c->nscope[id] : -1;
    g_sn.next[id] = -1;
    if (si < 0 || si >= g_sn.ns) continue;
    if (g_sn.head[si] < 0) g_sn.head[si] = id;
    else g_sn.next[g_sn.tail[si]] = id;
    g_sn.tail[si] = id;
  }
  g_sn.upto = n;
}
static void sn_begin(void) { g_sn.on = 1; g_sn.upto = 0; g_sn.ns = 0; }
static void sn_end(void) {
  free(g_sn.head); free(g_sn.tail); free(g_sn.next);
  memset(&g_sn, 0, sizeof g_sn);
}
/* The node of scope mi after id (the first for id < 0), in node order; -1
   past the last */
static int sn_next(Compiler *c, int mi, int id) {
  if (g_sn.on) {
    sn_extend(c);
    if (mi < 0 || mi >= g_sn.ns) return -1;
    return id < 0 ? g_sn.head[mi] : g_sn.next[id];
  }
  for (int k = id + 1; k < c->nt->count; k++) if (c->nscope[k] == mi) return k;
  return -1;
}

/* A call on the class method's own self: bare, or `self.m` (these passes run
   before the desugar that drops an explicit self receiver). */
static int cm_call_on_self(const NodeTable *nt, int id) {
  int r = nt_ref(nt, id, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}

/* Does the inherited cls method `mi` (defined on def_cls), run as a class method
   of `ci`, reach a bare cmethod call that resolves to a DIFFERENT method for ci
   -- directly, or TRANSITIVELY through a non-overriding intermediate cmethod?
   E.g. `last_row` calls `all_rows` (which ci does not override) calls
   `table_name` (which ci does): `last_row` reaches an override and so must be
   specialized for ci too, or its implicit-self chain stays bound to the base and
   the override is skipped (#1451). The depth cap bounds the walk and doubles as a
   cycle guard for mutually-recursive cmethods. */
/* What cmethod_needs_specialization_kept keeps between its asks, while the
   facts the answers read stand (the key: the stamps a class's selves are
   kept under, bare_selves_of, and the node count). An asker that works out
   every class method of a class in turn walked the whole group of methods
   that call each other once per method, and the sibling walk below branched
   at every bare call down to its depth cap on top: a cycle of K layers of
   two methods cost 2^9 * K walks of all 2K methods. Kept are
   - whether a method reaches a class-level @ivar (ivar, per scope) or an
     override for a class (CMK_OVERRIDE): a walk that answers no settles
     every method it visited, as each reaches no more than the root does,
     and one that answers yes settles the methods on the path to the hit;
   - a method's own part of the answer for a class (CMK_LOCAL) and the
     whole of it at each depth of the sibling walk (CMK_NEED), bit 0 the
     answer and bit 1 has_new.
   A walk's visited set is per scope, so these stand only where a method is
   always asked with the class it is defined on: an ask with another class
   sets taint, and the asker drops everything and asks the plain way. */
enum { CMK_OVERRIDE = 1, CMK_LOCAL = 2, CMK_NEED = 3 };
static struct {
  int on, taint;
  struct CmkKey { Compiler *c; unsigned index, edit, shape, mixin, table; int nclasses, nscopes, nnodes; } key;
  int8_t *ivar;
  uint64_t *hk; int8_t *hv; int hn, hcap;
  int *vis, nvis, viscap;
} g_cmk;
static uint64_t cmk_key(int tag, int mi, int ci, int depth) {
  return ((uint64_t)tag << 62) | ((uint64_t)depth << 56) | ((uint64_t)ci << 28) | (uint64_t)mi;
}
static unsigned cmk_slot(uint64_t k) { return (unsigned)((k * UINT64_C(0x9E3779B97F4A7C15)) >> 32) & (unsigned)(g_cmk.hcap - 1); }
static int cmk_get(uint64_t k) {
  if (!g_cmk.hcap) return -1;
  for (unsigned j = cmk_slot(k); g_cmk.hk[j]; j = (j + 1) & (unsigned)(g_cmk.hcap - 1))
    if (g_cmk.hk[j] == k) return g_cmk.hv[j];
  return -1;
}
static void cmk_put(uint64_t k, int v) {
  if (!g_cmk.on || g_cmk.taint) return;
  if (2 * (g_cmk.hn + 1) > g_cmk.hcap) {
    int oc = g_cmk.hcap, nc = oc ? 2 * oc : 256;
    uint64_t *ok = g_cmk.hk, *nk = sp_xcalloc((size_t)nc, sizeof *nk);
    int8_t *ov = g_cmk.hv, *nv = sp_xcalloc((size_t)nc, 1);
    if (!nk || !nv) { free(nk); free(nv); return; }
    g_cmk.hk = nk; g_cmk.hv = nv; g_cmk.hcap = nc;
    for (int i = 0; i < oc; i++) {
      if (!ok[i]) continue;
      unsigned j = cmk_slot(ok[i]);
      while (nk[j]) j = (j + 1) & (unsigned)(nc - 1);
      nk[j] = ok[i]; nv[j] = ov[i];
    }
    free(ok); free(ov);
  }
  unsigned j = cmk_slot(k);
  while (g_cmk.hk[j] && g_cmk.hk[j] != k) j = (j + 1) & (unsigned)(g_cmk.hcap - 1);
  if (!g_cmk.hk[j]) { g_cmk.hk[j] = k; g_cmk.hn++; }
  g_cmk.hv[j] = (int8_t)v;
}
static void cmk_visit(int mi) {
  if (g_cmk.nvis >= g_cmk.viscap) {
    int nc = g_cmk.viscap ? 2 * g_cmk.viscap : 64;
    int *nv = sp_xrealloc(g_cmk.vis, sizeof *nv * (size_t)nc);
    if (!nv) { g_cmk.taint = 1; return; }
    g_cmk.vis = nv; g_cmk.viscap = nc;
  }
  g_cmk.vis[g_cmk.nvis++] = mi;
}
static void cmk_clear(Compiler *c) {
  if (g_cmk.hcap) { memset(g_cmk.hk, 0, sizeof *g_cmk.hk * (size_t)g_cmk.hcap); g_cmk.hn = 0; }
  free(g_cmk.ivar);
  g_cmk.ivar = sp_xmalloc((size_t)c->nscopes + 1);
  if (g_cmk.ivar) memset(g_cmk.ivar, -1, (size_t)c->nscopes + 1);
}

static int cmethod_reaches_override_walk1(Compiler *c, int mi, int ci, int def_cls, unsigned char *seen);
static int cmethod_reaches_override_walk(Compiler *c, int mi, int ci, int def_cls,
                                         unsigned char *seen) {
  if (!g_cmk.on) return cmethod_reaches_override_walk1(c, mi, ci, def_cls, seen);
  if (mi < 0 || mi >= c->nscopes || seen[mi]) return 0;
  if (c->scopes[mi].class_id != def_cls) { g_cmk.taint = 1; return 0; }
  uint64_t key = cmk_key(CMK_OVERRIDE, mi, ci, 0);
  int kept = cmk_get(key);
  if (kept >= 0) return kept;
  cmk_visit(mi);
  int r = cmethod_reaches_override_walk1(c, mi, ci, def_cls, seen);
  if (r) cmk_put(key, 1);
  return r;
}
static int cmethod_reaches_override_walk1(Compiler *c, int mi, int ci, int def_cls,
                                          unsigned char *seen) {
  /* A visited set, not a depth cap: the walk branches at every bare call,
     so a depth cap alone is exponential on a class-side DSL whose methods
     call each other (a Rails-shaped app spent 20+ minutes here). Reachability
     of an override is exactly what a DFS with a visited set answers. */
  if (mi < 0 || mi >= c->nscopes || seen[mi]) return 0;
  seen[mi] = 1;
  const NodeTable *nt = c->nt;
  for (int id = sn_next(c, mi, -1); id >= 0; id = sn_next(c, mi, id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (!cm_call_on_self(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || sp_streq(nm, "new")) continue;          /* direct `new` is the caller's has_new path */
    /* a send on self calls the method its name names: a literal one's like a bare call of it, and a computed
       one's may be any class method ci or a class between it and def_cls defines of its own */
    if (is_send_family(nm)) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NONE;
      const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
      if (an > 0 && !lit) {
        for (int k = ci, hops = 0; k >= 0 && k < c->nclasses && k != def_cls && hops < 64; k = c->classes[k].parent, hops++)
          for (int s = 1; s < c->nscopes; s++)
            if (c->scopes[s].is_cmethod && c->scopes[s].class_id == k && c->scopes[s].name && !c->scopes[s].is_cmethod_copy)
              return 1;
        continue;
      }
      if (lit) nm = lit;
    }
    MethodLookup ml = { .def_class = -1 };
    int mci = call_target(c, id, ci, nm, CT_CMETHOD, NULL);
    int mdef = call_target(c, id, def_cls, nm, CT_CMETHOD, &ml);
    if (mci >= 0 && mci != mdef) return 1;            /* ci overrides nm directly */
    /* nm is inherited unchanged by ci -- but its own body may still reach an
       override; descend into the def-chain version. */
    if (mdef >= 0 && ml.def_class >= 0 &&
        cmethod_reaches_override_walk(c, mdef, ci, ml.def_class, seen)) return 1;
  }
  return 0;
}

static int cmethod_reaches_override(Compiler *c, int mi, int ci, int def_cls, int depth) {
  (void)depth;
  unsigned char *seen = sp_xcalloc((size_t)c->nscopes + 1, 1);
  int v0 = g_cmk.nvis;
  int r = seen ? cmethod_reaches_override_walk(c, mi, ci, def_cls, seen) : 0;
  free(seen);
  if (g_cmk.on && seen && !r)
    for (int i = v0; i < g_cmk.nvis; i++) cmk_put(cmk_key(CMK_OVERRIDE, g_cmk.vis[i], ci, 0), 0);
  g_cmk.nvis = v0;
  return r;
}

/* Does the inherited cls method `mi` (defined on def_cls) name a class-level
   @ivar -- in its own body, or TRANSITIVELY through a bare call to another
   cmethod the subclass inherits unchanged? A class-level @ivar is per-class, so
   whoever ends up reading it has to read the CALLING class's storage; a DSL
   writes one indirectly (`field` calls `fields`, which is the one that says
   `@fields`), and reading only mi's own body left `field` unspecialized and
   still pointed at the base class's slot (#4051). A `class << self` accessor
   (`self.x = v`) reads and writes such an @ivar as well. The depth cap bounds the walk
   and doubles as a cycle guard for mutually-recursive cmethods. */
/* Is call id instance_variable_get, _set or _defined? of a literal `@x`? */
static int is_ivar_reflection_literal_call(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  if (!nm || (!sp_streq(nm, "instance_variable_get") && !sp_streq(nm, "instance_variable_set") &&
              !sp_streq(nm, "instance_variable_defined?"))) return 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  if (!av || ac < 1) return 0;
  const char *iv = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                   nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
  return iv && iv[0] == '@' && iv[1] != '@';
}
static int cmethod_reaches_class_ivar_walk1(Compiler *c, int mi, int def_cls, unsigned char *seen);
static int cmethod_reaches_class_ivar_walk(Compiler *c, int mi, int def_cls, unsigned char *seen) {
  if (!g_cmk.on) return cmethod_reaches_class_ivar_walk1(c, mi, def_cls, seen);
  if (mi < 0 || mi >= c->nscopes || seen[mi]) return 0;
  if (c->scopes[mi].class_id != def_cls || !g_cmk.ivar) { g_cmk.taint = 1; return 0; }
  if (g_cmk.ivar[mi] >= 0) return g_cmk.ivar[mi];
  cmk_visit(mi);
  int r = cmethod_reaches_class_ivar_walk1(c, mi, def_cls, seen);
  if (r && !g_cmk.taint) g_cmk.ivar[mi] = 1;
  return r;
}
static int cmethod_reaches_class_ivar_walk1(Compiler *c, int mi, int def_cls, unsigned char *seen) {
  if (mi < 0 || mi >= c->nscopes || seen[mi]) return 0;
  seen[mi] = 1;
  const NodeTable *nt = c->nt;
  for (int id = sn_next(c, mi, -1); id >= 0; id = sn_next(c, mi, id)) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode ||
        k == NK_InstanceVariableOperatorWriteNode || k == NK_InstanceVariableOrWriteNode ||
        k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableTargetNode) return 1;
    /* a receiverless instance_variable_get, _set or _defined? of a literal
       name, which desugar_ivar_reflection_self_recv makes that access once
       this step has run */
    if (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && is_ivar_reflection_literal_call(nt, id)) return 1;
    /* a super runs the parent's method of the name with self the same
       class: its @ivars are the calling class's as well */
    if ((nt_is_super_kind(k)) && c->scopes[mi].is_cmethod &&
        c->scopes[mi].name && def_cls >= 0) {
      MethodLookup sml = { .def_class = -1 };
      int pm = -1;
      if (c->scopes[mi].class_id == def_cls) pm = cplan_super_target(c, id, &c->scopes[mi], &sml);
      else {
        int par = comp_super_parent(c, def_cls, 1);
        if (par >= 0) pm = call_target(c, id, par, c->scopes[mi].name, CT_CMETHOD | CT_REACH, &sml);
      }
      if (pm >= 0 && sml.def_class >= 0 && cmethod_reaches_class_ivar_walk(c, pm, sml.def_class, seen)) return 1;
    }
  }
  for (int id = sn_next(c, mi, -1); id >= 0; id = sn_next(c, mi, id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (!cm_call_on_self(nt, id)) continue;
    int it = 0;
    for (const char *nm; (nm = cm_call_next_name(c, id, def_cls, &it, 1)); ) {
      if (sp_streq(nm, "new")) continue;
      /* a `class << self` accessor's @ivar is per class too (`self.x = v`) */
      if (def_cls >= 0 && def_cls < c->nclasses) {
        char base[256];
        if (setter_base_name(nm, base, sizeof base) || snprintf(base, sizeof base, "%s", nm) < (int)sizeof base) {
          ClassInfo *dc = &c->classes[def_cls];
          if (comp_is_sg_reader(dc, base) || comp_is_sg_writer(dc, base)) return 1;   /* sg_ or civ_, per class */
        }
      }
      MethodLookup ml = { .def_class = -1 };
      int mdef = call_target(c, id, def_cls, nm, CT_CMETHOD, &ml);
      if (mdef >= 0 && mdef != mi && ml.def_class >= 0 &&
          cmethod_reaches_class_ivar_walk(c, mdef, ml.def_class, seen)) return 1;
    }
  }
  return 0;
}

static int cmethod_reaches_class_ivar(Compiler *c, int mi, int def_cls, int depth) {
  (void)depth;
  unsigned char *seen = sp_xcalloc((size_t)c->nscopes + 1, 1);
  int v0 = g_cmk.nvis;
  int r = seen ? cmethod_reaches_class_ivar_walk(c, mi, def_cls, seen) : 0;
  free(seen);
  if (g_cmk.on && !g_cmk.taint && seen && !r)
    for (int i = v0; i < g_cmk.nvis; i++) g_cmk.ivar[g_cmk.vis[i]] = 0;
  g_cmk.nvis = v0;
  return r;
}

/* Does the inherited cls method `mi` (defined on def_cls) contain a bare call
   that would resolve differently when run as a class method of `ci`? That is:
   a bare `new` (constructs ci), or a bare cmethod call that resolves to ci's
   own version directly or transitively (cmethod_reaches_override). */
static int cmethod_needs_specialization_d(Compiler *c, int mi, int ci, int def_cls,
                                          int *has_new, int depth);

/* A bare call to a SIBLING class method that itself needs specializing. The
   sibling's `new` constructs the CALLING class, and reaching it through this
   method must not lose that -- but this method's own body has no `new` in it,
   so none of the tests below saw a reason to specialize it, and the generic
   copy was used. Its bare call then resolved in the DEFINING class's chain and
   built the base: `Closed.create_for` -> `create!` -> `new` answered a Room,
   with no diagnostic (#4427). One hop was right because the one hop is what
   the tests below cover.
   specialize_cmethod_for already recurses into such calls once a method has
   been chosen -- its own comment calls that the #1451 fix. What was missing is
   CHOOSING this one. Depth-capped like its neighbours, which is also what
   terminates a pair of cmethods that call each other. */
static int cmethod_calls_specialized_sibling(Compiler *c, int mi, int ci, int def_cls, int depth) {
  if (depth > 8) return 0;
  const NodeTable *nt = c->nt;
  for (int id = sn_next(c, mi, -1); id >= 0; id = sn_next(c, mi, id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (!cm_call_on_self(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || sp_streq(nm, "new")) continue;
    MethodLookup ml = { .def_class = -1 };
    int smi = call_target(c, id, def_cls, nm, CT_CMETHOD, &ml);
    if (smi < 0 || smi == mi || ml.def_class < 0) continue;
    if (call_target(c, id, ci, nm, CT_OWN | CT_CMETHOD, NULL) >= 0) continue;   /* ci owns it already */
    int hn = 0;
    if (cmethod_needs_specialization_d(c, smi, ci, ml.def_class, &hn, depth + 1)) return 1;
  }
  return 0;
}

int cmethod_needs_specialization(Compiler *c, int mi, int ci, int def_cls, int *has_new) {
  return cmethod_needs_specialization_d(c, mi, ci, def_cls, has_new, 0);
}

/* Does inherited class method mi (defined on def_cls) send on self by a name
   only the run time knows (`send(name, a)`, `method(name)`), where ci
   defines a class method of its own that def_cls has not? The send's arm of
   that name resolves in ci's chain only in a copy of the method for ci; the
   defining class's raises NoMethodError, as CRuby's lookup does for it. */
static int cmethod_sends_to_own(Compiler *c, int mi, int ci, int def_cls) {
  const NodeTable *nt = c->nt;
  int sends = 0;
  for (int id = sn_next(c, mi, -1); id >= 0 && !sends; id = sn_next(c, mi, id)) {
    if (nt_kind(nt, id) != NK_CallNode || !cm_call_on_self(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !(sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send") ||
                 sp_streq(nm, "method") || sp_streq(nm, "public_method"))) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an < 1) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    sends = ak != NK_SymbolNode && ak != NK_StringNode;
  }
  if (!sends) return 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sc = &c->scopes[s];
    if (sc->class_id != ci || !sc->is_cmethod || !sc->name || sc->is_cmethod_copy) continue;
    if (call_target(c, -1, def_cls, sc->name, CT_CMETHOD, NULL) < 0) return 1;
  }
  return 0;
}
/* (the method's own part of the answer: what its body and the methods it
   reaches say, without the siblings' say) */
static const char *cls_call_name(Compiler *c, int id);
static int cmethod_needs_specialization_own(Compiler *c, int mi, int ci, int def_cls, int *has_new) {
  const NodeTable *nt = c->nt;
  int need = 0;
  if (has_new) *has_new = 0;
  for (int id = sn_next(c, mi, -1); id >= 0; id = sn_next(c, mi, id)) {
    /* (and so does a super in an own allocate that reaches Class#allocate) */
    if (allocate_super_reaches_class(c, id)) { if (has_new) *has_new = 1; need = 1; continue; }
    if (nt_kind(nt, id) != NK_CallNode) continue;
    /* `allocate` / `self.allocate` builds the calling class, as a bare `new` does */
    if (allocate_on_own_class(c, id) >= 0) { if (has_new) *has_new = 1; need = 1; continue; }
    /* A saved constructor needs its own receiver, but tells us nothing
       about the return type of a separate call to an overridden new. */
    if (c->has_cm_builtin_alias && cm_call_on_self(nt, id) &&
        cplan_inherited_record_alias(c, id, def_cls, cls_call_name(c, id)) >= 0) need = 1;
    /* `instance_method(:m)` on self finds the calling class's m: one ci defines apart from def_cls's needs ci's
       copy, whose capture is ci's (an extended module's method has no `_sp_cls` arms to pick it) */
    if (!need && cm_call_on_self(nt, id) && nt_name_is(nt, id, SYM_INSTANCE_METHOD)) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      const char *sym = an == 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
      int own = sym ? call_target(c, id, ci, sym, CT_CAPTURE, NULL) : -1;
      if (own >= 0 && own != call_target(c, id, def_cls, sym, CT_CAPTURE, NULL)) need = 1;
    }
    if (nt_ref(nt, id, "receiver") >= 0) continue;   /* receiverless only */
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (sp_streq(nm, "new")) { if (has_new) *has_new = 1; need = 1; }
  }
  /* A class-level @ivar read/written in the body is NOT inherited in Ruby: each
     class holds its own (civ_<Cls>_<name>), and an inherited class method must
     bind to the CALLING class's storage, not the defining class's. Specializing
     the method for ci re-attributes its body to ci, so its civ_ references key
     on ci (civ_<Sub>_...). Without this, Sub.tag read Base's civ_ -- a value Ruby
     never shares down the hierarchy. @@class-variables ARE shared and use a
     separate mechanism, so only plain @ivar nodes trigger this. */
  if (!need && cmethod_reaches_class_ivar(c, mi, def_cls, 0)) need = 1;
  if (cmethod_reaches_override(c, mi, ci, def_cls, 0)) need = 1;
  if (!need && cmethod_sends_to_own(c, mi, ci, def_cls)) need = 1;
  return need;
}
static int cmethod_needs_specialization_d(Compiler *c, int mi, int ci, int def_cls,
                                          int *has_new, int depth) {
  uint64_t own_key = 0, need_key = 0;
  int kept = -1, hn = 0;
  if (g_cmk.on) {
    if (c->scopes[mi].class_id != def_cls) g_cmk.taint = 1;
    else {
      need_key = cmk_key(CMK_NEED, mi, ci, depth);
      kept = cmk_get(need_key);
      if (kept >= 0) { if (has_new) *has_new = (kept >> 1) & 1; return kept & 1; }
      own_key = cmk_key(CMK_LOCAL, mi, ci, 0);
      kept = cmk_get(own_key);
    }
  }
  int need;
  if (kept >= 0) { need = kept & 1; hn = (kept >> 1) & 1; }
  else {
    need = cmethod_needs_specialization_own(c, mi, ci, def_cls, &hn);
    if (own_key) cmk_put(own_key, need | (hn << 1));
  }
  if (has_new) *has_new = hn;
  if (!need && cmethod_calls_specialized_sibling(c, mi, ci, def_cls, depth)) need = 1;
  if (need_key) cmk_put(need_key, need | (hn << 1));
  return need;
}
/* The same answer for an asker that asks while the program stands still
   (the call plan, of every class method of a class in turn), kept between
   the asks: see g_cmk. */
int cmethod_needs_specialization_kept(Compiler *c, int mi, int ci, int def_cls, int *has_new) {
  if (g_cmk.on || comp_scope_moving() || mi < 0 || mi >= c->nscopes || ci < 0 || ci >= c->nclasses ||
      c->nscopes >= (1 << 28) || c->nclasses >= (1 << 28)) {
    /* (an ask from inside one, or one the keys have no room for: the plain way) */
    int was = g_cmk.on;
    g_cmk.on = 0;
    int r = cmethod_needs_specialization(c, mi, ci, def_cls, has_new);
    g_cmk.on = was;
    return r;
  }
  struct CmkKey key;
  memset(&key, 0, sizeof key);
  key.c = c; key.index = comp_scope_index_gen(); key.edit = c->scope_edit_gen; key.shape = comp_class_shape_gen();
  key.mixin = c->mixin_gen; key.table = comp_table_gen; key.nclasses = c->nclasses; key.nscopes = c->nscopes;
  key.nnodes = c->nt->count;
  static int sn_kept;
  if (!g_cmk.ivar || memcmp(&key, &g_cmk.key, sizeof key) != 0) { cmk_clear(c); g_cmk.key = key; sn_kept = 0; }
  /* (the chains of each scope's nodes are kept with the key, which moves with any node or scope: the asks scanned
     the whole table for each class method's body) */
  int sn_own = !g_sn.on;
  if (sn_own) {
    if (!sn_kept) { g_sn.upto = 0; g_sn.ns = 0; sn_kept = 1; }
    g_sn.on = 1;
  }
  g_cmk.on = 1; g_cmk.taint = 0; g_cmk.nvis = 0;
  int r = cmethod_needs_specialization_d(c, mi, ci, def_cls, has_new, 0);
  g_cmk.on = 0;
  if (sn_own) g_sn.on = 0;
  if (!g_cmk.taint) return r;
  cmk_clear(c);
  return cmethod_needs_specialization(c, mi, ci, def_cls, has_new);
}

/* Clone inherited cls method `mi` (defined on def_cls) as a ci-owned copy whose
   body is re-attributed to ci, so its bare `new` constructs ci and its
   implicit-self cmethod calls resolve in ci's chain. Then recurse: any bare
   cmethod call in mi's body that ci inherits unchanged but that itself needs
   specialization (reaches an override, or does `new`) is cloned for ci too, so
   the cloned body's implicit-self call rebinds to ci's copy instead of staying
   on the base -- that transitive rebind is the #1451 fix. The ci-already-owns
   guard makes this idempotent and terminates mutually-recursive cmethods. */
/* Is body's value, past its statements and parentheses (vp_one), a bare
   `new` or `self.new`? */
static int body_tail_is_bare_new(const NodeTable *nt, int body) {
  int tail;
  if (vp_one(nt, body, VPS_NONE | VP_PARENS_ONLY, &tail) != VP1_NODE || nt_kind(nt, tail) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, tail, "name");
  int r = nt_ref(nt, tail, "receiver");
  return is_new_name(nm) && (r < 0 || nt_kind(nt, r) == NK_SelfNode);
}
static void specialize_cmethod_for(Compiler *c, int mi, const char *as, int def_cls, int ci, int cell, int behind) {
  if (!as) as = c->scopes[mi].name;
  if (!cell && comp_cmethod_in_class(c, ci, as) >= 0) return;
  cmethod_copy_into(c, mi, as, def_cls, ci, cell, behind);
}
/* ...behind the copy an extend of ci makes of `name`, for a call that runs ahead of the extend: under a hidden
   name of ci's (`__inc <n> m`), which the call reaches by the inherited method's version (comp_method_version)
   or the guard entry's else arm, as an earlier extend's copy a later one renames (mixin_copies_rename). Once
   made, ci keeps it. Its index, -1 for none */
static int cmethod_copy_behind_extend(Compiler *c, int mi, int def_cls, int ci, const char *name) {
  int def = c->scopes[mi].def_node;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].class_id == ci && c->scopes[s].is_cmethod && c->scopes[s].def_node == def &&
        c->scopes[s].shadow == SHADOW_INC && sp_streq(comp_scope_user_name(&c->scopes[s]), name)) return s;
  char hidden[256], user[256];
  snprintf(user, sizeof user, "%s", name);
  snprintf(hidden, sizeof hidden, "__inc %d %s", c->classes[ci].prep_shadow_count++, user);
  int at = c->nscopes;
  cmethod_copy_into(c, mi, hidden, def_cls, ci, 0, -1);
  if (c->nscopes <= at || c->scopes[at].class_id != ci || c->scopes[at].def_node != def) return -1;
  comp_scope_set_shadow(c, at, SHADOW_INC, user);
  return at;
}
/* ...the copy itself, as `as`, whatever ci holds of that name: a later
   version of a module's method an extend copies is a version of the
   earlier one's copy (mixin_prev_version) */
/* Does a call of `new` on class ci reach a version of a program's class method `new` the run chooses: two or more
   versions in the nearest history of ci's class-side chain that holds one (elab_chain_versions lists it first), or one
   a call may run ahead of (a lambda's class body defines it)? */
static int cmethod_new_versioned(Compiler *c, int ci) {
  ElabVersion vs[16];
  int n = elab_chain_versions(c, ci, 1, "new", vs, 16), near = 0;
  while (near < n && vs[near].hist == vs[0].hist) near++;
  return near >= 2 || (near == 1 && elab_versions_late(c, "new", vs, near) == 2);
}
static void cmethod_copy_into(Compiler *c, int mi, const char *as, int def_cls, int ci, int cell, int behind) {
  NodeTable *nt = (NodeTable *)c->nt;
  int has_new = 0;
  (void)cmethod_needs_specialization(c, mi, ci, def_cls, &has_new);
  int dst_idx = scope_clone_method(c, mi, ci, as, 1, SCM_FAIL_ON_CLONE | SCM_COPY_SHADOW);
  if (dst_idx < 0) return;  /* clone failed: skip */
  Scope *src = &c->scopes[mi], *dst = &c->scopes[dst_idx];
  int new_body = dst->body;
  { dst->is_cmethod_copy = 1; comp_touch_scope(dst->idx); }
  /* an extended module's method, as an include's copy: #owner names the
     module (#3662) */
  if (def_cls >= 0 && comp_class_is_module(c, &c->classes[def_cls])) { dst->origin_module_ci = def_cls + 1; comp_touch_scope(dst->idx); }
  /* a copy a later top-level reopening makes: a call reaches the method
     behind it until that statement has run (Scope.mixin_guarded) */
  dst->mixin_guarded = cell;
  dst->guard_behind = behind;
  /* A create method ending in its bare `new` returns the specialized subclass
     instance, so pin its return type. One that only builds an instance on the
     way to some other value (`w = new(p); w.finish`), and every other
     specialization, lets normal return inference compute the type from the
     cloned, ci-attributed body. */
  /* (a body with an explicit return answers that too -- `return Base.empty
     if n == 0` ahead of the `new` -- so ordinary inference joins the two;
     pinned, the copy answered its subclass's pointer type for the base
     instance, which the C compiler rejected: ruby/matrix's Matrix.diagonal) */
  /* (not where ci's class-side chain holds versions of `new`, cmethod_new_versioned: the call answers what the live
     version does, as inference finds it) */
  if (has_new && body_tail_is_bare_new(nt, new_body) && !nt_subtree_has_kind(nt, new_body, NK_ReturnNode) &&
      !cmethod_new_versioned(c, ci) && cplan_user_new(c, -1, ci) < 0) {
    scope_set_ret(dst, ty_object(ci));
    dst->ret_specialized = 1;
  }
  /* Recurse into the inherited intermediates this body reaches. Scan the
     ORIGINAL mi body (cloned nodes are attributed to dst, not mi); a sub-clone
     reallocs c->scopes/c->nscope, so use indices and refetch. */
  int scan_n = nt->count;
  for (int id = sn_next(c, mi, -1); id >= 0 && id < scan_n; id = sn_next(c, mi, id)) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_CallNode) continue;
    if (!cm_call_on_self(nt, id)) continue;
    int it = 0;
    for (const char *nm; (nm = cm_call_next_name(c, id, ci, &it, 1)); ) {
      if (sp_streq(nm, "new")) continue;
      MethodLookup ml = { .def_class = -1 };
      int sub_mi = call_target(c, id, ci, nm, CT_CMETHOD, &ml), sub_def = ml.def_class;
      if (sub_mi < 0 || sub_def == ci) continue;   /* unresolved, or ci-native */
      /* The nearest one may be a copy just made for an intermediate class (Test
         between Runnable and AddTest): copied from it, ci's version would call
         that class's own copies, with that class as self. Copy the original: one of an
         ancestor of ci's (the copies an extend makes on every class, of a `class Class` reopening's method, are
         another class's each: copied from an unrelated one, the arm never read ci's own class ivar). */
      for (int o = 1; o < sub_mi; o++)
        if (c->scopes[o].def_node == c->scopes[sub_mi].def_node && c->scopes[o].is_cmethod &&
            is_descendant(c, ci, c->scopes[o].class_id)) {
          sub_mi = o; sub_def = c->scopes[o].class_id; break;
        }
      if (sub_def == ci) continue;
      int sub_new = 0;
      if (cmethod_needs_specialization(c, sub_mi, ci, sub_def, &sub_new))
        specialize_cmethod_for(c, sub_mi, NULL, sub_def, ci, 0, -1);
    }
  }
}

/* The names a `class << self` alias gives (`alias fetch_entry lookup`,
   `alias_method`), each once: a call by one of them runs the aliased class
   method, so it counts as a call of that method on its receiver. */
typedef struct { char **nm; int n; } SgAliasNames;
static SgAliasNames sg_alias_names(Compiler *c) {
  SgAliasNames an = { NULL, 0 };
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *cls = &c->classes[k];
    for (int i = 0; cls->alias_sg && i < cls->naliases; i++) {
      if (!cls->alias_sg[i] || !cls->alias_new[i]) continue;
      int seen = 0;
      for (int j = 0; j < an.n && !seen; j++) seen = sp_streq(an.nm[j], cls->alias_new[i]);
      if (seen) continue;
      an.nm = sp_xrealloc(an.nm, sizeof(char *) * (size_t)(an.n + 1)); an.nm[an.n++] = cls->alias_new[i];
    }
  }
  return an;
}

/* Does a call named `nm` on one of the classes `from` run the class method
   mi: its own name, or an alias of it (a copy of mi made for that class is
   the same method)?
   The alias answer is a chain lookup per class of `from`, and this phase runs
   before the scope index is frozen, so each is a scan of every scope. The
   callers ask it for every call of the program over one (mi, from), and the
   same alias name comes up in many of them: `memo` (cm_names_memo, one slot
   per alias name, -1 unasked) keeps the answer per name for that walk, which
   changes nothing a lookup reads. A Rails application spent nearly all of
   its class-structure phase, 185 s, in these lookups. */
static int cm_call_names(Compiler *c, const char *nm, int mi, const int *from, int nfrom,
                         const SgAliasNames *an, signed char *memo) {
  if (sp_streq(nm, c->scopes[mi].name)) return 1;
  int j = 0;
  while (j < an->n && !sp_streq(an->nm[j], nm)) j++;
  if (j == an->n) return 0;
  if (memo && memo[j] >= 0) return memo[j];
  int runs = 0;
  for (int f = 0; !runs && f < nfrom; f++) {
    int r = comp_cmethod_in_chain(c, from[f], nm, NULL);
    if (r >= 0 && c->scopes[r].is_cmethod && c->scopes[r].def_node == c->scopes[mi].def_node) runs = 1;
  }
  if (memo) memo[j] = (signed char)runs;
  return runs;
}

/* A fresh memo for cm_call_names over one (mi, from): every name unasked.
   NULL when there are no alias names (nothing to remember) or no memory
   (the asks are then made each time, as before). Freed by the caller. */
static signed char *cm_names_memo(const SgAliasNames *an) {
  signed char *m = an->n > 0 ? sp_xmalloc((size_t)an->n) : NULL;
  if (m) memset(m, -1, (size_t)an->n);
  return m;
}

/* The class method a call runs on its receiver: its own name, or for a
   `K.method(:m)` the m the Method binds, which runs on K when called as
   `K.m` does (`Sub.method(:make).call` constructs a Sub). A `K.send(:m)`
   (`__send__`, `public_send`) runs m on K too: the inherited hook's call,
   `Sup.__send__(:inherited, self)`, is one. */
static const char *cls_call_name(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  int named = nm && (is_send_or_method(nm));
  const char *sym = named ? method_sym_arg(c, id) : NULL;
  return sym ? sym : nm;
}

/* Does call id, written as `send`, `__send__` or `public_send`, run the
   class method s on cls by that name (a program's own `def self.send`)? */
static int cls_call_runs_written(Compiler *c, int id, int cls, int s) {
  if (nt_kind(c->nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || !is_send_family(nm) || !c->scopes[s].name || !sp_streq(c->scopes[s].name, nm)) return 0;
  return call_target(c, id, cls, nm, CT_CMETHOD, NULL) == s;
}

/* A send whose method name is computed (`K.send(m, ...)`): the arms
   desugar_dynamic_send makes later call each class method the receiver
   has, so each counts as called here. */
static int cls_call_computed_send(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || !is_send_family(nm) || method_sym_arg(c, id)) return 0;
  int a = nt_ref(c->nt, id, "arguments"), ac = 0;
  if (a >= 0) nt_arr(c->nt, a, "arguments", &ac);
  return ac > 0;
}
/* The next name call id may run as a class method of cls, from *it = 0:
   the call's own name (cls_call_name; with raw, the name as written, which
   is `send` for `send(:m)`, a method of the program's own when it defines
   one), then for a computed send the name of each class method of cls and
   its ancestors. NULL past the last. */
static const char *cm_call_next_name(Compiler *c, int id, int cls, int *it, int raw) {
  const char *own = raw ? nt_str(c->nt, id, "name") : cls_call_name(c, id);
  if (!cls_call_computed_send(c, id)) return (*it)++ == 0 ? own : NULL;
  if (raw && *it == 0) { *it = -1; return own; }
  while (++*it < c->nscopes) {
    const Scope *s = &c->scopes[*it];
    if (s->is_cmethod && s->name && s->class_id >= 0 && (s->class_id == cls || is_descendant(c, cls, s->class_id))) return s->name;
  }
  return NULL;
}

static int node_inside_block(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int u = par && id >= 0 && id < nt->count ? par[id] : -1; u >= 0; u = par[u]) {
    NodeKind k = nt_kind(nt, u);
    if (k == NK_BlockNode || k == NK_LambdaNode) return 1;
    if (nt_is_scope_owner_kind(k)) return 0;
  }
  return 0;
}

/* The class operand of a `raise` or `fail` (a Thread's or a Fiber's too):
   its first argument, which the raise asks `exception` of. -1 for any other
   call and for a raise with no argument. */
static int raise_class_operand(const NodeTable *nt, int id) {
  const char *n = nt_str(nt, id, "name");
  if (!n || !(sp_streq(n, "raise") || sp_streq(n, "fail")) || nt_ref(nt, id, "block") >= 0) return -1;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  return ac >= 1 && av ? av[0] : -1;
}
/* Is the class method mi called anywhere, on one of the classes `from`, with
   a receiver that is neither a constant nor self, one that may hold a Class
   value known only at run time? By its name, an alias's, or a send's (or
   method's) literal name: `k.send(:m)` runs m on k's class too. When the
   program uses instance_eval/instance_exec, a bare or `self.` call inside a
   block can also run on any class passed as the rebound receiver. */
static int name_called_on_dynamic_recv(Compiler *c, int mi, const int *from, int nfrom, int node_count,
                                       const SgAliasNames *an, int has_ie) {
  const NodeTable *nt = c->nt;
  signed char *memo = cm_names_memo(an);
  int found = 0;
  int is_exception = c->scopes[mi].name && sp_streq(c->scopes[mi].name, "exception");
  for (int id = 0; id < node_count && !found; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    /* (`raise k` asks k.exception: an operand that is no constant and no
       message may hold any class) */
    if (is_exception) {
      int ro = raise_class_operand(nt, id);
      if (ro >= 0 && !nt_is_const_ref_kind(nt_kind(nt, ro)) && nt_kind(nt, ro) != NK_StringNode &&
          nt_kind(nt, ro) != NK_InterpolatedStringNode) { found = 1; break; }
    }
    const char *nm = cls_call_name(c, id);
    /* (`k.public_send(:m)` runs a program's own `public_send` by the name
       as written) */
    const char *wn = nt_str(nt, id, "name");
    int written = wn && is_send_family(wn) && c->scopes[mi].name && sp_streq(c->scopes[mi].name, wn);
    if (!written && (!nm || !(cls_call_computed_send(c, id) || cm_call_names(c, nm, mi, from, nfrom, an, memo)))) continue;
    int r = nt_ref(nt, id, "receiver");
    if (r < 0) {
      if (has_ie && node_inside_block(c, id)) found = 1;
      continue;
    }
    NodeKind rk = nt_kind(nt, r);
    if (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) continue;
    if (rk == NK_SelfNode) {
      if (has_ie && node_inside_block(c, id)) found = 1;
      continue;
    }
    found = 1;
  }
  free(memo);
  return found;
}

/* `Subclass.create` where `create` is an inherited class method whose body
   does `new(...)`: Ruby's bare `new` constructs the *calling* class, so copy
   the inherited cls method into each calling subclass (the copy's class_id
   makes codegen's `new` resolve to that subclass). The defining-class source
   is DCE'd unless it is itself called directly. Covers #224 / #229 / #1451. */
/* A reopening of Object can first supply the implementation after
   the forwarding method has already run. Use the same cell and hidden
   chain as a late extend. Until the def runs, the original forwarder
   without the new link still reports the missing super and its args. */
static void guard_late_super_copy(Compiler *c, int own, int cp, int def) {
  const Scope *s = &c->scopes[own];
  if (def < 0 || elab_def_before_call(c, s->def_node, def)) return;
  int n;
  const int *par = elab_node_parents(c, &n);
  int list = def < n ? par[def] : -1;
  if (nt_kind(c->nt, list) != NK_StatementsNode) return;
  int bh = cmethod_copy_behind_extend(c, own, s->class_id, s->class_id, s->name);
  if (bh < 0) return;
  int cell = 0;
  c->scopes[cp].guard_behind = bh;
  c->scopes[cp].mixin_guarded = prepend_cell(c, &cell);
  prepend_cell_write(c, def, list, def, cell);
}

/* A class method `own` that calls super into its parent's method of the
   name: super runs that method with self still own's class, so a
   class-level @ivar it names is own's class's. The inherited copy above is
   made only for a class that does not define the name; here the parent's
   method is copied into own's class behind a shadow name, and own's super
   reaches the copy (its prepend chain), as extend's copy behind a class's
   own method is reached (extend_class_with). Only a parent's method with no
   super of its own: the copy's super would start at own's class's parent,
   which is that method again. */
static void specialize_super_cmethod(Compiler *c, int own, int snap) {
  Scope *os = &c->scopes[own];
  int ci = os->class_id;
  if (!os->is_cmethod || ci < 0 || !os->name || !scope_body_has_super(c, own) ||
      comp_super_shadow(c, os)) return;
  /* A copy of Module's own replacement starts super after Module.
     Specialize Object's implementation for the same class receiver,
     behind the copy, without exposing it as a new singleton method. */
  if (os->is_cmethod_copy && class_method_vis_of_name(os->name) &&
      comp_replaced_class_core(c, os, os->name) == CORE_MODULE) {
    int obj = comp_core_class(c, CORE_OBJECT);
    int target = obj >= 0 ? call_target(c, -1, obj, os->name, CT_REACH, NULL) : -1;
    if (target >= 0) {
      int cp = cmethod_copy_behind_extend(c, target, c->scopes[target].class_id, ci, os->name);
      if (cp < 0) return;
      int def = c->scopes[target].def_node;
      guard_late_super_copy(c, own, cp, def);
      comp_cprep_chain_add(&c->classes[ci], c->scopes[own].name, c->scopes[cp].name);
    }
    return;
  }
  /* A copy this pass made of an inherited method for a subclass that calls
     it (own >= snap): its super starts above the class that wrote the
     method, not above the subclass, and still runs with self the subclass */
  int from = ci;
  if (own >= snap)
    for (int o = 1; o < snap; o++)
      if (c->scopes[o].def_node == os->def_node && c->scopes[o].is_cmethod) { from = c->scopes[o].class_id; break; }
  /* (a copy of a prepended module's method, whose super an ancestor's prepend chain sends to the copy behind it
     there: that copy is the one copied, behind this one) */
  int behind_of = -1, behind_cls = -1;
  if (own >= snap) {
    char key[320];
    snprintf(key, sizeof key, "self.%s", os->name);
    for (int a = c->classes[ci].parent; a >= 0 && behind_of < 0; a = c->classes[a].parent) {
      const char *t = comp_prep_chain_target(c, a, key);
      if (!t) continue;
      int pm = comp_cmethod_in_class(c, a, t);
      if (pm < 0 || scope_body_has_super(c, pm) || !cmethod_reaches_class_ivar(c, pm, a, 0)) return;
      behind_of = pm; behind_cls = a;
    }
  }
  /* aside while each copy takes the name, then back */
  char *own_name = os->name;
  c->scopes[own].name = sp_xstrdup("\x01own");
  comp_touch_scope_shape(c, c->scopes[own].idx);
  /* Up the chain: each parent's method is copied behind the one whose super
     reaches it, and a parent's own super reaches the next copy, so every
     method of the chain runs with self ci (Rails' LogSubscriber.attach_to
     supers into Subscriber's, and a subclass's own supers into it). */
  int cur = own;
  if (behind_of >= 0) {
    char behind[256];
    snprintf(behind, sizeof behind, "__inc %d %s", c->classes[ci].prep_shadow_count++, own_name);
    specialize_cmethod_for(c, behind_of, behind, behind_cls, ci, 0, -1);
    int cp = comp_cmethod_in_class(c, ci, behind);
    if (cp >= 0 && cp != own) {
      comp_scope_set_shadow(c, cp, SHADOW_INC, own_name);
      comp_cprep_chain_add(&c->classes[ci], own_name, behind);
    }
    free(c->scopes[own].name);
    c->scopes[own].name = own_name;
    comp_touch_scope_shape(c, c->scopes[own].idx);
    return;
  }
  for (int depth = 0; depth < 32; depth++) {
    int par = comp_super_parent(c, from, 1);
    MethodLookup ml = { .def_class = -1 };
    int pm = par >= 0 ? call_target(c, -1, par, own_name, CT_CMETHOD | CT_REACH, &ml) : -1;
    int pdef = pm >= 0 ? ml.def_class : -1;
    if (pm < 0 || pdef < 0 || !cmethod_reaches_class_ivar(c, pm, pdef, 0)) break;
    char behind[256];
    snprintf(behind, sizeof behind, "__inc %d %s", c->classes[ci].prep_shadow_count++, own_name);
    specialize_cmethod_for(c, pm, NULL, pdef, ci, 0, -1);
    int cp = comp_cmethod_in_class(c, ci, own_name);
    if (cp < 0 || cp == own || cp == cur) break;
    free(c->scopes[cp].name);
    c->scopes[cp].name = sp_xstrdup(behind);
    comp_touch_scope_shape(c, c->scopes[cp].idx);
    comp_scope_set_shadow(c, cp, SHADOW_INC, own_name);
    comp_cprep_chain_add(&c->classes[ci], cur == own ? own_name : c->scopes[cur].name, behind);
    if (!scope_body_has_super(c, pm)) break;
    cur = cp;
    from = pdef;
  }
  free(c->scopes[own].name);
  c->scopes[own].name = own_name;
  comp_touch_scope_shape(c, c->scopes[own].idx);
}

/* Is u a write whose value's block is a class body: a class builder's
   (`K = Class.new do ... end`, a constant, constant path or local) or a
   Struct or Data block's (`P = Struct.new(:a) do ... end`)? */
static int body_nest_builder(const NodeTable *nt, int u) {
  NodeKind k = nt_kind(nt, u);
  if (k != NK_ConstantWriteNode && k != NK_LocalVariableWriteNode && k != NK_ConstantPathWriteNode) return 0;
  return class_def_body(nt, u) >= 0;
}

void specialize_inherited_cls_new(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  NodeTable *nt = (NodeTable *)c->nt;
  int snap = c->nscopes;
  sn_begin();
  int node_count = nt->count;   /* don't scan nodes appended by cloning */
  int did_clone = 0;
  SgAliasNames an = sg_alias_names(c);
  /* self in a class body is the class, so a receiver-less call there names a
     class method of THAT class even though the statement belongs to no class
     method scope. Map each such statement to its class up front; the loop below
     then treats it exactly like the `Klass.m` form, so an inherited DSL method
     (`class User < Model; field :id; end`) specializes for User and writes
     User's class-level ivar instead of Model's (#4051). Direct body statements
     only, matching what codegen runs from a class body. */
  int *body_cls = sp_xmalloc((size_t)node_count * sizeof(int));
  if (body_cls) {
    for (int i = 0; i < node_count; i++) body_cls[i] = -1;
    for (int cn = 0; cn < node_count; cn++) {
      if (!class_def_opens_frame(nt, cn)) continue;
      int bci = elab_header_class(c, cn, NULL, NULL);
      if (bci < 0) continue;
      int bd = class_def_body(nt, cn);
      int bn = 0;
      const int *bstmts = bd >= 0 ? nt_arr(nt, bd, "body", &bn) : NULL;
      for (int k = 0; k < bn; k++) {
        int br = bstmts[k] >= 0 && bstmts[k] < node_count && nt_kind(nt, bstmts[k]) == NK_CallNode
                 ? nt_ref(nt, bstmts[k], "receiver") : -2;
        /* (bare, or on self: `self.v = 1` is the class's own call too) */
        if (br == -1 || (br >= 0 && nt_kind(nt, br) == NK_SelfNode && !nt_pass_flag(nt, br, NT_PF_SCLASS_VALUE)))
          body_cls[bstmts[k]] = bci;
      }
    }
  }
  /* The calls a class body runs below its direct statements (in an if, a
     case, a begin, a loop, `a && m`, `m if c`, a block: `[1].each { m }`) are
     the class's own calls too, as far as keeping a source goes: the source
     retention check counts them as direct calls (body_nest). Every
     receiver-less or `self.` call whose nearest enclosing def, class, module
     or `class << self` is a class or module body maps to that class. A call
     counted that runs on another self (an instance_eval block) only keeps a
     source that was kept anyway. */
  int *body_nest = sp_xmalloc((size_t)node_count * sizeof(int));
  if (body_nest) {
    const int *bpar = comp_parent_map(c);
    for (int i = 0; i < node_count; i++) body_nest[i] = -1;
    for (int id = 0; bpar && id < node_count; id++) {
      if (nt_kind(nt, id) != NK_CallNode || (body_cls && body_cls[id] >= 0)) continue;
      int br = nt_ref(nt, id, "receiver");
      if (!(br == -1 || (br >= 0 && nt_kind(nt, br) == NK_SelfNode && !nt_pass_flag(nt, br, NT_PF_SCLASS_VALUE)))) continue;
      /* (a class builder's block, `Base = Class.new do ... end`, and a
         Struct or Data block are the class's body too: class_def_body is
         the block's statements) */
      int u = bpar[id];
      while (u >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, u)) && !body_nest_builder(nt, u)) u = bpar[u];
      if (u < 0 || !(body_nest_builder(nt, u) ||
                     ((nt_kind(nt, u) == NK_ClassNode || nt_kind(nt, u) == NK_ModuleNode) && class_def_opens_frame(nt, u)))) continue;
      body_nest[id] = elab_header_class(c, u, NULL, NULL);
    }
  }
  /* (the lookups below change no scope: they share one walk of the scopes
     per name asked, a batch made again after each copy, which adds a scope
     and sets its class) */
  comp_scope_batch_begin(c);
  for (int id = 0; id < node_count; id++) {
    NodeKind ty_k = nt_kind(nt, id);
    if (ty_k != NK_CallNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    int ci = -1;
    /* `self.class.m` in an instance method: the receiver is whichever class
       the instance has at run time -- the defining class or any descendant.
       An inherited class method reading class-level @ivars must bind to that
       class's storage, so each descendant gets its own copy (the dispatch
       switches on cls_id to reach it). FFI::Struct's `self.class.layout`
       from `#[]` is the shape: every Struct subclass holds its own layout. */
    if (recv >= 0 && nt_kind(nt, recv) == NK_CallNode) {
      const char *rn = nt_str(nt, recv, "name");
      int rr = nt_ref(nt, recv, "receiver");
      const char *mname = cls_call_name(c, id);
      Scope *encl = comp_scope_of(c, id);
      if (rn && sp_streq(rn, "class") && rr >= 0 && nt_kind(nt, rr) == NK_SelfNode &&
          mname && !sp_streq(mname, "new") && encl && !encl->is_cmethod && encl->class_id >= 0 &&
          !comp_class_is_module(c, &c->classes[encl->class_id])) {
        int base = encl->class_id;
        /* the enclosing class too: one that inherits the method holds its
           own class-level ivars as its descendants do */
        for (int k = 0; k < c->nclasses; k++) {
          if (k != base && !is_descendant(c, k, base)) continue;
          if (call_target(c, id, k, mname, CT_OWN | CT_CMETHOD, NULL) >= 0) continue;
          MethodLookup ml = { .def_class = -1 };
          int mi = call_target(c, id, k, mname, CT_CMETHOD, &ml), def_cls = ml.def_class;
          if (mi < 0 || def_cls == k) continue;
          if (mi >= snap) {
            int orig = -1;
            for (int o = 1; o < snap; o++)
              if (c->scopes[o].def_node == c->scopes[mi].def_node && c->scopes[o].is_cmethod) { orig = o; break; }
            if (orig < 0) continue;
            mi = orig; def_cls = c->scopes[orig].class_id;
            if (def_cls == k) continue;
          }
          int has_new = 0;
          if (cmethod_needs_specialization(c, mi, k, def_cls, &has_new)) {
            comp_scope_batch_end();
            specialize_cmethod_for(c, mi, NULL, def_cls, k, 0, -1);
            comp_scope_batch_begin(c);
          }
        }
      }
      continue;
    }
    /* `raise K` and `raise K, m` call K.exception (desugar_raise_own_exception
       spells it later): where K inherits a `self.exception` of the program's,
       its `new` builds a K, as that call written out has it */
    int raise_ci = -1;
    if (recv < 0 && nt_ref(nt, id, "block") < 0) {
      const char *rn = nt_str(nt, id, "name");
      int rac = 0; const int *rav = nt_call_args(nt, id, &rac);
      if (rn && (sp_streq(rn, "raise") || sp_streq(rn, "fail")) && rac >= 1 && rav &&
          nt_is_const_ref_kind(nt_kind(nt, rav[0])))
        raise_ci = const_node_class_index(c, rav[0]);
    }
    if (raise_ci >= 0) ci = raise_ci;
    else if (recv < 0 ||
        (nt_kind(nt, recv) == NK_SelfNode)) {
      /* a bare (or explicit-self: this pass runs before the desugar that
         drops such receivers) call inside a class-method body: self is the
         class there, so an inherited factory's `new` must construct the
         CALLING class. Clone for the enclosing class exactly like the
         Const-receiver form (`def self.upsert; build { |kv| ... }; end`). */
      Scope *encl = comp_scope_of(c, id);
      if (encl && encl->is_cmethod && encl->class_id >= 0) ci = encl->class_id;
      else if (body_cls && body_cls[id] >= 0) ci = body_cls[id];
      /* (a call deeper in the body, `p v` or a block's, has that self too) */
      else if (recv < 0 || !nt_pass_flag(nt, recv, NT_PF_SCLASS_VALUE)) {
        int bk = self_class_body(c, id);
        if (bk < 0 || bk >= c->nclasses || !c->classes[bk].name) continue;
        ci = bk;
      }
      else continue;
    }
    else {
      NodeKind rk = nt_kind(nt, recv);
      if (!nt_is_const_ref_kind(rk)) continue;
      /* (the class the node names: an alias's too) */
      ci = const_node_class_index(c, recv);
      if (ci < 0) continue;
    }
    int it = 0;
    for (const char *mname; (mname = raise_ci >= 0 ? (it++ ? NULL : "exception") : cm_call_next_name(c, id, ci, &it, 0)); ) {
      if (sp_streq(mname, "new")) continue;
      if (call_target(c, id, ci, mname, CT_OWN | CT_CMETHOD, NULL) >= 0) continue;  /* defined on ci */
      MethodLookup ml = { .def_class = -1 };
      int mi = call_target(c, id, ci, mname, CT_CMETHOD, &ml), def_cls = ml.def_class, ext = -1;
      /* (a copy an extend of ci makes, which the ask of ci's own above found the call ahead of: the method ci
         inherits answers the call, as the parent's ask at the call tells) */
      if (mi >= 0 && def_cls == ci && c->scopes[mi].is_extend_copy && !c->scopes[mi].mixin_guarded &&
          c->classes[ci].parent >= 0) {
        ext = mi;
        ml = (MethodLookup){ .def_class = -1 };
        mi = call_target(c, id, c->classes[ci].parent, mname, CT_CMETHOD, &ml); def_cls = ml.def_class;
      }
      if (mi < 0 || def_cls == ci) continue;                   /* not inherited */
      /* The nearest inherited copy may itself be a fresh specialization built
         this pass for an INTERMEDIATE subclass (index >= snap); specializing
         from it would re-attribute that intermediate's storage. Remap to the
         ORIGINAL (same def_node, index < snap) so ci binds its own civ_. */
      if (mi >= snap) {
        int orig = -1;
        for (int o = 1; o < snap; o++)
          if (c->scopes[o].def_node == c->scopes[mi].def_node && c->scopes[o].is_cmethod) { orig = o; break; }
        if (orig < 0) continue;
        mi = orig; def_cls = c->scopes[orig].class_id;
        if (def_cls == ci) continue;
      }
      int has_new = 0;
      if (!cmethod_needs_specialization(c, mi, ci, def_cls, &has_new)) continue;
      /* Clone mi for ci and, transitively, the inherited intermediates it reaches
         (#1451). nscopes growth below stands in for the old did_clone flag. */
      comp_scope_batch_end();
      if (ext >= 0) cmethod_copy_behind_extend(c, mi, def_cls, ci, c->scopes[ext].name);
      else specialize_cmethod_for(c, mi, NULL, def_cls, ci, 0, -1);
      comp_scope_batch_begin(c);
    }
  }
  comp_scope_batch_end();
  /* A Class value the analysis cannot pin (`CONTAINERS.fetch(ext).open`)
     runs an inherited class method on whichever class it holds, so its bare
     `new` must construct that class. Each class escaping as a value gets its
     own copy once a call on a non-constant receiver names the method. The
     targets are chosen before any copy exists: a copy made for an
     intermediate class would otherwise hide the original from its
     subclasses. */
  int has_ie = 0;
  for (int id = 0; id < node_count; id++) {
    if (nt_kind(nt, id) == NK_CallNode && nt_name_is2(nt, id, SYM_INSTANCE_EVAL, SYM_INSTANCE_EXEC)) {
      has_ie = 1;
      break;
    }
  }
  comp_scope_batch_begin(c);   /* (as above: the targets are chosen by lookups alone) */
  for (int mi = 1; mi < snap; mi++) {
    if (!c->scopes[mi].is_cmethod || !c->scopes[mi].name || c->scopes[mi].class_id < 0) continue;
    int def_cls = c->scopes[mi].class_id;
    const char *mname = c->scopes[mi].name;
    int *tgt = NULL, ntgt = 0, nds = 0;
    const int *ds = comp_descendants(c, def_cls, &nds);   /* (ascending, as the loop over every class was) */
    for (int di = 0; di < nds; di++) {
      int k = ds[di];
      if (k == def_cls || !is_descendant(c, k, def_cls) || !class_value_escapes(c, k)) continue;
      /* the original, or a copy made above for an intermediate class */
      int kmi = comp_cmethod_in_chain(c, k, mname, NULL);
      if (kmi != mi && (kmi < snap || c->scopes[kmi].def_node != c->scopes[mi].def_node ||
                        c->scopes[kmi].class_id == k)) continue;
      int has_new = 0;
      if (!cmethod_needs_specialization(c, mi, k, def_cls, &has_new)) continue;
      int *nt2 = sp_xrealloc(tgt, sizeof(int) * (size_t)(ntgt + 1));
      if (!nt2) break;
      tgt = nt2; tgt[ntgt++] = k;
    }
    if (ntgt > 0 && name_called_on_dynamic_recv(c, mi, tgt, ntgt, node_count, &an, has_ie)) {
      comp_scope_batch_end();
      for (int t = 0; t < ntgt; t++) specialize_cmethod_for(c, mi, NULL, def_cls, tgt[t], 0, -1);
      comp_scope_batch_begin(c);
    }
    free(tgt);
  }
  comp_scope_batch_end();
  /* A host calls an inherited class method on the class value of a class
     --ext-class exports with no call node in the program (sp_ext_send by
     name), so the row of that class must run it on the class's own
     class-level ivars: each exported descendant gets its own copy, chosen
     as the escaping class values above are. */
  if (g_ext_classes && *g_ext_classes)
    for (int mi = 1; mi < snap; mi++) {
      if (!c->scopes[mi].is_cmethod || !c->scopes[mi].name || c->scopes[mi].class_id < 0) continue;
      int def_cls = c->scopes[mi].class_id;
      const char *mname = c->scopes[mi].name;
      int nds = 0;
      const int *ds0 = comp_descendants(c, def_cls, &nds);
      /* (a copy: the copies made below may rebuild the lists) */
      int *ds = nds > 0 ? sp_xmalloc(sizeof(int) * (size_t)nds) : NULL;
      if (nds > 0) memcpy(ds, ds0, sizeof(int) * (size_t)nds);
      for (int di = 0; di < nds; di++) {
        int k = ds[di];
        if (k == def_cls || !is_descendant(c, k, def_cls) || !ext_class_exported(c, k)) continue;
        int kmi = comp_cmethod_in_chain(c, k, mname, NULL);
        if (kmi != mi && (kmi < snap || c->scopes[kmi].def_node != c->scopes[mi].def_node ||
                          c->scopes[kmi].class_id == k)) continue;
        int has_new = 0;
        if (cmethod_needs_specialization(c, mi, k, def_cls, &has_new))
          specialize_cmethod_for(c, mi, NULL, def_cls, k, 0, -1);
      }
      free(ds);
    }
  /* a class's own class method whose super reaches its parent's */
  /* (the copies made above for subclasses as well: each copy's super runs
     on its own class) */
  for (int own = 1, end = c->nscopes; own < end; own++) specialize_super_cmethod(c, own, snap);
  did_clone = (c->nscopes > snap);
  /* Index of every CallNode with a constant receiver, built once: the
     called-direct check below otherwise rescans all nodes per shadowed cmethod
     (O(cmethods * nodes)). */
  int *ccall = sp_xmalloc((size_t)node_count * sizeof(int));
  /* with each: the receiver's class, the name it calls, and the class method
     that call runs (ccres, -2 until asked). The check asks the same call's
     chain for every shadowed source, each ask a chain lookup through the
     unfrozen scope index (a scan of every scope per class of the chain), and
     the answer is the call's alone: the loop below changes nothing a chain
     reads (it only marks sources). Looked up once per call. */
  int *ccrc = sp_xmalloc((size_t)node_count * sizeof(int)), *ccres = sp_xmalloc((size_t)node_count * sizeof(int));
  const char **ccnm = sp_xmalloc((size_t)node_count * sizeof(char *));
  int nccall = 0;
  if (ccall && ccrc && ccres && ccnm) {
    for (int id = 0; id < node_count; id++) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      int r = nt_ref(nt, id, "receiver");
      NodeKind rk = nt_kind(nt, r);
      if (nt_is_const_ref_kind(rk)) {
        ccall[nccall] = id;
        ccnm[nccall] = cls_call_name(c, id);
        ccrc[nccall] = const_node_class_index(c, r);
        ccres[nccall++] = -2;
      }
    }
  }
  /* DCE the now-shadowed source cls methods that are never called on their
     own defining class. */
  for (int s = 0; s < snap; s++) {
    Scope *src = &c->scopes[s];
    if (!src->is_cmethod || !src->name || src->class_id < 0) continue;
    /* did we specialize this one into a subclass? (a fresh cmethod copy with
       the same name was appended in a descendant class). Match on the class
       hierarchy, not just the name: an unrelated class's cmethod that merely
       shares the name must not be treated as a transplanted source (and DCE'd). */
    int specialized = 0;
    for (int d = snap; d < c->nscopes; d++)
      if (c->scopes[d].is_cmethod && c->scopes[d].name && c->scopes[d].class_id >= 0 &&
          sp_streq(c->scopes[d].name, src->name) &&
          is_descendant(c, c->scopes[d].class_id, src->class_id)) { specialized = 1; break; }
    if (!specialized) continue;
    /* keep it if some <Class>.<name> call still resolves HERE: the defining
       class itself, or a subclass that got no specialized copy of its own
       (`Sub2.describe` when only Sub needed one) -- that call is emitted
       against this source, so DCEing it left an undefined reference. */
    int called_direct = 0;
    /* one memo for the three walks below: nothing they read changes until
       the source is marked after them */
    signed char *cmemo = cm_names_memo(&an);
    for (int ii = 0; ii < nccall && !called_direct; ii++) {
      const char *nm1 = ccnm[ii];
      int rc = ccrc[ii];
      if (!nm1 || rc < 0) continue;
      /* the source's own name on its own class, or whatever the call's name
         runs on its class being this source */
      if (sp_streq(nm1, src->name) && rc == src->class_id) { called_direct = 1; break; }
      if (cls_call_runs_written(c, ccall[ii], rc, s)) { called_direct = 1; break; }
      /* (a computed send on the class may run the source by its name) */
      if (cls_call_computed_send(c, ccall[ii]) && call_target(c, ccall[ii], rc, src->name, CT_CMETHOD, NULL) == s) {
        called_direct = 1;
        break;
      }
      if (ccres[ii] == -2) ccres[ii] = call_target(c, ccall[ii], rc, nm1, CT_CMETHOD, NULL);
      if (ccres[ii] == s) called_direct = 1;
    }
    /* ... or if a bare call inside some class-method body still resolves to
       this source (a class with no specialized copy of its own). The bodies
       cloned for the specialized copies (past node_count) count too: a
       superclass method's copy made for the source's class calls the source
       by name, and is emitted against it. */
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      if (called_direct) break;
      int r2 = nt_ref(nt, id, "receiver");
      if (r2 >= 0 && nt_kind(nt, r2) != NK_SelfNode) continue;
      Scope *encl2 = comp_scope_of(c, id);
      if (encl2 && encl2->is_cmethod && encl2->class_id >= 0 && cls_call_runs_written(c, id, encl2->class_id, s)) { called_direct = 1; break; }
      const char *nm2 = cls_call_computed_send(c, id) ? src->name : cls_call_name(c, id);
      if (!nm2 || !cm_call_names(c, nm2, s, &src->class_id, 1, &an, cmemo)) continue;
      Scope *encl = comp_scope_of(c, id);
      if (!encl || !encl->is_cmethod || encl->class_id < 0) continue;
      if (call_target(c, id, encl->class_id, nm2, CT_CMETHOD, NULL) == s) called_direct = 1;
    }
    /* ... or if a receiver-less call in a class BODY resolves to this source:
       self there is the class, and a class that needed no specialized copy of
       its own emits that call against this one. */
    for (int id = 0; id < node_count && !called_direct; id++) {
      int bcl = body_cls && body_cls[id] >= 0 ? body_cls[id] : body_nest ? body_nest[id] : -1;
      if (bcl < 0) continue;
      /* (a literal-symbol send runs its target: `send(:record, v)` calls record;
         and a class that defines its own `send` runs that method by the
         name as written) */
      if (cls_call_runs_written(c, id, bcl, s)) { called_direct = 1; break; }
      const char *nm3 = cls_call_computed_send(c, id) ? src->name : cls_call_name(c, id);
      if (!nm3 || !cm_call_names(c, nm3, s, &src->class_id, 1, &an, cmemo)) continue;
      if (call_target(c, id, bcl, nm3, CT_CMETHOD, NULL) == s) called_direct = 1;
    }
    /* ... or if an `obj.class.<name>` call exists anywhere. That compiles to a
       switch over the receiver's cls_id whose DEFAULT arm calls this source, so
       the source is referenced even though no `Const.<name>` call names it, and
       DCEing it left the arm pointing at a symbol that was never emitted --
       an implicit declaration, mistyped arms, and a link error (#4053). A
       `superclass.<name>` call is a switch over a Class value the same way, and
       its value may be this source's own class. */
    for (int id = 0; id < node_count && !called_direct; id++) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm4 = cls_call_computed_send(c, id) ? src->name : cls_call_name(c, id);
      if (!nm4 || !cm_call_names(c, nm4, s, &src->class_id, 1, &an, cmemo)) continue;
      int r4 = nt_ref(nt, id, "receiver");
      if (r4 < 0 || nt_kind(nt, r4) != NK_CallNode) continue;
      const char *rn4 = nt_str(nt, r4, "name");
      if (rn4 && (sp_streq(rn4, "class") || sp_streq(rn4, "superclass"))) called_direct = 1;
    }
    /* ... or if a super in a class method reaches it (by an alias's name
       too: `def self.new(*a) = super` into `alias_method :new, :civil`),
       which is emitted against this source */
    for (int id = 0; id < node_count && !called_direct; id++) {
      if (!nt_is_super_kind(nt_kind(nt, id))) continue;
      Scope *es = comp_scope_of(c, id);
      if (es && es->is_cmethod && es->class_id >= 0 && cplan_super_target(c, id, es, NULL) == s) called_direct = 1;
    }
    /* ... or if a `raise K` names a class whose `exception` it is
       (desugar_raise_own_exception spells the call later) */
    if (!called_direct && src->name && sp_streq(src->name, "exception"))
      for (int id = 0; id < node_count && !called_direct; id++) {
        int ro = nt_kind(nt, id) == NK_CallNode ? raise_class_operand(nt, id) : -1;
        int rci = ro >= 0 && nt_is_const_ref_kind(nt_kind(nt, ro)) ? const_node_class_index(c, ro) : -1;
        if (rci >= 0 && call_target(c, id, rci, "exception", CT_CMETHOD, NULL) == s) called_direct = 1;
      }
    /* ... or if the defining class itself escapes as a value a dynamic
       receiver's call can reach */
    if (!called_direct && class_value_escapes(c, src->class_id) &&
        name_called_on_dynamic_recv(c, s, &src->class_id, 1, node_count, &an, has_ie)) called_direct = 1;
    /* ... or if a host calls it by name through the table of --ext-class:
       the thunk of the defining class's row is emitted against this source */
    if (!called_direct && ext_scope_host_callable(c, s)) called_direct = 1;
    free(cmemo);
    if (!called_direct) src->is_transplanted_source = 1;
  }
  free(ccall); free(ccrc); free(ccres); free(ccnm);
  free(body_cls);
  free(body_nest);
  free(an.nm);
  sn_end();
  /* The cloned bodies introduced new local/ivar nodes; intern them. */
  if (did_clone) register_locals(c);
  mtab_leave(c);
}

/* For each class, find `prepend M` declarations and transplant M's instance
   methods into the class with shadow-chain renaming so `super` can route
   from M's body to the original (now renamed) class body. */
/* Process `prepend M` calls in a single class body. Split out of
   register_prepends so a REOPEN's body is scanned too: only the def_node's
   was, and a `prepend` in `class B ... end; class B; prepend Guard; end`
   compiled and did nothing -- while being the very form the explicit-receiver
   diagnostic recommends (#4200). */
/* The class body `body` of class ci, where its statement reopens the class
   at a file's top level after the class's first body ran (`class Dog; ...;
   end; d.speak; class Dog; prepend Loud; end`): that statement, or -1. */
/* Does node hold a call that runs where it stands: a call outside a def,
   a class body or a block, other than a declaration (include, attr_reader,
   private, ...)? */
static int body_stmt_calls(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_scope_owner_kind(k) ||
      nt_is_block_kind(k)) return 0;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    int recv = nt_ref(nt, node, "receiver");
    int sg_self = nt_self_singleton_class(nt, recv);
    int decl = nm && (recv < 0 || sg_self) &&
               (is_mixin_call(nm) || is_attr_decl_reader(nm) || is_attr_decl_writer(nm) || visibility_of_name(nm) ||
                is_alias_method_name(nm) || is_define_method_name(nm) || is_define_singleton_method_name(nm));
    if (!decl) return 1;
    { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); )
        if ((!sg_self || _ch != recv) && body_stmt_calls(nt, _ch)) return 1; }
    return 0;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (body_stmt_calls(nt, _ch)) return 1; }
  return 0;
}
/* In a class's first body, a statement ahead of its first prepend (or
   singleton prepend) that runs a call: the call ran before the prepend */
static int prepend_after_call(Compiler *c, int ci, int body) {
  const NodeTable *nt = c->nt;
  int n = 0, bn = 0;
  BodyMix *mx = body_mixins(c, ci, body, -1, 1u << LR_PREPEND | 1u << LR_SG_PREPEND, &n);
  int first = n ? mx[0].stmt : -1;
  for (int j = 1; j < n; j++) if (elab_sort_key(c, mx[j].stmt) < elab_sort_key(c, first)) first = mx[j].stmt;
  free(mx);
  const int *bb = first >= 0 && body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn && bb[i] != first; i++) if (body_stmt_calls(nt, bb[i])) return 1;
  return 0;
}
static int prepend_late_stmt(Compiler *c, int ci, int body, int only_stmt, int nested, int string_readers, unsigned kinds) {
  const NodeTable *nt = c->nt;
  int nb = 0;
  if (body < 0) return -1;
  const LrOpen *ob = elab_class_bodies(c, ci, &nb);
  int fl = foreign_late_stmt(c, ci, body, only_stmt, ob, nb, kinds);
  if (fl >= 0) return fl;
  /* String already exists before the first body that reopens it, even
     when the load record places that body inside a block. */
  int core_string = string_readers && ci == comp_core_class(c, CORE_STRING);
  /* The first body can run a call before its own prepend as well. */
  if (nb >= 1 && ob[0].body == body && nt_kind(nt, ob[0].node) == NK_ClassNode &&
      (core_string || prepend_after_call(c, ci, body))) {
    int s = ob[0].node, f, rank, cp = nt_ref(nt, s, "constant_path");
    elab_top_place(c, s, &f, &rank);
    if (cp >= 0 && (nt_is_const_ref_kind(nt_kind(nt, cp))) && f >= 0 &&
        ((core_string && elab_point_of(c, s).region >= 0) ||
         comp_parent_map(c)[s] == prog_root_stmts(c, f))) return s;
  }
  for (int k = 1; k < nb; k++) {
    int s = ob[k].node, f, rank;
    if (nt_kind(nt, s) != NK_ClassNode || nt_ref(nt, s, "body") != body) continue;
    int cp = nt_ref(nt, s, "constant_path");
    elab_top_place(c, s, &f, &rank);
    /* the guard answers unless the header is known to come first: another
       region's runs at a time the record does not fix */
    LoadPoint p0 = elab_point_of(c, ob[0].node), p1 = elab_point_of(c, s);
    int o = elab_cmp(p0, p1);
    if (cp >= 0 && (nt_is_const_ref_kind(nt_kind(nt, cp))) && f >= 0 && (nested || comp_parent_map(c)[s] == prog_root_stmts(c, f)) &&
        (o == PROG_BEFORE || (o == PROG_UNKNOWN && p0.region >= 0 && p1.region >= 0))) return s;
    return -1;
  }
  return -1;
}
/* The cell a later prepend's statement sets, numbered on first use: the
   guard entries of the copies it makes read it (Scope.mixin_guarded) */
static int prepend_cell(Compiler *c, int *cell) {
  if (!*cell) *cell = ++c->n_prepend_cells;
  return *cell;
}
/* ...the writes of a later prepend's cell (ver_cell_put), each recorded
   as the load record records a write (the global's readers ask it): 1
   after statement `after` of list `list`, the prepend's, and 0 ahead of
   the first statement of the file of `late`, the top-level statement that
   makes it, so that the cell holds an Integer wherever a guard entry
   reads it */
/* The cell writes a mixin pass made, recorded together at its end
   (cell_writes_flush): recording one rebuilds the record's map of the
   nodes the pass has added since, which per write made a program of N
   late mixins N^2 (Compiler.cell_writes) */
static void cell_write_note(Compiler *c, int stmt) {
  struct CellWrites *cw = &c->cell_writes;
  if (!cw->defer) { elab_record_write(c, stmt); return; }
  SP_VEC_ENSURE(cw->w, cw->cap, cw->n + 1, 16);
  cw->w[cw->n++] = stmt;
}
/* (and the passes ask the record of the program's own statements only --
   a late mixin's, a class's first body's -- which their copies and cell
   writes do not move: the record's map is held through the pass, made at
   its first question, rather than rebuilt at each after an edit) */
static void cell_writes_defer(Compiler *c) { c->cell_writes.defer = 1; elab_hold(c, 1); }
/* ...the seeds a pass made, placed ahead of each list's first statement in
   one rebuild of the list: the newest first, as one insertion ahead of the
   first statement at a time placed them (a rebuild per seed made a program
   of N late mixins N^2) */
static void cell_seeds_place(Compiler *c) {
  struct CellWrites *cw = &c->cell_writes;
  int *g = cw->nseed ? sp_xmalloc(sizeof(int) * (size_t)cw->nseed) : NULL;
  for (int i = cw->nseed - 1; i >= 0; i--) {
    int list = cw->seed[i].list, ng = 0;
    if (list < 0) continue;
    for (int j = i; j >= 0; j--)
      if (cw->seed[j].list == list) { g[ng++] = cw->seed[j].g; cw->seed[j].list = -1; }
    ver_list_put_ahead((NodeTable *)c->nt, list, g, ng);
  }
  free(g);
  cw->nseed = 0;
}
static void cell_writes_flush(Compiler *c) {
  struct CellWrites *cw = &c->cell_writes;
  cell_seeds_place(c);
  elab_hold(c, 0);
  for (int i = 0; i < cw->n; i++) elab_record_write(c, cw->w[i]);
  cw->n = 0;
  cw->defer = 0;
}
/* ...the first of a later prepend's cell writes alone, 1 after
   statement `after` of list `list` (a later mixin setting an earlier
   one's cells, mixin_cells_set) */
static int prepend_cell_set_at(Compiler *c, int list, int stmt, int cell, int after) {
  char name[32];
  ver_prepend_cell_name(cell, name);
  int g = ver_cell_put(c, name, list, stmt, after, 1);
  cell_write_note(c, g);
  return g;
}
static void prepend_cell_set(Compiler *c, int list, int after, int cell) {
  prepend_cell_set_at(c, list, after, cell, 1);
}
static void prepend_cell_seed(Compiler *c, int late, int cell) {
  int f, rank, n = 0;
  char name[32];
  ver_prepend_cell_name(cell, name);
  elab_top_place(c, late, &f, &rank);
  const int *st = f >= 0 ? nt_arr(c->nt, prog_root_stmts(c, f), "body", &n) : NULL;
  if (!n) return;
  int list = prog_root_stmts(c, f);
  struct CellWrites *cw = &c->cell_writes;
  if (!cw->defer) { cell_write_note(c, ver_cell_put(c, name, list, st[0], 0, 0)); return; }
  /* (in a pass, placed at its end with the pass's other seeds: cell_seeds_place) */
  if (cw->nseed == cw->cseed) cw->seed = sp_xrealloc(cw->seed, sizeof *cw->seed * (size_t)(cw->cseed = cw->cseed ? 2 * cw->cseed : 16));
  int g = ver_cell_node(c, name, st[0], 0);
  cw->seed[cw->nseed++] = (struct CellSeed){ list, g };
  cell_write_note(c, g);
}
static int prepend_cell_write_at(Compiler *c, int late, int list, int stmt, int cell, int after) {
  int g = prepend_cell_set_at(c, list, stmt, cell, after);
  struct CellWrites *cw = &c->cell_writes;
  if (cell >= cw->nat) {
    int n = cell + 16;
    cw->at = sp_xrealloc(cw->at, sizeof(int) * (size_t)n);
    for (int i = cw->nat; i < n; i++) cw->at[i] = -1;
    cw->nat = n;
  }
  if (cw->at[cell] < 0) cw->at[cell] = stmt;
  prepend_cell_seed(c, late, cell);
  return g;
}
static void prepend_cell_write(Compiler *c, int late, int list, int after, int cell) {
  prepend_cell_write_at(c, late, list, after, cell, 1);
}

/* Has module mod been prepended into class ci already: ci holds a copy
   its prepend made? */
static int mixin_prepended(Compiler *c, int ci, int mod) {
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].class_id == ci && c->scopes[s].is_prepend_copy && c->scopes[s].origin_module_ci == mod + 1)
      return 1;
  return 0;
}

/* A later occurrence supplies a second position when the first one may
   have been skipped. Both positions select on the first executed site. */
static int conditional_prepend_cell(Compiler *c, int ci, int mod, int placement) {
  int cell = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *m = &c->scopes[s];
    if (m->class_id != ci || !m->is_prepend_copy || m->origin_module_ci != mod + 1) continue;
    if (!m->mixin_conditional) return 0;
    if (m->mixin_guard_value == placement) return -1;
    cell = m->mixin_guarded;
  }
  return cell;
}

static void process_prepend_body(Compiler *c, int ci, int body, int only_stmt) {
  const NodeTable *nt = c->nt;
  int ordinary_late = prepend_late_stmt(c, ci, body, only_stmt, 1, 0, 1u << LR_PREPEND);
  int core_string = ci == comp_core_class(c, CORE_STRING);
  int reader_late = core_string ? prepend_late_stmt(c, ci, body, only_stmt, 1, 1, 1u << LR_PREPEND) : ordinary_late;
  /* a module's prepend goes wherever the module is mixed in, which brings
     it in front of the module (body_mixins) */
  if (comp_class_is_module(c, &c->classes[ci])) return;
  {
    int n = 0;
    /* prepend A, B has A first in the ancestor chain: install B first. */
    BodyMix *mx = body_mixins(c, ci, body, only_stmt, 1u << LR_PREPEND, &n);
    for (int j = 0; j < n; j++) {
      int mod_id = mx[j].mod, cell = 0;
      if (mod_id < 0) continue;
      /* a reopening's prepend, also one that may not run: the cell its
         copies' guard entries read is set right after it, where it runs */
      int string_chain = core_string && string_reader_prepend(c, ci, mod_id);
      int late = string_chain ? reader_late : ordinary_late;
      if (late < 0 && mx[j].conditional && !core_string)
        late = mx[j].body > 0 || mx[j].ubranch ? mixin_body_late_stmt(c, ci, body) : mixin_cond_late_stmt(c, ci, body);
      int list = mx[j].list, at = list == body ? late : mx[j].stmt;
      int stmt_here = late >= 0 && list_has_stmt(nt, list, mx[j].stmt);
      int layered = stmt_here && !string_chain && !mx[j].conditional && mixin_layers_call_super(c, ci, mod_id, at, mx[j].stmt);
      int here = stmt_here && !mixin_rebrought_behind(c, ci, mod_id, at) && !mixin_meets_plain_late(c, ci, mod_id) && !layered;
      if (mx[j].conditional && !here) {
        if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_declined", 1);
        continue;
      }
      int placement = mx[j].stmt + 2;
      int earlier = string_chain && here ? conditional_prepend_cell(c, ci, mod_id, placement) : 0;
      if (earlier < 0) continue;   /* the same module already occurs in this call */
      if (!earlier) placement = 0;
      if (earlier) cell = earlier;
      /* a module prepended before, or one such a module brings, is among
         the class's ancestors already: CRuby's prepend of it changes
         nothing (`prepend M` then `prepend Base`, where M includes Base),
         but where that prepend may not have run, this one sets its cells */
      if (!earlier) {
        const ClassInfo *cls = &c->classes[ci];
        int nd = 0;
        int *done = sp_xmalloc(sizeof(int) * (size_t)(cls->nprepended_mods > 0 ? cls->nprepended_mods : 1));
        for (int m = 0; m < cls->nprepended_mods; m++)
          if (mixin_prepended(c, ci, cls->prepended_mods[m])) done[nd++] = cls->prepended_mods[m];
        int brought = mixin_already_brought(c, ci, mod_id, LR_PREPEND, done, nd, NULL, -1);
        free(done);
        if (brought && here) {
          if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
          mixin_cells_set(c, ci, mod_id, 1, list, mx[j].stmt);
        }
        if (brought) {
          if (mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
          continue;
        }
      }
      /* its readers answer in front of the class's own, as its methods do */
      for (int r = 0; r < c->classes[mod_id].nreaders; r++) {
        char ivname[256];
        snprintf(ivname, sizeof ivname, "@%s", c->classes[mod_id].readers[r]);
        comp_ivar_intern(&c->classes[ci], ivname, IVS_INST);
        comp_add_own_reader(&c->classes[ci], c->classes[mod_id].readers[r]);
      }
      /* Transplant each instance method of the module into class ci. */
      int snap = c->nscopes;
      int *made = sp_xcalloc((size_t)(snap > 0 ? snap : 1), sizeof(int));
      for (int ms = 0; ms < snap; ms++) {
        Scope *sc = &c->scopes[ms];
        if (sc->class_id != mod_id || sc->is_cmethod || !sc->name) continue;
        const char *method_name = sc->name;
        char hidden[256];
        /* a hidden copy the module holds comes over under one of ci's own
           hidden names, in front of nothing (include_chain_copy), unless a
           module prepended before brought the same one */
        if (sc->shadow) {
          int have = mixin_copy_held(c, ci, sc, snap, LR_PREPEND);
          if (have >= 0) { made[ms] = have + 1; continue; }
          mixin_shadow_name(c, ci, sc, hidden, sizeof hidden);
          method_name = hidden;
        }
        /* a later version of a method of the module's: a version of the
           earlier one's copy, under its name, with its guard
           (mixin_prev_version); a layer of its own in front of it among
           an unguarded prepend's copies that may not run, as an include's
           (include_module_methods) */
        int prev = sc->shadow || (stmt_here && !here) ? -1 : mixin_prev_version(c, mod_id, ms, made), vguard = -1;
        if (prev >= 0 && c->scopes[prev].mixin_guarded && sp_streq(comp_scope_user_name(&c->scopes[prev]), method_name)) {
          snprintf(hidden, sizeof hidden, "%s", c->scopes[prev].name);
          method_name = hidden;
          vguard = prev;
        }
        int active_mi = sc->shadow || prev >= 0 ? -1 : comp_method_in_class(c, ci, method_name);
        int str_reader = ci == comp_core_class(c, CORE_STRING) && is_string_boxed_reader(method_name);
        int guard = here && !sc->shadow && prev < 0 &&
                    (active_mi >= 0 || str_reader || mx[j].conditional || !is_builtin_reopen(c->classes[ci].name)),
            behind = active_mi;
        /* A later prepend's cell selects the builtin or inherited method
           behind the copy until the prepend runs. */
        if (guard && active_mi < 0) {
          int builtin_arity = str_reader ? string_boxed_reader_arity(method_name) : -1;
          behind = mixin_method_behind(c, ci, method_name, sc->def_node, builtin_arity);
          sc = &c->scopes[ms];   /* mixin_method_behind's comp_scope_new may realloc */
          method_name = sc->name;
          guard = behind >= 0;
        }
        if (active_mi >= 0) {
          Scope *active = &c->scopes[active_mi];
          char shadow[256];
          comp_shadow_name(c, ci, method_name, shadow, sizeof shadow);
          /* Rename any existing chain entry for method_name to use shadow. */
          ClassInfo *cif = &c->classes[ci];
          for (int kk = 0; kk < cif->nprep_chain; kk++) {
            if (sp_streq(cif->prep_from[kk], active->name)) {
              free(cif->prep_from[kk]);
              cif->prep_from[kk] = sp_xstrdup(shadow);
              break;
            }
          }
          /* Rename the currently active scope to the shadow name, with an
             earlier mixin's copies of its module's other versions of the
             name, which are versions of it (mixin_prev_version), by the
             copy's own name */
          mixin_copies_rename(c, ci, active_mi, shadow, SHADOW_PREP, method_name, 1, 0);
          /* Record the new dispatch chain entry: method_name -> shadow. */
          comp_prep_chain_add(&c->classes[ci], method_name, shadow);
          /* Visibility is registered before prepends, by name: the class's
             `private`/`protected` for method_name was declared for the body
             just renamed, so it moves with that body, and method_name now
             names the module's copy, which takes the module's own. Left by
             name, a public module method over a private class one was
             refused as private, and a private one over a public one was
             called. */
          {
            int had = -1;
            for (int vi = 0; vi < cif->nvis; vi++)
              if (sp_streq(cif->vis_names[vi], method_name)) { had = cif->vis_kinds[vi]; break; }
            if (had >= 0) comp_method_vis_set(cif, shadow, had);
            comp_method_vis_set(cif, method_name, comp_method_vis(&c->classes[mod_id], method_name));
          }
        }
        /* CLONE the module method into class ci rather than MOVING it. The
           same module can be prepended by more than one class, and moving
           gave the first prepender the scope and left every later one with
           nothing to transplant -- its prepend did nothing, silently, and
           the call fell through to the included chain (#4039). The include
           path clones for this reason among others; a prepended module has
           the same need. */
        {
          int ms_i = ms;
          int dst_i = scope_clone_method(c, ms_i, ci, method_name, 0,
                                         SCM_DESUGAR_BUILTIN | SCM_MARK_INC_CLONE | SCM_COPY_REACHABLE);
          comp_scope_copy_shadow(c, dst_i, vguard >= 0 ? vguard : ms_i, NULL);
          sc = &c->scopes[ms_i];
          Scope *dst = &c->scopes[dst_i];
          dst->is_include_copy = 1;
          dst->is_prepend_copy = 1;
          /* a call reaches the method behind it until the reopening's
             statement has run (Scope.mixin_guarded) */
          if (guard) { dst->mixin_guarded = prepend_cell(c, &cell); dst->guard_behind = behind; }
          else if (vguard >= 0) { dst->mixin_guarded = c->scopes[vguard].mixin_guarded; dst->guard_behind = c->scopes[vguard].guard_behind; }
          /* (a clone of a module's own guarded copy keeps the module's cell, in front of the clone of its behind,
             set below, as an include's does: unguarded, a super in the module's method reached the copy of what
             the module includes under an `if` that did not run) */
          int mod_guard = !guard && vguard < 0 && sc->shadow && sc->mixin_guarded && sc->guard_behind >= 0;
          /* (only one a method of the module's own of the name reaches by its super) */
          if (mod_guard) {
            const char *usr = comp_scope_user_name(sc);
            int mod_own = 0;
            for (int k = 0; k < snap && !mod_own; k++)
              mod_own = c->scopes[k].class_id == mod_id && !c->scopes[k].shadow && !c->scopes[k].is_cmethod && c->scopes[k].name &&
                        usr && sp_streq(c->scopes[k].name, usr);
            mod_guard = mod_own;
          }
          if (mod_guard) { dst->mixin_guarded = sc->mixin_guarded; dst->guard_behind = -2 - sc->guard_behind; }
          if (dst->mixin_guarded && !mod_guard) dst->mixin_guard_value = placement;
          /* (...and the clone of the method behind them, a hidden `def = super`, is one too) */
          if (sc->super_behind) dst->super_behind = sc->super_behind;
          dst->mixin_conditional = dst->mixin_guarded && !mod_guard && (mx[j].conditional || earlier);
          dst->mixin_plain_late = stmt_here && !layered && !dst->mixin_guarded;
          dst->mixin_unversioned = stmt_here && !here;
          { dst->origin_module_ci = mod_id + 1; comp_touch_scope(dst->idx); }   /* #owner names the module */
          scope_set_ret(dst, sc->ret);
          /* the module body's ivars belong to the prepending class's layout */
          intern_scope_ivars(c, ms_i, ci);
          sc = &c->scopes[ms_i];
          sc->is_transplanted_source = 1;
          made[ms_i] = dst_i + 1;
          if (guard) prepend_copy_name(c, dst_i);
        }
      }
      /* (a clone of the module's guarded copy stands in front of the clone of its behind) */
      int nmg = 0, *mg = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes - snap + 1));
      for (int d = snap; d < c->nscopes; d++) {
        Scope *m = &c->scopes[d];
        if (m->class_id != ci || !m->mixin_guarded || m->guard_behind >= -1) continue;
        int b = -2 - m->guard_behind;
        m->guard_behind = b >= 0 && b < snap && made[b] ? made[b] - 1 : -1;
        if (m->guard_behind < 0) m->mixin_guarded = 0;
        else mg[nmg++] = d;
        comp_touch_scope_shape(c, d);
      }
      /* M's own chain, in front of the class's own method: a super in M#m
         reaches what M includes before the class */
      include_chain_copy(c, ci, mod_id, made, snap, 0);
      /* (the super of the behind, the module's hidden `def = super`, reaches what the guarded copy's does: the
         class's own method behind the prepend) */
      for (int k = 0; k < nmg; k++) {
        const char *to = comp_prep_chain_target(c, ci, c->scopes[mg[k]].name);
        const char *bn = c->scopes[c->scopes[mg[k]].guard_behind].name;
        if (to && bn && !comp_prep_chain_target(c, ci, bn)) {
          char *t = sp_xstrdup(to);
          comp_prep_chain_add(&c->classes[ci], bn, t);
          free(t);
        }
      }
      free(mg);
      free(made);
      if (cell && string_chain && (mx[j].conditional || earlier)) {
        char name[32];
        ver_prepend_cell_name(cell, name);
        cell_write_note(c, ver_cell_put_first(c, name, list, mx[j].stmt, placement ? placement : 1));
        if (!earlier) prepend_cell_seed(c, late, cell);
      } else if (cell) prepend_cell_write_at(c, late, list, mx[j].stmt, cell, mx[j].body > 0 ? 0 : 1);
      if (here && mx[j].body > 0) nt_node_set_int((NodeTable *)nt, mx[j].stmt, "body_mixin_guarded", 1);
    }
    free(mx);
  }
}

/* For each class, find `prepend M` in ALL class bodies, the reopenings
   included, the same two passes register_includes makes (#4200). */
void register_prepends(Compiler *c) {
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  int nb = 0;
  g_list_has_c = c;
  cell_writes_defer(c);
  ElabBody *bo = elab_all_bodies(c, &nb);
  char *seen_empty = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  c->an.inc_did_clone = 0;
  for (int b = 0; b < nb; b++) {
    if (bo[b].body < 0) {
      if (seen_empty[bo[b].cls]) continue;
      seen_empty[bo[b].cls] = 1;
    }
    process_prepend_body(c, bo[b].cls, bo[b].body, bo[b].only_stmt);
  }
  free(bo); free(seen_empty);
  cell_writes_flush(c);
  /* the cloned bodies introduced new local nodes, as the include clone's do */
  if (c->an.inc_did_clone) register_locals(c);
  mtab_leave(c);
}

/* Does class ci define instance method `name` of its own: a def, or an
   alias the record gives the class (elab_class_surface)? */
static int class_defines_member(Compiler *c, int ci, const char *name) {
  if (call_target(c, -1, ci, name, CT_OWN, NULL) >= 0) return 1;
  int n = 0;
  const ElabSurface *v = elab_class_surface(c, ci, 0, &n);
  for (int i = 0; i < n; i++)
    if (v[i].alias && sp_streq(v[i].name, name)) return 1;
  return 0;
}

/* Does module mod define instance method or attribute name (a writer
   `x=` as attr_writer / attr_accessor :x)? */
static int module_defines_member(Compiler *c, int mod, const char *name) {
  if (mod < 0 || mod >= c->nclasses) return 0;
  if (call_target(c, -1, mod, name, CT_METHODS, NULL) >= 0 || comp_reader_in_chain(c, mod, name, NULL)) return 1;
  size_t ln = strlen(name);
  char base[300];
  if (ln < 2 || name[ln - 1] != '=' || ln - 1 >= sizeof base) return 0;
  memcpy(base, name, ln - 1); base[ln - 1] = 0;
  return comp_writer_in_chain(c, mod, base, NULL) != 0;
}
/* 1 when a module class cls prepends defines name. The load record knows
   each prepend before register_prepends fills prepended_mods, which runs
   after the first inherit_members. */
static int prepend_defines(Compiler *c, int cls, const char *name) {
  const ClassInfo *k = &c->classes[cls];
  for (int m = 0; m < k->nprepended_mods; m++)
    if (k->prepended_mods[m] != cls && module_defines_member(c, k->prepended_mods[m], name)) return 1;
  int n = 0;
  const LrMixin *mx = elab_class_mixins(c, cls, &n);
  for (int i = 0; mx && i < n; i++)
    if (mx[i].kind == LR_PREPEND && mx[i].mod != cls && module_defines_member(c, mx[i].mod, name)) return 1;
  return 0;
}

/* Merge inherited ivar/reader/writer NAMES into subclasses so the struct
   layout is [parent ivars..., own ivars...] (cast-compatible). Types are
   propagated later in the fixpoint. Parent-first order. */
void inherit_members(Compiler *c) {
  /* Parent-before-child order, by dependency rather than by index: a class
     whose superclass is an anonymous Struct (`class Kid < Struct.new(:a)`)
     can be registered BEFORE that Struct, and the old index test skipped it,
     leaving the subclass without the members it inherits (#3576). */
  char *done = (char *)sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
  if (!done) return;
  mtab_enter(c);   /* (construction: the definers read the tables they put methods in) */
  for (int i = 0; i < c->nclasses; i++)
    if (c->classes[i].parent < 0) done[i] = 1;
  for (int round = 0; round < c->nclasses + 1; round++) {
    int progressed = 0;
    for (int i = 0; i < c->nclasses; i++) {
    ClassInfo *ci = &c->classes[i];
    int p = ci->parent;
    if (done[i]) continue;
    if (p < 0 || p >= c->nclasses || !done[p]) continue;  /* parent not merged yet */
    done[i] = 1; progressed = 1;
    ClassInfo *pc = &c->classes[p];
    /* a subclass of a Struct is a Struct: it keeps the members, the positional
       constructor and the member face (#3576); a subclass of a Data class is
       a Data class */
    if (pc->is_struct && !ci->is_struct && !ci->is_data) {
      ci->is_struct = 1;
      ci->is_data = pc->is_data;
      ci->kw_init = pc->kw_init;
    }

    char **old = ci->ivars; TyKind *oldt = (TyKind *)ci->ivar_types; int oldn = ci->nivars;
    /* The per-slot side fields ride along with the names: this rebuild runs
       again after the fixpoint, and dropping them there undid what the
       passes had decided. narrow_object_arrays' pin (ivar_oa_type and
       ivar_int_table) was the one that showed: the ivar kept its narrowed
       type but lost the pin, so the final narrowing no longer saw it as a
       slot, the locals in its component fell back to the poly array, and
       the C did not build (#4642, a controller under a superclass). */
    unsigned char *old_it = ci->ivar_int_table,
                  *old_oc = ci->ivar_oa_conflict, *old_ni = ci->ivar_nullable_int,
                  *old_ne = ci->ivar_nullable_int_elem, *old_ae = ci->ivar_arr_elem_arr_or_nil,
                  *old_aw = ci->ivar_alias_wide, *old_sd = ci->ivar_side;
    TyKind *old_oa = ci->ivar_oa_type; int *old_os = ci->ivar_oa_seed;
    ci->ivars = NULL; ci->ivar_types = NULL;
    { ci->ivar_int_table = NULL; comp_touch_class(ci->idx); }
    ci->ivar_oa_type = NULL; ci->ivar_oa_seed = NULL; ci->ivar_oa_conflict = NULL;
    { ci->ivar_nullable_int = NULL; comp_touch_class(ci->idx); } ci->ivar_nullable_int_elem = NULL; ci->ivar_arr_elem_arr_or_nil = NULL;
    ci->ivar_alias_wide = NULL; ci->ivar_side = NULL;
    ci->nivars = ci->civars = 0;
    #define IV_SIDE_COPY(dst, di, src, si) do { \
      (dst)->ivar_int_table[di] = (src)->ivar_int_table[si]; \
      (dst)->ivar_oa_type[di] = (src)->ivar_oa_type[si]; \
      (dst)->ivar_oa_seed[di] = (src)->ivar_oa_seed[si]; \
      (dst)->ivar_oa_conflict[di] = (src)->ivar_oa_conflict[si]; \
      (dst)->ivar_nullable_int[di] = (src)->ivar_nullable_int[si]; \
      (dst)->ivar_nullable_int_elem[di] = (src)->ivar_nullable_int_elem[si]; \
      (dst)->ivar_arr_elem_arr_or_nil[di] = (src)->ivar_arr_elem_arr_or_nil[si]; \
      (dst)->ivar_alias_wide[di] = (src)->ivar_alias_wide[si]; \
    } while (0)
    /* which of the child's slots the child's own seed pinned, read before
       the parent's pins are copied in below: the two are told apart when
       the parent's pin disagrees with the child's */
    char *own_pin = (char *)sp_xcalloc((size_t)(oldn > 0 ? oldn : 1), 1);
    for (int k = 0; k < oldn && own_pin; k++) own_pin[k] = class_ivar_pinned(ci, old[k]) ? 1 : 0;
    for (int k = 0; k < pc->nivars; k++) {
      int idx = comp_ivar_intern(ci, pc->ivars[k], pc->ivar_side[k]);
      ivar_set_type(ci, idx, pc->ivar_types[k]);
      /* the layouts must stay cast-compatible, so a slot the parent narrowed
         is narrowed the same way here */
      IV_SIDE_COPY(ci, idx, pc, k);
      /* and a slot an --rbs seed pinned in the parent is pinned here too:
         the seed names the field every class below reaches through a
         (Parent*) cast. Copying the type alone let the child's own passes
         widen its slot (a subclass that never assigns the ivar read it as
         nil and unified it to poly) while the parent's stayed pinned, and
         check_class_layout_prefix then refused the program over an
         `attr_accessor x: String?` declared once, in the base class. */
      /* (the parent's nil acceptance only where the child pins none of
         its own: a non-nilable seed of the child's refuses nil) */
      int child_pinned = class_ivar_pinned(ci, pc->ivars[k]);
      if (class_ivar_pinned(pc, pc->ivars[k])) class_pin_ivar(ci, pc->ivars[k]);
      if (class_ivar_pin_nilable(pc, pc->ivars[k]) && !child_pinned) class_pin_ivar_nilable(ci, pc->ivars[k]);
    }
    for (int k = 0; k < oldn; k++) {
      int idx = comp_ivar_intern(ci, old[k], old_sd[k]);
      /* an --rbs-pinned slot keeps its pinned type verbatim through the
         layout rebuild (this runs again AFTER seeds apply; unifying with the
         parent's inferred type here would overwrite the pin) -- UNLESS an
         ancestor carries the same ivar with a conflicting type. The struct
         layouts must stay cast-compatible (a parent method writes the slot
         through a (Parent*) cast of the child), so a pin that would split
         the layouts yields with a warning instead of corrupting every
         inherited read (#1871: a child's `attr_reader id: Integer` under a
         parent assign writing Hash[String, untyped] values). */
      if (class_ivar_pinned(ci, old[k])) {
        int pidx = comp_ivar_index(pc, old[k]);
        TyKind pt = pidx >= 0 ? pc->ivar_types[pidx] : TY_UNKNOWN;
        if (pidx >= 0 && class_ivar_pinned(pc, old[k])) {
          /* the parent's pin, copied above with the parent's type: that
             type is the slot's, whatever the child's passes inferred for it
             before the seed applied (a subclass that never assigns the ivar
             had read it as nil). A seed of the child's own on the same ivar
             that names another type yields to it, as to an ancestor's
             inferred type below, and says so. */
          if (own_pin && own_pin[k] && oldt[k] != TY_UNKNOWN && oldt[k] != pt && !g_opt_strict_rbs) {
            fprintf(stderr,
                    "spinel: warning: --rbs ivar pin %s dropped on %s: ancestor %s pins it as %s (layouts must stay cast-compatible)\n",
                    old[k], ci->name, pc->name, ty_name(pt));
          }
        }
        else if (pidx >= 0 && pt != TY_UNKNOWN && pt != TY_NIL && pt != oldt[k]) {
          if (!g_opt_strict_rbs)
            fprintf(stderr,
                    "spinel: warning: --rbs ivar pin %s dropped on %s: ancestor %s holds it as %s (layouts must stay cast-compatible)\n",
                    old[k], ci->name, pc->name, ty_name(pt));
          class_unpin_ivar(ci, old[k]);
          ivar_set_type(ci, idx, ty_unify(ci->ivar_types[idx], oldt[k]));
        }
        else {
          ivar_set_type(ci, idx, oldt[k]);
        }
      }
      else
        ivar_set_type(ci, idx, ty_unify(ci->ivar_types[idx], oldt[k]));
      /* an own slot keeps its side fields; one the parent also carries took
         the parent's above */
      if (comp_ivar_index(pc, old[k]) < 0 && old_oa) {
        { ci->ivar_int_table[idx] = old_it[k]; comp_touch_class(ci->idx); }
        ci->ivar_oa_type[idx] = old_oa[k]; ci->ivar_oa_seed[idx] = old_os[k];
        ci->ivar_oa_conflict[idx] = old_oc[k]; { ci->ivar_nullable_int[idx] = old_ni[k]; comp_touch_class(ci->idx); }
        ci->ivar_nullable_int_elem[idx] = old_ne[k]; ci->ivar_arr_elem_arr_or_nil[idx] = old_ae[k];
        ci->ivar_alias_wide[idx] = old_aw[k];
      }
      free(old[k]);
    }
    #undef IV_SIDE_COPY
    /* the parent's ivars lead the rebuilt layout, so its members lead them */
    if (pc->is_struct && ci->nmembers < pc->nmembers) ci->nmembers = pc->nmembers;
    free(old); free(oldt); free(old_it); free(old_oa); free(old_os);
    free(old_oc); free(old_ni); free(old_ne); free(old_ae); free(old_aw); free(old_sd); free(own_pin);

    /* An inherited attribute the child overrides with a `def` or an alias
       stops there: the method answers the name for the child and everything
       below it, so copying the flag on let a grandchild read the attribute
       past it -- and a grandchild that re-declares the attribute looked like
       it had only inherited it, so a `super` below it skipped to the def. An
       alias's method may not exist yet (an ancestor's def's copy is made
       once the mixins are in, register_alias_methods), so the record says.
       An attribute the parent undefines stops there too: copied on, it
       looked declared again in the child, and a boxed `sub.x` read it. A
       Struct's readers are its positional members, so they stay. */
    for (int k = 0; k < pc->nreaders; k++) {
      int undeffed = 0;
      for (int j = 0; j < pc->nundefs && !undeffed; j++) undeffed = sp_streq(pc->undefs[j], pc->readers[k]);
      /* a reader the parent's own later def (or alias) replaces is not the
         parent's method any more: the def answers the child too */
      if (!ci->is_struct && elab_inst_attr_replaced(c, p, pc->readers[k])) continue;
      /* nor one a call may meet before it is made: its method, an entry's version, answers the child */
      if (!ci->is_struct && elab_inst_attr_late(c, p, pc->readers[k])) continue;
      /* nor is one a module the parent prepends defines: the module's
         method stands in front of it for the child too */
      if (!ci->is_struct && prepend_defines(c, p, pc->readers[k])) continue;
      if (!class_defines_member(c, i, pc->readers[k]) && (!undeffed || ci->is_struct))
        comp_add_reader(ci, pc->readers[k]);
    }
    for (int k = 0; k < pc->nwriters; k++) {
      char wn[300];
      snprintf(wn, sizeof wn, "%s=", pc->writers[k]);
      if (!ci->is_struct && (elab_inst_attr_replaced(c, p, wn) || elab_inst_attr_late(c, p, wn) || prepend_defines(c, p, wn))) continue;
      if (!class_defines_member(c, i, wn)) comp_add_writer(ci, pc->writers[k]);
    }
    }
    if (!progressed) break;   /* the rest are cycles or dangling parents */
  }
  free(done);
  mtab_leave(c);
}

/* Propagate inherited @ivar types parent -> child. */
int infer_inherited_ivars(Compiler *c) {
  int changed = 0;
  for (int i = 0; i < c->nclasses; i++) {
    ClassInfo *ci = &c->classes[i];
    if (ci->parent < 0) continue;
    ClassInfo *pc = &c->classes[ci->parent];
    for (int k = 0; k < pc->nivars; k++) {
      int idx = comp_ivar_index(ci, pc->ivars[k]);
      if (idx < 0) continue;
      /* and the sides the parent's slot settled to after the rebuild
         (propagate_ivars_up lays an instance field out in the parent) */
      unsigned char had = ci->ivar_side[idx];
      comp_ivar_intern(ci, pc->ivars[k], pc->ivar_side[k]);
      if (ci->ivar_side[idx] != had) changed = 1;
      if (class_ivar_pinned(ci, pc->ivars[k])) {
        /* authoritative -- unless the parent's slot settled to a conflicting
           type after the layout rebuild (same cast-compatibility rule as
           inherit_members; the write reaches this slot through a Parent*). */
        TyKind pt2 = pc->ivar_types[k];
        if (pt2 == TY_UNKNOWN || pt2 == TY_NIL || pt2 == ci->ivar_types[idx]) continue;
        if (!g_opt_strict_rbs)
          fprintf(stderr,
                  "spinel: warning: --rbs ivar pin %s dropped on %s: ancestor %s holds it as %s (layouts must stay cast-compatible)\n",
                  pc->ivars[k], ci->name, pc->name, ty_name(pt2));
        class_unpin_ivar(ci, pc->ivars[k]);
      }
      TyKind merged = ty_unify(ci->ivar_types[idx], pc->ivar_types[k]);
      if (merged != ci->ivar_types[idx]) { ivar_set_type(ci, idx, merged); changed = 1; }
    }
  }
  return changed;
}

/* `@@h = {}` / `@@a = []` followed by `@@h[k] = v` / `@@a.push(x)` elsewhere:
   an empty container literal carries no key/value or element type, so the class
   variable's inferred type stayed UNKNOWN and its file-scope slot was declared
   `sp_int` (the codegen fallback) while the write site emitted a real container
   -- the C compiler rejected the store. Globals (#3205, #3263) and constants
   (#2879) already derive a variant from usage; this is the same rule for class
   variables. Returns UNKNOWN when the RHS is not an empty container. */
/* Does `recv` answer the class variable `cvname`: a read of it, or a
   zero-argument call to a method whose value is that read (`K.h[k] = v`
   through `def self.h = @@h`)? */
/* The zero-parameter methods whose value is a class-variable read, chained
   by name (the read's variable per method), kept while the scopes and the
   nodes stand still (the table's count and version: a node renamed in place
   frees the name this holds). The call-receiver side asked this of every scope per
   index-write site, for every class variable assigned an empty hash, per
   round: on a Rails program (119k scopes) the walk was 6% of a window. */
static ANameHash rcv_names; static int *rcv_first, *rcv_next, rcv_cap;
static const char **rcv_cv;
static const Compiler *rcv_c; static const NodeTable *rcv_nt;
static int rcv_ntc = -1, rcv_nscopes = -1; static unsigned rcv_gen, rcv_ver;
static void rcv_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (rcv_c == c && rcv_nt == nt && rcv_ntc == nt->count && rcv_ver == nt->version &&
      rcv_nscopes == c->nscopes && rcv_gen == comp_scope_index_gen()) return;
  anh_free(&rcv_names); memset(&rcv_names, 0, sizeof rcv_names);
  free(rcv_first); rcv_first = NULL; rcv_cap = 0;
  size_t ns = (size_t)(c->nscopes > 0 ? c->nscopes : 1);
  rcv_next = sp_xrealloc(rcv_next, sizeof(int) * ns);
  rcv_cv = sp_xrealloc(rcv_cv, sizeof(const char *) * ns);
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *s = &c->scopes[mi];
    rcv_next[mi] = -1; rcv_cv[mi] = NULL;
    if (!s->name || s->nparams > 0) continue;
    int last = scope_body_last(c, mi);
    if (last < 0 || nt_kind(nt, last) != NK_ClassVariableReadNode) continue;
    const char *rn = nt_str(nt, last, "name");
    if (!rn) continue;
    int e = anh_find(&rcv_names, s->name);
    if (e < 0) {
      anh_add(&rcv_names, s->name); e = anh_find(&rcv_names, s->name);
      if (e >= rcv_cap) {
        rcv_cap = e + 64;
        rcv_first = sp_xrealloc(rcv_first, sizeof(int) * (size_t)rcv_cap);
      }
      rcv_first[e] = -1;
    }
    rcv_cv[mi] = rn; rcv_next[mi] = rcv_first[e]; rcv_first[e] = mi;
  }
  rcv_c = c; rcv_nt = nt; rcv_ntc = nt->count; rcv_ver = nt->version; rcv_nscopes = c->nscopes; rcv_gen = comp_scope_index_gen();
}
static int recv_is_cvar(Compiler *c, int recv, const char *cvname) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return 0;
  if (nt_kind(nt, recv) == NK_ClassVariableReadNode) {
    const char *rn = nt_str(nt, recv, "name");
    return rn && sp_streq(rn, cvname);
  }
  if (nt_kind(nt, recv) != NK_CallNode || nt_ref(nt, recv, "arguments") >= 0 ||
      nt_ref(nt, recv, "block") >= 0) return 0;
  const char *mname = nt_str(nt, recv, "name");
  if (!mname) return 0;
  rcv_build(c);
  int e = anh_find(&rcv_names, mname);
  for (int mi = e >= 0 ? rcv_first[e] : -1; mi >= 0; mi = rcv_next[mi])
    if (sp_streq(rcv_cv[mi], cvname)) return 1;
  return 0;
}

static TyKind cvar_hash_variant_from_writes(Compiler *c, const char *cvname, int dflt) {
  const NodeTable *nt = c->nt;
  TyKind kt = TY_UNKNOWN, vt = TY_UNKNOWN;
  int saw = 0;
  int cur[5]; idx_store_begin(c, cur);
  for (int w; (w = idx_store_next(c, cur)) >= 0; ) {
    NodeKind wk = nt_kind(nt, w);
    /* `h[k] ||= v` / `h[k] &&= v` / `h[k] op= v` store `v` at `k` too */
    int opw = wk == NK_IndexOrWriteNode || wk == NK_IndexAndWriteNode ||
              wk == NK_IndexOperatorWriteNode;
    if (!opw) {
      if (wk != NK_CallNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || (!sp_streq(wn, "[]=") && !sp_streq(wn, "store"))) continue;
    }
    if (!recv_is_cvar(c, nt_ref(nt, w, "receiver"), cvname)) continue;
    int wan; const int *wav = nt_call_args(nt, w, &wan);
    if (opw ? wan != 1 : wan < 2) continue;
    /* a key or value that can be nil widens to the boxed kind, as a global's */
    { TyKind wkt = infer_type(c, wav[0]);
      if ((ty_is_int_or_float(wkt)) && nullable_int_value(c, wav[0])) wkt = TY_POLY;
      kt = ty_unify(kt, wkt);
      int wv = opw ? nt_ref(nt, w, "value") : wav[1];
      TyKind wvt = infer_type(c, wv);
      if ((ty_is_int_or_float(wvt)) && nullable_int_value(c, wv)) wvt = TY_POLY;
      vt = ty_unify(vt, wvt); }
    saw = 1;
  }
  /* the default is a value the hash answers, as for a global's */
  if (dflt >= 0) { vt = ty_unify(vt, hash_default_value_ty(c, dflt)); saw = 1; }
  /* No resolved index-write: the slot still has to be declarable, so take the
     variant a bare `{}` emits rather than leaving it typeless. */
  if (!saw) return TY_STR_POLY_HASH;
  TyKind want = (kt == TY_SYMBOL) ? TY_SYM_POLY_HASH
              : (kt == TY_UNKNOWN) ? TY_POLY_POLY_HASH : ty_hash_of(kt, vt);
  if (!ty_is_hash(want)) want = (kt == TY_STRING) ? TY_STR_POLY_HASH : TY_POLY_POLY_HASH;
  return want;
}

/* The type an empty-container RHS gives a class variable, or `vt` unchanged. */
static TyKind cvar_empty_container_type(Compiler *c, int vnode, const char *nm, TyKind vt) {
  if (vnode < 0 || !nm) return vt;
  if (!ty_is_hash(vt) && node_is_empty_hash_producer(c, vnode)) {
    if (nt_kind(c->nt, vnode) == NK_LocalVariableReadNode) return TY_POLY_POLY_HASH;
    return cvar_hash_variant_from_writes(c, nm, hash_new_default_arg(c, vnode));
  }
  if (vt == TY_UNKNOWN && nt_kind(c->nt, vnode) == NK_ArrayNode) {
    int en = 0; nt_arr(c->nt, vnode, "elements", &en);
    /* an empty `[]` holds whatever is pushed later, so a poly array (#3263) */
    if (en == 0) return TY_POLY_ARRAY;
  }
  return vt;
}

static int is_cvar_write_kind(NodeKind k) {
  return k == NK_ClassVariableWriteNode || k == NK_ClassVariableOrWriteNode ||
         k == NK_ClassVariableAndWriteNode || k == NK_ClassVariableOperatorWriteNode;
}

/* Registers the cvar a write-like node (`=`, `||=`, `&&=`, `op=`) stores into
   and unifies the stored type into its slot. An op-write stores the RHS type
   unless the slot holds an object (the operator method's return) or an array
   the operator combines with its own kind. */
static int cvar_note_write(Compiler *c, int cid, int id, int nil_only) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  ClassInfo *ci = &c->classes[comp_cvar_owner(c, cid, nm)];
  /* (an op-write or and-write reads the variable first: it declares
     nothing, and with no other write it raises NameError as a read does) */
  NodeKind wk = nt_kind(nt, id);
  if ((wk == NK_ClassVariableOperatorWriteNode || wk == NK_ClassVariableAndWriteNode) &&
      comp_cvar_index(ci, nm) < 0) return 0;
  int old_n = ci->ncvars;
  int idx = comp_cvar_intern(ci, nm);
  int changed = ci->ncvars != old_n;
  int vnode = nt_ref(nt, id, "value");
  TyKind cur = ci->cvar_types[idx];
  if (nil_only && cur != TY_BOOL && cur != TY_SYMBOL) return changed;
  TyKind vt;
  if (nt_kind(nt, id) == NK_ClassVariableOperatorWriteNode) {
    vt = infer_type(c, vnode);
    const char *op = nt_str(nt, id, "binary_operator");
    if (ty_is_object(cur)) {
      int mi = op ? call_target(c, id, ty_object_class(cur), op, 0, NULL) : -1;
      vt = (mi >= 0 && c->scopes[mi].ret != TY_UNKNOWN) ? c->scopes[mi].ret : cur;
    }
    else if ((ty_is_array(cur) || cur == TY_POLY_ARRAY) && op &&
               ((sp_streq(op, "*") && vt == TY_INT) ||
                ((sp_streq(op, "|") || sp_streq(op, "&") || sp_streq(op, "-") ||
                  sp_streq(op, "+")) && vt == cur)))
      vt = cur;
    else if (cur == TY_INT && vt == TY_INT)
      vt = infer_op_assign_type(c, cur, id);   /* (`@@x **= e` may be boxed) */
    if (vt == TY_NIL || vt == TY_UNKNOWN) return changed;
  }
  else {
    vt = cvar_empty_container_type(c, vnode, nm, infer_type(c, vnode));
    { TyKind hv = fallback_hash_variant(c, vnode, NK_ClassVariableReadNode, nm, &changed);
      if (ty_is_hash(hv)) vt = hv; }
    if (vt == TY_NIL) vt = nil_write_type(cur);
    if (vt == TY_NIL) return changed;
  }
  TyKind merged = keep_general_array(cur, vt) ? cur : ty_unify(cur, vt);
  if (merged != cur) { cvar_set_type(ci, idx, merged); changed = 1; }
  return changed;
}

/* Register each class variable (@@x) in its owning class and infer its type
   from the write sites' RHS. The late nil_only re-run widens only Bool and
   Symbol slots, which have no nil representation. */
int infer_cvar_types(Compiler *c, int nil_only) {
  const NodeTable *nt = c->nt;
  int has_w = comp_kind_first(c, NK_ClassVariableWriteNode) >= 0 ||
              comp_kind_first(c, NK_ClassVariableOrWriteNode) >= 0 ||
              comp_kind_first(c, NK_ClassVariableAndWriteNode) >= 0 ||
              comp_kind_first(c, NK_ClassVariableOperatorWriteNode) >= 0;
  int has_t = comp_kind_first(c, NK_ClassVariableTargetNode) >= 0;
  int cvset_first = an_calls_named_first(c, "class_variable_set");
  if (!has_w && !has_t && cvset_first < 0) { c->cvar_set_unplaced = 0; return 0; }
  int changed = 0;
  /* Pass 1: class body-level writes (comp_scope_of returns scope 0, class_id=-1,
     so walk each class's def_node body), registered on the class they are
     looked up from (holder_cvar_class_in_body): the body's own, except in
     the anonymous class header a builder's block is rewritten to, whose
     variables are the enclosing class's. */
  if (has_w || has_t)
  for (int ci = 0; ci < c->nclasses; ci++) {
    int body = nt_ref(nt, c->classes[ci].def_node, "body");
    int n = 0;
    const int *stmts = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int k = 0; k < n; k++) {
      int s = stmts[k];
      const char *sty = nt_type(nt, s);
      NodeKind sk = nt_kind(nt, s);
      if (!sty || store_unchanged(c, s)) continue;
      if (is_cvar_write_kind(nt_kind(nt, s))) {
        int wc = holder_cvar_class_in_body(c, s);
        if (wc >= 0 && cvar_note_write(c, wc, s, nil_only)) changed = 1;
      }
      else if (sk == NK_MultiWriteNode) {
        int mln = 0;
        const int *mlefts = nt_arr(nt, s, "lefts", &mln);
        int mval = nt_ref(nt, s, "value");
        int men = 0;
        const int *mels = masgn_tuple_rhs(nt, mval) ? nt_arr(nt, mval, "elements", &men) : NULL;
        for (int mi = 0; mi < mln; mi++) {
          NodeKind mlk = nt_kind(nt, mlefts[mi]);
          if (mlk != NK_ClassVariableTargetNode) continue;
          const char *cnm = nt_str(nt, mlefts[mi], "name");
          int mc = cnm ? holder_cvar_class_in_body(c, mlefts[mi]) : -1;
          if (mc < 0) continue;
          ClassInfo *mcl = &c->classes[comp_cvar_owner(c, mc, cnm)];
          int midx = comp_cvar_intern(mcl, cnm);
          if (nil_only && mcl->cvar_types[midx] != TY_BOOL &&
              mcl->cvar_types[midx] != TY_SYMBOL) continue;
          TyKind mvt2 = (mels && mi < men) ? infer_type(c, mels[mi]) : TY_UNKNOWN;
          if (mvt2 == TY_NIL || mvt2 == TY_UNKNOWN) continue;
          TyKind mmerged = ty_unify(mcl->cvar_types[midx], mvt2);
          if (mmerged != mcl->cvar_types[midx]) { cvar_set_type(mcl, midx, mmerged); changed = 1; }
        }
      }
    }
  }
  /* Pass 2: method-level writes (comp_scope_of has class_id set), and
     body-level writes in a REOPENED class/module body: those sit in scope 0
     like top-level code, but the scope pass recorded the enclosing body's
     class in node_cbody, and the cvar is that class's (not Toplevel's). */
  if (has_w) {
    static const NodeKind cwk[4] = {
      NK_ClassVariableWriteNode, NK_ClassVariableOrWriteNode,
      NK_ClassVariableAndWriteNode, NK_ClassVariableOperatorWriteNode
    };
    for (int ki = 0; ki < 4; ki++) {
      NT_FOREACH_KIND(nt, cwk[ki], id) {
        if (store_unchanged(c, id)) continue;
        int wcid = holder_cvar_class_in_body(c, id);
        if (wcid < 0) continue;
        if (cvar_note_write(c, wcid, id, nil_only)) changed = 1;
      }
    }
  }
  /* A multiple-assignment target (`@@a, *@@r = ...`), in a method or a class
     body and on either side of a splat, declares its cvar too; the elements'
     types reach the slot through infer_write_types. */
  NT_FOREACH_KIND(nt, NK_ClassVariableTargetNode, id) {
    int cc = holder_cvar_class_in_body(c, id);
    const char *nm = nt_str(nt, id, "name");
    if (cc < 0 || !nm) continue;
    ClassInfo *tcl = &c->classes[comp_cvar_owner(c, cc, nm)];
    int old_n = tcl->ncvars;
    comp_cvar_intern(tcl, nm);
    if (tcl->ncvars != old_n) changed = 1;
  }
  /* Pass 2b: every class-body-level write -- one nested in begin/rescue or
     an if (Pass 1 sees only a body's direct statements), and one in a
     reopening of the class rather than the body that defined it. */
  if (has_w)
  for (int id = 0; id < nt->count; id++) {
    if (!is_cvar_write_kind(nt_kind(nt, id)) || store_unchanged(c, id)) continue;
    Scope *s = comp_scope_of(c, id);
    if (s->class_id >= 0 || holder_cbody(c, id) < 0) continue;
    int bcid = holder_cvar_class(c, id, holder_cbody(c, id));
    if (bcid >= 0 && cvar_note_write(c, bcid, id, nil_only)) changed = 1;
  }
  /* Pass 2.5: `Klass.class_variable_set(:@@name, v)` with a literal name
     DECLARES the cvar when the class has no such write -- CRuby creates it on
     the fly, and the codegen store needs a registered global to hit (#2719).
     One with another receiver or a name not written out may declare any
     variable (Compiler.cvar_set_unplaced), asked again each round, since a
     desugar may give a bare one its class's constant in a later round. One
     whose literal name is no class variable's raises and declares nothing. */
  c->cvar_set_unplaced = 0;
  for (int id = cvset_first; id >= 0; id = an_calls_named_next(id)) {
    const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    if (!is_cvar_set_name(nm)) continue;
    int recv = nt_ref(nt, id, "receiver");
    int cci = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? const_node_class_index(c, recv) : -1;
    int an; const int *av = nt_call_args(nt, id, &an);
    NodeKind ak = an == 2 && av ? nt_kind(nt, av[0]) : NK_NilNode;
    const char *cvn = (ak == NK_SymbolNode) ? nt_str(nt, av[0], "value")
                    : (ak == NK_StringNode) ? nt_str(nt, av[0], "content") : NULL;
    /* a name written out that is no class variable name raises when the
       call runs (cvar_name_ok): it declares nothing */
    if (cvn && !cvar_name_ok(cvn)) continue;
    if (cci < 0 || !cvn) {
      c->cvar_set_unplaced = 1;
      continue;
    }
    if (store_unchanged(c, id)) continue;
    ClassInfo *scl = &c->classes[comp_cvar_owner(c, cci, cvn)];
    int idx = comp_cvar_intern(scl, cvn);
    if (nil_only && scl->cvar_types[idx] != TY_BOOL &&
        scl->cvar_types[idx] != TY_SYMBOL) continue;
    TyKind vt = infer_type(c, av[1]);
    if (vt == TY_NIL || vt == TY_UNKNOWN) continue;
    TyKind merged = ty_unify(scl->cvar_types[idx], vt);
    if (merged != scl->cvar_types[idx]) { cvar_set_type(scl, idx, merged); changed = 1; }
  }
  /* Pass 3: top-level writes (class_id == -1 in scope 0, and not inside any
     class body), and those of a builder's block at the top level, whose
     cref is main's -- use Toplevel pseudo-class. */
  if (has_w)
  for (int id = 0; id < nt->count; id++) {
    if (!is_cvar_write_kind(nt_kind(nt, id)) || store_unchanged(c, id)) continue;
    if (!nt_str(nt, id, "name")) continue;
    int k = holder_cvar_class(c, id, holder_cbody(c, id));
    if (k >= 0 && k != c->toplevel_class) continue;
    int tl_idx = comp_toplevel_class_make(c);
    if (cvar_note_write(c, tl_idx, id, nil_only)) changed = 1;
  }
  /* Pass 4: a subclass can have interned a name before its superclass
     declared it, when a write in the subclass was reached first (the passes
     above go by kind of write, not by inheritance). That entry goes, with its
     type: the next round registers the same writes at the owner, through
     cvar_note_write's own merge, so the owner's type does not depend on which
     write came first. The other entries keep their order. */
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    for (int j = 0; j < cl->ncvars; ) {
      if (comp_cvar_owner(c, ci, cl->cvars[j]) == ci) { j++; continue; }
      free(cl->cvars[j]);
      memmove(&cl->cvars[j], &cl->cvars[j + 1], sizeof(char *) * (size_t)(cl->ncvars - j - 1));
      memmove((TyKind *)&cl->cvar_types[j], &cl->cvar_types[j + 1], sizeof(TyKind) * (size_t)(cl->ncvars - j - 1));
      cl->ncvars--;
      comp_table_gen++;
      comp_touch_class(cl->idx);
      changed = 1;
    }
  }
  return changed;
}

/* `@iv = cond ? nil : <int>` (a literal-nil ternary arm) pins the ivar as a
   nullable int -- its nil beside the value in an sp_oint slot, the same
   representation a direct `@iv = nil` / `@iv = <int>` pair already yields
   (a bare `@iv = nil` is skipped below, leaving the int writes) -- rather than
   widening to poly. Scoped to the ivar write so the nullable value never
   escapes as a bare ternary expression, where a non-ivar consumer would not be
   nil-aware. Returns TY_INT for that shape, else TY_UNKNOWN. */
static TyKind ivar_nullable_int_ternary(Compiler *c, int vnode) {
  int tn, en;
  if (!comp_ternary_arms(c->nt, vnode, &tn, &en)) return TY_UNKNOWN;
  int t_nil = nt_kind(c->nt, tn) == NK_NilNode;
  int e_nil = nt_kind(c->nt, en) == NK_NilNode;
  if (t_nil == e_nil) return TY_UNKNOWN;  /* exactly one arm a literal nil */
  return infer_type(c, t_nil ? en : tn) == TY_INT ? TY_INT : TY_UNKNOWN;
}

/* The ivars written nil somewhere, as (class, name) pairs. infer_ivar_types
   boxes them after its write sweep, not at the nil write: the re-narrow loop
   re-clears a poly ivar before every sweep, and a nil write met ahead of the
   typed write (`@v = nil` in initialize) would see the cleared slot and box
   nothing, settling the ivar back on the bare type. */
typedef struct { int n, cap; int *cls; const char **nm; } NilWrites;

/* Can an instance of class k take an ivar `instance_variable_set` on a
   boxed receiver names: a class or a Struct (its ivars follow its
   members), not a module, a Data class (frozen: the write raises), a
   native class, a singleton, or the Toplevel pseudo-class. */
int poly_ivar_set_class(Compiler *c, int k) {
  ClassInfo *pk = &c->classes[k];
  if (pk->is_data || pk->is_native_class || pk->is_singleton_of) return 0;
  if (!pk->name || pk->idx == c->toplevel_class || comp_class_is_module(c, pk)) return 0;
  /* a reopened builtin's instances are the runtime's own structs, which
     have no room for the program's ivars */
  if (is_builtin_reopen(pk->name)) return 0;
  return 1;
}
/* The user classes a boxed receiver of instance_variable_set can be an
   instance of, when the analysis can bound them: marked in `set`, answering
   1, or 0 when some value it can take is beyond what this follows (a
   parameter, an ivar, a call's answer, an Array the program hands on). A
   builtin value (a literal, `Object.new`) adds no class. Only the classes
   marked can receive the ivar, so only they lay its slot out; for an
   unbounded receiver every class that can take it does. */
/* poly_ivar_set_reaches' facts (c->pivs): its answers per call (found
   through a node-indexed slot), kept until the tree or the class table
   grows, and the name indexes its walk
   reads, rebuilt when the tree changes. The walk asked each question by
   scanning every node of a kind (every call with a block for a block
   parameter, every Symbol and String for a method's name, every write at
   block depth for a local), once per boxed receiver it traced. Each index
   lists, by name, in node order, the nodes of one question:
   PX_BLOCK_PARAM a literal block's required parameter (aux: the call it
   is the block of), PX_SYMBOL a Symbol or String literal by its text,
   PX_BLOCK_WRITE a local write inside a block, PX_SUPER a `super` by its
   method's name, PX_GVAR a global's read, write (`=`, `||=`, `&&=`, an
   operator write) or multiple-assignment target by the global's resolved
   name, PX_CVAR a class variable's by its name (pivs_var_elems). A node is
   in one list at most, once, so one `next` serves. */
enum { PX_BLOCK_PARAM, PX_SYMBOL, PX_BLOCK_WRITE, PX_SUPER, PX_GVAR, PX_CVAR, PX_N };
typedef struct PivsFacts {
  struct PivsMemo { int ok; char *set; int *cls, ncls; int *hash, nhash, typed, sweep, builtin; unsigned drops;
           int *key_node, *key_kind, nkey, ckey;
           int walked, has_class; char *cvals; } *memo;
  int *memo_at;             /* per node: its call's memo entry + 1, or 0 */
                           /* three slots: classes, Hash origins, callables */
  struct { int call; uint64_t done[4]; unsigned char state[8]; } *seen;
  int nmemo, cmemo, memo_n, memo_count, memo_cap;
  unsigned memo_ver, memo_rb;  /* memo_rb: the rebound marks' version (ie_rebound_marks) */
  size_t *dirty_slots;
  int ndirty_slots, cdirty_slots;
  int query, sweep, active;  /* active: the memo entry the query fills, -1 for none */
  int hash_mode;            /* the query's: 0 classes, 1 Hash origins, 2 callables */
  int init_args;            /* the query follows an initialize parameter through the arguments
                               of the `K.new` calls that reach it (presence and Hash origin queries) */
  int init_walk;            /* a Hash origins query is inside such a walk (pivs_unfollowed) */
  struct { int owner; const char *name; int m; } *shared;  /* pivs_call_set's ivar receivers */
  int nshared, cshared;
  int *init_done_q, ninit_done;   /* per scope: the query that walked it through a bare super, */
  const char **init_done_pn;      /* and the parameter (pivs_param) */
  int stores_settled, stores_held, stores_widened;
  int arr_stores_widened;   /* (pivs_box_store_widened) Array parameters a boxed element write widened */
  int arr_stores_held;      /* (pivs_hold_box_store) such a write was held back */
  const NodeTable *ix_nt;
  unsigned ix_ver;
  int ix_count;
  NtStamp ix_stamp, rv_stamp;   /* (pivs_ix_ready) */
  ANameHash names[PX_N];
  int *first[PX_N], *last[PX_N], cap[PX_N];
  int *next, *aux;
  /* the calls whose receiver reads a local (pivs_read_root), chained in
     node order from a bucket of the local's name and the receiver's scope
     (entry e: rv_call[e], then rv_next[e]; a chain keeps its collisions),
     and the names of the locals a call's argument reads (pivs_local) */
  int *rv_head, rv_nb, *rv_call, *rv_next;
  ANameHash handed;
} PivsFacts;
static void pivs_ix_clear(PivsFacts *f) {
  for (int q = 0; q < PX_N; q++) {
    anh_free(&f->names[q]); memset(&f->names[q], 0, sizeof f->names[q]);
    free(f->first[q]); free(f->last[q]);
    f->first[q] = f->last[q] = NULL; f->cap[q] = 0;
  }
  free(f->next); free(f->aux);
  f->next = f->aux = NULL;
}
static void pivs_rv_clear(PivsFacts *f) {
  free(f->rv_head); free(f->rv_call); free(f->rv_next);
  f->rv_head = f->rv_call = f->rv_next = NULL; f->rv_nb = 0;
  anh_free(&f->handed); memset(&f->handed, 0, sizeof f->handed);
}
void pivs_facts_free(Compiler *c) {
  PivsFacts *f = c->pivs;
  if (!f) return;
  for (int i = 0; i < f->nmemo; i++) {
    free(f->memo[i].set); free(f->memo[i].cls); free(f->memo[i].hash); free(f->memo[i].cvals);
    free(f->memo[i].key_node); free(f->memo[i].key_kind);
  }
  free(f->memo); free(f->memo_at); free(f->seen); free(f->shared); free(f->dirty_slots);
  free(f->init_done_q); free(f->init_done_pn);
  pivs_ix_clear(f);
  pivs_rv_clear(f);
  free(f);
  c->pivs = NULL;
}
static PivsFacts *pivs_facts(Compiler *c) {
  if (!c->pivs) {
    c->pivs = sp_xcalloc(1, sizeof *c->pivs);
    c->pivs->memo_n = c->pivs->memo_count = c->pivs->ix_count = -1;
    c->pivs->active = -1;
  }
  return c->pivs;
}
static void pivs_ix_add(PivsFacts *f, int q, const char *nm, int node, int aux) {
  /* a node is listed once, with the first call that lists it: one block
     can be several calls' (a computed `send`'s arms share the send's), and
     the scan met the first of them in node order */
  if (!nm || f->next[node] != -2) return;
  int k = anh_find(&f->names[q], nm);
  if (k < 0) {
    anh_add(&f->names[q], nm); k = f->names[q].n - 1;
    if (k >= f->cap[q]) {
      f->cap[q] = f->cap[q] ? f->cap[q] * 2 : 64;
      f->first[q] = sp_xrealloc(f->first[q], sizeof(int) * (size_t)f->cap[q]);
      f->last[q] = sp_xrealloc(f->last[q], sizeof(int) * (size_t)f->cap[q]);
    }
    f->first[q][k] = -1;
  }
  f->next[node] = -1; f->aux[node] = aux;
  if (f->first[q][k] < 0) f->first[q][k] = node;
  else f->next[f->last[q][k]] = node;
  f->last[q][k] = node;
}
/* the methods answering their receiver (pivs_read_root) */
static const char *const PIVS_SELF[] = { "each", "each_with_index", "reverse_each", "tap", "itself", "freeze",
                                         "sort!", "sort_by!", "shuffle!", "reverse!", "rotate!", NULL };
/* The local `n` reads: the name of the local read it is, or of the one a
   chain of the methods answering their receiver ends on (`xs.each { }`,
   `xs.tap { }`); NULL for none. */
static const char *pivs_read_root(const NodeTable *nt, int n) {
  for (int d = 0; n >= 0 && d < 16; d++) {
    if (nt_kind(nt, n) == NK_LocalVariableReadNode) return nt_str(nt, n, "name");
    if (nt_kind(nt, n) != NK_CallNode) return NULL;
    const char *un = nt_str(nt, n, "name");
    int self = 0;
    for (int i = 0; PIVS_SELF[i] && un && !self; i++) self = sp_streq(un, PIVS_SELF[i]);
    if (!self) return NULL;
    n = nt_ref(nt, n, "receiver");
  }
  return NULL;
}
/* Does `n` read local `vn` (pivs_read_root)? */
static int pivs_is_read_of(const NodeTable *nt, int n, const char *vn) {
  const char *r = pivs_read_root(nt, n);
  return r && sp_streq(r, vn);
}
/* Does pivs_rv_build read a call of this name differently from another
   name: a receiver chain's link (pivs_read_root), a printer, or an iterator
   moved onto its copy (pivs_enum_iter)? */
static int pivs_rv_reads_name(const char *name) {
  for (int i = 0; PIVS_SELF[i]; i++) if (sp_streq(name, PIVS_SELF[i])) return 1;
  return is_print_display_name(name) ||
         strncmp(name, "__enum_", 7) == 0;
}
static void pivs_rv_build(Compiler *c, PivsFacts *f);
/* The facts' indexes, built for the tree as it is now */
static PivsFacts *pivs_ix_ready(Compiler *c) {
  const NodeTable *nt = c->nt;
  PivsFacts *f = pivs_facts(c);
  if (c->an.pivs_hold && c->an.pivs_hold_ready && f->ix_nt == nt && f->ix_count >= 0) return f;
  /* A local variable read appended or a call renamed since is none of the
     lists' nodes, and a list's node is below the count it was built at; the
     call indexes read the calls' names, so a rename rebuilds them alone. */
  if (f->ix_nt == nt && f->ix_ver != nt->version && f->ix_count >= 0 && nt_stamp_holds(nt, f->ix_stamp, 1)) {
    if (!nt_stamp_holds(nt, f->rv_stamp, 0)) {
      /* a call renamed between two names the build reads alike, as a
         re-entry swaps `[]` for `new` and back, leaves the indexes as built */
      if (!nt_renames_spare(nt, f->rv_stamp, pivs_rv_reads_name)) {
        pivs_rv_clear(f);
        pivs_rv_build(c, f);
      }
      f->rv_stamp = nt_stamp(nt);
    }
    f->ix_ver = nt->version; f->ix_count = nt->count; f->ix_stamp = nt_stamp(nt);
  }
  if (f->ix_nt != nt || f->ix_ver != nt->version || f->ix_count != nt->count) {
    pivs_ix_clear(f);
    pivs_rv_clear(f);
    f->ix_nt = nt; f->ix_ver = nt->version; f->ix_count = nt->count;
    f->ix_stamp = f->rv_stamp = nt_stamp(nt);
    f->next = sp_xmalloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
    f->aux = sp_xmalloc(sizeof(int) * (size_t)(nt->count > 0 ? nt->count : 1));
    for (int n = 0; n < nt->count; n++) f->next[n] = -2;   /* not listed */
    for (int n = 0; n < nt->count; n++) {
      switch (nt_kind(nt, n)) {
        case NK_CallNode: {
          int b = nt_ref(nt, n, "block");
          int bp = b >= 0 && nt_kind(nt, b) == NK_BlockNode ? nt_ref(nt, b, "parameters") : -1;
          int pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
          int rn = 0; const int *rq = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
          for (int i = 0; i < rn; i++)
            if (nt_kind(nt, rq[i]) == NK_RequiredParameterNode)
              pivs_ix_add(f, PX_BLOCK_PARAM, nt_str(nt, rq[i], "name"), rq[i], n);
          break;
        }
        case NK_SymbolNode: pivs_ix_add(f, PX_SYMBOL, nt_str(nt, n, "value"), n, -1); break;
        case NK_StringNode: pivs_ix_add(f, PX_SYMBOL, nt_str(nt, n, "content"), n, -1); break;
        case NK_LocalVariableWriteNode: case NK_LocalVariableTargetNode: case NK_LocalVariableOrWriteNode:
        case NK_LocalVariableAndWriteNode: case NK_LocalVariableOperatorWriteNode:
          if (nt_int(nt, n, "depth", 0) > 0) pivs_ix_add(f, PX_BLOCK_WRITE, nt_str(nt, n, "name"), n, -1);
          break;
        case NK_SuperNode: case NK_ForwardingSuperNode: {
          Scope *us = comp_scope_of(c, n);
          if (us) pivs_ix_add(f, PX_SUPER, us->name, n, -1);
          break;
        }
        case NK_GlobalVariableReadNode: case NK_GlobalVariableWriteNode: case NK_GlobalVariableOperatorWriteNode:
        case NK_GlobalVariableOrWriteNode: case NK_GlobalVariableAndWriteNode: case NK_GlobalVariableTargetNode: {
          const char *gn = nt_str(nt, n, "name");
          if (gn && gn[0] == '$') pivs_ix_add(f, PX_GVAR, comp_resolve_gvar(c, gn + 1), n, -1);
          break;
        }
        case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode: case NK_ClassVariableOperatorWriteNode:
        case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode: case NK_ClassVariableTargetNode:
          pivs_ix_add(f, PX_CVAR, nt_str(nt, n, "name"), n, -1);
          break;
        default: break;
      }
    }
    pivs_rv_build(c, f);
  }
  if (c->an.pivs_hold) c->an.pivs_hold_ready = 1;
  return f;
}
/* The first node of list q named nm (then f->next), in node order */
static int pivs_ix_first(Compiler *c, int q, const char *nm) {
  PivsFacts *f = pivs_ix_ready(c);
  int k = nm ? anh_find(&f->names[q], nm) : -1;
  return k >= 0 ? f->first[q][k] : -1;
}
static unsigned pivs_rv_bucket(const PivsFacts *f, const char *nm, int si) {
  return (sp_strhash(nm) ^ ((unsigned)si * 2654435761u)) & (unsigned)(f->rv_nb - 1);
}
/* The first entry of the chain holding the calls whose receiver reads a
   local named nm in scope si (then f->rv_next; the call is f->rv_call[e]) */
static int pivs_rv_first(Compiler *c, int si, const char *nm) {
  PivsFacts *f = pivs_ix_ready(c);
  return f->rv_nb ? f->rv_head[pivs_rv_bucket(f, nm, si)] : -1;
}
static int pivs_value(Compiler *c, int v, char *set, int depth);
static int pivs_elems(Compiler *c, int arr, char *set, int depth);
/* The value the query walks may be a builtin value (nil, a literal, a
   builtin's instance), which no class in the set stands for: noted in the
   query's memo entry (poly_recv_builtin). */
static void pivs_note_builtin(Compiler *c) {
  if (c->pivs->active >= 0) c->pivs->memo[c->pivs->active].builtin = 1;
}
/* A literal origin into the query's list, once: not by the node's visit
   state, which the initialize walk keeps apart, so a literal reached both
   ways took two of the 64 slots and could crowd out one reached later. */
static int pivs_keep_literal(Compiler *c, int v) {
  int m = c->pivs->active, n = c->pivs->memo[m].nhash;
  for (int i = 0; i < n; i++) if (c->pivs->memo[m].hash[i] == v) return 1;
  if (n == 64) return 0;
  c->pivs->memo[m].hash[n] = v; c->pivs->memo[m].nhash++;
  return 1;
}
/* A local key's type an answer read (pivs_value's `[]=`): a later sweep
   asks those types again rather than walking again (pivs_keys_hold). */
static void pivs_note_key(Compiler *c, int node, int kind) {
  if (c->pivs->active < 0) return;
  struct PivsMemo *m = &c->pivs->memo[c->pivs->active];
  if (m->nkey == m->ckey) {
    m->ckey = m->ckey ? m->ckey * 2 : 4;
    m->key_node = sp_xrealloc(m->key_node, sizeof(int) * (size_t)m->ckey);
    m->key_kind = sp_xrealloc(m->key_kind, sizeof(int) * (size_t)m->ckey);
  }
  m->key_node[m->nkey] = node; m->key_kind[m->nkey] = kind; m->nkey++;
}
static int pivs_keys_hold(Compiler *c, int mi) {
  struct PivsMemo *m = &c->pivs->memo[mi];
  for (int i = 0; i < m->nkey; i++)
    if ((int)infer_type(c, m->key_node[i]) != m->key_kind[i]) return 0;
  return 1;
}
/* Inside the walk of an initialize parameter, a Hash origins query walks
   on past a branch it cannot follow: the store widens the Hashes found on
   the other branches (infer_hash_aset_call). */
static int pivs_unfollowed(Compiler *c) {
  return c->pivs->hash_mode == 1 && c->pivs->init_walk;
}
/* (class ci's value, -1 for a builtin class's, recorded in the query's
   memo entry with how it was reached, CV_*) */
static int pivs_note_class(Compiler *c, int ci, int how) {
  PivsFacts *f = c->pivs;
  if (f->hash_mode != 0 || f->active < 0) return 0;
  f->memo[f->active].has_class = 1;
  if (ci >= 0) f->memo[f->active].cvals[ci] |= (char)how;
  return 1;
}
/* A constant naming a class or module, or a self that is one, read as a
   value: the class query records it beside its instance set
   (poly_recv_class_values) and walks on, though the instance set's own
   answer stays unbounded for it. Only a name one class of the program
   carries, or a builtin class's, is taken. */
static int pivs_note_class_value(Compiler *c, int v) {
  PivsFacts *f = c->pivs;
  if (f->hash_mode != 0 || f->active < 0) return 0;
  int ci = -1;
  if (nt_kind(c->nt, v) == NK_SelfNode) {
    /* a class body's self, or a constant builder's block's (whose |k| the
       body binds as `k = self`): that class */
    ci = elab_self_value_at(c, v);
    if (ci < 0) return 0;
  }
  else {
    const char *cn = nt_kind(c->nt, v) == NK_ConstantReadNode ? nt_str(c->nt, v, "name") : NULL;
    if (!cn) return 0;
    int nmatch = 0;
    for (int k = 0; k < c->nclasses; k++)
      if (c->classes[k].name && sp_streq(c->classes[k].name, cn)) { ci = k; nmatch++; }
    if (nmatch > 1) return 0;
    if (ci >= 0 && comp_const(c, cn)) return 0;   /* a value constant of the name */
    if (ci < 0 && builtin_class_id(cn) == 0) return 0;
  }
  return pivs_note_class(c, ci, CV_VALUE);
}
/* A class method's self, read as a value: the class, or a subclass the
   method was called on, each recorded beside the instance set as
   pivs_note_class_value records a constant (a module's is left out). */
static int pivs_note_cmethod_self(Compiler *c, Scope *s) {
  PivsFacts *f = c->pivs;
  if (f->hash_mode != 0 || f->active < 0 || s->class_id < 0) return 0;
  if (comp_class_is_module(c, &c->classes[s->class_id]) || is_builtin_reopen(c->classes[s->class_id].name)) return 0;
  f->memo[f->active].has_class = 1;
  for (int k = 0; k < c->nclasses; k++)
    if (k == s->class_id || is_descendant(c, k, s->class_id)) f->memo[f->active].cvals[k] |= CV_VALUE;
  return 1;
}
/* `r.superclass` (call v) read as a value: any ancestor of a program
   class r holds, as a loop that climbs the chain answers in turn. The
   loop's local reads back this call through its own write; that read
   adds nothing the closure does not already hold, so it is not walked
   again. A class whose parent is not the program's leaves a builtin
   class value, which the record holds no class for. */
static int pivs_superclass(Compiler *c, int v, int r, int depth) {
  PivsFacts *f = c->pivs;
  if (f->hash_mode != 0 || f->active < 0) return 0;
  static int open[32];
  static int nopen;
  for (int i = 0; i < nopen; i++)
    if (open[i] == v) return 1;
  if (nopen == 32) return 0;
  size_t n = (size_t)(c->nclasses > 0 ? c->nclasses : 1);
  char *was = sp_xmalloc(n), *scratch = sp_xcalloc(n, 1);
  int m = f->active;
  memcpy(was, f->memo[m].cvals, n);
  memset(f->memo[m].cvals, 0, n);
  open[nopen++] = v;
  int ok = pivs_value(c, r, scratch, depth + 1);
  nopen--;
  /* r held a value of an instance: not a class's superclass */
  for (size_t k = 0; ok && k < n; k++) if (scratch[k]) ok = 0;
  for (int k = 0; ok && k < c->nclasses; k++) {
    if (!f->memo[m].cvals[k]) continue;
    for (int x = c->classes[k].parent; x >= 0; x = c->classes[x].parent) was[x] = 1;
  }
  for (size_t k = 0; k < n; k++) f->memo[m].cvals[k] |= was[k];
  if (ok) f->memo[m].has_class = 1;
  free(was); free(scratch);
  return ok;
}
/* Does local `vn` of scope `si` take only plain writes in its own scope, so
   its writes' values are all it can hold? */
static int pivs_local_writes_ok(Compiler *c, int si, const char *vn) {
  const NodeTable *nt = c->nt;
  int nw = 0;
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (c->nscope[w] != si || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    NodeKind wk = nt_kind(nt, w);
    if (wk != NK_LocalVariableWriteNode && wk != NK_LocalVariableOrWriteNode &&
        wk != NK_LocalVariableAndWriteNode) return 0;
    nw++;
  }
  if (nw == 0) return 0;
  /* a block's write of it sits in the block's scope */
  for (int w = pivs_ix_first(c, PX_BLOCK_WRITE, vn); w >= 0; w = c->pivs->next[w])
    if (nt_int(nt, w, "depth", 0) > 0 && sp_streq(nt_str(nt, w, "name"), vn)) return 0;
  return 1;
}
/* A Hash origins query's walk of each argument of a call it cannot map to
   a parameter: a splat's elements, any other argument's value. */
static void pivs_each_arg(Compiler *c, const int *av, int ac, char *set, int depth) {
  for (int k = 0; k < ac; k++) {
    NodeKind ak = nt_kind(c->nt, av[k]);
    if (ak == NK_SplatNode) pivs_elems(c, nt_ref(c->nt, av[k], "expression"), set, depth + 1);
    else if (ak != NK_BlockArgumentNode) pivs_value(c, av[k], set, depth + 1);
  }
}
/* The value a call's arguments pass under keyword `pn`: its node, -1 when
   the call passes none, -2 when a splat, a `**h`, a `...` or a key that is
   no Symbol leaves the keywords unknown. */
static int pivs_keyword_arg(const NodeTable *nt, const int *av, int ac, const char *pn) {
  int x = -1;
  for (int k = 0; k < ac; k++) {
    NodeKind ak = nt_kind(nt, av[k]);
    if (ak == NK_SplatNode || ak == NK_ForwardingArgumentsNode) return -2;
    if (ak != NK_KeywordHashNode) continue;
    int en = 0;
    const int *ev = nt_arr(nt, av[k], "elements", &en);
    for (int e = 0; e < en; e++) {
      int key = nt_kind(nt, ev[e]) == NK_AssocNode ? nt_ref(nt, ev[e], "key") : -1;
      if (key < 0 || nt_kind(nt, key) != NK_SymbolNode) return -2;
      if (sp_streq(nt_str(nt, key, "value"), pn)) x = nt_ref(nt, ev[e], "value");
    }
  }
  return x;
}
/* A Hash origins query's walk of a call whose keywords are unknown: the
   value of each pair the call writes out. */
static void pivs_each_pair(Compiler *c, const int *av, int ac, char *set, int depth) {
  for (int k = 0; k < ac; k++) {
    if (nt_kind(c->nt, av[k]) != NK_KeywordHashNode) continue;
    int en = 0;
    const int *ev = nt_arr(c->nt, av[k], "elements", &en);
    for (int e = 0; e < en; e++)
      if (nt_kind(c->nt, ev[e]) == NK_AssocNode) pivs_value(c, nt_ref(c->nt, ev[e], "value"), set, depth + 1);
  }
}
/* Is class k the program's reopening of Hash or Array, whose instance
   methods' self a Hash origins query follows to their callers' receivers? */
static int pivs_reopen_self_class(Compiler *c, int k) {
  return k >= 0 && (sp_streq(c->classes[k].name, "Hash") || sp_streq(c->classes[k].name, "Array"));
}
/* Positional parameter `pn` of method scope `s` (a required one or an
   optional one ahead of any rest), rebound nowhere: the argument each call
   of the method's name passes there, or its default. A Symbol of the name
   (send, method, define_method) may reach it some other way, which leaves
   it unbounded. With no parameter name, follow the same calls' receivers
   to bound a root method's boxed self. With `elems`, the elements of the
   arguments (pivs_elems), for a parameter that is no initialize's. */
static int pivs_param(Compiler *c, Scope *s, const char *pn, char *set, int depth, int elems) {
  /* Compiled C dispatch supplies values without a Ruby AST call site. */
  if (c->n_cext_extensions && s->def_node >= 0 && nt_int(c->nt, s->def_node, "cext_stub", 0)) return 0;
  const NodeTable *nt = c->nt;
  const char *mn = s->name;
  if (!mn || s->def_node < 0 || nt_kind(nt, s->def_node) != NK_DefNode) return 0;
  /* a name the runtime or a builtin calls on its own (new's initialize,
     sort's <=>, an operator) has callers this cannot see */
  static const char *const PROTO[] = { "initialize", "initialize_copy", "method_missing", "respond_to_missing?",
                                       "each", "call", "hash", "eql?", "coerce", "inspect", "to_s", "to_str",
                                       "to_a", "to_ary", "to_h", "to_hash", "to_proc", "to_i", "to_int",
                                       "to_f", "to_r", "to_c", "to_sym", "to_regexp", "to_path", "to_io",
                                       "to_json", "succ", "size", "length", "marshal_load", "marshal_dump",
                                       "inherited", "included", "extended", "prepended", "method_added",
                                       "const_missing", "deconstruct", "deconstruct_keys", "===", NULL };
  /* An initialize parameter is bound by the arguments of the `K.new` calls
     whose class resolves to this initialize, in a query that asks for it. */
  int init = pn && c->pivs->init_args && is_initialize_name(mn) && !s->is_cmethod && s->class_id >= 0 &&
             !class_is_exc_subclass(c, s->class_id);
  if (elems && (init || pivs_unfollowed(c))) return 0;
  if (!init) for (int k = 0; PROTO[k]; k++) if (sp_streq(mn, PROTO[k])) return 0;
  if (init && c->pivs->hash_mode == 1 && !c->pivs->init_walk) {
    c->pivs->init_walk = 1;
    int ok = pivs_param(c, s, pn, set, depth, elems);
    c->pivs->init_walk = 0;
    return ok;
  }
  if (!(isalpha((unsigned char)mn[0]) || mn[0] == '_')) return 0;
  for (const char *q = mn; *q; q++)
    if (!(isalnum((unsigned char)*q) || *q == '_' || ((*q == '?' || *q == '!' || (!pn && *q == '=')) && !q[1]))) return 0;
  /* the call sites below omit a `super` from an override of this method
     (for an initialize, an override in a subclass or a module) */
  if (!pivs_unfollowed(c)) for (int u = pivs_ix_first(c, PX_SUPER, mn); u >= 0; u = c->pivs->next[u]) {
    Scope *us = comp_scope_of(c, u);
    if (!us || !us->name || !sp_streq(us->name, mn)) continue;
    if (!init || us->class_id < 0 || comp_class_is_module(c, &c->classes[us->class_id])) return 0;
    for (int x = us == s ? -1 : us->class_id; x >= 0; x = c->classes[x].parent)
      if (x == s->class_id) return 0;
  }
  int i = -1, dflt = -1, kwpos = 0, kw = 0;
  if (pn) {
    int ps = nt_ref(nt, s->def_node, "parameters");
    int rn = 0, on = 0, kn = 0;
    const int *kws = ps >= 0 ? nt_arr(nt, ps, "keywords", &kn) : NULL;
    /* brace-free pairs are the last positional argument of a method
       with no keyword parameter (Hash origins queries) */
    kwpos = c->pivs->hash_mode == 1 && kn == 0 && (ps < 0 || nt_ref(nt, ps, "keyword_rest") < 0);
    const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
    const int *op = ps >= 0 ? nt_arr(nt, ps, "optionals", &on) : NULL;
    for (int k = 0; k < rn && i < 0; k++)
      if (nt_kind(nt, rq[k]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, rq[k], "name"), pn)) i = k;
    for (int k = 0; k < on && i < 0; k++)
      if (sp_streq(nt_str(nt, op[k], "name"), pn)) { i = rn + k; dflt = nt_ref(nt, op[k], "value"); }
    /* a keyword parameter: the value each call passes under its name, or
       its default */
    for (int k = 0; k < kn && i < 0 && !kw; k++) {
      if (!sp_streq(nt_str(nt, kws[k], "name"), pn)) continue;
      kw = 1;
      if (nt_kind(nt, kws[k]) == NK_OptionalKeywordParameterNode) dflt = nt_ref(nt, kws[k], "value");
    }
    if (i < 0 && !kw) return 0;
    /* Optional arguments precede the post-required arguments only when supplied. */
    int posts = 0;
    if (ps >= 0) nt_arr(nt, ps, "posts", &posts);
    if (!kw && i >= rn && posts > 0) return 0;
    int si = (int)(s - c->scopes);
    for (int w = comp_lvw_first_sc(c, si, pn); w >= 0; w = comp_lvw_next_sc(c, w))
      if (c->nscope[w] == si && sp_streq(nt_str(nt, w, "name"), pn)) return 0;
  }
  /* A Hash origins query also takes what a `super` in the initialize of a
     subclass or a module passes at the position, or for a bare `super` what
     that initialize's own parameter there takes. */
  if (init && pn && pivs_unfollowed(c)) {
    static const Scope *open[32];
    static int nopen;
    PivsFacts *f = c->pivs;
    if (f->ninit_done < c->nscopes) {
      f->init_done_q = sp_xrealloc(f->init_done_q,
                                   sizeof *f->init_done_q * (size_t)c->nscopes);
      f->init_done_pn = sp_xrealloc(f->init_done_pn,
                                    sizeof *f->init_done_pn * (size_t)c->nscopes);
      for (int k = f->ninit_done; k < c->nscopes; k++) f->init_done_q[k] = -1;
      f->ninit_done = c->nscopes;
    }
    int skip = nopen == 32;
    for (int k = 0; k < nopen && !skip; k++) skip = open[k] == s;
    if (skip) return 1;
    open[nopen++] = s;
    for (int u = pivs_ix_first(c, PX_SUPER, mn); u >= 0; u = c->pivs->next[u]) {
      Scope *us = comp_scope_of(c, u);
      if (!us || !us->name || !sp_streq(us->name, mn) || us->class_id < 0 || us->def_node == s->def_node) continue;
      if (!comp_class_is_module(c, &c->classes[us->class_id]) && !is_descendant(c, us->class_id, s->class_id) &&
          !cplan_caller_includes_module(c, us->class_id, s->class_id)) continue;
      if (nt_kind(nt, u) == NK_SuperNode) {
        int a = nt_ref(nt, u, "arguments"), ac = 0;
        const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
        if (kw) {
          int x = pivs_keyword_arg(nt, av, ac, pn);
          if (x == -2) pivs_each_pair(c, av, ac, set, depth);
          else if (x >= 0 || dflt >= 0) {
            int v = x >= 0 ? x : dflt;
            if (elems) pivs_elems(c, v, set, depth + 1); else pivs_value(c, v, set, depth + 1);
          }
          continue;
        }
        int splat = 0;
        for (int k = 0; k < ac && k <= i; k++) splat |= nt_kind(nt, av[k]) == NK_SplatNode;
        if (splat) pivs_each_arg(c, av, ac, set, depth);
        else if (i < ac || dflt >= 0) pivs_value(c, i < ac ? av[i] : dflt, set, depth + 1);
        continue;
      }
      int ps = nt_ref(nt, us->def_node, "parameters"), rn = 0, on = 0, kn = 0;
      const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
      const int *op = ps >= 0 ? nt_arr(nt, ps, "optionals", &on) : NULL;
      const int *kws = ps >= 0 ? nt_arr(nt, ps, "keywords", &kn) : NULL;
      int at = -1;
      /* (a bare `super` passes a keyword on under the keyword's own name) */
      if (kw) { for (int k = 0; k < kn && at < 0; k++) if (sp_streq(nt_str(nt, kws[k], "name"), pn)) at = kws[k]; }
      else at = i < rn ? rq[i] : i - rn < on ? op[i - rn] : -1;
      const char *an = at >= 0 ? nt_str(nt, at, "name") : NULL;
      /* (a bare `super` that leaves the keyword out passes the parent its default) */
      if (kw && at < 0) {
        if (dflt >= 0) { if (elems) pivs_elems(c, dflt, set, depth + 1); else pivs_value(c, dflt, set, depth + 1); }
        continue;
      }
      /* (each initialize once per query: modules passing on to each other) */
      int ui = (int)(us - c->scopes);
      if (!an || (f->init_done_q[ui] == f->query && f->init_done_pn[ui] == an)) continue;
      pivs_param(c, us, an, set, depth + 1, 0);
      f->init_done_q[ui] = f->query; f->init_done_pn[ui] = an;
    }
    nopen--;
  }
  if (!pivs_unfollowed(c)) for (int y = pivs_ix_first(c, PX_SYMBOL, mn); y >= 0; y = c->pivs->next[y])
    if (sp_streq(nt_str(nt, y, nt_kind(nt, y) == NK_SymbolNode ? "value" : "content"), mn)) return 0;
  /* ... nor can a `new` be reached by its name */
  if (init && !pivs_unfollowed(c)) for (int y = pivs_ix_first(c, PX_SYMBOL, "new"); y >= 0; y = c->pivs->next[y])
    if (sp_streq(nt_str(nt, y, nt_kind(nt, y) == NK_SymbolNode ? "value" : "content"), "new")) return 0;
  int ncalls = 0;
  for (int u = an_calls_named_first(c, init ? "new" : mn); u >= 0; u = an_calls_named_next(u)) {
    if (nt_kind(nt, u) != NK_CallNode || !sp_streq(nt_str(nt, u, "name"), init ? "new" : mn)) continue;
    int loose = 0;
    if (init) {
      /* the class a constant receiver names: a call of another class's
         initialize is none of ours; a receiver that is no constant (a
         variable, an implicit self) or a `new` of the program's own cannot
         be followed, and a Hash origins query takes its arguments */
      int r = nt_ref(nt, u, "receiver"), rc = -1;
      if (r >= 0 && (nt_is_const_ref_kind(nt_kind(nt, r)))) {
        const char *rn = nt_str(nt, r, "name");
        rc = rn ? const_node_class_index(c, r) : -1;
        if (rc < 0 && rn && is_builtin_class_name(rn)) continue;
      }
      if (rc < 0 || cplan_user_new(c, u, rc) >= 0) {
        if (!pivs_unfollowed(c)) return 0;
        loose = 1;
      }
      else {
        /* (a Hash origins query takes a class's copy of a module's initialize) */
        int t = cplan_hook_target(c, u, rc, "initialize", NULL);
        if (t != (int)(s - c->scopes) && !(pivs_unfollowed(c) && t >= 0 && c->scopes[t].def_node == s->def_node)) continue;
      }
    }
    if (!pn) {
      int r = nt_ref(nt, u, "receiver");
      Scope *us = comp_scope_of(c, u);
      /* (a reopened dup's `super` is this builtin call on its own self, not a caller: followed, the cycle left the self unbounded) */
      if (cplan_builtin_call(c, u)) continue;
      /* (a receiverless call in another instance method of the same
         reopened Hash or Array has that method's self, its callers'
         receivers; in the method itself, the same self) */
      if (r < 0 && us && us->class_id >= 0 && us->class_id == s->class_id && !us->is_cmethod &&
          c->pivs->hash_mode == 1 && pivs_reopen_self_class(c, s->class_id)) {
        if (us == s || !us->reachable) continue;
        if (depth > 8) return 0;
        if (!pivs_param(c, us, NULL, set, depth + 1, 0)) return 0;
        continue;
      }
      /* (a receiverless call in a reopened Array is never a Hash's, nor the other way; in a block instance_exec may rebind it) */
      if (r < 0 && us && !us->is_cmethod && !node_inside_block(c, u) && pivs_reopen_self_class(c, us->class_id) &&
          pivs_reopen_self_class(c, s->class_id) && us->class_id != s->class_id) continue;
      if (r < 0 && us && us->class_id >= 0) return 0;
      if ((nt_is_const_ref_kind(nt_kind(nt, r))) &&
          const_node_class_index(c, r) >= 0) continue;
      if (!pivs_value(c, r, set, depth + 1)) return 0;
      continue;
    }
    int a = nt_ref(nt, u, "arguments"), ac = 0;
    const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
    if (kw) {
      int x = pivs_keyword_arg(nt, av, ac, pn);
      if (x == -2) {
        if (!pivs_unfollowed(c)) return 0;
        pivs_each_pair(c, av, ac, set, depth);
        continue;
      }
      if (x < 0 && loose) {
        pivs_each_arg(c, av, ac, set, depth);
        ncalls++;
        continue;
      }
      if (x < 0) x = dflt;
      if (x < 0) continue;   /* a missing keyword: ArgumentError, no value */
      if (!(elems ? pivs_elems(c, x, set, depth + 1) : pivs_value(c, x, set, depth + 1))) return 0;
      ncalls++;
      continue;
    }
    int shape = !loose;
    for (int k = 0; k < ac && k <= i && shape; k++) {
      NodeKind ak = nt_kind(nt, av[k]);
      if (ak == NK_SplatNode || ak == NK_BlockArgumentNode) shape = 0;
      if (ak == NK_KeywordHashNode && !(kwpos && k == i && !nt_hash_has_splat(nt, av[k]))) shape = 0;
    }
    if (!shape) {
      if (!pivs_unfollowed(c)) return 0;
      pivs_each_arg(c, av, ac, set, depth);
      continue;
    }
    int x = i < ac ? av[i] : dflt;
    if (x < 0) continue;   /* too few: ArgumentError, no value */
    if (!(elems ? pivs_elems(c, x, set, depth + 1) : pivs_value(c, x, set, depth + 1))) return 0;
    ncalls++;
  }
  return !pn || ncalls > 0 || pivs_unfollowed(c);
}
/* A proc parameter follows arguments only while all its calls are in sight. */
static int pivs_proc_param(Compiler *c, int lit, const char *pn, char *set, int depth, int elems) {
  const NodeTable *nt = c->nt;
  if (!proc_literal_calls_in_sight(c, lit)) return 0;
  int ps = a_proc_params_node(c, lit), rn = 0, at = -1, calls = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  for (int i = 0; i < rn; i++) if (sp_streq(nt_str(nt, rq[i], "name"), pn)) at = i;
  if (at < 0) return 0;
  Scope *s = comp_scope_of(c, lit);
  for (int w = comp_lvw_first_sc(c, (int)(s - c->scopes), pn); w >= 0; w = comp_lvw_next_sc(c, w))
    if (comp_scope_of(c, w) == s && sp_streq(nt_str(nt, w, "name"), pn)) return 0;
  for (int u = comp_kind_first(c, NK_CallNode); u >= 0; u = comp_kind_next(c, u)) {
    if (!nt_name_has(nt, u, BN_CALL_OR_YIELD) || !proc_lit_carrier(c, nt_ref(nt, u, "receiver"), lit)) continue;
    int ac; const int *av = nt_call_args(nt, u, &ac);
    if (nt_argv_has(nt, av, ac, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) return 0;
    if (at >= ac) return 0;
    if (elems ? !pivs_elems(c, av[at], set, depth + 1) : !pivs_value(c, av[at], set, depth + 1)) return 0;
    calls++;
  }
  return calls > 0;
}
/* Is node w (of kind wk) a write: its type names one ("LocalVariableWriteNode",
   "CallOperatorWriteNode", ...)? Asked of every node per local the walk
   reaches, so a known kind answers from a table its name fills once. */
static int pivs_write_kind(const NodeTable *nt, int w, NodeKind wk) {
  (void)nt; (void)w;
  return nt_is_write_kind(wk);
}

/* The names of the locals whose reads appear where they are handed on: an
   element of a literal, a returned, yielded or written value, or the last
   value of a method or block. Only the name decides, so one walk of the tree
   answers every name, kept until the node table changes (a walk per name
   asked, as pivs_local reached each Array local, grew with the square of
   the program). */
static ANameHash g_esc_names;
static int g_esc_cnt = -1;
static const NodeTable *g_esc_nt;
static NtStamp g_esc_stamp;
static unsigned long g_esc_edits;
static void pivs_esc_note(const NodeTable *nt, int n) {
  const char *vn = pivs_read_root(nt, n);
  if (vn && anh_find(&g_esc_names, vn) < 0) anh_add(&g_esc_names, vn);
}
static void pivs_local_escapes_build(const NodeTable *nt) {
  for (int w = 0; w < nt->count; w++) {
    NodeKind wk = nt_kind(nt, w);
    if (wk == NK_ArrayNode || wk == NK_HashNode || wk == NK_KeywordHashNode || wk == NK_ReturnNode ||
        wk == NK_YieldNode || wk == NK_AssocNode) {
      int n = 0;
      const int *el = wk == NK_ArrayNode || wk == NK_HashNode || wk == NK_KeywordHashNode
                        ? nt_arr(nt, w, "elements", &n) : NULL;
      for (int k = 0; k < n; k++) pivs_esc_note(nt, el[k]);
      if (wk == NK_AssocNode) pivs_esc_note(nt, nt_ref(nt, w, "value"));
      if (wk == NK_ReturnNode || wk == NK_YieldNode) {
        int a = nt_ref(nt, w, "arguments"), ac = 0;
        const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
        for (int k = 0; k < ac; k++) pivs_esc_note(nt, av[k]);
      }
    }
    else if (wk != NK_LocalVariableReadNode && pivs_write_kind(nt, w, wk))
      pivs_esc_note(nt, nt_ref(nt, w, "value"));
  }
  /* the last value of a method or a block is handed out */
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, k ? NK_BlockNode : NK_DefNode, d) {
      int b = nt_ref(nt, d, "body"), n = 0;
      const int *st = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
      if (n > 0) pivs_esc_note(nt, st[n - 1]);
      pivs_esc_note(nt, b);
    }
}
/* Does a read of a local named vn appear where it is handed on? The names
   are kept while the table has changed only by calls renamed between names
   pivs_read_root reads alike and int fields set: the walk reads no int field,
   and the boxed `[]` re-entry under the name `new` (emit_boxed_class_aref),
   which renames its call and sets its index_ctor and puts both back, made a
   walk of the whole table for each `[]` it emitted. */
static int pivs_local_escapes(Compiler *c, const char *vn) {
  const NodeTable *nt = c->nt;
  if (g_esc_nt == nt && g_esc_cnt == nt->count && nt_renames_spare(nt, g_esc_stamp, pivs_rv_reads_name) &&
      nt->edits - nt->int_edits == g_esc_edits) {
    g_esc_stamp = nt_stamp(nt);
    return anh_find(&g_esc_names, vn) >= 0;
  }
  anh_free(&g_esc_names); memset(&g_esc_names, 0, sizeof g_esc_names);
  g_esc_nt = nt; g_esc_cnt = nt->count; g_esc_stamp = nt_stamp(nt); g_esc_edits = nt->edits - nt->int_edits;
  pivs_local_escapes_build(nt);
  return anh_find(&g_esc_names, vn) >= 0;
}

/* See analyze_internal.h. */
int pivs_enum_iter(const char *name, char *buf, size_t n) {
  if (strncmp(name, "__enum_", 7) != 0) return 0;
  const char *sep = strstr(name + 7, "__");
  if (!sep || (size_t)(sep - name - 7) >= n) return 0;
  memcpy(buf, name + 7, (size_t)(sep - name - 7));
  buf[sep - name - 7] = 0;
  return 1;
}
/* the iterators whose block's first parameter is an element of the receiver */
static const char *const PIVS_IT[] = { "each", "map", "collect", "select", "filter", "reject", "each_with_index",
                                       "each_with_object", "find", "detect", "flat_map", "filter_map", "any?",
                                       "all?", "none?", "sort_by", "min_by", "max_by", "group_by", "count",
                                       "sum", "find_index", NULL };
/* Does call u, whose receiver reads an Array local, leave the local holding
   only what the walk bounds (into set): a push of bounded values, or no
   mutation? */
static int pivs_local_push_ok(Compiler *c, int u, char *set, int depth) {
  const NodeTable *nt = c->nt;
  int a = nt_ref(nt, u, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  const char *un = nt_str(nt, u, "name");
  if (!un) return 0;
  if (is_push_alias(un) ||
      sp_streq(un, "unshift") || sp_streq(un, "prepend") || sp_streq(un, "insert")) {
    /* (`insert(*args)`: the splat carries the values as well as the index) */
    if (sp_streq(un, "insert") && ac > 0 && nt_kind(nt, av[0]) == NK_SplatNode) return 0;
    for (int k = sp_streq(un, "insert") ? 1 : 0; k < ac; k++)
      if (nt_kind(nt, av[k]) == NK_SplatNode ? !pivs_elems(c, nt_ref(nt, av[k], "expression"), set, depth + 1)
                                              : !pivs_value(c, av[k], set, depth + 1)) return 0;
  }
  else if (sp_streq(un, "concat")) {
    for (int k = 0; k < ac; k++) if (!pivs_elems(c, av[k], set, depth + 1)) return 0;
  }
  else if (sp_streq(un, "[]=")) {
    /* (one element at an Integer index, or a Hash's at a key: a Range
       key is a splice of the value's elements) */
    NodeKind kk = ac == 2 ? nt_kind(nt, av[0]) : NK_NONE;
    if (kk != NK_IntegerNode && kk != NK_StringNode && kk != NK_SymbolNode && kk != NK_LocalVariableReadNode) return 0;
    if (kk == NK_LocalVariableReadNode) {
      TyKind kt = infer_type(c, av[0]);
      pivs_note_key(c, av[0], kt);
      if (kt != TY_INT && kt != TY_STRING && kt != TY_SYMBOL) return 0;
    }
    if (!pivs_value(c, av[1], set, depth + 1)) return 0;
  }
  /* Builtin removals shrink the container and skip adding elements. */
  else if ((sp_streq(un, "delete") || sp_streq(un, "delete_at") || sp_streq(un, "pop") || sp_streq(un, "shift")) &&
           nt_ref(nt, u, "block") < 0) {
    if (cplan_builtin_call(c, u)) return 1;
    MtabMark mk = mtab_push(c, u);
    int builtin = cplan_core_method(c, u, CORE_HASH, un) < 0 && cplan_core_method(c, u, CORE_ARRAY, un) < 0;
    mtab_pop(c, mk);
    return builtin;
  }
  /* (a Hash's other stores: `store`, `update`, a default) */
  else if (array_mutator_name(un) || sp_streq(un, "store") || sp_streq(un, "update") ||
           sp_streq(un, "default=") || sp_streq(un, "default_proc=") ||
           nt_call_has_block_arg(nt, u))
    return 0;
  return 1;
}
/* pivs_ix_ready's call indexes: the calls by the local their receiver reads
   and its scope, and the locals handed on as an argument, where they may be
   kept and grown: any but a printer's, an iterator copy's first, or one the
   call's receiver also reads. Only the name decides the latter. */
static void pivs_rv_build(Compiler *c, PivsFacts *f) {
  const NodeTable *nt = c->nt;
  int ncalls = 0;
  const int *calls = nt_nodes_of_kind(nt, NK_CallNode, &ncalls);
  int nb = 16;
  while (nb < ncalls && nb < (1 << 22)) nb <<= 1;
  f->rv_nb = nb;
  f->rv_head = sp_xmalloc(sizeof(int) * (size_t)nb);
  f->rv_call = sp_xmalloc(sizeof(int) * (size_t)(ncalls > 0 ? ncalls : 1));
  f->rv_next = sp_xmalloc(sizeof(int) * (size_t)(ncalls > 0 ? ncalls : 1));
  for (int b = 0; b < nb; b++) f->rv_head[b] = -1;
  int ne = 0;
  for (int i = ncalls - 1; i >= 0; i--) {   /* reverse: chains run in node order */
    int u = calls[i], r = nt_ref(nt, u, "receiver");
    const char *rn = pivs_read_root(nt, r);
    Scope *rs = rn ? comp_scope_of(c, r) : NULL;
    if (rs) {
      unsigned b = pivs_rv_bucket(f, rn, (int)(rs - c->scopes));
      f->rv_call[ne] = u; f->rv_next[ne] = f->rv_head[b]; f->rv_head[b] = ne++;
    }
    const char *cn = nt_str(nt, u, "name");
    if (r < 0 && cn && (is_print_display_name(cn)))
      continue;
    char eit[64];
    int itfirst = 0;
    if (r < 0 && cn && pivs_enum_iter(cn, eit, sizeof eit))
      for (int j = 0; PIVS_IT[j] && !itfirst; j++) itfirst = sp_streq(eit, PIVS_IT[j]);
    int ac; const int *av = nt_call_args(nt, u, &ac);
    for (int k = 0; k < ac; k++) {
      if (nt_kind(nt, av[k]) == NK_SplatNode || (itfirst && k == 0)) continue;
      const char *xn = pivs_read_root(nt, av[k]);
      if (xn && !(rn && sp_streq(rn, xn)) && anh_find(&f->handed, xn) < 0) anh_add(&f->handed, xn);
    }
  }
}
static int pivs_local(Compiler *c, int v, char *set, int depth, int elems) {
  const NodeTable *nt = c->nt;
  const char *vn = nt_str(nt, v, "name");
  Scope *s = vn ? comp_scope_of(c, v) : NULL;
  if (!s) return 0;
  int si = (int)(s - c->scopes);
  int lit = c->pivs->hash_mode ? local_proc_literal_param_of(c, s, vn) : -1;
  if (lit >= 0) return pivs_proc_param(c, lit, vn, set, depth, elems);
  /* a parameter of an iterator's literal block (one spliced into its
     method keeps the parameter there, renamed): the first is an element
     of the receiver */
  int lastu = -1;
  for (int q = pivs_ix_first(c, PX_BLOCK_PARAM, vn); q >= 0; q = c->pivs->next[q]) {
    int u = c->pivs->aux[q];
    if (u == lastu) continue;   /* the call's first parameter of the name decides */
    lastu = u;
    int b = nt_ref(nt, u, "block");
    if (b < 0 || nt_kind(nt, b) != NK_BlockNode) continue;
    int bp = nt_ref(nt, b, "parameters");
    int pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int rn = 0; const int *rq = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
    int at = -1;
    for (int i = 0; i < rn && at < 0; i++)
      if (nt_kind(nt, rq[i]) == NK_RequiredParameterNode && comp_scope_of(c, rq[i]) == s &&
          sp_streq(nt_str(nt, rq[i], "name"), vn)) at = i;
    if (at < 0) continue;
    const char *un = nt_str(nt, u, "name");
    int ur = nt_ref(nt, u, "receiver");
    char enb[64];
    if (un && ur < 0 && pivs_enum_iter(un, enb, sizeof enb)) {
      int uac; const int *uav = nt_call_args(nt, u, &uac);
      if (uac < 1) return 0;
      un = enb; ur = uav[0];
    }
    int known = 0;
    for (int j = 0; PIVS_IT[j] && un && !known; j++) known = sp_streq(un, PIVS_IT[j]);
    if (!known || at != 0 || elems ||
        (rn != 1 && !sp_streq(un, "each_with_index") && !sp_streq(un, "each_with_object"))) return 0;
    /* reassigned, it is not only the element */
    for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w))
      if (c->nscope[w] == si && sp_streq(nt_str(nt, w, "name"), vn)) return 0;
    return pivs_elems(c, ur, set, depth + 1);
  }
  /* a parameter: what its callers pass (pivs_param); its elements are
     their arguments' elements and what the method stores through it */
  int param = 0;
  for (int i = 0; i < s->nparams && !param; i++) param = s->pnames[i] && sp_streq(s->pnames[i], vn);
  if (param && !elems) return pivs_param(c, s, vn, set, depth, 0);
  if (!param && !pivs_local_writes_ok(c, si, vn)) return 0;
  if (elems) {
    /* an Array local: what its literal writes hold, and what is pushed onto
       it; handed anywhere else, it may gain what this does not see. The
       indexes answer both (scanning every call per local reached grew with
       the square of the program). The calls are copied out, as the walk
       below may ask for the indexes of a tree it changed. */
    if (anh_find(&pivs_ix_ready(c)->handed, vn) >= 0) return 0;
    int nu = 0;
    for (int e = pivs_rv_first(c, si, vn); e >= 0; e = c->pivs->rv_next[e]) nu++;
    int *us = sp_xmalloc(sizeof(int) * (size_t)(nu > 0 ? nu : 1));
    nu = 0;
    for (int e = pivs_rv_first(c, si, vn); e >= 0; e = c->pivs->rv_next[e]) us[nu++] = c->pivs->rv_call[e];
    int ok = 1;
    for (int ui = 0; ui < nu && ok; ui++) {
      int r = nt_ref(nt, us[ui], "receiver");
      if (pivs_is_read_of(nt, r, vn) && comp_scope_of(c, r) == s) ok = pivs_local_push_ok(c, us[ui], set, depth);
    }
    free(us);
    if (!ok) return 0;
    if (pivs_local_escapes(c, vn)) return 0;
  }
  if (param) return pivs_param(c, s, vn, set, depth, 1);
  for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (c->nscope[w] != si || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    int wv = nt_ref(nt, w, "value");
    if (elems ? !pivs_elems(c, wv, set, depth + 1) : !pivs_value(c, wv, set, depth + 1)) return 0;
  }
  return 1;
}
/* Does write or target `w` name the ivar `vn` of class `key`, or, rk a
   global read, the global `vn` (its alias resolved)? */
static int pivs_names_var(Compiler *c, int w, NodeKind rk, const char *vn, int key) {
  const char *wn = nt_str(c->nt, w, "name");
  if (!wn) return 0;
  if (rk == NK_GlobalVariableReadNode) return wn[0] == '$' && sp_streq(comp_resolve_gvar(c, wn + 1), vn);
  return comp_ivar_owner(c, w) == key && sp_streq(wn, vn);
}
/* What the variable an ivar or global read `rk` names can hold: the values
   of its writes, each a plain `=`. 0 when another store reaches it or none
   is in sight. */
static int pivs_var_stores(Compiler *c, NodeKind rk, const char *vn, int key, char *set, int depth) {
  const NodeTable *nt = c->nt;
  int glob = rk == NK_GlobalVariableReadNode, saw = 0;
  /* The variable-site index omits operator writes and multiple-assignment targets. */
  const NodeKind ks[] = { glob ? NK_GlobalVariableOperatorWriteNode : NK_InstanceVariableOperatorWriteNode,
                          glob ? NK_GlobalVariableTargetNode : NK_InstanceVariableTargetNode };
  for (int k = 0; k < 2; k++)
    for (int w = comp_kind_first(c, ks[k]); w >= 0; w = comp_kind_next(c, w))
      if (pivs_names_var(c, w, rk, vn, key)) return 0;
  for (int e = comp_vsite_first(c, VS_STORE, rk, vn, key); e >= 0; e = comp_vsite_next(c, e)) {
    int w = comp_vsite_var(c, e);
    if (!pivs_names_var(c, w, rk, vn, key)) continue;
    /* a store in a method no call can reach never runs (an initialize a
       reopened class defines again): it holds no value */
    Scope *ws = comp_scope_of(c, w);
    if (ws && ws->def_node >= 0 && ws->name && !ws->reachable) continue;
    if (nt_kind(nt, w) != (glob ? NK_GlobalVariableWriteNode : NK_InstanceVariableWriteNode) ||
        !pivs_value(c, nt_ref(nt, w, "value"), set, depth + 1)) return 0;
    saw = 1;
  }
  return saw;
}
/* The calls on a global's or a class variable's Array that leave it as it
   is and hand on no reference to it: they answer an element, a count, a
   test, a String or a new Array. A block is taken where it takes the
   elements: an iterator's (PIVS_IT) and those of PIVS_VAR_BLOCKS. A call
   that is in none of the lists is not modeled, and the walk then bounds
   nothing (`to_a`, `to_ary`, `itself`, `then` and `yield_self` answer or
   yield the Array itself). */
static const char *const PIVS_VAR_READS[] = {
  "first", "last", "[]", "at", "fetch", "dig", "sample", "min", "max", "sum", "size", "length", "count",
  "empty?", "any?", "all?", "none?", "include?", "member?", "index", "find_index", "rindex", "join", "inspect",
  "to_s", "==", "!=", "frozen?", "hash", "sort", "reverse", "uniq", "compact", "take", "drop", "+", "-", "dup",
  "clone", "map", "collect", "select", "filter", "reject", "each_with_object", "find", "detect", "flat_map",
  "filter_map", "sort_by", "min_by", "max_by", "group_by", "nil?", "is_a?", "kind_of?", "instance_of?", "class",
  "respond_to?", "equal?", "eql?", "object_id", "values_at", "slice", "zip", "flatten", "product", "&", "|", "*",
  "minmax", "tally", "partition", "each_index", "inject", "reduce", "each_slice", "each_cons", NULL };
static const char *const PIVS_VAR_BLOCKS[] = { "sort", "max", "min", "uniq", "inject", "reduce", "each_slice",
                                               "each_cons", "partition", "each_index", NULL };
/* Is call u, whose receiver reads a global's or a class variable's Array, one
   whose effect on the Array the walk models (pivs_local_push_ok then bounds
   what it stores)? A store that answers the Array (`push`, `<<`, `unshift`,
   `insert`, `concat`) or an iterator that does (PIVS_SELF) is modeled where
   its value is dropped: kept, it is another name for the Array. `tap` hands
   the Array to its block. Any other call is one of PIVS_VAR_READS, with a
   block only where the block takes the elements (PIVS_IT, PIVS_VAR_BLOCKS). */
static int pivs_var_call_modeled(Compiler *c, int u) {
  const NodeTable *nt = c->nt;
  const char *un = nt_str(nt, u, "name");
  if (!un) return 0;
  int blk = nt_ref(nt, u, "block");
  if (is_push_alias(un) || sp_streq(un, "unshift") || sp_streq(un, "prepend") || sp_streq(un, "insert") ||
      sp_streq(un, "concat"))
    return blk < 0 && comp_value_dropped(c, u);
  if (sp_streq(un, "[]=")) return blk < 0;
  if (sp_streq(un, "tap")) return 0;
  for (int i = 0; PIVS_SELF[i]; i++)
    if (sp_streq(un, PIVS_SELF[i])) return comp_value_dropped(c, u);
  int it = 0, rd = 0;
  for (int i = 0; PIVS_IT[i] && !it; i++) it = sp_streq(un, PIVS_IT[i]);
  for (int i = 0; PIVS_VAR_READS[i] && !rd; i++) rd = sp_streq(un, PIVS_VAR_READS[i]);
  if (blk >= 0) {
    for (int i = 0; PIVS_VAR_BLOCKS[i] && !it; i++) it = sp_streq(un, PIVS_VAR_BLOCKS[i]);
    return it && nt_kind(nt, blk) == NK_BlockNode;
  }
  return rd || it;
}
/* What the elements of the Array a global or a class variable holds can be
   (rk its read kind, vn its name, a global's resolved): the elements of its
   writes, each a plain `=`, and what is pushed onto it, where every read is
   the receiver of a call that leaves it holding only those
   (pivs_local_push_ok) and hands no reference on. A class variable is taken
   by its name, in every class. 0 when another store or read reaches it, or
   no write is in sight. The variable's nodes are read off the index
   (PX_GVAR, PX_CVAR), in node order. */
static int pivs_var_elems(Compiler *c, NodeKind rk, const char *vn, char *set, int depth) {
  const NodeTable *nt = c->nt;
  int glob = rk == NK_GlobalVariableReadNode, saw = 0;
  NodeKind wk = glob ? NK_GlobalVariableWriteNode : NK_ClassVariableWriteNode;
  int first = pivs_ix_first(c, glob ? PX_GVAR : PX_CVAR, vn);
  /* (an operator write, `||=`, `&&=` or a multiple-assignment target) */
  for (int w = first; w >= 0; w = c->pivs->next[w])
    if (nt_kind(nt, w) != wk && nt_kind(nt, w) != rk) return 0;
  /* (a store by name the walk does not see) */
  if (!glob && (an_calls_named_first(c, "class_variable_set") >= 0 || an_calls_named_first(c, "remove_class_variable") >= 0))
    return 0;
  for (int w = first; w >= 0; w = c->pivs->next[w]) {
    if (nt_kind(nt, w) != wk) continue;
    Scope *ws = comp_scope_of(c, w);
    if (ws && ws->def_node >= 0 && ws->name && !ws->reachable) continue;
    /* (an assignment whose value is used is another name for the Array) */
    if (!comp_value_dropped(c, w)) return 0;
    if (!pivs_elems(c, nt_ref(nt, w, "value"), set, depth + 1)) return 0;
    saw = 1;
  }
  if (!saw) return 0;
  for (int r = first; r >= 0; r = c->pivs->next[r]) {
    if (nt_kind(nt, r) != rk) continue;
    Scope *rs = comp_scope_of(c, r);
    if (rs && rs->def_node >= 0 && rs->name && !rs->reachable) continue;
    int u = comp_recv_parent(c, r);
    if (u < 0) return 0;
    if (!pivs_var_call_modeled(c, u) || !pivs_local_push_ok(c, u, set, depth)) return 0;
  }
  return 1;
}
/* The branches of a conditional, a sequence or a logical operator: each of
   its value positions is visited at one level down (the walk has no depth of
   its own), a nil by absence as the missing value it is. */
typedef struct {
  Compiler *c;
  char *set;
  int depth, elems, ok;
} PivsArms;
static int pivs_arm(const VpLeaf *leaf, void *ud) {
  PivsArms *a = ud;
  int (*f)(Compiler *, int, char *, int) = a->elems ? pivs_elems : pivs_value;
  if (leaf->kind != VPK_GAVE_UP ? f(a->c, leaf->node, a->set, a->depth + 1) : pivs_unfollowed(a->c)) return 0;
  a->ok = 0;
  return 1;
}
static int pivs_branches(Compiler *c, int v, char *set, int depth, int elems) {
  const NodeTable *nt = c->nt;
  int (*f)(Compiler *, int, char *, int) = elems ? pivs_elems : pivs_value;
  switch (nt_kind(nt, v)) {
    case NK_ParenthesesNode: case NK_StatementsNode: case NK_OrNode: case NK_AndNode: case NK_IfNode:
    case NK_UnlessNode: case NK_ElseNode: case NK_CaseNode: case NK_CaseMatchNode: case NK_BeginNode:
    case NK_RescueModifierNode: {
      if (nt_kind(nt, v) == NK_StatementsNode) {
        int n = 0;
        nt_arr(nt, v, "body", &n);
        if (n == 0) {
          if (!elems) pivs_note_builtin(c);
          return 1;
        }
      }
      PivsArms a = { c, set, depth, elems, 1 };
      for_each_value_position(nt, v, VP_AND_LEFT | VPS_ALL, pivs_arm, &a);
      return a.ok;
    }
    case NK_LocalVariableReadNode: return pivs_local(c, v, set, depth, elems);
    case NK_InstanceVariableReadNode: {
      if (!c->pivs->hash_mode || elems) return 0;
      const char *vn = nt_str(nt, v, "name");
      int ci = comp_ivar_owner(c, v);
      if (ci < 0 || !vn || pivs_ix_first(c, PX_SYMBOL, vn) >= 0) return 0;
      if (comp_is_writer(&c->classes[ci], vn + 1) || comp_is_sg_writer(&c->classes[ci], vn + 1)) return 0;
      return pivs_var_stores(c, NK_InstanceVariableReadNode, vn, ci, set, depth);
    }
    /* a global, its alias resolved, as an ivar */
    case NK_GlobalVariableReadNode: {
      if (elems && !c->pivs->hash_mode) {
        const char *gn = nt_str(nt, v, "name");
        return gn && pivs_var_elems(c, NK_GlobalVariableReadNode, comp_resolve_gvar(c, gn + 1), set, depth);
      }
      if (!c->pivs->hash_mode || elems) return 0;
      const char *vn = nt_str(nt, v, "name");
      return vn && pivs_var_stores(c, NK_GlobalVariableReadNode, comp_resolve_gvar(c, vn + 1), -1, set, depth);
    }
    case NK_ClassVariableReadNode: {
      const char *cn = nt_str(nt, v, "name");
      return elems && !c->pivs->hash_mode && cn ? pivs_var_elems(c, NK_ClassVariableReadNode, cn, set, depth) : 0;
    }
    case NK_CallNode: {
      if (!c->pivs->hash_mode) return -1;
      int ms[CPT_MAX], vals[64], nm = cplan_targets(c, v, ms, CPT_MAX);
      c->pivs->memo[c->pivs->active].typed = 1;
      if (nm < 0) return 0;
      if (nm == 0) return -1;
      for (int i = 0; i < nm; i++) {
        /* a method whose return an --rbs signature pins to a concrete Hash
           keeps the Hash it declares: its literal is not widened (the C
           function returns that variant, #7987) */
        if (c->scopes[ms[i]].ret_rbs_seeded && ty_is_hash(c->scopes[ms[i]].ret)) continue;
        int n = method_value_leaves_or_nil(c, ms[i], vals, 64);
        if (n < 0) return 0;
        for (int j = 0; j < n; j++) if (!f(c, vals[j], set, depth + 1)) return 0;
      }
      return 1;
    }
    default: return -1;
  }
}
static int pivs_value_uncached(Compiler *c, int v, char *set, int depth);
static int pivs_elems_uncached(Compiler *c, int v, char *set, int depth);
/* Within one call, a completed visit has already added its classes to set.
   Keep value and element visits separate, and the exact depth: skipping a
   deeper visit must not turn the depth limit's unbounded answer into a set.
   Reads of one local share its first indexed write as their key, in separate
   slots from visits to that write node itself. The call's memo number avoids
   clearing the table per query; failed or unfinished visits are never reused.
   A Hash query that follows inferred method targets advances that number
   when its answer is recomputed for a new inference sweep. */
enum { PIVS_WALKING = 1, PIVS_DONE, PIVS_FAILED };
static int pivs_visit(Compiler *c, int v, char *set, int depth, int elems) {
  if (v < 0) {
    /* an absent value (a missing else) is nil */
    if (!elems) pivs_note_builtin(c);
    return !elems;
  }
  PivsFacts *f = c->pivs;
  if (depth > (f->hash_mode ? 512 : 32)) return pivs_unfollowed(c);
  int key = v, slot = elems;
  if (nt_kind(c->nt, v) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(c->nt, v, "name");
    Scope *s = vn ? comp_scope_of(c, v) : NULL;
    if (s) {
      int si = (int)(s - c->scopes);
      for (int w = comp_lvw_first_sc(c, si, vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
        if (c->nscope[w] != si || !sp_streq(nt_str(c->nt, w, "name"), vn)) continue;
        key = w; slot += 2; break;
      }
    }
  }
  if (f->seen[key].call != f->query) {
    f->seen[key].call = f->query;
    memset(f->seen[key].done, 0, sizeof f->seen[key].done);
    memset(f->seen[key].state, 0, sizeof f->seen[key].state);
  }
  /* A Hash or callable query visits each node once, not once per depth: a
     node reached at many depths was walked again at each, and a Rails
     program's Rack env origins took 12M visits a query. A finished visit
     found all it ever will, into the same query's set. A revisit of one still
     in progress is a cycle, which the depth bound used to turn into an
     unbounded answer, and still does; a failure is an unbounded answer
     wherever the node is reached from. The initialize walk walks past a
     failure, so its visits are kept apart from the rest. */
  if (f->hash_mode) {
    unsigned char *st = &f->seen[key].state[slot + (f->init_walk ? 4 : 0)];
    if (*st == PIVS_DONE) return 1;
    if (*st == PIVS_WALKING || *st == PIVS_FAILED) return pivs_unfollowed(c);
    *st = PIVS_WALKING;
    int ok = elems ? pivs_elems_uncached(c, v, set, depth) : pivs_value_uncached(c, v, set, depth);
    *st = ok ? PIVS_DONE : PIVS_FAILED;
    return ok || pivs_unfollowed(c);
  }
  /* A class query keeps the exact depth: its superclass step empties the set
     it then reads (pivs_superclass), so a visit done elsewhere has not filled
     this one's. */
  uint64_t bit = UINT64_C(1) << depth;
  if (f->seen[key].done[slot] & bit) return 1;
  int ok = elems ? pivs_elems_uncached(c, v, set, depth) : pivs_value_uncached(c, v, set, depth);
  /* (a failure the initialize walk walks past is not done: a walk outside
     it visits the node again) */
  if (ok) f->seen[key].done[slot] |= bit;
  return ok || pivs_unfollowed(c);
}
static int pivs_value(Compiler *c, int v, char *set, int depth) {
  return pivs_visit(c, v, set, depth, 0);
}
static int pivs_elems(Compiler *c, int arr, char *set, int depth) {
  return pivs_visit(c, arr, set, depth, 1);
}
/* Is v a callable literal: a lambda, `proc`, `lambda` or `Proc.new` with
   a literal block, or a top-level method's `method(:name)`? */
static int pivs_callable_lit(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, v) == NK_LambdaNode) return 1;
  const char *un = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  int r = un ? nt_ref(nt, v, "receiver") : -1, b = un ? nt_ref(nt, v, "block") : -1;
  int a = un ? nt_ref(nt, v, "arguments") : -1, ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
  if (b >= 0 && nt_kind(nt, b) == NK_BlockNode && ac == 0)
    return r < 0 ? is_proc_constructor(un) : is_proc_new(rn, un);
  Scope *s = un && r < 0 && b < 0 && ac == 1 && nt_kind(nt, av[0]) == NK_SymbolNode && is_method_ref_name(un)
             ? comp_scope_of(c, v) : NULL;
  /* (the top-level def the capture meets: main's Method of it) */
  return s && s->class_id < 0 && call_target(c, v, -1, nt_str(nt, av[0], "value"), CT_CAPTURE | CT_TOP, NULL) >= 0;
}
static int pivs_value_walk(Compiler *c, int v, char *set, int depth);
/* What value constant read `v` can hold: the values of its writes, each a
   plain `NAME = v` reached by a run. 0 for a class's constant, a write of
   another form, or none in sight. */
static int pivs_const_stores(Compiler *c, int v, char *set, int depth) {
  const NodeTable *nt = c->nt;
  const char *key = const_key_at(c, v);
  if (!key || !comp_const_at(c, v)) return 0;
  int saw = 0;
  for (int w = const_writes_head(c, key); w >= 0; w = const_writes_next(c, w)) {
    NodeKind wk = nt_kind(nt, w);
    if (wk != NK_ConstantWriteNode && wk != NK_ConstantPathWriteNode) return 0;
    Scope *ws = comp_scope_of(c, w);
    if (ws && ws->def_node >= 0 && ws->name && !ws->reachable) continue;
    int val = nt_ref(nt, w, "value");
    if (val < 0 || !pivs_value(c, val, set, depth + 1)) return 0;
    saw = 1;
  }
  return saw;
}
/* The walk of value v. It is a whole-program walk whose memo the first node that asks fills, so the check names v
   itself the frame of what it reads (a read of a class method of a class the value names is the value's own, not
   that of the node that happened to ask). */
static int pivs_value_uncached(Compiler *c, int v, char *set, int depth) {
  MtabMark mk = mtab_push(c, v);
  int ok = pivs_value_walk(c, v, set, depth);
  mtab_pop(c, mk);
  return ok;
}
static int pivs_value_walk(Compiler *c, int v, char *set, int depth) {
  const NodeTable *nt = c->nt;
  /* an element store written as one (`h[k] = v`, a method's last
     expression) is its value whatever `[]=` returns, so ahead of the
     call's targets; `h&.[k] = v` is nil for a nil h. A call by name
     (`h.[]=(k, v)`) returns what the method it reaches returns. */
  if (nt_kind(nt, v) == NK_CallNode && nt_attr_write(nt, v) && !nt_safe_nav(nt, v) &&
      nt_ref(nt, v, "block") < 0 && sp_streq(nt_str(nt, v, "name") ? nt_str(nt, v, "name") : "", "[]=")) {
    int sn = 0;
    const int *sa = nt_call_args(nt, v, &sn);
    if (sn >= 2) return pivs_value(c, sa[sn - 1], set, depth + 1);
  }
  int br = pivs_branches(c, v, set, depth, 0);
  if (br >= 0) return br;
  /* a callables query keeps the callable literals it reaches (in the
     origins' slots) */
  if (c->pivs->hash_mode == 2 && pivs_callable_lit(c, v)) return pivs_keep_literal(c, v);
  /* (a Hash store's origins: a call or a constant typed a scalar, `Float::NAN`, `0.0 / 0`, holds no Hash and no
     object, as a literal of it does not) */
  if (c->pivs->hash_mode == 1 && (nt_kind(nt, v) == NK_CallNode || nt_is_const_ref_kind(nt_kind(nt, v)))) {
    TyKind st = infer_type(c, v);
    if (st == TY_INT || st == TY_FLOAT || st == TY_BOOL || st == TY_SYMBOL || st == TY_NIL) {
      pivs_note_builtin(c);
      return 1;
    }
  }
  switch (nt_kind(nt, v)) {
    case NK_HashNode: case NK_KeywordHashNode:
      pivs_note_builtin(c);
      return c->pivs->hash_mode == 1 ? pivs_keep_literal(c, v) : 1;
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode:
    case NK_RationalNode: case NK_ImaginaryNode: case NK_StringNode: case NK_InterpolatedStringNode:
    case NK_XStringNode: case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_ArrayNode:
    case NK_RangeNode: case NK_RegularExpressionNode:
    case NK_InterpolatedRegularExpressionNode:
      pivs_note_builtin(c);
      return 1;
    case NK_SelfNode: {
      Scope *s = comp_scope_of(c, v);
      /* in a block whose self is another object (ie_rebound_marks: the
         receiver an instance_eval/exec, or a method forwarding to one, runs
         it on), the walk leaves self to that call's own set */
      if (ie_rebound_node(c, v)) return 0;
      /* a yielding method's proc-form clone has its method's callers: the
         clone itself is called by no Ruby call site of its own spelling */
      if (s && s->is_proc_form && s->pf_source > 0 && s->pf_source <= c->nscopes) s = &c->scopes[s->pf_source - 1];
      if (s && s->def_node < 0 && s->class_id < 0) return pivs_note_class_value(c, v);
      if (s && s->is_cmethod && s->def_node >= 0) return pivs_note_cmethod_self(c, s);
      if (!s || s->is_cmethod || s->class_id < 0) return 0;
      /* Object's boxed self is not bounded by the recorded class parents. */
      if (is_object_root(c->classes[s->class_id].name))
        return !s->reachable || pivs_param(c, s, NULL, set, depth, 0);
      /* A reopened Hash's or Array's self, in a Hash origins query, is the
         Hash or Array each call of the method's name has as its receiver:
         a store through self widens those as one through a parameter does */
      if (c->pivs->hash_mode == 1 && pivs_reopen_self_class(c, s->class_id))
        return !s->reachable || pivs_param(c, s, NULL, set, depth, 0);
      for (int k = 0; k < c->nclasses; k++)
        if (k == s->class_id || is_descendant(c, k, s->class_id)) set[k] = 1;
      return 1;
    }
    case NK_CallNode: {
      const char *un = nt_str(nt, v, "name");
      int r = nt_ref(nt, v, "receiver");
      int a = nt_ref(nt, v, "arguments"), ac = 0;
      if (a >= 0) nt_arr(nt, a, "arguments", &ac);
      if (!un || r < 0) return 0;
      /* a Class.new site's value: a class of its site, which a class made
         at run time answers for (cplan_class_new), recorded as a constant's */
      int site = -1, cnew = cplan_class_new(c, v, &site);
      if ((cnew == CNEW_RUNTIME || cnew == CNEW_STATIC) && pivs_note_class(c, site, CV_SITE)) return 1;
      if (sp_streq(un, "new") && (nt_is_const_ref_kind(nt_kind(nt, r)))) {
        if (c->pivs->hash_mode && nt_name_is(nt, r, SYM_HASH_CLS)) return 0;
        int ci = const_node_class_index(c, r);
        if (ci < 0) {
          pivs_note_builtin(c);
          return builtin_class_id(nt_str(nt, r, "name")) != 0;
        }
        /* a class method `new` of its own may answer anything */
        if (cplan_user_new(c, v, ci) >= 0) return 0;
        set[ci] = 1;
        return 1;
      }
      if (sp_streq(un, "superclass") && ac == 0 && nt_ref(nt, v, "block") < 0) return pivs_superclass(c, v, r, depth);
      /* an element read below answers nil past the end (fetch raises, and
         itself or dup answers its receiver, but neither is told apart) */
      pivs_note_builtin(c);
      if ((sp_streq(un, "[]") && ac == 1) || ((sp_streq(un, "first") || sp_streq(un, "last") ||
           sp_streq(un, "sample") || sp_streq(un, "shift") || sp_streq(un, "pop") || sp_streq(un, "min") ||
           sp_streq(un, "max")) && ac == 0) || ((sp_streq(un, "fetch") || sp_streq(un, "at")) && ac == 1))
        return (sp_streq(un, "fetch") && nt_ref(nt, v, "block") >= 0)
                 ? 0 : pivs_elems(c, r, set, depth + 1);
      if ((sp_streq(un, "delete") || sp_streq(un, "delete_at")) && ac == 1 &&
          !(sp_streq(un, "delete") && nt_ref(nt, v, "block") >= 0) &&
          (cplan_builtin_call(c, v) ||
           (cplan_core_method(c, v, CORE_HASH, un) < 0 && cplan_core_method(c, v, CORE_ARRAY, un) < 0)))
        return pivs_elems(c, r, set, depth + 1);
      /* fetch with a default: an element, or the default itself */
      if (sp_streq(un, "fetch") && ac == 2 && nt_ref(nt, v, "block") < 0) {
        const int *fa = nt_arr(nt, a, "arguments", &ac);
        return pivs_elems(c, r, set, depth + 1) && pivs_value(c, fa[1], set, depth + 1);
      }
      if ((sp_streq(un, "itself") || is_object_copy(un)) && ac == 0)
        return pivs_value(c, r, set, depth + 1);
      /* a Hash's merge! answers its receiver (a merge! of two Hashes is
         a chain of two): the Hash origins follow it. A block's break
         answers another value. */
      if (c->pivs->hash_mode == 1 && is_hash_merge_bang(un) && ac >= 1 && nt_ref(nt, v, "block") < 0)
        return pivs_value(c, r, set, depth + 1);
      return 0;
    }
    case NK_ConstantReadNode: case NK_ConstantPathNode:
      /* a Hash store's origins: a value constant holds what its writes
         are, each a plain `=`, as a global does (pivs_var_stores) */
      if (c->pivs->hash_mode == 1) return pivs_const_stores(c, v, set, depth);
      return nt_kind(nt, v) == NK_ConstantReadNode ? pivs_note_class_value(c, v) : 0;
    default:
      return 0;
  }
}
static int pivs_elems_uncached(Compiler *c, int arr, char *set, int depth) {
  const NodeTable *nt = c->nt;
  /* a Hash literal's `[]` answers one of its values (or nil) */
  if (nt_kind(nt, arr) == NK_HashNode) {
    int n = 0; const int *el = nt_arr(nt, arr, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, el[i]) != NK_AssocNode || !pivs_value(c, nt_ref(nt, el[i], "value"), set, depth + 1)) return 0;
    return 1;
  }
  if (nt_kind(nt, arr) == NK_ArrayNode) {
    int n = 0; const int *el = nt_arr(nt, arr, "elements", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, el[i]) == NK_SplatNode ? !pivs_elems(c, nt_ref(nt, el[i], "expression"), set, depth + 1)
                                              : !pivs_value(c, el[i], set, depth + 1)) return 0;
    return 1;
  }
  int br = pivs_branches(c, arr, set, depth, 1);
  return br > 0;
}
/* The classes the boxed receiver of call `call` can be an instance of
   (pivs_value): marked in a set, and listed (*cls, *n). NULL when the
   analysis cannot bound them. Memoized per call, found through a
   node-indexed slot, until the tree or the class table changes.
   Hash stores ask separately, retaining up to 64 literal origins and using
   the return, ivar and proc arms without changing the class-only answer; the seal asks for the callable literals alike
   (mode 2, pivs_callables).
   Only answers that read inferred call targets expire each inference sweep;
   their targets can change as the receiver types converge. */
/* The facts, their memo and visit tables sized for the tree and the class
   table as they are now (dropped when either changed). */
static void pivs_memo_ensure_cap(PivsFacts *f, int need) {
  int want = need > 0 ? need : 1;
  if (want <= f->memo_cap) return;
  int ncap = f->memo_cap ? f->memo_cap * 2 : want;
  while (ncap < want) ncap *= 2;
  f->memo_at = sp_xrealloc(f->memo_at, sizeof *f->memo_at * (size_t)ncap * 4);
  memset(f->memo_at + (size_t)f->memo_cap * 4, 0,
         sizeof *f->memo_at * (size_t)(ncap - f->memo_cap) * 4);
  f->seen = sp_xrealloc(f->seen, sizeof *f->seen * (size_t)ncap);
  memset(f->seen + f->memo_cap, 0, sizeof *f->seen * (size_t)(ncap - f->memo_cap));
  f->memo_cap = ncap;
}
static void pivs_memo_at_set(PivsFacts *f, size_t slot, int val) {
  if (!f->memo_at[slot]) {
    SP_VEC_ENSURE(f->dirty_slots, f->cdirty_slots, f->ndirty_slots + 1, 64);
    f->dirty_slots[f->ndirty_slots++] = slot;
  }
  f->memo_at[slot] = val;
}
static PivsFacts *pivs_ready(Compiler *c) {
  PivsFacts *f = pivs_facts(c);
  const NodeTable *nt = c->nt;
  ie_rebound_marks(c);
  if (f->memo_n == c->nclasses && f->memo_rb == c->ie_map.rb_ver &&
      f->memo_count == nt->count && f->memo_ver == nt->version)
    return f;
  for (int i = 0; i < f->nmemo; i++) {
    free(f->memo[i].set); free(f->memo[i].cls); free(f->memo[i].hash); free(f->memo[i].cvals);
    free(f->memo[i].key_node); free(f->memo[i].key_kind);
  }
  for (int i = 0; i < f->ndirty_slots; i++) f->memo_at[f->dirty_slots[i]] = 0;
  f->ndirty_slots = 0;
  f->nmemo = 0; f->memo_n = c->nclasses; f->memo_count = nt->count;
  f->nshared = 0;
  f->ninit_done = 0;
  f->memo_ver = nt->version;
  f->memo_rb = c->ie_map.rb_ver;
  pivs_memo_ensure_cap(f, nt->count);
  if (f->query > 2000000000) {
    memset(f->seen, 0, sizeof *f->seen * (size_t)f->memo_cap);
    f->query = 0;
  }
  return f;
}
static const char *pivs_call_set(Compiler *c, int call, const int **cls, int *n, int hashes) {
  /* hashes: the query's mode (hash_mode) */
  PivsFacts *f = pivs_ready(c);
  if (cls) { *cls = NULL; *n = 0; }
  if (call < 0 || call >= f->memo_count) return NULL;
  int m = f->memo_at[(size_t)call * 4 + hashes] - 1;
  /* A Hash store on an ivar asks what every store on that ivar of its owner
     asks (the walk reads the ivar's stores, not the call): one memo entry
     answers them all. */
  int share_owner = -1; const char *share_name = NULL;
  if (m < 0 && hashes == 1) {
    int r = nt_ref(c->nt, call, "receiver");
    if (r >= 0 && nt_kind(c->nt, r) == NK_InstanceVariableReadNode) {
      share_owner = comp_ivar_owner(c, r); share_name = nt_str(c->nt, r, "name");
      if (share_owner < 0 || !share_name) share_owner = -1;
      for (int i = 0; share_owner >= 0 && i < f->nshared; i++)
        if (f->shared[i].owner == share_owner && sp_streq(f->shared[i].name, share_name)) {
          m = f->shared[i].m; pivs_memo_at_set(f, (size_t)call * 4 + hashes, m + 1); break;
        }
    }
  }
  if (m < 0) {
    SP_VEC_ENSURE(f->memo, f->cmemo, f->nmemo + 1, 16);
    m = f->nmemo++;
    pivs_memo_at_set(f, (size_t)call * 4 + hashes, m + 1);
    if (share_owner >= 0) {
      SP_VEC_ENSURE(f->shared, f->cshared, f->nshared + 1, 16);
      f->shared[f->nshared].owner = share_owner; f->shared[f->nshared].name = share_name; f->shared[f->nshared].m = m; f->nshared++;
    }
    memset(&f->memo[m], 0, sizeof f->memo[m]);
    f->memo[m].sweep = -1;
    f->memo[m].set = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    f->memo[m].cvals = sp_xcalloc((size_t)(c->nclasses > 0 ? c->nclasses : 1), 1);
    if (hashes) f->memo[m].hash = sp_xmalloc(64 * sizeof *f->memo[m].hash);
  }
  /* Not every sweep: the call targets an answer read are kept until
     cplan_targets_drop, so only a drop can change them, and the local keys'
     types it read are asked again; while both hold, the walk would take the
     same path to the same answer. */
  int stale = 0;
  if ((hashes == 1 || hashes == 3) && f->memo[m].sweep >= 0 && f->memo[m].sweep != f->sweep && (f->memo[m].typed || f->memo[m].nkey > 0)) {
    stale = (f->memo[m].typed && f->memo[m].drops != cplan_targets_drops()) || !pivs_keys_hold(c, m);
    if (!stale) f->memo[m].sweep = f->sweep;
  }
  if (f->memo[m].sweep < 0 || stale) {
    f->memo[m].sweep = f->sweep; f->memo[m].nhash = 0; f->memo[m].typed = 0; f->memo[m].builtin = 0;
    f->memo[m].nkey = 0; f->memo[m].drops = cplan_targets_drops();
    f->hash_mode = hashes; f->active = m; f->query++;
    memset(f->memo[m].set, 0, (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    memset(f->memo[m].cvals, 0, (size_t)(c->nclasses > 0 ? c->nclasses : 1));
    f->memo[m].has_class = 0;
    free(f->memo[m].cls);
    int recv = nt_ref(c->nt, call, "receiver");
    /* Kernel#String dispatches a conversion on its argument. Keep that
       implicit receiver in the same per-call class memo. */
    if (recv < 0 && nt_name_is(c->nt, call, SYM_STRING)) {
      int ac = 0, a = nt_ref(c->nt, call, "arguments");
      const int *av = a >= 0 ? nt_arr(c->nt, a, "arguments", &ac) : NULL;
      if (ac == 1) recv = av[0];
    }
    f->init_args = hashes == 1;
    f->memo[m].walked = pivs_value(c, recv, f->memo[m].set, 0);
    f->init_args = 0;
    /* a Class value is no instance: the instance set bounds nothing then */
    f->memo[m].ok = f->memo[m].walked && !f->memo[m].has_class;
    f->memo[m].cls = NULL; f->memo[m].ncls = 0;
    if (f->memo[m].ok) {
      int nk = 0;
      for (int k = 0; k < c->nclasses; k++) nk += f->memo[m].set[k] != 0;
      f->memo[m].cls = sp_xmalloc(sizeof(int) * (size_t)(nk > 0 ? nk : 1));
      for (int k = 0; k < c->nclasses; k++) if (f->memo[m].set[k]) f->memo[m].cls[f->memo[m].ncls++] = k;
    }
  }
  if (!f->memo[m].ok) return NULL;
  if (cls) { *cls = f->memo[m].cls; *n = f->memo[m].ncls; }
  return f->memo[m].set;
}
/* the callable literals (pivs_callable_lit) the
   receiver of call `call` can be, by the walk above (memoized per call):
   into out (at most cap), their count, or -1 when the walk cannot bound
   them or the receiver can be an instance of a class. */
int pivs_callables(Compiler *c, int call, int *out, int cap) {
  const char *set = pivs_call_set(c, call, NULL, NULL, 2);
  if (!set) return -1;
  for (int k = 0; k < c->nclasses; k++) if (set[k]) return -1;
  PivsFacts *f = c->pivs;
  int m = f->memo_at[(size_t)call * 4 + 2] - 1;
  if (f->memo[m].nhash > cap) return -1;
  memcpy(out, f->memo[m].hash, sizeof(int) * (size_t)f->memo[m].nhash);
  return f->memo[m].nhash;
}
/* Give class k's Struct family the object's table for the ivars beside its
   members: the class the Struct.new call made, and every class under it.
   An inherited method's write reaches a subclass instance, and a write on
   a subclass instance is read by the methods it inherits, which are
   compiled for the class above. Answers whether any class took it. */
static int struct_ivar_table_under(Compiler *c, int k) {
  int changed = 0;
  while (k >= 0 && c->classes[k].parent >= 0 && c->classes[c->classes[k].parent].is_struct) k = c->classes[k].parent;
  for (int d = 0; d < c->nclasses; d++) {
    if (c->classes[d].computed_ivar_set) continue;
    for (int x = d; x >= 0; x = c->classes[x].parent)
      if (x == k) { c->classes[d].computed_ivar_set = 1; changed = 1; break; }
  }
  return changed;
}
/* Can the runtime self of a literal an untraced `o.instance_exec(&p)` may run (ie_rself_literal) be an instance of
   class k: its maker's self, or the receiver of such a site, each bounded by its type. -1 where a site's receiver
   has none that bounds it (a boxed value, a site with no receiver). A receiver not typed yet bounds nothing until
   it is: the slot is laid out in the sweep that types it, as the walk's answers grow. */
static int ie_rself_set_reaches(Compiler *c, int self_node, int k) {
  const NodeTable *nt = c->nt;
  Scope *s = comp_scope_of(c, self_node);
  /* (a top-level def's maker: its self is whichever object calls it, as an Object method's is; main's is main) */
  if (s && s != &c->scopes[0] && !s->is_cmethod && s->class_id < 0) return -1;
  if (s && !s->is_cmethod && s->class_id >= 0) {
    /* (a maker of Object's or a module's: its self is any object the method runs on, which no parent chain bounds) */
    const ClassInfo *mk = &c->classes[s->class_id];
    if (is_object_root(mk->name) || comp_class_is_module(c, mk)) return -1;
    if (k == s->class_id || is_descendant(c, k, s->class_id)) return 1;
  }
  static int *sites, nsites, csites, at_count = -1, at_ver = -1;
  static const NodeTable *at_nt;
  if (at_nt != nt || at_count != nt->count || at_ver != an_ie_usite_ver) {
    nsites = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      if (!nt_int(nt, id, "ie_usite", 0)) continue;
      SP_VEC_ENSURE(sites, csites, nsites + 1, 16);
      sites[nsites++] = id;
    }
    at_nt = nt; at_count = nt->count; at_ver = an_ie_usite_ver;
  }
  int hit = 0;
  for (int si = 0; si < nsites; si++) {
    int id = sites[si];
    int r = nt_ref(nt, id, "receiver");
    if (r < 0) return -1;
    TyKind rt = infer_type(c, r);
    if (rt == TY_UNKNOWN) continue;
    if (ty_is_object(rt)) {
      int rk = ty_object_class(rt);
      if (k == rk || is_descendant(c, k, rk)) hit = 1;
      continue;
    }
    /* (a boxed receiver: the classes its value can hold, where the class pass bounds them, an `is_a?` guard's) */
    const ClsSet *cs = cls_fact_node(c, r);
    if (!cs || cs->all) return -1;
    if (!cls_fact_excludes(c, r, k)) hit = 1;
  }
  return hit;
}
/* Can the boxed receiver of instance_variable_set call `call` be an
   instance of class k (one poly_ivar_set_class takes)? Every class can
   when the analysis cannot bound them. */
int poly_ivar_set_reaches(Compiler *c, int call, int k) {
  if (call < 0 || call >= c->nt->count) return 0;   /* no receiver: no class */
  int sr = nt_ref(c->nt, call, "receiver");
  if (sr >= 0 && k >= 0 && k < c->nclasses && nt_kind(c->nt, sr) == NK_SelfNode && nt_int(c->nt, sr, "ie_rself", 0) &&
      !ie_rebound_node(c, sr)) {
    int b = ie_rself_set_reaches(c, sr, k);
    if (b >= 0) return b;
  }
  const char *set = pivs_call_set(c, call, NULL, NULL, 0);
  if (k < 0 || k >= c->nclasses) return 0;
  if (set) return set[k];
  /* A walk that met a Class value among the receiver's values offers the
     dispatch no instance set (pivs_call_set: a Class value is no instance),
     but it did bound the instances. An ivar set on a Class object is that
     object's own, in CRuby as here (the runtime keeps it on the class), and
     touches no instance layout: only the instance classes the walk recorded
     lay the slot out. Without this `k.instance_variable_set(:@warned, true)`
     in `[Kid, Base].each { |k| ... }` gave every class of the program an
     instance slot it never holds. */
  PivsFacts *f = c->pivs;
  int m = f->memo_at[(size_t)call * 4] - 1;
  if (m >= 0 && f->memo[m].walked) return f->memo[m].set[k];
  return 1;
}
/* The classes a set's Class-object members are or descend from, by class: is_descendant(v, k) for some member v
   is anc[k]. (Asked class by class for one receiver, the walk of the members' chains was the square of the class
   count per call: a runtime-named `method` over seven hundred classes spent most of its emit there.) */
static struct { const ClsSet *cs; unsigned gen; int nb, ncls, cap; unsigned char *anc; } g_cvr_anc;
static const unsigned char *cls_set_member_ancestors(Compiler *c, const ClsSet *cs, int nb) {
  if (g_cvr_anc.cs == cs && g_cvr_anc.gen == c->cls_pool_gen && g_cvr_anc.nb == nb && g_cvr_anc.ncls == c->nclasses)
    return g_cvr_anc.anc;
  if (g_cvr_anc.cap < c->nclasses) {
    g_cvr_anc.cap = c->nclasses;
    g_cvr_anc.anc = sp_xrealloc(g_cvr_anc.anc, (size_t)g_cvr_anc.cap);
  }
  memset(g_cvr_anc.anc, 0, (size_t)c->nclasses);
  for (int m = cls_set_next(cs, nb - 1); m >= 0; m = cls_set_next(cs, m)) {
    int v = m - nb;
    if (v < 0 || v >= nb || v >= c->nclasses) continue;
    g_cvr_anc.anc[v] = 1;
    /* (is_descendant: an unreferenced class is no descendant of another) */
    if (!c->classes[v].unreferenced)
      for (int x = c->classes[v].parent; x >= 0; x = c->classes[x].parent) g_cvr_anc.anc[x] = 1;
  }
  g_cvr_anc.cs = cs; g_cvr_anc.gen = c->cls_pool_gen; g_cvr_anc.nb = nb; g_cvr_anc.ncls = c->nclasses;
  return g_cvr_anc.anc;
}
/* A written call can further restrict the class facts by walking its
   receiver. A pattern supplies the class value directly (call < 0). */
static int cls_value_reaches_at(Compiler *c, int recv, int call, int k) {
  if (k < 0 || k >= c->nclasses) return 1;
  /* a method of Class, Module or the classes every class is an instance
     of answers for any class value, a builtin's included: `class Class;
     def greet` reached String.greet through a boxed receiver */
  const char *kn = c->classes[k].name;
  size_t kl = kn ? strlen(kn) : 0;
  if (kl > 8 && strcmp(kn + kl - 8, "__reopen") == 0) kl -= 8;   /* `class Class` reopened */
  if (kn && ((kl == 5 && !strncmp(kn, "Class", 5)) || (kl == 6 && !strncmp(kn, "Module", 6)) ||
             (kl == 6 && !strncmp(kn, "Object", 6)) || (kl == 11 && !strncmp(kn, "BasicObject", 11)) ||
             (kl == 6 && !strncmp(kn, "Kernel", 6))))
    return 1;
  /* the receiver's class set (cls_fact), where it is bounded: one the
     analysis narrowed holds no Class object of k or a class under it
     (`list.pluck(*keys) if list.is_a?(Relation)` on an untyped `list`
     holds a Relation, not Base, whose `self.pluck(col)` takes no splat,
     #10939) */
  const ClsSet *cs = recv >= 0 ? cls_fact_node(c, recv) : NULL;
  /* (a set holds class v's Class object as member v + cls_fact_ncls, the
     class count the facts were solved with: a class registered after them,
     the top level's pseudo-class made for a top-level ivar, would shift
     every member read by the current count -- `@k = K` at the top level
     read as an instance of Toplevel, and `@k.each { }` dropped K's arm,
     #12861) */
  if (cs && !cs->all && k < c->cls_fact_ncls && !cls_set_member_ancestors(c, cs, c->cls_fact_ncls)[k]) return 0;
  if (call < 0) return 1;
  const char *cvals = poly_recv_class_values(c, call);
  if (!cvals) return 1;
  /* a value of the class or of a class under it (which inherits it) */
  for (int v = 0; v < c->nclasses; v++)
    if (cvals[v] && (v == k || is_descendant(c, v, k))) return 1;
  return 0;
}
/* See analyze.h. */
int cls_value_reaches(Compiler *c, int recv, int k) {
  return cls_value_reaches_at(c, recv, -1, k);
}
/* See analyze.h. */
int poly_cls_value_reaches(Compiler *c, int call, int k) {
  return cls_value_reaches_at(c, nt_ref(c->nt, call, "receiver"), call, k);
}
/* See analyze.h. */
int poly_cls_arm_left_out(Compiler *c, int call, int k, int kmi) {
  if (k < 0 || k >= c->nclasses || kmi < 0 || kmi >= c->nscopes) return 0;
  Scope *ks = &c->scopes[kmi];
  if (cplan_boxed_capture_inherits(c, call, k, comp_scope_user_name(ks))) return 1;
  int own_module_cmethod = ks->is_cmethod && ks->class_id == k && !ks->origin_module_ci &&
                           !strstr(c->classes[k].name, "__reopen") && comp_class_is_module(c, &c->classes[k]);
  return own_module_cmethod && (!comp_class_may_be_value(c, k) || !cplan_target_reachable(c, call, kmi));
}
/* See analyze.h. */
int poly_recv_cls_method_owns(Compiler *c, int call, const char *name) {
  if (!poly_recv_class_values(c, call)) return 0;
  int n = 0;
  const PolyCand *cc = comp_cmethod_candidates(c, name, &n);
  for (int i = 0; i < n; i++)
    if (!is_builtin_reopen(c->classes[cc[i].cls].name) && poly_cls_value_reaches(c, call, cc[i].cls)) return 1;
  return 0;
}
const char *poly_recv_class_values(Compiler *c, int call) {
  if (call < 0 || call >= c->nt->count) return NULL;
  (void)pivs_call_set(c, call, NULL, NULL, 0);
  PivsFacts *f = c->pivs;
  int m = f->memo_at[(size_t)call * 4] - 1;
  return m >= 0 && f->memo[m].walked ? f->memo[m].cvals : NULL;
}
/* See analyze_internal.h. */
const int *poly_recv_classes(Compiler *c, int call, int *n) {
  const int *cls;
  return pivs_call_set(c, call, &cls, n, 0) ? cls : NULL;
}
/* See analyze.h. */
int poly_recv_may_be(Compiler *c, int call, int k) {
  if (is_builtin_reopen(c->classes[k].name)) return 1;   /* (a reopened builtin: its values are no tracked instances) */
  int nk = 0;
  const int *ks = poly_recv_classes(c, call, &nk);
  for (int j = 0; ks && j < nk; j++) if (ks[j] == k) return 1;
  return !ks;
}
/* See analyze.h. */
int poly_recv_defines(Compiler *c, int call, const char *name) {
  if (an_builtin_only_p()) return 0;   /* deriving the builtin-only answer (#3459) */
  if (cplan_core_method(c, call, CORE_OBJECT, name) >= 0) return 1;   /* every value is an Object */
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated || is_builtin_reopen(c->classes[k].name)) continue;
    if (!poly_recv_may_be(c, call, k)) continue;
    if (call_target(c, call, k, name, CT_METHODS, NULL) >= 0) return 1;
    /* an attr_reader is the class's own method too */
    MethodLookup ml = { .def_class = -1 };
    if (call_attr_target(c, call, k, name, 0, &ml)) return 1;
  }
  return 0;
}
/* See analyze.h. */
int call_reaches_program_method(Compiler *c, int call) {
  int recv = nt_ref(c->nt, call, "receiver");
  if (recv >= 0 && comp_ntype(c, recv) == TY_POLY) return poly_recv_defines(c, call, nt_str(c->nt, call, "name"));
  int tg[CPT_MAX];
  return cplan_targets(c, call, tg, CPT_MAX) != 0;
}
/* See analyze.h. */
int poly_recv_builtin(Compiler *c, int call) {
  if (!pivs_call_set(c, call, NULL, NULL, 0)) return 1;
  PivsFacts *f = c->pivs;
  return f->memo[f->memo_at[(size_t)call * 4] - 1].builtin;
}
/* See analyze.h. */
int pivs_value_classes(Compiler *c, int v, int elems, char *set) {
  PivsFacts *f = pivs_ready(c);
  if (v < 0 || v >= f->memo_count) return 0;
  f->hash_mode = 0; f->active = -1; f->query++;
  f->init_args = 1;
  int ok = elems ? pivs_elems(c, v, set, 0) : pivs_value(c, v, set, 0);
  f->init_args = 0;
  return ok;
}
/* See analyze.h. The ivar read walk's own conditions (pivs_branches): no
   attribute writer, no Symbol-keyed hash index to reach it by name. */
int pivs_ivar_classes(Compiler *c, int cid, const char *ivn, char *set) {
  PivsFacts *f = pivs_ready(c);
  if (cid < 0 || cid >= c->nclasses || !ivn || ivn[0] != '@') return 0;
  if (pivs_ix_first(c, PX_SYMBOL, ivn) >= 0) return 0;
  if (comp_is_writer(&c->classes[cid], ivn + 1) || comp_is_sg_writer(&c->classes[cid], ivn + 1)) return 0;
  f->hash_mode = 0; f->active = -1; f->query++;
  f->init_args = 1;
  int ok = pivs_var_stores(c, NK_InstanceVariableReadNode, ivn, cid, set, 0);
  f->init_args = 0;
  return ok;
}
static void nil_write_note(NilWrites *w, int cls, const char *nm) {
  if (cls < 0 || !nm) return;
  if (w->n == w->cap) {
    w->cap = w->cap ? w->cap * 2 : 16;
    w->cls = sp_xrealloc(w->cls, sizeof(int) * w->cap);
    w->nm = sp_xrealloc(w->nm, sizeof(const char *) * w->cap);
  }
  w->cls[w->n] = cls; w->nm[w->n] = nm; w->n++;
}

/* Box each noted slot whose type has no nil of its own, in its class and in
   every ancestor carrying the same ivar: the layouts stay cast-compatible, and
   an inherited method reads the slot a subclass wrote nil into (the child
   side follows through infer_inherited_ivars). */
static int nil_writes_apply(Compiler *c, NilWrites *w) {
  int changed = 0;
  for (int k = 0; k < w->n; k++) {
    for (int a = w->cls[k]; a >= 0 && a < c->nclasses; a = c->classes[a].parent) {
      ClassInfo *ci = &c->classes[a];
      int iv = comp_ivar_index(ci, w->nm[k]);
      if (iv < 0 || class_ivar_pinned(ci, w->nm[k]) || ci->ivar_int_table[iv]) continue;
      /* (a class-level slot only nil was written to has no type of its own:
         boxed; an instance's keeps its typed nil, read as one at the site) */
      TyKind t = ci->ivar_types[iv] == TY_UNKNOWN && (ci->ivar_side[iv] & IVS_CLASS) ? TY_POLY : nil_write_type(ci->ivar_types[iv]);
      if (t == ci->ivar_types[iv]) continue;
      ivar_set_type(ci, iv, t);
      changed = 1;
    }
  }
  free(w->cls); free(w->nm);
  return changed;
}

/* The ivar writes a fresh instance runs before any other method: those in an
   `initialize` and in the methods it calls on self, as (class, name) pairs. A
   write of a bare nil leaves the slot nil, so it does not count. */
static int ctor_scopes_write(Compiler *c, NilWrites *out) {
  const NodeTable *nt = c->nt;
  unsigned char *ctor = sp_xcalloc((size_t)(c->nscopes ? c->nscopes : 1), 1);
  for (int si = 0; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s->class_id >= 0 && !s->is_cmethod && s->name && sp_streq(s->name, "initialize")) ctor[si] = 1;
  }
  for (int grew = 1; grew; ) {
    grew = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      Scope *s = comp_scope_of(c, id);
      if (!s || !ctor[s - c->scopes]) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) continue;
      const char *nm = nt_str(nt, id, "name");
      int mi = nm ? call_target(c, id, s->class_id, nm, 0, NULL) : -1;
      if (mi < 0 || ctor[mi] || c->scopes[mi].is_cmethod) continue;
      ctor[mi] = 1; grew = 1;
    }
  }
  static const NodeKind kinds[] = {
    NK_InstanceVariableWriteNode, NK_InstanceVariableOperatorWriteNode,
    NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode,
    NK_InstanceVariableTargetNode,
  };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
    NT_FOREACH_KIND(nt, kinds[k], id) {
      Scope *s = comp_scope_of(c, id);
      if (!s || !ctor[s - c->scopes]) continue;
      if (kinds[k] == NK_InstanceVariableWriteNode) {
        int v = nt_ref(nt, id, "value");
        if (v >= 0 && (nt_kind(nt, v) == NK_NilNode || comp_nil_chain_bottom(nt, v) >= 0)) continue;
      }
      nil_write_note(out, s->class_id, nt_str(nt, id, "name"));
    }
  }
  free(ctor);
  return out->n;
}

/* An ivar no constructor writes is nil on a fresh instance until some method
   assigns it: an implicit nil write, which boxes a slot with no nil of its own
   the way an explicit one does. Without it a Symbol, bool or Class slot read
   before its first write answered its C zero -- `@v.nil?` false, `p @v`
   false. Only classes something constructs are asked, so an abstract base
   whose subclasses' constructors assign the slot keeps it unboxed. An
   object `allocate` makes runs no constructor: one it may make with the
   slot unset (allocated_without) reads nil there too. */
static void implicit_nil_writes_note(Compiler *c, NilWrites *w) {
  NilWrites seeded = {0};
  int built = 0;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_struct) continue;
    for (int iv = 0; iv < ci->nivars; iv++) {
      if (nil_write_type(ci->ivar_types[iv]) == ci->ivar_types[iv]) continue;
      if (!ci->ctor_reachable) {
        if (allocated_without(c, k, ci->ivars[iv])) nil_write_note(w, k, ci->ivars[iv]);
        continue;
      }
      if (!built) { ctor_scopes_write(c, &seeded); built = 1; }
      int found = 0;
      for (int a = k; a >= 0 && a < c->nclasses && !found; a = c->classes[a].parent)
        for (int j = 0; j < seeded.n && !found; j++)
          found = seeded.cls[j] == a && sp_streq(seeded.nm[j], ci->ivars[iv]);
      if (!found || allocated_without(c, k, ci->ivars[iv])) nil_write_note(w, k, ci->ivars[iv]);
    }
  }
  free(seeded.cls); free(seeded.nm);
  /* A class-level ivar -- a class method's own `@x`, a module_function's --
     has no constructor at all: its static is nil until a write. One a class
     method reads is nil there, unless the class body writes it first. */
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_InstanceVariableReadNode, id) {
    Scope *s = comp_scope_of(c, id);
    const char *nm = nt_str(nt, id, "name");
    if (!s || !s->is_cmethod || s->class_id < 0 || !nm) continue;
    ClassInfo *ci = &c->classes[s->class_id];
    int iv = comp_ivar_index(ci, nm);
    if (iv < 0 || nil_write_type(ci->ivar_types[iv]) == ci->ivar_types[iv]) continue;
    int seeded_body = 0;
    NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, wn) {
      Scope *ws = comp_scope_of(c, wn);
      if (ws && ws->class_id < 0 && c->node_cbody[wn] == s->class_id &&
          sp_streq(nt_str(nt, wn, "name"), nm)) { seeded_body = 1; break; }
    }
    if (!seeded_body) nil_write_note(w, s->class_id, nm);
  }
}


static int sg_writer_class(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  NodeKind rk = nt_kind(nt, recv);
  if (nt_is_const_ref_kind(rk)) {
    const char *cn = nt_str(nt, recv, "name");
    return cn ? const_node_class_index(c, recv) : -1;
  }
  if (rk == NK_SelfNode) {
    Scope *s = comp_scope_of(c, id);
    if (s->is_cmethod) return s->class_id;
    return s->class_id < 0 ? c->node_cbody[id] : -1;
  }
  const char *rn = rk == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
  if (rn && sp_streq(rn, "class") && nt_ref(nt, recv, "arguments") < 0) {
    int robj = nt_ref(nt, recv, "receiver");
    TyKind ot = robj >= 0 ? infer_type(c, robj) : TY_UNKNOWN;
    if (ty_is_object(ot) && !class_has_subclass(c, ty_object_class(ot))) return ty_object_class(ot);
  }
  return -1;
}

/* Unify an ivar slot's type with a written value's, keeping a slot that only
   ever holds an Array an ARRAY.

   ty_unify answers the plain poly SCALAR for two array kinds. That boxes the
   slot and sends every push through sp_poly_shl, where a foreign element was
   silently coerced to the typed array's own kind (`[0, 0]` for a pushed
   "one", #4196). When either side is already the boxed ARRAY the answer is
   the boxed ARRAY: both sides are Arrays, so nothing is lost by saying so.

   Two TYPED kinds still box. Their readers were typed from the writes, and
   the box is what keeps them consistent.

   Either operand may be the boxed one. The slot is the typed array and the
   value the boxed one whenever the #5499 re-narrow has reset the slot: its
   pushes re-fold to `int_array` before the pushed value re-settles, and the
   next write of a boxed array then met it (#5521). */
static TyKind ivar_merge_with_write(TyKind slot, TyKind vt) {
  TyKind m = ty_unify(slot, vt);
  if (m == TY_POLY && ty_is_array(slot) && ty_is_array(vt) &&
      (slot == TY_POLY_ARRAY || vt == TY_POLY_ARRAY))
    return TY_POLY_ARRAY;
  return m;
}

static int infer_ivar_set_call(Compiler *c, int id, NilWrites *writes) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  /* instance_variable_set(:@lit, v): CRuby creates the ivar on the spot,
     so register a slot for a brand-new literal name in the receiver's
     class layout (like an `@lit = v` write would), pinning the value's
     type. Without this the write has no field to lower to (#3059). */
  {
    const char *ivsn = nt_str(nt, id, "name");
    if (ivsn && sp_streq(ivsn, "instance_variable_set")) {
      int sargs = nt_ref(nt, id, "arguments"); int san = 0;
      const int *sav = sargs >= 0 ? nt_arr(nt, sargs, "arguments", &san) : NULL;
      NodeKind a0k = (san == 2 && sav) ? nt_kind(nt, sav[0]) : NK_NONE;
      const char *sym = NULL;
      if (a0k == NK_SymbolNode) sym = nt_str(nt, sav[0], "value");
      else if (a0k == NK_StringNode) sym = nt_str(nt, sav[0], "content");
      if (sym && sym[0] == '@') {
        int ivrecv = nt_ref(nt, id, "receiver");
        Scope *owner = comp_scope_of(c, id);
        if (owner && !owner->is_cmethod && owner->class_id >= 0 &&
            is_object_root(c->classes[owner->class_id].name) &&
            (ivrecv < 0 || nt_kind(nt, ivrecv) == NK_SelfNode)) {
          /* Only a reachable boxed-self setter needs the builtin map. */
          if (!owner->reachable) return 0;
          if (!c->bivar_table) { c->bivar_table = 1; changed = 1; }
        }
        int tcid = -1, tside = IVS_INST;
        /* on self: the object an ivar written here would be
           (holder_ivar_side), the class itself in a class method or a
           class body */
        if (ivrecv < 0 || (nt_kind(nt, ivrecv) == NK_SelfNode && comp_ntype(c, ivrecv) != TY_POLY)) {
          if (!ie_pending_node(c, id)) tside = holder_ivar_side(c, id, &tcid);
        }
        else {
          TyKind rt = comp_ntype(c, ivrecv);
          if (ty_is_object(rt)) tcid = ty_object_class(rt);
          /* an exception may be any of the program's exception classes,
             whose ivars live in its layout: each takes the slot, so the
             write (keyed by the runtime class) has a field to land in */
          else if (rt == TY_EXCEPTION && !exc_class_defines(c, id, "instance_variable_set")) {
            TyKind evt = infer_type(c, sav[1]);
            for (int k = 0; k < c->nclasses; k++) {
              if (!class_is_exc_subclass(c, k)) continue;
              ClassInfo *ek = &c->classes[k];
              int old_en = ek->nivars;
              int eiv = comp_ivar_intern(ek, sym, IVS_INST);
              if (ek->nivars != old_en) changed = 1;
              if (evt == TY_NIL) nil_write_note(writes, k, sym);
              else if (!class_ivar_pinned(ek, sym)) {
                TyKind em = ivar_merge_with_write(ek->ivar_types[eiv], evt);
                if (em != ek->ivar_types[eiv]) { ivar_set_type(ek, eiv, em); changed = 1; }
              }
            }
          }
          /* a class value may be any class whose class object has the
             slot: the value's type reaches each (emit_class_ivar_arm
             writes it); one without the slot keeps it in the runtime's map */
          else if (rt == TY_CLASS) {
            TyKind cvt = infer_type(c, sav[1]);
            for (int k = 0; k < c->nclasses; k++) {
              ClassInfo *ck = &c->classes[k];
              int civ = comp_class_ivar_index(ck, sym);
              if (civ < 0 || class_ivar_pinned(ck, sym)) continue;
              TyKind cm = ivar_merge_with_write(ck->ivar_types[civ], cvt);
              if (cm != ck->ivar_types[civ]) { ivar_set_type(ck, civ, cm); changed = 1; }
            }
          }
          /* a poly receiver may be any class that has the slot: the
             value's type reaches each of them (the dispatch writes it) */
          else if (rt == TY_POLY) {
            TyKind pvt = infer_type(c, sav[1]);
            for (int k = 0; k < c->nclasses; k++) {
              ClassInfo *pk = &c->classes[k];
              /* a native class has no slot: a write rewritten from an instance_exec literal's `@x` goes in the
                 object's table, as a computed write's does, and the class is marked for the reads of the table */
              if (pk->is_native_class && nt_int(nt, id, "ie_ivar", 0) && poly_ivar_set_reaches(c, id, k) &&
                  !pk->computed_ivar_set) {
                pk->computed_ivar_set = 1;
                changed = 1;
              }
              if (!poly_ivar_set_class(c, k)) continue;
              /* a class the receiver cannot be keeps its layout; one
                 that already has the slot still takes the value's type,
                 which the dispatch writes */
              int piv;
              if (poly_ivar_set_reaches(c, id, k)) {
                int old_pn = pk->nivars;
                piv = comp_ivar_intern(pk, sym, IVS_INST);
                if (pk->nivars != old_pn) changed = 1;
              }
              else piv = comp_ivar_index(pk, sym);
              /* a Struct member is no ivar (#2849): an ivar of its name goes
                 in the object's table, as a computed write's does */
              if (piv >= 0 && pk->is_struct && piv < pk->nmembers) {
                if (poly_ivar_set_reaches(c, id, k) && struct_ivar_table_under(c, k)) changed = 1;
                continue;
              }
              if (piv < 0) continue;
              if (pvt == TY_NIL) nil_write_note(writes, k, sym);
              else if (!class_ivar_pinned(pk, sym)) {
                TyKind pm = ivar_merge_with_write(pk->ivar_types[piv], pvt);
                if (pm != pk->ivar_types[piv]) { ivar_set_type(pk, piv, pm); changed = 1; }
              }
            }
          }
        }
        /* a Data instance is frozen: the write raises, and lays nothing out */
        if (tcid >= 0 && tcid < c->nclasses && c->classes[tcid].is_data) tcid = -1;
        /* an ivar of a Struct member's name: the object's table, as above */
        if (tcid >= 0 && tcid < c->nclasses && tside == IVS_INST && c->classes[tcid].is_struct) {
          ClassInfo *sk = &c->classes[tcid];
          int miv = comp_inst_ivar_index(sk, sym);
          if (miv >= 0 && miv < sk->nmembers) {
            if (struct_ivar_table_under(c, tcid)) changed = 1;
            tcid = -1;
          }
        }
        if (tcid >= 0 && tcid < c->nclasses) {
          ClassInfo *ci = &c->classes[tcid];
          int old_ni = ci->nivars;
          int iv = comp_ivar_intern(ci, sym, tside);
          if (ci->nivars != old_ni) changed = 1;
          TyKind vt = infer_type(c, sav[1]);
          if (vt == TY_NIL) nil_write_note(writes, tcid, sym);
          else if (!class_ivar_pinned(ci, sym)) {
            TyKind merged = ivar_merge_with_write(ci->ivar_types[iv], vt);
            if (merged != ci->ivar_types[iv]) { ivar_set_type(ci, iv, merged); changed = 1; }
          }
        }
      }
      /* A computed name (#8219) can write any field of the receiver's
         classes when it runs: the value's type joins every ivar each such
         class declares, so a field written only with values of its own type
         stays typed and one that may take another widens to a box. The
         classes are marked, for the by-name store and the reflection over
         the object-keyed table, where a name no class declares lives. */
      else if (san == 2 && sav && !nt_is_str_or_sym_kind(a0k)) {
        int ivrecv = nt_ref(nt, id, "receiver");
        TyKind rt = ivrecv >= 0 ? comp_ntype(c, ivrecv) : TY_UNKNOWN;
        int explicit_self = ivrecv >= 0 && nt_kind(nt, ivrecv) == NK_SelfNode;
        int scid = -1, jside = IVS_INST;
        if ((ivrecv < 0 || explicit_self) && !ie_pending_node(c, id))
          jside = holder_ivar_side(c, id, &scid);
        /* A boxed self can reach main's static slots only when the call
           plan identifies it as main, including in rebound blocks. */
        int main_self = scid >= 0 && scid == c->toplevel_class &&
                        jside == IVS_CLASS && cplan_runs_on_main(c, id);
        int self_recv = ivrecv < 0 || (explicit_self && (rt != TY_POLY || main_self));
        if (!self_recv) jside = IVS_INST;
        TyKind vt = infer_type(c, sav[1]);
        int any = 0;
        for (int k = 0; k < c->nclasses; k++) {
          int hit;
          /* an instance of the class or of a class under it: an inherited
             method's write reaches the fields a subclass declares */
          if (self_recv) hit = k == scid || (jside == IVS_INST && ivar_name_sub_reach(c, k, scid));
          else if (ty_is_object(rt)) hit = k == ty_object_class(rt) || ivar_name_sub_reach(c, k, ty_object_class(rt));
          else if (rt == TY_EXCEPTION) hit = !exc_class_defines(c, id, "instance_variable_set") && class_is_exc_subclass(c, k);
          else if (rt == TY_POLY) hit = poly_ivar_set_class(c, k) && poly_ivar_set_reaches(c, id, k);
          else hit = 0;
          if (!hit || k >= c->nclasses) continue;
          ClassInfo *ck = &c->classes[k];
          if (ck->is_data || comp_name_responder(c, k, "instance_variable_set", 0) >= 0) continue;
          any = 1;
          if (!ck->computed_ivar_set) { ck->computed_ivar_set = 1; changed = 1; }
          for (int iv = ck->is_struct ? ck->nmembers : 0; iv < ck->nivars; iv++) {
            const char *fn = ck->ivars[iv];
            if (!fn || fn[0] != '@' || !comp_ivar_on(ck, iv, jside)) continue;
            if (vt == TY_NIL) nil_write_note(writes, k, fn);
            else if (!class_ivar_pinned(ck, fn)) {
              TyKind merged = ivar_merge_with_write(ck->ivar_types[iv], vt);
              if (merged != ck->ivar_types[iv]) { ivar_set_type(ck, iv, merged); changed = 1; }
            }
          }
        }
        /* a class value (a boxed receiver the walk bounds to some, or a
           typed one): the class-level ivars of the classes it can hold take
           the value's type, so a read of the slot, by name or computed, sees
           a write of another type (emit_class_ivar_computed_set stores it
           there). Where the walk bounds no class value, the receiver holds
           none. */
        const char *cvals = !self_recv && (rt == TY_POLY || rt == TY_CLASS) ? poly_recv_class_values(c, id) : NULL;
        for (int k = 0; cvals && k < c->nclasses; k++) {
          if (!cvals[k]) continue;
          ClassInfo *ck = &c->classes[k];
          any = 1;
          for (int iv = 0; iv < ck->nivars; iv++) {
            const char *fn = ck->ivars[iv];
            if (!fn || fn[0] != '@' || !comp_ivar_on(ck, iv, IVS_CLASS)) continue;
            if (vt == TY_NIL) nil_write_note(writes, k, fn);
            else if (!class_ivar_pinned(ck, fn)) {
              TyKind merged = ivar_merge_with_write(ck->ivar_types[iv], vt);
              if (merged != ck->ivar_types[iv]) { ivar_set_type(ck, iv, merged); changed = 1; }
            }
          }
        }
        if (any && !c->bivar_table) { c->bivar_table = 1; changed = 1; }
      }
      return changed;
    }
  }
  return changed;
}

/* See analyze_internal.h. */
int struct_aset_receiver(Compiler *c, int id, int *cls) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments"), an = 0;
  *cls = -1;
  if (args >= 0) nt_arr(nt, args, "arguments", &an);
  if (recv < 0 || an != 2 || nt_ref(nt, id, "block") >= 0 || !nt_name_is(nt, id, SYM_ASET)) return 0;
  TyKind rt = infer_type(c, recv);
  if (ty_is_object(rt)) { *cls = ty_object_class(rt); return 1; }
  return rt == TY_POLY ? 2 : 0;
}
/* Is class k's `[]=` the Struct's own: a Struct, not a Data, with no `[]=`
   of the program's (cplan_struct_aset's)? */
/* Does class k's own `[]=` hand its key and value, unchanged, to a super
   (`super` or `super(k, v)`), which stores them as the Struct's does? */
static int struct_aset_forwards_super(Compiler *c, int k) {
  const NodeTable *nt = c->nt;
  int mi = call_target(c, -1, k, "[]=", CT_METHODS, NULL);
  if (mi < 0 || mi >= c->nscopes || c->scopes[mi].class_id != k) return 0;
  Scope *ms = &c->scopes[mi];
  if (ms->body < 0 || ms->nparams != 2 || ms->rest_idx >= 0 || !ms->pnames[0] || !ms->pnames[1]) return 0;
  int n = 0, root = ms->body, sup = 0, ok = 1;
  int *ids = nt_subtree_ids((NodeTable *)nt, &root, 1, &n);
  for (int q = 0; q < n && ok; q++) {
    int id = ids[q];
    NodeKind kk = nt_kind(nt, id);
    if (kk == NK_LocalVariableWriteNode || kk == NK_LocalVariableOperatorWriteNode ||
        kk == NK_LocalVariableOrWriteNode || kk == NK_LocalVariableAndWriteNode || kk == NK_LocalVariableTargetNode) {
      const char *ln = nt_str(nt, id, "name");
      if (ln && (sp_streq(ln, ms->pnames[0]) || sp_streq(ln, ms->pnames[1]))) ok = 0;
    }
    else if (kk == NK_ForwardingSuperNode) sup = nt_ref(nt, id, "block") < 0 ? 1 : (ok = 0);
    else if (kk == NK_SuperNode) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      if (nt_ref(nt, id, "block") >= 0 || an != 2) { ok = 0; continue; }
      for (int j = 0; j < 2 && ok; j++)
        if (nt_kind(nt, av[j]) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, av[j], "name"), ms->pnames[j])) ok = 0;
      sup = 1;
    }
  }
  free(ids);
  return ok && sup;
}
static int struct_aset_class(Compiler *c, int k) {
  ClassInfo *ci = &c->classes[k];
  return ci->is_struct && !ci->is_data && !ci->is_native_class && ci->nmembers > 0 &&
         !call_answers(c, -1, k, "[]=", 0, NULL);
}
/* ... or one whose own `[]=` forwards to it: the members such a store
   types (the call itself runs the class's method) */
static int struct_aset_types_class(Compiler *c, int k) {
  ClassInfo *ci = &c->classes[k];
  return struct_aset_class(c, k) ||
         (ci->is_struct && !ci->is_data && !ci->is_native_class && ci->nmembers > 0 && struct_aset_forwards_super(c, k));
}
/* See analyze_internal.h. */
int struct_aset_may_reach(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv < 0) return 0;
  TyKind rt = infer_type(c, recv);
  if (ty_is_object(rt)) return struct_aset_class(c, ty_object_class(rt));
  if (rt != TY_POLY) return 0;
  int n = 0;
  const int *ks = poly_recv_classes(c, id, &n);
  for (int i = 0; i < (ks ? n : c->nclasses); i++)
    if (struct_aset_class(c, ks ? ks[i] : i)) return 1;
  return 0;
}
int struct_aset_members(Compiler *c, int id, int k, int *lo, int *hi) {
  const NodeTable *nt = c->nt;
  ClassInfo *ci = &c->classes[k];
  if (!struct_aset_types_class(c, k)) return 0;
  int an; const int *av = nt_call_args(nt, id, &an);
  NodeKind kk = nt_kind(nt, av[0]);
  if (kk == NK_SymbolNode || kk == NK_StringNode || kk == NK_IntegerNode) {
    *lo = struct_member_idx(c, ci, av[0]);
    *hi = *lo + 1;
    return *lo >= 0;
  }
  *lo = 0; *hi = ci->nmembers;
  return ci->nmembers > 0;
}

/* infer_ivar_types' facts for the Struct `[]=` stores of one sweep, built on
   the first: the Structs, and the member types they have, so a store that
   types none of them is passed over without asking which classes its box
   can hold. */
typedef struct { int built; TyKind *mty; int nmty, cmty; int *structs, ns; } StructAsetIx;
static void struct_aset_ix_build(Compiler *c, StructAsetIx *x) {
  x->built = 1;
  x->structs = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses > 0 ? c->nclasses : 1));
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (!ci->is_struct || ci->is_data) continue;
    x->structs[x->ns++] = k;
    for (int m = 0; m < ci->nmembers; m++) {
      int seen = 0;
      for (int i = 0; i < x->nmty && !seen; i++) seen = x->mty[i] == ci->ivar_types[m];
      if (seen) continue;
      SP_VEC_ENSURE(x->mty, x->cmty, x->nmty + 1, 16);
      x->mty[x->nmty++] = ci->ivar_types[m];
    }
  }
}

/* `o[k] = v` on a Struct: the member k names takes v, as `o.x = v` types it.
   A literal member name or offset on a receiver typed as the Struct was
   rewritten to the member's writer, which the attribute-writer merge below
   types; the other shapes came here untyped, and the store unboxed v as the
   member's construction type (an Integer read as a String pointer, a String's
   address printed as the Integer): a key no literal names, which may be any
   member, and a boxed receiver, which may be any Struct its box can hold
   (poly_recv_classes), or any Struct at all when the analysis cannot tell.
   A String member is not typed by these stores (see below). A String held
   as a handle is stored as the
   handle (share_struct_aset_handles): a member of another type is boxed to
   hold it. */
static int infer_struct_aset_call(Compiler *c, int id, NilWrites *writes, StructAsetIx *x) {
  const NodeTable *nt = c->nt;
  int one, how = struct_aset_receiver(c, id, &one);
  if (!how) return 0;
  /* a store in a method no call can reach never runs: it types nothing
     (csv's Row#[]=, kept by a `[]=` on a Hash literal in Row#to_h, typed the
     members of every Struct of a program that parses, #10489) */
  { Scope *ms = comp_scope_of(c, id);
    if (ms && ms->def_node >= 0 && ms->name && !ms->reachable) return 0; }
  int v = nt_arr(nt, nt_ref(nt, id, "arguments"), "arguments", NULL)[1];
  TyKind vt = infer_type(c, v);
  if (vt == TY_UNKNOWN) return 0;
  const int *ks = &one;
  int nk = 1, unknown = 0;
  if (how == 2) {
    /* a store that would type no member asks nothing more */
    if (!x->built) struct_aset_ix_build(c, x);
    int any = 0;
    for (int i = 0; i < x->nmty && !any; i++)
      any = vt == TY_NIL || ty_unify(x->mty[i], empty_container_write(c, v, vt, x->mty[i])) != x->mty[i];
    if (!any) return 0;
    /* a box whose classes are unknown may be any Struct */
    if (!(ks = poly_recv_classes(c, id, &nk))) { ks = x->structs; nk = x->ns; unknown = 1; }
  }
  int changed = 0;
  int recv = nt_ref(nt, id, "receiver");
  const ClsSet *cs = how == 2 ? cls_fact_node(c, recv) : NULL;
  for (int i = 0; i < nk; i++) {
    int k = ks[i], lo, hi;
    /* a Struct the class facts keep out of the box (`scopes.last[k] = v`
       on a Hash read out of an Array) is not stored into (#10016) */
    if (how == 2 && cls_fact_excludes(c, recv, k)) continue;
    /* When the class facts bound the box and explicitly place Struct k in it,
       this store can genuinely reach k even if poly_recv_classes could not
       trace the receiver (e.g. through instance_variable_get). */
    int unk = unknown && !(cs && !cs->all && cls_fact_bounded(c, k) && k < c->cls_fact_ncls && cls_set_has(cs, k));
    if (!struct_aset_members(c, id, k, &lo, &hi)) continue;
    ClassInfo *ci = &c->classes[k];
    for (int m = lo; m < hi; m++) {
      if (class_ivar_pinned(ci, ci->ivars[m])) continue;
      /* A boxed String member would hold a copy if not stored as a handle,
         losing the changes the
         String's other names make (`S.new(s)` beside `s << x`, `m.x << y`),
         and none of these stores is proven to reach it: a box may hold
         another value, a key no literal names another member, and either
         may never run. So a String member keeps its type there: a value
         that does not fit it is refused where the store runs, a TypeError
         (emit_struct_member_value). Under the flag a boxed member the rule
         shares holds each String stored into it as its handle
         (share_lift_poly_ivar_stores), so it boxes. Any other member
         carries no identity a box loses, so it takes what the store may
         put there. */
      TyKind mt = ci->ivar_types[m];
      /* Through a box the analysis cannot bound, the store may be no
         Struct's at all (an Array's, a Hash's): it types only a member of
         an immediate kind, which a box holds as it is, or under the flag a
         String one, whose box holds the handle; the reads of a member
         holding a container keep their type. */
      if (unk && mt != TY_INT && mt != TY_FLOAT && mt != TY_BOOL && mt != TY_SYMBOL && mt != TY_NIL &&
          !((ty_is_string(mt)))) continue;
      /* ...and with a value of such a kind: a nil member took an object's
         type from a store that may be no Struct's (`@vars[name] =
         VarInfo.new` on a Hash), and the writes of a String the member
         really holds then found no arm for its class (#10346) */
      if (unk && vt != TY_INT && vt != TY_FLOAT && vt != TY_BOOL && vt != TY_SYMBOL && vt != TY_NIL &&
          vt != TY_STRING && vt != TY_POLY) continue;
      if (vt == TY_NIL) { nil_write_note(writes, k, ci->ivars[m]); continue; }
      TyKind merged = ty_unify(ci->ivar_types[m], empty_container_write(c, v, vt, ci->ivar_types[m]));
      /* When poly_recv_classes did not bound the box (only class facts placed k
         in it), never specialize a nil/uninitialized member to one concrete
         type from a store that might also target a Hash; widen to TY_POLY. */
      if (unknown && (mt == TY_NIL || mt == TY_UNKNOWN) && merged != TY_NIL && merged != TY_UNKNOWN)
        merged = TY_POLY;
      if (merged != ci->ivar_types[m]) { ivar_set_type(ci, m, merged); changed = 1; }
    }
  }
  return changed;
}

/* A replace through another box keeps its run-time conversion into the
   typed original; through a reopened Hash's self it widens the callers'
   Hashes, as transform_keys! there is `replace(transform_keys { })`. */
static int replace_off_self(const NodeTable *nt, int id, int recv) {
  const char *nm = nt_str(nt, id, "name");
  return nm && sp_streq(nm, "replace") && nt_kind(nt, recv) != NK_SelfNode;
}
/* A store through a bounded box types the original Hashes, so every alias
   observes the store. An unbounded answer changes no Hash. The store
   decides from settled types: until the re-narrow it is only noted as held
   (pivs_settle_hash_stores). A merge! or update of typed Hashes, without a
   block, stores the keys and values of each Hash the same way. */
static int infer_hash_aset_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver"), a = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &ac) : NULL;
  if (recv < 0 || infer_type(c, recv) != TY_POLY) return 0;
  if (replace_off_self(nt, id, recv)) return 0;
  /* (replace splices the other Hash's keys and values in, as a merge! does:
     transform_keys! is `replace(transform_keys { })`) */
  const char *anm = nt_str(nt, id, "name");
  int merge = is_hash_merge_bang(anm) || (anm && sp_streq(anm, "replace")), known = 0;
  if (merge) {
    if (ac < 1 || nt_ref(nt, id, "block") >= 0) return 0;
    for (int i = 0; i < ac; i++) {
      TyKind t = infer_type(c, av[i]);
      if (!ty_is_hash(t)) return 0;
      known |= ty_hash_key(t) != TY_UNKNOWN && ty_hash_val(t) != TY_UNKNOWN;
    }
  }
  else {
    if (ac != 2) return 0;
    known = infer_type(c, av[0]) != TY_UNKNOWN && infer_type(c, av[1]) != TY_UNKNOWN;
  }
  if (!known) return 0;
  PivsFacts *f = pivs_facts(c);
  if (!f->stores_settled) { f->stores_held = 1; return 0; }
  if (!pivs_call_set(c, id, NULL, NULL, 1)) return 0;
  int m = f->memo_at[(size_t)id * 4 + 1] - 1, changed = 0;
  for (int j = 0; j < (merge ? ac : 1); j++) {
    TyKind t = merge ? infer_type(c, av[j]) : TY_UNKNOWN;
    TyKind hk = merge ? ty_hash_key(t) : infer_type(c, av[0]);
    TyKind hv = merge ? ty_hash_val(t) : infer_type(c, av[1]);
    if (hk == TY_UNKNOWN || hv == TY_UNKNOWN) continue;
    for (int i = 0; i < f->memo[m].nhash; i++) changed |= widen_hash_arg_for_store(c, f->memo[m].hash[i], hk, hv);
  }
  f->stores_widened += changed;
  return changed;
}

/* From the re-narrow on, Hash stores through a box decide (above), and so
   do an Array parameter's (pivs_hold_box_store). 1 when one was held back
   until then. */
int pivs_settle_hash_stores(Compiler *c) {
  PivsFacts *f = pivs_facts(c);
  f->stores_settled = 1;
  return f->stores_held;
}
/* How many times such a store has widened a Hash: two counts differ when
   the stores between them widened one. */
int pivs_hash_stores_widened(Compiler *c) {
  return c->pivs ? c->pivs->stores_widened : 0;
}
/* A boxed value stored through a typed Array parameter waits for the
   re-narrow the same way (infer_write_container_usage): 1 while the stores
   are held, the store then counted as one held back. */
int pivs_hold_box_store(Compiler *c) {
  PivsFacts *f = pivs_facts(c);
  if (f->stores_settled) return 0;
  f->stores_held = 1; f->arr_stores_held = 1;
  return 1;
}
/* such a store widened its parameter */
void pivs_box_store_widened(Compiler *c) { pivs_facts(c)->arr_stores_widened++; }
/* How many times a store through a box has widened a Hash or an Array
   parameter: the re-narrow runs once more while it moves. */
int pivs_box_stores_widened(Compiler *c) {
  return c->pivs ? c->pivs->stores_widened + c->pivs->arr_stores_widened : 0;
}
/* ... of which an Array parameter's */
int pivs_arr_stores_widened(Compiler *c) { return c->pivs ? c->pivs->arr_stores_widened : 0; }
/* 1 when an Array parameter's store waited for the re-narrow, which is
   still to decide it (pivs_settle_hash_stores) */
int pivs_arr_stores_pending(Compiler *c) { return c->pivs && c->pivs->arr_stores_held && !c->pivs->stores_settled; }
/** @brief Infer ivar types, including writes through uniquely resolved boxed attr-writer families. */
int infer_ivar_types(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  NilWrites nilw = {0};
  StructAsetIx aset = {0};
  if (c->pivs) c->pivs->sweep++;
  /* a subclass of an Array, a Hash or a builtin exception that keeps some
     ivars in the object-keyed map, as its builtin's reopening does
     (desugar_builtin_ivars' biv_shared): its instances' names live in the
     map as a computed set's do */
  for (int k = 0; k < c->nclasses; k++) {
    int dn = c->classes[k].def_node;
    if (dn >= 0 && nt_pass_flag(nt, dn, NT_PF_BIV_SHARED) && !c->classes[k].computed_ivar_set) {
      c->classes[k].computed_ivar_set = 1;
      changed = 1;
    }
  }
  static struct {
    const NodeTable *nt;
    NtStamp st;
    int count;
    unsigned long edits;
    int *ids;
    int n, cap;
  } iiv_cache;
  if (iiv_cache.nt != nt || !nt_stamp_holds(nt, iiv_cache.st, 0) ||
      nt->count < iiv_cache.count ||
      (nt->edits - iiv_cache.edits) != 2u * (unsigned)(nt->count - iiv_cache.count)) {
    iiv_cache.n = 0;
    for (int id = 0; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      int keep = (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableTargetNode ||
                  k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode ||
                  k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
                  nt_is_super_kind(k));
      if (!keep && k == NK_CallNode) {
        const char *cn = nt_str(nt, id, "name");
        if (cn) {
          char sb[256];
          keep = sp_streq(cn, "instance_variable_set") || is_store_alias(cn) ||
                 is_hash_merge_bang(cn) || sp_streq(cn, "replace") ||
                 (nt_ref(nt, id, "receiver") >= 0 && setter_base_name(cn, sb, sizeof sb));
        }
      }
      if (!keep) continue;
      SP_VEC_ENSURE(iiv_cache.ids, iiv_cache.cap, iiv_cache.n + 1, 256);
      iiv_cache.ids[iiv_cache.n++] = id;
    }
    iiv_cache.nt = nt;
    iiv_cache.st = nt_stamp(nt);
    iiv_cache.count = nt->count;
    iiv_cache.edits = nt->edits;
  }
  else if (nt->count > iiv_cache.count) {
    iiv_cache.st = nt_stamp(nt);
    iiv_cache.count = nt->count;
    iiv_cache.edits = nt->edits;
  }
  for (int ii = 0; ii < iiv_cache.n; ii++) {
    int id = iiv_cache.ids[ii];
    const char *ty = nt_type(nt, id);
    NodeKind ty_k = nt_kind(nt, id);
    if (!ty || store_unchanged(c, id)) continue;
    /* A top-level method that only READS an ivar (never assigned anywhere)
       gets no slot from the write pass and none from register_locals (which
       interns reads only for a real class scope), so the read can't be
       lowered. An unassigned ivar is always nil in Ruby: register a slot for
       it in the Toplevel pseudo-class (or the enclosing class body), leaving
       its type unpinned so it stays a nil-valued poly. */
    /* a multiple assignment's target too: `@a, @b = pair` at the top level
       wrote a slot nothing had registered */
    if (ty_k == NK_InstanceVariableReadNode || ty_k == NK_InstanceVariableTargetNode) {
      Scope *s = comp_scope_of(c, id);
      /* (register_locals lays out the reads and targets of a class's own
         scopes, but not the targets of a block instance_eval/exec rebinds) */
      if (s->class_id >= 0 && !(ty_k == NK_InstanceVariableTargetNode && ie_class_of(c, id) != -1)) continue;
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      /* the object it names (ivar_node_classes): an instance_eval block's
         read is its receiver's, which lays out only the ivars written to
         it (a read of another is nil), and its multiple assignment
         target is a write to it */
      if (ie_pending_node(c, id)) continue;  /* (its receiver's class is next round's) */
      int cl[64], side, n = 0;
      if (ty_k == NK_InstanceVariableTargetNode) n = ivar_node_classes(c, id, cl, 64, &side, NULL);
      else {
        int cid;
        side = holder_ivar_side(c, id, &cid);
        if (side && cid >= 0) cl[n++] = cid;
      }
      if (side == IVS_INST && ty_k == NK_InstanceVariableReadNode) continue;
      if (!n && ie_class_of(c, id) < -1) continue;   /* (a boxed receiver whose classes are not known) */
      if (!n) {
        int old_nc = c->nclasses;
        cl[n++] = comp_toplevel_class_make(c);
        side = IVS_CLASS;
        if (c->nclasses != old_nc) changed = 1;
      }
      for (int q = 0; q < n; q++) {
        ClassInfo *ci = &c->classes[cl[q]];
        int old_ni = ci->nivars;
        comp_ivar_intern(ci, nm, side);
        if (ci->nivars != old_ni) changed = 1;
      }
      continue;
    }
    if (ty_k == NK_InstanceVariableWriteNode ||
        ty_k == NK_InstanceVariableOrWriteNode ||
        ty_k == NK_InstanceVariableAndWriteNode ||
        ty_k == NK_InstanceVariableOperatorWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      int vnode = nt_ref(nt, id, "value");
      TyKind vt = infer_type(c, vnode);
      /* A nil write doesn't pin the ivar type, but it can box it (see
         nil_write_type). `@a = @b = nil`: the chain writes nil to every
         target; don't let the inner slot's unified type (from its other
         writes) pin this ivar. */
      int nil_write = ty_k != NK_InstanceVariableOperatorWriteNode &&
                      (vt == TY_NIL || comp_nil_chain_bottom(nt, vnode) >= 0);
      /* `@prev = prev` from a `prev = nil` parameter no call supplies
         writes the nil it always is; the parameter itself stays boxed. Not
         inside an instance_eval/exec block (one receiver class or several),
         whose writes the receiver's class takes */
      if (!nil_write && ty_k == NK_InstanceVariableWriteNode && vt == TY_POLY && ie_class_of(c, id) == -1 &&
          nil_param_read(c, vnode)) {
        nil_write = 1; vt = TY_NIL;
      }
      if (vt == TY_POLY && ivar_nullable_int_ternary(c, vnode) == TY_INT) vt = TY_INT;
      Scope *s = comp_scope_of(c, id);
      if (!nm || ie_pending_node(c, id)) continue;
      /* the object the write stores into (holder_ivar_side): an instance in
         an instance method or of an instance_eval/exec block's receiver
         (Phlex's `object.instance_exec { @content = block }` in `self.new`),
         the class itself in a class method or a class or module body (with
         the blocks written there), main at the top level */
      int cls_id2, side = holder_ivar_side(c, id, &cls_id2);
      /* a method's own ivar: its transplanted copies write their classes' */
      int own = cls_id2 >= 0 && cls_id2 == s->class_id;
      if (nil_write) {
        nil_write_note(&nilw, cls_id2 >= 0 ? cls_id2 : c->toplevel_class, nm);
        /* a class body's `@x = nil` declares the class-level slot (a setting
           an accessor answers until a write: `class << self; attr_accessor
           :engine; end` reads civ_, and the slot was never declared) */
        if (cls_id2 >= 0 && side == IVS_CLASS) {
          int old_cn = c->classes[cls_id2].nivars;
          comp_ivar_intern(&c->classes[cls_id2], nm, IVS_CLASS);
          if (c->classes[cls_id2].nivars != old_cn) changed = 1;
        }
        /* the transplanted copies of this method (see below) */
        if (own && s->def_node >= 0) {
          for (int si = comp_def_newest(c, s->def_node); si >= 0; si = comp_def_older(c, si)) {
            Scope *ts = &c->scopes[si];
            if (ts->class_id == s->class_id || ts->class_id < 0) continue;
            nil_write_note(&nilw, ts->class_id, nm);
          }
        }
        continue;
      }
      if (vt == TY_NIL) continue;
      /* An instance_eval/exec block on a poly receiver writes each class it
         can be. */
      int pk[64], pside, poly, npk = ivar_node_classes(c, id, pk, 64, &pside, &poly);
      if (poly) {
        /* (a boxed receiver whose classes are not known has no class to write) */
        for (int q = 0; ty_k != NK_InstanceVariableOperatorWriteNode && q < npk; q++) {
          ClassInfo *pci = &c->classes[pk[q]];
          int old_pn = pci->nivars;
          int piv = comp_ivar_intern(pci, nm, pside);
          if (pci->nivars != old_pn) changed = 1;
          if (class_ivar_pinned(pci, nm) || pci->ivar_int_table[piv]) continue;
          TyKind pvt = empty_container_write(c, vnode, vt, pci->ivar_types[piv]);
          TyKind pm = ty_unify(pci->ivar_types[piv], pvt);
          if (pm != pci->ivar_types[piv]) { ivar_set_type(pci, piv, pm); changed = 1; }
        }
        if (ty_k != NK_InstanceVariableOperatorWriteNode || !npk) continue;
      }
      if (cls_id2 < 0) {
        /* Top-level method: track ivars in the Toplevel pseudo-class */
        int old_nc = c->nclasses;
        cls_id2 = comp_toplevel_class_make(c);
        side = IVS_CLASS;
        if (c->nclasses != old_nc) changed = 1;  /* new class created, need another pass */
      }
      ClassInfo *ci = &c->classes[cls_id2];
      int old_ni = ci->nivars;
      int iv = comp_ivar_intern(ci, nm, side);
      if (ci->nivars != old_ni) changed = 1;  /* new ivar registered, need another pass */
      /* `@x |= v`, `&=`, `^=` on a slot nothing has typed yet: the slot is nil
         there, and NilClass#| answers true, #& false, #^ v's truthiness -- not
         an Integer. Taking v's type made it an int slot, and `nil | 256` ORed
         the nil sentinel's bits into a large negative number (#5470). `<<=`
         and `>>=` the same: nil has no shift, and the int slot shifted the
         sentinel where CRuby raises NoMethodError. */
      if (ty_k == NK_InstanceVariableOperatorWriteNode && ci->ivar_types[iv] == TY_UNKNOWN &&
          !class_ivar_pinned(ci, nm)) {
        const char *bo = nt_str(nt, id, "binary_operator");
        if (bo && is_int_bit_op(bo)) vt = TY_POLY;
      }
      /* For operator-write (@b += rhs), vt is the RHS type, not the result type.
         When the slot holds a user object, the result is the method's return type. */
      if (ty_k == NK_InstanceVariableOperatorWriteNode && ty_is_object(ci->ivar_types[iv])) {
        const char *op2 = nt_str(nt, id, "binary_operator");
        int cid2 = ty_object_class(ci->ivar_types[iv]);
        int mi2 = op2 ? call_target(c, id, cid2, op2, 0, NULL) : -1;
        if (mi2 >= 0 && c->scopes[mi2].ret != TY_UNKNOWN)
          vt = c->scopes[mi2].ret;
        else
          vt = ci->ivar_types[iv];  /* keep existing type, don't widen */
      }
      /* An Array slot's `*= n` repeats it, and `|=` `&=` `-=` `+=` with an
         array of its own kind combine two of them: the result is the slot's
         own array type. Unifying the RHS instead made `@a *= 2` an Integer
         write, boxed the slot, and every `|=` on it went to the integer
         bit operator (#4833). */
      else if (ty_k == NK_InstanceVariableOperatorWriteNode &&
               (ty_is_array(ci->ivar_types[iv]) || ci->ivar_types[iv] == TY_POLY_ARRAY)) {
        const char *op2 = nt_str(nt, id, "binary_operator");
        if (op2 && ((sp_streq(op2, "*") && vt == TY_INT) ||
                    ((sp_streq(op2, "|") || sp_streq(op2, "&") || sp_streq(op2, "-") ||
                      sp_streq(op2, "+")) && vt == ci->ivar_types[iv])))
          vt = ci->ivar_types[iv];
      }
      /* `@x **= e` on an Integer slot: the power's own result, a boxed value
         where the exponent may be negative */
      if (ty_k == NK_InstanceVariableOperatorWriteNode && ci->ivar_types[iv] == TY_INT && vt == TY_INT)
        vt = infer_op_assign_type(c, TY_INT, id);
      /* A numeric slot's arithmetic op-write (+ - * / % **) answers the two
         operands' promotion, as a local's does (infer_op_assign_type):
         `@wins = 0.0` bumped by `@wins += 1` stays a Float. Unifying the
         Integer operand instead boxed the slot and every read of it. A shift
         or bitwise op-write keeps the operand's type: a Float has none of
         those methods, and its boxed slot raises NoMethodError as CRuby does. */
      else if (ty_k == NK_InstanceVariableOperatorWriteNode && ty_is_numeric(ci->ivar_types[iv]) &&
               (ty_is_numeric(vt) || vt == TY_POLY) &&
               is_arith_op(nt_str(nt, id, "binary_operator")))
        vt = infer_op_assign_type(c, ci->ivar_types[iv], id);
      if (ty_k != NK_InstanceVariableOperatorWriteNode)
        vt = empty_container_write(c, vnode, vt, ci->ivar_types[iv]);
      /* A Time slot's `+= n` / `-= n` with a numeric operand answers a Time
         (Time + Integer / Float); unifying the RHS boxed the slot to poly
         and `@t.hour` after it had no arm (the logger gem's Period). */
      else if (ty_k == NK_InstanceVariableOperatorWriteNode && ci->ivar_types[iv] == TY_TIME) {
        const char *op2 = nt_str(nt, id, "binary_operator");
        if (op2 && (is_add_sub(op2)) &&
            (ty_is_numeric(vt)))
          vt = TY_TIME;
      }
      /* A narrowed int table is pinned: its own write reads TY_POLY_ARRAY,
         and the two array kinds unify to the plain poly SCALAR -- re-deriving
         it here would replace the narrowed type with something strictly
         worse, and a parameter bound from `@t[k][j]` would take poly for
         good (parameters only widen). */
      if (!class_ivar_pin_holds(ci, nm, vt) && !ci->ivar_int_table[iv]) {
        TyKind merged = ivar_merge_with_write(ci->ivar_types[iv], vt);
        if (merged != ci->ivar_types[iv]) { ivar_set_type(ci, iv, merged); changed = 1; }
      }
      /* Propagate to transplanted copies (module included into a class).
         Body nodes still point to the module scope, so cls_id2 is the module.
         Any scope sharing the same def_node but with a different class_id is
         a transplanted copy that must see the same ivar type. */
      if (own && s->def_node >= 0) {
        int sdef = s->def_node;
        int orig_cid = s->class_id;
        for (int si = comp_def_newest(c, sdef); si >= 0; si = comp_def_older(c, si)) {
          Scope *ts = &c->scopes[si];
          if (ts->class_id == orig_cid || ts->class_id < 0) continue;
          ClassInfo *tc = &c->classes[ts->class_id];
          if (class_ivar_pinned(tc, nm)) continue;
          int tiv = comp_ivar_intern(tc, nm, ts->is_cmethod ? IVS_CLASS : IVS_INST);
          if (tc->ivar_int_table[tiv]) continue;
          TyKind tmerged = ivar_merge_with_write(tc->ivar_types[tiv], vt);
          if (tmerged != tc->ivar_types[tiv]) { ivar_set_type(tc, tiv, tmerged); changed = 1; }
        }
      }
    }
    else if (nt_is_super_kind(ty_k)) {
      Scope *ss = comp_scope_of(c, id);
      if (!ss || !ss->is_cmethod || ss->class_id < 0 || !ss->name) continue;
      const Scope *st = comp_super_site(c, ss);
      const char *un = comp_super_name(c, cplan_super_start(c, st), st);
      if (!un || !sp_streq(un, "instance_variable_set")) continue;
      if ((BsuperArm)cplan_user(c, id).bsuper != BSUP_IVAR_SET) continue;
      if (!c->bivar_table) { c->bivar_table = 1; changed = 1; }
      TyKind vt = TY_POLY;
      if (ty_k == NK_SuperNode) {
        int sargs = nt_ref(nt, id, "arguments"), san = 0;
        const int *sav = sargs >= 0 ? nt_arr(nt, sargs, "arguments", &san) : NULL;
        if (san == 2 && sav) vt = infer_type(c, sav[1]);
      }
      else if (ss->nparams >= 2 && ss->pnames[1]) {
        LocalVar *lv = scope_local(ss, ss->pnames[1]);
        if (lv && lv->type != TY_UNKNOWN) vt = lv->type;
      }
      if (vt == TY_UNKNOWN) vt = TY_POLY;
      int all_cls = ss->class_id == comp_core_class(c, CORE_MODULE) ||
                    ss->class_id == comp_core_class(c, CORE_CLASS_REOPEN);
      for (int k = 0; k < c->nclasses; k++) {
        if (!all_cls && k != ss->class_id && !is_descendant(c, k, ss->class_id)) continue;
        ClassInfo *ck = &c->classes[k];
        for (int iv = 0; iv < ck->nivars; iv++) {
          const char *fn = ck->ivars[iv];
          if (!fn || fn[0] != '@' || !comp_ivar_on(ck, iv, IVS_CLASS)) continue;
          if (vt == TY_NIL) nil_write_note(&nilw, k, fn);
          else if (!class_ivar_pinned(ck, fn)) {
            TyKind merged = ivar_merge_with_write(ck->ivar_types[iv], vt);
            if (merged != ck->ivar_types[iv]) { ivar_set_type(ck, iv, merged); changed = 1; }
          }
        }
      }
      continue;
    }
    else if (ty_k == NK_CallNode) {
      if (nt_name_is(nt, id, SYM_INSTANCE_VARIABLE_SET)) {
        if (infer_ivar_set_call(c, id, &nilw)) changed = 1;
        continue;
      }
      if (is_store_alias(nt_str(nt, id, "name"))) {
        if (infer_hash_aset_call(c, id)) changed = 1;
        if (infer_struct_aset_call(c, id, &nilw, &aset)) changed = 1;
        continue;
      }
      if (nt_name_is2(nt, id, SYM_MERGE_BANG, SYM_UPDATE) || sp_streq(nt_str(nt, id, "name"), "replace")) {
        if (infer_hash_aset_call(c, id)) changed = 1;
        continue;
      }
      /* attr-writer assignment: obj.x = v  (CallNode "x=") */
      const char *nm = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      char base[256];
      if (!nm || recv < 0 || !setter_base_name(nm, base, sizeof base)) continue;
      int an; const int *argv = nt_call_args(nt, id, &an);
      if (an < 1) continue;
      TyKind vt = infer_type(c, argv[0]);
      char ivname[sizeof base + 1];
      snprintf(ivname, sizeof ivname, "@%s", base);
      int sgc = sg_writer_class(c, id, recv);
      if (sgc >= 0 && comp_is_sg_writer(&c->classes[sgc], base)) {
        ClassInfo *ci = &c->classes[sgc];
        int iv = comp_is_sg_civ(ci, base) ? comp_ivar_index(ci, ivname) : -1;
        if (iv < 0 || class_ivar_pin_holds(ci, ivname, vt)) continue;
        if (vt == TY_NIL) { nil_write_note(&nilw, sgc, ci->ivars[iv]); continue; }
        TyKind merged = ty_unify(ci->ivar_types[iv], empty_container_write(c, argv[0], vt, ci->ivar_types[iv]));
        if (merged != ci->ivar_types[iv]) { ivar_set_type(ci, iv, merged); changed = 1; }
        continue;
      }
      TyKind rt = infer_type(c, recv);
      if (rt == TY_POLY || rt == TY_CLASS) {
        for (int ci2 = 0; ci2 < c->nclasses; ci2++) {
          char wbase[256];
          if (!comp_sg_writer_reached(c, ci2, nm, wbase, sizeof wbase)) continue;
          ClassInfo *wci = &c->classes[ci2];
          if (!comp_is_sg_civ(wci, wbase)) continue;
          char wivn[sizeof wbase + 1]; snprintf(wivn, sizeof wivn, "@%s", wbase);
          int wiv = comp_ivar_index(wci, wivn);
          if (wiv < 0 || class_ivar_pin_holds(wci, wivn, vt)) continue;
          if (vt == TY_NIL) { nil_write_note(&nilw, ci2, wci->ivars[wiv]); continue; }
          TyKind merged = ty_unify(wci->ivar_types[wiv], empty_container_write(c, argv[0], vt, wci->ivar_types[wiv]));
          if (merged != wci->ivar_types[wiv]) { ivar_set_type(wci, wiv, merged); changed = 1; }
        }
      }
      if (vt == TY_NIL) {
        /* a nil write doesn't pin the ivar type, but it can box it: the
           receiver's class, or every class this writer could reach */
        for (int ci2 = 0; ci2 < c->nclasses; ci2++) {
          if (ty_is_object(rt) && ci2 != ty_object_class(rt)) continue;
          int iv = comp_is_writer(&c->classes[ci2], base) ? comp_ivar_index(&c->classes[ci2], ivname) : -1;
          if (iv >= 0) nil_write_note(&nilw, ci2, c->classes[ci2].ivars[iv]);
        }
        continue;
      }
      if (ty_is_object(rt)) {
        /* concrete receiver: attribute to its class. */
        ClassInfo *ci = &c->classes[ty_object_class(rt)];
        if (!comp_is_writer(ci, base)) {
          /* a class whose subclasses define the writer (`b.v = x` with b
             typed Base, Left and Right each `attr_accessor :v`): the value
             reaches each of theirs the call's dispatch takes */
          int nd = 0;
          const int *ds = comp_descendants(c, ty_object_class(rt), &nd);
          for (int q = 0; q < nd; q++) {
            ClassInfo *dc = &c->classes[ds[q]];
            if (!comp_is_writer(dc, base)) continue;
            int div = comp_ivar_index(dc, ivname);
            if (div < 0 || class_ivar_pin_holds(dc, ivname, vt)) continue;
            TyKind dm = ty_unify(dc->ivar_types[div], empty_container_write(c, argv[0], vt, dc->ivar_types[div]));
            if (dm != dc->ivar_types[div]) { ivar_set_type(dc, div, dm); changed = 1; }
          }
          continue;
        }
        int iv = comp_ivar_index(ci, ivname);
        if (iv < 0 || class_ivar_pin_holds(ci, ivname, vt)) continue;
        TyKind merged = ty_unify(ci->ivar_types[iv], empty_container_write(c, argv[0], vt, ci->ivar_types[iv]));
        if (merged != ci->ivar_types[iv]) { ivar_set_type(ci, iv, merged); changed = 1; }
      }
      else {
        /* Poly/unknown receiver -- e.g. `cell` read from a poly array/hash
           (`@cells.each_value { |cell| cell.neighbours = ... }`). The static
           class is unknown, but if exactly ONE effective attr-writer family
           owns a matching ivar, attribute the write to that family. Inherited
           writers are copied onto every subclass, so count the highest class
           whose effective writer is still an attribute, not each copy. An
           explicit writer method breaks the family: call_target keeps
           that override out of the synthesized-attribute candidates. (Skip
           when unrelated families remain ambiguous; widening a same-named
           ivar there would be unsound to attribute.) ty_unify only widens. */
        int only = -1;
        MethodLookup wml = { .def_class = -1 };
        for (int ci2 = 0; ci2 < c->nclasses; ci2++) {
          ClassInfo *candidate = &c->classes[ci2];
          if (comp_class_is_module(c, candidate) ||
              !call_attr_target(c, -1, ci2, base, CT_WRITER, &wml) ||
              comp_ivar_index(candidate, ivname) < 0)
            continue;

          /* inherit_members copies the parent's writer onto each child. Walk
             the effective chain to its highest attribute owner so siblings
             and deeper descendants count as one family. A method override
             stops the walk; a later attr declaration below it starts a new
             family. */
          int family = ci2;
          for (int parent = candidate->parent; parent >= 0;
               parent = c->classes[parent].parent) {
            if (!call_attr_target(c, -1, parent, base, CT_WRITER, &wml))
              break;
            family = parent;
          }

          if (only >= 0 && only != family) { only = -2; break; } /* ambiguous */
          only = family;
        }
        /* ...but a value no family's slot can hold as it is typed (a String
           into a member set to Integers elsewhere, a Hash into one set to an
           Array) widens each, which ty_unify only boxes: the receiver may be
           any of them, and the write was dropped from its dispatch arm or
           stored uncast */
        if (only == -2) {
          for (int ci2 = 0; ci2 < c->nclasses; ci2++) {
            ClassInfo *candidate = &c->classes[ci2];
            if (comp_class_is_module(c, candidate) ||
                !call_attr_target(c, -1, ci2, base, CT_WRITER, &wml))
              continue;
            int iv = comp_ivar_index(candidate, ivname);
            if (iv < 0 || class_ivar_pinned(candidate, ivname) || candidate->ivar_types[iv] == TY_UNKNOWN) continue;
            TyKind cur = candidate->ivar_types[iv];
            TyKind merged = ty_unify(cur, empty_container_write(c, argv[0], vt, cur));
            /* (an Array into an Array member, a Hash into a Hash one, keeps
               its slot: an element of another kind widens the container
               where it is stored, not the member to a box) */
            int same_box = (ty_is_array(vt) && ty_is_array(cur)) || (ty_is_hash(vt) && ty_is_hash(cur));
            if (merged == TY_POLY && cur != TY_POLY && !same_box) { ivar_set_type(candidate, iv, merged); changed = 1; }
          }
          continue;
        }
        if (only < 0) continue;
        ClassInfo *ci = &c->classes[only];
        int iv = comp_ivar_index(ci, ivname);
        if (iv < 0 || class_ivar_pin_holds(ci, ivname, vt)) continue;
        TyKind merged = ty_unify(ci->ivar_types[iv], empty_container_write(c, argv[0], vt, ci->ivar_types[iv]));
        if (merged != ci->ivar_types[iv]) { ivar_set_type(ci, iv, merged); changed = 1; }
      }
    }
  }
  free(aset.mty); free(aset.structs);
  if (!g_store_before) implicit_nil_writes_note(c, &nilw);
  changed |= nil_writes_apply(c, &nilw);
  return changed;
}

/* The nullable marks settle after every slot has, so a Hash built from a
   nullable number turns poly-valued only after the instance, class and
   global variables and the constants it is stored in have settled on its
   Integer-valued form. Each store whose input has widened since `before`
   joins its slot again, through the pass that typed it; the others keep
   what they settled on. */
int infer_changed_store_types(Compiler *c, const NodeTypes *before) {
  g_store_before = before;
  int changed = infer_ivar_types(c);
  changed |= infer_cvar_types(c, 0);
  changed |= infer_global_const_types(c);
  g_store_before = NULL;
  return changed;
}

/* ---- fixpoint passes ---- */


/* ---- Bare constant reads CRuby's lookup cannot reach ----

   Classes, modules and constants live in one flat namespace keyed by the leaf
   name (elab_prov_apply splits a leaf only when two namespaces both define
   it), so a bare `X` bound to the one `A::X` the program defines wherever it
   was written:

     module A; class X; end; end
     def g = X.new          # CRuby: uninitialized constant X (NameError)

   CRuby resolves a bare name through the cref -- the class/module bodies the
   reference is written in, innermost first, each consulted for its OWN
   constants only (`class A::B` does not put A in scope) -- then the ancestors
   of the innermost one (prepends, itself, includes, superclasses; a module's
   lookup falls back to Object), Object's own included modules being visible
   from everywhere. Blocks never change the cref: a method written in
   `Class.new(Base) do .. end` or a `class_eval do .. end` looks up from where
   the block is written.

   This pass models that lookup on the source as written (before any desugar
   moves code between bodies) for every bare name the program defines ONLY
   inside a namespace, and refuses the program when no definition is
   reachable: the program either raises NameError there or, behind a
   `const_missing`, does something spinel cannot see. A `defined?(X)` answers
   nil instead, as CRuby does. Anything the model cannot follow -- an include
   of a computed module, an include into an unknown receiver, a builtin
   ancestor that carries constants of its own, a class written in `class <<`,
   a namespace reopened through a constant alias -- leaves the references it
   can bear on as they were rather than guess. Names defined at the top
   level, and the builtins', are never touched: Object is always in the
   lookup. */

typedef SpStrSet BcSet;

static int bc_has(const BcSet *s, const char *k) { return sp_strset_has(s, k); }
static void bc_add(BcSet *s, const char *k) { sp_strset_add_copy(s, k, 64); }
static void bc_set_free(BcSet *s) { sp_strset_free_owned(s); }

typedef struct {
  char *name;
  char *super;          /* resolved superclass; NULL = Object (or none for a module) */
  int is_module, super_unknown, inc_unknown, ext_unknown, builtin_reopen;
  int dyn_consts;       /* const_set with a computed name: any constant may be here */
  int aliased;          /* named through an assigned constant (bc_aliased) */
  char **inc; int ninc;   /* includes and prepends: all are ancestors */
  int prepends;           /* ... one of them a prepend: it may come before the module's own constants */
  char **ext; int next;   /* extends: ancestors of the singleton class */
  int ext_prepends;       /* ... one of them a prepend to it */
  int const_missing;    /* defines `def self.const_missing` in its body */
  int cm_seen;          /* ... one the last walk has passed: defined where the load is */
  int inst_const_missing; /* defines `def const_missing` in its body (a module extended into a class) */
} BcMod;

typedef struct {
  Compiler *c;
  const NodeTable *nt;
  BcSet defs;            /* every constant's full name ("A::X", top level "X") */
  BcSet nested;          /* leaf names defined inside a namespace */
  BcSet sg_held;         /* ... those defined in a singleton class's body */
  BcSet unknown_set;     /* names const_set on a receiver the model cannot name */
  BcSet unknown_inc;     /* modules included into a receiver the model cannot name */
  BcSet builtin_held;    /* leaf names the program defines in a builtin class */
  BcSet written;         /* constants assigned a value other than an anonymous class */
  BcSet written_leaf;    /* ... the leaf names of those assigned where the cref is unknown */
  BcSet written_again;   /* ... those assigned more than once */
  /* top-level constants that name a namespace of the program's
     (`Goods = Shop::Item`): the write, and the namespace once resolved */
  struct { char *from, *to; int id, value, opened; } *al; int nal;
  BcMod *mods; int nmods;
  int *modix; unsigned modcap;
  int global_unknown;    /* a computed module included into an unknown receiver */
  int ext_global_unknown;
  int has_const_missing;
  int cm_unattributed;  /* a const_missing defined other than `def self.const_missing` in a class body */
  int scoped_defined;   /* the program has a defined?(P::n) */
  int give_up;
  int in_def;           /* the walk is in a method's body */
  const char *cref[64]; int ncref;
  char **strs; int nstrs, cstrs;   /* owned strings the cref stack points at */
} Bc;

static char *bc_join(const char *p, const char *leaf) {
  size_t n = strlen(p) + strlen(leaf) + 3;
  char *s = sp_xmalloc(n);
  if (*p) snprintf(s, n, "%s::%s", p, leaf);
  else snprintf(s, n, "%s", leaf);
  return s;
}

/* A standard library name no class or module of the runtime has: where
   the program defines it, it does so from Ruby source (a package's). */
int stdlib_name_from_source(const char *n) {
  return n && is_stdlib_const_name(n) && !builtin_class_id(n) && !is_builtin_class_name(n) &&
         !is_builtin_module_name(n) && !is_builtin_exception_name(n);
}

/* mods by name: an open-addressed index of b->mods positions */
static int bc_mod_slot(const Bc *b, const char *name) {
  unsigned m = b->modcap - 1, i = sp_strhash(name) & m;
  while (b->modix[i] >= 0 && !sp_streq(b->mods[b->modix[i]].name, name)) i = (i + 1) & m;
  return (int)i;
}
static BcMod *bc_mod(Bc *b, const char *name, int create) {
  if (b->modcap) {
    int ix = b->modix[bc_mod_slot(b, name)];
    if (ix >= 0) return &b->mods[ix];
  }
  if (!create) return NULL;
  if ((unsigned)(b->nmods + 1) * 2 > b->modcap) {
    free(b->modix);
    b->modcap = b->modcap ? b->modcap * 2 : 64;
    b->modix = sp_xmalloc(sizeof(int) * b->modcap);
    for (unsigned i = 0; i < b->modcap; i++) b->modix[i] = -1;
    for (int i = 0; i < b->nmods; i++) b->modix[bc_mod_slot(b, b->mods[i].name)] = i;
  }
  b->mods = sp_xrealloc(b->mods, sizeof(BcMod) * (size_t)(b->nmods + 1));
  BcMod *m = &b->mods[b->nmods];
  memset(m, 0, sizeof *m);
  m->name = sp_xstrdup(name);
  m->is_module = -1;
  b->modix[bc_mod_slot(b, name)] = b->nmods++;
  return m;
}

static char *bc_own(Bc *b, char *s) {
  SP_VEC_ENSURE(b->strs, b->cstrs, b->nstrs + 1, 256);
  b->strs[b->nstrs++] = s;
  return s;
}


/* found: 1, not found: 0, can't tell: -1 */
#define BC_FOUND 1
#define BC_UNSURE -1
static int bc_anc(Bc *b, const char *k, const char *n, BcSet *seen, char **hit, int depth);
static int bc_aliased(const Bc *b, const char *full);

static int bc_merge(int a, int r) {
  if (a == BC_FOUND || r == BC_FOUND) return BC_FOUND;
  return (a == BC_UNSURE || r == BC_UNSURE) ? BC_UNSURE : 0;
}

static BcMod *bc_mod(Bc *b, const char *name, int create);
static int bc_own_table(Bc *b, const char *k, const char *n, char **hit) {
  char *fn = bc_join(k, n);
  if (bc_has(&b->defs, fn)) { if (hit && !*hit) *hit = fn; else free(fn); return BC_FOUND; }
  free(fn);
  BcMod *m = bc_mod(b, k, 0);
  return m && m->dyn_consts ? BC_UNSURE : 0;
}

/* Object's ancestors past Object: what the top level includes, Kernel,
   BasicObject. */
static int bc_anc_object(Bc *b, const char *n, BcSet *seen, char **hit, int depth) {
  int r = bc_anc(b, "Kernel", n, seen, hit, depth + 1);
  r = bc_merge(r, bc_anc(b, "BasicObject", n, seen, hit, depth + 1));
  BcMod *o = bc_mod(b, "", 0);
  if (o) {
    if (o->inc_unknown) r = bc_merge(r, BC_UNSURE);
    for (int i = 0; i < o->ninc; i++) r = bc_merge(r, bc_anc(b, o->inc[i], n, seen, hit, depth + 1));
  }
  return r;
}

static int bc_anc(Bc *b, const char *k, const char *n, BcSet *seen, char **hit, int depth) {
  if (depth > 64) return BC_UNSURE;
  if (bc_has(seen, k)) return 0;
  bc_add(seen, k);
  if (!*k) return bc_anc_object(b, n, seen, hit, depth);
  if (k[0] == '#') return BC_UNSURE;            /* a singleton class as an ancestor */
  int r = bc_own_table(b, k, n, hit);
  BcMod *m = bc_mod(b, k, 0);
  int builtin = !strchr(k, ':') ? is_toplevel_const_name(k) : is_builtin_exception_name(k);
  if (builtin && !is_constless_builtin_name(k)) r = bc_merge(r, BC_UNSURE);
  if (!m && !builtin) return bc_merge(r, BC_UNSURE);   /* not a namespace the program defines */
  if (m && m->aliased) r = bc_merge(r, BC_UNSURE);     /* another namespace's body, under a second name */
  int is_module = m ? m->is_module == 1 : is_builtin_module_const_name(k);
  if (m) {
    if (m->inc_unknown) r = bc_merge(r, BC_UNSURE);
    for (int i = 0; i < m->ninc; i++) r = bc_merge(r, bc_anc(b, m->inc[i], n, seen, hit, depth + 1));
    if (m->super_unknown) r = bc_merge(r, BC_UNSURE);
    else if (m->super) r = bc_merge(r, bc_anc(b, m->super, n, seen, hit, depth + 1));
  }
  /* a class with no superclass written (or a builtin one) ends at Object */
  if (!is_module && !(m && (m->super || m->super_unknown)) && !sp_streq(k, "BasicObject"))
    r = bc_merge(r, bc_anc(b, "", n, seen, hit, depth + 1));
  /* a builtin class's own superclass chain is not walked above: a builtin
     the program gives the name (`class Integer::Unit`) may sit on it. One
     of k's ancestors in CRuby's tables is asked for the name; a class the
     tables lack may have any of them above it */
  if (builtin && !is_module && r != BC_FOUND && bc_has(&b->builtin_held, n)) {
    int held = !builtin_ancestor_at(k, 0);
    const char *a;
    for (int i = 0; !held && (a = builtin_ancestor_at(k, i)) != NULL; i++) {
      char *fn = bc_join(a, n);
      held = bc_has(&b->defs, fn);
      free(fn);
    }
    if (held) r = bc_merge(r, BC_UNSURE);
  }
  return r;
}

/* The constants `n` that module `k` brings as an ancestor: its own, or those
   of the modules it includes. *hit is the first met, and *many is set when
   there is another: which of the two CRuby meets first is not modeled. */
static void bc_mod_hits(Bc *b, const char *k, const char *n, BcSet *seen, char **hit, int *many) {
  if (bc_has(seen, k)) return;
  bc_add(seen, k);
  char *own = NULL;
  if (bc_own_table(b, k, n, &own) == BC_FOUND) {
    if (!*hit) *hit = sp_xstrdup(own);
    else if (!sp_streq(*hit, own)) *many = 1;
  }
  BcMod *m = bc_mod(b, k, 0);
  if (m && (!own || m->prepends))
    for (int i = 0; i < m->ninc; i++) bc_mod_hits(b, m->inc[i], n, seen, hit, many);
  free(own);
}

/* ...of the singleton class of `k` itself: its own constants, then those of
   the modules it extends. Where several of these hold an `n` and the order
   between them decides, it is found with no *hit, and *many is set. */
static int bc_sg_own(Bc *b, const char *k, const char *n, BcSet *seen, char **hit, int *many) {
  char sc[600]; snprintf(sc, sizeof sc, "#<Class:%s>", k);
  char *first = NULL;
  int r = bc_own_table(b, sc, n, &first), amb = 0;
  BcMod *m = bc_mod(b, k, 0);
  if (m) {
    if (m->ext_unknown || m->super_unknown || m->aliased || bc_aliased(b, m->super)) r = bc_merge(r, BC_UNSURE);
    int ask = !first || m->ext_prepends;
    BcSet met = {0};
    for (int i = 0; i < m->next; i++) {
      r = bc_merge(r, bc_anc(b, m->ext[i], n, seen, NULL, 1));
      if (ask) bc_mod_hits(b, m->ext[i], n, &met, &first, &amb);
    }
    bc_set_free(&met);
  }
  if (first && !*hit && !*many) {
    if (amb) *many = 1;
    else { *hit = first; first = NULL; }
  }
  free(first);
  return r;
}

/* ...and up k's superclasses, whose singleton classes are the ancestors of
   k's: the program's as written, then a builtin's own, and Object and
   BasicObject at the end. A class below BasicObject has no Object there, and
   a module's has no such chain. */
static int bc_sg_chain(Bc *b, const char *k, const char *n, BcSet *seen, char **hit, int *many) {
  int r = 0;
  for (int g = 0; *k; g++) {
    if (g >= 64) return bc_merge(r, BC_UNSURE);
    r = bc_merge(r, bc_sg_own(b, k, n, seen, hit, many));
    BcMod *m = bc_mod(b, k, 0);
    if (m && m->is_module == 1) return r;
    if (sp_streq(k, "BasicObject")) return r;
    if (m && m->super) { k = m->super; continue; }
    if (is_builtin_module_const_name(k)) return r;
    if (!m && !builtin_ancestor_at(k, 0)) r = bc_merge(r, BC_UNSURE);   /* not a class the model knows */
    const char *a;
    for (int i = 1; (a = builtin_ancestor_at(k, i)) != NULL; i++)
      if (!is_builtin_module_const_name(a) && !sp_streq(a, "Object") && !sp_streq(a, "BasicObject"))
        r = bc_merge(r, bc_sg_own(b, a, n, seen, hit, many));
    break;
  }
  r = bc_merge(r, bc_sg_own(b, "", n, seen, hit, many));
  return bc_merge(r, bc_sg_own(b, "BasicObject", n, seen, hit, many));
}

/* CRuby's lookup of bare `n` from the current cref. *hit gets the full name
   found (caller frees), or NULL where one is but which is not known. */
static int bc_lookup(Bc *b, const char *n, char **hit) {
  *hit = NULL;
  int lex = 0;
  for (int i = b->ncref - 1; i >= 1; i--) {
    const char *e = b->cref[i];
    if (e[0] == '?') return BC_UNSURE;
    int o = *e ? bc_own_table(b, e, n, hit) : 0;
    if (o == BC_FOUND) return BC_FOUND;
    lex = bc_merge(lex, o);
  }
  const char *top = b->cref[b->ncref - 1];
  BcSet seen = {0};
  int r;
  /* a class written inside `class << D` ("#<Class:D>::Foo") is not a
     singleton: it takes the general branch, where bc_anc leaves it unsure */
  if (top[0] == '#' && !strstr(top, ">::")) {
    /* `class << D`: the singleton's ancestors are D's extends, then the
       singleton classes up D's superclass chain, then Class, Module, Object */
    r = 0;
    char inner[512];
    snprintf(inner, sizeof inner, "%s", top + 8);   /* "#<Class:" */
    size_t il = strlen(inner);
    if (il && inner[il - 1] == '>') inner[il - 1] = 0;
    if (inner[0] == '?') r = BC_UNSURE;
    if (b->ext_global_unknown) r = bc_merge(r, BC_UNSURE);
    int many = 0;
    r = bc_merge(r, bc_sg_chain(b, inner, n, &seen, hit, &many));
    r = bc_merge(r, bc_anc(b, "", n, &seen, many ? NULL : hit, 1));
  }
  else {
    r = bc_anc(b, top, n, &seen, hit, 0);
    BcMod *m = *top ? bc_mod(b, top, 0) : NULL;
    if (m && m->is_module == 1) r = bc_merge(r, bc_anc(b, "", n, &seen, hit, 0));
  }
  bc_set_free(&seen);
  r = bc_merge(r, lex);
  if (r == BC_FOUND) return r;
  if (b->global_unknown || bc_has(&b->unknown_set, n)) return BC_UNSURE;
  /* a module the program includes somewhere it cannot name may bring it */
  for (int i = 0; i < b->unknown_inc.cap; i++) {
    if (!b->unknown_inc.slots[i]) continue;
    BcSet s2 = {0}; char *h2 = NULL;
    int r2 = bc_anc(b, b->unknown_inc.slots[i], n, &s2, &h2, 1);
    bc_set_free(&s2); free(h2);
    if (r2 != 0) return BC_UNSURE;
  }
  return r;
}

/* The full name a constant expression denotes, or NULL: through a
   followed alias, the namespace's (bc_follow_aliases). */
static char *bc_resolve_name(Bc *b, int id);
static void bc_canon_in(const Bc *b, char **full);
static char *bc_resolve(Bc *b, int id) {
  char *r = bc_resolve_name(b, id);
  if (r && b->nal) bc_canon_in(b, &r);
  return r;
}
static char *bc_resolve_name(Bc *b, int id) {
  const NodeTable *nt = b->nt;
  if (id < 0) return NULL;
  const char *ty = nt_type(nt, id);
  NodeKind k = nt_kind(nt, id);
  const char *nm = nt_str(nt, id, "name");
  if (!ty || !nm) return NULL;
  char *r = NULL;
  if (k == NK_ConstantReadNode) {
    if (sp_streq(nm, "Object")) return sp_xstrdup("");
    char *hit = NULL;
    if (bc_lookup(b, nm, &hit) == BC_FOUND) return hit;
    free(hit);
    return sp_xstrdup(nm);
  }
  if (k == NK_ConstantPathNode) {
    int par = nt_ref(nt, id, "parent");
    if (par < 0) return sp_streq(nm, "Object") ? sp_xstrdup("") : sp_xstrdup(nm);
    char *p = bc_resolve(b, par);
    if (!p) return NULL;
    r = bc_join(p, nm);
    if (*p && !bc_has(&b->defs, r)) {
      /* `A::B` also finds B among A's ancestors */
      BcSet seen = {0}; char *hit = NULL;
      if (bc_anc(b, p, nm, &seen, &hit, 0) == BC_FOUND && hit) { free(r); r = hit; hit = NULL; }
      free(hit); bc_set_free(&seen);
    }
    free(p);
    return r;
  }
  return NULL;
}

static void bc_define(Bc *b, const char *full) {
  if (!full) return;
  bc_add(&b->defs, full);
  const char *leaf = strrchr(full, ':');
  if (!leaf) return;
  bc_add(full[0] == '#' ? &b->sg_held : &b->nested, leaf + 1);
  const char *first = strchr(full, ':');
  if (first == leaf - 1) {
    char head[256];
    snprintf(head, sizeof head, "%.*s", (int)(first - full), full);
    if (is_toplevel_const_name(head)) bc_add(&b->builtin_held, leaf + 1);
  }
}

static int bc_is_const_node(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  return (nt_is_const_ref_kind(k));
}

static const char *bc_sym_arg(const NodeTable *nt, int arg) {
  const char *t = arg >= 0 ? nt_type(nt, arg) : NULL;
  NodeKind k = nt_kind(nt, arg);
  if (!t) return NULL;
  if (k == NK_SymbolNode) return nt_str(nt, arg, "value");
  if (k == NK_StringNode) {
    const char *s = nt_str(nt, arg, "content");
    return s ? s : nt_str(nt, arg, "unescaped");
  }
  return NULL;
}

/* `Class.new(..)`, `Module.new`, `Struct.new(..)`, `Data.define(..)` */
static int bc_anon_class_call(const NodeTable *nt, int id, int *is_module) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  int rv = nt_ref(nt, id, "receiver");
  NodeKind rk = nt_kind(nt, rv);
  const char *rn = rk == NK_ConstantReadNode ? nt_str(nt, rv, "name") : NULL;
  if (!nm || !rn) return 0;
  *is_module = is_module_const_name(rn);
  return is_class_builder(rn, nm);
}

/* The superclass an anonymous class expression `v` creates: 1 with *out the
   resolved name (NULL = Object), 0 when it is not one or cannot be told. */
static int bc_anon_super(Bc *b, int v, char **out) {
  const NodeTable *nt = b->nt;
  int am = 0;
  *out = NULL;
  if (!bc_anon_class_call(nt, v, &am) || am) return 0;
  const char *rn = nt_str(nt, nt_ref(nt, v, "receiver"), "name");
  if (rn && sp_streq(rn, "Data")) { *out = sp_xstrdup("Data"); return 1; }
  if (rn && sp_streq(rn, "Struct")) { *out = sp_xstrdup("Struct"); return 1; }
  int ac; const int *av = nt_call_args(nt, v, &ac);
  if (ac == 0) return 1;                              /* Class.new: Object */
  if (ac == 1 && bc_is_const_node(nt, av[0])) { *out = bc_resolve(b, av[0]); return *out != NULL; }
  return 0;
}

/* `Al = A::B` then `class Al` / `Al.include M` / `Al::Z = 1`: the body or
   constant lands in A::B, which the model would credit to Al. Is `full` a
   namespace named through an assigned constant, or under one? Which
   namespace that is the model does not follow, so what is written through
   the alias is taken as written somewhere unknown (bc_mark_aliased, and the
   walk's "?" for such a body), and every other name is still looked up.
   A singleton class (`#<Class:Al>`, and what is under it) is its owner's:
   aliased where the owner is, and BC_UNSURE for an owner the walk could not
   name (`#<Class:?>`), which a body opened through an alias leaves too.
   Asked once the first walk has collected the assigned constants. */
static int bc_aliased(const Bc *b, const char *full) {
  if (!full || !*full || full[0] == '?') return 0;
  char buf[600];
  while (!strncmp(full, "#<Class:", 8)) full += 8;
  if (full[0] == '?') return BC_UNSURE;
  snprintf(buf, sizeof buf, "%.*s", (int)strcspn(full, ">"), full);
  if (!*buf) return 0;
  for (;;) {                                /* buf, then each enclosing prefix */
    char *cut = NULL;
    for (char *q = buf; (q = strstr(q, "::")); q += 2) cut = q;
    if (bc_has(&b->written, buf) || bc_has(&b->written_leaf, cut ? cut + 2 : buf)) return 1;
    if (!cut) return 0;
    *cut = 0;
  }
}

/* Something is written through an alias. A const_missing it may bring to a
   namespace is not followed, and a read one can take is refused, not left:
   the whole pass gives up. */
static void bc_alias_seen(Bc *b) {
  if (b->has_const_missing) b->give_up = 1;
}

/* `full`, a constant set through an alias, may be in any namespace. */
static void bc_alias_const(Bc *b, const char *full) {
  const char *leaf = strrchr(full, ':');
  if (leaf) bc_add(&b->unknown_set, leaf + 1);
}

/* `full` with a resolved alias at its head (bc_follow_aliases) read as
   the namespace it names, owned; NULL when it has none. */
static char *bc_canon(const Bc *b, const char *full) {
  if (!full) return NULL;
  for (int i = 0; i < b->nal; i++) {
    const char *f = b->al[i].from;
    size_t fl = strlen(f);
    if (!b->al[i].to || strncmp(full, f, fl) != 0 || (full[fl] && strncmp(full + fl, "::", 2) != 0)) continue;
    char *r = sp_xmalloc(strlen(b->al[i].to) + strlen(full + fl) + 1);
    strcpy(r, b->al[i].to); strcat(r, full + fl);
    return r;
  }
  return NULL;
}
/* ...the same, in place: *full becomes the namespace's name */
static void bc_canon_in(const Bc *b, char **full) {
  char *r = bc_canon(b, *full);
  if (r) { free(*full); *full = r; }
}

/* After the first walk: a top-level constant written once, with a constant
   that names a class or module the program defines and that is itself no
   alias, is that namespace. What the walk credited to it -- the constants
   its reopened body (`class Goods`) defines, a const_set on it, a
   const_missing in it -- is the namespace's, and the later walks name the
   body by the namespace, so its own constants and its lookups are those of
   the namespace, not unknown. (A body opened before the write would be
   another class; CRuby warns of the constant's second value there.) */
static int bc_top_stmt(const Bc *b, int id) {
  for (int r = 0; r < nt_nroots(b->nt); r++) {
    int st = prog_root_stmts(b->c, r), n = 0;
    const int *body = st >= 0 ? nt_arr(b->nt, st, "body", &n) : NULL;
    for (int i = 0; i < n; i++) if (body[i] == id) return 1;
  }
  return 0;
}
static void bc_follow_aliases(Bc *b) {
  for (int i = 0; i < b->nal; i++) {
    const char *f = b->al[i].from;
    /* (a write in a branch may not run, and `class Goods` then makes a class) */
    if (b->al[i].opened || bc_has(&b->written_again, f) || bc_has(&b->written_leaf, f) || !bc_top_stmt(b, b->al[i].id)) continue;
    char *t = bc_resolve(b, b->al[i].value);
    BcMod *tm = t && *t && !sp_streq(t, f) ? bc_mod(b, t, 0) : NULL;
    if (!tm || tm->builtin_reopen || bc_aliased(b, t)) { free(t); continue; }
    b->al[i].to = t;
  }
  for (int i = 0; i < b->nal; i++) {
    if (!b->al[i].to) continue;
    BcMod *fm = bc_mod(b, b->al[i].from, 0);
    if (fm) {
      BcMod *tm = bc_mod(b, b->al[i].to, 0);
      if (fm->dyn_consts) tm->dyn_consts = 1;
      if (fm->const_missing) tm->const_missing = 1;
      if (fm->inst_const_missing) tm->inst_const_missing = 1;
    }
  }
  int nd = b->defs.cap;
  char **add = NULL; int nadd = 0;
  for (int i = 0; i < nd; i++) {
    const char *d = b->defs.slots[i];
    char *r = d && strstr(d, "::") ? bc_canon(b, d) : NULL;
    if (!r) continue;
    add = sp_xrealloc(add, sizeof *add * (size_t)(nadd + 1));
    add[nadd++] = r;
  }
  for (int i = 0; i < nadd; i++) { bc_define(b, add[i]); free(add[i]); }
  free(add);
}

/* After the first walk: the namespaces and constants it credited to an alias. */
static void bc_mark_aliased(Bc *b) {
  for (int i = 0; i < b->nmods; i++) {
    BcMod *m = &b->mods[i];
    char *cn = bc_canon(b, m->name);
    if (cn) { free(cn); continue; }   /* (followed: bc_follow_aliases) */
    int al = bc_aliased(b, m->name);
    if (!al) continue;
    m->aliased = 1;
    if (m->dyn_consts) b->global_unknown = 1;
    if (al > 0) bc_alias_seen(b);
  }
  for (int i = 0; i < b->defs.cap; i++) {
    const char *d = b->defs.slots[i];
    const char *leaf = d ? strrchr(d, ':') : NULL;
    if (!leaf || leaf - d < 2) continue;
    char *ns = sp_xstrdup(d);
    ns[leaf - d - 1] = 0;
    char *cn = bc_canon(b, ns);
    if (cn) { free(cn); free(ns); continue; }
    int al = bc_aliased(b, ns);
    if (al) bc_alias_const(b, d);
    if (al > 0) bc_alias_seen(b);
    free(ns);
  }
}

static void bc_walk(Bc *b, int id, const char *self, int mode);

static void bc_walk_kids(Bc *b, int id, const char *self, int mode) {
  const NodeTable *nt = b->nt;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) bc_walk(b, _ch, self, mode); }
}

static int bc_push(Bc *b, const char *full) {
  if (b->ncref >= 64) { b->give_up = 1; return 0; }
  b->cref[b->ncref++] = full;
  return 1;
}

/* Whether CRuby could call a const_missing for a miss looked up from cref
   `top`: one defined on it or a superclass (class methods are inherited),
   or one spinel cannot place (written elsewhere than `def self.const_missing`
   in a body, or a class whose superclass or extends it does not know). */
static int bc_const_missing_reaches(Bc *b, const char *top) {
  if (!b->has_const_missing) return 0;
  if (b->cm_unattributed) return 1;
  const char *k = top;
  for (int g = 0; k && *k && g < 64; g++) {
    BcMod *m = bc_mod(b, k, 0);
    if (!m) return 1;
    if (m->const_missing) return 1;
    if (m->super_unknown || m->ext_unknown) return 1;
    /* an extended module's instance const_missing is a class method here */
    for (int e = 0; e < m->next; e++) {
      BcMod *x = bc_mod(b, m->ext[e], 0);
      if (!x || x->inst_const_missing || x->inc_unknown || x->ninc > 0) return 1;
    }
    k = m->super;
  }
  return 0;
}

/* The const_missing a miss looked up from cref `top` calls, when it is
   sure: a `def self.const_missing` on top or a superclass, with nothing
   unknown before it (no class an extend or a superclass the model cannot
   follow, no extended module that may bring one). */
static int bc_const_missing_sure(Bc *b, const char *top, BcMod **owner) {
  if (!b->has_const_missing || b->cm_unattributed || !top || !*top || *top == '?' || *top == '#') return 0;
  const char *k = top;
  for (int g = 0; k && *k && g < 64; g++) {
    BcMod *m = bc_mod(b, k, 0);
    if (!m || m->super_unknown || m->ext_unknown || m->aliased) return 0;
    if (m->const_missing) { *owner = m; return 1; }
    for (int e = 0; e < m->next; e++) {
      BcMod *x = bc_mod(b, m->ext[e], 0);
      if (!x || x->inst_const_missing || x->inc_unknown || x->ninc > 0) return 0;
    }
    k = m->super;
  }
  return 0;
}

/* A bare read of a name defined nowhere, from a cref whose const_missing is
   sure: CRuby calls `top.const_missing(:n)`, and the read becomes that call.
   A read the load runs (not in a method) does so only once the walk, in
   the program's order, has passed the hook's definition. */
static int bc_missing_call(Bc *b, int id, const char *n) {
  NodeTable *nt = (NodeTable *)b->nt;
  const char *top = b->cref[b->ncref - 1];
  BcMod *owner = NULL;
  if (is_toplevel_const_name(n) || bc_has(&b->nested, n) || bc_has(&b->defs, n) || !bc_const_missing_sure(b, top, &owner)) return 0;
  if (!b->in_def && !owner->cm_seen) return 0;
  char *hit = NULL;
  int r = bc_lookup(b, n, &hit);
  free(hit);
  if (r != 0) return 0;
  long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
  /* the receiver: ::A::B for top "A::B" */
  int recv = -1;
  char seg[256];
  for (const char *p = top; *p; ) {
    const char *e = strstr(p, "::");
    size_t len = e ? (size_t)(e - p) : strlen(p);
    if (len >= sizeof seg) return 0;
    memcpy(seg, p, len); seg[len] = 0;
    int cp = nt_new_node(nt, "ConstantPathNode");
    if (cp < 0) return 0;
    nt_node_set_str(nt, cp, "name", seg);
    nt_node_set_ref(nt, cp, "parent", recv);
    if (ln) nt_node_set_int(nt, cp, "node_line", ln);
    if (fl) nt_node_set_int(nt, cp, "node_file", fl);
    recv = cp;
    p = e ? e + 2 : p + len;
  }
  int sym = nt_new_node(nt, "SymbolNode"), args = nt_new_node(nt, "ArgumentsNode");
  if (recv < 0 || sym < 0 || args < 0) return 0;
  nt_node_set_str(nt, sym, "value", n);
  nt_node_set_arr(nt, args, "arguments", &sym, 1);
  int all[2] = { sym, args };
  for (int k = 0; k < 2; k++) {
    if (ln) nt_node_set_int(nt, all[k], "node_line", ln);
    if (fl) nt_node_set_int(nt, all[k], "node_file", fl);
  }
  nt_node_reset(nt, id, "CallNode");
  if (ln) nt_node_set_int(nt, id, "node_line", ln);
  if (fl) nt_node_set_int(nt, id, "node_file", fl);
  nt_node_set_str(nt, id, "name", "const_missing");
  nt_node_set_ref(nt, id, "receiver", recv);
  nt_node_set_ref(nt, id, "arguments", args);
  nt_node_set_ref(nt, id, "block", -1);
  return 1;
}

/* Mode 2: one bare read */
static void bc_check(Bc *b, int id, int in_defined) {
  const NodeTable *nt = b->nt;
  const char *n = nt_str(nt, id, "name");
  if (n && !in_defined && bc_missing_call(b, id, n)) return;
  if (!n || !(bc_has(&b->nested, n) || bc_has(&b->sg_held, n)) || bc_has(&b->defs, n) || is_toplevel_const_name(n)) return;
  char *hit = NULL;
  int r = bc_lookup(b, n, &hit);
  free(hit);
  if (r != 0) return;
  if (in_defined) {
    /* defined?(X) answers nil, as for a name defined nowhere */
    nt_set_str((NodeTable *)nt, id, "name", "SpinelNoSuchConstant__");
    comp_node_set_class(b->c, id, CLASS_REF_NONE);
    return;
  }
  const char *top = b->cref[b->ncref - 1];
  /* With no const_missing to take the miss, CRuby raises NameError when the
     read runs, and only then: a method that reads the name and is never
     called runs fine (a ruby/spec fixture, a library's unused code). The read
     becomes that raise, `(raise NameError, "uninitialized constant ..."; nil)`,
     as an unresolved call raises NoMethodError when it runs. */
  if (!bc_const_missing_reaches(b, top) && *top != '?') {
    NodeTable *wnt = (NodeTable *)nt;
    char nmsg[600];
    if (*top) snprintf(nmsg, sizeof nmsg, "uninitialized constant %s::%s", top, n);
    else snprintf(nmsg, sizeof nmsg, "uninitialized constant %s", n);
    long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
    int rc = nt_new_node(wnt, "CallNode");
    if (rc < 0 || !name_error_raise(wnt, rc, nmsg, ln, fl)) return;
    int nl = nt_new_node(wnt, "NilNode"), st = nt_new_node(wnt, "StatementsNode");
    if (nl < 0 || st < 0) return;
    int body[2] = { rc, nl };
    nt_node_set_arr(wnt, st, "body", body, 2);
    int all[2] = { nl, st };
    for (int k = 0; k < 2; k++) {
      if (ln) nt_node_set_int(wnt, all[k], "node_line", ln);
      if (fl) nt_node_set_int(wnt, all[k], "node_file", fl);
    }
    nt_node_reset(wnt, id, "ParenthesesNode");
    if (ln) nt_node_set_int(wnt, id, "node_line", ln);
    if (fl) nt_node_set_int(wnt, id, "node_file", fl);
    nt_node_set_ref(wnt, id, "body", st);
    /* (what it was, for a Class.new whose superclass it is: the call
       never runs, desugar_class_new_blocks) */
    nt_node_set_int(wnt, id, "const_miss_raise", 1);
    return;
  }
  /* the program's own definitions of the name, for the message */
  char where[512]; where[0] = 0;
  for (int i = 0; i < b->defs.cap; i++) {
    const char *d = b->defs.slots[i];
    if (!d) continue;
    const char *leaf = strrchr(d, ':');
    if (!leaf || !sp_streq(leaf + 1, n)) continue;
    size_t wl = strlen(where);
    if (wl > 400) break;
    snprintf(where + wl, sizeof where - wl, "%s%s", wl ? ", " : "", d);
  }
  char msg[1400];
  const char *cm = b->has_const_missing
    ? "; CRuby then calls const_missing (or raises NameError), which spinel does not follow here" : "";
  if (*top)
    snprintf(msg, sizeof msg, "uninitialized constant %s::%s (NameError): the program defines it only as %s, "
             "which CRuby's lookup from %s (its lexical scope, then its ancestors) does not reach%s",
             top, n, where, top, cm);
  else
    snprintf(msg, sizeof msg, "uninitialized constant %s (NameError): the program defines it only as %s, "
             "which CRuby's lookup from the top level does not reach%s", n, where, cm);
  unsupported_feature(b->c, id, msg);
}

/* `P::n` from a namespace P the program defines: CRuby looks n up in P and
   P's ancestors, but not in Object (nor, for a module, past it), so a
   top-level constant is not P::n. Whether n is there: BC_FOUND, BC_UNSURE,
   or 0. */
static int bc_scoped_lookup(Bc *b, const char *p, const char *n) {
  if (b->global_unknown || bc_has(&b->unknown_set, n)) return BC_UNSURE;
  BcSet seen = {0}; char *hit = NULL;
  bc_add(&seen, "");
  int r = bc_anc(b, p, n, &seen, &hit, 0);
  BcMod *m = bc_mod(b, p, 0);
  if (m && m->is_module != 1) r = bc_merge(r, bc_anc_object(b, n, &seen, &hit, 0));
  bc_set_free(&seen); free(hit);
  if (r != 0) return r;
  for (int i = 0; i < b->unknown_inc.cap; i++) {
    if (!b->unknown_inc.slots[i]) continue;
    BcSet s2 = {0}; char *h2 = NULL;
    int r2 = bc_anc(b, b->unknown_inc.slots[i], n, &s2, &h2, 1);
    bc_set_free(&s2); free(h2);
    if (r2 != 0) return BC_UNSURE;
  }
  return 0;
}

/* defined?(P::n) (or a longer path) whose head resolves: a segment that the
   namespace before it does not hold answers nil, though a constant of that
   leaf name exists elsewhere (defined?(Mod::String) is nil in CRuby). The
   segment is renamed to one defined nowhere, as bc_check does a bare one. */
static void bc_check_scoped(Bc *b, int v) {
  const NodeTable *nt = b->nt;
  int par = nt_ref(nt, v, "parent");
  const char *nm = nt_str(nt, v, "name");
  if (par < 0 || !nm) return;
  if (nt_kind(nt, par) == NK_ConstantPathNode) {
    bc_check_scoped(b, par);
    if (nt_name_is(nt, par, SYM_NO_SUCH_CONST)) return;
  }
  char *p = bc_resolve(b, par);
  if (p && *p && p[0] != '?' && p[0] != '#' && bc_mod(b, p, 0) && bc_scoped_lookup(b, p, nm) == 0) {
    nt_set_str((NodeTable *)nt, v, "name", "SpinelNoSuchConstant__");
    comp_node_set_class(b->c, v, CLASS_REF_NONE);
  }
  free(p);
}

static void bc_walk(Bc *b, int id, const char *self, int mode) {
  const NodeTable *nt = b->nt;
  if (id < 0 || b->give_up) return;
  const char *ty = nt_type(nt, id);
  NodeKind k = nt_kind(nt, id);
  if (!ty) return;
  const char *top = b->cref[b->ncref - 1];
  if (nt_is_class_or_mod_kind(k)) {
    int is_mod = k == NK_ModuleNode;
    int cp = nt_ref(nt, id, "constant_path");
    NodeKind cpk = nt_kind(nt, cp);
    char *full = NULL;
    if (cpk == NK_ConstantReadNode) {
      const char *nm = nt_key_name(nt, cp);
      full = nm ? (top[0] == '?' ? sp_xstrdup("?") : (sp_streq(nm, "Object") && !*top ? sp_xstrdup("") : bc_join(top, nm))) : NULL;
    }
    else if (cpk == NK_ConstantPathNode) {
      full = bc_resolve(b, cp);
      if (mode == 2) bc_walk(b, nt_ref(nt, cp, "parent"), self, mode);
    }
    if (mode != 0) bc_canon_in(b, &full);
    int al = mode != 0 ? bc_aliased(b, full) : 0;
    if (al) { free(full); full = NULL; }
    if (al > 0) bc_alias_seen(b);
    if (!full) full = sp_xstrdup("?");
    bc_own(b, full);
    if (full[0] != '?') {
      if (mode == 0 && *full) {
        bc_define(b, full);
        BcMod *m = bc_mod(b, full, 1);
        m->is_module = is_mod;
        if (!strchr(full, ':') && is_toplevel_const_name(full)) m->builtin_reopen = 1;
      }
      int sc = is_mod ? -1 : nt_ref(nt, id, "superclass");
      if (sc >= 0) {
        /* a superclass constant is resolved where the header runs, by the
           load record (class_superclass_missing), not checked here */
        if (mode != 2 || !bc_is_const_node(nt, sc)) bc_walk(b, sc, self, mode);
        if (mode == 1 && *full) {
          BcMod *m = bc_mod(b, full, 1);
          char *s = NULL;
          int known = bc_is_const_node(nt, sc) ? (s = bc_resolve(b, sc)) != NULL : bc_anon_super(b, sc, &s);
          if (!known) m->super_unknown = 1;
          else if (s && !m->super) m->super = s;
          else free(s);
        }
      }
    }
    if (bc_push(b, full)) {
      bc_walk(b, nt_ref(nt, id, "body"), full, mode);
      b->ncref--;
    }
    return;
  }
  if (k == NK_SingletonClassNode) {
    int ex = nt_ref(nt, id, "expression");
    bc_walk(b, ex, self, mode);
    NodeKind ek = nt_kind(nt, ex);
    char buf[600];
    if (ek == NK_SelfNode && self && self[0] != '#' && self[0] != '?')
      snprintf(buf, sizeof buf, "#<Class:%s>", self);
    else snprintf(buf, sizeof buf, "#<Class:?>");
    char *mk = bc_own(b, sp_xstrdup(buf));
    if (bc_push(b, mk)) {
      bc_walk(b, nt_ref(nt, id, "body"), mk, mode);
      b->ncref--;
    }
    return;
  }
  if (k == NK_DefNode) {
    const char *nm = nt_str(nt, id, "name");
    int rv = nt_ref(nt, id, "receiver");
    NodeKind rk = nt_kind(nt, rv);
    /* (in program order: a read the load runs after it finds it defined) */
    if (mode == 2 && nm && sp_streq(nm, "const_missing") && rk == NK_SelfNode && self && *self && *self != '?') {
      BcMod *cm = bc_mod(b, self, 0);
      if (cm) cm->cm_seen = 1;
    }
    if (mode == 0 && nm && sp_streq(nm, "const_missing")) {
      b->has_const_missing = 1;
      /* `def self.const_missing` in a class or module body: that class's */
      const char *cur = b->cref[b->ncref - 1];
      if (rk == NK_SelfNode && self && *self && *self != '?') {
        BcMod *cm = bc_mod(b, self, 1);
        if (cm) cm->const_missing = 1; else b->cm_unattributed = 1;
      }
      /* an instance `def const_missing` in a module body reaches the classes
         that extend the module */
      else if (rv < 0 && cur && *cur && *cur != '?') {
        BcMod *cm = bc_mod(b, cur, 1);
        if (cm) cm->inst_const_missing = 1; else b->cm_unattributed = 1;
      }
      else b->cm_unattributed = 1;
    }
    const char *ds = (rk == NK_SelfNode) ? self : NULL;
    b->in_def++;
    bc_walk(b, nt_ref(nt, id, "parameters"), ds, mode);
    bc_walk(b, nt_ref(nt, id, "body"), ds, mode);
    b->in_def--;
    return;
  }
  if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
      k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode ||
      k == NK_ConstantTargetNode) {
    const char *nm = nt_str(nt, id, "name");
    char *full = (nm && top[0] != '?') ? bc_join(top, nm) : NULL;
    if (mode == 0 && full) bc_define(b, full);
    int v = nt_ref(nt, id, "value");
    int am = 0;
    int anon = bc_anon_class_call(nt, v, &am);
    if (mode == 0 && !anon) {
      if (full && bc_has(&b->written, full)) bc_add(&b->written_again, full);
      if (full) bc_add(&b->written, full);
      else if (nm) bc_add(&b->written_leaf, nm);
      /* a top-level constant written a constant: maybe a namespace's alias */
        if (full && !*top && k == NK_ConstantWriteNode && bc_is_const_node(nt, v)) {
        b->al = sp_xrealloc(b->al, sizeof *b->al * (size_t)(b->nal + 1));
        b->al[b->nal].from = sp_xstrdup(full); b->al[b->nal].to = NULL;
        b->al[b->nal].id = id; b->al[b->nal].value = v;
        b->al[b->nal].opened = bc_mod(b, full, 0) != NULL;   /* a body under the name before it */
        b->nal++;
      }
    }
    if (full && anon) {
      /* X = Class.new(S) do .. end: the block's self is X (its cref is not) */
      char *own = bc_own(b, full);
      full = NULL;
      if (mode == 1) {
        BcMod *m = bc_mod(b, own, 1);
        m->is_module = am;
        char *s = NULL;
        if (!am) {
          if (!bc_anon_super(b, v, &s)) m->super_unknown = 1;
          else if (s && !m->super) m->super = s;
          else free(s);
        }
      }
      bc_walk(b, nt_ref(nt, v, "receiver"), self, mode);
      bc_walk(b, nt_ref(nt, v, "arguments"), self, mode);
      bc_walk(b, nt_ref(nt, v, "block"), own, mode);
      return;
    }
    free(full);
    bc_walk_kids(b, id, self, mode);
    return;
  }
  if (nt_is_const_path_kind(k) && k != NK_ConstantPathNode) {
    /* A::X = v / A::X ||= v / a ConstantPathTargetNode */
    int tg = k == NK_ConstantPathTargetNode ? id : nt_ref(nt, id, "target");
    if (mode != 2 && tg >= 0) {
      char *full = bc_resolve(b, tg);
      int vv = tg == id ? -1 : nt_ref(nt, id, "value"), am = 0;
      if (mode == 0 && full && *full) bc_define(b, full);
      /* `self::X = v`, `obj::X = v`: X may be in any namespace */
      if (mode == 0 && !full && nt_str(nt, tg, "name")) bc_add(&b->unknown_set, nt_str(nt, tg, "name"));
      if (mode == 0 && full && *full && !bc_anon_class_call(nt, vv, &am)) {
        if (bc_has(&b->written, full)) bc_add(&b->written_again, full);
        bc_add(&b->written, full);
      }
      if (mode == 1 && full) {
        char *par = sp_xstrdup(full), *cut = NULL;
        for (char *q = par; (q = strstr(q, "::")); q += 2) cut = q;
        if (cut) { *cut = 0; if (bc_aliased(b, par)) { bc_alias_const(b, full); bc_alias_seen(b); } }
        free(par);
      }
      free(full);
    }
    if (tg == id) { bc_walk(b, nt_ref(nt, id, "parent"), self, mode); return; }
    if (tg >= 0) bc_walk(b, nt_ref(nt, tg, "parent"), self, mode);
    bc_walk(b, nt_ref(nt, id, "value"), self, mode);
    return;
  }
  if (k == NK_DefinedNode) {
    int v = nt_ref(nt, id, "value");
    NodeKind vk = nt_kind(nt, v);
    if (mode == 0 && vk == NK_ConstantPathNode) b->scoped_defined = 1;
    if (mode == 2 && vk == NK_ConstantReadNode) { bc_check(b, v, 1); return; }
    if (mode == 2 && vk == NK_ConstantPathNode) {
      /* defined?(X::Y) is nil, not NameError, when the head X is unreachable */
      int head = v;
      while (head >= 0 && nt_kind(nt, head) == NK_ConstantPathNode)
        head = nt_ref(nt, head, "parent");
      if (head >= 0 && nt_kind(nt, head) == NK_ConstantReadNode) {
        bc_check(b, head, 1);
        if (!nt_name_is(nt, head, SYM_NO_SUCH_CONST)) bc_check_scoped(b, v);
        return;
      }
    }
    bc_walk_kids(b, id, self, mode);
    return;
  }
  if (k == NK_ConstantReadNode) {
    if (mode == 2) bc_check(b, id, 0);
    return;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    int rv = nt_ref(nt, id, "receiver");
    NodeKind rk = nt_kind(nt, rv);
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    int on_self = rv < 0 || (rk == NK_SelfNode);
    /* the receiver a module-level call (include, const_set) acts on */
    char *target = NULL; int target_known = 0;
    if (on_self) { target = self ? sp_xstrdup(self) : NULL; target_known = self != NULL && self[0] != '?'; }
    else if (bc_is_const_node(nt, rv) && (mode == 0 || mode == 1)) {
      target = bc_resolve(b, rv); target_known = target != NULL;
      if (mode != 0) bc_canon_in(b, &target);
    }
    if (target && target[0] == '?') target_known = 0;
    /* A C extension's declarations, which desugar_cext_decls grafts as classes, modules and constants only after
       this pass: what they define is defined here too (`module Made` opened first, then Made::Error from C) */
    if (mode == 0 && rv < 0 && nm && !strncmp(nm, "__cext_", 7) && ac >= 1) {
      int mod = sp_streq(nm, "__cext_module");
      const char *cn = bc_sym_arg(nt, av[0]);
      if (cn && (mod || sp_streq(nm, "__cext_class") || sp_streq(nm, "__cext_reference"))) {
        bc_define(b, cn);
        if (mod || sp_streq(nm, "__cext_class")) bc_mod(b, cn, 1)->is_module = mod;
      }
      else if (cn && sp_streq(nm, "__cext_constant") && ac >= 2 && bc_sym_arg(nt, av[1])) {
        char *full = sp_streq(cn, "Object") ? sp_xstrdup(bc_sym_arg(nt, av[1])) : bc_join(cn, bc_sym_arg(nt, av[1]));
        bc_define(b, full);
        free(full);
      }
    }
    /* and the ancestry they give: a class's superclass, a module an extension includes or extends with, whose
       constants the class then answers (`Opened::Child::LIMIT` from Opened::Parent) */
    if (mode == 1 && rv < 0 && nm && ac >= 2 && bc_sym_arg(nt, av[0]) && bc_sym_arg(nt, av[1])) {
      const char *cn = bc_sym_arg(nt, av[0]), *other = bc_sym_arg(nt, av[1]);
      if (sp_streq(nm, "__cext_class")) {
        BcMod *m = bc_mod(b, cn, 1);
        if (!m->super) m->super = sp_xstrdup(other);
      }
      else if (sp_streq(nm, "__cext_include") || sp_streq(nm, "__cext_extend")) {
        /* (Object's includes are the top level's, which the lookup keys "", as `class Object; include M; end` does) */
        BcMod *m = bc_mod(b, sp_streq(nm, "__cext_include") && sp_streq(cn, "Object") ? "" : cn, 1);
        if (sp_streq(nm, "__cext_extend")) { m->ext = sp_xrealloc(m->ext, sizeof(char *) * (size_t)(m->next + 1)); m->ext[m->next++] = sp_xstrdup(other); }
        else { m->inc = sp_xrealloc(m->inc, sizeof(char *) * (size_t)(m->ninc + 1)); m->inc[m->ninc++] = sp_xstrdup(other); }
      }
    }
    int a0 = 0;
    const char *m2 = call_sent_name(nt, id, &a0);
    if (mode == 0 && m2 && sp_streq(m2, "const_set") && ac > a0) {
      const char *cn = bc_sym_arg(nt, av[a0]);
      if (cn && target_known) {
        char *full = bc_join(target, cn);
        bc_define(b, full);
        free(full);
      }
      else if (cn) bc_add(&b->unknown_set, cn);
      else if (target_known) bc_mod(b, target, 1)->dyn_consts = 1;
      else b->global_unknown = 1;
    }
    /* `Al.include M`, `Al.const_set(:X, v)`: on a receiver not known */
    int al = 0;
    if (mode == 1 && target_known && *target && m2 &&
        (sp_streq(m2, "include") || sp_streq(m2, "prepend") || sp_streq(m2, "extend") || sp_streq(m2, "const_set") ||
         sp_streq(m2, "class_eval") || sp_streq(m2, "module_eval") || sp_streq(m2, "class_exec") ||
         sp_streq(m2, "module_exec")) && (al = bc_aliased(b, target)) != 0) {
      target_known = 0;
      if (sp_streq(m2, "const_set") && ac > a0) {
        const char *cn = bc_sym_arg(nt, av[a0]);
        if (cn) bc_add(&b->unknown_set, cn);
        else b->global_unknown = 1;
      }
      if (al > 0) bc_alias_seen(b);
    }
    if (mode == 1 && m2 && (sp_streq(m2, "include") || sp_streq(m2, "prepend") || sp_streq(m2, "extend"))) {
      int ext = sp_streq(m2, "extend");
      for (int i = a0; i < ac; i++) {
        char *mn = bc_is_const_node(nt, av[i]) ? bc_resolve(b, av[i]) : NULL;
        if (target_known) {
          int sing = target[0] == '#' && !strstr(target, ">::");
          char inner[600];
          snprintf(inner, sizeof inner, "%s", sing ? target + 8 : target);
          if (sing) { size_t il = strlen(inner); if (il && inner[il - 1] == '>') inner[il - 1] = 0; }
          if (sing && ext) { free(mn); continue; }   /* a singleton's singleton */
          BcMod *m = bc_mod(b, inner, 1);
          if (sp_streq(m2, "prepend")) { if (sing) m->ext_prepends = 1; else m->prepends = 1; }
          if (ext || sing) {
            if (!mn) m->ext_unknown = 1;
            else { m->ext = sp_xrealloc(m->ext, sizeof(char *) * (size_t)(m->next + 1)); m->ext[m->next++] = mn; mn = NULL; }
          }
          else {
            if (!mn) m->inc_unknown = 1;
            else { m->inc = sp_xrealloc(m->inc, sizeof(char *) * (size_t)(m->ninc + 1)); m->inc[m->ninc++] = mn; mn = NULL; }
          }
        }
        else if (ext) b->ext_global_unknown = 1;
        else if (mn) bc_add(&b->unknown_inc, mn);
        else b->global_unknown = 1;
        free(mn);
      }
    }
    free(target);
    /* the block's self: class_eval and its kin rebind it to the receiver,
       define_method to an instance; any other block may be instance_eval'd
       by the method it is passed to */
    const char *bself = NULL;
    char *bown = NULL;
    if (nm && is_eval_exec_family(nm)) {
      if (on_self) bself = self;
      else if (bc_is_const_node(nt, rv)) {
        bown = bc_resolve(b, rv);
        if (mode != 0) bc_canon_in(b, &bown);
        bself = bown ? bc_own(b, bown) : NULL;
        if (mode != 0 && bc_aliased(b, bself)) bself = "?";
      }
    }
    bc_walk(b, rv, self, mode);
    bc_walk(b, args, self, mode);
    if (nm && sp_streq(nm, "refine") && on_self) {
      /* a refine block runs with the refinement pushed onto the cref,
         whose ancestors are the refined class's: not modelled */
      if (bc_push(b, "?")) {
        bc_walk(b, nt_ref(nt, id, "block"), NULL, mode);
        b->ncref--;
      }
      return;
    }
    bc_walk(b, nt_ref(nt, id, "block"), bself, mode);
    return;
  }
  bc_walk_kids(b, id, self, mode);
}

void refuse_unreachable_bare_constants(Compiler *c) {
  Bc *b = sp_xcalloc(1, sizeof *b);
  b->c = c;
  b->nt = c->nt;
  b->cref[0] = "";
  b->ncref = 1;
  /* each pass reads every file's tree */
  int nr = nt_nroots(c->nt);
  for (int r = 0; r < nr; r++) bc_walk(b, nt_root(c->nt, r), "", 0);
  bc_follow_aliases(b);
  bc_mark_aliased(b);
  if ((b->nested.n > 0 || b->sg_held.n > 0 || b->scoped_defined || b->has_const_missing) && !b->give_up) {
    for (int r = 0; r < nr; r++) { b->ncref = 1; bc_walk(b, nt_root(c->nt, r), "", 1); }
    for (int r = 0; r < nr && !b->give_up; r++) { b->ncref = 1; bc_walk(b, nt_root(c->nt, r), "", 2); }
  }
  bc_set_free(&b->defs); bc_set_free(&b->nested); bc_set_free(&b->sg_held);
  bc_set_free(&b->unknown_set); bc_set_free(&b->unknown_inc); bc_set_free(&b->builtin_held);
  bc_set_free(&b->written); bc_set_free(&b->written_leaf); bc_set_free(&b->written_again);
  for (int i = 0; i < b->nal; i++) { free(b->al[i].from); free(b->al[i].to); }
  free(b->al);
  for (int i = 0; i < b->nmods; i++) {
    BcMod *m = &b->mods[i];
    free(m->name); free(m->super);
    for (int k = 0; k < m->ninc; k++) free(m->inc[k]);
    for (int k = 0; k < m->next; k++) free(m->ext[k]);
    free(m->inc); free(m->ext);
  }
  free(b->mods);
  free(b->modix);
  for (int i = 0; i < b->nstrs; i++) free(b->strs[i]);
  free(b->strs);
  free(b);
}

/* Is class or module `cls` in class k's chain: k, a superclass, or a
   module one of them includes? */
static int ssc_in_chain(Compiler *c, int k, int cls) {
  for (int d = 0; k >= 0 && k < c->nclasses && d < 64; k = c->classes[k].parent, d++)
    if (comp_mixes_in(c, k, cls, 0)) return 1;
  return 0;
}
/* Can the receiver of a call on class k run a `def self.nm` that an
   instance method makes (sg_self_in_method)? Its class is in k's chain.
   For a bare or self call, self can also be an instance of a subclass of
   k, so a def in a subclass counts too. An explicit receiver typed k holds
   only k's instances (a value that can hold a subclass is typed poly). */
static int ssc_def_reaches(Compiler *c, int k, const char *nm, int self_call) {
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *sp = &c->scopes[s];
    if (!sp->is_cmethod || !sp->name || !sp_streq(sp->name, nm) || sp->def_node < 0 ||
        !nt_int(c->nt, sp->def_node, "sg_self_in_method", 0)) continue;
    if (sp->class_id >= 0 && (ssc_in_chain(c, k, sp->class_id) || (self_call && ssc_in_chain(c, sp->class_id, k)))) return 1;
  }
  return 0;
}
/* See analyze_internal.h. */
void refuse_self_singleton_calls(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  for (int s = 0; s < c->nscopes && !any; s++)
    any = c->scopes[s].is_cmethod && c->scopes[s].def_node >= 0 && nt_int(nt, c->scopes[s].def_node, "sg_self_in_method", 0);
  if (!any) return;
  for (int id = comp_kind_first(c, NK_CallNode); id >= 0; id = comp_kind_next(c, id)) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), sc = c->nscope[id], k = -1;
    if (!nm) continue;
    int self_call = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    if (recv >= 0) { TyKind rt = comp_ntype(c, recv); if (ty_is_object(rt)) k = ty_object_class(rt); }
    else if (sc >= 0 && c->scopes[sc].class_id >= 0 && !c->scopes[sc].is_cmethod) k = c->scopes[sc].class_id;
    if (k < 0) continue;
    /* Refused also with an instance method of the name: the compiled call
       runs it, but an instance that ran the def runs its own method. */
    if (!ssc_def_reaches(c, k, nm, self_call)) {
      if (call_target(c, id, k, nm, CT_METHODS, NULL) >= 0) continue;
      int cm = call_target(c, id, k, nm, CT_CMETHOD, NULL);
      if (cm < 0 || c->scopes[cm].def_node < 0 || !nt_int(nt, c->scopes[cm].def_node, "sg_self_in_method", 0)) continue;
    }
    unsupported_feature(c, id, "singleton method on self inside an instance method: self is whichever instance runs it, "
                               "and a compiled class cannot give one object a method of its own");
  }
}

void analyze_scope_caches_free(const Compiler *c) {
  if (!c) return;
  if (g_cwk.nt == c->nt) {
    free(g_cwk.key); free(g_cwk.id);
    memset(&g_cwk, 0, sizeof g_cwk);
  }
  if (g_umk_c == c || g_umk_nt == c->nt) {
    free(g_umk_tab); g_umk_tab = NULL;
    g_umk_cap = g_umk_used = g_umk_count = 0;
    g_umk_c = NULL; g_umk_nt = NULL; g_umk_edits = 0;
    memset(&g_umk_stamp, 0, sizeof g_umk_stamp);
  }
  for (int i = 0; i < g_nalias_pending; i++) {
    free(g_alias_pending[i].name);
    free(g_alias_pending[i].target);
  }
  free(g_alias_pending); g_alias_pending = NULL; g_nalias_pending = g_calias_pending = 0;
  if (sbs_nt == c->nt) {
    free(sbs_ids); sbs_ids = NULL;
    sbs_n = sbs_cap = sbs_scanned = 0; sbs_nt = NULL;
  }
  if (rcv_c == c || rcv_nt == c->nt) {
    anh_free(&rcv_names); memset(&rcv_names, 0, sizeof rcv_names);
    free(rcv_first); free(rcv_next); free(rcv_cv);
    rcv_first = rcv_next = NULL; rcv_cv = NULL; rcv_cap = 0;
    rcv_c = NULL; rcv_nt = NULL; rcv_ntc = rcv_nscopes = -1; rcv_gen = rcv_ver = 0;
  }
  if (g_esc_nt == c->nt) {
    anh_free(&g_esc_names); memset(&g_esc_names, 0, sizeof g_esc_names);
    g_esc_nt = NULL; g_esc_cnt = -1; g_esc_edits = 0;
    memset(&g_esc_stamp, 0, sizeof g_esc_stamp);
  }
}
