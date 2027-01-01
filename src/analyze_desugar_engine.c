/* analyze_desugar_engine.c -- compile-time engine, platform, constant-pick,
   and visibility-section branch folding, split out of analyze_desugar.c. */
#include "analyze_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "pre_const.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

static const char *engine_sym_or_str(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  return k == NK_SymbolNode ? nt_str(nt, id, "value")
       : k == NK_StringNode ? nt_str(nt, id, "content") : NULL;
}

/* Unwrap a single-statement ParenthesesNode to its inner expression, or -1
   when empty or multi-statement. Sets *is_empty = 1 when `()` is empty. */
static int engine_paren_inner(const NodeTable *nt, int id, int *is_empty) {
  int body = nt_ref(nt, id, "body"), bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode
                  ? nt_arr(nt, body, "body", &bn) : NULL;
  if (is_empty) *is_empty = (bn == 0);
  return bn == 1 ? bb[0] : -1;
}

/* Evaluate a scalar AST literal (true/false/nil/non-bignum Integer/String,
   and optionally Symbol). When `check_nul` is set, reject Strings/Symbols
   with embedded NUL bytes. */
static int engine_eval_scalar_lit(const NodeTable *nt, int id, int allow_sym, int check_nul, Mv *out) {
  NodeKind k = nt_kind(nt, id);
  switch (k) {
    case NK_TrueNode:  *out = (Mv){ .k = MV_TRUE }; return 1;
    case NK_FalseNode: *out = (Mv){ .k = MV_FALSE }; return 1;
    case NK_NilNode:   *out = mv_nil(); return 1;
    case NK_IntegerNode:
      if (nt_str(nt, id, "bigval")) return 0;
      *out = (Mv){ .k = MV_INT, .i = nt_int(nt, id, "value", 0) };
      return 1;
    case NK_StringNode:
    case NK_SymbolNode: {
      if (k == NK_SymbolNode && !allow_sym) return 0;
      const char *key = k == NK_SymbolNode ? "value" : "content";
      const char *s = nt_str(nt, id, key);
      if (!s) return 0;
      size_t slen = strlen(s);
      if (check_nul && nt_str_len(nt, id, key) != slen) return 0;
      *out = (Mv){ .k = k == NK_SymbolNode ? MV_SYM : MV_STR, .s = (char *)s, .slen = slen };
      return 1;
    }
    default: return 0;
  }
}

/* Evaluate a comparison operator (`==`, `!=`, `<`, `<=`, `>`, `>=`) given a
   3-way `cmp` result. When `allow_ord` is 0, only `==`/`!=` match. Returns
   1/0 for a recognized operator, or -1 otherwise. */
static int engine_eval_cmp_op(const char *op, int cmp, int allow_ord) {
  if (sp_streq(op, "==")) return cmp == 0;
  if (sp_streq(op, "!=")) return cmp != 0;
  if (!allow_ord) return -1;
  if (sp_streq(op, "<"))  return cmp < 0;
  if (sp_streq(op, "<=")) return cmp <= 0;
  if (sp_streq(op, ">"))  return cmp > 0;
  if (sp_streq(op, ">=")) return cmp >= 0;
  return -1;
}

static void engine_blank(NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return;
  int nr = nt_num_refs(nt, id);
  for (int j = 0; j < nr; j++) engine_blank(nt, nt_ref_at(nt, id, j));
  int na = nt_num_arrs(nt, id);
  for (int j = 0; j < na; j++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, j, &n);
    int *copy = n > 0 ? (int *)sp_xmalloc(sizeof(int) * (size_t)n) : NULL;
    if (copy) memcpy(copy, ids, sizeof(int) * (size_t)n);
    for (int k = 0; k < n; k++) engine_blank(nt, copy[k]);
    free(copy);
  }
  nt_node_reset(nt, id, "NilNode");
}

int engine_const(const NodeTable *nt, int id, const char *name) {
  const char *nm = nt_kind(nt, id) == NK_ConstantReadNode ? nt_str(nt, id, "name") : NULL;
  return nm && sp_streq(nm, name);
}

static const char *engine_operand(NodeTable *nt, int id, int eng, int ver, int *con, int *gem) {
  if (nt_kind(nt, id) == NK_StringNode) return nt_str(nt, id, "content");
  if (engine_const(nt, id, "RUBY_ENGINE")) { *con = 1; return eng ? "spinel" : NULL; }
  if (engine_const(nt, id, "RUBY_VERSION")) { *con = 1; return ver ? SP_RUBY_VERSION : NULL; }
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int recv = nt_ref(nt, id, "receiver"), args = nt_ref(nt, id, "arguments");
  int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  if (!nm || nt_ref(nt, id, "block") >= 0) return NULL;
  *gem = 1;
  const char *vn = nt_kind(nt, recv) == NK_ConstantPathNode ? nt_str(nt, recv, "name") : NULL;
  if (!sp_streq(nm, "new") || ac != 1 || !vn || !sp_streq(vn, "Version") || !engine_const(nt, nt_ref(nt, recv, "parent"), "Gem")) return NULL;
  int g = 0;
  const char *v = engine_operand(nt, av[0], 0, ver, con, &g);
  return g ? NULL : v;
}

static int engine_numeric(const char *s) {
  size_t n = strlen(s);
  for (const char *p = s; *p; p++) if (strspn(p, "0123456789") > 18) return 0;
  return n && strspn(s, "0123456789.") == n && s[0] != '.' && s[n - 1] != '.' && !strstr(s, "..");
}

static int engine_version_cmp(const char *a, const char *b) {
  while (*a || *b) {
    char *ea, *eb;
    long long x = strtoll(a, &ea, 10), y = strtoll(b, &eb, 10);
    if (x != y) return x < y ? -1 : 1;
    a = *ea ? ea + 1 : ea;
    b = *eb ? eb + 1 : eb;
  }
  return 0;
}

static const char *engine_written(NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (nt_is_class_or_mod_kind(k)) return class_def_name(nt, id);
  if (k != NK_ConstantWriteNode && k != NK_ConstantOrWriteNode && k != NK_ConstantAndWriteNode &&
      k != NK_ConstantOperatorWriteNode && k != NK_ConstantTargetNode && k != NK_ConstantPathWriteNode &&
      k != NK_ConstantPathOrWriteNode && k != NK_ConstantPathAndWriteNode &&
      k != NK_ConstantPathOperatorWriteNode && k != NK_ConstantPathTargetNode) return NULL;
  int t = nt_ref(nt, id, "target");
  return t >= 0 ? nt_str(nt, t, "name") : nt_str(nt, id, "name");
}

/* Is `id` inside the body of a class, module or singleton class (other than
   the one it is)? Such a node's constant lookups and writes start from that
   namespace, not Object. */
int engine_lexically_nested(NodeTable *nt, int id) {
  /* (by the parent map where every node on id's way up is one node's alone: a body around id is the body that
     way enters a header by, as mo_def_is_toplevel reads it) */
  const int *par = nt_parents(nt);
  int tree = par != NULL && id >= 0;
  for (int q = id; tree && q >= 0; q = par[q]) if (q >= nt->par_cap || nt->par_nref[q] > 1) tree = 0;
  if (tree) {
    for (int prev = id, n = par[id]; n >= 0; prev = n, n = par[n])
      if ((class_def_opens_cref(nt, n) || nt_kind(nt, n) == NK_SingletonClassNode) && prev == class_def_body(nt, n)) return 1;
    return 0;
  }
  for (int n = 0; n < nt->count; n++) {
    if (n == id || (!class_def_opens_cref(nt, n) && nt_kind(nt, n) != NK_SingletonClassNode)) continue;
    if (nt_subtree_contains(nt, class_def_body(nt, n), id)) return 1;
  }
  return 0;
}

/* Does class definition def open the builtin class itself: `Range` at the
   top level, in a body of Object (`class Object; class Range`), or as
   `::Range` / `Object::Range`? A class of that name inside a module
   (`module Geo; class Range`, `class Geo::Range`) is another class. Every
   class or module body around def must be Object's at the top level.
   The answers are kept per node until the table changes, since the fold
   asks once per Object method and class definition. */
int mo_def_is_toplevel(NodeTable *nt, int def) {
  static const NodeTable *cnt; static int cver = -1, ccount = -1; static signed char *memo; static int mcap;
  if (cnt != nt || cver != (int)nt->version || ccount != nt->count) {
    if (mcap < nt->count) {
      memo = sp_xrealloc(memo, (size_t)nt->count); mcap = nt->count;
    }
    memset(memo, -1, (size_t)nt->count);
    cnt = nt; cver = (int)nt->version; ccount = nt->count;
  }
  if (def < 0 || def >= nt->count) return 0;
  if (memo[def] >= 0) return memo[def];
  int ans = 0, cp = class_def_path(nt, def);
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NONE;
  if (k == NK_ConstantPathNode) ans = engine_parent_is_object(nt, cp);
  else if (k == NK_ConstantReadNode) {
    ans = 1;
    /* (the bodies around def are its ancestors' in the parent map, where every node on the way up is one node's
       alone: a body around def is the body its path up enters a header by) */
    const int *par = nt_parents(nt);
    int tree = par != NULL;
    for (int q = def; tree && q >= 0; q = par[q]) if (q >= nt->par_cap || nt->par_nref[q] > 1) tree = 0;
    for (int prev = def, n = tree ? par[def] : -1; ans && n >= 0; prev = n, n = par[n]) {
      if (!class_def_opens_cref(nt, n) && nt_kind(nt, n) != NK_SingletonClassNode) continue;
      if (prev != class_def_body(nt, n)) continue;
      const char *hn = nt_kind(nt, n) == NK_ClassNode ? class_def_name(nt, n) : NULL;
      if (!hn || !sp_streq(hn, "Object") || !mo_def_is_toplevel(nt, n)) ans = 0;
    }
    for (int n = 0; !tree && ans && n < nt->count; n++) {
      if (n == def || (!class_def_opens_cref(nt, n) && nt_kind(nt, n) != NK_SingletonClassNode)) continue;
      if (!nt_subtree_contains(nt, class_def_body(nt, n), def)) continue;
      const char *hn = nt_kind(nt, n) == NK_ClassNode ? class_def_name(nt, n) : NULL;
      if (!hn || !sp_streq(hn, "Object") || !mo_def_is_toplevel(nt, n)) ans = 0;
    }
  }
  memo[def] = (signed char)ans;
  return ans;
}

/* The namespace a constant path's parent names is Object itself (`::X`,
   `Object::X`, `::Object::X`), or anything else. */
int engine_parent_is_object(NodeTable *nt, int path) {
  int par = nt_ref(nt, path, "parent");
  if (par < 0) return 1;
  NodeKind pk = nt_kind(nt, par);
  if (pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") >= 0) return 0;
  return (nt_is_const_ref_kind(pk)) && nt_name_is(nt, par, SYM_OBJECT);
}

/* The innermost class, module or singleton class body `id` is in, or -1. */
static int engine_frame_body(NodeTable *nt, int n) {
  return nt_kind(nt, n) == NK_SingletonClassNode ? nt_ref(nt, n, "body")
         : class_def_opens_frame(nt, n) ? class_def_body(nt, n) : -1;
}
static int engine_inner_body(NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return -1;
  const int *par = nt_parents(nt);
  for (int p = par[id]; p >= 0; p = par[p]) {
    int nb = engine_frame_body(nt, p);
    if (nb >= 0 && nt_within(par, id, nb)) return p;
  }
  return -1;
}

/* Per-pass index built lazily for desugar_engine_branches's engine_absent
   loop so guards do O(log N + depth) lookups instead of rescanning the full
   node table per guard. The loop only blanks predicates (never appends nodes),
   so every indexed id is re-checked for its current NodeKind when read. */
typedef struct {
  int built;
  ANameIndex written;       /* engine_written(nt, id) -> id */
  ANameIndex written_leaf;  /* leaf after last "::" of engine_written -> id */
  ANameIndex mix_calls;     /* module leaf in include/prepend/extend -> call id */
  ANameIndex class_defs;    /* class_def_key(c, id) -> id (class_def_opens_frame) */
  ANameIndex defs;          /* method name defined by Def/Alias/attr/define_method/sce -> id */
  ANameIndex attr_writers;  /* attr_writer/attr_accessor base name -> id */
  int *const_set_calls;
  int n_const_set, cap_const_set;
  int *opaque_mix_calls;    /* include/prepend/extend with non-const or aliased arg */
  int n_opaque_mix, cap_opaque_mix;
  ANameIndex const_set_names;
  int has_dyn_const_set;
  int has_remove_const;
  int object_mixes_in;      /* 0 unasked, 1 no, 2 yes */
} EngineAbsIx;

static void engine_abs_ix_free(EngineAbsIx *ix) {
  ani_free(&ix->written);
  ani_free(&ix->written_leaf);
  ani_free(&ix->mix_calls);
  ani_free(&ix->class_defs);
  ani_free(&ix->defs);
  ani_free(&ix->attr_writers);
  ani_free(&ix->const_set_names);
  free(ix->const_set_calls);
  free(ix->opaque_mix_calls);
  memset(ix, 0, sizeof *ix);
}

static int engine_const_may_alias(NodeTable *nt, const char *name, const EngineAbsIx *ix) {
  if (!name || ix->has_dyn_const_set) return 1;
  int ci = ani_first(&ix->const_set_names, name);
  if (ci < ix->const_set_names.n && sp_streq(ix->const_set_names.e[ci].name, name)) return 1;
  for (int wi = ani_first(&ix->written_leaf, name);
       wi < ix->written_leaf.n && sp_streq(ix->written_leaf.e[wi].name, name); wi++) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, ix->written_leaf.e[wi].v))) return 1;
  }
  return 0;
}

static void engine_abs_ix_add_opaque_mix(EngineAbsIx *ix, int id) {
  if (ix->n_opaque_mix > 0 && ix->opaque_mix_calls[ix->n_opaque_mix - 1] == id) return;
  SP_VEC_ENSURE(ix->opaque_mix_calls, ix->cap_opaque_mix, ix->n_opaque_mix + 1, 16);
  ix->opaque_mix_calls[ix->n_opaque_mix++] = id;
}

static void engine_abs_ix_ensure(Compiler *c, EngineAbsIx *ix) {
  if (ix->built) return;
  ix->built = 1;
  NodeTable *nt = (NodeTable *)c->nt;
  int nk = 0;
  const NodeKind *ck = elab_const_write_kinds(&nk);
  for (int k = 0; k < nk; k++) {
    NT_FOREACH_KIND(nt, ck[k], id) {
      const char *wn = engine_written(nt, id);
      if (!wn) continue;
      ani_add(&ix->written, wn, id);
      const char *l = strrchr(wn, ':');
      ani_add(&ix->written_leaf, l ? l + 1 : wn, id);
    }
  }
  int ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) {
    NT_FOREACH_KIND(nt, dk[dh], id) {
      if (!class_def_opens_frame(nt, id)) continue;
      const char *key = class_def_key(c, id);
      if (key) ani_add(&ix->class_defs, key, id);
    }
  }
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    if (nt_ref(nt, id, "receiver") >= 0) continue;
    const char *nm = nt_str(nt, id, "name");
    if (nm) ani_add(&ix->defs, nm, id);
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
    int nn = nt_ref(nt, id, "new_name");
    if (nn >= 0 && nt_kind(nt, nn) == NK_SymbolNode) {
      const char *nm = nt_str(nt, nn, "value");
      if (nm) ani_add(&ix->defs, nm, id);
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *cn = nt_str(nt, id, "name");
    int via = 0;
    const char *sn = call_sent_name(nt, id, &via);
    if (is_mixin_call(sn)) {
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      for (int a = via; a < ac; a++) {
        const char *mn = nt_is_const_ref_kind(nt_kind(nt, av[a])) ? nt_str(nt, av[a], "name") : NULL;
        if (mn) ani_add(&ix->mix_calls, mn, id);
        else engine_abs_ix_add_opaque_mix(ix, id);
      }
    }
    if (cn && (is_attr_name(cn) || is_define_method_name(cn) || is_alias_method_name(cn))) {
      int w = is_attr_writer_family(cn), r = !sp_streq(cn, "attr_writer");
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      for (int a = 0; a < ac; a++) {
        const char *v = engine_sym_or_str(nt, av[a]);
        if (!v) continue;
        if (r) ani_add(&ix->defs, v, id);
        if (w) ani_add(&ix->attr_writers, v, id);
      }
    }
    if (sn && is_remove_const_name(sn)) ix->has_remove_const = 1;
    if (sn && is_const_set_name(sn)) {
      SP_VEC_ENSURE(ix->const_set_calls, ix->cap_const_set, ix->n_const_set + 1, 16);
      ix->const_set_calls[ix->n_const_set++] = id;
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      const char *csn = ac > via ? vis_arg_name(nt, av[via]) : NULL;
      if (csn) ani_add(&ix->const_set_names, csn, id);
      else ix->has_dyn_const_set = 1;
    }
  }
  for (int i = 0; i < g_sce_npend; i++)
    if (g_sce_pend[i].name) ani_add(&ix->defs, g_sce_pend[i].name, g_sce_pend[i].stmt);
  ani_sort(&ix->written);
  ani_sort(&ix->written_leaf);
  ani_sort(&ix->mix_calls);
  ani_sort(&ix->const_set_names);
  /* A mixin call passing a constant that is written by a value assignment
     (`M = Outer::Inner; Target.include(M)`) or `const_set` may alias any
     module; record it as opaque so `engine_def_mixed_in_only` stays sound.
     `mix_calls` is sorted by name, so classify each distinct name once. */
  for (int i = 0; i < ix->mix_calls.n; ) {
    const char *mn = ix->mix_calls.e[i].name;
    int j = i + 1;
    while (j < ix->mix_calls.n && sp_streq(ix->mix_calls.e[j].name, mn)) j++;
    if (engine_const_may_alias(nt, mn, ix))
      for (int k = i; k < j; k++) engine_abs_ix_add_opaque_mix(ix, ix->mix_calls.e[k].v);
    i = j;
  }
  for (int i = 0; i < ix->class_defs.n; i++) ix->class_defs.e[i].ord = ix->class_defs.e[i].v;
  ani_sort(&ix->class_defs);
  ani_sort(&ix->defs);
  ani_sort(&ix->attr_writers);
}

/* Is `name` Object, Kernel or BasicObject, whose constants Object's lookup
   reaches, or a name the program also assigns as a value (`K = Kernel`)? */
static int engine_maybe_object_chain(NodeTable *nt, const char *name, const EngineAbsIx *ix) {
  if (!name || is_object_root(name)) return 1;
  if (ix && ix->built) {
    for (int i = ani_first(&ix->written, name); i < ix->written.n && sp_streq(ix->written.e[i].name, name); i++) {
      int w = ix->written.e[i].v;
      if (nt_is_class_or_mod_kind(nt_kind(nt, w))) continue;
      const char *wn = engine_written(nt, w);
      if (wn && sp_streq(wn, name)) return 1;
    }
    return 0;
  }
  int nk = 0;
  const NodeKind *ck = elab_const_write_kinds(&nk);
  for (int k = 0; k < nk; k++) {
    if (nt_is_class_or_mod_kind(ck[k])) continue;
    NT_FOREACH_KIND(nt, ck[k], w) {
      const char *wn = engine_written(nt, w);
      if (wn && sp_streq(wn, name)) return 1;
    }
  }
  return 0;
}

/* Writer `id` (an engine_written node) provably defines a constant of some
   namespace other than Object: written inside a class/module body that is not
   Object/Kernel/BasicObject (whose constants Object's lookup reaches), or
   through a path qualified by another namespace (`module A::X`, `A::X = 1`). */
static int engine_writer_qualified(NodeTable *nt, int id, const EngineAbsIx *ix) {
  NodeKind k = nt_kind(nt, id);
  int path = nt_is_class_or_mod_kind(k) ? nt_ref(nt, id, "constant_path") :
             k == NK_ConstantPathTargetNode ? id : nt_ref(nt, id, "target");
  if (path >= 0 && (nt_kind(nt, path) == NK_ConstantPathNode || nt_kind(nt, path) == NK_ConstantPathTargetNode))
    return !engine_parent_is_object(nt, path);
  /* the innermost enclosing body that opens a constant scope owns the
     constant (a Class.new block's constants are its cref's) */
  int inner = engine_inner_body(nt, id);
  while (inner >= 0 && nt_kind(nt, inner) != NK_SingletonClassNode && !class_def_opens_cref(nt, inner))
    inner = engine_inner_body(nt, inner);
  if (inner < 0 || nt_kind(nt, inner) == NK_SingletonClassNode) return 0;  /* `class << obj`: whose? */
  /* `K = Kernel; module K` reopens Kernel: a namespace name that is also
     assigned as a value could be Object's chain */
  return !engine_maybe_object_chain(nt, class_def_name(nt, inner), ix);
}

/* Does the program mix a module into Object (a top-level `include M`,
   `Object.include M`, ...)? Then a module's constants are Object's too, and
   the namespace test above is off. Cached per desugar_engine_branches run on
   EngineAbsIx: the pass only blanks nodes, so an answer taken before a fold
   stays conservative. */
static int engine_object_mixes_in_scan(NodeTable *nt, const EngineAbsIx *ix);
static int engine_object_mixes_in(NodeTable *nt, EngineAbsIx *ix) {
  if (!ix) return engine_object_mixes_in_scan(nt, ix);
  if (!ix->object_mixes_in)
    ix->object_mixes_in = engine_object_mixes_in_scan(nt, ix) ? 2 : 1;
  return ix->object_mixes_in == 2;
}
static int engine_object_mixes_in_scan(NodeTable *nt, const EngineAbsIx *ix) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    int mix = is_include_name(nm) || is_prepend_name(nm);
    if (!mix && is_send_family(nm)) {
      const char *s = call_sent_name(nt, id, NULL);
      /* a computed method name could be either */
      mix = !s || is_include_name(s) || is_prepend_name(s);
    }
    if (!mix) continue;
    int r = nt_ref(nt, id, "receiver");
    /* receiverless: top-level self is main, whose include is Object's, and
       in `class Object` / `module Kernel` the body's self is that one */
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      int inner = engine_inner_body(nt, id);
      if (inner < 0) return 1;
      if (nt_kind(nt, inner) != NK_SingletonClassNode &&
          engine_maybe_object_chain(nt, class_def_name(nt, inner), ix)) return 1;
      continue;
    }
    /* a named class or module other than Object's chain keeps it; anything
       computed, or a constant also assigned a value (`O = Object`), could be
       Object */
    const char *rn = nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
    if (engine_maybe_object_chain(nt, rn, ix)) return 1;
  }
  return 0;
}

/* Does `id` sit where it can run more than once -- in a loop, a block, a
   method or a lambda, or a begin whose rescue may `retry`? */
static int engine_may_rerun(NodeTable *nt, int id) {
  if (id < 0 || id >= nt->count) return 0;
  const int *par = nt_parents(nt);
  int nretry = 0;
  nt_nodes_of_kind(nt, NK_RetryNode, &nretry);
  for (int n = id; n >= 0; n = par[n]) {
    NodeKind k = nt_kind(nt, n);
    if (n != id && (k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode ||
                    k == NK_BlockNode || k == NK_DefNode || k == NK_LambdaNode))
      return 1;
    if (k == NK_BeginNode && nretry > 0) {
      NT_FOREACH_KIND(nt, NK_RetryNode, r)
        if (nt_within(par, r, n)) return 1;
    }
  }
  return 0;
}

/* Are `a` and `b` in different arms of one if/unless that runs at most once?
   Then at most one of them runs. A file a program requires under two
   conditions is inlined under each (ffi-yajl's `if FORCE == "ffi" ... else
   begin ... rescue LoadError ... end`), so the copy in the other arm is no
   writer the guard in this one can observe. */
static int engine_exclusive_arms(NodeTable *nt, int a, int b) {
  if (a < 0 || a >= nt->count || b < 0 || b >= nt->count) return 0;
  const int *par = nt_parents(nt);
  for (int n = par[a]; n >= 0; n = par[n]) {
    NodeKind k = nt_kind(nt, n);
    if (!nt_is_cond_kind(k)) continue;
    int th = nt_ref(nt, n, "statements");
    int el = nt_ref(nt, n, k == NK_UnlessNode ? "else_clause" : "subsequent");
    if (th < 0 || el < 0) continue;
    if (!((nt_within(par, a, th) && nt_within(par, b, el)) ||
          (nt_within(par, a, el) && nt_within(par, b, th)))) continue;
    return !engine_may_rerun(nt, n);
  }
  return 0;
}

static int engine_body_class_node(NodeTable *nt, int stmt) {
  if (stmt < 0 || stmt >= nt->count) return -1;
  const int *par = nt_parents(nt);
  int body = par[stmt];
  if (body < 0) return -1;
  for (int p = par[body]; p >= 0; p = par[p]) {
    if (class_def_opens_frame(nt, p) && class_def_body(nt, p) == body) return p;
  }
  return -1;
}

static int me_record_defines(Compiler *c, const char *cls, const char *m, int in, int *is_data, const EngineAbsIx *ix);
static int engine_method_absent(Compiler *c, const char *cls, const char *m, int in, int depth, const EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (builtin_method_known(cls, m)) return 0;
  int bd = me_body_defines(c, cls, m, in, in);
  if (bd) return bd > 0 ? 0 : -1;
  /* a Struct's or Data's members, the defs in its block, and the methods
     Struct or Data gives every instance (each, with ...) */
  int data = 0, rec = me_record_defines(c, cls, m, in, &data, ix);
  /* (a record the fold cannot read leaves the question to the steps below) */
  if (rec > 0) return 0;
  if (data >= 0) {
    int v = core_method_vis(data ? "Data" : "Struct", m, 1, NULL);
    if (v < 0) return -1;
    if (v == 1 || v == 2) return 0;
  }
  /* a builtin the arity facts leave out (Fiber) answers from CRuby's own
     method list: fiber-annotation's `unless Fiber.method_defined?(:annotation)` */
  if (is_builtin_class_name(cls) || is_builtin_module_name(cls)) {
    if (builtin_method_known(cls, NULL)) return 1;
    int v = core_method_vis(cls, m, 1, NULL);
    return v < 0 ? -1 : v == 1 || v == 2 ? 0 : 1;
  }
  if (!me_leaf_defined(nt, cls) || depth > 16) return -1;
  int a = 1;
  for (int idx = ani_first(&ix->class_defs, cls); a > 0 && idx < ix->class_defs.n && sp_streq(ix->class_defs.e[idx].name, cls); idx++) {
    int id = ix->class_defs.e[idx].v;
    const char *nm = class_def_key(c, id);
    if (!class_def_opens_frame(nt, id) || !nm || !sp_streq(nm, cls)) continue;
    int sc = class_def_super(nt, id), bn = 0;
    if (sc >= 0) a = nt_kind(nt, sc) == NK_ConstantReadNode ? engine_method_absent(c, nt_str(nt, sc, "name"), m, in, depth + 1, ix) : -1;
    const int *b = nt_arr(nt, class_def_body(nt, id), "body", &bn);
    for (int i = 0; i < bn && a > 0; i++) {
      const char *n = nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 ? nt_str(nt, b[i], "name") : NULL;
      if (!n || (!sp_streq(n, "include") && !sp_streq(n, "prepend"))) continue;
      int ac = 0; const int *av = nt_call_args(nt, b[i], &ac);
      for (int k = 0; k < ac && a > 0; k++)
        a = nt_kind(nt, av[k]) == NK_ConstantReadNode ? engine_method_absent(c, nt_str(nt, av[k], "name"), m, in, depth + 1, ix) : -1;
    }
  }
  return a;
}

/* Is node `id` inside guard `in` as the program runs it? When `branch_only`
   is set, check only `in`'s guarded branch bodies (`statements`, `subsequent`,
   `else_clause`) and not its predicate. Otherwise check `in`'s whole subtree.
   Also follows files whose every require site stands inside `in` (up to depth
   8): a file loaded from outside `in` or from two arms is inside neither. */
static int engine_inside_impl(const NodeTable *nt, int in, int id, int branch_only, int depth) {
  if (in < 0 || id < 0 || id >= nt->count) return 0;
  const int *par = nt_parents((NodeTable *)nt);
  if (branch_only) {
    int stmts = nt_ref(nt, in, "statements");
    int alt = nt_kind(nt, in) == NK_UnlessNode ? nt_ref(nt, in, "else_clause") : nt_ref(nt, in, "subsequent");
    if ((stmts >= 0 && nt_within(par, id, stmts)) || (alt >= 0 && nt_within(par, id, alt))) return 1;
  } else if (nt_within(par, id, in)) {
    return 1;
  }
  if (nt_nroots(nt) < 2 || depth > 8) return 0;
  int root = id;
  while (par[root] >= 0) root = par[root];
  for (int f = 1; f < nt_nroots(nt); f++) {
    if (nt_root(nt, f) != root) continue;
    int sites = 0;
    NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
      if (nt_int(nt, ld, "target_file", -1) != f) continue;
      sites++;
      if (!engine_inside_impl(nt, in, ld, branch_only, depth + 1)) return 0;
    }
    return sites > 0;
  }
  return 0;
}
static int engine_inside(const NodeTable *nt, int in, int id) {
  return engine_inside_impl(nt, in, id, 0, 0);
}
static int engine_inside_branch(const NodeTable *nt, int cond, int id) {
  return engine_inside_impl(nt, cond, id, 1, 0);
}

/* Does the program define library `h` from source (stdlib_name_from_source),
   as a class or module of that name? */
static int engine_source_lib(NodeTable *nt, const char *h) {
  if (!stdlib_name_from_source(h)) return 0;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++)
    NT_FOREACH_KIND(nt, dk[dh], id) {
      const char *dn = class_def_is_class(nt, id) || class_def_is_module(nt, id) ? class_def_bare_name(nt, id) : NULL;
      if (dn && sp_streq(dn, h)) return 1;
    }
  return 0;
}

/* Is `id` a statement of a file's top level, the entry's or a required
   file's, and one that surely runs (not under a condition, not cut short, in
   the load phase the load graph places)? */
static int engine_surely_top_stmt(Compiler *c, int id) {
  int n = 0;
  const int *par = elab_node_parents(c, &n);
  return id >= 0 && id < n && prog_is_root_stmts(c, par[id]) &&
         elab_point_from(c, id).region == 0 && !elab_point_may(c, id) && !elab_point_partial(c, id);
}

/* Could call `id` remove library `h` or its constant `x`? A remove_const, or
   a send of it (`Object.send(:remove_const, :ERB)`), could when it names `h`
   or `x` or names no literal; a removal of some other constant
   (`Object.send(:remove_const, :Zork)`) leaves them alone. */
static int engine_removes_const(NodeTable *nt, int id, const char *h, const char *x) {
  int ac = 0, via = 0;
  const int *av = call_args(nt, id, &ac);
  const char *nm = call_sent_name(nt, id, &via);
  if (!nm || !is_remove_const_name(nm)) return 0;
  const char *gone = ac > via ? vis_arg_name(nt, av[via]) : NULL;
  return !gone || sp_streq(gone, h) || sp_streq(gone, x);
}

/* Does a top-level class or module h define X directly before the guard?
   A conditional opening, reassignment or removal leaves the guard in place. */
static int engine_namespace_defines(Compiler *c, const char *h, const char *x, int in, const EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  int first = -1;
  if (ix->has_remove_const) {
    NT_FOREACH_KIND(nt, NK_CallNode, id)
      if (engine_removes_const(nt, id, h, x)) return 0;
  }
  for (int w = ani_first(&ix->written, h); w < ix->written.n && sp_streq(ix->written.e[w].name, h); w++) {
    int id = ix->written.e[w].v;
    int cp = nt_is_class_or_mod_kind(nt_kind(nt, id)) ? nt_ref(nt, id, "constant_path") : -1;
    if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode || !engine_surely_top_stmt(c, id)) return 0;
    int bn = 0; const int *b = nt_arr(nt, nt_ref(nt, id, "body"), "body", &bn);
    for (int i = 0; i < bn && first < 0; i++) {
      int bp = nt_is_class_or_mod_kind(nt_kind(nt, b[i])) ? nt_ref(nt, b[i], "constant_path") : -1;
      if (bp >= 0 && nt_kind(nt, bp) == NK_ConstantReadNode && sp_streq(nt_str(nt, bp, "name"), x)) first = id;
    }
  }
  const int *par = nt_parents(nt);
  return first >= 0 && !(in >= 0 && nt_within(par, in, first)) && elab_order(c, first, in) == PROG_BEFORE;
}

/* Is definition `id` owned by a module (distinct from queried receiver `cls`)
   that only `in` mixes in anywhere (the guarded `Fiber.prepend(Fiber::Annotation)`
   of the module defined above it)? Such a method reaches no class unless `in` runs. */
