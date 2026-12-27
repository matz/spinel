/* refine.c -- refinements: the refinements a place of the program has active.

   A refinement is lexical: `using M` at a file's top level activates M's
   refinements from that statement to the end of the file, in a class or
   module body to the end of that body, and a `refine` block has its own
   refinement active inside. So what a call may reach is known where it is
   written, and no run-time scope is consulted.

   rf_stamp reads the program as written, before any pass rewrites it, and
   gives every node the environment it stands in: a list of activators (the
   `using` statements and `refine` blocks in force there, the latest first),
   interned as a small integer. A program with no `using` and no `refine`
   is not stamped (Compiler.rf_on stays 0) and every question here answers
   "none" at once. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "compiler.h"
#include "analyze.h"
#include "builtin_names.h"
#include "analyze_internal.h"

/* a call of `name` on self with no explicit receiver other than self */
static int rf_self_call(const NodeTable *nt, int id, const char *name) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, name)) return 0;
  int r = nt_ref(nt, id, "receiver");
  return r < 0 || nt_kind(nt, r) == NK_SelfNode;
}
/* `using X`: one argument, no block */
static int rf_is_using(const NodeTable *nt, int id) {
  if (!rf_self_call(nt, id, "using") || nt_ref(nt, id, "block") >= 0) return 0;
  int a = nt_ref(nt, id, "arguments"), n = 0;
  if (a >= 0) nt_arr(nt, a, "arguments", &n);
  return n == 1;
}
/* `refine X do ... end` */
static int rf_is_refine(const NodeTable *nt, int id) {
  if (!rf_self_call(nt, id, "refine")) return 0;
  int b = nt_ref(nt, id, "block");
  return b >= 0 && nt_kind(nt, b) == NK_BlockNode;
}

/* The environment `env` with activator `node` in front, interned. */
static int rf_env_push(Compiler *c, int env, int node) {
  const RfEnv *e = &c->rf_envs[env];
  for (int i = 0; i < c->nrf_envs; i++) {
    const RfEnv *x = &c->rf_envs[i];
    if (x->n != e->n + 1 || x->act[0] != node) continue;
    if (!e->n || memcmp(x->act + 1, e->act, sizeof(int) * (size_t)e->n) == 0) return i;
  }
  if (c->nrf_envs == c->crf_envs) {
    c->crf_envs = c->crf_envs ? c->crf_envs * 2 : 8;
    c->rf_envs = sp_xrealloc(c->rf_envs, sizeof(RfEnv) * (size_t)c->crf_envs);
    e = &c->rf_envs[env];
  }
  RfEnv *x = &c->rf_envs[c->nrf_envs];
  x->n = e->n + 1;
  x->act = sp_xmalloc(sizeof(int) * (size_t)x->n);
  x->act[0] = node;
  if (e->n) memcpy(x->act + 1, e->act, sizeof(int) * (size_t)e->n);
  return c->nrf_envs++;
}

/* Stamp id's subtree with env. `list`: id is the statement list of a file's
   top level or of a class or module body, where a `using` statement takes
   effect for the statements after it. */
static void rf_walk(Compiler *c, int id, int env, int list) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (id < 0 || nt_int(nt, id, "rf_env", 0)) return;
  nt_node_set_int(nt, id, "rf_env", env + 1);
  NodeKind k = nt_kind(nt, id);
  if (k == NK_StatementsNode && list) {
    int n = 0; const int *st = nt_arr(nt, id, "body", &n);
    /* (the array is read again each turn: a stamp may move the node's fields) */
    for (int i = 0; i < n; i++) {
      int s = st[i];
      rf_walk(c, s, env, 0);
      if (rf_is_using(nt, s)) {
        nt_node_set_int(nt, s, "rf_using", 1);
        env = rf_env_push(c, env, s);
      }
      st = nt_arr(nt, id, "body", &n);
    }
    return;
  }
  int body = -1;
  if (k == NK_ProgramNode) body = nt_ref(nt, id, "statements");
  else if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) body = nt_ref(nt, id, "body");
  int blk = rf_is_refine(nt, id) ? nt_ref(nt, id, "block") : -1;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) {
    if (ch == blk && blk >= 0) rf_walk(c, ch, rf_env_push(c, env, id), 0);
    else rf_walk(c, ch, env, ch == body && nt_kind(nt, ch) == NK_StatementsNode);
  }
}

