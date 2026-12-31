/* analyze_const.c -- which constants a read can reach before their assignment.

   A constant is a C global assigned where the program assigns it, and CRuby
   raises NameError for a read, defined?, const_defined? or const_get that
   runs before that. A constant read after its assignment is the common case
   and needs nothing at run time, so the analysis settles it: its assignment
   is a statement of the top level or of a class or module body (a
   Struct.new, Class.new block's body counts; so does a multiple assignment's
   constant targets), and either

     - nothing that runs before it, in program order and entering the bodies,
       can run code of the program's: only definitions (def, class, module,
       alias, attr_*, include, extend, prepend, a visibility call, a native
       binding's declarations: native_lib, native_method ..., unless the
       program defines a method by such a name or method_missing) and the
       settled assignments of other constants, whose values are built of
       literals, settled constants, class constructors and the builtin
       operators on those, Math's functions (unless the program defines on
       Math) and a native binding's functions (`IOBufferPackage.__page_size`,
       C handed no proc) called with those; or
     - no read of the constant (a bare name or a path, defined?, const_get,
       const_defined?) and no `constants` call comes earlier in program order
       than the assignment: a method that reads it and is written before the
       assignment is such a read, one written after it is not, since the def
       has not run before the assignment has. An assignment's own value is
       earlier than it.

   Program order is the order the load phase runs, as the load record has
   it: a required file's top level runs at its load. Each read asks the
   record's constant histories whether a write completes before its point.

   An assignment is a statement of a body when it is a plain `K = v`, a
   constant target of a multiple assignment, or `Mod::K = v`. Other
   assignments of the same constant (inside a method, a block or a branch,
   the `||=`, `op=` and const_set forms) matter only if one can come before
   that first one in program order.

   Every other constant keeps a presence flag, LocalVar.const_early: its
   assignment sets it, and a read that finds it clear raises NameError
   (codegen_util.c, const_has_flag). The walk reads no types, so the guard
   folds that decide `defined?(K)` before inference (comp_defined_guard_true)
   can ask it. A name that is also a class's is not flagged. In a program
   that defines const_missing the flag is what the hook's guard reads
   (bc_guard_read: `defined?(X) ? X : K.const_missing(:X)`).

   A program that defines a method a definition runs (inherited, included,
   method_added ...) has its definitions counted as code of the program's
   too, and one that reopens a builtin class, or defines on one
   (`def String.new`), for more than new names has the builtin operators and
   constructors counted so. The pass also names, for each flagged bare read, the class or
   module it is written in (`const_cref`), as the error shows it.

   A constant bound once to an Integer or Float literal (its only write, no
   remove_const: elab_const_write_final) reads as that literal
   (LocalVar.const_lit): a read in a loop that stores through a pointer
   loads the slot again on every pass otherwise, since the C compiler cannot
   tell the store from one to the slot. Its presence flag, if any, is still
   tested. */

#include "analyze_internal.h"
#include "builtin_names.h"
#include "call_plan.h"
#include "holder.h"

typedef struct {
  Compiler *c;
  const NodeTable *nt;
  char *settled;     /* per node: a ConstantWriteNode no code of the program's precedes */
  char *seen;        /* per constant: a settled assignment has run */
  char *plain;       /* per constant: ... of a value built of literals alone */
  int clean;         /* nothing that has run so far can run the program's code */
  const int *par;    /* the parent map */
  char **crefs;      /* the lexical names of the classes and modules flagged reads are written in, as an error shows them */
  int ncrefs, ccrefs;
  int hooks;         /* a definition can run a hook of the program's */
  int reopened;      /* a builtin class is reopened, with more than new names (cw_header_adds_names, cw_changes_singleton): its operators or its constructor may be the program's */
  int math_own;      /* the program defines on Math or reaches its singleton: its functions may be the program's */
  int native_own;    /* the program defines a method named as a native declaration, or method_missing: such a call may run it */
} ConstWalk;

static int cw_index(const ConstWalk *w, const LocalVar *lv) { return (int)(lv - w->c->consts); }

static void cw_stmt(ConstWalk *w, int id, int depth);

/* Statements of a body, run in order. */
static void cw_stmts(ConstWalk *w, int body, int depth) {
  if (body < 0) return;
  if (nt_kind(w->nt, body) != NK_StatementsNode) { cw_stmt(w, body, depth); return; }
  int n = 0; const int *ids = nt_arr(w->nt, body, "body", &n);
  for (int i = 0; i < n; i++) cw_stmt(w, ids[i], depth);
}

/* Evaluating node id runs no code of the program's: 0 when it can, 1 when it
   cannot, 2 when it also yields a value built of literals alone (whose
   builtin operators run none either). A body a class builder runs is walked
   as the statements it is. */
static int cw_value_walk(ConstWalk *w, int id, int depth);
static int cw_value(ConstWalk *w, int id, int depth) {
  int r = cw_value_walk(w, id, depth);
  /* from here on the program's code may have run */
  if (!r) w->clean = 0;
  return r;
}
static int cw_value_walk(ConstWalk *w, int id, int depth) {
  const NodeTable *nt = w->nt;
  if (id < 0) return 2;
  if (depth > 100) return 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_RationalNode:
    case NK_ImaginaryNode: case NK_RegularExpressionNode:
      return 2;
    case NK_SelfNode: case NK_LambdaNode: case NK_LocalVariableReadNode:
      return 1;
    case NK_DefNode: case NK_AliasMethodNode: case NK_UndefNode:
      return w->hooks ? 0 : 1;
    case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_StatementsNode:
    case NK_InterpolatedStringNode: case NK_RangeNode: case NK_AssocNode: case NK_ParenthesesNode:
    case NK_EmbeddedStatementsNode: {
      int r = 2;
      static const char *const arrs[] = { "elements", "body", "parts", NULL };
      static const char *const refs[] = { "left", "right", "key", "value", "statements", "body", NULL };
      for (int k = 0; arrs[k]; k++) {
        int n = 0; const int *ids = nt_arr(nt, id, arrs[k], &n);
        for (int i = 0; ids && i < n; i++) { int v = cw_value(w, ids[i], depth + 1); if (v < r) r = v; }
      }
      for (int k = 0; refs[k]; k++) {
        int ch = nt_ref(nt, id, refs[k]);
        if (ch >= 0) { int v = cw_value(w, ch, depth + 1); if (v < r) r = v; }
      }
      /* an interpolation converts its value: only a literal-built one is the builtin's */
      if (nt_kind(nt, id) == NK_EmbeddedStatementsNode && r == 1) r = 0;
      return r;
    }
    case NK_LocalVariableWriteNode:
      return cw_value(w, nt_ref(nt, id, "value"), depth + 1) ? 1 : 0;
    case NK_ConstantReadNode: case NK_ConstantPathNode: {
      /* a class or a builtin constant is there; a value constant must have been assigned */
      int par = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
      if (par >= 0 && !cw_value(w, par, depth + 1)) return 0;
      const char *nm = const_key_at(w->c, id);
      LocalVar *lv = nm ? comp_const(w->c, nm) : NULL;
      if (!lv) return 1;
      int i = cw_index(w, lv);
      return w->seen[i] ? (w->plain[i] ? 2 : 1) : 0;
    }
    case NK_CallNode: {
      const char *nm = nt_str(nt, id, "name");
      int r = nt_ref(nt, id, "receiver"), a = nt_ref(nt, id, "arguments"), blk = nt_ref(nt, id, "block");
      int an = 0; const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (!nm) return 0;
      int ar = 2;
      for (int i = 0; i < an; i++) { int v = cw_value(w, av[i], depth + 1); if (v < ar) ar = v; }
      if (ar == 0) return 0;
      if (r < 0) {
        if (blk >= 0) return 0;
        /* the declarations of a body; a mixin runs the module's hook, if any */
        if (is_attr_reader_family(nm) || is_attr_writer_family(nm) || visibility_of_name(nm))
          return 1;
        /* a native binding's declarations, which make methods */
        if (is_native_decl_name(nm) && !w->native_own) return w->hooks ? 0 : 1;
        return is_mixin_call(nm) && !w->hooks ? 1 : 0;
      }
      int rv = cw_value(w, r, depth + 1);
      if (rv == 0) return 0;
      const char *rn = nt_kind(nt, r) == NK_ConstantReadNode ? key_name(w->c, r) : NULL;
      /* Struct.new, Data.define, Class.new, Module.new run the body they take */
      if (rn && is_class_builder(rn, nm) && !w->hooks && !w->reopened) {
        if (blk < 0) return 1;
        if (nt_kind(nt, blk) != NK_BlockNode) return 0;
        cw_stmts(w, nt_ref(nt, blk, "body"), depth + 1);
        return w->clean ? 1 : 0;
      }
      if (blk >= 0) return 0;
      if (rn && is_value_constructor(rn, nm) && ar == 2 && !w->reopened) return 1;
      /* Math.sqrt(2.0) */
      if (rn && is_math_module_name(rn) && is_math_fn_name(nm) && ar == 2 && !w->math_own) return 2;
      /* a module's native_func (`Mod.f`) runs C, handed no proc to call */
      if (rn && ar == 2 && comp_native_find(w->c, rn, nm) >= 0) return 1;
      if (is_freeze_family(nm) && an == 0) return rv;
      if (rv == 2 && ar == 2 && !w->reopened &&
          (is_arith_op(nm) || is_cmp_op(nm) || is_eq_op(nm) || is_bit_op(nm) || is_shift_op(nm)))
        return 2;
      /* +"lit" */
      if (rv == 2 && an == 0 && !w->reopened && is_unary_sign(nm))
        return 2;
      return 0;
    }
    default:
      return 0;
  }
}

/* One statement, run in program order. A constant assignment is settled when
   nothing that ran before it can have run the program's code, and so is one
   of the builtin library's (the statements of builtins/ and the packages
   run the library's own code, which never reads the program's constants). */
static void cw_stmt_walk(ConstWalk *w, int id, int depth) {
  const NodeTable *nt = w->nt;
  if (id < 0 || depth > 100) return;
  switch (nt_kind(nt, id)) {
    case NK_StatementsNode:
      cw_stmts(w, id, depth + 1);
      return;
    case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: {
      /* creating the class runs `inherited` (and const_added) when defined */
      int sup = nt_kind(nt, id) == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
      if (w->hooks || (sup >= 0 && !cw_value(w, sup, depth + 1))) w->clean = 0;
      cw_stmts(w, nt_ref(nt, id, "body"), depth + 1);
      return;
    }
    case NK_ConstantWriteNode: {
      int bi = nt_int(nt, id, "node_bi", 0) != 0;
      int was = w->clean || bi;
      int r = cw_value(w, nt_ref(nt, id, "value"), depth + 1);
      if (!r) w->clean = 0;
      const char *nm = const_key_at(w->c, id);
      LocalVar *lv = nm ? comp_const(w->c, nm) : NULL;
      if (was && (r || bi) && lv) {
        int i = cw_index(w, lv);
        w->settled[id] = 1;
        w->seen[i] = 1;
        w->plain[i] = r == 2;
      }
      return;
    }
    case NK_MultiWriteNode: {
      /* A, B = v: the constant targets are assigned when the value is done */
      static const char *const sides[] = { "lefts", "rights", NULL };
      int bi = nt_int(nt, id, "node_bi", 0) != 0;
      int was = w->clean || bi;
      int r = cw_value(w, nt_ref(nt, id, "value"), depth + 1);
      if (!r) w->clean = 0;
      for (int k = 0; sides[k]; k++) {
        int n = 0; const int *ts = nt_arr(nt, id, sides[k], &n);
        for (int i = 0; i < n; i++) {
          if (nt_kind(nt, ts[i]) != NK_ConstantTargetNode) continue;
          const char *nm = const_key_at(w->c, ts[i]);
          LocalVar *lv = nm ? comp_const(w->c, nm) : NULL;
          if (was && (r || bi) && lv) { w->settled[ts[i]] = 1; w->seen[cw_index(w, lv)] = 1; }
        }
      }
      return;
    }
    case NK_ConstantPathWriteNode: {
      /* Mod::K = v is the assignment of K as a plain one is */
      int bi = nt_int(nt, id, "node_bi", 0) != 0;
      int was = w->clean || bi;
      int r = cw_value(w, nt_ref(nt, id, "value"), depth + 1);
      int tgt = nt_ref(nt, id, "target");
      const char *nm = tgt >= 0 ? const_key_at(w->c, tgt) : NULL;
      LocalVar *lv = nm ? comp_const(w->c, nm) : NULL;
      if (was && (r || bi) && lv) { w->settled[id] = 1; w->seen[cw_index(w, lv)] = 1; }
      return;
    }
    case NK_LoadNode: {
      /* a require naming its file runs no code of its
         own; the file's top level is walked at its load, in load order
         (prog_top_stmts). One whose path is computed may load any. */
      const char *how = nt_str(nt, id, "how");
      if (!how || sp_streq(how, "set")) w->clean = 0;
      return;
    }
    case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantPathOrWriteNode:
    case NK_ConstantPathAndWriteNode: case NK_ConstantPathOperatorWriteNode:
      if (!cw_value(w, nt_ref(nt, id, "value"), depth + 1)) w->clean = 0;
      return;
    default:
      if (!cw_value(w, id, depth + 1)) w->clean = 0;
      return;
  }
}

