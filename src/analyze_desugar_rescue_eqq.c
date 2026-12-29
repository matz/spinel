/* analyze_desugar_rescue_eqq.c -- `rescue Mod` custom `===` desugaring,
   split out of analyze_desugar.c. */
#include "analyze_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- `rescue Mod` with the program's own `===` ----
 * CRuby asks `operand === exception` of each rescue operand. The compiled
 * clause matches by class, so a clause whose operand may hold a module or
 * class with its own `===` asks as written: `Mod === $!` for a constant,
 * and for a splat or a computed operand a walk of its classes. */
static const char *rq_const_leaf(const NodeTable *nt, int n) {
  return n >= 0 && nt_is_const_ref_kind(nt_kind(nt, n)) ? nt_str(nt, n, "name") : NULL;
}
static int rq_has(const char **v, int n, const char *name) {
  for (int i = 0; name && i < n; i++) if (sp_streq(v[i], name)) return 1;
  return 0;
}
static void rq_add(const char ***v, int *n, int *cap, const char *name) {
  if (!name || rq_has(*v, *n, name)) return;
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 8; *v = sp_xrealloc(*v, sizeof **v * (size_t)*cap); }
  (*v)[(*n)++] = name;
}
/* `def ===` or `define_method(:===)`, a statement of a `class << x` body */
static int rq_defines_eqq(const NodeTable *nt, int s) {
  if (nt_kind(nt, s) == NK_DefNode) return sp_streq(nt_str(nt, s, "name"), "===");
  if (nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "receiver") >= 0 ||
      !sp_streq(nt_str(nt, s, "name"), "define_method")) return 0;
  int ac = 0; const int *av = nt_call_args(nt, s, &ac);
  return ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode && sp_streq(nt_str(nt, av[0], "value"), "===");
}
/* Does the program define a constant of this name: a header or a write? */
static int rq_defined(const NodeTable *nt, const char *name) {
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (hn && sp_streq(hn, name)) return 1;
    }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    if (sp_streq(nt_str(nt, w, "name"), name)) return 1;
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    const char *tn = rq_const_leaf(nt, nt_ref(nt, w, "target"));
    if (tn && sp_streq(tn, name)) return 1;
  }
  return 0;
}
/* Is every binding of the constant name a class or module: a header, an
   alias of one, or Module.new? An object with its own `===` under the name,
   or under the same leaf elsewhere, leaves the program's rescue as it was. */
static int rq_sure(const NodeTable *nt, const char *name, int depth) {
  if (!name || depth > 8) return 0;
  int seen = 0;
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (hn && sp_streq(hn, name)) seen = 1;
    }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    if (!sp_streq(nt_str(nt, w, "name"), name)) continue;
    int v = nt_ref(nt, w, "value"), r = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
    const char *vn = rq_const_leaf(nt, v), *rn = rq_const_leaf(nt, r);
    if (vn ? !rq_sure(nt, vn, depth + 1)
           : !(rn && sp_streq(rn, "Module") && sp_streq(nt_str(nt, v, "name"), "new") &&
               !rq_defined(nt, "Module"))) return 0;
    seen = 1;
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    const char *tn = rq_const_leaf(nt, nt_ref(nt, w, "target"));
    if (tn && sp_streq(tn, name)) return 0;
  }
  return seen;
}
/* The names of the classes and modules that answer `===` themselves: by
   `def self.===`, `class << self`, `def Mod.===`, `extend` of a module
   defining it, a superclass in the list, or a constant holding one. */
