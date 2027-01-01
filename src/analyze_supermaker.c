/* analyze_supermaker.c -- a superclass that a method call returns.

     module D
       def self.make(k)
         klass = Class.new(Base)
         klass.define_method(:target) { k }
         klass
       end
     end
     class S < D.make(String); end

   The call runs once, where the header does, and builds an anonymous class
   that S inherits. That class is written out ahead of S, as a class of its
   own for each call:

     class SpinelAnonClass<n> < ::D::Base     (anonymous)
       define_method(:target) { ::String }
     end
     class S < SpinelAnonClass<n>

   make takes required parameters alone, and its body is one of
     Class.new(C) [do .. end], C, a parameter
     k = <one of the first>; statements on k; k
     self, called on a constant: `class S < Base[7.1]` beside
       `def self.[](_version) = self` inherits Base
   where a statement on k is a call that a class body may hold as well
   (sm_stmt). The arguments are constants and literals. A parameter is read
   as its argument, k as the class, and a constant by its full path, as
   make's scope finds it.

   A Struct.new or Data.define with a block that has a method the class
   below calls super from is written out the same way,
     SpinelAnonClass<n> = Struct.new(:a) { def z = 1 }

   Which def the call reaches is asked where the walk enters the class
   (superclass_maker_check): the load record then says what ran before it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "analyze_internal.h"
#include "builtin_names.h"

typedef struct { const char *name; int level; int node; const char *cls; } SmBind;   /* a local of make: its argument, or the class (cls) */
typedef struct { const char *name; int id; } SmName;
typedef struct { SmName *v; int n, cap; } SmNames;   /* nodes by a name, sorted */
/* What the pass asks of the whole program, read once, ahead of the first copy */
typedef struct {
  int *par;           /* the parents of the nodes the parser made: the copies are past them */
  int n;
  SmNames consts;     /* the headers, the constant writes and the const_set and remove_const calls, by the constant's last name */
  SmNames paths;      /* of those, the headers and plain writes by full path; one entry for a path, its id 1 or 2 as sm_defined gives it */
  SmNames loose;      /* the last names given a value by anything else, 2 where a `class << self` body does */
  SmNames defs, owned;   /* the defs a body holds directly, by name; those of a class or module, by "its path.name" too */
  int inherits_any;   /* any scope may have a mixin (sm_scope_inherits), else those of these paths and last names */
  SmNames scopes, leaves;
} SmIndex;
typedef struct {
  Compiler *c; NodeTable *nt; const int *par; const SmIndex *ix;
  int hdr;            /* the header the call is the superclass of */
  int def;            /* make's def, -1 for a Class.new the header writes */
  char hidden[64];
  SmBind b[16]; int nb;
  int unset;          /* in the block of the Class.new that make's local is assigned from */
  int dmeth;          /* under a define_method block */
  int list;           /* the statements a bare visibility word may stand in: a block's own, or a `class << self` body's */
  char need[2048];    /* the constants that must be defined ahead of the header, each after a space */
} Sm;

static int sm_node(NodeTable *nt, int like, const char *type) {
  int n = nt_new_node(nt, type);
  nt_node_set_int(nt, n, "node_line", nt_int(nt, like, "node_line", 0));
  nt_node_set_int(nt, n, "node_file", nt_int(nt, like, "node_file", 0));
  return n;
}
static int sm_is(const char *s, const char *const *set) {
  for (int i = 0; s && set[i]; i++) if (sp_streq(s, set[i])) return 1;
  return 0;
}
static const char *sm_leaf(const char *path) {
  const char *l = strrchr(path, ':');
  return l ? l + 1 : path;
}
/* The node kinds that write a constant other than a header */
static int sm_const_write_kind(const NodeTable *nt, int id) {
  const char *t = nt_type(nt, id);
  return t && !strncmp(t, "Constant", 8) && (strstr(t, "Write") || strstr(t, "Target"));
}
/* The name constant write id gives a value to */
static const char *sm_write_leaf(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  int t = nt_ref(nt, id, "target");
  return nm ? nm : t >= 0 ? nt_str(nt, t, "name") : NULL;
}

static void sm_name_add(SmNames *l, const char *name, int id) {
  SP_VEC_ENSURE(l->v, l->cap, l->n + 1, 16);
  l->v[l->n++] = (SmName){ name, id };
}
static int sm_name_cmp(const void *a, const void *b) {
  const SmName *x = a, *y = b;
  int d = strcmp(x->name, y->name);
  return d ? d : (x->id > y->id) - (x->id < y->id);
}
static void sm_name_sort(SmNames *l) { if (l->n > 1) qsort(l->v, (size_t)l->n, sizeof *l->v, sm_name_cmp); }
/* The first of l's entries of name, or l->n: the others follow it (sm_name_at) */
static int sm_name_first(const SmNames *l, const char *name) {
  int lo = 0, hi = l->n;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (strcmp(l->v[mid].name, name) < 0) lo = mid + 1; else hi = mid;
  }
  return lo;
}
static int sm_name_at(const SmNames *l, int i, const char *name) { return i < l->n && sp_streq(l->v[i].name, name); }

/* The headers and constant writes among the first n nodes, by the last name each gives a value to */
static void sm_consts_read(const NodeTable *nt, int n, SmNames *out) {
  out->n = 0;
  for (int id = 0; id < n; id++) {
    const char *w = nt_is_class_or_mod_kind(nt_kind(nt, id)) ? nt_str(nt, class_def_path(nt, id), "name") :
                    sm_const_write_kind(nt, id) ? sm_write_leaf(nt, id) : NULL;
    if (w) sm_name_add(out, w, id);
  }
}

/* The full path of the constant that header or plain write id defines, in q; 0 if unreadable */
static int sm_const_qualified(const NodeTable *nt, const int *par, int id, char *q, size_t cap) {
  if (nt_is_class_or_mod_kind(nt_kind(nt, id))) return def_qualified(nt, par, id, q, cap);
  char pre[16][256];
  int np = nt_kind(nt, id) == NK_ConstantWriteNode ? lexical_prefixes(nt, par, id, pre, NULL, 16) : -1;
  if (np < 0) return 0;
  snprintf(q, cap, np ? "%s::%s" : "%.0s%s", np ? pre[0] : "", nt_str(nt, id, "name"));
  return 1;
}
static void sm_names_free(SmNames *l, int own) {
  for (int i = 0; own && i < l->n; i++) free((char *)l->v[i].name);
  free(l->v);
  memset(l, 0, sizeof *l);
}
static void sm_index_paths(const NodeTable *nt, SmIndex *ix) {
  SmNames all = { 0 };
  for (int i = 0; i < ix->consts.n; i++) {
    int id = ix->consts.v[i].id, a = nt_kind(nt, id) == NK_CallNode ? -1 : ix->par[id];
    char q[900];
    /* (one a `class << self` body makes is the singleton class's, which no path names) */
    while (a >= 0 && nt_kind(nt, a) != NK_SingletonClassNode) a = ix->par[a];
    if (a >= 0) sm_name_add(&ix->loose, ix->consts.v[i].name, 2);
    else if (nt_kind(nt, id) != NK_CallNode && sm_const_qualified(nt, ix->par, id, q, sizeof q)) sm_name_add(&all, sp_xstrdup(q), id);
    else if (!nt_is_class_or_mod_kind(nt_kind(nt, id))) sm_name_add(&ix->loose, ix->consts.v[i].name, 1);
  }
  sm_name_sort(&all);
  sm_name_sort(&ix->loose);
  for (int i = 0; i < all.n; i++) {
    int write = !nt_is_class_or_mod_kind(nt_kind(nt, all.v[i].id)), last = ix->paths.n - 1;
    if (last < 0 || !sp_streq(ix->paths.v[last].name, all.v[i].name)) sm_name_add(&ix->paths, sp_xstrdup(all.v[i].name), 1);
    else if (write || !nt_is_class_or_mod_kind(nt_kind(nt, all.v[i - 1].id))) ix->paths.v[last].id = 2;
  }
  sm_names_free(&all, 1);
}
/* How the program defines constant `want` (a full path): 0 it does not, 1
   by headers or one plain write, 2 by anything that may change its value */