static int engine_def_mixed_in_only(NodeTable *nt, int id, int in, const char *cls, const EngineAbsIx *ix) {
  if (id < 0 || id >= nt->count) return 0;
  /* A receiver-bearing declaration (`Target.attr_reader :m`, `def Target.m`)
     inside a module body defines on its receiver rather than the enclosing
     module; only receiverless declarations (or explicit `self` calls directly
     in the module body) are owned by the module. */
  NodeKind ik = nt_kind(nt, id);
  if (ik == NK_CallNode || ik == NK_DefNode) {
    int recv = nt_ref(nt, id, "receiver");
    if (recv >= 0 && !(ik == NK_CallNode && nt_kind(nt, recv) == NK_SelfNode)) return 0;
  }
  /* Stop at the innermost enclosing class/module/singleton frame that owns `id`:
     a def inside `module Mix; class ::Object; def m; end; end` is owned by
     Object, not Mix. A block, method, or lambda strictly below the frame (e.g.
     class_eval or a helper def) may bind another receiver, so leave it
     unexempted too. */
  int md = engine_inner_body(nt, id);
  if (md < 0 || !class_def_is_module(nt, md)) return 0;
  int md_body = engine_frame_body(nt, md);
  const int *par = nt_parents(nt);
  for (int p = par[id]; p >= 0 && p != md && p != md_body; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BlockNode || pk == NK_DefNode || pk == NK_LambdaNode) return 0;
  }
  const char *leaf = class_def_name(nt, md);
  if (!leaf) return 0;
  /* A query on the defining module itself (or a constant that may alias it)
     already owns the method without any mixin. */
  if (!cls || sp_streq(cls, leaf) || engine_const_may_alias(nt, cls, ix)) return 0;
  for (int i = 0; i < ix->n_opaque_mix; i++) {
    int k = ix->opaque_mix_calls[i];
    const char *cn = nt_kind(nt, k) == NK_CallNode ? call_sent_name(nt, k, NULL) : NULL;
    if (!is_mixin_call(cn)) continue;
    if (!engine_inside_branch(nt, in, k)) return 0;
  }
  int inside = 0;
  for (int i = ani_first(&ix->mix_calls, leaf); i < ix->mix_calls.n && sp_streq(ix->mix_calls.e[i].name, leaf); i++) {
    int k = ix->mix_calls.e[i].v;
    const char *cn = nt_kind(nt, k) == NK_CallNode ? call_sent_name(nt, k, NULL) : NULL;
    if (!is_mixin_call(cn)) continue;
    if (!engine_inside_branch(nt, in, k)) return 0;
    inside = 1;
  }
  return inside;
}

/* Is a constant named `leaf` written nowhere in the program: no constant
   write, class or module of that name (as the leaf of any path), no
   const_set of it or of a name only the run time knows, no autoload of it? */
static int engine_leaf_unwritten(NodeTable *nt, const char *leaf, const EngineAbsIx *ix) {
  for (int i = ani_first(&ix->written_leaf, leaf); i < ix->written_leaf.n && sp_streq(ix->written_leaf.e[i].name, leaf); i++) {
    int id = ix->written_leaf.e[i].v;
    const char *wn = engine_written(nt, id);
    if (!wn) continue;
    const char *l = strrchr(wn, ':');
    if (sp_streq(l ? l + 1 : wn, leaf)) return 0;
  }
  for (int i = 0; i < ix->n_const_set; i++) {
    int id = ix->const_set_calls[i];
    if (nt_kind(nt, id) != NK_CallNode) continue;
    int ac = 0, via = 0;
    const int *av = call_args(nt, id, &ac);
    const char *nm = call_sent_name(nt, id, &via);   /* (a send of a run-time name: not taken for one, as engine_removes_const) */
    if (!nm || !is_const_set_name(nm)) continue;
    const char *set = ac > via ? vis_arg_name(nt, av[via]) : NULL;
    if (!set || sp_streq(set, leaf)) return 0;
  }
  return 1;
}
/* Is every writer of `x` a module, or a class with no superclass, whose
   body mixes nothing in? Such an x reaches no constant but its own and the
   program's: a constant written nowhere (engine_leaf_unwritten) is not in
   it. One with a superclass or a mixin could reach a constant of the
   runtime's (`class A < File`, A::SEPARATOR). */
static int engine_root_plain(NodeTable *nt, const char *x, const EngineAbsIx *ix) {
  int any = 0;
  for (int idx = ani_first(&ix->written, x); idx < ix->written.n && sp_streq(ix->written.e[idx].name, x); idx++) {
    int id = ix->written.e[idx].v;
    const char *wn = engine_written(nt, id);
    if (!wn || !sp_streq(wn, x)) continue;
    NodeKind k = nt_kind(nt, id);
    if (k != NK_ModuleNode && (k != NK_ClassNode || nt_ref(nt, id, "superclass") >= 0)) return 0;
    int body = nt_ref(nt, id, "body"), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      const char *nm = nt_kind(nt, bb[i]) == NK_CallNode ? nt_str(nt, bb[i], "name") : NULL;
      if (is_mixin_call(nm)) return 0;
    }
    any = 1;
  }
  return any;
}

/* `C = Struct.new(:a, ...)` / `Data.define(...)`: does a record write of
   leaf `cls` give it m as its own method, a member's reader (a Struct
   member's writer too) or a def in its block? 1 yes, 0 no, -1 not known (a
   member not written as a literal). The skip region `in` is not asked. */
/* a statement list that can change method m's visibility or remove it,
   which the record fold does not follow: a visibility word or a removal
   that names m (`private :m`, `private def m`, undef_method :m), or a
   name it cannot read; a bare section word (`private`) ahead of a
   statement that defines m. A member's reader comes from the record's
   call, ahead of the block, so a section in the block leaves it public. */
static int me_vis_arg_names(const NodeTable *nt, int a, const char *m) {
  const char *v = nt_kind(nt, a) == NK_DefNode ? nt_str(nt, a, "name") : engine_sym_or_str(nt, a);
  return !v || sp_streq(v, m);
}
/* a statement after a section word whose own definitions the scan reads
   in full: a def, an alias, an attr or alias_method call of literal names,
   or another visibility word (read below). Anything else (an `if`, a
   `begin`, a `send(:define_method, ...)`) may define the name. */
static int me_stmt_plain(const NodeTable *nt, int s) {
  NodeKind sk = nt_kind(nt, s);
  if (sk == NK_DefNode) return nt_ref(nt, s, "receiver") < 0;
  if (sk == NK_AliasMethodNode) return nt_kind(nt, nt_ref(nt, s, "new_name")) == NK_SymbolNode;
  const char *cn = sk == NK_CallNode && nt_ref(nt, s, "receiver") < 0 && nt_ref(nt, s, "block") < 0 ? nt_str(nt, s, "name") : NULL;
  if (!cn) return 0;
  if (visibility_of_name(cn)) return 1;
  if (!is_attr_decl_reader(cn) && !is_attr_decl_writer(cn) && !sp_streq(cn, "alias_method")) return 0;
  int an = 0; const int *av = nt_call_args(nt, s, &an);
  for (int a = 0; a < an; a++)
    if (nt_kind(nt, av[a]) != NK_SymbolNode && nt_kind(nt, av[a]) != NK_StringNode) return 0;
  return 1;
}
static int me_stmts_vis(const NodeTable *nt, int body, const char *m) {
  int bn = 0; const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  static const char *const vis[] = { "private", "protected", "public", "module_function", "undef_method", "remove_method", NULL };
  int section = 0;
  for (int i = 0; i < bn; i++) {
    if (nt_kind(nt, bb[i]) == NK_UndefNode) {
      int un = 0; const int *uv = nt_arr(nt, bb[i], "names", &un);
      for (int u = 0; u < un; u++) if (me_vis_arg_names(nt, uv[u], m)) return 1;
      continue;
    }
    if (section && (me_stmt_defines(nt, bb[i], m) || !me_stmt_plain(nt, bb[i]))) return 1;
    const char *cn = nt_kind(nt, bb[i]) == NK_CallNode && nt_ref(nt, bb[i], "receiver") < 0 ? nt_str(nt, bb[i], "name") : NULL;
    int w = 0;
    while (cn && vis[w] && !sp_streq(cn, vis[w])) w++;
    if (!cn || !vis[w]) continue;
    int an = 0; const int *av = nt_call_args(nt, bb[i], &an);
    if (nt_ref(nt, bb[i], "block") >= 0) return 1;
    if (an == 0) { section = 1; continue; }
    for (int a = 0; a < an; a++) if (me_vis_arg_names(nt, av[a], m)) return 1;
  }
  return 0;
}
/* is node id a statement at the top of a file the program loads? */
static int me_top_stmt(const NodeTable *nt, int id) {
  int nr = nt_nroots(nt);
  for (int r = 0; r < nr; r++) {
    int root = nt_root(nt, r), st = root >= 0 ? nt_ref(nt, root, "statements") : -1;
    int bn = 0; const int *bb = st >= 0 ? nt_arr(nt, st, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) if (bb[i] == id) return 1;
  }
  return 0;
}
static int me_record_defines(Compiler *c, const char *cls, const char *m, int in, int *is_data, const EngineAbsIx *ix) {
  const NodeTable *nt = c->nt;
  const int *par = nt_parents((NodeTable *)nt);
  int found = 0, unknown = 0, rec = 0, data = -1;
  for (int idx = ani_first(&ix->written, cls); idx < ix->written.n && sp_streq(ix->written.e[idx].name, cls); idx++) {
    int id = ix->written.e[idx].v;
    if (nt_kind(nt, id) != NK_ConstantWriteNode || (in >= 0 && nt_within(par, id, in))) continue;
    const char *nm = nt_str(nt, id, "name");
    int call = nm && sp_streq(nm, cls) ? class_def_record(nt, id) : -1;
    if (call < 0) continue;
    /* (the fold names a class by its last segment: a record written in a
       class body or a branch, `module M; S = Struct.new(:a); end`, can be
       another S; a second write makes another class) */
    if (rec++ || !me_top_stmt(nt, id) || me_stmts_vis(nt, class_def_body(nt, id), m)) unknown = 1;
    data = class_def_record_is_data(nt, call);
    int an = 0; const int *av = nt_call_args(nt, call, &an);
    for (int a = 0; a < an; a++) {
      NodeKind ak = nt_kind(nt, av[a]);
      /* (keyword_init: and the like) */
      if (ak == NK_KeywordHashNode) continue;
      /* `Struct.new(*MEMS)`: the names the splat's list resolves to, as
         register_struct_members reads them (a list it cannot read is
         refused there) */
      if (ak == NK_SplatNode) {
        const char *syms[128];
        int se = nt_ref(nt, av[a], "expression");
        int sn = se >= 0 ? resolve_symbol_list(c, se, syms, 128, 0) : -1;
        if (sn < 0) { unknown = 1; continue; }
        for (int k = 0; k < sn; k++) {
          size_t sl = syms[k] ? strlen(syms[k]) : 0;
          if (syms[k] && (sp_streq(syms[k], m) || (!data && !strncmp(syms[k], m, sl) && sp_streq(m + sl, "="))))
            found = 1;
        }
        continue;
      }
      const char *v = engine_sym_or_str(nt, av[a]);
      if (!v) { unknown = 1; continue; }
      size_t vl = strlen(v);
      if (sp_streq(v, m) || (!data && !strncmp(v, m, vl) && sp_streq(m + vl, "="))) found = 1;
    }
    int body = class_def_body(nt, id);
    int bn = 0; const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++) {
      int rv = nt_ref(nt, bb[i], "receiver");
      if (((rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && me_stmt_defines(nt, bb[i], m)) || sce_pending_stmt_defines(nt, bb[i], m)) found = 1;
    }
  }
  /* (a reopen's `private :mem` or undef_method) */
  for (int idx = ani_first(&ix->class_defs, cls); rec && !unknown && idx < ix->class_defs.n && sp_streq(ix->class_defs.e[idx].name, cls); idx++) {
    int id = ix->class_defs.e[idx].v;
    if (!class_def_is_class(nt, id) || (in >= 0 && nt_within(par, id, in))) continue;
    const char *nm = class_def_key(c, id);
    if (nm && sp_streq(nm, cls) && me_stmts_vis(nt, class_def_body(nt, id), m)) unknown = 1;
  }
  if (is_data) *is_data = rec && !unknown ? data : -1;
  if (!rec) return 0;
  return unknown ? -1 : found;
}
/* `C.method_defined?(:m, false)`: is m absent from the own bodies of class
   `cls` outside guard `in`, its ancestors not asked? 0 present, 1 absent, -1
   not known: a class of the runtime's, whose own methods are not listed per
   class here, or one the program does not define. */
static int engine_method_own_absent(Compiler *c, const char *cls, const char *m, int in, const EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  int bd = me_body_defines(c, cls, m, in, in);
  if (bd) return bd > 0 ? 0 : -1;
  /* (a Struct's or Data's members and the defs in its block are its own) */
  if (me_record_defines(c, cls, m, in, NULL, ix) > 0) return 0;
  if (is_builtin_class_name(cls) || is_builtin_module_name(cls) || builtin_class_id(cls)) return -1;
  return me_leaf_defined(nt, cls) ? 1 : -1;
}

static int engine_any_outside_def(Compiler *c, const ANameIndex *defs, const char *key, const char *cls, const char *m, int in, int *once, const EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  for (int i = ani_first(defs, key); i < defs->n && sp_streq(defs->e[i].name, key); i++) {
    int id = defs->e[i].v;
    if (me_stmt_defines(nt, id, m) && !engine_inside(nt, in, id) && !engine_def_mixed_in_only(nt, id, in, cls, ix) &&
        !me_runs_after(c, id, in, once)) return 1;
  }
  return 0;
}

/* Does an autoload whose path names no file register the name nm? defined? of it answers "constant" once
   registered (guard_autoload_load_errors) */
static int engine_autoload_no_file(const NodeTable *nt, const char *nm) {
  NT_FOREACH_KIND(nt, NK_LoadNode, ld)
    if (nt_int(nt, ld, "autoload", 0) && is_load_how_missing(nt_str(nt, ld, "how")) && nt_str(nt, ld, "au_name") &&
        sp_streq(nt_str(nt, ld, "au_name"), nm)) return 1;
  return 0;
}

/* Resolve a `method_defined?` / `public_method_defined?` predicate inside
   guard `in`: 1 absent, 0 present, -1 unknown. */
static int engine_absent_method_defined(Compiler *c, int e, int in, const char *en, EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  int r = nt_ref(nt, e, "receiver"), ac = 0;
  const int *av = nt_call_args(nt, e, &ac);
  int bcls = r < 0 || nt_kind(nt, r) == NK_SelfNode ? engine_body_class_node(nt, in) : -1;
  const char *cls = bcls >= 0 ? class_def_name(nt, bcls) :
                    r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
  /* the second argument, inherit: true (the default) asks the ancestors
     too, false the class's own bodies alone, as CRuby does */
  int own = ac == 2 && nt_kind(nt, av[1]) == NK_FalseNode;
  int ok = ac == 1 || own || (ac == 2 && nt_kind(nt, av[1]) == NK_TrueNode);
  const char *m = ok ? vis_arg_name(nt, av[0]) : NULL;
  /* Class/module body and top-level *_method_defined? guards are handled by
     desugar_def_unless_method_defined (in execution order for builtins, or
     deferred to elab_fold_md_guard for user classes/modules). Top-level
     Struct.new / Data.define record guards stay on me_record_defines here
     because Struct/Data synthesize member accessors after the scope walk. */
  if (nt_is_cond_kind(nt_kind(nt, in)) && nt_int(nt, in, "defer_md_guard", 0))
    return -1;
  if (m && (md_pred_defined_in_ast(nt, en) ||
            md_has_pending_body_mutator(c, m, en, (LoadPoint){ -1, -1, -1 }, cls)))
    return -1;
  {
    MdGuardInfo md;
    if (parse_md_guard(nt, in, &md) && md.pred_call == e) {
      const int *par = comp_parent_map(c);
      int root = in;
      while (par && root >= 0 && par[root] >= 0 && nt_kind(nt, par[root]) == NK_IfNode &&
             nt_ref(nt, par[root], "subsequent") == root)
        root = par[root];
      int stmts = par && root >= 0 ? par[root] : -1;
      int owner = stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? par[stmts] : -1;
      NodeKind owner_k = owner >= 0 ? nt_kind(nt, owner) : NK_NONE;
      if (nt_is_class_or_mod_kind(owner_k))
        return -1;
      if (owner_k == NK_ProgramNode && md.recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, md.recv))) {
        int rdata = -1;
        if (!cls || !m) return -1;
        engine_abs_ix_ensure(c, ix);
        if ((me_record_defines(c, cls, m, in, &rdata, ix), rdata < 0))
          return -1;
      }
    }
  }
  if (cls && m) engine_abs_ix_ensure(c, ix);
  me_order_skipped = 0;
  int a = !cls || !m ? -1 : own ? engine_method_own_absent(c, cls, m, in, ix) :
          builtin_object_method_known(m) ? 0 : engine_method_absent(c, cls, m, in, 0, ix);
  /* (a def elsewhere could reach the class through a mixin; not asked of the own bodies alone) */
  int once = -1;
  if (a > 0 && !own) {
    if (engine_any_outside_def(c, &ix->defs, m, cls, m, in, &once, ix)) return -1;
    size_t ml = strlen(m);
    if (ml >= 1 && m[ml - 1] == '=') {
      char base_buf[256];
      char *base = ml <= sizeof base_buf ? base_buf : sp_xmalloc(ml);
      memcpy(base, m, ml - 1);
      base[ml - 1] = '\0';
      int hit = engine_any_outside_def(c, &ix->attr_writers, base, cls, m, in, &once, ix);
      if (base != base_buf) free(base);
      if (hit) return -1;
    }
  }
  /* (found only by defs that stand after the guard, where the record cannot tell which runs first: the run's) */
  if (a == 0 && !builtin_object_method_known(m) && !builtin_method_known(cls, m) &&
      me_body_defines_only_after(c, cls, m, in, in)) return -1;
  /* (an answer the point's order gave, an absence before a def that runs later or a def that ran before it, is
     the point's: other readers of the name keep theirs) */
  if (a >= 0 && !me_order_skipped) comp_def_asked_add(c, m);
  return a;
}

/* Socket.const_defined?(:X) / defined?(Socket::X): the constants every
   platform defines are there; the rest only the run time knows. Returns 1
   when matched and writes 0/-1 into *ans. */
static int engine_absent_socket_const(const NodeTable *nt, int e, const char *en, int *ans) {
  int sr = -1; const char *sx = NULL;
  if (en && sp_streq(en, "const_defined?")) {
    int ac = 0; const int *av = nt_call_args(nt, e, &ac);
    sr = nt_ref(nt, e, "receiver");
    if (ac == 1 && nt_kind(nt, av[0]) == NK_SymbolNode) sx = nt_str(nt, av[0], "value");
  }
  else if (nt_kind(nt, e) == NK_DefinedNode && nt_kind(nt, nt_ref(nt, e, "value")) == NK_ConstantPathNode) {
    int val = nt_ref(nt, e, "value");
    sr = nt_ref(nt, val, "parent");
    sx = nt_str(nt, val, "name");
  }
  if (sr >= 0 && nt_kind(nt, sr) == NK_ConstantReadNode && nt_name_is(nt, sr, SYM_SOCKET) &&
      sp_feature_required("socket")) {
    *ans = sock_const_always(sx) ? 0 : -1;
    return 1;
  }
  return 0;
}

/* Match a guarded reopening against a prior declaration, walking from
   the leaf through both qualified names and enclosing module bodies. */
static int engine_opened_before(Compiler *c, int e, int in, const EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  int val = nt_ref(nt, e, "value");
  const char *leaf = nt_str(nt, val, "name");
  if (!leaf || ix->has_remove_const || !engine_surely_top_stmt(c, in)) return 0;
  for (int q = val; nt_kind(nt, q) == NK_ConstantPathNode; ) {
    q = nt_ref(nt, q, "parent");
    if (q < 0) break;
    if (engine_const_may_alias(nt, nt_str(nt, q, "name"), ix)) return 0;
  }
  const int *par = nt_parents(nt);
  const ANameIndex *writes = &ix->written_leaf;
  for (int i = ani_first(writes, leaf); i < writes->n && sp_streq(writes->e[i].name, leaf); i++) {
    int id = writes->e[i].v, cur = id, q = val;
    while (cur >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, cur))) {
      int p = nt_ref(nt, cur, "constant_path");
      while (p >= 0 && q >= 0 && nt_is_const_ref_kind(nt_kind(nt, p)) &&
             nt_is_const_ref_kind(nt_kind(nt, q)) && sp_streq(nt_str(nt, p, "name"), nt_str(nt, q, "name"))) {
        q = nt_kind(nt, q) == NK_ConstantPathNode ? nt_ref(nt, q, "parent") : -1;
        if (q >= 0 && nt_kind(nt, p) == NK_ConstantPathNode && nt_ref(nt, p, "parent") < 0) break;
        p = nt_kind(nt, p) == NK_ConstantPathNode ? nt_ref(nt, p, "parent") : -1;
      }
      if (p >= 0) break;
      if (q < 0) {
        if (engine_surely_top_stmt(c, cur) && elab_order(c, id, in) == PROG_BEFORE) return 1;
        break;
      }
      int body = par[cur];
      cur = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? par[body] : -1;
    }
  }
  return 0;
}

static int engine_absent(Compiler *c, int e, int in, EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *x = NULL;
  const char *en = nt_kind(nt, e) == NK_CallNode && nt_ref(nt, e, "block") < 0 ? nt_str(nt, e, "name") : NULL;
  if (en && (method_defined_vis_mask(en) & 1))
    return engine_absent_method_defined(c, e, in, en, ix);
  /* `L::X.instance_method(:m)` of a module the program defines with that
     method answers an UnboundMethod, which is true; absent, it raises
     NameError rather than answering false, so only presence folds */
  if (en && sp_streq(en, "instance_method")) {
    int r = nt_ref(nt, e, "receiver"), ac = 0;
    const int *av = nt_call_args(nt, e, &ac);
    const char *cls = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    const char *m = ac == 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
    return cls && m && !is_builtin_class_name(cls) && !is_builtin_module_name(cls) &&
           me_body_defines(c, cls, m, in, in) > 0 ? 0 : -1;
  }
  int sock_ans = -1;
  if (engine_absent_socket_const(nt, e, en, &sock_ans)) return sock_ans;
  if (nt_kind(nt, e) == NK_DefinedNode) {
    int v = nt_ref(nt, e, "value"), below = -1;
    while (nt_kind(nt, v) == NK_ConstantPathNode && nt_ref(nt, v, "parent") >= 0) {
      below = v;
      v = nt_ref(nt, v, "parent");
    }
    if (nt_is_const_ref_kind(nt_kind(nt, v))) x = nt_str(nt, v, "name");
    /* under a library the program defines from source (`ERB::Escape`), the
       question is the name the source would define in it */
    if (x && below >= 0 && nt_kind(nt, v) == NK_ConstantReadNode && engine_source_lib(nt, x)) {
      const char *lib = x;
      x = nt_str(nt, below, "name");
      engine_abs_ix_ensure(c, ix);
      if (below == nt_ref(nt, e, "value") && engine_namespace_defines(c, lib, x, in, ix)) return 0;
    }
    /* `unless defined?(::A::B)` around B's only declaration (a reload
       guard: discourse's Discourse::VERSION) is absent there, whatever A
       is: the root alone was asked, and the path folded true off the
       declaration the guard skips (#9884) */
    int val = nt_ref(nt, e, "value");
    const char *leaf = nt_kind(nt, val) == NK_ConstantPathNode ? nt_str(nt, val, "name") : NULL;
    if (leaf && !comp_is_wellknown_const(leaf) && !is_builtin_class_name(leaf) &&
        !is_builtin_module_name(leaf) && !is_builtin_exception_name(leaf)) {
      engine_abs_ix_ensure(c, ix);
      int inside = 0, outside = 0;
      for (int i = ani_first(&ix->written, leaf); !(inside && outside) && i < ix->written.n && sp_streq(ix->written.e[i].name, leaf); i++) {
        int id = ix->written.e[i].v;
        const char *w = engine_written(nt, id);
        if (!w || !sp_streq(w, leaf)) continue;
        if (engine_inside(nt, in, id)) inside = 1;
        else if (!engine_exclusive_arms(nt, in, id)) outside = 1;
      }
      if (inside && !outside) return 1;
      if (inside && below == val && x && sp_streq(x, nt_str(nt, v, "name")) &&
          !engine_const_may_alias(nt, x, ix) && engine_namespace_defines(c, x, leaf, in, ix)) return 0;
    }
  }
  else if (en && sp_streq(en, "const_defined?") && nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, e, "receiver")))) {
    int ac = 0; const int *av = nt_call_args(nt, e, &ac);
    if (ac >= 1) x = engine_sym_or_str(nt, av[0]);
  }
  if (!x || comp_is_wellknown_const(x) || is_builtin_class_name(x) || is_builtin_module_name(x) ||
      is_builtin_exception_name(x)) return -1;
  engine_abs_ix_ensure(c, ix);
  if (nt_kind(nt, e) == NK_DefinedNode && engine_opened_before(c, e, in, ix)) return 0;
  /* A top-level `defined?(X)` looks X up in Object alone, so a same-named
     constant some module or class owns (ffi-yajl's FFI_Yajl::FFI beside the
     `require "ffi" unless defined?(FFI)` guard) is not the one it asks about. */
  int top = nt_kind(nt, e) == NK_DefinedNode && !engine_lexically_nested(nt, e) &&
            !engine_object_mixes_in(nt, ix);
  /* `defined?(A::B)` where nothing in the program writes a B anywhere
     (engine_leaf_unwritten) and A is a plain module or class of the
     program's (engine_root_plain): nil, whatever the load order, since A
     reaches no B of the runtime's. A library spliced for a require defines
     the names it has and not the rest: did_you_mean's package has no
     Correctable, so `if defined?(DidYouMean::Correctable)` around a def
     holds a dead def, not one only the run time decides. */
  if (nt_kind(nt, e) == NK_DefinedNode) {
    int val = nt_ref(nt, e, "value");
    const char *leaf = nt_kind(nt, val) == NK_ConstantPathNode ? nt_str(nt, val, "name") : NULL;
    if (leaf && engine_leaf_unwritten(nt, leaf, ix) && engine_root_plain(nt, x, ix))
      return engine_autoload_no_file(nt, leaf) ? -1 : 1;
  }
  for (int i = ani_first(&ix->written, x); i < ix->written.n && sp_streq(ix->written.e[i].name, x); i++) {
    int id = ix->written.e[i].v;
    const char *wn = engine_written(nt, id);
    if (wn && sp_streq(wn, x) && !engine_inside(nt, in, id) &&
        !(top && engine_writer_qualified(nt, id, ix)) && !engine_exclusive_arms(nt, in, id)) return -1;
  }
  return engine_autoload_no_file(nt, x) ? -1 : 1;
}

static int engine_absent_fold(Compiler *c, int e, int in, EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, e);
  if (nt_is_logical_op_kind(k))
    return engine_absent_fold(c, nt_ref(nt, e, "left"), in, ix) | engine_absent_fold(c, nt_ref(nt, e, "right"), in, ix);
  int neg = k == NK_CallNode && nt_name_is(nt, e, SYM_NOT_OP) &&
            nt_ref(nt, e, "arguments") < 0;
  int q = neg ? nt_ref(nt, e, "receiver") : e, a = engine_absent(c, q, in, ix);
  if (a < 0) return 0;
  engine_blank(nt, q);
  nt_node_reset(nt, e, neg == a ? "TrueNode" : "FalseNode");
  nt_pass_flag_set(nt, e, NT_PF_ENGINE_CHECK);
  return 1;
}

/* Append comma-separated `add` names into node `dst`'s "dead_locals" string.
   register_locals deduplicates via scope_local_intern (O(1) hash), so simple
   concatenation avoids O(N^2) work across many folded branches. */
static void pre_nt_merge_dead_locals(NodeTable *nt, int dst, const char *add) {
  if (!add || !*add || dst < 0) return;
  const char *cur = nt_str(nt, dst, "dead_locals");
  if (!cur || !*cur) { nt_node_set_str(nt, dst, "dead_locals", add); return; }
  size_t clen = strlen(cur), alen = strlen(add);
  char *buf = sp_xmalloc(clen + alen + 2);
  memcpy(buf, cur, clen);
  buf[clen] = ',';
  memcpy(buf + clen + 1, add, alen + 1);
  nt_node_set_str(nt, dst, "dead_locals", buf);
  free(buf);
}

static void pre_nt_append_str(char **buf, size_t *len, size_t *cap, const char *s) {
  if (!s || !*s) return;
  size_t nl = strlen(s);
  size_t need = *len + (*len ? 1 : 0) + nl + 1;
  if (need > *cap) {
    size_t ncap = *cap ? *cap * 2 : 64;
    while (ncap < need) ncap *= 2;
    *buf = sp_xrealloc(*buf, ncap); *cap = ncap;
  }
  if (*len) (*buf)[(*len)++] = ',';
  memcpy(*buf + *len, s, nl);
  *len += nl;
  (*buf)[*len] = '\0';
}

/* Collect depth-0 local variable write names (and already-recorded dead_locals
   from nested folded branches) in dead subtree `id`. */
static void pre_nt_collect_dead_locals_walk(NodeTable *nt, int id, char **buf, size_t *len, size_t *cap, int depth) {
  if (id < 0 || id >= nt->count || depth > 128) return;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_class_mod_def_kind(k) ||
      k == NK_SingletonClassNode || k == NK_BlockNode || k == NK_LambdaNode) return;
  const char *nested_dl = nt_str(nt, id, "dead_locals");
  if (nested_dl && *nested_dl) pre_nt_append_str(buf, len, cap, nested_dl);
  if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
      k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
      k == NK_LocalVariableAndWriteNode) {
    if (nt_int(nt, id, "depth", 0) == 0)
      pre_nt_append_str(buf, len, cap, nt_str(nt, id, "name"));
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) pre_nt_collect_dead_locals_walk(nt, _ch, buf, len, cap, depth + 1); }
}

void pre_nt_record_dead_locals(NodeTable *nt, int cond_id, int dead_id) {
  char *buf = NULL; size_t len = 0, cap = 0;
  pre_nt_collect_dead_locals_walk(nt, dead_id, &buf, &len, &cap, 0);
  if (buf && len) pre_nt_merge_dead_locals(nt, cond_id, buf);
  free(buf);
}

/* Record dead locals in `pred`, blank its ref children, replace it with a
   TrueNode/FalseNode, and mark it settled. */
static void engine_settle_pred(NodeTable *nt, int cond_id, int pred, int truth) {
  pre_nt_record_dead_locals(nt, cond_id, pred);
  int nr = nt_num_refs(nt, pred);
  for (int i = 0; i < nr; i++) engine_blank(nt, nt_ref_at(nt, pred, i));
  nt_node_reset(nt, pred, truth ? "TrueNode" : "FalseNode");
  nt_pass_flag_set(nt, pred, NT_PF_ENGINE_CHECK);
}

/* Record dead locals from and blank the untaken branch of conditional `cond_id`. */
static int engine_prune_dead_branch(NodeTable *nt, int cond_id, NodeKind k, int truth) {
  int runs_statements = (truth != 0) == (k == NK_IfNode);
  const char *dead = runs_statements ? (k == NK_IfNode ? "subsequent" : "else_clause") : "statements";
  int d = nt_ref(nt, cond_id, dead);
  if (d < 0) return 0;
  pre_nt_record_dead_locals(nt, cond_id, d);
  engine_blank(nt, d);
  nt_node_set_ref(nt, cond_id, dead, -1);
  return 1;
}

/* The settled engine checks of one statement list, spliced in O(N) per round:
   each if / unless whose predicate the engine fold decided is replaced by its
   live branch's statements, carrying dead_locals onto `body` and clearing them
   from detached nodes so orphaned nodes never leak into top-level scope 0. */
static int engine_splice_list(NodeTable *nt, int body, int keep_last_value) {
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int changed = 0;
  for (int again = 1, rounds = 0; again && rounds < 16; rounds++) {
    again = 0;
    int n = 0; const int *st = nt_arr(nt, body, "body", &n);
    int cap = 0, out_n = 0, round_chg = 0;
    int *nb = NULL;
    char *dl_buf = NULL; size_t dl_len = 0, dl_cap = 0;
    for (int k = 0; k < n; k++) {
      NodeKind sk = nt_kind(nt, st[k]);
      int pred = nt_is_cond_kind(sk) ? nt_ref(nt, st[k], "predicate") : -1;
      int splice = 0, live = -1;
      if (pred >= 0 && nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0) {
        live = (nt_kind(nt, pred) == NK_TrueNode) == (sk == NK_IfNode)
               ? nt_ref(nt, st[k], "statements")
               : nt_ref(nt, st[k], sk == NK_IfNode ? "subsequent" : "else_clause");
        if (live >= 0 && nt_kind(nt, live) == NK_ElseNode) live = nt_ref(nt, live, "statements");
        if (live >= 0 && nt_kind(nt, live) == NK_IfNode) splice = 2;
        else if ((live < 0 && !(keep_last_value && k == n - 1)) ||
                 (live >= 0 && nt_kind(nt, live) == NK_StatementsNode)) splice = 1;
      }
      if (!splice) {
        if (nb) {
          SP_VEC_ENSURE(nb, cap, out_n + 1, 16);
          nb[out_n++] = st[k];
        }
        continue;
      }
      if (!nb) {
        cap = n > 0 ? n : 1;
        nb = sp_xmalloc(sizeof(int) * (size_t)cap);
        if (k > 0) memcpy(nb, st, sizeof(int) * (size_t)k);
        out_n = k;
      }
      const char *sdl = nt_str(nt, st[k], "dead_locals");
      if (sdl && *sdl) { pre_nt_append_str(&dl_buf, &dl_len, &dl_cap, sdl); nt_node_set_str(nt, st[k], "dead_locals", ""); }
      if (splice == 2) {
        SP_VEC_ENSURE(nb, cap, out_n + 1, 16);
        nb[out_n++] = live;
        again = 1;
        /* (the detached if lets go of the arm it hands on, so the parent
           map names the list it moved to: an `elsif`'s IfNode is held by
           its if alone) */
        nt_node_set_ref(nt, st[k], "subsequent", -1);
      }
      else if (live >= 0) {
        const char *ldl = nt_str(nt, live, "dead_locals");
        if (ldl && *ldl) { pre_nt_append_str(&dl_buf, &dl_len, &dl_cap, ldl); nt_node_set_str(nt, live, "dead_locals", ""); }
        int ln = 0; const int *lb = nt_arr(nt, live, "body", &ln);
        if (ln) {
          SP_VEC_ENSURE(nb, cap, out_n + ln, 16);
          memcpy(nb + out_n, lb, sizeof(int) * (size_t)ln);
          out_n += ln;
          again = 1;
          /* (the live arm's list lets go of the statements it handed on:
             left holding them, the detached list would stay their parent
             in the map, and a class spliced out of `if true` inside a
             module would read as one at the top level) */
          nt_node_set_arr(nt, live, "body", NULL, 0);
        }
      }
      round_chg = 1;
    }
    if (round_chg) {
      if (dl_buf && dl_len) pre_nt_merge_dead_locals(nt, body, dl_buf);
      nt_node_set_arr(nt, body, "body", nb, out_n);
      changed = 1;
    }
    free(nb);
    free(dl_buf);
  }
  return changed;
}

