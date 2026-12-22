/* analyze_core_extend.c -- `obj.extend(M)` on a Hash or an Array (#16373).

   A Hash or an Array has no class a singleton subclass could stand on, as an
   object of a program class has (register_singleton_defs). Its extend sets a
   mark on the object instead, the number of the module (sp_core_extend: an
   entry in the runtime's side table of builtin values, which the collector
   drops with the object), and a call the object can be the receiver of asks
   for the mark:

     h.extend(M)          ->  __core_extend(h, 1)
     h.foo(x)             ->  __core_extended(h, 1) ? h.__cx1_0(x) : h.foo(x)
     h.respond_to?(:foo)  ->  __core_extended(h, 1) ? true : h.respond_to?(:foo)

   M's methods are compiled as methods of a reopened Hash or Array under names
   of their own, in M's body, so their constants resolve as in M.

   Which calls those are is read off the program as written, before the walk
   registers it: every literal, `Hash.new` or `Array.new` the extended variable
   can hold is followed forward through assignments, branches, instance
   variables, constants, arguments and return values. A program that extends no
   Hash or Array is not touched. Where the object goes somewhere the trace
   cannot follow (into a container, a block, a call whose method is not known),
   the extend stays refused, and the refusal names that place: a call past it
   would answer as a plain Hash or Array. */
#include "analyze_internal.h"
#include "ast_build.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "value_pos.h"

/* a def the program writes, or an alias of one */
typedef struct {
  int node;              /* the DefNode */
  const char *name;
  const char *owner;     /* the path of the class or module around it, "" at the top level */
  unsigned char cside;   /* a class method */
  unsigned char inblock; /* written in a block, its owner is not the path: 1 (refine, class_eval), 2 a class of its own (Struct.new) */
  int hidden;            /* number of the extended module it is a copy of, 0 for the program's own */
  unsigned char self_in; /* the object is its self (this run) */
  unsigned char ret;     /* it may answer the object (this run) */
} CxDef;
typedef struct { const char *neu, *old, *owner; } CxAlias;
typedef struct { const char *path, *sup; int node; unsigned char is_mod, core_mixin; } CxMod;

/* a variable the object may be in */
typedef enum { CXV_LOCAL, CXV_IVAR, CXV_CONST } CxVarKind;
typedef struct { CxVarKind kind; int home; const char *cls; const char *name; } CxVar;

/* what a call the object is the receiver of becomes */
typedef enum { CXS_METHOD, CXS_MISSING, CXS_TRUE, CXS_ASK_MISSING } CxSiteKind;
typedef struct { int call; int num; CxSiteKind kind; const char *callee; int def; } CxSite;

/* one module and one builtin class it extends */
typedef struct {
  int num;               /* the mark */
  const char *path;      /* the module */
  const char *cls;       /* "Hash" or "Array" */
  int host, hostbody;    /* the class node of the copies, and the module's body it is in */
  int bad;               /* the site that stopped the trace, -1 for none */
  char why[400];
} CxGroup;

typedef struct {
  Compiler *c;
  NodeTable *nt;
  int *par;              /* parents of the nodes a root reaches; -1 for a root, -2 for a node none does */
  int npar;
  CxDef *defs; int ndefs, cdefs;
  CxAlias *al; int nal, cal;
  CxMod *mods; int nmods, cmods;
  int *calls; int ncalls, ccalls;
  char **strs; int nstrs, cstrs;
  int *supers; int nsupers, csupers;
  int has_prepend, has_computed_def, has_core_mixin;
  int salt;              /* in the temporaries' names: no local of the program is written with it */
  int computed_alias;    /* an alias_method of a name known only when it runs, -1 for none */
  CxGroup *g; int ng, cg;
  /* this run */
  CxGroup *cur;
  unsigned char *seen;
  int *work; int nwork, cwork;
  CxVar *vars; int nvars, cvars;
  CxSite *sites; int nsites, csites;
} Cx;

static const char *cx_keep(Cx *x, char *s) {
  SP_VEC_ENSURE(x->strs, x->cstrs, x->nstrs + 1, 32);
  x->strs[x->nstrs++] = s;
  return s;
}
static const char *cx_path_join(Cx *x, const char *a, const char *b) {
  size_t n = strlen(a) + strlen(b) + 3;
  char *s = sp_xmalloc(n);
  snprintf(s, n, "%s%s%s", a, a[0] ? "::" : "", b);
  return cx_keep(x, s);
}
/* a constant read or path as written, "" at its front for `::X`; NULL when it is not one of constants alone */
static const char *cx_const_text(Cx *x, int id, int *rooted) {
  NodeTable *nt = x->nt;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ConstantReadNode) return nt_str(nt, id, "name");
  if (k != NK_ConstantPathNode) return NULL;
  const char *leaf = nt_str(nt, id, "name");
  int p = nt_ref(nt, id, "parent");
  if (!leaf) return NULL;
  if (p < 0) { *rooted = 1; return leaf; }
  const char *up = cx_const_text(x, p, rooted);
  return up ? cx_path_join(x, up, leaf) : NULL;
}
static int cx_mod_at(const Cx *x, const char *path) {
  for (int i = 0; i < x->nmods; i++) if (sp_streq(x->mods[i].path, path)) return i;
  return -1;
}
/* the class or module a constant names, read in `scope`: the innermost scope that has it, -1 for none the program writes */
static int cx_resolve_mod(Cx *x, int id, const char *scope) {
  int rooted = 0;
  const char *t = cx_const_text(x, id, &rooted);
  if (!t) return -1;
  if (!rooted) {
    char *s = sp_xstrdup(scope);
    while (s[0]) {
      int m = cx_mod_at(x, cx_path_join(x, s, t));
      if (m >= 0) { free(s); return m; }
      char *cut = NULL;
      for (char *q = strstr(s, "::"); q; q = strstr(q + 2, "::")) cut = q;
      if (cut) *cut = 0;
      else s[0] = 0;
    }
    free(s);
  }
  return cx_mod_at(x, t);
}

/* ---- the program as written ---- */

static int cx_args(const NodeTable *nt, int call, const int **av) {
  int n = 0;
  int a = nt_ref(nt, call, "arguments");
  *av = a >= 0 ? nt_arr(nt, a, "arguments", &n) : NULL;
  return *av ? n : 0;
}
static const char *cx_name_arg(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_SymbolNode) return nt_str(nt, id, "value");
  if (k == NK_StringNode) return nt_str(nt, id, "content");
  return NULL;
}
static int cx_is_core_owner(const char *p) {
  static const char *const N[] = { "Hash", "Array", "Object", "Kernel", "BasicObject", "Enumerable", "Comparable", NULL };
  for (int i = 0; N[i]; i++) if (sp_streq(p, N[i])) return 1;
  return 0;
}

