/* analyze_desugar_const.c -- constant lookup, value-path constant write, and
   dynamic const_get / const_defined? desugaring helpers, split out of
   analyze_desugar.c. */
#include "analyze_internal.h"
#include "call_plan.h"
#include "builtin_names.h"
#include "sp_strtab.h"
#include <stdio.h>
#include <stdlib.h>

/* ---- `const_get :Name` on self in a class method ----------------------------
 *
 *   class GObject
 *     class << self
 *       def ffi_managed_struct = const_get(:ManagedStruct)
 *     end
 *   end
 *   class Image < GObject
 *     class ManagedStruct < GObject::ManagedStruct; end
 *   end
 *
 * The literal name resolves against whichever class self is at run time, so
 * each class that defines `Name` in its body (and the method's own class) gets
 *
 *   def self.__spinel_cg_Name = Name
 *
 * and the call becomes `__spinel_cg_Name` on self: class-method dispatch then
 * picks the nearest definition, as the ancestor lookup would. */

/* Shared AST construction & constant-kind helpers local to this TU. */
typedef enum {
  SCG_DEF_READ = 0,
  SCG_DEF_RAISE_UNINIT = 1,
  SCG_DEF_DEFINED_TRUE = 2,
  SCG_DEF_DEFINED_PATH = 3,
  SCG_DEF_RAISE_PRIVATE = 4,
  SCG_DEF_CONST_MISSING = 5
} ScgDefKind;

static int scg_is_const_write_kind(NodeKind k) {
  return k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
         k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode ||
         k == NK_ConstantTargetNode;
}

static int scg_is_const_path_write_kind(NodeKind k) {
  return k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
         k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode;
}

static int scg_is_self_class_call(const NodeTable *nt, int id) {
  if (id < 0 || nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_CLASS) ||
      nt_ref(nt, id, "arguments") >= 0) return 0;
  int recv = nt_ref(nt, id, "receiver");
  return recv >= 0 && nt_kind(nt, recv) == NK_SelfNode;
}

static int dc_const_read(NodeTable *nt, int like, const char *name) {
  int cr = fwd_new_node_like(nt, like, "ConstantReadNode");
  nt_node_set_str(nt, cr, "name", name);
  return cr;
}

static int dc_symbol(NodeTable *nt, int like, const char *name) {
  int sym = fwd_new_node_like(nt, like, "SymbolNode");
  nt_node_set_str(nt, sym, "value", name);
  return sym;
}

static int dc_stmts(NodeTable *nt, int like, const int *v, int n) {
  int s = fwd_new_node_like(nt, like, "StatementsNode");
  nt_node_set_arr(nt, s, "body", v, n);
  return s;
}

static int dc_stmts1(NodeTable *nt, int like, int stmt) {
  return dc_stmts(nt, like, &stmt, 1);
}

static int dc_lvar_write(NodeTable *nt, int like, const char *lv, int val, int set_depth0) {
  int w = fwd_new_node_like(nt, like, "LocalVariableWriteNode");
  nt_node_set_str(nt, w, "name", lv);
  if (set_depth0) nt_node_set_int(nt, w, "depth", 0);
  nt_node_set_ref(nt, w, "value", val);
  return w;
}

static int dc_lvar_read(NodeTable *nt, int like, const char *lv, int set_depth0) {
  int r = fwd_new_node_like(nt, like, "LocalVariableReadNode");
  nt_node_set_str(nt, r, "name", lv);
  if (set_depth0) nt_node_set_int(nt, r, "depth", 0);
  return r;
}

static int dc_call(NodeTable *nt, int like, int recv, const char *name, const int *av, int an) {
  int c = fwd_new_node_like(nt, like, "CallNode");
  nt_node_set_str(nt, c, "name", name);
  if (recv >= 0) nt_node_set_ref(nt, c, "receiver", recv);
  if (an > 0) {
    int a = fwd_new_node_like(nt, like, "ArgumentsNode");
    nt_node_set_arr(nt, a, "arguments", av, an);
    nt_node_set_ref(nt, c, "arguments", a);
  }
  return c;
}

static int dc_call0(NodeTable *nt, int like, int recv, const char *name) {
  return dc_call(nt, like, recv, name, NULL, 0);
}

static int dc_call1(NodeTable *nt, int like, int recv, const char *name, int arg) {
  return dc_call(nt, like, recv, name, &arg, 1);
}

/* Collect a linked list (indexed by next[]) in reverse order in O(N).
   Uses stack_buf when length <= stack_cap; otherwise allocates (caller frees
   if returned pointer != stack_buf). */
static int *dc_collect_reverse(int head, const int *next, int *stack_buf, int stack_cap, int *nout) {
  int n = 0;
  for (int x = head; x >= 0; x = next[x]) n++;
  *nout = n;
  if (n == 0) return stack_buf;
  int *buf = n <= stack_cap ? stack_buf : sp_xmalloc(sizeof(int) * (size_t)n);
  int pos = n;
  for (int x = head; x >= 0; x = next[x]) buf[--pos] = x;
  return buf;
}

static void scg_add_def_body(NodeTable *nt, int cls, const char *cname, int like, ScgDefKind kind,
                             const char *from, const char *mname);
/* The constant the getter named `name` reads (the plain one, a private constant's, inherit off's, and that of a path
   whose definition may not run), or NULL */
const char *scg_getter_const(const char *name) {
  if (!name || strncmp(name, "__spinel_cg", 11) != 0) return NULL;
  if (name[11] == '_') return name + 12;
  return (name[11] == 'p' || name[11] == 'i' || name[11] == 'u') && name[12] == '_' ? name + 13 : NULL;
}
/* Every binding of the name is at the top level -- a constant write or
   multiple-assignment target outside any class or module body, `::X =` or
   `Object::X =`, or a top-level class or module of the name -- and there is
   one; no const_set names it and no const_missing is defined */
static int scg_bound_only_toplevel(const NodeTable *nt, const int *parent, const char *cname, int n0) {
  if (!parent) return 0;
  int any = 0;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *wn = NULL;
    int path = -1;   /* (a path, whose parent must be none or Object) */
    if (scg_is_const_write_kind(k))
      wn = nt_str(nt, id, "name");
    else if (k == NK_ConstantPathTargetNode) {
      wn = nt_str(nt, id, "name");
      path = id;
    }
    else if (scg_is_const_path_write_kind(k)) {
      int t = nt_ref(nt, id, "target");
      wn = t >= 0 ? nt_str(nt, t, "name") : NULL;
      path = t;
    }
    else if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, id, "constant_path");
      wn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      if (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode) path = cp;
    }
    else if (k == NK_DefNode && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "const_missing")) return 0;
    else if (k == NK_CallNode && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "const_set")) {
      int a = nt_ref(nt, id, "arguments"), an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (an < 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return 0;
      wn = nt_str(nt, av[0], "value");
      if (wn && sp_streq(wn, cname)) return 0;
      continue;
    }
    if (!wn || !sp_streq(wn, cname)) continue;
    if (path >= 0) {
      int pp = nt_ref(nt, path, "parent");
      if (pp >= 0 && !((nt_kind(nt, pp) == NK_ConstantReadNode ||
                        (nt_kind(nt, pp) == NK_ConstantPathNode && nt_ref(nt, pp, "parent") < 0)) &&
                       nt_str(nt, pp, "name") && sp_streq(nt_str(nt, pp, "name"), "Object"))) return 0;
    }
    for (int p = parent[id]; p >= 0; p = parent[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (pk == NK_ClassNode || pk == NK_ModuleNode || pk == NK_SingletonClassNode || pk == NK_DefNode) return 0;
      if (pk == NK_CallNode && nt_ref(nt, p, "block") >= 0) return 0;   /* (a Class.new or class_eval block, say) */
    }
    any = 1;
  }
  return any;
}
/* `::A::B::cname` for `from` "A::B" */
static int scg_path_node(NodeTable *nt, int like, const char *from, const char *cname) {
  int par = -1;
  for (const char *p = from; ; ) {
    const char *e = strstr(p, "::");
    char seg[256];
    snprintf(seg, sizeof seg, "%.*s", (int)(e ? (size_t)(e - p) : strlen(p)), p);
    int cp = fwd_new_node_like(nt, like, "ConstantPathNode");
    nt_node_set_str(nt, cp, "name", seg);
    if (par >= 0) nt_node_set_ref(nt, cp, "parent", par);
    par = cp;
    if (!e) break;
    p = e + 2;
  }
  int cr = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, cr, "name", cname);
  nt_node_set_ref(nt, cr, "parent", par);
  return cr;
}
/* Emit a singleton getter body according to `kind` (see ScgDefKind):
   read the constant (from `from` or lexically), raise uninitialized/private
   NameError, answer defined? ("constant" or runtime path/nil), or invoke
   const_missing. */
static void scg_add_def_body(NodeTable *nt, int cls, const char *cname, int like, ScgDefKind kind,
                             const char *from, const char *mname) {
  int body = class_def_body(nt, cls);
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) {
    int nb = dc_stmts(nt, like, NULL, 0);
    class_def_set_body(nt, cls, nb);
    body = nb;
  }
  int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
  for (int k = 0; k < bn; k++)
    if (nt_kind(nt, bs[k]) == NK_DefNode && nt_str(nt, bs[k], "name") &&
        sp_streq(nt_str(nt, bs[k], "name"), mname)) return;
  int d = fwd_new_node_like(nt, like, "DefNode");
  int db = fwd_new_node_like(nt, like, "StatementsNode");
  if (kind == SCG_DEF_DEFINED_TRUE) {
    int sn = nt_new_frozen_str_like(nt, like, "constant");   /* defined?'s answers are frozen */
    nt_node_set_arr(nt, db, "body", &sn, 1);
  }
  else if (kind == SCG_DEF_DEFINED_PATH && from) {
    /* A block may have set the constant since the class opened, or its
       definition may not have run (under a condition, or written later). Ask
       about its qualified path at runtime, without lexical fallback, at each
       holder `from` lists. */
    int dn = -1;
    SP_NAME(one);
    for (const char *p = from; p; ) {
      const char *e = strchr(p, ' ');
      size_t olen = e ? (size_t)(e - p) : strlen(p);
      const char *seg = sp_namef(&one, "%.*s", (int)olen, p);
      int d1 = fwd_new_node_like(nt, like, "DefinedNode");
      nt_node_set_ref(nt, d1, "value", scg_path_node(nt, like, seg, cname));
      if (dn >= 0) {
        int o = fwd_new_node_like(nt, like, "OrNode");
        nt_node_set_ref(nt, o, "left", dn);
        nt_node_set_ref(nt, o, "right", d1);
        d1 = o;
      }
      dn = d1;
      p = e ? e + 1 : NULL;
    }
    nt_node_set_arr(nt, db, "body", &dn, 1);
  }
  else if (kind == SCG_DEF_DEFINED_PATH) {
    /* nil, typed as defined?'s answer is (a bare nil would make the twin
       return nothing while its siblings return a String) */
    int dn = fwd_new_node_like(nt, like, "DefinedNode");
    nt_node_set_ref(nt, dn, "value", dc_const_read(nt, like, "SpinelNoSuchConstant__"));
    nt_node_set_arr(nt, db, "body", &dn, 1);
  }
  else if (kind == SCG_DEF_CONST_MISSING) {
    /* const_missing(:X), on the class the lookup ran on */
    int sym = dc_symbol(nt, like, cname);
    int cm = dc_call1(nt, like, -1, "const_missing", sym);
    nt_node_set_arr(nt, db, "body", &cm, 1);
  }
  else if (kind == SCG_DEF_RAISE_PRIVATE) {
    /* raise NameError, "private constant K::X referenced"; nil -- K the
       class or module that holds it, as CRuby names it */
    SP_NAME(msg);
    int ne = dc_const_read(nt, like, "NameError");
    int ms = nt_new_frozen_str_like(nt, like, sp_namef(&msg, "private constant %s::%s referenced", from ? from : "", cname));
    int av[2] = { ne, ms };
    int rc = dc_call(nt, like, -1, "raise", av, 2);
    int nl = fwd_new_node_like(nt, like, "NilNode");
    int bb[2] = { rc, nl };
    nt_node_set_arr(nt, db, "body", bb, 2);
  }
  else if (kind == SCG_DEF_RAISE_UNINIT) {
    /* raise NameError.new("uninitialized constant #{name}::X", :X, receiver: self); nil -- the
       class the lookup ran on, as CRuby names it */
    SP_NAME(tail);
    int ne = dc_const_read(nt, like, "NameError");
    int msg = fwd_new_node_like(nt, like, "InterpolatedStringNode");
    int es = fwd_new_node_like(nt, like, "EmbeddedStatementsNode");
    int nm = dc_call0(nt, like, fwd_new_node_like(nt, like, "SelfNode"), "name");
    nt_set_ignore_visibility(nt, nm, 1);
    nt_node_set_ref(nt, es, "statements", dc_stmts1(nt, like, nm));
    int p0 = nt_new_frozen_str_like(nt, like, "uninitialized constant ");
    int p2 = nt_new_frozen_str_like(nt, like, sp_namef(&tail, "::%s", cname));
    int parts[3] = { p0, es, p2 };
    nt_node_set_arr(nt, msg, "parts", parts, 3);
    int sym = dc_symbol(nt, like, cname);
    int key = dc_symbol(nt, like, "receiver");
    int as = fwd_new_node_like(nt, like, "AssocNode");
    nt_node_set_ref(nt, as, "key", key);
    nt_node_set_ref(nt, as, "value", fwd_new_node_like(nt, like, "SelfNode"));
    int kw = fwd_new_node_like(nt, like, "KeywordHashNode");
    nt_node_set_arr(nt, kw, "elements", &as, 1);
    int ev[3] = { msg, sym, kw };
    int ec = dc_call(nt, like, ne, "new", ev, 3);
    int rc = dc_call1(nt, like, -1, "raise", ec);
    int nl = fwd_new_node_like(nt, like, "NilNode");
    int bb[2] = { rc, nl };
    nt_node_set_arr(nt, db, "body", bb, 2);
  }
  else if (from) {
    int cr = scg_path_node(nt, like, from, cname);
    nt_node_set_arr(nt, db, "body", &cr, 1);
  }
  else {
    int cr = dc_const_read(nt, like, cname);
    nt_node_set_arr(nt, db, "body", &cr, 1);
  }
  nt_node_set_str(nt, d, "name", mname);
  nt_node_set_ref(nt, d, "receiver", fwd_new_node_like(nt, like, "SelfNode"));
  nt_node_set_ref(nt, d, "body", db);
  int *out = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  out[0] = d;
  if (bn) memcpy(out + 1, bs, sizeof(int) * (size_t)bn);
  nt_node_set_arr(nt, body, "body", out, bn + 1);
  free(out);
}

/* Can nothing hold `cname` under a scope other than the top level: no class or module body writes it, no
   const_set, autoload or const_missing could, and no builtin has it? */
static int scg_held_nowhere(Compiler *c, const NodeTable *nt, const int *parent, const char *cname, int n0) {
  if (builtin_name_under_scope(c, cname)) return 0;
  for (int m = 0; m < n0; m++) {
    NodeKind k = nt_kind(nt, m);
    const char *nm = nt_str(nt, m, "name");
    if (k == NK_SymbolNode) nm = nt_str(nt, m, "value");
    if (nm && (sp_streq(nm, "const_set") || sp_streq(nm, "const_missing") || sp_streq(nm, "autoload"))) return 0;
    int scoped = 0;
    if (scg_is_const_path_write_kind(k)) {
      nm = scg_const_name(nt, nt_ref(nt, m, "target"));
      scoped = 1;
    }
    else if (nt_is_class_or_mod_kind(k)) {
      int cp = nt_ref(nt, m, "constant_path");
      nm = cp >= 0 ? scg_const_name(nt, cp) : NULL;
      scoped = cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode;
    }
    else if (!scg_is_const_write_kind(k)) continue;
    if (!nm || !sp_streq(nm, cname)) continue;
    for (int p = parent[m]; p >= 0 && !scoped; p = parent[p])
      scoped = class_def_opens_frame(nt, p) || nt_kind(nt, p) == NK_SingletonClassNode;
    if (scoped) return 0;
  }
  return 1;
}

static int scg_stmts_define(const NodeTable *nt, int body, const char *cname, int depth, ANameHash *out);
/* (or a path written elsewhere, `B::X = 1`: scg_note_path_writes) */
static int scg_body_defines(const NodeTable *nt, int cls, const char *cname) {
  const char *out = nt_str(nt, cls, "scg_paths"), *at = out ? strstr(out, cname) : NULL;
  for (size_t l = strlen(cname); at; at = strstr(at + 1, cname))
    if ((at == out || at[-1] == ' ') && (at[l] == ' ' || !at[l])) return 1;
  return scg_stmts_define(nt, class_def_body(nt, cls), cname, 0, NULL);
}
static int scg_stmts_define(const NodeTable *nt, int body, const char *cname, int depth, ANameHash *out) {
  if (depth > 8) return 0;
  int n = 0; const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    NodeKind sk = nt_kind(nt, st[k]);
    if (nt_is_cond_kind(sk)) {
      if (scg_stmts_define(nt, nt_ref(nt, st[k], "statements"), cname, depth + 1, out)) return 1;
      int e = nt_ref(nt, st[k], sk == NK_IfNode ? "subsequent" : "else_clause");
      if (e >= 0 && nt_kind(nt, e) == NK_ElseNode && scg_stmts_define(nt, nt_ref(nt, e, "statements"), cname, depth + 1, out)) return 1;
      continue;
    }
    /* (a `begin ... end` of the body: its statements, its else and its ensure run there too) */
    if (sk == NK_BeginNode) {
      if (scg_stmts_define(nt, nt_ref(nt, st[k], "statements"), cname, depth + 1, out)) return 1;
      static const char *const tails[] = { "else_clause", "ensure_clause" };
      for (int t = 0; t < 2; t++) {
        int e = nt_ref(nt, st[k], tails[t]);
        if (e >= 0 && scg_stmts_define(nt, nt_ref(nt, e, "statements"), cname, depth + 1, out)) return 1;
      }
      continue;
    }
    const char *cn = NULL;
    if (sk == NK_ConstantWriteNode || sk == NK_ConstantOrWriteNode) cn = nt_str(nt, st[k], "name");
    else if (class_def_is_class(nt, st[k]) || class_def_is_module(nt, st[k])) {
      cn = class_def_name(nt, st[k]);
    }
    if (!cn) continue;
    if (out) { if (!anh_has(out, cn)) anh_add(out, cn); }
    else if (sp_streq(cn, cname)) return 1;
  }
  return 0;
}

