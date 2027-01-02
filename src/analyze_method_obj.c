/* analyze_method_obj.c -- Builtin/super/missing Method & UnboundMethod
 * object synthesis and implicit conversion method_missing desugaring,
 * split out of analyze.c. */
#include "analyze_method_obj.h"
#include "analyze_reach.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "sp_strtab.h"
#include "holder.h"
#include "analyze_nullable.h"

/* How many positional arguments the program passes a `method(:sym)` value
   through Method#call / #() / #[] / #===: the count when every such site
   agrees, BAM_VARIADIC when they differ or one passes a splat, and -1 when
   there is none, or a site passes a keyword hash or a block. The receiver is
   resolved the way the Method machinery resolves it (method_recv_node), so
   `m = s.method(:x); m.call(1, 2)` counts with `s.method(:x).call(1, 2)`. A
   synthesized wrapper takes that many parameters and forwards them: with the
   one __bam_r parameter it had, `[3, 1, 2].method(:rotate).call(2)`
   answered rotate's default (the argument fell off the C cast on a native
   target, and is a signature-mismatch trap on wasm32). A variadic one takes
   a rest and splats it into the builtin: with a fixed count,
   `pm = method(:puts); pm.call(*[1, 2])` printed only 1 and
   `m.call(*[6])` on `"ab".method(:center)` passed center nothing.
   *passed is set when the program also passes the Method as a block
   (`a.map(&4.method(:fdiv))`, or `&m` on a local holding it): the block's
   call is no site here. */
enum { BAM_VARIADIC = -2 };

/* The sites bam_call_argc counts, resolved once per desugar_builtin_method_obj
   run: which Method nodes the receiver of each Method#call / #[] / #=== and
   each block argument can hold (method_recv_nodes) does not depend on the
   Method being sized, and asking it again per Method walked the program once
   for each of them. A runtime name's send on a boxed receiver makes a Method
   per name the program defines (desugar_dynamic_method), and every wrapper
   made for one changed the tree, so each of those walks rebuilt the indexes
   over it as well: one `public_send(*args)` in a Rails program took a
   fixpoint round hours. Keyed by node: `site` chains a call site under each
   Method node its receiver can hold and under the receiver itself (a
   runtime-name Method's arms are matched by dyn_of), `passed` marks a Method
   node a block argument can hold. Nodes made later in the run (the wrappers)
   are no sites. */
static struct { int n, cap, nodes; int *head, *next_e, *site, *passed;
                int bn, bcap, *bhead, *bnext, *bsite; } bam_tab = { .nodes = -1 };
/* (the `u.bind_call(obj, ...)` sites, chained under each Method node their receiver can hold) */
static void bam_tab_add_bind(int key, int site) {
  if (key < 0 || key >= bam_tab.nodes) return;
  if (bam_tab.bn == bam_tab.bcap) {
    bam_tab.bcap = bam_tab.bcap ? bam_tab.bcap * 2 : 64;
    bam_tab.bnext = sp_xrealloc(bam_tab.bnext, sizeof(int) * (size_t)bam_tab.bcap);
    bam_tab.bsite = sp_xrealloc(bam_tab.bsite, sizeof(int) * (size_t)bam_tab.bcap);
  }
  bam_tab.bsite[bam_tab.bn] = site;
  bam_tab.bnext[bam_tab.bn] = bam_tab.bhead[key];
  bam_tab.bhead[key] = bam_tab.bn++;
}
static void bam_tab_add(int key, int site) {
  if (key < 0 || key >= bam_tab.nodes) return;
  if (bam_tab.n == bam_tab.cap) {
    bam_tab.cap = bam_tab.cap ? bam_tab.cap * 2 : 1024;
    bam_tab.next_e = sp_xrealloc(bam_tab.next_e,
                                 sizeof(int) * (size_t)bam_tab.cap);
    bam_tab.site = sp_xrealloc(bam_tab.site,
                               sizeof(int) * (size_t)bam_tab.cap);
  }
  bam_tab.site[bam_tab.n] = site;
  bam_tab.next_e[bam_tab.n] = bam_tab.head[key];
  bam_tab.head[key] = bam_tab.n++;
}
static void bam_tab_free(void) {
  free(bam_tab.head); free(bam_tab.next_e); free(bam_tab.site); free(bam_tab.passed);
  free(bam_tab.bhead); free(bam_tab.bnext); free(bam_tab.bsite);
  memset(&bam_tab, 0, sizeof bam_tab);
  bam_tab.nodes = -1;
}
/* A site called on a local that holds a run-time name's Method (`m = x.method(name); m.call(2)`): method_recv_nodes
   names only a Method of a written name, so the site is chained under the `method` call the local is written from,
   as one called on it directly is. Counted as called by no site, the wrappers of its arms took no argument, and the
   call raised ArgumentError. */
static void bam_tab_add_dyn(Compiler *c, int recv, int site) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode) return;
  const char *vn = nt_str(nt, recv, "name");
  const Scope *sc = comp_scope_of(c, recv);
  for (int w = an_local_writes_named_first(c, vn); w >= 0; w = an_local_writes_named_next(w)) {
    int val = comp_scope_of(c, w) == sc ? nt_ref(nt, w, "value") : -1, n = 0;
    if (val >= 0 && nt_kind(nt, val) == NK_CallNode && is_bound_method_maker(nt_str(nt, val, "name")) &&
        nt_arr(nt, val, "dyn_send_arms", &n) && n > 0) bam_tab_add(val, site);
  }
}
static void bam_tab_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nn = nt->count;
  bam_tab.nodes = nn;
  bam_tab.head = sp_xmalloc(sizeof(int) * (size_t)(nn > 0 ? nn : 1));
  bam_tab.passed = sp_xcalloc((size_t)(nn > 0 ? nn : 1), 1);
  bam_tab.bhead = sp_xmalloc(sizeof(int) * (size_t)(nn > 0 ? nn : 1));
  for (int i = 0; i < nn; i++) bam_tab.head[i] = bam_tab.bhead[i] = -1;
  NT_FOREACH_KIND(nt, NK_CallNode, bc) {
    const char *bn = nt_str(nt, bc, "name");
    if (!bn || !sp_streq(bn, "bind_call")) continue;
    int br = nt_ref(nt, bc, "receiver");
    if (br < 0) continue;
    int *mns, nmn = method_recv_nodes(c, br, &mns);
    for (int j = 0; j < nmn; j++) {
      int seen = 0;
      for (int i = 0; i < j; i++) if (mns[i] == mns[j]) seen = 1;
      if (!seen) bam_tab_add_bind(mns[j], bc);
    }
    free(mns);
  }
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, ba) {
    int ex = nt_ref(nt, ba, "expression");
    if (ex < 0) continue;
    int *mns, nmn = method_recv_nodes(c, ex, &mns);
    if (ex < nn) ((char *)bam_tab.passed)[ex] = 1;
    for (int j = 0; j < nmn; j++) if (mns[j] >= 0 && mns[j] < nn) ((char *)bam_tab.passed)[mns[j]] = 1;
    free(mns);
  }
  /* A Method made a Proc (to_proc, curry, a composition) is called through
     the Proc, whose calls no site below counts (2: the wrapper of a method
     the program adds to the builtin is sized as a passed one's, a lambda
     of its own arity; a builtin's own keeps its count). Counted as a call
     of none, its wrapper took no argument and dropped what
     `m.to_proc.call(5)` passed. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !(sp_streq(nm, "to_proc") || sp_streq(nm, "curry") || sp_streq(nm, ">>") || sp_streq(nm, "<<"))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;
    int *mns, nmn = method_recv_nodes(c, recv, &mns);
    for (int j = 0; j < nmn; j++)
      if (mns[j] >= 0 && mns[j] < nn && !((char *)bam_tab.passed)[mns[j]]) ((char *)bam_tab.passed)[mns[j]] = 2;
    free(mns);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !(sp_streq(nm, "call") || sp_streq(nm, "[]") || sp_streq(nm, "==="))) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;
    int *mns, nmn = method_recv_nodes(c, recv, &mns);
    bam_tab_add(recv, id);
    for (int j = 0; j < nmn; j++) if (mns[j] != recv) bam_tab_add(mns[j], id);
    free(mns);
    bam_tab_add_dyn(c, recv, id);
    /* (`m.to_proc.call(..)` is a call of m's too: its keywords reach the wrapper) */
    const char *rn = nt_kind(nt, recv) == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
    int rr = rn && sp_streq(rn, "to_proc") && nt_ref(nt, recv, "arguments") < 0 ? nt_ref(nt, recv, "receiver") : -1;
    if (rr >= 0) {
      nmn = method_recv_nodes(c, rr, &mns);
      bam_tab_add(rr, id);
      for (int j = 0; j < nmn; j++) if (mns[j] != rr) bam_tab_add(mns[j], id);
      free(mns);
    }
  }
  /* `case x when m` calls m with x, a site of one argument: kept as
     -2 - x, the subject node */
  NT_FOREACH_KIND(nt, NK_CaseNode, cs) {
    int pred = nt_ref(nt, cs, "predicate");
    if (pred < 0) continue;
    int nw = 0; const int *whens = nt_arr(nt, cs, "conditions", &nw);
    for (int w = 0; w < nw; w++) {
      int wc = 0; const int *conds = nt_arr(nt, whens[w], "conditions", &wc);
      for (int k = 0; k < wc; k++) {
        if (nt_kind(nt, conds[k]) == NK_SplatNode) continue;
        int *mns, nmn = method_recv_nodes(c, conds[k], &mns);
        for (int j = 0; j < nmn; j++) bam_tab_add(mns[j], -2 - pred);
        free(mns);
      }
    }
  }
}
/* Is the value `held` names traced to the captures it may hold? */
static int bam_traced(Compiler *c, int held) {
  int *mns, nmn = method_recv_nodes(c, held, &mns);
  free(mns);
  return held < 0 || nmn > 0;
}
/* May the value `held` names be UnboundMethod capture id: a node traced to it, or one traced to none that is
   typed a method object or not typed at all. A value of any other type is no: a Delegator's `__send__(m, *args)`
   to its target, of a computed name, held every capture before. With `boxed_ok`, a boxed value is no too, as a
   send of bind or bind_call binds no boxed UnboundMethod (it raises NoMethodError). */
static int bam_unbound_held(Compiler *c, int held, int id, int boxed_ok) {
  if (held < 0) return 0;
  int *mns, nmn = method_recv_nodes(c, held, &mns), hit = 0;
  for (int j = 0; j < nmn && !hit; j++) if (mns[j] == id) hit = 1;
  free(mns);
  if (nmn == 0) {
    TyKind t = infer_type(c, held);
    hit = t == TY_METHOD || t == TY_UNKNOWN || (!boxed_ok && t == TY_POLY);
  }
  return hit;
}
/* Can anything run the wrapper of `instance_method` capture id? An UnboundMethod runs only once bound (bind,
   bind_call) or made a method (define_method, define_singleton_method), written or sent (a run-time name may be
   any of them) or captured as a Method, so a wrapper no such site holds is reached by no call, and its body need
   not call the method. `KERNEL_METHOD = Kernel.instance_method(:method)` beside no bind still built Kernel#method
   of any name: an arm, and a wrapper of its own, per method the program defines (a Rails program kept 133 MB of
   C in that one wrapper). */
/* settled: the types are final; before, a bind of a value no node traces may hold any capture, whatever it is typed yet */
static int bam_unbound_unreached(Compiler *c, int id, int settled) {
  const NodeTable *nt = c->nt;
  static const char *const users[] = { "bind", "bind_call", "define_method", "define_singleton_method", NULL };
  static const char *const senders[] = { "send", "__send__", "public_send", "method", "public_method", NULL };
  /* (Kernel#method itself held boxed keeps the empty body: its call is an arm per method of the program) */
  int can = 0;
  const int *cav = nt_call_args(nt, id, &can);
  const char *cs = can > 0 ? nt_str(nt, cav[0], "bam_sym") : NULL;   /* (a retargeted capture's own name) */
  if (!cs) cs = method_sym_arg(c, id);
  int boxed_ok = cs && is_bound_method_maker(cs);
  for (int u = 0; users[u]; u++)
    for (int bc = an_calls_named_first(c, users[u]); bc >= 0; bc = an_calls_named_next(bc)) {
      if (nt_kind(nt, bc) != NK_CallNode) continue;
      int an = 0; const int *av = nt_call_args(nt, bc, &an);
      /* (define_method's Method is its second argument; one of a name alone, or a block, has none) */
      if (u < 2 && !settled && !boxed_ok && !bam_traced(c, nt_ref(nt, bc, "receiver"))) return 0;
      if (u < 2 ? bam_unbound_held(c, nt_ref(nt, bc, "receiver"), id, boxed_ok) : an >= 2 && bam_unbound_held(c, av[1], id, 0))
        return 0;
    }
  for (int u = 0; senders[u]; u++)
    for (int sc = an_calls_named_first(c, senders[u]); sc >= 0; sc = an_calls_named_next(sc)) {
      if (nt_kind(nt, sc) != NK_CallNode) continue;
      int an = 0; const int *av = nt_call_args(nt, sc, &an);
      if (an < 1) continue;
      const char *sn = method_sym_arg(c, sc);
      /* (a sent send passes its own name on: `um.send(:send, :bind_call, x)` binds as a run-time name may) */
      for (int q = 0; sn && senders[q]; q++) if (sp_streq(sn, senders[q])) sn = NULL;
      int k = -1;
      for (int q = 0; sn && users[q]; q++) if (sp_streq(sn, users[q])) k = q;
      if (sn && k < 0) continue;   /* (a name that binds nothing) */
      int recv = nt_ref(nt, sc, "receiver");
      if ((!sn || k < 2) && bam_unbound_held(c, recv, id, 1)) return 0;
      /* (a sent define_method's Method: the argument after the name and the method's) */
      if ((!sn || k >= 2) && u < 3 && an >= 3 && bam_unbound_held(c, av[2], id, 0)) return 0;
    }
  return 1;
}

/* The wrappers bam_unbound_unreached could not clear while a value it asked of was still untyped (a Delegator's
   `__send__(m, *args)` to its target, of a computed name, before the target's type is known), asked again on the
   settled types: one no site may bind runs no call, and its body becomes nil before any C is written for it. */
void bam_unbound_settle(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int mi = 1; mi < c->nscopes; mi++) {
    int def = c->scopes[mi].def_node;
    if (def < 0 || nt_kind(nt, def) != NK_DefNode || !nt_int(nt, def, "bam_unb_late", 0)) continue;
    int site = (int)nt_int(nt, def, "bam_site", 0) - 1;
    if (site < 0 || !bam_unbound_unreached(c, site, 1)) continue;
    int nl = nt_new_node(nt, "NilNode"), body = ast_stmts(nt, &nl, 1);
    comp_grow_node_arrays(c);
    c->nscope[nl] = c->nscope[body] = mi;
    nt_node_set_ref(nt, def, "body", body);
    c->scopes[mi].body = body;
    comp_touch_scope(mi);
    nt_node_set_int(nt, def, "bam_unb_late", 0);
  }
}
/* *out_kw is set when some site passes keywords (a trailing `k: v` or
   `**h`), which the wrapper takes as keywords and hands on as such */
static int bam_call_argc(Compiler *c, int mnode, int *passed, int *out_kw) {
  const NodeTable *nt = c->nt;
  int n = -1, vary = 0;
  if (out_kw) *out_kw = 0;
  if (bam_tab.nodes < 0) bam_tab_build(c);
  if (passed) *passed = mnode >= 0 && mnode < bam_tab.nodes ? ((char *)bam_tab.passed)[mnode] : 0;
  /* the sites whose receiver can hold this Method, and those whose receiver
     is the runtime-name call it is an arm of (a site under both is counted
     twice, which agrees with itself) */
  int keys[2] = { mnode, nt_int(nt, mnode, "dyn_of", -1) };
  for (int q = 0; q < 2; q++)
  for (int e = keys[q] >= 0 && keys[q] < bam_tab.nodes ? bam_tab.head[keys[q]] : -1; e >= 0; e = bam_tab.next_e[e]) {
    int id = bam_tab.site[e], subj = id < -1 ? -2 - id : -1;
    int argsn = subj < 0 ? nt_ref(nt, id, "arguments") : -1;
    int an = subj >= 0 ? 1 : 0;
    const int *av = subj >= 0 ? &subj : argsn >= 0 ? nt_arr(nt, argsn, "arguments", &an) : NULL;
    int np = 0;
    /* (a trailing keyword hash is keywords, not a positional: *out_kw) */
    if (subj < 0 && an > 0 && nt_kind(nt, av[an - 1]) == NK_KeywordHashNode) { if (out_kw) *out_kw = 1; an--; }
    for (int k = 0; k < an; k++) {
      const char *aty = av[k] >= 0 ? nt_type(nt, av[k]) : NULL;
      NodeKind ak = nt_kind(nt, av[k]);
      /* a `&` argument is the site's block, not a positional it forwards */
      if (ak == NK_BlockArgumentNode) continue;
      if (!aty || ak == NK_KeywordHashNode ||
          nt_kind(nt, av[k]) == NK_ForwardingArgumentsNode) return -1;
      if (ak == NK_SplatNode) vary = 1;
      np++;
    }
    if (n >= 0 && n != np) vary = 1;
    n = np;
  }
  /* a `u.bind_call(obj, args...)` site calls the wrapper too: obj is the
     receiver bound, the arguments after it the call's positionals, and its
     block (literal or `&`) the call's -- emit_bind_call forwards it to the
     wrapper's &__bam_b */
  /* (a site under both keys is counted twice, which agrees with itself) */
  for (int q = 0; q < 2; q++)
  for (int e = keys[q] >= 0 && keys[q] < bam_tab.nodes ? bam_tab.bhead[keys[q]] : -1; e >= 0; e = bam_tab.bnext[e]) {
    int bc = bam_tab.bsite[e];
    int bargsn = nt_ref(nt, bc, "arguments");
    int ban = 0;
    const int *bav = bargsn >= 0 ? nt_arr(nt, bargsn, "arguments", &ban) : NULL;
    int np = 0;
    for (int k = 1; k < ban; k++) {
      const char *aty = bav[k] >= 0 ? nt_type(nt, bav[k]) : NULL;
      NodeKind ak = nt_kind(nt, bav[k]);
      if (ak == NK_BlockArgumentNode) continue;
      if (!aty || ak == NK_KeywordHashNode ||
          ak == NK_ForwardingArgumentsNode) return -1;
      if (ak == NK_SplatNode) vary = 1;
      np++;
    }
    if (n >= 0 && n != np) vary = 1;
    n = np;
  }
  return vary ? BAM_VARIADIC : n;
}

/* The parameter list and forwarded arguments of a bound builtin's wrapper:
   `recv_param` (the receiver, or NULL for a Kernel function), then `nfwd`
   required parameters forwarded as they are, or for BAM_VARIADIC one rest
   splatted into the call; `blk` adds a `&__bam_b` the call's block is bound
   to; `kw` adds a keyword rest `**__bam_k` handed on as keywords. */
static void bam_wrapper_params_kw(NodeTable *nt, const char *recv_param, int nfwd, int blk, int kw,
                                  int *params_out, int *args_out) {
  int preqs[9], areads[10], nreq = 0, nargs = 0;
  if (recv_param) {
    preqs[nreq] = nt_new_node(nt, "RequiredParameterNode");
    nt_node_set_str(nt, preqs[nreq++], "name", recv_param);
  }
  int params = nt_new_node(nt, "ParametersNode");
  const char *rest = recv_param ? "__bam_a" : "__bam_r";
  if (nfwd == BAM_VARIADIC) {
    int rp = nt_new_node(nt, "RestParameterNode");
    nt_node_set_str(nt, rp, "name", rest);
    nt_node_set_ref(nt, params, "rest", rp);
    int rd = ast_lvar_read(nt, rest);
    areads[nargs] = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, areads[nargs++], "expression", rd);
  }
  for (int k = 0; k < nfwd; k++) {
    char an[16];
    if (!recv_param && k == 0) snprintf(an, sizeof an, "__bam_r");
    else if (k == (recv_param ? 0 : 1)) snprintf(an, sizeof an, "__bam_a");
    else snprintf(an, sizeof an, "__bam_a%d", recv_param ? k : k - 1);
    preqs[nreq] = nt_new_node(nt, "RequiredParameterNode");
    nt_node_set_str(nt, preqs[nreq++], "name", an);
    areads[nargs] = nt_new_node(nt, "LocalVariableReadNode");
    nt_node_set_str(nt, areads[nargs++], "name", an);
  }
  nt_node_set_arr(nt, params, "requireds", preqs, nreq);
  if (blk) {
    int bp = nt_new_node(nt, "BlockParameterNode");
    nt_node_set_str(nt, bp, "name", "__bam_b");
    nt_node_set_ref(nt, params, "block", bp);
  }
  if (kw) {
    int kp = nt_new_node(nt, "KeywordRestParameterNode");
    nt_node_set_str(nt, kp, "name", "__bam_k");
    nt_node_set_ref(nt, params, "keyword_rest", kp);
    int as = nt_new_node(nt, "AssocSplatNode");
    nt_node_set_ref(nt, as, "value", ast_lvar_read(nt, "__bam_k"));
    int kh = nt_new_node(nt, "KeywordHashNode");
    nt_node_set_arr(nt, kh, "elements", &as, 1);
    areads[nargs++] = kh;
  }
  *params_out = params;
  *args_out = -1;
  if (nargs > 0) {
    *args_out = nt_new_node(nt, "ArgumentsNode");
    nt_node_set_arr(nt, *args_out, "arguments", areads, nargs);
  }
}

/* A `&__bam_b` argument for a wrapper's own call: the BlockParameterNode
   bam_wrapper_params_kw put on the wrapper hands the site's block on. */
static int bam_blk_fwd(NodeTable *nt) {
  int rd = nt_new_node(nt, "LocalVariableReadNode");
  nt_node_set_str(nt, rd, "name", "__bam_b");
  int ba = nt_new_node(nt, "BlockArgumentNode");
  nt_node_set_ref(nt, ba, "expression", rd);
  /* the read sits in the `if (__bam_b)` arm the wrapper's body branches on:
     the callable is never nil here (an_fwd_block_may_be_nil) */
  nt_node_set_int(nt, ba, "fwd_non_nil", 1);
  return ba;
}

/* A wrapper's two lanes, `__bam_b ? bcall(&__bam_b) : call`: bcall is a copy of its one call */
static int bam_block_lanes(Compiler *c, const char *sym, int bcall, int call) {
  NodeTable *nt = (NodeTable *)c->nt;
  nt_node_set_ref(nt, bcall, "block", bam_blk_fwd(nt));
  /* (a call written after desugar_builtins: the block form of an
     Enumerable name builtins/enumerable.rb serves, `a.method(:min_by)
     .call { }`, takes the name's shared copy, as a send's arm does; the
     blockless lane keeps the builtin's Enumerator) */
  enum_send_copy_take(nt, bcall);
  enum_send_copy_take_own(nt, call);
  /* (each_with_object has no builtin Enumerator of its own, and tally, grep and grep_v answer none: their blockless
     forms are enumerable.rb's too) */
  if (str_in(nt_str(nt, call, "name"), (const char *const[]){ "each_with_object", "each_with_index", "tally", "grep", "grep_v", NULL }))
    enum_send_copy_take(nt, call);
  /* (a wrapper written after the transform lowerings: its block form of
     transform_values! lowers once its receiver is typed,
     desugar_transform_wait) */
  if (sp_streq(sym, "transform_values!")) nt_node_set_int(nt, bcall, "tf_wait", 1);
  int ts = ast_stmts(nt, &bcall, 1), es = ast_stmts(nt, &call, 1);
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", ast_lvar_read(nt, "__bam_b"));
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}

/* The class of a true-or-false value whose every value position is a
   `true` literal (TrueClass) or every one a `false` literal (FalseClass),
   leaving out a position that is never the value (the left of `x || y`
   when it is false); NULL where it may be either */
typedef struct { const NodeTable *nt; int t, f, other; } BoolLeaves;
static int bool_class_leaf(const VpLeaf *lf, void *ud) {
  BoolLeaves *b = ud;
  NodeKind k = lf->kind == VPK_EXPR ? nt_kind(b->nt, lf->node) : NK_NilNode;
  int lit = k == NK_TrueNode ? 1 : k == NK_FalseNode ? 0 : -1;
  unsigned own = lit == 1 ? VPR_TRUTHY : VPR_FALSY;
  if (lit >= 0 && lf->reach && lf->reach != own) return 0;   /* never the value */
  if (lit == 1) b->t = 1;
  else if (lit == 0) b->f = 1;
  else b->other = 1;
  return b->other;
}
static const char *bool_value_class(const NodeTable *nt, int n) {
  BoolLeaves b = { nt, 0, 0, 0 };
  for_each_value_position(nt, n, VP_AND_LEFT | VP_WRITES | VPS_ALL, bool_class_leaf, &b);
  if (b.other || b.t == b.f) return NULL;
  return b.t ? "TrueClass" : "FalseClass";
}

/* The owner CRuby names for ===, !~, <=> or ! on an instance of builtin class cls that has none of its own in the
   method tables, else NULL. */
static const char *bam_inherited_op_owner(const char *cls, const char *sym) {
  int number = sp_streq(cls, "Integer") || sp_streq(cls, "Float");
  if (!number && !sp_streq(cls, "Range")) return NULL;
  if (sp_streq(sym, "===")) return cls;
  if (sp_streq(sym, "!~")) return "Kernel";
  if (sp_streq(sym, "<=>")) return number ? cls : "Kernel";
  return sp_streq(sym, "!") ? "BasicObject" : NULL;
}

/* `o.method(:sym)` on a boxed receiver that may be an instance of a class
   with a `method` of the program's own (#10719): such a class's instances
   call that method, any other value builds the builtin Method. A local or
   self receiver splits on the classes that have one:

     (if o.is_a?(W) then o.method(:sym)       # user_method_call
      else o.method(:sym) end)                # builtin_only

   1 when it split. Another receiver is left as it was. A name the run gives
   (sym NULL) is split the same way ahead of its arms (desugar_dynamic_method),
   its argument run once: the program's `method` takes any name, one no arm
   has too. */
/* (is class k's `method` the program's own? asked at call id, or with no call, id -1, by the table's survey) */
static int bsu_own_method(Compiler *c, int id, int k) {
  if (k < 0 || k >= c->nclasses || !c->classes[k].name) return 0;
  int mi = call_target(c, id, k, "method", id < 0 ? CT_METHODS | CT_SHARED : CT_METHODS, NULL);
  return mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
         !nt_int(c->nt, c->scopes[mi].def_node, "node_bi", 0);
}
/* (is call id one bam_split_user_method asks the receiver's classes of?
   A call that binds the builtin's `method` is the split's own else arm, or
   one a desugar wrote for the compiler: either way nothing left to split.) */
static int bsu_site(Compiler *c, int id, int recv, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (cplan_builtin_call(c, id) || nt_int(nt, id, "user_method_call", 0)) return 0;
  if (nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE)) return 0;   /* (public_method, which is not the program's `method`) */
  /* (another receiver, `objs[0]`, is read once into a local the split reads: bam_split_user_method) */
  if ((rt == TY_UNKNOWN ? infer_type(c, recv) : rt) != TY_POLY) return 0;
  int args = nt_ref(nt, id, "arguments"), an = 0;
  nt_arr(nt, args, "arguments", &an);
  return an == 1 && nt_ref(nt, id, "block") < 0;
}
/* The receiver classes bam_split_user_method reads, answered for its sites
   before desugar_builtin_method_obj changes the tree: each wrapper or split
   the run makes is an edit, after which the next poly_recv_classes rebuilt
   the class-value walk's indexes over the whole program (pivs_ix_ready),
   once per Method -- an hour of each fixpoint round in a Rails program,
   where a runtime-name send makes a Method per name the program defines.
   Keyed by node: at[id] is 0 for a site not answered here (a node made
   later in the run, asked then), -1 for no bound (every class), else the
   offset + 1 of its count and classes in cls. `none`: no class has a
   `method` of its own, so nothing splits. */
static struct { int nodes, none, n, cap; int *at, *cls; } bsu_tab = { -1, 0, 0, 0, NULL, NULL };
void bsu_tab_free(void) {
  free(bsu_tab.at); free(bsu_tab.cls);
  memset(&bsu_tab, 0, sizeof bsu_tab);
  bsu_tab.nodes = -1;
}
static void bsu_tab_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int nn = nt->count;
  bsu_tab.nodes = nn;
  bsu_tab.none = 1;
  for (int k = 0; k < c->nclasses && bsu_tab.none; k++) if (bsu_own_method(c, -1, k)) bsu_tab.none = 0;
  if (bsu_tab.none) return;
  bsu_tab.at = sp_xcalloc((size_t)(nn > 0 ? nn : 1), sizeof(int));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (!nm || !sp_streq(nm, "method") || recv < 0 || !bsu_site(c, id, recv, TY_UNKNOWN)) continue;
    int nk = 0;
    const int *ks = poly_recv_classes(c, id, &nk);
    if (!ks) { bsu_tab.at[id] = -1; continue; }
    SP_VEC_ENSURE(bsu_tab.cls, bsu_tab.cap, bsu_tab.n + nk + 1, 1024);
    bsu_tab.at[id] = bsu_tab.n + 1;
    bsu_tab.cls[bsu_tab.n++] = nk;
    memcpy(bsu_tab.cls + bsu_tab.n, ks, sizeof(int) * (size_t)nk);
    bsu_tab.n += nk;
  }
}
/* (rt: the receiver's type, read before the pass's rewrites; each rewrite moves the scopes, and an ask after one
   inferred the receiver afresh per Method) */
int bam_split_user_method(Compiler *c, int id, int recv, const char *sym, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!bsu_site(c, id, recv, rt)) return 0;
  if (bsu_tab.nodes < 0) bsu_tab_build(c);
  if (bsu_tab.none) return 0;
  NodeKind rk = nt_kind(nt, recv);
  int an; const int *av = nt_call_args(nt, id, &an);
  int dyn_sym = nt_int(nt, av[0], "dyn_sym", 0);
  NodeKind ak = nt_kind(nt, av[0]);
  if (!sym && (nt_is_nonpos_arg_kind(ak) || nt_safe_nav(nt, id))) return 0;   /* (`x&.method(n)` skips a nil) */
  int nk = 0, at = id < bsu_tab.nodes ? bsu_tab.at[id] : 0;
  const int *ks = at > 0 ? (nk = bsu_tab.cls[at - 1], bsu_tab.cls + at) : at < 0 ? NULL : poly_recv_classes(c, id, &nk);
  int n = ks ? nk : c->nclasses, own[64], nown = 0;
  for (int i = 0; i < n && nown < 64; i++) {
    int k = ks ? ks[i] : i;
    /* (instantiated is not known yet while the types settle: a class the
       value cannot be fails its is_a? at run time) */
    if (bsu_own_method(c, id, k)) own[nown++] = k;
  }
  if (!nown) return 0;
  int base = nt->count;
  /* (a receiver other than a local or self: evaluated once, into a local of its own) */
  int hold = -1, ahold = -1, arg = av[0], held = recv;
  int ahold_it = !sym && subtree_has_side_effect(c, arg);   /* (else each half has a copy) */
  if (rk != NK_SelfNode && (rk != NK_LocalVariableReadNode || ahold_it)) {
    char tn[64];
    snprintf(tn, sizeof tn, "__bsu_%s", comp_node_tag(c, id));
    Scope *sc = comp_scope_of(c, id);
    if (!sc) return 0;
    hold = ast_lvar_write(nt, tn, recv);
    scope_local_intern(sc, tn);
    if (!sym) lv_set_type(scope_local(sc, tn), rt);   /* (its read gets its arms in this same pass) */
    recv = ast_lvar_read(nt, tn);
    rk = NK_LocalVariableReadNode;
  }
  if (ahold_it) {
    char tn[64];
    snprintf(tn, sizeof tn, "__bsn_%s", comp_node_tag(c, id));
    Scope *sc = comp_scope_of(c, id);
    if (!sc) return 0;
    TyKind aty = infer_type(c, arg);
    ahold = ast_lvar_write(nt, tn, arg);
    scope_local_intern(sc, tn);
    lv_set_type(scope_local(sc, tn), aty);
    arg = ast_lvar_read(nt, tn);
  }
#define BSU_RECV() (rk == NK_SelfNode ? nt_new_node(nt, "SelfNode") : \
                    (bsu_t = nt_new_local_of(nt, "LocalVariableReadNode", recv), \
                     nt_node_set_int(nt, bsu_t, "depth", nt_int(nt, recv, "depth", 0)), \
                     cls_fact_same(c, bsu_t, held), bsu_t))   /* (without the facts every builtin's names are arms) */
  int bsu_t, cond = -1;
  for (int i = 0; i < nown; i++) {
    int kc = te_class_test(nt, c->classes[own[i]].name);
    int ka = ast_args(nt, &kc, 1);
    int isa = ast_call(nt, BSU_RECV(), "is_a?", ka);
    if (cond < 0) cond = isa;
    else { int o = nt_new_node(nt, "OrNode"); nt_node_set_ref(nt, o, "left", cond); nt_node_set_ref(nt, o, "right", isa); cond = o; }
  }
  int arm[2];
  for (int j = 0; j < 2; j++) {
    int sy = sym ? ast_sym(nt, sym) : nt_clone_subtree(nt, arg);
    if (sym) nt_node_set_str(nt, sy, "unescaped", sym);
    if (dyn_sym) nt_node_set_int(nt, sy, "dyn_sym", 1);
    int sa = ast_args(nt, &sy, 1);
    int call = ast_call(nt, BSU_RECV(), "method", sa);
    if (j == 0) nt_node_set_int(nt, call, "user_method_call", 1);
    else {
      nt_mark_builtin_call(nt, call);
      if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, call, 1);   /* (a nil is no W) */
    }
    cls_fact_same(c, call, id);
    int st = ast_stmts(nt, &call, 1);
    arm[j] = st;
  }
#undef BSU_RECV
  int els = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, els, "statements", arm[1]);
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", cond);
  nt_node_set_ref(nt, ifn, "statements", arm[0]);
  nt_node_set_ref(nt, ifn, "subsequent", els);
  int seq[3], nseq = 0;
  if (hold >= 0) seq[nseq++] = hold;
  if (ahold >= 0) seq[nseq++] = ahold;
  seq[nseq++] = ifn;
  int body = ast_stmts(nt, seq, nseq);
  nt_node_reset(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  return 1;
}

/* `k.method(:sym)` on a value that may be a class with a `def self.method` of the program's own: that class's call,
   written on its constant, and the builtin's capture for any other value:

     (if k.equal?(A) then A.method(:sym) elsif k.equal?(B) ... else k.method(:sym) end)

   1 when it split. A def that may run after the call is no arm. A name the run gives (sym NULL) is split ahead of its arms,
   as bam_split_user_method's. The capture kept (bcm_kept) is still split on the instances' own `method`s, and is the builtin's
   where none is. */