static void cx_index(Cx *x, int id, int parent, const char *owner, int cside, int inblock);
static void cx_index_kids(Cx *x, int id, const char *owner, int cside, int inblock) {
  int n = 0, cap = 0, *kids = NULL, ch;
  for (NtChildIter ci = nt_children(x->nt, id); nt_child_next(x->nt, &ci, &ch); ) {
    SP_VEC_ENSURE(kids, cap, n + 1, 8);
    kids[n++] = ch;
  }
  for (int i = 0; i < n; i++) cx_index(x, kids[i], id, owner, cside, inblock);
  free(kids);
}
static void cx_index(Cx *x, int id, int parent, const char *owner, int cside, int inblock) {
  NodeTable *nt = x->nt;
  if (id < 0 || id >= x->npar || x->par[id] != -2) return;
  x->par[id] = parent;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    int rooted = 0;
    const char *t = cx_const_text(x, nt_ref(nt, id, "constant_path"), &rooted);
    const char *path = !t ? "?" : rooted ? t : cx_path_join(x, owner, t);
    int m = cx_mod_at(x, path);
    if (m < 0) {
      SP_VEC_ENSURE(x->mods, x->cmods, x->nmods + 1, 16);
      m = x->nmods++;
      x->mods[m] = (CxMod){ path, NULL, id, k == NK_ModuleNode, 0 };
    }
    int sup = k == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
    if (sup >= 0 && !x->mods[m].sup) {
      int r2 = 0;
      const char *st = cx_const_text(x, sup, &r2);
      x->mods[m].sup = st ? st : "?";
    }
    cx_index_kids(x, id, path, 0, inblock);
    return;
  }
  if (k == NK_SingletonClassNode) {
    int e = nt_ref(nt, id, "expression");
    cx_index_kids(x, id, owner, nt_kind(nt, e) == NK_SelfNode ? 1 : cside, nt_kind(nt, e) == NK_SelfNode ? inblock : 1);
    return;
  }
  if (k == NK_DefNode) {
    int r = nt_ref(nt, id, "receiver");
    CxDef d = { id, nt_str(nt, id, "name"), owner, (unsigned char)(cside || r >= 0), (unsigned char)inblock, 0, 0, 0 };
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) d.inblock = 1;
    if (d.name) {
      SP_VEC_ENSURE(x->defs, x->cdefs, x->ndefs + 1, 64);
      x->defs[x->ndefs++] = d;
    }
    cx_index_kids(x, id, owner, d.cside, inblock);
    return;
  }
  if (k == NK_AliasMethodNode) {
    const char *a = cx_name_arg(nt, nt_ref(nt, id, "new_name")), *b = cx_name_arg(nt, nt_ref(nt, id, "old_name"));
    if (a && b) { SP_VEC_ENSURE(x->al, x->cal, x->nal + 1, 16); x->al[x->nal++] = (CxAlias){ a, b, owner }; }
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    const int *av; int n = cx_args(nt, id, &av);
    SP_VEC_ENSURE(x->calls, x->ccalls, x->ncalls + 1, 256);
    x->calls[x->ncalls++] = id;
    if (nm && sp_streq(nm, "alias_method") && n == 2) {
      const char *a = cx_name_arg(nt, av[0]), *b = cx_name_arg(nt, av[1]);
      if (a && b) { SP_VEC_ENSURE(x->al, x->cal, x->nal + 1, 16); x->al[x->nal++] = (CxAlias){ a, b, owner }; }
      else { x->has_computed_def = 1; x->computed_alias = id; }
    }
    else if (nm && (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method")) && (n < 1 || !cx_name_arg(nt, av[0])))
      x->has_computed_def = 1;
    else if (nm && sp_streq(nm, "prepend") && n > 0 && nt_is_const_ref_kind(nt_kind(nt, av[0]))) x->has_prepend = 1;
    if (nm && (sp_streq(nm, "include") || sp_streq(nm, "prepend") || sp_streq(nm, "send"))) {
      int r = nt_ref(nt, id, "receiver"), rooted = 0;
      const char *on = r < 0 || nt_kind(nt, r) == NK_SelfNode ? owner : cx_const_text(x, r, &rooted);
      if (on && on[0] && cx_is_core_owner(on) && !nt_int(nt, id, "node_bi", 0)) x->has_core_mixin = 1;
    }
  }
  if (nt_is_super_kind(k)) {
    SP_VEC_ENSURE(x->supers, x->csupers, x->nsupers + 1, 16);
    x->supers[x->nsupers++] = id;
  }
  if (k == NK_LambdaNode) inblock = 1;
  else if (k == NK_BlockNode) {
    int r = nt_kind(nt, parent) == NK_CallNode ? nt_ref(nt, parent, "receiver") : -1, rooted = 0;
    const char *on = r >= 0 ? cx_const_text(x, r, &rooted) : NULL, *nm = on ? nt_str(nt, parent, "name") : NULL;
    int own = nm && ((sp_streq(nm, "new") && (sp_streq(on, "Struct") || sp_streq(on, "Class"))) || (sp_streq(nm, "define") && sp_streq(on, "Data")));
    inblock = own ? 2 : 1;
  }
  cx_index_kids(x, id, owner, cside, inblock);
}
static void cx_index_free(Cx *x) {
  free(x->par); x->par = NULL;
  x->ndefs = x->nal = x->nmods = x->ncalls = x->nsupers = 0;
  x->computed_alias = -1;
  x->has_prepend = x->has_computed_def = x->has_core_mixin = 0;
}
static void cx_index_all(Cx *x) {
  cx_index_free(x);
  x->npar = x->nt->count;
  x->par = sp_xmalloc(sizeof(int) * (size_t)(x->npar + 1));
  for (int i = 0; i < x->npar; i++) x->par[i] = -2;
  for (int r = 0; r < nt_nroots(x->nt); r++) cx_index(x, nt_root(x->nt, r), -1, "", 0, 0);
}

/* the node whose locals `id` reads: its def, class body or file */
static int cx_home(const Cx *x, int id) {
  int n = id;
  while (x->par[n] >= 0) {
    n = x->par[n];
    if (nt_is_scope_owner_kind(nt_kind(x->nt, n)) || nt_is_class_mod_def_kind(nt_kind(x->nt, n)) ||
        nt_kind(x->nt, n) == NK_SingletonClassNode) return n;
  }
  return n;
}
static const CxDef *cx_def_at(const Cx *x, int node) {
  for (int i = 0; i < x->ndefs; i++) if (x->defs[i].node == node) return &x->defs[i];
  return NULL;
}
/* the class or module path around `id`, and whether its self is on the class side */
static const char *cx_scope_path(const Cx *x, int id, int *cside, const CxDef **in) {
  for (int n = id; n >= 0; n = x->par[n]) {
    NodeKind k = nt_kind(x->nt, n);
    if (k == NK_DefNode && n != id) {
      const CxDef *d = cx_def_at(x, n);
      if (d) { if (cside) *cside = d->cside; if (in) *in = d; return d->owner; }
    }
    if ((k == NK_ClassNode || k == NK_ModuleNode) && n != id) {
      if (cside) *cside = 1;
      for (int m = 0; m < x->nmods; m++) if (x->mods[m].node == n) return x->mods[m].path;
      /* (a reopening: the path its first def or body has) */
      int rooted = 0;
      const char *t = cx_const_text((Cx *)x, nt_ref(x->nt, n, "constant_path"), &rooted);
      if (!t) return "?";
      return rooted ? t : cx_path_join((Cx *)x, cx_scope_path(x, n, NULL, NULL), t);
    }
  }
  if (cside) *cside = 0;
  return "";
}

/* ---- the extended module ---- */

/* the hidden copy of the group's module's method `name`, -1 for none */
static int cx_hidden(const Cx *x, const CxGroup *g, const char *name, const char **callee);

typedef struct { const char *name; int def; } CxMethod;
/* the module's own methods, NULL in *why when it is one a mark can stand for */
static int cx_module_methods(Cx *x, const char *path, CxMethod **out, const char **why, int *bodyp) {
  NodeTable *nt = x->nt;
  int n = 0, cap = 0, nbody = 0;
  *out = NULL; *why = NULL; *bodyp = -1;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    if (m >= x->npar || x->par[m] == -2) continue;
    int rooted = 0;
    const char *t = cx_const_text(x, nt_ref(nt, m, "constant_path"), &rooted);
    if (!t) continue;
    if (!sp_streq(rooted ? t : cx_path_join(x, cx_scope_path(x, m, NULL, NULL), t), path)) continue;
    for (int p = x->par[m]; p >= 0; p = x->par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk != NK_StatementsNode && pk != NK_ProgramNode && pk != NK_ClassNode && pk != NK_ModuleNode)
        *why = "is defined under a condition or in a block";
    }
    if (nbody++) *why = "is opened more than once";
    int body = nt_ref(nt, m, "body"), bn = 0;
    if (body < 0) continue;
    if (nt_kind(nt, body) != NK_StatementsNode) { *why = "has a rescue in its body"; continue; }
    *bodyp = body;
    const int *st = nt_arr(nt, body, "body", &bn);
    for (int i = 0; i < bn; i++) {
      NodeKind k = nt_kind(nt, st[i]);
      if (k == NK_ConstantWriteNode || k == NK_NilNode || nt_int(nt, st[i], "core_extend_host", 0)) continue;
      if (k != NK_DefNode) { *why = "has more than plain method definitions and constants in its body"; continue; }
      const char *dn = nt_str(nt, st[i], "name");
      if (nt_ref(nt, st[i], "receiver") >= 0) {
        if (dn && (sp_streq(dn, "extended") || sp_streq(dn, "extend_object"))) *why = "defines a hook of extend";
        continue;
      }
      for (int j = 0; j < n; j++) if (sp_streq((*out)[j].name, dn)) *why = "defines a method twice";
      SP_VEC_ENSURE(*out, cap, n + 1, 8);
      (*out)[n++] = (CxMethod){ dn, st[i] };
    }
  }
  if (!nbody) *why = "is not a module the program writes";
  return n;
}
static int cx_builtin_answers(const char *cls, const char *name) {
  const char *const up[] = { cls, "Enumerable", "Object", "Kernel", "BasicObject" };
  for (size_t i = 0; i < sizeof up / sizeof *up; i++) if (builtin_owns_public_instance_method(up[i], name)) return 1;
  return 0;
}
/* a method whose own override another part of the compiler reads by name, or whose body names itself */
static const char *cx_method_unfit(Cx *x, const char *cls, const CxMethod *m) {
  NodeTable *nt = x->nt;
  static const char *const N[] = { "respond_to?", "is_a?", "kind_of?", "instance_of?", "class", "send", "__send__", "public_send",
    "object_id", "__id__", "extend", "singleton_class", "method", "initialize", "initialize_copy", "initialize_dup", "initialize_clone",
    "dup", "clone", "freeze", "frozen?", "equal?", "!", "nil?", NULL };
  for (int i = 0; N[i]; i++) if (sp_streq(m->name, N[i])) return "overrides a method the mark does not dispatch";
  int n = 0; const char *bad = NULL;
  int root = m->def, *ids = nt_subtree_ids(nt, &root, 1, &n);
  int answers = cx_builtin_answers(cls, m->name);
  for (int i = 0; i < n && !bad; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    const char *nm = k == NK_CallNode ? nt_str(nt, ids[i], "name") : NULL;
    if (ids[i] != root && (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode))
      bad = "defines a method or class in a method";
    else if (nm && (sp_streq(nm, "__method__") || sp_streq(nm, "__callee__") || sp_streq(nm, "binding")))
      bad = "has a method that asks for its own name or binding";
    else if (nt_is_super_kind(k)) {
      if (sp_streq(m->name, "respond_to_missing?")) continue;
      if (!answers) bad = "has a method whose super is no method of the object";
      else if (k == NK_ForwardingSuperNode && nt_ref(nt, root, "parameters") >= 0)
        bad = "has a method with parameters and a bare super";
      else if (nt_ref(nt, ids[i], "block") >= 0) bad = "has a super with a block";
    }
  }
  free(ids);
  return bad;
}
/* `super` in a copy is the builtin's method on self, and false in respond_to_missing? */
static void cx_lower_super(NodeTable *nt, int def, const char *name) {
  int n = 0, *ids = nt_subtree_ids(nt, &def, 1, &n);
  for (int i = 0; i < n; i++) {
    if (!nt_is_super_kind(nt_kind(nt, ids[i]))) continue;
    if (sp_streq(name, "respond_to_missing?")) { nt_node_reset_keep_loc(nt, ids[i], "FalseNode"); continue; }
    int args = nt_kind(nt, ids[i]) == NK_SuperNode ? nt_ref(nt, ids[i], "arguments") : -1;
    nt_node_reset_keep_loc(nt, ids[i], "CallNode");
    nt_node_set_str(nt, ids[i], "name", name);
    nt_node_set_ref(nt, ids[i], "receiver", nt_new_node(nt, "SelfNode"));
    if (args >= 0) nt_node_set_ref(nt, ids[i], "arguments", args);
    nt_node_set_int(nt, ids[i], "core_extend_super", 1);
    nt_node_set_int(nt, def, "core_extend_supers", 1);
  }
  free(ids);
}
static void cx_hidden_name(char *buf, size_t cap, int num, const char *name) {
  char tail[40]; size_t j = 0;
  for (size_t i = 0; name[i] && j + 4 < sizeof tail; i++) {
    unsigned char ch = (unsigned char)name[i];
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_') tail[j++] = (char)ch;
    else j += (size_t)snprintf(tail + j, sizeof tail - j, "%02x", ch);
  }
  tail[j < sizeof tail ? j : sizeof tail - 1] = 0;
  snprintf(buf, cap, "__cx%d_%08x_%s", num, (unsigned)sp_strhash(name), tail);
}
/* the copies of the module's methods in `class ::Hash` in its body, whose nodes stand where the originals do */
static void cx_make_copies(Cx *x, CxGroup *g, const CxMethod *ms, int n, int body) {
  NodeTable *nt = x->nt;
  int at = nt->count;
  int *defs = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  for (int i = 0; i < n; i++) {
    char hn[96];
    cx_hidden_name(hn, sizeof hn, g->num, ms[i].name);
    int d = nt_clone_subtree(nt, ms[i].def);
    cx_lower_super(nt, d, ms[i].name);
    nt_node_set_str(nt, d, "name", hn);
    nt_node_set_str(nt, d, "core_extend_of", ms[i].name);
    nt_node_set_int(nt, d, "core_extend_num", g->num);
    nt_pass_flag_set(nt, d, NT_PF_PRIVATE_HELPER);   /* no Ruby method (comp_scope_is_private_helper) */
    defs[i] = d;
  }
  int cp = nt_new_node(nt, "ConstantPathNode");
  nt_node_set_str(nt, cp, "name", g->cls);
  nt_node_set_ref(nt, cp, "parent", -1);
  int cls = nt_new_node(nt, "ClassNode");
  nt_node_set_ref(nt, cls, "constant_path", cp);
  nt_node_set_ref(nt, cls, "superclass", -1);
  nt_node_set_ref(nt, cls, "body", ast_stmts(nt, defs, n));
  nt_node_set_int(nt, cls, "core_extend_host", 1);   /* (no part of the module as written: the other builtin's copies skip it) */
  free(defs);
  int bn = 0;
  const int *st = nt_arr(nt, body, "body", &bn);
  int *ns = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  /* ahead of the module's own statements, whose last is the body's value */
  ns[0] = cls;
  for (int i = 0; i < bn; i++) ns[i + 1] = st[i];
  nt_node_set_arr(nt, body, "body", ns, bn + 1);
  free(ns);
  comp_stamp_nodes_from(x->c, at, body);
  g->host = cls; g->hostbody = body;
}
static void cx_drop_copies(Cx *x, CxGroup *g) {
  if (g->host < 0) return;
  int bn = 0, m = 0;
  const int *st = nt_arr(x->nt, g->hostbody, "body", &bn);
  int *ns = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  for (int i = 0; i < bn; i++) if (st[i] != g->host) ns[m++] = st[i];
  nt_node_set_arr(x->nt, g->hostbody, "body", ns, m);
  free(ns);
  nt_subtree_blank(x->nt, g->host);
  g->host = -1;
}
static int cx_hidden(const Cx *x, const CxGroup *g, const char *name, const char **callee) {
  for (int i = 0; i < x->ndefs; i++) {
    if (x->defs[i].hidden != g->num) continue;
    const char *of = nt_str(x->nt, x->defs[i].node, "core_extend_of");
    if (of && sp_streq(of, name)) { if (callee) *callee = x->defs[i].name; return i; }
  }
  return -1;
}

/* ---- the trace ---- */

static void cx_stop(Cx *x, int at, const char *fmt, const char *a) {
  if (x->cur->bad >= 0) return;
  x->cur->bad = at;
  snprintf(x->cur->why, sizeof x->cur->why, fmt, a ? a : "");
}
static void cx_value(Cx *x, int id) {
  if (id < 0 || id >= x->npar || x->par[id] == -2 || x->seen[id]) return;
  x->seen[id] = 1;
  SP_VEC_ENSURE(x->work, x->cwork, x->nwork + 1, 64);
  x->work[x->nwork++] = id;
}
static int cx_mod_descends(const Cx *x, const char *a, const char *b) {   /* is class a b or below it, by its written superclass */
  for (int d = 0; d < 64 && a; d++) {
    if (sp_streq(a, b)) return 1;
    int m = cx_mod_at(x, a);
    if (m < 0 || !x->mods[m].sup) return 0;
    const char *sup = x->mods[m].sup, *next = NULL;
    size_t n = strlen(sup);
    for (int i = 0; i < x->nmods; i++) {
      size_t pn = strlen(x->mods[i].path);
      if (pn >= n && sp_streq(x->mods[i].path + pn - n, sup)) { next = x->mods[i].path; break; }
    }
    if (next && sp_streq(next, a)) return 0;
    a = next;
  }
  return 0;
}
/* can an instance variable of class a and one of class b be one object's: not when both are classes apart */
static int cx_ivar_related(const Cx *x, const char *a, const char *b) {
  if (sp_streq(a, b)) return 1;
  int ma = cx_mod_at(x, a), mb = cx_mod_at(x, b);
  if (ma < 0 || mb < 0 || x->mods[ma].is_mod || x->mods[mb].is_mod) return 1;
  return cx_mod_descends(x, a, b) || cx_mod_descends(x, b, a);
}
static int cx_attr_declares(const Cx *x, const char *name, int writer) {
  for (int i = 0; i < x->ncalls; i++) {
    const char *nm = nt_str(x->nt, x->calls[i], "name");
    if (!nm || !(sp_streq(nm, "attr_accessor") || sp_streq(nm, "attr") || sp_streq(nm, writer ? "attr_writer" : "attr_reader"))) continue;
    const int *av; int n = cx_args(x->nt, x->calls[i], &av);
    for (int j = 0; j < n; j++) { const char *s = cx_name_arg(x->nt, av[j]); if (!s || sp_streq(s, name)) return 1; }
  }
  return 0;
}
enum { CX_MAX_CANDS = 64 };
static void cx_enter_self(Cx *x, int di);
static int cx_word_in(const char *list, const char *w);
static int cx_candidates(Cx *x, int call, int *out, int *exact);
static int cx_alias_reaches(const Cx *x, const char *neu, const char *old, int depth) {   /* is `neu` the name `old`, or an alias of it */
  if (sp_streq(neu, old)) return 1;
  for (int a = 0; a < x->nal && depth < 16; a++)
    if (sp_streq(x->al[a].neu, neu) && cx_alias_reaches(x, x->al[a].old, old, depth + 1)) return 1;
  return 0;
}
/* does a def, alias or define_method written in `owner` reach the object as a method of its class */
static int cx_owner_reaches(const Cx *x, const char *owner) {
  if (cx_is_core_owner(owner)) return sp_streq(owner, x->cur->cls) || !(sp_streq(owner, "Hash") || sp_streq(owner, "Array"));
  int m = x->has_core_mixin ? cx_mod_at(x, owner) : -1;
  return m >= 0 && x->mods[m].is_mod;
}
/* something calls `name` on the object without the program naming it: 1 when that cannot be dispatched (the module has
   one, or the program's own is not a plain def), else the program's own def for the class has the object as its self */