static void rf_dump(Compiler *c) {
  const NodeTable *nt = c->nt;
  fprintf(stderr, "spinel-rf: envs=%d\n", c->nrf_envs);
  for (int i = 1; i < c->nrf_envs; i++) {
    fprintf(stderr, "spinel-rf: env %d:", i);
    for (int j = 0; j < c->rf_envs[i].n; j++) {
      int a = c->rf_envs[i].act[j];
      const char *f = nt_file_path(nt, (int)nt_int(nt, a, "node_file", 0));
      const char *sl = f ? strrchr(f, '/') : NULL;
      fprintf(stderr, " %s@%s:%d", nt_str(nt, a, "name"), sl ? sl + 1 : f ? f : "?", (int)nt_int(nt, a, "node_line", 0));
    }
    fputc('\n', stderr);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int e = rf_env_of(c, id);
    const char *nm = nt_str(nt, id, "name");
    if (e > 0 && nm) fprintf(stderr, "spinel-rf: call %s line %d env %d\n", nm, (int)nt_int(nt, id, "node_line", 0), e);
  }
}

/* Is `refine` call `id`, a statement of a module's body, one whose value
   nothing reads: one a statement follows, or the last of a body whose own
   value is dropped (climbing through a module or class that is the last
   statement of the body around it)? */
static int rf_refine_dropped(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  for (int node = id, depth = 0; node >= 0 && depth < 64; depth++) {
    int st = par[node], sn = 0;
    const int *ss = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &sn) : NULL;
    if (!ss) return 0;
    if (ss[sn - 1] != node) return 1;
    int owner = par[st];
    if (owner < 0) return 0;
    NodeKind ok = nt_kind(nt, owner);
    if (ok == NK_ProgramNode) return 1;   /* (nothing reads a file's value) */
    if ((ok != NK_ModuleNode && ok != NK_ClassNode) || nt_ref(nt, owner, "body") != st) return 0;
    if (an_value_dropped(c, par, owner)) return 1;
    node = owner;
  }
  return 0;
}
/* Is node id in the body of the innermost def around it (a method, which no `using` may run in)? */
static int rf_in_def(const NodeTable *nt, const int *par, int id) {
  /* (its body: a receiver, `def (expr).m`, and a parameter's default run elsewhere) */
  for (int from = id, q = par[id], g = 0; q >= 0 && g < 100000; from = q, q = par[q], g++)
    if (nt_kind(nt, q) == NK_DefNode) return nt_ref(nt, q, "body") == from;
  return 0;
}
/* does node write local nm (a def has its own) */
static int rf_writes_local(const NodeTable *nt, int node, const char *nm) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return 0;
  NodeKind k = nt_kind(nt, node);
  if ((k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode || k == NK_LocalVariableOrWriteNode ||
       k == NK_LocalVariableAndWriteNode || k == NK_LocalVariableOperatorWriteNode) && sp_streq(nt_str(nt, node, "name"), nm))
    return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, node); nt_child_next(nt, &it, &ch); ) if (rf_writes_local(nt, ch, nm)) return 1;
  return 0;
}
/* the classes and modules a module's own `refine` call is looked up on
   besides its singleton class and what it extends */
static int rf_core_lookup_name(const char *n) {
  static const char *const N[] = { "Module", "Object", "Kernel", "BasicObject", "Class", "Refinement", NULL };
  for (int i = 0; n && N[i]; i++) if (sp_streq(n, N[i])) return 1;
  return 0;
}
/* Does call `id` (an include, extend, prepend or definer on self) run on
   one of those: its receiver one by name, or, receiverless, written in the
   body of one (`class Object`), in a singleton class body, or in a block
   that may run with another self (class_exec, instance_eval and kin) */