static void cw_stmt(ConstWalk *w, int id, int depth) {
  int bi = id >= 0 && nt_int(w->nt, id, "node_bi", 0) != 0, clean = w->clean;
  cw_stmt_walk(w, id, depth);
  if (bi) w->clean = clean;
}
static void cw_top_stmt(void *w, int id) { cw_stmt(w, id, 0); }

/* The constant a node reads by name: a bare or path constant, or the name
   const_get and its kin are given. */
static const char *cw_read_name(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  switch (nt_kind(nt, id)) {
    case NK_ConstantReadNode: case NK_ConstantPathNode:
      /* (const_key_at: a read the class pass stamped with its class, `Billing::Invoice` beside a
         top-level Invoice, names that class's key, not the value slot of its leaf) */
      return const_key_at(c, id);
    case NK_CallNode: {
      const char *cn = nt_str(nt, id, "name");
      int an; const int *av = nt_call_args(nt, id, &an);
      if (!cn || !is_const_query_name(cn) || an < 1) return NULL;
      NodeKind ak = nt_kind(nt, av[0]);
      return ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    }
    default:
      return NULL;
  }
}

/* Whether node id belongs to a placed file and is outside the compiler's
   constant-table methods. Reads in those tables enumerate the body's
   constants; they are not reads the program executes. Deferred bodies
   belong to the point of the statement that defines or makes them. */
static int cw_placed(ConstWalk *w, int id) {
  for (int a = id; a >= 0; a = w->par[a])
    if (nt_kind(w->nt, a) == NK_DefNode && is_const_table_def_name(nt_str(w->nt, a, "name"))) return 0;
  return elab_point_from(w->c, id).region >= 0;
}

/* The class or module a flagged read is written in, as an error names it:
   an index + 1 into w->crefs, 0 at the top level. A Class.new block's body
   is none (the code in it is written where the call is), and neither is a
   `class << x` of anything but self or outside any class. */
static int cw_cref_at(ConstWalk *w, int id) {
  const NodeTable *nt = w->nt;
  for (int a = w->par[id]; a >= 0; a = w->par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k != NK_SingletonClassNode && !class_def_opens_cref(nt, a)) continue;
    char buf[512];
    if (k == NK_SingletonClassNode) {
      int ex = nt_ref(nt, a, "expression"), out = ex >= 0 && nt_kind(nt, ex) == NK_SelfNode ? cw_cref_at(w, a) : 0;
      if (!out) continue;
      snprintf(buf, sizeof buf, "#<Class:%s>", w->crefs[out - 1]);
    }
    else {
      if (nt_int(nt, a, "class_new_anonymous", 0)) continue;
      const char *nm = class_def_name(nt, a);
      int ci = elab_header_class(w->c, a, NULL, NULL);
      const char *q = ci >= 0 ? class_ruby_name(w->c, ci) : nm;
      if (!q) continue;
      snprintf(buf, sizeof buf, "%s", q);
    }
    for (int i = 0; i < w->ncrefs; i++) if (sp_streq(w->crefs[i], buf)) return i + 1;
    SP_VEC_ENSURE(w->crefs, w->ccrefs, w->ncrefs + 1, 16);
    w->crefs[w->ncrefs] = sp_xstrdup(buf);
    return ++w->ncrefs;
  }
  return 0;
}

/* Is node id the target of a path assignment (`Mod::K = v`)? It is no read
   of the constant; its receiver is one. */
static int cw_path_target(const ConstWalk *w, int id) {
  int p = w->par[id];
  NodeKind k = p >= 0 ? nt_kind(w->nt, p) : NK_NilNode;
  return (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
          k == NK_ConstantPathOperatorWriteNode) && nt_ref(w->nt, p, "target") == id;
}

int an_const_read_finds(Compiler *c, int id, const char *name) {
  return elab_const_slot_present_at(c, name, elab_point_from(c, id)) == ELAB_YES;
}

static int const_class_presence(Compiler *c, int id, int program);
static int class_presence_at(Compiler *c, int id, int ci, int plain, int program);
static const char *class_leaf(const char *full);
static int qm_has_segment(const char *qm, const char *cl);
static int class_first_header(Compiler *c, int ci);
static void plain_headers_build(Compiler *c);
static void plain_headers_free(void);

/* 1 + the Integer or Float literal write node `first` assigns when it is
   its constant's only write (LocalVar.const_lit), else 0 */
static int const_literal_write(Compiler *c, int first) {
  const NodeTable *nt = c->nt;
  if (first < 0 || nt_kind(nt, first) != NK_ConstantWriteNode) return 0;
  int v = nt_ref(nt, first, "value");
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  return (vk == NK_IntegerNode || vk == NK_FloatNode) && elab_const_write_final(c, first) ? v + 1 : 0;
}

/* A Class#subclasses call asks the presence flag of each class whose header
   names superclass `rn` (every class with a superclass for NULL: a receiver
   the call does not name) */
static void mark_subclass_presence_read(Compiler *c, const char *rn) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (ci->def_node < 0 || ci->is_singleton_of || is_builtin_reopen(ci->name)) continue;
    /* (a header, or a write of `Class.new(Base)`: the list holds that class once the write has run) */
    NodeKind dk = nt_kind(nt, ci->def_node);
    int sn = dk == NK_ClassNode || dk == NK_ConstantWriteNode || dk == NK_ConstantPathWriteNode ? class_def_super(nt, ci->def_node) : -1;
    if (sn < 0) continue;
    const char *pn = nt_str(nt, sn, "name");
    if (rn && !(pn && sp_streq(pn, rn))) continue;
    ci->presence_read = 1;
  }
}

/* Is n a builtin's name whose operators or constructor the walk takes as the
   builtin's (cw_value_walk), or the module a `class Class` is made into? */
static int cw_builtin_name(const char *n) {
  return n && (is_builtin_class_name(n) || is_builtin_reopen_name(n) || is_value_constructor(n, "new") ||
               is_class_builder(n, "new") || is_class_builder(n, "define") || sp_streq(n, CLASS_REOPEN_NAME));
}
/* Is nm a name a builtin operator, constructor or class builder may call: a
   core method's, `new` among them, or `define`, a class method's alone? */
static int cw_core_name(const char *nm) {
  return builtin_core_method_name(nm) || is_class_builder("Data", nm);
}

/* Does the header of a builtin class or module hold only defs of names no
   core method has (`module Kernel; private; def JSON(o) = ...; end`)? Such
   a method answers nothing a builtin operator or constructor calls, the
   conversions and hooks included, as each is a core method's name.
   Any other statement may change one, and so may a name a pass made of
   another (`#`, `__`). */
static int cw_header_adds_names(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_ClassNode && k != NK_ModuleNode && k != NK_SingletonClassNode) return 0;
  int body = nt_ref(nt, id, "body"), n = 0;
  if (body < 0) return 1;
  if (nt_kind(nt, body) != NK_StatementsNode) return 0;
  const int *ids = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) {
    const char *nm = nt_str(nt, ids[i], "name");
    NodeKind sk = nt_kind(nt, ids[i]);
    if (sk == NK_NilNode) continue;   /* (what a reopening's bare word leaves: kernel_reopen_top) */
    if (!nm) return 0;
    /* a bare `private` */
    if (sk == NK_CallNode && visibility_of_name(nm) && nt_ref(nt, ids[i], "receiver") < 0 &&
        nt_ref(nt, ids[i], "arguments") < 0 && nt_ref(nt, ids[i], "block") < 0)
      continue;
    if (sk != NK_DefNode || nt_ref(nt, ids[i], "receiver") >= 0 || strchr(nm, '#') || strstr(nm, "__") ||
        cw_core_name(nm))
      return 0;
  }
  return 1;
}

/* May node id change what a builtin class or module answers itself, as
   `String.new` (`def String.new(v)`, `class << Array`)? Only a def or a
   singleton class of self, or of a class or module the program makes, does
   not, nor one that adds new names only: any other receiver may hold a
   builtin (`S = String; def S.new`). Self is a builtin in its header alone,
   which cw_header_adds_names reads; elsewhere only a call the walk takes as
   the program's code runs makes it one. */
static int cw_changes_singleton(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_DefNode && k != NK_SingletonClassNode) return 0;
  int r = k == NK_DefNode ? nt_def_receiver(nt, nt_ref(nt, id, "receiver")) : nt_ref(nt, id, "expression");
  if (r < 0 || nt_kind(nt, r) == NK_SelfNode) return 0;
  if (nt_is_const_ref_kind(nt_kind(nt, r))) {
    int ref = const_node_class_ref(c, r);
    if (CLASS_REF_IS_PROG(ref) && c->classes[ref].core_slot < 0 && c->classes[ref].def_node >= 0 &&
        !cw_builtin_name(c->classes[ref].name))
      return 0;
  }
  if (k == NK_SingletonClassNode) return !cw_header_adds_names(nt, id);
  const char *nm = nt_str(nt, id, "name");
  return !nm || cw_core_name(nm);
}

/* May main's top level, a method of every value, answer a core method's name,
   by a def there or a module it includes? The names a program defines are
   those of its defs and its symbols (an alias's, define_method's); a
   computed one may be any. An include at the top level is Object's in the
   record, one in a block main's. */
static int cw_main_answers_core(Compiler *c) {
  const NodeTable *nt = c->nt;
  ANameHash asked = {0};
  int found = 0;
  for (int id = 0; id < nt->count && !found; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = k == NK_DefNode ? nt_str(nt, id, "name") : k == NK_SymbolNode ? nt_str(nt, id, "value") : NULL;
    if (!nm || anh_has(&asked, nm)) continue;
    anh_add(&asked, nm);
    found = builtin_core_method_name(nm) && (elab_main_answers(c, nm) || elab_reopen_answers(c, "Object", nm));
  }
  anh_free(&asked);
  return found;
}

/* Mark the constants some assignment can follow a read of: LocalVar.const_early
   (see the header comment). */
/* ---- `M.send(:remove_const, :K)` -----------------------------------------
   A literal name whose constant the program writes, by assignment or
   const_set, in that one owner alone: the constant takes a presence flag,
   the call (marked "const_removes") reads the value and clears the flag, and
   each later read tests it. A leaf some class or second owner also has could
   be found by a read after the removal, so it keeps the call refused, as a
   computed name does. */
static int cr_owner(const Compiler *c, int cls) { return cls == c->toplevel_class ? -1 : cls; }
/* the nearest node above `id` that sets self: a def, a body, or a block, which may be run on another self */
static int cr_self_setter(const NodeTable *nt, const int *par, int id) {
  for (int d = par[id]; d >= 0; d = par[d]) {
    NodeKind k = nt_kind(nt, d);
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_ClassNode || k == NK_ModuleNode ||
        k == NK_BlockNode || k == NK_LambdaNode)
      return d;
  }
  return -1;
}
static int cr_recv_owner(Compiler *c, int call, int recv) {   /* -2: not known */
  const NodeTable *nt = c->nt;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    /* (self is the module in its body, in a `def self.x` or `class << self` method there, and M in
       `def M.x` or a `class << M` method) */
    const int *par = comp_parent_map(c);
    int d = cr_self_setter(nt, par, call);
    if (d < 0) return -2;
    if (nt_kind(nt, d) == NK_DefNode) {
      int dr = nt_ref(nt, d, "receiver");
      if (dr >= 0 && nt_kind(nt, dr) != NK_SelfNode)
        return nt_is_const_ref_kind(nt_kind(nt, dr)) ? cr_recv_owner(c, call, dr) : -2;
      d = cr_self_setter(nt, par, d);
      if (dr < 0) {
        if (d < 0 || nt_kind(nt, d) != NK_SingletonClassNode) return -2;
        int of = nt_ref(nt, d, "expression");
        if (of >= 0 && nt_is_const_ref_kind(nt_kind(nt, of))) return cr_recv_owner(c, call, of);
        if (of < 0 || nt_kind(nt, of) != NK_SelfNode) return -2;
        d = cr_self_setter(nt, par, d);
      }
    }
    if (d < 0 || (nt_kind(nt, d) != NK_ClassNode && nt_kind(nt, d) != NK_ModuleNode)) return -2;
    int cb = holder_cbody(c, call);
    return cb >= 0 ? cr_owner(c, cb) : -2;
  }
  int k = const_get_recv_class(c, call, recv);
  return k == CG_OBJECT ? -1 : k >= 0 ? cr_owner(c, k) : -2;
}
/* The names the program removes, sorted, each with what one walk of the
   program says of it: the constants of the leaf, the owners that write it,
   and whether a use tests or names more than the flag does (an `||=`, `&&=`
   or operator write, which test the slot's value, or a path read through a
   computed module, `self.class::K`, whose NameError names that module). */