static int cx_hook(Cx *x, const char *name) {
  if (cx_hidden(x, x->cur, name, NULL) >= 0) return 1;
  for (int i = 0; i < x->ndefs; i++) {
    const CxDef *d = &x->defs[i];
    if (d->hidden || !sp_streq(d->name, name) || nt_int(x->nt, d->node, "node_bi", 0)) continue;
    if (d->inblock == 1) return 1;
    if (d->inblock || d->cside || !cx_owner_reaches(x, d->owner)) continue;
    if (!strncmp(name, "to_", 3) && !sp_streq(name, "to_s") && !sp_streq(name, "to_str")) return 1;   /* (may answer the object) */
    cx_enter_self(x, i);
  }
  for (int a = 0; a < x->nal; a++) if (sp_streq(x->al[a].neu, name) && cx_owner_reaches(x, x->al[a].owner)) return 1;
  return 0;
}
/* `name`, a method of the program (def di, or an attribute reader for -1), may answer the object: every way to call it */
static void cx_answered(Cx *x, const char *name, int di, const char *owner) {
  const NodeTable *nt = x->nt;
  if (sp_streq(name, "initialize")) return;   /* (`new` answers the instance) */
  if (sp_streq(name, "method_missing")) { cx_stop(x, x->defs[di].node, "is answered by a method_missing of the program", NULL); return; }
  if (x->computed_alias >= 0) { cx_stop(x, x->computed_alias, "is answered by `%s`, which this may alias under a name known only when it runs", name); return; }
  int conv = cx_word_in("to_a to_ary to_h to_hash", name);
  for (int i = 0; i < x->ncalls && x->cur->bad < 0; i++) {
    int id = x->calls[i], r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (!nm) continue;
    const int *av; int n = cx_args(nt, id, &av);
    if (cx_alias_reaches(x, nm, name, 0)) {
      if (di < 0) { if (n == 0) cx_value(x, id); continue; }
      int cand[CX_MAX_CANDS], exact = 0, cn = cx_candidates(x, id, cand, &exact), in = cn < 0;
      for (int j = 0; j < cn; j++) in |= cand[j] == di;
      if (in) cx_value(x, id);
      continue;
    }
    int sends = cx_word_in("send __send__ public_send", nm);
    if (n && (sends || cx_word_in("method public_method singleton_method instance_method public_instance_method", nm))) {
      const char *s = cx_name_arg(nt, av[0]);
      if (s && !cx_alias_reaches(x, s, name, 0)) continue;
      const char *here = cx_scope_path(x, id, NULL, NULL);
      if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) && here[0] && owner[0] && !cx_ivar_related(x, here, owner)) continue;
      if (s && sends) cx_value(x, id);
      else if (s) cx_stop(x, id, "is answered by `%s`, which is taken as a Method here", name);
      else cx_stop(x, id, "is answered by `%s`, which this may call by a name known only when it runs", name);
      continue;
    }
    if (n && cx_word_in("inject reduce", nm)) {
      const char *s = cx_name_arg(nt, av[n - 1]);
      if (s && cx_alias_reaches(x, s, name, 0)) cx_stop(x, id, "is answered by `%s`, which this calls by its name", name);
    }
    if ((conv && cx_word_in("Array Hash try_convert", nm)) || (sp_streq(name, "+") && sp_streq(nm, "sum")))
      cx_stop(x, id, "is answered by `%s`, which this builtin calls", name);
  }
  for (int i = 0; i < x->nsupers && x->cur->bad < 0; i++) {
    int e = cx_home(x, x->supers[i]);
    const CxDef *d = cx_def_at(x, e);
    if (!d || d->hidden || !sp_streq(d->name, name)) continue;
    if (d->inblock || cx_ivar_related(x, d->owner, owner)) cx_value(x, x->supers[i]);
  }
  for (int id = 0; id < x->npar && x->cur->bad < 0; id++) {
    if (x->par[id] == -2) continue;
    NodeKind k = nt_kind(nt, id);
    int cw = k == NK_CallOrWriteNode || k == NK_CallAndWriteNode || k == NK_CallOperatorWriteNode;
    int iw = k == NK_IndexOrWriteNode || k == NK_IndexAndWriteNode || k == NK_IndexOperatorWriteNode;
    if (k == NK_BlockArgumentNode) {
      const char *s = cx_name_arg(nt, nt_ref(nt, id, "expression"));
      if (s && cx_alias_reaches(x, s, name, 0)) cx_stop(x, id, "is answered by `%s`, which a block calls by its name", name);
    }
    else if (k == NK_ForNode && sp_streq(name, "each")) cx_value(x, id);
    else if (cw || iw) {
      const char *rn = iw ? "[]" : nt_str(nt, id, "read_name");
      if (rn && !cx_alias_reaches(x, rn, name, 0)) continue;
      if (!rn || k == NK_CallOperatorWriteNode || k == NK_IndexOperatorWriteNode)
        cx_stop(x, id, "is answered by `%s`, the receiver of an operator assignment", name);
      else cx_value(x, id);
    }
  }
}
/* the object may be in the variable: every read of it may be the object */
static void cx_var(Cx *x, CxVarKind kind, int at, const char *name) {
  NodeTable *nt = x->nt;
  if (!name) { cx_stop(x, at, "is assigned where it is not followed", NULL); return; }
  int home = kind == CXV_LOCAL ? cx_home(x, at) : -1;
  const char *cls = kind == CXV_IVAR ? cx_scope_path(x, at, NULL, NULL) : "";
  for (int i = 0; i < x->nvars; i++)
    if (x->vars[i].kind == kind && x->vars[i].home == home && sp_streq(x->vars[i].name, name) && sp_streq(x->vars[i].cls, cls)) return;
  SP_VEC_ENSURE(x->vars, x->cvars, x->nvars + 1, 16);
  x->vars[x->nvars++] = (CxVar){ kind, home, cls, name };
  if (kind == CXV_IVAR && cx_hook(x, "inspect")) {
    cx_stop(x, at, "is in an instance variable, and its owner's inspect calls an inspect the module or the program defines", NULL);
    return;
  }
  for (int id = 0; id < x->npar; id++) {
    if (x->par[id] == -2) continue;
    NodeKind k = nt_kind(nt, id);
    int hit = 0, modify = 0;
    if (kind == CXV_LOCAL) {
      hit = k == NK_LocalVariableReadNode;
      modify = k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode || k == NK_LocalVariableOperatorWriteNode;
    }
    else if (kind == CXV_IVAR) {
      hit = k == NK_InstanceVariableReadNode;
      modify = k == NK_InstanceVariableOrWriteNode || k == NK_InstanceVariableAndWriteNode || k == NK_InstanceVariableOperatorWriteNode;
    }
    else hit = k == NK_ConstantReadNode || k == NK_ConstantPathNode;
    if (!hit && !modify) continue;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, name)) continue;
    if (kind == CXV_LOCAL && cx_home(x, id) != home) continue;
    if (kind == CXV_IVAR && !cx_ivar_related(x, cx_scope_path(x, id, NULL, NULL), cls)) continue;
    if (k == NK_LocalVariableOperatorWriteNode || k == NK_InstanceVariableOperatorWriteNode) {
      const char *op = nt_str(nt, id, "binary_operator");
      if (op && cx_builtin_answers(x->cur->cls, op) && cx_hidden(x, x->cur, op, NULL) < 0) continue;
      cx_stop(x, id, "is the receiver of an operator assignment", NULL);
      return;
    }
    cx_value(x, id);
  }
  /* what else reads one by its name */
  if (kind == CXV_IVAR && name[0] == '@' && cx_attr_declares(x, name + 1, 0)) cx_answered(x, name + 1, -1, cls);
  for (int i = 0; i < x->ncalls; i++) {
    int id = x->calls[i];
    const char *nm = nt_str(nt, id, "name");
    const int *av; int n = nm ? cx_args(nt, id, &av) : 0;
    if (!nm) continue;
    if (kind == CXV_IVAR) {
      int r = nt_ref(nt, id, "receiver");
      if (sp_streq(nm, "instance_variable_get") && n == 1) {
        const char *s = cx_name_arg(nt, av[0]);
        if (s && sp_streq(s, name)) cx_value(x, id);
        else if (!s && ((r >= 0 && nt_kind(nt, r) != NK_SelfNode) || cx_ivar_related(x, cx_scope_path(x, id, NULL, NULL), cls))) {
          cx_stop(x, id, "is in an instance variable, and this may read any instance variable", NULL); return;
        }
      }
      const char *s0 = n && cx_word_in("send __send__ public_send method public_method", nm) ? cx_name_arg(nt, av[0]) : NULL;
      if (s0 && sp_streq(s0, "instance_variable_get")) { cx_stop(x, id, "is in an instance variable, which this may read", NULL); return; }
      const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
      if (rn && sp_streq(rn, "Marshal") && sp_streq(nm, "dump")) {
        cx_stop(x, id, "is in an instance variable of an object this may dump, and the dump does not carry the module", NULL); return;
      }
    }
    else if (kind == CXV_CONST && sp_streq(nm, "const_get") && n >= 1) {
      const char *s = cx_name_arg(nt, av[0]);
      if (!s) { cx_stop(x, id, "is in a constant, and this may read any constant", NULL); return; }
      size_t sn = strlen(s), nn = strlen(name);
      if (sn >= nn && sp_streq(s + sn - nn, name)) cx_value(x, id);
    }
    else if (kind == CXV_LOCAL && (sp_streq(nm, "binding") || sp_streq(nm, "eval") || sp_streq(nm, "local_variable_get")) &&
             cx_home(x, id) == home) {
      cx_stop(x, id, "is in a local variable that `%s` may read", nm);
      return;
    }
  }
}