static int sm_defined(const SmIndex *ix, const char *want, const char *leaf) {
  int l = sm_name_first(&ix->loose, leaf), p = sm_name_first(&ix->paths, want), other = sm_name_at(&ix->loose, l, leaf);
  for (; sm_name_at(&ix->loose, l, leaf); l++) if (ix->loose.v[l].id == 2) return 2;
  return !sm_name_at(&ix->paths, p, want) ? 0 : other ? 2 : ix->paths.v[p].id;
}

static int sm_class_new(const NodeTable *nt, int e);
/* Of the mixins' receivers that are locals: does each name hold a class made
   by Class.new, wherever the program has one? */
static int sm_hold_new_classes(const NodeTable *nt, int n, SmNames *locals) {
  sm_name_sort(locals);
  unsigned char *news = sp_xcalloc((size_t)locals->n + 1, 1);
  int ok = 1;
  for (int id = 0; id < n && ok && locals->n; id++) {
    const char *t = nt_type(nt, id);
    if (!t || nt_kind(nt, id) == NK_LocalVariableReadNode || (strncmp(t, "LocalVariable", 13) && !strstr(t, "Parameter"))) continue;
    const char *nm = nt_str(nt, id, "name");
    int i = nm ? sm_name_first(locals, nm) : locals->n;
    if (!sm_name_at(locals, i, nm)) continue;
    ok = nt_kind(nt, id) == NK_LocalVariableWriteNode && sm_class_new(nt, nt_ref(nt, id, "value"));
    news[i] = 1;
  }
  for (int i = 0; i < locals->n && ok; i++) ok = news[sm_name_first(locals, locals->v[i].name)];
  free(news);
  return ok;
}
static void sm_scope_add(const NodeTable *nt, SmIndex *ix, int id) {
  char q[600];
  if (def_qualified(nt, ix->par, id, q, sizeof q)) sm_name_add(&ix->scopes, sp_xstrdup(q), id);
  else ix->inherits_any = 1;
}
/* The scopes that may have a superclass or a mixin, through which they find
   a constant. An include or prepend is another class's only where it stands
   in that class's body, or names it. */
static void sm_index_scopes(const NodeTable *nt, SmIndex *ix) {
  static const char *const mixes[] = { "include", "prepend", "append_features", "prepend_features", NULL };
  SmNames locals = { 0 };
  for (int id = 0; id < ix->n && !ix->inherits_any; id++) {
    NodeKind k = nt_kind(nt, id);
    if (nt_is_class_or_mod_kind(k)) {
      if (class_def_super(nt, id) >= 0) sm_scope_add(nt, ix, id);
      continue;
    }
    if ((k == NK_SymbolNode || k == NK_StringNode) && sm_is(an_literal_name(nt, id), mixes)) ix->inherits_any = 1;
    if (k != NK_CallNode || !sm_is(nt_str(nt, id, "name"), mixes)) continue;
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) {
      const char *on = nt_str(nt, rv, "name");
      if (on && nt_kind(nt, rv) == NK_LocalVariableReadNode) sm_name_add(&locals, on, rv);
      else if (on && nt_is_const_ref_kind(nt_kind(nt, rv))) sm_name_add(&ix->leaves, on, rv);
      else ix->inherits_any = 1;
      continue;
    }
    int a = ix->par[id];
    while (a >= 0 && !nt_is_class_or_mod_kind(nt_kind(nt, a)) && nt_kind(nt, a) != NK_DefNode && !nt_is_block_kind(nt_kind(nt, a)) &&
           nt_kind(nt, a) != NK_SingletonClassNode) a = ix->par[a];
    if (a < 0 || nt_kind(nt, a) == NK_SingletonClassNode) continue;
    if (nt_is_class_or_mod_kind(nt_kind(nt, a))) sm_scope_add(nt, ix, a);
    else ix->inherits_any = 1;
  }
  if (!ix->inherits_any && !sm_hold_new_classes(nt, ix->n, &locals)) ix->inherits_any = 1;
  free(locals.v);
  sm_name_sort(&ix->scopes);
  sm_name_sort(&ix->leaves);
  for (int i = 0; i < ix->leaves.n && !ix->inherits_any; i++) {
    const char *on = ix->leaves.v[i].name;
    if (i && sp_streq(ix->leaves.v[i - 1].name, on)) continue;
    if (sm_defined(ix, on, on) == 2) ix->inherits_any = 1;
    for (int j = sm_name_first(&ix->consts, on); sm_name_at(&ix->consts, j, on); j++)   /* (another name of the class) */
      if (sm_const_write_kind(nt, ix->consts.v[j].id)) ix->inherits_any = 1;
  }
}
/* The header whose method def d is (through `class << self`), -1 for the
   top level, -2 for a def that does not stand in a body directly */
static int sm_def_owner(const NodeTable *nt, const int *par, int d) {
  int a = par[d];
  if (a >= 0 && nt_kind(nt, a) == NK_ArgumentsNode && par[a] >= 0 && nt_kind(nt, par[a]) == NK_CallNode) a = par[par[a]];   /* `private def m` */
  if (a < 0 || nt_kind(nt, a) != NK_StatementsNode) return -2;
  int o = par[a];
  if (o >= 0 && nt_kind(nt, o) == NK_SingletonClassNode) {
    if (nt_kind(nt, nt_ref(nt, o, "expression")) != NK_SelfNode || par[o] < 0) return -2;
    o = par[par[o]];
  }
  if (o >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, o))) return o;
  return o < 0 || nt_kind(nt, o) == NK_ProgramNode ? -1 : -2;
}
static void sm_index_make(NodeTable *nt, SmIndex *ix) {
  static const char *const sets[] = { "const_set", "remove_const", "send", "__send__", "public_send", NULL };
  ix->n = nt->count;
  ix->par = sp_xmalloc(sizeof *ix->par * (size_t)(ix->n + 1));
  memcpy(ix->par, nt_parents(nt), sizeof *ix->par * (size_t)ix->n);
  sm_consts_read(nt, ix->n, &ix->consts);
  for (int id = 0; id < ix->n; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *name = k == NK_DefNode || k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    int o = k == NK_DefNode && name ? sm_def_owner(nt, ix->par, id) : -2;
    if (o != -2) sm_name_add(&ix->defs, name, id);
    char q[600], on[900];
    if (o >= 0 && def_qualified(nt, ix->par, o, q, sizeof q) && snprintf(on, sizeof on, "%s.%s", q, name) < (int)sizeof on)
      sm_name_add(&ix->owned, sp_xstrdup(on), id);
    if (k != NK_CallNode || !sm_is(name, sets)) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    for (int j = 0; j < an && j < 2; j++) {
      const char *l = an_literal_name(nt, av[j]);
      if (l) sm_name_add(&ix->consts, l, id);
    }
  }
  sm_name_sort(&ix->consts);
  sm_index_paths(nt, ix);
  sm_name_sort(&ix->defs);
  sm_name_sort(&ix->owned);
  sm_index_scopes(nt, ix);
}
static void sm_index_free(SmIndex *ix) {
  free(ix->par);
  sm_names_free(&ix->consts, 0); sm_names_free(&ix->paths, 1); sm_names_free(&ix->loose, 0);
  sm_names_free(&ix->defs, 0); sm_names_free(&ix->owned, 1);
  sm_names_free(&ix->scopes, 1); sm_names_free(&ix->leaves, 0);
}
/* May the innermost scope `scope` (a full path) have a superclass or a
   mixin, through which it finds a constant? */