static const char **rq_own_eqq_names(const NodeTable *nt, int *count) {
  const char **own = NULL, **inst = NULL;
  int n = 0, cap = 0, ni = 0, icap = 0;
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int pass = 0; pass < 2; pass++)
    for (int m = 0; m < 2; m++)
      NT_FOREACH_KIND(nt, mods[m], h) {
        const char *name = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
        int body = class_def_body(nt, h), bn = 0;
        const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
        for (int i = 0; i < bn; i++) {
          NodeKind k = nt_kind(nt, bb[i]);
          if (k == NK_DefNode && sp_streq(nt_str(nt, bb[i], "name"), "===")) {
            if (nt_ref(nt, bb[i], "receiver") < 0) rq_add(&inst, &ni, &icap, name);
            else if (nt_kind(nt, nt_ref(nt, bb[i], "receiver")) == NK_SelfNode) rq_add(&own, &n, &cap, name);
          }
          else if (k == NK_SingletonClassNode) {
            int sb = nt_ref(nt, bb[i], "body"), sn = 0;
            const int *ss = sb >= 0 ? nt_arr(nt, sb, "body", &sn) : NULL;
            for (int j = 0; j < sn; j++)
              if (rq_defines_eqq(nt, ss[j])) rq_add(&own, &n, &cap, name);
          }
          else if (pass && k == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 && sp_streq(nt_str(nt, bb[i], "name"), "extend")) {
            int ac = 0; const int *av = nt_call_args(nt, bb[i], &ac);
            for (int a = 0; a < ac; a++)
              if (rq_has(inst, ni, rq_const_leaf(nt, av[a]))) rq_add(&own, &n, &cap, name);
          }
        }
        if (pass && rq_has(own, n, rq_const_leaf(nt, nt_ref(nt, h, "superclass")))) rq_add(&own, &n, &cap, name);
      }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (sp_streq(nt_str(nt, d, "name"), "===")) rq_add(&own, &n, &cap, rq_const_leaf(nt, nt_ref(nt, d, "receiver")));
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    if (rq_has(own, n, rq_const_leaf(nt, nt_ref(nt, w, "value")))) rq_add(&own, &n, &cap, nt_str(nt, w, "name"));
  }
  free(inst);
  int m = 0;
  for (int i = 0; i < n; i++)
    if (rq_sure(nt, own[i], 0)) own[m++] = own[i];
  n = m;
  *count = n;
  return own;
}
static int rq_at(NodeTable *nt, int id, int from) {
  nt_node_set_int(nt, id, "node_line", nt_int(nt, from, "node_line", 0));
  nt_node_set_int(nt, id, "node_file", nt_int(nt, from, "node_file", 0));
  return id;
}
/* `::Name`, whatever the body around defines under it */
static int rq_root(NodeTable *nt, const char *name, int from) {
  int id = rq_at(nt, nt_new_node(nt, "ConstantPathNode"), from);
  nt_node_set_str(nt, id, "name", name);
  nt_node_set_ref(nt, id, "parent", -1);
  return id;
}
static int rq_eqq(NodeTable *nt, int recv, int from) {
  int err = rq_at(nt, ast_gvar_read(nt, "$!"), from);
  return rq_at(nt, ast_call_args(nt, recv, "===", &err, 1), from);
}
/* `[k, nil][0]`: the block's local, boxed */
static int rq_boxed_local(NodeTable *nt, const char *name, int op) {
  int k = rq_at(nt, ast_lvar_read(nt, name), op);
  nt_node_set_int(nt, k, "depth", 0);
  int pair[2] = { k, rq_at(nt, nt_new_node(nt, "NilNode"), op) }, zero = rq_at(nt, ast_int(nt, 0), op);
  return rq_at(nt, ast_call_args(nt, rq_at(nt, ast_array(nt, pair, 2), op), "[]", &zero, 1), op);
}
/* `[op].any? { |k| Module === k or raise TypeError, "..."; k === $! }`;
   a class named in `by_class` is matched as ever, by $!.class.ancestors */