typedef struct { const char *leaf; int n, at, bad, written, lo, hi; } CrName;
typedef struct { int call, owner; const char *leaf; } CrCall;
static int cr_name_cmp(const void *a, const void *b) {
  return strcmp(((const CrName *)a)->leaf, ((const CrName *)b)->leaf);
}
static CrName *cr_find(CrName *names, int nn, const char *leaf) {
  CrName key = { .leaf = leaf };
  return bsearch(&key, names, (size_t)nn, sizeof *names, cr_name_cmp);
}
static void cr_write(CrName *u, int owner) {
  if (!u->written || owner < u->lo) u->lo = owner;
  if (!u->written || owner > u->hi) u->hi = owner;
  u->written = 1;
}
/* what each node writes of a removed name. 0 where a const_set names its
   constant by a computed value, which may be any of them */
static int cr_uses(Compiler *c, CrName *names, int nn) {
  const NodeTable *nt = c->nt;
  for (int id = 0; id < nt->count; id++) {
    const char *ty = nt_type(nt, id);
    if (!ty) continue;
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CallNode) {
      const char *sn = call_sent_name(nt, id, NULL);
      if (!is_const_set_name(sn)) continue;
      const char *cn = nt_str(nt, id, "name");
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      int at = cn && is_const_set_name(cn) ? 0 : 1;
      const char *v = ac > at ? an_literal_name(nt, av[at]) : NULL;
      if (!v) return 0;
      CrName *u = cr_find(names, nn, v);
      if (u) cr_write(u, cr_recv_owner(c, id, nt_ref(nt, id, "receiver")));
      continue;
    }
    if (strncmp(ty, "Constant", 8)) continue;
    int path = !strncmp(ty, "ConstantPath", 12);
    int oper = strstr(ty, "OrWriteNode") || strstr(ty, "AndWriteNode") || strstr(ty, "OperatorWriteNode");
    int write = strstr(ty, "WriteNode") || strstr(ty, "TargetNode");
    if (!write && k != NK_ConstantPathNode) continue;
    int target = !path || k == NK_ConstantPathNode || k == NK_ConstantPathTargetNode ? id : nt_ref(nt, id, "target");
    const char *nm = target >= 0 ? nt_str(nt, target, "name") : NULL;
    CrName *u = nm ? cr_find(names, nn, const_key_leaf(nm)) : NULL;
    if (!u) continue;
    if (oper) u->bad = 1;
    else if (k == NK_ConstantPathNode) {
      int par = nt_ref(nt, id, "parent");
      if (par >= 0 && !nt_is_const_ref_kind(nt_kind(nt, par))) u->bad = 1;
    }
    else if (path) {
      int par = nt_ref(nt, target, "parent");
      cr_write(u, par < 0 ? -1 : cr_recv_owner(c, id, par));
    }
    else cr_write(u, cr_owner(c, holder_cbody(c, id)));
  }
  return 1;
}
static void an_const_removals(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int own_send = 0, own_usend = 0;   /* the program's own `send` / `__send__` runs, whatever it is sent */
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && (is_const_missing_name(dn) || is_remove_const_name(dn))) return;
    if (!dn || nt_int(nt, d, "node_bi", 0) || nt_file_tier(nt, (int)nt_int(nt, d, "node_file", -1)) == SP_LIB_PACKAGE) continue;
    if (sp_streq(dn, "send")) own_send = 1;
    if (sp_streq(dn, "__send__")) own_usend = 1;
  }
  CrCall *calls = NULL;
  int ncalls = 0, ccap = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    const char *sn = cn ? call_sent_name(nt, id, NULL) : NULL;
    if (!sn || !is_remove_const_name(sn) || nt_ref(nt, id, "block") >= 0) continue;
    int sent = !is_remove_const_name(cn), recv = nt_ref(nt, id, "receiver");
    /* (private: a written receiver is a NoMethodError) */
    if (!sent && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) continue;
    if (sent && sp_streq(cn, "public_send")) continue;
    if (sent && (sp_streq(cn, "__send__") ? own_usend : own_send)) continue;
    int ac = 0; const int *av = nt_call_args(nt, id, &ac);
    const char *leaf = ac == (sent ? 2 : 1) ? an_literal_name(nt, av[ac - 1]) : NULL;
    int owner = leaf ? cr_recv_owner(c, id, recv) : -2;
    if (owner == -2) continue;
    SP_VEC_ENSURE(calls, ccap, ncalls + 1, 8);
    calls[ncalls++] = (CrCall){ .call = id, .owner = owner, .leaf = leaf };
  }
  if (!ncalls) return;
  CrName *names = sp_xcalloc((size_t)ncalls, sizeof *names);
  int nn = 0;
  for (int i = 0; i < ncalls; i++) names[i].leaf = calls[i].leaf;
  qsort(names, (size_t)ncalls, sizeof *names, cr_name_cmp);
  for (int i = 0; i < ncalls; i++)
    if (!nn || !sp_streq(names[nn - 1].leaf, names[i].leaf)) names[nn++] = names[i];
  for (int i = 0; i < c->nconsts; i++) {
    CrName *u = cr_find(names, nn, const_key_leaf(c->consts[i].name));
    if (u) { u->at = i; u->n++; }
  }
  /* (a class owner with a subclass, which inherits the name, is left) */
  const char **supers = NULL;
  int nsup = 0, scap = 0, any_super = 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, cl) {
    int sup = nt_ref(nt, cl, "superclass");
    if (sup < 0) continue;
    const char *sn = nt_str(nt, sup, "name");
    if (!sn) { any_super = 1; continue; }
    SP_VEC_ENSURE(supers, scap, nsup + 1, 8);
    supers[nsup++] = const_key_leaf(sn);
  }
  if (nsup) qsort(supers, (size_t)nsup, sizeof *supers, sp_str_ptr_cmp);
  int known = cr_uses(c, names, nn);
  for (int i = 0; i < ncalls && known; i++) {
    int owner = calls[i].owner;
    CrName *u = cr_find(names, nn, calls[i].leaf);
    if (!u || u->n != 1 || u->bad || (u->written && (u->lo != owner || u->hi != owner))) continue;
    int at = u->at;
    if (comp_class_c_name_exists(c, c->consts[at].name) || comp_class_c_name_exists(c, calls[i].leaf)) continue;
    if (owner >= 0 && !comp_class_is_module(c, &c->classes[owner])) {
      const char *on = class_ruby_name(c, owner);
      const char *ol = on ? const_key_leaf(on) : NULL;
      if (any_super || (nsup && (!ol || bsearch(&ol, supers, (size_t)nsup, sizeof *supers, sp_str_ptr_cmp)))) continue;
    }
    c->consts[at].const_early = 1;
    c->consts[at].const_removed = 1;
    c->consts[at].const_lit = 0;
    nt_node_set_int(nt, calls[i].call, "const_removes", at + 1);
    nt_node_set_int(nt, calls[i].call, "const_removes_from", owner + 1);
  }
  free(calls); free(names); free(supers);
}

/* Does a module that a class mixes in own a constant of leaf lf? Then which
   holder answers depends on when the mixin runs (`include M if ...`), which
   the reads choose at run time with flags of their own: such a name is left
   as it was. So is every name in a program with a prepend, and where a
   mixin's module is not a plain constant (`include mod_for(x)`), since the
   module that owns lf is not known then. */