/* Does the body make `cname` a private constant (`private_constant :cname`)?
   Read through a scope, `self::cname`, such a constant raises NameError. */
/* (statements of `stmts` (a StatementsNode), with those of a `begin ... end` among them, which the body runs as its
   own: `begin private_constant :K end`) */
static int scg_stmts_privatize(const NodeTable *nt, int stmts, const char *cname, int depth);
static int scg_body_privatizes(const NodeTable *nt, int cls, const char *cname) {
  return scg_stmts_privatize(nt, class_def_body(nt, cls), cname, 0);
}
static int scg_stmts_privatize(const NodeTable *nt, int body, const char *cname, int depth) {
  int n = 0; const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    NodeKind sk = nt_kind(nt, st[k]);
    if (sk == NK_BeginNode && depth < 8 && scg_stmts_privatize(nt, nt_ref(nt, st[k], "statements"), cname, depth + 1))
      return 1;
    if (nt_kind(nt, st[k]) != NK_CallNode || nt_ref(nt, st[k], "receiver") >= 0) continue;
    const char *cn = nt_str(nt, st[k], "name");
    if (!cn || !sp_streq(cn, "private_constant")) continue;
    int an; const int *av = nt_call_args(nt, st[k], &an);
    for (int a = 0; a < an; a++) {
      const char *v = sym_or_str_literal(nt, av[a]);
      if (v && sp_streq(v, cname)) return 1;
    }
  }
  return 0;
}

/* The name a superclass or an included module is written with: the last
   segment of a qualified one (`Outer::Parent`), as class bodies are matched
   by name here. */
const char *scg_const_name(const NodeTable *nt, int n) {
  if (n < 0) return NULL;
  NodeKind k = nt_kind(nt, n);
  return nt_is_const_ref_kind(k) ? nt_str(nt, n, "name") : NULL;
}

/* The class and module bodies of the program, indexed once: each read of a
   constant through self then costs its ancestors, not the program. */
typedef struct { SpStrIntMap head; int *node, *next; int n, cap; } ScgLists;
static void scg_lists_add(ScgLists *l, const char *key, int node) {
  int old_cap = l->cap;
  SP_VEC_ENSURE(l->node, l->cap, l->n + 1, 64);
  if (l->cap != old_cap) l->next = sp_xrealloc(l->next, sizeof(int) * (size_t)l->cap);
  l->node[l->n] = node;
  l->next[l->n] = sp_strint_get(&l->head, key, -1);
  sp_strint_put_copy(&l->head, key, l->n++, 256);
}
static void scg_lists_free(ScgLists *l) {
  sp_strint_free_owned(&l->head);
  free(l->node);
  free(l->next);
}
typedef struct {
  ScgLists defs;          /* a constant name: the bodies that define it */
  ScgLists opens;         /* a class's or module's last segment: its bodies */
  SpStrIntMap seg_def;    /* "segment name": some body of the segment defines it */
} ScgIndex;
static int scg_pair_get(const SpStrIntMap *m, const char *a, const char *b) {
  char k[640];
  snprintf(k, sizeof k, "%s %s", a, b);
  return sp_strint_get(m, k, 0);
}
static void scg_pair_put(SpStrIntMap *m, const char *a, const char *b, int v) {
  char k[640];
  snprintf(k, sizeof k, "%s %s", a, b);
  sp_strint_put_copy(m, k, v, 256);
}
static int scg_group_def_get(const ScgQual *q, int g, const char *cname) {
  char key[32];
  snprintf(key, sizeof key, "%d", g);
  return scg_pair_get(&q->def, key, cname);
}
static void scg_group_def_put(ScgQual *q, int g, const char *cname, int v) {
  char key[32];
  snprintf(key, sizeof key, "%d", g);
  scg_pair_put(&q->def, key, cname, v);
}
static int scg_group_privatizes(const NodeTable *nt, const ScgQual *q, int g, const char *cname) {
  int priv = 0;
  for (int x = q->head[g]; x >= 0; x = q->next[x]) priv |= scg_body_privatizes(nt, x, cname);
  return priv;
}

/* Where the lookup of `cname` from a class or module named `nm` ends: 1 when
   it or a module it includes defines it, -1 when the nearest definition is
   private and `honor_private` (a scoped read, `self::cname`, raises there),
   0 when none does. A private_constant in any reopening counts, and the
   module included last is searched first, as Ruby's ancestors run. Names
   match by their last segment, so `Ns::X` including `Y` that includes `X`
   reads as a cycle: a name already walked (`seen`) is not walked again. */
typedef struct { const char *nm[64]; int n; } ScgSeen;
static int scg_named_lookup(const NodeTable *nt, const ScgIndex *ix, const char *nm, const char *cname,
                            int honor_private, ScgSeen *seen) {
  for (int q = 0; q < seen->n; q++) if (sp_streq(seen->nm[q], nm)) return 0;
  if (seen->n >= 64) return 0;
  seen->nm[seen->n++] = nm;
  int defined = scg_pair_get(&ix->seg_def, nm, cname), priv = 0;
  int first = sp_strint_get(&ix->opens.head, nm, -1);
  if (defined) {
    for (int l = first; honor_private && l >= 0; l = ix->opens.next[l])
      priv |= scg_body_privatizes(nt, ix->opens.node[l], cname);
    return priv ? -1 : 1;
  }
  /* (the lists run from the first body on: the one included last is searched first) */
  int rev_s[64], count = 0;
  int *rev = dc_collect_reverse(first, ix->opens.next, rev_s, 64, &count);
  int res = 0;
  for (int i = 0; i < count && !res; i++) {
    int m = ix->opens.node[rev[i]];
    int body = class_def_body(nt, m);
    int n = 0; const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int k = n - 1; k >= 0 && !res; k--) {
      if (nt_kind(nt, st[k]) != NK_CallNode || nt_ref(nt, st[k], "receiver") >= 0) continue;
      const char *cn = nt_str(nt, st[k], "name");
      if (!cn || !sp_streq(cn, "include")) continue;
      int an; const int *av = nt_call_args(nt, st[k], &an);
      for (int a = 0; a < an && !res; a++) {
        const char *in = scg_const_name(nt, av[a]);
        if (!in || sp_streq(in, nm)) continue;
        res = scg_named_lookup(nt, ix, in, cname, honor_private, seen);
      }
    }
  }
  if (rev != rev_s) free(rev);
  return res;
}

/* Does any class or module body make `cname` a private constant? */
static int scg_any_privatizes(const NodeTable *nt, const char *cname, int n0) {
  for (int m = 0; m < n0; m++) {
    if (class_def_opens_cref(nt, m) && scg_body_privatizes(nt, m, cname)) return 1;
  }
  return 0;
}

/* The same from class `cls` up its superclasses: 1 when the nearest
   definition is one the lookup reads, -1 when it is private to a scoped
   read, 0 when no ancestor defines the name. */
static int scg_ancestor_lookup(const NodeTable *nt, const ScgIndex *ix, int cls, const char *cname, int honor_private) {
  const char *nm = scg_const_name(nt, nt_ref(nt, cls, "constant_path"));
  ScgSeen seen = {{0}, 0};
  for (int depth = 0; nm && depth < 32; depth++) {
    int r = scg_named_lookup(nt, ix, nm, cname, honor_private, &seen);
    if (r) return r;
    const char *sup = NULL;
    for (int l = sp_strint_get(&ix->opens.head, nm, -1); l >= 0 && !sup; l = ix->opens.next[l])
      if (class_def_is_class(nt, ix->opens.node[l])) sup = scg_const_name(nt, class_def_super(nt, ix->opens.node[l]));
    nm = sup;
  }
  return 0;
}

/* The program's classes and modules by qualified name (`A::Shared`), for
   what a class that includes a module reaches: an include argument or a
   superclass resolves lexically, as Ruby resolves it, so `include
   B::Shared` is not `A::Shared`. Each name is a group of the nodes that
   open it. */

void scg_qual_build(const NodeTable *nt, const int *parent, int n0, ScgQual *q) {
  memset(q, 0, sizeof *q);
  size_t n = (size_t)(n0 > 0 ? n0 : 1);
  char **qsup_unused = NULL;
  q->qn = inh_qualified_names(nt, parent, n0, &qsup_unused);
  if (qsup_unused) { for (int k = 0; k < n0; k++) free(qsup_unused[k]); free(qsup_unused); }
  q->grp = sp_xmalloc(sizeof(int) * n);
  q->next = sp_xmalloc(sizeof(int) * n);
  q->head = sp_xmalloc(sizeof(int) * n);
  if (!q->qn) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  for (int x = n0 - 1; x >= 0; x--) {
    q->grp[x] = q->next[x] = -1;
    if (!class_def_opens_cref(nt, x)) continue;
    if (!q->qn[x]) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    int g = anh_find(&q->names, q->qn[x]);
    if (g < 0) { g = q->names.n; anh_add(&q->names, q->qn[x]); q->head[g] = -1; }
    q->next[x] = q->head[g];
    q->head[g] = x;
    q->grp[x] = g;
  }
}

void scg_qual_free(ScgQual *q, int n0) {
  if (q->qn) for (int k = 0; k < n0; k++) free(q->qn[k]);
  free(q->qn); free(q->grp); free(q->next); free(q->head);
  sp_strint_free_owned(&q->def);
  free(q->has_inc);
  free(q->last_inc);
  anh_free(&q->names);
}

/* The group constant path `path`, written in `scope` (a class or module
   node, or -1 for the top level), names: from the innermost namespace out,
   then from the top level; -1 for none of the program's. */
int scg_qual_resolve(const NodeTable *nt, const int *parent, const ScgQual *q, int scope, int path) {
  char w[512];
  int rooted = 0;
  if (!nt_const_path_text(nt, path, w, sizeof w, NT_CP_WRITE | NT_CP_TARGET, &rooted)) return -1;
  SP_NAME(t);
  for (int a = rooted ? -1 : scope; a >= 0; a = inh_scope_of(nt, parent, a)) {
    if (!q->qn[a]) continue;
    int g = anh_find(&q->names, sp_namef(&t, "%s::%s", q->qn[a], w));
    if (g >= 0) return g;
  }
  return anh_find(&q->names, w);
}

/* (no receiver, or `self`: a body's own mixin) */
static int scg_own_mix(const NodeTable *nt, int call) {
  int rv = nt_ref(nt, call, "receiver");
  return rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
}

/* The include (and, with `prepends`, prepend) arguments of node `x`'s body,
   as they are searched (a later call first, the modules of one call as
   written), each resolved in x: the group of the i-th in out[i]. */
int scg_qual_includes(const NodeTable *nt, const int *parent, const ScgQual *q, int x, int prepends,
                      int *out, int cap) {
  int body = class_def_body(nt, x), bn = 0, n = 0;
  const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int k = bn - 1; k >= 0; k--) {
    const char *nm = nt_kind(nt, bs[k]) == NK_CallNode && scg_own_mix(nt, bs[k]) ? nt_str(nt, bs[k], "name") : NULL;
    if (!nm || (!sp_streq(nm, "include") && !(prepends && sp_streq(nm, "prepend")))) continue;
    int an; const int *av = nt_call_args(nt, bs[k], &an);
    for (int a = 0; a < an && n < cap; a++) out[n++] = scg_qual_resolve(nt, parent, q, x, av[q->as_written ? a : an - 1 - a]);
  }
  return n;
}

/* The group of the superclass of group `g`, or -1. */
int scg_qual_super(const NodeTable *nt, const int *parent, const ScgQual *q, int g) {
  for (int x = q->head[g]; x >= 0; x = q->next[x]) {
    int sc = class_def_super(nt, x);
    if (sc >= 0) return scg_qual_resolve(nt, parent, q, inh_scope_of(nt, parent, x), sc);
  }
  return -1;
}

/* Where the lookup of `cname` from group `g` ends, as scg_named_lookup
   answers but by qualified name: 1 when g or an ancestor defines it (the
   group that does in *def), -1 when that definition is private and
   `honor_private`, 0 when none does. The modules included last are searched
   first, from the last reopening back, then the superclass. `seen` marks
   the groups walked. */
static int scg_qual_lookup(const NodeTable *nt, const int *parent, const ScgQual *q, int g, const char *cname,
                           int honor_private, char *seen, int *def) {
  if (g < 0 || seen[g] == 1) return 0;
  int past = seen[g] == 2;   /* (its own definition is passed over: scg_holders) */
  seen[g] = 1;
  if (!past && scg_group_def_get(q, g, cname)) {
    int priv = honor_private ? scg_group_privatizes(nt, q, g, cname) : 0;
    *def = g;
    return priv ? -1 : 1;
  }
  if (q->has_inc[g]) {
    int rev_s[64], nodes = 0;
    int *rev = dc_collect_reverse(q->head[g], q->next, rev_s, 64, &nodes);
    int res = 0;
    for (int i = 0; i < nodes && !res; i++) {
      int inc[64];
      int n = scg_qual_includes(nt, parent, q, rev[i], 0, inc, 64);
      for (int k = 0; k < n && !res; k++)
        res = scg_qual_lookup(nt, parent, q, inc[k], cname, honor_private, seen, def);
    }
    if (rev != rev_s) free(rev);
    if (res) return res;
  }
  return scg_qual_lookup(nt, parent, q, scg_qual_super(nt, parent, q, g), cname, honor_private, seen, def);
}

/* The qualified name of the class or module whose private `cname` the
   lookup from group `g` ends at, or NULL. */
static const char *scg_private_holder(const NodeTable *nt, const int *parent, const ScgQual *q, int g,
                                      const char *cname, char *seen) {
  if (g < 0) return NULL;
  int dg = -1;
  memset(seen, 0, (size_t)q->names.n);
  if (scg_qual_lookup(nt, parent, q, g, cname, 1, seen, &dg) >= 0 || dg < 0) return NULL;
  return q->qn[q->head[dg]];
}

/* Is group `og` among the ancestors of group `g` (g itself, a module it
   includes or prepends at any depth, a superclass)? */
static int scg_qual_reaches(const NodeTable *nt, const int *parent, const ScgQual *q, int g, int og, char *seen) {
  if (g < 0 || seen[g]) return 0;
  if (g == og) return 1;
  seen[g] = 1;
  for (int x = q->head[g]; x >= 0; x = q->next[x]) {
    int inc[64];
    int n = scg_qual_includes(nt, parent, q, x, 1, inc, 64);
    for (int k = 0; k < n; k++)
      if (scg_qual_reaches(nt, parent, q, inc[k], og, seen)) return 1;
  }
  return scg_qual_reaches(nt, parent, q, scg_qual_super(nt, parent, q, g), og, seen);
}

/* Does a const_set of the program name `cname` by a literal? */
static int scg_const_set_names(Compiler *c, const char *cname) {
  const NodeTable *nt = c->nt;
  for (int id = an_calls_named_first(c, "const_set"); id >= 0; id = an_calls_named_next(id)) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    const char *n = an >= 1 ? sym_or_str_literal(nt, av[0]) : NULL;
    if (n && sp_streq(n, cname)) return 1;
  }
  return 0;
}
/* Is a `def self.const_missing`, or a `def const_missing` in a `class << self`, written on group `g` or a superclass? */
static int scg_calls_const_missing(const NodeTable *nt, const int *parent, const ScgQual *q, int g) {
  for (int i = 0; g >= 0 && i < 64; i++, g = scg_qual_super(nt, parent, q, g))
    for (int x = q->head[g]; x >= 0; x = q->next[x]) {
      int body = class_def_body(nt, x), n = 0;
      const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
      for (int k = 0; k < n; k++) {
        if (nt_kind(nt, st[k]) == NK_SingletonClassNode && nt_kind(nt, nt_ref(nt, st[k], "expression")) == NK_SelfNode) {
          int sn = 0, sb = nt_ref(nt, st[k], "body");
          const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn) : NULL;
          for (int j = 0; j < sn; j++) {
            int d = fwd_body_def(nt, ss[j]);
            if (d >= 0 && nt_ref(nt, d, "receiver") < 0 && nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), "const_missing")) return 1;
          }
          continue;
        }
        if (nt_kind(nt, st[k]) != NK_DefNode || !nt_str(nt, st[k], "name") ||
            !sp_streq(nt_str(nt, st[k], "name"), "const_missing")) continue;
        int r = nt_ref(nt, st[k], "receiver");
        if (r >= 0 && nt_kind(nt, r) == NK_SelfNode) return 1;
      }
    }
  return 0;
}
/* The class or module body, or the program, that node id is a statement of;
   -1 for any other place: a block, a def, a condition */
static int scg_statement_of(const NodeTable *nt, const int *parent, int id) {
  int p = parent[id];
  if (p < 0 || nt_kind(nt, p) != NK_StatementsNode) return -1;
  p = parent[p];
  if (p < 0) return -1;
  NodeKind k = nt_kind(nt, p);
  return k == NK_ProgramNode || k == NK_ClassNode || k == NK_ModuleNode ? p : -1;
}
/* The constant names whose classes' own constants the lookups above may not
   read in full, so a miss of theirs is not one for const_missing to take.
   A name is listed where each binding is a plain write or a class or module
   statement of a body or of the program, a module holding it is named nowhere
   else (no include, prepend or alias of it), and a class holding it has no
   alias. 0 when no name is listed: no const_missing, or a const_set, an
   autoload, an eval of a String or a computed include anywhere. Read once for the program. */
