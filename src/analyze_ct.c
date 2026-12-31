/* analyze_ct.c -- class-body code run when the program is compiled.

   A class or module body sometimes defines a family of constants and
   classes from a table, with a loop the body runs once when its file loads:

     module HTTPStatus
       StatusMessage = { 200 => 'OK', 404 => 'Not Found' }
       CodeToError = {}
       StatusMessage.each { |code, message|
         err_name = message.gsub(/[ \-]/, '')
         const_set("RC_#{err_name.upcase}", code)
         err_class = Class.new(code < 400 ? Success : ClientError)
         err_class.instance_variable_set(:@code, code)
         const_set(err_name, err_class)
         CodeToError[code] = err_class
       }
     end

   Every name and value is known when the program is compiled. The loop is
   run here by the compile-time evaluator (ct_eval.c), and what it does
   becomes the body's own statements, in place of the loop:

     RC_OK = 200; class OK < Success; @code = 200; end; CodeToError[200] = OK; ...;
     StatusMessage

   (Hash#each answers its receiver). The classes it names are ordinary class
   nodes, so the registration that follows makes them as it makes a written
   class: nothing of the loop is left for the generated program to run.

   The loop runs here only when nothing else can make it answer otherwise.
   Each condition is one question below, asked at the loop's point in the
   walk (ct_table_loop_form): the methods by the load record, and the
   table's uses by the nodes that may run before the loop, since CRuby has
   run it by the time a later one runs, and the constants' values by the
   nodes that may run before the loop (a later value replaces the loop's,
   as the written-out statements it becomes are the source's writes:
   elab_note_spliced_const_write).

     ct_table_only_read        the table's constant is written once and only
                               read, by calls that leave it as it is
     ct_const_given_elsewhere  a constant the loop sets is given a value
                               anywhere else in the program
     ct_core_method_changed    the program changes a core method the loop ran
     ct_loop_inherited_at      an inherited hook of a superclass's chain
                               answers at the point (the
                               record's, or a definer it cannot read that
                               may run before); const_set, const_added and
                               instance_variable_set are the frame's own

   The loop must be a statement of a class or module body, `H.each` or
   `H.each_pair` with a block of two parameters, H a constant the body
   assigned a Hash literal of literal keys and values earlier. A class it
   makes must be named by a const_set before anything else uses it, and gets
   instance variables only before then. A String it writes out is a frozen
   literal's (the table's under the frozen-string-literal pragma), written
   as that literal, or one the loop made, written as a new unfrozen String;
   an object the loop made (such a String, an Array) is written at one place
   only, since each place's node is a new object (ct_objects_written_once).
   Anything else leaves the loop as written. */
#include "sp_strtab.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "ct_eval.h"
#include "sp_strtab.h"

/* two names, either of which may be missing (NULL), are the same */
static int ct_eq(const char *a, const char *b) { return a && b && sp_streq(a, b); }

/* Does `call` stand in the block of a loop the walk may run
   (ct_table_loop_form: `H.each { |k, v| ... }`, H a constant, a statement
   of a class or module body)? A pass ahead of the walk leaves such a call
   as written, for the walk's evaluator to run (a Class.new of a local
   superclass); where the walk does not run the loop, it is the call it
   was. parent: the parent map. */
int ct_in_walk_loop_block(const NodeTable *nt, const int *parent, int call) {
  for (int x = call; x >= 0; x = parent[x]) {
    if (nt_kind(nt, x) != NK_BlockNode) continue;
    int lp = parent[x];
    if (lp < 0 || nt_kind(nt, lp) != NK_CallNode || nt_ref(nt, lp, "block") != x) return 0;
    int recv = nt_ref(nt, lp, "receiver");
    const char *m = nt_str(nt, lp, "name");
    if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode || nt_ref(nt, lp, "arguments") >= 0 || !m || !is_each_or_pair(m)) return 0;
    int list = parent[lp], frame = list >= 0 ? parent[list] : -1;
    return list >= 0 && nt_kind(nt, list) == NK_StatementsNode && frame >= 0 &&
           class_def_opens_frame(nt, frame) && class_def_body(nt, frame) == list;
  }
  return 0;
}

/* ---- the questions ---- */

/* the modules `node` stands in, lexically ("A::B", "" at the top level);
   0 where one is a singleton class or a path that can't be spelled */
static int ct_lexical_path(const NodeTable *nt, const int *parent, int node, char *buf, size_t cap) {
  buf[0] = '\0';
  for (int a = parent[node]; a >= 0; a = parent[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_SingletonClassNode) return 0;
    if (!nt_is_class_or_mod_kind(k)) continue;
    char seg[512]; int rooted = 0;
    if (!nt_const_path_text(nt, nt_ref(nt, a, "constant_path"), seg, sizeof seg, 0, &rooted)) return 0;
    size_t slen = strlen(seg), blen = strlen(buf), sep = blen ? 2 : 0;
    if (slen + sep + blen + 1 > cap) return 0;
    memmove(buf + slen + sep, buf, blen + 1);
    memcpy(buf, seg, slen);
    if (sep) { buf[slen] = ':'; buf[slen + 1] = ':'; }
    if (rooted) break;
  }
  return 1;
}

/* the last name of a constant's full path */
static const char *ct_leaf(const char *full) {
  const char *l = strrchr(full, ':');
  return l ? l + 1 : full;
}

/* Does a definition at `at`, spelled `path` (the constant path node, or -1
   with `leaf` for a plain name written in the body), give the constant
   `full` a value? A plain name or a rooted path names one constant; a
   relative path's head is looked up when it runs, so any constant of its
   last name counts. */
static int ct_defines(const NodeTable *nt, const int *parent, int at, int path, const char *leaf, const char *full) {
  char outer[1024], seg[512], t[1600];
  int rooted = 0;
  if (path >= 0) {
    if (!nt_const_path_text(nt, path, seg, sizeof seg, 0, &rooted)) return 1;
    if (rooted) return ct_eq(seg, full);
    if (strstr(seg, "::")) return ct_eq(nt_str(nt, path, "name"), ct_leaf(full));
    leaf = seg;
  }
  if (!ct_lexical_path(nt, parent, at, outer, sizeof outer)) return 1;
  snprintf(t, sizeof t, "%s%s%s", outer, outer[0] ? "::" : "", leaf);
  return ct_eq(t, full);
}

/* Is one of the constants `full[0..n)` ("M::Name") given a value anywhere
   in the program outside the loop `loop`: a class or module of that name, a
   write or a multiple assignment's target, or a const_set naming it, or
   naming a constant the scan can't spell? A const_set then replaces the
   value (with CRuby's warning) where a class definition would reopen it.
   One walk of the table for all of them. */
/* Does node id give one of the constants full[0..n) a value (the test of
   ct_const_given_elsewhere for one node) */
static int ct_gives_const(const NodeTable *nt, const int *parent, int id, char *const *full, int n, int loop,
                          const char *own) {
  NodeKind k = nt_kind(nt, id);
  const char *leaf = NULL;
  int path = -1;   /* the definition's path node, -1 for a plain name */
  switch (k) {
  case NK_ClassNode: case NK_ModuleNode:
    path = nt_ref(nt, id, "constant_path"); leaf = nt_str(nt, path, "name");
    break;
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
  case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode:
    leaf = nt_str(nt, id, "name");
    break;
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode:
    path = nt_ref(nt, id, "target"); leaf = nt_str(nt, path, "name");
    break;
  case NK_ConstantPathTargetNode:
    path = id; leaf = nt_str(nt, id, "name");
    break;
  case NK_CallNode: {
    if (!nt_name_is(nt, id, SYM_CONST_SET) || nt_within(parent, id, loop)) break;
    int an = 0, args = nt_ref(nt, id, "arguments"), rv = nt_ref(nt, id, "receiver");
    /* (at the loop's point, in the walk: a const_set on self in another
       class or module body sets that one's constant, never the loop's) */
    if (own && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode)) {
      char at_path[1024];
      if (ct_lexical_path(nt, parent, id, at_path, sizeof at_path) && !sp_streq(at_path, own)) break;
    }
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    leaf = an ? an_literal_name(nt, av[0]) : NULL;
    if (!leaf) return 1;
    /* on another receiver: any constant of that name */
    if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)
      for (int i = 0; i < n; i++) if (ct_eq(ct_leaf(full[i]), leaf)) return 1;
    break;
  }
  default: break;
  }
  if (!leaf) return 0;
  for (int i = 0; i < n; i++)
    if (ct_eq(ct_leaf(full[i]), leaf) && ct_defines(nt, parent, id, path, leaf, full[i])) return 1;
  return 0;
}
/* The constant nodes of the facts' map by their leaf names (CtConstIdx,
   below), for the loop scans in the walk: one pass for all the loops */
typedef struct CtConstIdx CtConstIdx;
static const int *ct_const_idx_ids(CtConstIdx *x, const char *leaf, int *n);
static const int *ct_const_idx_unspelled(CtConstIdx *x, int *n);
/* The record's answers at a loop the walk runs (ct_table_loop_form): the
   frame's class and the loop's point. */
typedef struct { Compiler *c; int cls; LoadPoint p; CtConstIdx *idx; } CtLoopAt;
/* In the walk: does node id run after the loop, so that CRuby has run the
   loop by then? It does when it is in a statement after the loop's own in
   a body the loop's statement runs in straight on (its class or module
   body, the bodies around that, a file's top level), and not in a BEGIN
   block. A method or a block it is in is made there, after the loop, so
   it runs after too. (By the program's nesting, since the record has
   points only for the statements the walk has reached.) */
static int ct_runs_after(const NodeTable *nt, const int *parent, const CtLoopAt *at, int id) {
  if (!at) return 0;
  int st = at->p.node;
  for (int a = id, from = -1; a >= 0; from = a, a = parent[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_PreExecutionNode) return 0;
    if (k != NK_StatementsNode || from < 0) continue;
    /* is a list the loop's statement runs in straight on: which of its
       statements holds the loop */
    int on = -1;
    for (int b = st, bf = -1; b >= 0; bf = b, b = parent[b]) {
      if (b == a) { on = bf; break; }
      NodeKind bk = nt_kind(nt, b);
      if (b != st && bk != NK_StatementsNode && bk != NK_ClassNode && bk != NK_ModuleNode && bk != NK_ProgramNode) break;
    }
    if (on < 0) continue;
    if (on == from) return 0;
    int n = 0;
    const int *body = nt_arr(nt, a, "body", &n);
    for (int i = 0; i < n; i++) {
      if (body[i] == from) return 0;
      if (body[i] == on) return 1;
    }
    return 0;
  }
  return 0;
}
static int ct_const_given_elsewhere(const NodeTable *nt, const int *parent, int count, char *const *full, int n, int loop,
                                    const char *own, const CtLoopAt *at) {
  CtConstIdx *x = at ? at->idx : NULL;
  if (x) {
    /* only the nodes of the constants' leaves, and the const_sets the scan
       can't spell */
    for (int i = 0; i < n; i++) {
      int m = 0; const int *ids = ct_const_idx_ids(x, ct_leaf(full[i]), &m);
      for (int k = 0; k < m; k++)
        if (!ct_runs_after(nt, parent, at, ids[k]) && ct_gives_const(nt, parent, ids[k], full, n, loop, own)) return 1;
    }
    int m = 0; const int *ids = ct_const_idx_unspelled(x, &m);
    for (int k = 0; k < m; k++)
      if (!ct_runs_after(nt, parent, at, ids[k]) && ct_gives_const(nt, parent, ids[k], full, n, loop, own)) return 1;
    return 0;
  }
  for (int id = 0; id < count; id++) if (ct_gives_const(nt, parent, id, full, n, loop, own)) return 1;
  return 0;
}

/* Does const_set `id`, whose name the scan can't spell, stand in a class
   body's table loop (`T.each { |n| const_set(n, ..) }`)? Such a loop is
   unrolled with its own names (desugar_table_loop_const_sets), or stays a
   call Spinel refuses. */
static int ct_in_body_table_loop(const NodeTable *nt, const int *parent, int id) {
  for (int a = parent[id]; a >= 0; a = parent[a]) {
    NodeKind k = nt_kind(nt, a);
    if (nt_is_scope_owner_kind(k)) return 0;
    if (k != NK_BlockNode) continue;
    int call = parent[a];
    const char *cn = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
    if (!cn || nt_ref(nt, call, "block") != a || !(sp_streq(cn, "each") || sp_streq(cn, "each_pair"))) return 0;
    int st = parent[call];
    if (st < 0 || nt_kind(nt, st) != NK_StatementsNode || parent[st] < 0) return 0;
    return nt_is_class_or_mod_kind(nt_kind(nt, parent[st]));
  }
  return 0;
}
/* For the desugar's unroll of a class body's const_set loop `loop`
   (dmu_unroll_one): is one of the constants the loop sets, `leaves[0..n)`
   under the loop's lexical path, given a value elsewhere in the program
   (ct_const_given_elsewhere's question: a class or module of the name, a
   write, a const_set naming it), so that the loop stays as written? Not by
   a const_set the scan can't spell in another class body's table loop,
   which unrolls with its own names or stays a call Spinel refuses, nor by
   a call of const_set with fewer than its two arguments, a method of the
   program's. 1 too where the loop's path can't be spelled. */
int ct_loop_consts_given_elsewhere(const NodeTable *nt, const int *parent, int count, int loop,
                                   const char *const *leaves, int n) {
  char own[1024];
  if (n <= 0 || !ct_lexical_path(nt, parent, loop, own, sizeof own)) return 1;
  char **full = sp_xmalloc(sizeof *full * (size_t)n);
  for (int i = 0; i < n; i++) {
    size_t l = strlen(own) + strlen(leaves[i]) + 3;
    full[i] = sp_xmalloc(l);
    snprintf(full[i], l, "%s%s%s", own, own[0] ? "::" : "", leaves[i]);
  }
  int r = 0;
  for (int id = 0; id < count && !r; id++) {
    if (!ct_gives_const(nt, parent, id, full, n, loop, own)) continue;
    if (nt_kind(nt, id) == NK_CallNode) {
      int an = 0, args = nt_ref(nt, id, "arguments"), splat = 0;
      const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
      for (int i = 0; i < an; i++) splat |= nt_kind(nt, av[i]) == NK_SplatNode;
      /* Module#const_set takes a name and a value: a call of fewer arguments
         (an options object's `opts.const_set`, reading an entry) is a
         method of the program's, which sets no constant */
      if (an < 2 && !splat) continue;
      if ((an < 1 || !an_literal_name(nt, av[0])) && ct_in_body_table_loop(nt, parent, id)) continue;
    }
    r = 1;
  }
  for (int i = 0; i < n; i++) free(full[i]);
  free(full);
  return r;
}

/* `n` names one of the classes and modules `anc` lists: a constant read or
   a path whose last name is one of them */
static int ct_names_one(const NodeTable *nt, int n, const char *anc) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_UnsupportedNode;
  if (!nt_is_const_ref_kind(k)) return 0;
  const char *nm = nt_str(nt, n, "name");
  /* (a reopened Class is a module of its own by now: desugar_class_reopen) */
  return core_ancestry_contains(anc, nm && sp_streq(nm, CLASS_REOPEN_NAME) ? "Class" : nm);
}

/* the class, module or singleton class whose body `node` is in, -1 at the
   top level, or -2 for a node the program no longer holds: one a graft
   replaced in its body (a class_eval text's call, sce_body) has no parent,
   as the program node has, and is nobody's, not the top level's */
static int ct_owner(const NodeTable *nt, const int *parent, int node) {
  int a = node;
  for (; parent[a] >= 0; a = parent[a]) {
    NodeKind k = nt_kind(nt, parent[a]);
    if (nt_is_module_body_kind(k)) return parent[a];
  }
  return nt_kind(nt, a) == NK_ProgramNode ? -1 : -2;
}

/* is owner `o` (ct_owner) one of `names` (ct_names_one): a class or module
   of that name, the singleton class of one, or the top level (Object's,
   where Object is among them); a node out of the program is nobody's */
static int ct_owned_by(const NodeTable *nt, int o, const char *names) {
  if (o == -2) return 0;
  if (o < 0) return core_ancestry_contains(names, "Object");
  int p = nt_ref(nt, o, nt_kind(nt, o) == NK_SingletonClassNode ? "expression" : "constant_path");
  return ct_names_one(nt, p, names);
}

/* Are a and b one name: reads of one variable, or literals of one text */
static int ct_same_name_node(const NodeTable *nt, int a, int b) {
  NodeKind ka = nt_kind(nt, a), kb = nt_kind(nt, b);
  if (ka != kb) return 0;
  if (ka == NK_LocalVariableReadNode) return ct_eq(nt_str(nt, a, "name"), nt_str(nt, b, "name"));
  return ct_eq(an_literal_name(nt, a), an_literal_name(nt, b));
}
/* Does definer call `call` give or take a method `meth`: 1 when one of the
   names it spells is `meth` or one is not spelled (a variable). A send of a
   literal name (`send(:define_method, :inherited)`) is read as the call it
   names; a send whose target is computed reaches only the program's own
   methods, and like any call that names no method answers 0. */
static int ct_call_names(const NodeTable *nt, int call, const char *meth) {
  int an = 0, from = 0;
  const int *av = call_args(nt, call, &an);
  const char *namer = call_sent_name(nt, call, &from);
  if (!namer || !is_method_naming_call(namer)) return 0;
  if (an <= from) return 1;
  /* `alias_method m, m`, the new name the old (a library's way of silencing
     CRuby's redefinition warning): no method gets a definition it did not
     have, whatever m holds */
  if (sp_streq(namer, "alias_method") && an - from == 2 && ct_same_name_node(nt, av[from], av[from + 1])) return 0;
  for (int i = from; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_TrueNode || k == NK_FalseNode) continue;   /* attr's writer flag names no method */
    const char *lit = an_literal_name(nt, av[i]);
    if (!lit || ct_eq(lit, meth)) return 1;
    if (!is_method_list_call(namer)) break;   /* define_method / alias_method: the first names the method */
  }
  return 0;
}

/* The classes a reopening of which may put a method ahead of cls#meth in an
   instance's lookup: cls alone where cls defines meth itself (an own row of
   core_class_methods.inc, core_method_vis without inheritance: Array#each)
   -- an ancestor's def, an include anywhere and a prepend into an ancestor
   all come after the class's own method -- else cls and CRuby's ancestors of
   it (core_class_ancestors): Class#const_set is Module's, which a
   reopening of Module changes. */
static int ct_ran_own(const CtRan *r) { return core_method_vis(r->cls, r->meth, 0, NULL) > 0; }
static const char *ct_ran_reach(const CtRan *r) {
  return ct_ran_own(r) ? r->cls : core_class_ancestors(r->cls);
}
/* Does definer call `call` spell `meth` among the methods it names
   (ct_call_names, but a name the scan can't read spells nothing) */
static int ct_call_spells(const NodeTable *nt, int call, const char *meth) {
  int an = 0, from = 0;
  const int *av = call_args(nt, call, &an);
  const char *namer = call_sent_name(nt, call, &from);
  if (!namer || !is_method_naming_call(namer)) return 0;
  for (int i = from; i < an; i++) {
    const char *lit = an_literal_name(nt, av[i]);
    if (lit && ct_eq(lit, meth)) return 1;
    if (!is_method_list_call(namer)) break;   /* define_method / alias_method: the first names the method */
  }
  return 0;
}
/* Does the text of literal `node` (a String, a Symbol, the literal parts of
   an interpolated one) hold `meth`: the text of an eval that may define it */
static int ct_literal_holds(const NodeTable *nt, int node, const char *meth) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  const char *s = k == NK_StringNode ? nt_str(nt, node, "content") : k == NK_SymbolNode ? nt_str(nt, node, "value") : NULL;
  if (s) return strstr(s, meth) != NULL;
  if (k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) return 0;
  int pn = 0; const int *parts = nt_arr(nt, node, "parts", &pn);
  for (int i = 0; i < pn; i++) if (ct_literal_holds(nt, parts[i], meth)) return 1;
  return 0;
}
/* Does the subtree under `node` spell a definition of `meth`: a def or an
   alias of the name, a definer that spells it (ct_call_spells), an eval of
   a text that holds it? The block of a class_eval through a receiver the
   scan cannot place, the body of a module such a receiver prepends. */
static int ct_subtree_spells_def(const NodeTable *nt, int node, const char *meth) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode && ct_eq(nt_str(nt, node, "name"), meth)) return 1;
  if (k == NK_AliasMethodNode && ct_eq(nt_str(nt, nt_ref(nt, node, "new_name"), "value"), meth)) return 1;
  if (k == NK_CallNode) {
    if (ct_call_spells(nt, node, meth)) return 1;
    const char *sent = call_sent_name(nt, node, NULL);
    if (sent && is_class_eval_family(sent)) {
      int an = 0; const int *av = call_args(nt, node, &an);
      for (int i = 0; i < an; i++) if (ct_literal_holds(nt, av[i], meth)) return 1;
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (ct_subtree_spells_def(nt, _ch, meth)) return 1; }
  return 0;
}
/* Does a module or class the program defines under the last name `leaf`
   spell a definition of `meth` (ct_subtree_spells_def) */
static int ct_named_body_spells_def(const NodeTable *nt, int count, const char *leaf, const char *meth) {
  for (int id = 0; id < count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_class_or_mod_kind(k)) continue;
    if (!ct_eq(nt_str(nt, nt_ref(nt, id, "constant_path"), "name"), leaf)) continue;
    if (ct_subtree_spells_def(nt, nt_ref(nt, id, "body"), meth)) return 1;
  }
  return 0;
}
/* is receiver `r` a singleton class (`singleton_class.define_method`): its
   methods are a class's or one object's, never a fresh instance's */
static int ct_singleton_recv(const NodeTable *nt, int r) {
  return r >= 0 && nt_kind(nt, r) == NK_CallNode && ct_eq(nt_str(nt, r, "name"), "singleton_class") &&
         nt_ref(nt, r, "arguments") < 0;
}
/* Does change call `id` (`sent`: the name it finally calls, a change call)
   through a receiver the scan cannot place -- a variable, a call's answer --
   reach a method `meth`? Where it spells the name: a definer that names it,
   a literal block that defines it, a text that holds it, a module named by
   a constant whose body defines it. One that spells nothing changes no
   method of the compiled program: a definer or eval the run time names, an
   include or prepend on an explicit receiver, is refused where it runs
   (docs/limitations.md), and one the walk places runs on a class whose
   reopening the scan reads in its place. */
static int ct_unplaced_change_reaches(const NodeTable *nt, int count, int id, const char *sent, const char *meth) {
  if (is_method_naming_call(sent)) return ct_call_spells(nt, id, meth);
  int an = 0, from = 0;
  const int *av = call_args(nt, id, &an);
  (void)call_sent_name(nt, id, &from);
  if (sp_streq(sent, "include") || sp_streq(sent, "prepend")) {
    for (int i = from; i < an; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      if ((nt_is_const_ref_kind(k)) &&
          ct_named_body_spells_def(nt, count, nt_str(nt, av[i], "name"), meth)) return 1;
    }
    return 0;
  }
  if (is_class_eval_family(sent)) {
    int blk = nt_ref(nt, id, "block");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && ct_subtree_spells_def(nt, nt_ref(nt, blk, "body"), meth)) return 1;
    for (int i = from; i < an; i++) if (ct_literal_holds(nt, av[i], meth)) return 1;
    return 0;
  }
  return 0;
}

/* Does the program change one of the core methods `ran[0..n)` (cls#meth) as
   a fresh instance of cls sees it: a def, alias or definer call of that name
   in a body the instance's lookup reaches ahead of the builtin
   (ct_ran_reach: the class's own reopening for a method it defines itself,
   an ancestor's too for one it inherits, the singleton class of one, the top
   level where Object is among them), a prepend, class_eval, send or other
   change there that the scan can't name, a refinement of one, or a change
   through a receiver the scan cannot place that spells the method
   (ct_unplaced_change_reaches)? An include comes after the class's own
   method, and a singleton class's methods are no fresh instance's. The
   ancestors are CRuby's (core_class_ancestors); a class that table does not
   hold counts as changed. One walk of the table's nodes [0, count), which
   parent maps, for all of them. */
static int ct_core_method_changed(const NodeTable *nt, const int *parent, int count, const CtRan *ran, int n) {
  for (int i = 0; i < n; i++) if (!core_class_ancestors(ran[i].cls)) return 1;
  for (int id = 0; id < count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = nt_str(nt, id, "name");
    if (k == NK_DefNode || k == NK_AliasMethodNode) {
      const char *dn = k == NK_DefNode ? nm : nt_str(nt, nt_ref(nt, id, "new_name"), "value");
      int r = k == NK_DefNode ? nt_ref(nt, id, "receiver") : -1;
      for (int i = 0; i < n; i++) {
        const char *names = ct_ran_reach(&ran[i]);
        if (!ct_eq(dn, ran[i].meth)) continue;
        if (r >= 0 && nt_kind(nt, r) != NK_SelfNode ? ct_names_one(nt, r, names)
                                                     : ct_owned_by(nt, ct_owner(nt, parent, id), names)) return 1;
      }
    }
    else if (k == NK_SingletonClassNode) {
      for (int i = 0; i < n; i++) if (ct_names_one(nt, nt_ref(nt, id, "expression"), ct_ran_reach(&ran[i]))) return 1;
    }
    else if (k == NK_CallNode) {
      int r = nt_ref(nt, id, "receiver");
      int self_recv = r < 0 || nt_kind(nt, r) == NK_SelfNode;
      int naming = is_method_naming_call(nm), change = is_core_change_call(nm);
      if (is_refine_name(nm)) {
        int an; const int *av = nt_call_args(nt, id, &an);
        for (int i = 0; i < n && an; i++) if (ct_names_one(nt, av[0], ct_ran_reach(&ran[i]))) return 1;
        continue;
      }
      if (!naming && !change) continue;
      /* (a send of a written name does what the name does: `String.__send__(:inherited, K)`, a hook the walk fires,
         changes no method) */
      if (is_send_family(nm)) {
        const char *sent = call_sent_name(nt, id, NULL);
        if (sent && !is_method_naming_call(sent) && !is_core_change_call(sent) && !is_refine_name(sent)) continue;
      }
      /* a singleton class's methods (`singleton_class.define_method(..)`,
         define_singleton_method) are a class's or one object's */
      if (ct_singleton_recv(nt, r) || ct_eq(nm, "define_singleton_method")) continue;
      int mine = 0;
      for (int i = 0; i < n; i++) {
        const char *names = ct_ran_reach(&ran[i]);
        if (!(self_recv ? ct_owned_by(nt, ct_owner(nt, parent, id), names) : ct_names_one(nt, r, names))) continue;
        mine = 1;
        /* a module included here comes after a method the class defines itself */
        if (ct_eq(nm, "include") && ct_ran_own(&ran[i])) continue;
        if (naming ? ct_call_names(nt, id, ran[i].meth) : 1) return 1;
      }
      /* through a receiver the scan cannot place (a variable, a call's
         answer): where the call spells the method */
      if (!mine && !self_recv && !nt_is_const_ref_kind(nt_kind(nt, r)) &&
          !(nt_kind(nt, r) == NK_CallNode && nt_name_is(nt, r, SYM_NEW))) {
        const char *sent = call_sent_name(nt, id, NULL);
        if (sent && is_core_change_call(sent))
          for (int i = 0; i < n; i++) if (ct_unplaced_change_reaches(nt, count, id, sent, ran[i].meth)) return 1;
      }
    }
  }
  return 0;
}


/* the frame the local variables of `node` belong to: the def, class, module
   or singleton class body around it, or -1 at the top level */
static int ct_local_frame(const NodeTable *nt, const int *parent, int node) {
  for (int a = parent[node]; a >= 0; a = parent[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_DefNode || k == NK_SingletonClassNode || class_def_opens_frame(nt, a)) return a;
  }
  return -1;
}
/* The nodes ct_name_can_be and ct_param_can_be look for, filed once for a scan of the table (at its first
   local name): a local's writes and parameters by name and frame, the defs, aliases and calls by the method
   name they concern. A walk of the table per name grew as the names times the program. */
typedef struct { int built, n, cap; SpStrIntMap head; struct { int id, next; } *link; } CtNames;
static void ct_names_free(CtNames *x) { sp_strint_free_owned(&x->head); free(x->link); }
/* The key a name is filed under, the whole name in it: in `buf`, or where it
   is longer in a block the caller frees */
static char *ct_names_key(char *buf, size_t cap, char tag, const char *name, int frame) {
  size_t need = (size_t)snprintf(buf, cap, "%c%d\x01%s", tag, frame, name) + 1;
  if (need <= cap) return buf;
  char *big = sp_xmalloc(need);
  snprintf(big, need, "%c%d\x01%s", tag, frame, name);
  return big;
}
static void ct_names_add(CtNames *x, char tag, const char *name, int frame, int id) {
  char buf[512];
  if (!name) return;
  char *key = ct_names_key(buf, sizeof buf, tag, name, frame);
  if (x->n == x->cap) { x->cap = x->cap ? 2 * x->cap : 64; x->link = sp_xrealloc(x->link, sizeof *x->link * (size_t)x->cap); }
  x->link[x->n].id = id;
  x->link[x->n].next = sp_strint_get(&x->head, key, 0);
  sp_strint_put_copy(&x->head, key, ++x->n, 256);
  if (key != buf) free(key);
}
/* the first link filed so, 0 for none; x->link[i - 1] is link i */
static int ct_names_first(const CtNames *x, char tag, const char *name, int frame) {
  char buf[512];
  char *key = ct_names_key(buf, sizeof buf, tag, name, frame);
  int first = sp_strint_get(&x->head, key, 0);
  if (key != buf) free(key);
  return first;
}
static int ct_name_can_be(const NodeTable *nt, const int *parent, int count, CtNames *x, int node, const char *meth, int depth);
/* Can the text an interpolated String or Symbol `node` makes be `meth`:
   where meth holds its literal parts in order, the first at its start and
   the last at its end (`"#{name}_default"` makes no const_set) */
static int ct_interp_can_be(const NodeTable *nt, int node, const char *meth) {
  int pn = 0; const int *parts = nt_arr(nt, node, "parts", &pn);
  size_t ml = strlen(meth), pos = 0;
  for (int i = 0; i < pn; i++) {
    if (nt_kind(nt, parts[i]) != NK_StringNode) continue;   /* an embedded expression: any text */
    const char *s = nt_str(nt, parts[i], "content");
    if (!s) return 1;
    size_t sl = strlen(s);
    if (pn == 1) return ct_eq(s, meth);
    if (i == 0) {
      if (sl > ml || strncmp(meth, s, sl) != 0) return 0;
      pos = sl;
    }
    else if (i == pn - 1) {
      if (sl > ml - pos || strcmp(meth + ml - sl, s) != 0) return 0;
      pos = ml;
    }
    else {
      const char *f = strstr(meth + pos, s);
      if (!f) return 0;
      pos = (size_t)(f - meth) + sl;
    }
  }
  return 1;
}
/* Can required parameter `i` of def `d` be `meth` at a call? Every plain
   call of the def's name (its one def in the program, no alias of it, no
   Method object of it; a `new` is a call of initialize) passes at its place
   a name read by ct_name_can_be; a splat ahead of the place passes anything. A send whose name the scan
   can't read passes the arguments it is given, which the scan reads at
   the send: it is not read as a caller of every method. */
static int ct_param_can_be(const NodeTable *nt, const int *parent, int count, CtNames *x, int d, int i, const char *meth, int depth) {
  const char *dn = nt_str(nt, d, "name");
  if (!dn) return 1;
  int defs = 0;
  for (int l = ct_names_first(x, 'd', dn, 0); l; l = x->link[l - 1].next) defs++;
  if (defs != 1) return 1;
  if (ct_names_first(x, 'a', dn, 0)) return 1;
  for (int l = ct_names_first(x, 'c', dn, 0); l; l = x->link[l - 1].next) {
    int id = x->link[l - 1].id;
    int an = 0, from = 0;
    const int *av = call_args(nt, id, &an);
    const char *sent = call_sent_name(nt, id, &from);
    if (!sent) continue;
    /* a Method object of the name (`method(:m)`, through a send too) */
    if (an > from && ct_eq(an_literal_name(nt, av[from]), dn))
      if (is_method_object_maker(sent)) return 1;
    if (ct_eq(sent, "alias_method") && an - from == 2 && ct_eq(an_literal_name(nt, av[from + 1]), dn)) return 1;
    /* a `new` runs the built class's initialize with its arguments: any
       class's, as the scan does not place the receiver */
    if (!ct_eq(sent, dn) && !(is_new_name(sent) && ct_eq(dn, "initialize"))) continue;
    for (int a = from; a <= from + i && a < an; a++) {
      NodeKind ak = nt_kind(nt, av[a]);
      if (nt_is_nonpos_arg_kind(ak)) return 1;
    }
    if (from + i >= an) continue;   /* too few arguments: not a call of this def */
    if (ct_name_can_be(nt, parent, count, x, av[from + i], meth, depth + 1)) return 1;
  }
  return 0;
}
/* Can the method name `node` gives a definer be `meth`? A literal: its
   text. An interpolated String or Symbol: by its literal parts
   (ct_interp_can_be). A local: every value written to it in its frame,
   and, a parameter of the def, every argument the def's calls pass at its
   place (ct_param_can_be); one a block takes, or a multiple assignment or
   an operator write gives, is any name. Anything else -- a call's answer,
   a splat -- is any name. */
static int ct_is_name_write(NodeKind w) {
  return w == NK_LocalVariableWriteNode || w == NK_LocalVariableOrWriteNode || w == NK_LocalVariableAndWriteNode;
}
static void ct_names_build(const NodeTable *nt, const int *parent, int count, CtNames *x) {
  x->built = 1;
  for (int id = 0; id < count; id++) {
    NodeKind w = nt_kind(nt, id);
    if (ct_is_name_write(w) || w == NK_LocalVariableOperatorWriteNode || w == NK_LocalVariableTargetNode ||
        w == NK_RequiredParameterNode || w == NK_OptionalParameterNode || w == NK_RestParameterNode ||
        w == NK_RequiredKeywordParameterNode || w == NK_OptionalKeywordParameterNode ||
        w == NK_KeywordRestParameterNode || w == NK_BlockParameterNode)
      ct_names_add(x, 'w', nt_str(nt, id, "name"), ct_local_frame(nt, parent, id), id);
    else if (w == NK_DefNode) ct_names_add(x, 'd', nt_str(nt, id, "name"), 0, id);
    else if (w == NK_AliasMethodNode) ct_names_add(x, 'a', nt_str(nt, nt_ref(nt, id, "old_name"), "value"), 0, id);
    else if (w == NK_CallNode) {
      /* under the name it sends, and under each other name ct_param_can_be reads it for */
      int an = 0, from = 0;
      const int *av = call_args(nt, id, &an);
      const char *sent = call_sent_name(nt, id, &from);
      if (!sent) continue;
      ct_names_add(x, 'c', sent, 0, id);
      if (an > from && is_method_object_maker(sent)) {
        const char *lit = an_literal_name(nt, av[from]);
        if (lit && !ct_eq(lit, sent)) ct_names_add(x, 'c', lit, 0, id);
      }
      if (ct_eq(sent, "alias_method") && an - from == 2) {
        const char *lit = an_literal_name(nt, av[from + 1]);
        if (lit && !ct_eq(lit, sent)) ct_names_add(x, 'c', lit, 0, id);
      }
      if (is_new_name(sent) && !ct_eq(sent, "initialize")) ct_names_add(x, 'c', "initialize", 0, id);
    }
  }
}
static int ct_name_can_be(const NodeTable *nt, const int *parent, int count, CtNames *x, int node, const char *meth, int depth) {
  if (node < 0 || depth > 3) return 1;
  NodeKind k = nt_kind(nt, node);
  const char *lit = an_literal_name(nt, node);
  if (lit) return ct_eq(lit, meth);
  if (k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode) return ct_interp_can_be(nt, node, meth);
  if (k != NK_LocalVariableReadNode) return 1;
  const char *vn = nt_str(nt, node, "name");
  int frame = ct_local_frame(nt, parent, node), seen = 0;
  if (!x->built) ct_names_build(nt, parent, count, x);
  for (int l = vn ? ct_names_first(x, 'w', vn, frame) : 0; l; l = x->link[l - 1].next) {
    int id = x->link[l - 1].id;
    NodeKind w = nt_kind(nt, id);
    int write = ct_is_name_write(w);
    seen = 1;
    if (write) {
      if (ct_name_can_be(nt, parent, count, x, nt_ref(nt, id, "value"), meth, depth + 1)) return 1;
      continue;
    }
    /* a required parameter of the def itself: read at the def's calls */
    if (w == NK_RequiredParameterNode && frame >= 0 && nt_kind(nt, frame) == NK_DefNode) {
      int ps = nt_ref(nt, frame, "parameters"), rn = 0, at = -1;
      const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
      for (int j = 0; j < rn; j++) if (rq[j] == id) at = j;
      if (at >= 0) {
        if (ct_param_can_be(nt, parent, count, x, frame, at, meth, depth)) return 1;
        continue;
      }
    }
    return 1;
  }
  return seen ? 0 : 1;   /* a name never written here: the scan can't say */
}
/* Does definer call `call` name `meth`, or a name that may be it: ct_call_names
   with a name the scan can't read at once read down to its texts (ct_name_can_be) */
static int ct_call_may_name(const NodeTable *nt, const int *parent, int count, CtNames *x, int call, const char *meth) {
  int an = 0, from = 0;
  const int *av = call_args(nt, call, &an);
  const char *namer = call_sent_name(nt, call, &from);
  if (!namer || !is_method_naming_call(namer)) return 0;
  if (an <= from) return 1;
  if (sp_streq(namer, "alias_method") && an - from == 2 && ct_same_name_node(nt, av[from], av[from + 1])) return 0;
  for (int i = from; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_TrueNode || k == NK_FalseNode) continue;   /* attr's writer flag names no method */
    if (ct_name_can_be(nt, parent, count, x, av[i], meth, 0)) return 1;
    if (!is_method_list_call(namer)) break;   /* define_method / alias_method: the first names the method */
  }
  return 0;
}

/* Does the program define a method `meth` where a class or module value
   could reach it: a def, an alias, or a definer call that names it or names
   a method the scan can't read down to texts that are not it
   (ct_call_may_name: an interpolated name's literal parts, a local's writes,
   a parameter's arguments at the def's calls) -- at
   the top level (Object's), in a reopening of Module, Class, Object,
   BasicObject or Kernel or on one of them, in a module's body (one any class
   may extend), in a singleton class's or on an explicit receiver (`def
   self.m` in any body, `def X.m`, `define_singleton_method`,
   `singleton_class.m`), in a
   class below Module or Class or below a class of the program's, or named in
   a definer on a receiver the scan cannot place? A def in the body of a
   plain class (one below a builtin other than Module and Class, or none) is
   its instances' alone, which no class or module value is: an options
   object's `def const_set = self[:const_set]` leaves the class bodies'
   const_set Module's. A definer whose name is not spelled, on a receiver
   that is not a constant (`klass.define_method(name)`), defines a method of
   that receiver's instances, which reach a class value only were the
   variable to hold Module or Class itself: not counted. */
static int ct_defined_for_class_values(const NodeTable *nt, const int *parent, CtNames *x, const char *meth) {
  static const char *const roots[] = { "Module", "Class", "Object", "BasicObject", "Kernel", NULL };
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    int recv = -1;
    if (k == NK_DefNode) {
      if (!ct_eq(nt_str(nt, id, "name"), meth)) continue;
      /* a def on a receiver, self among them: a singleton method, the
         class's own where the body is a class's */
      if (nt_ref(nt, id, "receiver") >= 0) return 1;
    }
    else if (k == NK_AliasMethodNode) {
      if (!ct_eq(nt_str(nt, nt_ref(nt, id, "new_name"), "value"), meth)) continue;
    }
    else if (k == NK_CallNode) {
      if (!ct_call_may_name(nt, parent, nt->count, x, id, meth)) continue;
      recv = nt_ref(nt, id, "receiver");
      const char *cn = nt_str(nt, id, "name");
      int sing = (cn && ct_eq(cn, "define_singleton_method")) ||
                 (recv >= 0 && nt_kind(nt, recv) == NK_CallNode && ct_eq(nt_str(nt, recv, "name"), "singleton_class"));
      if (sing) return 1;
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
        /* on a constant: one of the roots is changed; another class's
           instances are not class values. On anything else: counted only
           where the name is spelled (`klass.define_method(:const_set)`) */
        if (nt_is_const_ref_kind(nt_kind(nt, recv))) {
          const char *rn = nt_str(nt, recv, "name");
          for (int i = 0; roots[i]; i++) if (rn && ct_eq(rn, roots[i])) return 1;
          continue;
        }
        int an = 0, from = 0;
        const int *av = call_args(nt, id, &an);
        (void)call_sent_name(nt, id, &from);
        int spelled = 0;
        for (int i = from; i < an; i++) { const char *lit = an_literal_name(nt, av[i]); if (lit && ct_eq(lit, meth)) spelled = 1; }
        if (spelled) return 1;
        continue;
      }
    }
    else continue;
    /* on self: the frame the definition stands in */
    int a = parent[id];
    while (a >= 0 && !class_def_opens_frame(nt, a) && nt_kind(nt, a) != NK_SingletonClassNode) a = parent[a];
    if (a < 0 || nt_kind(nt, a) != NK_ClassNode) return 1;   /* the top level, a module, a singleton class, a builder */
    const char *cn = class_def_bare_name(nt, a);
    if (!cn) return 1;
    for (int i = 0; roots[i]; i++) if (ct_eq(cn, roots[i])) return 1;
    int sup = nt_ref(nt, a, "superclass");
    if (sup < 0) continue;
    const char *sn = nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_str(nt, sup, "name") : NULL;
    if (!sn || ct_eq(sn, "Module") || ct_eq(sn, "Class") || !is_builtin_class_name(sn)) return 1;
  }
  return 0;
}

int ct_method_defined_for_class_values(const NodeTable *nt, const int *parent, const char *meth) {
  CtNames x = { 0 };
  int r = ct_defined_for_class_values(nt, parent, &x, meth);
  ct_names_free(&x);
  return r;
}

/* For the desugar's unroll of a class body's table loop (dmu_unroll_one):
   does the program change cls#meth (`Array#each`, `Hash#each_pair`) as the
   table sees it, so that the loop stays as written? ct_core_method_changed's
   question, of one method. */
int ct_table_each_changed(const NodeTable *nt, const int *parent, int count, const char *cls, const char *meth) {
  CtRan ran;
  ran.cls = cls; ran.meth = meth;
  return ct_core_method_changed(nt, parent, count, &ran, 1);
}

/* ct_table_each_changed of the whole table, asked again as a step splices
   code in: the answer is kept, and the nodes appended since it was taken are
   looked at alone. Only one that may change a method (a def or alias of the
   name, a singleton class, a call that names or changes methods, a refine)
   asks the whole table again: a scan of the table per graft grows as the
   square of the grafts. */
typedef struct { const NodeTable *nt; const char *cls, *meth; int count, ans; } CtEachMemo;
static int ct_new_node_may_change(const NodeTable *nt, int id, const char *meth) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_SingletonClassNode) return 1;
  if (k == NK_DefNode) return ct_eq(nt_str(nt, id, "name"), meth);
  if (k == NK_AliasMethodNode) return ct_eq(nt_str(nt, nt_ref(nt, id, "new_name"), "value"), meth);
  if (k != NK_CallNode) return 0;
  const char *nm = nt_str(nt, id, "name");
  return nm && (is_method_naming_call(nm) || is_core_change_call(nm) || is_refine_name(nm));
}
static CtEachMemo ct_each_memo[8];
static int ct_each_nmemo;
/* (each program's analysis starts with none kept: a table freed and another made at its address is another) */
void ct_table_each_memo_reset(void) { ct_each_nmemo = 0; }
int ct_table_each_changed_now(NodeTable *nt, const char *cls, const char *meth) {
  CtEachMemo *memo = ct_each_memo;
  int nmemo = ct_each_nmemo;
  CtEachMemo *m = NULL;
  for (int i = 0; i < nmemo && !m; i++)
    if (memo[i].nt == nt && ct_eq(memo[i].cls, cls) && ct_eq(memo[i].meth, meth)) m = &memo[i];
  if (m && m->count <= nt->count && !m->ans) {
    int id = m->count;
    while (id < nt->count && !ct_new_node_may_change(nt, id, meth)) id++;
    m->count = id;
    if (id == nt->count) return 0;
  }
  else if (m && m->count == nt->count) return m->ans;
  if (!m) {
    m = &memo[nmemo < 8 ? ct_each_nmemo++ : 0];
    m->nt = nt; m->cls = cls; m->meth = meth;
  }
  m->ans = ct_table_each_changed(nt, nt_parents(nt), nt->count, cls, meth);
  m->count = nt->count;
  return m->ans;
}

/* Is node id a def, an alias or a definer call of `meth`, as ct_method_defined counts them? */
int ct_node_binds(const NodeTable *nt, int id, const char *meth) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) return ct_eq(nt_str(nt, id, "name"), meth);
  if (k == NK_AliasMethodNode) return ct_eq(nt_str(nt, nt_ref(nt, id, "new_name"), "value"), meth);
  return k == NK_CallNode && ct_call_names(nt, id, meth);
}

/* Does the program define a method `meth` anywhere, on any receiver: a def,
   an alias, or a definer call that names it or names a method the scan
   can't read (ct_call_names), directly or through a send. Asked of the methods
   that run whatever class the receiver is: a hook CRuby calls (inherited,
   const_added) or a method a module of the program may override for itself
   (const_set, instance_variable_set). */
int ct_method_defined(const NodeTable *nt, const char *meth) { return ct_method_defined_from(nt, meth, 0); }

/* ct_method_defined among the nodes from `from` on */
int ct_method_defined_from(const NodeTable *nt, const char *meth, int from) {
  for (int id = from; id < nt->count; id++)
    if (ct_node_binds(nt, id, meth)) return 1;
  return 0;
}

/* Is the constant `name` (the loop's table) written once, and named
   elsewhere only as the receiver of a call that reads the Hash and leaves it
   as it is (the loop's own each; not another each, freeze or to_h, which
   answer the Hash itself) or as the head of a path? A class or module of
   that name, its singleton class, a def on it, a refinement or any other
   use hands it on, and a path write or multiple assignment of that name
   writes it again. */
/* The test of ct_table_only_read for one node: 1 a write of the table, 0
   a use that leaves it as it is (or no use), -1 any other use */
static int ct_table_use(const NodeTable *nt, const int *parent, int id, const char *name, int loop) {
  NodeKind k = nt_kind(nt, id);
  uint32_t t = nt_kind_traits(k);
  if ((t & NTK_CONST) && (t & NTK_ASSIGN_W)) return ct_eq(nt_str(nt, id, "name"), name) ? 1 : 0;
  if ((t & NTK_CONST_SLOT) && (t & NTK_ANY_WRITE)) {
    int cn = (t & NTK_TARGET) ? id : nt_ref(nt, id, "target");
    return ct_eq(nt_str(nt, cn, "name"), name) ? -1 : 0;
  }
  switch (k) {
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    if (!ct_eq(nt_str(nt, id, "name"), name)) return 0;
    int p = parent[id];
    if (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode && nt_ref(nt, p, "parent") == id) return 0;
    if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != id) return -1;
    const char *m = nt_str(nt, p, "name");
    if (!is_hash_read_only(m) || (p != loop && is_hash_self_answer(m))) return -1;
    return 0;
  }
  default: return 0;
  }
}
/* (in the walk, a use that runs after the loop is none of its business:
   CRuby has run the loop by then) */
static int ct_table_only_read(const NodeTable *nt, const int *parent, int count, const char *name, int loop,
                              const CtLoopAt *at) {
  CtConstIdx *x = at ? at->idx : NULL;
  int writes = 0, m = 0;
  const int *ids = x ? ct_const_idx_ids(x, name, &m) : NULL;
  for (int k = 0; k < (x ? m : count); k++) {
    if (x && ct_runs_after(nt, parent, at, ids[k])) continue;
    int u = ct_table_use(nt, parent, x ? ids[k] : k, name, loop);
    if (u < 0) return 0;
    writes += u;
  }
  return writes == 1;
}

/* ---- the loop ---- */

/* the Hash literal `h` as the table's keys and values: every one a literal
   the evaluator reads, no repeated key */
static int ct_table(const NodeTable *nt, CtEnv *e, int h, Mv **keys, Mv **vals, int *n) {
  if (nt_kind(nt, h) != NK_HashNode) return 0;
  int en = 0;
  const int *el = nt_arr(nt, h, "elements", &en);
  *n = en;
  *keys = sp_xcalloc((size_t)en + 1, sizeof(Mv));
  *vals = sp_xcalloc((size_t)en + 1, sizeof(Mv));
  int ok = 1;
  for (int i = 0; i < en && ok; i++) {
    CtVal kv, vv;
    ok = nt_kind(nt, el[i]) == NK_AssocNode && ct_eval(nt, e, nt_ref(nt, el[i], "key"), &kv) && kv.k == CT_VALUE &&
         ct_eval(nt, e, nt_ref(nt, el[i], "value"), &vv) && vv.k == CT_VALUE &&
         kv.mv.k != MV_ARR && vv.mv.k != MV_ARR && kv.mv.k != MV_HASH && vv.mv.k != MV_HASH;
    if (ok) { (*keys)[i] = kv.mv; (*vals)[i] = vv.mv; }
    for (int j = 0; j < i && ok; j++) if (mv_eq((*keys)[i], (*keys)[j])) ok = 0;   /* a repeated key */
  }
  return ok;
}

/* can v be written back as a node, with the classes named so far */
static int ct_spellable(const CtEnv *e, const int *named, CtVal v) {
  if (v.k == CT_CONST) return 1;
  if (v.k == CT_CLASS) return named[v.cls];
  switch (v.mv.k) {
  case MV_UNDEF: return 0;
  /* a frozen literal's String is the literal of its bytes, and one the loop
     made is a new unfrozen String: a node spells either. Not a table's
     unfrozen element, nor a String the loop made and froze */
  case MV_STR: return v.mv.lit == v.mv.frozen;
  case MV_ARR: case MV_HASH:
    for (int i = 0; i < (v.mv.k == MV_HASH ? 2 : 1) * v.mv.n; i++) {
      CtVal x; memset(&x, 0, sizeof x); x.mv = v.mv.a[i];
      if (!ct_spellable(e, named, x)) return 0;
    }
    return 1;
  default: return 1;
  }
}

/* the identities of the objects the loop made that value v holds (a String
   or an Array: a node spells each as a new object) onto *ids */
static void ct_made_objects(Mv v, const void ***ids, int *n, int *cap) {
  const void *id = v.k == MV_STR && !v.lit ? (const void *)v.s : (v.k == MV_ARR || v.k == MV_HASH) ? (const void *)v.a : NULL;
  if (!id) return;
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *ids = sp_xrealloc(*ids, sizeof(void *) * (size_t)*cap);
  }
  (*ids)[(*n)++] = id;
  for (int i = 0; (v.k == MV_ARR || v.k == MV_HASH) && i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) ct_made_objects(v.a[i], ids, n, cap);
}

/* Is every object the loop made written at one place? Each place writes a
   new object, where CRuby's places would hold the one the loop made. */
static int ct_objects_written_once(const CtEnv *e) {
  const void **ids = NULL;
  int n = 0, cap = 0, ok = 1;
  for (int i = 0; i < e->nfx; i++) {
    const CtFx *f = &e->fx[i];
    if (f->k == CT_FX_INDEX_SET) ct_made_objects(f->key.mv, &ids, &n, &cap);
    if (f->k != CT_FX_CLASS_NEW && !f->names) ct_made_objects(f->val.mv, &ids, &n, &cap);
  }
  for (int i = 1; i < n && ok; i++)   /* by equality: a loop makes few objects */
    for (int j = 0; j < i && ok; j++) ok = ids[i] != ids[j];
  free(ids);
  return ok;
}

static int ct_node(NodeTable *nt, const char *type) {
  int id = nt_new_node(nt, type);
  if (id < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  return id;
}

static int ct_const_read(NodeTable *nt, const char *name) {
  int id = ct_node(nt, "ConstantReadNode");
  nt_node_set_str(nt, id, "name", name);
  return id;
}

/* `<id>.freeze`: an Array or Hash written anew keeps its frozen state */
static int ct_freeze_node(NodeTable *nt, int id) {
  int call = ct_node(nt, "CallNode");
  nt_node_set_str(nt, call, "name", "freeze");
  nt_node_set_ref(nt, call, "receiver", id);
  nt_node_set_ref(nt, call, "arguments", -1);
  nt_node_set_ref(nt, call, "block", -1);
  return call;
}

/* the node of a value ct_spellable accepts */
static int ct_value_node(NodeTable *nt, const CtEnv *e, CtVal v) {
  if (v.k == CT_CONST) return nt_clone_subtree(nt, v.node);
  if (v.k == CT_CLASS) return ct_const_read(nt, e->cls[v.cls].name);
  int id;
  switch (v.mv.k) {
  case MV_REF:   /* (the read that answers its object; or a hidden local's, which ct_spell_value names) */
    if (v.mv.i >= 0) return nt_clone_subtree(nt, (int)v.mv.i);
    id = ct_node(nt, "LocalVariableReadNode");
    nt_node_set_str(nt, id, "name", "");
    nt_node_set_int(nt, id, "depth", 0);
    nt_node_set_int(nt, id, "ct_hidden", -v.mv.i);
    return id;
  case MV_NIL: return ct_node(nt, "NilNode");
  case MV_TRUE: return ct_node(nt, "TrueNode");
  case MV_FALSE: return ct_node(nt, "FalseNode");
  case MV_INT: id = ct_node(nt, "IntegerNode"); nt_node_set_int(nt, id, "value", v.mv.i); return id;
  case MV_FLT: id = ct_node(nt, "FloatNode"); nt_put_content(nt, id, v.mv.s); return id;
  case MV_STR:
    id = ct_node(nt, "StringNode");
    nt_node_set_str(nt, id, "content", v.mv.s);
    if (v.mv.frozen) nt_node_set_int(nt, id, "fzl", 1);
    return id;
  case MV_SYM: id = ct_node(nt, "SymbolNode"); nt_node_set_str(nt, id, "value", v.mv.s); return id;
  case MV_HASH: {   /* `{key => value, ...}` */
    int *el = sp_xmalloc(sizeof(int) * ((size_t)v.mv.n + 1));
    for (int i = 0; i < v.mv.n; i++) {
      CtVal k, x; memset(&k, 0, sizeof k); memset(&x, 0, sizeof x);
      k.mv = v.mv.a[2 * i]; x.mv = v.mv.a[2 * i + 1];
      el[i] = ct_node(nt, "AssocNode");
      nt_node_set_ref(nt, el[i], "key", ct_value_node(nt, e, k));
      nt_node_set_ref(nt, el[i], "value", ct_value_node(nt, e, x));
    }
    id = ct_node(nt, "HashNode");
    nt_node_set_arr(nt, id, "elements", el, v.mv.n);
    free(el);
    return v.mv.frozen ? ct_freeze_node(nt, id) : id;
  }
  default: {
    int *el = sp_xmalloc(sizeof(int) * ((size_t)v.mv.n + 1));
    for (int i = 0; i < v.mv.n; i++) {
      CtVal x; memset(&x, 0, sizeof x); x.mv = v.mv.a[i];
      el[i] = ct_value_node(nt, e, x);
    }
    id = ct_node(nt, "ArrayNode");
    nt_node_set_arr(nt, id, "elements", el, v.mv.n);
    free(el);
    return v.mv.frozen ? ct_freeze_node(nt, id) : id;
  }
  }
}

static void ct_push(int **v, int *n, int *cap, int id) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 16;
    *v = sp_xrealloc(*v, sizeof(int) * (size_t)*cap);
  }
  (*v)[(*n)++] = id;
}

/* Can the loop's effects be written as statements of the body of `outer`
   (its module path): each class named by its first const_set and given
   instance variables only before, every constant set once and given no
   value elsewhere, every value spellable when it is written? */
static int ct_effects_writable(const NodeTable *nt, const int *parent, int count, const CtEnv *e, const char *outer, int loop,
                               const CtLoopAt *at) {
  int *named = sp_xcalloc((size_t)e->ncls + 1, sizeof(int));
  char **full = sp_xcalloc((size_t)e->nfx + 1, sizeof(char *));
  int ok = 1, nfull = 0;
  for (int i = 0; i < e->nfx && ok; i++) {
    const CtFx *f = &e->fx[i];
    if (f->k == CT_FX_IVAR_SET) ok = !named[f->cls] && ct_spellable(e, named, f->val);
    /* a String key the loop made is stored as a frozen copy if the receiver
       is a Hash (and as itself if not): which is not known here */
    else if (f->k == CT_FX_INDEX_SET)
      ok = ct_spellable(e, named, f->key) && !(f->key.mv.k == MV_STR && !f->key.mv.lit) && ct_spellable(e, named, f->val);
    else if (f->k == CT_FX_CONST_SET) {
      for (int j = 0; j < i && ok; j++) if (e->fx[j].k == CT_FX_CONST_SET && ct_eq(e->fx[j].name, f->name)) ok = 0;
      size_t len = strlen(outer) + strlen(f->name) + 3;
      full[nfull] = sp_xmalloc(len);
      snprintf(full[nfull++], len, "%s%s%s", outer, outer[0] ? "::" : "", f->name);
      if (ok && f->names) named[f->val.cls] = 1;
      else if (ok) ok = ct_spellable(e, named, f->val);
    }
  }
  for (int k = 0; k < e->ncls && ok; k++) ok = named[k];   /* a class left anonymous is a run-time value */
  if (ok) ok = ct_objects_written_once(e);
  if (ok) ok = !ct_const_given_elsewhere(nt, parent, count, full, nfull, loop, at ? outer : NULL, at);
  for (int i = 0; i < nfull; i++) free(full[i]);
  free(full); free(named);
  return ok;
}

/* the statements the effects stand for, appended to *out */
static void ct_effects_write(NodeTable *nt, const CtEnv *e, int **out, int *n, int *cap) {
  int **ivars = sp_xcalloc((size_t)e->ncls + 1, sizeof(int *));
  int *niv = sp_xcalloc((size_t)e->ncls + 1, sizeof(int)), *civ = sp_xcalloc((size_t)e->ncls + 1, sizeof(int));
  for (int i = 0; i < e->nfx; i++) {
    const CtFx *f = &e->fx[i];
    if (f->k == CT_FX_IVAR_SET) {
      int w = ct_node(nt, "InstanceVariableWriteNode");
      nt_node_set_str(nt, w, "name", f->name);
      nt_node_set_ref(nt, w, "value", ct_value_node(nt, e, f->val));
      ct_push(&ivars[f->cls], &niv[f->cls], &civ[f->cls], w);
    }
    else if (f->k == CT_FX_CONST_SET && f->names) {
      /* the class takes its name: its definition, with what was set on it */
      int cls = ct_node(nt, "ClassNode"), body = -1;
      if (niv[f->val.cls]) {
        body = ct_node(nt, "StatementsNode");
        nt_node_set_arr(nt, body, "body", ivars[f->val.cls], niv[f->val.cls]);
      }
      nt_node_set_ref(nt, cls, "constant_path", ct_const_read(nt, f->name));
      nt_node_set_ref(nt, cls, "superclass", nt_clone_subtree(nt, e->cls[f->val.cls].parent));
      nt_node_set_ref(nt, cls, "body", body);
      ct_push(out, n, cap, cls);
    }
    else if (f->k == CT_FX_CONST_SET) {
      int w = ct_node(nt, "ConstantWriteNode");
      nt_node_set_str(nt, w, "name", f->name);
      nt_node_set_ref(nt, w, "value", ct_value_node(nt, e, f->val));
      ct_push(out, n, cap, w);
    }
    else if (f->k == CT_FX_INDEX_SET) {
      int args = ct_node(nt, "ArgumentsNode"), kv[2];
      kv[0] = ct_value_node(nt, e, f->key);
      kv[1] = ct_value_node(nt, e, f->val);
      nt_node_set_arr(nt, args, "arguments", kv, 2);
      int call = ct_node(nt, "CallNode");
      nt_node_set_str(nt, call, "name", "[]=");
      nt_node_set_int(nt, call, "attr_write", 1);
      nt_node_set_ref(nt, call, "receiver", nt_clone_subtree(nt, f->recv.node));
      nt_node_set_ref(nt, call, "arguments", args);
      nt_node_set_ref(nt, call, "block", -1);
      ct_push(out, n, cap, call);
    }
  }
  for (int k = 0; k < e->ncls; k++) free(ivars[k]);
  free(ivars); free(niv); free(civ);
}

/* Run loop statement `st` = before[i] of a body, whose statements before
   it are before[0..i). On success its statements are appended to *out and 1
   is answered. *parent is the table's parent map, made here when a loop
   first gets past its shape (and again after an expansion grew the table). */
static int ct_loop_core_changed_at(const CtLoopAt *at, const CtRan *ran, int n);
/* The classes a superclass of a class the loop makes stands for, itself and those above it: the program's, each by its
   index, and the first builtin above them (a CORE_*) */
typedef struct { int *cls, n, cap; int core[16], ncore; } CtSupers;
/* Put in the chain of the class the constant node `ref` of the loop names at its point; 0 where the record cannot say
   which class that is, or what is above it */
static int ct_supers_add(const NodeTable *nt, const CtLoopAt *at, int ref, CtSupers *s) {
  Compiler *c = at->c;
  const char *nm = ref >= 0 && nt_kind(nt, ref) == NK_ConstantReadNode ? nt_str(nt, ref, "qc_orig_name") : NULL;
  if (!nm && ref >= 0 && nt_kind(nt, ref) == NK_ConstantReadNode) nm = nt_str(nt, ref, "name");
  const LrDef *d = NULL;
  if (!nm || elab_const_at(c, at->p.node, nm, at->p, &d) != ELAB_YES || !d || d->node < 0 || nt_kind(nt, d->node) != NK_ClassNode) return 0;
  int k = elab_header_class(c, d->node, NULL, NULL);
  for (int up = k, core = -1; ; up = elab_class_super_now(c, up, &core)) {
    if (up == ELAB_SUP_NONE) return k >= 0;   /* (Object's, whose methods are no class's own) */
    if (up == ELAB_SUP_CORE) {
      if (s->ncore == (int)(sizeof s->core / sizeof s->core[0])) return 0;
      s->core[s->ncore++] = core;
      return 1;
    }
    if (up < 0 || comp_class_anonymous(c, up)) return 0;
    for (int i = 0; i < s->n; i++) if (s->cls[i] == up) return 1;   /* (and those above it) */
    if (s->n == s->cap) s->cls = sp_xrealloc(s->cls, (size_t)(s->cap = s->cap ? s->cap * 2 : 8) * sizeof *s->cls);
    s->cls[s->n++] = up;
  }
}
/* Is def node id one on the class side of a class or module that no class in sup is, by the names of both: `def
   self.m` or a def in `class << self` that stands in its body, or `def Other.m`? A name that a constant write gives
   too may name any class. */
static int ct_def_on_other_class(const NodeTable *nt, const int *parent, const CtLoopAt *at, int id, const CtSupers *sup) {
  if (nt_kind(nt, id) != NK_DefNode) return 0;
  int on = nt_ref(nt, id, "receiver"), a = id;
  if (on < 0 || nt_kind(nt, on) == NK_SelfNode) {
    int meta = on < 0;
    do a = parent[a]; while (a >= 0 && (nt_kind(nt, a) == NK_StatementsNode || nt_is_cond_kind(nt_kind(nt, a)) || nt_kind(nt, a) == NK_ElseNode));
    if (a >= 0 && meta && nt_kind(nt, a) == NK_SingletonClassNode) {
      on = nt_ref(nt, a, "expression");
      if (on >= 0 && nt_kind(nt, on) == NK_SelfNode) {
        do a = parent[a]; while (a >= 0 && nt_kind(nt, a) == NK_StatementsNode);
        meta = 0;
      }
    }
    if (on < 0 || nt_kind(nt, on) == NK_SelfNode) {
      if (a < 0 || meta || !nt_is_class_or_mod_kind(nt_kind(nt, a))) return 0;
      on = nt_ref(nt, a, "constant_path");
    }
  }
  const char *leaf = on >= 0 && nt_is_const_ref_kind(nt_kind(nt, on)) ? nt_str(nt, on, "name") : NULL;
  if (!leaf || !at->idx) return 0;
  int n = 0;
  const int *w = ct_const_idx_ids(at->idx, leaf, &n);
  for (int i = 0; i < n; i++) if (!nt_is_class_or_mod_kind(nt_kind(nt, w[i])) && !nt_is_const_ref_kind(nt_kind(nt, w[i]))) return 0;
  for (int i = 0; i < sup->n; i++) { const char *q = class_ruby_name(at->c, sup->cls[i]); if (!q || ct_eq(ct_leaf(q), leaf)) return 0; }
  for (int i = 0; i < sup->ncore; i++) if (builtin_class_below(core_class_name(sup->core[i]), leaf)) return 0;
  return 1;
}
/* Is a method `meth` defined by one of the definers that may run before
   the loop: a def,
   alias or definer call (its name read as ct_call_names reads it, an
   unreadable name counting as any) that does not run only after it */
static int ct_method_defined_before(const NodeTable *nt, const int *parent, int count, const CtLoopAt *at, const char *meth,
                                    const CtSupers *sup) {
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    int hit = (k == NK_DefNode && ct_eq(nt_str(nt, id, "name"), meth)) ||
              (k == NK_AliasMethodNode && ct_eq(nt_str(nt, nt_ref(nt, id, "new_name"), "value"), meth)) ||
              (k == NK_CallNode && ct_call_names(nt, id, meth));
    if (hit && (id >= count || !(ct_runs_after(nt, parent, at, id) || (sup && ct_def_on_other_class(nt, parent, at, id, sup))))) return 1;   /* (a node the map has not: may run before) */
  }
  return 0;
}
/* Does an inherited hook answer at the loop's point for a class the run e made? Class's, one of the superclass or of a
   class above it, and the definers the record cannot read (`define_singleton_method(name)`, a send of one, a def a module
   may bring) that may run before the loop. Where a superclass is not known, one of any class. */
static int ct_loop_inherited_at(const NodeTable *nt, const int *parent, int count, const CtLoopAt *at, const CtEnv *e) {
  Compiler *c = at->c;
  CtSupers sup; memset(&sup, 0, sizeof sup);
  int known = 1, hit;
  for (int i = 0; i < e->ncls && known; i++) known = ct_supers_add(nt, at, e->cls[i].parent, &sup);
  hit = ct_method_defined_before(nt, parent, count, at, "inherited", known ? &sup : NULL);
  int cls = comp_core_class(c, CORE_CLASS_REOPEN);
  if (!hit && cls >= 0) hit = elab_method_at(c, cls, "inherited", 0, at->p, NULL) != ELAB_NO;
  for (int k = 0; k < (known ? sup.n : c->nclasses) && !hit; k++)
    hit = elab_method_at(c, known ? sup.cls[k] : k, "inherited", 1, at->p, NULL) != ELAB_NO;
  free(sup.cls);
  return hit;
}
static int ct_try_loop(NodeTable *nt, int **parent, int *pcount, const int *before, int i,
                       int **out, int *n, int *cap, const CtLoopAt *at) {
  int st = before[i];
  int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
  const char *meth = nt_str(nt, st, "name"), *tname = nt_str(nt, recv, "name");
  if (nt_kind(nt, st) != NK_CallNode || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode ||
      nt_ref(nt, st, "arguments") >= 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode || !meth || !tname || !is_each_or_pair(meth)) return 0;
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0, on = 0, pn = 0, kn = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  if (ps >= 0) { nt_arr(nt, ps, "optionals", &on); nt_arr(nt, ps, "posts", &pn); nt_arr(nt, ps, "keywords", &kn); }
  if (!req || rn != 2 || on || pn || kn || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 ||
      nt_ref(nt, ps, "block") >= 0 || nt_kind(nt, req[0]) != NK_RequiredParameterNode ||
      nt_kind(nt, req[1]) != NK_RequiredParameterNode) return 0;
  int body = nt_ref(nt, blk, "body");
  if (body >= 0 && nt_kind(nt, body) != NK_StatementsNode) return 0;
  /* the table: a write of it earlier in this body */
  int def = -1;
  for (int j = 0; j < i; j++)
    if (nt_kind(nt, before[j]) == NK_ConstantWriteNode && ct_eq(nt_str(nt, before[j], "name"), tname)) def = before[j];
  if (def < 0 || nt_kind(nt, nt_ref(nt, def, "value")) != NK_HashNode) return 0;
  if (st >= *pcount) return 0;   /* (a statement the walk spliced: no parent the map holds) */
  /* the modules the body's constants go in: the class's own path */
  char outer[1024];
  /* (in the walk the map holds the nodes there were when the walk's facts
     were made: the statements it has spliced since are no table's uses) */
  if (!ct_lexical_path(nt, *parent, st, outer, sizeof outer)) return 0;
  if (!ct_table_only_read(nt, *parent, *pcount, tname, st, at)) return 0;
  int hv = nt_ref(nt, def, "value"), en = 0;
  Mv *keys = NULL, *vals = NULL;
  CtEnv e; memset(&e, 0, sizeof e);
  int ok = ct_table(nt, &e, hv, &keys, &vals, &en);
  nt_arr(nt, hv, "elements", &en);
  ct_env_ran(&e, "Hash", meth);
  for (int k = 0; k < en && ok; k++) {
    ct_env_new_call(&e);
    CtVal kv, vv;
    memset(&kv, 0, sizeof kv); memset(&vv, 0, sizeof vv);
    /* a String key is the frozen literal of its bytes (a Hash literal's are,
       pragma or not); a String value is the table's element */
    kv.mv = keys[k]; vv.mv = vals[k];
    if (kv.mv.k == MV_STR) kv.mv.frozen = kv.mv.lit = 1;
    if (vv.mv.k == MV_STR) vv.mv.lit = 1;
    ok = nt_str(nt, req[0], "name") && nt_str(nt, req[1], "name") &&
         ct_env_set(&e, nt_str(nt, req[0], "name"), kv) && ct_env_set(&e, nt_str(nt, req[1], "name"), vv) &&
         ct_exec(nt, &e, body);
  }
  /* The loop runs in the walk, at its point (#10791): a class it makes
     takes its name after the walk, as a header's does (elab_prov_apply). */
  /* nothing may make what ran answer otherwise: anywhere in the program,
     before the walk; at the loop's point, in it */
  if (ok) ok = !ct_loop_core_changed_at(at, e.ran, e.nran);
  int sets = 0, ivs = 0;
  for (int f = 0; f < e.nfx; f++) { sets |= e.fx[f].k == CT_FX_CONST_SET; ivs |= e.fx[f].k == CT_FX_IVAR_SET; }
  /* CRuby calls inherited while the class has no name: none may answer
     it at the loop's point (one of a superclass, or Class's) */
  if (ok && e.ncls) ok = !ct_loop_inherited_at(nt, *parent, *pcount, at, &e);
  /* (the frame's own const_set and const_added at the point: a call on
     self reaches them, whatever another class defines) */
  if (ok && sets)
    ok = elab_method_at(at->c, at->cls, "const_set", 1, at->p, NULL) == ELAB_NO &&
         elab_method_at(at->c, at->cls, "const_added", 1, at->p, NULL) == ELAB_NO;
  if (ok && ivs) ok = elab_method_at(at->c, at->cls, "instance_variable_set", 1, at->p, NULL) == ELAB_NO;
  /* a class the loop names where the constant already holds a value: CRuby
     replaces the constant (with a warning), where a class header would
     reopen the class it holds */
  for (int f = 0; ok && f < e.nfx; f++)
    if (e.fx[f].k == CT_FX_CONST_SET && e.fx[f].val.k == CT_CLASS &&
        elab_const_own_at(at->c, at->cls, e.fx[f].name, at->p, NULL) != ELAB_NO) ok = 0;
  if (ok) ok = ct_effects_writable(nt, *parent, *pcount, &e, outer, st, at);
  if (ok) {
    int base = nt->count;
    ct_effects_write(nt, &e, out, n, cap);
    ct_push(out, n, cap, nt_clone_subtree(nt, recv));   /* Hash#each answers its receiver */
    /* the statements stand where the loop stood: its file and line */
    long long line = nt_int(nt, st, "node_line", -1), file = nt_int(nt, st, "node_file", -1), col = nt_int(nt, st, "node_col", -1);
    for (int id = base; id < nt->count && line >= 0; id++) {
      nt_node_set_int(nt, id, "node_line", line);
      if (file >= 0) nt_node_set_int(nt, id, "node_file", file);
      if (col >= 0) nt_node_set_int(nt, id, "node_col", col);
    }
    /* the loop leaves the program: no pass that walks the table by id may
       read its block's locals or Symbols as the program's */
    nt_subtree_blank(nt, st);
  }
  ct_env_free(&e);
  free(keys); free(vals);
  return ok;
}


/* ---- class-body macros, a form of the walk (#9898) ----

   A class body often calls a class method of its own or of a superclass
   that defines methods for it:

     class Base
       def self.prop(n) = define_method("get_#{n}") { n.to_s }
     end
     class Foo < Base
       prop :a
     end

   The registration's walk runs the call when it reaches it: the
   compile-time evaluator runs the macro's body in macro mode, with Foo as
   self and the call's literal arguments as its parameters, and each
   define_method it runs becomes a `define_method(:get_a) { ... }` in the
   call's place, its block the macro's with each read of the macro's frame
   written as the value the frame holds when the macro returns (what the
   block sees whenever it runs). The statements go through the host
   (host_splice), and the walk registers them next, as if written there.

   The record answers the questions, at the call's point: the macro is the
   method a call of its name on the class finds there (elab_method_at), a
   def that always ran, whose parameters the call's values fill as CRuby
   fills them (ct_bind_params: required, optional, `*rest`, keywords, a
   `**kwargs` Hash of the keywords left over, a `&block` of nil where the
   call passes no block, or the call's block literal, which only a `&`
   argument of a statement left as written reads, ct_bind_read); the class is the
   program's, its body is directly the call's statement list, its
   visibility public (a macro's define_method makes a public method), and
   nothing the record can't follow ran in it (elab_opaque_before); no
   method_added hook is defined; Module's define_method, name, to_s and
   inspect are what self's calls of them reach (ct_macro_core); and no fold
   answered a method_defined? query of one of the macro's names before the
   walk (def_asked). The program changes none of the core methods the macro
   ran, and no macro has defined a method of that name (ct_core_method_changed,
   asked once per walk of each). A text's line argument that adds or subtracts
   is Integer's, which the record must show unchanged at the call's point
   (sce_graft). No effect of the run gives self's singleton class a method of
   a name a later call on self was taken to reach the record's answer for
   (ct_relied_redefined). The block must not write the macro's
   locals, yield to its block, ask block_given? or read its binding; it
   reads a constant or class variable only when the macro is defined in the
   same body as the call (both are lexical); a String of the frame only for
   its bytes, or frozen where the block answers it; an Array or a Hash of
   the frame (a parameter's, `**kwargs`) as a local the call's statements
   write once (ct_promote). A statement the run does not follow (a write
   of self's instance variable, `@defaults[name] = v`, a call on another
   receiver) stands where the call stood, as written, and the run knows
   none of the instance variables it names after it. Anything else leaves
   the call as written. */

/* What the walk's macros asked of the whole program, once per walk: the
   parent map of the nodes [0, count) and the core methods asked about; and
   the methods the walk's macros have defined since, which that map does
   not hold */
/* self's instance variables a class body's statements leave (#10788):
   each name's value (known 0: not known); one not listed is unset, or not
   known when open. held: a block that is kept may write it (CT_HELD_WRITE),
   or change the object it holds (CT_HELD_OBJ), at any time after. shared:
   a macro's run wrote it, whose object another one may hold too */
enum { CT_HELD_WRITE = 1, CT_HELD_OBJ = 2 };
typedef struct { char *name; Mv v; unsigned char known, held, shared; } CtIv;
/* held: code that is kept may write any of them at any time after. lent: a
   local, a constant or an object may hold what one of them did (`x = @other`),
   which a later statement can run a method on */
typedef struct { CtIv *iv; int n, cap; unsigned char open, held, lent; } CtIvs;

struct CtMacroFacts {
  int *parent, count;
  CtRan *ran;
  unsigned char *changed;
  int n, cap;
  ElabMade made;
  /* the core classes a macro's checks name (ct_macro_core_class): the nodes read so far, and what they say of each:
     1 the program binds another constant of the name, 2 it may give the class a === of its own */
  struct { const char *name; int seen, says; } *core; int ncore;
  signed char texts;   /* ct_may_write_text's answer: 1 no, 2 yes, 0 until asked */
  int met_alias;   /* the first try of the call at hand came to an alias of a macro */
  /* a macro call left as written whose run the evaluator followed, and
     the instance variables of self it writes when it runs */
  int *scall; CtIvs *sw; int nscall, cscall;
  /* the state before the last call followed (ct_class_state): class,
     statement list, the call's index there */
  int c_cls, c_list, c_j; unsigned char c_ok; CtIvs c_st;
  /* and the state before the statement of a class body that held the last
     call followed there: the body's place among the class's (b_open), the
     statement's in it (b_at) and the statement (-1: none) */
  int b_cls, b_open, b_at, b_stmt; CtIvs b_st;
  /* the class whose state is followed, and the point it is followed to:
     a call on another receiver reaches its instance variables through a
     method of its singleton the record holds there */
  int s_cls; LoadPoint s_p;
  /* the constant nodes by leaf name, for the table loops the walk runs
     (ct_const_idx), made when the first loop asks */
  CtConstIdx *cidx;
  /* the names code of the program's calls on another receiver, those it
     spells anywhere, as a method it defines is, and those that are both
     (ct_ivs_far); far_cls: the last class one of them reaches, + 1 */
  SpStrSet fars, spelled; const char **both; int nboth, cboth, far_count, far_cls; unsigned char far;
  /* the instance variables the last statements asked about may touch
     (ct_macro_touches): each by its node, until the next edit */
  struct CtTouch *touch; int ntouch, ctouch;
  struct CtTab *tab;   /* what each method of the program touches (CtTab) */
};
typedef struct CtTouch { int stmt, cls, n, cap, any; const char **iv; unsigned char *wr; } CtTouch;

/* The nodes [0, count) of the walk's map that write, target, read or
   define a constant (a class or module header) or call const_set, by leaf
   name: a hash of the names, each with its node ids; the const_set calls
   of a name the scan can't spell kept apart, and so the sends of a name it
   can't spell that the load record reads as running only the program's
   methods (elab_send_names_nothing) and that passes an argument on:
   through the run-time send's const_get such a send hands out any
   constant's object (`send(n)` alone cannot: const_get takes a name, but
   for one the program defines), and
   with them the const_get calls whose answer may be changed or handed on
   (sce_const_get_kept), of a computed name or of one spelled
   (ct_hand_misses). */
struct CtConstIdx {
  const char **name; int **ids; int *nid, *cid; int cap, used;
  int *unsp; int nunsp, cunsp;
  int *hand; int nhand, chand;
  int own_get;   /* the program defines a const_get: it may take no name, and answer any constant's object */
};
static unsigned ct_idx_hash(const char *s) { return sp_strhash(s); }
static int ct_idx_slot(CtConstIdx *x, const char *leaf, int add) {
  unsigned m = (unsigned)x->cap - 1;
  for (unsigned i = ct_idx_hash(leaf) & m;; i = (i + 1) & m) {
    if (!x->name[i]) { if (!add) return -1; x->name[i] = leaf; x->used++; return (int)i; }
    if (sp_streq(x->name[i], leaf)) return (int)i;
  }
}
static void ct_idx_push(int **v, int *n, int *cap, int id) {
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 4; *v = sp_xrealloc(*v,
                                                                 sizeof **v * (size_t)*cap); }
  (*v)[(*n)++] = id;
}
static CtConstIdx *ct_const_idx(const NodeTable *nt, int count) {
  CtConstIdx *x = sp_xcalloc(1, sizeof *x);
  const int *par = NULL;   /* the whole table's map, pinned at the first const_get */
  x->own_get = sce_const_get_defined(nt);
  x->cap = 64;
  while (x->cap < count / 2) x->cap *= 2;
  x->name = sp_xcalloc((size_t)x->cap, sizeof *x->name); x->ids = sp_xcalloc((size_t)x->cap, sizeof *x->ids);
  x->nid = sp_xcalloc((size_t)x->cap, sizeof *x->nid); x->cid = sp_xcalloc((size_t)x->cap, sizeof *x->cid);
  for (int id = 0; id < count; id++) {
    const char *leaf = NULL;
    switch (nt_kind(nt, id)) {
    case NK_ClassNode: case NK_ModuleNode: leaf = nt_str(nt, nt_ref(nt, id, "constant_path"), "name"); break;
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
    case NK_ConstantReadNode: case NK_ConstantPathNode:
      leaf = nt_str(nt, id, "name"); break;
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode:
      leaf = nt_str(nt, nt_ref(nt, id, "target"), "name"); break;
    case NK_CallNode: {
      const char *cn = nt_str(nt, id, "name");
      if (cn && is_send_family(cn) && elab_send_names_nothing(nt, id)) {
        int ac = 0, used = 0;
        nt_call_args(nt, id, &ac);
        call_sent_name(nt, id, &used);
        if (ac > used || x->own_get) ct_idx_push(&x->hand, &x->nhand, &x->chand, id);
        continue;
      }
      int cu = 0, cac;
      if (cn && ct_eq(call_sent_name(nt, id, &cu), "const_get")) {
        nt_call_args(nt, id, &cac);
        if (cac > cu || x->own_get) {
          if (!par) par = nt_parents_pin(nt);
          if (x->own_get || sce_const_get_kept(nt, par, id)) ct_idx_push(&x->hand, &x->nhand, &x->chand, id);
          continue;
        }
      }
      if (!cn || !is_const_set_name(cn)) break;
      int an; const int *av = nt_call_args(nt, id, &an);
      leaf = an ? an_literal_name(nt, av[0]) : NULL;
      if (!leaf) { ct_idx_push(&x->unsp, &x->nunsp, &x->cunsp, id); continue; }
      break;
    }
    default: break;
    }
    if (!leaf) continue;
    if (x->used * 2 >= x->cap) {   /* grow: rehash the names */
      CtConstIdx y = *x;
      x->cap *= 2; x->used = 0;
      x->name = sp_xcalloc((size_t)x->cap, sizeof *x->name); x->ids = sp_xcalloc((size_t)x->cap, sizeof *x->ids);
      x->nid = sp_xcalloc((size_t)x->cap, sizeof *x->nid); x->cid = sp_xcalloc((size_t)x->cap, sizeof *x->cid);
      for (int i = 0; i < y.cap; i++) if (y.name[i]) {
        int k = ct_idx_slot(x, y.name[i], 1);
        x->ids[k] = y.ids[i]; x->nid[k] = y.nid[i]; x->cid[k] = y.cid[i];
      }
      free(y.name); free(y.ids); free(y.nid); free(y.cid);
    }
    int k = ct_idx_slot(x, leaf, 1);
    ct_idx_push(&x->ids[k], &x->nid[k], &x->cid[k], id);
  }
  if (par) nt_parents_unpin(nt);
  return x;
}
static const int *ct_const_idx_ids(CtConstIdx *x, const char *leaf, int *n) {
  int k = leaf ? ct_idx_slot(x, leaf, 0) : -1;
  *n = k >= 0 ? x->nid[k] : 0;
  return k >= 0 ? x->ids[k] : NULL;
}
static const int *ct_const_idx_unspelled(CtConstIdx *x, int *n) { *n = x->nunsp; return x->unsp; }
static const int *ct_const_idx_hands(CtConstIdx *x, int *n) { *n = x->nhand; return x->hand; }
/* Is hand `id` a const_get that spells the name of another constant than
   the one of leaf `name` (`send(:const_get, :OTHER)`, "A::OTHER")? One
   the program defines may answer any constant's object for any name. */
static int ct_hand_misses(const NodeTable *nt, const CtConstIdx *x, int id, const char *name) {
  int used = 0, ac = 0;
  if (x->own_get || !ct_eq(call_sent_name(nt, id, &used), "const_get")) return 0;
  const int *av = nt_call_args(nt, id, &ac);
  const char *w = ac > used ? an_literal_name(nt, av[used]) : NULL;
  return w && !ct_eq(ct_leaf(w), name);
}
static void ct_const_idx_free(CtConstIdx *x) {
  if (!x) return;
  for (int i = 0; i < x->cap; i++) free(x->ids[i]);
  free(x->name); free(x->ids); free(x->nid); free(x->cid); free(x->unsp); free(x->hand); free(x);
}

static void ct_ivs_free(CtIvs *s) {
  for (int i = 0; i < s->n; i++) free(s->iv[i].name);
  free(s->iv);
  memset(s, 0, sizeof *s);
}

static void ct_tab_free(struct CtTab *t);
void ct_macro_facts_free(struct CtMacroFacts *f) {
  if (!f) return;
  for (int i = 0; i < f->nscall; i++) ct_ivs_free(&f->sw[i]);
  free(f->scall); free(f->sw);
  ct_ivs_free(&f->c_st); ct_ivs_free(&f->b_st);
  for (int i = 0; i < f->n; i++) { free((char *)f->ran[i].cls); free((char *)f->ran[i].meth); }
  elab_made_free(&f->made);
  ct_const_idx_free(f->cidx); ct_tab_free(f->tab);
  sp_strset_free_owned(&f->fars); sp_strset_free_owned(&f->spelled); for (int i = 0; i < f->nboth; i++) free((char *)f->both[i]);
  free(f->both);
  for (int i = 0; i < f->ntouch; i++) { free(f->touch[i].iv); free(f->touch[i].wr); }
  free(f->touch);
  free(f->ran); free(f->changed); free(f->parent);
  for (int i = 0; i < f->ncore; i++) free((char *)f->core[i].name);
  free(f->core); free(f);
}

/* put name nm in set s, one of f's two, and among both where the other has it */
static void ct_far_add(struct CtMacroFacts *f, SpStrSet *s, const char *nm) {
  if (!nm || !sp_strset_add_copy(s, nm, 64) || !sp_strset_has(s == &f->fars ? &f->spelled : &f->fars, nm)) return;
  SP_VEC_ENSURE(f->both, f->cboth, f->nboth + 1, 16);
  f->both[f->nboth++] = sp_xstrdup(nm);
}
/* does the program change one of the core methods `ran[0..n)`, each
   answer kept for the rest of the walk? A method of that name a macro
   defined since the map was made counts as a change */
static struct CtMacroFacts *ct_macro_facts(Compiler *c, HostStep *h) {
  struct CtMacroFacts *f = h->ct;
  if (!f) {
    f = h->ct = sp_xcalloc(1, sizeof *f);
    if (!f || !(f->parent = an_parent_map(c->nt))) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    f->count = c->nt->count;
    f->b_stmt = -1;
  }
  return f;
}

/* See analyze_internal.h. */
int ct_macro_made(const HostStep *h, const char *name) {
  return h && h->ct && elab_made_has(&h->ct->made, name);
}
static int ct_ran_changed(Compiler *c, struct CtMacroFacts *f, const CtRan *ran, int n) {
  for (int i = 0; i < n; i++) {
    if (elab_made_has(&f->made, ran[i].meth)) return 1;
    int k = 0;
    while (k < f->n && !(sp_streq(f->ran[k].cls, ran[i].cls) && sp_streq(f->ran[k].meth, ran[i].meth))) k++;
    if (k == f->n) {
      if (f->n == f->cap) {
        f->cap = f->cap ? f->cap * 2 : 8;
        f->ran = sp_xrealloc(f->ran, sizeof *f->ran * (size_t)f->cap);
        f->changed = sp_xrealloc(f->changed, (size_t)f->cap);
      }
      f->ran[k].cls = sp_xstrdup(ran[i].cls);
      f->ran[k].meth = sp_xstrdup(ran[i].meth);
      f->changed[k] = (unsigned char)ct_core_method_changed(c->nt, f->parent, f->count, &ran[i], 1);
      f->n++;
    }
    if (f->changed[k]) return 1;
  }
  return 0;
}
static int ct_macro_core_changed(Compiler *c, HostStep *h, const CtRan *ran, int n) {
  return ct_ran_changed(c, ct_macro_facts(c, h), ran, n);
}

/* the frame the macro runs in: self is class cls at point p */
typedef struct { Compiler *c; int cls; LoadPoint p; HostStep *h; int cdepth, more, past, call, by_alias; } CtMacroHost;   /* past: a call the record does not follow ran in the class ahead (elab_opaque_before_bar_state); by_alias: the run reached a macro by an alias, which only the second try follows */
static struct CtMacroFacts *ct_macro_facts(Compiler *c, HostStep *h);
static CtConstIdx *ct_const_idx(const NodeTable *nt, int count);
static int ct_runs_after(const NodeTable *nt, const int *parent, const CtLoopAt *at, int id);
static int ct_macro_sends_computed(void *host, int stmt) {
  return elab_stmt_sends_computed(((CtMacroHost *)host)->c, stmt);
}
/* ---- what the program's methods touch, for ct_macro_touches ----
   Made once for the program: each name with the defs, the aliases and the
   accessors that answer it, and for each piece of code run by a name or
   kept (a root: a def, a lambda, a block a method may keep) the names it
   calls and the instance variables it names (CtSum). A macro call follows
   names through the table. What an expansion adds is put in, and a root an
   edit falls in is read again (ct_tab_update); an edit that changes more
   than the code of a root has the table made again. */
/* self is the class whose body the macro runs in: never, always, or where
   that class is under the constant cn */
typedef struct { enum { CT_OWN_NO, CT_OWN_YES, CT_OWN_IF } k; const char *cn; } CtOwn;
/* nm: name << 2 | CT_CALL_*. OWN: self may be the class there, so its method
   is; IFDEF: a name held as a value, which counts where a def has it. wr:
   CT_IV_* */
enum { CT_CALL_OWN = 1, CT_CALL_IFDEF = 2, CT_IV_WRITE = 1, CT_IV_SPELLED = 2 };
typedef struct { int *nm, n, cap; const char **iv; unsigned char *wr; int niv, civ; unsigned char done, any, every, runs; } CtSum;
/* kept: may run at any call. sum: with self another object, and the class */
typedef struct { int node, name; unsigned char kept; CtOwn own; CtSum sum[2]; } CtRoot;
typedef struct { int *v, n, cap; } CtIds;
/* alias: the names it stands for, -1 for a computed one; attr: of tab->attr */
typedef struct { const char *nm; CtIds def, alias, attr; const BopCallback *cb; int ncb; } CtName;
typedef struct { const char *iv; CtOwn own; } CtAttr;
typedef struct { int cls, open; const char **above; int n, cap; } CtChain;
typedef struct { const char *cn; int yes; } CtExt;
struct CtTab {
  NodeTable *nt; unsigned long edits; int count;   /* the table it was made for, and up to where */
  CtName *nm; int nnm, cnm, *slot, cslot;
  CtRoot *root; int nroot, croot;
  CtIds kept, any_alias;          /* any_alias: the old names of an alias_method whose new one is computed */
  CtAttr *attr; int nattr, cattr;
  CtChain *chain; int nchain, cchain;
  CtExt *ext; int next, cext;     /* ct_touch_extended's answers */
  unsigned char *cat; int *root_of, ccat;   /* per node: CT_CAT_*, and its root + 1 */
  char **made; int nmade, cmade;  /* the spellings no node has */
  int rebinds, lazy;              /* rebinds: a block or a proc is run with another self. lazy: an iteration's block is kept too */
  unsigned char *seen; int cseen;
};
enum { CT_CAT_DEF = 1, CT_CAT_ROOT = 2, CT_CAT_ATTR = 4, CT_CAT_ALIAS = 8, CT_CAT_MIX = 16, CT_CAT_REBIND = 32, CT_CAT_HEAD = 64, CT_CAT_LAZY = 128 };
static void ct_ids_add(CtIds *x, int v) { SP_VEC_ENSURE(x->v, x->cap, x->n + 1, 4); x->v[x->n++] = v; }
/* the name's entry, made where the table has none */
static int ct_tab_name(struct CtTab *t, const char *nm) {
  if (2 * (t->nnm + 1) > t->cslot) {
    t->cslot = t->cslot ? t->cslot * 2 : 256;
    t->slot = sp_xrealloc(t->slot, sizeof *t->slot * (size_t)t->cslot);
    memset(t->slot, 0, sizeof *t->slot * (size_t)t->cslot);
    for (int i = 0; i < t->nnm; i++) {
      unsigned h = sp_strhash(t->nm[i].nm) & (unsigned)(t->cslot - 1);
      while (t->slot[h]) h = (h + 1) & (unsigned)(t->cslot - 1);
      t->slot[h] = i + 1;
    }
  }
  unsigned h = sp_strhash(nm) & (unsigned)(t->cslot - 1);
  for (; t->slot[h]; h = (h + 1) & (unsigned)(t->cslot - 1)) if (sp_streq(t->nm[t->slot[h] - 1].nm, nm)) return t->slot[h] - 1;
  SP_VEC_ENSURE(t->nm, t->cnm, t->nnm + 1, 128);
  CtName *x = &t->nm[t->nnm];
  memset(x, 0, sizeof *x);
  x->nm = nm; x->ncb = bop_name_callbacks(nm, &x->cb);
  t->slot[h] = ++t->nnm;
  return t->nnm - 1;
}
static const char *ct_tab_spell(struct CtTab *t, const char *pre, const char *nm, const char *post) {
  size_t a = strlen(pre), b = strlen(nm), c = strlen(post);
  char *p = sp_xmalloc(a + b + c + 1);
  memcpy(p, pre, a); memcpy(p + a, nm, b); memcpy(p + a + b, post, c + 1);
  SP_VEC_ENSURE(t->made, t->cmade, t->nmade + 1, 16);
  return t->made[t->nmade++] = p;
}
static int ct_tab_defined(struct CtTab *t, const char *nm) {
  int i = nm ? ct_tab_name(t, nm) : -1;   /* (first: it may move t->nm) */
  return i >= 0 && t->nm[i].def.n > 0;
}
static void ct_sum_free(CtSum *s) { free(s->nm); free(s->iv); free(s->wr); memset(s, 0, sizeof *s); }
static void ct_tab_free(struct CtTab *t) {
  if (!t) return;
  nt_watch_stop(t->nt);
  for (int i = 0; i < t->nnm; i++) { free(t->nm[i].def.v); free(t->nm[i].alias.v); free(t->nm[i].attr.v); }
  for (int i = 0; i < t->nroot; i++) { ct_sum_free(&t->root[i].sum[0]); ct_sum_free(&t->root[i].sum[1]); }
  for (int i = 0; i < t->nchain; i++) free(t->chain[i].above);
  for (int i = 0; i < t->nmade; i++) free(t->made[i]);
  free(t->nm); free(t->slot); free(t->root); free(t->kept.v); free(t->any_alias.v); free(t->attr); free(t->chain); free(t->ext);
  free(t->cat); free(t->root_of); free(t->made); free(t->seen); free(t);
}
/* The walk that reads one piece of code into s. kept: in a block a method
   may keep or run with another self. */
typedef struct { Compiler *c; struct CtMacroFacts *f; struct CtTab *t; CtSum *s; int kept; } CtTouchWalk;
static void ct_touch_code(CtTouchWalk *w, int id, int own, int top, const char *in);
static void ct_touch_iv(CtTouchWalk *w, const char *iv, int wr) {
  CtSum *s = w->s;
  if (!iv) { s->any = 1; return; }
  for (int i = 0; i < s->niv; i++)
    if (((s->wr[i] ^ wr) & CT_IV_SPELLED) == 0 && sp_streq(s->iv[i], iv)) { s->wr[i] |= (unsigned char)wr; return; }
  if (s->niv == s->civ) {
    s->civ = s->civ ? s->civ * 2 : 4;
    s->iv = sp_xrealloc(s->iv, sizeof *s->iv * (size_t)s->civ); s->wr = sp_xrealloc(s->wr, (size_t)s->civ);
  }
  s->iv[s->niv] = iv; s->wr[s->niv++] = (unsigned char)wr;
}
/* ...the one an accessor or a setter named nm spells: where a node has it */
static void ct_touch_spelled(CtTouchWalk *w, const char *nm, int wr) {
  ct_touch_iv(w, ct_tab_spell(w->t, "@", nm, ""), CT_IV_SPELLED | (wr ? CT_IV_WRITE : 0));
}
/* the table's own text of p, NULL where no node has it */
static const char *ct_interned(const NodeTable *nt, const char *p) {
  SpSymId y = nt_sym_lookup(nt, p, strlen(p));
  return y == SP_SYM_NONE ? NULL : nt_sym_cstr(nt, y);
}
static void ct_touch_call(CtTouchWalk *w, const char *nm, int how) {
  if (!nm) return;
  CtSum *s = w->s;
  int v = ct_tab_name(w->t, nm) << 2 | how;
  for (int i = 0; i < s->n; i++) if (s->nm[i] == v) return;
  SP_VEC_ENSURE(s->nm, s->cap, s->n + 1, 8);
  s->nm[s->n++] = v;
}
static void ct_touch_self_name(CtTouchWalk *w, const char *nm, int own) { ct_touch_call(w, nm, own ? CT_CALL_OWN : 0); }
static void ct_touch_name(CtTouchWalk *w, const char *nm) { ct_touch_call(w, nm, CT_CALL_OWN); }
static void ct_chain_add(CtChain *h, const char *cn) {
  if (!cn) { h->open = 1; return; }
  SP_VEC_ENSURE(h->above, h->cap, h->n + 1, 8);
  h->above[h->n++] = cn;
}
/* Does the program give the constant name cn to a value other than by a
   header (`K = Base`)? */
static int ct_touch_assigned(CtTouchWalk *w, const char *cn) {
  int n = 0;
  if (!w->f->cidx) w->f->cidx = ct_const_idx(w->c->nt, w->f->count);
  const int *v = ct_const_idx_ids(w->f->cidx, cn, &n);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(w->c->nt, v[i]);
    if (!nt_is_class_or_mod_kind(k) && !nt_is_const_ref_kind(k)) return 1;
  }
  return 0;
}
/* Are a and b one constant's last name, but for the suffix of a renamed one
   (Base_qcp1)? */
static int ct_touch_same(const char *a, const char *b) {
  const char *x = strstr(a, "_qcp"), *y = strstr(b, "_qcp");
  size_t n = x ? (size_t)(x - a) : strlen(a), m = y ? (size_t)(y - b) : strlen(b);
  return n == m && strncmp(a, b, n) == 0;
}
/* The last names of class cls and of those above it, by the superclasses the
   headers name: the class table has no parents yet. open: one is not known */
static const CtChain *ct_touch_chain(CtTouchWalk *w, int cls) {
  struct CtTab *t = w->t;
  const NodeTable *nt = w->c->nt;
  for (int i = 0; i < t->nchain; i++) if (t->chain[i].cls == cls) return &t->chain[i];
  SP_VEC_ENSURE(t->chain, t->cchain, t->nchain + 1, 8);
  CtChain *c = &t->chain[t->nchain++];
  memset(c, 0, sizeof *c);
  c->cls = cls;
  const char *full = class_ruby_name(w->c, cls);
  int nh = 0;
  const int *h = nt_nodes_of_kind(nt, NK_ClassNode, &nh);
  ct_chain_add(c, full ? ct_leaf(full) : NULL);
  for (int k = 0; k < c->n && !c->open; k++) {
    if (ct_touch_assigned(w, c->above[k])) { c->open = 1; return c; }   /* (Base = Class.new(Top)) */
    for (int i = 0; i < nh; i++) {
      const char *hn = nt_str(nt, nt_ref(nt, h[i], "constant_path"), "name");
      int sup = nt_ref(nt, h[i], "superclass");
      if (sup < 0 || !hn || !ct_touch_same(hn, c->above[k])) continue;
      if (nt_kind(nt, sup) == NK_CallNode) sup = nt_ref(nt, sup, "receiver");   /* (Struct.new(:a), Data.define) */
      const char *sn = sup >= 0 && nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_str(nt, sup, "name") : NULL;
      int had = 0;
      for (int j = 0; j < c->n && sn; j++) had |= sp_streq(c->above[j], sn);
      if (!had) ct_chain_add(c, sn);
    }
  }
  ct_chain_add(c, "Object"); ct_chain_add(c, "BasicObject");
  return c;
}
static CtOwn ct_own(int yes) { return (CtOwn){ yes ? CT_OWN_YES : CT_OWN_NO, NULL }; }
/* self in a class or module body whose constant's last name is cn, or in its
   singleton methods: the class, where that is it or one above it */
static CtOwn ct_touch_above(CtTouchWalk *w, const char *cn) {
  return !cn || ct_touch_assigned(w, cn) ? ct_own(1) : (CtOwn){ CT_OWN_IF, cn };
}
static int ct_own_in(CtOwn o, const CtChain *h) {
  if (o.k != CT_OWN_IF || h->open) return o.k != CT_OWN_NO;
  for (int i = 0; i < h->n; i++) if (ct_touch_same(h->above[i], o.cn)) return 1;
  return 0;
}
/* The name a call sends, NULL for a computed one; *used: the arguments
   before those of the method sent */
static const char *ct_touch_sent(const NodeTable *nt, int id, int *used) {
  const char *nm = nt_str(nt, id, "name"), *sent = call_sent_name(nt, id, used);
  return sent ? sent : is_send_family(nm) ? NULL : nm;
}
/* the calls that may give a module's methods to a class (from "send" on: by the name sent) */
static const char *const ct_touch_by[] = { "extend", "include", "prepend", "extend_object", "append_features", "prepend_features", "send", "public_send", "__send__", "try" };
/* May a class run the instance methods of the module whose last name is cn:
   does the program extend something with it, or mix it into a singleton class
   or into a module of which that holds? */
static int ct_touch_extends(CtTouchWalk *w, const char *cn, int depth) {
  const NodeTable *nt = w->c->nt;
  if (!cn || depth > 8 || sp_streq(cn, "Kernel") || ct_touch_assigned(w, cn)) return 1;
  if (an_calls_named_first(w->c, "bind") >= 0 || an_calls_named_first(w->c, "bind_call") >= 0) return 1;
  for (size_t b = 0; b < sizeof ct_touch_by / sizeof *ct_touch_by; b++)
    for (int j = an_calls_named_first(w->c, ct_touch_by[b]); j >= 0; j = an_calls_named_next(j)) {
      int used = 0, an = 0;
      const char *sent = ct_touch_sent(nt, j, &used);
      const int *av = nt_call_args(nt, j, &an);
      int mixes = sent && (sp_streq(sent, "include") || sp_streq(sent, "prepend"));
      if (sent && !mixes && !sp_streq(sent, "extend") && b >= 6) {
        if (!sp_streq(sent, "extend_object") && !sp_streq(sent, "append_features") && !sp_streq(sent, "prepend_features")) continue;
      }
      int rcv = nt_ref(nt, j, "receiver"), hit = 0;
      if (sent && !mixes && !sp_streq(sent, "extend")) { if (rcv < 0 || !nt_is_const_ref_kind(nt_kind(nt, rcv)) || sp_streq(nt_str(nt, rcv, "name"), cn)) return 1; continue; }
      for (int i = used; i < an && !hit; i++) {
        NodeKind k = nt_kind(nt, av[i]);
        if (nt_is_const_ref_kind(k)) { const char *n = nt_str(nt, av[i], "name"); hit = !n || sp_streq(n, cn) || ct_touch_assigned(w, n); }
        else if (k == NK_SelfNode) hit = rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode;   /* (extend self: the module itself) */
        else hit = sent != NULL || (k != NK_SymbolNode && k != NK_StringNode && k != NK_IntegerNode);
      }
      if (!hit) continue;
      if (!mixes || rcv >= 0) return 1;
      /* include M in a body: a module's own reach, a class's instances */
      int x = j < w->f->count ? w->f->parent[j] : -1;
      if (j >= w->f->count) return 1;
      while (x >= 0 && x < w->f->count && !nt_is_class_or_mod_kind(nt_kind(nt, x)) && nt_kind(nt, x) != NK_SingletonClassNode && nt_kind(nt, x) != NK_DefNode && nt_kind(nt, x) != NK_BlockNode) x = w->f->parent[x];
      if (x < 0 || x >= w->f->count || !nt_is_class_or_mod_kind(nt_kind(nt, x))) return 1;
      const char *in = nt_str(nt, nt_ref(nt, x, "constant_path"), "name");
      if (nt_kind(nt, x) == NK_ModuleNode) { if (!sp_streq(in, cn) && ct_touch_extends(w, in, depth + 1)) return 1; }
      else if (!in || sp_streq(in, "Object") || sp_streq(in, "BasicObject") || sp_streq(in, "Module") || sp_streq(in, "Class")) return 1;
    }
  return 0;
}
static int ct_touch_extended(CtTouchWalk *w, const char *cn) {
  struct CtTab *t = w->t;
  if (!cn) return 1;
  for (int i = 0; i < t->next; i++) if (sp_streq(t->ext[i].cn, cn)) return t->ext[i].yes;
  int yes = ct_touch_extends(w, cn, 0);
  SP_VEC_ENSURE(t->ext, t->cext, t->next + 1, 8);
  t->ext[t->next++] = (CtExt){ cn, yes };
  return yes;
}
/* Does the call at id hand a block or a proc to one that runs it with
   another self, or makes it a method (`define_method(:flip, &FLIP)`)? */
static int ct_touch_rebinds(const NodeTable *nt, int id) {
  int used = 0, an = 0, b = nt_ref(nt, id, "block"), given = b >= 0 && nt_kind(nt, b) != NK_BlockNode;
  const char *sent = ct_touch_sent(nt, id, &used);
  if (!sent) return given;
  int defs = is_define_method_name(sent) || sp_streq(sent, "define_singleton_method");
  if (!defs && !is_eval_exec_family(sent)) return 0;
  nt_call_args(nt, id, &an);
  return given || (defs && an - used > 1);
}
/* May self be the class the macro runs in, in the def or block at id? Not in
   an instance method of a class, which an instance runs (a module's, or a
   top-level one, a class may), nor in a class's or a module's own body and
   singleton methods where the class is not under it */
static CtOwn ct_touch_own_as(CtTouchWalk *w, int id, int inst) {   /* inst: passed a def on no receiver */
  const NodeTable *nt = w->c->nt;
  for (int x = id; x >= 0; x = x < w->f->count ? w->f->parent[x] : -1) {
    if (x >= w->f->count) return ct_own(1);
    NodeKind k = nt_kind(nt, x);
    if (k == NK_DefNode) {
      int r = nt_ref(nt, x, "receiver");
      if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) return nt_is_const_ref_kind(nt_kind(nt, r)) ? ct_touch_above(w, nt_str(nt, r, "name")) : ct_own(1);
      inst = r < 0;
    }
    else if (k == NK_SingletonClassNode) {
      if (nt_kind(nt, nt_ref(nt, x, "expression")) != NK_SelfNode) return ct_own(1);
      inst = 0;
    }
    else if (k == NK_BlockNode && x != id) {
      int q = x < w->f->count ? w->f->parent[x] : -1;
      const char *bn = q >= 0 && nt_kind(nt, q) == NK_CallNode ? nt_str(nt, q, "name") : NULL;
      if (!bn || is_self_rebinding_call(bn) || sp_streq(bn, "new")) return ct_own(1);
      if (is_define_method_name(bn)) inst = 1;
    }
    else if (nt_is_class_or_mod_kind(k)) {
      const char *cn = nt_str(nt, nt_ref(nt, x, "constant_path"), "name");
      if (!inst) return ct_touch_above(w, cn);
      if (k == NK_ModuleNode) return ct_own(ct_touch_extended(w, cn));
      return ct_own(!cn || sp_streq(cn, "Class") || sp_streq(cn, "Module") || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || ct_touch_assigned(w, cn));
    }
  }
  return ct_own(inst || w->t->rebinds);   /* (main's own code: a top-level def is every object's) */
}
static CtOwn ct_touch_own(CtTouchWalk *w, int id) { return ct_touch_own_as(w, id, 0); }
/* ...in the block of the define_method call at id: one in a method (a macro)
   makes an instance's, one in a module's body a method the class may have.
   One of a singleton class (`Base.singleton_class.define_method`) makes a
   method of the class itself */
static CtOwn ct_touch_made(CtTouchWalk *w, int id) {
  const NodeTable *nt = w->c->nt;
  int sc = nt_ref(nt, id, "receiver");
  if (sc >= 0 && nt_kind(nt, sc) == NK_CallNode && sp_streq(nt_str(nt, sc, "name"), "singleton_class")) {
    int of = nt_ref(nt, sc, "receiver");
    if (of < 0 || nt_kind(nt, of) == NK_SelfNode) return ct_touch_own(w, id);
    return nt_is_const_ref_kind(nt_kind(nt, of)) ? ct_touch_above(w, nt_str(nt, of, "name")) : ct_own(1);
  }
  for (int x = id; x >= 0 && x < w->f->count; x = w->f->parent[x]) if (nt_kind(nt, x) == NK_DefNode) return ct_own(0);
  return id < w->f->count ? ct_touch_own_as(w, id, 1) : ct_own(0);
}
/* (a call whose block is kept, or runs as a method: not where it stands) */
static int ct_touch_defines(const char *nm) { return is_define_method_name(nm) || sp_streq(nm, "define_singleton_method"); }
static void ct_touch_kids(CtTouchWalk *w, int id, int own, int top, const char *in) {
  const NodeTable *nt = w->c->nt;
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) ct_touch_code(w, nt_ref_at(nt, id, i), own, top, in);
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) ct_touch_code(w, v[j], own, top, in);
  }
}
/* own: self may be the class. top: the statement itself, whose own names
   the run reads (ct_residual_takes). in: the method the code stands in */
static void ct_touch_code(CtTouchWalk *w, int id, int own, int top, const char *in) {
  const NodeTable *nt = w->c->nt;
  if (id < 0 || w->s->any) return;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return;
  if (k == NK_CaseNode || k == NK_CaseMatchNode || k == NK_EmbeddedStatementsNode || k == NK_SplatNode || k == NK_AssocSplatNode ||
      k == NK_MultiWriteNode || k == NK_RescueNode || k == NK_ForNode || k == NK_YieldNode || k == NK_AliasMethodNode ||
      k == NK_MatchRequiredNode || k == NK_MatchPredicateNode || k == NK_UndefNode) w->s->runs = 1;
  if (nt_kind_traits(k) & NTK_IVAR) {
    if (own && !top) ct_touch_iv(w, nt_str(nt, id, "name"), k != NK_InstanceVariableReadNode);
  }
  else if (k == NK_SymbolNode || k == NK_StringNode) {
    /* (a name handed on: &:flip, method(:flip), inject(:<<), send("flip")) */
    const char *v = nt_str(nt, id, k == NK_SymbolNode ? "value" : "content");
    ct_touch_call(w, v, CT_CALL_OWN | CT_CALL_IFDEF);
  }
  else if (nt_kind_traits(k) & NTK_SUPER) ct_touch_self_name(w, in, own || w->kept);
  if (nt_kind_traits(k) & NTK_OP_W) ct_touch_name(w, nt_str(nt, id, "binary_operator"));
  if (k == NK_IndexOperatorWriteNode || k == NK_CallOperatorWriteNode) ct_touch_name(w, nt_str(nt, id, "binary_operator"));
  if (k == NK_IndexOperatorWriteNode || k == NK_IndexOrWriteNode || k == NK_IndexAndWriteNode || k == NK_IndexTargetNode) {
    ct_touch_name(w, "[]"); ct_touch_name(w, "[]=");
  }
  else if (k == NK_CallOperatorWriteNode || k == NK_CallOrWriteNode || k == NK_CallAndWriteNode || k == NK_CallTargetNode) {
    const char *nm = nt_str(nt, id, "name"), *wn = nt_str(nt, id, "write_name");
    if (!nm && !wn) { w->s->any = 1; return; }
    ct_touch_name(w, nm); ct_touch_name(w, wn);
    if (nm && !wn && !strchr(nm, '=')) {
      ct_touch_name(w, ct_tab_spell(w->t, "", nm, "="));
      if (own || !top) ct_touch_spelled(w, nm, 1);
    }
  }
  else if (k == NK_CallNode) {
    int an = 0, used = 0;
    const int *av = nt_call_args(nt, id, &an);
    const char *nm = nt_str(nt, id, "name"), *sent = call_sent_name(nt, id, &used);
    int blk = nt_ref(nt, id, "block");
    if (!nm) { w->s->any = 1; return; }
    int rcv = nt_ref(nt, id, "receiver"), on = own || w->kept || (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode);
    ct_touch_self_name(w, nm, on);
    if (own && strncmp(nm, "__spinel_civset_", 16) == 0) ct_touch_spelled(w, nm + 16, 1);   /* (`@x = v` of a module's proc, rewritten) */
    if (!sent) { if (is_send_family(nm)) { if (on) w->s->any = 1; else w->s->every = 1; } sent = nm; }
    ct_touch_self_name(w, sent, on);
    if ((is_ivar_access(sent) || is_ivar_reflection_name(sent)) && (own || (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode))) {
      const char *lit = used < an ? vis_arg_name(nt, av[used]) : NULL;
      if (lit || is_ivar_set_name(sent) || is_ivar_access(sent)) ct_touch_iv(w, lit, is_ivar_set_name(sent) || is_ivar_remove_name(sent) || !lit);
    }
    if (is_eval_exec_family(sent) && blk < 0) w->s->any = 1;
    int inner = own || (blk >= 0 && is_eval_exec_family(sent));
    for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) {
      int x = nt_ref_at(nt, id, i);
      if (x == blk && nt_kind(nt, x) == NK_BlockNode && ct_touch_defines(sent)) continue;   /* (a root of its own) */
      int keeps = x == blk && nt_kind(nt, x) == NK_BlockNode && (!ct_readonly_call(sent) || ct_tab_defined(w->t, sent));
      w->kept += keeps;
      ct_touch_code(w, x, x == blk ? inner : own, x == blk && inner && !own ? 0 : top, in);
      w->kept -= keeps;
    }
    return;
  }
  ct_touch_kids(w, id, own, top, in);
}
/* What the table holds of the node at id: CT_CAT_* */
static int ct_tab_cat(struct CtTab *t, int id) {
  const NodeTable *nt = t->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) return CT_CAT_DEF;
  if (k == NK_LambdaNode) return CT_CAT_ROOT;
  if (k == NK_AliasMethodNode) return CT_CAT_ALIAS;
  if (nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return CT_CAT_HEAD;
  const char *nm = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!nm) return 0;
  int cat = ct_touch_rebinds(nt, id) ? CT_CAT_REBIND : 0, b = nt_ref(nt, id, "block");
  const char *sent = call_sent_name(nt, id, NULL), *bn = sent ? sent : nm;
  if (sp_streq(nm, "alias_method")) cat |= CT_CAT_ALIAS;
  if (sp_streq(nm, "lazy")) cat |= CT_CAT_LAZY;
  if (is_attr_name(nm) && nt_ref(nt, id, "receiver") < 0) cat |= CT_CAT_ATTR;
  if (sp_streq(nm, "bind") || sp_streq(nm, "bind_call")) cat |= CT_CAT_MIX;
  for (size_t i = 0; i < sizeof ct_touch_by / sizeof *ct_touch_by; i++)
    if (sp_streq(nm, ct_touch_by[i]))
      for (size_t j = 0; j < 6; j++) if (!sent || i < 6 || sp_streq(sent, ct_touch_by[j])) cat |= CT_CAT_MIX;
  if (is_method_object_maker(bn)) cat |= CT_CAT_ROOT;
  else if (b >= 0 && nt_kind(nt, b) == NK_BlockNode && (t->lazy || !ct_readonly_call(bn) || ct_tab_defined(t, bn))) cat |= CT_CAT_ROOT;
  return cat;
}
/* Puts the node at id into the table, by its cat */
static void ct_tab_add(CtTouchWalk *w, int id) {
  struct CtTab *t = w->t;
  const NodeTable *nt = t->nt;
  int cat = t->cat[id] = (unsigned char)ct_tab_cat(t, id), an = 0;
  if (cat & (CT_CAT_DEF | CT_CAT_ROOT)) {
    CtRoot x = { .node = id, .name = -1 };
    const char *nm = nt_str(nt, id, "name");
    if (cat & CT_CAT_DEF) {
      if (!nm) return;
      x.own = ct_touch_own(w, id); x.name = ct_tab_name(t, nm);
      ct_ids_add(&t->nm[x.name].def, t->nroot);
    }
    else {
      const char *sent = nm ? call_sent_name(nt, id, NULL) : NULL, *bn = sent ? sent : nm;
      int b = nt_ref(nt, id, "block");
      x.kept = 1;
      if (!bn) x.own = ct_own(1);   /* (a lambda: define_method(:flip, &FLIP), which may be a def by now) */
      else if (is_method_object_maker(bn)) x.own = t->rebinds ? ct_own(1) : ct_touch_own(w, id);
      else if (sp_streq(bn, "define_method")) x.own = ct_touch_made(w, id);
      else x.own = t->rebinds || is_eval_exec_family(bn) || sp_streq(bn, "proc") || sp_streq(bn, "lambda") ? ct_own(1) : ct_touch_own(w, b);
      ct_ids_add(&t->kept, t->nroot);
    }
    SP_VEC_ENSURE(t->root, t->croot, t->nroot + 1, 64);
    t->root[t->nroot++] = x;
    t->root_of[id] = t->nroot;
  }
  if (cat & CT_CAT_ALIAS) {
    int call = nt_kind(nt, id) == NK_CallNode;
    const int *av = call ? nt_call_args(nt, id, &an) : NULL;
    if (call && an != 2) return;
    const char *to = vis_arg_name(nt, call ? av[0] : nt_ref(nt, id, "new_name")), *of = vis_arg_name(nt, call ? av[1] : nt_ref(nt, id, "old_name"));
    if (!call && (!to || !of)) return;
    int o = of ? ct_tab_name(t, of) : -1;
    int n = to ? ct_tab_name(t, to) : -1;
    ct_ids_add(n >= 0 ? &t->nm[n].alias : &t->any_alias, o);
  }
  if (cat & CT_CAT_ATTR) {
    const int *av = nt_call_args(nt, id, &an);
    CtOwn own = ct_touch_own_as(w, id, 1);   /* may the class have the accessor? */
    for (int j = 0; j < an && own.k != CT_OWN_NO; j++) {
      const char *lit = vis_arg_name(nt, av[j]);
      if (!lit) continue;
      SP_VEC_ENSURE(t->attr, t->cattr, t->nattr + 1, 32);
      t->attr[t->nattr] = (CtAttr){ ct_tab_spell(t, "@", lit, ""), own };
      int rd = ct_tab_name(t, lit), wr = ct_tab_name(t, ct_tab_spell(t, "", lit, "="));
      ct_ids_add(&t->nm[rd].attr, t->nattr << 1);
      ct_ids_add(&t->nm[wr].attr, t->nattr++ << 1 | 1);
    }
  }
}
static void ct_tab_cover(struct CtTab *t) {
  int had = t->ccat, n = t->nt->count;
  if (n <= had) return;
  SP_VEC_ENSURE(t->cat, t->ccat, n, 1024);
  t->root_of = sp_xrealloc(t->root_of, sizeof *t->root_of * (size_t)t->ccat);
  memset(t->cat + had, 0, (size_t)(t->ccat - had)); memset(t->root_of + had, 0, sizeof *t->root_of * (size_t)(t->ccat - had));
}
/* The program's table, made whole */
static void ct_tab_make(CtTouchWalk *w) {
  static const NodeKind kinds[] = { NK_DefNode, NK_LambdaNode, NK_AliasMethodNode, NK_ClassNode, NK_ModuleNode, NK_SingletonClassNode, NK_CallNode };
  NodeTable *nt = (NodeTable *)w->c->nt;
  ct_tab_free(w->f->tab);
  struct CtTab *t = w->t = w->f->tab = sp_xcalloc(1, sizeof *t);
  t->nt = nt; t->count = nt->count;
  ct_tab_cover(t);
  int n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_CallNode, &n);
  for (int i = 0; i < n && !t->rebinds; i++) t->rebinds = ct_touch_rebinds(nt, v[i]);
  t->lazy = an_calls_named_first(w->c, "lazy") >= 0;
  for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++) {   /* (the defs first: the names a kept block's call may run) */
    v = nt_nodes_of_kind(nt, kinds[k], &n);
    for (int i = 0; i < n; i++) ct_tab_add(w, v[i]);
  }
  nt_watch_start(nt);
}
/* Reads again the roots an edit of the node at id falls in; 0 where it
   changed what a node is to the table, or a part of it no root holds: a
   header, the receiver of a def, the arguments of an attr_reader */
static int ct_tab_edited(struct CtTab *t, const int *par, int id) {
  const NodeTable *nt = t->nt;
  for (int x = id, from = -1; x >= 0; from = x, x = par[x]) {
    int cat = x < t->count ? t->cat[x] : 0;
    if (x < t->count && ct_tab_cat(t, x) != cat) return 0;
    if (!cat) continue;
    int in = from >= 0 && (from == nt_ref(nt, x, "body") || (cat == CT_CAT_ROOT && from == nt_ref(nt, x, "block")) ||
                           ((cat == CT_CAT_DEF || nt_kind(nt, x) == NK_LambdaNode) && from == nt_ref(nt, x, "parameters")));
    if (!in) return 0;
    if (cat == CT_CAT_HEAD) return 1;
    CtRoot *r = t->root_of[x] ? &t->root[t->root_of[x] - 1] : NULL;
    if (r) { ct_sum_free(&r->sum[0]); ct_sum_free(&r->sum[1]); }
    if (cat == CT_CAT_DEF) return 1;
  }
  return 1;
}
/* Brings the table up to the node table's edits: 0 to make it again */
static int ct_tab_update(CtTouchWalk *w) {
  struct CtTab *t = w->t;
  NodeTable *nt = t->nt;
  int was = t->count, mixes = 0;
  if (nt->watch_over || nt->count < was) return 0;
  if (nt->nwatched) {
    const int *par = nt_parents(nt);
    for (int i = 0; i < nt->nwatched; i++) if (nt->watched[i] < was && !ct_tab_edited(t, par, nt->watched[i])) return 0;
  }
  ct_tab_cover(t);
  for (int pass = 0; pass < 2; pass++)   /* (the defs first) */
    for (int id = was; id < nt->count; id++) {
      NodeKind k = nt_kind(nt, id);
      if ((k == NK_DefNode) != !pass) continue;
      if (k == NK_ClassNode) return 0;
      if (!pass) {
        /* (a method of an iteration's name: a block given to a call of it is kept now) */
        const char *nm = nt_str(nt, id, "name");
        if (ct_readonly_call(nm) && !ct_tab_defined(t, nm)) return 0;
      }
      ct_tab_add(w, id);
      if (((t->cat[id] & CT_CAT_REBIND) && !t->rebinds) || ((t->cat[id] & CT_CAT_LAZY) && !t->lazy)) return 0;
      mixes |= t->cat[id] & CT_CAT_MIX;
    }
  for (int i = 0; i < t->next && mixes; i++) if (!t->ext[i].yes && ct_touch_extends(w, t->ext[i].cn, 0)) return 0;
  t->count = nt->count;
  nt_watch_start(nt);
  return 1;
}
/* what the code of root r touches, with self the class or not */
static const CtSum *ct_root_sum(CtTouchWalk *w, CtRoot *r, int own) {
  const NodeTable *nt = w->c->nt;
  CtSum *s = &r->sum[own];
  if (s->done) return s;
  s->done = 1; w->s = s; w->kept = r->kept;
  int used = 0, an = 0;
  if (nt_kind(nt, r->node) != NK_CallNode) ct_touch_kids(w, r->node, own, 0, r->name >= 0 ? w->t->nm[r->name].nm : NULL);
  else {
    const char *sent = call_sent_name(nt, r->node, &used);
    if (!is_method_object_maker(sent ? sent : nt_str(nt, r->node, "name"))) ct_touch_kids(w, nt_ref(nt, r->node, "block"), own, 0, NULL);
    else {   /* (a Method kept before: its name is run by `call`, `===`, `bind_call`) */
      const int *av = nt_call_args(nt, r->node, &an);
      const char *lit = used < an ? vis_arg_name(nt, av[used]) : NULL;
      int rcv = nt_ref(nt, r->node, "receiver");
      if (lit) ct_touch_name(w, lit);
      else if (used < an) { if ((rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode) && !own) s->every = 1; else s->any = 1; }
    }
  }
  w->kept = 0;
  return s;
}
/* An ask of the table: the names reached (seen: 1, 2 as the class's own),
   and what they touch */
typedef struct { struct CtTab *t; CtTouch *out; CtIds work; int every; } CtAsk;
static void ct_ask_name(CtAsk *a, int nm, int own) {
  NT_WORK();   /* (an ask's step, which the scale test counts) */
  struct CtTab *t = a->t;
  if (nm >= t->cseen) {
    int had = t->cseen;
    SP_VEC_ENSURE(t->seen, t->cseen, t->nnm > nm ? t->nnm : nm + 1, 256);
    memset(t->seen + had, 0, (size_t)(t->cseen - had));
  }
  if (t->seen[nm] > own) return;
  t->seen[nm] = (unsigned char)(own + 1);
  ct_ids_add(&a->work, nm << 1 | own);
}
static void ct_ask_iv(CtAsk *a, const char *iv, int wr) {
  CtTouch *o = a->out;
  if ((wr & CT_IV_SPELLED) && !(iv = ct_interned(a->t->nt, iv))) return;
  wr &= CT_IV_WRITE;
  for (int i = 0; i < o->n; i++) if (sp_streq(o->iv[i], iv)) { o->wr[i] |= (unsigned char)wr; return; }
  if (o->n == o->cap) {
    o->cap = o->cap ? o->cap * 2 : 8;
    o->iv = sp_xrealloc(o->iv, sizeof *o->iv * (size_t)o->cap); o->wr = sp_xrealloc(o->wr, (size_t)o->cap);
  }
  o->iv[o->n] = iv; o->wr[o->n++] = (unsigned char)wr;
}
static void ct_ask_sum(CtAsk *a, const CtSum *s) {
  a->out->any |= s->any; a->every |= s->every;
  for (int i = 0; i < s->n; i++)
    if (!(s->nm[i] & CT_CALL_IFDEF) || a->t->nm[s->nm[i] >> 2].def.n) ct_ask_name(a, s->nm[i] >> 2, s->nm[i] & CT_CALL_OWN);
  for (int i = 0; i < s->niv; i++) ct_ask_iv(a, s->iv[i], s->wr[i]);
}
/* Methods called where no call names them: by puts, interpolation, ==, a
   splat, dup, a definition */
static const char *const ct_touch_implied[] = { "to_s", "inspect", "==", "eql?", "hash", "<=>", "===", "=~", "!", "coerce", "to_str",
  "to_ary", "to_a", "to_hash", "to_h", "to_proc", "to_int", "to_i", "to_f", "to_r", "to_c", "to_sym", "to_path", "to_io", "to_open", "to_set",
  "to_enum", "marshal_dump", "marshal_load", "_dump", "_load", "initialize", "new", "write", "-@", "+@", "quo", "deconstruct", "deconstruct_keys", "each", "call", "begin", "end", "succ", "exception", "message", "initialize_copy",
  "initialize_dup", "initialize_clone", "method_missing", "respond_to_missing?", "inherited", "included", "extended", "prepended",
  "method_added", "singleton_method_added", "method_removed", "method_undefined", "const_missing", "const_added" };
static int ct_macro_touches(void *host, int stmt, const char *const **names, const unsigned char **written) {
  CtMacroHost *m = host;
  const NodeTable *nt = m->c->nt;
  struct CtMacroFacts *f = ct_macro_facts(m->c, m->h);
  CtTouchWalk w = { .c = m->c, .f = f, .t = f->tab };
  if (!f->tab || f->tab->edits != nt->edits || nt->watch_over) {   /* (watch_over: a truncation, which edits does not count) */
    for (int i = 0; i < f->ntouch; i++) { free(f->touch[i].iv); free(f->touch[i].wr); }
    f->ntouch = 0;
    if (!f->tab || !ct_tab_update(&w)) ct_tab_make(&w);
    f->tab->edits = nt->edits;
  }
  for (int i = 0; i < f->ntouch; i++)
    if (f->touch[i].stmt == stmt && f->touch[i].cls == m->cls) { *names = f->touch[i].iv; *written = f->touch[i].wr; return f->touch[i].any ? -1 : f->touch[i].n; }
  SP_VEC_ENSURE(f->touch, f->ctouch, f->ntouch + 1, 16);
  CtTouch *o = &f->touch[f->ntouch++];
  memset(o, 0, sizeof *o);
  o->stmt = stmt; o->cls = m->cls;
  struct CtTab *t = f->tab;
  const CtChain *in = ct_touch_chain(&w, m->cls);
  CtAsk a = { .t = t, .out = o };
  CtSum s = {0};
  w.s = &s;
  ct_touch_code(&w, stmt, 1, 1, NULL);
  ct_ask_sum(&a, &s);
  const char *sn = nt_kind(nt, stmt) == NK_CallNode ? nt_str(nt, stmt, "name") : NULL;
  if (sn && nt_ref(nt, stmt, "receiver") < 0 && (ct_touch_defines(sn) || is_attr_name(sn))) {
    ct_ask_name(&a, ct_tab_name(t, "method_added"), 1); ct_ask_name(&a, ct_tab_name(t, "singleton_method_added"), 1);
  }
  else if (a.work.n || s.runs) {
    for (size_t i = 0; i < sizeof ct_touch_implied / sizeof *ct_touch_implied; i++) ct_ask_name(&a, ct_tab_name(t, ct_touch_implied[i]), 1);
    /* the blocks kept before, which any call may run: a lambda, and a block
       of a call but a builtin iteration's, whose code runs where it stands */
    for (int i = 0; i < t->kept.n && !o->any; i++) {
      CtRoot *r = &t->root[t->kept.v[i]];
      ct_ask_sum(&a, ct_root_sum(&w, r, ct_own_in(r->own, in)));
    }
  }
  ct_sum_free(&s);
  for (int i = 0, all = 0; !o->any; i++) {
    if (i == a.work.n) {
      if (!a.every || all) break;
      all = 1;
      for (int j = 0; j < t->nnm; j++) if (t->nm[j].def.n) ct_ask_name(&a, j, 0);
      if (i == a.work.n) break;
    }
    int nm = a.work.v[i] >> 1, on = a.work.v[i] & 1;
    for (int j = 0; j < t->nm[nm].ncb; j++) ct_ask_name(&a, ct_tab_name(t, t->nm[nm].cb[j].name), 1);
    for (int j = 0; j < t->nm[nm].def.n && !o->any; j++) {
      CtRoot *r = &t->root[t->nm[nm].def.v[j]];
      ct_ask_sum(&a, ct_root_sum(&w, r, on && ct_own_in(r->own, in)));
    }
    for (int q = 0; q < 2; q++) {
      const CtIds *al = q ? &t->any_alias : &t->nm[nm].alias;
      for (int j = 0; j < al->n; j++) if (al->v[j] < 0) o->any = 1; else ct_ask_name(&a, al->v[j], on);
    }
    /* ...and the accessors of the name */
    for (int j = 0; j < t->nm[nm].attr.n && on; j++) {
      const CtAttr *x = &t->attr[t->nm[nm].attr.v[j] >> 1];
      if (ct_own_in(x->own, in)) ct_ask_iv(&a, x->iv, CT_IV_SPELLED | (t->nm[nm].attr.v[j] & 1));
    }
  }
  for (int i = 0; i < a.work.n; i++) t->seen[a.work.v[i] >> 1] = 0;
  free(a.work.v);
  *names = o->iv; *written = o->wr;
  return o->any ? -1 : o->n;
}
static int ct_macro_core(void *host, const char *meth) {
  CtMacroHost *m = host;
  return elab_method_at(m->c, m->cls, meth, 1, m->p, NULL) == ELAB_NO && !elab_name_body_held(m->c, meth, m->cls);
}

/* May a visibility word (`private :m`, `private_class_method :m`) name method meth, or one the source does not tell? */
static int ct_vis_word_may_name(const NodeTable *nt, const char *meth) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !(visibility_of_name(nm) || class_method_vis_of_name(nm))) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    for (int i = 0; i < an; i++) {
      const char *w = nt_kind(nt, av[i]) == NK_DefNode ? nt_str(nt, av[i], "name") : an_literal_name(nt, av[i]);
      if (!w || sp_streq(w, meth)) return 1;
    }
  }
  return 0;
}
/* Does the class whose body the macro runs in answer respond_to?(meth) at the call: a public method the record
   places there, or one of Module's or Class's; -1 where the record does not tell */
static int ct_macro_responds(void *host, const char *meth) {
  CtMacroHost *m = host;
  const LrDef *d = NULL;
  if (elab_method_at(m->c, m->cls, "respond_to_missing?", 1, m->p, NULL) != ELAB_NO || elab_name_body_held(m->c, meth, m->cls)) return -1;
  int o = elab_method_at(m->c, m->cls, meth, 1, m->p, &d);
  if (o == ELAB_NO) {
    int v = core_method_vis(comp_class_is_module(m->c, &m->c->classes[m->cls]) ? "Module" : "Class", meth, 1, NULL);
    return v < 0 ? -1 : v == 1;
  }
  if (o != ELAB_YES || !d || d->may || d->node < 0 || d->owner < 0 || d->owner == comp_core_class(m->c, CORE_OBJECT) ||
      ct_vis_word_may_name(m->c->nt, meth) || elab_body_visibility_at(m->c, d->node) != BVIS_PUBLIC)
    return -1;
  return 1;
}

/* Does the class whose body the macro runs in answer method_defined?(meth) at the call; -1 where the record does not
   tell */
static int ct_macro_method_defined(void *host, const char *meth, int inherit) {
  CtMacroHost *m = host;
  if (elab_name_body_any(m->c, meth, m->cls, 0)) return -1;
  return elab_method_query_at(m->c, m->cls, meth, 3, inherit, m->p);
}

/* the side of class own that alias d of name, found at p, is a method of: 1
   its singleton class's, 0 its instances', -1 not known. (Object's instance
   methods answer on its singleton side too.) */
static int ct_alias_side(Compiler *c, int own, const char *name, LoadPoint p, const LrDef *d) {
  for (int sg = 0; sg < 2; sg++) {
    const LrDef *e = NULL;
    if (elab_method_at(c, own, name, sg, p, &e) == ELAB_YES && e && e->owner == own && e->node == d->node) return sg;
  }
  return -1;
}

/* may a singleton method of Object or BasicObject answer name on class cls at
   p ahead of d, which elab_method_at found? It reads neither: they stand
   between the class's own chain and the instance methods of Class. */
static int ct_object_answers(Compiler *c, int cls, const char *name, LoadPoint p, const LrDef *d) {
  if (elab_has_singleton_method(c, cls, name, p)) return 0;
  for (int i = 0; i < 2; i++) {
    int k = comp_core_class(c, i ? CORE_BASIC_OBJECT : CORE_OBJECT);
    const LrDef *e = NULL;
    if (k >= 0 && k != cls && (elab_method_at(c, k, name, 1, p, &e) != ELAB_YES || !e || e->node != d->node || elab_name_body_held(c, name, k)))
      return 1;
  }
  return 0;
}

/* the macro a call of meth on self runs at p: the def of the program's
   it finds, one that always ran there; -1 for none */
static int ct_macro_def(void *host, const char *meth) {
  CtMacroHost *m = host;
  const LrDef *d = NULL;
  /* (a version a method body makes is in no history while the walk
     records: a body that ran before p may have replaced the def the
     record answers, elab_name_body_held) */
  int o = elab_method_at(m->c, m->cls, meth, 1, m->p, &d), root = comp_core_class(m->c, CORE_OBJECT);
  /* (Object's own word is every class's) */
  if (o == ELAB_NO && root >= 0 && root != m->cls && (is_attr_name(meth) || is_class_body_word_name(meth)) &&
      !comp_class_is_module(m->c, &m->c->classes[m->cls])) o = elab_method_at(m->c, root, meth, 1, m->p, &d);
  /* (an alias, `alias cattr_reader mattr_reader`, runs the def its own class found) */
  const char *name = meth;
  LoadPoint p = m->p;
  if (m->more && elab_name_body_any(m->c, meth, m->cls, elab_method_at(m->c, m->cls, meth, 0, m->p, NULL) == ELAB_YES)) return -1;
  if (m->past && !elab_name_stays(m->c, meth)) return -1;
  if (o == ELAB_YES && ct_object_answers(m->c, m->cls, name, p, d)) return -1;
  if (!m->more && o == ELAB_YES && d->kind == LR_ALIAS && m->h && m->h->ct) m->h->ct->met_alias = 1;
  for (int i = 0; m->more && o == ELAB_YES && d->kind == LR_ALIAS && !d->may && d->target && i < 4; i++) {
    int own = d->owner, sg = own < 0 ? -1 : ct_alias_side(m->c, own, name, p, d);
    if (sg < 0 || elab_name_body_any(m->c, d->target, own, 0)) return -1;
    m->by_alias = 1;
    name = d->target;
    p = elab_point_of(m->c, d->node);
    o = elab_method_at(m->c, own, name, sg, p, &d);
    if (o == ELAB_YES && sg && ct_object_answers(m->c, own, name, p, d)) return -1;
  }
  if (o != ELAB_YES || d->kind != LR_DEF || d->may ||
      nt_kind(m->c->nt, d->node) != NK_DefNode || !elab_def_applied(m->c, d->node) || elab_name_body_held(m->c, meth, m->cls))
    return -1;
  return d->node;
}

/* What a super in def, a method of the class's that a call finds, reaches: the def of the program's next on the chain, or
   Module's own (CT_SUPER_CORE); -1 where the record does not tell */
static int ct_macro_super(void *host, int def) {
  const CtMacroHost *m = host;
  const char *name = nt_str(m->c->nt, def, "name");
  int root = comp_core_class(m->c, CORE_OBJECT), of_root = root >= 0 && elab_method_at(m->c, m->cls, name, 1, m->p, NULL) == ELAB_NO;
  int to = elab_cmethod_above_at(m->c, of_root ? root : m->cls, name, def, m->p);   /* (Object's, ct_macro_def) */
  const LrDef *d = NULL;
  if (to == ELAB_ABOVE_NONE && !of_root && root >= 0 && root != m->cls && !comp_class_is_module(m->c, &m->c->classes[m->cls])) {
    int o = elab_method_at(m->c, root, name, 1, m->p, &d);
    if (o != ELAB_NO) to = o == ELAB_YES && d->kind == LR_DEF && !d->may ? d->node : -1;
  }
  return to == ELAB_ABOVE_NONE ? CT_SUPER_CORE : to >= 0 && elab_def_applied(m->c, to) ? to : -1;
}

static int ct_macro_class(void *host, int node, CtNamed *out) {
  const CtMacroHost *m = host;
  Compiler *c = m->c;
  const NodeTable *nt = c->nt;
  if (!nt_is_const_ref_kind(nt_kind(nt, node))) return 0;
  const char *nm = nt_str(nt, node, "qc_orig_name");
  if (!nm) nm = nt_str(nt, node, "name");
  if (!nm) return 0;
  const LrDef *d = NULL;
  int at, up = nt_kind(nt, node) == NK_ConstantPathNode ? nt_ref(nt, node, "parent") : -1;
  if (up >= 0) {   /* (`Types::Text`: a class of the program's, a constant of its own) */
    CtNamed in;
    if (!nt_is_const_ref_kind(nt_kind(nt, up)) || !ct_macro_class(host, up, &in) || in.cls < 0) return 0;
    at = elab_const_in(c, in.cls, nm, m->p, &d);
    if (at != ELAB_YES) return 0;
  }
  else if (nt_kind(nt, node) == NK_ConstantPathNode) at = elab_const_in(c, -1, nm, m->p, &d);
  else {
    /* (a read the walk has not placed yet stands where the nearest node around it that it has does) */
    const int *par = comp_parent_map(c);
    int from = node;
    while (from >= 0 && elab_point_of(c, from).seq < 0) from = par[from];
    if (from < 0 || elab_scopes_hold_builtin_consts(c, node)) return 0;
    at = elab_const_at(c, from, nm, m->p, &d);
  }
  if (at == ELAB_NO) {
    *out = (CtNamed){ -1, nm, is_builtin_module_name(nm) };
    return builtin_method_table_has(nm) && elab_builtin_class_stays(c, nm);
  }
  if (at != ELAB_YES || !d || d->node < 0 || !elab_const_written_only_by_in_scope(c, nm, d) ||
      !(nt_is_class_or_mod_kind(nt_kind(nt, d->node)) || class_def_opens_frame(nt, d->node))) return 0;
  int k = elab_header_class(c, d->node, NULL, NULL);
  /* (`Gen = Module.new`: its name is the constant's from the write on) */
  if (k < 0 || (nt_kind(nt, d->node) == NK_ConstantWriteNode ? (int)nt_int(nt, d->node, "class_new_anonymous", 0) : comp_class_anonymous(c, k))) return 0;
  *out = (CtNamed){ k, class_ruby_name(c, k), comp_class_is_module(c, &c->classes[k]) };
  /* (a builtin the program reopens) */
  if (is_builtin_reopen(c->classes[k].name)) *out = (CtNamed){ -1, c->classes[k].name, is_builtin_module_name(c->classes[k].name) };
  return out->cls >= 0 || builtin_method_table_has(out->name);
}
static int ct_macro_class_below(void *host, const CtNamed *a, const CtNamed *b) {
  const CtMacroHost *m = host;
  Compiler *c = m->c;
  if (b->cls < 0 && (sp_streq(b->name, "Object") || sp_streq(b->name, "BasicObject"))) return a->cls < 0 ? builtin_class_below(a->name, b->name) : comp_class_is_module(c, &c->classes[a->cls]) ? -1 : 1;
  if (a->cls < 0) {
    if (b->cls >= 0) return comp_class_is_module(c, &c->classes[b->cls]) ? -1 : 0;
    /* (a builtin module the program may mix in) */
    return builtin_class_below(a->name, b->name) ? 1 : is_builtin_module_name(b->name) ? -1 : 0;
  }
  if (b->cls >= 0 ? comp_class_is_module(c, &c->classes[b->cls]) : is_builtin_module_name(b->name)) return a->cls == b->cls ? 1 : -1;
  int k = a->cls;
  for (int i = 0; i < 64; i++) {
    if (k == b->cls) return 1;
    int core = -1, up = elab_class_super_now(c, k, &core);
    if (up == ELAB_SUP_NONE) return 0;
    if (up == ELAB_SUP_CORE) return b->cls < 0 && builtin_class_below(core_class_name(core), b->name);
    if (up < 0) return -1;
    k = up;
  }
  return -1;
}
static int ct_macro_class_plain(void *host, const CtNamed *a, const char *meth) {
  const CtMacroHost *m = host;
  int k = a->cls >= 0 ? a->cls : comp_builtin_class_named(m->c, a->name);
  return k < 0 || (elab_method_at(m->c, k, meth, 1, m->p, NULL) == ELAB_NO && !elab_name_body_any(m->c, meth, k, 0));
}

/* A read of the class whose body the macro runs in, by its name; -1 for one inside another. Marked ct_self: what a call
   answered, whose statement a read written in its place would leave to run */
static int ct_macro_self_read(void *host) {
  const CtMacroHost *m = host;
  const char *n = class_ruby_name(m->c, m->cls);
  if (!n || strchr(n, ':') || comp_class_anonymous(m->c, m->cls)) return -1;
  int r = ct_const_read((NodeTable *)m->c->nt, n);
  nt_node_set_int((NodeTable *)m->c->nt, r, "ct_self", 1);
  return r;
}

/* A method whose answer tells nothing of its receiver's object: the
   receiver is read, not handed on */
static int ct_const_scalar_call(const char *m) {
  static const char *const S[] = { "include?", "member?", "key?", "has_key?", "has_value?", "value?", "size", "length",
    "count", "empty?", "any?", "all?", "none?", "index", "find_index", "frozen?", "==", "!=", "eql?", "equal?", "hash",
    "inspect", "to_s", "join", "sum", "is_a?", "kind_of?", "respond_to?", "class", "nil?", NULL };
  for (int i = 0; m && S[i]; i++) if (sp_streq(m, S[i])) return 1;
  return 0;
}
/* a read-only method whose answer holds the receiver's elements, or is the receiver */
static int ct_const_element_call(const char *m) {
  static const char *const E[] = { "[]", "fetch", "dig", "first", "last", "each", "each_with_index", "each_index",
    "reverse_each", "map", "collect", "flat_map", "filter_map", "select", "filter", "reject", "find", "detect",
    "take", "drop", "reverse", "compact", "flatten", "uniq", "sort", "sort_by", "min_by", "max_by", "group_by",
    "partition", "reduce", "inject", "zip", "to_a", "dup", "freeze", "values_at", "each_slice", "each_cons",
    "sample", "shuffle", "cycle", "lazy", "min", "max", NULL };
  for (int i = 0; m && E[i]; i++) if (sp_streq(m, E[i])) return 1;
  return is_hash_read_only(m);
}
/* a method whose answer is the receiver itself (`each`, `freeze`): kept, it is another name of the object */
static int ct_const_self_answer(const char *m) {
  return is_hash_self_answer(m) || sp_streq(m, "each_with_index") || sp_streq(m, "each_index") ||
         sp_streq(m, "reverse_each") || sp_streq(m, "to_a") || sp_streq(m, "each_slice") || sp_streq(m, "each_cons") ||
         sp_streq(m, "lazy");
}
/* The class of the value a constant holds, as the program names it */
static const char *ct_const_cls(Mv v) {
  switch (v.k) {
  case MV_ARR: return "Array";
  case MV_HASH: return "Hash";
  case MV_STR: return "String";
  case MV_SYM: return "Symbol";
  case MV_INT: return "Integer";
  case MV_FLT: return "Float";
  default: return NULL;
  }
}
/* Is the value of `id` dropped: a statement whose value nothing reads. Not
   the last of its statements; or the last, where the statements are the
   program's or a loop's body, or a branch's, a begin's, a class body's
   (whose own value is dropped in turn). A def's or a block's last statement
   is its value, and so is any other position (an argument, a right-hand side). */
int ct_value_discarded(const NodeTable *nt, const int *parent, int id) {
  for (int cur = id;;) {
    int p = parent[cur];
    if (p < 0) return 1;
    switch (nt_kind(nt, p)) {
    case NK_StatementsNode: {
      int n = 0;
      const int *b = nt_arr(nt, p, "body", &n);
      if (n > 0 && b[n - 1] != cur) return 1;
      int g = parent[p];
      if (g < 0) return 1;
      switch (nt_kind(nt, g)) {
      case NK_ProgramNode: case NK_WhileNode: case NK_UntilNode: case NK_ForNode: return 1;
      case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_BeginNode: case NK_CaseNode: case NK_CaseMatchNode:
      case NK_WhenNode: case NK_InNode: case NK_ParenthesesNode: case NK_RescueNode: case NK_EnsureNode:
      case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode:
        cur = g; continue;
      default: return 0;
      }
    }
    case NK_IfNode: case NK_UnlessNode: case NK_BeginNode: case NK_CaseNode: case NK_CaseMatchNode: case NK_RescueModifierNode:
      /* (a case's subject is handed to `===`, not dropped; an if's condition is only tested) */
      if ((nt_kind(nt, p) == NK_CaseNode || nt_kind(nt, p) == NK_CaseMatchNode) && nt_ref(nt, p, "predicate") == cur) return 0;
      cur = p; continue;   /* (a branch's value is the branching's) */
    default: return 0;
    }
  }
}
/* Is `id` the value of a def alone, which no call that may run before the
   point `at` reads: the program has one def of the name, spells the name only
   to call it, and drops the answer of each such call (`names`, `NAMES.each
   { .. }` as a macro's last statement)? */
static int ct_answer_unread(const NodeTable *nt, const int *parent, int count, int id, const CtLoopAt *at) {
  int d = parent[id];
  for (; d >= 0 && nt_kind(nt, d) != NK_DefNode; d = parent[d])
    switch (nt_kind(nt, d)) {
    case NK_StatementsNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode: case NK_ParenthesesNode: break;
    case NK_BeginNode: break;
    default: return 0;
    }
  const char *nm = at && d >= 0 ? nt_str(nt, d, "name") : NULL;
  /* (a conversion, an operator and these run without a call that names them) */
  if (!nm || !strncmp(nm, "to_", 3) || !(isalpha((unsigned char)nm[0]) || nm[0] == '_') || sp_streq(nm, "coerce") ||
      sp_streq(nm, "method_missing") || sp_streq(nm, "const_missing") || sp_streq(nm, "each")) return 0;
  for (int n = 0; n < count; n++) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_DefNode) { if (n != d && ct_eq(nt_str(nt, n, "name"), nm)) return 0; continue; }
    if (k == NK_SymbolNode || k == NK_StringNode) {
      if (ct_eq(nt_str(nt, n, k == NK_SymbolNode ? "value" : "content"), nm)) return 0;
      continue;
    }
    const char *cn = k == NK_CallNode ? nt_str(nt, n, "name") : NULL;
    if (!cn || (!sp_streq(cn, nm) && !is_send_or_method(cn)) || ct_runs_after(nt, parent, at, n)) continue;
    if (sp_streq(cn, nm)) { if (!ct_value_discarded(nt, parent, n)) return 0; continue; }
    int an = 0;
    const int *av = nt_call_args(nt, n, &an);
    if (an < 1 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode)) return 0;
  }
  return 1;
}
/* Use `id` of the constant named leaf `name` (a node of the facts' map):
   1 a write of it, 0 a use that cannot change the object the constant
   holds, -1 one that may. A read may be the receiver of a method whose
   answer is a scalar; or, when the object holds no Array or Hash (its
   elements are Symbols, Strings the program cannot change, Integers), of
   a read-only method whose answer holds elements (containers: it holds
   an Array, a Hash or an unfrozen String, which `first.replace(..)` or a
   block would change) -- but one whose answer
   is the object itself (`each`, `freeze`; a String's `to_s`, str) only
   where its answer is dropped (ct_value_discarded). Any other read (an
   argument, a value stored, a receiver of anything else) may hand the
   object to code that changes it; so may a call of a core method of the
   value's class `cls` that the program defines again (`def size; self <<
   ..`), whatever its name (ct_core_method_changed over the table's nodes
   [0, count)). */
static int ct_const_use(const NodeTable *nt, const int *parent, int count, int id, const char *name, const char *cls,
                        int containers, int str, const CtLoopAt *at) {
  switch (nt_kind(nt, id)) {
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
  case NK_ConstantOperatorWriteNode:
    return ct_eq(nt_str(nt, id, "name"), name) ? 1 : 0;
  case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
    return ct_eq(nt_str(nt, id, "name"), name) ? -1 : 0;
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode:
    return ct_eq(nt_str(nt, nt_ref(nt, id, "target"), "name"), name) ? 1 : 0;
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    if (!ct_eq(nt_str(nt, id, "name"), name)) return 0;
    int p = parent[id];
    if (p >= 0 && nt_kind(nt, p) == NK_ConstantPathNode && nt_ref(nt, p, "parent") == id) return 0;   /* (`NAME::X`) */
    if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != id) return -1;
    const char *m = nt_str(nt, p, "name");
    if (!m || !cls) return -1;
    CtRan ran = { cls, m };
    if (ct_core_method_changed(nt, parent, count, &ran, 1)) return -1;
    int stmt = ct_value_discarded(nt, parent, p);
    if (str && (sp_streq(m, "to_s") || sp_streq(m, "to_str"))) return stmt ? 0 : -1;   /* (`S.to_s.replace(..)`) */
    if (ct_const_scalar_call(m) && nt_ref(nt, p, "block") < 0) return 0;
    if (containers || !ct_const_element_call(m)) return -1;
    if (ct_const_self_answer(m) && !stmt && !ct_answer_unread(nt, parent, count, p, at)) return -1;
    return 0;
  }
  default: return 0;
  }
}
/* is write `w` the one write of its constant's leaf name among the uses
   that may run before the call, and no other use one that may change the
   object (ct_const_use)? A mutable object (`mutable`: an unfrozen Array,
   Hash or String, or one that holds such) no send of a name the
   source can't spell, and no const_get of one or of this constant's, that
   may run before the call may hand out (ct_const_idx_hands): the const_get gives the object
   to code that changes it, which no use of the name shows. */
static int ct_const_only_read(const NodeTable *nt, const int *parent, int count, const char *name, const char *cls, int w,
                              int containers, int str, int mutable, const CtLoopAt *at) {
  int m = 0, writes = 0, mine = 0;
  if (mutable) {
    const int *hs = ct_const_idx_hands(at->idx, &m);
    for (int k = 0; k < m; k++) if (!ct_hand_misses(nt, at->idx, hs[k], name) && !ct_runs_after(nt, parent, at, hs[k])) return 0;
  }
  const int *ids = ct_const_idx_ids(at->idx, name, &m);
  for (int k = 0; k < m; k++) {
    if (ct_runs_after(nt, parent, at, ids[k])) continue;
    int u = ct_const_use(nt, parent, count, ids[k], name, cls, containers, str, at);
    /* (no reader of a frozen object that holds none but such changes it) */
    if (u < 0 && !mutable && (nt_kind(nt, ids[k]) == NK_ConstantReadNode || nt_kind(nt, ids[k]) == NK_ConstantPathNode)) u = 0;
    if (u < 0) return 0;
    if (u > 0) { writes++; mine |= ids[k] == w; }
  }
  return writes == 1 && mine;
}
/* The value constant read `node` names at the call's point (CtEnv.self_const):
   the one write of the entity the read names (const_key_at, const_writes_head),
   final (elab_const_write_final) and complete before the point
   (elab_const_slot_present_at), whose value the evaluator computes (a
   literal, or a read-only method's answer on a constant resolved in turn:
   `RESERVED_PARAMETERS_COMPAT.keys`, `%w[a b].freeze`) by core methods the
   program leaves as they are (ct_macro_core_changed), and whose object no
   use of the program's that may run before the call changes
   (ct_const_only_read). A constant holding a class, or one the record does
   not settle at the point, stays a name. */
static int ct_macro_const(void *host, int node, Mv *out) {
  CtMacroHost *m = host;
  Compiler *c = m->c;
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, node, "name"), *key = name && m->h && m->cdepth < 8 ? const_key_at(c, node) : NULL;
  int w = key ? const_writes_head(c, key) : -1;
  if (w < 0 || const_writes_next(c, w) >= 0 || !elab_const_write_final(c, w) ||
      elab_const_slot_present_at(c, key, m->p) != ELAB_YES)
    return 0;
  NodeKind wk = nt_kind(nt, w);
  if (wk != NK_ConstantWriteNode && wk != NK_ConstantPathWriteNode) return 0;
  CtEnv e; memset(&e, 0, sizeof e);
  e.self_const = ct_macro_const; e.host = m;
  m->cdepth++;
  CtVal v;
  int ok = ct_eval(nt, &e, nt_ref(nt, w, "value"), &v) && v.k == CT_VALUE && v.mv.k != MV_UNDEF && !mv_holds_ref(v.mv);
  m->cdepth--;
  /* (a core method the value's computation ran that the program redefines,
     `class Hash; def keys`, would answer otherwise at run time) */
  if (ok) ok = !ct_macro_core_changed(c, m->h, e.ran, e.nran);
  ct_env_free(&e);
  if (!ok) return 0;
  struct CtMacroFacts *f = ct_macro_facts(c, m->h);
  if (!f->cidx) f->cidx = ct_const_idx(nt, f->count);
  CtLoopAt at = { c, m->cls, m->p, f->cidx };
  if (!ct_const_only_read(nt, f->parent, f->count, name, ct_const_cls(v.mv), w,
                          (v.mv.k == MV_ARR || v.mv.k == MV_HASH) && mv_holds_mutable(v.mv), v.mv.k == MV_STR,
                          ((v.mv.k == MV_ARR || v.mv.k == MV_HASH || v.mv.k == MV_STR) && !v.mv.frozen) ||
                          mv_holds_mutable(v.mv), &at))
    return 0;
  *out = v.mv;
  return 1;
}

/* Is self at node id, outside any method, the class or module named n: a statement of its body? */
static int ct_in_body_of(const NodeTable *nt, const struct CtMacroFacts *f, int id, const char *n) {
  if (id >= f->count) return 1;   /* (made since the map was: not told) */
  for (int u = f->parent[id]; u >= 0; u = f->parent[u]) {
    NodeKind k = nt_kind(nt, u);
    if (k == NK_DefNode || k == NK_SingletonClassNode) return 0;
    if (!nt_is_class_or_mod_kind(k)) continue;
    const char *l = scg_const_name(nt, nt_ref(nt, u, "constant_path"));
    return l && sp_streq(l, n);
  }
  return 0;
}
/* What node id says of core class n (CtMacroFacts.core): 1 it binds another constant of the name, 2 it may give the
   class a === of its own (`def Symbol.===`, a `class << Symbol`, a call on the constant that may make one,
   or `class << self` and such a call in the class's body) */
static int ct_core_class_says(const NodeTable *nt, const struct CtMacroFacts *f, int id, const char *n) {
  NodeKind k = nt_kind(nt, id);
  unsigned t = nt_kind_traits(k);
  if (nt_is_class_or_mod_kind(k)) {
    int cp = nt_ref(nt, id, "constant_path");
    const char *l = scg_const_name(nt, cp);
    if (!l || !sp_streq(l, n)) return 0;
    /* (`class Symbol` at the top level reopens it, wherever the file does; one in a class or a module is another) */
    if (nt_kind(nt, cp) != NK_ConstantReadNode || id >= f->count) return 1;
    for (int u = f->parent[id]; u >= 0; u = f->parent[u])
      if (nt_is_class_or_mod_kind(nt_kind(nt, u)) || nt_kind(nt, u) == NK_SingletonClassNode) return 1;
    return 0;
  }
  if ((t & NTK_CONST_SLOT) && (t & NTK_ANY_WRITE)) {
    int tg = nt_ref(nt, id, "target");
    const char *w = nt_str(nt, tg >= 0 ? tg : id, "name");
    return !w || sp_streq(w, n);
  }
  if (k != NK_CallNode && k != NK_DefNode && k != NK_SingletonClassNode) return 0;
  int r = nt_ref(nt, id, k == NK_SingletonClassNode ? "expression" : "receiver");
  const char *m = k == NK_SingletonClassNode ? NULL : nt_str(nt, id, "name");
  if (k == NK_CallNode) {
    if (is_const_set_name(m)) {
      int ac = 0;
      const int *av = nt_call_args(nt, id, &ac);
      const char *w = ac > 0 ? an_literal_name(nt, av[0]) : NULL;
      return w && sp_streq(w, n);
    }
    if (!m || !(is_extend_name(m) || is_define_singleton_method_name(m) || is_send_family(m) || sp_streq(m, "singleton_class") ||
                sp_streq(m, "instance_eval") || sp_streq(m, "instance_exec") || sp_streq(m, "class_eval") || sp_streq(m, "class_exec"))) return 0;
  }
  if (k != NK_DefNode && (r < 0 || nt_kind(nt, r) == NK_SelfNode)) return ct_in_body_of(nt, f, id, n) ? 2 : 0;
  if (r < 0) return 0;
  if (nt_is_const_ref_kind(nt_kind(nt, r))) return sp_streq(nt_str(nt, r, "name"), n) ? 2 : 0;
  return k == NK_DefNode && m && sp_streq(m, "===") && nt_kind(nt, r) == NK_SelfNode ? 2 : 0;
}
/* Is constant read `node` the core class or module of its name (CtEnv.self_core_class)? Not where the program binds
   any other constant of the name, in whatever scope. */
static int ct_macro_core_class(void *host, int node, int eqq) {
  CtMacroHost *m = host;
  const NodeTable *nt = m->c->nt;
  const char *n = nt_str(nt, node, "name");
  if (!n || !m->h || (!is_builtin_class_name(n) && !sp_streq(n, "Comparable") && !sp_streq(n, "Enumerable"))) return 0;
  struct CtMacroFacts *f = ct_macro_facts(m->c, m->h);
  int i = 0;
  while (i < f->ncore && !sp_streq(f->core[i].name, n)) i++;
  if (i == f->ncore) {
    f->core = sp_xrealloc(f->core, sizeof *f->core * (size_t)(i + 1));
    f->core[i].name = sp_xstrdup(n); f->core[i].seen = f->core[i].says = 0;
    f->ncore++;
  }
  for (; f->core[i].seen < nt->count; f->core[i].seen++) f->core[i].says |= ct_core_class_says(nt, f, f->core[i].seen, n);
  return !(f->core[i].says & (eqq ? 3 : 1));
}

/* Does the read `node` of a constant the macro was handed, or a default of
   its (`opt :a, String`, `type: String`), read the same object where the
   call stands, whenever the code there runs (CtEnv.self_const_stays)? A
   builtin class the program writes no constant of the name of, or a
   constant both scopes find at the call's point and nothing else in the
   program writes or removes. A path (`A::B`) is left out. */
static int ct_macro_const_stays(void *host, int node) {
  const CtMacroHost *m = host;
  Compiler *c = m->c;
  const char *nm = nt_kind(c->nt, node) == NK_ConstantReadNode ? nt_str(c->nt, node, "qc_orig_name") : NULL;
  if (!nm && nt_kind(c->nt, node) == NK_ConstantReadNode) nm = nt_str(c->nt, node, "name");
  if (!nm) return 0;
  if (elab_builtin_class_stays(c, nm)) return 1;
  /* (the record places the call and the macros' defs, not what stands in them) */
  const int *par = comp_parent_map(c);
  int site = node;
  while (site >= 0 && site != m->call && nt_kind(c->nt, site) != NK_DefNode) site = par[site];
  if (site < 0 || elab_scopes_hold_builtin_consts(c, site) || elab_scopes_hold_builtin_consts(c, m->call)) return 0;
  const LrDef *at_site = NULL, *at_call = NULL;
  return elab_const_at(c, site, nm, m->p, &at_site) == ELAB_YES && elab_const_at(c, m->call, nm, m->p, &at_call) == ELAB_YES &&
         at_site && at_site == at_call && elab_const_written_only_by(c, nm, at_call);
}

/* The code a macro's effect becomes, read in macro frame `frame` at block
   level lv (the frame's statements are level 0): a define_method's block,
   a statement the evaluator left as written (residual), or the value of a
   local the call's statements write. Its reads of the frame's locals
   become the values the frame holds when the macro returns (a block's,
   which runs after) or when the statement ran (fx's, which runs where it
   stood) -- checked (apply 0), then written on the clone (apply 1) -- or, a String whose
   object the code observes, stay reads of the local, which the call's
   statements write as the macro did (prom). par and gpar are the node's
   parent and grandparent. 0 where the code can't run outside the macro's
   frame. */
typedef struct { const char *name; int frame; char *as; } CtProm;
typedef struct {
  NodeTable *nt; const CtEnv *e; int frame, lexical, residual, value, apply, root;
  const CtFx *fx;
  CtProm *prom; int nprom, cprom;
  Compiler *c; int call;   /* the macro call, where a residual runs (ct_const_reads_alike) */
  /* a define_method a residual's String may have changed the name of: each
     effect's guard, the promoted local it reads and the bytes the run read
     there (ct_str_guarded) */
  struct { int fx; const char *as, *bytes; } *guard; int nguard, cguard;
  int blocks;   /* the `&` arguments that pass the call's block (ct_bind_read): one at most */
  int loops;    /* enclosing While / Until / For depth under b->root (ct_bind_read) */
  const CtFx *each;   /* a define_method or a statement left as written that ran in a loop's block (ct_bind_round), or NULL */
  int body_scope;   /* enclosing class/module or builder block scope node */
  char **tmp_as; int ntmp_as;   /* collision-free names for hidden locals 1..ntmp_as */
} CtBind;

static int ct_tmp_read(const CtEnv *e, int tmp);
/* Does local effect f keep the value its write spells: a write, or a `||=` whose lambda the local takes? The others
   are written as a literal of the value the run knows. */
static int ct_fx_local_code(const NodeTable *nt, const CtFx *f) {
  NodeKind k = nt_kind(nt, f->site);
  return k == NK_LocalVariableWriteNode || (k == NK_LocalVariableOrWriteNode && f->val.k == CT_METHOD);
}
static int ct_frame_body_scope(const NodeTable *nt, int frame) {
  if (frame < 0) return -1;
  if (nt_str(nt, frame, "locals")) return frame;
  int val = nt_ref(nt, frame, "value");
  int blk = val >= 0 ? nt_ref(nt, val, "block") : -1;
  return blk >= 0 && nt_str(nt, blk, "locals") ? blk : frame;
}
/* is nm a local of the enclosing class body, of some frame of e's, the name
   a promoted local is written as, or a hidden local already chosen */
static int ct_local_taken(const CtBind *b, const char *nm) {
  if (b->body_scope >= 0 && nt_scope_slot_of(b->nt, b->body_scope, nm)) return 1;
  for (int f = 0; f < b->e->nframes; f++) if (ct_frame_local(b->e, f, nm)) return 1;
  for (int i = 0; i < b->nprom; i++) if (sp_streq(b->prom[i].as, nm)) return 1;
  for (int i = 0; i < b->ntmp_as; i++) if (b->tmp_as[i] && sp_streq(b->tmp_as[i], nm)) return 1;
  return 0;
}

static int ct_block_closed(const NodeTable *nt, int node, int lv);
/* May frame local l, named nm, be written in the call's statements, so
   the code reads the object there: a statement the run followed wrote
   it, once. The statements of one call share their locals, so a local of
   another frame's name is written under a name of its own (as). */
static int ct_promote(CtBind *b, const CtLocal *l, const char *nm) {
  int other = 0;
  for (int i = 0; i < b->nprom; i++) {
    if (b->prom[i].frame == b->frame && sp_streq(b->prom[i].name, nm)) return 1;
    other |= sp_streq(b->prom[i].name, nm);
  }
  /* (a write in a branch the run took, `mode = m.to_s unless m.nil?`, is an
     effect as one of the body's own statements is; one the run undid is not) */
  int top = 0;
  for (int i = 0; l->wr >= 0 && i < b->e->nfx && !top; i++)
    top = b->e->fx[i].k == CT_FX_LOCAL && b->e->fx[i].frame == b->frame && b->e->fx[i].site == l->wr;
  /* a parameter holding an Array or a Hash the kept code reads, or a String
     no one else holds: the call's statements write it once, as a literal of
     its values (ct_param_holder) */
  if (!top && l->wr < 0 && l->v.k == CT_VALUE &&
      (l->v.mv.k == MV_REF || ((l->v.mv.k == MV_ARR || l->v.mv.k == MV_HASH) && ct_spellable(b->e, NULL, l->v)) || (l->v.mv.k == MV_STR && !l->v.mv.frozen)))
    for (int i = 0; i < b->e->nfx && !top; i++)
      top = b->e->fx[i].k == CT_FX_LOCAL && b->e->fx[i].frame == b->frame && sp_streq(b->e->fx[i].name, nm) &&
            nt_kind(b->nt, b->e->fx[i].site) != NK_LocalVariableWriteNode;
  /* the block parameter, holding the call's block literal: written once as `proc { ... }` of it, where the block
     may move there (ct_bind_read) and no other statement takes it */
  if (l->wr < 0 && l->v.k == CT_BLOCK) {
    if (b->blocks || !ct_block_closed(b->nt, l->v.node, 0) || an_user_method_kinds(b->c, "proc")) return 0;
    for (int i = 0; i < b->e->nfx && !top; i++)
      top = b->e->fx[i].k == CT_FX_LOCAL && b->e->fx[i].frame == b->frame && b->e->fx[i].val.k == CT_BLOCK && sp_streq(b->e->fx[i].name, nm);
    b->blocks += top;
  }
  if (!top) return 0;
  /* (a value written anew at a `<<` is spelled from the run's; and one a class variable shares through its hidden
     local is that object, which a literal is not) */
  for (int i = 0; i < b->e->nfx; i++) {
    const CtFx *f = &b->e->fx[i];
    if (f->k != CT_FX_LOCAL || f->frame != b->frame || !sp_streq(f->name, nm)) continue;
    if (ct_tmp_read(b->e, f->val.tmp) || (b->e->more && !ct_fx_local_code(b->nt, f) &&
                                         f->val.k != CT_BLOCK && (f->val.k != CT_VALUE || !ct_spellable(b->e, NULL, f->val)))) return 0;
  }
  if (b->nprom == b->cprom) {
    b->cprom = b->cprom ? b->cprom * 2 : 8;
    b->prom = sp_xrealloc(b->prom, sizeof *b->prom * (size_t)b->cprom);
  }
  char *as = NULL;
  for (int k = 1; !as || ct_local_taken(b, as); k++) {
    free(as);
    size_t n = strlen(nm) + 24;
    as = sp_xmalloc(n);
    if (other) snprintf(as, n, "%s_%d", nm, k);
    else snprintf(as, n, "%s", nm);
    if (!other) break;
  }
  b->prom[b->nprom].name = l->name;
  b->prom[b->nprom].frame = b->frame;
  b->prom[b->nprom++].as = as;
  return 1;
}

/* the name frame's local nm is written as in the call's statements, or
   NULL when it is not promoted */
static const char *ct_promoted(const CtBind *b, int frame, const char *nm) {
  for (int i = 0; i < b->nprom; i++) if (b->prom[i].frame == frame && sp_streq(b->prom[i].name, nm)) return b->prom[i].as;
  return NULL;
}

/* Spells local read or write id as the promoted local `as`: a local of the class body's own, whatever name the macro's
   frame wrote it by (a `*rest` the def assigns is one of another name there, desugar_rest_param_writes_at) */
static void ct_prom_spell(NodeTable *nt, int id, const char *as) {
  nt_node_set_str(nt, id, "name", as);
  if (nt_str(nt, id, "wname")) nt_node_set_str(nt, id, "wname", as);
}

/* Does node id read a local named nm, anywhere under it? */
static NtWalkAction ct_reads_name_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  return (nt_kind(nt, id) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, id, "name"), (const char *)ud))
         ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_reads_name(const NodeTable *nt, int id, const char *nm) {
  return nt_walk_preorder(nt, id, ct_reads_name_cb, (void *)nm);
}
/* Does value m hold String object str: m itself, or an element of an
   Array or a Hash it holds (`box = [fk]`)? Past a depth or a number of
   containers visited (an Array may hold one Array many times), it may. */
#define CT_HOLDS_BUDGET 4096
static int ct_mv_holds_str(const Mv *m, const char *str, int depth, int *budget) {
  if (m->k == MV_STR) return m->s == str;
  if (m->k != MV_ARR && m->k != MV_HASH) return 0;
  if (depth > 16 || --*budget < 0) return 1;
  int n = m->k == MV_HASH ? 2 * m->n : m->n;
  for (int i = 0; i < n; i++) if (ct_mv_holds_str(&m->a[i], str, depth + 1, budget)) return 1;
  return 0;
}
static int ct_locals_hold(const NodeTable *nt, int node, const char *str, const CtLocal *loc, int n, const char *but) {
  for (int i = 0; i < n; i++) {
    int budget = CT_HOLDS_BUDGET;
    if (loc[i].v.k == CT_VALUE && !(but && sp_streq(loc[i].name, but)) && ct_reads_name(nt, node, loc[i].name) &&
        ct_mv_holds_str(&loc[i].v.mv, str, 0, &budget))
      return 1;
  }
  return 0;
}
/* Does node read, anywhere under it, a local but nm that held String
   object str (as ct_reads_holder asks)? */
static int ct_reads_other_holder(const NodeTable *nt, int node, const char *nm, const char *str, const CtFx *r,
                                 const CtFrame *fr) {
  return ct_locals_hold(nt, node, str, r->snap, r->nsnap, nm) || ct_locals_hold(nt, node, str, fr->loc, fr->nloc, nm);
}
/* Does node read, anywhere under it, local nm or a local that held String
   object str: where the residual r ran (r's snapshot of the frame's
   locals), or when the run left the frame (fr's locals) -- an effect keeps
   no snapshot of its own */
static int ct_reads_holder(const NodeTable *nt, int node, const char *nm, const char *str, const CtFx *r,
                           const CtFrame *fr) {
  if (ct_reads_name(nt, node, nm)) return 1;
  return str && ct_reads_other_holder(nt, node, nm, str, r, fr);
}
/* Does node id read any local? */
static NtWalkAction ct_reads_local_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_kind(nt, id) == NK_LocalVariableReadNode ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
/* Does node `want` stand in a block under node id (in: id is in one)? */
static int ct_in_block(const NodeTable *nt, int id, int want, int in) {
  if (id == want) return in;
  if (id < 0) return 0;
  in |= nt_is_block_kind(nt_kind(nt, id)) != 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (ct_in_block(nt, _ch, want, in)) return 1; }
  return 0;
}
/* Does call `id` of frame fr's def stand in a loop's block and read a local
   there? One may be the block's parameter, any element of what the loop
   runs over (`box.each { |z| attr_accessor z }`), which the frame's locals
   do not say. */
static int ct_reads_in_loop(const NodeTable *nt, int id, const CtFrame *fr) {
  return nt_walk_preorder(nt, id, ct_reads_local_cb, NULL) && ct_in_block(nt, nt_ref(nt, fr->def, "body"), id, 0);
}
/* Does node id read the bytes of local nm the run knew, where a residual is
   written: an interpolation of the local itself (`"#{fk}"`), which
   ct_bind_read writes as a literal? Any other read of a String reads the
   local, as it stands where the residual runs. */
static int ct_reads_bytes(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  if (nt_kind(nt, id) == NK_EmbeddedStatementsNode) {
    int n = 0, st = nt_ref(nt, id, "statements");
    const int *v = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, v[i]) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, v[i], "name"), nm)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (ct_reads_bytes(nt, _ch, nm)) return 1; }
  return 0;
}
/* May one of self's instance variables have held String object str while
   the run went on? */
static int ct_ivars_hold(const CtEnv *e, const char *str) {
  if (e->ivar_lost) return 1;
  for (int i = 0; i < e->nivar; i++) {
    int budget = CT_HOLDS_BUDGET;
    if (e->ivar[i].v.k == CT_VALUE && ct_mv_holds_str(&e->ivar[i].v.mv, str, 0, &budget)) return 1;
  }
  for (int i = 0; i < e->nlost; i++) {
    int budget = CT_HOLDS_BUDGET;
    if (ct_mv_holds_str(&e->lost[i].mv, str, 0, &budget)) return 1;
  }
  return 0;
}
/* Does node id read an instance variable? */
static NtWalkAction ct_reads_ivar_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_kind(nt, id) == NK_InstanceVariableReadNode ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_reads_ivar(const NodeTable *nt, int id) { return nt_walk_preorder(nt, id, ct_reads_ivar_cb, NULL); }
/* Is call `id` a statement of statements node st, or of a branch of an
   `if` or `unless` that is one: its value is dropped, or is the body's? */
static int ct_is_statement_of(const NodeTable *nt, int st, int id) {
  int n = 0;
  if (nt_kind(nt, st) == NK_ElseNode) st = nt_ref(nt, st, "statements");
  const int *v = nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    int s = v[i];
    if (s == id) return 1;
    while (nt_kind(nt, s) == NK_IfNode || nt_kind(nt, s) == NK_UnlessNode) {
      int el = nt_ref(nt, s, nt_kind(nt, s) == NK_IfNode ? "subsequent" : "else_clause");
      if (ct_is_statement_of(nt, nt_ref(nt, s, "statements"), id)) return 1;
      if (nt_kind(nt, el) == NK_ElseNode && ct_is_statement_of(nt, el, id)) return 1;
      s = el;
    }
  }
  return 0;
}
/* May local read `id`, in a call of frame fr's that entered another frame,
   have read String str there? fr's locals are as its body left them: one
   written over since (a parameter written, or a local written twice), or
   not listed (a block's own), does not say what the call read. */
typedef struct { const CtFrame *fr; const char *str; } CtPassed;
static NtWalkAction ct_passed_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  const CtPassed *q = ud;
  if (nt_kind(nt, id) != NK_LocalVariableReadNode) return NT_WALK_CONTINUE;
  const char *nm = nt_str(nt, id, "name");
  for (int i = 0; i < q->fr->nloc; i++) {
    const CtLocal *l = &q->fr->loc[i];
    if (!sp_streq(l->name, nm)) continue;
    int budget = CT_HOLDS_BUDGET;
    return l->nw > 1 || l->v.k != CT_VALUE || ct_mv_holds_str(&l->v.mv, q->str, 0, &budget) ||
           (l->nw == 1 && nt_param_binds(nt, nt_ref(nt, q->fr->def, "parameters"), nm))
           ? NT_WALK_STOP : NT_WALK_CONTINUE;
  }
  return NT_WALK_STOP;
}
/* Is frame f frame `up`, or entered from it? */
static int ct_frame_under(const CtEnv *e, int f, int up) {
  while (f >= 0 && f != up) f = e->frames[f].parent;
  return f >= 0;
}
/* May an effect of frame `to`, which frame `from` had left when it ran,
   have read String str that a local of from's held? Each call from there up
   to the frame both run under may have passed it in, or handed its value
   on; an instance variable may hold it (the caller asks). */
static int ct_str_leaves(const CtBind *b, int from, int to, const char *str) {
  const CtEnv *e = b->e;
  while (!ct_frame_under(e, to, from)) {
    int up = e->frames[from].parent, call = e->frames[from].call;
    if (up < 0) return 1;
    CtPassed q = { &e->frames[up], str };
    if (!ct_is_statement_of(b->nt, nt_ref(b->nt, q.fr->def, "body"), call) ||
        nt_walk_preorder(b->nt, call, ct_passed_cb, &q)) return 1;
    from = up;
  }
  return 0;
}
typedef struct { const CtFx *f; const char *str, *own; } CtRoundRead;
static NtWalkAction ct_round_object_cb(const NodeTable *nt, int id, int depth, void *ud) {
  const CtFx *f = ((CtRoundRead *)ud)->f;
  const char *str = ((CtRoundRead *)ud)->str, *own = ((CtRoundRead *)ud)->own;
  (void)depth;
  if (nt_is_block_kind(nt_kind(nt, id))) return NT_WALK_STOP;   /* (its parameters may have the names) */
  if (nt_kind(nt, id) != NK_LocalVariableReadNode) return NT_WALK_CONTINUE;
  const char *nm = nt_str(nt, id, "name");
  for (int i = 0; nm && i < f->nround; i++) {
    MvKind k = f->round[i].v.k;
    if (sp_streq(f->round[i].name, nm))
      return !f->round[i].lost && (k == MV_NIL || k == MV_TRUE || k == MV_FALSE || k == MV_INT || k == MV_SYM || k == MV_FLT || (k == MV_STR && str && (f->round[i].v.s != str || (own && sp_streq(own, nm))))) ? NT_WALK_CONTINUE : NT_WALK_STOP;
  }
  return NT_WALK_STOP;
}
/* Does node id of effect f, which ran in a loop's block, read a local that
   may be, or hold, String object str (NULL: any) there, other than local own? */
static int ct_round_reads_object(const CtBind *b, const CtFx *f, int id, const char *str, const char *own) {
  CtRoundRead r = { f, str, own };
  return id >= 0 && nt_walk_preorder(b->nt, id, ct_round_object_cb, &r);
}
/* May effect f, which the run made after residual b->fx, have read the
   bytes of String str the residual read through local nm -- through the
   local, or through another that held the same object (`g = fk`, `box =
   [fk]`)? Not a define_method's block, which reads the local itself where
   it runs, as a promoted local: its arguments are what the run read, kept
   in dm_args where the walk made the call the refusal stand-in. Not a
   later residual that reads the local itself (direct: nm holds str, not a
   container of it), which is written as a read of the promoted local too.
   An effect of a frame the run entered after the residual may have read
   what the call that entered it passed, or an instance variable; one of a
   frame the residual's was entered from, what left the residual's
   (ct_str_leaves). */
static int ct_fx_reads_str(const CtBind *b, const CtFx *f, const char *nm, const char *str, int direct) {
  const CtEnv *e = b->e;
  const CtFrame *fr = &e->frames[b->fx->frame];
  if (f->frame != b->fx->frame) {
    int at = f->frame;
    while (at >= 0 && e->frames[at].parent != b->fx->frame) at = e->frames[at].parent;
    if (!str || ct_ivars_hold(e, str)) return 1;
    if (at < 0) return ct_str_leaves(b, b->fx->frame, f->frame, str);
    int call = e->frames[at].call;
    return ct_reads_holder(b->nt, call, nm, str, b->fx, fr) || ct_reads_in_loop(b->nt, call, fr);
  }
  if (f->k == CT_FX_RESIDUAL && f->loops && ct_round_reads_object(b, f, f->site, str, nm)) return 1;
  if (f->k == CT_FX_DEFINE_METHOD) {
    int da = nt_int(b->nt, f->site, "define_method_name", 0) == 1 ? (int)nt_int(b->nt, f->site, "dm_args", -1)
                                                                  : nt_ref(b->nt, f->site, "arguments");
    /* (a loop's parameter may be the String) */
    if (f->loops && ct_round_reads_object(b, f, da, str, NULL)) return 1;
    return ct_reads_holder(b->nt, da, nm, str, b->fx, fr) || (ct_reads_ivar(b->nt, da) && (!str || ct_ivars_hold(e, str)));
  }
  /* (a residual reads the variable itself where it runs, but for a send's name the run spelled) */
  if (f->k != CT_FX_RESIDUAL && ct_reads_ivar(b->nt, f->site) && (!str || ct_ivars_hold(e, str))) return 1;
  for (int i = 0; i < f->nfold; i++)
    if (ct_reads_ivar(b->nt, f->fold[i]) && (!str || ct_ivars_hold(e, str))) return 1;
  if (f->k == CT_FX_ATTR && ct_reads_in_loop(b->nt, f->site, fr)) return 1;
  if (!ct_reads_holder(b->nt, f->site, nm, str, b->fx, fr)) return 0;
  if (f->k != CT_FX_RESIDUAL || !direct || !str || ct_reads_bytes(b->nt, f->site, nm)) return 1;
  for (int i = 0; i < f->nfold; i++) if (ct_reads_name(b->nt, f->fold[i], nm)) return 1;
  return ct_reads_other_holder(b->nt, f->site, nm, str, b->fx, fr);
}
/* A residual hands a String local on to code that runs where it stands,
   which may change it (`keep(fk)`, a method of the program's that appends
   to its argument): the run went on reading the bytes it held. May an
   effect the run made after the residual have read them
   (ct_fx_reads_str)? Then the residual can't share it. */
static int ct_read_str_after(const CtBind *b, const char *nm, const char *str, int direct) {
  const CtEnv *e = b->e;
  int at = b->fx ? (int)(b->fx - e->fx) : -1;
  if (at < 0 || at >= e->nfx) return 1;
  for (int g = at + 1; g < e->nfx; g++) if (ct_fx_reads_str(b, &e->fx[g], nm, str, direct)) return 1;
  return 0;
}
static int ct_read_after(const CtBind *b, const char *nm) {
  const CtEnv *e = b->e;
  int at = b->fx ? (int)(b->fx - e->fx) : -1;
  if (at < 0 || at >= e->nfx) return 1;
  /* (the object the residual reads: the local as it stood where it ran) */
  const CtLocal *l = ct_frame_local(e, b->fx->frame, nm);
  int li = l ? (int)(l - e->frames[b->fx->frame].loc) : -1;
  const CtVal *rv = li >= 0 && li < b->fx->nsnap ? &b->fx->snap[li].v : NULL;
  return ct_read_str_after(b, nm, rv && rv->k == CT_VALUE && rv->mv.k == MV_STR ? rv->mv.s : NULL, 1);
}
/* The effects after residual b->fx that read String local nm, which
   ct_read_after found: may each be checked where it runs instead? One is
   a define_method named by the local itself or by an interpolation of it
   (`define_method(fk)`, `define_method("#{fk}=")`, its other argument a
   lambda body at most), in the residual's frame. The run
   defined the method by the bytes it held; where the method is defined,
   the statement before it checks that the local still holds them, and
   raises NotImplementedError if a statement left as written changed
   them (one that hands the String to code the run does not follow; one
   that changes the local itself, ct_changes_local, is refused). Another read -- through another local holding the String, a
   local write or an argument computed from it, a frame entered after the
   residual -- may not be. record: note each guard (b->guard). */
/* does statement node id change local nm where the compiler sees it: a
   write of it, or a call on it of a method that is not read-only (`s <<
   "y"`, `s.upcase!`), or one with a block */
static int ct_changes_local(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) return 0;
  if ((k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
       k == NK_LocalVariableAndWriteNode || k == NK_LocalVariableTargetNode) && sp_streq(nt_str(nt, id, "name"), nm))
    return 1;
  if (k == NK_CallNode) {
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, rv, "name"), nm) &&
        (!ct_readonly_call(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0))
      return 1;
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) if (ct_changes_local(nt, nt_ref_at(nt, id, i), nm)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) if (ct_changes_local(nt, v[j], nm)) return 1;
  }
  return 0;
}
/* The class or module node whose methods a def or a receiverless call at
   node id defines or runs in: -1 at the top level (Object's), -2 when it
   cannot say (inside a block, which a class_eval, Class.new or refine may
   run in another class, or a `class << x`). */
static int ct_lexical_owner(const NodeTable *nt, const int *par, int id) {
  for (int x = par[id]; x >= 0; x = par[x]) {
    NodeKind k = nt_kind(nt, x);
    if (k == NK_ClassNode || k == NK_ModuleNode) return x;
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode) return -2;
  }
  return -1;
}
/* The last name of a constant (Foo, A::Foo), or NULL for other nodes */
static const char *ct_const_leaf(const NodeTable *nt, int id) {
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NONE;
  return k == NK_ConstantReadNode || k == NK_ConstantPathNode ? nt_str(nt, id, "name") : NULL;
}
#define CT_STR_OWNERS_MAX 64
static int ct_owner_in(const char *const *set, int n, const char *w) {
  for (int i = 0; i < n; i++) if (sp_streq(set[i], w)) return 1;
  return 0;
}
/* May constant name w (a last name) hold a class or module a `class` or
   `module` body does not open: does the program write a constant of the
   name otherwise (`Alias = Mod`, `A::B = Mod`, a const_set of it)? 1 too
   for a const_set of a name it cannot read. */
static int ct_const_may_alias(const NodeTable *nt, const char *w) {
  int nk = 0;
  const NodeKind *ck = elab_const_write_kinds(&nk);
  for (int i = 0; i < nk; i++) {
    if (ck[i] == NK_ClassNode || ck[i] == NK_ModuleNode) continue;
    NT_FOREACH_KIND(nt, ck[i], n) {
      const char *a = nt_str(nt, n, "name");
      int t = nt_ref(nt, n, "target");
      if (!a && t >= 0) a = nt_str(nt, t, "name");
      if (!a || sp_streq(a, w)) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int ac = 0, used = 0;
    const char *sm = call_sent_name(nt, n, &used);
    if (!sm || !is_const_set_name(sm)) continue;
    const int *av = call_args(nt, n, &ac);
    const char *a = used < ac ? vis_arg_name(nt, av[used]) : NULL;
    if (!a || sp_streq(a, w)) return 1;
  }
  return 0;
}
/* May a def of `==` or `!=` in the program be a method a String answers?
   One is, written in a class or module of a name String's ancestors may
   have: String, Comparable, Object, Kernel or BasicObject themselves, or
   a module an include, prepend or extend may put among them -- one of
   those names, self in one, the top level, or a receiver it cannot read,
   given a constant (the names gathered until none is added). Any other
   def, or a mixin of a module it cannot read, says yes. A name stands for
   any constant of that last name (A::String as well as String); one that
   may name another class or module (ct_const_may_alias) is taken as any:
   a receiver or a reopened class of it as one of those names, a module
   mixed in by it or a def in it as yes. */
static int ct_def_may_reach_str(const NodeTable *nt) {
  const int *par = nt_parents((NodeTable *)nt);
  const char *set[CT_STR_OWNERS_MAX] = { "String", "Comparable", "Object", "Kernel", "BasicObject" };
  int ns = 5;
  for (int grew = 1; grew;) {
    grew = 0;
    NT_FOREACH_KIND(nt, NK_CallNode, n) {
      int ac = 0, used = 0;
      const char *m = call_sent_name(nt, n, &used);
      if (!m || !(sp_streq(m, "include") || sp_streq(m, "prepend") || sp_streq(m, "extend"))) continue;
      int rv = nt_ref(nt, n, "receiver"), to = 1;
      if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) {
        const char *w = ct_const_leaf(nt, rv);
        to = !w || ct_owner_in(set, ns, w) || ct_const_may_alias(nt, w);
      } else {
        int o = ct_lexical_owner(nt, par, n);
        const char *w = o >= 0 ? ct_const_leaf(nt, nt_ref(nt, o, "constant_path")) : NULL;
        to = o < 0 || !w || ct_owner_in(set, ns, w) || ct_const_may_alias(nt, w);
      }
      if (!to) continue;
      const int *av = call_args(nt, n, &ac);
      for (int i = used; i < ac; i++) {
        const char *w = ct_const_leaf(nt, av[i]);
        if (!w || ns == CT_STR_OWNERS_MAX || ct_const_may_alias(nt, w)) return 1;
        if (!ct_owner_in(set, ns, w)) set[ns++] = w, grew = 1;
      }
    }
  }
  NT_FOREACH_KIND(nt, NK_DefNode, n) {
    const char *nm = nt_str(nt, n, "name");
    if (!sp_streq(nm, "==") && !sp_streq(nm, "!=")) continue;
    int o = ct_lexical_owner(nt, par, n);
    const char *w = o >= 0 ? ct_const_leaf(nt, nt_ref(nt, o, "constant_path")) : NULL;
    if (nt_ref(nt, n, "receiver") >= 0 || !w || ct_owner_in(set, ns, w) || ct_const_may_alias(nt, w)) return 1;
  }
  return 0;
}
/* May the guard's `raise NotImplementedError, ...` in a class body run
   something else: a method of the program's named raise, which the class
   (self there) may answer -- a def of the name anywhere, a Symbol or String
   spelling it (an alias, a define_singleton_method, a send), a
   define_singleton_method of a name the program computes, or a send of
   such a name that may be one (elab_send_names_nothing) -- or a constant
   of its own named NotImplementedError, which the body's lookup may find
   first (written, or a const_set of the name or of one it cannot read)?
   Or may its `!=` on the String not be String's: an alias or Symbol of
   `!=` or `==` (String#!= answers by `==`), or a def of one a String may
   answer (ct_def_may_reach_str)? (define_method makes instance methods,
   which a class body's receiverless call does not reach.) */
static int ct_guard_may_misfire(Compiler *c) {
  const NodeTable *nt = c->nt;
  static const char *const own[] = { "raise", "!=", "==" };
  for (int i = 0; i < 3; i++) if (elab_name_spelled(c, own[i], -1, 0)) return 1;
  int str_defs = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, n) {
    if (sp_streq(nt_str(nt, n, "name"), own[0])) return 1;
    str_defs |= sp_streq(nt_str(nt, n, "name"), own[1]) || sp_streq(nt_str(nt, n, "name"), own[2]);
  }
  if (str_defs && ct_def_may_reach_str(nt)) return 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, n) {
    const char *a = vis_arg_name(nt, nt_ref(nt, n, "new_name"));
    if (!a) return 1;
    for (int i = 0; i < 3; i++) if (sp_streq(a, own[i])) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    int ac = 0, used = 0;
    const int *av = call_args(nt, n, &ac);
    const char *m = nt_str(nt, n, "name"), *sm = call_sent_name(nt, n, &used);
    if (m && (is_define_singleton_method_name(m) || (is_send_family(m) && !elab_send_names_nothing(nt, n))) &&
        (ac < 1 || !vis_arg_name(nt, av[0])))
      return 1;
    if (sm && is_const_set_name(sm)) {
      const char *w = used < ac ? vis_arg_name(nt, av[used]) : NULL;
      if (!w || sp_streq(w, "NotImplementedError")) return 1;
    }
  }
  int nk = 0;
  const NodeKind *ck = elab_const_write_kinds(&nk);
  for (int i = 0; i < nk; i++)
    NT_FOREACH_KIND(nt, ck[i], n) {
      const char *w = nt_str(nt, n, "name");
      int t = nt_ref(nt, n, ck[i] == NK_ClassNode || ck[i] == NK_ModuleNode ? "constant_path" : "target");
      if (!w && t >= 0) w = nt_str(nt, t, "name");
      if (!w || sp_streq(w, "NotImplementedError")) return 1;
    }
  return 0;
}
/* Is node id, a define_method's name, local nm itself, or a String or
   Symbol interpolating locals alone, nm among them? */
static int ct_name_spells(const NodeTable *nt, int id, const char *nm) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LocalVariableReadNode) return nt_int(nt, id, "depth", 0) == 0 && sp_streq(nt_str(nt, id, "name"), nm);
  if (k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) return 0;
  int n = 0, found = 0;
  const int *v = nt_arr(nt, id, "parts", &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, v[i]) == NK_StringNode) continue;
    if (nt_kind(nt, v[i]) != NK_EmbeddedStatementsNode) return 0;
    int sn = 0, st = nt_ref(nt, v[i], "statements");
    const int *sv = st >= 0 ? nt_arr(nt, st, "body", &sn) : NULL;
    if (sn != 1 || nt_kind(nt, sv[0]) != NK_LocalVariableReadNode || nt_int(nt, sv[0], "depth", 0) != 0) return 0;
    found |= sp_streq(nt_str(nt, sv[0], "name"), nm);
  }
  return found;
}
static int ct_str_guarded(CtBind *b, const char *nm, int record) {
  const CtEnv *e = b->e;
  const NodeTable *nt = b->nt;
  if (ct_guard_may_misfire(b->c)) return 0;
  /* (a residual that changes the local itself is sure to: refused where
     it is written, not raised where it runs) */
  if (b->fx && ct_changes_local(nt, b->fx->site, nm)) return 0;
  int at = b->fx ? (int)(b->fx - e->fx) : -1;
  const CtLocal *l = at >= 0 && at < e->nfx ? ct_frame_local(e, b->fx->frame, nm) : NULL;
  int li = l ? (int)(l - e->frames[b->fx->frame].loc) : -1;
  const CtVal *rv = li >= 0 && li < b->fx->nsnap ? &b->fx->snap[li].v : NULL;
  if (!rv || rv->k != CT_VALUE || rv->mv.k != MV_STR) return 0;
  const char *str = rv->mv.s;
  /* (a define_method after the local is written again names a method by
     what it holds then, which the guard would not compare) */
  int rewritten = 0;
  for (int g = at + 1; g < e->nfx; g++) {
    const CtFx *f = &e->fx[g];
    int reads = ct_fx_reads_str(b, f, nm, str, 1);
    if (f->k == CT_FX_LOCAL && f->frame == b->fx->frame && sp_streq(f->name, nm)) {
      /* (a write that reads the String takes its bytes as the residual
         may have left them) */
      if (reads) return 0;
      rewritten = 1;
      continue;
    }
    if (!reads) continue;
    if (f->k != CT_FX_DEFINE_METHOD || f->loops || f->frame != b->fx->frame || rewritten) return 0;
    int da = nt_int(nt, f->site, "define_method_name", 0) == 1 ? (int)nt_int(nt, f->site, "dm_args", -1)
                                                               : nt_ref(nt, f->site, "arguments");
    int an = 0;
    const int *av = da >= 0 ? nt_arr(nt, da, "arguments", &an) : NULL;
    if (an < 1 || an > 1 + f->lam || !ct_name_spells(nt, av[0], nm) || !f->name || strlen(str) != rv->mv.slen ||
        ct_reads_other_holder(nt, av[0], nm, str, b->fx, &e->frames[b->fx->frame]))
      return 0;
    if (!record) continue;
    const char *as = ct_promoted(b, b->frame, nm);
    int dup = 0;
    for (int i = 0; i < b->nguard && !dup; i++) dup = b->guard[i].fx == g && sp_streq(b->guard[i].as, as);
    if (dup) continue;
    if (b->nguard == b->cguard) {
      b->cguard = b->cguard ? b->cguard * 2 : 4;
      b->guard = sp_xrealloc(b->guard, sizeof *b->guard * (size_t)b->cguard);
    }
    b->guard[b->nguard].fx = g;
    b->guard[b->nguard].bytes = str;
    b->guard[b->nguard++].as = as;
  }
  return 1;
}
/* A residual that reads an Array or a Hash local hands on the Strings in
   it too (`grow(box[0])`, `grow_all(box)`, `grow(h[:k])`), which the code
   may change where it runs. May an effect after the residual have read
   one of them -- through the container's local, or through a local that
   held the same String (`fk`)? A frozen literal's String can't change.
   Past a depth or a number of containers visited, it may. */
static int ct_container_read_after(const CtBind *b, const char *nm, const Mv *m, int depth, int *budget) {
  if (m->k == MV_STR) return !(m->frozen && m->lit) && ct_read_str_after(b, nm, m->s, 0);
  if (m->k != MV_ARR && m->k != MV_HASH) return 0;
  if (depth > 16 || --*budget < 0) return 1;
  int n = m->k == MV_HASH ? 2 * m->n : m->n;
  for (int i = 0; i < n; i++) if (ct_container_read_after(b, nm, &m->a[i], depth + 1, budget)) return 1;
  return 0;
}

/* Does block literal node, at block level lv (0 outside it, 1 in it),
   read or write no local outside it: none of the class body's? The macro
   form's statements stand in a scope of their own (host_splice), which
   holds none of the body's locals. A def inside keeps its own locals; its
   receiver is read where the def stands. A break at the block's own level
   ends the macro call, which the moved block no longer stands in */
static int ct_block_closed(const NodeTable *nt, int node, int lv) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return ct_block_closed(nt, nt_ref(nt, node, "receiver"), lv);
  if (k == NK_BreakNode && lv == 1) return 0;
  if ((k == NK_LocalVariableReadNode || nt_is_lvar_write_kind(k) || k == NK_LocalVariableTargetNode) &&
      nt_int(nt, node, "depth", 0) >= lv) return 0;
  if (k == NK_DefinedNode || (k == NK_CallNode && (nt_name_has(nt, node, BN_LOCAL_REFLECTION) ||
                                                  nt_name_is(nt, node, SYM_BLOCK_GIVEN_P))))
    return 0;
  if (k == NK_YieldNode || k == NK_ForwardingSuperNode || k == NK_SuperNode) return 0;
  int inner = lv + (nt_is_block_kind(k) != 0);
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (!ct_block_closed(nt, _ch, inner)) return 0; }
  return 1;
}

/* Local read id becomes the literal of value mv (arr: an Array's, a new one of its elements), where it stood */
static void ct_write_literal(CtBind *b, int id, Mv mv, int arr) {
  NodeTable *nt = b->nt;
  long long line = nt_int(nt, id, "node_line", -1), file = nt_int(nt, id, "node_file", -1), col = nt_int(nt, id, "node_col", -1);
  if (arr) {
    int *el = sp_xmalloc(sizeof(int) * ((size_t)mv.n + 1));
    for (int i = 0; i < mv.n; i++) {
      CtVal x; memset(&x, 0, sizeof x); x.mv = mv.a[i];
      el[i] = ct_value_node(nt, b->e, x);
    }
    nt_node_reset(nt, id, "ArrayNode");
    nt_node_set_arr(nt, id, "elements", el, mv.n);
    free(el);
  }
  else nt_node_reset(nt, id, mv.k == MV_NIL ? "NilNode" : mv.k == MV_TRUE ? "TrueNode" : mv.k == MV_FALSE ? "FalseNode" :
                            mv.k == MV_INT ? "IntegerNode" : mv.k == MV_FLT ? "FloatNode" : mv.k == MV_SYM ? "SymbolNode" : "StringNode");
  if (mv.k == MV_INT) nt_node_set_int(nt, id, "value", mv.i);
  if (mv.k == MV_SYM) nt_node_set_str(nt, id, "value", mv.s);
  if (mv.k == MV_FLT) nt_put_content(nt, id, mv.s);
  if (mv.k == MV_STR) { nt_node_set_str(nt, id, "content", mv.s); if (mv.frozen) nt_node_set_int(nt, id, "fzl", 1); }
  if (line >= 0) nt_node_set_int(nt, id, "node_line", line);
  if (file >= 0) nt_node_set_int(nt, id, "node_file", file);
  if (col >= 0) nt_node_set_int(nt, id, "node_col", col);
}
static const char *ct_hidden_name(CtBind *b, int tmp);
static int ct_str_exposed(const CtEnv *e, const char *s);
/* Local read id becomes a read of the constant that read cr names */
static void ct_write_const(NodeTable *nt, int id, int cr) {
  const char *cn = nt_str(nt, cr, "qc_orig_name");
  if (!cn) cn = nt_str(nt, cr, "name");
  nt_node_reset_keep_loc(nt, id, "ConstantReadNode");
  nt_node_set_str(nt, id, "name", cn);
}
/* The kept block of define_method b->each reads local id of a loop's block it ran in: the value of that round, which
   no later statement of the round wrote (ct_fx_round). One a literal spells: no String but a frozen literal's, or
   one interpolated that no statement left as written holds, and no Array or Hash. */
static int ct_bind_round(CtBind *b, int id, int lv, int par, int gpar) {
  const NodeTable *nt = b->nt;
  const char *nm = nt_str(nt, id, "name");
  const CtRound *r = NULL;
  for (int i = 0; nm && i < b->each->nround && !r; i++) if (sp_streq(b->each->round[i].name, nm)) r = &b->each->round[i];
  /* (a statement runs there, but for a block in it) */
  if (!r || ((!b->residual || lv > 0) && (r->lost || !r->done)) || nt_kind(nt, par) == NK_DefinedNode || nt_kind(nt, par) == NK_BlockArgumentNode) return 0;
  if (r->v.k == MV_REF && r->v.i > 0 && nt_kind(nt, (int)r->v.i) == NK_ConstantReadNode && b->e->self_const_stays && b->e->self_const_stays(b->e->host, (int)r->v.i)) {
    if (b->apply) ct_write_const(b->nt, id, (int)r->v.i);
    return 1;
  }
  int bytes = nt_kind(nt, par) == NK_StatementsNode && nt_kind(nt, gpar) == NK_EmbeddedStatementsNode;
  MvKind k = r->v.k;
  /* (one a hidden local of the call's statements holds, which stands outside the loops: `old = instance_method(n)`) */
  if (k == MV_REF && r->v.i < 0) {
    if (b->apply) {
      ct_prom_spell(b->nt, id, ct_hidden_name(b, (int)-r->v.i));
      nt_node_set_int(b->nt, id, "depth", lv);
    }
    return 1;
  }
  if (k == MV_STR ? !(r->v.frozen && r->v.lit) && !(bytes && ((b->residual && lv == 0) || !ct_str_exposed(b->e, r->v.s)))
                  : k != MV_NIL && k != MV_TRUE && k != MV_FALSE && k != MV_INT && k != MV_SYM && k != MV_FLT) return 0;
  if (b->apply) ct_write_literal(b, id, r->v, 0);
  return 1;
}

/* Does a define_method of the running frame read its local nm in the block? */
static NtWalkAction ct_named_read_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  return nt_kind(nt, id) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, id, "name"), (const char *)ud) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_read_later(const CtBind *b, const char *nm) {
  for (int i = 0; i < b->e->nfx; i++) {
    const CtFx *f = &b->e->fx[i];
    if (f->k == CT_FX_DEFINE_METHOD && f->frame == b->frame && nt_walk_preorder(b->nt, f->block, ct_named_read_cb, (void *)nm)) return 1;
  }
  return 0;
}

static int ct_bind_read(CtBind *b, int id, int lv, int par, int gpar) {
  NodeTable *nt = b->nt;
  const char *nm = nt_str(nt, id, "name");
  const CtLocal *l = ct_frame_local(b->e, b->frame, nm), *v = l;
  /* a statement placed where it ran reads the local as it stood then; a
     block in it, which may run later, only one nothing wrote since */
  if (l && b->fx) {
    int i = (int)(l - b->e->frames[b->frame].loc);
    /* (a loop's own local may stand where one the frame made later does) */
    v = i < b->fx->nsnap && sp_streq(b->fx->snap[i].name, nm) ? &b->fx->snap[i] : NULL;
    if (v && lv > 0 && v->nw != l->nw) v = NULL;
  }
  /* (a statement in a loop's block runs again: no Array or Hash, and a String only where no later effect read it) */
  if (b->each && b->residual &&
      (!v || v->v.k != CT_VALUE || v->v.mv.k == MV_ARR || v->v.mv.k == MV_HASH ||
       (v->v.mv.k == MV_STR && !(v->v.mv.frozen && v->v.mv.lit) && (v->wr != l->wr || v->nw != l->nw || ct_read_after(b, nm)))))
    return 0;
  /* `defined?(x)` asks what x is; `&x` of a Symbol is a block the parse
     spells for a written `&:name`, which a node written here is not */
  /* (`&block` of the macro's block parameter, nil where the call passes no block: no block, as `&nil` passes) */
  if (v && v->v.k == CT_VALUE && v->v.mv.k == MV_NIL && nt_kind(nt, par) == NK_BlockArgumentNode &&
      nt_kind(nt, gpar) == NK_CallNode && nt_ref(nt, gpar, "block") == par) {
    if (b->apply) nt_node_set_ref(nt, gpar, "block", -1);
    return 1;
  }
  /* (a block another macro's code passes, no literal of the call's) */
  if (v && v->v.k == CT_BLOCK && !b->apply && v->v.node != nt_ref(nt, b->call, "block") && nt_kind(nt, par) != NK_DefinedNode) return 0;
  /* (the block parameter, a define_method's block reading it: that block runs later, so it and every other read
     read the local that holds the Proc, ct_promote) */
  if (v && v->v.k == CT_BLOCK && nt_kind(nt, par) != NK_DefinedNode && (!b->fx || b->value || (b->residual && ct_read_later(b, nm)))) {
    if (!ct_promote(b, l, nm)) return 0;
    if (b->apply) ct_prom_spell(nt, id, ct_promoted(b, b->frame, nm));
    return 1;
  }
  /* (`&block` of the macro's block parameter where the class body's call
     passes a block literal: that block, moved to where the statement stands
     in the class body, where the call stood, so its self is the class, as
     the call's is. Once: CRuby passes one Proc, which one
     block literal makes. Not inside a block of the macro's, where the block
     would stand a level down; and only a block that reads none of the
     body's locals, which the statements' own scope does not hold) */
  if (v && v->v.k == CT_BLOCK && lv == 0 && !b->loops && b->residual && nt_kind(nt, par) == NK_BlockArgumentNode &&
      nt_kind(nt, gpar) == NK_CallNode && nt_ref(nt, gpar, "block") == par) {
    if (!ct_block_closed(nt, v->v.node, 0)) return 0;
    if (b->apply) {   /* (the block itself, moved: the call leaves the program) */
      nt_node_set_ref(nt, gpar, "block", v->v.node);
      nt_node_set_ref(nt, b->call, "block", -1);
    }
    else if (b->blocks++) return 0;
    return 1;
  }
  /* (the macro's block parameter read as a value, `@procs[name] = block`: the Proc the call's block literal
     makes, written as `proc { ... }` of that block where the statement stands, under the conditions of the `&`
     argument above; Kernel's proc is the program's to redefine) */
  if (v && v->v.k == CT_BLOCK && lv == 0 && !b->loops && b->residual && nt_kind(nt, par) != NK_DefinedNode &&
      nt_kind(nt, par) != NK_BlockArgumentNode) {
    if (!ct_block_closed(nt, v->v.node, 0) || an_user_method_kinds(b->c, "proc")) return 0;
    if (b->apply) {
      nt_node_reset_keep_loc(nt, id, "CallNode");
      nt_node_set_str(nt, id, "name", "proc");
      nt_node_set_ref(nt, id, "receiver", -1);
      nt_node_set_ref(nt, id, "arguments", -1);
      nt_node_set_ref(nt, id, "block", v->v.node);
      nt_node_set_ref(nt, b->call, "block", -1);
    }
    else if (b->blocks++) return 0;
    return 1;
  }
  /* (self's method the macro took: the local, written in the call's statements) */
  if (v && v->v.k == CT_METHOD && nt_kind(nt, par) != NK_DefinedNode) {
    if (!ct_promote(b, l, nm)) return 0;
    if (b->apply) ct_prom_spell(nt, id, ct_promoted(b, b->frame, nm));
    return 1;
  }
  /* (a constant the macro was handed, itself or in a Hash or an Array: a read of it) */
  int cr = !v ? -1 : v->v.k == CT_CONST || v->v.k == CT_CODE ? v->v.node : v->v.k == CT_VALUE && v->v.mv.k == MV_REF ? (int)v->v.mv.i : -1;
  if (cr >= 0 && nt_kind(nt, cr) == NK_ConstantReadNode && !nt_int(nt, cr, "ct_self", 0) && nt_kind(nt, par) != NK_DefinedNode && nt_kind(nt, par) != NK_BlockArgumentNode) {
    if (b->e->self_const_stays && b->e->self_const_stays(b->e->host, cr)) {
      if (b->apply) ct_write_const(nt, id, cr);
      return 1;
    }
    if (v->v.k != CT_CODE) return 0;
  }
  /* (a value the run does not know, read by a define_method's block or a statement left as written: the hidden local
     that holds it, which nothing writes again) */
  if (v && v->v.k == CT_CODE && v->v.tmp && (!b->fx || b->residual) && nt_kind(nt, par) != NK_DefinedNode &&
      nt_kind(nt, par) != NK_BlockArgumentNode) {
    if (b->apply) ct_prom_spell(nt, id, ct_hidden_name(b, v->v.tmp));
    return 1;
  }
  if (!v || v->v.k != CT_VALUE || nt_kind(nt, par) == NK_DefinedNode || nt_kind(nt, par) == NK_BlockArgumentNode)
    return 0;
  Mv mv = v->v.mv;
  /* a String is an object, which a literal makes anew where it runs: only
     one whose bytes alone are read (interpolated), or a frozen literal's a
     body answers (its statement), which a frozen literal of its bytes is
     the same object as -- not a frozen String a method made (a class's
     name). Any other read reads the local, written in the call's
     statements, which a statement left as written could change under the
     evaluator's eyes: not there */
  NodeKind gk = nt_kind(nt, gpar);
  /* (a frozen literal's String read anywhere is the frozen literal of its
     bytes, the one object for those bytes) */
  if (mv.k == MV_STR && !(mv.frozen && mv.lit) && (nt_kind(nt, par) != NK_StatementsNode ||
                         (gk != NK_EmbeddedStatementsNode && (!mv.frozen || !mv.lit || (gk != NK_BlockNode && gk != NK_BeginNode &&
                          gk != NK_RescueNode && gk != NK_ElseNode && gk != NK_EnsureNode)))))
  {
    int guarded = b->residual && ct_read_after(b, nm);
    if ((guarded && !ct_str_guarded(b, nm, 0)) || !ct_promote(b, l, nm)) return 0;
    if (guarded) ct_str_guarded(b, nm, 1);
    if (b->apply) ct_prom_spell(nt, id, ct_promoted(b, b->frame, nm));
    return 1;
  }
  /* an Array or a Hash is an object the code may hold or change (`[type,
     kwargs]`, `**kwargs`, `kwargs[:default]`): it reads the local, written
     once in the call's statements -- the object as it stood when the
     statement ran, so not one a later write of the local replaced. In a
     residual, not one holding a String the run read after it */
  if ((mv.k == MV_ARR || mv.k == MV_HASH) && !(nt_kind(nt, par) == NK_StatementsNode && gk == NK_EmbeddedStatementsNode)) {
    if (v->wr != l->wr || v->v.mv.a != l->v.mv.a || (b->residual && ct_container_read_after(b, nm, &mv, 0, &(int){CT_HOLDS_BUDGET})) ||
        !ct_promote(b, l, nm))
      return 0;
    if (b->apply) ct_prom_spell(nt, id, ct_promoted(b, b->frame, nm));
    return 1;
  }
  /* (an object the run knows only by the read that answers it: the local, which the call's statements write that
     read to once) */
  if (mv.k == MV_REF) {
    if (v->wr != l->wr || l->v.k != CT_VALUE || l->v.mv.k != MV_REF || mv.i != l->v.mv.i || !ct_promote(b, l, nm)) return 0;
    if (b->apply) ct_prom_spell(nt, id, ct_promoted(b, b->frame, nm));
    return 1;
  }
  /* an Array whose bytes alone are read (interpolated): a new Array of its
     elements spells them (not an MV_REF's read, which answers its object
     only where the call stands, and the code may run later) */
  int arr = mv.k == MV_ARR && nt_kind(nt, par) == NK_StatementsNode && gk == NK_EmbeddedStatementsNode &&
            ct_spellable(b->e, NULL, v->v) &&
            !mv_holds_ref(mv);
  if (mv.k != MV_NIL && mv.k != MV_TRUE && mv.k != MV_FALSE && mv.k != MV_INT && mv.k != MV_SYM && mv.k != MV_FLT && mv.k != MV_STR && !arr) return 0;
  if (b->apply) ct_write_literal(b, id, mv, arr);
  return 1;
}

/* May node id of a statement left as written run among the class body's
   statements? Not a call on self: the steps before the walk read a class
   body's own calls (attr_*, include, private, a macro). Not a call that
   defines, loads or reflects, nor a class builder: they read those
   through any receiver. No jump out of the macro, alias, undef or super,
   and no class variable (a module body's are rewritten before the walk, and
   a def's is its lexical scope's, not the body's). An instance variable is
   self's, the same class in the macro's frame as in the body: a statement
   that names one runs as written. */
/* Is nm a name the steps before the walk read as a class body's own word
   (attr_*, include, private, ...: is_load_effect_call), or one that
   reflects, defines or asks of constants, which they read through any
   receiver? */
static int ct_body_word_name(const char *nm) {
  return is_load_effect_call(nm) || is_method_name_reflection(nm) || is_const_query_name(nm) ||
         is_reflective_access(nm) || is_definition_hook_name(nm);
}
static int ct_residual_node(const NodeTable *nt, int id, NodeKind k) {
  switch (k) {
  case NK_CallNode: {
    const char *nm = nt_str(nt, id, "name");
    int rv = nt_ref(nt, id, "receiver");
    NodeKind rk = nt_kind(nt, rv);
    /* (a receiverless puts, print or p writes output, and defines nothing) */
    if (rv < 0 && is_stmt_output_name(nm)) return 1;
    return nm && rv >= 0 && rk != NK_SelfNode && !is_load_effect_call(nm) && !is_method_name_reflection(nm) &&
           !is_const_query_name(nm) && !is_reflective_access(nm) && !is_definition_hook_name(nm) &&
           !((nt_is_const_ref_kind(rk)) && is_class_builder(nt_str(nt, rv, "name"), nm));
  }
  case NK_AliasMethodNode: case NK_AliasGlobalVariableNode: case NK_UndefNode: case NK_SuperNode:
  case NK_ReturnNode: case NK_BreakNode: case NK_NextNode: case NK_RedoNode: case NK_RetryNode:
  case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode: case NK_ClassVariableOperatorWriteNode:
  case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode: case NK_ClassVariableTargetNode:
    return 0;
  default: return 1;
  }
}

/* Does the program make a constant private, or name the word as a send may take it? */
static int ct_hides_constants(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, n) if (sp_streq(nt_str(nt, n, "name"), "private_constant")) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, n) if (sp_streq(nt_str(nt, n, "value"), "private_constant")) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, n) if (sp_streq(nt_str(nt, n, "content"), "private_constant")) return 1;
  return 0;
}
/* Does path on (`Outer::Lib`), read from the top, name the same classes whenever the program reads it: is each name of
   it, as def reads it at point p, a class or module header's, and written by nothing else (`Lib = Other`)? */
static int ct_const_path_stays(Compiler *c, int def, const char *on, LoadPoint p) {
  char *path = sp_xstrdup(on);
  int ok = 1;
  for (char *s = path, *e; ok && s; s = e) {
    const LrDef *d = NULL;
    if ((e = strstr(s, "::"))) *e = 0;
    ok = elab_const_at(c, def, s, p, &d) == ELAB_YES && d && d->node >= 0 && nt_is_class_or_mod_kind(nt_kind(c->nt, d->node));
    int k = ok ? elab_header_class(c, d->node, NULL, NULL) : -1;
    const char *kn = k >= 0 ? class_ruby_name(c, k) : NULL;
    ok = kn && !strncmp(kn, on, strlen(kn)) && strlen(kn) == (size_t)(s - path) + strlen(s) && elab_const_written_only_by(c, s, d);
    if (e) e += 2;
  }
  free(path);
  return ok;
}
/* The class whose constant the read id, in a residual or in a define_method's block, finds from the macro's def, where the class body, which may not
   find it, can name it by its path from the top (`::Lib::LOG`); -1 for none. As for a read both scopes find
   (ct_const_reads_alike), the program writes the constant only there. */
static int ct_const_path_owner(const CtBind *b, int id) {
  const NodeTable *nt = b->nt;
  if (!b->c || b->call < 0 || b->frame < 0) return -1;
  int def = b->e->frames[b->frame].def;
  const char *nm = nt_str(nt, id, "qc_orig_name");
  if (!nm) nm = nt_str(nt, id, "name");
  const LrDef *d = NULL;
  if (!nm || elab_scopes_hold_builtin_consts(b->c, def) || elab_const_at(b->c, def, nm, elab_point_of(b->c, b->call), &d) != ELAB_YES ||
      !d || d->owner < 0 || !elab_const_written_only_by(b->c, nm, d))
    return -1;
  const char *on = class_ruby_name(b->c, d->owner);
  return on && incl_const_path_ok(on) && !ct_hides_constants(nt) &&
         ct_const_path_stays(b->c, def, on, elab_point_of(b->c, b->call)) ? d->owner : -1;
}
/* Does constant read id, in a residual or a define_method's block of a macro whose def stands in
   another lexical scope than the class body (b->lexical 0), read the same
   constant written into the class body as in the def's scopes, where Ruby
   reads it? Where both scopes find the same write or class definition at
   the call's point, and nothing in the program may write a constant of
   that name but that one (a reopening of its class aside;
   elab_const_written_only_by), no write the run makes -- an effect spliced
   ahead of the residual, a call in the residual itself, a loop's next
   round -- can give either scope another one. A builtin's own constant
   (Math::PI) is no write the program makes: neither scope may be a
   builtin's or inherit one's (elab_scopes_hold_builtin_consts). A read in
   a block, which may run later, outside the run, finds that one write too. */
static int ct_const_reads_alike(const CtBind *b, int id) {
  const NodeTable *nt = b->nt;
  if (!b->c || b->call < 0 || b->frame < 0) return 0;
  int def = b->e->frames[b->frame].def;
  if (elab_scopes_hold_builtin_consts(b->c, def) || elab_scopes_hold_builtin_consts(b->c, b->call)) return 0;
  const char *nm = nt_str(nt, id, "qc_orig_name");
  if (!nm) nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  LoadPoint p = elab_point_of(b->c, b->call);
  const LrDef *at_def = NULL, *at_call = NULL;
  /* (in the raise that ends the run, a builtin class the program writes no
     constant of the name of, in any scope: `raise ArgumentError`) */
  if (b->fx && b->e->raised == b->fx->site + 1 && elab_builtin_class_stays(b->c, nm) && elab_const_at(b->c, def, nm, p, NULL) == ELAB_NO &&
      elab_const_at(b->c, b->call, nm, p, NULL) == ELAB_NO)
    return 1;
  return elab_const_at(b->c, def, nm, p, &at_def) == ELAB_YES &&
         elab_const_at(b->c, b->call, nm, p, &at_call) == ELAB_YES && at_def && at_def == at_call &&
         elab_const_written_only_by(b->c, nm, at_def);
}

/* ...and the constant a parameter's default reads (f->in_def), a builtin class or one write's, at the call? */
static int ct_default_reads_alike(Compiler *c, const CtEnv *e, const CtFx *f, int call) {
  int def = e->frames[f->frame].def;
  if (ct_run_value(c->nt, f->block)) {   /* (Kernel's rand, or ENV where the program writes no constant of the name) */
    const CtMacroHost *m = e->host;
    int env = nt_ref(c->nt, f->block, "receiver") >= 0;
    if (e->self_macro != ct_macro_def) return 0;
    if (env) {
      NT_FOREACH_KIND(c->nt, NK_ConstantWriteNode, w) if (sp_streq(nt_str(c->nt, w, "name"), "ENV")) return 0;
      return 1;
    }
    CtRan ran = { "Kernel", "rand" };
    return elab_method_at(m->c, m->cls, "rand", 1, m->p, NULL) == ELAB_NO && !ct_macro_core_changed(m->c, m->h, &ran, 1);
  }
  const char *nm = nt_str(c->nt, f->block, "qc_orig_name");
  if (!nm) nm = nt_str(c->nt, f->block, "name");
  if (!nm) return 0;
  LoadPoint p = elab_point_of(c, call);
  const LrDef *at_def = NULL, *at_call = NULL;
  int in_def = elab_const_at(c, def, nm, p, &at_def), in_call = elab_const_at(c, call, nm, p, &at_call);
  if (in_def == ELAB_NO && in_call == ELAB_NO) return elab_builtin_class_stays(c, nm);
  return in_def == ELAB_YES && in_call == ELAB_YES && at_def && at_def == at_call && elab_const_written_only_by(c, nm, at_def);
}

/* Is call `id`, in a macro's residual, a read of self's name: `self.name`,
   `name`, `to_s` or `inspect` with no argument and no block, Module's (the
   program defines no method of the name for the class at the call's point,
   nor one of Class's or its ancestors': ct_macro_core_changed)? The macro's
   self is the class whose body the call stands in, so the residual reads
   the same name there (fluentd's `configure_proxy(self.name)`). */
static int ct_bind_self_name(const CtBind *b, int id) {
  const NodeTable *nt = b->nt;
  const char *nm = nt_str(nt, id, "name");
  int rv = nt_ref(nt, id, "receiver"), ac = 0;
  if (!b->residual || b->e->self_macro != ct_macro_def || !nm ||
      !(sp_streq(nm, "name") || sp_streq(nm, "to_s") || sp_streq(nm, "inspect")) ||
      (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || nt_ref(nt, id, "block") >= 0) return 0;
  nt_call_args(nt, id, &ac);
  if (ac != 0) return 0;
  const CtMacroHost *m = b->e->host;
  if (elab_method_at(m->c, m->cls, nm, 1, m->p, NULL) != ELAB_NO) return 0;
  CtRan ran = { "Class", nm };
  return !ct_macro_core_changed(m->c, m->h, &ran, 1);
}

/* Is nm, called on self in a macro's residual, a reader the class has at the
   call's point (`class << self; attr_reader :all; end`, `all[n] = 1`)? It
   runs there as a def of the program's does (ct_macro_def). */
static int ct_macro_reader(void *host, const char *nm) {
  const CtMacroHost *m = host;
  const LrDef *d = NULL;
  if (m->past) return 0;   /* (a call the record does not follow may have made another one) */
  return elab_method_at(m->c, m->cls, nm, 1, m->p, &d) == ELAB_YES && d->kind == LR_READER && !d->may &&
         !elab_name_body_any(m->c, nm, m->cls, 0) && !elab_name_body_held(m->c, nm, m->cls) &&
         !ct_object_answers(m->c, m->cls, nm, m->p, d);
}
static int ct_bind_self_reader(const CtBind *b, const char *nm) {
  return b->e->self_macro == ct_macro_def && ct_macro_reader(b->e->host, nm);
}

/* Is call `id`, in a macro's residual, one of Kernel's functions that read nothing of self or of the frame, one that
   makes a value of its arguments (`table[name] = Array(to)`) or `@order = rand`, which no method of the program
   answers? It runs in the class body as in the macro. */
static int ct_bind_kernel_value(const CtBind *b, int id) {
  static const char *const fns[] = { "Array", "Integer", "Float", "String", "Hash", "Rational", "Complex", "format", "sprintf",
                                     "rand", "srand", "sleep", NULL };
  const char *nm = nt_str(b->nt, id, "name");
  if (!b->residual || b->e->self_macro != ct_macro_def || !nm || nt_ref(b->nt, id, "receiver") >= 0 || !str_in(nm, fns)) return 0;
  const CtMacroHost *m = b->e->host;
  CtRan ran = { "Kernel", nm };
  return elab_method_at(m->c, m->cls, nm, 1, m->p, NULL) == ELAB_NO && !ct_macro_core_changed(m->c, m->h, &ran, 1);
}

/* Is call `id`, in a macro's residual, Class's `new` on self (`all << new(name)`), which no class method of the
   program's answers? The class body's own makes the same object (desugar_class_body_bare_new). */
static int ct_bind_self_new(const CtBind *b, int id) {
  const char *nm = nt_str(b->nt, id, "name");
  int rv = nt_ref(b->nt, id, "receiver");
  if (!b->residual || b->e->self_macro != ct_macro_def || !nm || !sp_streq(nm, "new") ||
      (rv >= 0 && nt_kind(b->nt, rv) != NK_SelfNode) || nt_ref(b->nt, id, "block") >= 0) return 0;
  const CtMacroHost *m = b->e->host;
  CtRan ran = { "Class", nm };
  return !comp_class_is_module(m->c, &m->c->classes[m->cls]) && elab_method_at(m->c, m->cls, nm, 1, m->p, NULL) == ELAB_NO &&
         !ct_macro_core_changed(m->c, m->h, &ran, 1);
}

static int ct_bind(CtBind *b, int id, int lv, int par, int gpar) {
  NodeTable *nt = b->nt;
  if (id < 0) return 1;
  for (int i = 0; b->fx && i < b->fx->nfold; i++) if (b->fx->fold[i] == id) return 1;   /* written as its Symbol */
  NodeKind k = nt_kind(nt, id);
  /* (a define_method in loops' blocks reads theirs from lv on, and the frame's locals outside them) */
  int up = b->each ? b->each->loops : 0, dp = nt_int(nt, id, "depth", -1), here = dp >= lv && dp <= lv + up;
  /* (a call on self in a residual runs the program's method of the name,
     no word of a class body's, which the steps before the walk read: a
     macro's call ct_exec_call leaves for a frame that defines nothing, or
     one whose value the statement uses, `has_manys << x`) */
  int self_call = b->residual && k == NK_CallNode && b->e->self_macro &&
                  (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode) &&
                  nt_ref(nt, id, "block") < 0 && nt_str(nt, id, "name") && !ct_body_word_name(nt_str(nt, id, "name")) &&
                  (b->e->self_macro(b->e->host, nt_str(nt, id, "name")) >= 0 || ct_bind_self_reader(b, nt_str(nt, id, "name")));
  /* (the raise that ends the run, Kernel's: ct_raises) */
  int ends = id == b->root && b->fx && b->e->raised == b->fx->site + 1;
  if (b->residual && !self_call && !ends && !(k == NK_CallNode && (ct_bind_self_name(b, id) || ct_bind_kernel_value(b, id) || ct_bind_self_new(b, id))) &&
      !ct_residual_node(nt, id, k)) return 0;
  switch (k) {
  case NK_LocalVariableReadNode:
    if (here && dp < lv + up) return ct_bind_round(b, id, lv, par, gpar);
    if (here && !ct_bind_read(b, id, lv, par, gpar)) return 0;
    /* (one that stays a read is of the call's statements, where the block stands outside the loops) */
    if (here && up && b->apply && nt_kind(nt, id) == NK_LocalVariableReadNode) nt_node_set_int(nt, id, "depth", lv);
    return 1;
  case NK_LocalVariableWriteNode: case NK_LocalVariableOperatorWriteNode: case NK_LocalVariableOrWriteNode:
  case NK_LocalVariableAndWriteNode: case NK_LocalVariableTargetNode:
    if (here) return 0;
    break;
  /* `defined?(type)`, in parentheses too, asks what a local of the macro's is, not what it holds */
  case NK_DefinedNode: {
    int asked = nt_ref(nt, id, "value");
    if (asked >= 0) asked = nt_paren_single(nt, asked);
    int ad = nt_kind(nt, asked) == NK_LocalVariableReadNode ? (int)nt_int(nt, asked, "depth", 0) : -1;
    if (ad < lv || ad > lv + up) break;
    if (b->apply) {
      nt_node_reset_keep_loc(nt, id, "StringNode");
      nt_node_set_str(nt, id, "content", "local-variable");
      nt_node_set_int(nt, id, "fzl", 1);
    }
    return 1;
  }
  /* a scope of its own, which may read the frame in its header; the
     macro's block; a read of the frame by name */
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode:
  case NK_YieldNode: case NK_ForwardingSuperNode:
  case NK_NumberedParametersNode: case NK_ItParametersNode:
    return 0;
  case NK_CallNode:   /* block_given? there asks of the macro call, not of the defined method */
    /* (a class body's own word in a lambda a local keeps, which the steps before the walk would read there) */
    if (b->fx && b->fx->k == CT_FX_LOCAL && b->fx->val.k == CT_METHOD && !b->fx->nfold && id != b->root && nt_str(nt, id, "name") &&
        (nt_ref(nt, id, "receiver") < 0 || nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode) && ct_body_word_name(nt_str(nt, id, "name"))) return 0;
    if (nt_name_has(nt, id, BN_LOCAL_REFLECTION) || nt_name_is(nt, id, SYM_BLOCK_GIVEN_P)) return 0;
    /* a local's value or a statement calls self's name, to_s or inspect: in a class body
       they are written on self, as cb_walk_give_self writes
       the body's own */
    if ((b->value || (b->residual && ct_bind_self_name(b, id))) && b->apply && nt_ref(nt, id, "receiver") < 0 &&
        !(id == b->root && b->fx->k == CT_FX_LOCAL && b->fx->val.k == CT_METHOD && !b->fx->nfold)) {   /* (Kernel's lambda and proc stay as written) */
      nt_set_self_receiver(nt, id, ct_node(nt, "SelfNode"));
      nt_set_vcall(nt, id, 0);
    }
    break;
  case NK_ConstantReadNode:
    /* (a builtin class the program writes no constant of the name of is that class from any scope, whenever the
       code runs: a define_method's block that calls Hash.new) */
    if (!b->lexical && !((b->residual || !b->fx) && ct_const_reads_alike(b, id)) &&
        !(!b->fx && b->c && elab_builtin_class_stays(b->c, nt_str(nt, id, "name")))) {
      int own = b->residual || !b->fx ? ct_const_path_owner(b, id) : -1;
      if (own < 0) return 0;
      if (b->apply) {
        const char *wn = nt_str(nt, id, "qc_orig_name");
        char *nm = sp_xstrdup(wn ? wn : nt_str(nt, id, "name")), *on = sp_xstrdup(class_ruby_name(b->c, own));
        int up = incl_const_path_node(nt, id, on);
        nt_node_reset_keep_loc(nt, id, "ConstantPathNode");
        nt_node_set_str(nt, id, "name", nm);
        nt_node_set_ref(nt, id, "parent", up);
        free(nm);
        free(on);
      }
      return 1;
    }
    break;
  case NK_ConstantWriteNode: case NK_ConstantOperatorWriteNode: case NK_ConstantOrWriteNode:
  case NK_ConstantAndWriteNode: case NK_ConstantTargetNode:
  case NK_ClassVariableReadNode: case NK_ClassVariableWriteNode: case NK_ClassVariableOperatorWriteNode:
  case NK_ClassVariableOrWriteNode: case NK_ClassVariableAndWriteNode: case NK_ClassVariableTargetNode:
    if (!b->lexical) return 0;
    break;
  default: break;
  }
  if (nt_is_block_kind(k)) lv++;
  int loop = k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode;
  if (loop) b->loops++;
  int ok = 1;
  for (int i = 0, nr = nt_num_refs(nt, id); ok && i < nr; i++)
    ok = ct_bind(b, nt_ref_at(nt, id, i), lv, id, par);
  for (int i = 0, na = nt_num_arrs(nt, id); ok && i < na; i++)
    for (int j = 0; ok; j++) {
      int n = 0;
      const int *v = nt_arr_at(nt, id, i, &n);
      if (j >= n) break;
      ok = ct_bind(b, v[j], lv, id, par);
    }
  if (loop) b->loops--;
  return ok;
}

static void ct_bind_free(CtBind *b) {
  for (int i = 0; i < b->nprom; i++) free(b->prom[i].as);
  free(b->prom);
  free(b->guard);
  for (int i = 0; i < b->ntmp_as; i++) free(b->tmp_as[i]);
  free(b->tmp_as);
}

/* the code effect f of the macro becomes, bound: its node (a
   define_method's block, a residual statement, a local write's value) */
static int ct_fx_code(const CtFx *f, const NodeTable *nt) {
  return f->k == CT_FX_DEFINE_METHOD ? (f->passed == 1 ? -1 : f->block) : f->k == CT_FX_RESIDUAL ? f->site :
         f->k == CT_FX_LOCAL ? (ct_fx_local_code(nt, f) ? nt_ref(nt, f->site, "value") : -1) :
         f->k == CT_FX_CONST_SET ? f->vcode - 1 : -1;
}

/* Is the local effect f writes a String the macro made, unfrozen, which no
   other local of its frame that the kept code reads (a promoted one) held
   when the write ran: a new object of known bytes, written as `+"bytes"`,
   which is one too. A frozen one (a class's name, a literal's) is the
   object its value answers, which that value, run where the call stands,
   answers again. One a promoted local held (`s = t`) is written as a read of
   that local: the same object. A holder nothing reads (a parameter) shows no
   identity, and the write keeps `+"bytes"`. One an instance variable, an
   Array or a Hash held, or the calling macro (shared), is that object too:
   the write runs its own value (`n = @tag`). */
static int ct_local_made(const CtBind *b, const CtFx *f) {
  if (f->val.k != CT_VALUE || f->val.mv.k != MV_STR || f->val.mv.frozen || f->val.shared) return 0;
  for (int i = 0; i < f->nsnap; i++)
    if (strcmp(f->snap[i].name, f->name) != 0 && ct_same_string(&f->snap[i].v, &f->val) &&
        ct_promoted(b, f->frame, f->snap[i].name))
      return 0;
  return 1;
}

/* does a class_variable_set of the run take its value from hidden local tmp */
static int ct_tmp_read(const CtEnv *e, int tmp) {
  for (int i = 0; tmp && i < e->nfx; i++) if (e->fx[i].k == CT_FX_CVAR_SET && e->fx[i].val.tmp == tmp) return 1;
  return 0;
}

/* is effect f a local's write of `instance_method(name)` itself, not of a local that holds one (`copy = orig`)? */
static int ct_fx_takes_method(const CtFx *f) { return ((f->k == CT_FX_LOCAL && f->val.k == CT_METHOD) || f->k == CT_FX_CODE) && f->nfold > 0; }

/* is effect f one the call's statements carry: a definition, a residual,
   the write of a promoted local, or a method taken, which raises where a
   statement left as written has removed it, read or not */
static int ct_fx_kept(const CtBind *b, const CtFx *f) {
  if (f->k == CT_FX_CODE) return !f->names || ct_tmp_read(b->e, f->cls);
  return f->k != CT_FX_LOCAL || f->runs || ct_fx_takes_method(f) || ct_promoted(b, f->frame, f->name) != NULL;
}

static int ct_bind_fx(CtBind *b, Compiler *c, int list, const CtFx *f, int code) {
  b->frame = f->frame;
  b->lexical = elab_stmt_list(c, b->e->frames[f->frame].def, NULL) == list;
  b->residual = f->k == CT_FX_RESIDUAL;
  b->fx = f->k == CT_FX_DEFINE_METHOD ? NULL : f;
  b->each = f->loops ? f : NULL;
  b->value = f->k == CT_FX_LOCAL || f->k == CT_FX_CONST_SET;
  b->root = code;   /* (the statement itself, or its clone where the bindings are written) */
  return ct_bind(b, code, 0, f->k == CT_FX_DEFINE_METHOD ? f->site : -1, -1);
}

/* the names a definition effect gives methods, each passed to fn(arg, name):
   0 when fn stops */
static int ct_fx_each_name(const CtFx *f, int (*fn)(void *, const char *), void *arg) {
  if (f->k == CT_FX_DEFINE_METHOD) return fn(arg, f->name);
  if (f->k == CT_FX_ATTR && is_alias_method_name(f->name)) return fn(arg, f->attrs[0]);
  for (int i = 0; f->k == CT_FX_ATTR && i < f->nattrs; i++) {
    char wn[300];
    if (is_attr_reader_family(f->name) && !fn(arg, f->attrs[i])) return 0;
    if (is_attr_writer_family(f->name) && (snprintf(wn, sizeof wn, "%s=", f->attrs[i]) >= (int)sizeof wn || !fn(arg, wn))) return 0;
  }
  return 1;
}
static int ct_name_unasked(void *arg, const char *name) {
  Compiler *c = arg;
  return !name_list_has(c->def_asked, c->ndef_asked, name);
}
static int ct_name_made(void *arg, const char *name) {
  struct CtMacroFacts *mf = arg;
  elab_made_add(&mf->made, name);
  ct_far_add(mf, &mf->spelled, name);
  return 1;
}

static int ct_name_is(void *arg, const char *name) {
  return !ct_eq(*(const char **)arg, name);
}
/* Did an effect that ran before a call of some name on self was taken to
   reach what the record says give self's singleton class a method of that
   name: a def of its text (tid[f], tn[f]), a define_singleton_method or an
   attr_* of the singleton class, or a statement left as written that may
   make one when it runs (a `declare(name)` whose method redefines the
   name on one branch: the run took the def the record holds at the call)?
   The record at the macro call's point does not hold them (ct_text_stmts
   parses a text after the run), and the call reaches them. */
static int ct_relied_redefined(Compiler *c, const NodeTable *nt, CtEnv *e, int *const *tid, const int *tn) {
  const struct CtMacroFacts *mf = elab_walk_host(c)->ct;
  static const ElabMade none;
  ElabMade run = { 0 };   /* (the names of this run's texts) */
  int redefined = 0, code = 0;
  for (int f = 0; e->more && f < e->nfx; f++) code |= e->fx[f].k == CT_FX_CODE;
  for (int f = 0; code && f < e->nfx; f++)
    for (int i = 0; e->fx[f].k == CT_FX_EVAL && i < tn[f]; i++) {
      const char *nm = nt_str(nt, tid[f][i], "name");
      if (nm) elab_made_add(&run, nm);
    }
  for (int a = 0; a < e->nrelied && !redefined; a++) {
    const char *meth = e->relied[a].name;
    for (int f = 0; f < e->relied[a].after && !redefined; f++) {
      const CtFx *x = &e->fx[f];
      for (int i = 0; x->k == CT_FX_EVAL && i < tn[f]; i++)
        if (nt_ref(nt, tid[f][i], "receiver") >= 0 && ct_eq(nt_str(nt, tid[f][i], "name"), meth)) redefined = 1;
      if (x->sg && !ct_fx_each_name(x, ct_name_is, &meth)) redefined = 1;
      if (x->k == CT_FX_RESIDUAL && elab_stmt_may_redefine(c, meth, x->site) && ct_fx_may_define(nt, e, x)) redefined = 1;
      if (x->k == CT_FX_CODE && elab_code_may_redefine(c, meth, x->block, mf ? &mf->made : &none, &run)) redefined = 1;
    }
  }
  elab_made_free(&run);
  return redefined;
}

/* Did the run take the value of one of self's instance variables (CtEnv.ivar_used)
   after a statement left as written that may write any of them through a
   send of a computed name (or a const_set's code the run does not know)?
   The run forgets the variables such a statement is seen to write, and
   that send names none (the objects the run holds go stale after it:
   ct_residual_opaque, which a value read before it escapes). Asked of the statement alone:
   the macro itself may read the variable (`"#{name}_#{@s}"`), with no call
   of a program's method after the statement. */
static int ct_ivar_outrun(Compiler *c, const CtEnv *e) {
  for (int f = 0; f < e->ivar_used && f < e->nfx; f++)
    if ((e->fx[f].k == CT_FX_RESIDUAL && elab_stmt_sends_computed(c, e->fx[f].site)) ||
        (e->fx[f].k == CT_FX_CODE && !e->fx[f].nfold && elab_stmt_sends_computed(c, e->fx[f].block)) ||
        (e->fx[f].k == CT_FX_CONST_SET && e->fx[f].vcode && elab_stmt_sends_computed(c, e->fx[f].vcode - 1)))
      return 1;
  return 0;
}

/* Is effect f's statement the value of the macro call: its frame's last
   statement, in a frame whose call is its caller's last, up to the first */
static int ct_fx_answers(const NodeTable *nt, const CtEnv *e, const CtFx *f) {
  for (int fr = f->frame, site = f->site; fr >= 0; site = e->frames[fr].call, fr = e->frames[fr].parent) {
    int body = nt_ref(nt, e->frames[fr].def, "body"), sn = 0;
    const int *ss = body >= 0 ? nt_arr(nt, body, "body", &sn) : NULL;
    if (!sn || ss[sn - 1] != site) return 0;
  }
  return 1;
}

/* Is the method `old`, which effect f renames (alias_method) or takes (instance_method), there for certain when it
   runs: one an earlier effect of the call makes, one the record places in class cls at p, or, where the program has
   none of the name, one every Object has (cls no BasicObject's), or the builtin class that cls is? Written back
   without it, the effect would not raise its NameError. */
static int ct_target_there(Compiler *c, const CtEnv *e, int f, const char *old, int cls, LoadPoint p) {
  for (int i = 0; i < f; i++) if (!e->fx[i].sg && !ct_fx_each_name(&e->fx[i], ct_name_is, &old)) return 1;
  const LrDef *d = NULL;
  int at = elab_method_at(c, cls, old, 0, p, &d);
  /* (arm1: a conditional def's dispatcher) */
  if (at == ELAB_YES) return d && !d->may && !d->arm1 && d->node >= 0 && !elab_point_may(c, d->node);
  return at == ELAB_NO && !comp_class_is_module(c, &c->classes[cls]) && !elab_undef_stop_at(c, cls, old, p) &&
         !class_is_blank_slate(c, cls) &&
         core_method_vis(is_builtin_class_name(c->classes[cls].name) ? c->classes[cls].name : "Object", old, 1, NULL) > 0;
}

/* Does each name that effect f, a remove_method, takes away belong to a method of class cls's own, there for certain when
   it runs: one an earlier effect of the call makes, or one the record places in cls at p? Another raises NameError. And
   does a later effect of the call make it again? A macro that only removes keeps its call. Not where a method_removed of
   the program's runs: what it writes and defines, the rest of the macro may read. */
static int ct_removes_own(Compiler *c, const CtEnv *e, int f, int cls, LoadPoint p) {
  const CtFx *r = &e->fx[f];
  if (elab_method_at(c, cls, "method_removed", 1, p, NULL) != ELAB_NO) return 0;
  for (int i = 0; i < f; i++) {
    const CtFx *x = &e->fx[i];
    const char *hook = "method_removed";
    if (x->sg && !ct_fx_each_name(x, ct_name_is, &hook)) return 0;
  }
  for (int k = 0; k < r->nattrs; k++) {
    const char *nm = r->attrs[k];
    int made = 0, again = 0;
    for (int j = 0; j < k; j++) if (sp_streq(r->attrs[j], nm)) return 0;
    for (int i = f + 1; i < e->nfx && !again; i++) again = !e->fx[i].sg && !ct_fx_each_name(&e->fx[i], ct_name_is, &nm);
    if (!again) return 0;
    for (int i = f - 1; i >= 0 && !made; i--) {
      const CtFx *x = &e->fx[i];
      if (x->k == CT_FX_RESIDUAL || x->k == CT_FX_EVAL || x->k == CT_FX_CODE) return 0;
      if (x->k == CT_FX_ATTR && is_remove_method_name(x->name))
        for (int j = 0; j < x->nattrs; j++) if (sp_streq(x->attrs[j], nm)) return 0;
      made = !x->sg && !ct_fx_each_name(x, ct_name_is, &nm);
    }
    const LrDef *d = NULL;
    if (!made && (elab_method_at(c, cls, nm, 0, p, &d) != ELAB_YES || !d || d->owner != cls || d->may || d->arm1 ||
                  d->node < 0 || elab_point_may(c, d->node))) return 0;
  }
  return 1;
}

/* A node of kind type, at the call's place */
static int ct_node_at(NodeTable *nt, const char *type, int call) {
  int id = ct_node(nt, type);
  const char *const pos[] = { "node_line", "node_file", "node_col" };
  for (int i = 0; i < 3; i++) {
    long long v = nt_int(nt, call, pos[i], -1);
    if (v >= 0) nt_node_set_int(nt, id, pos[i], v);
  }
  return id;
}

/* Node n and the nodes under it, at the call's place */
static void ct_place_at(NodeTable *nt, int n, int call) {
  int nn = 0;
  int *all = nt_subtree_ids(nt, &n, 1, &nn);
  const char *const pos[] = { "node_line", "node_file", "node_col" };
  for (int i = 0; i < nn; i++)
    for (int k = 0; k < 3; k++) {
      long long v = nt_int(nt, call, pos[k], -1);
      if (v >= 0) nt_node_set_int(nt, all[i], pos[k], v);
    }
  free(all);
}
/* The guard ct_str_guarded asks for: before the define_method the run
   named `name` by String local `as`, which held `held`, the statement
     raise NotImplementedError, "..." if as != "held"
   so a statement left as written that changed the String does not leave
   a method of the old name behind silently */
static int ct_guard_stmt(NodeTable *nt, int call, const char *as, const char *held, const char *name) {
  int lv = nt_new_node(nt, "LocalVariableReadNode");
  nt_node_set_str(nt, lv, "name", as);
  nt_node_set_int(nt, lv, "depth", 0);
  int bytes = nt_new_str_like(nt, -1, held);
  nt_str_freeze(nt, bytes);
  int ne = ast_call_args(nt, lv, "!=", &bytes, 1);
  char msg[512];
  snprintf(msg, sizeof msg, "spinel: a class-body macro defined method `%.200s`, but a statement it left to run changed the String "
           "naming it; a define_method whose name changes so is not supported", name);
  int ra[2] = { ast_const_read(nt, "NotImplementedError"), nt_new_str_like(nt, -1, msg) };
  nt_str_freeze(nt, ra[1]);
  int r = ast_call_args(nt, -1, "raise", ra, 2);
  int ifn = nt_new_node(nt, "IfNode");
  nt_node_set_ref(nt, ifn, "predicate", ne);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &r, 1));
  ct_place_at(nt, ifn, call);
  return ifn;
}

static int syms0_of(const NodeTable *nt, int args) {
  int n = 0;
  const int *v = nt_arr(nt, args, "arguments", &n);
  return n > 0 ? v[0] : -1;
}

/* The node of clone b that is node want of a, the subtree b copies */
static int ct_twin(const NodeTable *nt, int a, int b, int want) {
  if (a < 0 || b < 0) return -1;
  if (a == want) return b;
  for (int i = 0, nr = nt_num_refs(nt, a); i < nr && i < nt_num_refs(nt, b); i++) {
    int t = ct_twin(nt, nt_ref_at(nt, a, i), nt_ref_at(nt, b, i), want);
    if (t >= 0) return t;
  }
  for (int i = 0, na = nt_num_arrs(nt, a); i < na && i < nt_num_arrs(nt, b); i++) {
    int n = 0, m = 0;
    const int *va = nt_arr_at(nt, a, i, &n), *vb = nt_arr_at(nt, b, i, &m);
    for (int j = 0; j < n && j < m; j++) {
      int t = ct_twin(nt, va[j], vb[j], want);
      if (t >= 0) return t;
    }
  }
  return -1;
}

/* The statement effect f becomes at the call's place: `define_method(:name)
   { block }`, `attr_x(:a, ...)` (in `class << self` for the singleton
   class's), or the residual statement or local write, cloned; each bound */
static const char *ct_hidden_name(CtBind *b, int tmp) {
  if (tmp <= 0) return "__ctv0";
  if (tmp > b->ntmp_as) {
    int old = b->ntmp_as;
    b->tmp_as = sp_xrealloc(b->tmp_as, sizeof *b->tmp_as * (size_t)tmp);
    for (int i = old; i < tmp; i++) b->tmp_as[i] = NULL;
    b->ntmp_as = tmp;
  }
  if (!b->tmp_as[tmp - 1]) {
    char nm[40];
    int k = tmp;
    do { snprintf(nm, sizeof nm, "__ctv%d", k++); } while (ct_local_taken(b, nm));
    b->tmp_as[tmp - 1] = sp_xstrdup(nm);
  }
  return b->tmp_as[tmp - 1];
}
static int ct_hidden_local(CtBind *b, const char *type, int call, int tmp) {
  NodeTable *nt = b->nt;
  int id = ct_node_at(nt, type, call);
  nt_node_set_str(nt, id, "name", ct_hidden_name(b, tmp));
  nt_node_set_int(nt, id, "depth", 0);
  return id;
}
/* the reads of hidden locals ct_value_node left under node id, named */
static void ct_name_hidden(CtBind *b, int id) {
  NodeTable *nt = b->nt;
  if (id < 0) return;
  int tmp = nt_kind(nt, id) == NK_LocalVariableReadNode ? (int)nt_int(nt, id, "ct_hidden", 0) : 0;
  if (tmp) { nt_node_set_str(nt, id, "name", ct_hidden_name(b, tmp)); nt_node_set_int(nt, id, "ct_hidden", 0); return; }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) ct_name_hidden(b, nt_ref_at(nt, id, i));
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) ct_name_hidden(b, v[j]);
  }
}
/* the node of value v in the call's statements */
static int ct_spell_value(CtBind *b, CtVal v) {
  int id = ct_value_node(b->nt, b->e, v);
  ct_name_hidden(b, id);
  return id;
}
/* `v.nil?` of hidden local tmp */
static int ct_hidden_nil(CtBind *b, int call, int tmp) {
  NodeTable *nt = b->nt;
  int q = ct_node_at(nt, "CallNode", call);
  nt_node_set_str(nt, q, "name", "nil?");
  nt_node_set_ref(nt, q, "receiver", ct_hidden_local(b, "LocalVariableReadNode", call, tmp));
  nt_node_set_ref(nt, q, "arguments", -1);
  nt_node_set_ref(nt, q, "block", -1);
  return q;
}
/* `@@name = v`, under the condition effect f holds */
static int ct_cvar_stmt(CtBind *b, int call, const CtFx *f) {
  NodeTable *nt = b->nt;
  int w = ct_node_at(nt, "ClassVariableWriteNode", call);
  nt_node_set_str(nt, w, "name", f->name);
  nt_node_set_ref(nt, w, "value", f->val.tmp ? ct_hidden_local(b, "LocalVariableReadNode", call, f->val.tmp) : ct_spell_value(b, f->val));
  if (f->cond == CT_CV_ALWAYS) return w;
  int set = -1;
  if (f->cond != CT_CV_VALUE) {
    int rd = ct_node_at(nt, "ClassVariableReadNode", call);
    nt_node_set_str(nt, rd, "name", f->name);
    set = ct_node_at(nt, "DefinedNode", call);
    nt_node_set_ref(nt, set, "value", rd);
  }
  if (f->cond != CT_CV_UNDEFINED) {
    int nil = ct_hidden_nil(b, call, f->val.tmp);
    if (set < 0) set = nil;
    else {
      int both = ct_node_at(nt, "AndNode", call);
      nt_node_set_ref(nt, both, "left", nil);
      nt_node_set_ref(nt, both, "right", set);
      set = both;
    }
  }
  int un = ct_node_at(nt, "UnlessNode", call), body = ct_node_at(nt, "StatementsNode", call);
  nt_node_set_arr(nt, body, "body", &w, 1);
  nt_node_set_ref(nt, un, "predicate", set);
  nt_node_set_ref(nt, un, "statements", body);
  nt_node_set_ref(nt, un, "else_clause", -1);
  return un;
}
/* Code effect f's expression, or -1 where it may not be written into a
   hidden local where the call stands: it reads or writes a local, leaves
   its block, defines, or is a block that takes parameters */
static NtWalkAction ct_code_stays_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_NextNode || k == NK_ReturnNode ||
      k == NK_RedoNode || k == NK_BreakNode || k == NK_AliasMethodNode || k == NK_UndefNode || k == NK_InstanceVariableWriteNode ||
      k == NK_SplatNode || k == NK_BlockArgumentNode) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
static int ct_code_expr(NodeTable *nt, const CtFx *f) {
  int x = f->block;
  if (f->nfold) return x;   /* (`instance_method(n)`, n the name the run knows) */
  if (nt_kind(nt, x) == NK_BlockNode) {
    if (nt_ref(nt, x, "parameters") >= 0) return -1;
    x = nt_ref(nt, x, "body");
    if (x >= 0 && nt_kind(nt, x) != NK_StatementsNode) return -1;
    if (x < 0) return -1;
  }
  /* (a block's own locals are at depth 0 there too, and would be the splice's) */
  if (!ct_block_closed(nt, x, 0) || nt_walk_preorder(nt, x, ct_code_stays_cb, NULL) || host_prewalk_shape(nt, &x, 1) >= 0) return -1;
  return x;
}
static void ct_write_folds(NodeTable *nt, const CtFx *f, int code, int copy);
static int ct_code_stmt(CtBind *b, int call, const CtFx *f) {
  NodeTable *nt = b->nt;
  int x = ct_code_expr(nt, f), n = 0;
  const int *b_arr = nt_kind(nt, x) == NK_StatementsNode ? nt_arr(nt, x, "body", &n) : NULL;
  int v = nt_clone_subtree(nt, n == 1 ? b_arr[0] : x);
  ct_write_folds(nt, f, x, v);
  if (b_arr && n != 1) {
    int pr = ct_node_at(nt, "ParenthesesNode", call);
    nt_node_set_ref(nt, pr, "body", v);
    v = pr;
  }
  int st = ct_hidden_local(b, "LocalVariableWriteNode", call, f->cls);
  nt_node_set_ref(nt, st, "value", v);
  return st;
}

/* each name f's code spells for the run (f->fold), as its Symbol in the clone `copy` of `code` */
static void ct_write_folds(NodeTable *nt, const CtFx *f, int code, int copy) {
  for (int i = 0; i < f->nfold; i++) {
    int t = ct_twin(nt, code, copy, f->fold[i]);
    if (t < 0) continue;
    nt_node_reset(nt, t, "SymbolNode");
    nt_node_set_str(nt, t, "value", f->foldv[i]);
  }
}

static int ct_fx_stmt(CtBind *b, Compiler *c, int list, int call, const CtFx *f) {
  NodeTable *nt = b->nt;
  if (f->k == CT_FX_CODE) return ct_code_stmt(b, call, f);
  if (f->k == CT_FX_CVAR_SET) return ct_cvar_stmt(b, call, f);
  if (f->k == CT_FX_CONST_SET) {
    int w = ct_node_at(nt, "ConstantWriteNode", call), v = f->vcode ? nt_clone_subtree(nt, f->vcode - 1) : ct_spell_value(b, f->val);
    ct_write_folds(nt, f, f->vcode - 1, v);
    if (f->vcode) ct_bind_fx(b, c, list, f, v);
    nt_node_set_str(nt, w, "name", f->name);
    nt_node_set_ref(nt, w, "value", v);
    return w;
  }
  if (f->k == CT_FX_LOCAL && ct_local_made(b, f)) {
    int st = ct_node_at(nt, "LocalVariableWriteNode", f->site), dup = ct_node_at(nt, "CallNode", f->site);
    int lit = ct_node_at(nt, "StringNode", f->site);
    nt_node_set_str(nt, lit, "content", f->val.mv.s);
    nt_node_set_int(nt, lit, "fzl", 1);
    nt_node_set_str(nt, dup, "name", "+@");
    nt_node_set_ref(nt, dup, "receiver", lit);
    nt_node_set_ref(nt, dup, "arguments", -1);
    nt_node_set_ref(nt, dup, "block", -1);
    nt_node_set_str(nt, st, "name", ct_promoted(b, f->frame, f->name));
    nt_node_set_int(nt, st, "depth", 0);
    nt_node_set_ref(nt, st, "value", dup);
    return st;
  }
  if (f->k == CT_FX_LOCAL && !ct_fx_local_code(nt, f)) {
    /* a parameter's Array or Hash (ct_param_holder): written once where the
       call stands, as a literal of its values */
    int st = ct_node_at(nt, "LocalVariableWriteNode", call);
    nt_node_set_str(nt, st, "name", ct_promoted(b, f->frame, f->name));
    nt_node_set_int(nt, st, "depth", 0);
    int v;
    if (f->val.k == CT_BLOCK) {   /* (its block itself, moved: the call leaves the program) */
      v = ct_node_at(nt, "CallNode", call);
      nt_node_set_str(nt, v, "name", "proc");
      nt_node_set_ref(nt, v, "receiver", -1);
      nt_node_set_ref(nt, v, "arguments", -1);
      nt_node_set_ref(nt, v, "block", f->val.node);
      nt_node_set_ref(nt, b->call, "block", -1);
    }
    else v = ct_spell_value(b, f->val);
    nt_node_set_ref(nt, st, "value", v);
    return st;
  }
  if (f->k == CT_FX_RESIDUAL || f->k == CT_FX_LOCAL) {
    int st = nt_clone_subtree(nt, f->site);
    ct_write_folds(nt, f, f->site, st);
    ct_bind_fx(b, c, list, f, f->k == CT_FX_LOCAL ? nt_ref(nt, st, "value") : st);
    if (f->k != CT_FX_LOCAL) return st;
    if (nt_kind(nt, st) == NK_LocalVariableOrWriteNode) {
      int v = nt_ref(nt, st, "value");
      nt_node_set_ref(nt, st, "value", -1);
      st = ct_node_at(nt, "LocalVariableWriteNode", call);
      nt_node_set_int(nt, st, "depth", 0);
      nt_node_set_ref(nt, st, "value", v);
    }
    const char *to = ct_promoted(b, f->frame, f->name);
    if (!to) return nt_ref(nt, st, "value");   /* (a method taken and not read: ct_fx_kept) */
    ct_prom_spell(nt, st, to);
    return st;
  }
  int n = f->k == CT_FX_DEFINE_METHOD ? 1 : f->nattrs;
  int dm = ct_node_at(nt, "CallNode", call), da = ct_node_at(nt, "ArgumentsNode", call);
  int *syms = sp_xmalloc(sizeof(int) * (size_t)n);
  for (int i = 0; i < n; i++) {
    syms[i] = ct_node_at(nt, "SymbolNode", call);
    nt_node_set_str(nt, syms[i], "value", f->k == CT_FX_DEFINE_METHOD ? f->name : f->attrs[i]);
  }
  nt_node_set_arr(nt, da, "arguments", syms, n);
  free(syms);
  nt_set_ignore_visibility(nt, dm, 1);
  nt_node_set_ref(nt, dm, "receiver", -1);
  nt_node_set_ref(nt, dm, "arguments", da);
  if (f->k == CT_FX_ATTR) {
    nt_node_set_str(nt, dm, "name", f->name);
    nt_node_set_ref(nt, dm, "block", -1);
    if (nt_is_super_kind(nt_kind(nt, f->site))) {
      nt_node_set_int(nt, dm, "attr_module_own", 1);
      if (is_undef_method_name(f->name)) desugar_literal_undef_method_at(c, NULL, dm);
      else if (is_class_body_word_name(f->name) && !is_remove_method_name(f->name) && !visibility_of_name(f->name)) nt_mark_builtin_call(nt, dm);
    }
    if (f->under) {
      int pred = (f->under > 0 ? f->under : -f->under) - 1, arm = ct_node_at(nt, "StatementsNode", call);
      int w = ct_node_at(nt, f->under > 0 ? "IfNode" : "UnlessNode", call);
      nt_node_set_arr(nt, arm, "body", &dm, 1);
      nt_node_set_ref(nt, w, "predicate", nt_clone_subtree(nt, pred));
      nt_node_set_ref(nt, w, "statements", arm);
      return w;
    }
    if (!f->sg) return dm;
    int sc = ct_node_at(nt, "SingletonClassNode", call), body = ct_node_at(nt, "StatementsNode", call);
    nt_node_set_arr(nt, body, "body", &dm, 1);
    nt_node_set_ref(nt, sc, "expression", ct_node_at(nt, "SelfNode", call));
    nt_node_set_ref(nt, sc, "body", body);
    return sc;
  }
  int site = f->site, blk = nt_clone_subtree(nt, f->block);
  if (f->on) nt_node_set_str(nt, dm, "name", "define_method");
  else if (f->sg) nt_node_set_str(nt, dm, "name", "define_singleton_method");   /* (singleton_class.define_method, too) */
  else if (f->passed) { nt_node_set_str(nt, dm, "name", "define_method"); nt_node_set_int(nt, dm, "attr_module_own", 1); nt_mark_builtin_call(nt, dm); }
  else nt_node_set_str(nt, dm, "name", nt_str(nt, site, nt_int(nt, site, "define_method_name", 0) ? "dm_name" : "name"));
  if (f->lam) {   /* `define_method(:name, -> { })`: the lambda stays the argument */
    int av2[2] = { syms0_of(nt, da), blk };
    nt_node_set_arr(nt, da, "arguments", av2, 2);
    nt_node_set_ref(nt, dm, "block", -1);
  }
  else nt_node_set_ref(nt, dm, "block", blk);
  if (f->passed != 1) ct_bind_fx(b, c, list, f, blk);
  if (!f->on) return dm;
  /* (`Gen.define_method(:name) { }`: in a class_eval of it, whose block stands a level deeper) */
  int k = -1, ce = ct_node_at(nt, "CallNode", call), cb = ct_node_at(nt, "BlockNode", call), cs = ct_node_at(nt, "StatementsNode", call);
  for (const char *p = f->on; *p; ) {
    const char *q = strstr(p, "::");
    size_t l = q ? (size_t)(q - p) : strlen(p);
    char *seg = sp_xmalloc(l + 1);
    memcpy(seg, p, l); seg[l] = 0;
    int cp = ct_node_at(nt, "ConstantPathNode", call);
    nt_node_set_str(nt, cp, "name", seg);
    nt_node_set_ref(nt, cp, "parent", k);
    free(seg);
    k = cp;
    p = q ? q + 2 : p + l;
  }
  odf_deepen(nt, blk, 0);
  nt_node_set_arr(nt, cs, "body", &dm, 1);
  nt_node_set_ref(nt, cb, "parameters", -1);
  nt_node_set_ref(nt, cb, "body", cs);
  nt_node_set_str(nt, ce, "name", "class_eval");
  nt_node_set_ref(nt, ce, "receiver", k);
  nt_node_set_ref(nt, ce, "arguments", -1);
  nt_node_set_ref(nt, ce, "block", cb);
  return ce;
}

/* The statements text effect f's code becomes in class body frame's (class
   cls's, at p), grafted as a class_eval of that text at f's call is
   (sce_graft_text), into *ids (*n): 0 where it may not run there. Only a
   class's body, not a module's. Only defs of
   self's methods (and `NAME = <literal>`, the text's const_set), each unasked by a folded definition query and none a
   hook (the walk fires those at the mixin), nor a class method `extend
   Enumerable` routes (desugar_extend_enumerable reads those), nor one
   singleton_method_added would see. In their bodies: no class, module,
   singleton class, nested def, alias or undef; no constant
   (qualify_colliding_reads and refuse_unreachable_bare_constants read
   every reference, the steps before them its other shapes); no operator
   write (desugar_reopened_op_write); no call that loads, defines, reflects
   or opens a singleton class; and none of the other shapes a step before
   the walk reads (host_prewalk_shape). */
/* A literal a text's constant write may hold: one that names nothing */
static int ct_text_const_lit(const NodeTable *nt, int v) {
  switch (v >= 0 ? nt_kind(nt, v) : NK_NONE) {
  case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    return 1;
  default: return 0;
  }
}
/* Is unfrozen String pointer s one a residual of e's may have mutated? */
static int ct_str_exposed(const CtEnv *e, const char *s) {
  if (!e) return 0;
  if (e->rstr_all) return 1;
  for (int i = 0; i < e->nrstr; i++) if (e->rstr[i] == s) return 1;
  return 0;
}
static int ct_remove_hook_name(const char *dn) {
  return dn && (is_remove_method_name(dn) || sp_streq(dn, "method_defined?") || sp_streq(dn, "method_removed"));
}
/* Does node k of a text name `name`: a Symbol or String literal of it, or a read of a local of
   the macro's (a bare name in the text, which the eval's binding answers) that holds a Symbol or unmutated String
   of it where the text ran? */
static int ct_text_names(const NodeTable *nt, const CtEnv *e, const CtFx *f, int k, const char *name) {
  const char *lit = k >= 0 ? vis_arg_name(nt, k) : NULL;
  if (lit) return ct_eq(lit, name);
  /* (parsed with no frame, the macro's local is a bare variable call `key`, not `key()`;
     a local the text writes itself is none of it) */
  const char *ln = k >= 0 && nt_kind(nt, k) == NK_CallNode && nt_vcall(nt, k) &&
                   nt_ref(nt, k, "receiver") < 0 && nt_ref(nt, k, "arguments") < 0 &&
                   nt_ref(nt, k, "block") < 0 ? nt_str(nt, k, "name") : NULL;
  for (int i = 0; ln && i < f->nsnap; i++) {
    const CtLocal *l = &f->snap[i];
    if (!ct_eq(l->name, ln)) continue;
    if (l->v.k != CT_VALUE || l->v.stale || !l->v.mv.s) return 0;
    if (l->v.mv.k == MV_SYM) return ct_eq(l->v.mv.s, name);
    if (l->v.mv.k == MV_STR) return (l->v.mv.frozen || !ct_str_exposed(e, l->v.mv.s)) && ct_eq(l->v.mv.s, name);
    return 0;
  }
  return 0;
}
/* Did an earlier effect of the same macro call define remove_method, method_defined?, or method_removed? */
static int ct_prior_redefines_remove(Compiler *c, NodeTable *nt, const CtEnv *e, int *const *tid, const int *tn, int fx_idx) {
  for (int g = 0; g < fx_idx; g++) {
    const CtFx *x = &e->fx[g];
    if (x->k == CT_FX_EVAL) {
      int nn = 0;
      int *all = tn[g] > 0 ? nt_subtree_ids(nt, tid[g], tn[g], &nn) : NULL;
      for (int i = 0; i < nn; i++)
        if (nt_kind(nt, all[i]) == NK_DefNode && ct_remove_hook_name(nt_str(nt, all[i], "name"))) { free(all); return 1; }
      free(all);
    } else if (x->k == CT_FX_DEFINE_METHOD) {
      if (ct_remove_hook_name(x->name)) return 1;
    } else if (x->k == CT_FX_ATTR && x->sg) {
      for (int i = 0; i < x->nattrs; i++) if (ct_remove_hook_name(x->attrs[i])) return 1;
    } else if (x->k == CT_FX_RESIDUAL) {
      if (elab_stmt_may_redefine(c, "remove_method", x->site) ||
          elab_stmt_may_redefine(c, "method_defined?", x->site) ||
          elab_stmt_may_redefine(c, "method_removed", x->site))
        return 1;
    }
  }
  return 0;
}
/* Is statement d of a text `remove_method(name) if method_defined?(name, false)` (or `unless !...`'s plain if
   form only) ahead of next, a `def name` of self's? The pair defines the method as the def alone does: the
   class's own method of the name, where it has one, is removed and made again. It differs only for a
   method_removed hook, and where the class gives remove_method or method_defined? a method of its own. */
static int ct_text_remove_then_def(Compiler *c, const NodeTable *nt, const CtEnv *e, const CtFx *f, int cls, LoadPoint p, int d, int next) {
  const char *dn = nt_kind(nt, next) == NK_DefNode && nt_ref(nt, next, "receiver") < 0 ? nt_str(nt, next, "name") : NULL;
  if (!dn || nt_kind(nt, d) != NK_IfNode || nt_ref(nt, d, "subsequent") >= 0) return 0;
  int pr = nt_ref(nt, d, "predicate"), body = nt_ref(nt, d, "statements"), bn = 0, an = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (bn != 1 || nt_kind(nt, pr) != NK_CallNode || nt_kind(nt, bb[0]) != NK_CallNode) return 0;
  const char *pn = nt_str(nt, pr, "name"), *rn = nt_str(nt, bb[0], "name");
  if (!pn || !rn || !sp_streq(pn, "method_defined?") || !is_remove_method_name(rn) ||
      nt_ref(nt, pr, "receiver") >= 0 || nt_ref(nt, bb[0], "receiver") >= 0 ||
      nt_ref(nt, pr, "block") >= 0 || nt_ref(nt, bb[0], "block") >= 0) return 0;
  const int *av = nt_call_args(nt, pr, &an);
  if (an != 2 || nt_kind(nt, av[1]) != NK_FalseNode || !ct_text_names(nt, e, f, av[0], dn)) return 0;
  av = nt_call_args(nt, bb[0], &an);
  if (an != 1 || !ct_text_names(nt, e, f, av[0], dn)) return 0;
  return elab_method_at(c, cls, "method_removed", 1, p, NULL) == ELAB_NO &&
         elab_method_at(c, cls, "remove_method", 1, p, NULL) == ELAB_NO &&
         elab_method_at(c, cls, "method_defined?", 1, p, NULL) == ELAB_NO;
}
/* Text effect f's text with each such line blanked, the lines after it where they were: NULL where it has
   none. The text is parsed with no frame, as the graft parses it, so a local of the macro's reads as a bare
   name. Only a statement that is the whole of its line is taken out. */
static char *ct_text_without_remove(Compiler *c, const CtEnv *e, int *const *tid, const int *tn, int fx_idx, int cls, LoadPoint p) {
  const CtFx *f = &e->fx[fx_idx];
  if (!f->name || !strstr(f->name, "remove_method")) return NULL;
  if (ct_prior_redefines_remove(c, (NodeTable *)c->nt, e, tid, tn, fx_idx)) return NULL;
  SnipFrame sf = { NULL, 0, 1, NULL, 0, -1 };
  NodeTable *t = sp_parse_snippet_in(f->name, &sf);
  if (!t) return NULL;
  int prog = t->root_id, stmts = prog >= 0 ? nt_ref(t, prog, "statements") : -1, sn = 0;
  const int *ss = stmts >= 0 ? nt_arr(t, stmts, "body", &sn) : NULL;
  /* (a def of method_defined?, remove_method, or method_removed in the same text is not in the call point's record) */
  for (int id = 0; id < t->count; id++) {
    if (nt_kind(t, id) == NK_DefNode && ct_remove_hook_name(nt_str(t, id, "name"))) {
      nt_free(t);
      return NULL;
    }
  }
  char *out = NULL;
  for (int i = 0; i + 1 < sn; i++) {
    if (!ct_text_remove_then_def(c, t, e, f, cls, p, ss[i], ss[i + 1])) continue;
    long long line = nt_int(t, ss[i], "node_line", 0);
    int nn = 0, one = line >= 1 && nt_int(t, ss[i + 1], "node_line", 0) > line;
    int *all = one ? nt_subtree_ids(t, &ss[i], 1, &nn) : NULL;
    for (int k = 0; k < nn && one; k++) { long long l = nt_int(t, all[k], "node_line", line); one = l == line; }
    free(all);
    /* the line's text: the statement and blanks, no `;` that could end another statement on it */
    const char *src = out ? out : f->name, *b = src;
    for (long long l = 1; l < line && b; l++) { b = strchr(b, '\n'); if (b) b++; }
    if (!one || !b) continue;
    const char *e = strchr(b, '\n');
    if (!e) e = b + strlen(b);
    const char *q = b;
    while (q < e && (*q == ' ' || *q == '\t')) q++;
    if (strncmp(q, "remove_method", 13) != 0 || memchr(b, ';', (size_t)(e - b)) || memchr(b, '#', (size_t)(e - b))) continue;
    if (!out) out = sp_xstrdup(f->name);
    memset(out + (b - src), ' ', (size_t)(e - b));
  }
  nt_free(t);
  return out;
}
/* `class_eval("", __FILE__, __LINE__)` where the call stands whose place text effect f takes */
static int ct_text_site(NodeTable *nt, const CtFx *f) {
  int av[3] = { ct_node_at(nt, "StringNode", f->block), ct_node_at(nt, "SourceFileNode", f->block), ct_node_at(nt, "SourceLineNode", f->block) };
  nt_node_set_str(nt, av[0], "content", "");
  const char *path = nt_file_path(nt, (int)nt_int(nt, f->block, "node_file", 0));
  if (path) nt_node_set_str(nt, av[1], "content", path);
  int site = ct_node_at(nt, "CallNode", f->block), args = ct_node_at(nt, "ArgumentsNode", f->block);
  int given = 0;
  nt_call_args(nt, f->site, &given);
  nt_node_set_arr(nt, args, "arguments", av, given < 3 ? 2 : 3);   /* (with no line given, the text's first is 1) */
  if (given < 3) nt_subtree_blank(nt, av[2]);
  nt_node_set_str(nt, site, "name", "class_eval");
  nt_node_set_ref(nt, site, "receiver", -1);
  nt_node_set_ref(nt, site, "arguments", args);
  nt_node_set_ref(nt, site, "block", -1);
  static const char *const tags[] = { "mixin_hook_frame", "feature_parent" };
  for (int i = 0; i < 2; i++) {
    long long v = nt_int(nt, f->site, tags[i], -1);
    if (v >= 0) nt_node_set_int(nt, site, tags[i], v);
  }
  return site;
}
static int ct_text_stmts(Compiler *c, HostStep *h, int frame, int cls, LoadPoint p, const CtEnv *e, int *const *tid, const int *tn, int fx_idx, int **ids, int *n) {
  NodeTable *nt = (NodeTable *)c->nt;
  const CtFx *f = &e->fx[fx_idx];
  *ids = NULL; *n = 0;
  char *text = ct_text_without_remove(c, e, tid, tn, fx_idx, cls, p);
  int site = f->block >= 0 ? ct_text_site(nt, f) : f->site;
  int placed = (class_def_is_class(nt, frame) || nt_kind(nt, frame) == NK_ModuleNode) && sce_graft_text(c, h, frame, text ? text : f->name, site, p, ids, n) >= 0;
  free(text);
  if (site != f->site) nt_subtree_blank(nt, site);
  if (!placed) return 0;
  int ok = 1, nn = 0;
  for (int i = 0; i < *n && ok; i++) {
    int d = (*ids)[i], rv = nt_ref(nt, d, "receiver");
    const char *dn = nt_str(nt, d, "name");
    /* `NAME = <literal>` is the text's const_set: the core's at the call,
       with no const_added hook (ct_macro_const_set_ok), its value a
       literal that names nothing (#9898) */
    if (nt_kind(nt, d) == NK_ConstantWriteNode) {
      ok = dn && ct_text_const_lit(nt, nt_ref(nt, d, "value")) &&
           elab_method_at(c, cls, "const_set", 1, p, NULL) == ELAB_NO &&
           elab_method_at(c, cls, "const_added", 1, p, NULL) == ELAB_NO;
      for (int k = 0; k < i && ok; k++)
        ok = !(nt_kind(nt, (*ids)[k]) == NK_ConstantWriteNode && ct_eq(nt_str(nt, (*ids)[k], "name"), dn));
      continue;
    }
    ok = nt_kind(nt, d) == NK_DefNode && dn && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) &&
         ct_name_unasked(c, dn) && !is_definition_hook_name(dn) &&
         (rv < 0 || (extend_enumerable_name_index(dn) < 0 && elab_method_at(c, cls, "singleton_method_added", 1, p, NULL) == ELAB_NO));
  }
  int *all = ok ? nt_subtree_ids(nt, *ids, *n, &nn) : NULL;
  for (int i = 0; i < nn && ok; i++) {
    int id = all[i], top = 0;
    const char *nm = nt_str(nt, id, "name");
    for (int t = 0; t < *n && !top; t++) top = (*ids)[t] == id;
    switch (nt_kind(nt, id)) {
    case NK_ConstantWriteNode: ok = top; break;   /* (a text const_set, above) */
    case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: case NK_AliasMethodNode:
    case NK_AliasGlobalVariableNode: case NK_UndefNode:
    case NK_ConstantReadNode: case NK_ConstantPathNode: case NK_ConstantOperatorWriteNode:
    case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode: case NK_ConstantTargetNode:
      ok = 0;
      break;
    case NK_DefNode: ok = top; break;
    case NK_CallNode:
      ok = !is_load_effect_call(nm) && !is_reflective_access(nm) && !is_definition_hook_name(nm) &&
           !is_singleton_class_name(nm);
      break;
    default: break;
    }
    if (nt_str(nt, id, "binary_operator")) ok = 0;
  }
  free(all);
  /* the precondition rule: none of the shapes the steps before the walk read */
  if (ok) ok = host_prewalk_shape(nt, *ids, *n) < 0;
  if (!ok) {
    for (int i = 0; i < *n; i++) nt_subtree_blank(nt, (*ids)[i]);
    free(*ids); *ids = NULL; *n = 0;
  }
  return ok;
}

/* The form's state, freed; unless placed, the text's grafted statements
   are taken out */
static void ct_macro_drop(NodeTable *nt, CtBind *b, CtEnv *e, int **tid, int *tn, int placed) {
  for (int f = 0; f < e->nfx; f++) {
    for (int i = 0; !placed && e->fx[f].k == CT_FX_EVAL && i < tn[f]; i++) nt_subtree_blank(nt, tid[f][i]);
    free(tid[f]);
  }
  free(tid); free(tn);
  ct_bind_free(b);
  ct_env_free(e);
}

/* ---- the class's state, as its body's statements leave it (#10788) ----
   A macro's instance variable of self (`@kind = k`) is the class's: a
   later macro reads what an earlier one wrote (`kind :box`, then
   `constant :SIZE` builds its name from kind). Before a macro call runs,
   the statements of the class's bodies ahead of it are followed: a write
   of a literal, a macro call left as written whose run the evaluator
   followed (CtMacroFacts.scall), and both arms of an `if`, whose states
   meet (a name the arms leave differently is not known). A statement
   that may run code of the program's on self (a call the walk did not
   run as a macro) leaves the state open: nothing not listed is known. */
static CtIv *ct_ivs_at(CtIvs *s, const char *nm) {
  for (int i = 0; i < s->n; i++) if (sp_streq(s->iv[i].name, nm)) return &s->iv[i];
  return NULL;
}
/* may v, or an object it holds, change in place? */
static int ct_mv_object(Mv v);
static int ct_mv_holds_object(Mv v) {
  int n = v.k == MV_ARR ? v.n : v.k == MV_HASH ? 2 * v.n : 0;
  for (int i = 0; i < n; i++) if (ct_mv_object(v.a[i])) return 1;
  return 0;
}
static int ct_mv_object(Mv v) {
  if (v.k == MV_ARR || v.k == MV_HASH) return !v.frozen || ct_mv_holds_object(v);
  return v.k == MV_STR && !v.frozen;
}
static CtIv *ct_ivs_put(CtIvs *s, const char *nm, Mv v, int known) {
  CtIv *x = ct_ivs_at(s, nm);
  if (!x) {
    SP_VEC_ENSURE(s->iv, s->cap, s->n + 1, 8);
    x = &s->iv[s->n++];
    memset(x, 0, sizeof *x);
    x->name = sp_xstrdup(nm);
  }
  if (s->held || (x->held & CT_HELD_WRITE) || ((x->held & CT_HELD_OBJ) && ct_mv_object(v))) known = 0;
  /* (an MV_REF names its object by a read of the class body that wrote
     it, which a later body, maybe another lexical scope, would not read so) */
  x->v = v; x->known = (unsigned char)(known && !mv_holds_ref(v)); x->shared = 0;
  return x;
}
/* code that may write any of them ran: none is known, until a write after,
   or at all where that code is kept */
static void ct_ivs_open(CtIvs *s, int kept) {
  s->open = 1; s->held |= kept != 0;
  for (int i = 0; i < s->n; i++) s->iv[i].known = 0;
}
static void ct_ivs_copy(CtIvs *to, const CtIvs *from) {
  memset(to, 0, sizeof *to);
  SP_VEC_ENSURE(to->iv, to->cap, from->n, 8);
  for (to->n = 0; to->n < from->n; to->n++) {
    to->iv[to->n] = from->iv[to->n];
    to->iv[to->n].name = sp_xstrdup(from->iv[to->n].name);
  }
  to->open = from->open; to->held = from->held; to->lent = from->lent;
}
/* what name nm holds in s: 1 with *v when known */
static int ct_ivs_value(CtIvs *s, const char *nm, Mv *v) {
  CtIv *x = ct_ivs_at(s, nm);
  if (x) { *v = x->v; return x->known; }
  *v = mv_nil();
  return !s->open;
}
/* a := the state either of a and b may be */
static void ct_ivs_meet(CtIvs *a, CtIvs *b) {
  CtIvs m; memset(&m, 0, sizeof m);
  for (int side = 0; side < 2; side++)
    for (int i = 0; i < (side ? b : a)->n; i++) {
      const char *nm = (side ? b : a)->iv[i].name;
      if (ct_ivs_at(&m, nm)) continue;
      Mv va, vb;
      int ka = ct_ivs_value(a, nm, &va), kb = ct_ivs_value(b, nm, &vb);
      CtIv *xa = ct_ivs_at(a, nm), *xb = ct_ivs_at(b, nm);
      CtIv *x = ct_ivs_put(&m, nm, va, ka && kb && va.k != MV_ARR && va.k != MV_HASH && mv_eq(va, vb));
      x->held = (unsigned char)((xa ? xa->held : 0) | (xb ? xb->held : 0));
      x->shared = (unsigned char)((xa && xa->shared) || (xb && xb->shared));
    }
  m.open = a->open || b->open; m.held = a->held || b->held; m.lent = a->lent || b->lent;
  ct_ivs_free(a);
  *a = m;
}

/* a class body call that runs none of the program's code on self */
static int ct_ivs_quiet_call(const char *nm) {
  return nm && (is_class_declaration_call(nm) || is_stmt_output_name(nm) || is_define_method_name(nm) || is_define_singleton_method_name(nm) ||
                sp_streq(nm, "require") || sp_streq(nm, "require_relative") || sp_streq(nm, "private_class_method") ||
                sp_streq(nm, "public_class_method") || sp_streq(nm, "private_constant") || sp_streq(nm, "public_constant"));
}
/* may node id, run in the class body, write self's instance variables:
   an instance variable write, or a call on self that is not quiet (the
   bodies of a def, a class or a singleton class run with another self, or
   later) */
static int ct_def_touches_self(const NodeTable *nt, int id);
/* Does call `call` on self reach a method of the class's singleton the
   record holds whose body writes no instance variable and calls nothing
   on self (`def self.calc_box_size = 32`, which a spliced
   `SIZE = public_send(:calc_box_size)` calls): one that leaves the state
   as it is? A send's literal name is the method's. Its node, or -1 */
static int ct_ivs_quiet_def(Compiler *c, struct CtMacroFacts *f, int call) {
  const NodeTable *nt = c->nt;
  const char *nm = call_sent_name(nt, call, NULL);
  const LrDef *d = NULL;
  if (!nm || !f || f->s_cls < 0 || elab_method_at(c, f->s_cls, nm, 1, f->s_p, &d) != ELAB_YES || !d || d->kind != LR_DEF ||
      d->may || nt_kind(nt, d->node) != NK_DefNode)
    return -1;
  return ct_def_touches_self(nt, nt_ref(nt, d->node, "body")) || ct_def_touches_self(nt, nt_ref(nt, d->node, "parameters")) ? -1 : d->node;
}
/* The access a call of a class ivar's accessor stands for: `@x` and `@x = v`
   of a class body are such calls once a block of the body, or a read,
   names one of its class's ivars (desugar_body_ivars), as is
   `Base.instance_variable_set(:@x, v)`. The accessor's kind + 1
   (class_ivar_accessor_fmt), its ivar's name in iv; 0 for any other node */
enum { CT_CIV_GET = 1, CT_CIV_SET, CT_CIV_DEFINED, CT_CIV_HAS };
static int ct_civ_access(const NodeTable *nt, int id, char *iv, size_t cap) {
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!nm || !is_class_ivar_accessor_name(nm)) return 0;
  for (int k = 0; k < CT_CIV_HAS; k++) {
    size_t l = strlen(class_ivar_accessor_fmt[k]) - 2;   /* (its "%s") */
    if (strncmp(nm, class_ivar_accessor_fmt[k], l) != 0) continue;
    if (iv) snprintf(iv, cap, "@%s", nm + l);
    return k + 1;
  }
  return 0;
}
/* does code id write an instance variable, or call a method on self */
static NtWalkAction ct_def_touches_self_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  switch (nt_kind(nt, id)) {
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: return NT_WALK_SKIP;
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode: case NK_YieldNode: case NK_SuperNode:
  case NK_ForwardingSuperNode: return NT_WALK_STOP;
  case NK_CallNode: {
    int rv = nt_ref(nt, id, "receiver");
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode || ct_civ_access(nt, id, NULL, 0) == CT_CIV_SET) return NT_WALK_STOP;
    break;
  }
  default: break;
  }
  return NT_WALK_CONTINUE;
}
static int ct_def_touches_self(const NodeTable *nt, int id) {
  return nt_walk_preorder(nt, id, ct_def_touches_self_cb, NULL);
}
/* may call id reach code that writes self's ivars by itself: on self, any
   but a quiet one; on another receiver (a local, a block parameter, the
   class by name), one that may reach a method of the class's singleton (a
   macro), or set or read its state by name */
static int ct_ivs_call_writes(Compiler *c, struct CtMacroFacts *f, int id) {
  const NodeTable *nt = c->nt;
  int rv = nt_ref(nt, id, "receiver");
  const char *nm = nt_str(nt, id, "name");
  if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) return !ct_ivs_quiet_call(nm) && ct_ivs_quiet_def(c, f, id) < 0;
  return !nm || is_send_family(nm) || is_ivar_set_name(nm) || is_ivar_remove_name(nm) || is_eval_exec_family(nm) ||
         (f && f->s_cls >= 0 && elab_method_at(c, f->s_cls, nm, 1, f->s_p, NULL) != ELAB_NO);
}
typedef struct { Compiler *c; struct CtMacroFacts *f; } CtIvsWriteCtx;
static NtWalkAction ct_ivs_may_write_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  CtIvsWriteCtx *u = (CtIvsWriteCtx *)ud;
  switch (nt_kind(nt, id)) {
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: return NT_WALK_SKIP;
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode: return NT_WALK_STOP;
  case NK_CallNode: {
    int civ = ct_civ_access(nt, id, NULL, 0);
    if (civ ? civ == CT_CIV_SET : ct_ivs_call_writes(u->c, u->f, id)) return NT_WALK_STOP;
    break;
  }
  default: break;
  }
  return NT_WALK_CONTINUE;
}
static int ct_ivs_may_write(Compiler *c, struct CtMacroFacts *f, int id) {
  CtIvsWriteCtx u = { c, f };
  return nt_walk_preorder(c->nt, id, ct_ivs_may_write_cb, &u);
}
/* Is a block given to a call of this name run where the call stands, and
   not after? An iteration's, but on a constant (a module's own `each`),
   where the program has a method of that name, or on a lazy enumerator,
   which keeps it (`send(:lazy)` may make one) */
static int ct_ivs_block_runs_here(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int rv = nt_ref(nt, id, "receiver");
  if (rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv))) return 0;
  for (; rv >= 0 && nt_kind(nt, rv) == NK_CallNode; rv = nt_ref(nt, rv, "receiver")) if (is_send_family(nt_str(nt, rv, "name"))) return 0;
  static const char *const more[] = { "times", "upto", "downto", "step", "loop", "tap" };
  int is = nm && ct_readonly_call(nm);
  for (size_t i = 0; nm && !is && i < sizeof more / sizeof *more; i++) is = sp_streq(nm, more[i]);
  return is && !an_user_defines_method(c, nm) && an_calls_named_first(c, "lazy") < 0;
}
/* the class's own method that call id, or a Method made of it, runs: how
   the record holds it (ELAB_*), its def in *d */
static int ct_ivs_reaches(Compiler *c, struct CtMacroFacts *f, const char *nm, const LrDef **d) {
  *d = NULL;
  return !nm || !f || f->s_cls < 0 ? ELAB_UNKNOWN : elab_method_at(c, f->s_cls, nm, 1, f->s_p, d);
}
/* May a call that runs def node d leave code behind that writes self's
   ivars later: a lambda, a block that is kept or a Method, made there or in
   a method of the class it calls? */
typedef struct { Compiler *c; struct CtMacroFacts *f; int depth; } CtKeeps;
static int ct_call_keeps(Compiler *c, struct CtMacroFacts *f, int id, int depth);
static NtWalkAction ct_keeps_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  CtKeeps *u = (CtKeeps *)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return NT_WALK_SKIP;
  if (k == NK_LambdaNode) return ct_def_touches_self(nt, nt_ref(nt, id, "body")) ? NT_WALK_STOP : NT_WALK_CONTINUE;
  if (k != NK_CallNode) return NT_WALK_CONTINUE;
  const char *nm = nt_str(nt, id, "name");
  int b = nt_ref(nt, id, "block"), rv = nt_ref(nt, id, "receiver");
  if (is_method_object_maker(nm) && nm[0] != 'i') return NT_WALK_STOP;
  if (b >= 0 && nt_kind(nt, b) == NK_BlockNode && !is_define_method_name(nm) && !ct_ivs_block_runs_here(u->c, id) &&
      ct_def_touches_self(nt, nt_ref(nt, b, "body")))
    return NT_WALK_STOP;
  return (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && ct_call_keeps(u->c, u->f, id, u->depth + 1) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_call_keeps(Compiler *c, struct CtMacroFacts *f, int id, int depth) {
  const LrDef *d;
  const char *nm = call_sent_name(c->nt, id, NULL);
  if (depth > 6) return 1;
  if (!nm) nm = nt_str(c->nt, id, "name");
  if (ct_ivs_reaches(c, f, nm, &d) != ELAB_YES || !d || nt_kind(c->nt, d->node) != NK_DefNode) return 0;
  CtKeeps u = { c, f, depth };
  return nt_walk_preorder(c->nt, nt_ref(c->nt, d->node, "body"), ct_keeps_cb, &u);
}
/* call id may write any of self's ivars: may it at a later point too? In
   code that is kept, where it reaches the class's methods or its state by
   name; anywhere, where it makes a Method of one, or keeps code itself */
static int ct_ivs_call_held(Compiler *c, struct CtMacroFacts *f, int id, int kept) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name"), *sent = call_sent_name(nt, id, NULL);
  const LrDef *d;
  if (sent) nm = sent;
  if (is_method_object_maker(nm) && nm[0] != 'i') {
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    return an < 1 || ct_ivs_reaches(c, f, vis_arg_name(nt, av[0]), &d) != ELAB_NO;
  }
  if (kept && (!nm || is_send_family(nm) || is_ivar_set_name(nm) || is_eval_exec_family(nm) || ct_ivs_reaches(c, f, nm, &d) != ELAB_NO)) return 1;
  return ct_call_keeps(c, f, id, 0);
}
/* Is the ivar of accessor call id the class's whose state is followed: 1,
   another class's (0), or not known (-1)? */
static int ct_civ_of_class(Compiler *c, struct CtMacroFacts *f, int id) {
  int rv = nt_ref(c->nt, id, "receiver");
  if (rv < 0 || nt_kind(c->nt, rv) == NK_SelfNode) return -1;
  int k = nt_is_const_ref_kind(nt_kind(c->nt, rv)) ? elab_class_ref_at(c, rv, NULL) : -1;
  return k < 0 || !f || f->s_cls < 0 ? -1 : k == f->s_cls;
}
/* What code id leaves of st: an ivar it writes by name is not known after
   it, nor is one whose object it may change or hand on (`@x << "z"`,
   `Y = @x`); a call that may write any opens it. In a block that is kept
   (CtIvsRun.kept) both may happen again later. goes: the value of id goes
   on somewhere (CT_GOES), or only what it holds does (CT_GOES_IN: `each`'s
   block, `first`, `map`). deep: class and module bodies as the class's own too (code
   between two of the class's bodies, where a nested header may reopen it:
   `class Object; class Calc`); one in the class's body has a self of its
   own (other), and only names the class's (`Base.instance_variable_set`) */
enum { CT_GOES = 1, CT_GOES_IN };
typedef struct { Compiler *c; struct CtMacroFacts *f; CtIvs *st; int deep, kept, other; } CtIvsRun;
/* ...ivar nm is written */
static void ct_ivs_forget(CtIvsRun *u, const char *nm) {
  if (!nm) { ct_ivs_open(u->st, u->kept); return; }
  CtIv *x = ct_ivs_put(u->st, nm, mv_nil(), 0);
  if (u->kept) x->held |= CT_HELD_WRITE;
}
/* ...the object ivar nm holds goes on: so do those a macro's run may have
   given another ivar too */
static void ct_ivs_hand_on(CtIvsRun *u, const char *nm, int goes) {
  CtIvs *st = u->st;
  CtIv *x = nm ? ct_ivs_at(st, nm) : NULL;
  if (u->kept && nm) {
    if (!x) { Mv v; int known = ct_ivs_value(st, nm, &v); x = ct_ivs_put(st, nm, v, known); }
    x->held |= CT_HELD_OBJ;
  }
  int known = x && x->known, shared = 0;
  if (known && !(goes == CT_GOES_IN ? ct_mv_holds_object(x->v) : ct_mv_object(x->v))) return;
  if (known) x->known = 0;
  for (int i = 0; i < st->n; i++) shared |= st->iv[i].shared;
  for (int i = 0; i < st->n && shared; i++) if (ct_mv_object(st->iv[i].v)) st->iv[i].known = 0;
}
/* what the receiver of read-only call nm gives where its answer goes on by
   goes: itself, what it holds, or nothing */
static int ct_ivs_rgoes(const char *nm, int blk, int goes) {
  static const char *const itself[] = { "each", "each_pair", "each_with_index", "to_a", "to_h", "to_s", "freeze", "tap" };
  if (blk < 0 && ct_scalar_call(nm) && !sp_streq(nm, "to_s")) return 0;
  for (size_t i = 0; goes == CT_GOES && i < sizeof itself / sizeof *itself; i++) if (sp_streq(nm, itself[i])) return CT_GOES;
  return goes || blk >= 0 ? CT_GOES_IN : 0;
}
/* the methods read-only call nm of an Array or a Hash runs on what the
   receiver or an argument holds, at any depth (`["a"].include?(x)` runs
   String#==, `["a"].any?(x)` x's ===), which its own name does not tell. A
   number runs `coerce` of what it is added to or compared with */
static const char *ct_elem_runs(const char *nm, int i) {
  static const struct { const char *nm, *runs[4]; } R[] = {
    { "==", { "==", "hash", "eql?" } }, { "!=", { "==", "hash", "eql?" } }, { "include?", { "==", "hash", "eql?" } },
    { "member?", { "==", "hash", "eql?" } }, { "index", { "==" } }, { "find_index", { "==" } }, { "count", { "==" } }, { "key", { "==" } },
    { "sort", { "<=>", "coerce" } }, { "sort_by", { "<=>", "coerce" } }, { "min", { "<=>", "coerce" } }, { "max", { "<=>", "coerce" } },
    { "sum", { "+", "coerce" } }, { "dig", { "dig" } }, { "any?", { "===" } }, { "all?", { "===" } }, { "none?", { "===" } },
    { "inspect", { "inspect" } }, { "to_s", { "inspect" } }, { "join", { "to_str", "to_ary", "to_s" } }, { "flatten", { "to_ary" } },
    { "eql?", { "eql?", "hash" } }, { "hash", { "hash" } }, { "uniq", { "hash", "eql?" } }, { "-", { "hash", "eql?" } },
    { "&", { "hash", "eql?" } }, { "|", { "hash", "eql?" } }, { "[]", { "hash", "eql?" } }, { "fetch", { "hash", "eql?" } },
    { "key?", { "hash", "eql?" } }, { "has_key?", { "hash", "eql?" } }, { "values_at", { "hash", "eql?" } },
    { "fetch_values", { "hash", "eql?" } }, { "slice", { "hash", "eql?" } }, { "except", { "hash", "eql?" } }, { "merge", { "hash", "eql?" } },
    { "to_h", { "hash", "eql?", "to_ary" } }, { "invert", { "hash", "eql?" } }, { "transform_keys", { "hash", "eql?" } }, { "group_by", { "hash", "eql?" } },
  };
  for (size_t k = 0; k < sizeof R / sizeof *R; k++) if (sp_streq(nm, R[k].nm)) return R[k].runs[i];
  return NULL;
}
/* does v hold a value of kind k, at any depth */
static int ct_mv_holds_kind(Mv v, MvKind k) {
  int n = v.k == MV_ARR ? v.n : v.k == MV_HASH ? 2 * v.n : 0;
  for (int i = 0; i < n; i++) if (v.a[i].k == k || v.a[i].k == MV_REF || ct_mv_holds_kind(v.a[i], k)) return 1;
  return 0;
}
/* May argument (or arguments) id be an object of a class of the program's:
   anything but a literal of a core class, or an Array or Hash of those */
static int ct_arg_may_be_own(const NodeTable *nt, int id) {
  switch (id >= 0 ? nt_kind(nt, id) : NK_NONE) {
  case NK_NONE: return 0;
  case NK_ArgumentsNode: case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_AssocNode: {
    int ch;
    for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); ) if (ct_arg_may_be_own(nt, ch)) return 1;
    return 0;
  }
  default: return !ct_text_const_lit(nt, id);
  }
}
/* Does read-only call nm with arguments args hand its receiver, or what the
   receiver holds, to a method of an argument's class (`"a" == x` runs x's ==
   where x has a to_str, `["a"].sum(x)` x's +)? As ct_ivs_core_changed answers */
static int ct_ivs_arg_changes(Compiler *c, int args, const char *nm) {
  static const char *const takes[] = { "==", "eql?", "+", "===", "coerce" };
  const char *runs;
  if (!ct_arg_may_be_own(c->nt, args)) return 0;
  /* (Comparable's == runs <=>) */
  int eq = an_user_defines_method(c, "==") || an_user_defines_method(c, "<=>");
  if (eq && (sp_streq(nm, "==") || sp_streq(nm, "!="))) return CT_GOES;
  for (int j = 0; (runs = ct_elem_runs(nm, j)); j++)
    for (size_t i = 0; i < sizeof takes / sizeof *takes; i++)
      if (sp_streq(runs, takes[i]) && (i ? an_user_defines_method(c, runs) : eq)) return CT_GOES_IN;
  return 0;
}
/* Is call nm on an object an ivar may hold (an Array, a Hash or a String)
   one the program changes, or does it run one on what that object or an
   argument holds? Its name does not say what it does then: it may change the
   object, whether or not its answer is used. `!=` runs its receiver's `==`.
   Where receiver rv is an ivar whose value is known, only its class counts,
   and those of what it holds -- but not in a block that is kept, which may
   find another value there. What of the object may change: itself (CT_GOES),
   only what it holds (CT_GOES_IN), or nothing (0) */
static int ct_ivs_core_changed(CtIvsRun *u, int rv, int args, const char *nm) {
  static const struct { const char *cls; MvKind k; } C[] = { { "Array", MV_ARR }, { "Hash", MV_HASH }, { "String", MV_STR },
    { "Integer", MV_INT }, { "Symbol", MV_SYM }, { "NilClass", MV_NIL }, { "TrueClass", MV_TRUE }, { "FalseClass", MV_FALSE },
    { "Float", MV_FLT } };
  const NodeTable *nt = u->c->nt;
  char iv[256];
  const char *nmiv = nt_kind(nt, rv) == NK_InstanceVariableReadNode ? nt_str(nt, rv, "name") :
                     ct_civ_access(nt, rv, iv, sizeof iv) == CT_CIV_GET && ct_civ_of_class(u->c, u->f, rv) == 1 ? iv : NULL;
  const CtIv *x = nmiv && !u->kept && !u->other ? ct_ivs_at(u->st, nmiv) : NULL;
  if (x && !x->known) x = NULL;
  if (!u->f) return CT_GOES;
  int in = ct_ivs_arg_changes(u->c, args, nm);
  if (in == CT_GOES) return in;
  for (size_t i = 0; i < sizeof C / sizeof *C; i++) {
    if (i < 3 && (!x || x->v.k == C[i].k)) {
      CtRan ran[2] = { { C[i].cls, nm }, { C[i].cls, "==" } };
      if (ct_ran_changed(u->c, u->f, ran, sp_streq(nm, "!=") ? 2 : 1)) return CT_GOES;
    }
    int held = !x || ct_mv_holds_kind(x->v, C[i].k);
    const char *runs;
    for (int j = 0; !in && (runs = ct_elem_runs(nm, j)); j++) {
      /* (`sum` starts from an Integer or its argument, `["a"] | [1]` asks
         1.eql?("a"), and `["a"].include?(1)` 1 == "a" where an Integer has a
         to_str; `<=>` is asked of what the receiver holds) */
      if (!held && !sp_streq(nm, "sum") && (args < 0 || sp_streq(runs, "<=>"))) continue;
      if (C[i].k == MV_STR && sp_streq(nm, "join")) continue;   /* (join takes a String as it is) */
      CtRan ran = { C[i].cls, runs };
      if (ct_ran_changed(u->c, u->f, &ran, 1)) in = CT_GOES_IN;
    }
  }
  return in;
}
static void ct_ivs_run(CtIvsRun *u, int id, int goes) {
  const NodeTable *nt = u->c->nt;
  if (id < 0) return;
  NodeKind k = nt_kind(nt, id);
  int rgoes = CT_GOES, agoes = CT_GOES, rv = -1, args = -1, blk = -1, here = 1, other = 0;
  switch (k) {
  case NK_DefNode: return;
  case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: other = !u->deep; break;
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode: case NK_InstanceVariableTargetNode: if (!u->other) ct_ivs_forget(u, nt_str(nt, id, "name")); break;
  case NK_InstanceVariableReadNode: if (goes && !u->other) ct_ivs_hand_on(u, nt_str(nt, id, "name"), goes); return;
  case NK_ForNode: rv = nt_ref(nt, id, "collection"); rgoes = CT_GOES_IN; break;
  case NK_LambdaNode: here = 0; break;
  case NK_CallNode: {
    char iv[256];
    const char *nm = nt_str(nt, id, "name");
    int civ = ct_civ_access(nt, id, iv, sizeof iv);
    rv = nt_ref(nt, id, "receiver"); args = nt_ref(nt, id, "arguments"); blk = nt_ref(nt, id, "block");
    if (civ) {
      if (ct_civ_of_class(u->c, u->f, id) == 0) ;
      else if (civ == CT_CIV_SET) ct_ivs_forget(u, iv);
      else if (civ == CT_CIV_GET && goes) ct_ivs_hand_on(u, iv, goes);
      rv = -1;
      break;
    }
    int own = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
    if (u->other && own) ;   /* (that class's self) */
    else if (ct_ivs_call_writes(u->c, u->f, id)) ct_ivs_open(u->st, ct_ivs_call_held(u->c, u->f, id, u->kept));
    /* (a reader's answer is the ivar's object: `list << 1`) */
    else if (own) {
      int d = ct_ivs_quiet_def(u->c, u->f, id);
      if (d >= 0) {
        ct_ivs_run(u, nt_ref(nt, d, "body"), goes);
        ct_ivs_run(u, nt_ref(nt, d, "parameters"), CT_GOES);   /* (`def self.list(v = @list) = v`) */
      }
    }
    /* (a String's to_s is the String) */
    int ro = rv >= 0 && ct_readonly_call(nm);
    int op = rv >= 0 && nm && (sp_streq(nm, "+") || sp_streq(nm, "-") || sp_streq(nm, "&") || sp_streq(nm, "|"));
    int changes = ro || op ? ct_ivs_core_changed(u, rv, args, nm) : CT_GOES;
    if (changes != CT_GOES) {
      rgoes = ro ? ct_ivs_rgoes(nm, blk, goes) : CT_GOES_IN;
      /* (`inject(:<<)` calls it on what the receiver holds) */
      if (!rgoes && (changes || (args >= 0 && (sp_streq(nm, "inject") || sp_streq(nm, "reduce"))))) rgoes = CT_GOES_IN;
    }
    /* (p answers its argument) */
    if (rv < 0 && is_stmt_output_name(nm) && !an_user_defines_method(u->c, nm)) agoes = sp_streq(nm, "p") ? goes : 0;
    here = blk < 0 || ct_ivs_block_runs_here(u->c, id);
    break;
  }
  default: break;
  }
  int gives = k == NK_ArgumentsNode || k == NK_ParenthesesNode || k == NK_StatementsNode;   /* (passes its own on) */
  int ch;
  if (k == NK_EmbeddedStatementsNode) { gives = 1; goes = 0; }
  u->other += other;
  for (NtChildIter ci = nt_children(nt, id); nt_child_next(nt, &ci, &ch); ) {
    if (ch == blk && nt_kind(nt, ch) == NK_BlockNode && is_define_method_name(nt_str(nt, id, "name"))) continue;   /* (an instance's, as a def's) */
    int kept = !here && (k == NK_LambdaNode || ch == blk);
    u->kept += kept;
    ct_ivs_run(u, ch, ch == rv ? rgoes : ch == args ? agoes : gives ? goes : CT_GOES);
    u->kept -= kept;
  }
  u->other -= other;
}
/* Is accessor call id one a block of the class's own body makes of its `@x`
   (`[1].each { |n| @x = n }`), which is followed where the block stands? */
static int ct_civ_of_own_body(struct CtMacroFacts *f, const NodeTable *nt, int id) {
  int p = id < f->count ? f->parent[id] : -1;
  while (p >= 0 && nt_kind(nt, p) != NK_DefNode && !nt_is_class_or_mod_kind(nt_kind(nt, p))) p = p < f->count ? f->parent[p] : -1;
  int h = p >= 0 && nt_kind(nt, p) != NK_DefNode ? nt_ref(nt, p, "constant_path") : -1, rv = nt_ref(nt, id, "receiver");
  return h >= 0 && rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv)) && ct_eq(nt_str(nt, h, "name"), nt_str(nt, rv, "name"));
}
/* the calls of code id, but those of a def, block or lambda in it */
static NtWalkAction ct_ivs_far_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  struct CtMacroFacts *f = (struct CtMacroFacts *)ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) return NT_WALK_SKIP;
  int e = k == NK_BlockArgumentNode ? nt_ref(nt, id, "expression") : -1;
  const char *nm = k == NK_CallNode ? nt_str(nt, id, "name") : e >= 0 && nt_kind(nt, e) == NK_SymbolNode ? nt_str(nt, e, "value") : NULL;
  if (!nm) return NT_WALK_CONTINUE;
  if (k == NK_CallNode) {
    int rv = nt_ref(nt, id, "receiver");
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) return NT_WALK_CONTINUE;
    if (is_class_ivar_accessor_name(nm) && ct_civ_of_own_body(f, nt, id)) return NT_WALK_CONTINUE;
    const char *sent = call_sent_name(nt, id, NULL);
    if (is_send_family(nm) && sent) nm = sent;
  }
  if (is_send_family(nm) || is_method_object_maker(nm) || is_ivar_access(nm) || is_eval_exec_family(nm) || is_class_ivar_accessor_name(nm)) f->far = 1;
  else ct_far_add(f, &f->fars, nm);
  return NT_WALK_CONTINUE;
}
static void ct_ivs_far_code(struct CtMacroFacts *f, const NodeTable *nt, int id) {
  if (id >= 0 && !f->far) nt_walk_preorder(nt, id, ct_ivs_far_cb, f);
}
/* The names that code of the program's, run by a call that does not say so,
   calls on another receiver: those in a def, a block or a lambda (`def to_s =
   Base.list << 1`). far: one of them may be any name, or reads or writes an
   ivar by name. Nodes added since the last question are read then */
static void ct_ivs_far_names(Compiler *c, struct CtMacroFacts *f) {
  const NodeTable *nt = c->nt;
  if (nt->count < f->far_count) f->far_count = 0;
  for (int id = f->far_count; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *w = k == NK_DefNode ? nt_str(nt, id, "name") : an_literal_name(nt, id);
    ct_far_add(f, &f->spelled, w);
    if (w && k == NK_SymbolNode) {   /* (`attr_accessor :x` makes x= too) */
      char set[256];
      if (snprintf(set, sizeof set, "%s=", w) < (int)sizeof set) ct_far_add(f, &f->spelled, set);
      else f->far = 1;
    }
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) {
      ct_ivs_far_code(f, nt, nt_ref(nt, id, "body"));
      ct_ivs_far_code(f, nt, nt_ref(nt, id, "parameters"));
    }
  }
  f->far_count = nt->count;
}
/* may such code reach the state of the class followed */
static int ct_ivs_far(Compiler *c, struct CtMacroFacts *f) {
  if (!f || f->s_cls < 0 || f->far || f->far_cls == f->s_cls + 1) return 1;
  ct_ivs_far_names(c, f);
  /* (a name the program does not spell the class has only where it may have
     any: asked once, by one no program has) */
  int is = f->far || elab_method_at(c, f->s_cls, " ", 1, f->s_p, NULL) != ELAB_NO;
  for (int i = 0; i < f->nboth && !is; i++) is = elab_method_at(c, f->s_cls, f->both[i], 1, f->s_p, NULL) != ELAB_NO;
  if (is) f->far_cls = f->s_cls + 1;
  return is;
}
/* Does code id read an ivar of the class (CT_READS; CT_READS_HERE: in its own
   text, not in a reader's it calls), may it run any method (CT_RUNS), does it
   keep a value under a name (CT_STORES), and does it read a local or a
   constant (CT_NAMES)? Only what is listed runs none:
   `"#{x}"`, `[*x]`, a `case` and `a, b = x` each run one without a call */
enum { CT_READS = 1, CT_RUNS = 2, CT_READS_HERE = 4, CT_STORES = 8, CT_NAMES = 16 };
typedef struct { Compiler *c; struct CtMacroFacts *f; int what; } CtIvsReads;
static NtWalkAction ct_ivs_reads_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  CtIvsReads *u = (CtIvsReads *)ud;
  switch (nt_kind(nt, id)) {
  case NK_DefNode: return NT_WALK_SKIP;
  case NK_InstanceVariableReadNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
    u->what |= CT_READS | CT_READS_HERE; break;
  case NK_InstanceVariableOperatorWriteNode: u->what |= CT_READS | CT_READS_HERE | CT_RUNS; break;   /* (`@x += 1` runs @x's +) */
  case NK_CallNode: {
    int civ = ct_civ_access(nt, id, NULL, 0), rv = nt_ref(nt, id, "receiver");
    if (civ) { if (civ != CT_CIV_SET) u->what |= CT_READS | CT_READS_HERE; break; }
    int d = rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? ct_ivs_quiet_def(u->c, u->f, id) : -1;
    if (d < 0) { u->what |= CT_RUNS; break; }
    /* (the class's own reader does what its body does, and calls nothing on
       self: `other.join` reads what `def self.other = @other` does) */
    CtIvsReads in = { u->c, NULL, 0 };
    nt_walk_preorder(nt, nt_ref(nt, d, "body"), ct_ivs_reads_cb, &in);
    nt_walk_preorder(nt, nt_ref(nt, d, "parameters"), ct_ivs_reads_cb, &in);
    u->what |= in.what & (CT_READS | CT_RUNS | CT_NAMES);
    break;
  }
  case NK_LocalVariableWriteNode: case NK_ConstantWriteNode: u->what |= CT_STORES; break;
  case NK_LocalVariableReadNode: case NK_ConstantReadNode: case NK_ConstantPathNode: u->what |= CT_NAMES; break;
  case NK_StatementsNode: case NK_ParenthesesNode: case NK_ArgumentsNode: case NK_ArrayNode: case NK_SelfNode:
  case NK_ParametersNode: case NK_RequiredParameterNode: case NK_OptionalParameterNode:
  case NK_InstanceVariableWriteNode:
  case NK_StringNode: case NK_SymbolNode: case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: break;
  default: u->what |= CT_RUNS | CT_NAMES; break;   /* (`x += 1` reads x) */
  }
  return NT_WALK_CONTINUE;
}
static void ct_ivs_after(Compiler *c, struct CtMacroFacts *f, int id, int deep, int goes, CtIvs *st) {
  CtIvsRun u = { c, f, st, deep, 0, 0 };
  CtIvsReads r = { c, f, 0 };
  if (id < 0) return;
  ct_ivs_run(&u, id, goes);
  /* a method that runs with an ivar's object at hand, or on it, may change
     any of the state where some code does so by the class's name: here, or in
     any later statement that has the object by another name (`x = @other`, or
     `x = other` by the class's reader, then `x.join`) */
  nt_walk_preorder(c->nt, id, ct_ivs_reads_cb, &r);
  int reads = r.what & CT_READS, runs = r.what & CT_RUNS, stores = r.what & CT_STORES;
  if (((runs && (reads || (st->lent && (r.what & CT_NAMES)))) || (stores && (r.what & CT_READS_HERE))) && ct_ivs_far(c, f)) ct_ivs_open(st, 0);
  if (reads && (runs || stores)) st->lent = 1;
}

static int ct_ivs_list(Compiler *c, struct CtMacroFacts *f, int list, int stop, CtIvs *st);
/* the arms of if or unless node n: its statements, and its else part (an
   ElseNode's statements, or an elsif's IfNode, as a list of one) */
static int ct_ivs_branch(Compiler *c, struct CtMacroFacts *f, int n, int stop, CtIvs *st) {
  const NodeTable *nt = c->nt;
  int is_if = nt_kind(nt, n) == NK_IfNode;
  ct_ivs_after(c, f, nt_ref(nt, n, "predicate"), 0, 0, st);
  int then = nt_ref(nt, n, "statements"), el = nt_ref(nt, n, is_if ? "subsequent" : "else_clause");
  if (stop >= 0) {   /* the arm holding stop, from the state before the if */
    if (nt_subtree_contains(nt, then, stop)) return ct_ivs_list(c, f, then, stop, st);
    if (el >= 0 && nt_kind(nt, el) == NK_ElseNode) return ct_ivs_list(c, f, nt_ref(nt, el, "statements"), stop, st);
    if (el >= 0 && (nt_is_cond_kind(nt_kind(nt, el)))) return ct_ivs_branch(c, f, el, stop, st);
    ct_ivs_open(st, 0);
    return 1;
  }
  CtIvs other;
  ct_ivs_copy(&other, st);
  ct_ivs_list(c, f, then, -1, st);
  if (el >= 0 && nt_kind(nt, el) == NK_ElseNode) ct_ivs_list(c, f, nt_ref(nt, el, "statements"), -1, &other);
  else if (el >= 0) ct_ivs_branch(c, f, el, -1, &other);
  ct_ivs_meet(st, &other);
  ct_ivs_free(&other);
  return 0;
}
/* follow statement list `list` into st, up to statement stop (or within
   the statement that holds it): 1 when stop was reached */
/* statement `nm = value` of the class body */
static void ct_ivs_write(Compiler *c, struct CtMacroFacts *f, const char *nm, int value, CtIvs *st) {
  CtEnv none; memset(&none, 0, sizeof none);
  CtVal v;
  int known = value >= 0 && ct_eval(c->nt, &none, value, &v) && v.k == CT_VALUE && v.mv.k != MV_UNDEF;
  if (known && none.nran) known = f && !ct_ran_changed(c, f, none.ran, none.nran);   /* (`"a".upcase`, String#upcase the program's) */
  ct_ivs_after(c, f, value, 0, CT_GOES, st);
  ct_ivs_put(st, nm, known ? v.mv : mv_nil(), known);
  ct_env_free(&none);
}
/* is value w v, or one v holds? */
static int ct_mv_within(Mv w, Mv v) {
  if (mv_eq(w, v)) return 1;
  int n = v.k == MV_ARR ? v.n : v.k == MV_HASH ? 2 * v.n : 0;
  for (int i = 0; i < n; i++) if (ct_mv_within(w, v.a[i])) return 1;
  return 0;
}
/* A macro's run wrote the ivars of sw, maybe by changing the object one held
   (`@list << x`): another that may hold that object too (shared, and with the
   value the written one had) is not known after */
static void ct_ivs_aliased(CtIvs *st, const CtIvs *sw) {
  for (int i = 0; i < st->n; i++) {
    CtIv *y = &st->iv[i];
    int hit = 0;
    for (int j = 0; j < sw->n; j++) if (sp_streq(sw->iv[j].name, y->name)) hit = -1;
    if (hit || !y->known || !ct_mv_object(y->v)) continue;
    for (int j = 0; j < sw->n && !hit; j++) {
      const CtIv *x = ct_ivs_at(st, sw->iv[j].name);
      if (!x || !(x->shared || y->shared)) continue;
      hit = !x->known || (ct_mv_object(x->v) && (ct_mv_within(x->v, y->v) || ct_mv_within(y->v, x->v)));
    }
    if (hit) y->known = 0;
  }
}
/* what statement s (holding no stop) leaves in st */
static void ct_ivs_stmt(Compiler *c, struct CtMacroFacts *f, int s, CtIvs *st) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, s);
  if (k == NK_InstanceVariableWriteNode) { ct_ivs_write(c, f, nt_str(nt, s, "name"), nt_ref(nt, s, "value"), st); return; }
  if (nt_is_cond_kind(k)) { ct_ivs_branch(c, f, s, -1, st); return; }
  char iv[256];
  if (ct_civ_access(nt, s, iv, sizeof iv) == CT_CIV_SET && ct_civ_of_class(c, f, s) == 1) {
    int an = 0;
    const int *av = nt_call_args(nt, s, &an);
    ct_ivs_write(c, f, iv, an == 1 ? av[0] : -1, st);
    return;
  }
  if (k == NK_CallNode && f)
    for (int j = 0; j < f->nscall; j++)
      if (f->scall[j] == s) {   /* a macro call left as written: what its run wrote */
        int blk = nt_ref(nt, s, "block");
        ct_ivs_after(c, f, nt_ref(nt, s, "arguments"), 0, CT_GOES, st);
        if (blk >= 0) {   /* (which it may keep) */
          CtIvsRun u = { c, f, st, 0, 1, 0 };
          ct_ivs_run(&u, blk, CT_GOES);
        }
        ct_ivs_aliased(st, &f->sw[j]);
        for (int x = 0; x < f->sw[j].n; x++) {
          CtIv *w = &f->sw[j].iv[x];
          ct_ivs_put(st, w->name, w->v, w->known)->shared = (unsigned char)ct_mv_object(w->v);
        }
        if (f->sw[j].open || ct_call_keeps(c, f, s, 0)) ct_ivs_open(st, ct_ivs_call_held(c, f, s, 0));
        return;
      }
  ct_ivs_after(c, f, s, 0, 0, st);
}
static int ct_ivs_list(Compiler *c, struct CtMacroFacts *f, int list, int stop, CtIvs *st) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *b = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? nt_arr(nt, list, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    int s = b[i];
    NodeKind k = nt_kind(nt, s);
    if (s == stop) return 1;
    if (stop >= 0 && nt_subtree_contains(nt, s, stop)) {
      if (nt_is_cond_kind(k)) return ct_ivs_branch(c, f, s, stop, st);
      ct_ivs_open(st, 0);
      return 1;
    }
    ct_ivs_stmt(c, f, s, st);
  }
  return 0;
}
/* follow class cls's bodies up to call, from statement `at` of its opening
   `open` on (0, 0: from the start, with st empty): 1 when call was reached,
   0 when the bodies end first, st open. The state before the statement that
   holds call is kept (b_*): K calls each under an `if` of their own, which
   share no list, are followed once, not K times */
static int ct_ivs_bodies(Compiler *c, struct CtMacroFacts *f, int cls, int call, int open, int at, CtIvs *st) {
  const NodeTable *nt = c->nt;
  for (int i = open, prev = -1;; i++, at = 0) {
    int hdr = -1, body = elab_class_opening_body(c, cls, i, &hdr);
    if (body == -2) { ct_ivs_open(st, 0); return 0; }
    /* between two bodies, code that may reach the class (a call of a
       name the program defines, a nested reopening) leaves the state
       open; two headers in different lists are not followed between */
    if (prev >= 0) {
      int lp = elab_stmt_list(c, prev, NULL), lc = elab_stmt_list(c, hdr, NULL), sn = 0, ip = -1, ic = -1;
      const int *ss = lp >= 0 && lp == lc ? nt_arr(nt, lp, "body", &sn) : NULL;
      for (int k = 0; k < sn; k++) { if (ss[k] == prev) ip = k; if (ss[k] == hdr) ic = k; }
      if (ip < 0 || ic < ip) ct_ivs_open(st, 0);
      for (int k = ip + 1; ip >= 0 && k < ic; k++) ct_ivs_after(c, f, ss[k], 1, 0, st);
    }
    prev = hdr;
    int n = 0;
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int k = at; k < n; k++) {
      if (b[k] != call && !nt_subtree_contains(nt, b[k], call)) { ct_ivs_stmt(c, f, b[k], st); continue; }
      ct_ivs_free(&f->b_st);
      ct_ivs_copy(&f->b_st, st);
      f->b_cls = cls; f->b_open = i; f->b_at = k; f->b_stmt = b[k];
      if (b[k] == call) return 1;
      if (nt_is_cond_kind(nt_kind(nt, b[k]))) return ct_ivs_branch(c, f, b[k], call, st);
      ct_ivs_open(st, 0);
      return 1;
    }
  }
}
/* does the statement b_st stands before still stand where it did */
static int ct_ivs_body_kept(Compiler *c, const struct CtMacroFacts *f, int cls) {
  int body = f->b_stmt >= 0 && f->b_cls == cls ? elab_class_opening_body(c, cls, f->b_open, NULL) : -1, n = 0;
  const int *b = body >= 0 && nt_kind(c->nt, body) == NK_StatementsNode ? nt_arr(c->nt, body, "body", &n) : NULL;
  return f->b_at < n && b[f->b_at] == f->b_stmt;
}
/* class cls's state where call stands: its bodies in the order the walk
   reached them, up to the call */
static void ct_class_state(Compiler *c, struct CtMacroFacts *f, int cls, int call, int list, int j, CtIvs *st) {
  const NodeTable *nt = c->nt;
  int n = 0;
  const int *b = nt_arr(nt, list, "body", &n);
  memset(st, 0, sizeof *st);
  f->s_cls = cls; f->s_p = elab_point_of(c, call);
  /* a call later in the body the last one stood in: on from there, so a
     body of K macro calls is followed once, not K times (c_* the last) */
  if (f->c_list == list && f->c_cls == cls && f->c_ok && j >= f->c_j && j < n) {
    ct_ivs_copy(st, &f->c_st);
    for (int i = f->c_j; i < j; i++) ct_ivs_stmt(c, f, b[i], st);
  }
  else {
    int done = 0;
    if (ct_ivs_body_kept(c, f, cls)) {
      ct_ivs_copy(st, &f->b_st);
      done = ct_ivs_bodies(c, f, cls, call, f->b_open, f->b_at, st);
      if (!done) { ct_ivs_free(st); memset(st, 0, sizeof *st); }   /* (a call ahead of it) */
    }
    if (!done) ct_ivs_bodies(c, f, cls, call, 0, 0, st);
  }
  ct_ivs_free(&f->c_st);
  ct_ivs_copy(&f->c_st, st);
  f->c_cls = cls; f->c_list = list; f->c_j = j; f->c_ok = j < n && b[j] == call;
}

/* Can const_set effect f of a macro run become `NAME = value` at the
   call: the core const_set, with no const_added hook; a name the run sets
   once; a value the evaluator knows and a node spells where the call
   stands (no class it made, and no constant, which names another scope
   in the macro's body than in the class's), or one it does not know,
   whose code runs there bound to the frame's locals (vcode)? The walk records the write
   at its point, and the load record keys it as any written constant. */
static int ct_macro_const_set_ok(Compiler *c, const CtEnv *e, int f, int cls, LoadPoint p) {
  const CtFx *x = &e->fx[f];
  /* (the class's const_set and const_added hook where the call stands, as
     the record holds them: the core's, and none) */
  if (x->names || x->val.k != CT_VALUE || elab_method_at(c, cls, "const_set", 1, p, NULL) != ELAB_NO ||
      elab_method_at(c, cls, "const_added", 1, p, NULL) != ELAB_NO) return 0;
  for (int j = 0; j < e->nfx; j++)   /* (nor one the run gives the class) */
    if ((e->fx[j].k == CT_FX_DEFINE_METHOD && e->fx[j].sg && (ct_eq(e->fx[j].name, "const_set") || ct_eq(e->fx[j].name, "const_added"))) ||
        e->fx[j].k == CT_FX_EVAL) return 0;
  for (int j = 0; j < f; j++) if (e->fx[j].k == CT_FX_CONST_SET && ct_eq(e->fx[j].name, x->name)) return 0;
  return x->vcode || ct_spellable(e, NULL, x->val);
}

/* Is statement list `list` the class body `body`, an arm of an if or unless among its statements, or the body of a
   begin there (at any depth)? */
static int ct_body_arm(const NodeTable *nt, int body, int list) {
  if (body == list) return 1;
  int n = 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, b[i]) == NK_BeginNode && ct_body_arm(nt, nt_ref(nt, b[i], "statements"), list)) return 1;
    for (int s = b[i]; s >= 0 && (nt_is_cond_kind(nt_kind(nt, s))); ) {
      int is_if = nt_kind(nt, s) == NK_IfNode, el = nt_ref(nt, s, is_if ? "subsequent" : "else_clause");
      if (ct_body_arm(nt, nt_ref(nt, s, "statements"), list)) return 1;
      if (el >= 0 && nt_kind(nt, el) == NK_ElseNode) return ct_body_arm(nt, nt_ref(nt, el, "statements"), list);
      s = el;
    }
  }
  return 0;
}

/* A macro call the form leaves as written, whose run the evaluator
   followed: the instance variables of self it writes when it runs (a
   statement left as written that may write others leaves the state open) */
static void ct_state_note(Compiler *c, HostStep *h, int call, CtEnv *e, int seeded, const int *seed_nw) {
  struct CtMacroFacts *f = ct_macro_facts(c, h);
  if (f->nscall == f->cscall) {
    f->cscall = f->cscall ? f->cscall * 2 : 8;
    f->scall = sp_xrealloc(f->scall, sizeof *f->scall * (size_t)f->cscall);
    f->sw = sp_xrealloc(f->sw, sizeof *f->sw * (size_t)f->cscall);
  }
  CtIvs *w = &f->sw[f->nscall];
  memset(w, 0, sizeof *w);
  f->scall[f->nscall++] = call;
  for (int i = 0; i < e->nivar; i++)
    if (i >= seeded || e->ivar[i].nw != seed_nw[i])
      ct_ivs_put(w, e->ivar[i].name, e->ivar[i].v.mv, e->ivar[i].v.k == CT_VALUE && e->ivar[i].v.mv.k != MV_UNDEF);
  int only = 1;   /* its effects are self's instance variables alone */
  for (int i = 0; i < e->nfx; i++) {
    int ivw = e->fx[i].k == CT_FX_RESIDUAL && nt_kind(c->nt, e->fx[i].site) == NK_InstanceVariableWriteNode;
    if (e->fx[i].k == CT_FX_RESIDUAL && !ivw && ct_ivs_may_write(c, f, e->fx[i].site)) w->open = 1;
    only &= ivw || e->fx[i].k == CT_FX_LOCAL;
  }
  /* such a call leaves the class as the macro form follows it: a later
     macro call asks the record past it (elab_opaque_before_bar_state) */
  if (only && !w->open) nt_node_set_int((NodeTable *)c->nt, call, "ct_state_only", 1);
}

/* Did the program change a core method a table loop ran, as the record has
   it at the loop's point: a version of the program's that a call on the
   core class (or, for one the program does not reopen, on Object) finds
   there, or a method the walk's macros have defined of that name */
static int ct_loop_core_changed_at(const CtLoopAt *at, const CtRan *ran, int n) {
  Compiler *c = at->c;
  HostStep *h = elab_walk_host(c);
  struct CtMacroFacts *f = h ? ct_macro_facts(c, h) : NULL;
  int obj = comp_core_class(c, CORE_OBJECT);
  for (int i = 0; i < n; i++) {
    if (f && elab_made_has(&f->made, ran[i].meth)) return 1;
    int k = ran[i].cls ? comp_builtin_class_named(c, ran[i].cls) : -1;
    if (k < 0) k = obj;
    if (k >= 0 && elab_method_at(c, k, ran[i].meth, 0, at->p, NULL) != ELAB_NO) return 1;
  }
  return 0;
}

/* A table loop (ct_try_loop), statement j of class or module body list
   `list`, run by the walk at its point: a loop that makes no class, its
   questions answered by the record there (#10791). The first statement now
   in its place, or -1 where it stays as written. */
int ct_table_loop_form(Compiler *c, int st, int list, int j) {
  NodeTable *nt = (NodeTable *)c->nt;
  HostStep *h = elab_walk_host(c);
  int bn = 0, frame = -1;
  const int *bb = nt_arr(nt, list, "body", &bn);
  if (!h || nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "block") < 0 || j >= bn || bb[j] != st ||
      elab_stmt_list(c, st, &frame) != list ||
      !class_def_opens_frame(nt, frame) || class_def_body(nt, frame) != list)
    return -1;
  /* the loop's shape first (`H.each { |k, v| ... }`, H a constant): the
     walk's facts are made once, when first asked, and a call of another
     shape must not make them ahead of the macros that read them */
  int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
  const char *meth = nt_str(nt, st, "name");
  if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode || nt_ref(nt, st, "arguments") >= 0 ||
      nt_kind(nt, blk) != NK_BlockNode || !meth || !is_each_or_pair(meth))
    return -1;
  CtLoopAt at = { c, elab_self_at(c, st), elab_point_of(c, st), NULL };
  if (at.cls < 0) return -1;
  struct CtMacroFacts *f = ct_macro_facts(c, h);
  if (!f->cidx) f->cidx = ct_const_idx(nt, f->count);
  at.idx = f->cidx;
  int *before = sp_xmalloc(sizeof(int) * ((size_t)bn + 1));
  memcpy(before, bb, sizeof(int) * (size_t)bn);
  int *out = NULL, n = 0, cap = 0, pcount = f->count, *parent = f->parent;
  for (int k = 0; k < j; k++) ct_push(&out, &n, &cap, before[k]);
  int ok = ct_try_loop(nt, &parent, &pcount, before, j, &out, &n, &cap, &at);
  if (!ok) { free(out); free(before); return -1; }
  int nout = n - j;
  for (int k = j + 1; k < bn; k++) ct_push(&out, &n, &cap, before[k]);
  nt_node_set_arr(nt, list, "body", out, n);
  free(out); free(before);
  comp_grow_node_arrays(c);
  host_splice(c, h, frame, list, j, nout, NULL, NULL);
  comp_grow_node_arrays(c);
  bb = nt_arr(nt, list, "body", &bn);
  /* the constants the loop's writes give values to are written by the
     source from now on: a later write of one is a second write, not the
     only one (lr_const_final) */
  for (int k = j; k < j + nout && k < bn; k++) elab_note_spliced_const_write(c, bb[k]);
  int first = bb[j];
  elab_walk_replace(c, st, first);
  return first;
}

/* The macro call `call`, statement j of class body list `list` (or of an
   if's arm in it), run: the first statement now in its place, or -1 where
   it stays as written */
/* The ffi gem's declarations on a class that extends FFI::Library
   (`ffi_lib FFI::Library::LIBC`, `attach_function ...`): FFI::Library's own
   methods (packages/ffi/ffi.rb), which write the class's @ffi_* instance
   variables and nothing a macro reads otherwise. The evaluator cannot
   follow them (they open the library natively), so the record keeps each
   as code it does not follow; noted as a call that writes those variables,
   their values not known, a later macro call is expanded past it, and one
   that reads them is refused as before. */
static const char *const ct_ffi_ivars[] = { "@ffi_convention", "@ffi_enums", "@ffi_functions", "@ffi_lib_flags",
                                            "@ffi_libs", "@ffi_typedefs", "@ffi_variable_refs", "@ffi_variables", NULL };
static int ct_ffi_decl_note(Compiler *c, HostStep *h, int call, int cls, LoadPoint p) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *name = nt_str(nt, call, "name");
  const LrDef *d = NULL;
  if (!is_ffi_decl_name(name) || elab_method_at(c, cls, name, 1, p, &d) != ELAB_YES || !d || d->kind != LR_DEF ||
      d->node < 0 || nt_kind(nt, d->node) != NK_DefNode)
    return 0;
  const char *fp = nt_file_path(nt, (int)nt_int(nt, d->node, "node_file", -1));
  size_t fl = fp ? strlen(fp) : 0;
  if (fl < 11 || strcmp(fp + fl - 11, "/ffi/ffi.rb") != 0) return 0;
  struct CtMacroFacts *f = ct_macro_facts(c, h);
  if (f->nscall == f->cscall) {
    f->cscall = f->cscall ? f->cscall * 2 : 8;
    f->scall = sp_xrealloc(f->scall, sizeof *f->scall * (size_t)f->cscall);
    f->sw = sp_xrealloc(f->sw, sizeof *f->sw * (size_t)f->cscall);
  }
  CtIvs *w = &f->sw[f->nscall];
  memset(w, 0, sizeof *w);
  f->scall[f->nscall++] = call;
  for (int i = 0; ct_ffi_ivars[i]; i++) ct_ivs_put(w, ct_ffi_ivars[i], mv_nil(), 0);
  nt_node_set_int(nt, call, "ct_state_only", 1);
  return 1;
}

/* Does tree `id` hold a define_method of a computed name that the scope
   walk made a refusal (define_method_name 1), or an attr_* call of one
   (attr_name) or of a splat? */
static NtWalkAction ct_holds_dm_refusal_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return (nt_kind(nt, id) == NK_CallNode && (nt_int(nt, id, "define_method_name", 0) == 1 || nt_pass_flag(nt, id, NT_PF_ATTR_NAME) ||
                                              nt_pass_flag(nt, id, NT_PF_ATTR_SPLAT)))
         ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_holds_dm_refusal(const NodeTable *nt, int id) {
  return nt_walk_preorder(nt, id, ct_holds_dm_refusal_cb, NULL);
}

/* A run that defined nothing (a macro that returned early, `return if
   name == :id`; fluentd's `attr_accessor(name) unless RESERVED.include?(name.to_s)`
   for a reserved name) is still the macro's form when a def it ran holds
   such a define_method or attr_* call: left as written, the call would
   reach that refusal, where CRuby runs the same branch and defines nothing */
static int ct_ran_dm_refusal(const NodeTable *nt, const CtEnv *e) {
  for (int i = 0; i < e->nframes; i++)
    if (ct_holds_dm_refusal(nt, nt_ref(nt, e->frames[i].def, "body"))) return 1;
  return 0;
}

/* Did the run declare an accessor by a name its call computes? Where the program has an attr_* method of its own
   anywhere, no refusal marks the call. */
static int ct_declared_computed(const NodeTable *nt, const CtEnv *e) {
  for (int f = 0; f < e->nfx; f++) {
    int n = 0;
    const int *av = e->fx[f].k == CT_FX_ATTR && nt_kind(nt, e->fx[f].site) == NK_CallNode ? nt_call_args(nt, e->fx[f].site, &n) : NULL;
    for (int i = 0; i < n; i++) if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode) return 1;
  }
  return 0;
}
/* Did the run take an argument or a default it does not know (`field :a, String`)? The first try stops at one. */
static int ct_took_unknown(const CtEnv *e) {
  for (int f = 0; f < e->nfx; f++) if (e->fx[f].k == CT_FX_CODE && !e->fx[f].names) return 1;
  return 0;
}
/* Did the run follow the class's own method of a word that changes the class: an attr_* that may call Module's (super),
   or one of a builtin class or of Object (core), or another word? What the run defines, nothing too, is what the call does:
   left as written, it would declare its arguments and run no method. */
static NtWalkAction ct_super_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_is_super_kind(nt_kind(nt, id)) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_ran_own_attr(const NodeTable *nt, const CtEnv *e, int core) {
  const char *nm = e->nframes ? nt_str(nt, e->frames[0].def, "name") : NULL;
  if (is_class_body_word_name(nm)) return 1;   /* (without a super too: the word would still be Module's) */
  return is_attr_name(nm) && (core ||
         nt_walk_preorder(nt, nt_ref(nt, e->frames[0].def, "body"), ct_super_cb, NULL));
}

/* Is class or module body frame's value thrown away? As an_value_dropped
   tells, or, where the frame is the last statement of an enclosing class or
   module body, its value that body's, as that body's is (`module Outer;
   module Inner; param :a; end; end` followed by more: Inner's value is
   Outer's, which nothing reads) */
static int ct_frame_dropped(Compiler *c, int frame) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int depth = 0; frame >= 0 && depth < 64; depth++) {
    if (an_value_dropped(c, par, frame)) return 1;
    int st = par[frame], sn = 0;
    const int *ss = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &sn) : NULL;
    if (!ss || ss[sn - 1] != frame) return 0;
    int owner = par[st];
    if (owner < 0 || (nt_kind(nt, owner) != NK_ClassNode && nt_kind(nt, owner) != NK_ModuleNode) || nt_ref(nt, owner, "body") != st)
      return 0;
    frame = owner;
  }
  return 0;
}
/* Is statement n the write of a literal to a constant, a local or a global:
   one that leaves nothing the compiler reads as done where a raise skips it? */
static int ct_writes_literal(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  if (k != NK_ConstantWriteNode && k != NK_LocalVariableWriteNode && k != NK_GlobalVariableWriteNode) return 0;
  switch (nt_kind(nt, nt_ref(nt, n, "value"))) {
  case NK_StringNode: case NK_SymbolNode: case NK_IntegerNode: case NK_FloatNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: return 1;
  default: return 0;
  }
}
/* Does the program define a method `name`, or one on the constant `on`
   (`def ArgumentError.new`)? By the defs' names alone. */
static int ct_def_named(const NodeTable *nt, const char *name, const char *on) {
  int n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_DefNode, &n);
  for (int i = 0; i < n; i++) {
    int rv = nt_ref(nt, v[i], "receiver");
    if (name && sp_streq(nt_str(nt, v[i], "name"), name)) return 1;
    if (on && rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv)) && sp_streq(nt_str(nt, rv, "name"), on)) return 1;
  }
  return 0;
}
/* A node that may raise or leave the statement it is in: any but literals,
   Strings that interpolate, writes of constants and locals (but of a local that
   holds the error a rescue took, ud's: the reference, and a local a statement of
   the clause itself copies it to, `t = e`, which may copy it back, `e = t`),
   reads of a local (of one that holds the error alone: another's to_s may
   raise), its message, inspect, to_s and class, and puts, p, print and warn;
   but for the error's, only where no def of the program's has the name. */
typedef struct { const char *v[8]; int n; } CtErrHolders;
static int ct_err_held(const CtErrHolders *h, const char *name) {
  for (int i = 0; h && name && i < h->n; i++) if (sp_streq(h->v[i], name)) return 1;
  return 0;
}
static NtWalkAction ct_may_leave_cb(const NodeTable *nt, int id, int depth, void *ud) {
  CtErrHolders *h = ud;
  switch (nt_kind(nt, id)) {
  case NK_StatementsNode: case NK_ArgumentsNode: case NK_StringNode: case NK_InterpolatedStringNode: case NK_SymbolNode:
  case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
    return NT_WALK_CONTINUE;
  case NK_LocalVariableWriteNode: {
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    int copy = v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode && ct_err_held(h, nt_str(nt, v, "name"));
    /* (a statement of the clause that copies the error: the local holds it from there on) */
    if (copy && depth == 1) {
      if (!ct_err_held(h, nm) && h->n < 8) h->v[h->n++] = nm;
      return ct_err_held(h, nm) ? NT_WALK_SKIP : NT_WALK_STOP;
    }
    return ct_err_held(h, nm) ? NT_WALK_STOP : NT_WALK_CONTINUE;
  }
  case NK_ConstantWriteNode: return NT_WALK_CONTINUE;
  case NK_LocalVariableReadNode: return !h || ct_err_held(h, nt_str(nt, id, "name")) ? NT_WALK_CONTINUE : NT_WALK_STOP;
  case NK_CallNode: {
    int rv = nt_ref(nt, id, "receiver"), ac = 0;
    const char *nm = nt_str(nt, id, "name");
    nt_call_args(nt, id, &ac);
    /* (the error's own are Exception's, which no body opens: ct_rescue_takes) */
    int own = h && rv >= 0 && nt_kind(nt, rv) == NK_LocalVariableReadNode && ct_err_held(h, nt_str(nt, rv, "name"));
    if (!nm || nt_ref(nt, id, "block") >= 0 || (!own && ct_def_named(nt, nm, NULL))) return NT_WALK_STOP;
    if (rv < 0) return sp_streq(nm, "puts") || sp_streq(nm, "p") || sp_streq(nm, "print") || sp_streq(nm, "warn") ? NT_WALK_CONTINUE : NT_WALK_STOP;
    return nt_kind(nt, rv) == NK_LocalVariableReadNode && ac == 0 &&
           (sp_streq(nm, "message") || sp_streq(nm, "inspect") || sp_streq(nm, "to_s") || sp_streq(nm, "class")) ? NT_WALK_CONTINUE : NT_WALK_STOP;
  }
  default: return sp_streq(nt_type(nt, id), "EmbeddedStatementsNode") ? NT_WALK_CONTINUE : NT_WALK_STOP;
  }
}
/* Does builtin class `name` stay as it is built: the program opens neither
   it nor its singleton class, and has no def on it (`def TypeError.===`)? */
static int ct_class_as_built(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  if (!elab_builtin_class_stays(c, name) || ct_def_named(nt, NULL, name)) return 0;
  int n = 0;
  const int *v = nt_nodes_of_kind(nt, NK_SingletonClassNode, &n);
  for (int i = 0; i < n; i++) {
    int x = nt_ref(nt, v[i], "expression");
    if (nt_is_const_ref_kind(nt_kind(nt, x)) && sp_streq(nt_str(nt, x, "name"), name)) return 0;
  }
  return 1;
}
/* Does begin `beg` take the error of `raise`, and go on after it: a
   raise of ArgumentError, TypeError, RuntimeError or StandardError with at
   most a message that raises nothing itself (or of a message alone), a
   rescue that names that class or none, no ensure, and in each clause only
   what does not leave it (ct_may_leave_cb)? What the program may change of
   these classes is asked by the forms of a def and a class body. */
static int ct_rescue_takes(Compiler *c, int beg, int raise) {
  static const char *const standard[] = { "ArgumentError", "TypeError", "RuntimeError", "StandardError" };
  const NodeTable *nt = c->nt;
  int ac = 0, takes = 0, known = 0;
  const int *av = nt_call_args(nt, raise, &ac);
  if (ac < 1 || ac > 2 || nt_ref(nt, beg, "ensure_clause") >= 0) return 0;
  const char *nm = nt_kind(nt, av[0]) == NK_ConstantReadNode ? nt_str(nt, av[0], "name") : ac == 1 ? "RuntimeError" : NULL;
  int msg = nt_kind(nt, av[0]) == NK_ConstantReadNode ? (ac == 2 ? av[1] : -1) : av[0];
  for (int i = 0; nm && i < 4; i++) known |= sp_streq(nm, standard[i]);
  if (!known) return 0;
  /* (what makes and matches the error) */
  if (!ct_class_as_built(c, nm) || !ct_class_as_built(c, "StandardError") || !ct_class_as_built(c, "Exception") ||
      !ct_class_as_built(c, "Module")) return 0;
  if (msg >= 0 && ((nt_kind(nt, msg) != NK_StringNode && nt_kind(nt, msg) != NK_InterpolatedStringNode) ||
                   nt_walk_preorder(nt, msg, ct_may_leave_cb, NULL))) return 0;
  for (int r = nt_ref(nt, beg, "rescue_clause"); r >= 0; r = nt_ref(nt, r, "subsequent")) {
    int en = 0;
    const int *ev = nt_arr(nt, r, "exceptions", &en);
    int ref = nt_ref(nt, r, "reference");
    if (ref >= 0 && nt_kind(nt, ref) != NK_LocalVariableTargetNode) return 0;
    const char *err = ref >= 0 ? nt_str(nt, ref, "name") : NULL;
    CtErrHolders held = { { err }, err ? 1 : 0 };
    if (nt_walk_preorder(nt, nt_ref(nt, r, "statements"), ct_may_leave_cb, &held)) return 0;
    if (!en) takes = 1;
    for (int i = 0; i < en; i++) {
      if (nt_kind(nt, ev[i]) != NK_ConstantReadNode || !ct_class_as_built(c, nt_str(nt, ev[i], "name"))) return 0;
      takes |= sp_streq(nt_str(nt, ev[i], "name"), nm);
    }
  }
  return takes;
}
/* Is each effect of run `e` ahead of the raise that ends it one the run
   followed? Code left as written may raise first, another error. */
static int ct_followed_to_raise(const CtEnv *e) {
  if (e->raise_unsure) return 0;
  for (int f = 0; f < e->nfx; f++)
    if ((e->fx[f].k == CT_FX_RESIDUAL && e->fx[f].site != e->raise_at) || e->fx[f].k == CT_FX_EVAL || e->fx[f].k == CT_FX_CONST_SET) return 0;
  return 1;
}
/* May the raise that ends `call`, a statement of a class body, be written
   there? A method that a macro, an alias or some defs make after a raise
   (`many :z`, `def to_s`), or an instance variable set there, is read as made
   or set though the statement did not run. So only where the call stands in
   class bodies and statement lists alone, out to a begin with no else whose
   rescue takes the error (ct_rescue_takes), and each statement that the raise
   skips on the way writes a literal (ct_writes_literal). */
static int ct_raise_skips_none(Compiler *c, int call, int raise) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int n = call, up = par[n]; up >= 0; n = up, up = par[up]) {
    NodeKind k = nt_kind(nt, up);
    if (k == NK_StatementsNode) {
      int bn = 0, i = 0;
      const int *b = nt_arr(nt, up, "body", &bn);
      while (i < bn && b[i] != n) i++;
      if (i == bn) return 0;
      while (++i < bn) if (!ct_writes_literal(nt, b[i])) return 0;
    }
    else if (k == NK_BeginNode)
      return nt_ref(nt, up, "statements") == n && nt_ref(nt, up, "else_clause") < 0 && ct_rescue_takes(c, up, raise);
    else if (!nt_is_class_or_mod_kind(k)) return 0;
  }
  return 0;
}

static int ct_macro_form_as(Compiler *c, int call, int list, int j, int raise_plain, int more, int whole);
enum { CT_LEFT_MACRO = -3 };
static int ct_holds_dm_refusal(const NodeTable *nt, int id);
/* Can a run give a text, or a class variable by a computed name
   (ct_more_needed)? Only where the program has a class_eval or module_eval
   with a positional argument, or class_variable_set, or names one as a send
   may take it. A grafted text comes from such a call, so it is asked once. */
static int ct_text_word(const char *s) {
  return s && (is_class_eval_text_name(s) || sp_streq(s, "class_variable_set"));
}
static int ct_may_write_text(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    const char *name = nt_str(nt, n, "name");
    int argc = 0;
    if (!ct_text_word(name)) continue;
    nt_call_args(nt, n, &argc);
    if (argc > 0 || !is_class_eval_text_name(name)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_SymbolNode, n) if (ct_text_word(nt_str(nt, n, "value"))) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, n) if (ct_text_word(nt_str(nt, n, "content"))) return 1;
  return 0;
}
/* Does the program make a method by a name it computes, in a method (define_method_name 1: refused unless a run of
   the macro takes it), or an accessor by a local, a call's value or an interpolation, or a splat of one (`attr_reader(*names)`), or has it
   an attr_* method of its own, whose super declares? Or a define_method with a block in a class method, which may
   read a parameter of it? */
static NtWalkAction ct_dm_block_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_kind(nt, id) == NK_CallNode && is_define_method_name(nt_str(nt, id, "name")) && nt_ref(nt, id, "block") >= 0
         ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_may_define_computed(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_DefNode, n)
    if (is_attr_name(nt_str(nt, n, "name")) ||
        (nt_ref(nt, n, "parameters") >= 0 && nt_walk_preorder(nt, nt_ref(nt, n, "body"), ct_dm_block_cb, NULL))) return 1;
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    if (nt_int(nt, n, "define_method_name", 0) == 1) return 1;
    const char *nm = nt_str(nt, n, "name");
    if (!nm || strncmp(nm, "attr", 4)) continue;
    int an = 0;
    const int *av = nt_call_args(nt, n, &an);
    int x = an > 0 ? av[0] : -1;
    if (x >= 0 && nt_kind(nt, x) == NK_SplatNode) x = nt_ref(nt, x, "expression");
    NodeKind k = x >= 0 ? nt_kind(nt, x) : NK_SymbolNode;
    if (k == NK_LocalVariableReadNode || k == NK_CallNode || k == NK_InterpolatedSymbolNode || k == NK_InterpolatedStringNode) return 1;
  }
  return 0;
}
/* See analyze_internal.h. */
void ct_note_computed_definer(Compiler *c) {
  HostStep *h = elab_walk_host(c);
  if (h && h->ct && h->ct->texts) h->ct->texts = 2;
}
int ct_macro_form(Compiler *c, int call, int list, int j) {
  HostStep *h = elab_walk_host(c);
  if (h && h->ct) h->ct->met_alias = 0;
  int first = ct_macro_form_as(c, call, list, j, 0, 0, 1);
  if (first == -2) return -1;
  if (first >= 0) return first;
  /* (no facts: the run did not get as far as making them, nor would the second) */
  h = elab_walk_host(c);
  struct CtMacroFacts *f = h ? h->ct : NULL;
  if (f && !f->texts) f->texts = ct_may_write_text(c->nt) || ct_may_define_computed(c->nt) ? 2 : 1;
  /* (nothing for the second try to add, unless the first stopped at an alias, which only the second follows) */
  int once = f && f->texts == 1 && !f->met_alias;
  if (once && first != CT_LEFT_MACRO) return first;
  int second = once ? -1 : ct_macro_form_as(c, call, list, j, 0, 1, 0);
  /* (neither run is whole: the first, which leaves the other macro's call to be taken where it then stands) */
  if (second < 0 && first == CT_LEFT_MACRO) second = ct_macro_form_as(c, call, list, j, 0, 0, 0);
  return second < 0 ? -1 : second;
}
static NtWalkAction ct_is_node_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)nt; (void)depth;
  return id == *(const int *)ud ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
/* Did the run leave as written a call that hands locals of the run's to a macro it went into, one that makes methods by
   names it computes, itself or in a loop's block (`names.each { |n| one(n) }`)? Where the call then stands, those locals
   tell the macro no names. */
static int ct_left_macro(const NodeTable *nt, const CtEnv *e) {
  for (int f = 0; f < e->nfx; f++) {
    if (e->fx[f].k != CT_FX_RESIDUAL || nt_kind(nt, e->fx[f].site) != NK_CallNode) continue;
    for (int i = 1; i < e->nframes; i++)
      if (nt_ref(nt, e->frames[i].call, "arguments") >= 0 && nt_walk_preorder(nt, e->fx[f].site, ct_is_node_cb, &e->frames[i].call) &&
          ct_holds_dm_refusal(nt, nt_ref(nt, e->frames[i].def, "body")))
        return 1;
  }
  return 0;
}
/* is value v one a hidden local holds, or an Array or Hash that holds such a one? (Not told past a depth or a number
   of containers: a child two elements share is walked once per path to it.) */
static int ct_mv_hidden(Mv v, int depth, int *budget) {
  if (v.k == MV_REF) return v.i < 0;
  if ((v.k != MV_ARR && v.k != MV_HASH) || depth > 16 || --*budget < 0) return 0;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) if (ct_mv_hidden(v.a[i], depth + 1, budget)) return 1;
  return 0;
}
/* does define_method effect f's block read a local of the macro's whose value the run does not know? */
static int ct_reads_unknown(const NodeTable *nt, const CtEnv *e, const CtFx *f) {
  const CtFrame *fr = &e->frames[f->frame];
  for (int i = 0; i < fr->nloc && f->passed != 1; i++) {
    const CtVal *v = &fr->loc[i].v;
    int budget = 4096;
    if ((v->k == CT_CODE || v->k == CT_VALUE) && ct_reads_name(nt, f->block, fr->loc[i].name) &&
        (v->k == CT_CODE || ct_mv_hidden(v->mv, 0, &budget))) return 1;
  }
  return 0;
}
/* Does the run that CtEnv.more widened do what the call cannot do when the
   program runs: a text, an object a local holds, a class variable by a computed name, a method
   or an accessor made in a loop by one, of a splat or by a super, or a method whose
   block reads an argument the run does not know? Another call stays as it is without the second try. */
static int ct_more_needed(const NodeTable *nt, const CtEnv *e) {
  for (int f = 0; f < e->nfx; f++)
    if (e->fx[f].k == CT_FX_EVAL || e->fx[f].k == CT_FX_CVAR_SET || e->fx[f].runs || (e->fx[f].k == CT_FX_DEFINE_METHOD && ct_reads_unknown(nt, e, &e->fx[f])) ||
        ((e->fx[f].k == CT_FX_DEFINE_METHOD || e->fx[f].k == CT_FX_ATTR) && e->fx[f].looped) ||
        (e->fx[f].k == CT_FX_ATTR && (nt_pass_flag(nt, e->fx[f].site, NT_PF_ATTR_SPLAT) || nt_is_super_kind(nt_kind(nt, e->fx[f].site))))) return 1;
  return 0;
}
static int ct_answer_scalar(Mv v) {
  return v.k == MV_NIL || v.k == MV_TRUE || v.k == MV_FALSE || v.k == MV_SYM || v.k == MV_INT || v.k == MV_FLT ||
         (v.k == MV_STR && v.frozen && v.lit);
}
/* May code `id` hold on to the object its local nm holds? Text that interpolates it does not, nor does a plain question
   about it (`names.size`); a lambda or a block that reads it may run later. */
typedef struct { Compiler *c; const char *nm; } CtHold;
static NtWalkAction ct_may_hold_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  const CtHold *h = ud;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LambdaNode || nt_is_block_kind(k)) return ct_reads_name(nt, id, h->nm) ? NT_WALK_STOP : NT_WALK_SKIP;
  if (k == NK_EmbeddedStatementsNode) {
    int st = nt_ref(nt, id, "statements"), n = 0;
    const int *b = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    if (n == 1 && nt_kind(nt, b[0]) == NK_LocalVariableReadNode) return NT_WALK_SKIP;
  }
  if (k == NK_CallNode && nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_LocalVariableReadNode && nt_ref(nt, id, "arguments") < 0 &&
      nt_ref(nt, id, "block") < 0 && str_in(nt_str(nt, id, "name"), (const char *const[]){ "size", "length", "empty?", "inspect", NULL }) &&
      !an_user_defines_method(h->c, nt_str(nt, id, "name"))) return NT_WALK_SKIP;
  return k == NK_LocalVariableReadNode && sp_streq(nt_str(nt, id, "name"), h->nm) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
/* ...effect x, a statement left as written, which runs once, there: nor does a puts, print or p on self given it */
static int ct_fx_may_hold(Compiler *c, const CtFx *x, const char *nm) {
  const NodeTable *nt = c->nt;
  int code = ct_fx_code(x, nt), an = 0;
  if (x->k != CT_FX_RESIDUAL) return ct_reads_name(nt, code, nm);
  CtHold h = { c, nm };
  const char *cn = nt_kind(nt, code) == NK_CallNode ? nt_str(nt, code, "name") : NULL;
  if (!cn || nt_ref(nt, code, "receiver") >= 0 || nt_ref(nt, code, "block") >= 0 || !is_stmt_output_name(cn) || an_user_defines_method(c, cn))
    return nt_walk_preorder(nt, code, ct_may_hold_cb, &h);
  const int *av = nt_call_args(nt, code, &an);
  for (int i = 0; i < an; i++) {
    int a = nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : av[i];
    if (nt_kind(nt, a) != NK_LocalVariableReadNode && nt_walk_preorder(nt, a, ct_may_hold_cb, &h)) return 1;
  }
  return 0;
}
/* Is v, what a macro answered, a value a literal in the call's place gives: a scalar, or an Array of them that nothing
   else holds (no local that a kept block, a lambda or a statement left as written may hold on to, no instance variable)? */
static int ct_answer_literal(Compiler *c, const CtEnv *e, const CtVal *v) {
  const NodeTable *nt = c->nt;
  if (v->k != CT_VALUE || v->stale) return 0;
  if (v->mv.k != MV_ARR) return ct_answer_scalar(v->mv);
  if (v->shared || v->tmp || v->mv.frozen) return 0;
  for (int i = 0; i < v->mv.n; i++) if (!ct_answer_scalar(v->mv.a[i])) return 0;
  for (int i = 0; i < e->nivar; i++) if (e->ivar[i].v.k == CT_VALUE && mv_shares(e->ivar[i].v.mv, v->mv)) return 0;
  for (int f = 0; f < e->nfx; f++) {
    const CtFx *x = &e->fx[f];
    if (x->k == CT_FX_ATTR || (x->k == CT_FX_LOCAL && (x->val.k != CT_METHOD || x->nfold))) continue;
    if (x->k != CT_FX_DEFINE_METHOD && x->k != CT_FX_RESIDUAL && x->k != CT_FX_LOCAL) return 0;
    const CtFrame *fr = &e->frames[x->frame];
    for (int i = 0; i < fr->nloc; i++)
      if (fr->loc[i].v.k == CT_VALUE && mv_shares(fr->loc[i].v.mv, v->mv) && ct_fx_may_hold(c, x, fr->loc[i].name)) return 0;
  }
  return 1;
}
/* See analyze_internal.h. */
int ct_value_call(const NodeTable *nt, int st) {
  int v = -1;
  switch (nt_kind(nt, st)) {
  case NK_LocalVariableWriteNode: case NK_ConstantWriteNode: case NK_InstanceVariableWriteNode: v = nt_ref(nt, st, "value"); break;
  case NK_CallNode: {
    int ac = 0;
    const int *av = nt_call_args(nt, st, &ac);
    if (ac != 1 || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return -1;
    v = nt_kind(nt, av[0]) == NK_SplatNode ? nt_ref(nt, av[0], "expression") : av[0];
    break;
  }
  default: return -1;
  }
  return nt_kind(nt, v) == NK_CallNode ? v : -1;
}
/* Statement st reads lit where it read its macro call (ct_value_call). */
static void ct_value_give(NodeTable *nt, int st, int lit) {
  int ac = 0;
  const int *av = nt_kind(nt, st) == NK_CallNode ? nt_call_args(nt, st, &ac) : NULL;
  if (!av) nt_node_set_ref(nt, st, "value", lit);
  else if (nt_kind(nt, av[0]) == NK_SplatNode) nt_node_set_ref(nt, av[0], "expression", lit);
  else nt_node_set_arr(nt, nt_ref(nt, st, "arguments"), "arguments", &lit, 1);
}
/* ...with raise_plain, a raise the run reaches does not end it (CtEnv);
   more: the second try (CtEnv.more); whole: CT_LEFT_MACRO, and nothing
   changed, where the run leaves a call of another macro as written that
   the second try may follow (ct_left_macro) */
static int ct_macro_form_as(Compiler *c, int call, int list, int j, int raise_plain, int more, int whole) {
  NodeTable *nt = (NodeTable *)c->nt;
  HostStep *h = elab_walk_host(c);
  const char *name = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver"), bn = 0, frame = -1;
  const int *bb = nt_arr(nt, list, "body", &bn);
  int cblk = nt_ref(nt, call, "block");
  /* (the statement the call is, or the one that reads its value first, `made = field :a`) */
  int stmt = j < bn ? bb[j] : -1, valued = stmt >= 0 && stmt != call;
  if (!h || !name || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode && !nt_int(nt, call, "self_call", 0)) ||
      (cblk >= 0 && nt_kind(nt, cblk) != NK_BlockNode) || stmt < 0 ||
      (valued && ct_value_call(nt, stmt) != call) || elab_stmt_list(c, stmt, &frame) != list ||
      !class_def_opens_frame(nt, frame) || !ct_body_arm(nt, class_def_body(nt, frame), list))
    return -1;
  /* the class, and what its call can meet at its point */
  int cls = elab_self_at(c, stmt), opaque_writes = 0;
  LoadPoint p = elab_point_of(c, stmt);
  if (cls >= 0 && !valued && ct_ffi_decl_note(c, h, call, cls, p)) return -1;
  /* (a reopened builtin's body: a word of Module's alone, which the class's own def of it takes, ct_macro_def) */
  if (cls < 0 || (!elab_class_provisional(c, cls) && !is_attr_name(name) && !is_class_body_word_name(name) &&
                  (is_builtin_class_name(c->classes[cls].name) || is_builtin_module_name(c->classes[cls].name))) ||
      elab_opaque_before_bar_state(c, cls, p, name, &opaque_writes) != ELAB_NO || elab_body_visibility_at(c, stmt) != BVIS_PUBLIC ||
      elab_method_at(c, cls, "method_added", 1, p, NULL) != ELAB_NO)
    return -1;
  /* run it: self the class, the parameters the call's values; the macros
     it calls in turn run in frames of their own */
  CtMacroHost mh = { c, cls, p, h, 0, more, opaque_writes > 1, call };
  if (ct_macro_def(&mh, name) < 0) {
    /* (the second try follows an alias to its def; -2: no macro to run on either try) */
    CtMacroHost wide = mh;
    wide.more = 1;
    return !more && ct_macro_def(&wide, name) >= 0 ? -1 : -2;
  }
  CtEnv e; memset(&e, 0, sizeof e);
  e.more = more;
  e.self_name = class_ruby_name(c, cls); e.self_core = ct_macro_core; e.self_macro = ct_macro_def; e.self_super = ct_macro_super; e.self_read = ct_macro_self_read; e.self_class = ct_macro_class; e.self_class_below = ct_macro_class_below; e.self_class_plain = ct_macro_class_plain; e.self_responds = ct_macro_responds; e.self_method_defined = ct_macro_method_defined; e.self_const = ct_macro_const; e.self_core_class = ct_macro_core_class;
  e.self_const_stays = ct_macro_const_stays;
  e.self_sends_computed = ct_macro_sends_computed; e.self_touches = ct_macro_touches;
  e.self_reader = ct_macro_reader;
  e.host = &mh;
  e.raise_plain = raise_plain;
  /* self's state as the class's statements before the call leave it */
  CtIvs st;
  ct_class_state(c, ct_macro_facts(c, h), cls, stmt, list, j, &st);
  /* (code ahead of the call the record does not follow wrote variables:
     none of self's is known) */
  if (opaque_writes) ct_ivs_open(&st, 0);
  for (int i = 0; i < st.n; i++) {
    CtVal v; memset(&v, 0, sizeof v);
    if (st.iv[i].known) v.mv = st.iv[i].v;
    else v.mv.k = MV_UNDEF;
    ct_env_ivar_seed(&e, st.iv[i].name, v);
  }
  e.ivar_open = st.open;
  int seeded = e.nivar;
  int *seed_nw = sp_xmalloc(sizeof(int) * ((size_t)seeded + 1));
  for (int i = 0; i < seeded; i++) seed_nw[i] = e.ivar[i].nw;
  ct_ivs_free(&st);
  CtVal answer; memset(&answer, 0, sizeof answer);
  int core = is_builtin_class_name(c->classes[cls].name) || is_builtin_module_name(c->classes[cls].name) ||
             (is_attr_name(name) && elab_method_at(c, cls, name, 1, p, NULL) == ELAB_NO);   /* (Object's, ct_macro_def) */
  int ran = ct_macro_call(nt, &e, call, valued ? &answer : NULL) && (!valued || (!e.raised && ct_answer_literal(c, &e, &answer))), ok = ran && (!more || (!e.dead && (mh.by_alias || ct_more_needed(nt, &e) || ct_ran_own_attr(nt, &e, core) || (ct_took_unknown(&e) && (ct_ran_dm_refusal(nt, &e) || ct_declared_computed(nt, &e)))))), defs = 0;
  /* (a raise the run reached and left as written, raise_plain, ends the call where it runs: what the run followed
     past it, a define_method after a check that raises, is not made) */
  int raises = ran && ct_env_drop_past_raise(&e);
  /* a text effect's statements, grafted now (tid[f], tn[f]): each effect
     carries tn[f] statements, the others one */
  int **tid = sp_xcalloc((size_t)e.nfx + 1, sizeof *tid), *tn = sp_xcalloc((size_t)e.nfx + 1, sizeof *tn);
  for (int f = 0; f < e.nfx && ok; f++) {
    CtFxKind k = e.fx[f].k;
    tn[f] = k != CT_FX_EVAL;
    if (k == CT_FX_EVAL) ok = ct_text_stmts(c, h, frame, cls, p, &e, tid, tn, f, &tid[f], &tn[f]);
    defs += k == CT_FX_DEFINE_METHOD || (k == CT_FX_ATTR && !visibility_of_name(e.fx[f].name)) || (k == CT_FX_EVAL && tn[f] > 0) || k == CT_FX_CONST_SET || k == CT_FX_CVAR_SET;
    ok = ok && ((k == CT_FX_CVAR_SET && class_def_opens_cref(nt, frame) && !nt_pass_flag(nt, frame, NT_PF_BLOCK_MADE_BODY)) ||
                (k == CT_FX_CODE && ct_code_expr(nt, &e.fx[f]) >= 0 && (!e.fx[f].in_def || ct_default_reads_alike(c, &e, &e.fx[f], call))) || k == CT_FX_DEFINE_METHOD || k == CT_FX_ATTR || k == CT_FX_LOCAL || k == CT_FX_RESIDUAL || k == CT_FX_EVAL ||
                (k == CT_FX_CONST_SET && ct_macro_const_set_ok(c, &e, f, cls, p)));
    if (ok) ok = ct_fx_each_name(&e.fx[f], ct_name_unasked, c);
    if (ok && k == CT_FX_ATTR && is_alias_method_name(e.fx[f].name)) ok = ct_target_there(c, &e, f, e.fx[f].attrs[1], cls, p);
    /* (the super of a remove_method of the class's own runs as Module's word whatever it names) */
    if (ok && k == CT_FX_ATTR && is_remove_method_name(e.fx[f].name) && !nt_is_super_kind(nt_kind(nt, e.fx[f].site)))
      ok = ct_removes_own(c, &e, f, cls, p);
    if (ok && ct_fx_takes_method(&e.fx[f])) ok = ct_target_there(c, &e, f, e.fx[f].foldv[0], cls, p);
    }
  if (ok) ok = (defs > 0 || raises || ct_ran_dm_refusal(nt, &e) || ct_ran_own_attr(nt, &e, core)) && !ct_macro_core_changed(c, h, e.ran, e.nran) && !ct_relied_redefined(c, nt, &e, tid, tn) &&
               !ct_ivar_outrun(c, &e);
  if (ok && e.raised) ok = ct_followed_to_raise(&e) && ct_raise_skips_none(c, call, e.raised - 1);
  /* the code each effect carries must run where the call stands; a local
     a promoted local's value reads may need promoting too */
  CtBind b = { nt, &e, 0, 0, 0, 0, 0, -1, NULL, NULL, 0, 0, c, call };
  b.body_scope = ct_frame_body_scope(nt, frame);
  for (int f = 0; f < e.nfx && ok; f++)
    if (e.fx[f].k != CT_FX_LOCAL && e.fx[f].k != CT_FX_ATTR && e.fx[f].k != CT_FX_EVAL && e.fx[f].k != CT_FX_CODE && e.fx[f].k != CT_FX_CVAR_SET &&
        (e.fx[f].k != CT_FX_CONST_SET || e.fx[f].vcode))
      ok = ct_bind_fx(&b, c, list, &e.fx[f], ct_fx_code(&e.fx[f], nt));
  unsigned char *bound = sp_xcalloc((size_t)e.nfx + 1, 1);
  for (int more = 1; ok && more; ) {
    more = 0;
    for (int f = 0; f < e.nfx && ok; f++)
      if (e.fx[f].k == CT_FX_LOCAL && !bound[f] && (e.fx[f].runs || ct_promoted(&b, e.fx[f].frame, e.fx[f].name)) &&
          !ct_local_made(&b, &e.fx[f])) {   /* (a holder promoted later makes it so: asked again) */
        /* (one written in a loop's block, whose value may read that block's locals, is no statement of the call's) */
        ok = !(nt_kind(nt, e.fx[f].site) == NK_LocalVariableWriteNode && nt_int(nt, e.fx[f].site, "depth", 0) > 0) &&
             ct_bind_fx(&b, c, list, &e.fx[f], ct_fx_code(&e.fx[f], nt));
        bound[f] = more = 1;
      }
  }
  free(bound);
  /* the call's value is the macro's: the class body's, when it is last */
  int last = -1, nout = 0;
  for (int f = 0; f < e.nfx; f++) if (ct_fx_kept(&b, &e.fx[f]) && tn[f]) { last = f; nout += tn[f]; }
  for (int i = 0; i < b.nguard; i++) nout += ct_fx_kept(&b, &e.fx[b.guard[i].fx]) != 0;
  /* (only where the body's value is read: a class statement whose value is
     dropped, as nearly every one is, has its last statement's value read
     by no one) */
  int read = !valued && j == bn - 1 && !(list == class_def_body(nt, frame) && ct_frame_dropped(c, frame));
  if (ok && read && !e.raised) ok = last >= 0 && ct_fx_answers(nt, &e, &e.fx[last]);
  if (!ok && e.raised && !valued) {   /* (a check that a macro it calls makes, `check(mode)`, may be left as that call) */
    free(seed_nw);
    ct_macro_drop(nt, &b, &e, tid, tn, 0);
    return ct_macro_form_as(c, call, list, j, 1, more, whole);
  }
  int left = ok && whole && ct_left_macro(nt, &e);
  if (left) ok = 0;
  if (!ok) {
    if (ran && !more && !left && !valued) ct_state_note(c, h, call, &e, seeded, seed_nw);
    free(seed_nw);
    ct_macro_drop(nt, &b, &e, tid, tn, 0);
    return left ? CT_LEFT_MACRO : -1;
  }
  free(seed_nw);
  /* each statement, bound, where the call stood (a run that leaves none,
     ct_ran_dm_refusal's, leaves nil there, as the call's value is unread) */
  int *out = sp_xmalloc(sizeof(int) * (size_t)(bn + nout + 1));
  memcpy(out, bb, sizeof(int) * (size_t)j);
  b.apply = 1;
  for (int f = 0, o = j; f < e.nfx; f++)
    if (e.fx[f].k == CT_FX_EVAL) for (int i = 0; i < tn[f]; i++) out[o++] = tid[f][i];
    else if (ct_fx_kept(&b, &e.fx[f])) {
      for (int i = 0; i < b.nguard; i++)
        if (b.guard[i].fx == f) out[o++] = ct_guard_stmt(nt, call, b.guard[i].as, b.guard[i].bytes, e.fx[f].name);
      int st = ct_fx_stmt(&b, c, list, call, &e.fx[f]), *defs = NULL, nd = 0;
      /* (an accessor whose visibility the run decides is the def it stands for, desugar_cond_visibility_attrs) */
      if (e.fx[f].k == CT_FX_ATTR && !e.fx[f].sg && !read && attr_cond_worded_defs(c, st, &defs, &nd) && nd) {
        nout += nd - 1;
        out = sp_xrealloc(out, sizeof(int) * (size_t)(bn + nout + 1));
        for (int i = 0; i < nd; i++) out[o++] = defs[i];
      }
      else out[o++] = st;
      free(defs);
    }
  if (valued) ct_value_give(nt, stmt, ct_value_node(nt, &e, answer));
  if (!nout && !valued) { out[j] = ct_node_at(nt, "NilNode", call); nout = 1; }
  bb = nt_arr(nt, list, "body", &bn);
  memcpy(out + j + nout, bb + j + !valued, sizeof(int) * (size_t)(bn - j - !valued));
  nt_node_set_arr(nt, list, "body", out, bn - !valued + nout);
  free(out);
  comp_grow_node_arrays(c);
  if (nout) host_splice(c, h, frame, list, j, nout, NULL, NULL);   /* (the write's local is the body's) */
  comp_grow_node_arrays(c);
  /* what the walk defined since the facts' map (ct_macro_core_changed) */
  for (int f = 0; f < e.nfx; f++) ct_fx_each_name(&e.fx[f], ct_name_made, h->ct);
  for (int f = 0; f < e.nfx; f++)
    for (int i = 0; i < (e.fx[f].k == CT_FX_EVAL ? tn[f] : 0); i++) ct_name_made(h->ct, nt_str(nt, tid[f][i], "name"));
  ct_macro_drop(nt, &b, &e, tid, tn, 1);
  /* the call leaves the program; its statement is the first one's */
  bb = nt_arr(nt, list, "body", &bn);
  /* its constant writes (a const_set's, a text's) are the source's from
     now on, as a table loop's are (ct_table_loop_form) */
  for (int k = j; k < j + nout && k < bn; k++) elab_note_spliced_const_write(c, bb[k]);
  int first = bb[j];
  if (first != stmt) elab_walk_replace(c, stmt, first);
  nt_subtree_blank(nt, call);
  return first;
}