static int cw_leaf_in_mixin(Compiler *c, const char *lf) {
  for (int j = 0; j < c->nclasses; j++) {
    const ClassInfo *ji = &c->classes[j];
    if (ji->nprepended_mods) return 1;
    for (int i = 0; i < ji->nincluded_mods; i++) {
      int m = ji->included_mods[i];
      if (m >= 0 && m < c->nclasses && const_owned_by_class(c, m, lf)) return 1;
    }
    for (int i = 0; i < ji->nextended_mods; i++) {
      int m = ji->extended_mods[i];
      if (m >= 0 && m < c->nclasses && const_owned_by_class(c, m, lf)) return 1;
    }
    /* (and every mixin the load record holds, a conditional one too) */
    int n = 0;
    const LrMixin *mx = elab_class_mixins(c, j, &n);
    for (int i = 0; i < n; i++)
      if (mx[i].mod >= 0 ? mx[i].mod < c->nclasses && const_owned_by_class(c, mx[i].mod, lf)
                         : mx[i].ref < 0 || !nt_is_const_ref_kind(nt_kind(c->nt, mx[i].ref))) return 1;
  }
  return 0;
}
void an_const_presence(Compiler *c) {
  const NodeTable *nt = c->nt;
  ConstWalk w = { .c = c, .nt = nt, .clean = 1, .par = comp_parent_map(c) };
  size_t nn = (size_t)(nt->count > 0 ? nt->count : 1), nc = (size_t)(c->nconsts > 0 ? c->nconsts : 1);
  int new_names = 0;   /* a builtin's header adds new names only */
  w.settled = sp_xcalloc(nn, 1);
  w.seen = sp_xcalloc(nc, 1);
  w.plain = sp_xcalloc(nc, 1);
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_DefNode) {
      const char *dn = nt_str(nt, id, "name");
      if (dn && is_definition_hook_name(dn)) w.hooks = 1;
      if (dn && (is_native_decl_name(dn) || is_method_missing_name(dn))) w.native_own = 1;
    }
    else if (nt_is_class_or_mod_kind(k)) {
      const char *cn = class_def_key(c, id);
      if (cw_builtin_name(cn)) {
        if (cw_header_adds_names(nt, id)) new_names = 1;
        else w.reopened = 1;
      }
      if (is_math_module_name(cn)) w.math_own = 1;
    }
    if (!w.reopened && cw_changes_singleton(c, id)) w.reopened = 1;
    /* def Math.f, class << Math, Math.define_singleton_method ... */
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_CallNode) {
      int r = nt_ref(nt, id, k == NK_SingletonClassNode ? "expression" : "receiver");
      if (r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode && is_math_module_name(key_name(c, r)) &&
          !(k == NK_CallNode && nt_name_has(nt, id, BN_MATH_FN_NAME)))
        w.math_own = 1;
    }
  }
  if (new_names && !w.reopened) w.reopened = cw_main_answers_core(c);
  prog_top_stmts(c, cw_top_stmt, &w);   /* the files' top levels, in load order */
  char *first_settled = sp_xcalloc(nc, 1), *early_reads = sp_xcalloc(nc, 1);
  for (int i = 0; i < c->nconsts; i++) {
    int early, first = elab_const_first_write(c, c->consts[i].name, &early);
    first_settled[i] = first >= 0 && w.settled[first];
    if (early) c->consts[i].const_early = 1;
    c->consts[i].const_lit = const_literal_write(c, first);
  }
  /* Every read and listing asks at its statement's point, including the
     defining statement of a body that may run later. */
  for (int id = 0; id < nt->count; id++) {
    const char *rn = cw_read_name(c, id), *cn = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    LocalVar *lv = rn && !cw_path_target(&w, id) ? comp_const(c, rn) : NULL;
    /* (a send lists as the call it sends; one of a computed name onto self in a class body may send `constants`,
       and the dynamic send's arm, made after this pass, lists at the send's point) */
    const char *sn = cn ? call_sent_name(nt, id, NULL) : NULL;
    int rv = cn ? nt_ref(nt, id, "receiver") : -1;
    const Scope *ss = cn && !sn ? comp_scope_of(c, id) : NULL;
    int body_send = ss && !ss->name && is_send_family(cn) && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && holder_cbody(c, id) >= 0;
    int listed = cn && (sn ? is_constants_list_name(sn) : body_send),
        computed = cn && !rn && is_const_query_name(cn) && nt_ref(nt, id, "arguments") >= 0;
    /* `A.const_defined?(:X)` with X keyed by owner only (A__X, B__X: two
       modules own an X) asks the slot A's chain finds; a receiver known
       only at run time asks each constant of that leaf */
    int leaf_q = !lv && rn && cn && is_const_query_name(cn) && !strstr(rn, "::");
    if (leaf_q) {
      int r = nt_ref(nt, id, "receiver");
      NodeKind rk = r >= 0 ? nt_kind(nt, r) : NK_NONE;
      if (nt_is_const_ref_kind(rk)) {
        lv = const_defined_slot(c, const_get_recv_class(c, id, r), rn);
        if (lv) leaf_q = 0;
      }
    }
    if ((!lv && !listed && !computed && !leaf_q) || !cw_placed(&w, id)) continue;
    for (int i = lv ? cw_index(&w, lv) : 0, end = lv ? i + 1 : c->nconsts; i < end; i++) {
      if (leaf_q) {
        const char *kn = c->consts[i].name, *lf = const_key_leaf(kn);
        if (lf == kn || !sp_streq(lf, rn)) continue;
      }
      if (!first_settled[i] && !an_const_read_finds(c, id, c->consts[i].name))
        early_reads[i] |= listed ? 2 : computed ? 4 : 1;
    }
  }
  /* `defined?(base::VERSION)`, base a value: it may ask before any VERSION
     is set (a method defined ahead of the class), so each constant of that
     leaf keeps its presence flag for the answer to read */
  const char **lq = NULL; char *lqmix = NULL; int nlq = 0, lqcap = 0;
  NT_FOREACH_KIND(nt, NK_DefinedNode, d) {
    int v = nt_paren_single(nt, nt_ref(nt, d, "value"));
    if (v < 0 || nt_kind(nt, v) != NK_ConstantPathNode) continue;
    int par = nt_ref(nt, v, "parent");
    if (par < 0 || nt_is_const_ref_kind(nt_kind(nt, par))) continue;
    const char *lf = nt_str(nt, v, "name");
    if (!lf) continue;
    /* (asked once per leaf) */
    int seen = -1;
    for (int q = 0; q < nlq; q++) if (sp_streq(lq[q], lf)) { seen = q; break; }
    if (seen < 0) {
      SP_VEC_ENSURE(lq, lqcap, nlq + 1, 8);
      lqmix = sp_xrealloc(lqmix, sizeof *lqmix * (size_t)lqcap);
      lq[nlq] = lf; lqmix[nlq] = (char)cw_leaf_in_mixin(c, lf); seen = nlq++;
    }
    if (lqmix[seen]) continue;
    for (int i = 0; i < c->nconsts; i++) {
      const char *kn = c->consts[i].name;
      if (kn && sp_streq(const_key_leaf(kn), lf) && !an_const_read_finds(c, v, kn)) early_reads[i] |= 1;
    }
  }
  free(lq); free(lqmix);
  for (int i = 0; i < c->nconsts; i++) {
    if (!early_reads[i]) continue;
    c->consts[i].const_early = 1;
  }
  /* A name that is also a class's (an alias `Key = Impl::Key`) is one slot of
     the flat table for the value and the class, and a read of the class must
     not wait for the value. */
  for (int i = 0; i < c->nconsts; i++)
    if (c->consts[i].const_early && comp_class_c_name_exists(c, c->consts[i].name))
      c->consts[i].const_early = 0;
  an_const_removals(c);
  /* the name a flagged read shows ahead of the constant: "" at the top
     level. Each mark is a string (nt_node_set_str); every mark is found
     first and set after the last read of w.par (comp_parent_map, which the
     edits nt_parents names replace), below the presence marks. */
  int *cref = sp_xcalloc(nn, sizeof(int));
  char *own = sp_xcalloc(nn, 1);
  for (int id = 0; id < nt->count; id++) {
    LocalVar *lv = nt_kind(nt, id) == NK_ConstantReadNode ? comp_const_at(c, id) : NULL;
    if (lv && lv->const_early && cw_placed(&w, id)) cref[id] = 1 + cw_cref_at(&w, id);
  }
  /* Compute consumption once, while the constant pass visits reads. A
     syntactic read may become reachable later in inference. */
  for (int ci = 0; ci < c->nclasses; ci++) c->classes[ci].presence_read = c->classes[ci].path_ns = 0;
  /* the classes a path builder's class is written under (A of `A::B =
     Class.new do ... end`, and A's own enclosing classes) */
  for (int ci = 0; ci < c->nclasses; ci++)
    if (c->classes[ci].def_node >= 0 && nt_kind(nt, c->classes[ci].def_node) == NK_ConstantPathWriteNode)
      for (int e = c->classes[ci].enclosing_class; e >= 0 && !c->classes[e].path_ns; e = c->classes[e].enclosing_class)
        c->classes[e].path_ns = 1;
  plain_headers_build(c);
  NodeKind kinds[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, kinds[k], id) {
    int parent = w.par[id];
    NodeKind pk = nt_kind(nt, parent);
    if (cw_path_target(&w, id) || ((nt_is_class_or_mod_kind(pk)) && nt_ref(nt, parent, "constant_path") == id)) continue;
    int ci = const_class_presence(c, id, 1);
    if (!ci) continue;
    c->classes[ci - 1].presence_read = 1;
    if (id >= (int)nn) continue;
    if (!an_class_needs_presence(c, ci - 1)) own[id] = 2;   /* a plain header's class (plain_presence) */
    else if (nt_kind(nt, c->classes[ci - 1].def_node) == NK_ConstantPathWriteNode) own[id] = 1;
  }
  /* A const_defined? call asks a class's presence flag when that class may
     not be defined yet at the call's point (matching defined?(Foo)). */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    const char *sn = cn ? call_sent_name(nt, id, NULL) : NULL;
    /* (and a const_get of a name only the run gives, whose arms, emit_dynamic_const_get, ask the flag of a class
       that may not be opened yet where the call runs: its NameError, as CRuby's) */
    int dyn_get = cn && sp_streq(cn, "const_get") && sn == cn;
    if (!is_const_defined_name(sn) && !dyn_get) continue;
    int argc = 0;
    const int *av = call_args(nt, id, &argc);
    int arg_idx = is_const_defined_name(cn) || dyn_get ? 0 : 1;
    if (argc <= arg_idx || !av) continue;
    NodeKind ak = nt_kind(nt, av[arg_idx]);
    if (dyn_get && (ak == NK_SymbolNode || ak == NK_StringNode)) continue;
    if (dyn_get) {
      /* (the classes it may name by a leaf, whose header the call may run ahead of: a top-level class of Object's, a
         class directly under the receiver's; one made for sure before the call's window is found by every run of
         it, elab_def_before_call) */
      int recv = nt_ref(nt, id, "receiver");
      NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
      const char *rn = rk == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
      int owner = rn && sp_streq(rn, "Object") ? -1 : nt_is_const_ref_kind(rk) ? const_node_class_index(c, recv) : -2;
      ElabWindow win;
      if (elab_call_window(c, id, &win) == ELAB_YES && win.never) continue;   /* (a body no run reaches) */
      for (int kc = 0; kc < c->nclasses && owner != -2; kc++) {
        const ClassInfo *ki = &c->classes[kc];
        if (ki->presence_read || ki->def_node < 0 || ki->is_singleton_of || ki->enclosing_class != owner) continue;
        int needs = an_class_needs_presence(c, kc), plain = needs ? 0 : class_first_header(c, kc);
        if ((needs || plain) && class_presence_at(c, id, kc, plain, 1) &&
            !elab_def_before_call(c, id, plain ? plain - 1 : ki->def_node))
          c->classes[kc].presence_read = 1;
      }
      continue;
    }
    const char *qm = NULL;
    if (ak == NK_SymbolNode) qm = nt_str(nt, av[arg_idx], "value");
    else if (ak == NK_StringNode) {
      qm = nt_str(nt, av[arg_idx], "content");
      if (!qm) qm = nt_str(nt, av[arg_idx], "unescaped");
    }
    for (int ci = 0; ci < c->nclasses; ci++) {
      if (c->classes[ci].presence_read) continue;
      if (qm) {
        const char *rn = class_ruby_name(c, ci);
        const char *cl = rn ? class_leaf(rn) : NULL;
        if (!cl || !qm_has_segment(qm, cl)) continue;
      }
      int needs = an_class_needs_presence(c, ci);
      int plain = needs ? 0 : class_first_header(c, ci);
      if (!needs && !plain) continue;
      if (class_presence_at(c, id, ci, plain, 1))
        c->classes[ci].presence_read = 1;
    }
  }
  plain_headers_free();
  /* Class#subclasses lists the subclasses whose header has run, as CRuby's
     does while classes load (a library walking a class's descendants from
     class bodies sees only those loaded so far): the call asks each
     candidate's flag, a constant receiver's direct subclasses (by the
     superclass their headers name: the class graph's parents are linked
     later), any class value's every subclass, and their headers store it. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int argc = 0;
    if (!nm || !sp_streq(nm, "subclasses") || (call_args(nt, id, &argc), argc)) continue;
    int r = nt_ref(nt, id, "receiver");
    const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
    mark_subclass_presence_read(c, rn);
  }
  /* Module#constants lists a class or module once its header (or the write that makes it) has run: a program
     that lists constants asks the flag of each class another one holds as its constant */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "constants")) continue;
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *ci = &c->classes[k];
      if (ci->def_node >= 0 && ci->enclosing_class >= 0 && !ci->is_singleton_of && !is_builtin_reopen(ci->name)) ci->presence_read = 1;
    }
    break;
  }
  /* ...and a `super` in a class method named subclasses reaches Class#subclasses
     of the receiving class, any class under the definer's: every subclass */
  NodeKind skinds[] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, skinds[k], id) {
    if (nt_ref(nt, id, "arguments") >= 0) continue;
    int d = w.par[id];
    while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = w.par[d];
    const char *dn = d >= 0 ? nt_str(nt, d, "name") : NULL;
    if (dn && sp_streq(dn, "subclasses")) mark_subclass_presence_read(c, NULL);
  }
  for (int id = 0; id < (int)nn && id < nt->count; id++) {
    /* (a read a desugar made with its holder's name keeps it) */
    if (cref[id] && !nt_str(nt, id, "const_cref")) nt_node_set_str((NodeTable *)nt, id, "const_cref", cref[id] > 1 ? w.crefs[cref[id] - 2] : "");
    if (own[id] == 1) nt_node_set_str((NodeTable *)nt, id, "own_presence", "1");
    if (own[id] == 2) nt_node_set_str((NodeTable *)nt, id, "plain_presence", "1");
  }
  free(cref); free(own);
  for (int i = 0; i < w.ncrefs; i++) free(w.crefs[i]);
  free(w.crefs);
  free(w.settled);
  free(w.seen); free(w.plain);
  free(first_settled); free(early_reads);
}

/* A constant whose value never returns (`X = raise ...`) is never set: any
   read of it is one before its assignment. */
int const_has_flag(const LocalVar *lv) {
  return lv && (lv->const_removed || (lv->const_early && (lv->type == TY_NIL || is_scalar_ret(lv->type))) || lv->type == TY_VOID);
}
/* Is v, a constant write's value, one that never comes: a read of a constant nothing sets (never[k], of each constant of
   that last name), a call on such a value, or the local a write of `m::X = v` holds one in? */
static int const_value_never(Compiler *c, int v, const char *never, int depth) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  if (v < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, v);
  if (k != NK_LocalVariableReadNode && comp_ntype(c, v) != TY_UNKNOWN) return 0;
  const char *nm = nt_str(nt, v, "name");
  if (!nm) return 0;
  if (k == NK_CallNode)
    return nt_ref(nt, v, "receiver") >= 0 && !nt_safe_nav(nt, v) && const_value_never(c, nt_ref(nt, v, "receiver"), never, depth + 1);
  if (k == NK_LocalVariableReadNode) {
    int n = 0;
    if (strncmp(nm, "__cw_v", 6) != 0) return 0;
    for (int w = an_local_writes_named_first(c, nm); w >= 0; w = an_local_writes_named_next(w), n++)
      if (!const_value_never(c, nt_ref(nt, w, "value"), never, depth + 1)) return 0;
    return n > 0;
  }
  if (!nt_is_const_ref_kind(k)) return 0;
  int held = 0;
  for (int i = 0; i < c->nconsts; i++)
    if (sp_streq(const_key_leaf(c->consts[i].name), nm)) { if (!never[i]) return 0; held = 1; }
  if (!held) return 0;   /* (a name of none of the program's is a builtin's, or refused as what it is) */
  for (int i = 0; i < c->nclasses; i++) {
    const char *cn = class_ruby_name(c, i);
    if (cn && sp_streq(class_leaf(cn), nm)) return 0;
  }
  return 1;
}
/* A constant whose every write takes a value that never comes, `X = X + 1` with nothing else to set X, is never set, as
   the one of `X = raise ..` is: TY_VOID (const_has_flag). Once inference has settled. */