/* Is node r a read of the first parameter of the mixin or inheritance hook
   it is written in (`def self.included(mod); mod.extend(X)`): the class or
   module that took the mixin, a core one only by a mixin rf_core_target
   asks of itself -- where the program calls no hook by name
   (rf_hook_called) */
static int rf_hook_param(const NodeTable *nt, const int *par, int r) {
  const char *rn = nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
  if (!rn || nt_int(nt, r, "depth", 0) != 0) return 0;
  for (int q = par[r], g = 0; q >= 0 && g < 100000; q = par[q], g++) {
    NodeKind k = nt_kind(nt, q);
    if (nt_is_block_kind(k)) return 0;
    if (k != NK_DefNode) continue;
    const char *dn = nt_str(nt, q, "name");
    static const char *const H[] = { "included", "extended", "prepended", "inherited", NULL };
    int hook = 0;
    for (int i = 0; dn && H[i]; i++) hook |= sp_streq(dn, H[i]);
    int ps = nt_ref(nt, q, "parameters"), rn0 = 0;
    const int *rq = hook && ps >= 0 ? nt_arr(nt, ps, "requireds", &rn0) : NULL;
    return rq && rn0 >= 1 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, rq[0], "name"), rn) &&
           !rf_writes_local(nt, nt_ref(nt, q, "body"), rn);
  }
  return 0;
}
/* Does the program call a mixin or inheritance hook by name (`H.included(Module)`,
   `send(:included, ..)`): then a hook's parameter may be any module */
static int rf_hook_called(const NodeTable *nt) {
  static const char *const H[] = { "included", "extended", "prepended", "inherited", "append_features", "extend_object",
                                   "prepend_features", NULL };
  static const NodeKind K[] = { NK_CallNode, NK_SymbolNode, NK_StringNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, K[q], id) {
      const char *n = nt_str(nt, id, q == 0 ? "name" : q == 1 ? "value" : "content");
      for (int i = 0; n && H[i]; i++) if (sp_streq(n, H[i])) return 1;
    }
  return 0;
}
static int rf_core_target(const NodeTable *nt, const int *par, int id, int mixin) {
  int r = nt_ref(nt, id, "receiver");
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) {
    /* (a hook's parameter takes a mixin rf_core_target asks of itself;
       a method defined on it may be one a refine call finds, as a hook
       may be called with any module) */
    if (mixin && rf_hook_param(nt, par, r) && !rf_hook_called(nt)) return 0;
    return !(nt_kind(nt, r) == NK_ConstantReadNode || nt_kind(nt, r) == NK_ConstantPathNode) || rf_core_lookup_name(nt_str(nt, r, "name"));
  }
  for (int q = par[id], from = id, g = 0; q >= 0 && g < 100000; from = q, q = par[q], g++) {
    NodeKind k = nt_kind(nt, q);
    if (k == NK_SingletonClassNode) return 1;
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, q, "constant_path");
      if (cp >= 0 && rf_core_lookup_name(nt_str(nt, cp, "name"))) return 1;
    }
    if (k == NK_BlockNode) {
      int call = par[q];
      const char *cm = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "block") == q ? nt_str(nt, call, "name") : NULL;
      if (cm && is_eval_exec_family(cm)) return 1;
    }
    (void)from;
  }
  return 0;
}
/* May a define_method or alias_method of a computed name define a method
   a module's `refine` call finds: one on its singleton side (rf_core_target).
   On self in a def or a class body it defines an instance method of that
   class's, which a refine call never looks up unless the class is one of
   those */
static int rf_definer_may_reach(const NodeTable *nt, const int *par, int id) { return rf_core_target(nt, par, id, 0); }
/* Is a name the program spells one that could activate a refinement, or ask
   of one: `using` itself (also sent, `send(:using, M)`, or taken as a
   Method), and the readers of refinements and their modules */