static int scg_unlisted_names(const NodeTable *nt, const int *parent, int n0, SpStrSet *bad) {
  SpStrSet named = {0}, aliased = {0};
  int hooked = 0, all = 0;
  for (int id = 0; id < n0 && !all; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *ty = nt_type(nt, id), *nm = nt_str(nt, id, "name");
    if (k == NK_DefNode) hooked |= nm && sp_streq(nm, "const_missing");
    else if (k == NK_CallNode && nm) {
      int an = 0;
      const int *av = nt_call_args(nt, id, &an);
      /* (nor after an eval of a String, whose writes are read later) */
      int evals = sp_streq(nm, "eval") || sp_streq(nm, "class_eval") || sp_streq(nm, "module_eval") ||
                  sp_streq(nm, "instance_eval");
      all = sp_streq(nm, "const_set") || sp_streq(nm, "autoload") || (evals && an);
      if (sp_streq(nm, "include") || sp_streq(nm, "prepend"))
        for (int i = 0; i < an; i++)
          all |= nt_kind(nt, av[i]) != NK_ConstantReadNode && nt_kind(nt, av[i]) != NK_ConstantPathNode;
      if (is_send_family(nm) && an) {
        const char *lit = sym_or_str_literal(nt, av[0]);
        all |= lit && (sp_streq(lit, "include") || sp_streq(lit, "prepend") || sp_streq(lit, "const_set") ||
                       strstr(lit, "eval"));
      }
    }
    else if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      int p = parent[id];
      if (p >= 0 && (nt_kind(nt, p) == NK_ClassNode || nt_kind(nt, p) == NK_ModuleNode) &&
          nt_ref(nt, p, "constant_path") == id) continue;
      sp_strset_add_ref(&named, scg_const_name(nt, id), 64);
    }
    else if (ty && strncmp(ty, "Constant", 8) == 0 && strstr(ty, "WriteNode")) {
      int v = nt_ref(nt, id, "value");
      if (v >= 0) sp_strset_add_ref(&aliased, scg_const_name(nt, v), 64);
    }
  }
  int listed = hooked && !all;
  for (int id = 0; listed && id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *ty = nt_type(nt, id), *nm = nt_str(nt, id, "name");
    int body = -1;
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, id, "constant_path");
      nm = scg_const_name(nt, cp);
      if (nm && nt_kind(nt, cp) == NK_ConstantReadNode) body = scg_statement_of(nt, parent, id);
    }
    else if (!ty || strncmp(ty, "Constant", 8) != 0 || k == NK_ConstantReadNode || k == NK_ConstantPathNode) continue;
    else if (strncmp(ty, "ConstantPath", 12) == 0) {   /* (a write by path: never listed) */
      int tgt = nt_ref(nt, id, "target");
      if (tgt >= 0) nm = nt_str(nt, tgt, "name");
    }
    /* (the lookups read `X =` and `X ||=`; a target of a multiple assignment,
       a `for` or a rescue, and `&&=` or `+=`, are not listed) */
    else if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode) body = scg_statement_of(nt, parent, id);
    if (!nm) continue;
    if (body >= 0 && nt_kind(nt, body) != NK_ProgramNode) {
      const char *hn = scg_const_name(nt, nt_ref(nt, body, "constant_path"));
      if (!hn || sp_streq(hn, "Kernel") ||
          sp_strset_has(nt_kind(nt, body) == NK_ModuleNode ? &named : &aliased, hn)) body = -1;
    }
    if (body < 0) sp_strset_add_ref(bad, nm, 64);
  }
  sp_strset_free_refs(&named);
  sp_strset_free_refs(&aliased);
  return listed;
}

/* What the program says of names, gathered once, ahead of the first rewrite */
typedef struct {
  int built;
  ANameHash hidden;            /* made private by `private_constant` in some body */
  ANameHash touched;           /* a constant name the run may set or take away */
  ANameHash self_read;         /* read as `self::NAME` or `self.class::NAME` */
  int any_touched;             /* any name may be: a computed one, or a const_missing */
  int *prep, nprep, cprep;     /* the prepend calls that name a module */
  int *own, nown, cown;        /* the program's defs of const_get */
  int sym_prepend, sym_const_get;
  ScgIndex ix;
  SpStrIntMap top_written;     /* a constant name: its last write outside a class or module */
  char *included;              /* per group: some body includes it */
  int mixes_unseen;            /* an include or prepend whose target or module the bodies don't name */
  signed char *mixed;          /* per group: 1 when one from outside the bodies reaches it, -1 before asked */
} ScgFacts;

static void scg_note_private(const NodeTable *nt, int body, ANameHash *h, int depth) {
  int n = 0; const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  for (int k = 0; k < n; k++) {
    if (nt_kind(nt, st[k]) == NK_BeginNode && depth < 8) scg_note_private(nt, nt_ref(nt, st[k], "statements"), h, depth + 1);
    if (nt_kind(nt, st[k]) != NK_CallNode || nt_ref(nt, st[k], "receiver") >= 0) continue;
    const char *cn = nt_str(nt, st[k], "name");
    if (!cn || !sp_streq(cn, "private_constant")) continue;
    int an; const int *av = nt_call_args(nt, st[k], &an);
    for (int a = 0; a < an; a++) {
      const char *v = sym_or_str_literal(nt, av[a]);
      if (v && !anh_has(h, v)) anh_add(h, v);
    }
  }
}

/* The bodies, from the last one so each list runs from the first */
static void scg_index_build(const NodeTable *nt, const int *parent, int n0, ScgQual *q, ScgFacts *f) {
  size_t ng = (size_t)(q->names.n > 0 ? q->names.n : 1);
  q->has_inc = sp_xcalloc(ng, 1);
  q->last_inc = sp_xmalloc(sizeof(int) * ng);
  f->included = sp_xcalloc(ng, 1);
  for (size_t g = 0; g < ng; g++) q->last_inc[g] = -2;
  for (int m = n0 - 1; m >= 0; m--) {
    if (!class_def_opens_cref(nt, m)) continue;
    int g = q->grp[m];
    const char *seg = scg_const_name(nt, nt_ref(nt, m, "constant_path"));
    if (seg) scg_lists_add(&f->ix.opens, seg, m);
    ANameHash names = {0};
    scg_stmts_define(nt, class_def_body(nt, m), NULL, 0, &names);
    for (int i = 0; i < names.n; i++) {
      scg_lists_add(&f->ix.defs, names.key[i], m);
      if (seg) scg_pair_put(&f->ix.seg_def, seg, names.key[i], 1);
      /* (the value: the last body that does, plus one) */
      if (!scg_group_def_get(q, g, names.key[i])) scg_group_def_put(q, g, names.key[i], m + 1);
    }
    anh_free(&names);
    int inc[64];
    int n = scg_qual_includes(nt, parent, q, m, 1, inc, 64);
    if (n) q->has_inc[g] = 1;
    for (int k = 0; k < n; k++)
      if (inc[k] >= 0) f->included[inc[k]] = 1;
  }
}

/* The last include or prepend among the ancestors of group `g` */
static int scg_last_include(const NodeTable *nt, const int *parent, ScgQual *q, int g) {
  if (g < 0) return -1;
  if (q->last_inc[g] != -2) return q->last_inc[g];
  q->last_inc[g] = -1;   /* (a cycle ends here) */
  int last = -1;
  for (int x = q->head[g]; x >= 0; x = q->next[x]) {
    int body = class_def_body(nt, x), bn = 0;
    const int *bs = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int k = 0; k < bn; k++) {
      const char *nm = nt_kind(nt, bs[k]) == NK_CallNode && scg_own_mix(nt, bs[k]) ? nt_str(nt, bs[k], "name") : NULL;
      if (nm && (sp_streq(nm, "include") || sp_streq(nm, "prepend")) && bs[k] > last) last = bs[k];
    }
    int inc[64];
    int n = scg_qual_includes(nt, parent, q, x, 1, inc, 64);
    for (int k = 0; k < n; k++) {
      int up = scg_last_include(nt, parent, q, inc[k]);
      if (up > last) last = up;
    }
  }
  int up = scg_last_include(nt, parent, q, scg_qual_super(nt, parent, q, g));
  if (up > last) last = up;
  q->last_inc[g] = last;
  return last;
}

/* Does node `at` come after the body of `owner`? Nodes are numbered in the
   order they are written, a body's own right after it. */
static int scg_comes_after(const int *parent, int owner, int at) {
  if (at <= owner) return 0;
  for (int p = at; p >= 0; p = parent[p])
    if (p == owner) return 0;
  return 1;
}

/* Does a later body of group `g` or an ancestor of it define `cname`? */
static int scg_defined_later(const NodeTable *nt, const int *parent, const ScgQual *q, int g, const char *cname,
                             int owner, char *seen) {
  if (g < 0 || seen[g]) return 0;
  seen[g] = 1;
  int last = scg_group_def_get(q, g, cname);
  if (last && scg_comes_after(parent, owner, last - 1)) return 1;
  for (int x = q->head[g]; q->has_inc[g] && x >= 0; x = q->next[x]) {
    int inc[64];
    int n = scg_qual_includes(nt, parent, q, x, 1, inc, 64);
    for (int k = 0; k < n; k++)
      if (scg_defined_later(nt, parent, q, inc[k], cname, owner, seen)) return 1;
  }
  return scg_defined_later(nt, parent, q, scg_qual_super(nt, parent, q, g), cname, owner, seen);
}

/* A constant written only as the run finds it: by `||=` or `&&=`, or under a condition, in a class or
   module body */
static void scg_note_unsure_write(const NodeTable *nt, const int *parent, ScgFacts *f, int id) {
  const char *w = nt_str(nt, id, "name");
  if (!w) return;
  NodeKind k = nt_kind(nt, id);
  int unsure = k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode;
  int p = parent[id];
  for (; p >= 0 && !class_def_opens_cref(nt, p); p = parent[p]) {
    NodeKind pk = nt_kind(nt, p);
    unsure |= pk != NK_StatementsNode;
  }
  if (p >= 0 && unsure && !anh_has(&f->touched, w)) anh_add(&f->touched, w);
}

/* An include or prepend that is not a plain statement of a class or module body: mark the group it names,
   or note that it could be any. One at the top level of the file mixes into Object, which const_get
   reaches only for a name the top level defines. */
static void scg_note_mix(const NodeTable *nt, const int *parent, const ScgQual *q, ScgFacts *f, int id) {
  int via = 0;
  const char *nm = nt_str(nt, id, "name");
  const char *sent = call_sent_name(nt, id, &via);
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (!sent) {
    /* (a computed name sent a module could be either) */
    if (nm && (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send")))
      for (int a = 1; a < an; a++) f->mixes_unseen |= nt_is_const_ref_kind(nt_kind(nt, av[a]));
    return;
  }
  if (nm && (sp_streq(nm, "method") || sp_streq(nm, "public_method"))) {
    const char *v = an > via ? sym_or_str_literal(nt, av[via]) : NULL;
    if (v && (sp_streq(v, "include") || sp_streq(v, "prepend"))) f->mixes_unseen = 1;
    return;
  }
  if (!sp_streq(sent, "include") && !sp_streq(sent, "prepend")) return;
  int modules = an > via;
  for (int a = via; a < an; a++) modules &= nt_is_const_ref_kind(nt_kind(nt, av[a]));
  int rv = nt_ref(nt, id, "receiver");
  int plain = via == 0 && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode);
  int p = parent[id];
  if (p >= 0 && nt_kind(nt, p) == NK_StatementsNode) p = parent[p];
  if (plain && p >= 0 && class_def_opens_cref(nt, p)) { f->mixes_unseen |= !modules; return; }
  if (plain && rv < 0) {
    int a = parent[id];
    while (a >= 0 && !class_def_opens_frame(nt, a) && nt_kind(nt, a) != NK_DefNode && !nt_is_block_kind(nt_kind(nt, a)))
      a = parent[a];
    if (a < 0) return;
  }
  if (sp_streq(sent, "include") && rv >= 0 && !nt_is_const_ref_kind(nt_kind(nt, rv))) {
    /* (`ary.include?` is another name; a value's `include` is a module's mixin) */
    f->mixes_unseen = 1;
    return;
  }
  int tg = rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv)) ? scg_qual_resolve(nt, parent, q, inh_scope_of(nt, parent, id), rv) : -1;
  if (tg < 0 || !modules) f->mixes_unseen = 1;
  else f->mixed[tg] = 1;
}

/* Does a mixin from outside the bodies reach group `g` or an ancestor? */
static int scg_mixed_outside(const NodeTable *nt, const int *parent, const ScgQual *q, ScgFacts *f, int g, char *seen) {
  if (g < 0 || seen[g]) return 0;
  seen[g] = 1;
  if (f->mixed[g] > 0) return 1;
  for (int x = q->head[g]; q->has_inc[g] && x >= 0; x = q->next[x]) {
    int inc[64];
    int n = scg_qual_includes(nt, parent, q, x, 1, inc, 64);
    for (int k = 0; k < n; k++)
      if (scg_mixed_outside(nt, parent, q, f, inc[k], seen)) return 1;
  }
  return scg_mixed_outside(nt, parent, q, f, scg_qual_super(nt, parent, q, g), seen);
}

/* The constants a path writes from outside a body (`B::X = 1`): the class or module's own like the ones its bodies
   define, noted on one of its bodies. When the write runs is not known, so each stays a name the run may set
   (ScgFacts.touched). */
static void scg_note_path_writes(NodeTable *nt, const int *parent, int n0, ScgQual *q, ScgFacts *f) {
  int ng = q->names.n;
  char **buf = NULL;
  size_t *len = NULL, *cap = NULL;
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, id) {
    if (id >= n0) break;
    int t = nt_ref(nt, id, "target"), par = t >= 0 ? nt_ref(nt, t, "parent") : -1;
    const char *x = par >= 0 ? nt_str(nt, t, "name") : NULL;
    if (!x || !nt_is_const_ref_kind(nt_kind(nt, par))) continue;
    int g = scg_qual_resolve(nt, parent, q, inh_scope_of(nt, parent, id), par);
    if (g < 0) continue;
    if (scg_group_def_get(q, g, x)) continue;
    int m = q->head[g];
    if (!buf) {
      size_t sz = (size_t)(ng > 0 ? ng : 1);
      buf = sp_xcalloc(sz, sizeof(*buf));
      len = sp_xcalloc(sz, sizeof(*len));
      cap = sp_xcalloc(sz, sizeof(*cap));
    }
    if (!buf[g]) {
      const char *was = nt_str(nt, m, "scg_paths");
      if (was && *was) {
        size_t wl = strlen(was);
        cap[g] = wl + 64;
        buf[g] = sp_xmalloc(cap[g]);
        memcpy(buf[g], was, wl + 1);
        len[g] = wl;
      }
    }
    size_t xl = strlen(x), need = len[g] + (len[g] ? 1 : 0) + xl + 1;
    if (need > cap[g]) {
      size_t ncap = cap[g] ? cap[g] * 2 : 64;
      while (ncap < need) ncap *= 2;
      buf[g] = sp_xrealloc(buf[g], ncap);
      cap[g] = ncap;
    }
    if (len[g]) buf[g][len[g]++] = ' ';
    memcpy(buf[g] + len[g], x, xl + 1);
    len[g] += xl;
    const char *seg = scg_const_name(nt, nt_ref(nt, m, "constant_path"));
    scg_lists_add(&f->ix.defs, x, m);
    if (seg) scg_pair_put(&f->ix.seg_def, seg, x, 1);
    scg_group_def_put(q, g, x, m + 1);
  }
  if (buf) {
    for (int g = 0; g < ng; g++) {
      if (!buf[g]) continue;
      nt_node_set_str(nt, q->head[g], "scg_paths", buf[g]);
      free(buf[g]);
    }
    free(buf); free(len); free(cap);
  }
}

static void scg_facts_build(NodeTable *nt, const int *parent, int n0, ScgQual *q, ScgFacts *f) {
  f->built = 1;
  scg_index_build(nt, parent, n0, q, f);
  scg_note_path_writes(nt, parent, n0, q, f);
  f->mixed = sp_xcalloc((size_t)(q->names.n > 0 ? q->names.n : 1), 1);
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (scg_is_const_write_kind(k)) {
      int p = parent[id];
      while (p >= 0 && !class_def_opens_cref(nt, p)) p = parent[p];
      const char *w = p < 0 ? nt_str(nt, id, "name") : NULL;
      if (w) sp_strint_put_copy(&f->top_written, w, id, 256);
      else scg_note_unsure_write(nt, parent, f, id);
    }
    const char *nm = nt_str(nt, id, k == NK_SymbolNode ? "value" : "name");
    if (class_def_opens_cref(nt, id)) scg_note_private(nt, class_def_body(nt, id), &f->hidden, 0);
    if (k == NK_SymbolNode) {
      if (nm && sp_streq(nm, "prepend")) f->sym_prepend = 1;
      else if (nm && sp_streq(nm, "const_get")) f->sym_const_get = 1;
    }
    else if (k == NK_DefNode) {
      if (nm && sp_streq(nm, "const_missing")) f->any_touched = 1;
      else if (nm && sp_streq(nm, "const_get")) {
        SP_VEC_ENSURE(f->own, f->cown, f->nown + 1, 4);
        f->own[f->nown++] = id;
      }
    }
    else if (k == NK_AliasMethodNode) {
      const char *to = nt_str(nt, nt_ref(nt, id, "new_name"), "value");
      if (to && sp_streq(to, "const_missing")) f->any_touched = 1;
    }
    else if (k == NK_ConstantPathWriteNode) {
      int target = nt_ref(nt, id, "target");
      const char *w = target >= 0 ? nt_str(nt, target, "name") : NULL;
      if (w && !anh_has(&f->touched, w)) anh_add(&f->touched, w);
    }
    else if (k == NK_ConstantPathNode) {
      int p = nt_ref(nt, id, "parent");
      if (nm && p >= 0 && (nt_kind(nt, p) == NK_SelfNode ||
                           (nt_kind(nt, p) == NK_CallNode && nt_name_is(nt, p, SYM_CLASS))) &&
          !anh_has(&f->self_read, nm)) anh_add(&f->self_read, nm);
    }
    if (k != NK_CallNode) continue;
    scg_note_mix(nt, parent, q, f, id);
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    if (nm && sp_streq(nm, "prepend")) {
      int mod = 0;
      for (int a = 0; a < an; a++) mod |= nt_is_const_ref_kind(nt_kind(nt, av[a])) || nt_kind(nt, av[a]) == NK_SplatNode;
      if (mod) {
        SP_VEC_ENSURE(f->prep, f->cprep, f->nprep + 1, 4);
        f->prep[f->nprep++] = id;
      }
    }
    int via = 0;
    const char *sent = call_sent_name(nt, id, &via);
    if (!sent) continue;
    if (sp_streq(sent, "const_set") || sp_streq(sent, "remove_const")) {
      const char *v = an > via ? sym_or_str_literal(nt, av[via]) : NULL;
      if (!v) f->any_touched = 1;
      else if (!anh_has(&f->touched, v)) anh_add(&f->touched, v);
    }
    else if (sp_streq(sent, "define_method") || sp_streq(sent, "define_singleton_method") ||
             sp_streq(sent, "method") || sp_streq(sent, "public_method")) {
      const char *v = an > via ? sym_or_str_literal(nt, av[via]) : NULL;
      if (v && (sp_streq(v, "const_missing") || sp_streq(v, "const_set") || sp_streq(v, "remove_const")))
        f->any_touched = 1;
    }
  }
}