/* The truth of a condition fixed by its literals, or -1: true, false, nil,
   their negation, and a comparison of two Integer, String or Symbol
   literals (==, != for Symbols; also <, <=, >, >= for Integers and Strings)
   whose operator the program does not define itself. */
static int literal_truth(NodeTable *nt, int e) {
  NodeKind k = nt_kind(nt, e);
  if (k == NK_TrueNode) return 1;
  if (k == NK_FalseNode || k == NK_NilNode) return 0;
  if (k == NK_ParenthesesNode) {
    int inner = engine_paren_inner(nt, e, NULL);
    return inner >= 0 ? literal_truth(nt, inner) : -1;
  }
  /* `a && b`, `a || b`: fixed when the left side decides it, or when the
     left side is fixed and the right one too (a left side that is not
     fixed runs, and is left to the run time) */
  if (nt_is_logical_op_kind(k)) {
    int l = literal_truth(nt, nt_ref(nt, e, "left"));
    if (l < 0) return -1;
    if (k == NK_AndNode ? !l : l) return l;
    return literal_truth(nt, nt_ref(nt, e, "right"));
  }
  if (k != NK_CallNode || nt_ref(nt, e, "block") >= 0) return -1;
  const char *op = nt_str(nt, e, "name");
  int recv = nt_ref(nt, e, "receiver"), args = nt_ref(nt, e, "arguments"), ac = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  if (!op || recv < 0) return -1;
  if (sp_streq(op, "!") && ac == 0) {
    int t = literal_truth(nt, recv);
    return t < 0 ? -1 : !t;
  }
  if (ac != 1 || engine_eval_cmp_op(op, 0, 1) < 0) return -1;
  int eq = sp_streq(op, "==") || sp_streq(op, "!=");
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), op)) return -1;
  NodeKind lk = nt_kind(nt, recv), rk = nt_kind(nt, av[0]);
  if (lk != rk) return eq && (lk == NK_IntegerNode || lk == NK_StringNode || lk == NK_SymbolNode) &&
                       (rk == NK_IntegerNode || rk == NK_StringNode || rk == NK_SymbolNode)
                         ? sp_streq(op, "!=") : -1;
  int cmp;
  if (lk == NK_IntegerNode) {
    if (nt_str(nt, recv, "bigval") || nt_str(nt, av[0], "bigval")) return -1;
    long long a = nt_int(nt, recv, "value", 0), b = nt_int(nt, av[0], "value", 0);
    cmp = a < b ? -1 : a > b;
  }
  else if (lk == NK_StringNode || (lk == NK_SymbolNode && eq)) {
    const char *a = engine_sym_or_str(nt, recv), *b = engine_sym_or_str(nt, av[0]);
    if (!a || !b) return -1;
    cmp = strcmp(a, b);
  }
  else return -1;
  return engine_eval_cmp_op(op, cmp, 1);
}

/* Does `node` hold a def (not inside a nested def)? */
static int literal_cond_has_def(NodeTable *nt, int node) {
  if (node < 0) return 0;
  if (nt_kind(nt, node) == NK_DefNode) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (literal_cond_has_def(nt, _ch)) return 1; }
  return 0;
}

/* ---- method_defined? on a builtin class, in a polyfill's condition ----
 *
 *   class String
 *     unless method_defined?(:unicode_normalize)
 *       def unicode_normalize ...
 *
 * CRuby's String has the method, so the def never runs. A def is defined
 * wherever it is written unless its condition is a literal one
 * (desugar_engine_branches), so such a condition whose answer CRuby's table
 * (core_method_vis) gives as true becomes `true`. Only where the answer is
 * sure: the class is a builtin one and the program has no def of the name
 * outside the condition, and no undef, alias, remove_method, undef_method,
 * define_method, attr or visibility change naming it anywhere. */
static int mdfold_names(NodeTable *nt, int id, const char *m) {
  int ac; const int *av = nt_call_args(nt, id, &ac);
  for (int i = 0; i < ac; i++) {
    const char *v = nt_kind(nt, av[i]) == NK_DefNode ? nt_str(nt, av[i], "name") : engine_sym_or_str(nt, av[i]);
    if (v && sp_streq(v, m)) return 1;
  }
  return 0;
}
/* Does node id stand in the body of a class that is not cls, nor above it: `class Pattern; def match?` says nothing
   of Regexp's match?. A module's body does not count (it may be mixed in above cls), nor code in a block, whose self
   may be another, nor a class opened by a name the program also writes as a constant (`Re = Regexp; class Re`), but
   as a new class (`Base = Class.new(Node)`). */
static int mdfold_new_class(const NodeTable *nt, int v) {
  int r = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
  return r >= 0 && is_class_builder(nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL, nt_str(nt, v, "name"));
}
static int mdfold_apart(NodeTable *nt, const int *parent, int id, const char *cls) {
  int cn = -1;
  for (int p = parent[id]; p >= 0 && cn < 0; p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_block_kind(k) || k == NK_SingletonClassNode || k == NK_ModuleNode) return 0;
    if (k == NK_ClassNode) cn = p;
  }
  int cp = cn >= 0 ? nt_ref(nt, cn, "constant_path") : -1;
  const char *nm = cp >= 0 && nt_is_const_ref_kind(nt_kind(nt, cp)) ? nt_str(nt, cp, "name") : NULL, *chain = core_class_ancestors(cls);
  if (!nm || !chain || !*chain || sp_streq(nm, cls) || core_ancestry_contains(chain, nm)) return 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    if (nt_str(nt, w, "name") && sp_streq(nt_str(nt, w, "name"), nm) && !mdfold_new_class(nt, nt_ref(nt, w, "value"))) return 0;
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    int t = nt_ref(nt, w, "target");
    if (t >= 0 && !mdfold_new_class(nt, nt_ref(nt, w, "value")) && nt_str(nt, t, "name") && sp_streq(nt_str(nt, t, "name"), nm)) return 0;
  }
  return 1;
}
static int mdfold_answer_sure(NodeTable *nt, const int *parent, const char *cls, const char *m, int cond) {
  static const char *const changers[] = { "remove_method", "undef_method", "alias_method", "define_method",
    "private", "public", "protected", "module_function", "private_class_method", "public_class_method",
    "attr", "attr_reader", "attr_writer", "attr_accessor", NULL };
  for (int i = 0; i < g_sce_npend; i++)   /* (a def of the name in a text left to the walk) */
    if (sp_streq(g_sce_pend[i].name, m) && !nt_within(parent, g_sce_pend[i].stmt, cond)) return 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_DefNode && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), m) &&
        !nt_within(parent, id, cond) && !mdfold_apart(nt, parent, id, cls)) return 0;
    if (k == NK_UndefNode) {
      int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
      for (int i = 0; i < un; i++)
        if (nt_str(nt, uv[i], "value") && sp_streq(nt_str(nt, uv[i], "value"), m) && !mdfold_apart(nt, parent, id, cls)) return 0;
    }
    if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name"), on = nt_ref(nt, id, "old_name");
      if (((nn >= 0 && nt_str(nt, nn, "value") && sp_streq(nt_str(nt, nn, "value"), m)) ||
           (on >= 0 && nt_str(nt, on, "value") && sp_streq(nt_str(nt, on, "value"), m))) && !mdfold_apart(nt, parent, id, cls)) return 0;
    }
    if (k != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    for (int i = 0; nm && changers[i]; i++)
      if (sp_streq(nm, changers[i]) && mdfold_names(nt, id, m) &&
          (nt_ref(nt, id, "receiver") >= 0 || !mdfold_apart(nt, parent, id, cls))) return 0;
  }
  return 1;
}
/* The class a receiverless or self call `id` runs in: the name of the class
   or module body it sits in directly (no def or block between), or NULL */
static const char *mdfold_body_class(const Compiler *c, NodeTable *nt, const int *parent, int id) {
  for (int p = parent[id]; p >= 0; p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode) return NULL;
    if (nt_is_class_or_mod_kind(k)) {
      int cp = nt_ref(nt, p, "constant_path");
      return cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? key_name(c, cp) : NULL;
    }
  }
  return NULL;
}
static int mdfold_find_call(const Compiler *c, NodeTable *nt, const int *parent, int e, int cond) {
  NodeKind k = nt_kind(nt, e);
  if (k == NK_ParenthesesNode) {
    int inner = engine_paren_inner(nt, e, NULL);
    return inner >= 0 ? mdfold_find_call(c, nt, parent, inner, cond) : -1;
  }
  if (k != NK_CallNode || nt_ref(nt, e, "block") >= 0) return -1;
  const char *nm = nt_str(nt, e, "name");
  int recv = nt_ref(nt, e, "receiver"), args = nt_ref(nt, e, "arguments"), ac = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  if (nm && sp_streq(nm, "!") && ac == 0 && recv >= 0) return mdfold_find_call(c, nt, parent, recv, cond);
  int mask = method_defined_vis_mask(nm);
  if (!mask || ac < 1 || ac > 2) return -1;
  NodeKind ik = ac == 2 ? nt_kind(nt, av[1]) : NK_TrueNode;
  if (ik != NK_TrueNode && ik != NK_FalseNode) return -1;
  const char *m = engine_sym_or_str(nt, av[0]);
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
  const char *cls = rk == NK_ConstantReadNode ? nt_str(nt, recv, "name") :
                    rk == NK_SelfNode ? mdfold_body_class(c, nt, parent, e) : NULL;
  if (!m || !cls || !(is_builtin_class_name(cls) || is_builtin_module_name(cls))) return -1;
  int v = core_method_vis(cls, m, ik == NK_TrueNode, NULL);
  if (v <= 0 || !(v & mask) || !mdfold_answer_sure(nt, parent, cls, m, cond) || md_pred_defined_in_ast(nt, nm)) return -1;
  return e;
}

/* ---- `remove_method :m` of a builtin class's own method ----
 *
 *   class String
 *     remove_method :upcase
 *     def upcase ...
 *
 * Removing it leaves the class without the method, its own or one the program wrote over it, as `undef_method :m`
 * does, except that a method of a class or module above it is reached again. So where none has the name, or where a
 * def of the name follows in the same body, the call becomes `undef m`, which the walk reads. Not where a
 * hook could tell the two apart, or where the program gives the name to a module or class that may stand above. */
static int core_remove_later_def(const NodeTable *nt, const int *parent, int id, const char *m) {
  int at = id, up = parent[id];
  /* (a modifier `if` or `unless` around the call) */
  while (up >= 0 && (nt_is_cond_kind(nt_kind(nt, up)) ||
                     (nt_kind(nt, up) == NK_StatementsNode && parent[up] >= 0 && nt_is_cond_kind(nt_kind(nt, parent[up])))))
    at = up, up = parent[up];
  int bn = 0, past = 0;
  const int *bb = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? nt_arr(nt, up, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    if (past && nt_kind(nt, bb[i]) == NK_DefNode && nt_ref(nt, bb[i], "receiver") < 0 && sp_streq(nt_str(nt, bb[i], "name"), m)) return 1;
    past |= bb[i] == at;
  }
  return 0;
}
/* The builtin class whose own body, at the top of the program, runs the call; NULL: another place */
static const char *core_remove_class(const NodeTable *nt, const int *parent, int id) {
  int a = parent[id];
  while (a >= 0 && (nt_kind(nt, a) == NK_StatementsNode || nt_is_cond_kind(nt_kind(nt, a)))) a = parent[a];
  if (a < 0 || nt_kind(nt, a) != NK_ClassNode) return NULL;
  int cp = nt_ref(nt, a, "constant_path");
  if (cp < 0 || (nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0)) return NULL;
  for (int p = nt_kind(nt, cp) == NK_ConstantReadNode ? parent[a] : -1; p >= 0; p = parent[p])
    if (nt_is_scope_owner_kind(nt_kind(nt, p)) || nt_is_block_kind(nt_kind(nt, p))) return NULL;
  const char *nm = nt_str(nt, cp, "name");
  return nm && is_builtin_class_name(nm) ? nm : NULL;
}
/* Does the program give the name to a method that class cls may reach from above itself? */
static int core_remove_named_above(NodeTable *nt, const int *parent, const char *cls, const char *m) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!nt_str(nt, d, "name") || !sp_streq(nt_str(nt, d, "name"), m) || mdfold_apart(nt, parent, d, cls)) continue;
    const char *on = NULL;
    for (int p = parent[d]; p >= 0 && !on; p = parent[p])
      if (nt_kind(nt, p) == NK_ClassNode) { int cp = nt_ref(nt, p, "constant_path"); on = cp >= 0 ? nt_str(nt, cp, "name") : ""; }
      else if (nt_is_block_kind(nt_kind(nt, p)) || nt_is_scope_owner_kind(nt_kind(nt, p))) on = "";
    if (!on || !sp_streq(on, cls)) return 1;
  }
  return 0;
}
/* How many literal undef, undef_method and remove_method sites name m: a second edit of one class raises NameError */
static int core_edit_sites(NodeTable *nt, const char *m) {
  int n = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *nm = nt_str(nt, k, "name");
    if (!nm || !(sp_streq(nm, "remove_method") || sp_streq(nm, "undef_method"))) continue;
    int ac = 0;
    const int *av = nt_call_args(nt, k, &ac);
    for (int i = 0; i < ac; i++) { const char *v = engine_sym_or_str(nt, av[i]); n += v && sp_streq(v, m); }
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    int un = 0;
    const int *uv = nt_arr(nt, u, "names", &un);
    for (int i = 0; i < un; i++) n += nt_str(nt, uv[i], "value") && sp_streq(nt_str(nt, uv[i], "value"), m);
  }
  return n;
}
/* Does the program name m ahead of node id, or where the order of the two is not told by statements of one body? */
static int core_remove_named_before(NodeTable *nt, const int *parent, int id, const char *m) {
  for (int k = 0; k < nt->count; k++) {
    NodeKind kk = nt_kind(nt, k);
    const char *v = kk == NK_CallNode ? nt_str(nt, k, "name") : engine_sym_or_str(nt, k);
    if (!v || !sp_streq(v, m)) continue;
    int at = k, in = id, up = -1;
    for (; at >= 0; at = parent[at]) {
      for (in = id; in >= 0 && parent[in] != parent[at]; in = parent[in]) ;
      if (in >= 0) { up = parent[at]; break; }
    }
    if (at == in && at >= 0) continue;   /* (the call's own argument) */
    int bn = 0, seen = 0;
    const int *bb = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? nt_arr(nt, up, "body", &bn) : NULL;
    for (int i = 0; i < bn && !seen; i++) seen = bb[i] == in ? 1 : bb[i] == at ? 2 : 0;
    if (seen != 1) return 1;
  }
  return 0;
}
/* The methods a value is asked by without a call of the name (a conversion, a comparison, a walk), which the runtime
   answers by the builtin's in places the program's def does not reach */
static const char *const core_remove_implied[] = { "to_s", "inspect", "to_str", "to_sym", "to_a", "to_ary", "to_hash", "to_h",
  "to_proc", "to_i", "to_int", "to_f", "to_path", "==", "eql?", "hash", "<=>", "===", "=~", "!", "coerce", "each", "succ", "call",
  "step", NULL };
int desugar_core_remove_method(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, hooks = -1, n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_str(nt, id, "name") || !sp_streq(nt_str(nt, id, "name"), "remove_method")) continue;
    int r = nt_ref(nt, id, "receiver"), ac = 0;
    const int *av = nt_call_args(nt, id, &ac);
    if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || ac < 1 || nt_ref(nt, id, "block") >= 0) continue;
    const int *parent = nt_parents_pin(nt);
    const char *cls = core_remove_class(nt, parent, id);
    int ok = cls != NULL;
    if (ok && hooks < 0) {
      static const char *const words[] = { "remove_method", "undef_method", "method_removed", "method_undefined", NULL };
      hooks = 0;
      for (int i = 0; words[i]; i++) hooks |= cb_program_defines(nt, words[i], NULL);
    }
    for (int i = 0; ok && !hooks && i < ac; i++) {
      const char *m = engine_sym_or_str(nt, av[i]);
      /* (a call on a Bignum that runs ahead of a later def of an Integer method takes one version alone) */
      ok = m && core_method_vis(cls, m, 0, NULL) > 0 && !str_in(m, core_remove_implied) &&
           !(sp_streq(cls, "Integer") && core_remove_named_before(nt, parent, id, m)) &&
           (core_remove_later_def(nt, parent, id, m) ||
            (core_method_vis(cls, m, 2, NULL) <= 0 && !core_remove_named_above(nt, parent, cls, m)));
      ok = ok && core_edit_sites(nt, m) == 1;
    }
    nt_parents_unpin(nt);
    if (!ok || hooks) continue;
    nt_node_set_str(nt, id, "name", "undef_method");
    desugar_literal_undef_method_at(c, NULL, id);
    changed = 1;
  }
  return changed;
}

/* ---- a splat of a Hash where the program writes Hash#to_a ----
 *
 * `[*h]`, `f(*h)` and `Array(h)` ask the Hash its to_a; the runtime's conversion reads the pairs itself. Where the
 * program gives Hash one of its own, the operand x is written `(t = x; Hash === t ? t.to_a || [t] : t)`. */
static int hash_own_to_a(NodeTable *nt) {
  const int *parent = nt_parents_pin(nt);
  int found = 0;
  for (int d = 0; d < nt->count && !found; d++) {
    NodeKind k = nt_kind(nt, d);
    int names = k == NK_DefNode ? nt_ref(nt, d, "receiver") < 0 && nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), "to_a")
                                : (k == NK_SymbolNode || k == NK_StringNode) && engine_sym_or_str(nt, d) && sp_streq(engine_sym_or_str(nt, d), "to_a");
    if (!names) continue;
    int p = parent[d];
    while (p >= 0 && nt_kind(nt, p) != NK_ClassNode && nt_kind(nt, p) != NK_ModuleNode && nt_kind(nt, p) != NK_DefNode) p = parent[p];
    int cp = p >= 0 && nt_kind(nt, p) == NK_ClassNode ? nt_ref(nt, p, "constant_path") : -1;
    found = cp >= 0 && nt_str(nt, cp, "name") && sp_streq(nt_str(nt, cp, "name"), "Hash");
  }
  nt_parents_unpin(nt);
  return found;
}
/* Does node x read the rest parameter of the def or block around it: an Array as it is? */
static int splat_reads_rest(const NodeTable *nt, const int *parent, int x) {
  if (nt_kind(nt, x) != NK_LocalVariableReadNode) return 0;
  for (int p = parent[x]; p >= 0; p = parent[p]) {
    int ps = nt_ref(nt, p, "parameters");
    if (ps >= 0 && nt_kind(nt, ps) == NK_BlockParametersNode) ps = nt_ref(nt, ps, "parameters");
    int rest = ps >= 0 && nt_kind(nt, ps) == NK_ParametersNode ? nt_ref(nt, ps, "rest") : -1;
    if (rest >= 0 && nt_str(nt, rest, "name") && sp_streq(nt_str(nt, rest, "name"), nt_str(nt, x, "name"))) return 1;
    if (nt_kind(nt, p) == NK_DefNode) return 0;
  }
  return 0;
}
int desugar_hash_own_to_a_splat(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!hash_own_to_a(nt)) return 0;
  int changed = 0, n0 = nt->count, seq = 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    int x = -1, ac = 0;
    const int *parent = nt_parents_pin(nt);
    if (k == NK_SplatNode && parent[id] >= 0) {
      NodeKind pk = nt_kind(nt, parent[id]);
      if (pk == NK_ArgumentsNode || pk == NK_ArrayNode || pk == NK_WhenNode) x = nt_ref(nt, id, "expression");
    }
    else if (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "Array")) {
      const int *av = nt_call_args(nt, id, &ac);
      if (ac == 1 && nt_kind(nt, av[0]) != NK_SplatNode && nt_kind(nt, av[0]) != NK_KeywordHashNode) x = av[0];
    }
    if (x >= 0 && (nt_kind(nt, x) == NK_ArrayNode || nt_kind(nt, x) == NK_RangeNode || splat_reads_rest(nt, parent, x))) x = -1;
    nt_parents_unpin(nt);
    if (x < 0) continue;
    char t[40];
    snprintf(t, sizeof t, "__splat_h%d", seq++);
    int read[4];
    for (int i = 0; i < 4; i++) read[i] = ast_lvar_read(nt, t);
    int cond = ast_call_args(nt, ast_const_read(nt, "Hash"), "===", &read[0], 1);
    int either = nt_new_node(nt, "OrNode");
    nt_node_set_ref(nt, either, "left", ast_call(nt, read[1], "to_a", -1));
    nt_node_set_ref(nt, either, "right", ast_array(nt, &read[2], 1));
    int iff = nt_new_node(nt, "IfNode"), els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, iff, "predicate", cond);
    nt_node_set_ref(nt, iff, "statements", ast_stmts(nt, &either, 1));
    nt_node_set_ref(nt, els, "statements", ast_stmts(nt, &read[3], 1));
    nt_node_set_ref(nt, iff, "subsequent", els);
    int body[2] = { ast_lvar_write(nt, t, x), iff };
    int par = ast_paren(nt, ast_stmts(nt, body, 2));
    if (k == NK_SplatNode) nt_node_set_ref(nt, id, "expression", par);
    else nt_node_set_ref(nt, id, "arguments", ast_args(nt, &par, 1));
    changed = 1;
  }
  return changed;
}

int desugar_builtin_method_defined_conds(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((!nt_is_cond_kind(k)) || !literal_cond_has_def(nt, id)) continue;
    const int *parent = nt_parents_pin(nt);
    int target = mdfold_find_call(c, nt, parent, nt_ref(nt, id, "predicate"), id);
    nt_parents_unpin(nt);
    if (target >= 0) {
      nt_node_reset(nt, target, "TrueNode");
      changed = 1;
    }
  }
  return changed;
}

typedef struct {
  int allow_engine;
  int allow_platform;
  int allow_version;
  int allow_object;
  int has_remove_const;
  int core_ops_reopened;
  int cli_defined_only;
  unsigned char *def_shadowed;
  int allow_rbconfig;
  const unsigned char *match_hot;   /* per node: its frame reads the match state, so a match there runs */
  int allow_words;   /* Array#include? on literal strings */
  int core_mixed;   /* an included module is behind String's own methods */
  int eq_of_string; /* `==` may be written on String, and nothing else that a fold reads: core_ops_reopened is set for it */
  int affix_written;  /* the program may replace start_with? or end_with? */
  int eq_in_block;  /* `==` is written, or a module prepended, where the class may be String: in a block a hook may run on String, or on a constant other than String; or a method is written under a name from a variable */
  signed char *class_name_kept;   /* 0 unasked, 1 `class` and `name` are Ruby's own for a literal, -1 not; NULL: not asked here */
} PreNtCtx;

static int pre_nt_is_core_op_owner(const char *nm) {
  return nm && sp_pre_is_core_op_owner(nm, strlen(nm));
}

/* Is `nm` a call that changes a method's visibility? `private :==` in a
   reopened String makes `RUBY_ENGINE == "ruby"` raise NoMethodError. */
static int pre_nt_is_visibility_name(const char *nm) {
  return nm && (sp_streq(nm, "private") || sp_streq(nm, "protected"));
}

static int pre_nt_is_method_mutator(const char *nm) {
  return nm && (sp_streq(nm, "define_method") || sp_streq(nm, "alias_method") ||
                sp_streq(nm, "undef_method") || sp_streq(nm, "remove_method"));
}

static int pre_nt_is_record_ctor(const NodeTable *nt, int call, int allow_path);
static int pre_nt_body_redefines_op(NodeTable *nt, int id, int depth) {
  if (id < 0 || id >= nt->count || depth > 64) return 0;
  NodeKind k = nt_kind(nt, id);
  /* (a class in the body, or of a Struct.new or the like, is another class, unless it is a core one by its
     name; a module may be mixed in) */
  if (k == NK_ClassNode && !pre_nt_is_core_op_owner(class_def_name(nt, id))) return 0;
  if (k == NK_CallNode && pre_nt_is_record_ctor(nt, id, 0) &&
      !sp_streq(nt_str(nt, nt_ref(nt, id, "receiver"), "name"), "Module")) return 0;
  if (k == NK_DefNode) return sp_pre_is_folded_op(nt_str(nt, id, "name"));
  if (k == NK_AliasMethodNode) {
    int nn = nt_ref(nt, id, "new_name");
    return nn >= 0 && sp_pre_is_folded_op(nt_str(nt, nn, "value"));
  }
  if (k == NK_UndefNode) {
    int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
    for (int i = 0; i < un; i++) if (sp_pre_is_folded_op(nt_str(nt, uv[i], "value"))) return 1;
    return 0;
  }
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, id, "name");
    /* (`include` and `prepend` in the body: pre_nt_scan_ctx reads them) */
    if (cn && (is_include_name(cn) || is_prepend_name(cn))) return 0;
    if (pre_nt_is_method_mutator(cn)) {
      int ac = 0; const int *av = call_args(nt, id, &ac);
      if (ac == 0) return 1;
      const char *mn = vis_arg_name(nt, av[0]);
      if (!mn || sp_pre_is_folded_op(mn)) return 1;
    }
    /* `private :==`; `private def helper` and a bare `private` name no
       operator, and the def is read by itself */
    if (pre_nt_is_visibility_name(cn)) {
      int ac = 0; const int *av = call_args(nt, id, &ac);
      for (int i = 0; i < ac; i++) {
        if (nt_kind(nt, av[i]) == NK_DefNode) continue;
        const char *mn = vis_arg_name(nt, av[i]);
        if (!mn || sp_pre_is_folded_op(mn)) return 1;
      }
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++)
    if (pre_nt_body_redefines_op(nt, nt_ref_at(nt, id, i), depth + 1)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) if (pre_nt_body_redefines_op(nt, ids[j], depth + 1)) return 1;
  }
  return 0;
}

static int pre_nt_path_rooted(const NodeTable *nt, int id) {
  while (id >= 0 && nt_kind(nt, id) == NK_ConstantPathNode) {
    int p = nt_ref(nt, id, "parent");
    if (p < 0) return 1;
    id = p;
  }
  return 0;
}

/* Is `id` `RbConfig::CONFIG` (`::RbConfig::CONFIG` too; the bare RbConfig
   only where a bare constant is Object's), the build configuration
   builtins/rbconfig.rb gives a program that defines none? */
static int pre_nt_is_rbconfig_config(NodeTable *nt, int id, int allow_bare) {
  if (id < 0 || nt_kind(nt, id) != NK_ConstantPathNode || !sp_streq(nt_str(nt, id, "name"), "CONFIG")) return 0;
  int par = nt_ref(nt, id, "parent");
  if (par < 0) return 0;
  NodeKind pk = nt_kind(nt, par);
  if (pk == NK_ConstantReadNode) return allow_bare && nt_name_is(nt, par, SYM_RBCONFIG);
  return pk == NK_ConstantPathNode && nt_ref(nt, par, "parent") < 0 && nt_name_is(nt, par, SYM_RBCONFIG);
}

static const char *pre_nt_const_name(NodeTable *nt, int id, int allow_bare) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ConstantReadNode) return allow_bare ? nt_str(nt, id, "name") : NULL;
  if (k == NK_ConstantPathNode && engine_parent_is_object(nt, id)) {
    if (!allow_bare && !pre_nt_path_rooted(nt, id)) return NULL;
    return nt_str(nt, id, "name");
  }
  return NULL;
}

/* The classes and modules a literal's `class`, and that class's `name`, are
   looked up through. */
static int pre_nt_on_literal_chain(const char *nm) {
  static const char *const k[] = { "BasicObject", "Object", "Kernel", "Module", "Class", "Comparable", "Enumerable",
    "Numeric", "Integer", "Float", "String", "Symbol", "Array", "Hash", "NilClass", "TrueClass", "FalseClass",
    "Range", "Regexp", NULL };
  for (int i = 0; nm && k[i]; i++) if (sp_streq(nm, k[i])) return 1;
  return 0;
}

/* Does a write of `class` or `name` at node `id` reach a literal? One in the
   body of a class or module of the program's own does not, unless a module
   is mixed into a core class; a top-level `name` is behind Module#name. */
static int pre_nt_write_reaches_literal(NodeTable *nt, int id, const char *mn, int core_mixed) {
  if (!mn || (!sp_streq(mn, "class") && !sp_streq(mn, "name"))) return 0;
  int on = nt_kind(nt, id) == NK_DefNode ? nt_ref(nt, id, "receiver") : -1;
  if (on >= 0 && nt_kind(nt, on) != NK_SelfNode) return pre_nt_on_literal_chain(pre_nt_const_name(nt, on, 1));
  const int *par = nt_parents(nt);
  for (int p = par ? par[id] : -1; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_BlockNode || pk == NK_SingletonClassNode) return 1;
    if (pk == NK_ClassNode) return pre_nt_on_literal_chain(class_def_name(nt, p));
    if (pk == NK_ModuleNode) return pre_nt_on_literal_chain(class_def_name(nt, p)) || (core_mixed && on < 0);
  }
  return sp_streq(mn, "class");
}

static int pre_nt_class_name_kept(NodeTable *nt, const PreNtCtx *ctx) {
  for (int id = 0; id < nt->count; id++) {
    if (nt_int(nt, id, "node_bi", 0) > 0 || nt_file_tier(nt, (int)nt_int(nt, id, "node_file", -1)) == SP_LIB_BUILTIN)
      continue;
    NodeKind k = nt_kind(nt, id);
    int hit = 0;
    if (k == NK_DefNode) hit = pre_nt_write_reaches_literal(nt, id, nt_str(nt, id, "name"), ctx->core_mixed);
    else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      hit = nn >= 0 && pre_nt_write_reaches_literal(nt, id, nt_str(nt, nn, "value"), ctx->core_mixed);
    }
    else if (k == NK_UndefNode) {
      int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
      for (int i = 0; i < un; i++) hit |= pre_nt_write_reaches_literal(nt, id, nt_str(nt, uv[i], "value"), ctx->core_mixed);
    }
    else if (k == NK_CallNode) {
      int ac = 0, via = 0;
      const int *av = call_args(nt, id, &ac);
      const char *cn = call_sent_name(nt, id, &via);
      if (cn && (sp_streq(cn, "attr") || is_attr_reader_family(cn) ||
                 pre_nt_is_method_mutator(cn) || sp_streq(cn, "define_singleton_method"))) {
        int attr = strncmp(cn, "attr", 4) == 0;
        for (int i = via; i < (attr ? ac : ac > via ? via + 1 : ac); i++)
          hit |= pre_nt_write_reaches_literal(nt, id, vis_arg_name(nt, av[i]), ctx->core_mixed);
        /* `Integer.define_singleton_method(:name)`, or of a name read at run time */
        const char *rn = pre_nt_const_name(nt, nt_ref(nt, id, "receiver"), 1);
        if (sp_streq(cn, "define_singleton_method") && pre_nt_on_literal_chain(rn) &&
            (ac <= via || !vis_arg_name(nt, av[via]) || sp_streq(vis_arg_name(nt, av[via]), "name") ||
             sp_streq(vis_arg_name(nt, av[via]), "class"))) hit = 1;
      }
    }
    if (hit) return 0;
  }
  return 1;
}

/* The class name of a literal, or NULL for a node that is not one (an Array
   or Hash with elements runs them, so only the empty ones count). */
static const char *pre_nt_literal_class(NodeTable *nt, int id) {
  while (id >= 0 && nt_kind(nt, id) == NK_ParenthesesNode)
    id = engine_paren_inner(nt, id, NULL);
  if (id < 0) return NULL;
  int n = 0;
  switch (nt_kind(nt, id)) {
    case NK_IntegerNode: return "Integer";
    case NK_FloatNode: return "Float";
    case NK_StringNode: return "String";
    case NK_SymbolNode: return "Symbol";
    case NK_NilNode: return "NilClass";
    case NK_TrueNode: return "TrueClass";
    case NK_FalseNode: return "FalseClass";
    case NK_RegularExpressionNode: return "Regexp";
    case NK_ArrayNode: nt_arr(nt, id, "elements", &n); return n ? NULL : "Array";
    case NK_HashNode: nt_arr(nt, id, "elements", &n); return n ? NULL : "Hash";
    default: return NULL;
  }
}