static int rq_eqq_any(Compiler *c, NodeTable *nt, int op, const char **by_class, int nby) {
  char name[160];
  snprintf(name, sizeof name, "__rescue_k_%s", comp_node_tag(c, op));
  int list = rq_at(nt, ast_array(nt, &op, 1), op);
  int param = rq_at(nt, nt_new_node(nt, "RequiredParameterNode"), op);
  nt_node_set_str(nt, param, "name", name);
  int params = rq_at(nt, nt_new_node(nt, "ParametersNode"), op);
  nt_node_set_arr(nt, params, "requireds", &param, 1);
  int bp = rq_at(nt, nt_new_node(nt, "BlockParametersNode"), op);
  nt_node_set_ref(nt, bp, "parameters", params);
  int k1 = rq_at(nt, ast_lvar_read(nt, name), op), k2 = rq_at(nt, ast_lvar_read(nt, name), op);
  nt_node_set_int(nt, k1, "depth", 0);
  nt_node_set_int(nt, k2, "depth", 0);
  int is_mod = rq_at(nt, ast_call_args(nt, rq_root(nt, "Module", op), "===", &k1, 1), op);
  int err[2] = { rq_root(nt, "TypeError", op),
                 rq_at(nt, ast_str(nt, "class or module required for rescue clause"), op) };
  int check = rq_at(nt, nt_new_node(nt, "OrNode"), op);
  nt_node_set_ref(nt, check, "left", is_mod);
  nt_node_set_ref(nt, check, "right", rq_at(nt, ast_call_args(nt, -1, "raise", err, 2), op));
  /* (`[k, 0][0]`: k boxed, so that an operand typed String still has a
     `===` to compile, though the check raises first) */
  int zero = rq_at(nt, ast_int(nt, 0), op);
  int pair[2] = { k2, rq_at(nt, ast_int(nt, 0), op) };
  int boxed = rq_at(nt, ast_call_args(nt, rq_at(nt, ast_array(nt, pair, 2), op), "[]", &zero, 1), op);
  int ask = rq_eqq(nt, boxed, op);
  if (nby) {
    int *names = sp_xmalloc(sizeof *names * (size_t)nby);
    for (int i = 0; i < nby; i++) names[i] = rq_at(nt, ast_str(nt, by_class[i]), op);
    int leaf = rq_at(nt, ast_call(nt, rq_boxed_local(nt, name, op), "to_s", -1), op);
    int sep = rq_at(nt, ast_str(nt, "::"), op);
    leaf = rq_at(nt, ast_call_args(nt, leaf, "split", &sep, 1), op);
    leaf = rq_at(nt, ast_call(nt, leaf, "last", -1), op);
    int same = rq_at(nt, ast_call_args(nt, rq_at(nt, ast_array(nt, names, nby), op), "include?", &leaf, 1), op);
    free(names);
    int cls = rq_at(nt, ast_call(nt, rq_at(nt, ast_gvar_read(nt, "$!"), op), "class", -1), op);
    int anc = rq_at(nt, ast_call(nt, cls, "ancestors", -1), op), k4 = rq_boxed_local(nt, name, op);
    int isa = rq_at(nt, ast_call_args(nt, anc, "include?", &k4, 1), op);
    int alt = rq_at(nt, nt_new_node(nt, "ElseNode"), op);
    nt_node_set_ref(nt, alt, "statements", rq_at(nt, ast_stmts(nt, &ask, 1), op));
    int pick = rq_at(nt, nt_new_node(nt, "IfNode"), op);
    nt_node_set_ref(nt, pick, "predicate", same);
    nt_node_set_ref(nt, pick, "statements", rq_at(nt, ast_stmts(nt, &isa, 1), op));
    nt_node_set_ref(nt, pick, "subsequent", alt);
    ask = pick;
  }
  int body[2] = { check, ask };
  int block = rq_at(nt, nt_new_node(nt, "BlockNode"), op);
  nt_node_set_ref(nt, block, "parameters", bp);
  nt_node_set_ref(nt, block, "body", rq_at(nt, ast_stmts(nt, body, 2), op));
  int any = rq_at(nt, ast_call(nt, list, "any?", -1), op);
  nt_node_set_ref(nt, any, "block", block);
  return any;
}
/* Does the block or lambda declare the name among its parameters or locals? */
static int rq_shadows(const NodeTable *nt, int n, const char *name) {
  if (n < 0) return 0;
  const char *own = nt_str(nt, n, "name");
  if (own && sp_streq(own, name)) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (rq_shadows(nt, ch, name)) return 1;
  return 0;
}
/* A `super` in `def self.===(e)` with nothing but Module#=== above it is
   `e.is_a?(self)`: the call through a class value has no method to reach
   otherwise. Only a `super` handing on the parameter itself is rewritten:
   a bare one, or `super(e)`. `depth` counts the blocks around it. */