void an_consts_never_set(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* (those from the third on read X first, so none of them is the one that sets it) */
  static const NodeKind kinds[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode, NK_ConstantOperatorWriteNode,
                                    NK_ConstantPathOperatorWriteNode, NK_ConstantAndWriteNode, NK_ConstantPathAndWriteNode };
  static const NodeKind sets[] = { NK_ConstantOrWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantTargetNode,
                                   NK_ConstantPathTargetNode };
  if (c->nconsts < 1) return;
  char *never = sp_xcalloc((size_t)c->nconsts, 1);
  int any = 0;
  for (int k = 0; k < 6; k++) NT_FOREACH_KIND(nt, kinds[k], w) {
    HolderRef h;
    if (nt_ref(nt, w, "value") < 0 || !holder_of_node(c, w, &h) || h.kind != HK_CONST || !h.lv || h.lv->type != TY_UNKNOWN) continue;
    never[h.lv - c->consts] = 1;
    any = 1;
  }
  for (int k = 0; any && k < 4; k++) NT_FOREACH_KIND(nt, sets[k], w) {
    HolderRef h;
    if (holder_of_node(c, w, &h) && h.kind == HK_CONST && h.lv) never[h.lv - c->consts] = 0;
  }
  for (int changed = any; changed;) {
    changed = 0;
    for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, kinds[k], w) {
      HolderRef h;
      if (!holder_of_node(c, w, &h) || h.kind != HK_CONST || !h.lv || !never[h.lv - c->consts]) continue;
      if (const_value_never(c, nt_ref(nt, w, "value"), never, 0)) continue;
      never[h.lv - c->consts] = 0;
      changed = 1;
    }
  }
  for (int i = 0; i < c->nconsts; i++) if (never[i]) lv_set_type(&c->consts[i], TY_VOID);
  free(never);
}
/* A header in an unplaced file, and a path write's builder (`A::B =
   Class.new do ... end`, which a value path write was before it), have not
   made their class present merely by being registered in the compiler's
   class table; nor has a header written before code the record places
   ahead of it, which const_class_presence asks of the headers a path
   builder is written under (path_ns) only. */
static int header_in_unplaced_file(Compiler *c, int ci) {
  int node = c->classes[ci].def_node;
  return node >= 0 && elab_point_from(c, node).region > 0;
}
/* Is header node in a block or a lambda, which may run no time however the
   record places the call that takes it (`0.times { class K; end }`)? */
static int header_in_block(Compiler *c, int node) {
  const int *par = comp_parent_map(c);
  for (int p = par[node]; p >= 0; p = par[p])
    if (nt_is_block_kind(nt_kind(c->nt, p))) return 1;
  return 0;
}
/* Is a class/module header node conditional under a branch, a loop or a
   block or lambda (header_in_block) (either
   directly in its own file, e.g. `class K; end if flag`, or in a file loaded
   under a non-rescue branch)? Files loaded only inside a rescue clause keep
   the existing static load-model reachability behavior. */
static int header_under_branch(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  if (node < 0 || header_in_block(c, node)) return node >= 0;
  if (!elab_point_may(c, node)) return 0;
  const int *par = comp_parent_map(c);
  for (int v = node, p = par[v]; p >= 0; v = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_RescueNode) return 0;
    if (k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_CaseMatchNode ||
        nt_is_loop_kind(k) || k == NK_AndNode || k == NK_OrNode || k == NK_RescueModifierNode ||
        (k == NK_CallNode && nt_safe_nav(nt, p) && nt_ref(nt, p, "receiver") != v)) return 1;
    int wmay = 0;
    if (elab_write_value_kind(k, &wmay) && wmay) return 1;
    if (k == NK_ProgramNode) {
      int f = -1;
      for (int i = 0; i < nt_nroots(nt); i++) if (nt_root(nt, i) == p) { f = i; break; }
      if (f <= 0) return 0;
      int any_load = 0, any_rescue = 0;
      NT_FOREACH_KIND(nt, NK_LoadNode, lid) {
        if ((int)nt_int(nt, lid, "target_file", -1) != f) continue;
        any_load = 1;
        for (int lp = par[lid]; lp >= 0; lp = par[lp])
          if (nt_kind(nt, lp) == NK_RescueNode) { any_rescue = 1; break; }
      }
      return any_load && !any_rescue;
    }
  }
  return 0;
}
/* Is header node in a body that runs later than its statement, if at all: a lambda's, or a block kept to run later
   (`proc { class K; end }`, elab_block_runs)? The class is there once the body has run, and a read ahead of it
   raises NameError, as one ahead of a header under a branch does */
static int header_in_deferred_body(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  for (int p = node >= 0 ? par[node] : -1; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode || k == NK_DefNode) return 0;
    if (k == NK_LambdaNode) return 1;
    if (k == NK_BlockNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_CallNode && elab_block_runs(c, par[p]) == ELAB_BLK_LATER) return 1;
  }
  return 0;
}
/* May the header node raise ahead of making its class, with the program going on after it: does it name a superclass
   the program's own condition may leave unmade (`class Kid < Base`, Base autoloaded or opened under an if), under a
   begin with a rescue in its file, or in a file another one loads? */
static int header_super_may_raise(Compiler *c, int node) {
  static int depth;
  const NodeTable *nt = c->nt;
  int sup = node >= 0 && nt_kind(nt, node) == NK_ClassNode ? nt_ref(nt, node, "superclass") : -1;
  if (sup < 0 || !nt_is_const_ref_kind(nt_kind(nt, sup)) || depth >= 16) return 0;
  const int *par = comp_parent_map(c);
  int caught = 0;
  for (int p = par[node]; p >= 0 && !caught; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    caught = k == NK_RescueModifierNode || (k == NK_BeginNode && nt_ref(nt, p, "rescue_clause") >= 0) ||
             (k == NK_ProgramNode && p != nt_root(nt, 0));
  }
  if (!caught) return 0;
  depth++;
  int may = an_class_needs_presence(c, const_node_class_index(c, sup));
  depth--;
  return may;
}
int an_class_needs_presence(Compiler *c, int ci) {
  if (ci < 0 || ci >= c->nclasses) return 0;
  /* A builtin already exists; a later header only reopens it. */
  if (c->classes[ci].is_builtin_const || builtin_class_id(c->classes[ci].name) ||
      is_builtin_exception_name(c->classes[ci].name)) return 0;
  /* (a singleton class the passes made for one object, `def U.inspect`, is no constant of the program) */
  if (c->classes[ci].is_singleton_of || c->object_standin == ci + 1 || comp_basic_standin(c, ci)) return 0;
  if (c->classes[ci].au_err) return 1;   /* (its autoload's load may have raised a LoadError, before the header or after) */
  int node = c->classes[ci].def_node;
  if (node >= 0 && nt_kind(c->nt, node) == NK_ConstantPathWriteNode) return 1;
  /* (a builder under a condition, `K = Class.new { } unless defined?(K)`, or a
     class/module header under a branch/loop: the class is present once it has
     run, and a read ahead of it or after it, which it may not have, asks) */
  /* A method defined before a record builder can read the class before its assignment. */
  if (node >= 0 && nt_kind(c->nt, node) == NK_ConstantWriteNode && (class_def_record(c->nt, node) >= 0 || elab_point_may(c, node))) return 1;
  if (node >= 0 && nt_is_class_or_mod_kind(nt_kind(c->nt, node)) && header_under_branch(c, node)) return 1;
  if (node >= 0 && nt_is_class_or_mod_kind(nt_kind(c->nt, node)) && header_in_deferred_body(c, node)) return 1;
  if (header_super_may_raise(c, node)) return 1;
  return c->classes[ci].path_ns || header_in_unplaced_file(c, ci);
}
/* A class of the program's own that only plain headers (`class K`, `module
   K`) open, each a statement the load phase runs at its point in region 0
   without a condition, is present once the first of them has run, as an
   assignment makes its constant: a read the program writes ahead of it
   raises NameError. 1 + that header, or 0 for any other class: one a
   constant write binds (`K = Class.new`, an alias of it), or a header
   opens that has no point (in a method, a block, a file loaded from a
   method or under a condition), whose presence the record cannot tell. A
   header with the class's leaf name the record does not map to a class
   counts as one of its own. */
/* (the table class_first_header answers from, built once per constant
   pass over every header and constant write at once: per class, 1 + its
   first header, 0 for none seen, -1 for a class that does not qualify) */
static int *plain_first, plain_nclasses;
static const char *class_leaf(const char *full) {
  const char *l = full ? strrchr(full, ':') : NULL;
  return l ? l + 1 : full;
}
/* Does `qm` (either a bare name or a `::`-qualified path) contain segment `cl`? */
static int qm_has_segment(const char *qm, const char *cl) {
  if (!qm || !cl) return 0;
  size_t clen = strlen(cl);
  const char *p = qm;
  if (p[0] == ':' && p[1] == ':') p += 2;
  while (*p) {
    const char *sep = strstr(p, "::");
    size_t len = sep ? (size_t)(sep - p) : strlen(p);
    if (len == clen && strncmp(p, cl, clen) == 0) return 1;
    if (!sep) break;
    p = sep + 2;
  }
  return 0;
}
static const Compiler *leaf_c;
static int leaf_cmp(const void *a, const void *b) {
  return strcmp(class_leaf(leaf_c->classes[*(const int *)a].name), class_leaf(leaf_c->classes[*(const int *)b].name));
}
/* Disqualify each class whose leaf name is `leaf` (`by`: the class indices
   sorted by leaf) */
static void plain_drop_leaf(Compiler *c, const int *by, int n, const char *leaf) {
  int a = 0, b = n;
  while (a < b) { int m = (a + b) / 2; if (strcmp(class_leaf(c->classes[by[m]].name), leaf) < 0) a = m + 1; else b = m; }
  for (; a < n && sp_streq(class_leaf(c->classes[by[a]].name), leaf); a++) plain_first[by[a]] = -1;
}
static void plain_headers_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  int n = c->nclasses, nb = 0;
  free(plain_first);
  plain_first = sp_xcalloc((size_t)(n ? n : 1), sizeof *plain_first);
  int *by = sp_xmalloc(sizeof(int) * (size_t)(n ? n : 1));
  plain_nclasses = n;
  for (int ci = 0; ci < n; ci++) {
    const char *full = c->classes[ci].name;
    int def = c->classes[ci].def_node;
    NodeKind dk = def >= 0 ? nt_kind(nt, def) : NK_NONE;
    if (!full || c->classes[ci].is_builtin_const || builtin_class_id(full) || is_builtin_exception_name(full) ||
        (!nt_is_class_or_mod_kind(dk))) plain_first[ci] = -1;
    if (full) by[nb++] = ci;
  }
  leaf_c = c;
  qsort(by, (size_t)nb, sizeof *by, leaf_cmp);
  NodeKind hk[] = { NK_ClassNode, NK_ModuleNode };
  for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, hk[k], id) {
    const char *hl = class_leaf(class_def_name(nt, id));
    if (!hl) continue;
    int hc = elab_header_class(c, id, NULL, NULL);
    /* (a header the record maps to no class counts as one of each class
       with its leaf name) */
    if (hc < 0 || hc >= n) { plain_drop_leaf(c, by, nb, hl); continue; }
    if (plain_first[hc] < 0) continue;
    LoadPoint hp = elab_point_of(c, id);
    if (hp.region != 0 || elab_point_may(c, id) || elab_in_method_body(c, id)) plain_first[hc] = -1;
    else if (!plain_first[hc] || elab_cmp(hp, elab_point_of(c, plain_first[hc] - 1)) == PROG_BEFORE) plain_first[hc] = id + 1;
  }
  NodeKind wk[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode };
  for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, wk[k], id) {
    int t = k ? nt_ref(nt, id, "target") : id;
    const char *wn = t >= 0 ? nt_str(nt, t, "name") : NULL;
    if (wn) plain_drop_leaf(c, by, nb, wn);
  }
  free(by);
}
static void plain_headers_free(void) { free(plain_first); plain_first = NULL; plain_nclasses = 0; }
static int class_first_header(Compiler *c, int ci) {
  (void)c;
  return plain_first && ci >= 0 && ci < plain_nclasses && plain_first[ci] > 0 ? plain_first[ci] : 0;
}
/* Is this constant read one the program wrote (parsed, or a copy of one
   parsed), not one a pass made to test or name a class it already holds
   (a value path's arms, a rescue's class list)? */
static int const_read_written(const NodeTable *nt, int id) {
  for (int k = 0; k < 32 && id >= 0; k++) {
    if (!nt->orig_lo || id < nt->orig_lo) return 1;
    id = nt_clone_source(nt, id);
  }
  return 0;
}
/* The lexical class and its enclosing classes already exist when their
   bodies or methods run. The scope walk owns both of these facts. A path
   builder's constant is bound only once its block has run: a read finds
   it when the record places the read after the write completes, and asks
   the flag otherwise, in the block and in what the block defines too, when
   it is a constant read of the program (program: an_const_presence asks of
   each, and marks those that ask `own_presence`), not a reference to the
   class the passes made of self later. */