static int pre_nt_eval(NodeTable *nt, int id, const PreNtCtx *ctx, int allow_bare, Mv *out, int *used_const, int depth);

static int pre_nt_eval_call(NodeTable *nt, int id, const PreNtCtx *ctx, int allow_bare, Mv *out, int *used_const, int depth) {
  if (nt_ref(nt, id, "block") >= 0) return 0;
  if (ctx->core_ops_reopened) return 0;
  const char *op = nt_str(nt, id, "name");
  /* `1.class.name`: the literal's class, unless the program writes `class` or `name` */
  int recv = nt_ref(nt, id, "receiver");
  int ac = 0; const int *av = call_args(nt, id, &ac);
  int snav = nt_safe_nav(nt, id);
  if (ctx->class_name_kept && op && sp_streq(op, "name") && ac == 0 && !snav &&
      recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "name") &&
      sp_streq(nt_str(nt, recv, "name"), "class") && nt_ref(nt, recv, "block") < 0) {
    int kac = 0;
    call_args(nt, recv, &kac);
    const char *cn = kac == 0 ? pre_nt_literal_class(nt, nt_ref(nt, recv, "receiver")) : NULL;
    if (cn) {
      if (!*ctx->class_name_kept) *ctx->class_name_kept = pre_nt_class_name_kept(nt, ctx) ? 1 : -1;
      if (*ctx->class_name_kept < 0) return 0;
      *used_const = 1;
      *out = (Mv){ .k = MV_STR, .s = (char *)cn, .slen = strlen(cn) };
      return 1;
    }
  }
  if (ctx->core_mixed && op && !sp_streq(op, "==") &&
      (ctx->affix_written || !(sp_streq(op, "start_with?") || sp_streq(op, "end_with?")))) return 0;
  if (!op || recv < 0) return 0;
  if (ctx->allow_words && !snav && ac == 1 && sp_streq(op, "include?") && nt_kind(nt, recv) == NK_ArrayNode &&
      nt_is_const_ref_kind(nt_kind(nt, av[0]))) {
    Mv value;
    if (!pre_nt_eval(nt, av[0], ctx, allow_bare, &value, used_const, depth + 1) || value.k != MV_STR) return 0;
    int n = 0, hit = 0;
    const int *el = nt_arr(nt, recv, "elements", &n);
    /* The array evaluates each element before the lookup, including those after a match. */
    for (int i = 0; i < n; i++) {
      Mv word;
      if (!engine_eval_scalar_lit(nt, el[i], 0, 1, &word) || word.k != MV_STR) return 0;
      hit |= value.slen == word.slen && memcmp(value.s, word.s, word.slen) == 0;
    }
    *out = (Mv){ .k = hit ? MV_TRUE : MV_FALSE };
    return 1;
  }
  /* RbConfig::CONFIG["host_os"]: the target's, when RbConfig is the builtin's */
  if (!snav && ac == 1 && ctx->allow_rbconfig && sp_streq(op, "[]") && nt_kind(nt, av[0]) == NK_StringNode &&
      pre_nt_is_rbconfig_config(nt, recv, allow_bare)) {
    const char *key = nt_str(nt, av[0], "content");
    const char *v = key ? sp_pre_rbconfig_value(key, strlen(key)) : NULL;
    if (!v) return 0;
    *used_const = 1;
    *out = (Mv){ .k = MV_STR, .s = (char *)v, .slen = strlen(v) };
    return 1;
  }
  /* `RUBY_PLATFORM =~ /mswin|mingw/`, `!~`, `match?`, the regexp on either side */
  if (!snav && ac == 1 && (sp_streq(op, "=~") || sp_streq(op, "!~") || sp_streq(op, "match?"))) {
    int re = nt_kind(nt, av[0]) == NK_RegularExpressionNode ? av[0]
           : nt_kind(nt, recv) == NK_RegularExpressionNode ? recv : -1;
    if (re < 0) return 0;
    if (!sp_streq(op, "match?") && (!ctx->match_hot || ctx->match_hot[id])) return 0;
    int rc = 0; Mv sv;
    if (!pre_nt_eval(nt, re == av[0] ? recv : av[0], ctx, allow_bare, &sv, &rc, depth + 1)) return 0;
    const char *src = nt_str(nt, re, "unescaped");
    if (!src || !sp_pre_eval_regexp_match(&sv, src, strlen(src), (nt_int(nt, re, "flags", 0) & NT_RE_IGNORE_CASE) != 0, op, out))
      return 0;
    *used_const |= rc;
    return 1;
  }
  /* Object.const_defined?(:NAME) for provably fixed constants */
  if (!snav && ctx->allow_object && sp_streq(op, "const_defined?") && ac == 1) {
    const char *rn = pre_nt_const_name(nt, recv, allow_bare);
    const char *cn = engine_sym_or_str(nt, av[0]);
    size_t clen = cn ? strlen(cn) : 0;
    if (rn && sp_streq(rn, "Object") && cn &&
        (!ctx->cli_defined_only || sp_pre_define_index(cn, clen) >= 0) &&
        sp_pre_defined_const_fixed(cn, clen, ctx->has_remove_const) == 1) {
      *used_const = 1;
      *out = (Mv){ .k = MV_TRUE };
      return 1;
    }
    return 0;
  }
  int rc = 0; Mv rv;
  if (!pre_nt_eval(nt, recv, ctx, allow_bare, &rv, &rc, depth + 1)) return 0;
  if (snav && rv.k == MV_NIL) return 0;
  if (ac == 0) {
    if (!sp_pre_is_folded_op(op) || !mv_call(op, rv, 0, mv_undef(), out)) return 0;
    *used_const |= rc;
    return 1;
  }
  if (sp_streq(op, "start_with?") || sp_streq(op, "end_with?")) {
    if (ac > 16) return 0;
    Mv avals[16];
    int auc = rc;
    for (int i = 0; i < ac; i++)
      if (!pre_nt_eval(nt, av[i], ctx, allow_bare, &avals[i], &auc, depth + 1)) return 0;
    if (!sp_pre_eval_str_affix(&rv, sp_streq(op, "start_with?"), avals, ac, out)) return 0;
    *used_const |= auc;
    return 1;
  }
  if (ac == 1) {
    if (!sp_pre_is_folded_op(op)) return 0;
    int rrc = 0; Mv av0;
    if (!pre_nt_eval(nt, av[0], ctx, allow_bare, &av0, &rrc, depth + 1)) return 0;
    if (ctx->core_mixed && !(rv.k == MV_STR && av0.k == MV_STR)) return 0;
    if (!mv_call(op, rv, 1, av0, out)) return 0;
    *used_const |= (rc | rrc);
    return 1;
  }
  return 0;
}

static int pre_nt_eval(NodeTable *nt, int id, const PreNtCtx *ctx, int allow_bare, Mv *out, int *used_const, int depth) {
  if (id < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, id);
  if (nt_pass_flag(nt, id, NT_PF_ENGINE_CHECK) > 0 && (k == NK_TrueNode || k == NK_FalseNode)) {
    *used_const = 1;
    *out = (Mv){ .k = k == NK_TrueNode ? MV_TRUE : MV_FALSE };
    return 1;
  }
  if (engine_eval_scalar_lit(nt, id, 0, 0, out)) return 1;
  switch (k) {
    case NK_ParenthesesNode: {
      int empty = 0, inner = engine_paren_inner(nt, id, &empty);
      if (empty) { *out = mv_nil(); return 1; }
      return inner >= 0 ? pre_nt_eval(nt, inner, ctx, allow_bare, out, used_const, depth + 1) : 0;
    }
    case NK_StatementsNode: {
      int bn = 0; const int *bb = nt_arr(nt, id, "body", &bn);
      return bn == 1 ? pre_nt_eval(nt, bb[0], ctx, allow_bare, out, used_const, depth + 1) : 0;
    }
    case NK_ConstantReadNode: case NK_ConstantPathNode: {
      const char *nm = pre_nt_const_name(nt, id, allow_bare);
      if (nm && sp_pre_lookup_const(nm, strlen(nm), ctx->allow_engine, ctx->allow_platform,
                                    ctx->allow_version, ctx->def_shadowed, out)) {
        *used_const = 1;
        return 1;
      }
      return 0;
    }
    case NK_DefinedNode: {
      const char *nm = pre_nt_const_name(nt, nt_ref(nt, id, "value"), allow_bare);
      if (!nm) return 0;
      size_t nlen = strlen(nm);
      if (ctx->cli_defined_only && sp_pre_define_index(nm, nlen) < 0) return 0;
      if (sp_pre_defined_const_fixed(nm, nlen, ctx->has_remove_const) == 1) {
        *used_const = 1;
        *out = (Mv){ .k = MV_STR, .s = (char *)"constant", .slen = 8 };
        return 1;
      }
      return 0;
    }
    case NK_AndNode: case NK_OrNode: {
      int lc = 0; Mv lv;
      if (!pre_nt_eval(nt, nt_ref(nt, id, "left"), ctx, allow_bare, &lv, &lc, depth + 1)) return 0;
      int lt = mv_truthy(lv);
      if ((k == NK_AndNode && !lt) || (k == NK_OrNode && lt)) {
        *used_const |= lc;
        *out = lv;
        return 1;
      }
      int rc = 0; Mv rv;
      if (!pre_nt_eval(nt, nt_ref(nt, id, "right"), ctx, allow_bare, &rv, &rc, depth + 1)) return 0;
      *used_const |= (lc | rc);
      *out = rv;
      return 1;
    }
    case NK_CallNode:
      return pre_nt_eval_call(nt, id, ctx, allow_bare, out, used_const, depth);
    default: return 0;
  }
}

/* Mark all nodes inside a `class ... < BasicObject` subtree so bare (non-::)
   top-level constants are never folded where Object is absent from ancestors. */
static void pre_nt_mark_subtree(NodeTable *nt, int id, unsigned char *marks, int n0) {
  if (id < 0 || id >= n0 || marks[id]) return;
  marks[id] = 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) pre_nt_mark_subtree(nt, _ch, marks, n0); }
}

/* Fold `defined?(NAME)` / `Object.const_defined?(:NAME)` guards for CLI -D
   constants first, so `NAME = "default" unless defined?(NAME)` prunes its dead
   write before checking whether user code shadows NAME. */
static int pre_nt_fold_cli_defined_guards(NodeTable *nt, int n0, const unsigned char *in_pat,
                                          const unsigned char *in_bo, const PreNtCtx *base) {
  int nd = sp_pre_define_count();
  if (base->has_remove_const || base->core_ops_reopened || base->core_mixed || nd == 0) return 0;
  unsigned char *all_shadowed = sp_xmalloc((size_t)nd);
  memset(all_shadowed, 1, (size_t)nd);
  PreNtCtx dctx = {
    .allow_object = base->allow_object,
    .has_remove_const = base->has_remove_const,
    .core_ops_reopened = base->core_ops_reopened,
    .cli_defined_only = 1,
    .def_shadowed = all_shadowed,
    .match_hot = base->match_hot,
  };
  int changed = 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((!nt_is_cond_kind(k)) || in_pat[id]) continue;
    int pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0) continue;
    int used = 0; Mv v;
    if (!pre_nt_eval(nt, pred, &dctx, !in_bo[id], &v, &used, 0) || !used) continue;
    int truth = mv_truthy(v);
    engine_settle_pred(nt, id, pred, truth);
    engine_prune_dead_branch(nt, id, k, truth);
    changed = 1;
  }
  free(all_shadowed);
  return changed;
}

/* The frames of the tree (the program, a def, a class, module or singleton
   class body), and whether each reads the match state (`$~`, `$1`,
   `Regexp.last_match`; as subtree_reads_match_globals reads it, within one
   frame): a match in such a frame sets `$~` for it, so it is run, not folded. */
static int pre_nt_is_frame_kind(NodeKind k) {
  return k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_ProgramNode;
}
static int pre_nt_frame_reads_match(const NodeTable *nt, int id, int root) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (!root && pre_nt_is_frame_kind(k)) return 0;
  if (k == NK_BackReferenceReadNode || k == NK_NumberedReferenceReadNode) return 1;
  /* (`$~ ||= v`, `&&=`: a read of the state before the write) */
  if (k == NK_GlobalVariableReadNode || k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode ||
      k == NK_GlobalVariableOperatorWriteNode) {
    const char *gn = nt_str(nt, id, "name");
    if (gn && sp_pre_is_match_global(gn, strlen(gn))) return 1;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    const char *rn = nm && sp_streq(nm, "last_match") ? pre_nt_const_name((NodeTable *)nt, nt_ref(nt, id, "receiver"), 1) : NULL;
    if (rn && sp_streq(rn, "Regexp")) return 1;
  }
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (pre_nt_frame_reads_match(nt, ch, 0)) return 1;
  return 0;
}
static void pre_nt_mark_match_hot(const NodeTable *nt, int id, int hot, unsigned char *out, int n0) {
  if (id < 0 || id >= n0) return;
  out[id] = (unsigned char)hot;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    pre_nt_mark_match_hot(nt, ch, pre_nt_is_frame_kind(nt_kind(nt, ch)) ? pre_nt_frame_reads_match(nt, ch, 1) : hot, out, n0);
}
/* Per node, whether its frame reads the match state: every node, when a
   global aliases a match global (English's `$MATCH`) or stands under no
   program. */
static unsigned char *pre_nt_match_hot(const NodeTable *nt, int n0) {
  unsigned char *hot = sp_xmalloc((size_t)(n0 > 0 ? n0 : 1));
  memset(hot, 1, (size_t)(n0 > 0 ? n0 : 1));
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_AliasGlobalVariableNode) continue;
    int old = nt_ref(nt, id, "old_name");
    NodeKind ok = old >= 0 ? nt_kind(nt, old) : NK_CallNode;
    const char *gn = ok == NK_GlobalVariableReadNode ? nt_str(nt, old, "name") : NULL;
    if (ok == NK_BackReferenceReadNode || ok == NK_NumberedReferenceReadNode || (gn && sp_pre_is_match_global(gn, strlen(gn)))) return hot;
  }
  for (int id = 0; id < n0; id++)
    if (nt_kind(nt, id) == NK_ProgramNode) pre_nt_mark_match_hot(nt, id, pre_nt_frame_reads_match(nt, id, 1), hot, n0);
  return hot;
}

/* A receiver of a class-changing call: 0 none or a singleton class
   (`base.singleton_class`, which is never String), 1 a constant (the last
   segment is *leaf), 2 anything else (a local, a call, self), which may be
   String. */
static int pre_nt_recv_kind(const NodeTable *nt, int recv, const char **leaf) {
  *leaf = NULL;
  if (recv < 0) return 0;
  NodeKind k = nt_kind(nt, recv);
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) { *leaf = nt_str(nt, recv, "name"); return *leaf ? 1 : 2; }
  if (k == NK_CallNode && nt_ref(nt, recv, "block") < 0 && nt_name_is(nt, recv, SYM_SINGLETON_CLASS)) return 0;
  return 2;
}

/* Does an eval text have `==` as a method name: at its start, after `:`, a
   quote or `.`, or after `def`, `alias` or `undef` (`def ==(o)`,
   `alias_method :==, :eq`)? `name == :x` compares. */
static int pre_nt_text_names_eq(const char *c) {
  for (const char *e = strstr(c, "=="); e; e = strstr(e + 2, "==")) {
    if (e == c || strchr(":\"'.", e[-1])) return 1;
    const char *w = e;
    while (w > c && (w[-1] == ' ' || w[-1] == '\t')) w--;
    const char *b = w;
    while (b > c && (isalnum((unsigned char)b[-1]) || b[-1] == '_')) b--;
    size_t n = (size_t)(w - b);
    if ((n == 3 && !strncmp(b, "def", 3)) || (n == 5 && (!strncmp(b, "alias", 5) || !strncmp(b, "undef", 5)))) return 1;
  }
  return 0;
}

/* Does a subtree write the method `==`: a def, an alias or an undef of it, a
   define_method, alias_method, undef_method or remove_method call with the
   literal name `==`, or a String literal that has `==` as a method name
   (an eval text, pre_nt_text_names_eq)? */
static int pre_nt_subtree_writes_eq(NodeTable *nt, int id, int depth) {
  if (id < 0 || id >= nt->count) return 0;
  if (depth > 200) return 1;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode) {
    const char *n = nt_str(nt, id, "name");
    if (n && sp_streq(n, "==")) return 1;
  }
  if (k == NK_AliasMethodNode) {
    int nn = nt_ref(nt, id, "new_name");
    const char *v = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (v && sp_streq(v, "==")) return 1;
  }
  if (k == NK_UndefNode) {
    int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
    for (int i = 0; i < un; i++) { const char *v = nt_str(nt, uv[i], "value"); if (v && sp_streq(v, "==")) return 1; }
  }
  if (k == NK_StringNode) {
    const char *c = nt_str(nt, id, "content");
    if (!c) c = nt_str(nt, id, "unescaped");
    if (c && pre_nt_text_names_eq(c)) return 1;
  }
  if (k == NK_CallNode) {
    const char *cn = nt_str(nt, id, "name");
    if (pre_nt_is_method_mutator(cn) || pre_nt_is_visibility_name(cn)) {
      int ac = 0; const int *av = call_args(nt, id, &ac);
      for (int i = 0; i < ac; i++) { const char *mn = vis_arg_name(nt, av[i]); if (mn && sp_streq(mn, "==")) return 1; }
    }
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++)
    if (pre_nt_subtree_writes_eq(nt, nt_ref_at(nt, id, i), depth + 1)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) if (pre_nt_subtree_writes_eq(nt, ids[j], depth + 1)) return 1;
  }
  return 0;
}

/* Does a define_method, alias_method, undef_method or remove_method call
   have the literal name `==` among its arguments (from `first`, past the
   name of a send)? */
static int pre_nt_args_name_eq(NodeTable *nt, const int *av, int ac, int first) {
  for (int i = first; i < ac; i++) {
    const char *mn = vis_arg_name(nt, av[i]);
    if (mn && sp_streq(mn, "==")) return 1;
  }
  return 0;
}

/* Does a private or protected call have the literal name of a folded
   operator among its arguments (from `first`, past the name of a send)? */
static int pre_nt_args_name_folded(NodeTable *nt, const int *av, int ac, int first) {
  for (int i = first; i < ac; i++) {
    const char *mn = vis_arg_name(nt, av[i]);
    if (mn && sp_pre_is_folded_op(mn)) return 1;
  }
  return 0;
}

/* May a prepend call with these arguments (from `first`, past the name of
   a send) be Module#prepend, which takes modules? A prepend of Array or
   String literals is Array#prepend or String#prepend:
   `list.prepend([a, b])`, `s.prepend("x")`. */
static int pre_nt_prepend_of_module(const NodeTable *nt, const int *av, int ac, int first) {
  for (int i = first; i < ac; i++)
    if (!cev_literal(nt, av[i])) return 1;
  return 0;
}

/* Is `call` a class/module/record builder (`Struct.new`, `Class.new`,
   `Module.new`, `Data.define`)? When `allow_path` is set, also match
   `::Struct` / `Object::Struct` paths via `pre_nt_const_name`. */
static int pre_nt_is_record_ctor(const NodeTable *nt, int call, int allow_path) {
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, call, "name");
  int recv = nt_ref(nt, call, "receiver");
  const char *rn = allow_path ? pre_nt_const_name((NodeTable *)nt, recv, 1)
                 : (recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL);
  if (!cn || !rn) return 0;
  if (sp_streq(cn, "new"))
    return sp_streq(rn, "Struct") || sp_streq(rn, "Class") || sp_streq(rn, "Module");
  return sp_streq(cn, "define") && sp_streq(rn, "Data");
}

/* Is node `id` in a block or a lambda of its method or class body? A hook
   (`def self.included(base)`) may run that block with String as self
   (`base.class_eval(&blk)`, `base.instance_exec { ... }`). The block of
   Struct.new, Class.new, Module.new or Data.define has the new class as
   self. */
static int pre_nt_in_block(NodeTable *nt, int id) {
  const int *par = nt_parents(nt);
  for (int p = par ? par[id] : -1; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_LambdaNode) return 1;
    if (pk == NK_BlockNode) return !pre_nt_is_record_ctor(nt, par[p], 0);
    if (pk == NK_DefNode || nt_is_class_or_mod_kind(pk)) return 0;
  }
  return 0;
}

/* Is `leaf` in the sorted name array `set`? */
static int pre_nt_const_assigned(const char **set, int count, const char *leaf) {
  return leaf && count > 0 && bsearch(&leaf, set, (size_t)count, sizeof *set, sp_str_ptr_cmp) != NULL;
}

/* Does the program write a method `lambda`, `proc` or `Proc.new` of its own,
   whose value may be a class? */
static int pre_nt_own_proc_maker(NodeTable *nt) {
  for (int id = 0; id < nt->count; id++) {
    if (nt_int(nt, id, "node_bi", 0) > 0 || nt_file_tier(nt, (int)nt_int(nt, id, "node_file", -1)) == SP_LIB_BUILTIN)
      continue;
    NodeKind k = nt_kind(nt, id);
    const char *mn = NULL;
    if (k == NK_DefNode) {
      mn = nt_str(nt, id, "name");
      int on = nt_ref(nt, id, "receiver");
      const char *rn = on >= 0 ? pre_nt_const_name(nt, on, 1) : NULL;
      if (mn && sp_streq(mn, "new") && rn && sp_streq(rn, "Proc")) return 1;
    }
    else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, id, "new_name");
      mn = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    }
    else if (k == NK_CallNode) {
      int ac = 0, via = 0;
      const int *av = call_args(nt, id, &ac);
      const char *cn = call_sent_name(nt, id, &via);
      if (cn && ac > via && (sp_streq(cn, "define_method") || sp_streq(cn, "alias_method") ||
                             sp_streq(cn, "define_singleton_method")))
        mn = vis_arg_name(nt, av[via]);
    }
    if (mn && (sp_streq(mn, "lambda") || sp_streq(mn, "proc"))) return 1;
  }
  return 0;
}

/* `lambda { }`, `proc { }`, `Kernel.lambda { }` or `Proc.new { }`: a Proc */
static int pre_nt_is_proc_call(NodeTable *nt, int val) {
  if (val < 0 || nt_kind(nt, val) != NK_CallNode) return 0;
  int block = nt_ref(nt, val, "block"), recv = nt_ref(nt, val, "receiver");
  const char *cn = nt_str(nt, val, "name");
  if (!cn || block < 0 || nt_kind(nt, block) != NK_BlockNode) return 0;
  const char *rn = recv >= 0 ? pre_nt_const_name(nt, recv, 1) : NULL;
  if (sp_streq(cn, "lambda") || sp_streq(cn, "proc")) return recv < 0 || (rn && sp_streq(rn, "Kernel"));
  return sp_streq(cn, "new") && rn && sp_streq(rn, "Proc");
}

static int pre_nt_is_nonclass_literal(NodeTable *nt, int val) {
  if (val < 0) return 0;
  switch (nt_kind(nt, val)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
    case NK_TrueNode: case NK_FalseNode: case NK_NilNode: case NK_RegularExpressionNode:
    case NK_LambdaNode:
      return 1;
    default:
      return 0;
  }
}

/* Format a static constant reference (`Foo`, `A::B`, `::A::B`) as `"A::B"`
   and set `*rooted` to 1 when it begins with `::`. Returns 0 if any parent is
   dynamic or the path exceeds `cap`. */
static int pre_nt_const_path_str(NodeTable *nt, int id, char *buf, size_t cap, int *rooted) {
  const char *segs[32];
  int n = 0;
  *rooted = 0;
  while (id >= 0) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_ConstantReadNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || n >= 32) return 0;
      segs[n++] = nm;
      break;
    }
    if (k == NK_ConstantPathNode) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || n >= 32) return 0;
      segs[n++] = nm;
      int par = nt_ref(nt, id, "parent");
      if (par < 0) { *rooted = 1; break; }
      id = par;
      continue;
    }
    return 0;
  }
  if (n == 0) return 0;
  size_t pos = 0;
  for (int i = n - 1; i >= 0; i--) {
    size_t sl = strlen(segs[i]);
    if (pos + (pos ? 2 : 0) + sl + 1 > cap) return 0;
    if (pos) { buf[pos++] = ':'; buf[pos++] = ':'; }
    memcpy(buf + pos, segs[i], sl);
    pos += sl;
  }
  buf[pos] = '\0';
  return 1;
}

/* Build the enclosing class/module namespace of `id` (e.g. `"ActiveSupport"`
   or `""` at top level). If `uncond_only` is set, returns 0 when `id` stands
   under any control flow, def, block, lambda, or singleton class. */
static int pre_nt_enclosing_scope(NodeTable *nt, int id, int uncond_only, char *buf, size_t cap) {
  const int *par = nt_parents(nt);
  if (!par || id < 0 || id >= nt->count) return 0;
  char parts[16][256];
  int np = 0;
  for (int prev = id, p = par[id]; p >= 0; prev = p, p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ProgramNode || pk == NK_StatementsNode) continue;
    if (pk == NK_SingletonClassNode) return 0;
    if (nt_is_class_or_mod_kind(pk) && prev == class_def_body(nt, p)) {
      int cp = class_def_path(nt, p);
      int rooted = 0;
      char pbuf[256];
      if (!pre_nt_const_path_str(nt, cp, pbuf, sizeof pbuf, &rooted)) return 0;
      if (sp_streq(pbuf, "Object") && (rooted || mo_def_is_toplevel(nt, p))) {
        if (rooted) break;
        continue;
      }
      if (np >= 16) return 0;
      snprintf(parts[np++], sizeof parts[0], "%s", pbuf);
      if (rooted) break;
      continue;
    }
    if (uncond_only) return 0;
    if (nt_is_class_or_mod_kind(pk)) return 0;
  }
  size_t pos = 0;
  buf[0] = '\0';
  for (int i = np - 1; i >= 0; i--) {
    size_t sl = strlen(parts[i]);
    if (pos + (pos ? 2 : 0) + sl + 1 > cap) return 0;
    if (pos) { buf[pos++] = ':'; buf[pos++] = ':'; }
    memcpy(buf + pos, parts[i], sl);
    pos += sl;
  }
  buf[pos] = '\0';
  return 1;
}

static int pre_nt_join_path(const char *scope, const char *rel, int rooted, char *buf, size_t cap) {
  size_t rl = strlen(rel);
  if (rooted || !scope || !*scope) {
    if (rl + 1 > cap) return 0;
    memcpy(buf, rel, rl + 1);
    return 1;
  }
  size_t sl = strlen(scope);
  if (sl + 2 + rl + 1 > cap) return 0;
  memcpy(buf, scope, sl);
  buf[sl] = ':'; buf[sl + 1] = ':';
  memcpy(buf + sl + 2, rel, rl + 1);
  return 1;
}

/* Does `path` end in the name of a core op owner, or does any of its
   `::`-separated segments name a constant in `set` (the constants that may
   alias a core op owner)? (`Regexp::MatchLength` is a class that Regexp holds.) */
static int pre_nt_path_has_bad_seg(const char *path, const char **set, int nset) {
  if (!path || !*path) return 1;
  for (const char *p = path; *p; ) {
    const char *sep = strstr(p, "::");
    size_t len = sep ? (size_t)(sep - p) : strlen(p);
    if (len == 0 || len >= 128) return 1;
    if (!sep && sp_pre_is_core_op_owner(p, len)) return 1;
    char seg[128];
    memcpy(seg, p, len);
    seg[len] = '\0';
    if (pre_nt_const_assigned(set, nset, seg)) return 1;
    if (!sep) break;
    p = sep + 2;
  }
  return 0;
}

typedef struct {
  const char *wn;
  char *scope;
  char *lhs;
  char *rhs;
  int rooted;
  int grounded;
} PreNtAlias;

static int pre_nt_str_in_sorted(char *const *arr, int n, const char *s) {
  if (!s || n <= 0) return 0;
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = lo + (hi - lo) / 2;
    int c = strcmp(arr[mid], s);
    if (c == 0) return 1;
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return 0;
}

static int pre_nt_is_declared_head(const char *cand, char *const *roots, int nroots,
                                   const PreNtAlias *aliases, int naliases) {
  if (pre_nt_str_in_sorted(roots, nroots, cand)) return 1;
  for (int i = 0; i < naliases; i++)
    if (aliases[i].lhs && sp_streq(aliases[i].lhs, cand)) return 1;
  return 0;
}

static int pre_nt_alias_rhs_grounded(const PreNtAlias *a, char *const *roots, int nroots,
                                     const PreNtAlias *aliases, int naliases,
                                     const char **set, int nset) {
  char cand[512];
  if (a->rooted) {
    if (pre_nt_path_has_bad_seg(a->rhs, set, nset)) return 0;
    if (pre_nt_str_in_sorted(roots, nroots, a->rhs)) return 1;
    for (int i = 0; i < naliases; i++)
      if (aliases[i].grounded && aliases[i].lhs && sp_streq(aliases[i].lhs, a->rhs)) return 1;
    return 0;
  }
  /* Walk lexical scopes from innermost (`a->scope`) outward to top-level. */
  const char *first_sep = strstr(a->rhs, "::");
  size_t first_len = first_sep ? (size_t)(first_sep - a->rhs) : strlen(a->rhs);
  char scope_buf[512];
  if (snprintf(scope_buf, sizeof scope_buf, "%s", a->scope) >= (int)sizeof scope_buf) return 0;
  for (;;) {
    if (pre_nt_join_path(scope_buf, a->rhs, 0, cand, sizeof cand) &&
        !pre_nt_path_has_bad_seg(cand, set, nset)) {
      if (pre_nt_str_in_sorted(roots, nroots, cand)) return 1;
      for (int i = 0; i < naliases; i++)
        if (aliases[i].grounded && aliases[i].lhs && sp_streq(aliases[i].lhs, cand)) return 1;
    }
    if (!scope_buf[0]) break;
    /* If `scope_buf::first_seg` is declared in this scope, Ruby stops outer lookup there. */
    char head_buf[512];
    if (first_len < sizeof head_buf) {
      char fseg[256];
      if (first_len < sizeof fseg) {
        memcpy(fseg, a->rhs, first_len);
        fseg[first_len] = '\0';
        if (pre_nt_join_path(scope_buf, fseg, 0, head_buf, sizeof head_buf) &&
            pre_nt_is_declared_head(head_buf, roots, nroots, aliases, naliases))
          return 0;
      }
    }
    char *last = NULL;
    for (char *q = scope_buf; (q = strstr(q, "::")) != NULL; q += 2) last = q;
    if (last) *last = '\0';
    else scope_buf[0] = '\0';
  }
  return 0;
}

/* Format a constant write's target path into `rel` (0 if dynamic or too long). */
static int pre_nt_write_target_str(NodeTable *nt, int id, const char *wn, char *rel, size_t cap, int *rooted) {
  int t = nt_ref(nt, id, "target");
  if (t >= 0) return pre_nt_const_path_str(nt, t, rel, cap, rooted);
  *rooted = 0;
  return snprintf(rel, cap, "%s", wn) < (int)cap;
}

/* The constants written by an assignment (`Target = String`, a multiple
   assignment, `||=`) that may alias a core op owner, sorted by name. A
   `class Target` or `module Target` header writes a class of the program, as
   do `Point = Struct.new(...)`, `Class.new`, `Module.new`, `Data.define`,
   pure non-class literals, and constant aliases grounded in a declared
   program class/module (e.g. `HashWithIndifferentAccess = ActiveSupport::HashWithIndifferentAccess`).
   Built once per scan. */