static void rq_module_super(NodeTable *nt, int n, const char *param, int depth) {
  if (n < 0 || nt_kind(nt, n) == NK_DefNode) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ForwardingSuperNode || k == NK_SuperNode) {
    int ac = 0;
    const int *av = k == NK_SuperNode ? nt_call_args(nt, n, &ac) : NULL;
    if (nt_ref(nt, n, "block") >= 0) return;
    if (k == NK_SuperNode && (ac != 1 || nt_kind(nt, av[0]) != NK_LocalVariableReadNode ||
                              !sp_streq(nt_str(nt, av[0], "name"), param) || nt_int(nt, av[0], "depth", 0) != depth)) return;
    int arg = k == NK_SuperNode ? av[0] : rq_at(nt, ast_lvar_read(nt, param), n);
    if (k == NK_ForwardingSuperNode) nt_node_set_int(nt, arg, "depth", depth);
    int self = rq_at(nt, nt_new_node(nt, "SelfNode"), n);
    int args = rq_at(nt, ast_args(nt, &self, 1), n);
    nt_node_reset_keep_loc(nt, n, "CallNode");
    nt_node_set_str(nt, n, "name", "is_a?");
    nt_node_set_ref(nt, n, "receiver", arg);
    nt_node_set_ref(nt, n, "arguments", args);
    nt_node_set_ref(nt, n, "block", -1);
    return;
  }
  if (k == NK_BlockNode || k == NK_LambdaNode) {
    if (rq_shadows(nt, nt_ref(nt, n, "parameters"), param)) return;
    depth++;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) rq_module_super(nt, ch, param, depth);
}
static void rq_def_super(NodeTable *nt, int d) {
  if (nt_kind(nt, d) != NK_DefNode || !sp_streq(nt_str(nt, d, "name"), "===")) return;
  int params = nt_ref(nt, d, "parameters"), rn = 0;
  const int *rq = params >= 0 ? nt_arr(nt, params, "requireds", &rn) : NULL;
  if (rn == 1) rq_module_super(nt, nt_ref(nt, d, "body"), nt_str(nt, rq[0], "name"), 0);
}
static int rq_mix_name(const char *m) {
  return m && (sp_streq(m, "extend") || sp_streq(m, "include") || sp_streq(m, "prepend"));
}
/* How many headers and writes define the constant name? */
static int rq_definitions(const NodeTable *nt, const char *name) {
  int n = 0;
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (hn && sp_streq(hn, name)) n++;
    }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    if (sp_streq(nt_str(nt, w, "name"), name)) n++;
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    const char *tn = rq_const_leaf(nt, nt_ref(nt, w, "target"));
    if (tn && sp_streq(tn, name)) n++;
  }
  return n;
}
static int rq_plain_mixins(const NodeTable *nt, int n, int depth);
static int rq_subtree_has_eqq_def(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  if (nt_kind(nt, n) == NK_DefNode && nt_ref(nt, n, "receiver") < 0 && sp_streq(nt_str(nt, n, "name"), "===")) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (rq_subtree_has_eqq_def(nt, ch)) return 1;
  return 0;
}
/* Is `name` a module of the program, defined once, with no `===` of its own
   for what mixes it in, nor in what it mixes in? */
static int rq_plain_module(const NodeTable *nt, const char *name, int depth) {
  if (!name || depth > 8 || rq_definitions(nt, name) != 1) return 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, h) {
    const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
    if (!hn || !sp_streq(hn, name)) continue;
    int body = class_def_body(nt, h), bn = 0;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      NodeKind k = nt_kind(nt, bb[i]);
      if (k == NK_AliasMethodNode) return 0;
      if (k == NK_DefNode && nt_ref(nt, bb[i], "receiver") < 0 && sp_streq(nt_str(nt, bb[i], "name"), "===")) return 0;
      if (k == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0) {
        const char *cn = nt_str(nt, bb[i], "name");
        if (sp_streq(cn, "define_method") || sp_streq(cn, "alias_method")) return 0;
      }
    }
    return rq_plain_mixins(nt, body, depth + 1);
  }
  return 0;
}
/* Is each mixing call's module a plain one? A literal is no module (a
   String's own `prepend`); anything else not read as one is not plain. */
static int rq_plain_mix(const NodeTable *nt, int call, int depth) {
  int ac = 0; const int *av = nt_call_args(nt, call, &ac);
  for (int a = 0; a < ac; a++) {
    NodeKind k = nt_kind(nt, av[a]);
    if (k == NK_StringNode || k == NK_InterpolatedStringNode || k == NK_IntegerNode) continue;
    if (!rq_plain_module(nt, rq_const_leaf(nt, av[a]), depth)) return 0;
  }
  return 1;
}
/* The mixing calls with no receiver anywhere under n */
static int rq_plain_mixins(const NodeTable *nt, int n, int depth) {
  if (n < 0) return 1;
  if (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 && rq_mix_name(nt_str(nt, n, "name")) &&
      !rq_plain_mix(nt, n, depth)) return 0;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (!rq_plain_mixins(nt, ch, depth)) return 0;
  return 1;
}
/* What any part of the program may mix into any class: a mixing call on a
   receiver, one sent by name, or a `===` defined in a block. */