static int rf_activating_name(const char *n) {
  static const char *const N[] = { "using", "refinements", "used_modules", "used_refinements", "import_methods", NULL };
  for (int i = 0; n && N[i]; i++) if (sp_streq(n, N[i])) return 1;
  return 0;
}

/* `refine X do ... end` whose block only defines methods (def m, no
   receiver to run): run with no
   `using`, it has no effect but defining them on the refinement (a block
   that calls, prints or raises does that when `refine` runs) */
static int rf_quiet_refine(const NodeTable *nt, int id) {
  int b = nt_ref(nt, id, "block"), body = b >= 0 ? nt_ref(nt, b, "body") : -1;
  if (b < 0 || nt_ref(nt, b, "parameters") >= 0) return 0;
  if (body < 0) return 1;
  /* (a def on a receiver, `def (expr).m`, runs the receiver) */
  if (nt_kind(nt, body) == NK_DefNode) return nt_ref(nt, body, "receiver") < 0;
  if (nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0; const int *ss = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) if (nt_kind(nt, ss[i]) != NK_DefNode || nt_ref(nt, ss[i], "receiver") >= 0) return 0;
  return 1;
}
/* how many class or module bodies open a constant of leaf name nm, and
   whether any other write gives one a value (-1): a constant write, or a
   `const_set` of the name */
static int rf_openings(const NodeTable *nt, const char *nm) {
  int n = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, id, "constant_path");
      const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      if (cn && sp_streq(cn, nm)) n++;
      continue;
    }
    const char *wn = nt_const_write_name(nt, id);
    if (wn && sp_streq(wn, nm)) return -1;
    /* (`const_set(:X, ..)`: a computed name's keeps the pass off altogether) */
    if (k == NK_CallNode && sp_streq(nt_str(nt, id, "name"), "const_set")) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      NodeKind ak = an >= 1 ? nt_kind(nt, av[0]) : NK_NilNode;
      const char *cn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (cn && (sp_streq(cn, nm) || (strlen(cn) > strlen(nm) + 2 && sp_streq(cn + strlen(cn) - strlen(nm), nm) &&
                                      cn[strlen(cn) - strlen(nm) - 1] == ':')))
        return -1;
    }
  }
  return n;
}
/* Does constant read `arg`, `X` or `::X`, name a Class or a Module
   (Module#refine raises TypeError for another value): a core one, or one
   the program opens with `class` or `module` and gives a value no other
   way */
static int rf_module_target(const NodeTable *nt, int arg) {
  /* (`X` or `::X`: a path through another scope runs its parent, `(expr)::X`,
     or asks it, whose const_missing may answer anything) */
  if (nt_kind(nt, arg) == NK_ConstantPathNode && nt_ref(nt, arg, "parent") >= 0) return 0;
  const char *nm = nt_str(nt, arg, "name");
  if (!nm) return 0;
  int n = rf_openings(nt, nm);
  if (n < 0) return 0;
  return n > 0 || is_builtin_class_name(nm) || is_builtin_module_name(nm);
}
/* Is refine `id`, a statement of body `st` of module `owner`, run on a
   module nothing can have frozen (FrozenError): the one opening of its
   name, given a value no other way, and no core module's, and only refines this pass drops
   (or constant reads) before it in the body */