static int sm_scope_inherits(const Sm *s, const char *scope) {
  const SmIndex *ix = s->ix;
  const char *leaf = sm_leaf(scope);
  return ix->inherits_any || sm_name_at(&ix->scopes, sm_name_first(&ix->scopes, scope), scope) ||
         sm_name_at(&ix->leaves, sm_name_first(&ix->leaves, leaf), leaf);
}
/* Does constant path ref start at an expression (`self.class::X`)? */
static int sm_path_on_value(const NodeTable *nt, int ref) {
  while (ref >= 0 && nt_kind(nt, ref) == NK_ConstantPathNode) ref = nt_ref(nt, ref, "parent");
  return ref >= 0 && nt_kind(nt, ref) != NK_ConstantReadNode;
}

/* The full path of constant node `ref`, as it is looked up at node `at`, in
   out; 0 where the program does not settle it. now: it is read as the
   header runs, so it has to be defined by then. */
static int sm_const_path(Sm *s, int ref, int at, int now, char *out, size_t cap) {
  const NodeTable *nt = s->nt;
  char w[512] = "", pre[16][256], q[800];
  const_path_written(nt, ref, w, sizeof w);
  if (!w[0] || sm_path_on_value(nt, ref)) return 0;
  const char *path = w;
  int np = 0;
  int base = ref;   /* (`::X` is Object's) */
  while (nt_kind(nt, base) == NK_ConstantPathNode && nt_ref(nt, base, "parent") >= 0) base = nt_ref(nt, base, "parent");
  if (!strncmp(w, "::", 2)) path = w + 2;
  else if (nt_kind(nt, base) != NK_ConstantPathNode && (np = lexical_prefixes(nt, s->par, at, pre, NULL, 16)) < 0) return 0;
  /* the first name, by the scopes around; the rest, inside it */
  char head[256];
  snprintf(head, sizeof head, "%.*s", (int)strcspn(path, ":"), path);
  int level = -1, hits = 0;
  for (int i = 0; i <= np; i++) {
    snprintf(q, sizeof q, i < np ? "%s::%s" : "%.0s%s", i < np ? pre[i] : "", head);
    int d = sm_defined(s->ix, q, head);
    if (d == 2 && level < 0) return 0;
    if (d) { hits++; if (level < 0) level = i; }
  }
  int core = is_builtin_class_name(head) || is_builtin_module_const_name(head);
  if (!hits && !core) return 0;
  if ((level < 0 || level == np) && np && sm_scope_inherits(s, pre[0])) return 0;
  if (level >= 0 && level < np) { if (core) return 0; snprintf(out, cap, "%s::%s", pre[level], path); }
  else snprintf(out, cap, "%s", path);
  if (strchr(path, ':')) {
    const char *leaf = strrchr(path, ':') + 1;
    int d = sm_defined(s->ix, out, leaf);
    if (d == 2 || (!d && !core)) return 0;
  }
  if (strlen(out) + 1 >= cap) return 0;
  /* (of several of the name, the nearest is read once it is defined) */
  if (hits && (now || hits > 1)) {
    size_t l = strlen(s->need);
    if (l + strlen(out) + 2 > sizeof s->need) return 0;
    snprintf(s->need + l, sizeof s->need - l, " %s", out);
  }
  return 1;
}

/* Has a scope around the header a constant `leaf`? */
static int sm_header_scope_has(const Sm *s, const char *leaf) {
  char pre[16][256], q[600];
  int np = leaf ? lexical_prefixes(s->nt, s->par, s->hdr, pre, NULL, 16) : -1;
  if (np < 0) return 1;
  for (int i = 0; i < np; i++) {
    snprintf(q, sizeof q, "%s::%s", pre[i], leaf);
    if (sm_defined(s->ix, q, leaf)) return 1;
  }
  return 0;
}

/* The class of make's local `name` read at block level `level`, or NULL */
static const SmBind *sm_bind(const Sm *s, const char *name, int level) {
  for (int i = 0; i < s->nb; i++) if (s->b[i].level == level && name && sp_streq(s->b[i].name, name)) return &s->b[i];
  return NULL;
}
static int sm_hidden_read(Sm *s, int like) {
  int n = sm_node(s->nt, like, "ConstantReadNode");
  nt_node_set_str(s->nt, n, "name", s->hidden);
  return n;
}
/* What a read of b is written as, at node like */
static int sm_value(Sm *s, const SmBind *b, int like) {
  return b->cls ? sm_hidden_read(s, like) : nt_clone_subtree(s->nt, b->node);
}

/* Does the code at id read a local that is written out as its value? */
static int sm_reads_bind(const Sm *s, int id, int lv) {
  const NodeTable *nt = s->nt;
  NodeKind k = nt_kind(nt, id);
  int ch;
  if (k == NK_DefNode) return 0;
  if (k == NK_LocalVariableReadNode) return sm_bind(s, nt_str(nt, id, "name"), lv - (int)nt_int(nt, id, "depth", 0)) != NULL;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); )
    if (sm_reads_bind(s, ch, lv + nt_is_block_kind(nt_kind(nt, ch)))) return 1;
  return 0;
}

/* Does call id change the visibility of what is defined after it, where the
   class body it moves to would not tell when it ends: a bare word that is no
   statement of its own, module_function, or one that send names? */