static int class_presence_at(Compiler *c, int id, int ci, int plain, int program) {
  int def = plain ? plain - 1 : c->classes[ci].def_node, in_own = 0;
  Scope *scope = comp_scope_of(c, id);
  int own = scope && scope->class_id >= 0 ? scope->class_id : id < c->node_cap ? c->node_cbody[id] : -1;
  for (; own >= 0 && !in_own; own = c->classes[own].enclosing_class) in_own = own == ci;
  if (nt_kind(c->nt, def) != NK_ConstantPathWriteNode) {
    if (in_own) return 0;
    if (c->classes[ci].au_err || header_in_unplaced_file(c, ci)) return ci + 1;
    /* a read that can run ahead of the header (top-level code, BEGIN, a
       method or a proc made before it), or after one that may not have run
       (under a condition), asks its flag */
    LoadPoint rp = elab_point_from(c, id);
    return rp.region >= 0 && (elab_point_may(c, def) || header_in_block(c, def) || header_super_may_raise(c, def) || elab_cmp(rp, elab_point_of(c, def)) != PROG_AFTER) ? ci + 1 : 0;
  }
  /* a read the record places after the write completes reads the class,
     unless the write may not have run (under a condition, in a file loaded
     under one) */
  if (!elab_point_may(c, def) && elab_cmp(elab_point_from(c, id), elab_point_done(c, def)) == PROG_AFTER) return 0;
  return !in_own || program || nt_str(c->nt, id, "own_presence") ? ci + 1 : 0;
}
static int const_class_presence(Compiler *c, int id, int program) {
  /* (a class test a split made: no instance of a class not yet defined exists) */
  if (nt_pass_flag(c->nt, id, NT_PF_CLASS_TEST)) return 0;
  NodeKind ik = nt_kind(c->nt, id);
  int ci = nt_is_const_ref_kind(ik) ? const_node_class_index(c, id) : -1;
  int plain = 0;
  if (!an_class_needs_presence(c, ci)) {
    /* (a plain header's class: the constant pass answers each read once and
       marks those that ask `plain_presence`, so a later ask costs no walk
       and no rebuild of the record) */
    if (!program) return ci >= 0 && nt_str(c->nt, id, "plain_presence") ? ci + 1 : 0;
    plain = const_read_written(c->nt, id) ? class_first_header(c, ci) : 0;
    if (!plain) return 0;
  }
  return class_presence_at(c, id, ci, plain, program);
}

/* The creation that sets the flag is a header or a class-valued constant
   assignment. Codegen renders the same store after either definition. */
int an_class_presence_write(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  int ci = -1;
  if (nt_is_class_or_mod_kind(k)) ci = elab_header_class(c, id, NULL, NULL);
  else if (k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode) {
    /* (the class this write defines: `K = Class.new`) */
    ci = comp_class_of_def(c, id);
  }
  return an_class_presence_is_read(c, ci) ? ci + 1 : 0;
}

/* The slot whose presence evaluating this constant node observes. Path
   parents ask separately, before their child's value is used. */
ConstReadEffect an_const_read_effect(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  if (!nt_kind_is_constant(k)) return (ConstReadEffect){0};
  LocalVar *lv = comp_const_at(c, id);
  /* (a read copied after the constant pass, whose class that pass gave no
     flag, asks none) */
  int cp = const_class_presence(c, id, 0);
  if (cp && !an_class_presence_is_read(c, cp - 1)) cp = 0;
  /* `Own::LIMIT` with LIMIT in a module Own includes under a condition: found where the include ran */
  int mg = 0, mm = -1, par = k == NK_ConstantPathNode ? nt_ref(c->nt, id, "parent") : -1;
  if (par >= 0 && nt_kind_is_constant(nt_kind(c->nt, par))) {
    int pk = const_node_class_index(c, par);
    const char *leaf = nt_str(c->nt, id, "qc_orig_name") ? nt_str(c->nt, id, "qc_orig_name") : nt_str(c->nt, id, "name");
    mm = pk >= 0 ? class_const_by_may_mixin(c, pk, leaf) : -1;
    if (mm >= 0) mg = pk + 1;
  }
  /* (a bare read in a top-level class's body or method, whose lexical scope is the class alone: its ancestry, where
     an include that may not run brings the name, as `K::NAME` is; not a name the top level holds, which the read
     finds through Object either way) */
  else if (k == NK_ConstantReadNode && lv && !const_has_flag(lv)) {
    const Scope *s = comp_scope_of(c, id);
    int pk = s ? s->class_id : -1;
    const char *leaf = nt_str(c->nt, id, "name");
    if (pk >= 0 && pk < c->nclasses && c->classes[pk].enclosing_class < 0 && leaf && !const_value_path_top(c, leaf)) {
      mm = class_const_by_may_mixin(c, pk, leaf);
      if (mm >= 0) mg = pk + 1;
    }
  }
  return (ConstReadEffect){ const_has_flag(lv) && (k != NK_ConstantPathNode || const_path_reaches_leaf_const(c, id)) ? lv : NULL,
                           cp, mg, mm };
}

/* See analyze.h. */
int an_const_path_keys(Compiler *c, int v, const char **early, int cap, int *reads) {
  const NodeTable *nt = c->nt;
  int ne = 0;
  if (v < 0) return -1;
  NodeKind vk = nt_kind(nt, v);
  if (!nt_is_const_ref_kind(vk)) return -1;
  /* (the platform's <time.h> or sys/resource.h decides, at run time, and the
     system's table a Socket constant that not every platform defines:
     emit_defined_value) */
  if (vk == NK_ConstantPathNode &&
      (process_platform_path(c, v) || (socket_table_path(c, v) && !nt_name_has(nt, v, BN_SOCK_CONST_ALWAYS))))
    return -1;
  /* each leaf must be a member of what its parent names, not only resolve
     by its own name somewhere in the program */
  if (vk == NK_ConstantPathNode && const_path_misses_member(c, v)) return -1;
  for (int seg = v; ; ) {
    const char *nm = const_key_at(c, seg);
    ConstReadEffect ce = an_const_read_effect(c, seg);
    /* (a registered segment may name a constant though no write defines it) */
    if (!const_seg_resolves(c, seg)) return -1;
    LocalVar *lv = comp_const(c, nm);
    /* (File::LOCK_EX is not the program's LOCK_EX, whenever that is written) */
    if (lv && lv->const_early && !const_path_reaches_leaf_const(c, seg)) lv = NULL;
    int check = (lv && lv->const_early) || ce.class_presence;
    if (check && ne < cap) {
      if (early) early[ne] = lv ? lv->name : nm;
      if (reads) reads[ne] = seg;
      ne++;
    }
    else if (check) return -1;
    if (vk != NK_ConstantPathNode) return ne;
    int par = nt_ref(nt, seg, "parent");
    /* `::Root` anchor: the root must be defined at the TOP level, not
       through a same-named nested module (#3320) */
    if (par < 0) return const_name_resolves_top_level(c, nm) || const_seg_builtin(c, seg) ? ne : -1;
    if (nt_kind(nt, par) == NK_ConstantPathNode) { seg = par; continue; }
    if (nt_kind(nt, par) == NK_ConstantReadNode) {
      const char *pn = const_key_at(c, par);
      ConstReadEffect pe = an_const_read_effect(c, par);
      if (!const_seg_resolves(c, par)) return -1;
      LocalVar *plv = comp_const(c, pn);
      int check = (plv && plv->const_early) || pe.class_presence;
      if (check && ne < cap) {
        if (early) early[ne] = plv ? plv->name : pn;
        if (reads) reads[ne] = par;
        ne++;
      }
      else if (check) return -1;
      return ne;
    }
    return -1;                                  /* dynamic parent: no fold */
  }
}

/* See analyze.h. */
int an_const_read_may_raise(Compiler *c, int id) {
  if (an_const_path_keys(c, id, NULL, 0, NULL) != 0 || !an_const_effect_runs_nothing(an_const_read_effect(c, id))) return 1;
  if (const_path_is_private(c, id)) return 1;
  /* (each segment of a path, the leaf first: `Scope::HIDDEN::X` stops at
     the private one, and `Outer::TOPV` read in Item, whose own Outer lacks
     TOPV, at the scope the record settles holds none) */
  for (int seg = id; nt_kind(c->nt, seg) == NK_ConstantPathNode; seg = nt_ref(c->nt, seg, "parent")) {
    int scope = -1;
    if (const_path_misses_toplevel(c, seg) || (elab_path_names_none(c, seg, &scope) && scope >= 0))
      return 1;
  }
  return 0;
}

/* A definition-only file still runs a header's presence store when a
   constant read in this program consumes it. */
int an_class_presence_is_read(const Compiler *c, int ci) {
  return ci >= 0 && ci < c->nclasses && c->classes[ci].presence_read;
}

/* A constant whose class value a consumer may fold away must retain the
   read. Inference has already resolved builtin values and class aliases. */
int an_const_read_keeps_class(Compiler *c, int id) {
  return nt_kind_is_constant(nt_kind(c->nt, id)) && comp_ntype(c, id) == TY_CLASS;
}

int an_const_read_is_value(Compiler *c, int id) {
  NodeKind k = nt_kind(c->nt, id);
  const char *nm = const_key_at(c, id);
  if (!nt_kind_is_constant(k) || !nm || is_builtin_class_name(nm) || !comp_const(c, nm)) return 0;
  int ci = const_node_class_index(c, id);
  if (ci < 0) return 1;
  /* Reassigned constants (e.g. `K = A; K = B if cond`) have no single class
     provable across all paths; keep them on the run-time value route. */
  int core = -1;
  if (elab_class_ref_at(c, id, &core) < 0 && elab_class_ref_one(c, id) < 0) return 1;
  /* A constant alias holding another class (`BLOCK = Probe::Block`) stays on
     the value route rather than becoming a static path lookup (#4259). */
  const char *leaf = nt_str(c->nt, id, "name");
  if (!leaf || !c->classes[ci].name || !sp_streq(c->classes[ci].name, leaf)) return 1;
  return 0;
}

/* ---- a builtin class by a constant alias -------------------------------

   `K = Range; K.new(1, 3)`: the passes and the emitters know a builtin's class methods by the class's written name,
   so a call on K, and is_a? of K, are made the call on Range. Only where K is Range at the read whatever ran:

     - the write is a plain statement of the top level or of a module or class body there, and the one thing in the
       program that binds the name (a second write, `||=`, or `class K` leaves every read as written);
     - the value is a builtin class, or an alias found the same way, and no body defines a constant of the class's name
       (one inside another class, `P = Enumerator::Product`, is of those bca_nested lists, and only P.new and P === x
       are calls on it);
     - the read comes after the write in the program's text, and names the constant from inside the body that
       holds it, or by its path (`M::K`), or anywhere for one of the top level. */
typedef struct { const char *holder; const char *cls; } BcaAlias;   /* the path of the body that holds it, "" the top level */
typedef struct {
  Compiler *c;
  ANameIndex bound;    /* each binding of a constant, by its last name */
  ANameIndex inner;    /* ...those that are no statement of a top level */
  ANameIndex cand;     /* each write that may make an alias, by name: its index in alias */
  BcaAlias *alias;     /* cls NULL until the walk reaches the write */
  int changed, no_paths;
  int stmt;            /* the last statement the walk entered that is no value of a def */
  int def_body;        /* the body of the last def it entered */
  char **path; int npath, path_cap;   /* the paths of the bodies the walk is inside, NULL one it cannot name */
  char **kept; int nkept, kept_cap;   /* every path made, freed at the end: an alias names one as its holder */
  int *nested; int nnested, nested_cap;   /* the reads to spell as a path, which takes a new node: after the walk */
} Bca;

/* The builtin classes inside another one whose `new` is known by the path written, or NULL */
const char *bca_nested(const char *path) {
  static const char *const paths[] = { "Enumerator::Product", "Enumerator::Chain", "File::Stat", NULL };
  for (int i = 0; paths[i]; i++) if (sp_streq(path, paths[i])) return paths[i];
  return NULL;
}

/* the name a node binds as a constant, or NULL */
static const char *bca_binds(const NodeTable *nt, int id) {
  switch (nt_kind(nt, id)) {
  case NK_ClassNode: case NK_ModuleNode: {
    int p = nt_ref(nt, id, "constant_path");
    return p >= 0 ? nt_str(nt, p, "name") : NULL;
  }
  case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
  case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode:
    return nt_str(nt, id, "name");
  case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
  case NK_ConstantPathOperatorWriteNode: {
    int t = nt_ref(nt, id, "target");
    return t >= 0 ? nt_str(nt, t, "name") : NULL;
  }
  default: return NULL;
  }
}

/* Is nm a constant some builtin holds (File::SEPARATOR), which a class under that builtin reads ahead of the top
   level's? */
static int bca_scoped_name(const char *nm) {
  const char *s;
  for (int i = 0; (s = builtin_scoped_const_name_at(i)); i++) if (sp_streq(s, nm)) return 1;
  return 0;
}

/* the method the call names, that of a literal `send` included, or NULL */
static const char *bca_called(const NodeTable *nt, int id) {
  const char *n = nt_str(nt, id, "name");
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (n && an > 0 && (sp_streq(n, "send") || sp_streq(n, "__send__") || sp_streq(n, "public_send"))) return an_literal_name(nt, av[0]);
  return n;
}