enum { BCM_ARMS = 32 };
static int bam_cmethod_named(Compiler *c, const char *sym);
/* May the call at id run before class k's first `def self.method` does? */
static int bcm_def_may_be_later(Compiler *c, int id, int k) {
  ElabVersion vs[VER_MAX_ARMS];
  ElabWindow w;
  int n = elab_chain_versions(c, k, 1, "method", vs, VER_MAX_ARMS);
  if (n <= 0 || elab_call_window(c, id, &w) != ELAB_YES) return 0;
  for (int i = 0; i < n; i++)
    if (vs[i].v->node >= 0 && elab_cmp(elab_point_of(c, vs[i].v->node), w.from) == PROG_BEFORE) return 0;
  return 1;
}
int bam_split_class_method(Compiler *c, int id, int recv, const char *sym, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (recv < 0 || !(rt == TY_POLY || rt == TY_CLASS) || cplan_builtin_call(c, id) || nt_int(nt, id, "user_method_call", 0) ||
      nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) || nt_ref(nt, id, "block") >= 0 ||
      nt_is_const_ref_kind(nt_kind(nt, recv)) || nt_kind(nt, recv) == NK_SelfNode) return 0;
  int an = 0, own[BCM_ARMS], nown = 0;
  const int *av = nt_call_args(nt, id, &an);
  int arg = an == 1 ? av[0] : -1, ahold = -1, dyn_sym = arg >= 0 && nt_int(nt, arg, "dyn_sym", 0), ahold_it = arg >= 0 && !sym && subtree_has_side_effect(c, arg);
  /* (`k&.method(n)` skips n's work on a nil) */
  if (an != 1 || (!sym && nt_is_nonpos_arg_kind(nt_kind(nt, arg))) || (ahold_it && nt_safe_nav(nt, id)) || nt_int(nt, id, "bcm_kept", 0)) return 0;
  if (!bam_cmethod_named(c, "method") || (rt == TY_POLY && !cls_fact_may_hold_builtin(c, recv, CORE_CLASS))) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].name || is_builtin_reopen(c->classes[k].name) || call_target(c, id, k, "method", CT_CMETHOD, NULL) < 0) continue;
    if (bcm_def_may_be_later(c, id, k)) continue;
    if (nown == BCM_ARMS) return 0;
    own[nown++] = k;
  }
  Scope *sc = comp_scope_of(c, id);
  if (!nown || !sc) return 0;
  int base = nt->count, hold = -1, held = recv;
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode || ahold_it) {
    char tn[64];
    snprintf(tn, sizeof tn, "__bcm_%s", comp_node_tag(c, id));
    hold = ast_lvar_write(nt, tn, recv);
    scope_local_intern(sc, tn);
    lv_set_type(scope_local(sc, tn), rt);
    recv = ast_lvar_read(nt, tn);
  }
  if (ahold_it) {
    char tn[64];
    snprintf(tn, sizeof tn, "__bcn_%s", comp_node_tag(c, id));
    TyKind aty = infer_type(c, arg);
    ahold = ast_lvar_write(nt, tn, arg);
    scope_local_intern(sc, tn);
    lv_set_type(scope_local(sc, tn), aty);
    arg = ast_lvar_read(nt, tn);
  }
  int out = -1;
  for (int i = nown; i >= 0; i--) {   /* (from the last arm: each is the next one's else) */
    int sy = sym ? ast_sym(nt, sym) : nt_clone_subtree(nt, arg), rd = nt_new_local_of(nt, "LocalVariableReadNode", recv);
    if (sym) nt_node_set_str(nt, sy, "unescaped", sym);
    if (dyn_sym) nt_node_set_int(nt, sy, "dyn_sym", 1);
    nt_node_set_int(nt, rd, "depth", nt_int(nt, recv, "depth", 0));
    cls_fact_same(c, rd, held);
    int call = ast_call(nt, i < nown ? te_class_test(nt, c->classes[own[i]].name) : rd, "method", ast_args(nt, &sy, 1));
    if (i == nown) {
      nt_node_set_int(nt, call, "bcm_kept", 1);
      if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, call, 1);
      cls_fact_same(c, call, id);
      out = call;
      continue;
    }
    int kc = te_class_test(nt, c->classes[own[i]].name);
    int eq = ast_call(nt, rd, "equal?", ast_args(nt, &kc, 1));
    nt_mark_builtin_call(nt, eq);
    int els = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, els, "statements", ast_stmts(nt, &out, 1));
    nt_node_set_ref(nt, ifn, "predicate", eq);
    nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &call, 1));
    nt_node_set_ref(nt, ifn, "subsequent", els);
    out = ifn;
  }
  int seq[3], nseq = 0;
  if (hold >= 0) seq[nseq++] = hold;
  if (ahold >= 0) seq[nseq++] = ahold;
  seq[nseq++] = out;
  int body = ast_stmts(nt, seq, nseq);
  nt_node_reset(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  return 1;
}

/* May `x.method(:sym)` on a boxed x raise NameError for a builtin value
   whose class lacks sym (sp_poly_lacks_builtin_method)? Not when the
   program could give a builtin value the method: a def, alias, accessor
   or binder call of the name, or a method_missing (an_name_binder_free),
   a respond_to_missing?, or a required library, which adds methods to
   builtins the runtime tables do not list (json's to_json). A Kernel
   private name (puts) is every object's. */
/* Can a def of sym the program writes be a builtin value's method: one at
   the top level or in Object, Kernel or BasicObject, in a module (which a
   builtin may include), in a reopened builtin class or a subclass of one,
   or a singleton def on a value? A def in a class of the program's own is
   its instances' alone: `class Q; def upcase` gives an Integer none; so is
   one in the reopened Class or Module, whose instances are classes, unless
   classes count as values too (classes). */
/* class_builtin_superclass_name is declared in compiler.h. */
/* Is class k one no builtin value is an object of: a plain class of the program's? */
static int bam_plain_class(Compiler *c, int k) {
  const ClassInfo *ci = &c->classes[k];
  return ci->name && !is_object_root(ci->name) && !sp_streq(ci->name, "Kernel") && !comp_class_is_module(c, ci) &&
         !is_builtin_reopen(ci->name) && !core_class_ancestors(ci->name) && !class_builtin_superclass_name(c, k) &&
         !ci->is_native_class && !ci->rt_family;
}
/* May a def in module m reach a builtin value? Not where every class that mixes m in is a plain one, or none
   does, by the mixin records: an include, a prepend or an extend they could not name is refused. A module
   mixed into a module, extended or included at the top level keeps the answer yes. */
static int bam_module_may_reach_builtin(Compiler *c, int m) {
  const char *nm = c->classes[m].name;
  if (!nm || is_object_root(nm) || sp_streq(nm, "Kernel") || is_builtin_reopen(nm) || core_class_ancestors(nm) ||
      c->classes[m].is_native_class || c->classes[m].rt_family)
    return 1;
  for (int i = 0; i < c->ntoplevel_includes; i++)
    if (c->toplevel_includes[i] == m) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->nextended_mods; i++)
      if (ci->extended_mods[i] == m) return 1;
    for (int i = 0; i < ci->nincluded_mods; i++)
      if (ci->included_mods[i] == m && !bam_plain_class(c, k)) return 1;
    for (int i = 0; i < ci->nprepended_mods; i++)
      if (ci->prepended_mods[i] == m && !bam_plain_class(c, k)) return 1;
  }
  return 0;
}
static int bam_def_may_reach_builtin(Compiler *c, const char *sym, int classes) {
  for (int s = an_scopes_named_first(c, sym); s >= 0; s = an_scopes_named_next(c, sym, s)) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, sym)) continue;
    int k = sc->class_id;
    if (k < 0 || k >= c->nclasses) return 1;
    if (sc->is_cmethod) {
      int r = sc->def_node >= 0 ? nt_ref(c->nt, sc->def_node, "receiver") : -1;
      if (r >= 0 && nt_kind(c->nt, r) != NK_SelfNode) return 1;
      continue;
    }
    if (!classes && (k == comp_core_class(c, CORE_CLASS_REOPEN) || k == module_reopen_class(c))) continue;
    /* (with `classes`, a module's def is a method some object has, whoever mixes it in) */
    if (!classes && comp_class_is_module(c, &c->classes[k]) ? bam_module_may_reach_builtin(c, k) : !bam_plain_class(c, k))
      return 1;
  }
  return 0;
}
static int bam_poly_may_lack(Compiler *c, const char *sym, int classes) {
  const char *const *priv = object_private_method_names();
  for (int u = 0; priv[u]; u++) if (sp_streq(priv[u], sym)) return 0;
  /* (a def counts where a builtin value can have it, bam_def_may_reach_builtin; an alias, an
     accessor or a binder call of the name, or a method_missing, wherever it is) */
  if (!an_name_maker_free(c, sym, NB_MM | NB_NO_DEFS) || bam_def_may_reach_builtin(c, sym, classes) ||
      !an_name_binder_free(c, RESPOND_TO_MISSING_NAME)) return 0;
  /* (any feature a require loads, resolved or not read; a core library
     the program's start loads is read, and its defs are in the binder facts) */
  if (sp_requires_non_boot_feature() || g_require_unread) return 0;
  return 1;
}
/* Is sym every object's where the program defines it: a def at the top
   level, in Object, Kernel or BasicObject, or on a value's singleton? */
static int bam_def_at_root(Compiler *c, const char *sym) {
  for (int s = an_scopes_named_first(c, sym); s >= 0; s = an_scopes_named_next(c, sym, s)) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, sym)) continue;
    int k = sc->class_id;
    if (k < 0 || k >= c->nclasses) return 1;
    if (sc->is_cmethod) {
      int r = sc->def_node >= 0 ? nt_ref(c->nt, sc->def_node, "receiver") : -1;
      if (r >= 0 && nt_kind(c->nt, r) != NK_SelfNode) return 1;
      continue;
    }
    const ClassInfo *ci = &c->classes[k];
    if (!ci->name || is_object_root(ci->name) || sp_streq(ci->name, "Kernel")) return 1;
  }
  return 0;
}
/* May `x.method(:sym)` on a boxed x raise NameError for an object of a class
   of the program's that answers no method of the name? As
   bam_poly_may_lack, but a def in a class, a module or a reopened builtin
   is only its own classes': the capture plan checks each receiver class (cplan_capture_guard). */
static int bam_obj_may_lack(Compiler *c, const char *sym) {
  const char *const *priv = object_private_method_names();
  for (int u = 0; priv[u]; u++) if (sp_streq(priv[u], sym)) return 0;
  if (!an_name_maker_free(c, sym, NB_MM | NB_NO_DEFS) || bam_def_at_root(c, sym) ||
      !an_name_binder_free(c, RESPOND_TO_MISSING_NAME)) return 0;
  if (sp_requires_non_boot_feature() || g_require_unread) return 0;
  return 1;
}
/* Can the program make a method `name` nowhere (bam_poly_may_lack)? */
int an_name_unmade(Compiler *c, const char *name) {
  if (!name || !name[0] || !bam_poly_may_lack(c, name, 1)) return 0;
  size_t n = strlen(name);
  if (n > 1 && name[n - 1] == '=') {
    char base[256];
    if (n - 1 >= sizeof base) return 0;
    memcpy(base, name, n - 1);
    base[n - 1] = 0;
    if (!an_name_binder_free(c, base)) return 0;
  }
  return 1;
}
/* Does no object have a method `name`, wherever and whenever it is asked:
   no core class or module has it (an instance method of any, or a class's
   singleton method), and the program can make it nowhere
   (bam_poly_may_lack)? Then `recv.method(:name)` is CRuby's NameError on
   any receiver. A writer's name is also made by an accessor or a Struct /
   Data member of its base name (`attr_accessor :state` makes `state=`). */
int an_name_never_made(Compiler *c, const char *name) {
  return name && !core_method_name_any(name) && !bop_core_name(name) && an_name_unmade(c, name);
}

/* `recv.method(:sym)` over a BUILTIN receiver (string/int/array/...) has no
   compiled function to bind, so calling the Method crashed. Synthesize a
   top-level wrapper `def __bam_<id>(__bam_r) = __bam_r.sym` -- the wrapper's
   param is pinned to the receiver's type, the Method binds the wrapper (self
   is passed as the first argument by the bound-call ABI), and the existing
   resolved-target machinery types the .call. The symbol argument is rewritten
   to the wrapper's name. */
/* Does class k's sym have more than one version the Method's capture could
   meet: two or more defs of it on k's instances, or a def of it in a module
   a prepend may put ahead of k's? The boxed capture's wrapper calls sym when
   the Method is called, so it reaches the last version, where CRuby's
   Method holds the one in effect at the capture (#12770). */
static int bam_versions_of(Compiler *c, int k, const char *sym, int any_prepend) {
  int defs = 0;
  /* (the scopes of that name only, by the name index, in scope order) */
  for (int s = an_scopes_named_first(c, sym); s >= 0; s = an_scopes_named_next(c, sym, s)) {
    const Scope *sc = &c->scopes[s];
    if (!sc->name || !sp_streq(sc->name, sym) || sc->def_node < 0 || sc->is_cmethod ||
        nt_kind(c->nt, sc->def_node) != NK_DefNode || cplan_entry_gone_only(c, s)) continue;   /* (a def written as one: no accessor's scope) */
    if (sc->class_id == k) {
      /* (an accessor's scope -- the attr_* call's placeholder def, nil of
         no parameter, or `@sym` read or written alone: the capture keeps
         the one it met by its own record, cplan_accessor_met) */
      int body = nt_ref(c->nt, sc->def_node, "body"), bn = 0;
      const int *bb = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &bn) : NULL;
      NodeKind bk = bn == 1 ? nt_kind(c->nt, bb[0]) : NK_NilNode;
      if (bk == NK_InstanceVariableReadNode || bk == NK_InstanceVariableWriteNode ||
          (bk == NK_NilNode && nt_ref(c->nt, sc->def_node, "parameters") < 0)) return 0;
      defs++;
    }
    else if (any_prepend && sc->class_id >= 0 && comp_class_is_module(c, &c->classes[sc->class_id])) return 1;
  }
  return defs >= 2;
}
/* How is the Method capture `id` makes used: 1 where it is only ever
   called (the receiver of call, (), [], === or to_proc, or a block
   argument, or the value of a local whose every read in its scope is one
   of those), 2 where such a local is also asked about itself (owner,
   parameters, source_location: a read of no argument answering no
   Method), 0 otherwise. A split capture's value is the arm's: a read
   asking about the Method is split by the same arm (bam_split_reflect),
   so it reads the arm's capture. */
static int bam_use_calls(const NodeTable *nt, const int *par, int v) {
  static const char *const C[] = { "call", "()", "[]", "===", "to_proc", "yield", NULL };
  static const char *const R[] = { "owner", "name", "original_name", "arity", "parameters", "source_location",
                                   "receiver", "inspect", "to_s", NULL };
  int p = par[v];
  if (p < 0) return 0;
  if (nt_kind(nt, p) == NK_BlockArgumentNode) return 1;
  if (nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != v) return 0;
  const char *nm = nt_str(nt, p, "name");
  for (int i = 0; nm && C[i]; i++) if (sp_streq(nm, C[i])) return 1;
  if (nt_ref(nt, p, "arguments") >= 0 || nt_ref(nt, p, "block") >= 0 || nt_safe_nav(nt, p)) return 0;
  for (int i = 0; nm && R[i]; i++) if (sp_streq(nm, R[i])) return 2;
  return 0;
}
static int bam_value_only_called(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int ok = 0, p = par[id];
  if (bam_use_calls(nt, par, id) == 1) ok = 1;
  else if (p >= 0 && nt_kind(nt, p) == NK_LocalVariableWriteNode && nt_ref(nt, p, "value") == id) {
    const char *vn = nt_str(nt, p, "name");
    int reads = 0, other = 0, reflect = 0;
    NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
      if (!vn || !sp_streq(nt_str(nt, r, "name"), vn) || c->nscope[r] != c->nscope[p]) continue;
      reads++;
      int u = bam_use_calls(nt, par, r);
      if (!u) { other = 1; break; }
      if (u == 2) reflect = 1;
    }
    /* (and nothing else writes it: a write of another value merges with it) */
    int writes = 0;
    NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w)
      if (vn && sp_streq(nt_str(nt, w, "name"), vn) && c->nscope[w] == c->nscope[p]) writes++;
    ok = reads > 0 && !other && writes == 1 ? 1 + reflect : 0;
  }
  return ok;
}
/* Is the Method capture `id` makes, or a local it is written to, the receiver of a call that reads the capture for its
   one method (`o.method(:m).unbind`, `m.bind(o)`, `m.super_method`: neither of bam_use_calls's)? Such a call needs
   the capture whole, and a split's value has none. */
static int bam_value_asked(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int p = par[id];
  if (p < 0) return 0;
  if (nt_kind(nt, p) == NK_CallNode) return nt_ref(nt, p, "receiver") == id;
  if (nt_kind(nt, p) != NK_LocalVariableWriteNode) return 0;
  const char *vn = nt_str(nt, p, "name");
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
    if (!vn || !sp_streq(nt_str(nt, r, "name"), vn) || c->nscope[r] != c->nscope[p] || par[r] < 0) continue;
    if (nt_kind(nt, par[r]) == NK_CallNode && nt_ref(nt, par[r], "receiver") == r && !bam_use_calls(nt, par, r)) return 1;
  }
  return 0;
}
/* The statements of a split's arm whose Method is also asked about itself:
   `sel = n; cap = capture`, the arm's number and its capture kept */
static int bam_arm_stmts(NodeTable *nt, const char *sel, int n, const char *cap, int capture) {
  int num = nt_new_node(nt, "IntegerNode");
  nt_node_set_int(nt, num, "value", n);
  int st[2] = { ast_lvar_write(nt, sel, num), ast_lvar_write(nt, cap, capture) };
  return ast_stmts(nt, st, 2);
}
/* Each read of the local the split capture `id` is written to that asks
   the Method about itself (`m.owner`, bam_use_calls) becomes
   `(if sel == 1 then cap1.owner ... else cap0.owner end)`: the arm the
   capture took (its number in sel) answers from its own capture (cap[n]),
   which holds the version the arm bound, where the split's value would
   have no capture the reflection reads back. */
static void bam_split_reflect(Compiler *c, int id, int nvk, const char *sel, char (*cap)[96]) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = comp_parent_map(c);
  int p = par[id];
  const char *vn = nt_str(nt, p, "name");
  int n = 0, rcap = 0, *rs = NULL;
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r) {
    if (!sp_streq(nt_str(nt, r, "name"), vn) || c->nscope[r] != c->nscope[p] || bam_use_calls(nt, par, r) != 2) continue;
    SP_VEC_ENSURE(rs, rcap, n + 1, 16);
    rs[n++] = par[r];
  }
  for (int j = 0; j < n; j++) {
    int q = rs[j], base = nt->count;
    const char *nm = nt_str(nt, q, "name");
    int tail = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, tail, "statements", te_stmts1(nt, te_call(nt, ast_lvar_read(nt, cap[0]), nm, -1, -1)));
    for (int i = nvk - 1; i >= 0; i--) {
      int num = nt_new_node(nt, "IntegerNode");
      nt_node_set_int(nt, num, "value", i + 1);
      int ifn = nt_new_node(nt, "IfNode");
      nt_node_set_ref(nt, ifn, "predicate", te_call(nt, ast_lvar_read(nt, sel), "==", te_args1(nt, num), -1));
      nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, te_call(nt, ast_lvar_read(nt, cap[i + 1]), nm, -1, -1)));
      nt_node_set_ref(nt, ifn, "subsequent", tail);
      if (i > 0) {
        int els = nt_new_node(nt, "ElseNode");
        nt_node_set_ref(nt, els, "statements", te_stmts1(nt, ifn));
        tail = els;
      }
      else tail = ifn;
    }
    nt_node_reset_keep_loc(nt, q, "ParenthesesNode");
    nt_node_set_ref(nt, q, "body", te_stmts1(nt, tail));
    comp_stamp_scope_from(c, base, q);
  }
  free(rs);
}
static int bam_program_prepends(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (nt_name_is(nt, id, SYM_PREPEND)) return 1;
  return 0;
}

/* Object, Kernel or BasicObject: a class whose methods come after every
   builtin class's own in a lookup */
static int bsm_root_name(const char *n) {
  return n && (sp_streq(n, "Object") || sp_streq(n, "Kernel") || sp_streq(n, "BasicObject"));
}
/* `m.super_method` where the method behind m's is a builtin's (a String
   subclass's `concat` over String#concat, a class's `to_s` over Kernel#to_s):
   CRuby answers the builtin's Method, bound to m's receiver. The capture m is
   a `recv.method(:sym)` here (or a local holding that capture alone), and the
   call becomes that capture again with its receiver, marked (bsm_owner) so desugar_builtin_method_obj below makes
   the builtin's wrapper whose call binds the builtin's own method, whatever
   the program defines in front of it. A Method of an entry over late layers
   and a class method's are left as they were. */
/* The builtin class whose method is behind method mi's, for super_method call id to answer (the checks below), or
   NULL where the step is the program's own, a layer's, or none. */
static const char *bsm_builtin_parent(Compiler *c, int id, int mi) {
  if (mi < 0 || mi >= c->nscopes) return NULL;
  const Scope *m = &c->scopes[mi];
  if (m->is_cmethod || m->class_id < 0 || m->entry != ENTRY_NONE) return NULL;
  const char *sym = comp_scope_user_name(m);
  const char *bo = sym ? comp_super_bowner(c, m, sym) : NULL;
  if (!bo) return NULL;
  /* a method of the program behind it is the super_method's, unless it is
     an Object, Kernel or BasicObject reopening's and the builtin answers
     ahead of those (String#concat before an Object#concat), as the super
     call's own lookup takes it */
  int t = cplan_super_target(c, -1, m, NULL);
  if (t < 0) t = cplan_super_method_target(c, mi);
  if (t >= 0) {
    int tk = c->scopes[t].class_id;
    const char *tn = tk >= 0 ? c->classes[tk].name : "Object";
    if (!bsm_root_name(tn) || bsm_root_name(bo)) return NULL;
  }
  /* an undef_method of the name in a class between them that has run
     where the super_method is asked stops the lookup: none, nil (one above
     the builtin's class is behind it, and does not) */
  int par = c->classes[m->class_id].parent;
  if (par >= 0 && c->classes[par].name && !builtin_table_known(c->classes[par].name)) {
    int u = cplan_undef_at(c, id, par, sym);   /* (the record's answer at the call, else the table's) */
    if (u > 0 || (u < 0 && cplan_undef_stops(c, id, par, sym))) return NULL;
  }
  return bo;
}
/* `o.method(s).super_method`, the capture by a name the run gives (its arms, dyn_send_arms, each a capture by a
   literal name): where some arm's method has a builtin's behind it, the call becomes
   `(r = o; t = r.method(s); t.name == :sym && t.owner == K ? r.method(:sym) : ... : t.super_method)`, each such
   arm's the builtin's Method as desugar_builtin_super_method makes it for a literal name, the rest the super_method
   it was. 1 when it rewrote id. */
static int bsm_dynamic_name(Compiler *c, int id, int x) {
  NodeTable *nt = (NodeTable *)c->nt;
  int narm = 0;
  const char *xn = nt_kind(nt, x) == NK_CallNode ? nt_str(nt, x, "name") : NULL;
  const int *arms = xn && sp_streq(xn, "method") ? nt_arr(nt, x, "dyn_send_arms", &narm) : NULL;
  if (!arms || narm <= 0) return 0;
  enum { BSD_CAP = 32 };
  int mis[BSD_CAP], n = 0;
  const char *bos[BSD_CAP], *asyms[BSD_CAP];
  for (int k = 0; k < narm; k++) {
    if (!is_method_obj_call(c, arms[k])) return 0;
    int mi = method_obj_target_mi(c, arms[k]);
    const char *bo = bsm_builtin_parent(c, id, mi);
    if (!bo) continue;
    /* (the name the arm's capture was made by, as the Method's #name answers: an alias's own) */
    const char *as = method_sym_arg(c, arms[k]);
    if (!as) as = comp_scope_user_name(&c->scopes[mi]);
    int dup = 0;
    for (int i = 0; i < n && !dup; i++) dup = mis[i] == mi && sp_streq(asyms[i], as);
    if (dup) continue;
    if (n == BSD_CAP) return 0;
    mis[n] = mi; bos[n] = bo; asyms[n] = as; n++;
  }
  if (!n) return 0;
  /* (the builtin's Method binds the receiver as its type has it: a boxed one would call the program's method again) */
  int recv = nt_ref(nt, x, "receiver");
  if (recv >= 0 && infer_type(c, recv) == TY_POLY) return 0;
  char tn[96], rn[96];
  snprintf(tn, sizeof tn, "__bsd_%s", comp_node_tag(c, id));
  snprintf(rn, sizeof rn, "__bsr_%s", comp_node_tag(c, id));
  int base = nt->count;
  /* the receiver, read once into rn, which the send and each of its arms read */
  if (recv >= 0) {
    nt_node_set_ref(nt, x, "receiver", ast_lvar_read(nt, rn));
    for (int k = 0; k < narm; k++)
      if (nt_ref(nt, arms[k], "receiver") == recv) nt_node_set_ref(nt, arms[k], "receiver", ast_lvar_read(nt, rn));
  }
  int fb = te_call(nt, ast_lvar_read(nt, tn), "super_method", -1, -1);
  nt_node_set_int(nt, fb, "bsm_dyn_done", 1);
  int tail = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, tail, "statements", te_stmts1(nt, fb));
  for (int i = n - 1; i >= 0; i--) {
    const Scope *m = &c->scopes[mis[i]];
    const char *sym = comp_scope_user_name(m);
    int s1 = ast_sym(nt, asyms[i]), s2 = ast_sym(nt, sym);
    nt_node_set_str(nt, s1, "unescaped", asyms[i]);
    nt_node_set_str(nt, s2, "unescaped", sym);
    int same_name = te_call(nt, te_call(nt, ast_lvar_read(nt, tn), "name", -1, -1), "==", te_args1(nt, s1), -1);
    int same_owner = te_call(nt, te_call(nt, ast_lvar_read(nt, tn), "owner", -1, -1), "==",
                             te_args1(nt, te_const(nt, c->classes[m->class_id].name)), -1);
    int both = nt_new_node(nt, "AndNode");
    nt_node_set_ref(nt, both, "left", same_name);
    nt_node_set_ref(nt, both, "right", same_owner);
    int cap = te_call(nt, recv >= 0 ? ast_lvar_read(nt, rn) : nt_new_node(nt, "SelfNode"), "method", te_args1(nt, s2), -1);
    nt_node_set_str(nt, cap, "bsm_owner", bos[i]);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", both);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, cap));
    nt_node_set_ref(nt, ifn, "subsequent", tail);
    if (i > 0) {
      int els = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, els, "statements", te_stmts1(nt, ifn));
      tail = els;
    }
    else tail = ifn;
  }
  int st[3], ns = 0;
  if (recv >= 0) st[ns++] = ast_lvar_write(nt, rn, recv);
  st[ns++] = ast_lvar_write(nt, tn, x);
  st[ns++] = tail;
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, st, ns));
  nt_node_set_int(nt, id, "bsm_dyn_of", x + 1);   /* (the super_method of x it is, for a Method it holds: boxed_method_held) */
  comp_stamp_scope_from(c, base, id);
  Scope *ss = comp_scope_of(c, id);
  if (ss) {
    scope_local_intern(ss, tn);
    if (recv >= 0) scope_local_intern(ss, rn);
  }
  return 1;
}
/* `o.method(:sym).super_method` with o a value that may hold more than one class: the capture is the poly
   wrapper's, so no one method's parent tells. For each class of the program whose sym is a method of its own chain
   with a builtin's behind it (bsm_builtin_parent), the call becomes
   `(r = o; r.instance_of?(K) ? B.instance_method(:sym).bind(r) : ... : r.method(:sym).super_method)`: the builtin
   B's own method bound to the receiver, as CRuby's super_method answers it; any other class keeps the super_method
   it was. 1 when it rewrote id. */
static int bsm_poly_recv(Compiler *c, int id, int x) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, x, "receiver");
  const char *sym = method_sym_arg(c, x);
  if (recv < 0 || !sym || infer_type(c, recv) != TY_POLY) return 0;
  /* (an object's own method of the name, an extend or a prepend puts one ahead of the class's that its class
     does not tell) */
  if (bam_program_prepends(nt)) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, e)
    if (nt_name_is(nt, e, SYM_EXTEND)) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (nt_ref(nt, d, "receiver") >= 0 && nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), sym)) return 0;
  enum { BSP_CAP = 32 };
  int ks[BSP_CAP], n = 0;
  const char *bos[BSP_CAP];
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k]) || !c->classes[k].name) continue;
    int mk = call_target(c, -1, k, sym, 0, NULL);
    const char *bo = mk >= 0 && c->scopes[mk].class_id >= 0 ? bsm_builtin_parent(c, id, mk) : NULL;
    if (!bo) continue;
    if (n == BSP_CAP) return 0;
    ks[n] = k; bos[n] = bo; n++;
  }
  if (!n) return 0;
  char rn[96];
  snprintf(rn, sizeof rn, "__bsp_%s", comp_node_tag(c, id));
  int base = nt->count;
  nt_node_set_ref(nt, x, "receiver", ast_lvar_read(nt, rn));
  int fb = te_call(nt, x, "super_method", -1, -1);
  nt_node_set_int(nt, fb, "bsm_dyn_done", 1);
  int tail = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, tail, "statements", te_stmts1(nt, fb));
  for (int i = n - 1; i >= 0; i--) {
    int s = ast_sym(nt, sym);
    nt_node_set_str(nt, s, "unescaped", sym);
    int bm;
    if (bsm_root_name(bos[i])) {
      /* (Object's, Kernel's or BasicObject's: the capture desugar_builtin_method_obj makes the builtin's wrapper of,
         whose call is the builtin's own whatever the receiver's class defines. Its receiver is the local narrowed
         to K by an is_a? around it, as a split's arm is: a wrapper of a boxed receiver dispatches its call on the
         receiver's class, the program's method again) */
      int sub = 0;
      for (int d = 0; d < c->nclasses && !sub; d++)
        sub = d != ks[i] && !comp_class_is_module(c, &c->classes[d]) && is_descendant(c, d, ks[i]);
      if (sub) {
        /* (a class below K, which the is_a? leaves in: no one class to narrow to) */
        int ra[2] = { te_const(nt, "NotImplementedError"),
                      nt_new_str_like(nt, -1, "spinel: Method#super_method of a value whose class is known only at run "
                                              "time, over an Object or Kernel method, of a class that has a subclass, is "
                                              "not supported") };
        int rargs = nt_new_node(nt, "ArgumentsNode");
        nt_node_set_arr(nt, rargs, "arguments", ra, 2);
        bm = te_call(nt, -1, "raise", rargs, -1);
      }
      else {
        int cap = te_call(nt, ast_lvar_read(nt, rn), "method", te_args1(nt, s), -1);
        nt_node_set_str(nt, cap, "bsm_owner", bos[i]);
        nt_node_set_int(nt, cap, "bsm_cls", ks[i] + 1);
        bm = nt_new_node(nt, "IfNode");
        nt_node_set_ref(nt, bm, "predicate",
                        te_call(nt, ast_lvar_read(nt, rn), "is_a?", te_args1(nt, te_class_test(nt, c->classes[ks[i]].name)), -1));
        nt_node_set_ref(nt, bm, "statements", te_stmts1(nt, cap));
      }
    }
    else {
      int um = te_call(nt, te_const(nt, bos[i]), "instance_method", te_args1(nt, s), -1);
      bm = te_call(nt, um, "bind", te_args1(nt, ast_lvar_read(nt, rn)), -1);
      nt_node_set_int(nt, bm, "bsm_bind", 1);   /* (a super_method's: the owner alone, `String#concat`) */
    }
    int test = te_call(nt, ast_lvar_read(nt, rn), "instance_of?", te_args1(nt, te_class_test(nt, c->classes[ks[i]].name)), -1);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", test);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, bm));
    nt_node_set_ref(nt, ifn, "subsequent", tail);
    if (i > 0) {
      int els = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, els, "statements", te_stmts1(nt, ifn));
      tail = els;
    }
    else tail = ifn;
  }
  int st[2] = { ast_lvar_write(nt, rn, recv), tail };
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, st, 2));
  comp_stamp_scope_from(c, base, id);
  Scope *ss = comp_scope_of(c, id);
  if (ss) scope_local_intern(ss, rn);
  return 1;
}
/* `x.super_method` where x is a Method whose capture no node names (handed through a call, `id(o.method(:sym))`):
   for each capture `o.method(:sym)` of the program whose method has a builtin's behind it (bsm_builtin_parent), the
   call becomes `(t = x; t.name == :sym && t.owner == K ? t.receiver.method(:sym) : ... : t.super_method)`, each
   such arm the builtin's Method bound to the Method's receiver, as desugar_builtin_super_method makes it for a
   capture it sees; the rest the super_method it was. 1 when it rewrote id. */
static int bsm_held_capture(Compiler *c, int id, int x) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (infer_type(c, x) != TY_METHOD) return 0;
  enum { BSH_CAP = 32 };
  int mis[BSH_CAP], n = 0;
  const char *bos[BSH_CAP];
  for (int a = an_calls_named_first(c, "method"); a >= 0; a = an_calls_named_next(a)) {
    if (nt_str(nt, a, "bsm_owner") || !is_method_obj_call(c, a)) continue;
    int mi = method_obj_target_mi(c, a);
    const char *bo = bsm_builtin_parent(c, id, mi);
    if (!bo) continue;
    int dup = 0;
    for (int i = 0; i < n && !dup; i++) dup = mis[i] == mi;
    if (dup) continue;
    if (n == BSH_CAP) return 0;
    mis[n] = mi; bos[n] = bo; n++;
  }
  if (!n) return 0;
  char tn[96];
  snprintf(tn, sizeof tn, "__bsh_%s", comp_node_tag(c, id));
  int base = nt->count;
  int fb = te_call(nt, ast_lvar_read(nt, tn), "super_method", -1, -1);
  nt_node_set_int(nt, fb, "bsm_dyn_done", 1);
  int tail = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, tail, "statements", te_stmts1(nt, fb));
  for (int i = n - 1; i >= 0; i--) {
    const Scope *m = &c->scopes[mis[i]];
    const char *sym = comp_scope_user_name(m);
    int s1 = ast_sym(nt, sym), s2 = ast_sym(nt, sym);
    nt_node_set_str(nt, s1, "unescaped", sym);
    nt_node_set_str(nt, s2, "unescaped", sym);
    int same_name = te_call(nt, te_call(nt, ast_lvar_read(nt, tn), "name", -1, -1), "==", te_args1(nt, s1), -1);
    int same_owner = te_call(nt, te_call(nt, ast_lvar_read(nt, tn), "owner", -1, -1), "==",
                             te_args1(nt, te_const(nt, c->classes[m->class_id].name)), -1);
    int both = nt_new_node(nt, "AndNode");
    nt_node_set_ref(nt, both, "left", same_name);
    nt_node_set_ref(nt, both, "right", same_owner);
    /* (the Method's receiver reads as a box: the builtin's own method bound to it, as bsm_poly_recv binds one;
       an Object, Kernel or BasicObject one is the capture bsm_poly_recv makes, its receiver narrowed to K) */
    int rv = te_call(nt, ast_lvar_read(nt, tn), "receiver", -1, -1), cap;
    if (!bsm_root_name(bos[i])) {
      int um = te_call(nt, te_const(nt, bos[i]), "instance_method", te_args1(nt, s2), -1);
      cap = te_call(nt, um, "bind", te_args1(nt, rv), -1);
      nt_node_set_int(nt, cap, "bsm_bind", 1);
    }
    else {
      int k = m->class_id, sub = 0;
      for (int d = 0; d < c->nclasses && !sub; d++)
        sub = d != k && !comp_class_is_module(c, &c->classes[d]) && is_descendant(c, d, k);
      if (sub) continue;
      char rn[96];
      snprintf(rn, sizeof rn, "__bshr_%s_%d", comp_node_tag(c, id), i);
      int bcap = te_call(nt, ast_lvar_read(nt, rn), "method", te_args1(nt, s2), -1);
      nt_node_set_str(nt, bcap, "bsm_owner", bos[i]);
      nt_node_set_int(nt, bcap, "bsm_cls", k + 1);
      int nar = nt_new_node(nt, "IfNode");
      nt_node_set_ref(nt, nar, "predicate",
                      te_call(nt, ast_lvar_read(nt, rn), "is_a?", te_args1(nt, te_class_test(nt, c->classes[k].name)), -1));
      nt_node_set_ref(nt, nar, "statements", te_stmts1(nt, bcap));
      int cs[2] = { ast_lvar_write(nt, rn, rv), nar };
      cap = nt_new_node(nt, "ParenthesesNode");
      nt_node_set_ref(nt, cap, "body", ast_stmts(nt, cs, 2));
      Scope *rs = comp_scope_of(c, id);
      if (rs) scope_local_intern(rs, rn);
    }
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", both);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, cap));
    nt_node_set_ref(nt, ifn, "subsequent", tail);
    if (i > 0) {
      int els = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, els, "statements", te_stmts1(nt, ifn));
      tail = els;
    }
    else tail = ifn;
  }
  int st[2] = { ast_lvar_write(nt, tn, x), tail };
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, st, 2));
  comp_stamp_scope_from(c, base, id);
  Scope *ss = comp_scope_of(c, id);
  if (ss) scope_local_intern(ss, tn);
  return 1;
}
int desugar_builtin_super_method(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const names[] = { "super_method", NULL };
  int *calls, ncalls = an_calls_named_any(c, names, nt->count, &calls);
  int changed = 0;
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0) continue;
    int an = 0; nt_call_args(nt, id, &an);
    int x = nt_ref(nt, id, "receiver");
    if (an || x < 0 || nt_int(nt, id, "bsm_dyn_done", 0)) continue;
    /* the capture itself, or a local that holds that one capture alone */
    int mn = method_recv_node(c, x);
    if (mn < 0) { int r = bsm_dynamic_name(c, id, x); changed |= r ? r : bsm_held_capture(c, id, x); continue; }
    if (mn != x && nt_kind(nt, x) != NK_LocalVariableReadNode) continue;
    const char *xn = nt_str(nt, mn, "name");
    if (!xn || !sp_streq(xn, "method")) continue;
    /* (a capture this pass made is the builtin's Method: its super_method is the builtin's own, below) */
    if (nt_str(nt, mn, "bsm_owner")) continue;
    int mi = method_obj_target_mi(c, mn);
    const char *bo = bsm_builtin_parent(c, id, mi);
    if (!bo) { if (mn == x) changed |= bsm_poly_recv(c, id, x); continue; }
    const char *sym = comp_scope_user_name(&c->scopes[mi]);
    /* id becomes `recv.method(:sym)`: the capture's receiver (self where it
       has none), or a local's Method's own (`m.receiver`), which the local
       is read once for */
    int base = nt->count, xr;
    if (mn == x) {
      xr = nt_ref(nt, x, "receiver");
      if (xr < 0) xr = nt_new_node(nt, "SelfNode");
    }
    else {
      xr = nt_new_node(nt, "CallNode");
      nt_node_set_str(nt, xr, "name", "receiver");
      nt_node_set_ref(nt, xr, "receiver", x);
    }
    int sy = ast_sym(nt, sym);
    nt_node_set_str(nt, sy, "unescaped", sym);
    int args = ast_args(nt, &sy, 1);
    nt_node_set_str(nt, id, "name", "method");
    nt_node_set_ref(nt, id, "receiver", xr);
    nt_node_set_ref(nt, id, "arguments", args);
    nt_node_set_str(nt, id, "bsm_owner", bo);
    comp_stamp_scope_from(c, base, id);
    changed = 1;
  }
  free(calls);
  return changed;
}