static void scg_facts_free(ScgFacts *f) {
  anh_free(&f->hidden);
  anh_free(&f->touched);
  anh_free(&f->self_read);
  free(f->prep);
  free(f->own);
  scg_lists_free(&f->ix.defs);
  scg_lists_free(&f->ix.opens);
  sp_strint_free_owned(&f->ix.seg_def);
  sp_strint_free_owned(&f->top_written);
  free(f->included);
  free(f->mixed);
}

/* May a module be prepended into group `g` or an ancestor of it?
   scg_qual_lookup does not search one. A target it cannot name counts. */
static int scg_prepended(const NodeTable *nt, const int *parent, const ScgQual *q, const ScgFacts *f, int g, char *seen) {
  if (f->sym_prepend) return 1;
  for (int i = 0; i < f->nprep; i++) {
    int id = f->prep[i];
    int p = parent[id];
    while (p >= 0 && !class_def_opens_frame(nt, p) && nt_kind(nt, p) != NK_DefNode &&
           nt_kind(nt, p) != NK_SingletonClassNode) p = parent[p];
    if (p < 0 || !class_def_opens_frame(nt, p)) return 1;
    int rv = nt_ref(nt, id, "receiver");
    int tg = rv < 0 || nt_kind(nt, rv) == NK_SelfNode ? q->grp[p]
             : nt_is_const_ref_kind(nt_kind(nt, rv)) ? scg_qual_resolve(nt, parent, q, p, rv) : -1;
    if (tg < 0) return 1;
    const char *tn = q->qn[q->head[tg]];
    if (!tn || sp_streq(tn, "Object") || sp_streq(tn, "Kernel")) return 1;
    memset(seen, 0, (size_t)q->names.n);
    if (scg_qual_reaches(nt, parent, q, g, tg, seen)) return 1;
  }
  return 0;
}

/* Is group `g` a class written with `class`, with a superclass the program
   writes the same way, and so on up to a class that names none? A class the
   run makes, a Struct's, a builtin's or one below BasicObject is not. */
static int scg_written_class(const NodeTable *nt, const int *parent, const ScgQual *q, int g) {
  for (int depth = 0; g >= 0 && depth < 64; depth++) {
    int next = -1, has_super = 0;
    for (int x = q->head[g]; x >= 0; x = q->next[x]) {
      if (nt_kind(nt, x) != NK_ClassNode) return 0;
      int sc = class_def_super(nt, x);
      if (sc < 0) continue;
      char w[512];
      int rooted = 0;
      if (!nt_const_path_text(nt, sc, w, sizeof w, NT_CP_WRITE | NT_CP_TARGET, &rooted) || sp_streq(w, "BasicObject")) return 0;
      next = scg_qual_resolve(nt, parent, q, inh_scope_of(nt, parent, x), sc);
      if (next < 0) return 0;
      has_super = 1;
    }
    if (!has_super) return depth > 0;
    g = next;
  }
  return 0;
}

/* May `const_get` on a class of group `g` be a method of the program's? With
   `any`, one defined anywhere counts; else a `def self.const_get` counts
   only where g inherits it. */
static int scg_own_const_get(const NodeTable *nt, const int *parent, const ScgQual *q, const ScgFacts *f, int g, int any,
                             char *seen) {
  if (f->sym_const_get) return 1;
  for (int i = 0; i < f->nown; i++) {
    int id = f->own[i];
    int rv = nt_ref(nt, id, "receiver"), p = parent[id];
    while (p >= 0 && !class_def_opens_frame(nt, p)) p = parent[p];
    if (any || rv < 0 || nt_kind(nt, rv) != NK_SelfNode || p < 0 || q->grp[p] < 0) return 1;
    memset(seen, 0, (size_t)q->names.n);
    if (scg_qual_reaches(nt, parent, q, g, q->grp[p], seen)) return 1;
  }
  return 0;
}
/* The holders of cname the lookup from group g meets one after another, their full paths in out, separated by a
   space (a definition may not have run, and the lookup then goes on to the next); how many, 0 where one has no path.
   A private one ends them. */
static int scg_holders(const NodeTable *nt, const int *parent, const ScgQual *q, int g, const char *cname, char *seen,
                       char *out, size_t cap) {
  int hold[16], n = 0;
  size_t len = 0;
  out[0] = 0;
  while (n < 16) {
    int dg = -1;
    memset(seen, 0, (size_t)q->names.n);
    for (int i = 0; i < n; i++) seen[hold[i]] = 2;
    if (scg_qual_lookup(nt, parent, q, g, cname, 1, seen, &dg) <= 0) break;
    const char *qn = q->qn[q->head[dg]];
    if (!qn || len + strlen(qn) + 2 > cap) return 0;
    len += (size_t)snprintf(out + len, cap - len, "%s%s", n ? " " : "", qn);
    hold[n++] = dg;
  }
  return n;
}
/* Does a statement of class or module body m itself define cname, m standing in class and module bodies alone (so the
   definition runs once m's body does)? */
static int scg_body_defines_plainly(const NodeTable *nt, const int *parent, int m, const char *cname) {
  for (int p = parent[m]; p >= 0; p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k != NK_StatementsNode && k != NK_ProgramNode && k != NK_ClassNode && k != NK_ModuleNode) return 0;
  }
  int bn = 0, body = class_def_body(nt, m);
  const int *bs = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    NodeKind k = nt_kind(nt, bs[i]);
    const char *w = k == NK_ConstantWriteNode ? nt_str(nt, bs[i], "name") :
                    k == NK_ClassNode || k == NK_ModuleNode ? scg_const_name(nt, nt_ref(nt, bs[i], "constant_path")) : NULL;
    if (w && sp_streq(w, cname)) return 1;
  }
  return 0;
}
/* The path a getter of m's reads cname by where its definition may not run and no other holder follows: the bare read
   would go on to the scopes around m, and to the top level. NULL for the bare read. */
static const char *scg_unsure_path(const NodeTable *nt, const int *parent, const ScgQual *q, int m, const char *cname,
                                   char *seen, char *buf, size_t cap) {
  if (q->grp[m] < 0) return NULL;
  for (int x = q->head[q->grp[m]]; x >= 0; x = q->next[x]) if (scg_body_defines_plainly(nt, parent, x, cname)) return NULL;
  return scg_holders(nt, parent, q, q->grp[m], cname, seen, buf, cap) == 1 ? buf : NULL;
}
/* ---- `m::X = v` with m a value --------------------------------------------
   Which class's X the write is to is known where it runs. The write was one
   to whatever constant had the name X, so `m::X = 3` with m the class B gave
   C its X, and A one it does not have. It becomes a write of each class and
   module of the program under the test that m is it:

     (__cw_m = m; __cw_v = v
      if !__cw_m.is_a?(Module) then raise TypeError, "#{__cw_m.inspect} is not a class/module"
      elsif defined?(::A) && __cw_m.equal?(::A) then ::A::X = __cw_v
      elsif ...
      else (held aside, vpw_aside) end
      __cw_v)

   so each class has the constant only where its write ran. (A method holds only
   the one of an `||=` or the like, vpw_op_writes: Ruby's syntax has no plain one there.) */
#define VPW_ASIDE "SpinelPathConst"
enum { VPW_ARMS = 1024 };   /* (a class past them is held aside too) */
static int vpw_path(NodeTable *nt, int like, const char *qn) {
  const char *l = NULL;
  for (const char *p = qn; (p = strstr(p, "::")) != NULL; p += 2) l = p;
  if (l) {
    SP_NAME(from);
    return scg_path_node(nt, like, sp_namef(&from, "%.*s", (int)(l - qn), qn), l + 2);
  }
  int k = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_str(nt, k, "name", qn);
  return k;
}
static int vpw_raise(NodeTable *nt, int like, const char *cls, int msg) {
  int cls_node = vpw_path(nt, like, cls);
  int av[2] = { cls_node, msg };
  return dc_call(nt, like, -1, "raise", av, 2);
}
static int vpw_if(NodeTable *nt, int like, int pred, int then_, int els) {
  int f = fwd_new_node_like(nt, like, "IfNode"), e = fwd_new_node_like(nt, like, "ElseNode");
  nt_node_set_ref(nt, f, "predicate", pred);
  nt_node_set_ref(nt, f, "statements", dc_stmts1(nt, like, then_));
  nt_node_set_ref(nt, e, "statements", dc_stmts1(nt, like, els));
  nt_node_set_ref(nt, f, "subsequent", e);
  return f;
}
/* the parent of a write's target, or of a target of a multiple assignment, that is a value: -1 for a constant's path,
   and for self, the class whose body the write stands in */
static int vpw_value_parent(const NodeTable *nt, int target) {
  int par = target >= 0 && (nt_kind(nt, target) == NK_ConstantPathNode || nt_kind(nt, target) == NK_ConstantPathTargetNode)
            ? nt_ref(nt, target, "parent") : -1;
  int root = par;
  while (root >= 0 && nt_kind(nt, root) == NK_ConstantPathNode) root = nt_ref(nt, root, "parent");
  if (root < 0 || nt_kind(nt, root) == NK_ConstantReadNode) return -1;
  if (nt_kind(nt, root) == NK_SelfNode) return -1;
  return par;
}
/* the write of class qn's X where m is it, else tail: v is the value's local; over: X there is a class of the program's, whose reads name it. Object's is the top level's own (`X = v` there with top, `::X = v` in a class body). */
static int vpw_arm(NodeTable *nt, int like, int top, const char *qn, const char *x, const char *m, const char *v, int over, int tail) {
  int mr = dc_lvar_read(nt, like, m, 0);
  int qp = vpw_path(nt, like, qn);
  int is = fwd_new_call(nt, mr, "equal?", qp), ask = is;
  int obj = sp_streq(qn, "Object"), bare = obj && top;
  if (over) {
    SP_NAME(msg);
    int ms = nt_new_frozen_str_like(nt, like,
               sp_namef(&msg, "a write over the class or module %s%s%s through a value is not supported",
                        obj ? "" : qn, obj ? "" : "::", x));
    return vpw_if(nt, like, is, vpw_raise(nt, like, "NotImplementedError", ms), tail);
  }
  int w = fwd_new_node_like(nt, like, bare ? "ConstantWriteNode" : "ConstantPathWriteNode");
  if (!obj) {
    int there = fwd_new_node_like(nt, like, "DefinedNode");
    nt_node_set_ref(nt, there, "value", vpw_path(nt, like, qn));
    ask = fwd_new_node_like(nt, like, "AndNode");
    nt_node_set_ref(nt, ask, "left", there);
    nt_node_set_ref(nt, ask, "right", is);
  }
  if (bare) nt_node_set_str(nt, w, "name", x);
  else nt_node_set_ref(nt, w, "target", obj ? vpw_path(nt, like, x) : scg_path_node(nt, like, qn, x));
  nt_node_set_ref(nt, w, "value", dc_lvar_read(nt, like, v, 0));
  return vpw_if(nt, like, ask, w, tail);
}
/* the names and, in step, the first node that opens each (-1: at none that is asked) */
typedef struct { ANameHash names; int *first; int cap; ANameHash aside; } VpwClasses;
static void vpw_class_add(VpwClasses *l, const char *name, int first) {
  if (anh_has(&l->names, name)) return;
  SP_VEC_ENSURE(l->first, l->cap, l->names.n + 1, 16);
  l->first[l->names.n] = first;
  anh_add(&l->names, sp_xstrdup(name));
}
/* the full names (the caller's to free) of the classes and modules a value may be, each once: the written ones, one a constant holds the
   maker of (`S = Struct.new(:a)`), and Object where the program names it */
static void vpw_classes(const NodeTable *nt, const int *parent, int n0, VpwClasses *out) {
  ScgQual q;
  scg_qual_build(nt, parent, n0, &q);
  for (int g = 0; g < q.names.n; g++) {
    int own = 0;   /* (a class builtins/ defines alone is not the program's to give a constant) */
    for (int d = q.head[g]; d >= 0 && !own; d = q.next[d]) own = !nt_int(nt, d, "node_bi", 0);
    const char *qn = q.qn[q.head[g]];
    if (own && qn && !strstr(qn, "__spinel")) vpw_class_add(out, qn, q.head[g]);
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
    if (id >= n0) break;
    int val = nt_ref(nt, id, "value"), r = val >= 0 && nt_kind(nt, val) == NK_CallNode ? nt_ref(nt, val, "receiver") : -1;
    const char *nm = nt_str(nt, id, "name");
    if (!nm || r < 0 || nt_int(nt, id, "node_bi", 0) || !nt_is_const_ref_kind(nt_kind(nt, r)) || !nt_str(nt, r, "name") ||
        !is_class_builder(nt_str(nt, r, "name"), nt_str(nt, val, "name"))) continue;
    int sc = inh_scope_of(nt, parent, id);
    const char *pfx = sc >= 0 && q.qn[sc] ? q.qn[sc] : "";
    SP_NAME(full);
    const char *fn = sp_namef(&full, "%s%s%s", pfx, *pfx ? "::" : "", nm);
    if (!strstr(fn, "__spinel")) vpw_class_add(out, fn, id);
  }
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, id)
    if (id < n0 && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "Object")) vpw_class_add(out, "Object", -1);
  scg_qual_free(&q, n0);
}
/* The write for a class or module no arm names, a builtin or one without a constant: X's value for each such class
   is held in a table of the compiler's module, which a read through a value asks last (emit_const_aside_test). X
   itself there is the slot the read takes the value through, and X_sp_on the class the last write was on:
     module SpinelPathConst; X_sp_of = {nil => nil, 0 => ""}; end
     ::SpinelPathConst::X_sp_on = __cw_m
     ::SpinelPathConst::X = __cw_v
     ::SpinelPathConst::X_sp_of[__cw_m] = __cw_v */
static int vpw_aside_write(NodeTable *nt, int like, const char *x, const char *tail, int v) {
  SP_NAME(full);
  int w = fwd_new_node_like(nt, like, "ConstantPathWriteNode");
  nt_node_set_ref(nt, w, "target", scg_path_node(nt, like, VPW_ASIDE, sp_namef(&full, "%s%s", x, tail)));
  nt_node_set_ref(nt, w, "value", v);
  return w;
}
static int vpw_aside(NodeTable *nt, int like, const char *x, const char *m, const char *v) {
  SP_NAME(of);
  int rcv = scg_path_node(nt, like, VPW_ASIDE, sp_namef(&of, "%s_sp_of", x));
  int km = dc_lvar_read(nt, like, m, 0);
  int kv1 = dc_lvar_read(nt, like, v, 0);
  int kv[2] = { km, kv1 };
  int put = dc_call(nt, like, rcv, "[]=", kv, 2);
  nt_mark_builtin_call(nt, put);
  int s0 = vpw_aside_write(nt, like, x, "_sp_on", dc_lvar_read(nt, like, m, 0));
  int s1 = vpw_aside_write(nt, like, x, "", dc_lvar_read(nt, like, v, 0));
  int s3 = fwd_new_node_like(nt, like, "NilNode");
  int st[4] = { s0, s1, put, s3 };   /* (a write is a statement only) */
  int p = fwd_new_node_like(nt, like, "ParenthesesNode");
  nt_node_set_ref(nt, p, "body", dc_stmts(nt, like, st, 4));
  return p;
}
/* its module, ahead of the program's statements, with a table for each constant */
static void vpw_aside_module(NodeTable *nt, const ANameHash *xs) {
  int st = nt_ref(nt, nt->root_id, "statements"), n = 0;
  const int *b = nt_arr(nt, st, "body", &n);
  if (n < 1 || !xs->n) return;
  int like = b[0], *w = sp_xmalloc(sizeof(int) * (size_t)xs->n);
  SP_NAME(of);
  for (int i = 0; i < xs->n; i++) {
    int zero = fwd_new_node_like(nt, like, "IntegerNode"), h = fwd_new_node_like(nt, like, "HashNode"), kv[2];
    nt_node_set_int(nt, zero, "value", 0);
    for (int k = 0; k < 2; k++) {
      kv[k] = fwd_new_node_like(nt, like, "AssocNode");
      nt_node_set_ref(nt, kv[k], "key", k ? zero : fwd_new_node_like(nt, like, "NilNode"));
      nt_node_set_ref(nt, kv[k], "value", k ? nt_new_frozen_str_like(nt, like, "") : fwd_new_node_like(nt, like, "NilNode"));
    }
    nt_node_set_arr(nt, h, "elements", kv, 2);
    w[i] = fwd_new_node_like(nt, like, "ConstantWriteNode");
    nt_node_set_str(nt, w[i], "name", sp_namef(&of, "%s_sp_of", xs->key[i]));
    nt_node_set_ref(nt, w[i], "value", h);
  }
  int m = fwd_new_node_like(nt, like, "ModuleNode"), cp = dc_const_read(nt, like, VPW_ASIDE);
  nt_node_set_str(nt, m, "name", VPW_ASIDE);
  nt_node_set_ref(nt, m, "constant_path", cp);
  nt_node_set_ref(nt, m, "body", dc_stmts(nt, like, w, xs->n));
  nt_node_set_int(nt, m, "node_bi", 1);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  nb[0] = m;
  memcpy(nb + 1, nt_arr(nt, st, "body", &n), sizeof(int) * (size_t)n);
  nt_node_set_arr(nt, st, "body", nb, n + 1);
  free(nb);
  free(w);
}
/* the end of write id's own statement list on the program's one straight run, else -1: a class first opened after
   it, in the same file, is not there yet when it runs */