/* Can the call bind or remove a constant the text does not show? */
static int bca_hides_binding(const NodeTable *nt, int id) {
  static const char *const names[] = { "const_set", "remove_const", "autoload", NULL };
  static const char *const texts[] = { "eval", "class_eval", "module_eval", "instance_eval", NULL };
  const char *n = bca_called(nt, id);
  int an = 0;
  nt_call_args(nt, id, &an);
  if (!n) return 0;
  for (int i = 0; names[i]; i++) if (sp_streq(n, names[i])) return 1;
  for (int i = 0; an > 0 && texts[i]; i++) if (sp_streq(n, texts[i])) return 1;
  return 0;
}

/* The path the reference spells (`A::B`), into buf; 0 for one that is no plain path. A leading `::` or `Object::` is
   dropped. */
static int bca_path(const NodeTable *nt, int id, char *buf, size_t n) {
  const char *nm = id >= 0 ? nt_str(nt, id, "name") : NULL;
  if (!nm) return 0;
  int k = 0;
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    int p = nt_ref(nt, id, "parent");
    const char *pn = p >= 0 && nt_kind(nt, p) == NK_ConstantReadNode ? nt_str(nt, p, "name") : NULL;
    if (p >= 0 && !(pn && sp_streq(pn, "Object"))) {
      if (!bca_path(nt, p, buf, n)) return 0;
      k = (int)strlen(buf);
      if ((size_t)k + 3 > n) return 0;
      memcpy(buf + k, "::", 3);
      k += 2;
    }
  }
  else if (nt_kind(nt, id) != NK_ConstantReadNode) return 0;
  return snprintf(buf + k, n - (size_t)k, "%s", nm) < (int)(n - (size_t)k);
}

static int bca_has(const ANameIndex *x, const char *nm) {
  int i = ani_first(x, nm);
  return i < x->n && sp_streq(x->e[i].name, nm);
}

/* The builtin class the reference names through an alias the walk has passed, or NULL. */
static const char *bca_alias_of(Bca *b, int id) {
  const NodeTable *nt = b->c->nt;
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NONE;
  const char *nm = nt_is_const_ref_kind(k) ? nt_str(nt, id, "name") : NULL;
  if (!nm) return NULL;
  int i = ani_first(&b->cand, nm);
  if (i >= b->cand.n || !sp_streq(b->cand.e[i].name, nm)) return NULL;
  const BcaAlias *a = &b->alias[b->cand.e[i].v];
  if (!a->cls) return NULL;
  if (k == NK_ConstantReadNode) {
    if (!*a->holder) return a->cls;
    for (int p = 0; p < b->npath; p++) if (b->path[p] && sp_streq(b->path[p], a->holder)) return a->cls;
    return NULL;
  }
  char buf[512];
  if (b->no_paths || !bca_path(nt, id, buf, sizeof buf)) return NULL;
  size_t h = strlen(a->holder);
  if (!h) return sp_streq(buf, nm) ? a->cls : NULL;
  if (strncmp(buf, a->holder, h) != 0 || strncmp(buf + h, "::", 2) != 0 || !sp_streq(buf + h + 2, nm)) return NULL;
  char *sep = strstr(buf, "::");
  *sep = 0;   /* the path's first name, read from anywhere, is the top level's */
  return bca_has(&b->bound, buf) && !bca_has(&b->inner, buf) ? a->cls : NULL;
}

/* Does the program assign the constant nm, once or more, past any class or module of the name it defines? What the
   constant holds may then be any class. */
static int bca_assigned(const Bca *b, const char *nm) {
  const NodeTable *nt = b->c->nt;
  for (int i = ani_first(&b->bound, nm); i < b->bound.n && sp_streq(b->bound.e[i].name, nm); i++) {
    NodeKind k = nt_kind(nt, b->bound.e[i].v);
    if (k != NK_ClassNode && k != NK_ModuleNode) return 1;
  }
  return 0;
}

/* Does the program bind nm in the class outer: in a body of it, or by a path that ends in it (`File::Stat = x`)? A
   constant of that name anywhere else is another one than the nested class. */
static int bca_bound_in(const Bca *b, const char *outer, const char *nm) {
  const NodeTable *nt = b->c->nt;
  const int *par = comp_parent_map(b->c);
  for (int i = ani_first(&b->bound, nm); i < b->bound.n && sp_streq(b->bound.e[i].name, nm); i++) {
    int id = b->bound.e[i].v, t = nt_kind(nt, id) == NK_ConstantPathTargetNode ? id : nt_ref(nt, id, "constant_path");
    if (t < 0) t = nt_ref(nt, id, "target");
    int in = t >= 0 && nt_kind(nt, t) != NK_ConstantReadNode ? nt_ref(nt, t, "parent") : -1;
    if (in < 0) {   /* (a name alone is bound in the body around it) */
      int p = par[id];
      while (p >= 0 && nt_kind(nt, p) != NK_ClassNode && nt_kind(nt, p) != NK_ModuleNode) p = par[p];
      in = p >= 0 ? nt_ref(nt, p, "constant_path") : -1;
      if (in < 0) continue;
    }
    /* (a parent that is no constant, `x::Stat = 1`, may be any class) */
    if (!nt_is_const_ref_kind(nt_kind(nt, in)) || sp_streq(nt_str(nt, in, "name"), outer) || bca_assigned(b, nt_str(nt, in, "name"))) return 1;
  }
  return 0;
}

/* The builtin class a write's value names: by its own name, or through an alias */
static const char *bca_value_class(Bca *b, int v) {
  const NodeTable *nt = b->c->nt;
  const char *al = bca_alias_of(b, v);
  char buf[512];
  if (al || !nt_is_const_ref_kind(v >= 0 ? nt_kind(nt, v) : NK_NONE) || !bca_path(nt, v, buf, sizeof buf)) return al;
  const char *in = bca_nested(buf);
  if (in) {
    *strstr(buf, "::") = 0;
    return bca_has(&b->inner, buf) || bca_bound_in(b, buf, nt_str(nt, v, "name")) ? NULL : in;
  }
  return is_builtin_class_name(buf) && !strstr(buf, "::") && !bca_has(&b->inner, buf) ? nt_str(nt, v, "name") : NULL;
}

/* A statement of a class body every such body compiles with: a def, or a call of a word below on names written out. */
static int bca_plain_body_stmt(const NodeTable *nt, int s) {
  static const char *const words[] = { "attr_reader", "attr_writer", "attr_accessor", "private", "public", "protected", NULL };
  if (nt_kind(nt, s) == NK_DefNode) return nt_ref(nt, s, "receiver") < 0;
  if (nt_kind(nt, s) != NK_CallNode || nt_ref(nt, s, "receiver") >= 0 || nt_ref(nt, s, "block") >= 0) return 0;
  const char *n = nt_str(nt, s, "name");
  int an = 0, known = 0;
  const int *av = nt_call_args(nt, s, &an);
  for (int i = 0; n && words[i] && !known; i++) known = sp_streq(n, words[i]);
  for (int i = 0; i < an; i++) if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_DefNode) return 0;
  return known;
}

/* The last argument of a Struct.new: `keyword_init: true` or false */
static int bca_keyword_init(const NodeTable *nt, int a) {
  int n = 0; const int *el = nt_kind(nt, a) == NK_KeywordHashNode ? nt_arr(nt, a, "elements", &n) : NULL;
  if (n != 1 || nt_kind(nt, el[0]) != NK_AssocNode) return 0;
  const char *k = an_literal_name(nt, nt_ref(nt, el[0], "key"));
  int v = nt_ref(nt, el[0], "value");
  NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NONE;
  return k && sp_streq(k, "keyword_init") && (vk == NK_TrueNode || vk == NK_FalseNode);
}

/* Is constant sup a class that Class.new takes as written: Object, an exception, or one the program makes? */
static int bca_superclass(Bca *b, int sup) {
  const NodeTable *nt = b->c->nt;
  const char *n = nt_str(nt, sup, "name");
  if (!n) return 0;
  int i = ani_first(&b->bound, n);
  if (i >= b->bound.n || !sp_streq(b->bound.e[i].name, n))
    return sp_streq(n, "Object") || sp_streq(n, "BasicObject") || is_builtin_exception_name(n);
  int w = b->bound.e[i].v;
  if (nt_kind(nt, w) == NK_ClassNode) return !is_builtin_class_name(n);
  int v = nt_kind(nt, w) == NK_ConstantWriteNode ? nt_ref(nt, w, "value") : -1;
  const char *m = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  int r = m ? nt_ref(nt, v, "receiver") : -1;
  return r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && (sp_streq(m, "new") || sp_streq(m, "define"));
}

/* Does call id compile as a call on cls written out? A call that makes a class is read before the program runs: one
   with a member, a superclass or a body known only then is refused, where on the alias it raises as it runs, so it is
   left there. (Any other call that is refused is refused as it is emitted, and raises: emit_call_builtin_split_arm.) */
static int bca_takes(Bca *b, int id, const char *cls, int stmt) {
  const NodeTable *nt = b->c->nt;
  if (strstr(cls, "::")) return sp_streq(nt_str(nt, id, "name"), "new") || sp_streq(nt_str(nt, id, "name"), "===");
  int rec = sp_streq(cls, "Struct") || sp_streq(cls, "Data"), mod = sp_streq(cls, "Module");
  if (sp_streq(cls, "Complex")) {   /* (rect and polar read their parts one by one) */
    int cn = 0; const int *cv = nt_call_args(nt, id, &cn);
    return cn > 0 && !nt_argv_has_splat(nt, cv, cn);
  }
  if (sp_streq(cls, "Range")) {     /* (nor does a Range hold a Hash written out) */
    int rn = 0; const int *rv = nt_call_args(nt, id, &rn);
    for (int i = 0; i < rn && i < 2; i++) if (nt_kind(nt, rv[i]) == NK_HashNode) return 0;
    return 1;
  }
  if (!rec && !mod && !sp_streq(cls, "Class")) return 1;
  const char *own = nt_str(nt, id, "name"), *n = bca_called(nt, id);
  if (n && !sp_streq(n, sp_streq(cls, "Data") ? "define" : "new")) return 1;
  if (n != own) return 0;   /* (through send, or by a name only the run knows) */
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (an > 0 && sp_streq(cls, "Struct") && bca_keyword_init(nt, av[an - 1])) an--;
  if (!rec && (mod ? an > 0 : an > 1)) return 0;
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (rec ? k != NK_SymbolNode : !nt_is_const_ref_kind(k) || !bca_superclass(b, av[i])) return 0;
  }
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return 1;
  if (nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) return 0;
  int body = nt_ref(nt, blk, "body"), sn = 0;
  if (body < 0) return 1;
  if (stmt || nt_kind(nt, body) != NK_StatementsNode) return 0;   /* (as a statement, its defs compile, called or not) */
  const int *st = nt_arr(nt, body, "body", &sn);
  for (int i = 0; i < sn; i++) if (!bca_plain_body_stmt(nt, st[i])) return 0;
  return 1;
}

static void bca_retarget(Bca *b, int id) {
  const char *cls = bca_alias_of(b, id);
  NodeTable *nt = (NodeTable *)b->c->nt;
  if (!cls) return;
  if (strstr(cls, "::")) {
    if (b->nnested == b->nested_cap) {
      b->nested_cap = b->nested_cap ? b->nested_cap * 2 : 8;
      b->nested = sp_xrealloc(b->nested, (size_t)b->nested_cap * sizeof *b->nested);
    }
    nt_node_set_str(nt, id, "name", cls);
    b->nested[b->nnested++] = id;
    b->changed = 1;
    return;
  }
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    nt_node_set_ref(nt, id, "parent", -1);
    nt_node_set_type(nt, id, "ConstantReadNode");
  }
  nt_node_set_str(nt, id, "name", cls);
  b->changed = 1;
}

/* The walk, in the program's order. plain: the node is a statement of the top level or of a class or module body
   there, which runs once and whatever the run does. */