static int rq_plain_program(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, call) {
    const char *cn = nt_str(nt, call, "name");
    if (nt_ref(nt, call, "receiver") >= 0 && rq_mix_name(cn) && !rq_plain_mix(nt, call, 0)) return 0;
    if (cn && (sp_streq(cn, "send") || sp_streq(cn, "__send__") || sp_streq(cn, "public_send"))) {
      int ac = 0; const int *av = nt_call_args(nt, call, &ac);
      if (ac >= 1 && nt_kind(nt, av[0]) == NK_SymbolNode && rq_mix_name(nt_str(nt, av[0], "value"))) return 0;
    }
  }
  NT_FOREACH_KIND(nt, NK_BlockNode, b)
    if (rq_subtree_has_eqq_def(nt, b)) return 0;
  return 1;
}
/* Is Module#=== surely what `super` in the `===` of the class or module
   `name` reaches? Only where the name and its superclasses' are each defined
   once, and each mixin of theirs is a plain module of the program. */
static int rq_plain_above(const NodeTable *nt, const char *name, int depth) {
  if (depth > 16 || rq_definitions(nt, name) != 1) return 0;
  if (depth == 0) {
    if (!rq_plain_program(nt)) return 0;
    NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) {
      const char *on = rq_const_leaf(nt, nt_ref(nt, sc, "expression"));
      if (on && sp_streq(on, name) && !rq_plain_mixins(nt, nt_ref(nt, sc, "body"), 0)) return 0;
    }
  }
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (!hn || !sp_streq(hn, name)) continue;
      if (!rq_plain_mixins(nt, class_def_body(nt, h), 0)) return 0;
      int sup = nt_ref(nt, h, "superclass");
      if (sup < 0) continue;
      const char *sn = rq_const_leaf(nt, sup);
      if (!sn) return 0;
      /* (a builtin superclass has no definition of the program's) */
      if (!sp_streq(sn, name) && rq_definitions(nt, sn) && !rq_plain_above(nt, sn, depth + 1)) return 0;
    }
  return 1;
}
/* Has the class of name `name` a superclass with a `===` of its own? */
static int rq_super_above(const NodeTable *nt, const char **own, int n, const char *name) {
  NT_FOREACH_KIND(nt, NK_ClassNode, h) {
    const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
    if (hn && name && sp_streq(hn, name) && rq_has(own, n, rq_const_leaf(nt, nt_ref(nt, h, "superclass")))) return 1;
  }
  return 0;
}
/* The defs of a `class << x` body. */
static void rq_sclass_supers(NodeTable *nt, int sc) {
  int body = nt_ref(nt, sc, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++)
    if (nt_kind(nt, bb[i]) == NK_DefNode && nt_ref(nt, bb[i], "receiver") < 0) rq_def_super(nt, bb[i]);
}
/* `def self.===`, `def M.===` and the `===` of `class << self` or
   `class << M`, where no superclass defines one. */