static const char **pre_nt_assigned_consts(NodeTable *nt, int n0, int *count) {
  const char **set = NULL;
  int n = 0, cap = 0;
  char **roots = NULL;
  int nroots = 0, croots = 0;
  PreNtAlias *aliases = NULL;
  int naliases = 0, caliases = 0;
  int own_proc = -1;   /* pre_nt_own_proc_maker, once a Proc is assigned */

  for (int id = 0; id < n0; id++) {
    if (nt_int(nt, id, "node_bi", 0) > 0 || nt_file_tier(nt, (int)nt_int(nt, id, "node_file", -1)) == SP_LIB_BUILTIN)
      continue;
    NodeKind k = nt_kind(nt, id);
    if (nt_is_class_or_mod_kind(k)) {
      char scope[256], rel[256], full[512];
      int rooted = 0;
      if (pre_nt_enclosing_scope(nt, id, 1, scope, sizeof scope) &&
          pre_nt_const_path_str(nt, class_def_path(nt, id), rel, sizeof rel, &rooted) &&
          pre_nt_join_path(scope, rel, rooted, full, sizeof full)) {
        SP_VEC_ENSURE(roots, croots, nroots + 1, 32);
        roots[nroots++] = sp_xstrdup(full);
      }
      continue;
    }
    if (k == NK_CallNode) {
      int ac = 0, via = 0;
      const int *av = call_args(nt, id, &ac);
      const char *nm = call_sent_name(nt, id, &via);
      if (nm && is_const_set_name(nm) && ac > via) {
        const char *cn = vis_arg_name(nt, av[via]);
        int varg = ac > via + 1 ? av[via + 1] : -1;
        if (cn && !pre_nt_is_record_ctor(nt, varg, 1) && !pre_nt_is_nonclass_literal(nt, varg)) {
          SP_VEC_ENSURE(set, cap, n + 1, 16);
          set[n++] = cn;
        }
      }
      continue;
    }
    const char *wn = engine_written(nt, id);
    if (!wn) continue;
    int direct_write = (k == NK_ConstantWriteNode || k == NK_ConstantPathWriteNode ||
                        k == NK_ConstantOrWriteNode || k == NK_ConstantPathOrWriteNode ||
                        k == NK_ConstantAndWriteNode || k == NK_ConstantPathAndWriteNode);
    int val = direct_write ? nt_ref(nt, id, "value") : -1;
    if (direct_write && pre_nt_is_record_ctor(nt, val, 1)) {
      char scope[256], rel[256], full[512];
      int rooted = 0;
      if (pre_nt_enclosing_scope(nt, id, 1, scope, sizeof scope) &&
          pre_nt_write_target_str(nt, id, wn, rel, sizeof rel, &rooted) &&
          pre_nt_join_path(scope, rel, rooted, full, sizeof full)) {
        SP_VEC_ENSURE(roots, croots, nroots + 1, 32);
        roots[nroots++] = sp_xstrdup(full);
      }
      continue;
    }
    if (direct_write && pre_nt_is_nonclass_literal(nt, val)) continue;
    if (direct_write && pre_nt_is_proc_call(nt, val)) {
      if (own_proc < 0) own_proc = pre_nt_own_proc_maker(nt);
      if (!own_proc) continue;
    }
    if (direct_write && val >= 0 && nt_is_const_ref_kind(nt_kind(nt, val))) {
      char scope[256], rhs[256], rel[256], lhs[512];
      int rhs_rooted = 0, lhs_rooted = 0;
      if (pre_nt_const_path_str(nt, val, rhs, sizeof rhs, &rhs_rooted) &&
          pre_nt_enclosing_scope(nt, id, 0, scope, sizeof scope) &&
          pre_nt_write_target_str(nt, id, wn, rel, sizeof rel, &lhs_rooted) &&
          pre_nt_join_path(scope, rel, lhs_rooted, lhs, sizeof lhs)) {
        SP_VEC_ENSURE(aliases, caliases, naliases + 1, 16);
        aliases[naliases++] = (PreNtAlias){ wn, sp_xstrdup(scope), sp_xstrdup(lhs), sp_xstrdup(rhs), rhs_rooted, 0 };
        continue;
      }
    }
    SP_VEC_ENSURE(set, cap, n + 1, 16);
    set[n++] = wn;
  }

  if (nroots > 1) qsort(roots, (size_t)nroots, sizeof *roots, sp_str_ptr_cmp);
  for (;;) {
    if (n > 1) qsort(set, (size_t)n, sizeof *set, sp_str_ptr_cmp);
    for (int i = 0; i < naliases; i++) aliases[i].grounded = 0;
    for (int prog = 1; prog; ) {
      prog = 0;
      for (int i = 0; i < naliases; i++) {
        if (aliases[i].grounded) continue;
        if (pre_nt_const_assigned(set, n, aliases[i].wn)) continue;
        if (pre_nt_path_has_bad_seg(aliases[i].rhs, set, n)) continue;
        if (pre_nt_alias_rhs_grounded(&aliases[i], roots, nroots, aliases, naliases, set, n)) {
          aliases[i].grounded = 1;
          prog = 1;
        }
      }
    }
    int grew = 0;
    for (int i = 0; i < naliases; i++) {
      if (aliases[i].grounded) continue;
      if (!pre_nt_const_assigned(set, n, aliases[i].wn)) {
        SP_VEC_ENSURE(set, cap, n + 1, 16);
        set[n++] = aliases[i].wn;
        grew = 1;
      }
    }
    if (!grew) break;
  }

  for (int i = 0; i < nroots; i++) free(roots[i]);
  free(roots);
  for (int i = 0; i < naliases; i++) {
    free(aliases[i].scope);
    free(aliases[i].lhs);
    free(aliases[i].rhs);
  }
  free(aliases);

  if (n > 1) qsort(set, (size_t)n, sizeof *set, sp_str_ptr_cmp);
  *count = n;
  return set;
}

/* Does a define_method, alias_method, undef_method or remove_method call
   take its name from a variable (from `first`, past the name of a send)?
   A block parameter of a literal list (`[:==].each { |n| ... }`) is one:
   the list is unrolled after this scan. */
static int pre_nt_args_name_var(NodeTable *nt, const int *av, int ac, int first) {
  return ac > first && !vis_arg_name(nt, av[first]);
}

/* Does a class_eval family call take a text with an interpolation
   (`"def #{name}(o) = true"`)? */
static int pre_nt_args_interp(NodeTable *nt, const int *av, int ac, int first) {
  for (int i = first; i < ac; i++) {
    if (nt_kind(nt, av[i]) == NK_InterpolatedStringNode) return 1;
  }
  return 0;
}

/* Is node `id` in a block of a method body, or in a lambda or the block of
   a class_eval family call? A class method of an extended module has the
   extending class as self (`def loosen = [:==].each { |n| define_method(n)
   { ... } }`, called in a reopened String). A block written in a class or
   module body has that class as self. */
static int pre_nt_in_def_block(NodeTable *nt, int id) {
  const int *par = nt_parents(nt);
  int seen = 0;
  for (int p = par ? par[id] : -1; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_LambdaNode) return 1;
    if (pk == NK_BlockNode) {
      int call = par[p];
      if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 1;
      const char *cn = nt_str(nt, call, "name");
      if (cn && is_eval_exec_family(cn)) return 1;
      seen = 1;
      continue;
    }
    if (pk == NK_DefNode) return seen;
    if (nt_is_class_or_mod_kind(pk)) return 0;
  }
  return 0;
}

static int pre_nt_body_only_defs(const NodeTable *nt, int body) {
  if (body < 0) return 1;
  if (nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0; const int *st = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, st[i]) != NK_DefNode) return 0;
  return 1;
}

static void pre_nt_note_const_shadow(PreNtCtx *ctx, const char *cn, int ndefs, int allow_reopen_object) {
  if (!cn) {
    for (int i = 0; i < ndefs; i++) ctx->def_shadowed[i] = 1;
    return;
  }
  if (sp_streq(cn, "RUBY_ENGINE")) ctx->allow_engine = 0;
  else if (sp_streq(cn, "RUBY_PLATFORM")) ctx->allow_platform = 0;
  else if (sp_streq(cn, "RUBY_VERSION")) ctx->allow_version = 0;
  else if (sp_streq(cn, "Object") && !allow_reopen_object) ctx->allow_object = 0;
  else if (sp_streq(cn, "RbConfig")) ctx->allow_rbconfig = 0;
  if (ndefs > 0) {
    int di = sp_pre_define_index(cn, strlen(cn));
    if (di >= 0) ctx->def_shadowed[di] = 1;
  }
}

static void pre_nt_scan_call(NodeTable *nt, int id, PreNtCtx *ctx, int ndefs, const char **assigned, int nassigned) {
  int ac = 0, via = 0;
  const int *av = call_args(nt, id, &ac);
  const char *nm = call_sent_name(nt, id, &via);
  int recv = nt_ref(nt, id, "receiver");
  if (ctx->allow_words && (!nm || is_prepend_name(nm) || is_eval_exec_family(nm) || sp_streq(nm, "refine") ||
      pre_nt_is_method_mutator(nm) || (pre_nt_is_visibility_name(nm) && pre_nt_args_name_folded(nt, av, ac, via))))
    ctx->allow_words = 0;
  if (nm && is_remove_const_name(nm)) ctx->has_remove_const = 1;
  if (nm && sp_pre_is_hash_mutator(nm, strlen(nm)) && pre_nt_is_rbconfig_config(nt, recv, 1))
    ctx->allow_rbconfig = 0;
  if (nm && is_const_set_name(nm))
    pre_nt_note_const_shadow(ctx, ac > via ? vis_arg_name(nt, av[via]) : NULL, ndefs, 0);
  if (!ctx->core_ops_reopened && nm) {
    const char *leaf = NULL;
    int rk = pre_nt_recv_kind(nt, recv, &leaf);
    const char *rn = pre_nt_const_name(nt, recv, 1);
    int owner = rn && pre_nt_is_core_op_owner(rn);
    int maybe_string = rk == 2 || (rk == 1 && leaf && sp_streq(leaf, "String"));
    int mutator = pre_nt_is_method_mutator(nm);
    int evals = is_eval_exec_family(nm);
    /* (`Object.class_eval do ... end` that only defines methods writes them where they can be read) */
    int blk = evals && owner && ac == 0 && (sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval")) ? nt_ref(nt, id, "block") : -1;
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && pre_nt_body_only_defs(nt, nt_ref(nt, blk, "body"))) {
      if (pre_nt_body_redefines_op(nt, nt_ref(nt, blk, "body"), 0)) ctx->core_ops_reopened = 1;
    }
    else if (owner && (mutator || evals)) ctx->core_ops_reopened = 1;
    /* `String.send(:private, :==)`, `base.send(:private, :==)` */
    else if (rk != 0 && pre_nt_is_visibility_name(nm) && pre_nt_args_name_folded(nt, av, ac, via)) ctx->core_ops_reopened = 1;
    /* a module mixed in by `include` or `extend` is behind String, so
       String#== is still String's own; `prepend` into String, or into a
       receiver that may be String, is in front of it */
    else if (is_prepend_name(nm) && maybe_string && pre_nt_prepend_of_module(nt, av, ac, via)) ctx->core_ops_reopened = 1;
    /* (`Target = String`, then `Target.prepend(M)`) */
    else if (is_prepend_name(nm) && rk == 1 && !owner && pre_nt_const_assigned(assigned, nassigned, leaf) &&
             pre_nt_prepend_of_module(nt, av, ac, via)) ctx->core_ops_reopened = 1;
    else if (owner && is_mixin_call(nm)) ctx->core_mixed = 1;
    else if (maybe_string && mutator && pre_nt_args_name_eq(nt, av, ac, via)) ctx->eq_of_string = 1;
    else if (maybe_string && evals && pre_nt_subtree_writes_eq(nt, id, 0)) ctx->eq_of_string = 1;
    /* a constant such as `Target` (`Target = String`) may be String */
    else if (rk == 1 && ((mutator && pre_nt_args_name_eq(nt, av, ac, via)) ||
                         (evals && pre_nt_subtree_writes_eq(nt, id, 0)))) ctx->eq_in_block = 1;
    /* `base.define_method(name)` in a hook, with `name` from a literal
       list, and `base.class_eval "def #{name}(o) = true"` */
    else if (rk != 0 && !owner && ((mutator && pre_nt_args_name_var(nt, av, ac, via)) ||
                                   (evals && pre_nt_args_interp(nt, av, ac, via)))) ctx->eq_in_block = 1;
    /* (`String.send(name, ...)`: a name read at run time) */
    else if (owner && !via && is_send_family(nm))
      ctx->core_ops_reopened = 1;
  } else if (!ctx->core_ops_reopened) {
    const char *cn = nt_str(nt, id, "name");
    const char *rn = pre_nt_const_name(nt, recv, 1);
    if (cn && rn && pre_nt_is_core_op_owner(rn) && is_send_family(cn))
      ctx->core_ops_reopened = 1;   /* (a name read at run time) */
  }
  /* `define_method(name)` with self as the receiver and `name` from a
     literal list, in a block of a method body */
  if (!ctx->eq_in_block && nm && recv < 0 &&
      ((pre_nt_is_method_mutator(nm) && pre_nt_args_name_var(nt, av, ac, via)) ||
       ((sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval") || sp_streq(nm, "instance_eval")) &&
        pre_nt_args_interp(nt, av, ac, via))) &&
      pre_nt_in_def_block(nt, id))
    ctx->eq_in_block = 1;
  /* `alias_method :==, :x` or `prepend M` with self as the receiver, in
     a block */
  if (!ctx->eq_in_block && nm && recv < 0 &&
      ((is_prepend_name(nm) && pre_nt_prepend_of_module(nt, av, ac, via)) ||
       ((pre_nt_is_method_mutator(nm) || pre_nt_is_visibility_name(nm)) &&
        pre_nt_args_name_eq(nt, av, ac, via))) &&
      pre_nt_in_block(nt, id))
    ctx->eq_in_block = 1;
  if (!ctx->core_ops_reopened && is_mixin_call(nm) &&
      (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)) {
    /* `include M` or `self.include M` in the body of a reopened core class */
    const int *par = nt_parents(nt);
    for (int p = par ? par[id] : -1; p >= 0; p = par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk == NK_DefNode) break;
      if (nt_is_class_or_mod_kind(pk)) {
        const char *on = class_def_name(nt, p);
        if (on && pre_nt_is_core_op_owner(on) && mo_def_is_toplevel(nt, p)) {
          if (is_prepend_name(nm) && sp_streq(on, "String")) ctx->core_ops_reopened = 1;
          else ctx->core_mixed = 1;
        }
        /* (`Target = String`, then `class Target; prepend M; end`) */
        else if (on && pre_nt_const_assigned(assigned, nassigned, on)) {
          if (is_prepend_name(nm)) ctx->core_ops_reopened = 1;
          else ctx->core_mixed = 1;
        }
        break;
      }
    }
  }
}

static void pre_nt_scan_ctx(NodeTable *nt, int n0, PreNtCtx *ctx) {
  int ndefs = sp_pre_define_count();
  *ctx = (PreNtCtx){
    .allow_words = !nt->has_cext_decls,
    .allow_engine = 1,
    .allow_platform = sp_pre_target_platform_known(),
    .allow_version = 1,
    .allow_object = 1,
    .allow_rbconfig = 1,
    .def_shadowed = ndefs > 0 ? sp_xcalloc((size_t)ndefs, 1) : NULL,
    .match_hot = pre_nt_match_hot(nt, n0),
  };
  int nassigned = 0;
  const char **assigned = pre_nt_assigned_consts(nt, n0, &nassigned);
  for (int id = 0; id < n0; id++) {
    if (nt_int(nt, id, "node_bi", 0) > 0 || nt_file_tier(nt, (int)nt_int(nt, id, "node_file", -1)) == SP_LIB_BUILTIN)
      continue;
    NodeKind k = nt_kind(nt, id);
    /* A hook can write a method on String through a local or eval text.
       Leave the affix tests to the run time if the source names one. */
    if (!ctx->affix_written && (k == NK_DefNode || k == NK_SymbolNode || k == NK_StringNode)) {
      const char *name = k == NK_DefNode ? nt_str(nt, id, "name") : engine_sym_or_str(nt, id);
      if (name && (strstr(name, "start_with?") || strstr(name, "end_with?"))) ctx->affix_written = 1;
    }
    /* `RbConfig::CONFIG["host_os"] += s`, `||=`, `&&=`, and a target of a
       multiple assignment write the table as its `[]=` does */
    if ((k == NK_IndexOperatorWriteNode || k == NK_IndexAndWriteNode || k == NK_IndexOrWriteNode || k == NK_IndexTargetNode) &&
        pre_nt_is_rbconfig_config(nt, nt_ref(nt, id, "receiver"), 1))
      ctx->allow_rbconfig = 0;
    if (k == NK_CallNode) {
      pre_nt_scan_call(nt, id, ctx, ndefs, assigned, nassigned);
      continue;
    }
    if (ctx->allow_words && nt_is_class_or_mod_kind(k)) {
      const char *cn = class_def_name(nt, id);
      if (cn && (sp_streq(cn, "Array") || sp_streq(cn, "Enumerable"))) ctx->allow_words = 0;
    }
    if (nt_is_class_or_mod_kind(k) && pre_nt_is_core_op_owner(class_def_name(nt, id)) &&
        mo_def_is_toplevel(nt, id)) {
      if (pre_nt_body_redefines_op(nt, class_def_body(nt, id), 0)) ctx->core_ops_reopened = 1;
    }
    /* `Target = String`, then `class Target; def ==(o) ...; end` */
    else if (!ctx->core_ops_reopened && nt_is_class_or_mod_kind(k) && pre_nt_const_assigned(assigned, nassigned, class_def_name(nt, id)) &&
             pre_nt_body_redefines_op(nt, class_def_body(nt, id), 0))
      ctx->core_ops_reopened = 1;
    if (!ctx->eq_in_block && (k == NK_DefNode || k == NK_AliasMethodNode || k == NK_UndefNode)) {
      int eq = 0;
      if (k == NK_DefNode) { const char *n = nt_str(nt, id, "name"); eq = n && sp_streq(n, "==") && nt_ref(nt, id, "receiver") < 0; }
      else if (k == NK_AliasMethodNode) {
        int nn = nt_ref(nt, id, "new_name");
        const char *v = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
        eq = v && sp_streq(v, "==");
      }
      else {
        int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
        for (int i = 0; i < un; i++) { const char *v = nt_str(nt, uv[i], "value"); if (v && sp_streq(v, "==")) eq = 1; }
      }
      if (eq && pre_nt_in_block(nt, id)) ctx->eq_in_block = 1;
    }
    if (nt_int(nt, id, "cli_define", 0)) continue;
    const char *wn = engine_written(nt, id);
    if (!wn) continue;
    pre_nt_note_const_shadow(ctx, wn, ndefs, nt_is_class_or_mod_kind(k));
  }
  /* a hook of the module mixed in may run the block on String, and the
     constant may be String */
  if (ctx->core_mixed && ctx->eq_in_block) ctx->core_ops_reopened = 1;
  if (ctx->core_ops_reopened) ctx->eq_of_string = 0;
  else ctx->core_ops_reopened = ctx->eq_of_string;
  free((void *)assigned);
}

/* `Impl = case when M.on_x? then A else B end` where each condition is fixed: the constant is the class of the
   branch taken, so `class K < Impl` and Impl's own name see the class itself. A condition may call a method of a
   module with no argument whose body is such a test, when the program defines that name once. */

/* What the program says of a name, gathered once: a condition asks by name and goes over no part of the
   program for it. A call standing in a module or class body is filed under that body's name. */
typedef enum {
  PICK_DEF, PICK_UNNAMED,          /* a def of the name; an alias, undef, definer or visibility call naming it */
  PICK_CWRITE, PICK_PWRITE,        /* a constant write of the name, bare or by path */
  PICK_SCOPE,                      /* a module or class body of the name */
  PICK_MIXED,                      /* a constant of the name that extend, include or prepend is given */
  PICK_REACHED,                    /* a definer of a computed name may reach the module of the name */
  PICK_EXTEND, PICK_MODFUNC, PICK_PRIVATE, PICK_PROTECTED,   /* the calls in a body of the name */
} PickKind;
typedef struct {
  const char *name; PickKind kind; const char *arg;   /* arg: what a body's call names, "" for none */
  int node, ord;
  int memo;   /* pick_only_module's result, on a name's first opening: 0 not asked, -1 none, else a node + 1 */
} PickEnt;
/* Where each node stands: its parent, and its place in the order the program runs its bodies */
typedef struct {
  int *par; int *ord; int n, ran;   /* ran: the last place the load order reaches */
  int *load_at; int *file_ret_ord; int nroots;  /* per file root: its LoadNode and earliest top-level return ord */
  PickEnt *ent; int nent, cent;
  int any_unnamed, any_reached;     /* a name nothing says; a definer that may reach any module */
} PickTree;

static void pick_free(PickTree *t) {
  free(t->ord);
  free(t->par);
  free(t->load_at);
  free(t->file_ret_ord);
  free(t->ent);
}

static void pick_walk(NodeTable *nt, PickTree *t, int id, int par, int file_idx, int top_scope, int *next) {
  if (id < 0 || id >= t->n || t->ord[id]) return;
  t->par[id] = par;
  t->ord[id] = ++*next;
  NodeKind k = nt_kind(nt, id);
  if (top_scope && k == NK_ReturnNode && file_idx > 0 && file_idx < t->nroots && !t->file_ret_ord[file_idx])
    t->file_ret_ord[file_idx] = t->ord[id];
  /* (the file a require loads runs where the require stands, the first time) */
  if (k == NK_LoadNode) {
    int f = (int)nt_int(nt, id, "target_file", -1);
    if (f > 0 && f < t->nroots) {
      int r = nt_root(nt, f);
      if (r >= 0 && r < t->n && !t->ord[r]) {
        t->load_at[f] = id;
        pick_walk(nt, t, r, -1, f, 1, next);
      }
    }
  }
  int child_top = top_scope && k != NK_DefNode && k != NK_LambdaNode && k != NK_BlockNode;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch);)
    pick_walk(nt, t, ch, id, file_idx, child_top, next);
}

/* `A::B` as the constant `id` is written, 0 when it is not a plain path */
static int pick_const_text(NodeTable *nt, int id, char *out, size_t cap) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (!nt_is_const_ref_kind(k)) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm) return 0;
  int up = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  if (up < 0) return snprintf(out, cap, "%s", nm) < (int)cap;
  char head[256];
  if (!pick_const_text(nt, up, head, sizeof head)) return 0;
  return snprintf(out, cap, "%s::%s", head, nm) < (int)cap;
}

/* The full name of the module or class body `id` opens */
static int pick_full_name(NodeTable *nt, const PickTree *t, int id, char *out, size_t cap) {
  char own[256], head[256] = "";
  int rooted = 0;
  if (!pre_nt_const_path_str(nt, nt_ref(nt, id, "constant_path"), own, sizeof own, &rooted)) {
    const char *nm = class_def_name(nt, id);
    if (!nm || snprintf(own, sizeof own, "%s", nm) >= (int)sizeof own) return 0;
  }
  if (!rooted) {
    for (int up = t->par[id]; up >= 0; up = t->par[up])
      if (nt_kind(nt, up) == NK_ModuleNode || nt_kind(nt, up) == NK_ClassNode) {
        if (!pick_full_name(nt, t, up, head, sizeof head)) return 0;
        if (sp_streq(head, "Object")) head[0] = 0;   /* (Object's own are the top level's) */
        break;
      }
  }
  return snprintf(out, cap, "%s%s%s", head, *head ? "::" : "", own) < (int)cap;
}

static const char *pick_leaf(const char *full) {
  const char *p = strrchr(full, ':');
  return p ? p + 1 : full;
}

static void pick_put(PickTree *t, const char *name, PickKind kind, const char *arg, int node, int ord) {
  if (!name || !arg) return;
  SP_VEC_ENSURE(t->ent, t->cent, t->nent + 1, 64);
  t->ent[t->nent++] = (PickEnt){ name, kind, arg, node, ord, 0 };
}

static void pick_add(PickTree *t, const char *name, PickKind kind, int node) {
  pick_put(t, name, kind, "", node, node >= 0 && node < t->n ? t->ord[node] : 0);
}

/* The entry against (name, kind, arg, ord) */
static int pick_key_cmp(const PickEnt *x, const char *name, PickKind kind, const char *arg, int ord) {
  int c = strcmp(x->name, name);
  if (c) return c;
  if (x->kind != kind) return (int)x->kind - (int)kind;
  c = strcmp(x->arg, arg);
  return c ? c : x->ord - ord;
}

static int pick_ent_cmp(const void *a, const void *b) {
  const PickEnt *x = a, *y = b;
  int c = pick_key_cmp(x, y->name, y->kind, y->arg, y->ord);
  return c ? c : x->node - y->node;
}

/* The place of the first entry of (name, kind, arg) standing after `after` in the program's order, -1
   when none does */
static int pick_first(const PickTree *t, const char *name, PickKind kind, const char *arg, int after) {
  int lo = 0, hi = t->nent;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (pick_key_cmp(&t->ent[mid], name, kind, arg, after + 1) < 0) lo = mid + 1;
    else hi = mid;
  }
  return lo < t->nent && t->ent[lo].kind == kind && sp_streq(t->ent[lo].name, name) && sp_streq(t->ent[lo].arg, arg)
         ? lo : -1;
}

static int pick_has(const PickTree *t, const char *name, PickKind kind) {
  return name && pick_first(t, name, kind, "", -1) >= 0;
}

/* The one module the program names `leaf`: its full name, 0 when a class, another module or a
   constant write shares the name. The openings are read once. */
static int pick_only_module(NodeTable *nt, const PickTree *t, const char *leaf, char *out, size_t cap) {
  int at = pick_first(t, leaf, PICK_SCOPE, "", -1);
  if (at < 0) return 0;
  if (!t->ent[at].memo) {
    int one = -1;
    char first[256], full[256];
    if (!pick_has(t, leaf, PICK_CWRITE) && !pick_has(t, leaf, PICK_PWRITE))
      for (int i = at; i < t->nent && t->ent[i].kind == PICK_SCOPE && sp_streq(t->ent[i].name, leaf); i++) {
        int id = t->ent[i].node;
        if (nt_kind(nt, id) != NK_ModuleNode || !pick_full_name(nt, t, id, full, sizeof full) ||
            (i > at && !sp_streq(full, first))) { one = -1; break; }
        if (i == at) { memcpy(first, full, sizeof first); one = id; }
      }
    t->ent[at].memo = one < 0 ? -1 : one + 1;
  }
  return t->ent[at].memo > 0 && pick_full_name(nt, t, t->ent[at].memo - 1, out, cap);
}

/* The module the constant `recv` names where it stands (as CRuby looks it up: the bodies around it,
   then the top), 0 when that is not surely the one module of the name */
static int pick_resolve(NodeTable *nt, const PickTree *t, int recv, char *out, size_t cap) {
  char ref[256], want[600];
  if (!pick_const_text(nt, recv, ref, sizeof ref) || !pick_only_module(nt, t, pick_leaf(ref), out, cap)) return 0;
  if (sp_streq(out, ref)) return 1;
  for (int up = t->par[recv]; up >= 0; up = t->par[up]) {
    if (nt_kind(nt, up) != NK_ModuleNode && nt_kind(nt, up) != NK_ClassNode) continue;
    char full[256];
    if (!pick_full_name(nt, t, up, full, sizeof full)) return 0;
    if (snprintf(want, sizeof want, "%s::%s", full, ref) < (int)sizeof want && sp_streq(out, want)) return 1;
  }
  return 0;
}

/* A module named `nm` is on its own singleton chain; one that may be on another's is on any */
static int pick_on_chain(const PickTree *t, const char *nm, const char **name) {
  if (!nm || sp_streq(nm, "Module") || sp_streq(nm, "Object") || sp_streq(nm, "Kernel") ||
      sp_streq(nm, "BasicObject") || pick_has(t, nm, PICK_MIXED)) return 1;
  *name = nm;
  return 2;
}

/* Where the definer call `id` may put a method: 0 on no module's singleton chain, 1 on any, 2 on the
   chain of the one *name. Only a receiver or a body that names a module or class says which. */
static int pick_definer_target(NodeTable *nt, const PickTree *t, int id, const char **name) {
  int recv = nt_ref(nt, id, "receiver");
  while (recv >= 0 && nt_kind(nt, recv) == NK_CallNode && nt_str(nt, recv, "name") &&
         sp_streq(nt_str(nt, recv, "name"), "singleton_class")) recv = nt_ref(nt, recv, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
    if (!nt_is_const_ref_kind(nt_kind(nt, recv))) return 1;
    const char *rn = nt_str(nt, recv, "name");
    if (pick_has(t, rn, PICK_CWRITE)) return 1;
    return pick_on_chain(t, rn, name);
  }
  for (int up = t->par[id]; up >= 0; up = t->par[up]) {
    NodeKind k = nt_kind(nt, up);
    if (k == NK_ModuleNode || k == NK_ClassNode) return pick_on_chain(t, class_def_name(nt, up), name);
    if (k == NK_SingletonClassNode) {
      int of = nt_ref(nt, up, "expression");
      if (of >= 0 && nt_is_const_ref_kind(nt_kind(nt, of))) return pick_on_chain(t, nt_str(nt, of, "name"), name);
      continue;
    }
    if (k == NK_BlockNode && t->par[up] >= 0) {
      int call = t->par[up];
      int br = nt_ref(nt, call, "receiver");
      const char *cn = nt_str(nt, call, "name");
      if (br < 0) continue;
      if (!nt_is_const_ref_kind(nt_kind(nt, br))) {
        /* (`%w[a b].each { define_method(..) }` keeps the body's self; a Module.new block has its own) */
        if (cn && (sp_streq(cn, "each") || sp_streq(cn, "each_with_index") || sp_streq(cn, "times") || sp_streq(cn, "map"))) continue;
        return 1;
      }
      if (cn && is_eval_exec_family(cn)) return pick_on_chain(t, nt_str(nt, br, "name"), name);
      if (cn && sp_streq(cn, "new")) return 1;
    }
  }
  return 0;
}

static int pick_truth(NodeTable *nt, const PickTree *t, int id, const PreNtCtx *ctx, int allow_bare, const char *self_mod, int use, int depth);

/* The names the argument `a` of the visibility, remove or undef call `id` gives */
static void pick_hide(NodeTable *nt, PickTree *t, int a, int id, int depth) {
  const char *s = vis_arg_name(nt, a);
  NodeKind k = nt_kind(nt, a);
  if (s) pick_add(t, s, PICK_UNNAMED, id);
  else if (k == NK_DefNode) pick_add(t, nt_str(nt, a, "name"), PICK_UNNAMED, id);
  else if (k == NK_ArrayNode && depth < 4) {
    int n = 0; const int *el = nt_arr(nt, a, "elements", &n);
    for (int i = 0; i < n; i++) pick_hide(nt, t, el[i], id, depth + 1);
  }
  /* (`private attr_reader :a`: the names the definer is given) */
  else if (k == NK_CallNode && depth < 4 && nt_ref(nt, a, "receiver") < 0 && nt_str(nt, a, "name") &&
           (!strncmp(nt_str(nt, a, "name"), "attr", 4) || sp_streq(nt_str(nt, a, "name"), "define_method") ||
            sp_streq(nt_str(nt, a, "name"), "alias_method"))) {
    int n = 0; const int *av = call_args(nt, a, &n);
    for (int i = 0; i < n; i++) pick_hide(nt, t, av[i], id, depth + 1);
  }
  else t->any_unnamed = 1;
}

/* Gather what pick_only_module and pick_predicate_def ask */
static void pick_index(NodeTable *nt, PickTree *t) {
  int *computed = NULL, ncomputed = 0, ccomputed = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_DefNode) pick_add(t, nt_str(nt, id, "name"), PICK_DEF, id);
    else if (k == NK_ConstantWriteNode) pick_add(t, nt_str(nt, id, "name"), PICK_CWRITE, id);
    else if (k == NK_ConstantPathWriteNode) pick_add(t, nt_str(nt, nt_ref(nt, id, "target"), "name"), PICK_PWRITE, id);
    else if (k == NK_ModuleNode || k == NK_ClassNode) pick_add(t, class_def_name(nt, id), PICK_SCOPE, id);
    else if (k == NK_AliasMethodNode) {
      const char *n = nt_str(nt, nt_ref(nt, id, "new_name"), "value");
      if (!n) t->any_unnamed = 1;
      pick_add(t, n, PICK_UNNAMED, id);
    }
    else if (k == NK_UndefNode) {
      int un = 0; const int *uv = nt_arr(nt, id, "names", &un);
      for (int i = 0; i < un; i++) {
        const char *n = nt_str(nt, uv[i], "value");
        if (!n) t->any_unnamed = 1;
        pick_add(t, n, PICK_UNNAMED, id);
      }
    }
    if (k != NK_CallNode) continue;
    /* a receiverless call standing in a module or class body, filed under the body's name and what it names */
    int body = id < t->n ? t->par[id] : -1;
    int scope = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? t->par[body] : -1;
    const char *word = nt_str(nt, id, "name");
    int in_body = word && nt_ref(nt, id, "receiver") < 0 && scope >= 0 &&
                  (nt_kind(nt, scope) == NK_ModuleNode || nt_kind(nt, scope) == NK_ClassNode) && nt_ref(nt, scope, "body") == body;
    if (in_body && t->ord[id]) {
      int kind = sp_streq(word, "extend") ? PICK_EXTEND : sp_streq(word, "module_function") ? PICK_MODFUNC
               : sp_streq(word, "private") ? PICK_PRIVATE : sp_streq(word, "protected") ? PICK_PROTECTED : -1;
      if (kind >= 0) {
        const char *leaf = class_def_name(nt, scope);
        int wc = 0; const int *wv = call_args(nt, id, &wc);
        if (!wc) pick_add(t, leaf, (PickKind)kind, id);
        for (int i = 0; i < wc; i++) {
          const char *a = nt_kind(nt, wv[i]) == NK_SelfNode ? "self"
                        : nt_is_const_ref_kind(nt_kind(nt, wv[i])) ? nt_str(nt, wv[i], "name") : vis_arg_name(nt, wv[i]);
          pick_put(t, leaf, (PickKind)kind, a, id, t->ord[id]);
        }
      }
    }
    int via = 0, ac = 0; const char *nm = call_sent_name(nt, id, &via);
    const int *av = call_args(nt, id, &ac);
    if (!nm) continue;
    /* a name a visibility, remove or undef call gives, on any receiver, is not asked; a name the run
       gives may be any */
    if (sp_streq(nm, "private") || sp_streq(nm, "protected") || sp_streq(nm, "private_class_method") ||
        sp_streq(nm, "remove_method") || sp_streq(nm, "undef_method")) {
      for (int i = via; i < ac; i++) pick_hide(nt, t, av[i], id, 0);
      continue;
    }
    if (is_mixin_call(nm)) {
      for (int i = via; i < ac; i++)
        if (nt_is_const_ref_kind(nt_kind(nt, av[i]))) pick_add(t, nt_str(nt, av[i], "name"), PICK_MIXED, id);
      continue;
    }
    if (!sp_streq(nm, "define_singleton_method") && !sp_streq(nm, "define_method") && !sp_streq(nm, "alias_method") &&
        !sp_streq(nm, "attr_reader") && !sp_streq(nm, "attr_accessor") && !sp_streq(nm, "attr")) continue;
    /* (a name the run gives, defined where it can reach the module, may be the one asked) */
    int named = sp_streq(nm, "alias_method") ? ac - via : ac > via ? 1 : 0;
    int runs = 0;
    for (int i = via; i < via + named; i++) if (!vis_arg_name(nt, av[i])) runs = 1;
    if (runs && !sp_streq(nm, "attr_reader") && !sp_streq(nm, "attr_accessor") && !sp_streq(nm, "attr")) {
      SP_VEC_ENSURE(computed, ccomputed, ncomputed + 1, 16);
      computed[ncomputed++] = id;
    }
    for (int i = via; i < ac; i++) pick_add(t, vis_arg_name(nt, av[i]), PICK_UNNAMED, id);
  }
  if (t->nent) qsort(t->ent, (size_t)t->nent, sizeof *t->ent, pick_ent_cmp);
  /* (a definer's target is read from the constants and mixins gathered above) */
  const char **reached = ncomputed ? sp_xmalloc(sizeof *reached * (size_t)ncomputed) : NULL;
  int nreached = 0;
  for (int i = 0; i < ncomputed; i++) {
    const char *name = NULL;
    int to = pick_definer_target(nt, t, computed[i], &name);
    if (to == 1) t->any_reached = 1;
    else if (to == 2) reached[nreached++] = name;
  }
  for (int i = 0; i < nreached; i++) pick_add(t, reached[i], PICK_REACHED, -1);
  if (nreached) qsort(t->ent, (size_t)t->nent, sizeof *t->ent, pick_ent_cmp);
  free(reached);
  free(computed);
}