static int sm_vis_word(const Sm *s, int p, int id) {
  static const char *const words[] = { "private", "protected", "public", "module_function", NULL };
  const NodeTable *nt = s->nt;
  const char *nm = nt_str(nt, id, "name");
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (an && (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send"))) return sm_is(an_literal_name(nt, av[0]), words);
  return !an && sm_is(nm, words) && (p != s->list || sp_streq(nm, "module_function"));
}

/* Does call id mix a module into the class from a place in its block where
   the class body it moves to would not run it so: under a condition or in
   another block, or by `using`, which only a file or a module body may do? */
static int sm_mix_word(const Sm *s, int p, int id) {
  static const char *const words[] = { "include", "extend", "prepend", NULL };
  const NodeTable *nt = s->nt;
  const char *nm = nt_str(nt, id, "name");
  int an = 0, rv = nt_ref(nt, id, "receiver"); const int *av = nt_call_args(nt, id, &an);
  if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) return 0;
  if (an && (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send"))) nm = an_literal_name(nt, av[0]);
  return sp_streq(nm, "using") || (p != s->list && sm_is(nm, words));
}

/* Rewrites a copy of make's code below node p (a block body at level lv of
   make's blocks) for the class body it moves to: 0 where it reads or does
   what only make's own frame can answer. in_def: under a def, whose frame
   is its own; in_dm: under a block that runs as a method or a lambda. `at`
   is make's own node, whose scopes a constant is looked up in. */
static int sm_rewrite(Sm *s, int p, int lv, int in_def, int in_dm, int at);
static int sm_child(Sm *s, int p, int id, int lv, int in_def, int in_dm, int at) {
  NodeTable *nt = s->nt;
  NodeKind k = nt_kind(nt, id);
  const char *t = nt_type(nt, id);
  if (!t) return 0;
  if (nt_is_class_or_mod_kind(k) || sm_const_write_kind(nt, id) || !strncmp(t, "ClassVariable", 13)) return 0;
  /* (Module.nesting names the scopes of the block's own place; const_get on the class does not look in Base first) */
  static const char *const scoped[] = { "nesting", "const_get", "const_defined?", "const_source_location", NULL };
  if (sm_is(k == NK_CallNode ? nt_str(nt, id, "name") : an_literal_name(nt, id), scoped)) return 0;
  /* (defined? of a local says so, which its value written out would not) */
  if (k == NK_DefinedNode && !in_def && sm_reads_bind(s, id, lv)) return 0;
  if (nt_is_const_ref_kind(k)) {
    char q[800];
    /* (`self.class::X` is the value's; a scope around the header that has an X would answer it) */
    if (sm_path_on_value(nt, id)) return !sm_header_scope_has(s, nt_str(nt, id, "name")) && sm_rewrite(s, id, lv, in_def, in_dm, at);
    if (!sm_const_path(s, id, at, !in_def && !in_dm, q, sizeof q)) return 0;
    int n = incl_const_path_node(nt, id, q);
    if (n < 0) return 0;
    nt_replace_child(nt, p, id, n);
    return 1;
  }
  if (!strncmp(t, "LocalVariable", 13) && !in_def) {
    int d = (int)nt_int(nt, id, "depth", 0);
    const SmBind *b = sm_bind(s, nt_str(nt, id, "name"), lv - d);
    if (lv - d <= 0 && !b) return 0;
    if (b) {
      if (k != NK_LocalVariableReadNode) return 0;
      /* (the local is assigned when Class.new returns: nil to what the block runs itself) */
      int early = s->unset && b->cls && b->level == 0 && !s->dmeth;
      if (early && lv > 1) return 0;
      int n = early ? sm_node(nt, id, "NilNode") : sm_value(s, b, id);
      if (n < 0) return 0;
      nt_replace_child(nt, p, id, n);
      return 1;
    }
  }
  if (!in_def) {
    if (k == NK_CallNode && (sm_vis_word(s, p, id) || (!in_def && !in_dm && sm_mix_word(s, p, id)))) return 0;
    if (k == NK_SingletonClassNode) {
      int was = s->list;
      s->list = nt_ref(nt, id, "body");
      int ok = sm_rewrite(s, id, lv, in_def, in_dm, at);
      s->list = was;
      return ok;
    }
    if (k == NK_YieldNode || k == NK_BlockArgumentNode) return k == NK_BlockArgumentNode && nt_ref(nt, id, "expression") >= 0 && sm_rewrite(s, id, lv, in_def, in_dm, at);
    if (!in_dm && (k == NK_ReturnNode || k == NK_NextNode || k == NK_BreakNode || nt_is_super_kind(k))) return 0;
    static const char *const frame[] = { "block_given?", "binding", "__method__", "__callee__", "local_variables", "caller",
      "caller_locations", "eval", "instance_eval", "class_eval", "module_eval", "proc", "autoload", "private_constant", NULL };
    if (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && sm_is(nt_str(nt, id, "name"), frame)) return 0;
  }
  else if (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_name_is(nt, id, SYM_BINDING)) return 0;
  if (k == NK_DefNode) return sm_rewrite(s, id, 0, 1, 1, at);
  if (nt_is_block_kind(k)) {
    static const char *const dm[] = { "define_method", "define_singleton_method", NULL };
    int meth = nt_kind(nt, p) == NK_CallNode && sm_is(nt_str(nt, p, "name"), dm);
    int m = in_dm || k == NK_LambdaNode || meth || (nt_kind(nt, p) == NK_CallNode && sp_streq(nt_str(nt, p, "name"), "lambda"));
    int was = s->dmeth;
    s->dmeth |= meth;
    int ok = sm_rewrite(s, id, lv + 1, in_def, m, at);
    s->dmeth = was;
    return ok;
  }
  return sm_rewrite(s, id, lv, in_def, in_dm, at);
}
static int sm_rewrite(Sm *s, int p, int lv, int in_def, int in_dm, int at) {
  int n = 0, cap = 0, *kids = NULL, ch;
  for (NtChildIter it = nt_children(s->nt, p); nt_child_next(s->nt, &it, &ch); ) {
    if (n == cap) { cap = cap ? cap * 2 : 16; kids = sp_xrealloc(kids, sizeof *kids * (size_t)cap); }
    kids[n++] = ch;
  }
  int ok = 1;
  for (int i = 0; i < n && ok; i++) ok = sm_child(s, p, kids[i], lv, in_def, in_dm, at);
  free(kids);
  return ok;
}

/* The one plain parameter of blk, bound to the class: 0 for other parameters */
static int sm_block_param(Sm *s, int blk) {
  const NodeTable *nt = s->nt;
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 1;
  int ps = nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1, rn = 0, kids = 0, ch;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  for (NtChildIter it = nt_children(nt, bp); nt_child_next(nt, &it, &ch); ) kids++;
  for (NtChildIter it = nt_children(nt, ps); ps >= 0 && nt_child_next(nt, &it, &ch); ) kids++;
  if (rn != 1 || kids != 2 || nt_kind(nt, rq[0]) != NK_RequiredParameterNode || s->nb >= 16) return 0;
  s->b[s->nb++] = (SmBind){ nt_str(nt, rq[0], "name"), 1, -1, s->hidden };
  return 1;
}

/* An argument of a statement on the class: a literal name, or a constant or
   a parameter; its node in the class body, or -1 */
static int sm_arg(Sm *s, int a, int at) {
  NodeTable *nt = s->nt;
  NodeKind k = nt_kind(nt, a);
  if (k == NK_SymbolNode || k == NK_StringNode) return nt_clone_subtree(nt, a);
  if (k == NK_LocalVariableReadNode) {
    const SmBind *b = sm_bind(s, nt_str(nt, a, "name"), 0);
    return b && !b->cls ? sm_value(s, b, a) : -1;
  }
  char q[800];
  if (nt_is_const_ref_kind(k) && sm_const_path(s, a, at, 1, q, sizeof q)) return incl_const_path_node(nt, a, q);
  return -1;
}
/* May a text run as well in the class ahead of X: it parses, and names no
   constant, class variable or local of make's scope */
static int sm_text_ok(const char *text) {
  NodeTable *t = text ? sp_parse_snippet(text) : NULL;
  if (!t) return 0;
  int ok = 1;
  for (int id = 0; id < t->count && ok; id++) {
    const char *ty = nt_type(t, id);
    if (ty && (!strncmp(ty, "Constant", 8) || !strncmp(ty, "ClassVariable", 13) || nt_is_class_or_mod_kind(nt_kind(t, id)))) ok = 0;
  }
  int st = nt_ref(t, t->root_id, "statements"), n = 0;
  const int *b = st >= 0 ? nt_arr(t, st, "body", &n) : NULL;
  for (int i = 0; i < n && ok; i++) ok = nt_kind(t, b[i]) == NK_DefNode;
  nt_free(t);
  return ok;
}
/* Statement st of make's body, a call on the class, as a statement of the
   class body; -1 for one that is no such call */
static int sm_stmt(Sm *s, int st, int at) {
  NodeTable *nt = s->nt;
  static const char *const words[] = { "include", "prepend", "extend", "attr_reader", "attr_writer", "attr_accessor", "alias_method",
    "undef_method", "remove_method", NULL };   /* (private, public and protected are private methods of Module) */
  int rv = nt_kind(nt, st) == NK_CallNode ? nt_ref(nt, st, "receiver") : -1;
  const char *m = nt_str(nt, st, "name");
  const SmBind *kb = rv >= 0 && nt_kind(nt, rv) == NK_LocalVariableReadNode ? sm_bind(s, nt_str(nt, rv, "name"), 0) : NULL;
  if (!kb || !kb->cls || !m || nt_safe_nav(nt, st)) return -1;
  int blk = nt_ref(nt, st, "block"), an = 0;
  const int *av = nt_call_args(nt, st, &an);
  int eval = sp_streq(m, "class_eval") || sp_streq(m, "module_eval"), dm = sp_streq(m, "define_method");
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) return -1;
  if (eval ? (blk >= 0) == (an == 1) || an > 1 : dm ? blk < 0 || an != 1 : !sm_is(m, words) || blk >= 0 || !an) return -1;
  if (eval && an && (nt_kind(nt, av[0]) != NK_StringNode || !sm_text_ok(nt_str(nt, av[0], "content")))) return -1;
  int out[16];
  if (an > 16) return -1;
  for (int i = 0; i < an; i++) if ((out[i] = sm_arg(s, av[i], at)) < 0) return -1;
  int call = sm_node(nt, st, "CallNode");
  nt_node_set_str(nt, call, "name", m);
  if (an) {
    int args = sm_node(nt, st, "ArgumentsNode");
    nt_node_set_arr(nt, args, "arguments", out, an);
    nt_node_set_ref(nt, call, "arguments", args);
  }
  if (blk >= 0) {
    int b2 = nt_clone_subtree(nt, blk), nb = s->nb;
    if (b2 < 0 || (eval && !sm_block_param(s, b2))) return -1;
    if (eval) nt_node_set_ref(nt, b2, "parameters", -1);
    s->list = nt_ref(nt, b2, "body");
    int ok = sm_rewrite(s, b2, 1, 0, dm, at);
    s->nb = nb;
    if (!ok) return -1;
    nt_node_set_ref(nt, call, "block", b2);
  }
  return call;
}

/* Is e `Class.new`, `Class.new(C)`, with or without a block? */
static int sm_class_new(const NodeTable *nt, int e) {
  if (nt_kind(nt, e) != NK_CallNode || !nt_name_is(nt, e, SYM_NEW)) return 0;
  int rv = nt_ref(nt, e, "receiver"), blk = nt_ref(nt, e, "block"), an = 0;
  char w[64] = "";
  if (rv < 0 || !nt_is_const_ref_kind(nt_kind(nt, rv))) return 0;
  const_path_written(nt, rv, w, sizeof w);
  nt_call_args(nt, e, &an);
  return !sm_path_on_value(nt, rv) && (sp_streq(w, "Class") || sp_streq(w, "::Class")) && an <= 1 && (blk < 0 || nt_kind(nt, blk) == NK_BlockNode);
}
/* Does the program give a constant the name Class, which the receiver of a
   bare `Class.new` may then find? */
static int sm_names_class(const Sm *s, int e) {
  char w[64] = "";
  const_path_written(s->nt, nt_ref(s->nt, e, "receiver"), w, sizeof w);
  if (!strncmp(w, "::", 2)) return 0;
  const SmNames *l = &s->ix->consts;
  for (int i = sm_name_first(l, "Class"); sm_name_at(l, i, "Class"); i++) if (nt_kind(s->nt, l->v[i].id) != NK_CallNode) return 1;
  return 0;
}
static int sm_is_empty_word(const NodeTable *nt, int st) {
  static const char *const words[] = { "private", "protected", NULL };
  int an = 0;
  int rv = nt_kind(nt, st) == NK_CallNode ? nt_ref(nt, st, "receiver") : -1;
  if (nt_kind(nt, st) != NK_CallNode || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return 0;
  nt_call_args(nt, st, &an);
  return !an && sm_is(nt_str(nt, st, "name"), words);
}

/* The class that Class.new call e builds, followed by statements rest[0..nr)
   on it, as an anonymous class header; -1 where it is not one */
static int sm_build(Sm *s, int e, const int *rest, int nr, int at) {
  NodeTable *nt = s->nt;
  int an = 0; const int *av = nt_call_args(nt, e, &an);
  int sup = -1, blk = nt_ref(nt, e, "block"), n = 0, cap = nr + 2, bn = 0;
  if (an) {
    if (s->def < 0) sup = nt_is_const_ref_kind(nt_kind(nt, av[0])) ? nt_clone_subtree(nt, av[0]) : -1;
    else sup = sm_arg(s, av[0], at);
    if (sup < 0 || !nt_is_const_ref_kind(nt_kind(nt, sup))) return -1;
  }
  int *out = NULL, words = 0;
  if (blk >= 0) {
    int b2 = nt_clone_subtree(nt, blk), nb = s->nb;
    if (b2 < 0 || !sm_block_param(s, b2)) return -1;
    nt_node_set_ref(nt, b2, "parameters", -1);
    s->unset = 1;
    s->list = nt_ref(nt, b2, "body");
    int ok = sm_rewrite(s, b2, 1, 0, 0, at);
    s->unset = 0;
    s->nb = nb;
    if (!ok) return -1;
    int body = nt_ref(nt, b2, "body");
    if (body >= 0 && nt_kind(nt, body) != NK_StatementsNode) return -1;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    cap += bn;
    out = sp_xmalloc(sizeof *out * (size_t)cap);
    for (int i = 0; i < bn; i++) { out[n++] = bb[i]; words |= sm_is_empty_word(nt, bb[i]); }
  }
  else out = sp_xmalloc(sizeof *out * (size_t)cap);
  /* (a bare visibility word ends with the block it is in) */
  if (words && nr) {
    int pub = sm_node(nt, e, "CallNode");
    nt_node_set_str(nt, pub, "name", "public");
    out[n++] = pub;
  }
  for (int i = 0; i < nr; i++) {
    int st = sm_stmt(s, rest[i], at);
    if (st < 0) { free(out); return -1; }
    out[n++] = st;
  }
  int cls = sm_node(nt, e, "ClassNode"), cp = sm_node(nt, e, "ConstantReadNode"), body = sm_node(nt, e, "StatementsNode");
  nt_node_set_str(nt, cp, "name", s->hidden);
  nt_node_set_ref(nt, cls, "constant_path", cp);
  nt_node_set_ref(nt, cls, "superclass", sup);
  nt_node_set_arr(nt, body, "body", out, n);
  nt_node_set_ref(nt, cls, "body", body);
  nt_node_set_int(nt, cls, "class_new_anonymous", 2);
  nt_pass_flag_set(nt, cls, NT_PF_BLOCK_MADE_BODY);
  free(out);
  return cls;
}

/* The def that `name` on the class or module `recv` (a full path; NULL for
   self at `at`) may be: the one def its bodies hold, else the program's one
   def of the name; -1 for none or several */
static int sm_find_def(const Sm *s, const char *recv, const char *name) {
  const SmNames *l = &s->ix->owned;
  char on[1200];
  if (recv) {
    snprintf(on, sizeof on, "%s.%s", recv, name);
    int i = sm_name_first(l, on);
    if (sm_name_at(l, i, on)) return sm_name_at(l, i + 1, on) ? -1 : l->v[i].id;
  }
  l = &s->ix->defs;
  int i = sm_name_first(l, name);
  return sm_name_at(l, i, name) && !sm_name_at(l, i + 1, name) ? l->v[i].id : -1;
}

/* Does class header cls run once: it stands in the bodies of classes and
   modules, and of files, alone? */
static int sm_runs_once(const NodeTable *nt, const int *par, int cls) {
  for (int a = par[cls]; a >= 0; a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k != NK_StatementsNode && k != NK_ProgramNode && !nt_is_class_or_mod_kind(k)) return 0;
  }
  return 1;
}

/* What the walk asks where header cls, or class hid ahead of it, is entered
   (superclass_maker_check): header cls, and what its call reads */
static int sm_note(Sm *s, int cls, int hid) {
  int on = hid >= 0 ? hid : cls;
  nt_node_set_int(s->nt, on, "super_maker_for", cls + 1);
  if (s->need[0]) nt_node_set_str(s->nt, on, "super_maker_need", s->need);
  return on;
}

/* Is def d's body `self` alone? */
static int sm_answers_self(const NodeTable *nt, int d) {
  int body = nt_ref(nt, d, "body"), n = 0;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  return n == 1 && nt_kind(nt, b[0]) == NK_SelfNode;
}

/* The superclass header cls gets for call sc: *hid the class to put ahead of
   it (-1 for a superclass that make only names), *ref the superclass; 0 when
   the call is left as it is */
static int sm_expand(Sm *s, int cls, int sc, int *hid, int *ref) {
  NodeTable *nt = s->nt;
  *hid = -1;
  s->hdr = cls;
  if (sm_class_new(nt, sc)) {
    if (sm_names_class(s, sc)) return 0;
    if (nt_ref(nt, sc, "block") < 0) return 0;   /* (refuse_superclass_exprs_at's) */
    s->def = -1;
    *hid = sm_build(s, sc, NULL, 0, sc);
    if (*hid < 0) return 0;
    *ref = sm_hidden_read(s, sc);
    sm_note(s, cls, *hid);
    return 1;
  }
  const char *name = nt_str(nt, sc, "name");
  int rv = nt_ref(nt, sc, "receiver"), an = 0;
  const int *av = nt_call_args(nt, sc, &an);
  char recv[800] = "";
  if (!name || nt_ref(nt, sc, "block") >= 0 || nt_safe_nav(nt, sc) || an > 8) return 0;
  if (rv >= 0 && (!nt_is_const_ref_kind(nt_kind(nt, rv)) || !sm_const_path(s, rv, sc, 1, recv, sizeof recv))) return 0;
  if (rv < 0) {
    char pre[16][256];
    int np = lexical_prefixes(nt, s->par, sc, pre, NULL, 16);
    if (np < 0) return 0;
    if (np) snprintf(recv, sizeof recv, "%s", pre[0]);
  }
  int d = sm_find_def(s, recv[0] ? recv : NULL, name);
  if (d < 0) return 0;
  s->def = d;
  /* the arguments, bound to required parameters */
  int ps = nt_ref(nt, d, "parameters"), rn = 0, kids = 0, ch;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  if (ps >= 0) for (NtChildIter it = nt_children(nt, ps); nt_child_next(nt, &it, &ch); ) kids++;
  if (rn != an || kids != rn) return 0;
  /* (a module's self is no superclass) */
  int owner = sm_def_owner(nt, s->par, d);
  int self = rv >= 0 && owner >= 0 && nt_kind(nt, owner) != NK_ModuleNode && sm_answers_self(nt, d);
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    int v = -1;
    char q[800];
    if (nt_is_const_ref_kind(k)) v = sm_const_path(s, av[i], sc, 1, q, sizeof q) ? incl_const_path_node(nt, av[i], q) : -1;
    else if (k == NK_SymbolNode || k == NK_IntegerNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode ||
             (self && (k == NK_FloatNode || k == NK_StringNode))) v = av[i];   /* (a body that is self reads none) */
    if (v < 0 || nt_kind(nt, rq[i]) != NK_RequiredParameterNode) return 0;
    s->b[s->nb++] = (SmBind){ nt_str(nt, rq[i], "name"), 0, v, NULL };
  }
  /* the body */
  int body = nt_ref(nt, d, "body"), bn = 0;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  const int *bb = nt_arr(nt, body, "body", &bn);
  if (!bn) return 0;
  int e = bb[0], nr = 0;
  if (nt_kind(nt, e) == NK_LocalVariableWriteNode) {
    const char *kn = nt_str(nt, e, "name");
    int last = bb[bn - 1];
    if (bn < 2 || nt_kind(nt, last) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, last, "name"), kn) || sm_bind(s, kn, 0)) return 0;
    e = nt_ref(nt, e, "value");
    nr = bn - 2;
    if (!sm_class_new(nt, e)) return 0;
    /* (Class.new's own arguments and block do not see the local yet) */
    s->b[s->nb++] = (SmBind){ kn, 0, -1, s->hidden };
  }
  else if (bn != 1) return 0;
  int *rest = sp_xmalloc(sizeof *rest * (size_t)(nr + 1));
  for (int i = 0; i < nr; i++) rest[i] = bb[i + 1];
  if (sm_class_new(nt, e) && !sm_names_class(s, e)) {
    *hid = sm_build(s, e, rest, nr, d);
    if (*hid >= 0) *ref = sm_hidden_read(s, sc);
  }
  else *ref = self ? incl_const_path_node(nt, rv, recv) : sm_arg(s, e, d);
  free(rest);
  if (nt_kind(nt, e) != NK_CallNode && (*ref < 0 || !nt_is_const_ref_kind(nt_kind(nt, *ref)))) return 0;
  if (nt_kind(nt, e) == NK_CallNode && *hid < 0) return 0;
  /* what the walk asks: make, and the class the call is on */
  int on = sm_note(s, cls, *hid);
  nt_node_set_int(nt, on, "super_maker", d + 1);
  nt_node_set_int(nt, on, "super_maker_self", rv < 0);
  if (recv[0]) nt_node_set_str(nt, on, "super_maker_recv", recv);
  return 1;
}