static void rq_module_supers(NodeTable *nt, const char **own, int n) {
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *name = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (!rq_sure(nt, name, 0) || !rq_plain_above(nt, name, 0) ||
          rq_has(own, n, rq_const_leaf(nt, nt_ref(nt, h, "superclass")))) continue;
      int body = class_def_body(nt, h), bn = 0;
      const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int i = 0; i < bn; i++) {
        int d = bb[i];
        if (nt_kind(nt, d) == NK_DefNode && nt_ref(nt, d, "receiver") >= 0 &&
            nt_kind(nt, nt_ref(nt, d, "receiver")) == NK_SelfNode) rq_def_super(nt, d);
        else if (nt_kind(nt, d) == NK_SingletonClassNode && nt_ref(nt, d, "expression") >= 0 &&
                 nt_kind(nt, nt_ref(nt, d, "expression")) == NK_SelfNode) rq_sclass_supers(nt, d);
      }
    }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, d, "receiver"));
    if (rq_sure(nt, on, 0) && !rq_super_above(nt, own, n, on) && rq_plain_above(nt, on, 0)) rq_def_super(nt, d);
  }
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, sc, "expression"));
    if (rq_sure(nt, on, 0) && !rq_super_above(nt, own, n, on) && rq_plain_above(nt, on, 0)) rq_sclass_supers(nt, sc);
  }
}
/* An instance variable, an attr_ or a mixin that may bring one, in a class body */
static int rq_holds_state(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_InstanceVariableReadNode || k == NK_InstanceVariableWriteNode || k == NK_InstanceVariableOrWriteNode ||
      k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode ||
      k == NK_InstanceVariableTargetNode) return 1;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) {
    const char *m = nt_str(nt, n, "name");
    if (sp_streq(m, "attr_accessor") || sp_streq(m, "attr_reader") || sp_streq(m, "attr_writer") || sp_streq(m, "attr")) return 1;
    if (sp_streq(m, "include") || sp_streq(m, "prepend")) {
      int ac = 0; const int *av = nt_call_args(nt, n, &ac);
      for (int a = 0; a < ac; a++) {
        const char *mn = rq_const_leaf(nt, av[a]);
        NT_FOREACH_KIND(nt, NK_ModuleNode, h) {
          const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
          if (mn && hn && sp_streq(hn, mn) && rq_holds_state(nt, class_def_body(nt, h))) return 1;
        }
      }
    }
  }
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (rq_holds_state(nt, ch)) return 1;
  return 0;
}
/* Is the class an exception's with instance state? Its `rescue` binds the
   class's own layout, which only the constant operand gives the binding. */
static int rq_state_exc(const NodeTable *nt, const char *name, int state, int depth) {
  if (!name || depth > 16) return 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *vn = rq_const_leaf(nt, nt_ref(nt, w, "value"));
    if (vn && sp_streq(nt_str(nt, w, "name"), name) && rq_state_exc(nt, vn, state, depth + 1)) return 1;
  }
  int header = 0, has = state;
  NT_FOREACH_KIND(nt, NK_ClassNode, h) {
    const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
    if (!hn || !sp_streq(hn, name)) continue;
    header = 1;
    has = has || rq_holds_state(nt, class_def_body(nt, h));
  }
  /* (each header: the one that names the superclass need not hold the state) */
  NT_FOREACH_KIND(nt, NK_ClassNode, h) {
    const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
    if (!hn || !sp_streq(hn, name)) continue;
    const char *sup = rq_const_leaf(nt, nt_ref(nt, h, "superclass"));
    if (sup && !sp_streq(sup, name) && rq_state_exc(nt, sup, has, depth + 1)) return 1;
  }
  /* (past the program's classes: a builtin, an exception unless Object) */
  return !header && depth > 0 && state && !sp_streq(name, "Object") && !sp_streq(name, "BasicObject");
}
/* Where each node stands in the entry file, in source order; a node of
   another file, which a require loads ahead, stands before them all. */
static void rq_number(const NodeTable *nt, int n, int *pos, int *next) {
  if (n < 0) return;
  pos[n] = ++*next;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) rq_number(nt, ch, pos, next);
}
static void rq_later(const int *pos, int n, int *last) {
  if (n >= 0 && pos[n] > *last) *last = pos[n];
}
/* The `===` defs and `define_method(:===)` among a body's statements */
static void rq_body_defs(const NodeTable *nt, int body, const int *pos, int *last) {
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) if (rq_defines_eqq(nt, bb[i])) rq_later(pos, bb[i], last);
}
/* The last place that gives the constant `name` its own `===`: a def of its
   own, an extend, the alias, or a superclass's. */