/* Does a call of `kind` naming `arg` ("": naming nothing) stand in the body `body` of the name `leaf`,
   ahead of place `ord_end` (0: anywhere in it)? */
static int pick_body_has(const PickTree *t, const char *leaf, int body, PickKind kind, const char *arg, int ord_end) {
  int at = pick_first(t, leaf, kind, arg, t->ord[body]);
  return at >= 0 && t->par[t->ent[at].node] == body && (!ord_end || t->ent[at].ord < ord_end);
}

/* Has a call of `kind` naming `arg` run by place `ord`, in a body of the name `leaf`? */
static int pick_ran(const PickTree *t, const char *leaf, PickKind kind, const char *arg, int ord) {
  int at = pick_first(t, leaf, kind, arg, -1);
  return at >= 0 && t->ent[at].ord < ord;
}

/* The one `def meth` that M.meth runs where node `use` stands, M the module of full name `full`, or -1
   when the program could mean or make another. */
static int pick_predicate_def(NodeTable *nt, const PickTree *t, const char *full, const char *meth, int use) {
  const char *mod = pick_leaf(full);
  int at = pick_first(t, meth, PICK_DEF, "", -1);
  /* (the one def of the name) */
  if (at < 0 || (at + 1 < t->nent && t->ent[at + 1].kind == PICK_DEF && sp_streq(t->ent[at + 1].name, meth)) || t->any_unnamed || pick_has(t, meth, PICK_UNNAMED) || t->any_reached || pick_has(t, mod, PICK_REACHED))
    return -1;
  int def = t->ent[at].node;
  if (nt_ref(nt, def, "parameters") >= 0 || !t->ord[def] || t->ord[def] > t->ran || t->ord[def] > t->ord[use]) return -1;
  int self_recv = nt_ref(nt, def, "receiver") >= 0;
  if (self_recv && nt_kind(nt, nt_ref(nt, def, "receiver")) != NK_SelfNode) return -1;
  int body = t->par[def];
  int owner = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? t->par[body] : -1;
  if (owner < 0 || nt_kind(nt, owner) != NK_ModuleNode || nt_ref(nt, owner, "body") != body) return -1;
  const char *on = class_def_name(nt, owner);
  char owner_full[256], named[256];
  if (!on || !pick_only_module(nt, t, on, named, sizeof named) || !pick_full_name(nt, t, owner, owner_full, sizeof owner_full))
    return -1;
  if (self_recv) return sp_streq(owner_full, full) ? def : -1;
  /* (a def under a bare `private`; a call that names the method is filed with the unnamed) */
  if (pick_body_has(t, on, body, PICK_PRIVATE, "", t->ord[def]) || pick_body_has(t, on, body, PICK_PROTECTED, "", t->ord[def]))
    return -1;
  int own = sp_streq(owner_full, full);
  /* `extend` of the owner, or for the module's own def `extend self` or `module_function`, in a body of
     the module that has run by the use (the openings of the name are all the one module's) */
  if (pick_ran(t, mod, PICK_EXTEND, on, t->ord[use])) return def;
  if (own && (pick_ran(t, mod, PICK_EXTEND, "self", t->ord[use]) || pick_ran(t, mod, PICK_MODFUNC, meth, t->ord[use]) ||
              (t->ord[owner] <= t->ord[use] && pick_body_has(t, on, body, PICK_MODFUNC, "", t->ord[def])))) return def;
  return -1;
}

/* 1 / 0 for a condition that is fixed, -1 otherwise */
static int pick_truth(NodeTable *nt, const PickTree *t, int id, const PreNtCtx *ctx, int allow_bare, const char *self_mod, int use, int depth) {
  if (id < 0 || depth > 16) return -1;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_AndNode || k == NK_OrNode) {
    int l = pick_truth(nt, t, nt_ref(nt, id, "left"), ctx, allow_bare, self_mod, use, depth + 1);
    if (l < 0 || l == (k == NK_OrNode)) return l;
    return pick_truth(nt, t, nt_ref(nt, id, "right"), ctx, allow_bare, self_mod, use, depth + 1);
  }
  if (k == NK_ParenthesesNode || k == NK_StatementsNode) {
    int body = k == NK_ParenthesesNode ? nt_ref(nt, id, "body") : id, n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    return n == 1 ? pick_truth(nt, t, st[0], ctx, allow_bare, self_mod, use, depth + 1) : -1;
  }
  if (k == NK_CallNode && nt_ref(nt, id, "block") < 0 && !nt_safe_nav(nt, id)) {
    int ac = 0; call_args(nt, id, &ac);
    int recv = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (nm && ac == 0 && recv >= 0 && sp_streq(nm, "!")) {
      int inner = pick_truth(nt, t, recv, ctx, allow_bare, self_mod, use, depth + 1);
      return inner < 0 ? -1 : !inner;
    }
    char named[256];
    const char *mod = recv < 0 || nt_kind(nt, recv) == NK_SelfNode ? self_mod
                    : pick_resolve(nt, t, recv, named, sizeof named) ? named : NULL;
    if (nm && ac == 0 && mod) {
      int def = pick_predicate_def(nt, t, mod, nm, use);
      return def < 0 ? -1 : pick_truth(nt, t, nt_ref(nt, def, "body"), ctx, allow_bare, mod, use, depth + 1);
    }
  }
  int used = 0; Mv v;
  return pre_nt_eval(nt, id, ctx, allow_bare, &v, &used, 0) ? mv_truthy(v) : -1;
}

/* The statements of the branch of the if / case `v` that runs, -1 when a condition is not fixed, -2 for no branch */
static int pick_branch(NodeTable *nt, const PickTree *t, int v, const PreNtCtx *ctx, int allow_bare, int use) {
  if (nt_kind(nt, v) == NK_IfNode) {
    int truth = pick_truth(nt, t, nt_ref(nt, v, "predicate"), ctx, allow_bare, NULL, use, 0);
    if (truth < 0) return -1;
    int live = nt_ref(nt, v, truth ? "statements" : "subsequent");
    if (live < 0) return -2;
    if (nt_kind(nt, live) == NK_ElseNode) live = nt_ref(nt, live, "statements");
    else if (nt_kind(nt, live) == NK_IfNode) return pick_branch(nt, t, live, ctx, allow_bare, use);
    return live < 0 ? -2 : live;
  }
  if (nt_kind(nt, v) != NK_CaseNode || nt_ref(nt, v, "predicate") >= 0) return -1;
  int n = 0; const int *whens = nt_arr(nt, v, "conditions", &n);
  for (int i = 0; i < n; i++) {
    int m = 0; const int *conds = nt_arr(nt, whens[i], "conditions", &m);
    for (int k = 0; k < m; k++) {
      int truth = pick_truth(nt, t, conds[k], ctx, allow_bare, NULL, use, 0);
      if (truth < 0) return -1;
      if (truth) { int live = nt_ref(nt, whens[i], "statements"); return live < 0 ? -2 : live; }
    }
  }
  int other = nt_ref(nt, v, "else_clause");
  int live = other >= 0 ? nt_ref(nt, other, "statements") : -1;
  return live < 0 ? -2 : live;
}

static void pick_make(NodeTable *nt, PickTree *t) {
  t->n = nt->count;
  t->ord = sp_xcalloc((size_t)t->n, sizeof *t->ord);
  t->par = sp_xmalloc(sizeof *t->par * (size_t)t->n);
  for (int i = 0; i < t->n; i++) t->par[i] = -1;
  t->nroots = nt_nroots(nt);
  size_t nr = (size_t)(t->nroots > 0 ? t->nroots : 1);
  t->load_at = sp_xmalloc(sizeof *t->load_at * nr);
  for (size_t i = 0; i < nr; i++) t->load_at[i] = -1;
  t->file_ret_ord = sp_xcalloc(nr, sizeof *t->file_ret_ord);
  int next = 0;
  pick_walk(nt, t, nt_root(nt, 0), -1, 0, 1, &next);
  t->ran = next;
  for (int f = 1; f < t->nroots; f++) pick_walk(nt, t, nt_root(nt, f), -1, f, 1, &next);
  pick_index(nt, t);
}

/* A method guard asks whether the module has the method, irrespective
   of the parameters. Several modules may define a method of the name. */
static int pick_method_guard(Compiler *c, NodeTable *nt, PickTree *t, int pred, EngineAbsIx *ix) {
  if (nt_kind(nt, pred) != NK_DefinedNode) return 0;
  int call = nt_ref(nt, pred, "value");
  if (nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "arguments") >= 0 || nt_ref(nt, call, "block") >= 0) return 0;
  int recv = nt_ref(nt, call, "receiver");
  const char *name = nt_str(nt, call, "name");
  if (!name || recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode || nt_safe_nav(nt, call)) return 0;
  if (nt_int(nt, recv, "root_anchored", 0)) return 0;
  engine_abs_ix_ensure(c, ix);
  if (engine_const_may_alias(nt, nt_str(nt, recv, "name"), ix)) return 0;
  if (!t->ord) pick_make(nt, t);
  char full[256];
  if (t->any_unnamed || t->any_reached || pick_has(t, name, PICK_UNNAMED) ||
      !pick_resolve(nt, t, recv, full, sizeof full) || pick_has(t, pick_leaf(full), PICK_REACHED)) return 0;
  for (int at = pick_first(t, name, PICK_DEF, "", -1); at >= 0 && at < t->nent; at++) {
    const PickEnt *e = &t->ent[at];
    if (e->kind != PICK_DEF || !sp_streq(e->name, name)) break;
    int d = e->node, body = t->par[d];
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode || nt_kind(nt, nt_ref(nt, d, "receiver")) != NK_SelfNode) continue;
    int owner = t->par[body];
    char path[256];
    if (owner < 0 || nt_kind(nt, owner) != NK_ModuleNode || !pick_full_name(nt, t, owner, path, sizeof path) ||
        !sp_streq(path, full)) continue;
    if (elab_point_from(c, d).region == 0 && !elab_point_may(c, d) && !elab_point_partial(c, d) &&
        elab_order(c, d, call) == PROG_BEFORE) return 1;
  }
  return 0;
}

/* The innermost class or module body `id` stands in, -1 at the top level; *code: a block or a method stands between */
static int pick_scope_of(const NodeTable *nt, const PickTree *t, int id, int *code) {
  *code = 0;
  for (int up = t->par[id]; up >= 0; up = t->par[up]) {
    NodeKind k = nt_kind(nt, up);
    if (k == NK_ModuleNode || k == NK_ClassNode) return up;
    if (k == NK_BlockNode || k == NK_LambdaNode || k == NK_DefNode || k == NK_SingletonClassNode) *code = 1;
  }
  return -1;
}
/* May `Object` be another constant than ::Object somewhere: a class or module of the name in a scope, or an assignment? */
static int pick_object_nested(NodeTable *nt, const PickTree *t) {
  char full[256];
  if (pick_has(t, "Object", PICK_CWRITE) || pick_has(t, "Object", PICK_PWRITE)) return 1;
  int at = pick_first(t, "Object", PICK_SCOPE, "", -1);
  for (; at >= 0 && at < t->nent && t->ent[at].kind == PICK_SCOPE && sp_streq(t->ent[at].name, "Object"); at++)
    if (!pick_full_name(nt, t, t->ent[at].node, full, sizeof full) || !sp_streq(full, "Object")) return 1;
  return 0;
}
/* pre_nt_const_path_str, where a `::A` read that was made a plain one is rooted too, and `Object::A` is `::A` (0 where
   a nested Object leaves that open) */
static int pick_path_str(NodeTable *nt, const PickTree *t, int id, char *out, size_t cap, int *rooted) {
  if (!pre_nt_const_path_str(nt, id, out, cap, rooted)) return 0;
  while (nt_kind(nt, id) == NK_ConstantPathNode && nt_ref(nt, id, "parent") >= 0) id = nt_ref(nt, id, "parent");
  if (nt_int(nt, id, "root_anchored", 0)) *rooted = 1;
  if (!strncmp(out, "Object::", 8)) {
    if (!*rooted && pick_object_nested(nt, t)) return 0;
    memmove(out, out + 8, strlen(out + 8) + 1);
    *rooted = 1;
  }
  return 1;
}
/* The constant path a write, a class or a module names, as written */
static int pick_written_text(NodeTable *nt, const PickTree *t, int e, char *out, size_t cap, int *rooted) {
  NodeKind k = nt_kind(nt, e);
  int path = nt_ref(nt, e, k == NK_ModuleNode || k == NK_ClassNode ? "constant_path" : "target");
  *rooted = 0;
  if (path >= 0) return pick_path_str(nt, t, path, out, cap, rooted);
  if (k == NK_ConstantPathTargetNode) {
    const char *nm = nt_str(nt, e, "name");
    int up = nt_ref(nt, e, "parent");
    char head[256];
    if (!nm) return 0;
    if (up < 0) { *rooted = 1; return snprintf(out, cap, "%s", nm) < (int)cap; }
    if (!pick_path_str(nt, t, up, head, sizeof head, rooted)) return 0;
    if (sp_streq(head, "Object") && !*rooted && pick_object_nested(nt, t)) return 0;
    if (sp_streq(head, "Object")) return *rooted = 1, snprintf(out, cap, "%s", nm) < (int)cap;
    return snprintf(out, cap, "%s::%s", head, nm) < (int)cap;
  }
  const char *nm = engine_written(nt, e);
  return nm && snprintf(out, cap, "%s", nm) < (int)cap;
}
/* May the write `e` be to the constant of the full name `full`? The head of a path is looked up from its scope outwards. */
static int pick_write_is(NodeTable *nt, const PickTree *t, int e, const char *full) {
  char text[256], scope[256], name[600];
  int rooted, code;
  if (!pick_written_text(nt, t, e, text, sizeof text, &rooted)) return 1;
  int path = strstr(text, "::") != NULL, up = rooted ? -1 : pick_scope_of(nt, t, e, &code);
  for (; up >= 0; up = pick_scope_of(nt, t, up, &code)) {
    if (!pick_full_name(nt, t, up, scope, sizeof scope)) return 1;
    if (sp_streq(scope, "Object")) break;
    snprintf(name, sizeof name, "%s::%s", scope, text);
    if (sp_streq(name, full)) return 1;
    if (!path) return 0;
  }
  return sp_streq(text, full);
}
/* A search among the ancestors: for the class or module of the full name `owner`, or for a last name of it where !exact */
typedef struct { NodeTable *nt; const PickTree *t; const EngineAbsIx *ix; const char *owner; int exact; } PickKin;
static int pick_may_inherit(const PickKin *k, const char *cls, int depth);
static int pick_ref_inherits(const PickKin *k, int ref, const char *cls, int depth);
static int pick_is_written(const PickKin *k, const char *leaf) {
  int i = ani_first(&k->ix->written_leaf, leaf);
  return i < k->ix->written_leaf.n && sp_streq(k->ix->written_leaf.e[i].name, leaf);
}
/* Does the superclass or the value `v` make a class that brings no constant of the program's: Struct.new, Data.define, a Class.new of no class? */
static int pick_makes_plain(const PickKin *k, int v) {
  NodeTable *nt = k->nt;
  int recv = nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1, argc = 0;
  const char *rn = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) ? nt_str(nt, recv, "name") : NULL, *m = nt_str(nt, v, "name");
  if (!rn || !m || pick_is_written(k, rn)) return 0;
  nt_call_args(nt, v, &argc);
  return (sp_streq(rn, "Struct") && sp_streq(m, "new")) || (sp_streq(rn, "Data") && sp_streq(m, "define")) ||
         (sp_streq(rn, "Class") && sp_streq(m, "new") && !argc);
}
/* May the class that the superclass or value `v` gives be the one searched for, or have it among its ancestors? */
static int pick_value_inherits(const PickKin *k, int v, const char *cls, int depth) {
  NodeTable *nt = k->nt;
  int argc = 0;
  if (depth > 8) return 1;
  if (nt_is_const_ref_kind(nt_kind(nt, v))) return pick_ref_inherits(k, v, cls, depth);
  if (pick_makes_plain(k, v)) return 0;
  int recv = nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
  const char *rn = recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) ? nt_str(nt, recv, "name") : NULL, *m = nt_str(nt, v, "name");
  const int *av = nt_call_args(nt, v, &argc);
  return !(rn && m && sp_streq(rn, "Class") && sp_streq(m, "new") && !pick_is_written(k, rn) && argc == 1 &&
           nt_is_const_ref_kind(nt_kind(nt, av[0])) && !pick_ref_inherits(k, av[0], cls, depth));
}
/* May a class or module whose last name is `leaf` be an ancestor of another? */
static int pick_is_mixed(const PickKin *k, const char *leaf) {
  for (int i = 0; i < k->t->nent; i++) {
    if (k->t->ent[i].kind != PICK_SCOPE || nt_kind(k->nt, k->t->ent[i].node) != NK_ClassNode) continue;
    int sup = nt_ref(k->nt, k->t->ent[i].node, "superclass");
    if (sup < 0 || pick_makes_plain(k, sup)) continue;
    const char *sn = nt_is_const_ref_kind(nt_kind(k->nt, sup)) ? nt_str(k->nt, sup, "name") : NULL;
    if (!sn || sp_streq(sn, leaf) || pick_has(k->t, sn, PICK_CWRITE) || pick_has(k->t, sn, PICK_PWRITE)) return 1;
  }
  if (k->ix->n_opaque_mix) return 1;
  for (int i = 0; i < k->ix->mix_calls.n; i++) {
    const char *mn = k->ix->mix_calls.e[i].name;
    if (sp_streq(mn, leaf) || pick_has(k->t, mn, PICK_CWRITE) || pick_has(k->t, mn, PICK_PWRITE)) return 1;
  }
  return 0;
}
/* May the constant read `ref` be the class or module of the full name `full`? */
static int pick_ref_is(const PickKin *k, int ref, const char *full) {
  NodeTable *nt = k->nt;
  char text[256], scope[256], name[600], head[256], other[256];
  int rooted, code;
  if (!pick_path_str(nt, k->t, ref, text, sizeof text, &rooted)) return 1;
  if (rooted) return sp_streq(text, full);
  size_t hl = strcspn(text, ":");
  snprintf(head, sizeof head, "%.*s", (int)hl, text);
  const ANameIndex *wl = &k->ix->written_leaf;
  /* the scopes outwards, the first that holds the path's head */
  for (int up = pick_scope_of(nt, k->t, ref, &code); up >= 0; up = pick_scope_of(nt, k->t, up, &code)) {
    if (!pick_full_name(nt, k->t, up, scope, sizeof scope)) return 1;
    snprintf(name, sizeof name, "%s::%s", scope, head);
    for (int i = ani_first(wl, head); i < wl->n && sp_streq(wl->e[i].name, head); i++)
      if (pick_write_is(nt, k->t, wl->e[i].v, name))
        return !nt_is_class_or_mod_kind(nt_kind(nt, wl->e[i].v)) || (snprintf(name, sizeof name, "%s::%s", scope, text), sp_streq(name, full));
  }
  if (sp_streq(text, full)) return 1;
  /* (then an ancestor's, or a head that a write gave another name) */
  for (int i = ani_first(wl, head); i < wl->n && sp_streq(wl->e[i].name, head); i++) {
    int w = wl->e[i].v, in = pick_scope_of(nt, k->t, w, &code);
    if (!nt_is_class_or_mod_kind(nt_kind(nt, w))) return 1;
    if (!pick_full_name(nt, k->t, w, other, sizeof other)) return 1;
    if (!strstr(other, "::")) continue;
    if (in < 0 || !class_def_name(nt, in) || pick_is_mixed(k, class_def_name(nt, in))) return 1;
  }
  return 0;
}
/* May the constant read `ref` name the class searched for, or one that has it among its ancestors? */
static int pick_ref_inherits(const PickKin *k, int ref, const char *cls, int depth) {
  const char *leaf = nt_str(k->nt, ref, "name");
  const ANameIndex *wl = &k->ix->written_leaf;
  if (!leaf) return 1;
  for (int i = ani_first(wl, leaf); i < wl->n && sp_streq(wl->e[i].name, leaf); i++) {
    int e = wl->e[i].v;
    char full[256];
    if (!nt_is_class_or_mod_kind(nt_kind(k->nt, e))) {
      int v = nt_ref(k->nt, e, "value");
      if (v < 0 || nt_kind(k->nt, e) == NK_MultiWriteNode || pick_value_inherits(k, v, cls, depth + 1)) return 1;
      continue;
    }
    if (!pick_full_name(k->nt, k->t, e, full, sizeof full)) return 1;
    if (sp_streq(full, cls) || !pick_ref_is(k, ref, full)) continue;
    if (sp_streq(k->exact ? full : pick_leaf(full), k->owner) || pick_may_inherit(k, full, depth + 1)) return 1;
  }
  return 0;
}
/* May the class or module of the full name `cls` have the one searched for among its ancestors? */
static int pick_may_inherit(const PickKin *k, const char *cls, int depth) {
  NodeTable *nt = k->nt;
  const PickTree *t = k->t;
  const EngineAbsIx *ix = k->ix;
  const char *leaf = pick_leaf(cls);
  char full[256];
  if (depth > 8) return 1;
  for (int at = pick_first(t, leaf, PICK_SCOPE, "", -1); at >= 0 && at < t->nent; at++) {
    if (t->ent[at].kind != PICK_SCOPE || !sp_streq(t->ent[at].name, leaf)) break;
    int d = t->ent[at].node, sup = nt_kind(nt, d) == NK_ClassNode ? nt_ref(nt, d, "superclass") : -1;
    if (sup < 0) continue;
    if (pick_full_name(nt, t, d, full, sizeof full) && !sp_streq(full, cls)) continue;
    if (pick_value_inherits(k, sup, cls, depth)) return 1;
  }
  for (int i = 0; i < ix->mix_calls.n + ix->n_opaque_mix; i++) {
    int named = i < ix->mix_calls.n;
    const char *mn = named ? ix->mix_calls.e[i].name : NULL;
    int call = named ? ix->mix_calls.e[i].v : ix->opaque_mix_calls[i - ix->mix_calls.n], code = 0, argc = 0, seen = 0;
    const char *sent = call_sent_name(nt, call, NULL);
    if (sent && sp_streq(sent, "extend")) continue;
    int recv = nt_ref(nt, call, "receiver");
    if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
      const char *rn = nt_str(nt, recv, "name");
      if (rn && !sp_streq(rn, leaf) && !pick_has(t, rn, PICK_CWRITE) && !pick_has(t, rn, PICK_PWRITE)) continue;
      if (rn && sp_streq(rn, leaf) && !pick_ref_is(k, recv, cls)) continue;
    }
    else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      int up = pick_scope_of(nt, t, call, &code);
      if (up < 0 && !code) continue;   /* (into Object, whose own constants come first) */
      if (!code && pick_full_name(nt, t, up, full, sizeof full) && !sp_streq(full, cls)) continue;
    }
    if (!mn) return 1;
    const int *av = nt_call_args(nt, call, &argc);
    for (int a = 0; a < argc; a++) {
      const char *an = nt_is_const_ref_kind(nt_kind(nt, av[a])) ? nt_str(nt, av[a], "name") : NULL;
      if (!an || !sp_streq(an, mn)) continue;
      seen = 1;
      if (pick_ref_inherits(k, av[a], cls, depth)) return 1;
    }
    if (!seen) return 1;
  }
  return 0;
}
/* Does the file that `use` stands in run where the load order has it: is no load on the way there deferred? */
static int pick_file_placed(const NodeTable *nt, const PickTree *t, int use) {
  for (int at = use, hops = 0; hops <= t->nroots; hops++) {
    while (t->par[at] >= 0) at = t->par[at];
    if (at == nt_root(nt, 0)) return 1;
    int f = 1;
    while (f < t->nroots && nt_root(nt, f) != at) f++;
    if (f >= t->nroots || t->load_at[f] < 0 || nt_int(nt, t->load_at[f], "req_deferred", 0)) return 0;
    at = t->load_at[f];
  }
  return 0;
}
/* Does the write `e` run after `use` in each run of the program? */
static int pick_runs_after(const NodeTable *nt, const PickTree *t, int e, int use) {
  if (!t->ord[e] || t->ord[e] <= t->ord[use]) return 0;
  for (int up = t->par[e]; up >= 0; up = t->par[up])
    if (nt_kind(nt, up) == NK_PreExecutionNode) return 0;
  for (int up = t->par[use]; up >= 0; up = t->par[up]) {
    NodeKind k = nt_kind(nt, up);
    if (k != NK_StatementsNode && k != NK_ProgramNode && k != NK_ClassNode && k != NK_ModuleNode && !nt_is_cond_kind(k) &&
        k != NK_ElseNode) return 0;
  }
  return pick_file_placed(nt, t, use);
}
/* Does the assignment `e` leave the truth of a constant whose value is the node `val`: `||=` on a true one, `&&=` on a
   false one, arithmetic on a number? */
static int pick_keeps_truth(const NodeTable *nt, int e, int val) {
  NodeKind k = nt_kind(nt, e), v = nt_kind(nt, val);
  int number = v == NK_IntegerNode || v == NK_FloatNode;
  if (k == NK_ConstantOrWriteNode || k == NK_ConstantPathOrWriteNode)
    return number || v == NK_TrueNode || v == NK_StringNode || v == NK_SymbolNode;
  if (k == NK_ConstantAndWriteNode || k == NK_ConstantPathAndWriteNode) return v == NK_FalseNode || v == NK_NilNode;
  if (k != NK_ConstantOperatorWriteNode && k != NK_ConstantPathOperatorWriteNode) return 0;
  const char *op = nt_str(nt, e, "binary_operator");
  if (!op) op = nt_str(nt, e, "operator");
  return number && op && (sp_streq(op, "+") || sp_streq(op, "-") || sp_streq(op, "*"));
}
/* The read at `id` finds the constant `name` as `full`, w its write (-1: a module or class, the head of a path). May
   another write change what it finds by the time of `use`: one to `full`, or one to a constant that hides it, of a scope
   between or, where `full` is Object's, of an ancestor? bare: the name is looked up from the read's scope. */
static int pick_other_write(NodeTable *nt, const PickTree *t, const EngineAbsIx *ix, int id, int use, const char *name,
                            const char *full, int w, int bare) {
  int code, in = pick_scope_of(nt, t, id, &code);
  for (int wi = ani_first(&ix->written_leaf, name);
       wi < ix->written_leaf.n && sp_streq(ix->written_leaf.e[wi].name, name); wi++) {
    int e = ix->written_leaf.e[wi].v;
    if (e == w || pick_runs_after(nt, t, e, use)) continue;
    if (w >= 0 && t->ord[w] < t->ord[e] && pick_keeps_truth(nt, e, nt_ref(nt, w, "value"))) continue;
    if (pick_write_is(nt, t, e, full)) {
      if (w >= 0 || !nt_is_class_or_mod_kind(nt_kind(nt, e))) return 1;
      continue;
    }
    if (!bare) continue;
    char scope[256], hide[600], text[256];
    int up = in;
    for (; up >= 0; up = pick_scope_of(nt, t, up, &code)) {
      if (!pick_full_name(nt, t, up, scope, sizeof scope)) return 1;
      snprintf(hide, sizeof hide, "%s::%s", scope, name);
      if (sp_streq(hide, full)) break;
      if (pick_write_is(nt, t, e, hide)) return 1;
    }
    if (up >= 0 || in < 0) continue;
    int rooted, own = pick_scope_of(nt, t, e, &code);
    if (!pick_written_text(nt, t, e, text, sizeof text, &rooted)) return 1;
    char *cut = strrchr(text, ':');
    if (cut) cut[-1] = '\0';
    if (!cut && (rooted || own < 0)) continue;
    char owner[256];
    int exact = !cut && pick_full_name(nt, t, own, owner, sizeof owner);
    PickKin k = { nt, t, ix, cut ? pick_leaf(text) : exact ? owner : class_def_name(nt, own), exact };
    if (!k.owner || !pick_full_name(nt, t, in, scope, sizeof scope) || pick_may_inherit(&k, scope, 0)) return 1;
  }
  return 0;
}

static int pick_is_const_set(const EngineAbsIx *ix, const char *name) {
  int i = ani_first(&ix->const_set_names, name);
  return i < ix->const_set_names.n && sp_streq(ix->const_set_names.e[i].name, name);
}
/* May a module on the way to the constant `path` be another by the time of `use`? head: how much of `path` the lookup of
   the read's first name gives, 0 where the read is rooted. */
static int pick_way_changes(NodeTable *nt, const PickTree *t, const EngineAbsIx *ix, int id, int use, const char *path, size_t head) {
  for (const char *end = strstr(path, "::"); end; end = strstr(end + 2, "::")) {
    char part[600];
    size_t n = (size_t)(end - path);
    if (n >= sizeof part) return 1;
    memcpy(part, path, n);
    part[n] = '\0';
    const char *leaf = pick_leaf(part);
    if (pick_is_const_set(ix, leaf) || pick_other_write(nt, t, ix, id, use, leaf, part, -1, n == head)) return 1;
  }
  return 0;
}
/* The names of the bodies around `id` and its own, joined as they are written */
static int pick_written_name(NodeTable *nt, const PickTree *t, int id, char *out, size_t cap) {
  char own[256], head[256] = "";
  int rooted;
  if (!pre_nt_const_path_str(nt, nt_ref(nt, id, "constant_path"), own, sizeof own, &rooted)) {
    const char *nm = class_def_name(nt, id);
    if (!nm || snprintf(own, sizeof own, "%s", nm) >= (int)sizeof own) return 0;
  }
  for (int up = t->par[id]; up >= 0; up = t->par[up])
    if (nt_is_class_or_mod_kind(nt_kind(nt, up))) {
      if (!pick_written_name(nt, t, up, head, sizeof head)) return 0;
      break;
    }
  return snprintf(out, cap, "%s%s%s", head, *head ? "::" : "", own) < (int)cap;
}
/* Is the read `id` spelled as the constant `nm` of the body `owner` is? Another spelling is left to the run time. */
static int pick_spelled_as(NodeTable *nt, const PickTree *t, int id, int owner, const char *nm) {
  char text[256], full[256], scope[256], name[600], want[600];
  int rooted;
  if (!pre_nt_const_path_str(nt, id, text, sizeof text, &rooted)) return 0;
  if (nt_kind(nt, owner) == NK_ProgramNode) return sp_streq(text, nm);
  if (!pick_written_name(nt, t, owner, full, sizeof full)) return 0;
  snprintf(want, sizeof want, "%s::%s", full, nm);
  if (sp_streq(text, want)) return 1;
  for (int up = rooted ? -1 : t->par[id]; up >= 0; up = t->par[up]) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, up))) continue;
    if (!pick_written_name(nt, t, up, scope, sizeof scope)) return 0;
    snprintf(name, sizeof name, "%s::%s", scope, text);
    if (sp_streq(name, want)) return 1;
  }
  return 0;
}