/* Which of the makers' names (sorted) are called, or named, by anything but a superclass? */
static unsigned char *sm_used(NodeTable *nt, const SmNames *makers) {
  static const char *const vis[] = { "private_class_method", "public_class_method", "module_function", "private", "public", "protected", NULL };
  const int *par = nt_parents(nt);
  unsigned char *used = sp_xcalloc((size_t)makers->n + 1, 1);
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *n = k == NK_CallNode ? nt_str(nt, id, "name") : an_literal_name(nt, id);
    int i = n && par[id] >= 0 ? sm_name_first(makers, n) : makers->n;
    if (!sm_name_at(makers, i, n) || used[i]) continue;
    int word = k != NK_CallNode && nt_kind(nt, par[id]) == NK_ArgumentsNode ? par[par[id]] : -1;
    if (word < 0 || !sm_is(nt_str(nt, word, "name"), vis)) used[i] = 1;
  }
  return used;
}
/* Does a class block (or none, -1) only declare methods? */
static int sm_declares_only(const NodeTable *nt, int blk) {
  static const char *const words[] = { "define_method", "attr_reader", "attr_writer", "attr_accessor", "private", "public", "protected", "alias_method", NULL };
  int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1, n = 0;
  if (body < 0) return 1;
  const int *b = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, b[i]) != NK_DefNode && nt_kind(nt, b[i]) != NK_AliasMethodNode &&
        !(nt_kind(nt, b[i]) == NK_CallNode && nt_ref(nt, b[i], "receiver") < 0 && sm_is(nt_str(nt, b[i], "name"), words))) return 0;
  return nt_kind(nt, body) == NK_StatementsNode;
}
/* make's body runs no more once its calls are written out. Its Class.new
   would still be made a class of the program, ahead of the method
   (desugar_class_new_blocks), with its hook and block run there: the body
   goes, and what reaches the method by a computed name raises. Where make
   has another use, it stays; 0 where that early run would show. */