/* The wrapper a Kernel function's Method id (`method(:format)`, receiverless) binds:
   `def __bam_N(*__bam_r) = format(*__bam_r)`, the capture's symbol retargeted at it. kcls >= 0: a class method's
   `method(:const_get)`, whose call names that class; kern: the call is Kernel's own function, whatever the program
   defines in front of it. 0 where an earlier pass made it already. */
/* Does local read r, of an Array or a Hash type as inference has it so far, also take a literal of the
   other kind (`x = []; x = {a: 1} if c`): an empty literal takes its type from the other write here, and
   the local is boxed in the end, so a Method made on it binds through the boxed form */
/* Is r a read of a parameter of the block it stands in that the block also writes (`|v| v = "a" if c;
   v.method(:m)`)? The first ask types the slot by the write alone, ahead of the values the block is given, and the
   wrapper made then is kept: one that takes any value (BAM_KIND_POLY) binds whatever the slot holds. */
/* Is r a read of the yielder `Enumerator.new { |y| }` hands its block? A value of its own, which the pushes on it
   (`y << v`) type as an Array until desugar_yielder_block_arg pins it boxed: a capture on it takes the boxed
   receiver's wrapper, which binds the Yielder's method. */
static int bam_enum_yielder_read(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(nt, r, "name");
  const int *par = comp_parent_map(c);
  int up = (int)nt_int(nt, r, "depth", 0);
  for (int p = par ? par[r] : -1, d = 0; nm && p >= 0 && d < 4096; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_scope_owner_kind(k) && k != NK_BlockNode && k != NK_LambdaNode) return 0;
    if (k != NK_BlockNode && k != NK_LambdaNode) continue;
    if (up-- > 0) continue;
    const char *yn = k == NK_BlockNode ? block_param_name(c, p, 0) : NULL;
    int call = par[p];
    if (!yn || !sp_streq(yn, nm) || call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != p ||
        !sp_streq(nt_str(nt, call, "name"), "new"))
      return 0;
    int er = nt_ref(nt, call, "receiver");
    const char *ecn = er >= 0 && nt_is_const_ref_kind(nt_kind(nt, er)) ? key_name(c, er) : NULL;
    return ecn && sp_streq(ecn, "Enumerator");
  }
  return 0;
}
static int bam_block_param_rewritten(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode || nt_int(nt, r, "depth", 0)) return 0;
  const char *nm = nt_str(nt, r, "name");
  const int *par = comp_parent_map(c);
  int blk = -1;
  for (int p = par ? par[r] : -1, d = 0; p >= 0 && d < 4096 && blk < 0; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_BlockNode || k == NK_LambdaNode) blk = p;
    else if (nt_is_scope_owner_kind(k)) return 0;
  }
  int bp = blk >= 0 ? nt_ref(nt, blk, "parameters") : -1;
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  /* (the parameter itself, or the `P_` one the block's local is copied from) */
  const char *pn = NULL;
  for (int i = 0; nm && i < rn && !pn; i++) {
    const char *qn = nt_kind(nt, rq[i]) == NK_RequiredParameterNode ? nt_str(nt, rq[i], "name") : NULL;
    if (qn && (sp_streq(qn, nm) || (!strncmp(qn, "P_", 2) && sp_streq(qn + 2, nm)))) pn = qn;
  }
  if (!pn) return 0;
  int sc = c->nscope[r];
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (c->nscope[w] != sc || nt_int(nt, w, "depth", 0) || !sp_streq(nt_str(nt, w, "name"), nm)) continue;
    int v = nt_ref(nt, w, "value");
    if (v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, v, "name"), pn)) continue;
    return 1;
  }
  return 0;
}
static int bam_local_mixes_containers(Compiler *c, int r, TyKind rt) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode || !(ty_is_array(rt) || ty_is_hash(rt))) return 0;
  const char *nm = nt_str(nt, r, "name");
  int sc = c->nscope[r], ary = 0, hash = 0;
  if (!nm || nt_int(nt, r, "depth", 0)) return 0;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (c->nscope[w] != sc || nt_int(nt, w, "depth", 0) || !sp_streq(nt_str(nt, w, "name"), nm)) continue;
    NodeKind vk = nt_kind(nt, nt_paren_single(nt, nt_ref(nt, w, "value")));
    ary |= vk == NK_ArrayNode;
    hash |= vk == NK_HashNode;
  }
  return ary && hash;
}
/* Is r a read of a local that a statement of its scope writes a value not
   typed yet, beside a write that is (`|v| v = "a" if c; v.method(:m)`,
   where the block's parameter comes in by such a write; or a parameter
   of the scope it writes)? Its type so far
   is the typed write's alone, which is not all the local may hold. */
static int bam_local_partly_typed(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode || nt_int(nt, r, "depth", 0)) return 0;
  const char *nm = nt_str(nt, r, "name");
  int sc = c->nscope[r];
  if (!nm) return 0;
  /* (a parameter of the scope is such a write: the call sites type it) */
  int param = 0;
  if (sc >= 0 && sc < c->nscopes)
    for (int i = 0; i < c->scopes[sc].nparams && !param; i++)
      param = c->scopes[sc].pnames[i] && sp_streq(c->scopes[sc].pnames[i], nm);
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    if (c->nscope[w] != sc || nt_int(nt, w, "depth", 0) || !sp_streq(nt_str(nt, w, "name"), nm)) continue;
    int v = nt_ref(nt, w, "value");
    if (param || (v >= 0 && infer_type(c, v) == TY_UNKNOWN)) return 1;
  }
  /* (and a target of a multiple assignment, `a, b = pair(1)`: the local takes its element of the values boxed,
     whatever the element's type says, and a typed wrapper's capture raised NameError) */
  NT_FOREACH_KIND(nt, NK_LocalVariableTargetNode, t)
    if (c->nscope[t] == sc && !nt_int(nt, t, "depth", 0) && sp_streq(nt_str(nt, t, "name"), nm)) return 1;
  return 0;
}
/* Is r a local of the scope whose every write is an empty `{}` (through
   parentheses) or a read of itself (`h = (h)`)? No store types such a Hash
   by the time its Method is made, so its type is still unknown there; it is
   the boxed Hash codegen holds it as, and its Method takes the wrapper a
   boxed receiver's does. */
static int bam_paren_value(const NodeTable *nt, int v) {
  while (v >= 0 && nt_kind(nt, v) == NK_ParenthesesNode) {
    int b = nt_ref(nt, v, "body");
    if (b >= 0 && nt_kind(nt, b) == NK_StatementsNode) {
      int bn = 0; const int *bb = nt_arr(nt, b, "body", &bn);
      if (bn != 1) return -1;
      b = bb[0];
    }
    v = b;
  }
  return v;
}
static int bam_local_empty_hash_only(Compiler *c, int r) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, r) != NK_LocalVariableReadNode || nt_int(nt, r, "depth", 0)) return 0;
  const char *nm = nt_str(nt, r, "name");
  int sc = c->nscope[r];
  if (!nm || sc < 0 || sc >= c->nscopes) return 0;
  for (int i = 0; i < c->scopes[sc].nparams; i++)
    if (c->scopes[sc].pnames[i] && sp_streq(c->scopes[sc].pnames[i], nm)) return 0;
  int any = 0;
  for (int w = comp_lvw_first_sc(c, sc, nm); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (!sp_streq(nt_str(nt, w, "name"), nm) || c->nscope[w] != sc) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || nt_int(nt, w, "depth", 0)) return 0;
    int v = bam_paren_value(nt, nt_ref(nt, w, "value"));
    if (v < 0) return 0;
    NodeKind vk = nt_kind(nt, v);
    int en = -1;
    if (vk == NK_HashNode) nt_arr(nt, v, "elements", &en);
    else if (vk == NK_LocalVariableReadNode && !nt_int(nt, v, "depth", 0) && sp_streq(nt_str(nt, v, "name"), nm)) en = 0;
    if (en != 0) return 0;
    any = 1;
  }
  return any;
}
/* The name literal of capture `id`, its own to stamp: a send by a run-time name hands one argument to every arm
   (`send(n, "a")`, whose `method` arm captures "a"), and stamped in place each of them read the wrapper's name.
   -1 where the call has not one argument. */
static int bam_own_name_arg(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an != 1 || !av) return -1;
  if (nt_str(nt, av[0], "bam_sym")) return av[0];   /* (stamped before, so copied then) */
  int base = nt->count, a = nt_clone_subtree(nt, av[0]);
  nt_node_set_ref(nt, id, "arguments", ast_args(nt, &a, 1));
  comp_stamp_nodes_from(c, base, id);
  return a;
}
static void bam_retarget(Compiler *c, int id, const char *sym, const char *wname);
enum { BAM_KERN_CTOR = 2 };   /* (kern: the wrapper of a class's `new`, Class#new on kcls) */
static int bam_make_kernel_wrapper(Compiler *c, int id, const char *ksym, int kcls, int kern) {
  NodeTable *nt = (NodeTable *)c->nt;
  char kwname[48];
  int ctor = kern == BAM_KERN_CTOR;
  snprintf(kwname, sizeof kwname, "__bam_%s", comp_node_tag(c, id));
  if (call_target(c, -1, -1, kwname, CT_TOP | CT_SHARED, NULL) >= 0) return 0;
  /* the wrapper takes what the call sites pass (bam_call_argc above),
     `def __bam_N(__bam_r, __bam_a, ...) = Integer(__bam_r, __bam_a, ...)`,
     or `def __bam_N(*__bam_r) = puts(*__bam_r)` when they disagree; one
     parameter when there are none */
  int knf = bam_call_argc(c, id, NULL, NULL);
  /* a Kernel function's Method no site is counted for
     (`[method(:Integer)][0].call("ff", 16)`, held where the sites are not
     traced) is called through its thunk with whatever count the call
     gives: the wrapper takes any */
  if (knf < 0 && !ctor && kcls < 0 && !kern) knf = BAM_VARIADIC;
  if (knf > 8) knf = BAM_VARIADIC;
  if (knf != BAM_VARIADIC && knf < 1) knf = 1;
  /* puts, print, p and pp take any number of arguments of any kind, so
     their wrapper does too: `def __bam_N(*__bam_r) = puts(*__bam_r)`,
     which binds a thunk (emit_method_thunk) the Method is called through
     whatever a site passes. Sized from the sites alone, a Method held
     where no site is counted (an ivar) took one parameter typed from
     every boxed call of the program: a splat anywhere made it an
     Integer, and a String the program passed found no way in (the call
     raised NoMethodError for the Method). */
  /* (format and its kin take any count too, and a Method handed on to a call
     no site counts reached a one-parameter wrapper; printf's splat call is
     format's text (splat_printf_as_format), and exit, abort, putc and sleep
     dispatch on the splat's length (kernel_fn_few_counts)) */
  static const char *const KFN_VAR[] = { "format", "sprintf", "printf", "warn", "throw", "raise", "fail", "rand",
                                         "srand", "sleep", "exit", "exit!", "abort", "putc", NULL };
  int kvar = 0;
  for (int k = 0; KFN_VAR[k]; k++) if (sp_streq(ksym, KFN_VAR[k])) { kvar = 1; break; }
  /* (none of these calls a block it is passed: kout) */
  int kout = is_print_display_name(ksym) || kvar;
  if (kout)
    knf = BAM_VARIADIC;
  /* (a class's `new` hands initialize whatever a call gives: any count, keywords and a block) */
  if (ctor) knf = BAM_VARIADIC;
  /* (the conversion functions take an `exception:` keyword: their wrapper
     hands keywords on, `Integer(*__bam_r, **__bam_k)`, and they call no block) */
  int kconv = !ctor && kcls < 0 && !kern &&
              (sp_streq(ksym, "Integer") || sp_streq(ksym, "Float") || sp_streq(ksym, "Rational") || sp_streq(ksym, "Complex"));
  if (kconv) { knf = BAM_VARIADIC; kout = 1; }
  int ckw = ctor || kconv;
  int kparams, kargs;
  /* `&__bam_b` always, as the Method's own wrapper takes it: a call
     lane the sites do not name (a boxed read) carries a block too */
  bam_wrapper_params_kw(nt, NULL, knf, 1, ckw, &kparams, &kargs);
  /* (a Struct's or a Data class's `[]` constructs as its new does) */
  int kcall = ast_call(nt, -1, ctor && sp_streq(ksym, "[]") ? "new" : ksym, kargs);
  /* (a class method's capture of Module's const_get is the builtin's, whatever the class defines afterwards; a Kernel
     function's wrapper calls Kernel's own, not a singleton method of the program's on Kernel) */
  if (ctor) {
    /* `K.new(*__bam_r, **__bam_k)`: the construction a written `K.new` makes */
    int krecv = ast_const_read(nt, c->classes[kcls].name);
    comp_node_set_class(c, krecv, kcls);
    nt_node_set_ref(nt, kcall, "receiver", krecv);
    nt_set_ignore_visibility(nt, kcall, 1);   /* (Object#method takes a private one) */
  }
  else if (kcls >= 0 || kern) {
    nt_mark_builtin_call(nt, kcall);
    int krecv = ast_const_read(nt, kcls >= 0 ? c->classes[kcls].name : "Kernel");
    if (kcls >= 0) comp_node_set_class(c, krecv, kcls);
    else comp_node_set_class(c, krecv, comp_class_ref_from_core(c, CORE_KERNEL));
    nt_node_set_ref(nt, kcall, "receiver", krecv);
  }
  /* `&__bam_b` is NULL where the call passed no block, which CRuby
     treats as no block at all: the body branches on it (the same
     shape as the Method's wrapper's). Kernel's output functions
     and the others kout names never call a passed block (`p(1, &b)`
     prints 1 and leaves b alone), so their wrapper does not branch: a
     `&__bam_b` on the call has no emit lane. */
  int kbody, kbcall = -1;
  if (kout) kbody = ast_stmts(nt, &kcall, 1);
  else {
    kbcall = nt_clone_subtree(nt, kcall);
    nt_node_set_ref(nt, kbcall, "block", bam_blk_fwd(nt));
    int kpred = ast_lvar_read(nt, "__bam_b");
    int kts = ast_stmts(nt, &kbcall, 1), kes = ast_stmts(nt, &kcall, 1);
    int kel = nt_new_node(nt, "ElseNode"), kif = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, kel, "statements", kes);
    nt_node_set_ref(nt, kif, "predicate", kpred);
    nt_node_set_ref(nt, kif, "statements", kts);
    nt_node_set_ref(nt, kif, "subsequent", kel);
    kbody = ast_stmts(nt, &kif, 1);
  }
  int kdef = nt_new_node(nt, "DefNode");
  nt_node_set_str(nt, kdef, "name", kwname);
  nt_node_set_ref(nt, kdef, "parameters", kparams);
  nt_node_set_ref(nt, kdef, "body", kbody);
  nt_node_set_str(nt, kdef, "bam_sym", ksym);   /* the Method's name */
  nt_node_set_int(nt, kdef, "bam_kind", BAM_KIND_KERNEL);
  /* its #owner, Kernel's (a class's const_get is Module's, which the
     facts do not list) */
  const char *kown = ctor ? "Class" : kcls < 0 ? builtin_function_owner(ksym) : NULL;
  if (kown) nt_node_set_str(nt, kdef, "bam_owner", kown);
  if (ctor) nt_node_set_int(nt, kdef, "bam_ctor", kcls + 1);   /* the class whose `new` it is */
  Scope *kws = comp_scope_new(c, kwname, kdef);
  elab_names_add(c, kwname);   /* the Method's Symbol names it below: a call of the Method runs it */
  { kws->class_id = -1; comp_touch_scope_shape(c, kws->idx); }
  { kws->body = kbody; comp_touch_scope(kws->idx); }
  int kws_idx = c->nscopes - 1;
  collect_def_params(c, kdef, kws);
  comp_grow_node_arrays(c);
  walk_scope(c, kbody, kws_idx, -1);
  /* (the wrapper is made after the splat expansion ran: a variadic one's
     `throw(*__bam_r)` would keep the splat its count-sized arms take) */
  if (knf == BAM_VARIADIC) expand_static_splat_args(c, kcall, kcall + 1);
  if (knf == BAM_VARIADIC && kbcall >= 0) expand_static_splat_args(c, kbcall, kbcall + 1);
  bam_retarget(c, id, ksym, kwname);
  return 1;
}

/* The Kernel functions whose Method a wrapper serves (bam_make_kernel_wrapper) */
static int bam_kernel_fn_known(const char *m) {
  static const char *const KFN0[] = { "Integer", "Float", "String", "Array",
                                      "Rational", "Complex", "puts", "print",
                                      "p", "pp", "format", "sprintf", "printf", "throw",
                                      "raise", "fail", "rand", "srand", "sleep", "warn",
                                      "exit", "exit!", "abort", "putc", NULL };
  for (int k = 0; m && KFN0[k]; k++) if (sp_streq(m, KFN0[k])) return 1;
  return 0;
}

/* The classes whose instances answer Kernel function sym with a method of their own, a builtin's (Random#rand,
   Thread#raise, IO#puts) or the program's, the topmost of each subtree (is_a? takes the classes below it), into
   guards[4]: their count, -1 where there are more or a class's answer is unsure, or where an object may lack
   Kernel */
static int bam_kfn_owners(Compiler *c, const char *sym, const char **guards) {
  int nguard = 0;
  if (cplan_self_may_lack_kernel(c, sym)) return -1;
  for (int i = 0; builtin_class_at(i); i++) {
    const char *bn = builtin_class_at(i)->name;
    if (!bn || !builtin_answers_first_ahead_of(bn, sym, "Object")) continue;
    if (nguard == 4 || strchr(bn, ':')) return -1;
    guards[nguard++] = bn;
  }
  if (an_user_defines_method(c, sym))
    for (int k = 0; k < c->nclasses; k++) {
      const ClassInfo *ci = &c->classes[k];
      if (!ci->name || comp_class_is_module(c, ci) || ci->core_slot >= 0 || ci->is_native_class) continue;
      MethodLookup ml = { .def_class = -1 };
      if (call_target(c, -1, k, sym, 0, &ml) < 0 && !ml.unsure) continue;
      int par = ci->parent;
      if (par >= 0 && par < c->nclasses && !comp_class_is_module(c, &c->classes[par]) && c->classes[par].core_slot < 0) {
        MethodLookup pml = { .def_class = -1 };
        if (call_target(c, -1, par, sym, 0, &pml) >= 0 && !pml.unsure) continue;
      }
      if (nguard == 4 || ml.unsure) return -1;
      guards[nguard++] = ci->name;
    }
  return nguard;
}
/* The program's classes and modules that answer Kernel function sym with a singleton method of their own or an
   inherited one (`def self.puts`), where the class may be a value: into ks[BAM_KFN_CLASSES], their count, -1 where
   there are more or an answer is unsure. bam_kfn_owners names the classes whose instances do. */
enum { BAM_KFN_CLASSES = 8 };
static int bam_kfn_class_owners(Compiler *c, const char *sym, const char **ks) {
  int n = 0;
  /* (not an_user_defines_method, which asks for an instance's) */
  for (int k = 0; an_scopes_named_first(c, sym) >= 0 && k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (!ci->name || ci->core_slot >= 0 || ci->is_native_class) continue;
    MethodLookup ml = { .def_class = -1 };
    if (call_target(c, -1, k, sym, CT_CMETHOD, &ml) < 0 && !ml.unsure) continue;
    if (n == BAM_KFN_CLASSES || ml.unsure) return -1;
    ks[n++] = ci->name;
  }
  return n;
}

/* recv.method(:format): a Kernel function's name, which the receiver's class neither defines nor has from its
   builtin (Random#rand, Thread#raise), is Kernel's private method on it, and `method` finds private methods:
   the Method calls the function, as a receiverless capture's does. id becomes `(recv; method(:format))` over
   that capture's wrapper (the receiver kept where it may have an effect), or, for a public_method, which a
   private method fails, `(recv; raise NameError, "method 'format' for class 'Object' is private")`. A boxed
   receiver only where no class answers the name with a method of its own: else the wrapper's body chooses by
   the receiver's class (desugar_builtin_method_obj). */
static int bam_native_arity(Compiler *c, int k, const char *sym, int *arity);
static int bam_recv_kernel_fn(Compiler *c, int id, int recv, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (not a runtime name's arm, dyn_of, which its dispatch keys on the capture as it stands) */
  if (!bam_kernel_fn_known(sym) || nt_ref(nt, id, "block") >= 0 || nt_int(nt, id, "dyn_of", -1) >= 0) return 0;
  int an = 0; nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  /* (a top-level def of the name is Object's private method, the capture's) */
  MethodLookup tml = { .def_class = -1 };
  if (call_target(c, id, -1, sym, CT_TOP | CT_CAPTURE, &tml) >= 0 || tml.unsure) return 0;
  TyKind rt = infer_type(c, recv);
  const char *cname = NULL;
  const char *guards[4], *clsg[BAM_KFN_CLASSES];
  int nguard = 0;
  if (nt_int(nt, id, "bam_kfn_arm", 0)) return 0;
  if (rt == TY_POLY) {
    /* (a public_method's message names the receiver's class at run time, read off a receiver that reads again;
       one on an instance of a class with a method of its own of the name is that class's capture:
       `recv.is_a?(K) ? recv.public_method(:format) : raise(...)`) */
    if ((nguard = bam_kfn_owners(c, sym, guards)) < 0) return 0;
    if (!nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) && (nguard || bam_kfn_class_owners(c, sym, clsg) != 0)) return 0;
    if (nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) && subtree_has_side_effect(c, recv)) return 0;
  }
  else if (ty_is_object(rt)) {
    int ocid = ty_object_class(rt);
    if (ocid < 0 || ocid >= c->nclasses || !c->classes[ocid].name || comp_class_is_module(c, &c->classes[ocid])) return 0;
    MethodLookup ml = { .def_class = -1 };
    if (call_target(c, -1, ocid, sym, 0, &ml) >= 0 || ml.unsure) return 0;
    int bp = class_builtin_parent(c, ocid);
    for (int i = 0; bp != -116 && builtin_class_at(i); i++)
      if (builtin_class_at(i)->id == bp && builtin_id_has_instance_method(bp, sym)) return 0;
    /* (a native class's binding of the name, StringIO#print, is the object's public method: the capture's) */
    int nk = comp_native_answer_class(c, ocid, sym);
    if (nk >= 0 && bam_native_arity(c, nk, sym, NULL)) return 0;
    cname = c->classes[ocid].name;
  }
  else {
    cname = rt == TY_STRING ? "String" : rt == TY_INT ? "Integer" : rt == TY_FLOAT ? "Float"
          : rt == TY_SYMBOL ? "Symbol" : ty_is_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash"
          : rt == TY_RANGE || rt == TY_STR_RANGE || rt == TY_FLOAT_RANGE ? "Range" : rt == TY_TIME ? "Time" : rt == TY_NIL ? "NilClass"
          : rt == TY_BOOL ? bool_value_class(nt, recv) : NULL;
    if (!cname || builtin_method_known(cname, sym) || cplan_builtin_reopen_def(c, id, cname, sym, NULL) >= 0) return 0;
  }
  /* (an early type may be of a part alone: `[o, 1][i]` is an Integer until o, a parameter, is typed. Rewritten on
     that, the Method stayed Kernel's where o's class has its own: the capture waits for the settled types) */
  if (rt != TY_POLY && g_infer_optimistic && an_user_defines_method(c, sym)) return -1;
  int pub = nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE);
  /* (a capture that keeps its receiver's effect is a Method its readers cannot see through: only where it is only
     ever called, bam_value_only_called) */
  if (!pub && subtree_has_side_effect(c, recv) && bam_value_only_called(c, id) != 1) return 0;
  int base = nt->count;
  int m;
  if (pub) {
    char msg[300];
    int mn;
    if (cname) {
      snprintf(msg, sizeof msg, "method '%s' for class '%s' is private", sym, cname);
      mn = nt_new_frozen_str_like(nt, id, msg);
    }
    else {
      /* "method 'format' for class '" + recv.class.to_s + "' is private", where a class value's class is its
         singleton class: (recv.is_a?(Class) ? "#<Class:" + recv.to_s + ">" : recv.class.to_s) */
      snprintf(msg, sizeof msg, "method '%s' for class '", sym);
      int sg = te_call(nt, nt_new_frozen_str_like(nt, id, "#<Class:"), "+",
                       te_args1(nt, te_call(nt, nt_clone_subtree(nt, recv), "to_s", -1, -1)), -1);
      sg = te_call(nt, sg, "+", te_args1(nt, nt_new_frozen_str_like(nt, id, ">")), -1);
      int el = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, el, "statements",
                      te_stmts1(nt, te_call(nt, te_call(nt, nt_clone_subtree(nt, recv), "class", -1, -1), "to_s", -1, -1)));
      int cn = nt_new_node(nt, "IfNode");
      nt_node_set_ref(nt, cn, "predicate", te_call(nt, nt_clone_subtree(nt, recv), "is_a?", te_args1(nt, te_const(nt, "Class")), -1));
      nt_node_set_ref(nt, cn, "statements", te_stmts1(nt, sg));
      nt_node_set_ref(nt, cn, "subsequent", el);
      { int pn = nt_new_node(nt, "ParenthesesNode"); nt_node_set_ref(nt, pn, "body", te_stmts1(nt, cn)); cn = pn; }
      int head = te_call(nt, nt_new_frozen_str_like(nt, id, msg), "+", te_args1(nt, cn), -1);
      mn = te_call(nt, head, "+", te_args1(nt, nt_new_frozen_str_like(nt, id, "' is private")), -1);
    }
    /* (NameError.new(message, :format, receiver: <the receiver's class>), the name and receiver CRuby's
       NameError carries: the class read off a receiver that reads again, else a builtin's by its constant) */
    int ksym = nt_new_node(nt, "SymbolNode");
    nt_node_set_str(nt, ksym, "value", sym);
    int rcls = -1;
    if (!subtree_has_side_effect(c, recv)) rcls = te_call(nt, nt_clone_subtree(nt, recv), "class", -1, -1);
    else if (cname && !ty_is_object(rt)) rcls = te_const(nt, cname);
    int na = nt_new_node(nt, "ArgumentsNode");
    int nav[3] = { mn, ksym, -1 }, nn = 2;
    if (rcls >= 0) {
      int key = nt_new_node(nt, "SymbolNode");
      nt_node_set_str(nt, key, "value", "receiver");
      int as = nt_new_node(nt, "AssocNode");
      nt_node_set_ref(nt, as, "key", key);
      nt_node_set_ref(nt, as, "value", rcls);
      int kh = nt_new_node(nt, "KeywordHashNode");
      nt_node_set_arr(nt, kh, "elements", &as, 1);
      nav[nn++] = kh;
    }
    nt_node_set_arr(nt, na, "arguments", nav, nn);
    int exc = te_call(nt, te_const(nt, "NameError"), "new", na, -1);
    m = te_call(nt, -1, "raise", te_args1(nt, exc), -1);
  }
  else if (!subtree_has_side_effect(c, recv)) {
    /* (a receiver that reads: the capture itself drops it, which the Method's own readers find as they are) */
    nt_node_set_ref(nt, id, "receiver", -1);
    nt_subtree_blank(nt, recv);
    return bam_make_kernel_wrapper(c, id, sym, -1, 0);
  }
  else {
    m = nt_clone_subtree(nt, id);
    if (m < 0) return 0;
    nt_node_set_ref(nt, m, "receiver", -1);
  }
  int stmts[2], ns = 0;
  if (nguard) {
    int arm = nt_clone_subtree(nt, id), guard = -1;
    nt_node_set_int(nt, arm, "bam_kfn_arm", 1);
    for (int g = 0; g < nguard; g++) {
      int t = te_call(nt, nt_clone_subtree(nt, recv), "is_a?", te_args1(nt, te_const(nt, guards[g])), -1);
      nt_mark_builtin_call(nt, t);
      if (guard < 0) { guard = t; continue; }
      int or = nt_new_node(nt, "OrNode");
      nt_node_set_ref(nt, or, "left", guard);
      nt_node_set_ref(nt, or, "right", t);
      guard = or;
    }
    int el = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, el, "statements", te_stmts1(nt, m));
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", guard);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, arm));
    nt_node_set_ref(nt, ifn, "subsequent", el);
    m = ifn;
  }
  else if (subtree_has_side_effect(c, recv)) stmts[ns++] = recv;
  stmts[ns++] = m;
  int body = nt_new_node(nt, "StatementsNode");
  nt_node_set_arr(nt, body, "body", stmts, ns);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  if (!pub) bam_make_kernel_wrapper(c, m, sym, -1, 0);
  return 1;
}

/* recv.public_method(:initialize), a name Ruby makes private wherever it is defined (initialize,
   initialize_copy, respond_to_missing?, ...): whatever the receiver, CRuby's NameError,
   `raise NameError.new("method 'initialize' for class '" + recv.class.to_s + "' is private", :initialize,
   receiver: recv.class)`, the receiver read where it stands. A typed receiver of a class of the program whose
   method of the name a `public` opened is left to its capture. */
static int bam_public_auto_private(Compiler *c, int id, int recv, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (recv < 0 || !nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) || !builtin_private_object_method(sym)) return 0;
  if (nt_ref(nt, id, "block") >= 0 || subtree_has_side_effect(c, recv)) return 0;
  int an = 0; nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  /* (a class of the program the receiver can be, with a method of the name it may have made public) */
  TyKind rt = infer_type(c, recv);
  if (ty_is_object(rt) || rt == TY_POLY)
    for (int k = ty_is_object(rt) ? ty_object_class(rt) : 0; k >= 0 && k < c->nclasses; k++) {
      MethodLookup ml = { .def_class = -1 };
      if ((call_target(c, -1, k, sym, 0, &ml) >= 0 || ml.unsure) && cplan_method_vis(c, id, k, sym, 0, NULL) != SP_VIS_PRIVATE)
        return 0;
      if (rt != TY_POLY) break;
    }
  int base = nt->count;
  char msg[300];
  snprintf(msg, sizeof msg, "method '%s' for class '", sym);
  int cn = te_call(nt, te_call(nt, nt_clone_subtree(nt, recv), "class", -1, -1), "to_s", -1, -1);
  int head = te_call(nt, nt_new_frozen_str_like(nt, id, msg), "+", te_args1(nt, cn), -1);
  int mn = te_call(nt, head, "+", te_args1(nt, nt_new_frozen_str_like(nt, id, "' is private")), -1);
  int ksym = nt_new_node(nt, "SymbolNode");
  nt_node_set_str(nt, ksym, "value", sym);
  int key = nt_new_node(nt, "SymbolNode");
  nt_node_set_str(nt, key, "value", "receiver");
  int as = nt_new_node(nt, "AssocNode");
  nt_node_set_ref(nt, as, "key", key);
  nt_node_set_ref(nt, as, "value", te_call(nt, nt_clone_subtree(nt, recv), "class", -1, -1));
  int kh = nt_new_node(nt, "KeywordHashNode");
  nt_node_set_arr(nt, kh, "elements", &as, 1);
  int na = nt_new_node(nt, "ArgumentsNode");
  int nav[3] = { mn, ksym, kh };
  nt_node_set_arr(nt, na, "arguments", nav, 3);
  int m = te_call(nt, -1, "raise", te_args1(nt, te_call(nt, te_const(nt, "NameError"), "new", na, -1)), -1);
  int body = nt_new_node(nt, "StatementsNode");
  nt_node_set_arr(nt, body, "body", &m, 1);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  return 1;
}

/* K.method(:new), K a constant naming a class of the program that no `new` of the program's answers for: the
   Method of Class#new on K. Its construction is made at each call site, so the Method binds a wrapper that is
   one such site, `def __bam_N(*__bam_r, **__bam_k, &__bam_b) = K.new(*__bam_r, **__bam_k, &__bam_b)`, as a
   Kernel function's Method binds its wrapper; the capture drops the constant, which only reads. */
static int bam_class_new_takes(Compiler *c, int id, int kc, const char *sym) {
  if (kc < 0 || kc >= c->nclasses) return 0;
  const ClassInfo *ci = &c->classes[kc];
  if (!ci->name || comp_class_is_module(c, ci) || ci->core_slot >= 0 || ci->is_native_class || ci->is_builtin_const) return 0;
  /* (a class below Array, Hash, String or another builtin with a `new` of its own is built by that builtin's
     construction, which the wrapper's splat does not reach: left to the plan's refusal) */
  if (!ci->is_struct && !class_inherits_builtin_exception(c, kc) &&
      class_builtin_parent(c, kc) != builtin_class_at(CORE_OBJECT)->id) return 0;
  MethodLookup ml = { .def_class = -1 };
  return call_target(c, id, kc, sym, CT_CMETHOD | CT_CAPTURE, &ml) < 0 && !ml.unsure;
}
static int bam_class_new(Compiler *c, int id, int recv, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (an arm of a run-time name's capture, desugar_dynamic_method, shares its receiver with the call: on a constant,
     which only reads, the arm leaves it to the call) */
  int dyn = nt_int(nt, id, "dyn_of", -1) >= 0;
  /* (and a Struct's or a Data class's `[]`, which is its new: `S.method(:[])`) */
  int brk = sp_streq(sym, "[]");
  if (!(is_new_name(sym) || brk) || nt_ref(nt, id, "block") >= 0 || (dyn && !(recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)))))
    return 0;
  int an = 0; nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  if (brk && !(recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)))) return 0;
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
    int kc = const_node_class_index(c, recv);
    if (brk && (kc < 0 || kc >= c->nclasses || !(c->classes[kc].is_struct || c->classes[kc].is_data))) return 0;
    if (!bam_class_new_takes(c, id, kc, sym)) return 0;
    nt_node_set_ref(nt, id, "receiver", -1);
    if (!dyn) nt_subtree_blank(nt, recv);
    return bam_make_kernel_wrapper(c, id, sym, kc, BAM_KERN_CTOR);
  }
  /* `method(:new)` in a class method, on self or bare: self is the class or one below it, the Method that
     class's: `self.equal?(Sub) ? Sub.method(:new) : K.method(:new)`, each a capture as above */
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
  int si = c->nscope[id];
  if (si < 0 || si >= c->nscopes || !c->scopes[si].is_cmethod || c->scopes[si].class_id < 0) return 0;
  int kc = c->scopes[si].class_id, nd = 0;
  const int *ds0 = comp_descendants(c, kc, &nd);
  if (nd > 16 || !bam_class_new_takes(c, id, kc, sym)) return 0;
  int ds[16];
  for (int i = 0; i < nd; i++) { ds[i] = ds0[i]; if (!bam_class_new_takes(c, id, ds[i], sym)) return 0; }
  int base = nt->count, caps[17], ncap = 0, cls[17];
  int m = -1;
  for (int i = nd; i >= 0; i--) {   /* (the class's own last: the chain's else) */
    int k = i == nd ? kc : ds[i];
    int cap = nt_clone_subtree(nt, id);
    if (cap < 0) return 0;
    int kr = te_const(nt, c->classes[k].name);
    comp_node_set_class(c, kr, k);
    nt_node_set_ref(nt, cap, "receiver", kr);
    caps[ncap] = cap; cls[ncap++] = k;
    if (m < 0) { m = cap; continue; }
    int tr = te_const(nt, c->classes[k].name);
    comp_node_set_class(c, tr, k);
    int self = nt_new_node(nt, "SelfNode");
    int test = te_call(nt, self, "equal?", te_args1(nt, tr), -1);
    nt_mark_builtin_call(nt, test);
    int el = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, el, "statements", te_stmts1(nt, m));
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", test);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, cap));
    nt_node_set_ref(nt, ifn, "subsequent", el);
    m = ifn;
  }
  if (recv >= 0) nt_subtree_blank(nt, recv);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", te_stmts1(nt, m));
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  for (int i = 0; i < ncap; i++) {
    int r = nt_ref(nt, caps[i], "receiver");
    nt_node_set_ref(nt, caps[i], "receiver", -1);
    nt_subtree_blank(nt, r);
    bam_make_kernel_wrapper(c, caps[i], sym, cls[i], BAM_KERN_CTOR);
  }
  return 1;
}