static int rf_fresh_module(const NodeTable *nt, const int *par, int st, int id, int owner) {
  int cp = nt_ref(nt, owner, "constant_path");
  const char *mn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
  /* (a core one is reopened, not made: `Kernel.freeze` may have run before) */
  if (!mn || rf_openings(nt, mn) != 1 || is_builtin_class_name(mn) || is_builtin_module_name(mn)) return 0;
  /* (run once: in the bodies of modules, classes and files alone, no loop,
     block, def or branch around it that may run it again) */
  for (int q = owner, g = 0; g < 100000; g++) {
    int up = par[q];
    if (up < 0) break;
    NodeKind uk = nt_kind(nt, up);
    if (uk == NK_ProgramNode) break;
    if (uk != NK_StatementsNode && uk != NK_ModuleNode && uk != NK_ClassNode) return 0;
    q = up;
  }
  int n = 0; const int *ss = nt_arr(nt, st, "body", &n);
  for (int i = 0; i < n && ss[i] != id; i++) {
    /* (a constant read, as an earlier refine this pass dropped is now) */
    if (nt_kind(nt, ss[i]) == NK_ConstantReadNode ||
        (nt_kind(nt, ss[i]) == NK_ConstantPathNode && nt_ref(nt, ss[i], "parent") < 0)) continue;
    if (!rf_is_refine(nt, ss[i]) || nt_ref(nt, ss[i], "receiver") >= 0 || !rf_quiet_refine(nt, ss[i])) return 0;
    int an = 0; const int *av = nt_call_args(nt, ss[i], &an);
    if (an != 1 || !rf_module_target(nt, av[0])) return 0;
  }
  return 1;
}
/* A refinement nothing activates has no effect in CRuby: `refine X do ...
   end` in a module's body defines its methods on a refinement that only a
   `using` of the module makes any call reach. So in a program that names
   no `using` -- written, sent or taken as a Method, nor asked of by
   `refinements`, `used_modules` or `import_methods`, nor reached through
   `Refinement` or `ObjectSpace` (a refinement's `target` needs one), nor reached
   by a `send` of a name the source does not tell outside a def's body
   (a `using` a method runs raises), text a `class_eval` or `module_eval`
   runs, or a `refine` of its own -- such a statement whose value
   nothing reads -- its block only defines methods (rf_quiet_refine), X a
   Class or Module (rf_module_target), the module one nothing can have
   frozen (rf_fresh_module), and no `method_added` or `const_added` hook
   to see it run, nor a method of a computed name or a mixin that a refine
   call may find (rf_core_target) -- is a read of X, and its block leaves
   the program. The defs
   in it would otherwise be taken as the module's own. */
void rf_drop_unactivated(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0;
  const int *par = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    if (is_refine_name(nm)) any = 1;
    else if (rf_activating_name(nm)) return;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    /* (one in a def's body may not: CRuby raises for a `using` a method
       runs, main's or a module's, sent or not) */
    if ((sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send")) &&
        (an < 1 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode)) &&
        !rf_in_def(nt, par, id))
      return;
    /* (text a class_eval or module_eval runs is grafted into the program, a
       `using` among it; a String `eval` or `instance_eval` is refused where
       a call may run it) */
    if ((sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval")) && an >= 1) return;
    /* (a file `load` runs again would open its module again) */
    if (sp_streq(nm, "load") && nt_ref(nt, id, "receiver") < 0) return;
    /* (a method defined or aliased under a name the source does not tell
       may be a `refine` of the program's own; a constant set so may be
       the target or the module) */
    int computed = an < 1 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode);
    if (computed && (sp_streq(nm, "define_singleton_method") || sp_streq(nm, "const_set"))) return;
    if (computed && (sp_streq(nm, "define_method") || sp_streq(nm, "alias_method")) && rf_definer_may_reach(nt, par, id)) return;
    /* (a module mixed into one a module's `refine` call looks up on, or
       extended onto one, whose methods then run with it as self: the
       module's own singleton class takes none before its first statement,
       the refine, runs -- rf_fresh_module) */
    if ((sp_streq(nm, "include") || sp_streq(nm, "prepend") || sp_streq(nm, "extend")) && rf_core_target(nt, par, id, 1)) return;
  }
  if (!any) return;
  static const NodeKind LIT[] = { NK_SymbolNode, NK_StringNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, LIT[q], id) {
      const char *v = nt_str(nt, id, q ? "content" : "value");
      /* (`send(:using, M)`, `send(:refine, X) { }`, `const_get(:Refinement)`;
         a hook defined or aliased by its literal name, `define_method(:method_added)`) */
      if (v && (rf_activating_name(v) || sp_streq(v, "refine") || sp_streq(v, "Refinement") || sp_streq(v, "ObjectSpace") ||
                sp_streq(v, "method_added") || sp_streq(v, "const_added") || sp_streq(v, "const_missing"))) return;
    }
  /* (and a hook that would see the refine run: a `method_added` its defs
     call on the refinement, a `const_added` that sees the module made, a
     `const_missing` that may answer the target) */
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && (is_refine_name(nm) || rf_activating_name(nm) || sp_streq(nm, "const_added") || sp_streq(nm, "const_missing") ||
               (sp_streq(nm, "method_added") && nt_ref(nt, id, "receiver") < 0)))
      return;
  }
  /* (a Refinement reached another way: the class itself, or every object) */
  static const NodeKind CK[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, CK[q], id) {
      const char *nm = nt_str(nt, id, "name");
      if (nm && (sp_streq(nm, "Refinement") || sp_streq(nm, "ObjectSpace"))) return;
    }
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !rf_is_refine(nt, id) || nt_ref(nt, id, "receiver") >= 0) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (an != 1 || (nt_kind(nt, av[0]) != NK_ConstantReadNode && nt_kind(nt, av[0]) != NK_ConstantPathNode)) continue;
    /* (a module's body: Class#refine and main's raise NoMethodError) */
    int st = par[id], owner = st >= 0 ? par[st] : -1;
    if (st < 0 || nt_kind(nt, st) != NK_StatementsNode || owner < 0 || nt_kind(nt, owner) != NK_ModuleNode ||
        nt_ref(nt, owner, "body") != st || !rf_refine_dropped(c, par, id)) continue;
    if (!rf_quiet_refine(nt, id) || !rf_module_target(nt, av[0]) || !rf_fresh_module(nt, par, st, id, owner)) continue;
    int arg = av[0];
    nt_replace_child(nt, st, id, arg);
    nt_node_set_ref(nt, id, "arguments", -1);
    nt_subtree_blank(nt, id);
    par = comp_parent_map(c);
  }
}