static int sm_retire(NodeTable *nt, int used, int hook, int d) {
  int body = nt_ref(nt, d, "body");
  if (sm_answers_self(nt, d)) return 1;   /* (it makes no class: it stays) */
  if (used) {
    int ch, ok = 1, n = 0;
    const int *b = nt_arr(nt, body, "body", &n);
    if (n && nt_kind(nt, b[0]) == NK_LocalVariableWriteNode) ch = nt_ref(nt, b[0], "value");
    else ch = n ? b[0] : -1;
    if (ch >= 0 && nt_kind(nt, ch) == NK_CallNode) ok = !hook && sm_declares_only(nt, nt_ref(nt, ch, "block"));
    return ok;
  }
  int st = sm_node(nt, body, "StatementsNode"), call = sm_node(nt, body, "CallNode"), args = sm_node(nt, body, "ArgumentsNode");
  int ex = sm_node(nt, body, "ConstantReadNode");
  nt_node_set_str(nt, ex, "name", "NotImplementedError");
  int av[2] = { ex, nt_new_str_like(nt, body, "spinel: a method that builds a superclass is not supported through a computed name") };
  nt_node_set_arr(nt, args, "arguments", av, 2);
  nt_node_set_str(nt, call, "name", "raise");
  nt_node_set_ref(nt, call, "arguments", args);
  nt_node_set_arr(nt, st, "body", &call, 1);
  nt_node_set_ref(nt, d, "body", st);
  nt_subtree_blank(nt, body);
  return 1;
}