/* Pin the body call (and its block lane's, bcall) of a boxed receiver's Method wrapper, made at site for sym, to the
   def each class of the program meets at the capture where that def is a version of the name (a later def or a
   prepend gives the class another): the Method keeps the body it was taken from, as one of a single class's does. A
   pin serves the classes below its def's too, so a class of those with a method nearer than it is pinned to its own
   (ct_pin_for_cls takes the nearest) */
static void bam_pin_class_arms(Compiler *c, int site, const char *sym, int call, int bcall) {
  int na = 0, np = 0;
  CplanClassArm *arms = cplan_capture_class_arms(c, site, sym, &na);
  int *pin = na ? sp_xmalloc(sizeof *pin * (size_t)na) : NULL;
  for (int nearer = 0; nearer < 2; nearer++) {
    int above = np;
    if (nearer && !above) break;
    for (int i = 0; i < na; i++) {
      int mi = arms[i].mi, ci = mi >= 0 ? c->scopes[mi].class_id : -1;
      if (arms[i].kind != CP_CARM_METHOD || ci < 0 || comp_class_is_module(c, &c->classes[ci]) || c->scopes[mi].is_cmethod) continue;
      int own = call_target(c, -1, arms[i].cls, sym, 0, NULL) == mi, need = nearer ? 0 : !own;
      for (int j = 0; nearer && own && j < above && !need; j++) {
        int pc = c->scopes[pin[j]].class_id;
        need = pc != ci && is_descendant(c, ci, pc);
      }
      for (int j = 0; j < np && need; j++) need = pin[j] != mi;
      if (!need) continue;
      pin[np++] = mi;
      cplan_ver_pin(c, call, mi);
      nt_node_set_int((NodeTable *)c->nt, call, "bam_cls_pins", 1);   /* (its pins are per class: ct_pin_for_cls) */
      if (bcall >= 0) { cplan_ver_pin(c, bcall, mi); nt_node_set_int((NodeTable *)c->nt, bcall, "bam_cls_pins", 1); }
    }
  }
  free(pin);
  free(arms);
}

/* `x.instance_of?(K)`, the test of a boxed capture's arm for class k (K): its reads of x are narrowed to k
   (isa_guard_local), whatever is below k or mixed into it, as the arm binds a method k is known to have */
static int bam_split_test(NodeTable *nt, int x, int k, const char *name) {
  int t = te_call(nt, x, "instance_of?", te_args1(nt, te_class_test(nt, name)), -1);
  nt_mark_builtin_call(nt, t);
  nt_node_set_int(nt, t, "bam_split_cls", k + 1);
  return t;
}

/* The receiver of a bound Method wrapper's body: `__bam_r`, or a boxed one's `__bam_r[0]` */
static int bam_recv_read(NodeTable *nt, int poly_self) {
  int r = ast_lvar_read(nt, "__bam_r");
  if (!poly_self) return r;
  int zero = ast_int(nt, 0);
  return ast_call(nt, r, "[]", ast_args(nt, &zero, 1));
}
/* `raise K, msg` */
static int bam_raise(NodeTable *nt, const char *k, int msg) {
  int ra[2] = { ast_const_read(nt, k), msg };
  return ast_call_args(nt, -1, "raise", ra, 2);
}
/* `pred ? a : b` as a statement */
static int bam_if(NodeTable *nt, int pred, int a, int b) {
  int el = nt_new_node(nt, "ElseNode"), ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &b, 1));
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &a, 1));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
/* The body of the wrapper a Method of a builtin's private method calls (builtin_private_method, owner the
   class or module that defines it, cls the receiver's class): what CRuby's method does to the value it is
   bound to, which is already built. Array#initialize replaces the elements with what Array.new answers
   for the arguments and the block, String#initialize the bytes with its argument's (none leaves them),
   Hash#initialize sets the default or the default proc, the copy family of the three replaces the
   contents with the argument's, BasicObject#initialize answers nil, respond_to_missing? false; Range's
   and Regexp's raise FrozenError, Time's TypeError, as CRuby's do on a value already built. A method or
   a call form with none of these (an exception's message, a keyword argument) raises NotImplementedError
   where it runs. Each answers the value it is bound to where CRuby's does. */
static int bam_priv_stmt(NodeTable *nt, const char *owner, const char *cls, const char *sym, int poly_self, int cargs) {
  int an = 0; const int *ae = cargs >= 0 ? nt_arr(nt, cargs, "arguments", &an) : NULL;
  int kw = 0, splat = an > 0 && nt_kind(nt, ae[0]) == NK_SplatNode;
  for (int i = 0; i < an; i++) kw |= nt_kind(nt, ae[i]) == NK_KeywordHashNode;
  int copy = sp_streq(sym, "initialize_copy") || sp_streq(sym, "initialize_dup") || sp_streq(sym, "initialize_clone");
  int stmt = -1;
  /* the first argument: a fixed one's read, or a rest's first element */
  #define BAM_ARG0() (splat ? ast_call(nt, nt_clone_subtree(nt, nt_ref(nt, ae[0], "expression")), "[]", \
                                       ast_args(nt, (int[]){ ast_int(nt, 0) }, 1)) : nt_clone_subtree(nt, ae[0]))
  /* String#initialize's keywords: encoding: is the String's encoding after it (capacity: changes nothing
     one can see) */
  if (kw && sp_streq(sym, "initialize") && sp_streq(owner, "String") && an - kw <= 1) {
    int pn = an - kw, st[2], ns = 0;
    if (pn == 1) {
      int a0 = BAM_ARG0();
      int rep = ast_call_args(nt, bam_recv_read(nt, poly_self), "replace", &a0, 1);
      st[ns++] = splat ? bam_if(nt, ast_call(nt, nt_clone_subtree(nt, nt_ref(nt, ae[0], "expression")), "empty?", -1),
                                bam_recv_read(nt, poly_self), rep)
                       : rep;
    }
    int ek = ast_sym(nt, "encoding");
    int has = ast_call_args(nt, ast_lvar_read(nt, "__bam_k"), "key?", &ek, 1);
    int ek2 = ast_sym(nt, "encoding");
    int ev = ast_call_args(nt, ast_lvar_read(nt, "__bam_k"), "[]", &ek2, 1);
    int fe = ast_call_args(nt, bam_recv_read(nt, poly_self), "force_encoding", &ev, 1);
    st[ns++] = bam_if(nt, has, fe, bam_recv_read(nt, poly_self));
    return ast_paren(nt, ast_stmts(nt, st, ns));
  }
  if (kw) stmt = -1;
  else if (sp_streq(sym, "respond_to_missing?")) stmt = nt_new_node(nt, "FalseNode");
  else if (sp_streq(sym, "initialize") && sp_streq(owner, "BasicObject")) stmt = nt_new_node(nt, "NilNode");
  else if (sp_streq(sym, "initialize") && sp_streq(owner, "Array")) {
    /* R.clear.push(*Array.new(args, &b)); a rest's by its length, Array.new taking at most two */
    int mk[2];
    for (int k = 0; k < 2; k++) {
      int nw;
      if (splat) {
        int arms[3];
        for (int n = 0; n < 3; n++) {
          int el[2];
          for (int e = 0; e < n; e++) {
            int ix = ast_int(nt, e);
            el[e] = ast_call(nt, nt_clone_subtree(nt, nt_ref(nt, ae[0], "expression")), "[]", ast_args(nt, &ix, 1));
          }
          arms[n] = ast_call(nt, ast_const_read(nt, "Array"), "new", n ? ast_args(nt, el, n) : -1);
          if (k == 0) nt_node_set_ref(nt, arms[n], "block", bam_blk_fwd(nt));
        }
        /* n == 0 ? arms[0] : n == 1 ? arms[1] : arms[2] (Array.new's own ArgumentError past two) */
        int sz[2];
        for (int q = 0; q < 2; q++) {
          int lim = ast_int(nt, q);
          sz[q] = ast_call_args(nt, ast_call(nt, nt_clone_subtree(nt, nt_ref(nt, ae[0], "expression")), "size", -1), "==", &lim, 1);
        }
        nw = ast_paren(nt, ast_stmts(nt, (int[]){ bam_if(nt, sz[0], arms[0], bam_if(nt, sz[1], arms[1], arms[2])) }, 1));
      }
      else {
        int nargs = cargs >= 0 ? nt_clone_subtree(nt, cargs) : -1;
        nw = ast_call(nt, ast_const_read(nt, "Array"), "new", nargs);
        if (k == 0) nt_node_set_ref(nt, nw, "block", bam_blk_fwd(nt));
      }
      /* (clear then concat: a typed Array takes the new elements one by one, where replace takes an Array
         of its own kind) */
      int sp = nt_new_node(nt, "SplatNode");
      nt_node_set_ref(nt, sp, "expression", nw);
      mk[k] = ast_call_args(nt, ast_call(nt, bam_recv_read(nt, poly_self), "clear", -1), "push", &sp, 1);
    }
    stmt = bam_if(nt, ast_lvar_read(nt, "__bam_b"), mk[0], mk[1]);
  }
  else if (sp_streq(sym, "initialize") && sp_streq(owner, "String")) {
    if (an == 0) stmt = bam_recv_read(nt, poly_self);
    else if (an > 1 && !splat) stmt = -1;
    else {
      int a0 = BAM_ARG0();
      int rep = ast_call_args(nt, bam_recv_read(nt, poly_self), "replace", &a0, 1);
      stmt = splat ? bam_if(nt, ast_call(nt, nt_clone_subtree(nt, nt_ref(nt, ae[0], "expression")), "empty?", -1),
                            bam_recv_read(nt, poly_self), rep)
                   : rep;
    }
  }
  else if (sp_streq(sym, "initialize") && sp_streq(owner, "Hash") && (splat || an <= 1)) {
    /* `b ? R.default_proc = b : R.default = ifnone`, then R */
    int dp = ast_lvar_read(nt, "__bam_b");
    int w1 = ast_call_args(nt, bam_recv_read(nt, poly_self), "default_proc=", &dp, 1);
    nt_set_attr_write(nt, w1, 1);
    int dv = an > 0 ? BAM_ARG0() : nt_new_node(nt, "NilNode");
    int w2 = ast_call_args(nt, bam_recv_read(nt, poly_self), "default=", &dv, 1);
    nt_set_attr_write(nt, w2, 1);
    int st[2] = { bam_if(nt, ast_lvar_read(nt, "__bam_b"), w1, w2), bam_recv_read(nt, poly_self) };
    return ast_paren(nt, ast_stmts(nt, st, 2));
  }
  else if (sp_streq(sym, "initialize") && (sp_streq(owner, "Range") || sp_streq(owner, "Regexp"))) {
    char pre[64];
    snprintf(pre, sizeof pre, "can't modify frozen %s: ", owner);
    int ins = ast_call(nt, bam_recv_read(nt, poly_self), "inspect", -1);
    int msg = ast_call_args(nt, ast_str(nt, pre), "+", &ins, 1);
    stmt = bam_raise(nt, "FrozenError", msg);
  }
  else if (sp_streq(sym, "initialize") && sp_streq(owner, "Time"))
    stmt = bam_raise(nt, "TypeError", ast_str(nt, "already initialized Time"));
  else if (copy && cls && (sp_streq(cls, "Array") || sp_streq(cls, "String") || sp_streq(cls, "Hash")) && (an == 1 || splat)) {
    int a0 = BAM_ARG0();
    stmt = ast_call_args(nt, bam_recv_read(nt, poly_self), "replace", &a0, 1);
  }
  /* a plain object's (no builtin class: a boxed receiver's last arm): Object#initialize answers nil,
     initialize_copy and its kin the receiver, of the argument's class, else TypeError */
  else if (!cls && sp_streq(sym, "initialize") && sp_streq(owner, "Exception")) stmt = -1;
  else if (!cls && sp_streq(sym, "initialize")) stmt = nt_new_node(nt, "NilNode");
  else if (!cls && copy && (an == 1 || splat)) {
    int a0 = BAM_ARG0();
    int c1 = ast_call(nt, bam_recv_read(nt, poly_self), "class", -1);
    int c2 = ast_call(nt, a0, "class", -1);
    int same = ast_call_args(nt, c1, "==", &c2, 1);
    stmt = bam_if(nt, same, bam_recv_read(nt, poly_self),
                  bam_raise(nt, "TypeError", ast_str(nt, "initialize_copy should take same class object")));
  }
  #undef BAM_ARG0
  if (stmt < 0)
    stmt = bam_raise(nt, "NotImplementedError",
                     ast_str(nt, "spinel: a call through a Method of this builtin's private method is not supported"));
  return stmt;
}
/* The body of the wrapper a Method of a builtin's private method calls (bam_priv_stmt): on a boxed
   receiver, one arm for each builtin class with a form of its own, by the value's class, then an
   exception's and a plain object's */
static int bam_priv_body(NodeTable *nt, const char *owner, const char *cls, const char *sym, int poly_self, int cargs) {
  if (cls || !poly_self) { int st = bam_priv_stmt(nt, owner, cls, sym, poly_self, cargs); return ast_stmts(nt, &st, 1); }
  static const char *const ks[] = { "Array", "String", "Hash", "Range", "Regexp", "Time", "Exception", NULL };
  int tail = -1;
  {
    const BuiltinPrivMethod *ov = builtin_private_method("Object", sym);
    tail = bam_priv_stmt(nt, ov ? ov->owner : "Kernel", NULL, sym, poly_self, cargs);
  }
  for (int i = 6; i >= 0; i--) {
    const BuiltinPrivMethod *kv = builtin_private_method(ks[i], sym);
    if (!kv) continue;
    /* (an exception has no form: NotImplementedError) */
    int arm = i == 6 ? bam_priv_stmt(nt, "Exception", NULL, "initialize", poly_self, cargs) : bam_priv_stmt(nt, kv->owner, ks[i], sym, poly_self, cargs);
    if (i == 6 && !sp_streq(sym, "initialize")) continue;
    int kc = ast_const_read(nt, ks[i]);
    int test = ast_call_args(nt, bam_recv_read(nt, poly_self), "is_a?", &kc, 1);
    tail = bam_if(nt, test, arm, tail);
  }
  return ast_stmts(nt, &tail, 1);
}
/* The builtin exception class of `K.new(...)`, a receiver whose class the capture knows where its type,
   an exception's, does not tell it; NULL for any other receiver */
static const char *bam_exc_new_class(const NodeTable *nt, int recv) {
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !nt_name_is(nt, recv, SYM_NEW)) return NULL;
  int k = nt_ref(nt, recv, "receiver");
  const char *kn = k >= 0 && nt_kind(nt, k) == NK_ConstantReadNode ? nt_str(nt, k, "name") : NULL;
  return kn && is_builtin_exception_name(kn) ? kn : NULL;
}

/* The builtin class whose private methods a value of type t has (builtin_private_method), NULL for none */
static const char *bam_priv_value_cls(const NodeTable *nt, int node, TyKind t) {
  /* (an empty literal has no type until a use gives it one) */
  if (t == TY_UNKNOWN && nt_kind(nt, node) == NK_ArrayNode) return "Array";
  if (t == TY_UNKNOWN && nt_kind(nt, node) == NK_HashNode) return "Hash";
  return t == TY_STRING ? "String" : t == TY_INT ? "Integer" : t == TY_FLOAT ? "Float" : t == TY_SYMBOL ? "Symbol"
       : ty_is_array(t) ? "Array" : ty_is_hash(t) ? "Hash" : t == TY_RANGE ? "Range" : t == TY_TIME ? "Time"
       : t == TY_REGEX ? "Regexp" : t == TY_EXCEPTION ? bam_exc_new_class(nt, node) : NULL;
}
/* A node through the one write of the locals that hold it (local_sole_write): `u = m.unbind; u.bind(x)` */
static int bam_through_locals(Compiler *c, int n, int *via_local) {
  for (int k = 0; k < 4 && n >= 0 && nt_kind(c->nt, n) == NK_LocalVariableReadNode; k++) {
    n = local_sole_write(c, n);
    *via_local = 1;
  }
  return n;
}
/* The class of the method object recv answers, Method or, where it is written as one, UnboundMethod, if it has a method
   sym; else NULL */
static const char *bam_method_value_class(Compiler *c, int recv, const char *sym) {
  int via = 0, n = bam_through_locals(c, recv, &via);
  const char *nm = n >= 0 && nt_kind(c->nt, n) == NK_CallNode ? nt_str(c->nt, n, "name") : NULL;
  const char *cls = nm && (sp_streq(nm, "unbind") || sp_streq(nm, "instance_method")) ? "UnboundMethod" : "Method";
  /* (the emitter's, of a Method it can name, which the wrapper's receiver may not be) */
  static const char *const named[] = { "bind", "bind_call", "owner", "parameters", "source_location", "super_method",
                                       "original_name", NULL };
  if (str_in(sym, named)) return NULL;
  return builtin_super_owner(cls, sym, 0) ? cls : NULL;
}
/* `v.method(:initialize).unbind.bind(obj)`, `K.instance_method(:initialize).bind(obj)` and their
   bind_call(obj, args), a private builtin method (builtin_private_method), the UnboundMethod perhaps held
   in a local: the Method bound is the one obj's own capture makes, `(v; obj.method(:initialize))`, where
   obj is a value of the class the Method was taken from, or of any class whose method of the name is the
   same module's (Kernel's initialize_copy, respond_to_missing?) where the owner is a module; a value of
   another class raises CRuby's TypeError. Any other bind is left as it was. */
static int bam_priv_rebind(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  const char *bn = nt_str(nt, id, "name");
  int bcall = bn && sp_streq(bn, "bind_call");
  int ub = nt_ref(nt, id, "receiver"), via_local = 0;
  if ((bcall ? ac < 1 : ac != 1) || ub < 0 || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) return 0;
  for (int i = 0; i < ac; i++) if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_KeywordHashNode || nt_kind(nt, av[i]) == NK_BlockArgumentNode) return 0;
  ub = bam_through_locals(c, ub, &via_local);
  if (ub < 0 || nt_kind(nt, ub) != NK_CallNode) return 0;
  const char *un = nt_str(nt, ub, "name");
  int cap = -1, src = -1;
  const char *from = NULL;
  int obj_src = 0;
  int uac = 0; nt_call_args(nt, ub, &uac);
  if (un && sp_streq(un, "unbind") && uac == 0 && nt_ref(nt, ub, "block") < 0) {
    cap = bam_through_locals(c, nt_ref(nt, ub, "receiver"), &via_local);
    if (cap < 0 || nt_kind(nt, cap) != NK_CallNode || !nt_name_is(nt, cap, SYM_METHOD)) return 0;
    src = nt_ref(nt, cap, "receiver");
    if (src < 0) return 0;
    TyKind st = infer_type(c, src);
    from = bam_priv_value_cls(nt, src, st);
    /* (a plain object's: Object's, where no class of the program's defines the name) */
    if (!from && (st == TY_POLY || ty_is_object(st))) { from = "Object"; obj_src = 1; }
  }
  else if (un && sp_streq(un, "instance_method")) {
    cap = ub; src = nt_ref(nt, cap, "receiver");
    if (src < 0 || (nt_kind(nt, src) != NK_ConstantReadNode && nt_kind(nt, src) != NK_ConstantPathNode)) return 0;
    int kc = const_node_class_index(c, src);
    if (kc >= 0 && !c->classes[kc].is_builtin_const) return 0;   /* (a class of the program's: its own capture) */
    from = nt_str(nt, src, "name");
  }
  else return 0;
  int cac = 0; const int *cav = nt_call_args(nt, cap, &cac);
  if (!from || cac != 1 || nt_kind(nt, cav[0]) != NK_SymbolNode || nt_ref(nt, cap, "block") >= 0) return 0;
  const char *sym = nt_str(nt, cav[0], "value");
  const BuiltinPrivMethod *pv = sym ? builtin_private_method(from, sym) : NULL;
  if (!pv || elab_reopen_answers(c, from, sym) || an_user_defines_method(c, sym)) return 0;
  int module_owner = sp_streq(pv->owner, "Kernel");
  if (obj_src && !module_owner) return 0;
  TyKind ot = infer_type(c, av[0]);
  const char *to = bam_priv_value_cls(nt, av[0], ot);
  if (!to && (ot == TY_POLY || ty_is_object(ot))) to = "Object";
  if (!to) return 0;
  const BuiltinPrivMethod *tv = builtin_private_method(to, sym);
  int same = module_owner ? tv && sp_streq(tv->owner, pv->owner) : sp_streq(to, from);
  /* (another class's value where the owner is a class: CRuby's TypeError, when the value's class is one
     the compile knows) */
  int mismatch = !module_owner && !same && !sp_streq(to, "Object");
  if (!same && !mismatch) return 0;
  int base = nt->count;
  int ksym = nt_new_node(nt, "SymbolNode");
  nt_node_set_str(nt, ksym, "value", sym);
  int stmts[3], ns = 0;
  /* (the receiver the capture read runs where it was written: here, unless a local holds the Method) */
  if (!via_local && subtree_has_side_effect(c, src)) stmts[ns++] = src;
  int m;
  if (mismatch) {
    char msg[96];
    snprintf(msg, sizeof msg, "bind argument must be an instance of %s", from);
    stmts[ns++] = av[0];
    int ra[2] = { ast_const_read(nt, "TypeError"), ast_str(nt, msg) };
    stmts[ns++] = ast_call_args(nt, -1, "raise", ra, 2);
    int st = ast_stmts(nt, stmts, ns);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", st);
    comp_stamp_scope_from(c, base, id);
    comp_grow_node_arrays(c);
    return 1;
  }
  if (bcall) {
    /* obj.method(:S).call(args) */
    int cm = te_call(nt, av[0], "method", te_args1(nt, ksym), -1);
    int an = nt_new_node(nt, "ArgumentsNode");
    if (ac > 1) nt_node_set_arr(nt, an, "arguments", av + 1, ac - 1);
    m = te_call(nt, cm, "call", ac > 1 ? an : -1, -1);
  }
  else m = te_call(nt, av[0], "method", te_args1(nt, ksym), -1);
  if (ns == 0 && !bcall) {
    /* (the bind is the capture: a reader of the Method finds it where the value goes) */
    nt_node_set_str(nt, id, "name", "method");
    nt_node_set_ref(nt, id, "receiver", av[0]);
    nt_node_set_ref(nt, id, "arguments", te_args1(nt, ksym));
    comp_stamp_scope_from(c, base, id);
    comp_grow_node_arrays(c);
    return 1;
  }
  stmts[ns++] = m;
  int body = ast_stmts(nt, stmts, ns);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  return 1;
}
/* `to_json` on a core value once json is required: the package's
   generator answers it (the to_json rules of the inference and the call
   emitters), with no def of the name for a Method capture to find, and
   `12.method(:to_json)` raised NameError. Its wrapper's body is the call. */
static int json_core_to_json(const char *sym) {
  return sp_streq(sym, "to_json") && sp_feature_required("json");
}

/* Whether `K.instance_method(:x)` (id) asks class k of the program for x (or
   `x=`) that an attr_* answers with no def of the name. Such a capture had
   no method to hold and was refused; it takes the accessor's wrapper, as
   `obj.method(:x)` does. A bind_call on the capture itself still binds by
   the class's helper (desugar_bind_attr_helpers). */
static int bam_user_attr_capture(Compiler *c, int id, int k, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (k < 0 || k >= c->nclasses || c->classes[k].is_builtin_const || c->classes[k].is_singleton_of ||
      comp_class_is_module(c, &c->classes[k]))
    return 0;
  int par = nt_parents(nt)[id];
  if (par >= 0 && nt_kind(nt, par) == NK_CallNode && nt_ref(nt, par, "receiver") == id && nt_name_is(nt, par, SYM_BIND_CALL))
    return 0;
  if (call_target(c, id, k, sym, CT_CAPTURE, NULL) >= 0) return 0;
  char *base = setter_base_of(sym, NULL, 0);
  int r = call_attr_target(c, -1, k, base ? base : sym, base ? CT_WRITER : 0, NULL);
  free(base);
  return r;
}
/* May the def `id` see a block its caller passes: a `&b` or `...` parameter, a `yield` or a `block_given?` /
   `iterator?` call in it (one in a nested block or def counts: an over-answer keeps the block) */
static int bam_def_sees_block(const NodeTable *nt, int id, int depth) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_BlockParameterNode || k == NK_ForwardingParameterNode || k == NK_YieldNode) return 1;
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, id, "name");
    if (cn && (sp_streq(cn, "block_given?") || sp_streq(cn, "iterator?"))) return 1;
  }
  if (depth > 400) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (bam_def_sees_block(nt, ch, depth + 1)) return 1;
  return 0;
}
/* A query only a class or module answers, which takes no block */
static int bam_module_query(const char *n) {
  static const char *const names[] = { "instance_methods", "public_instance_methods", "private_instance_methods",
                                       "protected_instance_methods", "method_defined?", "public_method_defined?",
                                       "private_method_defined?", "protected_method_defined?",
                                       "constants", "const_get", "const_defined?", "class_variables",
                                       "included_modules",
                                       "allocate", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(n, names[i])) return 1;
  return 0;
}
static int bam_capture_name(const char *n) {
  return n && (is_method_object_name(n) || is_instance_method_name(n) || sp_streq(n, "singleton_method"));
}
/* Is sym a Method capture's builtin (`method`, `public_method`, `singleton_method`, `instance_method`,
   `public_instance_method`), which takes no block and ignores one, where no method of the program by the name
   may take one? The capture may run a program's def of it (a reopened String's `def public_method(n, &b)`, a
   `def self.instance_method`), and the call's block is that def's; a def that never sees a block
   (`def method(*args)`) runs the same with it or without. An alias of the
   name, or a define_method or alias_method spelling it, keeps the block too. (The names' facts, found in one walk
   of the table and extended over the nodes added since.) */
static struct {
  const NodeTable *nt;
  int count;
  int nblk;
  const char *blk[16];
} bam_blk_cache;

static int bam_blockless_capture(Compiler *c, const char *sym) {
  /* (and a class's readers take no block; a wrapper's block lane would type them boxed) */
  if ((sp_streq(sym, "superclass") || sp_streq(sym, "ancestors") || bam_module_query(sym)) &&
      !an_user_defines_method(c, sym) && !cplan_any_cmethod_at(c, -1, sym)) return 1;
  if (!bam_capture_name(sym)) return 0;
  const NodeTable *nt = c->nt;
  if (bam_blk_cache.nt != nt || nt->count < bam_blk_cache.count) {
    bam_blk_cache.nt = nt;
    bam_blk_cache.count = 0;
    bam_blk_cache.nblk = 0;
  }
  for (int id = bam_blk_cache.count; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *dn = NULL;
    if (k == NK_DefNode) {
      dn = nt_str(nt, id, "name");
      if (!bam_capture_name(dn) || !bam_def_sees_block(nt, id, 0)) continue;
    } else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      dn = nn >= 0 ? an_literal_name(nt, nn) : NULL;
    } else if (k == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      if (!cn || !(sp_streq(cn, "define_method") || sp_streq(cn, "alias_method"))) continue;
      int an; const int *av = nt_call_args(nt, id, &an);
      dn = an >= 1 ? an_literal_name(nt, av[0]) : NULL;
    } else continue;
    if (!bam_capture_name(dn)) continue;
    int seen = 0;
    for (int q = 0; q < bam_blk_cache.nblk && !seen; q++) seen = sp_streq(bam_blk_cache.blk[q], dn);
    if (!seen && bam_blk_cache.nblk < 16) bam_blk_cache.blk[bam_blk_cache.nblk++] = dn;
  }
  bam_blk_cache.count = nt->count;
  for (int q = 0; q < bam_blk_cache.nblk; q++) if (sp_streq(bam_blk_cache.blk[q], sym)) return 0;
  return 1;
}

enum { BAM_NREADERS = 9 };

/* `K.method(:equal?)`: a Method of one of Object's methods, or of Module's queries, taken on a class value, a name no class or module of
   the program defines (an instance's or a class's own; a class a constant names: that class), nor its own reflection of the class (bam_class_value_reflects) */
static int bam_class_value_object_method(Compiler *c, int id) {
  static const char *const names[] = { "===", "equal?", "eql?", "==", "!=", "!", "instance_of?", "is_a?", "kind_of?", "nil?", "itself",
                                       "frozen?", "respond_to?", "instance_variable_get", "instance_variable_defined?",
                                       "instance_variables", "instance_variable_set", "singleton_methods",
                                       "include?", "<", "<=", ">", ">=", "<=>", NULL };
  const char *sym = method_sym_arg(c, id);
  int hit = sym && bam_module_query(sym);
  for (int i = 0; sym && names[i] && !hit; i++) hit = sp_streq(sym, names[i]);
  if (!hit) return 0;
  /* (a constant names the class: another class's method of the name is no answer of it) */
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, recv))) {
    int k = class_recv_static_ci(c, recv);
    return (k < 0 || call_target(c, -1, k, sym, CT_CMETHOD, NULL) < 0) && !class_value_reopened(c, sym) &&
           cplan_root_method(c, id, "Object", sym, NULL) < 0;
  }
  return !cplan_any_cmethod_at(c, -1, sym) && !an_user_defines_method(c, sym);
}

/* `C.method(:name)`: a Method of one of a class value's own readers, where the program gives the class no
   class method of the name. The class has no C function to bind, so the capture takes the wrapper a boxed
   receiver's does, one for the reader whatever the site. The reader's place in the list, from 1, else 0. */
static int bam_class_value_reflects(Compiler *c, int id, int recv) {
  static const char *const readers[BAM_NREADERS + 1] = { "name", "to_s", "inspect", "superclass", "ancestors", "class",
                                                         "hash", "object_id", "frozen?", NULL };
  const char *sym = method_sym_arg(c, id);
  int k = class_recv_static_ci(c, recv);
  /* (a value no fact names one class of, `k.method(:name)` on a parameter or `$!.class`: the reader where no class of
     the program defines the name, the class methods included) */
  int open_recv = k < 0 && !nt_is_const_ref_kind(nt_kind(c->nt, recv));
  for (int i = 0; sym && readers[i]; i++)
    if (sp_streq(sym, readers[i])) {
      if (open_recv) return cplan_any_cmethod_at(c, -1, sym) || an_user_defines_method(c, sym) ? 0 : i + 1;
      /* (a program's `def self.superclass` elsewhere gives the boxed call another return type: left as it was) */
      if ((sp_streq(sym, "superclass") || sp_streq(sym, "ancestors")) &&
          (cplan_any_cmethod_at(c, -1, sym) || an_user_defines_method(c, sym))) return 0;
      return k < 0 || call_target(c, -1, k, sym, CT_CMETHOD, NULL) < 0 ? i + 1 : 0;
    }
  return 0;
}

/* `v.method(:name)` on a Class value no static fact names (not a constant, self, or a one-class local or reader:
   class_recv_static_ci), of a name some class of the program has a class method of */
static int bam_dyn_class_cmethod(Compiler *c, int id, int recv) {
  const char *sym = method_sym_arg(c, id);
  if (!sym || !sym[0] || sym[0] == '_' || nt_is_const_ref_kind(nt_kind(c->nt, recv)) || nt_kind(c->nt, recv) == NK_SelfNode) return 0;
  if (class_recv_static_ci(c, recv) >= 0) return 0;
  /* (an instance variable every store gives one class binds that class's method, method_obj_lookup) */
  int ik = class_ivar_static_ci(c, recv);
  if (ik >= 0 && call_target(c, id, ik, sym, CT_CAPTURE | CT_CMETHOD, NULL) >= 0) return 0;
  if (is_new_name(sym)) return 1;
  return cplan_any_cmethod_at(c, -1, sym) || cls_value_sg_accessor_named(c, sym, name_is_plain_setter(sym));
}

/* Does native class k bind instance method sym, and with arity its Method#arity: the fixed count where every binding
   of the name takes the same one and no rest, -1 otherwise */
static int bam_native_arity(Compiler *c, int k, const char *sym, int *arity) {
  int lo = -1, hi = -1, rest = 0;
  for (int i = 0; i < c->n_native_methods; i++) {
    const NativeMethod *m = &c->native_methods[i];
    if (m->class_id != k || m->kind != 0 || !sp_streq(m->name, sym)) continue;
    if (lo < 0 || m->nargs < lo) lo = m->nargs;
    if (m->nargs > hi) hi = m->nargs;
    rest |= m->rest;
  }
  if (lo < 0) return 0;
  if (arity) *arity = lo == hi && !rest ? lo : -(lo + 1);
  return 1;
}

/* the capture `id` of `sym` made a capture of the wrapper `wname` */
static void bam_retarget(Compiler *c, int id, const char *sym, const char *wname) {
  NodeTable *nt = (NodeTable *)c->nt;
  int a = bam_own_name_arg(c, id);
  if (a < 0) return;
  if (nt_kind(nt, a) == NK_StringNode) nt_node_reset_keep_loc(nt, a, "SymbolNode");
  nt_node_set_str(nt, a, "bam_sym", sym);   /* the name the program captured */
  nt_node_set_str(nt, a, "value", wname);
}

/* Is n a `method` call on the local `nm` of scope sc? */
static int bam_method_of_local(Compiler *c, int n, const char *nm, int sc) {
  const NodeTable *nt = c->nt;
  if (n < 0 || nt_kind(nt, n) != NK_CallNode || !nt_name_is(nt, n, SYM_METHOD)) return 0;
  int r = nt_ref(nt, n, "receiver");
  const char *rn = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  return rn && c->nscope[r] == sc && sp_streq(rn, nm);
}
/* Is sym a method true or false has without the program? */
static int bam_bool_builtin_name(const char *sym) {
  static const char *const owners[] = { "TrueClass", "FalseClass", "Object", "Kernel" };
  for (int i = 0; i < 4; i++)
    if (builtin_method_known(owners[i], sym)) return 1;
  return builtin_object_method_known(sym);
}
/* Must a true or false receiver's Method of the program's def (scope rd) be
   left to the boxed lookup? Where a `&x.method(...)` boxes the local, the
   name is a builtin's too, Object and the receiver's class both define it,
   or the def takes a block, the wrapper's call would not be the def's. */
static int bam_bool_def_unfit(Compiler *c, int recv, const char *sym, int rd) {
  const NodeTable *nt = c->nt;
  if (bam_bool_builtin_name(sym)) return 1;
  /* (a `&b` def of Object's takes the boxed self, and builds; the class's own does not) */
  if (c->scopes[rd].blk_param && c->scopes[rd].class_id != comp_core_class(c, CORE_OBJECT)) return 1;
  int object_def = 0, bool_def = 0;
  for (int s = 0; s < c->nscopes; s++) {
    const Scope *k = &c->scopes[s];
    if (!k->name || k->is_cmethod || k->class_id < 0 || !sp_streq(k->name, sym)) continue;
    if (k->class_id == comp_core_class(c, CORE_OBJECT)) object_def = 1;
    else if (is_boolean_class_name(c->classes[k->class_id].name)) bool_def = 1;
  }
  if (object_def && bool_def) return 1;
  const char *nm = recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode ? nt_str(nt, recv, "name") : NULL;
  if (!nm) return 0;
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, ba)
    if (bam_method_of_local(c, nt_ref(nt, ba, "expression"), nm, c->nscope[recv])) return 1;
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && !strncmp(wn, "__fwdc_", 7) && bam_method_of_local(c, nt_ref(nt, w, "value"), nm, c->nscope[recv])) return 1;
  }
  return 0;
}

typedef struct {
  TyKind rt;
  int imcap, poly_self, int_nil;
  int imcap_reopen_int;   /* (an Integer reopen's def captured unbound: its wrapper calls a boxed-self clone) */
  const char *imcap_reopen_owner;
  int binop, unop, own_def, aset;
  int accessor, attr_decl, owner_ci, native_ci;
  int main_sg, bown, cmp_only, num_only;
  int sym_arity, have_arity;
  int reopen_def, reopen_scope;
  int priv_wrap;
  int passed, sites, sites_kw, unb_cand, unreached, slice_recv, nfwd;
  const char *sym;
  const char *alias_nm;
  const char *sub_bcls;
  const char *owner_name;
  const char *root_owner;   /* the root class or module whose program def a boxed wrapper reaches (bam_root_owner) */
  const char *bclasses;
  const char *priv_owner;
  const char *priv_cls;
} BamPlan;