static int vpw_straight(const NodeTable *nt, const int *parent, int id) {
  for (int p = parent[id]; p >= 0; p = parent[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ProgramNode) return id;
    if (k != NK_StatementsNode && k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode && k != NK_BeginNode &&
        k != NK_ParenthesesNode) return -1;
  }
  return -1;
}
static int vpw_arms(NodeTable *nt, int like, int top, int straight, VpwClasses *cls, const char *x, const char *m, const char *v) {
  int mod = vpw_path(nt, like, "Module");
  if (!anh_has(&cls->aside, x)) anh_add(&cls->aside, sp_xstrdup(x));
  int tail = vpw_aside(nt, like, x, m, v);
  SP_NAME(full);
  for (int g = (cls->names.n < VPW_ARMS ? cls->names.n : VPW_ARMS) - 1; g >= 0; g--) {
    int d = cls->first[g];
    if (straight >= 0 && d > straight && nt_int(nt, d, "node_file", 0) == nt_int(nt, straight, "node_file", 0)) continue;
    const char *qn = cls->names.key[g];
    int is_obj = sp_streq(qn, "Object");
    int over = anh_has(&cls->names, sp_namef(&full, "%s%s%s", is_obj ? "" : qn, is_obj ? "" : "::", x));
    tail = vpw_arm(nt, like, top, qn, x, m, v, over, tail);
  }
  int mr1 = dc_lvar_read(nt, like, m, 0);
  int isa = fwd_new_call(nt, mr1, "is_a?", mod);
  int not_mod = fwd_new_call(nt, isa, "!", -1);
  int mr2 = dc_lvar_read(nt, like, m, 0);
  int insp = fwd_new_call(nt, mr2, "inspect", -1);
  int suf = nt_new_frozen_str_like(nt, like, " is not a class/module");
  int text = fwd_new_call(nt, insp, "+", suf);
  int err = vpw_raise(nt, like, "TypeError", text);
  return vpw_if(nt, like, not_mod, err, tail);
}
/* A multiple assignment whose value is used, `r = (m::X, n = 1, 2)`: `(__cw_r = (...); __cw_r)` in its place, the
   first statement noted as the one the writes follow. */
static void vpw_hold_multi(NodeTable *nt, int mw) {
  static const char *const sides[] = { "lefts", "rights" };
  char r[48];
  snprintf(r, sizeof r, "__cw_r%d", mw);
  int in = fwd_new_node_like(nt, mw, "MultiWriteNode");
  for (int k = 0; k < 2; k++) {
    int n = 0; const int *a = nt_arr(nt, mw, sides[k], &n);
    int *t = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
    for (int i = 0; i < n; i++) t[i] = a[i];
    nt_node_set_arr(nt, in, sides[k], t, n);
    free(t);
  }
  nt_node_set_ref(nt, in, "rest", nt_ref(nt, mw, "rest"));
  nt_node_set_ref(nt, in, "value", nt_ref(nt, mw, "value"));
  int st0 = dc_lvar_write(nt, mw, r, in, 0);
  int st1 = dc_lvar_read(nt, mw, r, 0);
  int st[2] = { st0, st1 };
  int body = dc_stmts(nt, mw, st, 2);
  nt_node_reset_keep_loc(nt, mw, "ParenthesesNode");
  nt_node_set_ref(nt, mw, "body", body);
  nt_node_set_ref(nt, mw, "vpw_at", st[0]);
}
/* the targets of a multiple assignment, each once, in the order it stores them: -> their count */
static int vpw_flat(const NodeTable *nt, int t, int **out, int n, int *cap) {
  NodeKind k = nt_kind(nt, t);
  if (k == NK_SplatNode) return nt_ref(nt, t, "expression") >= 0 ? vpw_flat(nt, nt_ref(nt, t, "expression"), out, n, cap) : n;
  if (k == NK_ImplicitRestNode) return n;
  if (k == NK_MultiWriteNode || k == NK_MultiTargetNode) {
    int ln = 0, rn = 0, rest = nt_ref(nt, t, "rest");
    const int *l = nt_arr(nt, t, "lefts", &ln), *r = nt_arr(nt, t, "rights", &rn);
    for (int i = 0; i < ln; i++) n = vpw_flat(nt, l[i], out, n, cap);
    if (rest >= 0) n = vpw_flat(nt, rest, out, n, cap);
    for (int i = 0; i < rn; i++) n = vpw_flat(nt, r[i], out, n, cap);
    return n;
  }
  SP_VEC_ENSURE(*out, *cap, n + 1, 8);
  (*out)[n] = t;
  return n + 1;
}
/* Is a target's receiver or index the same wherever it is read (2), or until something is stored (1)? */
static int vpw_part_plain(const NodeTable *nt, int v) {
  switch (nt_kind(nt, v)) {
  case NK_SelfNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode:
  case NK_SymbolNode: case NK_StringNode: case NK_ConstantReadNode: return 2;
  case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: return 1;
  default: return 0;
  }
}
typedef struct { int *v, n, cap; } VpwList;
static void vpw_push(VpwList *l, int x) {
  SP_VEC_ENSURE(l->v, l->cap, l->n + 1, 8);
  l->v[l->n++] = x;
}
/* the receiver or an index v of a target, read ahead into a local: -> the read of it */
static int vpw_hold_part(NodeTable *nt, int v, VpwList *holds) {
  char p[48];
  snprintf(p, sizeof p, "__cw_p%d", v);
  vpw_push(holds, dc_lvar_write(nt, v, p, v, 0));
  return dc_lvar_read(nt, v, p, 0);
}
static void vpw_hold_parts(NodeTable *nt, int t, VpwList *holds) {
  if (nt_kind(nt, t) != NK_IndexTargetNode && nt_kind(nt, t) != NK_CallTargetNode) return;
  int r = nt_ref(nt, t, "receiver"), args = nt_kind(nt, t) == NK_IndexTargetNode ? nt_ref(nt, t, "arguments") : -1, an = 0;
  if (r >= 0 && vpw_part_plain(nt, r) < 2) nt_node_set_ref(nt, t, "receiver", vpw_hold_part(nt, r, holds));
  const int *a = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an < 1) return;
  int *w = sp_xmalloc(sizeof(int) * (size_t)an);
  memcpy(w, a, sizeof(int) * (size_t)an);
  for (int i = 0; i < an; i++) {
    int x = nt_kind(nt, w[i]) == NK_SplatNode ? nt_ref(nt, w[i], "expression") : -1;
    if (x >= 0) nt_node_set_ref(nt, w[i], "expression", vpw_hold_part(nt, x, holds));
    else if (nt_kind(nt, w[i]) != NK_SplatNode && nt_kind(nt, w[i]) != NK_KeywordHashNode && vpw_part_plain(nt, w[i]) < 2)
      w[i] = vpw_hold_part(nt, w[i], holds);
  }
  nt_node_set_arr(nt, args, "arguments", w, an);
  free(w);
}
/* target t's own store of local v: `t = v`, or `t, = [v]` for one that is no local, whose target keeps its rules */
static int vpw_store(NodeTable *nt, int t, const char *v) {
  if (nt_kind(nt, t) == NK_LocalVariableTargetNode) {
    int vr = dc_lvar_read(nt, t, v, 0);
    int w = dc_lvar_write(nt, t, nt_str(nt, t, "name"), vr, 0);
    nt_node_set_int(nt, w, "depth", nt_int(nt, t, "depth", 0));
    return w;
  }
  int w = fwd_new_node_like(nt, t, "MultiWriteNode"), a = fwd_new_node_like(nt, t, "ArrayNode");
  int own = nt_clone_subtree(nt, t), rd = dc_lvar_read(nt, t, v, 0);
  nt_node_set_arr(nt, a, "elements", &rd, 1);
  nt_node_set_arr(nt, w, "lefts", &own, 1);
  nt_node_set_arr(nt, w, "rights", NULL, 0);
  nt_node_set_ref(nt, w, "rest", -1);
  nt_node_set_ref(nt, w, "value", a);
  return w;
}
/* The targets under top, one of them `m::X` at least: what each is a part of (m, a receiver, an index) is read into a
   local first, left to right, and the stores from the first `m::X` on follow the assignment in their order, so one
   that raises leaves the later ones undone. */
static void vpw_targets(NodeTable *nt, const int *parent, int top, int st, int at, VpwClasses *cls) {
  int *t = NULL, cap = 0, n = vpw_flat(nt, top, &t, 0, &cap), runs = 0, seen = 0;
  VpwList holds = {0}, stores = {0};
  for (int i = 0; i < n; i++) {
    int m = vpw_value_parent(nt, t[i]), r = nt_kind(nt, t[i]) == NK_IndexTargetNode || nt_kind(nt, t[i]) == NK_CallTargetNode
                                            ? nt_ref(nt, t[i], "receiver") : -1, an = 0;
    int args = nt_kind(nt, t[i]) == NK_IndexTargetNode ? nt_ref(nt, t[i], "arguments") : -1;
    const int *a = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if ((m >= 0 && !vpw_part_plain(nt, m)) || (r >= 0 && !vpw_part_plain(nt, r))) runs = 1;
    for (int k = 0; k < an; k++) if (!vpw_part_plain(nt, a[k])) runs = 1;
  }
  for (int i = 0; i < n; i++) {
    int id = t[i], par = vpw_value_parent(nt, id);
    char m[48], v[48];
    snprintf(m, sizeof m, "__cw_m%d", id);
    snprintf(v, sizeof v, "__cw_v%d", id);
    if (par >= 0) {
      const char *xn = nt_str(nt, id, "name");
      if (!xn) continue;
      seen = 1;
      char *x = sp_xstrdup(xn);   /* (the nodes added below may move xn) */
      vpw_push(&holds, dc_lvar_write(nt, id, m, par, 0));
      vpw_push(&stores, vpw_arms(nt, id, inh_scope_of(nt, parent, id) < 0, vpw_straight(nt, parent, id), cls, x, m, v));
      free(x);
    }
    else {
      if (runs || seen) vpw_hold_parts(nt, id, &holds);
      if (!seen) continue;
      vpw_push(&stores, vpw_store(nt, id, v));
    }
    nt_node_reset_keep_loc(nt, id, "LocalVariableTargetNode");
    nt_node_set_str(nt, id, "name", v);
  }
  int bn = 0; const int *b = nt_arr(nt, st, "body", &bn);
  VpwList nb = {0};
  for (int i = at < 0 ? -1 : 0; i < bn; i++) {
    int here = i < 0 || b[i] == at;
    for (int k = 0; here && k < holds.n; k++) vpw_push(&nb, holds.v[k]);
    if (i >= 0) vpw_push(&nb, b[i]);
    for (int k = 0; here && k < stores.n; k++) vpw_push(&nb, stores.v[k]);
    if (here && i == bn - 1) vpw_push(&nb, fwd_new_node_like(nt, top, "NilNode"));   /* (a write is a statement only) */
  }
  nt_node_set_arr(nt, st, "body", nb.v, nb.n);
  free(nb.v); free(holds.v); free(stores.v); free(t);
}
/* Is node id in a method's body, where self is a value too (`def self.v = (self::V ||= 1)`)? */
static int vpw_in_def(const NodeTable *nt, const int *parent, int id) {
  for (int p = parent[id]; p >= 0 && !class_def_opens_cref(nt, p); p = parent[p])
    if (nt_kind(nt, p) == NK_DefNode) return 1;
  return 0;
}
static int vpw_read(NodeTable *nt, int like, const char *m, const char *x) {
  int r = fwd_new_node_like(nt, like, "ConstantPathNode");
  nt_node_set_ref(nt, r, "parent", dc_lvar_read(nt, like, m, 0));
  nt_node_set_str(nt, r, "name", x);
  return r;
}
/* `m::X ||= v`, `m::X &&= v` and `m::X += v` with m a value read X and write it, m evaluated once:
     (__co_m = m; defined?(__co_m::X) && __co_m::X || (__co_m::X = v))
     (__co_m = m; __co_m::X && (__co_m::X = v))
     (__co_m = m; __co_m::X = __co_m::X + v)
   and the write is one of the program's below. A method may hold these, unlike a plain one. */
static int vpw_op_writes(NodeTable *nt) {
  static const NodeKind kinds[] = { NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  int n0 = nt->count, changed = 0;
  int *parent = NULL;
  for (int q = 0; q < 3; q++) NT_FOREACH_KIND(nt, kinds[q], id) {
    if (id >= n0) break;
    int t = nt_ref(nt, id, "target"), val = nt_ref(nt, id, "value"), par = vpw_value_parent(nt, t);
    const char *xn = t >= 0 ? nt_str(nt, t, "name") : NULL, *op = q == 2 ? nt_str(nt, id, "binary_operator") : NULL;
    if (par < 0 && t >= 0 && nt_ref(nt, t, "parent") >= 0 && nt_kind(nt, nt_ref(nt, t, "parent")) == NK_SelfNode) {
      if (!parent && !(parent = an_parent_map(nt))) break;
      if (vpw_in_def(nt, parent, id)) par = nt_ref(nt, t, "parent");
    }
    if (par < 0 || val < 0 || !xn || (q == 2 && !op)) continue;
    char m[48], o[16];
    char *x = sp_xstrdup(xn);   /* (the nodes added below may move xn) */
    snprintf(m, sizeof m, "__co_m%d", id);
    snprintf(o, sizeof o, "%s", op ? op : "");
    int hold = dc_lvar_write(nt, id, m, par, 0);
    if (q == 2) val = dc_call(nt, id, vpw_read(nt, id, m, x), o, &val, 1);
    int w = fwd_new_node_like(nt, id, "ConstantPathWriteNode");
    nt_node_set_ref(nt, w, "target", vpw_read(nt, id, m, x));
    nt_node_set_ref(nt, w, "value", val);
    int e = w;
    if (q < 2) {
      int l = vpw_read(nt, id, m, x);
      if (q == 0) {
        int there = fwd_new_node_like(nt, id, "DefinedNode"), a = fwd_new_node_like(nt, id, "AndNode");
        nt_node_set_ref(nt, there, "value", vpw_read(nt, id, m, x));
        nt_node_set_ref(nt, a, "left", there);
        nt_node_set_ref(nt, a, "right", l);
        l = a;
      }
      e = fwd_new_node_like(nt, id, q ? "AndNode" : "OrNode");
      nt_node_set_ref(nt, e, "left", l);
      nt_node_set_ref(nt, e, "right", w);
    }
    int st[2] = { hold, e };
    free(x);
    int body = dc_stmts(nt, id, st, 2);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    changed = 1;
  }
  free(parent);
  return changed;
}
/* `defined?(m::X = v)`, and with ||=, &&= or +=, is "assignment" and runs nothing: a local's write, which answers so,
   stands for it, where the statements a write becomes would answer "expression". */
static int vpw_defined_writes(NodeTable *nt) {
  int changed = 0;
  NT_FOREACH_KIND(nt, NK_DefinedNode, d) {
    int id = nt_paren_single(nt, nt_ref(nt, d, "value"));
    NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_DefinedNode;
    if (k != NK_ConstantPathWriteNode && k != NK_ConstantPathOrWriteNode && k != NK_ConstantPathAndWriteNode &&
        k != NK_ConstantPathOperatorWriteNode) continue;
    int t = nt_ref(nt, id, "target"), val = nt_ref(nt, id, "value"), p = t >= 0 ? nt_ref(nt, t, "parent") : -1;
    if (val < 0 || p < 0 || (vpw_value_parent(nt, t) < 0 && nt_kind(nt, p) != NK_SelfNode)) continue;
    char w[48];
    snprintf(w, sizeof w, "__dw_v%d", id);
    nt_node_reset_keep_loc(nt, id, "LocalVariableWriteNode");
    nt_node_set_str(nt, id, "name", w);
    nt_node_set_int(nt, id, "depth", 0);
    nt_node_set_ref(nt, id, "value", val);
    changed = 1;
  }
  return changed;
}
int desugar_value_path_write(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = vpw_defined_writes(nt);
  changed |= vpw_op_writes(nt);
  int n0 = nt->count;
  int *parent = NULL;
  if (changed) comp_grow_node_arrays(c);
  VpwClasses cls; memset(&cls, 0, sizeof cls);
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, id) {
    if (id >= n0) break;
    int t = nt_ref(nt, id, "target"), val = nt_ref(nt, id, "value");
    if (t < 0 || nt_ref(nt, t, "parent") < 0 || nt_kind(nt, nt_ref(nt, t, "parent")) == NK_ConstantReadNode) continue;
    if (!parent && !(parent = an_parent_map(nt))) break;
    int par = vpw_value_parent(nt, t);
    if (par < 0 || val < 0) continue;
    const char *xn = nt_str(nt, t, "name");
    if (!xn) continue;
    if (!cls.names.n) vpw_classes(nt, parent, n0, &cls);
    char m[48], v[48];
    char *x = sp_xstrdup(xn);   /* (the nodes added below may move xn) */
    snprintf(m, sizeof m, "__cw_m%d", id);
    snprintf(v, sizeof v, "__cw_v%d", id);
    int st[4], n = 0;
    st[n++] = dc_lvar_write(nt, id, m, par, 0);
    st[n++] = dc_lvar_write(nt, id, v, val, 0);
    st[n++] = vpw_arms(nt, id, inh_scope_of(nt, parent, id) < 0, vpw_straight(nt, parent, id), &cls, x, m, v);
    free(x);
    st[n++] = dc_lvar_read(nt, id, v, 0);
    int body = dc_stmts(nt, id, st, n);
    nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
    nt_node_set_ref(nt, id, "body", body);
    changed = 1;
  }
  /* a target (`m::X, n = 1, 2`, `rescue => m::X`, `for m::X in a`) takes the value into a local, and the write
     follows (vpw_targets) */
  NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, id) {
    if (id >= n0) break;
    if (!parent && !(parent = an_parent_map(nt))) break;
    if (vpw_value_parent(nt, id) < 0) continue;   /* (one done with its statement's first is a local's by now) */
    int mw = parent[id], from = id;
    while (mw >= 0 && (nt_kind(nt, mw) == NK_MultiTargetNode || nt_kind(nt, mw) == NK_SplatNode)) from = mw, mw = parent[mw];
    if (mw < 0) continue;
    NodeKind wk = nt_kind(nt, mw);
    int st = -1, at = -1, top = from;   /* the statement list, the statement of it the writes follow (-1: they come first) */
    if (wk == NK_ForNode || (wk == NK_RescueNode && nt_ref(nt, mw, "reference") == from)) {
      st = nt_ref(nt, mw, "statements");
      if (st < 0) nt_node_set_ref(nt, mw, "statements", st = dc_stmts(nt, id, NULL, 0));
    }
    else if (wk == NK_MultiWriteNode) {
      if (parent[mw] >= 0 && nt_kind(nt, parent[mw]) == NK_StatementsNode && an_value_dropped(c, parent, mw))
        st = parent[mw], at = top = mw;
      else {
        vpw_hold_multi(nt, mw);
        st = nt_ref(nt, mw, "body");
        at = nt_ref(nt, mw, "vpw_at");
        top = nt_ref(nt, at, "value");
      }
    }
    if (st < 0) continue;
    if (!cls.names.n) vpw_classes(nt, parent, n0, &cls);
    vpw_targets(nt, parent, top, st, at, &cls);
    changed = 1;
  }
  for (int g = 0; g < cls.names.n; g++) free((char *)cls.names.key[g]);
  if (changed) {
    vpw_aside_module(nt, &cls.aside);
    comp_grow_node_arrays(c);
  }
  for (int g = 0; g < cls.aside.n; g++) free((char *)cls.aside.key[g]);
  anh_free(&cls.names);
  anh_free(&cls.aside);
  free(cls.first);
  free(parent);
  return changed;
}