/* The module a `refine` call runs on where it is a statement of a module's body that may not run, the body of an
   if, unless or case in it (or of one around the module): that ModuleNode, or -1 for a refine that surely runs, or
   that stands anywhere else (a class, main, a block, a method). */
static int rf_may_not_run(const NodeTable *nt, const int *par, int id) {
  int owner = -1, cond = 0;
  for (int from = id, q = par[id], g = 0; q >= 0 && g < 100000; from = q, q = par[q], g++)
    switch (nt_kind(nt, q)) {
    case NK_StatementsNode: case NK_ElseNode: case NK_ProgramNode: case NK_BeginNode: case NK_RescueNode: case NK_EnsureNode: break;
    case NK_ModuleNode: case NK_ClassNode:
      if (nt_ref(nt, q, "body") != from) return -1;
      if (owner < 0) { if (nt_kind(nt, q) != NK_ModuleNode) return -1; owner = q; }
      break;
    case NK_IfNode: case NK_UnlessNode:
      if (nt_ref(nt, q, "predicate") == from) return -1;
      cond = 1;
      break;
    case NK_WhenNode: cond = 1; break;
    case NK_CaseNode:
      if (nt_ref(nt, q, "predicate") == from) return -1;
      break;
    default: return -1;
    }
  return cond ? owner : -1;
}
/* Is every opening of a constant of leaf name nm a `module`, and no other write one? */
static int rf_only_modules(const NodeTable *nt, const char *nm) {
  if (rf_openings(nt, nm) < 1) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, id) {
    int cp = nt_ref(nt, id, "constant_path");
    if (cp >= 0 && sp_streq(nt_str(nt, cp, "name"), nm)) return 0;
  }
  return 1;
}
/* A library refines a class for a Ruby that lacks a method (`unless [].respond_to?(:tally)`), in a branch the
   program may never run. Where each `refine` of the program is such a statement (rf_may_not_run), it raises
   NotImplementedError where it runs, and no refinement is ever made, so a `using M` that is a statement, M a
   module of the program's, activates none: it is a read of M (its value, self, after it). A program with any
   other refine is left as written, and refused. */