/* Dispatch a single-splat rest argument on `call_node` by its runtime length. */
static void bam_dispatch_rest_splat(Compiler *c, int call_node, int only_if_args) {
  const NodeTable *nt = c->nt;
  int args = nt_ref(nt, call_node, "arguments");
  if (args < 0 || (only_if_args >= 0 && args != only_if_args)) return;
  int n = 0;
  const int *av = nt_arr(nt, args, "arguments", &n);
  int sp = n == 1 ? av[0] : -1;
  if (sp >= 0) splat_dispatch_on_length(c, call_node, &sp, 1, 0, nt_ref(nt, sp, "expression"), NULL);
}

/* The builtin module, Enumerable or Comparable, whose method sym an instance of the program's class k answers with at
   capture id: one k's chain included before the capture for sure, where no class of the program made of k defines,
   undefines or hides the name. NULL otherwise. */
static const char *bam_object_mixin(Compiler *c, int id, int k, const char *sym) {
  int ar, en = builtin_enumerable_arity(sym, &ar), nd = 0;
  if (!en && !is_comparable_module_method(sym)) return NULL;
  if (en ? !comp_enum_reaches(c, k) || !comp_enum_answers_first(c, id, k, sym)
         : !comp_comparable_reaches(c, k) || !comp_comparable_answers_first(c, id, k, sym)) return NULL;
  if (cplan_enum_may_undef(c, k, sym, 1) || !elab_class_mixins_before(c, k, id)) return NULL;
  const int *ds = comp_descendants(c, k, &nd);
  int hidden = 0;
  mtab_enter(c);
  for (int i = -1; i < nd && !hidden; i++)
    hidden = comp_method_vis_declared(c, i < 0 ? k : ds[i], sym, NULL) != SP_VIS_PUBLIC;
  mtab_leave(c);
  return hidden ? NULL : en ? "Enumerable" : "Comparable";
}

static const char *bam_root_owner(Compiler *c, int call, const char *cls, const char *sym);
/* The values bam_shows_nil has yet to look at, and the variables it has looked into, each once: a local by its slot,
   an ivar by its class (-1 at the top level) and name, a global by its name (cls -2). */
typedef struct {
  int *node, n, cap;
  struct BamNilVar { const LocalVar *lv; int cls; const char *ivar; } *var;
  int nvar, varcap;
} BamNilWalk;
static void bam_nil_push(BamNilWalk *w, int v) {
  if (v < 0) return;
  SP_VEC_ENSURE(w->node, w->cap, w->n + 1, 16);
  w->node[w->n++] = v;
}
static int bam_nil_first_visit(BamNilWalk *w, const LocalVar *lv, int cls, const char *ivar) {
  for (int i = 0; i < w->nvar; i++)
    if (w->var[i].lv == lv && (lv || (w->var[i].cls == cls && sp_streq(w->var[i].ivar, ivar)))) return 0;
  SP_VEC_ENSURE(w->var, w->varcap, w->nvar + 1, 8);
  w->var[w->nvar++] = (struct BamNilVar){ lv, cls, ivar };
  return 1;
}
/* What the calls hand parameter pi of the method s, and its default. */
static void bam_nil_push_param(Compiler *c, BamNilWalk *w, Scope *s, int pi) {
  const NodeTable *nt = c->nt;
  if (s->pdefault) bam_nil_push(w, s->pdefault[pi]);
  if (!s->name || pi == s->rest_idx || pi == s->kwrest_idx) return;
  for (int id = an_calls_named_first(c, sp_streq(s->name, "initialize") ? "new" : s->name); id >= 0; id = an_calls_named_next(id)) {
    int an = 0, en = 0; const int *av = nt_call_args(nt, id, &an);
    int a = call_param_arg(c, s, av, an, pi), kwh = an > 0 && nt_kind(nt, av[an - 1]) == NK_KeywordHashNode ? av[an - 1] : -1;
    if (a >= 0 || kwh < 0) { bam_nil_push(w, a); continue; }
    bam_nil_push(w, ie_kwhash_value(c, kwh, s->pnames[pi]));
    /* (`**{l: nil}`) */
    const int *els = nt_arr(nt, kwh, "elements", &en);
    for (int i = 0; i < en; i++) {
      int h = nt_kind(nt, els[i]) == NK_AssocSplatNode ? nt_ref(nt, els[i], "value") : -1;
      if (h >= 0 && nt_kind(nt, h) == NK_HashNode) bam_nil_push(w, ie_kwhash_value(c, h, s->pnames[pi]));
    }
  }
}
/* Does the program show a nil in the value v: one written there, in an arm of an if, or in what a variable is written
   or a parameter is handed? A value it does not show one in answers 0, though it may hold one. */
static int bam_shows_nil(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  BamNilWalk w = {0};
  int found = 0;
  bam_nil_push(&w, v);
  while (w.n > 0 && !found) {
    int e = w.node[--w.n];
    switch (nt_kind(nt, e)) {
    case NK_NilNode: found = 1; break;
    case NK_IfNode: case NK_UnlessNode: {
      int el = nt_ref(nt, e, nt_kind(nt, e) == NK_IfNode ? "subsequent" : "else_clause");
      if (el < 0 && nt_kind(nt, e) == NK_IfNode) el = nt_ref(nt, e, "else_clause");
      /* (an arm left out or with nothing in it is a nil) */
      if (el < 0 || nt_ref(nt, e, "statements") < 0) found = 1;
      bam_nil_push(&w, el);
      bam_nil_push(&w, nt_ref(nt, e, "statements"));
      break;
    }
    case NK_ElseNode: case NK_ParenthesesNode: {
      int body = nt_ref(nt, e, nt_kind(nt, e) == NK_ElseNode ? "statements" : "body");
      if (body < 0) found = 1;
      bam_nil_push(&w, body);
      break;
    }
    case NK_StatementsNode: {
      int n = 0; const int *b = nt_arr(nt, e, "body", &n);
      if (n > 0) bam_nil_push(&w, b[n - 1]);
      else found = 1;
      break;
    }
    case NK_LocalVariableReadNode: {
      const char *nm = nt_str(nt, e, "name");
      Scope *s = comp_scope_of(c, e);
      const LocalVar *lv = s && nm ? scope_local(s, nm) : NULL;
      if (!lv || !bam_nil_first_visit(&w, lv, -1, NULL)) break;
      /* (a define_method block's read of the enclosing method's local: that method's parameter) */
      Scope *ps = lv->is_param && lv->owner >= 0 && lv->owner < c->nscopes ? &c->scopes[lv->owner] : s;
      for (int i = 0; i < ps->nparams; i++)
        if (ps->pnames[i] && sp_streq(ps->pnames[i], nm)) bam_nil_push_param(c, &w, ps, i);
      NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, x) {
        Scope *ws = sp_streq(nt_str(nt, x, "name"), nm) ? comp_scope_of(c, x) : NULL;
        if (ws && scope_local(ws, nm) == lv) bam_nil_push(&w, nt_ref(nt, x, "value"));
      }
      break;
    }
    case NK_InstanceVariableReadNode: {
      const char *nm = nt_str(nt, e, "name");
      Scope *s = comp_scope_of(c, e);
      if (!s || !nm || !bam_nil_first_visit(&w, NULL, s->class_id, nm)) break;
      NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, x) {
        Scope *ws = sp_streq(nt_str(nt, x, "name"), nm) ? comp_scope_of(c, x) : NULL;
        if (ws && ws->class_id == s->class_id) bam_nil_push(&w, nt_ref(nt, x, "value"));
      }
      break;
    }
    /* (a define_method block's variable of the class body is one too, by now) */
    case NK_GlobalVariableReadNode: {
      const char *nm = nt_str(nt, e, "name");
      if (nm) nm = comp_resolve_gvar(c, nm + (nm[0] == '$'));
      if (!nm || !bam_nil_first_visit(&w, NULL, -2, nm)) break;
      NT_FOREACH_KIND(nt, NK_GlobalVariableWriteNode, x) {
        const char *xn = nt_str(nt, x, "name");
        if (xn && sp_streq(comp_resolve_gvar(c, xn + (xn[0] == '$')), nm)) bam_nil_push(&w, nt_ref(nt, x, "value"));
      }
      break;
    }
    default: break;
    }
  }
  free(w.node);
  free(w.var);
  return found;
}
/* Is capture id, `r.method(:sym)`, of an object of a class of the program's that has its own sym, or of nil, whose
   builtin class has a sym as well? */
static int bam_nil_answers_too(Compiler *c, int id, int r, TyKind rt) {
  const char *sym = sp_streq(nt_str(c->nt, id, "name"), "method") ? method_sym_arg(c, id) : NULL;
  int k = ty_object_class(rt);
  if (!sym || !sym[0] || sym[0] == '_' || k < 0 || nt_kind(c->nt, r) == NK_SelfNode) return 0;
  if (!builtin_instance_method_known("NilClass", sym) && !builtin_object_method_known(sym) && !bam_root_owner(c, id, "NilClass", sym) &&
      cplan_builtin_reopen_def(c, id, "NilClass", sym, NULL) == -1) return 0;
  return call_target(c, id, k, sym, CT_CAPTURE, NULL) >= 0 && bam_shows_nil(c, r);
}
/* Pre-compute receiver type and class-value reflection reader id for capture `id`
   before wrapper synthesis adds scopes/nodes. */
static TyKind bam_prescan_recv_type(Compiler *c, int id, int r, int *reader_out) {
  const NodeTable *nt = c->nt;
  if (r < 0) return TY_UNKNOWN;
  TyKind rt = infer_type(c, r);
  if (bam_local_mixes_containers(c, r, rt)) rt = TY_POLY;
  /* (a parameter of a kind with no nil of its own, whose `= nil` default boxes it once the rounds are over) */
  if (nt_kind(nt, r) == NK_LocalVariableReadNode && comp_scope_of(c, r)) {
    Scope *ps = comp_scope_of(c, r);
    for (int i = 0; i < ps->nparams; i++)
      if (ps->pnames[i] && sp_streq(nt_str(nt, r, "name"), ps->pnames[i]) && nil_default_boxes(c, ps, i, rt)) rt = TY_POLY;
  }
  if (rt != TY_POLY && !ty_is_nil_void_or_unknown(rt) && !ty_is_object(rt) && bam_local_partly_typed(c, r))
    rt = TY_POLY;
  /* (a proc literal's parameter a capture stores through, `->(s) { s.method(:<<).call("!") }`: the store makes
     its slot the boxed one, as a written `s << "!"` does, which holds what each call hands it) */
  if ((ty_is_array(rt) || ty_is_hash(rt)) && nt_kind(nt, r) == NK_LocalVariableReadNode &&
      an_store_call_name(method_sym_arg(c, id)) && comp_scope_of(c, r) &&
      local_proc_literal_param_of(c, comp_scope_of(c, r), nt_str(nt, r, "name")) >= 0)
    rt = TY_POLY;
  /* (an object that may be nil, of a method nil answers too, `def of(l) = l.method(:to_a)` called with a Base and with
     nil: nil's own method where it is nil, which only the boxed receiver's wrapper tells) */
  if (ty_is_object(rt) && bam_nil_answers_too(c, id, r, rt)) rt = TY_POLY;
  if (bam_block_param_rewritten(c, r)) rt = TY_POLY;
  if (ty_is_array(rt) && bam_enum_yielder_read(c, r)) rt = TY_POLY;
  if (rt == TY_CLASS && sp_streq(nt_str(nt, id, "name"), "method")) {
    if ((*reader_out = bam_class_value_reflects(c, id, r))) rt = TY_POLY;
    /* (a Class value only the run time names, `y(P) { |v| v }.method(:read)`, of a class method the program defines,
       or an Object method every class and module answers where the program defines none: boxed receiver wrapper) */
    else if (bam_dyn_class_cmethod(c, id, r)) rt = TY_POLY;
    else if (bam_class_value_object_method(c, id)) rt = TY_POLY;
  }
  /* (an empty `[]` literal, `[].method(:push)`, has no type yet: keep it boxed; a variable holding `[]` may type later) */
  int ren = -1;
  if (rt == TY_UNKNOWN && nt_kind(nt, r) == NK_ArrayNode) nt_arr(nt, r, "elements", &ren);
  if (ren == 0) rt = TY_POLY_ARRAY;
  if (rt == TY_UNKNOWN && bam_local_empty_hash_only(c, r)) rt = TY_POLY;
  /* (converged and still untyped, `[][0].method(:hash)` or an untyped parameter: codegen reads it boxed) */
  if (rt == TY_UNKNOWN && c->an.bam_open_recv_boxed) rt = TY_POLY;
  return rt;
}

static int bam_main_guarded_capture(Compiler *c, int id, const char *sym);
/* Receiverless `method(:sym)` capture: Kernel builtin forwarding wrappers, class-method
   `const_get`/`const_defined?`, or attaching an implicit `SelfNode` for Object/Module readers. */
/* A bare `method :get` in the body of a class with its own `def self.method`: written on self, it calls that. */
static int bam_body_own_method(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!cplan_any_cmethod_at(c, id, "method")) return 0;
  const Scope *s = comp_scope_of(c, id);
  if ((s && s->def_node >= 0) || id >= c->node_cap || c->node_cbody[id] < 0) return 0;
  int sn = nt_new_node(nt, "SelfNode");
  if (sn < 0) return 0;
  comp_grow_node_arrays(c);
  c->nscope[sn] = c->nscope[id];
  c->node_cbody[sn] = c->node_cbody[id];
  if (class_self_user_cmethod(c, id, sn, "method") < 0) return 0;
  nt_set_self_receiver(nt, id, sn);
  return 1;
}
/* Does self's class at bare `method(:sym)`, below Object and Kernel, define sym? (not under a run-time condition) */
static int bam_self_class_defines(Compiler *c, int id, const char *sym) {
  const Scope *s = comp_scope_of(c, id);
  int in_def = s && s->def_node >= 0;
  int k = in_def ? s->class_id : self_class_body(c, id);
  if (k < 0) return 0;
  int mi = call_target(c, id, k, sym, CT_CAPTURE | (in_def && !s->is_cmethod ? 0 : CT_CMETHOD), NULL);
  int owner = mi >= 0 ? c->scopes[mi].class_id : -1;
  const char *on = owner >= 0 ? c->classes[owner].name : NULL;
  int dn = owner >= 0 ? c->scopes[mi].def_node : -1;
  if (dn >= 0 && (nt_pass_flag(c->nt, dn, NT_PF_COND_DEF_REFL) || nt_pass_flag(c->nt, dn, NT_PF_COND_LONE) ||
                  (nt_pass_flag(c->nt, dn, NT_PF_COND_LONE_DISP) && !nt_int(c->nt, dn, "cond_all_arms", 0)))) return 0;
  return owner >= 0 && !(on && (is_object_root(on) || sp_streq(on, "Kernel")));
}
static int bam_desugar_receiverless(Compiler *c, int id, const char *nm, int kst_pre) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *ksym = method_sym_arg(c, id);
  if (!ksym || !ksym[0] || ksym[0] == '_') return 0;
  if (bam_class_new(c, id, -1, ksym)) return 1;
  if (bam_main_guarded_capture(c, id, ksym)) return 1;
  int kknown = bam_kernel_fn_known(ksym);
  if (kknown && bam_self_class_defines(c, id, ksym)) {
    int sn = nt_new_node(nt, "SelfNode");
    if (sn < 0) return 0;
    comp_grow_node_arrays(c);
    c->nscope[sn] = c->nscope[id];
    c->node_cbody[sn] = c->node_cbody[id];
    nt_set_self_receiver(nt, id, sn);
    return 1;
  }
  /* in a class method, self is the class: `method(:const_get)` binds Module#const_get to it
     where self can be no other class (`constants.grep(re).flat_map(&method(:const_get))`). */
  int kcls = -1;
  if (!kknown && (sp_streq(ksym, "const_get") || sp_streq(ksym, "const_defined?"))) {
    int ks = c->nscope[id];
    int kd = 0;
    /* (or in a class or module body) */
    int kc = ks < 0 || ks >= c->nscopes ? -1 : c->scopes[ks].is_cmethod ? c->scopes[ks].class_id : self_class_body(c, id);
    if (kc >= 0 && call_target(c, id, kc, ksym, CT_CMETHOD | CT_CAPTURE, NULL) < 0 && (comp_descendants(c, kc, &kd), kd == 0))
      kcls = kc;
    if (kcls < 0) return 0;
  } else if (!kknown) {
    /* Object's own builtin method or a Module reader on implicit self: attach SelfNode so
       the receiver capture path resolves it along self's chain. */
    Scope *es = comp_scope_of(c, id);
    int cside = es && (es->def_node >= 0 ? es->is_cmethod : id < c->node_cap && c->node_cbody[id] >= 0);
    int creader = cside && builtin_id_has_instance_method(builtin_class_id("Module"), ksym) &&
                  !cplan_any_cmethod_at(c, -1, ksym) && !an_user_defines_method(c, ksym);
    /* (and a method self's class has from Enumerable or Comparable) */
    int mixed = es && es->def_node >= 0 && !es->is_cmethod && es->class_id >= 0 &&
                call_target(c, id, es->class_id, ksym, CT_CAPTURE, NULL) < 0 &&
                bam_object_mixin(c, id, es->class_id, ksym);
    if ((creader || mixed || builtin_object_method_known(ksym)) && !an_user_defines_method(c, nm) &&
        call_target(c, id, -1, ksym, CT_TOP | CT_CAPTURE, NULL) < 0) {
      int sn = nt_new_node(nt, "SelfNode");
      if (sn < 0) return 0;
      comp_grow_node_arrays(c);
      c->nscope[sn] = c->nscope[id];
      c->node_cbody[sn] = c->node_cbody[id];
      nt_set_self_receiver(nt, id, sn);
      return 1;
    }
    return 0;
  }
  /* a user def wins where main has it at the capture; one defined only later binds Kernel's */
  int kst = kcls < 0 ? kst_pre : -1;
  if (kst == EMC_PREPEND) kst = -1;
  if (kst == EMC_MAIN || kst == EMC_STOP || kst > EMC_CORE) return 0;
  int tbl = call_target(c, -1, -1, ksym, CT_TOP | CT_SHARED, NULL) >= 0;
  if (kst < 0 && (kcls >= 0 ? call_target(c, id, -1, ksym, CT_TOP | CT_CAPTURE, NULL) >= 0 : tbl)) return 0;
  return bam_make_kernel_wrapper(c, id, ksym, kcls, kst == EMC_NONE && tbl);
}

/* Classify non-letter symbols (binary/unary operators, `[]=`, `===`/`!~`/`!`).
   Returns 1 if the symbol has a supported wrapper shape, 0 to skip. */
static int bam_classify_sym(Compiler *c, int id, int recv, TyKind rt_pre, BamPlan *p) {
  static const char *const BAM_BINOPS[] = { "+", "-", "*", "/", "%", "**",
                                            "&", "|", "^", "<<", ">>", "<=>",
                                            "==", "!=", "<", "<=", ">", ">=",
                                            "=~", "[]", NULL };
  static const char *const BAM_UNOPS[] = { "+@", "-@", "~", NULL };
  const char *sym = p->sym;
  p->aset = sp_streq(sym, "[]=") && !p->imcap && rt_pre != TY_INT_ARRAY && rt_pre != TY_STR_ARRAY;
  if ((sym[0] >= 'a' && sym[0] <= 'z') || p->aset) return 1;
  for (int k = 0; BAM_BINOPS[k]; k++) if (sp_streq(sym, BAM_BINOPS[k])) { p->binop = 1; break; }
  for (int k = 0; !p->binop && BAM_UNOPS[k]; k++) if (sp_streq(sym, BAM_UNOPS[k])) { p->unop = 1; break; }
  /* (===, !~ and ! only where the class takes them from Object or BasicObject) */
  const char *icls = rt_pre == TY_INT ? "Integer" : rt_pre == TY_FLOAT ? "Float"
                   : rt_pre == TY_RANGE || rt_pre == TY_STR_RANGE || rt_pre == TY_FLOAT_RANGE ? "Range" : NULL;
  if (icls && (sp_streq(sym, "===") || sp_streq(sym, "!~") || sp_streq(sym, "!"))) {
    p->own_def = cplan_builtin_reopen_def(c, id, icls, sym, NULL) >= 0;
    if (!p->own_def) { if (sp_streq(sym, "!")) p->unop = 1; else p->binop = 1; }
  } else if (!icls && (sp_streq(sym, "===") || sp_streq(sym, "!~") || sp_streq(sym, "!")) &&
             ((!an_user_defines_method(c, sym) && !cplan_any_cmethod_at(c, -1, sym)) ||
              (!p->imcap && nt_is_const_ref_kind(nt_kind(c->nt, recv)) && infer_type(c, recv) == TY_CLASS))) {
    if (sp_streq(sym, "!")) p->unop = 1; else p->binop = 1;
  }
  return p->binop || p->unop || p->own_def;
}

/* Resolve `Klass.instance_method(:sym)` target receiver type into `p->rt` / `p->sub_bcls`.
   Returns 1 if a wrapper should be synthesized, 0 to skip. */
static int bam_resolve_imcap(Compiler *c, int id, int recv, BamPlan *p) {
  const NodeTable *nt = c->nt;
  const char *sym = p->sym;
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  int k = (rk == NK_ConstantReadNode || rk == NK_ConstantPathNode) ? class_recv_static_ci(c, recv) : self_class_of_instance_ci(c, recv);
  /* A top-level builtin class no other reference made a class of yet: create it only
     when `sym` is one it answers so absent-name proofs stay sound. */
  if (k < 0) {
    const char *kn = rk == NK_ConstantReadNode ||
                     (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)
                     ? key_name(c, recv) : NULL;
    int kb = kn && (is_builtin_class_name(kn) || is_builtin_module_const_name(kn))
             ? builtin_class_id(kn) : 0;
    if (kb && builtin_id_has_instance_method(kb, sym)) {
      comp_class_new(c, kn, -1);
      k = c->nclasses - 1;
      elab_core_class_made(c, k);
    }
  }
  if (bam_user_attr_capture(c, id, k, sym)) { p->rt = ty_object(k); return 1; }
  if (k >= 0 && k < c->nclasses && !c->classes[k].is_builtin_const && call_target(c, -1, k, sym, 0, NULL) < 0 &&
      comp_native_answer_class(c, k, sym) >= 0 && bam_native_arity(c, comp_native_answer_class(c, k, sym), sym, NULL)) {
    p->rt = ty_object(k);
    return 1;
  }
  /* (a method the class has from the Enumerable or Comparable it includes) */
  if (k >= 0 && k < c->nclasses && !c->classes[k].is_builtin_const && !comp_class_is_module(c, &c->classes[k]) &&
      call_target(c, id, k, sym, CT_CAPTURE, NULL) < 0 && bam_object_mixin(c, id, k, sym)) {
    p->rt = ty_object(k);
    return 1;
  }
  if (k < 0 || k >= c->nclasses || !c->classes[k].is_builtin_const) return 0;
  { int rdcap = call_target(c, id, k, sym, CT_CAPTURE, NULL);
    /* a reopened Integer method is still a method of Integer's values:
       a fixnum or a boxed Bignum. Its wrapper takes the receiver boxed
       and calls a clone of the def whose self is that boxed value. */
    if (rdcap >= 0) {
      if (!sp_streq(c->classes[k].name, "Integer")) return 0;
      /* (a conditional include's copy may not be included at the capture:
         leave it to the guarded-copy path, not a boxed reopen clone) */
      if (cplan_guarded_include_module(c, c->scopes[rdcap].class_id, sym) >= 0) return 0;
      int osg = 0;
      const char *ob = NULL;
      int oci = cplan_method_owner(c, -1, rdcap, 1, &osg, &ob);
      /* (a method a module mixed into Integer defines keeps its direct
         capture: it is not a def of Integer's own, and its owner is the
         module) */
      if (oci >= 0 && oci != k) return 0;
      p->imcap_reopen_int = rdcap;
      p->imcap_reopen_owner = oci >= 0 && oci < c->nclasses && c->classes[oci].name ? c->classes[oci].name : ob;
    } }
  int bid = builtin_class_id(c->classes[k].name);
  if (p->imcap_reopen_int < 0 && (!bid || !builtin_id_has_instance_method(bid, sym))) return 0;
  p->rt = infer_builtin_self(c, k);
  /* Integer has two representations: an immediate fixnum (TY_INT) and a
     boxed Bignum (TY_BIGINT). A method captured unbound must take
     either as its receiver, so its wrapper takes the receiver boxed
     (poly self), as an Object or Numeric reopen's does: a TY_INT self
     slot read a bound Bignum's pointer as a machine integer. */
  if (p->rt == TY_INT) p->rt = TY_POLY;
  if (p->rt == ty_object(k)) p->rt = sp_streq(c->classes[k].name, "Regexp") ? TY_REGEX : TY_POLY;
  if (is_builtin_module_name(c->classes[k].name)) p->rt = TY_POLY;
  p->sub_bcls = c->classes[k].name;
  return 1;
}

/* Reuse the enclosing `__bam_` wrapper when a capture of the same name and receiver
   kind appears inside its own body (avoiding unbounded wrapper self-replication). */
static int bam_reuse_enclosing_wrapper(Compiler *c, int id, const BamPlan *p) {
  NodeTable *nt = (NodeTable *)c->nt;
  int es = id < c->node_cap && c->nscope ? c->nscope[id] : -1;
  const Scope *ess = es > 0 && es < c->nscopes ? &c->scopes[es] : NULL;
  const char *esym = ess && ess->def_node >= 0 && ess->name ? nt_str(nt, ess->def_node, "bam_sym") : NULL;
  const LocalVar *er = esym ? scope_local((Scope *)ess, "__bam_r") : NULL;
  int an0 = 0;
  if (esym) nt_call_args(nt, id, &an0);
  if (!p->imcap && esym && sp_streq(esym, p->sym) && er &&
      (er->type == p->rt || (p->rt == TY_POLY && er->type == TY_POLY_ARRAY)) && an0 == 1) {
    bam_retarget(c, id, p->sym, ess->name);
    return 1;
  }
  return 0;
}

/* The class or module of the program's def of sym the root lookup from builtin class cls meets at call (Object's for a
   top-level def), or NULL where it meets none */
static const char *bam_root_owner(Compiler *c, int call, const char *cls, const char *sym) {
  int mi = cplan_root_method(c, call, cls, sym, NULL);
  if (mi < 0) return NULL;
  /* (the body the def is written in: Kernel's for a `module Kernel` reopening's, which Object's lookup takes) */
  int dn = c->scopes[mi].def_node, k = dn >= 0 && dn < c->node_cap ? c->node_cbody[dn] : -1;
  if (k < 0) k = c->scopes[mi].class_id;
  return k >= 0 && k < c->nclasses && c->classes[k].name ? c->classes[k].name : "Object";
}
/* Does any class or module of the program define a class method named sym? */
static int bam_cmethod_named(Compiler *c, const char *sym) {
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].is_cmethod && c->scopes[s].name && sp_streq(c->scopes[s].name, sym)) return 1;
  return 0;
}
/* Resolve a user-object receiver (`ty_is_object(p->rt)`): attr/struct accessors,
   builtin subclass methods, Object builtins (and aliases), and native package bindings.
   Returns 1 if a wrapper should be synthesized, 0 if handled elsewhere. */
static int bam_resolve_object_recv(Compiler *c, int id, const char *bsm, BamPlan *p) {
  int ocid = ty_object_class(p->rt);
  int obj_accessor = 0;
  if (ocid >= 0) {
    char *base = setter_base_of(p->sym, NULL, 0);
    MethodLookup aml = { .def_class = -1 };
    if (call_attr_target(c, id, ocid, base ? base : p->sym, base ? CT_WRITER : 0, &aml)) {
      obj_accessor = 1;
      p->owner_ci = aml.def_class;
      if (base) p->binop = 1;
    }
    free(base);
  }
  if (bsm) obj_accessor = 0, p->sub_bcls = bsm;
  else if (!obj_accessor && ocid >= 0 && call_target(c, id, ocid, p->sym, CT_CAPTURE, NULL) < 0) {
    int bp = class_builtin_parent(c, ocid);
    for (int i = 0; bp != -116 && builtin_class_at(i); i++)
      if (builtin_class_at(i)->id == bp && builtin_id_has_instance_method(bp, p->sym)) {
        p->sub_bcls = builtin_class_at(i)->name;
        break;
      }
    /* (a module the class includes answers ahead of Object: Comparable#==) */
    if (!p->sub_bcls) p->sub_bcls = bam_object_mixin(c, id, ocid, p->sym);
    if (!p->sub_bcls && builtin_object_method_known(p->sym) && cplan_root_method(c, id, "Object", p->sym, NULL) < 0)
      p->sub_bcls = "Object";
    if (!p->sub_bcls) {
      const char *rn = comp_resolve_alias(c, ocid, p->sym);
      if (rn && !sp_streq(rn, p->sym) && builtin_object_method_known(rn) &&
          call_target(c, id, ocid, rn, CT_CAPTURE, NULL) < 0 && cplan_root_method(c, id, "Object", rn, NULL) < 0) {
        p->sub_bcls = "Object";
        p->alias_nm = p->sym;
        p->sym = rn;
      }
    }
  }
  if (!obj_accessor && !p->sub_bcls && ocid >= 0 && call_target(c, id, ocid, p->sym, CT_CAPTURE, NULL) < 0) {
    int nk = comp_native_answer_class(c, ocid, p->sym);
    if (nk >= 0 && bam_native_arity(c, nk, p->sym, NULL)) p->native_ci = nk;
  }
  if (!obj_accessor && !p->sub_bcls && p->native_ci < 0) {
    /* (an object's Method of a method only the program's Object reopening gives, `class Object; def mark`, which the
       class's chain lookup leaves out: the boxed receiver's wrapper, whose call reaches it) */
    if (p->imcap || ocid < 0 || is_builtin_reopen(c->classes[ocid].name) || call_target(c, id, ocid, p->sym, CT_CAPTURE, NULL) >= 0 ||
        !(p->root_owner = bam_root_owner(c, id, "Object", p->sym))) return 0;
    p->rt = TY_POLY;
  }
  if (obj_accessor) {
    CplanAccessor acc;
    cplan_accessor_met(c, id, ocid, p->sym, &acc);
    p->accessor = 1;
    p->owner_ci = acc.owner;
    p->attr_decl = acc.pos == 1 ? acc.node : -1;
  }
  return 1;
}

/* Split a boxed-local `x.method(:sym)` across classes whose `sym` has multiple
   versions (`if x.instance_of?(K) then x.method(:sym) ...`), so each arm
   captures the version live at the call site. */
static int bam_split_poly_versions(Compiler *c, int id, int recv, const char *sym, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  int bam_use = 0;
  if (rt != TY_POLY || nt_kind(nt, recv) != NK_LocalVariableReadNode || nt_int(nt, id, "bam_split_done", 0) ||
      nt_ref(nt, id, "block") >= 0)
    return 0;
  bam_use = bam_value_only_called(c, id);
  if (!bam_use && bam_value_asked(c, id)) return 0;
  int nk = 0, any_prepend = -1;
  const int *ks = poly_recv_classes(c, id, &nk);
  int vk[16], nvk = 0;
  for (int i = 0; ks && i < nk && nvk < 16; i++) {
    int k = ks[i];
    if (k < 0 || k >= c->nclasses || !c->classes[k].name || comp_class_is_module(c, &c->classes[k]) ||
        c->classes[k].is_builtin_const || c->classes[k].is_native_class || c->classes[k].ary_root > 0) continue;
    if (any_prepend < 0) any_prepend = bam_program_prepends(nt);
    if (bam_versions_of(c, k, sym, any_prepend)) vk[nvk++] = k;
  }
  if (nvk == 0) return 0;
  int base = nt->count;
  const char *rn = nt_str(nt, recv, "name");
  int fb = bo_shallow_copy(nt, id);
  if (fb < 0) return -1;
  nt_node_set_int(nt, fb, "bam_split_done", 1);
  char selv[96], capv[17][96];
  if (bam_use == 2) {
    snprintf(selv, sizeof selv, "__bms_%s", comp_node_tag(c, id));
    for (int i = 0; i <= nvk; i++) snprintf(capv[i], sizeof capv[i], "__bmv%d_%s", i, comp_node_tag(c, id));
    bam_split_reflect(c, id, nvk, selv, capv);
  }
  int tail = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, tail, "statements", bam_use == 2 ? bam_arm_stmts(nt, selv, 0, capv[0], fb) : te_stmts1(nt, fb));
  for (int i = nvk - 1; i >= 0; i--) {
    int rd = ast_lvar_read(nt, rn);
    int rd2 = ast_lvar_read(nt, rn);
    int sy = ast_sym(nt, sym);
    nt_node_set_str(nt, sy, "unescaped", sym);
    int arm = te_call(nt, rd2, "method", te_args1(nt, sy), -1);
    nt_node_set_int(nt, arm, "bam_typed_arm", 1);
    if (nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE)) nt_pass_flag_set(nt, arm, NT_PF_PUBLIC_CAPTURE);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", bam_split_test(nt, rd, vk[i], c->classes[vk[i]].name));
    nt_node_set_ref(nt, ifn, "statements", bam_use == 2 ? bam_arm_stmts(nt, selv, i + 1, capv[i + 1], arm) : te_stmts1(nt, arm));
    nt_node_set_ref(nt, ifn, "subsequent", tail);
    if (i > 0) {
      int els = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, els, "statements", te_stmts1(nt, ifn));
      tail = els;
    } else tail = ifn;
  }
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", te_stmts1(nt, tail));
  comp_stamp_scope_from(c, base, id);
  if (bam_use == 2) {
    Scope *ss = comp_scope_of(c, id);
    if (ss) lv_set_type(scope_local_intern(ss, selv), TY_INT);
    for (int i = 0; ss && i <= nvk; i++) scope_local_intern(ss, capv[i]);
  }
  return 1;
}

/* The module of a guarded include's copy rd of sym in a builtin class (cplan_guarded_include_module); -1 where rd
   is no such copy */
static int bam_guarded_copy_module(Compiler *c, int rd, const char *sym) {
  return cplan_guarded_include_module(c, c->scopes[rd].class_id, sym);
}
/* A capture id of sym on a builtin value whose class has it only from such a copy rd: CRuby's NameError where the
   include has not run. The capture becomes `(K.include?(M) || raise(NameError, ...); capture)`, the capture made on
   its next round as an ordinary one; 0 where rd is no such copy or the capture is that one */
static int bam_guarded_copy_capture(Compiler *c, int id, int rd, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  int k = c->scopes[rd].class_id, mod = nt_int(nt, id, "bam_guard_done", 0) ? -1 : bam_guarded_copy_module(c, rd, sym);
  if (mod < 0) return 0;
  const char *kn = class_ruby_name(c, k) ? class_ruby_name(c, k) : c->classes[k].name;
  const char *mn = class_ruby_name(c, mod) ? class_ruby_name(c, mod) : c->classes[mod].name;
  if (!kn || !mn) return 0;
  int base = nt->count, fb = bo_shallow_copy(nt, id);
  if (fb < 0) return 0;
  nt_node_set_int(nt, fb, "bam_guard_done", 1);
  char msg[256];
  snprintf(msg, sizeof msg, "undefined method '%s' for class '%s'", sym, kn);
  int ra[2] = { te_const(nt, "NameError"), nt_new_str_like(nt, -1, msg) };
  int rargs = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, rargs, "arguments", ra, 2);
  /* (`(K.include?(M) || raise(NameError, msg); capture)`: the Method's readers take the last statement) */
  int test = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, test, "left", te_call(nt, te_class_test(nt, kn), "include?", te_args1(nt, te_class_test(nt, mn)), -1));
  nt_node_set_ref(nt, test, "right", te_call(nt, -1, "raise", rargs, -1));
  int body[2] = { test, fb };
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, body, 2));
  comp_stamp_scope_from(c, base, id);
  return 1;
}
/* ...and a capture on main of sym, which no top-level def has, where Object has it only from a guarded include's
   copy (`include M if c` at the top level): `(Object.include?(M) || <main's NameError>; capture)`, the NameError
   the copy of the capture marked main_capture_absent raises (emit_call_method_obj), the capture binding the copy
   (method_obj_lookup) */
