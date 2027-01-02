/* analyze_enum.c -- Enumerator, Enumerable stream synthesis, to_enum,
 * and Enumerable receiver desugaring extracted from analyze.c. */
#include "analyze_enum.h"
#include "analyze_reach.h"
#include "call_plan.h"
#include "method_table_check.h"

static int struct_walks_members(Compiler *c, int k) { return c->classes[k].is_struct && !struct_walks_own_each(c, k); }
/* Does a call of nm run Struct's own select or filter on an object of class k, whose Enumerable methods walk
   an #each the program writes? It reads the members. */
static int struct_selects_members(Compiler *c, int k, const char *nm) {
  return (sp_streq(nm, "select") || sp_streq(nm, "filter")) && c->classes[k].is_struct &&
         comp_ivar_index(&c->classes[k], ivar_name_of(nm)) < 0 && struct_walks_own_each(c, k);
}
/* Is nm answered by a Struct class k itself ahead of Enumerable: its to_a, to_h, select and filter, or a member? */
static int struct_answers_enum(Compiler *c, int k, const char *nm) {
  return c->classes[k].is_struct && (enum_struct_owns(nm) || comp_ivar_index(&c->classes[k], ivar_name_of(nm)) >= 0);
}

/* `__method__` naming the method it is written in, bare or as
   `__method__ || raise` (RBS and Steep write it so: their checker reads
   __method__ as possibly nil). Inside a method the left side is never nil,
   so the right side never runs. */
static int te_method_name_read(const NodeTable *nt, int a) {
  if (a >= 0 && nt_kind(nt, a) == NK_OrNode) a = nt_ref(nt, a, "left");
  if (a < 0 || nt_kind(nt, a) != NK_CallNode || nt_ref(nt, a, "receiver") >= 0 ||
      nt_ref(nt, a, "arguments") >= 0 || nt_ref(nt, a, "block") >= 0) return 0;
  const char *an = nt_str(nt, a, "name");
  return an && sp_streq(an, "__method__");
}
/* If `id` is a `to_enum`/`enum_for` call, resolve the target method name into
   `buf` (the literal first symbol, `:each` by default, or the enclosing method
   name for `__method__`) and report the count of forwarded args after the
   symbol plus whether a size block is present. Returns 1 for a handled call.
   `recv.to_enum(:m, *a)` defers `recv.m(*a)`; the internal iterator is lowered
   per receiver kind by desugar_to_enum. */
static int to_enum_target(Compiler *c, int id, char *buf, int buflen,
                          int *out_extra, int *out_has_block) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || (!sp_streq(nm, "enum_for") && !sp_streq(nm, "to_enum"))) return 0;
  if (out_has_block) *out_has_block = nt_ref(nt, id, "block") >= 0;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  const char *mname = NULL; int extra = 0;
  if (ac == 0) { mname = "each"; }             /* to_enum/enum_for default to :each */
  else {
    NodeKind ak = nt_kind(nt, av[0]);
    if (ak == NK_SymbolNode) mname = nt_str(nt, av[0], "value");
    else if (te_method_name_read(nt, av[0])) {  /* enum_for(__method__) -> this method */
      Scope *es = comp_scope_of(c, id);
      mname = es ? es->name : NULL;
    }
    if (!mname) return 0;                       /* a dynamic method symbol: not handled */
    extra = ac - 1 - (nt_int(nt, id, "te_size", 0) != 0);   /* (the size lambda last: no argument of m's) */
  }
  if (!mname) return 0;
  snprintf(buf, buflen, "%s", mname);
  if (out_extra) *out_extra = extra;
  return 1;
}

/* Small synthetic-AST constructors for the to_enum generator helper. */
int te_lvread(NodeTable *nt, const char *name) {
  int n = ast_lvar_read(nt, name); return n;
}
int te_const(NodeTable *nt, const char *name) {
  int n = ast_const_read(nt, name); return n;
}
/* ...the class an is_a? or instance_of? of the compiler's asks of: one not
   defined yet has no instance, so the read asks no flag and raises nothing */
int te_class_test(NodeTable *nt, const char *name) {
  int n = ast_const_read(nt, name);
  nt_pass_flag_set(nt, n, NT_PF_CLASS_TEST);
  return n;
}
int te_args1(NodeTable *nt, int a) {
  int n = ast_args(nt, &a, 1); return n;
}
int te_call(NodeTable *nt, int recv, const char *name, int argsnode, int block) {
  int n = nt_new_node(nt, "CallNode"); nt_node_set_str(nt, n, "name", name);
  if (recv >= 0) nt_node_set_ref(nt, n, "receiver", recv);
  if (argsnode >= 0) nt_node_set_ref(nt, n, "arguments", argsnode);
  if (block >= 0) nt_node_set_ref(nt, n, "block", block);
  return n;
}
/* A generator step that hands on what the method yielded, `__ey.yield(*__ev)`:
   several values go on as one step of several (a pack, as Enumerator.new's
   `y.yield(a, b)` makes), which a block of map and its kin takes spread and
   a `|x|` reads the first of; one value as itself; none as nil */
static int te_yield_step(NodeTable *nt) {
  int evsplat = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, evsplat, "expression", te_lvread(nt, "__ev"));
  return te_call(nt, te_lvread(nt, "__ey"), "yield", te_args1(nt, evsplat), -1);
}
/* The required parameters of def `def`, when it takes nothing else (no
   optional, post, rest or keyword parameter; a block parameter is the
   helper's own block, which it hands to m): NULL and 0 otherwise. */
static const int *te_required_only_params(const NodeTable *nt, int def, int *n) {
  *n = 0;
  int pn = def >= 0 ? nt_ref(nt, def, "parameters") : -1;
  if (pn < 0) return NULL;
  int on = 0, pon = 0, kn = 0;
  nt_arr(nt, pn, "optionals", &on); nt_arr(nt, pn, "posts", &pon); nt_arr(nt, pn, "keywords", &kn);
  if (on || pon || kn || nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0)
    return NULL;
  const int *reqs = nt_arr(nt, pn, "requireds", n);
  /* (a parameter of the helper's own names, __ey and __ev, would read as
     the yielder or the yielded values inside the helper: not forwarded) */
  for (int i = 0; i < *n; i++) {
    const char *pn = nt_kind(nt, reqs[i]) == NK_RequiredParameterNode ? nt_str(nt, reqs[i], "name") : NULL;
    if (!pn || sp_streq(pn, "__ey") || sp_streq(pn, "__ev")) { *n = 0; return NULL; }
  }
  if (*n <= 0) { *n = 0; return NULL; }
  return reqs;
}
/* The size of `to_enum(:m) { size }` (activesupport's Array#extract!,
   index_by, index_with): the `lambda { size }` desugar_to_enum_size_blocks
   made the block into, the call's last argument. -1 for none. */
static int te_size_block(const NodeTable *nt, int id) {
  if (!nt_int(nt, id, "te_size", 0)) return -1;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  return ac >= 2 ? av[ac - 1] : -1;
}
/* `to_enum(:m) { size }`, `to_enum { size }` or `to_enum(__method__) { size }`
   on self (or with no receiver): the block, which takes no parameter, becomes the call's last argument `lambda { size }`,
   marked te_size, before any scope is built, so it is a closure of the
   method it is written in, which captures self and its locals. A block
   with parameters, which CRuby hands the call's arguments, stays, and is
   dropped as before. */
int desugar_to_enum_size_blocks(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    const char *nm = nt_str(nt, id, "name");
    int blk = nt_ref(nt, id, "block");
    if (!nm || (!sp_streq(nm, "to_enum") && !sp_streq(nm, "enum_for")) || nt_int(nt, id, "te_size", 0)) continue;
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int bp = nt_ref(nt, blk, "parameters");
    if (bp >= 0) {
      if (nt_kind(nt, bp) != NK_BlockParametersNode) continue;
      int ln = 0; nt_arr(nt, bp, "locals", &ln);
      if (nt_ref(nt, bp, "parameters") >= 0 || ln > 0) continue;
    }
    int ac = 0; const int *av0 = nt_call_args(nt, id, &ac);
    if (ac > 0 && nt_kind(nt, av0[0]) != NK_SymbolNode && !te_method_name_read(nt, av0[0])) continue;
    int *av = sp_xmalloc(sizeof(int) * (size_t)(ac + 2));
    for (int j = 0; j < ac; j++) av[j] = av0[j];
    /* (with no name it is each's) */
    if (ac == 0) {
      av[ac++] = ast_sym(nt, "each");
      nt_node_set_int(nt, id, "te_each_made", 1);
    }
    int plain = 1;
    for (int j = 1; j < ac && plain; j++) plain = !nt_is_nonpos_arg_kind(nt_kind(nt, av[j]));
    if (!plain) { free(av); continue; }
    int lam = ast_builtin_lambda(nt, blk);
    nt_node_set_int(nt, lam, "node_line", nt_int(nt, id, "node_line", 0));
    av[ac] = lam;
    int args = nt_ref(nt, id, "arguments");
    if (args < 0) { args = nt_new_node(nt, "ArgumentsNode"); nt_node_set_ref(nt, id, "arguments", args); }
    nt_node_set_arr(nt, args, "arguments", av, ac + 1);
    free(av);
    nt_node_set_ref(nt, id, "block", -1);
    nt_node_set_int(nt, id, "te_size", 1);
    changed = 1;
  }
  return changed;
}
int te_stmts1(NodeTable *nt, int s) {
  int n = ast_stmts(nt, &s, 1); return n;
}
int te_lvwrite(NodeTable *nt, const char *name, int value) {
  int n = ast_lvar_write(nt, name, value);
  return n;
}

/* `r.to_enum(NAME, *args)` whose name the run decides (a value read, a String, a splat that may hold it) names no
   generator helper: it becomes, before any scope is built,
     lambda { |__ter, __ten = :each, *__tea|
       __ten = __rtm_method_name(__ten)
       Enumerator.new { |__tey| __ter.__send__(__ten, *__tea) { |*__tev| __tey.yield(*__tev) } }
     }.call(r, NAME, *args)
   which calls the method the name has at each walk, as CRuby's Enumerator does. A size block that takes no
   parameter goes on as Enumerator.new's. A program with a to_enum or enum_for of its own keeps the call. */
/* (a method the program gives a builtin class, `class Array; def none! = []; end`, is named by a literal: a boxed
   receiver of `v.to_enum(:none!)` has no class to find its helper by, and one that yields nothing has no helper) */
static int te_builtin_reopen_defines(const NodeTable *nt, const char *m) {
  if (!m || sp_streq(m, "each")) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *cn = class_def_bare_name(nt, k);
    if (!cn || !is_builtin_reopen(cn)) continue;
    int body = nt_ref(nt, k, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, st[i]) == NK_DefNode && nt_ref(nt, st[i], "receiver") < 0 && sp_streq(nt_str(nt, st[i], "name"), m)) return 1;
  }
  return 0;
}
static int te_name_at_run_time(const NodeTable *nt, int id) {
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  if (ac < 1 || nt_safe_nav(nt, id) || nt_int(nt, id, "te_size", 0) || te_method_name_read(nt, av[0])) return 0;
  if (nt_kind(nt, av[0]) == NK_SymbolNode) {
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode || nt_kind(nt, recv) == NK_ArrayNode || nt_kind(nt, recv) == NK_HashNode ||
        nt_kind(nt, recv) == NK_StringNode || nt_kind(nt, recv) == NK_IntegerNode ||
        !te_builtin_reopen_defines(nt, nt_str(nt, av[0], "value"))) return 0;
  }
  for (int j = 0; j < ac; j++)
    if (nt_kind(nt, av[j]) != NK_SplatNode && nt_is_nonpos_arg_kind(nt_kind(nt, av[j]))) return 0;
  return 1;
}
/* |*name| as the parameters of a block */
static int te_rest_params(NodeTable *nt, const char *name) {
  int r = nt_new_node(nt, "RestParameterNode"); nt_node_set_str(nt, r, "name", name);
  int p = nt_new_node(nt, "ParametersNode"); nt_node_set_ref(nt, p, "rest", r);
  int bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, bp, "parameters", p);
  return bp;
}
static int te_splat_read(NodeTable *nt, const char *name) {
  int s = nt_new_node(nt, "SplatNode"); nt_node_set_ref(nt, s, "expression", te_lvread(nt, name));
  return s;
}
static int te_req_param(NodeTable *nt, const char *name) {
  int q = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, q, "name", name);
  return q;
}
int desugar_to_enum_run_time_names(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count, own = -1;
  /* the calls the source writes, which a to_enum of the program's own may take (te_own_answers): one a pass makes is
     Kernel's */
  static const char *const makers[] = { "to_enum", "enum_for" };
  for (int k = 0; k < 2; k++) {
    if (!program_makes_method(nt, n0, makers[k])) continue;
    NT_FOREACH_KIND(nt, NK_CallNode, id) if (id < n0 && sp_streq(nt_str(nt, id, "name"), makers[k])) nt_node_set_int(nt, id, "te_written", 1);
    NT_FOREACH_KIND(nt, NK_DefNode, d)
      if (sp_streq(nt_str(nt, d, "name"), makers[k]) && cr_has_super(nt, nt_ref(nt, d, "body"))) nt_node_set_int(nt, d, "te_super", 1);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "to_enum") && !sp_streq(nm, "enum_for")) || !te_name_at_run_time(nt, id)) continue;
    if (own < 0) own = program_makes_method(nt, n0, "to_enum") || program_makes_method(nt, n0, "enum_for");
    if (own) break;
    int blk = nt_ref(nt, id, "block"), size = -1, line = nt_int(nt, id, "node_line", 0), base = nt->count;
    if (blk >= 0) {
      if (nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0 ||
          own_enum_block_exits(nt, nt_ref(nt, blk, "body"))) continue;
      size = ast_builtin_lambda(nt, blk);
    }
    /* (names of its own: sites of one scope share its locals) */
    char ter[32], ten[32], tea[32], tey[32], tev[32];
    snprintf(ter, sizeof ter, "__ter_%d", id); snprintf(ten, sizeof ten, "__ten_%d", id);
    snprintf(tea, sizeof tea, "__tea_%d", id); snprintf(tey, sizeof tey, "__tey_%d", id);
    snprintf(tev, sizeof tev, "__tev_%d", id);
    int ac = 0; const int *av0 = nt_call_args(nt, id, &ac);
    int *av = sp_xmalloc(sizeof(int) * (size_t)(ac + 1)), recv = nt_ref(nt, id, "receiver");
    for (int j = 0; j < ac; j++) av[j + 1] = av0[j];
    av[0] = recv >= 0 ? recv : nt_new_node(nt, "SelfNode");
    int evs = te_splat_read(nt, tev);
    int step = te_call(nt, te_lvread(nt, tey), "yield", te_args1(nt, evs), -1);
    int iblk = nt_new_node(nt, "BlockNode"), ibp = te_rest_params(nt, tev);
    nt_node_set_ref(nt, iblk, "parameters", ibp);
    int ib = te_stmts1(nt, step); nt_node_set_ref(nt, iblk, "body", ib);
    int sa[2]; sa[0] = te_lvread(nt, ten); sa[1] = te_splat_read(nt, tea);
    int send = te_call(nt, te_lvread(nt, ter), "__send__", ast_args(nt, sa, 2), iblk);
    int eq = te_req_param(nt, tey), ep = nt_new_node(nt, "ParametersNode");
    nt_node_set_arr(nt, ep, "requireds", &eq, 1);
    int ebp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, ebp, "parameters", ep);
    int eblk = nt_new_node(nt, "BlockNode"); nt_node_set_ref(nt, eblk, "parameters", ebp);
    int eb = te_stmts1(nt, send); nt_node_set_ref(nt, eblk, "body", eb);
    int en = te_call(nt, te_const(nt, "Enumerator"), "new", size >= 0 ? te_args1(nt, size) : -1, eblk);
    int lp = te_rest_params(nt, tea), lpp = nt_ref(nt, lp, "parameters"), lq = te_req_param(nt, ter);
    nt_node_set_arr(nt, lpp, "requireds", &lq, 1);
    int dv = nt_new_node(nt, "SymbolNode"); nt_node_set_str(nt, dv, "value", "each");
    int oq = nt_new_node(nt, "OptionalParameterNode");
    nt_node_set_str(nt, oq, "name", ten); nt_node_set_ref(nt, oq, "value", dv);
    nt_node_set_arr(nt, lpp, "optionals", &oq, 1);
    int lblk = nt_new_node(nt, "BlockNode"); nt_node_set_ref(nt, lblk, "parameters", lp);
    /* Convert the name once after all arguments have run. A mutable
       String can change before the first walk. */
    int key = te_lvread(nt, ten);
    int conv = ast_call_args(nt, -1, "__rtm_method_name", &key, 1);
    nt_mark_builtin_call(nt, conv);
    int body[2] = { te_lvwrite(nt, ten, conv), en };
    /* Preserve the original name for computed-send analysis. The conversion
       normalizes that argument without introducing another source of names. */
    nt_node_set_int(nt, body[0], "feat_ck_conv", 1);
    int lb = ast_stmts(nt, body, 2); nt_node_set_ref(nt, lblk, "body", lb);
    int lam = ast_builtin_lambda(nt, lblk);
    for (int j = base; j < nt->count; j++) if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
    int args = ast_args(nt, av, ac + 1);
    free(av);
    nt_node_set_str(nt, id, "name", "call");
    nt_node_set_ref(nt, id, "receiver", lam);
    nt_node_set_ref(nt, id, "arguments", args);
    nt_node_set_ref(nt, id, "block", -1);
    changed = 1;
  }
  return changed;
}

/* `Enumerator.produce(init) { |prev| nxt }` -> a fiber-backed generator that
   yields init, then repeatedly applies the block. Rewritten (before the inference
   fixpoint, so the generator's block body is typed) to:
     Enumerator.new { |__py|
       __pv = init
       loop { __py << __pv; prev = __pv; __pv = begin nxt end }
     }
   The block's param name (`prev`) is bound to the current value each round and its
   body inlined via a begin-expression. `<<` lowers to Fiber.yield. (#2483) */
/* a `size:` written as a value CRuby takes as it is: any other is converted or
   rejected there, so it stays as written */
static int produce_size_literal(const NodeTable *nt, int v) {
  NodeKind k = nt_kind(nt, v);
  /* (parentheses answer their last statement, `("a".dup; 3)`: the others run first, as the size does) */
  if (k == NK_ParenthesesNode) {
    int b = nt_ref(nt, v, "body"), n = 0;
    const int *st = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &n) : NULL;
    return n > 0 && produce_size_literal(nt, st[n - 1]);
  }
  if (k == NK_IntegerNode || k == NK_NilNode || k == NK_LambdaNode) return 1;
  if (k != NK_ConstantPathNode || !sp_streq(nt_str(nt, v, "name"), "INFINITY")) return 0;
  int f = nt_ref(nt, v, "parent");
  return f >= 0 && (nt_kind(nt, f) == NK_ConstantReadNode || (nt_kind(nt, f) == NK_ConstantPathNode && nt_ref(nt, f, "parent") < 0)) &&
         sp_streq(nt_str(nt, f, "name"), "Float");
}

/* whether the parser spliced builtins/enumerator_produce_size.rb, whose top-level helper converts a size: */
static int produce_size_conv_spliced(const NodeTable *nt) {
  const char *target = lower_row_of(LR_PRODUCE_SIZE)->target;
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (nt_int(nt, d, "node_bi", 0) && nt_ref(nt, d, "receiver") < 0 && sp_streq(nt_str(nt, d, "name"), target)) return 1;
  return 0;
}

/* `produce`, `produce(init)`, each with or without a `size:` */
static int produce_parse_args(const NodeTable *nt, int id, int *has_init, int *init_out, int *size_out) {
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  *has_init = 0; *init_out = -1; *size_out = -1;
  if (an == 0) return 1;
  if (an > 2 || !av || nt_kind(nt, av[0]) == NK_SplatNode) return 0;
  int kh = -1;
  if (nt_kind(nt, av[0]) == NK_KeywordHashNode) {
    if (an != 1) return 0;
    kh = av[0];
  }
  else {
    *has_init = 1; *init_out = av[0];
    if (an == 1) return 1;
    if (nt_kind(nt, av[1]) != NK_KeywordHashNode) return 0;
    kh = av[1];
  }
  int en = 0; const int *el = nt_arr(nt, kh, "elements", &en);
  if (en != 1 || !el || nt_kind(nt, el[0]) != NK_AssocNode) return 0;
  int key = nt_ref(nt, el[0], "key"), val = nt_ref(nt, el[0], "value");
  if (key < 0 || val < 0 || nt_kind(nt, key) != NK_SymbolNode) return 0;
  const char *kn = nt_str(nt, key, "value");
  if (!kn || !sp_streq(kn, "size")) return 0;
  /* (another value is converted at run time, as CRuby converts it, by the helper the parser spliced) */
  if (!produce_size_literal(nt, val) && !produce_size_conv_spliced(nt)) return 0;
  *size_out = val;
  return 1;
}

/* no parameters, `it`, `_1`, or plain required ones: the inlined body binds no others */
static int produce_plain_params(const NodeTable *nt, int blk, int has_init) {
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 1;
  const char *ty = nt_type(nt, bp);
  if (sp_streq(ty, "ItParametersNode")) return 1;
  if (sp_streq(ty, "NumberedParametersNode")) return nt_int(nt, bp, "maximum", 0) == 1;
  int pp = nt_ref(nt, bp, "parameters");
  if (pp < 0) return 1;
  if (nt_ref(nt, pp, "rest") >= 0 || nt_ref(nt, pp, "block") >= 0 || nt_ref(nt, pp, "keyword_rest") >= 0) return 0;
  static const char *const others[] = { "optionals", "posts", "keywords" };
  for (int i = 0; i < 3; i++) {
    int n = 0;
    nt_arr(nt, pp, others[i], &n);
    if (n) return 0;
  }
  int n = 0;
  const int *req = nt_arr(nt, pp, "requireds", &n);
  for (int i = 0; i < n; i++)
    if (!sp_streq(nt_type(nt, req[i]), "RequiredParameterNode")) return 0;
  return n <= (has_init ? 8 : 1);   /* (master's form indexes the value for several) */
}

/* yield, super, block_given?: the method's own block, which the block given
   to Enumerator.new doesn't reach */
static NtWalkAction produce_method_block_use(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode) return NT_WALK_STOP;
  const char *v = k == NK_CallNode ? nt_str(nt, id, "name") : k == NK_SymbolNode ? nt_str(nt, id, "value") : NULL;
  return v && (sp_streq(v, "block_given?") || sp_streq(v, "iterator?")) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}

/* 1 where the program names something Enumerator, 2 where it writes the name `produce`
   (a def, or a Symbol or String: alias, alias_method, attr_accessor, define_method) */
static int produce_own(const NodeTable *nt, LowerCtx *lc) {
  if (lc->prog_memo[4] >= 0) return lc->prog_memo[4];
  int own = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *ty = nt_type(nt, id);
    if (!ty) continue;
    if (k == NK_DefNode || k == NK_SymbolNode || k == NK_StringNode) {
      const char *v = nt_str(nt, id, k == NK_DefNode ? "name" : k == NK_SymbolNode ? "value" : "content");
      if (v && sp_streq(v, "produce")) own |= 2;
      if (v && k != NK_DefNode && sp_streq(v, "Enumerator")) own |= 1;
    }
    else if (k == NK_ClassNode || k == NK_ModuleNode) {
      const char *v = class_def_bare_name(nt, id);
      int cp = v ? -1 : nt_ref(nt, id, "constant_path");
      if (cp >= 0) v = nt_str(nt, cp, "name");   /* (opened by a path: `class A::Enumerator`) */
      if (v && sp_streq(v, "Enumerator")) own |= 1;
    }
    else if (!strncmp(ty, "Constant", 8) && (strstr(ty, "Write") || strstr(ty, "Target"))) {
      int path = strstr(ty, "Path") ? nt_ref(nt, id, "target") : -1;
      const char *v = nt_str(nt, path >= 0 ? path : id, "name");
      if (v && sp_streq(v, "Enumerator")) own |= 1;
    }
  }
  return lc->prog_memo[4] = own;
}

/* 1 for `Enumerator.produce(init) { |x| }` as it was read before `size:` and the
   other forms; 2 for that call with `size` defaulting to Float::INFINITY; 3 for
   a call only the newer forms read.
   A form the inlined block would get wrong stays as written, or as it was. */
static int produce_form(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "produce")) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0) return 0;
  NodeKind rk = nt_kind(nt, recv);
  int plain = rk == NK_ConstantReadNode;
  if (!(plain || (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0)) || !nt_name_is(nt, recv, SYM_ENUMERATOR)) return 0;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  int body = nt_ref(nt, blk, "body");
  int was = plain && an == 1 && av && body >= 0 && block_param_name(c, blk, 0) ? 1 : 0;
  int has_init = 0, init = -1, size_node = -1;
  if (!produce_parse_args(nt, id, &has_init, &init, &size_node)) return was;
  if (!produce_plain_params(nt, blk, has_init)) return was;
  if (body >= 0 && vp_first_jump(nt, body, VJ_NEXT | VJ_BREAK | VJ_REDO) >= 0) return was;
  if (body >= 0 && nt_walk_preorder(nt, body, produce_method_block_use, NULL)) return was;
  int form = was && has_init ? 2 : 3, npar = 0;
  int bp = nt_ref(nt, blk, "parameters");
  int pp = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  if (pp >= 0) nt_arr(nt, pp, "requireds", &npar);
  if (form == 3 && npar > 1) return was;   /* indexing is not how a block binds several */
  return produce_own(nt, lc) ? was : form;
}

int desugar_enumerator_produce_left(Compiler *c, LowerCtx *lc, int id) {
  return produce_form(c, lc, id) != 0;
}
int desugar_enumerator_produce_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int form = produce_form(c, lc, id);
  if (!form) return 0;
  int blk = nt_ref(nt, id, "block");
  int has_init = 0, init = -1, size_node = -1;
  if (form > 1) produce_parse_args(nt, id, &has_init, &init, &size_node);
  else {
    int an = 0;
    has_init = 1;
    init = nt_call_args(nt, id, &an)[0];
  }
  if (size_node >= 0 && !produce_size_literal(nt, size_node))
    size_node = te_call(nt, -1, lower_row_of(LR_PRODUCE_SIZE)->target, te_args1(nt, size_node), -1);
  if (form > 1 && size_node < 0) {
    int flt = nt_new_node(nt, "ConstantPathNode");
    nt_node_set_ref(nt, flt, "parent", -1);
    nt_node_set_str(nt, flt, "name", "Float");
    size_node = nt_new_node(nt, "ConstantPathNode");
    nt_node_set_ref(nt, size_node, "parent", flt);
    nt_node_set_str(nt, size_node, "name", "INFINITY");
  }
  if (nt_ref(nt, blk, "body") < 0) {   /* `{}` answers nil */
    int nil = nt_new_node(nt, "NilNode");
    nt_node_set_ref(nt, blk, "body", ast_stmts(nt, &nil, 1));
  }
  int bbody = nt_ref(nt, blk, "body");
  const char *pname = block_param_name(c, blk, 0);
  int pv_w = te_lvwrite(nt, "__pv", has_init ? init : nt_new_node(nt, "NilNode"));
  /* loop body:
     with init:    __py << __pv ; <pname = __pv> ; __pv = begin <body> end
     without init: <pname = __pv> ; __pv = begin <body> end ; __py << __pv */
  int yshl = te_call(nt, te_lvread(nt, "__py"), "<<", te_args1(nt, te_lvread(nt, "__pv")), -1);
  /* Several block params autosplat the state: `produce([0, 1]) { |a, b| }`
     binds a = state[0], b = state[1] (#3582). */
  int bpn2 = nt_ref(nt, blk, "parameters");
  int preqn = 0;
  if (bpn2 >= 0) {
    int pp2 = nt_ref(nt, bpn2, "parameters");
    if (pp2 >= 0) nt_arr(nt, pp2, "requireds", &preqn);
  }
  int loopbodyarr[12];
  int nlb = 0;
  if (has_init) loopbodyarr[nlb++] = yshl;
  if (preqn > 1 && preqn <= 8) {
    for (int k = 0; k < preqn; k++) {
      const char *pk = block_param_name(c, blk, k);
      if (!pk) break;
      int idxc = te_call(nt, te_lvread(nt, "__pv"), "[]", te_args1(nt, nt_new_int(nt, k)), -1);
      loopbodyarr[nlb++] = te_lvwrite(nt, pk, idxc);
      nt_decl_in(nt, loopbodyarr[nlb - 1], blk);   /* the block's own parameter */
    }
  }
  else if (pname) { loopbodyarr[nlb++] = te_lvwrite(nt, pname, te_lvread(nt, "__pv")); nt_decl_in(nt, loopbodyarr[nlb - 1], blk); }
  int beginn = nt_new_node(nt, "BeginNode"); nt_node_set_ref(nt, beginn, "statements", bbody);
  int pv_w2 = te_lvwrite(nt, "__pv", beginn);
  loopbodyarr[nlb++] = pv_w2;
  if (!has_init) loopbodyarr[nlb++] = yshl;
  int loopbody = ast_stmts(nt, loopbodyarr, nlb);
  /* (the newer forms run the program's own block as the loop's, so each round
     has its own variables) */
  int loopblk = form == 3 ? blk : nt_new_node(nt, "BlockNode");
  if (form == 3) nt_node_set_ref(nt, blk, "parameters", -1);
  nt_node_set_ref(nt, loopblk, "body", loopbody);
  int loopcall = te_call(nt, -1, "loop", -1, loopblk);
  /* generator block: |__py| __pv=...; loop {...} */
  int genarr[2] = { pv_w, loopcall };
  int genbody = ast_stmts(nt, genarr, 2);
  int pyreq = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, pyreq, "name", "__py");
  int genparams = nt_new_node(nt, "ParametersNode"); nt_node_set_arr(nt, genparams, "requireds", &pyreq, 1);
  int genbp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, genbp, "parameters", genparams);
  int genblk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, genblk, "parameters", genbp);
  nt_node_set_ref(nt, genblk, "body", genbody);
  /* rewrite THIS node into Enumerator.new(size) { |__py| ... } */
  nt_node_set_str(nt, id, "name", "new");
  nt_node_set_ref(nt, id, "block", genblk);
  nt_node_set_ref(nt, id, "arguments", size_node >= 0 ? te_args1(nt, size_node) : -1);
  comp_grow_node_arrays(c);
  return 1;
}

/* Is `nm` a positional parameter (required, optional or post) or a keyword
   parameter of the def whose ParametersNode is `params`? */
static int ef_named_param(const NodeTable *nt, int params, const char *nm) {
  if (params < 0 || !nm) return 0;
  static const char *const arrs[] = { "requireds", "optionals", "posts", "keywords", NULL };
  for (int a = 0; arrs[a]; a++) {
    int n = 0; const int *ids = nt_arr(nt, params, arrs[a], &n);
    for (int k = 0; k < n; k++) {
      const char *pn = nt_str(nt, ids[k], "name");
      if (pn && sp_streq(pn, nm)) return 1;
    }
  }
  return 0;
}

/* The def's rest parameter's name, or NULL. */
static const char *ef_rest_param(const NodeTable *nt, int def) {
  int params = nt_ref(nt, def, "parameters");
  int rest = params >= 0 ? nt_ref(nt, params, "rest") : -1;
  return rest >= 0 ? nt_str(nt, rest, "name") : NULL;
}

/* Can a write of `nm` in `node` run after the method's `return enum_for(...)`
   has been evaluated? The method's own statements cannot: the return leaves
   the frame, so a write before it is the value enum_for is given and a write
   after it never runs (QueryParser.each_pair's `s ||= ""`). A block or lambda
   may be called later, and an ensure runs after the return's value. */
static int ef_name_written_later(Compiler *c, int node, const char *nm) {
  if (node < 0) return 0;
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, node);
  if (nt_kind(nt, node) == NK_NONE) return 0;
  if (nt_is_class_mod_def_kind(ty_k)) return 0;
  if (ty_k == NK_BlockNode || ty_k == NK_LambdaNode || ty_k == NK_EnsureNode)
    return blkp_name_written(c, node, nm);
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) if (ef_name_written_later(c, nt_ref_at(nt, node, i), nm)) return 1;
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) { int m = 0; const int *ids = nt_arr_at(nt, node, i, &m); for (int k = 0; k < m; k++) if (ef_name_written_later(c, ids[k], nm)) return 1; }
  return 0;
}

/* An argument of an enum_for whose value the Enumerator can read again when
   it runs: a literal, a positional parameter of the def that nothing writes
   after the return (ef_name_written_later), or a splat of its rest parameter
   likewise (`*rest`, which the rewrite copies first, as CRuby's enum_for
   keeps its own array). */
static int ef_stable_arg(Compiler *c, int def, int arg) {
  const NodeTable *nt = c->nt;
  NodeKind ty_k = nt_kind(nt, arg);
  if (ty_k == NK_NONE) return 0;
  if (ty_k == NK_SymbolNode || ty_k == NK_IntegerNode || ty_k == NK_FloatNode ||
      ty_k == NK_NilNode || ty_k == NK_TrueNode || ty_k == NK_FalseNode) return 1;
  int body = nt_ref(nt, def, "body");
  if (ty_k == NK_SplatNode) {
    int e = nt_ref(nt, arg, "expression");
    const char *rn = ef_rest_param(nt, def);
    return e >= 0 && nt_kind(nt, e) == NK_LocalVariableReadNode && rn &&
      nt_str(nt, e, "name") && sp_streq(nt_str(nt, e, "name"), rn) && !ef_name_written_later(c, body, rn);
  }
  /* `include_self: include_self`: keywords whose values can each be read
     again, a keyword parameter's included */
  if (ty_k == NK_KeywordHashNode) {
    int en = 0; const int *els = nt_arr(nt, arg, "elements", &en);
    for (int k = 0; k < en; k++) {
      int key = nt_kind(nt, els[k]) == NK_AssocNode ? nt_ref(nt, els[k], "key") : -1;
      if (key < 0 || nt_kind(nt, key) != NK_SymbolNode || !ef_stable_arg(c, def, nt_ref(nt, els[k], "value")))
        return 0;
    }
    return 1;
  }
  if (ty_k != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(nt, arg, "name");
  return ef_named_param(nt, nt_ref(nt, def, "parameters"), nm) && !ef_name_written_later(c, body, nm);
}

/* The size block of enum_for call `node` that Enumerator.new can take: one with no parameter, which no return or break
   leaves. -1 for none, -2 for any other block. */
static int ef_size_block(const NodeTable *nt, int node) {
  int blk = nt_ref(nt, node, "block"), ln = 0;
  if (blk < 0) return -1;
  if (nt_kind(nt, blk) != NK_BlockNode || own_enum_block_exits(nt, nt_ref(nt, blk, "body"))) return -2;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return blk;
  if (nt_kind(nt, bp) != NK_BlockParametersNode || nt_ref(nt, bp, "parameters") >= 0) return -2;
  nt_arr(nt, bp, "locals", &ln);
  return ln > 0 ? -2 : blk;
}
/* Is `node` an enum_for / to_enum call on self naming the method being
   defined (`dname`, literally, by `__method__`, or each by no name), with no block but a size's? */
static int ef_names_own_method(const NodeTable *nt, int node, const char *dname) {
  if (nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  int recv = nt_ref(nt, node, "receiver");
  int ac; const int *av = nt_call_args(nt, node, &ac);
  if (!nm || (!sp_streq(nm, "enum_for") && !sp_streq(nm, "to_enum"))) return 0;
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
  if (ef_size_block(nt, node) == -2) return 0;
  if (ac == 0) return sp_streq(dname, "each");
  NodeKind ak = nt_kind(nt, av[0]);
  if (ak == NK_SymbolNode) {
    const char *t = nt_str(nt, av[0], "value");
    return t && sp_streq(t, dname);
  }
  return te_method_name_read(nt, av[0]);
}

/* The Enumerator that call `en` (an Enumerator.new) makes inspects as self's call of m with these arguments, one of
   which may be a splat (emit_fiber_new) */
static void te_enum_shows_call(NodeTable *nt, int en, const char *m, const int *args, int n) {
  nt_node_set_str(nt, en, "ene_insp_meth", m);
  nt_node_set_ref(nt, en, "ene_insp_src", nt_new_node(nt, "SelfNode"));
  if (n < 1) return;
  int one = n == 1 && nt_kind(nt, args[0]) != NK_SplatNode;
  nt_node_set_ref(nt, en, "ene_insp_arg", one ? args[0] : ast_array(nt, args, n));
  nt_node_set_int(nt, en, "ene_insp_nargs", one ? 1 : 2);
}
/* Does Enumerable's method mn, given argc arguments and no block, answer an Enumerator of its own call? */
int enum_blockless_enumerates(const char *mn, int argc) {
  static const char *const none[] = { "each_with_index", "reverse_each", "find_index", "find_all", "select", "filter",
    "filter_map", "reject", "collect", "map", "flat_map", "collect_concat", "partition", "group_by", "minmax_by",
    "sort_by", "take_while", "drop_while", "find", "detect", "min_by", "max_by", NULL };
  static const char *const one[] = { "each_with_object", "each_slice", "each_cons", "min_by", "max_by", "find", "detect", NULL };
  const char *const *l = argc == 0 ? none : argc == 1 ? one : NULL;
  for (; l && *l; l++) if (sp_streq(*l, mn)) return 1;
  return 0;
}
/* Call n, a super into Enumerable's mn that hands on no block, as the Enumerator CRuby makes there, `to_enum(mn, arg)`,
   which calls self's mn again with a block, the method the super stands in or one below it:
     __sea = arg
     Enumerator.new(-> { <n>.size }) { |__ey| mn(__sea) { |*__ev| __ey.yield(*__ev) } }
   n's own Enumerator, which walks each, keeps the size. */
void enum_super_calls_again(Compiler *c, int id, int n, const char *mn) {
  NodeTable *nt = (NodeTable *)c->nt;
  int argc = 0; const int *av = nt_call_args(nt, n, &argc);
  if (nt_ref(nt, n, "block") >= 0 || !enum_blockless_enumerates(mn, argc) ||
      (argc && nt_is_nonpos_arg_kind(nt_kind(nt, av[0])))) return;
  int base = nt->count, arg = argc ? av[0] : -1, hold = -1, si = c->nscope[id];
  char held[64];
  if (arg >= 0) {
    snprintf(held, sizeof held, "__sea_%s", comp_node_tag(c, n));
    scope_local_intern(&c->scopes[si], held);
    hold = ast_lvar_write(nt, held, arg);
    nt_node_set_ref(nt, n, "arguments", te_args1(nt, ast_lvar_read(nt, held)));
  }
  int inner = nt_clone_subtree(nt, n);
  int sz = nt_new_node(nt, "LambdaNode");
  nt_node_set_ref(nt, sz, "body", te_stmts1(nt, te_call(nt, inner, "size", -1, -1)));
  int evrest = nt_new_node(nt, "RestParameterNode"); nt_node_set_str(nt, evrest, "name", "__ev");
  int ps = nt_new_node(nt, "ParametersNode"); nt_node_set_ref(nt, ps, "rest", evrest);
  int bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, bp, "parameters", ps);
  int step = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, step, "parameters", bp);
  nt_node_set_ref(nt, step, "body", te_stmts1(nt, te_yield_step(nt)));
  nt_node_set_str(nt, step, "enum_tramp", "1");
  int again = te_call(nt, nt_new_node(nt, "SelfNode"), mn, arg >= 0 ? te_args1(nt, ast_lvar_read(nt, held)) : -1, step);
  nt_set_ignore_visibility(nt, again, 1);
  int walk = nt_new_node(nt, "BlockNode");
  int ey = te_req_param(nt, "__ey"), wps = nt_new_node(nt, "ParametersNode"), wbp = nt_new_node(nt, "BlockParametersNode");
  nt_node_set_arr(nt, wps, "requireds", &ey, 1);
  nt_node_set_ref(nt, wbp, "parameters", wps);
  nt_node_set_ref(nt, walk, "parameters", wbp);
  nt_node_set_ref(nt, walk, "body", te_stmts1(nt, again));
  int en = te_call(nt, te_const(nt, "Enumerator"), "new", te_args1(nt, sz), walk);
  int shown = arg >= 0 ? ast_lvar_read(nt, held) : -1;
  te_enum_shows_call(nt, en, mn, &shown, argc);
  int body[2] = { hold >= 0 ? hold : en, en };
  int st = ast_stmts(nt, body, hold >= 0 ? 2 : 1);
  long long ln = nt_int(nt, n, "node_line", 0), fl = nt_int(nt, n, "node_file", 0);
  nt_node_reset(nt, n, "ParenthesesNode");
  if (ln) nt_node_set_int(nt, n, "node_line", ln);
  if (fl) nt_node_set_int(nt, n, "node_file", fl);
  nt_node_set_ref(nt, n, "body", st);
  static const char *const own[] = { "__ey", "__ev" };
  for (int i = 0; i < 2; i++) {
    LocalVar *lv = scope_local_intern(&c->scopes[si], own[i]);
    if (lv) lv->is_block_param = 1;
  }
  comp_stamp_nodes_from(c, base, id);
  if (!anh_has(&c->enum_again, mn)) anh_add(&c->enum_again, sp_xstrdup(mn));
}
/* Collect the statements `return enum_for(...)` (ef_names_own_method) of
   `node`, outside any block or nested definition, each as its StatementsNode
   and index there. Nothing in the method runs after such a return. */
static void ef_collect(const NodeTable *nt, int node, const char *dname,
                       int *stmts, int *idx, int *nout, int cap) {
  if (node < 0) return;
  NodeKind ty_k = nt_kind(nt, node);
  if (ty_k == NK_NONE) return;
  if (nt_is_class_mod_def_kind(ty_k) ||
      ty_k == NK_SingletonClassNode || ty_k == NK_BlockNode || ty_k == NK_LambdaNode) return;
  if (ty_k == NK_StatementsNode) {
    int n = 0; const int *body = nt_arr(nt, node, "body", &n);
    for (int k = 0; k < n && *nout < cap; k++) {
      if (nt_kind(nt, body[k]) != NK_ReturnNode) continue;
      int rc; const int *rv = nt_call_args(nt, body[k], &rc);
      if (rc == 1 && ef_names_own_method(nt, rv[0], dname)) {
        stmts[*nout] = node; idx[*nout] = k; (*nout)++;
      }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) ef_collect(nt, _ch, dname, stmts, idx, nout, cap); }
}

/* The class, module or `class << self` whose body def d is written in (`private def m` stands where its call does) */
static int def_enclosing(const NodeTable *nt, const int *par, int d) {
  if (par[d] >= 0 && nt_kind(nt, par[d]) == NK_ArgumentsNode) d = par[par[d]];
  int body = d >= 0 ? par[d] : -1;
  return body >= 0 ? par[body] : -1;
}
/* Does module `mod` say `extend self` in its body? */
static int module_extends_self(const NodeTable *nt, int mod) {
  int body = nt_ref(nt, mod, "body"), n = 0;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) != NK_CallNode || nt_ref(nt, st[i], "receiver") >= 0 || !sp_streq(nt_str(nt, st[i], "name"), "extend")) continue;
    int ac = 0; const int *av = nt_call_args(nt, st[i], &ac);
    if (ac == 1 && nt_kind(nt, av[0]) == NK_SelfNode) return 1;
  }
  return 0;
}
/* Is def d, written in module mod's body, a module function: under a bare `module_function` that no later visibility word
   ends, in one's argument (`module_function def m`), or named by one? Its self is the module, or the includer of the
   private copy, and a call on self reaches it from both. */
static int module_function_def(const NodeTable *nt, const int *par, int mod, int d) {
  int body = nt_ref(nt, mod, "body"), n = 0, on = 0, here = -1;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  const char *dn = nt_str(nt, d, "name");
  int held = par[d] >= 0 && nt_kind(nt, par[d]) == NK_ArgumentsNode ? par[par[d]] : d;
  for (int i = 0; i < n; i++) {
    if (st[i] == held) here = on;
    const char *w = nt_kind(nt, st[i]) == NK_CallNode && nt_ref(nt, st[i], "receiver") < 0 ? nt_str(nt, st[i], "name") : NULL;
    if (!w) continue;
    int ac = 0; const int *av = nt_call_args(nt, st[i], &ac);
    int mf = sp_streq(w, "module_function");
    if (!ac && (mf || visibility_of_name(w))) on = mf;
    for (int j = 0; mf && j < ac; j++) {
      const char *an = nt_kind(nt, av[j]) == NK_SymbolNode ? nt_str(nt, av[j], "value") : NULL;
      if (av[j] == d || (an && dn && sp_streq(an, dn))) return 1;
    }
  }
  return here > 0;
}
/* The method whose self call `id` is written in, when that self is a class or module; -1 for none. (A block may be run
   on another self.) */
static int class_self_def(const NodeTable *nt, const int *par, int id) {
  int d = par[id];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) {
    NodeKind k = nt_kind(nt, d);
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode || nt_is_class_or_mod_kind(k)) return -1;
    d = par[d];
  }
  if (d < 0) return -1;
  int recv = nt_ref(nt, d, "receiver"), encl = def_enclosing(nt, par, d);
  if (recv >= 0) return nt_kind(nt, recv) == NK_SelfNode ? d : -1;
  if (encl < 0) return -1;
  if (nt_kind(nt, encl) == NK_SingletonClassNode) return d;
  return nt_kind(nt, encl) == NK_ModuleNode && (module_extends_self(nt, encl) || module_function_def(nt, par, encl, d)) ? d : -1;
}
/* Is constant read `r` a class or module of the program with a class method m written in its body? */
static int const_class_defines(const NodeTable *nt, const int *par, int r, const char *m) {
  const char *cn = nt_str(nt, r, "name");
  if (!cn) return 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) if (sp_streq(nt_str(nt, w, "name"), cn)) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!sp_streq(nt_str(nt, d, "name"), m)) continue;
    int recv = nt_ref(nt, d, "receiver"), encl = def_enclosing(nt, par, d);
    if (encl < 0 || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode)) continue;
    if (recv < 0) {
      if (nt_kind(nt, encl) == NK_SingletonClassNode) encl = par[encl] >= 0 ? par[par[encl]] : -1;
      else if (nt_kind(nt, encl) != NK_ModuleNode || !(module_extends_self(nt, encl) || module_function_def(nt, par, encl, d))) continue;
    }
    if (encl < 0 || !nt_is_class_or_mod_kind(nt_kind(nt, encl))) continue;
    const char *dn = class_def_bare_name(nt, encl);
    if (dn && sp_streq(dn, cn)) return 1;
  }
  return 0;
}
/* `to_enum(:m, a)` on a class or module, in a method of its own or on its name (`Registry.to_enum(:m)`), that
   desugar_enum_for_with_args_at left: a class has no generator helper, so it becomes
     Enumerator.new { |__ey| self.m(a) { |*__ev| __ey.yield(*__ev) } } */
int desugar_class_to_enum(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count, *par = NULL;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!sp_streq(nm, "to_enum") && !sp_streq(nm, "enum_for")) || nt_int(nt, id, "te_written", 0) || nt_safe_nav(nt, id)) continue;
    int recv = nt_ref(nt, id, "receiver");
    int on_self = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    if (!on_self && nt_kind(nt, recv) != NK_ConstantReadNode) continue;
    if (!par) par = an_parent_map(nt);
    if (!par) break;
    int def = on_self ? class_self_def(nt, par, id) : -1;
    if (on_self && def < 0) continue;
    int size = te_size_block(nt, id), ac = 0; const int *av = nt_call_args(nt, id, &ac);
    const char *m = ac == 0 ? "each" : nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                    def >= 0 && te_method_name_read(nt, av[0]) ? nt_str(nt, def, "name") : NULL;
    if (!m || (!on_self && !const_class_defines(nt, par, recv, m))) continue;
    char *mname = sp_xstrdup(m);
    int line = nt_int(nt, id, "node_line", 0), base = nt->count;
    int walked = on_self ? nt_new_node(nt, "SelfNode") : nt_clone_subtree(nt, recv);
    int en = own_enum_rewrite(nt, id, mname, walked, size);
    if (en >= 0) {
      nt_node_set_int(nt, id, "te_size", 0);
      /* (it inspects as the call: `#<Enumerator: Registry:each>`, `#<Enumerator: Registry:pairs(1)>`, by the values the
         walk passes) */
      int wb = nt_ref(nt, nt_ref(nt, en, "block"), "body"), wn = 0;
      const int *ws = nt_arr(nt, wb, "body", &wn);
      int an = 0; const int *wa = wn > 0 ? nt_call_args(nt, ws[wn - 1], &an) : NULL;
      int *shown = sp_xmalloc(sizeof *shown * (size_t)(an + 1));
      for (int j = 0; j < an; j++) {
        wa = nt_call_args(nt, nt_arr(nt, wb, "body", &wn)[wn - 1], &an);
        shown[j] = nt_clone_subtree(nt, wa[j]);
      }
      te_enum_shows_call(nt, en, mname, shown, an);
      free(shown);
      if (!on_self) nt_node_set_ref(nt, en, "ene_insp_src", nt_clone_subtree(nt, recv));
      for (int j = base; j < nt->count; j++) if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
      changed = 1;
    }
    free(mname);
  }
  free(par);
  return changed;
}

/* `return enum_for(__method__, a, *rest) unless block_given?` in a method m
   that takes arguments, or in a class method (ruby/rdoc's
   RDoc::RI::Paths.each). The generator helper desugar_to_enum retargets to
   takes no arguments and lives on instances, so these were refused. When
   every argument can be read again (ef_stable_arg), the Enumerator makes the
   call itself:
     __ef_rest = rest.dup
     return Enumerator.new { |__ey|
       m(a, *__ef_rest) { |*__ev| Fiber.yield(__ev.length <= 1 ? __ev[0] : __ev) }
     }
   which re-runs m on self with the arguments enum_for was given, as CRuby's
   Enumerator does (the collapse is CRuby's ary2sv, as in the helper). A size
   block goes to Enumerator.new as its size, a lambda. The return keeps
   anything after it from writing what the block reads. */
int desugar_enum_for_with_args_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int def = id, changed = 0;
  const char *dn = nt_str(nt, def, "name");
  if (!dn) return 0;
  int drecv = nt_ref(nt, def, "receiver");
  int singleton = drecv >= 0 && nt_kind(nt, drecv) == NK_SelfNode;
  if (drecv >= 0 && !singleton) return 0;
  int stmts[8], sidx[8], nfound = 0;
  ef_collect(nt, nt_ref(nt, def, "body"), dn, stmts, sidx, &nfound, 8);
  if (nfound == 0) return 0;
  char *dname = sp_xstrdup(dn);   /* survives nt_new_node reallocs */
  int encl = def_enclosing(nt, lower_parents(c, lc), def);
  int in_sclass = !singleton && encl >= 0 && nt_kind(nt, encl) == NK_SingletonClassNode;
  singleton |= in_sclass;
  for (int k = 0; k < nfound; k++) {
    int sn = 0; const int *sbody = nt_arr(nt, stmts[k], "body", &sn);
    int ret = sbody[sidx[k]];
    int rc; const int *rv = nt_call_args(nt, ret, &rc);
    int ef = rv[0];
    int args = nt_ref(nt, ef, "arguments");
    int ac = 0; const int *av = nt_arr(nt, args, "arguments", &ac);
    /* the size: the block, or the lambda desugar_to_enum_size_blocks made it */
    int size = te_size_block(nt, ef), blk = size < 0 ? ef_size_block(nt, ef) : -1;
    if (size >= 0) ac--;
    /* an instance method's argumentless call is the helper's */
    if (ac <= 1 && !singleton) continue;
    /* (a to_enum of the program's own may answer it) */
    if ((ac == 0 || in_sclass || size >= 0 || blk >= 0) && nt_int(nt, ef, "te_written", 0)) continue;
    int fwd[16], nfwd = 0, ok = ac - 1 <= 16, splat = -1;
    for (int j = 1; j < ac && ok; j++) {
      if (!ef_stable_arg(c, def, av[j])) ok = 0;
      else {
        if (nt_kind(nt, av[j]) == NK_SplatNode) splat = av[j];
        fwd[nfwd++] = av[j];
      }
    }
    if (!ok) continue;
    if (blk >= 0) size = ast_builtin_lambda(nt, blk);
    /* *rest -> *__ef_rest, a copy taken before the return */
    int snap = -1;
    if (splat >= 0) {
      int rd = nt_ref(nt, splat, "expression");
      snap = te_lvwrite(nt, "__ef_rest", te_call(nt, rd, "dup", -1, -1));
      nt_node_set_ref(nt, splat, "expression", te_lvread(nt, "__ef_rest"));
    }
    int fargs = -1;
    if (nfwd > 0) {
      fargs = nt_new_node(nt, "ArgumentsNode");
      nt_node_set_arr(nt, fargs, "arguments", fwd, nfwd);
    }
    int fyield = te_yield_step(nt);
    /* m(args) { |*__ev| __ey.yield(*__ev) } */
    int evrest = nt_new_node(nt, "RestParameterNode"); nt_node_set_str(nt, evrest, "name", "__ev");
    int inner_params = nt_new_node(nt, "ParametersNode"); nt_node_set_ref(nt, inner_params, "rest", evrest);
    int inner_bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, inner_bp, "parameters", inner_params);
    int inner_blk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, inner_blk, "parameters", inner_bp);
    nt_node_set_ref(nt, inner_blk, "body", te_stmts1(nt, fyield));
    /* codegen wraps this block's proc in sp_proc_take_shape: walked by each
       with a block, the method reads that block's arity and parameters off it */
    nt_node_set_str(nt, inner_blk, "enum_tramp", "1");
    int mcall = te_call(nt, -1, dname, fargs, inner_blk);
    nt_set_ignore_visibility(nt, mcall, 1);   /* (as a written call on self: the method may be private) */
    /* Enumerator.new { |__ey| <mcall> } */
    int eyreq = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, eyreq, "name", "__ey");
    int outer_params = nt_new_node(nt, "ParametersNode"); nt_node_set_arr(nt, outer_params, "requireds", &eyreq, 1);
    int outer_bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, outer_bp, "parameters", outer_params);
    int outer_blk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, outer_blk, "parameters", outer_bp);
    nt_node_set_ref(nt, outer_blk, "body", te_stmts1(nt, mcall));
    /* rewrite the enum_for itself into Enumerator.new { |__ey| ... } */
    nt_node_set_str(nt, ef, "name", "new");
    nt_node_set_ref(nt, ef, "receiver", te_const(nt, "Enumerator"));
    nt_node_set_ref(nt, ef, "arguments", size >= 0 ? te_args1(nt, size) : -1);
    nt_node_set_int(nt, ef, "te_size", 0);
    nt_node_set_ref(nt, ef, "block", outer_blk);
    /* (it inspects as the call: `#<Enumerator: obj:m(1, 2)>`) */
    int kw = 0;
    for (int j = 0; j < nfwd; j++) kw |= nt_kind(nt, fwd[j]) == NK_KeywordHashNode;
    if (!kw) {
      int shown[16];
      for (int j = 0; j < nfwd; j++) shown[j] = nt_clone_subtree(nt, fwd[j]);
      te_enum_shows_call(nt, ef, dname, shown, nfwd);
    }
    if (snap >= 0) {   /* the copy goes just before the return */
      sbody = nt_arr(nt, stmts[k], "body", &sn);
      int *nb = sp_xmalloc(sizeof(int) * (size_t)(sn + 1));
      for (int j = 0, o = 0; j < sn; j++) {
        if (j == sidx[k]) nb[o++] = snap;
        nb[o++] = sbody[j];
      }
      nt_node_set_arr(nt, stmts[k], "body", nb, sn + 1);
      free(nb);
      /* a later return in the same statements moved down one */
      for (int j = k + 1; j < nfound; j++)
        if (stmts[j] == stmts[k] && sidx[j] > sidx[k]) sidx[j]++;
    }
    comp_grow_node_arrays(c);
    changed = 1;
  }
  free(dname);
  return changed;
}

/* Synthesize, on every class that defines an instance `#each` that yields, a
   helper method

       def __enum_to_a
         __enum_acc = []
         each { |__enum_e| __enum_acc << __enum_e }
         __enum_acc
       end

   so an `enum_for(:each)` rewritten to `__enum_to_a` materializes the receiver
   eagerly into an array (then map/select/to_a/... use the array path). The
   helper is a normal method whose body is inferred and emitted by the usual
   machinery; when `#each` is force-lowered the inlined `each { }` becomes a
   real call passing the block as a proc. Unused helpers are pruned by
   reachability, so this is inert for programs that never call enum_for/to_enum
   (the self-host compiler included). */
static int class_body_includes_enumerable(const Compiler *c, const NodeTable *nt, int id);
/* Does `class <ci>`'s body say `include Enumerable`? A builtin module has no
   class-table entry, so the AST is what records it (#3755). */
/* The names of the classes whose body includes Enumerable, from one walk of
   the ClassNodes; asked per enum call site (desugar_builtin_enum_calls,
   narrow_object_arrays), the walk of every node per ask was quadratic
   (rubys/roundhouse#72). Rebuilt whenever the node table changes. */
int an_class_includes_enumerable(Compiler *c, int ci) {
  const NodeTable *nt = c->nt;
  if (ci < 0 || ci >= c->nclasses) return 0;
  const char *cn = c->classes[ci].name;
  if (!cn) return 0;
  /* Keyed on the class declarations, not the table's version: the pass
     that asks most (desugar_builtin_enum_calls) rewrites nodes between asks,
     and a version key rebuilt the set once per rewrite -- K rebuilds of K
     classes (rubys in #5035). An include comes only from a class body, and
     no pass adds one to an existing body; a new class grows the table. */
  AnMainCaches *am = an_main_get(c);
  int ncls_now = c->nclasses;   /* not the kind list: asking it rebuilds the
                                    kind index after every rewrite */
  if (am->enum_cls.nt != nt || am->enum_cls.cnt != ncls_now) {
    anh_free(&am->enum_cls.h); memset(&am->enum_cls.h, 0, sizeof am->enum_cls.h);
    int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
    for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
      if (!class_def_is_class(nt, id) || !class_body_includes_enumerable(c, nt, id)) continue;
      const char *n = class_def_key(c, id);
      if (n && !anh_has(&am->enum_cls.h, n)) anh_add(&am->enum_cls.h, n);
    }
    am->enum_cls.nt = nt; am->enum_cls.cnt = ncls_now;
  }
  return anh_has(&am->enum_cls.h, cn);
}
/* Enumerable reaches class `ci` through itself, a superclass, or a module
   any of those includes (and a module it includes in turn). The minmax gate
   asks it once per call site; an_class_includes_enumerable alone sees only
   a class whose own body includes Enumerable. */
static int an_enum_reaches_v(Compiler *c, int ci, unsigned char *seen, int allow_may) {
  if (ci < 0 || ci >= c->nclasses || seen[ci]) return 0;
  seen[ci] = 1;
  for (int cur = ci; cur >= 0 && cur < c->nclasses; cur = c->classes[cur].parent) {
    if (an_class_includes_enumerable(c, cur)) return 1;
    int nmx = 0;
    const LrMixin *mx = elab_class_mixins(c, cur, &nmx);
    for (int i = 0; i < nmx; i++) {
      if (mx[i].kind != LR_INCLUDE && mx[i].kind != LR_PREPEND) continue;
      if (!allow_may && elab_mixin_may(c, &mx[i])) continue;
      if (mx[i].ref >= 0) {
        const char *mn = key_name(c, mx[i].ref);
        if (mn && sp_streq(mn, "Enumerable")) return 1;
      }
      int mi = elab_mixin_module(c, &mx[i]);
      if (mi >= 0 && an_enum_reaches_v(c, mi, seen, allow_may)) return 1;
    }
    const ClassInfo *kc = &c->classes[cur];
    for (int i = 0; i < kc->nincluded_mods; i++) {
      int mi = kc->included_mods[i], in_rec = 0;
      for (int j = 0; j < nmx; j++)
        if (mx[j].kind == LR_INCLUDE && elab_mixin_module(c, &mx[j]) == mi) { in_rec = 1; break; }
      if (!in_rec && an_enum_reaches_v(c, mi, seen, allow_may)) return 1;
    }
    for (int i = 0; i < kc->nprepended_mods; i++) {
      int mi = kc->prepended_mods[i], in_rec = 0;
      for (int j = 0; j < nmx; j++)
        if (mx[j].kind == LR_PREPEND && elab_mixin_module(c, &mx[j]) == mi) { in_rec = 1; break; }
      if (!in_rec && an_enum_reaches_v(c, mi, seen, allow_may)) return 1;
    }
    if (c->classes[cur].parent == cur) break;
  }
  return 0;
}
/* Tri-state Enumerable reachability: 1 definite, -1 conditional only, 0 never. */
int an_enum_reaches(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses) return 0;
  unsigned char *seen = sp_xcalloc((size_t)c->nclasses, 1);
  int r = an_enum_reaches_v(c, ci, seen, 0);
  if (!r) {
    memset(seen, 0, (size_t)c->nclasses);
    if (an_enum_reaches_v(c, ci, seen, 1)) r = -1;
  }
  free(seen);
  return r;
}

/* Does class ci have method name from Enumerable through the builtin class its chain stands on: a Hash subclass's
   map, not its select, which is Hash's own and walks the table whatever #each the subclass defines? */
/* (Range's to_a, entries and first(n) are Enumerable's on a subclass with an #each of its own: CRuby's call super,
   which walks that #each) */
static int an_range_sub_walks(Compiler *c, int k);
static int range_sub_enum_name(Compiler *c, int ci, const char *name) {
  return name && (sp_streq(name, "to_a") || sp_streq(name, "entries") || sp_streq(name, "first")) &&
         an_range_sub_walks(c, ci);
}
static int an_builtin_root_enum(Compiler *c, int ci, const char *name) {
  const char *owner = comp_builtin_owner(c, ci, name);
  return (owner && sp_streq(owner, "Enumerable")) || range_sub_enum_name(c, ci, name);
}
/* Is class k a subclass of Range (not a reopening of it) with an #each written below Range, which the Enumerable
   methods it has from Range then walk? */
int an_range_sub_own_each(Compiler *c, int k) {
  int self = 0;
  const char *root = comp_super_builtin_root(c, k, &self);
  if (!root || self || builtin_core_class_slot(root) != CORE_RANGE) return 0;
  int es = call_target(c, -1, k, "each", CT_METHODS, NULL);
  int rci = comp_core_class(c, CORE_RANGE);
  return es >= 0 && c->scopes[es].class_id >= 0 && c->scopes[es].class_id != rci &&
         !is_builtin_reopen(c->classes[c->scopes[es].class_id].name);
}
/* ...or with the program's #each of the reopened Range above it, which they walk as well */
static int an_range_sub_walks(Compiler *c, int k) {
  if (an_range_sub_own_each(c, k)) return 1;
  int self = 0, rci = comp_core_class(c, CORE_RANGE);
  const char *root = rci >= 0 && k != rci ? comp_super_builtin_root(c, k, &self) : NULL;
  if (!root || self || builtin_core_class_slot(root) != CORE_RANGE) return 0;
  int es = call_target(c, -1, k, "each", CT_METHODS, NULL);
  return es >= 0 && c->scopes[es].class_id == rci;
}
/* Is class k a subclass of Hash or Array (not a reopening of one), or of Range with an #each of its own? */
static int an_hash_or_array_subclass(Compiler *c, int k) {
  int self = 0;
  const char *root = comp_super_builtin_root(c, k, &self);
  int slot = root && !self ? builtin_core_class_slot(root) : -1;
  return slot == CORE_HASH || slot == CORE_ARRAY || an_range_sub_own_each(c, k);
}
/* Is ci a Hash or Array subclass with an #each of the program's? */
static int an_builtin_sub_each(Compiler *c, int ci) {
  return ci >= 0 && ci < c->nclasses && an_hash_or_array_subclass(c, ci) && call_target(c, -1, ci, "each", CT_METHODS, NULL) >= 0;
}
/* Is ci such a subclass with method name from Enumerable (an_builtin_root_enum) and an #each of the program's, which
   that method then walks? */
int an_builtin_root_enum_each(Compiler *c, int ci, const char *name) {
  return an_builtin_sub_each(c, ci) && an_builtin_root_enum(c, ci, name);
}
/* Is a super of name in Hash or Array subclass ci Enumerable's walk of the object itself: where the class has an #each
   of the program's, and in any Hash or Array subclass, whose object the builtin's own forms of those names do not take?
   So are an Array's take_while, drop_while and cycle, which are written as Enumerable's, over its own elements. */
int an_builtin_root_enum_super(Compiler *c, int ci, const char *name) {
  if (an_builtin_root_enum_each(c, ci, name)) return 1;
  if (comp_ary_is_hash(c, ci)) return an_builtin_root_enum(c, ci, name);
  if (!comp_ary_is_array_proper(c, ci) || (builtin_enum_name_index(name) < 0 && !sp_streq(name, "to_set"))) return 0;
  return an_builtin_root_enum(c, ci, name) ||
         (!an_builtin_sub_each(c, ci) && (sp_streq(name, "take_while") || sp_streq(name, "drop_while") || sp_streq(name, "cycle")));
}
/* Is ci such a subclass, and does the builtin it stands on define name itself (Array#find_index, Hash#any?), which
   walks the elements, not the subclass's #each? A name the builtin's tables do not hold (a helper of a builtin
   body) is no such name. */
int an_builtin_sub_own_each(Compiler *c, int ci, const char *name) {
  /* (a prepended Enumerable answers ahead of the builtin: its method walks the subclass's #each) */
  if (!(an_builtin_sub_each(c, ci) || an_range_sub_walks(c, ci)) || comp_enum_prepended(c, ci)) return 0;
  const char *owner = comp_builtin_owner(c, ci, name);
  return owner && !sp_streq(owner, "Enumerable");
}

/* ...at call id, which on a Range subclass's object walks the #each in some of the name's forms: `count { }`, `min(2)` */
int an_builtin_sub_own_call(Compiler *c, int id, int ci, const char *name) {
  return an_builtin_sub_own_each(c, ci, name) && !(an_range_sub_walks(c, ci) && an_range_uses_each(c, id, name));
}

/* Is ci an Array subclass, and name a method Array has, its own or Enumerable's? */
int an_array_sub_answers(Compiler *c, int ci, const char *name) {
  int self = 0;
  const char *root = ci >= 0 ? comp_super_builtin_root(c, ci, &self) : NULL;
  if (!root || self || !sp_streq(root, "Array")) return 0;
  const char *owner = builtin_super_owner(root, name, 0);
  return owner && (sp_streq(owner, "Array") || sp_streq(owner, "Enumerable"));
}

/* The test that both ends of the Range value r1 and r2 read are Integers */
static int range_ends_integer(NodeTable *nt, int r1, int r2) {
  int ends[2];
  for (int e = 0; e < 2; e++) {
    int ep = ast_call_args(nt, e ? r2 : r1, e ? "end" : "begin", NULL, 0);
    nt_mark_builtin_call(nt, ep);
    int integer = ast_const_read(nt, "Integer");
    ends[e] = ast_call_args(nt, ep, "is_a?", &integer, 1);
    nt_mark_builtin_call(nt, ends[e]);
  }
  return disp_choose(nt, ends[0], ends[1], nt_new_node(nt, "FalseNode"));
}
/* Call id, reached where no reopening of Enumerable has defined its name yet, runs the builtin's own: the builtins/ copy
   the call site it was made from has, if any */
static void an_enum_ahead_of_reopen(NodeTable *nt, int id, int site) {
  int own = (int)nt_int(nt, site, "enum_copy_own", -1);
  int copy = (int)nt_int(nt, id, "enum_copy", -1);
  if (copy < 0 || copy >= nt->count || !nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) return;
  nt_node_set_int(nt, id, "enum_copy", own);
  nt_node_set_int(nt, id, "enum_copy_own", -1);
  nt_node_set_int(nt, id, "enum_ahead", 1);
}
typedef enum { EG_MIXIN, EG_RANGE_SUM, EG_SUM_SEED, EG_RANGE_EACH, EG_VERSION, EG_REOPEN } EnumGuard;
/* Write a boxed reduce(:op), reduce(init, :op) or reduce(&:op) that Enumerable's own answers as its block form, the
   form the arms of the classes with Enumerable take (enum_stream_split) */
static void an_reduce_op_block(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !(sp_streq(nm, "reduce") || sp_streq(nm, "inject"))) return;
  int ac = 0, base = nt->count, blk = nt_ref(nt, id, "block");
  const int *av = nt_call_args(nt, id, &ac);
  int pass = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode;
  int sym = pass ? nt_ref(nt, blk, "expression") : blk < 0 && ac > 0 ? av[ac - 1] : -1;
  int n = pass ? ac : ac - 1;
  const char *op = sym >= 0 && nt_kind(nt, sym) == NK_SymbolNode ? nt_str(nt, sym, "value") : NULL;
  if (!op || n > 1 || !(is_arith_op(op) || is_int_bit_op(op))) return;
  int req[2], ps = nt_new_node(nt, "ParametersNode"), bp = nt_new_node(nt, "BlockParametersNode"), bl = nt_new_node(nt, "BlockNode");
  char pn[2][48];
  for (int i = 0; i < 2; i++) {
    snprintf(pn[i], sizeof pn[i], "__rop_%d_%d", i, id);
    req[i] = nt_new_node(nt, "RequiredParameterNode");
    nt_node_set_str(nt, req[i], "name", pn[i]);
  }
  int seed = n == 1 ? av[0] : -1, arg = ast_lvar_read(nt, pn[1]);
  int body = ast_call_args(nt, ast_lvar_read(nt, pn[0]), op, &arg, 1);
  nt_node_set_arr(nt, ps, "requireds", req, 2);
  nt_node_set_ref(nt, bp, "parameters", ps);
  nt_node_set_ref(nt, bl, "parameters", bp);
  nt_node_set_ref(nt, bl, "body", ast_stmts(nt, &body, 1));
  nt_node_set_ref(nt, id, "arguments", seed >= 0 ? ast_args(nt, &seed, 1) : -1);
  nt_node_set_ref(nt, id, "block", bl);
  comp_stamp_scope_from(c, base, id);
}
static int an_guard_enum_call(Compiler *c, int id, int recv, EnumGuard test) {
  NodeTable *nt = (NodeTable *)c->nt;
  int sc = id >= 0 && id < c->node_cap ? c->nscope[id] : -1;
  int k0 = nt->count;
  int native = -1, vcls = -1;
  RangeEachPlan live = RANGE_EACH_NATIVE;
  int cond = test == EG_RANGE_EACH ? cplan_range_each_guards(c, id, 0, &native, &live) : -1;
  if (test == EG_RANGE_EACH && cond < 0 && native < 0) return -1;
  if (test == EG_VERSION) {
    const char *on = nt_str(nt, id, "orig_name");
    vcls = ty_object_class(infer_type(c, recv));
    cond = comp_enum_ver_arm(nt, id, vcls) ? -1 : cplan_enum_version_guard(c, id, vcls, on ? on : nt_str(nt, id, "name"), EVG_BUILD);
    if (cond < 0) return -1;
  }
  const char *en = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nt_str(nt, id, "name");
  if (test == EG_REOPEN && (cond = cplan_enum_version_guard(c, id, -1, en, EVG_MODULE | EVG_BUILD)) < 0) return -1;
  int behind = test == EG_REOPEN || (test == EG_VERSION && cplan_enum_version_guard(c, id, -1, en, EVG_MODULE) >= 0);
  /* Dispatch sees the iterator after receiver and argument evaluation.
     A count argument can itself install or remove Range#each. */
  int *pre = NULL, np = test == EG_RANGE_EACH || test == EG_VERSION || test == EG_REOPEN ? sd_hold_call_operands(c, id, &pre, 0) : 0;
  if (np < 0) { free(pre); return -1; }
  int ac = 0;
  const int *av = nt_call_args(nt, id, &ac);
  int seed = (test == EG_RANGE_SUM || test == EG_SUM_SEED) && ac == 1 && infer_type(c, av[0]) == TY_POLY ? av[0] : -1;
  int seed_write = -1;
  NodeKind rk = nt_kind(nt, recv);
  int held = np > 0 || seed >= 0 || (!nt_is_lvar_or_ivar_read_kind(rk) && rk != NK_SelfNode && rk != NK_ConstantReadNode);
  char hn[48];
  snprintf(hn, sizeof hn, "__enum_guard_%d", id);
  if (held && sc >= 0 && sc < c->nscopes) scope_local_intern(&c->scopes[sc], hn);
  int lowered = nt_clone_subtree(nt, id), kept = nt_clone_subtree(nt, id);
  if (lowered < 0 || kept < 0) { free(pre); return -1; }
  if (test == EG_RANGE_SUM || test == EG_MIXIN) nt_node_set_int(nt, kept, "enum_guard_skip", 1);
  int write = -1;
  if (held) {
    write = ast_lvar_write(nt, hn, recv);
    /* Retire the cloned operands before replacing them. Detached reads
       of an outer guard's holder have no dominating assignment. */
    nt_subtree_blank(nt, nt_ref(nt, lowered, "receiver"));
    nt_subtree_blank(nt, nt_ref(nt, kept, "receiver"));
    nt_node_set_ref(nt, lowered, "receiver", ast_lvar_read(nt, hn));
    nt_node_set_ref(nt, kept, "receiver", ast_lvar_read(nt, hn));
  }
  if (behind) an_enum_ahead_of_reopen(nt, kept, kept);
  int op_block = test == EG_REOPEN && infer_type(c, recv) == TY_POLY;
  if (test == EG_REOPEN) {
    int cp = (int)nt_int(nt, lowered, "enum_copy", -1);
    nt_node_set_int(nt, lowered, "enum_reopen_ran", enum_def_supers(nt, cp) ? 2 : 1);
  } else if (test == EG_VERSION) {
    nt_node_set_int(nt, lowered, "enum_ver_arm", EVA_MARK(EVA_OWN, vcls));
    nt_node_set_int(nt, kept, "enum_ver_arm", EVA_MARK(EVA_ENUM, vcls));
  } else if (test == EG_RANGE_EACH) {
    nt_node_set_int(nt, lowered, "range_each_arm", cond < 0 ? RANGE_EACH_NATIVE : RANGE_EACH_MISSING);
    nt_node_set_int(nt, kept, "range_each_arm", live);
    if (cond < 0) cond = native;
    else if (native >= 0) {
      int builtin = nt_clone_subtree(nt, kept);
      nt_node_set_int(nt, builtin, "range_each_arm", RANGE_EACH_NATIVE);
      kept = disp_choose(nt, native, builtin, kept);
    }
  } else if (test == EG_RANGE_SUM || test == EG_SUM_SEED) {
    if (test == EG_RANGE_SUM) {
      int obj = held ? ast_lvar_read(nt, hn) : nt_clone_subtree(nt, recv);
      /* (a subclass's object holds its Range, of any kind of ends; and a variable's may yet widen to a boxed one) */
      if (ty_is_object(infer_type(c, recv)) || nt_kind(nt, recv) == NK_LocalVariableReadNode)
        cond = disp_choose(nt, range_ends_integer(nt, obj, nt_clone_subtree(nt, obj)), nt_new_node(nt, "FalseNode"), nt_new_node(nt, "TrueNode"));
      else {
        cond = ast_call_args(nt, -1, "__range_sum_walk", &obj, 1);
        nt_mark_builtin_call(nt, cond);
      }
    }
    if (seed >= 0) {
      char sn[48];
      snprintf(sn, sizeof sn, "__enum_seed_%d", id);
      scope_local_intern(comp_scope_of(c, id), sn);
      seed_write = ast_lvar_write(nt, sn, seed);
      int a = ast_lvar_read(nt, sn), b = ast_lvar_read(nt, sn);
      nt_subtree_blank(nt, nt_ref(nt, lowered, "arguments"));
      nt_subtree_blank(nt, nt_ref(nt, kept, "arguments"));
      nt_node_set_ref(nt, lowered, "arguments", ast_args(nt, &a, 1));
      nt_node_set_ref(nt, kept, "arguments", ast_args(nt, &b, 1));
      int integer = ast_const_read(nt, "Integer");
      int test_seed = ast_call_args(nt, ast_lvar_read(nt, sn), "is_a?", &integer, 1);
      nt_mark_builtin_call(nt, test_seed);
      if (test == EG_SUM_SEED) {
        int flt = ast_const_read(nt, "Float");
        int floating = ast_call_args(nt, ast_lvar_read(nt, sn), "is_a?", &flt, 1);
        nt_mark_builtin_call(nt, floating);
        cond = disp_choose(nt, test_seed, nt_new_node(nt, "TrueNode"), floating);
        nt_node_set_int(nt, lowered, "enum_numeric_seed", 1);
        nt_node_set_int(nt, kept, "enum_object_seed", 1);
      }
      else cond = disp_choose(nt, test_seed, cond, nt_new_node(nt, "TrueNode"));
    }
    if (test == EG_RANGE_SUM) nt_node_set_int(nt, lowered, "enum_guard_walk", 1);
  } else {
    int enm = ast_const_read(nt, "Enumerable");
    /* is_a? narrows the value assigned by its receiver. A Range guard
       instead reads the typed local after the assignment has completed. */
    cond = ast_call_args(nt, held ? write : nt_clone_subtree(nt, recv), "is_a?", &enm, 1);
  }
  int then = nt_new_node(nt, "StatementsNode"), other = nt_new_node(nt, "StatementsNode");
  int els = nt_new_node(nt, "ElseNode");
  nt_node_set_arr(nt, then, "body", &lowered, 1);
  nt_node_set_arr(nt, other, "body", &kept, 1);
  nt_node_set_ref(nt, els, "statements", other);
  int branch = id;
  if (held && test != EG_MIXIN) {
    branch = nt_new_node(nt, "IfNode");
    pre = sp_xrealloc(pre, sizeof(int) * (size_t)(np + 3));
    if (np) memmove(pre + 1, pre, sizeof(int) * (size_t)np);
    pre[0] = write;
    if (seed_write >= 0) pre[++np] = seed_write;
    pre[++np] = branch;
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", ast_stmts(nt, pre, np + 1));
  } else nt_node_reset_keep_loc(nt, id, "IfNode");
  free(pre);
  nt_node_set_ref(nt, branch, "predicate", cond);
  nt_node_set_ref(nt, branch, "statements", then);
  nt_node_set_ref(nt, branch, "subsequent", els);
  comp_grow_node_arrays(c);
  for (int k = k0; k < nt->count; k++) c->nscope[k] = sc;
  if (op_block) an_reduce_op_block(c, kept);
  return lowered;
}
/* See analyze_internal.h. */
int an_guard_enum_reopen(Compiler *c, int id, int recv) {
  TyKind rt = infer_type(c, recv);
  return an_guard_enum_call(c, id, recv, ty_is_object(rt) && comp_enum_reaches(c, ty_object_class(rt)) ? EG_VERSION : EG_REOPEN);
}
int an_guard_range_each(Compiler *c, int id, int recv) {
  return an_guard_enum_call(c, id, recv, EG_RANGE_EACH);
}
/* Does the constant mn name Enumerable, itself or through a chain of constant aliases (`Enum = Enumerable`)? */
static int names_enumerable(const Compiler *c, const char *mn) {
  for (int d = 0; mn && d < 16; d++) {
    if (sp_streq(mn, "Enumerable")) return 1;
    mn = const_alias_source((Compiler *)c, mn);
  }
  return 0;
}
static int class_body_includes_enumerable(const Compiler *c, const NodeTable *nt, int id) {
  int body = class_def_body(nt, id);
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int k = 0; k < bn; k++) {
    if (nt_kind(nt, bb[k]) != NK_CallNode) continue;
    const char *nm = nt_str(nt, bb[k], "name");
    if (!nm || !sp_streq(nm, "include") || nt_ref(nt, bb[k], "receiver") >= 0) continue;
    int n2; const int *av = nt_call_args(nt, bb[k], &n2);
    for (int j = 0; j < n2; j++) {
      if (names_enumerable(c, key_name(c, av[j]))) return 1;
    }
  }
  return 0;
}

/* The block forms of these Enumerable methods on a class with an #each run
   the block as each element is yielded, as CRuby's do: the side effects of
   #each and of the block interleave, and a raise in the block stops #each
   where it is. The materialized array (__enum_to_a) ran #each to its end
   first. Each is a helper synthesized on the class (synth_enum_stream),
   which the call is renamed onto (desugar_enum_method_recv). */
enum { ES_SELECT, ES_REJECT, ES_MAP, ES_EACH_SLICE, ES_EACH_CONS, ES_INJECT, ES_SUM, ES_SUM_INIT,
       ES_SORT_BY, ES_EACH_ENTRY, ES_TO_H, ES_UNIQ, ES_ZIP, ES_MIN, ES_MAX, ES_MINMAX, ES_RANGE_FIRST, ES_SUM_OBJECT,
       ES_SUM_VALUES, ES_SUM_VALUES_INIT, ES_SUM_VALUES_OBJECT, ES_EACH_WITH_INDEX, ES_EACH_RAW, ES_EACH_ONE,
       ES_ANY, ES_ALL, ES_NONE, ES_ONE, ES_ANY_OF, ES_ALL_OF, ES_NONE_OF, ES_ONE_OF, ES_N };
static const char *const enum_stream_helper_names[ES_N] = {
  "__enum_s_select", "__enum_s_reject", "__enum_s_map", "__enum_s_each_slice", "__enum_s_each_cons",
  "__enum_s_inject", "__enum_s_sum", "__enum_s_sum_init", "__enum_s_sort_by", "__enum_s_each_entry",
  "__enum_s_to_h", "__enum_s_uniq", "__enum_s_zip", "__enum_s_min", "__enum_s_max", "__enum_s_minmax", "__enum_s_range_first", "__enum_s_sum_object",
  "__enum_s_sum_values", "__enum_s_sum_values_init", "__enum_s_sum_values_object", "__enum_s_each_with_index", "__enum_s_each_raw", "__enum_s_each_one",
  "__enum_s_any", "__enum_s_all", "__enum_s_none", "__enum_s_one", "__enum_s_any_of", "__enum_s_all_of", "__enum_s_none_of", "__enum_s_one_of" };
/* The arguments the helper of each kind takes */
static const int enum_stream_nargs[ES_N] = { 0, 0, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0, 0,
                                             0, 0, 0, 0, 1, 1, 1, 1 };
/* The names served, with their kinds; a name may serve two kinds by its
   argument count (sum, sum(init)). inject and reduce with no argument, and
   the methods builtins/enumerable.rb defines, walk #each there
   (enum_stream_builtin_walk). */
static const struct { const char *name; int kind; } enum_stream_rows[] = {
  { "select", ES_SELECT }, { "filter", ES_SELECT }, { "find_all", ES_SELECT },
  { "reject", ES_REJECT }, { "map", ES_MAP }, { "collect", ES_MAP },
  { "each_slice", ES_EACH_SLICE }, { "each_cons", ES_EACH_CONS },
  { "inject", ES_INJECT }, { "reduce", ES_INJECT }, { "sum", ES_SUM }, { "sum", ES_SUM_INIT },
  { "sort_by", ES_SORT_BY }, { "each_entry", ES_EACH_ENTRY }, { "to_h", ES_TO_H },
  { "uniq", ES_UNIQ }, { "zip", ES_ZIP }, { "min", ES_MIN }, { "max", ES_MAX }, { "minmax", ES_MINMAX },
  { "any?", ES_ANY }, { "any?", ES_ANY_OF }, { "all?", ES_ALL }, { "all?", ES_ALL_OF },
  { "none?", ES_NONE }, { "none?", ES_NONE_OF }, { "one?", ES_ONE }, { "one?", ES_ONE_OF },
  { NULL, 0 } };
/* any?, all?, none? and one? given no block: of the elements themselves, or of a pattern (_OF). Their helpers stop
   #each at the element that settles the answer, and take no block; the block form walks #each in builtins/enumerable.rb */
static int enum_stream_asks(int kind) { return kind >= ES_ANY && kind <= ES_ONE_OF; }
/* The helper serving a call named nm given argc arguments, with a block or not (ES_*), -1 for none */
static int enum_stream_kind(const char *nm, int argc, int block) {
  for (int i = 0; nm && enum_stream_rows[i].name; i++) {
    int kind = enum_stream_rows[i].kind;
    if (sp_streq(nm, enum_stream_rows[i].name) && enum_stream_nargs[kind] == argc && !(enum_stream_asks(kind) && block))
      return kind;
  }
  return -1;
}
/* See analyze_internal.h. */
int an_enum_stream_behind(Compiler *c, const Scope *s) {
  int k = s->class_id;
  if (k < 0 || s->is_cmethod || !c->classes[k].is_singleton_of || c->classes[k].parent < 0) return -1;
  if (s->is_proc_form && s->pf_source > 0 && s->pf_source <= c->nscopes) s = &c->scopes[s->pf_source - 1];
  int par = c->classes[k].parent, kind = s->name ? enum_stream_kind(s->name, s->nparams, 1) : -1;
  if (kind < 0 || !comp_enum_reaches(c, par) || !comp_enum_answers_first(c, -1, par, s->name)) return -1;
  return call_target(c, -1, par, enum_stream_helper_names[kind], CT_METHODS | CT_SHARED, NULL);
}
static int an_behind_on(Compiler *c, const Scope *s, int own) {
  int k = s->class_id;
  if (k < 0 || s->is_cmethod || !s->name || !c->classes[k].is_singleton_of || c->classes[k].parent < 0) return -1;
  int blk = s->is_proc_form || (s->blk_param && s->blk_param[0]);
  if (s->is_proc_form && s->pf_source > 0 && s->pf_source <= c->nscopes) s = &c->scopes[s->pf_source - 1];
  char name[96];
  int n = snprintf(name, sizeof name, MIXIN_BEHIND_FMT, s->nparams, blk || s->yields, s->name);
  return n >= (int)sizeof name ? -1
       : own ? call_target(c, -1, k, name, CT_OWN | CT_SHARED, NULL)
       : call_target(c, -1, c->classes[k].parent, name, CT_METHODS | CT_SHARED, NULL);
}
/* See analyze_internal.h. */
int an_mixin_behind(Compiler *c, const Scope *s) {
  int pm = an_own_behind(c, s);
  return pm >= 0 ? pm : an_behind_on(c, s, 0);
}
/* See analyze_internal.h. */
int an_own_behind(Compiler *c, const Scope *s) {
  int pm = an_behind_on(c, s, 1);
  return pm >= 0 && call_target(c, -1, c->classes[s->class_id].parent, s->name, CT_METHODS | CT_SHARED, NULL) >= 0 ? pm : -1;
}
/* The methods builtins/enumerable.rb walks #each for, and what each takes of
   a yield of several values: the Array of them as one element (EW_ONE), or
   the values as yielded, which it hands its block (EW_RAW). The definition's
   walk takes one value, so on an #each that yields several it is bound to
   the class (enum_copy_each_bind). lo, hi: the argument counts of the block
   form that a receiver of a known class walks too (enum_stream_builtin_walk);
   hi -1 for one that reaches the walk only on a boxed receiver. */
static const struct { const char *name; int lo, hi, takes; } enum_walk_rows[] = {
  { "each_with_object", 1, 1, EW_ONE }, { "partition", 0, 0, EW_ONE }, { "group_by", 0, 0, EW_ONE },
  { "min_by", 0, 1, EW_ONE }, { "max_by", 0, 1, EW_ONE }, { "minmax_by", 0, 0, EW_ONE }, { "minmax", 0, 0, EW_ONE },
  { "filter_map", 0, 0, EW_RAW }, { "flat_map", 0, 0, EW_RAW }, { "collect_concat", 0, 0, EW_RAW },
  { "count", 0, 0, EW_RAW }, { "any?", 0, 0, EW_RAW }, { "all?", 0, 0, EW_RAW }, { "none?", 0, 0, EW_RAW }, { "one?", 0, 0, EW_RAW },
  { "cycle", 0, 1, EW_ONE }, { "drop_while", 0, 0, EW_ONE }, { "inject", 0, 0, EW_ONE }, { "reduce", 0, 0, EW_ONE },
  { "find", 0, -1, EW_ONE }, { "tally", 0, -1, EW_ONE }, { "grep", 0, -1, EW_ONE }, { "grep_v", 0, -1, EW_ONE },
  { "each_with_index", 0, -1, EW_ONE }, { "take_while", 0, -1, EW_RAW }, { "find_index", 0, -1, EW_RAW },
  { NULL, 0, 0, EW_NONE } };
static int enum_walk_row(const char *nm) {
  for (int i = 0; nm && enum_walk_rows[i].name; i++) if (sp_streq(nm, enum_walk_rows[i].name)) return i;
  return -1;
}
/* The name a send of literal names calls in the end (`send(:send, :map)` is
   a call of map), with *an the arguments left for it; NULL for another call */
static const char *enum_send_name(const NodeTable *nt, int id, int *an) {
  const char *nm = nt_str(nt, id, "name");
  int ac = 0, at = 0; const int *av = call_args(nt, id, &ac);
  while (nm && is_send_family(nm)) {
    if (at >= ac) return NULL;
    nm = an_literal_name(nt, av[at++]);
  }
  *an = ac - at;
  return at ? nm : NULL;
}
/* The calls of `nm` the scans below read: the written ones, then the sends of
   it by a literal name, which become calls of it only after the helpers are
   made (desugar_implicit_send, desugar_public_send_recv). The one after `id`,
   or the first for -1, with *an its argument count; -1 past the last */
static int enum_call_next(Compiler *c, const char *nm, int id, int *an) {
  static const char *const sends[] = { "send", "__send__", "public_send" };
  int k = -1;
  if (id >= 0) {
    const char *was = nt_str(c->nt, id, "name");
    for (int i = 0; i < 3; i++) if (was && sp_streq(was, sends[i])) k = i;
    id = an_calls_named_next(id);
  }
  else id = an_calls_named_first(c, nm);
  for (;;) {
    for (; id >= 0; id = an_calls_named_next(id)) {
      if (k < 0) { call_args(c->nt, id, an); return id; }
      const char *to = enum_send_name(c->nt, id, an);
      if (to && sp_streq(to, nm)) return id;
    }
    if (++k >= 3) return -1;
    id = an_calls_named_first(c, sends[k]);
  }
}
/* The helpers the walks of the methods the program calls are bound through,
   a bit per ES_* kind, for a class whose #each yields several values: of a
   call with a block, or of one whose definition walks without one too */
static unsigned enum_walk_wanted(Compiler *c) {
  static const char *const blockless[] = { "tally", "grep", "grep_v", "minmax", NULL };
  unsigned want = 0;
  for (int i = 0; enum_walk_rows[i].name; i++) {
    unsigned bit = 1u << (enum_walk_rows[i].takes == EW_ONE ? ES_EACH_ONE : ES_EACH_RAW);
    int any = str_in(enum_walk_rows[i].name, blockless);
    int an = 0;
    for (int id = -1; !(want & bit) && (id = enum_call_next(c, enum_walk_rows[i].name, id, &an)) >= 0; )
      if (any || nt_ref(c->nt, id, "block") >= 0) want |= bit;
  }
  return want;
}
/* Enumerable's methods that hand their arguments to #each (CRuby's
   enum_to_a, enum_to_h, enum_each_entry, enum_each_with_index,
   enum_reverse_each): `obj.to_a(3)` runs `obj.each(3)` */
static const char *const enum_each_args_names[] = {
  "to_a", "entries", "to_h", "each_entry", "each_with_index", "reverse_each", NULL };
int enum_each_args_name(const char *nm) { return nm && str_in(nm, enum_each_args_names); }
/* The streaming helper (synth_enum_stream) that serves the block form of
   one of them given arguments, which it hands to #each: the block runs as
   each element is yielded (each_entry, each_with_index, to_h); -1 for one
   that has none (to_a, entries and reverse_each collect the elements first
   in CRuby too) */
static int enum_each_args_stream_kind(const char *nm) {
  return !nm ? -1 : sp_streq(nm, "each_entry") ? ES_EACH_ENTRY : sp_streq(nm, "to_h") ? ES_TO_H :
         sp_streq(nm, "each_with_index") ? ES_EACH_WITH_INDEX : -1;
}
/* Of these, the ones whose Enumerator, made without a block, walks #each only as it is read: the call goes to a
   generator that hands #each the argument (__to_args_enum#each) */
static int enum_each_args_lazy(const char *nm) { return nm && (sp_streq(nm, "each_with_index") || sp_streq(nm, "each_entry")); }
/* Whether a call of one of them passes an argument (the collector that
   forwards them, __enum_to_a_args); *fwd, a bit per ES_* kind, the
   streaming helpers such calls with a block literal take */
static int enum_each_args_wanted(Compiler *c, unsigned *fwd) {
  int any = 0;
  *fwd = 0;
  for (int i = 0; enum_each_args_names[i]; i++)
    for (int id = -1, an = 0; (id = enum_call_next(c, enum_each_args_names[i], id, &an)) >= 0; ) {
      if (an == 0) continue;
      any = 1;
      int blk = nt_ref(c->nt, id, "block"), kind = enum_each_args_stream_kind(enum_each_args_names[i]);
      if (kind >= 0 && blk >= 0 && nt_kind(c->nt, blk) == NK_BlockNode) *fwd |= 1u << kind;
    }
  return any;
}
/* The helpers a call of the program asks for, a bit per ES_* kind: a call
   of one of the names with a block and the helper's argument count */
static unsigned enum_stream_wanted(Compiler *c) {
  unsigned want = 0;
  for (int i = 0; enum_stream_rows[i].name; i++) {
    const char *nm = enum_stream_rows[i].name;
    if (i > 0 && sp_streq(nm, enum_stream_rows[i - 1].name)) continue;   /* (its calls read once) */
    for (int id = -1, an = 0; (id = enum_call_next(c, nm, id, &an)) >= 0; ) {
      int blk = nt_ref(c->nt, id, "block");
      int kind = enum_stream_kind(nm, an, blk >= 0);
      if (kind < 0 || (!enum_stream_asks(kind) &&
                       (blk < 0 || (nt_kind(c->nt, blk) != NK_BlockNode && nt_kind(c->nt, blk) != NK_BlockArgumentNode)))) continue;
      want |= 1u << kind;
      if (kind == ES_SUM_INIT) want |= 1u << ES_SUM_OBJECT;
    }
  }
  return want;
}
/* The block parameters that take what #each yields: |__enum_e, __enum_e1, ...|
   for a yield of a fixed count, |*__enum_e| for a packed class */
static int es_block_params(NodeTable *nt, int yarity, int packed) {
  int params = nt_new_node(nt, "ParametersNode");
  if (packed) {
    int rest = nt_new_node(nt, "RestParameterNode");
    nt_node_set_str(nt, rest, "name", "__enum_e");
    nt_node_set_ref(nt, params, "rest", rest);
  }
  else {
    int eps[8];
    for (int q = 0; q < yarity; q++) {
      char en[16];
      if (q == 0) snprintf(en, sizeof en, "__enum_e");
      else snprintf(en, sizeof en, "__enum_e%d", q);
      eps[q] = nt_new_node(nt, "RequiredParameterNode");
      nt_node_set_str(nt, eps[q], "name", en);
    }
    nt_node_set_arr(nt, params, "requireds", eps, yarity);
  }
  int bparams = nt_new_node(nt, "BlockParametersNode");
  nt_node_set_ref(nt, bparams, "parameters", params);
  return bparams;
}
/* A call a helper makes for its own bookkeeping (its accumulator's <<, an index's +), which CRuby's C does without a
   method call: never a method the program defines */
static int es_own(NodeTable *nt, int recv, const char *name, int args) {
  int call = te_call(nt, recv, name, args, -1);
  nt_mark_builtin_call(nt, call);
  return call;
}
/* What #each yielded as the one element Enumerable sees (as __enum_to_a
   pushes it), or (raw) the arguments of a yield that hands the values on as
   yielded */
static int es_elem(NodeTable *nt, int yarity, int packed, int raw) {
  int reads[8];
  if (packed && raw) {
    int sp = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, sp, "expression", te_lvread(nt, "__enum_e"));
    return te_args1(nt, sp);
  }
  if (packed) {
    int len = es_own(nt, te_lvread(nt, "__enum_e"), "length", -1);
    int cmp = es_own(nt, len, "<=", te_args1(nt, nt_new_int(nt, 1)));
    int first = es_own(nt, te_lvread(nt, "__enum_e"), "[]", te_args1(nt, nt_new_int(nt, 0)));
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, te_lvread(nt, "__enum_e")));
    int v = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, v, "predicate", cmp);
    nt_node_set_ref(nt, v, "statements", te_stmts1(nt, first));
    nt_node_set_ref(nt, v, "subsequent", els);
    return v;
  }
  for (int q = 0; q < yarity; q++) {
    char en[16];
    if (q == 0) snprintf(en, sizeof en, "__enum_e");
    else snprintf(en, sizeof en, "__enum_e%d", q);
    reads[q] = te_lvread(nt, en);
  }
  if (raw) {
    int args = nt_new_node(nt, "ArgumentsNode");
    nt_node_set_arr(nt, args, "arguments", reads, yarity);
    return args;
  }
  return yarity == 1 ? reads[0] : ast_array(nt, reads, yarity);
}
/* `*__enum_args, **__enum_kw`: the arguments a helper that takes them for
   #each hands on to it, and the parameters that take them */
static int es_fwd_args(NodeTable *nt) {
  int fa[2];
  fa[0] = nt_new_node(nt, "SplatNode");
  nt_node_set_ref(nt, fa[0], "expression", te_lvread(nt, "__enum_args"));
  int dsplat = nt_new_node(nt, "AssocSplatNode");
  nt_node_set_ref(nt, dsplat, "value", te_lvread(nt, "__enum_kw"));
  fa[1] = nt_new_node(nt, "KeywordHashNode");
  nt_node_set_arr(nt, fa[1], "elements", &dsplat, 1);
  return ast_args(nt, fa, 2);
}
static int es_fwd_params(NodeTable *nt) {
  int rest = nt_new_node(nt, "RestParameterNode");
  nt_node_set_str(nt, rest, "name", "__enum_args");
  int krest = nt_new_node(nt, "KeywordRestParameterNode");
  nt_node_set_str(nt, krest, "name", "__enum_kw");
  int params = nt_new_node(nt, "ParametersNode");
  nt_node_set_ref(nt, params, "rest", rest);
  nt_node_set_ref(nt, params, "keyword_rest", krest);
  return params;
}
static int es_yield(NodeTable *nt, int args) {
  int y = nt_new_node(nt, "YieldNode");
  if (args >= 0) nt_node_set_ref(nt, y, "arguments", args);
  return y;
}
static int es_if(NodeTable *nt, int pred, const int *then, int nthen) {
  int n = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, n, "predicate", pred);
  nt_node_set_ref(nt, n, "statements", ast_stmts(nt, then, nthen));
  return n;
}
static int es_if_else(NodeTable *nt, int pred, const int *then, int nthen, const int *other, int nother) {
  int n = es_if(nt, pred, then, nthen), els = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, els, "statements", ast_stmts(nt, other, nother));
  nt_node_set_ref(nt, n, "subsequent", els);
  return n;
}
static int es_acc_size_is(NodeTable *nt, const char *op, int rhs) {
  int sz = es_own(nt, te_lvread(nt, "__enum_acc"), "size", -1);
  return es_own(nt, sz, op, te_args1(nt, rhs));
}
/* `raise ArgumentError, msg if __enum_n <= 0`: CRuby checks the size before
   it calls #each */
static int es_size_check(NodeTable *nt, const char *op, const char *msg) {
  int le = es_own(nt, te_lvread(nt, "__enum_n"), op, te_args1(nt, nt_new_int(nt, 0)));
  int ra[2] = { te_const(nt, "ArgumentError"), nt_new_str_like(nt, -1, msg) };
  int rargs = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, rargs, "arguments", ra, 2);
  int rs = te_call(nt, -1, "raise", rargs, -1);
  return es_if(nt, le, &rs, 1);
}
/* Synthesize, on class ci (its #each yields yarity values, or is packed),
   the helpers of the kinds in want:

     def __enum_s_select                     def __enum_s_map
       __enum_acc = []                         __enum_acc = []
       each { |e| __enum_v = e                 each { |e| __enum_acc << yield(e) }
         __enum_acc << __enum_v if yield(__enum_v) }   __enum_acc
       __enum_acc                            end
     end

     def __enum_s_each_slice(__enum_n)       def __enum_s_each_cons(__enum_n)
       raise ArgumentError, ... if __enum_n <= 0   raise ArgumentError, ... if __enum_n <= 0
       __enum_acc = []                         __enum_acc = []
       each { |e| __enum_acc << e              each { |e|
         if __enum_acc.size == __enum_n          __enum_acc.shift if __enum_acc.size == __enum_n
           __enum_s = __enum_acc                 __enum_acc << e
           __enum_acc = []                       yield(__enum_acc.dup) if __enum_acc.size == __enum_n }
           yield(__enum_s)                     self
         end }                               end
       yield(__enum_acc) if __enum_acc.size > 0
       self
     end

   (__enum_s_reject is select with the test inverted.) The others, where v
   is the element, run the block as #each yields and keep what the answer
   needs:

     inject(n)   acc = n; each { acc = yield(acc, v) }; acc
     sum         acc = []; each { acc << yield(v) }; acc.sum (sum(n): acc.sum(n))
     sort_by     acc = []; k = []; each { acc << v; k << yield(v) }
                 (0...acc.size).sort_by { |j| k[j] }.map { |j| acc[j] }
     each_entry  each { yield(v); nil }; self (each_one: yield(v), each_raw: yield(e))
     to_h        acc = []; each { acc << yield(e) }; acc.to_h
     uniq        acc = []; h = {}
                 each { k = yield(e); if !h.key?(k) then h[k] = true; acc << v end }; acc
     zip(n)      z = n.to_a; i = 0; each { yield([v, z[i]]); i = i + 1 }; nil
     min, max    f = false; acc = nil
                 each { if f then acc = v if yield(v, acc) < 0 (max: > 0;
                                  a nil answer raises, es_keep_if)
                        else acc = v; f = true end }; acc
     minmax      as min, with k the greatest beside acc; [acc, k] (for an #each
                 that yields one value, builtins/enumerable.rb's own walk)

   sum adds what the block answered as Array#sum does, and to_h pairs them
   as Array#to_h does, past the walk. map, to_h and uniq hand their block
   the values as #each yielded them (e); the others the one element
   Enumerable packs them into. Unused helpers prune by reachability. */
static int es_block1(NodeTable *nt, const char *pname, int body) {
  int p = nt_new_node(nt, "RequiredParameterNode");
  nt_node_set_str(nt, p, "name", pname);
  int params = nt_new_node(nt, "ParametersNode");
  nt_node_set_arr(nt, params, "requireds", &p, 1);
  int bparams = nt_new_node(nt, "BlockParametersNode");
  nt_node_set_ref(nt, bparams, "parameters", params);
  int blk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, blk, "parameters", bparams);
  nt_node_set_ref(nt, blk, "body", te_stmts1(nt, body));
  return blk;
}
static int es_push(NodeTable *nt, const char *acc, int v) {
  return es_own(nt, te_lvread(nt, acc), "<<", te_args1(nt, v));
}
/* `acc = __enum_v if yield(__enum_v, acc) <op> 0`, into out, and the number
   of statements. The answer is held first: a nil one raises as the Array's
   comparison of the two does, whose message names the second by value. That
   is acc for min and max, and v for minmax (v_named), as in CRuby.
     __enum_c = yield(__enum_v, acc)
     [acc, __enum_v].min { nil } if nil.equal?(__enum_c)       (v_named: [__enum_v, acc])
     acc = __enum_v if __enum_c <op> 0 */
static int es_keep_if(NodeTable *nt, const char *acc, const char *op, int v_named, int *out) {
  int n = 0, ya[2] = { te_lvread(nt, "__enum_v"), te_lvread(nt, acc) };
  out[n++] = te_lvwrite(nt, "__enum_c", es_yield(nt, ast_args(nt, ya, 2)));
  int pair[2] = { te_lvread(nt, v_named ? "__enum_v" : acc), te_lvread(nt, v_named ? acc : "__enum_v") };
  int blk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, blk, "body", te_stmts1(nt, nt_new_node(nt, "NilNode")));
  int fail = te_call(nt, ast_array(nt, pair, 2), "min", -1, blk);
  nt_mark_builtin_call(nt, fail);   /* never a program's Array#min */
  /* (asked of nil, not of the answer, which may have a nil? of its own) */
  int is_nil = te_call(nt, nt_new_node(nt, "NilNode"), "equal?", te_args1(nt, te_lvread(nt, "__enum_c")), -1);
  out[n++] = es_if(nt, is_nil, &fail, 1);
  int cmp = te_call(nt, te_lvread(nt, "__enum_c"), op, te_args1(nt, nt_new_int(nt, 0)), -1);
  int take = te_lvwrite(nt, acc, te_lvread(nt, "__enum_v"));
  out[n++] = es_if(nt, cmp, &take, 1);
  return n;
}
/* Does a subclass of builtin reopening ci (`class R3 < Range`) define an each of its own? A bare each a helper
   synthesized on ci writes is then spelled on `self.`: the subclass's each is the run-time dispatch's on a self the
   helper takes boxed, as a call a method of the reopening writes on self (its bare form cast that self to a pointer) */
static int reopen_sub_each(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses || !c->classes[ci].name || !is_builtin_reopen(c->classes[ci].name)) return 0;
  int nd = 0;
  const int *ds = comp_descendants(c, ci, &nd);
  for (int i = 0; i < nd; i++) {
    int es = call_target(c, -1, ds[i], "each", CT_METHODS, NULL);
    if (es >= 0 && c->scopes[es].class_id == ds[i]) return 1;
  }
  return 0;
}
static int self_each_call(Compiler *c, int ci, int call) {
  nt_node_set_int((NodeTable *)c->nt, call, "enum_walk", 1);   /* (it runs whenever a method of Enumerable does, elab_call_window) */
  if (reopen_sub_each(c, ci)) nt_set_self_receiver((NodeTable *)c->nt, call, nt_new_node((NodeTable *)c->nt, "SelfNode"));
  return call;
}
static void synth_enum_stream(Compiler *c, int ci, int yarity, int packed, unsigned want, unsigned want_fwd,
                              const RangeEachVersions *versions) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (struct_walks_members(c, ci)) return;   /* a Struct's own select and map, not Enumerable's */
  /* (fwd: the variant that takes arguments for #each and hands them on,
     `<helper>_args(*__enum_args, **__enum_kw)`, enum_each_args_wanted) */
  for (int fwd = 0; fwd <= 1; fwd++)
  for (int helper = 0; helper < ES_N; helper++) {
    if (!((fwd ? want_fwd : want) & (1u << helper))) continue;
    char hbuf[64];
    snprintf(hbuf, sizeof hbuf, fwd ? "%s_args" : "%s", enum_stream_helper_names[helper]);
    const char *hname = hbuf;
    /* The same fold consumes either the element or its block result.
       Separate methods keep the blockless path free of a yield. */
    int kind = helper == ES_SUM_VALUES ? ES_SUM : helper == ES_SUM_VALUES_INIT ? ES_SUM_INIT :
               helper == ES_SUM_VALUES_OBJECT ? ES_SUM_OBJECT : helper;
    int direct = kind != helper;
    if (call_target(c, -1, ci, hname, CT_OWN | CT_SHARED, NULL) >= 0) continue;
    int nbase = nt->count;
    int st[8], nst = 0, bst[8], nbst = 0;
    int takes_n = enum_stream_nargs[kind];
    int asks = enum_stream_asks(kind) ? kind - (takes_n ? ES_ANY_OF - ES_ANY : 0) : -1;   /* (the question, of elements or a pattern) */
    int answers_self = kind == ES_EACH_SLICE || kind == ES_EACH_CONS || kind == ES_EACH_ENTRY || kind == ES_EACH_WITH_INDEX || kind == ES_EACH_RAW || kind == ES_EACH_ONE;
    if (kind == ES_EACH_SLICE || kind == ES_EACH_CONS)
      st[nst++] = es_size_check(nt, "<=", kind == ES_EACH_SLICE ? "invalid slice size" : "invalid size");
    if (kind == ES_INJECT || kind == ES_SUM_OBJECT) st[nst++] = te_lvwrite(nt, "__enum_acc", te_lvread(nt, "__enum_n"));
    else if (kind == ES_SUM || kind == ES_SUM_INIT) {
      int seed = kind == ES_SUM ? nt_new_int(nt, 0) : te_lvread(nt, "__enum_n");
      int start = te_call(nt, -1, "__enum_sum_start", te_args1(nt, seed), -1);
      nt_mark_builtin_call(nt, start);
      st[nst++] = te_lvwrite(nt, "__enum_acc", start);
    }
    else if (kind == ES_MIN || kind == ES_MAX || kind == ES_MINMAX) {
      st[nst++] = te_lvwrite(nt, "__enum_f", nt_new_node(nt, "FalseNode"));
      st[nst++] = te_lvwrite(nt, "__enum_acc", nt_new_node(nt, "NilNode"));
      if (kind == ES_MINMAX) st[nst++] = te_lvwrite(nt, "__enum_k", nt_new_node(nt, "NilNode"));
    }
    else if (kind == ES_ZIP) {
      st[nst++] = te_lvwrite(nt, "__enum_z", te_call(nt, te_lvread(nt, "__enum_n"), "to_a", -1, -1));
      st[nst++] = te_lvwrite(nt, "__enum_i", nt_new_int(nt, 0));
    }
    else if (kind == ES_EACH_WITH_INDEX) st[nst++] = te_lvwrite(nt, "__enum_i", nt_new_int(nt, 0));
    else if (enum_stream_asks(kind))
      st[nst++] = te_lvwrite(nt, "__enum_acc", asks == ES_ONE ? nt_new_int(nt, 0) : nt_new_node(nt, asks == ES_ALL || asks == ES_NONE ? "TrueNode" : "FalseNode"));
    else if (kind != ES_EACH_ENTRY && kind != ES_EACH_RAW && kind != ES_EACH_ONE) st[nst++] = te_lvwrite(nt, "__enum_acc", ast_array(nt, NULL, 0));
    if (kind == ES_SORT_BY) st[nst++] = te_lvwrite(nt, "__enum_k", ast_array(nt, NULL, 0));
    if (kind == ES_UNIQ) st[nst++] = te_lvwrite(nt, "__enum_h", nt_new_node(nt, "HashNode"));
    if (kind == ES_RANGE_FIRST) {
      /* CRuby's Range#first(n) checks the count at the start of the
         block. Unlike take(n), it observes the next yield, even at zero. */
      /* CRuby converts the count for the initial capacity and, if each
         yields, once more for the limit at the first yield. Use the same
         conversion as other Enumerable counts so to_int stays reachable. */
      int count = te_call(nt, -1, "__enum_count_int", te_args1(nt, te_lvread(nt, "__enum_n")), -1);
      int operands[2] = { nt_new_node(nt, "SelfNode"), count };
      int check = te_call(nt, -1, "__range_first_count", ast_args(nt, operands, 2), -1);
      nt_mark_builtin_call(nt, check);
      st[nst++] = te_lvwrite(nt, "__enum_limit", check);
      int limit = te_lvwrite(nt, "__enum_limit", nt_clone_subtree(nt, count));
      bst[nbst++] = es_if(nt, es_acc_size_is(nt, "==", nt_new_int(nt, 0)), &limit, 1);
      int stop = nt_new_node(nt, "BreakNode");
      bst[nbst++] = es_if(nt, es_acc_size_is(nt, ">=", te_lvread(nt, "__enum_limit")), &stop, 1);
      /* Range's callback takes only the first value of a multi-yield. */
      int first = te_lvread(nt, "__enum_e");
      if (packed) first = es_own(nt, first, "[]", te_args1(nt, nt_new_int(nt, 0)));
      bst[nbst++] = es_push(nt, "__enum_acc", first);
    }
    else if (kind == ES_SELECT || kind == ES_REJECT) {
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_elem(nt, yarity, packed, 0));
      int test = es_yield(nt, te_args1(nt, te_lvread(nt, "__enum_v")));
      if (kind == ES_REJECT) test = es_own(nt, test, "!", -1);
      int push = es_push(nt, "__enum_acc", te_lvread(nt, "__enum_v"));
      bst[nbst++] = es_if(nt, test, &push, 1);
    }
    else if (kind == ES_TO_H) {
      /* each answer is a pair as the block gives it, before the walk goes
         on: a bad one raises there, not after the later steps have run */
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_yield(nt, es_elem(nt, yarity, packed, 1)));
      int chk = te_call(nt, -1, "__enum_pair_chk", te_args1(nt, te_lvread(nt, "__enum_v")), -1);
      nt_mark_builtin_call(nt, chk);
      bst[nbst++] = chk;
      bst[nbst++] = es_push(nt, "__enum_acc", te_lvread(nt, "__enum_v"));
    }
    else if (kind == ES_MAP) {
      int y = es_yield(nt, es_elem(nt, yarity, packed, 1));
      bst[nbst++] = es_push(nt, "__enum_acc", y);
    }
    else if (kind == ES_EACH_SLICE) {
      bst[nbst++] = es_push(nt, "__enum_acc", es_elem(nt, yarity, packed, 0));
      int full[3];
      full[0] = te_lvwrite(nt, "__enum_s", te_lvread(nt, "__enum_acc"));
      full[1] = te_lvwrite(nt, "__enum_acc", ast_array(nt, NULL, 0));
      full[2] = te_lvwrite(nt, "__enum_v", es_yield(nt, te_args1(nt, te_lvread(nt, "__enum_s"))));
      bst[nbst++] = te_lvwrite(nt, "__enum_v", nt_new_node(nt, "NilNode"));
      bst[nbst++] = es_if(nt, es_acc_size_is(nt, "==", te_lvread(nt, "__enum_n")), full, 3);
      bst[nbst++] = te_lvread(nt, "__enum_v");
    }
    else if (kind == ES_EACH_CONS) {
      int sh = es_own(nt, te_lvread(nt, "__enum_acc"), "shift", -1);
      bst[nbst++] = es_if(nt, es_acc_size_is(nt, "==", te_lvread(nt, "__enum_n")), &sh, 1);
      bst[nbst++] = es_push(nt, "__enum_acc", es_elem(nt, yarity, packed, 0));
      int y = te_lvwrite(nt, "__enum_v", es_yield(nt, te_args1(nt, es_own(nt, te_lvread(nt, "__enum_acc"), "dup", -1))));
      bst[nbst++] = te_lvwrite(nt, "__enum_v", nt_new_node(nt, "NilNode"));
      bst[nbst++] = es_if(nt, es_acc_size_is(nt, "==", te_lvread(nt, "__enum_n")), &y, 1);
      bst[nbst++] = te_lvread(nt, "__enum_v");
    }
    else if (kind == ES_INJECT) {
      int ya[2] = { te_lvread(nt, "__enum_acc"), es_elem(nt, yarity, packed, 0) };
      bst[nbst++] = te_lvwrite(nt, "__enum_acc", es_yield(nt, ast_args(nt, ya, 2)));
    }
    else if (kind == ES_SUM_OBJECT || kind == ES_SUM || kind == ES_SUM_INIT) {
      int value = es_elem(nt, yarity, packed, 0);
      if (!direct) value = es_yield(nt, te_args1(nt, value));
      if (kind == ES_SUM_OBJECT) {
        int plus = te_call(nt, te_lvread(nt, "__enum_acc"), "+", te_args1(nt, value), -1);
        bst[nbst++] = te_lvwrite(nt, "__enum_acc", plus);
      } else {
        int args[] = { te_lvread(nt, "__enum_acc"), value };
        int step = te_call(nt, -1, "__enum_sum_step", ast_args(nt, args, 2), -1);
        nt_mark_builtin_call(nt, step);
        bst[nbst++] = step;
      }
    }
    else if (kind == ES_SORT_BY) {
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_elem(nt, yarity, packed, 0));
      bst[nbst++] = es_push(nt, "__enum_acc", te_lvread(nt, "__enum_v"));
      bst[nbst++] = es_push(nt, "__enum_k", es_yield(nt, te_args1(nt, te_lvread(nt, "__enum_v"))));
    }
    else if (kind == ES_EACH_ENTRY || kind == ES_EACH_ONE)
      bst[nbst++] = es_yield(nt, te_args1(nt, es_elem(nt, yarity, packed, 0)));
    else if (kind == ES_EACH_WITH_INDEX) {
      int ya[2] = { es_elem(nt, yarity, packed, 0), te_lvread(nt, "__enum_i") };
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_yield(nt, ast_args(nt, ya, 2)));
      bst[nbst++] = te_lvwrite(nt, "__enum_i", es_own(nt, te_lvread(nt, "__enum_i"), "+", te_args1(nt, nt_new_int(nt, 1))));
      bst[nbst++] = te_lvread(nt, "__enum_v");
    }
    else if (kind == ES_EACH_RAW)
      bst[nbst++] = es_yield(nt, es_elem(nt, yarity, packed, 1));
    else if (kind == ES_UNIQ) {
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_elem(nt, yarity, packed, 0));
      bst[nbst++] = te_lvwrite(nt, "__enum_k", es_yield(nt, es_elem(nt, yarity, packed, 1)));
      int has = es_own(nt, te_lvread(nt, "__enum_h"), "key?", te_args1(nt, te_lvread(nt, "__enum_k")));
      int sa[2] = { te_lvread(nt, "__enum_k"), nt_new_node(nt, "TrueNode") };
      int add[2] = { es_own(nt, te_lvread(nt, "__enum_h"), "[]=", ast_args(nt, sa, 2)),
                     es_push(nt, "__enum_acc", te_lvread(nt, "__enum_v")) };
      bst[nbst++] = es_if(nt, es_own(nt, has, "!", -1), add, 2);
    }
    else if (kind == ES_ZIP) {
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_elem(nt, yarity, packed, 0));
      int za = es_own(nt, te_lvread(nt, "__enum_z"), "[]", te_args1(nt, te_lvread(nt, "__enum_i")));
      int pair[2] = { te_lvread(nt, "__enum_v"), za };
      bst[nbst++] = es_yield(nt, te_args1(nt, ast_array(nt, pair, 2)));
      bst[nbst++] = te_lvwrite(nt, "__enum_i", es_own(nt, te_lvread(nt, "__enum_i"), "+", te_args1(nt, nt_new_int(nt, 1))));
    }
    else if (asks >= 0) {
      /* (the element itself is asked, or the pattern's ===; one? is settled by the second that answers true) */
      int test = es_elem(nt, yarity, packed, 0);
      if (takes_n) test = te_call(nt, te_lvread(nt, "__enum_n"), "===", te_args1(nt, test), -1);
      int settled[2] = { te_lvwrite(nt, "__enum_acc", nt_new_node(nt, asks == ES_ANY ? "TrueNode" : "FalseNode")),
                         nt_new_node(nt, "BreakNode") };
      int nil = nt_new_node(nt, "NilNode");
      if (asks == ES_ALL) bst[nbst++] = es_if_else(nt, test, &nil, 1, settled, 2);
      else if (asks == ES_ONE) {
        /* (counted, and left at the second alone: an #each that yields again from an ensure keeps the answer) */
        int more[2] = { te_lvwrite(nt, "__enum_acc", es_own(nt, te_lvread(nt, "__enum_acc"), "+", te_args1(nt, nt_new_int(nt, 1)))) };
        int second = es_own(nt, te_lvread(nt, "__enum_acc"), "==", te_args1(nt, nt_new_int(nt, 2)));
        more[1] = es_if(nt, second, &settled[1], 1);
        bst[nbst++] = es_if(nt, test, more, 2);
      }
      else bst[nbst++] = es_if(nt, test, settled, 2);
    }
    else {   /* ES_MIN, ES_MAX, ES_MINMAX */
      bst[nbst++] = te_lvwrite(nt, "__enum_v", es_elem(nt, yarity, packed, 0));
      int keep[6], first[3], nk = 0, nf = 0;
      if (kind != ES_MAX) nk += es_keep_if(nt, "__enum_acc", "<", kind == ES_MINMAX, keep);
      if (kind != ES_MIN) nk += es_keep_if(nt, kind == ES_MAX ? "__enum_acc" : "__enum_k", ">", kind == ES_MINMAX, keep + nk);
      first[nf++] = te_lvwrite(nt, "__enum_acc", te_lvread(nt, "__enum_v"));
      if (kind == ES_MINMAX) first[nf++] = te_lvwrite(nt, "__enum_k", te_lvread(nt, "__enum_v"));
      first[nf++] = te_lvwrite(nt, "__enum_f", nt_new_node(nt, "TrueNode"));
      bst[nbst++] = es_if_else(nt, te_lvread(nt, "__enum_f"), keep, nk, first, nf);
    }
    /* The iterator sees the callback's return: nil, as CRuby's callbacks
       answer, and not the accumulator. each_one and each_raw are the walks
       builtins/enumerable.rb's blocks run through, whose answer they hand
       on; each_slice, each_cons and each_with_index answer the
       program's block's. */
    if (kind != ES_EACH_ONE && kind != ES_EACH_RAW && kind != ES_EACH_SLICE && kind != ES_EACH_CONS &&
        kind != ES_EACH_WITH_INDEX && kind != ES_TO_H)
      bst[nbst++] = nt_new_node(nt, "NilNode");
    int blk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, blk, "parameters", es_block_params(nt, yarity, packed));
    nt_node_set_ref(nt, blk, "body", ast_stmts(nt, bst, nbst));
    st[nst++] = cplan_range_each_call(c, versions, self_each_call(c, ci, te_call(nt, -1, "each", fwd ? es_fwd_args(nt) : -1, blk)));
    if (kind == ES_EACH_SLICE) {
      int y = es_yield(nt, te_args1(nt, te_lvread(nt, "__enum_acc")));
      st[nst++] = es_if(nt, es_acc_size_is(nt, ">", nt_new_int(nt, 0)), &y, 1);
    }
    if (answers_self) st[nst++] = nt_new_node(nt, "SelfNode");
    else if (kind == ES_SUM || kind == ES_SUM_INIT) {
      int result = te_call(nt, -1, "__enum_sum_result", te_args1(nt, te_lvread(nt, "__enum_acc")), -1);
      nt_mark_builtin_call(nt, result);
      st[nst++] = result;
    }
    else if (kind == ES_TO_H) {
      st[nst] = es_own(nt, te_lvread(nt, "__enum_acc"), "to_h", -1);
      nt_pass_flag_set(nt, st[nst++], NT_PF_TO_H_PAIRS);   /* (its errors are Enumerable#to_h's) */
    }
    else if (kind == ES_ZIP) st[nst++] = nt_new_node(nt, "NilNode");
    else if (kind == ES_MINMAX) {
      int pair[2] = { te_lvread(nt, "__enum_acc"), te_lvread(nt, "__enum_k") };
      st[nst++] = ast_array(nt, pair, 2);
    }
    else if (kind == ES_SORT_BY) {
      int rng = nt_new_node(nt, "RangeNode");
      nt_node_set_ref(nt, rng, "left", nt_new_int(nt, 0));
      nt_node_set_ref(nt, rng, "right", es_own(nt, te_lvread(nt, "__enum_acc"), "size", -1));
      nt_range_set_excl(nt, rng, 1);
      int key = es_own(nt, te_lvread(nt, "__enum_k"), "[]", te_args1(nt, te_lvread(nt, "__enum_j")));
      int sorted = te_call(nt, ast_paren(nt, te_stmts1(nt, rng)), "sort_by", -1, es_block1(nt, "__enum_j", key));
      nt_mark_builtin_call(nt, sorted);   /* internal index range sort: never dispatch to a reopened Range#each */
      int val = es_own(nt, te_lvread(nt, "__enum_acc"), "[]", te_args1(nt, te_lvread(nt, "__enum_j")));
      st[nst] = te_call(nt, sorted, "map", -1, es_block1(nt, "__enum_j", val));
      nt_mark_builtin_call(nt, st[nst++]);
    }
    else if (asks == ES_ONE) st[nst++] = es_own(nt, te_lvread(nt, "__enum_acc"), "==", te_args1(nt, nt_new_int(nt, 1)));
    else st[nst++] = te_lvread(nt, "__enum_acc");
    int body = ast_stmts(nt, st, nst);
    int def = nt_new_node(nt, "DefNode");
    nt_node_set_str(nt, def, "name", hname);
    nt_node_set_ref(nt, def, "body", body);
    nt_node_set_int(nt, def, "enum_stream", 1);   /* hidden from reflection (name_is_synth_method) */
    if (fwd) nt_node_set_ref(nt, def, "parameters", es_fwd_params(nt));
    else if (takes_n) {
      int np = nt_new_node(nt, "RequiredParameterNode");
      nt_node_set_str(nt, np, "name", "__enum_n");
      int params = nt_new_node(nt, "ParametersNode");
      nt_node_set_arr(nt, params, "requireds", &np, 1);
      nt_node_set_ref(nt, def, "parameters", params);
    }
    Scope *ms = comp_scope_new(c, hname, def);
    elab_names_add(c, ms->name);   /* a call of it runs the program's #each */
    { ms->class_id = ci; comp_touch_scope_shape(c, ms->idx); }
    { ms->body = body; comp_touch_scope(ms->idx); }
    ms->yields = !direct && kind != ES_RANGE_FIRST && asks < 0;
    int ms_idx = c->nscopes - 1;
    if (takes_n || fwd) collect_def_params(c, def, ms);
    /* (the locals the body writes, as register_locals, which already ran,
       would have named them) */
    for (int j = nbase; j < nt->count; j++)
      if (nt_kind(nt, j) == NK_LocalVariableWriteNode) scope_local_intern(ms, nt_str(nt, j, "name"));
    if (kind == ES_SORT_BY) {
      LocalVar *jv = scope_local_intern(ms, "__enum_j");
      if (jv) jv->is_block_param = 1;
    }
    for (int q = 0; q < (packed ? 1 : yarity); q++) {
      char en[16];
      if (q == 0) snprintf(en, sizeof en, "__enum_e");
      else snprintf(en, sizeof en, "__enum_e%d", q);
      LocalVar *ev = scope_local_intern(ms, en);
      if (ev) ev->is_block_param = 1;
    }
    comp_grow_node_arrays(c);
    walk_scope(c, body, ms_idx, ci);
  }
}

void synth_enum_to_a(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (c->nscopes == 0) return;
  /* collect target classes first (synthesis below grows c->scopes). At most one
     entry per scope, so pre-size both arrays to nscopes and avoid per-item growth. */
  int *cls = sp_xmalloc(sizeof(int) * (size_t)c->nscopes);
  int *eachdef = sp_xmalloc(sizeof(int) * (size_t)c->nscopes);
  int ncls = 0;
  unsigned want = enum_stream_wanted(c);
  unsigned want_fwd = 0;
  int want_args = enum_each_args_wanted(c, &want_fwd);
  unsigned want_walk = enum_walk_wanted(c);
  for (int s = 0; s < c->nscopes; s++) {
    Scope *m = &c->scopes[s];
    if (!m->name || m->is_cmethod || m->class_id < 0) continue;
    /* an each that drives the block via `yield`, or one that forwards an
       explicit `&blk` to an inner iterator (`def each(&b) = @xs.each(&b)`):
       both invoke the synthesized `each { |e| acc << e }` block per element.
       An anonymous `&` forward is excluded (blk_param is "") -- forwarding an
       anonymous block through the synthesized materializer is not yet wired and
       would yield an empty result, so it stays a loud reject. */
    /* Before entries are built, the table already answers a prepend's
       hidden copy by its public name. The bridge serves that same name. */
    if ((!is_each_name(comp_scope_user_name(m)) && !cplan_range_each_source(c, s)) ||
        !(m->yields || (m->blk_param && m->blk_param[0]) ||
          /* a class that mixes Enumerable in still gets the materializer even
             when its #each never yields: the mixin is simply empty (#3755) */
          an_enum_reaches(c, m->class_id) == 1 ||
          (m->class_id == comp_core_class(c, CORE_RANGE) && !m->blk_param))) continue;
    if (call_target(c, -1, m->class_id, "__enum_to_a", CT_OWN | CT_SHARED, NULL) >= 0) continue;
    /* a module's methods are compiled into each class that includes it,
       which gets its own materializer; the module has no instances, and
       one of its own called methods that exist only in those copies */
    if (comp_class_is_module(c, &c->classes[m->class_id])) continue;
    int dup = 0;
    for (int k = 0; k < ncls; k++) if (cls[k] == m->class_id) { dup = 1; break; }
    if (dup) continue;
    cls[ncls] = m->class_id; eachdef[ncls] = m->def_node; ncls++;
  }
  /* A class that mixes Enumerable in with no each anywhere in its chain, whose
     program method_missing then answers the each Enumerable's methods call
     (CRuby dispatches it there): the materializer's `each { }` reaches that
     method_missing. What it yields is known only at run time, so the
     collector packs by the count (mm_each). */
  int nown = ncls;
  for (int ci = 0; ci < c->nclasses; ci++) {
    const ClassInfo *k = &c->classes[ci];
    if (!k->name || comp_class_is_module(c, k) || k->is_native_class || is_builtin_reopen(k->name) ||
        ci == c->toplevel_class || comp_ary_root(c, ci) >= 0 || !an_class_includes_enumerable(c, ci)) continue;
    int dup = 0;
    for (int q = 0; q < nown; q++) if (cls[q] == ci) { dup = 1; break; }
    if (dup || ncls >= c->nscopes) continue;
    if (call_target(c, -1, ci, "each", CT_SHARED, NULL) >= 0 ||
        call_target(c, -1, ci, METHOD_MISSING_NAME, CT_METHODS | CT_SHARED, NULL) < 0) continue;
    if (call_target(c, -1, ci, "__enum_to_a", CT_OWN | CT_SHARED, NULL) >= 0) continue;
    cls[ncls] = ci; eachdef[ncls] = -1; ncls++;
  }
  /* A class that mixes Enumerable in and takes from a superclass an each that never yields, a superclass with no
     materializer of its own: Enumerable's methods are the class's, over nothing. */
  int nmm = ncls;
  for (int ci = 0; ci < c->nclasses; ci++) {
    const ClassInfo *k = &c->classes[ci];
    if (!k->name || comp_class_is_module(c, k) || k->is_native_class || is_builtin_reopen(k->name) ||
        ci == c->toplevel_class || comp_ary_root(c, ci) >= 0 || ncls >= c->nscopes) continue;
    int each = call_target(c, -1, ci, "each", CT_METHODS | CT_SHARED, NULL), held = 0;
    if (each < 0 || c->scopes[each].class_id < 0 || an_enum_reaches(c, ci) != 1) continue;
    for (int at = ci, hops = 0; at >= 0 && !held && hops < c->nclasses; at = c->classes[at].parent, hops++)
      for (int q = 0; q < ncls && !held; q++) held = cls[q] == at;
    if (held ||
        call_target(c, -1, ci, "__enum_to_a", CT_METHODS | CT_SHARED, NULL) >= 0) continue;
    cls[ncls] = ci; eachdef[ncls] = c->scopes[each].def_node; ncls++;
  }
  for (int k = 0; k < ncls; k++) {
    int mm_each = k >= nown && k < nmm;
    /* `each` may yield more than one value per element (`yield k, v`), and
       Enumerable packs those into one array element. The collector block takes
       as many parameters as the widest yield and pushes them as an array; with
       a single parameter it saw only the first value (#3754). */
    int yarity = 1;
    /* yields of one value and of several, or a splat, whose count is known
       only at run time: Enumerable packs only a yield of several values, so
       the collector takes them all as a rest and packs by the count */
    int ymany = 0, yone = 0, ysplat = 0;
    /* ...and so are yields of two counts above one, which a fixed count would pad with nil */
    int ycount = -1, ymixed = 0;
    RangeEachVersions versions;
    cplan_range_each_versions(c, cls[k], &versions);
    int *escopes = NULL, nescopes = 0;
    if (versions.n) {
      escopes = sp_xmalloc((size_t)versions.n * sizeof *escopes);
      for (int v = 0; v < versions.n; v++) escopes[nescopes++] = versions.arms[v].scope;
    } else {
      nescopes = cplan_each_yield_scopes(c, cls[k], &escopes);
    }
    for (int v = 0; v < nescopes; v++) {
      int esi = escopes[v];
      if (esi >= 0)
        NT_FOREACH_KIND(nt, NK_YieldNode, nid) {
          if (c->nscope[nid] != esi) continue;
          int ya = nt_ref(nt, nid, "arguments");
          int yn2 = 0;
          const int *yav = ya >= 0 ? nt_arr(nt, ya, "arguments", &yn2) : NULL;
          if (nt_argv_has_splat(nt, yav, yn2)) ysplat = 1;
          if ((versions.n || nescopes > 1) && ymany && yn2 != yarity) ysplat = 1;
          if (ycount >= 0 && yn2 != ycount) ymixed = 1;
          ycount = yn2;
          if (yn2 >= 2) ymany = 1; else yone = 1;
          if (yn2 > yarity) yarity = yn2;
        }
      /* The same method written with an explicit block parameter drives it
         through `block.call(k, v)` rather than `yield`: count those sites too,
         or the collector took one parameter and every element arrived as the
         first value alone (#3792). */
      if (esi >= 0 && c->scopes[esi].blk_param && c->scopes[esi].blk_param[0]) {
        const char *bpn = c->scopes[esi].blk_param;
        NT_FOREACH_KIND(nt, NK_CallNode, nid) {
          if (c->nscope[nid] != esi) continue;
          const char *cnm2 = nt_str(nt, nid, "name");
          if (!cnm2 || !is_call_or_yield(cnm2)) continue;
          int crv = nt_ref(nt, nid, "receiver");
          if (crv < 0 || nt_kind(nt, crv) != NK_LocalVariableReadNode) continue;
          const char *crn = nt_str(nt, crv, "name");
          if (!crn || !sp_streq(crn, bpn)) continue;
          int ca2 = nt_ref(nt, nid, "arguments");
          int cn2 = 0;
          const int *cav = ca2 >= 0 ? nt_arr(nt, ca2, "arguments", &cn2) : NULL;
          if (nt_argv_has_splat(nt, cav, cn2)) ysplat = 1;
          if ((versions.n || nescopes > 1) && ymany && cn2 != yarity) ysplat = 1;
          if (ycount >= 0 && cn2 != ycount) ymixed = 1;
          ycount = cn2;
          if (cn2 >= 2) ymany = 1; else yone = 1;
          if (cn2 > yarity) yarity = cn2;
        }
      }
    }
    free(escopes);
    if (yarity > 8) yarity = 8;
    c->classes[cls[k]].enum_yield_arity = yarity;
    int packed = ysplat || (ymany && (yone || ymixed)) || (ymixed && yone) || mm_each;
    c->classes[cls[k]].enum_yield_packed = packed;
    if (packed) yarity = 1;
    /* a packed class also gets the values as yielded, for the methods that
       hand them to their block as yielded (map, flat_map, `for`) */
    /* ...and, where the program passes arguments to an Enumerable method
       that hands them to #each (enum_each_args_wanted), a collector that
       forwards them: __enum_to_a_args(*__enum_args, **__enum_kw) */
    for (int v = 0; v < 3; v++) {
      int raw = v == 1, fwd = v == 2;
      if ((raw && !packed) || (fwd && !want_args)) continue;
      int arr = ast_array(nt, NULL, 0);
      int accw = ast_lvar_write(nt, "__enum_acc", arr);
      char enames[8][16];
      int eps[8];
      for (int q = 0; q < yarity; q++) {
        if (q == 0) snprintf(enames[q], sizeof enames[q], "__enum_e");
        else snprintf(enames[q], sizeof enames[q], "__enum_e%d", q);
        eps[q] = nt_new_node(nt, "RequiredParameterNode");
        nt_node_set_str(nt, eps[q], "name", enames[q]);
      }
      int params = nt_new_node(nt, "ParametersNode");
      int accr1 = ast_lvar_read(nt, "__enum_acc");
      if (packed) {
        /* |*__enum_e|, pushed as __enum_e.length <= 1 ? __enum_e[0] : __enum_e:
           nothing yielded is nil, one value itself, several an Array; the raw
           collector pushes the values as yielded */
        int rest = nt_new_node(nt, "RestParameterNode");
        nt_node_set_str(nt, rest, "name", "__enum_e");
        nt_node_set_ref(nt, params, "rest", rest);
      }
      else nt_node_set_arr(nt, params, "requireds", eps, yarity);
      int eread = packed && raw ? te_lvread(nt, "__enum_e") : es_elem(nt, yarity, packed, 0);
      int bparams = nt_new_node(nt, "BlockParametersNode");
      nt_node_set_ref(nt, bparams, "parameters", params);
      int pushargs = ast_args(nt, &eread, 1);
      int push = es_own(nt, accr1, "<<", pushargs);
      /* (#each's yield is answered nil, and not the Array being filled) */
      int bs[2] = { push, nt_new_node(nt, "NilNode") };
      int blkbody = ast_stmts(nt, bs, 2);
      int blk = nt_new_node(nt, "BlockNode");
      nt_node_set_ref(nt, blk, "parameters", bparams);
      nt_node_set_ref(nt, blk, "body", blkbody);
      int eachcall = nt_new_node(nt, "CallNode");
      nt_node_set_str(nt, eachcall, "name", "each");
      nt_node_set_ref(nt, eachcall, "block", blk);
      self_each_call(c, cls[k], eachcall);
      int def = eachdef[k];
      if (fwd) {
        nt_node_set_ref(nt, eachcall, "arguments", es_fwd_args(nt));
        def = nt_new_node(nt, "DefNode");
        nt_node_set_str(nt, def, "name", "__enum_to_a_args");
        nt_node_set_ref(nt, def, "parameters", es_fwd_params(nt));
      }
      int accr2 = ast_lvar_read(nt, "__enum_acc");
      int body = nt_new_node(nt, "StatementsNode");
      int stmts[3] = { accw, cplan_range_each_call(c, &versions, eachcall), accr2 };
      nt_node_set_arr(nt, body, "body", stmts, 3);

      Scope *ms = comp_scope_new(c, fwd ? "__enum_to_a_args" : raw ? "__enum_to_a_raw" : "__enum_to_a", def);
      elab_names_add(c, ms->name);   /* a call of it runs the program's #each */
      { ms->class_id = cls[k]; comp_touch_scope_shape(c, ms->idx); }
      { ms->body = body; comp_touch_scope(ms->idx); }
      int ms_idx = c->nscopes - 1;
      if (fwd) { nt_node_set_ref(nt, def, "body", body); collect_def_params(c, def, ms); }
      /* register_locals already ran (before synthesis), so intern this scope's
         locals here; types are filled in by the inference fixpoint that follows. */
      scope_local_intern(ms, "__enum_acc");
      for (int q = 0; q < yarity; q++) {
        LocalVar *ev = scope_local_intern(ms, enames[q]);
        if (ev) ev->is_block_param = 1;
      }
      comp_grow_node_arrays(c);
      walk_scope(c, body, ms_idx, cls[k]);
    }
    unsigned helpers = want;
    if (packed || yarity > 1) helpers |= want_walk;
    if (cls[k] == comp_core_class(c, CORE_RANGE)) {
      if (an_calls_named_first(c, "first") >= 0) helpers |= 1u << ES_RANGE_FIRST;
      for (int id = an_calls_named_first(c, "sum"); id >= 0; id = an_calls_named_next(id)) {
        if (nt_ref(nt, id, "block") >= 0) continue;
        int n;
        nt_call_args(nt, id, &n);
        if (!n) helpers |= 1u << ES_SUM_VALUES;
        if (n == 1) helpers |= (1u << ES_SUM_VALUES_INIT) | (1u << ES_SUM_VALUES_OBJECT);
      }
    }
    synth_enum_stream(c, cls[k], yarity, packed, helpers, want_fwd, &versions);
    free(versions.arms);
  }
  free(cls); free(eachdef);
}

/* Blockless builtin iterators that already lower to a materialized Enumerator;
   a builtin-receiver `to_enum(:m)` retargets to the plain blockless `recv.m`. */
static int to_enum_builtin_method(const char *m) {
  static const char *const ok[] = {
    "each", "reverse_each", "each_with_index", "each_index",
    "each_char", "each_line", "each_slice", "each_cons", "each_pair",
    "times", "each_byte", NULL };
  return str_in(m, ok);
}
/* ...and the names one receiver type answers so: a call of m with `extra` arguments and no block, on a value of type
   rt (any of them for a boxed one), is `to_enum(:m, ...)` itself. */
static int to_enum_builtin_of(TyKind rt, int ary, const char *m, int extra) {
  static const char *const walks[] = {   /* Enumerable's, of an Array, Hash or Range */
    "each_entry", "map", "collect", "flat_map", "collect_concat", "select", "filter", "reject", "filter_map", "find",
    "detect", "find_index", "find_all", "group_by", "min_by", "max_by", "minmax_by", "sort_by", "drop_while",
    "cycle", NULL };
  static const char *const arys[] = {
    "map!", "collect!", "select!", "filter!", "reject!", "sort_by!", "delete_if", "keep_if", "index", "rindex",
    "permutation", NULL };
  static const char *const hashes[] = {
    "each_key", "each_value", "transform_values", "transform_values!", "transform_keys", "transform_keys!", "select!",
    "filter!", "reject!", "delete_if", "keep_if", NULL };
  static const char *const strs[] = { "each_grapheme_cluster", "each_codepoint", NULL };
  int any = rt == TY_POLY;
  if (extra == 1)
    return ((any || ary) && (sp_streq(m, "combination") || sp_streq(m, "permutation") || sp_streq(m, "repeated_combination") ||
                             sp_streq(m, "repeated_permutation"))) ||
           ((any || ary || ty_is_hash(rt) || rt == TY_RANGE) && sp_streq(m, "cycle")) ||
           ((any || rt == TY_INT) && (sp_streq(m, "upto") || sp_streq(m, "downto")));
  if (extra) return 0;
  /* (a Range's has no blockless form here) */
  if (sp_streq(m, "partition")) return any || ary || ty_is_hash(rt);
  return ((any || ary || ty_is_hash(rt) || rt == TY_RANGE) && str_in(m, walks)) || ((any || ary) && str_in(m, arys)) ||
         ((any || ty_is_hash(rt)) && str_in(m, hashes)) || ((any || rt == TY_STRING) && str_in(m, strs));
}

/* Have class ci's objects a size, a method's (one that needs an argument too, which raises when asked) or an
   attr_reader's? Not where a class nearer than the one that gives it undefines it, unless that class prepends one. */
static int te_class_sized(Compiler *c, int ci) {
  if (call_target(c, -1, ci, "size", CT_METHODS, NULL) < 0 && !call_attr_target(c, -1, ci, "size", CT_ATTR, NULL)) return 0;
  int sized = -1;
  mtab_enter(c);   /* (every class is asked by design, no call's question) */
  for (int k = ci; sized < 0 && k >= 0 && comp_is_undeffed_in_chain(c, k, "size"); k = c->classes[k].parent) {
    int own = comp_method_in_class(c, k, "size");
    if (own >= 0 && c->scopes[own].is_prepend_copy) sized = 1;
    else if (name_list_has(c->classes[k].undefs, c->classes[k].nundefs, "size")) sized = 0;
    else if (comp_is_reader(&c->classes[k], "size")) sized = 1;
  }
  mtab_leave(c);
  return sized != 0;
}

/* Synthesize, on each user class whose yielding instance method `m` is the
   target of a `to_enum(:m)`/`enum_for(:m)` call, a lazy generator helper

       def __to_enum#m
         Enumerator.new do |__ey|
           m do |*__ev|
             Fiber.yield(__ev.length <= 1 ? __ev[0] : __ev)
           end
         end
       end

   so `recv.to_enum(:m)` (rewritten to `recv.__to_enum#m` by desugar_to_enum)
   yields a real fiber-backed Enumerator. `m`'s yields flow through the rest
   param `__ev`; the `length<=1 ? [0] : self` collapse is CRuby's ary2sv
   (`[][0]` is nil), and `y << v` is emitted as a direct `Fiber.yield` so the
   inner block captures nothing (no proc-in-proc capture). The method call is
   the construction-time snapshot of the receiver (recv -> self via cap_self).
   Runs pre-fixpoint like synth_enum_to_a; unused helpers prune by reachability. */
void synth_to_enum_generators(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (c->nscopes == 0) return;
  int range = comp_core_class(c, CORE_RANGE), range_def = -1;
  /* Collect the set of target method names across all to_enum/enum_for calls. */
  int nnames = 0, cnames = 8;
  char **names = sp_xmalloc(sizeof(char *) * (size_t)cnames);
  int n0 = nt->count;
  /* A short-circuiting Enumerable call is served by the same generator: the
     redirect below routes `obj.first`/`take`/`find`/`take_while`/`include?`/
     `lazy` through `__to_enum#each` so a class whose #each never ends still
     answers (#3756). Seed "each" whenever such a call is in the program, or a
     Symbol or String that names one: a send of a computed name
     (`t.__send__(m)` where m is :first) gets its call in the fixpoint, after
     this pass. An unused helper prunes by reachability like every other. */
  for (int id = 0; id < n0 && nnames == 0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_CallNode && k != NK_SymbolNode && k != NK_StringNode) continue;
    const char *cn = nt_str(nt, id, k == NK_CallNode ? "name" : k == NK_SymbolNode ? "value" : "content");
    if (!cn) continue;
    if (sp_streq(cn, "first") || sp_streq(cn, "take") || sp_streq(cn, "find") ||
        sp_streq(cn, "detect") || sp_streq(cn, "take_while") || sp_streq(cn, "lazy") ||
        sp_streq(cn, "include?") || sp_streq(cn, "member?") || is_each_gen_reader(cn) || is_quantifier(cn) || is_with_object_alias(cn))
      names[nnames++] = sp_xstrdup("each");
  }
  /* "each" seeded only for those calls serves a class whose objects they
     reach: one that reaches Enumerable (the redirect's and sp_obj_each_gen's
     classes), or has first from it through the Hash it is. An `each` a program reopening NilClass or Object defines is
     none of those, and its generator did not compile. */
  int each_seeded_only = nnames == 1;
  int handed = 0;   /* a call that hands #each an argument, and has no block */
  for (int i = 0; enum_each_args_names[i]; i++)
    for (int id = an_calls_named_first(c, enum_each_args_names[i]); id >= 0 && !handed; id = an_calls_named_next(id)) {
      int an = 0; call_args(nt, id, &an);
      handed = enum_each_args_lazy(enum_each_args_names[i]) && an == 1 && nt_ref(nt, id, "block") < 0;
    }
  if (handed && nnames == 0) { names[nnames++] = sp_xstrdup("each"); each_seeded_only = 1; }
  int lazy = an_calls_named_first(c, "lazy") >= 0;   /* (an Array subclass has first of its own, lazy from Enumerable) */
  int nsz = 0;
  char **szn = sp_xmalloc(sizeof(char *) * (size_t)(n0 + 1));   /* the names a size block's call takes */
  for (int id = 0; id < n0; id++) {
    char buf[128];
    if (!to_enum_target(c, id, buf, sizeof buf, NULL, NULL)) continue;
    if (sp_streq(buf, "each")) each_seeded_only = 0;
    if (te_size_block(nt, id) >= 0) {
      int sdup = 0;
      for (int k = 0; k < nsz && !sdup; k++) sdup = sp_streq(szn[k], buf);
      if (!sdup) szn[nsz++] = sp_xstrdup(buf);
    }
    int dup = 0;
    for (int k = 0; k < nnames; k++) if (sp_streq(names[k], buf)) { dup = 1; break; }
    if (dup) continue;
    SP_VEC_ENSURE(names, cnames, nnames + 1, 8);
    names[nnames++] = sp_xstrdup(buf);
  }
  if (nnames == 0 && range < 0) { free(names); free(szn); return; }

  /* Collect (class, method-name, def_node) triples: a yielding instance method
     whose name is a to_enum target. Snapshot before synthesis grows c->scopes. */
  int ntr = 0, ctr = c->nscopes + c->nclasses;
  int *tc = sp_xmalloc(sizeof(int) * (size_t)ctr);
  int *tdef = sp_xmalloc(sizeof(int) * (size_t)ctr);
  char **tm = sp_xmalloc(sizeof(char *) * (size_t)ctr);
  for (int s = 0; s < c->nscopes; s++) {
    Scope *m = &c->scopes[s];
    if (!m->name || m->is_cmethod) continue;
    /* A Range collector always calls each without arguments. Its
       implementation can also be the method restored by an alias. */
    if (range >= 0 && range_def < 0 && m->class_id == range &&
        (is_each_name(comp_scope_user_name(m)) || cplan_range_each_source(c, s))) range_def = m->def_node;
    /* a module's own copy of the method has no receiver to iterate (the
       includers' copies get their helpers): a generator on the module --
       activesupport's Enumerable#index_by, `to_enum(:index_by)` on its
       blockless branch -- would compile that copy, whose bare `each` has
       no self, and was refused */
    if (m->class_id >= 0 && comp_class_is_module(c, &c->classes[m->class_id])) continue;
    /* (a method that never yields still answers an Enumerator over its own
       run, which is empty) */
    int hit = 0;
    for (int k = 0; k < nnames; k++) if (sp_streq(names[k], m->name)) { hit = 1; break; }
    if (!hit) continue;
    if (each_seeded_only && sp_streq(m->name, "each") &&
        (m->class_id < 0 || (m->class_id != comp_core_class(c, CORE_RANGE) && !an_enum_reaches(c, m->class_id) &&
                              !struct_walks_own_each(c, m->class_id) &&
                              !an_builtin_root_enum_each(c, m->class_id, "first") &&
                              !(handed && an_builtin_root_enum_each(c, m->class_id, "each_entry")) &&
                              !(lazy && an_builtin_root_enum_each(c, m->class_id, "lazy"))))) continue;
    char hname[160]; snprintf(hname, sizeof hname, "__to_enum#%s", m->name);
    if (call_target(c, -1, m->class_id, hname, CT_OWN | CT_SHARED, NULL) >= 0) continue;   /* already synthesized */
    int dup = 0;
    for (int k = 0; k < ntr; k++)
      if (tc[k] == m->class_id && sp_streq(tm[k], m->name)) { dup = 1; break; }
    if (dup) continue;
    tc[ntr] = m->class_id; tdef[ntr] = m->def_node; tm[ntr] = sp_xstrdup(m->name); ntr++;
  }
  /* ...and a class that adds a size to the each it inherits, or undefines the size it inherits, for the two helpers
     that read the size (win and hand below) */
  int nown = ntr;
  for (int k = 0; k < c->nclasses; k++) {
    int up = c->classes[k].parent, at = -1;
    if (up < 0 || c->classes[k].is_native_class || comp_class_is_module(c, &c->classes[k]) ||
        te_class_sized(c, k) == te_class_sized(c, up)) continue;
    int e = call_target(c, -1, k, "each", CT_METHODS, NULL);
    for (int i = 0; e >= 0 && i < nown && at < 0; i++)
      if (tc[i] != k && tc[i] == c->scopes[e].class_id && sp_streq(tm[i], "each")) at = i;
    if (at < 0) continue;
    tc[ntr] = k; tdef[ntr] = tdef[at]; tm[ntr] = sp_xstrdup("each"); ntr++;
  }

  int windows = an_calls_named_first(c, "each_slice") >= 0 || an_calls_named_first(c, "each_cons") >= 0;
  for (int kk = 0; kk < 4 * ntr + (range_def >= 0); kk++) {
    int k = kk / 4, sized = kk % 4 == 1, win = kk % 4 == 2, hand = kk % 4 == 3, range_walk = k == ntr;
    int ci = range_walk ? range : tc[k];
    int source_def = range_walk ? range_def : tdef[k];
    const char *m = range_walk ? "each" : tm[k];
    if (k >= nown && !range_walk && !win && !hand) continue;
    /* the second helper, `__to_sized_enum#m(..., __sz)`, for a call with a
       size block: Enumerator.new(__sz), whose size calls the block
       (desugar_to_enum hands it on as a lambda). A prefix of its own: under
       `__to_enum#sz_`, `to_enum(:sz_walk)` and a sized `to_enum(:walk)`
       named the same helper. */
    if (sized) {
      int want = 0;
      for (int j = 0; j < nsz && !want; j++) want = sp_streq(szn[j], m);
      if (!want) continue;
    }
    /* the third, `__to_win_enum#each`, for a blockless each_slice or
       each_cons on a class with a size of its own: Enumerator.new(-> { size }),
       which the windows are counted from (enum_source_helper). to_enum(:each)
       itself has no size. A class that undefines the size has one without, in front of the one it inherits. */
    int up = win && !range_walk && ci >= 0 ? c->classes[ci].parent : -1;
    int gone = up >= 0 && sp_streq(m, "each") && !te_class_sized(c, ci) && te_class_sized(c, up);
    if (gone && !windows) continue;
    if (win && !gone) {
      if (!windows || ci < 0 || !sp_streq(m, "each") || struct_walks_members(c, ci)) continue;
      if (!c->classes[ci].is_struct && !te_class_sized(c, ci)) continue;   /* (a Struct has one) */
    }
    /* the fourth, `__to_args_enum#each(__ea)`, hands #each the argument of each_with_index(n) and each_entry(n) */
    if (hand && (!handed || ci < 0 || !sp_streq(m, "each"))) continue;
    int own_size = -1;   /* (its Enumerator has the object's size, as those two answer) */
    int unsized = hand && !te_class_sized(c, ci);
    if (hand && !unsized && !struct_walks_members(c, ci)) own_size = call_target(c, -1, ci, "size", CT_METHODS, NULL);
    /* (an attr_reader :size gives it as a method does) */
    int size_reader = hand && !unsized && own_size < 0 && !struct_walks_members(c, ci) && call_attr_target(c, -1, ci, "size", CT_ATTR, NULL);
    char hname[160]; snprintf(hname, sizeof hname, range_walk ? "__to_range_walk#%s" : hand ? "__to_args_enum#%s" :
                              sized ? "__to_sized_enum#%s" : win ? "__to_win_enum#%s" : "__to_enum#%s", m);
    if ((sized || win || hand || range_walk) && call_target(c, -1, ci, hname, CT_OWN | CT_SHARED, NULL) >= 0) continue;

    int fyield = te_yield_step(nt);
    /* inner block: m { |*__ev| __ey.yield(*__ev) } */
    int evrest = nt_new_node(nt, "RestParameterNode"); nt_node_set_str(nt, evrest, "name", "__ev");
    int inner_params = nt_new_node(nt, "ParametersNode"); nt_node_set_ref(nt, inner_params, "rest", evrest);
    int inner_bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, inner_bp, "parameters", inner_params);
    int inner_blk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, inner_blk, "parameters", inner_bp);
    nt_node_set_ref(nt, inner_blk, "body", te_stmts1(nt, fyield));
    /* codegen wraps this block's proc in sp_proc_take_shape: walked by each
       with a block, the method reads that block's arity and parameters off it */
    nt_node_set_str(nt, inner_blk, "enum_tramp", "1");
    /* m takes only required parameters: the helper takes the same (below)
       and hands them to m, as `enum_for(__method__, dir)` hands dir on */
    /* map takes no arguments. Any arity error belongs to the call
       of each inside the generator, not the creation of the helper. */
    int nreq = 0; const int *reqs = range_walk || hand ? NULL : te_required_only_params(nt, source_def, &nreq);
    int margs = hand ? te_args1(nt, te_lvread(nt, "__ea")) : -1;
    if (nreq > 0) {
      char **pn = sp_xmalloc(sizeof(char *) * (size_t)nreq);
      int *reads = sp_xmalloc(sizeof(int) * (size_t)nreq);
      for (int i = 0; i < nreq; i++) pn[i] = sp_xstrdup(nt_str(nt, reqs[i], "name"));
      for (int i = 0; i < nreq; i++) reads[i] = te_lvread(nt, pn[i]);
      margs = nt_new_node(nt, "ArgumentsNode"); nt_node_set_arr(nt, margs, "arguments", reads, nreq);
      for (int i = 0; i < nreq; i++) free(pn[i]);
      free(pn); free(reads);
    }
    /* the size callback's parameter: __sz, or a name none of m's
       parameters, which the helper takes too, has (`def walk(__sz)`) */
    char szp[48] = "__sz";
    size_t szlen = 4;
    for (int clash = 1; sized && clash && szlen + 2 < sizeof szp; ) {
      clash = 0;
      for (int i = 0; i < nreq && !clash; i++) clash = sp_streq(nt_str(nt, reqs[i], "name"), szp);
      if (clash) { szp[szlen++] = '_'; szp[szlen] = '\0'; }
    }
    int mcall = te_call(nt, -1, m, margs, inner_blk);
    if (sp_streq(m, "each")) self_each_call(c, ci, mcall);
    if (range_walk) {
      RangeEachVersions versions;
      cplan_range_each_versions(c, ci, &versions);
      mcall = cplan_range_each_call(c, &versions, mcall);
      free(versions.arms);
    }
    /* outer block: Enumerator.new { |__ey| <mcall> } */
    int eyreq = nt_new_node(nt, "RequiredParameterNode"); nt_node_set_str(nt, eyreq, "name", "__ey");
    int outer_params = nt_new_node(nt, "ParametersNode"); nt_node_set_arr(nt, outer_params, "requireds", &eyreq, 1);
    int outer_bp = nt_new_node(nt, "BlockParametersNode"); nt_node_set_ref(nt, outer_bp, "parameters", outer_params);
    int outer_blk = nt_new_node(nt, "BlockNode");
    nt_node_set_ref(nt, outer_blk, "parameters", outer_bp);
    nt_node_set_ref(nt, outer_blk, "body", te_stmts1(nt, mcall));
    int size_arg = sized ? te_args1(nt, te_lvread(nt, szp)) : -1;
    if (range_walk || (win && !gone) || own_size >= 0 || size_reader) size_arg = an_range_size_args(nt, nt_new_node(nt, "SelfNode"));
    int enumnew = te_call(nt, te_const(nt, "Enumerator"), "new", size_arg, outer_blk);
    /* (it inspects as the call: `#<Enumerator: obj:m(1, 2)>`) */
    if (hand) {
      int shown = te_lvread(nt, "__ea");
      te_enum_shows_call(nt, enumnew, m, &shown, 1);
    }
    else if (!range_walk && !win) {
      int *shown = nreq > 0 ? sp_xmalloc(sizeof(int) * (size_t)nreq) : NULL;
      for (int i = 0; i < nreq; i++) {
        char *pn = sp_xstrdup(nt_str(nt, te_required_only_params(nt, source_def, &nreq)[i], "name"));
        shown[i] = te_lvread(nt, pn);
        free(pn);
      }
      te_enum_shows_call(nt, enumnew, m, shown, nreq);
      free(shown);
    }
    int mbody = te_stmts1(nt, enumnew);

    Scope *ms = comp_scope_new(c, hname, source_def);
    elab_names_add(c, hname);   /* a call of it runs the program's method m */
    { ms->class_id = ci; comp_touch_scope_shape(c, ms->idx); }
    { ms->body = mbody; comp_touch_scope(ms->idx); }
    int ms_idx = c->nscopes - 1;
    /* m's required parameters, the helper's own (not m's block parameter:
       the helper hands m the block that yields to the Enumerator) */
    if (!range_walk && !hand) reqs = te_required_only_params(nt, source_def, &nreq);   /* (the node arrays may have moved) */
    for (int i = 0; i < nreq; i++)
      scope_add_param(ms, nt_str(nt, reqs[i], "name"), nt_wname(nt, reqs[i]), -1);
    if (sized) scope_add_param(ms, szp, NULL, -1);
    if (hand) scope_add_param(ms, "__ea", NULL, -1);
    LocalVar *ey = scope_local_intern(ms, "__ey"); if (ey) ey->is_block_param = 1;
    LocalVar *ev = scope_local_intern(ms, "__ev"); if (ev) ev->is_block_param = 1;
    comp_grow_node_arrays(c);
    walk_scope(c, mbody, ms_idx, ci);
  }

  for (int k = 0; k < nnames; k++) free(names[k]);
  for (int k = 0; k < ntr; k++) free(tm[k]);
  for (int k = 0; k < nsz; k++) free(szn[k]);
  free(names); free(tc); free(tdef); free(tm); free(szn);
}

/* Enumerable methods that work on an array receiver in Spinel; a bare call to
   one of these on a user `#each` class (that does not define it) is redirected
   through the materialized array. Kept to methods the array path supports. */
int is_array_enum_method(const char *nm) {
  return nm && (is_each_name(nm) || core_method_vis("Enumerable", nm, 0, NULL) == 1);
}
/* `x.to_h { |..| pair }` on a value only known at run time is
   `x.map { |..| pair }.to_h`: Array#to_h, Hash#to_h and Enumerable#to_h
   with a block all build the hash from the block's pairs. The boxed
   dispatch has the blockless to_h and a boxed map, but no block form of
   to_h, so the call compiled to an unconditional NoMethodError naming the
   very class that defines it (#4838). A typed receiver keeps its own
   emitter; a program class with its own to_h keeps it too, since the
   boxed value may be one of those. An object of a class of the program
   whose streaming to_h serves the call takes that first
   (enum_stream_split). */
typedef struct {
  int recv;
  int have_rt;
  TyKind rt;
  int call;
} DemrRecvTy;

static inline TyKind demr_recv_ty(Compiler *c, DemrRecvTy *r) {
  if (!r->have_rt) {
    r->rt = r->recv >= 0 ? infer_type(c, r->recv) : TY_UNKNOWN;
    r->have_rt = 1;
    if (cplan_sub_over_builtin_rt(c, r->call, r->rt)) r->rt = TY_POLY;   /* (dispatched boxed) */
  }
  return r->rt;
}

typedef struct {
  int has_struct;
  int has_non_data_struct;
  int set_cid;
  int e2a_known;
  int has_any_e2a;
  int nclasses;
  int any_undef_or_remove;
  uint8_t *class_has_e2a;
  int stream_kind_init[ES_N];
  int *stream_kind_cids[ES_N];
  int stream_kind_n[ES_N];
  int root_init, root_n, *root_cids;   /* the classes enum_root_split asks */
  int noted_default_procs;             /* demr_note_default_procs has run */
} DemrPass;

static int demr_name_has_top_or_alias(Compiler *c, const char *nm) {
  if (an_alias_first(c, nm) >= 0) return 1;
  for (int si = an_scopes_named_first(c, nm); si >= 0; si = an_scopes_named_next(c, nm, si))
    if (c->scopes[si].class_id < 0) return 1;
  return 0;
}

static void demr_pass_init(Compiler *c, DemrPass *ctx) {
  memset(ctx, 0, sizeof *ctx);
  ctx->set_cid = comp_builtin_class_named(c, "Set");
  ctx->nclasses = c->nclasses;
  int e2a_undef = 0;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->is_struct) {
      ctx->has_struct = 1;
      if (!ci->is_data) ctx->has_non_data_struct = 1;
    }
    if (ci->nundefs || ci->nremoves) {
      ctx->any_undef_or_remove = 1;
      if (!e2a_undef) {
        if (ci->nundefs && name_list_has(ci->undefs, ci->nundefs, "__enum_to_a")) e2a_undef = 1;
        else if (ci->nremoves && name_list_has(ci->removes, ci->nremoves, "__enum_to_a")) e2a_undef = 1;
      }
    }
  }
  ctx->has_any_e2a = 1;
  int n_e2a = -1;
  const int *resp = (!e2a_undef && !demr_name_has_top_or_alias(c, "__enum_to_a"))
                        ? comp_name_responders_nodep(c, "__enum_to_a", 0, &n_e2a)
                        : NULL;
  if (n_e2a >= 0) {
    ctx->e2a_known = 1;
    ctx->has_any_e2a = n_e2a > 0;
    if (n_e2a > 0 && c->nclasses > 0) {
      ctx->class_has_e2a = sp_xcalloc((size_t)c->nclasses, 1);
      for (int i = 0; i < n_e2a; i++) {
        int k = resp[2 * i];
        if (k >= 0 && k < c->nclasses) ctx->class_has_e2a[k] = 1;
      }
    }
  }
}

static void demr_pass_free(DemrPass *ctx) {
  free(ctx->class_has_e2a);
  for (int k = 0; k < ES_N; k++) free(ctx->stream_kind_cids[k]);
  free(ctx->root_cids);
}

static inline int demr_class_may_have_e2a(const DemrPass *ctx, int cid) {
  if (!ctx->e2a_known) return 1;
  if (!ctx->has_any_e2a || cid < 0 || cid >= ctx->nclasses || !ctx->class_has_e2a) return 0;
  return ctx->class_has_e2a[cid];
}

static int demr_call_argc(const NodeTable *nt, int id);
static int enum_stream_split(Compiler *c, int id, DemrPass *ctx);
/* Does subtree n of a block jump by redo or retry outside a nested def, class or lambda? */
static int to_h_block_jumps(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_RedoNode || k == NK_RetryNode) return 1;
  if (nt_is_class_mod_def_kind(k) || k == NK_SingletonClassNode || k == NK_LambdaNode) return 0;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (to_h_block_jumps(nt, ch)) return 1;
  return 0;
}
/* Give call id its receiver recv boxed, whatever type recv settles to. */
static int to_h_recv_boxed(Compiler *c, int id, int recv) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, box = ast_call(nt, -1, "__enum#boxed", ast_args(nt, &recv, 1));
  if (box < 0) return 0;
  nt_node_set_ref(nt, box, "block", -1);
  /* (the box holds that value: a method_missing pass reads its classes) */
  long long like = nt_int(nt, recv, "fact_like", 0);
  nt_node_set_int(nt, box, "fact_like", like ? like : recv + 1);
  nt_node_set_ref(nt, id, "receiver", box);
  comp_stamp_scope_from(c, base, id);
  return 1;
}
static int rewrite_poly_to_h_block(Compiler *c, int id, NodeTable *nt, const char *nm,
                                   DemrRecvTy *rty, DemrPass *ctx, int late) {
  if (!nm || !sp_streq(nm, "to_h") || nt_kind(nt, nt_ref(nt, id, "block")) != NK_BlockNode ||
      demr_call_argc(nt, id) > 0) return 0;
  int trecv = nt_ref(nt, id, "receiver");
  if (trecv < 0) return 0;
  TyKind rt = rty ? demr_recv_ty(c, rty) : infer_type(c, trecv);
  /* (a Hash subclass's object, where the builtin's to_h answers, a super's call among them: the Hash it holds first,
     whose own to_h then takes the block) */
  int own = cplan_builtin_call(c, id);
  if (ty_is_object(rt) && comp_ary_is_hash(c, ty_object_class(rt)) && !nt_safe_nav(nt, id) &&
      (own || call_target(c, id, ty_object_class(rt), "to_h", CT_METHODS, NULL) < 0)) {
    int hash = an_interpose_recv_call(c, id, "to_h", -1);
    if (hash < 0) return 0;
    nt_mark_builtin_call(nt, hash);
    return 1;
  }
  /* (late, a Hash is one that was boxed while desugar_to_h_block ran, `def to_h(&b) = @t.to_h(&b)` where a
     method_missing may have answered @t: boxed again, it is walked as the others are) */
  if (rt != TY_POLY && (!late || !ty_is_hash(rt) || nt_safe_nav(nt, id) || cplan_builtin_reopened_defines(c, nm))) return 0;
  if (rt != TY_POLY) {
    if (!to_h_recv_boxed(c, id, trecv)) return 0;
  }
  else {
    for (int ci = 0; ci < c->nclasses; ci++)
      if (call_target(c, id, ci, "to_h", CT_OWN, NULL) >= 0) return 0;
    if (cls_value_block_waits(c, id)) return 0;   /* (a class's own to_h takes the call first) */
    if (enum_stream_split(c, id, ctx)) return 1;
  }
  /* The block runs on each element as the runtime walks the value (sp_poly_to_h_blk): a Hash's and a Struct's or
     Data's key and value as two values, which a block of one parameter, `|key|`, binds the key of (#8505), and each
     answer checked as it comes, so the block runs no further than CRuby's, and a failure's message is Array#to_h's
     only for an Array. Once the fixpoint has settled (late), the block is past the captures a proc needs: it maps
     over the value instead, a Struct's or Data's through its [member, value] pairs, a Hash's keys for `|key|`; so
     does a block that leaves by redo or retry. A return in the walk's proc leaves the method around the call
     (proc_does_nonlocal_return). */
  if (!late && !to_h_block_jumps(nt, nt_ref(nt, id, "block"))) {
    /* (boxed for good: a value a method_missing may have answered so far can still settle as a Hash) */
    if (!to_h_recv_boxed(c, id, trecv)) return 0;
    nt_node_set_str(nt, id, "name", "__to_h#blk");
    return 1;
  }
  int blk = nt_ref(nt, id, "block");
  int bp = nt_ref(nt, blk, "parameters");
  int pn = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0, on = 0, qn = 0, kn = 0;
  const int *rq = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  if (pn >= 0) { nt_arr(nt, pn, "optionals", &on); nt_arr(nt, pn, "posts", &qn); nt_arr(nt, pn, "keywords", &kn); }
  int one_key = rn == 1 && on == 0 && qn == 0 && kn == 0 && nt_ref(nt, pn, "rest") < 0 &&
                nt_ref(nt, pn, "keyword_rest") < 0 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode;
  if (an_interpose_recv_call(c, id, one_key ? "__to_h_key_subject" : "__to_h_subject", -1) < 0) return 0;
  int mapc = an_interpose_recv_call(c, id, "map", -1);
  if (mapc < 0) return 0;
  nt_node_set_ref(nt, mapc, "block", blk);
  nt_node_set_ref(nt, id, "block", -1);
  if (ty_is_hash(rt)) nt_pass_flag_set(nt, id, NT_PF_TO_H_PAIRS);   /* (its errors are Enumerable#to_h's) */
  return 1;
}

/* A receiver can acquire a concrete type after the runtime walk was
   selected. The walk still takes a boxed receiver. */
static int to_h_walk_box_typed_recv(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || infer_type(c, recv) == TY_POLY) return 0;
  int base = nt->count;
  int box = ast_call(nt, -1, "__enum#boxed", ast_args(nt, &recv, 1));
  if (box < 0) return 0;
  nt_node_set_ref(nt, box, "block", -1);
  nt_node_set_ref(nt, id, "receiver", box);
  comp_stamp_nodes_from(c, base, id);
  return 1;
}

/* The same rewrite once the fixpoint has settled: a receiver typed only
   then (an ivar that starts as `{}` and is filled from elsewhere) was
   still unknown while the desugars ran. And the other way round: a call
   renamed for a general receiver that the settled types say is typed. */
int desugar_poly_to_h_block_late(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const nm[] = { "to_h", "__to_h#blk", NULL };
  int changed = 0, n0 = nt->count;
  int *calls = NULL, ncalls = an_calls_named_any(c, nm, n0, &calls);
  if (ncalls > 0) {
    DemrPass ctx = { .any_undef_or_remove = 1 };
    for (int i = 0; i < ncalls; i++) {
      int id = calls[i];
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *name = nt_str(nt, id, "name");
      if (name && sp_streq(name, "__to_h#blk")) {
        if (to_h_walk_box_typed_recv(c, id)) changed = 1;
      } else if (rewrite_poly_to_h_block(c, id, nt, name, NULL, &ctx, 1)) {
        changed = 1;
      }
    }
    demr_pass_free(&ctx);
  }
  free(calls);
  return changed;
}

static int demr_call_argc(const NodeTable *nt, int id) {
  int ac = 0;
  nt_call_args(nt, id, &ac);
  return ac;
}

static LocalVar *demr_lvar_read(Compiler *c, const NodeTable *nt, int node,
                                Scope **sc_out, const char **vn_out) {
  if (node < 0 || nt_kind(nt, node) != NK_LocalVariableReadNode) return NULL;
  Scope *sc = comp_scope_of(c, node);
  const char *vn = nt_str(nt, node, "name");
  if (sc_out) *sc_out = sc;
  if (vn_out) *vn_out = vn;
  return (sc && vn) ? scope_local(sc, vn) : NULL;
}

static int demr_interpose_to_a(Compiler *c, NodeTable *nt, int id, int set_enum_recv, int *changed) {
  int toa = an_interpose_recv_call(c, id, "to_a", -1);
  if (toa < 0) return 0;
  nt_node_set_int(nt, toa, "made_to_a", 1);
  if (set_enum_recv) nt_node_set_str(nt, toa, "enum_recv", "1");
  *changed = 1;
  return 1;
}

static int demr_narrow_empty_hash_pred(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  /* blockless predicate on an un-narrowed empty-hash local: adopt the
     symbol-keyed poly variant so the hash fold arm serves it
     (`b = {}; b.none?`). Every write must be an empty {} literal, so an
     empty-ARRAY local can never be pulled into a hash type here. */
  if (demr_call_argc(nt, id) == 0 && nt_ref(nt, id, "block") < 0) {
    Scope *qsc = NULL; const char *qvn = NULL;
    LocalVar *qlv = demr_lvar_read(c, nt, rty->recv, &qsc, &qvn);
    if (qlv && qlv->type == TY_UNKNOWN && demr_recv_ty(c, rty) == TY_UNKNOWN &&
        local_all_writes_empty_hash(c, qsc, qvn)) {
      lv_set_type(qlv, TY_SYM_POLY_HASH);
      rty->have_rt = 0;
      *changed = 1;
    }
  }
  return 0;
}

static int demr_rewrite_range_enum0(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  /* Range no-block enumerator chains: interpose to_a so the array machinery
     serves them ((1..5).each_with_index.to_a, (1..3).map.with_index { },
     (1..3).cycle.first(7)). Blockless `each` (and each_slice/each_cons,
     whose runtime ctors take any boxed source) keep their first-class
     Enumerator arms. The maker reads an open-ended Range itself, not
     through the hop (irange_member_hop), so a beginless or endless literal
     takes the hop as a local holding one does. */
  if (nt_ref(nt, id, "block") >= 0) return 0;
  /* (a Range reopen's own method of the name is the call's target, with
     the Range as self, as range_enum_redispatch leaves it: through to_a
     the blockless map answered the member Array's Enumerator) */
  if (demr_call_argc(nt, id) == 0 && rty->recv >= 0 && demr_recv_ty(c, rty) == TY_RANGE &&
      an_reopen_owner(c, id, CORE_RANGE) < 0 && !an_enum_reopen_serves(c, id, TY_RANGE, nt_str(nt, id, "name"))) {
    /* Iterator changes are observed at consumption, even if the native
       iterator is still live at creation. */
    if (cplan_range_each_deferred(c, id) || cplan_range_each(c, id) == RANGE_EACH_MISSING) return 0;
    /* The blockless map itself is the Enumerator. Materializing the
       receiver here would run a reopened each before the first read. */
    if (is_map_alias(nt_str(nt, id, "name")) && cplan_range_each(c, id) != RANGE_EACH_NATIVE) {
      int ci = comp_core_class(c, CORE_RANGE);
      if (call_target(c, id, ci, "__to_range_walk#each", CT_METHODS, NULL) < 0 ||
          !name_is_synth_method(c, "__to_range_walk#each")) return 0;
      nt_node_set_str(nt, id, "name", "__to_range_walk#each");
      *changed = 1;
      return 1;
    }
    int toa = an_interpose_recv_call(c, id, "to_a", -1);
    if (toa < 0) return 0;
    nt_node_set_int(nt, toa, "made_to_a", 1);
    nt_node_set_int(nt, toa, "range_hop", 1);   /* srange_member_hop */
    *changed = 1;
    return 1;
  }
  return 0;
}

static int demr_rewrite_find_nil(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  int fr = rty->recv, fac = 0;
  const int *fav = nt_call_args(nt, id, &fac);
  if (fac == 1 && nt_kind(nt, fav[0]) == NK_NilNode && fr >= 0) {
    TyKind frt = demr_recv_ty(c, rty);
    if (ty_is_array(frt) || ty_is_hash(frt) || frt == TY_RANGE || frt == TY_ENUMERATOR) {
      /* The walk ignores a nil fallback, but Enumerator#inspect shows it. */
      if (nt_ref(nt, id, "block") < 0) nt_node_set_int(nt, id, "enum_nil_fallback", 1);
      nt_node_set_ref(nt, id, "arguments", -1);
      *changed = 1;
      return 1;
    }
  }
  return 0;
}

static int demr_rewrite_reduce_indexed(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  /* `arr.each_with_index.reduce { }` / `.inject { }`: the blockless inner
     call answers an Enumerator, and the fold read its elements as scalars --
     a seedless fold assigned a [value, index] pair into an sp_int and the C
     compiler refused it, while a fold answering the accumulator answered 0
     (#4321). Interpose to_a, exactly as the reverse_each sibling above does;
     the fold's answer is its own, so this hop needs no `enum_recv` marker. */
  if (nt_ref(nt, id, "block") < 0) return 0;
  if (an_enum_reopen_serves(c, id, demr_recv_ty(c, rty), nt_str(nt, id, "name"))) return 0;
  int fr = rty->recv;
  if (fr >= 0 && nt_kind(nt, fr) == NK_CallNode && nt_ref(nt, fr, "block") < 0) {
    const char *frn = nt_str(nt, fr, "name");
    if (frn && demr_call_argc(nt, fr) == 0 && is_indexed_each(frn) && demr_recv_ty(c, rty) == TY_ENUMERATOR)
      return demr_interpose_to_a(c, nt, id, 0, changed);
  }
  return 0;
}

static int demr_rewrite_grapheme(Compiler *c, NodeTable *nt, int id, const char *nm,
                                 DemrRecvTy *rty, int *changed) {
  /* grapheme clusters take the chars/each_char machinery, marked so that
     its emission walks clusters rather than characters (node_is_grapheme) */
  TyKind grt = demr_recv_ty(c, rty);
  /* a boxed receiver (a String read out of a container) reaches the
     poly chars / each_char arms, which run it when it is a String at run
     time and raise NoMethodError otherwise; a program that defines any of
     the names itself keeps the call to its own dispatch */
  const char *target = sp_streq(nm, "grapheme_clusters") ? "chars" : "each_char";
  int grpoly = grt == TY_POLY && nt_ref(nt, id, "arguments") < 0 &&
               !an_live_user_defines_or_reads(c, nm) &&
               !an_live_user_defines_or_reads(c, target);
  if (grt == TY_STRING || grpoly) {
    /* (an OpenStruct reads its member by the name as written) */
    if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", nm);
    nt_node_set_str(nt, id, "name", target);
    *changed = 1;
    return 1;
  }
  return 0;
}

static int demr_rewrite_struct_iter(Compiler *c, NodeTable *nt, int id, const char *nm,
                                    int wix, DemrRecvTy *rty, const DemrPass *ctx, int *changed) {
  /* Blockless each_pair on a Struct answers an Enumerator over the
     [name, value] pairs, which is what the member hash's own blockless
     #each answers; the synthesized yielding each_pair raised LocalJumpError.
     Ahead of the Enumerable-name gate, which does not list each_pair (and
     must not: its block form yields pairs, not members). The synthesized
     each_with_index is the same case over the member array, whose own
     blockless each_with_index answers the [member, index] Enumerator. */
  if (!ctx->has_non_data_struct || nt_ref(nt, id, "block") >= 0 ||
      (wix && nt_ref(nt, id, "arguments") >= 0)) return 0;
  TyKind prt = demr_recv_ty(c, rty);
  int pcid = ty_is_object(prt) ? ty_object_class(prt) : -1;
  /* only over the generated iterator: a Struct that defines its own each_pair
     or each_with_index answers through it */
  int okc = pcid >= 0 && pcid < c->nclasses;
  if (!okc || !c->classes[pcid].is_struct || c->classes[pcid].is_data || (wix && struct_walks_own_each(c, pcid))) return 0;
  MethodLookup sml = { .def_class = -1 };
  int smi = call_target(c, id, pcid, nm, 0, &sml);
  int own = (smi >= 0 && !scope_is_struct_synth(c, smi)) || sml.kind == ML_ATTR ||
            struct_has_member(&c->classes[pcid], nm);
  /* (`private :each_pair` refuses the call as it was written) */
  CplanVisRefusal vr;
  if (!own) cplan_call_vis(c, id, 0, &vr);
  int hop = own || vr.kind != CVR_NONE ? -1 : an_interpose_recv_call(c, id, wix ? "to_a" : "to_h", -1);
  if (hop >= 0) {
    nt_set_ignore_visibility(nt, hop, 1);   /* (...and a private to_h or to_a is not what the program calls) */
    nt_mark_builtin_call(nt, hop);   /* (the members, whatever a to_h or to_a of the program's answers) */
    nt_node_set_int(nt, id, "struct_own_each", 1);
    nt_node_set_str(nt, id, "enum_label", wix ? "each_with_index" : "each_pair");
    if (!wix) nt_node_set_str(nt, id, "name", "each");
    *changed = 1;
    return 1;
  }
  return 0;
}

/* Does Hash#store leave call id's block unused, so the call is []= without
   it: one written at the call, or a `&` operand that hands a Proc or nil
   (call_block_arg_callable) and runs no code, a local read, nil or a
   Symbol? Another operand converts by its to_proc, or raises TypeError,
   before the store. */
int store_block_unused(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  /* (a splat operand stays out: a send's arm `store(*args, &b)` would take
     the whole Array as the key) */
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; i < an; i++) if (nt_kind(nt, av[i]) == NK_SplatNode) return 0;
  if (blk < 0 || nt_kind(nt, blk) == NK_BlockNode) return 1;
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int bx = nt_ref(nt, blk, "expression");
  NodeKind bk = bx >= 0 ? nt_kind(nt, bx) : NK_NONE;
  return (bk == NK_NilNode || bk == NK_SymbolNode || bk == NK_LocalVariableReadNode) && call_block_arg_callable(c, id);
}
/* Is `v` the Enumerator of a blockless gsub!, gsub or map!-like bang
   method, whose walk writes the block's values back (written so, or a
   local of the scope every write of which is one)? */
static int demr_bang_enum_call(const NodeTable *nt, int v) {
  v = nt_paren_single(nt, v);
  if (nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0 || nt_ref(nt, v, "receiver") < 0) return 0;
  const char *nm = nt_str(nt, v, "name");
  return nm && (sp_streq(nm, "gsub!") || sp_streq(nm, "gsub") || an_blockless_bang_enum_name(nm));
}
static int demr_bang_enum_source(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (demr_bang_enum_call(nt, recv)) return 1;
  recv = nt_paren_single(nt, recv);
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  if (!vn || !sc) return 0;
  int any = 0;
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
    if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !demr_bang_enum_call(nt, nt_ref(nt, w, "value"))) return 0;
    any = 1;
  }
  return any;
}
/* Is recv a local every write of which is a blockless transform_values! or transform_keys! of the builtin (the
   Enumerator sp_enum_bang_new makes, an_boxed_bang_enum)? */
static int demr_bang_enum_hash_local(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  recv = nt_paren_single(nt, recv);
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode || !demr_bang_enum_source(c, recv)) return 0;
  const char *vn = nt_str(nt, recv, "name");
  Scope *sc = comp_scope_of(c, recv);
  for (int w = comp_lvw_first_sc(c, (int)(sc - c->scopes), vn); w >= 0; w = comp_lvw_next_sc(c, w)) {
    if (comp_scope_of(c, w) != sc || !sp_streq(nt_str(nt, w, "name"), vn)) continue;
    int v = nt_paren_single(nt, nt_ref(nt, w, "value"));
    if (!is_hash_transform_bang(nt_str(nt, v, "name")) || !an_boxed_bang_enum(c, v)) return 0;
  }
  return 1;
}
/* Is call id, an each_entry, a reopened Enumerable's method? */
static int demr_each_entry_reopened(Compiler *c, int id) {
  int r = nt_ref(c->nt, id, "receiver");
  return r >= 0 && an_enum_reopen_serves(c, id, infer_type(c, r), "each_entry");
}

/* May receiver node recv hold an Enumerator (which materializes as its
   element array, so a concrete array type need not be an Array)? The class
   facts answer for a local; a blockless each-family call is one outright. */
static int demr_recv_may_be_enumerator(Compiler *c, int recv) {
  const NodeTable *nt = c->nt;
  if (recv < 0) return 0;
  if (nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0) {
    const char *rn = nt_str(nt, recv, "name");
    if (rn && (sp_streq(rn, "each") || sp_streq(rn, "each_with_index") ||
               sp_streq(rn, "reverse_each") || sp_streq(rn, "each_entry")))
      return 1;
  }
  return cls_fact_may_hold_builtin(c, recv, CORE_ENUMERATOR);
}

/* Does the program write default_proc= on local lv? The pass's first ask flags each such local in one walk */
static int demr_gets_default_proc(Compiler *c, DemrPass *ctx, const LocalVar *lv) {
  const NodeTable *nt = c->nt;
  if (ctx->noted_default_procs) return lv->gets_default_proc;
  ctx->noted_default_procs = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    if (!cn || !sp_streq(cn, "default_proc=")) continue;
    LocalVar *w = demr_lvar_read(c, nt, nt_ref(nt, id, "receiver"), NULL, NULL);
    if (w) w->gets_default_proc = 1;
  }
  return lv->gets_default_proc;
}
static int demr_each_entry_core(TyKind rt) {
  if (ty_is_array(rt)) return CORE_ARRAY;
  if (ty_is_hash(rt)) return CORE_HASH;
  if (rt == TY_RANGE) return CORE_RANGE;
  if (rt == TY_ENUMERATOR) return CORE_ENUMERATOR;
  if (rt == TY_DIR) return CORE_DIR;
  return -1;
}

static int demr_each_entry_reopen_blocks(Compiler *c, int id, int recv, int core, int use_named) {
  if (core < 0) return 0;
  if (core != CORE_ENUMERATOR && demr_recv_may_be_enumerator(c, recv)) return 0;
  return use_named ? an_reopen_owner_named(c, id, core, "each_entry") >= 0
                   : an_reopen_owner(c, id, core) >= 0;
}

/* Inner receiver of a blockless, argless, non-safe-nav `.each` or non-reopened
   `.each_entry` over a Range, Array, or Hash, or -1. */
static int demr_each_chain_inner_recv(Compiler *c, const NodeTable *nt, int call) {
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") >= 0 ||
      nt_ref(nt, call, "arguments") >= 0 || nt_safe_nav(nt, call)) return -1;
  const char *cn = nt_str(nt, call, "name");
  if (!nt_name_is(nt, call, SYM_EACH) &&
      !(cn && sp_streq(cn, "each_entry") && !demr_each_entry_reopened(c, call)))
    return -1;
  int n = nt_ref(nt, call, "receiver");
  TyKind nty = n >= 0 ? infer_type(c, n) : TY_UNKNOWN;
  return (nty == TY_RANGE || ty_is_array(nty) || ty_is_hash(nty)) ? n : -1;
}

static int demr_any_class_defines(Compiler *c, int id, const char *nm, int flags) {
  for (int uk = 0; uk < c->nclasses; uk++)
    if (call_target(c, id, uk, nm, flags, NULL) >= 0) return 1;
  return 0;
}

/* String-endpoint ranges materialize to a StrArray, which has no
   begin/end of its own: alias them to first/last (#2411). */
static int demr_str_array_end_alias(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty,
                                    const char *target, int *changed) {
  if (nt_ref(nt, id, "block") < 0 && rty->recv >= 0 && demr_call_argc(nt, id) == 0 &&
      demr_recv_ty(c, rty) == TY_STR_ARRAY) {
    nt_node_set_str(nt, id, "name", target);
    *changed = 1;
    return 1;
  }
  return 0;
}

/* Phase 1: blockless `e.with_object(memo)` on an Enumerator and
   `hash.{map,each,collect}.with_object` chains. */
static int demr_rewrite_with_chain(Compiler *c, NodeTable *nt, int id, const char *nm,
                                   DemrRecvTy *rty, int *changed) {
  /* e.with_object(memo) with no block on an Enumerator is its
     each_with_object(memo): the same pairs, which the blockless form of the
     builtin makes (the block form is served under its own name) */
  if (sp_streq(nm, "with_object") && nt_ref(nt, id, "block") < 0 && !nt_safe_nav(nt, id)) {
    if (rty->recv >= 0 && demr_call_argc(nt, id) == 1 && demr_recv_ty(c, rty) == TY_ENUMERATOR) {
      nt_node_set_str(nt, id, "name", "each_with_object");
      *changed = 1;
      return 1;
    }
  }
  /* with_index uses the Hash walk itself (desugar_hash_iter_with_index).
     Only with_object still needs the pair Array. */
  if (!sp_streq(nm, "with_object")) return 0;
  int wrecv = rty->recv;
  if (wrecv < 0 || nt_kind(nt, wrecv) != NK_CallNode || nt_ref(nt, wrecv, "block") >= 0) return 0;
  const char *wrn = nt_str(nt, wrecv, "name");
  if (!wrn || (!sp_streq(wrn, "map") && !sp_streq(wrn, "each") && !sp_streq(wrn, "collect"))) return 0;
  int hrecv = nt_ref(nt, wrecv, "receiver");
  if (hrecv < 0 || !ty_is_hash(infer_type(c, hrecv)) ||
      (nt_kind(nt, hrecv) == NK_CallNode && nt_name_is(nt, hrecv, SYM_TO_A))) return 0;
  int toa = an_interpose_recv_call(c, wrecv, "to_a", -1);
  if (toa < 0) return 0;
  nt_node_set_int(nt, toa, "made_to_a", 1);
  comp_grow_node_arrays(c);
  c->nscope[toa] = c->nscope[wrecv];
  rty->have_rt = 0;
  *changed = 1;
  return 0;
}

/* Phase 1: `each`/`each_entry` rename/un-rename, `.times.each` and `.each.each`
   unwraps, and `each_slice`/`each_cons` Enumerator receiver tracking. */
static int demr_rewrite_each_entry_and_chain(Compiler *c, NodeTable *nt, int id, const char *nm,
                                             DemrRecvTy *rty, int *changed) {
  if (sp_streq(nm, "each")) {
    /* An each_entry renamed to each below while the receiver still typed as
       one builtin kind, whose receiver has since widened (or settled on a
       kind whose reopen defines each_entry): the written name comes back, so
       the reopening's own method is dispatched instead of the builtin walk.
       A receiver that settled on a kind with no such reopen keeps the
       rename, which is what serves its builtin each_entry. */
    const char *wn = nt_str(nt, id, "written_name");
    if (nt_ref(nt, id, "block") >= 0 && wn && sp_streq(wn, "each_entry")) {
      TyKind urt = demr_recv_ty(c, rty);
      int ucore = demr_each_entry_core(urt);
      /* a receiver that may hold an Enumerator materializes as its element
         array: a concrete array type there is the Enumerator's, not an
         Array's, so only the poly dispatch (which tells them apart at run
         time) may take the written name back */
      int unrename = demr_each_entry_reopen_blocks(c, id, rty->recv, ucore, 1);
      if (!unrename && urt == TY_POLY) {
        static const int cores[] = { CORE_ARRAY, CORE_HASH, CORE_RANGE,
                                     CORE_ENUMERATOR, CORE_DIR };
        for (size_t i = 0; i < sizeof cores / sizeof cores[0] && !unrename; i++)
          unrename = an_reopen_owner_named(c, id, cores[i], "each_entry") >= 0;
      }
      if (unrename) {
        nt_node_set_str(nt, id, "name", "each_entry");
        nt_node_set_int(nt, id, "enum_self_result", -1);
        *changed = 1;
        return 1;   /* `nm` was the name just replaced (freed) */
      }
    }
    /* n.times.each { } is n.times { }: the blockless times is a Range here,
       whose each answered 0...n where the Enumerator's each answers n */
    if (nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
        nt_ref(nt, id, "arguments") < 0 && !nt_safe_nav(nt, id)) {
      int trecv = rty->recv;
      if (trecv >= 0 && nt_kind(nt, trecv) == NK_CallNode && nt_name_is(nt, trecv, SYM_TIMES) &&
          nt_ref(nt, trecv, "block") < 0 && nt_ref(nt, trecv, "arguments") < 0 && !nt_safe_nav(nt, trecv)) {
        int n = nt_ref(nt, trecv, "receiver");
        if (n >= 0 && infer_type(c, n) == TY_INT) {
          nt_node_set_str(nt, id, "name", "times");
          nt_node_set_ref(nt, id, "receiver", n);
          *changed = 1;
          return 1;
        }
      }
      /* ...and r.each.each { } (or r.each_entry.each { }, or `(x; r.each_entry).each { }`)
         over a Range, an Array or a Hash is r.each { }: the Enumerator's each answers
         what the builtin's each with the block answers, r itself, where the walk through
         the Enumerator's member Array answered that Array */
      int inner = demr_each_chain_inner_recv(c, nt, trecv);
      if (inner >= 0) {
        nt_node_set_ref(nt, id, "receiver", inner);
      } else if (trecv >= 0 && nt_kind(nt, trecv) == NK_ParenthesesNode) {
        int pb = nt_ref(nt, trecv, "body"), pn = 0;
        const int *ps = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
        if (pn > 0 && pn <= 16) {
          inner = demr_each_chain_inner_recv(c, nt, ps[pn - 1]);
          if (inner >= 0) {
            int items[16];
            memcpy(items, ps, sizeof(int) * (size_t)pn);
            items[pn - 1] = inner;
            nt_node_set_arr(nt, pb, "body", items, pn);
          }
        }
      }
      if (inner >= 0) {
        /* the Enumerator is gone: a written each_entry was the
           Enumerator's, and must not be taken back for r's class above */
        if (wn && sp_streq(wn, "each_entry")) nt_node_set_str(nt, id, "written_name", "each");
        *changed = 1;
        return 1;
      }
    }
    return 0;
  }
  /* Enumerable#each_entry on a receiver whose #each yields ONE value per
     element is #each: same elements, same receiver as the value. That is
     every builtin enumerable -- an Array/Range/Enumerator element, a Hash
     pair (already packed), a Dir entry -- so rename and let the #each
     emitters serve it. Without this the call had no emitter at all for a
     Hash or a Range, and answered nil for an Array or a Dir (#3395).

     A user Enumerable is deliberately NOT rewritten: its #each may `yield a,
     b`, and there each_entry packs the pair where each spreads it. That path
     keeps its own machinery.

     Type-aware, hence here and not in the one-shot pre-pass; while the
     receiver type is still unsettled g_infer_optimistic holds the rewrite
     back rather than guessing. */
  if (sp_streq(nm, "each_entry") && nt_ref(nt, id, "block") >= 0 &&
      !an_enum_prog_call(c, id, nm)) {   /* a program's Enumerable#each_entry runs instead */
    int erecv = rty->recv;
    if (erecv >= 0) {
      TyKind ert = demr_recv_ty(c, rty);
      int ecore = demr_each_entry_core(ert);
      if (ert != TY_UNKNOWN && !demr_each_entry_reopen_blocks(c, id, erecv, ecore, 0) &&
          (ty_is_array(ert) || ty_is_hash(ert) ||
           (ert == TY_RANGE && cplan_range_each(c, id) == RANGE_EACH_NATIVE) ||
           ert == TY_ENUMERATOR || ert == TY_DIR)) {
        /* #each_entry answers the receiver, which #each does not do for an
           Enumerator; record it before the name is gone (#3591). A blockless
           `.each` receiver IS that Enumerator however its own type settled --
           over a Range it settles as the materialized element array, and the
           call then answered those elements (#3857). */
        int erecv_enum = ert == TY_ENUMERATOR;
        if (!erecv_enum && nt_kind(nt, erecv) == NK_CallNode &&
            nt_ref(nt, erecv, "block") < 0) {
          const char *ernm = nt_str(nt, erecv, "name");
          if (ernm && (sp_streq(ernm, "each") || sp_streq(ernm, "each_with_index") ||
                       sp_streq(ernm, "reverse_each")))
            erecv_enum = 1;
        }
        if (erecv_enum) nt_node_set_int(nt, id, "enum_self_result", erecv);
        nt_node_set_str(nt, id, "written_name", "each_entry");   /* (an_blockless_arm_name) */
        nt_node_set_str(nt, id, "name", "each");
        *changed = 1;
        return 1;   /* `nm` was the name just replaced (freed): the arms below read it */
      }
    }
    return 0;
  }
  /* The block forms of each_slice / each_cons answer the receiver too, and
     over a blockless `.each` that receiver is the Enumerator (#3857). */
  if (is_each_window(nm) &&
      nt_ref(nt, id, "block") >= 0 && nt_int(nt, id, "enum_self_result", -1) < 0) {
    int srecv = rty->recv;
    if (srecv >= 0 && nt_kind(nt, srecv) == NK_CallNode && nt_ref(nt, srecv, "block") < 0) {
      const char *srnm = nt_str(nt, srecv, "name");
      if (srnm && sp_streq(srnm, "each")) {
        nt_node_set_int(nt, id, "enum_self_result", srecv);
        *changed = 1;
      }
    }
  }
  return 0;
}

/* Has class k, an Enumerable of the program's, a def, alias or undef of to_set that may run after its objects are made
   and after call id may first run (cplan_enum_version_guard)? */
static int to_set_late_class(Compiler *c, int id, int k) {
  const ClassInfo *ci = &c->classes[k];
  return !ci->is_native_class && !ci->is_struct && !is_builtin_reopen(ci->name) && !comp_class_is_module(c, ci) &&
         (ci->instantiated || ci->ctor_reachable) && cplan_enum_version_guard(c, id, k, "to_set", EVG_BOXED) >= 0;
}
/* Does class k of the program answer to_set by a method of its own: 1 for a def or a reader, 2 for the method_missing
   of a class with no Enumerable behind it? */
static int to_set_own_class(Compiler *c, int id, int k) {
  const ClassInfo *ci = &c->classes[k];
  int reopen = is_builtin_reopen(ci->name);
  if (comp_class_is_module(c, ci) || !(reopen || ci->instantiated || ci->ctor_reachable) || sp_streq(ci->name, "Set") ||
      is_object_base_name(ci->name))
    return 0;
  MethodLookup ml = { .def_class = -1 };
  if (reopen) return call_target(c, id, k, "to_set", CT_OWN, NULL) >= 0;
  if (call_target(c, id, k, "to_set", CT_METHODS, NULL) >= 0 || call_attr_target(c, id, k, "to_set", 0, &ml) != 0) return 1;
  return !comp_enum_behind(c, k) && call_target(c, id, k, "method_missing", CT_METHODS, NULL) >= 0 ? 2 : 0;
}
static int enum_name_has_versions(Compiler *c, const DemrPass *ctx, const char *name);
static int enum_sub_defines(Compiler *c, int ci, const char *name);
/* What call id of `name` answers on the object in local rn, of class k, once an undef has taken the name away: the
   NoMethodError, or the program's method_missing once its def has run. arg: the call's one argument, or -1 */
static int enum_undef_answer(Compiler *c, int id, int k, const char *name, const char *rn, int arg, int blk) {
  NodeTable *nt = (NodeTable *)c->nt;
  int one = arg >= 0, held = one ? nt_clone_subtree(nt, arg) : -1, mm = call_target(c, -1, k, METHOD_MISSING_NAME, CT_METHODS, NULL);
  int none = disp_raise_undefined_on(c, k, name, te_lvread(nt, rn), &held, one);
  if (mm < 0) return none;
  int mv[2] = { nt_new_node(nt, "SymbolNode"), one ? nt_clone_subtree(nt, held) : -1 };
  nt_node_set_str(nt, mv[0], "value", name);
  int to_mm = te_call(nt, te_lvread(nt, rn), METHOD_MISSING_NAME, ast_args(nt, mv, 1 + one), blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
  nt_set_ignore_visibility(nt, to_mm, 1);
  char cell[32];
  int val = cplan_hook_definition_cell(c, id, mm, 1, cell);
  DispArm ran = { cell, val, METHOD_MISSING_NAME, 0, 0 };
  return val ? disp_choose(nt, disp_cell_any(nt, &ran, 1), to_mm, none) : to_mm;
}
/* Call id, an Enumerable name on a receiver of class k whose undef has taken the name away before the call: made what
   it answers, `(r = recv; raise NoMethodError)`. Written as it is, a walk that knows the call by its name alone would
   serve it (each_with_index, find, group_by). A subclass's object is named by its own class. 0 where the call has a
   form left to the dispatch: more than one argument beside a method_missing, a splat, keywords, `&.` */
#define ENUM_UNDEF_SUBS 8
static int enum_undef_call(Compiler *c, int id, int k, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), an = 0, nd = 0, sub[ENUM_UNDEF_SUBS], ns = 0;
  const int *av = nt_call_args(nt, id, &an);
  if (recv < 0 || !name || an > 8 || nt_safe_nav(nt, id) || enum_sub_defines(c, k, name)) return 0;
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode && nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_KeywordHashNode) return 0;
  if (an > 1 && call_target(c, -1, k, METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0) return 0;
  const int *ds = comp_descendants(c, k, &nd);
  for (int i = 0; i < nd; i++) {
    if (ds[i] == k || c->classes[ds[i]].unreferenced || !c->classes[ds[i]].name) continue;
    if (ns == ENUM_UNDEF_SUBS || c->classes[ds[i]].is_singleton_of ||
        (an > 1 && call_target(c, -1, ds[i], METHOD_MISSING_NAME, CT_METHODS, NULL) >= 0)) return 0;
    sub[ns++] = ds[i];
  }
  int base = nt->count, args[8], pick = -1;
  char rn[72];
  snprintf(rn, sizeof rn, "__undefr_%s", comp_node_tag(c, id));
  for (int i = 0; i < an; i++) args[i] = av[i];
  int stmts[13], n = 0;
  stmts[n++] = te_lvwrite(nt, rn, recv);
  /* (`&x` runs ahead of the lookup, after the arguments, and once; a value that may be no Proc is converted there,
     `proc(&x)`, whose to_proc runs or whose TypeError is raised) */
  int given = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  TyKind gt = given >= 0 ? infer_type(c, given) : TY_PROC;
  int read = given < 0 || nt_is_lvar_or_ivar_read_kind(nt_kind(nt, given)) || nt_kind(nt, given) == NK_NilNode;
  if (!read || (gt != TY_PROC && gt != TY_NIL)) {
    Scope *as = comp_scope_of(c, id);
    char hn[80];
    if (!as) return 0;
    for (int i = 0; i < an; i++) {
      snprintf(hn, sizeof hn, "__undefa%d_%s", i, comp_node_tag(c, id));
      stmts[n++] = te_lvwrite(nt, hn, args[i]);
      lv_set_type(scope_local_intern(as, hn), infer_type(c, args[i]));
      args[i] = te_lvread(nt, hn);
    }
    if (!read) {
      snprintf(hn, sizeof hn, "__undefb_%s", comp_node_tag(c, id));
      stmts[n++] = te_lvwrite(nt, hn, given);
      lv_set_type(scope_local_intern(as, hn), gt == TY_PROC ? TY_PROC : TY_POLY);
      given = te_lvread(nt, hn);
    }
    if (gt != TY_PROC && gt != TY_NIL) {
      int none = te_call(nt, nt_clone_subtree(nt, given), "nil?", -1, -1), pass = nt_new_node(nt, "BlockArgumentNode");
      nt_node_set_ref(nt, pass, "expression", given);
      int conv = te_call(nt, -1, "proc", -1, pass);
      nt_mark_builtin_call(nt, none);
      nt_mark_builtin_call(nt, conv);
      snprintf(hn, sizeof hn, "__undefp_%s", comp_node_tag(c, id));
      stmts[n++] = te_lvwrite(nt, hn, disp_choose(nt, none, nt_new_node(nt, "NilNode"), conv));
      lv_set_type(scope_local_intern(as, hn), TY_POLY);
      given = te_lvread(nt, hn);
    }
    blk = nt_new_node(nt, "BlockArgumentNode");
    nt_node_set_ref(nt, blk, "expression", given);
  }
  for (int i = -1; i < ns; i++) {
    int of = i < 0 ? k : sub[i], no;
    if (an > 1) {
      int held[8];
      for (int j = 0; j < an; j++) held[j] = nt_clone_subtree(nt, args[j]);
      no = disp_raise_undefined_on(c, of, name, te_lvread(nt, rn), held, an);
    }
    else no = enum_undef_answer(c, id, of, name, rn, an ? args[0] : -1, blk);
    if (i < 0) { pick = no; continue; }
    int is = te_call(nt, te_lvread(nt, rn), "instance_of?", te_args1(nt, te_class_test(nt, c->classes[of].name)), -1);
    nt_mark_builtin_call(nt, is);
    pick = disp_choose(nt, is, no, pick);
  }
  /* (a variable of the class may hold nil, whose own NoMethodError it is) */
  if (nt_kind(nt, recv) != NK_SelfNode) {
    int held[8], none = te_call(nt, te_lvread(nt, rn), "nil?", -1, -1);
    for (int j = 0; j < an; j++) held[j] = nt_clone_subtree(nt, args[j]);
    nt_mark_builtin_call(nt, none);
    pick = disp_choose(nt, none, disp_raise_nil_call(c, name, held, an), pick);
  }
  stmts[n++] = pick;
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, stmts, n));
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  comp_grow_node_arrays(c);
  comp_stamp_nodes_from(c, base, id);
  Scope *es = comp_scope_of(c, id);
  if (es) lv_set_type(scope_local_intern(es, rn), rt);
  return 1;
}
/* `x.to_set` on a value whose class the run gives, where some class it can be has a to_set of its own:

     (__tosetr = x; __tosetr.instance_of?(K1) || ... ? __tosetr.to_set { blk } : __tosetr.to_set { blk' })

   The first call is the class's, and the second, marked, the set package's (demr_rewrite_to_set). The classes whose
   method_missing answers have an arm of their own, `__tosetr.method_missing(:to_set) { blk }`. A class whose def,
   alias or undef of to_set may run late has an arm of its own ahead of them, tested with the cells of its versions
   (cplan_enum_version_guard): the class's call, or an undef's NoMethodError. 1 if split. */
static int to_set_split(Compiler *c, int id, TyKind rt) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, conds[3] = { -1, -1, -1 };   /* (by to_set_own_class's answer) */
  int *late = NULL, nlate = 0, clate = 0;
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), over = ty_is_object(rt) ? ty_object_class(rt) : -1;
  char rn[64]; snprintf(rn, sizeof rn, "__tosetr_%s", comp_node_tag(c, id));
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].name || (over >= 0 && !is_descendant(c, k, over)) || !poly_recv_may_be(c, id, k)) continue;
    if (to_set_late_class(c, id, k)) { SP_VEC_ENSURE(late, clate, nlate + 1, 8); late[nlate++] = k; continue; }
    int how = to_set_own_class(c, id, k);
    if (!how || (how == 2 && over >= 0)) continue;
    /* (an object with a def of its own is an instance of its class to instance_of?, and is_a? of its own) */
    const char *tm = is_builtin_reopen(c->classes[k].name) || c->classes[k].is_singleton_of ? "is_a?" : "instance_of?";
    int test = te_call(nt, te_lvread(nt, rn), tm, te_args1(nt, te_class_test(nt, c->classes[k].name)), -1);
    nt_mark_builtin_call(nt, test);
    conds[how] = conds[how] < 0 ? test : disp_choose(nt, conds[how], nt_new_node(nt, "TrueNode"), test);
  }
  if (conds[1] < 0 && conds[2] < 0 && !nlate) return 0;
  int *late_own = sp_xmalloc(sizeof(int) * (size_t)(nlate + 1));
  for (int i = 0; i < nlate; i++) {
    if (cplan_enum_version_guard(c, id, late[i], "to_set", EVG_BOXED | EVG_UNDEF) >= 0) {
      late_own[i] = enum_undef_answer(c, id, late[i], "to_set", rn, -1, blk);
      continue;
    }
    late_own[i] = te_call(nt, te_lvread(nt, rn), "to_set", -1, blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
    nt_node_set_int(nt, late_own[i], "to_set_arm", 1);
    nt_node_set_int(nt, late_own[i], "enum_ver_arm", EVA_MARK(EVA_OWN, late[i]));
  }
  int set = te_call(nt, te_lvread(nt, rn), "to_set", -1, blk), pick = set;
  nt_node_set_int(nt, set, "to_set_arm", 2);
  if (nlate && over >= 0) nt_node_set_int(nt, set, "enum_ver_arm", EVA_MARK(EVA_ENUM, over));   /* (its versions are told apart here) */
  for (int how = 2; how > 0; how--) {
    if (conds[how] < 0) continue;
    int own = te_call(nt, te_lvread(nt, rn), how == 1 ? "to_set" : "method_missing", how == 1 ? -1 : te_args1(nt, ast_sym(nt, "to_set")),
                      blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
    if (how == 1) nt_node_set_int(nt, own, "to_set_arm", 1);
    else {
      comp_sym_intern(c, "to_set");
      nt_set_ignore_visibility(nt, own, 1);
    }
    pick = disp_choose(nt, conds[how], own, pick);
  }
  if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, set, 1);
  nt_set_safe_nav(nt, id, 0);
  for (int i = nlate - 1; i >= 0; i--) {
    int is = te_call(nt, te_lvread(nt, rn), "instance_of?", te_args1(nt, te_class_test(nt, c->classes[late[i]].name)), -1);
    nt_mark_builtin_call(nt, is);
    int live = cplan_enum_version_guard(c, id, late[i], "to_set", EVG_BOXED | EVG_BUILD);
    pick = disp_choose(nt, disp_choose(nt, is, live, nt_new_node(nt, "FalseNode")), late_own[i], pick);
  }
  free(late); free(late_own);
  int stmts[2] = { te_lvwrite(nt, rn, recv), pick };
  if (g_ext_classes) nt_node_set_str(nt, stmts[0], "ext_name", "to_set");   /* (ext_sub_receiver) */
  for (int j = base; j < nt->count; j++)
    if ((nt_kind(nt, j) == NK_LocalVariableReadNode || nt_kind(nt, j) == NK_LocalVariableWriteNode) &&
        strncmp(nt_str(nt, j, "name"), "__tosetr", 8) == 0) nt_node_set_int(nt, j, "depth", 0);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, stmts, 2));
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  comp_grow_node_arrays(c);
  comp_stamp_nodes_from(c, base, id);
  Scope *es = comp_scope_of(c, id);
  if (es) scope_local_intern(es, rn);
  return 1;
}
/* Phase 1: `enum.to_set` -> `Set.new(enum.to_a)` / `Set.__sp_to_set[_nav](enum)`. */
static int demr_rewrite_to_set(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty,
                               const DemrPass *ctx, int *changed) {
  /* enum.to_set == Set.new(enum.to_a) whenever the set package's Set class
     is in the program (an in-place rewrite; Set's initialize adds each
     element, deduplicating).

     Type-aware, hence here and not in the one-shot pre-pass: a class that
     defines its OWN to_set has to keep it. The pre-pass could not tell --
     it runs before class collection, so it rewrote every to_set in the
     program and a `CookieJar#to_set` returning a Hash became a Set, with
     the error landing on whatever the real return type supported several
     lines later (#3378). While the receiver's type is still unresolved,
     wait rather than guess: g_infer_optimistic says the fixpoint has more
     to say.

     The argument count, not just the ArgumentsNode's presence, is what
     matters: a respond_to? probe (desugar_respond_to_probe) always builds
     an ArgumentsNode, even for its no-argument shapes, so gating on "no
     ArgumentsNode at all" never matched a probe and respond_to?(:to_set)
     answered false on a concrete receiver for a method that otherwise
     works (K-026). The shape is LR_TO_SET's row. */
  if (ctx->set_cid < 0) return 0;
  const LowerRow *tsr = lower_row_nt(nt, id, LR_TO_SET);
  int recv = rty->recv;
  if (!tsr || recv < 0) return 0;
  TyKind rt = demr_recv_ty(c, rty);
  if (rt == TY_UNKNOWN && g_infer_optimistic) return 0;   /* not yet known */
  /* (only a nil has reached it so far, `nav(nil)`: an object with a to_set of its own may yet) */
  if (rt == TY_NIL && g_infer_optimistic && !nt_int(nt, id, "to_set_arm", 0) &&
      (an_user_defines_or_reads(c, "to_set") || enum_name_has_versions(c, ctx, "to_set"))) return 0;
  /* (a program's reopened Array or Hash with a to_set of its own answers the call) */
  if (comp_builtin_kind_reopen_mi(c, id, rt, "to_set") >= 0) return 0;
  /* a program's Enumerable#to_set answers every receiver but a Set */
  if (an_enum_prog_call(c, id, "to_set") &&
      (ty_is_hash(rt) || ty_is_array(rt) || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
       rt == TY_STR_RANGE || rt == TY_ENUMERATOR || rt == TY_POLY))
    return 0;   /* (a value of several types: its dispatch picks) */
  /* (a class of the program with a to_set of its own takes the call where the value is of it) */
  int arm = (int)nt_int(nt, id, "to_set_arm", 0);
  if (arm == 1) return 0;
  if (!arm && (an_user_defines_or_reads(c, "to_set") || enum_name_has_versions(c, ctx, "to_set") ||
               (rt == TY_POLY && an_user_defines_method(c, "method_missing"))) &&
      (rt == TY_POLY || (ty_is_object(rt) && (call_target(c, id, ty_object_class(rt), "to_set", CT_METHODS, NULL) < 0 ||
                                              to_set_late_class(c, id, ty_object_class(rt))))) &&
      to_set_split(c, id, rt)) {
    *changed = 1;
    return 1;
  }
  /* Set#to_set is the receiver itself, which is also what keeps a
     `to_set.to_set` chain from nesting one Set.new inside another (#3623) */
  if (ty_is_object(rt) && ty_object_class(rt) == ctx->set_cid && nt_ref(nt, id, "block") < 0) {
    nt_node_set_int(nt, id, "enum_self_result", recv);
    nt_set_itself_call(nt, id);
    nt_node_set_ref(nt, id, "arguments", -1);
    *changed = 1;
    return 1;
  }
  if (ty_is_object(rt)) {
    if (call_target(c, id, ty_object_class(rt), "to_set", CT_METHODS, NULL) >= 0) return 0;
    /* (an Enumerable with no each: its each's NoMethodError, desugar_enum_no_each_call) */
    if (enum_no_each_call_class(c, id) >= 0) return 0;
    /* (and an object with no Enumerable behind it has no to_set: its
       NoMethodError, where Set.new said "value must be enumerable") */
    if (ty_object_class(rt) >= 0 && !comp_enum_behind(c, ty_object_class(rt))) return 0;
  }
  /* (nor have these) */
  if (rt == TY_TIME || rt == TY_MATCHDATA || rt == TY_EXCEPTION || rt == TY_PROC || rt == TY_METHOD || rt == TY_CLASS || rt == TY_REGEX) return 0;
  /* an Array goes in as it is: CRuby's to_set walks it with each,
     and a program's own Array#to_a (`def to_a = map(&:to_s)`) is no
     step of it (the set package walks one so too) */
  /* (a program object too: the package walks its #each, which is
     not what the class's own #to_a has to answer) */
  /* (one of no known type yet may turn out any of these) */
  int asked = rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_NIL || ty_is_array(rt) || ty_is_object(rt) || rt == TY_INT ||
              rt == TY_BIGINT || rt == TY_FLOAT || rt == TY_STRING || rt == TY_SYMBOL || rt == TY_BOOL ||
              rt == TY_RATIONAL || rt == TY_COMPLEX;
  int nav = nt_safe_nav(nt, id) && (asked || ty_is_hash(rt));
  int direct = asked || nav;
  int cst = nt_new_node(nt, "ConstantReadNode");
  int one = nt_new_node(nt, "ArgumentsNode");
  /* Materialize the receiver to a flat array first when going through Set.new:
     Set#initialize iterates its arg via `enum.each`, and to_a rides the
     struct-native / __enum_to_a machinery. */
  int toa = direct ? -1 : nt_new_node(nt, "CallNode");
  if (cst < 0 || one < 0 || (!direct && toa < 0)) return 0;
  if (toa >= 0) {
    int hc = ty_is_hash(rt) ? comp_core_class(c, CORE_HASH) : -1;
    /* (a Hash with the program's #each: what that yields, not Hash#to_a's pairs) */
    int walk = hc >= 0 && call_target(c, id, hc, "each", CT_METHODS, NULL) >= 0 &&
               call_target(c, id, hc, "__enum_to_a", CT_METHODS, NULL) >= 0;
    nt_node_set_str(nt, toa, "name", walk ? "__enum_to_a" : "to_a");
    if (!walk) nt_node_set_int(nt, toa, "made_to_a", 1);
    nt_node_set_ref(nt, toa, "receiver", recv);
    nt_node_set_int(nt, toa, "to_set", 1);
  }
  nt_node_set_str(nt, cst, "name", tsr->target);
  int arg = direct ? recv : toa;
  nt_node_set_arr(nt, one, "arguments", &arg, 1);
  /* (a value that may have no Enumerable behind it, nil in place of
     an Array or an object among them, goes through __sp_to_set,
     which raises for it. `x&.to_set` is __sp_to_set_nav, which
     answers nil for a nil x: the receiver of the call is the class
     from here on, so its own &. would test that) */
  nt_node_set_str(nt, id, "name", nav ? "__sp_to_set_nav" : asked ? "__sp_to_set" : "new");
  /* (the call `[1].method(:to_set)` makes is marked as the
     builtin's; this one is the package's) */
  nt_clear_builtin_call(nt, id);
  nt_set_safe_nav(nt, id, 0);
  nt_node_set_ref(nt, id, "receiver", cst);
  nt_node_set_ref(nt, id, "arguments", one);
  /* a block maps each element on the way in: Set.new's own block
     parameter does exactly that (#3623) */
  comp_grow_node_arrays(c);
  if (toa >= 0) c->nscope[toa] = c->nscope[id];
  c->nscope[cst] = c->nscope[id];
  c->nscope[one] = c->nscope[id];
  *changed = 1;
  return 1;
}

/* Phase 1: `Enumerator::Product.new`, `Enumerator::Chain.new`, and
   `Enumerator.product(*enums) { blk }`. */
static int demr_rewrite_enum_ctor(Compiler *c, NodeTable *nt, int id, const char *nm,
                                  DemrRecvTy *rty, int *changed) {
  int prv = rty->recv;
  if (sp_streq(nm, "new")) {
    /* Enumerator::Product.new(*enums) is Enumerator.product(*enums) without
       a block: Product.new takes none, and ignores one given.
       Enumerator::Chain.new(*enums) -> __enum_chain_of([*enums]): a chain over
       each source's items in order, a splat contributing its elements as
       sources (an Array literal spreads it); #class reports Enumerator::Chain,
       as for Enumerable#chain. No sources give the empty chain. */
    int ppar = prv >= 0 && nt_kind(nt, prv) == NK_ConstantPathNode ? nt_ref(nt, prv, "parent") : -1;
    if (ppar < 0 || nt_kind(nt, ppar) != NK_ConstantReadNode || !nt_name_is(nt, ppar, SYM_ENUMERATOR))
      return 0;
    const char *kname = key_name(c, prv);
    if (kname && sp_streq(kname, "Product")) {
      nt_node_set_ref(nt, id, "receiver", ppar);
      nt_node_set_str(nt, id, "name", "product");
      nt_node_set_ref(nt, id, "block", -1);
      *changed = 1;
      return 1;
    }
    if (kname && sp_streq(kname, "Chain") && nt_ref(nt, id, "block") < 0) {
      int cn; const int *cv = nt_call_args(nt, id, &cn);
      int *els = cn > 0 ? sp_xmalloc(sizeof(int) * (size_t)cn) : NULL;
      if (cn > 0 && !els) return 0;   /* out of memory: leave the call alone */
      for (int k = 0; k < cn; k++) els[k] = cv[k];   /* copy before the node table grows */
      int srcs = nt_new_node(nt, "ArrayNode");
      int nargs = srcs >= 0 ? nt_new_node(nt, "ArgumentsNode") : -1;
      if (nargs >= 0) {
        nt_node_set_arr(nt, srcs, "elements", els, cn);
        nt_node_set_arr(nt, nargs, "arguments", &srcs, 1);
        comp_grow_node_arrays(c);
        c->nscope[srcs] = c->nscope[id];
        c->nscope[nargs] = c->nscope[id];
        nt_node_set_ref(nt, id, "receiver", -1);
        nt_node_set_str(nt, id, "name", "__enum_chain_of");
        int lazy = 0;   /* (a lazy source is run where it is written, as desugar_enumerable_chain has it) */
        for (int k = 0; k < cn; k++) lazy |= chain_is_lazy_valued(c, els[k]);
        if (!lazy) nt_node_set_int(nt, id, "chain_live", 1);
        c->has_chain = 1;
        nt_node_set_ref(nt, id, "arguments", nargs);
        free(els);
        *changed = 1;
        return 1;
      }
      free(els);
    }
    return 0;
  }
  /* Enumerator.product(*enums) { blk } iterates the tuples and answers nil;
     the constructor arm builds the Enumerator, so drive it with #each (#3589) */
  if (sp_streq(nm, "product") && nt_ref(nt, id, "block") >= 0 &&
      prv >= 0 && nt_kind(nt, prv) == NK_ConstantReadNode && nt_name_is(nt, prv, SYM_ENUMERATOR)) {
    int pargs = nt_ref(nt, id, "arguments");
    int inner = nt_new_node(nt, "CallNode");
    if (inner >= 0) {
      nt_node_set_str(nt, inner, "name", "product");
      nt_node_set_ref(nt, inner, "receiver", prv);
      nt_node_set_ref(nt, inner, "arguments", pargs);
      nt_node_set_ref(nt, inner, "block", -1);
      nt_node_set_ref(nt, id, "receiver", inner);
      nt_node_set_str(nt, id, "name", "each");
      nt_node_set_ref(nt, id, "arguments", -1);
      /* the block form answers nil, not the enumerator #each hands back */
      nt_node_set_int(nt, id, "foreach_nil_result", 1);
      comp_grow_node_arrays(c);
      c->nscope[inner] = c->nscope[id];
      *changed = 1;
      return 1;
    }
  }
  return 0;
}

/* Phase 3: `Hash[k: v]` keyword literal and `struct[member_literal] = v`. */
static int demr_rewrite_brackets(Compiler *c, NodeTable *nt, int id, const char *nm,
                                 DemrRecvTy *rty, const DemrPass *ctx, int *changed) {
  if (sp_streq(nm, "[]")) {
    int krc = rty->recv;
    if (krc >= 0 && nt_kind(nt, krc) == NK_ConstantReadNode &&
        key_name(c, krc) && sp_streq(key_name(c, krc), "Hash")) {
      int kac; const int *kav = nt_call_args(nt, id, &kac);
      if (kac == 1 && kav && nt_kind(nt, kav[0]) == NK_KeywordHashNode) {
        int en2 = 0;
        const int *els2 = nt_arr(nt, kav[0], "elements", &en2);
        int hn2 = nt_new_node(nt, "HashNode");
        if (hn2 >= 0) {
          nt_node_set_arr(nt, hn2, "elements", els2, en2);
          comp_grow_node_arrays(c);
          c->nscope[hn2] = c->nscope[id];
          nt_node_set_str(nt, id, "name", "__hash_brackets_kw");
          nt_node_set_ref(nt, id, "receiver", hn2);
          nt_node_set_ref(nt, id, "arguments", -1);
          *changed = 1;
        }
      }
    }
    return 1;
  }
  /* struct[member_literal] = v rewrites to the generated writer, so the
     member's type unifies with the value like any accessor write; a class
     with a `[]=` of its own takes the call */
  if (sp_streq(nm, "[]=")) {
    if (ctx->has_struct && rty->recv >= 0) {
      int wac; const int *wav = nt_call_args(nt, id, &wac);
      if (wac == 2 && wav) {
        TyKind wrt = demr_recv_ty(c, rty);
        if (ty_is_object(wrt) && c->classes[ty_object_class(wrt)].is_struct &&
            call_target(c, id, ty_object_class(wrt), "[]=", CT_METHODS, NULL) < 0) {
          ClassInfo *wsc = &c->classes[ty_object_class(wrt)];
          int wmi = struct_member_idx(c, wsc, wav[0]);
          if (wmi < 0) wmi = struct_member_idx_float(c, wsc, wav[0]);
          if (wmi >= 0) {
            char wn[300]; snprintf(wn, sizeof wn, "%s=", wsc->ivars[wmi] + 1);
            /* (Struct#[]= stores the member itself: a writer the program gives it, `def n=(v) = self[:n] = v * 10`, is
               not run) */
            if (an_user_defines_method(c, wn)) return 1;
            int one = nt_new_node(nt, "ArgumentsNode");
            if (one >= 0) {
              int varg = wav[1];
              nt_node_set_arr(nt, one, "arguments", &varg, 1);
              nt_node_set_str(nt, id, "name", wn);
              nt_node_set_ref(nt, id, "arguments", one);
              nt_set_ignore_visibility(nt, id, 1);   /* (whatever the writer's visibility: `private :n=`) */
              comp_grow_node_arrays(c);
              c->nscope[one] = c->nscope[id];
              *changed = 1;
            }
          }
        }
      }
    }
    return 1;
  }
  return 0;
}

/* Phase 3: default/default= on an un-narrowed empty-hash local. */
static int demr_rewrite_default_hash(Compiler *c, NodeTable *nt, int id,
                                     DemrRecvTy *rty, DemrPass *ctx, int *changed) {
  (void)id;
  Scope *dsc = NULL; const char *dvn = NULL;
  LocalVar *dlv = demr_lvar_read(c, nt, rty->recv, &dsc, &dvn);
  /* (a parameter, or a local every write of which is an empty Hash: a block's parameter an inlined body
     binds is given a value that is no Hash of its own. A Hash.new with a default or a block counts where
     the local gets default_proc=, as a Hash of any keys: a store by another name may give it one) */
  if (dlv && dlv->type == TY_UNKNOWN && demr_recv_ty(c, rty) == TY_UNKNOWN) {
    TyKind dt = dlv->is_param || local_all_writes_empty_hash_or_new(c, dsc, dvn) ? TY_SYM_POLY_HASH
                : local_all_writes_hash_new_or_empty(c, dsc, dvn) && demr_gets_default_proc(c, ctx, dlv)
                  ? TY_POLY_POLY_HASH : TY_UNKNOWN;
    if (dt != TY_UNKNOWN) {
      lv_set_type(dlv, dt);
      *changed = 1;
    }
  }
  return 1;
}

/* Phase 3: `recv.<m>(args).each { blk }` -> `recv.<m>(args) { blk }`. */
static int demr_rewrite_each_fuse(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  /* `recv.<m>(args).each { blk }` IS `recv.<m>(args) { blk }`: Enumerator#each
     runs the method the Enumerator came from with that block, and answers
     what THAT method answers -- the receiver for each_with_index, the memo
     for each_with_object, the mapped array for map. Read instead as an
     iteration over the values the Enumerator yields, it answered those values
     (#4332), and over an each_with_index Enumerator it did not compile at all
     (#4331). `lazy` is left alone: its block form is not its each form. */
  if (nt_ref(nt, id, "block") < 0 ||
      /* ...but never a synthesized one. `Enumerator.product(a, b) { blk }` is
         lowered to `Enumerator.product(a, b).each { blk }` above (#3589), and
         rewriting that back left the two rules undoing each other until the
         fixpoint gave up, with the block never run. The foreach_nil_result marker is
         what that lowering leaves behind, and `lowered_each` the string
         range's block-driven step (#4962). */
      nt_int(nt, id, "foreach_nil_result", 0) || nt_int(nt, id, "lowered_each", 0))
    return 0;
  int er = rty->recv;
  if (demr_call_argc(nt, id) != 0 || er < 0 || nt_kind(nt, er) != NK_CallNode ||
      nt_ref(nt, er, "block") >= 0 || nt_ref(nt, er, "receiver") < 0)
    return 0;
  const char *wrn = nt_str(nt, er, "name");
  /* (an each_entry renamed to each answers the Enumerator, not what the map or select makes of the block's values) */
  if (wrn && nt_int(nt, id, "enum_self_result", -1) == er && poly_blockless_enum_name(wrn)) return 0;
  /* ...also `v.with_object(memo).each { }` over a value known only at run
     time: with_object's own dispatch (desugar_builtin_enum_calls) answers
     it for an Enumerator and raises for the rest, as the inner call does */
  int wo_poly = 0, wo_enum = 0;
  if (wrn && is_with_object_alias(wrn)) {
    TyKind wrt = infer_type(c, nt_ref(nt, er, "receiver"));
    if (sp_streq(wrn, "with_object") && wrt == TY_POLY) wo_poly = 1;
    else if (wrt == TY_ENUMERATOR) wo_enum = demr_call_argc(nt, er) == 1;
  }
  /* a typed object of a class with Enumerable, whose blockless each_with_index is not typed until the call is
     renamed to the builtin's copy, which the chain waits for (the block form has the copy) */
  int ewi_obj = 0;
  if (wrn && sp_streq(wrn, "each_with_index") && nt_ref(nt, er, "arguments") < 0) {
    TyKind ot = infer_type(c, nt_ref(nt, er, "receiver"));
    ewi_obj = ty_is_object(ot) && comp_enum_reaches(c, ty_object_class(ot)) &&
              !call_answers(c, er, ty_object_class(ot), "each_with_index", 0, NULL);
  }
  /* a Range's `r.filter_map.each { }`, `r.partition.each { }`: the blockless walk has no type of its own there */
  int rng = wrn && nt_ref(nt, er, "arguments") < 0 && poly_blockless_walk_enum_name(wrn) &&
            infer_type(c, nt_ref(nt, er, "receiver")) == TY_RANGE && an_reopen_owner(c, er, CORE_RANGE) < 0 &&
            !an_enum_reopen_serves(c, er, TY_RANGE, wrn) &&
            comp_builtin_kind_reopen_mi(c, id, TY_ENUMERATOR, "each") < 0;   /* (an Enumerator#each of the program's) */
  if (!wo_poly && !wo_enum && !ewi_obj && !rng && demr_recv_ty(c, rty) != TY_ENUMERATOR) return 0;
  const char *ern = wrn;
  if (!ern || sp_streq(ern, "lazy") || sp_streq(ern, "+")) return 0;   /* (nor does Enumerator#+ run a block) */
  /* (Enumerator.product answers nil with a block, and its product's each the product) */
  if (sp_streq(ern, "product") && nt_kind(nt, nt_ref(nt, er, "receiver")) == NK_ConstantReadNode) return 0;
  /* (slice_before(pat) and slice_after(pat) take a pattern or a
     block, never both: the block is the groups' each's) */
  if ((sp_streq(ern, "slice_before") || sp_streq(ern, "slice_after")) && nt_ref(nt, er, "arguments") >= 0)
    return 0;
  /* a boxed receiver's to_enum (desugar_to_enum) builds the
     Enumerator and takes no block: with one it is the receiver's
     own each, which answers what each answers */
  if (sp_streq(ern, "__poly_enum_for")) ern = "each";
  /* ...as is an Enumerator's own to_enum or enum_for with no
     arguments: its each is the receiver's each */
  else if (is_enumerator_maker(ern) && nt_ref(nt, er, "arguments") < 0) ern = "each";
  /* ...and a program receiver's `to_enum(:m)` helper is m itself, whose
     block form returns what Enumerator#each returns */
  else if (strncmp(ern, "__to_enum#", 10) == 0) ern += 10;
  else if (strncmp(ern, "__to_win_enum#", 14) == 0) ern += 14;
  /* ...but a program's own method that takes no block (`def en =
     [1, 2].each`) answers an Enumerator of something else: given
     the block it would ignore it, so the Enumerator's each runs */
  else if (demr_user_method_ignores_block(c, er)) return 0;
  int source = nt_ref(nt, er, "receiver");
  /* (the to_a a Range's blockless call reads through, demr_rewrite_range_enum0: the block form walks
     the Range itself and answers it, `(1..3).each_with_index.each { }` the Range) */
  if (nt_kind(nt, source) == NK_CallNode && nt_int(nt, source, "range_hop", 0))
    source = nt_ref(nt, source, "receiver");
  /* Keep an Enumerator's each_slice/each_cons chained onto `.each` so
     sp_Enumerator_regroup streams groups lazily instead of draining
     the source via to_a before the first block iteration. */
  if (is_each_window(ern)) {
    int win_src = source;
    if (nt_kind(nt, source) == NK_CallNode && nt_str(nt, source, "enum_hop") &&
        nt_ref(nt, source, "receiver") >= 0)
      win_src = nt_ref(nt, source, "receiver");
    if (infer_type(c, win_src) == TY_ENUMERATOR) return 0;
  }
  /* A window over an Enumerator can already have its element Array
     interposed. The fused block still answers the original source. */
  if (is_each_window(ern) && nt_str(nt, source, "enum_hop"))
    nt_node_set_int(nt, id, "enum_self_result", nt_ref(nt, source, "receiver"));
  /* (a boxed receiver's `x.map!.each { }`: the block form's loop takes
     a Hash's pairs, where the Enumerator's receiver check raises
     NoMethodError, sp_poly_bang_recv_check) */
  if ((sp_streq(ern, "map!") || sp_streq(ern, "collect!")) && infer_type(c, source) == TY_POLY)
    nt_node_set_int(nt, id, "bang_each_recv", 1);
  if (ewi_obj) nt_node_set_int(nt, id, "enum_stream_walk", 1);
  nt_node_set_str(nt, id, "name", ern);
  nt_node_set_ref(nt, id, "receiver", source);
  /* (an each a pass wrote, a send's `e.send(:each) { }`, had no site copy of its own: it takes the
     Enumerator's call's, which the fold leaves behind, or the name's shared one) */
  if (nt_int(nt, id, "enum_copy", -1) < 0) {
    int ec = nt_int(nt, er, "enum_copy", -1);
    if (ec >= 0) nt_node_set_int(nt, id, "enum_copy", ec);
    else enum_send_copy_take(nt, id);
  }
  int ira = nt_ref(nt, er, "arguments");
  if (ira >= 0) nt_node_set_ref(nt, id, "arguments", ira);
  *changed = 1;
  return 1;
}

/* Phase 3: `each_with_index` on bang Enumerators, Ranges, and Structs. */
static int demr_rewrite_each_with_index(Compiler *c, NodeTable *nt, int id, const char *nm,
                                        DemrRecvTy *rty, const DemrPass *ctx, int *changed) {
  /* an Enumerator's each_with_index with a block is its with_index:
     the same pairs, the same value, and the walk that writes a gsub!'s
     or a map!'s block values back to its receiver */
  int eci = comp_core_class(c, CORE_ENUMERATOR);
  if (rty->recv >= 0 && demr_recv_ty(c, rty) == TY_ENUMERATOR && demr_bang_enum_source(c, rty->recv) &&
      nt_ref(nt, id, "arguments") < 0 &&
      nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
      (eci < 0 || (!call_answers(c, -1, eci, "each_with_index", 0, NULL) &&
                   !call_answers(c, -1, eci, "with_index", 0, NULL)))) {
    if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", "each_with_index");
    nt_node_set_str(nt, id, "name", "with_index");
    *changed = 1;
    return 1;
  }
  if (demr_rewrite_range_enum0(c, nt, id, rty, changed)) return 1;
  return demr_rewrite_struct_iter(c, nt, id, nm, 1, rty, ctx, changed);
}

/* Phase 3: `find_all` -> `select` on builtin containers. */
static int demr_rewrite_find_all(Compiler *c, NodeTable *nt, int id, const char *nm,
                                 DemrRecvTy *rty, int *changed) {
  if (an_enum_prog_call(c, id, nm)) return 0;   /* a program's Enumerable#find_all runs */
  int frc = rty->recv;
  TyKind frt = demr_recv_ty(c, rty);
  /* an Array subclass instance whose find_all is Array's answers as its
     Array (one with arguments, a splat a super hands on, stays find_all:
     select with an argument is Kernel's) */
  { TyKind fsk = TY_UNKNOWN;
    if (ty_is_object(frt) && nt_ref(nt, id, "arguments") < 0 &&
        comp_arysub_call(c, id, frt, &fsk) && ty_is_array(fsk)) frt = fsk; }
  /* NOT hashes: Hash#find_all answers an array of pairs (the Enumerable
     contract), while Hash#select answers a hash -- the existing hash
     find_all machinery keeps that shape */
  int frt_open = frt == TY_UNKNOWN && frc >= 0 && nt_kind(nt, frc) == NK_ArrayNode &&
                 !demr_any_class_defines(c, id, "find_all", CT_METHODS);
  /* an Array or Range reopening's own find_all (or one a module it
     includes gives it) answers the call, ahead of select */
  int fa_enum = frt == TY_ENUMERATOR && nt_ref(nt, id, "block") >= 0;
  if ((ty_is_array(frt) || frt == TY_RANGE || frt_open || fa_enum) &&
      an_reopen_owner(c, id, frt == TY_RANGE ? CORE_RANGE : fa_enum ? CORE_ENUMERATOR : CORE_ARRAY) < 0 &&
      !(fa_enum && an_reopen_owner_named(c, id, CORE_ENUMERATOR, "select") >= 0)) {
    nt_node_set_str(nt, id, "name", "select");
    /* (on self it is the Array's select, not Kernel's: desugar_self_kernel_call) */
    if (frc >= 0 && nt_kind(nt, frc) == NK_SelfNode) nt_node_set_int(nt, id, "self_kfn", 1);
    /* a blockless one's Enumerator still says find_all */
    if (nt_ref(nt, id, "block") < 0) nt_node_set_str(nt, id, "enum_label", "find_all");
    else nt_node_set_str(nt, id, "written_name", "find_all");   /* (an_blockless_arm_name) */
    *changed = 1;
    return 1;
  }
  return 0;
}

/* Phase 3: `member?` -> `include?` on builtin containers (#2388). */
static int demr_rewrite_member_p(Compiler *c, NodeTable *nt, int id, const char *nm,
                                 DemrRecvTy *rty, int *changed) {
  int mrc = rty->recv;
  if (nt_ref(nt, id, "block") >= 0 || demr_call_argc(nt, id) != 1 || mrc < 0) return 0;
  /* (a splat's count is the run's, and the receiver's type may widen yet: a forwarder's `member?(*args)` keeps its
     name, and with it the methods that take what its callers pass) */
  { int mac; const int *mav = nt_call_args(nt, id, &mac);
    if (nt_argv_has_splat(nt, mav, mac)) return 0; }
  TyKind mrt = demr_recv_ty(c, rty);
  /* a not-yet-narrowed local holding an empty [] literal is still an
     array; restrict the UNKNOWN case to plain variable/literal receivers
     so a not-yet-typed method-call chain keeps its own path */
  int mrt_open = mrt == TY_UNKNOWN && nt_kind(nt, mrc) == NK_ArrayNode &&
                 !demr_any_class_defines(c, id, nm, 0);
  if ((ty_is_array(mrt) || ty_is_hash(mrt) || mrt == TY_RANGE || mrt_open) &&
      !an_builtin_reopen_answers(c, id, "member?", mrc, mrt, 0)) {
    /* (member? is a method of its own, which a reopening's include? does not answer: the builtin's alone) */
    int own = an_builtin_reopen_answers(c, id, "include?", mrc, mrt, 0);
    if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", "member?");   /* (a nil receiver's NoMethodError names it) */
    nt_node_set_str(nt, id, "name", "include?");
    if (own) nt_mark_builtin_call(nt, id);
    *changed = 1;
    return 1;
  }
  return 0;
}

/* Phase 3: `reverse_each` on Enumerator chains and Hash receivers. */
static int demr_rewrite_reverse_each(Compiler *c, NodeTable *nt, int id, const char *nm,
                                     DemrRecvTy *rty, int *changed) {
  /* `arr.each_index.reverse_each { }` / `.each_with_index.reverse_each { }`:
     the blockless inner call answers an Enumerator, and reverse_each has no
     arm for one, so the whole chain was refused -- though `.each` on the
     same Enumerator works and `.to_a` on it answers the right elements.
     Interpose to_a, exactly as the Range chains below do, and the array
     machinery serves it (#4302). */
  int rr = rty->recv;
  if (rr >= 0 && nt_kind(nt, rr) == NK_CallNode && nt_ref(nt, rr, "block") < 0) {
    const char *rrn = nt_str(nt, rr, "name");
    /* `each` belongs here with the index enumerators: it reaches the
       array machinery on its own, but then answers the array it walked
       rather than the Enumerator, and the marked hop below is what carries
       the receiver through (#4325). */
    if (rrn && demr_call_argc(nt, rr) == 0 &&
        (sp_streq(rrn, "each_index") || sp_streq(rrn, "each_with_index") ||
         sp_streq(rrn, "each") || sp_streq(rrn, "each_entry")) &&
        demr_recv_ty(c, rty) == TY_ENUMERATOR)
      return demr_interpose_to_a(c, nt, id, 1, changed);
  }
  /* Hash#reverse_each { |k, v| }: desugar to to_a.reverse_each so the
     existing pair-array destructure serves the two-param block (#2372). The
     to_a hop is marked (enum_recv), so the value emitter answers the Hash
     itself, as CRuby's reverse_each answers its receiver. */
  if (nt_ref(nt, id, "block") >= 0 && rr >= 0 && !an_enum_prog_call(c, id, nm) &&
      ty_is_hash(demr_recv_ty(c, rty))) {
    demr_interpose_to_a(c, nt, id, 1, changed);
    return 1;
  }
  return 0;
}

/* Phase 3: `rfind` -> `find` (with `rfind` flag or interposed `reverse`). */
static int demr_rewrite_rfind(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  if (demr_rewrite_find_nil(c, nt, id, rty, changed)) return 1;
  int rrc = rty->recv;
  /* an empty `[]` literal receiver infers TY_UNKNOWN but is an array all
     the same -- rfind on it must still desugar (to yield nil) (#2367) */
  int rrc_empty_lit = 0;
  if (rrc >= 0 && nt_kind(nt, rrc) == NK_ArrayNode) {
    int en = 0;
    nt_arr(nt, rrc, "elements", &en);
    rrc_empty_lit = en == 0;
  }
  int rrc_yield = rrc >= 0 && nt_kind(nt, rrc) == NK_YieldNode;
  /* (a block handed on as `&b` is made the literal it stands for first,
     desugar_value_callable_forwards, and lowered then: as `&b` the find
     it became had no arm for it) */
  int rblk = nt_ref(nt, id, "block");
  if (rblk >= 0 && nt_kind(nt, rblk) == NK_BlockArgumentNode) return 0;
  if (rrc >= 0 && !rrc_yield && (rrc_empty_lit || ty_is_array(demr_recv_ty(c, rty)))) {
    /* a typed array's block form is walked backwards by the find loop
       itself (the "rfind" flag below); a poly receiver goes through the
       generic find clone, which only walks forwards, so it needs the
       reversed copy as its receiver */
    int rev = rblk >= 0 ? -1 : an_interpose_recv_call(c, id, "reverse", -1);
    if (rev < 0) nt_node_set_int(nt, id, "rfind", 1);
    nt_node_set_str(nt, id, "name", "find");
    *changed = 1;
    return 1;
  }
  return 0;
}

/* Phase 3: `poly_ary.sum { blk }` -> `poly_ary.map { blk }.sum` (sum_map). */
static int demr_rewrite_poly_sum(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  int sblk = nt_ref(nt, id, "block");
  if (sblk < 0 || rty->recv < 0 || demr_call_argc(nt, id) != 0) return 0;
  /* a block that breaks out of the sum answers the break value: the
     mapped copy would break out of the map and sum what it gave (#4918) */
  if (nt_kind(nt, sblk) == NK_BlockNode && vp_first_jump(c->nt, nt_ref(nt, sblk, "body"), VJ_BREAK) >= 0)
    return 0;
  if (demr_recv_ty(c, rty) != TY_POLY_ARRAY) return 0;
  int mapc = an_interpose_recv_call(c, id, "map", -1);
  if (mapc < 0) return 0;
  nt_node_set_ref(nt, mapc, "block", sblk);
  /* emitted as the one walk it stands for (emit_sum_of_map_expr) */
  nt_node_set_int(nt, mapc, "sum_map", 1);
  nt_node_set_ref(nt, id, "block", -1);
  *changed = 1;
  return 1;
}

/* Phase 3: `Hash#store(k, v)` -> `[]=`. */
static int demr_rewrite_hash_store(Compiler *c, NodeTable *nt, int id, const char *nm,
                                   DemrRecvTy *rty, int *changed) {
  int hrc = rty->recv;
  /* (a block store leaves unused goes with the rename: store_block_unused) */
  int sblk = nt_ref(nt, id, "block"), sdrop = sblk >= 0 && store_block_unused(c, id);
  if (hrc >= 0 && demr_call_argc(nt, id) == 2 && (sblk < 0 || sdrop) &&
      an_reopen_owner(c, id, CORE_HASH) < 0) {
    /* (not where a Hash reopen defines its own store) */
    TyKind hrt = demr_recv_ty(c, rty);
    /* ...and on a Hash subclass instance whose class chain has no store of
       its own: Hash's []=, even where the class defines its own []=, which
       Hash#store does not call. Not where the class undefines store or
       makes it private (NoMethodError on a receiver other than self), nor
       where a Hash reopen defines its own []=. The visibility is the one
       the plan answers where the call runs; the undef is the tables' (the
       call is renamed, so no entry of store's tells at run time whether it
       has run). */
    int scid = ty_is_object(hrt) ? ty_object_class(hrt) : -1;
    int sub = scid >= 0 && comp_ary_is_hash(c, scid) &&
              (cplan_builtin_call(c, id) ||
               (comp_arysub_name_is_array(c, id, scid, nm) && !cplan_undefined(c, scid, 0, nm) &&
                (cplan_method_vis(c, id, scid, nm, 0, NULL) == SP_VIS_PUBLIC ||
                 nt_kind(nt, hrc) == NK_SelfNode))) &&
              comp_builtin_kind_reopen_mi(c, id, TY_POLY_POLY_HASH, "[]=") < 0;
    /* (where a class of the program has a store of its own, a receiver
       typed a Hash now may be widened by a later round to hold that
       class too, and its method is no []=: the rename waits for the
       settled types, the pass after the fixpoint) */
    if (ty_is_hash(hrt) && !sub && an_user_defines_or_reads(c, "store")) return 1;
    if (ty_is_hash(hrt) || sub) {
      int own_aset = ty_is_hash(hrt) && comp_builtin_kind_reopen_mi(c, id, hrt, "[]=") >= 0;
      if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", "store");   /* (cplan_call_name) */
      nt_node_set_str(nt, id, "name", "[]=");
      if (sdrop) nt_node_set_ref(nt, id, "block", -1);
      if (sub || own_aset) nt_mark_builtin_call(nt, id);
      *changed = 1;
    }
  }
  return 1;
}

/* Phase 3: `Numeric#step` keyword forms -> positional `(limit, step)`. */
static int demr_rewrite_step_kw(Compiler *c, NodeTable *nt, int id, DemrRecvTy *rty, int *changed) {
  if (rty->recv < 0) return 0;
  int sargs = nt_ref(nt, id, "arguments"), sac = 0;
  const int *sav = sargs >= 0 ? nt_arr(nt, sargs, "arguments", &sac) : NULL;
  if (sac > 2 || nt_argv_kwh(nt, sav, sac) < 0 || step_kw_own_method(c, id)) return 0;
  int kwh = sav[sac - 1];
  int en = 0;
  const int *els = nt_arr(nt, kwh, "elements", &en);
  int to_v = -1, by_v = -1, other = 0, by_first = 0;
  for (int e = 0; e < en; e++) {
    int kk = nt_ref(nt, els[e], "key");
    const char *kn = (kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode) ? nt_str(nt, kk, "value") : NULL;
    if (kn && sp_streq(kn, "to")) to_v = nt_ref(nt, els[e], "value");
    else if (kn && sp_streq(kn, "by")) { by_v = nt_ref(nt, els[e], "value"); by_first = to_v < 0; }
    else other = 1;
  }
  if (sac == 2 && to_v >= 0 && !other) return 0;       /* step(limit, to: T) raises (emit_num_step_bad_step) */
  if (sac == 2 && to_v < 0) to_v = sav[0];   /* step(limit, by: B) */
  if (other && step_kw_unknown(c, nt, id, sargs)) { *changed = 1; return 1; }
  if (!other && by_v >= 0 && (to_v >= 0 || sac == 1)) {
    step_kw_positional(c, nt, id, sargs, to_v, by_v, by_first && sac == 1);
    *changed = 1;
    return 1;
  }
  return 0;
}

/* A CallNode's rewrites keyed by its method name, ahead of the array-enum
   ones: Enumerator and Hash chains, Struct and Set members, the finders, step
   and % (desugar_enum_method_recv's rewrites, in their order) */
static int desugar_enum_named_call(Compiler *c, int id, NodeTable *nt, const char *nm,
                                   DemrRecvTy *rty, DemrPass *ctx, int *changed) {
  if (!nm || !nm[0]) return 0;
  /* 1. Rewrites that run ahead of explicit class-method `self.m` receiver drop. */
  switch (nm[0]) {
  case 'w':
    if (demr_rewrite_with_chain(c, nt, id, nm, rty, changed)) return 1;
    break;
  case 'e':
    if (demr_rewrite_each_entry_and_chain(c, nt, id, nm, rty, changed)) return 1;
    break;
  case 't':
    if (rewrite_poly_to_h_block(c, id, nt, nm, rty, ctx, 0)) { *changed = 1; return 1; }
    if (sp_streq(nm, "to_set") && demr_rewrite_to_set(c, nt, id, rty, ctx, changed)) return 1;
    break;
  case 'n':
  case 'p':
    if (demr_rewrite_enum_ctor(c, nt, id, nm, rty, changed)) return 1;
    break;
  default:
    break;
  }

  /* 2. Explicit `self.` receiver inside a class-method body: self IS the
     class there, so a call that resolves to a sibling/inherited class
     method drops the receiver and rides the bare-call cmethod dispatch
     (`def self.go; self.maker; end`). A writer goes the same way (`def
     self.reset; self.table_name = "t"; end`): kept, its self was a class
     no arm took a setter on, and the call was refused. Names with no
     matching class method (self.class, self.name, ...) keep their
     receiver. */
  if (rty->recv >= 0 && nt_kind(nt, rty->recv) == NK_SelfNode &&
      !nt_int(nt, rty->recv, "ie_rself", 0) && !nt_pass_flag(nt, rty->recv, NT_PF_IE_SELF) &&
      ie_class_eval_target(c, id) < -1 && ie_class_of(c, id) == -1) {   /* a rebindable block's self is whatever instance_exec binds */
    Scope *ssc = comp_scope_of(c, id);
    if (ssc && ssc->is_cmethod && ssc->class_id >= 0 &&
        call_target(c, id, ssc->class_id, nm, CT_CMETHOD, NULL) >= 0) {
      nt_node_set_ref(nt, id, "receiver", -1);
      *changed = 1;
      return 1;
    }
  }

  /* 3. Post-`self.` rewrites dispatched by first character of the method name. */
  switch (nm[0]) {
  case '[':
    return demr_rewrite_brackets(c, nt, id, nm, rty, ctx, changed);
  case '%':
    if (sp_streq(nm, "%")) {
      /* (range) % n is Range#step(n) (the arithmetic-sequence operator) */
      if (rty->recv >= 0 && demr_call_argc(nt, id) == 1 && nt_ref(nt, id, "block") < 0) {
        TyKind prt = demr_recv_ty(c, rty);
        if (prt == TY_RANGE || prt == TY_FLOAT_RANGE) {
          nt_node_set_str(nt, id, "name", "step");
          nt_node_set_int(nt, id, "step_pct", 1);   /* an arithmetic sequence's #inspect shows the name written */
          *changed = 1;
        }
      }
      return 1;
    }
    break;
  case 'a':
    if (sp_streq(nm, "any?") || sp_streq(nm, "all?"))
      return demr_narrow_empty_hash_pred(c, nt, id, rty, changed);
    break;
  case 'b':
    if (sp_streq(nm, "begin"))
      return demr_str_array_end_alias(c, nt, id, rty, "first", changed);
    break;
  case 'c':
    if (sp_streq(nm, "collect") || sp_streq(nm, "cycle"))
      return demr_rewrite_range_enum0(c, nt, id, rty, changed);
    if (sp_streq(nm, "codepoints") && nt_ref(nt, id, "block") >= 0 &&
        nt_str(nt, id, "written_name") && sp_streq(nt_str(nt, id, "written_name"), "each_codepoint")) {
      /* the receiver widened after the walk above was chosen (a String that
         also comes out of a mixed Array): each_codepoint again, which the
         boxed receiver has an arm for */
      if (rty->recv >= 0 && demr_recv_ty(c, rty) != TY_STRING) {
        nt_node_set_str(nt, id, "name", "each_codepoint");
        *changed = 1;
        return 1;
      }
    }
    break;
  case 'd':
    if (sp_streq(nm, "default=") || sp_streq(nm, "default"))
      return demr_rewrite_default_hash(c, nt, id, rty, ctx, changed);
    if (sp_streq(nm, "detect"))
      return demr_rewrite_find_nil(c, nt, id, rty, changed);
    break;
  case 'e':
    if (sp_streq(nm, "each"))
      return demr_rewrite_each_fuse(c, nt, id, rty, changed);
    if (sp_streq(nm, "each_with_index"))
      return demr_rewrite_each_with_index(c, nt, id, nm, rty, ctx, changed);
    if (sp_streq(nm, "empty?"))
      return demr_narrow_empty_hash_pred(c, nt, id, rty, changed);
    if (sp_streq(nm, "each_with_object")) {
      /* an empty-hash local passed as the memo becomes a general boxed
         key/value hash so any key type the block writes fits, matching the
         inline each_with_object({}) memo (#2969) */
      int eac; const int *eav = nt_call_args(nt, id, &eac);
      if (eac >= 1 && eav) {
        Scope *esc = NULL; const char *evn = NULL;
        LocalVar *elv = demr_lvar_read(c, nt, eav[0], &esc, &evn);
        if (elv && elv->type == TY_UNKNOWN && infer_type(c, eav[0]) == TY_UNKNOWN &&
            local_all_writes_empty_hash(c, esc, evn)) {
          lv_set_type(elv, TY_POLY_POLY_HASH);
          rty->have_rt = 0;
          *changed = 1;
        }
      }
      return 0;
    }
    if (sp_streq(nm, "each_codepoint")) {
      /* each_codepoint with a block is the codepoints walk: the same
         characters, the same ordinals, and the receiver as its value. The
         blockless form stays, an Enumerator of its own (#7198). */
      if (nt_ref(nt, id, "arguments") < 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockNode &&
          rty->recv >= 0 && demr_recv_ty(c, rty) == TY_STRING) {
        if (!nt_str(nt, id, "written_name")) nt_node_set_str(nt, id, "written_name", "each_codepoint");
        nt_node_set_str(nt, id, "name", "codepoints");
        *changed = 1;
        return 1;
      }
      return 0;
    }
    if (sp_streq(nm, "each_grapheme_cluster"))
      return demr_rewrite_grapheme(c, nt, id, nm, rty, changed);
    if (sp_streq(nm, "end"))
      return demr_str_array_end_alias(c, nt, id, rty, "last", changed);
    if (sp_streq(nm, "each_pair"))
      return demr_rewrite_struct_iter(c, nt, id, nm, 0, rty, ctx, changed);
    break;
  case 'f':
    if (sp_streq(nm, "find_all"))
      return demr_rewrite_find_all(c, nt, id, nm, rty, changed);
    if (sp_streq(nm, "find"))
      return demr_rewrite_find_nil(c, nt, id, rty, changed);
    break;
  case 'g':
    if (sp_streq(nm, "grapheme_clusters"))
      return demr_rewrite_grapheme(c, nt, id, nm, rty, changed);
    break;
  case 'i':
    if (sp_streq(nm, "inject"))
      return demr_rewrite_reduce_indexed(c, nt, id, rty, changed);
    break;
  case 'm':
    if (sp_streq(nm, "map"))
      return demr_rewrite_range_enum0(c, nt, id, rty, changed);
    if (sp_streq(nm, "member?"))
      return demr_rewrite_member_p(c, nt, id, nm, rty, changed);
    break;
  case 'n':
    if (sp_streq(nm, "none?"))
      return demr_narrow_empty_hash_pred(c, nt, id, rty, changed);
    break;
  case 'o':
    if (sp_streq(nm, "one?"))
      return demr_narrow_empty_hash_pred(c, nt, id, rty, changed);
    break;
  case 'r':
    if (sp_streq(nm, "reverse_each"))
      return demr_rewrite_reverse_each(c, nt, id, nm, rty, changed);
    if (sp_streq(nm, "reduce"))
      return demr_rewrite_reduce_indexed(c, nt, id, rty, changed);
    if (sp_streq(nm, "rfind"))
      return demr_rewrite_rfind(c, nt, id, rty, changed);
    break;
  case 's':
    if (sp_streq(nm, "sum"))
      return demr_rewrite_poly_sum(c, nt, id, rty, changed);
    if (sp_streq(nm, "store"))
      return demr_rewrite_hash_store(c, nt, id, nm, rty, changed);
    if (sp_streq(nm, "step"))
      return demr_rewrite_step_kw(c, nt, id, rty, changed);
    break;
  case 'w':
    /* <stored enumerator>.with_object(memo) { } (LR_WITH_OBJECT's row): the
       Enumerator's each_with_object, which walks it as it is pulled (covers
       both statement and value forms, with the memo's own typing). Drained to
       an array first, an endless one never reached a block that breaks.
       Type-aware, hence fixpoint. */
    if (sp_streq(nm, "with_object")) {
      const LowerRow *wor = lower_row_nt(nt, id, LR_WITH_OBJECT);
      if (wor && demr_recv_ty(c, rty) == TY_ENUMERATOR && !enumerator_own_with_object(c, id)) {
        nt_node_set_str(nt, id, "name", wor->target);
        *changed = 1;
        return 1;
      }
    }
    break;
  case 'y':
    if (sp_streq(nm, "yield")) {
      /* Proc#yield is exactly #call */
      if (rty->recv >= 0 && demr_recv_ty(c, rty) == TY_PROC) {
        /* the spelling the program wrote, for a NoMethodError on nil */
        nt_node_set_str(nt, id, "written_name", "yield");
        nt_node_set_str(nt, id, "name", "call");
        /* yield sends neither `call` nor `[]`: a program that redefines
           either still runs the proc's own body here */
        nt_mark_builtin_call(nt, id);
        *changed = 1;
      }
      return 1;
    }
    break;
  default:
    break;
  }
  return 0;
}

static int demr_is_non_enum_literal(NodeKind k) {
  switch (k) {
  case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode: case NK_ImaginaryNode:
  case NK_StringNode: case NK_InterpolatedStringNode: case NK_SymbolNode:
  case NK_TrueNode: case NK_FalseNode: case NK_NilNode:
  case NK_ArrayNode: case NK_HashNode:
    return 1;
  default:
    return 0;
  }
}

static int demr_is_enum_terminal_name(const char *nm) {
  switch (nm[0]) {
  case 'c': return sp_streq(nm, "count") || sp_streq(nm, "compact");
  case 'f': return sp_streq(nm, "find_index");
  case 'i': return sp_streq(nm, "include?") || sp_streq(nm, "inject") || sp_streq(nm, "index");
  case 'j': return sp_streq(nm, "join");
  case 'm': return sp_streq(nm, "member?") || sp_streq(nm, "min") || sp_streq(nm, "max") || sp_streq(nm, "minmax");
  case 'r': return sp_streq(nm, "reduce") || sp_streq(nm, "reverse");
  case 's': return sp_streq(nm, "sum") || sp_streq(nm, "sort");
  case 't': return sp_streq(nm, "tally") || sp_streq(nm, "to_h");
  case 'u': return sp_streq(nm, "uniq");
  case 'z': return sp_streq(nm, "zip");
  default: return 0;
  }
}

static int demr_is_enum_regroup_name(const char *nm) {
  switch (nm[0]) {
  case 'c': return sp_streq(nm, "cycle");
  case 'e': return sp_streq(nm, "each_slice") || sp_streq(nm, "each_cons") || sp_streq(nm, "each_entry");
  case 'r': return sp_streq(nm, "reverse_each");
  case 's': return sp_streq(nm, "slice_before") || sp_streq(nm, "slice_after");
  default: return 0;
  }
}

/* A pattern that names its value without running code: the snapshot of the Enumerator's source that the route takes
   ahead of the call cannot then see a change that the pattern makes, as CRuby's lazy read would. */
static int demr_pure_pattern(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  switch (nt_kind(nt, n)) {
  case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode: case NK_RegularExpressionNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_ConstantReadNode:
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    return 1;
  case NK_ConstantPathNode: {
    int p = nt_ref(nt, n, "parent");
    return p < 0 || demr_pure_pattern(nt, p);
  }
  case NK_RangeNode: {
    int lo = nt_ref(nt, n, "left"), hi = nt_ref(nt, n, "right");
    return (lo < 0 || demr_pure_pattern(nt, lo)) && (hi < 0 || demr_pure_pattern(nt, hi));
  }
  default:
    return 0;
  }
}

static int demr_slice_args_pure(const NodeTable *nt, int id) {
  int an = 0;
  const int *av = nt_call_args(nt, id, &an);
  return an == 1 && demr_pure_pattern(nt, av[0]);
}

/* A single pattern that can run code (a call, or a constant path under one): the route holds it ahead of the
   snapshot, as CRuby evaluates it before the lazy read. */
static int demr_hold_slice_arg(Compiler *c, int id);
/* A path of two or more segments under a call (`f(x)::A::V`): the read of it is folded to the constant's value
   and the call under it is not emitted, so holding the pattern would not run it. */
static int demr_deep_path_under_call(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  if (nt_kind(nt, n) == NK_RangeNode)
    return demr_deep_path_under_call(nt, nt_ref(nt, n, "left")) || demr_deep_path_under_call(nt, nt_ref(nt, n, "right"));
  if (nt_kind(nt, n) != NK_ConstantPathNode) return 0;
  int p = nt_ref(nt, n, "parent");
  if (p < 0 || nt_kind(nt, p) != NK_ConstantPathNode) return 0;
  while (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode) p = nt_ref(nt, p, "parent");
  return p >= 0 && !nt_kind_is_constant(nt_kind(nt, p));
}
static int demr_slice_arg_holdable(const NodeTable *nt, int id) {
  int an = 0;
  const int *av = nt_call_args(nt, id, &an);
  if (an != 1) return 0;
  NodeKind k = nt_kind(nt, av[0]);
  return k != NK_SplatNode && k != NK_KeywordHashNode && k != NK_BlockArgumentNode && k != NK_ForwardingArgumentsNode &&
         !demr_deep_path_under_call(nt, av[0]);
}

/* An Enumerator that ends: a String's each_line, each_char or each_byte, and the blockless each of an Array, a
   Hash or a Range with an end. slice_before(pat) and slice_after(pat) read it to its end through to_a; the groups
   of a cycle or another endless Enumerator would need the lazy walk, which stays NoMethodError. */
static int demr_finite_enum_source_at(Compiler *c, NodeTable *nt, int recv, int depth);
/* Does value n end when walked: an Array, a Hash, or an Enumerator demr_finite_enum_source_at takes? */
static int demr_finite_walk(Compiler *c, NodeTable *nt, int n, int depth) {
  TyKind t = infer_type(c, n);
  if (t == TY_INT_ARRAY || t == TY_FLOAT_ARRAY || t == TY_STR_ARRAY || t == TY_POLY_ARRAY || ty_is_hash(t)) return 1;
  return t == TY_ENUMERATOR && demr_finite_enum_source_at(c, nt, n, depth + 1);
}
/* Does the to_a that takes the runs of call id pass arguments? */
static int demr_runs_to_a_args(Compiler *c, int id) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, w)
    if (nt_ref(c->nt, w, "receiver") == id && nt_ref(c->nt, w, "arguments") >= 0 && sp_streq(nt_str(c->nt, w, "name"), "to_a")) return 1;
  return 0;
}
static int demr_finite_enum_source(Compiler *c, NodeTable *nt, int recv) {
  return demr_finite_enum_source_at(c, nt, recv, 0);
}
static int an_range_shape_node(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  n = nt_paren_single(nt, n);
  if (n >= 0 && nt_kind(nt, n) != NK_RangeNode) n = local_sole_range_scoped(c, n);
  return (n >= 0 && nt_kind(nt, n) == NK_RangeNode) ? n : -1;
}
/* May Range endpoint ep be nil (missing, literal nil, nil/poly/unknown type,
   nullable int, conditional with a nil branch, or a local with a nil write)? */
static int demr_range_end_may_be_nil(Compiler *c, const NodeTable *nt, int ep, int depth) {
  if (ep < 0 || depth > 8) return 1;
  NodeKind k = nt_kind(nt, ep);
  if (k == NK_NilNode) return 1;
  if (k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode) return 0;
  if (k == NK_ParenthesesNode || k == NK_StatementsNode) {
    int body = k == NK_StatementsNode ? ep : nt_ref(nt, ep, "body");
    if (body < 0) return 1;
    if (nt_kind(nt, body) != NK_StatementsNode) return demr_range_end_may_be_nil(c, nt, body, depth + 1);
    int n = 0; const int *b = nt_arr(nt, body, "body", &n);
    return n == 0 || demr_range_end_may_be_nil(c, nt, b[n - 1], depth + 1);
  }
  if (k == NK_BeginNode) {
    int el = nt_ref(nt, ep, "else_clause");
    if (demr_range_end_may_be_nil(c, nt, el >= 0 ? el : nt_ref(nt, ep, "statements"), depth + 1)) return 1;
    for (int rc = nt_ref(nt, ep, "rescue_clause"), d = 0; rc >= 0; rc = nt_ref(nt, rc, "subsequent"), d++) {
      if (d >= 64 || demr_range_end_may_be_nil(c, nt, nt_ref(nt, rc, "statements"), depth + 1)) return 1;
    }
    return 0;
  }
  if (k == NK_RescueModifierNode) {
    return demr_range_end_may_be_nil(c, nt, nt_ref(nt, ep, "expression"), depth + 1) ||
           demr_range_end_may_be_nil(c, nt, nt_ref(nt, ep, "rescue_expression"), depth + 1);
  }
  if (k == NK_IfNode || k == NK_UnlessNode) {
    int st = nt_ref(nt, ep, "statements");
    int el = nt_ref(nt, ep, k == NK_IfNode ? "subsequent" : "else_clause");
    if (el < 0 && k == NK_IfNode) el = nt_ref(nt, ep, "else_clause");
    return demr_range_end_may_be_nil(c, nt, st, depth + 1) || demr_range_end_may_be_nil(c, nt, el, depth + 1);
  }
  if (k == NK_ElseNode) return demr_range_end_may_be_nil(c, nt, nt_ref(nt, ep, "statements"), depth + 1);
  TyKind t = infer_type(c, ep);
  if (t == TY_NIL || t == TY_UNKNOWN || nullable_int_value(c, ep)) return 1;
  if (k == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, ep, "name");
    Scope *ls = ln ? comp_scope_of(c, ep) : NULL;
    LocalVar *lv = ls ? scope_local(ls, ln) : NULL;
    if (!lv || lv->nullable_int || lv->box_nullable || lv->nil_passed || lv->or_written || lv->maybe_unset) return 1;
    if (lv->is_param || lv->is_block_param) return t == TY_POLY;
    int si = (int)(ls - c->scopes), saw = 0;
    for (int w = comp_lvw_first_sc(c, si, ln); w >= 0; w = comp_lvw_next_sc(c, w)) {
      NodeKind wk = nt_kind(nt, w);
      const char *wn = nt_str(nt, w, "name");
      if (!comp_is_local_write(wk) || !wn || !sp_streq(wn, ln) || comp_scope_of(c, w) != ls) continue;
      saw = 1;
      if (wk == NK_LocalVariableOperatorWriteNode) {
        TyKind wt = infer_type(c, w);
        int int_op = wt == TY_INT || wt == TY_BIGINT || (wt == TY_POLY && an_range_end_integer(c, ep));
        if (!int_op || nullable_int_value(c, w)) return 1;
        if (demr_range_end_may_be_nil(c, nt, nt_ref(nt, w, "value"), depth + 1)) return 1;
        continue;
      }
      if (wk != NK_LocalVariableWriteNode || demr_range_end_may_be_nil(c, nt, nt_ref(nt, w, "value"), depth + 1))
        return 1;
    }
    return !saw || (t == TY_POLY && !an_range_end_integer(c, ep));
  }
  return t == TY_POLY;
}
/* Is n a Range literal (or a local assigned one) with both ends present and finite (neither nil nor Float / Float::INFINITY)? */
int an_range_node_ends(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  n = an_range_shape_node(c, n);
  if (n < 0) return 0;
  int lo = nt_ref(nt, n, "left"), hi = nt_ref(nt, n, "right");
  if (demr_range_end_may_be_nil(c, nt, lo, 0) || demr_range_end_may_be_nil(c, nt, hi, 0)) return 0;
  TyKind ht = infer_type(c, hi);
  if (infer_end_is_float_inf(c, hi) || ht == TY_FLOAT) return 0;
  if (ht == TY_POLY && !an_range_end_integer(c, hi)) return 0;
  return 1;
}
static int an_range_scope_reaches(Compiler *c, Scope *ws, const Scope *os) {
  for (int up = 0; ws && up <= c->nscopes; up++) {
    if (ws == os) return 1;
    ws = ws->env_host > 0 && ws->env_host <= c->nscopes ? &c->scopes[ws->env_host - 1] : NULL;
  }
  return 0;
}
static int an_range_scope_has_indirect_caller(Compiler *c, const Scope *os) {
  const NodeTable *nt = c->nt;
  const char *nm = os->name;
  const char *un = comp_scope_user_name(os);
  if (!nm || !un || !sp_streq(un, nm) || os->alias_of || os->shadow_user || os->ts_source)
    return 1;
  if (os->def_node < 0 || nt_kind(nt, os->def_node) != NK_DefNode)
    return 1;
  if (sp_streq(nm, "initialize") || an_protocol_method_name(nm) ||
      sp_streq(nm, "method_missing") || sp_streq(nm, "respond_to_missing?") || sp_streq(nm, "==="))
    return 1;
  if (an_aliases_name(c, nm, NULL) || an_alias_by_old_first(c, nm) >= 0)
    return 1;
  for (int r = 0; method_object_maker_names[r]; r++) {
    if (an_aliases_name(c, method_object_maker_names[r], NULL)) return 1;
    for (int u = an_calls_named_first(c, method_object_maker_names[r]); u >= 0; u = an_calls_named_next(u)) {
      int an = 0; const int *av = nt_call_args(nt, u, &an);
      const char *lit = an > 0 ? an_literal_name(nt, av[0]) : NULL;
      if (!lit || sp_streq(lit, nm) || sp_streq(lit, "alias_method") ||
          is_send_family(lit) || is_method_object_maker(lit))
        return 1;
    }
  }
  for (int r = 0; send_family_names[r]; r++) {
    if (an_aliases_name(c, send_family_names[r], NULL)) return 1;
    for (int u = an_calls_named_first(c, send_family_names[r]); u >= 0; u = an_calls_named_next(u)) {
      int an = 0; const int *av = nt_call_args(nt, u, &an);
      const char *lit = an > 0 ? an_literal_name(nt, av[0]) : NULL;
      if (!lit || sp_streq(lit, nm) || sp_streq(lit, "alias_method") ||
          is_send_family(lit) || is_method_object_maker(lit))
        return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallTargetNode, id) {
    const char *w = nt_wname(nt, id);
    if (w && sp_streq(w, nm)) return 1;
  }
  static const NodeKind opw[3] = { NK_CallOrWriteNode, NK_CallAndWriteNode, NK_CallOperatorWriteNode };
  for (int k = 0; k < 3; k++) {
    NT_FOREACH_KIND(nt, opw[k], id) {
      const char *w = nt_str(nt, id, "write_name");
      if (w && sp_streq(w, nm)) return 1;
      if (opw[k] == NK_CallOperatorWriteNode) {
        const char *op = nt_str(nt, id, "binary_operator");
        if (op && sp_streq(op, nm)) return 1;
      }
    }
  }
  NT_FOREACH_KIND(nt, NK_BlockArgumentNode, ba) {
    int ex = nt_ref(nt, ba, "expression");
    if (ex < 0) continue;
    if (nt_kind(nt, ex) == NK_SymbolNode) {
      const char *sn = nt_str(nt, ex, "value");
      if (sn && sp_streq(sn, nm)) return 1;
    } else if (infer_type(c, ex) == TY_SYMBOL) {
      return 1;
    }
  }
  static const NodeKind sk[2] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int k = 0; k < 2; k++) {
    NT_FOREACH_KIND(nt, sk[k], id) {
      Scope *ss = comp_scope_of(c, id);
      const char *sn = ss ? comp_scope_user_name(ss) : NULL;
      if (!sn || sp_streq(sn, nm)) return 1;
    }
  }
  return 0;
}
static int an_range_shape_may_be_open_at(Compiler *c, int recv, int depth, int *budget,
                                         int *seen_sc, int *seen_pi, int nseen) {
  const NodeTable *nt = c->nt;
  if (depth > 8 || *budget <= 0) return 1;
  (*budget)--;
  recv = nt_paren_single(nt, recv);
  if (recv < 0) return 1;
  NodeKind k = nt_kind(nt, recv);
  if (k == NK_RangeNode) return !an_range_node_ends(c, recv);
  if (k == NK_ParenthesesNode) {
    int body = nt_ref(nt, recv, "body");
    return body < 0 || an_range_shape_may_be_open_at(c, body, depth + 1, budget, seen_sc, seen_pi, nseen);
  }
  if (k == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, recv, "body", &n);
    return n == 0 || an_range_shape_may_be_open_at(c, b[n - 1], depth + 1, budget, seen_sc, seen_pi, nseen);
  }
  if (k == NK_BeginNode) {
    int el = nt_ref(nt, recv, "else_clause");
    if (an_range_shape_may_be_open_at(c, el >= 0 ? el : nt_ref(nt, recv, "statements"), depth + 1, budget, seen_sc, seen_pi, nseen))
      return 1;
    for (int rc = nt_ref(nt, recv, "rescue_clause"), d = 0; rc >= 0; rc = nt_ref(nt, rc, "subsequent"), d++)
      if (d >= 64 || an_range_shape_may_be_open_at(c, nt_ref(nt, rc, "statements"), depth + 1, budget, seen_sc, seen_pi, nseen))
        return 1;
    return 0;
  }
  if (k == NK_RescueModifierNode) {
    return an_range_shape_may_be_open_at(c, nt_ref(nt, recv, "expression"), depth + 1, budget, seen_sc, seen_pi, nseen) ||
           an_range_shape_may_be_open_at(c, nt_ref(nt, recv, "rescue_expression"), depth + 1, budget, seen_sc, seen_pi, nseen);
  }
  if (k == NK_IfNode || k == NK_UnlessNode) {
    int st = nt_ref(nt, recv, "statements");
    int el = nt_ref(nt, recv, k == NK_IfNode ? "subsequent" : "else_clause");
    if (el < 0 && k == NK_IfNode) el = nt_ref(nt, recv, "else_clause");
    return an_range_shape_may_be_open_at(c, st, depth + 1, budget, seen_sc, seen_pi, nseen) ||
           an_range_shape_may_be_open_at(c, el, depth + 1, budget, seen_sc, seen_pi, nseen);
  }
  if (k == NK_ElseNode)
    return an_range_shape_may_be_open_at(c, nt_ref(nt, recv, "statements"), depth + 1, budget, seen_sc, seen_pi, nseen);
  if (k == NK_CaseNode) {
    int el = nt_ref(nt, recv, "else_clause");
    if (el < 0 || an_range_shape_may_be_open_at(c, el, depth + 1, budget, seen_sc, seen_pi, nseen))
      return 1;
    int nw = 0; const int *whens = nt_arr(nt, recv, "conditions", &nw);
    for (int i = 0; i < nw; i++)
      if (an_range_shape_may_be_open_at(c, nt_ref(nt, whens[i], "statements"), depth + 1, budget, seen_sc, seen_pi, nseen))
        return 1;
    return 0;
  }
  if (k == NK_CaseMatchNode) {
    int ni = 0; const int *ins = nt_arr(nt, recv, "conditions", &ni);
    int el = nt_ref(nt, recv, "else_clause");
    if (ni == 0 && el < 0) return 1;
    if (el >= 0 && an_range_shape_may_be_open_at(c, el, depth + 1, budget, seen_sc, seen_pi, nseen))
      return 1;
    for (int i = 0; i < ni; i++)
      if (an_range_shape_may_be_open_at(c, nt_ref(nt, ins[i], "statements"), depth + 1, budget, seen_sc, seen_pi, nseen))
        return 1;
    return 0;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, recv, "name");
    int rc = nt_ref(nt, recv, "receiver");
    if (nm && sp_streq(nm, "new") && rc >= 0 && const_recv_core_class(c, rc) == CORE_RANGE &&
        nt_ref(nt, recv, "block") < 0) {
      int an = 0; const int *av = nt_call_args(nt, recv, &an);
      if (an < 2 || nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING))
        return 1;
      if (demr_range_end_may_be_nil(c, nt, av[0], 0) || demr_range_end_may_be_nil(c, nt, av[1], 0))
        return 1;
      TyKind ht = infer_type(c, av[1]);
      if (infer_end_is_float_inf(c, av[1]) || ht == TY_FLOAT) return 1;
      if (ht == TY_POLY && !an_range_end_integer(c, av[1])) return 1;
      return 0;
    }
    return 1;
  }
  if (k == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, recv, "name");
    Scope *ls = ln ? comp_scope_of(c, recv) : NULL;
    LocalVar *lv = ls ? scope_local(ls, ln) : NULL;
    if (!lv) return 1;
    Scope *os = (lv->owner >= 0 && lv->owner < c->nscopes) ? &c->scopes[lv->owner] : ls;
    LocalVar *olv = scope_local(os, ln);
    if (!olv) olv = lv;
    if (olv->is_block_param || olv->maybe_unset) return 1;
    int saw = 0;
    for (int w = comp_lvw_first(c, ln); w >= 0; w = comp_lvw_next(c, w)) {
      NodeKind wk = nt_kind(nt, w);
      const char *wn = nt_str(nt, w, "name");
      if (!comp_is_local_write(wk) || !wn || !sp_streq(wn, ln)) continue;
      Scope *ws = comp_scope_of(c, w);
      if (!ws || !an_range_scope_reaches(c, ws, os)) continue;
      saw = 1;
      if (wk != NK_LocalVariableWriteNode ||
          an_range_shape_may_be_open_at(c, nt_ref(nt, w, "value"), depth + 1, budget, seen_sc, seen_pi, nseen))
        return 1;
    }
    if (olv->is_param) {
      int osi = (int)(os - c->scopes);
      int pi = -1;
      for (int i = 0; i < os->nparams; i++)
        if (os->pnames[i] && sp_streq(os->pnames[i], ln)) { pi = i; break; }
      if (pi < 0 || osi == 0 || !os->name) return 1;
      if ((os->rest_idx >= 0 && pi >= os->rest_idx) || (os->kwrest_idx >= 0 && pi >= os->kwrest_idx))
        return 1;
      for (int i = 0; i < nseen; i++)
        if (seen_sc[i] == osi && seen_pi[i] == pi) return 0;
      if (nseen >= 8) return 1;
      if (an_range_scope_has_indirect_caller(c, os)) return 1;
      int pn = nt_ref(nt, os->def_node, "parameters");
      if (pn >= 0) {
        int nr = 0, no = 0, np = 0;
        nt_arr(nt, pn, "requireds", &nr);
        nt_arr(nt, pn, "optionals", &no);
        nt_arr(nt, pn, "posts", &np);
        if (np > 0 || pi >= nr + no) return 1;
      }
      seen_sc[nseen] = osi;
      seen_pi[nseen] = pi;
      nseen++;
      if (os->pdefault && os->pdefault[pi] >= 0 &&
          an_range_shape_may_be_open_at(c, os->pdefault[pi], depth + 1, budget, seen_sc, seen_pi, nseen))
        return 1;
      int seen_call = 0;
      for (int id = an_calls_named_first(c, os->name); id >= 0; id = an_calls_named_next(id)) {
        if (nt_kind(nt, id) != NK_CallNode) continue;
        int an = 0; const int *av = nt_call_args(nt, id, &an);
        if (nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_FORWARDING))
          return 1;
        if (pi >= an) {
          if (os->pdefault && os->pdefault[pi] >= 0) seen_call = 1;
          continue;
        }
        TyKind at = infer_type(c, av[pi]);
        if (at != TY_RANGE && at != TY_POLY && at != TY_UNKNOWN) continue;
        seen_call = 1;
        if (an_range_shape_may_be_open_at(c, av[pi], depth + 1, budget, seen_sc, seen_pi, nseen))
          return 1;
      }
      if (!seen_call && !(os->pdefault && os->pdefault[pi] >= 0)) return 1;
      return 0;
    }
    if (!saw) {
      int rn = local_sole_range_scoped(c, recv);
      return rn < 0 || !an_range_node_ends(c, rn);
    }
    return 0;
  }
  return 1;
}
int an_range_shape_may_be_open(Compiler *c, int recv) {
  int seen_sc[8], seen_pi[8], budget = 128;
  return an_range_shape_may_be_open_at(c, recv, 0, &budget, seen_sc, seen_pi, 0);
}
static int demr_finite_enum_source_at(Compiler *c, NodeTable *nt, int recv, int depth) {
  if (depth > 4) return 0;
  /* (a local every write of which assigns one that ends, `e = a.each`) */
  if (recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode) {
    const char *ln = nt_str(nt, recv, "name");
    Scope *ls = ln ? comp_scope_of(c, recv) : NULL;
    LocalVar *lv = ls ? scope_local(ls, ln) : NULL;
    if (!lv || lv->is_param || lv->is_block_param) return 0;
    int si = (int)(ls - c->scopes), saw = 0;
    for (int w = comp_lvw_first_valued(c, si, ln); w >= 0; w = comp_lvw_next_valued(c, w, si, ln)) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode || !demr_finite_enum_source_at(c, nt, nt_ref(nt, w, "value"), depth + 1))
        return 0;
      saw = 1;
    }
    return saw;
  }
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || nt_ref(nt, recv, "block") >= 0) return 0;
  const char *rn = nt_str(nt, recv, "name");
  int src = nt_ref(nt, recv, "receiver");
  int ra = nt_ref(nt, recv, "arguments");
  /* (the blockless windows and pairs of a walk that ends end too: `a.each_slice(2)`, `e.each_with_index`) */
  if (rn && src >= 0 && (sp_streq(rn, "each_slice") || sp_streq(rn, "each_cons") || sp_streq(rn, "each_with_index"))) {
    int wac = 0;
    if (ra >= 0) nt_arr(nt, ra, "arguments", &wac);
    if (wac != (rn[5] == 'w' ? 0 : 1)) return 0;
    return demr_finite_walk(c, nt, src, depth) || an_range_node_ends(c, src);
  }
  if (!rn || src < 0) return 0;
  TyKind st = infer_type(c, src);
  /* String#each_line with an explicit separator or chomp: ends. */
  if (sp_streq(rn, "each_line") && st == TY_STRING) {
    if (ra < 0) return 1;
    int lac = 0;
    const int *lav = nt_arr(nt, ra, "arguments", &lac);
    return string_line_args(c, lac, lav);
  }
  if (ra >= 0) return 0;
  /* (only an Array has an each_index, unless the program defines one) */
  if (sp_streq(rn, "each_index"))
    return ty_is_array(st) || nt_kind(nt, src) == NK_ArrayNode || (st == TY_POLY && !an_user_defines_method(c, "each_index"));
  if (sp_streq(rn, "each_char") || sp_streq(rn, "each_byte") ||
      sp_streq(rn, "each_codepoint") || sp_streq(rn, "each_grapheme_cluster"))
    return st == TY_STRING;
  if (sp_streq(rn, "each") || sp_streq(rn, "each_entry")) {
    /* (an end that may be nil or Float::INFINITY, or a missing/nil begin, is not a finite range) */
    if (an_range_node_ends(c, src)) return 1;
    return st == TY_INT_ARRAY || st == TY_FLOAT_ARRAY || st == TY_STR_ARRAY || st == TY_POLY_ARRAY || ty_is_hash(st);
  }
  return 0;
}

static int demr_is_enum_blockless_name(const char *nm) {
  return demr_is_enum_terminal_name(nm) || demr_is_enum_regroup_name(nm) ||
         sp_streq(nm, "first");
}

static int demr_is_candidate(Compiler *c, const NodeTable *nt, int id, const char *nm) {
  if (!nm || !nm[0]) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) == NK_SelfNode) {
    Scope *ssc = comp_scope_of(c, id);
    if (ssc && ssc->is_cmethod && ssc->class_id >= 0) return 1;
  }
  if (is_array_enum_method(nm)) return 1;
  if (recv < 0) return 0;
  int blk = nt_ref(nt, id, "block");
  NodeKind rk = nt_kind(nt, recv);
  switch (nm[0]) {
  case '%':
    return sp_streq(nm, "%") && blk < 0 && !demr_is_non_enum_literal(rk) &&
           demr_call_argc(nt, id) == 1;
  case '[':
    if (sp_streq(nm, "[]")) {
      if (rk != NK_ConstantReadNode) return 0;
      const char *kn = key_name(c, recv);
      if (!kn || !sp_streq(kn, "Hash")) return 0;
      int kac; const int *kav = nt_call_args(nt, id, &kac);
      return kac == 1 && kav && nt_kind(nt, kav[0]) == NK_KeywordHashNode;
    }
    if (sp_streq(nm, "[]=")) {
      if (demr_is_non_enum_literal(rk)) return 0;
      int wac; const int *wav = nt_call_args(nt, id, &wac);
      if (wac != 2 || !wav) return 0;
      NodeKind kk = nt_kind(nt, wav[0]);
      return nt_is_str_or_sym_kind(kk) || kk == NK_IntegerNode || kk == NK_FloatNode;
    }
    return 0;
  case 'b':
    return sp_streq(nm, "begin") && blk < 0 && demr_call_argc(nt, id) == 0;
  case 'c':
    return sp_streq(nm, "codepoints") && blk >= 0 && nt_str(nt, id, "written_name") != NULL;
  case 'd':
    return (sp_streq(nm, "default") || sp_streq(nm, "default=")) &&
           nt_kind(nt, recv) == NK_LocalVariableReadNode;
  case 'e':
    if (sp_streq(nm, "empty?"))
      return blk < 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode && demr_call_argc(nt, id) == 0;
    if (sp_streq(nm, "end"))
      return blk < 0 && demr_call_argc(nt, id) == 0;
    if (sp_streq(nm, "each_codepoint"))
      return nt_ref(nt, id, "arguments") < 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode;
    if (sp_streq(nm, "each_pair"))
      return blk < 0;
    return sp_streq(nm, "each_grapheme_cluster");
  case 'g':
    return sp_streq(nm, "grapheme_clusters");
  case 'n':
    return sp_streq(nm, "new") && nt_kind(nt, recv) == NK_ConstantPathNode;
  case 'p':
    return sp_streq(nm, "product") && blk >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode;
  case 'r':
    return sp_streq(nm, "rfind");
  case 's':
    if (sp_streq(nm, "store"))
      return demr_call_argc(nt, id) == 2;   /* (a block it leaves unused: the rewrite decides) */
    if (sp_streq(nm, "step")) {
      int sa = nt_ref(nt, id, "arguments"), sac = 0;
      const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &sac) : NULL;
      return sac <= 2 && nt_argv_kwh(nt, sav, sac) >= 0;
    }
    return 0;
  case 'w':
    if (sp_streq(nm, "with_index"))
      return nt_kind(nt, recv) == NK_CallNode && nt_ref(nt, recv, "block") < 0;
    return sp_streq(nm, "with_object");
  case 'y':
    return sp_streq(nm, "yield");
  default:
    return 0;
  }
}

static int *demr_candidates(Compiler *c, NodeTable *nt, ANameHash **eun_out, int *n_out) {
  AnMainCaches *am = an_main_get(c);
  int total_aliases = 0;
  for (int k = 0; k < c->nclasses; k++) total_aliases += c->classes[k].naliases;
  unsigned sidx_gen = comp_scope_index_gen(), shape_gen = comp_class_shape_gen();
  if (am->demr_eun.nt != nt ||
      am->demr_eun.nscopes != c->nscopes || am->demr_eun.nclasses != c->nclasses ||
      am->demr_eun.total_aliases != total_aliases || am->demr_eun.table_gen != comp_table_gen ||
      am->demr_eun.sidx_gen != sidx_gen || am->demr_eun.shape_gen != shape_gen) {
    anh_free(&am->demr_eun.names);
    memset(&am->demr_eun.names, 0, sizeof am->demr_eun.names);
    /* Methods that can answer on an Enumerator receiver (defined on top-level
       Object, reopened builtins, or modules): skip infer_type(c, r0) for all
       other call names when checking whether the program overrides the method
       on Enumerator. */
    for (int s = 0; s < c->nscopes; s++) {
      Scope *sc = &c->scopes[s];
      if (!sc->name || sc->is_cmethod) continue;
      if (sc->class_id < 0 ||
          (sc->class_id < c->nclasses &&
           (is_builtin_reopen_name(c->classes[sc->class_id].name) ||
            comp_class_is_module(c, &c->classes[sc->class_id]))))
        if (!anh_has(&am->demr_eun.names, sc->name)) anh_add(&am->demr_eun.names, sc->name);
    }
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *cl = &c->classes[k];
      if (!is_builtin_reopen_name(cl->name) && !comp_class_is_module(c, cl)) continue;
      for (int a = 0; a < cl->naliases; a++)
        if (cl->alias_new[a] && !anh_has(&am->demr_eun.names, cl->alias_new[a]))
          anh_add(&am->demr_eun.names, cl->alias_new[a]);
    }
    am->demr_eun.nt = nt;
    am->demr_eun.nscopes = c->nscopes; am->demr_eun.nclasses = c->nclasses;
    am->demr_eun.total_aliases = total_aliases; am->demr_eun.table_gen = comp_table_gen;
    am->demr_eun.sidx_gen = sidx_gen; am->demr_eun.shape_gen = shape_gen;
  }
  *eun_out = &am->demr_eun.names;

  int append_only = am->demr_cand.nt == nt &&
                    am->demr_cand.sidx_gen == sidx_gen &&
                    am->demr_cand.scope_edit_gen == c->scope_edit_gen &&
                    am->demr_cand.nscopes == c->nscopes &&
                    nt_stamp_holds(nt, am->demr_cand.stamp) &&
                    nt->count >= am->demr_cand.count &&
                    (nt->edits - am->demr_cand.edits) == 2u * (unsigned long)(nt->count - am->demr_cand.count);
  if (append_only) {
    if (nt->count > am->demr_cand.count) {
      for (int id = am->demr_cand.count; id < nt->count; id++) {
        if (nt_kind(nt, id) != NK_CallNode) continue;
        const char *nm = nt_str(nt, id, "name");
        if (!demr_is_candidate(c, nt, id, nm)) continue;
        SP_VEC_ENSURE(am->demr_cand.ids, am->demr_cand.cap, am->demr_cand.n + 1, 256);
        am->demr_cand.ids[am->demr_cand.n++] = id;
      }
      am->demr_cand.count = nt->count;
      am->demr_cand.edits = nt->edits;
    }
    *n_out = am->demr_cand.n;
    return am->demr_cand.ids;
  }
  am->demr_cand.n = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!demr_is_candidate(c, nt, id, nm)) continue;
    SP_VEC_ENSURE(am->demr_cand.ids, am->demr_cand.cap, am->demr_cand.n + 1, 256);
    am->demr_cand.ids[am->demr_cand.n++] = id;
  }
  am->demr_cand.nt = nt;
  am->demr_cand.stamp = nt_stamp(nt);
  am->demr_cand.count = nt->count;
  am->demr_cand.edits = nt->edits;
  am->demr_cand.sidx_gen = sidx_gen;
  am->demr_cand.scope_edit_gen = c->scope_edit_gen;
  am->demr_cand.nscopes = c->nscopes;
  *n_out = am->demr_cand.n;
  return am->demr_cand.ids;
}

/* Can a subclass of class ci answer the name? A bare call in ci's methods may run on that subclass: when the
   subclass defines the name, or mixes in a module (`prepend Enumerable` gives the builtin back), the undef
   raise of the bare call does not take such a self. */
static int enum_sub_defines(Compiler *c, int ci, const char *name) {
  int nd = 0;
  const int *ds = comp_descendants(c, ci, &nd);
  for (int i = 0; i < nd; i++) {
    if (c->classes[ds[i]].unreferenced) continue;
    if (call_target(c, -1, ds[i], name, CT_OWN, NULL) >= 0) return 1;
    int nm = 0; const LrMixin *mx = elab_class_mixins(c, ds[i], &nm);
    for (int j = 0; j < nm; j++)
      if (mx[j].kind == LR_INCLUDE || mx[j].kind == LR_PREPEND) return 1;
  }
  return 0;
}
/* ...a method of the name itself, its own or a mixin's? */
static int enum_sub_answers(Compiler *c, int ci, const char *name) {
  int nd = 0;
  const int *ds = comp_descendants(c, ci, &nd);
  for (int i = 0; i < nd; i++)
    if (ds[i] != ci && !c->classes[ds[i]].unreferenced && call_target(c, -1, ds[i], name, CT_METHODS, NULL) >= 0) return 1;
  return 0;
}

/* A blockless each_slice(n) or each_cons(n), or find_index(value) or
   find_index { }: an Enumerator, or a search, that reads the receiver's
   #each only as far as its reader asks (a.each_slice(2).first,
   a.find_index(5)), so it rides the
   fiber-backed generator, as first and include? do, and not the element
   array, which ran #each to its end first. */
static int enum_gen_reads_only(const NodeTable *nt, int id, const char *nm) {
  int args = nt_ref(nt, id, "arguments"), ac = 0;
  if (args >= 0) nt_arr(nt, args, "arguments", &ac);
  /* find_index { } stops at its first hit too */
  if (nt_ref(nt, id, "block") >= 0) return ac == 0 && sp_streq(nm, "find_index");
  if (ac != 1) return 0;
  return is_each_window(nm) || sp_streq(nm, "find_index");
}
/* The helper that hands #each the argument of call id, one of enum_each_args_names */
static const char *enum_args_helper(Compiler *c, int id, int cid, const char *nm) {
  const int *av; int an = 0;
  av = call_args(c->nt, id, &an);
  return nt_ref(c->nt, id, "block") < 0 && enum_each_args_lazy(nm) && an == 1 && !nt_argv_has_splat(c->nt, av, an) &&
         call_target(c, id, cid, "__to_args_enum#each", CT_METHODS, NULL) >= 0 ? "__to_args_enum#each" : "__enum_to_a_args";
}

/* A consumer that can stop before #each returns must drive the generator
   on demand. Share this choice between object and reopened Range calls. */
static const char *enum_source_helper(Compiler *c, int id, int cid, const char *nm) {
  const NodeTable *nt = c->nt;
  if (is_each_window(nm) && enum_gen_reads_only(nt, id, nm) &&
      call_target(c, id, cid, "__to_win_enum#each", CT_METHODS, NULL) >= 0)
    return "__to_win_enum#each";
  if ((sp_streq(nm, "first") || sp_streq(nm, "take") || sp_streq(nm, "lazy") ||
       (is_find_or_take_while(nm) && nt_ref(nt, id, "block") >= 0) ||
       (is_membership_alias(nm) && nt_ref(nt, id, "block") < 0) ||
       ((is_each_window(nm) || is_quantifier(nm)) && cid == comp_core_class(c, CORE_RANGE)) || enum_gen_reads_only(nt, id, nm)) &&
      call_target(c, id, cid, "__to_enum#each", CT_METHODS, NULL) >= 0)
    return "__to_enum#each";
  return "__enum_to_a";
}

/* Does def `def` take a block: a block parameter, `...`, a yield or a bare
   `super` (which hands the block on) outside a nested definition? */
static int demr_def_body_takes_block(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k) || k == NK_SingletonClassNode) return 0;
  if (k == NK_YieldNode || k == NK_ForwardingSuperNode || k == NK_ForwardingParameterNode ||
      k == NK_BlockParameterNode) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); )
      if (demr_def_body_takes_block(nt, _ch)) return 1; }
  return 0;
}
static int demr_def_takes_block(const NodeTable *nt, int def) {
  if (def < 0 || nt_kind(nt, def) != NK_DefNode) return 0;
  int pn = nt_ref(nt, def, "parameters");
  if (pn >= 0 && (nt_ref(nt, pn, "block") >= 0 || nt_kind(nt, nt_ref(nt, pn, "keyword_rest")) == NK_ForwardingParameterNode))
    return 1;
  return demr_def_body_takes_block(nt, nt_ref(nt, def, "body"));
}
/* Does node n hold a call that makes an Enumerator of a method (to_enum, enum_for, Enumerator.new)? */
static int demr_makes_enumerator(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  if (nt_kind(nt, n) == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    if (is_enumerator_maker(nt_str(nt, n, "name")) ||
        (r >= 0 && nt_name_is(nt, n, SYM_NEW) && nt_kind(nt, r) == NK_ConstantReadNode && sp_streq(nt_str(nt, r, "name"), "Enumerator")))
      return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) if (demr_makes_enumerator(nt, ch)) return 1;
  return 0;
}
/* Is call `er` (`recv.m`, no block) one of the program's methods that takes
   no block: on an object of a program class, that class's m; on a value
   known only at run time, an m some class of the program defines so; on
   another value, a reopened Enumerable's m, unless it makes an Enumerator
   of itself where it is given none (`return to_enum(:m) unless block_given?`). */
int demr_user_method_ignores_block(Compiler *c, int er) {
  const NodeTable *nt = c->nt;
  const char *m = nt_str(nt, er, "name");
  int src = nt_ref(nt, er, "receiver");
  if (!m || src < 0) return 0;
  TyKind st = infer_type(c, src);
  if (ty_is_object(st)) {
    int cls = ty_object_class(st);
    int mi = call_target(c, er, cls, m, CT_METHODS, NULL);
    /* (a super into Enumerable's makes an Enumerator that calls m again: the call with no block runs first) */
    if (mi >= 0) return anh_has(&c->enum_again, m) || !demr_def_takes_block(nt, c->scopes[mi].def_node);
    /* (an attr_reader answers the Enumerator it holds) */
    for (int k = cls; k >= 0 && k < c->nclasses; k = c->classes[k].parent)
      if (name_list_has(c->classes[k].readers, c->classes[k].nreaders, m)) return 1;
    return 0;
  }
  if (st != TY_POLY) {
    int copy = an_enum_reopen_copy(c, er, st, m);
    return copy >= 0 && !(demr_def_takes_block(nt, copy) && demr_makes_enumerator(nt, nt_ref(nt, copy, "body")));
  }
  for (int k = 0; k < c->nclasses; k++) {
    int mi = call_target(c, er, k, m, CT_OWN, NULL);
    if (mi >= 0 && (anh_has(&c->enum_again, m) || !demr_def_takes_block(nt, c->scopes[mi].def_node))) return 1;
  }
  return 0;
}

/* `e.each { }` put behind its `to_a` hop (enum_each_wrap, in
   desugar_enum_method_recv) while e was typed an Enumerator, and e since
   widened past one (a method answering an Enumerator or an object of its
   own, `Matrix.build` without a block): the rules that answer the walk's
   value key on the Enumerator, so the call answered the hop's array. The
   call takes its receiver back, and the boxed walk answers it. */
static int enum_each_hop_unwrap(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_kind(nt, recv) != NK_CallNode || !nt_str(nt, recv, "enum_each_wrap") ||
      nt_ref(nt, id, "block") < 0) return 0;
  int er = nt_ref(nt, recv, "receiver");
  TyKind ert = er >= 0 ? infer_type(c, er) : TY_UNKNOWN;
  if (er < 0 || ert == TY_ENUMERATOR || ty_is_unknown_or_void(ert)) return 0;
  /* (a block shaped for the hop's packed steps takes its shape back) */
  enum_hop_view_undo(c, id, recv);
  nt_node_set_ref(nt, id, "receiver", er);
  return 1;
}
/* (after the backstops widened what the fixpoint left: the same unwrap
   over the program, and the fixpoint once more where one ran) */
void an_enum_each_hop_unwrap_late(Compiler *c) {
  NT_FOREACH_KIND(c->nt, NK_CallNode, id) {
    if (!enum_each_hop_unwrap(c, id)) continue;
    /* (the call's scope typed again around it, its value now the boxed
       walk's: not the whole program, which the backstops already settled) */
    Scope *s = comp_scope_of(c, id);
    int body = s && s->body >= 0 ? s->body : -1;
    if (body >= 0) infer_subtree(c, body);
    else infer_subtree(c, nt_root(c->nt, 0));
  }
}

/* Does class cid's helper hname (synth_enum_stream) serve call id: the
   class has it and an #each it drives? */
static int enum_stream_serves(Compiler *c, int id, int cid, const char *hname) {
  if (cid < 0 || cid >= c->nclasses || struct_walks_members(c, cid)) return 0;
  return call_target(c, id, cid, hname, CT_METHODS, NULL) >= 0 &&
         call_target(c, id, cid, "each", CT_METHODS, NULL) >= 0;
}
/* The class whose #each call id runs on an object of class cid, -1 for none */
static int enum_each_owner(Compiler *c, int id, int cid) {
  int es = call_target(c, id, cid, "each", CT_METHODS, NULL);
  return es >= 0 ? c->scopes[es].class_id : -1;
}
/* Does that #each yield one value at every yield? Its class says
   (synth_enum_to_a) */
static int enum_each_yields_one(Compiler *c, int id, int cid) {
  int owner = enum_each_owner(c, id, cid);
  return owner >= 0 && owner < c->nclasses && c->classes[owner].enum_yield_arity == 1 &&
         !c->classes[owner].enum_yield_packed;
}
/* Only two integer endpoints and an integer initial value bypass
   Enumerable#each. A local or parameter may hold both kinds of Range. */
RangeSumRoute an_range_sum_route(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (!sp_streq(nt_str(nt, id, "name"), "sum") || nt_ref(nt, id, "block") >= 0) return RS_WALK;
  if (nt_int(nt, id, "enum_guard_skip", 0)) return RS_ENDPOINTS;
  if (nt_int(nt, id, "enum_guard_walk", 0)) return RS_WALK;
  int n = 0;
  const int *args = nt_call_args(nt, id, &n);
  if (n > 1) return RS_WALK;
  TyKind seed = n ? infer_type(c, args[0]) : TY_INT;
  if (seed != TY_INT && seed != TY_POLY) return RS_WALK;
  int rn = range_lit_node(c, nt_ref(nt, id, "receiver"));
  if (rn < 0) return RS_GUARD;
  int l = nt_ref(nt, rn, "left"), r = nt_ref(nt, rn, "right");
  if (l < 0 || r < 0 || nt_kind(nt, l) == NK_NilNode || nt_kind(nt, r) == NK_NilNode) return RS_WALK;
  if (seed == TY_INT && infer_type(c, l) == TY_INT && infer_type(c, r) == TY_INT && !an_range_lit_may_open(c, rn))
    return RS_ENDPOINTS;
  return RS_GUARD;
}
/* A native entry may still delegate to Enumerable for a particular
   argument or block form. Both restored and missing walks use this test. */
int an_range_uses_each(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  int argc = 0, block = nt_ref(nt, id, "block") >= 0;
  nt_call_args(nt, id, &argc);
  if (an_range_sum_route(c, id) != RS_WALK) return 0;
  if (sp_streq(name, "to_a") || sp_streq(name, "entries") || sp_streq(name, "to_set")) {
    int r = nt_paren_single(nt, nt_ref(nt, id, "receiver"));
    if (nt_kind(nt, r) != NK_RangeNode) return 1;
    int right = nt_ref(nt, r, "right");
    return right >= 0 && nt_kind(nt, nt_paren_single(nt, right)) != NK_NilNode;
  }
  if (core_method_vis("Range", name, 0, NULL) != 1) return 1;
  if (sp_streq(name, "first")) return argc == 1;
  /* (a Range of Integers is counted by its ends) */
  TyKind rt = infer_type(c, nt_ref(nt, id, "receiver"));
  if (sp_streq(name, "count") && core_of_type(rt) == CORE_RANGE && rt != TY_RANGE) return 1;
  if (sp_streq(name, "count") || sp_streq(name, "min")) return block || argc == 1;
  return block && (sp_streq(name, "max") || sp_streq(name, "minmax"));
}

/* Run the pattern of slice_before or slice_after ahead of the receiver, which a lazy Enumerator only reads later:
   the receiver becomes `(held = pattern; receiver)`, and the call reads the local. */
static int demr_hold_slice_arg(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = nt_ref(nt, id, "arguments"), n = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  if (n != 1) return 0;
  int base = nt->count, pre[2], np = 0, pat = av[0];
  int rd = sd_hold(c, nt, comp_scope_of(c, id), id, "ugo", 0, pat, pre, &np);
  nt_replace_child(nt, an, pat, rd);
  pre[np] = nt_ref(nt, id, "receiver");
  nt_node_set_ref(nt, id, "receiver", ast_paren(nt, ast_stmts(nt, pre, np + 1)));
  comp_grow_node_arrays(c);
  for (int i = base; i < nt->count; i++) c->nscope[i] = c->nscope[id];
  return 1;
}

/* Materialization can run arbitrary Ruby. Stage the receiver first, then
   the operands, including conversions for splats and a block pass. */
static int enum_hold_range_operands(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (the caller's block passed on from a method that yields to it is no value to hold) */
  Scope *sc = comp_scope_of(c, id);
  int passed_on = sc && sc->yields && nt_ref(nt, id, "block") >= 0 && block_pass_is_callers(c, sc, nt_ref(nt, id, "block"));
  int base = nt->count, *pre = NULL;
  int np = sd_hold_call_operands(c, id, &pre, SD_HOLD_TAIL | (passed_on ? SD_HOLD_LEAF_BLOCK : 0));
  int recv = nt_ref(nt, id, "receiver");
  /* A block can reassign the receiver even when every argument is
     inert. The normal result must read the pre-walk receiver. */
  int returns_self = nt_int(nt, id, "enum_self_result", -1) == recv;
  if (np < 0 || (!np && !returns_self)) { free(pre); return np == 0; }
  pre = sp_xrealloc(pre, sizeof(int) * (size_t)(np + 2));
  memmove(pre + 1, pre, sizeof(int) * (size_t)np);
  int one = 0;
  pre[np+1] = sd_hold(c, nt, comp_scope_of(c, id), id, "erng", -1, recv, pre, &one);
  /* (`recv&.m(x)` reads x only where recv is not nil) */
  if (np && nt_safe_nav(nt, id)) {
    int rd = pre[np+1];
    pre[1] = sd_safe_nav(nt, rd, pre + 1, np);
    pre[2] = rd;
    np = 1;
  }
  if (returns_self) nt_node_set_int(nt, id, "enum_self_result", pre[np+1]);
  nt_node_set_ref(nt, id, "receiver", ast_paren(nt, ast_stmts(nt, pre, np + 2)));
  free(pre);
  comp_grow_node_arrays(c);
  for (int i = base; i < nt->count; i++) c->nscope[i] = c->nscope[id];
  return 1;
}
/* A copy of an operand list whose operands stay the ones written: the nodes a hold writes in (the list, a keyword list
   and its pairs, a splat) are new. */
static int enum_own_operand_list(NodeTable *nt, int n) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_SelfNode;
  if (k != NK_ArgumentsNode && k != NK_KeywordHashNode && k != NK_AssocNode && k != NK_AssocSplatNode && k != NK_SplatNode) return n;
  int copy = nt_new_kind(nt, k), m = 0;
  nt_copy_strs(nt, copy, n);
  nt_copy_ints(nt, copy, n);
  nt_copy_refs(nt, copy, n);
  nt_copy_arrs(nt, copy, n);
  const char *key = k == NK_ArgumentsNode ? "arguments" : k == NK_KeywordHashNode ? "elements" : NULL;
  for (int i = 0; key && (nt_arr(nt, n, key, &m), i < m); i++) {
    int el = nt_arr(nt, n, key, &m)[i], own = enum_own_operand_list(nt, el);
    if (own != el) nt_replace_child(nt, copy, el, own);
  }
  return copy;
}
/* A super's call on self: its operands are held ahead of the whole call, `(held = n + 1; self.sum(held))`, as self is
   no expression to stage. The arms of a super split on block_given? share the list written, so the call takes one of
   its own first. Returns the call, now the sequence's last, or -1. */
static int enum_super_hold_operands(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *sc = comp_scope_of(c, id);
  int passed_on = sc && sc->yields && nt_ref(nt, id, "block") >= 0 && block_pass_is_callers(c, sc, nt_ref(nt, id, "block"));
  int base = nt->count, *pre = NULL;
  nt_node_set_ref(nt, id, "arguments", enum_own_operand_list(nt, nt_ref(nt, id, "arguments")));
  comp_grow_node_arrays(c);
  for (int i = base; i < nt->count; i++) c->nscope[i] = c->nscope[id];
  int np = sd_hold_call_operands(c, id, &pre, SD_HOLD_TAIL | (passed_on ? SD_HOLD_LEAF_BLOCK : 0));
  if (np <= 0) { free(pre); return np < 0 ? -1 : id; }
  pre = sp_xrealloc(pre, sizeof(int) * (size_t)(np + 1));
  int live = bo_shallow_copy(nt, id);
  nt_pass_flag_clear(nt, live, NT_PF_NODE_IN_PLACE);
  pre[np] = live;
  int body = ast_stmts(nt, pre, np + 1);
  free(pre);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
  comp_stamp_scope_from(c, base, id);
  return live;
}
/* Does the local read at `read` get a write in a block or a lambda under n, which the walk may run? */
static int enum_local_written_in_closure(const NodeTable *nt, int n, int read) {
  NodeKind kinds[] = { NK_BlockNode, NK_LambdaNode };
  for (int k = 0; k < 2; k++)
    NT_FOREACH_KIND(nt, kinds[k], b) if (read_written_under(nt, read, b) && (n < 0 || nt_subtree_contains(nt, n, b))) return 1;
  return 0;
}
/* Does quiet operand a of call id read a variable that code the walk runs may assign? */
static int enum_operand_may_change(Compiler *c, int id, int a) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = a >= 0 ? nt_kind(nt, a) : NK_SelfNode;
  if (k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode || k == NK_GlobalVariableReadNode) return 1;
  if (k == NK_LocalVariableReadNode) {
    Scope *sc = comp_scope_of(c, id);
    return enum_local_written_in_closure(nt, sc ? sc->body : -1, a);
  }
  if (k == NK_BlockArgumentNode || k == NK_SplatNode) return enum_operand_may_change(c, id, nt_ref(nt, a, "expression"));
  if (k == NK_AssocSplatNode) return enum_operand_may_change(c, id, nt_ref(nt, a, "value"));
  if (k == NK_AssocNode)
    return enum_operand_may_change(c, id, nt_ref(nt, a, "key")) || enum_operand_may_change(c, id, nt_ref(nt, a, "value"));
  if (k != NK_KeywordHashNode) return 0;
  int n = 0;
  const int *el = nt_arr(nt, a, "elements", &n);
  for (int i = 0; i < n; i++) if (enum_operand_may_change(c, id, el[i])) return 1;
  return 0;
}
/* Does an operand of call id run code, or read a variable that a method of another object, or a block the walk calls,
   can assign? */
static int enum_operands_run_or_change(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block"), n = 0;
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
  for (int k = 0; k <= n; k++) {
    int a = k < n ? av[k] : blk;
    if (a < 0 || nt_kind(nt, a) == NK_BlockNode) continue;
    if (!sd_quiet_operand(nt, a) || enum_operand_may_change(c, id, a)) return 1;
    /* (`&c` of an object calls its to_proc) */
    int x = k == n && nt_kind(nt, a) == NK_BlockArgumentNode ? nt_ref(nt, a, "expression") : -1;
    if (x >= 0 && nt_kind(nt, x) == NK_LocalVariableReadNode && !call_block_arg_callable(c, id)) return 1;
  }
  return 0;
}
static int enum_copy_walk_takes(const NodeTable *nt, int id);
static void enum_raw_bind(Compiler *c, int blk, int cid);
/* A block form of select, map and their kin (enum_stream_kind) called on an
   object of class cid takes the class's streaming helper (synth_enum_stream):
   the call is renamed onto it, receiver, arguments and block as written.
   Counted Range#first and an endpoint-ineligible Range#sum can walk
   without a block. Return 1 on a rename. */
static int enum_stream_rename(Compiler *c, int id, int cid) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = 0; const int *av = call_args(nt, id, &an);
  int kind = enum_stream_kind(nt_str(nt, id, "name"), an, nt_ref(nt, id, "block") >= 0);
  if (an == 1 && cid == comp_core_class(c, CORE_RANGE) && sp_streq(nt_str(nt, id, "name"), "first"))
    kind = ES_RANGE_FIRST;
  if (kind < 0) return 0;
  int blk = nt_ref(nt, id, "block");
  int pass = kind != ES_RANGE_FIRST && blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode &&
             cid == comp_core_class(c, CORE_RANGE);
  int direct = blk < 0 && (kind == ES_SUM || kind == ES_SUM_INIT) &&
               cid == comp_core_class(c, CORE_RANGE) && an_range_sum_route(c, id) == RS_WALK;
  if (kind != ES_RANGE_FIRST && !direct && !pass && !enum_stream_asks(kind) && (blk < 0 || nt_kind(nt, blk) != NK_BlockNode)) return 0;
  /* (a super lowered onto Enumerable's method keeps its route, save a question's, whose helper takes no block) */
  if (nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && !enum_stream_asks(kind)) return 0;
  if (nt_argv_has_splat(nt, av, an)) return 0;
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) == NK_KeywordHashNode || nt_kind(nt, av[i]) == NK_BlockArgumentNode) return 0;
  /* A user accumulator can act or raise between yields. Numeric
     accumulators use the runtime's compensated fold. */
  if (direct) kind = kind == ES_SUM ? ES_SUM_VALUES : ES_SUM_VALUES_INIT;
  if ((kind == ES_SUM_INIT || kind == ES_SUM_VALUES_INIT) && !nt_int(nt, id, "enum_numeric_seed", 0)) {
    int object = direct ? ES_SUM_VALUES_OBJECT : ES_SUM_OBJECT;
    TyKind seed = infer_type(c, av[0]);
    if (nt_int(nt, id, "enum_object_seed", 0) || ty_is_object(seed)) kind = object;
    else if (seed == TY_POLY && enum_stream_serves(c, id, cid, enum_stream_helper_names[object]) &&
             enum_stream_serves(c, id, cid, enum_stream_helper_names[kind]))
      return an_guard_enum_call(c, id, nt_ref(nt, id, "receiver"), EG_SUM_SEED) >= 0;
  }
  const char *hname = enum_stream_helper_names[kind];
  if (!enum_stream_serves(c, id, cid, hname)) return 0;
  if (kind == ES_MINMAX && enum_each_yields_one(c, id, cid)) return 0;   /* (enum_stream_builtin_walk) */
  if (pass) {
    int ready = an_stream_block_pass(c, id, blk);
    if (ready <= 0) return ready < 0;
  }
  nt_node_set_str(nt, id, "enum_stream_from", nt_str(nt, id, "name"));
  an_keep_written_name(nt, id, id);
  nt_node_set_str(nt, id, "name", hname);
  nt_set_ignore_visibility(nt, id, 1);
  if (nt_pass_flag(nt, id, NT_PF_ENUM_SUPER)) nt_clear_builtin_call(nt, id);   /* (the helper is a method of the class) */
  return 1;
}
static int enum_split_build(Compiler *c, int id, const char *hname, int takes, const int *arms, int narms);
/* Does Enumerable's `name` answer split call id on an object of class k, now or until a version of the program's runs
   (enum_split_build tells the two apart)? */
static int enum_split_answers(Compiler *c, int id, int k, const char *name) {
  return comp_enum_answers_first(c, id, k, name) || cplan_enum_version_guard(c, id, k, name, EVG_BOXED) >= 0;
}
/* Does k take an arm of its own for the call as written: a singleton class with a def of the name on its object, which
   the arm of the class it is made from would take (`instance_of?`)? */
static int enum_split_own_arm(Compiler *c, int id, int k, const char *name) {
  ElabVersion v;
  return c->classes[k].is_singleton_of && call_target(c, id, k, name, CT_OWN, NULL) >= 0 &&
         elab_history_versions(c, k, 0, name, &v, 1) <= 0;
}
/* The singleton classes of arms ahead of the rest, whose tests take their objects too */
static void enum_split_order(Compiler *c, int *arms, int n) {
  for (int i = 1; i < n; i++)
    for (int j = i, k = arms[i]; j > 0 && c->classes[k].is_singleton_of && !c->classes[arms[j - 1]].is_singleton_of; j--) {
      arms[j] = arms[j - 1];
      arms[j - 1] = k;
    }
}
/* A block form of select, map and their kin on a value known only at run
   time (a mixed Array's element, a parameter also given an Array): each
   class of the program the value can be whose streaming helper serves the
   call takes it, by a test of the class, and anything else the call as
   written, marked so it is not split again:

     (__enumsr = recv; __enumsa = arg
      __enumsr.instance_of?(K1) ? __enumsr.__enum_s_m(__enumsa) { blk } :
      __enumsr.instance_of?(K2) ? __enumsr.__enum_s_m(__enumsa) { blk' } :
      __enumsr.m(__enumsa) { blk'' })

   The test is exact: a subclass with an #each of its own is a class of its
   own here. Only a class with Enumerable behind it takes an arm (another
   one's call is CRuby's NoMethodError, as written), and not zip, whose
   block the arms would share with pairs of another type. 1 if split. */
static int enum_stream_split(Compiler *c, int id, DemrPass *ctx) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT)) return 0;
  int an = 0; const int *av = call_args(nt, id, &an);
  const char *nm = nt_str(nt, id, "name");
  /* (the walk of a copy, whose block takes one value: an arm for a class whose #each yields several, enum_copy_each_bind) */
  int takes = enum_copy_walk_takes(nt, id);
  int kind = takes == EW_ONE ? ES_EACH_ONE : takes == EW_RAW ? ES_EACH_RAW :
             enum_stream_kind(nm, an, nt_ref(nt, id, "block") >= 0);
  /* (a boxed zip's block takes pairs of another type than the helper's,
     and the arms share its parameter; minmax has the builtin copy's walk) */
  if (kind < 0 || kind == ES_ZIP || kind == ES_MINMAX) return 0;
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || (!enum_stream_asks(kind) && (blk < 0 || nt_kind(nt, blk) != NK_BlockNode))) return 0;
  if (nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) || nt_argv_has_splat(nt, av, an)) return 0;
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) == NK_KeywordHashNode || nt_kind(nt, av[i]) == NK_BlockArgumentNode) return 0;
  const char *hname = enum_stream_helper_names[kind];
  if (!ctx->stream_kind_init[kind]) {
    int h_undef = 0;
    if (ctx->any_undef_or_remove) {
      for (int k = 0; k < c->nclasses; k++) {
        ClassInfo *ci = &c->classes[k];
        if ((ci->nundefs && name_list_has(ci->undefs, ci->nundefs, hname)) ||
            (ci->nremoves && name_list_has(ci->removes, ci->nremoves, hname))) {
          h_undef = 1;
          break;
        }
      }
    }
    int nh = -1;
    const int *resp = (!h_undef && !demr_name_has_top_or_alias(c, hname))
                          ? comp_name_responders_nodep(c, hname, 0, &nh)
                          : NULL;
    int cap = 0;
    if (nh >= 0) {
      for (int i = 0; i < nh; i++) {
        int k = resp[2 * i];
        if (k < 0 || k >= c->nclasses) continue;
        ClassInfo *ci = &c->classes[k];
        if (ci->is_native_class || struct_walks_members(c, k) || comp_class_is_module(c, ci) ||
            !(ci->instantiated || ci->ctor_reachable)) continue;
        if (!comp_enum_reaches(c, k) && !ci->is_struct && (!an_hash_or_array_subclass(c, k) || an_range_sub_own_each(c, k))) continue;
        SP_VEC_ENSURE(ctx->stream_kind_cids[kind], cap, ctx->stream_kind_n[kind] + 1, 16);
        ctx->stream_kind_cids[kind][ctx->stream_kind_n[kind]++] = k;
      }
    }
    else {
      for (int k = 0; k < c->nclasses; k++) {
        ClassInfo *ci = &c->classes[k];
        if (ci->is_native_class || struct_walks_members(c, k) || comp_class_is_module(c, ci) ||
            !(ci->instantiated || ci->ctor_reachable)) continue;
        if (!comp_enum_reaches(c, k) && !ci->is_struct && (!an_hash_or_array_subclass(c, k) || an_range_sub_own_each(c, k))) continue;
        SP_VEC_ENSURE(ctx->stream_kind_cids[kind], cap, ctx->stream_kind_n[kind] + 1, 16);
        ctx->stream_kind_cids[kind][ctx->stream_kind_n[kind]++] = k;
      }
    }
    ctx->stream_kind_init[kind] = 1;
  }
  if (ctx->stream_kind_n[kind] == 0) return 0;
  const char *qn = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm;
  int *arms = sp_xmalloc(sizeof(int) * (size_t)ctx->stream_kind_n[kind]), narms = 0;
  for (int si = 0; si < ctx->stream_kind_n[kind]; si++) {
    int k = ctx->stream_kind_cids[kind][si];
    int members = !takes && struct_selects_members(c, k, qn);
    if ((!members && !enum_stream_serves(c, id, k, hname)) || (takes ? enum_each_yields_one(c, id, k) : !enum_split_answers(c, id, k, qn) && !enum_split_own_arm(c, id, k, qn))) continue;
    if (!members && struct_answers_enum(c, k, qn)) continue;
    if (!takes && !c->classes[k].is_struct && !comp_enum_reaches(c, k) && !an_builtin_root_enum(c, k, qn)) continue;   /* (a Hash's own select) */
    if (!poly_recv_may_be(c, id, k)) continue;
    arms[narms++] = k;
  }
  enum_split_order(c, arms, narms);
  int split = narms && enum_split_build(c, id, hname, takes, arms, narms);
  free(arms);
  return split;
}
/* Make call id the split above over the classes arms: each arm calls hname,
   or (NULL) the method as written over the elements the class's #each yields,
   as a receiver of a known class does (desugar_enum_method_recv): through
   the generator for one that may stop early, through the collector that
   hands #each the arguments for one that passes them on, and answering the
   receiver for the block form of an iterator. 1, split. */
/* Is call id a sum with no block, whose Range receiver walks the program's #each or adds its Integer endpoints up by
   what the Range is at run time (an_range_sum_route's RS_GUARD: no seed, or an Integer one)? Its Range arm asks
   __range_sum_walk */
static int enum_range_sum_guarded(Compiler *c, int id) {
  if (an_range_sum_route(c, id) != RS_GUARD) return 0;
  int n = 0;
  const int *av = nt_call_args(c->nt, id, &n);
  return n == 0 || infer_type(c, av[0]) == TY_INT;
}
/* The class whose one plain def of `name` an instance of class k runs, whenever it is asked: -1 where a class from k up
   to it undefines, redefines or aliases the name, or its def may not run */
static int enum_arm_owner(Compiler *c, int id, int k, const char *name) {
  int s = call_target(c, id, k, name, CT_METHODS, NULL), own = s >= 0 ? c->scopes[s].class_id : -1;
  for (int d = 0; own >= 0 && k >= 0 && d < c->nclasses; k = c->classes[k].parent, d++) {
    ElabVersion vs[2];
    int n = elab_history_versions(c, k, 0, name, vs, 2);
    if (k == own) return n == 1 && vs[0].v->kind == LR_DEF && !vs[0].v->may && !vs[0].v->unplaced ? own : -1;
    if (n) return -1;
  }
  return -1;
}
/* That class for #each, where its def has run by the time node id does: -1 otherwise */
static int core_each_run(Compiler *c, int id, int k) {
  int own = enum_arm_owner(c, -1, k, "each");
  ElabVersion v;
  return own >= 0 && elab_history_versions(c, own, 0, "each", &v, 1) == 1 && elab_def_before_call(c, id, v.v->node) ? own : -1;
}
/* May class k share its arm of the split of call id with others (enum_split_build)? Not Range or a subclass of it,
   whose walk has forms of its own, nor a class with an object that has a singleton class, whose methods are its own,
   nor one with a history of the method called. *each is the class of the #each it runs */
static int enum_arm_shares(Compiler *c, int id, int k, int *each) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name"), *on = nt_str(nt, id, "orig_name");
  ElabVersion v;
  if (k == comp_core_class(c, CORE_RANGE) || an_range_sub_own_each(c, k) || c->classes[k].is_singleton_of) return 0;
  for (int j = 0; j < c->nclasses; j++) if (c->classes[j].is_singleton_of == k + 1) return 0;
  if ((*each = enum_arm_owner(c, id, k, "each")) < 0) return 0;
  for (int a = k, d = 0; !sp_streq(nm, "each") && a >= 0 && d < c->nclasses; a = c->classes[a].parent, d++)
    if (elab_history_versions(c, a, 0, nm, &v, 1) || (on && elab_history_versions(c, a, 0, on, &v, 1))) return 0;
  return 1;
}
/* The first of the arms before arms[a] whose call is arms[a]'s too, the same helper over the same #each: a itself where
   there is none. each[] keeps the #each of those asked, -1 for a class that shares no arm */
static int enum_arm_first(Compiler *c, int id, const char *hname, int takes, const int *arms, int a, int *each) {
  if (takes == EW_RAW || !enum_arm_shares(c, id, arms[a], &each[a])) each[a] = -1;
  const char *h = hname ? hname : enum_source_helper(c, id, arms[a], nt_str(c->nt, id, "name"));
  for (int b = 0; each[a] >= 0 && b < a; b++)
    if (each[b] == each[a] && struct_selects_members(c, arms[b], nt_str(c->nt, id, "name")) == struct_selects_members(c, arms[a], nt_str(c->nt, id, "name")) && (hname || sp_streq(h, enum_source_helper(c, id, arms[b], nt_str(c->nt, id, "name")))) &&
        call_target(c, id, arms[b], h, CT_METHODS, NULL) == call_target(c, id, arms[a], h, CT_METHODS, NULL)) return b;
  return a;
}
static int enum_split_build(Compiler *c, int id, const char *hname, int takes, const int *arms, int narms) {
  /* (a reopening's method answers every class with Enumerable behind it: its copy takes the call, bec_select_copy) */
  int prog = (int)nt_int(c->nt, id, "enum_copy", -1);
  if (!takes && prog >= 0 && prog < c->nt->count && nt_pass_flag(c->nt, prog, NT_PF_ENUM_PROG_DEF)) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  /* (classes whose calls are one and the same share an arm, `r.instance_of?(K1) || r.instance_of?(K2)`: a copy of the
     block in each is code made and read once per class) */
  int *first = sp_xmalloc(sizeof(int) * (size_t)narms * 2);
  for (int a = 0; a < narms; a++) first[a] = enum_arm_first(c, id, hname, takes, arms, a, first + narms);
  int an = 0; const int *av = call_args(nt, id, &an);
  const char *nm = nt_str(nt, id, "name"), *qn = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm;
  int blk = nt_ref(nt, id, "block"), recv = nt_ref(nt, id, "receiver");
  int to_each = !hname && an > 0 && enum_each_args_name(nm);
  int self_result = !hname && blk >= 0 && (is_each_window(nm) || sp_streq(nm, "each_entry") || sp_streq(nm, "reverse_each") ||
                                           sp_streq(nm, "each_with_index"));
  int base = nt->count;
  char rn[64]; snprintf(rn, sizeof rn, "__enumsr_%s", comp_node_tag(c, id));
  int args = nt_ref(nt, id, "arguments");
  /* the argument (a helper takes one at most) is evaluated once, after the
     receiver and ahead of the test, as the call evaluated it */
  int aw = -1;
  if (an == 1) {
    char an0[72]; snprintf(an0, sizeof an0, "__enumsa_%s", comp_node_tag(c, id));
    aw = te_lvwrite(nt, an0, av[0]);
    args = te_args1(nt, te_lvread(nt, an0));
    Scope *as = comp_scope_of(c, id);
    if (as) scope_local_intern(as, an0);
  }
  /* the call as written, on the bound receiver: the last arm */
  int grecv = te_lvread(nt, rn);
  /* (the local has no class facts of its own yet: the receiver's, or a delegator among its values was taken for a value
     that answers the name, and `map` on it walked nothing) */
  nt_node_set_int(nt, grecv, "fact_like", nt_int(nt, recv, "fact_like", 0) ? nt_int(nt, recv, "fact_like", 0) : recv + 1);
  int gen = te_call(nt, grecv, nm, args >= 0 ? nt_clone_subtree(nt, args) : -1, blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
  nt_pass_flag_set(nt, gen, NT_PF_ENUM_STREAM_SPLIT);
  nt_set_send_blind(nt, gen, nt_send_blind(nt, id));   /* (a `__send__` reaches a private method in each arm too) */
  if (nt_int(nt, id, "enum_walk_kept", 0)) nt_node_set_int(nt, gen, "enum_walk_kept", 1);
  if (nt_int(nt, id, "enum_copy", -1) >= 0) nt_node_set_int(nt, gen, "enum_copy", nt_int(nt, id, "enum_copy", -1));
  if (takes) nt_node_set_int(nt, gen, "enum_in_copy", (int)nt_int(nt, id, "enum_in_copy", -1));
  int ahead = (int)nt_int(nt, id, "enum_ahead", 0);   /* (each arm runs where the call does: an_enum_ahead_of_reopen) */
  if (ahead) nt_node_set_int(nt, gen, "enum_ahead", 1);
  int *hcalls = sp_xmalloc(sizeof(int) * (size_t)narms);
  if (nt_str(nt, id, "orig_name")) nt_node_set_str(nt, gen, "orig_name", nt_str(nt, id, "orig_name"));
  int tail = gen;
  for (int a = narms - 1; a >= 0; a--) {
    int last = a == 0;
    hcalls[a] = -1;
    if (first[a] != a) continue;
    int on = te_lvread(nt, rn), aargs = args >= 0 ? (last ? args : nt_clone_subtree(nt, args)) : -1;
    int written = !takes && enum_split_own_arm(c, id, arms[a], qn);
    /* (a Range's first(n) walks #each even for none, as on a typed Range: Range's own helper, enum_stream_rename) */
    int members = !takes && struct_selects_members(c, arms[a], qn);
    const char *ahn = written || members ? NULL : hname;
    if (!hname && an == 1 && sp_streq(nm, "first") && blk < 0 && arms[a] == comp_core_class(c, CORE_RANGE) &&
        enum_stream_serves(c, id, arms[a], enum_stream_helper_names[ES_RANGE_FIRST]))
      ahn = enum_stream_helper_names[ES_RANGE_FIRST];
    /* (the block form of each_with_index(n), each_entry(n) and to_h(n) runs the block as #each yields, as on an object
       of one class) */
    char fwd[64];
    int sk = to_each && !written && !members && blk >= 0 ? enum_each_args_stream_kind(nm) : -1;
    if (sk >= 0) {
      snprintf(fwd, sizeof fwd, "%s_args", enum_stream_helper_names[sk]);
      /* (an #each that takes no such argument raises before it yields: no copy of the block for it) */
      int em = call_target(c, id, arms[a], "each", CT_METHODS, NULL);
      if (call_target(c, id, arms[a], fwd, CT_METHODS, NULL) >= 0 &&
          (em < 0 || c->scopes[em].def_node < 0 || def_takes_argc(nt, c->scopes[em].def_node, an))) ahn = fwd;
    }
    if (members) {
      on = te_call(nt, on, "to_a", -1, -1);
      nt_mark_builtin_call(nt, on);
      nt_node_set_int(nt, on, "made_to_a", 1);
    }
    else if (!ahn && !written) {
      on = te_call(nt, on, to_each ? enum_args_helper(c, id, arms[a], nm) : enum_source_helper(c, id, arms[a], nm), to_each ? aargs : -1, -1);
      nt_set_ignore_visibility(nt, on, 1);
    }
    int hc = te_call(nt, on, ahn ? ahn : nm, to_each && !ahn && !written ? -1 : aargs, blk < 0 || last ? blk : nt_clone_subtree(nt, blk));
    if (ahn) {
      nt_set_ignore_visibility(nt, hc, 1);
      /* (the name the arm takes back where the bound receiver turns out no
         object at all, enum_stream_unrename: not split a second time) */
      nt_node_set_str(nt, hc, "enum_stream_from", nm);
    }
    nt_pass_flag_set(nt, hc, NT_PF_ENUM_STREAM_SPLIT);
    if (written) nt_set_send_blind(nt, hc, nt_send_blind(nt, id));
    if (nt_str(nt, id, "orig_name")) nt_node_set_str(nt, hc, "orig_name", nt_str(nt, id, "orig_name"));
    /* (the site's copy of the Enumerable method serves the arm's call too: desugar_builtin_enum_calls takes only a
       call a copy was made for) */
    if (ahead) nt_node_set_int(nt, hc, "enum_ahead", 1);
    if (!hname && nt_int(nt, id, "enum_copy", -1) >= 0) nt_node_set_int(nt, hc, "enum_copy", nt_int(nt, id, "enum_copy", -1));
    hcalls[a] = hc;
    /* (a Range's subclass walks Range's #each as a Range does) */
    const char *tm = arms[a] == comp_core_class(c, CORE_RANGE) ? "is_a?" : "instance_of?";
    int test = te_call(nt, te_lvread(nt, rn), tm, te_args1(nt, te_class_test(nt, c->classes[arms[a]].name)), -1);
    nt_mark_builtin_call(nt, test);   /* the class test itself, never a program's instance_of? */
    for (int b = a + 1; b < narms; b++) {
      if (first[b] != a) continue;
      int t2 = te_call(nt, te_lvread(nt, rn), tm, te_args1(nt, te_class_test(nt, c->classes[arms[b]].name)), -1);
      nt_mark_builtin_call(nt, t2);
      test = ast_bin_logic(nt, "OrNode", test, t2);
    }
    if (self_result && !written) nt_node_set_int(nt, hc, "enum_self_result", te_lvread(nt, rn));   /* (a break's value is still the call's) */
    /* (a Range's, where the call may run before the program's Range#each is defined: the builtin's walk until then,
       as on a typed Range, an_guard_range_each) */
    int arm = hc;
    if (!hname && arms[a] == comp_core_class(c, CORE_RANGE)) {
      int native = -1;
      RangeEachPlan live = RANGE_EACH_NATIVE;
      cplan_range_each_guards(c, id, 0, &native, &live);
      int sumg = enum_range_sum_guarded(c, id);
      if (native >= 0 || sumg) {
        int nb = te_call(nt, te_lvread(nt, rn), nm, args >= 0 ? nt_clone_subtree(nt, args) : -1, blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
        nt_node_set_int(nt, nb, "range_each_arm", RANGE_EACH_NATIVE);
        nt_pass_flag_set(nt, nb, NT_PF_ENUM_STREAM_SPLIT);
        if (nt_int(nt, id, "enum_copy", -1) >= 0) nt_node_set_int(nt, nb, "enum_copy", nt_int(nt, id, "enum_copy", -1));
        if (sumg) {
          /* (the endpoints added up where both are Integers, as CRuby's sum does; any other Range walks #each) */
          int adds = range_ends_integer(nt, te_lvread(nt, rn), te_lvread(nt, rn));
          native = native >= 0 ? disp_choose(nt, native, nt_new_node(nt, "TrueNode"), adds) : adds;
          nt_node_set_int(nt, nb, "enum_guard_skip", 1);
          nt_node_set_int(nt, hc, "enum_guard_walk", 1);
        }
        arm = disp_choose(nt, native, nb, hc);
      }
    }
    /* (a def, alias or undef of the name that may run after the object is made: the call as written where it has) */
    int own = takes || written ? -1 : cplan_enum_version_guard(c, id, arms[a], qn, EVG_BOXED | EVG_BUILD | (ahead ? EVG_CLASS : 0));
    if (own >= 0) {
      int oc;
      if (cplan_enum_version_guard(c, id, arms[a], qn, EVG_BOXED | EVG_UNDEF) >= 0)
        oc = enum_undef_answer(c, id, arms[a], qn, rn, an == 1 ? nt_arr(nt, args, "arguments", &(int){0})[0] : -1, blk);
      else {
        oc = nt_clone_subtree(nt, gen);
        nt_node_set_int(nt, oc, "enum_ver_arm", EVA_MARK(EVA_OWN, arms[a]));
      }
      nt_node_set_int(nt, hc, "enum_ver_arm", EVA_MARK(EVA_ENUM, arms[a]));
      if (cplan_enum_version_guard(c, id, -1, qn, EVG_MODULE) >= 0) an_enum_ahead_of_reopen(nt, hc, id);
      arm = disp_choose(nt, own, oc, arm);
    }
    int ifn = es_if(nt, test, &arm, 1);
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, tail));
    nt_node_set_ref(nt, ifn, "subsequent", els);
    tail = ifn;
  }
  int stmts[3], ns = 0;
  stmts[ns++] = te_lvwrite(nt, rn, recv);
  if (nt_safe_nav(nt, id)) {
    /* (`recv&.m(arg)`: a nil receiver answers nil, and the argument does not run) */
    int nil = nt_new_node(nt, "NilNode"), rest[2], nr = 0;
    if (aw >= 0) rest[nr++] = aw;
    rest[nr++] = tail;
    /* (asked of nil: the receiver may have a nil? of its own; and never a program's equal?) */
    int is_nil = te_call(nt, nt_new_node(nt, "NilNode"), "equal?", te_args1(nt, te_lvread(nt, rn)), -1);
    nt_mark_builtin_call(nt, is_nil);
    tail = es_if(nt, is_nil, &nil, 1);
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", ast_stmts(nt, rest, nr));
    nt_node_set_ref(nt, tail, "subsequent", els);
    nt_set_safe_nav(nt, id, 0);
    aw = -1;
  }
  if (aw >= 0) stmts[ns++] = aw;
  stmts[ns++] = tail;
  for (int j = base; j < nt->count; j++)
    if ((nt_kind(nt, j) == NK_LocalVariableReadNode || nt_kind(nt, j) == NK_LocalVariableWriteNode) &&
        strncmp(nt_str(nt, j, "name"), "__enums", 7) == 0) nt_node_set_int(nt, j, "depth", 0);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, stmts, ns));
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  comp_grow_node_arrays(c);
  comp_stamp_nodes_from(c, base, id);
  Scope *es = comp_scope_of(c, id);
  if (es) scope_local_intern(es, rn);
  for (int a = 0; takes == EW_RAW && a < narms; a++) enum_raw_bind(c, nt_ref(nt, hcalls[a], "block"), enum_each_owner(c, id, arms[a]));
  free(hcalls);
  free(first);
  return 1;
}
/* Does builtins/enumerable.rb's definition take call id (named nm) on a
   boxed receiver (desugar_builtin_enum_calls)? Its copy walks whatever #each
   the value has. The forms left to the typed emitters are not its. */
static int enum_copy_takes(const NodeTable *nt, int id, const char *nm, int an) {
  if (builtin_enum_name_index(nm) < 0) return 0;
  if (is_reduce_alias(nm) && an > 0) return 0;
  return nt_ref(nt, id, "block") >= 0 ||
         !(is_reduce_alias(nm) || is_quantifier(nm) || sp_streq(nm, "count") || sp_streq(nm, "cycle") ||
           sp_streq(nm, "find_index") || sp_streq(nm, "each_with_index"));
}
/* The Hash and Array subclasses of the program with an #each of their own, listed once a pass; their count */
static int demr_root_classes(Compiler *c, DemrPass *ctx) {
  if (!ctx->root_init) {
    int cap = 0;
    ctx->root_init = 1;
    for (int k = 0; k < c->nclasses; k++) {
      const ClassInfo *ci = &c->classes[k];
      if (ci->is_native_class || ci->is_struct || !(ci->instantiated || ci->ctor_reachable) || !an_hash_or_array_subclass(c, k) ||
          call_target(c, -1, k, "__enum_to_a", CT_METHODS, NULL) < 0) continue;
      SP_VEC_ENSURE(ctx->root_cids, cap, ctx->root_n + 1, 16);
      ctx->root_cids[ctx->root_n++] = k;
    }
  }
  return ctx->root_n;
}
/* lazy reads its receiver element by element, fused into the call that forces it, so on an instance of a Hash or
   Array subclass with its own #each it is the receiver that changes, to the generator over that #each: where a round
   that still took it for a Hash put to_a there, and on a value known only at run time by a test of the class,
     (__enumsr = recv; __enumsr.instance_of?(K) ? __enumsr.__to_enum#each : __enumsr).lazy
   1 if it did. */
static int enum_lazy_source(Compiler *c, int id, DemrPass *ctx) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const gen = "__to_enum#each";
  int recv = nt_ref(nt, id, "receiver");
  if (recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT) || !demr_root_classes(c, ctx)) return 0;
  int made = nt_kind(nt, recv) == NK_CallNode && nt_int(nt, recv, "made_to_a", 0) && nt_ref(nt, recv, "receiver") >= 0;
  if (made || nt_int(nt, nt_paren_single(nt, recv), "ary_operand", 0) || ty_is_object(infer_type(c, recv))) {
    /* (a lazy's source is marked to be read as the Hash or Array it is, ary_operand: its own type is asked without
       the mark) */
    int src = nt_paren_single(nt, made ? nt_ref(nt, recv, "receiver") : recv), op = (int)nt_int(nt, src, "ary_operand", 0);
    if (op) nt_node_set_int(nt, src, "ary_operand", 0);
    TyKind it = infer_type(c, src);
    int cid = ty_is_object(it) ? ty_object_class(it) : -1;
    if (cid >= 0 && an_builtin_root_enum_each(c, cid, "lazy") && comp_enum_answers_first(c, id, cid, "lazy") &&
        call_target(c, id, cid, gen, CT_METHODS, NULL) >= 0) {
      int base = nt->count;
      int on = te_call(nt, src, gen, -1, -1);
      nt_set_ignore_visibility(nt, on, 1);
      nt_node_set_ref(nt, id, "receiver", on);
      comp_grow_node_arrays(c);
      comp_stamp_nodes_from(c, base, id);
      nt_pass_flag_set(nt, id, NT_PF_ENUM_STREAM_SPLIT);
      return 1;
    }
    if (op) nt_node_set_int(nt, src, "ary_operand", op);
  }
  if (infer_type(c, recv) != TY_POLY) return 0;
  int base = nt->count, tail = -1;
  char rn[64]; snprintf(rn, sizeof rn, "__enumsr_%s", comp_node_tag(c, id));
  for (int i = 0; i < ctx->root_n; i++) {
    int k = ctx->root_cids[i];
    if (!an_builtin_root_enum_each(c, k, "lazy") || call_target(c, id, k, gen, CT_METHODS, NULL) < 0 ||
        !comp_enum_answers_first(c, id, k, "lazy") || !poly_recv_may_be(c, id, k)) continue;
    int on = te_call(nt, te_lvread(nt, rn), gen, -1, -1);
    nt_set_ignore_visibility(nt, on, 1);
    int test = te_call(nt, te_lvread(nt, rn), "instance_of?", te_args1(nt, te_class_test(nt, c->classes[k].name)), -1);
    nt_mark_builtin_call(nt, test);
    int ifn = es_if(nt, test, &on, 1), els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, tail >= 0 ? tail : te_lvread(nt, rn)));
    nt_node_set_ref(nt, ifn, "subsequent", els);
    tail = ifn;
  }
  if (tail < 0) return 0;
  int stmts[2] = { te_lvwrite(nt, rn, recv), tail };
  nt_node_set_ref(nt, id, "receiver", ast_paren(nt, ast_stmts(nt, stmts, 2)));
  for (int j = base; j < nt->count; j++)
    if (nt_kind(nt, j) == NK_LocalVariableReadNode || nt_kind(nt, j) == NK_LocalVariableWriteNode) nt_node_set_int(nt, j, "depth", 0);
  nt_pass_flag_set(nt, id, NT_PF_ENUM_STREAM_SPLIT);
  comp_grow_node_arrays(c);
  comp_stamp_nodes_from(c, base, id);
  Scope *es = comp_scope_of(c, id);
  if (es) scope_local_intern(es, rn);
  return 1;
}
/* The other Enumerable calls on a value known only at run time that may be
   an instance of a Hash or Array subclass with its own #each: the run time
   reads such a value as the Hash or Array it is, so a method its class has
   from Enumerable, not of its own (an_builtin_root_enum), takes an arm over
   the elements #each yields. 1 if split. */
static int enum_root_split(Compiler *c, int id, DemrPass *ctx);
/* Does a boxed receiver's call id (an Enumerable name qn) take an arm for a Range whose #each the program writes: the
   name Range has from Enumerable, not of its own nor of a reopening, with that #each the one the call meets, fixed
   (no other version, no undef: an_guard_range_each's forms on a typed Range; so an Enumerator the call makes meets
   it too where it is read), and the receiver may be a Range? */
static int enum_range_poly_arm(Compiler *c, int id, const char *qn, int rcid) {
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || sp_streq(nm, "each") || (sp_streq(nm, "each_with_index") && nt_ref(c->nt, id, "block") >= 0)) return 0;
  if (cplan_range_each(c, id) != RANGE_EACH_RUBY) return 0;
  if (!(an_range_uses_each(c, id, qn) || enum_range_sum_guarded(c, id)) || core_method_vis("Enumerable", qn, 0, NULL) != 1 ||
      an_reopen_owner(c, id, CORE_RANGE) >= 0) return 0;
  ElabVersion vs[2];
  if (elab_history_versions(c, rcid, 0, "each", vs, 2) != 1 || vs[0].v->kind != LR_DEF || vs[0].v->may ||
      vs[0].v->unplaced) return 0;
  if (call_target(c, id, rcid, enum_source_helper(c, id, rcid, nm), CT_METHODS, NULL) < 0) return 0;
  return poly_recv_may_be(c, id, rcid);
}
/* Does a class of the program write or take away `name`, so that a version of it may run late (cplan_enum_version_guard)? */
static int enum_name_has_versions(Compiler *c, const DemrPass *ctx, const char *name) {
  int n = 0;
  comp_name_responders_nodep(c, name, 0, &n);
  return n != 0 || ctx->any_undef_or_remove;
}
/* The class of core (CORE_HASH, CORE_ARRAY) where call id of a method it has from Enumerable, not of its own nor of a
   reopening, walks the #each the program gave it, a plain def that has run where the call does; -1 otherwise */
static int enum_container_walks(Compiler *c, int id, const char *nm, const char *qn, int core, const DemrPass *ctx) {
  int cid = comp_core_class(c, core);
  /* (an Array a rewrite put between the receiver written and the call holds the elements already) */
  int recv = cid >= 0 ? nt_ref(c->nt, id, "receiver") : -1;
  const char *rn = nt_kind(c->nt, recv) == NK_CallNode ? nt_str(c->nt, recv, "name") : NULL;
  if (rn && (nt_int(c->nt, recv, "made_to_a", 0) || nt_int(c->nt, recv, "recv_hop", 0) ||
             nt_int(c->nt, recv, "e2a_obj_wrap", 0) || strncmp(rn, "__", 2) == 0)) return -1;
  if (cid < 0 || sp_streq(nm, "each") || !demr_class_may_have_e2a(ctx, cid) || cplan_builtin_call(c, id) ||
      nt_int(c->nt, id, "enum_in_copy", -1) >= 0 || core_method_vis("Enumerable", qn, 0, NULL) != 1 ||
      core_method_vis(core == CORE_HASH ? "Hash" : "Array", qn, 0, NULL) == 1 || an_reopen_owner(c, id, core) >= 0 ||
      core_each_run(c, id, cid) != cid || call_target(c, id, cid, "__enum_to_a", CT_METHODS, NULL) < 0) return -1;
  return cid;
}
static int enum_root_split(Compiler *c, int id, DemrPass *ctx) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT) || nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) ||
      nt_int(nt, id, "enum_in_copy", -1) >= 0 || cplan_builtin_call(c, id)) return 0;
  int an = 0; const int *av = call_args(nt, id, &an);
  const char *nm = nt_str(nt, id, "name");
  int blk = nt_ref(nt, id, "block");
  int to_each = an > 0 && enum_each_args_name(nm);
  /* (a forwarded `&b`, a local, is read again by each arm: a send by a run-time name keeps the one its caller gave) */
  int bx = blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  /* (not where the send picks between the method and Kernel's function, `select`: it tests the receiver itself) */
  int fwd = bx >= 0 && nt_kind(nt, bx) == NK_LocalVariableReadNode && nt_ref(nt, id, "dsend_kernel_guard") < 0;
  if (an > 1 || nt_argv_has_splat(nt, av, an) || (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode && !fwd)) return 0;
  /* (enum_lazy_source's) */
  if (sp_streq(nm, "lazy")) return 0;
  if (an == 1 && (nt_kind(nt, av[0]) == NK_KeywordHashNode || nt_kind(nt, av[0]) == NK_BlockArgumentNode)) return 0;
  const char *qn = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm;
  /* (a Range, where the program's Range#each is the one the call meets: the Enumerable methods Range has from
     Enumerable walk it, as on a value known to be a Range; the copy of builtins/enumerable.rb never sees one, as the
     run time reads a boxed Range by its members) */
  int rcid = comp_core_class(c, CORE_RANGE);
  int range = rcid >= 0 && !to_each && enum_range_poly_arm(c, id, qn, rcid);
  int subs = demr_root_classes(c, ctx) && (to_each || !enum_copy_takes(nt, id, nm, an));
  /* (to_set is lowered to a Set built from its receiver, which keeps no mark of a test) */
  int late = !sp_streq(qn, "to_set") && core_method_vis("Enumerable", qn, 0, NULL) == 1 && enum_name_has_versions(c, ctx, qn);
  /* (and a Hash or an Array whose #each the program reopened) */
  int hash = to_each ? -1 : enum_container_walks(c, id, nm, qn, CORE_HASH, ctx);
  int ary = to_each ? -1 : enum_container_walks(c, id, nm, qn, CORE_ARRAY, ctx);
  if (!range && !subs && !late && !to_each && hash < 0 && ary < 0) return 0;
  int *arms = sp_xmalloc(sizeof(int) * (size_t)((subs ? ctx->root_n : 0) + (late ? c->nclasses : 0) + (to_each ? c->nclasses : 0) + c->nclasses + 3)), narms = 0;
  /* (a class of the program with a version of the name that may run after its objects are made) */
  for (int k = 0; late && k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    if (ci->is_native_class || ci->is_struct || comp_class_is_module(c, ci) || !(ci->instantiated || ci->ctor_reachable) ||
        cplan_enum_version_guard(c, id, k, qn, EVG_BOXED) < 0 || call_target(c, id, k, "each", CT_METHODS, NULL) < 0 ||
        call_target(c, id, k, to_each ? "__enum_to_a_args" : "__enum_to_a", CT_METHODS, NULL) < 0 || !poly_recv_may_be(c, id, k)) continue;
    arms[narms++] = k;
  }
  for (int i = 0; subs && i < ctx->root_n; i++) {
    int k = ctx->root_cids[i];
    /* (a Range subclass's first with no count is its begin, and an Enumerator one makes is sized and shown by the
       Range) */
    if (!an_builtin_root_enum_each(c, k, qn) ||
        (blk < 0 && an_range_sub_own_each(c, k) && an == 0 && sp_streq(qn, "first")) ||
        call_target(c, id, k, to_each ? "__enum_to_a_args" : "__enum_to_a", CT_METHODS, NULL) < 0 ||
        !enum_split_answers(c, id, k, qn) || !poly_recv_may_be(c, id, k)) continue;
    arms[narms++] = k;
  }
  /* (an argument Enumerable's method hands to #each: every other class whose objects answer the name with it) */
  for (int k = 0, n = narms; to_each && k < c->nclasses; k++) {
    const ClassInfo *ci = &c->classes[k];
    int seen = 0;
    for (int a = 0; a < n; a++) seen |= arms[a] == k;
    if (seen || ci->is_native_class || ci->is_struct || comp_class_is_module(c, ci) || !(ci->instantiated || ci->ctor_reachable) ||
        !comp_enum_reaches(c, k) || !comp_enum_answers_first(c, id, k, qn) || cplan_undefined(c, k, 0, qn) ||
        call_target(c, id, k, "__enum_to_a_args", CT_METHODS, NULL) < 0 || !poly_recv_may_be(c, id, k)) continue;
    arms[narms++] = k;
  }
  /* (and the objects of all of these with a method of the name of their own) */
  for (int k = 0, n = narms; n && k < c->nclasses; k++) {
    int seen = 0;
    for (int a = 0; a < n; a++) seen |= arms[a] == k;
    for (int a = 0; a < n && !seen; a++)
      if (c->classes[k].is_singleton_of == arms[a] + 1 && enum_split_own_arm(c, id, k, qn)) { arms[narms++] = k; break; }
  }
  enum_split_order(c, arms, narms);
  if (hash >= 0 && poly_recv_may_be(c, id, hash)) arms[narms++] = hash;
  if (ary >= 0 && poly_recv_may_be(c, id, ary)) arms[narms++] = ary;
  if (range) arms[narms++] = rcid;
  int split = narms && enum_split_build(c, id, NULL, EW_NONE, arms, narms);
  free(arms);
  return split;
}
/* The helper a walk that takes a yield so (EW_ONE, EW_RAW) is bound through */
const char *enum_walk_helper(int takes) {
  return enum_stream_helper_names[takes == EW_ONE ? ES_EACH_ONE : ES_EACH_RAW];
}
/* Do call id's arguments fit the walk of enum_walk_rows[row]: the
   definition's argument counts, written out, with no keywords or block
   argument among them (enum_stream_builtin_walk)? */
static int enum_walk_args_fit(const NodeTable *nt, int id, int row) {
  int an = 0; const int *av = call_args(nt, id, &an);
  if (an < enum_walk_rows[row].lo || an > enum_walk_rows[row].hi || nt_argv_has_splat(nt, av, an)) return 0;
  for (int i = 0; i < an; i++)
    if (nt_kind(nt, av[i]) == NK_KeywordHashNode || nt_kind(nt, av[i]) == NK_BlockArgumentNode) return 0;
  return 1;
}
/* A block form whose builtins/enumerable.rb definition walks the receiver
   with its own #each (desugar_builtin_enum_calls takes the call onto it), on
   an object of class cid: the call stays as written for that rewrite, where
   the element array ran #each to its end before the first block call. The
   definition's walk takes one value from #each. Where the class's yields
   several, the walk is bound to it (enum_copy_each_bind). Only the forms the
   definition covers: a literal block and the definition's argument counts. */
static int enum_stream_builtin_walk(Compiler *c, int id, int cid) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nt_str(nt, id, "name");
  int row = enum_walk_row(nm);
  if (row < 0 || builtin_enum_name_index(nt_str(nt, id, "name")) < 0) return 0;
  int blk = nt_ref(nt, id, "block");
  int pass = nt_kind(nt, blk) == NK_BlockArgumentNode && cid == comp_core_class(c, CORE_RANGE);
  if (blk < 0 || (!pass && nt_kind(nt, blk) != NK_BlockNode) || nt_pass_flag(nt, id, NT_PF_ENUM_SUPER)) return 0;
  if (!enum_walk_args_fit(nt, id, row)) return 0;
  if (cid < 0 || cid >= c->nclasses || struct_walks_members(c, cid) || struct_answers_enum(c, cid, nm)) return 0;
  /* (a reopened Range's methods hand a block no Array: its #each of several values stays off too) */
  if (!enum_each_yields_one(c, id, cid) &&
      (cid == comp_core_class(c, CORE_RANGE) || !enum_stream_serves(c, id, cid, enum_walk_helper(enum_walk_rows[row].takes)))) return 0;
  if (pass) {
    int ready = an_stream_block_pass(c, id, blk);
    if (ready <= 0) return ready;
  }
  nt_node_set_int(nt, id, "enum_stream_walk", 1);   /* (desugar_builtin_enum_calls) */
  return 1;
}
static const char *const enum_raw_names[8] = {
  "__enum_x0", "__enum_x1", "__enum_x2", "__enum_x3", "__enum_x4", "__enum_x5", "__enum_x6", "__enum_x7" };
/* Replace child now for node n's field, the old one kept on it for enum_raw_restore */
static void enum_raw_swap(NodeTable *nt, int n, const char *field, int now) {
  nt_node_set_int(nt, n, "enum_raw_was", nt_ref(nt, n, field));
  nt_node_set_ref(nt, n, field, now);
}
/* What an #each of n values (0: a packed class) gave enum_raw_bind's block, as arguments: the values as yielded
   (raw), or the one element they make */
static int enum_raw_values(NodeTable *nt, int n, int raw) {
  const char *xn = "__enum_xs";
  if (n == 0 && raw) {
    int sp = nt_new_node(nt, "SplatNode");
    nt_node_set_ref(nt, sp, "expression", te_lvread(nt, xn));
    return te_args1(nt, sp);
  }
  if (n == 0) {
    int len = te_call(nt, te_lvread(nt, xn), "length", -1, -1);
    int first = te_call(nt, te_lvread(nt, xn), "[]", te_args1(nt, nt_new_int(nt, 0)), -1);
    int v = es_if(nt, te_call(nt, len, "<=", te_args1(nt, nt_new_int(nt, 1)), -1), &first, 1);
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, te_lvread(nt, xn)));
    nt_node_set_ref(nt, v, "subsequent", els);
    return te_args1(nt, v);
  }
  int rd[8];
  for (int q = 0; q < n; q++) rd[q] = te_lvread(nt, enum_raw_names[q]);
  return raw ? ast_args(nt, rd, n) : te_args1(nt, ast_array(nt, rd, n));
}
/* The walk block of a raw copy, `{ |x| ... yield(x) ... }`, over an #each of
   several values of class cid: it takes them all and hands them on,
     { |__enum_x0, __enum_x1| ... yield(__enum_x0, __enum_x1) ... }   (a fixed count)
     { |*__enum_xs| ... yield(*__enum_xs) ... }                       (a packed class)
   (names of their own: the arms of a boxed receiver share the copy's locals)
   and where it keeps the element (take_while's __enum_item), that is the
   Array of them, as each_entry packs it. The nodes replaced stay on the new
   ones (enum_raw_was), for enum_raw_restore. */
static void enum_raw_bind(Compiler *c, int blk, int cid) {
  NodeTable *nt = (NodeTable *)c->nt;
  int bp = nt_ref(nt, blk, "parameters"), pn = nt_ref(nt, bp, "parameters"), rn = 0;
  nt_arr(nt, pn, "requireds", &rn);
  if (rn != 1) return;
  int base = nt->count, encl = c->nscope[blk];
  int n = c->classes[cid].enum_yield_packed ? 0 : c->classes[cid].enum_yield_arity;
  Scope *ms = comp_scope_of(c, blk);
  /* (the block's own names: its parameter's goes, the new ones come) */
  char *was = sp_xstrdup(nt_str(nt, blk, "locals") ? nt_str(nt, blk, "locals") : "");
  const char *xn = nt_str(nt, nt_arr(nt, pn, "requireds", &rn)[0], "name");
  int nl = 0, no = 0;
  const char *const *ls = nt_scope_locals(nt, blk, &nl);
  const char **out = sp_xmalloc(sizeof *out * (size_t)(nl + 8));
  for (int i = 0; i < nl; i++) if (!sp_streq(ls[i], xn)) out[no++] = ls[i];
  if (n == 0) out[no++] = "__enum_xs";
  for (int q = 0; q < n; q++) out[no++] = enum_raw_names[q];
  nt_node_set_str(nt, blk, "enum_raw_locals", was);
  nt_node_set_int(nt, blk, "enum_raw_bound", 1);
  free(was);
  nt_scope_locals_set(nt, blk, out, no);
  free(out);
  int params = nt_new_node(nt, "ParametersNode");
  if (n == 0) {
    int rest = nt_new_node(nt, "RestParameterNode");
    nt_node_set_str(nt, rest, "name", "__enum_xs");
    nt_node_set_ref(nt, params, "rest", rest);
    LocalVar *lv = ms ? scope_local_intern(ms, "__enum_xs") : NULL;
    if (lv) lv->is_block_param = 1;
  }
  else {
    int ps[8];
    for (int q = 0; q < n; q++) {
      ps[q] = nt_new_node(nt, "RequiredParameterNode");
      nt_node_set_str(nt, ps[q], "name", enum_raw_names[q]);
      LocalVar *lv = ms ? scope_local_intern(ms, enum_raw_names[q]) : NULL;
      if (lv) lv->is_block_param = 1;
    }
    nt_node_set_arr(nt, params, "requireds", ps, n);
  }
  int nsub = 0, body = nt_ref(nt, blk, "body"), *sub = nt_subtree_ids(nt, &body, 1, &nsub);
  for (int i = 0; i < nsub; i++) {
    int raw = nt_kind(nt, sub[i]) == NK_YieldNode;
    if (raw) enum_raw_swap(nt, sub[i], "arguments", enum_raw_values(nt, n, 1));
    else if (nt_kind(nt, sub[i]) == NK_CallNode && sp_streq(nt_str(nt, sub[i], "name"), "<<")) {
      int an = 0; const int *av = call_args(nt, sub[i], &an);
      if (an == 1 && is_enum_item_helper(nt_str(nt, av[0], "name")))
        enum_raw_swap(nt, sub[i], "arguments", enum_raw_values(nt, n, 0));
    }
  }
  free(sub);
  enum_raw_swap(nt, bp, "parameters", params);
  comp_grow_node_arrays(c);
  comp_stamp_new_scope(c, base, encl);
}
/* Back to the walk as the definition has it, for a receiver no longer of the
   class (enum_stream_unrename) */
static void enum_raw_restore(Compiler *c, int blk) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!nt_int(nt, blk, "enum_raw_bound", 0)) return;
  char *was_locals = sp_xstrdup(nt_str(nt, blk, "enum_raw_locals"));
  nt_node_set_str(nt, blk, "locals", was_locals);
  nt_node_set_int(nt, blk, "enum_raw_bound", 0);
  free(was_locals);
  int base = nt->count, encl = c->nscope[blk], nsub = 0;
  int *sub = nt_subtree_ids(nt, &blk, 1, &nsub);
  for (int i = 0; i < nsub; i++) {
    int was = (int)nt_int(nt, sub[i], "enum_raw_was", -1);
    if (was < 0) continue;
    nt_node_set_ref(nt, sub[i], nt_kind(nt, sub[i]) == NK_BlockParametersNode ? "parameters" : "arguments", nt_clone_subtree(nt, was));
    nt_node_set_int(nt, sub[i], "enum_raw_was", -1);
  }
  free(sub);
  comp_grow_node_arrays(c);
  comp_stamp_new_scope(c, base, encl);
}
/* What the method whose builtins/enumerable.rb copy call id, an #each with a
   block, is in takes of a yield of several values (EW_*) */
static int enum_copy_walk_takes(const NodeTable *nt, int id) {
  int blk = nt_ref(nt, id, "block");
  if (!sp_streq(nt_str(nt, id, "name"), "each") || nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, blk) != NK_BlockNode) return EW_NONE;
  /* (a helper the definition walks through, __nmin_by, is a copy in it) */
  int helper = 0;
  for (int copy = (int)nt_int(nt, id, "enum_in_copy", -1); copy >= 0; copy = (int)nt_int(nt, copy, "enum_in_copy", -1), helper = 1) {
    if (nt_pass_flag(nt, copy, NT_PF_ENUM_OWN_DEF) || nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) return EW_NONE;   /* the program's own method */
    int bi = (int)nt_int(nt, copy, "enum_bi", -1);
    const char *nm = bi >= 0 && bi < sp_builtin_enum_names_n ? sp_builtin_enum_names[bi] : NULL;
    if (!nm) return EW_NONE;
    int row = enum_walk_row(nm);
    if (row >= 0) {
      int takes = enum_walk_rows[row].takes;
      /* (a blockless arm's walk hands no block anything) */
      return takes == EW_RAW && (helper || !nt_subtree_has_kind(nt, blk, NK_YieldNode)) ? EW_NONE : takes;
    }
    if (strncmp(nm, "__", 2) != 0) return EW_NONE;
  }
  return EW_NONE;
}
/* The #each of a copy on an object whose #each yields several values: the
   copy's block takes one, so the walk goes through the class's helper, which
   packs them as it yields (each_entry) or hands them on to a block bound to
   their count (each_raw, enum_raw_bind). A boxed receiver's takes an arm per
   such class (enum_stream_split). 1 if any did. */
static int enum_copy_each_bind(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int id = an_calls_named_first(c, "each"), next; id >= 0; id = next) {
    next = an_calls_named_next(id);
    int takes = nt_int(nt, id, "enum_in_copy", -1) >= 0 ? enum_copy_walk_takes(nt, id) : EW_NONE;
    if (takes == EW_NONE) continue;
    const char *hname = enum_walk_helper(takes);
    TyKind rt = infer_type(c, nt_ref(nt, id, "receiver"));
    int cid = ty_is_object(rt) ? ty_object_class(rt) : -1;
    if (cid < 0 || !enum_stream_serves(c, id, cid, hname) || enum_each_yields_one(c, id, cid)) continue;
    nt_node_set_str(nt, id, "enum_stream_from", "each");
    nt_node_set_str(nt, id, "name", hname);
    nt_set_ignore_visibility(nt, id, 1);
    if (takes == EW_RAW) enum_raw_bind(c, nt_ref(nt, id, "block"), enum_each_owner(c, id, cid));
    changed = 1;
  }
  return changed;
}
/* A call renamed onto a streaming helper whose receiver a later round
   widened past the class (`CSV.parse(text).map { }`, a Table or an Array):
   the helper is the class's alone, so the call takes back the name it was
   written with, and the routes of any other receiver. An arm of
   enum_stream_split does so only where its receiver is boxed no more: bound
   to the split's local, `x.each_codepoint` on a boxed x is an Enumerator,
   which the arm's class test never lets through. 1 if any did. */
static int enum_stream_unrename(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int kind = 0; kind < ES_N; kind++) {
    const char *hname = enum_stream_helper_names[kind];
    for (int id = an_calls_named_first(c, hname); id >= 0; id = an_calls_named_next(id)) {
      const char *from = nt_str(nt, id, "enum_stream_from");
      int recv = nt_ref(nt, id, "receiver");
      if (!from || recv < 0) continue;
      TyKind rt = infer_type(c, recv);
      if (ty_is_object(rt) && enum_stream_serves(c, id, ty_object_class(rt), hname)) continue;
      if (core_of_type(rt) == CORE_RANGE && cplan_range_each(c, id) == RANGE_EACH_RUBY &&
          enum_stream_serves(c, id, comp_core_class(c, CORE_RANGE), hname)) continue;
      if (nt_pass_flag(nt, id, NT_PF_ENUM_STREAM_SPLIT) && (rt == TY_POLY || ty_is_unknown_or_void(rt))) continue;
      char orig[32];
      snprintf(orig, sizeof orig, "%s", from);
      nt_node_set_str(nt, id, "name", orig);
      if (kind == ES_EACH_RAW) enum_raw_restore(c, nt_ref(nt, id, "block"));
      nt_set_ignore_visibility(nt, id, 0);
      changed = 1;
    }
  }
  return changed;
}

/* An each_entry the rename in desugar_enum_named_call made each, whose
   receiver a later round widened to a boxed value, while the program
   defines each_entry on a class that value can be, a builtin's reopening
   (`class Array; def each_entry`) or one of its own: the boxed walk the name each takes never reaches that
   method, so the call takes back the name it was written with and the
   dispatch picks the program's method or the builtin by the value's class.
   1 if any did. */
static int each_entry_unrename(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, own = -1;
  for (int id = an_calls_named_first(c, "each"); id >= 0; id = an_calls_named_next(id)) {
    const char *wn = nt_str(nt, id, "written_name");
    int recv = nt_ref(nt, id, "receiver");
    if (!wn || !sp_streq(wn, "each_entry") || recv < 0) continue;
    if (infer_type(c, recv) != TY_POLY) continue;
    if (own < 0) own = an_poly_builtin_owner(c, id, "each_entry") >= 0 || an_user_defines_method(c, "each_entry");
    if (!own) return changed;
    nt_node_set_str(nt, id, "name", "each_entry");
    changed = 1;
  }
  return changed;
}

/* Is the Enumerator call id answers read only by a call that walks it to an answer of its own (`.to_a`,
   `.first(2)`, a non-lazy one's `.map { }`), where nothing sees the Enumerator itself */
static int io_enum_consumed(NodeTable *nt, int id, const char *nm) {
  static const char *const walks[] = { "to_a", "force", "first", "entries", "each", "next", "size", "count",
                                       "include?", "to_h", "to_set", "sum", "min", "max", "sort", "tally", NULL };
  /* (a lazy one's steps answer a lazy one again, which the end of the chain walks) */
  static const char *const lazy_steps[] = { "map", "collect", "select", "filter", "reject", "filter_map", "flat_map",
                                            "take_while", "drop_while", "take", "drop", "compact", "uniq", "zip",
                                            "with_index", "each_with_index", NULL };
  static const char *const index_steps[] = { "with_index", "each_with_index", "with_object", NULL };
  const int *par = nt_parents(nt);
  for (int cur = id;;) {
    int p = par[cur];
    if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != cur) return 0;
    const char *pn = nt_str(nt, p, "name");
    if (pn && str_in(pn, walks)) return 1;
    /* (`f.map.with_index(1)`: the index step answers what its block makes, or another Enumerator the chain reads on) */
    if (pn && str_in(pn, index_steps)) { if (nt_ref(nt, p, "block") >= 0) return 1; cur = p; continue; }
    if (!sp_streq(nm, "lazy")) return nt_ref(nt, p, "block") >= 0;
    if (!pn || !str_in(pn, lazy_steps)) return 0;
    cur = p;
  }
}
/* Does the object a block's one parameter binds get out of it? A read of
   it that is not a receiver, a call on it that may answer it (or a copy of
   it) whose value is read, or a block that reaches its locals by other
   means (binding, eval), lets it out; so do implicit parameters and any
   other shape of parameters. */
static int noe_block_lets_out(Compiler *c, int blk) {
  static const char *const answers_other[] = {
    "read", "write", "string", "gets", "getc", "getbyte", "puts", "print", "printf", "putc", "pos", "size",
    "length", "eof?", "eof", "lineno", "tell", "rewind", "seek", "truncate", "closed?", "close", "close_read",
    "close_write", "closed_read?", "closed_write?", "readlines", "readline", "readchar", "readbyte", "ungetc",
    "ungetbyte", "pos=", "lineno=", "string=", "sync", "sync=", "fsync", "fileno", "isatty", "tty?", "pid",
    "external_encoding", "internal_encoding", "read_nonblock", "readpartial", "sysread", "syswrite",
    "write_nonblock", "pread", "to_s", "inspect", "nil?", "frozen?", "is_a?", "kind_of?", "instance_of?",
    "respond_to?", "class", "hash", "==", "!=", "equal?", NULL };
  static const char *const reach_locals[] = { "binding", "local_variables", "eval", "instance_eval",
                                              "instance_exec", NULL };
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, blk) != NK_BlockNode) return 1;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 0;
  if (nt_kind(nt, bp) != NK_BlockParametersNode) return 1;
  int ps = nt_ref(nt, bp, "parameters");
  if (ps < 0) return 0;
  int rn = 0, on = 0, pn2 = 0, kn = 0;
  const int *req = nt_arr(nt, ps, "requireds", &rn);
  nt_arr(nt, ps, "optionals", &on); nt_arr(nt, ps, "posts", &pn2); nt_arr(nt, ps, "keywords", &kn);
  if (rn != 1 || on || pn2 || kn || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 ||
      nt_ref(nt, ps, "block") >= 0 || nt_kind(nt, req[0]) != NK_RequiredParameterNode)
    return 1;
  const char *pn = nt_str(nt, req[0], "name");
  if (!pn) return 1;
  const int *par = comp_parent_map(c);
  int body = nt_ref(nt, blk, "body");
  if (body < 0) return 0;
  int *st = sp_xmalloc(sizeof(int) * 64), sn = 0, scap = 64, out = 0;
  st[sn++] = body;
  while (sn > 0 && !out) {
    int id = st[--sn];
    if (id < 0) continue;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_LocalVariableReadNode && sp_streq(nt_str(nt, id, "name"), pn)) {
      int p = par[id];
      const char *cn = p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id ? nt_str(nt, p, "name") : NULL;
      if (!cn || (!str_in(cn, answers_other) && an_def_value_used(nt, par, p))) out = 1;
      continue;
    }
    if (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && str_in(nt_str(nt, id, "name"), reach_locals)) { out = 1; continue; }
    int ch;
    for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch);) {
      SP_VEC_ENSURE(st, scap, sn + 1, 64);
      st[sn++] = ch;
    }
  }
  free(st);
  return out;
}
/* `K.open(...) { |io| ... }` of a native class whose binding can hold no
   String (`native_share ... "nil"`), where the block lets the object out:
   CRuby's leaves it holding no String once the block ends, which the
   package's `__open_none` does, so the call runs that one, and the
   class's "none" answers may be nil from then on (native_none_open). A
   block that lets nothing out has no one to see the String go. 1 if any. */
int desugar_native_open_none(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n = 0, cap = 0, *ids = NULL;
  /* (the renames after the walk of the name's calls) */
  for (int id = an_calls_named_first(c, "open"); id >= 0; id = an_calls_named_next(id)) {
    SP_VEC_ENSURE(ids, cap, n + 1, 8);
    ids[n++] = id;
  }
  for (int i = 0; i < n; i++) {
    int id = ids[i];
    int r = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (r < 0 || blk < 0 || !nt_is_const_ref_kind(nt_kind(nt, r))) continue;
    int k = const_node_class_index(c, r), nk = -1;
    for (int q = k, d = 0; q >= 0 && q < c->nclasses && d < 64; q = c->classes[q].parent, d++)
      if (c->classes[q].is_native_class) { nk = q; break; }
    if (nk < 0) continue;
    /* (the plan's answers at the call: the native class's own open, and its __open_none) */
    int om = call_target(c, id, k, "open", CT_CMETHOD, NULL);
    if (om < 0 || c->scopes[om].class_id != nk || call_target(c, id, k, "__open_none", CT_CMETHOD, NULL) < 0)
      continue;
    if (!noe_block_lets_out(c, blk)) continue;
    nt_node_set_str(nt, id, "name", "__open_none");
    if (!c->classes[nk].native_none_open) { c->classes[nk].native_none_open = 1; comp_touch_class(c->classes[nk].idx); }
    changed = 1;
  }
  free(ids);
  return changed;
}
/* An Enumerable method on a File or an IO: the class includes Enumerable,
   whose methods walk what its each yields, the lines. The call takes the
   Enumerator its each answers without a block for its receiver,
   `f.select { }` becoming `f.each.select { }`, which walks the lines from
   where the handle is as CRuby's does; the call on the handle was refused.
   A name File or IO answers itself, or one the program's reopening of the
   class or of an ancestor defines, keeps its call. 1 if any did. */
int desugar_io_enum_via_each(Compiler *c) {
  static const char *const extra[] = { "lazy", "chunk", NULL };
  static const char *const blockless_enum[] = { "each_slice", "each_cons", "each_with_index", "each_with_object",
                                                "lazy", "chunk_while", "slice_when", "chunk", NULL };
  static const char *const answers_self[] = { "each_slice", "each_cons", "each_with_index", "reverse_each", NULL };
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, ntab = 0;
  while (builtin_enumerable_arity_name(ntab)) ntab++;
  for (int t = 0;; t++) {
    const char *nm = t < ntab ? builtin_enumerable_arity_name(t) : extra[t - ntab];
    if (!nm) break;
    if (sp_streq(nm, "each_entry") || builtin_method_known("File", nm) || builtin_method_known("IO", nm)) continue;
    for (int id = an_calls_named_first(c, nm); id >= 0; id = an_calls_named_next(id)) {
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || nt_int(nt, id, "io_enum_each", 0) || infer_type(c, recv) != TY_IO) continue;
      if (cplan_builtin_reopen_def(c, id, "File", nm, NULL) >= 0) continue;
      /* (one with no block answers an Enumerator over the handle, whose inspect names the handle, not the each
         Enumerator; and the forms with a block that answer the receiver answer the handle, not the Enumerator,
         so either keeps its call where the value is read) */
      int blk = nt_ref(nt, id, "block") >= 0, an = 0;
      call_args(nt, id, &an);
      if (!blk && ((an == 0 && srange_blockless_enum_name(nm)) || str_in(nm, blockless_enum)) &&
          !ct_value_discarded(nt, nt_parents(nt), id) && !io_enum_consumed(nt, id, nm)) continue;
      if (blk && str_in(nm, answers_self) && !ct_value_discarded(nt, nt_parents(nt), id)) continue;
      int each = ast_call(nt, recv, "each", -1);
      if (each < 0) continue;
      nt_copy_loc(nt, each, recv);
      nt_node_set_str(nt, each, "io_enum_of", nm);
      /* (`f&.map { }` asks a nil handle for no each: nil is what the outer `&.` tests) */
      if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, each, 1);
      an_keep_written_name(nt, each, id);
      nt_node_set_ref(nt, id, "receiver", each);
      nt_node_set_int(nt, id, "io_enum_each", 1);
      comp_grow_node_arrays(c);
      changed = 1;
    }
  }
  return changed;
}

static int demr_attach_self_recv(Compiler *c, NodeTable *nt, int id) {
  int sn = nt_new_node(nt, "SelfNode");
  if (sn < 0) return 0;
  nt_set_self_receiver(nt, id, sn);
  comp_grow_node_arrays(c);
  c->nscope[sn] = c->nscope[id];
  return 1;
}

static int demr_desugar_implicit_self(Compiler *c, NodeTable *nt, int id,
                                      const char *nm, const char *qn, DemrPass *ctx) {
  /* `count` with no receiver inside another method of the same class: the
     redirect below keys on the receiver's type, and an implicit self has
     no receiver node at all, so an Enumerable call on self was left with
     nothing to resolve to. Give it one. */
  Scope *osc = comp_scope_of(c, id);
  int ocid = osc ? osc->class_id : -1;
  if (ocid < 0 || osc->is_cmethod) return 0;
  /* a Data class includes no Enumerable in CRuby -- `to_a` inside one is a
     NameError, not its members */
  if (ocid < c->nclasses && c->classes[ocid].is_data) return 0;
  /* a class without an #each that answers the name itself has the name
     it was called by back (detect, renamed to find by the pre-pass) */
  /* (the class's own, but for a lowered super into Enumerable's, lower_builtin_supers) */
  int esup = nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && cplan_builtin_call(c, id);
  /* (one a version of the name may come after: split on self, as an explicit receiver's is) */
  if (!esup && !comp_enum_ver_arm(nt, id, ocid) && call_target(c, id, ocid, "__enum_to_a", CT_METHODS, NULL) >= 0 &&
      cplan_enum_version_guard(c, id, ocid, qn, 0) >= 0)
    return demr_attach_self_recv(c, nt, id);
  if (qn != nm && !esup && !comp_enum_answers_first(c, id, ocid, qn)) return enum_unrename(nt, id);
  if (!demr_class_may_have_e2a(ctx, ocid)) return 0;
  if (call_target(c, id, ocid, "__enum_to_a", CT_METHODS, NULL) < 0) return 0;
  /* (a class whose method_missing answers each, synth_enum_to_a: its each is that method_missing's) */
  if (sp_streq(nm, "each") && call_target(c, id, ocid, "each", CT_METHODS, NULL) < 0) return 0;
  if (!esup && !comp_enum_answers_first(c, id, ocid, qn)) return 0;
  /* (a class further down with its own method of the name: self may be its object, as an explicit self is asked; not of
     a name the dispatch there has no arm of Enumerable's for) */
  if (!esup && enum_sub_answers(c, ocid, qn) && !str_in(qn, (const char *const[]){ "reverse_each", "lazy", "to_set", NULL }))
    return demr_attach_self_recv(c, nt, id);
  /* (an undef of the name that has run at the call: the call's NoMethodError, as for an explicit receiver) */
  if (cplan_enum_undefined(c, id, ocid, qn) && !enum_sub_defines(c, ocid, qn)) return enum_unrename(nt, id);
  /* (one given arguments for #each takes self for its receiver, and the
     redirect below hands them on, as for an explicit receiver) */
  if (demr_call_argc(nt, id) > 0 && enum_each_args_name(qn) &&
      call_target(c, id, ocid, "__enum_to_a_args", CT_METHODS, NULL) >= 0)
    return demr_attach_self_recv(c, nt, id);
  if (!c->classes[ocid].is_struct && enum_stream_rename(c, id, ocid)) return 1;
  /* (the walk of builtins/enumerable.rb takes self for its receiver) */
  if (enum_stream_builtin_walk(c, id, ocid)) return demr_attach_self_recv(c, nt, id);
  /* (a walk that answers its receiver takes self for it, and the redirect below keeps it for the call's value) */
  if (!esup && nt_ref(nt, id, "block") >= 0 &&
      (is_each_window(nm) || str_in(qn, (const char *const[]){ "each_with_index", "each_entry", "reverse_each", NULL })))
    return demr_attach_self_recv(c, nt, id);
  /* (the walk runs after the operands, as for an explicit receiver) */
  if (enum_operands_run_or_change(c, id) && (id = enum_super_hold_operands(c, id)) < 0) return 0;
  int selfn = nt_new_node(nt, "SelfNode");
  int wrap = nt_new_node(nt, "CallNode");
  if (selfn < 0 || wrap < 0) return 0;
  nt_node_set_str(nt, wrap, "name", "__enum_to_a");
  nt_set_ignore_visibility(nt, wrap, 1);
  nt_set_self_receiver(nt, wrap, selfn);
  nt_node_set_ref(nt, wrap, "arguments", -1);
  nt_node_set_ref(nt, wrap, "block", -1);
  nt_node_set_ref(nt, id, "receiver", wrap);
  nt_set_ignore_visibility(nt, id, 0);
  comp_grow_node_arrays(c);
  c->nscope[selfn] = c->nscope[id];
  c->nscope[wrap] = c->nscope[id];
  return 1;
}

static int demr_is_enum_lazy_driven(Compiler *c, const NodeTable *nt, int id,
                                    const char *nm, int blk) {
  /* find/detect/take_while are driven lazily through #next by their own
     emitter, so they terminate over an INFINITE enumerator; materializing
     the elements first would loop forever (#3590) */
  if (blk >= 0) {
    switch (nm[0]) {
    case 'd': if (sp_streq(nm, "detect")) return 1; break;
    case 'f': if (sp_streq(nm, "find") || sp_streq(nm, "find_index")) return 1; break;
    case 't': if (sp_streq(nm, "take_while")) return 1; break;
    default: break;
    }
    /* and so, with a block written at the call and no argument (a pattern
       leaves the block unused), are the queries the element that settles
       them ends, plus run groupings over an Enumerator */
    if (nt_kind(nt, blk) == NK_BlockNode && nt_ref(nt, id, "arguments") < 0) {
      switch (nm[0]) {
      case 'a': if (sp_streq(nm, "any?") || sp_streq(nm, "all?")) return 1; break;
      case 'c': if (sp_streq(nm, "count") || sp_streq(nm, "collect_concat")) return 1; break;
      case 'd': if (sp_streq(nm, "drop_while")) return 1; break;
      case 'f': if (sp_streq(nm, "flat_map") || sp_streq(nm, "filter_map")) return 1; break;
      case 'g': if (sp_streq(nm, "group_by")) return 1; break;
      case 'm': if (sp_streq(nm, "min_by") || sp_streq(nm, "max_by") || sp_streq(nm, "minmax_by")) return 1; break;
      case 'n': if (sp_streq(nm, "none?")) return 1; break;
      case 'o': if (sp_streq(nm, "one?")) return 1; break;
      case 'p': if (sp_streq(nm, "partition")) return 1; break;
      default: break;
      }
      if (is_run_grouping(nm) && !an_chunk_family_to_a(c, id) && an_reopen_owner(c, id, CORE_ARRAY) < 0)
        return 1;
    }
    return 0;
  }
  /* include?/member?/find_index(val) stop at the first hit through the same driver (#3756) */
  if ((sp_streq(nm, "include?") || sp_streq(nm, "member?") || sp_streq(nm, "find_index")) &&
      demr_call_argc(nt, id) == 1)
    return 1;
  return 0;
}

static int demr_desugar_enumerator(Compiler *c, NodeTable *nt, int id, const char *nm,
                                   int recv, NodeKind rk, int blk, TyKind rt, int *changed) {
  /* each_with_object delegates to each, which feeds each block result
     to a collector such as map! or gsub!. A snapshot loses that link. */
  if (blk >= 0 && is_with_object_alias(nm) && an_program_makes_collector_enum(c)) return 1;
  /* (inject(*a) is told apart by its count first, desugar_reduce_splat_args: a block may break out of an endless one) */
  int rac = 0;
  const int *rav = rt == TY_ENUMERATOR && is_reduce_alias(nm) ? nt_call_args(nt, id, &rac) : NULL;
  if (rav && nt_argv_has_splat(nt, rav, rac)) return 1;
  /* A materialized Enumerator delegates its block-driven Enumerable methods to
     its element array: `enum.map { }` -> `enum.to_a.map { }`. Index-producing
     and window-producing receivers have dedicated chain codegen -- leave them
     intact rather than materializing early. */
  int recv_is_index_enum = 0;
  int recv_is_slice_enum = 0;
  if (rk == NK_CallNode) {
    const char *rn = nt_str(nt, recv, "name");
    if (rn) {
      recv_is_slice_enum = is_each_window(rn);
      recv_is_index_enum = recv_is_slice_enum || sp_streq(rn, "each_with_index") ||
                           sp_streq(rn, "each_index") || sp_streq(rn, "with_index");
    }
  }
  /* (a fold of an index enumerator over a value only the run time holds or a
     held Enumerator has no chain arm: it reads the pairs through to_a) */
  if (recv_is_index_enum && blk >= 0 && is_reduce_alias(nm)) {
    int root = recv;
    while (root >= 0 && nt_kind(nt, root) == NK_CallNode && nt_ref(nt, root, "block") < 0) {
      const char *rn = nt_str(nt, root, "name");
      if (!rn || !(is_each_name(rn) || is_map_alias(rn) || sp_streq(rn, "with_index") ||
                   sp_streq(rn, "each_with_index") || sp_streq(rn, "each_index")))
        break;
      root = nt_ref(nt, root, "receiver");
    }
    TyKind roott = root >= 0 && root != recv ? infer_type(c, root) : TY_UNKNOWN;
    if (roott == TY_POLY || roott == TY_ENUMERATOR) recv_is_index_enum = recv_is_slice_enum = 0;
  }
  /* Blockless Enumerable terminals a materialized enumerator does not lower
     natively also delegate through the element array, excluding Array-only
     methods (join, index, reverse) that raise NoMethodError on Enumerator. */
  int enum_terminal = blk < 0 && demr_is_enum_terminal_name(nm) &&
                      !(sp_streq(nm, "join") || sp_streq(nm, "index") || sp_streq(nm, "reverse"));
  /* (a blockless find_index is an Enumerator over the receiver, which nothing walks yet: its builtin row) */
  if (enum_terminal && nt_ref(nt, id, "arguments") < 0 && sp_streq(nm, "find_index")) enum_terminal = 0;
  if (blk < 0 && sp_streq(nm, "first")) {
    /* bare `first` is `take(1)[0]`: stops after one element so infinite
       enumerators terminate (#3756), except arithmetic sequences which answer
       their begin directly (sp_enum_first). */
    const char *frn = rk == NK_CallNode ? nt_str(nt, recv, "name") : NULL;
    int may_aseq = !frn || sp_streq(frn, "step") || sp_streq(frn, "%") ||
                   sp_streq(frn, "__aseq_step") || sp_streq(frn, "each");
    if (demr_call_argc(nt, id) == 0 && !may_aseq && !an_enum_reopen_serves(c, id, rt, nm)) {
      int one = nt_new_node(nt, "IntegerNode");
      nt_node_set_int(nt, one, "value", 1);
      int targs = ast_args(nt, &one, 1);
      if (an_interpose_recv_call(c, id, "take", targs) < 0) return 1;
      int zero = nt_new_node(nt, "IntegerNode");
      nt_node_set_int(nt, zero, "value", 0);
      int zargs = ast_args(nt, &zero, 1);
      nt_node_set_str(nt, id, "name", "[]");
      nt_node_set_ref(nt, id, "arguments", zargs);
      comp_grow_node_arrays(c);
      c->nscope[one] = c->nscope[id]; c->nscope[targs] = c->nscope[id];
      c->nscope[zero] = c->nscope[id]; c->nscope[zargs] = c->nscope[id];
      *changed = 1;
      return 1;
    }
  }
  /* sort/min/max/minmax compare two [element, index] pairs, not (elem, idx) */
  if (blk >= 0 && recv_is_index_enum &&
      (sp_streq(nm, "sort") || sp_streq(nm, "min") || sp_streq(nm, "max") || sp_streq(nm, "minmax")))
    enum_terminal = 1;
  int enum_lazy_driven = demr_is_enum_lazy_driven(c, nt, id, nm, blk);
  if (recv_is_slice_enum && blk >= 0 &&
      !enum_lazy_driven && !is_map_alias(nm) && !is_each_name(nm) &&
      !sp_streq(nm, "with_index") && !sp_streq(nm, "each_with_index") &&
      !sp_streq(nm, "to_a") && !sp_streq(nm, "entries")) {
    if (demr_interpose_to_a(c, nt, id, 0, changed)) return 1;
  }
  /* (the block forms of the run groupings over [element, index] pairs or indices) */
  if (recv_is_index_enum && !recv_is_slice_enum && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode &&
      !enum_lazy_driven && (is_run_grouping(nm) || sp_streq(nm, "chunk")) &&
      nt_ref(nt, id, "arguments") < 0 && demr_finite_enum_source(c, nt, recv) &&
      !(sp_streq(nt_str(nt, recv, "name"), "each_index") && demr_runs_to_a_args(c, id))) {
    if (demr_interpose_to_a(c, nt, id, 0, changed)) return 1;
  }
  /* (sum's `&callable` over the pairs takes the Array's forward, which hands it each pair. The walk is program code:
     the receiver, the start value and the callable are held ahead of it, in that order) */
  if (recv_is_index_enum && !recv_is_slice_enum && blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode &&
      is_sum_name(nm) && !enum_lazy_driven &&
      !an_enum_reopen_serves(c, id, rt, nm) && enum_hold_range_operands(c, id)) {
    if (demr_interpose_to_a(c, nt, id, 0, changed)) return 1;
  }
  if (recv_is_index_enum && enum_terminal && !enum_lazy_driven &&
      !sp_streq(nm, "size") && !an_enum_reopen_serves(c, id, rt, nm)) {
    if (demr_interpose_to_a(c, nt, id, 0, changed)) return 1;
  }
  /* the blockless grouping/cycling Enumerables answer an Enumerator of their
     own; delegating through to_a gives the Array forms, which are wired (#3604) */
  int enum_regroup = blk < 0 && demr_is_enum_regroup_name(nm) && !sp_streq(nm, "each_entry") &&
                     (nm[0] != 's' || (demr_finite_enum_source(c, nt, recv) &&
                      (demr_slice_args_pure(nt, id) || demr_slice_arg_holdable(nt, id))));
  if ((!recv_is_index_enum || enum_regroup || (blk >= 0 && is_each_window(nm) && !recv_is_slice_enum) ||
       (is_each_name(nm) && blk >= 0 && recv_is_slice_enum)) &&
      !enum_lazy_driven && !sp_streq(nm, "to_a") && !sp_streq(nm, "entries") &&
      !an_enum_prog_call(c, id, nm) && !an_enum_reopen_serves(c, id, rt, nm) &&
      (blk >= 0 || enum_terminal || enum_regroup)) {
    /* Route block-form each_slice / each_cons on an Enumerator through the
       regrouping Enumerator's streaming `.each` so generator yields
       interleave with the block and endless sources stop on `break`. */
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && is_each_window(nm) && demr_call_argc(nt, id) == 1) {
      int wargs = nt_ref(nt, id, "arguments");
      int win = an_interpose_recv_call(c, id, nm, wargs);
      if (win >= 0) {
        nt_node_set_str(nt, win, "enum_recv", "1");
        nt_node_set_ref(nt, id, "arguments", -1);
        nt_node_set_str(nt, id, "name", "each");
        *changed = 1;
        return 1;
      }
    }
    /* the block forms of these answer the RECEIVING Enumerator (#3591) */
    if (blk >= 0 && nt_int(nt, id, "enum_self_result", -1) < 0 &&
        (is_each_window(nm) || sp_streq(nm, "each_entry") || sp_streq(nm, "reverse_each")))
      nt_node_set_int(nt, id, "enum_self_result", recv);
    /* (a blockless gsub or gsub!'s Enumerator: each_with_object's walk over it is the substitution) */
    if (blk >= 0 && sp_streq(nm, "each_with_object") && rk == NK_CallNode &&
        nt_ref(nt, recv, "block") < 0 && nt_str(nt, recv, "name") &&
        (sp_streq(nt_str(nt, recv, "name"), "gsub") || sp_streq(nt_str(nt, recv, "name"), "gsub!")))
      return 1;
    /* (slice_before/slice_after read the pattern before the source) */
    if (enum_regroup && nm[0] == 's' && !demr_slice_args_pure(nt, id) && !demr_hold_slice_arg(c, id))
      return 1;
    int wrap = an_interpose_recv_call(c, id, "to_a", -1);
    if (wrap < 0) return 1;
    /* Keep the receiver as an Enumerator when the call answers or regroups it (#3857). */
    if (nt_int(nt, id, "enum_self_result", -1) >= 0 ||
        nt_str(nt, id, "enum_recv") || (enum_regroup && is_each_window(nm)) ||
        (sp_streq(nm, "each_with_index") && blk >= 0))
      nt_node_set_str(nt, wrap, "enum_recv", "1");
    /* a statement `e.each { }` pulls the elements one at a time instead */
    if (is_each_or_index(nm) && blk >= 0)
      nt_node_set_str(nt, wrap, "enum_each_wrap", "1");
    /* the call still yields what the Enumerator yields (enum_pair_source_call) */
    nt_node_set_str(nt, wrap, "enum_hop", "1");
    nt_node_set_int(nt, wrap, "made_to_a", 1);
    enum_hop_yield_view(c, id, wrap);
    *changed = 1;
    return 1;
  }
  return 0;
}

static int demr_desugar_zip_args(Compiler *c, NodeTable *nt, int id, const char *nm,
                                 const char *qn, TyKind rt, DemrPass *ctx) {
  /* Native Array#zip (and Enumerable#zip once its receiver lowers to Array)
     stages all arguments in CRuby evaluation order before converting operands
     via #to_ary / #each in emit_zip_args / sp_poly_zip_n / emit_zip_many_block;
     eagerly wrapping operands in __enum_to_a here would run #each before later
     arguments evaluate. User-defined or reopened product keeps its arguments. */
  if (sp_streq(nm, "zip")) return 0;
  if (rt == TY_POLY) return 0;
  if (ty_is_array(rt) && an_reopen_owner(c, id, CORE_ARRAY) >= 0) return 0;
  if (rt == TY_RANGE && an_reopen_owner(c, id, CORE_RANGE) >= 0) return 0;
  if (ty_is_object(rt)) {
    int cid = ty_object_class(rt);
    if (cid < 0 || !comp_enum_answers_first(c, id, cid, qn) ||
        (!c->classes[cid].is_struct && an_enum_reaches(c, cid) == 0 &&
         !comp_enum_reaches(c, cid) && !an_builtin_root_enum(c, cid, qn)))
      return 0;
  }
  int zargs = nt_ref(nt, id, "arguments");
  int zn = 0; const int *zav = zargs >= 0 ? nt_arr(nt, zargs, "arguments", &zn) : NULL;
  int changed = 0;
  for (int zi = 0; zi < zn && zav; zi++) {
    int za = zav[zi];
    if (nt_kind(nt, za) == NK_CallNode) {
      const char *zn2 = nt_str(nt, za, "name");
      if (zn2 && sp_streq(zn2, "__enum_to_a")) continue;   /* idempotent */
    }
    TyKind zat = infer_type(c, za);
    if (!ty_is_object(zat)) continue;
    int zcid = ty_object_class(zat);
    if (zcid < 0 || !demr_class_may_have_e2a(ctx, zcid) ||
        call_target(c, id, zcid, "__enum_to_a", CT_METHODS, NULL) < 0) continue;
    int zwrap = nt_new_node(nt, "CallNode");
    if (zwrap < 0) continue;
    nt_node_set_str(nt, zwrap, "name", "__enum_to_a");
    nt_node_set_ref(nt, zwrap, "receiver", za);
    nt_set_ignore_visibility(nt, zwrap, nt_kind(nt, za) == NK_SelfNode);
    nt_node_set_ref(nt, zwrap, "arguments", -1);
    nt_node_set_ref(nt, zwrap, "block", -1);
    int stack_args[8];
    int *newargs = zn <= 8 ? stack_args : (int *)sp_xmalloc((size_t)zn * sizeof(int));
    for (int k = 0; k < zn; k++) newargs[k] = (k == zi) ? zwrap : zav[k];
    nt_node_set_arr(nt, zargs, "arguments", newargs, zn);
    if (newargs != stack_args) free(newargs);
    comp_grow_node_arrays(c);
    c->nscope[zwrap] = c->nscope[id];
    changed = 1;
    zav = nt_arr(nt, zargs, "arguments", &zn);
  }
  return changed;
}

static int demr_desugar_reopened_range(Compiler *c, NodeTable *nt, int id, const char *nm,
                                       const char *qn, int recv, int blk, DemrPass *ctx) {
  /* Reopened Range#each: Enumerable methods that Range inherits from
     Enumerable dispatch through Range#each via streaming / __enum_to_a helpers. */
  int rcid = comp_core_class(c, CORE_RANGE);
  int range_own = !an_range_uses_each(c, id, qn);
  if (range_own || cplan_range_each_deferred(c, id)) return 0;
  if (rcid < 0 || sp_streq(nm, "each") || (sp_streq(nm, "each_with_index") && blk >= 0) ||
      core_method_vis("Enumerable", qn, 0, NULL) != 1 ||
      an_reopen_owner(c, id, CORE_RANGE) >= 0 ||
      !demr_class_may_have_e2a(ctx, rcid) ||
      call_target(c, id, rcid, "__enum_to_a", CT_METHODS, NULL) < 0)
    return 0;
  /* Resolve changes of iterator before a rename erases the original Enumerable call. */
  if (an_guard_range_each(c, id, recv) >= 0) return 1;
  if (!is_each_window(nm) && enum_stream_rename(c, id, rcid)) return 1;
  int streamed = enum_stream_builtin_walk(c, id, rcid);
  if (streamed) return streamed < 0 ? 1 : 0;   /* < 0 split a possibly nil block pass */
  int returns_self = blk >= 0 && (is_each_window(nm) || sp_streq(qn, "each_entry"));
  if (returns_self) nt_node_set_int(nt, id, "enum_self_result", recv);
  if (!enum_hold_range_operands(c, id)) return 0;
  int wrap = an_interpose_recv_call(c, id, enum_source_helper(c, id, rcid, nm), -1);
  if (wrap < 0) return 0;
  if (returns_self) nt_node_set_str(nt, wrap, "enum_recv", "1");
  return 1;
}

/* Has the program given the class of Array or Hash type rt an #each, and does the class have method name itself, which
   walks the elements then all the same? */
int an_container_own_walk(Compiler *c, int id, TyKind rt, const char *name) {
  int core = ty_is_hash(rt) ? CORE_HASH : CORE_ARRAY, cid = comp_core_class(c, core);
  return cid >= 0 && core_method_vis(core == CORE_HASH ? "Hash" : "Array", name, 0, NULL) == 1 &&
         call_target(c, id, cid, "each", CT_METHODS, NULL) >= 0;
}
/* A reopened Hash#each or Array#each, a plain def that has run where the call does: a method the class has from
   Enumerable, and not its own of the name, walks what that #each yields, as a reopened Range's does. */
static int demr_desugar_reopened_container(Compiler *c, NodeTable *nt, int id, const char *nm, const char *qn, int blk,
                                           TyKind rt, DemrPass *ctx) {
  if (enum_container_walks(c, id, nm, qn, ty_is_hash(rt) ? CORE_HASH : CORE_ARRAY, ctx) < 0) return 0;
  int returns_self = blk >= 0 && (is_each_window(nm) || sp_streq(qn, "each_entry") || sp_streq(qn, "each_with_index"));
  if (returns_self) nt_node_set_int(nt, id, "enum_self_result", nt_ref(nt, id, "receiver"));
  return an_interpose_recv_call(c, id, "__enum_to_a", -1) >= 0;
}

static int demr_is_struct_native_name(const char *nm) {
  static const char *const snative[] = {
    "to_a", "values", "to_h", "members", "size", "length",
    "dig", "deconstruct", "deconstruct_keys", "with", "inspect", "to_s"
  };
  for (size_t t = 0; t < sizeof snative / sizeof snative[0]; t++)
    if (sp_streq(nm, snative[t])) return 1;
  return 0;
}

/* Has an undef taken the Enumerable name qn away when call id runs on an object of class cid? */
static int enum_call_undefined(Compiler *c, int id, int cid, const char *qn, int recv) {
  if (nt_pass_flag(c->nt, id, NT_PF_ENUM_SUPER) && cplan_builtin_call(c, id)) return 0;
  return cplan_enum_undefined(c, id, cid, qn) && !(nt_kind(c->nt, recv) == NK_SelfNode && enum_sub_defines(c, cid, qn));
}
static int demr_desugar_object_recv(Compiler *c, NodeTable *nt, int id, const char *nm,
                                    const char *qn, int recv, int blk, TyKind rt, DemrPass *ctx) {
  int cid = ty_object_class(rt);
  int ewi_mm = 0, qargc = demr_call_argc(nt, id);
  /* each_with_index keeps its own object-receiver clone (builtins/enumerable.rb)
     unless method_missing answers #each (synth_enum_to_a) or args are forwarded. */
  if (sp_streq(nm, "each_with_index") && qargc == 0) {
    if (cid >= 0 && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && call_target(c, id, cid, "each", CT_METHODS, NULL) >= 0 &&
        an_guard_enum_call(c, id, recv, EG_VERSION) >= 0) return 1;
    if (cid < 0 || cid >= c->nclasses || call_target(c, id, cid, "each", CT_METHODS, NULL) >= 0 ||
        call_target(c, id, cid, METHOD_MISSING_NAME, CT_METHODS, NULL) < 0)
      return cid >= 0 && cid < c->nclasses && enum_call_undefined(c, id, cid, qn, recv) && enum_undef_call(c, id, cid, rt);
    ewi_mm = 1;
  }
  if (!demr_class_may_have_e2a(ctx, cid) ||
      call_target(c, id, cid, "__enum_to_a", CT_METHODS, NULL) < 0) return 0;
  if (!c->classes[cid].is_struct && !ewi_mm && !nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) &&
      an_enum_reaches(c, cid) == 0 && !comp_enum_reaches(c, cid) && !an_builtin_root_enum(c, cid, qn) &&
      !(an_range_sub_walks(c, cid) && an_range_uses_each(c, id, qn)))
    return 0;
  /* (a Range's first with no count is its begin, whatever #each yields) */
  if (sp_streq(qn, "first") && qargc == 0 && an_range_sub_walks(c, cid)) return enum_unrename(nt, id);
  /* (and its sum, with no block, adds Integer endpoints up without a walk) */
  if (sp_streq(qn, "sum") && blk < 0 && an_range_sub_walks(c, cid)) {
    RangeSumRoute route = an_range_sum_route(c, id);
    if (route == RS_ENDPOINTS) return 0;
    if (route == RS_GUARD && an_guard_enum_call(c, id, recv, EG_RANGE_SUM) >= 0) return 1;
  }
  /* A Struct's blockless #each returns an Enumerator over its members (CRuby). */
  if (c->classes[cid].is_struct && blk < 0 &&
      (sp_streq(nm, "each") || (sp_streq(nm, "each_entry") && !an_enum_reopen_serves(c, id, rt, nm)))) {
    int em = sp_streq(nm, "each") ? call_target(c, id, cid, "each", CT_METHODS, NULL) : -1;
    if (em >= 0 && !scope_is_struct_synth(c, em)) return 0;
    if (an_interpose_recv_call(c, id, "__enum_to_a", -1) < 0) return 0;
    if (sp_streq(nm, "each_entry")) nt_node_set_str(nt, id, "name", "each");
    else nt_node_set_int(nt, id, "struct_own_each", 1);
    return 1;
  }
  if (sp_streq(nm, "each") && call_target(c, id, cid, "each", CT_METHODS, NULL) < 0) return 0;
  int enum_super = nt_pass_flag(nt, id, NT_PF_ENUM_SUPER) && cplan_builtin_call(c, id);
  /* (a def, alias or undef of the name that may run after the object is made: the call as written where it has) */
  if (!enum_super && an_guard_enum_call(c, id, recv, EG_VERSION) >= 0) return 1;
  if (!enum_super && !comp_enum_answers_first(c, id, cid, qn)) return enum_unrename(nt, id);
  if (enum_call_undefined(c, id, cid, qn, recv)) {
    int back = enum_unrename(nt, id);
    return enum_undef_call(c, id, cid, rt) || back;
  }
  if (an_enum_reopen_serves(c, id, rt, nm) && comp_enum_reaches(c, cid)) return 0;
  /* (on a Hash or Array subclass a reopening's method runs as on the builtin, its copy taking the call) */
  if (!enum_super && !comp_enum_reaches(c, cid) && an_enum_reopen_takes_sub(c, id, rt, nm)) return 0;
  if (nt_int(nt, id, "enum_guard_skip", 0)) return 0;
  if (sp_streq(nm, "minmax") && !c->classes[cid].is_struct) {
    int er = an_enum_reaches(c, cid);
    if (er == 0 && !an_builtin_root_enum(c, cid, qn)) return 0;
    if (er < 0) {
      int lowered = an_guard_enum_call(c, id, recv, EG_MIXIN);
      return lowered >= 0 && an_interpose_recv_call(c, lowered, "__enum_to_a", -1) >= 0;
    }
  }
  /* Struct/Data member accessors and native methods beat inherited Enumerable. */
  if (c->classes[cid].is_struct) {
    if (comp_ivar_index(&c->classes[cid], ivar_name_of(nm)) >= 0) return 0;
    if (demr_is_struct_native_name(nm)) return 0;
  }
  if (struct_selects_members(c, cid, qn)) {
    int ew = an_interpose_recv_call(c, id, "to_a", -1);
    if (ew < 0) return 0;
    nt_mark_builtin_call(nt, ew);
    nt_node_set_int(nt, ew, "made_to_a", 1);
    return 1;
  }
  if (enum_stream_rename(c, id, cid)) return 1;
  if (enum_stream_builtin_walk(c, id, cid)) return 0;
  if (blk >= 0 && (is_each_window(nm) || ewi_mm))
    nt_node_set_int(nt, id, "enum_self_result", recv);
  /* Forward arguments to #each via streaming or __enum_to_a_args helpers. */
  if (qargc > 0) {
    int sk = enum_each_args_stream_kind(qn);
    if (sk >= 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
      char hn[64];
      snprintf(hn, sizeof hn, "%s_args", enum_stream_helper_names[sk]);
      if (call_target(c, id, cid, hn, CT_METHODS, NULL) >= 0) {
        nt_node_set_str(nt, id, "enum_stream_from", nm);
        nt_node_set_str(nt, id, "name", hn);
        nt_set_ignore_visibility(nt, id, 1);
        return 1;
      }
    }
    if (enum_each_args_name(qn) &&
        call_target(c, id, cid, "__enum_to_a_args", CT_METHODS, NULL) >= 0) {
      if (an_interpose_recv_call(c, id, enum_args_helper(c, id, cid, qn), nt_ref(nt, id, "arguments")) < 0) return 0;
      nt_node_set_ref(nt, id, "arguments", -1);
      if (blk >= 0 && !sp_streq(qn, "to_a") && !sp_streq(qn, "entries") && !sp_streq(qn, "to_h"))
        nt_node_set_int(nt, id, "enum_self_result", recv);
      return 1;
    }
  }
  /* (the walk is program code, run after the operands) */
  if (enum_operands_run_or_change(c, id)) {
    if (enum_super) id = enum_super_hold_operands(c, id);
    else if (!enum_hold_range_operands(c, id)) return 0;
    if (id < 0) return 0;
  }
  const char *matn = enum_source_helper(c, id, cid, nm);
  int ew = an_interpose_recv_call(c, id, matn, -1);
  if (ew < 0) return 0;
  nt_node_set_int(nt, ew, "e2a_obj_wrap", 1);
  return 1;
}

/* The helpers a call that may run names (__enum_to_a, __enum_s_map), reached: the calls were renamed to them after
   compute_reachable, and what a helper calls is planned (ver_absent_note) only in a body that may run. 1 if any was. */
static int enum_helpers_reach(Compiler *c) {
  static const char *const collectors[] = { "__enum_to_a", "__enum_to_a_raw", "__enum_to_a_args" };
  const int nc = (int)(sizeof collectors / sizeof *collectors);
  int changed = 0;
  for (int k = 0; k < nc + 2 * ES_N; k++) {
    char args_name[64];
    const char *hn = k < nc ? collectors[k] : enum_stream_helper_names[(k - nc) % ES_N];
    if (k >= nc + ES_N) { snprintf(args_name, sizeof args_name, "%s_args", hn); hn = args_name; }
    int first = an_scopes_named_first(c, hn);
    if (first < 0) continue;
    for (int id = an_calls_named_first(c, hn); id >= 0; id = an_calls_named_next(id)) {
      const Scope *in = comp_scope_of(c, id);
      if (in && in->idx > 0 && !comp_scope_may_run(c, in->idx)) continue;
      /* (a receiver of no known class may be of any that has the helper) */
      int recv = nt_ref(c->nt, id, "receiver");
      TyKind rt = recv >= 0 ? infer_type(c, recv) : TY_UNKNOWN;
      int only = ty_is_object(rt) ? call_target(c, id, ty_object_class(rt), hn, CT_METHODS, NULL) : -1;
      for (int s = first; s >= 0; s = an_scopes_named_next(c, hn, s)) {
        if (c->scopes[s].reachable || (only >= 0 && s != only)) continue;
        c->scopes[s].reachable = 1;
        comp_touch_scope(s);
        changed = 1;
      }
    }
  }
  return changed;
}

/* Does node v, an operand of node at, hold a Range, or an object of a subclass of it, whose #each is the program's,
   there for sure by then? */
static int range_value_walks(Compiler *c, int at, int v) {
  TyKind t = v >= 0 ? infer_type(c, v) : TY_UNKNOWN;
  int k = ty_is_object(t) ? ty_object_class(t) : core_of_type(t) == CORE_RANGE ? comp_core_class(c, CORE_RANGE) : -1;
  if (k < 0 || (ty_is_object(t) ? !an_range_sub_walks(c, k) : cplan_range_each(c, -1) != RANGE_EACH_RUBY)) return 0;
  return core_each_run(c, at, k) >= 0;
}
/* The forms that reach a Range's #each through its to_a or first, written as those calls where the #each is the
   program's: `[*r]`, `Array(r)`, `r.last(n)` (the tail of to_a) and `r.min(n)` (first(n), in Range#min) */
static int desugar_range_walk_forms(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = comp_core_class(c, CORE_RANGE) >= 0 && cplan_range_each(c, -1) == RANGE_EACH_RUBY, changed = 0;
  for (int k = 0; !any && k < c->nclasses; k++) any = an_range_sub_own_each(c, k);
  if (!any) return 0;
  int n0 = nt->count;
  NT_FOREACH_KIND(nt, NK_SplatNode, id) {
    int e = id < n0 ? nt_ref(nt, id, "expression") : -1;
    if (e < 0 || !range_value_walks(c, id, e)) continue;
    int k0 = nt->count, call = ast_call(nt, e, "to_a", -1);
    nt_node_set_ref(nt, id, "expression", call);
    comp_stamp_scope_from(c, k0, id);
    changed = 1;
  }
  static const char *const names[] = { "Array", "last", "min" };
  for (int q = 0; q < 3; q++)
    for (int id = an_calls_named_first(c, names[q]); id >= 0; id = an_calls_named_next(id)) {
      int an = 0, recv = nt_ref(nt, id, "receiver");
      const int *av = id < n0 && nt_kind(nt, id) == NK_CallNode ? nt_call_args(nt, id, &an) : NULL;
      if (an != 1 || nt_ref(nt, id, "block") >= 0 || nt_kind(nt, av[0]) == NK_SplatNode ||
          nt_is_nonpos_arg_kind(nt_kind(nt, av[0])) || cplan_builtin_call(c, id) || (recv < 0) != (q == 0) ||
          !range_value_walks(c, id, q ? recv : av[0]) || cplan_user_fresh(c, id).mi >= 0) continue;
      if (q == 0) {
        nt_node_set_ref(nt, id, "receiver", av[0]);
        nt_node_set_ref(nt, id, "arguments", -1);
        nt_node_set_str(nt, id, "name", "to_a");
      }
      else if (q == 1) an_interpose_recv_call(c, id, "to_a", -1);
      else nt_node_set_str(nt, id, "name", "first");
      changed = 1;
    }
  return changed;
}

int desugar_enum_method_recv(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = enum_stream_unrename(c) | each_entry_unrename(c) | enum_copy_each_bind(c) | desugar_range_walk_forms(c);
  int n0 = nt->count;
  ANameHash *enum_user_names = NULL;
  int ncands = 0;
  const int *cands = demr_candidates(c, nt, &enum_user_names, &ncands);
  DemrPass ctx;
  demr_pass_init(c, &ctx);
  MtabMark mt_pass = mtab_mark(c);
  for (int ci = 0; ci < ncands; ci++) {
    int id = cands[ci];
    if (id >= n0) break;
    if (nt_kind(nt, id) != NK_CallNode) continue;
    /* The no-each rewrite retains the original call only for its
       result type. Its receiver already performs the missing dispatch. */
    if (nt_int(nt, id, "ene_kept", 0)) continue;
    /* (left whole for its own lowering, which a `to_a` put before the walk would hide it from) */
    if (sbwi_waits(c, id, n0)) continue;
    mtab_pop(c, mt_pass);
    mtab_push_in(c, id);   /* (what the call's name asks of the tables is the call's) */
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    DemrRecvTy rty = { recv, 0, TY_UNKNOWN, id };
    /* a method the program defines on Enumerator answers the call itself:
       the hops below would hand it to the element array's builtin */
    if (nm && recv >= 0 && anh_has(enum_user_names, nm)) {
      if (demr_recv_ty(c, &rty) == TY_ENUMERATOR &&
          cplan_user_fresh(c, id).mi >= 0) continue;
    }
    int lch = 0;
    int handled = desugar_enum_named_call(c, id, nt, nm, &rty, &ctx, &lch);
    if (lch) { changed = 1; rty.have_rt = 0; }
    if (handled) continue;
    if (!nm || !is_array_enum_method(nm)) continue;
    /* the name the call was written with, where the pre-pass renamed it
       (detect to find): the one a class's own reader or method answers */
    const char *qn = nt_str(nt, id, "orig_name") ? nt_str(nt, id, "orig_name") : nm;
    if (enum_each_hop_unwrap(c, id)) { changed = 1; continue; }
    if (recv >= 0 && zip_splat_splits(c, id)) continue;   /* (desugar_zip_splat_args takes it) */
    if (sp_streq(nm, "lazy") && ctx.has_any_e2a && enum_lazy_source(c, id, &ctx)) { changed = 1; continue; }
    if (recv < 0) {
      changed |= demr_desugar_implicit_self(c, nt, id, nm, qn, &ctx);
      continue;
    }
    /* find_all == select once the receiver is ARRAY-shaped (a hash receiver
       reaches here as the redispatched pair array, so the result is the
       Enumerable pair list, not a hash) */
    if (sp_streq(nm, "find_all") && nt_ref(nt, id, "block") >= 0 && !an_enum_prog_call(c, id, nm) &&
        (ty_is_array(comp_ntype(c, recv)) || ty_is_array(demr_recv_ty(c, &rty))) &&
        an_reopen_owner(c, id, CORE_ARRAY) < 0) {   /* an Array reopening's own find_all runs */
      nt_node_set_str(nt, id, "name", "select");
      changed = 1;
      continue;
    }
    /* already redirected through __enum_to_a -> leave it (idempotent) */
    NodeKind rk = nt_kind(nt, recv);
    if (rk == NK_CallNode) {
      const char *rn = nt_str(nt, recv, "name");
      if (nt_int(nt, recv, "e2a_obj_wrap", 0)) {
        int wr = nt_ref(nt, recv, "receiver");
        TyKind wt = wr >= 0 ? infer_type(c, wr) : TY_UNKNOWN;
        if (wt == TY_POLY || wt == TY_ENUMERATOR) {
          nt_node_set_ref(nt, id, "receiver", wr);
          nt_node_set_int(nt, recv, "e2a_obj_wrap", 0);
          changed = 1;
          continue;
        }
      }
      if (rn && sp_streq(rn, "__enum_to_a")) continue;
    }
    int blk = nt_ref(nt, id, "block");
    if (sp_streq(nm, "sum") && demr_recv_ty(c, &rty) == TY_RANGE &&
        cplan_range_each(c, id) != RANGE_EACH_NATIVE && an_reopen_owner(c, id, CORE_RANGE) < 0) {
      if (sd_reject_excess_args(c, id, 1, "0..1")) { changed = 1; continue; }
      if (blk < 0) {
        RangeSumRoute route = an_range_sum_route(c, id);
        if (route != RS_ENDPOINTS && (an_guard_enum_call(c, id, recv, EG_RANGE_EACH) >= 0 ||
            (route == RS_GUARD && an_guard_enum_call(c, id, recv, EG_RANGE_SUM) >= 0))) {
          changed = 1;
          continue;
        }
      }
    }
    int is_zip = sp_streq(nm, "zip") || sp_streq(nm, "product");
    if (demr_is_non_enum_literal(rk)) {
      if (!ctx.has_any_e2a || !is_zip) continue;
    }
    else if (!ctx.has_any_e2a && blk < 0 && !demr_is_enum_blockless_name(nm)) continue;
    TyKind rt = demr_recv_ty(c, &rty);
    if (rt == TY_UNKNOWN && blk >= 0 && sp_streq(nm, "each") && demr_bang_enum_hash_local(c, recv)) rt = TY_ENUMERATOR;
    /* (not a stage or the end of a lazy chain, which is fused whole: its `lazy` has no value to test the class of) */
    if (rt == TY_POLY && !chain_is_lazy_valued(c, recv) && (((blk >= 0 || enum_stream_asks(enum_stream_kind(nm, demr_call_argc(nt, id), 0))) && enum_stream_split(c, id, &ctx)) ||
                          enum_root_split(c, id, &ctx))) { changed = 1; continue; }
    if (rt == TY_POLY && blk >= 0 && sym_proc_poly_pair_view(c, id)) changed = 1;
    if (rt == TY_ENUMERATOR && to_h_block_walked(nt, id)) continue;   /* (walked as its block runs: desugar_to_h_block) */
    if (rt == TY_ENUMERATOR && demr_desugar_enumerator(c, nt, id, nm, recv, rk, blk, rt, &changed)) continue;
    if (ctx.has_any_e2a && is_zip) changed |= demr_desugar_zip_args(c, nt, id, nm, qn, rt, &ctx);
    /* (a Range of other ends has no guard for an #each that may not have run) */
    if (core_of_type(rt) == CORE_RANGE && ctx.has_any_e2a && cplan_range_each(c, id) == RANGE_EACH_RUBY &&
        (rt == TY_RANGE || core_each_run(c, id, comp_core_class(c, CORE_RANGE)) >= 0) &&
        demr_desugar_reopened_range(c, nt, id, nm, qn, recv, blk, &ctx)) {
      changed = 1;
      continue;
    }
    if ((ty_is_hash(rt) || ty_is_array(rt)) && ctx.has_any_e2a) {
      changed |= demr_desugar_reopened_container(c, nt, id, nm, qn, blk, rt, &ctx);
      continue;
    }
    if (ty_is_object(rt) && ctx.has_any_e2a)
      changed |= demr_desugar_object_recv(c, nt, id, nm, qn, recv, blk, rt, &ctx);
  }
  mtab_pop(c, mt_pass);
  demr_pass_free(&ctx);
  return changed | enum_helpers_reach(c);
}

/* `for x in obj` over a user Enumerable (a class with an #each, hence a
   synthesized __enum_to_a): materialize the receiver to a flat element array so
   the for-loop iterates it via the existing array path. Without this the loop
   collection is unrecognized and silently iterates nothing. Idempotent; struct
   classes serve to_a natively and are left alone. */
/* A terminal that the lazy pipeline does not fuse -- sum, count, min, include?
   and friends -- runs on the materialized result instead: `lz.sum` becomes
   `lz.to_a.sum`. Without this the call had no lazy arm at all and answered nil
   or refused to compile (#3585). */
/* `a.upto(b)` over Strings is the String range `(a..b)`: the succ-based walk
   the range's own iteration already does. There was no arm for it at all
   (#3600). The Integer form has its own emitter and is left alone. */
/* `Enumerator.new { |y| src.each(&y) }`: the yielder passed as a block. It has
   no proc object -- `y << v` lowers to a Fiber.yield -- so drive the iterator
   with a literal block that pushes each element instead (#3587). */
int desugar_yielder_block_arg(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  /* The two walks below ran over every node once per generator, every round.
     Their candidates -- a call named to_proc, a call passed a block argument
     -- are collected once, ascending; each is still tested in full where it
     is used, since a rewrite for one generator (`&y.to_proc` -> `&y`) can
     make a node a candidate's match for the next. */
  int *tp_ids = NULL, ntp = 0, *ba_ids = NULL, nba = 0;
  int *gens = NULL, ngens = 0, gcap = 0;
  for (int en = an_calls_named_first(c, "new"); en >= 0; en = an_calls_named_next(en)) {
    if (en >= n0 || nt_kind(nt, en) != NK_CallNode) continue;
    int erecv = nt_ref(nt, en, "receiver");
    if (erecv < 0 || !nt_is_const_ref_kind(nt_kind(nt, erecv))) continue;
    const char *ecn = key_name(c, erecv);
    if (!ecn || !sp_streq(ecn, "Enumerator")) continue;
    int eblk = nt_ref(nt, en, "block");
    if (eblk < 0 || nt_kind(nt, eblk) != NK_BlockNode) continue;
    SP_VEC_ENSURE(gens, gcap, ngens + 1, 8);
    gens[ngens++] = en;
  }
  if (!ngens) { free(gens); return 0; }
  if (ngens > 1) qsort(gens, (size_t)ngens, sizeof(int), cmp_int_asc);
  tp_ids = sp_xmalloc(sizeof(int) * (size_t)(n0 > 0 ? n0 : 1));
  ba_ids = sp_xmalloc(sizeof(int) * (size_t)(n0 > 0 ? n0 : 1));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, "to_proc")) tp_ids[ntp++] = id;
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) ba_ids[nba++] = id;
  }
  for (int gi = 0; gi < ngens; gi++) {
    int en = gens[gi];
    int eblk = nt_ref(nt, en, "block");
    if (eblk < 0 || nt_kind(nt, eblk) != NK_BlockNode) continue;
    const char *yname = block_param_name(c, eblk, 0);
    int ebody = nt_ref(nt, eblk, "body");
    if (!yname || ebody < 0) continue;
    /* The yielder is a value of its own (the fiber under the Yielder id when
       a proc inside the body captures it), never a container: its `<<` is
       a Fiber.yield. Pin it boxed so the push evidence on `y << [x, i]` in
       such a proc cannot make it an array. */
    { Scope *ysc = comp_scope_of(c, eblk);
      LocalVar *ylv = ysc ? scope_local_intern(ysc, yname) : NULL;
      if (ylv && !ylv->rbs_seeded) { lv_set_type(ylv, TY_POLY); ylv->rbs_seeded = 1; ylv->is_block_param = 1; } }
    /* `y.to_proc` names the same channel the yielder is: a call through it
       pushes, and `&y.to_proc` is `&y`. Neither had an arm, so the explicit
       spelling raised NoMethodError (#3844). Rewritten before the `&y` loop
       below so the block-argument form rides it. */
    for (int ti = 0; ti < ntp; ti++) {
      int id = tp_ids[ti];
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *tnm = nt_str(nt, id, "name");
      if (!tnm || !sp_streq(tnm, "to_proc")) continue;
      int trecv = nt_ref(nt, id, "receiver");
      if (trecv < 0 || nt_kind(nt, trecv) != NK_LocalVariableReadNode) continue;
      const char *tvn = nt_str(nt, trecv, "name");
      if (!tvn || !sp_streq(tvn, yname)) continue;
      if (!nt_subtree_contains(nt, ebody, id)) continue;
      /* `&y.to_proc` -> `&y` */
      for (int ba = 0; ba < n0; ba++)
        if (nt_kind(nt, ba) == NK_BlockArgumentNode && nt_ref(nt, ba, "expression") == id) {
          nt_node_set_ref(nt, ba, "expression", trecv);
          changed = 1;
        }
      /* A direct Proc call uses the yielder's yield arguments and returns
         the value fed to the suspended fiber. */
      for (int cl = 0; cl < n0; cl++) {
        if (nt_kind(nt, cl) != NK_CallNode || nt_ref(nt, cl, "receiver") != id) continue;
        const char *cnm = nt_str(nt, cl, "name");
        if (!cnm || !is_call_or_yield(cnm)) continue;
        nt_node_set_str(nt, cl, "name", "yield");
        nt_node_set_ref(nt, cl, "receiver", trecv);
        changed = 1;
      }
    }
    /* every `&y` inside this generator body */
    for (int bi = 0; bi < nba; bi++) {
      int id = ba_ids[bi];
      if (nt_kind(nt, id) != NK_CallNode) continue;
      int blk = nt_ref(nt, id, "block");
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
      int e = nt_ref(nt, blk, "expression");
      if (e < 0 || nt_kind(nt, e) != NK_LocalVariableReadNode) continue;
      const char *vn = nt_str(nt, e, "name");
      if (!vn || !sp_streq(vn, yname)) continue;
      if (!nt_subtree_contains(nt, ebody, id)) continue;
      char pnm[48];
      snprintf(pnm, sizeof pnm, "__yb_e_%s", comp_node_tag(c, id));
      int preq = nt_new_node(nt, "RequiredParameterNode");
      if (preq < 0) continue;
      nt_node_set_str(nt, preq, "name", pnm);
      int params = nt_new_node(nt, "ParametersNode");
      nt_node_set_arr(nt, params, "requireds", &preq, 1);
      int bparams = nt_new_node(nt, "BlockParametersNode");
      nt_node_set_ref(nt, bparams, "parameters", params);
      int yread = ast_lvar_read(nt, yname);
      int pread = ast_lvar_read(nt, pnm);
      int pargs = ast_args(nt, &pread, 1);
      int push = ast_call(nt, yread, "<<", pargs);
      nt_node_set_ref(nt, push, "block", -1);
      /* the push is a Fiber.yield, not an array append: its value is whatever
         the consumer feeds back, so type it boxed rather than as a container */
      nt_node_set_int(nt, push, "yielder_push", 1);
      int pbody = ast_stmts(nt, &push, 1);
      int nb = nt_new_node(nt, "BlockNode");
      if (nb < 0) continue;
      nt_node_set_ref(nt, nb, "parameters", bparams);
      nt_node_set_ref(nt, nb, "body", pbody);
      nt_node_set_ref(nt, id, "block", nb);
      comp_grow_node_arrays(c);
      for (int j = preq; j <= nb && j < nt->count; j++) c->nscope[j] = c->nscope[id];
      Scope *sc = comp_scope_of(c, id);
      if (sc) { LocalVar *lv = scope_local_intern(sc, pnm); if (lv) lv->is_block_param = 1; }
      changed = 1;
    }
  }
  free(gens); free(tp_ids); free(ba_ids);
  return changed;
}

/* `recv.slice_before(pat)` / `slice_after(pat)` where `pat` is a Proc, a
   Method or a curried one -> `recv.slice_before(&pat)`: the pattern is
   asked `pat === element`, which calls it with the element, as the block
   form calls its block. A lambda keeps its count check either way. */
int desugar_slice_callable_pattern(Compiler *c) {
  unsigned long long work = nt_work_now();
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  static const char *const names[2] = { "slice_before", "slice_after" };
  int stk[16], *cids = stk, n = 0, cap = 16;
  for (int ni = 0; ni < 2; ni++) {
    for (int id = an_calls_named_first(c, names[ni]); id >= 0; id = an_calls_named_next(id)) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, names[ni])) continue;
      int recv = nt_ref(nt, id, "receiver");
      if (recv < 0 || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) continue;
      if (n >= cap) {
        int ncap = cap * 2;
        int *nb = (int *)sp_xmalloc(sizeof(int) * (size_t)ncap);
        memcpy(nb, cids, sizeof(int) * (size_t)n);
        if (cids != stk) free(cids);
        cids = nb; cap = ncap;
      }
      cids[n++] = id;
    }
  }
  if (n > 1) qsort(cids, (size_t)n, sizeof cids[0], sp_int_cmp);
  for (int ci = 0; ci < n; ci++) {
    int id = cids[ci];
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) continue;
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    if (!nm || recv < 0 || (!sp_streq(nm, "slice_before") && !sp_streq(nm, "slice_after"))) continue;
    int args = nt_ref(nt, id, "arguments");
    int an = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an != 1 || nt_argv_has(nt, av, an, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK | NT_ARG_FORWARDING)) continue;
    TyKind pt = infer_type(c, av[0]);
    if (pt != TY_PROC && pt != TY_METHOD && pt != TY_CURRY) continue;
    TyKind rt = infer_type(c, recv);
    if (ty_is_unknown_or_void(rt) || rt == TY_NIL) continue;
    /* (a class of the program's with its own method of the name takes the
       call as written) */
    if (ty_is_object(rt) && call_target(c, id, ty_object_class(rt), nm, 0, NULL) >= 0) continue;
    int ba = nt_new_node(nt, "BlockArgumentNode");
    if (ba < 0) { if (cids != stk) free(cids); nt_work_step("desugar_slice_callable_pattern", work); return changed; }
    nt_node_set_ref(nt, ba, "expression", av[0]);
    nt_node_set_ref(nt, id, "arguments", -1);
    nt_node_set_ref(nt, id, "block", ba);
    comp_grow_node_arrays(c);
    c->nscope[ba] = c->nscope[id];
    changed = 1;
  }
  if (cids != stk) free(cids);
  nt_work_step("desugar_slice_callable_pattern", work);
  return changed;
}

/* Inline iterators can apply a Curry through the single argument they
   yield. A call that materializes its block takes the ordinary Proc
   wrapper, which retains the Curry and accepts the later call's args
   and block. */
int desugar_curry_block_arg(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  int *calls, ncalls = an_calls_with_block_arg(c, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) continue;
    int e = nt_ref(nt, blk, "expression");
    if (e < 0 || infer_type(c, e) != TY_CURRY) continue;
    int recv = nt_ref(nt, id, "receiver");
    /* The inline rewrite is permanent, so wait for the receiver's type. */
    if (recv >= 0) {
      TyKind rt = infer_type(c, recv);
      if (ty_is_unknown_or_void(rt)) continue;
    }
    if (a_call_lifts_block(c, id)) continue;
    char pnm[128];
    snprintf(pnm, sizeof pnm, "__curry_e_%s", comp_node_tag(c, id));
    int preq = nt_new_node(nt, "RequiredParameterNode");
    if (preq < 0) continue;
    nt_node_set_str(nt, preq, "name", pnm);
    int params = nt_new_node(nt, "ParametersNode");
    nt_node_set_arr(nt, params, "requireds", &preq, 1);
    int bparams = nt_new_node(nt, "BlockParametersNode");
    nt_node_set_ref(nt, bparams, "parameters", params);
    int pread = ast_lvar_read(nt, pnm);
    int cargs = ast_args(nt, &pread, 1);
    int capply = ast_call(nt, e, "[]", cargs);
    nt_node_set_ref(nt, capply, "block", -1);
    int body = ast_stmts(nt, &capply, 1);
    int bn = nt_new_node(nt, "BlockNode");
    if (bn < 0) continue;
    nt_node_set_ref(nt, bn, "parameters", bparams);
    nt_node_set_ref(nt, bn, "body", body);
    nt_node_set_ref(nt, id, "block", bn);
    comp_grow_node_arrays(c);
    for (int j = preq; j <= bn && j < nt->count; j++) c->nscope[j] = c->nscope[id];
    Scope *sc = comp_scope_of(c, id);
    if (sc) { LocalVar *lv = scope_local_intern(sc, pnm); if (lv) lv->is_block_param = 1; }
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `m(&method(:x))`: a Method passed as a block is its #to_proc, which spinel
   already synthesizes -- interposing it lets the callable reach the block slot
   instead of failing the conversion at run time (#3688). */
int desugar_method_block_arg(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  int *calls, ncalls = an_calls_with_block_arg(c, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int cid = calls[q];
    if (nt_kind(nt, cid) != NK_CallNode) continue;
    int id = nt_ref(nt, cid, "block");
    if (id < 0 || nt_kind(nt, id) != NK_BlockArgumentNode) continue;
    /* Only where the callee is a USER method that keeps a real &block: the
       builtin iterators have their own arm for a Method operand, and a local
       that merely types TY_METHOD may be a forwarded block param. */
    {
      const char *cn = nt_str(nt, cid, "name");
      if (!cn || nt_ref(nt, cid, "receiver") >= 0) continue;
      int mi = call_target(c, cid, -1, cn, CT_TOP, NULL);
      if (mi < 0) {
        Scope *sc = comp_scope_of(c, cid);
        if (sc && sc->class_id >= 0) mi = call_target(c, cid, sc->class_id, cn, 0, NULL);
      }
      if (mi < 0 || !c->scopes[mi].blk_param || !c->scopes[mi].blk_param[0]) continue;
    }
    int e = nt_ref(nt, id, "expression");
    if (e < 0 || nt_kind(nt, e) != NK_CallNode) continue;
    { const char *en = nt_str(nt, e, "name");
      if (!en || !sp_streq(en, "method")) continue; }
    if (infer_type(c, e) != TY_METHOD) continue;
    int tp = nt_new_node(nt, "CallNode");
    if (tp < 0) continue;
    nt_node_set_str(nt, tp, "name", "to_proc");
    nt_node_set_ref(nt, tp, "receiver", e);
    nt_node_set_ref(nt, tp, "arguments", -1);
    nt_node_set_ref(nt, tp, "block", -1);
    nt_node_set_ref(nt, id, "expression", tp);
    comp_grow_node_arrays(c);
    c->nscope[tp] = c->nscope[id];
    changed = 1;
  }
  free(calls);
  return changed;
}

/* Is there a method nm of the program's on Enumerable, Enumerator or Enumerator::Lazy, or a module one of them takes in? */
static int lazy_name_reopened(Compiler *c, const char *nm) {
  for (int si = an_scopes_named_first(c, nm); si >= 0; si = an_scopes_named_next(c, nm, si)) {
    int k = c->scopes[si].is_cmethod ? -1 : c->scopes[si].class_id;
    if (k < 0) continue;
    for (int o = 0; o < c->nclasses; o++) {
      const char *on = c->classes[o].name;
      if (!on || !(sp_streq(on, "Enumerable") || sp_streq(on, "Enumerator") || sp_streq(on, "Lazy") || sp_streq(on, "Enumerator_Lazy"))) continue;
      int has = o == k;
      for (int m = 0; m < c->classes[o].nincluded_mods && !has; m++) has = c->classes[o].included_mods[m] == k;
      if (has) return 1;
    }
  }
  return 0;
}
/* A call that stops at the first item it finds, on a lazy chain over a value known only at run time: no arm takes an
   Enumerator there, and the chain's to_a would run one that does not end. The stage and the `first` the pipeline fuses
   stop at the same item:
     lz.find { }  ->  lz.select { }.first
     lz.none? { } ->  lz.filter_map { }.first(1).empty?  lz.any? { } ->  !lz.filter_map { }.first(1).empty?
     lz.all? { }  ->  lz.map { }.reject { |v| v }.first(1).empty?
     lz.one? { }  ->  lz.filter_map { }.first(2).size == 1
   (map and filter_map hand a block the values of a step one by one, as the four do right after `lazy`. Past a stage they
   take one Array, as find always does, and as select and reject: lz.select, lz.reject) */
int desugar_boxed_lazy_search(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const NAMES[] = { "find", "detect", "any?", "all?", "none?", "one?", NULL };
  if (an_calls_named_first(c, "lazy") < 0) return 0;
  int changed = 0;
  int *calls, ncalls = an_calls_named_any(c, NAMES, nt->count, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || nt_ref(nt, id, "arguments") >= 0) continue;
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), src = recv >= 0 ? lazy_resolve_chain(c, recv) : -1;
    /* (a block that breaks leaves the call: a stage's cannot) */
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || vp_first_jump(nt, nt_ref(nt, blk, "body"), VJ_BREAK) >= 0) continue;
    if (src < 0 || !chain_is_lazy_valued(c, src)) continue;
    int bare = nt_name_is(nt, src, SYM_LAZY) && nt_ref(nt, src, "block") < 0;
    while (src >= 0 && !(nt_name_is(nt, src, SYM_LAZY) && nt_ref(nt, src, "block") < 0)) src = lazy_resolve_chain(c, nt_ref(nt, src, "receiver"));
    if (src < 0) continue;
    /* (an Enumerator's too: a method that answers one or something else is typed the one until its other value is) */
    TyKind st = infer_type(c, nt_ref(nt, src, "receiver"));
    if (st != TY_POLY && st != TY_ENUMERATOR) continue;
    const char *nm = nt_str(nt, id, "name");
    /* (the program's own, a method of Enumerable's by its copy for the call) */
    int copy = (int)nt_int(nt, id, "enum_copy", -1);
    if ((copy >= 0 && nt_pass_flag(nt, copy, NT_PF_ENUM_PROG_DEF)) || lazy_name_reopened(c, nm)) continue;
    int find = is_find_alias(nm), one = sp_streq(nm, "one?"), any = sp_streq(nm, "any?");
    int all = sp_streq(nm, "all?");
    int stage = an_interpose_recv_call(c, id, find || !bare ? (all ? "reject" : "select") : all ? "map" : "filter_map", -1);
    if (stage < 0) continue;
    nt_node_set_ref(nt, stage, "block", blk);
    if (bare && !find) nt_node_set_int(nt, blk, "lazy_quant", 1);   /* (binds a step's values, none too) */
    if (all && bare) {
      int base = nt->count, rj = an_interpose_recv_call(c, id, "reject", -1);
      char vn[32];
      snprintf(vn, sizeof vn, "__lzv_%d", id);
      nt_node_set_ref(nt, rj, "block", es_block1(nt, vn, ast_lvar_read(nt, vn)));
      comp_grow_node_arrays(c);
      comp_stamp_scope_from(c, base, id);
    }
    nt_node_set_ref(nt, id, "block", -1);
    if (find) nt_node_set_str(nt, id, "name", "first");
    else {
      int base = nt->count;
      an_interpose_recv_call(c, id, "first", te_args1(nt, nt_new_int(nt, one ? 2 : 1)));
      if (one || any) an_interpose_recv_call(c, id, one ? "size" : "empty?", -1);
      if (one) nt_node_set_ref(nt, id, "arguments", te_args1(nt, nt_new_int(nt, 1)));
      nt_node_set_str(nt, id, "name", one ? "==" : any ? "!" : "empty?");
      comp_grow_node_arrays(c);
      comp_stamp_scope_from(c, base, id);
    }
    changed = 1;
  }
  free(calls);
  return changed;
}
int desugar_lazy_terminal(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const TERMS[] = {
    "sum", "count", "min", "max", "minmax", "min_by", "max_by", "tally",
    "include?", "member?", "reduce", "inject", "group_by", "partition",
    "sort", "sort_by", "each_with_object", "find_index", "each_entry", NULL };
  int changed = 0;
  int n0 = nt->count;
  int *calls, ncalls = an_calls_named_any(c, TERMS, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || !chain_is_lazy_valued(c, recv)) continue;
    int wrap = an_interpose_recv_call(c, id, "to_a", -1);
    if (wrap < 0) continue;
    nt_node_set_int(nt, wrap, "made_to_a", 1);
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `*r` of an instance of a Range subclass spreads the Range's members, as
   Range#to_a gives them: the splat is made one of `r.to_a`, the Range's call
   on the instance. */
int desugar_rangesub_splat(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  if (!c->has_arysub) return 0;
  NT_FOREACH_KIND(nt, NK_SplatNode, id) {
    int e = nt_ref(nt, id, "expression");
    if (e < 0 || !comp_ty_is_rangesub(c, infer_type(c, e))) continue;
    int toa = te_call(nt, e, "to_a", -1, -1);
    if (toa < 0) continue;
    nt_node_set_ref(nt, id, "expression", toa);
    changed = 1;
  }
  return changed;
}

/* `for a, b in obj ... end` over an object of the program's whose class
   defines #each is `obj.each { |__for_N_0, __for_N_1| a = __for_N_0;
   b = __for_N_1; ... }`, as CRuby runs it: the body runs as each value is
   yielded (a `break` stops #each), and the loop's value is what #each
   answers. The block's parameters are fresh names, so the loop variables
   and the locals the body writes stay the enclosing scope's, as a `for`'s
   do. Index forms other than plain locals keep the collected walk. */
static int for_frame_stmts(const NodeTable *nt, int frame) {
  int b = nt_ref(nt, frame, nt_kind(nt, frame) == NK_ProgramNode ? "statements" : "body");
  if (b >= 0 && nt_kind(nt, b) == NK_BeginNode) b = nt_ref(nt, b, "statements");
  return b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? b : -1;
}
/* Does local write w, inside the `for` id, write a local of the for's frame?
   Its depth counts the blocks and lambdas between it and the scope that
   declares the name; a block for_each_block made is no such scope. */
static int for_writes_frame_local(const NodeTable *nt, const int *par, int id, int w) {
  int blocks = 0;
  for (int a = par[w]; a >= 0 && a != id; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_DefNode || nt_is_class_mod_def_kind(k)) return 0;
    if ((k == NK_BlockNode && !nt_int(nt, a, "for_block", 0)) || k == NK_LambdaNode) blocks++;
  }
  return nt_int(nt, w, "depth", 0) == blocks;
}

static int for_each_block(Compiler *c, int id, int coll, int cid) {
  NodeTable *nt = (NodeTable *)c->nt;
  int idx = nt_ref(nt, id, "index");
  if (idx < 0) return 0;
  int ln = 1;
  const int *lefts = &idx;
  if (nt_kind(nt, idx) == NK_MultiTargetNode) {
    if (nt_ref(nt, idx, "rest") >= 0) return 0;
    int rn = 0; nt_arr(nt, idx, "rights", &rn);
    if (rn) return 0;
    lefts = nt_arr(nt, idx, "lefts", &ln);
  }
  if (ln < 1 || ln > 8) return 0;
  int packed = nt_int(nt, id, "for_packed", 0);
  if (packed && ln != 1) return 0;
  for (int i = 0; i < ln; i++)
    if (nt_kind(nt, lefts[i]) != NK_LocalVariableTargetNode || !nt_str(nt, lefts[i], "name")) return 0;
  int stmts = nt_ref(nt, id, "statements");
  if (stmts >= 0 && nt_kind(nt, stmts) != NK_StatementsNode) return 0;
  /* (a loop the record proves runs where an undef is in force calls each all the same, which raises) */
  MethodLookup eml = { .def_class = -1 };
  if (cid >= 0 && cplan_implied_target(c, id, coll, cid, "each", 0, &eml) < 0 && eml.why != MLW_RECORD) return 0;
  const int *par = nt_parents(nt);
  int parent = par[id];
  if (parent < 0) return 0;
  /* (a `redo` of the loop re-runs the body in place, which a block handed
     to the program's #each cannot: such a loop keeps the collected walk) */
  NT_FOREACH_KIND(nt, NK_RedoNode, r) {
    int a = par[r];
    for (; a >= 0 && a != id; a = par[a]) {
      NodeKind k = nt_kind(nt, a);
      if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode || k == NK_BlockNode ||
          k == NK_LambdaNode || k == NK_DefNode || nt_is_class_mod_def_kind(k)) break;
    }
    if (a == id) return 0;
  }
  Scope *sc = comp_scope_of(c, id);
  if (!sc) return 0;
  int frame = for_frame_of(nt, par, id);
  int fstmts = frame >= 0 ? for_frame_stmts(nt, frame) : -1;
  if (fstmts < 0) return 0;
  /* The locals the loop writes are the frame's, nil until written, as for
     any local the frame declares. A block's write of a name the frame
     writes nowhere else would make it the block's own, so each such name
     is written nil where the frame starts. */
  const char *decl[64];
  int ndecl = 0;
  for (int w = 0; w < nt->count && ndecl < 64; w++) {
    if (!nt_is_lvar_write_kind(nt_kind(nt, w)) || !nt_within(par, w, id)) continue;
    const char *nm = nt_str(nt, w, "name");
    if (!nm || !for_writes_frame_local(nt, par, id, w)) continue;
    int dup = 0;
    for (int k = 0; k < ndecl && !dup; k++) dup = sp_streq(decl[k], nm);
    if (dup) continue;
    int fp = nt_kind(nt, frame) == NK_ProgramNode ? -1 : nt_ref(nt, frame, "parameters");
    int elsewhere = fp >= 0 && nt_param_binds(nt, fp, nm);
    for (int o = 0; o < nt->count && !elsewhere; o++) {
      if (o == w || !nt_is_lvar_write_kind(nt_kind(nt, o)) || c->nscope[o] != c->nscope[id] ||
          nt_within(par, o, id) || !sp_streq(nt_str(nt, o, "name"), nm)) continue;
      elsewhere = for_frame_of(nt, par, o) == frame;
    }
    if (!elsewhere) decl[ndecl++] = nm;
  }
  int n1 = nt->count;
  const char *names[8];
  int reqs[8], writes[8];
  char buf[48];
  for (int i = 0; i < ln; i++) {
    snprintf(buf, sizeof buf, "__for_%d_%d", id, i);
    reqs[i] = nt_new_node(nt, "RequiredParameterNode");
    nt_node_set_str(nt, reqs[i], "name", buf);
    names[i] = nt_str(nt, reqs[i], "name");
    int w = te_lvwrite(nt, nt_str(nt, lefts[i], "name"), te_lvread(nt, names[i]));
    nt_local_facts_from(nt, w, lefts[i]);   /* the local the `for` names */
    writes[i] = w;
  }
  int params = nt_new_node(nt, "ParametersNode");
  if (packed) {
    /* (an index desugar_for_nonlocal_index made one local, which a multiple
       assignment takes apart: it takes the values yielded together, the one
       value as itself and several as an Array, as the collected walk packs
       them) */
    int rp = nt_new_node(nt, "RestParameterNode");
    nt_node_set_str(nt, rp, "name", names[0]);
    nt_node_set_ref(nt, params, "rest", rp);
    int one = te_call(nt, te_call(nt, te_lvread(nt, names[0]), "size", -1, -1), "==",
                      te_args1(nt, nt_new_int(nt, 1)), -1);
    int first = te_call(nt, te_lvread(nt, names[0]), "[]", te_args1(nt, nt_new_int(nt, 0)), -1);
    int ifn = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", one);
    nt_node_set_ref(nt, ifn, "statements", te_stmts1(nt, first));
    int el = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, el, "statements", te_stmts1(nt, te_lvread(nt, names[0])));
    nt_node_set_ref(nt, ifn, "subsequent", el);
    nt_node_set_ref(nt, writes[0], "value", ifn);
  }
  else nt_node_set_arr(nt, params, "requireds", reqs, ln);
  int bparams = nt_new_node(nt, "BlockParametersNode");
  nt_node_set_ref(nt, bparams, "parameters", params);
  int bn = 0; const int *bb = stmts >= 0 ? nt_arr(nt, stmts, "body", &bn) : NULL;
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + ln));
  for (int i = 0; i < ln; i++) nb[i] = writes[i];
  for (int q = 0; q < bn; q++) nb[ln + q] = bb[q];
  int body = nt_new_node(nt, "StatementsNode");
  nt_node_set_arr(nt, body, "body", nb, bn + ln);
  free(nb);
  int blk = nt_new_node(nt, "BlockNode");
  nt_node_set_ref(nt, blk, "parameters", bparams);
  nt_node_set_ref(nt, blk, "body", body);
  nt_scope_locals_set(nt, blk, names, ln);
  int call = te_call(nt, coll, "each", -1, blk);
  int line = nt_int(nt, id, "node_line", 0);
  for (int n = n1; n < nt->count; n++) {
    if (!nt_int(nt, n, "node_line", 0)) nt_node_set_int(nt, n, "node_line", line);
    /* (runs where the loop stands: the each it calls is the one in force there) */
    nt_pass_flag_set(nt, n, NT_PF_NODE_IN_PLACE);
  }
  nt_node_set_int(nt, blk, "for_block", 1);
  if (ndecl) {
    int fn = 0; const int *fb = nt_arr(nt, fstmts, "body", &fn);
    int *nf = sp_xmalloc(sizeof(int) * (size_t)(fn + ndecl));
    for (int k = 0; k < ndecl; k++) {
      nf[k] = te_lvwrite(nt, decl[k], nt_new_node(nt, "NilNode"));
      nt_node_set_int(nt, nf[k], "node_line", nt_int(nt, fstmts, "node_line", line));
      nt_node_set_int(nt, nt_ref(nt, nf[k], "value"), "node_line", nt_int(nt, fstmts, "node_line", line));
    }
    for (int q = 0; q < fn; q++) nf[ndecl + q] = fb[q];
    nt_node_set_arr(nt, fstmts, "body", nf, fn + ndecl);
    free(nf);
  }
  nt_origin_set(nt, call, id, 'r', 0);   /* placed by the loop, not by the statements it is linked under */
  an_replace_child(c, parent, id, call);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, n1, id);
  for (int i = 0; i < ln; i++) {
    LocalVar *pv = scope_local_intern(sc, names[i]);
    if (pv) pv->is_block_param = 1;
  }
  return 1;
}

/* Does the program reopen Array (or Hash), t's class, with an #each? */
static int core_each_reopened(Compiler *c, TyKind t) {
  int core = ty_is_array(t) ? CORE_ARRAY : ty_is_hash(t) ? CORE_HASH : -1, k = core >= 0 ? comp_core_class(c, core) : -1;
  return k >= 0 && call_target(c, -1, k, "each", CT_METHODS, NULL) >= 0;
}
/* Has the program a class of its own that answers an each a `for` over a
   boxed value may call, by its instances or itself? */
static int for_poly_may_be_user_each(Compiler *c, int id) {
  if (core_each_reopened(c, TY_POLY_ARRAY) || core_each_reopened(c, TY_POLY_POLY_HASH)) return 1;
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ki = &c->classes[k];
    if (!ki->name || ki->is_native_class || k == c->toplevel_class) continue;
    if (call_target(c, id, k, "each", CT_CMETHOD | CT_METHODS, NULL) >= 0) return 1;   /* (the value may be the class) */
    if (comp_class_is_module(c, ki) || ki->is_struct || is_builtin_reopen(ki->name)) continue;
    if (call_target(c, id, k, "each", CT_METHODS, NULL) >= 0) return 1;
  }
  return 0;
}
/* The type of the collection a `for` walks. It is marked to be read as the Array or Hash an instance of a subclass of one
   is (ary_operand): one whose class has an #each of the program's is the instance, and the loop that each's block. */
static TyKind for_collection_type(Compiler *c, int coll) {
  NodeTable *nt = (NodeTable *)c->nt;
  TyKind rt = infer_type(c, coll);
  long long op = nt_int(nt, coll, "ary_operand", 0);
  if (!op || ty_is_object(rt)) return rt;
  nt_node_set_int(nt, coll, "ary_operand", 0);
  TyKind t = infer_uncached(c, coll);
  if (ty_is_object(t) && an_builtin_sub_each(c, ty_object_class(t))) return t;
  nt_node_set_int(nt, coll, "ary_operand", op);
  return rt;
}
/* Does a call of the program answer an Enumerator, which a boxed value may then be? */
static int program_makes_enumerator(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_CallNode, id) if (infer_type(c, id) == TY_ENUMERATOR) return 1;
  return 0;
}
int desugar_for_enumerable(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, enums = -1;
  NT_FOREACH_KIND(nt, NK_ForNode, id) {
    int coll = nt_ref(nt, id, "collection");
    if (coll < 0) continue;
    NodeKind ck = nt_kind(nt, coll);
    if (ck == NK_CallNode && nt_str(nt, coll, "name") &&
        (nt_name_is(nt, coll, SYM_U_ENUM_TO_A) ||
         sp_streq(nt_str(nt, coll, "name"), "__enum_to_a_raw"))) continue;  /* idempotent */
    TyKind rt = for_collection_type(c, coll);
    if (core_each_reopened(c, rt)) {   /* (an Array or a Hash whose #each the program reopened) */
      if (for_each_block(c, id, coll, -1)) changed = 1;
      continue;
    }
    /* (a boxed collection an instance of the program's class with an each may
       be: the loop is that each's block, whatever the value is, as CRuby's
       `for` calls each; the collected walk reads a builtin's items only, and
       all of them first, where an Enumerator may have no end) */
    if (rt == TY_POLY && enums < 0) enums = program_makes_enumerator(c);
    if (rt == TY_POLY && (enums || for_poly_may_be_user_each(c, id))) {
      if (for_each_block(c, id, coll, -1)) changed = 1;
      continue;
    }
    if (rt == TY_CLASS || rt == TY_ENUMERATOR || (rt == TY_RANGE && range_value_walks(c, id, coll))) {
      /* (a class or a module: its own each, or the NoMethodError the call raises; an Enumerator, whose steps its each
         reads one at a time; and a Range whose #each the program reopened) */
      if (for_each_block(c, id, coll, -1)) changed = 1;
      continue;
    }
    if (!ty_is_object(rt)) continue;
    int cid = ty_object_class(rt);
    if (cid < 0 || struct_walks_members(c, cid)) continue;  /* struct to_a is native */
    if (for_each_block(c, id, coll, cid)) { changed = 1; continue; }
    if (call_target(c, id, cid, "__enum_to_a", CT_METHODS, NULL) < 0) continue;
    int idxn = nt_ref(nt, id, "index");
    const char *ixt = idxn >= 0 ? nt_type(nt, idxn) : NULL;
    NodeKind ixk = nt_kind(nt, idxn);
    /* One index variable over a class whose #each yields one value at some
       sites and several at others: the packed element cannot tell `yield 2, 3`
       from `yield [2, 3]`, so the loop runs over the values as yielded and the
       variable takes the first, `x = x[0]`. */
    int stmts = nt_ref(nt, id, "statements");
    if (c->classes[cid].enum_yield_packed && ixk == NK_LocalVariableTargetNode &&
        call_target(c, id, cid, "__enum_to_a_raw", CT_METHODS, NULL) >= 0 &&
        (stmts < 0 || nt_kind(nt, stmts) == NK_StatementsNode)) {
      int n1 = nt->count;
      const char *xn = nt_str(nt, idxn, "name");
      int xr = te_lvread(nt, xn);
      nt_local_facts_from(nt, xr, idxn);   /* the loop variable read and written is the one the `for` names */
      int wr = te_lvwrite(nt, xn, te_call(nt, xr, "[]", te_args1(nt, nt_new_int(nt, 0)), -1));
      nt_local_facts_from(nt, wr, idxn);
      int bn = 0; const int *bb = stmts >= 0 ? nt_arr(nt, stmts, "body", &bn) : NULL;
      int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
      nb[0] = wr;
      for (int q = 0; q < bn; q++) nb[q + 1] = bb[q];
      if (stmts < 0) { stmts = nt_new_node(nt, "StatementsNode"); nt_node_set_ref(nt, id, "statements", stmts); }
      nt_node_set_arr(nt, stmts, "body", nb, bn + 1);
      free(nb);
      int raw = te_call(nt, coll, "__enum_to_a_raw", -1, -1);
      nt_node_set_ref(nt, id, "collection", raw);
      comp_stamp_scope_from(c, n1, id);
      changed = 1;
      continue;
    }
    int wrap = ast_call(nt, coll, "__enum_to_a", -1);
    nt_node_set_ref(nt, id, "collection", wrap);
    /* `for` binds only as many values as it has index variables, while the
       collector packs a multi-value yield into one array element. One index
       variable therefore destructures that element and keeps its first value,
       which is what a single-left MultiTarget already means. */
    if ((c->classes[cid].enum_yield_arity > 1 || c->classes[cid].enum_yield_packed) &&
        ixt && ixk != NK_MultiTargetNode &&
        !nt_int(nt, id, "for_packed", 0)) {
      int mt = nt_new_node(nt, "MultiTargetNode");
      nt_node_set_arr(nt, mt, "lefts", &idxn, 1);
      nt_node_set_ref(nt, id, "index", mt);
      comp_grow_node_arrays(c);
      c->nscope[mt] = c->nscope[id];
    }
    comp_grow_node_arrays(c);
    c->nscope[wrap] = c->nscope[id];
    changed = 1;
  }
  return changed;
}

/* each_with_index (builtins/enumerable.rb) walks the receiver's #each with
   `each do |x|`, which takes only the first of several yielded values, where
   CRuby's packs them into one element as the collector does. In the copy for
   a call on a class whose #each yields several values, the walk's block
   takes them all and packs them: `|*x|`, then `x = x.length <= 1 ? x[0] : x`. */
int desugar_ewi_pack_values(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  static const char *const calls_of[] = { "each", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "each")) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_int(nt, blk, "ewi_packed", 0)) continue;
    Scope *sc = comp_scope_of(c, id);
    if (!sc || !sc->name || strncmp(sc->name, "__enum_each_with_index__", 24) != 0) continue;
    int site = enum_copy_site(c, sc);
    if (site < 0 || site >= n0 || nt_kind(nt, site) != NK_CallNode) continue;
    int srecv = nt_ref(nt, site, "receiver"), san = 0;
    /* (the copy's body is left out until a call runs it: the call is on the copy by then, its receiver first) */
    const int *sav = srecv < 0 ? nt_call_args(nt, site, &san) : NULL;
    if (san > 0 && nt_str(nt, site, "name") && sp_streq(nt_str(nt, site, "name"), sc->name)) srecv = sav[0];
    TyKind rt = srecv >= 0 ? infer_type(c, srecv) : TY_UNKNOWN;
    if (!ty_is_object(rt)) continue;
    int cid = ty_object_class(rt);
    if (cid < 0 || cid >= c->nclasses ||
        (c->classes[cid].enum_yield_arity <= 1 && !c->classes[cid].enum_yield_packed)) continue;
    int bp = nt_ref(nt, blk, "parameters");
    int pn = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
    if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) continue;
    int nreq = 0; const int *reqs = nt_arr(nt, pn, "requireds", &nreq);
    if (nreq != 1 || nt_kind(nt, reqs[0]) != NK_RequiredParameterNode || nt_ref(nt, pn, "rest") >= 0) continue;
    const char *pnm = nt_str(nt, reqs[0], "name");
    int p0 = reqs[0];   /* (reqs is the table's array, which the parameter list below replaces) */
    int body = nt_ref(nt, blk, "body");
    if (!pnm || body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    if (bn + 1 > 64) continue;
    int n1 = nt->count;
    const char *vn = "__ewi_v";   /* the values, kept apart from the element */
    int rest = nt_new_node(nt, "RestParameterNode");
    nt_node_set_str(nt, rest, "name", vn);
    nt_node_set_arr(nt, pn, "requireds", NULL, 0);
    nt_node_set_ref(nt, pn, "rest", rest);
    int len = te_call(nt, te_lvread(nt, vn), "length", -1, -1);
    int cmp = te_call(nt, len, "<=", te_args1(nt, nt_new_int(nt, 1)), -1);
    int first = te_call(nt, te_lvread(nt, vn), "[]", te_args1(nt, nt_new_int(nt, 0)), -1);
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, te_lvread(nt, vn)));
    int iff = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, iff, "predicate", cmp);
    nt_node_set_ref(nt, iff, "statements", te_stmts1(nt, first));
    nt_node_set_ref(nt, iff, "subsequent", els);
    int nb[64];
    nb[0] = te_lvwrite(nt, pnm, iff);
    nt_local_facts_from(nt, nb[0], p0);   /* the block's parameter, written from its values */
    for (int q = 0; q < bn; q++) nb[q + 1] = bb[q];
    nt_node_set_arr(nt, body, "body", nb, bn + 1);
    nt_node_set_int(nt, blk, "ewi_packed", 1);
    comp_stamp_scope_from(c, n1, blk);
    changed = 1;
  }
  free(calls);
  return changed;
}

/* `obj.map { |x| }` on a user Enumerable whose #each yields SEVERAL values:
   CRuby hands them to the block, so a one-parameter block binds the first
   value -- while #select / #find / #sort_by answer the packed element. The
   same holds for flat_map. The collector packs every yield into one array
   element, so the map block's sole parameter takes its first value, exactly
   as a `for` index does (#3879); a lone `*a` takes the values, and a lone
   `x = d` the first or, when nothing was yielded, its default. When #each
   yields one value at some sites and several at others, the packed element
   cannot tell `yield 2, 3` from `yield [2, 3]`, so the block runs over the
   values as yielded (__enum_to_a_raw) instead. */
int desugar_multi_yield_map_param(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  static const char *const calls_of[] = { "map", "collect", "flat_map", "collect_concat", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || (!is_map_alias(nm) &&
                !sp_streq(nm, "flat_map") && !sp_streq(nm, "collect_concat"))) continue;
    int blk = nt_ref(nt, id, "block");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0) continue;
    TyKind rt = infer_type(c, recv);
    if (!ty_is_object(rt)) continue;
    int cid = ty_object_class(rt);
    if (cid < 0 || cid >= c->nclasses ||
        (c->classes[cid].enum_yield_arity <= 1 && !c->classes[cid].enum_yield_packed)) continue;
    /* a map the program defines takes what it yields, not what #each does,
       unless Enumerable's comes first in the receiver's ancestors */
    if (call_target(c, id, cid, nm, 0, NULL) >= 0 && !comp_enum_answers_first(c, id, cid, nm)) continue;
    /* the streaming map (synth_enum_stream) hands its block the values as
       #each yielded them, which the block's parameters take as written */
    if (is_map_alias(nm) && nt_kind(nt, blk) == NK_BlockNode && enum_stream_serves(c, id, cid, enum_stream_helper_names[ES_MAP])) continue;
    /* (so does flat_map's walk, enum_raw_bind, for the arguments it takes) */
    if (!is_map_alias(nm) && cid != comp_core_class(c, CORE_RANGE) && enum_walk_args_fit(nt, id, enum_walk_row(nm)) &&
        enum_stream_serves(c, id, cid, enum_walk_helper(EW_RAW))) continue;
    int packed = c->classes[cid].enum_yield_packed;
    if (packed && call_target(c, id, cid, "__enum_to_a_raw", CT_METHODS, NULL) < 0) continue;
    int bp = nt_ref(nt, blk, "parameters");
    if (bp < 0) continue;
    NodeKind bpk = nt_kind(nt, bp);
    int pn = (bpk == NK_BlockParametersNode) ? nt_ref(nt, bp, "parameters") : bp;
    if (pn < 0 || nt_kind(nt, pn) != NK_ParametersNode) continue;
    int nreq = 0; const int *reqs = nt_arr(nt, pn, "requireds", &nreq);
    int nopt = 0; const int *opts = nt_arr(nt, pn, "optionals", &nopt);
    int npost = 0; nt_arr(nt, pn, "posts", &npost);
    int nkw = 0; nt_arr(nt, pn, "keywords", &nkw);
    int rest = nt_ref(nt, pn, "rest");
    if (npost || nkw || nt_ref(nt, pn, "keyword_rest") >= 0 || nt_ref(nt, pn, "block") >= 0) continue;
    /* the lone parameter: several take the packed element apart as an
       Array's map does already */
    int p0 = -1;
    if (nreq == 1 && !nopt && rest < 0 && nt_kind(nt, reqs[0]) == NK_RequiredParameterNode) p0 = reqs[0];
    else if (!nreq && nopt == 1 && rest < 0 && nt_kind(nt, opts[0]) == NK_OptionalParameterNode) p0 = opts[0];
    else if (!nreq && !nopt && rest >= 0 && nt_kind(nt, rest) == NK_RestParameterNode) p0 = rest;
    if (p0 < 0) continue;
    const char *pnm = nt_str(nt, p0, "name");
    int body = nt_ref(nt, blk, "body");
    if (!pnm || body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    /* idempotent: the rewritten body starts with the very assignment below */
    if (bn > 0 && nt_kind(nt, bb[0]) == NK_LocalVariableWriteNode && nt_int(nt, bb[0], "map_first", 0)) continue;
    if (bn + 1 > 64) continue;
    int n1 = nt->count;
    /* `x = x[0]`, `a = a[0]`, or `x = x.empty? ? d : x[0]` */
    int pr0 = te_lvread(nt, pnm);
    nt_local_facts_from(nt, pr0, p0);
    int val = te_call(nt, pr0, "[]", te_args1(nt, nt_new_int(nt, 0)), -1);
    if (nt_kind(nt, p0) == NK_OptionalParameterNode) {
      int dflt = nt_ref(nt, p0, "value");
      if (dflt < 0) continue;
      int els = nt_new_node(nt, "ElseNode");
      nt_node_set_ref(nt, els, "statements", te_stmts1(nt, val));
      int iff = nt_new_node(nt, "IfNode");
      int pr1 = te_lvread(nt, pnm);
      nt_local_facts_from(nt, pr1, p0);
      nt_node_set_ref(nt, iff, "predicate", te_call(nt, pr1, "empty?", -1, -1));
      nt_node_set_ref(nt, iff, "statements", te_stmts1(nt, dflt));
      nt_node_set_ref(nt, iff, "subsequent", els);
      val = iff;
      /* the element is always there: the default moves into the body */
      int req = nt_new_node(nt, "RequiredParameterNode");
      nt_node_set_str(nt, req, "name", pnm);
      nt_local_facts_from(nt, req, p0);
      nt_node_set_arr(nt, pn, "requireds", &req, 1);
      nt_node_set_arr(nt, pn, "optionals", NULL, 0);
    }
    int wr = nt_new_node(nt, "LocalVariableWriteNode");
    nt_node_set_str(nt, wr, "name", pnm);
    nt_local_facts_from(nt, wr, p0);
    nt_node_set_ref(nt, wr, "value", val);
    nt_node_set_int(nt, wr, "map_first", 1);
    { int nb[64];
      nb[0] = wr;
      for (int q = 0; q < bn; q++) nb[q + 1] = bb[q];
      nt_node_set_arr(nt, body, "body", nb, bn + 1); }
    if (packed) {
      int raw = te_call(nt, recv, "__enum_to_a_raw", -1, -1);
      nt_node_set_ref(nt, id, "receiver", raw);
    }
    comp_stamp_scope_from(c, n1, blk);
    if (packed) c->nscope[nt_ref(nt, id, "receiver")] = c->nscope[id];
    changed = 1;
  }
  free(calls);
  return changed;
}

/* What the search reads: the compiler, and the class of the method's `self`
   (-1 where there is none). A call whose type is that class answers the
   receiver, as `self` does, and is no value of the block form. */
typedef struct { Compiler *c; int cls; } TeCtx;
static int te_tail_is_value(const TeCtx *x, int n);
/* Does a def's body answer a VALUE on some path -- a local or ivar read, a
   literal, an assignment -- as the last expression or through a `return`?
   The `each`-like idiom answers self, nil or an iterator call, whose value
   nobody keeps; index_by answers the Hash it built. The tail is read through
   the iterator (every shape: if, unless, case, case/in, begin, the rescue
   modifier, `||` and `&&`, parentheses and a `return`'s value); a `return`
   that hands out several values is judged by its first. A return before the
   tail is not a value position: te_block_return_value scans those. */
static int te_value_leaf(const TeCtx *x, int n) {
  const NodeTable *nt = x->c->nt;
  switch (nt_kind(nt, n)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode:
    case NK_HashNode: case NK_ArrayNode: case NK_StringNode: case NK_InterpolatedStringNode:
    case NK_IntegerNode: case NK_FloatNode:
    case NK_SymbolNode: case NK_TrueNode: case NK_FalseNode:
      return 1;
    /* a call answers its value -- `@a.select { |x| yield x }` an Array --
       unless it is an each-like iteration, whose value (the receiver)
       nobody keeps */
    case NK_CallNode: {
      const char *cn = nt_str(nt, n, "name");
      if (!cn) return 0;
      if (strncmp(cn, "each", 4) == 0 || sp_streq(cn, "times") || sp_streq(cn, "upto") ||
          sp_streq(cn, "downto") || sp_streq(cn, "step") || sp_streq(cn, "loop")) return 0;
      /* nor is the guard's own Enumerator a value of the block form */
      if (sp_streq(cn, "to_enum") || sp_streq(cn, "enum_for") || strncmp(cn, "__to_enum#", 10) == 0 || strncmp(cn, "__to_win_enum#", 14) == 0)
        return 0;
      /* `return self.dup`, `return clone`: the receiver's class is the each-like idiom's self */
      if (x->cls >= 0 && infer_type(x->c, n) == ty_object(x->cls)) return 0;
      return 1;
    }
    default: return 0;
  }
}
/* One value position of the tail. A walk that gave up, which a tree cannot
   cause, is a value: the method is left unpinned. */
static int te_tail_leaf(const VpLeaf *leaf, void *ud) {
  const TeCtx *x = ud;
  const NodeTable *nt = x->c->nt;
  if (leaf->kind == VPK_GAVE_UP) return 1;
  if (leaf->kind == VPK_JUMP && nt_kind(nt, leaf->node) == NK_ReturnNode) {
    int ac; const int *av = nt_call_args(nt, leaf->node, &ac);
    return ac > 0 && te_tail_is_value(x, av[0]);
  }
  return leaf->kind == VPK_EXPR && te_value_leaf(x, leaf->node);
}
static int te_tail_is_value(const TeCtx *x, int n) {
  if (n < 0) return 0;
  return for_each_value_position(x->c->nt, n, VP_FOLLOW_RETURN | VP_AND_LEFT | VPS_ALL, te_tail_leaf, (void *)x);
}

/* Is `call` the value of a `return` guarded by block_given? alone at the top
   level of `body`: `return to_enum(:m) unless block_given?` or `if
   !block_given?`? Only then does every blockless call answer the Enumerator.
   A guard that also tests an argument (`if mapping.nil? && !block_given?`,
   activesupport's transform_keys) lets a blockless call with the argument
   run on to the body, so both values come back. */
static int te_pure_block_guard_return(const NodeTable *nt, int body, int call) {
  int n = 0; const int *b = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    NodeKind gk = nt_kind(nt, b[k]);
    if (!nt_is_cond_kind(gk)) continue;
    if (nt_ref(nt, b[k], "subsequent") >= 0) continue;
    int stm = nt_ref(nt, b[k], "statements");
    int sn = 0; const int *sb = stm >= 0 ? nt_arr(nt, stm, "body", &sn) : NULL;
    int hit = 0;
    for (int j = 0; j < sn && !hit; j++) {
      if (nt_kind(nt, sb[j]) != NK_ReturnNode) continue;
      int rc; const int *rv = nt_call_args(nt, sb[j], &rc);
      hit = rc == 1 && rv[0] == call;
    }
    if (!hit) continue;
    int bg = nt_ref(nt, b[k], "predicate");
    if (gk == NK_IfNode) {
      if (bg < 0 || nt_kind(nt, bg) != NK_CallNode || !nt_name_is(nt, bg, SYM_NOT_OP)) return 0;
      bg = nt_ref(nt, bg, "receiver");
    }
    return bg >= 0 && nt_kind(nt, bg) == NK_CallNode && nt_ref(nt, bg, "receiver") < 0 &&
           nt_name_is(nt, bg, SYM_BLOCK_GIVEN_P);
  }
  return 0;
}

/* Are the parameters of block `blk` none, or plain requireds alone? */
static int se_plain_block_params(const NodeTable *nt, int blk) {
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 1;
  if (nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  int pp = nt_ref(nt, bp, "parameters");
  if (pp < 0) return 1;
  static const char *const arrs[] = { "optionals", "posts", "keywords", NULL };
  for (int a = 0; arrs[a]; a++) { int n = 0; nt_arr(nt, pp, arrs[a], &n); if (n) return 0; }
  return nt_ref(nt, pp, "rest") < 0 && nt_ref(nt, pp, "keyword_rest") < 0 && nt_ref(nt, pp, "block") < 0;
}

/* `str.to_enum(:scan, re).map { |m| ... }`, and `.each { }`: the Enumerator
   runs scan, which sets $~ for each match its block sees (`Regexp.last_match`
   reads it). The blockless scan answers the matches with $~ left at the last
   one, so the consumer's block becomes the block of the scan itself:
     .each { body }  ->  str.scan(re) { body }
     .map { body }   ->  (__sm_N = []; str.scan(re) { __sm_N << begin body end }; __sm_N)
   Only for a block of plain parameters. The each form keeps its next and
   break: the scan stands where the each stood, so a next ends the same
   step and a break answers the same call. A redo stays out, as scan's own
   block refuses it; the map form takes none of them (a `next v` would push
   nothing). 1 when rewritten. */
static int desugar_scan_enum_consumer(Compiler *c, int te) {
  NodeTable *nt = (NodeTable *)c->nt;
  int par = -1;
  for (int p = 0; p < nt->count && par < 0; p++)
    if (nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == te) par = p;
  const char *pn = par >= 0 ? nt_str(nt, par, "name") : NULL;
  int is_map = pn && (is_map_alias(pn));
  if (!pn || (!is_map && !sp_streq(pn, "each"))) return 0;
  int pa = 0; if (nt_ref(nt, par, "arguments") >= 0) nt_call_args(nt, par, &pa);
  int blk = nt_ref(nt, par, "block");
  if (pa || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !se_plain_block_params(nt, blk)) return 0;
  int body = nt_ref(nt, blk, "body");
  if (vp_first_jump(nt, body, is_map ? VJ_LOOP : VJ_REDO) >= 0) return 0;
  int recv = nt_ref(nt, te, "receiver");
  int ac = 0; const int *av = nt_call_args(nt, te, &ac);
  if (recv < 0 || ac != 2) return 0;
  int re = av[1];
  int base = nt->count;
  int inner = body >= 0 ? body : blk;
  int sargs = te_args1(nt, re);
  if (!is_map) {
    nt_node_set_ref(nt, par, "receiver", recv);
    nt_node_set_str(nt, par, "name", "scan");
    nt_node_set_ref(nt, par, "arguments", sargs);
  }
  else {
    char an[48]; snprintf(an, sizeof an, "__sm_%s", comp_node_tag(c, par));
    int empty = nt_new_node(nt, "ArrayNode");
    int w = te_lvwrite(nt, an, empty);
    int beg = nt_new_node(nt, "BeginNode");
    if (body >= 0) nt_node_set_ref(nt, beg, "statements", body);
    int push = te_call(nt, te_lvread(nt, an), "<<", te_args1(nt, beg), -1);
    int pbody = te_stmts1(nt, push);
    int inner_n0 = beg;   /* the nodes from here to pbody sit in the block */
    nt_node_set_ref(nt, blk, "body", pbody);
    int scan = te_call(nt, recv, "scan", sargs, blk);
    int seq[3] = { w, scan, te_lvread(nt, an) };
    int stmts = ast_stmts(nt, seq, 3);
    nt_node_reset(nt, par, "ParenthesesNode");
    nt_node_set_ref(nt, par, "body", stmts);
    comp_grow_node_arrays(c);
    for (int j = base; j < nt->count; j++)
      c->nscope[j] = j >= inner_n0 && j <= pbody ? c->nscope[inner] : c->nscope[par];
    scope_local_intern(comp_scope_of(c, par), an);
  }
  nt_node_reset(nt, te, "NilNode");
  comp_grow_node_arrays(c);
  for (int j = base; j < nt->count && !is_map; j++) c->nscope[j] = c->nscope[par];
  return 1;
}

/* A `return v` anywhere in the method's own scope but the tail -- a guard
   before the last statement (`return @cache if @cache`), one in a block
   (`@a.each { |x| return x if yield(x) > 1 }`) -- leaves the method with a
   value the tail does not show: the block form answers it as much as a value
   tail does. Every return of the scope is judged by its first value, so a
   guard that only writes (`@count = 0 if @reset`) is no value. */
static int te_block_return_value(const TeCtx *x, int si) {
  Compiler *c = x->c;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_ReturnNode, rid) {
    if (c->nscope[rid] != si || return_in_lambda(c, rid)) continue;
    int ac; const int *av = nt_call_args(nt, rid, &ac);
    if (ac > 0 && te_tail_is_value(x, av[0])) return 1;
  }
  return 0;
}

/* Rewrite `recv.to_enum(:m, *a)` / `enum_for(:m, *a)` into a real Enumerator,
   dispatched on the receiver kind (needs the receiver type, so it runs in the
   fixpoint). A user-class receiver whose class defines a yielding `m` becomes
   `recv.__to_enum#m` (the synthesized generator helper); a builtin receiver
   becomes the plain blockless `recv.m(*a)`, which already lowers to a
   materialized Enumerator. Un-resolved or unsupported receivers are left
   untouched -- a leftover to_enum/enum_for is loudly rejected downstream (no
   silent-wrong). Returns 1 if anything changed. */
/* The `return` that hands out the guard's `call`, or -1. */
static int guard_return_of(const NodeTable *nt, int call) {
  NT_FOREACH_KIND(nt, NK_ReturnNode, rid) {
    int ac; const int *av = nt_call_args(nt, rid, &ac);
    if (ac == 1 && av[0] == call) return rid;
  }
  return -1;
}
/* Is method mi one a to_enum call may run? One whose super would be Kernel's keeps the call Kernel's: no such super is
   compiled. */
static int te_own_runs(Compiler *c, int mi) { return mi >= 0 && !nt_int(c->nt, c->scopes[mi].def_node, "te_super", 0); }
/* Does class k of the program answer a boxed value's to_enum or enum_for (nm) by a method of its own? */
static int te_own_class(Compiler *c, int id, int k, const char *nm) {
  const ClassInfo *ci = &c->classes[k];
  int reopen = is_builtin_reopen(ci->name);
  if (comp_class_is_module(c, ci) || !(reopen || ci->instantiated || ci->ctor_reachable) || is_object_base_name(ci->name)) return 0;
  return te_own_runs(c, call_target(c, id, k, nm, reopen ? CT_OWN : CT_METHODS, NULL)) && poly_recv_may_be(c, id, k);
}
/* Undo desugar_to_enum_size_blocks on call id when the receiver's own
   to_enum or enum_for answers it: restore the wrapped block from the
   appended lambda argument back onto id and neutralize the wrapper call. */
static int te_restore_size_block(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int szb = te_size_block(nt, id);
  if (szb < 0 || nt_kind(nt, szb) != NK_CallNode) return 0;
  int blk = nt_ref(nt, szb, "block");
  if (blk < 0) return 0;
  int ac = 0; const int *av0 = nt_call_args(nt, id, &ac);
  if (ac < 2 || av0[ac - 1] != szb) return 0;
  int args = nt_ref(nt, id, "arguments");
  if (args >= 0) {
    int *av = sp_xmalloc(sizeof(int) * (size_t)(ac - 1));
    /* (the name the program did not write goes too) */
    int keep = nt_int(nt, id, "te_each_made", 0) ? 0 : ac - 1;
    for (int j = 0; j < keep; j++) av[j] = av0[j];
    nt_node_set_arr(nt, args, "arguments", av, keep);
    free(av);
  }
  nt_node_set_ref(nt, szb, "block", -1);
  nt_node_set_type(nt, szb, "NilNode");
  nt_node_set_ref(nt, id, "block", blk);
  nt_node_set_int(nt, id, "te_size", 0);
  return 1;
}
/* `x.to_enum(:m)` on a value whose class the run gives, where some class it can be has a to_enum of its own:

     (__tenumr = x; __tenumr.instance_of?(K1) || ... ? __tenumr.to_enum(:m) : __tenumr.to_enum(:m))

   The first call is the class's, and the second, marked, Kernel's. 1 if split. */
static int te_own_split(Compiler *c, int id, const char *nm) {
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, cond = -1;
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), args = nt_ref(nt, id, "arguments");
  int is_sz = nt_int(nt, id, "te_size", 0);
  char rn[64]; snprintf(rn, sizeof rn, "__tenumr_%s", comp_node_tag(c, id));
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].name || !te_own_class(c, id, k, nm)) continue;
    /* (an object with a def of its own is an instance of its class to instance_of?, and is_a? of its own) */
    const char *tm = is_builtin_reopen(c->classes[k].name) || c->classes[k].is_singleton_of ? "is_a?" : "instance_of?";
    int test = te_call(nt, te_lvread(nt, rn), tm, te_args1(nt, te_class_test(nt, c->classes[k].name)), -1);
    nt_mark_builtin_call(nt, test);
    cond = cond < 0 ? test : disp_choose(nt, cond, nt_new_node(nt, "TrueNode"), test);
  }
  if (cond < 0) return 0;
  char name[16]; snprintf(name, sizeof name, "%s", nm);
  int own = te_call(nt, te_lvread(nt, rn), name, args >= 0 ? nt_clone_subtree(nt, args) : -1, blk >= 0 ? nt_clone_subtree(nt, blk) : -1);
  int kernel = te_call(nt, te_lvread(nt, rn), name, args, blk);
  nt_node_set_int(nt, own, "te_own_arm", 1);
  nt_node_set_int(nt, kernel, "te_own_arm", 2);
  if (is_sz) {
    nt_node_set_int(nt, own, "te_size", 1);
    nt_node_set_int(nt, kernel, "te_size", 1);
    nt_node_set_int(nt, own, "te_each_made", nt_int(nt, id, "te_each_made", 0));
    nt_node_set_int(nt, id, "te_size", 0);
  }
  if (nt_safe_nav(nt, id)) nt_set_safe_nav(nt, kernel, 1);
  nt_set_safe_nav(nt, id, 0);
  int stmts[2] = { te_lvwrite(nt, rn, recv), disp_choose(nt, cond, own, kernel) };
  for (int j = base; j < nt->count; j++)
    if ((nt_kind(nt, j) == NK_LocalVariableReadNode || nt_kind(nt, j) == NK_LocalVariableWriteNode) &&
        strncmp(nt_str(nt, j, "name"), "__tenumr", 8) == 0) nt_node_set_int(nt, j, "depth", 0);
  nt_node_set_type(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", ast_stmts(nt, stmts, 2));
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_ref(nt, id, "block", -1);
  comp_stamp_nodes_from(c, base, id);
  if (is_sz) te_restore_size_block(c, own);
  Scope *es = comp_scope_of(c, id);
  if (es) scope_local_intern(es, rn);
  return 1;
}
/* Does a to_enum or enum_for of the program's own answer call id, on a receiver of type rt? 2 where it was split in two
   calls, one of them Kernel's. */
static int te_own_answers(Compiler *c, int id, TyKind rt) {
  if (nt_int(c->nt, id, "te_own_arm", 0) == 1) return 1;
  if (!nt_int(c->nt, id, "te_written", 0)) return 0;
  const char *nm = nt_str(c->nt, id, "name");
  if (te_own_runs(c, cplan_root_method(c, id, "Object", nm, NULL))) return 1;
  int recv = nt_ref(c->nt, id, "receiver");
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, recv))) {
    int ck = const_node_class_index(c, recv);
    if (ck >= 0 && te_own_runs(c, call_target(c, id, ck, nm, CT_CMETHOD | CT_METHODS, NULL))) return 1;
  }
  if (recv < 0 || nt_kind(c->nt, recv) == NK_SelfNode) {
    Scope *es = comp_scope_of(c, id);
    if (es && es->class_id >= 0 && es->is_cmethod &&
        te_own_runs(c, call_target(c, id, es->class_id, nm, CT_CMETHOD | CT_METHODS, NULL)))
      return 1;
    if (es && es->class_id < 0 && !es->is_cmethod &&
        te_own_runs(c, call_target(c, id, -1, nm, CT_TOP, NULL)))
      return 1;
  }
  if (rt == TY_CLASS) {
    for (int ck = 0; ck < c->nclasses; ck++)
      if (te_own_runs(c, call_target(c, id, ck, nm, CT_CMETHOD | CT_METHODS, NULL))) return 1;
  }
  if (rt == TY_POLY) return te_own_split(c, id, nm) ? 2 : 0;
  int k = ty_is_object(rt) ? ty_object_class(rt) : core_of_type(rt) >= 0 ? comp_core_class(c, core_of_type(rt)) : -1;
  return k >= 0 && te_own_runs(c, call_target(c, id, k, nm, CT_METHODS, NULL));
}
/* Call id, a builtin's own walk that `to_enum(:m) { size }` became, and szb its size block as a lambda ->
   `__enum_sized(<id>, szb)`. Under `&.` the block is dropped. */
static void te_size_wrap(Compiler *c, int id, int szb) {
  NodeTable *nt = (NodeTable *)c->nt;
  nt_node_set_int(nt, id, "te_size", 0);
  if (nt_safe_nav(nt, id)) return;
  int walk = nt_new_node(nt, "CallNode");
  nt_node_set_str(nt, walk, "name", nt_str(nt, id, "name"));
  nt_node_set_ref(nt, walk, "receiver", nt_ref(nt, id, "receiver"));
  nt_node_set_ref(nt, walk, "arguments", nt_ref(nt, id, "arguments"));
  nt_node_set_int(nt, walk, "node_line", nt_int(nt, id, "node_line", 0));
  int av[2] = { walk, szb }, args = ast_args(nt, av, 2);
  nt_node_set_str(nt, id, "name", "__enum_sized");
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", args);
  nt_mark_builtin_call(nt, id);
  comp_grow_node_arrays(c);
  c->nscope[walk] = c->nscope[args] = c->nscope[id];
}
int desugar_to_enum(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int n0 = nt->count;
  static const char *const calls_of[] = { "to_enum", "enum_for", NULL };
  int *calls, ncalls = an_calls_named_any(c, calls_of, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q];
    char m[128]; int extra = 0, has_block = 0;
    if (!to_enum_target(c, id, m, sizeof m, &extra, &has_block)) continue;
    /* A size block -- `to_enum(:m) { size }`, the blockless-branch idiom of
       activesupport's index_by / index_with / Array#extract! -- names what
       Enumerator#size returns. On self it is the lambda argument
       desugar_to_enum_size_blocks made it, which goes on to the helper
       `__to_sized_enum#m`, which builds Enumerator.new(lambda). A builtin's own
       walk takes it from te_size_wrap. Elsewhere it is
       dropped once the call is rewritten below (left on the builtin form it
       would run as the iteration's block). A call the rewrite leaves is
       refused downstream as before. */
    int szb = te_size_block(nt, id);
    int recv = nt_ref(nt, id, "receiver");
    Scope *es = comp_scope_of(c, id);
    /* receiver type: an explicit receiver's inferred type, else the enclosing
       self (implicit-self `enum_for(:m)` inside an instance method). */
    TyKind rt;
    if (recv >= 0) rt = infer_type(c, recv);
    else rt = (es && es->class_id >= 0 && !es->is_cmethod) ? ty_object(es->class_id) : TY_UNKNOWN;
    int own = te_own_answers(c, id, rt);
    if (own == 2) changed = 1;
    if (own == 1 && szb >= 0 && te_restore_size_block(c, id)) changed = 1;
    if (own) continue;
    int self_recv = recv < 0 ||
                    (nt_kind(nt, recv) == NK_SelfNode);
    /* self is main in a top-level method or the program body: m and its
       generator are top-level methods */
    int toplevel = self_recv && es->class_id < 0 && !es->is_cmethod;
    /* A boxed receiver -- an Array, or an object whose class iterates by a
       yielding each (Rack::Lint's `@body.enum_for.to_a`) -- dispatches to
       the generator helper the classes that have one carry, and the
       dispatch's default arm builds the builtin's Enumerator; with no such
       class, __poly_enum_for is that arm alone (emit_poly_enum_for). */
    if (rt == TY_POLY && recv >= 0 && !self_recv && extra == 0 && sp_streq(m, "each")) {
      int any_helper = 0;
      for (int k = 0; k < c->nclasses && !any_helper; k++)
        if (call_target(c, id, k, "__to_enum#each", CT_OWN, NULL) >= 0) any_helper = 1;
      nt_node_set_str(nt, id, "name", any_helper ? "__to_enum#each" : "__poly_enum_for");
      int empty = ast_args(nt, NULL, 0);
      nt_node_set_ref(nt, id, "arguments", empty);
      if (has_block) nt_node_set_ref(nt, id, "block", -1);
      comp_grow_node_arrays(c);
      c->nscope[empty] = c->nscope[id];
      if (szb >= 0) te_size_wrap(c, id, szb);
      changed = 1;
      continue;
    }
    /* self in a reopened builtin (Array#extract!'s `to_enum(:extract!)`) is
       boxed, but the helper is the reopening's own, as for a program class */
    int reopen_ci = -1;
    if (self_recv && !ty_is_object(rt) && es && es->class_id >= 0 && !es->is_cmethod &&
        is_builtin_reopen(c->classes[es->class_id].name))
      reopen_ci = es->class_id;
    /* ...and in the copy of a program's Integer method that call sites take
       (`__int_m__N(__self, ...)`, desugar_builtin_scalar_defs), whose self
       is the __self parameter: the helper is the Integer reopening's, when
       the reopening defines one (`to_enum(:times)` calls the builtin) */
    if (reopen_ci < 0 && recv >= 0 && nt_kind(nt, recv) == NK_LocalVariableReadNode &&
        nt_name_is(nt, recv, SYM_U_SELF) && es && es->class_id < 0 && es->name &&
        strncmp(es->name, "__int_", 6) == 0) {
      int ic = comp_core_class(c, CORE_INTEGER);
      char ihname[160]; snprintf(ihname, sizeof ihname, szb >= 0 ? "__to_sized_enum#%s" : "__to_enum#%s", m);
      if (ic >= 0 && call_target(c, id, ic, ihname, CT_METHODS, NULL) >= 0) reopen_ci = ic;
    }
    /* an explicit builtin receiver whose class the program reopens with a
       yielding m of the name (`[1, 2].to_enum(:pick!)` over an Array#pick!):
       the helper is the reopening's own, as for self there */
    if (reopen_ci < 0 && recv >= 0 && !self_recv && !ty_is_object(rt) && rt != TY_POLY) {
      int ck = core_of_type(rt);
      int ic = ck >= 0 ? comp_core_class(c, ck) : -1;
      char ihname[160]; snprintf(ihname, sizeof ihname, szb >= 0 ? "__to_sized_enum#%s" : "__to_enum#%s", m);
      if (ic >= 0 && is_builtin_reopen(c->classes[ic].name) && call_target(c, id, ic, ihname, CT_METHODS, NULL) >= 0)
        reopen_ci = ic;
    }
    if (ty_is_object(rt) || toplevel || reopen_ci >= 0) {
      char hname[160]; snprintf(hname, sizeof hname, szb >= 0 ? "__to_sized_enum#%s" : "__to_enum#%s", m);
      int helper = toplevel ? call_target(c, id, -1, hname, CT_TOP, NULL)
                 : call_target(c, id, reopen_ci >= 0 ? reopen_ci : ty_object_class(rt), hname, CT_METHODS, NULL);
      if (helper < 0) continue;  /* no yielding m: leave */
      /* arguments reach m through the helper, which takes m's required
         parameters when m takes only those (synth_to_enum_generators) */
      {
        int nreq = 0;
        te_required_only_params(nt, c->scopes[helper].def_node, &nreq);
        /* as many arguments as m's required parameters, none when m takes
           other kinds (the helper then takes none, as before); a splat, a
           keyword hash or a block argument has no count of its own */
        if (nreq != extra) continue;
        int eac = 0; const int *eav = nt_call_args(nt, id, &eac);
        int plain = 1;
        for (int j = 1; j < eac && plain; j++) {
          NodeKind jk = nt_kind(nt, eav[j]);
          plain = !nt_is_nonpos_arg_kind(jk);
        }
        if (!plain) continue;
      }
      /* `return enum_for(:m) unless block_given?` inside method m: a blockless
         call to m returns the Enumerator (with a block m runs the body and its
         return is ignored). Pin m's return type so the blockless call site does
         not inherit the polluted union of the enumerator and the yield path --
         for an `each`-like m, whose block form answers self or nothing. A
         method whose block form answers a VALUE (activesupport's index_by
         builds a Hash) is left to the union: pinned, it returned that value
         through an Enumerator-typed C signature, a type error; widened, a
         blockless call site reads a boxed Enumerator its consumers dispatch
         on. */
      TeCtx tx = { c, es && es->class_id >= 0 && !es->is_cmethod ? es->class_id : -1 };
      int value_form = es && es->body >= 0 &&
                       (te_tail_is_value(&tx, es->body) || te_block_return_value(&tx, (int)(es - c->scopes)));
      /* not in a reopened builtin, whose self tail is the boxed receiver:
         the blockless call already reads the Enumerator (ret_noblock) */
      if (self_recv && es && es->name && sp_streq(es->name, m) && !value_form && reopen_ci < 0 &&
          es->yields && es->ret != TY_ENUMERATOR && te_pure_block_guard_return(nt, es->body, id) &&
          !return_before(c, (int)(es - c->scopes), guard_return_of(nt, id))) {
        scope_set_ret(es, TY_ENUMERATOR);
        es->ret_specialized = 1;
        changed = 1;
        /* The pin is the blockless call's value. A call with a block runs
           the body and answers what it answers, as in CRuby (a `self` tail
           the receiver, an iteration's tail its receiver, a `return self`
           in a block the receiver): method_call_ret reads the values of the
           body other than the guard's. */
        scope_set_ret_pin_guard(es, id);
      }
      nt_node_set_str(nt, id, "name", hname);
      int empty = nt_new_node(nt, "ArgumentsNode");
      { /* the method symbol goes; the arguments after it stay, for the
           helper, the size lambda last */
        int ac2 = 0; const int *av2 = nt_call_args(nt, id, &ac2);
        nt_node_set_arr(nt, empty, "arguments", ac2 > 1 ? av2 + 1 : NULL, ac2 > 1 ? ac2 - 1 : 0); }
      nt_node_set_ref(nt, id, "arguments", empty);
      if (has_block) nt_node_set_ref(nt, id, "block", -1);
      if (szb >= 0) nt_node_set_int(nt, id, "te_size", 0);
      comp_grow_node_arrays(c);
      c->nscope[empty] = c->nscope[id];
      changed = 1;
      continue;
    }

    if (recv >= 0 && sp_streq(m, "scan") &&
        (rt == TY_STRING || rt == TY_POLY) &&
        desugar_scan_enum_consumer(c, id)) {
      changed = 1;
      continue;
    }
    /* Builtin receiver: retarget to the blockless iterator (drops the leading
       method symbol, keeps any trailing args). */
    /* an empty Array literal is untyped until a push */
    int ary = ty_is_array(rt) || (recv >= 0 && nt_kind(nt, recv) == NK_ArrayNode);
    int is_builtin = ary || ty_is_hash(rt) || rt == TY_STRING ||
                     rt == TY_RANGE || rt == TY_INT;
    /* A boxed receiver (an Array read out of a container) takes the same
       blockless form, which its own arms answer an Enumerator for, unless
       the program defines the method itself. Left alone, `h[:k].to_enum`
       typed nothing and its `.each { }` raised NoMethodError. */
    /* (a class of the program with its own enum_for that nothing constructs, nor any class under it, answers no
       boxed value: an_live_user_defines_or_reads) */
    if (rt == TY_POLY && !an_user_defines_or_reads(c, m)) {
      const char *tn = nt_str(nt, id, "name");
      int made = nt_int(nt, id, "te_own_arm", 0) != 2 && program_makes_method(nt, n0, tn);
      if (made && an_user_defines_or_reads(c, tn) && !an_live_user_defines_or_reads(c, tn)) made = 0;
      if (!made) is_builtin = 1;
    }
    /* map and the selecting calls, on the receivers whose blockless form
       returns an Enumerator for them (poly_blockless_enum_name) */
    int blockless_enum = extra == 0 && poly_blockless_enum_name(m) &&
                         (ary || ty_is_hash(rt) || rt == TY_RANGE || rt == TY_POLY);
    if (is_builtin && recv >= 0 && (to_enum_builtin_method(m) || blockless_enum || to_enum_builtin_of(rt, ary, m, extra))) {
      int ac; const int *av = nt_call_args(nt, id, &ac);
      if (szb >= 0) ac--;   /* (the size lambda: no argument of m's) */
      int *rest = NULL;
      if (ac > 1) {
        rest = sp_xmalloc(sizeof(int) * (size_t)(ac - 1));
        for (int j = 1; j < ac; j++) rest[j - 1] = av[j];   /* snapshot before realloc */
      }
      nt_node_set_str(nt, id, "name", m);
      int newargs = ast_args(nt, rest, ac > 1 ? ac - 1 : 0);
      nt_node_set_ref(nt, id, "arguments", newargs);
      if (has_block) nt_node_set_ref(nt, id, "block", -1);
      comp_grow_node_arrays(c);
      c->nscope[newargs] = c->nscope[id];
      if (szb >= 0) te_size_wrap(c, id, szb);
      free(rest);
      changed = 1;
      continue;
    }
    /* else: unresolved/unsupported receiver -- leave for a later iteration or a
       downstream loud reject. */
  }
  free(calls);
  return changed;
}