void rf_raise_conditional(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int any = 0, n0 = nt->count;
  const int *par = comp_parent_map(c);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, "import_methods")) return;
    if (nm && rf_is_using(nt, id)) any = 1;   /* (one of a module whose refine a fold dropped with its branch) */
    if (!nm || !is_refine_name(nm)) continue;
    if (!rf_is_refine(nt, id) || rf_may_not_run(nt, par, id) < 0) return;
    any = 1;
  }
  if (!any) return;
  static const NodeKind LIT[] = { NK_SymbolNode, NK_StringNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, LIT[q], id) {
      const char *v = nt_str(nt, id, q ? "content" : "value");
      if (v && (sp_streq(v, "refine") || sp_streq(v, "using"))) return;   /* (sent, or defined by the program) */
    }
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && (is_refine_name(nm) || is_using_name(nm))) return;
  }
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (rf_is_refine(nt, id)) {
      long long ln = nt_int(nt, id, "node_line", 0), fl = nt_int(nt, id, "node_file", 0);
      nt_subtree_blank(nt, nt_ref(nt, id, "block"));
      nt_node_set_ref(nt, id, "block", -1);
      nt_subtree_blank(nt, nt_ref(nt, id, "arguments"));
      exc_raise_node(nt, id, "NotImplementedError", "Refinements are not supported by AOT compilation", NULL, ln, fl);
      continue;
    }
    if (!rf_is_using(nt, id)) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    int m = av[0], st = par[id];
    if (!nt_is_const_ref_kind(nt_kind(nt, m)) || !rf_only_modules(nt, nt_str(nt, m, "name")) ||
        st < 0 || nt_kind(nt, st) != NK_StatementsNode || rf_in_def(nt, par, id)) continue;
    int sn = 0; const int *ss = nt_arr(nt, st, "body", &sn);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(sn + 1)), k = 0;
    for (int i = 0; i < sn; i++) nb[k++] = ss[i] == id ? m : ss[i];
    if (sn && ss[sn - 1] == id) {
      nb[k++] = nt_new_node(nt, "SelfNode");
      nt_node_set_int(nt, nb[k - 1], "node_line", nt_int(nt, id, "node_line", 0));
      nt_node_set_int(nt, nb[k - 1], "node_file", nt_int(nt, id, "node_file", 0));
    }
    nt_node_set_arr(nt, st, "body", nb, k);
    free(nb);
    nt_node_set_ref(nt, id, "arguments", -1);
    nt_subtree_blank(nt, id);
  }
  comp_grow_node_arrays(c);
}

void rf_stamp(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && (is_using_name(nm) || is_refine_name(nm))) { any = 1; break; }
  }
  if (!any) return;
  c->rf_on = 1;
  c->crf_envs = 8;
  c->rf_envs = sp_xcalloc((size_t)c->crf_envs, sizeof(RfEnv));
  c->nrf_envs = 1;   /* env 0: nothing active */
  for (int r = 0; r < nt_nroots(nt); r++) rf_walk(c, nt_root(nt, r), 0, 0);
  const char *d = getenv("SPINEL_RF_DUMP");
  if (d && *d && *d != '0') rf_dump(c);
}

int rf_env_of(Compiler *c, int id) {
  if (!c->rf_on || id < 0) return 0;
  const NodeTable *nt = c->nt;
  /* a node a later pass made stands where the node it copies stood, or where
     its parent stands */
  for (int hops = 0; id >= 0 && id < nt->count && hops < 4096; hops++) {
    int v = (int)nt_int(nt, id, "rf_env", 0);
    if (v) return v - 1;
    int src = nt_clone_source(nt, id);
    if (src >= 0 && src != id) { id = src; continue; }
    int np; const int *par = elab_node_parents(c, &np);
    id = par && id < np ? par[id] : -1;
  }
  return 0;
}