/* does the program define a method of this name anywhere, so that a call of it may be no builtin's */
static int cx_program_names(const Cx *x, const char *name) {
  if (x->has_computed_def) return 1;
  for (int i = 0; i < x->ndefs; i++)
    if (!x->defs[i].hidden && sp_streq(x->defs[i].name, name) && !nt_int(x->nt, x->defs[i].node, "node_bi", 0)) return 1;
  for (int a = 0; a < x->nal; a++) if (sp_streq(x->al[a].neu, name)) return 1;
  for (int i = 0; i < x->ncalls; i++) {
    const char *nm = nt_str(x->nt, x->calls[i], "name");
    if (!nm || !(sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method"))) continue;
    const int *av;
    const char *s = cx_args(x->nt, x->calls[i], &av) ? cx_name_arg(x->nt, av[0]) : NULL;
    if (s && sp_streq(s, name)) return 1;
  }
  return 0;
}

/* ---- branches a class test keeps the object out of ---- */

static int cx_is_ancestor(const Cx *x, int k) {   /* 1: an ancestor of the object's class; 0: a class it is not of; -1: not known */
  int rooted = 0;
  const char *t = cx_const_text((Cx *)x, k, &rooted);
  if (!t) return -1;
  if (sp_streq(t, x->cur->cls)) return 1;
  if (sp_streq(t, "Enumerable") || sp_streq(t, "Object") || sp_streq(t, "Kernel") || sp_streq(t, "BasicObject")) return 1;
  static const char *const N[] = { "Hash", "Array", "String", "Symbol", "Integer", "Float", "Numeric", "Rational", "Complex",
    "Regexp", "Range", "Proc", "Method", "Time", "NilClass", "TrueClass", "FalseClass", "Exception", "IO", "File", "Class", "Module", NULL };
  for (int i = 0; N[i]; i++) if (sp_streq(t, N[i])) return 0;
  return -1;
}
static int cx_reads(const NodeTable *nt, int id, NodeKind k, const char *var) {
  const char *nm = nt_kind(nt, id) == k ? nt_str(nt, id, "name") : NULL;
  return nm && sp_streq(nm, var);
}
/* the object is not in `var` where the test answered `truth` */
static int cx_test_excludes(const Cx *x, int t, NodeKind k, const char *var, int truth, int depth) {
  const NodeTable *nt = x->nt;
  if (t < 0 || depth > 40) return 0;
  NodeKind tk = nt_kind(nt, t);
  if (cx_reads(nt, t, k, var)) return !truth;
  if (tk == NK_ParenthesesNode) return cx_test_excludes(x, nt_ref(nt, t, "body"), k, var, truth, depth + 1);
  if (tk == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, t, "body", &n);
    return n == 1 && cx_test_excludes(x, b[0], k, var, truth, depth + 1);
  }
  if ((tk == NK_AndNode && truth) || (tk == NK_OrNode && !truth))
    return cx_test_excludes(x, nt_ref(nt, t, "left"), k, var, truth, depth + 1) ||
           cx_test_excludes(x, nt_ref(nt, t, "right"), k, var, truth, depth + 1);
  if (tk == NK_AndNode || tk == NK_OrNode)   /* (either side may have decided) */
    return cx_test_excludes(x, nt_ref(nt, t, "left"), k, var, truth, depth + 1) &&
           cx_test_excludes(x, nt_ref(nt, t, "right"), k, var, truth, depth + 1);
  if (tk != NK_CallNode) return 0;
  const char *nm = nt_str(nt, t, "name");
  int r = nt_ref(nt, t, "receiver");
  const int *av; int n = cx_args(nt, t, &av);
  if (!nm || r < 0 || cx_program_names(x, nm)) return 0;
  if (sp_streq(nm, "!") && n == 0) return cx_test_excludes(x, r, k, var, !truth, depth + 1);
  if (cx_reads(nt, r, k, var)) {
    if (sp_streq(nm, "nil?") && n == 0) return truth;
    if (sp_streq(nm, "==") && n == 1) {
      NodeKind ak = nt_kind(nt, av[0]);
      return truth && (ak == NK_NilNode || ak == NK_TrueNode || ak == NK_FalseNode) && cx_hidden(x, x->cur, "==", NULL) < 0;
    }
    int isa = sp_streq(nm, "is_a?") || sp_streq(nm, "kind_of?"), inst = sp_streq(nm, "instance_of?");
    if ((!isa && !inst) || n != 1) return 0;
    int a = cx_is_ancestor(x, av[0]);
    if (truth) return a == 0;
    int rooted = 0;
    const char *t2 = inst ? cx_const_text((Cx *)x, av[0], &rooted) : NULL;
    return a == 1 && (isa || (t2 && sp_streq(t2, x->cur->cls)));
  }
  if (sp_streq(nm, "===") && n == 1 && cx_reads(nt, av[0], k, var)) {
    int a = cx_is_ancestor(x, r);
    return truth ? a == 0 : a == 1;
  }
  return 0;
}
/* the read of a variable written once is where a class test kept the object out */
static int cx_dead_read(const Cx *x, int id) {
  const NodeTable *nt = x->nt;
  NodeKind k = nt_kind(nt, id);
  if (k != NK_LocalVariableReadNode) return 0;
  const char *var = nt_str(nt, id, "name");
  int home = cx_home(x, id), writes = 0;
  if (!var) return 0;
  for (int i = 0; i < x->npar; i++) {
    if (x->par[i] == -2) continue;
    NodeKind wk = nt_kind(nt, i);
    int w = nt_is_lvar_write_kind(wk) || wk == NK_LocalVariableTargetNode || nt_is_param_kind(wk);
    if (!w) continue;
    const char *nm = nt_str(nt, i, "name");
    if (nm && sp_streq(nm, var) && cx_home(x, i) == home && ++writes > 1) return 0;
  }
  for (int n = id, p = x->par[n]; p >= 0 && n != home; n = p, p = x->par[n]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_IfNode || pk == NK_UnlessNode) {
      int t = nt_ref(nt, p, "predicate"), yes = pk == NK_IfNode;
      if (n == t) continue;
      int then = n == nt_ref(nt, p, "statements");
      if (cx_test_excludes(x, t, k, var, then ? yes : !yes, 0)) return 1;
    }
    else if ((pk == NK_AndNode || pk == NK_OrNode) && n == nt_ref(nt, p, "right")) {
      if (cx_test_excludes(x, nt_ref(nt, p, "left"), k, var, pk == NK_AndNode, 0)) return 1;
    }
    else if (pk == NK_CaseNode && cx_reads(nt, nt_ref(nt, p, "predicate"), k, var) && n != nt_ref(nt, p, "predicate")) {
      int wn = 0; const int *ws = nt_arr(nt, p, "conditions", &wn);
      for (int i = 0; i < wn; i++) {
        int cn = 0, no = 0; const int *cs = nt_arr(nt, ws[i], "conditions", &cn);
        for (int j = 0; j < cn; j++) {
          int a = nt_is_const_ref_kind(nt_kind(nt, cs[j])) ? cx_is_ancestor(x, cs[j]) : -1;
          if (a == 1 && ws[i] != n) return 1;   /* an earlier `when Hash` took it */
          no += a == 0;
        }
        if (ws[i] == n) { if (cn > 0 && no == cn) return 1; break; }
      }
    }
  }
  return 0;
}

/* ---- calls ---- */

/* what a method of the builtin answers, by a CRuby run over every public method of Array and Hash: the ones that
   can answer their receiver, and the ones that answer an Enumerator over it without a block */