static void rq_last_def(const NodeTable *nt, const char *name, const int *pos, int *last, int depth) {
  if (!name || depth > 8) return;
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (!hn || !sp_streq(hn, name)) continue;
      int body = class_def_body(nt, h), bn = 0;
      const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int i = 0; i < bn; i++) {
        NodeKind k = nt_kind(nt, bb[i]);
        if (k == NK_DefNode && nt_ref(nt, bb[i], "receiver") >= 0 && rq_defines_eqq(nt, bb[i])) rq_later(pos, bb[i], last);
        else if (k == NK_SingletonClassNode) rq_body_defs(nt, nt_ref(nt, bb[i], "body"), pos, last);
        else if (k == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 && sp_streq(nt_str(nt, bb[i], "name"), "extend")) {
          rq_later(pos, bb[i], last);
          int ac = 0; const int *av = nt_call_args(nt, bb[i], &ac);
          for (int a = 0; a < ac; a++)
            NT_FOREACH_KIND(nt, NK_ModuleNode, mx) {
              const char *mn = rq_const_leaf(nt, nt_ref(nt, mx, "constant_path")), *an = rq_const_leaf(nt, av[a]);
              if (mn && an && sp_streq(mn, an)) rq_body_defs(nt, class_def_body(nt, mx), pos, last);
            }
        }
      }
      const char *sn = rq_const_leaf(nt, nt_ref(nt, h, "superclass"));
      if (sn && !sp_streq(sn, name)) rq_last_def(nt, sn, pos, last, depth + 1);
    }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, d, "receiver"));
    if (on && sp_streq(on, name) && rq_defines_eqq(nt, d)) rq_later(pos, d, last);
  }
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, sc, "expression"));
    if (on && sp_streq(on, name)) rq_body_defs(nt, nt_ref(nt, sc, "body"), pos, last);
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    if (!sp_streq(nt_str(nt, w, "name"), name)) continue;
    rq_later(pos, w, last);
    const char *vn = rq_const_leaf(nt, nt_ref(nt, w, "value"));
    if (vn && !sp_streq(vn, name)) rq_last_def(nt, vn, pos, last, depth + 1);
  }
}
/* Is a `super` left in a `===` that the constant `name` answers with? The
   class value has no method for it to reach. */
static int rq_left_super(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (nt_kind(nt, ch) != NK_DefNode && rq_left_super(nt, ch)) return 1;
  return 0;
}
static int rq_body_super(const NodeTable *nt, int body) {
  int bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++)
    if (rq_defines_eqq(nt, bb[i]) && rq_left_super(nt, nt_ref(nt, bb[i], nt_kind(nt, bb[i]) == NK_DefNode ? "body" : "block")))
      return 1;
  return 0;
}
static int rq_has_left_super(const NodeTable *nt, const char *name, int depth) {
  if (!name || depth > 8) return 0;
  static const NodeKind mods[] = { NK_ClassNode, NK_ModuleNode };
  for (int m = 0; m < 2; m++)
    NT_FOREACH_KIND(nt, mods[m], h) {
      const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
      if (!hn || !sp_streq(hn, name)) continue;
      int body = class_def_body(nt, h), bn = 0;
      const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int i = 0; i < bn; i++) {
        NodeKind k = nt_kind(nt, bb[i]);
        if (k == NK_DefNode && nt_ref(nt, bb[i], "receiver") >= 0 && rq_defines_eqq(nt, bb[i]) &&
            rq_left_super(nt, nt_ref(nt, bb[i], "body"))) return 1;
        if (k == NK_SingletonClassNode && rq_body_super(nt, nt_ref(nt, bb[i], "body"))) return 1;
        if (k == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 && sp_streq(nt_str(nt, bb[i], "name"), "extend")) {
          int ac = 0; const int *av = nt_call_args(nt, bb[i], &ac);
          for (int a = 0; a < ac; a++)
            NT_FOREACH_KIND(nt, NK_ModuleNode, mx) {
              const char *mn = rq_const_leaf(nt, nt_ref(nt, mx, "constant_path")), *an = rq_const_leaf(nt, av[a]);
              if (mn && an && sp_streq(mn, an) && rq_body_super(nt, class_def_body(nt, mx))) return 1;
            }
        }
      }
      const char *sn = rq_const_leaf(nt, nt_ref(nt, h, "superclass"));
      if (sn && !sp_streq(sn, name) && rq_has_left_super(nt, sn, depth + 1)) return 1;
    }
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, d, "receiver"));
    if (on && sp_streq(on, name) && rq_defines_eqq(nt, d) && rq_left_super(nt, nt_ref(nt, d, "body"))) return 1;
  }
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc) {
    const char *on = rq_const_leaf(nt, nt_ref(nt, sc, "expression"));
    if (on && sp_streq(on, name) && rq_body_super(nt, nt_ref(nt, sc, "body"))) return 1;
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *vn = rq_const_leaf(nt, nt_ref(nt, w, "value"));
    if (vn && sp_streq(nt_str(nt, w, "name"), name) && !sp_streq(vn, name) && rq_has_left_super(nt, vn, depth + 1)) return 1;
  }
  return 0;
}
static int rq_block_super(const NodeTable *nt, int n) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_BlockNode || k == NK_LambdaNode) return rq_left_super(nt, n);
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); )
    if (rq_block_super(nt, ch)) return 1;
  return 0;
}
/* Is a `super` of the `===` of `name` left inside a block, where the program
   does not compile it once the def is called? */