/* The one write of the constant the read `id` finds, run ahead of node `use` with the bodies it stands in; else -1 */
static int pick_const_write(NodeTable *nt, const PickTree *t, const EngineAbsIx *ix, int id, int use) {
  const char *nm = nt_str(nt, id, "name");
  int at = nm ? pick_first(t, nm, PICK_CWRITE, "", -1) : -1;
  if (at < 0 || (at + 1 < t->nent && t->ent[at + 1].kind == PICK_CWRITE && sp_streq(t->ent[at + 1].name, nm)) ||
      pick_has(t, nm, PICK_PWRITE) || pick_has(t, nm, PICK_SCOPE) || ix->has_dyn_const_set || comp_is_wellknown_const(nm)) return -1;
  if (pick_is_const_set(ix, nm)) return -1;
  int w = t->ent[at].node, owner = -1;
  if (!t->ord[w] || t->ord[w] > t->ran || t->ord[w] > t->ord[use]) return -1;
  for (int at2 = w; ; ) {
    if (t->par[at2] < 0) {
      if (at2 == nt_root(nt, 0)) break;
      int fi = -1;
      for (int f = 1; f < t->nroots; f++) if (nt_root(nt, f) == at2) { fi = f; break; }
      if (fi < 0 || t->load_at[fi] < 0) return -1;
      if (t->file_ret_ord[fi] > 0 && t->file_ret_ord[fi] < t->ord[w]) return -1;
      at2 = t->load_at[fi];
      continue;
    }
    int list = t->par[at2], body = nt_kind(nt, list) == NK_StatementsNode ? t->par[list] : -1;
    NodeKind k = body >= 0 ? nt_kind(nt, body) : NK_NONE;
    if (k != NK_ProgramNode && k != NK_ModuleNode && k != NK_ClassNode) return -1;
    if (owner < 0) owner = body;
    at2 = body;
  }
  char full[256], text[256], want[600];
  int rooted;
  if (owner < 0 || !pick_spelled_as(nt, t, id, owner, nm) || !pick_path_str(nt, t, id, text, sizeof text, &rooted)) return -1;
  if (nt_kind(nt, owner) == NK_ProgramNode)
    return sp_streq(text, nm) && !pick_other_write(nt, t, ix, id, use, nm, nm, w, !rooted) ? w : -1;
  if (!pick_full_name(nt, t, owner, full, sizeof full)) return -1;
  size_t fl = strlen(full);
  const char *sep = strstr(text, "::");
  if (!strncmp(text, full, fl) && !strncmp(text + fl, "::", 2) && sp_streq(text + fl + 2, nm)) {
    return pick_other_write(nt, t, ix, id, use, nm, text, w, 0) ||
           pick_way_changes(nt, t, ix, id, use, text, rooted ? 0 : (size_t)(sep - text)) ? -1 : w;
  }
  if (rooted) return -1;
  for (int up = t->par[id]; up >= 0; up = t->par[up]) {
    if (nt_kind(nt, up) != NK_ModuleNode && nt_kind(nt, up) != NK_ClassNode) continue;
    char scope[256];
    if (!pick_full_name(nt, t, up, scope, sizeof scope)) return -1;
    snprintf(want, sizeof want, "%s::%s", scope, text);
    if (!strncmp(want, full, fl) && !strncmp(want + fl, "::", 2) && sp_streq(want + fl + 2, nm)) {
      return pick_other_write(nt, t, ix, id, use, nm, want, w, !sep) ||
             pick_way_changes(nt, t, ix, id, use, want, sep ? strlen(scope) + 2 + (size_t)(sep - text) : 0) ? -1 : w;
    }
  }
  return -1;
}
/* 1 / 0 for a condition that such constants and fixed tests decide, -1 otherwise; *read: a constant was read */
static int pick_guard_truth(Compiler *c, const PickTree *t, EngineAbsIx *ix, const PreNtCtx *ctx, int id, int use, int *read, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (id < 0 || depth > 16) return -1;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_logical_op_kind(k)) {
    int l = pick_guard_truth(c, t, ix, ctx, nt_ref(nt, id, "left"), use, read, depth + 1);
    if (l < 0 || l == (k == NK_OrNode)) return l;
    return pick_guard_truth(c, t, ix, ctx, nt_ref(nt, id, "right"), use, read, depth + 1);
  }
  if (k == NK_ParenthesesNode) {
    int body = nt_ref(nt, id, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    return n == 1 ? pick_guard_truth(c, t, ix, ctx, st[0], use, read, depth + 1) : -1;
  }
  if (k == NK_CallNode && !nt_safe_nav(nt, id) && nt_ref(nt, id, "block") < 0 &&
      nt_name_is(nt, id, SYM_NOT_OP) && nt_ref(nt, id, "arguments") < 0) {
    int in = pick_guard_truth(c, t, ix, ctx, nt_ref(nt, id, "receiver"), use, read, depth + 1);
    return in < 0 ? -1 : !in;
  }
  int used = 0; Mv v;
  if (pre_nt_eval(nt, id, ctx, 1, &v, &used, 0)) return mv_truthy(v);
  if (nt_is_const_ref_kind(k)) {
    int w = pick_const_write(nt, t, ix, id, use);
    if (w < 0) return -1;
    *read = 1;
    return pick_guard_truth(c, t, ix, ctx, nt_ref(nt, w, "value"), w, read, depth + 1);
  }
  int asks = k == NK_DefinedNode ? nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, id, "value")))
           : k == NK_CallNode && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "const_defined?");
  int absent = asks ? engine_absent(c, id, use, ix) : -1;
  return absent < 0 ? -1 : !absent;
}
/* Does a statement of `id` (a condition's arms) define something of the body around it? */
static int pick_arms_define(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_AliasMethodNode || k == NK_UndefNode) return 1;
  if (nt_is_module_body_kind(k) || k == NK_LambdaNode || k == NK_BlockNode) return 0;
  const char *cn = k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 ? nt_str(nt, id, "name") : NULL;
  if (cn && (is_attr_name(cn) || is_alias_method_name(cn) || is_define_method_name(cn) || is_include_name(cn) || is_prepend_name(cn))) return 1;
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) if (pick_arms_define(nt, ch)) return 1;
  return 0;
}
static int desugar_const_guards(Compiler *c, const PreNtCtx *ctx, const unsigned char *in_pat, const unsigned char *in_bo, int n0) {
  NodeTable *nt = (NodeTable *)c->nt;
  PickTree t = {0};
  EngineAbsIx ix = {0};
  int changed = 0;
  if (ctx->has_remove_const || ctx->core_ops_reopened || ctx->core_mixed) return 0;
  for (int id = 0; id < n0; id++) {
    if (!nt_is_cond_kind(nt_kind(nt, id)) || in_pat[id] || in_bo[id]) continue;
    int pred = nt_ref(nt, id, "predicate"), e = pred;
    while (e >= 0 && (nt_is_logical_op_kind(nt_kind(nt, e)) ||
                      (nt_kind(nt, e) == NK_CallNode && !nt_safe_nav(nt, e) && nt_name_is(nt, e, SYM_NOT_OP))))
      e = nt_ref(nt, e, nt_kind(nt, e) == NK_CallNode ? "receiver" : "left");
    if (e < 0 || !nt_is_const_ref_kind(nt_kind(nt, e)) || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0) continue;
    if (!pick_arms_define(nt, nt_ref(nt, id, "statements")) &&
        !pick_arms_define(nt, nt_ref(nt, id, nt_kind(nt, id) == NK_IfNode ? "subsequent" : "else_clause"))) continue;
    if (!t.ord) { pick_make(nt, &t); engine_abs_ix_ensure(c, &ix); }
    if (id >= t.n || !t.ord[id]) continue;
    int up = t.par[id];
    while (up >= 0 && (nt_kind(nt, up) == NK_StatementsNode || nt_kind(nt, up) == NK_ElseNode || nt_is_cond_kind(nt_kind(nt, up)))) up = t.par[up];
    if (up < 0 || (nt_kind(nt, up) != NK_ProgramNode && !nt_is_class_or_mod_kind(nt_kind(nt, up)))) continue;
    int read = 0, truth = pick_guard_truth(c, &t, &ix, ctx, pred, id, &read, 0);
    if (truth < 0 || !read) continue;
    engine_settle_pred(nt, id, pred, truth);
    changed = 1;
  }
  engine_abs_ix_free(&ix);
  pick_free(&t);
  return changed;
}

/* A top-level guard on a module's own predicate. Both the opening
   containing the def and the guard must run in the main statement list. */
static int pick_module_guard(NodeTable *nt, PickTree *t, const PreNtCtx *ctx, int root, int id) {
  int pred = nt_ref(nt, id, "predicate");
  if (pred < 0 || nt_kind(nt, pred) != NK_CallNode || nt_safe_nav(nt, pred) || nt_ref(nt, pred, "block") >= 0 ||
      nt_ref(nt, pred, "arguments") >= 0) return 0;
  int recv = nt_ref(nt, pred, "receiver");
  const char *nm = nt_str(nt, pred, "name");
  if (recv < 0 || nt_kind(nt, recv) != NK_ConstantReadNode || !nm || !strchr(nm, '?')) return 0;
  if (!t->ord) pick_make(nt, t);
  char mod[256];
  if (!pick_resolve(nt, t, recv, mod, sizeof mod)) return 0;
  int def = pick_predicate_def(nt, t, mod, nm, id);
  if (def < 0 || nt_ref(nt, def, "receiver") < 0) return 0;
  int owner = t->par[t->par[def]];   /* pick_predicate_def found the enclosing module */
  if (t->par[owner] != root) return 0;
  int used = 0;
  Mv v;
  if (!pre_nt_eval(nt, nt_ref(nt, def, "body"), ctx, 1, &v, &used, 0) || !used) return 0;
  engine_settle_pred(nt, id, pred, mv_truthy(v));
  engine_prune_dead_branch(nt, id, nt_kind(nt, id), mv_truthy(v));
  return 1;
}

static int desugar_const_picks(NodeTable *nt, const PreNtCtx *ctx, const unsigned char *in_bo, int n0) {
  int changed = 0;
  int root = ctx->has_remove_const || nt->has_cext_decls ? -1 : nt_ref(nt, nt_root(nt, 0), "statements");
  PickTree t = {0};
  if (!ctx->core_ops_reopened) NT_FOREACH_KIND(nt, NK_StatementsNode, body) {
    if (body >= n0) break;
    if (nt_kind(nt, body) != NK_StatementsNode) continue;
    int *nb = NULL, nnb = 0, cnb = 0, taken = 0;   /* the body's new list, and the statements it holds */
    for (int at = 0;; at++) {
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      if (at >= n) break;
      int w = st[at];
      NodeKind wk = nt_kind(nt, w);
      if (body == root && nt_is_cond_kind(wk)) changed |= pick_module_guard(nt, &t, ctx, root, w);
      if (wk != NK_ConstantWriteNode && wk != NK_ConstantPathWriteNode) continue;
      int v = nt_ref(nt, w, "value");
      if (v < 0 || (nt_kind(nt, v) != NK_IfNode && nt_kind(nt, v) != NK_CaseNode)) continue;
      char *dl = NULL; size_t dl_len = 0, dl_cap = 0;
      pre_nt_collect_dead_locals_walk(nt, v, &dl, &dl_len, &dl_cap, 0);
      int has_locals = dl_len > 0;
      free(dl);
      if (has_locals) continue;
      if (!t.ord) pick_make(nt, &t);
      /* follow the branches to the constant, keeping what each runs ahead of it */
      int lists[16], nlists = 0, cur = v, value = -1;
      while (nlists < 16) {
        int live = pick_branch(nt, &t, cur, ctx, !in_bo[body], w);
        if (live < 0 || nt_kind(nt, live) != NK_StatementsNode) break;
        int m = 0; const int *ls = nt_arr(nt, live, "body", &m);
        if (m == 0) break;
        lists[nlists++] = live;
        NodeKind lk = nt_kind(nt, ls[m - 1]);
        if (lk == NK_IfNode || lk == NK_CaseNode) { cur = ls[m - 1]; continue; }
        if (lk == NK_ConstantReadNode || lk == NK_ConstantPathNode) value = ls[m - 1];
        break;
      }
      if (value < 0) continue;
      /* what the branches run stands ahead of the constant's statement */
      for (int i = 0; i < nlists; i++) {
        int m = 0; const int *ls = nt_arr(nt, lists[i], "body", &m);
        for (int k = 0; k < m - 1; k++) {
          while (taken < at) { SP_VEC_ENSURE(nb, cnb, nnb + 1, 16); nb[nnb++] = st[taken++]; }
          SP_VEC_ENSURE(nb, cnb, nnb + 1, 16); nb[nnb++] = ls[k];
        }
      }
      for (int i = 0; i < nlists; i++) nt_node_set_arr(nt, lists[i], "body", NULL, 0);
      nt_node_set_ref(nt, w, "value", value);
      engine_blank(nt, v);
      changed = 1;
    }
    if (nb) {
      int n = 0; const int *st = nt_arr(nt, body, "body", &n);
      while (taken < n) { SP_VEC_ENSURE(nb, cnb, nnb + 1, 16); nb[nnb++] = st[taken++]; }
      nt_node_set_arr(nt, body, "body", nb, nnb);
      free(nb);
    }
  }
  pick_free(&t);
  return changed;
}

/* May the program write a method `name` in some class: a def, an alias, or a call that names it to define it?
   (The defs of builtins/ are Ruby's own.) */
static int engine_method_written(const NodeTable *nt, const char *name) {
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nw;
    if (k == NK_DefNode) nw = nt_str(nt, id, "name");
    else if (k == NK_AliasMethodNode) nw = an_literal_name(nt, nt_ref(nt, id, "new_name"));
    else if (k == NK_CallNode && is_method_naming_call(nt_str(nt, id, "name"))) {
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      nw = ac > 0 ? an_literal_name(nt, av[0]) : NULL;
    }
    else continue;
    if (nw && sp_streq(nw, name) && nt_int(nt, id, "node_bi", 0) <= 0 &&
        nt_file_tier(nt, (int)nt_int(nt, id, "node_file", -1)) != SP_LIB_BUILTIN) return 1;
  }
  return 0;
}
/* May the program replace a comparison of Float? (Integer is a core op owner: pre_nt_scan_ctx reads it.) */
static int engine_float_ops_written(NodeTable *nt) {
  const int *par = nt_parents(nt);
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (nt_is_class_or_mod_kind(k)) {
      const char *cn = class_def_name(nt, id);
      if (cn && sp_streq(cn, "Float") && pre_nt_body_redefines_op(nt, class_def_body(nt, id), 0)) return 1;
    }
    /* `Float.class_eval { ... }`, `Float.prepend M`, `F = Float` */
    else if (k == NK_ConstantReadNode && par && par[id] >= 0 && engine_const(nt, id, "Float")) {
      NodeKind pk = nt_kind(nt, par[id]);
      const char *cn = pk == NK_CallNode && nt_ref(nt, par[id], "receiver") == id ? nt_str(nt, par[id], "name") : NULL;
      if (pk == NK_ConstantWriteNode || (cn && (is_eval_exec_family(cn) || is_prepend_name(cn) || is_send_family(cn) ||
                                                pre_nt_is_method_mutator(cn)))) return 1;
    }
    else if (k == NK_CallNode && par && nt_ref(nt, id, "receiver") < 0 && is_prepend_name(nt_str(nt, id, "name"))) {
      int p = par[id];
      while (p >= 0 && !nt_is_class_or_mod_kind(nt_kind(nt, p))) p = par[p];
      const char *cn = p >= 0 ? class_def_name(nt, p) : NULL;
      if (cn && sp_streq(cn, "Float")) return 1;
    }
  }
  return 0;
}
/* `RUBY_VERSION.to_f` (or to_i) as a number: 1 into *v, or 0. A number literal answers 1 with *lit set. */
static int engine_version_number(const NodeTable *nt, int id, double *v, int *lit) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_FloatNode || k == NK_IntegerNode) {
    const char *t = nt_content(nt, id);
    *lit = 1;
    *v = k == NK_IntegerNode ? (double)nt_int(nt, id, "value", 0) : t ? strtod(t, NULL) : 0;
    return k == NK_IntegerNode ? !nt_str(nt, id, "bigval") : t != NULL;
  }
  const char *nm = k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!nm || !(sp_streq(nm, "to_f") || sp_streq(nm, "to_i")) || nt_ref(nt, id, "arguments") >= 0 || nt_ref(nt, id, "block") >= 0 ||
      !engine_const(nt, nt_ref(nt, id, "receiver"), "RUBY_VERSION") || engine_method_written(nt, nm)) return 0;
  *lit = 0;
  *v = sp_streq(nm, "to_f") ? strtod(SP_RUBY_VERSION, NULL) : (double)strtol(SP_RUBY_VERSION, NULL, 10);
  return 1;
}

/* The comparison `id` is answered here: `truth` stands in its place. */
static void engine_settle(NodeTable *nt, int id, int truth) {
  engine_blank(nt, nt_ref(nt, id, "receiver"));
  engine_blank(nt, nt_ref(nt, id, "arguments"));
  nt_node_reset(nt, id, truth ? "TrueNode" : "FalseNode");
  nt_pass_flag_set(nt, id, NT_PF_ENGINE_CHECK);
}
/* Fold RUBY_ENGINE / RUBY_VERSION / Gem::Version comparisons (including
   value-position expressions outside if/unless), and those of the version
   as a number with a literal (`RUBY_VERSION.to_f < 2.7`). */
static int engine_fold_version_calls(NodeTable *nt, int n0, const unsigned char *in_bo, const PreNtCtx *pctx) {
  if (pctx->core_ops_reopened && !pctx->eq_of_string) return 0;
  int eng = pctx->allow_engine, ver = pctx->allow_version, changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    if (nt_kind(nt, id) != NK_CallNode || in_bo[id]) continue;
    const char *op = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver");
    int args = nt_ref(nt, id, "arguments");
    int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
    if (!op || recv < 0 || ac != 1 || !av) continue;
    double ln, rn;
    int llit, rlit;
    if (ver && !pctx->core_mixed && engine_eval_cmp_op(op, 0, 1) >= 0 && engine_version_number(nt, recv, &ln, &llit) &&
        engine_version_number(nt, av[0], &rn, &rlit) && llit != rlit &&
        !(pctx->eq_of_string && (sp_streq(op, "==") || sp_streq(op, "!="))) && !engine_float_ops_written(nt)) {
      engine_settle(nt, id, engine_eval_cmp_op(op, ln < rn ? -1 : ln > rn, 1));
      changed = 1;
      continue;
    }
    if (pctx->core_ops_reopened) continue;
    int lc = 0, rc = 0, lg = 0, rg = 0;
    const char *l = engine_operand(nt, recv, eng, ver, &lc, &lg);
    const char *r = engine_operand(nt, av[0], eng, ver, &rc, &rg);
    if (!l || !r || lc == rc || rg > lg || (lg && (!engine_numeric(l) || !engine_numeric(r)))) continue;
    if (pctx->core_mixed && (lg || !sp_streq(op, "=="))) continue;
    int cmp = lg ? engine_version_cmp(l, r) : strcmp(l, r);
    int truth = engine_eval_cmp_op(op, cmp, 1);
    if (truth < 0 && !lg && sp_streq(op, "start_with?"))
      truth = strncmp(l, r, strlen(r)) == 0;
    if (truth < 0) continue;
    engine_settle(nt, id, truth);
    changed = 1;
  }
  return changed;
}

/* Drop trailing statements after an engine-settled conditional whose live
   branch unconditionally ends in `return`. */
static int engine_prune_after_return(NodeTable *nt) {
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_StatementsNode, id) {
    if (nt_kind(nt, id) != NK_StatementsNode) continue;
    int n = 0; const int *st = nt_arr(nt, id, "body", &n);
    for (int k = 0; k < n - 1; k++) {
      NodeKind sk = nt_kind(nt, st[k]);
      int pred = nt_is_cond_kind(sk) ? nt_ref(nt, st[k], "predicate") : -1;
      if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) <= 0 || (nt_kind(nt, pred) == NK_TrueNode) != (sk == NK_IfNode)) continue;
      int body = nt_ref(nt, st[k], "statements");
      int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      if (bn == 0 || nt_kind(nt, bb[bn - 1]) != NK_ReturnNode) continue;
      int *keep = sp_xmalloc(sizeof(int) * (size_t)n);
      memcpy(keep, st, sizeof(int) * (size_t)n);
      for (int j = k + 1; j < n; j++) {
        pre_nt_record_dead_locals(nt, id, keep[j]);
        engine_blank(nt, keep[j]);
      }
      nt_node_set_arr(nt, id, "body", keep, k + 1);
      free(keep);
      changed = 1;
      st = nt_arr(nt, id, "body", &n);
    }
  }
  return changed;
}

int desugar_engine_branches(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  int changed = 0;
  unsigned char *in_pat = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  unsigned char *in_bo = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  NT_FOREACH_KIND(nt, NK_InNode, id) {
    if (id >= n0) break;
    int pat = nt_ref(nt, id, "pattern");
    if (pat >= 0 && pat < n0) in_pat[pat] = 1;
  }
  NT_FOREACH_KIND(nt, NK_ClassNode, id) {
    if (id >= n0) break;
    const char *sn = pre_nt_const_name(nt, nt_ref(nt, id, "superclass"), 1);
    if (sn && sp_streq(sn, "BasicObject")) pre_nt_mark_subtree(nt, nt_ref(nt, id, "body"), in_bo, n0);
  }
  PreNtCtx pctx;
  signed char class_name_kept = 0;
  pre_nt_scan_ctx(nt, n0, &pctx);
  if (pre_nt_fold_cli_defined_guards(nt, n0, in_pat, in_bo, &pctx)) {
    changed = 1;
    free(pctx.def_shadowed);
    free((void *)pctx.match_hot);
    pre_nt_scan_ctx(nt, n0, &pctx);
  }
  pctx.class_name_kept = &class_name_kept;
  /* every guard is decided against the load record as the first question
     finds it: a fold rewrites a predicate and moves no statement, and a
     class statement that stands under another guard is not surely run in
     it, so no proof leans on a fold made in this loop */
  elab_hold(c, 1);
  EngineAbsIx abs_ix = { .has_remove_const = pctx.has_remove_const };
  PickTree methods = {0};
  for (int id = 0; id < n0; id++)
    if (nt_is_cond_kind(nt_kind(nt, id)) && !in_pat[id]) {
      int pred = nt_ref(nt, id, "predicate");
      if (pred >= 0 && !pctx.has_remove_const && pick_method_guard(c, nt, &methods, pred, &abs_ix)) {
        engine_settle_pred(nt, id, pred, 1);
        changed = 1;
      }
      else changed |= engine_absent_fold(c, pred, id, &abs_ix);
    }
  free(methods.ord);
  free(methods.par);
  free(methods.ent);
  engine_abs_ix_free(&abs_ix);
  elab_hold(c, 0);
  /* `if false; def m ... end; end`: a condition its literals fix defines
     the method only on its live branch, as CRuby runs the body */
  for (int id = 0; id < n0; id++) {
    if ((!nt_is_cond_kind(nt_kind(nt, id))) || in_pat[id]) continue;
    int pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0 || !literal_cond_has_def(nt, id)) continue;
    int truth = literal_truth(nt, pred);
    if (truth < 0) continue;
    engine_settle_pred(nt, id, pred, truth);
    changed = 1;
  }
  changed |= engine_fold_version_calls(nt, n0, in_bo, &pctx);
  /* Evaluate composite constant predicates in if/unless/ternary/modifier guards
     (RUBY_PLATFORM, RUBY_ENGINE, RUBY_VERSION, -D NAME, defined?, !, &&, ||,
     include?, start_with?, end_with?, ==, !=, <, <=, >, >=). */
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((!nt_is_cond_kind(k)) || in_pat[id]) continue;
    int pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0) continue;
    int used = 0; Mv v;
    if (!pre_nt_eval(nt, pred, &pctx, !in_bo[id], &v, &used, 0) || !used) continue;
    engine_settle_pred(nt, id, pred, mv_truthy(v));
    changed = 1;
  }
  changed |= desugar_const_guards(c, &pctx, in_pat, in_bo, n0);
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if ((!nt_is_cond_kind(k)) || in_pat[id]) continue;
    int pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) <= 0) continue;
    changed |= engine_prune_dead_branch(nt, id, k, nt_kind(nt, pred) == NK_TrueNode);
  }
  changed |= desugar_const_picks(nt, &pctx, in_bo, n0);
  free(pctx.def_shadowed);
  free((void *)pctx.match_hot);
  free(in_pat);
  free(in_bo);
  changed |= engine_prune_after_return(nt);
  /* In a class or module body, or at the top level, a settled engine check
     is spliced away: the live branch's statements take the if's place, so a
     declaration the body scans for (native_lib, native_func, include,
     attr_*), or a `module Kernel` reopening hoisted from the top level, is
     seen where it is written for one engine (#7205, #7204). */
  for (int r = 0; r < nt_nroots(nt); r++)   /* each file's top level */
    changed |= engine_splice_list(nt, nt_ref(nt, nt_root(nt, r), "statements"), 0);
  for (int id = 0; id < nt->count; id++) {
    NodeKind ck = nt_kind(nt, id);
    if (nt_is_module_body_kind(ck))
      changed |= engine_splice_list(nt, nt_ref(nt, id, "body"), 1);
  }
  return changed;
}

/* ---- bare visibility words under a condition, or sent ----
   A bare `private` in a class body holds for the defs after it, and the load record reads the words of a body in
   the order they are written, whichever branch runs. Two passes leave it words it reads right:
   - desugar_vis_section_words, ahead of the engine checks: `send(:private)` ahead of another statement is `private`,
     `c && private` is `if c; private; end`, and a condition that literals and constants holding one fix (`EV == 5 ?
     private : public`) is settled as an engine check is, whose live branch desugar_engine_branches splices into the body;
   - desugar_vis_section_conds, after them: for a condition the run decides, each word writes its number to a local
     of the body, and each def up to the body's next unconditional word is followed by named words under it
     (`private :m if __vissec == 2`), whose visibility the method's cells carry. */

/* Does block blk of call `call` run as the body of a class: a class_eval's, a class builder's? */
static int vsec_block_is_body(const NodeTable *nt, int call, int blk) {
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  return class_eval_block(nt, call) == blk || pre_nt_is_record_ctor(nt, call, 0);
}
/* The class, module or block whose body node id runs in, no def, lambda or other block between; -1 for none */
static int vsec_frame(const NodeTable *nt, const int *par, int id) {
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_module_body_kind(k)) return p;
    if (k == NK_BlockNode) return vsec_block_is_body(nt, par[p], p) ? p : -1;
    if (k == NK_DefNode || k == NK_LambdaNode) return -1;
  }
  return -1;
}
/* Does a statement of body f follow node id, or a loop around id run it ahead of one? A word with none after it opens
   no section. */
static int vsec_followed(const NodeTable *nt, const int *par, int id, int f) {
  for (int p = par[id]; p >= 0 && id != f; id = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    int n = 0; const int *st = k == NK_StatementsNode ? nt_arr(nt, p, "body", &n) : NULL;
    if ((n > 0 && st[n - 1] != id) || k == NK_WhileNode || k == NK_UntilNode || k == NK_BeginNode || k == NK_RescueNode) return 1;
  }
  return 0;
}
/* The names a pass here asks of the program's own methods: a class that has one of its own runs that. (Not an instance
   method of a class, `def send(data)`, which no class object finds, but for one of Object, Module and the like.) */
enum { VSEC_OWN_SEND = 1, VSEC_OWN_WORD = 2 };
static int vsec_own_names(NodeTable *nt) {
  const int *par = nt_parents(nt);
  int own = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *n = NULL;
    if (k == NK_DefNode) n = nt_str(nt, id, "name");
    else if (k == NK_AliasMethodNode && nt_ref(nt, id, "new_name") >= 0) n = nt_str(nt, nt_ref(nt, id, "new_name"), "value");
    int kind = !n ? 0 : is_send_family(n) ? VSEC_OWN_SEND
             : visibility_of_name(n) || is_attr_name(n) || is_define_method_name(n) ? VSEC_OWN_WORD : 0;
    if (!kind || (own & kind)) continue;
    int f = par[id];
    while (f >= 0 && !nt_is_module_body_kind(nt_kind(nt, f))) f = par[f];
    const char *cn = f >= 0 && nt_kind(nt, f) == NK_ClassNode && (k != NK_DefNode || nt_ref(nt, id, "receiver") < 0)
                   ? class_def_name(nt, f) : NULL;
    if (!cn || sp_streq(cn, "Object") || sp_streq(cn, "BasicObject") || sp_streq(cn, "Module") || sp_streq(cn, "Class"))
      own |= kind;
  }
  return own;
}

/* What the conditions are read with, made when the first one is asked: every constant the program writes, with its
   write where there is one alone, and each statement's place in its list */
typedef struct {
  NodeTable *nt;
  const int *par;
  int n0, ready, unsure;   /* unsure: a const_set or remove_const may write any of them */
  PreNtCtx pctx;
  ANameHash names;
  int *node, nnode, cnode;   /* by the index of a name: its one write, -1 for more */
  int *place;
} VsecCtx;
static void vsec_ctx_make(VsecCtx *x) {
  NodeTable *nt = x->nt;
  x->ready = 1;
  pre_nt_scan_ctx(nt, x->n0, &x->pctx);
  x->place = sp_xcalloc((size_t)x->n0, sizeof(int));
  for (int id = 0; id < x->n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_StatementsNode) {
      int n = 0; const int *st = nt_arr(nt, id, "body", &n);
      for (int i = 0; i < n; i++) if (st[i] >= 0 && st[i] < x->n0) x->place[st[i]] = i;
      continue;
    }
    if (k == NK_CallNode) {
      const char *cn = nt_str(nt, id, "name");
      if (cn && (is_remove_const_name(cn) || sp_streq(cn, "const_set"))) x->unsure = 1;
    }
    else if (k == NK_SymbolNode) {   /* (`send(:const_set, ...)`) */
      const char *v = nt_str(nt, id, "value");
      if (v && (is_remove_const_name(v) || sp_streq(v, "const_set"))) x->unsure = 1;
    }
    const char *wn = engine_written(nt, id);
    if (!wn) continue;
    int at = anh_find(&x->names, wn);
    if (at < 0) {
      anh_add(&x->names, wn);
      at = anh_find(&x->names, wn);
      SP_VEC_ENSURE(x->node, x->cnode, at + 1, 16);
      while (x->nnode <= at) x->node[x->nnode++] = -1;
      x->node[at] = id;
    }
    else x->node[at] = -1;
  }
}
static void vsec_ctx_free(VsecCtx *x) {
  if (!x->ready) return;
  free(x->pctx.def_shadowed);
  free((void *)x->pctx.match_hot);
  anh_free(&x->names);
  free(x->node); free(x->place);
}
/* The value a constant read finds: the one write of its name, a literal's, that a list around the read runs ahead of
   it, at a file's top level or in a class or module body; -1 where that is not sure. */