static int cx_word_in(const char *list, const char *w) {
  size_t n = strlen(w);
  for (const char *p = list; (p = strstr(p, w)); p += n)
    if ((p == list || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return 1;
  return 0;
}
static int cx_answers_self(const char *m) {
  return cx_word_in("<< append clear collect! combination compact! compare_by_identity concat deconstruct deconstruct_keys delete_if "
                    "each each_cons each_entry each_index each_key each_pair each_slice each_value each_with_index fill filter! flatten! "
                    "freeze insert itself keep_if map! merge! permutation prepend product push rehash reject! repeated_combination "
                    "repeated_permutation replace reverse! reverse_each rotate! select! shuffle! sort! sort_by! to_a to_ary to_h to_hash "
                    "transform_keys! transform_values! uniq! unshift update", m);
}
static int cx_blockless_enum(const char *m) {
  return cx_word_in("bsearch bsearch_index collect collect! collect_concat combination delete_if detect drop_while each each_cons "
                    "each_entry each_index each_key each_pair each_slice each_value each_with_index each_with_object filter filter! "
                    "filter_map find find_all find_index flat_map group_by index keep_if map map! max_by min_by minmax_by partition "
                    "permutation reject reject! repeated_combination repeated_permutation reverse_each rfind rindex select select! "
                    "sort_by sort_by! take_while transform_keys transform_keys! transform_values transform_values!", m);
}
/* ... and the rest that answer something else */
static int cx_answers_other(const char *m) {
  return cx_word_in("! != & * + - < <= <=> == === > >= [] []= __id__ all? any? assoc at bsearch bsearch_index class collect "
                    "collect_concat compact compare_by_identity? count default default= delete delete_at detect difference dig drop "
                    "drop_while dup each_with_object empty? entries eql? equal? except fetch fetch_values filter filter_map find "
                    "find_all find_index first flat_map flatten frozen? grep grep_v group_by has_key? has_value? hash include? index "
                    "inject inspect instance_of? instance_variable_defined? instance_variable_get instance_variable_set instance_variables intersect? intersection invert is_a? join key key? keys kind_of? last length map max "
                    "max_by member? merge min min_by minmax minmax_by nil? none? object_id one? partition pop rassoc reduce reject "
                    "reverse rfind rindex rotate sample select shift shuffle size slice slice! sort sort_by store sum take take_while "
                    "tally to_json to_s transform_keys transform_values transpose union uniq value? values values_at zip |", m);
}
/* the module's method a builtin runs on its receiver or argument (roles) without the program naming it, NULL for none */
static const char *cx_builtin_calls_back(Cx *x, const char *recv, const char *m, unsigned roles) {
  const BopCallback *cb = NULL;
  int n = bop_class_callbacks(recv, m, &cb);
  if (n < 0) n = bop_name_callbacks(m, &cb);
  if (n < 0) return "a method CRuby may call";
  int missing = cx_hidden(x, x->cur, "method_missing", NULL) >= 0 || cx_hidden(x, x->cur, "respond_to_missing?", NULL) >= 0;
  for (int i = 0; i < n; i++) {
    if (!(cb[i].roles & roles)) continue;
    if (cx_hook(x, cb[i].name)) return cb[i].name;
    if ((roles & BCR_ARG) && missing && !cx_builtin_answers(x->cur->cls, cb[i].name) && !sp_streq(cb[i].name, "write") &&
        !sp_streq(cb[i].name, "instance_variables_to_inspect")) return "method_missing";
  }
  return NULL;
}

/* the methods of the program a call may enter: their places in defs, and whether they are all it can (exact) */
static int cx_superclass_def(const Cx *x, const char *path, const char *name, int cside, int *out, int max) {
  int n = 0;
  for (int d = 0; d < 64 && path; d++) {
    for (int i = 0; i < x->ndefs; i++) {
      const CxDef *f = &x->defs[i];
      if (!f->hidden && !f->inblock && f->cside == cside && sp_streq(f->owner, path) && sp_streq(f->name, name) && n < max) out[n++] = i;
    }
    if (n) return n;
    int m = cx_mod_at(x, path);
    const char *sup = m >= 0 ? x->mods[m].sup : NULL, *next = NULL;
    size_t sn = sup ? strlen(sup) : 0;
    for (int i = 0; sup && i < x->nmods && !next; i++) {
      size_t pn = strlen(x->mods[i].path);
      if (pn >= sn && sp_streq(x->mods[i].path + pn - sn, sup) && !sp_streq(x->mods[i].path, path)) next = x->mods[i].path;
    }
    path = next;
  }
  return 0;
}
static int cx_candidates(Cx *x, int call, int *out, int *exact) {
  const NodeTable *nt = x->nt;
  const char *nm = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver"), n = 0;
  *exact = 0;
  if (!nm) return 0;
  int cside = 0, want_cside = 0, below = 0;
  const char *here = cx_scope_path(x, call, &cside, NULL), *path = NULL, *name = nm;
  if (r < 0 || nt_kind(nt, r) == NK_SelfNode) { path = here; want_cside = cside; below = 1; }
  else if (nt_is_const_ref_kind(nt_kind(nt, r))) {
    int m = cx_resolve_mod(x, r, here);
    if (m >= 0) { path = x->mods[m].path; want_cside = 1; }
  }
  else if (nt_kind(nt, r) == NK_CallNode && nt_str(nt, r, "name") && sp_streq(nt_str(nt, r, "name"), "new")) {
    int rr = nt_ref(nt, r, "receiver");
    if (rr >= 0 && nt_is_const_ref_kind(nt_kind(nt, rr))) {
      int m = cx_resolve_mod(x, rr, here);
      if (m >= 0) path = x->mods[m].path;
    }
    else if (rr < 0 && cside && here[0]) { path = here; below = 1; }
  }
  if (sp_streq(nm, "new") && path && want_cside && !cx_superclass_def(x, path, "new", 1, out, 1)) {
    name = "initialize"; want_cside = 0;
  }
  int aliased = 0;
  for (int a = 0; a < x->nal; a++) {   /* (by a class path can answer through, or a module that may be mixed into one) */
    if (!sp_streq(x->al[a].neu, name)) continue;
    const char *ow = x->al[a].owner;
    int m = cx_mod_at(x, ow);
    aliased |= !path || m < 0 || x->mods[m].is_mod || cx_mod_descends(x, ow, path) || cx_mod_descends(x, path, ow);
  }
  if (path && !aliased && !x->has_prepend && !(path[0] && !want_cside && below && cx_mod_at(x, path) >= 0 && x->mods[cx_mod_at(x, path)].is_mod)) {
    n = cx_superclass_def(x, path, name, want_cside, out, CX_MAX_CANDS);
    if (n && below)   /* (self may be an instance of, or be, a class below) */
      for (int i = 0; i < x->ndefs && n < CX_MAX_CANDS; i++) {
        const CxDef *f = &x->defs[i];
        if (f->hidden || f->cside != want_cside || !sp_streq(f->name, name) || sp_streq(f->owner, path) || !cx_mod_descends(x, f->owner, path)) continue;
        out[n++] = i;
      }
    /* (a module mixed in below the method found, or a def on one object, goes first) */
    int at_path = n && !below && sp_streq(x->defs[out[0]].owner, path);
    for (int i = 0; i < x->ndefs && n && !at_path; i++) {
      const CxDef *f = &x->defs[i];
      int m = cx_mod_at(x, f->owner), have = 0;
      if (f->hidden || !sp_streq(f->name, name) || !(f->inblock || (m >= 0 && x->mods[m].is_mod))) continue;
      for (int j = 0; j < n; j++) have |= out[j] == i;
      if (have) continue;
      if (n == CX_MAX_CANDS) return -1;
      out[n++] = i;
    }
    if (n) { *exact = 1; return n; }
  }
  for (int i = 0; i < x->ndefs; i++) {
    const CxDef *f = &x->defs[i];
    int hit = !f->hidden && (sp_streq(f->name, name) || (sp_streq(name, "new") && sp_streq(f->name, "initialize")));
    if (!hit) hit = !f->hidden && cx_alias_reaches(x, name, f->name, 0);
    if (!hit) continue;
    if (n == CX_MAX_CANDS) return -1;
    out[n++] = i;
  }
  return n;
}
/* the object is argument `ai` of def d */
static void cx_bind_param(Cx *x, int call, int ai, int argc, const CxDef *d) {
  const NodeTable *nt = x->nt;
  int ps = nt_ref(nt, d->node, "parameters"), nr = 0, no = 0, np = 0;
  if (ps < 0) return;   /* (ArgumentError) */
  if (nt_kind(nt, ps) != NK_ParametersNode) { cx_stop(x, call, "is handed to a method (`%s`) whose parameters are not followed", d->name); return; }
  const int *rq = nt_arr(nt, ps, "requireds", &nr), *op = nt_arr(nt, ps, "optionals", &no);
  nt_arr(nt, ps, "posts", &np);
  int p = ai < nr ? rq[ai] : ai < argc - np && ai - nr < no ? op[ai - nr] : -1;
  if (p < 0) {
    int rest = nt_ref(nt, ps, "rest");
    if (rest < 0 && np == 0 && nt_ref(nt, ps, "keyword_rest") < 0) return;   /* (too many: ArgumentError) */
    cx_stop(x, call, "is gathered into a splat or a trailing parameter of `%s`", d->name);
    return;
  }
  if (nt_kind(nt, p) != NK_RequiredParameterNode && nt_kind(nt, p) != NK_OptionalParameterNode) {
    cx_stop(x, call, "is taken apart by a parameter of `%s`", d->name);
    return;
  }
  if (nt_subtree_has_kind(nt, d->node, NK_ForwardingSuperNode)) {
    cx_stop(x, call, "is handed on by the bare super of `%s`", d->name);
    return;
  }
  cx_var(x, CXV_LOCAL, p, nt_str(nt, p, "name"));
}
static int cx_native_func(const Cx *x, const char *name) {
  for (int i = 0; i < x->ncalls; i++) {
    const char *nm = nt_str(x->nt, x->calls[i], "name");
    if (!nm || !sp_streq(nm, "native_func")) continue;
    const int *av; int n = cx_args(x->nt, x->calls[i], &av);
    const char *s = n ? cx_name_arg(x->nt, av[0]) : NULL;
    if (s && sp_streq(s, name)) return 1;
  }
  return 0;
}
/* may a C function a package binds call one of the module's methods on the object: a conversion, or a name of the builtin's */
static int cx_native_may_call(const Cx *x) {
  for (int i = 0; i < x->ndefs; i++) {
    const CxDef *d = &x->defs[i];
    if (d->hidden || d->cside || nt_int(x->nt, d->node, "node_bi", 0) || !(d->inblock ? d->inblock == 1 : cx_owner_reaches(x, d->owner))) continue;
    if (!strncmp(d->name, "to_", 3) || !strncmp(d->name, "as_", 3) || cx_builtin_answers(x->cur->cls, d->name)) return 1;
  }
  for (int i = 0; i < x->ndefs; i++) {
    if (x->defs[i].hidden != x->cur->num) continue;
    const char *of = nt_str(x->nt, x->defs[i].node, "core_extend_of");
    if (of && !sp_streq(of, "method_missing") && !sp_streq(of, "respond_to_missing?") &&
        (!strncmp(of, "to_", 3) || !strncmp(of, "as_", 3) || cx_builtin_answers(x->cur->cls, of))) return 1;
  }
  return 0;
}
/* the object is an argument of a builtin */
static void cx_builtin_arg(Cx *x, int call, int argc, int at) {
  const NodeTable *nt = x->nt;
  const char *nm = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver");
  if (cx_native_func(x, nm)) {
    if (cx_native_may_call(x)) cx_stop(x, call, "is an argument of the native function `%s`, which may call methods of the module or the program", nm);
    return;
  }
  const char *by = NULL;
  int known = 1;
  if (r < 0 && (sp_streq(nm, "p") || sp_streq(nm, "puts") || sp_streq(nm, "print"))) {
    by = cx_builtin_calls_back(x, "Kernel", nm, BCR_ARG);
    /* (print and puts render an object that is no String through to_s) */
    if (!by && !sp_streq(nm, "p") && cx_hook(x, "to_s")) by = "to_s";
    if (!by && sp_streq(nm, "puts") && sp_streq(x->cur->cls, "Hash") && cx_hidden(x, x->cur, "method_missing", NULL) >= 0) by = "method_missing";
    if (sp_streq(nm, "p") && argc == 1) cx_value(x, call);
  }
  else if (r >= 0 && argc == 1 && sp_streq(nm, "equal?")) by = NULL;
  else if (r >= 0 && argc == 1 && (sp_streq(nm, "==") || sp_streq(nm, "!=") || sp_streq(nm, "eql?")))
    by = cx_builtin_calls_back(x, "*", nm, BCR_ARG);
  else if (r >= 0 && argc == 1 && sp_streq(nm, "===") && nt_is_const_ref_kind(nt_kind(nt, r))) {
    int m = cx_resolve_mod(x, r, cx_scope_path(x, call, NULL, NULL));
    if (m >= 0 && sp_streq(x->mods[m].path, x->cur->path)) {
      SP_VEC_ENSURE(x->sites, x->csites, x->nsites + 1, 32);
      x->sites[x->nsites++] = (CxSite){ call, x->cur->num, CXS_TRUE, NULL, at };
    }
    else if (m < 0 && cx_is_ancestor(x, r) < 0) known = 0;
  }
  else known = 0;
  if (!known) cx_stop(x, call, "is an argument of `%s`, which may keep it or call its methods", nm);
  else if (by) cx_stop(x, call, sp_streq(nm, "p") ? "is an argument of `p`, which may call the module's %s"
                                                   : "is an argument of a builtin that may call the module's %s", by);
}
/* the call's site in this run, where the object is its receiver too */
static const CxSite *cx_site_at(const Cx *x, int call) {
  for (int i = 0; i < x->nsites; i++)
    if (x->sites[i].call == call && x->sites[i].num == x->cur->num &&
        (x->sites[i].kind == CXS_METHOD || x->sites[i].kind == CXS_MISSING)) return &x->sites[i];
  return NULL;
}
static void cx_site_arg(Cx *x, const CxSite *s, int ai, int argc) {
  if (s->kind == CXS_METHOD) cx_bind_param(x, s->call, ai, argc, &x->defs[s->def]);
  else cx_stop(x, s->call, "is an argument of `%s`, which method_missing gathers", nt_str(x->nt, s->call, "name"));
}
static void cx_argument(Cx *x, int call, int at) {
  const NodeTable *nt = x->nt;
  const char *nm = nt_str(nt, call, "name");
  const int *av; int argc = cx_args(nt, call, &av), ai = -1;
  if (!nm) { cx_stop(x, call, "is an argument of a call that is not followed", NULL); return; }
  for (int i = 0; i < argc; i++) {
    if (av[i] == at) { ai = i; break; }
    if (nt_kind(nt, av[i]) == NK_SplatNode) { cx_stop(x, call, "is an argument of `%s` behind a splat", nm); return; }
  }
  for (int i = 0; i < argc; i++)
    if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_ForwardingArgumentsNode) {
      cx_stop(x, call, "is an argument of `%s` beside a splat", nm); return;
    }
  int cand[CX_MAX_CANDS], exact = 0, n = cx_candidates(x, call, cand, &exact);
  if (n < 0) { cx_stop(x, call, "is an argument of `%s`, which too many methods are named", nm); return; }
  int r = nt_ref(nt, call, "receiver");
  /* (a method of the module takes it: the copy's parameter) */
  const CxSite *on = cx_site_at(x, call);
  if (on) {
    cx_site_arg(x, on, ai, argc);
    if (x->cur->bad >= 0 || (!n && !cx_builtin_answers(x->cur->cls, nm))) return;
  }
  size_t nl = strlen(nm);
  if (argc == 1 && nl > 1 && nm[nl - 1] == '=' && !bop_core_name(nm)) {
    char iv[128];
    snprintf(iv, sizeof iv, "%.*s", (int)(nl - 1), nm);
    if (cx_attr_declares(x, iv, 1)) { cx_stop(x, call, "is assigned through the attribute writer `%s`", nm); return; }
  }
  if (!exact) {
    if (x->has_computed_def && !n) { cx_stop(x, call, "is an argument of `%s`, and the program defines methods of computed names", nm); return; }
    for (int i = 0; i < x->ndefs && r >= 0; i++)
      if (!x->defs[i].hidden && sp_streq(x->defs[i].name, "method_missing") &&
          !(cx_mod_at(x, x->defs[i].owner) >= 0 && x->mods[cx_mod_at(x, x->defs[i].owner)].is_mod) && !bop_core_name(nm)) {
        cx_stop(x, call, "is an argument of `%s`, which a method_missing of the program may take", nm); return;
      }
    if (!n || (r >= 0 && bop_core_name(nm))) { cx_builtin_arg(x, call, argc, at); if (x->cur->bad >= 0) return; }
  }
  for (int i = 0; i < n && x->cur->bad < 0; i++) {
    if (x->defs[cand[i]].ret) cx_value(x, call);
    cx_bind_param(x, call, ai, argc, &x->defs[cand[i]]);
  }
}
/* the object is self in def d: its self and its receiverless calls */
static void cx_receiver(Cx *x, int call);
static void cx_enter_self(Cx *x, int di) {
  NodeTable *nt = x->nt;
  if (x->defs[di].self_in) return;
  x->defs[di].self_in = 1;
  int n = 0, root = x->defs[di].node, *ids = nt_subtree_ids(nt, &root, 1, &n);
  for (int i = 0; i < n && x->cur->bad < 0; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    if (k == NK_SelfNode) cx_value(x, ids[i]);
    else if (k == NK_CallNode && nt_ref(nt, ids[i], "receiver") < 0) cx_receiver(x, ids[i]);
    else if (k == NK_ForwardingSuperNode || k == NK_SuperNode)
      cx_stop(x, ids[i], "is self in `%s`, whose super is not followed", x->defs[di].name);
  }
  free(ids);
}
static void cx_def_answers(Cx *x, int di) {   /* def di may answer the object: so may each call that can enter it */
  if (x->defs[di].ret) return;
  x->defs[di].ret = 1;
  for (int i = 0; i < x->nsites; i++) if (x->sites[i].def == di && x->sites[i].kind != CXS_TRUE) cx_value(x, x->sites[i].call);
  if (x->defs[di].hidden) return;
  cx_answered(x, x->defs[di].name, di, x->defs[di].owner);
}
/* may the arguments of `call` extend an object as they are evaluated, so that its receiver is asked for the mark after them */
static int cx_args_extend(Cx *x, int call) {
  NodeTable *nt = x->nt;
  int a = nt_ref(nt, call, "arguments");
  if (a < 0) return 0;
  int later = 0;   /* an extend that runs when something else is called */
  for (int i = 0; i < x->ncalls && !later; i++) {
    const char *nm = nt_str(nt, x->calls[i], "name");
    if (!nm || !sp_streq(nm, "extend") || !nt_int(nt, x->calls[i], "core_extend_num", 0)) continue;
    for (int p = x->par[x->calls[i]]; p >= 0 && !later; p = x->par[p]) {
      NodeKind k = nt_kind(nt, p);
      later = k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode;
    }
  }
  int n = 0, may = 0, *ids = nt_subtree_ids(nt, &a, 1, &n);
  for (int i = 0; i < n && !may; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    if (k == NK_YieldNode || nt_is_super_kind(k)) may = later;
    if (k != NK_CallNode || ids[i] >= x->npar || x->par[ids[i]] == -2) continue;
    const char *nm = nt_str(nt, ids[i], "name");
    if (nm && sp_streq(nm, "extend")) { may = 1; break; }
    if (!later) continue;
    int cand[CX_MAX_CANDS], exact = 0;
    may = !nm || cx_word_in("call yield () === send __send__ public_send", nm) || cx_program_names(x, nm) || cx_candidates(x, ids[i], cand, &exact) != 0;
  }
  free(ids);
  return may;
}
static int cx_plain_args(const NodeTable *nt, int call) {   /* arguments that can be taken into locals one by one */
  const int *av; int n = cx_args(nt, call, &av);
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode || k == NK_KeywordHashNode || k == NK_ForwardingArgumentsNode) return 0;
  }
  return !nt_safe_nav(nt, call);
}
static void cx_site(Cx *x, int call, CxSiteKind kind, const char *callee, int def) {
  if (cx_args_extend(x, call)) {
    if (!cx_plain_args(x->nt, call)) { cx_stop(x, call, "is the receiver of `%s`, whose arguments may extend it as they are evaluated", nt_str(x->nt, call, "name")); return; }
    nt_node_set_int(x->nt, call, "core_extend_args_first", 1);
  }
  SP_VEC_ENSURE(x->sites, x->csites, x->nsites + 1, 32);
  x->sites[x->nsites++] = (CxSite){ call, x->cur->num, kind, callee, def };
  if (def < 0) return;
  if (kind == CXS_METHOD || kind == CXS_MISSING) {   /* (an argument reached first; one reached later finds the site) */
    const CxSite s = x->sites[x->nsites - 1];
    const int *av; int n = cx_args(x->nt, call, &av);
    for (int i = 0; i < n; i++) if (x->seen[av[i]]) cx_site_arg(x, &s, i, n);
  }
  cx_enter_self(x, def);
  if (x->defs[def].ret) cx_value(x, call);
}
/* the object is the receiver (or the self of a receiverless call) */
static void cx_receiver(Cx *x, int call) {
  const NodeTable *nt = x->nt;
  const char *nm = nt_str(nt, call, "name"), *cls = x->cur->cls;
  const int *av; int argc = cx_args(nt, call, &av);
  int recv = nt_ref(nt, call, "receiver"), blk = nt_ref(nt, call, "block") >= 0;
  if (!nm) { cx_stop(x, call, "is the receiver of a call that is not followed", NULL); return; }
  if (nt_int(nt, call, "core_extend_super", 0)) {   /* a copy's super: the builtin's */
    if (cx_blockless_enum(nm)) cx_stop(x, call, "goes into the Enumerator the super of `%s` answers", nm);
    else if (cx_answers_self(nm)) cx_value(x, call);
    else if (!cx_answers_other(nm)) cx_stop(x, call, "is the receiver of a super that is not followed (`%s`)", nm);
    return;
  }
  const char *callee = NULL;
  int h = cx_hidden(x, x->cur, nm, &callee);
  if (h >= 0 && sp_streq(nm, "respond_to_missing?") && recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
    cx_stop(x, call, "is the receiver of `%s`, which is private", nm); return;
  }
  if (h >= 0 && blk && nt_int(nt, x->defs[h].node, "core_extend_supers", 0)) {
    cx_stop(x, call, "is the receiver of `%s` with a block, which the super of the module's method would pass on", nm); return;
  }
  if (h >= 0) { cx_site(x, call, CXS_METHOD, callee, h); if (x->cur->bad >= 0) return; }
  size_t nl = strlen(nm);
  int attr_write = nl > 1 && nm[nl - 1] == '=' && !cx_word_in("[]= == === != <= >=", nm);
  if (h >= 0 && attr_write) { cx_stop(x, call, "is the receiver of the assignment `%s`, which the module defines", nm); return; }

  if (sp_streq(nm, "extend")) {
    int a = nt_int(nt, call, "core_extend_num", 0);
    if (a != x->cur->num) cx_stop(x, call, "is extended with another module as well", NULL);
    else cx_value(x, call);
    return;
  }
  if (sp_streq(nm, "respond_to?") && argc >= 1) {
    const char *q = cx_name_arg(nt, av[0]);
    if (!q || argc > 2) { cx_stop(x, call, "is asked respond_to? for a name known only when it runs", NULL); return; }
    int m = cx_hidden(x, x->cur, "respond_to_missing?", &callee);
    if (cx_hidden(x, x->cur, q, NULL) >= 0 && !sp_streq(q, "method_missing") && !sp_streq(q, "respond_to_missing?"))
      cx_site(x, call, CXS_TRUE, NULL, -1);
    else if (m >= 0 && !cx_builtin_answers(cls, q)) cx_site(x, call, CXS_ASK_MISSING, callee, m);
    return;
  }
  if ((sp_streq(nm, "is_a?") || sp_streq(nm, "kind_of?")) && argc == 1) {
    int m = cx_resolve_mod(x, av[0], cx_scope_path(x, call, NULL, NULL));
    if (m >= 0 && sp_streq(x->mods[m].path, x->cur->path)) cx_site(x, call, CXS_TRUE, NULL, -1);
    else if (!nt_is_const_ref_kind(nt_kind(nt, av[0])) || (m < 0 && cx_is_ancestor(x, av[0]) < 0 && !is_builtin_class_name(nt_str(nt, av[0], "name"))))
      cx_stop(x, call, "is asked `%s` of a class that is not known here", nm);
    return;
  }
  /* a method the program gives the builtin itself */
  for (int a = 0; a < x->nal; a++)
    if (sp_streq(x->al[a].neu, nm) && cx_owner_reaches(x, x->al[a].owner)) {
      const char *old = x->al[a].old;
      int own = 0;
      for (int i = 0; i < x->ndefs; i++) own |= !x->defs[i].hidden && sp_streq(x->defs[i].name, old) && !nt_int(nt, x->defs[i].node, "node_bi", 0);
      if (!own && cx_answers_other(old) && !cx_blockless_enum(old) && !cx_builtin_calls_back(x, cls, old, BCR_SELF)) return;   /* (the builtin's) */
      cx_stop(x, call, "is the receiver of `%s`, an alias the program defines", nm);
      return;
    }
  for (int i = 0; i < x->ncalls; i++) {
    const char *dm = nt_str(nt, x->calls[i], "name");
    if (!dm || !(sp_streq(dm, "define_method") || sp_streq(dm, "alias_method") || sp_streq(dm, "define_singleton_method") || sp_streq(dm, "send"))) continue;
    const int *dv; int dn = cx_args(nt, x->calls[i], &dv), sent = sp_streq(dm, "send");
    const char *first = dn > sent ? cx_name_arg(nt, dv[0]) : NULL;
    if (sent && !(first && (sp_streq(first, "define_method") || sp_streq(first, "alias_method")))) continue;
    const char *s = dn > sent ? cx_name_arg(nt, dv[sent]) : NULL;
    if (s && !sp_streq(s, nm)) continue;
    int dr = nt_ref(nt, x->calls[i], "receiver"), rooted = 0;
    const char *on = dr >= 0 && nt_kind(nt, dr) != NK_SelfNode ? cx_const_text(x, dr, &rooted) : cx_scope_path(x, x->calls[i], NULL, NULL);
    if (on && !cx_owner_reaches(x, on)) continue;
    if (!on && !s) continue;
    cx_stop(x, call, "is the receiver of `%s`, which the program defines with define_method or alias_method", nm); return;
  }
  int own = -1;
  for (int i = 0; i < x->ndefs; i++) {
    const CxDef *d = &x->defs[i];
    if (d->hidden || !sp_streq(d->name, nm)) continue;
    if (nt_int(nt, d->node, "node_bi", 0) && cx_is_core_owner(d->owner)) continue;   /* (builtins/: the builtin itself) */
    if (d->inblock == 2) continue;
    if (d->inblock) { cx_stop(x, call, "is the receiver of `%s`, which the program defines in a block or on one object", nm); return; }
    if (d->cside) continue;
    if (sp_streq(d->owner, cls)) own = i;
    else if (cx_is_core_owner(d->owner) || (d->owner[0] == 0 && recv < 0) ||
             (x->has_core_mixin && cx_mod_at(x, d->owner) >= 0 && x->mods[cx_mod_at(x, d->owner)].is_mod)) {
      if (h >= 0) continue;
      cx_stop(x, call, "is the receiver of `%s`, which the program defines for every object", nm); return;
    }
  }
  if (own >= 0) { cx_enter_self(x, own); if (x->defs[own].ret) cx_value(x, call); return; }

  if (recv < 0 && h < 0 && builtin_owns_instance_method("Kernel", nm) && !builtin_owns_public_instance_method("Kernel", nm)) {
    if (cx_word_in("binding eval instance_eval lambda proc Array Hash String catch throw set_trace_func", nm))
      cx_stop(x, call, "is self where `%s` runs", nm);
    return;   /* (puts, raise, format: a function, not a call on the object) */
  }
  if (!cx_builtin_answers(cls, nm) && !sp_streq(nm, "to_json")) {
    int m = cx_hidden(x, x->cur, "method_missing", &callee);
    if (h >= 0) return;
    if (attr_write && m >= 0) { cx_stop(x, call, "is the receiver of the assignment `%s`, which method_missing takes", nm); return; }
    if (m >= 0) {
      if (cx_word_in("pretty_inspect pretty_print to_yaml to_set psych_to_yaml", nm)) {
        cx_stop(x, call, "is the receiver of `%s`, which a library may define", nm); return;
      }
      cx_site(x, call, CXS_MISSING, callee, m);
    }
    return;
  }
  if (cx_answers_self(nm) || cx_answers_other(nm)) {
    if (!blk && cx_blockless_enum(nm) && !(argc > 0 && cx_word_in("index find_index rindex", nm))) {
      cx_stop(x, call, "goes into the Enumerator `%s` answers", nm); return;
    }
    const char *by = cx_builtin_calls_back(x, cls, nm, BCR_SELF);
    if (!by && !builtin_owns_instance_method(cls, nm) && builtin_owns_instance_method("Enumerable", nm) &&
        cx_hidden(x, x->cur, "each", NULL) >= 0) by = "each";
    if (!by && sp_streq(cls, "Hash") && cx_word_in("[] dig values_at", nm) && cx_hidden(x, x->cur, "default", NULL) >= 0) by = "default";
    if (!by && cx_word_in("!= ===", nm) && cx_hidden(x, x->cur, "==", NULL) >= 0) by = "==";
    if (by && !sp_streq(by, nm)) { cx_stop(x, call, "is the receiver of a builtin that calls the module's %s", by); return; }
    if (cx_answers_self(nm)) cx_value(x, call);
    return;
  }
  if (h < 0) cx_stop(x, call, "is the receiver of `%s`, which may hand it on or read its class", nm);
}