static int bam_main_guarded_capture(Compiler *c, int id, const char *sym) {
  NodeTable *nt = (NodeTable *)c->nt;
  int oc = comp_core_class(c, CORE_OBJECT), ks = c->nscope[id];
  if (oc < 0 || nt_int(nt, id, "bam_guard_done", 0) || nt_int(nt, id, "main_capture_absent", 0) || nt_ref(nt, id, "block") >= 0 ||
      ks < 0 || ks >= c->nscopes || !prog_is_top_scope(c, &c->scopes[ks]) || self_class_body(c, id) >= 0 ||
      comp_self_call_mi(c, id, sym) >= 0) return 0;
  int mod = cplan_guarded_include_module(c, oc, sym);
  const char *mn = mod >= 0 ? (class_ruby_name(c, mod) ? class_ruby_name(c, mod) : c->classes[mod].name) : NULL;
  if (!mn) return 0;
  int base = nt->count, fb = bo_shallow_copy(nt, id), ab = bo_shallow_copy(nt, id);
  if (fb < 0 || ab < 0) return 0;
  nt_node_set_int(nt, fb, "bam_guard_done", 1);
  nt_node_set_int(nt, ab, "main_capture_absent", 1);
  int test = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, test, "left", te_call(nt, te_class_test(nt, "Object"), "include?", te_args1(nt, te_class_test(nt, mn)), -1));
  nt_node_set_ref(nt, test, "right", ab);
  int body[2] = { test, fb };
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, body, 2));
  comp_stamp_scope_from(c, base, id);
  return 1;
}

/* Resolve builtin class/owner/arity/reopen/private metadata for `p`.
   Returns 1 if the capture resolves to a wrappable method, -1 if rewritten in place (guarded include), 0 to skip. */
static int bam_resolve_builtin_meta(Compiler *c, int id, int recv, const char *bsm, BamPlan *p) {
  const NodeTable *nt = c->nt;
  const char *sym = p->sym;
  TyKind rt = p->rt;
  p->main_sg = cplan_main_singleton_call(c, id);
  if (rt == TY_NIL && !p->sub_bcls)
    for (int i = 0; builtin_class_at(i); i++)
      if (sp_streq(builtin_class_at(i)->name, "NilClass")) {
        if (builtin_id_has_instance_method(builtin_class_at(i)->id, sym)) p->sub_bcls = "NilClass";
        break;
      }
  /* (a Proc's call, [], yield and ===: Proc's own, which take any arguments) */
  if (rt == TY_PROC && !p->sub_bcls) p->sub_bcls = "Proc";
  /* (an Enumerator's: a name its class, or a module of it, has) */
  if (rt == TY_ENUMERATOR && !p->sub_bcls && builtin_super_owner("Enumerator", sym, 0)) p->sub_bcls = "Enumerator";
  const char *bcls = rt == TY_STRING ? "String" : rt == TY_INT ? "Integer"
                   : rt == TY_FLOAT ? "Float" : rt == TY_SYMBOL ? "Symbol"
                   : ty_is_array(rt) ? "Array" : ty_is_hash(rt) ? "Hash"
                   : rt == TY_RANGE || rt == TY_STR_RANGE || rt == TY_FLOAT_RANGE ? "Range" : rt == TY_TIME ? "Time"
                   : rt == TY_ENUMERATOR ? "Enumerator"
                   : rt == TY_BOOL ? "Object" : rt == TY_NIL ? "NilClass" : p->sub_bcls;
  const char *bool_cls = rt == TY_BOOL ? bool_value_class(nt, recv) : NULL;
  if (rt == TY_BOOL && !bool_cls && !bam_bool_builtin_name(sym))
    bool_cls = bool_value_class(nt, local_sole_write(c, recv));
  p->bclasses = rt == TY_BOOL ? (bool_cls ? bool_cls : "TrueClass FalseClass") : bcls;
  int bool_op = rt == TY_BOOL && is_bit_op(sym);
  const char *op_owner = !bcls || bool_op || builtin_method_known(bcls, sym) ||
                         cplan_builtin_reopen_def(c, id, bcls, sym, NULL) >= 0 ? NULL : bam_inherited_op_owner(bcls, sym);
  p->bown = bsm || op_owner || (bcls && !bool_op && (builtin_method_known(bcls, sym) || p->sub_bcls ||
            builtin_comparable_owns(bcls, sym) || builtin_numeric_owns(bcls, sym) ||
            builtin_enumerable_owns(bcls, sym) || builtin_object_method_known(sym) || json_core_to_json(sym)));
  if (p->own_def) p->bown = 0;
  if (p->native_ci >= 0) {
    p->bown = 1;
    p->owner_name = class_ruby_name(c, p->native_ci);
    p->have_arity = bam_native_arity(c, p->native_ci, sym, &p->sym_arity);
  }
  MethodLookup rml = { .def_class = -1 };
  int bpriv = bcls && !bool_op && !builtin_method_known(bcls, sym) && builtin_private_method(bcls, sym);
  if (rt != TY_POLY && !p->main_sg && !p->bown && !bpriv && !p->own_def &&
      (call_target(c, id, -1, sym, CT_TOP | CT_CAPTURE, &rml) >= 0 || rml.kind == ML_OBJECT))
    return 0;
  if (bcls && !bool_op && !p->bown) {
    int rd = cplan_builtin_reopen_def(c, id, rt != TY_BOOL ? bcls : bool_cls ? bool_cls : "TrueClass", sym, NULL);
    if (rt == TY_BOOL && !bool_cls && rd != cplan_builtin_reopen_def(c, id, "FalseClass", sym, NULL)) rd = -1;
    if (rd >= 0 && nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) && !cplan_reopen_def_public(c, id, rd, sym)) {
      /* (a guarded include's copy, which the class may not have there: public where its module's is) */
      int gm = bam_guarded_copy_module(c, rd, sym);
      if (gm < 0 || cplan_method_vis(c, id, gm, sym, 0, NULL) != SP_VIS_PUBLIC) rd = -1;
    }
    if (rd >= 0 && rt == TY_BOOL && bam_bool_def_unfit(c, recv, sym, rd)) rd = -1;
    if (rd < 0 && !bpriv) return 0;
    /* (a guarded include's copy, `class String; include M if c`: the capture raises CRuby's NameError where the
       include has not run, bam_guarded_copy_capture) */
    if (rd >= 0 && bam_guarded_copy_capture(c, id, rd, sym)) return -1;
    if (rd >= 0) { p->reopen_def = 1; p->reopen_scope = rd; }
  }
  p->cmp_only = bcls && !builtin_method_known(bcls, sym) && builtin_comparable_owns(bcls, sym);
  p->num_only = bcls && !builtin_method_known(bcls, sym) && builtin_numeric_owns(bcls, sym);
  if (p->native_ci < 0)
    p->owner_name = bsm ? bsm : rt == TY_BOOL ? builtin_bool_method_owner(bool_cls, sym) : builtin_method_owner(bcls, sym);
  if (!p->owner_name && p->root_owner) p->owner_name = p->root_owner;
  if (p->native_ci < 0 && !bsm && p->sub_bcls && ty_is_object(rt) && !builtin_method_known(bcls, sym)) {
    const char *so = builtin_super_owner(bcls, sym, 0);
    if (so && (sp_streq(so, "Data") || sp_streq(so, "Struct"))) p->owner_name = so;
  }
  if (op_owner) {
    p->owner_name = op_owner;
    p->sym_arity = sp_streq(sym, "!") ? 0 : 1;
    p->have_arity = 1;
  }
  if (rt == TY_NIL && p->sub_bcls) p->owner_name = "NilClass";
  if (rt == TY_METHOD) p->owner_name = builtin_super_owner(bcls, sym, 0);
  /* (Comparable's == of a class that includes it, bam_object_mixin, not BasicObject's) */
  if (ty_is_object(rt) && !bsm && p->sub_bcls && sp_streq(p->sub_bcls, "Comparable")) p->owner_name = p->sub_bcls;
  if (rt == TY_BOOL && p->reopen_def && !p->owner_name)
    p->owner_name = c->classes[c->scopes[p->reopen_scope].class_id].name;
  /* (a guarded include's copy is its module's) */
  if (p->reopen_def && p->owner_ci < 0) p->owner_ci = bam_guarded_copy_module(c, p->reopen_scope, sym);
  if (!p->owner_name && p->sub_bcls) p->owner_name = builtin_super_owner(bcls, sym, 0);
  /* (a reopened Integer method captured unbound: the owner is the class
     or module its def belongs to, Integer itself or a mixed-in module) */
  if (!p->owner_name && p->imcap_reopen_int >= 0)
    p->owner_name = p->imcap_reopen_owner ? p->imcap_reopen_owner : "Integer";
  const char *pcls = bcls ? bcls : rt == TY_REGEX ? "Regexp" : rt == TY_EXCEPTION ? bam_exc_new_class(nt, recv) : NULL;
  if (!pcls && rt == TY_EXCEPTION && recv >= 0) {
    pcls = bam_exc_new_class(nt, local_sole_write(c, recv));
    if (!pcls && !an_user_defines_method(c, sym)) pcls = "Exception";
  }
  const BuiltinPrivMethod *pv = pcls && !p->reopen_def && !builtin_method_known(pcls, sym)
                              ? builtin_private_method(pcls, sym) : NULL;
  if (pv) {
    p->priv_wrap = 1;
    p->priv_owner = pv->owner;
    p->priv_cls = pcls;
    p->owner_name = pv->owner;
    p->sym_arity = pv->arity;
    p->have_arity = 1;
    if (!p->bclasses) p->bclasses = pcls;
  }
  if (p->native_ci >= 0) ;
  else if (op_owner || pv || (bcls && builtin_method_arity(bcls, sym, &p->sym_arity))) p->have_arity = 1;
  else if (p->sub_bcls) {
    int mn = -1, mx = -1;
    const char *le = NULL, *he = NULL;
    builtin_class_arity_spec(io_family_name(bcls) ? "File" : bcls, sym, &mn, &mx, &le, &he);
    if (mn >= 0) { p->sym_arity = mx >= 0 && mn == mx ? mn : -1; p->have_arity = 1; }
  } else if (p->cmp_only) { p->sym_arity = builtin_comparable_arity(sym); p->have_arity = 1; }
  else if (p->num_only && builtin_numeric_arity(sym, &p->sym_arity)) p->have_arity = 1;
  else if (bcls && builtin_enumerable_owns(bcls, sym) && builtin_enumerable_arity(sym, &p->sym_arity)) p->have_arity = 1;
  if (!p->have_arity && is_gated_exception_accessor(sym) && (rt == TY_EXCEPTION || rt == TY_POLY || rt == TY_UNKNOWN)) {
    p->sym_arity = 0;
    p->have_arity = 1;
  }
  /* (an accessor's, where every method of the name on a boxed value is one) */
  if (!p->have_arity && (rt == TY_POLY || rt == TY_EXCEPTION) && !an_user_defines_method(c, sym)) {
    const char *wb = setter_base(sym);
    if (wb ? comp_name_writer_any(c, wb) : comp_name_reader_any(c, sym) && !builtin_method_known_any(sym)) {
      p->sym_arity = wb != NULL;
      p->have_arity = 1;
    }
  }
  if (!p->have_arity) {
    int mn = -1, mx = -1;
    const char *le = NULL, *he = NULL;
    const char *acls = p->owner_name ? p->owner_name : io_family_name(bcls) ? "File" : bcls;
    if (acls) builtin_class_arity_spec(acls, sym, &mn, &mx, &le, &he);
    if (mn < 0 && acls && sp_streq(acls, "Kernel")) builtin_class_arity_spec("Object", sym, &mn, &mx, &le, &he);
    if (mn < 0) builtin_recv_arity_span(sym, &mn, &mx);
    if (mn >= 0) { p->sym_arity = mx >= 0 && mn == mx ? mn : -1; p->have_arity = 1; }
  }
  return 1;
}

/* Compute wrapper forwarding arity (`nfwd`), keyword forwarding (`sites_kw`),
   block-passed status (`passed`), and unreached-unbound status. Returns 0 to skip. */
/* Is capture id (`x.method(name)`) read only by a method of the Method that does not call it, its receiver there
   (`o.method(o.name).source_location`)? Its wrapper takes no call, so it is not sized for one: a variadic wrapper
   of a run-time name's capture hands every candidate def the extra arguments of every call, boxed. */
static int bam_capture_introspected(Compiler *c, int id) {
  static const char *const looks[] = { "source_location", "arity", "name", "owner", "receiver", "parameters",
                                       "original_name", "inspect", "to_s", "hash", NULL };
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  int up = par && id >= 0 && id < nt->count ? par[id] : -1;
  if (up < 0 || nt_kind(nt, up) != NK_CallNode || nt_ref(nt, up, "receiver") != id || nt_ref(nt, up, "block") >= 0) return 0;
  const char *nm = nt_str(nt, up, "name");
  for (int i = 0; nm && looks[i]; i++) if (sp_streq(nm, looks[i])) return 1;
  return 0;
}
static int bam_compute_arity(Compiler *c, int id, int reader_id, BamPlan *p) {
  const NodeTable *nt = c->nt;
  const char *sym = p->sym;
  int sites_kw = 0;
  p->passed = 0;
  p->sites = bam_call_argc(c, id, &p->passed, &sites_kw);
  p->unb_cand = p->imcap && p->sites == -1 && !p->passed && nt_int(nt, id, "dyn_of", -1) < 0;
  p->unreached = p->unb_cand && bam_unbound_unreached(c, id, 0);
  p->sites_kw = sites_kw && !p->binop;
  if (p->rt == TY_BOOL && p->reopen_def && p->sites >= 0 && p->sites != BAM_VARIADIC) {
    const Scope *bs = &c->scopes[p->reopen_scope];
    if (bs->rest_idx < 0 && bs->nrequired == bs->nparams && p->sites > bs->nparams) return 0;
  }
  if (p->passed == 2 && !p->reopen_def) p->passed = 0;
  p->slice_recv = ty_is_array(p->rt) || p->rt == TY_STRING ||
                  (p->sub_bcls && (sp_streq(p->sub_bcls, "Array") || sp_streq(p->sub_bcls, "String")));
  int nfwd = p->sites;
  if (p->binop) nfwd = 1;
  if (p->binop && sp_streq(sym, "[]") && !p->poly_self && p->slice_recv &&
      (p->sites == 2 || p->sites == BAM_VARIADIC))
    nfwd = p->sites;
  if (p->passed && !p->binop) {
    int f = p->have_arity && p->sym_arity >= 0 ? p->sym_arity : reader_id ? 0 : BAM_VARIADIC;
    nfwd = nfwd == -1 || nfwd == f ? f : BAM_VARIADIC;
  }
  /* (a capture no call site is traced to may be called where it is not in sight, so its wrapper takes any count;
     one only asked its source_location or arity is called nowhere: a run-time name's keeps the plain size) */
  int dyn_of = (int)nt_int(nt, id, "dyn_of", -1);   /* (a run-time name's arm: the capture is the call it was made for) */
  int untraced = p->sites == -1 && (p->imcap || dyn_of < 0 || !bam_capture_introspected(c, dyn_of));
  if (p->passed && p->binop && sp_streq(sym, "[]") && !p->poly_self && p->slice_recv)
    nfwd = BAM_VARIADIC;
  else if (p->binop && sp_streq(sym, "[]") && !p->poly_self && p->slice_recv && !p->passed && untraced)
    nfwd = BAM_VARIADIC;
  if (p->poly_self && !p->binop && !p->passed && untraced) {
    nfwd = BAM_VARIADIC;
    /* Class#new forwards the caller's keywords to initialize. */
    if (!p->imcap && is_new_name(sym)) p->sites_kw = 1;
    /* (a run-time name's arm splats into each candidate of the name, and no splat binds a `...` list's __fwd slots: such
       a name's arm is sized by the sites, keywords too, or the whole program is refused) */
    int arm = !p->imcap && nt_int(nt, id, "dyn_of", -1) >= 0;
    for (int s2 = 0; s2 < c->nscopes && (arm || !p->sites_kw); s2++) {
      const Scope *ks = &c->scopes[s2];
      if (!ks->name || (ks->is_cmethod && p->imcap) || ks->class_id < 0 || !sp_streq(ks->name, sym)) continue;
      int fwd = 0;
      for (int k = 0; arm && k < ks->nparams; k++)
        if (ks->pnames[k] && !strncmp(ks->pnames[k], "__fwd", 5)) fwd = 1;
      if (fwd && params_synthesized(c, ks)) { nfwd = p->sites; p->sites_kw = 0; break; }
      if (c->classes[ks->class_id].name && builtin_table_known(c->classes[ks->class_id].name)) continue;
      int kpn = ks->def_node >= 0 ? nt_ref(nt, ks->def_node, "parameters") : -1, kkn = 0;
      if (kpn >= 0) nt_arr(nt, kpn, "keywords", &kkn);
      const char *krn = ks->kwrest_idx >= 0 ? ks->pnames[ks->kwrest_idx] : NULL;
      if (kkn > 0 || (krn && strncmp(krn, "__", 2) != 0)) p->sites_kw = 1;
    }
  } else if (!p->poly_self && !p->binop && !p->passed && untraced && p->have_arity && p->sym_arity != 0)
    nfwd = p->sym_arity > 0 ? p->sym_arity : BAM_VARIADIC;
  if (p->reopen_scope >= 0 && p->reopen_scope < c->nscopes && !p->binop) {
    const Scope *rs = &c->scopes[p->reopen_scope];
    int rpn = rs->def_node >= 0 ? nt_ref(nt, rs->def_node, "parameters") : -1, rkn = 0;
    if (rpn >= 0) nt_arr(nt, rpn, "keywords", &rkn);
    if (rkn == 0 && rs->kwrest_idx < 0)
      nfwd = rs->rest_idx < 0 && rs->nrequired == rs->nparams ? rs->nrequired : BAM_VARIADIC;
    else { nfwd = BAM_VARIADIC; p->sites_kw = 1; }
  }
  if (p->aset) nfwd = p->sites == 2 || p->sites == 3 ? p->sites : p->slice_recv && p->sites == BAM_VARIADIC ? BAM_VARIADIC : 2;
  /* (a Proc's call, [], yield and ===, and a Method's, hand the Proc whatever they are given: a fixed count's sites check none) */
  if (p->rt == TY_PROC || (p->rt == TY_METHOD && is_proc_invoke(sym))) {
    p->binop = 0; nfwd = BAM_VARIADIC; p->sym_arity = -1; p->have_arity = 1;
    if (p->rt == TY_PROC) p->owner_name = "Proc";
  }
  if (nfwd > 8 || p->sites_kw) nfwd = BAM_VARIADIC;
  if (nfwd != BAM_VARIADIC && nfwd < 0) nfwd = 0;
  /* A singleton accessor has no method scope from which to infer the
     arity. A splat cannot reach the class value's accessor arm. */
  int writer = name_is_plain_setter(sym);
  if (p->poly_self && comp_ntype(c, nt_ref(nt, id, "receiver")) == TY_CLASS &&
      cls_value_sg_accessor_named(c, sym, writer) && !cplan_any_cmethod_at(c, -1, sym)) {
    p->have_arity = 1;
    p->sym_arity = nfwd = writer;
  }
  if (reader_id) nfwd = p->sites_kw = 0;
  p->nfwd = nfwd;
  return 1;
}

/* Build the Kernel-function boxed-receiver dispatch body (`__bam_r[0].is_a?(...) ? ... : sym(...)`),
   or return -1 when not applicable. */
static int bam_build_kfn_body(Compiler *c, int id, const char *bsm, const BamPlan *p,
                              int cargs, int call, int *kfn_else_out, int *kfn_arm_out) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *sym = p->sym;
  const char *kg[4], *kc[BAM_KFN_CLASSES];
  int nk = -1, nkc = -1;
  if (!(p->poly_self && p->rt == TY_POLY && !bsm && !p->main_sg && !nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) &&
        nt_int(nt, id, "dyn_of", -1) < 0 && bam_kernel_fn_known(sym) &&
        call_target(c, id, -1, sym, CT_TOP | CT_CAPTURE, NULL) < 0 &&
        (nk = bam_kfn_owners(c, sym, kg)) >= 0 && (nkc = bam_kfn_class_owners(c, sym, kc)) >= 0))
    return -1;
  int kfn_else;
  const char *kexp = p->nfwd != BAM_VARIADIC ? kernel_fn_too_few(sym, p->nfwd) : NULL;
  if (kexp) {
    char msg[96];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected %s)", p->nfwd, kexp);
    int ra[2] = { te_const(nt, "ArgumentError"), nt_new_str_like(nt, -1, msg) };
    int rargs = nt_new_node(nt, "ArgumentsNode");
    nt_node_set_arr(nt, rargs, "arguments", ra, 2);
    kfn_else = te_call(nt, -1, "raise", rargs, -1);
  } else {
    kfn_else = ast_call(nt, -1, sym, cargs >= 0 ? nt_clone_subtree(nt, cargs) : -1);
    nt_node_set_int(nt, kfn_else, "kernel_recv", 1);
    nt_mark_builtin_call(nt, kfn_else);
  }
  *kfn_else_out = kfn_else;
  int guard = -1;
  for (int g = 0; g < nk + nkc; g++) {
    int self0 = bam_recv_read(nt, 1);
    int t = te_call(nt, self0, g < nk ? "is_a?" : "equal?", te_args1(nt, te_const(nt, g < nk ? kg[g] : kc[g - nk])), -1);
    nt_mark_builtin_call(nt, t);
    if (guard < 0) { guard = t; continue; }
    int or_n = nt_new_node(nt, "OrNode");
    nt_node_set_ref(nt, or_n, "left", guard);
    nt_node_set_ref(nt, or_n, "right", t);
    guard = or_n;
  }
  if (guard < 0) {
    *kfn_arm_out = 0;
    return ast_stmts(nt, &kfn_else, 1);
  }
  int el = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, el, "statements", te_stmts1(nt, kfn_else));
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", guard);
  int own = nkc > 0 || an_user_defines_method(c, sym) ? bam_block_lanes(c, sym, nt_clone_subtree(nt, call), call) : call;
  nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, own));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ast_stmts(nt, &ifn, 1);
}

/* (a call the wrapper makes for itself, of the builtin whatever the program reopens) */
static int bam_builtin_call(NodeTable *nt, int recv, const char *name, int args) {
  int n = ast_call(nt, recv, name, args);
  nt_mark_builtin_call(nt, n);
  return n;
}
/* The body of the wrapper of a class value's instance method list (`K.method(:instance_methods)`), answered by its
   argument written as a literal, which the list of a class held in a value is told by:
   `__bam_a ? __bam_r[0].instance_methods : __bam_r[0].instance_methods(false)` */
static int bam_list_body(NodeTable *nt, const char *sym, int nfwd, int kw) {
  int all = ast_call(nt, bam_recv_read(nt, 1), sym, -1);
  if (nfwd == 0) return ast_stmts(nt, &all, 1);
  int no = nt_new_node(nt, "FalseNode"), own = ast_call(nt, bam_recv_read(nt, 1), sym, ast_args(nt, &no, 1));
  if (nfwd == 1) {
    int one = bam_if(nt, ast_lvar_read(nt, "__bam_a"), all, own);
    return ast_stmts(nt, &one, 1);
  }
  if (nfwd != BAM_VARIADIC) {   /* (a fixed count over the one the list takes) */
    char msg[80];
    snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected 0..1)", nfwd);
    int bad = bam_raise(nt, "ArgumentError", nt_new_str_like(nt, -1, msg));
    return ast_stmts(nt, &bad, 1);
  }
  /* (any count: `__bam_a` is the rest) */
  int zero = ast_int(nt, 0), first = bam_builtin_call(nt, ast_lvar_read(nt, "__bam_a"), "[]", ast_args(nt, &zero, 1));
  int orn = nt_new_node(nt, "OrNode");
  nt_node_set_ref(nt, orn, "left", bam_builtin_call(nt, ast_lvar_read(nt, "__bam_a"), "empty?", -1));
  nt_node_set_ref(nt, orn, "right", first);
  int one = ast_int(nt, 1), many = ast_call(nt, bam_builtin_call(nt, ast_lvar_read(nt, "__bam_a"), "size", -1), ">", ast_args(nt, &one, 1));
  int parts = nt_new_node(nt, "InterpolatedStringNode"), pv[3];
  pv[0] = nt_new_str_like(nt, -1, "wrong number of arguments (given ");
  pv[1] = nt_new_node(nt, "EmbeddedStatementsNode");
  int given = bam_builtin_call(nt, ast_lvar_read(nt, "__bam_a"), "size", -1);
  nt_node_set_ref(nt, pv[1], "statements", ast_stmts(nt, &given, 1));
  pv[2] = nt_new_str_like(nt, -1, ", expected 0..1)");
  nt_node_set_arr(nt, parts, "parts", pv, 3);
  int st[3] = { -1, bam_if(nt, many, bam_raise(nt, "ArgumentError", parts), nt_new_node(nt, "NilNode")), bam_if(nt, orn, all, own) };
  if (!kw) return ast_stmts(nt, st + 1, 2);
  /* (the list takes no keywords: those written are one more argument, a hash) */
  int kh = ast_lvar_read(nt, "__bam_k");
  st[0] = bam_if(nt, bam_builtin_call(nt, ast_lvar_read(nt, "__bam_k"), "empty?", -1), nt_new_node(nt, "NilNode"),
                 bam_builtin_call(nt, ast_lvar_read(nt, "__bam_a"), "push", ast_args(nt, &kh, 1)));
  return ast_stmts(nt, st, 3);
}

/* Synthesize the `__bam_<id>` wrapper `DefNode`, register and walk its scope,
   pin its reopen target / class arms, and expand splats. Returns the `DefNode` id. */
static int bam_synth_wrapper(Compiler *c, int id, const char *bsm, const char *wname, int reader_id, BamPlan *p) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *sym = p->sym;
  int params, cargs, wbase = nt->count;
  bam_wrapper_params_kw(nt, "__bam_r", p->nfwd, !reader_id, p->sites_kw, &params, &cargs);
  int rread = bam_recv_read(nt, p->poly_self);
  /* A reopened Integer method captured unbound: the wrapper calls a private
     clone of that def whose self is the boxed receiver, so a fixnum and a
     Bignum both run (the def's own scope takes a machine Integer only). */
  int hcall = 0, hdef_src = -1;
  char hname[48] = "";
  if (p->imcap_reopen_int >= 0) {
    int hdef0 = c->scopes[p->imcap_reopen_int].def_node;
    hdef_src = hdef0;
    snprintf(hname, sizeof hname, "__bam_s_%s", comp_node_tag(c, id));
    int hdef = hdef0 >= 0 ? bam_boxed_reopen_clone(c, hdef0, hname) : -1;
    if (hdef >= 0) {
      int hbody = nt_ref(nt, hdef, "body");
      Scope *hs = comp_scope_new(c, hname, hdef);
      elab_names_add(c, hname);
      hs->class_id = -1; comp_touch_scope_shape(c, hs->idx);
      hs->body = hbody; comp_touch_scope(hs->idx);
      int hidx = c->nscopes - 1;
      collect_def_params(c, hdef, hs);
      comp_grow_node_arrays(c);
      walk_scope(c, hbody, hidx, -1);
      /* (the block-aware mark ran before this wrapper existed: a clone
         whose body yields, or asks block_given?, yields too) */
      { int root = hbody, hn = 0, hy = 0;
        int *hids = nt_subtree_ids(nt, &root, 1, &hn);
        for (int j = 0; hids && j < hn && !hy; j++) {
          NodeKind hk = nt_kind(nt, hids[j]);
          if (hk == NK_YieldNode) hy = 1;
          else if (hk == NK_CallNode && nt_ref(nt, hids[j], "receiver") < 0) {
            const char *hm = nt_str(nt, hids[j], "name");
            if (hm && (sp_streq(hm, "block_given?") || sp_streq(hm, "iterator?"))) hy = 1;
          }
        }
        free(hids);
        if (hy) { c->scopes[hidx].yields = 1; comp_touch_scope(hidx); } }
      hcall = 1;
    }
  }
  int call = nt_new_node(nt, "CallNode");
  int slice_alias = p->nfwd == BAM_VARIADIC && sp_streq(sym, "slice") && !p->poly_self && p->slice_recv;
  /* (an Enumerator's with_object is its each_with_object, which builtins/enumerable.rb serves: bam_block_lanes) */
  int wo_alias = p->rt == TY_ENUMERATOR && sp_streq(sym, "with_object");
  nt_node_set_str(nt, call, "name", hcall ? hname : slice_alias ? "[]" : wo_alias ? "each_with_object"
                                    /* (a Proc's ===, [] and yield are its call, which takes any count, where === on a value takes one) */
                                    : p->rt == TY_PROC ? "call" : sym);
  nt_node_set_ref(nt, call, "receiver", hcall ? -1 : rread);
  /* (not on a boxed receiver, whose writer may be a def: a Method gives what that returns, an
     assignment its argument. A Hash's default= and default_proc=, a File's lineno=, pos= and
     timeout= and a SizedQueue's max= stay assignments: beside a program's writer of the name, a
     plain call may have no arm for them, or two) */
  if (name_is_plain_setter(sym) &&
      (!p->poly_self || ty_poly_face_owners(sym, 1, 0, 1, 1) || sp_streq(sym, "lineno=") ||
       sp_streq(sym, "max=") || sp_streq(sym, "pos=") || sp_streq(sym, "timeout=")))
    nt_set_attr_write(nt, call, 1);
  nt_set_ignore_visibility(nt, call, 1);
  if (hcall) {
    /* the boxed receiver becomes the clone's leading `__self` argument */
    int an = 0; const int *av = cargs >= 0 ? nt_arr(nt, cargs, "arguments", &an) : NULL;
    int *na = (int *)malloc(sizeof(int) * (size_t)(an + 1));
    if (na) {
      na[0] = rread;
      for (int j = 0; j < an; j++) na[j + 1] = av[j];
      int hargs = nt_new_node(nt, "ArgumentsNode");
      if (hargs >= 0) { nt_node_set_arr(nt, hargs, "arguments", na, an + 1); nt_node_set_ref(nt, call, "arguments", hargs); }
      free(na);
    }
  }
  else {
    if (p->main_sg || bsm) nt_mark_builtin_call(nt, call);
    if (nt_int(nt, id, "dyn_of", -1) >= 0) nt_node_set_int(nt, call, "dyn_arm", 1);
    if (cargs >= 0) nt_node_set_ref(nt, call, "arguments", cargs);
  }
  if (p->poly_self && core_method_vis("Enumerable", sym, 0, NULL) == 1) nt_node_set_int(nt, call, "stands_written", 1);
  if (!p->priv_wrap && p->poly_self && p->rt == TY_POLY && !p->binop && builtin_private_method("Object", sym) &&
      !an_user_defines_method(c, sym))
    p->priv_wrap = 1;
  int body = -1, kfn_else = -1, kfn_arm = 1;
  if (p->priv_wrap) body = bam_priv_body(nt, p->priv_owner, p->priv_cls, sym, p->poly_self, cargs);
  int kbody = bam_build_kfn_body(c, id, bsm, p, cargs, call, &kfn_else, &kfn_arm);
  if (kbody >= 0) body = kbody;
  if (body < 0 && p->poly_self && !bsm && is_instance_method_list(sym) && bam_blockless_capture(c, sym))
    body = bam_list_body(nt, sym, p->nfwd, p->sites_kw);
  if (p->unreached) { int nl = nt_new_node(nt, "NilNode"); body = ast_stmts(nt, &nl, 1); }
  int bcall = body < 0 && !reader_id && !bam_blockless_capture(c, sym) ? nt_clone_subtree(nt, call) : -1;
  if (bcall >= 0) {
    int lanes = bam_block_lanes(c, sym, bcall, call);
    body = ast_stmts(nt, &lanes, 1);
  }
  if (body < 0) body = ast_stmts(nt, &call, 1);
  int def = nt_new_node(nt, "DefNode");
  nt_node_set_str(nt, def, "name", wname);
  nt_node_set_ref(nt, def, "parameters", params);
  nt_node_set_ref(nt, def, "body", body);
  nt_node_set_int(nt, def, "bam_kind", p->poly_self ? BAM_KIND_POLY : BAM_KIND_RECV);
  if (p->main_sg) nt_node_set_int(nt, def, "bam_main_sg", 1);
  if (bsm) nt_node_set_int(nt, def, "bam_super", 1);
  if (p->poly_self && (p->rt == TY_POLY || p->rt == TY_EXCEPTION) && bam_poly_may_lack(c, sym, 0))
    nt_node_set_int(nt, def, "bam_may_lack", 1);
  else if (p->poly_self && (p->rt == TY_POLY || p->rt == TY_EXCEPTION) && bam_obj_may_lack(c, sym))
    nt_node_set_int(nt, def, "bam_obj_may_lack", 1);
  /* (a method every object has but those of a class that undefines it: the capture plan asks each class's undef) */
  else if (p->poly_self && p->rt == TY_POLY && elab_name_has_undef(c, sym) && bam_def_at_root(c, sym) &&
           an_name_binder_free(c, RESPOND_TO_MISSING_NAME))
    nt_node_set_int(nt, def, "bam_undef_lacks", 1);
  if (p->poly_self && p->rt == TY_POLY && an_name_never_made(c, sym)) nt_node_set_int(nt, def, "bam_never_made", 1);
  nt_node_set_str(nt, def, "bam_sym", sym);
  if (p->alias_nm) nt_node_set_str(nt, def, "bam_alias", p->alias_nm);
  if (p->accessor) nt_pass_flag_set(nt, def, NT_PF_BAM_ACCESSOR);
  if (p->attr_decl >= 0) nt_node_set_int(nt, def, "bam_src", p->attr_decl);
  if (hcall && hdef_src >= 0) nt_node_set_int(nt, def, "bam_src", hdef_src);
  if (hcall) nt_node_set_int(nt, def, "bam_reopen_poly", 1);
  if (p->owner_ci >= 0) nt_node_set_int(nt, def, "bam_owner_ci", p->owner_ci + 1);
  else if (p->owner_name) nt_node_set_str(nt, def, "bam_owner", p->owner_name);
  if (reader_id) nt_node_set_int(nt, def, "bam_reader", 1);
  else if (p->have_arity) nt_node_set_int(nt, def, "bam_arity", p->sym_arity);
  if (p->bclasses) nt_node_set_str(nt, def, "bam_classes", p->bclasses);
  nt_node_set_int(nt, def, "bam_site", id + 1);
  /* (a respond_to? answers for the methods defined by the time it is called, which is after its Method is made) */
  if (sp_streq(sym, "respond_to?")) nt_node_set_int(nt, def, "runs_from", id + 1);
  if (p->unb_cand && !p->unreached) nt_node_set_int(nt, def, "bam_unb_late", 1);
  if (p->cmp_only) nt_node_set_int(nt, def, "bam_cmp", 1);
  if (p->int_nil && p->rt == TY_INT) nt_node_set_int(nt, def, "bam_int_nil", 1);
  if (p->num_only) nt_node_set_int(nt, def, "bam_num", 1);
  if ((p->passed || reader_id) && p->nfwd != BAM_VARIADIC) nt_node_set_int(nt, def, "bam_lambda", 1);
  Scope *ws = comp_scope_new(c, wname, def);
  elab_names_add(c, wname);
  { ws->class_id = -1; comp_touch_scope_shape(c, ws->idx); }
  { ws->body = body; comp_touch_scope(ws->idx); }
  int ws_idx = c->nscopes - 1;
  collect_def_params(c, def, ws);
  LocalVar *plv = scope_local(ws, "__bam_r");
  if (plv) { lv_set_type(plv, p->poly_self ? TY_POLY_ARRAY : p->rt); plv->rbs_seeded = 1; }
  if (plv && p->rt == TY_STRING) plv->rbs_type = TY_STRING;
  /* (what an object's Enumerable or Comparable method is given is any value, whether or not a call in sight tells) */
  if (ty_is_object(p->rt) && p->sub_bcls && (sp_streq(p->sub_bcls, "Enumerable") || sp_streq(p->sub_bcls, "Comparable")))
    for (int i = 0; i < ws->nparams; i++) {
      LocalVar *av = i != ws->rest_idx && i != ws->kwrest_idx && !sp_streq(ws->pnames[i], "__bam_r") &&
                     !sp_streq(ws->pnames[i], "__bam_b") ? scope_local(ws, ws->pnames[i]) : NULL;
      if (av) { lv_set_type(av, TY_POLY); av->rbs_seeded = 1; }
    }
  int brt = cplan_bam_reopen_target(c, ws_idx);
  if (brt >= 0) {
    int bci = c->scopes[brt].class_id;
    if (!hcall && bci >= 0 && !comp_class_is_module(c, &c->classes[bci])) {
      cplan_ver_pin(c, call, brt);
      if (bcall >= 0) cplan_ver_pin(c, bcall, brt);
    }
  } else if (brt == -1 && !hcall && !p->accessor && nt_str(nt, def, "bam_classes")) {
    nt_mark_builtin_call(nt, call);
    if (bcall >= 0) nt_mark_builtin_call(nt, bcall);
  }
  if (p->poly_self && brt == -1 && !hcall && !p->accessor) bam_pin_class_arms(c, id, sym, call, bcall);
  comp_grow_node_arrays(c);
  walk_scope(c, body, ws_idx, -1);
  if (bcall >= 0 && is_minmax_query(sym) && nt_ref(nt, bcall, "arguments") >= 0) {
    int lbase = nt->count;
    lower_row_visit_at(c, LW_ENUM_CHAIN_SHAPES, bcall);
    expand_static_splat_args(c, lbase, nt->count);
  }
  if (p->nfwd == BAM_VARIADIC && p->sites_kw) {
    int sbase = nt->count;
    split_kwsplat_calls(c, wbase);
    comp_stamp_new_scope(c, sbase, ws_idx);
    expand_static_splat_args(c, wbase, nt->count);
  } else if (p->nfwd == BAM_VARIADIC && kfn_arm) {
    bam_dispatch_rest_splat(c, call, cargs);
    if (bcall >= 0) bam_dispatch_rest_splat(c, bcall, -1);
  }
  if (p->nfwd == BAM_VARIADIC && !p->sites_kw && kfn_else >= 0) expand_static_splat_args(c, kfn_else, kfn_else + 1);
  return def;
}