static void bca_walk(Bca *b, int id, int plain) {
  NodeTable *nt = (NodeTable *)b->c->nt;
  if (id < 0) return;
  NodeKind k = nt_kind(nt, id);
  int stmt = b->stmt == id;
  if (k == NK_PreExecutionNode) return;   /* (BEGIN runs ahead of the write) */
  int f = prog_ordered_load(b->c, id);
  if (f >= 0) {   /* a required file's top level runs here, inside no body */
    char **in = b->path;
    int nin = b->npath, cap = b->path_cap;
    b->path = NULL; b->npath = b->path_cap = 0;
    bca_walk(b, nt_root(nt, f), plain);
    free(b->path);
    b->path = in; b->npath = nin; b->path_cap = cap;
    return;
  }
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    int cp = nt_ref(nt, id, "constant_path");
    const char *nm = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
    const char *up = b->npath ? b->path[b->npath - 1] : "";
    bca_walk(b, nt_ref(nt, id, "superclass"), 0);
    if (b->npath == b->path_cap) {
      b->path_cap = b->path_cap ? b->path_cap * 2 : 8;
      b->path = sp_xrealloc(b->path, (size_t)b->path_cap * sizeof *b->path);
    }
    char *path = NULL;
    if (nm && up) {
      size_t n = strlen(up) + strlen(nm) + 3;
      path = sp_xmalloc(n);
      snprintf(path, n, "%s%s%s", up, *up ? "::" : "", nm);
      if (b->nkept == b->kept_cap) {
        b->kept_cap = b->kept_cap ? b->kept_cap * 2 : 8;
        b->kept = sp_xrealloc(b->kept, (size_t)b->kept_cap * sizeof *b->kept);
      }
      b->kept[b->nkept++] = path;
    }
    b->path[b->npath++] = path;
    bca_walk(b, nt_ref(nt, id, "body"), plain && path);
    b->npath--;
  }
  else {
    int inner = plain && (k == NK_ProgramNode || k == NK_StatementsNode), last = -1;
    if (k == NK_DefNode) b->def_body = nt_ref(nt, id, "body");
    else if (k == NK_StatementsNode && id == b->def_body) {
      int sn = 0; const int *st = nt_arr(nt, id, "body", &sn);
      if (sn) last = st[sn - 1];
    }
    NtChildIter it = nt_children(nt, id);
    for (int ch; nt_child_next(nt, &it, &ch); ) {
      if (k == NK_StatementsNode && ch != last) b->stmt = ch;
      bca_walk(b, ch, inner);
    }
  }
  if (k == NK_ConstantWriteNode && plain) {
    int i = ani_first(&b->cand, nt_str(nt, id, "name"));
    if (i < b->cand.n && sp_streq(b->cand.e[i].name, nt_str(nt, id, "name"))) {
      BcaAlias *a = &b->alias[b->cand.e[i].v];
      a->cls = bca_value_class(b, nt_ref(nt, id, "value"));
      a->holder = b->npath ? b->path[b->npath - 1] : "";
    }
  }
  if (k != NK_CallNode) return;
  /* (K.method(:m) is a run-time lookup on a class value, and refused at compile time on the class written; a module
     mixed into the class stays refused, since a question the program asks ahead of it would be given its result after) */
  static const char *const as_written[] = { "method", "public_method", "singleton_method", "include", "prepend", "extend", NULL };
  const char *cn = nt_str(nt, id, "name"), *called = bca_called(nt, id);
  const char *rc = bca_alias_of(b, nt_ref(nt, id, "receiver"));
  if (cn && rc && !str_in(cn, as_written) && !(called && str_in(called, as_written)) && bca_takes(b, id, rc, stmt)) {
    bca_retarget(b, nt_ref(nt, id, "receiver"));
    if (nt_ref(nt, id, "block") < 0) nt_pass_flag_set(nt, id, NT_PF_ALIAS_RECV);
  }
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (an == 1 && is_kind_query(cn)) {
    const char *kc = bca_alias_of(b, av[0]);
    if (kc && !strstr(kc, "::")) bca_retarget(b, av[0]);
  }
}
/* Path node id and up, the read of its parent, as in, one of bca_nested's */
void bca_spell_path(NodeTable *nt, int id, int up, const char *in) {
  char outer[64];
  const char *sep = strstr(in, "::");
  snprintf(outer, sizeof outer, "%.*s", (int)(sep - in), in);
  nt_node_set_str(nt, up, "name", outer);
  nt_node_set_ref(nt, id, "parent", up);
  nt_node_set_str(nt, id, "name", sep + 2);
}
/* `P` read as `Enumerator::Product`, whose whole path bca_retarget left as the name */
static void bca_spell_nested(Bca *b) {
  NodeTable *nt = (NodeTable *)b->c->nt;
  for (int i = 0; i < b->nnested; i++) {
    int id = b->nested[i], up = nt_new_node(nt, "ConstantReadNode");
    nt_node_set_type(nt, id, "ConstantPathNode");
    bca_spell_path(nt, id, up, bca_nested(nt_str(nt, id, "name")));
  }
  free(b->nested);
}

int desugar_builtin_class_alias_reads(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    int v = nt_ref(nt, w, "value");
    if (v >= 0 && nt_is_const_ref_kind(nt_kind(nt, v))) n++;
  }
  if (!n) return 0;
  Bca b = { .c = c, .stmt = -1, .def_body = -1 };
  b.alias = sp_xcalloc((size_t)n, sizeof *b.alias);
  int hidden = 0;
  char *at_top = sp_xcalloc((size_t)nt->count, 1);
  for (int r = 0; r < nt_nroots(nt); r++) {
    int st = prog_root_stmts(c, r), tn = 0;
    const int *tops = st >= 0 ? nt_arr(nt, st, "body", &tn) : NULL;
    for (int i = 0; i < tn; i++) at_top[tops[i]] = 1;
  }
  for (int id = 0; id < nt->count && !hidden; id++) {
    const char *nm = bca_binds(nt, id);
    if (nm) ani_add(&b.bound, nm, id);
    if (nm && !at_top[id]) ani_add(&b.inner, nm, id);
    if (nt_kind(nt, id) != NK_CallNode) continue;
    hidden = bca_hides_binding(nt, id);
    const char *cn = bca_called(nt, id);
    if (cn && sp_streq(cn, "private_constant")) b.no_paths = 1;
  }
  free(at_top);
  ani_sort(&b.bound);
  ani_sort(&b.inner);
  n = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    int v = nt_ref(nt, w, "value");
    const char *nm = nt_str(nt, w, "name");
    if (!nm || v < 0 || !nt_is_const_ref_kind(nt_kind(nt, v))) continue;
    int i = ani_first(&b.bound, nm);
    if (i + 1 < b.bound.n && sp_streq(b.bound.e[i + 1].name, nm)) continue;
    if (is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_builtin_exception_name(nm) || bca_scoped_name(nm)) continue;
    ani_add(&b.cand, nm, n++);
  }
  ani_sort(&b.cand);
  if (!hidden && n) bca_walk(&b, nt->root_id, 1);
  bca_spell_nested(&b);
  for (int i = 0; i < b.nkept; i++) free(b.kept[i]);
  free(b.kept); free(b.path); free(b.alias);
  ani_free(&b.bound); ani_free(&b.inner); ani_free(&b.cand);
  return b.changed;
}

/* ---- constants set under a name only the run gives ----
   `mod.const_set(name, v)` with a computed name puts v in a table the run
   time keeps (lib/sp_rtconst.c), which a const_get, const_defined? or
   constants asks beside the static constants. A read the source spells is
   bound at compile time and does not ask it, so the const_set raises where
   such a read could find the name: the reads are noted here as written. */
/* (where the program defines a const_set of its own, only a call on a class or module written as one is taken for
   Module#const_set; the emitter leaves one on another class value raising NotImplementedError) */
int rtconst_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || !is_const_set_name(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  if (c->rtc_own_def && (recv < 0 || !nt_is_const_ref_kind(nt_kind(nt, recv)))) return 0;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  return ac == 2 && !nt_argv_has_splat(nt, av, ac) && nt_argv_kwh(nt, av, ac) < 0 && !an_literal_name(nt, av[0]);
}
/* Is call id one whose name only the run gives, whatever a later pass expands: it stands in a def, in no block of it (a
   loop over literals unrolls), and no class body or top level calls that def (a class macro's call is expanded there)? */
int rtconst_stays(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  if (!rtconst_call(c, id)) return 0;
  int d = par[id];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) {
    NodeKind k = nt_kind(nt, d);
    if (nt_is_block_kind(k) || k == NK_LambdaNode || k == NK_ForNode || k == NK_WhileNode || k == NK_UntilNode) return 0;
    d = par[d];
  }
  const char *dn = d >= 0 ? nt_str(nt, d, "name") : NULL;
  if (!dn) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, u) {
    int used = 0;
    const char *sn = call_sent_name(nt, u, &used);
    if (!sn || !sp_streq(sn, dn)) continue;
    int a = par[u];
    while (a >= 0 && nt_kind(nt, a) != NK_DefNode) a = par[a];
    if (a < 0) return 0;
  }
  return 1;
}
int rtconst_calls(Compiler *c) {
  for (int id = an_calls_named_first(c, "const_set"); id >= 0; id = an_calls_named_next(id))
    if (rtconst_call(c, id)) return 1;
  return 0;
}
static void rtc_read_add(Compiler *c, const char *nm, size_t len, int parent, int body) {
  if (c->n_rtc_reads == c->rtc_cap)
    c->rtc_reads = sp_xrealloc(c->rtc_reads, sizeof *c->rtc_reads * (size_t)(c->rtc_cap = c->rtc_cap ? c->rtc_cap * 2 : 256));
  char *s = sp_xmalloc(len + 1);
  memcpy(s, nm, len);
  s[len] = 0;
  c->rtc_reads[c->n_rtc_reads++] = (struct RtConstRead){ s, parent, body };
}
/* The names a reflective call spells: in a class this does not resolve */
static void rtc_note_naming(Compiler *c, const NodeTable *nt, int id) {
  static const char *const NAMING[] = { "const_get", "const_defined?", "const_source_location", "remove_const",
                                        "private_constant", "public_constant", "deprecate_constant", "autoload?" };
  if (nt_kind(nt, id) != NK_CallNode) return;
  int used = 0, ac = 0, names = 0;
  const char *sn = call_sent_name(nt, id, &used);
  for (size_t i = 0; sn && i < sizeof NAMING / sizeof *NAMING && !names; i++) names = sp_streq(sn, NAMING[i]);
  const int *av = names ? nt_call_args(nt, id, &ac) : NULL;
  for (int i = used; i < ac; i++) {
    const char *s = an_literal_name(nt, av[i]);
    while (s && *s) {
      const char *e = strstr(s, "::");
      size_t n = e ? (size_t)(e - s) : strlen(s);
      if (n) rtc_read_add(c, s, n, -3, -1);
      s = e ? e + 2 : NULL;
    }
  }
}
/* Does a `class << x` body, inside any class or module body, hold node id? */
static int rtc_in_sclass(const NodeTable *nt, const int *par, int id) {
  for (int k = id, a = par[id]; a >= 0; k = a, a = par[a]) {
    NodeKind ak = nt_kind(nt, a);
    if (ak == NK_SingletonClassNode && nt_ref(nt, a, "body") == k) return 1;
    if (nt_is_class_or_mod_kind(ak) && nt_ref(nt, a, "body") == k) return 0;
  }
  return 0;
}
void rtconst_note_text(Compiler *c, const NodeTable *text) {
  if (!c->rtc_up) return;
  for (int id = 0; id < text->count; id++) {
    const char *nm = nt_is_const_ref_kind(nt_kind(text, id)) ? nt_str(text, id, "name") : NULL;
    if (nm) rtc_read_add(c, nm, strlen(nm), -3, -1);
    rtc_note_naming(c, text, id);
  }
}
/* The class or module header whose body holds node id, or -1 (a header's own path is outside it) */
static int rtc_body_of(const NodeTable *nt, const int *par, int id) {
  for (int k = id, a = par[id]; a >= 0; k = a, a = par[a])
    if (nt_is_class_or_mod_kind(nt_kind(nt, a)) && nt_ref(nt, a, "body") == k) return a;
  return -1;
}
void rtconst_note_reads(Compiler *c) {
  const NodeTable *nt = c->nt;
  /* (a computed name sent, too: `send(:const_set, n, v)`) */
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int used = 0, ac = 0;
    if (any || !is_const_set_name(call_sent_name(nt, id, &used))) continue;
    const int *av = nt_call_args(nt, id, &ac);
    any = ac > used && !an_literal_name(nt, av[used]);
  }
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (is_const_set_name(nt_str(nt, d, "name"))) c->rtc_own_def = 1;
  if (!any) return;
  const int *par = nt_parents_pin(nt);
  c->rtc_nup = nt->count;
  c->rtc_up = sp_xmalloc(sizeof *c->rtc_up * (size_t)(nt->count + 1));
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    c->rtc_up[id] = nt_is_class_or_mod_kind(k) ? rtc_body_of(nt, par, id) : -1;
    if (nt_is_const_ref_kind(k)) {
      /* (a header's own name is its write) */
      if (par[id] >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, par[id])) && nt_ref(nt, par[id], "constant_path") == id) continue;
      const char *nm = nt_str(nt, id, "name");
      if (!nm) continue;
      int path = k == NK_ConstantPathNode;
      rtc_read_add(c, nm, strlen(nm), path ? nt_ref(nt, id, "parent") : rtc_in_sclass(nt, par, id) ? -4 : -2,
                   path ? -1 : rtc_body_of(nt, par, id));
    }
    else rtc_note_naming(c, nt, id);
  }
}