/* one step up: where the value of `id` goes */
static void cx_step(Cx *x, int id) {
  const NodeTable *nt = x->nt;
  int p = x->par[id];
  if (p < 0 || cx_dead_read(x, id)) return;
  NodeKind k = nt_kind(nt, p);
  switch (k) {
  case NK_StatementsNode: {
    int n = 0; const int *b = nt_arr(nt, p, "body", &n);
    if (n && b[n - 1] == id) cx_value(x, p);
    return;
  }
  case NK_AndNode:
    if (id == nt_ref(nt, p, "right")) cx_value(x, p);   /* (a Hash or an Array on the left is true) */
    return;
  case NK_ParenthesesNode: case NK_ElseNode: case NK_OrNode: case NK_RescueModifierNode:
    cx_value(x, p); return;
  case NK_CaseMatchNode:
    if (id != nt_ref(nt, p, "predicate")) { cx_value(x, p); return; }
    break;
  case NK_IfNode: case NK_UnlessNode: case NK_InNode:
    if (id == nt_ref(nt, p, "pattern")) break;
    if (id != nt_ref(nt, p, "predicate")) cx_value(x, p);
    return;
  case NK_WhenNode:
    if (id == nt_ref(nt, p, "statements")) { cx_value(x, p); return; }
    break;
  case NK_CaseNode:
    if (id != nt_ref(nt, p, "predicate")) { cx_value(x, p); return; }
    {
      int wn = 0; const int *ws = nt_arr(nt, p, "conditions", &wn);
      for (int i = 0; i < wn; i++) {
        int cn = 0; const int *cs = nt_arr(nt, ws[i], "conditions", &cn);
        for (int j = 0; j < cn; j++) {
          int m = nt_is_const_ref_kind(nt_kind(nt, cs[j])) ? cx_resolve_mod(x, cs[j], cx_scope_path(x, p, NULL, NULL)) : -1;
          if (m >= 0 ? sp_streq(x->mods[m].path, x->cur->path) : cx_is_ancestor(x, cs[j]) < 0) {
            cx_stop(x, cs[j], "is compared in a `when` that may ask for the module", NULL); return;
          }
        }
      }
    }
    return;
  case NK_BeginNode:
    if (id != nt_ref(nt, p, "ensure_clause")) cx_value(x, p);
    return;
  case NK_RescueNode:
    if (id == nt_ref(nt, p, "statements") || id == nt_ref(nt, p, "subsequent")) { cx_value(x, p); return; }
    break;
  case NK_EnsureNode: case NK_WhileNode: case NK_UntilNode: case NK_ProgramNode: case NK_ClassNode: case NK_ModuleNode:
    return;
  case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
    cx_var(x, CXV_LOCAL, p, nt_str(nt, p, "name")); cx_value(x, p); return;
  case NK_OptionalParameterNode:
    cx_var(x, CXV_LOCAL, p, nt_str(nt, p, "name")); return;
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
    cx_var(x, CXV_IVAR, p, nt_str(nt, p, "name")); cx_value(x, p); return;
  case NK_ConstantWriteNode:
    cx_var(x, CXV_CONST, p, nt_str(nt, p, "name")); cx_value(x, p); return;
  case NK_DefNode:
    for (int i = 0; i < x->ndefs; i++) if (x->defs[i].node == p) cx_def_answers(x, i);
    return;
  case NK_EmbeddedStatementsNode:
    if (cx_hook(x, "to_s")) cx_stop(x, id, "is interpolated, which calls a to_s the module or the program defines", NULL);
    return;
  case NK_IndexOperatorWriteNode: case NK_IndexOrWriteNode: case NK_IndexAndWriteNode:
    if (id == nt_ref(nt, p, "receiver") && cx_hidden(x, x->cur, "[]", NULL) < 0 && cx_hidden(x, x->cur, "[]=", NULL) < 0 &&
        cx_hidden(x, x->cur, "default", NULL) < 0) return;
    break;
  case NK_ArgumentsNode: {
    int q = x->par[p], n = 0;
    NodeKind qk = q >= 0 ? nt_kind(nt, q) : NK_NONE;
    nt_arr(nt, p, "arguments", &n);
    if (qk == NK_CallNode) { cx_argument(x, q, id); return; }
    if (qk == NK_ReturnNode && n == 1) {
      int home = cx_home(x, q);
      if (home >= 0 && nt_kind(nt, home) == NK_DefNode) {
        for (int i = 0; i < x->ndefs; i++) if (x->defs[i].node == home) cx_def_answers(x, i);
        return;
      }
      return;
    }
    if (qk == NK_YieldNode) { cx_stop(x, id, "is yielded to a block", NULL); return; }
    break;
  }
  case NK_CallNode:
    if (id == nt_ref(nt, p, "receiver")) { cx_receiver(x, p); return; }
    break;
  case NK_BlockNode: {
    /* the block's own value, which the call ignores or not */
    int q = x->par[p];
    const char *nm = q >= 0 && nt_kind(nt, q) == NK_CallNode ? nt_str(nt, q, "name") : NULL;
    if (nm && cx_word_in("each each_with_index each_pair each_key each_value each_index times tap loop upto downto at_exit", nm) && !cx_program_names(x, nm)) return;
    cx_stop(x, id, "is the value of a block", NULL);
    return;
  }
  case NK_ArrayNode: case NK_AssocNode: cx_stop(x, id, "goes into an Array or a Hash", NULL); return;
  case NK_GlobalVariableWriteNode: case NK_ClassVariableWriteNode: cx_stop(x, id, "goes into a global or class variable", NULL); return;
  default: break;
  }
  cx_stop(x, id, "is used where it cannot be followed", NULL);
}