/* Parse a `self::NAME`, `self.class::NAME`, or `const_get` site for
   desugar_self_const_get. Returns the constant name or NULL. */
static const char *scg_parse_site(const NodeTable *nt, int id, int *cpath_out, int *cls_recv_out, int *no_inherit_out) {
  *cpath_out = 0;
  *cls_recv_out = -1;
  *no_inherit_out = 0;
  if (nt_kind(nt, id) == NK_ConstantPathNode) {
    int par = nt_ref(nt, id, "parent");
    if (par < 0) return NULL;
    if (nt_kind(nt, par) == NK_SelfNode) *cpath_out = 1;
    else if (scg_is_self_class_call(nt, par)) { *cpath_out = 2; *cls_recv_out = par; }
    else return NULL;
    return nt_str(nt, id, "name");
  }
  if (nt_kind(nt, id) != NK_CallNode) return NULL;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "const_get")) return NULL;
  int recv = nt_ref(nt, id, "receiver");
  int of_class = scg_is_self_class_call(nt, recv);
  if (recv >= 0 && !of_class && nt_kind(nt, recv) != NK_SelfNode) return NULL;
  int an; const int *av = nt_call_args(nt, id, &an);
  if (an < 1 || an > (of_class ? 1 : 2)) return NULL;
  if (of_class) *cls_recv_out = recv;   /* (in an instance method, as self.class::NAME) */
  *no_inherit_out = an == 2 && nt_kind(nt, av[1]) != NK_TrueNode;
  return sym_or_str_literal(nt, av[0]);
}

/* Locate the enclosing class/module owner for `id`: must be inside a class
   method (when cls_recv < 0) or an instance method (when cls_recv >= 0). */
static int scg_enclosing_owner(const NodeTable *nt, const int *parent, int id, int cls_recv) {
  int p = parent[id];
  while (p >= 0 && nt_kind(nt, p) != NK_DefNode) {
    if (class_def_opens_frame(nt, p) || nt_kind(nt, p) == NK_SingletonClassNode) break;
    p = parent[p];
  }
  if (p < 0 || nt_kind(nt, p) != NK_DefNode) return -1;
  int def = p;
  int dr = nt_ref(nt, def, "receiver");
  int is_cm = dr >= 0 && nt_kind(nt, dr) == NK_SelfNode;
  p = parent[def];
  while (p >= 0 && !class_def_opens_frame(nt, p) && nt_kind(nt, p) != NK_SingletonClassNode) p = parent[p];
  if (p >= 0 && nt_kind(nt, p) == NK_SingletonClassNode) {
    int ex = nt_ref(nt, p, "expression");
    if (dr >= 0 || ex < 0 || nt_kind(nt, ex) != NK_SelfNode) return -1;
    is_cm = 1;
    p = parent[p];
    while (p >= 0 && !class_def_opens_frame(nt, p)) p = parent[p];
  }
  if (p < 0 || (cls_recv >= 0 ? is_cm : !is_cm)) return -1;
  return p;
}

/* Check whether `owner` qualifies for the ordered qualified-name lookup. */
static int scg_site_eligible(const NodeTable *nt, const int *parent, ScgQual *q, ScgFacts *facts,
                             int owner, const char *cname, char *seen) {
  if (nt_kind(nt, owner) != NK_ClassNode || q->grp[owner] < 0 || facts->any_touched ||
      anh_has(&facts->touched, cname) || !scg_written_class(nt, parent, q, q->grp[owner])) return 0;
  memset(seen, 0, (size_t)q->names.n);
  if (scg_defined_later(nt, parent, q, q->grp[owner], cname, owner, seen) ||
      scg_comes_after(parent, owner, sp_strint_get(&facts->top_written, cname, -1)) ||
      scg_comes_after(parent, owner, scg_last_include(nt, parent, q, q->grp[owner]))) return 0;
  memset(seen, 0, (size_t)q->names.n);
  return !facts->mixes_unseen && !scg_mixed_outside(nt, parent, q, facts, q->grp[owner], seen) &&
         !scg_prepended(nt, parent, q, facts, q->grp[owner], seen);
}

/* Does class or module statement owner write its own `def self.const_get`, one that calls no super? */
static NtWalkAction scg_super_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_is_super_kind(nt_kind(nt, id)) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int scg_defines_get(const NodeTable *nt, int owner) {
  int n = 0, b = class_def_body(nt, owner);
  const int *st = b >= 0 ? nt_arr(nt, b, "body", &n) : NULL;
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, st[i]) == NK_DefNode && sp_streq(nt_str(nt, st[i], "name"), "const_get") &&
        nt_kind(nt, nt_ref(nt, st[i], "receiver")) == NK_SelfNode)
      return !nt_walk_preorder(nt, nt_ref(nt, st[i], "body"), scg_super_cb, NULL);
  return 0;
}

/* raise NameError.new("uninitialized constant #{name}::X", :X, receiver: self), the class the lookup ran on named as
   CRuby names it: cname, or the name the node var holds (read twice) */
static int scg_raise_uninit(NodeTable *nt, int like, const char *cname, int var) {
  SP_NAME(tail);
  int nm = dc_call0(nt, like, fwd_new_node_like(nt, like, "SelfNode"), "name");
  nt_set_ignore_visibility(nt, nm, 1);
  int parts[4] = { nt_new_frozen_str_like(nt, like, "uninitialized constant "), fwd_new_node_like(nt, like, "EmbeddedStatementsNode"),
                   nt_new_frozen_str_like(nt, like, cname ? sp_namef(&tail, "::%s", cname) : "::"), -1 };
  nt_node_set_ref(nt, parts[1], "statements", dc_stmts1(nt, like, nm));
  if (!cname) {
    parts[3] = fwd_new_node_like(nt, like, "EmbeddedStatementsNode");
    nt_node_set_ref(nt, parts[3], "statements", dc_stmts1(nt, like, nt_clone_subtree(nt, var)));
  }
  int msg = fwd_new_node_like(nt, like, "InterpolatedStringNode");
  nt_node_set_arr(nt, msg, "parts", parts, cname ? 3 : 4);
  int as = fwd_new_node_like(nt, like, "AssocNode");
  nt_node_set_ref(nt, as, "key", dc_symbol(nt, like, "receiver"));
  nt_node_set_ref(nt, as, "value", fwd_new_node_like(nt, like, "SelfNode"));
  int kw = fwd_new_node_like(nt, like, "KeywordHashNode");
  nt_node_set_arr(nt, kw, "elements", &as, 1);
  int ev[3] = { msg, cname ? dc_symbol(nt, like, cname) : dc_call0(nt, like, nt_clone_subtree(nt, var), "to_sym"), kw };
  return dc_call1(nt, like, -1, "raise", dc_call(nt, like, dc_const_read(nt, like, "NameError"), "new", ev, 3));
}
/* The class or module statement whose body the call id is written in, straight in it (self is the class): -1 elsewhere */
static int scg_body_owner(const NodeTable *nt, const int *parent, int id) {
  int p = parent[id];
  while (p >= 0 && !class_def_opens_frame(nt, p)) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_BlockNode || k == NK_LambdaNode) return -1;
    p = parent[p];
  }
  return p;
}
/* Is call id in a block that may run with another self (an instance_eval's, a define_method's), inside its method? */
static int scg_in_rebound_block(const NodeTable *nt, const int *parent, int id) {
  static const char *const rebinds[] = { "instance_eval", "instance_exec", "class_eval", "class_exec", "module_eval", "module_exec",
                                         "define_method", "define_singleton_method", "new", NULL };
  for (int p = parent[id]; p >= 0 && nt_kind(nt, p) != NK_DefNode && !class_def_opens_frame(nt, p); p = parent[p]) {
    if (nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "block") < 0) continue;
    const char *nm = nt_str(nt, p, "name");
    for (int i = 0; nm && rebinds[i]; i++) if (sp_streq(nm, rebinds[i])) return 1;
  }
  return 0;
}
/* Does the program write a const_get, const_defined? or const_missing: a def, or the name as a
   Symbol (an alias, a define_method)? */
static int scg_writes_const_methods(const NodeTable *nt) {
  static const char *const names[] = { "const_get", "const_defined?", "const_missing", NULL };
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    const char *nm = k == NK_DefNode ? nt_str(nt, i, "name") : k == NK_SymbolNode ? nt_str(nt, i, "value") : NULL;
    for (int n = 0; nm && names[n]; n++) if (sp_streq(nm, names[n])) return 1;
  }
  return 0;
}
/* `const_get(:X, false)` on self in a class method or a class body reads self's own constant alone, where the class it
   runs on may be one below the method's. With the name X or a local's, and the flag not `true`:
     const_defined?(:X, false) ? const_get(:X) : raise(NameError...)
   An own constant is the first the plain const_get finds. Not in a builtin class, whose own names const_defined? does
   not list on self, nor where the program writes one of the methods. */