/* A Method that may store an element of another kind (`a.method(:map!)`,
   `a.method(:fill)`), taken on receiver `r`, a typed Array of kind `rt` or a
   box that may hold one (a row of a nested Array). A call in sight widens the
   receiver by what it stores (iwcu_method_sites);
   one that is not, a held or passed Method's, stored into a converted copy
   or raised. The arrays `r` can be are built as the general Array, as for a
   parameter such a store is made through (widen_arg_array). push, << and
   []= of an Integer or String Array keep their typed adapters. Returns 1 on a
   change: the wrapper waits for the receiver's new type. */
static int bam_widen_stored_array(Compiler *c, const char *sym, int r, TyKind rt) {
  static const char *const stores[] = { "map!", "collect!", "fill", "replace", "concat", "unshift", "prepend",
                                        "insert", "append", "<<", "push", "[]=", NULL };
  if (rt != TY_INT_ARRAY && rt != TY_FLOAT_ARRAY && rt != TY_STR_ARRAY && rt != TY_POLY) return 0;
  if (!sym || (rt != TY_FLOAT_ARRAY && (sp_streq(sym, "push") || sp_streq(sym, "<<") || sp_streq(sym, "[]=")))) return 0;
  for (int k = 0; stores[k]; k++)
    if (sp_streq(sym, stores[k])) return rt == TY_POLY ? widen_boxed_arrays_of(c, r) : widen_arg_array(c, r);
  return 0;
}
/* Is push Method capture id, of an Integer or String Array of type rt, the block of a call that may hand it something
   else (`["x", nil].each(&strs.method(:push))`)? The typed adapter raised for that, where a call of the Method in
   sight widens the Array (iwcu_method_sites). A call that yields the elements of an Array of the same type one by
   one hands it what it holds. */
static int bam_push_given_other(Compiler *c, int id, TyKind rt) {
  static const char *const each[] = { "each", "reverse_each", "each_entry", "map", "collect", "select", "filter", "reject", NULL };
  const NodeTable *nt = c->nt;
  if (g_infer_optimistic || (rt != TY_INT_ARRAY && rt != TY_STR_ARRAY)) return 0;
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, b) {
    int ex = nt_ref(nt, b, "expression"), *ms, hit = 0;
    int n = ex >= 0 ? method_recv_nodes(c, ex, &ms) : 0;
    for (int k = 0; k < n && !hit; k++) hit = ms[k] == id;
    if (ex >= 0) free(ms);
    int u = hit ? nt_parents((NodeTable *)nt)[b] : -1;
    if (u < 0 || nt_kind(nt, u) != NK_CallNode) continue;
    int r = nt_ref(nt, u, "receiver"), an = 0;
    TyKind t = r >= 0 ? infer_type(c, r) : TY_POLY;
    nt_call_args(nt, u, &an);
    if (t != TY_UNKNOWN && !(an == 0 && str_in(nt_str(nt, u, "name"), each) && (t == rt || (rt == TY_INT_ARRAY && t == TY_RANGE))))
      return 1;
  }
  return 0;
}
/* Is the Method of capture id, on a container of type rt, unbound and bound again to a value of another type
   (`[1].method(:first).unbind.bind(["a"])`)? A wrapper that takes its receiver as rt read such a value's storage as
   its own; it takes the receiver boxed instead. With `any`, bound again to a value of any type. */
static int bam_bound_to_other(Compiler *c, int id, TyKind rt, int any) {
  const NodeTable *nt = c->nt;
  static const char *const users[] = { "bind", "bind_call" };
  if (!ty_is_array(rt) && !ty_is_hash(rt) && rt != TY_ENUMERATOR) return 0;
  for (int u = 0; u < 2; u++)
    for (int bc = an_calls_named_first(c, users[u]); bc >= 0; bc = an_calls_named_next(bc)) {
      if (nt_kind(nt, bc) != NK_CallNode) continue;
      int an = 0; const int *av = nt_call_args(nt, bc, &an);
      if (an >= 1 && (any || infer_type(c, av[0]) != rt) && bam_unbound_held(c, nt_ref(nt, bc, "receiver"), id, 1)) return 1;
    }
  return 0;
}

/* A string the wrapper keys below are put together in */
typedef struct { char *p; size_t n, cap; } BamKey;
/* What the pass asked of a capture before its first wrapper (bam_found_ahead): what a capture of sym finds, and, for
   one that shares a wrapper already, whether a call may run ahead of a version of the name (elab_method_late) */
typedef struct { char *sym; BamKey key; int late; } BamFound;
static void bam_key_add(BamKey *k, const char *s) {
  size_t l = strlen(s);
  if (k->n + l + 2 > k->cap) {
    k->cap = (k->n + l + 2) * 2;
    k->p = sp_xrealloc(k->p, k->cap);
  }
  memcpy(k->p + k->n, s, l);
  k->n += l;
  k->p[k->n++] = '|';
  k->p[k->n] = 0;
}
static void bam_key_num(BamKey *k, int v) {
  char t[16];
  snprintf(t, sizeof t, "%d", v);
  bam_key_add(k, t);
}
/* What a capture of sym at site finds, on each class's instance side and class side: the body the class has there
   (an entry, where only the run tells) */
static void bam_key_targets(Compiler *c, BamKey *key, int site, const char *sym) {
  int na = 0, cm = 0;
  CplanClassArm *arms = cplan_capture_class_arms(c, site, sym, &na);
  for (int i = 0; i < na; i++) {
    bam_key_num(key, arms[i].cls);
    bam_key_num(key, (int)arms[i].kind);
    bam_key_num(key, arms[i].mi);
  }
  free(arms);
  bam_key_add(key, ";");
  for (int s = an_scopes_named_first(c, sym); s >= 0 && !cm; s = an_scopes_named_next(c, sym, s)) cm = c->scopes[s].is_cmethod;
  for (int k = 0; cm && k < c->nclasses; k++) {
    int t = cplan_cmethod_target(c, site, k, sym, CT_CAPTURE);
    if (t < 0) continue;
    bam_key_num(key, k);
    bam_key_num(key, t);
  }
}
/* The key of the wrapper plan p gives capture id: two captures of one key take one wrapper. The arms of a call whose
   method is the run's name are captures of each name the program has, and each such call made a wrapper of each.
   NULL where a wrapper is its capture's own: one the program wrote, one of a receiver of a known type, or whose reader
   asks what is around the capture (an unbound one, main's, a super_method's), and one of a name whose visibility the
   run tells, or whose answer is asked at the capture (respond_to?). found: what the capture finds, where it was asked
   ahead (bam_found_ahead). The caller frees it. */
static char *bam_share_key(Compiler *c, int id, const char *bsm, int reader_id, const BamPlan *p, const BamFound *found) {
  int dyn = nt_int(c->nt, id, "dyn_of", -1) >= 0;
  if (p->rt != TY_POLY || !p->poly_self || p->imcap || p->main_sg || p->int_nil || bsm || reader_id ||
      (!dyn && nt_int(c->nt, id, "node_line", 0) > 0) || nt_int(c->nt, id, "bam_own_wrapper", 0) ||
      nt_pass_flag(c->nt, id, NT_PF_PUBLIC_CAPTURE) || sp_streq(p->sym, "respond_to?") || elab_method_vis_gated(c, p->sym))
    return NULL;
  BamKey key = {0};
  const char *const names[] = { p->sym, p->alias_nm, p->sub_bcls, p->owner_name, p->root_owner, p->bclasses, p->priv_owner, p->priv_cls };
  const int nums[] = { p->nfwd, p->passed, p->sites_kw, p->have_arity, p->sym_arity, p->binop, p->unop, p->own_def, p->aset,
                       p->accessor, p->attr_decl, p->owner_ci, p->native_ci, p->bown, p->cmp_only, p->num_only,
                       p->reopen_def, p->reopen_scope, p->priv_wrap, p->slice_recv, dyn };
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) bam_key_add(&key, names[i] ? names[i] : "-");
  for (size_t i = 0; i < sizeof nums / sizeof *nums; i++) bam_key_num(&key, nums[i]);
  if (found->sym && sp_streq(found->sym, p->sym)) bam_key_add(&key, found->key.p);
  else {
    BamKey t = {0};
    bam_key_targets(c, &t, id, p->sym);
    bam_key_add(&key, t.p);
    free(t.p);
  }
  return key.p;
}
/* What each of the n captures whose wrapper may be shared finds (bam_key_targets), asked before the pass makes its
   first wrapper. A wrapper is a def, so each one made ages the load record, and a capture that asked after it made the
   record's run points and late versions again from the whole program. No wrapper is a method a capture can find: its
   name is the compiler's own. */
static BamFound *bam_found_ahead(Compiler *c, const int *calls, const TyKind *rt, int n) {
  BamFound *found = sp_xcalloc((size_t)(n ? n : 1), sizeof *found);
  for (int q = 0; q < n; q++) {
    int id = calls[q];
    if (id >= 0 && nt_int(c->nt, id, "bam_shares", 0)) {
      int an = 0; const int *av = nt_call_args(c->nt, id, &an);
      const char *was = an == 1 ? nt_str(c->nt, av[0], "bam_sym") : NULL;
      found[q].late = was && elab_method_late(c, was);
      continue;
    }
    if (id < 0 || rt[q] != TY_POLY || nt_kind(c->nt, id) != NK_CallNode || !sp_streq(nt_str(c->nt, id, "name"), "method") ||
        nt_int(c->nt, id, "bam_own_wrapper", 0) || nt_int(c->nt, id, "bam_typed_arm", 0) ||
        nt_int(c->nt, id, "mm_target", 0) ||
        (nt_int(c->nt, id, "dyn_of", -1) < 0 && nt_int(c->nt, id, "node_line", 0) > 0)) continue;
    const char *sym = method_sym_arg(c, id);
    if (!sym || !sym[0] || sym[0] == '_') continue;
    bam_key_targets(c, &found[q].key, id, sym);
    found[q].sym = sp_xstrdup(sym);
  }
  return found;
}
/* What the capture each shared wrapper was made for finds, by the wrapper's scope: many captures share one, and each
   compares its own answer with that one's. site, sym: the capture the answer is of */
typedef struct { int site; char *sym; BamKey key; } BamSiteKey;
typedef struct { BamSiteKey *v; int n; } BamSiteKeys;
static const char *bam_site_targets(Compiler *c, BamSiteKeys *s, int ws, int site, const char *sym) {
  if (ws >= s->n) {
    s->v = sp_xrealloc(s->v, sizeof *s->v * (size_t)c->nscopes);
    memset(s->v + s->n, 0, sizeof *s->v * (size_t)(c->nscopes - s->n));
    s->n = c->nscopes;
  }
  BamSiteKey *k = &s->v[ws];
  if (!k->sym || k->site != site || !sp_streq(k->sym, sym)) {
    free(k->sym); free(k->key.p);
    *k = (BamSiteKey){ .site = site, .sym = sp_xstrdup(sym) };
    bam_key_targets(c, &k->key, site, sym);
  }
  return k->key.p;
}
static void bam_site_keys_free(BamSiteKeys *s) {
  for (int i = 0; i < s->n; i++) { free(s->v[i].sym); free(s->v[i].key.p); }
  free(s->v);
}
/* Has capture id, which shares the wrapper another capture made (bam_shares), come to find another body than that one
   does? The load record can place a call anew as the rounds find what runs it. */
static int bam_share_parted(Compiler *c, int id, const char *sym, int late, BamSiteKeys *sites) {
  int ws = (int)nt_int(c->nt, id, "bam_shares", 0) - 1;
  if (ws < 0 || ws >= c->nscopes || c->scopes[ws].def_node < 0) return 0;
  if (!elab_name_has_multi(c, sym) && !elab_name_has_undef(c, sym) && !elab_name_may_be_gone(c, sym) &&
      !late) return 0;
  int site = (int)nt_int(c->nt, c->scopes[ws].def_node, "bam_site", 0) - 1;
  if (site < 0 || site == id) return 0;
  BamKey a = {0};
  bam_key_targets(c, &a, id, sym);
  int parted = strcmp(a.p, bam_site_targets(c, sites, ws, site, sym)) != 0;
  free(a.p);
  return parted;
}

/* Does capture cap, `instance_method(sym)` in the body of a class or on a constant naming one, find Object's own
   method: no method, accessor or module of the program's gives the class one there? ci is the class of the instance it
   is bound to, that class or one below it. */
static int bam_captures_root(Compiler *c, int cap, const char *sym, int ci) {
  int r = nt_ref(c->nt, cap, "receiver");
  int k = r < 0 || nt_kind(c->nt, r) == NK_SelfNode ? cplan_self_class(c, cap)
        : nt_is_const_ref_kind(nt_kind(c->nt, r)) ? const_node_class_index(c, r) : -1;
  if (k < 0 || k >= c->nclasses || is_builtin_reopen(c->classes[k].name) || class_builtin_parent(c, k) != -116 ||
      cplan_self_user(c, cap, r) >= 0 || (ci != k && !is_descendant(c, ci, k))) return 0;
  /* (as the load record has it where the capture stands: a def the class makes after it is not the one it finds) */
  LoadPoint p = elab_point_of(c, cap);
  const LrDef *d = NULL;
  return p.region >= 0 && !elab_in_kept_block(c, cap) && elab_method_at(c, k, sym, 0, p, &d) == ELAB_NO &&
         !(d && d->kind == LR_UNDEF) && !bam_object_mixin(c, cap, k, sym);
}
/* Is node a the keyword operand `**kw` of a call in id's method, kw the method's own keyword rest, which nothing there writes, and all of it? */
static int bam_own_kwrest(Compiler *c, int id, int a) {
  const NodeTable *nt = c->nt;
  const Scope *s = comp_scope_of(c, id);
  int en = 0;
  const int *el = nt_kind(nt, a) == NK_KeywordHashNode ? nt_arr(nt, a, "elements", &en) : NULL;
  int v = en == 1 && nt_kind(nt, el[0]) == NK_AssocSplatNode ? nt_ref(nt, el[0], "value") : -1;
  return v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && s && s->pnames && s->kwrest_idx >= 0 && s->kwrest_idx < s->nparams &&
         s->pnames[s->kwrest_idx] && sp_streq(s->pnames[s->kwrest_idx], nt_str(nt, v, "name")) &&
         !an_block_param_written(c, s, nt_str(nt, v, "name"));
}
/* `um.bind_call(self, x)` or `um.bind(self).call(x)`, um a method of Kernel, Object or BasicObject that the program
   leaves as it is (`Kernel.instance_method(:inspect)`, or one a class of the program's still has), self
   an instance of a class of the program's: the builtin's own method of self, `self.inspect` marked so. The wrapper's receiver is boxed, and a boxed `inspect` or `==` runs
   the class's own def of the name, the one that made this call. */
static int bam_self_root_call(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int direct = sp_streq(nt_str(nt, id, "name"), "bind_call"), um = nt_ref(nt, id, "receiver"), an = 0, bn = 0;
  const int *av = nt_call_args(nt, id, &an);
  int self = direct && an > 0 ? av[0] : -1;
  if (um < 0 || nt_safe_nav(nt, id) || nt_ref(nt, id, "block") >= 0) return 0;
  if (!direct) {
    if (nt_kind(nt, um) != NK_CallNode || !nt_str(nt, um, "name") || !sp_streq(nt_str(nt, um, "name"), "bind") || nt_safe_nav(nt, um)) return 0;
    const int *bv = nt_call_args(nt, um, &bn);
    self = bn == 1 ? bv[0] : -1;
    um = nt_ref(nt, um, "receiver");
  }
  if (self < 0 || nt_kind(nt, self) != NK_SelfNode) return 0;
  /* (the method's own rest parameter alone, `um.bind_call(self, *args)`: laid out by Object's counts,
     desugar_builtin_splat_forward) */
  int kw = an > direct && bam_own_kwrest(c, id, av[an - 1]);   /* (and its own `**kw`, after that or alone) */
  int sx = an == direct + 1 + kw && nt_kind(nt, av[direct]) == NK_SplatNode ? nt_ref(nt, av[direct], "expression") : -1;
  int rest = sx >= 0 && nt_kind(nt, sx) == NK_LocalVariableReadNode && comp_scope_rest_param_is(comp_scope_of(c, id), nt_str(nt, sx, "name"));
  for (int i = direct; i < an - kw && !rest; i++)
    if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_KeywordHashNode) return 0;
  /* (whether kw is empty is asked ahead of the arguments: one that runs code may fill it) */
  for (int i = direct; i < an - 1 && kw && !rest; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k != NK_LocalVariableReadNode && k != NK_InstanceVariableReadNode && k != NK_SelfNode && k != NK_IntegerNode && k != NK_SymbolNode &&
        k != NK_StringNode && k != NK_NilNode && k != NK_TrueNode && k != NK_FalseNode) return 0;
  }
  /* (self takes the receiver's place: only one that is the capture, or reads a variable, runs nothing of its own) */
  um = nt_paren_single(nt, um);
  int cap = um >= 0 ? method_recv_node(c, um) : -1;
  NodeKind uk = um >= 0 ? nt_kind(nt, um) : NK_CallNode;
  if (cap != um && uk != NK_ConstantReadNode && uk != NK_LocalVariableReadNode && uk != NK_InstanceVariableReadNode &&
      uk != NK_ClassVariableReadNode && uk != NK_GlobalVariableReadNode) return 0;
  if (cap < 0 || !is_instance_method_name(nt_str(nt, cap, "name"))) return 0;
  int k = nt_ref(nt, cap, "receiver"), san = 0;
  const char *kn = k >= 0 && nt_kind(nt, k) == NK_ConstantReadNode ? nt_str(nt, k, "name") : NULL;
  const int *sv = nt_call_args(nt, cap, &san);
  const char *sym = san == 1 ? nt_str(nt, sv[0], "bam_sym") : NULL;
  if (!sym) sym = method_sym_arg(c, cap);
  TyKind st = infer_type(c, self);
  int ci = ty_is_object(st) ? ty_object_class(st) : -1;
  int named = kn && (is_object_base_name(kn) || sp_streq(kn, "Kernel"));
  if (!sym || ci < 0 || is_builtin_reopen(c->classes[ci].name) || (!named && !bam_captures_root(c, cap, sym, ci)) ||
      class_builtin_parent(c, ci) != -116 || !builtin_object_method_known(sym) || cplan_root_method(c, id, "Object", sym, NULL) >= 0 ||
      (kw && builtin_kw_positional("Object", sym, 0) != 1)) return 0;
  int args = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, args, "arguments", av + direct, an - direct);
  nt_node_set_str(nt, id, "name", sym);
  nt_node_set_ref(nt, id, "receiver", self);
  nt_node_set_ref(nt, id, "arguments", an - direct ? args : -1);
  nt_set_ignore_visibility(nt, id, 1);
  nt_mark_builtin_call(nt, id);
  if (rest) nt_node_set_int(nt, id, "root_rest", 1);
  comp_grow_node_arrays(c);
  if (kw && !rest) spl_part_root_keywords(c, id);
  return 1;
}
/* `pr.method(:call).call(x)`, pr a Proc, and `K.method(:at).call(x)`, K a constant naming a builtin class or module, or a
   class of the program's below one, whose class method the program leaves as it is: the call itself, `pr.call(x)` and
   `K.at(x)`. The Method is read by nothing else, and the call's arguments are then in sight of what it runs. */
static int bam_call_direct(Compiler *c, int id, int on_const) {
  NodeTable *nt = (NodeTable *)c->nt;
  int cap = nt_paren_single(nt, nt_ref(nt, id, "receiver")), an = 0;
  if (cap < 0 || nt_kind(nt, cap) != NK_CallNode || !nt_name_is(nt, cap, SYM_METHOD) || nt_safe_nav(nt, cap) ||
      nt_safe_nav(nt, id) || nt_ref(nt, cap, "block") >= 0 || cplan_self_user(c, cap, nt_ref(nt, cap, "receiver")) >= 0) return 0;
  int recv = nt_ref(nt, cap, "receiver");
  const int *av = nt_call_args(nt, cap, &an);
  const char *sym = an == 1 ? nt_str(nt, av[0], "bam_sym") : NULL;
  if (!sym && an == 1) sym = method_sym_arg(c, cap);
  if (!sym || recv < 0) return 0;
  if (nt_is_const_ref_kind(nt_kind(nt, recv)) != on_const) return 0;
  if (on_const) {
    int k = const_node_class_index(c, recv);
    const char *cn = nt_str(nt, recv, "name");
    MethodLookup ml = { .def_class = -1 };
    if (k >= 0) {
      if (call_target(c, cap, k, sym, CT_CMETHOD | CT_CAPTURE, &ml) >= 0 || ml.unsure) return 0;
      if (is_builtin_module_name(c->classes[k].name)) cn = c->classes[k].name;
      else if (!is_builtin_reopen(c->classes[k].name)) cn = builtin_class_name_of_id(class_builtin_parent(c, k));
    }
    else if (holder_const(c, -1, cn, NULL)) return 0;
    int exc = k >= 0 && sp_streq(sym, "exception") && class_inherits_builtin_exception(c, k);
    if (!exc && (!cn || (k >= 0 && sp_streq(cn, "Object")) || !(is_new_name(sym) ? is_builtin_class_name(cn) : builtin_cmethod_known(cn, sym) || (sp_streq(cn, "Math") && is_math_fn_name(sym))))) return 0;
    if (sp_streq(cn, "Struct") || sp_streq(cn, "Data")) return 0;   /* (what these make is read where the constant's own call is written) */
  }
  else if (!is_proc_invoke(sym) || infer_type(c, recv) != TY_PROC || cplan_root_method(c, id, "Proc", sym, NULL) >= 0) return 0;
  nt_node_set_ref(nt, id, "receiver", recv);
  nt_node_set_str(nt, id, "name", on_const ? sym : "call");   /* (`===` as an operator takes one operand) */
  /* (a new node: the indexes of what calls a Proc are kept for the table's count) */
  int base = nt->count;
  nt_node_set_ref(nt, cap, "receiver", nt_new_node(nt, "NilNode"));
  comp_stamp_scope_from(c, base, id);
  nt_subtree_blank(nt, cap);
  return 1;
}
static int bam_calls_direct(Compiler *c, int on_const) {
  static const char *const cnames[] = { "call", "()", "[]", "===", NULL };
  if (an_calls_named_first(c, "method") < 0) return 0;
  int *cc, ncc = an_calls_named_any(c, cnames, c->nt->count, &cc), changed = 0;
  for (int q = 0; q < ncc; q++)
    if (nt_kind(c->nt, cc[q]) == NK_CallNode && bam_call_direct(c, cc[q], on_const)) changed = 1;
  free(cc);
  return changed;
}
/* See analyze_method_obj.h. */
void desugar_const_method_calls(Compiler *c) { bam_calls_direct(c, 1); }
int desugar_builtin_method_obj(Compiler *c) {
  int rebound = bam_calls_direct(c, 0);
  /* (repin wrappers made in an earlier round whose receiver type settled since) */
  for (int s = 0; s < c->nscopes; s++) {
    int dn = c->scopes[s].def_node, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) : 0;
    if (site <= 0) continue;
    /* (a row a block takes, `rows.each { |r| m = r.method(:map!); m.call(&:to_s) }`, is followed to its Arrays only
       once the optimistic rounds settle, after its wrapper was made: asked again here, and the repin follows) */
    int an = 0, r = nt_ref(c->nt, site - 1, "receiver");
    const int *av = nt_call_args(c->nt, site - 1, &an);
    if (!g_infer_optimistic && r >= 0 && an == 1)
      rebound |= bam_widen_stored_array(c, nt_str(c->nt, av[0], "bam_sym"), r, infer_type(c, r));
    if (bam_recv_wrapper(c, s) || bam_poly_wrapper(c, s)) rebound |= an_bam_repin_capture(c, site - 1);
  }
  static const char *const bnames[] = { "bind", "bind_call" };
  for (int b = 0; b < 2; b++)
    for (int id = an_calls_named_first(c, bnames[b]); id >= 0; id = an_calls_named_next(id))
      if (nt_kind(c->nt, id) == NK_CallNode && bam_priv_rebind(c, id)) rebound = 1;
  static const char *const rnames[] = { "bind_call", "call", "()", "[]", NULL };
  if (an_calls_named_first(c, "instance_method") >= 0) {
    int *rc, nrc = an_calls_named_any(c, rnames, c->nt->count, &rc);
    for (int q = 0; q < nrc; q++)
      if (nt_kind(c->nt, rc[q]) == NK_CallNode && bam_self_root_call(c, rc[q])) rebound = 1;
    free(rc);
  }
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = rebound;
  int n0 = nt->count;
  static const char *const mnames[] = { "method", "instance_method", NULL };
  int *mcalls, nmcalls = an_calls_named_any(c, mnames, n0, &mcalls);
  if (nmcalls == 0) { free(mcalls); return rebound; }
  elab_hold(c, 1);
  /* Pre-scan main-chain facts and receiver types before rewrites add scopes/nodes. */
  int *kst_of = sp_xmalloc((size_t)nmcalls * sizeof *kst_of);
  for (int q = 0; q < nmcalls; q++) {
    int id = mcalls[q];
    kst_of[q] = -1;
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0) continue;
    const char *ks = is_bound_method_maker(nt_str(nt, id, "name")) ? method_sym_arg(c, id) : NULL;
    if (ks && ks[0] && ks[0] != '_') kst_of[q] = cplan_main_chain_step(c, id, ks);
  }
  TyKind *rt_of = sp_xmalloc((size_t)nmcalls * sizeof *rt_of);
  int *reader_of = sp_xcalloc((size_t)nmcalls, sizeof *reader_of);
  const char *reader_wrapper[BAM_NREADERS][2] = {0};
  SpStrIntMap share = {0};   /* the wrappers captures share, by bam_share_key */
  for (int s = 0; s < c->nscopes; s++) {
    const char *key = c->scopes[s].def_node >= 0 ? nt_str(nt, c->scopes[s].def_node, "bam_share_key") : NULL;
    if (key) sp_strint_put_copy(&share, key, s, 1024);
  }
  for (int q = 0; q < nmcalls; q++) {
    int id = mcalls[q], r = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
    if (r >= 0) changed |= an_bam_widen_literal(c, id);
    rt_of[q] = bam_prescan_recv_type(c, id, r, &reader_of[q]);
    const char *msym = r >= 0 && sp_streq(nt_str(nt, id, "name"), "method") ? method_sym_arg(c, id) : NULL;
    if (msym && (bam_widen_stored_array(c, msym, r, rt_of[q]) ||
                 (sp_streq(msym, "push") && bam_push_given_other(c, id, rt_of[q]) && widen_arg_array(c, r)))) {
      mcalls[q] = -1; changed = 1; }
  }
  an_name_makers_hold(c, 1);
  BamSiteKeys sites = {0};
  BamFound *found = bam_found_ahead(c, mcalls, rt_of, nmcalls);
  for (int q = 0; q < nmcalls; q++) {
    int id = mcalls[q];
    if (id < 0) continue;   /* (waits for its receiver's new type) */
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    int imcap = nm && sp_streq(nm, "instance_method");
    if (!nm || !(sp_streq(nm, "method") || imcap)) continue;
    if (nt_int(nt, id, "bam_typed_arm", 0) || nt_int(nt, id, "mm_target", 0)) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 && nm[0] == 'm' && bam_body_own_method(c, id)) { changed = 1; continue; }
    if (cplan_self_user(c, id, recv) >= 0 || (recv >= 0 && cplan_const_user(c, id, recv, 1).mi >= 0)) continue;   /* (the class's own method of the name) */
    if (recv < 0 && !imcap) {
      if (bam_desugar_receiverless(c, id, nm, kst_of[q])) changed = 1;
      continue;
    }
    const char *sym = method_sym_arg(c, id);
    if (nt_int(nt, id, "bam_shares", 0)) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      const char *was = an == 1 ? nt_str(nt, av[0], "bam_sym") : NULL;
      /* (what it stores into its own receiver, as the first pass above asks at the one site a wrapper records) */
      if (was && !imcap && !g_infer_optimistic && bam_widen_stored_array(c, was, recv, rt_of[q])) changed = 1;
      if (!was || !bam_share_parted(c, id, was, found[q].late, &sites)) continue;
      nt_node_set_int(nt, id, "bam_shares", 0);
      nt_node_set_int(nt, id, "bam_own_wrapper", 1);
      nt_node_set_str(nt, av[0], "value", was);
      sym = nt_str(nt, av[0], "value");
    }
    if (!sym || !sym[0] || sym[0] == '_') continue;
    if (!imcap && bam_class_new(c, id, recv, sym)) { changed = 1; continue; }
    if (!imcap && bam_public_auto_private(c, id, recv, sym)) { changed = 1; continue; }
    const char *bsm = nt_str(nt, id, "bsm_owner");
    if (!bsm && nt_int(nt, id, "user_method_call", 0)) continue;
    if (!bsm && !imcap && bam_split_class_method(c, id, recv, sym, rt_of[q])) { changed = 1; continue; }
    if (!bsm && !imcap && bam_split_user_method(c, id, recv, sym, rt_of[q])) { changed = 1; continue; }
    if (nt_int(nt, id, "bcm_kept", 0) && !cplan_builtin_call(c, id)) nt_mark_builtin_call(nt, id);
    int kfn = !bsm && !imcap ? bam_recv_kernel_fn(c, id, recv, sym) : 0;
    if (kfn) { changed |= kfn > 0; continue; }
    BamPlan p = { .imcap = imcap, .imcap_reopen_int = -1, .attr_decl = -1, .owner_ci = -1, .native_ci = -1, .reopen_scope = -1, .sym = sym };
    if (!bam_classify_sym(c, id, recv, rt_of[q], &p)) continue;
    if (imcap) { if (!bam_resolve_imcap(c, id, recv, &p)) continue; }
    else p.rt = rt_of[q];
    if (bsm && p.rt == TY_POLY && nt_int(nt, id, "bsm_cls", 0) > 0)
      p.rt = ty_object((int)nt_int(nt, id, "bsm_cls", 0) - 1);
    if (bam_reuse_enclosing_wrapper(c, id, &p)) { changed = 1; continue; }
    if (ty_is_object(p.rt)) {
      if (!bam_resolve_object_recv(c, id, bsm, &p)) continue;
    }
    /* (a class value's Method of a method the program gives every object, `class Object; def mark`, where no class
       of the program has a class method of the name: the boxed receiver's wrapper, whose call on the class value
       reaches the object's method) */
    else if (p.rt == TY_CLASS && !imcap && !bam_cmethod_named(c, p.sym) && (p.root_owner = bam_root_owner(c, id, "Class", p.sym)))
      p.rt = TY_POLY;
    else if ((ty_is_nil_void_or_unknown(p.rt) && p.rt != TY_NIL) ||
               p.rt == TY_CLASS || (p.rt == TY_PROC && !is_proc_invoke(p.sym)) || p.rt == TY_ENV ||
               (p.rt == TY_METHOD && !(p.sub_bcls = bam_method_value_class(c, recv, p.sym)))) {
      continue;
    }
    p.int_nil = p.rt == TY_INT && !imcap && nt_kind(nt, recv) != NK_SelfNode && ts_arg_may_nil(c, recv);
    if (p.int_nil && !builtin_method_known("Integer", p.sym) && builtin_instance_method_known("NilClass", p.sym) &&
        !builtin_object_method_known(p.sym))
      p.rt = TY_POLY;
    p.poly_self = p.rt == TY_POLY || p.int_nil || p.rt == TY_FLOAT || p.rt == TY_RANGE || p.rt == TY_STR_RANGE ||
                  p.rt == TY_FLOAT_RANGE || p.rt == TY_COMPLEX || p.rt == TY_RATIONAL || p.rt == TY_NIL ||
                  (g_promote_mode && (p.rt == TY_INT || p.rt == TY_BIGINT)) ||
                  (p.rt == TY_EXCEPTION && is_gated_exception_accessor(p.sym)) ||
                  /* (an exception typed by now, a block's `e`: a name nothing answers is boxed all the same, so the
                     capture raises its NameError as it does where `e` was not typed yet) */
                  (p.rt == TY_EXCEPTION && !builtin_method_known_any(p.sym) && !an_user_defines_method(c, p.sym) &&
                   bam_poly_may_lack(c, p.sym, 0)) ||
                  (!imcap && !bsm && bam_bound_to_other(c, id, p.rt, 0));
    int split = bam_split_poly_versions(c, id, recv, p.sym, p.rt);
    if (split < 0) continue;
    if (split > 0) { changed = 1; continue; }
    /* (a typed Array's push is the emitter's adapter, which binds one receiver) */
    if ((p.rt == TY_INT_ARRAY || p.rt == TY_STR_ARRAY) && sp_streq(p.sym, "push") && !bam_bound_to_other(c, id, p.rt, 1)) continue;
    int meta = bam_resolve_builtin_meta(c, id, recv, bsm, &p);
    if (meta <= 0) { if (meta < 0) changed = 1; continue; }
    char wname[48];
    snprintf(wname, sizeof wname, "__bam_%s%s", comp_node_tag(c, id), nt_int(nt, id, "bam_remade", 0) ? "_k" : "");
    if (call_target(c, -1, -1, wname, CT_TOP | CT_SHARED, NULL) >= 0) continue;
    if (!bam_compute_arity(c, id, reader_of[q], &p)) continue;
    const char **shared = reader_of[q] ? &reader_wrapper[reader_of[q] - 1][p.passed != 0] : NULL;
    if (shared && *shared) { bam_retarget(c, id, p.sym, *shared); changed = 1; continue; }
    char *key = bam_share_key(c, id, bsm, reader_of[q], &p, &found[q]);
    int had = key ? sp_strint_get(&share, key, -1) : -1;
    if (had >= 0) {
      int hdef = c->scopes[had].def_node, by = (int)nt_int(nt, hdef, "bam_site", 0) - 1;
      /* (what the wrapper runs is asked at a capture that may run) */
      if (by >= 0 && !comp_scope_may_run(c, c->nscope[by]) && comp_scope_may_run(c, c->nscope[id])) {
        nt_node_set_int(nt, hdef, "bam_site", id + 1);
        nt_node_set_int(nt, by, "bam_shares", had + 1);
      }
      bam_retarget(c, id, p.sym, c->scopes[had].name);
      nt_node_set_int(nt, id, "bam_shares", had + 1);
      free(key);
      changed = 1;
      continue;
    }
    int def = bam_synth_wrapper(c, id, bsm, wname, reader_of[q], &p);
    nt_node_set_int(nt, def, "bam_recv_ty", (long long)rt_of[q]);   /* (an_bam_repin_capture asks whether it grew) */
    if (key) {
      nt_node_set_str(nt, def, "bam_share_key", key);
      sp_strint_put_copy(&share, key, comp_scope_of(c, nt_ref(nt, def, "body"))->idx, 1024);
      free(key);
    }
    bam_retarget(c, id, p.sym, wname);
    if (shared) *shared = nt_str(nt, def, "name");
    changed = 1;
  }
  an_name_makers_hold(c, 0);
  elab_hold(c, 0);
  for (int q = 0; q < nmcalls; q++) { free(found[q].key.p); free(found[q].sym); }
  free(found);
  bam_site_keys_free(&sites);
  free(kst_of);
  free(rt_of);
  free(reader_of);
  free(mcalls);
  sp_strint_free_owned(&share);
  bam_tab_free();
  bsu_tab_free();
  return changed;
}

/* scope s reached (the helpers below, once made) */
static void mm_helper_reach(Compiler *c, int s) {
  if (s >= 0) { c->scopes[s].reachable = 1; comp_touch_scope(c->scopes[s].idx); }
}
/* See analyze_internal.h. */
int synth_def_scope(Compiler *c, int k, const char *name, int def, int run) {
  Scope *ws = comp_scope_new(c, name, def);
  int ws_idx = c->nscopes - 1;
  { ws->class_id = k; comp_touch_scope_shape(c, ws->idx); }
  { ws->body = nt_ref(c->nt, def, "body"); comp_touch_scope(ws->idx); }
  collect_def_params(c, def, ws);
  comp_grow_node_arrays(c);
  walk_scope(c, nt_ref(c->nt, def, "body"), ws_idx, k);
  if (run) mm_helper_reach(c, ws_idx);
  return ws_idx;
}