/* ---- where the extended object is made ---- */

/* The literals and `new`s the receiver of an extend can hold, handed to fn; 0 when it can hold anything else */
typedef struct { int ids[64]; int n; } CxMakings;
static int cx_unparen(const NodeTable *nt, int id) {   /* what one expression in parentheses is */
  for (int d = 0; d < 16 && id >= 0 && nt_kind(nt, id) == NK_ParenthesesNode; d++) {
    int n = 0, body = nt_ref(nt, id, "body");
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    if (n != 1) return id;
    id = b[0];
  }
  return id;
}
static int cx_makings(Cx *x, int id, CxMakings *mk, int depth) {
  NodeTable *nt = x->nt;
  NodeKind k = nt_kind(nt, id);
  if (depth > 16) return 0;
  if (k == NK_NilNode) return 1;
  if (k == NK_HashNode || k == NK_ArrayNode) {
    for (int i = 0; i < mk->n; i++) if (mk->ids[i] == id) return 1;
    if (mk->n == 64) return 0;
    mk->ids[mk->n++] = id;
    return 1;
  }
  if (k == NK_ParenthesesNode) return cx_makings(x, nt_ref(nt, id, "body"), mk, depth + 1);
  if (k == NK_StatementsNode) {
    int n = 0; const int *b = nt_arr(nt, id, "body", &n);
    return n == 1 && cx_makings(x, b[0], mk, depth + 1);
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, id, "name");
    int r = cx_unparen(nt, nt_ref(nt, id, "receiver")), rooted = 0;
    if (!nm || r < 0) return 0;
    const char *t = nt_is_const_ref_kind(nt_kind(nt, r)) ? cx_const_text(x, r, &rooted) : NULL;
    if (t && (sp_streq(t, "Hash") || sp_streq(t, "Array")) && sp_streq(nm, "new")) {
      /* (a block of Hash.new is handed the Hash) */
      if (nt_ref(nt, id, "block") >= 0 || cx_superclass_def(x, t, "initialize", 0, (int[1]){ 0 }, 1) || mk->n == 64) return 0;
      for (int i = 0; i < mk->n; i++) if (mk->ids[i] == id) return 1;
      mk->ids[mk->n++] = id;
      return 1;
    }
    const int *av;
    if ((sp_streq(nm, "freeze") || sp_streq(nm, "itself")) && cx_args(nt, id, &av) == 0) return cx_makings(x, r, mk, depth + 1);
    return 0;
  }
  if (k != NK_LocalVariableReadNode && k != NK_InstanceVariableReadNode && k != NK_ConstantReadNode) return 0;
  const char *var = nt_str(nt, id, "name");
  if (!var) return 0;
  int home = k == NK_LocalVariableReadNode ? cx_home(x, id) : -1, writes = 0;
  const char *cls = k == NK_InstanceVariableReadNode ? cx_scope_path(x, id, NULL, NULL) : "";
  for (int i = 0; i < x->npar; i++) {
    if (x->par[i] == -2) continue;
    NodeKind w = nt_kind(nt, i);
    int plain, other;
    if (k == NK_LocalVariableReadNode) {
      plain = w == NK_LocalVariableWriteNode || w == NK_LocalVariableOrWriteNode;
      other = !plain && (nt_is_lvar_write_kind(w) || w == NK_LocalVariableTargetNode || nt_is_param_kind(w));
    }
    else if (k == NK_InstanceVariableReadNode) {
      plain = w == NK_InstanceVariableWriteNode || w == NK_InstanceVariableOrWriteNode;
      other = !plain && (nt_is_ivar_write_kind(w) || w == NK_InstanceVariableTargetNode);
    }
    else {
      plain = w == NK_ConstantWriteNode;
      other = !plain && (nt_is_const_target_kind(w) || w == NK_ConstantOrWriteNode);
    }
    if (!plain && !other) continue;
    const char *nm = nt_str(nt, i, "name");
    if (!nm || !sp_streq(nm, var)) continue;
    if (home >= 0 && cx_home(x, i) != home) continue;
    if (k == NK_InstanceVariableReadNode && !cx_ivar_related(x, cx_scope_path(x, i, NULL, NULL), cls)) continue;
    if (other || !cx_makings(x, nt_ref(nt, i, "value"), mk, depth + 1)) return 0;
    writes++;
  }
  if (k == NK_InstanceVariableReadNode) {
    if (cx_attr_declares(x, var + 1, 1)) return 0;
    for (int i = 0; i < x->ncalls; i++) {
      const char *nm = nt_str(nt, x->calls[i], "name");
      const int *av;
      if (!nm || !sp_streq(nm, "instance_variable_set")) continue;
      const char *s = cx_args(nt, x->calls[i], &av) ? cx_name_arg(nt, av[0]) : NULL;
      if (!s || sp_streq(s, var)) return 0;
    }
  }
  return writes > 0;
}
static const char *cx_making_class(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_HashNode) return "Hash";
  if (k == NK_ArrayNode) return "Array";
  const char *of = nt_str(nt, cx_unparen(nt, nt_ref(nt, id, "receiver")), "name");
  return of && sp_streq(of, "Hash") ? "Hash" : "Array";
}

/* ---- the rewrite ---- */

static int cx_test(NodeTable *nt, int recv, int num) {
  int av[2] = { recv, ast_int(nt, num) };
  int t = ast_call(nt, -1, "__core_extended", ast_args(nt, av, 2));
  nt_mark_builtin_call(nt, t);
  return t;
}
static int cx_if(NodeTable *nt, int test, int yes, int no) {
  int f = nt_new_node(nt, "IfNode"), e = nt_new_node(nt, "ElseNode");
  nt_node_set_ref(nt, f, "predicate", test);
  nt_node_set_ref(nt, f, "statements", ast_stmts(nt, &yes, 1));
  nt_node_set_ref(nt, e, "statements", ast_stmts(nt, &no, 1));
  nt_node_set_ref(nt, f, "subsequent", e);
  return f;
}
/* node `id` becomes `(pre; value)`, or the value alone in its parentheses */
static void cx_become(NodeTable *nt, int id, int pre, int value) {
  int n = 0, m = 0;
  const int *b = pre >= 0 && nt_kind(nt, pre) == NK_StatementsNode ? nt_arr(nt, pre, "body", &n) : NULL;
  int *st = sp_xmalloc(sizeof(int) * (size_t)(n + 2));
  for (int i = 0; i < n; i++) st[m++] = b[i];
  if (pre >= 0 && !b) st[m++] = pre;
  st[m++] = value;
  int body = ast_stmts(nt, st, m);
  free(st);
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", body);
}
/* does the call's receiver read a local that nothing else in the call writes: read again, it is the same object */
static int cx_steady_local(NodeTable *nt, int call, int recv) {
  if (nt_kind(nt, recv) != NK_LocalVariableReadNode) return 0;
  const char *var = nt_str(nt, recv, "name");
  int n = 0, steady = 1, *ids = nt_subtree_ids(nt, &call, 1, &n);
  for (int i = 0; i < n && steady; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    if (!nt_is_lvar_write_kind(k) && k != NK_LocalVariableTargetNode && !nt_is_param_kind(k)) continue;
    const char *nm = nt_str(nt, ids[i], "name");
    steady = !(nm && var && sp_streq(nm, var));
  }
  free(ids);
  return steady;
}
static void cx_rewrite_site(Cx *x, const CxSite *s, int serial) {
  NodeTable *nt = x->nt;
  int id = s->call, at = nt->count, wr = -1;
  char tmp[40];
  /* what holds the object: the receiver, self, or the argument of M === obj */
  int subj = s->kind == CXS_TRUE && s->def >= 0 ? s->def : nt_ref(nt, id, "receiver");
  int rd;
  if (subj < 0) rd = nt_new_node(nt, "SelfNode");
  else if (nt_kind(nt, subj) == NK_SelfNode || cx_steady_local(nt, id, subj)) rd = nt_clone_subtree(nt, subj);
  else {
    /* evaluated once, ahead of the arguments, as the call evaluates it */
    snprintf(tmp, sizeof tmp, "__cx%d_r%d", x->salt, serial);
    wr = ast_lvar_write(nt, tmp, subj);
    rd = ast_lvar_read(nt, tmp);
    nt_replace_child(nt, s->kind == CXS_TRUE && s->def >= 0 ? nt_ref(nt, id, "arguments") : id, subj, ast_lvar_read(nt, tmp));
  }
  int first = nt_int(nt, id, "core_extend_args_first", 0) && !(s->kind == CXS_TRUE && s->def >= 0);
  if (first) {   /* the arguments too, ahead of the question */
    const int *av; int n = cx_args(nt, id, &av);
    int *st = sp_xmalloc(sizeof(int) * (size_t)(n + 1)), *na = sp_xmalloc(sizeof(int) * (size_t)(n + 1)), m = 0;
    if (wr >= 0) st[m++] = wr;
    for (int i = 0; i < n; i++) na[i] = av[i];
    for (int i = 0; i < n; i++) {
      NodeKind k = nt_kind(nt, na[i]);
      if (k == NK_SymbolNode || k == NK_IntegerNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode) continue;
      snprintf(tmp, sizeof tmp, "__cx%d_a%d_%d", x->salt, serial, i);
      st[m++] = ast_lvar_write(nt, tmp, na[i]);
      na[i] = ast_lvar_read(nt, tmp);
    }
    nt_node_set_ref(nt, id, "arguments", ast_args(nt, na, n));
    nt_node_set_int(nt, id, "core_extend_args_first", 0);
    if (m) wr = m == 1 ? st[0] : ast_stmts(nt, st, m);
    free(st); free(na);
  }
  int plain = nt_clone_subtree(nt, id), yes;
  switch (s->kind) {
  case CXS_TRUE: {
    const int *av; int n = s->def < 0 ? cx_args(nt, id, &av) : 0;
    yes = nt_new_node(nt, "TrueNode");
    if (n > 1) {   /* (respond_to?'s second argument is evaluated) */
      int st[2] = { nt_clone_subtree(nt, av[1]), yes };
      yes = nt_new_node(nt, "ParenthesesNode");
      nt_node_set_ref(nt, yes, "body", ast_stmts(nt, st, 2));
    }
    break;
  }
  case CXS_ASK_MISSING: {
    /* respond_to?'s own answer is no: respond_to_missing?(name, include_all), as true or false */
    const int *av; int n = cx_args(nt, id, &av);
    int name = av[0], all = n > 1 ? av[1] : nt_new_node(nt, "FalseNode");
    av = NULL;
    int sym = ast_sym(nt, cx_name_arg(nt, name));
    int pass[2] = { sym, n > 1 ? nt_clone_subtree(nt, all) : all };
    int ask = ast_call(nt, nt_clone_subtree(nt, rd), s->callee, ast_args(nt, pass, 2));
    yes = cx_if(nt, ask, nt_new_node(nt, "TrueNode"), nt_new_node(nt, "FalseNode"));
    break;
  }
  default:
    yes = nt_clone_subtree(nt, id);
    if (subj < 0) nt_node_set_ref(nt, yes, "receiver", nt_new_node(nt, "SelfNode"));
    if (s->kind == CXS_MISSING) {
      const int *av; int n = cx_args(nt, yes, &av);
      int *na = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
      for (int i = 0; i < n; i++) na[i + 1] = av[i];
      na[0] = ast_sym(nt, nt_str(nt, id, "name"));
      nt_node_set_ref(nt, yes, "arguments", ast_args(nt, na, n + 1));
      free(na);
    }
    nt_node_set_str(nt, yes, "name", s->callee);
    if (nt_safe_nav(nt, yes)) nt_node_set_int(nt, yes, "safe_nav", 0);   /* (a marked receiver is not nil) */
  }
  cx_become(nt, id, wr, cx_if(nt, cx_test(nt, rd, s->num), yes, plain));
  comp_stamp_nodes_from(x->c, at, id);
}
static int cx_depth(const Cx *x, int id) {
  int d = 0;
  while (id >= 0) { id = x->par[id]; d++; }
  return d;
}

