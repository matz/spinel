/* analyze_desugar_reopen.c -- builtin class_eval/module_eval reopenings,
   singleton-class body desugaring, guarded mixins, and visibility-word
   desugaring, split out of analyze_desugar.c. */
#include "analyze_desugar_reopen.h"
#include "builtin_names.h"
#include "sp_buf.h"
#include "sp_strtab.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- a builtin class or module reopened by a block or a definer call ----
   A top-level `Enumerable.module_eval do ... end` (class_eval, class_exec,
   module_exec) on a builtin class or module (Comparable, Enumerable,
   Kernel, Math; String, Integer, ...) whose block takes no parameters,
   reads no local from outside it and holds only definitions (defs, alias,
   the attr_* and visibility words, alias_method, define_method with a
   literal block, include and prepend, each with literal names) is the
   reopening `module Enumerable ... end` with the block's statements as its
   body; a top-level `Kernel.define_method(:m) { }` (also sent: `send`,
   `__send__`, `public_send` with :define_method first) the reopening that
   holds `define_method(:m) { }`. Then a define_method with a literal name
   and a literal block in a reopening of a builtin module, whose block reads
   no local from outside it and yields nothing, is the def it makes
   (`def m(params) = body`): those reopenings take defs (desugar_kernel_reopen
   hoists Kernel's, an Enumerable reopening's reach its includers). */
int bce_target(const NodeTable *nt, int recv, int *is_mod) {
  NodeKind k = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  if (!(k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0))) return 0;
  const char *leaf = nt_str(nt, recv, "name");
  if (!leaf) return 0;
  if (builtin_mixin_module_id(leaf)) { *is_mod = 1; return 1; }
  if (is_builtin_reopen_name(leaf) && !is_builtin_module_name(leaf) && !sp_streq(leaf, "Class") &&
      !sp_streq(leaf, "Module") && !sp_streq(leaf, "BasicObject")) { *is_mod = 0; return 1; }
  return 0;
}
static int bce_literal_names(const NodeTable *nt, const int *av, int from, int an) {
  for (int i = from; i < an; i++)
    if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode) return 0;
  return 1;
}
/* a literal block a define_method may become a def of: no numbered or `it` parameter, no block-local, reads no
   local from outside it, does not yield */
static int bce_dm_block(const NodeTable *nt, int blk) {
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp >= 0) {
    if (nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
    int ln = 0;
    nt_arr(nt, bp, "locals", &ln);
    if (ln) return 0;
  }
  return !an_block_captures(nt, blk, 0);
}
/* Is st a definition the reopening takes as it is */
static int bce_definition(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_DefNode) {
    int rv = nt_ref(nt, st, "receiver");
    return rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
  }
  if (k == NK_AliasMethodNode) return 1;
  if (k != NK_CallNode || nt_ref(nt, st, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, st, "name");
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  int blk = nt_ref(nt, st, "block");
  if (!nm) return 0;
  if (is_define_method_name(nm)) return an == 1 && bce_literal_names(nt, av, 0, 1) && bce_dm_block(nt, blk);
  if (blk >= 0) return 0;
  if (visibility_of_name(nm)) {
    if (an == 1 && nt_kind(nt, av[0]) == NK_DefNode) return bce_definition(nt, av[0]);
    return bce_literal_names(nt, av, 0, an);
  }
  if (sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_writer") || sp_streq(nm, "attr_accessor") || sp_streq(nm, "attr") ||
      is_alias_method_name(nm))
    return an > 0 && bce_literal_names(nt, av, 0, an);
  if (sp_streq(nm, "include") || sp_streq(nm, "prepend")) {
    for (int i = 0; i < an; i++) if (nt_kind(nt, av[i]) != NK_ConstantReadNode) return 0;
    return an > 0;
  }
  return 0;
}
static int bce_reopening(NodeTable *nt, int at, int recv, int is_mod, int body) {
  int rn = nt_new_node(nt, is_mod ? "ModuleNode" : "ClassNode");
  int path = nt_clone_subtree(nt, recv);
  if (rn < 0 || path < 0) return -1;
  nt_node_set_int(nt, rn, "node_line", nt_int(nt, at, "node_line", 0));
  nt_node_set_int(nt, rn, "node_file", nt_int(nt, at, "node_file", 0));
  nt_node_set_ref(nt, rn, "constant_path", path);
  nt_node_set_ref(nt, rn, "body", body);
  return rn;
}
/* ...or, in a reopening that stands where the call does, an `if` or `unless` whose branches hold such definitions
   alone, which the class body runs as the block does (`if ARGV.empty? then def bar = :b end`) */
static int bce_definition_in_place(const NodeTable *nt, int st) {
  if (bce_definition(nt, st)) return 1;
  NodeKind k = nt_kind(nt, st);
  if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode) return 0;
  int parts[2] = { nt_ref(nt, st, "statements"),
                   k == NK_IfNode ? nt_ref(nt, st, "subsequent") : k == NK_UnlessNode ? nt_ref(nt, st, "else_clause") : -1 };
  for (int p = 0; p < 2; p++) {
    int b = parts[p];
    if (b < 0) continue;
    if (nt_kind(nt, b) != NK_StatementsNode) { if (!bce_definition_in_place(nt, b)) return 0; continue; }
    int n = 0; const int *bs = nt_arr(nt, b, "body", &n);
    for (int i = 0; i < n; i++) if (!bce_definition_in_place(nt, bs[i])) return 0;
  }
  return 1;
}
/* top-level statement st as a reopening, else st */
static int bce_rewrite_stmt(NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_safe_nav(nt, st)) return st;
  const char *nm = nt_str(nt, st, "name");
  int recv = nt_ref(nt, st, "receiver"), is_mod = 0, an = 0, blk = nt_ref(nt, st, "block");
  const int *av = nt_call_args(nt, st, &an);
  if (!nm || !bce_target(nt, recv, &is_mod)) return st;
  if (is_class_eval_family(nm)) {
    if (an || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0 || an_block_captures(nt, blk, 0)) return st;
    int body = nt_ref(nt, blk, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (!bn) return st;
    for (int i = 0; i < bn; i++) if (!bce_definition_in_place(nt, bb[i])) return st;
    int rn = bce_reopening(nt, st, recv, is_mod, body);
    return rn >= 0 ? rn : st;
  }
  int first = is_send_family(nm) && an >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode && is_define_method_name(nt_str(nt, av[0], "value")) ? 1
            : is_define_method_name(nm) ? 0 : -1;
  if (first < 0 || an - first != 1 || !bce_literal_names(nt, av, first, an) || !bce_dm_block(nt, blk)) return st;
  int args = nt_ref(nt, st, "arguments"), body = nt_new_node(nt, "StatementsNode");
  if (body < 0) return st;
  if (first) {
    int rest = av[1];
    nt_node_set_arr(nt, args, "arguments", &rest, 1);
  }
  nt_node_set_str(nt, st, "name", "define_method");
  nt_node_set_ref(nt, st, "receiver", -1);
  nt_node_set_arr(nt, body, "body", &st, 1);
  int rn = bce_reopening(nt, st, recv, is_mod, body);
  return rn >= 0 ? rn : st;
}
/* `define_method(:m) { |params| body }` in a builtin module's reopening -> `def m(params) body end` */
static int bce_dm_defs(NodeTable *nt, int body) {
  int bn = 0, changed = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    int st = bb[i], an = 0;
    if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || !is_define_method_name(nt_str(nt, st, "name"))) continue;
    const int *av = nt_call_args(nt, st, &an);
    int blk = nt_ref(nt, st, "block");
    if (an != 1 || !bce_literal_names(nt, av, 0, 1) || !bce_dm_block(nt, blk)) continue;
    const char *mn = an_literal_name(nt, av[0]);
    if (!mn || !*mn) continue;
    char name[256];
    snprintf(name, sizeof name, "%s", mn);
    int bp = nt_ref(nt, blk, "parameters"), params = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1, mbody = nt_ref(nt, blk, "body");
    long long line = nt_int(nt, st, "node_line", 0), file = nt_int(nt, st, "node_file", 0);
    nt_node_reset_keep_loc(nt, st, "DefNode");
    nt_node_set_str(nt, st, "name", name);
    nt_node_set_ref(nt, st, "receiver", -1);
    nt_node_set_ref(nt, st, "parameters", params);
    nt_node_set_ref(nt, st, "body", mbody);
    nt_node_set_int(nt, st, "node_line", line);
    nt_node_set_int(nt, st, "node_file", file);
    nt_node_set_ref(nt, blk, "body", -1);
    if (bp >= 0) nt_node_set_ref(nt, bp, "parameters", -1);
    changed = 1;
  }
  return changed;
}
/* In class_eval block body `body`, drop each `undef_method :m` (one literal name) whose next statement is `def m`:
   CRuby's def replaces the undef's entry, and nothing runs between the two. 1 where one is dropped. */
static int bce_drop_undef_before_def(NodeTable *nt, int body) {
  int bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn < 2) return 0;
  int *nb = sp_xmalloc(sizeof(int) * (size_t)bn), nn = 0, dropped = 0;
  for (int i = 0; i < bn; i++) {
    int st = bb[i], an = 0;
    const int *av = nt_kind(nt, st) == NK_CallNode ? nt_call_args(nt, st, &an) : NULL;
    if (av && i + 1 < bn && nt_ref(nt, st, "receiver") < 0 && nt_ref(nt, st, "block") < 0 &&
        sp_streq(nt_str(nt, st, "name"), "undef_method") && an == 1 && nt_kind(nt, av[0]) == NK_SymbolNode &&
        nt_kind(nt, bb[i + 1]) == NK_DefNode && nt_ref(nt, bb[i + 1], "receiver") < 0 &&
        nt_str(nt, av[0], "value") && nt_str(nt, bb[i + 1], "name") &&
        sp_streq(nt_str(nt, av[0], "value"), nt_str(nt, bb[i + 1], "name"))) {
      dropped = 1;
      continue;
    }
    nb[nn++] = st;
  }
  if (dropped) nt_node_set_arr(nt, body, "body", nb, nn);
  free(nb);
  return dropped;
}
/* Is call st in a method body, with no class, module or singleton class body, lambda or definer block between? */
static int bce_in_method_body(Compiler *c, int st) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int p = par && st < nt->count ? par[st] : -1; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode || k == NK_LambdaNode) return 0;
    if (k == NK_BlockNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_CallNode) {
      const char *bn = nt_str(nt, par[p], "name");
      if (bn && (is_define_method_name(bn) || is_define_singleton_method_name(bn))) return 0;
    }
    if (k == NK_DefNode) return 1;
  }
  return 0;
}
/* Is ensure clause e (-1: none) one that runs nothing: no statements, or literals alone (`ensure; nil; end`), whose
   values the begin drops? */
static int bce_inert_ensure(const NodeTable *nt, int e) {
  if (e < 0) return 1;
  int st = nt_ref(nt, e, "statements"), n = 0;
  if (st < 0) return 1;
  const int *ss = nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &n) : NULL;
  if (!ss) return 0;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, ss[i]);
    if (k != NK_NilNode && k != NK_TrueNode && k != NK_FalseNode && k != NK_IntegerNode && k != NK_SymbolNode)
      return 0;
  }
  return 1;
}
/* Is s a statement that only wraps defs, running them at once as they stand: `begin def a = 1 end` with no else
   and no ensure that runs anything, or `(def a = 1)`, nested too? A rescue clause is allowed: a def raises nothing,
   so the clause never runs (nor are its exception classes read). */
static int bce_wrapped_defs(const NodeTable *nt, int s) {
  NodeKind k = nt_kind(nt, s);
  int body;
  if (k == NK_BeginNode) {
    if (nt_ref(nt, s, "else_clause") >= 0 || !bce_inert_ensure(nt, nt_ref(nt, s, "ensure_clause")))
      return 0;
    body = nt_ref(nt, s, "statements");
  }
  else if (k == NK_ParenthesesNode) body = nt_ref(nt, s, "body");
  else return 0;
  if (body < 0) return 0;
  if (nt_kind(nt, body) != NK_StatementsNode) return nt_kind(nt, body) == NK_DefNode || bce_wrapped_defs(nt, body);
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) if (nt_kind(nt, st[i]) != NK_DefNode && !bce_wrapped_defs(nt, st[i])) return 0;
  return n > 0;
}
/* ...its defs, in order, pushed on *out */
static void bce_push_wrapped_defs(const NodeTable *nt, int s, int **out, int *n, int *cap) {
  if (nt_kind(nt, s) == NK_DefNode) {
    SP_VEC_ENSURE(*out, *cap, *n + 1, 8);
    (*out)[(*n)++] = s;
    return;
  }
  int body = nt_kind(nt, s) == NK_BeginNode ? nt_ref(nt, s, "statements") : nt_ref(nt, s, "body");
  if (nt_kind(nt, body) != NK_StatementsNode) { bce_push_wrapped_defs(nt, body, out, n, cap); return; }
  int m = 0; const int *st = nt_arr(nt, body, "body", &m);
  for (int i = 0; i < m; i++) bce_push_wrapped_defs(nt, st[i], out, n, cap);
}
/* A class_eval block's statement that wraps defs alone (`begin def bar = :b end`, `(def bar = :b)`) is those defs,
   statements of the block, which the reopening of its class reads as it reads a def written there: the wrapper runs
   them where it stands, and its value is the last one's, as the def's is */
static int bce_unwrap_defs(Compiler *c, int n0) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  int *calls = NULL, ncalls = an_calls_named_if(c, is_class_eval_family, n0, &calls);
  for (int q = 0; q < ncalls; q++) {
    int blk = class_eval_block(nt, calls[q]);
    int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1, bn = 0;
    /* (a do-block with a rescue or an ensure of its own, `do def a = 1 rescue E end`, has a begin for its body:
       where it only wraps defs, the block's body is its statements) */
    if (body >= 0 && nt_kind(nt, body) == NK_BeginNode && bce_wrapped_defs(nt, body)) {
      int st = nt_ref(nt, body, "statements");
      if (st >= 0 && nt_kind(nt, st) == NK_StatementsNode) {
        nt_node_set_ref(nt, blk, "body", st);
        body = st;
        changed = 1;
      }
    }
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    int any = 0;
    for (int i = 0; i < bn && !any; i++) any = bce_wrapped_defs(nt, bb[i]);
    if (!any) continue;
    int *nb = NULL, nn = 0, cap = 0;
    for (int i = 0; i < bn; i++) {
      if (bce_wrapped_defs(nt, bb[i])) bce_push_wrapped_defs(nt, bb[i], &nb, &nn, &cap);
      else {
        SP_VEC_ENSURE(nb, cap, nn + 1, 8);
        nb[nn++] = bb[i];
      }
    }
    nt_node_set_arr(nt, body, "body", nb, nn);
    free(nb);
    changed = 1;
  }
  free(calls);
  return changed;
}
/* A visibility word the class body runs on itself, named on the class from outside it (`K.private_class_method :f`,
   `K.send(:private, :g)`, `K.class_eval { private_class_method :f }`), with literal names. */
static int crv_word_name(const char *n) {
  return n && (visibility_of_name(n) || sp_streq(n, "private_class_method") || sp_streq(n, "public_class_method") ||
               sp_streq(n, "private_constant") || sp_streq(n, "public_constant"));
}
static int crv_lits(const NodeTable *nt, const int *av, int from, int an) {
  if (an <= from) return 0;
  for (int i = from; i < an; i++)
    if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode) return 0;
  return 1;
}
/* receiverless word statement st with literal names, no block */
static int crv_word_stmt(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 0;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  return crv_word_name(nt_str(nt, st, "name")) && crv_lits(nt, av, 0, an);
}
/* the reopening a top-level statement st becomes, or -1: the receiver names a class or module that a statement
   ahead of it at the top level defines (seen, is_mod each), or a builtin one the program may reopen */
static int crv_rewrite(NodeTable *nt, int st, char **seen, const int *seen_mod, int nseen) {
  if (nt_kind(nt, st) != NK_CallNode || nt_safe_nav(nt, st)) return -1;
  int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block"), an = 0;
  const char *nm = nt_str(nt, st, "name");
  if (recv < 0 || !nm || nt_kind(nt, recv) != NK_ConstantReadNode) return -1;
  const char *leaf = nt_str(nt, recv, "name");
  int is_mod = -1;
  for (int i = 0; i < nseen && leaf; i++) if (sp_streq(seen[i], leaf)) is_mod = seen_mod[i];
  if (is_mod < 0) {
    int bm = 0;
    if (!leaf || !bce_target(nt, recv, &bm)) {
      if (!leaf || !is_builtin_module_name(leaf) || sp_streq(leaf, "Kernel") || builtin_mixin_module_id(leaf)) return -1;
      bm = 1;
    }
    is_mod = bm;
  }
  const int *av = nt_call_args(nt, st, &an);
  int body = -1;
  if (is_class_eval_family(nm)) {
    if (an || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) return -1;
    int bb = nt_ref(nt, blk, "body"), bn = 0;
    const int *bs = bb >= 0 && nt_kind(nt, bb) == NK_StatementsNode ? nt_arr(nt, bb, "body", &bn) : NULL;
    if (!bn) return -1;
    for (int i = 0; i < bn; i++) if (!crv_word_stmt(nt, bs[i])) return -1;
    body = bb;
  }
  else {
    if (blk >= 0) return -1;
    int first = 0;
    const char *word = nm;
    if (sp_streq(nm, "send") || sp_streq(nm, "__send__")) {
      if (an < 2 || nt_kind(nt, av[0]) != NK_SymbolNode) return -1;
      word = nt_str(nt, av[0], "value");
      first = 1;
    }
    else if (visibility_of_name(nm)) return -1;   /* (private and the rest are private methods: CRuby raises) */
    if (!crv_word_name(word) || !crv_lits(nt, av, first, an)) return -1;
    if (sp_streq(word, "module_function") && !is_mod) return -1;
    int args = nt_ref(nt, st, "arguments");
    if (first) nt_node_set_arr(nt, args, "arguments", av + 1, an - 1);
    { char w[64]; snprintf(w, sizeof w, "%s", word); nt_node_set_str(nt, st, "name", w); }
    nt_node_set_ref(nt, st, "receiver", -1);
    body = nt_new_node(nt, "StatementsNode");
    if (body < 0) return -1;
    nt_node_set_arr(nt, body, "body", &st, 1);
  }
  return bce_reopening(nt, st, recv, is_mod, body);
}
/* A class-method word at the start of a top-level statement whose value is taken, `p K.private_class_method(:m)`
   or `x = K.public_class_method(:m)`, or one given a block argument, `K.public_class_method(:m, &b)`: the reopening
   `class K; private_class_method :m; end` goes ahead of the statement, after `->(&b) { nil }.call(&b)`, which
   converts the block argument as the call does and runs nothing, and the word stands as `K`, its value. The
   statement runs nothing ahead of the word (its first part), so the order is the call's. Into pre[0..2], *npre. */
static int crv_value_word(NodeTable *nt, int n, char **seen, const int *seen_mod, int nseen, int *pre, int *npre) {
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (nm && (sp_streq(nm, "private_class_method") || sp_streq(nm, "public_class_method")) && nt_ref(nt, n, "receiver") >= 0) {
    int blk = nt_ref(nt, n, "block");
    if (blk >= 0 && nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
    /* (a def of the word's name may answer it with a value of its own, `def private_class_method(*n) = n`) */
    for (int id = 0; id < nt->count; id++)
      if (nt_kind(nt, id) == NK_DefNode && sp_streq(nt_str(nt, id, "name"), nm)) return 0;
    int cl = nt_clone_subtree(nt, n);
    nt_node_set_ref(nt, cl, "block", -1);
    int rn = crv_rewrite(nt, cl, seen, seen_mod, nseen);
    if (rn < 0) return 0;
    const char *kn = nt_str(nt, nt_ref(nt, n, "receiver"), "name");
    *npre = 0;
    if (blk >= 0) {
      /* (`->(&b) { nil }.call(&blk)`: a call that takes the block and runs nothing) */
      int lam = nt_new_node(nt, "LambdaNode"), bps = nt_new_node(nt, "BlockParametersNode");
      int ps = nt_new_node(nt, "ParametersNode"), bp = nt_new_node(nt, "BlockParameterNode"), nil = nt_new_node(nt, "NilNode");
      nt_node_set_str(nt, bp, "name", "spinel_crv_b__");
      nt_node_set_ref(nt, ps, "block", bp);
      nt_node_set_ref(nt, bps, "parameters", ps);
      nt_node_set_ref(nt, lam, "parameters", bps);
      nt_node_set_ref(nt, lam, "body", ast_stmts(nt, &nil, 1));
      int call = nt_new_node(nt, "CallNode");
      nt_node_set_str(nt, call, "name", "call");
      nt_node_set_ref(nt, call, "receiver", lam);
      nt_node_set_ref(nt, call, "block", nt_clone_subtree(nt, blk));
      pre[(*npre)++] = call;
    }
    pre[(*npre)++] = rn;
    char *kc = sp_xstrdup(kn);
    nt_node_reset_keep_loc(nt, n, "ConstantReadNode");
    nt_node_set_str(nt, n, "name", kc);
    free(kc);
    return 1;
  }
  return 0;
}
/* The word crv_value_word takes in statement st: st itself, the value its write takes, or its first argument */
static int crv_value_stmt(NodeTable *nt, int st, char **seen, const int *seen_mod, int nseen, int *pre, int *npre) {
  NodeKind k = nt_kind(nt, st);
  if (crv_value_word(nt, st, seen, seen_mod, nseen, pre, npre)) return 1;
  if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode || k == NK_GlobalVariableWriteNode)
    return crv_value_word(nt, nt_ref(nt, st, "value"), seen, seen_mod, nseen, pre, npre);
  if (k == NK_CallNode && nt_ref(nt, st, "receiver") < 0) {
    int an = 0; const int *av = nt_call_args(nt, st, &an);
    return an >= 1 && crv_value_word(nt, av[0], seen, seen_mod, nseen, pre, npre);
  }
  return 0;
}
/* The classes and modules the statements ahead define at the top level (crv_rewrite) */
typedef struct { char **name; int *mod, n, cap; } CrvSeen;
static void crv_see(CrvSeen *sn, const char *name, int mod) {
  if (sn->n == sn->cap) {
    sn->cap = sn->cap ? sn->cap * 2 : 16;
    sn->name = sp_xrealloc(sn->name, sizeof(char *) * (size_t)sn->cap);
    sn->mod = sp_xrealloc(sn->mod, sizeof(int) * (size_t)sn->cap);
  }
  sn->name[sn->n] = sp_xstrdup(name);
  sn->mod[sn->n++] = mod;
}
/* May code of the program's have run between the def d and the word call n: a call written there, outside a method's
   body, that is no word of a class body? A call made ahead of the word meets the def as the def left it, and a word
   inside a `begin` is taken as if it stood ahead of every call. */
static int crv_code_between(NodeTable *nt, int d, int n) {
  static const char *const words[] = { "attr_reader", "attr_writer", "attr_accessor", "private", "public", "protected", "module_function",
                                       "private_class_method", "public_class_method", "require", "require_relative", "include", "extend", NULL };
  const int *par = nt_parents(nt);
  if (!par) return 1;
  for (int x = d + 1; x < n; x++) {
    NodeKind k = nt_kind(nt, x);
    if (k != NK_CallNode && k != NK_YieldNode && k != NK_SuperNode && k != NK_ForwardingSuperNode) continue;
    if (nt_ref(nt, x, "receiver") < 0 && str_in(nt_str(nt, x, "name"), words)) continue;
    int in_def = 0;
    for (int q = par[x]; q >= 0 && !in_def; q = par[q]) in_def = q == n || nt_kind(nt, q) == NK_DefNode;
    if (!in_def) return 1;
  }
  return 0;
}
/* Is it plain for each name the word call n gives (crv_rewrite's forms) whether the class n's constant names has it: a
   def of a body of that class ahead of n, or a name nothing else in the program writes? A word of a class body passes
   a name some other class's def or a later one has, where CRuby raises: a word a rescue stands around stays refused then.
   placed: the word stands in a loop, a branch or a block, whose effect the run places, so code may run between the def
   and the word; and a class has `new` always. */
static int crv_names_plain(NodeTable *nt, int n, int placed) {
  int recv = nt_kind(nt, n) == NK_CallNode ? nt_ref(nt, n, "receiver") : -1, an = 0;
  const char *kn = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL, *nm = nt_str(nt, n, "name");
  const int *av = nt_call_args(nt, n, &an);
  int first = nm && (sp_streq(nm, "send") || sp_streq(nm, "__send__")), bm = 0;
  const char *w = first && an ? vis_arg_name(nt, av[0]) : nm;
  if (!kn || an <= first || bce_target(nt, recv, &bm) || !w || sp_streq(w, "private_constant") || sp_streq(w, "public_constant")) return 0;
  int cm = !visibility_of_name(w);
  for (int i = first; i < an; i++) {
    const char *m = vis_arg_name(nt, av[i]);
    int named = 0, own = 0;
    if (!m) return 0;
    if (placed && cm && sp_streq(m, "new")) continue;
    NT_FOREACH_KIND(nt, NK_DefNode, d) {
      if (!sp_streq(nt_str(nt, d, "name"), m)) continue;
      int dr = nt_ref(nt, d, "receiver"), ct = fwd_lex_parent(nt, d);
      named = 1;
      own |= d < n && ct >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, ct)) && nt_kind(nt, ct) != NK_SingletonClassNode &&
             class_def_bare_name(nt, ct) && sp_streq(class_def_bare_name(nt, ct), kn) &&
             (cm ? dr >= 0 && nt_kind(nt, dr) == NK_SelfNode : dr < 0) && (placed || !crv_code_between(nt, d, n));
    }
    if (own) continue;
    NT_FOREACH_KIND(nt, NK_SymbolNode, y) named |= y != av[i] && sp_streq(nt_str(nt, y, "value"), m);
    NT_FOREACH_KIND(nt, NK_StringNode, y) named |= y != av[i] && sp_streq(nt_str(nt, y, "content"), m);
    if (named) return 0;
  }
  return 1;
}
static int crv_stmts(Compiler *c, NodeTable *nt, int stmts, int nested, CrvSeen *sn);
/* The words of statement n's own bodies, a loop's, an `if`'s or an iterator's block (`2.times do ...
   K.public_class_method :new end`): each statement of theirs that is one becomes the reopening, which takes effect
   where it runs, with `K`, the call's value, after it where it ends the body. A def, a lambda or another method's
   block may run at any time or never, and keeps the call; a `begin` there is read as one at the top level is. */
static int crv_nested(Compiler *c, NodeTable *nt, int n, CrvSeen *sn) {
  int changed = 0;
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  if (k == NK_StatementsNode) {
    int bn = 0;
    const int *b0 = nt_arr(nt, n, "body", &bn);
    if (!bn) return 0;
    int *b = sp_xmalloc(sizeof(int) * (size_t)(bn + 1)), any = 0;
    memcpy(b, b0, sizeof(int) * (size_t)bn);
    for (int i = 0, bn0 = bn; i < bn0; i++) {
      int recv = nt_kind(nt, b[i]) == NK_CallNode ? nt_ref(nt, b[i], "receiver") : -1;
      int rn = recv >= 0 && crv_names_plain(nt, b[i], 1) ? crv_rewrite(nt, b[i], sn->name, sn->mod, sn->n) : -1;
      if (rn < 0) { changed |= crv_nested(c, nt, b[i], sn); continue; }
      b[i] = rn;
      if (i == bn0 - 1) b[bn++] = nt_clone_subtree(nt, recv);
      any = 1;
    }
    if (any) nt_node_set_arr(nt, n, "body", b, bn);
    free(b);
    return changed | any;
  }
  if (k == NK_BeginNode) return crv_stmts(c, nt, nt_ref(nt, n, "statements"), 1, sn);
  if (k == NK_CallNode) {
    static const char *const iters[] = { "times", "each", "each_with_index", "each_index", "upto", "downto", "step", "map",
                                         "loop", "reverse_each", NULL };
    int blk = nt_ref(nt, n, "block"), an = 0;
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && str_in(nt_str(nt, n, "name"), iters))
      changed = crv_nested(c, nt, nt_ref(nt, blk, "body"), sn);
    const int *av = nt_call_args(nt, n, &an);
    for (int i = 0; i < an; i++) changed |= crv_nested(c, nt, av[i], sn);
    return changed | crv_nested(c, nt, nt_ref(nt, n, "receiver"), sn);
  }
  if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode || k == NK_GlobalVariableWriteNode)
    return crv_nested(c, nt, nt_ref(nt, n, "value"), sn);
  if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode && k != NK_WhileNode && k != NK_UntilNode && k != NK_ForNode) return 0;
  static const char *const parts[] = { "statements", "subsequent", "else_clause", NULL };
  for (int i = 0; parts[i]; i++) changed |= crv_nested(c, nt, nt_ref(nt, n, parts[i]), sn);
  return changed;
}
/* The words of the statements of `stmts`: of a file's top level, or (nested) of a `begin` standing there, whose
   statements run in place and whose rescue a NameError of the word reaches. */
static int crv_stmts(Compiler *c, NodeTable *nt, int stmts, int nested, CrvSeen *sn) {
  int bn = 0;
  const int *bb0 = stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", &bn) : NULL;
  if (!bn) return 0;
  int *bb = sp_xmalloc(sizeof(int) * (size_t)bn), *prev = sp_xmalloc(sizeof(int) * 3 * (size_t)bn);
  int *nprev = sp_xcalloc((size_t)bn, sizeof(int)), any = 0, changed = 0;
  memcpy(bb, bb0, sizeof(int) * (size_t)bn);
  for (int i = 0; i < bn; i++) {
    int st = bb[i];
    NodeKind k = nt_kind(nt, st);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, st, "constant_path");
      const char *cn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
      if (cn && !nested) crv_see(sn, cn, k == NK_ModuleNode);
      continue;
    }
    /* (a Struct.new or Data.define class's constant too, a class the statement makes) */
    if (k == NK_ConstantWriteNode && class_def_record(nt, st) >= 0) {
      if (!nested) crv_see(sn, nt_str(nt, st, "name"), 0);
      continue;
    }
    if (k == NK_BeginNode) { changed |= crv_stmts(c, nt, nt_ref(nt, st, "statements"), 1, sn); continue; }
    int rn = nested && !crv_names_plain(nt, st, 0) ? -1 : crv_rewrite(nt, st, sn->name, sn->mod, sn->n);
    if (rn >= 0) { bb[i] = rn; any = 1; continue; }
    int pre[3], npre = 0;
    if (!nested && crv_value_stmt(nt, st, sn->name, sn->mod, sn->n, pre, &npre)) {
      for (int j = 0; j < npre; j++) prev[3 * i + j] = pre[j];
      nprev[i] = npre;
      any = 1;
      continue;
    }
    /* `K.private_class_method(:m) rescue v`, or a local's write of it: `(class K; ...; end; K) rescue v` */
    int rm = k == NK_LocalVariableWriteNode ? nt_ref(nt, st, "value") : st;
    if (rm >= 0 && nt_kind(nt, rm) == NK_ParenthesesNode) {
      int pn = 0; const int *pb = nt_arr(nt, nt_ref(nt, rm, "body"), "body", &pn);
      if (pn == 1) rm = pb[0];
    }
    int ex = rm >= 0 && nt_kind(nt, rm) == NK_RescueModifierNode ? nt_ref(nt, rm, "expression") : -1;
    if (ex >= 0 && crv_names_plain(nt, ex, 0) && crv_value_word(nt, ex, sn->name, sn->mod, sn->n, pre, &npre)) {
      pre[npre++] = ex;
      int pa = nt_new_node(nt, "ParenthesesNode");
      nt_node_set_ref(nt, pa, "body", ast_stmts(nt, pre, npre));
      nt_node_set_ref(nt, rm, "expression", pa);
      changed = 1;
    }
    else if (!nested && sn->n) changed |= crv_nested(c, nt, st, sn);
  }
  if (any) {
    int *out = sp_xmalloc(sizeof(int) * 4 * (size_t)bn), no = 0;
    for (int i = 0; i < bn; i++) {
      for (int j = 0; j < nprev[i]; j++) out[no++] = prev[3 * i + j];
      out[no++] = bb[i];
    }
    nt_node_set_arr(nt, stmts, "body", out, no);
    free(out);
    changed = 1;
  }
  free(bb); free(prev); free(nprev);
  return changed;
}
int desugar_const_recv_vis_words(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ProgramNode) continue;
    CrvSeen sn = { NULL, NULL, 0, 0 };
    changed |= crv_stmts(c, nt, nt_ref(nt, id, "statements"), 0, &sn);
    for (int i = 0; i < sn.n; i++) free(sn.name[i]);
    free(sn.name); free(sn.mod);
  }
  return changed;
}
/* `prepend P if c` in a class body, where P's own body has `prepend Q if d`: P brings Q along where both ran. A mixin
   that may not have run copies its module's methods alone, so what P has mixed in by then is mixed in beside it, under a
   global its word sets: `prepend P; prepend Q if $f`, and P's `prepend Q; $f = true`. The order gives CRuby's chain: a
   module P prepends stands in front of P (mixed in after it), one it includes stands behind it (ahead of it). An
   include of an include is followed as it is. */
typedef struct { int list, word, module, cond; const char *name; } CmxWord;   /* (the StatementsNode, the word, the header it stands in) */
static int cmx_word(const NodeTable *nt, int st, int *prep) {
  const char *nm = nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0 && nt_ref(nt, st, "block") < 0 ? nt_str(nt, st, "name") : NULL;
  if (!nm || !(sp_streq(nm, "prepend") || sp_streq(nm, "include"))) return 0;
  int an = 0; const int *av = nt_call_args(nt, st, &an);
  *prep = sp_streq(nm, "prepend");
  return an == 1 && nt_kind(nt, av[0]) == NK_ConstantReadNode;
}
static const char *cmx_named(const NodeTable *nt, int st) {
  int an = 0; const int *av = nt_call_args(nt, st, &an);
  return nt_str(nt, av[0], "name");
}
static void cmx_words(const NodeTable *nt, int n, int hdr, int cond, CmxWord **v, int *nv, int *cap) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  if (k == NK_IfNode || k == NK_UnlessNode) {
    cmx_words(nt, nt_ref(nt, n, "statements"), hdr, 1, v, nv, cap);
    cmx_words(nt, nt_ref(nt, n, k == NK_IfNode ? "subsequent" : "else_clause"), hdr, 1, v, nv, cap);
  }
  else if (k == NK_ElseNode) cmx_words(nt, nt_ref(nt, n, "statements"), hdr, 1, v, nv, cap);
  else if (k == NK_StatementsNode) {
    int bn = 0, prep; const int *b = nt_arr(nt, n, "body", &bn);
    for (int i = 0; i < bn; i++) {
      if (!cmx_word(nt, b[i], &prep)) { cmx_words(nt, b[i], hdr, cond, v, nv, cap); continue; }
      SP_VEC_ENSURE(*v, *cap, *nv + 1, 8);
      (*v)[(*nv)++] = (CmxWord){ n, b[i], hdr, cond, cmx_named(nt, b[i]) };
    }
  }
}
/* Is name a module of the program's opened at a file's top level alone, with no mixin hook of its own? */
static int cmx_plain_module(NodeTable *nt, const char *name) {
  static const char *const hooks[] = { "included", "prepended", "append_features", "prepend_features", NULL };
  int any = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, m) if (sp_streq(nt_str(nt, class_def_path(nt, m), "name"), name)) return 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    if (!sp_streq(nt_str(nt, class_def_path(nt, m), "name"), name)) continue;
    if (!class_def_bare_name(nt, m) || !mo_def_is_toplevel(nt, m)) return 0;
    int bn = 0; const int *b = nt_arr(nt, class_def_body(nt, m), "body", &bn);
    for (int i = 0; i < bn; i++) {
      if (nt_kind(nt, b[i]) == NK_SingletonClassNode) return 0;
      if (nt_kind(nt, b[i]) == NK_DefNode && nt_ref(nt, b[i], "receiver") >= 0 && str_in(nt_str(nt, b[i], "name"), hooks)) return 0;
    }
    any = 1;
  }
  return any;
}
int desugar_cond_mixin_chain(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int round = 0; round < 8; round++) {
    CmxWord *v = NULL;
    int nv = 0, cap = 0, conds = 0, made = 0;
    static const NodeKind hdrs[] = { NK_ClassNode, NK_ModuleNode };
    for (int h = 0; h < 2; h++) NT_FOREACH_KIND(nt, hdrs[h], m) cmx_words(nt, class_def_body(nt, m), m, 0, &v, &nv, &cap);
    for (int i = 0; i < nv; i++) conds += v[i].cond;
    for (int i = 0; conds > 1 && i < nv; i++) {
      if (!v[i].cond || nt_int(nt, v[i].word, "cmx_done", 0)) continue;
      nt_node_set_int(nt, v[i].word, "cmx_done", 1);
      int kp = nt_name_is(nt, v[i].word, SYM_PREPEND), at = v[i].word;
      for (int j = 0; j < nv; j++) {
        const char *in = class_def_bare_name(nt, v[j].module), *kn = class_def_bare_name(nt, v[i].module);
        int pp = nt_name_is(nt, v[j].word, SYM_PREPEND), twice = 0;
        /* (P's word written ahead of the class's: one that runs later reaches the class another way) */
        if (!v[j].cond || !in || !sp_streq(in, v[i].name) || (!kp && !pp) || v[j].word > v[i].word || nt_int(nt, v[i].word, "cmx_made", 0) > 6 ||
            !cmx_plain_module(nt, in) || !cmx_plain_module(nt, v[j].name)) continue;
        /* (nor one the class mixes in by a word of its own) */
        for (int o = 0; o < nv && !twice; o++) twice = sp_streq(v[o].name, v[j].name) && kn && sp_streq(class_def_bare_name(nt, v[o].module), kn);
        if (twice) continue;
        char g[48];
        snprintf(g, sizeof g, "$__spinel_cmx_%d", v[j].word);
        if (!nt_int(nt, v[j].word, "cmx_flag", 0)) {
          nt_node_set_int(nt, v[j].word, "cmx_flag", 1);
          cmx_put(nt, v[j].list, v[j].word, 1, ast_gvar_write(nt, g, nt_new_node(nt, "TrueNode")));
        }
        int w = nt_clone_subtree(nt, v[i].word), a = ast_const_read(nt, v[j].name), ifn = fwd_new_node_like(nt, v[i].word, "IfNode");
        nt_node_set_int(nt, w, "cmx_done", 0);
        nt_node_set_int(nt, w, "cmx_made", nt_int(nt, v[i].word, "cmx_made", 0) + 1);
        nt_node_set_ref(nt, w, "arguments", ast_args(nt, &a, 1));
        nt_node_set_ref(nt, ifn, "predicate", ast_gvar_read(nt, g));
        nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &w, 1));
        /* prepend P: Q in front goes after it, Q behind ahead of it; include P (Q in front): after it */
        if (kp && !pp) cmx_put(nt, v[i].list, v[i].word, 0, ifn);
        else { cmx_put(nt, v[i].list, at, 1, ifn); at = ifn; }
        made = 1;
      }
    }
    free(v);
    changed |= made;
    if (!made) break;
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
/* The words of a class or module body that mix one module in, extend's among them */
typedef struct { int list, word, hdr, cond; const char *how, *name; } CmwWord;
static const char *cmw_how(const NodeTable *nt, int st) {
  const char *nm = nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0 && nt_ref(nt, st, "block") < 0 ? nt_str(nt, st, "name") : NULL;
  if (!nm || !is_mixin_call(nm)) return NULL;
  int an = 0; const int *av = nt_call_args(nt, st, &an);
  return an == 1 && nt_kind(nt, av[0]) == NK_ConstantReadNode ? nm : NULL;
}
static void cmw_words(const NodeTable *nt, int n, int hdr, int cond, CmwWord **v, int *nv, int *cap) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  if (k == NK_IfNode || k == NK_UnlessNode) {
    cmw_words(nt, nt_ref(nt, n, "statements"), hdr, 1, v, nv, cap);
    cmw_words(nt, nt_ref(nt, n, k == NK_IfNode ? "subsequent" : "else_clause"), hdr, 1, v, nv, cap);
  }
  else if (k == NK_ElseNode) cmw_words(nt, nt_ref(nt, n, "statements"), hdr, 1, v, nv, cap);
  else if (k == NK_StatementsNode) {
    int bn = 0; const int *b = nt_arr(nt, n, "body", &bn);
    for (int i = 0; i < bn; i++) {
      const char *how = cmw_how(nt, b[i]);
      if (!how) { cmw_words(nt, b[i], hdr, cond, v, nv, cap); continue; }
      SP_VEC_ENSURE(*v, *cap, *nv + 1, 8);
      (*v)[(*nv)++] = (CmwWord){ n, b[i], hdr, cond, how, cmx_named(nt, b[i]) };
    }
  }
}
/* The superclass the program writes for class name, by a bare constant in a header at a file's top level */
static const char *cmw_super(NodeTable *nt, const char *name) {
  NT_FOREACH_KIND(nt, NK_ClassNode, m) {
    const char *cn = class_def_bare_name(nt, m);
    int sup = class_def_super(nt, m);
    if (cn && sp_streq(cn, name) && sup >= 0 && nt_kind(nt, sup) == NK_ConstantReadNode && mo_def_is_toplevel(nt, m)) return nt_str(nt, sup, "name");
  }
  return NULL;
}
/* Is header m a class below the class named above? */
static int cmw_below(NodeTable *nt, int m, const char *above) {
  const char *n = nt_kind(nt, m) == NK_ClassNode && mo_def_is_toplevel(nt, m) ? class_def_bare_name(nt, m) : NULL;
  for (int d = 0; n && d < 32; d++) {
    n = cmw_super(nt, n);
    if (n && sp_streq(n, above)) return 1;
  }
  return 0;
}
/* Does a body of module name hold a constant, a class or a module? The lookup of one reads the words that always run,
   and a word under a condition in the class and in its superclass is neither's. */
static int cmw_holds_constants(NodeTable *nt, const char *name) {
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    const char *hn = class_def_bare_name(nt, m);
    int body = hn && sp_streq(hn, name) ? class_def_body(nt, m) : -1;
    if (body >= 0 && (nt_subtree_has_kind(nt, body, NK_ConstantWriteNode) || nt_subtree_has_kind(nt, body, NK_ConstantOrWriteNode) ||
                      nt_subtree_has_kind(nt, body, NK_ClassNode) || nt_subtree_has_kind(nt, body, NK_ModuleNode))) return 1;
  }
  return 0;
}
/* Does module name's own body, or one it includes, include module mod, where no condition stands? */
static int cmw_includes(const CmwWord *v, int nv, const NodeTable *nt, const char *name, const char *mod, int depth) {
  for (int i = 0; i < nv && depth < 16; i++) {
    const char *hn = nt_kind(nt, v[i].hdr) == NK_ModuleNode ? class_def_bare_name(nt, v[i].hdr) : NULL;
    if (hn && !v[i].cond && sp_streq(v[i].how, "include") && sp_streq(hn, name) &&
        (sp_streq(v[i].name, mod) || cmw_includes(v, nv, nt, v[i].name, mod, depth + 1))) return 1;
  }
  return 0;
}
/* May module name define a method dn: by a def of it, or by a statement that is no def (an attribute, an alias)? */
static int cmw_may_define(const NodeTable *nt, const char *name, const char *dn) {
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    const char *hn = class_def_bare_name(nt, m);
    int bn = 0;
    const int *b = hn && sp_streq(hn, name) ? nt_arr(nt, class_def_body(nt, m), "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (nt_kind(nt, b[i]) != NK_DefNode || sp_streq(nt_str(nt, b[i], "name"), dn)) return 1;
  }
  return 0;
}
/* Does a def of a name module name defines ask `defined?(super)`? With the module there or not as the run has it, the
   method super reaches is not known at compile time, a refusal. */
static int cmw_super_asked(const NodeTable *nt, const char *name) {
  NT_FOREACH_KIND(nt, NK_DefinedNode, q) {
    int e = nt_ref(nt, q, "value");
    if (e < 0 || !nt_is_super_kind(nt_kind(nt, e))) continue;
    NT_FOREACH_KIND(nt, NK_DefNode, d)
      if (cmw_may_define(nt, name, nt_str(nt, d, "name")) && nt_subtree_contains(nt, d, q)) return 1;
  }
  return 0;
}
/* Does another body of the class of header m define a method module name may define? A call ahead of that body would find
   its def in front of the module's guarded copy, where it finds a plain copy as it was. */
static int cmw_redefined(const NodeTable *nt, int m, const char *name) {
  const char *kn = class_def_bare_name(nt, m);
  NT_FOREACH_KIND(nt, NK_ClassNode, o) {
    const char *on = o != m ? class_def_bare_name(nt, o) : NULL;
    int bn = 0;
    const int *b = on && kn && sp_streq(on, kn) ? nt_arr(nt, class_def_body(nt, o), "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (nt_kind(nt, b[i]) != NK_DefNode || cmw_may_define(nt, name, nt_str(nt, b[i], "name"))) return 1;
  }
  return 0;
}
/* Has a class above header m, or m itself ahead of word at, the module mod by a word that always runs, its own or one
   of a module that includes mod? */
static int cmw_has_above(CmwWord *v, int nv, NodeTable *nt, int m, int at, const char *how, const char *mod) {
  for (int q = 0; q < nv; q++) {
    if (v[q].cond || !sp_streq(v[q].how, how) || nt_kind(nt, v[q].hdr) != NK_ClassNode || v[q].word >= at) continue;
    if (!sp_streq(v[q].name, mod) && !cmw_includes(v, nv, nt, v[q].name, mod, 0)) continue;
    const char *qn = class_def_bare_name(nt, v[q].hdr), *mn = class_def_bare_name(nt, m);
    if (v[q].hdr == m || (qn && mn && sp_streq(qn, mn)) || (qn && cmw_below(nt, m, qn))) return 1;
  }
  return 0;
}
/* `include M` in a class whose superclass has `include M if c`: CRuby's does nothing where the superclass has M by then.
   The superclass's word sets a global, and the class's runs where it is not set. extend likewise. (A prepend adds the
   module whatever the superclass has.) */
int desugar_mixin_above(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  CmwWord *v = NULL;
  int nv = 0, cap = 0, conds = 0, changed = 0;
  static const NodeKind hdrs[] = { NK_ClassNode, NK_ModuleNode };
  for (int h = 0; h < 2; h++) NT_FOREACH_KIND(nt, hdrs[h], m) cmw_words(nt, class_def_body(nt, m), m, 0, &v, &nv, &cap);
  for (int i = 0; i < nv; i++) conds += v[i].cond;
  for (int j = 0; conds && j < nv; j++) {
    const char *kn = v[j].cond && nt_kind(nt, v[j].hdr) == NK_ClassNode && mo_def_is_toplevel(nt, v[j].hdr) ? class_def_bare_name(nt, v[j].hdr) : NULL;
    if (!kn || !cmx_plain_module(nt, v[j].name) || cmw_holds_constants(nt, v[j].name)) continue;
    int ext = sp_streq(v[j].how, "extend"), asked = -1;
    for (int i = 0; i < nv; i++) {
      if (v[i].word <= v[j].word || !sp_streq(v[i].how, ext ? "extend" : "include") || !cmw_below(nt, v[i].hdr, kn)) continue;
      /* (one of a module that includes M: M's own word goes ahead of it, under the global, so M comes with the superclass
         or with that word, and never with the module) */
      int through = !sp_streq(v[i].name, v[j].name);
      if (through) {
        /* (an extend of such a module brings the copies whatever the class's own word did: left as it was) */
        if (ext || !cmw_includes(v, nv, nt, v[i].name, v[j].name, 0) || cmw_has_above(v, nv, nt, v[i].hdr, v[i].word, v[i].how, v[j].name) || !cmx_plain_module(nt, v[i].name) || cmw_redefined(nt, v[i].hdr, v[j].name) ||
            (asked >= 0 ? asked : (asked = cmw_super_asked(nt, v[j].name)))) continue;
      }
      char g[48];
      snprintf(g, sizeof g, "$__spinel_cmx_%d", v[j].word);
      if (!nt_int(nt, v[j].word, "cmx_flag", 0)) {
        nt_node_set_int(nt, v[j].word, "cmx_flag", 1);
        cmx_put(nt, v[j].list, v[j].word, 1, ast_gvar_write(nt, g, nt_new_node(nt, "TrueNode")));
      }
      int un = fwd_new_node_like(nt, v[i].word, "UnlessNode"), w = v[i].word;
      if (through) {
        w = nt_clone_subtree(nt, v[j].word);
        nt_node_set_int(nt, w, "cmx_flag", 0);
      }
      int st = ast_stmts(nt, &w, 1);
      nt_node_set_ref(nt, un, "predicate", ast_gvar_read(nt, g));
      nt_node_set_ref(nt, un, "statements", st);
      if (through) {
        cmx_put(nt, v[i].list, v[i].word, 0, un);
        changed = 1;
        continue;
      }
      int bn = 0; const int *b = nt_arr(nt, v[i].list, "body", &bn);
      int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
      for (int q = 0; q < bn; q++) nb[q] = b[q] == w ? un : b[q];
      nt_node_set_arr(nt, v[i].list, "body", nb, bn);
      free(nb);
      v[i].list = st;
      changed = 1;
    }
  }
  free(v);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
/* Does the own body of a module name prepend the module mod (NULL: any), in a word under no condition ahead of node before? */
static int cmw_prepends(const NodeTable *nt, const char *name, const char *mod, int before) {
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    const char *hn = class_def_bare_name(nt, m);
    if (name && (!hn || !sp_streq(hn, name))) continue;
    int list = class_def_body(nt, m), bn = 0;
    const int *b = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      if (nt_kind(nt, b[i]) != NK_CallNode || nt_ref(nt, b[i], "receiver") >= 0 || b[i] >= before || !nt_name_is(nt, b[i], SYM_PREPEND)) continue;
      int an = 0; const int *av = nt_call_args(nt, b[i], &an);
      for (int k = 0; k < an; k++)
        if (nt_kind(nt, av[k]) == NK_ConstantReadNode && (!mod || sp_streq(nt_str(nt, av[k], "name"), mod))) return 1;
    }
  }
  return 0;
}
/* The mixin word of statement st: st itself, or the one statement of `word if c`, where c asks nothing of the class
   whose body it stands in (no self, no call without a receiver); -1 */
static int cmw_word_of(NodeTable *nt, int st) {
  if (cmw_how(nt, st)) return st;
  NodeKind k = nt_kind(nt, st);
  if ((k != NK_IfNode && k != NK_UnlessNode) || nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause") >= 0) return -1;
  int sb = nt_ref(nt, st, "statements"), bn = 0, pr = nt_ref(nt, st, "predicate"), n = 0, ok = 1;
  const int *b = sb >= 0 ? nt_arr(nt, sb, "body", &bn) : NULL;
  if (bn != 1 || !cmw_how(nt, b[0])) return -1;
  int *ids = nt_subtree_ids(nt, &pr, 1, &n);
  for (int i = 0; i < n && ok; i++) {
    NodeKind q = nt_kind(nt, ids[i]);
    ok = q != NK_SelfNode && !(q == NK_CallNode && nt_ref(nt, ids[i], "receiver") < 0) && q != NK_LocalVariableWriteNode;
  }
  free(ids);
  return ok ? b[0] : -1;
}
/* Does a body of the module name mix a module in, or does any statement of header m where m is given? */
static int cmw_mixes(const NodeTable *nt, const char *name, int m) {
  static const NodeKind hdrs[] = { NK_ModuleNode, NK_ClassNode };
  for (int h = 0; h < 2; h++) NT_FOREACH_KIND(nt, hdrs[h], o) {
    const char *on = class_def_bare_name(nt, o);
    int bn = 0; const int *b = (m >= 0 ? o == m : on && sp_streq(on, name)) ? nt_arr(nt, class_def_body(nt, o), "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (nt_kind(nt, b[i]) == NK_CallNode && nt_str(nt, b[i], "name") && is_mixin_call(nt_str(nt, b[i], "name"))) return 1;
  }
  return 0;
}
static void cmw_list_edit(NodeTable *nt, int list, int drop, int add, int at, int after) {
  int bn = 0, n = 0; const int *b = nt_arr(nt, list, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  for (int i = 0; i < bn; i++) {
    if (b[i] == at && !after) nb[n++] = add;
    if (b[i] != drop) nb[n++] = b[i];
    if (b[i] == at && after) nb[n++] = add;
  }
  nt_node_set_arr(nt, list, "body", nb, n);
  free(nb);
}
/* The two words in two bodies of a class, `class K; prepend A; end; class K; prepend P; end`: st, P's word or the
   condition around it, stands in list, the body of tops[u]. Where the statements between the words run none of the
   program's code, P's word goes ahead of A's, or, where P itself is written between them, A's word right behind P's.
   A mixin between that brings modules of its own, and one in another class, which may be a subclass that asks what K
   has, leave the words as they are. */
static int cmw_order_reopened(NodeTable *nt, const int *tops, int u, int list, int st, int w, int hooks) {
  const char *kn = class_def_bare_name(nt, tops[u]), *how = cmw_how(nt, w), *p = cmx_named(nt, w);
  int bn = 0, others = 0, pdef = 0; const int *b = nt_arr(nt, list, "body", &bn);
  if (!kn || !cmx_plain_module(nt, p)) return 0;
  int j = 0;
  while (j < bn && b[j] != st) j++;
  for (int t = u; t >= 0; t--) {
    const char *tn = nt_is_class_or_mod_kind(nt_kind(nt, tops[t])) ? class_def_bare_name(nt, tops[t]) : NULL;
    if (tn && sp_streq(tn, kn)) {
      int l = class_def_body(nt, tops[t]), n = 0;
      if (l >= 0 && nt_kind(nt, l) != NK_StatementsNode) return 0;
      b = l >= 0 ? nt_arr(nt, l, "body", &n) : NULL;
      for (int i = (t == u ? j : n) - 1; i >= 0; i--) {
        const char *hi = cmw_how(nt, b[i]), *a = hi ? cmx_named(nt, b[i]) : NULL;
        if (hi && t < u && sp_streq(hi, how) && cmw_prepends(nt, p, a, w)) {
          if (!cmx_plain_module(nt, a) || (pdef && others)) return 0;
          int at = b[i];
          if (pdef) { cmw_list_edit(nt, list, -1, at, st, 1); cmw_list_edit(nt, l, at, -1, -1, 0); }
          else { cmw_list_edit(nt, l, -1, st, at, 0); cmw_list_edit(nt, list, st, -1, -1, 0); }
          return 1;
        }
        int vn = 0;   /* (`private def x`) */
        const int *va = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 && visibility_of_name(nt_str(nt, b[i], "name")) ? nt_call_args(nt, b[i], &vn) : NULL;
        if (va && vn == 1 && nt_kind(nt, va[0]) == NK_DefNode) continue;
        if (!mo_inert_body_stmt(nt, b[i], hooks) || (hi && (sp_streq(a, p) || cmw_mixes(nt, a, -1)))) return 0;
        const char *wn = !hi && nt_kind(nt, b[i]) == NK_CallNode ? nt_str(nt, b[i], "name") : NULL;
        if (wn && is_mixin_call(wn)) return 0;   /* (of two modules) */
        others |= hi && sp_streq(hi, how);
      }
      continue;
    }
    if (!enum_order_inert(nt, tops[t], hooks)) return 0;
    if (tn && sp_streq(tn, p)) pdef = 1;
    else if (tn && cmw_mixes(nt, tn, tops[t])) return 0;
  }
  return 0;
}
/* `prepend A; prepend P` where P's body prepends A: P comes with A in front of it, and CRuby, which finds A in the
   class's chain, puts P right behind it. That is the chain of `prepend P; prepend A`, so P's word moves ahead of A's,
   past definitions and mixins alone, with the condition it stands under (cmw_word_of). include and extend likewise,
   and the arguments of `include P, A`, which mix in from the last, trade places. */
int desugar_mixin_brought_order(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const NodeKind hdrs[] = { NK_ClassNode, NK_ModuleNode };
  int brings = cmw_prepends(nt, NULL, NULL, nt->count), changed = 0;
  for (int h = 0; brings && h < 2; h++) NT_FOREACH_KIND(nt, hdrs[h], m) {
    int list = class_def_body(nt, m), bn = 0;
    const int *b = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &bn) : NULL;
    for (int j = 0; j < bn; j++) {
      int w = cmw_word_of(nt, b[j]);
      const char *how = w >= 0 ? cmw_how(nt, w) : NULL;
      if (!how) {   /* include P, A */
        const char *nm = nt_kind(nt, b[j]) == NK_CallNode && nt_ref(nt, b[j], "receiver") < 0 && nt_ref(nt, b[j], "block") < 0 ? nt_str(nt, b[j], "name") : NULL;
        int an = 0; const int *av = nm && is_mixin_call(nm) ? nt_call_args(nt, b[j], &an) : NULL;
        if (an != 2 || nt_kind(nt, av[0]) != NK_ConstantReadNode || nt_kind(nt, av[1]) != NK_ConstantReadNode) continue;
        const char *p = nt_str(nt, av[0], "name"), *a = nt_str(nt, av[1], "name");
        if (!cmw_prepends(nt, p, a, b[j]) || !cmx_plain_module(nt, p) || !cmx_plain_module(nt, a)) continue;
        int sw[2] = { av[1], av[0] };
        nt_node_set_arr(nt, nt_ref(nt, b[j], "arguments"), "arguments", sw, 2);
        changed = 1;
        continue;
      }
      const char *p = cmx_named(nt, w);
      int to = -1;
      for (int i = j - 1; i >= 0; i--) {
        const char *hi = cmw_how(nt, b[i]);
        if (hi ? sp_streq(hi, how) && cmw_prepends(nt, p, cmx_named(nt, b[i]), w) && cmx_plain_module(nt, cmx_named(nt, b[i])) : 0) to = i;
        else if (!hi && nt_kind(nt, b[i]) != NK_DefNode) break;
      }
      if (to < 0) {   /* (A's word in an earlier body) */
        NT_FOREACH_KIND(nt, NK_StatementsNode, tl) {
          int tn = 0, u = 0; const int *ts = nt_arr(nt, tl, "body", &tn);
          while (u < tn && ts[u] != m) u++;
          if (u == tn) continue;
          if (cmw_order_reopened(nt, ts, u, list, b[j], w, mo_program_hooks(nt))) {
            changed = 1;
            b = nt_arr(nt, list, "body", &bn);
            if (j >= bn || nt_kind(nt, b[j]) == NK_NONE || cmw_word_of(nt, b[j]) != w) j--;   /* (the word has left this body) */
          }
          break;
        }
        continue;
      }
      if (to < 0 || !cmx_plain_module(nt, p)) continue;
      int *nb = sp_xmalloc(sizeof(int) * (size_t)bn), n = 0;
      for (int q = 0; q < bn; q++) { if (q == to) nb[n++] = b[j]; if (q != j) nb[n++] = b[q]; }
      nt_node_set_arr(nt, list, "body", nb, bn);
      free(nb);
      b = nt_arr(nt, list, "body", &bn);
      changed = 1;
    }
  }
  return changed;
}
/* A Math function a method of a `module Math` reopening makes private or public when it runs
   (`def self.hide = private_class_method(:cbrt)`), where no def of the program's has the name: the word sets a
   flag of the name (`$__spinel_mvis_cbrt`) and answers Math, and each `Math.cbrt(x)` raises CRuby's
   NoMethodError while the flag is set, its arguments read first; `Math.respond_to?(:cbrt)` reads it. */
typedef struct { char **names; int n; } MvisSet;
static int mvis_has(const MvisSet *m, const char *nm) {
  for (int i = 0; nm && i < m->n; i++) if (sp_streq(m->names[i], nm)) return 1;
  return 0;
}
static int mvis_is_math(const NodeTable *nt, int n) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NONE;
  return (k == NK_ConstantReadNode || (k == NK_ConstantPathNode && nt_ref(nt, n, "parent") < 0)) &&
         sp_streq(nt_str(nt, n, "name"), "Math");
}
static int mvis_word(const NodeTable *nt, int n) {
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") >= 0 || nt_ref(nt, n, "block") >= 0) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (!nm || !(sp_streq(nm, "private_class_method") || sp_streq(nm, "public_class_method"))) return 0;
  int an = 0; const int *av = nt_call_args(nt, n, &an);
  if (!an) return 0;
  for (int i = 0; i < an; i++) {
    if (nt_kind(nt, av[i]) != NK_SymbolNode || !is_math_fn_name(nt_str(nt, av[i], "value"))) return 0;
  }
  return 1;
}
/* the words in defs under node (in_def: inside one), and the names of the program's `def self.m` of Math */
static void mvis_scan(const NodeTable *nt, int n, int in_def, int depth, int **words, int *nw, int *cap, MvisSet *own) {
  if (n < 0 || depth > 512) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return;
  if (k == NK_DefNode) {
    if (nt_ref(nt, n, "receiver") >= 0 && own->n < 4096) own->names[own->n++] = sp_xstrdup(nt_str(nt, n, "name"));
    in_def = 1;
  }
  if (in_def && mvis_word(nt, n)) {
    SP_VEC_ENSURE(*words, *cap, *nw + 1, 8);
    (*words)[(*nw)++] = n;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch);) mvis_scan(nt, ch, in_def, depth + 1, words, nw, cap, own);
}
int mvis_if(NodeTable *nt, int pred, int then_v, int else_v) {
  int ifn = nt_new_node(nt, "IfNode"), ts = ast_stmts(nt, &then_v, 1), es = ast_stmts(nt, &else_v, 1), el = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, el, "statements", es);
  nt_node_set_ref(nt, ifn, "predicate", pred);
  nt_node_set_ref(nt, ifn, "statements", ts);
  nt_node_set_ref(nt, ifn, "subsequent", el);
  return ifn;
}
static void mvis_flag(char *g, size_t cap, const char *nm) { snprintf(g, cap, "$__spinel_mvis_%s", nm); }
int desugar_math_runtime_vis(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, *words = NULL, nw = 0, cap = 0, changed = 0;
  MvisSet own = { sp_xmalloc(sizeof(char *) * 4096), 0 }, set = { sp_xmalloc(sizeof(char *) * 64), 0 };
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ModuleNode || !mvis_is_math(nt, nt_ref(nt, id, "constant_path"))) continue;
    int body = nt_ref(nt, id, "body"), ch;
    if (body < 0) continue;
    for (NtChildIter it = nt_children(nt, body); nt_child_next(nt, &it, &ch);) mvis_scan(nt, ch, 0, 0, &words, &nw, &cap, &own);
  }
  for (int i = 0; i < nw; i++) {
    int an = 0; const int *av = nt_call_args(nt, words[i], &an);
    for (int j = 0; j < an; j++) {
      const char *nm = nt_str(nt, av[j], "value");
      if (mvis_has(&own, nm)) goto skip_word;
    }
    for (int j = 0; j < an; j++) {
      const char *nm = nt_str(nt, av[j], "value");
      if (!mvis_has(&set, nm) && set.n < 64) set.names[set.n++] = sp_xstrdup(nm);
    }
    /* the word: each flag written, then Math */
    {
      int pub = sp_streq(nt_str(nt, words[i], "name"), "public_class_method");
      int *st = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
      for (int j = 0; j < an; j++) {
        char g[160]; mvis_flag(g, sizeof g, nt_str(nt, av[j], "value"));
        st[j] = ast_gvar_write(nt, g, nt_new_node(nt, pub ? "FalseNode" : "TrueNode"));
      }
      st[an] = ast_const_read(nt, "Math");
      int body = ast_stmts(nt, st, an + 1);
      free(st);
      nt_node_reset_keep_loc(nt, words[i], "ParenthesesNode");
      nt_node_set_ref(nt, words[i], "body", body);
      changed = 1;
    }
    skip_word:;
  }
  /* the calls on Math of a flagged name */
  for (int id = 0; set.n && id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id) ||
        !mvis_is_math(nt, nt_ref(nt, id, "receiver"))) continue;
    const char *nm = nt_str(nt, id, "name");
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    int resp = nm && sp_streq(nm, "respond_to?") && an >= 1 && an <= 2 && nt_kind(nt, av[0]) == NK_SymbolNode &&
               mvis_has(&set, nt_str(nt, av[0], "value"));
    if (!resp && !mvis_has(&set, nm)) continue;
    for (int j = 0; j < an; j++) {
      NodeKind ak = nt_kind(nt, av[j]);
      if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) goto skip_call;
    }
    {
      char g[160], nmb[128];
      snprintf(nmb, sizeof nmb, "%s", resp ? nt_str(nt, av[0], "value") : nm);
      mvis_flag(g, sizeof g, nmb);
      int clone = nt_clone_subtree(nt, id);
      int *st = sp_xmalloc(sizeof(int) * (size_t)(an + 1)), ns = 0;
      if (resp) {
        /* (include_all answers true either way) */
        int ia = an == 2 ? av[1] : -1;
        int priv = ast_gvar_read(nt, g);
        int pred = ia >= 0 ? nt_clone_subtree(nt, ia) : -1;
        int ans = pred >= 0 ? mvis_if(nt, pred, nt_new_node(nt, "TrueNode"), mvis_if(nt, priv, nt_new_node(nt, "FalseNode"), clone))
                            : mvis_if(nt, priv, nt_new_node(nt, "FalseNode"), clone);
        st[ns++] = ans;
      }
      else {
        int cargs = nt_ref(nt, clone, "arguments"), ca = 0;
        const int *cav = cargs >= 0 ? nt_arr(nt, cargs, "arguments", &ca) : NULL;
        int *reads = sp_xmalloc(sizeof(int) * (size_t)(ca + 1));
        for (int j = 0; j < ca; j++) {
          char ln[64]; snprintf(ln, sizeof ln, "__mvis_%d_%d", id, j);
          st[ns++] = ast_lvar_write(nt, ln, cav[j]);
          reads[j] = ast_lvar_read(nt, ln);
        }
        if (cargs >= 0) nt_node_set_arr(nt, cargs, "arguments", reads, ca);
        free(reads);
        char msg[256]; snprintf(msg, sizeof msg, "private method '%s' called for module Math", nmb);
        int ea[2] = { ast_str(nt, msg), ast_sym(nt, nmb) };
        int exc = ast_call(nt, ast_const_read(nt, "NoMethodError"), "new", ast_args(nt, ea, 2));
        int rz = ast_call(nt, -1, "raise", ast_args(nt, &exc, 1));
        st[ns++] = mvis_if(nt, ast_gvar_read(nt, g), rz, clone);
      }
      int body = ast_stmts(nt, st, ns);
      free(st);
      nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
      nt_node_set_ref(nt, id, "body", body);
      changed = 1;
    }
    skip_call:;
  }
  for (int i = 0; i < own.n; i++) free(own.names[i]);
  for (int i = 0; i < set.n; i++) free(set.names[i]);
  free(own.names); free(set.names); free(words);
  return changed;
}
/* `public_class_method :new` in a class body that may not run (under an `if`), or that a call in a method may run ahead
   of, where the program's `class Class` has a private `new` every class inherits: the word sets a flag of the class
   (`$__spinel_newvis_Hash`), and each `Hash.new(x)` is `flag ? Hash.__send__(:new, x) : Hash.new(x)`, the second private
   as the inherited method is (CRuby's NoMethodError, or the class's method_missing). */
/* Does the program's one `class Class` body hold a private `def new`, and no other word or def of the name? */
static int nvis_class_new_private(const NodeTable *nt, int n0) {
  int found = 0;
  for (int id = 0; id < n0; id++) {
    const char *cn = nt_kind(nt, id) == NK_ClassNode ? class_def_bare_name(nt, id) : NULL;
    if (!cn || !sp_streq(cn, "Class")) continue;
    int body = nt_ref(nt, id, "body"), bn = 0, sect = BVIS_PUBLIC;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      int wd = kr_worded_def(nt, bb[i]), d = nt_kind(nt, bb[i]) == NK_DefNode ? bb[i] : wd, an = 0;
      const char *nm = nt_str(nt, bb[i], "name");
      int vis = nt_kind(nt, bb[i]) == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 && nm ? visibility_of_name(nm) : 0;
      if (d >= 0) {
        if (nt_ref(nt, d, "receiver") >= 0 || !nt_name_is(nt, d, SYM_NEW)) continue;
        if (found++ || (wd >= 0 ? vis : sect) != BVIS_PRIVATE) return 0;
        continue;
      }
      if (!vis) return 0;
      nt_call_args(nt, bb[i], &an);
      if (an) return 0;
      sect = vis;
    }
  }
  return found == 1;
}
/* The class whose body holds statement n, K of a top-level `class K`, with *cond set where the statement may not run;
   NULL for any other place */
static const char *nvis_body_class(const NodeTable *nt, const int *par, int n, int *cond) {
  const char *k = NULL;
  for (int p = par[n]; p >= 0; p = par[p]) {
    switch (nt_kind(nt, p)) {
      case NK_StatementsNode: case NK_ProgramNode: case NK_BeginNode: break;
      case NK_ClassNode:
        if (k || !(k = class_def_bare_name(nt, p))) return NULL;
        break;
      case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_CaseNode: case NK_WhenNode: *cond = 1; break;
      default: return NULL;
    }
  }
  return k;
}
static int nvis_names_new(const NodeTable *nt, int call) {
  int an = 0; const int *av = nt_call_args(nt, call, &an);
  for (int i = 0; i < an; i++) if (sp_streq(an_literal_name(nt, av[i]), "new")) return 1;
  return 0;
}
/* Is K named by nothing but its own headers and calls on it, none of which asks after `new` otherwise, with no singleton
   `new` and no subclass; *late where a call of its `new` stands in a def or a block */
static int nvis_class_plain(const NodeTable *nt, const int *par, int n0, const char *k, int *late) {
  for (int id = 0; id < n0; id++) {
    NodeKind nk = nt_kind(nt, id);
    const char *nm = nt_str(nt, id, "name");
    if (nk == NK_DefNode && nt_ref(nt, id, "receiver") >= 0 && nt_name_is(nt, id, SYM_NEW)) return 0;
    if (nk == NK_SingletonClassNode) return 0;
    if (!nm || !sp_streq(nm, k)) continue;
    if (nk != NK_ConstantReadNode) {
      if (nt_kind_is_constant(nk) || nt_is_write_kind(nk)) return 0;
      continue;
    }
    int p = par[id], cond = 0;
    if (p >= 0 && nt_kind(nt, p) == NK_ClassNode && nt_ref(nt, p, "constant_path") == id) {
      if (par[p] < 0 || !nvis_body_class(nt, par, nt_ref(nt, p, "body") >= 0 ? nt_ref(nt, p, "body") : id, &cond)) return 0;
      continue;
    }
    if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != id || nt_safe_nav(nt, p)) return 0;
    if (!nt_name_is(nt, p, SYM_NEW)) {
      const char *cn = nt_str(nt, p, "name");
      if (nvis_names_new(nt, p) && !(cn && (sp_streq(cn, "send") || sp_streq(cn, "__send__")))) return 0;
      continue;
    }
    for (int q = par[p]; q >= 0; q = par[q])
      if (nt_kind(nt, q) == NK_DefNode || nt_is_block_kind(nt_kind(nt, q))) *late = 1;
  }
  return 1;
}
/* (every `K.new` in the arm where the word has not run is Class's private one: the first raises, so none asks again,
   and a chain of nested ones is copied once a level. One in a block or a def runs later, so it still asks, unless
   `all`) */
static void nvis_mark_shut(NodeTable *nt, int n, const char *k, int all) {
  if (!all && (nt_kind(nt, n) == NK_DefNode || nt_is_block_kind(nt_kind(nt, n)))) return;
  int r = nt_kind(nt, n) == NK_CallNode && nt_name_is(nt, n, SYM_NEW) ? nt_ref(nt, n, "receiver") : -1;
  if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && sp_streq(nt_str(nt, r, "name"), k)) nt_node_set_int(nt, n, "nvis_shut", 1);
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) nvis_mark_shut(nt, ch, k, all);
}
int desugar_inherited_new_words(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, *par = NULL;
  if (!nvis_class_new_private(nt, n0)) return 0;
  par = an_parent_map(nt);
  MvisSet seen = { sp_xmalloc(sizeof(char *) * 64), 0 };
  for (int w0 = 0; w0 < n0 && seen.n < 64; w0++) {
    int cond = 0, late = 0, ok = 1;
    const char *k = nt_kind(nt, w0) == NK_CallNode && sp_streq(nt_str(nt, w0, "name"), "public_class_method")
                    ? nvis_body_class(nt, par, w0, &cond) : NULL;
    /* (builtins that answer `new` by a singleton method of their own) */
    static const char *const own_new[] = { "String", "Array", "Struct", "Proc", "Thread", "Ractor", "IO", "File", "TracePoint", NULL };
    if (!k || str_in(k, own_new) || mvis_has(&seen, k)) continue;
    k = seen.names[seen.n++] = sp_xstrdup(k);
    ok = nvis_class_plain(nt, par, n0, k, &late);
    /* (a word the program defines itself is no builtin's) */
    NT_FOREACH_KIND(nt, NK_DefNode, d) if (sp_streq(nt_str(nt, d, "name"), "public_class_method")) ok = 0;
    NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) {
      const char *ln = an_literal_name(nt, nt_ref(nt, d, "new_name"));
      if (ln && sp_streq(ln, "public_class_method")) ok = 0;
    }
    NT_FOREACH_KIND(nt, NK_CallNode, d) {
      const char *dn = nt_str(nt, d, "name");
      int an = 0; const int *av = nt_call_args(nt, d, &an);
      if (!an || !dn || !(sp_streq(dn, "alias_method") || sp_streq(dn, "define_method") || sp_streq(dn, "define_singleton_method"))) continue;
      /* (a name made at run time is left to the builtin word, as elsewhere) */
      const char *ln = an_literal_name(nt, av[0]);
      if (ln && sp_streq(ln, "public_class_method")) ok = 0;
    }
    /* the class's words on `new`: each a public_class_method of it alone */
    int *words = sp_xmalloc(sizeof(int) * (size_t)n0), nw = 0;
    for (int id = 0; id < n0 && ok; id++) {
      const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
      if (!nm || !crv_word_name(nm)) continue;
      int cd = 0, an = 0;
      const char *bk = nvis_body_class(nt, par, id, &cd);
      const int *av = nt_call_args(nt, id, &an);
      if (bk && !sp_streq(bk, k)) continue;
      if (!nvis_names_new(nt, id) && crv_lits(nt, av, 0, an)) continue;
      if (!bk || !sp_streq(nm, "public_class_method") || nt_ref(nt, id, "receiver") >= 0 || an != 1) { ok = 0; break; }
      cond |= cd;
      words[nw++] = id;
    }
    char g[160];
    if (ok && nw && (cond || late) && snprintf(g, sizeof g, "$__spinel_newvis_%s", k) < (int)sizeof g) {
      for (int i = 0; i < nw; i++) {
        int st[2] = { ast_gvar_write(nt, g, nt_new_node(nt, "TrueNode")), nt_new_node(nt, "SelfNode") };
        int body = ast_stmts(nt, st, 2);
        nt_node_reset_keep_loc(nt, words[i], "ParenthesesNode");
        nt_node_set_ref(nt, words[i], "body", body);
      }
      /* (the clones too: a call among another's arguments) */
      for (int id = 0; id < nt->count; id++) {
        int r = nt_kind(nt, id) == NK_CallNode && nt_name_is(nt, id, SYM_NEW) && !nt_int(nt, id, "nvis_shut", 0)
                ? nt_ref(nt, id, "receiver") : -1;
        if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !sp_streq(nt_str(nt, r, "name"), k)) continue;
        int open = nt_clone_subtree(nt, id), shut = nt_clone_subtree(nt, id), an = 0;
        nvis_mark_shut(nt, shut, k, 0);
        nvis_mark_shut(nt, id, k, 1);   /* (what the clones leave behind) */
        const int *av = nt_call_args(nt, open, &an);
        int *nv = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
        for (int i = 0; i < an; i++) nv[i + 1] = av[i];
        nv[0] = ast_sym(nt, "new");
        nt_node_set_str(nt, open, "name", "__send__");
        nt_node_set_ref(nt, open, "arguments", ast_args(nt, nv, an + 1));
        free(nv);
        int pick = mvis_if(nt, ast_gvar_read(nt, g), open, shut);
        int body = ast_stmts(nt, &pick, 1);
        nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
        nt_node_set_ref(nt, id, "body", body);
      }
      changed = 1;
    }
    free(words);
  }
  for (int i = 0; i < seen.n; i++) free(seen.names[i]);
  free(seen.names); free(par);
  return changed;
}
/* `K.class_eval { |k| ... }` on a constant: the block's one parameter is the class, so the parameter goes and
   the block sets the local to K first (class_exec and module_exec,
   with no arguments, give it nil); the eval then takes the block as one with none. Not where the program
   defines a method of the name (a class_eval of its own may yield anything). */
static int ebs_program_defines(const NodeTable *nt, int n0, const char *nm) {
  for (int i = 0; i < n0; i++)
    if (nt_kind(nt, i) == NK_DefNode && sp_streq(nt_str(nt, i, "name"), nm)) return 1;
  return 0;
}
int desugar_eval_block_self_param(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    int recv = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1;
    if (recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv))) continue;
    const char *nm = nt_str(nt, id, "name");
    /* (class_exec and module_exec pass their own arguments, not the class: with none, the parameter is nil) */
    if (!nm || !is_class_eval_family(nm) || (ebs_program_defines(nt, n0, nm) && !nt_int(nt, id, "oce_builtin", 0))) continue;
    int exec = sp_streq(nm, "class_exec") || sp_streq(nm, "module_exec");
    int an = 0; (void)nt_call_args(nt, id, &an);
    int blk = nt_ref(nt, id, "block");
    if (an || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
    int bp = nt_ref(nt, blk, "parameters");
    int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
    if (ps < 0) continue;
    int rn = 0; const int *rq = nt_arr(nt, ps, "requireds", &rn);
    int on = 0, pn2 = 0, kn = 0, ln = 0;
    nt_arr(nt, ps, "optionals", &on); nt_arr(nt, ps, "posts", &pn2); nt_arr(nt, ps, "keywords", &kn); nt_arr(nt, bp, "locals", &ln);
    if (rn != 1 || on || pn2 || kn || ln || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 ||
        nt_ref(nt, ps, "block") >= 0 || nt_kind(nt, rq[0]) != NK_RequiredParameterNode) continue;
    const char *pname = nt_str(nt, rq[0], "name");
    if (!pname) continue;
    char pn[128]; snprintf(pn, sizeof pn, "%s", pname);
    int body = nt_ref(nt, blk, "body");
    {
      if (body >= 0 && (nt_kind(nt, body) != NK_StatementsNode || !nt_arr(nt, body, "body", NULL))) continue;
      /* (the constant itself, not self: a reopened builtin's self is its reopening's class) */
      int kv = exec ? nt_new_node(nt, "NilNode") : nt_clone_subtree(nt, recv);
      /* (`::K`: inside a reopening of K, a bare K names the reopening) */
      if (!exec && nt_kind(nt, recv) == NK_ConstantReadNode) {
        int top = nt_new_node(nt, "ConstantPathNode");
        nt_copy_loc(nt, top, recv);
        nt_node_set_str(nt, top, "name", nt_str(nt, recv, "name"));
        nt_node_set_ref(nt, top, "parent", -1);
        kv = top;
      }
      int w = ast_lvar_write(nt, pn, kv);
      if (body >= 0) nt_arr_prepend(nt, body, "body", w);
      else nt_node_set_ref(nt, blk, "body", ast_stmts(nt, &w, 1));
    }
    nt_node_set_ref(nt, blk, "parameters", -1);
    changed = 1;
  }
  return changed;
}
/* Does the program give the root (Object, Kernel or BasicObject), its top level, or a module, which the root may
   include, an instance method mname? The one that a call ahead of the class_eval reaches. */
static int mo_root_defines(const NodeTable *nt, const int *par, const char *mname) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (nt_ref(nt, d, "receiver") >= 0 || nt_int(nt, d, "node_bi", 0) || !sp_streq(nt_str(nt, d, "name"), mname)) continue;
    int p = d < nt->count ? par[d] : -1;
    while (p >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, p)) && nt_kind(nt, p) != NK_ProgramNode) p = par[p];
    if (p < 0 || nt_kind(nt, p) == NK_ProgramNode || nt_kind(nt, p) == NK_ModuleNode) return 1;
    const char *cn = nt_is_class_or_mod_kind(nt_kind(nt, p)) ? class_def_name(nt, p) : NULL;
    if (cn && (sp_streq(cn, "Object") || sp_streq(cn, "Kernel") || sp_streq(cn, "BasicObject"))) return 1;
  }
  return 0;
}
/* Does the program ask whether instances have mname in a way that reads no version slot? A call with a name known
   only when it runs counts. respond_to? of a written name asks the slot. */
static int mo_presence_asked(const NodeTable *nt, const char *mname) {
  static const char *const one[] = { "method_defined?", "public_method_defined?", "instance_method",
    "public_instance_method", "public_method", "respond_to?", NULL };
  static const char *const lists[] = { "methods", "public_methods", "instance_methods", "public_instance_methods", NULL };
  NT_FOREACH_KIND(nt, NK_DefinedNode, q) {
    int v = nt_ref(nt, q, "value");
    while (v >= 0 && nt_kind(nt, v) == NK_ParenthesesNode) {
      int n = 0, b = nt_ref(nt, v, "body");
      const int *st = b >= 0 ? nt_arr(nt, b, "body", &n) : NULL;
      v = n == 1 ? st[0] : -1;
    }
    if (v >= 0 && nt_kind(nt, v) == NK_CallNode && sp_streq(nt_str(nt, v, "name"), mname)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, q) {
    const char *qn = nt_str(nt, q, "name");
    if (!qn || nt_int(nt, q, "node_bi", 0)) continue;
    int an = 0, k = 0, args = nt_ref(nt, q, "arguments");
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    int sent = sp_streq(qn, "send") || sp_streq(qn, "__send__") || sp_streq(qn, "public_send");
    if (sent && an) { qn = sym_or_str_literal_read(nt, av[0]); k = 1; }
    if (!qn) continue;
    for (int i = 0; lists[i]; i++) if (sp_streq(qn, lists[i])) return 1;
    if (sp_streq(qn, "method") && an > k && !sym_or_str_literal_read(nt, av[k])) return 1;
    for (int i = 0; one[i]; i++) {
      if (!sp_streq(qn, one[i]) || an <= k) continue;
      const char *asked = sym_or_str_literal_read(nt, av[k]);
      if (!asked || (sp_streq(asked, mname) && (sent || !sp_streq(qn, "respond_to?")))) return 1;
    }
  }
  return 0;
}
static int mo_has_optional(const NodeTable *nt, int d) {
  int ps = nt_ref(nt, d, "parameters"), n = 0;
  if (ps < 0) return 0;
  nt_arr(nt, ps, "optionals", &n);
  if (n > 0) return 1;
  const int *kw = nt_arr(nt, ps, "keywords", &n);
  for (int i = 0; i < n; i++) if (nt_kind(nt, kw[i]) == NK_OptionalKeywordParameterNode) return 1;
  return 0;
}
/* Has another def of d's name an optional parameter too? One Object method would give both one default. */
static int mo_default_shared(const NodeTable *nt, int d) {
  if (!mo_has_optional(nt, d)) return 0;
  const char *mn = nt_str(nt, d, "name");
  NT_FOREACH_KIND(nt, NK_DefNode, e) {
    if (e != d && nt_ref(nt, e, "receiver") < 0 && !nt_int(nt, e, "node_bi", 0) &&
        sp_streq(nt_str(nt, e, "name"), mn) && mo_has_optional(nt, e)) return 1;
  }
  return 0;
}
/* Is d's name also defined under a condition? Such defs share a dispatcher, which a version slot does not reach. */
static int mo_defined_conditionally(const NodeTable *nt, const int *par, int d) {
  const char *mn = nt_str(nt, d, "name");
  NT_FOREACH_KIND(nt, NK_DefNode, e) {
    const char *base = nt_str(nt, e, "cond_base");
    if (e == d || e >= nt->count || nt_ref(nt, e, "receiver") >= 0 || nt_int(nt, e, "node_bi", 0)) continue;
    if (nt_pass_flag(nt, e, NT_PF_COND_ARM) && base && sp_streq(base, mn)) return 1;
    if (!sp_streq(nt_str(nt, e, "name"), mn)) continue;
    for (int p = par[e]; p >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, p)); p = par[p]) {
      NodeKind k = nt_kind(nt, p);
      if (k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_AndNode || k == NK_OrNode) return 1;
    }
  }
  return 0;
}
/* Can g's new method d go to Object, behind its version slot? Not one that g or Object has already: the calls ahead
   of the class_eval are the builtin's. */
static int mo_bce_can_hoist_def(const NodeTable *nt, const int *par, const char *g, int d) {
  const char *mn = nt_str(nt, d, "name");
  return mn && !is_object_method_name(mn) && !builtin_owns_instance_method(g, mn) &&
         !builtin_answers_ahead_of(g, mn, "Object") && !mo_root_defines(nt, par, mn) &&
         !mo_default_shared(nt, d) && !mo_defined_conditionally(nt, par, d);
}
/* ...and none where the program asks for one of the names that a class_eval of a builtin defines: a def moved for one
   call would answer the question about another's. */
static int mo_bce_names_asked(Compiler *c, const NodeTable *nt, int n0) {
  int *calls = NULL, n = an_calls_named_if(c, is_class_eval_family, n0, &calls), asked = 0;
  for (int q = 0; q < n && !asked; q++) {
    int recv = nt_ref(nt, calls[q], "receiver"), blk = nt_ref(nt, calls[q], "block");
    if (recv < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !mo_guard_class(nt_str(nt, recv, "name"))) continue;
    int body = nt_ref(nt, blk, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn && !asked; i++)
      asked = nt_kind(nt, bb[i]) == NK_DefNode && nt_str(nt, bb[i], "name") && mo_presence_asked(nt, nt_str(nt, bb[i], "name"));
  }
  free(calls);
  return asked;
}

/* The empty reopening gives a builtin exception class a place for
   singleton methods. Instance methods need their own visibility checks
   before the class_eval runs. */
static int bce_exception_singletons(const NodeTable *nt, int recv, int body) {
  if (nt_kind(nt, recv) != NK_ConstantReadNode || nt_kind(nt, body) != NK_StatementsNode) return 0;
  const char *name = nt_str(nt, recv, "name");
  if (!name || !is_builtin_exception_name(name)) return 0;
  int n = 0;
  const int *bb = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, bb[i]) != NK_DefNode || nt_kind(nt, nt_ref(nt, bb[i], "receiver")) != NK_SelfNode) return 0;
  return n > 0;
}
int desugar_builtin_class_eval(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, asked = -1;
  changed |= bce_unwrap_defs(c, n0);
  int *par = an_build_parent_index(nt, n0);
  if (!par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ProgramNode) continue;
    int stmts = nt_ref(nt, id, "statements"), bn = 0;
    const int *bb = stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", &bn) : NULL;
    if (!bn) continue;
    int *nb = sp_xmalloc(sizeof(int) * (size_t)bn), any = 0;
    int *gone = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), sizeof(int));   /* the statements the reopenings replaced */
    for (int i = 0; i < bn; i++) {
      nb[i] = bce_rewrite_stmt(nt, bb[i]);
      any |= nb[i] != bb[i];
      if (nb[i] != bb[i] && bb[i] < n0) gone[bb[i]] = 1;
    }
    if (any) { nt_node_set_arr(nt, stmts, "body", nb, bn); changed = 1; bb = nt_arr(nt, stmts, "body", &bn); }
    free(nb);
    /* ...and one that stands as a value, or inside a method or a block, takes the reopening to the program's start and
       is the Symbol of its last def, as the call's value is (`x = String.class_eval do def hi = 1 end`) */
    {
      int *calls = NULL, ncalls = an_calls_named_if(c, is_class_eval_family, n0, &calls);
      int *hoist = sp_xmalloc(sizeof(int) * (size_t)(ncalls > 0 ? ncalls : 1)), nh = 0;
      for (int q = 0; q < ncalls; q++) {
        int st = calls[q], is_mod = 0, an = 0, blk = nt_ref(nt, st, "block");
        if (nt_kind(nt, st) != NK_CallNode || gone[st] || nt_safe_nav(nt, st)) continue;
        int file = st;   /* (another file's call is that file's to take, but for a super's, which stays the builtin's) */
        while (file >= 0 && nt_kind(nt, file) != NK_ProgramNode) file = par[file];
        if (file != id && !(blk >= 0 && enum_def_supers(nt, blk))) continue;
        (void)nt_call_args(nt, st, &an);
        if (an || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0 || an_block_captures(nt, blk, 0)) continue;
        int recv = nt_ref(nt, st, "receiver");
        int body = nt_ref(nt, blk, "body"), bn2 = 0;
        int exc = !bce_target(nt, recv, &is_mod);
        if (exc && !bce_exception_singletons(nt, recv, body)) continue;
        int in_def = bce_in_method_body(c, st);
        if (exc && !in_def) continue;
        if (in_def) changed |= bce_drop_undef_before_def(nt, body);
        const int *bb2 = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn2) : NULL;
        if (!bn2 || nt_kind(nt, bb2[bn2 - 1]) != NK_DefNode || !nt_str(nt, bb2[bn2 - 1], "name")) continue;
        int ok = 1;
        for (int i = 0; i < bn2 && ok; i++) ok = bce_definition(nt, bb2[i]);
        if (!ok) continue;
        /* ...but one of defs alone in a method body stays where it runs, as on a class of the program's
           (class_eval_reopen_class), which places each def at the call: the reopening taken to the start is an empty
           one, for the builtin's class */
        int defs_only = in_def, singleton_only = 1, instance_only = 1;
        for (int i = 0; i < bn2 && defs_only; i++) {
          int rv = nt_ref(nt, bb2[i], "receiver");
          if (rv < 0) singleton_only = 0;
          else instance_only = 0;
          defs_only = nt_kind(nt, bb2[i]) == NK_DefNode && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode);
        }
        /* These reopenings move instance methods to Object. The call
           enables the methods together and returns the last def's name. */
        const char *gname = nt_str(nt, recv, "name");
        int can_hoist = defs_only && instance_only && mo_guard_class(gname);
        /* (nor a class whose reopening desugar_builtin_reopen_methods passes over) */
        if (can_hoist && ((sp_streq(gname, "Proc") && mo_proc_aliases_builtin(nt, n0)) || mo_program_owns(c, nt, n0, gname)))
          can_hoist = 0;
        for (int i = 0; i < bn2 && can_hoist; i++)
          can_hoist = mo_bce_can_hoist_def(nt, par, gname, bb2[i]);
        if (can_hoist && asked < 0) asked = mo_bce_names_asked(c, nt, n0);
        if (asked > 0) can_hoist = 0;
        if (can_hoist) {
          int *run = sp_xmalloc(sizeof(int) * (size_t)(bn2 + 1));
          for (int i = 0; i < bn2; i++) {
            int d = bb2[i];
            char mark[48];
            mo_slot_var(gname, nt_str(nt, d, "name"), mark, sizeof mark);
            int ver = d + 1;
            nt_node_set_str(nt, d, "mo_cond_mark", mark);
            nt_node_set_int(nt, d, "mo_cond_ver", ver);
            int wk = fwd_new_node_like(nt, st, "GlobalVariableWriteNode");
            nt_node_set_str(nt, wk, "name", mark);
            nt_pass_flag_set(nt, wk, NT_PF_DISP_MADE);
            nt_node_set_ref(nt, wk, "value", ast_int(nt, ver));
            run[i] = wk;
          }
          int last = bb2[bn2 - 1];
          int rn = bce_reopening(nt, st, recv, 0, body);
          if (rn < 0) { free(run); continue; }
          hoist[nh++] = rn;
          int sym = fwd_new_node_like(nt, last, "SymbolNode");
          nt_node_set_str(nt, sym, "value", nt_str(nt, last, "name"));
          run[bn2] = sym;
          int list = fwd_new_node_like(nt, st, "StatementsNode");
          nt_node_set_arr(nt, list, "body", run, bn2 + 1);
          free(run);
          nt_node_reset_keep_loc(nt, st, "ParenthesesNode");
          nt_node_set_ref(nt, st, "body", list);
          changed = 1;
          continue;
        }
        if (defs_only) {
          for (int i = 0; i < bn2; i++)
            if (nt_ref(nt, bb2[i], "receiver") >= 0)
              nt_node_set_int(nt, bb2[i], "bce_class_self", 1);
          int empty = nt_new_node(nt, "StatementsNode");
          /* desugar_builtin_reopen_methods drops an empty reopening of
             these classes. Keep the class for the singleton defs at st. */
          if (empty >= 0 && singleton_only && mo_guard_class(nt_str(nt, recv, "name"))) {
            int keep = fwd_new_node_like(nt, st, "NilNode");
            nt_node_set_arr(nt, empty, "body", &keep, 1);
          }
          int rn0 = empty >= 0 ? bce_reopening(nt, st, recv, is_mod, empty) : -1;
          if (rn0 >= 0) { hoist[nh++] = rn0; changed = 1; }
          nt_node_set_int(nt, st, "bce_in_def", 1);   /* (desugar_builtin_reopen_self_calls: its defs' bare calls) */
          continue;
        }
        int rn = bce_reopening(nt, st, recv, is_mod, body);
        if (rn < 0) continue;
        char dn[256];
        snprintf(dn, sizeof dn, "%s", nt_str(nt, bb2[bn2 - 1], "name"));
        nt_node_reset_keep_loc(nt, st, "SymbolNode");
        nt_node_set_str(nt, st, "value", dn);
        hoist[nh++] = rn;
        changed = 1;
      }
      free(calls);
      if (nh) nt_arr_splice(nt, stmts, "body", 0, 0, hoist, nh);
      free(hoist);
      bb = nt_arr(nt, stmts, "body", &bn);
    }
    free(gone);
    for (int i = 0; i < bn; i++) {
      int st = bb[i], is_mod = 0;
      if (nt_kind(nt, st) != NK_ModuleNode || !bce_target(nt, nt_ref(nt, st, "constant_path"), &is_mod) || !is_mod) continue;
      changed |= bce_dm_defs(nt, nt_ref(nt, st, "body"));
    }
  }
  free(par);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* Is st one of the statements a class_eval block declares methods with? */
static int ceb_declares(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_DefNode || k == NK_AliasMethodNode || k == NK_UndefNode) return 1;
  const char *n = k == NK_CallNode && nt_ref(nt, st, "receiver") < 0 ? nt_str(nt, st, "name") : NULL;
  return n && (visibility_of_name(n) || is_alias_method_name(n) || is_define_method_name(n) ||
               is_attr_decl_reader(n) || is_attr_decl_writer(n) || is_mixin_call(n));
}
/* Is st `next if c` or `break unless c`, with no value or nil? */
static int ceb_guard_jump(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k != NK_IfNode && k != NK_UnlessNode) return 0;
  if (nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause") >= 0) return 0;
  int s = nt_ref(nt, st, "statements"), n = 0, ac = 0;
  const int *b = s >= 0 ? nt_arr(nt, s, "body", &n) : NULL;
  if (n != 1 || (nt_kind(nt, b[0]) != NK_NextNode && nt_kind(nt, b[0]) != NK_BreakNode)) return 0;
  const int *av = nt_call_args(nt, b[0], &ac);
  return !ac || (ac == 1 && nt_kind(nt, av[0]) == NK_NilNode);
}
/* The block body's statements with each guard jump turned into its opposite
   condition around the statements after it */
static void ceb_skip_rest(NodeTable *nt, int stmts) {
  int n = 0;
  const int *b = nt_arr(nt, stmts, "body", &n);
  int i = 0;
  while (i < n && !ceb_guard_jump(nt, b[i])) i++;
  if (i == n) return;
  int *kept = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(kept, b, sizeof(int) * (size_t)n);
  int g = kept[i], pred = nt_ref(nt, g, "predicate"), is_if = nt_kind(nt, g) == NK_IfNode;
  int rest = i + 1 < n ? nt_new_node(nt, "StatementsNode") : -1;
  if (rest >= 0) {
    nt_node_set_arr(nt, rest, "body", kept + i + 1, n - i - 1);
    ceb_skip_rest(nt, rest);
    nt_node_reset_keep_loc(nt, g, is_if ? "UnlessNode" : "IfNode");
    nt_node_set_ref(nt, g, "predicate", pred);
    nt_node_set_ref(nt, g, "statements", rest);
    nt_node_set_int(nt, g, "ceb_skip", 1);
  }
  else kept[i] = pred;   /* (nothing to skip: the condition runs) */
  nt_node_set_arr(nt, stmts, "body", kept, i + 1);
  free(kept);
}
/* Does the subtree name method_missing or respond_to_missing?, as a def or
   as a Symbol? A def of either is not yet conditional (a block with a guard
   jump ahead of one is left as written) */
static NtWalkAction ceb_missing_name(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  const char *n = k == NK_DefNode ? nt_str(nt, id, "name") : k == NK_SymbolNode ? nt_str(nt, id, "value") : NULL;
  if (!n || !(is_method_missing_method(n) || sp_streq(n, RESPOND_TO_MISSING_NAME))) return NT_WALK_CONTINUE;
  *(int *)ud = 1;
  return NT_WALK_STOP;
}
/* each guard jump nests the statements after it one level deeper, and the
   compiler's work grows faster than the depth */
enum { CEB_MAX_GUARDS = 8 };
/* A `next` guard does not compile where it is not rewritten, so what a
   rewritten one skips is refused to the questions that would answer as if it
   had run: a query or send by a name known at run time, unless the receiver
   is proven unrelated to the block's target. */
typedef struct {
  ANameHash targets;   /* the classes and modules the blocks run on */
  ANameHash skipped;   /* the names of the defs they skip */
  int any;             /* a target or a mixin the source does not name */
  int found;           /* a skipped declaration */
} CebNext;

typedef struct { const char *from, *to; } CebEdge;

static int ceb_edge_cmp(const void *a, const void *b) {
  return strcmp(((const CebEdge *)a)->from, ((const CebEdge *)b)->from);
}

static const char *ceb_const_name(const NodeTable *nt, int id) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(nt, id);
  return nt_is_const_ref_kind(k) ? nt_str(nt, id, "name") : NULL;
}

/* The names the targets reach by superclass and mixin into `reach`, the
   classes and modules the program declares into `declared`. tg->any is set
   where the source cannot tell. */
static void ceb_reach(const NodeTable *nt, CebNext *tg, ANameHash *reach, ANameHash *declared) {
  CebEdge *e = NULL;
  int ne = 0, cap = 0, nq = 0, qcap = 0;
  const char **q = NULL;
  int *owner = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
#define CEB_REACH(nm) do { if (!anh_has(reach, nm)) { anh_add(reach, nm); SP_VEC_ENSURE(q, qcap, nq + 1, 8); q[nq++] = (nm); } } while (0)
  for (int id = 0; id < nt->count; id++) owner[id] = -1;
  /* each call's enclosing class or module body */
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    const char *cn = ceb_const_name(nt, nt_ref(nt, id, "constant_path"));
    if (!cn) { tg->any = 1; continue; }
    anh_add(declared, cn);
    int body = nt_ref(nt, id, "body"), n = 0;
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++) owner[b[i]] = id;
    int sup = k == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
    if (sup < 0) continue;
    const char *sn = ceb_const_name(nt, sup);
    if (sn) { SP_VEC_ENSURE(e, cap, ne + 1, 8); e[ne++] = (CebEdge){ sn, cn }; }
    else CEB_REACH(cn);
  }
  for (int id = 0; id < nt->count; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    if (is_send_family(nm) && ac >= 1 && nt_is_str_or_sym_kind(nt_kind(nt, av[0]))) {
      const char *s = an_literal_name(nt, av[0]);
      if (s && is_mixin_call(s)) tg->any = 1;
      continue;
    }
    if (!is_mixin_call(nm)) continue;
    int rv = nt_ref(nt, id, "receiver");
    const char *to = rv >= 0 && nt_kind(nt, rv) != NK_SelfNode ? ceb_const_name(nt, rv)
                     : owner[id] >= 0 ? ceb_const_name(nt, nt_ref(nt, owner[id], "constant_path")) : NULL;
    for (int i = 0; i < ac; i++) {
      const char *from = ceb_const_name(nt, av[i]);
      if (from && to) { SP_VEC_ENSURE(e, cap, ne + 1, 8); e[ne++] = (CebEdge){ from, to }; }
      else if (from) { SP_VEC_ENSURE(e, cap, ne + 1, 8); e[ne++] = (CebEdge){ from, "" }; }
      else if (to) CEB_REACH(to);
      else tg->any = 1;
    }
  }
  if (ne) qsort(e, (size_t)ne, sizeof *e, ceb_edge_cmp);
  for (int i = 0; i < tg->targets.n; i++) CEB_REACH(tg->targets.key[i]);
  /* (a constant that names no declared module, `M = Mo; include M`, may be any) */
  for (int i = 0; i < ne; i++)
    if (!anh_has(declared, e[i].from) && !builtin_class_id(e[i].from) && !is_builtin_module_name(e[i].from)) {
      if (e[i].to[0]) CEB_REACH(e[i].to); else tg->any = 1;
    }
  for (int at = 0; at < nq; at++) {
    int lo = 0, hi = ne;
    while (lo < hi) { int mid = (lo + hi) / 2; if (strcmp(e[mid].from, q[at]) < 0) lo = mid + 1; else hi = mid; }
    for (; lo < ne && sp_streq(e[lo].from, q[at]); lo++) {
      if (e[lo].to[0]) CEB_REACH(e[lo].to); else tg->any = 1;
    }
  }
#undef CEB_REACH
  free(e); free(q); free(owner);
}

/* May `new` of a class be the program's own: a def or a name "new", or a
   definer or a constant change by a name known at run time? */
static int ceb_new_touched(const NodeTable *nt) {
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *s = k == NK_DefNode ? nt_str(nt, id, "name") : k == NK_SymbolNode ? nt_str(nt, id, "value")
                    : k == NK_StringNode ? nt_str(nt, id, "content") : NULL;
    if (s && sp_streq(s, "new")) return 1;
    const char *nm = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    if (!nm) continue;
    if (sp_streq(nm, "const_set") || sp_streq(nm, "remove_const")) return 1;
    if (!is_define_method_name(nm) && !is_alias_method_name(nm)) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    if (ac && !nt_is_str_or_sym_kind(nt_kind(nt, av[0]))) return 1;
  }
  return 0;
}

/* Is the receiver a literal, with no builtin class or module reached, or
   `X.new` of a class written with `class` that no target reaches? */
static int ceb_unrelated_recv(const NodeTable *nt, int recv, const ANameHash *reach, const ANameHash *classes,
                              int literals, int news) {
  if (recv < 0) return 0;
  NodeKind k = nt_kind(nt, recv);
  if (k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_ArrayNode ||
      k == NK_HashNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode || k == NK_RangeNode)
    return literals;
  if (!news || k != NK_CallNode || !sp_streq(nt_str(nt, recv, "name"), "new")) return 0;
  int x = nt_ref(nt, recv, "receiver");
  const char *cn = x >= 0 && nt_kind(nt, x) == NK_ConstantReadNode ? nt_str(nt, x, "name") : NULL;
  return cn && anh_has(classes, cn) && !anh_has(reach, cn);
}

static void ceb_refuse_reflection(NodeTable *nt, CebNext *tg) {
  ANameHash reach = {0}, declared = {0}, classes = {0};
  ceb_reach(nt, tg, &reach, &declared);
  static const char *const roots[] = { "Object", "Kernel", "BasicObject", "Module", "Class", NULL };
  for (int i = 0; roots[i]; i++) tg->any |= anh_has(&reach, roots[i]);
  int literals = 1, news = !ceb_new_touched(nt);
  for (int i = 0; i < reach.n; i++)
    if (builtin_class_id(reach.key[i]) || is_builtin_module_name(reach.key[i])) literals = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *cn = ceb_const_name(nt, nt_ref(nt, k, "constant_path"));
    if (cn) anh_add(&classes, cn);
  }
  /* (a constant written otherwise may name another class) */
  int nk; const NodeKind *kinds = elab_const_write_kinds(&nk);
  for (int q = 0; q < nk; q++) {
    if (kinds[q] == NK_ClassNode || kinds[q] == NK_ModuleNode) continue;
    int m; const int *ids = nt_nodes_of_kind(nt, kinds[q], &m);
    for (int j = 0; j < m; j++) {
      int tn = nt_ref(nt, ids[j], "target");
      const char *w = nt_str(nt, tn >= 0 ? tn : ids[j], "name");
      if (w && anh_has(&classes, w)) news = 0;
    }
  }
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    if (!nm) continue;
    int pq = is_method_presence_query(nm);
    int ac; const int *av = nt_call_args(nt, id, &ac);
    int hit = pq >= 2;
    if (ac >= 1 && (pq == 1 || is_send_family(nm) || is_method_object_maker(nm))) {
      NodeKind ak = nt_kind(nt, av[0]);
      const char *v = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") :
                      ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      hit |= !v || (is_instance_method_name(nm) && anh_has(&tg->skipped, v));
    }
    if (hit && (tg->any || !ceb_unrelated_recv(nt, nt_ref(nt, id, "receiver"), &reach, &classes, literals, news)))
      cdef_refuse(nt, id, "cond_def_reflect");
  }
  anh_free(&reach); anh_free(&declared); anh_free(&classes);
}
/* May the compiler decide the condition itself, and so compile the guard
   as written: `defined?`, a presence question, a RUBY_ constant? */
static NtWalkAction ceb_folded_cond(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  const char *n = k == NK_CallNode || k == NK_ConstantReadNode ? nt_str(nt, id, "name") : NULL;
  size_t len = n ? strlen(n) : 0;
  int folded = k == NK_DefinedNode ||
               (k == NK_ConstantReadNode && n && strncmp(n, "RUBY_", 5) == 0) ||
               (k == NK_CallNode && n && (is_method_presence_query(n) || sp_streq(n, "block_given?") ||
                                          (len > 9 && sp_streq(n + len - 9, "_defined?"))));
  if (!folded) return NT_WALK_CONTINUE;
  *(int *)ud = 1;
  return NT_WALK_STOP;
}
/* Does a guard of the block body `next`? */
static int ceb_has_next(const NodeTable *nt, const int *sb, int sn) {
  for (int j = 0; j < sn; j++) {
    if (!ceb_guard_jump(nt, sb[j])) continue;
    int s = nt_ref(nt, sb[j], "statements"), n = 0;
    const int *b = nt_arr(nt, s, "body", &n);
    if (nt_kind(nt, b[0]) == NK_NextNode) return 1;
  }
  return 0;
}
/* `C.class_eval do next if c; def a = 1 end`, run as a statement of a class
   body or the top level -> `do unless c; def a = 1 end end`: the block's
   definitions move into the class's body, where a jump has no block to leave */
int desugar_class_eval_guard_jump(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  CebNext tg = {0};
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ProgramNode && k != NK_ClassNode && k != NK_ModuleNode) continue;
    int stmts = nt_ref(nt, id, k == NK_ProgramNode ? "statements" : "body"), n = 0;
    if (stmts < 0 || nt_kind(nt, stmts) != NK_StatementsNode) continue;
    nt_arr(nt, stmts, "body", &n);
    for (int i = 0; i < n; i++) {
      int m = 0, st = nt_arr(nt, stmts, "body", &m)[i], an = 0;
      if (nt_kind(nt, st) != NK_CallNode || !nt_name_has(nt, st, BN_CLASS_EVAL_FAMILY)) continue;
      int blk = nt_ref(nt, st, "block");
      (void)nt_call_args(nt, st, &an);
      if (an || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) continue;
      int body = nt_ref(nt, blk, "body"), sn = 0;
      const int *sb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &sn) : NULL;
      int decl = 0, jumps = 0, missing = 0, folded = 0;
      for (int j = 0; j < sn; j++) {
        if (ceb_guard_jump(nt, sb[j])) nt_walk_preorder(nt, nt_ref(nt, sb[j], "predicate"), ceb_folded_cond, &folded);
        decl |= ceb_declares(nt, sb[j]);
        if (jumps) nt_walk_preorder(nt, sb[j], ceb_missing_name, &missing);
        jumps += ceb_guard_jump(nt, sb[j]);
      }
      /* (what compiles as written stays so: a `break` alone, a condition the compiler decides) */
      if (!decl || !jumps || jumps > CEB_MAX_GUARDS || missing || folded || !ceb_has_next(nt, sb, sn) ||
          an_user_defines_method(c, nt_str(nt, st, "name"))) continue;
      {
        int rv = nt_ref(nt, st, "receiver");
        const char *on = rv >= 0 && nt_kind(nt, rv) != NK_SelfNode ? ceb_const_name(nt, rv)
                         : k != NK_ProgramNode ? ceb_const_name(nt, nt_ref(nt, id, "constant_path")) : NULL;
        for (int j = 0, past = 0; j < sn; j++) {
          if (past && ceb_declares(nt, sb[j])) {
            if (nt_kind(nt, sb[j]) == NK_DefNode) anh_add(&tg.skipped, nt_str(nt, sb[j], "name"));
            if (on) anh_add(&tg.targets, on); else tg.any = 1;
            tg.found = 1;
          }
          past |= ceb_guard_jump(nt, sb[j]);
        }
      }
      ceb_skip_rest(nt, body);
      changed = 1;
    }
  }
  if (tg.found) ceb_refuse_reflection(nt, &tg);
  anh_free(&tg.targets); anh_free(&tg.skipped);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* A top-level `K.class_eval do ... end` on a class or module K of the
   program, declared at the top level ahead of it, whose block runs other
   statements than definitions (`$g = 1`, `attr_accessor :n`, a call) ->
   `class K; class_eval do ... end; end`: the block runs where the call
   stands, with self K, as a class_eval on the body's own class does in
   that body (class_eval_reopen_class). Only where the two read alike: the
   block takes no parameter, reads no local from outside it, and holds no
   constant or class variable write, no class or module, no `yield`,
   `return` or `super` outside a def, and no constant read of a name some
   class or module body defines (which the body would look up in K first,
   where the block looks it up from the top level). */
typedef struct { const char **names; int nn; const char **top; int ntop; int bad; } CebScan;
static NtWalkAction ceb_scan(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  CebScan *s = ud;
  NodeKind k = nt_kind(nt, id);
  switch (k) {
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOperatorWriteNode:
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
  case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode:
  case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode: case NK_ClassVariableOrWriteNode:
  case NK_ClassVariableAndWriteNode: case NK_ClassVariableOperatorWriteNode: case NK_ClassVariableTargetNode:
    s->bad = 1;
    return NT_WALK_STOP;
  case NK_ConstantReadNode: {
    const char *cn = nt_str(nt, id, "name");
    for (int i = 0; cn && i < s->nn; i++)
      if (sp_streq(cn, s->names[i])) { s->bad = 1; return NT_WALK_STOP; }
    /* (a name defined nowhere: NameError's message names the scope the
       lookup started in) */
    /* (or a value the runtime defines, ARGV, ENV, STDOUT) */
    int known = cn && (builtin_class_id(cn) || is_builtin_module_name(cn) || is_runtime_const_name(cn));
    for (int i = 0; cn && !known && i < s->ntop; i++) known = sp_streq(cn, s->top[i]);
    if (!known) { s->bad = 1; return NT_WALK_STOP; }
    return NT_WALK_CONTINUE;
  }
  default:
    return NT_WALK_CONTINUE;
  }
}
typedef struct { int bad; } CebJump;
static NtWalkAction ceb_jump(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) return NT_WALK_SKIP;
  if (k == NK_ReturnNode || k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode) {
    ((CebJump *)ud)->bad = 1;
    return NT_WALK_STOP;
  }
  return NT_WALK_CONTINUE;
}
/* The class and module headers of a program by full name: by[] runs over the nodes, whose `at` is one more than the place
   of the top-level statement each stands in, through class and module bodies alone */
typedef struct { ANameHash paths; ANameIndex by; int *at; } CebHeads;
static void ceb_heads(Compiler *c, CebHeads *h, int n0, const int *stmts, int n) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  char path[512];
  h->at = sp_xcalloc((size_t)n0 + 1, sizeof *h->at);
  for (int j = 0; j < n; j++) if (stmts[j] < n0) h->at[stmts[j]] = j + 1;
  for (int q = 0; par && q < n0; q++) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, q)) || !dmu_class_path(nt, par, q, path, sizeof path)) continue;
    int top = q;
    while (!h->at[top] && par[top] >= 0 && nt_kind(nt, par[top]) == NK_StatementsNode && par[par[top]] >= 0 &&
           nt_is_class_or_mod_kind(nt_kind(nt, par[par[top]]))) top = par[par[top]];
    if (!h->at[top]) continue;
    h->at[q] = h->at[top];
    if (!anh_has(&h->paths, path)) anh_add(&h->paths, sp_xstrdup(path));
    ani_add(&h->by, h->paths.key[anh_find(&h->paths, path)], q);
  }
  ani_sort(&h->by);
}
static void ceb_heads_free(CebHeads *h) {
  ani_free(&h->by);
  anh_free_owned(&h->paths);
  free(h->at);
  h->at = NULL;
}
/* Does a header of path recv's full name stand in one of the first n statements: 1 for a module's, 0 for a class's, -1
   for none */
static int ceb_path_opened(const NodeTable *nt, const CebHeads *h, int recv, int n) {
  char want[512];
  if (!nt_const_path_text(nt, recv, want, sizeof want, 0, NULL)) return -1;
  for (int e = ani_first(&h->by, want); e < h->by.n && sp_streq(h->by.e[e].name, want); e++)
    if (h->at[h->by.e[e].v] <= n) return nt_kind(nt, h->by.e[e].v) == NK_ModuleNode;
  return -1;
}
int desugar_class_eval_block_stmts(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  const int *par = NULL;
  const char **names = NULL, **top = NULL;
  int nn = -1, ntop = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_ProgramNode) continue;
    int stmts = nt_ref(nt, id, "statements"), bn = 0;
    const int *bb0 = stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", &bn) : NULL;
    if (!bn) continue;
    int *bb = sp_xmalloc(sizeof(int) * (size_t)bn), any = 0;
    CebHeads heads = {0};
    memcpy(bb, bb0, sizeof(int) * (size_t)bn);
    for (int i = 0; i < bn; i++) {
      int st = bb[i], an = 0;
      if (nt_kind(nt, st) != NK_CallNode || nt_safe_nav(nt, st) || !nt_name_has(nt, st, BN_CLASS_EVAL_FAMILY)) continue;
      int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
      (void)nt_call_args(nt, st, &an);
      if (an || recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv)) || !nt_str(nt, recv, "name")) continue;
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0 || an_block_captures(nt, blk, 0)) continue;
      int path = nt_kind(nt, recv) == NK_ConstantPathNode;
      const char *kn = nt_str(nt, recv, "name");
      if (path && !heads.at) ceb_heads(c, &heads, n0, bb, bn);
      int is_mod = path ? ceb_path_opened(nt, &heads, recv, i) : -1;
      for (int j = 0; j < i && !path; j++) {
        NodeKind jk = nt_kind(nt, bb[j]);
        int cp = nt_is_class_or_mod_kind(jk) ? nt_ref(nt, bb[j], "constant_path") : -1;
        if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode && sp_streq(nt_str(nt, cp, "name"), kn)) is_mod = jk == NK_ModuleNode;
        /* (`K = Class.new do ... end` and its kin, which a `class K` reopens as well) */
        if (jk == NK_ConstantWriteNode && sp_streq(nt_str(nt, bb[j], "name"), kn))
          is_mod = class_def_opens_frame(nt, bb[j]) ? class_def_is_module(nt, bb[j]) : -1;
      }
      /* (a builtin class or module, which a reopening reopens too, whether or not the program reopens it ahead:
         `String.class_eval do def hi = 1; puts "e" end` was left a call, and no class_eval of a builtin's answers
         at run time) */
      int builtin = 0;
      { int bm = 0; if (!path && bce_target(nt, recv, &bm)) { is_mod = bm; builtin = 1; } }
      if (is_mod < 0) continue;
      int body = nt_ref(nt, blk, "body"), sn = 0;
      const int *sb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &sn) : NULL;
      if (!sn) continue;
      /* (a block of definitions alone is the reopening class_eval_reopen_class takes already) */
      int defs_only = 1;
      for (int k = 0; k < sn && defs_only; k++) {
        NodeKind sk = nt_kind(nt, sb[k]);
        defs_only = sk == NK_DefNode || (sk == NK_CallNode && nt_ref(nt, sb[k], "receiver") < 0 && nt_ref(nt, sb[k], "block") >= 0 &&
                                         is_define_method_name(nt_str(nt, sb[k], "name")));
      }
      if (defs_only) continue;
      /* (one with no definition or declaration in it is a value body, which
         desugar_class_eval_value runs as a lambda on K) */
      int decl = 0;
      for (int k = 0; k < sn && !decl; k++) {
        NodeKind sk = nt_kind(nt, sb[k]);
        const char *dn = sk == NK_CallNode && nt_ref(nt, sb[k], "receiver") < 0 ? nt_str(nt, sb[k], "name") : NULL;
        decl = nt_int(nt, sb[k], "ceb_skip", 0) || sk == NK_DefNode || sk == NK_AliasMethodNode || sk == NK_UndefNode ||
               (dn && (visibility_of_name(dn) || is_alias_method_name(dn) || is_define_method_name(dn) || is_method_removal_name(dn) ||
                       is_attr_name(dn) || is_mixin_call(dn)));
      }
      if (!decl || an_user_defines_method(c, nt_str(nt, st, "name"))) continue;
      if (nn < 0) {
        /* the constants a class or module body defines */
        par = comp_parent_map(c);
        nn = 0;
        names = sp_xmalloc(sizeof(char *) * (size_t)(n0 > 0 ? n0 : 1));
        top = sp_xmalloc(sizeof(char *) * (size_t)(n0 > 0 ? n0 : 1));
        for (int q = 0; par && q < n0; q++) {
          NodeKind qk = nt_kind(nt, q);
          const char *qn = NULL;
          if (qk == NK_ConstantWriteNode || qk == NK_ConstantOrWriteNode) qn = nt_str(nt, q, "name");
          else if (nt_is_class_or_mod_kind(qk)) {
            int cp = nt_ref(nt, q, "constant_path");
            qn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
          }
          if (!qn) continue;
          int nested = 0;
          for (int p = par[q]; p >= 0 && !nested; p = par[p]) nested = nt_is_class_or_mod_kind(nt_kind(nt, p));
          if (nested) names[nn++] = qn;
          else top[ntop++] = qn;
        }
      }
      CebScan sc = { names, nn, top, ntop, 0 };
      nt_walk_preorder(nt, body, ceb_scan, &sc);
      CebJump jp = { 0 };
      if (!sc.bad) nt_walk_preorder(nt, body, ceb_jump, &jp);
      if (sc.bad || jp.bad) continue;
      /* (a builtin's reopening takes the block's statements as its own body, which it runs as the block does
         under the checks above: a bare class_eval inside it registered no module def or attr_accessor) */
      if (builtin) {
        int rb = bce_reopening(nt, st, recv, is_mod, body);
        if (rb < 0) continue;
        bb[i] = rb;
        any = 1;
        continue;
      }
      int inner = nt_new_node(nt, "StatementsNode");
      if (inner < 0) continue;
      int rn = bce_reopening(nt, st, recv, is_mod, inner);
      if (rn < 0) continue;
      nt_node_set_ref(nt, st, "receiver", -1);
      nt_node_set_arr(nt, inner, "body", &st, 1);
      bb[i] = rn;
      any = 1;
    }
    if (any) { nt_node_set_arr(nt, stmts, "body", bb, bn); changed = 1; }
    ceb_heads_free(&heads);
    free(bb);
  }
  free(names);
  free(top);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* ---- a definition given from outside the class ----
 *
 *   K.define_method(:m) { ... }            -> K.class_eval { define_method(:m) { ... } }
 *   K.send(:attr_accessor, :v)             -> K.class_eval { attr_accessor :v }
 *   K.alias_method :new, :old              -> K.class_eval { alias_method :new, :old }
 *
 * A statement, in no block or method, on a constant that names a class or module of the program: the class_eval's block
 * keeps the scope it is written in, and the names are literals. */
/* The locals read or written under node, of a scope lv or more levels out, stand one block deeper */
void odf_deepen(NodeTable *nt, int node, int lv) {
  if (node < 0 || nt_is_class_mod_def_kind(nt_kind(nt, node))) return;
  NodeKind k = nt_kind(nt, node);
  int dp = k == NK_LocalVariableReadNode || k == NK_LocalVariableTargetNode || nt_is_lvar_write_kind(k) ? (int)nt_int(nt, node, "depth", -1) : -1;
  if (dp >= lv) nt_node_set_int(nt, node, "depth", dp + 1);
  if (k == NK_BlockNode || k == NK_LambdaNode) lv++;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) odf_deepen(nt, ch, lv);
}
/* Does call n define a method of its receiver's by a word of a class body's? Its arguments from *from on, or NULL */
static const char *odf_word(Compiler *c, int n, int *from) {
  const NodeTable *nt = c->nt;
  int an = 0, recv = nt_ref(nt, n, "receiver");
  if (recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv)) || nt_safe_nav(nt, n)) return NULL;
  const int *av = nt_call_args(nt, n, &an);
  const char *nm = an ? nt_str(nt, n, "name") : NULL;
  *from = nm && is_send_family(nm);
  if (*from) nm = an_user_defines_method(c, nm) ? NULL : sym_or_str_literal(nt, av[0]);
  if (!nm || an <= *from) return NULL;
  int dm = is_define_method_name(nm), blk = nt_ref(nt, n, "block");
  if (!(dm ? an == *from + 1 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode
           : blk < 0 && (is_alias_method_name(nm) ? an == *from + 2 : is_attr_reader_family(nm) || is_attr_writer_family(nm)))) return NULL;
  for (int i = *from; i < an; i++) if (!sym_or_str_literal(nt, av[i])) return NULL;
  return an_user_defines_method(c, nm) || an_user_defines_method(c, "class_eval") ? NULL : nm;
}
int desugar_outside_defs(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int *par = NULL;
  for (int id = 0; id < n0; id++) {
    int from, m = 0, out;
    const char *w = nt_kind(nt, id) == NK_CallNode ? odf_word(c, id, &from) : NULL;
    if (!w) continue;
    if (!par) {
      par = sp_xmalloc(sizeof(int) * (size_t)(n0 + 1));
      memcpy(par, comp_parent_map(c), sizeof(int) * (size_t)n0);
    }
    if (!ct_value_discarded(nt, par, id)) continue;
    for (out = par[id]; out >= 0; out = par[out]) {
      NodeKind k = nt_kind(nt, out);
      if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) break;
    }
    int recv = nt_ref(nt, id, "receiver"), bm = 0;
    if (out >= 0 || bce_target(nt, recv, &bm)) continue;
    int an = 0;
    const int *av0 = nt_call_args(nt, id, &an);
    int call = fwd_new_node_like(nt, id, "CallNode"), args = fwd_new_node_like(nt, id, "ArgumentsNode"), nb = fwd_new_node_like(nt, id, "BlockNode"),
        ss = fwd_new_node_like(nt, id, "StatementsNode"), blk = nt_ref(nt, id, "block");
    int *av = sp_xmalloc(sizeof(int) * (size_t)an);
    av0 = nt_call_args(nt, id, &an);
    memcpy(av, av0, sizeof(int) * (size_t)an);
    m = an - from;
    char word[32];
    snprintf(word, sizeof word, "%s", w);
    nt_node_set_arr(nt, args, "arguments", av + from, m);
    free(av);
    if (blk >= 0) odf_deepen(nt, blk, 0);
    nt_node_set_str(nt, call, "name", word);
    nt_node_set_ref(nt, call, "receiver", -1);
    nt_node_set_ref(nt, call, "arguments", args);
    nt_node_set_ref(nt, call, "block", blk);
    nt_node_set_arr(nt, ss, "body", &call, 1);
    nt_node_set_ref(nt, nb, "parameters", -1);
    nt_node_set_ref(nt, nb, "body", ss);
    nt_node_set_str(nt, id, "name", "class_eval");
    nt_node_set_ref(nt, id, "arguments", -1);
    nt_node_set_ref(nt, id, "block", nb);
    changed = 1;
  }
  free(par);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* ---- a class_eval of defs and accessors, in a class or module body ----
 *
 *   K.class_eval { def a = 1; attr_reader :c }  -> K.class_eval { def a = 1 }; K.class_eval { attr_reader :c }
 *
 * The defs alone are a reopening (class_eval_reopen_class) and the accessors a value body. At the top level the block
 * stands in an opening of K instead (desugar_class_eval_block_stmts). */
/* 1 for a def or a define_method of a literal name, 2 for an accessor word of literal names, 0 for another statement */
static int cemx_kind(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) == NK_DefNode) return nt_ref(nt, st, "receiver") < 0;
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0) return 0;
  const char *nm = nt_str(nt, st, "name");
  int an = 0, blk = nt_ref(nt, st, "block");
  const int *av = nt_call_args(nt, st, &an);
  if (!nm || !an) return 0;
  for (int i = 0; i < an; i++) if (!sym_or_str_literal(nt, av[i])) return 0;
  if (is_define_method_name(nm)) return an == 1 && nt_kind(nt, blk) == NK_BlockNode;
  return blk < 0 && (is_attr_reader_family(nm) || is_attr_writer_family(nm)) ? 2 : 0;
}
int desugar_class_eval_mixed(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  const char *own[] = { "attr_reader", "attr_writer", "attr_accessor", "attr", "define_method", "class_eval", "module_eval" };
  for (int list = 0; list < n0; list++) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, list)) || nt_kind(nt, class_def_body(nt, list)) != NK_StatementsNode) continue;
    int body = class_def_body(nt, list), n = 0;
    for (int i = 0; i < (nt_arr(nt, body, "body", &n), n); i++) {
      int st = nt_arr(nt, body, "body", &n)[i], sn = 0, an = 0, kinds = 0;
      if (nt_kind(nt, st) != NK_CallNode || !is_class_eval_family(nt_str(nt, st, "name")) || nt_safe_nav(nt, st)) continue;
      int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
      (void)nt_call_args(nt, st, &an);
      if (an || recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv)) || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) continue;
      int ss = nt_ref(nt, blk, "body");
      const int *sb0 = ss >= 0 && nt_kind(nt, ss) == NK_StatementsNode ? nt_arr(nt, ss, "body", &sn) : NULL;
      for (int k = 0; k < sn; k++) {
        int q = cemx_kind(nt, sb0[k]);
        kinds = q && kinds >= 0 ? kinds | q : -1;
      }
      if (kinds != 3) continue;
      for (int k = 0; k < 7; k++) if (an_user_defines_method(c, own[k])) return changed;
      int *sb = sp_xmalloc(sizeof(int) * (size_t)sn), *out = sp_xmalloc(sizeof(int) * (size_t)sn), no = 0;
      memcpy(sb, sb0, sizeof(int) * (size_t)sn);
      for (int k = 0; k < sn;) {
        int from = k, q = cemx_kind(nt, sb[k]);
        while (k < sn && cemx_kind(nt, sb[k]) == q) k++;
        int call = fwd_new_node_like(nt, st, "CallNode"), nb = fwd_new_node_like(nt, blk, "BlockNode"), rs = fwd_new_node_like(nt, ss, "StatementsNode");
        nt_node_set_arr(nt, rs, "body", sb + from, k - from);
        nt_node_set_ref(nt, nb, "parameters", -1);
        nt_node_set_ref(nt, nb, "body", rs);
        nt_node_set_str(nt, call, "name", nt_str(nt, st, "name"));
        nt_node_set_ref(nt, call, "receiver", nt_clone_subtree(nt, recv));
        nt_node_set_ref(nt, call, "arguments", -1);
        nt_node_set_ref(nt, call, "block", nb);
        out[no++] = call;
      }
      nt_arr_splice(nt, body, "body", i, 1, out, no);
      i += no - 1;
      free(sb); free(out);
      changed = 1;
    }
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* ---- a removal given from outside the class ----
 *
 *   K.undef_method :m                      -> class K; undef_method :m; end
 *   K.send(:remove_method, :m) if c        -> (class K; remove_method :m; end) if c
 *   K.class_eval { undef_method :m }       -> class K; undef_method :m; end
 *   K.singleton_class.remove_method :m     -> class << K; remove_method :m; end
 *
 * A statement of the top level, or of an `if` or `begin` there, on a class or module the program opens by that name:
 * the names are literals, so the opening reads no constant and no local that the call would find elsewhere. */
/* The names call n takes away by undef_method or remove_method of its receiver's, or by a send of one, from argument
   *from on: the word, or NULL */
static const char *orm_word(Compiler *c, int n, int *from) {
  const NodeTable *nt = c->nt;
  int an = 0;
  const int *av = nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "block") < 0 && !nt_safe_nav(nt, n) ? nt_call_args(nt, n, &an) : NULL;
  const char *nm = an ? nt_str(nt, n, "name") : NULL;
  *from = nm && is_send_family(nm);
  if (*from) nm = an_user_defines_method(c, nm) ? NULL : sym_or_str_literal(nt, av[0]);
  if (!nm || !is_method_removal_name(nm) || an <= *from || cb_program_defines(nt, nm, NULL) ||
      (is_undef_method_name(nm) && undef_method_own(nt, n))) return NULL;
  for (int i = *from; i < an; i++) if (!sym_or_str_literal(nt, av[i])) return NULL;
  return nm;
}
typedef struct { ANameHash cls, mod; int *par; } OrmHeads;
/* An empty opening of what receiver recv reads, a constant's class or module or its singleton_class: its body goes to
   *body; -1 where the program opens none by the name */
static int orm_opening(NodeTable *nt, const OrmHeads *h, int at, int recv, int *body) {
  int sg = nt_kind(nt, recv) == NK_CallNode && sp_streq(nt_str(nt, recv, "name"), "singleton_class") && nt_ref(nt, recv, "arguments") < 0 &&
           nt_ref(nt, recv, "block") < 0, bm = 0;
  if (sg) recv = nt_ref(nt, recv, "receiver");
  char path[512];
  if (recv < 0 || !nt_const_path_text(nt, recv, path, sizeof path, 0, NULL)) return -1;
  int is_mod = anh_has(&h->mod, path) ? 1 : anh_has(&h->cls, path) ? 0 : bce_target(nt, recv, &bm) ? bm : -1;
  if (is_mod < 0) return -1;
  *body = fwd_new_node_like(nt, at, "StatementsNode");
  if (!sg) return bce_reopening(nt, at, recv, is_mod, *body);
  int rn = fwd_new_node_like(nt, at, "SingletonClassNode");
  nt_node_set_ref(nt, rn, "expression", nt_clone_subtree(nt, recv));
  nt_node_set_ref(nt, rn, "body", *body);
  return rn;
}
/* `undef_method :m` alone, the statement call n (its arguments from `from`) stands for */
static int orm_removal(NodeTable *nt, int n, const char *word, int from) {
  int an = 0;
  char w[32];
  snprintf(w, sizeof w, "%s", word);
  const int *av0 = nt_call_args(nt, n, &an);
  int *av = sp_xmalloc(sizeof(int) * (size_t)an);
  memcpy(av, av0, sizeof(int) * (size_t)an);
  int call = fwd_new_node_like(nt, n, "CallNode"), args = fwd_new_node_like(nt, n, "ArgumentsNode");
  nt_node_set_arr(nt, args, "arguments", av + from, an - from);
  nt_node_set_str(nt, call, "name", w);
  nt_node_set_ref(nt, call, "receiver", -1);
  nt_node_set_ref(nt, call, "arguments", args);
  nt_node_set_ref(nt, call, "block", -1);
  nt_node_set_int(nt, n, "removal_moved", 1);   /* (out of the tree: oreu_removals) */
  free(av);
  return call;
}
static NtWalkAction orm_local_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) return NT_WALK_SKIP;
  return k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode || k == NK_NextNode || k == NK_BreakNode || k == NK_ReturnNode ?
         NT_WALK_STOP : NT_WALK_CONTINUE;
}
/* The statements call st, a class_eval whose block takes methods away among its statements, comes to: each run of the
   others keeps a class_eval of its own. Onto out; their count, or 0 where the block stays whole. */
static int orm_class_eval(Compiler *c, const OrmHeads *h, int st, int *out) {
  NodeTable *nt = (NodeTable *)c->nt;
  int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block"), n = 0, from, some = 0, body, no = 0;
  int list = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && nt_ref(nt, blk, "parameters") < 0 ? nt_ref(nt, blk, "body") : -1;
  if (list < 0 || nt_kind(nt, list) != NK_StatementsNode || an_user_defines_method(c, nt_str(nt, st, "name"))) return 0;
  const int *b0 = nt_arr(nt, list, "body", &n);
  for (int i = 0; i < n; i++) some += nt_kind(nt, b0[i]) == NK_CallNode && nt_ref(nt, b0[i], "receiver") < 0 && orm_word(c, b0[i], &from) != NULL;
  if (!some || (some < n && nt_walk_preorder(nt, list, orm_local_cb, NULL))) return 0;
  int *b = sp_xmalloc(sizeof(int) * (size_t)n), *run = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(b, b0, sizeof(int) * (size_t)n);
  for (int i = 0; i < n;) {
    int nr = 0;
    const char *w = NULL;
    while (i < n && !(w = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 ? orm_word(c, b[i], &from) : NULL)) run[nr++] = b[i++];
    if (nr) {
      int call = fwd_new_node_like(nt, st, "CallNode"), nb = fwd_new_node_like(nt, blk, "BlockNode"), ss = fwd_new_node_like(nt, list, "StatementsNode");
      nt_node_set_arr(nt, ss, "body", run, nr);
      nt_node_set_ref(nt, nb, "parameters", -1);
      nt_node_set_ref(nt, nb, "body", ss);
      nt_node_set_str(nt, call, "name", nt_str(nt, st, "name"));
      nt_node_set_ref(nt, call, "receiver", nt_clone_subtree(nt, recv));
      nt_node_set_ref(nt, call, "arguments", -1);
      nt_node_set_ref(nt, call, "block", nb);
      out[no++] = call;
    }
    for (nr = 0; i < n && (w = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 ? orm_word(c, b[i], &from) : NULL); i++)
      run[nr++] = orm_removal(nt, b[i], w, from);
    if (!nr) break;
    int rn = orm_opening(nt, h, st, recv, &body);
    if (rn < 0) { no = 0; break; }
    nt_node_set_arr(nt, body, "body", run, nr);
    out[no++] = rn;
  }
  free(b); free(run);
  return no;
}
/* The removals among the statements of `list`, which stands at the top level or in an `if` or `begin` there */
static int orm_list(Compiler *c, const OrmHeads *h, int list) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0, any = 0, changed = 0, no = 0;
  const int *b0 = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &n) : NULL;
  if (!n) return 0;
  int *b = sp_xmalloc(sizeof(int) * (size_t)n), *out = NULL, cap = 0;
  memcpy(b, b0, sizeof(int) * (size_t)n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, b[i]);
    int from, body, rn = -1, m = 1;
    if (k == NK_IfNode || k == NK_UnlessNode || k == NK_BeginNode) {
      static const char *const parts[] = { "statements", "subsequent", "else_clause", "rescue_clause", "ensure_clause" };
      for (int q = b[i], p = 0; p < 5; p++) {
        int s = nt_ref(nt, q, parts[p]);
        if (s >= 0 && nt_kind(nt, s) == NK_IfNode && p == 1) { q = s; p = -1; changed |= orm_list(c, h, nt_ref(nt, s, "statements")); continue; }
        changed |= orm_list(c, h, s >= 0 && nt_kind(nt, s) != NK_StatementsNode ? nt_ref(nt, s, "statements") : s);
      }
    }
    int recv = k == NK_CallNode ? nt_ref(nt, b[i], "receiver") : -1, bn = 0;
    if (recv >= 0 && ct_value_discarded(nt, h->par, b[i])) {
      int blk = nt_ref(nt, b[i], "block"), an = 0;
      const char *w = orm_word(c, b[i], &from);
      if (w && (rn = orm_opening(nt, h, b[i], recv, &body)) >= 0) {
        int call = orm_removal(nt, b[i], w, from);
        nt_node_set_arr(nt, body, "body", &call, 1);
      }
      else if (blk >= 0 && is_class_eval_family(nt_str(nt, b[i], "name")) && !nt_safe_nav(nt, b[i]) && !(nt_call_args(nt, b[i], &an), an) &&
               nt_ref(nt, blk, "body") >= 0) {
        nt_arr(nt, nt_ref(nt, blk, "body"), "body", &bn);
        SP_VEC_ENSURE(out, cap, no + bn + 1, 16);
        if (bn && (m = orm_class_eval(c, h, b[i], out + no)) > 0) { no += m; any = 1; continue; }
      }
    }
    SP_VEC_ENSURE(out, cap, no + 1, 16);
    any |= rn >= 0;
    out[no++] = rn >= 0 ? rn : b[i];
  }
  if (any) nt_node_set_arr(nt, list, "body", out, no);
  free(b); free(out);
  return changed | any;
}
int desugar_outside_removals(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, some = 0, changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) some |= is_method_removal_name(nt_str(nt, id, "name"));
  if (!some) NT_FOREACH_KIND(nt, NK_SymbolNode, id) some |= is_method_removal_name(nt_str(nt, id, "value"));
  if (!some) return 0;
  OrmHeads h; memset(&h, 0, sizeof h);
  h.par = sp_xmalloc(sizeof(int) * (size_t)(n0 + 1));
  memcpy(h.par, comp_parent_map(c), sizeof(int) * (size_t)n0);
  char path[512];
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, m ? NK_ModuleNode : NK_ClassNode, q) {
      ANameHash *to = m ? &h.mod : &h.cls;
      if (!ext_def_in_builtins(nt, q) && dmu_class_path(nt, h.par, q, path, sizeof path) && !anh_has(to, path)) anh_add(to, sp_xstrdup(path));
    }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, q) {   /* (`K = Class.new do ... end` and its kin at the top level) */
    int p = h.par[q], pp = p >= 0 ? h.par[p] : -1;
    int rec = class_def_record(nt, q) >= 0;
    if (!(rec || class_def_opens_frame(nt, q)) || pp < 0 || nt_kind(nt, pp) != NK_ProgramNode) continue;
    ANameHash *to = !rec && class_def_is_module(nt, q) ? &h.mod : &h.cls;
    if (!anh_has(to, nt_str(nt, q, "name"))) anh_add(to, sp_xstrdup(nt_str(nt, q, "name")));
  }
  for (int id = 0; id < n0; id++)
    if (nt_kind(nt, id) == NK_ProgramNode) changed |= orm_list(c, &h, nt_ref(nt, id, "statements"));
  anh_free_owned(&h.cls);
  anh_free_owned(&h.mod);
  free(h.par);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* ---- a remove_method that uncovers Enumerable's or Comparable's, Struct's or an exception's ----
 *
 *   class S; include Enumerable; def sum = 9; end
 *   class S; remove_method :sum; end        -> class S; remove_method :sum; def sum(*a, &b) = super; end
 *
 * A class that defines the name takes no copy of the module's method, so a call after the removal ran the removed def.
 * The super reaches the module's. Not in a program that captures a method of the name, asks whether a class has it as its
 * own, lists the methods of a class alone or hears of defs, which would find the class's own (oreu_seen), nor for a name
 * removed at two places of a class. */
static int oreu_seen(const NodeTable *nt, const char *of) {
  static const NodeKind kinds[] = { NK_CallNode, NK_DefNode, NK_SymbolNode };
  for (int k = 0; k < 3; k++)
    NT_FOREACH_KIND(nt, kinds[k], id) {
      if (nt_int(nt, id, "node_bi", 0)) continue;   /* (not a builtin's own code) */
      const char *nm = nt_str(nt, id, kinds[k] == NK_SymbolNode ? "value" : "name");
      if (!nm) continue;
      int list = is_method_list(nm), asks = is_method_defined_query(nm), an = 0;
      int makes = is_method_object_maker(nm) || sp_streq(nm, "method") || sp_streq(nm, "public_method");
      if (sp_streq(nm, "method_added")) return 1;
      if (!list && !asks && !makes) continue;
      if (k) return 1;
      /* (an inherited list and a question with no `false` say yes with either; another name's is no matter) */
      const int *av = nt_call_args(nt, id, &an);
      if (list && !an && !sp_streq(nm, "undefined_instance_methods")) continue;
      if (asks && an == 1) continue;
      const char *lit = !list && an > 0 ? sym_or_str_literal(nt, av[0]) : NULL;
      if (!lit || sp_streq(lit, of)) return 1;
    }
  return 0;
}
/* How many remove_method calls of the program name nm, but those that stand in the body of another class than `path`? */
static int oreu_removals(const NodeTable *nt, const int *par, const char *path, const char *nm) {
  int hits = 0;
  char at[512];
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int an = 0;
    const int *av = is_remove_method_name(nt_str(nt, id, "name")) && !nt_int(nt, id, "removal_moved", 0) ? nt_call_args(nt, id, &an) : NULL;
    int up = an && nt_ref(nt, id, "receiver") < 0 ? par[id] : -1;
    if (up >= 0 && nt_kind(nt, up) == NK_StatementsNode) up = par[up];
    if (up >= 0 && nt_kind(nt, up) == NK_ClassNode && dmu_class_path(nt, par, up, at, sizeof at) && !sp_streq(at, path)) continue;
    for (int i = 0; i < an; i++) {
      const char *a = sym_or_str_literal(nt, av[i]);
      hits += a && sp_streq(a, nm);
    }
  }
  return hits;
}
/* The module, Enumerable or Comparable, that class `path` includes in one of its bodies and whose method nm one of them
   defines over; NULL for none */
static const char *oreu_hides(const NodeTable *nt, const int *par, const char *path, const char *nm) {
  char at[512];
  const char *inc = NULL;
  int def = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, h) {
    int n = 0;
    const int *b = nt_arr(nt, class_def_body(nt, h), "body", &n);
    if (!n || nt_kind(nt, class_def_body(nt, h)) != NK_StatementsNode || !dmu_class_path(nt, par, h, at, sizeof at) || !sp_streq(at, path)) continue;
    for (int i = 0; i < n; i++) {
      int an = 0;
      const int *av = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 && sp_streq(nt_str(nt, b[i], "name"), "include") ?
                      nt_call_args(nt, b[i], &an) : NULL;
      for (int k = 0; k < an; k++) {
        const char *m = nt_is_const_ref_kind(nt_kind(nt, av[k])) ? nt_str(nt, av[k], "name") : NULL;
        if (!m || core_method_vis(m, nm, 0, NULL) != 1) continue;
        if (sp_streq(m, "Enumerable")) inc = "Enumerable";
        else if (sp_streq(m, "Comparable")) inc = "Comparable";
      }
      int d = b[i];
      if (nt_kind(nt, d) == NK_CallNode && (av = nt_call_args(nt, d, &an)) && an == 1) d = av[0];   /* (`private def sum`) */
      def |= nt_kind(nt, d) == NK_DefNode && nt_ref(nt, d, "receiver") < 0 && sp_streq(nt_str(nt, d, "name"), nm);
    }
  }
  return def ? inc : NULL;
}
/* Has list, a class's body, a def of nm, or `private def nm`? */
static int oreu_body_defines(const NodeTable *nt, int list, const char *nm) {
  int n = 0, an = 0;
  const int *b = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    int d = b[i];
    const int *av = nt_kind(nt, d) == NK_CallNode ? nt_call_args(nt, d, &an) : NULL;
    if (av && an == 1) d = av[0];
    if (nt_kind(nt, d) == NK_DefNode && nt_ref(nt, d, "receiver") < 0 && sp_streq(nt_str(nt, d, "name"), nm)) return 1;
  }
  return 0;
}
/* The core class, Struct, Data or an exception, that class `path` descends from and whose method nm one of its bodies defines
   over: by the superclasses the headers name, up to the first that is no class of the program. NULL for none and where a
   class between them defines nm. A member's reader or writer is "Struct member" of a record above, and "no method" of
   the class's own record, whose reader the def replaced. */
static const char *oreu_core_hides(const NodeTable *nt, const int *par, const char *path, const char *nm) {
  char at[512], cur[512];
  snprintf(cur, sizeof cur, "%s", path);
  for (int depth = 0; depth < 32; depth++) {
    int up = -1, rec = -1, seen = 0, def = 0;
    NT_FOREACH_KIND(nt, NK_ClassNode, h) {
      if (!dmu_class_path(nt, par, h, at, sizeof at) || !sp_streq(at, cur)) continue;
      seen = 1;
      if (nt_ref(nt, h, "superclass") >= 0) up = nt_ref(nt, h, "superclass");
      def |= oreu_body_defines(nt, class_def_body(nt, h), nm);
    }
    NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
      if (!nt_str_is(nt, w, "name", cur) || class_def_record(nt, w) < 0) continue;
      if (rec >= 0) return NULL;
      rec = class_def_record(nt, w);
      def |= oreu_body_defines(nt, class_def_body(nt, w), nm);
    }
    if (!seen && rec < 0) return depth && is_builtin_exception_name(cur) && core_method_vis(cur, nm, 1, NULL) == 1 ? "Exception" : NULL;
    if (depth ? def : !def) return NULL;
    int own = rec >= 0 && !depth;
    if (rec < 0 && class_def_is_record_call(nt, up)) rec = up;
    if (rec >= 0) {
      int an = 0;
      const int *av = nt_call_args(nt, rec, &an);
      size_t ln = strlen(nm);
      for (int i = 0; i < an; i++) {
        const char *m = nt_kind(nt, av[i]) == NK_SymbolNode ? nt_str(nt, av[i], "value") : NULL;
        if (m && !strncmp(m, nm, strlen(m)) && (ln == strlen(m) || (ln == strlen(m) + 1 && nm[ln - 1] == '='))) return own ? "no method" : "Struct member";
      }
    }
    if (rec >= 0) {
      const char *k = class_def_record_is_data(nt, rec) ? "Data" : "Struct";
      return core_method_vis(k, nm, 1, NULL) == 1 ? k : NULL;
    }
    const char *k = up >= 0 && nt_kind(nt, up) == NK_ConstantReadNode ? nt_str(nt, up, "name") : NULL;
    if (!k) return NULL;
    snprintf(cur, sizeof cur, "%s", k);
  }
  return NULL;
}
/* The parameters of the `def nm(...) = super` that stands for Struct's, Data's or Exception's nm; NULL for one it cannot */
static const char *oreu_core_params(const NodeTable *nt, const char *mod, const char *nm) {
  static const struct { const char *name, *params; } st[] = {
    { "to_s", "" }, { "inspect", "" }, { "to_a", "" }, { "deconstruct", "" }, { "members", "" }, { "size", "" }, { "length", "" },
    { "values", "" }, { "each", "(&__sp_b)" }, { "each_pair", "(&__sp_b)" }, { "[]", "(__sp_o)" },
    { "==", "(__sp_o)" }, { "eql?", "(__sp_o)" },
  };
  if (sp_streq(mod, "no method")) return "";
  if (sp_streq(mod, "Struct member")) return nm[strlen(nm) - 1] == '=' ? "(__sp_o)" : "";
  if (sp_streq(nm, "to_h")) {   /* (Struct's takes no block through a super here) */
    NT_FOREACH_KIND(nt, NK_CallNode, u) if (nt_str_is(nt, u, "name", nm) && nt_ref(nt, u, "block") >= 0) return NULL;
    return "";
  }
  if (sp_streq(mod, "Data") && sp_streq(nm, "with")) return "(**__sp_o)";
  int exc = sp_streq(mod, "Exception");
  if (exc && sp_streq(nm, "full_message")) return "(**__sp_o)";
  if (exc) return sp_streq(nm, "message") || sp_streq(nm, "to_s") || sp_streq(nm, "inspect") || sp_streq(nm, "backtrace") ? "" : NULL;
  for (size_t i = 0; i < sizeof st / sizeof *st; i++) if (sp_streq(st[i].name, nm)) return st[i].params;
  return sp_streq(mod, "Struct") && core_method_vis("Enumerable", nm, 0, NULL) == 1 ? "(*__sp_a, &__sp_b)" : NULL;
}
/* `def nm(*a, &b) = super`, an operator's with the one operand */
static int oreu_def(Compiler *c, const char *mod, const char *nm) {
  char text[256];
  const char *ps = !strncmp(mod, "Struct", 6) || sp_streq(mod, "no method") || sp_streq(mod, "Data") || sp_streq(mod, "Exception") ? oreu_core_params(c->nt, mod, nm) : NULL;
  int op = !(isalpha((unsigned char)nm[0]) || nm[0] == '_'), tn = 0;
  if (ps && sp_streq(mod, "no method")) snprintf(text, sizeof text, "undef_method :%s\n", nm);
  else if (ps) snprintf(text, sizeof text, "def %s%s\nsuper\nend\n", nm, ps);   /* (a writer's def takes no `=` body) */
  else snprintf(text, sizeof text, op ? "def %s(o) = super\n" : "def %s(*a, &b) = super\n", nm);
  NodeTable *tmp = sp_parse_snippet(text);
  int ts0 = tmp ? nt_ref(tmp, tmp->root_id, "statements") : -1;
  const int *ts = ts0 >= 0 ? nt_arr(tmp, ts0, "body", &tn) : NULL;
  int def = tn == 1 ? comp_import_subtree(c, tmp, ts[0]) : -1;
  nt_free(tmp);
  if (def < 0 || sp_streq(mod, "no method")) return def;
  nt_node_set_int((NodeTable *)c->nt, def, "mixin_stand_in", 1);
  nt_node_set_str((NodeTable *)c->nt, def, "mixin_stand_in_of", mod);
  return def;
}
int desugar_removals_over_enumerable(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int some = 0, changed = 0, n0 = nt->count;
  NT_FOREACH_KIND(nt, NK_CallNode, id) some |= is_remove_method_name(nt_str(nt, id, "name"));
  if (!some || cb_program_defines(nt, "remove_method", NULL)) return 0;
  int *par = sp_xmalloc(sizeof(int) * (size_t)(n0 + 1));
  memcpy(par, comp_parent_map(c), sizeof(int) * (size_t)n0);
  for (int h = 0; h < n0; h++) {
    int list = nt_kind(nt, h) == NK_ClassNode ? class_def_body(nt, h) : -1, n = 0;
    if (list < 0 || nt_kind(nt, list) != NK_StatementsNode) continue;
    char path[512];
    const int *b0 = nt_arr(nt, list, "body", &n);
    int here = 0;
    for (int i = 0; i < n; i++) here |= nt_kind(nt, b0[i]) == NK_CallNode && is_remove_method_name(nt_str(nt, b0[i], "name"));
    if (!here || !dmu_class_path(nt, par, h, path, sizeof path)) continue;
    int *b = sp_xmalloc(sizeof(int) * (size_t)n), *out = NULL, cap = 0, no = 0, any = 0, sect = 0;
    memcpy(b, b0, sizeof(int) * (size_t)n);
    for (int i = 0; i < n; i++) {
      SP_VEC_ENSURE(out, cap, no + 1, 16);
      out[no++] = b[i];
      if (nt_kind(nt, b[i]) != NK_CallNode || nt_ref(nt, b[i], "receiver") >= 0) continue;
      const char *w = nt_str(nt, b[i], "name");
      int an = 0;
      (void)nt_call_args(nt, b[i], &an);
      if (!an && visibility_of_name(w)) sect = visibility_of_name(w) != BVIS_PUBLIC;   /* (a def there would be private) */
      if (!is_remove_method_name(w) || sect) continue;
      for (int k = 0; k < an; k++) {
        const char *nm = sym_or_str_literal(nt, nt_call_args(nt, b[i], &an)[k]);
        const char *mod = nm && strlen(nm) < 100 && oreu_removals(nt, par, path, nm) == 1 ? oreu_hides(nt, par, path, nm) : NULL;
        if (!mod && nm && strlen(nm) < 100 && oreu_removals(nt, par, path, nm) == 1) {
          mod = oreu_core_hides(nt, par, path, nm);
          if (mod && !oreu_core_params(nt, mod, nm)) mod = NULL;
        }
        if (mod && oreu_seen(nt, nm)) mod = NULL;
        int d = mod ? oreu_def(c, mod, nm) : -1;
        if (d < 0) continue;
        SP_VEC_ENSURE(out, cap, no + 1, 16);
        out[no++] = d;
        any = 1;
      }
    }
    if (any) { nt_node_set_arr(nt, list, "body", out, no); changed = 1; }
    free(b); free(out);
  }
  free(par);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* A hash pattern reads a Hash subclass by the subclass's own key? and []:
 *
 *   class H < Hash; def [](k) = "own"; end
 *   case h in {a: x} ...          -> class H < Hash; def deconstruct_keys(keys) ...; end
 *
 * CRuby asks Hash#deconstruct_keys, which answers the receiver, and then sends it key? and [] for each key of the
 * pattern; the patterns here read the entries. The method the class is given answers a Hash of what those two say, for
 * the keys up to the first that is missing, and the receiver where the pattern has no keys or takes the rest. Not in a
 * program that lists methods or captures one (oreu_seen), or names deconstruct_keys other than in a def. */
static int hsp_reads_keys(const NodeTable *nt) {
  int some = 0;
  NT_FOREACH_KIND(nt, NK_HashPatternNode, p) some |= !nt_int(nt, p, "node_bi", 0);
  if (!some || oreu_seen(nt, "deconstruct_keys")) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, u) if (!nt_int(nt, u, "node_bi", 0) && sp_streq(nt_str(nt, u, "name"), "deconstruct_keys")) return 0;
  NT_FOREACH_KIND(nt, NK_SymbolNode, u) if (!nt_int(nt, u, "node_bi", 0) && sp_streq(nt_str(nt, u, "value"), "deconstruct_keys")) return 0;
  return 1;
}
/* Is the class the header h opens a Hash, by the names the headers give their superclasses? No where two classes of one
   name differ in it, and for one the program has a deconstruct_keys in, or in a module. */
static int hsp_is_hash(const NodeTable *nt, int h, int depth) {
  int up = nt_ref(nt, h, "superclass"), yes = 0;
  const char *me = class_def_name(nt, h), *nm = up >= 0 && nt_is_const_ref_kind(nt_kind(nt, up)) ? nt_str(nt, up, "name") : NULL;
  if (me && up < 0 && !depth)   /* (a reopening: by the header that names one) */
    NT_FOREACH_KIND(nt, NK_ClassNode, k)
      if (class_def_name(nt, k) && sp_streq(class_def_name(nt, k), me) && nt_ref(nt, k, "superclass") >= 0) return hsp_is_hash(nt, k, 1);
  if (!me || !nm || depth > 32) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (nt_int(nt, d, "node_bi", 0) || !sp_streq(nt_str(nt, d, "name"), "deconstruct_keys")) continue;
    int in = fwd_enclosing_class(nt, d);
    if (in < 0 || !class_def_name(nt, in) || sp_streq(class_def_name(nt, in), me) || sp_streq(class_def_name(nt, in), "Hash")) return 0;
  }
  if (is_hash_const_name(nm)) return 1;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    if (!class_def_name(nt, k) || !sp_streq(class_def_name(nt, k), nm) || nt_ref(nt, k, "superclass") < 0) continue;
    if (!hsp_is_hash(nt, k, depth + 1)) return 0;
    yes = 1;
  }
  return yes;
}
int desugar_hash_subclass_patterns(Compiler *c) {
  static const char text[] =
    "def deconstruct_keys(keys)\n"
    "  return self unless keys\n"
    "  found = ::Hash.new\n"
    "  keys.each do |k|\n"
    "    break unless key?(k)\n"
    "    found[k] = self[k]\n"
    "  end\n"
    "  found\n"
    "end\n";
  NodeTable *nt = (NodeTable *)c->nt;
  if (!hsp_reads_keys(nt)) return 0;
  int changed = 0, n0 = nt->count;
  for (int h = 0; h < n0; h++) {
    int list = nt_kind(nt, h) == NK_ClassNode ? class_def_body(nt, h) : -1, n = 0, own = 0, tn = 0;
    if (list < 0 || nt_int(nt, h, "node_bi", 0) || nt_kind(nt, list) != NK_StatementsNode) continue;
    const int *b = nt_arr(nt, list, "body", &n);
    for (int i = 0; i < n; i++)
      own |= nt_kind(nt, b[i]) == NK_DefNode && nt_ref(nt, b[i], "receiver") < 0 &&
             (sp_streq(nt_str(nt, b[i], "name"), "[]") || sp_streq(nt_str(nt, b[i], "name"), "key?"));
    if (!own || !hsp_is_hash(nt, h, 0)) continue;
    NodeTable *tmp = sp_parse_snippet(text);
    int ts0 = tmp ? nt_ref(tmp, tmp->root_id, "statements") : -1;
    const int *ts = ts0 >= 0 ? nt_arr(tmp, ts0, "body", &tn) : NULL;
    int def = tn == 1 ? comp_import_subtree(c, tmp, ts[0]) : -1;
    nt_free(tmp);
    if (def < 0) continue;
    /* (ahead of the body, where no bare `private` has been said) */
    int *out = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
    out[0] = def;
    memcpy(out + 1, nt_arr(nt, list, "body", &n), sizeof(int) * (size_t)n);
    nt_node_set_arr(nt, list, "body", out, n + 1);
    free(out);
    changed = 1;
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* An alias-only block on another class or module names no constants
   whose lookup could change when the block becomes a reopening. */
static int cea_aliases_only(const NodeTable *nt, int body) {
  int n = 0; const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, st[i]);
    int an = 0; const int *av = k == NK_CallNode ? nt_call_args(nt, st[i], &an) : NULL;
    int two[2] = { k == NK_AliasMethodNode ? nt_ref(nt, st[i], "new_name") : an == 2 ? av[0] : -1,
                   k == NK_AliasMethodNode ? nt_ref(nt, st[i], "old_name") : an == 2 ? av[1] : -1 };
    if (k == NK_CallNode && (nt_ref(nt, st[i], "receiver") >= 0 || nt_ref(nt, st[i], "block") >= 0 || !hd_named(nt, st[i], "alias_method")))
      return 0;
    if (nt_kind(nt, two[0]) != NK_SymbolNode || nt_kind(nt, two[1]) != NK_SymbolNode) return 0;
  }
  return n > 0;
}
/* Match a path like Space::Item against the nested headers that define it.
   A repeated leaf or a constant assignment leaves the lookup to the call. */
static int cea_header(Compiler *c, const SpStrIntMap *headers, const int *par, int recv) {
  const NodeTable *nt = c->nt;
  int target = -1, owner = -1;
  for (int r = recv; r >= 0; r = nt_ref(nt, r, "parent")) {
    const char *nm = nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    if (!nm || elab_source_values_const(c, nm)) return -1;
    int h = sp_strint_get(headers, nm, -1);
    if (h < 0 || (target >= 0 && h != owner) || elab_order(c, h, recv) != PROG_BEFORE) return -1;
    if (target < 0) target = h;
    owner = elab_lexical_header(nt, par, h);
  }
  return owner < 0 ? target : -1;
}

/* A local assigned just before the call may select another module over
   self, as in cgi/escape.rb. Keep the assignment and its guard in place. */
static int cea_local_target(Compiler *c, int body, int call, int recv) {
  const NodeTable *nt = c->nt;
  int n = 0, i = 0;
  const int *stmts = nt_arr(nt, body, "body", &n);
  while (i < n && stmts[i] != call) i++;
  if (!i || i == n) return -1;
  int write = stmts[i - 1];
  if (nt_kind(nt, write) != NK_LocalVariableWriteNode || !sp_streq(nt_str(nt, write, "name"), nt_str(nt, recv, "name"))) return -1;
  int cond = nt_ref(nt, write, "value");
  if (nt_kind(nt, cond) != NK_IfNode) return -1;
  int yes = nt_ref(nt, cond, "statements"), no = nt_ref(nt, nt_ref(nt, cond, "subsequent"), "statements");
  const int *arm = yes >= 0 ? nt_arr(nt, yes, "body", &n) : NULL;
  if (!arm || n != 1 || nt_kind(nt, arm[0]) != NK_ConstantReadNode) return -1;
  int target = arm[0];
  arm = no >= 0 ? nt_arr(nt, no, "body", &n) : NULL;
  if (!arm || n != 1 || nt_kind(nt, arm[0]) != NK_SelfNode) return -1;
  int pred = nt_ref(nt, cond, "predicate");
  if (nt_kind(nt, pred) == NK_AndNode) {
    int left = nt_ref(nt, pred, "left");
    int ref = nt_kind(nt, left) == NK_DefinedNode ? nt_ref(nt, left, "value") : -1;
    if (nt_kind(nt, ref) != NK_ConstantReadNode || !sp_streq(nt_str(nt, ref, "name"), nt_str(nt, target, "name"))) return -1;
    pred = nt_ref(nt, pred, "right");
  }
  return nt_kind(nt, pred) == NK_TrueNode ? target : -1;
}

int desugar_class_eval_aliases_elsewhere(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *calls = NULL, ncalls = an_calls_named_if(c, is_class_eval_family, nt->count, &calls), changed = 0;
  const int *par = NULL;
  SpStrIntMap headers = {0};
  for (int q = 0; q < ncalls; q++) {
    int id = calls[q], recv = nt_ref(nt, id, "receiver"), blk = class_eval_block(nt, id), an = 0;
    (void)nt_call_args(nt, id, &an);
    if (recv < 0 || (!nt_is_const_ref_kind(nt_kind(nt, recv)) && nt_kind(nt, recv) != NK_LocalVariableReadNode) ||
        blk < 0 || an || nt_safe_nav(nt, id) ||
        nt_ref(nt, blk, "parameters") >= 0 || !cea_aliases_only(nt, nt_ref(nt, blk, "body")) ||
        an_user_defines_method(c, nt_str(nt, id, "name"))) continue;
    if (!par) {
      par = nt_parents_pin(nt);
      for (int h = 0; h < nt->count; h++) {
        if (!nt_is_class_or_mod_kind(nt_kind(nt, h))) continue;
        int path = nt_ref(nt, h, "constant_path");
        const char *nm = nt_str(nt, path, "name");
        if (!nm) continue;
        int sole = nt_kind(nt, path) == NK_ConstantReadNode && sp_strint_get(&headers, nm, -1) == -1;
        sp_strint_put_ref(&headers, nm, sole ? h : -2, 16);
      }
    }
    int body = par[id], up = body >= 0 ? par[body] : -1;
    if (up < 0 || !nt_is_class_or_mod_kind(nt_kind(nt, up)) || class_def_body(nt, up) != body) continue;
    int local = nt_kind(nt, recv) == NK_LocalVariableReadNode;
    if (local) {
      recv = cea_local_target(c, body, id, recv);
      if (recv < 0) continue;
    }
    int h = cea_header(c, &headers, par, recv);
    if (h < 0 || h == up) continue;
    if (local) {
      /* A folded method_defined? may have counted a private definition. */
      int n = 0, i = 0;
      int stmts = class_def_body(nt, h);
      const int *defs = stmts >= 0 ? nt_arr(nt, stmts, "body", &n) : NULL;
      while (i < n && nt_kind(nt, defs[i]) == NK_DefNode) i++;
      if (i != n) continue;
    }
    if (nt_kind(nt, recv) == NK_ConstantReadNode) {
      int root = fwd_new_node_like(nt, id, "ConstantPathNode");
      nt_node_set_str(nt, root, "name", nt_str(nt, recv, "name"));
      recv = root;
    }
    int aliases = nt_ref(nt, blk, "body");
    nt_node_reset_kind_keep_loc(nt, id, nt_kind(nt, h));
    nt_node_set_ref(nt, id, "constant_path", recv);
    nt_node_set_ref(nt, id, "body", aliases);
    changed = 1;
  }
  if (par) nt_parents_unpin(nt);
  sp_strint_free_refs(&headers);
  free(calls);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* The value of `K.class_eval do defs; tail end` where the call stands as one (`x = K.class_eval do def a = 1; :last
   end`, an argument, a method's last statement): the block's definitions, then statements that only compute
   (ceb_tail_stmt_ok) ->

     (K.class_eval do defs end; K.class_eval do tail end)

   The first call is the reopening the definitions alone make (class_eval_reopen_class) and the second a value body
   (desugar_class_eval_value): the tail runs after the definitions with self K, and the block's value is its last
   statement's, as in CRuby. Only on a constant (read twice, which runs nothing) and for a block that takes no
   parameter: the definitions write no local the tail could read. Before the load record, which reads the two calls
   so. */
static int ceb_tail_stmt_ok(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (nt_subtree_has_kind(nt, st, NK_DefNode) || nt_subtree_has_kind(nt, st, NK_AliasMethodNode) ||
      nt_subtree_has_kind(nt, st, NK_UndefNode) || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
  const char *dn = k == NK_CallNode && nt_ref(nt, st, "receiver") < 0 ? nt_str(nt, st, "name") : NULL;
  return !(dn && (visibility_of_name(dn) || is_alias_method_name(dn) || is_define_method_name(dn) ||
                  is_attr_name(dn) || is_mixin_call(dn) ||
                  sp_streq(dn, "remove_method") || sp_streq(dn, "undef_method")));
}
/* `K.class_eval { defs }` whose value a statement of a class or module body (or the top level) reads first of all
   it computes (`(K.class_eval { def a = 1 }).tap { }`, `x = K.class_eval { .. }`, `p(K.class_eval { .. })`): the call
   becomes a statement of its own ahead of that statement, which reads the Symbol of the block's last def in its
   place, as the call answers. The reopening the call makes is then a statement of the body, where a class nested
   in a module is found by the name the body reads (a value-position call there defined nothing). */
static int cevh_first(const NodeTable *nt, int st, int call) {
  int at = st;
  for (int d = 0; d < 16 && at >= 0; d++) {
    if (at == call) return 1;
    NodeKind k = nt_kind(nt, at);
    if (k == NK_CallNode) {
      int rv = nt_ref(nt, at, "receiver"), an = 0;
      const int *av = nt_call_args(nt, at, &an);
      at = rv >= 0 ? rv : an > 0 ? av[0] : -1;
    }
    else if (k == NK_ParenthesesNode) {
      int b = nt_ref(nt, at, "body"), bn = 0;
      const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
      at = bb && bn == 1 ? bb[0] : -1;
    }
    else if (k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode || k == NK_ConstantWriteNode ||
             k == NK_GlobalVariableWriteNode) at = nt_ref(nt, at, "value");
    else return 0;
  }
  return 0;
}
int desugar_class_eval_value_hoist(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || !is_class_eval_family(nt_str(nt, id, "name"))) continue;
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), an = 0;
    (void)nt_call_args(nt, id, &an);
    if (an || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode) continue;
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) continue;
    int body = nt_ref(nt, blk, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn < 1) continue;
    /* (a block whose last statement is a def, whatever runs ahead of it: the statement form takes the block as it
       takes any, desugar_class_eval_block_stmts) */
    int last = bb[bn - 1];
    if (nt_kind(nt, last) != NK_DefNode || nt_ref(nt, last, "receiver") >= 0 || !nt_str(nt, last, "name")) continue;
    const int *par = nt_parents(nt);
    if (!par) break;
    /* (the statement it stands in, of a class or module body, or the top level's) */
    int st = id, list = -1;
    for (int d = 0; d < 16 && st >= 0 && par[st] >= 0; d++) {
      if (nt_kind(nt, par[st]) == NK_StatementsNode &&
          !(par[par[st]] >= 0 && nt_kind(nt, par[par[st]]) == NK_ParenthesesNode)) { list = par[st]; break; }
      st = par[st];
    }
    if (list < 0 || st == id) continue;
    int owner = par[list];
    if (owner < 0 || !(nt_is_class_or_mod_kind(nt_kind(nt, owner)) || nt_kind(nt, owner) == NK_ProgramNode)) continue;
    if (!cevh_first(nt, st, id)) continue;
    int ln = 0;
    const int *lb = nt_arr(nt, list, "body", &ln);
    int at = -1;
    for (int i = 0; i < ln; i++) if (lb[i] == st) at = i;
    int sy = at >= 0 ? nt_new_node(nt, "SymbolNode") : -1;
    if (sy < 0) continue;
    nt_node_set_str(nt, sy, "value", nt_str(nt, bb[bn - 1], "name"));
    nt_copy_loc(nt, sy, id);
    an_replace_child(c, par[id], id, sy);
    nt_arr_insert(nt, list, "body", at, id);
    par = nt_parents(nt);
    changed = 1;
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
int desugar_class_eval_value_tail(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || !is_class_eval_family(nt_str(nt, id, "name"))) continue;
    int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block"), an = 0;
    (void)nt_call_args(nt, id, &an);
    if (an || recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv))) continue;
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) continue;
    int body = nt_ref(nt, blk, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    if (bn < 2) continue;
    int last_def = -1, defs = 1;
    for (int i = 0; i < bn; i++) if (nt_kind(nt, bb[i]) == NK_DefNode) last_def = i;
    if (last_def < 0 || last_def == bn - 1) continue;
    for (int i = 0; i < last_def; i++) defs &= nt_kind(nt, bb[i]) == NK_DefNode;
    for (int i = last_def + 1; i < bn && defs; i++) defs = ceb_tail_stmt_ok(nt, bb[i]);
    if (!defs) continue;
    /* (where the call's value is read: not a statement of a body that drops it, which the statement form takes) */
    const int *par = nt_parents_pin(nt);
    int up = par[id];
    int gp = (up >= 0 && nt_kind(nt, up) == NK_StatementsNode) ? par[up] : -1;
    nt_parents_unpin(nt);
    if (up < 0 || nt_kind(nt, up) == NK_ParenthesesNode) continue;
    if (nt_kind(nt, up) == NK_StatementsNode) {
      int pn = 0; const int *pb = nt_arr(nt, up, "body", &pn);
      if (!pn || pb[pn - 1] != id) continue;
      if (gp < 0 || nt_kind(nt, gp) == NK_ProgramNode || nt_kind(nt, gp) == NK_ParenthesesNode || nt_is_class_or_mod_kind(nt_kind(nt, gp))) continue;
    }
    int tail = nt_new_node(nt, "StatementsNode"), tblk = nt_new_node(nt, "BlockNode"), tcall = nt_new_node(nt, "CallNode");
    int trecv = nt_clone_subtree(nt, recv), st = nt_new_node(nt, "StatementsNode"), pr = nt_new_node(nt, "ParenthesesNode");
    if (tail < 0 || tblk < 0 || tcall < 0 || trecv < 0 || st < 0 || pr < 0) continue;
    int *all = sp_xmalloc(sizeof(int) * (size_t)bn);
    memcpy(all, bb, sizeof(int) * (size_t)bn);
    nt_node_set_arr(nt, tail, "body", all + last_def + 1, bn - last_def - 1);
    nt_node_set_arr(nt, body, "body", all, last_def + 1);
    free(all);
    nt_copy_loc(nt, tblk, blk);
    nt_node_set_ref(nt, tblk, "parameters", -1);
    nt_node_set_ref(nt, tblk, "body", tail);
    { const char *lc = nt_str(nt, blk, "locals"); if (lc) nt_node_set_str(nt, tblk, "locals", lc); }
    nt_copy_loc(nt, tcall, id);
    nt_node_set_ref(nt, tcall, "receiver", trecv);
    nt_node_set_str(nt, tcall, "name", nt_str(nt, id, "name"));
    nt_node_set_ref(nt, tcall, "arguments", -1);
    nt_node_set_ref(nt, tcall, "block", tblk);
    int items[2] = { id, tcall };
    nt_node_set_arr(nt, st, "body", items, 2);
    nt_node_set_ref(nt, pr, "body", st);
    an_replace_child(c, up, id, pr);
    changed = 1;
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* A constant written a value that a literal picks out of a literal, the
   other parts of no effect: `X = [Foo, 1][0]`, `X = [1, Foo].last`,
   `X = (1; Foo)`, and the receiver of a call that is the value,
   `X = [Data, 1][0].define(:a)`. The write is of the part picked, `X = Foo`, as it runs
   the same: the class (or the class a builder makes, `[Struct.new(:x),
   1][0]`) is then the constant's to every pass, and `class X::Helper` or
   a reopening `class X` goes to it, as CRuby does. Left as it was, the
   constant named no class the passes knew: `class X::Helper` defined a
   top-level Helper. Not where the program defines a method of the name
   the pick calls (it may be an Array's of its own). */
static int cpv_named_by_program(const NodeTable *nt, const char *nm) {
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), nm)) return 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) {
    int nn = nt_ref(nt, d, "new_name");
    if (nn >= 0 && nt_str(nt, nn, "value") && sp_streq(nt_str(nt, nn, "value"), nm)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    const char *cn = nt_str(nt, d, "name");
    int an = 0, at = 0;
    const int *av = cn ? nt_call_args(nt, d, &an) : NULL;
    if (an > 1 && is_send_family(cn)) cn = sym_or_str_literal(nt, av[at++]);   /* (`send(:define_method, :first)`) */
    if (!cn || at >= an || !(sp_streq(cn, "define_method") || sp_streq(cn, "define_singleton_method") || sp_streq(cn, "alias_method")))
      continue;
    const char *s = sym_or_str_literal(nt, av[at]);
    if (s && sp_streq(s, nm)) return 1;
  }
  return 0;
}
/* Has element e of a literal an effect when the literal runs? (making a Proc has none) */
static int cpv_elem_runs(Compiler *c, int e) { return !is_proc_create(c, e) && subtree_has_side_effect(c, e); }
/* Are Integer literals a and b equal? (the "value" of one past 64 bits is cut: its "bigval" is exact) */
static int cpv_same_int(const NodeTable *nt, int a, int b) {
  const char *x = nt_str(nt, a, "bigval"), *y = nt_str(nt, b, "bigval");
  if (x || y) return x && y && sp_streq(x, y);
  return nt_int(nt, a, "value", 0) == nt_int(nt, b, "value", 0);
}
/* May a call write a constant named in the read x (`Object.const_set(:K, J)`)? One with another literal name does not. */
static int bsv_const_calls(Compiler *c, int x) {
  static const char *const by[] = { "const_set", "remove_const" };
  const NodeTable *nt = c->nt;
  for (int k = 0; k < 2; k++)
    for (int id = an_calls_named_first(c, by[k]); id >= 0; id = an_calls_named_next(id)) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NONE;
      const char *nm = ak == NK_SymbolNode || ak == NK_StringNode ? sym_or_str_literal(nt, av[0]) : NULL;
      if (!nm) return 1;
      /* (a parent that is a call or a variable may read the constant itself) */
      for (int p = x; p >= 0; p = nt_kind(nt, p) == NK_ConstantPathNode ? nt_paren_single(nt, nt_ref(nt, p, "parent")) : -1)
        if (!nt_is_const_ref_kind(nt_kind(nt, p)) || hd_named(nt, p, nm)) return 1;
    }
  return 0;
}
static int cpv_target_of(Compiler *c, int v);
/* The part call v picks out of the Array or Hash literal lit by a literal index or key, or by one picked so itself
   (`[a, b][[0, nil][0]]`), or -1 */
static int cpv_pick_from(Compiler *c, int v, int lit) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, v, "name");
  int en = 0; const int *ev = nt_arr(nt, lit, "elements", &en);
  int an = 0; const int *av = nt_call_args(nt, v, &an);
  int keyed = nm && an == 1 && (sp_streq(nm, "[]") || sp_streq(nm, "fetch")), at = -1, pick = -1;
  int key = an == 1 ? av[0] : -1, kp = key >= 0 ? cpv_target_of(c, key) : -1;
  if (kp >= 0 && (nt_kind(nt, kp) == NK_IntegerNode || nt_kind(nt, kp) == NK_SymbolNode || nt_kind(nt, kp) == NK_StringNode))
    key = kp;
  if (nt_kind(nt, lit) == NK_HashNode) {
    if (!keyed) return -1;
    NodeKind kk = nt_kind(nt, key);
    if (kk != NK_SymbolNode && kk != NK_StringNode && kk != NK_IntegerNode) return -1;
    for (int i = 0; i < en; i++) {
      int ek = nt_kind(nt, ev[i]) == NK_AssocNode ? nt_ref(nt, ev[i], "key") : -1, val = nt_ref(nt, ev[i], "value");
      NodeKind k = ek >= 0 ? nt_kind(nt, ek) : NK_NONE;
      if ((k != NK_SymbolNode && k != NK_StringNode && k != NK_IntegerNode) || val < 0) return -1;
      if (k != kk) continue;
      const char *a = k == NK_IntegerNode ? NULL : sym_or_str_literal(nt, ek), *b = a ? sym_or_str_literal(nt, key) : NULL;
      if (k == NK_IntegerNode ? cpv_same_int(nt, ek, key) : a && b && sp_streq(a, b)) { at = i; pick = val; }
    }
    if (at < 0) return -1;
    for (int i = 0; i < en; i++) if (i != at && cpv_elem_runs(c, nt_ref(nt, ev[i], "value"))) return -1;
  }
  else {
    long long ix;
    if (!nm) return -1;
    if ((keyed || (an == 1 && sp_streq(nm, "at"))) && nt_kind(nt, key) == NK_IntegerNode) ix = nt_int(nt, key, "value", 0);
    else if (sp_streq(nm, "first") && an == 0) ix = 0;
    else if (sp_streq(nm, "last") && an == 0) ix = -1;
    else return -1;
    if (ix < 0) ix += en;
    if (ix < 0 || ix >= en) return -1;
    for (int i = 0; i < en; i++) {
      NodeKind ek = nt_kind(nt, ev[i]);
      if (ek == NK_SplatNode || ek == NK_KeywordHashNode) return -1;
      if (i != ix && cpv_elem_runs(c, ev[i])) return -1;
    }
    pick = ev[ix];
  }
  return cpv_named_by_program(nt, nm) ? -1 : pick;
}
static int cpv_pick(Compiler *c, int v) {
  const NodeTable *nt = c->nt;
  if (v < 0) return -1;
  NodeKind k = nt_kind(nt, v);
  if (k == NK_ParenthesesNode) {
    int b = nt_ref(nt, v, "body");
    if (b < 0 || nt_kind(nt, b) != NK_StatementsNode) return -1;
    int n = 0; const int *s = nt_arr(nt, b, "body", &n);
    if (n < 1) return -1;
    for (int i = 0; i < n - 1; i++) if (subtree_has_side_effect(c, s[i])) return -1;
    return s[n - 1];
  }
  if (k != NK_CallNode || nt_safe_nav(nt, v) || nt_ref(nt, v, "block") >= 0) return -1;
  int rv = nt_ref(nt, v, "receiver");
  if (rv < 0 || (nt_kind(nt, rv) != NK_ArrayNode && nt_kind(nt, rv) != NK_HashNode)) return -1;
  return cpv_pick_from(c, v, rv);
}
/* Does node p pick a part of its receiver x? */
static int bsv_picks(const NodeTable *nt, int p, int x) {
  const char *pn = p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == x ? nt_str(nt, p, "name") : NULL;
  return pn && (sp_streq(pn, "[]") || sp_streq(pn, "fetch") || sp_streq(pn, "at") || sp_streq(pn, "first") || sp_streq(pn, "last"));
}
/* The Array and Hash literals in n */
static int bsv_containers(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  int ch, k = nt_kind(nt, n) == NK_ArrayNode || nt_kind(nt, n) == NK_HashNode;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) k += bsv_containers(nt, ch);
  return k;
}
/* What node id, a child of p, does to the variable nm written at w: 0 where it writes it again; *kept cleared where
   it reads it for more than a literal pick (`h[:k]`), which leaves an Array or a Hash as it was written */
static int bsv_use(const NodeTable *nt, int id, int p, int w, const char *nm, int cst, int *kept) {
  NodeKind k = nt_kind(nt, id);
  if (id == w || !(cst ? (nt_kind_traits(k) & NTK_CONST_SLOT) != 0 : nt_is_lvar_kind(k)) || !hd_named(nt, id, nm)) return 1;
  if (k != NK_LocalVariableReadNode && !nt_is_const_ref_kind(k)) return 0;
  if (!bsv_picks(nt, p, id)) { *kept = 0; return 1; }
  /* (a part that is an Array or a Hash too may be changed through the pick: `a[0][0] = v`) */
  const int *par = nt_parents((NodeTable *)nt);
  if (!par || bsv_containers(nt, nt_ref(nt, w, "value")) < 2) { if (!par) *kept = 0; return 1; }
  while (p >= 0 && bsv_picks(nt, par[p], p)) p = par[p];
  int u = p >= 0 ? par[p] : -1;
  if (u < 0 || nt_kind(nt, u) != NK_CallNode || nt_ref(nt, u, "receiver") != p ||
      !(hd_named(nt, u, "call") || hd_named(nt, u, "yield"))) *kept = 0;
  return 1;
}
static int bsv_local_uses(const NodeTable *nt, int n, int w, const char *nm, int *kept) {
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (!bsv_use(nt, ch, n, w, nm, 0, kept) || !bsv_local_uses(nt, ch, w, nm, kept)) return 0;
  return 1;
}
/* The value of the one write of the local or constant read x among the statements bb[0..*i-1] of the class, module
   or program body `body`, *kept as bsv_use leaves it; -1 where it has another write, or a value nothing is known of. *i becomes
   the write's, where the value was read. */
static int bsv_written(Compiler *c, int body, const int *bb, int *i, int x, int *kept) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *nm = nt_str(nt, x, "name");
  int cst = nt_kind(nt, x) == NK_ConstantReadNode, w = -1;
  int at = -1;
  for (int k = 0; nm && k < *i && w < 0; k++)
    if (nt_kind(nt, bb[k]) == (cst ? NK_ConstantWriteNode : NK_LocalVariableWriteNode) && hd_named(nt, bb[k], nm)) w = bb[at = k];
  int val = w >= 0 ? nt_ref(nt, w, "value") : -1;
  if (val < 0 || (nt_kind(nt, val) == NK_CallNode && !is_proc_create(c, val) && cpv_pick(c, val) < 0 &&
                  !(nt_kind_traits(nt_kind(nt, nt_ref(nt, val, "receiver"))) & NTK_READ))) return -1;
  *kept = 1;
  *i = at;
  if (cst && bsv_const_calls(c, x)) return -1;
  if (!cst) return bsv_local_uses(nt, body, w, nm, kept) ? val : -1;
  const int *par = nt_parents(nt);
  for (int id = 0; par && id < nt->count; id++) if (!bsv_use(nt, id, par[id], w, nm, 1, kept)) return -1;
  return par ? val : -1;
}
/* The node whose value the expression x, run by statement bb[i] of `body`, has: x followed through parentheses,
   literal picks and the statements above that wrote its locals and constants. x where nothing is known of it. */
int body_static_value(Compiler *c, int body, const int *bb, int i, int x, int depth) {
  const NodeTable *nt = c->nt;
  for (; x >= 0 && depth < 16; depth++) {
    int p = cpv_pick(c, x), kept = 0, at = i;
    NodeKind k = nt_kind(nt, x);
    if (p < 0 && k == NK_CallNode && !nt_safe_nav(nt, x) && nt_ref(nt, x, "receiver") >= 0 && nt_ref(nt, x, "block") < 0) {
      int r = body_static_value(c, body, bb, i, nt_ref(nt, x, "receiver"), depth + 1);
      if (nt_kind(nt, r) == NK_ArrayNode || nt_kind(nt, r) == NK_HashNode) p = cpv_pick_from(c, x, r);
    }
    else if (p < 0 && (k == NK_ConstantReadNode || (k == NK_LocalVariableReadNode && nt_int(nt, x, "depth", 0) == 0))) {
      p = bsv_written(c, body, bb, &at, x, &kept);
      if (p >= 0 && !kept) {
        int v = body_static_value(c, body, bb, at, p, depth + 1);
        if (nt_kind(nt, v) == NK_ArrayNode || nt_kind(nt, v) == NK_HashNode) return x;
      }
    }
    if (p < 0) return x;
    x = p;
    i = at;
  }
  return x;
}
/* Does n hold an `alias`, an `undef` or an `alias_method :a, :b` of self's (1), or a word no body takes
   (`undef_method :a`: -1)? */
static int lce_renames(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  int ch, has = k == NK_AliasMethodNode || k == NK_UndefNode;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) {
    if (hd_named(nt, n, "undef_method") || hd_named(nt, n, "remove_method")) return -1;
    has |= hd_named(nt, n, "alias_method");
  }
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) {
    int f = lce_renames(nt, ch);
    if (f < 0) return f;
    has |= f;
  }
  return has;
}
/* `t = [1, self][1]; t.module_eval do alias c to_s end`: a statement of a class, module or program body that runs a
   block holding an `alias` or an `undef` on a local the statements above wrote one class to is
   `self.module_eval do ... end` (`M.class_eval`), which the passes below read as M's reopening. */
int desugar_local_class_eval_recv(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *calls = NULL, n = an_calls_named_if(c, is_class_eval_family, nt->count, &calls), changed = 0;
  for (int q = 0; q < n; q++) {
    int id = calls[q], r = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
    if (r < 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || lce_renames(nt, nt_ref(nt, blk, "body")) <= 0) continue;
    if (nt_is_const_ref_kind(nt_kind(nt, r)) || nt_kind(nt, r) == NK_SelfNode) continue;
    const int *par = nt_parents(nt);
    int body = par ? par[id] : -1, up = body >= 0 ? par[body] : -1, bn = 0, i = 0;
    if (up < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    if (nt_kind(nt, up) != NK_ProgramNode && nt_kind(nt, up) != NK_ClassNode && nt_kind(nt, up) != NK_ModuleNode) continue;
    const int *bb = nt_arr(nt, body, "body", &bn);
    while (i < bn && bb[i] != id) i++;
    int v = body_static_value(c, body, bb, i, r, 0);
    if (nt_kind(nt, v) != NK_SelfNode && !nt_is_const_ref_kind(nt_kind(nt, v))) continue;
    if (nt_kind(nt, v) == NK_SelfNode && nt_kind(nt, up) == NK_ProgramNode) continue;
    if (subtree_has_side_effect(c, r)) continue;
    /* (`t = K; K = J`: the constant may hold another class by the call) */
    int kept = 1, one = 1;
    const char *vn = nt_kind(nt, v) != NK_SelfNode ? nt_str(nt, v, "name") : NULL;
    for (int x = 0; vn && one && x < nt->count; x++) one = nt_is_const_ref_kind(nt_kind(nt, x)) || bsv_use(nt, x, -1, -1, vn, 1, &kept);
    if (!one || (vn && bsv_const_calls(c, v))) continue;
    nt_node_set_ref(nt, id, "receiver", nt_clone_subtree(nt, v));
    changed = 1;
  }
  free(calls);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
/* The part picked for the write's value, or else for the receiver of a
   call that is the value (`X = [Data, 1][0].define(:a)`); *holder the node
   whose ref *field it goes to. -1 when neither is picked. */
static int cpv_target_of(Compiler *c, int v) {
  int t = -1;
  for (int d = 0; d < 16; d++) {
    int p = cpv_pick(c, v);
    if (p < 0) break;
    t = v = p;
  }
  return t;
}
/* ...or, for a call that takes a method's name or a Method (`define_method(:m, [im, 1][0])`,
   `K.instance_method({ a: :x }[:a])`), the part picked for its *at-th argument or a later one: the passes that find
   the method read the argument as written */
static int cpv_arg(Compiler *c, int id, int *at) {
  static const char *const by[] = { "define_method", "define_singleton_method", "instance_method", "public_instance_method",
    "method", "public_method", NULL };
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int named = 0, an = 0;
  for (int i = 0; nm && by[i] && !named; i++) named = sp_streq(nm, by[i]);
  const int *av = named ? nt_call_args(nt, id, &an) : NULL;
  for (int t; *at < an; ++*at) if ((t = cpv_target_of(c, av[*at])) >= 0) return t;
  return -1;
}
/* The literal a part was picked out of, no longer in the program: its Symbols and Strings spell no name of a method
   to a pass that reads every node */
static void cpv_drop(NodeTable *nt, int n) {
  { int ch; for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) cpv_drop(nt, ch); }
  nt_node_reset(nt, n, "NilNode");
}
static int cpv_target(Compiler *c, int id, int *holder, const char **field) {
  const NodeTable *nt = c->nt;
  int v = nt_ref(nt, id, "value"), t = cpv_target_of(c, v);
  *holder = id; *field = "value";
  if (t < 0 && v >= 0 && nt_kind(nt, v) == NK_CallNode && !nt_safe_nav(nt, v)) {
    t = cpv_target_of(c, nt_ref(nt, v, "receiver"));
    *holder = v; *field = "receiver";
  }
  return t;
}
int desugar_const_picked_value_left(Compiler *c, LowerCtx *lc, int id) {
  (void)lc;
  int h, at = 0; const char *f;
  return (nt_kind(c->nt, id) == NK_CallNode ? cpv_arg(c, id, &at) : cpv_target(c, id, &h, &f)) >= 0;
}
int desugar_const_picked_value_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int h, at = 0; const char *f;
  if (nt_kind(nt, id) == NK_CallNode) {
    int t, any = 0;
    for (; (t = cpv_arg(c, id, &at)) >= 0; any = 1) {
      int an, old = nt_call_args(nt, id, &an)[at], part = nt_clone_subtree(nt, t);
      nt_replace_child(nt, nt_ref(nt, id, "arguments"), old, part);
      cpv_drop(nt, old);
    }
    if (any) comp_grow_node_arrays(c);
    return any;
  }
  int t = cpv_target(c, id, &h, &f);
  if (t < 0) return 0;
  /* (the part leaves its old place, which holds a nil now: one parent) */
  const int *par = lower_parents(c, lc);
  int op = par ? par[t] : -1;
  if (op >= 0) {
    int nil = nt_new_node(nt, "NilNode");
    comp_grow_node_arrays(c);
    c->nscope[nil] = c->nscope[t];
    nt_replace_child(nt, op, t, nil);
  }
  nt_node_set_ref(nt, h, f, t);
  return 1;
}

/* A bare visibility word (`private`, `module_function`: no receiver, argument or block) in a class or module body
   whose value a statement reads (`x = private`, `[(private)]`): it sets the default for the defs after it as the
   statement does, so it runs as a statement of its own just ahead, and its place reads nil, the bare word's value.
   Only through nodes that evaluate every operand once and in order, and in a statement that holds no def (whose
   order against the word would change). */
static int bvw_bare(const NodeTable *nt, int n) {
  return nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_ref(nt, n, "arguments") < 0 &&
         nt_ref(nt, n, "block") < 0 && visibility_of_name(nt_str(nt, n, "name"));
}
static int bvw_find(const NodeTable *nt, int n, int par, int *wpar, int depth) {
  if (n < 0 || depth > 32) return -1;
  if (par >= 0 && bvw_bare(nt, n)) { *wpar = par; return n; }
  switch (nt_kind(nt, n)) {
    case NK_CallNode:
      if (nt_ref(nt, n, "block") >= 0) return -1;
      /* fallthrough */
    case NK_ArrayNode: case NK_HashNode: case NK_AssocNode: case NK_KeywordHashNode: case NK_ArgumentsNode:
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
    case NK_ClassVariableWriteNode: case NK_ConstantWriteNode: case NK_ParenthesesNode: case NK_StatementsNode:
      break;
    default:
      return -1;
  }
  for (int j = 0, nr = nt_num_refs(nt, n); j < nr; j++) {
    int f = bvw_find(nt, nt_ref_at(nt, n, j), n, wpar, depth + 1);
    if (f >= 0) return f;
  }
  for (int j = 0, na = nt_num_arrs(nt, n); j < na; j++) {
    int an = 0; const int *ids = nt_arr_at(nt, n, j, &an);
    for (int q = 0; q < an; q++) {
      int f = bvw_find(nt, ids[q], n, wpar, depth + 1);
      if (f >= 0) return f;
    }
  }
  return -1;
}
/* `class << K; begin include M end; end`: a plain begin (no rescue, else or
   ensure) standing as a statement of a singleton class body is its
   statements, run in order there, and the passes that read the body's
   declarations (an include, a def) read them in its place. */
/* So is one in the body of a reopened builtin module (`module Comparable; begin def m = 1 end; end`), whose
   defs the classes mixing it in take from the body's statements. */
static int plain_begin_unwrap(NodeTable *nt, int body);
static int plain_begin_unwrap_ex(NodeTable *nt, int body, int mode, int keep_last);
static int plain_begin_unwrap_decls(NodeTable *nt, int body, int dropped);
static int sclass_cond_includes_out(NodeTable *nt, int body, int dropped);
/* A call with no receiver (or `self.`) in a `class << self` body is made on the singleton class, which has Module's,
   Class's and Object's methods and none of the class's own: the call raises as CRuby's does. Run as written it would
   find the class method of that name. */
typedef struct { ANameHash named, reached, written, meta, attrs; int any, off; } SclassSelf;
/* Is this class body or constant one whose methods the singleton class has? */
int sclass_self_root(const char *cn) {
  return cn && (is_object_root(cn) || is_class_or_module_const(cn));
}
/* named: the class side's (`def self.x`, a def or an attr in a `class << self`); reached: a def, attr or definer of a
   root class or of a module, which the singleton class may have; meta: one a body defines on its singleton class
   itself (`def self.x`, a nested `class << self`); any: a definer of a name no literal tells; off: a mixin in or on a
   singleton class, or a method_missing, with which no call is judged.  holder: 0 a root class or the top level, 1
   another class, 2 a module, 3 a singleton class body */
static void sclass_self_names(const NodeTable *nt, int n, int holder, int sc, SclassSelf *s, int depth) {
  if (n < 0 || depth > 2000) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm) return;
    int rv = nt_ref(nt, n, "receiver");
    if (sp_streq(nm, "method_missing")) s->off = 1;
    if (sc > 1 || (sc && rv >= 0 && nt_kind(nt, rv) == NK_SelfNode)) anh_add(&s->meta, nm);
    else if (holder == 3 || rv >= 0) anh_add(&s->named, nm);
    else if (holder == 0 || holder == 2) {
      anh_add(&s->reached, nm);
    }
  }
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    const char *cn = class_def_bare_name(nt, n);
    holder = sclass_self_root(cn) ? 0 : k == NK_ModuleNode ? 2 : 1;
  }
  else if (k == NK_SingletonClassNode) { holder = 3; sc++; }
  else if (k == NK_AliasMethodNode && !sc) {
    int nw = nt_ref(nt, n, "new_name");
    const char *a = nw >= 0 && nt_kind(nt, nw) == NK_SymbolNode ? nt_str(nt, nw, "value") : NULL;
    if (a) anh_add(&s->reached, a);
    else s->any = 1;
  }
  else if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int recv = nt_ref(nt, n, "receiver"), ac = 0;
    const int *av = nt_call_args(nt, n, &ac);
    const char *rn = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) ? nt_str(nt, recv, "name") : NULL;
    int sent = nm && is_send_family(nm) && ac > 0;
    const char *did = sent ? vis_arg_name(nt, av[0]) : nm;
    int own = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    if (did && is_mixin_call(did) &&
        ((sc && own) || (recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "name") &&
                         sp_streq(nt_str(nt, recv, "name"), "singleton_class"))))
      s->off = 1;
    /* (`X.class_eval`, `Module.new`: the block's defs are X's, or a module's) */
    if (nm && nt_ref(nt, n, "block") >= 0 &&
        (sp_streq(nm, "class_eval") || sp_streq(nm, "class_exec") || sp_streq(nm, "module_eval") ||
         sp_streq(nm, "module_exec") || ((sp_streq(nm, "new") || sp_streq(nm, "refine")) && rn && sp_streq(rn, "Module"))))
      holder = sclass_self_root(rn) ? 0 : 2;
    /* a definer in or on a root class or a module; `X.send(:define_method)` on whatever X is */
    int there = !sc && (sclass_self_root(rn) || sent || (own && (holder == 0 || holder == 2)));
    int rd = did && (sp_streq(did, "attr_reader") || sp_streq(did, "attr_accessor") || sp_streq(did, "attr"));
    int wr = did && (sp_streq(did, "attr_writer") || sp_streq(did, "attr_accessor"));
    int def = did && (sp_streq(did, "define_method") || sp_streq(did, "alias_method"));
    for (int i = sent; there && (rd || wr || def) && i < ac; i++) {
      const char *to = vis_arg_name(nt, av[i]);
      if (!to) { if (!def || i == sent) s->any = 1; }
      else {
        if (rd || def) anh_add(&s->reached, to);
        if (wr) anh_add(&s->written, to);
      }
      if (def) break;
    }
    if (sc && nm && is_define_singleton_method_name(nm) && ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode)
      anh_add(&s->meta, nt_str(nt, av[0], "value"));
    int brd = holder == 3 && recv < 0 && rd;
    for (int i = 0; brd && i < ac; i++) {
      const char *an = nt_kind(nt, av[i]) == NK_SymbolNode ? nt_str(nt, av[i], "value") : NULL;
      if (an) anh_add(sc > 1 ? &s->meta : &s->named, an);
      if (an && sc == 1) anh_add(&s->attrs, an);
    }
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch);)
    sclass_self_names(nt, ch, holder, sc, s, depth + 1);
}
/* Is the node the constant of a class the singleton class is an instance of? */
static int sclass_self_root_const(const NodeTable *nt, int n) {
  return n >= 0 && nt_is_const_ref_kind(nt_kind(nt, n)) && sclass_self_root(nt_str(nt, n, "name"));
}
/* Does the program give such a class another constant, or name a hook of method lookup by a literal (a definer may
   take it)? No call is judged then. */
static int sclass_self_renamed(const NodeTable *nt) {
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_ConstantPathWriteNode : NK_ConstantWriteNode, w)
      if (sclass_self_root_const(nt, nt_ref(nt, w, "value"))) return 1;
  NT_FOREACH_KIND(nt, NK_MultiWriteNode, w) {
    int v = nt_ref(nt, w, "value"), n = 0;
    const int *el = v >= 0 && nt_kind(nt, v) == NK_ArrayNode ? nt_arr(nt, v, "elements", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (sclass_self_root_const(nt, el[i])) return 1;
  }
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_StringNode : NK_SymbolNode, l) {
      const char *v = vis_arg_name(nt, l);
      if (v && (sp_streq(v, "method_missing") || sp_streq(v, "respond_to_missing?"))) return 1;
    }
  return 0;
}
/* A class method of Object, Module, Class, BasicObject or Kernel is the singleton class's too: its names are reached.
   `side` is 1 in the body of such a class and 2 on its class side */
static void sclass_self_root_side(const NodeTable *nt, int n, int side, SclassSelf *s, int depth) {
  if (n < 0 || depth > 2000) return;
  NodeKind k = nt_kind(nt, n);
  const char *given = NULL;
  if (k == NK_ClassNode || k == NK_ModuleNode) side = sclass_self_root(class_def_bare_name(nt, n));
  else if (k == NK_SingletonClassNode) {
    int e = nt_ref(nt, n, "expression");
    side = side == 2 || sclass_self_root_const(nt, e) || (side == 1 && nt_kind(nt, e) == NK_SelfNode) ? 2 : 0;
  }
  else if (k == NK_DefNode) {
    int rv = nt_ref(nt, n, "receiver");
    if (rv < 0 ? side == 2 : sclass_self_root_const(nt, rv) || (side && nt_kind(nt, rv) == NK_SelfNode))
      given = nt_str(nt, n, "name");
  }
  else if (k == NK_AliasMethodNode && side == 2) {
    int nw = nt_ref(nt, n, "new_name");
    if (nw >= 0 && nt_kind(nt, nw) == NK_SymbolNode) given = nt_str(nt, nw, "value");
    else s->any = 1;
  }
  else if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int recv = nt_ref(nt, n, "receiver"), ac = 0;
    const int *av = nt_call_args(nt, n, &ac);
    int own = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
    int sent = nm && is_send_family(nm) && ac > 0;
    const char *did = sent ? vis_arg_name(nt, av[0]) : nm;
    /* (`X.singleton_class`: its methods are X's class methods) */
    int sing = 0;
    if (recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "name") &&
        sp_streq(nt_str(nt, recv, "name"), "singleton_class")) {
      int of = nt_ref(nt, recv, "receiver");
      sing = sclass_self_root_const(nt, of) || (side && (of < 0 || nt_kind(nt, of) == NK_SelfNode));
    }
    int on = sing || (own && side == 2);
    int one = did && is_define_singleton_method_name(did) && (sclass_self_root_const(nt, recv) || (own && side));
    int def = did && (sp_streq(did, "define_method") || sp_streq(did, "alias_method"));
    int rd = did && (sp_streq(did, "attr_reader") || sp_streq(did, "attr_accessor") || sp_streq(did, "attr"));
    int wr = did && (sp_streq(did, "attr_writer") || sp_streq(did, "attr_accessor"));
    for (int i = sent; (one || (on && (def || rd || wr))) && i < ac; i++) {
      const char *to = vis_arg_name(nt, av[i]);
      if (!to) { if (!(one || def) || i == sent) s->any = 1; }
      else {
        if (one || def || rd) anh_add(&s->reached, to);
        if (wr) anh_add(&s->written, to);
      }
      if (one || def) break;
    }
    if (nm && nt_ref(nt, n, "block") >= 0 &&
        (sp_streq(nm, "class_eval") || sp_streq(nm, "class_exec") || sp_streq(nm, "module_eval") ||
         sp_streq(nm, "module_exec")))
      side = sing ? 2 : sclass_self_root_const(nt, recv) ? 1 : side;
  }
  if (given) {
    anh_add(&s->reached, given);
    if (sp_streq(given, "respond_to_missing?")) s->off = 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch);)
    sclass_self_root_side(nt, ch, side, s, depth + 1);
}
/* Is `nm`, sent by the body to itself, a method the program defines and the singleton class lacks?  2: one it may have
   by a top-level or root-class def */
static int sclass_self_misses(const SclassSelf *s, const char *nm) {
  size_t len = nm ? strlen(nm) : 0;
  char base[256];
  if (len > 1 && len < sizeof base && nm[len - 1] == '=') {
    memcpy(base, nm, len - 1);
    base[len - 1] = 0;
    if (anh_has(&s->written, base)) return 2;
  }
  if (!nm || !anh_has(&s->named, nm) || anh_has(&s->meta, nm) || cb_module_own_name(nm) || mm_object_builtin_answers(nm))
    return 0;
  static const char *const own[] = { "new", "allocate", "attr", "attr_accessor", "attr_reader", "attr_writer",
    "define_method", "include", "extend", "prepend", "private", "public", "protected", "module_function",
    "private_constant", "public_constant", "alias_method", "remove_method", "undef_method", "private_class_method",
    "public_class_method", "refine", "using", "const_get", "const_set", "const_defined?", "raise", "lambda", "proc",
    NULL };
  if (str_in(nm, own)) return 0;
  return s->any || anh_has(&s->reached, nm) ? 2 : 1;
}
static int sclass_self_raise(NodeTable *nt, int call, const char *nm, const char *cls, const char *lead) {
  int ac = 0; const int *av0 = nt_call_args(nt, call, &ac);
  /* (the name a send was given is no argument of the method; it is a literal, which runs nothing) */
  const char *by = nt_str(nt, call, "name");
  int named = by && is_send_family(by);
  if (named && ac > 0) { av0++; ac--; }
  if (ac > 16) return 0;
  int av[16];
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av0[i]);
    if (k == NK_SplatNode || k == NK_BlockArgumentNode || k == NK_KeywordHashNode) return 0;
    av[i] = av0[i];
  }
  int base = nt->count;
  char msg[512];
  /* (`method` looks on the singleton class's own singleton class, which the message quotes) */
  int quoted = sp_streq(lead, "undefined method") && nt_name_is(nt, call, SYM_METHOD);
  snprintf(msg, sizeof msg, "%s '%s' for class %s", lead, nm, quoted ? "'#<Class:" : "");
  int insp = ast_call(nt, nt_new_node(nt, "SelfNode"), "inspect", -1);
  int text = ast_call(nt, ast_str(nt, msg), "+", ast_args(nt, &insp, 1));
  nt_mark_builtin_call(nt, insp); nt_mark_builtin_call(nt, text);
  if (quoted) {
    int tail = ast_str(nt, ">'");
    text = ast_call(nt, text, "+", ast_args(nt, &tail, 1));
    nt_mark_builtin_call(nt, text);
  }
  /* (a NoMethodError holds the arguments, which run here) */
  int with[3] = { text, ast_sym(nt, nm), -1 }, nw = 2;
  if (sp_streq(cls, "NoMethodError")) {
    with[2] = nt_new_node(nt, "ArrayNode");
    nt_node_set_arr(nt, with[2], "elements", av, ac);
    nw = 3;
  }
  int exc = ast_call(nt, ast_const_read(nt, cls), "new", ast_args(nt, with, nw));
  int rz = ast_call(nt, -1, "raise", ast_args(nt, &exc, 1));
  int body[18], nb = 0;
  for (int i = 0; nw == 2 && i < ac; i++) body[nb++] = av[i];
  body[nb++] = rz;
  body[nb++] = nt_new_node(nt, "NilNode");   /* (a condition reads the parentheses too) */
  long long line = nt_int(nt, call, "node_line", 0), file = nt_int(nt, call, "node_file", 0);
  nt_node_reset_keep_loc(nt, call, "ParenthesesNode");
  nt_node_set_ref(nt, call, "body", ast_stmts(nt, body, nb));
  for (int j = base; j < nt->count; j++) {
    if (!nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
    if (!nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
  }
  return 1;
}
static int sclass_self_walk(NodeTable *nt, int n, const SclassSelf *s, int depth) {
  if (n < 0 || depth > 2000) return 0;
  NodeKind k = nt_kind(nt, n);
  /* (defined? asks, and calls nothing; a block or a lambda may run with another self) */
  if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefinedNode) return 0;
  int changed = 0;
  int ch;
  int kids[64], nk = 0, *ks = kids, cap = 64;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch);) {
    if (nk == cap) {
      int *more = sp_xmalloc(sizeof(int) * (size_t)cap * 2);
      memcpy(more, ks, sizeof(int) * (size_t)nk);
      if (ks != kids) free(ks);
      ks = more; cap *= 2;
    }
    ks[nk++] = ch;
  }
  for (int i = 0; i < nk; i++) changed |= sclass_self_walk(nt, ks[i], s, depth + 1);
  if (ks != kids) free(ks);
  if (k != NK_CallNode) return changed;
  int recv = nt_ref(nt, n, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return changed;
  const char *nm = nt_str(nt, n, "name");
  if (!nm || nt_str(nt, n, "alias_absent")) return changed;
  int ac = 0; const int *av = nt_call_args(nt, n, &ac);
  const char *lit = ac >= 1 ? an_literal_name(nt, av[0]) : NULL;
  if (lit && !anh_has(&s->named, nm) && !anh_has(&s->reached, nm)) {
    int m = sclass_self_misses(s, lit);
    if (m == 1 && sp_streq(nm, "respond_to?")) {
      if (ac != 1) return changed;
      nt_node_reset_keep_loc(nt, n, "FalseNode");
      return 1;
    }
    int sends = is_send_family(nm);
    if (m == 1 && sends && ac > 1 && anh_has(&s->attrs, lit)) return changed;
    if (m == 1 && (sends || (sp_streq(nm, "method") && ac == 1)) && nt_ref(nt, n, "block") < 0)
      return sclass_self_raise(nt, n, lit, sends ? "NoMethodError" : "NameError",
                               "undefined method") | changed;
  }
  int m = sclass_self_misses(s, nm);
  /* (a top-level or root-class def of the name is what CRuby finds: left as written) */
  if (m != 1) return changed;
  /* (an attribute reader given an argument is left refused: built, the class's own reader takes one unchecked) */
  if (ac > 0 && anh_has(&s->attrs, nm)) return changed;
  int vcall = recv < 0 && ac == 0 && nt_int(nt, n, "vcall", 0);
  return sclass_self_raise(nt, n, nm, vcall ? "NameError" : "NoMethodError",
                           vcall ? "undefined local variable or method" : "undefined method") | changed;
}
int desugar_sclass_self_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, d) {
    if (nt_kind(nt, nt_ref(nt, d, "expression")) == NK_SelfNode ||
        nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, d, "expression")))) any = 1;
  }
  if (!any) return 0;
  SclassSelf s; memset(&s, 0, sizeof s);
  for (int i = 0; i < (nt->nfile_roots ? nt->nfile_roots : 1); i++) {
    sclass_self_names(nt, nt_root(nt, i), 0, 0, &s, 0);
    sclass_self_root_side(nt, nt_root(nt, i), 0, &s, 0);
  }
  if (s.off || sclass_self_renamed(nt)) {
    anh_free(&s.named); anh_free(&s.reached); anh_free(&s.written); anh_free(&s.meta); anh_free(&s.attrs);
    return 0;
  }
  const int *par = comp_parent_map(c);
  int changed = 0, n0 = nt->count, nd = 0, *ds = sp_xmalloc(sizeof(int) * (size_t)(n0 + 1));
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, d) {
    int e = nt_ref(nt, d, "expression"), in_def = 0, in_class = 0;
    for (int p = par[d]; p >= 0 && !in_def; p = par[p]) {
      in_def = nt_kind(nt, p) == NK_DefNode;
      in_class |= nt_kind(nt, p) == NK_ClassNode || nt_kind(nt, p) == NK_ModuleNode;
    }
    /* (main's singleton class has the includes: left as it is) */
    if (!in_def && ((nt_kind(nt, e) == NK_SelfNode && in_class) ||
                    (nt_is_const_ref_kind(nt_kind(nt, e)) && const_node_class_index(c, e) >= 0))) ds[nd++] = d;
  }
  for (int i = 0; i < nd; i++) {
    int body = nt_ref(nt, ds[i], "body"), bn = 0, extends = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int j = 0; j < bn; j++)
      if (nt_kind(nt, bb[j]) == NK_CallNode && nt_name_is(nt, bb[j], SYM_EXTEND)) extends = 1;
    if (!extends) changed |= sclass_self_walk(nt, body, &s, 0);
  }
  free(ds);
  anh_free(&s.named); anh_free(&s.reached); anh_free(&s.written); anh_free(&s.meta); anh_free(&s.attrs);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
/* ...and one in a module's body that holds a bare module_function
   (`begin module_function end`): the word applies to the defs after it in
   the body, which the passes read from the body's own statements */
static int plain_begin_holds_bare_mf(const NodeTable *nt, int body) {
  int bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    if (nt_kind(nt, bb[i]) != NK_BeginNode || nt_ref(nt, bb[i], "rescue_clause") >= 0 ||
        nt_ref(nt, bb[i], "else_clause") >= 0 || nt_ref(nt, bb[i], "ensure_clause") >= 0)
      continue;
    int s = nt_ref(nt, bb[i], "statements"), sn = 0;
    const int *ss = s >= 0 && nt_kind(nt, s) == NK_StatementsNode ? nt_arr(nt, s, "body", &sn) : NULL;
    for (int j = 0; j < sn; j++)
      if (nt_kind(nt, ss[j]) == NK_CallNode && nt_ref(nt, ss[j], "receiver") < 0 &&
          nt_name_is(nt, ss[j], SYM_MODULE_FUNCTION) && nt_ref(nt, ss[j], "arguments") < 0)
        return 1;
  }
  return 0;
}
/* A mixin hook's statement call on parentheses whose last statement reads a local, `(note; base).class_eval(&b)`,
   or a statement if whose condition is parentheses of more than one statement, `@blk = block if (note;
   base.nil?)` (a call on such parentheses, `(note; base).nil?`, is that by now): the leading statements run first,
   as the receiver or the condition does, so they stand ahead of the statement, which reads the last one, the shape
   the walk reads a hook in (lr_feat_stmt_ok, hook_base_eval_block, the included-block capture). The parentheses
   node, *holder the node and *field the ref that holds it; -1 for none */
static int hook_paren_lead(const NodeTable *nt, int st, int *holder, const char **field) {
  NodeKind k = nt_kind(nt, st);
  int x = -1, need_local = 0;
  if (k == NK_CallNode && !nt_safe_nav(nt, st)) { x = nt_ref(nt, st, "receiver"); *holder = st; *field = "receiver"; need_local = 1; }
  else if (k == NK_IfNode || k == NK_UnlessNode) { x = nt_ref(nt, st, "predicate"); *holder = st; *field = "predicate"; }
  int pb = x >= 0 && nt_kind(nt, x) == NK_ParenthesesNode ? nt_ref(nt, x, "body") : -1, pn = 0;
  const int *pv = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
  return pn >= 2 && (!need_local || nt_kind(nt, pv[pn - 1]) == NK_LocalVariableReadNode) ? x : -1;
}
static int hook_paren_recv_hoist(NodeTable *nt, int def) {
  int body = nt_ref(nt, def, "body"), bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    int holder = -1;
    const char *field = NULL;
    int x = hook_paren_lead(nt, bb[i], &holder, &field);
    if (x < 0) continue;
    int pn = 0;
    const int *pv = nt_arr(nt, nt_ref(nt, x, "body"), "body", &pn);
    int last = pv[pn - 1];
    nt_arr_splice(nt, body, "body", i, 0, pv, pn - 1);
    nt_node_set_ref(nt, holder, field, last);
    return 1;
  }
  return 0;
}
static int is_mixin_hook_def_name(const char *n) {
  static const char *const hooks[] = { "append_features", "prepend_features", "extend_object", "included",
                                       "extended", "prepended", "inherited" };
  for (size_t i = 0; n && i < sizeof hooks / sizeof hooks[0]; i++) if (sp_streq(n, hooks[i])) return 1;
  return 0;
}
enum {
  SC_GIVEN_NEW   = 1,
  SC_GIVEN_ALLOC = 2,
  SC_GIVEN_BOTH  = 3
};

/* Which of `new` / `allocate` does the subtree define as an instance method
   (inside `class Class`, `class Module`, or a nested `class << self`)? */
static int sclass_new_given_mask(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  int m = 0;
  if (k == NK_DefNode) {
    if (nt_ref(nt, n, "receiver") < 0) {
      const char *nm = nt_str(nt, n, "name");
      if (nm && sp_streq(nm, "new")) m |= SC_GIVEN_NEW;
      if (nm && sp_streq(nm, "allocate")) m |= SC_GIVEN_ALLOC;
    }
    return m;
  }
  if (k == NK_SymbolNode) {
    const char *nm = nt_str(nt, n, "value");
    if (nm && sp_streq(nm, "new")) m |= SC_GIVEN_NEW;
    if (nm && sp_streq(nm, "allocate")) m |= SC_GIVEN_ALLOC;
  }
  else if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    if (nm && is_mixin_call(nm))
      return SC_GIVEN_BOTH;
  }
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return m;
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); m != SC_GIVEN_BOTH && nt_child_next(nt, &it, &ch); )
    m |= sclass_new_given_mask(nt, ch);
  return m;
}
static const char *const sclass_new_iter[] = { "each", "map", "collect", "flat_map", "times", "upto", "downto", "tap", "each_with_index",
  "each_with_object", "select", "filter", "reject", "filter_map", "find", "each_pair", "inject", "reduce", NULL };
static int sclass_new_core(const char *cn) {
  static const char *const core[] = { "Array", "Hash", "Range", "Integer", "Numeric", "Enumerable", "Object", "Kernel",
    "BasicObject", NULL };
  return cn && str_in(cn, core);
}
/* May the program give a literal another iterator: a def or a literal of its name, or a module mixed into a core class? */
static int sclass_new_iters_reopened(const NodeTable *nt) {
  for (int n = 0; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    const char *nm = k == NK_DefNode ? nt_str(nt, n, "name") : an_literal_name(nt, n);
    if (nm && str_in(nm, sclass_new_iter)) return 1;
    if (k == NK_CallNode) {
      int r = nt_ref(nt, n, "receiver");
      nm = nt_str(nt, n, "name");
      if (nm && (is_mixin_call(nm) || sp_streq(nm, "refine")) &&
          r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && sclass_new_core(nt_str(nt, r, "name"))) return 1;
    }
    if ((k == NK_ClassNode || k == NK_ModuleNode) && sclass_new_core(class_def_bare_name(nt, n))) {
      int body = nt_ref(nt, n, "body"), bn = 0;
      const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int i = 0; i < bn; i++) {
        const char *w = nt_kind(nt, bb[i]) == NK_CallNode ? nt_str(nt, bb[i], "name") : NULL;
        if (w && (sp_streq(w, "include") || sp_streq(w, "prepend"))) return 1;
      }
    }
  }
  return 0;
}
/* Which of `new` / `allocate` does a single call node define on self
   (`extend`, `singleton_class`, or `define_singleton_method`)? */
static int sclass_new_call_self_mask(const NodeTable *nt, int n) {
  const char *nm = nt_str(nt, n, "name");
  if (!nm) return 0;
  if (sp_streq(nm, "extend") || sp_streq(nm, "singleton_class")) return SC_GIVEN_BOTH;
  if (sp_streq(nm, "define_singleton_method")) {
    int ac = 0;
    const int *av = nt_call_args(nt, n, &ac);
    const char *an = NULL;
    if (ac >= 1) {
      NodeKind ak = nt_kind(nt, av[0]);
      an = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
         : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    }
    if (an) {
      if (sp_streq(an, "new")) return SC_GIVEN_NEW;
      if (sp_streq(an, "allocate")) return SC_GIVEN_ALLOC;
      return 0;
    }
    return SC_GIVEN_BOTH;
  }
  return 0;
}
/* Which of `new` / `allocate` does a statement inside a singleton-class body
   define on its OWN singleton class (`def self.new`, `def self.allocate`,
   nested `class << self`, `extend`, `define_singleton_method`, or
   `singleton_class`)? */
static int sclass_new_given_on_self_mask(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SingletonClassNode) {
    int e = nt_paren_single(nt, nt_ref(nt, n, "expression"));
    if (e >= 0 && nt_kind(nt, e) == NK_SelfNode)
      return sclass_new_given_mask(nt, nt_ref(nt, n, "body"));
    return 0;
  }
  if (k == NK_DefNode) {
    int r = nt_paren_single(nt, nt_ref(nt, n, "receiver"));
    if (r >= 0 && !nt_is_const_ref_kind(nt_kind(nt, r))) {
      const char *nm = nt_str(nt, n, "name");
      if (nm && sp_streq(nm, "new")) return SC_GIVEN_NEW;
      if (nm && sp_streq(nm, "allocate")) return SC_GIVEN_ALLOC;
    }
    return 0;
  }
  if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_DefinedNode) return 0;
  int m = k == NK_CallNode ? sclass_new_call_self_mask(nt, n) : 0;
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); m != SC_GIVEN_BOTH && nt_child_next(nt, &it, &ch); )
    m |= sclass_new_given_on_self_mask(nt, ch);
  return m;
}
/* Is this a block which surely runs with the self around it: an iteration of a literal? */
static int sclass_new_keeps_self(const NodeTable *nt, int call) {
  const char *nm = nt_str(nt, call, "name");
  int r = nt_paren_single(nt, nt_ref(nt, call, "receiver"));
  if (r < 0 || !nm) return 0;
  NodeKind k = nt_kind(nt, r);
  if (k != NK_ArrayNode && k != NK_HashNode && k != NK_RangeNode && k != NK_IntegerNode) return 0;
  return str_in(nm, sclass_new_iter);
}
/* Check whether a `new` or `allocate` call node sent to self can be rewritten
   or guarded safely (returning 1 and filling *alloc_out and *ac_out). */
static int sc_call_can_rewrite(const NodeTable *nt, int n, int rw_new, int rw_alloc, int *alloc_out, int *ac_out) {
  if (!rw_new && !rw_alloc) return 0;
  const char *nm = nt_str(nt, n, "name");
  if (!nm || !((rw_new && sp_streq(nm, "new")) || (rw_alloc && sp_streq(nm, "allocate")))) return 0;
  int recv = nt_ref(nt, n, "receiver"), ac = 0;
  if (recv >= 0 && nt_kind(nt, nt_paren_single(nt, recv)) != NK_SelfNode) return 0;
  const int *av = nt_call_args(nt, n, &ac);
  int alloc_call = !sp_streq(nm, "new");
  /* (allocate counts its arguments: a splat's or a keyword's count is not the node's) */
  if (alloc_call)
    for (int i = 0; i < ac; i++)
      if (nt_kind(nt, av[i]) == NK_KeywordHashNode || nt_kind(nt, av[i]) == NK_SplatNode) return 0;
  int blk = nt_ref(nt, n, "block");
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode &&
      (alloc_call || nt_ref(nt, blk, "expression") < 0)) return 0;
  for (int i = 0; i < ac; i++) {
    if (nt_kind(nt, av[i]) == NK_ForwardingArgumentsNode) return 0;
    if (nt_kind(nt, av[i]) == NK_SplatNode && nt_ref(nt, av[i], "expression") < 0) return 0;
    if (nt_kind(nt, av[i]) != NK_KeywordHashNode) continue;
    int ne = 0;
    const int *ev = nt_arr(nt, av[i], "elements", &ne);
    for (int j = 0; j < ne; j++)
      if (nt_kind(nt, ev[j]) == NK_AssocSplatNode && nt_ref(nt, ev[j], "value") < 0) return 0;
  }
  if (alloc_out) *alloc_out = alloc_call;
  if (ac_out) *ac_out = ac;
  return 1;
}
/* Build `raise ::TypeError / ::ArgumentError, "..."` for a singleton class constructor call. */
static int sc_build_raise_node(NodeTable *nt, int alloc_call, int ac) {
  char msg[64] = "can't create instance of singleton class";
  if (alloc_call && ac > 0) snprintf(msg, sizeof msg, "wrong number of arguments (given %d, expected 0)", ac);
  int ec = ast_const_read(nt, alloc_call && ac > 0 ? "ArgumentError" : "TypeError");
  nt_node_set_int(nt, ec, "root_anchored", 1);
  int ra[2] = { ec, ast_str(nt, msg) };
  int fail = ast_call(nt, -1, "raise", ast_args(nt, ra, 2));
  nt_mark_builtin_call(nt, fail);
  return fail;
}

typedef struct {
  char *key;
  int mask;
  int def_new_cnt;
  int def_alloc_cnt;
  int def_new_deferred;
  int def_alloc_deferred;
} ScGivenEntry;

typedef struct {
  char *name;
  char *super;
  int is_class;
} ScTypeEntry;

typedef struct {
  int node;
  char *key;
  int is_lvar;
  int mask;
  int deferred;
  int flag_new;
  int flag_alloc;
  int ver_slot_new;
  int ver_tag_new;
  int ver_slot_alloc;
  int ver_tag_alloc;
  char *rename_to;
} ScDefSite;

typedef struct {
  int call_node;
  char *key;
  int is_lvar;
  int is_cls;
  int need_new;
  int need_alloc;
} ScGuardSite;

typedef struct {
  Compiler *c;
  NodeTable *nt;
  int iters;
  int changed;
  int tmp_id;
  int collect_only;
  int deferred;
  int global_mask;
  int dyn_mask;
  int may_global_mask;
  int may_dyn_mask;
  int all_global_mask;
  int all_dyn_mask;
  int self_cls_idx;
  char **ns;
  int nns, cns;
  int *lscope;
  int nlscope, clscope;
  ScTypeEntry *types;
  int ntypes, ctypes;
  ScGivenEntry *given;
  int ngiven, cgiven;
  ScGivenEntry *may_given;
  int nmay_given, cmay_given;
  ScTypeEntry *all_types;
  int nall_types, call_types;
  ScGivenEntry *all_given;
  int nall_given, call_given;
  ScDefSite *defs;
  int ndefs, cdefs;
  ScGuardSite *guards;
  int nguards, cguards;
} SclassNewWalk;

typedef struct {
  int global_mask;
  int dyn_mask;
  ScGivenEntry *given;
  int ngiven;
} ScMustSnapshot;

static char *sc_join_ns(const char *prefix, const char *rel) {
  if (!prefix || !*prefix) return sp_xstrdup(rel);
  size_t pl = strlen(prefix), rl = strlen(rel);
  char *out = sp_xmalloc(pl + 2 + rl + 1);
  memcpy(out, prefix, pl);
  out[pl] = ':'; out[pl + 1] = ':';
  memcpy(out + pl + 2, rel, rl + 1);
  return out;
}

static char *sc_const_rel_path(const NodeTable *nt, int n, int *rooted) {
  *rooted = 0;
  if (n < 0) return NULL;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, n, "name");
    return nm ? sp_xstrdup(nm) : NULL;
  }
  if (k == NK_ConstantPathNode) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm) return NULL;
    int par = nt_ref(nt, n, "parent");
    if (par < 0) {
      *rooted = 1;
      return sp_xstrdup(nm);
    }
    int pr = 0;
    char *pp = sc_const_rel_path(nt, par, &pr);
    if (!pp) return NULL;
    *rooted = pr;
    char *out = sc_join_ns(pp, nm);
    free(pp);
    return out;
  }
  return NULL;
}

static int sc_type_find_in(const ScTypeEntry *types, int ntypes, const char *name) {
  for (int i = ntypes - 1; i >= 0; i--)
    if (sp_streq(types[i].name, name)) return i;
  return -1;
}

static int sc_type_register_in(ScTypeEntry **types, int *ntypes, int *ctypes,
                               const char *name, const char *sup, int is_class) {
  int i = sc_type_find_in(*types, *ntypes, name);
  if (i >= 0) {
    if (sup && !(*types)[i].super) (*types)[i].super = sp_xstrdup(sup);
    (*types)[i].is_class = is_class;
    return i;
  }
  SP_VEC_ENSURE(*types, *ctypes, *ntypes + 1, 16);
  (*types)[*ntypes] = (ScTypeEntry){ sp_xstrdup(name), sup ? sp_xstrdup(sup) : NULL, is_class };
  return (*ntypes)++;
}

static int sc_given_find_in(const ScGivenEntry *given, int ngiven, const char *key) {
  for (int i = 0; i < ngiven; i++)
    if (sp_streq(given[i].key, key)) return i;
  return -1;
}

static void sc_given_add_in(ScGivenEntry **given, int *ngiven, int *cgiven, const char *key, int mask) {
  if (!key || !mask) return;
  int i = sc_given_find_in(*given, *ngiven, key);
  if (i >= 0) { (*given)[i].mask |= mask; return; }
  SP_VEC_ENSURE(*given, *cgiven, *ngiven + 1, 16);
  (*given)[(*ngiven)++] = (ScGivenEntry){ .key = sp_xstrdup(key), .mask = mask };
}

static void sc_record_all_def_count(SclassNewWalk *w, const char *key, int is_lvar, int mask) {
  if (!w->collect_only || !key || is_lvar || !mask) return;
  int i = sc_given_find_in(w->all_given, w->nall_given, key);
  if (i < 0) {
    SP_VEC_ENSURE(w->all_given, w->call_given, w->nall_given + 1, 16);
    i = w->nall_given++;
    w->all_given[i] = (ScGivenEntry){ .key = sp_xstrdup(key) };
  }
  if (mask & SC_GIVEN_NEW) {
    w->all_given[i].def_new_cnt++;
    if (w->deferred > 0) w->all_given[i].def_new_deferred = 1;
  }
  if (mask & SC_GIVEN_ALLOC) {
    w->all_given[i].def_alloc_cnt++;
    if (w->deferred > 0) w->all_given[i].def_alloc_deferred = 1;
  }
}

static int sc_key_has_deferred_multi(const SclassNewWalk *w, const char *key, int bit) {
  if (!key) return 0;
  int i = sc_given_find_in(w->all_given, w->nall_given, key);
  if (i < 0) return 0;
  if (bit == SC_GIVEN_NEW) return w->all_given[i].def_new_cnt >= 2 && w->all_given[i].def_new_deferred;
  if (bit == SC_GIVEN_ALLOC) return w->all_given[i].def_alloc_cnt >= 2 && w->all_given[i].def_alloc_deferred;
  return 0;
}

static int sc_given_mask_for(const SclassNewWalk *w, int which, const char *key, int is_lvar) {
  if (!key) return 0;
  const ScGivenEntry *given = which == 1 ? w->all_given : (which == 2 ? w->may_given : w->given);
  int ngiven = which == 1 ? w->nall_given : (which == 2 ? w->nmay_given : w->ngiven);
  const ScTypeEntry *types = which == 1 ? w->all_types : w->types;
  int ntypes = which == 1 ? w->nall_types : w->ntypes;
  if (is_lvar) {
    int i = sc_given_find_in(given, ngiven, key);
    return i >= 0 ? given[i].mask : 0;
  }
  int m = 0;
  const char *cur = key;
  for (int depth = 0; cur && depth < 64; depth++) {
    int gi = sc_given_find_in(given, ngiven, cur);
    if (gi >= 0) m |= given[gi].mask;
    if (m == SC_GIVEN_BOTH) break;
    int ti = sc_type_find_in(types, ntypes, cur);
    cur = ti >= 0 ? types[ti].super : NULL;
  }
  return m;
}

static ScMustSnapshot sc_must_save(const SclassNewWalk *w) {
  ScMustSnapshot s = { w->global_mask, w->dyn_mask, NULL, w->ngiven };
  if (w->ngiven > 0) {
    s.given = sp_xmalloc(sizeof(ScGivenEntry) * (size_t)w->ngiven);
    for (int i = 0; i < w->ngiven; i++)
      s.given[i] = (ScGivenEntry){ .key = sp_xstrdup(w->given[i].key), .mask = w->given[i].mask };
  }
  return s;
}

static void sc_must_free(ScMustSnapshot *s) {
  for (int i = 0; i < s->ngiven; i++) free(s->given[i].key);
  free(s->given);
  s->given = NULL;
  s->ngiven = 0;
}

static void sc_must_restore(SclassNewWalk *w, const ScMustSnapshot *s) {
  for (int i = 0; i < w->ngiven; i++) free(w->given[i].key);
  w->ngiven = 0;
  w->global_mask = s->global_mask;
  w->dyn_mask = s->dyn_mask;
  for (int i = 0; i < s->ngiven; i++)
    sc_given_add_in(&w->given, &w->ngiven, &w->cgiven, s->given[i].key, s->given[i].mask);
}

static void sc_must_intersect(SclassNewWalk *w, const ScMustSnapshot *other) {
  w->global_mask &= other->global_mask;
  w->dyn_mask &= other->dyn_mask;
  int out = 0;
  for (int i = 0; i < w->ngiven; i++) {
    int j = sc_given_find_in(other->given, other->ngiven, w->given[i].key);
    int m = w->given[i].mask & (j >= 0 ? other->given[j].mask : 0);
    if (m) {
      w->given[i].mask = m;
      if (out != i) w->given[out] = w->given[i];
      out++;
    }
    else free(w->given[i].key);
  }
  w->ngiven = out;
}

static void sc_must_union(SclassNewWalk *w, const ScMustSnapshot *other) {
  w->global_mask |= other->global_mask;
  w->dyn_mask |= other->dyn_mask;
  for (int i = 0; i < other->ngiven; i++)
    sc_given_add_in(&w->given, &w->ngiven, &w->cgiven, other->given[i].key, other->given[i].mask);
}

static int sc_const_known(const ScTypeEntry *types, int ntypes,
                          const ScGivenEntry *given, int ngiven, const char *cand) {
  return sc_type_find_in(types, ntypes, cand) >= 0 || sc_given_find_in(given, ngiven, cand) >= 0;
}

static char *sc_resolve_in_enclosing(const SclassNewWalk *w,
                                     const ScTypeEntry *types, int ntypes,
                                     const ScGivenEntry *given, int ngiven,
                                     const char *suffix) {
  /* 1. Enclosing lexical namespaces from innermost to outermost. */
  for (int i = w->nns - 1; i >= 0; i--) {
    char *cand = sc_join_ns(w->ns[i], suffix);
    if (sc_const_known(types, ntypes, given, ngiven, cand)) return cand;
    free(cand);
  }
  /* 2. Superclass chain of the innermost enclosing namespace. */
  int ti = sc_type_find_in(types, ntypes, w->ns[w->nns - 1]);
  const char *cur = ti >= 0 ? types[ti].super : NULL;
  for (int depth = 0; cur && depth < 32; depth++) {
    char *cand = sc_join_ns(cur, suffix);
    if (sc_const_known(types, ntypes, given, ngiven, cand)) return cand;
    free(cand);
    ti = sc_type_find_in(types, ntypes, cur);
    cur = ti >= 0 ? types[ti].super : NULL;
  }
  return NULL;
}

static char *sc_resolve_const_ex(const SclassNewWalk *w, int use_all, int n, int *found) {
  if (found) *found = 0;
  if (n < 0) return NULL;
  const NodeTable *nt = w->nt;
  NodeKind k = nt_kind(nt, n);
  const ScTypeEntry *types = use_all ? w->all_types : w->types;
  int ntypes = use_all ? w->nall_types : w->ntypes;
  const ScGivenEntry *given = use_all ? w->all_given : w->may_given;
  int ngiven = use_all ? w->nall_given : w->nmay_given;
  if (k == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm) return NULL;
    if (w->nns > 0) {
      char *cand = sc_resolve_in_enclosing(w, types, ntypes, given, ngiven, nm);
      if (cand) {
        if (found) *found = 1;
        return cand;
      }
    }
    /* 3. Top-level constant. */
    if (found) *found = sc_const_known(types, ntypes, given, ngiven, nm);
    return sp_xstrdup(nm);
  }
  if (k == NK_ConstantPathNode) {
    const char *nm = nt_str(nt, n, "name");
    if (!nm) return NULL;
    int par = nt_ref(nt, n, "parent");
    if (par < 0) {
      if (found) *found = sc_const_known(types, ntypes, given, ngiven, nm);
      return sp_xstrdup(nm);
    }
    int base_found = 0;
    char *base = sc_resolve_const_ex(w, use_all, par, &base_found);
    if (!base) return NULL;
    const char *cur = base;
    for (int depth = 0; cur && depth < 32; depth++) {
      char *cand = sc_join_ns(cur, nm);
      if (sc_const_known(types, ntypes, given, ngiven, cand)) {
        free(base);
        if (found) *found = 1;
        return cand;
      }
      free(cand);
      int ti = sc_type_find_in(types, ntypes, cur);
      cur = ti >= 0 ? types[ti].super : NULL;
    }
    if (!base_found && w->nns > 0) {
      int rooted = 0;
      char *rel = sc_const_rel_path(nt, n, &rooted);
      if (rel && !rooted) {
        char *cand = sc_resolve_in_enclosing(w, types, ntypes, given, ngiven, rel);
        if (cand) {
          free(rel);
          free(base);
          if (found) *found = 1;
          return cand;
        }
      }
      free(rel);
    }
    char *out = sc_join_ns(base, nm);
    free(base);
    return out;
  }
  return NULL;
}

static char *sc_resolve_const(const SclassNewWalk *w, int use_all, int n) {
  return sc_resolve_const_ex(w, use_all, n, NULL);
}

static int sc_param_tree_has(const NodeTable *nt, int n, const char *vn) {
  if (n < 0 || !vn) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_RequiredParameterNode || k == NK_OptionalParameterNode || k == NK_RestParameterNode ||
      k == NK_RequiredKeywordParameterNode || k == NK_OptionalKeywordParameterNode ||
      k == NK_KeywordRestParameterNode || k == NK_BlockParameterNode || k == NK_BlockLocalVariableNode) {
    const char *nm = nt_str(nt, n, "name");
    if (nm && sp_streq(nm, vn)) return 1;
  }
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (sc_param_tree_has(nt, ch, vn)) return 1;
  return 0;
}

static int sc_lvar_scope(const SclassNewWalk *w, const char *vn) {
  for (int i = w->nlscope - 1; i >= 0; i--) {
    int sn = w->lscope[i];
    NodeKind sk = nt_kind(w->nt, sn);
    if (sk == NK_BlockNode || sk == NK_LambdaNode) {
      if (sc_param_tree_has(w->nt, nt_ref(w->nt, sn, "parameters"), vn)) return sn;
      continue;
    }
    return sn;
  }
  return -1;
}

static void sc_walk_node(SclassNewWalk *w, int n);
static void sc_walk_sclass_node(SclassNewWalk *w, int n, int walked_expr);

static void sc_walk_children(SclassNewWalk *w, int n) {
  int ch = -1;
  for (NtChildIter it = nt_children(w->nt, n); nt_child_next(w->nt, &it, &ch); )
    sc_walk_node(w, ch);
}

static void sc_record_def_site(SclassNewWalk *w, int node, const char *key, int is_lvar, int mask) {
  if (w->collect_only || !mask || node < 0) return;
  SP_VEC_ENSURE(w->defs, w->cdefs, w->ndefs + 1, 16);
  w->defs[w->ndefs++] = (ScDefSite){
    .node = node,
    .key = key ? sp_xstrdup(key) : NULL,
    .is_lvar = is_lvar,
    .mask = mask,
    .deferred = w->deferred > 0,
    .flag_new = -1,
    .flag_alloc = -1,
    .ver_slot_new = -1,
    .ver_tag_new = -1,
    .ver_slot_alloc = -1,
    .ver_tag_alloc = -1,
    .rename_to = NULL
  };
}

static int sc_subtree_has_super_or_method(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode) return 1;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    if (nm && (sp_streq(nm, "__method__") || sp_streq(nm, "__callee__"))) return 1;
  }
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (sc_subtree_has_super_or_method(nt, ch)) return 1;
  return 0;
}

static int sc_build_rooted_const_path(NodeTable *nt, const char *key) {
  if (!key || !*key) return -1;
  int cur = -1;
  const char *p = key;
  while (*p) {
    const char *sep = strstr(p, "::");
    size_t len = sep ? (size_t)(sep - p) : strlen(p);
    char *seg = sp_xmalloc(len + 1);
    memcpy(seg, p, len);
    seg[len] = '\0';
    int nd = nt_new_kind(nt, NK_ConstantPathNode);
    nt_node_set_str(nt, nd, "name", seg);
    if (cur >= 0) nt_node_set_ref(nt, nd, "parent", cur);
    free(seg);
    cur = nd;
    if (!sep) break;
    p = sep + 2;
  }
  return cur;
}

static int sc_def_is_versionable(const NodeTable *nt, const ScDefSite *d, const char *key, int bit) {
  if (!(d->mask & bit) || !d->key || d->is_lvar || !sp_streq(d->key, key)) return 0;
  if (nt_kind(nt, d->node) != NK_DefNode) return 0;
  const char *nm = nt_str(nt, d->node, "name");
  const char *want = bit == SC_GIVEN_NEW ? "new" : "allocate";
  if (!nm || !sp_streq(nm, want)) return 0;
  return !sc_subtree_has_super_or_method(nt, d->node);
}

/* Hoist arguments and any `&expr` block argument of `call_node` into local
   assignments in `stmts` (evaluated once in left-to-right order before the
   guard). When `build_args` is non-zero, returns a new ArgumentsNode reading
   those temps (or -1 if there are no arguments) and rewires `BlockArgumentNode`
   to read its converted temp. */
static int sc_stage_call_args(SclassNewWalk *w, int call_node,
                              int **stmts_out, int *ns_out, int *cs_out, int build_args) {
  NodeTable *nt = w->nt;
  int ac = 0;
  const int *av0 = nt_call_args(nt, call_node, &ac);
  int new_args = -1;
  if (ac > 0) {
    int *orig_av = sp_xmalloc(sizeof(int) * (size_t)ac);
    memcpy(orig_av, av0, sizeof(int) * (size_t)ac);
    int *new_av = build_args ? sp_xmalloc(sizeof(int) * (size_t)ac) : NULL;
    for (int a = 0; a < ac; a++) {
      int arg = orig_av[a];
      NodeKind ak = nt_kind(nt, arg);
      if (ak == NK_SplatNode) {
        char tname[48];
        snprintf(tname, sizeof tname, "__spinel_sc_a%d", w->tmp_id++);
        int ary = ast_array(nt, &arg, 1);
        int wr = ast_lvar_write(nt, tname, ary);
        SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
        (*stmts_out)[(*ns_out)++] = wr;
        if (build_args) {
          int nsp = nt_new_kind(nt, NK_SplatNode);
          nt_node_set_ref(nt, nsp, "expression", ast_lvar_read(nt, tname));
          new_av[a] = nsp;
        }
      }
      else if (ak == NK_KeywordHashNode) {
        int ne = 0;
        const int *ev0 = nt_arr(nt, arg, "elements", &ne);
        int *ev = ne > 0 ? sp_xmalloc(sizeof(int) * (size_t)ne) : NULL;
        if (ne > 0) memcpy(ev, ev0, sizeof(int) * (size_t)ne);
        for (int j = 0; j < ne; j++) {
          int elem = ev[j];
          NodeKind ek = nt_kind(nt, elem);
          if (ek == NK_AssocSplatNode) {
            int val = nt_ref(nt, elem, "value");
            if (val >= 0) {
              char vname[48];
              snprintf(vname, sizeof vname, "__spinel_sc_a%d", w->tmp_id++);
              int sp = nt_new_kind(nt, NK_AssocSplatNode);
              nt_node_set_ref(nt, sp, "value", val);
              int hsh = nt_new_kind(nt, NK_HashNode);
              nt_node_set_arr(nt, hsh, "elements", &sp, 1);
              int vwr = ast_lvar_write(nt, vname, hsh);
              SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
              (*stmts_out)[(*ns_out)++] = vwr;
              if (build_args) nt_node_set_ref(nt, elem, "value", ast_lvar_read(nt, vname));
              else nt_node_reset(nt, elem, "NilNode");
            }
            continue;
          }
          if (ek != NK_AssocNode) continue;
          int key = nt_ref(nt, elem, "key");
          int val = nt_ref(nt, elem, "value");
          if (key >= 0 && nt_kind(nt, key) != NK_SymbolNode) {
            char kname[48];
            snprintf(kname, sizeof kname, "__spinel_sc_a%d", w->tmp_id++);
            int kwr = ast_lvar_write(nt, kname, key);
            SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
            (*stmts_out)[(*ns_out)++] = kwr;
            if (build_args) nt_node_set_ref(nt, elem, "key", ast_lvar_read(nt, kname));
          }
          if (val >= 0) {
            char vname[48];
            snprintf(vname, sizeof vname, "__spinel_sc_a%d", w->tmp_id++);
            int vwr = ast_lvar_write(nt, vname, val);
            SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
            (*stmts_out)[(*ns_out)++] = vwr;
            if (build_args) nt_node_set_ref(nt, elem, "value", ast_lvar_read(nt, vname));
          }
          if (!build_args) nt_node_reset(nt, elem, "NilNode");
        }
        free(ev);
        if (build_args) new_av[a] = arg;
        else nt_node_reset(nt, arg, "NilNode");
      }
      else {
        char tname[48];
        snprintf(tname, sizeof tname, "__spinel_sc_a%d", w->tmp_id++);
        int wr = ast_lvar_write(nt, tname, arg);
        SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
        (*stmts_out)[(*ns_out)++] = wr;
        if (build_args) new_av[a] = ast_lvar_read(nt, tname);
      }
    }
    if (build_args) new_args = ast_args(nt, new_av, ac);
    free(orig_av);
    free(new_av);
  }
  int blk = nt_ref(nt, call_node, "block");
  if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int bexpr = nt_ref(nt, blk, "expression");
    if (bexpr >= 0) {
      char bname[48];
      snprintf(bname, sizeof bname, "__tpconv_sc_%d", w->tmp_id++);
      int bconv = block_conversion_call(nt, bexpr);
      int bwr = ast_lvar_write(nt, bname, bconv);
      SP_VEC_ENSURE(*stmts_out, *cs_out, *ns_out + 1, 8);
      (*stmts_out)[(*ns_out)++] = bwr;
      if (build_args) nt_node_set_ref(nt, blk, "expression", ast_lvar_read(nt, bname));
      else nt_node_reset(nt, blk, "NilNode");
      w->c->uses_blk_conv = 1;
    }
  }
  return new_args;
}

/* Rewrite a single `new` or `allocate` call node sent to self into CRuby's
   TypeError/ArgumentError after evaluating its arguments and block operand. */
static int sclass_new_rewrite_call(SclassNewWalk *w, int n, int rw_new, int rw_alloc) {
  NodeTable *nt = w->nt;
  int alloc_call = 0, ac = 0;
  if (!sc_call_can_rewrite(nt, n, rw_new, rw_alloc, &alloc_call, &ac)) return 0;
  int orig_args = nt_ref(nt, n, "arguments");
  int *stmts = NULL, ns = 0, cs = 0;
  sc_stage_call_args(w, n, &stmts, &ns, &cs, 0);
  if (orig_args >= 0) {
    nt_node_set_ref(nt, n, "arguments", -1);
    nt_node_reset(nt, orig_args, "NilNode");
  }
  SP_VEC_ENSURE(stmts, cs, ns + 1, 8);
  stmts[ns++] = sc_build_raise_node(nt, alloc_call, ac);
  int list = ast_stmts(nt, stmts, ns);
  free(stmts);
  nt_node_reset_keep_loc(nt, n, "ParenthesesNode");
  nt_node_set_ref(nt, n, "body", list);
  return 1;
}

static void sc_record_guard_site(SclassNewWalk *w, int call_node, const char *key, int is_lvar, int is_cls,
                                 int need_new, int need_alloc) {
  if (w->collect_only || call_node < 0) return;
  SP_VEC_ENSURE(w->guards, w->cguards, w->nguards + 1, 16);
  w->guards[w->nguards++] = (ScGuardSite){
    .call_node = call_node,
    .key = key ? sp_xstrdup(key) : NULL,
    .is_lvar = is_lvar,
    .is_cls = is_cls,
    .need_new = need_new,
    .need_alloc = need_alloc
  };
}

static int sc_key_is_ancestor_or_eq(const SclassNewWalk *w, const char *child, const char *anc) {
  if (!child || !anc) return 0;
  const char *cur = child;
  for (int depth = 0; cur && depth < 64; depth++) {
    if (sp_streq(cur, anc)) return 1;
    int ti = sc_type_find_in(w->all_types, w->nall_types, cur);
    cur = ti >= 0 ? w->all_types[ti].super : NULL;
  }
  return 0;
}

static int sc_def_matches_guard(const SclassNewWalk *w, const ScDefSite *d, const ScGuardSite *g, int bit) {
  if (!(d->mask & bit)) return 0;
  if (!d->key || !g->key) return 1;
  if (g->is_lvar || d->is_lvar) return g->is_lvar && d->is_lvar && sp_streq(d->key, g->key);
  return sc_key_is_ancestor_or_eq(w, g->key, d->key);
}

static int sc_can_rename_key(const SclassNewWalk *w, const char *key, int bit, const int *g_applied) {
  const NodeTable *nt = w->nt;
  for (int k = 0; k < w->nguards; k++) {
    const ScGuardSite *gk = &w->guards[k];
    const char *gnm = nt_str(nt, gk->call_node, "name");
    int gbit = gnm && sp_streq(gnm, "new") ? SC_GIVEN_NEW
             : (gnm && sp_streq(gnm, "allocate") ? SC_GIVEN_ALLOC : 0);
    if (gbit != bit) continue;
    int may_target = !gk->key || gk->is_lvar || sc_key_is_ancestor_or_eq(w, gk->key, key);
    if (!may_target) continue;
    if (g_applied[k] != bit) return 0;
    if (!gk->key || gk->is_lvar || !sp_streq(gk->key, key)) return 0;
    int blk = nt_ref(nt, gk->call_node, "block");
    if (blk >= 0 && nt_subtree_has_kind(nt, blk, NK_SingletonClassNode)) return 0;
  }
  return 1;
}

static void sc_apply_deferred_guards(SclassNewWalk *w) {
  if (w->nguards <= 0) return;
  NodeTable *nt = w->nt;
  int next_flag = 0, next_vslot = 0, next_mid = 0;
  int *g_applied = sp_xcalloc((size_t)w->nguards, sizeof(int));
  int *g_alloc = sp_xcalloc((size_t)w->nguards, sizeof(int));
  int *g_ac = sp_xcalloc((size_t)w->nguards, sizeof(int));
  int *g_vslot = sp_xmalloc(sizeof(int) * (size_t)w->nguards);
  for (int i = 0; i < w->nguards; i++) g_vslot[i] = -1;
  int **g_flags = sp_xcalloc((size_t)w->nguards, sizeof(int *));
  int *g_nflags = sp_xcalloc((size_t)w->nguards, sizeof(int));
  /* Assign a flag ID to each matching ScDefSite and collect flag IDs per guard. */
  for (int i = 0; i < w->nguards; i++) {
    const ScGuardSite *g = &w->guards[i];
    const char *nm = nt_str(nt, g->call_node, "name");
    int bit = nm && sp_streq(nm, "new") ? SC_GIVEN_NEW : (nm && sp_streq(nm, "allocate") ? SC_GIVEN_ALLOC : 0);
    if (!bit || (bit == SC_GIVEN_NEW && !g->need_new) || (bit == SC_GIVEN_ALLOC && !g->need_alloc)) continue;
    int alloc_call = 0, ac = 0;
    if (!sc_call_can_rewrite(nt, g->call_node, bit == SC_GIVEN_NEW, bit == SC_GIVEN_ALLOC, &alloc_call, &ac)) continue;
    int cap = 0;
    for (int j = 0; j < w->ndefs; j++) {
      ScDefSite *d = &w->defs[j];
      if (!sc_def_matches_guard(w, d, g, bit)) continue;
      int *fslot = bit == SC_GIVEN_NEW ? &d->flag_new : &d->flag_alloc;
      if (*fslot < 0) *fslot = next_flag++;
      int fid = *fslot, seen = 0;
      for (int k = 0; k < g_nflags[i]; k++)
        if (g_flags[i][k] == fid) { seen = 1; break; }
      if (!seen) {
        if (g_nflags[i] == cap) {
          cap = cap ? cap * 2 : 4;
          g_flags[i] = sp_xrealloc(g_flags[i], sizeof(int) * (size_t)cap);
        }
        g_flags[i][g_nflags[i]++] = fid;
      }
    }
    if (g_nflags[i] > 0) {
      g_applied[i] = bit;
      g_alloc[i] = alloc_call;
      g_ac[i] = ac;
    }
  }
  /* When a constant class/module key has >= 2 eligible DefNodes for `new` or
     `allocate` with at least one inside a deferred body (method/loop/block),
     rename earlier deferred DefNodes so guarded calls dispatch to the latest
     executed definition rather than whichever one was registered last. */
  for (int i = 0; i < w->nguards; i++) {
    int bit = g_applied[i];
    if (!bit) continue;
    const ScGuardSite *g = &w->guards[i];
    if (!g->key || g->is_lvar || sc_type_find_in(w->all_types, w->nall_types, g->key) < 0) continue;
    int blk = nt_ref(nt, g->call_node, "block");
    if (blk >= 0 && nt_subtree_has_kind(nt, blk, NK_SingletonClassNode)) continue;
    /* Check if a version slot was already created for (g->key, bit). */
    int existing = -1;
    for (int j = 0; j < w->ndefs; j++) {
      ScDefSite *d = &w->defs[j];
      int vs = bit == SC_GIVEN_NEW ? d->ver_slot_new : d->ver_slot_alloc;
      if (vs >= 0 && d->key && !d->is_lvar && sp_streq(d->key, g->key)) { existing = vs; break; }
    }
    if (existing >= 0) { g_vslot[i] = existing; continue; }
    if (!sc_can_rename_key(w, g->key, bit, g_applied)) continue;
    int nver = 0, has_def_deferred = 0, keep_idx = -1, last_any = -1;
    for (int j = 0; j < w->ndefs; j++) {
      if (!sc_def_is_versionable(nt, &w->defs[j], g->key, bit)) continue;
      nver++;
      last_any = j;
      if (w->defs[j].deferred) has_def_deferred = 1;
      else keep_idx = j;
    }
    if (nver < 2 || !has_def_deferred) continue;
    if (keep_idx < 0) keep_idx = last_any;
    int vslot = next_vslot++;
    int next_tag = 1;
    for (int j = 0; j < w->ndefs; j++) {
      ScDefSite *d = &w->defs[j];
      if (!sc_def_matches_guard(w, d, g, bit)) continue;
      if (!d->key || d->is_lvar || !sp_streq(d->key, g->key)) continue;
      int *vslot_p = bit == SC_GIVEN_NEW ? &d->ver_slot_new : &d->ver_slot_alloc;
      int *vtag_p = bit == SC_GIVEN_NEW ? &d->ver_tag_new : &d->ver_tag_alloc;
      *vslot_p = vslot;
      if (j != keep_idx && d->deferred && sc_def_is_versionable(nt, d, g->key, bit)) {
        *vtag_p = next_tag++;
        char mname[48];
        snprintf(mname, sizeof mname, "__spinel_sc_m%d", next_mid++);
        d->rename_to = sp_xstrdup(mname);
      }
      else {
        *vtag_p = 0;
      }
    }
    g_vslot[i] = vslot;
  }
  /* Rewrite guarded call sites first (so cloning any enclosing def captures the rewrite). */
  for (int i = 0; i < w->nguards; i++) {
    int bit = g_applied[i];
    if (!bit) continue;
    const ScGuardSite *g = &w->guards[i];
    int orig_recv = nt_ref(nt, g->call_node, "receiver");
    int orig_args = nt_ref(nt, g->call_node, "arguments");
    int orig_blk = nt_ref(nt, g->call_node, "block");
    int *stmts = NULL, ns = 0, cs = 0;
    int new_args = sc_stage_call_args(w, g->call_node, &stmts, &ns, &cs, 1);
    if (orig_recv >= 0) nt_node_set_ref(nt, g->call_node, "receiver", -1);
    if (orig_args >= 0) {
      nt_node_set_ref(nt, g->call_node, "arguments", -1);
      nt_node_reset(nt, orig_args, "NilNode");
    }
    if (orig_blk >= 0) nt_node_set_ref(nt, g->call_node, "block", -1);
    int call_copy = nt_clone_subtree(nt, g->call_node);
    if (call_copy < 0) { free(stmts); continue; }
    if (orig_recv >= 0) nt_node_set_ref(nt, call_copy, "receiver", orig_recv);
    if (new_args >= 0) nt_node_set_ref(nt, call_copy, "arguments", new_args);
    if (orig_blk >= 0) nt_node_set_ref(nt, call_copy, "block", orig_blk);
    int raise_node = sc_build_raise_node(nt, g_alloc[i], g_ac[i]);
    int pred = -1;
    for (int k = 0; k < g_nflags[i]; k++) {
      char gname[48];
      snprintf(gname, sizeof gname, "$__spinel_sc_g%d", g_flags[i][k]);
      int rd = ast_gvar_read(nt, gname);
      if (pred < 0) pred = rd;
      else {
        int orn = nt_new_node(nt, "OrNode");
        nt_node_set_ref(nt, orn, "left", pred);
        nt_node_set_ref(nt, orn, "right", rd);
        pred = orn;
      }
    }
    int base_if = nt_new_node(nt, "IfNode");
    int el = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, el, "statements", ast_stmts(nt, &raise_node, 1));
    nt_node_set_ref(nt, base_if, "predicate", pred);
    nt_node_set_ref(nt, base_if, "statements", ast_stmts(nt, &call_copy, 1));
    nt_node_set_ref(nt, base_if, "subsequent", el);
    int top_if = base_if;
    if (g_vslot[i] >= 0) {
      int vslot = g_vslot[i];
      char vname[48];
      snprintf(vname, sizeof vname, "$__spinel_sc_v%d", vslot);
      for (int j = w->ndefs - 1; j >= 0; j--) {
        const ScDefSite *d = &w->defs[j];
        int dv = bit == SC_GIVEN_NEW ? d->ver_slot_new : d->ver_slot_alloc;
        int dt = bit == SC_GIVEN_NEW ? d->ver_tag_new : d->ver_tag_alloc;
        if (dv != vslot || dt <= 0 || !d->rename_to) continue;
        int cargs = new_args >= 0 ? nt_clone_subtree(nt, new_args) : -1;
        int vrecv = sc_build_rooted_const_path(nt, g->key);
        int vcall = ast_call(nt, vrecv, d->rename_to, cargs);
        nt_copy_loc(nt, vcall, g->call_node);
        if (orig_blk >= 0) nt_node_set_ref(nt, vcall, "block", nt_clone_subtree(nt, orig_blk));
        int varg = ast_int(nt, dt);
        int vpred = ast_call(nt, ast_gvar_read(nt, vname), "==", ast_args(nt, &varg, 1));
        int vif = nt_new_node(nt, "IfNode");
        nt_node_set_ref(nt, vif, "predicate", vpred);
        nt_node_set_ref(nt, vif, "statements", ast_stmts(nt, &vcall, 1));
        nt_node_set_ref(nt, vif, "subsequent", top_if);
        top_if = vif;
      }
    }
    if (ns == 0) {
      int top_pred = nt_ref(nt, top_if, "predicate");
      int top_st = nt_ref(nt, top_if, "statements");
      int top_sub = nt_ref(nt, top_if, "subsequent");
      nt_node_reset(nt, top_if, "NilNode");
      nt_node_reset_keep_loc(nt, g->call_node, "IfNode");
      nt_node_set_ref(nt, g->call_node, "predicate", top_pred);
      nt_node_set_ref(nt, g->call_node, "statements", top_st);
      nt_node_set_ref(nt, g->call_node, "subsequent", top_sub);
    }
    else {
      SP_VEC_ENSURE(stmts, cs, ns + 1, 8);
      stmts[ns++] = top_if;
      int list = ast_stmts(nt, stmts, ns);
      nt_node_reset_keep_loc(nt, g->call_node, "ParenthesesNode");
      nt_node_set_ref(nt, g->call_node, "body", list);
    }
    free(stmts);
    w->changed = 1;
  }
  /* Wrap each referenced def site in post-order (inner before outer), merging
     all flags for the same AST node into a single wrap/splice. */
  int *d_done = sp_xcalloc((size_t)(w->ndefs > 0 ? w->ndefs : 1), sizeof(int));
  for (int j = 0; j < w->ndefs; j++) {
    if (d_done[j]) continue;
    ScDefSite *d = &w->defs[j];
    if (d->flag_new < 0 && d->flag_alloc < 0) continue;
    int target = d->node;
    int *fids = NULL, nf = 0, fcap = 0;
    int *vslots = NULL, *vtags = NULL, nv = 0, vcap = 0;
    const char *rename_to = NULL;
    for (int k = j; k < w->ndefs; k++) {
      if (w->defs[k].node != target) continue;
      d_done[k] = 1;
      if (!rename_to && w->defs[k].rename_to) rename_to = w->defs[k].rename_to;
      int pair[2] = { w->defs[k].flag_new, w->defs[k].flag_alloc };
      for (int p = 0; p < 2; p++) {
        if (pair[p] < 0) continue;
        int seen = 0;
        for (int q = 0; q < nf; q++) if (fids[q] == pair[p]) { seen = 1; break; }
        if (!seen) {
          SP_VEC_ENSURE(fids, fcap, nf + 1, 4);
          fids[nf++] = pair[p];
        }
      }
      int vp[2][2] = { { w->defs[k].ver_slot_new, w->defs[k].ver_tag_new },
                       { w->defs[k].ver_slot_alloc, w->defs[k].ver_tag_alloc } };
      for (int p = 0; p < 2; p++) {
        if (vp[p][0] < 0) continue;
        int seen = 0;
        for (int q = 0; q < nv; q++) if (vslots[q] == vp[p][0]) { seen = 1; break; }
        if (!seen) {
          if (nv == vcap) {
            vcap = vcap ? vcap * 2 : 4;
            vslots = sp_xrealloc(vslots, sizeof(int) * (size_t)vcap);
            vtags = sp_xrealloc(vtags, sizeof(int) * (size_t)vcap);
          }
          vslots[nv] = vp[p][0];
          vtags[nv] = vp[p][1];
          nv++;
        }
      }
    }
    if (nf <= 0) { free(fids); free(vslots); free(vtags); continue; }
    int *stmts = sp_xmalloc(sizeof(int) * (size_t)(nf + nv + 2));
    int ns = 0;
    for (int q = 0; q < nf; q++) {
      char gname[48];
      snprintf(gname, sizeof gname, "$__spinel_sc_g%d", fids[q]);
      stmts[ns++] = ast_gvar_write(nt, gname, nt_new_node(nt, "TrueNode"));
    }
    for (int q = 0; q < nv; q++) {
      char vname[48];
      snprintf(vname, sizeof vname, "$__spinel_sc_v%d", vslots[q]);
      stmts[ns++] = ast_gvar_write(nt, vname, ast_int(nt, vtags[q]));
    }
    free(fids);
    free(vslots);
    free(vtags);
    NodeKind dk = nt_kind(nt, target);
    char *orig_def_name = rename_to && dk == NK_DefNode && nt_str(nt, target, "name")
                          ? sp_xstrdup(nt_str(nt, target, "name")) : NULL;
    int wrap_if = (dk == NK_DefNode && nt_ref(nt, target, "receiver") < 0) ||
                  dk == NK_AliasMethodNode;
    if (!wrap_if && dk == NK_CallNode) {
      int r = nt_ref(nt, target, "receiver");
      if (r < 0 || nt_kind(nt, nt_paren_single(nt, r)) == NK_SelfNode) {
        const char *nm = nt_str(nt, target, "name");
        if (nm && (is_mixin_call(nm) || is_alias_method_name(nm) || is_define_method_name(nm) || is_send_family(nm)))
          wrap_if = 1;
      }
    }
    if (dk == NK_SingletonClassNode) {
      int body = nt_ref(nt, target, "body");
      if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
        nt_arr_splice(nt, body, "body", 0, 0, stmts, ns);
      }
      else {
        if (body >= 0) stmts[ns++] = body;
        int list = ast_stmts(nt, stmts, ns);
        nt_node_set_ref(nt, target, "body", list);
      }
      w->changed = 1;
    }
    else if (wrap_if) {
      int dclone = nt_clone_subtree(nt, target);
      if (dclone >= 0) {
        if (rename_to && dk == NK_DefNode) nt_node_set_str(nt, dclone, "name", rename_to);
        stmts[ns++] = dclone;
        if (orig_def_name) stmts[ns++] = ast_sym(nt, orig_def_name);
        int list = ast_stmts(nt, stmts, ns);
        nt_node_reset_keep_loc(nt, target, "IfNode");
        nt_node_set_ref(nt, target, "predicate", nt_new_node(nt, "TrueNode"));
        nt_node_set_ref(nt, target, "statements", list);
        w->changed = 1;
      }
    }
    else {
      int dclone = nt_clone_subtree(nt, target);
      if (dclone >= 0) {
        if (rename_to && dk == NK_DefNode) nt_node_set_str(nt, dclone, "name", rename_to);
        stmts[ns++] = dclone;
        if (orig_def_name) stmts[ns++] = ast_sym(nt, orig_def_name);
        int list = ast_stmts(nt, stmts, ns);
        nt_node_reset_keep_loc(nt, target, "ParenthesesNode");
        nt_node_set_ref(nt, target, "body", list);
        w->changed = 1;
      }
    }
    free(orig_def_name);
    free(stmts);
  }
  free(d_done);
  for (int i = 0; i < w->nguards; i++) free(g_flags[i]);
  free(g_flags);
  free(g_nflags);
  free(g_vslot);
  free(g_ac);
  free(g_alloc);
  free(g_applied);
}

typedef struct {
  const char *key;
  int is_lvar;
  int is_cls;
} ScBodyCtx;

/* Walk the body of a nested `class << self` inside a singleton-class body to
   record receiverless `def new`/`def allocate` (and mixins/aliases) with
   guaranteed vs possible flow and inner-node def sites. */
static void sc_walk_nested_sclass_self(SclassNewWalk *w, int n, const ScBodyCtx *ctx, int owner_sclass,
                                       int in_cond, int *must_mask, int *may_mask) {
  if (n < 0) return;
  NodeTable *nt = w->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_StatementsNode) {
    int nb = 0;
    const int *bs = nt_arr(nt, n, "body", &nb);
    for (int i = 0; i < nb; i++)
      sc_walk_nested_sclass_self(w, bs[i], ctx, owner_sclass, in_cond, must_mask, may_mask);
    return;
  }
  if (k == NK_ParenthesesNode) {
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "body"), ctx, owner_sclass, 1, must_mask, may_mask);
    return;
  }
  if (k == NK_ElseNode) {
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "statements"), ctx, owner_sclass, 1, must_mask, may_mask);
    return;
  }
  if (k == NK_DefinedNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return;
  if (k == NK_IfNode || k == NK_UnlessNode) {
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "predicate"), ctx, owner_sclass, 1, must_mask, may_mask);
    int b_must = *must_mask, b_may = *may_mask;
    int m1_must = b_must, m1_may = b_may, m2_must = b_must, m2_may = b_may;
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "statements"), ctx, owner_sclass, 1, &m1_must, &m1_may);
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, k == NK_UnlessNode ? "else_clause" : "subsequent"),
                               ctx, owner_sclass, 1, &m2_must, &m2_may);
    *must_mask = m1_must & m2_must;
    *may_mask = m1_may | m2_may;
    return;
  }
  if (k == NK_CaseNode || k == NK_CaseMatchNode) {
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "predicate"), ctx, owner_sclass, 1, must_mask, may_mask);
    int b_must = *must_mask, b_may = *may_mask;
    int all_must = SC_GIVEN_BOTH, any_may = b_may, has_branch = 0;
    int nc = 0;
    const int *cs = nt_arr(nt, n, "conditions", &nc);
    for (int i = 0; i < nc; i++) {
      int cn = cs[i];
      NodeKind ck = nt_kind(nt, cn);
      int bm_must = b_must, bm_may = b_may;
      if (ck == NK_WhenNode) {
        int nw = 0;
        const int *ws = nt_arr(nt, cn, "conditions", &nw);
        for (int j = 0; j < nw; j++)
          sc_walk_nested_sclass_self(w, ws[j], ctx, owner_sclass, 1, &bm_must, &bm_may);
      }
      else if (ck == NK_InNode)
        sc_walk_nested_sclass_self(w, nt_ref(nt, cn, "pattern"), ctx, owner_sclass, 1, &bm_must, &bm_may);
      sc_walk_nested_sclass_self(w, nt_ref(nt, cn, "statements"), ctx, owner_sclass, 1, &bm_must, &bm_may);
      all_must &= bm_must;
      any_may |= bm_may;
      has_branch = 1;
    }
    int ec = nt_ref(nt, n, "else_clause");
    if (ec >= 0) {
      int em_must = b_must, em_may = b_may;
      sc_walk_nested_sclass_self(w, ec, ctx, owner_sclass, 1, &em_must, &em_may);
      all_must &= em_must;
      any_may |= em_may;
      has_branch = 1;
    }
    else {
      all_must &= b_must;
    }
    *must_mask = has_branch ? all_must : b_must;
    *may_mask = any_may;
    return;
  }
  if (k == NK_BeginNode) {
    int b_must = *must_mask, b_may = *may_mask;
    int try_must = b_must, try_may = b_may;
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "statements"), ctx, owner_sclass, 1, &try_must, &try_may);
    int norm_must = try_must, norm_may = try_may;
    int ec = nt_ref(nt, n, "else_clause");
    if (ec >= 0)
      sc_walk_nested_sclass_self(w, nt_ref(nt, ec, "statements"), ctx, owner_sclass, 1, &norm_must, &norm_may);
    int merged_must = norm_must, merged_may = norm_may | try_may;
    for (int rc = nt_ref(nt, n, "rescue_clause"); rc >= 0; rc = nt_ref(nt, rc, "subsequent")) {
      int rm_must = b_must, rm_may = b_may | try_may;
      int ne = 0;
      const int *ex = nt_arr(nt, rc, "exceptions", &ne);
      for (int i = 0; i < ne; i++)
        sc_walk_nested_sclass_self(w, ex[i], ctx, owner_sclass, 1, &rm_must, &rm_may);
      sc_walk_nested_sclass_self(w, nt_ref(nt, rc, "statements"), ctx, owner_sclass, 1, &rm_must, &rm_may);
      merged_must &= rm_must;
      merged_may |= rm_may;
    }
    int en = nt_ref(nt, n, "ensure_clause");
    if (en >= 0) {
      int en_must = b_must, en_may = merged_may;
      sc_walk_nested_sclass_self(w, nt_ref(nt, en, "statements"), ctx, owner_sclass, 1, &en_must, &en_may);
      *must_mask = merged_must | (en_must & ~b_must);
      *may_mask = en_may;
    }
    else {
      *must_mask = merged_must;
      *may_mask = merged_may;
    }
    return;
  }
  if (k == NK_AndNode || k == NK_OrNode) {
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "left"), ctx, owner_sclass, 1, must_mask, may_mask);
    int r_must = *must_mask, r_may = *may_mask;
    sc_walk_nested_sclass_self(w, nt_ref(nt, n, "right"), ctx, owner_sclass, 1, &r_must, &r_may);
    *may_mask |= r_may;
    return;
  }
  if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) {
    int l_must = *must_mask, l_may = *may_mask;
    int ch = -1;
    for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
      sc_walk_nested_sclass_self(w, ch, ctx, owner_sclass, 1, &l_must, &l_may);
    *may_mask |= l_may;
    return;
  }
  if (k == NK_DefNode) {
    if (nt_ref(nt, n, "receiver") < 0) {
      const char *nm = nt_str(nt, n, "name");
      int dm = (nm && sp_streq(nm, "new") ? SC_GIVEN_NEW : 0) |
               (nm && sp_streq(nm, "allocate") ? SC_GIVEN_ALLOC : 0);
      if (dm) {
        *must_mask |= dm;
        *may_mask |= dm;
        sc_record_all_def_count(w, ctx->key, ctx->is_lvar, dm);
        sc_record_def_site(w, n, ctx->key, ctx->is_lvar, dm);
      }
    }
    return;
  }
  if (k == NK_AliasMethodNode) {
    int nn = nt_ref(nt, n, "new_name");
    int dm = SC_GIVEN_BOTH;
    if (nn >= 0 && nt_kind(nt, nn) == NK_SymbolNode) {
      const char *nm = nt_str(nt, nn, "value");
      dm = (nm && sp_streq(nm, "new") ? SC_GIVEN_NEW : 0) |
           (nm && sp_streq(nm, "allocate") ? SC_GIVEN_ALLOC : 0);
    }
    if (dm) {
      *must_mask |= dm;
      *may_mask |= dm;
      sc_record_def_site(w, n, ctx->key, ctx->is_lvar, dm);
    }
    return;
  }
  if (k == NK_CallNode) {
    int recv = nt_ref(nt, n, "receiver");
    if (recv < 0 || nt_kind(nt, nt_paren_single(nt, recv)) == NK_SelfNode) {
      const char *nm = nt_str(nt, n, "name");
      if (nm && is_mixin_call(nm)) {
        *must_mask |= SC_GIVEN_BOTH;
        *may_mask |= SC_GIVEN_BOTH;
        sc_record_def_site(w, in_cond ? n : owner_sclass, ctx->key, ctx->is_lvar, SC_GIVEN_BOTH);
        return;
      }
      if (nm && (is_define_method_name(nm) || is_alias_method_name(nm))) {
        int ac = 0;
        const int *av = nt_call_args(nt, n, &ac);
        const char *an = NULL;
        if (ac >= 1) {
          NodeKind ak = nt_kind(nt, av[0]);
          an = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
             : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
        }
        int dm = an ? ((sp_streq(an, "new") ? SC_GIVEN_NEW : 0) |
                       (sp_streq(an, "allocate") ? SC_GIVEN_ALLOC : 0))
                    : SC_GIVEN_BOTH;
        if (dm) {
          *must_mask |= dm;
          *may_mask |= dm;
          sc_record_def_site(w, n, ctx->key, ctx->is_lvar, dm);
        }
        return;
      }
      if (nm && is_send_family(nm)) {
        int dm = sclass_new_given_mask(nt, n);
        if (dm) {
          *must_mask |= dm;
          *may_mask |= dm;
          sc_record_def_site(w, n, ctx->key, ctx->is_lvar, dm);
        }
        return;
      }
    }
  }
  if (k == NK_SymbolNode) {
    const char *nm = nt_str(nt, n, "value");
    int dm = (nm && sp_streq(nm, "new") ? SC_GIVEN_NEW : 0) |
             (nm && sp_streq(nm, "allocate") ? SC_GIVEN_ALLOC : 0);
    if (dm) {
      *must_mask |= dm;
      *may_mask |= dm;
      sc_record_def_site(w, owner_sclass, ctx->key, ctx->is_lvar, dm);
    }
    return;
  }
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    sc_walk_nested_sclass_self(w, ch, ctx, owner_sclass, 1, must_mask, may_mask);
}

/* Walk statements and expressions of a singleton-class body in left-to-right
   evaluation order, updating *must_mask (guaranteed on all paths) and
   *may_mask (possible on some path) as definitions on self execute, and
   rewriting or guarding bare/self `new` and `allocate` calls. */
static void sc_walk_sclass_body(SclassNewWalk *w, int n, const ScBodyCtx *ctx, int *must_mask, int *may_mask) {
  if (n < 0) return;
  NodeTable *nt = w->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_StatementsNode) {
    int nb = 0;
    const int *bs = nt_arr(nt, n, "body", &nb);
    for (int i = 0; i < nb; i++)
      sc_walk_sclass_body(w, bs[i], ctx, must_mask, may_mask);
    return;
  }
  if (k == NK_ParenthesesNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "body"), ctx, must_mask, may_mask);
    return;
  }
  if (k == NK_ElseNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "statements"), ctx, must_mask, may_mask);
    return;
  }
  if (k == NK_BeginNode) {
    int b_must = *must_mask, b_may = *may_mask;
    ScMustSnapshot sb = {0}, sacc = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    int try_must = b_must, try_may = b_may;
    sc_walk_sclass_body(w, nt_ref(nt, n, "statements"), ctx, &try_must, &try_may);
    int norm_must = try_must, norm_may = try_may;
    int ec = nt_ref(nt, n, "else_clause");
    if (ec >= 0)
      sc_walk_sclass_body(w, nt_ref(nt, ec, "statements"), ctx, &norm_must, &norm_may);
    if (!w->collect_only) sacc = sc_must_save(w);
    int merged_must = norm_must, merged_may = norm_may | try_may;
    for (int rc = nt_ref(nt, n, "rescue_clause"); rc >= 0; rc = nt_ref(nt, rc, "subsequent")) {
      if (!w->collect_only) sc_must_restore(w, &sb);
      int rm_must = b_must, rm_may = b_may | try_may;
      int ne = 0;
      const int *ex = nt_arr(nt, rc, "exceptions", &ne);
      for (int i = 0; i < ne; i++)
        sc_walk_sclass_body(w, ex[i], ctx, &rm_must, &rm_may);
      sc_walk_sclass_body(w, nt_ref(nt, rc, "statements"), ctx, &rm_must, &rm_may);
      merged_must &= rm_must;
      merged_may |= rm_may;
      if (!w->collect_only) {
        sc_must_intersect(w, &sacc);
        sc_must_free(&sacc);
        sacc = sc_must_save(w);
      }
    }
    int en = nt_ref(nt, n, "ensure_clause");
    if (en >= 0) {
      if (!w->collect_only) sc_must_restore(w, &sb);
      int en_must = b_must, en_may = merged_may;
      sc_walk_sclass_body(w, nt_ref(nt, en, "statements"), ctx, &en_must, &en_may);
      *must_mask = merged_must | (en_must & ~b_must);
      *may_mask = en_may;
      if (!w->collect_only) sc_must_union(w, &sacc);
    }
    else {
      *must_mask = merged_must;
      *may_mask = merged_may;
      if (!w->collect_only) sc_must_restore(w, &sacc);
    }
    if (!w->collect_only) { sc_must_free(&sb); sc_must_free(&sacc); }
    return;
  }
  if (k == NK_IfNode || k == NK_UnlessNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "predicate"), ctx, must_mask, may_mask);
    int b_must = *must_mask, b_may = *may_mask;
    int m1_must = b_must, m1_may = b_may, m2_must = b_must, m2_may = b_may;
    ScMustSnapshot sb = {0}, sm1 = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    sc_walk_sclass_body(w, nt_ref(nt, n, "statements"), ctx, &m1_must, &m1_may);
    if (!w->collect_only) { sm1 = sc_must_save(w); sc_must_restore(w, &sb); }
    sc_walk_sclass_body(w, nt_ref(nt, n, k == NK_UnlessNode ? "else_clause" : "subsequent"),
                        ctx, &m2_must, &m2_may);
    *must_mask = m1_must & m2_must;
    *may_mask = m1_may | m2_may;
    if (!w->collect_only) {
      sc_must_intersect(w, &sm1);
      sc_must_free(&sb);
      sc_must_free(&sm1);
    }
    return;
  }
  if (k == NK_CaseNode || k == NK_CaseMatchNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "predicate"), ctx, must_mask, may_mask);
    int b_must = *must_mask, b_may = *may_mask;
    int all_must = SC_GIVEN_BOTH, any_may = b_may, has_branch = 0;
    ScMustSnapshot sb = {0}, sacc = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    int nc = 0;
    const int *cs = nt_arr(nt, n, "conditions", &nc);
    for (int i = 0; i < nc; i++) {
      int cn = cs[i];
      NodeKind ck = nt_kind(nt, cn);
      if (!w->collect_only) sc_must_restore(w, &sb);
      int bm_must = b_must, bm_may = b_may;
      if (ck == NK_WhenNode) {
        int nw = 0;
        const int *ws = nt_arr(nt, cn, "conditions", &nw);
        for (int j = 0; j < nw; j++)
          sc_walk_sclass_body(w, ws[j], ctx, &bm_must, &bm_may);
      }
      else if (ck == NK_InNode) {
        sc_walk_sclass_body(w, nt_ref(nt, cn, "pattern"), ctx, &bm_must, &bm_may);
      }
      sc_walk_sclass_body(w, nt_ref(nt, cn, "statements"), ctx, &bm_must, &bm_may);
      all_must &= bm_must;
      any_may |= bm_may;
      if (!w->collect_only) {
        if (!has_branch) sacc = sc_must_save(w);
        else { sc_must_intersect(w, &sacc); sc_must_free(&sacc); sacc = sc_must_save(w); }
      }
      has_branch = 1;
    }
    if (!w->collect_only) sc_must_restore(w, &sb);
    int ec = nt_ref(nt, n, "else_clause");
    if (ec >= 0) {
      int em_must = b_must, em_may = b_may;
      sc_walk_sclass_body(w, ec, ctx, &em_must, &em_may);
      all_must &= em_must;
      any_may |= em_may;
      if (!w->collect_only && has_branch) sc_must_intersect(w, &sacc);
      has_branch = 1;
    }
    else {
      all_must &= b_must;
      if (!w->collect_only && has_branch) sc_must_intersect(w, &sacc);
    }
    *must_mask = has_branch ? all_must : b_must;
    *may_mask = any_may;
    if (!w->collect_only) { sc_must_free(&sb); if (has_branch) sc_must_free(&sacc); }
    return;
  }
  if (k == NK_AndNode || k == NK_OrNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "left"), ctx, must_mask, may_mask);
    ScMustSnapshot sb = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    int r_must = *must_mask, r_may = *may_mask;
    sc_walk_sclass_body(w, nt_ref(nt, n, "right"), ctx, &r_must, &r_may);
    *may_mask |= r_may;
    if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
    return;
  }
  if (k == NK_DefinedNode) return;
  if (k == NK_DefNode) {
    int recv = nt_ref(nt, n, "receiver");
    if (recv >= 0) sc_walk_sclass_body(w, recv, ctx, must_mask, may_mask);
    ScMustSnapshot sb = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    int prev_self = w->self_cls_idx;
    w->self_cls_idx = -1;
    w->deferred++;
    SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
    w->lscope[w->nlscope++] = n;
    sc_walk_node(w, nt_ref(nt, n, "parameters"));
    sc_walk_node(w, nt_ref(nt, n, "body"));
    w->nlscope--;
    w->deferred--;
    w->self_cls_idx = prev_self;
    if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
    int dm = sclass_new_given_on_self_mask(nt, n);
    if (dm) {
      *must_mask |= dm;
      *may_mask |= dm;
      sc_record_all_def_count(w, ctx->key, ctx->is_lvar, dm);
      sc_record_def_site(w, n, ctx->key, ctx->is_lvar, dm);
    }
    return;
  }
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    sc_walk_node(w, n);
    return;
  }
  if (k == NK_SingletonClassNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "expression"), ctx, must_mask, may_mask);
    sc_walk_sclass_node(w, n, 1);
    int e = nt_paren_single(nt, nt_ref(nt, n, "expression"));
    if (e >= 0 && nt_kind(nt, e) == NK_SelfNode) {
      int sm_must = 0, sm_may = 0;
      sc_walk_nested_sclass_self(w, nt_ref(nt, n, "body"), ctx, n, 0, &sm_must, &sm_may);
      *must_mask |= sm_must;
      *may_mask |= sm_may;
    }
    return;
  }
  if (k == NK_LambdaNode) {
    sc_walk_node(w, n);
    int lm = sclass_new_given_on_self_mask(nt, n);
    *must_mask |= lm;
    *may_mask |= lm;
    return;
  }
  if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) {
    ScMustSnapshot sb = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    int l_must = *must_mask, l_may = *may_mask;
    w->deferred++;
    int ch = -1;
    for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
      sc_walk_sclass_body(w, ch, ctx, &l_must, &l_may);
    w->deferred--;
    *may_mask |= l_may;
    if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
    return;
  }
  if (k == NK_CallNode) {
    sc_walk_sclass_body(w, nt_ref(nt, n, "receiver"), ctx, must_mask, may_mask);
    sc_walk_sclass_body(w, nt_ref(nt, n, "arguments"), ctx, must_mask, may_mask);
    int blk = nt_ref(nt, n, "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockArgumentNode)
      sc_walk_sclass_body(w, blk, ctx, must_mask, may_mask);
    if (!w->collect_only) {
      int must_cur = *must_mask | w->global_mask | w->dyn_mask | sc_given_mask_for(w, 0, ctx->key, ctx->is_lvar);
      int may_cur = *may_mask | w->may_global_mask | w->may_dyn_mask | sc_given_mask_for(w, 2, ctx->key, ctx->is_lvar);
      if (w->deferred > 0)
        may_cur |= w->all_global_mask | w->all_dyn_mask | sc_given_mask_for(w, 1, ctx->key, ctx->is_lvar);
      int rw_new = !(may_cur & SC_GIVEN_NEW);
      int rw_alloc = ctx->is_cls && !(may_cur & SC_GIVEN_ALLOC);
      if ((rw_new || rw_alloc) && sclass_new_rewrite_call(w, n, rw_new, rw_alloc)) {
        w->changed = 1;
        return;
      }
      const char *nm = nt_str(nt, n, "name");
      int r = nt_ref(nt, n, "receiver");
      if (nm && (sp_streq(nm, "new") || sp_streq(nm, "allocate")) &&
          (r < 0 || nt_kind(nt, nt_paren_single(nt, r)) == NK_SelfNode)) {
        int multi_new = ctx->key && !ctx->is_lvar && sc_key_has_deferred_multi(w, ctx->key, SC_GIVEN_NEW);
        int multi_alloc = ctx->is_cls && ctx->key && !ctx->is_lvar && sc_key_has_deferred_multi(w, ctx->key, SC_GIVEN_ALLOC);
        int need_new = (may_cur & SC_GIVEN_NEW) && (!(must_cur & SC_GIVEN_NEW) || multi_new);
        int need_alloc = ctx->is_cls && (may_cur & SC_GIVEN_ALLOC) && (!(must_cur & SC_GIVEN_ALLOC) || multi_alloc);
        sc_record_guard_site(w, n, ctx->key, ctx->is_lvar, ctx->is_cls, need_new, need_alloc);
      }
    }
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
      if (w->iters < 0) w->iters = !sclass_new_iters_reopened(nt);
      if (w->iters && sclass_new_keeps_self(nt, n)) {
        ScMustSnapshot sb = {0};
        if (!w->collect_only) sb = sc_must_save(w);
        int bm_must = *must_mask, bm_may = *may_mask;
        w->deferred++;
        SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
        w->lscope[w->nlscope++] = blk;
        sc_walk_sclass_body(w, nt_ref(nt, blk, "parameters"), ctx, &bm_must, &bm_may);
        sc_walk_sclass_body(w, nt_ref(nt, blk, "body"), ctx, &bm_must, &bm_may);
        w->nlscope--;
        w->deferred--;
        *may_mask |= bm_may;
        if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
      }
      else {
        sc_walk_node(w, blk);
        int bm = sclass_new_given_on_self_mask(nt, blk);
        *must_mask |= bm;
        *may_mask |= bm;
      }
    }
    int cm = sclass_new_call_self_mask(nt, n);
    if (cm) {
      *must_mask |= cm;
      *may_mask |= cm;
      sc_record_def_site(w, n, ctx->key, ctx->is_lvar, cm);
    }
    return;
  }
  int ch = -1;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    sc_walk_sclass_body(w, ch, ctx, must_mask, may_mask);
}

static void sc_walk_sclass_node(SclassNewWalk *w, int n, int walked_expr) {
  NodeTable *nt = w->nt;
  int expr = nt_ref(nt, n, "expression");
  if (!walked_expr) sc_walk_node(w, expr);
  int use_all = w->collect_only || w->deferred > 0;
  const ScTypeEntry *types = use_all ? w->all_types : w->types;
  int ntypes = use_all ? w->nall_types : w->ntypes;
  int e = nt_paren_single(nt, expr);
  char *key = NULL;
  int is_lvar = 0, is_cls = 0;
  if (e >= 0) {
    NodeKind ek = nt_kind(nt, e);
    if (ek == NK_SelfNode) {
      if (w->self_cls_idx >= 0) {
        const ScTypeEntry *st = w->collect_only ? w->all_types : w->types;
        key = sp_xstrdup(st[w->self_cls_idx].name);
        is_cls = st[w->self_cls_idx].is_class;
      }
    }
    else if (nt_is_const_ref_kind(ek)) {
      key = sc_resolve_const(w, use_all, e);
      if (key) {
        int ti = sc_type_find_in(types, ntypes, key);
        if (ti >= 0) is_cls = types[ti].is_class;
      }
    }
    else if (ek == NK_LocalVariableReadNode) {
      const char *vn = nt_str(nt, e, "name");
      if (vn) {
        int sid = sc_lvar_scope(w, vn);
        size_t len = strlen(vn) + 32;
        key = sp_xmalloc(len);
        snprintf(key, len, "L:%d:%s", sid, vn);
        is_lvar = 1;
      }
    }
  }
  int prev_self = w->self_cls_idx;
  w->self_cls_idx = -1;
  SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
  w->lscope[w->nlscope++] = n;
  int body_must = 0, body_may = 0;
  ScBodyCtx bctx = { .key = key, .is_lvar = is_lvar, .is_cls = is_cls };
  sc_walk_sclass_body(w, nt_ref(nt, n, "body"), &bctx, &body_must, &body_may);
  w->nlscope--;
  w->self_cls_idx = prev_self;
  if (w->collect_only) {
    if (body_may) {
      if (key) sc_given_add_in(&w->all_given, &w->nall_given, &w->call_given, key, body_may);
      else w->all_dyn_mask |= body_may;
    }
  }
  else {
    if (body_must) {
      if (key) sc_given_add_in(&w->given, &w->ngiven, &w->cgiven, key, body_must);
      else w->dyn_mask |= body_must;
    }
    if (body_may) {
      if (key) sc_given_add_in(&w->may_given, &w->nmay_given, &w->cmay_given, key, body_may);
      else w->may_dyn_mask |= body_may;
    }
  }
  free(key);
}

static void sc_walk_node(SclassNewWalk *w, int n) {
  if (n < 0) return;
  NodeTable *nt = w->nt;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ProgramNode) {
    SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
    w->lscope[w->nlscope++] = n;
    sc_walk_node(w, nt_ref(nt, n, "statements"));
    w->nlscope--;
    return;
  }
  if (k == NK_DefinedNode) return;
  if (k == NK_IfNode || k == NK_UnlessNode) {
    sc_walk_node(w, nt_ref(nt, n, "predicate"));
    int then_n = nt_ref(nt, n, "statements");
    int else_n = nt_ref(nt, n, k == NK_UnlessNode ? "else_clause" : "subsequent");
    if (w->collect_only) {
      sc_walk_node(w, then_n);
      sc_walk_node(w, else_n);
      return;
    }
    ScMustSnapshot sb = sc_must_save(w);
    sc_walk_node(w, then_n);
    ScMustSnapshot sm1 = sc_must_save(w);
    sc_must_restore(w, &sb);
    sc_walk_node(w, else_n);
    sc_must_intersect(w, &sm1);
    sc_must_free(&sb);
    sc_must_free(&sm1);
    return;
  }
  if (k == NK_CaseNode || k == NK_CaseMatchNode) {
    sc_walk_node(w, nt_ref(nt, n, "predicate"));
    int nc = 0;
    const int *cs = nt_arr(nt, n, "conditions", &nc);
    int ec = nt_ref(nt, n, "else_clause");
    if (w->collect_only) {
      for (int i = 0; i < nc; i++) sc_walk_node(w, cs[i]);
      sc_walk_node(w, ec);
      return;
    }
    ScMustSnapshot sb = sc_must_save(w), sacc = {0};
    int has_branch = 0;
    for (int i = 0; i < nc; i++) {
      sc_must_restore(w, &sb);
      sc_walk_node(w, cs[i]);
      if (!has_branch) sacc = sc_must_save(w);
      else { sc_must_intersect(w, &sacc); sc_must_free(&sacc); sacc = sc_must_save(w); }
      has_branch = 1;
    }
    sc_must_restore(w, &sb);
    if (ec >= 0) sc_walk_node(w, ec);
    if (has_branch) sc_must_intersect(w, &sacc);
    sc_must_free(&sb);
    if (has_branch) sc_must_free(&sacc);
    return;
  }
  if (k == NK_BeginNode) {
    if (w->collect_only) { sc_walk_children(w, n); return; }
    ScMustSnapshot sb = sc_must_save(w);
    sc_walk_node(w, nt_ref(nt, n, "statements"));
    int ec = nt_ref(nt, n, "else_clause");
    if (ec >= 0) sc_walk_node(w, nt_ref(nt, ec, "statements"));
    ScMustSnapshot sacc = sc_must_save(w);
    for (int rc = nt_ref(nt, n, "rescue_clause"); rc >= 0; rc = nt_ref(nt, rc, "subsequent")) {
      sc_must_restore(w, &sb);
      int ne = 0;
      const int *ex = nt_arr(nt, rc, "exceptions", &ne);
      for (int i = 0; i < ne; i++) sc_walk_node(w, ex[i]);
      sc_walk_node(w, nt_ref(nt, rc, "statements"));
      sc_must_intersect(w, &sacc);
      sc_must_free(&sacc);
      sacc = sc_must_save(w);
    }
    int en = nt_ref(nt, n, "ensure_clause");
    if (en >= 0) {
      sc_must_restore(w, &sb);
      sc_walk_node(w, nt_ref(nt, en, "statements"));
      sc_must_union(w, &sacc);
    }
    else {
      sc_must_restore(w, &sacc);
    }
    sc_must_free(&sb);
    sc_must_free(&sacc);
    return;
  }
  if (k == NK_AndNode || k == NK_OrNode) {
    sc_walk_node(w, nt_ref(nt, n, "left"));
    if (w->collect_only) { sc_walk_node(w, nt_ref(nt, n, "right")); return; }
    ScMustSnapshot sb = sc_must_save(w);
    sc_walk_node(w, nt_ref(nt, n, "right"));
    sc_must_restore(w, &sb);
    sc_must_free(&sb);
    return;
  }
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    int cp = nt_ref(nt, n, "constant_path");
    int sup = k == NK_ClassNode ? nt_ref(nt, n, "superclass") : -1;
    if (sup >= 0) sc_walk_node(w, sup);
    int use_all = w->collect_only || w->deferred > 0;
    char *full = NULL;
    if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0) {
      const char *nm = nt_str(nt, cp, "name");
      int base_found = 0;
      char *base = nm ? sc_resolve_const_ex(w, use_all, nt_ref(nt, cp, "parent"), &base_found) : NULL;
      if (base && base_found) full = sc_join_ns(base, nm);
      free(base);
    }
    if (!full) {
      int rooted = 0;
      char *rel = sc_const_rel_path(nt, cp, &rooted);
      full = rel ? (rooted || w->nns == 0 ? sp_xstrdup(rel) : sc_join_ns(w->ns[w->nns - 1], rel)) : NULL;
      free(rel);
    }
    char *sup_name = sup >= 0 ? sc_resolve_const(w, use_all, sup) : NULL;
    int tidx = -1;
    if (full) {
      if (w->collect_only)
        tidx = sc_type_register_in(&w->all_types, &w->nall_types, &w->call_types, full, sup_name, k == NK_ClassNode);
      else
        tidx = sc_type_register_in(&w->types, &w->ntypes, &w->ctypes, full, sup_name, k == NK_ClassNode);
    }
    free(sup_name);
    int prev_self = w->self_cls_idx;
    w->self_cls_idx = tidx;
    int pushed_ns = 0;
    if (full) {
      SP_VEC_ENSURE(w->ns, w->cns, w->nns + 1, 16);
      w->ns[w->nns++] = full;
      pushed_ns = 1;
    }
    SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
    w->lscope[w->nlscope++] = n;
    int body = nt_ref(nt, n, "body");
    int is_cm = k == NK_ClassNode && full && (sp_streq(full, "Class") || sp_streq(full, "Module"));
    if (is_cm && body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
      int nb = 0;
      const int *bs = nt_arr(nt, body, "body", &nb);
      for (int i = 0; i < nb; i++) {
        sc_walk_node(w, bs[i]);
        int m = sclass_new_given_mask(nt, bs[i]);
        if (w->collect_only) w->all_global_mask |= m;
        else {
          w->global_mask |= m;
          w->may_global_mask |= m;
          if (m) sc_record_def_site(w, bs[i], NULL, 0, m);
        }
      }
    }
    else {
      sc_walk_node(w, body);
      if (is_cm) {
        int m = sclass_new_given_mask(nt, body);
        if (w->collect_only) w->all_global_mask |= m;
        else {
          w->global_mask |= m;
          w->may_global_mask |= m;
          if (m) sc_record_def_site(w, body, NULL, 0, m);
        }
      }
    }
    w->nlscope--;
    if (pushed_ns) { free(w->ns[--w->nns]); }
    w->self_cls_idx = prev_self;
    return;
  }
  if (k == NK_SingletonClassNode) {
    sc_walk_sclass_node(w, n, 0);
    return;
  }
  if (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode) {
    ScMustSnapshot sb = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    w->deferred++;
    sc_walk_children(w, n);
    w->deferred--;
    if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
    return;
  }
  if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) {
    int prev_self = w->self_cls_idx;
    int keep_self = 0;
    if (k == NK_DefNode) {
      int recv = nt_ref(nt, n, "receiver");
      if (recv >= 0) sc_walk_node(w, recv);
      int r = nt_paren_single(nt, recv);
      if (r >= 0 && nt_kind(nt, r) == NK_SelfNode) keep_self = 1;
    }
    ScMustSnapshot sb = {0};
    if (!w->collect_only) sb = sc_must_save(w);
    if (!keep_self) w->self_cls_idx = -1;
    w->deferred++;
    SP_VEC_ENSURE(w->lscope, w->clscope, w->nlscope + 1, 16);
    w->lscope[w->nlscope++] = n;
    if (k == NK_DefNode) {
      sc_walk_node(w, nt_ref(nt, n, "parameters"));
      sc_walk_node(w, nt_ref(nt, n, "body"));
    }
    else {
      sc_walk_children(w, n);
    }
    w->nlscope--;
    w->deferred--;
    w->self_cls_idx = prev_self;
    if (!w->collect_only) { sc_must_restore(w, &sb); sc_must_free(&sb); }
    return;
  }
  sc_walk_children(w, n);
}

/* The body of `class << x` runs with the singleton class as self, which makes no instance */
int desugar_sclass_body_new(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int has_sclass = 0;
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) { (void)sc; has_sclass = 1; break; }
  if (!has_sclass) return 0;
  SclassNewWalk w = { .c = c, .nt = nt, .iters = -1, .self_cls_idx = -1 };
  w.collect_only = 1;
  sc_walk_node(&w, nt->root_id);
  w.collect_only = 0;
  sc_walk_node(&w, nt->root_id);
  sc_apply_deferred_guards(&w);
  for (int i = 0; i < w.nns; i++) free(w.ns[i]);
  free(w.ns);
  free(w.lscope);
  for (int i = 0; i < w.ntypes; i++) { free(w.types[i].name); free(w.types[i].super); }
  free(w.types);
  for (int i = 0; i < w.ngiven; i++) free(w.given[i].key);
  free(w.given);
  for (int i = 0; i < w.nmay_given; i++) free(w.may_given[i].key);
  free(w.may_given);
  for (int i = 0; i < w.nall_types; i++) { free(w.all_types[i].name); free(w.all_types[i].super); }
  free(w.all_types);
  for (int i = 0; i < w.nall_given; i++) free(w.all_given[i].key);
  free(w.all_given);
  for (int i = 0; i < w.ndefs; i++) { free(w.defs[i].key); free(w.defs[i].rename_to); }
  free(w.defs);
  for (int i = 0; i < w.nguards; i++) free(w.guards[i].key);
  free(w.guards);
  if (w.changed) comp_grow_node_arrays(c);
  return w.changed;
}

/* Is every one of the n statements a call that mixes a module in or declares attributes, or parentheses around such? */
static int all_mixin_or_attr_calls(const NodeTable *nt, const int *st, int n) {
  static const char *const names[] = { "include", "extend", "prepend", "attr_reader", "attr_writer", "attr_accessor", NULL };
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) == NK_ParenthesesNode) {
      int in = nt_ref(nt, st[i], "body"), pn = 0;
      const int *pv = in >= 0 && nt_kind(nt, in) == NK_StatementsNode ? nt_arr(nt, in, "body", &pn) : NULL;
      if (!all_mixin_or_attr_calls(nt, pv, pn)) return 0;
    }
    else if (nt_kind(nt, st[i]) != NK_CallNode || !str_in(nt_str(nt, st[i], "name"), names)) return 0;
  }
  return n > 0;
}
/* `(b.extend(ClassMethods))` or `(attr_reader :x; include M)` as a statement of body: what the parentheses hold
   stands there itself, as the passes that look for such a statement read it. The value of the body is the same.
   (Parentheses around another statement stay: the desugars ahead of this one write some.) */
static int paren_statements_out(NodeTable *nt, int body) {
  int bn = 0, changed = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; ) {
    int in = nt_kind(nt, bb[i]) == NK_ParenthesesNode ? nt_ref(nt, bb[i], "body") : -1, pn = 0;
    const int *pv = in >= 0 && nt_kind(nt, in) == NK_StatementsNode ? nt_arr(nt, in, "body", &pn) : NULL;
    if (!all_mixin_or_attr_calls(nt, pv, pn)) { i++; continue; }
    nt_arr_splice(nt, body, "body", i, 1, pv, pn);
    bb = nt_arr(nt, body, "body", &bn);
    changed = 1;
  }
  return changed;
}
int desugar_sclass_plain_begin(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  static const NodeKind bodies[] = { NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode };
  for (int k = 0; k < 3; k++) NT_FOREACH_KIND(nt, bodies[k], d) changed |= paren_statements_out(nt, nt_ref(nt, d, "body"));
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (is_mixin_hook_def_name(nt_str(nt, d, "name"))) changed |= paren_statements_out(nt, nt_ref(nt, d, "body"));
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (is_mixin_hook_def_name(nt_str(nt, d, "name")))
      for (int g = 0; g < 16 && hook_paren_recv_hoist(nt, d); g++) changed = 1;
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, d) changed |= plain_begin_unwrap(nt, nt_ref(nt, d, "body"));
  /* (a begin whose ensure does nothing at the top level, `begin; module Enumerable; ...; end; ensure; nil; end`) */
  NT_FOREACH_KIND(nt, NK_ProgramNode, d) changed |= plain_begin_unwrap_ex(nt, nt_ref(nt, d, "statements"), 2, 0);
  /* (a class's or a module's too, `begin attr_reader :label end`, whose statements declare as bare ones do; a begin
     last in the body only where nothing reads the definition's value (an_node_dropped): the body's value is the
     begin's) */
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_ModuleNode : NK_ClassNode, d) {
      const char *mn = pass ? class_def_bare_name(nt, d) : NULL;
      if ((mn && is_builtin_module_name(mn)) || (pass && plain_begin_holds_bare_mf(nt, nt_ref(nt, d, "body")))) {
        changed |= plain_begin_unwrap(nt, nt_ref(nt, d, "body"));
        continue;
      }
      changed |= plain_begin_unwrap_decls(nt, nt_ref(nt, d, "body"), an_node_dropped(c, d));
    }
  /* `class << self; include M if c; end` in a class or module body: the include's effect on the singleton class is
     the body's `extend M if c`, which the passes take under a condition (sclass_cond_includes_out) */
  /* (a singleton class body last in the body only where the definition's value is dropped, a statement before
     another or one of the program's own: the body's value is its last statement's, which the moved statement after
     the singleton class body would change) */
  int prog = nt_ref(nt, 0, "statements"), *dropped = NULL, nd = 0, cd = 0;
  NT_FOREACH_KIND(nt, NK_StatementsNode, s) {
    int sn = 0;
    const int *ss = nt_arr(nt, s, "body", &sn);
    for (int i = 0; i < sn; i++)
      if ((nt_kind(nt, ss[i]) == NK_ClassNode || nt_kind(nt, ss[i]) == NK_ModuleNode) && (i < sn - 1 || s == prog)) {
        SP_VEC_ENSURE(dropped, cd, nd + 1, 16);
        dropped[nd++] = ss[i];
      }
  }
  for (int pass = 0; pass < 2; pass++)
    NT_FOREACH_KIND(nt, pass ? NK_ModuleNode : NK_ClassNode, d) {
      int dr = 0;
      for (int j = 0; j < nd && !dr; j++) dr = dropped[j] == d;
      changed |= sclass_cond_includes_out(nt, nt_ref(nt, d, "body"), dr);
    }
  free(dropped);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
/* A mixin a class or module body guards by the module's presence, where the module is surely there:
     include M if defined?(M)                -> include M
     begin; include M; rescue NameError; end -> include M
   The walk takes the program's statements in the order they run (prog_top_seq), those of a class or module body in
   their place, and keeps the constants they define: what a statement under a condition, in a block or in a method
   defines is not kept, so a constant found is there, and defined?(M) is true and reading M raises nothing, whichever
   of the name the lookup takes. The passes read the bare mixin as the body's own; under the guard an extend, or a
   mixin of a module, reached some of its readers only. A program that removes a constant is left as written. */
typedef struct { const char *name; int scope, in, file; } GmConst;   /* scope: the one it is defined in; in: the one its body opens; file: the file it is known in, 0 for all */
typedef struct { GmConst *v; int n, cap, *slot, nslot, nscope, file, priv; ANameHash names, nonmod, loose, inner; } GmWalk;
/* (names: what the program defines or spells as a Symbol or String; nonmod: the constants some definition of which is
   no module; loose: ...stands under a condition, in a block or in a method;
   inner: ...is not a statement of the top level; priv: private_constant is called) */
typedef struct GmCref { int scope; const char *name; const struct GmCref *up; } GmCref;
static void gm_name(ANameHash *h, const char *nm) { if (nm && !anh_has(h, nm)) anh_add(h, nm); }
static unsigned gm_hash(int scope, const char *nm) {
  unsigned h = 2166136261u ^ (unsigned)scope * 2654435761u;
  for (; *nm; nm++) h = (h ^ (unsigned char)*nm) * 16777619u;
  return h;
}
/* Constant nm of scope, or NULL; add: made where there is none */
static GmConst *gm_const(GmWalk *g, int scope, const char *nm, int add) {
  if (add && g->n * 2 >= g->nslot) {
    g->nslot = g->nslot ? g->nslot * 2 : 64;
    g->slot = sp_xrealloc(g->slot, sizeof(int) * (size_t)g->nslot);
    for (int i = 0; i < g->nslot; i++) g->slot[i] = -1;
    for (int i = 0; i < g->n; i++) {
      unsigned q = gm_hash(g->v[i].scope, g->v[i].name) & (unsigned)(g->nslot - 1);
      while (g->slot[q] >= 0) q = (q + 1) & (unsigned)(g->nslot - 1);
      g->slot[q] = i;
    }
  }
  if (!g->nslot) return NULL;
  unsigned q = gm_hash(scope, nm) & (unsigned)(g->nslot - 1);
  for (; g->slot[q] >= 0; q = (q + 1) & (unsigned)(g->nslot - 1)) {
    GmConst *k = &g->v[g->slot[q]];
    if (k->scope == scope && sp_streq(k->name, nm)) return k;
  }
  if (!add) return NULL;
  SP_VEC_ENSURE(g->v, g->cap, g->n + 1, 64);
  g->slot[q] = g->n;
  g->v[g->n] = (GmConst){ nm, scope, g->nscope++, g->file };
  return &g->v[g->n++];
}
/* Is the value v of a constant write a `Module.new`? */
static int gm_module_new(const NodeTable *nt, int v) {
  int r = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
  return r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && is_module_new(nt_str(nt, r, "name"), nt_str(nt, v, "name"));
}
/* The names the walk is asked of; 0 where the program may remove a constant */
static int gm_names(const NodeTable *nt, const int *par, GmWalk *g) {
  static const NodeKind wk[] = { NK_ModuleNode, NK_ClassNode, NK_ConstantWriteNode, NK_ConstantTargetNode, NK_ConstantOrWriteNode,
                                 NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode, NK_ConstantPathWriteNode, NK_ConstantPathTargetNode,
                                 NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  NT_FOREACH_KIND(nt, NK_DefNode, d) gm_name(&g->names, nt_str(nt, d, "name"));
  NT_FOREACH_KIND(nt, NK_SymbolNode, s) gm_name(&g->names, nt_str(nt, s, "value"));
  NT_FOREACH_KIND(nt, NK_StringNode, s) gm_name(&g->names, nt_str(nt, s, "content"));
  if (anh_has(&g->names, "remove_const")) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, s) {
    const char *nm = nt_str(nt, s, "name");
    if (nm && sp_streq(nm, "remove_const")) return 0;
    if (nm && sp_streq(nm, "private_constant")) g->priv = 1;
  }
  for (size_t q = 0; q < sizeof wk / sizeof *wk; q++)
    NT_FOREACH_KIND(nt, wk[q], w) {
      int t = nt_ref(nt, w, nt_is_class_or_mod_kind(wk[q]) ? "constant_path" : "target");
      const char *nm = t >= 0 ? nt_str(nt, t, "name") : nt_str(nt, w, "name");
      if (wk[q] != NK_ModuleNode && !(wk[q] == NK_ConstantWriteNode && gm_module_new(nt, nt_ref(nt, w, "value")))) gm_name(&g->nonmod, nm);
      int l = par[w], b = l >= 0 && nt_kind(nt, l) == NK_StatementsNode ? par[l] : -1;
      if (b < 0 || !(nt_is_class_or_mod_kind(nt_kind(nt, b)) || nt_kind(nt, b) == NK_ProgramNode) ||
          (t >= 0 && nt_kind(nt, t) == NK_ConstantPathNode)) gm_name(&g->loose, nm);
      if (b < 0 || nt_kind(nt, b) != NK_ProgramNode) gm_name(&g->inner, nm);
    }
  return 1;
}
/* The constant the reference ref names in the bodies cref, surely defined by now, or NULL */
static const GmConst *gm_lookup(const NodeTable *nt, GmWalk *g, int ref, const GmCref *cref) {
  const char *nm = ref >= 0 && nt_is_const_ref_kind(nt_kind(nt, ref)) ? nt_str(nt, ref, "name") : NULL;
  if (!nm) return NULL;
  const GmConst *k = NULL;
  if (nt_kind(nt, ref) == NK_ConstantPathNode) {
    int p = nt_ref(nt, ref, "parent"), scope = 0;
    if (g->priv) return NULL;   /* (a private constant is not read by a path) */
    if (p >= 0) {
      const GmConst *o = gm_lookup(nt, g, p, cref);
      if (!o || anh_has(&g->loose, o->name)) return NULL;   /* (one the walk did not keep may be the nearer) */
      /* (a superclass or a module mixed in is asked ahead of the top level) */
      if (nt_kind(nt, p) == NK_ConstantReadNode && o->scope == 0 && cref->scope != 0 && anh_has(&g->inner, o->name)) return NULL;
      scope = o->in;
    }
    k = gm_const(g, scope, nm, 0);
  }
  else for (; cref && !k; cref = cref->up) k = gm_const(g, cref->scope, nm, 0);
  return k && (!k->file || k->file == g->file) && (k->file || !g->file) ? k : NULL;
}
/* Is predicate e sure to hold in cref: defined?(M) of such a constant, or an `&&` of them? */
static int gm_pred_holds(const NodeTable *nt, GmWalk *g, int e, const GmCref *cref) {
  e = nt_paren_single(nt, e);
  if (e < 0) return 0;
  if (nt_kind(nt, e) == NK_AndNode) return gm_pred_holds(nt, g, nt_ref(nt, e, "left"), cref) && gm_pred_holds(nt, g, nt_ref(nt, e, "right"), cref);
  return nt_kind(nt, e) == NK_DefinedNode && gm_lookup(nt, g, nt_paren_single(nt, nt_ref(nt, e, "value")), cref) != NULL;
}
/* Is statement s an include, extend or prepend on the body's own class? */
static int gm_mixin_stmt(const NodeTable *nt, int s) {
  const char *nm = nt_kind(nt, s) == NK_CallNode && nt_ref(nt, s, "block") < 0 ? nt_str(nt, s, "name") : NULL;
  int r = nm ? nt_ref(nt, s, "receiver") : -1;
  return nm && (is_include_name(nm) || is_extend_name(nm) || is_prepend_name(nm)) && (r < 0 || nt_kind(nt, r) == NK_SelfNode);
}
/* ...one that raises nothing: every argument a module there by now, none of them named as a body around it is (a
   cyclic include), and no method of the program's run by it */
static int gm_mixin_quiet(const NodeTable *nt, GmWalk *g, int s, const GmCref *cref) {
  static const char *const runs[3][3] = { { "include", "included", "append_features" }, { "extend", "extended", "extend_object" },
                                          { "prepend", "prepended", "prepend_features" } };
  if (!gm_mixin_stmt(nt, s)) return 0;
  const char *nm = nt_str(nt, s, "name");
  const char *const *h = runs[is_include_name(nm) ? 0 : is_extend_name(nm) ? 1 : 2];
  for (int i = 0; i < 3; i++) if (anh_has(&g->names, h[i])) return 0;
  int n = 0; const int *av = nt_call_args(nt, s, &n);
  for (int i = 0; i < n; i++) {
    const GmConst *k = gm_lookup(nt, g, av[i], cref);
    if (!k || anh_has(&g->nonmod, k->name)) return 0;
    for (const GmCref *b = cref; b; b = b->up) if (b->name && sp_streq(b->name, k->name)) return 0;
  }
  return n > 0;
}
/* Put the first k statements of list `from` in statement i's place in body, with i itself kept after them (keep) */
static void gm_splice(NodeTable *nt, int body, int i, int from, int k, int keep) {
  int m = 0;
  const int *fs = nt_arr(nt, from, "body", &m);
  if (k > m) k = m;
  if (k <= 0) {
    if (!keep) nt_arr_splice(nt, body, "body", i, 1, NULL, 0);
    return;
  }
  int sbuf[64], *moved = k <= 64 ? sbuf : sp_xmalloc(sizeof(int) * (size_t)k);
  memcpy(moved, fs, sizeof(int) * (size_t)k);
  nt_arr_splice(nt, from, "body", 0, k, NULL, 0);
  nt_arr_splice(nt, body, "body", i, keep ? 0 : 1, moved, k);
  if (moved != sbuf) free(moved);
}
static int gm_body(NodeTable *nt, GmWalk *g, int body, const GmCref *cref);
/* A statement of the top level or of a body that defines a constant: kept, and the body it opens walked */
static int gm_define(NodeTable *nt, GmWalk *g, int s, const GmCref *cref) {
  NodeKind k = nt_kind(nt, s);
  if (k == NK_ConstantWriteNode || k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode) {   /* (what the constant held is not in it any more) */
    if (nt_str(nt, s, "name")) gm_const(g, cref->scope, nt_str(nt, s, "name"), 1)->in = g->nscope++;
    return 0;
  }
  if (!nt_is_module_body_kind(k)) return 0;
  GmCref in = { -1, NULL, cref };
  if (k == NK_SingletonClassNode) in.scope = g->nscope++;
  else {
    int cp = nt_ref(nt, s, "constant_path"), p = cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode ? nt_ref(nt, cp, "parent") : -1;
    in.name = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    int scope = cref->scope;
    if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode) {
      const GmConst *o = p >= 0 ? gm_lookup(nt, g, p, cref) : NULL;
      scope = p < 0 ? 0 : o && !anh_has(&g->loose, o->name) ? o->in : -1;
    }
    in.scope = in.name && scope >= 0 ? gm_const(g, scope, in.name, 1)->in : g->nscope++;
  }
  return gm_body(nt, g, nt_ref(nt, s, "body"), &in);
}
static int gm_body(NodeTable *nt, GmWalk *g, int body, const GmCref *cref) {
  int changed = 0, n = 0;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  for (int i = 0; nt_arr(nt, body, "body", &n) && i < n; i++) {
    int s = nt_arr(nt, body, "body", &n)[i], m = 0, k = 0;
    changed |= gm_define(nt, g, s, cref);
    int in = nt_kind(nt, s) == NK_IfNode || nt_kind(nt, s) == NK_BeginNode ? nt_ref(nt, s, "statements") : -1;
    const int *is = in >= 0 && nt_kind(nt, in) == NK_StatementsNode ? nt_arr(nt, in, "body", &m) : NULL;
    if (!is || !m) continue;
    if (nt_kind(nt, s) == NK_IfNode) {
      while (k < m && !gm_mixin_stmt(nt, is[k])) k++;
      if (k == m || !gm_pred_holds(nt, g, nt_ref(nt, s, "predicate"), cref)) continue;
      gm_splice(nt, body, i--, in, m, 0);   /* (what stood in it is asked in its turn) */
      changed = 1;
    }
    else if (nt_ref(nt, s, "rescue_clause") >= 0) {
      while (k < m && gm_mixin_quiet(nt, g, is[k], cref)) k++;
      if (!k) continue;
      int keep = k < m || nt_ref(nt, s, "else_clause") >= 0 || nt_ref(nt, s, "ensure_clause") >= 0;
      gm_splice(nt, body, i, in, k, keep);
      i += k - !keep;
      changed = 1;
    }
  }
  return changed;
}
/* Is there a mixin in an if, or in a begin with a rescue, that is a statement of a class or module body? */
static int gm_any(const NodeTable *nt, const int *par) {
  NT_FOREACH_KIND(nt, NK_CallNode, s) {
    if (!gm_mixin_stmt(nt, s)) continue;
    int l = par[s], g = l >= 0 && nt_kind(nt, l) == NK_StatementsNode ? par[l] : -1, b = g >= 0 ? par[g] : -1;
    if (b >= 0 && nt_kind(nt, b) == NK_StatementsNode && par[b] >= 0 && nt_is_module_body_kind(nt_kind(nt, par[b])) &&
        (nt_kind(nt, g) == NK_IfNode || nt_kind(nt, g) == NK_BeginNode)) return 1;
  }
  return 0;
}
int desugar_guarded_mixins(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  if (!gm_any(nt, par)) return 0;
  GmWalk g = { .nscope = 1 };
  int changed = 0;
  if (gm_names(nt, par, &g)) {
    int n = 0, *file = NULL, *top = prog_top_seq(c, &n, &file), nr = nt_nroots(nt);
    /* (a file that a condition, a rescue or a body loads, or that a top-level return may leave early, knows its own
       constants only, and no other file knows them) */
    unsigned char *own = sp_xcalloc((size_t)(nr > 0 ? nr : 1), 1);
    for (int f = 1; f < nr; f++) own[f] = nt_root(nt, f) < 0 || prog_load_deferred(c, f) || nt_int(nt, nt_root(nt, f), "load_stmt", -1) >= 0;
    GmCref main = { 0, NULL, NULL };
    for (int i = 0; i < n; i++) {
      int f = file[i];
      if (f > 0 && f < nr && !own[f] && nt_kind(nt, top[i]) != NK_DefNode && !nt_is_module_body_kind(nt_kind(nt, top[i])) && nt_subtree_has_kind(nt, top[i], NK_ReturnNode)) own[f] = 1;
      g.file = f > 0 && f < nr && own[f] ? f : 0;
      changed |= gm_define(nt, &g, top[i], &main);
    }
    free(own); free(top); free(file);
  }
  free(g.v); free(g.slot); anh_free(&g.names); anh_free(&g.nonmod); anh_free(&g.loose); anh_free(&g.inner);
  return changed;
}
/* A predicate that reads the same in the singleton class body as in the class body around it: no self, no call
   without a receiver, no local or instance variable */
static int sclass_pred_portable(const NodeTable *nt, int n) {
  if (n < 0) return 1;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SelfNode || k == NK_YieldNode || k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_DefNode ||
      k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode || k == NK_BlockNode || k == NK_LambdaNode ||
      nt_is_lvar_kind(k) || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode)
    return 0;
  if (nt_is_ivar_kind(k)) return 0;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) return 0;
  /* (a call reads the same at the later spot only on ARGV, ENV or a literal: one on a class may see the defs the
     move puts before it, `K.respond_to?(:late)`) */
  if (k == NK_CallNode) {
    int r = nt_ref(nt, n, "receiver");
    while (r >= 0 && nt_kind(nt, r) == NK_CallNode) r = nt_ref(nt, r, "receiver");
    NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NONE;
    const char *rn = rk == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
    if (!(rn && (sp_streq(rn, "ARGV") || sp_streq(rn, "ENV"))) && !nt_is_simple_literal_kind(rk)) return 0;
  }
  { int ch; for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (!sclass_pred_portable(nt, ch)) return 0; }
  return 1;
}
/* Does the singleton class body sb write a constant (one the predicate or the module name would then read in the
   class body instead)? */
static int sclass_writes_const(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  switch (nt_kind(nt, n)) {
  case NK_ConstantWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantOperatorWriteNode:
  case NK_ConstantPathWriteNode: case NK_ConstantPathAndWriteNode: case NK_ConstantPathOrWriteNode:
  case NK_ConstantPathOperatorWriteNode: return 1;
  case NK_DefNode: return 0;
  default: break;
  }
  { int ch; for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (sclass_writes_const(nt, ch)) return 1; }
  return 0;
}
/* Does the class body define a singleton `extend` of its own (`def self.extend`, or `def extend` in a `class <<
   self`), which the moved `extend M` would call where the include did not? */
static int sclass_own_extend(const NodeTable *nt, int body) {
  int bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    NodeKind k = nt_kind(nt, bb[i]);
    if (k == NK_DefNode && nt_ref(nt, bb[i], "receiver") >= 0 && sp_streq(nt_str(nt, bb[i], "name"), "extend")) return 1;
    if (k == NK_SingletonClassNode) {
      int sb = nt_ref(nt, bb[i], "body"), sn = 0;
      const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn) : NULL;
      for (int j = 0; j < sn; j++)
        if (nt_kind(nt, ss[j]) == NK_DefNode && sp_streq(nt_str(nt, ss[j], "name"), "extend")) return 1;
    }
  }
  return 0;
}
/* A module of the program named mn with no singleton method of its own (no hook an include or extend would call)? */
static int sclass_plain_module(const NodeTable *nt, const char *mn) {
  int found = 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, d) {
    const char *dn = class_def_bare_name(nt, d);
    if (!dn || !sp_streq(dn, mn)) continue;
    found = 1;
    int b = nt_ref(nt, d, "body"), bn = 0;
    const int *bs = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      NodeKind k = nt_kind(nt, bs[i]);
      if (k == NK_SingletonClassNode || (k == NK_DefNode && nt_ref(nt, bs[i], "receiver") >= 0)) return 0;
      if (k == NK_CallNode && nt_ref(nt, bs[i], "receiver") < 0) {
        const char *cn = nt_str(nt, bs[i], "name");
        if (cn && (sp_streq(cn, "extend") || sp_streq(cn, "module_function") || sp_streq(cn, "define_singleton_method"))) return 0;
      }
    }
  }
  return found;
}
/* Is statement list b, a branch of the if, `include M` calls alone, M plain modules of the program? */
static int sclass_branch_includes(const NodeTable *nt, int b) {
  if (b < 0) return 1;
  if (nt_kind(nt, b) == NK_ElseNode) b = nt_ref(nt, b, "statements");
  if (b < 0) return 1;
  int bn = 0;
  const int *bs = nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
  if (!bs || bn == 0) return 0;
  for (int i = 0; i < bn; i++) {
    int st = bs[i], ac = 0;
    if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0 ||
        !nt_str(nt, st, "name") || !sp_streq(nt_str(nt, st, "name"), "include")) return 0;
    const int *av = nt_call_args(nt, st, &ac);
    if (ac < 1) return 0;
    for (int q = 0; q < ac; q++)
      if (nt_kind(nt, av[q]) != NK_ConstantReadNode || !sclass_plain_module(nt, nt_str(nt, av[q], "name"))) return 0;
  }
  return 1;
}
static int sclass_cond_include(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k != NK_IfNode && k != NK_UnlessNode) return 0;
  int sub = nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause");
  if (sub >= 0 && nt_kind(nt, sub) != NK_ElseNode) return 0;
  return sclass_pred_portable(nt, nt_ref(nt, st, "predicate")) && sclass_branch_includes(nt, nt_ref(nt, st, "statements")) &&
         sclass_branch_includes(nt, sub);
}
static void sclass_rename_includes(NodeTable *nt, int b) {
  if (b < 0) return;
  if (nt_kind(nt, b) == NK_ElseNode) b = nt_ref(nt, b, "statements");
  int bn = 0;
  const int *bs = b >= 0 ? nt_arr(nt, b, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) nt_node_set_str(nt, bs[i], "name", "extend");
}
/* (only the trailing run of such statements, behind which the sclass body has defs alone: the mixins keep their
   order, and a def of the singleton class stands in front of an extended module's method as of an included one) */
static int sclass_cond_includes_out(NodeTable *nt, int body, int dropped) {
  int bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  int changed = 0;
  if (sclass_own_extend(nt, body)) return 0;
  for (int i = 0; i < bn; i++) {
    int sc = bb[i];
    if (nt_kind(nt, sc) != NK_SingletonClassNode || nt_kind(nt, nt_ref(nt, sc, "expression")) != NK_SelfNode ||
        (i == bn - 1 && !dropped)) continue;
    int sb = nt_ref(nt, sc, "body"), sn = 0;
    const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn) : NULL;
    if (!ss || sclass_writes_const(nt, sb)) continue;
    int first = -1, ok = 1;
    for (int j = 0; j < sn && ok; j++) {
      if (sclass_cond_include(nt, ss[j])) { if (first < 0) first = j; }
      else if (first >= 0 && nt_kind(nt, ss[j]) != NK_DefNode) ok = 0;
    }
    if (!ok || first < 0) continue;
    int *keep = sp_xmalloc(sizeof(int) * (size_t)(sn + 1)), *move = sp_xmalloc(sizeof(int) * (size_t)(sn + 1));
    int nk = 0, nm = 0;
    for (int j = 0; j < sn; j++) {
      if (j >= first && sclass_cond_include(nt, ss[j])) {
        NodeKind k = nt_kind(nt, ss[j]);
        sclass_rename_includes(nt, nt_ref(nt, ss[j], "statements"));
        sclass_rename_includes(nt, nt_ref(nt, ss[j], k == NK_IfNode ? "subsequent" : "else_clause"));
        move[nm++] = ss[j];
      } else keep[nk++] = ss[j];
    }
    nt_node_set_arr(nt, sb, "body", keep, nk);
    nt_arr_splice(nt, body, "body", i + 1, 0, move, nm);
    free(keep); free(move);
    bb = nt_arr(nt, body, "body", &bn);
    i += nm;
    changed = 1;
  }
  return changed;
}
/* Does n call include, prepend or extend where the body runs it (not in a def's body)? */
static int pbu_has_mixin(const NodeTable *nt, int n) {
  if (n < 0 || nt_kind(nt, n) == NK_DefNode) return 0;
  if (nt_kind(nt, n) == NK_CallNode) {
    const char *cn = nt_str(nt, n, "name");
    if (cn && is_mixin_call(cn)) return 1;
  }
  { int ch; for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (pbu_has_mixin(nt, ch)) return 1; }
  return 0;
}
/* Is begin st's ensure clause one that does nothing, `ensure nil` or one of literals alone (an empty one too), around
   definitions alone? Then the begin runs as its statements do: the clause neither changes the value nor stops a
   raise or a jump. */
static int pbu_ensure_quiet(const NodeTable *nt, int st) {
  int en = nt_ref(nt, st, "ensure_clause");
  if (en < 0) return 1;
  /* (and a begin of definitions alone, defs, aliases and class or module bodies: one that may raise in its body keeps
     the begin, where the record reads the statements after the raise as ones that do not run) */
  int bs = nt_ref(nt, st, "statements"), bn = 0;
  const int *bv = bs >= 0 ? nt_arr(nt, bs, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    NodeKind k = nt_kind(nt, bv[i]);
    if (k != NK_DefNode && k != NK_AliasMethodNode && !nt_is_class_or_mod_kind(k)) return 0;
  }
  int es = nt_ref(nt, en, "statements"), n = 0;
  const int *v = es >= 0 ? nt_arr(nt, es, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, v[i]);
    if (k != NK_NilNode && k != NK_TrueNode && k != NK_FalseNode && k != NK_IntegerNode && k != NK_FloatNode &&
        k != NK_SymbolNode && k != NK_StringNode) return 0;
  }
  return 1;
}
/* mode 0: every plain begin; 1: not one with a mixin (which the record stages where the begin runs), nor the last
   statement where keep_last; 2: only one whose ensure does nothing (pbu_ensure_quiet), at the top level, where a
   plain begin is read as it stands */
static int plain_begin_unwrap_ex(NodeTable *nt, int body, int mode, int keep_last) {
  int changed = 0;
  {
    int bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      int st = bb[i];
      if (nt_kind(nt, st) != NK_BeginNode || nt_ref(nt, st, "rescue_clause") >= 0 ||
          nt_ref(nt, st, "else_clause") >= 0 || !pbu_ensure_quiet(nt, st) ||
          (mode == 2 && nt_ref(nt, st, "ensure_clause") < 0))
        continue;
      if (mode == 1 && (pbu_has_mixin(nt, st) || (keep_last && i == bn - 1))) continue;
      int s = nt_ref(nt, st, "statements"), sn = 0;
      const int *ss = s >= 0 && nt_kind(nt, s) == NK_StatementsNode ? nt_arr(nt, s, "body", &sn) : NULL;
      if (!ss && s >= 0) continue;
      /* (an empty begin is nil, which nothing in a body reads but its last statement) */
      if (sn == 0 && i == bn - 1) continue;
      nt_arr_splice(nt, body, "body", i, 1, ss, sn);
      /* (the begin, out of the tree, holds its statements no more: a parent map built from the table finds the
         body they stand in now, not the begin's list) */
      if (s >= 0) nt_node_set_arr(nt, s, "body", NULL, 0);
      nt_node_set_ref(nt, st, "statements", -1);
      nt_node_set_ref(nt, st, "ensure_clause", -1);
      bb = nt_arr(nt, body, "body", &bn);
      /* (the spliced statements are looked at again: a begin among them, `begin begin ... end end`, is unwrapped
         too; each splice takes one begin out, so this ends) */
      i -= 1;
      changed = 1;
    }
  }
  return changed;
}
static int plain_begin_unwrap(NodeTable *nt, int body) { return plain_begin_unwrap_ex(nt, body, 0, 0); }
static int plain_begin_unwrap_decls(NodeTable *nt, int body, int dropped) {
  return plain_begin_unwrap_ex(nt, body, 1, !dropped);
}
/* `module M; def un(s) = ..; alias un2 un; end` where M is included under a run-time condition
   (`include M if c`): the alias is a copy of the def it names, made where the alias stands,

     alias un2 un  ->  def un2(s) = ..   (a copy of un's def)

   so the include's guarded copies carry it as they carry un (a conditional include leaves M out of the class's
   list of modules, which an unguarded alias is looked up through). Only for a def of M's own body before the
   alias, the alias's names literal, and a body with no super or __method__, which an alias answers by the
   original's name. */
static int cia_conditional_include_of(const NodeTable *nt, const int *par, const char *mn) {
  int n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n; i++) {
    int id = v[i], an = 0;
    if (nt_ref(nt, id, "receiver") >= 0 || !nt_str(nt, id, "name") || !sp_streq(nt_str(nt, id, "name"), "include")) continue;
    const int *av = nt_call_args(nt, id, &an);
    int hit = 0;
    for (int a = 0; a < an && !hit; a++)
      hit = nt_kind(nt, av[a]) == NK_ConstantReadNode && nt_str(nt, av[a], "name") && sp_streq(nt_str(nt, av[a], "name"), mn);
    if (!hit) continue;
    int p = par[id], gp = p >= 0 ? par[p] : -1;
    if (!(p >= 0 && nt_kind(nt, p) == NK_StatementsNode && gp >= 0 &&
          (nt_is_class_or_mod_kind(nt_kind(nt, gp)) || nt_kind(nt, gp) == NK_SingletonClassNode)))
      return 1;
  }
  return 0;
}
/* (an alias statement, `alias nw od` or a bare `alias_method :nw, :od`: its literal names, else 0) */
static int cia_alias(const NodeTable *nt, int st, const char **nw, const char **od) {
  *nw = *od = NULL;
  if (nt_kind(nt, st) == NK_AliasMethodNode) {
    *nw = an_literal_name(nt, nt_ref(nt, st, "new_name"));
    *od = an_literal_name(nt, nt_ref(nt, st, "old_name"));
  }
  else if (nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0 && nt_ref(nt, st, "block") < 0 &&
           nt_str(nt, st, "name") && sp_streq(nt_str(nt, st, "name"), "alias_method")) {
    int an = 0;
    const int *av = nt_call_args(nt, st, &an);
    if (an == 2) { *nw = an_literal_name(nt, av[0]); *od = an_literal_name(nt, av[1]); }
  }
  return *nw && *od;
}
static NtWalkAction cia_unsafe_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  NodeKind k = nt_kind(nt, id);
  const char *n = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode ||
      (n && (sp_streq(n, "__method__") || sp_streq(n, "__callee__") || sp_streq(n, "binding")))) {
    *(int *)ud = 1;
    return NT_WALK_STOP;
  }
  return NT_WALK_CONTINUE;
}
int desugar_cond_include_aliases(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  for (int d = 0; d < n0; d++) {
    if (nt_kind(nt, d) != NK_ModuleNode) continue;
    const char *mn = class_def_bare_name(nt, d);
    int body = nt_ref(nt, d, "body"), bn = 0;
    const int *bb = mn && body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    int has_alias = 0;
    const char *anw, *aod;
    for (int i = 0; i < bn && !has_alias; i++) has_alias = cia_alias(nt, bb[i], &anw, &aod);
    if (!has_alias) continue;
    const int *par = nt_parents(nt);
    if (!par || !cia_conditional_include_of(nt, par, mn)) continue;
    for (int i = 0; i < bn; i++) {
      int al = bb[i];
      const char *nw, *od;
      if (!cia_alias(nt, al, &nw, &od) || sp_streq(nw, od)) continue;
      int src = -1;
      for (int j = 0; j < i; j++)
        if (nt_kind(nt, bb[j]) == NK_DefNode && nt_ref(nt, bb[j], "receiver") < 0 && nt_str(nt, bb[j], "name") &&
            sp_streq(nt_str(nt, bb[j], "name"), od)) src = bb[j];
      if (src < 0) continue;
      /* (nor where a visibility word stands ahead of the alias, whose copy takes the original's visibility at the
         alias, nor a statement other than a def or an alias) */
      int plain = 1;
      for (int j = 0; j < i && plain; j++) {
        const char *jn, *jo;
        plain = nt_kind(nt, bb[j]) == NK_DefNode || cia_alias(nt, bb[j], &jn, &jo);
      }
      if (!plain) continue;
      int unsafe = 0;
      nt_walk_preorder(nt, src, cia_unsafe_cb, &unsafe);
      if (unsafe) continue;
      int cp = nt_clone_subtree(nt, src);
      if (cp < 0) continue;
      /* (an alias of an alias is of the first method, which the clone has) */
      if (!nt_int(nt, cp, "alias_src", 0)) nt_node_set_int(nt, cp, "alias_src", src + 1);   /* (alias_src_def) */
      nt_node_set_str(nt, cp, "name", nw);
      nt_copy_loc(nt, cp, al);
      nt_replace_child(nt, body, al, cp);
      bb = nt_arr(nt, body, "body", &bn);
      changed = 1;
    }
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
int desugar_body_word_value(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, grown = 0, n0 = nt->count;
  for (int d = 0; d < n0; d++) {
    NodeKind dk = nt_kind(nt, d);
    if (dk != NK_ClassNode && dk != NK_ModuleNode) continue;
    int body = class_def_body(nt, d), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      int st = bb[i], wpar = -1;
      int w = bvw_find(nt, st, -1, &wpar, 0);
      if (w < 0 || nt_subtree_has_kind(nt, st, NK_DefNode)) continue;
      int nil = nt_new_node(nt, "NilNode");
      if (nil < 0) continue;
      nt_copy_loc(nt, nil, w);
      grown = 1;
      nt_replace_child(nt, wpar, w, nil);
      nt_arr_insert(nt, body, "body", i, w);
      bb = nt_arr(nt, body, "body", &bn);
      changed = 1;   /* (st is next, one further on: another word in it is taken then) */
    }
  }
  if (grown) comp_grow_node_arrays(c);
  return changed;
}

static int is_vis_word_name(const char *nm) {
  return nm && (sp_streq(nm, "private") || sp_streq(nm, "protected") || sp_streq(nm, "public"));
}
/* Does the program name a method of its own that `wanted` takes: a def, an alias, or a Symbol or
   String that may define one (define_method, alias_method, attr, a Struct member)? A Symbol a send takes is the
   word itself */
static int program_names_method(const NodeTable *nt, int (*wanted)(const char *)) {
  NT_FOREACH_KIND(nt, NK_DefNode, id)
    if (wanted(nt_str(nt, id, "name"))) return 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
    int nn = nt_ref(nt, id, "new_name");
    if (nn >= 0 && wanted(vis_arg_name(nt, nn))) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || is_send_family(nm)) continue;
    int ac = 0; const int *av = nt_call_args(nt, id, &ac);
    for (int i = 0; i < ac; i++)
      if (nt_is_str_or_sym_kind(nt_kind(nt, av[i])) &&
          wanted(vis_arg_name(nt, av[i]))) return 1;
  }
  return 0;
}
static int module_vis_word_walk(Compiler *c, int node) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
  int changed = 0;
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++) changed |= module_vis_word_walk(c, nt_ref_at(nt, node, i));
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int m = 0; const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) { changed |= module_vis_word_walk(c, ids[j]); ids = nt_arr_at(nt, node, i, &m); }
  }
  if (k != NK_CallNode || nt_ref(nt, node, "block") >= 0) return changed;
  const char *wn = nt_str(nt, node, "name");
  int rv = nt_ref(nt, node, "receiver"), an = nt_ref(nt, node, "arguments"), ac = 0;
  if (!is_vis_word_name(wn) ||
      (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || an < 0) return changed;
  const int *av = nt_arr(nt, an, "arguments", &ac);
  for (int i = 0; i < ac; i++)
    if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode) return changed;
  if (ac <= 0) return changed;
  int *args = sp_xmalloc(sizeof(int) * (size_t)ac);
  memcpy(args, av, sizeof(int) * (size_t)ac);
  for (int i = 0; i < ac; i++) {
    int sym = nt_kind(nt, args[i]) == NK_SymbolNode;
    const char *nm = nt_str(nt, args[i], sym ? "value" : "content");
    if (!nm) continue;
    char *copy = sp_xstrdup(nm);
    int str = nt_new_node(nt, "StringNode");
    nt_node_set_str(nt, str, "content", copy);
    int call = ast_call_args(nt, str, sym ? "to_sym" : "dup", NULL, 0);   /* (a String stays one: the word answers it) */
    comp_grow_node_arrays(c);
    c->nscope[str] = c->nscope[call] = c->nscope[node];
    c->node_cbody[str] = c->node_cbody[call] = c->node_cbody[node];
    args[i] = call;
    free(copy);
    changed = 1;
  }
  nt_node_set_arr(nt, an, "arguments", args, ac);
  free(args);
  return changed;
}
/* module H; def hide = private(:b); end; class C; extend H -> the word takes its name at run time
   (private("b".to_sym)): which class it changes is the one self is, which only the run tells */
int desugar_module_method_vis_words(Compiler *c) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_DefNode, id)
    if (nt_name_is(nt, id, SYM_TO_SYM) || nt_name_is(nt, id, SYM_DUP)) return 0;
  if (program_names_method(nt, is_vis_word_name)) return 0;
  /* (a protected method's allowed call would reach a method_missing at run time: every word stays as it is, as
     a public or private one beside a protected one decides what the name ends as) */
  if (program_names_method(nt, is_method_missing_name))
    NT_FOREACH_KIND(nt, NK_CallNode, id)
      if (nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "protected") && nt_ref(nt, id, "arguments") >= 0) return 0;
  ANameHash extended = {0};   /* the constants some `extend` call names */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (!nt_name_is(nt, id, SYM_EXTEND)) continue;
    int ac = 0; const int *av = nt_call_args(nt, id, &ac);
    for (int i = 0; i < ac; i++)
      if (nt_is_const_ref_kind(nt_kind(nt, av[i])) && nt_str(nt, av[i], "name")) anh_add(&extended, nt_str(nt, av[i], "name"));
  }
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, mod) {
    int cp = nt_ref(nt, mod, "constant_path"), body = nt_ref(nt, mod, "body"), m = 0;
    const char *mn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (!mn || body < 0 || nt_kind(nt, body) != NK_StatementsNode || !anh_has(&extended, mn)) continue;
    nt_arr(nt, body, "body", &m);
    for (int i = 0; i < m; i++) {
      int def = nt_arr(nt, body, "body", &m)[i];
      if (nt_kind(nt, def) == NK_DefNode && nt_ref(nt, def, "receiver") < 0)
        changed |= module_vis_word_walk(c, nt_ref(nt, def, "body"));
    }
  }
  anh_free(&extended);
  return changed;
}

/* An array of Symbol and String literals, or one such literal */
static int vn_literal(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  if (nt_kind(nt, id) == NK_SymbolNode || nt_kind(nt, id) == NK_StringNode) return 1;
  if (nt_kind(nt, id) != NK_ArrayNode) return 0;
  int n = 0;
  const int *el = nt_arr(nt, id, "elements", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, el[i]) != NK_SymbolNode && nt_kind(nt, el[i]) != NK_StringNode) return 0;
  return 1;
}
/* An argument of an earlier visibility word that runs no code and reads
   nothing called `name`: a literal, a def, or another constant or local,
   splatted or not */
static int vn_quiet_arg(const NodeTable *nt, int id, const char *name) {
  if (id >= 0 && nt_kind(nt, id) == NK_SplatNode) id = nt_ref(nt, id, "expression");
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (vn_literal(nt, id) || k == NK_DefNode) return 1;
  return (k == NK_ConstantReadNode || k == NK_LocalVariableReadNode) && !sp_streq(nt_str(nt, id, "name"), name);
}
/* The literal that the constant or local read `arg` names at statement k of
   st: written by an earlier statement, with nothing but defs between, so
   no code has run that could change the array. -1 when there is none. */
static int vn_named_literal(const NodeTable *nt, const int *st, int k, int arg) {
  NodeKind ak = nt_kind(nt, arg);
  NodeKind wk = ak == NK_ConstantReadNode ? NK_ConstantWriteNode
              : ak == NK_LocalVariableReadNode ? NK_LocalVariableWriteNode : ak;
  const char *name = wk != ak ? nt_str(nt, arg, "name") : NULL;
  for (int j = k - 1; name && j >= 0; j--) {
    if (nt_kind(nt, st[j]) == wk && sp_streq(nt_str(nt, st[j], "name"), name)) {
      int v = nt_ref(nt, st[j], "value");
      return vn_literal(nt, v) ? v : -1;
    }
    if (nt_kind(nt, st[j]) == NK_DefNode) continue;
    int an = 0;
    const char *nm = nt_kind(nt, st[j]) == NK_CallNode && nt_ref(nt, st[j], "receiver") < 0 ? nt_str(nt, st[j], "name") : NULL;
    if (!nm || (!sp_streq(nm, "private") && !sp_streq(nm, "protected") && !sp_streq(nm, "public"))) break;
    const int *av = nt_call_args(nt, st[j], &an);
    int other = 0;
    for (int i = 0; i < an; i++) other |= !vn_quiet_arg(nt, av[i], name);
    if (other) break;
  }
  return -1;
}
/* Which of the three words the program gives a method of its own (bit i of
   the answer; bits 4 and 5, the class-method words), and, in bit 3, whether Array may have an each of its own. A
   word so taken, or an each, may do anything with the list: left as written. */
static int vn_taken(const NodeTable *nt, int n0) {
  static const char *const W[] = { "private", "protected", "public", NULL, "private_class_method", "public_class_method" };
  int taken = 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = nt_str(nt, id, "name"), *own = NULL;
    if (k == NK_DefNode) own = nm;
    else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      if (nn >= 0) own = sym_or_str_literal(nt, nn);
    }
    else if (class_def_is_class(nt, id)) {
      const char *cn = nt_str(nt, nt_ref(nt, id, "constant_path"), "name");
      if (cn && sp_streq(cn, "Array")) taken |= 8;
    }
    else if (k == NK_CallNode && nm) {
      int an = 0, recv = nt_ref(nt, id, "receiver");
      const int *av = nt_call_args(nt, id, &an);
      if (an && (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method") || sp_streq(nm, "alias_method")))
        own = sym_or_str_literal(nt, av[0]);
      const char *on = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
      if (!on && an && sp_streq(nm, "refine") && nt_kind(nt, av[0]) == NK_ConstantReadNode) on = nt_str(nt, av[0], "name");
      if (on && sp_streq(on, "Array")) taken |= 8;
    }
    for (int i = 0; own && i < 6; i++)
      if (W[i] && sp_streq(own, W[i])) taken |= 1 << i;
  }
  return taken;
}
static int vn_word(const NodeTable *nt, int id, int taken) {
  if (nt_kind(nt, id) != NK_CallNode || nt_ref(nt, id, "receiver") >= 0 || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  return nm && ((sp_streq(nm, "private") && !(taken & 1)) || (sp_streq(nm, "protected") && !(taken & 2)) ||
                (sp_streq(nm, "public") && !(taken & 4)));
}
/* `[:a, :b].each { |m| private m }` as a class body's statement: the call
   `private [:a, :b]` it amounts to. */
static int vn_each_word(NodeTable *nt, int id, int list, int taken) {
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters"), pn = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
  int nreq = 0, bn = 0;
  const int *req = pn >= 0 ? nt_arr(nt, pn, "requireds", &nreq) : NULL;
  int body = nt_ref(nt, blk, "body");
  const int *st = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  /* (one required parameter and nothing else: a default would no longer run) */
  int no = 0, ns = 0, nk = 0, nl = 0;
  if (pn >= 0) { nt_arr(nt, pn, "optionals", &no); nt_arr(nt, pn, "posts", &ns); nt_arr(nt, pn, "keywords", &nk); }
  if (bp >= 0) nt_arr(nt, bp, "locals", &nl);
  if (nreq != 1 || no || ns || nk || nl || nt_ref(nt, pn, "rest") >= 0 || nt_ref(nt, pn, "keyword_rest") >= 0 ||
      nt_ref(nt, pn, "block") >= 0 || bn != 1 || nt_ref(nt, id, "arguments") >= 0) return 0;
  int call = st[0], an = 0;
  if (nt_kind(nt, call) != NK_CallNode) return 0;
  const int *av = nt_call_args(nt, call, &an);
  const char *p = nt_str(nt, req[0], "name");
  if (!vn_word(nt, call, taken) || an != 1 || !p || nt_kind(nt, av[0]) != NK_LocalVariableReadNode ||
      !sp_streq(nt_str(nt, av[0], "name"), p)) return 0;
  int args = nt_new_node(nt, "ArgumentsNode");
  int lit = nt_clone_subtree(nt, list);
  if (args < 0 || lit < 0) return 0;
  nt_node_set_arr(nt, args, "arguments", &lit, 1);
  nt_node_set_str(nt, id, "name", nt_str(nt, call, "name"));
  nt_node_set_ref(nt, id, "receiver", -1);
  nt_node_set_ref(nt, id, "arguments", args);
  nt_node_set_ref(nt, id, "block", -1);
  return 1;
}
/* A visibility word of a class or module body names its methods by what the
   tables can read: a constant or local holding literals, or an each over
   them, becomes the literals. */
int desugar_visibility_names(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, taken = -1;
  for (int id = 0; id < n0; id++) {
    NodeKind ck = nt_kind(nt, id);
    if (ck != NK_ClassNode && ck != NK_ModuleNode) continue;
    int body = nt_ref(nt, id, "body"), n = 0;
    const int *st0 = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    if (!st0) continue;
    int *st = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
    memcpy(st, st0, sizeof(int) * (size_t)n);
    for (int k = 0; k < n; k++) {
      if (nt_kind(nt, st[k]) != NK_CallNode) continue;
      if (taken < 0) taken = vn_taken(nt, n0);
      const char *nm = nt_str(nt, st[k], "name");
      int recv = nt_ref(nt, st[k], "receiver");
      if (nm && sp_streq(nm, "each") && recv >= 0 && !(taken & 8)) {
        int list = vn_literal(nt, recv) ? recv : vn_named_literal(nt, st, k, recv);
        if (list >= 0 && nt_kind(nt, list) == NK_ArrayNode) changed |= vn_each_word(nt, st[k], list, taken);
        continue;
      }
      if (!vn_word(nt, st[k], taken)) continue;
      int args = nt_ref(nt, st[k], "arguments"), an = 0;
      const int *av0 = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
      if (!an) continue;
      int *av = sp_xmalloc(sizeof(int) * (size_t)an), did = 0;
      memcpy(av, av0, sizeof(int) * (size_t)an);
      for (int i = 0; i < an; i++) {
        int splat = nt_kind(nt, av[i]) == NK_SplatNode;
        int v = vn_named_literal(nt, st, k, splat ? nt_ref(nt, av[i], "expression") : av[i]);
        /* (a lone `*names` is the array itself, which the word takes) */
        if (v < 0 || (splat && (an != 1 || nt_kind(nt, v) != NK_ArrayNode))) continue;
        int lit = nt_clone_subtree(nt, v);
        if (lit < 0) continue;
        av[i] = lit;
        did = 1;
      }
      if (did) { nt_node_set_arr(nt, args, "arguments", av, an); changed = 1; }
      free(av);
    }
    free(st);
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* A visibility word, a statement of a class or module body, whose argument is no literal: CRuby applies it to the
   name the argument evaluates to. A parenthesized sequence (`private (nil; :hi)`, `private (nil; attr_writer :w)`)
   is its last statement, the statements before it running first as statements of their own just ahead (the
   word's first argument: nothing of the call runs before it); a local's read (`name = :hi; private name`) is the
   Symbol or String literal of the one write of the local in the body, a statement ahead of the word, where no
   other node ahead of the word writes it. */
static int vwa_writes_local(const NodeTable *nt, int n, const char *nm) {
  if (n < 0) return 0;
  if (nt_is_lvar_write_kind(nt_kind(nt, n)) && nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), nm)) return 1;
  for (int j = 0, nr = nt_num_refs(nt, n); j < nr; j++)
    if (vwa_writes_local(nt, nt_ref_at(nt, n, j), nm)) return 1;
  for (int j = 0, na = nt_num_arrs(nt, n); j < na; j++) {
    int an = 0; const int *ids = nt_arr_at(nt, n, j, &an);
    for (int q = 0; q < an; q++)
      if (vwa_writes_local(nt, ids[q], nm)) return 1;
  }
  return 0;
}
static int vwa_local_literal(const NodeTable *nt, const int *bb, int i, int rd) {
  const char *nm = nt_str(nt, rd, "name");
  int lit = -1;
  if (!nm || nt_int(nt, rd, "depth", 0)) return -1;
  for (int j = 0; j < i; j++) {
    int st = bb[j], v = nt_kind(nt, st) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, st, "name"), nm) ? nt_ref(nt, st, "value") : -1;
    if (v >= 0 && lit < 0 && nt_is_str_or_sym_kind(nt_kind(nt, v)) && !vwa_writes_local(nt, v, nm)) { lit = v; continue; }
    if (vwa_writes_local(nt, st, nm)) return -1;
  }
  return lit;
}
/* ...any other one argument (`private [:m, 1][0]`, `private "fir" + "st"`, a local written more than once) names
   the method only at run time: the word is a case over the names the body defines ahead of it, each arm the word of
   that literal name, and NotImplementedError for any other value (a name defined elsewhere, an Array) */
static int vwa_runtime_arg(const NodeTable *nt, int x) {
  NodeKind k = nt_kind(nt, x);
  if (k == NK_SymbolNode || k == NK_StringNode || k == NK_ArrayNode || k == NK_SplatNode || k == NK_DefNode ||
      k == NK_ParenthesesNode || k == NK_BlockArgumentNode || k == NK_KeywordHashNode ||
      nt_is_const_ref_kind(k)) return 0;   /* (a constant: desugar_visibility_names) */
  const char *cn = k == NK_CallNode ? nt_str(nt, x, "name") : NULL;
  return !cn || !(is_attr_name(cn) || is_define_method_name(cn) || is_alias_method_name(cn) ||
                  is_define_singleton_method_name(cn) || nt_ref(nt, x, "block") >= 0);
}
/* ...and the expression of a splat argument, `private *instance_methods(false).grep(/\An/)`: any but a literal Array
   or a constant (desugar_visibility_names), a call with a block of its own (`.select { }`) too */
static int vwa_runtime_splat_arg(const NodeTable *nt, int x) {
  NodeKind k = nt_kind(nt, x);
  if (k == NK_NilNode) return 0;   /* *nil supplies no names */
  if (k == NK_CallNode && nt_ref(nt, x, "block") >= 0) {
    const char *cn = nt_str(nt, x, "name");
    return cn && !(is_attr_name(cn) || is_define_method_name(cn) || is_alias_method_name(cn) ||
                   is_define_singleton_method_name(cn));
  }
  return vwa_runtime_arg(nt, x);
}
/* Is argument x an attr_* call the program has a method of its own for (`private attr_reader :v` under a
   `def self.attr_reader`), whose answer the word takes? */
static int vwa_own_attr(const NodeTable *nt, int x) {
  const char *cn = nt_kind(nt, x) == NK_CallNode && nt_ref(nt, x, "receiver") < 0 && nt_ref(nt, x, "block") < 0 ? nt_str(nt, x, "name") : NULL;
  if (!cn || !is_attr_name(cn)) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (nt_ref(nt, d, "receiver") >= 0 && sp_streq(nt_str(nt, d, "name"), cn)) return 1;
  return 0;
}
/* An argument that is a literal but no name: `private nil`, `private 3` */
static int vwa_no_name(const NodeTable *nt, int x) {
  NodeKind k = nt_kind(nt, x);
  return k != NK_SymbolNode && k != NK_StringNode && nt_is_simple_literal_kind(k);
}
/* ...and a literal Array, the one argument of its word, that holds one or a value: `private [:a, nil]` */
static int vwa_runtime_array(const NodeTable *nt, int x) {
  int n = 0;
  const int *ev = nt_kind(nt, x) == NK_ArrayNode ? nt_arr(nt, x, "elements", &n) : NULL;
  for (int k = 0; k < n; k++) if (vwa_no_name(nt, ev[k])) return 1;
  return 0;
}
/* The names a word can give a visibility to: those of the methods the statements ahead of it define (the class side's
   with cm, a class-method word's) */
typedef struct { const char **v; int n, cap; } VwaNames;
/* a statement's place: statement i of list body, inside statement up->i of up->body (`begin; private pick; end`) */
typedef struct VwaAt { int body, i; const struct VwaAt *up; int cls; struct VwaRun *run; } VwaAt;   /* cls: the class or module node of the body */
/* What the pass holds of the program, read once. macros: the names vwa_macro_call asks for; opens: the class and module
   nodes by bare name, open[i] the node of its entry i, the last added the first in the program */
typedef struct VwaRun { int serial, taken; ANameHash macros, opens; int *open; } VwaRun;
static void vwa_name_add(VwaNames *out, const char *nm) {
  if (!nm || strchr(nm, '"') || strchr(nm, '\\') || strchr(nm, '#')) return;
  for (int k = 0; k < out->n; k++) if (sp_streq(out->v[k], nm)) return;
  SP_VEC_ENSURE(out->v, out->cap, out->n + 1, 16);
  out->v[out->n++] = sp_xstrdup(nm);
}
static void vwa_names_free(VwaNames *nm) {
  for (int k = 0; k < nm->n; k++) free((char *)nm->v[k]);
  free(nm->v);
}
/* The statements of the block a walk runs where it stands, over a value the run gives: `names.each { |n| private n }`
   (a literal Array's is unrolled by its names), or -1 */
static int vwa_walk_block(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) == NK_LocalVariableWriteNode) st = nt_ref(nt, st, "value");   /* (`r = names.each { ... }`) */
  int b = nt_kind(nt, st) == NK_CallNode ? nt_ref(nt, st, "block") : -1, r = b >= 0 ? nt_ref(nt, st, "receiver") : -1;
  const char *cn = r >= 0 && nt_kind(nt, b) == NK_BlockNode && nt_kind(nt, r) != NK_ArrayNode ? nt_str(nt, st, "name") : NULL;
  int l = cn && (is_each_walk_or_with_index(cn) || is_map_alias(cn) || is_tap_alias(cn)) ? nt_ref(nt, b, "body") : -1;
  return l >= 0 && nt_kind(nt, l) == NK_StatementsNode ? l : -1;
}
/* The statement lists of a statement that run where it stands: a begin's, an if's, a case's, a walk's block's */
#define VWA_LISTS 64
static int vwa_inner_lists(const NodeTable *nt, int st, int *out, int cap) {
  int n = 0, walk = vwa_walk_block(nt, st);
  if (walk >= 0) { out[0] = walk; return 1; }
  if (nt_kind(nt, st) == NK_CaseNode) {
    int wn = 0, el = nt_ref(nt, st, "else_clause");
    const int *ws = nt_arr(nt, st, "conditions", &wn);
    for (int i = 0; i <= wn; i++) {
      int l = i < wn ? nt_ref(nt, ws[i], "statements") : el >= 0 ? nt_ref(nt, el, "statements") : -1;
      if (l >= 0 && nt_kind(nt, l) == NK_StatementsNode && n < cap) out[n++] = l;
    }
    return n;
  }
  for (int hop = 0; st >= 0 && hop < 64; hop++) {
    NodeKind k = nt_kind(nt, st);
    if (k != NK_BeginNode && k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode) break;
    int l = nt_ref(nt, st, "statements");
    if (l >= 0 && nt_kind(nt, l) == NK_StatementsNode && n < cap) out[n++] = l;
    if (k != NK_IfNode && k != NK_UnlessNode) break;
    st = nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause");
  }
  return n;
}
static void vwa_names_of(const NodeTable *nt, int st, int cm, int upto, VwaNames *out) {
  NodeKind k = nt_kind(nt, st);
  int n = 0;
  if (k == NK_StatementsNode) {
    const int *bb = nt_arr(nt, st, "body", &n);
    for (int j = 0; j < n && (upto < 0 || j < upto); j++) vwa_names_of(nt, bb[j], cm, -1, out);
  }
  else if (k == NK_DefNode) {
    int r = nt_ref(nt, st, "receiver");
    if (cm ? r >= 0 && nt_kind(nt, r) == NK_SelfNode : r < 0) vwa_name_add(out, nt_str(nt, st, "name"));
  }
  else if (k == NK_SingletonClassNode && cm && nt_kind(nt, nt_ref(nt, st, "expression")) == NK_SelfNode)
    vwa_names_of(nt, nt_ref(nt, st, "body"), 0, -1, out);
  else if (k == NK_LocalVariableWriteNode) vwa_names_of(nt, nt_ref(nt, st, "value"), cm, -1, out);   /* (`made = attr_reader :v`) */
  else if (k == NK_CallNode && nt_ref(nt, st, "receiver") < 0) {   /* (`private def m`, `attr_reader :v`) */
    const char *cn = nt_str(nt, st, "name");
    if (!cm && is_attr_name(cn)) {
      const int *names = nt_call_args(nt, st, &n);
      for (int j = 0; j < n; j++) {
        const char *v = sym_or_str_literal(nt, names[j]);
        char buf[256];
        if (!v || strlen(v) > 200) continue;
        if (is_attr_reader_family(cn) || !is_attr_writer_family(cn)) vwa_name_add(out, v);
        snprintf(buf, sizeof buf, "%s=", v);
        if (is_attr_writer_family(cn)) vwa_name_add(out, buf);
      }
      return;
    }
    const int *av = visibility_of_name(cn) || class_method_vis_of_name(cn) ? nt_call_args(nt, st, &n) : NULL;
    for (int j = 0; j < n; j++) if (nt_kind(nt, av[j]) == NK_DefNode) vwa_names_of(nt, av[j], cm, -1, out);
  }
  else {
    int l[VWA_LISTS];
    n = vwa_inner_lists(nt, st, l, VWA_LISTS);
    for (int j = 0; j < n; j++) vwa_names_of(nt, l[j], cm, -1, out);
  }
}
/* The names a word's argument x itself names: an attr_* call's, and those given to a method of the class's own that
   may define them, `private field(:a)` */
static void vwa_names_of_arg(const NodeTable *nt, int x, VwaNames *out) {
  int n = 0;
  if (x < 0 || nt_kind(nt, x) != NK_CallNode || nt_ref(nt, x, "receiver") >= 0) return;
  if (is_attr_name(nt_str(nt, x, "name"))) { vwa_names_of(nt, x, 0, -1, out); return; }
  const int *av = nt_call_args(nt, x, &n);
  for (int k = 0; k < n; k++) {
    const char *v = sym_or_str_literal(nt, av[k]);
    char buf[256];
    if (!v || !*v || strlen(v) > 200 || name_is_plain_setter(v)) continue;
    vwa_name_add(out, v);
    snprintf(buf, sizeof buf, "%s=", v);
    if (isalnum((unsigned char)v[strlen(v) - 1]) || v[strlen(v) - 1] == '_') vwa_name_add(out, buf);
  }
}
/* The class or module node around n, or -1 */
static int vwa_class_around(const NodeTable *nt, int n) {
  const int *par = nt_parents((NodeTable *)nt);
  int p = par[n];
  while (p >= 0 && !nt_is_class_or_mod_kind(nt_kind(nt, p)) && nt_kind(nt, p) != NK_DefNode && nt_kind(nt, p) != NK_BlockNode) p = par[p];
  return p;
}
/* Do class or module nodes a and b open one class, by its plain name in the same classes? */
static int vwa_same_class(const NodeTable *nt, int a, int b) {
  for (; a != b; a = vwa_class_around(nt, a), b = vwa_class_around(nt, b)) {
    if (a < 0 || b < 0 || nt_kind(nt, a) != nt_kind(nt, b) || !nt_is_class_or_mod_kind(nt_kind(nt, a))) return 0;
    const char *an = class_def_bare_name(nt, a), *bn = class_def_bare_name(nt, b);
    if (!an || !bn || !sp_streq(an, bn)) return 0;
  }
  return 1;
}
static VwaNames vwa_names_at(const NodeTable *nt, const VwaAt *at, int cm) {
  VwaNames nm = {0};
  if (at->up) nm = vwa_names_at(nt, at->up, cm);
  else if (nt_is_class_or_mod_kind(nt_kind(nt, at->cls))) {   /* (an earlier opening's, not a builtin class's) */
    const char *cn = class_def_bare_name(nt, at->cls);
    if (cn && !is_builtin_class_name(cn) && !is_builtin_module_name(cn))
      for (int e = anh_find(&at->run->opens, cn), x; e >= 0 && (x = at->run->open[e]) < at->cls; e = at->run->opens.next[e])
        if (vwa_same_class(nt, x, at->cls)) vwa_names_of(nt, class_def_body(nt, x), cm, -1, &nm);
  }
  vwa_names_of(nt, at->body, cm, at->i, &nm);
  return nm;
}
/* The def that argument x runs first, through the first argument of calls on self (`private memoize def m`,
   `private deco(def m)`, `public private def m`), or -1; *holder: the node whose list holds it */
static int vwa_first_def(const NodeTable *nt, int x, int *holder) {
  *holder = -1;
  for (int n = x, up = -1; n >= 0; ) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode) { *holder = up; return nt_ref(nt, n, "receiver") < 0 ? n : -1; }
    int an = 0;
    const int *av = k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && nt_ref(nt, n, "block") < 0 ? nt_call_args(nt, n, &an) : NULL;
    if (an > 0) { up = nt_ref(nt, n, "arguments"); n = av[0]; continue; }
    int pb = k == NK_ParenthesesNode ? nt_ref(nt, n, "body") : -1, pn = 0;
    const int *ps = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
    if (pn == 1) { up = pb; n = ps[0]; continue; }
    return -1;
  }
  return -1;
}
/* Statements of text src (freed), a word's own, imported in its place into out (at most cap): their count, or 0. Their
   locals are the body's (scope), named as its others are (comp_name_locals) */
static int vwa_import(Compiler *c, int scope, int word, Buf *src, int *out, int cap) {
  NodeTable *nt = (NodeTable *)c->nt;
  SnipFrame sf; memset(&sf, 0, sizeof sf); sf.line = 1;
  NodeTable *tmp = sp_parse_snippet_in(src->p, &sf);
  free(src->p);
  if (!tmp) return 0;
  int ss = nt_ref(tmp, tmp->root_id, "statements"), tn = 0;
  const int *ts = ss >= 0 ? nt_arr(tmp, ss, "body", &tn) : NULL;
  int from = nt->count, n = 0;
  for (int k = 0; k < tn && n < cap; k++) {
    int s = comp_import_subtree(c, tmp, ts[k]);
    if (s < 0) break;
    out[n++] = s;
  }
  nt_free(tmp);
  if (n != tn) return 0;
  for (int id = from; id < nt->count; id++) {
    nt_copy_loc(nt, id, word);
    if (nt_kind(nt, id) != NK_LocalVariableWriteNode && nt_kind(nt, id) != NK_LocalVariableReadNode) continue;
    const char *wr = nt_str(nt, id, "name");
    char *w = wr ? sp_xstrdup(wr) : NULL;
    if (!w) continue;
    const char *slot = nt_slot_name(nt, w, comp_node_tag(c, scope));
    nt_node_set_str(nt, id, "wname", w);
    nt_node_set_str(nt, id, "name", slot);
    nt_node_set_int(nt, id, "decl", scope);
    free(w);
    int ln = 0, has = 0;
    const char *const *ls = nt_scope_locals(nt, scope, &ln);
    for (int k = 0; k < ln && !has; k++) has = sp_streq(ls[k], slot);
    if (has) continue;
    const char **all = sp_xmalloc(sizeof *all * (size_t)(ln + 1));
    for (int k = 0; k < ln; k++) all[k] = ls[k];
    all[ln] = slot;
    nt_scope_locals_set(nt, scope, all, ln + 1);
    free(all);
  }
  return n;
}
static void vwa_unknown(Buf *src, const char *w) {
  buf_printf(src, "Kernel.raise(NotImplementedError, \"%s of a method whose name is known only at run time "
                  "(use a literal Symbol or String)\")", w);
}
/* The Array __sp_vwa<serial>, each of its names in turn: a value that is no name raises after the names ahead of it have
   changed, and a name none of nm is before any has (held: it leaves the visibility as it was) */
static void vwa_list_text(Buf *src, const char *w, int serial, const VwaNames *nm, int held) {
  buf_printf(src, "__sp_vwl%d = [*__sp_vwa%d]\n__sp_vwi%d = 0\n"
                  "__sp_vwi%d += 1 while __sp_vwi%d < __sp_vwl%d.size && (::Symbol === __sp_vwl%d[__sp_vwi%d] || ::String === __sp_vwl%d[__sp_vwi%d])\n"
                  "__sp_vwn%d = __sp_vwl%d.first(__sp_vwi%d)\n",
             serial, serial, serial, serial, serial, serial, serial, serial, serial, serial, serial, serial, serial);
  if (!held) {
    vwa_unknown(src, w);
    buf_printf(src, " unless (__sp_vwn%d - [", serial);
    for (int k = 0; k < nm->n; k++) buf_printf(src, "%s:\"%s\", \"%s\"", k ? ", " : "", nm->v[k], nm->v[k]);
    buf_puts(src, "]).empty?\n");
  }
  for (int k = 0; k < nm->n; k++)
    buf_printf(src, "%s :\"%s\" if __sp_vwn%d.include?(:\"%s\") || __sp_vwn%d.include?(\"%s\")\n", w, nm->v[k], serial, nm->v[k], serial, nm->v[k]);
  buf_printf(src, "Kernel.raise(::TypeError, \"#{__sp_vwl%d[__sp_vwi%d].inspect} is not a symbol nor a string\") if __sp_vwi%d < __sp_vwl%d.size\n",
             serial, serial, serial, serial);
}
/* A word's argument the run evaluates, held in __sp_vwa<serial>: each name of nm it may be is the word's literal
   argument in an arm of its own. one: the word's only argument, which may be an Array of names */
static void vwa_value_text(Buf *src, const char *w, int serial, const VwaNames *nm, int held, int one) {
  buf_printf(src, "case __sp_vwa%d\n", serial);
  for (int k = 0; k < nm->n; k++) buf_printf(src, "when :\"%s\", \"%s\" then %s :\"%s\"\n", nm->v[k], nm->v[k], w, nm->v[k]);
  buf_puts(src, "when ::Symbol, ::String then ");
  if (held) buf_puts(src, "nil"); else vwa_unknown(src, w);
  buf_puts(src, "\n");
  if (one) {
    buf_puts(src, "when ::Array\n");
    vwa_list_text(src, w, serial, nm, held);
  }
  buf_printf(src, "else Kernel.raise(::TypeError, \"#{__sp_vwa%d.inspect} is not a symbol nor a string\")\nend\n", serial);
}
/* The statements word st, statement at->i of at->body, is written as where the run gives an argument of it, in *out
   (the caller frees it): their count, or 0. held: a name none of the statements ahead defines leaves the visibility as it was */
static int vwa_runtime_word(Compiler *c, int scope, const VwaAt *at, int st, int held, int *serial, int **out) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *w = nt_str(nt, st, "name");
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  if (an < 1 || an > 16) return 0;
  VwaNames nm = vwa_names_at(nt, at, class_method_vis_of_name(w) != 0);
  for (int k = 0; k < an; k++) vwa_names_of_arg(nt, nt_kind(nt, av[k]) == NK_SplatNode ? nt_ref(nt, av[k], "expression") : av[k], &nm);
  int args[16], sn[16], nh = 0, hold[16];
  Buf src = {0};
  for (int k = 0; k < an; k++) {   /* (every argument is evaluated ahead of the first change) */
    NodeKind ak = nt_kind(nt, av[k]);
    args[k] = av[k];
    sn[k] = 0;
    if (ak == NK_SymbolNode || ak == NK_StringNode) continue;
    sn[k] = ++*serial;
    hold[nh++] = k;
    buf_printf(&src, "__sp_vwa%d = nil\n", sn[k]);
  }
  for (int k = 0; k < an; k++) {
    if (nt_kind(nt, args[k]) == NK_SplatNode || (an == 1 && nt_kind(nt, args[k]) == NK_ArrayNode)) vwa_list_text(&src, w, sn[k], &nm, held);
    else if (sn[k]) vwa_value_text(&src, w, sn[k], &nm, held, an == 1);
    else {
      buf_printf(&src, "%s :\"", w);
      emit_c_escaped(&src, nt_str(nt, args[k], "value") ? nt_str(nt, args[k], "value") : nt_str(nt, args[k], "content"));
      buf_puts(&src, "\"\n");
    }
  }
  int cap = (an + 1) * (nm.n + 9);
  int *o = *out = sp_xmalloc(sizeof(int) * (size_t)cap);
  vwa_names_free(&nm);
  int n = vwa_import(c, scope, st, &src, o, cap);
  for (int k = 0; k < nh && n; k++) {
    int x = args[hold[k]];
    nt_node_set_ref(nt, o[k], "value", nt_kind(nt, x) == NK_SplatNode ? nt_ref(nt, x, "expression") : x);
  }
  return n;
}
/* Does a statement ahead of at, in its list or one around it, write constant x, or the program's one write of it give
   names of methods made ahead (cm: the class side's)? (Another's may be of methods made elsewhere: the word stays) */
static int vwa_const_written(const NodeTable *nt, const VwaAt *at, int x, int cm) {
  const char *nm = nt_kind(nt, x) == NK_ConstantReadNode ? nt_str(nt, x, "name") : NULL;
  if (!nm) return 0;
  for (const VwaAt *a = at; a; a = a->up) {
    int n = 0;
    const int *b = nt_arr(nt, a->body, "body", &n);
    for (int i = 0; i < a->i && i < n; i++)
      if (nt_kind(nt, b[i]) == NK_ConstantWriteNode && sp_streq(nt_str(nt, b[i], "name"), nm)) return 1;
  }
  int val = -1, writes = 0, en = 1;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    if (sp_streq(nt_str(nt, w, "name"), nm)) { writes++; val = nt_ref(nt, w, "value"); }
  if (writes != 1 || !vn_literal(nt, val)) return 0;
  const int *ev = nt_kind(nt, val) == NK_ArrayNode ? nt_arr(nt, val, "elements", &en) : &val;
  VwaNames made = vwa_names_at(nt, at, cm);
  int all = en > 0;
  for (int i = 0; i < en && all; i++) {
    const char *v = sym_or_str_literal(nt, ev[i]);
    all = 0;
    for (int k = 0; v && k < made.n && !all; k++) all = sp_streq(made.v[k], v);
  }
  vwa_names_free(&made);
  return all;
}
/* Does word st, statement at->i of at->body, have an argument vwa_runtime_word serves? 1, or 2 for one that names what no
   statement ahead of it defines without a word, as a name from elsewhere (an inherited method's, a delegator's) may:
   a word inside a begin or an if, one of several arguments, a class-method word, or a constant desugar_visibility_names
   does not read */
static int vwa_word_runs(const NodeTable *nt, const VwaAt *at, int st) {
  const char *w = nt_str(nt, st, "name");
  int an = 0, bn = 0, runs = 0, cm = class_method_vis_of_name(w) != 0;
  const int *av = nt_call_args(nt, st, &an), *bb = nt_arr(nt, at->body, "body", &bn);
  if (!(visibility_of_name(w) > BVIS_MODULE_FUNCTION || cm)) return 0;
  int soft = at->up || cm || an > 1 ? 2 : 1;
  if (an == 1) {
    int splat = nt_kind(nt, av[0]) == NK_SplatNode, x = splat ? nt_ref(nt, av[0], "expression") : av[0];
    if (x >= 0 && nt_is_const_ref_kind(nt_kind(nt, x)))
      return !vwa_const_written(nt, at, x, cm) || (!cm && !at->up && vn_named_literal(nt, bb, at->i, x) >= 0) ? 0 : 2;
    if (splat) return x < 0 ? 0 : vwa_own_attr(nt, x) ? 2 : vwa_runtime_splat_arg(nt, x) ? soft : 0;
    if (vwa_runtime_array(nt, x)) return 2;
  }
  for (int k = 0; k < an; k++) {
    if (vwa_own_attr(nt, av[k])) runs = 2;
    else if (vwa_no_name(nt, av[k]) || vwa_runtime_arg(nt, av[k])) runs = runs ? runs : soft;
    else if (nt_kind(nt, av[k]) != NK_SymbolNode && nt_kind(nt, av[k]) != NK_StringNode) return 0;
  }
  return runs;
}
/* Has the program a method of its own named as word w (vn_taken)? */
int vwa_taken(const NodeTable *nt, const char *w, int *taken) {
  if (*taken < 0) *taken = vn_taken(nt, nt->count);
  int bit = sp_streq(w, "private") ? 0 : sp_streq(w, "protected") ? 1 : sp_streq(w, "public") ? 2 : sp_streq(w, "private_class_method") ? 4 : 5;
  return *taken >> bit & 1;
}
/* The literal local read rd holds at statement at->i of at->body (vwa_local_literal), written there or in a list
   around it */
static int vwa_local_literal_at(const NodeTable *nt, const VwaAt *at, int rd) {
  for (; at; at = at->up) {
    int n = 0;
    const int *bb = nt_arr(nt, at->body, "body", &n);
    int lit = vwa_local_literal(nt, bb, at->i, rd);
    if (lit >= 0 || !at->up) return lit;
    const int *ub = nt_arr(nt, at->up->body, "body", &n);
    if (!nt_str(nt, rd, "name") || vwa_writes_local(nt, ub[at->up->i], nt_str(nt, rd, "name"))) return -1;
  }
  return -1;
}
/* Does def d (`def self.field(name)`) make accessors or methods, or stand for an attr_* method? */
static int vwa_macro_def(const NodeTable *nt, int d) {
  const char *nm = nt_ref(nt, d, "receiver") >= 0 ? nt_str(nt, d, "name") : NULL;
  if (!nm || is_attr_name(nm)) return nm != NULL;
  int body = nt_ref(nt, d, "body"), bn = 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn == 1 && nt_kind(nt, b[0]) == NK_ParenthesesNode && nt_kind(nt, nt_ref(nt, b[0], "body")) == NK_StatementsNode)
    b = nt_arr(nt, nt_ref(nt, b[0], "body"), "body", &bn);   /* (`def self.field(n) = (attr_reader n; n)`) */
  for (int i = 0; i < bn; i++) {
    const char *w = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 ? nt_str(nt, b[i], "name") : NULL;
    if (w && (is_attr_name(w) || is_define_method_name(w))) return 1;
  }
  return 0;
}
/* Is call n one of such a macro (macros: their names), whose run stands where it is a statement or a local's value
   (ct_macro_form)? */
static int vwa_macro_call(const NodeTable *nt, int n, const ANameHash *macros) {
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "receiver") >= 0 || nt_ref(nt, n, "block") >= 0) return 0;
  const char *cn = nt_str(nt, n, "name");
  return cn && nt_int(nt, n, "node_line", 1) && anh_has(macros, cn);
}
/* A literal, or a value held ahead of the statement */
static int vwa_inert(const NodeTable *nt, int x) {
  const char *nm = nt_kind(nt, x) == NK_LocalVariableReadNode ? nt_str(nt, x, "wname") : NULL;
  return nt_is_simple_literal_kind(nt_kind(nt, x)) || (nm && !strncmp(nm, "__sp_vwa", 8));
}
/* The macro call that statement n evaluates ahead of anything else (`case (q = field :a)`, `p field(:a)`), its parent
   in *par; -1 for none */
static int vwa_first_macro(const NodeTable *nt, int n, const ANameHash *macros, int *par) {
  for (int hop = 0; n >= 0 && hop < 16; hop++) {
    int next = -1, an = 0;
    switch (nt_kind(nt, n)) {
    case NK_ParenthesesNode: {
      int b = nt_ref(nt, n, "body");
      const int *s = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &an) : NULL;
      if (an < 1) return -1;
      n = b; next = s[0];
      break;
    }
    case NK_CaseNode: case NK_IfNode: case NK_UnlessNode: next = nt_ref(nt, n, "predicate"); break;
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_ConstantWriteNode: next = nt_ref(nt, n, "value"); break;
    case NK_SplatNode: next = nt_ref(nt, n, "expression"); break;
    case NK_ArrayNode: {
      const int *e = nt_arr(nt, n, "elements", &an);
      int k = 0;
      while (k < an && vwa_inert(nt, e[k])) k++;
      next = k < an ? e[k] : -1;
      break;
    }
    case NK_CallNode: {
      next = nt_ref(nt, n, "receiver");
      if (next >= 0) break;
      const int *av = nt_call_args(nt, n, &an);
      int k = 0;
      while (k < an && vwa_inert(nt, av[k])) k++;
      if (k < an) { next = av[k]; n = nt_ref(nt, n, "arguments"); }
      break;
    }
    default: break;
    }
    if (next < 0) return -1;
    *par = n;
    if (vwa_macro_call(nt, next, macros)) return next;
    n = next;
  }
  return -1;
}
/* May def d answer a call on a class: any but an instance method of a class that is no ancestor of Class? */
static int vwa_def_for_classes(const NodeTable *nt, int d) {
  int k = nt_ref(nt, d, "receiver") >= 0 ? -1 : vwa_class_around(nt, d);
  const char *cn = k >= 0 && nt_kind(nt, k) == NK_ClassNode ? class_def_bare_name(nt, k) : NULL;
  return !cn || sp_streq(cn, "Class") || sp_streq(cn, "Module") || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject");
}
/* Statement st as the bare word it sends to the class it stands in, `send(:private, x)` or `self.private(x)`, where an
   argument of it is no literal name; or -1 */
static int vwa_sent_word(Compiler *c, int st, int *taken) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_kind(nt, st) == NK_CallNode ? nt_ref(nt, st, "receiver") : -1, an = 0, lit = 1;
  if (nt_kind(nt, st) != NK_CallNode || (r >= 0 && nt_kind(nt, r) != NK_SelfNode) || nt_ref(nt, st, "block") >= 0) return -1;
  const char *w = nt_str(nt, st, "name");
  const int *av = nt_call_args(nt, st, &an);
  int sent = is_send_family(w) && !sp_streq(w, "public_send") && an > 0;
  const char *sender = sent ? w : NULL;
  if (sent) w = sym_or_str_literal(nt, av[0]);
  else if (r < 0) return -1;
  if (!w || !(visibility_of_name(w) > BVIS_MODULE_FUNCTION || class_method_vis_of_name(w)) || vwa_taken(nt, w, taken)) return -1;
  for (int k = sent; k < an; k++) lit &= sym_or_str_literal(nt, av[k]) != NULL;
  if (lit) return -1;
  if (sender) NT_FOREACH_KIND(nt, NK_DefNode, d) if (sp_streq(nt_str(nt, d, "name"), sender) && vwa_def_for_classes(nt, d)) return -1;
  int *args = sp_xmalloc(sizeof(int) * (size_t)an), call = fwd_new_node_like(nt, st, "CallNode"), a = fwd_new_node_like(nt, st, "ArgumentsNode");
  memcpy(args, av + sent, sizeof(int) * (size_t)(an - sent));
  nt_node_set_str(nt, call, "name", w);
  nt_node_set_ref(nt, call, "receiver", -1);
  nt_node_set_ref(nt, call, "block", -1);
  nt_node_set_arr(nt, a, "arguments", args, an - sent);
  nt_node_set_ref(nt, call, "arguments", a);
  free(args);
  return call;
}
/* The arguments of word call st with the names of each `*[:a, :b]` among them in its place. No names at all would be
   the bare word, which sets the default: left as written. */
static int vwa_open_splats(NodeTable *nt, int st) {
  int a = nt_ref(nt, st, "arguments"), an = 0, n = 0, open = 0, cap = 0, *out = NULL;
  const int *av = nt_arr(nt, a, "arguments", &an);
  for (int i = 0; i < an; i++) {
    int x = nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : -1, en = 1;
    const int *ev = &av[i];
    if (nt_kind(nt, x) == NK_ArrayNode && vn_literal(nt, x)) { ev = nt_arr(nt, x, "elements", &en); open = 1; }
    for (int k = 0; k < en; k++) { SP_VEC_ENSURE(out, cap, n + 1, 8); out[n++] = ev[k]; }
  }
  if (open && n) nt_node_set_arr(nt, a, "arguments", out, n);
  free(out);
  return open && n;
}
/* The words of statement list body, of class or module d's body (up: where the list stands in it) */
static int vwa_list(Compiler *c, int d, int body, const VwaAt *up, VwaRun *run) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    VwaAt at = { body, i, up, d, run };
    int st = bb[i], a = -1, an = 0;
    int sent = vwa_sent_word(c, st, &run->taken);
    if (sent >= 0) {
      nt_arr_splice(nt, body, "body", i, 1, &sent, 1);
      nt_node_reset_keep_loc(nt, st, "NilNode");
      bb = nt_arr(nt, body, "body", &bn);
      st = sent;
      changed = 1;
    }
    /* (in a branch `private(*[:a, :b])` and `[:a, :b].each { |m| private m }` are the word of those names, which
       desugar_visibility_names reads in the body itself) */
    if (up && nt_kind(nt, st) == NK_CallNode) {
      int r = nt_ref(nt, st, "receiver");
      if (run->taken < 0) run->taken = vn_taken(nt, nt->count);
      if (vn_word(nt, st, run->taken)) changed |= nt_ref(nt, st, "arguments") >= 0 && vwa_open_splats(nt, st);
      else if (nt_kind(nt, r) == NK_ArrayNode && vn_literal(nt, r) && sp_streq(nt_str(nt, st, "name"), "each") && !(run->taken & 8))
        changed |= vn_each_word(nt, st, r, run->taken);
    }
    int inner[VWA_LISTS], ni = vwa_inner_lists(nt, st, inner, VWA_LISTS);
    for (int k = 0; k < ni; k++) changed |= vwa_list(c, d, inner[k], &at, run);
    if (ni) bb = nt_arr(nt, body, "body", &bn);
    const char *sn = nt_kind(nt, st) == NK_CallNode && nt_ref(nt, st, "receiver") < 0 ? nt_str(nt, st, "name") : NULL;
    /* (nor is a macro in a walk's block taken out of its turn) */
    int mp = -1, mc = -1, word = visibility_of_name(sn) || class_method_vis_of_name(sn) || (up && vwa_walk_block(nt, nt_arr(nt, up->body, "body", &an)[up->i]) == body);
    /* (each held in a local ahead of the statement) */
    while (!word && run->macros.n && nt_kind(nt, d) != NK_SingletonClassNode && (mc = vwa_first_macro(nt, st, &run->macros, &mp)) >= 0 &&
           !(mp == st && nt_kind(nt, st) == NK_LocalVariableWriteNode)) {
      Buf src = {0};
      int out[2];
      ++run->serial;
      buf_printf(&src, "__sp_vwa%d = nil\n__sp_vwa%d\n", run->serial, run->serial);
      if (vwa_import(c, d, st, &src, out, 2) != 2) break;
      nt_replace_child(nt, mp, mc, out[1]);
      nt_node_set_ref(nt, out[0], "value", mc);
      nt_arr_insert(nt, body, "body", i++, out[0]);
      bb = nt_arr(nt, body, "body", &bn);
      changed = 1;
    }
    if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0 ||
        !(visibility_of_name(nt_str(nt, st, "name")) || class_method_vis_of_name(nt_str(nt, st, "name"))) || (a = nt_ref(nt, st, "arguments")) < 0) continue;
    const int *av = nt_arr(nt, a, "arguments", &an);
    /* (`private_class_method(*[:a, :b])`: its names) */
    int lx = an == 1 && nt_kind(nt, av[0]) == NK_SplatNode && class_method_vis_of_name(nt_str(nt, st, "name")) ? nt_ref(nt, av[0], "expression") : -1;
    if (nt_kind(nt, lx) == NK_ArrayNode) {
      int en = 0;
      const int *ev = nt_arr(nt, lx, "elements", &en);
      if (en > 0 && !nt_argv_has(nt, ev, en, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) {
        int *el = sp_xmalloc(sizeof(int) * (size_t)en);
        memcpy(el, ev, sizeof(int) * (size_t)en);
        nt_node_set_arr(nt, a, "arguments", el, en);
        free(el);
        av = nt_arr(nt, a, "arguments", &an);
        changed = 1;
      }
    }
    for (int k = 0; k < an; k++) {
      int x = av[k];
      if (nt_kind(nt, x) == NK_LocalVariableReadNode) {
        at.i = i;
        int lit = vwa_local_literal_at(nt, &at, x);
        if (lit < 0) continue;
        int cp = nt_clone_subtree(nt, lit);
        if (cp < 0) continue;
        nt_replace_child(nt, a, x, cp);
        changed = 1;
      }
      else if (nt_kind(nt, x) == NK_ParenthesesNode && (!up || an == 1)) {
        int pb = nt_ref(nt, x, "body"), pn = 0;
        const int *ps = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
        if (pn < 1) continue;
        int inert = 1;
        for (int q = 0; q + 1 < pn && inert; q++) {
          NodeKind qk = nt_kind(nt, ps[q]);
          inert = nt_is_simple_literal_kind(qk) || qk == NK_SelfNode || qk == NK_LocalVariableReadNode;
        }
        if (!inert && k > 0) continue;
        int last = ps[pn - 1], nlead = inert ? 0 : pn - 1;
        int *lead = nlead ? sp_xmalloc(sizeof(int) * (size_t)nlead) : NULL;
        if (nlead) memcpy(lead, ps, sizeof(int) * (size_t)nlead);
        nt_replace_child(nt, a, x, last);
        if (nlead) {
          nt_arr_splice(nt, body, "body", i, 0, lead, nlead);
          bb = nt_arr(nt, body, "body", &bn);
          i += nlead;
        }
        free(lead);
        changed = 1;
      }
      av = nt_arr(nt, a, "arguments", &an);
    }
    at.i = i;
    int runs = vwa_word_runs(nt, &at, st);
    if (!runs || vwa_taken(nt, nt_str(nt, st, "name"), &run->taken)) continue;
    /* (a def the argument runs first, `private memoize def m`, runs ahead of the statement, its place holding
       the name it answers: the case's candidates then name it, and a name none of them is, a decorator's own
       answer, leaves the visibility as it was, not to stop the program) */
    int holder = -1, hd = an == 1 && nt_kind(nt, av[0]) != NK_SplatNode ? vwa_first_def(nt, av[0], &holder) : -1, held = 0;
    if (hd >= 0 && holder >= 0 && nt_str(nt, hd, "name")) {
      int sym = fwd_new_node_like(nt, hd, "SymbolNode");
      nt_node_set_str(nt, sym, "value", nt_str(nt, hd, "name"));
      if (hd == av[0]) nt_replace_child(nt, a, hd, sym);
      else nt_replace_child(nt, holder, hd, sym);
      nt_arr_insert(nt, body, "body", i, hd);
      i++;
      held = 1;
    }
    at.i = i;
    int *out = NULL, n = vwa_runtime_word(c, d, &at, st, held || runs == 2, &run->serial, &out);
    if (n > 0) {
      nt_node_reset_keep_loc(nt, st, "NilNode");   /* (the word it replaces: no pass that scans the table meets it) */
      nt_arr_splice(nt, body, "body", i, 1, out, n);
      i += n - 1;
    }
    free(out);
    bb = nt_arr(nt, body, "body", &bn);
    changed |= n > 0 || held;
  }
  return changed;
}
/* The literal block `{ |name| body }` */
static int awl_block(NodeTable *nt, int like, const char *name, int body) {
  int req = fwd_new_node_like(nt, like, "RequiredParameterNode"), ps = fwd_new_node_like(nt, like, "ParametersNode");
  int bp = fwd_new_node_like(nt, like, "BlockParametersNode"), blk = fwd_new_node_like(nt, like, "BlockNode");
  nt_node_set_str(nt, req, "name", name);
  nt_node_set_arr(nt, ps, "requireds", &req, 1);
  nt_node_set_ref(nt, bp, "parameters", ps);
  nt_node_set_ref(nt, blk, "parameters", bp);
  nt_node_set_ref(nt, blk, "body", body);
  return blk;
}
/* Is k a node that names a local? */
static int awl_local_kind(NodeKind k) {
  return k == NK_LocalVariableReadNode || k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
         k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode;
}
/* The body of `for v in xs` as a block's: the locals of the frame that are not v stand one scope further out. shift 0
   only asks: 0 where the body writes a local of the frame, holds a def or a class body, or keeps v in a block that may
   run later (kept: a define_method's, a lambda's), which sees the loop's last value, one variable for every round. *names: a macro word
   (attr_*, define_method, alias_method) of self is given v. */
static int awl_body(NodeTable *nt, int n, const char *v, int lv, int kept, int shift, int *names) {
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k)) return 0;
  if (awl_local_kind(k)) {
    int d = nt_int(nt, n, "depth", 0);
    if (d == lv && sp_streq(nt_str(nt, n, "name"), v)) { if (k != NK_LocalVariableReadNode || kept) return 0; }
    else if (d >= lv) {
      if (k != NK_LocalVariableReadNode) return 0;
      if (shift) nt_node_set_int(nt, n, "depth", d + 1);
    }
  }
  const char *cn = k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 ? nt_str(nt, n, "name") : NULL;
  if (cn && (is_attr_name(cn) || is_define_method_name(cn) || is_alias_method_name(cn))) *names = 1;
  if (nt_is_block_kind(k)) lv++;
  int ch, blk = k == NK_CallNode ? nt_ref(nt, n, "block") : -1, runs = blk >= 0 && sp_streq(nt_str(nt, n, "name"), "each");
  kept |= k == NK_LambdaNode;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (!awl_body(nt, ch, v, lv, kept || (ch == blk && !runs), shift, names)) return 0;
  return 1;
}
/* Is v the parameter of block n (one awl_block made of an earlier loop, or the program's)? */
static int awl_param(const NodeTable *nt, int n, const char *v) {
  int bp = nt_is_block_kind(nt_kind(nt, n)) ? nt_ref(nt, n, "parameters") : -1, ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1, rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  for (int i = 0; i < rn; i++) if (sp_streq(nt_str(nt, rq[i], "name"), v)) return 1;
  return 0;
}
/* Does the subtree at n name local v outside a `for v in xs` (which writes it first) and a block whose own v it is? */
static int awl_named(const NodeTable *nt, int n, const char *v) {
  int ch;
  NodeKind k = nt_kind(nt, n);
  if (awl_param(nt, n, v)) return 0;
  if (awl_local_kind(k) && sp_streq(nt_str(nt, n, "name"), v)) return 1;
  if (k == NK_ForNode && nt_kind(nt, nt_ref(nt, n, "index")) == NK_LocalVariableTargetNode &&
      sp_streq(nt_str(nt, nt_ref(nt, n, "index"), "name"), v)) return awl_named(nt, nt_ref(nt, n, "collection"), v);
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (awl_named(nt, ch, v)) return 1;
  return 0;
}
/* A loop that gives a macro word of self its names, written as the each with a literal block that the compile-time run
   of a class macro and the class body's own loops follow:
     for n in names do attr_accessor n end     -> names.each { |n| attr_accessor n }
     names.each(&method(:attr_accessor))       -> names.each { |x| attr_accessor x }
   A `for`'s variable outlives the loop, so not where the method or class body names it elsewhere. */
int desugar_attr_word_loops(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int id = 0, n0 = nt->count; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_ForNode) {
      int ix = nt_ref(nt, id, "index"), body = nt_ref(nt, id, "statements"), names = 0;
      const char *v = nt_kind(nt, ix) == NK_LocalVariableTargetNode && nt_int(nt, ix, "depth", 0) == 0 ? nt_str(nt, ix, "name") : NULL;
      if (!v || body < 0 || !awl_body(nt, body, v, 0, 0, 0, &names) || !names) continue;
      const int *par = nt_parents(nt);
      int own = par[id];
      while (own >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, own)) && !nt_is_block_kind(nt_kind(nt, own))) own = par[own];
      if (own < 0 || nt_is_block_kind(nt_kind(nt, own)) || awl_named(nt, own, v)) continue;
      awl_body(nt, body, v, 0, 0, 1, &names);
      int xs = nt_ref(nt, id, "collection"), blk = awl_block(nt, id, v, body);
      nt_node_reset_keep_loc(nt, id, "CallNode");
      nt_node_set_str(nt, id, "name", "each");
      nt_node_set_ref(nt, id, "receiver", xs);
      nt_node_set_ref(nt, id, "arguments", -1);
      nt_node_set_ref(nt, id, "block", blk);
      changed = 1;
    }
    else if (k == NK_CallNode && sp_streq(nt_str(nt, id, "name"), "each") && nt_ref(nt, id, "arguments") < 0) {
      int ba = nt_ref(nt, id, "block"), m = nt_kind(nt, ba) == NK_BlockArgumentNode ? nt_ref(nt, ba, "expression") : -1, an = 0;
      const int *av = nt_kind(nt, m) == NK_CallNode ? nt_call_args(nt, m, &an) : NULL;
      if (an != 1 || !sp_streq(nt_str(nt, m, "name"), "method") || nt_ref(nt, m, "block") >= 0 || nt_kind(nt, av[0]) != NK_SymbolNode ||
          (nt_ref(nt, m, "receiver") >= 0 && nt_kind(nt, nt_ref(nt, m, "receiver")) != NK_SelfNode) ||
          !is_attr_name(nt_str(nt, av[0], "value")) || an_user_method_kinds(c, "method")) continue;
      char x[48], w[32];
      snprintf(x, sizeof x, "__aw_%d", id);
      snprintf(w, sizeof w, "%s", nt_str(nt, av[0], "value"));
      int rd = ast_lvar_read(nt, x), call = fwd_new_node_like(nt, id, "CallNode");
      nt_node_set_str(nt, call, "name", w);
      nt_node_set_ref(nt, call, "receiver", -1);
      nt_node_set_ref(nt, call, "arguments", ast_args(nt, &rd, 1));
      nt_node_set_ref(nt, call, "block", -1);
      nt_set_ignore_visibility(nt, call, 1);
      nt_node_set_ref(nt, id, "block", awl_block(nt, id, x, ast_stmts(nt, &call, 1)));
      changed = 1;
    }
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
int desugar_vis_word_args(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0, nopen = 0;
  VwaRun run = { 0, -1, {0}, {0}, NULL };
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (vwa_macro_def(nt, d)) anh_add(&run.macros, nt_str(nt, d, "name"));
  run.open = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
  for (int d = nt->count - 1; d >= 0; d--) {
    const char *cn = nt_is_class_or_mod_kind(nt_kind(nt, d)) ? class_def_bare_name(nt, d) : NULL;
    if (cn) { anh_add(&run.opens, cn); run.open[nopen++] = d; }
  }
  for (int d = 0, n0 = nt->count; d < n0; d++) {
    NodeKind dk = nt_kind(nt, d);
    if (dk == NK_ClassNode || dk == NK_ModuleNode || dk == NK_SingletonClassNode)
      changed |= vwa_list(c, d, dk == NK_SingletonClassNode ? nt_ref(nt, d, "body") : class_def_body(nt, d), NULL, &run);
  }
  anh_free(&run.macros);
  anh_free(&run.opens);
  free(run.open);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* ---- a constant visibility word's name held in a local ----
 *
 * `n = :A; private_constant n` in a class body: the declaration is read by
 * its literal names, and a local's or a parenthesized expression's name was
 * none of them, so the constant stayed public and a missing name raised
 * nothing. A local the body writes once, a Symbol or String before the
 * word, and a parenthesized run of literals are the literal they hold. */
static int cvw_literal_of(const NodeTable *nt, const int *bs, int bn, int at, int arg) {
  NodeKind k = nt_kind(nt, arg);
  if (k == NK_SymbolNode || k == NK_StringNode) return arg;
  if (k == NK_ParenthesesNode) {
    int b = nt_ref(nt, arg, "body"), sn = 0;
    const int *ss = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &sn) : NULL;
    if (sn < 1) return -1;
    for (int i = 0; i < sn - 1; i++) {
      NodeKind sk = nt_kind(nt, ss[i]);
      if (sk != NK_NilNode && sk != NK_SymbolNode && sk != NK_StringNode && sk != NK_IntegerNode &&
          sk != NK_TrueNode && sk != NK_FalseNode) return -1;
    }
    return cvw_literal_of(nt, bs, bn, at, ss[sn - 1]);
  }
  if (k != NK_LocalVariableReadNode || nt_int(nt, arg, "depth", 0) != 0) return -1;
  const char *nm = nt_str(nt, arg, "name");
  int w = -1;
  for (int j = 0; nm && j < bn; j++) {
    if (j < at && nt_kind(nt, bs[j]) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, bs[j], "name"), nm) && w < 0) {
      int v = nt_ref(nt, bs[j], "value");
      if (v < 0 || (nt_kind(nt, v) != NK_SymbolNode && nt_kind(nt, v) != NK_StringNode)) return -1;
      w = v;
      continue;
    }
    if (lr_local_written(nt, bs[j], nm)) return -1;
  }
  return w;
}
int desugar_const_vis_word_locals(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++)
    NT_FOREACH_KIND(nt, dk[dh], m) {
      if (m >= n0) continue;
      int bd = class_def_opens_frame(nt, m) ? class_def_body(nt, m) : -1;
      int bn = 0; const int *bs = bd >= 0 && nt_kind(nt, bd) == NK_StatementsNode ? nt_arr(nt, bd, "body", &bn) : NULL;
      for (int k = 0; k < bn; k++) {
        int s = bs[k];
        /* (also the word alone in a begin, or under a rescue modifier, which may rescue its NameError) */
        for (;;) {
          if (nt_kind(nt, s) == NK_RescueModifierNode && nt_ref(nt, s, "expression") >= 0) { s = nt_ref(nt, s, "expression"); continue; }
          if (nt_kind(nt, s) != NK_BeginNode || nt_ref(nt, s, "statements") < 0) break;
          int sn = 0; const int *ss = nt_arr(nt, nt_ref(nt, s, "statements"), "body", &sn);
          if (sn != 1) break;
          s = ss[0];
        }
        const char *cn = nt_kind(nt, s) == NK_CallNode ? nt_str(nt, s, "name") : NULL;
        if (!cn || nt_ref(nt, s, "receiver") >= 0 || nt_ref(nt, s, "block") >= 0 ||
            !(sp_streq(cn, "private_constant") || sp_streq(cn, "public_constant") || sp_streq(cn, "deprecate_constant")))
          continue;
        int a = nt_ref(nt, s, "arguments"), an = 0;
        const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
        for (int i = 0; i < an; i++) {
          NodeKind ak = nt_kind(nt, av[i]);
          if (ak == NK_SymbolNode || ak == NK_StringNode) continue;
          int lit = cvw_literal_of(nt, bs, bn, k, av[i]);
          if (lit < 0) continue;
          int cl = nt_clone_subtree(nt, lit);
          nt_arr_replace(nt, a, "arguments", i, cl);
          av = nt_arr(nt, a, "arguments", &an);
          changed = 1;
        }
      }
    }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* The first call of `name` under node replaced by node `with`: 1 when found. The placeholder left behind is
   made a nil: the table is scanned whole for a def's receiverless calls, and one would mark it as reading self */
static int feat_ck_fill(NodeTable *nt, int node, const char *name, int with) {
  for (int i = 0, n = nt_num_refs(nt, node); i < n; i++) {
    int ch = nt_ref_at(nt, node, i);
    if (ch < 0) continue;
    if (nt_kind(nt, ch) == NK_CallNode && nt_str(nt, ch, "name") && sp_streq(nt_str(nt, ch, "name"), name)) {
      nt_node_set_ref(nt, node, nt_ref_key_at(nt, node, i), with);
      nt_node_set_type(nt, ch, "NilNode");
      return 1;
    }
    if (feat_ck_fill(nt, ch, name, with)) return 1;
  }
  for (int i = 0, n = nt_num_arrs(nt, node); i < n; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, node, i, &m);
    for (int j = 0; j < m; j++) {
      if (nt_kind(nt, ids[j]) == NK_CallNode && nt_str(nt, ids[j], "name") && sp_streq(nt_str(nt, ids[j], "name"), name)) {
        nt_node_set_type(nt, ids[j], "NilNode");
        nt_arr_replace(nt, node, nt_arr_key_at(nt, node, i), j, with);
        return 1;
      }
      if (feat_ck_fill(nt, ids[j], name, with)) return 1;
      ids = nt_arr_at(nt, node, i, &m);
    }
  }
  return 0;
}
/* A `...` in def d, which a check reads the first argument of, as named
   rest, keyword and block parameters */
static void feat_ck_name_forward(Compiler *c, int d) {
  NodeTable *nt = (NodeTable *)c->nt;
  int pn = nt_ref(nt, d, "parameters");
  if (pn < 0 || nt_kind(nt, nt_ref(nt, pn, "keyword_rest")) != NK_ForwardingParameterNode) return;
  int base = nt->count, *sub = NULL, n = 0, cap = 0;
  SP_VEC_ENSURE(sub, cap, 1, 16);
  sub[n++] = nt_ref(nt, d, "body");
  for (int i = 0; i < n; i++) {
    int ch;
    for (NtChildIter ci = nt_children(nt, sub[i]); sub[i] >= 0 && nt_child_next(nt, &ci, &ch); ) {
      NodeKind ck = nt_kind(nt, ch);
      if (ck == NK_DefNode || nt_is_class_or_mod_kind(ck) || ck == NK_SingletonClassNode) continue;
      SP_VEC_ENSURE(sub, cap, n + 1, 16);
      sub[n++] = ch;
    }
  }
  const char *src = "def m(*__feat_fr, **__feat_fk, &__feat_fb)\nm(*__feat_fr, **__feat_fk, &__feat_fb)\nend\n";
  for (int i = -1; i < n; i++) {   /* (-1: the parameters) */
    int ac = 0, an = i >= 0 && sub[i] >= 0 ? nt_ref(nt, sub[i], "arguments") : -1;
    const int *av = an >= 0 && nt_kind(nt, an) == NK_ArgumentsNode ? nt_arr(nt, an, "arguments", &ac) : NULL;
    if (i >= 0 && (ac < 1 || nt_kind(nt, av[ac - 1]) != NK_ForwardingArgumentsNode)) continue;
    SnipFrame sf = { .line = 1 };
    NodeTable *tmp = sp_parse_snippet_in(src, &sf);
    if (!tmp) unsupported_feature(c, d, "a computed method name beside an expanded mixin hook");
    int tn = 0;
    const int *ts = nt_arr(tmp, nt_ref(tmp, tmp->root_id, "statements"), "body", &tn);
    int def = comp_import_subtree(c, tmp, ts[0]);
    nt_free(tmp);
    if (i < 0) {
      int np = nt_ref(nt, def, "parameters");
      static const char *const part[] = { "rest", "keyword_rest", "block" };
      for (int j = 0; j < 3; j++) nt_node_set_ref(nt, pn, part[j], nt_ref(nt, np, part[j]));
      continue;
    }
    int call = nt_arr(nt, nt_ref(nt, def, "body"), "body", &tn)[0], nn = 0;
    const int *nv = nt_arr(nt, nt_ref(nt, call, "arguments"), "arguments", &nn);
    nt_arr_splice(nt, an, "arguments", ac - 1, 1, nv, nn);
    nt_node_set_ref(nt, sub[i], "block", nt_ref(nt, call, "block"));
  }
  free(sub);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, base, nt_ref(nt, d, "body"));
  for (int i = base; i < nt->count; i++) nt_copy_loc(nt, i, d);
}
/* Under node: is every use of the rest parameter `rest` (NULL: an anonymous one), or of `...`, an argument of a super? */
static int clone_rest_for_super(const NodeTable *nt, int node, const char *rest, int in_super) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_class_mod_def_kind(k)) return 1;
  if (k == NK_ForwardingArgumentsNode || (k == NK_SplatNode && nt_ref(nt, node, "expression") < 0)) return in_super;
  if (k == NK_SplatNode && in_super && nt_kind(nt, nt_ref(nt, node, "expression")) == NK_LocalVariableReadNode) return 1;
  if (rest && (k == NK_LocalVariableReadNode || nt_is_lvar_write_kind(k)) && sp_streq(nt_str(nt, node, "name"), rest)) return 0;
  int ch, args = k == NK_SuperNode ? nt_ref(nt, node, "arguments") : -1;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (!clone_rest_for_super(nt, ch, rest, (ch >= 0 && ch == args) || (in_super && k == NK_ArgumentsNode && (nt_kind(nt, ch) == NK_SplatNode || nt_kind(nt, ch) == NK_ForwardingArgumentsNode))))
      return 0;
  return 1;
}
/* ...the splats of it taken out of each super's arguments */
static void clone_rest_drop(NodeTable *nt, int node, const char *rest) {
  if (node < 0 || nt_is_class_mod_def_kind(nt_kind(nt, node))) return;
  int an = 0, args = nt_kind(nt, node) == NK_SuperNode ? nt_ref(nt, node, "arguments") : -1;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  for (int i = an - 1; i >= 0; i--) {
    int x = nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : -1;
    if (nt_kind(nt, av[i]) != NK_SplatNode || (x >= 0 && (!rest || !sp_streq(nt_str(nt, x, "name"), rest)))) continue;
    nt_arr_splice(nt, args, "arguments", i, 1, NULL, 0);
    av = nt_arr(nt, args, "arguments", &an);
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) clone_rest_drop(nt, ch, rest);
}
/* The `...` of def clone, d, and of each super under it, as a `**` parameter: the super's block is dropped, which
   Object#clone does not call. 0 where the body has the parameter's name. */
static void clone_forward_supers(Compiler *c, int node, const char *text) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (node < 0 || nt_is_class_mod_def_kind(nt_kind(nt, node))) return;
  int an = 0, args = nt_kind(nt, node) == NK_SuperNode ? nt_ref(nt, node, "arguments") : -1, tn = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an && nt_kind(nt, av[an - 1]) == NK_ForwardingArgumentsNode) {
    NodeTable *tmp = sp_parse_snippet(text);
    int def = comp_import_subtree(c, tmp, nt_arr(tmp, nt_ref(tmp, tmp->root_id, "statements"), "body", &tn)[0]);
    nt_free(tmp);
    int sup = nt_arr(nt, nt_ref(nt, def, "body"), "body", &tn)[0], n = 0;
    const int *v = nt_arr(nt, nt_ref(nt, sup, "arguments"), "arguments", &n);
    nt_arr_splice(nt, args, "arguments", an - 1, 1, v, n);
    nt_node_set_ref(nt, node, "block", -1);
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) clone_forward_supers(c, ch, text);
}
static int clone_name_forward(Compiler *c, int d) {
  static const char text[] = "def m(**clone_keywords)\nsuper(**clone_keywords)\nend\n";
  NodeTable *nt = (NodeTable *)c->nt;
  int base = nt->count, tn = 0, body = nt_ref(nt, d, "body");
  if (!clone_rest_for_super(nt, body, "clone_keywords", 0)) return 0;
  NodeTable *tmp = sp_parse_snippet(text);
  int def = comp_import_subtree(c, tmp, nt_arr(tmp, nt_ref(tmp, tmp->root_id, "statements"), "body", &tn)[0]);
  nt_free(tmp);
  nt_node_set_ref(nt, nt_ref(nt, d, "parameters"), "keyword_rest", nt_ref(nt, nt_ref(nt, def, "parameters"), "keyword_rest"));
  clone_forward_supers(c, body, text);
  comp_grow_node_arrays(c);
  comp_stamp_scope_from(c, base, body >= 0 ? body : d);
  for (int i = base; i < nt->count; i++) nt_copy_loc(nt, i, d);
  return 1;
}
/* `def clone(*a, **kw) = super(*a, **kw)`, or with `(...)`: Object#clone takes no positional argument, so the method
   that only hands them on takes none itself, and a call that passes one raises the ArgumentError the super would. Where
   every clone of the program's takes none of its own, and nothing reads a method's parameters. */
int desugar_clone_rest(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int some = 0, changed = 0, n0 = nt->count;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!is_clone_name(nt_str(nt, d, "name"))) continue;
    int pn = nt_ref(nt, d, "parameters"), n = 0;
    static const char *const own[] = { "requireds", "optionals", "posts" };
    for (int i = 0; pn >= 0 && i < 3; i++) { nt_arr(nt, pn, own[i], &n); if (n) return 0; }
    some |= nt_ref(nt, d, "receiver") < 0 && pn >= 0 && nt_ref(nt, pn, "keyword_rest") >= 0;
  }
  if (!some) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) if (sp_streq(nt_str(nt, id, "name"), "parameters")) return 0;
  for (int d = 0; d < n0; d++) {
    if (nt_kind(nt, d) != NK_DefNode || !is_clone_name(nt_str(nt, d, "name")) || nt_ref(nt, d, "receiver") >= 0) continue;
    int pn = nt_ref(nt, d, "parameters"), kr = pn >= 0 ? nt_ref(nt, pn, "keyword_rest") : -1, rest = pn >= 0 ? nt_ref(nt, pn, "rest") : -1;
    int fwd = kr >= 0 && nt_kind(nt, kr) == NK_ForwardingParameterNode;
    if (!fwd && (kr < 0 || nt_kind(nt, kr) != NK_KeywordRestParameterNode || rest < 0 || nt_kind(nt, rest) != NK_RestParameterNode)) continue;
    if (!clone_rest_for_super(nt, nt_ref(nt, d, "body"), rest >= 0 ? nt_str(nt, rest, "name") : NULL, 0)) continue;
    if (fwd && !clone_name_forward(c, d)) continue;
    clone_rest_drop(nt, nt_ref(nt, d, "body"), rest >= 0 ? nt_str(nt, rest, "name") : NULL);
    nt_node_set_ref(nt, pn, "rest", -1);
    changed = 1;
  }
  return changed;
}
/* Is node r `K.new`, an object that is no class or module? It needs no check, and stays the receiver the
   call is typed by */
static int feat_ck_instance(const NodeTable *nt, int r) {
  if (r < 0 || nt_kind(nt, r) != NK_CallNode || !nt_str(nt, r, "name") || !sp_streq(nt_str(nt, r, "name"), "new")) return 0;
  int k = nt_ref(nt, r, "receiver");
  const char *kn = k >= 0 && nt_kind(nt, k) == NK_ConstantReadNode ? nt_str(nt, k, "name") : NULL;
  return kn && !sp_streq(kn, "Module") && !sp_streq(kn, "Class") && !sp_streq(kn, "Struct");
}
/* May evaluating argument a run code or read what a name's to_str changes? */
/* Is the local name written under node? */
static int feat_ck_writes(const NodeTable *nt, int node, const char *name) {
  if (nt_is_lvar_write_kind(nt_kind(nt, node)) && nt_str(nt, node, "name") && sp_streq(nt_str(nt, node, "name"), name))
    return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (ch >= 0 && !nt_is_class_mod_def_kind(nt_kind(nt, ch)) && feat_ck_writes(nt, ch, name)) return 1;
  return 0;
}
/* A local that neither the call's arguments nor any block or lambda writes: nothing between its read and the
   call can rebind it, so it is read where the call reads it, and the call resolves as it was written. */
static int feat_ck_local_fixed(const NodeTable *nt, const int *par, int call, int at) {
  if (nt_kind(nt, at) != NK_LocalVariableReadNode || !nt_str(nt, at, "name")) return 0;
  int args = nt_ref(nt, call, "arguments");
  if (args >= 0 && feat_ck_writes(nt, args, nt_str(nt, at, "name"))) return 0;
  int d = at;
  while (par[d] >= 0 && !nt_is_class_mod_def_kind(nt_kind(nt, d))) d = par[d];
  return !an_closure_writes_local(nt, d, nt_str(nt, at, "name"));
}
static int feat_ck_arg_stages(const NodeTable *nt, int a) {
  NodeKind k = nt_kind(nt, a);
  return !(k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_NilNode ||
           k == NK_TrueNode || k == NK_FalseNode || k == NK_SelfNode);
}
/* Is the name asked for the n bytes at w? Written back to front: a literal of the name itself would be
   one more name the program's computed sends could be asking for. No method of the converted name is
   called: a String subclass may override them */
static void feat_ck_name_is(Buf *t, const char *w, int n, int k) {
  buf_puts(t, "\"");
  while (n > 0) buf_printf(t, "%c", w[--n]);
  buf_printf(t, "\".reverse.eql?(__feats%d)", k);
}
/* Is w one of the space-separated words of list? */
static int feat_ck_word(const char *list, const char *w) {
  size_t n = strlen(w);
  for (const char *q = list; q && (q = strstr(q, w)); q += n)
    if ((q == list || q[-1] == ' ') && (!q[n] || q[n] == ' ')) return 1;
  return 0;
}
/* A top-level module with its own `def self.<name>` for a name of cks is called as usual by that name; a
   module whose hook was expanded (hosts) is not: its method is the hook */
static void feat_ck_own_defs(Compiler *c, Buf *t, const char *cks, const char *hosts, const char *self, int k) {
  const NodeTable *nt = c->nt;
  int tn = 0;
  const int *top = nt_arr(nt, nt_ref(nt, nt->root_id, "statements"), "body", &tn);
  for (int m = 0; m < tn; m++) {
    if (nt_kind(nt, top[m]) != NK_ModuleNode) continue;
    int cp = nt_ref(nt, top[m], "constant_path"), body = nt_ref(nt, top[m], "body"), n = 0;
    const char *mn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
    if (!mn || body < 0 || nt_kind(nt, body) != NK_StatementsNode || feat_ck_word(hosts, mn)) continue;
    const int *st = nt_arr(nt, body, "body", &n);
    for (int i = 0; i < n; i++) {
      const char *dn = nt_kind(nt, st[i]) == NK_DefNode ? nt_str(nt, st[i], "name") : NULL;
      int r = dn ? nt_ref(nt, st[i], "receiver") : -1;
      if (r < 0 || nt_kind(nt, r) != NK_SelfNode || !feat_ck_word(cks, dn)) continue;
      buf_printf(t, " && !(%s.equal?(::%s) && ", self, mn);
      feat_ck_name_is(t, dn, (int)strlen(dn), k);
      buf_puts(t, ")");
    }
  }
}
/* The computed names of the calls that could reach an ivar or a method an
   expanded mixin hook relies on (feat_ck, lr_feat_commit_checks), each in a
   check that raises NotImplementedError where it does:
   `o.instance_variable_set((n = name; if Module === o; raise .. if ..; end; n), v)`,
   and `(if Module === o; n = [*args][0]; ..; end; o.send(*args))` */
int desugar_feat_name_checks(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int made = 0;
  const int *par = NULL;
  for (int id = 0, n0 = nt->count; id < n0; id++) {
    int ac = 0;
    if (nt_kind(nt, id) != NK_CallNode || !nt_str(nt, id, "feat_ck")) continue;
    const int *av = nt_call_args(nt, id, &ac);
    if (ac < 1 || nt_kind(nt, av[0]) != NK_ForwardingArgumentsNode) continue;
    int d = id;
    if (!par) par = comp_parent_map(c);
    if (!nt_in_program_tree(nt, par, id)) continue;
    while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
    if (d >= 0) { feat_ck_name_forward(c, d); par = NULL; }
  }
  for (int id = 0, n0 = nt->count; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *cks = nt_str(nt, id, "feat_ck"), *cn = nt_str(nt, id, "name");
    if (!cks || !cn) continue;
    if (!nt_in_program_tree(nt, comp_parent_map(c), id)) continue;
    int ac = 0, rc = nt_ref(nt, id, "receiver");
    const int *av = nt_call_args(nt, id, &ac);
    if (ac < 1) continue;
    if (feat_ck_instance(nt, rc)) continue;
    NodeKind rk = rc >= 0 ? nt_kind(nt, rc) : NK_SelfNode;
    int fixed = rc >= 0 && feat_ck_local_fixed(nt, comp_parent_map(c), id, rc);
    int plain = rk == NK_SelfNode || rk == NK_ConstantReadNode || fixed;
    int splat = nt_kind(nt, av[0]) == NK_SplatNode ? av[0] : -1;
    int name = splat >= 0 ? nt_ref(nt, splat, "expression") : av[0], base = nt->count, k = made++;
    char self[32], val_[32], conv_[32];
    if (plain) snprintf(self, sizeof self, "__feat_self"); else snprintf(self, sizeof self, "__featr%d", k);
    snprintf(val_, sizeof val_, "__feat%c%d", splat >= 0 ? 'l' : 'n', k);
    snprintf(conv_, sizeof conv_, "__feat%c%d", splat >= 0 ? 'a' : 's', k);
    Buf t; memset(&t, 0, sizeof t);
    /* (stored, then read: a computed call on an assignment's value finds no class method) */
    if (!plain && splat < 0)
      buf_printf(&t, sp_streq(cn, "instance_variable_set") ? "(%s = __feat_recv)\n" : "(%s = __feat_recv\n%s)\n", self, self);
    buf_puts(&t, "(");
    if (!plain && splat >= 0) buf_printf(&t, "%s = __feat_recv\n", self);
    buf_printf(&t, "%s = __feat_name\n", val_);
    /* (the other arguments are evaluated ahead of the name's conversion, as CRuby does) */
    int later = 1, staged[8] = { 0 };
    while (splat < 0 && later < ac && later < 8) {
      NodeKind ak = nt_kind(nt, av[later]);
      if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_BlockArgumentNode) break;
      staged[later] = feat_ck_arg_stages(nt, av[later]) && !feat_ck_local_fixed(nt, comp_parent_map(c), id, av[later]);
      if (staged[later]) buf_printf(&t, "__featg%d_%d = __feat_arg%d\n", k, later, later);
      later++;
    }
    buf_printf(&t, "if ::Module === %s\n", self);
    if (splat >= 0) buf_printf(&t, "__feata%d = [*%s]\n%s = __feata%d\n__featn%d = __feata%d[0]\n", k, val_, val_, k, k, k);
    buf_printf(&t, "if ::Symbol === __featn%d\n__feats%d = __featn%d.name\n"
                   "elsif ::String === __featn%d\n__feats%d = __featn%d\n"
                   "else\n__feats%d = ::String.try_convert(__featn%d)\n",
               k, k, k, k, k, k, k, k);
    /* (a to_str that gives nil is not asked again by the call) */
    buf_printf(&t, "raise ::TypeError, \"#{__featn%d.inspect} is not a symbol nor a string\" "
                   "if !__feats%d && __featn%d.respond_to?(:to_str, true)\n", k, k, k);
    if (splat >= 0) buf_printf(&t, "__feata%d[0] = __feats%d if __feats%d\n", k, k, k);
    else buf_printf(&t, "%s = __feats%d if __feats%d\n", val_, k, k);
    buf_puts(&t, "end\nif (");
    for (const char *p = cks, *e; *p; p = *e ? e + 1 : e) {
      e = strchr(p, ' ');
      if (!e) e = p + strlen(p);
      buf_puts(&t, p == cks ? "" : " || ");
      feat_ck_name_is(&t, p, (int)(e - p), k);
    }
buf_puts(&t, ")");
    /* (only a module whose hook was expanded, or one that extends it, holds what the hook relies on) */
    const char *hosts = nt_str(nt, nt->root_id, "feat_ck_hosts");
    if (hosts && !strchr(hosts, '?')) {
      for (const char *p = hosts, *e; *p; p = *e ? e + 1 : e) {
        e = strchr(p, ' ');
        if (!e) e = p + strlen(p);
        buf_printf(&t, "%s::%.*s === %s || %s.equal?(::%.*s)", p == hosts ? " && (" : " || ",
                   (int)(e - p), p, self, self, (int)(e - p), p);
      }
      buf_puts(&t, ")");
      feat_ck_own_defs(c, &t, cks, hosts, self, k);
    }
    buf_printf(&t, "\nraise ::NotImplementedError, \"%s of #{__feats%d} on #{%s}, whose mixin hook is expanded "
                   "when the program is compiled, is not supported\"\nend\nend\n%s)\n", cn, k, self,
               splat >= 0 ? "__feat_call" : val_);
    if (splat >= 0) buf_printf(&t, "%s\n%s\n", plain ? "nil" : self, val_);   /* (the call's receiver and list) */
    SnipFrame sf = { .line = 1 };
    NodeTable *tmp = sp_parse_snippet_in(t.p, &sf);
    free(t.p);
    if (!tmp) unsupported_feature(c, id, "a computed name beside an expanded mixin hook");
    int st = nt_ref(tmp, tmp->root_id, "statements"), tn = 0, got[3] = { -1, -1, -1 };
    const int *ts = nt_arr(tmp, st, "body", &tn);
    for (int i = 0; i < tn && i < 3; i++) got[i] = comp_import_subtree(c, tmp, ts[i]);
    nt_free(tmp);
    int val = splat >= 0 ? got[0] : got[tn - 1];
    if (!plain) feat_ck_fill(nt, got[0], "__feat_recv", rc);
    else for (;;) {
      int s = rk == NK_SelfNode ? nt_new_node(nt, "SelfNode") : nt_clone_subtree(nt, rc);
      if (!feat_ck_fill(nt, val, "__feat_self", s)) break;
    }
    if (!plain) nt_node_set_ref(nt, id, "receiver", splat >= 0 ? got[1] : got[0]);
    feat_ck_fill(nt, val, "__feat_name", name);
    if (splat >= 0) {
      nt_node_set_ref(nt, splat, "expression", got[2]);
      int up = comp_parent_map(c)[id];
      feat_ck_fill(nt, val, "__feat_call", id);
      nt_replace_child(nt, up, id, val);
    }
    else {
      int an = nt_ref(nt, id, "arguments");
      av = nt_arr(nt, an, "arguments", &ac);
      int *nb = sp_xmalloc(sizeof(int) * (size_t)ac);
      memcpy(nb, av, sizeof(int) * (size_t)ac);
      nb[0] = val;
      for (int i = 1; i < later; i++) {
        if (!staged[i]) continue;
        char tmp_[32], hole[32];
        snprintf(tmp_, sizeof tmp_, "__featg%d_%d", k, i);
        snprintf(hole, sizeof hole, "__feat_arg%d", i);
        int rd = nt_new_node(nt, "LocalVariableReadNode");
        nt_node_set_str(nt, rd, "name", tmp_);
        feat_ck_fill(nt, val, hole, nb[i]);
        nb[i] = rd;
      }
      nt_node_set_arr(nt, an, "arguments", nb, ac);
      free(nb);
    }
    comp_grow_node_arrays(c);
    comp_stamp_scope_from(c, base, id);
    for (int i = base; i < nt->count; i++) {
      /* (the check's own calls: a program's `String#reverse` or `self.equal?` does not answer them) */
      if (nt_kind(nt, i) == NK_CallNode && nt_str(nt, i, "name") && !sp_streq(nt_str(nt, i, "name"), "inspect"))
        nt_mark_builtin_call(nt, i);
      if (nt_kind(nt, i) == NK_ConstantPathNode && nt_ref(nt, i, "parent") < 0) {
        nt_node_set_type(nt, i, "ConstantReadNode");
        nt_node_set_int(nt, i, "root_anchored", 1);
      }
      /* Mark the secondary to_str conversion write (`__featnK = __featsK` or
         `__featlK = __feataK`) so computed-send narrowing still traces the
         original name expression. */
      if (nt_kind(nt, i) == NK_LocalVariableWriteNode && nt_str(nt, i, "name") &&
          sp_streq(nt_str(nt, i, "name"), val_)) {
        int v = nt_ref(nt, i, "value");
        if (v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && nt_str(nt, v, "name") &&
            sp_streq(nt_str(nt, v, "name"), conv_))
          nt_node_set_int(nt, i, "feat_ck_conv", 1);
      }
      nt_copy_loc(nt, i, id);
      if (c->node_cbody && i < c->node_cap) c->node_cbody[i] = c->node_cbody[id];
    }
  }
  return made > 0;
}