/* Puts the classes ahead of the headers they were built for: ahead[cls] is
   header cls's, -1 where make only names a class. Each list is written once. */
static void sm_place(Compiler *c, HostStep *h, const SmIndex *ix, const int *ahead) {
  NodeTable *nt = (NodeTable *)c->nt;
  int *next = sp_xcalloc((size_t)ix->n + 1, sizeof *next);   /* by list: 1 + where its next class is looked for */
  for (int cls = 0; cls < ix->n; cls++) {
    if (ahead[cls] <= 0) continue;
    int list = ix->par[cls], owner = ix->par[list], bn = 0;
    if (!next[list]) {
      const int *bb = nt_arr(nt, list, "body", &bn);
      int *nb = sp_xmalloc(sizeof *nb * (size_t)(2 * bn + 1)), n = 0;
      for (int i = 0; i < bn; i++) {
        if (bb[i] < ix->n && ahead[bb[i]] > 0) nb[n++] = ahead[bb[i]];
        nb[n++] = bb[i];
      }
      nt_node_set_arr(nt, list, "body", nb, n);
      free(nb);
      next[list] = 1;
    }
    const int *bb = nt_arr(nt, list, "body", &bn);
    int at = next[list] - 1;
    while (at < bn && bb[at] != ahead[cls]) at++;
    if (owner >= 0 && !class_def_opens_frame(nt, owner)) owner = -1;
    next[list] = at + 1 + host_splice(c, h, owner, list, at, 1, NULL, NULL);
    comp_grow_node_arrays(c);
  }
  free(next);
}

/* Does a def of class header cls's class call super where the block of its superclass, the record call sc, has a def of
   the name? The two are methods of two classes: a record's block is read as the body of the class below it otherwise. */