/* ---- the pass ---- */

typedef struct { int call; int group; CxMakings mk; } CxExtend;

static void cx_refuse(Cx *x, int call, int site, const char *why) {
  nt_node_set_str(x->nt, call, "core_extend_why", why);
  nt_node_set_int(x->nt, call, "core_extend_site", (long long)site + 1);
}
static int cx_group(Cx *x, const char *path, const char *cls) {
  for (int i = 0; i < x->ng; i++) if (sp_streq(x->g[i].path, path) && sp_streq(x->g[i].cls, cls)) return i;
  SP_VEC_ENSURE(x->g, x->cg, x->ng + 1, 4);
  x->g[x->ng] = (CxGroup){ x->ng + 1, path, cls, -1, -1, -1, "" };
  return x->ng++;
}
/* the runs of one group: from each making, until nothing new is reached */
static void cx_trace(Cx *x, CxGroup *g, const CxExtend *ex, int nex) {
  x->cur = g;
  x->seen = sp_xmalloc((size_t)x->npar + 1);
  memset(x->seen, 0, (size_t)x->npar + 1);
  x->nwork = x->nvars = 0;
  for (int i = 0; i < x->ndefs; i++) x->defs[i].self_in = x->defs[i].ret = 0;
  for (int i = 0; i < nex; i++)
    if (ex[i].group == (int)(g - x->g)) for (int j = 0; j < ex[i].mk.n; j++) cx_value(x, ex[i].mk.ids[j]);
  while (x->nwork && g->bad < 0) cx_step(x, x->work[--x->nwork]);
  free(x->seen); x->seen = NULL;
}
static void cx_free(Cx *x) {
  cx_index_free(x);
  for (int i = 0; i < x->nstrs; i++) free(x->strs[i]);
  free(x->strs); free(x->defs); free(x->al); free(x->mods); free(x->calls); free(x->supers); free(x->g);
  free(x->work); free(x->vars); free(x->sites);
}

void desugar_core_extend(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  /* (`extend M` in a class body has no receiver: most programs that name extend stop here) */
  int any = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int r = nm && sp_streq(nm, "extend") ? nt_ref(nt, id, "receiver") : -1;
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) { any = 1; break; }
  }
  if (!any) return;

  Cx x0 = { 0 }, *x = &x0;
  x->c = c; x->nt = nt;
  cx_index_all(x);
  CxExtend *ex = NULL; int nex = 0, cex = 0;
  for (int i = 0; i < x->ndefs; i++) if (sp_streq(x->defs[i].name, "extend")) { cx_free(x); return; }
  for (int i = 0; i < x->ncalls; i++) {
    int id = x->calls[i], r = nt_ref(nt, id, "receiver");
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, "extend") || r < 0) continue;
    CxExtend e = { id, -1, { { 0 }, 0 } };
    const int *av; int n = cx_args(nt, id, &av);
    if (!cx_makings(x, r, &e.mk, 0) || !e.mk.n) continue;   /* not a Hash or an Array the program makes in sight: refused as before */
    const char *cls = cx_making_class(nt, e.mk.ids[0]);
    int mixed = 0;
    for (int j = 1; j < e.mk.n; j++) if (!sp_streq(cx_making_class(nt, e.mk.ids[j]), cls)) mixed = 1;
    int m = n == 1 && !mixed && nt_ref(nt, id, "block") < 0 ? cx_resolve_mod(x, av[0], cx_scope_path(x, id, NULL, NULL)) : -1;
    if (m < 0 || !x->mods[m].is_mod) {
      cx_refuse(x, id, id, mixed ? "Object#extend is not supported on a variable that may hold a Hash or an Array"
                                 : "Object#extend is not supported on a Hash or an Array with anything but one module of the program by name");
      continue;
    }
    e.group = cx_group(x, cx_keep(x, sp_xstrdup(x->mods[m].path)), cls);
    SP_VEC_ENSURE(ex, cex, nex + 1, 8);
    ex[nex++] = e;
  }

  /* the modules' methods, as the builtin's */
  for (int gi = 0; gi < x->ng; gi++) {
    CxGroup *g = &x->g[gi];
    CxMethod *ms; const char *why; int body;
    int n = cx_module_methods(x, g->path, &ms, &why, &body), first = -1;
    for (int i = 0; i < n && !why; i++) { why = cx_method_unfit(x, g->cls, &ms[i]); }
    for (int i = 0; i < nex; i++) if (ex[i].group == gi && first < 0) first = ex[i].call;
    if (why) {
      g->bad = first;
      snprintf(g->why, sizeof g->why, "the module %s", why);
    }
    else if (n) cx_make_copies(x, g, ms, n, body);
    free(ms);
  }
  for (int i = 0; i < nex; i++) nt_node_set_int(nt, ex[i].call, "core_extend_num", ex[i].group + 1);
  cx_index_all(x);
  for (int i = 0; i < x->ndefs; i++) x->defs[i].hidden = (int)nt_int(nt, x->defs[i].node, "core_extend_num", 0);

  int *from = sp_xmalloc(sizeof(int) * (size_t)(x->ng + 1));
  for (int gi = 0; gi < x->ng; gi++) {
    CxGroup *g = &x->g[gi];
    from[gi] = x->nsites;
    if (g->bad < 0) cx_trace(x, g, ex, nex);
    if (g->bad >= 0) x->nsites = from[gi];
  }
  for (int i = 0; i < nex; i++) {
    const CxGroup *g = &x->g[ex[i].group];
    if (g->bad < 0) continue;
    char msg[700];
    int ln = (int)nt_int(nt, ex[i].call, "node_line", 0);
    if (g->bad == ex[i].call || !strncmp(g->why, "the module ", 11))
      snprintf(msg, sizeof msg, "Object#extend is not supported on %s %s with %s: %s (see docs/limitations.md)",
               g->cls[0] == 'A' ? "an" : "a", g->cls, g->path, g->why);
    else
      snprintf(msg, sizeof msg, "Object#extend is not supported on %s %s that cannot be followed to every call on it: extended with %s "
               "at line %d, here it %s (see docs/limitations.md)", g->cls[0] == 'A' ? "an" : "a", g->cls, g->path, ln, g->why);
    cx_refuse(x, ex[i].call, !strncmp(g->why, "the module ", 11) ? ex[i].call : g->bad, msg);
  }

  /* names for the temporaries that no local of the program has */
  for (int again = 1; again; ) {
    char pre[24];
    int pn = snprintf(pre, sizeof pre, "__cx%d_", x->salt);
    again = 0;
    for (int i = 0; i < nt->count && !again; i++) {
      NodeKind k = nt_kind(nt, i);
      const char *nm = nt_is_lvar_write_kind(k) || k == NK_LocalVariableTargetNode || nt_is_param_kind(k) ? nt_str(nt, i, "name") : NULL;
      again = nm && !strncmp(nm, pre, (size_t)pn);
    }
    if (again) x->salt++;
  }
  /* the extends, ahead of the calls: a call written on one, or with one in its arguments, is copied with the mark set */
  for (int i = 0; i < nex; i++) {
    CxGroup *g = &x->g[ex[i].group];
    if (g->bad >= 0) continue;
    int at = nt->count, id = ex[i].call, r = nt_ref(nt, id, "receiver");
    int skip = nt_safe_nav(nt, id) != 0;
    char tmp[40];
    snprintf(tmp, sizeof tmp, "__cx%d_e%d", x->salt, i);
    int wr = ast_lvar_write(nt, tmp, r);
    int av[2] = { ast_lvar_read(nt, tmp), ast_int(nt, skip ? -g->num : g->num) };
    int mark = ast_call(nt, -1, "__core_extend", ast_args(nt, av, 2));
    nt_mark_builtin_call(nt, mark);
    int st[3] = { wr, mark, ast_lvar_read(nt, tmp) };
    int body = ast_stmts(nt, st, 3);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    comp_stamp_nodes_from(c, at, id);
  }
  /* the calls, the innermost first: an outer one is copied with the ones in its arguments rewritten */
  int *depth = sp_xmalloc(sizeof(int) * (size_t)(x->nsites + 1));
  for (int i = 0; i < x->nsites; i++) depth[i] = cx_depth(x, x->sites[i].call);
  for (int i = 1; i < x->nsites; i++)
    for (int j = i; j > 0 && depth[j] > depth[j - 1]; j--) {
      CxSite t = x->sites[j]; x->sites[j] = x->sites[j - 1]; x->sites[j - 1] = t;
      int d = depth[j]; depth[j] = depth[j - 1]; depth[j - 1] = d;
    }
  free(depth);
  for (int i = 0; i < x->nsites; i++) {
    CxSite *s = &x->sites[i];
    int dup = 0;
    for (int j = 0; j < i && !dup; j++) dup = x->sites[j].call == s->call && x->sites[j].num == s->num && x->sites[j].kind == s->kind;
    if (dup) continue;
    int old = s->call;
    cx_rewrite_site(x, s, i);
    /* a second module's test of the same call goes around the call as written, where it is now */
    for (int j = i + 1; j < x->nsites; j++) {
      if (x->sites[j].call != old || (x->sites[j].num == s->num && x->sites[j].kind == s->kind)) continue;
      int bn = 0; const int *b = nt_arr(nt, nt_ref(nt, old, "body"), "body", &bn);
      int en = 0; const int *eb = nt_arr(nt, nt_ref(nt, nt_ref(nt, b[bn - 1], "subsequent"), "statements"), "body", &en);
      x->sites[j].call = eb[0];
      if (x->sites[j].kind == CXS_TRUE && x->sites[j].def >= 0) { const int *av; cx_args(nt, eb[0], &av); x->sites[j].def = av[0]; }
    }
  }
  for (int gi = 0; gi < x->ng; gi++) if (x->g[gi].bad >= 0) cx_drop_copies(x, &x->g[gi]);
  comp_grow_node_arrays(c);
  free(from); free(ex);
  cx_free(x);
}