static int rq_uncompiled(const NodeTable *nt, const char *name) {
  if (rq_plain_above(nt, name, 0)) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (sp_streq(nt_str(nt, d, "name"), "===") && rq_block_super(nt, nt_ref(nt, d, "body"))) return 1;
  return 0;
}
/* Does the class take its `===` from a superclass, where that one writes an
   instance variable? The inherited write has no setter to reach. */
static int rq_inherits_state(const NodeTable *nt, const char *name, int depth) {
  if (!name || depth > 8) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, h) {
    const char *hn = rq_const_leaf(nt, nt_ref(nt, h, "constant_path"));
    const char *sn = rq_const_leaf(nt, nt_ref(nt, h, "superclass"));
    if (!hn || !sn || !sp_streq(hn, name) || sp_streq(sn, name)) continue;
    NT_FOREACH_KIND(nt, NK_ClassNode, p) {
      const char *pn = rq_const_leaf(nt, nt_ref(nt, p, "constant_path"));
      if (pn && sp_streq(pn, sn) && rq_holds_state(nt, class_def_body(nt, p))) return 1;
    }
    if (rq_inherits_state(nt, sn, depth + 1)) return 1;
  }
  return 0;
}
int desugar_rescue_eqq(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0, changed = 0;
  const char **own = rq_own_eqq_names(nt, &n);
  if (!n) { free(own); return 0; }
  rq_module_supers(nt, own, n);
  int n0 = nt->count, next = 0;
  int *pos = sp_xmalloc(sizeof *pos * (size_t)(n0 ? n0 : 1));
  for (int i = 0; i < n0; i++) pos[i] = -1;
  rq_number(nt, nt_root(nt, 0), pos, &next);
  /* a name whose `===` the class value cannot run matches by class */
  char *never = sp_xmalloc((size_t)n);
  int *last = sp_xmalloc(sizeof *last * (size_t)n);
  const char **by_class = sp_xmalloc(sizeof *by_class * (size_t)n);
  int walk = 1;
  for (int i = 0; i < n; i++) {
    last[i] = -1;
    rq_last_def(nt, own[i], pos, &last[i], 0);
    never[i] = rq_has_left_super(nt, own[i], 0) || rq_inherits_state(nt, own[i], 0);
    if (never[i] && rq_uncompiled(nt, own[i])) walk = 0;
  }
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_RescueNode) continue;
    int en = 0;
    const int *ev = nt_arr(nt, id, "exceptions", &en);
    if (!en) continue;
    int *ops = sp_xmalloc(sizeof *ops * (size_t)en), hit = 0;
    memcpy(ops, ev, sizeof *ops * (size_t)en);
    for (int i = 0; i < en; i++) {
      int op = ops[i], call;
      if (nt_is_const_ref_kind(nt_kind(nt, op))) {
        const char *on = nt_str(nt, op, "name");
        /* (a clause that binds nothing needs no layout: its class is asked) */
        if (!rq_has(own, n, on) || (nt_ref(nt, id, "reference") >= 0 && rq_state_exc(nt, on, 0, 0))) continue;
        /* (a clause that may run ahead of the def matches by class) */
        int at = 0;
        while (!sp_streq(own[at], on)) at++;
        if (last[at] > pos[id] || rq_inherits_state(nt, on, 0) || (never[at] && rq_uncompiled(nt, on))) continue;
        call = rq_eqq(nt, op, op);
      }
      else if (!walk) continue;
      else {
        int nby = 0;
        for (int k = 0; k < n; k++)
          if (never[k] || last[k] > pos[id]) by_class[nby++] = own[k];
        call = rq_eqq_any(c, nt, op, by_class, nby);
      }
      nt_node_set_int(nt, call, "rescue_eqq", 1);
      ops[i] = call;
      hit = changed = 1;
    }
    if (hit) nt_node_set_arr(nt, id, "exceptions", ops, en);
    free(ops);
  }
  free(by_class);
  free(last);
  free(never);
  free(pos);
  free(own);
  return changed;
}