/* `recv.method(:a)` (or public_method, or a bare method(:a) in an instance
   method) on an object of a program class k whose method_missing and
   respond_to_missing? are live where the capture runs, and that has no
   method `a` there, nor a builtin one, nor a class under k one
   (cplan_capture_misses): CRuby asks respond_to_missing?(:a,
   include_private) at the capture and, when it is truthy, makes a Method
   whose call runs method_missing(:a, *args, **kw, &blk), looked up at each
   call, its owner k. Two methods of k stand for that method entry:
     def `__mm a`(*__condr, **__condk, &__condb) = method_missing(:a, *__condr, **__condk, &__condb)
     def `__rtm a`(__rtm_p) = respond_to_missing?(:a, __rtm_p) ? true : false
   the Method's target, its scope on the capture (mm_target), and the
   capture's test, its scope on the target (mm_test), not put in its
   Symbol's place: the call plan binds the capture to the first only where
   it finds no method of the name (cplan_capture_missing). */
/* `K.method(:a)` on a class K of the program, written as a constant, whose class side has a method_missing and a
   respond_to_missing? of its own and no class method `a`, nor one Class or Module answers: CRuby asks
   K.respond_to_missing?(:a, true) and, when it is truthy, makes a Method whose call runs K.method_missing(:a, ...).
   A class method of K stands for that method entry,
     def self.`__mm a`(*__condr, **__condk, &__condb) = method_missing(:a, *__condr, **__condk, &__condb)
   the capture's target (mm_target, as desugar_missing_method_obj's on the instance side), and the capture becomes
     (K.respond_to_missing?(:a, true) ? K.method(:"__mm a") : raise(NameError, "undefined method 'a' for class '#<Class:K>'"))
   1 where id was rewritten. */
static int missing_cmethod_obj(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver");
  const char *sym = method_sym_arg(c, id);
  if (recv < 0 || !sym || !sym[0] || sym[0] == '_' || strlen(sym) > 200 || !nt_is_const_ref_kind(nt_kind(nt, recv)) ||
      nt_pass_flag(nt, id, NT_PF_PUBLIC_CAPTURE) || nt_ref(nt, id, "block") >= 0) return 0;
  int an = 0; call_args(nt, id, &an);
  if (an != 1 || builtin_module_method_known(sym) || builtin_object_method_known(sym)) return 0;
  int k = const_node_class_index(c, recv);
  if (k < 0 || k >= c->nclasses || c->classes[k].is_native_class || c->classes[k].core_slot >= 0 ||
      !c->classes[k].name || comp_class_is_module(c, &c->classes[k])) return 0;
  MethodLookup ml = { .def_class = -1 };
  if (call_target(c, id, k, sym, CT_CMETHOD, &ml) >= 0 || ml.unsure) return 0;
  int rq = call_target(c, id, k, RESPOND_TO_MISSING_NAME, CT_CMETHOD, NULL);
  /* (a respond_to_missing? under a run-time condition is left to the method table) */
  if (call_target(c, id, k, METHOD_MISSING_NAME, CT_CMETHOD, NULL) < 0 || rq < 0 || c->scopes[rq].def_node < 0 ||
      nt_pass_flag(nt, c->scopes[rq].def_node, NT_PF_COND_DISPATCH) || nt_pass_flag(nt, c->scopes[rq].def_node, NT_PF_COND_LONE)) return 0;
  /* (a receiver read again: the test and the capture each read it) */
  if (subtree_has_side_effect(c, recv)) return 0;
  char wname[256];
  snprintf(wname, sizeof wname, "__mm %s", sym);
  int sc = c->nscope[id], run = sc >= 0 && comp_scope_may_run(c, sc);
  mtab_enter(c);   /* (construction: the wrapper this pass made for the name in an earlier round) */
  int had = call_target(c, -1, k, wname, CT_CMETHOD | CT_OWN, NULL);
  mtab_leave(c);
  int ws_idx = had;
  if (had < 0) {
    int wdef = disp_def_build(nt, -1, wname, 1, -1, 1, NULL, 0, disp_method_missing_call(nt, sym, -1, 1, MM_WHY_NONE));
    nt_node_set_str(nt, wdef, "bam_sym", sym);   /* its #name and #original_name */
    Scope *ws = comp_scope_new(c, wname, wdef);
    ws_idx = c->nscopes - 1;
    { ws->class_id = k; comp_touch_scope_shape(c, ws->idx); }
    { ws->is_cmethod = 1; comp_touch_scope_shape(c, ws->idx); }
    { ws->body = nt_ref(nt, wdef, "body"); comp_touch_scope(ws->idx); }
    collect_def_params(c, wdef, ws);
    comp_grow_node_arrays(c);
    walk_scope(c, nt_ref(nt, wdef, "body"), ws_idx, k);
    if (run) mm_helper_reach(c, ws_idx);
  }
  int base = nt->count;
  /* the capture of the wrapper */
  int cap = nt_clone_subtree(nt, id);
  nt_node_set_int(nt, cap, "mm_target", ws_idx + 1);
  /* K.respond_to_missing?(:a, true) */
  int qs = nt_new_node(nt, "SymbolNode");
  nt_node_set_str(nt, qs, "value", sym);
  comp_sym_intern(c, sym);
  int qa = nt_new_node(nt, "ArgumentsNode");
  int qv[2] = { qs, nt_new_node(nt, "TrueNode") };
  nt_node_set_arr(nt, qa, "arguments", qv, 2);
  int ask = te_call(nt, nt_clone_subtree(nt, recv), RESPOND_TO_MISSING_NAME, qa, -1);
  nt_set_ignore_visibility(nt, ask, 1);
  char msg[512];
  snprintf(msg, sizeof msg, "undefined method '%s' for class '#<Class:%s>'", sym, c->classes[k].name);
  int ra = nt_new_node(nt, "ArgumentsNode");
  int rav[2] = { te_const(nt, "NameError"), nt_new_frozen_str_like(nt, id, msg) };
  nt_node_set_arr(nt, ra, "arguments", rav, 2);
  int rz = te_call(nt, -1, "raise", ra, -1);
  int el = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, el, "statements", te_stmts1(nt, rz));
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", ask);
  nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, cap));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
  nt_node_set_ref(nt, id, "body", te_stmts1(nt, ifn));
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
  return 1;
}
/* The wrapper a capture of sym on an instance of class k takes where method_missing answers it (`__mm sym`, with its
   respond_to_missing? test `__rtm sym`): the one an earlier round made, or a new one. Its scope. */
static int mm_capture_wrapper(Compiler *c, int id, int k, const char *sym, int sc) {
  NodeTable *nt = (NodeTable *)c->nt;
  char wname[256], qname[256];
  snprintf(wname, sizeof wname, "__mm %s", sym);
  snprintf(qname, sizeof qname, "__rtm %s", sym);
  /* (they may run where the capture may: as the reach of the capture
     marks them, cr_add_missing, for the passes before it runs again) */
  int run = sc >= 0 && comp_scope_may_run(c, sc);
  mtab_enter(c);   /* (construction: the wrapper this pass made for the name in an earlier round) */
  int had = comp_method_in_class(c, k, wname);
  mtab_leave(c);
  if (had >= 0) {
    if (run) mm_helper_reach(c, had), mm_helper_reach(c, cplan_missing_guard(c, had));
    return had;
  }
  int wbody;
  if (cplan_capture_uses_default_missing(c, k)) {
    char head[300];
    snprintf(head, sizeof head, "undefined method '%s' for an instance of ", sym);
    wbody = disp_raise_no_method_self(c, sym, head, 1, -1, 0);
  } else {
    wbody = disp_method_missing_call(nt, sym, -1, 1, MM_WHY_NONE);
  }
  /* the capture's test, include_private passed in */
  int ask = nt_new_node(nt, "CallNode"), qargs = nt_new_node(nt, "ArgumentsNode");
  int qav[2] = { nt_new_node(nt, "SymbolNode"), nt_new_node(nt, "LocalVariableReadNode") };
  nt_node_set_str(nt, qav[0], "value", sym);
  nt_node_set_str(nt, qav[1], "name", "__rtm_p");
  nt_node_set_arr(nt, qargs, "arguments", qav, 2);
  nt_node_set_str(nt, ask, "name", RESPOND_TO_MISSING_NAME);
  nt_node_set_ref(nt, ask, "arguments", qargs);
  int iff = nt_new_node(nt, "IfNode"), el = nt_new_node(nt, "ElseNode");
  int yes = nt_new_node(nt, "StatementsNode"), no = nt_new_node(nt, "StatementsNode");
  int tv = nt_new_node(nt, "TrueNode"), fv = nt_new_node(nt, "FalseNode");
  nt_node_set_arr(nt, yes, "body", &tv, 1);
  nt_node_set_arr(nt, no, "body", &fv, 1);
  nt_node_set_ref(nt, iff, "predicate", ask);
  nt_node_set_ref(nt, iff, "statements", yes);
  nt_node_set_ref(nt, el, "statements", no);
  nt_node_set_ref(nt, iff, "subsequent", el);
  int qdef = disp_def_build(nt, -1, qname, 0, 0, 0, NULL, 0, iff), qp = nt_new_node(nt, "ParametersNode");
  int preq = nt_new_node(nt, "RequiredParameterNode");
  nt_node_set_str(nt, preq, "name", "__rtm_p");
  nt_node_set_arr(nt, qp, "requireds", &preq, 1);
  nt_node_set_ref(nt, qdef, "parameters", qp);
  nt_node_set_int(nt, qdef, "runs_from", id + 1);   /* (its body runs at the capture) */
  int qs = synth_def_scope(c, k, qname, qdef, run);
  LocalVar *plv = scope_local(&c->scopes[qs], "__rtm_p");
  if (plv) { lv_set_type(plv, TY_BOOL); plv->rbs_seeded = 1; }   /* (no call of the program passes it) */
  /* the Method's target */
  int wdef = disp_def_build(nt, -1, wname, 0, -1, 1, NULL, 0, wbody);
  nt_node_set_int(nt, wdef, "runs_from", id + 1);   /* (its body runs where the Method is called: past the capture) */
  nt_node_set_str(nt, wdef, "bam_sym", sym);   /* its #name and #original_name */
  nt_node_set_int(nt, wdef, "mm_test", qs + 1);
  nt_node_set_int(nt, wdef, "bam_owner_ci", k + 1);   /* its #owner */
  int ws = synth_def_scope(c, k, wname, wdef, run), mmi = call_target(c, id, k, METHOD_MISSING_NAME, CT_METHODS, NULL);
  /* (a forwarder of its block, inlined where what it hands the block to
     is, as the yield marking before this pass decided for the others) */
  { c->scopes[ws].yields = mmi >= 0 && c->scopes[mmi].yields; comp_touch_scope(c->scopes[ws].idx); }
  return ws;
}

/* A capture on a value known only at run time of a name a class of the program answers through method_missing (a
   delegator beside the object it hands calls to): an instance of the class takes the class's wrapper, anything else
   the capture as written, `recv.instance_of?(K) ? recv.method(:m) [the wrapper] : recv.method(:m)`. The receiver is
   read again, so one without a side effect only. The class whose wrapper it is, -1 where id stays as it is.
   hooked: the nh classes that may be one (missing_hooked_classes). */
static int missing_poly_method_class(Compiler *c, int id, int recv, const char *sym, const int *hooked, int nh) {
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_int(nt, id, "mm_poly", 0) || nt_ref(nt, id, "block") >= 0 || subtree_has_side_effect(c, recv))
    return -1;
  for (int i = 0; i < nh; i++)
    if (!cls_fact_excludes(c, recv, hooked[i]) && cplan_capture_misses(c, id, hooked[i], sym)) return hooked[i];
  return -1;
}
/* The classes of the program whose instances answer a name they have no method of (cplan_class_hooked), into *out (the
   caller frees it), their count. Read once for all the captures: each asked every class. */
static int missing_hooked_classes(Compiler *c, int **out) {
  int n = 0;
  *out = sp_xmalloc(sizeof(int) * (size_t)(c->nclasses + 1));
  for (int i = 0; i < c->nclasses; i++) {
    const ClassInfo *ci = &c->classes[i];
    if (!ci->name || ci->is_native_class || ci->core_slot >= 0 || ci->is_singleton_of || comp_class_is_module(c, ci) ||
        is_builtin_reopen(ci->name) || !cplan_class_hooked(c, i))
      continue;
    (*out)[n++] = i;
  }
  return n;
}
/* The rewrite, for the class k missing_poly_method_class gave */
static void missing_poly_method_obj(Compiler *c, int id, int recv, int k, const char *sym, int sc) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ws = mm_capture_wrapper(c, id, k, sym, sc);
  int base = nt->count;
  int cap = nt_clone_subtree(nt, id), orig = nt_clone_subtree(nt, id);
  nt_node_set_int(nt, cap, "mm_target", ws + 1);
  nt_node_set_int(nt, cap, "mm_poly", 1);
  /* (the capture of the name as written, not of the builtin's wrapper a pass before put in its place) */
  { int ca = nt_new_node(nt, "ArgumentsNode"), cs = nt_new_node(nt, "SymbolNode");
    nt_node_set_str(nt, cs, "value", sym);
    comp_sym_intern(c, sym);
    nt_node_set_arr(nt, ca, "arguments", &cs, 1);
    nt_node_set_ref(nt, cap, "arguments", ca); }
  nt_node_set_int(nt, orig, "mm_poly", 1);
  int qa = nt_new_node(nt, "ArgumentsNode");
  int qv = te_class_test(nt, c->classes[k].name);
  comp_node_set_class(c, qv, k);
  nt_node_set_arr(nt, qa, "arguments", &qv, 1);
  int ask = te_call(nt, nt_clone_subtree(nt, recv), "instance_of?", qa, -1);
  int el = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, el, "statements", te_stmts1(nt, orig));
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", ask);
  nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, cap));
  nt_node_set_ref(nt, ifn, "subsequent", el);
  sd_reset_keeping_arm(nt, id, "ParenthesesNode", 1);
  nt_node_set_ref(nt, id, "body", te_stmts1(nt, ifn));
  comp_stamp_scope_from(c, base, id);
  comp_grow_node_arrays(c);
}

/* Every capture is asked about before the first is rewritten: the question reads the load record, which each rewrite
   makes stale, and the next one asked would build it again. */
int desugar_missing_method_obj(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count, nhits = 0;
  int *calls, ncalls = an_calls_named_if(c, is_bound_method_maker, n0, &calls);
  struct { int id, recv, k, sc, poly; char *sym; } *hits = sp_xmalloc(sizeof *hits * (size_t)(ncalls + 1));
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || !is_bound_method_maker(nt_str(nt, id, "name")) ||
        nt_int(nt, id, "mm_target", 0) || cplan_builtin_call(c, id)) continue;
    if (missing_cmethod_obj(c, id)) changed = 1;   /* (id is no CallNode now) */
  }
  int *hooked, nh = ncalls ? missing_hooked_classes(c, &hooked) : (hooked = NULL, 0);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || !is_bound_method_maker(nt_str(nt, id, "name")) ||
        nt_int(nt, id, "mm_target", 0) || cplan_builtin_call(c, id)) continue;
    const char *sym = method_sym_arg(c, id);
    int recv = nt_ref(nt, id, "receiver"), k = -1, sc = c->nscope[id];
    TyKind rt = TY_UNKNOWN;
    if (!sym || !sym[0] || strlen(sym) > 200) continue;
    if (recv >= 0) rt = infer_type(c, recv);
    else if (sc >= 0 && c->scopes[sc].class_id >= 0 && !c->scopes[sc].is_cmethod) rt = ty_object(c->scopes[sc].class_id);
    int an = 0;
    const int *av = call_args(nt, id, &an);
    const char *captured = an == 1 ? nt_str(nt, av[0], "bam_sym") : NULL;   /* (a Method wrapper's symbol names the builtin) */
    /* (a boxed receiver's: the builtin's wrapper, or the class's of the program that answers through method_missing) */
    int pk = rt == TY_POLY ? missing_poly_method_class(c, id, recv, captured ? captured : sym, hooked, nh) : -1;
    if (pk >= 0) {
      hits[nhits].id = id; hits[nhits].recv = recv; hits[nhits].k = pk; hits[nhits].sc = sc; hits[nhits].poly = 1;
      hits[nhits++].sym = sp_xstrdup(captured ? captured : sym);
      continue;
    }
    if (captured) {
      sym = captured;
      if (!is_string_boxed_reader(sym)) continue;
      if (rt == TY_STRING || rt == TY_POLY) k = comp_core_class(c, CORE_STRING);
    } else if (ty_is_object(rt)) {
      int cls = ty_object_class(rt);
      if (cls >= 0 && !is_builtin_reopen(c->classes[cls].name)) k = cls;
    }
    if (k < 0 || !cplan_capture_misses(c, id, k, sym)) continue;
    hits[nhits].id = id; hits[nhits].recv = recv; hits[nhits].k = k; hits[nhits].sc = sc; hits[nhits].poly = 0;
    hits[nhits++].sym = sp_xstrdup(sym);
  }
  for (int q = 0; q < nhits; q++) {
    if (hits[q].poly) missing_poly_method_obj(c, hits[q].id, hits[q].recv, hits[q].k, hits[q].sym, hits[q].sc);
    else nt_node_set_int(nt, hits[q].id, "mm_target", mm_capture_wrapper(c, hits[q].id, hits[q].k, hits[q].sym, hits[q].sc) + 1);
    free(hits[q].sym);
    changed = 1;
  }
  free(hits);
  free(hooked);
  free(calls);
  return changed;
}

/* The conversions a run-time conversion makes through the bridge (sp_obj_conv_sw, emit_conv_bridge) that a
   method_missing of the program may answer, as CRuby's rb_check_funcall calls it */
static const char *const conv_mm_names[] = { "to_int", "to_i", "to_f", "to_str", "to_hash", "to_r", "to_c", "to_sym", NULL };
/* Is it the name of a conversion a builtin makes of an object, by a method's function and with no block? */
int name_is_implicit_conv(const char *nm) {
  for (int i = 0; conv_mm_names[i]; i++) if (sp_streq(nm, conv_mm_names[i])) return 1;
  return sp_streq(nm, "to_proc") || sp_streq(nm, "to_regexp") || sp_streq(nm, "to_path");
}
/* Does the program convert a value anywhere through the bridge, or call a conversion by its name? As the reachability
   pass reads the program for the bridge's rows (uses_kconv and the flags after it): without one no row calls a
   method_missing, and no class needs a method for it. Asked once for the program, not for each class. */
static int conv_mm_wanted(Compiler *c) {
  static const char *const kernel[] = { "Integer", "Float", "Rational", "Complex", NULL };
  static const char *const format[] = { "to_f", "to_int", "to_i", NULL };
  /* (the calls that convert an operand with #to_hash, as a `**` does: uses_kw_to_hash) */
  static const char *const hash[] = { "merge", "merge!", "update", "Hash", "replace", "transform_keys", "<", "<=", ">", ">=",
                                      "try_convert", "==", "!=", "eql?", NULL };
  for (int i = 0; kernel[i]; i++) if (an_calls_named_first(c, kernel[i]) >= 0) return 1;
  for (int i = 0; conv_mm_names[i]; i++)
    if (!sp_streq(conv_mm_names[i], "to_sym") && an_calls_named_first(c, conv_mm_names[i]) >= 0) return 1;
  /* (an implicit conversion, by a name the program spells, as its method_missing compares it) */
  static const char *const implicit[] = { "to_int", "to_str", NULL };
  for (int i = 0; implicit[i]; i++) if (an_prog_symbol_name(implicit[i]) || an_prog_string_name(implicit[i])) return 1;
  if (warn_category_may_convert(c)) return 1;
  if (an_prog_names_method("to_hash") || an_scopes_named_first(c, "to_hash") >= 0) {
    for (int i = 0; hash[i]; i++) if (an_calls_named_first(c, hash[i]) >= 0) return 1;
    NT_FOREACH_KIND(c->nt, NK_AssocSplatNode, id) if (nt_ref(c->nt, id, "value") >= 0) return 1;
    NT_FOREACH_KIND(c->nt, NK_CallNode, id) if (nt_is_hash_brackets(c->nt, id)) return 1;
  }
  int cap = 0, enc = 0, fmt = 0;
  for (int i = 0; format[i] && !fmt; i++) fmt = an_prog_names_method(format[i]) || an_scopes_named_first(c, format[i]) >= 0;
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    const char *nm = nt_str(c->nt, id, "name");
    if (!nm) continue;
    /* (a Float directive, and a Data's keyword key) */
    if (fmt && (is_format_alias(nm) || is_printf_name(nm) || sp_streq(nm, "%"))) return 1;
    if (sp_streq(nm, "define")) return 1;
    new_call_conversions(c, id, &cap, &enc);
    if (cap || enc) return 1;
  }
  /* (a Numeric of the program's own: its #to_f wherever a Float argument is taken) */
  for (int k = 0; k < c->nclasses; k++)
    for (int p = c->classes[k].parent; p >= 0; p = c->classes[p].parent)
      if (c->classes[p].name && sp_streq(c->classes[p].name, "Numeric")) return 1;
  return 0;
}
/* Is `&ex` the enclosing method's own `&block` parameter, neither written nor shadowed? */
static int conv_mm_blk_arg_own_param(Compiler *c, int ex, int **parentp) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, ex) != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(nt, ex, "name");
  Scope *sc = nm ? comp_scope_of(c, ex) : NULL;
  if (!sc || !sc->blk_param || !sc->blk_param[0] || !sp_streq(sc->blk_param, nm)) return 0;
  LocalVar *lv = scope_local(sc, nm);
  if (!lv || sc->has_env_child || lv->body_write != TY_UNKNOWN) return 0;
  if (an_block_param_written(c, sc, nm)) return 0;
  if (!*parentp) *parentp = an_parent_map(nt);
  int *parent = *parentp;
  for (int anc = parent ? parent[ex] : -1; anc >= 0 && anc != sc->def_node; anc = parent[anc]) {
    if (nt_is_block_kind(nt_kind(nt, anc)) && nt_scope_has_local(nt, anc, nm)) return 0;
  }
  return 1;
}
/* Does the program convert a value through #to_proc: by its name, by an emitted `__blk_conv`, or for a `&expr` that is
   no literal Symbol, lambda or nil and not the method's own block? */
static int conv_mm_to_proc_wanted(Compiler *c) {
  if (c->uses_blk_conv || an_calls_named_first(c, "to_proc") >= 0) return 1;
  int *parent = NULL, wanted = 0;
  NT_FOREACH_KIND(c->nt, NK_BlockArgumentNode, id) {
    int ex = nt_ref(c->nt, id, "expression");
    if (ex < 0) continue;
    NodeKind ek = nt_kind(c->nt, ex);
    if (ek == NK_SymbolNode || ek == NK_LambdaNode || ek == NK_NilNode) continue;
    if (conv_mm_blk_arg_own_param(c, ex, &parent)) continue;
    wanted = 1;
    break;
  }
  free(parent);
  return wanted;
}
/* Does ex read the rest parameter of its method, scope s, which the body never assigns: an Array as it is? */
int an_reads_own_rest(Compiler *c, const Scope *s, int ex) {
  const char *nm = ex >= 0 && nt_kind(c->nt, ex) == NK_LocalVariableReadNode ? nt_str(c->nt, ex, "name") : NULL;
  return nm && comp_scope_rest_param_is(s, nm) && !comp_lvw_any_sc(c, (int)(s - c->scopes), nm);
}
/* May the program ask an object for a #to_a by its switch (sp_obj_to_a): Kernel#Array, Queue.new, or a splat of more
   than an Array the program writes there or the method's own rest? */
static int conv_to_a_wanted(Compiler *c) {
  static const char *const calls[] = { "to_a", "Array", "__splat_items", "__splat_list", NULL };
  static const NodeKind consts[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  const NodeTable *nt = c->nt;
  for (int i = 0; calls[i]; i++) if (an_calls_named_first(c, calls[i]) >= 0) return 1;
  for (int i = 0; i < 2; i++)
    NT_FOREACH_KIND(nt, consts[i], id) if (nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "Queue")) return 1;
  NT_FOREACH_KIND(nt, NK_SplatNode, id) {
    int ex = nt_ref(nt, id, "expression");
    if (ex >= 0 && nt_kind(nt, ex) != NK_ArrayNode && !an_reads_own_rest(c, comp_scope_of(c, id), ex)) return 1;
  }
  return 0;
}
/* An object of a program class k whose own method_missing stands where k has no method of a conversion's name
   (nor an attribute reader of it): CRuby's rb_check_funcall calls method_missing for the conversion, unless a
   respond_to? or respond_to_missing? of the program, asked in that order, answers false (no conversion), and takes a
   NoMethodError out of it as no conversion where the program has neither. A method of k stands for that call, whose
   answer :__mmc_none is no conversion, the bridge's row for none:
     def `__mmc to_int` = respond_to_missing?(:to_int, true) ? method_missing(:to_int) : :__mmc_none
     def `__mmc to_int` = begin; method_missing(:to_int); rescue NoMethodError; :__mmc_none; end
   It is as live as the conversion's name is (synth_stands_for); the bridge calls it where the class has no
   method of the name (cplan_conv_bridge_hook). Kernel#Rational asks respond_to?(:to_r) before it calls #to_int, so
   with a respond_to_missing? or a respond_to? of the program there is also
     def `__mmc to_r?` = respond_to_missing?(:to_r, false)   # or respond_to?(:to_r)
   A class with no #to_a, and one that has a #to_a or #to_ary for a part of the run alone, gets one too, which the switches of those two call
   where the def has not run yet or is taken away (emit_conv_row_mm). Where a method the helper asks may have no def
   when a value converts, a test of its version cell stands around the question (conv_mm_body). */
static const char *const conv_mm_gone_names[] = { "to_a", "to_ary", "deconstruct", NULL };
/* #deconstruct, which an array pattern calls where respond_to?(:deconstruct, true) says so: a class gets a helper for
   it only where the program answers that question, and with no answer it is no conversion */
static int conv_mm_is_pattern(const char *x) { return sp_streq(x, "deconstruct"); }
static int conv_deconstruct_wanted(Compiler *c) {
  int na, nf;
  nt_nodes_of_kind(c->nt, NK_ArrayPatternNode, &na);
  nt_nodes_of_kind(c->nt, NK_FindPatternNode, &nf);
  return na || nf;
}
/* May an instance of class k, or of a class below it, be without the `name` its chain has a def of? */
static int conv_mm_gone(Compiler *c, int k, const char *name) {
  for (int i = 0; i < c->nclasses; i++)
    if ((i == k || is_descendant(c, i, k)) && cplan_conv_may_be_gone(c, i, name)) return 1;
  return 0;
}
/* The call of `ask`, a respond_to? or respond_to_missing?, for name x. all: the second argument, whether it asks for
   private methods too; -1 for none, as CRuby calls a respond_to? of one parameter */
static int conv_mm_ask(NodeTable *nt, const char *ask, const char *x, int all) {
  int qs = nt_new_node(nt, "SymbolNode"), qa = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_str(nt, qs, "value", x);
  int qv[2] = { qs, all < 0 ? -1 : nt_new_node(nt, all ? "TrueNode" : "FalseNode") };
  nt_node_set_arr(nt, qa, "arguments", qv, all < 0 ? 1 : 2);
  return te_call(nt, -1, ask, qa, -1);
}
static int conv_mm_none(NodeTable *nt) {
  int n = nt_new_node(nt, "SymbolNode");
  nt_node_set_str(nt, n, "value", "__mmc_none");
  return n;
}
/* The body of class k's helper for x: the questions conv_mm_asks lists from q on, then method_missing. Each is asked
   where the program has the method when a value converts (cplan_conv_asked), a no being no conversion; where none was
   asked, neither is a NoMethodError */
static int conv_mm_body(Compiler *c, int k, const char *x, int q, int asked) {
  static const char *const conv_mm_asks[] = { "respond_to?", RESPOND_TO_MISSING_NAME, NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  const char *ask = conv_mm_asks[q];
  if (!ask && !asked && conv_mm_is_pattern(x)) return conv_mm_none(nt);
  if (!ask) {
    int call = disp_method_missing_call(nt, x, 0, 0, MM_WHY_NONE);
    /* (called, not spliced: one helper for each conversion, each a copy of the whole method_missing, made a
       class with one cost seven times its method_missing in C. It passes no block, so the proc form runs it) */
    nt_node_set_int(nt, call, "no_splice", 1);
    if (!asked) call = disp_rescue_no_method(c, call, conv_mm_none(nt));
    /* (looked up once the others have answered) */
    int stands;
    cplan_conv_asked(c, k, METHOD_MISSING_NAME, &stands);
    return stands < 0 ? call : disp_choose(nt, stands, call, conv_mm_none(nt));
  }
  int live, mi = cplan_conv_asked(c, k, ask, &live);
  if (mi < 0) return conv_mm_body(c, k, x, q + 1, asked);
  int test = -1, one = q == 0 && cplan_conv_takes_one(c, k, ask, &test);
  int answer = test < 0 ? conv_mm_ask(nt, ask, x, one ? -1 : 1) : disp_choose(nt, test, conv_mm_ask(nt, ask, x, -1), conv_mm_ask(nt, ask, x, 1));
  int yes = disp_choose(nt, answer, conv_mm_body(c, k, x, q + 1, 1), conv_mm_none(nt));
  return live < 0 ? yes : disp_choose(nt, live, yes, conv_mm_body(c, k, x, q + 1, asked));
}
/* The node that makes class k: its first header, which is not the def_node of a class opened bare and reopened with a
   superclass (elab_rec_open), or the builder it is made by */
static int conv_mm_class_made(Compiler *c, int k) {
  int def = c->classes[k].def_node, first = -1;
  if (def >= 0 && class_def_builder(c->nt, def) < 0) elab_class_opening_body(c, k, 0, &first);
  return first >= 0 ? first : def;
}
/* `respond_to?(:x)` of an instance of class k that has no x, as the program's methods answer it when it runs: by its
   respond_to?, else its respond_to_missing? (which Object's respond_to? asks), else no */
static int conv_mm_question(Compiler *c, int k, const char *x) {
  static const struct { const char *ask; int all; } by[] = { { RESPOND_TO_MISSING_NAME, 0 }, { "respond_to?", -1 } };
  NodeTable *nt = (NodeTable *)c->nt;
  int answer = nt_new_node(nt, "FalseNode");
  for (int q = 0; q < 2; q++) {
    int live;
    if (cplan_conv_asked(c, k, by[q].ask, &live) < 0) continue;
    int ask = conv_mm_ask(nt, by[q].ask, x, by[q].all);
    answer = live < 0 ? ask : disp_choose(nt, live, ask, answer);
  }
  return answer;
}
/* Class k's helper hname, of body `body`, whose calls meet the versions that stand once there may be an instance; proto:
   the def whose place its nodes take */
static void conv_mm_helper(Compiler *c, int k, const char *hname, int proto, int body) {
  int def = disp_def_build((NodeTable *)c->nt, proto, hname, 0, 0, 0, NULL, 0, body);
  int made = conv_mm_class_made(c, k);
  if (made >= 0) nt_node_set_int((NodeTable *)c->nt, def, "runs_from", made + 1);
  synth_def_scope(c, k, hname, def, 0);
  c->has_conv_mm = 1;
}
/* Hash#== asks its operand respond_to?(:to_hash). A class that has a #to_hash for a part of the run alone answers it by
   its cells, and where they say none by
     def `__mmc to_hash?` = respond_to?(:to_hash)   # or respond_to_missing?(:to_hash, false) */
static int desugar_conv_to_hash_question(Compiler *c) {
  int changed = 0;
  if (elab_method_versions(c, "to_hash") < 1) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    int mi = cplan_conv_may_be_gone(c, k, "to_hash") ? call_target(c, -1, k, "to_hash", CT_METHODS | CT_SHARED, NULL) : -1;
    if (mi < 0 || c->scopes[mi].def_node < 0 || is_builtin_reopen(c->classes[k].name) ||
        call_target(c, -1, k, "__mmc to_hash?", CT_OWN | CT_SHARED, NULL) >= 0 ||
        (cplan_conv_asked(c, k, "respond_to?", NULL) < 0 && cplan_conv_asked(c, k, RESPOND_TO_MISSING_NAME, NULL) < 0)) continue;
    conv_mm_helper(c, k, "__mmc to_hash?", c->scopes[mi].def_node, conv_mm_question(c, k, "to_hash"));
    changed = 1;
  }
  return changed;
}
int desugar_conv_method_missing(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = desugar_conv_to_hash_question(c), nsc = c->nscopes;
  if (an_scopes_named_first(c, METHOD_MISSING_NAME) < 0) return changed;
  const char *names[sizeof conv_mm_names / sizeof *conv_mm_names + sizeof conv_mm_gone_names / sizeof *conv_mm_gone_names];
  int nn = 0;
  if (conv_mm_wanted(c)) for (; conv_mm_names[nn]; nn++) names[nn] = conv_mm_names[nn];
  if (conv_mm_to_proc_wanted(c)) names[nn++] = "to_proc";
  int bridge = nn;
  for (int i = 0; conv_mm_gone_names[i]; i++)
    if (conv_mm_is_pattern(conv_mm_gone_names[i])) { if (conv_deconstruct_wanted(c)) names[nn++] = conv_mm_gone_names[i]; }
    else if (elab_method_versions(c, conv_mm_gone_names[i]) > 0 || (sp_streq(conv_mm_gone_names[i], "to_a") && conv_to_a_wanted(c)))
      names[nn++] = conv_mm_gone_names[i];
  if (!nn) return changed;
  int sym = warn_category_may_convert(c);   /* (#to_sym's is warn's alone) */
  for (int s = 0; s < nsc; s++) {
    const Scope *mm = &c->scopes[s];
    int k = mm->class_id;
    if (!mm->name || mm->is_cmethod || mm->def_node < 0 || k < 0 || k >= c->nclasses) continue;
    /* (a respond_to_missing? or respond_to? of a class that inherits its method_missing answers for that class) */
    if (!sp_streq(mm->name, METHOD_MISSING_NAME) &&
        ((!sp_streq(mm->name, RESPOND_TO_MISSING_NAME) && !sp_streq(mm->name, "respond_to?")) || call_target(c, -1, k, METHOD_MISSING_NAME, CT_METHODS | CT_SHARED, NULL) < 0)) continue;
    ClassInfo *ci = &c->classes[k];
    if (!ci->name || ci->is_native_class || ci->core_slot >= 0 || comp_class_is_module(c, ci) || is_builtin_reopen(ci->name)) continue;
    int rtm = cplan_conv_asked(c, k, RESPOND_TO_MISSING_NAME, NULL) >= 0, rt = cplan_conv_asked(c, k, "respond_to?", NULL) >= 0;
    for (int w = 0; w < nn; w++) {
      const char *x = names[w];
      if (!sym && sp_streq(x, "to_sym")) continue;
      char hname[64];
      snprintf(hname, sizeof hname, "__mmc %s", x);
      MethodLookup attr = { .def_class = -1 };
      int has = call_target(c, -1, k, x, CT_METHODS | CT_SHARED, NULL) >= 0 || call_attr_target(c, -1, k, x, 0, &attr) || comp_builtin_owner(c, k, x);
      if (conv_mm_is_pattern(x)) has |= !(rtm || rt) || ci->is_struct || ci->is_data;
      else if (w >= bridge && !conv_mm_gone(c, k, x)) has |= !sp_streq(x, "to_a") || cplan_enum_to_a_hook(c, k).mi >= 0;
      else if (w >= bridge) has = 0;
      if (has) continue;
      /* (the helper this pass made in an earlier round) */
      if (call_target(c, -1, k, hname, CT_OWN | CT_SHARED, NULL) >= 0) continue;
      comp_sym_intern(c, x);
      comp_sym_intern(c, "__mmc_none");
      conv_mm_helper(c, k, hname, c->scopes[s].def_node, conv_mm_body(c, k, x, 0, 0));
      if ((rtm || rt) && sp_streq(x, "to_r")) conv_mm_helper(c, k, "__mmc to_r?", c->scopes[s].def_node, conv_mm_question(c, k, x));
      mm = &c->scopes[s];
      changed = 1;
    }
  }
  return changed;
}

void analyze_method_obj_caches_free(void) {
  bam_tab_free();
  bsu_tab_free();
  memset(&bam_blk_cache, 0, sizeof bam_blk_cache);
}