static int scg_own_only_gets(NodeTable *nt) {
  int n0 = nt->count, changed = 0, *parent = NULL;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    const char *nm = nt_str(nt, id, "name");
    int recv = nt_ref(nt, id, "receiver"), an;
    if (!nm || !sp_streq(nm, "const_get") || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) || nt_ref(nt, id, "block") >= 0) continue;
    const int *av = nt_call_args(nt, id, &an);
    if (an != 2) continue;
    NodeKind fk = nt_kind(nt, av[1]), nk = nt_kind(nt, av[0]);
    const char *cname = sym_or_str_literal(nt, av[0]);
    /* (a run-time name's arms take a flag of these kinds alone) */
    if (fk == NK_TrueNode || fk == NK_SplatNode || fk == NK_KeywordHashNode ||
        (!cname && fk != NK_FalseNode && fk != NK_NilNode && fk != NK_LocalVariableReadNode)) continue;
    if (cname ? cname[0] < 'A' || cname[0] > 'Z' || strstr(cname, "::") != NULL : nk != NK_LocalVariableReadNode) continue;
    if (!parent) {
      if (scg_writes_const_methods(nt)) return 0;
      parent = an_parent_map(nt);
      if (!parent) return 0;
    }
    int owner = scg_enclosing_owner(nt, parent, id, -1);
    if (owner < 0) owner = scg_body_owner(nt, parent, id);
    const char *on = owner >= 0 ? scg_const_name(nt, nt_ref(nt, owner, "constant_path")) : NULL;
    if (!on || is_builtin_class_name(on) || is_builtin_module_name(on) || is_builtin_exception_name(on) ||
        scg_in_rebound_block(nt, parent, id)) continue;
    int name = av[0], flag = av[1];
    int dv[2] = { nt_clone_subtree(nt, name), flag };
    int def = dc_call(nt, id, fwd_new_node_like(nt, id, "SelfNode"), "const_defined?", dv, 2);
    int get = dc_call1(nt, id, fwd_new_node_like(nt, id, "SelfNode"), "const_get", name);
    int miss = scg_raise_uninit(nt, id, cname, name);
    int e = fwd_new_node_like(nt, id, "ElseNode");
    nt_node_set_ref(nt, e, "statements", dc_stmts1(nt, id, miss));
    nt_node_reset_keep_loc(nt, id, "IfNode");
    nt_node_set_ref(nt, id, "predicate", def);
    nt_node_set_ref(nt, id, "statements", dc_stmts1(nt, id, get));
    nt_node_set_ref(nt, id, "subsequent", e);
    changed = 1;
  }
  free(parent);
  return changed;
}
int desugar_self_const_get(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = scg_own_only_gets(nt), n0 = nt->count;
  int *parent = NULL;
  ScgQual q; memset(&q, 0, sizeof q);
  char *seen = NULL;
  SpStrSet unlisted = {0};
  int listing = -1;   /* (scg_unlisted_names's answer, once asked) */
  ScgFacts facts = {0};
  for (int id = 0; id < n0; id++) {
    int cpath = 0, cls_recv = -1, no_inherit = 0;
    const char *cname = scg_parse_site(nt, id, &cpath, &cls_recv, &no_inherit);
    if (!cname || !cname[0] || cname[0] < 'A' || cname[0] > 'Z' || strstr(cname, "::")) continue;
    if (!parent) {
      parent = an_parent_map(nt);
      if (!parent) break;
      scg_qual_build(nt, parent, n0, &q);
      seen = sp_xmalloc((size_t)(q.names.n > 0 ? q.names.n : 1));
      scg_facts_build(nt, parent, n0, &q, &facts);
      /* (the getters define no name: one walk answers every read) */
      comp_freeze_top_level_names(c);
    }
    /* `defined?(self::NAME)`: the same dispatch, to a twin that answers
       "constant" or nil, and the defined? itself becomes the call */
    int dnode = cpath && parent[id] >= 0 && nt_kind(nt, parent[id]) == NK_DefinedNode ? parent[id] : -1;
    int owner = scg_enclosing_owner(nt, parent, id, cls_recv);
    if (owner < 0 || (!cpath && cls_recv < 0 && scg_defines_get(nt, owner))) continue;
    int eligible = scg_site_eligible(nt, parent, &q, &facts, owner, cname, seen);
    q.as_written = eligible;
    no_inherit &= eligible;
    /* The reads the getters cannot tell apart, left as they were: a name the
       program makes private anywhere (a path does not read it), and a name
       only Object has for const_get while `self::NAME`, which shares the
       getter, is read too. */
    int top_only = eligible && !cpath && anh_has(&facts.self_read, cname) && const_name_resolves_top_level(c, cname) &&
                   scg_ancestor_lookup(nt, &facts.ix, owner, cname, 0) == 0;
    /* (`self.class.const_get` then stays a call) */
    if (!cpath && cls_recv >= 0 && (!eligible || top_only || anh_has(&facts.hidden, cname))) continue;
    /* (and where no body holds the name the call asks the run, which knows a
       singleton class's constant is out of reach) */
    if (!cpath && cls_recv >= 0 && !const_name_resolves_top_level(c, cname)) {
      int dg = -1;
      memset(seen, 0, (size_t)q.names.n);
      if (scg_qual_lookup(nt, parent, &q, q.grp[owner], cname, 0, seen, &dg) <= 0) continue;
    }
    /* (the program's own const_get answers the call) */
    if (eligible && !cpath && scg_own_const_get(nt, parent, &q, &facts, q.grp[owner], cls_recv >= 0, seen)) continue;
    /* `self::NAME` raises for a private constant, const_get reads it: where
       the program makes the name private anywhere, const_get takes getters of
       its own */
    int honor = cpath != 0;
    char mname[256];
    /* (with inherit off, a getter of its own: one owner may have the other forms too) */
    snprintf(mname, sizeof mname, no_inherit ? "__spinel_cgi_%s" : !honor && anh_has(&facts.hidden, cname) ? "__spinel_cgp_%s" : "__spinel_cg_%s",
             cname);
    char dname[256]; snprintf(dname, sizeof dname, "__spinel_cd_%s", cname);
    /* `scope::NAME` does not reach Object's constants through another scope: where the method is Object's, a
       class that finds the name nowhere else raises (const_get does reach them, so the path takes getters of
       its own) */
    const char *on = scg_const_name(nt, nt_ref(nt, owner, "constant_path"));
    int of_object = cpath && class_def_is_class(nt, owner) && on && sp_streq(on, "Object");
    if (of_object) snprintf(mname, sizeof mname, "__spinel_cgo_%s", cname);
    if (of_object && scg_held_nowhere(c, nt, parent, cname, n0)) {
      snprintf(mname, sizeof mname, "__spinel_cgn_%s", cname);
      snprintf(dname, sizeof dname, "__spinel_cdn_%s", cname);
    }
    /* (where a `self::` miss may call const_missing, its getters are apart
       from const_get's, which does reach the top level) */
    const char *bo[1]; TyKind bt[1], brt;
    if (listing < 0) listing = scg_unlisted_names(nt, parent, n0, &unlisted);
    /* (nor does const_get where the program has no such name at the top level: one lookup, but for a private name) */
    int as_path = cpath || (an_plain_const_name(cname) && cls_recv < 0 && !no_inherit && !anh_has(&facts.hidden, cname) && !const_name_resolves_top_level(c, cname));
    int listed = listing && as_path && !of_object && dnode < 0 && !sp_strset_has(&unlisted, cname) &&
                 builtin_owners_of_const(c, cname, bo, bt, 1, &brt) == 0 && !is_builtin_toplevel_const(cname);
    if (listed) snprintf(mname, sizeof mname, "__spinel_cgm_%s", cname);
    char hold[1200];   /* (scg_holders) */
    /* (a path whose definition may not run does not go on to the top level, which const_get does reach: getters of
       its own) */
    int unsure = 0;
    if (cpath && dnode < 0)
      for (int l = sp_strint_get(&facts.ix.defs.head, cname, -1); l >= 0 && !unsure; l = facts.ix.defs.next[l])
        unsure = scg_unsure_path(nt, parent, &q, facts.ix.defs.node[l], cname, seen, hold, sizeof hold) != NULL;
    if (unsure && !listed && !of_object) snprintf(mname, sizeof mname, "__spinel_cgu_%s", cname);
    /* every class body that defines the name */
    int others = 0;
    int in_included = 0;   /* a module some body includes defines it */
    for (int l = sp_strint_get(&facts.ix.defs.head, cname, -1); l >= 0; l = facts.ix.defs.next[l]) {
      int m = facts.ix.defs.node[l];
      if (q.grp[m] >= 0 && facts.included[q.grp[m]]) in_included = 1;
      if (m == owner) continue;
      const char *mn = scg_const_name(nt, nt_ref(nt, m, "constant_path"));
      ScgSeen mseen = {{0}, 0};
      int priv = honor && mn && scg_named_lookup(nt, &facts.ix, mn, cname, 1, &mseen) < 0;
      int nh = !priv && q.grp[m] >= 0 ? scg_holders(nt, parent, &q, q.grp[m], cname, seen, hold, sizeof hold) : 0;
      if (dnode >= 0) scg_add_def_body(nt, m, cname, id, priv || nh ? SCG_DEF_DEFINED_PATH : SCG_DEF_DEFINED_TRUE, nh ? hold : NULL, dname);
      else scg_add_def_body(nt, m, cname, id, priv ? SCG_DEF_RAISE_PRIVATE : SCG_DEF_READ,
                            priv ? scg_private_holder(nt, parent, &q, q.grp[m], cname, seen) :
                            unsure ? scg_unsure_path(nt, parent, &q, m, cname, seen, hold, sizeof hold) : NULL, mname);
      others = 1;
    }
    /* a class whose lookup ends in a module it includes (at any depth, or
       through a superclass): a module's own singleton getter is not the
       class's, so the class gets one too, reading the name by its full
       path, which no constant of the class's lexical scope shadows
       (`self.class::FORMATS` with FORMATS in an included module). And when
       the method is a module's, every class that includes it is a self it
       can run on: one whose lookup finds the name nowhere answers as the
       owner does without it (NameError, or nil for defined?). A lookup that
       ends in a class body takes the getter that body has. */
    int og = class_def_is_module(nt, owner) ? q.grp[owner] : -1;
    int has_const_set = -1;
    for (int m = 0; (og >= 0 || in_included || of_object) && m < n0; m++) {
      if (!class_def_is_class(nt, m) || m == owner || q.grp[m] < 0 || scg_body_defines(nt, m, cname)) continue;
      int dg = -1;
      memset(seen, 0, (size_t)q.names.n);
      int r = scg_qual_lookup(nt, parent, &q, q.grp[m], cname, honor, seen, &dg);
      /* (`< Object` written out leads the lookup to Object's, which the path still does not reach) */
      const char *dn = of_object && r != 0 ? scg_const_name(nt, nt_ref(nt, q.head[dg], "constant_path")) : NULL;
      if (dn && sp_streq(dn, "Object")) r = 0;
      int in_module = r != 0 && class_def_is_module(nt, q.head[dg]);
      if (r > 0 && in_module) {
        /* const_get reads a private constant, which the path would not */
        int priv = scg_group_privatizes(nt, &q, dg, cname);
        int nh = dnode >= 0 ? scg_holders(nt, parent, &q, q.grp[m], cname, seen, hold, sizeof hold) : 0;
        if (dnode >= 0) scg_add_def_body(nt, m, cname, id, nh ? SCG_DEF_DEFINED_PATH : SCG_DEF_DEFINED_TRUE, nh ? hold : NULL, dname);
        else scg_add_def_body(nt, m, cname, id, SCG_DEF_READ, priv ? NULL : q.qn[q.head[dg]], mname);
        others = 1;
        continue;
      }
      if (!in_module && r != 0) continue;
      memset(seen, 0, (size_t)q.names.n);
      const char *mc = scg_const_name(nt, nt_ref(nt, m, "constant_path"));
      if (r == 0 && of_object ? mc && sp_streq(mc, "Object")
          : r == 0 && (og < 0 || !scg_qual_reaches(nt, parent, &q, q.grp[m], og, seen))) continue;
      /* (a const_set of the name, run on a class its text does not say --
         a hook's `base.const_set(:LABEL, x)`: the class's own constant,
         read by its path, which raises as the lookup would where it has
         not run) */
      if (r == 0 && dnode < 0 && q.qn[m]) {
        if (has_const_set < 0) has_const_set = scg_const_set_names(c, cname);
        if (has_const_set) {
          scg_add_def_body(nt, m, cname, id, SCG_DEF_READ, q.qn[m], mname);
          continue;
        }
      }
      int miss = r == 0 && listed && scg_calls_const_missing(nt, parent, &q, q.grp[m]);
      scg_add_def_body(nt, m, cname, id,
                       dnode >= 0 ? SCG_DEF_DEFINED_PATH : miss ? SCG_DEF_CONST_MISSING : SCG_DEF_RAISE_UNINIT,
                       NULL, dnode >= 0 ? dname : mname);
    }
    if (dnode >= 0) {
      int found = scg_ancestor_lookup(nt, &facts.ix, owner, cname, 1);
      int nh = found > 0 ? scg_holders(nt, parent, &q, q.grp[owner], cname, seen, hold, sizeof hold) : 0;
      scg_add_def_body(nt, owner, cname, id, found > 0 && !nh ? SCG_DEF_DEFINED_TRUE : SCG_DEF_DEFINED_PATH,
                       nh ? hold : found == 0 ? q.qn[owner] : NULL, dname);
      nt_node_reset_keep_loc(nt, dnode, "CallNode");
      if (cls_recv >= 0) nt_node_set_ref(nt, dnode, "receiver", cls_recv);
      nt_node_set_str(nt, dnode, "name", dname);
      nt_node_set_ref(nt, dnode, "arguments", -1);
      changed = 1;
      continue;
    }
    /* the method's own class answers through its lexical scope -- unless it
       leaves the name to its subclasses (an abstract `self::KEYBYTES`), where
       a reader of a constant defined nowhere would only raise. A name it
       inherits, from a superclass or an included module, is not one it
       leaves: the lookup finds it there. One whose nearest definition is
       private raises for `self::NAME`, while const_get reads it. */
    int found = scg_ancestor_lookup(nt, &facts.ix, owner, cname, honor);
    /* (a reopened builtin class's own constant, `self::EPSILON` in Float's: the builtin's, read by its path,
       where no class body of the program defines the name) */
    const char *own = cpath == 1 && dnode < 0 && !others && found <= 0 ? scg_const_name(nt, nt_ref(nt, owner, "constant_path")) : NULL;
    if (own && class_def_is_class(nt, owner) && is_builtin_class_name(own) &&
        builtin_scoped_const_type(c, -1, own, cname) != TY_UNKNOWN) {
      int root = fwd_new_node_like(nt, id, "ConstantPathNode");
      nt_node_set_str(nt, root, "name", own);
      nt_node_set_ref(nt, id, "parent", root);
      changed = 1;
      continue;
    }
    const char *holder = found < 0 ? scg_private_holder(nt, parent, &q, q.grp[owner], cname, seen) : NULL;
    /* a name the owner inherits is read where it is defined: the bare read
       in the owner's getter would take a constant of its lexical scope */
    const char *from = NULL;
    int inherits = 0;   /* a superclass's getter is the owner's too */
    /* (const_get with inherit off reads the name as before) */
    int ordered = eligible && !no_inherit && !top_only;
    if (ordered && found > 0 && q.grp[owner] >= 0 && !scg_body_defines(nt, owner, cname)) {
      int dg = -1;
      memset(seen, 0, (size_t)q.names.n);
      if (scg_qual_lookup(nt, parent, &q, q.grp[owner], cname, honor, seen, &dg) > 0 && dg != q.grp[owner]) {
        if (!class_def_is_module(nt, q.head[dg])) inherits = 1;
        else if (!scg_group_privatizes(nt, &q, dg, cname)) from = q.qn[q.head[dg]];
      }
    }
    /* (const_get asks Object last, never the lexical scope) */
    if (ordered && !cpath && found == 0 && const_name_resolves_top_level(c, cname)) from = "Object";
    /* (a name the program binds only at the top level, which a path through a class or module does not
       reach: the reader reads it by the class's own path, `::Pipe::T`, which raises where the lexical read
       would find the top-level one -- where no builtin holds the name, which a builtin ancestor, Math's PI,
       could answer. The reader has a name of its own: const_get does reach the top level, by the other) */
    /* (a `self::` miss goes to the class's const_missing) */
    if (listed && found == 0 && scg_calls_const_missing(nt, parent, &q, q.grp[owner]))
      scg_add_def_body(nt, owner, cname, id, SCG_DEF_CONST_MISSING, NULL, mname);
    else if (cpath && !others && found == 0 && q.qn[owner] && scg_bound_only_toplevel(nt, parent, cname, n0) &&
        builtin_owners_of_const(c, cname, bo, bt, 1, &brt) == 0 && !is_builtin_toplevel_const(cname)) {
      snprintf(mname, sizeof mname, "__spinel_cgt_%s", cname);
      scg_add_def_body(nt, owner, cname, id, SCG_DEF_READ, q.qn[owner], mname);
    }
    else if (from) scg_add_def_body(nt, owner, cname, id, SCG_DEF_READ, from, mname);
    else if (inherits) { }
    else if (found > 0 || (!others && found == 0))
      scg_add_def_body(nt, owner, cname, id, SCG_DEF_READ,
                       unsure && found > 0 ? scg_unsure_path(nt, parent, &q, owner, cname, seen, hold, sizeof hold) : NULL, mname);
    else scg_add_def_body(nt, owner, cname, id, holder ? SCG_DEF_RAISE_PRIVATE : SCG_DEF_RAISE_UNINIT, holder, mname);
    if (cpath) {
      nt_node_reset_keep_loc(nt, id, "CallNode");
      if (cls_recv >= 0) nt_node_set_ref(nt, id, "receiver", cls_recv);
    }
    nt_node_set_str(nt, id, "name", mname);
    nt_node_set_ref(nt, id, "arguments", -1);
    changed = 1;
  }
  if (parent) { scg_qual_free(&q, n0); comp_thaw_top_level_names(); }
  sp_strset_free_refs(&unlisted);
  free(seen);
  scg_facts_free(&facts);
  free(parent);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}


/* `k.const_get(:NAME)` with a class in k, NAME held by two or more class bodies and not at the top level: the
   read `k::NAME`, which asks the class at run time (the literal rule has no one constant to fold to). A name
   the program makes private keeps const_get, which reads it, as does a program with a const_get or a
   method_missing of its own. An arm of a computed name stays a call. */
int desugar_held_const_get(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (an_calls_named_first(c, "const_get") < 0) return 0;
  for (int s = 0; s < c->nscopes; s++)
    if (c->scopes[s].name &&
        (sp_streq(c->scopes[s].name, "const_get") || sp_streq(c->scopes[s].name, "method_missing"))) return 0;
  int n0 = nt->count, changed = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (id >= n0) break;
    if (!nt_str(nt, id, "name") || !sp_streq(nt_str(nt, id, "name"), "const_get") ||
        nt_int(nt, id, "dyn_arm", 0)) continue;
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode || nt_is_const_ref_kind(nt_kind(nt, recv)) ||
        nt_ref(nt, id, "block") >= 0 || nt_safe_nav(nt, id)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (an != 1) continue;
    const char *cname = sym_or_str_literal(nt, av[0]);
    if (!cname || cname[0] < 'A' || cname[0] > 'Z' || strstr(cname, "::") || scg_any_privatizes(nt, cname, n0) ||
            is_builtin_toplevel_const(cname)) continue;
    int held = 0;
    NT_FOREACH_KIND(nt, NK_ClassNode, m) {
      if (m >= n0 || held >= 2) break;
      if (scg_body_defines(nt, m, cname)) held++;
    }
    NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
      if (m >= n0 || held >= 2) break;
      if (scg_body_defines(nt, m, cname)) held++;
    }
    if (held < 2) continue;
    const int *parent = nt_parents_pin(nt);
    int top = 0;
    static const NodeKind top_kinds[4] = { NK_ConstantWriteNode, NK_ConstantTargetNode, NK_ClassNode, NK_ModuleNode };
    for (int ki = 0; ki < 4 && !top; ki++) {
      NT_FOREACH_KIND(nt, top_kinds[ki], m) {
        if (m >= n0 || top) break;
        NodeKind mk = top_kinds[ki];
        int cp = nt_is_class_or_mod_kind(mk) ? nt_ref(nt, m, "constant_path") : -1;
        const char *wn = mk == NK_ConstantWriteNode || mk == NK_ConstantTargetNode ? nt_str(nt, m, "name")
                       : cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
        if (!wn || !sp_streq(wn, cname)) continue;
        int p = parent[m];
        while (p >= 0 && !class_def_opens_frame(nt, p)) p = parent[p];
        top = p < 0;
      }
    }
    nt_parents_unpin(nt);
    if (top) continue;
    nt_node_reset_keep_loc(nt, id, "ConstantPathNode");
    nt_node_set_str(nt, id, "name", cname);
    nt_node_set_ref(nt, id, "parent", recv);
    nt_node_set_int(nt, recv, "held_get", 1);
    changed = 1;
  }
  return changed;
}

/* The name of the constant that holds the class a block defines
   (`Color = Data.define(:red) do ... end`, `Pair = Struct.new(:left) do ... end`),
   or NULL when the block is none. */
static const char *holder_block_name(const NodeTable *nt, const int *parent, int block) {
  int call = parent[block];
  if (call < 0 || nt_kind(nt, call) != NK_CallNode || nt_ref(nt, call, "block") != block) return NULL;
  if (!class_def_is_record_call(nt, call)) return NULL;
  int write = parent[call];
  if (write < 0 || nt_kind(nt, write) != NK_ConstantWriteNode || nt_ref(nt, write, "value") != call) return NULL;
  return nt_str(nt, write, "name");
}

/* How many writes of a constant named `name` the program has: bare writes,
   and `Owner::NAME = v` path writes. */
static int constant_write_count(const NodeTable *nt, const char *name) {
  int count = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
    const char *written = nt_str(nt, id, "name");
    if (written && sp_streq(written, name)) count++;
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, id) {
    int target = nt_ref(nt, id, "target");
    const char *written = target >= 0 ? nt_str(nt, target, "name") : NULL;
    if (written && sp_streq(written, name)) count++;
  }
  return count;
}

/* Does the class named `cls` inherit from `holder`, however many classes
   lie between? A superclass that is no plain constant counts as yes. */
static int class_descends_from(const NodeTable *nt, const char *cls, const char *holder, int depth) {
  if (depth > 16) return 1;
  for (int id = 0; id < nt->count; id++) {
    if (!class_def_is_class(nt, id)) continue;
    const char *name = class_def_name(nt, id);
    if (!name || !sp_streq(name, cls)) continue;
    int superclass = class_def_super(nt, id);
    if (superclass < 0) continue;
    if (nt_kind(nt, superclass) != NK_ConstantReadNode) return 1;
    const char *superclass_name = nt_str(nt, superclass, "name");
    if (!superclass_name) return 1;
    if (sp_streq(superclass_name, holder) || class_descends_from(nt, superclass_name, holder, depth + 1)) return 1;
  }
  return 0;
}

/* Does a class that inherits from `holder` write a constant named `name` in
   its body? A read through the class value must then find that constant, which
   the constant qualifier and the rewrite below both leave alone. */
static int holder_subclass_defines(const NodeTable *nt, const char *holder, const char *name) {
  for (int id = 0; id < nt->count; id++) {
    if (!class_def_is_class(nt, id)) continue;
    const char *class_name = class_def_name(nt, id);
    if (class_name && scg_body_defines(nt, id, name) && class_descends_from(nt, class_name, holder, 0)) return 1;
  }
  return 0;
}

/* `self.class::NAME` in an instance method, and `self::NAME` in a class
   method, of a block that defines a Struct or Data class: the class is the
   constant that holds it, so the read is `Holder::NAME`. desugar_self_const_get
   knows only `class` and `module` bodies as the owner. Only for a NAME that
   the program writes more than once: the constant qualifier keys those
   writes apart, and a read through the class value then finds none of them.
   Not when a subclass of the holder writes NAME: its own value must win. */
int desugar_holder_block_self_const(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int original_count = nt->count, changed = 0;
  NT_FOREACH_KIND(nt, NK_ConstantPathNode, id) {
    if (id >= original_count) break;
    int path_parent = nt_ref(nt, id, "parent");
    if (path_parent < 0) continue;
    int class_call = 0;
    if (scg_is_self_class_call(nt, path_parent)) class_call = 1;
    else if (nt_kind(nt, path_parent) != NK_SelfNode) continue;
    const char *constant_name = nt_str(nt, id, "name");
    if (!constant_name || constant_write_count(nt, constant_name) < 2) continue;
    const int *parent = nt_parents_pin(nt);
    const char *holder = NULL;
    int def = parent[id];
    while (def >= 0 && nt_kind(nt, def) != NK_DefNode) {
      NodeKind kind = nt_kind(nt, def);
      if (class_def_opens_frame(nt, def) || kind == NK_SingletonClassNode || kind == NK_BlockNode) { def = -1; break; }
      def = parent[def];
    }
    if (def >= 0) {
      int receiver = nt_ref(nt, def, "receiver");
      int class_method = receiver >= 0 && nt_kind(nt, receiver) == NK_SelfNode;
      if (!(class_call ? class_method : !class_method)) {
        int block = parent[def];
        while (block >= 0 && nt_kind(nt, block) != NK_BlockNode) {
          NodeKind kind = nt_kind(nt, block);
          if (class_def_opens_frame(nt, block) || kind == NK_SingletonClassNode || kind == NK_DefNode) { block = -1; break; }
          block = parent[block];
        }
        if (block >= 0) holder = holder_block_name(nt, parent, block);
      }
    }
    nt_parents_unpin(nt);
    if (!holder || holder_subclass_defines(nt, holder, constant_name)) continue;
    int holder_read = nt_new_node(nt, "ConstantReadNode");
    if (holder_read < 0) continue;
    nt_node_set_str(nt, holder_read, "name", holder);
    comp_grow_node_arrays(c);
    c->nscope[holder_read] = c->nscope[id];
    nt_node_set_ref(nt, id, "parent", holder_read);
    changed = 1;
  }
  return changed;
}