static int vsec_const_value(VsecCtx *x, int id) {
  const NodeTable *nt = x->nt;
  int at = x->unsure ? -1 : anh_find(&x->names, nt_str(nt, id, "name")), w = at >= 0 ? x->node[at] : -1;
  if (w < 0 || nt_kind(nt, w) != NK_ConstantWriteNode) return -1;
  int list = x->par[w], own = list >= 0 && nt_kind(nt, list) == NK_StatementsNode ? x->par[list] : -1;
  NodeKind ok = own >= 0 ? nt_kind(nt, own) : NK_NONE;
  if (ok != NK_ProgramNode && !nt_is_class_or_mod_kind(ok)) return -1;
  int cls = -1, s = id;
  for (; s >= 0 && x->par[s] != list; s = x->par[s])
    if (cls < 0 && nt_is_module_body_kind(nt_kind(nt, s))) cls = s;
  if (s < 0 || x->place[s] <= x->place[w]) return -1;
  /* (a constant of Object's comes after those of the class's ancestors, which only a class of the program's is known
     not to have) */
  int sup = cls >= 0 && ok == NK_ProgramNode && nt_kind(nt, cls) == NK_ClassNode ? nt_ref(nt, cls, "superclass") : -1;
  if (sup >= 0 && (nt_kind(nt, sup) != NK_ConstantReadNode || anh_find(&x->names, nt_str(nt, sup, "name")) < 0)) return -1;
  int v = nt_ref(nt, w, "value");
  if (v >= 0 && nt_kind(nt, v) == NK_CallNode && sp_streq(nt_str(nt, v, "name"), "freeze") && nt_ref(nt, v, "receiver") >= 0 &&
      nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0)
    v = nt_ref(nt, v, "receiver");
  return v;
}
/* The value of condition id where literals and such constants fix it: 1, and the value in *out */
static int vsec_eval(VsecCtx *x, int id, Mv *out, int depth) {
  NodeTable *nt = x->nt;
  if (id < 0 || depth > 64) return 0;
  if (engine_eval_scalar_lit(nt, id, 1, 1, out)) return 1;
  switch (nt_kind(nt, id)) {
    case NK_ConstantReadNode: {
      int v = vsec_const_value(x, id);
      return depth < 64 && v >= 0 && engine_eval_scalar_lit(nt, v, 1, 1, out);
    }
    case NK_ParenthesesNode: {
      int inner = engine_paren_inner(nt, id, NULL);
      return inner >= 0 && vsec_eval(x, inner, out, depth + 1);
    }
    case NK_AndNode: case NK_OrNode:
      if (!vsec_eval(x, nt_ref(nt, id, "left"), out, depth + 1)) return 0;
      return mv_truthy(*out) == (nt_kind(nt, id) == NK_OrNode) || vsec_eval(x, nt_ref(nt, id, "right"), out, depth + 1);
    case NK_CallNode: {
      const char *op = nt_str(nt, id, "name");
      int ac = 0; const int *av = nt_call_args(nt, id, &ac);
      Mv l, r;
      if (!op || nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "receiver") < 0 || ac > 1 || x->pctx.core_ops_reopened ||
          x->pctx.core_mixed || !vsec_eval(x, nt_ref(nt, id, "receiver"), &l, depth + 1)) return 0;
      if (!ac) {
        if (!sp_streq(op, "!")) return 0;
        *out = (Mv){ .k = mv_truthy(l) ? MV_FALSE : MV_TRUE };
        return 1;
      }
      if (!vsec_eval(x, av[0], &r, depth + 1)) return 0;
      int same = l.k == r.k, cmp = same ? 0 : 1;
      if (same && l.k == MV_INT) cmp = l.i < r.i ? -1 : l.i > r.i;
      else if (same && (l.k == MV_STR || l.k == MV_SYM)) cmp = strcmp(l.s, r.s);
      int t = engine_eval_cmp_op(op, cmp, same && (l.k == MV_INT || l.k == MV_STR));
      if (t < 0) return 0;
      *out = (Mv){ .k = t ? MV_TRUE : MV_FALSE };
      return 1;
    }
    default: return 0;
  }
}
/* Is a bare name in the body of a class below BasicObject, where Object's constants are not found? */
static int vsec_in_basic_object(const NodeTable *nt, const int *par, int id) {
  for (int p = par[id]; p >= 0; p = par[p]) {
    int sup = nt_kind(nt, p) == NK_ClassNode ? nt_ref(nt, p, "superclass") : -1;
    const char *sn = sup >= 0 ? pre_nt_const_name((NodeTable *)nt, sup, 1) : NULL;
    if (sn && sp_streq(sn, "BasicObject")) return 1;
  }
  return 0;
}
int desugar_vis_section_words(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, own = -1, changed = 0;
  VsecCtx x = { .nt = nt, .n0 = n0 };
  const int *par = NULL;
  int *conds = NULL, nc = 0, cc = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    int skip = 0, ac = 0, sent = 0;
    if (!an_visibility_word(nt, id)) {
      if (!is_send_family(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) continue;
      const char *w = vis_word_call(nt, id, &skip);
      nt_call_args(nt, id, &ac);
      int rv = nt_ref(nt, id, "receiver");
      if (!w || skip != 1 || ac != 1 || !visibility_of_name(w) || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) continue;
      sent = visibility_of_name(w);
    }
    if (!par) {   /* (the edits below move no node the map is asked of) */
      const int *p0 = nt_parents(nt);
      int *p = sp_xmalloc(sizeof(int) * (size_t)n0);
      memcpy(p, p0, sizeof(int) * (size_t)n0);
      x.par = par = p;
    }
    int f = vsec_frame(nt, par, id);
    if (f < 0 || (sent && !vsec_followed(nt, par, id, f))) continue;
    if (sent) {
      if (own < 0) own = vsec_own_names(nt);
      /* (a class has no module_function: the send raises NoMethodError, a bare word NameError) */
      if ((own & VSEC_OWN_SEND) || (sent == BVIS_MODULE_FUNCTION && nt_kind(nt, f) != NK_ModuleNode)) continue;
      const char *w = nt_name_hold(nt, vis_word_call(nt, id, NULL));
      nt_node_set_ref(nt, id, "arguments", -1);
      nt_node_set_ref(nt, id, "receiver", -1);
      nt_node_set_str(nt, id, "name", w);
      changed = 1;
    }
    /* `c && private`, `c and private` as a statement ahead of another: `if c; private; end` */
    int e = id;
    while (par[e] >= 0 && (nt_kind(nt, par[e]) == NK_ParenthesesNode ||
                           (nt_kind(nt, par[e]) == NK_StatementsNode && par[par[e]] >= 0 && nt_kind(nt, par[par[e]]) == NK_ParenthesesNode)))
      e = par[e];
    int op = par[e], list = op >= 0 && nt_is_logical_op_kind(nt_kind(nt, op)) && nt_ref(nt, op, "right") == e ? par[op] : -1;
    if (list >= 0 && nt_kind(nt, list) == NK_StatementsNode && par[list] == f) {
      int n = 0; const int *st = nt_arr(nt, list, "body", &n);
      if (n > 0 && st[n - 1] != op) {
        int or = nt_kind(nt, op) == NK_OrNode, pred = nt_ref(nt, op, "left");
        nt_node_reset_keep_loc(nt, op, or ? "UnlessNode" : "IfNode");
        nt_node_set_ref(nt, op, "predicate", pred);
        int body = ast_stmts(nt, &e, 1);
        nt_copy_loc(nt, body, e);
        nt_node_set_ref(nt, op, "statements", body);
        changed = 1;
      }
    }
    for (int p = par[id]; p >= 0 && p != f; p = par[p])
      if (nt_is_cond_kind(nt_kind(nt, p))) {
        SP_VEC_ENSURE(conds, cc, nc + 1, 16);
        conds[nc++] = p;
      }
  }
  for (int i = 0; i < nc; i++) {
    int id = conds[i], pred = nt_ref(nt, id, "predicate");
    if (pred < 0 || nt_pass_flag(nt, pred, NT_PF_ENGINE_CHECK) > 0) continue;
    if (!x.ready) vsec_ctx_make(&x);
    Mv v;
    if (vsec_in_basic_object(nt, par, id) || !vsec_eval(&x, pred, &v, 0)) continue;
    engine_settle_pred(nt, id, pred, mv_truthy(v));
    changed = 1;
  }
  vsec_ctx_free(&x);
  free(conds);
  free((void *)par);
  if (nt->count > n0) comp_grow_node_arrays(c);
  return changed;
}

/* What statement `id` of a body holds for desugar_vis_section_conds: words under a condition (*word the last one's
   visibility), and in *bad whether it may also define a method in the section, or holds a word it does not lower. at:
   where id stands (VSEC_*); blk: in an iterator's block, whose words are not the body's. */
enum { VSEC_PLAIN, VSEC_COND, VSEC_VALUE };   /* runs with the body; under a condition; where its value is read */
static void vsec_scan(const NodeTable *nt, int id, int is_class, int at, int blk, int *word, int *bad) {
  if (id < 0 || *bad) return;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_module_body_kind(k) || k == NK_LambdaNode) return;
  if (k == NK_DefNode) { if (nt_ref(nt, id, "receiver") < 0) *bad = 1; return; }
  if (k == NK_CallNode) {
    int v = an_visibility_word(nt, id), used = 0, rv = nt_ref(nt, id, "receiver"), b = nt_ref(nt, id, "block");
    const char *sn = call_sent_name(nt, id, &used);
    if (v == BVIS_MODULE_FUNCTION && is_class) return;   /* (raises, and opens no section) */
    if (v) {
      if (blk) return;
      if (at != VSEC_COND || v == BVIS_MODULE_FUNCTION) *bad = 1;
      *word = v;
      return;
    }
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) {
      if (visibility_of_name(sn)) return;   /* (`private def m`: the word's own) */
      if (sn && (is_attr_name(sn) || is_define_method_name(sn) || sp_streq(sn, "eval"))) { *bad = 1; return; }
    }
    if (b >= 0 && nt_kind(nt, b) == NK_BlockNode) {
      if (vsec_block_is_body(nt, id, b)) return;
      vsec_scan(nt, nt_ref(nt, b, "body"), is_class, VSEC_COND, 1, word, bad);
      vsec_scan(nt, rv, is_class, VSEC_VALUE, blk, word, bad);
      vsec_scan(nt, nt_ref(nt, id, "arguments"), is_class, VSEC_VALUE, blk, word, bad);
      return;
    }
  }
  int in = at == VSEC_VALUE ? VSEC_VALUE : VSEC_COND;
  if (nt_is_cond_kind(k)) {   /* (in the order written) */
    vsec_scan(nt, nt_ref(nt, id, "predicate"), is_class, VSEC_VALUE, blk, word, bad);
    vsec_scan(nt, nt_ref(nt, id, "statements"), is_class, in, blk, word, bad);
    vsec_scan(nt, nt_ref(nt, id, k == NK_IfNode ? "subsequent" : "else_clause"), is_class, in, blk, word, bad);
    return;
  }
  if (nt_is_logical_op_kind(k)) {
    vsec_scan(nt, nt_ref(nt, id, "left"), is_class, VSEC_VALUE, blk, word, bad);
    vsec_scan(nt, nt_ref(nt, id, "right"), is_class, in, blk, word, bad);
    return;
  }
  switch (k) {
    case NK_StatementsNode: case NK_ParenthesesNode: in = at; break;
    case NK_BeginNode: if (nt_ref(nt, id, "rescue_clause") < 0) in = at; break;
    case NK_ElseNode: case NK_CaseNode: case NK_WhenNode: case NK_RescueNode: case NK_RescueModifierNode:
    case NK_WhileNode: case NK_UntilNode: break;
    default: in = VSEC_VALUE; break;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) vsec_scan(nt, _ch, is_class, in, blk, word, bad); }
}
/* The section words of a statement vsec_scan passed, each a write of its number to local `var`; their set, by bit */
static int vsec_lower_words(NodeTable *nt, int id, const char *var) {
  NodeKind k = nt_kind(nt, id);
  if (id < 0 || nt_is_module_body_kind(k) || k == NK_LambdaNode || k == NK_DefNode || k == NK_BlockNode) return 0;
  int v = an_visibility_word(nt, id), set = 0;
  if (v == BVIS_MODULE_FUNCTION) return 0;
  if (v) {
    nt_node_reset_keep_loc(nt, id, "LocalVariableWriteNode");
    nt_node_set_str(nt, id, "name", var);
    nt_node_set_int(nt, id, "depth", 0);
    int n = nt_new_int(nt, v);
    nt_copy_loc(nt, n, id);
    nt_node_set_ref(nt, id, "value", n);
    return 1 << v;
  }
  int nch = 0, cch = 0, *ch = NULL, one;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &one); ) {   /* (the writes add nodes) */
    SP_VEC_ENSURE(ch, cch, nch + 1, 8);
    ch[nch++] = one;
  }
  for (int i = 0; i < nch; i++) set |= vsec_lower_words(nt, ch[i], var);
  free(ch);
  return set;
}
typedef struct { int *v, n, cap; } VsecList;
static void vsec_push(VsecList *l, int id) {
  SP_VEC_ENSURE(l->v, l->cap, l->n + 1, 16);
  l->v[l->n++] = id;
}
/* `<word> :name if var == <word's number>` after a def at `like` */
static void vsec_push_word(NodeTable *nt, VsecList *out, int like, const char *var, int v, const char *name) {
  int base = nt->count, sym = ast_sym(nt, name), num = nt_new_int(nt, v), ifn = nt_new_node(nt, "IfNode");
  int w = ast_call_args(nt, -1, v == BVIS_PRIVATE ? "private" : v == BVIS_PROTECTED ? "protected" : "public", &sym, 1);
  int eq = ast_call_args(nt, ast_lvar_read(nt, var), "==", &num, 1);
  nt_mark_builtin_call(nt, eq);
  nt_node_set_ref(nt, ifn, "predicate", eq);
  nt_node_set_ref(nt, ifn, "statements", ast_stmts(nt, &w, 1));
  for (int i = base; i < nt->count; i++) nt_copy_loc(nt, i, like);
  vsec_push(out, ifn);
}
/* What a section makes of a direct statement of the body: a def or define_method of a literal name (1, *name), an attr
   of literal names (2), an alias (3, *name the new one), nothing for vsec_scan to find (0) */
static int vsec_def_form(const NodeTable *nt, int st, const char **name) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_AliasMethodNode) {
    int nn = nt_ref(nt, st, "new_name");
    *name = nn >= 0 ? vis_arg_name(nt, nn) : NULL;
    return *name ? 3 : 0;
  }
  if (k == NK_DefNode && nt_ref(nt, st, "receiver") < 0) { *name = nt_str(nt, st, "name"); return *name != NULL; }
  const char *cn = k == NK_CallNode && nt_ref(nt, st, "receiver") < 0 ? nt_str(nt, st, "name") : NULL;
  int ac = 0; const int *av = cn ? nt_call_args(nt, st, &ac) : NULL;
  if (!cn || ac < 1) return 0;
  if (is_alias_method_name(cn)) { *name = ac == 2 ? vis_arg_name(nt, av[0]) : NULL; return *name ? 3 : 0; }
  if (is_define_method_name(cn)) { *name = vis_arg_name(nt, av[0]); return *name != NULL; }
  if (!is_attr_name(cn) || nt_ref(nt, st, "block") >= 0) return 0;
  for (int i = 0; i < ac; i++) if (!vis_arg_name(nt, av[i])) return 0;
  return 2;
}
/* The name alias statement st takes its method from; NULL for one that is no literal */
static const char *vsec_alias_old(const NodeTable *nt, int st) {
  int ac = 0, on = nt_kind(nt, st) == NK_AliasMethodNode ? nt_ref(nt, st, "old_name") : -1;
  if (on < 0 && nt_kind(nt, st) == NK_CallNode) { const int *av = nt_call_args(nt, st, &ac); on = ac == 2 ? av[1] : -1; }
  return on >= 0 ? vis_arg_name(nt, on) : NULL;
}
static int vsec_body(Compiler *c, int body, int is_class, int *own) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = 0; const int *st0 = nt_arr(nt, body, "body", &n);
  int any = 0;
  for (int i = 0; i + 1 < n && !any; i++) {
    int word = 0, bad = 0;
    const char *nm;
    if (an_visibility_word(nt, st0[i]) || vsec_def_form(nt, st0[i], &nm)) continue;
    vsec_scan(nt, st0[i], is_class, VSEC_PLAIN, 0, &word, &bad);
    any = word && !bad;
  }
  if (!any) return 0;
  if (*own < 0) *own = vsec_own_names(nt);
  if (*own & VSEC_OWN_WORD) return 0;
  int *st = sp_xmalloc(sizeof(int) * (size_t)n), changed = 0;
  memcpy(st, st0, sizeof(int) * (size_t)n);
  VsecList out = {0};
  int sec = BVIS_PUBLIC;
  for (int i = 0; i < n; ) {
    /* st[i..e): the statements up to the next unconditional word */
    int e = i, first = -1, bad = 0, defs = 0;
    for (; e < n && !an_visibility_word(nt, st[e]); e++) {
      const char *nm;
      int word = 0;
      if (vsec_def_form(nt, st[e], &nm)) { defs |= first >= 0; continue; }
      vsec_scan(nt, st[e], is_class, VSEC_PLAIN, 0, &word, &bad);
      if (word && first < 0) { first = e; if (bad) break; }
      if (first < 0) bad = 0;   /* (a def ahead of the first conditional word has the section it is written in) */
    }
    while (e < n && !an_visibility_word(nt, st[e])) e++;
    if (first < 0 || bad || !defs || sec == BVIS_MODULE_FUNCTION) {
      for (; i < e; i++) vsec_push(&out, st[i]);
    }
    else {
      char var[128];
      snprintf(var, sizeof var, "__vissec_%s", comp_node_tag(c, st[first]));
      for (; i < first; i++) vsec_push(&out, st[i]);
      ANameHash made = {0};   /* (the methods made since the last word: an alias of one has its visibility) */
      int w0 = ast_lvar_write(nt, var, nt_new_int(nt, sec)), set = 1 << sec, last = sec;
      nt_copy_loc(nt, w0, st[first]);
      nt_copy_loc(nt, nt_ref(nt, w0, "value"), st[first]);
      vsec_push(&out, w0);
      for (; i < e; i++) {
        const char *nm = NULL;
        int form = vsec_def_form(nt, st[i], &nm), word = 0, b2 = 0, ac = 0;
        if (!form) {
          vsec_scan(nt, st[i], is_class, VSEC_PLAIN, 0, &word, &b2);
          if (word && i < n - 1) { set |= vsec_lower_words(nt, st[i], var); last = word; anh_free(&made); memset(&made, 0, sizeof made); }
          vsec_push(&out, st[i]);
          continue;
        }
        if (form == 3) {
          const char *old = vsec_alias_old(nt, st[i]);
          if (!old || !anh_has(&made, old)) { vsec_push(&out, st[i]); continue; }
        }
        /* an attr as the defs it makes, whose visibility the cells hold */
        const char *names[2] = { NULL, NULL };
        const char *cn = form == 2 ? nt_str(nt, st[i], "name") : NULL;
        int rd = cn && (is_attr_decl_reader(cn) || sp_streq(cn, "attr")), wr = cn && is_attr_decl_writer(cn);
        if (form == 2) nt_call_args(nt, st[i], &ac); else ac = 1;
        for (int a = 0; a < ac; a++) {
          names[0] = names[1] = NULL;
          if (form != 2) { vsec_push(&out, st[i]); names[0] = nt_name_hold(nt, nm); }
          else {
            int an = 0;
            const char *base = nt_name_hold(nt, vis_arg_name(nt, nt_call_args(nt, st[i], &an)[a]));
            for (int q = 0; q < 2; q++) {
              if (!(q ? wr : rd)) continue;
              int d = attr_as_def(nt, st[i], base, q);
              if (d < 0) continue;
              names[q] = nt_name_hold(nt, nt_str(nt, d, "name"));
              vsec_push(&out, d);
            }
          }
          /* (the reflection lists read a method's last word: the one the body's last word says) */
          for (int q = 0; q < 2; q++) {
            if (!names[q] || is_implicitly_private_name(names[q])) continue;
            anh_add(&made, names[q]);
            for (int v = BVIS_MODULE_FUNCTION + 1; v < 8; v++)
              if ((set & (1 << v)) && v != last && v != sec) vsec_push_word(nt, &out, st[i], var, v, names[q]);
            if (set != 1 << last) vsec_push_word(nt, &out, st[i], var, last, names[q]);
          }
        }
      }
      anh_free(&made);
      changed = 1;
    }
    if (e < n) { sec = an_visibility_word(nt, st[e]); if (sec == BVIS_MODULE_FUNCTION && is_class) sec = BVIS_PUBLIC; vsec_push(&out, st[e]); }
    i = e + 1;
  }
  if (changed) nt_node_set_arr(nt, body, "body", out.v, out.n);
  free(out.v); free(st);
  return changed;
}
int desugar_vis_section_conds(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, own = -1, words = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    if (an_visibility_word(nt, id) != 0) { words = 1; break; }
  }
  if (!words) return 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    int body = -1, is_class = k == NK_ClassNode || k == NK_SingletonClassNode;
    if (nt_is_module_body_kind(k)) body = nt_ref(nt, id, "body");
    else if (k == NK_CallNode) {
      int b = nt_ref(nt, id, "block");
      if (b >= 0 && nt_kind(nt, b) == NK_BlockNode && vsec_block_is_body(nt, id, b)) body = nt_ref(nt, b, "body");
    }
    if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) changed |= vsec_body(c, body, is_class, &own);
  }
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

static int engine_only_top(NodeTable *nt, const char *name, const EngineAbsIx *ix) {
  for (int i = ani_first(&ix->written, name); i < ix->written.n && sp_streq(ix->written.e[i].name, name); i++)
    if (engine_lexically_nested(nt, ix->written.e[i].v)) return 0;
  return 1;
}
static int engine_order_before(Compiler *c, int id, int at, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  int o = elab_order(c, id, at), root = at, sites = 0;
  if (o != PROG_UNKNOWN || depth > 8) return o == PROG_BEFORE;
  const int *par = nt_parents(nt);
  while (par[root] >= 0) root = par[root];
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    int f = nt_int(nt, ld, "target_file", -1);
    if (f < 0 || f >= nt_nroots(nt) || nt_root(nt, f) != root) continue;
    if (!engine_order_before(c, id, ld, depth + 1)) return 0;
    sites++;
  }
  return sites > 0;
}
static int engine_surely_ran(Compiler *c, int id, int at, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  int root = id;
  for (int p = par[id]; p >= 0; root = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k != NK_StatementsNode && k != NK_ProgramNode && !nt_is_class_or_mod_kind(k) &&
        !(nt_kind(nt, root) == NK_LoadNode && k == NK_CallNode)) return 0;
  }
  if (depth > 8 || nt_kind(nt, root) != NK_ProgramNode || elab_order(c, id, at) == PROG_AFTER) return 0;
  if (nt_root(nt, 0) == root) return engine_order_before(c, id, at, 0);
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    int f = nt_int(nt, ld, "target_file", -1);
    if (f > 0 && f < nt_nroots(nt) && nt_root(nt, f) == root && engine_surely_ran(c, ld, at, depth + 1)) return 1;
  }
  return 0;
}
/* Keep the class binding until a method loads the file assigning K.
   Redirect value reads to a private slot once the assignment runs. */
#define CLA_PATH 256
/* the path a constant reference writes. *anchored: from the top level (`::A::B`) */
static int cla_ref_path(NodeTable *nt, int id, char *out, size_t n, int *anchored) {
  const char *nm = id >= 0 ? nt_str(nt, id, "name") : NULL;
  if (!nm || !nt_is_const_ref_kind(nt_kind(nt, id))) return 0;
  int up = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  if (up < 0) {
    *anchored = nt_kind(nt, id) == NK_ConstantPathNode || nt_int(nt, id, "root_anchored", 0);
    return snprintf(out, n, "%s", nm) < (int)n;
  }
  char at[CLA_PATH];
  return cla_ref_path(nt, up, at, sizeof at, anchored) && snprintf(out, n, "%s::%s", at, nm) < (int)n;
}
/* the path of the class or module body around `id`, "" at the top level; *hdr is its header */
static int cla_opens(NodeTable *nt, int h, char *out, size_t n);
static int cla_cref(NodeTable *nt, int id, char *out, size_t n, int *hdr) {
  const int *par = nt_parents(nt);
  int prev = id, h = par[id];
  while (h >= 0 && !(nt_is_class_or_mod_kind(nt_kind(nt, h)) && class_def_body(nt, h) == prev)) prev = h, h = par[h];
  *hdr = h;
  *out = 0;
  return h < 0 || cla_opens(nt, h, out, n);
}
/* the path of the class or module header `h` opens. 0 where the text does not tell it */
static int cla_opens(NodeTable *nt, int h, char *out, size_t n) {
  char up[CLA_PATH], own[CLA_PATH];
  int anchored = 0, over;
  if (!cla_cref(nt, h, up, sizeof up, &over) || !cla_ref_path(nt, nt_ref(nt, h, "constant_path"), own, sizeof own, &anchored)) return 0;
  if (*up && !anchored && strstr(own, "::")) return 0;   /* (whose A a `class A::B` opens is not looked for) */
  return snprintf(out, n, "%s%s%s", anchored ? "" : up, *up && !anchored ? "::" : "", own) < (int)n;
}
/* the module a constant's write or a header gives its name in */
static int cla_owner(NodeTable *nt, int id, char *out, size_t n) {
  int hdr;
  if (nt_kind(nt, id) == NK_ConstantWriteNode) return cla_cref(nt, id, out, n, &hdr);
  if (!nt_is_class_or_mod_kind(nt_kind(nt, id)) || !cla_opens(nt, id, out, n)) return 0;
  char *l = strrchr(out, ':');
  if (l) l[-1] = 0; else *out = 0;
  return 1;
}
/* Is every load of the file `id` stands in one a method makes? */
static int cla_late_file(NodeTable *nt, int id) {
  const int *par = nt_parents(nt);
  int root = id, loads = 0;
  while (par[root] >= 0) root = par[root];
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    int f = nt_int(nt, ld, "target_file", -1), p = ld;
    if (f < 0 || f >= nt_nroots(nt) || nt_root(nt, f) != root) continue;
    while (p >= 0 && nt_kind(nt, p) != NK_DefNode) p = par[p];
    if (p < 0) return 0;
    loads++;
  }
  return loads > 0;
}
/* Does statement `id` remove constant `leaf` of the body it stands in, by itself or in a begin with nothing else? The call. */
static int cla_removal(NodeTable *nt, int id, const char *leaf) {
  if (nt_kind(nt, id) == NK_BeginNode) {
    int n = 0, st = nt_ref(nt, id, "statements");
    const int *s = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    return n == 1 && nt_ref(nt, id, "ensure_clause") < 0 && nt_ref(nt, id, "else_clause") < 0 ? cla_removal(nt, s[0], leaf) : -1;
  }
  int via = 0, n = 0, r = nt_ref(nt, id, "receiver");
  if (nt_kind(nt, id) != NK_CallNode || !is_remove_const_name(call_sent_name(nt, id, &via))) return -1;
  if ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || nt_ref(nt, id, "block") >= 0) return -1;
  const int *av = nt_call_args(nt, id, &n);
  return n == via + 1 && sp_streq(sym_or_str_literal(nt, av[via]), leaf) ? id : -1;
}
/* Does constant reference `id` find the K of module `own`? others: the K of other modules, by their paths */
static int cla_finds(NodeTable *nt, int id, const char *own, char (*others)[CLA_PATH], int nothers, const EngineAbsIx *ix) {
  char at[CLA_PATH];
  int anchored = 0, hdr = -1;
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    int up = nt_ref(nt, id, "parent");
    if (up < 0 || !cla_ref_path(nt, up, at, sizeof at, &anchored) || !sp_streq(at, own)) return 0;
    if (anchored || !engine_lexically_nested(nt, id)) return 1;
    char *top = strstr(at, "::");
    if (top) *top = 0;
    return engine_only_top(nt, at, ix);
  }
  if (nt_kind(nt, id) != NK_ConstantReadNode || nt_int(nt, id, "root_anchored", 0)) return 0;
  for (int from = id; cla_cref(nt, from, at, sizeof at, &hdr) && hdr >= 0; from = hdr) {
    if (sp_streq(at, own)) return 1;
    for (int i = 0; i < nothers; i++) if (sp_streq(at, others[i])) return 0;
  }
  return 0;
}
static int cla_names_class(NodeTable *nt, int id) {
  int p = nt_parents(nt)[id];
  if (p < 0) return 0;
  if (nt_kind(nt, p) == NK_ArgumentsNode) {
    int call = nt_parents(nt)[p], r = call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_ref(nt, call, "receiver") : -1;
    return r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) && sp_streq(nt_str(nt, r, "name"), "Class") &&
           sp_streq(nt_str(nt, call, "name"), "new");
  }
  if (nt_kind(nt, p) == NK_AssocNode && (p = nt_parents(nt)[p]) < 0) return 0;
  NodeKind pk = nt_kind(nt, p);
  return pk == NK_ArrayPatternNode || pk == NK_HashPatternNode || pk == NK_FindPatternNode ||
         pk == NK_AlternationPatternNode || pk == NK_CapturePatternNode || nt_ref(nt, p, "pattern") == id ||
         nt_ref(nt, p, "superclass") == id;
}
/* Is `id` read for its value: no header's name or superclass, no path's parent, no target and no defined?'s */
static int cla_value_read(NodeTable *nt, int id) {
  const int *par = nt_parents(nt);
  NodeKind pk = par[id] >= 0 ? nt_kind(nt, par[id]) : NK_NONE;
  return pk != NK_NONE && pk != NK_ConstantPathNode && pk != NK_DefinedNode && !nt_is_class_or_mod_kind(pk) &&
         pk != NK_ConstantPathWriteNode && pk != NK_ConstantPathOrWriteNode && pk != NK_ConstantPathAndWriteNode &&
         pk != NK_ConstantPathOperatorWriteNode;
}
/* read `id` -> `defined?(::OWN::LATER) ? ::OWN::LATER : id` */
static int cla_later_path(NodeTable *nt, int like, const char *own, const char *later) {
  int at = -1;
  for (const char *s = own; *s; ) {
    const char *e = strstr(s, "::");
    char seg[CLA_PATH];
    snprintf(seg, sizeof seg, "%.*s", (int)(e ? (size_t)(e - s) : strlen(s)), s);
    int nn = fwd_new_node_like(nt, like, at < 0 ? "ConstantReadNode" : "ConstantPathNode");
    nt_node_set_str(nt, nn, "name", seg);
    if (at < 0) nt_node_set_int(nt, nn, "root_anchored", 1);
    else nt_node_set_ref(nt, nn, "parent", at);
    at = nn;
    s = e ? e + 2 : s + strlen(s);
  }
  int path = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, path, "name", later);
  nt_node_set_ref(nt, path, "parent", at);
  return path;
}
static void cla_read_later(NodeTable *nt, int id, const char *own, const char *later) {
  int up = nt_kind(nt, id) == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1;
  int asked = cla_later_path(nt, id, own, later), read = cla_later_path(nt, id, own, later);
  int def = fwd_new_node_like(nt, id, "DefinedNode"), els = fwd_new_node_like(nt, id, "ElseNode");
  int same = fwd_new_node_like(nt, id, up >= 0 ? "ConstantPathNode" : "ConstantReadNode");
  int st = fwd_new_node_like(nt, id, "StatementsNode"), est = fwd_new_node_like(nt, id, "StatementsNode");
  nt_node_set_ref(nt, def, "value", asked);
  nt_node_set_str(nt, same, "name", nt_str(nt, id, "name"));
  if (up >= 0) nt_node_set_ref(nt, same, "parent", up);
  nt_node_set_arr(nt, st, "body", &read, 1);
  nt_node_set_arr(nt, est, "body", &same, 1);
  nt_node_set_ref(nt, els, "statements", est);
  nt_node_reset_keep_loc(nt, id, "IfNode");
  nt_node_set_ref(nt, id, "predicate", def);
  nt_node_set_ref(nt, id, "statements", st);
  nt_node_set_ref(nt, id, "subsequent", els);
}
/* one write; 1 when it was given its own constant */
static int cla_write(Compiler *c, int w, EngineAbsIx *ix) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = nt_parents(nt);
  const char *leaf = nt_str(nt, w, "name");
  int v = nt_ref(nt, w, "value"), stmt = w, headers = 0, nothers = 0;
  char own[CLA_PATH], at[CLA_PATH], later[CLA_PATH], others[16][CLA_PATH];
  if (!leaf || v < 0 || !nt_is_const_ref_kind(nt_kind(nt, v)) || !cla_late_file(nt, w) || !cla_owner(nt, w, own, sizeof own) || !*own) return 0;
  engine_abs_ix_ensure(c, ix);
  if (snprintf(later, sizeof later, "__sp_later_%s", leaf) >= (int)sizeof later) return 0;   /* (a const_set of a run-time name raises) */
  int named = ani_first(&ix->written_leaf, later), cs = ani_first(&ix->const_set_names, leaf);
  if (named < ix->written_leaf.n && sp_streq(ix->written_leaf.e[named].name, later)) return 0;
  if (cs < ix->const_set_names.n && sp_streq(ix->const_set_names.e[cs].name, leaf)) return 0;
  for (int i = ani_first(&ix->written_leaf, leaf); i < ix->written_leaf.n && sp_streq(ix->written_leaf.e[i].name, leaf); i++) {
    int q = ix->written_leaf.e[i].v;
    if (q == w) continue;
    if (!cla_owner(nt, q, at, sizeof at)) return 0;
    if (!sp_streq(at, own)) {
      int k = 0;
      while (k < nothers && !sp_streq(others[k], at)) k++;
      if (k == 16) return 0;
      if (k == nothers) snprintf(others[nothers++], CLA_PATH, "%s", at);
      continue;
    }
    if (!nt_is_class_or_mod_kind(nt_kind(nt, q)) || !engine_surely_ran(c, q, w, 0)) return 0;
    headers++;
  }
  if (!headers) return 0;
  /* `w unless defined?(K)` runs where the statement ahead of it removes K */
  int list = par[w], guarded = 0, idx = -1, n = 0;
  if (list >= 0 && par[list] >= 0 && nt_kind(nt, par[list]) == NK_UnlessNode && (nt_arr(nt, list, "body", &n), n == 1)) {
    stmt = par[list];
    int d = nt_ref(nt, stmt, "predicate"), k = d >= 0 && nt_kind(nt, d) == NK_DefinedNode ? nt_ref(nt, d, "value") : -1;
    if (nt_ref(nt, stmt, "else_clause") >= 0 || k < 0 || !sp_streq(nt_str(nt, k, "name"), leaf) || !cla_finds(nt, k, own, others, nothers, ix)) return 0;
    list = par[stmt];
    guarded = 1;
  }
  if (list < 0 || nt_kind(nt, list) != NK_StatementsNode || par[list] < 0 || class_def_body(nt, par[list]) != list) return 0;
  const int *body = nt_arr(nt, list, "body", &n);
  for (int i = 0; i < n; i++) if (body[i] == stmt) idx = i;
  int gone = idx > 0 ? cla_removal(nt, body[idx - 1], leaf) : -1;
  if (idx < 0 || (guarded && gone < 0)) return 0;
  int *reads = NULL, nr = 0, cap = 0;
  static const NodeKind rk[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int k = 0; k < 2; k++) NT_FOREACH_KIND(nt, rk[k], id) {
    if (!sp_streq(nt_str(nt, id, "name"), leaf) || !cla_finds(nt, id, own, others, nothers, ix)) continue;
    if (cla_names_class(nt, id)) { free(reads); return 0; }
    if (!cla_value_read(nt, id)) continue;
    SP_VEC_ENSURE(reads, cap, nr + 1, 16);
    reads[nr++] = id;
  }
  if (guarded) {
    int *nb = sp_xmalloc((size_t)n * sizeof *nb);
    memcpy(nb, body, (size_t)n * sizeof *nb);
    nb[idx] = w;
    nt_node_set_arr(nt, list, "body", nb, n);
    free(nb);
  }
  if (gone >= 0) nt_node_reset_keep_loc(nt, gone, "NilNode");
  nt_node_set_str(nt, w, "name", later);
  nt_node_set_int(nt, w, "later_const", 1);
  for (int i = 0; i < nr; i++) cla_read_later(nt, reads[i], own, later);
  free(reads);
  return 1;
}
int desugar_const_later_alias(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_nroots(nt) < 2) return 0;
  int *ws = NULL, n = 0, cap = 0, did = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    SP_VEC_ENSURE(ws, cap, n + 1, 64);
    ws[n++] = w;
  }
  EngineAbsIx ix = { 0 };
  for (int i = 0; i < n; i++) {
    if (!cla_write(c, ws[i], &ix)) continue;
    engine_abs_ix_free(&ix);
    did = 1;
  }
  engine_abs_ix_free(&ix);
  free(ws);
  return did;
}