static int sm_record_super(const SmIndex *ix, const NodeTable *nt, int cls, int sc) {
  static const NodeKind sup[] = { NK_SuperNode, NK_ForwardingSuperNode };
  int blk = nt_ref(nt, sc, "block"), body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1, n = 0;
  const char *cn = class_def_name(nt, cls);
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int i = 0; cn && i < n; i++) {
    const char *m = nt_kind(nt, b[i]) == NK_DefNode ? nt_str(nt, b[i], "name") : NULL;
    if (!m) continue;
    for (int j = sm_name_first(&ix->defs, m); sm_name_at(&ix->defs, j, m); j++) {
      int d = ix->defs.v[j].id, o = sm_def_owner(nt, ix->par, d);
      if (o >= 0 && sp_streq(class_def_name(nt, o), cn) && (nt_ref(nt, d, "receiver") >= 0) == (nt_ref(nt, b[i], "receiver") >= 0) &&
          nt_subtree_has_any_kind(nt, nt_ref(nt, d, "body"), sup, 2)) return 1;
    }
  }
  return 0;
}
int desugar_superclass_maker(Compiler *c, HostStep *h) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0, serial = 0;
  SmIndex ix = { 0 };
  SmNames makers = { 0 };   /* the makers by name, each once, and the header that first calls each */
  int *hdrs = NULL, *ahead = NULL;
  for (int cls = 0; cls < n0; cls++) {
    int sc = nt_kind(nt, cls) == NK_ClassNode ? class_def_super(nt, cls) : -1;
    if (sc < 0 || nt_kind(nt, sc) != NK_CallNode) continue;
    int record = class_def_is_record_call(nt, sc);
    if (record && nt_ref(nt, sc, "block") < 0) continue;
    Sm s; memset(&s, 0, sizeof s);
    if (!ix.par) {
      sm_index_make(nt, &ix);
      hdrs = sp_xcalloc((size_t)ix.n + 1, sizeof *hdrs);
      ahead = sp_xcalloc((size_t)ix.n + 1, sizeof *ahead);
    }
    s.c = c; s.nt = nt; s.par = ix.par; s.ix = &ix;
    int list = s.par[cls], hid = -1, ref = -1;
    if (list < 0 || nt_kind(nt, list) != NK_StatementsNode || !sm_runs_once(nt, s.par, cls)) continue;
    /* (a number desugar_class_new_blocks does not reach) */
    snprintf(s.hidden, sizeof s.hidden, "SpinelAnonClass%d", 1000001 + serial);
    if (record && !sm_record_super(&ix, nt, cls, sc)) continue;
    if (record) {   /* SpinelAnonClass<n> = Struct.new(:a) { .. }, ahead of the header */
      s.def = -1;
      hid = sm_node(nt, sc, "ConstantWriteNode");
      ref = sm_hidden_read(&s, sc);
      nt_node_set_str(nt, hid, "name", s.hidden);
      nt_node_set_ref(nt, hid, "value", sc);
      nt_node_set_int(nt, cls, "anon_super", 1);
    }
    int ok = record || sm_expand(&s, cls, sc, &hid, &ref);
    comp_grow_node_arrays(c);
    if (!ok) continue;
    serial++;
    changed = 1;
    if (s.def >= 0 && !hdrs[s.def]) {
      hdrs[s.def] = cls + 1;
      sm_name_add(&makers, nt_str(nt, s.def, "name"), s.def);
    }
    nt_node_set_ref(nt, cls, "superclass", ref);
    if (!record) nt_subtree_blank(nt, sc);
    ahead[cls] = hid;
  }
  if (changed) sm_place(c, h, &ix, ahead);
  if (makers.n) {
    sm_name_sort(&makers);
    unsigned char *used = sm_used(nt, &makers);
    int hook = ct_method_defined(nt, "inherited"), bad = -1;
    for (int i = 0; i < makers.n; i++) {
      int d = makers.v[i].id;
      if (!sm_retire(nt, used[sm_name_first(&makers, makers.v[i].name)], hook, d) && (bad < 0 || hdrs[d] < bad)) bad = hdrs[d];
    }
    if (bad >= 0) refuse_superclass_expr(c, bad - 1, SUPERCLASS_CALL_WHAT);
    free(used);
    comp_grow_node_arrays(c);
  }
  free(makers.v); free(hdrs); free(ahead);
  sm_index_free(&ix);
  return changed;
}

/* The program's headers and plain constant writes where the walk is, by full path: read again once one of them, or what is around it, is edited */
static const SmNames *sm_walk_consts(const NodeTable *nt) {
  static SmNames l;
  static const NodeTable *k_nt;
  static unsigned k_ver, k_par;
  if (k_nt == nt && k_ver == nt->const_ver && k_par == nt->par_ver) return &l;
  const int *par = nt_parents((NodeTable *)nt);
  sm_names_free(&l, 1);
  for (int id = 0; id < nt->count; id++) {
    char q[900];
    if ((nt_is_class_or_mod_kind(nt_kind(nt, id)) || nt_kind(nt, id) == NK_ConstantWriteNode) && sm_const_qualified(nt, par, id, q, sizeof q))
      sm_name_add(&l, sp_xstrdup(q), id);
  }
  sm_name_sort(&l);
  k_nt = nt; k_ver = nt->const_ver; k_par = nt->par_ver;
  return &l;
}
/* The class of the program that full path `path` names where the walk is, or -1 */
static int sm_class_at(Compiler *c, const char *path) {
  const SmNames *l = sm_walk_consts(c->nt);
  for (int i = sm_name_first(l, path); sm_name_at(l, i, path); i++) {
    int k = nt_is_class_or_mod_kind(nt_kind(c->nt, l->v[i].id)) ? elab_header_class(c, l->v[i].id, NULL, NULL) : -1;
    if (k >= 0) return k;
  }
  return -1;
}
/* Does a definition of constant `want`, other than header but, certainly run
   ahead of p (sure), or may one? */
static int sm_defined_before(Compiler *c, const char *want, int but, LoadPoint p, int sure) {
  const SmNames *l = sm_walk_consts(c->nt);
  for (int i = sm_name_first(l, want); sm_name_at(l, i, want); i++) {
    int id = l->v[i].id;
    if (id == but) continue;
    LoadPoint a = elab_point_of(c, id);
    if (a.region < 0) continue;
    int o = elab_cmp(a, p);
    if (sure ? o == PROG_BEFORE && !elab_point_may(c, id) : o != PROG_AFTER) return 1;
  }
  return 0;
}
void superclass_maker_check(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int hdr = (int)nt_int(nt, id, "super_maker_for", 0) - 1, def = (int)nt_int(nt, id, "super_maker", 0) - 1;
  if (hdr < 0) return;
  const char *recv = nt_str(nt, id, "super_maker_recv"), *name = def >= 0 ? nt_str(nt, def, "name") : NULL;
  int self = (int)nt_int(nt, id, "super_maker_self", 0), ok = def < 0;   /* (a Class.new in the header calls no make) */
  LoadPoint p = elab_point_of(c, id);
  int cls = recv ? sm_class_at(c, recv) : -1;
  const LrDef *d = NULL;
  if (p.region >= 0 && name && !elab_name_body_held(c, name, -1) && (!recv || cls >= 0)) {
    int r = recv ? elab_method_at(c, cls, name, 1, p, &d) : ELAB_NO, step = EMC_NONE;
    if (r == ELAB_YES) ok = (self || elab_method_vis_at(c, cls, name, 1, p) == SP_VIS_PUBLIC) && elab_opaque_before(c, cls, p) == ELAB_NO;
    else if (r == ELAB_NO && self) ok = elab_main_chain_at(c, name, p, recv != NULL, &d, &step) == ELAB_YES && step == EMC_OWN;
    ok = ok && d && (d->kind == LR_DEF || d->kind == LR_COPY) && !d->may && d->node == def;
  }
  /* what the call reads is there, and X is not (its superclass would not match) */
  const char *need = nt_str(nt, id, "super_maker_need");
  char w[800], q[600];
  for (int n; ok && need && sscanf(need, " %799s%n", w, &n) == 1; need += n) ok = sm_defined_before(c, w, -1, p, 1);
  if (ok) ok = def_qualified(nt, nt_parents((NodeTable *)nt), hdr, q, sizeof q) && !sm_defined_before(c, q, hdr, p, 0);
  if (!ok) refuse_superclass_expr(c, hdr, SUPERCLASS_CALL_WHAT);
}