/* ---- const_defined? with a name known only at run time ----
 *
 * A module's constants are all known when the program is compiled, so a name
 * computed at run time (`Archive.const_defined?("COMPRESSION_#{c.upcase}")`)
 * is a lookup into a table of them. Each module whose const_defined? is
 * called that way gets
 *
 *   def self.__const_defined__(n) = {"A" => A, ...}.key?(n.to_s)
 *
 * built from the constants its bodies assign and the classes and modules
 * they define, and the call is renamed to it; a name outside the table
 * answers false. (A const_get with such a name takes the arms of
 * desugar_dynamic_const_get_arms, which read a path as well.) */
/* Append CN to the table's names unless it is already in SEEN. */
static void cg_add_name(const char *cn, ANameHash *seen, char ***names, int *nn, int *cap) {
  if (anh_has(seen, cn)) return;
  SP_VEC_ENSURE(*names, *cap, *nn + 1, 32);
  char *dup = sp_xstrdup(cn);
  (*names)[(*nn)++] = dup;
  anh_add(seen, dup);
}
/* The leaf a path (`A::B`) names under module MN, or NULL when PATH is no
   path or its parent names another module. */
static const char *cg_path_leaf_under(const NodeTable *nt, int path, const char *mn) {
  if (path < 0 || nt_kind(nt, path) != NK_ConstantPathNode) return NULL;
  int par = nt_ref(nt, path, "parent");
  const char *pn = par >= 0 ? nt_str(nt, par, "name") : NULL;
  return pn && sp_streq(pn, mn) ? nt_str(nt, path, "name") : NULL;
}
void cg_collect(const NodeTable *nt, const char *mn, int n0, char ***names, int *nn, int *cap) {
  ANameHash seen = {0};
  for (int q = 0; q < *nn; q++) anh_add(&seen, (*names)[q]);
  for (int m = 0; m < n0; m++) {
    if (!class_def_opens_cref(nt, m)) continue;
    const char *nm = class_def_name(nt, m);
    if (!nm || !sp_streq(nm, mn)) continue;
    int body = class_def_body(nt, m);
    int n = 0; const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int k = 0; k < n; k++) {
      NodeKind sk = nt_kind(nt, st[k]);
      const char *cn = NULL;
      if (sk == NK_ConstantWriteNode || sk == NK_ConstantOrWriteNode) cn = nt_str(nt, st[k], "name");
      else if (class_def_is_class(nt, st[k]) || class_def_is_module(nt, st[k])) {
        int ccp = nt_ref(nt, st[k], "constant_path");
        /* a path header (`class Other::B`) defines a constant of the module
           its path names, which the pass below gives to that module */
        cn = ccp >= 0 && nt_kind(nt, ccp) != NK_ConstantPathNode ? nt_str(nt, ccp, "name") : NULL;
      }
      if (cn) cg_add_name(cn, &seen, names, nn, cap);
    }
  }
  /* ... and those written through a path from outside its body: a `class
     M::B` / `module M::B` anywhere, and a top-level `M::X = v` */
  for (int m = 0; m < n0; m++) {
    const char *cn = NULL;
    if (class_def_is_module(nt, m) || class_def_is_class(nt, m)) cn = cg_path_leaf_under(nt, nt_ref(nt, m, "constant_path"), mn);
    if (cn) cg_add_name(cn, &seen, names, nn, cap);
  }
  for (int r = 0; r < nt_nroots(nt); r++) {   /* each file's top level */
    int top = nt_root(nt, r) >= 0 ? nt_ref(nt, nt_root(nt, r), "statements") : -1;
    int sn = 0; const int *ts = top >= 0 ? nt_arr(nt, top, "body", &sn) : NULL;
    for (int k = 0; k < sn; k++) {
      const char *cn = nt_kind(nt, ts[k]) == NK_ConstantPathWriteNode
                     ? cg_path_leaf_under(nt, nt_ref(nt, ts[k], "target"), mn) : NULL;
      if (cn) cg_add_name(cn, &seen, names, nn, cap);
    }
  }
  anh_free(&seen);
}

/* The same names for the module group G of Q (qualified), when the
   receiver resolves to one: the constants the bodies of G's nodes assign,
   the classes and modules whose qualified name is one segment under G's
   (a nested header, or `class G::B` anywhere), and a top-level `G::X = v`
   whose path resolves to G. Another module of the same leaf (`Other::M`)
   is not G, and its constants are not G's. */
void cg_collect_qual(const NodeTable *nt, const int *parent, const ScgQual *q, int g, int n0,
                            char ***names, int *nn, int *cap) {
  ANameHash seen = {0};
  for (int qi = 0; qi < *nn; qi++) anh_add(&seen, (*names)[qi]);
  const char *qg = q->names.key[g];
  size_t ql = strlen(qg);
  for (int m = q->head[g]; m >= 0; m = q->next[m]) {
    int body = nt_ref(nt, m, "body");
    int n = 0; const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int k = 0; k < n; k++) {
      NodeKind sk = nt_kind(nt, st[k]);
      if (sk == NK_ConstantWriteNode || sk == NK_ConstantOrWriteNode) {
        const char *cn = nt_str(nt, st[k], "name");
        if (cn) cg_add_name(cn, &seen, names, nn, cap);
      }
    }
  }
  for (int m = 0; m < n0; m++) {
    if (!class_def_opens_cref(nt, m) || !q->qn[m]) continue;
    const char *x = q->qn[m];
    if (strncmp(x, qg, ql) || x[ql] != ':' || x[ql + 1] != ':' || strstr(x + ql + 2, "::")) continue;
    cg_add_name(x + ql + 2, &seen, names, nn, cap);
  }
  for (int r = 0; r < nt_nroots(nt); r++) {   /* each file's top level */
    int top = nt_root(nt, r) >= 0 ? nt_ref(nt, nt_root(nt, r), "statements") : -1;
    int sn = 0; const int *ts = top >= 0 ? nt_arr(nt, top, "body", &sn) : NULL;
    for (int k = 0; k < sn; k++) {
      if (nt_kind(nt, ts[k]) != NK_ConstantPathWriteNode) continue;
      int tg = nt_ref(nt, ts[k], "target");
      int par = tg >= 0 && nt_kind(nt, tg) == NK_ConstantPathNode ? nt_ref(nt, tg, "parent") : -1;
      const char *cn = tg >= 0 ? nt_str(nt, tg, "name") : NULL;
      if (par >= 0 && cn && scg_qual_resolve(nt, parent, q, -1, par) == g) cg_add_name(cn, &seen, names, nn, cap);
    }
  }
  anh_free(&seen);
}

/* Whether class header CLS (a ClassNode) descends from BasicObject: its
   superclass, followed by leaf name through the program's class headers.
   A loose match only drops the Object fallback, as before. */
int cg_blank_slate(const NodeTable *nt, int n0, int cls, int depth) {
  if (depth > 16 || cls < 0 || nt_kind(nt, cls) != NK_ClassNode) return 0;
  int sup = nt_ref(nt, cls, "superclass");
  if (sup < 0) return 0;
  NodeKind sk = nt_kind(nt, sup);
  if (!nt_is_const_ref_kind(sk)) return 0;
  const char *sn = nt_str(nt, sup, "name");
  if (!sn) return 0;
  if (sp_streq(sn, "BasicObject")) return 1;
  for (int m = 0; m < n0; m++) {
    if (m == cls || nt_kind(nt, m) != NK_ClassNode) continue;
    const char *bn = class_def_name(nt, m);
    if (bn && sp_streq(bn, sn) && cg_blank_slate(nt, n0, m, depth + 1)) return 1;
  }
  return 0;
}

/* Build `(__cg_t = {}; __cg_t["X"] = X if defined?(X); ...; __cg_t)`. */
static int cg_def_build_table(NodeTable *nt, int like, int hash, char **names, int nn) {
  int tw = dc_lvar_write(nt, like, "__cg_t", hash, 1);
  int *tst = sp_xmalloc(sizeof(int) * (size_t)(nn + 2));
  int tn = 0;
  tst[tn++] = tw;
  for (int i = 0; i < nn; i++) {
    int cr = dc_const_read(nt, like, names[i]);
    int dn = fwd_new_node_like(nt, like, "DefinedNode");
    nt_node_set_ref(nt, dn, "value", dc_const_read(nt, like, names[i]));
    int ks = nt_new_frozen_str_like(nt, like, names[i]);
    int av[2] = { ks, cr };
    int tr = dc_lvar_read(nt, like, "__cg_t", 1);
    int as = dc_call(nt, like, tr, "[]=", av, 2);
    int ifn = fwd_new_node_like(nt, like, "IfNode");
    nt_node_set_ref(nt, ifn, "predicate", dn);
    nt_node_set_ref(nt, ifn, "statements", dc_stmts1(nt, like, as));
    tst[tn++] = ifn;
  }
  tst[tn++] = dc_lvar_read(nt, like, "__cg_t", 1);
  int table = fwd_new_node_like(nt, like, "ParenthesesNode");
  nt_node_set_ref(nt, table, "body", dc_stmts(nt, like, tst, tn));
  free(tst);
  return table;
}

/* Build `Object.const_defined?(arg)`. */
static int cg_def_obj_const_defined(NodeTable *nt, int like, int arg) {
  int obj = dc_const_read(nt, like, "Object");
  return dc_call1(nt, like, obj, "const_defined?", arg);
}

/* Build `raise NameError, prefix + __cg_k unless pred`. */
static int cg_def_raise_name_error_unless(NodeTable *nt, int like, int pred, const char *prefix) {
  int ps = nt_new_frozen_str_like(nt, like, prefix);
  int kr = dc_lvar_read(nt, like, "__cg_k", 1);
  int cat = dc_call1(nt, like, ps, "+", kr);
  int ne = dc_const_read(nt, like, "NameError");
  int rav[2] = { ne, cat };
  int rc = dc_call(nt, like, -1, "raise", rav, 2);
  int unl = fwd_new_node_like(nt, like, "UnlessNode");
  nt_node_set_ref(nt, unl, "predicate", pred);
  nt_node_set_ref(nt, unl, "statements", dc_stmts1(nt, like, rc));
  return unl;
}

/* const_defined? with inherit looks at Object's constants too, as CRuby's
   lookup does for a module or a class, and a path (`Inner::Z`) starts at the
   module (`rbn`, its Ruby name):
     {...}.key?(__cg_n.to_s) ||
       (__cg_i && !__cg_n.to_s.start_with?(":") &&
        (Object.const_defined?(__cg_n.to_s) || Object.const_defined?("Mod::" + __cg_n.to_s))) */
static int cg_def_const_defined_body(NodeTable *nt, int like, int call, const char *rbn) {
  int nr0 = dc_lvar_read(nt, like, "__cg_n", 1);
  int ts0 = dc_call0(nt, like, nr0, "to_s");
  int oc = cg_def_obj_const_defined(nt, like, ts0);
  nt_node_set_int(nt, oc, "cg_miss_self", 1);   /* (a wrong name's NameError#receiver is self, not Object) */
  int nr1 = dc_lvar_read(nt, like, "__cg_n", 1);
  int sws = dc_call0(nt, like, nr1, "to_s");
  int col = nt_new_frozen_str_like(nt, like, ":");
  int sw = dc_call1(nt, like, sws, "start_with?", col);
  int nsw = dc_call0(nt, like, sw, "!");
  int gate = fwd_new_node_like(nt, like, "AndNode");
  nt_node_set_ref(nt, gate, "left", dc_lvar_read(nt, like, "__cg_i", 1));
  nt_node_set_ref(nt, gate, "right", nsw);
  int an = fwd_new_node_like(nt, like, "AndNode");
  nt_node_set_ref(nt, an, "left", gate);
  nt_node_set_ref(nt, an, "right", oc);
  if (rbn) {
    SP_NAME(pre);
    int ps = nt_new_frozen_str_like(nt, like, sp_namef(&pre, "%s::", rbn));
    int nr2 = dc_lvar_read(nt, like, "__cg_n", 1);
    int ts2 = dc_call0(nt, like, nr2, "to_s");
    int cat = dc_call1(nt, like, ps, "+", ts2);
    int pc = cg_def_obj_const_defined(nt, like, cat);
    int por = fwd_new_node_like(nt, like, "OrNode");
    nt_node_set_ref(nt, por, "left", oc);
    nt_node_set_ref(nt, por, "right", pc);
    nt_node_set_ref(nt, an, "right", por);
  }
  int orn = fwd_new_node_like(nt, like, "OrNode");
  nt_node_set_ref(nt, orn, "left", call);
  nt_node_set_ref(nt, orn, "right", an);
  return orn;
}

/* const_get of a name outside the table is CRuby's NameError:
     __cg_h = {...}; __cg_k = __cg_n.to_s
     raise NameError, "wrong constant name " + __cg_k unless __cg_k[0].between?("A", "Z")
     raise NameError, "uninitialized constant Mod::" + __cg_k unless __cg_h.key?(__cg_k)
     __cg_h[__cg_k] */
static void cg_def_const_get_body(NodeTable *nt, int like, int body, int call, int args, int table, int ts,
                                  const char *mod) {
  int wh = dc_lvar_write(nt, like, "__cg_h", table, 1);
  int wk = dc_lvar_write(nt, like, "__cg_k", ts, 1);
  int hr = dc_lvar_read(nt, like, "__cg_h", 1);
  int kr0 = dc_lvar_read(nt, like, "__cg_k", 1);
  int kq = dc_call1(nt, like, hr, "key?", kr0);
  SP_NAME(msg);
  int unl = cg_def_raise_name_error_unless(nt, like, kq, sp_namef(&msg, "uninitialized constant %s::", mod));
  int i0 = fwd_new_node_like(nt, like, "IntegerNode");
  nt_node_set_int(nt, i0, "value", 0);
  int kr1 = dc_lvar_read(nt, like, "__cg_k", 1);
  int c0 = dc_call1(nt, like, kr1, "[]", i0);
  int ba = nt_new_frozen_str_like(nt, like, "A");
  int bz = nt_new_frozen_str_like(nt, like, "Z");
  int bwv[2] = { ba, bz };
  int bw = dc_call(nt, like, c0, "between?", bwv, 2);
  int unl2 = cg_def_raise_name_error_unless(nt, like, bw, "wrong constant name ");
  int kr = dc_lvar_read(nt, like, "__cg_k", 1);
  nt_node_set_arr(nt, args, "arguments", &kr, 1);
  nt_node_set_ref(nt, call, "receiver", dc_lvar_read(nt, like, "__cg_h", 1));
  int stmts[5] = { wh, wk, unl2, unl, call };
  nt_node_set_arr(nt, body, "body", stmts, 5);
}

/* def self.<mname>(__cg_n) = {<table>}.<op>(__cg_n.to_s) */
int cg_def(NodeTable *nt, int like, const char *mname, const char *op,
           char **names, int nn, const char *mod, const char *rbn, int plain) {
  int def = fwd_new_node_like(nt, like, "DefNode");
  int self = fwd_new_node_like(nt, like, "SelfNode");
  int ps = fwd_new_node_like(nt, like, "ParametersNode");
  int rq = fwd_new_node_like(nt, like, "RequiredParameterNode");
  int body = fwd_new_node_like(nt, like, "StatementsNode");
  int hash = fwd_new_node_like(nt, like, "HashNode");
  int call = fwd_new_node_like(nt, like, "CallNode");
  int args = fwd_new_node_like(nt, like, "ArgumentsNode");
  int ts = fwd_new_node_like(nt, like, "CallNode");
  if (def < 0 || self < 0 || ps < 0 || rq < 0 || body < 0 || hash < 0 || call < 0 || args < 0 || ts < 0) return -1;
  int table = cg_def_build_table(nt, like, hash, names, nn);
  nt_node_set_str(nt, rq, "name", "__cg_n");
  nt_node_set_arr(nt, ps, "requireds", &rq, 1);
  nt_node_set_str(nt, ts, "name", "to_s");
  nt_node_set_ref(nt, ts, "receiver", dc_lvar_read(nt, like, "__cg_n", 1));
  nt_node_set_arr(nt, args, "arguments", &ts, 1);
  nt_node_set_str(nt, call, "name", op);
  nt_node_set_ref(nt, call, "receiver", table);
  nt_node_set_ref(nt, call, "arguments", args);
  if (!sp_streq(op, "[]") && !mod) {
    /* the inherit argument (optional, read by the fallback below) */
    int opt = fwd_new_node_like(nt, like, "OptionalParameterNode");
    nt_node_set_str(nt, opt, "name", "__cg_i");
    nt_node_set_ref(nt, opt, "value", fwd_new_node_like(nt, like, "TrueNode"));
    nt_node_set_arr(nt, ps, "optionals", &opt, 1);
  }
  if (!sp_streq(op, "[]") && !mod && !plain) {
    int orn = cg_def_const_defined_body(nt, like, call, rbn);
    nt_node_set_arr(nt, body, "body", &orn, 1);
  }
  else if (!sp_streq(op, "[]") || !mod) nt_node_set_arr(nt, body, "body", &call, 1);
  else cg_def_const_get_body(nt, like, body, call, args, table, ts, mod);
  nt_node_set_str(nt, def, "name", mname);
  nt_node_set_ref(nt, def, "receiver", self);
  nt_node_set_ref(nt, def, "parameters", ps);
  nt_node_set_ref(nt, def, "body", body);
  return def;
}
