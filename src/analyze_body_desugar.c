/* analyze_body_desugar.c -- pre-fixpoint class-body, record-builder, mixin-unroll,
 * and operand/wrapper AST lowering passes, split out of analyze.c. */
#include <assert.h>
#include "analyze_body_desugar.h"
#include "builtin_names.h"
#include "method_table_check.h"
#include "sp_strtab.h"

/* See analyze.h. */
int def_params_all_optional(const NodeTable *nt, int pn) {
  if (pn < 0) return 1;
  int n = 0;
  nt_arr(nt, pn, "requireds", &n);
  if (n) return 0;
  nt_arr(nt, pn, "posts", &n);
  if (n) return 0;
  const int *kws = nt_arr(nt, pn, "keywords", &n);
  for (int k = 0; k < n; k++)
    if (nt_kind(nt, kws[k]) == NK_RequiredKeywordParameterNode) return 0;
  return 1;
}

/* `def inspect(indent = 0)` / `def to_s(fmt = nil)`: the runtime asks for
   the String with no argument (`p obj`, `puts obj`, "#{obj}", an element of
   an inspected Array), and the method's C function takes its parameters.
   Those callers passed none -- the C did not compile -- or, finding a
   method with parameters, rendered the default form instead. Each such def
   in a class or module body gets a sibling, `__noarg inspect` (or
   `__noarg to_s`): `= inspect`, a plain call whose defaults bind as any other
   call's, and the runtime's callers call that (display_method_scope). The
   space keeps the name out of the program's reach, as `__inc` does: no
   `def` the program writes is taken for it. */
/* The names an `alias new old` or `alias_method :new, :old` statement s
   binds (NULL when it is neither, or a name is not written out). */
static void noarg_alias_names(const NodeTable *nt, int s, const char **nw, const char **od) {
  *nw = *od = NULL;
  if (nt_kind(nt, s) == NK_AliasMethodNode) {
    int nn = nt_ref(nt, s, "new_name"), on = nt_ref(nt, s, "old_name");
    *nw = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    *od = on >= 0 ? nt_str(nt, on, "value") : NULL;
  }
  else if (nt_kind(nt, s) == NK_CallNode && nt_ref(nt, s, "receiver") < 0 &&
           nt_name_is(nt, s, SYM_ALIAS_METHOD)) {
    int ac; const int *av = nt_call_args(nt, s, &ac);
    for (int i = 0; ac == 2 && i < 2; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      const char *v = k == NK_SymbolNode ? nt_str(nt, av[i], "value") : NULL;
      if (k == NK_StringNode) v = nt_str(nt, av[i], "unescaped") ? nt_str(nt, av[i], "unescaped") : nt_str(nt, av[i], "content");
      if (i == 0) *nw = v;
      else *od = v;
    }
  }
}
/* The key of the link from a def to the `__noarg` sibling made for its display under name dn: a node int, 1 + the
   sibling's DefNode, on the def (and on the alias statement that displays it under dn) */
static void noarg_link_key(const char *dn, char *key, size_t n) {
  int w = snprintf(key, n, "noarg %s", dn);
  assert(w >= 0 && (size_t)w < n);   /* (dn is a display name, is_noarg_display_name) */
}
/* The name of the `__noarg` sibling made for the display under name dn */
static void noarg_sibling_name(const char *dn, char *sn, size_t n) {
  int w = snprintf(sn, n, "__noarg %s", dn);
  assert(w >= 0 && (size_t)w < n);
}
/* Is the statement d a `def inspect(..)` / `def to_s(..)` that takes no
   argument it must be given, and has parameters to default? An
   `alias to_s m` (or `alias_method :to_s, :m`) of such a `def m(..)` earlier
   in the same body is one too: the display calls the aliased method by its
   new name. Answers "to_s" or "inspect", or NULL; *src, when given, the
   def the display runs (the aliased one for an alias). */
static const char *noarg_display_def(const NodeTable *nt, const LowerCtx *lc, int d, int *src) {
  const char *dn = NULL;
  int pn = -1, at = lower_stmt_at(nt, lc, d), bn = 0, sd = d;
  const int *bb = nt_arr(nt, lc->body, "body", &bn);
  if (nt_kind(nt, d) == NK_DefNode) {
    if (nt_ref(nt, d, "receiver") >= 0) return NULL;
    dn = nt_str(nt, d, "name");
    pn = nt_ref(nt, d, "parameters");
  }
  else {
    const char *od = NULL;
    noarg_alias_names(nt, d, &dn, &od);
    if (!od || !dn) return NULL;
    /* the last def of the old name ahead of the alias is the one it copies */
    for (int k = at - 1; k >= 0 && pn < 0; k--)
      if (nt_kind(nt, bb[k]) == NK_DefNode && nt_ref(nt, bb[k], "receiver") < 0 &&
          nt_str(nt, bb[k], "name") && sp_streq(nt_str(nt, bb[k], "name"), od)) {
        pn = nt_ref(nt, bb[k], "parameters");
        if (pn < 0) return NULL;
        sd = bb[k];
      }
  }
  if (!(is_noarg_display_name(dn) && pn >= 0 && def_params_all_optional(nt, pn))) return NULL;
  /* the statement links its sibling already: it has been through */
  char key[32];
  noarg_link_key(dn, key, sizeof key);
  if (nt_int(nt, d, key, 0)) return NULL;
  if (src) *src = sd;
  return sp_streq(dn, "to_s") ? "to_s" : "inspect";
}
/* See analyze_internal.h. */
int noarg_display_wrapper(Compiler *c, int cls, int mi, const char *name, int *dc) {
  const NodeTable *nt = c->nt;
  int d = mi >= 0 && is_noarg_display_name(name) ? c->scopes[mi].def_node : -1;
  char key[32];
  if (d < 0) return -1;
  noarg_link_key(name, key, sizeof key);
  int sib = (int)nt_int(nt, d, key, 0) - 1;
  const char *sn = sib >= 0 ? nt_str(nt, sib, "name") : NULL;
  if (!sn) return -1;
  /* (cls's own version of it: a module's def runs as the copy the class that mixes it in has) */
  int w = cls >= 0 ? comp_method_version(c, cls, sn, 0, sib, dc) : -1;
  if (w < 0 && (w = elab_def_scope_of(c, sib)) > 0 && dc) *dc = c->scopes[w].class_id;
  return w > 0 ? w : -1;
}
/* See analyze_internal.h. */
void noarg_link_singleton_defs(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  mtab_enter(c);   /* (construction: the link names the sibling the class's table holds) */
  for (int i = 1; i < c->nscopes; i++) {
    const Scope *s = &c->scopes[i];
    int cls = s->class_id, def = s->def_node;
    const char *dn = def >= 0 && nt_kind(nt, def) == NK_DefNode ? nt_str(nt, def, "name") : NULL;
    if (!is_noarg_display_name(dn) || s->is_cmethod || s->nparams == 0 || cls < 0 || !c->classes[cls].is_singleton_of ||
        c->classes[cls].parent < 0) continue;
    char key[32], sn[32];
    noarg_link_key(dn, key, sizeof key);
    if (nt_int(nt, def, key, 0)) continue;
    noarg_sibling_name(dn, sn, sizeof sn);
    int w = comp_method_in_chain(c, c->classes[cls].parent, sn, NULL);
    if (w >= 0 && c->scopes[w].def_node >= 0) nt_node_set_int(nt, def, key, c->scopes[w].def_node + 1);
  }
  mtab_leave(c);
}
int desugar_noarg_display_wrappers_left(Compiler *c, LowerCtx *lc, int id) {
  return noarg_display_def(c->nt, lc, id, NULL) != NULL;
}
int desugar_noarg_display_wrappers_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int d = id, src = -1;
  const char *dn = noarg_display_def(nt, lc, d, &src);
  if (!dn) return 0;
  int to_s = sp_streq(dn, "to_s");
  long long line = nt_int(nt, d, "node_line", 0), file = nt_int(nt, d, "node_file", 0);
  int call = nt_new_node(nt, "CallNode");
  int st = nt_new_node(nt, "StatementsNode");
  int def = nt_new_node(nt, "DefNode");
  if (call < 0 || st < 0 || def < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  nt_node_set_str(nt, call, "name", to_s ? "to_s" : "inspect");
  nt_node_set_ref(nt, call, "receiver", -1);
  nt_node_set_ref(nt, call, "arguments", -1);
  nt_node_set_ref(nt, call, "block", -1);
  nt_node_set_arr(nt, st, "body", &call, 1);
  char sn[32];
  noarg_sibling_name(dn, sn, sizeof sn);
  nt_node_set_str(nt, def, "name", sn);
  nt_node_set_ref(nt, def, "receiver", -1);
  nt_node_set_ref(nt, def, "parameters", -1);
  nt_node_set_ref(nt, def, "body", st);
  int ln[3] = { call, st, def };
  for (int j = 0; j < 3 && line > 0; j++) {
    nt_node_set_int(nt, ln[j], "node_line", line);
    nt_node_set_int(nt, ln[j], "node_file", file);
  }
  /* the def the display runs and the statement that makes it link the sibling (noarg_display_wrapper), which follows
     the statement */
  char key[32];
  noarg_link_key(dn, key, sizeof key);
  nt_node_set_int(nt, src, key, def + 1);
  nt_node_set_int(nt, d, key, def + 1);
  int at = lower_stmt_at(nt, lc, id), bn = 0;
  const int *bb = nt_arr(nt, lc->body, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  memcpy(nb, bb, sizeof(int) * (size_t)(at + 1));
  nb[at + 1] = def;
  memcpy(nb + at + 2, bb + at + 1, sizeof(int) * (size_t)(bn - at - 1));
  nt_node_set_arr(nt, lc->body, "body", nb, bn + 1);
  free(nb);
  return 1;
}

/* `K.instance_method(:x).bind_call(obj)` where K answers x by an attr
   reader or writer: the bind_call's arms call the method of the class the
   name binds (class_value_bind_call_target), and a generated accessor has
   none, so the call raised NameError. Each `attr_reader :x` (or another
   attribute declaration, is_attr_decl_reader) of a class or module body
   whose name such an `instance_method(:x)` (or `:x=`) names gets a sibling,
   `def __bind x = @x` (`def __bind x=(v) = @x = v`), that the arms call. The
   space keeps the name out of the program's reach, as `__noarg` does. */
int desugar_bind_attr_helpers_gate(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  for (int bc = 0; bc < lc->n0; bc++) {
    if (nt_kind(nt, bc) != NK_CallNode || !nt_name_is(nt, bc, SYM_BIND_CALL)) continue;
    int id = nt_ref(nt, bc, "receiver");
    if (id < 0 || nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_INSTANCE_METHOD)) continue;
    if (!method_sym_arg(c, id)) continue;
    if ((lc->nids & (lc->nids + 1)) == 0 || !lc->ids) {
      lc->ids = sp_xrealloc(lc->ids, sizeof(int) * (size_t)(2 * lc->nids + 2));
    }
    lc->ids[lc->nids++] = id;
  }
  return lc->nids > 0;
}
/* Whether such an instance_method names `nm` (the gate's calls), by a
   Symbol or a String. */
static int bind_attr_named(Compiler *c, const LowerCtx *lc, const char *nm) {
  for (int i = 0; i < lc->nids; i++)
    if (sp_streq(method_sym_arg(c, lc->ids[i]), nm)) return 1;
  return 0;
}
/* The attribute declaration statement d is (`private attr_reader :x` too),
   or -1. */
static int bind_attr_call(const NodeTable *nt, int d) {
  for (int depth = 0; depth < 2 && d >= 0 && nt_kind(nt, d) == NK_CallNode && nt_ref(nt, d, "receiver") < 0; depth++) {
    const char *dn = nt_str(nt, d, "name");
    if (is_attr_decl_reader(dn) || is_attr_decl_writer(dn)) return d;
    int an = 0; const int *av = nt_call_args(nt, d, &an);
    if (!visibility_of_name(dn) || an != 1) return -1;
    d = av[0];
  }
  return -1;
}
/* How many helpers statement d's attr call wants that its body has no def
   of yet; with out, their names are written there too (each "__bind x" or
   "__bind x="). */
static int bind_attr_missing(Compiler *c, const LowerCtx *lc, int d, char (*out)[300]) {
  const NodeTable *nt = c->nt;
  int call = bind_attr_call(nt, d), n = 0;
  if (call < 0) return 0;
  const char *dn = nt_str(nt, call, "name");
  int rd = is_attr_decl_reader(dn), wr = is_attr_decl_writer(dn);
  int an = 0; const int *av = nt_call_args(nt, call, &an);
  int bn = 0; const int *bb = nt_arr(nt, lc->body, "body", &bn);
  for (int a = 0; a < an; a++) {
    const char *x = nt_kind(nt, av[a]) == NK_SymbolNode ? nt_str(nt, av[a], "value") : NULL;
    if (!x || strlen(x) > 200) continue;
    for (int w = 0; w < 2; w++) {
      if (!(w ? wr : rd)) continue;
      char nm[256], hn[300]; snprintf(nm, sizeof nm, "%s%s", x, w ? "=" : "");
      if (!bind_attr_named(c, lc, nm)) continue;
      snprintf(hn, sizeof hn, "__bind %s", nm);
      int have = 0;
      for (int k = 0; k < bn && !have; k++)
        have = nt_kind(nt, bb[k]) == NK_DefNode && nt_str(nt, bb[k], "name") && sp_streq(nt_str(nt, bb[k], "name"), hn);
      if (!have && out) memcpy(out[n], hn, sizeof hn);
      if (!have) n++;
    }
  }
  return n;
}
/* The helper def named hn ("__bind x" or "__bind x=", the reader's or the
   writer's), its nodes on node at's line: the read or write of the slot @x.
   A record member is held in the slot of its name too (register_struct_members),
   so the helper reads it without a call a subclass's def of x would answer. */
static int bind_helper_def(NodeTable *nt, const char *hn, int at) {
  long long line = nt_int(nt, at, "node_line", 0), file = nt_int(nt, at, "node_file", 0);
  const char *x = hn + 7;   /* past "__bind " */
  size_t xl = strlen(x);
  int wr = x[xl - 1] == '=';
  const char *iv = ivar_name_of(name_keep(x, (size_t)(wr ? xl - 1 : xl)));
  int base = nt->count;
  int st = nt_new_node(nt, "StatementsNode"), def = nt_new_node(nt, "DefNode");
  int val = nt_new_node(nt, wr ? "InstanceVariableWriteNode" : "InstanceVariableReadNode");
  int params = -1;
  if (st < 0 || def < 0 || val < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  nt_node_set_str(nt, val, "name", iv);
  /* The declaration itself is the only method_added event. */
  nt_node_set_int(nt, def, "bind_helper", 1);
  if (wr) {
    int req = nt_new_node(nt, "RequiredParameterNode"), rd = nt_new_node(nt, "LocalVariableReadNode");
    params = nt_new_node(nt, "ParametersNode");
    if (req < 0 || rd < 0 || params < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    nt_node_set_str(nt, req, "name", "__bind_v");
    nt_node_set_str(nt, rd, "name", "__bind_v");
    nt_node_set_arr(nt, params, "requireds", &req, 1);
    nt_node_set_ref(nt, val, "value", rd);
  }
  nt_node_set_arr(nt, st, "body", &val, 1);
  nt_node_set_str(nt, def, "name", hn);
  nt_node_set_ref(nt, def, "receiver", -1);
  nt_node_set_ref(nt, def, "parameters", params);
  nt_node_set_ref(nt, def, "body", st);
  for (int j = base; j < nt->count && line > 0; j++) {
    nt_node_set_int(nt, j, "node_line", line);
    nt_node_set_int(nt, j, "node_file", file);
  }
  return def;
}
int desugar_bind_attr_helpers_left(Compiler *c, LowerCtx *lc, int id) {
  return bind_attr_missing(c, lc, id, NULL) > 0;
}
int desugar_bind_attr_helpers_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int nn = bind_attr_missing(c, lc, id, NULL);
  if (!nn) return 0;
  char (*nms)[300] = sp_xmalloc(sizeof *nms * (size_t)nn);
  int *defs = sp_xmalloc(sizeof(int) * (size_t)nn);
  if (!nms || !defs) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  bind_attr_missing(c, lc, id, nms);
  for (int i = 0; i < nn; i++) defs[i] = bind_helper_def(nt, nms[i], id);
  /* the helpers follow the attr call */
  int at = lower_stmt_at(nt, lc, id), bn = 0;
  const int *bb = nt_arr(nt, lc->body, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + nn));
  memcpy(nb, bb, sizeof(int) * (size_t)(at + 1));
  memcpy(nb + at + 1, defs, sizeof(int) * (size_t)nn);
  memcpy(nb + at + 1 + nn, bb + at + 1, sizeof(int) * (size_t)(bn - at - 1));
  nt_node_set_arr(nt, lc->body, "body", nb, bn + nn);
  free(nb); free(nms); free(defs);
  return 1;
}

/* The same for a member of a record class, `S = Struct.new(:d)` (Data.define,
   a local's or a path's write, `class T < Struct.new(:d)`): a member is a
   reader (and a Struct's a writer) with no attr declaration in a body, so a
   bind_call of `S.instance_method(:d)` raised NameError. The helpers go into
   the record call's block, one made for a blockless call, or into the
   subclass's body. A member given by a splat or a constant has none. */
/* The body the helpers of record definition id go in (made when make), and
   its record call in *call; -1 when id is no such definition. */
static int bind_member_body(NodeTable *nt, int id, int *call, int make) {
  /* the write's value or the superclass, inside any parentheses
     (`Ns::S = (Struct.new(:d))`); class_def_record takes a plain write's
     bare value only */
  NodeKind k = nt_kind(nt, id);
  int sub = k == NK_ClassNode;
  int rc = sub ? nt_ref(nt, id, "superclass")
         : k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode || k == NK_ConstantPathWriteNode ? nt_ref(nt, id, "value") : -1;
  rc = rc >= 0 ? nt_paren_single(nt, rc) : -1;
  if (!class_def_is_record_call(nt, rc)) return -1;
  *call = rc;
  int owner = sub ? id : -1, blk = -1;
  if (owner < 0) {
    blk = nt_ref(nt, rc, "block");
    if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) return -1;   /* `Struct.new(:d, &b)` */
    if (blk < 0 && !make) return -2;
    if (blk < 0) {
      if ((blk = nt_new_node(nt, "BlockNode")) < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
      nt_node_set_ref(nt, blk, "parameters", -1);
      nt_node_set_ref(nt, blk, "body", -1);
      nt_node_set_ref(nt, rc, "block", blk);
    }
    owner = blk;
  }
  int body = nt_ref(nt, owner, "body");
  if (body >= 0 && nt_kind(nt, body) != NK_StatementsNode) return -1;   /* a body with rescue/ensure */
  if (body < 0 && !make) return -2;
  if (body < 0) {
    if ((body = nt_new_node(nt, "StatementsNode")) < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    nt_node_set_arr(nt, body, "body", NULL, 0);
    nt_node_set_ref(nt, owner, "body", body);
  }
  return body;
}
/* How many helpers record definition id wants that its body has no def of
   yet; with out, their names are written there too. */
static int bind_member_missing(Compiler *c, const LowerCtx *lc, int id, char (*out)[300]) {
  NodeTable *nt = (NodeTable *)c->nt;
  int call = -1, body = bind_member_body(nt, id, &call, 0);
  if (body == -1) return 0;
  int wr = !class_def_record_is_data(nt, call), n = 0;
  int an = 0; const int *av = nt_call_args(nt, call, &an);
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int a = 0; a < an; a++) {
    const char *x = nt_kind(nt, av[a]) == NK_SymbolNode ? nt_str(nt, av[a], "value") : NULL;
    if (!x || strlen(x) > 200) continue;
    for (int w = 0; w < 1 + wr; w++) {
      char nm[256], hn[300]; snprintf(nm, sizeof nm, "%s%s", x, w ? "=" : "");
      if (!bind_attr_named(c, lc, nm)) continue;
      snprintf(hn, sizeof hn, "__bind %s", nm);
      int have = 0;
      for (int k = 0; k < bn && !have; k++)
        have = nt_kind(nt, bb[k]) == NK_DefNode && nt_str(nt, bb[k], "name") && sp_streq(nt_str(nt, bb[k], "name"), hn);
      if (!have && out) memcpy(out[n], hn, sizeof hn);
      if (!have) n++;
    }
  }
  return n;
}
int desugar_bind_member_helpers_left(Compiler *c, LowerCtx *lc, int id) {
  return bind_member_missing(c, lc, id, NULL) > 0;
}
int desugar_bind_member_helpers_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int nn = bind_member_missing(c, lc, id, NULL);
  if (!nn) return 0;
  char (*nms)[300] = sp_xmalloc(sizeof *nms * (size_t)nn);
  if (!nms) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  bind_member_missing(c, lc, id, nms);
  int call = -1, body = bind_member_body(nt, id, &call, 1), bn = 0;
  const int *bb = nt_arr(nt, body, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + nn));
  if (bn) memcpy(nb, bb, sizeof(int) * (size_t)bn);
  for (int i = 0; i < nn; i++) nb[bn + i] = bind_helper_def(nt, nms[i], id);
  nt_node_set_arr(nt, body, "body", nb, bn + nn);
  free(nb); free(nms);
  return 1;
}

/* Does the subtree at n hold a node whose meaning depends on being the
   method it is written in: super, yield, block_given?? */
static int reinit_body_bound(const NodeTable *nt, int n, int depth) {
  if (n < 0 || depth > 400) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_SuperNode || k == NK_ForwardingSuperNode || k == NK_YieldNode) return 1;
  if (k == NK_CallNode && nt_name_is(nt, n, SYM_BLOCK_GIVEN_P)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (reinit_body_bound(nt, _ch, depth + 1)) return 1; }
  return 0;
}

/* Renames each receiverless `initialize(...)` call under n to `to`; answers
   how many. */
static int reinit_rename_calls(NodeTable *nt, int n, const char *to, int depth) {
  if (n < 0 || depth > 400) return 0;
  int hit = 0;
  if (nt_kind(nt, n) == NK_CallNode && nt_ref(nt, n, "receiver") < 0 &&
      nt_name_is(nt, n, SYM_INITIALIZE)) {
    nt_node_set_str(nt, n, "name", to);
    hit = 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) hit += reinit_rename_calls(nt, _ch, to, depth + 1); }
  return hit;
}

/* The last segment of constant node n's name (`A::B` -> "B"), or NULL. */
static const char *reinit_leaf(const NodeTable *nt, int n) {
  if (n < 0 || (nt_kind(nt, n) != NK_ConstantReadNode && nt_kind(nt, n) != NK_ConstantPathNode)) return NULL;
  const char *nm = nt_str(nt, n, "name");
  const char *t = nm ? strrchr(nm, ':') : NULL;
  return t ? t + 1 : nm;
}
/* The StatementsNodes of a class body's statement st that hold its statements where a condition decides them
   (`def initialize(s) = .. if c`, `if c then def initialize .. else .. end`): the branches of an if or an unless, an
   elsif's in turn, in out[0..*n) (at most cap) */
static void reinit_cond_lists(const NodeTable *nt, int st, int *out, int *n, int cap, int depth) {
  if (st < 0 || depth > 16) return;
  NodeKind k = nt_kind(nt, st);
  if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode) return;
  int l = nt_ref(nt, st, "statements");
  if (l >= 0 && nt_kind(nt, l) == NK_StatementsNode && *n < cap) out[(*n)++] = l;
  if (k != NK_ElseNode) reinit_cond_lists(nt, nt_ref(nt, st, k == NK_IfNode ? "subsequent" : "else_clause"), out, n, cap, depth + 1);
}
/* Is n a `def initialize` of the instance side whose body is not bound to running as initialize? */
static int reinit_copyable(const NodeTable *nt, int n) {
  return nt_kind(nt, n) == NK_DefNode && nt_ref(nt, n, "receiver") < 0 && nt_name_is(nt, n, SYM_INITIALIZE) &&
         !reinit_body_bound(nt, nt_ref(nt, n, "body"), 0);
}
/* Each `def initialize` of statement list `list` gets its __spinel_reinit copy beside it (private, as initialize is),
   one in a branch of a condition of the list in that branch: 1 where any was added */
static int reinit_add_copies(NodeTable *nt, int list, int depth) {
  if (list < 0 || nt_kind(nt, list) != NK_StatementsNode || depth > 16) return 0;
  int bn = 0; const int *bb1 = nt_arr(nt, list, "body", &bn);
  int *bb = sp_xmalloc(sizeof(int) * (size_t)(bn * 3 + 1)), *bb0 = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  /* (a clone may move the body's array: read a copy) */
  memcpy(bb0, bb1, sizeof(int) * (size_t)bn);
  int m = 0, added = 0, any = 0;
  for (int k = 0; k < bn; k++) {
    int init = bb0[k];
    bb[m++] = init;
    int cl[16], ncl = 0;
    reinit_cond_lists(nt, init, cl, &ncl, 16, 0);
    for (int j = 0; j < ncl; j++) any |= reinit_add_copies(nt, cl[j], depth + 1);
    if (!reinit_copyable(nt, init)) continue;
    int copy = nt_clone_subtree(nt, init);
    if (copy < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    nt_node_set_str(nt, copy, "name", "__spinel_reinit");
    nt_node_set_int(nt, copy, "reinit_of", init + 1);
    /* private, as initialize is: no caller outside the class sees it */
    int sym = nt_new_node(nt, "SymbolNode"), args = nt_new_node(nt, "ArgumentsNode"),
        priv = nt_new_node(nt, "CallNode");
    if (sym < 0 || args < 0 || priv < 0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    nt_node_set_str(nt, sym, "value", "__spinel_reinit");
    nt_node_set_arr(nt, args, "arguments", &sym, 1);
    nt_node_set_str(nt, priv, "name", "private");
    nt_node_set_ref(nt, priv, "receiver", -1);
    nt_node_set_ref(nt, priv, "arguments", args);
    nt_node_set_ref(nt, priv, "block", -1);
    long long line = nt_int(nt, init, "node_line", 0), file = nt_int(nt, init, "node_file", 0);
    int ln[3] = { sym, args, priv };
    for (int j = 0; j < 3 && line > 0; j++) {
      nt_node_set_int(nt, ln[j], "node_line", line);
      nt_node_set_int(nt, ln[j], "node_file", file);
    }
    bb[m++] = copy;
    bb[m++] = priv;
    added = 1;
  }
  if (added) nt_node_set_arr(nt, list, "body", bb, m);
  free(bb);
  free(bb0);
  return added || any;
}
/* `def reload(s) = initialize(s)`: a method of the class calling its own
   initialize, for its effect and for its value. The emitted initialize is a
   constructor body: it answers nothing, and on a class laid out by value it
   takes a pointer the method does not have, so the C did not compile. Each
   such call is renamed to __spinel_reinit, and each `def initialize` of the
   program -- in every class and module body, a reopening's and a
   subclass's too -- gets a copy of itself under that name beside it, which
   answers the body's value as CRuby's initialize does. The call then finds
   the copy of the initialize the receiver's class has, as CRuby's lookup
   finds that initialize. A body bound to being initialize (super, yield,
   block_given?) gets no copy, and refuse_reinit_mismatch refuses a call
   that would find another initialize's copy for it. */
int desugar_explicit_initialize_calls_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, hits = 0;
  ANameHash near = {0};   /* the classes and modules a renamed call may run on */
  for (int cls = 0; cls < n0; cls++) {
    if (nt_kind(nt, cls) != NK_ClassNode) continue;
    int body = nt_ref(nt, cls, "body");
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    int init = -1;
    for (int k = 0; k < bn; k++) {
      if (nt_kind(nt, bb[k]) == NK_DefNode && nt_ref(nt, bb[k], "receiver") < 0 &&
          nt_name_is(nt, bb[k], SYM_INITIALIZE))
        init = bb[k];
      /* (one a condition decides, `def initialize(s) = (@s = s) if c`: the copy goes beside it, in its branch) */
      int cl[16], ncl = 0;
      reinit_cond_lists(nt, bb[k], cl, &ncl, 16, 0);
      for (int j = 0; j < ncl; j++) {
        int ln = 0; const int *lb = nt_arr(nt, cl[j], "body", &ln);
        for (int q = 0; q < ln; q++)
          if (nt_kind(nt, lb[q]) == NK_DefNode && nt_ref(nt, lb[q], "receiver") < 0 && nt_name_is(nt, lb[q], SYM_INITIALIZE))
            init = lb[q];
      }
    }
    if (init < 0 || reinit_body_bound(nt, nt_ref(nt, init, "body"), 0)) continue;
    int h = 0;
    for (int k = 0; k < bn; k++)
      if (nt_kind(nt, bb[k]) == NK_DefNode && bb[k] != init)
        h += reinit_rename_calls(nt, nt_ref(nt, bb[k], "body"), "__spinel_reinit", 0);
    const char *cn = reinit_leaf(nt, nt_ref(nt, cls, "constant_path"));
    if (h && cn && !anh_has(&near, cn)) anh_add(&near, sp_xstrdup(cn));
    hits += h;
  }
  /* the copies go where such a call may find an initialize: the class, its
     reopenings, its subclasses, and the modules they include. A class left
     out is one refuse_reinit_mismatch refuses a call for; a copy elsewhere
     would only be a method nothing calls, with untyped parameters */
  for (int grew = hits > 0; grew; ) {
    grew = 0;
    for (int cls = 0; cls < n0; cls++) {
      if (nt_kind(nt, cls) != NK_ClassNode) continue;
      const char *cn = reinit_leaf(nt, nt_ref(nt, cls, "constant_path"));
      const char *sn = reinit_leaf(nt, nt_ref(nt, cls, "superclass"));
      if (!cn || anh_has(&near, cn) || !sn || !anh_has(&near, sn)) continue;
      anh_add(&near, sp_xstrdup(cn));
      grew = 1;
    }
  }
  for (int cls = 0; hits && cls < n0; cls++) {
    if (nt_kind(nt, cls) != NK_ClassNode) continue;
    const char *cn = reinit_leaf(nt, nt_ref(nt, cls, "constant_path"));
    int body = nt_ref(nt, cls, "body");
    if (!cn || !anh_has(&near, cn) || body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    for (int k = 0; k < bn; k++) {
      const char *in = nt_kind(nt, bb[k]) == NK_CallNode && nt_ref(nt, bb[k], "receiver") < 0 ? nt_str(nt, bb[k], "name") : NULL;
      if (!in || (!sp_streq(in, "include") && !sp_streq(in, "prepend"))) continue;
      int an = 0; const int *av = nt_arr(nt, nt_ref(nt, bb[k], "arguments"), "arguments", &an);
      for (int a = 0; a < an; a++) {
        const char *mn = reinit_leaf(nt, av[a]);
        if (mn && !anh_has(&near, mn)) anh_add(&near, sp_xstrdup(mn));
      }
    }
  }
  if (!hits) { anh_free(&near); return 0; }
  for (int cls = 0; cls < n0; cls++) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, cls))) continue;
    const char *cn = reinit_leaf(nt, nt_ref(nt, cls, "constant_path"));
    if (!cn || !anh_has(&near, cn)) continue;
    int body = nt_ref(nt, cls, "body");
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    reinit_add_copies(nt, body, 0);
  }
  anh_free(&near);  return 0;
}

/* A class whose objects run a `__spinel_reinit` call
   (desugar_explicit_initialize_calls) finds the copy of an initialize: the
   call is refused where that copy is not of the initialize the class's own
   lookup finds -- that one has no copy, its body being bound to running as
   initialize (super, yield, block_given?). */
/* Can the method of scope si, whose body has the `__spinel_reinit` call,
   run on an object of class k? Its calls are followed: on self, through the
   caller's own calls; on a receiver, by the receiver's type. */
static int reinit_reaches(Compiler *c, int si, int k, int depth) {
  const NodeTable *nt = c->nt;
  const char *mn = c->scopes[si].name;
  /* (a method run by a name the program spells or computes: any receiver) */
  if (!mn || depth > 8 || an_prog_names_method(mn) || an_prog_meta_by_value()) return 1;
  if (comp_method_in_chain(c, k, mn, NULL) != si) return 0;
  for (int id = an_calls_named_first(c, mn); id >= 0; id = an_calls_named_next(id)) {
    int r = nt_ref(nt, id, "receiver");
    if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
      Scope *s = comp_scope_of(c, id);
      if (!s || s->is_cmethod || s->class_id < 0) continue;
      if (s->class_id != k && !is_descendant(c, k, s->class_id)) continue;
      if (reinit_reaches(c, (int)(s - c->scopes), k, depth + 1)) return 1;
      continue;
    }
    TyKind t = comp_ntype(c, r);
    /* (a receiver typed as a class above k -- a declared base -- holds a k
       where its class facts say it may: where they say nothing, or reach
       no value, it is taken to) */
    if (ty_is_object(t)) {
      int rc = ty_object_class(t);
      if (rc == k) return 1;
      if (rc < 0 || !is_descendant(c, k, rc)) continue;
      const ClsSet *s = cls_fact_node(c, r);
      if (!s || s->all || cls_set_has(s, k) || (s->n == 0 && !s->bv && !s->os && !cls_bk_any(s))) return 1;
      continue;
    }
    if (t != TY_POLY) continue;
    int n = 0;
    const int *cl = poly_recv_classes(c, id, &n);
    if (!cl) return 1;
    for (int q = 0; q < n; q++) if (cl[q] == k) return 1;
  }
  return 0;
}

/* Is the copy mr a dispatcher a run-time condition made (cond_dispatch: `def initialize(s) = .. if c` copied in its
   branch), each arm of which (a `__spinel_reinit` or `__spinel_reinit#..` of its class) is the copy of an initialize of that class, an
   arm of its own dispatcher or the def itself? */
static int reinit_arms_copy_initialize(Compiler *c, int mr) {
  const NodeTable *nt = c->nt;
  int d = c->scopes[mr].def_node, cls = c->scopes[mr].class_id, arms = 0;
  if (d < 0 || !nt_pass_flag(nt, d, NT_PF_COND_DISPATCH)) return 0;
  static const char pre[] = "__spinel_reinit";
  for (int si = 0; si < c->nscopes; si++) {
    const Scope *a = &c->scopes[si];
    if (si == mr || a->class_id != cls || a->is_cmethod || !a->name || strncmp(a->name, pre, sizeof pre - 1) ||
        (a->name[sizeof pre - 1] && a->name[sizeof pre - 1] != '#') || a->def_node < 0) continue;
    int of = (int)nt_int(nt, a->def_node, "reinit_of", 0) - 1, found = 0;
    for (int sj = 0; sj < c->nscopes && of >= 0 && !found; sj++) {
      const Scope *b = &c->scopes[sj];
      found = b->class_id == cls && !b->is_cmethod && b->def_node == of && b->name && !strncmp(b->name, "initialize", 10) &&
              (b->name[10] == 0 || b->name[10] == '#');
    }
    if (!found) return 0;
    arms++;
  }
  return arms > 0;
}
void refuse_reinit_mismatch(Compiler *c) {
  mtab_enter(c);   /* (refusal: it asks a call's question of the tables as they stand, and fills none) */
  const NodeTable *nt = c->nt;
  for (int k = 0; k < c->nclasses; k++) {
    if (!c->classes[k].instantiated) continue;
    int mr = comp_method_in_chain(c, k, "__spinel_reinit", NULL);
    if (mr < 0) continue;
    int mi = comp_method_in_chain(c, k, "initialize", NULL);
    int of = c->scopes[mr].def_node >= 0 ? (int)nt_int(nt, c->scopes[mr].def_node, "reinit_of", 0) - 1 : -1;
    if (mi >= 0 && of >= 0 && c->scopes[mi].def_node == of) continue;
    if (mi >= 0 && of < 0 && reinit_arms_copy_initialize(c, mr)) continue;
    NT_FOREACH_KIND(nt, NK_CallNode, id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, "__spinel_reinit") || nt_ref(nt, id, "receiver") >= 0) continue;
      Scope *s = comp_scope_of(c, id);
      if (!s || s->is_cmethod || s->class_id < 0 || (s->class_id != k && !is_descendant(c, k, s->class_id))) continue;
      if (!reinit_reaches(c, (int)(s - c->scopes), k, 0)) continue;
      unsupported_feature(c, id,
        "a method calls initialize on an object whose class's initialize uses super, yield or block_given?, "
        "so the call cannot run it as a plain method here. Move the shared code to a method of its own and "
        "call that from both.");
    }
  }
  mtab_leave(c);
}

/* Does constant `k` name a class of the program whose chain of superclass
   constants, through the program's own classes, reaches the builtin Struct,
   none of them defining a `new` of its own (#9292)? Its `new(:a, :b)` makes
   a Struct class below it, as Struct.new does below Struct. */
/* Does the body of class definition id define `new` of its own: `def self.new`
   or one in a `class << self`? */
static int struct_def_defines_new(const NodeTable *nt, int id) {
  int body = class_def_body(nt, id), bn = 0;
  const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int j = 0; j < bn; j++) {
    int st = bb[j];
    if (nt_kind(nt, st) == NK_DefNode && nt_name_is(nt, st, SYM_NEW) && nt_ref(nt, st, "receiver") >= 0) return 1;
    if (nt_kind(nt, st) == NK_SingletonClassNode) {
      int sb = nt_ref(nt, st, "body"), sn2 = 0;
      const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn2) : NULL;
      for (int q = 0; q < sn2; q++)
        if (nt_kind(nt, ss[q]) == NK_DefNode && nt_name_is(nt, ss[q], SYM_NEW)) return 1;
    }
  }
  return 0;
}
/* `def K.new` written anywhere, for a constant K */
static int struct_new_defined_on(const NodeTable *nt, const char *k) {
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode && sp_streq(nt_str(nt, rv, "name"), k) &&
        nt_name_is(nt, id, SYM_NEW)) return 1;
  }
  return 0;
}

static int struct_subclass_maker(const NodeTable *nt, const char *k, int depth, int strict) {
  if (!k || depth > 16 || sp_streq(k, "Struct")) return 0;
  int found = 0, ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    const char *cn = class_def_is_class(nt, id) ? class_def_name(nt, id) : NULL;
    if (!cn || !sp_streq(cn, k)) continue;
    int sc = class_def_super(nt, id);
    if (sc >= 0) {
      NodeKind sk = nt_kind(nt, sc);
      /* (a same-named class below a class maker's call, such as
         Faraday::Retry::Options < Faraday::Options.new(..), is another class) */
      if (sk == NK_CallNode && !strict) continue;
      if (!nt_is_const_ref_kind(sk)) return 0;
      const char *sn = nt_str(nt, sc, "name");
      if (!sn || !(sp_streq(sn, "Struct") || struct_subclass_maker(nt, sn, depth + 1, strict))) return 0;
      found = 1;
    }
    /* `def self.new` / `class << self; def new` in a body of k */
    int body = class_def_body(nt, id), bn = 0;
    const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
    for (int j = 0; j < bn; j++) {
      int st = bb[j];
      if (nt_kind(nt, st) == NK_DefNode && nt_name_is(nt, st, SYM_NEW) && nt_ref(nt, st, "receiver") >= 0) return 0;
      if (nt_kind(nt, st) == NK_SingletonClassNode) {
        int sb = nt_ref(nt, st, "body"), sn2 = 0;
        const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn2) : NULL;
        for (int q = 0; q < sn2; q++)
          if (nt_kind(nt, ss[q]) == NK_DefNode && nt_name_is(nt, ss[q], SYM_NEW)) return 0;
      }
    }
  }
  /* `def K.new` anywhere */
  NT_FOREACH_KIND(nt, NK_DefNode, id) {
    int rv = nt_ref(nt, id, "receiver");
    if (rv >= 0 && nt_kind(nt, rv) == NK_ConstantReadNode && sp_streq(nt_str(nt, rv, "name"), k) &&
        nt_name_is(nt, id, SYM_NEW)) return 0;
  }
  return found;
}

/* Is `nm` a constant the program defines: a class or module body, or a
   constant write, of that name? */
static int lcg_defined(const NodeTable *nt, const char *nm) {
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *n = NULL;
    if (nt_is_class_or_mod_kind(k)) {
      n = class_def_name(nt, id);
    }
    else if (k == NK_ConstantWriteNode) n = nt_str(nt, id, "name");
    else if (k == NK_ConstantPathWriteNode) {
      int t = nt_ref(nt, id, "target");
      n = t >= 0 ? nt_str(nt, t, "name") : NULL;
    }
    if (n && sp_streq(n, nm)) return 1;
  }
  return 0;
}
/* The names class path cp writes into segs after the n there: a bare name
   appends to the enclosing path, a rooted or qualified one starts its own
   (a qualified one's head read from the top level). -1 for a path whose
   head is an expression. */
static int nesting_path(const NodeTable *nt, int cp, const char **segs, int n) {
  const char *rev[32];
  int k = 0, at = cp;
  while (at >= 0 && nt_kind(nt, at) == NK_ConstantPathNode && k < 32) {
    rev[k++] = nt_str(nt, at, "name");
    at = nt_ref(nt, at, "parent");
  }
  if (at >= 0) {
    if (nt_kind(nt, at) != NK_ConstantReadNode || k == 32) return -1;
    rev[k++] = nt_str(nt, at, "name");
  }
  if (nt_kind(nt, cp) == NK_ConstantPathNode) n = 0;
  if (n + k > 32) return -1;
  while (k > 0) segs[n++] = rev[--k];
  return n;
}
/* `Module.nesting` is lexical: the classes and modules whose bodies hold
   the call, innermost first, each read by its full path from the top level */
static void lower_module_nesting(Compiler *c, int id);
void desugar_module_nesting(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) lower_module_nesting(c, id);
}
/* See analyze_internal.h. */
void an_lower_module_nesting(Compiler *c, int id) { lower_module_nesting(c, id); }
static void lower_module_nesting(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  {
    if (nt_kind(nt, id) != NK_CallNode || !sp_streq(nt_str(nt, id, "name"), "nesting") ||
        nt_ref(nt, id, "block") >= 0 || nt_ref(nt, id, "arguments") >= 0) return;
    int rv = nt_ref(nt, id, "receiver");
    if (rv < 0 || !nt_is_const_ref_kind(nt_kind(nt, rv)) || !sp_streq(nt_str(nt, rv, "name"), "Module") ||
        (nt_kind(nt, rv) == NK_ConstantPathNode && nt_ref(nt, rv, "parent") >= 0)) return;
    const int *par = nt_parents(nt);
    int hdr[32], nh = 0;
    for (int cur = id, p = par[id]; p >= 0; cur = p, p = par[p]) {
      NodeKind pk = nt_kind(nt, p);
      if (nt_ref(nt, p, "body") != cur) continue;
      if (pk == NK_SingletonClassNode) unsupported_feature(c, id, "Module.nesting inside `class << x`");
      if ((pk == NK_ClassNode || pk == NK_ModuleNode) && nh < 32) hdr[nh++] = p;
    }
    const char *segs[32][32];
    int ns[32], elems[32];
    for (int i = nh - 1; i >= 0; i--) {
      if (i < nh - 1) memcpy(segs[i], segs[i + 1], sizeof segs[i]);
      ns[i] = nesting_path(nt, nt_ref(nt, hdr[i], "constant_path"), segs[i], i < nh - 1 ? ns[i + 1] : 0);
      if (ns[i] < 0) unsupported_feature(c, id, "Module.nesting under a class or module whose path is an expression");
    }
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    for (int i = 0; i < nh; i++) {
      int at = -1;
      for (int j = 0; j < ns[i]; j++) {
        int nn = nt_new_node(nt, "ConstantPathNode");
        nt_node_set_str(nt, nn, "name", segs[i][j]);
        if (at >= 0) nt_node_set_ref(nt, nn, "parent", at);
        nt_node_set_int(nt, nn, "node_line", line);
        nt_node_set_int(nt, nn, "node_file", file);
        comp_grow_node_arrays(c);
        c->nscope[nn] = c->nscope[id];
        at = nn;
      }
      elems[i] = at;
    }
    nt_node_reset_keep_loc(nt, id, "ArrayNode");
    nt_node_set_arr(nt, id, "elements", elems, nh);
  }
}
/* `Object.const_get("R::Cam")` / `Object.const_get(:Cam)` with a literal
   name whose every segment the program defines is that constant, `R::Cam`:
   read as the call, a `new` or `[]` on it took a switch over every class of
   the program, whose arms typed the members of every Struct (#9093) */
void desugar_literal_const_get(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count;
  for (int id = 0; id < n0; id++) {
    if (nt_kind(nt, id) != NK_CallNode || !nt_name_is(nt, id, SYM_CONST_GET) ||
        nt_ref(nt, id, "block") >= 0) continue;
    int rv = nt_ref(nt, id, "receiver");
    if (rv < 0 || nt_kind(nt, rv) != NK_ConstantReadNode || !nt_name_is(nt, rv, SYM_OBJECT)) continue;
    int ac; const int *av = nt_call_args(nt, id, &ac);
    if (ac != 1) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                    : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!lit || !*lit || strlen(lit) >= 256) continue;
    char path[256];
    snprintf(path, sizeof path, "%s", lit[0] == ':' && lit[1] == ':' ? lit + 2 : lit);
    /* each segment a constant name the program defines */
    char *segs[16];
    int ns = 0, ok = 1;
    for (char *p = path; ok && *p; ) {
      if (ns == 16 || !(*p >= 'A' && *p <= 'Z')) { ok = 0; break; }
      segs[ns++] = p;
      char *q = p;
      while (*q && *q != ':') {
        if (!((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || *q == '_')) ok = 0;
        q++;
      }
      if (!*q) break;
      if (q[1] != ':' || !q[2]) { ok = 0; break; }
      *q = 0;
      p = q + 2;
    }
    for (int i = 0; ok && i < ns; i++) ok = lcg_defined(nt, segs[i]);
    /* the first segment is Object's: a top-level constant. One only a
       module holds (Enumerable's, M's) Object does not see, and the call
       left as it is answers the NameError */
    if (!ok || ns == 0 || !const_name_resolves_top_level(c, segs[0])) continue;
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    int scope_of = c->nscope[id];
    /* the prefix as a chain of reads; this node becomes the last segment */
    int par = -1;
    for (int i = 0; i < ns - 1 && ok; i++) {
      int nn = nt_new_node(nt, i == 0 ? "ConstantReadNode" : "ConstantPathNode");
      if (nn < 0) { ok = 0; break; }
      nt_node_set_str(nt, nn, "name", segs[i]);
      if (i > 0) nt_node_set_ref(nt, nn, "parent", par);
      nt_node_set_int(nt, nn, "const_get_read", 1);   /* (const_get reads a private constant: const_path_private) */
      nt_node_set_int(nt, nn, "node_line", line);
      nt_node_set_int(nt, nn, "node_file", file);
      comp_grow_node_arrays(c);
      c->nscope[nn] = scope_of;
      par = nn;
    }
    if (!ok) continue;
    nt_node_reset_keep_loc(nt, id, ns == 1 ? "ConstantReadNode" : "ConstantPathNode");
    nt_node_set_str(nt, id, "name", segs[ns - 1]);
    if (ns > 1) nt_node_set_ref(nt, id, "parent", par);
    nt_node_set_int(nt, id, "const_get_read", 1);
  }
}

/* `&(expr)`: the parentheses carry no meaning for a block argument, but they
   hide the expression from every shape check downstream (`&blk` as a proc
   local, a symbol, a literal). Strip them once here (#3054). */
int desugar_paren_block_arg_left(Compiler *c, LowerCtx *lc, int id) {
  int ex = nt_ref(c->nt, id, "expression");
  if (ex < 0) return 0;
  int un = nt_paren_single(c->nt, ex);
  return un >= 0 && un != ex;
}
int desugar_paren_block_arg_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntm = (NodeTable *)c->nt;
  if (!desugar_paren_block_arg_left(c, lc, id)) return 0;
  nt_node_set_ref(ntm, id, "expression", nt_paren_peel(ntm, nt_ref(ntm, id, "expression")));
  return 1;
}

/* The same for a call's RECEIVER: `(Hash.new(0)).size` is the same call on
   the same hash, but the parentheses hid the receiver from every shape check
   that asks what it is -- the scan for a Hash.new used as a receiver, the
   anonymous-struct receiver scan, the empty-literal receiver marking -- and
   each left the value untyped, so its methods read as unresolved calls. They
   carry no meaning here either, so strip them once, as the block argument
   above does. The field of a node of that kind that holds the operand, or
   NULL. */
static const char *paren_operand_field(NodeKind k) {
  switch (k) {
  case NK_SingletonClassNode: return "expression";
  case NK_CallNode: return "receiver";
  /* and the value a name is bound to: `h = (Hash.new(7))` hid the shape
     from the write-scanning resolvers the same way */
  case NK_LocalVariableWriteNode:
  case NK_InstanceVariableWriteNode:
  case NK_ClassVariableWriteNode:
  case NK_ConstantWriteNode: return "value";
  default: return NULL;
  }
}
/* A call's receiver that is a sequence ending in a constant, `(f; Math)`
   or `begin; Math; end`, hides the class it names as the parentheses do:
   `(nil; Math).sqrt(x)` was refused as a class method no class defines,
   and `(nil; Data).define(:a)` raised NoMethodError. The statements before
   the constant run first, then the call on the constant: the receiver is
   the constant, and statements that do nothing (a literal, nil, self, a
   local's read) are dropped, while others move out with the call,
   `(f; Math.sqrt(x))`. The sequence's statements, or -1. */
static int const_seq_recv_stmts(const NodeTable *nt, int rc) {
  NodeKind k = nt_kind(nt, rc);
  int st = -1;
  if (k == NK_ParenthesesNode) st = nt_ref(nt, rc, "body");
  else if (k == NK_BeginNode && nt_ref(nt, rc, "rescue_clause") < 0 && nt_ref(nt, rc, "else_clause") < 0 &&
           nt_ref(nt, rc, "ensure_clause") < 0)
    st = nt_ref(nt, rc, "statements");
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode) return -1;
  int n = 0; const int *b = nt_arr(nt, st, "body", &n);
  if (!b || n < 1 || (n == 1 && k == NK_ParenthesesNode)) return -1;
  /* (or a call on one, `(f; Data.define(:a)).new(1)`, as the hoist of the
     call before it leaves it) */
  int last = b[n - 1];
  for (int d = 0; d < 16 && last >= 0; d++) {
    /* a lazy chain is read by its shape the same way, from the blockless
       `lazy` down: `(f; e.lazy).map { }` is `(f; e.lazy.map { })`, and a
       sequence that ends in one (`(f; (g; e.lazy.map { }))`, as the move of
       the call before it leaves it) moves the call into the inner one next */
    int pst = nt_kind(nt, last) == NK_ParenthesesNode ? nt_ref(nt, last, "body") : -1;
    if (pst >= 0 && nt_kind(nt, pst) == NK_StatementsNode) {
      int pn = 0; const int *pb = nt_arr(nt, pst, "body", &pn);
      if (!pb || pn < 1) break;
      last = pb[pn - 1];
      continue;
    }
    if (nt_kind(nt, last) != NK_CallNode || nt_ref(nt, last, "receiver") < 0) break;
    if (sp_streq(nt_str(nt, last, "name"), "lazy") && nt_ref(nt, last, "block") < 0 && nt_ref(nt, last, "arguments") < 0) return st;
    last = nt_ref(nt, last, "receiver");
  }
  NodeKind lk = nt_kind(nt, last);
  return lk == NK_ConstantReadNode || lk == NK_ConstantPathNode ? st : -1;
}
static int stmt_is_inert(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  return nt_is_simple_literal_kind(k) || k == NK_SelfNode || k == NK_LocalVariableReadNode;
}
/* Does a defined? ask whether node id is defined: as its operand, or as an argument or an element of one, past
   parentheses around one statement? There `(f; x).m` is a call on a value, and `(f; x.m)` an expression, defined
   whatever it holds, so a sequence in it stays where it is written. The receiver of a call is evaluated, and answers
   the same moved or not. */
static int defined_asks_of(const NodeTable *nt, const int *par, int npar, int id) {
  int in_args = 0;
  for (int at = id, up = id < npar ? par[id] : -1; up >= 0; at = up, up = up < npar ? par[up] : -1) {
    int n = 0;
    switch (nt_kind(nt, up)) {
    case NK_DefinedNode: return 1;
    case NK_StatementsNode: (void)nt_arr(nt, up, "body", &n); if (n > 1) return 0; break;
    case NK_ParenthesesNode: break;
    case NK_ArgumentsNode: case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_AssocNode:
    case NK_SplatNode: case NK_AssocSplatNode: case NK_BlockArgumentNode: in_args = 1; break;
    case NK_CallNode: if (nt_ref(nt, up, "receiver") == at && !in_args) return 0; break;
    default: return 0;
    }
  }
  return 0;
}
int desugar_paren_operands_left(Compiler *c, LowerCtx *lc, int id) {
  const char *field = paren_operand_field(nt_kind(c->nt, id));
  int rc = field ? nt_ref(c->nt, id, field) : -1;
  if (rc < 0) return 0;
  if (nt_kind(c->nt, id) == NK_CallNode && const_seq_recv_stmts(c->nt, rc) >= 0) {
    const int *par = lower_parents(c, lc);
    if (!defined_asks_of(c->nt, par, lc->parent_n, id)) return 1;
  }
  int un = nt_paren_single(c->nt, rc);
  return un >= 0 && un != rc;
}
int desugar_paren_operands_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntm = (NodeTable *)c->nt;
  if (!desugar_paren_operands_left(c, lc, id)) return 0;
  const char *field = paren_operand_field(nt_kind(ntm, id));
  int rc = nt_ref(ntm, id, field);
  int st = nt_kind(ntm, id) == NK_CallNode ? const_seq_recv_stmts(ntm, rc) : -1;
  if (st >= 0) {
    int n = 0; const int *b = nt_arr(ntm, st, "body", &n);
    int inert = 1;
    for (int k = 0; k + 1 < n && inert; k++) inert = stmt_is_inert(ntm, b[k]);
    int cst = b[n - 1];
    if (inert) { nt_node_set_ref(ntm, id, "receiver", cst); return 1; }
    int par = lower_parents(c, lc)[id];
    if (par < 0) return 0;
    /* the call takes the constant's place at the end of the sequence, and the sequence the call's */
    int *nb = sp_xmalloc(sizeof(int) * (size_t)n);
    memcpy(nb, b, sizeof(int) * (size_t)n);
    nb[n - 1] = id;
    nt_node_set_ref(ntm, id, "receiver", cst);
    nt_node_set_arr(ntm, st, "body", nb, n);
    free(nb);
    an_replace_child(c, par, id, rc);
    /* the run's parent map follows the move: the call, now in the
       sequence, moves again into a sequence its new receiver ends in */
    if (lc->parent && rc < lc->parent_n && id < lc->parent_n && cst < lc->parent_n) {
      lc->parent[rc] = par;
      lc->parent[id] = st;
      lc->parent[cst] = id;
    }
    return 1;
  }
  nt_node_set_ref(ntm, id, field, nt_paren_peel(ntm, rc));
  return 1;
}

/* `(f; x).m(a)` -> `(f; x.m(a))`, `(f; M)::N` -> `(f; M::N)`, `v = (f; x)`
   -> `f; v = x`, `p((f; x))` -> `f; p(x)`, `class C < (f; x)` -> `f; class C < x`:
   a sequence in the place its owner evaluates first. Its statements run before anything else the owner does, so they move out ahead
   of the owner and the last expression takes the sequence's place, where
   every shape check and every root decision below reads it as it reads the
   plain form. The move repeats outward, and a sequence that ends up a
   statement is taken apart into the statements around it. An operand that is
   not evaluated first keeps its sequence: moving it would change the order. */
static int seq_stmts(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  int st = -1, n = 0;
  if (k == NK_ParenthesesNode) st = nt_ref(nt, id, "body");
  else if (k == NK_BeginNode && nt_ref(nt, id, "rescue_clause") < 0 && nt_ref(nt, id, "else_clause") < 0 &&
           nt_ref(nt, id, "ensure_clause") < 0)
    st = nt_ref(nt, id, "statements");
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode) return -1;
  const int *b = nt_arr(nt, st, "body", &n);
  return b && n > 1 ? st : -1;
}
/* a value nothing the sequence runs can change, and whose evaluation does nothing */
static int seq_inert(const NodeTable *nt, int n) {
  NodeKind k = nt_kind(nt, n);
  return nt_is_simple_literal_kind(k) || k == NK_SelfNode;
}
static int seq_first_of(const NodeTable *nt, int owner, const char *field, int id) {
  int n = 0; const int *v = nt_arr(nt, owner, field, &n);
  for (int i = 0; v && i < n; i++) {
    if (v[i] == id) return 1;
    if (!seq_inert(nt, v[i])) return 0;
  }
  return 0;
}
/* The expression that evaluates `id` before anything else it does, or -1 */
static int seq_owner(const NodeTable *nt, const int *par, int id) {
  int up = par[id];
  for (int d = 0; up >= 0 && d < 8; d++, id = up, up = par[up]) {
    switch (nt_kind(nt, up)) {
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
    case NK_ClassVariableWriteNode: case NK_ConstantWriteNode:
      return nt_ref(nt, up, "value") == id ? up : -1;
    case NK_AndNode: case NK_OrNode:
      return nt_ref(nt, up, "left") == id ? up : -1;
    case NK_ClassNode:
      /* (`class (g; M)::C < (f; x)` runs g first) */
      return nt_ref(nt, up, "superclass") == id && par[up] >= 0 && nt_kind(nt, par[up]) == NK_StatementsNode &&
             nt_kind(nt, nt_ref(nt, up, "constant_path")) == NK_ConstantReadNode ? up : -1;
    case NK_ConstantPathNode: {
      /* (the name a class, a module or a write defines is no value: its parent stays) */
      int by = par[up];
      return nt_ref(nt, up, "parent") == id && by >= 0 && nt_ref(nt, by, "constant_path") != up &&
             nt_ref(nt, by, "target") != up ? up : -1;
    }
    case NK_CallNode: {
      int r = nt_ref(nt, up, "receiver");
      if (r == id) return up;
      /* (`&.` tests the receiver first. A `&expr` whose to_proc is the program's may change what an argument reads:
         the arguments keep the form their order is planned on) */
      if (nt_safe_nav(nt, up) || nt_kind(nt, nt_ref(nt, up, "block")) == NK_BlockArgumentNode) return -1;
      return nt_ref(nt, up, "arguments") == id && (r < 0 || seq_inert(nt, r)) ? up : -1;
    }
    case NK_YieldNode: case NK_SuperNode: case NK_ReturnNode:
      return nt_ref(nt, up, "arguments") == id ? up : -1;
    case NK_ArrayNode:
      return seq_first_of(nt, up, "elements", id) ? up : -1;
    case NK_HashNode:
      return seq_first_of(nt, up, "elements", id) ? up : -1;
    case NK_KeywordHashNode:
      if (!seq_first_of(nt, up, "elements", id)) return -1;
      break;
    case NK_ArgumentsNode:
      if (!seq_first_of(nt, up, "arguments", id)) return -1;
      break;
    case NK_AssocNode:
      if (nt_ref(nt, up, "key") != id && !(nt_ref(nt, up, "value") == id && seq_inert(nt, nt_ref(nt, up, "key")))) return -1;
      break;
    default: return -1;
    }
  }
  return -1;
}
static int seq_operand_owner(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  int st = seq_stmts(nt, id);
  if (st < 0) return -1;
  const int *par = lower_parents(c, lc);
  if (id >= lc->parent_n || par[id] < 0) return -1;
  int n = 0; const int *b = nt_arr(nt, st, "body", &n);
  /* a class, a module or a def in the sequence: the load record reads where it stands */
  for (int i = 0; i + 1 < n; i++) {
    NodeKind k = nt_kind(nt, b[i]);
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefNode) return -1;
  }
  /* `self.m` may call a private method; `(f; self).m` may not */
  if (nt_kind(nt, b[n - 1]) == NK_SelfNode) return -1;
  int o = seq_owner(nt, par, id);
  if (o < 0 || par[o] < 0) return -1;
  /* what these read is the owner's own shape, not its value */
  int up = par[o];
  while (up >= 0 && (nt_kind(nt, up) == NK_StatementsNode || nt_kind(nt, up) == NK_ParenthesesNode)) up = par[up];
  return nt_kind(nt, up) == NK_MatchWriteNode || defined_asks_of(nt, par, lc->parent_n, o) ? -1 : o;
}
int desugar_seq_operand_left(Compiler *c, LowerCtx *lc, int id) {
  return seq_operand_owner(c, lc, id) >= 0;
}
int desugar_seq_operand_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int did = 0, o;
  while ((o = seq_operand_owner(c, lc, id)) >= 0) {
    int *par = (int *)lower_parents(c, lc);   /* kept true to the moves below */
    int st = seq_stmts(nt, id), n = 0;
    const int *b = nt_arr(nt, st, "body", &n);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)n);
    memcpy(nb, b, sizeof(int) * (size_t)n);
    int last = nb[n - 1], in = par[id], out = par[o], inert = 1;
    for (int i = 0; i + 1 < n && inert; i++) inert = seq_inert(nt, nb[i]);
    nt_replace_child(nt, in, id, last);
    /* statements that do nothing go: `(nil; x).m` is `x.m` */
    if (inert) { par[last] = in; free(nb); nt_node_set_arr(nt, st, "body", NULL, 0); return 1; }
    nb[n - 1] = o;
    nt_node_set_arr(nt, st, "body", nb, n);
    free(nb);
    nt_replace_child(nt, out, o, id);
    par[last] = in; par[o] = st; par[id] = out;
    did = 1;
  }
  int up = did ? lower_parents(c, lc)[id] : -1;
  if (up >= 0 && nt_kind(nt, up) == NK_StatementsNode) {
    int *par = (int *)lower_parents(c, lc);
    int st = seq_stmts(nt, id), n = 0, m = 0, w = 0;
    const int *b = nt_arr(nt, st, "body", &n), *u = nt_arr(nt, up, "body", &m);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(n + m));
    for (int i = 0; i < m; i++) {
      if (u[i] != id) { nb[w++] = u[i]; continue; }
      for (int j = 0; j < n; j++) { nb[w++] = b[j]; par[b[j]] = up; }
    }
    nt_node_set_arr(nt, up, "body", nb, w);
    nt_node_set_arr(nt, st, "body", NULL, 0);
    free(nb);
  }
  return did;
}

/* `v.methods(false)` (or `methods(nil)`) is `v.singleton_methods(false)` for every receiver: CRuby's
   Kernel#methods with a false argument answers the singleton list itself. A receiver whose class the run gives (a
   Class value that may be nil) had the singleton list's arms and not this form's, and the call raised
   NoMethodError. Not in a program that defines either name, whose own method a call may reach. */
static int own_methods_name(const char *v) {
  return !v || sp_streq(v, "methods") || sp_streq(v, "singleton_methods");
}
int desugar_own_methods_list_gate(Compiler *c, LowerCtx *lc) {
  (void)lc;
  const NodeTable *nt = c->nt;
  int any = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (own_methods_name(nt_str(nt, d, "name"))) return 0;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a) {
    int nn = nt_ref(nt, a, "new_name");
    if (own_methods_name(nn >= 0 ? nt_str(nt, nn, "value") : NULL)) return 0;
  }
  /* (nor where either name is written as a Symbol or String: `private :methods`, `undef methods`, a send by it) */
  NT_FOREACH_KIND(nt, NK_SymbolNode, s) {
    const char *v = nt_str(nt, s, "value");
    if (v && own_methods_name(v)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_StringNode, s) {
    const char *v = nt_str(nt, s, "content");
    if (v && own_methods_name(v)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *cn = nt_str(nt, k, "name");
    if (!cn) continue;
    if (sp_streq(cn, "methods")) any = 1;
    if (!sp_streq(cn, "define_method") && !sp_streq(cn, "alias_method") && !sp_streq(cn, "attr_reader") &&
        !sp_streq(cn, "attr_accessor"))
      continue;
    int an; const int *av = nt_call_args(nt, k, &an);
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      const char *v = ak == NK_SymbolNode ? nt_str(nt, av[i], "value") : ak == NK_StringNode ? nt_str(nt, av[i], "content") : NULL;
      if (own_methods_name(v)) return 0;
      if (!is_attr_reader_family(cn)) break;
    }
  }
  return any;
}
int desugar_own_methods_list_left(Compiler *c, LowerCtx *lc, int id) {
  (void)lc;
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "methods") || nt_ref(nt, id, "block") >= 0) return 0;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  return ac == 1 && (nt_kind(nt, av[0]) == NK_FalseNode || nt_kind(nt, av[0]) == NK_NilNode);
}
int desugar_own_methods_list_at(Compiler *c, LowerCtx *lc, int id) {
  if (!desugar_own_methods_list_left(c, lc, id)) return 0;
  NodeTable *nt = (NodeTable *)c->nt;
  int ac = 0; const int *av = nt_call_args(nt, id, &ac);
  /* (`nil`, the same falsy flag, as the false the singleton list's forms take) */
  if (nt_kind(nt, av[0]) == NK_NilNode) nt_node_reset_keep_loc(nt, av[0], "FalseNode");
  nt_node_set_str(nt, id, "name", "singleton_methods");
  return 1;
}

/* `Struct.send(:new, :a)`, `Data.public_send(:define, :x)`: a class
   maker reached through a literal-name send. The send is retargeted onto
   the direct call only inside the fixpoint, after the passes that register
   the class it makes have run, so `P = Data.send(:define, :x)` left P
   undefined and its first use raised NameError. Retarget these here, as
   the later pass would. So is `TCPSocket.send(:open, h, p)`, which has to be
   the call LW_SOCKET_OPEN reads (it runs again after this). And a method list or a method_defined? on any receiver
   (`K.public_send(:instance_methods)`, `x.send(:methods)`): the load record reads which of them the program holds, and
   where each runs, from the calls themselves, so one retargeted after it answered as of the load's end. Not where the
   program defines either name, or names one in a word that may define it or make it private (`alias send mine`,
   `class Object; private :methods; end`): the later pass, which knows the receiver, answers those. */
static int method_word_names(const NodeTable *nt, const char *mn) {
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a) {
    const char *nw = nt_str(nt, nt_ref(nt, a, "new_name"), "value");
    if (!nw || sp_streq(nw, mn)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, q) {
    const char *w = nt_str(nt, q, "name");
    if (!w) continue;
    int sent = is_send_family(w);   /* (`send(:alias_method, :send, :mine)`: what follows the sent name) */
    if (!sent && !is_attr_name(w) && !(sp_streq(w, "private") || sp_streq(w, "protected") || sp_streq(w, "private_class_method") ||
                sp_streq(w, "module_function") || sp_streq(w, "define_method") || sp_streq(w, "define_singleton_method") ||
                sp_streq(w, "alias_method"))) continue;
    int n, en;
    const int *av = nt_call_args(nt, q, &n);
    for (int i = sent; i < n; i++) {
      const int *ev = nt_kind(nt, av[i]) == NK_ArrayNode ? nt_arr(nt, av[i], "elements", &en) : (en = 1, av + i);
      for (int j = 0; j < en; j++) {
        const char *lit = vis_arg_name(nt, ev[j]);
        if (lit ? sp_streq(lit, mn) : !sent && i == 0 && nt_kind(nt, ev[j]) != NK_DefNode) return 1;
      }
    }
  }
  return 0;
}
static int send_method_list(const NodeTable *nt, int id, const char *mn) {
  if (!is_method_list(mn) && !is_method_defined_query(mn)) return 0;
  const char *sn = nt_str(nt, id, "name");
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (sp_streq(dn, sn) || sp_streq(dn, mn)) return 0;
  }
  return !method_word_names(nt, sn) && !method_word_names(nt, mn);
}
int desugar_send_class_makers_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *ntm = c->nt;
  const char *nm = nt_str(ntm, id, "name");
  if (!nm || !(is_send_family(nm))) return 0;
  int rv = nt_ref(ntm, id, "receiver");
  if (rv < 0) return 0;
  const char *rn = nt_kind(ntm, rv) == NK_ConstantReadNode ? key_name(c, rv) : NULL;
  int sac; const int *sav = nt_call_args(ntm, id, &sac);
  if (sac < 1 || sac - 1 > 64) return 0;
  const char *mn = vis_arg_name(ntm, sav[0]);
  if (mn && send_method_list(ntm, id, mn)) return 1;
  if (nt_kind(ntm, sav[0]) != NK_SymbolNode) return 0;
  if (!rn || !mn) return 0;
  return (sp_streq(mn, "new") && (sp_streq(rn, "Struct") || sp_streq(rn, "Class"))) ||
         (sp_streq(mn, "define") && sp_streq(rn, "Data")) ||
         (sp_streq(mn, "open") && nt_ref(ntm, id, "block") < 0 && sp_feature_required("socket") &&
          is_socket_constructor_class(top_level_const_name(ntm, rv)));
}
int desugar_send_class_makers_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntm = (NodeTable *)c->nt;
  if (!desugar_send_class_makers_left(c, lc, id)) return 0;
  int sac; const int *sav = nt_call_args(ntm, id, &sac);
  const char *mn = vis_arg_name(ntm, sav[0]);
  int rest[64], nrest = sac - 1;
  for (int k = 0; k < nrest; k++) rest[k] = sav[k + 1];
  int na = nt_new_node(ntm, "ArgumentsNode");
  if (na < 0) return 0;
  comp_grow_node_arrays(c);
  c->nscope[na] = c->nscope[id];
  nt_node_set_arr(ntm, na, "arguments", rest, nrest);
  char mbuf[64]; snprintf(mbuf, sizeof mbuf, "%s", mn);
  nt_node_set_str(ntm, id, "name", mbuf);
  nt_node_set_ref(ntm, id, "arguments", nrest > 0 ? na : -1);
  return 1;
}
/* `v.define(:a)`, `v.new(:a, :b)` on a value that may hold Data or Struct
   (an Array's element, a parameter, a call's answer): the record class the
   builder makes is a class of the program, made where `Data.define` or
   `Struct.new` is written on the constant, before any receiver's type is
   known, so the value's call reached a dispatch that knows no such method.
   Where the program reads the builtin as a value, the call becomes

     (__cvr = v; __cvr.equal?(Data) ? Data.define(:a) : __cvr.define(:a))

   the class made at the first arm, and anything else answering the call as
   written. Only member names written as Symbols (or Strings, for define),
   with a keyword_init written out for Struct; a block goes with both arms.
   Class.new and Module.new make a class of the program the same way, and
   Hash[...] is rewritten on the constant: `v.new`, `v.new(Base)` and
   `v.new { def m .. end }` take their arms, and `v[a: 1]` Hash's. A
   constant that holds the builtin (`K = Class`) is read as it. */
static int send_decl_name(const char *mn);
enum { CVR_DATA, CVR_STRUCT, CVR_CLASS, CVR_MODULE, CVR_HASH, CVR_N };
static int cvr_reads[CVR_N];   /* the program reads the builtin as a value (the gate's) */
static SpStrSet cvr_classes, cvr_hash_locals;   /* the program's class names, and the locals written `k = Hash` (the gate's) */
static SpStrSet cvr_consts[CVR_N];   /* the constants a statement of the program writes, once, the builtin into (`K = Class`) */
static const char *const cvr_builtin[CVR_N] = { "Data", "Struct", "Class", "Module", "Hash" };
static const char *const cvr_method[CVR_N] = { "define", "new", "new", "new", "[]" };
/* the builtin a value node writes out by its constant, or -1 */
static int cvr_const_of(const NodeTable *nt, int v) {
  const char *vn = top_level_const_name(nt, v);
  for (int b = 0; vn && b < CVR_N; b++) if (sp_streq(vn, cvr_builtin[b])) return cvr_reads[b] ? b : -1;
  return -1;
}
int desugar_class_value_record_builders_gate(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  memset(cvr_reads, 0, sizeof cvr_reads);
  unsigned char *not_held = sp_xcalloc((size_t)lc->n0 + 1, 1);   /* a receiver or a class test's operand: no value that holds the builtin */
  int own[CVR_N] = { 0 }, any = 0;
  for (int id = 0; id < lc->n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_CallNode) {
      int r = nt_ref(nt, id, "receiver");
      if (r >= 0 && r < lc->n0) not_held[r] = 1;
      /* nor the operand of a class test (`x.is_a?(Data)`), which hands
         the builtin to no receiver */
      const char *cn = nt_str(nt, id, "name");
      if (cn && (sp_streq(cn, "is_a?") || sp_streq(cn, "kind_of?") || sp_streq(cn, "instance_of?") ||
                 sp_streq(cn, "==") || sp_streq(cn, "!=") || sp_streq(cn, "===") || sp_streq(cn, "equal?") ||
                 sp_streq(cn, "<") || sp_streq(cn, "<=") || sp_streq(cn, ">") || sp_streq(cn, ">="))) {
        int ac = 0; const int *av = nt_call_args(nt, id, &ac);
        for (int i = 0; i < ac; i++) if (av[i] < lc->n0) not_held[av[i]] = 1;
      }
    }
    /* `when Data`, `rescue Data` test the class too */
    if (k == NK_WhenNode) {
      int cn = 0; const int *cv = nt_arr(nt, id, "conditions", &cn);
      for (int i = 0; i < cn; i++) if (cv[i] < lc->n0) not_held[cv[i]] = 1;
    }
    /* a constant of the program by the name is not the builtin */
    const char *dn = nt_is_class_or_mod_kind(k) ? class_def_key(c, id)
                   : k == NK_ConstantWriteNode ? nt_str(nt, id, "name") : NULL;
    for (int b = 0; dn && b < CVR_N; b++) own[b] |= sp_streq(dn, cvr_builtin[b]);
    if (nt_is_class_or_mod_kind(k)) {   /* (`class Struct` names the class it opens) */
      int cp = nt_ref(nt, id, "constant_path");
      if (cp >= 0 && cp < lc->n0) not_held[cp] = 1;
    }
  }
  for (int id = 0; id < lc->n0; id++) {
    const char *rn = not_held[id] ? NULL : top_level_const_name(nt, id);
    for (int b = 0; rn && b < CVR_N; b++)
      if (sp_streq(rn, cvr_builtin[b]) && !own[b] && lower_parents(c, lc)[id] >= 0) cvr_reads[b] = 1;   /* (not a node an edit dropped) */
  }
  free(not_held);
  for (int b = 0; b < CVR_N; b++) any |= cvr_reads[b];
  sp_strset_clear_owned(&cvr_classes);
  sp_strset_clear_owned(&cvr_hash_locals);
  if (cvr_reads[CVR_CLASS]) NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    const char *cn = class_def_key(c, k);
    if (cn) sp_strset_add_copy(&cvr_classes, cn, 64);
  }
  if (cvr_reads[CVR_HASH]) NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w)
    if (cvr_const_of(nt, nt_ref(nt, w, "value")) == CVR_HASH && nt_str(nt, w, "name")) sp_strset_add_copy(&cvr_hash_locals, nt_str(nt, w, "name"), 64);
  for (int b = 0; b < CVR_N; b++) sp_strset_clear_owned(&cvr_consts[b]);
  if (any) NT_FOREACH_KIND(nt, NK_ProgramNode, pr) {
    int body = nt_ref(nt, pr, "statements"), n = 0;
    const int *st = body >= 0 ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++) {
      int b = nt_kind(nt, st[i]) == NK_ConstantWriteNode ? cvr_const_of(nt, nt_ref(nt, st[i], "value")) : -1;
      const char *kn = b >= 0 ? nt_str(nt, st[i], "name") : NULL;
      if (kn && const_single_write(c, kn) == st[i]) sp_strset_add_copy(&cvr_consts[b], kn, 64);
    }
  }
  return any;
}
/* Does the code under n, `level` blocks inside the class body's block, use a local of the code around that block?
   Class.new with such a block is refused, where the value's call raises when it runs. */
static int cvr_captures(const NodeTable *nt, int n, int level) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k)) return 0;
  if (nt_str(nt, n, "name") && nt_int(nt, n, "depth", 0) > level) return 1;
  level += k == NK_BlockNode || k == NK_LambdaNode;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); ) if (cvr_captures(nt, ch, level)) return 1;
  return 0;
}
/* Does block blk (no parameters) hold a class body's statements: a def, or a
   declaration on self? */
static int cvr_class_body_block(const NodeTable *nt, int blk) {
  if (nt_kind(nt, blk) != NK_BlockNode || nt_ref(nt, blk, "parameters") >= 0) return 0;
  int body = nt_ref(nt, blk, "body"), n = 0;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  if (cvr_captures(nt, body, 0)) return 0;
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) == NK_DefNode) return 1;
    const char *nm = nt_kind(nt, st[i]) == NK_CallNode && nt_ref(nt, st[i], "receiver") < 0 ? nt_str(nt, st[i], "name") : NULL;
    if (nm && (send_decl_name(nm) || sp_streq(nm, "include") || sp_streq(nm, "extend"))) return 1;
  }
  return 0;
}
/* Is a constant read the superclass of a `Class.new(K)`: a class the program
   writes, Object or an exception class? */
static int cvr_super_const(const NodeTable *nt, int a) {
  const char *n = top_level_const_name(nt, a);
  return n && (sp_streq(n, "Object") || is_builtin_exception_name(n) || sp_strset_has(&cvr_classes, n));
}
/* `keyword_init: true` (false, nil) alone */
static int cvr_keyword_init(const NodeTable *nt, int kwh) {
  int n = 0; const int *el = nt_kind(nt, kwh) == NK_KeywordHashNode ? nt_arr(nt, kwh, "elements", &n) : NULL;
  if (n != 1 || nt_kind(nt, el[0]) != NK_AssocNode) return 0;
  int k = nt_ref(nt, el[0], "key");
  const char *kn = nt_kind(nt, k) == NK_SymbolNode ? nt_str(nt, k, "value") : NULL;
  NodeKind v = nt_kind(nt, nt_ref(nt, el[0], "value"));
  return kn && sp_streq(kn, "keyword_init") && (v == NK_TrueNode || v == NK_FalseNode || v == NK_NilNode);
}
/* may call id, by its name, arguments and block, be builder b's? */
static int cvr_shape(const NodeTable *nt, int id, int b) {
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, cvr_method[b])) return 0;
  int blk = nt_ref(nt, id, "block"), ac = 0;
  const int *av = nt_call_args(nt, id, &ac);
  if (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) return 0;
  switch (b) {
  case CVR_HASH:
    return blk < 0;
  case CVR_CLASS: case CVR_MODULE:
    if (blk >= 0 && !cvr_class_body_block(nt, blk)) return 0;
    return ac == 0 || (b == CVR_CLASS && ac == 1 && cvr_super_const(nt, av[0]));
  default: {
    if (b == CVR_STRUCT && ac > 1 && cvr_keyword_init(nt, av[ac - 1])) ac--;
    if (b == CVR_STRUCT && ac == 0) return 0;
    for (int i = 0; i < ac; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if (ak != NK_SymbolNode && !(b == CVR_DATA && ak == NK_StringNode)) return 0;
    }
    return 1;
  } }
}
/* the builder a constant receiver of call id holds (cvr_consts), or -1 */
static int cvr_const_builder(const NodeTable *nt, int id) {
  const char *kn = top_level_const_name(nt, nt_ref(nt, id, "receiver"));
  for (int b = 0; kn && b < CVR_N; b++) if (sp_strset_has(&cvr_consts[b], kn)) return cvr_shape(nt, id, b) ? b : -1;
  return -1;
}
/* Is recv `self.class`, by Object's own `class`, which can be read twice? */
static int cvr_self_class(const NodeTable *nt, int recv) {
  if (!nt_recv_self_class(nt, recv) || an_prog_meta_names_method("class")) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (nt_name_is(nt, d, SYM_CLASS)) return 0;
  return 1;
}
/* the builders (bit b of the mask) call id may be on a value */
static int cvr_builders_of(const NodeTable *nt, int id) {
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !(is_new_name(nm) || sp_streq(nm, "define") || sp_streq(nm, "[]")) || nt_int(nt, id, "cvr_split", 0) || nt_safe_nav(nt, id)) return 0;
  int r = nt_ref(nt, id, "receiver");
  NodeKind rk = nt_kind(nt, r);
  /* (a parenthesized sequence, `(w = Struct; w = nil if c; w).new(:a)`, too: the split reads the receiver once, into
     its local; and a condition that picks the builtin, `(c ? nil : Data).define(:a)`, or a write of one,
     `(k = c ? nil : Data).define(:a)`) */
  if (r < 0 || !(rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode || rk == NK_GlobalVariableReadNode ||
                 rk == NK_ClassVariableReadNode || rk == NK_CallNode || rk == NK_ParenthesesNode || rk == NK_IfNode ||
                 rk == NK_UnlessNode || rk == NK_LocalVariableWriteNode)) return 0;
  int m = 0;
  for (int b = 0; b < CVR_N; b++) if (cvr_reads[b] && cvr_shape(nt, id, b)) m |= 1 << b;
  if (m & (1 << CVR_HASH)) {
    /* an element read is far more often an Array's or a Hash's: only one with keywords, or of a local given the class */
    int ac = 0; const int *av = nt_call_args(nt, id, &ac);
    if (!(ac == 1 && nt_kind(nt, av[0]) == NK_KeywordHashNode) &&
        !(rk == NK_LocalVariableReadNode && sp_strset_has(&cvr_hash_locals, nt_str(nt, r, "name")))) m &= ~(1 << CVR_HASH);
  }
  return m;
}
int desugar_class_value_record_builders_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  return cvr_builders_of(nt, id) || cvr_const_builder(nt, id) >= 0;
}
int desugar_class_value_record_builders_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int kb = cvr_const_builder(nt, id);
  if (kb >= 0) {
    int at = nt->count;
    nt_node_set_ref(nt, id, "receiver", ast_const_read(nt, cvr_builtin[kb]));
    comp_grow_node_arrays(c);
    for (int k = at; k < nt->count; k++) c->nscope[k] = c->nscope[id];
    if (kb == CVR_HASH) hash_brackets_desugar(c, id, 0);
    return 1;
  }
  int m = cvr_builders_of(nt, id);
  if (!m) return 0;
  long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
  int base = nt->count;
  char tname[64];
  snprintf(tname, sizeof tname, "__cvr_%s", comp_node_tag(c, id));
  int recv = nt_ref(nt, id, "receiver");
  /* the arm on the constant: a copy of the call, its receiver the builtin */
  int arm[CVR_N];
  for (int b = 0; b < CVR_N; b++) {
    if (!(m & (1 << b))) continue;
    arm[b] = nt_clone_subtree(nt, id);
    if (arm[b] < 0) return 0;
    nt_node_set_ref(nt, arm[b], "receiver", ast_const_read(nt, cvr_builtin[b]));
    if (b == CVR_HASH) hash_brackets_desugar(c, arm[b], 0);
    if (b == CVR_CLASS || b == CVR_MODULE) nt_node_set_int(nt, arm[b], "cvr_arm", 1);
  }
  /* the call as written, on the local, in place */
  int keep = nt_new_node(nt, "CallNode");
  if (keep < 0) return 0;
  char mbuf[16]; snprintf(mbuf, sizeof mbuf, "%s", nt_str(nt, id, "name"));
  nt_node_set_str(nt, keep, "name", mbuf);
  /* (`self.class` stays written, which names the class to the passes that read it) */
  nt_node_set_ref(nt, keep, "receiver", cvr_self_class(nt, recv) ? nt_clone_subtree(nt, recv) : ast_lvar_read(nt, tname));
  nt_node_set_ref(nt, keep, "arguments", nt_ref(nt, id, "arguments"));
  nt_node_set_ref(nt, keep, "block", nt_ref(nt, id, "block"));
  nt_node_set_int(nt, keep, "cvr_split", 1);
  if (m & (1 << CVR_CLASS | 1 << CVR_MODULE)) nt_node_set_int(nt, keep, "cvr_arm", 1);
  int tail = keep;
  for (int b = CVR_N - 1; b >= 0; b--) {
    if (!(m & (1 << b))) continue;
    int test = te_call(nt, ast_lvar_read(nt, tname), "equal?", te_args1(nt, ast_const_read(nt, cvr_builtin[b])), -1);
    nt_mark_builtin_call(nt, test);   /* the compiler's identity test */
    int els = nt_new_node(nt, "ElseNode");
    nt_node_set_ref(nt, els, "statements", te_stmts1(nt, tail));
    int iff = nt_new_node(nt, "IfNode");
    nt_node_set_ref(nt, iff, "predicate", test);
    /* (Struct's keyword_init form, and a class body under a builtin, make one class for every evaluation: the first
       alone is given) */
    int ac = 0; const int *av = nt_call_args(nt, keep, &ac);
    int once = b == CVR_STRUCT ? ac > 1 && cvr_keyword_init(nt, av[ac - 1])
             : b == CVR_CLASS && ac == 1 && nt_ref(nt, keep, "block") >= 0 && !sp_strset_has(&cvr_classes, top_level_const_name(nt, av[0]));
    int first = once ? te_call(nt, -1, "__cvr_once", te_args1(nt, nt_new_int(nt, arm[b])), -1) : -1;
    if (once) nt_mark_builtin_call(nt, first);
    int two[2] = { first, arm[b] };
    nt_node_set_ref(nt, iff, "statements", once ? ast_stmts(nt, two, 2) : te_stmts1(nt, arm[b]));
    nt_node_set_ref(nt, iff, "subsequent", els);
    tail = iff;
  }
  int w = ast_lvar_write(nt, tname, recv);
  int body[2] = { w, tail };
  int st = ast_stmts(nt, body, 2);
  comp_grow_node_arrays(c);
  for (int k = base; k < nt->count; k++) {
    if (!nt_int(nt, k, "node_line", 0)) nt_node_set_int(nt, k, "node_line", line);
    if (!nt_int(nt, k, "node_file", 0)) nt_node_set_int(nt, k, "node_file", file);
    c->nscope[k] = c->nscope[id];
  }
  /* the call's node becomes the parentheses around the two, so what holds
     it holds them */
  nt_node_reset_keep_loc(nt, id, "ParenthesesNode");
  nt_node_set_ref(nt, id, "body", st);
  return 1;
}

/* `send(:attr_accessor, :v)`, `__send__(:define_method, :m) { }`,
   `public_send(:alias_method, :a, :b)` as a statement of a class or module
   body, on self (no receiver, `self.`, or the body's own class by its
   constant): a method made by a declaration reached through a literal-name
   send. The passes that register an attr, a define_method's block or an
   alias read the direct call, so the statement becomes it: left a send, the
   method was never made (`a.v = 3` raised NoMethodError at run time). All
   three sends reach these, which are public methods of Module. A send of a
   visibility word or of a mixin is not taken here: the load record reads
   those itself, as a word it cannot follow or a mixin it does not record,
   and they answer as written. A class that defines the send it is written
   with keeps its call. */
static int send_decl_name(const char *mn) {
  static const char *const names[] = { "attr_accessor", "attr_reader", "attr_writer", "attr", "define_method",
    "alias_method", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(mn, names[i])) return 1;
  return 0;
}
/* How many places in the program may bind a method named nm: a def, an alias, or a define_method, alias_method,
   define_singleton_method or attribute word that names it (one with a name it can't read counts for every name)? */
static int send_decl_bindings(const NodeTable *nt, const char *nm) {
  static const char *const binders[] = { "define_method", "alias_method", "define_singleton_method", "attr",
    "attr_reader", "attr_writer", "attr_accessor", NULL };
  int n = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d)
    if (nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), nm)) n++;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, al) {
    int nn = nt_ref(nt, al, "new_name");
    const char *v = nn >= 0 ? nt_str(nt, nn, "value") : NULL;
    if (!v || sp_streq(v, nm)) n++;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, cl) {
    const char *cn = nt_str(nt, cl, "name");
    int an = 0;
    const int *av = nt_call_args(nt, cl, &an);
    /* (a send of a binder by a literal name binds as the binder does: `__send__(:alias_method, :send, :__send__)`) */
    if (is_send_family(cn) && an >= 1 &&
        (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode))
      cn = nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_SymbolNode ? "value" : "content"), av++, an--;
    int b = 0;
    for (int i = 0; cn && binders[i] && !b; i++) b = sp_streq(cn, binders[i]);
    if (!b) continue;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if ((ak != NK_SymbolNode && ak != NK_StringNode) || sp_streq(nt_str(nt, av[i], ak == NK_SymbolNode ? "value" : "content"), nm)) { n++; break; }
      if (!sp_streq(cn, "attr") && strncmp(cn, "attr_", 5) != 0) break;   /* (only the attribute words name more than one) */
    }
  }
  return n;
}
/* Is the method body or parameter list n (of a def or block whose rest parameter is named rest) surely quiet: it
   can't hand the call on to Kernel's send or run a declaration? Only a short list of shapes counts, since Ruby also
   calls methods that are not written out (`===` for a when, `to_s` for an interpolation, `each` for a for loop,
   `initialize` for new): literals, locals, self, if/unless/and/or, an interpolated string, and calls to puts,
   print, p, inspect, to_s, ==, !=, !, nil?, and first, last, size, length or [] on the rest parameter. No ivar
   or global read counts, so the values the body reaches are only literals, self, the call's arguments and what
   these calls give. A name such a call runs (its own name, and to_s, inspect, ==, exception as it reaches them)
   must have no binding in the program, and send_decl_quiet_body also checks the hooks a builtin may run. */
static int send_decl_quiet(const NodeTable *nt, int n, const char *rest, int depth) {
  /* (an output call also runs the stream's write, `$stdout` may be the program's object; an inspect may run to_s,
     as Exception#inspect does; Exception#== asks the other value for exception, message and backtrace) */
  static const struct { const char *name, *runs[6]; int on_rest; } calls[] = {
    { "puts", { "to_s", "inspect", "to_ary", "write" }, 0 }, { "print", { "to_s", "write" }, 0 },
    { "p", { "inspect", "to_s", "write" }, 0 }, { "inspect", { "inspect", "to_s" }, 0 },
    { "to_s", { "to_s", "inspect" }, 0 }, { "==", { "==", "exception", "message", "backtrace" }, 0 },
    { "!=", { "!=", "==", "exception", "message", "backtrace" }, 0 }, { "!", { "!" }, 0 },
    { "nil?", { "nil?" }, 0 }, { "first", { NULL }, 1 }, { "last", { NULL }, 1 }, { "size", { NULL }, 1 },
    { "length", { NULL }, 1 }, { "[]", { NULL }, 1 }, { NULL, { NULL }, 0 } };
  if (n < 0) return 1;
  if (depth > 64) return 0;
  switch (nt_kind(nt, n)) {
    case NK_StatementsNode: case NK_ParenthesesNode: case NK_ParametersNode: case NK_RequiredParameterNode:
    case NK_OptionalParameterNode: case NK_RestParameterNode: case NK_LocalVariableReadNode: case NK_NilNode:
    case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_SymbolNode: case NK_StringNode:
    case NK_ArrayNode: case NK_ArgumentsNode: case NK_SelfNode: case NK_IfNode: case NK_UnlessNode: case NK_ElseNode:
    case NK_AndNode: case NK_OrNode:
      break;
    case NK_LocalVariableWriteNode:
      if (rest && nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), rest)) return 0;
      break;
    case NK_InterpolatedStringNode: case NK_EmbeddedStatementsNode:   /* (Array#to_s runs each element's inspect) */
      if (send_decl_bindings(nt, "to_s") || send_decl_bindings(nt, "inspect")) return 0;
      break;
    case NK_CallNode: {
      const char *cn = nt_str(nt, n, "name");
      int i = 0;
      while (cn && calls[i].name && !sp_streq(cn, calls[i].name)) i++;
      if (!cn || !calls[i].name || nt_ref(nt, n, "block") >= 0 || send_decl_bindings(nt, cn)) return 0;
      for (int j = 0; j < 6; j++) if (calls[i].runs[j] && send_decl_bindings(nt, calls[i].runs[j])) return 0;
      int rv = nt_ref(nt, n, "receiver");
      if (calls[i].on_rest && (!rest || rv < 0 || nt_kind(nt, rv) != NK_LocalVariableReadNode ||
                               !nt_str(nt, rv, "name") || !sp_streq(nt_str(nt, rv, "name"), rest))) return 0;
      if (calls[i].on_rest) {   /* (an index or count other than an Integer literal may run its to_int) */
        int an = 0;
        const int *av = nt_call_args(nt, n, &an);
        for (int j = 0; j < an; j++) if (nt_kind(nt, av[j]) != NK_IntegerNode) return 0;
      }
      if (!calls[i].on_rest && rv >= 0 && (sp_streq(cn, "puts") || sp_streq(cn, "print") || sp_streq(cn, "p"))) return 0;
      break;
    }
    default:
      return 0;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (!send_decl_quiet(nt, ch, rest, depth + 1)) return 0;
  return 1;
}
/* Is the def or block with parameters ps and body bd surely quiet (send_decl_quiet)? */
static int send_decl_quiet_body(const NodeTable *nt, int ps, int bd) {
  /* (any call may reach a method_missing that hands on, and a probe such as Array#== asks respond_to?; a builtin
     method may run one of these hooks on any value it reaches, such as Hash#== on its keys or Array#to_s on its
     elements) */
  static const char *const hooks[] = { "method_missing", "respond_to?", "respond_to_missing?", "to_s", "inspect",
    "==", "eql?", "hash", "<=>", "exception", "message", "backtrace", "write", "to_ary", "to_str", "to_int", NULL };
  for (int i = 0; hooks[i]; i++) if (send_decl_bindings(nt, hooks[i])) return 0;
  int r = ps >= 0 ? nt_ref(nt, ps, "rest") : -1;
  const char *rest = r >= 0 && nt_kind(nt, r) == NK_RestParameterNode ? nt_str(nt, r, "name") : NULL;
  return send_decl_quiet(nt, ps, rest, 0) && send_decl_quiet(nt, bd, rest, 0);
}
/* Does the statement x surely give its self a method nm, written before the class body's call at: a plain def
   (also as `private def`)? Only a statement that runs
   as it stands counts: under a condition, a loop, `and`, `defined?` or a block the call keeps the old rewrite. */
static int send_decl_gives(const NodeTable *nt, int x, const char *nm, int at) {
  if (x < 0 || !qc_written_before(nt, x, at)) return 0;
  NodeKind k = nt_kind(nt, x);
  if (k == NK_CallNode && nt_ref(nt, x, "receiver") < 0 && nt_ref(nt, x, "block") < 0 && nt_str(nt, x, "name") &&
      (sp_streq(nt_str(nt, x, "name"), "private") || sp_streq(nt_str(nt, x, "name"), "public"))) {
    int an = 0;
    const int *av = nt_call_args(nt, x, &an);
    if (an != 1 || nt_kind(nt, av[0]) != NK_DefNode) return 0;
    x = av[0], k = NK_DefNode;
  }
  if (k == NK_DefNode)
    return nt_ref(nt, x, "receiver") < 0 && nt_str(nt, x, "name") && sp_streq(nt_str(nt, x, "name"), nm) &&
           send_decl_quiet_body(nt, nt_ref(nt, x, "parameters"), nt_ref(nt, x, "body"));
  return 0;   /* (an alias counts never: its target may be Kernel's send under another name) */
}
/* Is the block bl surely quiet (send_decl_quiet)? Its `|*a|` list sits in a BlockParametersNode; any other kind of
   parameter list (numbered, `it`) does not count. */
static int send_decl_quiet_block(const NodeTable *nt, int bl) {
  int bp = nt_ref(nt, bl, "parameters");
  if (bp < 0) return send_decl_quiet_body(nt, -1, nt_ref(nt, bl, "body"));
  if (nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  return send_decl_quiet_body(nt, nt_ref(nt, bp, "parameters"), nt_ref(nt, bl, "body"));
}
/* Does the call x define nm with a block that does not hand on (`Object.define_method(:send) { |*a| ... }`)? */
static int send_decl_define_method_gives(const NodeTable *nt, int x, const char *nm) {
  int bl = nt_ref(nt, x, "block"), an = 0;
  const int *av = nt_call_args(nt, x, &an);
  NodeKind ak = an == 1 ? nt_kind(nt, av[0]) : NK_NilNode;
  return bl >= 0 && nt_kind(nt, bl) == NK_BlockNode && (ak == NK_SymbolNode || ak == NK_StringNode) &&
         sp_streq(nt_str(nt, av[0], ak == NK_SymbolNode ? "value" : "content"), nm) &&
         send_decl_quiet_block(nt, bl);
}
/* Is n the top-level constant cn (`::cn` too)? */
static int send_decl_root_const(const NodeTable *nt, int n, const char *cn) {
  NodeKind k = n >= 0 ? nt_kind(nt, n) : NK_NilNode;
  if (k == NK_ConstantPathNode && nt_ref(nt, n, "parent") >= 0) return 0;
  if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
  return nt_str(nt, n, "name") && sp_streq(nt_str(nt, n, "name"), cn);
}
/* Is n one of the classes the body's self (a class, or a module when is_mod) gets its methods from ahead of
   Kernel: Object and Module, and Class for a class? */
static int send_decl_root_of(const NodeTable *nt, int n, int is_mod) {
  return send_decl_root_const(nt, n, "Object") || send_decl_root_const(nt, n, "Module") ||
         (!is_mod && send_decl_root_const(nt, n, "Class"));
}
/* Does the program surely give the class body's self a method nm ahead of Kernel's before the call at runs? Only
   statements at the top level of the main file count: a def (Object's private method), a def in a reopening of
   Object, Module or Class, a define_method on one of them, or a def in a class_eval block on one of them. A program
   that removes or undefines nm anywhere keeps the old rewrite. */
static int send_decl_root_has(const NodeTable *nt, const char *nm, int at, int is_mod) {
  NT_FOREACH_KIND(nt, NK_UndefNode, u) { (void)u; return 0; }
  NT_FOREACH_KIND(nt, NK_PreExecutionNode, u) { (void)u; return 0; }   /* (a BEGIN body runs ahead of the text order) */
  /* (one binding of nm only: a second one may replace it with a send that hands on, `def send(*a) = __send__(*a)`) */
  if (send_decl_bindings(nt, nm) != 1) return 0;
  /* (a removal by name, `Object.__send__(:remove_method, :send)` or `method(:undef_method)`, a prepend, which may put
     Kernel ahead of Object, Module or Class (`Object.prepend(Kernel)`), and a send whose name is computed, which may
     be one of those, keep the old rewrite too) */
  static const char *const moves[] = { "remove_method", "undef_method", "prepend", "prepend_features", NULL };
  for (int i = 0; moves[i]; i++) {
    NT_FOREACH_KIND(nt, NK_SymbolNode, sy)
      if (nt_str(nt, sy, "value") && sp_streq(nt_str(nt, sy, "value"), moves[i])) return 0;
    NT_FOREACH_KIND(nt, NK_StringNode, sr)
      if (nt_str(nt, sr, "content") && sp_streq(nt_str(nt, sr, "content"), moves[i])) return 0;
    NT_FOREACH_KIND(nt, NK_CallNode, pc)
      if (i >= 2 && nt_str(nt, pc, "name") && sp_streq(nt_str(nt, pc, "name"), moves[i])) return 0;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, cl) {
    const char *cn = nt_str(nt, cl, "name");
    int an = 0;
    const int *av = nt_call_args(nt, cl, &an);
    if (is_send_family(cn) && (an == 0 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode))) return 0;
    if (!is_method_removal_name(cn)) continue;
    for (int i = 0; i < an; i++) {
      NodeKind ak = nt_kind(nt, av[i]);
      if ((ak != NK_SymbolNode && ak != NK_StringNode) || sp_streq(nt_str(nt, av[i], ak == NK_SymbolNode ? "value" : "content"), nm))
        return 0;
    }
  }
  NT_FOREACH_KIND(nt, NK_ProgramNode, pg) {
    int st = nt_ref(nt, pg, "statements"), sn = 0;
    const int *ss = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &sn) : NULL;
    for (int i = 0; i < sn; i++) {
      int x = ss[i], body = -1;
      NodeKind k = nt_kind(nt, x);
      if (k == NK_ClassNode) {
        if (send_decl_root_of(nt, nt_ref(nt, x, "constant_path"), is_mod)) body = nt_ref(nt, x, "body");
      } else if (k == NK_CallNode && nt_str(nt, x, "name") &&
                 send_decl_root_of(nt, nt_paren_single(nt, nt_ref(nt, x, "receiver")), is_mod) && qc_written_before(nt, x, at)) {
        const char *cn = nt_str(nt, x, "name");
        if (send_decl_bindings(nt, cn)) continue;   /* (the program's own class_eval or define_method may not run the block) */
        if (sp_streq(cn, "define_method") && send_decl_define_method_gives(nt, x, nm)) return 1;
        int bl = nt_ref(nt, x, "block");
        if (is_class_eval_family(cn) && bl >= 0 && nt_kind(nt, bl) == NK_BlockNode)
          body = nt_ref(nt, bl, "body");
      } else if (send_decl_gives(nt, x, nm, at)) return 1;
      if (body < 0) continue;
      int bn = 0;
      const int *bs = nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int j = 0; j < bn; j++) {
        int y = bs[j];
        if (send_decl_gives(nt, y, nm, at)) return 1;
        if (nt_kind(nt, y) == NK_CallNode && nt_ref(nt, y, "receiver") < 0 && nt_str(nt, y, "name") &&
            sp_streq(nt_str(nt, y, "name"), "define_method") && !send_decl_bindings(nt, "define_method") && qc_written_before(nt, y, at) &&
            send_decl_define_method_gives(nt, y, nm)) return 1;
        /* (count only defs that follow nothing but defs: another statement may leave the body early, `next if c`) */
        NodeKind yk = nt_kind(nt, y);
        int yan = 0;
        const int *yav = yk == NK_CallNode ? nt_call_args(nt, y, &yan) : NULL;
        int lit = yk == NK_CallNode && yan == 1 && (nt_kind(nt, yav[0]) == NK_SymbolNode || nt_kind(nt, yav[0]) == NK_StringNode);
        if (yk != NK_DefNode && !(lit && nt_str(nt, y, "name") && sp_streq(nt_str(nt, y, "name"), "define_method") &&
                                  nt_ref(nt, y, "receiver") < 0)) break;
      }
    }
    break;   /* (the main file only: a required file's order against the call is not known here) */
  }
  return 0;
}
/* Does the class or module of body owner, or a class above it the program
   writes, define a class method `nm` (`def self.send`, or a def of its
   `class << self`)? A module it extends may too, which the plain names do
   not tell: any module of the program that defines an instance method `nm`
   counts for every class. */
static int send_decl_class_has(const NodeTable *nt, int owner, const char *nm, int at) {
  if (send_decl_root_has(nt, nm, at, nt_kind(nt, owner) == NK_ModuleNode)) return 1;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    int b = class_def_body(nt, m), bn = 0;
    const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
    for (int j = 0; j < bn; j++)
      if (nt_kind(nt, bb[j]) == NK_DefNode && nt_ref(nt, bb[j], "receiver") < 0 && nt_str(nt, bb[j], "name") &&
          sp_streq(nt_str(nt, bb[j], "name"), nm)) return 1;
  }
  const char *cn = class_def_bare_name(nt, owner);
  for (int hop = 0; cn && hop < 16; hop++) {
    const char *sup = NULL;
    int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
    for (int dh = 0; dh < ndk; dh++) {
      NT_FOREACH_KIND(nt, dk[dh], m) {
        const char *mn = class_def_opens_frame(nt, m) ? class_def_bare_name(nt, m) : NULL;
        if (!mn || !sp_streq(mn, cn)) continue;
        int sc = class_def_super(nt, m);
        if (sc >= 0 && nt_str(nt, sc, "name")) sup = nt_str(nt, sc, "name");
        int b = class_def_body(nt, m), bn = 0;
        const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
        for (int j = 0; j < bn; j++) {
          int st = bb[j];
          if (nt_kind(nt, st) == NK_DefNode && nt_ref(nt, st, "receiver") >= 0 && nt_str(nt, st, "name") &&
              sp_streq(nt_str(nt, st, "name"), nm)) return 1;
          if (nt_kind(nt, st) != NK_SingletonClassNode) continue;
          int sb = nt_ref(nt, st, "body"), sn = 0;
          const int *ss = sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode ? nt_arr(nt, sb, "body", &sn) : NULL;
          for (int q = 0; q < sn; q++)
            if (nt_kind(nt, ss[q]) == NK_DefNode && nt_str(nt, ss[q], "name") && sp_streq(nt_str(nt, ss[q], "name"), nm)) return 1;
        }
      }
    }
    cn = sup;
  }
  return 0;
}
/* The statements of a plain `begin ... end` (no rescue or else; an ensure runs after them) that stands as a statement of the body:
   the body's own, as one written there is (NULL for any other node) */
static const int *body_send_decl_begin(const NodeTable *nt, int id, int *n) {
  *n = 0;
  if (nt_kind(nt, id) != NK_BeginNode || nt_ref(nt, id, "rescue_clause") >= 0 || nt_ref(nt, id, "else_clause") >= 0)
    return NULL;
  int b = nt_ref(nt, id, "statements");
  return b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", n) : NULL;
}
/* Is body owner's body, or the statements of a plain `begin` that stands in it (what a mixin hook's splice at
   `begin include M end` visits)? */
static int body_send_decl_own_body(Compiler *c, LowerCtx *lc, int owner, int body) {
  const NodeTable *nt = c->nt;
  int own = class_def_body(nt, owner);
  if (body == own) return 1;
  const int *par = lower_parents(c, lc);
  int bn;
  for (int b = body, hop = 0; b >= 0 && hop < 64; hop++) {
    int bg = par[b];
    if (bg < 0) return 0;
    /* (or an arm of a conditional or a loop that stands there, as body_send_decl_arms reads one: what a mixin hook's
       splice at `include M if c` visits) */
    NodeKind gk = nt_kind(nt, bg);
    if ((gk == NK_IfNode || gk == NK_UnlessNode || gk == NK_ElseNode || gk == NK_WhileNode || gk == NK_UntilNode) &&
        nt_ref(nt, bg, "statements") == b) {
      for (int up = par[bg]; up >= 0 && hop < 64; up = par[up], hop++) {
        NodeKind uk = nt_kind(nt, up);
        if (!((uk == NK_IfNode && nt_ref(nt, up, "subsequent") == bg) || (uk == NK_UnlessNode && nt_ref(nt, up, "else_clause") == bg)))
          break;
        bg = up;
      }
      if (gk == NK_ElseNode && bg == par[b]) return 0;
    }
    else if (!body_send_decl_begin(nt, bg, &bn) || nt_ref(nt, bg, "statements") != b) return 0;
    b = par[bg];
    if (b == own) return 1;
  }
  return 0;
}
/* The statement lists of a conditional or a loop that stands as a statement of the body (`if c then send(:define_method,
   :m) { } end`, an elsif and an else after it, a `while`'s body): self is the body's in them too. Into lists[], their
   count. */
static int body_send_decl_arms(const NodeTable *nt, int id, int *lists, int cap) {
  int n = 0;
  for (int hop = 0; id >= 0 && n < cap && hop < 64; hop++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode && k != NK_WhileNode && k != NK_UntilNode) break;
    int st = nt_ref(nt, id, "statements");
    if (st >= 0 && nt_kind(nt, st) == NK_StatementsNode) lists[n++] = st;
    id = k == NK_IfNode ? nt_ref(nt, id, "subsequent") : k == NK_UnlessNode ? nt_ref(nt, id, "else_clause") : -1;
  }
  return n;
}
int desugar_body_send_decl_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  int bn; const int *bb = body_send_decl_begin(nt, id, &bn);
  for (int i = 0; i < bn; i++) if (desugar_body_send_decl_left(c, lc, bb[i])) return 1;
  int arms[16], na = body_send_decl_arms(nt, id, arms, 16);
  for (int a = 0; a < na; a++) {
    int an = 0; const int *ab = nt_arr(nt, arms[a], "body", &an);
    for (int i = 0; i < an; i++) if (desugar_body_send_decl_left(c, lc, ab[i])) return 1;
  }
  if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !(is_send_family(nm))) return 0;
  int owner = lc->owner;
  NodeKind ok = owner >= 0 ? nt_kind(nt, owner) : NK_NilNode;
  if ((!nt_is_class_or_mod_kind(ok)) || !body_send_decl_own_body(c, lc, owner, lc->body)) return 0;
  int rv = nt_ref(nt, id, "receiver");
  if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) {
    const char *on = class_def_bare_name(nt, owner);
    if (nt_kind(nt, rv) != NK_ConstantReadNode || !on || !nt_str(nt, rv, "name") || !sp_streq(nt_str(nt, rv, "name"), on)) return 0;
  }
  if (!sp_streq(nm, "__send__")) {
    /* (a send's lowering defines no send, so only the nodes added since the
       last ask are scanned: a lowering's own, and a class_eval text's) */
    int w = sp_streq(nm, "public_send");
    if (!lc->send_defined[w]) {
      lc->send_defined[w] = ct_method_defined_from(nt, nm, lc->send_scanned[w]);
      lc->send_scanned[w] = nt->count;
    }
    if (lc->send_defined[w] && send_decl_class_has(nt, owner, nm, id)) return 0;
  }
  int sac; const int *sav = nt_call_args(nt, id, &sac);
  if (sac < 1 || sac - 1 > 64 || (nt_kind(nt, sav[0]) != NK_SymbolNode && nt_kind(nt, sav[0]) != NK_StringNode)) return 0;
  const char *mn = nt_str(nt, sav[0], nt_kind(nt, sav[0]) == NK_SymbolNode ? "value" : "content");   /* (`send("define_method", :m)` names it as the Symbol does) */
  return mn && send_decl_name(mn);
}
/* The send id, whose first argument is the literal name of a declaration, becomes the call of that name on self. */
static int send_decl_direct(Compiler *c, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int sac; const int *sav = nt_call_args(nt, id, &sac);
  char mbuf[32]; snprintf(mbuf, sizeof mbuf, "%s", nt_str(nt, sav[0], nt_kind(nt, sav[0]) == NK_SymbolNode ? "value" : "content"));
  int rest[64], nrest = sac - 1;
  for (int k = 0; k < nrest; k++) rest[k] = sav[k + 1];
  int na = nrest > 0 ? nt_new_node(nt, "ArgumentsNode") : -1;
  if (nrest > 0 && na < 0) return 0;
  if (na >= 0) {
    comp_grow_node_arrays(c);
    c->nscope[na] = c->nscope[id];
    nt_node_set_arr(nt, na, "arguments", rest, nrest);
  }
  int word = sav[0];
  nt_node_set_str(nt, id, "name", mbuf);
  nt_node_set_ref(nt, id, "arguments", na);
  nt_node_set_ref(nt, id, "receiver", -1);   /* (the body's own self: `private` and its kin take no receiver) */
  /* (the word sent, out of the tree now, no longer reads as a literal the program spells: a `:define_method` there
     made method_body_next_to_return take the program for one with a define_method of its own) */
  nt_node_reset_keep_loc(nt, word, "NilNode");
  return 1;
}
int desugar_body_send_decl_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!desugar_body_send_decl_left(c, lc, id)) return 0;
  int arms[16], narm = body_send_decl_arms(nt, id, arms, 16), adone = 0;
  for (int a = 0; a < narm; a++) {
    int an = 0; const int *ab = nt_arr(nt, arms[a], "body", &an);
    int *st = sp_xmalloc(sizeof(int) * (size_t)(an ? an : 1));
    memcpy(st, ab, sizeof(int) * (size_t)an);
    for (int i = 0; i < an; i++) adone |= desugar_body_send_decl_at(c, lc, st[i]);
    free(st);
  }
  if (narm) return adone;
  int bn; const int *bb = body_send_decl_begin(nt, id, &bn);
  if (bb) {
    /* (a copy: a statement a visit rewrites stays where it stood) */
    int *st = sp_xmalloc(sizeof(int) * (size_t)bn), done = 0;
    memcpy(st, bb, sizeof(int) * (size_t)bn);
    for (int i = 0; i < bn; i++) done |= desugar_body_send_decl_at(c, lc, st[i]);
    free(st);
    return done;
  }
  return send_decl_direct(c, id);
}
/* May the program have a method of its own named nm (send or its kin): a def or an alias of it, or a literal that
   spells the name for a definer to take? */
static int send_word_taken(const NodeTable *nt, const char *nm) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), nm)) return 1;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (nt_str(nt, y, "value") && sp_streq(nt_str(nt, y, "value"), nm)) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, t) if (nt_str(nt, t, "content") && sp_streq(nt_str(nt, t, "content"), nm)) return 1;
  return 0;
}
/* A declaration sent by a literal name to self in a def (`def add(n) = send(:attr_accessor, n)`), for a class body that
   calls the def: as in the body itself, the statement becomes the direct call, which the passes that run a def's
   declarations in the class read. Self is whatever it was, so a def no class calls raises as it did. The words that set
   a visibility are private methods, which public_send does not reach, and on a written `self.` they keep their path:
   where a method's visibility cannot be followed that one is refused, and the bare word is not. */
int desugar_def_send_decl_left(Compiler *c, LowerCtx *lc, int id) {
  static const char *const words[] = { "include", "prepend", "extend", "remove_method", "undef_method", "const_set",
    "private_class_method", "private_constant", NULL };
  static const char *const vis[] = { "private", "protected", "public", "module_function", NULL };
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int rv = nt_ref(nt, id, "receiver"), an = 0;
  if (!nm || !is_send_family(nm) || nt_safe_nav(nt, id) || (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode)) return 0;
  const int *av = nt_call_args(nt, id, &an);
  if (an < 1 || an - 1 > 64 || (nt_kind(nt, av[0]) != NK_SymbolNode && nt_kind(nt, av[0]) != NK_StringNode)) return 0;
  const char *mn = nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_SymbolNode ? "value" : "content");
  int hit = mn && send_decl_name(mn);
  for (int i = 0; mn && !hit && words[i]; i++) hit = sp_streq(mn, words[i]);
  for (int i = 0; mn && !hit && vis[i] && rv < 0 && !sp_streq(nm, "public_send"); i++) hit = sp_streq(mn, vis[i]);
  if (!hit) return 0;
  int *own = &lc->prog_memo[sp_streq(nm, "send") ? 0 : sp_streq(nm, "__send__") ? 1 : 2];
  if (*own < 0) *own = send_word_taken(nt, nm);
  if (*own) return 0;
  int dm = sp_streq(mn, "define_method");
  NodeKind dk = an > 1 ? nt_kind(nt, av[1]) : NK_NilNode;
  int dm_name = dk == NK_SymbolNode || dk == NK_StringNode || dk == NK_LocalVariableReadNode;
  const int *par = lower_parents(c, lc);
  for (int p = par[id], hop = 0; p >= 0 && hop < 4096; p = par[p], hop++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefinedNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
    /* (a define_method in a block, or with a name the run builds, raises where it runs when sent, and is refused when
       called directly) */
    if (dm && (nt_is_block_kind(k) || !dm_name)) return 0;
    if (k != NK_DefNode) continue;
    /* (a define_method in a def of the top level is refused ahead of the run, whoever calls it) */
    int up = par[p];
    return !dm || up < 0 || par[up] < 0 || nt_kind(nt, par[up]) != NK_ProgramNode;
  }
  return 0;
}
int desugar_def_send_decl_at(Compiler *c, LowerCtx *lc, int id) {
  return desugar_def_send_decl_left(c, lc, id) ? send_decl_direct(c, id) : 0;
}
/* `LIST.each { |m| include m }` as a statement of a class or module body (also extend and prepend, on self): the modules a
   constant Array literal the program writes once, or an Array literal, holds are mixed in one call at a time, in order.
   The mixin is resolved at compile time by its constant, so another list is refused where the block mixes in its
   parameter. */
static int mixin_each_encl(const NodeTable *nt, const int *par, int n) {
  for (int p = n >= 0 ? par[n] : -1; p >= 0; p = par[p]) if (nt_is_class_or_mod_kind(nt_kind(nt, p))) return p;
  return -1;
}
/* the mixin statement the block of the each call holds, and its name; -1 when the block is another shape */
/* A mixin call of local pn (`include m`) under node, through anything
   but a def, a class body, a block or a lambda: 1, with its name and read. */
static int mixin_each_nested(const NodeTable *nt, int node, const char *pn, int depth, const char **mname, int *param_read) {
  if (node < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode || nt_is_block_kind(k)) return 0;
  if (k == NK_CallNode && nt_ref(nt, node, "block") < 0) {
    const char *nm = nt_str(nt, node, "name");
    int mr = nt_ref(nt, node, "receiver");
    int an = 0; const int *av = nt_call_args(nt, node, &an);
    if (nm && is_mixin_call(nm) && (mr < 0 || nt_kind(nt, mr) == NK_SelfNode) && an == 1 &&
        nt_kind(nt, av[0]) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, av[0], "name"), pn)) {
      *mname = nm; *param_read = av[0];
      return 1;
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (mixin_each_nested(nt, ch, pn, depth + 1, mname, param_read)) return 1;
  return 0;
}
static int mixin_each_block_mixin(Compiler *c, const NodeTable *nt, int blk, const char **mname, int *param_read) {
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int body = nt_ref(nt, blk, "body");
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int bn = 0; const int *bs = nt_arr(nt, body, "body", &bn);
  const char *pn = block_param_name(c, blk, 0);
  if (!pn || block_param_name(c, blk, 1)) return 0;
  int hit = 0;
  for (int i = 0; i < bn; i++) {
    int st = bs[i];
    if (nt_kind(nt, st) != NK_CallNode) continue;
    const char *nm = nt_str(nt, st, "name");
    if (!nm || !is_mixin_call(nm)) continue;
    { int mr = nt_ref(nt, st, "receiver"); if (mr >= 0 && nt_kind(nt, mr) != NK_SelfNode) continue; }
    int an = 0; const int *av = nt_call_args(nt, st, &an);
    if (an != 1 || nt_kind(nt, av[0]) != NK_LocalVariableReadNode || !nt_str(nt, av[0], "name") || !sp_streq(nt_str(nt, av[0], "name"), pn)) continue;
    hit = 1;
    *mname = nm;
    *param_read = av[0];
    if (bn == 1) return 2;   /* the lone statement: expandable */
  }
  /* (a mixin of the parameter nested in the body, `begin include m end`,
     under an `if` or with a rescue: the body is unrolled, mixin_each_unroll) */
  if (!hit) for (int i = 0; i < bn && !hit; i++) hit = mixin_each_nested(nt, bs[i], pn, 0, mname, param_read);
  return hit;
}
/* Is `n` a statement list of a class or module body, directly or in an
   `if` / `unless` arm there */
static int mixin_each_body_list(const NodeTable *nt, const int *par, int n) {
  if (n < 0 || nt_kind(nt, n) != NK_StatementsNode) return 0;
  for (int p = par[n]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_or_mod_kind(k)) return 1;
    if (k != NK_IfNode && k != NK_UnlessNode && k != NK_ElseNode && k != NK_StatementsNode) return 0;
  }
  return 0;
}
/* A list of modules known at compile time, beyond what mixin_each_list reads:
   `.freeze`, `+`, a splat, a module path, and a frozen constant looked up as
   Ruby looks it up. A name is resolved where the list is written, in load
   order, and each module is returned as its path from the top. */
/* One reading of the program serves the lists of a pass: the load order, and
   the nodes the questions below look for, by the name each is about. */
typedef struct { int node, next; } MlLink;   /* (next: an index + 1) */
typedef struct {
  Compiler *c;
  const NodeTable *nt;
  int *par;
  int *seq, nseq;          /* each node's place in load order, 0 if unreached */
  char *cond;              /* may not run, or runs other than once */
  char path[64][256];      /* the modules, `A::B` from the top */
  int n;
  int count, cap;          /* the nodes seq, cond and par cover */
  unsigned version;        /* the table as the last list left it */
  unsigned long edits;
  int redefined, quiet_redefined, taken_each, taken_plus;   /* -1 until asked */
  int any_rewritten, any_mixed, hooks_made, hooks_loud;
  MlLink *link;
  int nlink, clink;
  /* defs and writes by the whole name, `A::B::X::`; the rest by the last name */
  SpStrIntMap defs, writes, modules, nested, rewritten, mixed, loud_on, quiet;
  /* for mixin_each_list, by the last name: how often it is defined and written, its one write node, and whether it
     is read other than as the receiver of an each */
  SpStrIntMap defined, set, set_at, read;
  char **key;   /* the keys made for defs and writes */
  int nkey, ckey;
} MixList;

static void ml_order(MixList *m, int node, char *seen, int cond, int depth) {
  if (node < 0 || depth > 2000 || m->seq[node]) return;
  m->seq[node] = ++m->nseq;
  m->cond[node] = (char)cond;
  NodeKind k = nt_kind(m->nt, node);
  if (k == NK_LoadNode) {
    int f = (int)nt_int(m->nt, node, "target_file", -1);
    if (f > 0 && f < nt_nroots(m->nt) && !seen[f]) { seen[f] = 1; ml_order(m, nt_root(m->nt, f), seen, cond, depth + 1); }
  }
  cond |= k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_CaseMatchNode || k == NK_WhileNode ||
          k == NK_UntilNode || k == NK_ForNode || k == NK_DefNode || k == NK_LambdaNode || nt_is_block_kind(k) ||
          k == NK_AndNode || k == NK_OrNode || k == NK_RescueModifierNode || k == NK_SingletonClassNode ||
          (k == NK_BeginNode && nt_ref(m->nt, node, "rescue_clause") >= 0);
  int ch;
  for (NtChildIter ci = nt_children(m->nt, node); nt_child_next(m->nt, &ci, &ch); ) ml_order(m, ch, seen, cond, depth + 1);
}
/* append `seg::` to a namespace key */
static void ml_add(char *key, size_t cap, const char *seg) {
  size_t n = strlen(key);
  if (n < cap) snprintf(key + n, cap - n, "%s::", seg ? seg : "?");
}
/* a header's path (`A::B` of `module A::B::C`); a rooted one starts the key over, and so does one whose first name no
   class or module body defines. Where a body does define it, which one Ruby finds is not told here. */
static void ml_header(MixList *m, int p, char *key, size_t cap) {
  const NodeTable *nt = m->nt;
  if (p < 0 || nt_kind(nt, p) != NK_ConstantPathNode) return;
  int up = nt_ref(nt, p, "parent");
  if (up < 0) { key[0] = 0; return; }
  if (nt_kind(nt, up) == NK_ConstantReadNode && key[0]) {
    if (sp_strint_get(&m->nested, nt_str(nt, up, "name"), 0)) m->any_rewritten = 1;
    else key[0] = 0;
  }
  ml_header(m, up, key, cap);
  ml_add(key, cap, nt_str(nt, up, "name"));
}
/* the namespace node is written in, "" for the top level */
static void ml_ns(MixList *m, int node, char *key, size_t cap) {
  int p = mixin_each_encl(m->nt, m->par, node);
  if (p < 0) { key[0] = 0; return; }
  ml_ns(m, p, key, cap);
  ml_header(m, nt_ref(m->nt, p, "constant_path"), key, cap);
  ml_add(key, cap, class_def_name(m->nt, p));
}
static int ml_mixin_call(const NodeTable *nt, int node);
static void ml_link(MixList *m, SpStrIntMap *map, const char *key, int node) {
  if (!key) return;
  SP_VEC_ENSURE(m->link, m->clink, m->nlink + 1, 64);
  m->link[m->nlink] = (MlLink){ node, sp_strint_get(map, key, 0) };
  sp_strint_put_ref(map, key, ++m->nlink, 64);
}
static void ml_ns(MixList *m, int node, char *key, size_t cap);
static void ml_header(MixList *m, int p, char *key, size_t cap);
static void ml_add(char *key, size_t cap, const char *seg);
/* link `node` under the whole name it defines, `nm` in namespace key ns */
static void ml_link_full(MixList *m, SpStrIntMap *map, char *ns, size_t cap, const char *nm, int node) {
  int nested = ns[0] != 0;
  ml_add(ns, cap, nm);
  SP_VEC_ENSURE(m->key, m->ckey, m->nkey + 1, 64);
  char *k = m->key[m->nkey++] = sp_xstrdup(ns);
  ml_link(m, map, k, node);
  if (nested) sp_strint_put_ref(&m->nested, nm, 1, 64);
}
/* the names defined or written inside a class or module body, or by a compact header */
static void ml_nested_names(MixList *m) {
  const NodeTable *nt = m->nt;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], d) {
    const char *cn = class_def_is_module(nt, d) || class_def_is_class(nt, d) ? class_def_name(nt, d) : NULL;
    int cp = nt_ref(nt, d, "constant_path");
    if (cn && (mixin_each_encl(nt, m->par, d) >= 0 || (cp >= 0 && nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0)))
      sp_strint_put_ref(&m->nested, cn, 1, 64);
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w)
    if (nt_str(nt, w, "name") && mixin_each_encl(nt, m->par, w) >= 0) sp_strint_put_ref(&m->nested, nt_str(nt, w, "name"), 1, 64);
}
/* The nodes the questions look for: definitions and constant writes by
   name, what can write a name where this reading does not look, and the
   mixins made from outside a body. */
static void ml_index(MixList *m) {
  const NodeTable *nt = m->nt;
  int ndk = 0; const NodeKind *dk = class_def_kinds(&ndk);
  char ns[256];
  ml_nested_names(m);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], d) {
    const char *cn = class_def_is_module(nt, d) || class_def_is_class(nt, d) ? class_def_name(nt, d) : NULL;
    if (!cn) continue;
    if (nt_kind(nt, d) == NK_ModuleNode) ml_link(m, &m->modules, cn, d);
    ml_ns(m, d, ns, sizeof ns);
    ml_header(m, nt_ref(nt, d, "constant_path"), ns, sizeof ns);
    ml_link_full(m, &m->defs, ns, sizeof ns, cn, d);
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    ml_ns(m, w, ns, sizeof ns);
    ml_link_full(m, &m->writes, ns, sizeof ns, nt_str(nt, w, "name"), w);
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) { int t = nt_ref(nt, w, "target"); if (t >= 0) ml_link(m, &m->rewritten, nt_str(nt, t, "name"), w); }
  static const NodeKind written[] = { NK_ConstantPathTargetNode, NK_ConstantTargetNode, NK_ConstantOrWriteNode,
                                      NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode };
  for (size_t i = 0; i < sizeof written / sizeof *written; i++)
    NT_FOREACH_KIND(nt, written[i], w) ml_link(m, &m->rewritten, nt_str(nt, w, "name"), w);
  static const NodeKind pathed[] = { NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (size_t i = 0; i < sizeof pathed / sizeof *pathed; i++)
    NT_FOREACH_KIND(nt, pathed[i], w) { int t = nt_ref(nt, w, "target"); if (t >= 0) ml_link(m, &m->rewritten, nt_str(nt, t, "name"), w); }
  /* (`method(:const_set)` and its kin: the call that writes is not seen) */
  NT_FOREACH_KIND(nt, NK_SymbolNode, s) {
    const char *v = nt_str(nt, s, "value");
    if (!v || !(sp_streq(v, "const_set") || sp_streq(v, "remove_const"))) continue;
    int a = m->par[s], k = a >= 0 ? m->par[a] : -1, an = 0;
    const char *kn = k >= 0 && nt_kind(nt, k) == NK_CallNode ? nt_str(nt, k, "name") : NULL;
    const int *av = kn ? nt_call_args(nt, k, &an) : NULL;
    if (!(kn && is_send_family(kn) && an > 0 && av[0] == s)) m->any_rewritten = 1;
  }
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (nt_str(nt, d, "name") && sp_streq(nt_str(nt, d, "name"), "const_missing")) m->any_rewritten = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *cn = nt_str(nt, k, "name");
    if (!cn) continue;
    int an = 0; const int *av = nt_call_args(nt, k, &an);
    int at = 0, r = nt_ref(nt, k, "receiver");
    /* (a mixin onto a class by name, or onto a value) */
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode && ml_mixin_call(nt, k)) {
      if (!nt_is_const_ref_kind(nt_kind(nt, r))) m->any_mixed = 1;
      else ml_link(m, &m->mixed, nt_str(nt, r, "name"), k);
    }
    if (is_send_family(cn) && an > 0) {
      if (nt_kind(nt, av[0]) == NK_SymbolNode) { cn = nt_str(nt, av[0], "value"); at = 1; }
      /* (a name only the run tells, with a name or a value to hand on, sent to a class, a module or self) */
      else if (nt_kind(nt, av[0]) != NK_StringNode && an >= 2 &&
               (r < 0 || nt_kind(nt, r) == NK_SelfNode || nt_is_const_ref_kind(nt_kind(nt, r)))) m->any_rewritten = 1;
      else if (nt_kind(nt, av[0]) == NK_StringNode) { cn = nt_str(nt, av[0], "content"); at = 1; }
    }
    /* (text evaluated may write a constant) */
    if (is_code_eval_name(cn) && an > at)
      m->any_rewritten = 1;
    if (!cn || !(sp_streq(cn, "const_set") || sp_streq(cn, "remove_const") || sp_streq(cn, "autoload")) || an <= at) continue;
    const char *w = nt_kind(nt, av[at]) == NK_SymbolNode ? nt_str(nt, av[at], "value") :
                    nt_kind(nt, av[at]) == NK_StringNode ? nt_str(nt, av[at], "content") : NULL;
    if (w) ml_link(m, &m->rewritten, w, k);
    else m->any_rewritten = 1;
  }
}
/* Something that can write `nm` where this reading does not look */
static int ml_name_rewritten(MixList *m, const char *nm) {
  return m->any_rewritten || sp_strint_get(&m->rewritten, nm, 0);
}
/* What `nm` of namespace ns is before `at` runs: 0 nothing, 'm' a module,
   'c' a class, 'w' one constant write (in *write), -1 more than that. */
static int ml_member(MixList *m, const char *ns, const char *nm, int at, int *write) {
  const NodeTable *nt = m->nt;
  char key[256];
  int got = 0, nw = 0, maybe = 0, w0 = -1;
  snprintf(key, sizeof key, "%s", ns);
  ml_add(key, sizeof key, nm);
  for (int i = sp_strint_get(&m->defs, key, 0); i; i = m->link[i - 1].next) {
    int d = m->link[i - 1].node;
    if (!m->seq[d] || m->seq[d] > at) continue;
    if (m->cond[d]) { maybe = 1; continue; }
    int kind = class_def_is_module(nt, d) ? 'm' : 'c';
    got = got && got != kind ? -1 : kind;
  }
  for (int i = sp_strint_get(&m->writes, key, 0); i; i = m->link[i - 1].next) {
    nw++;
    w0 = m->link[i - 1].node;
  }
  if (nw) got = got || nw > 1 || !m->seq[w0] || m->seq[w0] > at || m->cond[w0] ? -1 : 'w';
  if (write && nw) *write = w0;
  return got ? got : maybe ? -1 : 0;
}
/* Is a constant of this name defined inside some class or module? */
static int ml_nested_def(MixList *m, const char *nm) {
  return sp_strint_get(&m->nested, nm, 0);
}
/* the key of the class or module p itself, `A::B::` */
static void ml_own(MixList *m, int p, char *key, size_t cap) {
  ml_ns(m, p, key, cap);
  ml_header(m, nt_ref(m->nt, p, "constant_path"), key, cap);
  ml_add(key, cap, class_def_name(m->nt, p));
}
/* Does the mixin call (or a send of one) stand in this body ahead of `at`? */
static int ml_mixin_call(const NodeTable *nt, int node) {
  if (nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (!nm) return 0;
  if (sp_streq(nm, "include") || sp_streq(nm, "prepend")) return 1;
  if (!is_send_family(nm)) return 0;
  int an = 0; const int *av = nt_call_args(nt, node, &an);
  if (an < 1) return 0;
  if (nt_kind(nt, av[0]) != NK_SymbolNode) return 1;
  const char *sym = nt_str(nt, av[0], "value");
  return sym && (sp_streq(sym, "include") || sp_streq(sym, "prepend"));
}
static int ml_body_mixes(MixList *m, int node, int at, int depth) {
  const NodeTable *nt = m->nt;
  if (node < 0 || depth > 200 || m->seq[node] >= at) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
  if (ml_mixin_call(nt, node)) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (ml_body_mixes(m, ch, at, depth + 1)) return 1;
  return 0;
}
/* Can the class or module around `site` find a constant through a
   superclass or a mixin, ahead of the top level? */
static int ml_has_ancestors(MixList *m, int site) {
  const NodeTable *nt = m->nt;
  int own = mixin_each_encl(nt, m->par, site);
  if (own < 0) return 0;
  char ok[256] = "", key[256];
  ml_own(m, own, ok, sizeof ok);
  const char *on = class_def_name(nt, own);
  (void)key;
  for (int i = sp_strint_get(&m->defs, ok, 0); i; i = m->link[i - 1].next) {
    int d = m->link[i - 1].node;
    if (class_def_is_class(nt, d) && nt_ref(nt, d, "superclass") >= 0) return 1;
    if (ml_body_mixes(m, class_def_body(nt, d), m->seq[site], 0)) return 1;
  }
  /* (a mixin from outside the body) */
  return m->any_mixed || sp_strint_get(&m->mixed, on, 0);
}
/* Resolve the constant reference `ref`, read at `site`, to its path: its
   kind as ml_member reports it, 'b' for a builtin module, 0 or -1 when it
   cannot be told. */
static int ml_const(MixList *m, int ref, int site, char *path, size_t cap, int *write) {
  const NodeTable *nt = m->nt;
  const char *nm = nt_str(nt, ref, "name");
  if (!nm) return -1;
  int at = m->seq[site];
  char ns[256] = "";
  if (nt_kind(nt, ref) == NK_ConstantPathNode) {
    int up = nt_ref(nt, ref, "parent");
    if (up >= 0) {
      if (nt_kind(nt, up) != NK_ConstantReadNode && nt_kind(nt, up) != NK_ConstantPathNode) return -1;
      char head[256];
      int k = ml_const(m, up, site, head, sizeof head, NULL);
      if (k != 'm' && k != 'c') return -1;
      snprintf(ns, sizeof ns, "%s::", head);
    }
    if (ml_name_rewritten(m, nm)) return -1;
    int k = ml_member(m, ns, nm, at, write);
    snprintf(path, cap, "%s%s", ns, nm);
    return k;
  }
  if (nt_kind(nt, ref) != NK_ConstantReadNode || ml_name_rewritten(m, nm)) return -1;
  for (int p = mixin_each_encl(nt, m->par, site); p >= 0; p = mixin_each_encl(nt, m->par, p)) {
    ns[0] = 0;
    ml_ns(m, p, ns, sizeof ns);
    ml_header(m, nt_ref(nt, p, "constant_path"), ns, sizeof ns);
    ml_add(ns, sizeof ns, class_def_name(nt, p));
    int k = ml_member(m, ns, nm, at, write);
    if (k) { snprintf(path, cap, "%s%s", ns, nm); return k; }
  }
  snprintf(path, cap, "%s", nm);
  int nested = ml_nested_def(m, nm);
  if (nested && ml_has_ancestors(m, site)) return -1;
  int k = ml_member(m, "", nm, at, write);
  if (!k && !nested && is_builtin_module_name(nm)) {
    return sp_strint_get(&m->modules, nm, 0) ? 'm' : 'b';
  }
  return k;
}
/* The modules the list expression `e`, read at `site`, holds: appended to
   m->path. 0 when the list is not one the compiler can tell. */
static int ml_taken(const NodeTable *nt, const int *par, const char *op);
static int ml_redefined(const NodeTable *nt, const int *par);
static int ml_quiet_redefined(const NodeTable *nt);
static int ml_list(MixList *m, int e, int site, int depth) {
  const NodeTable *nt = m->nt;
  if (e < 0 || depth > 16) return 0;
  switch (nt_kind(nt, e)) {
  case NK_ParenthesesNode: {
    int b = nt_ref(nt, e, "body"), bn = 0;
    if (b < 0 || nt_kind(nt, b) != NK_StatementsNode) return ml_list(m, b, site, depth + 1);
    const int *bs = nt_arr(nt, b, "body", &bn);
    return bn == 1 && ml_list(m, bs[0], site, depth + 1);
  }
  case NK_CallNode: {
    const char *nm = nt_str(nt, e, "name");
    int r = nt_ref(nt, e, "receiver"), an = 0;
    const int *av = nt_call_args(nt, e, &an);
    if (!nm || r < 0 || nt_safe_nav(nt, e) || nt_ref(nt, e, "block") >= 0) return 0;
    if (sp_streq(nm, "freeze") && !an) return ml_list(m, r, site, depth + 1);
    if (sp_streq(nm, "+") && an == 1) {
      int a = av[0];
      if (m->taken_plus < 0) m->taken_plus = ml_taken(nt, m->par, "+");
      if (m->taken_plus) return 0;
      return ml_list(m, r, site, depth + 1) && ml_list(m, a, site, depth + 1);
    }
    return 0;
  }
  case NK_ArrayNode: {
    int n = 0; const int *el = nt_arr(nt, e, "elements", &n);
    for (int i = 0; i < n; i++) {
      if (nt_kind(nt, el[i]) == NK_SplatNode) {
        if (!ml_list(m, nt_ref(nt, el[i], "expression"), site, depth + 1)) return 0;
        continue;
      }
      if (m->n >= 64) return 0;
      int k = ml_const(m, el[i], site, m->path[m->n], sizeof m->path[0], NULL);
      if (k != 'm' && k != 'b') return 0;
      m->n++;
    }
    return 1;
  }
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    char path[256];
    int w = -1;
    if (ml_const(m, e, site, path, sizeof path, &w) != 'w') return 0;
    /* (frozen, so no read of the constant changes it) */
    int v = nt_ref(nt, w, "value");
    const char *vn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
    if (!vn || !sp_streq(vn, "freeze")) return 0;
    int p = m->par[w];
    if (p < 0 || nt_kind(nt, p) != NK_StatementsNode || !(mixin_each_body_list(nt, m->par, p) || prog_is_root_stmts(m->c, p))) return 0;
    return ml_list(m, v, w, depth + 1);
  }
  default:
    return 0;
  }
}
/* Does the program assign a constant of the name `cn`? */
static int ml_const_assigned(const NodeTable *nt, const char *cn) {
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (wn && sp_streq(wn, cn)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    int t = nt_ref(nt, w, "target");
    const char *wn = t >= 0 ? nt_str(nt, t, "name") : NULL;
    if (wn && sp_streq(wn, cn)) return 1;
  }
  return 0;
}
/* A class outside Array and its ancestors, under a name the program never assigns. */
static int ml_other_class(const NodeTable *nt, int cls) {
  const char *cn = class_def_name(nt, cls);
  return cn && !sp_streq(cn, "Array") && !is_object_root(cn) && !ml_const_assigned(nt, cn);
}
/* The class (including a singleton class), module, block or def containing n, or -1 at the top level. */
static int ml_definee(const NodeTable *nt, const int *par, int n) {
  for (int p = par[n], d = 0; p >= 0 && d < 200; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (nt_is_class_mod_def_kind(k) || k == NK_SingletonClassNode || k == NK_LambdaNode || nt_is_block_kind(k)) return p;
  }
  return -1;
}
/* Peel literal sends and leave first at the first argument of the underlying call. */
static const char *ml_call_name(const NodeTable *nt, int call, int *first) {
  const char *nm = nt_str(nt, call, "name");
  int an = 0; const int *av = nt_call_args(nt, call, &an);
  *first = 0;
  while (is_send_family(nm) && *first < an) {
    /* A splat supplying the selector can also supply the arguments.
       Leave it in the argument range when the name is unknown. */
    if (nt_kind(nt, av[*first]) == NK_SplatNode) return NULL;
    nm = an_literal_name(nt, av[(*first)++]);
  }
  return nm;
}
/* An exec block can use a value passed to it as the mixin target, even
   when its own receiver is unrelated to Array. A computed send or an
   opaque block cannot rule that out. */
static int ml_exec_mixes(const NodeTable *nt, int node, int depth) {
  if (node < 0 || depth > 200) return 1;
  if (nt_kind(nt, node) == NK_CallNode) {
    int first;
    const char *nm = ml_call_name(nt, node, &first);
    if (!nm || is_send_family(nm) || is_mixin_call(nm) || is_hook_protocol_name(nm)) return 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (ml_exec_mixes(nt, ch, depth + 1)) return 1;
  return 0;
}
/* Does mixin call `call`, of a module an expression names, reach something that is surely not Array: a class of the
   program written as its target, or the top level */
static int ml_mixes_elsewhere(const NodeTable *nt, const int *par, int call, int r) {
  if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) {
    const char *rn = nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    NT_FOREACH_KIND(nt, NK_ClassNode, k) if (rn && class_def_name(nt, k) && sp_streq(class_def_name(nt, k), rn)) return ml_other_class(nt, k);
    return 0;
  }
  for (int p = par[call], d = 0; p >= 0 && d < 200; p = par[p], d++) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ClassNode) return ml_other_class(nt, p);
    if (k == NK_ModuleNode || k == NK_DefNode || k == NK_SingletonClassNode) return 0;
  }
  return 1;
}
/* A helper can pass its module as self without naming it. In a module
   body or its def self.foo, compare names across reopenings. Otherwise
   the call site can supply self. */
static int ml_self_may_be(const NodeTable *nt, const int *par, int call, const char *mn) {
  int in = ml_definee(nt, par, call);
  if (in >= 0 && nt_kind(nt, in) == NK_DefNode) {
    int r = nt_ref(nt, in, "receiver");
    if (r >= 0 && nt_kind(nt, r) == NK_SelfNode) in = ml_definee(nt, par, in);
  }
  const char *owner = in >= 0 && nt_kind(nt, in) == NK_ModuleNode ? class_def_name(nt, in) : NULL;
  return !owner || sp_streq(owner, mn);
}
/* A module's singleton methods can come from an extend, then from
   includes and prepends of the extended modules. Follow those names
   across reopenings. The worklist also breaks cycles (extend self).
   Return 0 when an assigned name prevents identifying the helper. */
static int ml_helper_sources(const NodeTable *nt, const int *par, const char *mn, SpNameList *helpers) {
  for (int i = -1; i < helpers->n; i++) {
    const char *into = i < 0 ? mn : helpers->v[i];
    NT_FOREACH_KIND(nt, NK_CallNode, c) {
      int first;
      const char *name = ml_call_name(nt, c, &first);
      if (!name || !is_mixin_call(name)) continue;
      int r = nt_ref(nt, c, "receiver"), singleton = 0;
      if (r < 0 || nt_kind(nt, r) == NK_SelfNode) {
        r = ml_definee(nt, par, c);
        if (r >= 0 && nt_kind(nt, r) == NK_SingletonClassNode) {
          singleton = 1;
          int expr = nt_ref(nt, r, "expression");
          r = expr >= 0 && nt_kind(nt, expr) == NK_SelfNode ? ml_definee(nt, par, r) : expr;
        }
      }
      if ((i < 0) != (singleton || is_extend_name(name))) continue;
      /* An unknown receiver (for example self in an exec block) can
         still be the target. Exclude only a known different owner. */
      const char *target = NULL;
      if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r))) target = nt_str(nt, r, "name");
      else if (r >= 0 && nt_is_class_or_mod_kind(nt_kind(nt, r))) target = class_def_name(nt, r);
      if (target && !sp_streq(target, into) && !ml_const_assigned(nt, target)) continue;
      int an = 0; const int *av = nt_call_args(nt, c, &an);
      for (int a = first; a < an; a++) {
        NodeKind k = nt_kind(nt, av[a]);
        if (k == NK_SelfNode) sp_namelist_add(helpers, into, 4);
        else if (nt_is_const_ref_kind(k)) {
          const char *helper = nt_str(nt, av[a], "name");
          if (!helper || ml_const_assigned(nt, helper)) return 0;
          sp_namelist_add(helpers, helper, 4);
        }
      }
    }
  }
  return 1;
}
/* A computed send can take either mixin role. Only treat arbitrary
   expressions as aliases of the module in code that can run on it. */
static int ml_indirect_escape(const NodeTable *nt, const int *par, const char *mn, SpNameList *helpers) {
  int scanned = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, c) {
    int first;
    const char *nm = ml_call_name(nt, c, &first);
    if ((nm && !is_mixin_call(nm) && !is_hook_protocol_name(nm)) || !nt_int(nt, c, "node_line", 0)) continue;
    int r = nt_ref(nt, c, "receiver");
    int an = 0; const int *av = nt_call_args(nt, c, &an);
    /* The module is the argument of target.prepend(mod), but the
       receiver of mod.prepend_features(target). A local or a call
       such as itself can carry the module in either position. */
    int local_send = 0;
    if (!nm) {
      int in = mixin_each_encl(nt, par, c);
      const char *owner = in >= 0 && nt_kind(nt, in) == NK_ModuleNode ? class_def_name(nt, in) : NULL;
      if (owner && ml_self_may_be(nt, par, c, mn)) {
        if (sp_streq(owner, mn)) local_send = 1;
        else {
          if (!scanned && !ml_helper_sources(nt, par, mn, helpers)) return 1;
          scanned = 1;
          local_send = sp_namelist_has(helpers, owner);
        }
      }
    }
    int on_self = r < 0 || nt_kind(nt, r) == NK_SelfNode;
    int hook = nm && is_hook_protocol_name(nm);
    if ((hook || local_send) && an > first && (r < 0 || !nt_is_const_ref_kind(nt_kind(nt, r))) &&
        !ml_mixes_elsewhere(nt, par, c, av[first]) && ml_self_may_be(nt, par, c, mn)) return 1;
    if (hook) continue;
    if (ml_mixes_elsewhere(nt, par, c, r)) continue;
    for (int i = first; i < an; i++) {
      NodeKind k = nt_kind(nt, av[i]);
      if (k == NK_SelfNode) {
        /* extend self exposes methods on the module itself. */
        if (on_self && is_extend_name(nm)) continue;
        if (ml_self_may_be(nt, par, c, mn)) return 1;
      }
      else if ((nm || local_send) && !nt_is_const_ref_kind(k)) return 1;
    }
  }
  return 0;
}
/* May module `mod`, which defines a list method, be prepended to what the compiler cannot name? It may where the
   program mixes in a module an expression names, or uses the module's own name other than as a mixin of another
   class or module (and then of that one, the same way) */
static int ml_module_escapes(const NodeTable *nt, const int *par, int mod, int depth) {
  const char *mn = class_def_name(nt, mod);
  if (!mn || depth > 8 || is_builtin_module_name(mn) || ml_const_assigned(nt, mn)) return 1;
  SpNameList helpers = {0};
  int escapes = ml_indirect_escape(nt, par, mn, &helpers);
  sp_namelist_free(&helpers);
  if (escapes) return 1;
  for (int u = 0; u < nt->count; u++) {
    if (!nt_is_const_ref_kind(nt_kind(nt, u))) continue;
    const char *un = nt_str(nt, u, "name");
    if (!un || !sp_streq(un, mn)) continue;
    int p = par[u];
    if (p < 0) continue;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ModuleNode || pk == NK_ClassNode || pk == NK_ConstantPathNode || pk == NK_StatementsNode) continue;
    if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == u) {
      const char *rn = nt_str(nt, p, "name");
      if (rn && (is_hook_protocol_name(rn) || is_send_family(rn) || object_self_only_method(rn))) return 1;
      continue;
    }
    if (pk != NK_ArgumentsNode || par[p] < 0 || nt_kind(nt, par[p]) != NK_CallNode) return 1;
    int call = par[p], first;
    const char *nm = ml_call_name(nt, call, &first);
    if (!nm || !is_mixin_call(nm)) return 1;
    int r = nt_ref(nt, call, "receiver"), into = -1;
    if (r >= 0 && nt_kind(nt, r) != NK_SelfNode) {
      if (!nt_is_const_ref_kind(nt_kind(nt, r))) return 1;
      const char *rn = nt_str(nt, r, "name");
      NT_FOREACH_KIND(nt, NK_ClassNode, k) if (rn && class_def_name(nt, k) && sp_streq(class_def_name(nt, k), rn)) into = k;
      NT_FOREACH_KIND(nt, NK_ModuleNode, k) if (rn && class_def_name(nt, k) && sp_streq(class_def_name(nt, k), rn)) into = k;
      if (into < 0) return 1;
    }
    else into = ml_definee(nt, par, call);
    if (into < 0) continue;
    if (nt_kind(nt, into) == NK_ClassNode) { if (!ml_other_class(nt, into)) return 1; }
    else if (nt_kind(nt, into) != NK_ModuleNode || (into != mod && ml_module_escapes(nt, par, into, depth + 1))) return 1;
  }
  return 0;
}
/* May a definition written at `node` stand for Array's method `op` (`each` or `+`)? */
static int ml_def_takes(const NodeTable *nt, const int *par, int node, int recv, const char *op) {
  int in = -1;
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    in = ml_definee(nt, par, node);
    if (in < 0) return 0;
    /* In class << self, look up self where the singleton class opens.
       For class << expr, check the expression like an explicit receiver. */
    if (nt_kind(nt, in) == NK_SingletonClassNode) {
      recv = nt_ref(nt, in, "expression");
      if (recv < 0) return 1;
      if (nt_kind(nt, recv) == NK_SelfNode) in = ml_definee(nt, par, in);
    }
  }
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) {
    if (!nt_is_const_ref_kind(nt_kind(nt, recv))) return 1;
    const char *rn = nt_str(nt, recv, "name");
    NT_FOREACH_KIND(nt, NK_ClassNode, k) if (rn && class_def_name(nt, k) && sp_streq(class_def_name(nt, k), rn)) return !ml_other_class(nt, k);
    NT_FOREACH_KIND(nt, NK_ModuleNode, k) if (rn && class_def_name(nt, k) && sp_streq(class_def_name(nt, k), rn))
      return sp_streq(op, "+") || ml_module_escapes(nt, par, k, 0);
    return 1;
  }
  if (in < 0) return 1;
  if (nt_kind(nt, in) == NK_ClassNode) return !ml_other_class(nt, in);
  if (nt_kind(nt, in) == NK_ModuleNode) return sp_streq(op, "+") || ml_module_escapes(nt, par, in, 0);
  return 1;
}
/* Does a definition of the program's stand where a list's `op` (`each` or `+`) could find it? A def, an alias, a
   define_method or an attr of the name outside a class that is surely not Array, one of a name only the run tells,
   or an eval of a String */
static int ml_taken(const NodeTable *nt, const int *par, const char *op) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && sp_streq(dn, op) && ml_def_takes(nt, par, d, nt_ref(nt, d, "receiver"), op)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) {
    const char *dn = an_literal_name(nt, nt_ref(nt, d, "new_name"));
    if ((!dn || sp_streq(dn, op)) && ml_def_takes(nt, par, d, -1, op)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    int un = 0; const int *names = nt_arr(nt, u, "names", &un);
    for (int i = 0; i < un; i++) {
      const char *w = an_literal_name(nt, names[i]);
      if ((!w || sp_streq(w, op)) && ml_def_takes(nt, par, u, -1, op)) return 1;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    int first;
    const char *nm = ml_call_name(nt, k, &first);
    if (!nm) {
      /* (a send to Array of a name only the run tells) */
      int r = nt_ref(nt, k, "receiver");
      const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
      if (rn && (sp_streq(rn, "Array") || ml_const_assigned(nt, rn))) return 1;
      continue;
    }
    int an = 0; const int *av = nt_call_args(nt, k, &an);
    int r = nt_ref(nt, k, "receiver");
    if (is_code_eval_name(nm) || is_class_exec_name(nm)) {
      if (an <= first) continue;
      /* An eval string can name any class. Exec arguments are block
         values. In a class or module body self names the body owner,
         so the usual definition check applies to implicit calls too. */
      if (is_code_eval_name(nm)) return 1;
      int block = nt_ref(nt, k, "block");
      if (block < 0 || nt_kind(nt, block) != NK_BlockNode || ml_exec_mixes(nt, block, 0)) return 1;
      if ((r < 0 || nt_kind(nt, r) == NK_SelfNode) && ml_definee(nt, par, k) < 0) return 1;
      if (ml_def_takes(nt, par, k, r, op)) return 1;
      continue;
    }
    int definer = sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method") || sp_streq(nm, "alias_method") ||
                  sp_streq(nm, "undef_method") || sp_streq(nm, "remove_method");
    if (!definer && !is_attr_reader_family(nm) && !sp_streq(nm, "attr")) continue;
    int hit = 0;
    for (int i = first; i < an && !hit; i++) {
      const char *w = an_literal_name(nt, av[i]);
      hit = w ? sp_streq(w, op) : definer;
      if (definer && !is_method_removal_name(nm)) break;
    }
    if (hit && ml_def_takes(nt, par, k, r, op)) return 1;
  }
  return 0;
}
/* A program that redefines a mixin call or `freeze` has no list read: a def, or an alias, alias_method, define_method,
   attr or undef of the name anywhere. (Array's freeze is Kernel's, so a definition in Object or Kernel counts too.) */
static int ml_mixin_name(const char *n) {
  return n && (sp_streq(n, "include") || sp_streq(n, "extend") || sp_streq(n, "prepend") || sp_streq(n, "freeze"));
}
static int ml_redefined(const NodeTable *nt, const int *par) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (ml_mixin_name(nt_str(nt, d, "name"))) return 1;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) if (ml_mixin_name(an_literal_name(nt, nt_ref(nt, d, "new_name")))) return 1;
  NT_FOREACH_KIND(nt, NK_UndefNode, u) {
    int un = 0; const int *names = nt_arr(nt, u, "names", &un);
    for (int i = 0; i < un; i++) if (ml_mixin_name(an_literal_name(nt, names[i]))) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    int first;
    const char *nm = ml_call_name(nt, k, &first);
    if (!nm || !(sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method") || sp_streq(nm, "alias_method") ||
                 sp_streq(nm, "undef_method") || sp_streq(nm, "remove_method") || sp_streq(nm, "attr") ||
                 is_attr_reader_family(nm))) continue;
    int an = 0; const int *av = nt_call_args(nt, k, &an);
    for (int i = first; i < an; i++) if (ml_mixin_name(an_literal_name(nt, av[i]))) return 1;
    /* (a name only the run tells, defined on Module or Class) */
    int r = nt_ref(nt, k, "receiver");
    const char *rn = r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r)) ? nt_str(nt, r, "name") : NULL;
    if (an > first && !an_literal_name(nt, av[first]) && rn &&
        (sp_streq(rn, "Module") || sp_streq(rn, "Class") || sp_streq(rn, "Object") || sp_streq(rn, "Kernel"))) return 1;
  }
  return ml_taken(nt, par, "freeze");
}
/* Can `node` run ahead of the list's later modules without seeing whether
   they are there? Accepted: method definitions, attr_* and define_method of
   literal names, and printing literals and locals. In the each's block
   (`mixes`), a mixin of the block parameter and `<<` too. Anything else,
   a node of another kind included, is taken to see them. */
static int ml_quiet(const NodeTable *nt, int node, int mixes, int depth) {
  if (node < 0) return 1;
  if (depth > 200) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return nt_ref(nt, node, "receiver") < 0 || nt_kind(nt, nt_ref(nt, node, "receiver")) == NK_SelfNode;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    if (!nm) return 0;
    int an = 0; const int *av = nt_call_args(nt, node, &an);
    int r = nt_ref(nt, node, "receiver"), blk = nt_ref(nt, node, "block");
    int plain = r < 0 || nt_kind(nt, r) == NK_SelfNode || nt_kind(nt, r) == NK_LocalVariableReadNode;
    if (sp_streq(nm, "attr_accessor") || sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_writer") ||
        sp_streq(nm, "attr") || sp_streq(nm, "define_method")) {
      for (int i = 0; i < an; i++)
        if (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode) return 0;
      return plain && (blk < 0 || (sp_streq(nm, "define_method") && nt_kind(nt, blk) == NK_BlockNode));
    }
    if (blk >= 0) return 0;
    if (sp_streq(nm, "name")) return plain && !an;
    if (mixes && is_mixin_call(nm))
      return (r < 0 || nt_kind(nt, r) == NK_SelfNode) && an == 1 && nt_kind(nt, av[0]) == NK_LocalVariableReadNode;
    if (mixes && sp_streq(nm, "<<"))
      return r >= 0 && ml_quiet(nt, r, mixes, depth + 1) && an == 1 && ml_quiet(nt, av[0], mixes, depth + 1);
    if (!(r < 0 && (sp_streq(nm, "p") || sp_streq(nm, "puts") || sp_streq(nm, "print") || sp_streq(nm, "pp")))) return 0;
  }
  else if (!(k == NK_StatementsNode || k == NK_ArgumentsNode || k == NK_SymbolNode || k == NK_StringNode ||
             k == NK_InterpolatedStringNode || k == NK_EmbeddedStatementsNode || k == NK_IntegerNode ||
             k == NK_TrueNode || k == NK_FalseNode || k == NK_NilNode || k == NK_ArrayNode || k == NK_HashNode ||
             k == NK_AssocNode || k == NK_KeywordHashNode || k == NK_SelfNode || k == NK_LocalVariableReadNode ||
             k == NK_ConstantReadNode || k == NK_InstanceVariableReadNode ||
             (mixes && k == NK_GlobalVariableReadNode)))
    return 0;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (!ml_quiet(nt, ch, mixes, depth + 1)) return 0;
  return 1;
}
/* A program whose own method stands where the accepted calls would print,
   name or define */
static int ml_quiet_redefined(const NodeTable *nt) {
  static const char *const own[] = { "p", "puts", "print", "pp", "name", "to_s", "inspect", "attr", "attr_accessor",
    "attr_reader", "attr_writer", "define_method", "method_added", "const_added", NULL };
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    int singleton = nt_ref(nt, d, "receiver") >= 0;
    for (int i = 0; dn && own[i]; i++)
      if (sp_streq(dn, own[i]) && (singleton || i < 4 || i >= 7)) return 1;
  }
  return 0;
}
/* The modules a mixin call under `node` names, appended to owners; 0 when
   one is named by an expression, or they are too many */
static int ml_mixed_by(const NodeTable *nt, int node, char (*owners)[256], int *no, int cap, int depth) {
  if (node < 0) return 1;
  if (depth > 200) return 0;
  const char *nm = nt_kind(nt, node) == NK_CallNode ? nt_str(nt, node, "name") : NULL;
  if (nm && is_mixin_call(nm)) {
    int an = 0; const int *av = nt_call_args(nt, node, &an);
    for (int a = 0; a < an; a++) {
      if (nt_kind(nt, av[a]) == NK_SelfNode) continue;
      const char *w = nt_is_const_ref_kind(nt_kind(nt, av[a])) ? nt_str(nt, av[a], "name") : NULL;
      if (!w) return 0;
      int seen = 0;
      for (int i = 0; i < *no && !seen; i++) seen = sp_streq(owners[i], w);
      if (seen) continue;
      if (*no >= cap) return 0;
      snprintf(owners[(*no)++], sizeof owners[0], "%s", w);
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (!ml_mixed_by(nt, ch, owners, no, cap, depth + 1)) return 0;
  return 1;
}
/* The `included do` and `prepended do` blocks of a module body are quiet */
static int ml_blocks_quiet(const NodeTable *nt, int mod) {
  int body = class_def_body(nt, mod), bn = 0;
  const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int i = 0; i < bn; i++) {
    if (nt_kind(nt, bs[i]) != NK_CallNode) continue;
    const char *nm = nt_str(nt, bs[i], "name");
    int blk = nt_ref(nt, bs[i], "block"), an = 0;
    nt_call_args(nt, bs[i], &an);
    if (nm && blk >= 0 && !an && (sp_streq(nm, "included") || sp_streq(nm, "prepended")) &&
        !ml_quiet(nt, nt_ref(nt, blk, "body"), 0, 0)) return 0;
  }
  return 1;
}
/* The program's hooks that are not quiet: by the module each is written on,
   or for all where it is on every module, or made some other way. */
static void ml_hooks(MixList *m) {
  const NodeTable *nt = m->nt;
  m->hooks_made = 1;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!is_mixin_hook_name(nt_str(nt, d, "name"))) continue;
    const char *on = NULL;
    int r = nt_ref(nt, d, "receiver"), own = mixin_each_encl(nt, m->par, d);
    if (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r))) on = nt_str(nt, r, "name");
    else if (own >= 0) on = class_def_name(nt, own);
    if (ml_quiet(nt, nt_ref(nt, d, "body"), 0, 0)) continue;
    if (!on || sp_streq(on, "Module") || sp_streq(on, "Object") || sp_streq(on, "Kernel") || sp_streq(on, "Class")) m->hooks_loud = 1;
    else ml_link(m, &m->loud_on, on, d);
  }
  /* (a hook made some other way is not read) */
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *nm = nt_str(nt, k, "name");
    if (!nm || !(sp_streq(nm, "define_singleton_method") || is_alias_method_name(nm) || sp_streq(nm, "define_method"))) continue;
    int an = 0; const int *av = nt_call_args(nt, k, &an);
    const char *made = an < 1 ? NULL : nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value")
      : nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (is_mixin_hook_name(made) || (an >= 1 && !made && sp_streq(nm, "define_singleton_method"))) m->hooks_loud = 1;
  }
}
/* Is every hook that mixing in the module at `path` runs quiet? Its own
   (`def self.included`, `def M.included`, an `included do` block) and those
   of each module it mixes in or extends, however deep. */
static int ml_hooks_quiet(MixList *m, const char *path) {
  const NodeTable *nt = m->nt;
  enum { CAP = 128 };
  char (*owners)[256] = sp_xmalloc(sizeof *owners * CAP);
  int no = 0, quiet = 1;
  const char *leaf0 = strrchr(path, ':');
  snprintf(owners[no++], sizeof owners[0], "%s", leaf0 ? leaf0 + 1 : path);
  if (m->hooks_made < 0) ml_hooks(m);
  /* (asked once for a name: modules of one last name in many namespaces) */
  int kept = sp_strint_get(&m->quiet, owners[0], 0);
  if (kept) { free(owners); return kept > 0; }
  for (int o = 0; o < no && quiet; o++) {
    for (int i = sp_strint_get(&m->modules, owners[o], 0); i; i = m->link[i - 1].next) {
      int d = m->link[i - 1].node;
      if (!ml_blocks_quiet(nt, d) || !ml_mixed_by(nt, class_def_body(nt, d), owners, &no, CAP, 0)) { quiet = 0; break; }
    }
  }
  if (m->hooks_loud) quiet = 0;
  for (int i = 0; i < no && quiet; i++) if (sp_strint_get(&m->loud_on, owners[i], 0)) quiet = 0;
  sp_strint_put_copy(&m->quiet, owners[0], quiet ? 1 : -1, 64);
  free(owners);
  return quiet;
}
/* a count by name */
static void ml_count(SpStrIntMap *map, const char *nm) {
  if (nm) sp_strint_put_ref(map, nm, sp_strint_get(map, nm, 0) + 1, 64);
}
static void ml_index_names(MixList *m) {
  const NodeTable *nt = m->nt;
  NT_FOREACH_KIND(nt, NK_ModuleNode, d) ml_count(&m->defined, class_def_name(nt, d));
  NT_FOREACH_KIND(nt, NK_ClassNode, d) ml_count(&m->defined, class_def_name(nt, d));
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *nm = nt_str(nt, w, "name");
    ml_count(&m->defined, nm);
    ml_count(&m->set, nm);
    if (nm) sp_strint_put_ref(&m->set_at, nm, w + 1, 64);
  }
  NT_FOREACH_KIND(nt, NK_ConstantOrWriteNode, w) ml_count(&m->set, nt_str(nt, w, "name"));
  NT_FOREACH_KIND(nt, NK_ConstantOperatorWriteNode, w) ml_count(&m->set, nt_str(nt, w, "name"));
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) { int t = nt_ref(nt, w, "target"); if (t >= 0) ml_count(&m->set, nt_str(nt, t, "name")); }
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, k) {
    const char *nm = nt_str(nt, k, "name");
    if (!nm || nt_int(nt, k, "mixin_each_tail", 0)) continue;   /* (the list read an earlier expansion left as its body's value) */
    int pp = m->par[k];
    if (pp < 0 || nt_kind(nt, pp) != NK_CallNode || nt_ref(nt, pp, "receiver") != k || !nt_name_is(nt, pp, SYM_EACH))
      sp_strint_put_ref(&m->read, nm, 1, 64);
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathNode, k) if (nt_str(nt, k, "name")) sp_strint_put_ref(&m->read, nt_str(nt, k, "name"), 1, 64);
}
static int mixin_each_list(const MixList *m, int each, int recv, int *mods, int cap) {
  const NodeTable *nt = m->nt;
  int arr = recv;
  if (nt_kind(nt, recv) == NK_ConstantReadNode) {
    const char *cn = nt_str(nt, recv, "name");
    int w0 = sp_strint_get(&m->set_at, cn, 0) - 1;
    if (sp_strint_get(&m->set, cn, 0) != 1 || w0 < 0) return -1;
    /* (the write is seen from the body: at the top level, or in the body's module or one around it) */
    int we = mixin_each_encl(nt, m->par, w0);
    if (we >= 0) {
      int vis = 0;
      for (int e = mixin_each_encl(nt, m->par, each); e >= 0 && !vis; e = mixin_each_encl(nt, m->par, e)) vis = e == we;
      if (!vis) return -1;
    }
    arr = nt_ref(nt, w0, "value");
    /* (an Array nothing reaches but each: the constant is read only as the receiver of an each, through no alias) */
    if (sp_strint_get(&m->read, cn, 0)) return -1;
  }
  if (arr < 0 || nt_kind(nt, arr) != NK_ArrayNode) return -1;
  int n = 0; const int *el = nt_arr(nt, arr, "elements", &n);
  if (n < 1 || n > cap) return -1;
  for (int i = 0; i < n; i++) {
    /* (a constant read where the body reads it: a name the program defines once) */
    if (nt_kind(nt, el[i]) != NK_ConstantReadNode || !nt_str(nt, el[i], "name") || sp_strint_get(&m->defined, nt_str(nt, el[i], "name"), 0) != 1) return -1;
    mods[i] = el[i];
  }
  return n;
}
/* The pass's reading of the program, made again only where the table was
   changed by other than the lists' own rewrites (ml_keep). */
static MixList *g_mix;
static int g_mix_builds;
static int ml_current(const NodeTable *nt) {
  return g_mix && g_mix->nt == nt && g_mix->count == nt->count && g_mix->version == nt->version && g_mix->edits == nt->edits;
}
static void ml_free(void) {
  if (!g_mix) return;
  sp_strint_free_refs(&g_mix->defs);
  sp_strint_free_refs(&g_mix->writes);
  sp_strint_free_refs(&g_mix->defined);
  sp_strint_free_refs(&g_mix->set);
  sp_strint_free_refs(&g_mix->set_at);
  sp_strint_free_refs(&g_mix->read);
  sp_strint_free_refs(&g_mix->modules);
  sp_strint_free_refs(&g_mix->nested);
  sp_strint_clear_owned(&g_mix->quiet);
  sp_strint_free_refs(&g_mix->quiet);
  for (int i = 0; i < g_mix->nkey; i++) free(g_mix->key[i]);
  free(g_mix->key);
  sp_strint_free_refs(&g_mix->rewritten);
  sp_strint_free_refs(&g_mix->mixed);
  sp_strint_free_refs(&g_mix->loud_on);
  free(g_mix->link);
  free(g_mix->par);
  free(g_mix->seq);
  free(g_mix->cond);
  free(g_mix);
  g_mix = NULL;
}
static MixList *ml_begin(Compiler *c, int site) {
  if (ml_current(c->nt) && g_mix->c == c && site < g_mix->count) { g_mix->n = 0; return g_mix; }
  ml_free();
  MixList *m = g_mix = sp_xcalloc(1, sizeof *m);
  g_mix_builds++;
  m->c = c;
  m->nt = c->nt;
  m->par = an_parent_map(c->nt);
  if (!m->par) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  m->count = m->cap = c->nt->count;
  m->version = c->nt->version;
  m->edits = c->nt->edits;
  m->redefined = m->quiet_redefined = m->taken_each = m->taken_plus = m->hooks_made = -1;
  m->seq = sp_xcalloc((size_t)c->nt->count, sizeof(int));
  m->cond = sp_xcalloc((size_t)c->nt->count, 1);
  char *seen = sp_xcalloc((size_t)nt_nroots(c->nt) + 1, 1);
  seen[0] = 1;
  ml_order(m, c->nt->root_id, seen, 0, 0);
  free(seen);
  ml_index(m);
  ml_index_names(m);
  return m;
}
/* A list's rewrite added nodes where `host` stood: each takes its place in
   load order and its parent, and the reading stays good. */
static void ml_keep(Compiler *c, int host) {
  MixList *m = g_mix;
  const NodeTable *nt = c->nt;
  if (!m || m->nt != nt || host >= m->count) return;
  if (nt->count > m->cap) {
    m->cap = nt->count * 2;
    m->par = sp_xrealloc(m->par, sizeof *m->par * (size_t)m->cap);
    m->seq = sp_xrealloc(m->seq, sizeof *m->seq * (size_t)m->cap);
    m->cond = sp_xrealloc(m->cond, (size_t)m->cap);
  }
  for (int i = m->count; i < nt->count; i++) { m->par[i] = m->par[host]; m->seq[i] = m->seq[host]; m->cond[i] = m->cond[host]; }
  m->count = nt->count;
  m->version = nt->version;
  m->edits = nt->edits;
}
/* a new node for the module at `path`, located as `like` is */
static int ml_node(Compiler *c, const char *path, int like) {
  NodeTable *nt = (NodeTable *)c->nt;
  int rooted = strstr(path, "::") != NULL, on = -1;
  long long line = nt_int(nt, like, "node_line", 0), file = nt_int(nt, like, "node_file", 0);
  for (const char *p = path[0] == ':' ? path + 2 : path; *p; ) {
    const char *q = strstr(p, "::");
    char seg[256];
    snprintf(seg, sizeof seg, "%.*s", (int)(q ? q - p : (long)strlen(p)), p);
    int node = nt_new_node(nt, rooted ? "ConstantPathNode" : "ConstantReadNode");
    comp_grow_node_arrays(c);
    nt_node_set_str(nt, node, "name", seg);
    if (rooted) nt_node_set_ref(nt, node, "parent", on);
    if (line) nt_node_set_int(nt, node, "node_line", line);
    if (file) nt_node_set_int(nt, node, "node_file", file);
    c->nscope[node] = c->nscope[like];
    on = node;
    p = q ? q + 2 : p + strlen(p);
  }
  return on;
}
/* Is `path` written so that a bare name would read another module? A name
   defined inside a class or module is written from the top. */
static void ml_root(MixList *m, char *path, size_t cap) {
  if (strstr(path, "::") || !ml_nested_def(m, path)) return;
  char t[256];
  snprintf(t, sizeof t, "::%s", path);
  snprintf(path, cap, "%s", t);
}
/* The modules of list `e`, as new nodes in mods; -1 when not told */
static int mixin_static_list(Compiler *c, LowerCtx *lc, int e, int body, int *mods, int cap) {
  if (!ml_quiet(c->nt, body, 1, 0)) return -1;
  MixList *m = ml_begin(c, e);
  if (m->redefined < 0) m->redefined = ml_redefined(c->nt, m->par);
  if (m->redefined) return -1;
  if (m->taken_each < 0) m->taken_each = ml_taken(c->nt, m->par, "each");
  int n = !m->taken_each && ml_list(m, e, e, 0) && m->n >= 1 && m->n <= cap ? m->n : -1;
  for (int i = 0; i + 1 < n; i++) {
    if (m->quiet_redefined < 0) m->quiet_redefined = ml_quiet_redefined(c->nt);
    if (m->quiet_redefined || !ml_hooks_quiet(m, m->path[i])) n = -1;
  }
  for (int i = 0; i < n; i++) ml_root(m, m->path[i], sizeof m->path[0]);
  for (int i = 0; i < n; i++) mods[i] = ml_node(c, m->path[i], e);
  return n;
}
/* `include(*LIST)` as a statement of a class or module body, on self, the
   list one mixin_static_list reads */
static int mixin_splat_stmt(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id) || nt_ref(nt, id, "block") >= 0) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !is_mixin_call(nm)) return 0;
  int rv = nt_ref(nt, id, "receiver"), an = 0, splat = 0;
  if (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) return 0;
  const int *av = nt_call_args(nt, id, &an);
  for (int i = 0; i < an; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_SplatNode) splat = 1;
    else if (k != NK_ConstantReadNode && k != NK_ConstantPathNode) return 0;
  }
  const int *par = splat ? lower_parents(c, lc) : NULL;
  if (!par || !mixin_each_body_list(nt, par, par[id])) return 0;
  MixList *m = ml_begin(c, id);
  if (m->redefined < 0) m->redefined = ml_redefined(nt, m->par);
  return !m->redefined;
}
/* ...written as one call per module, the last argument first, which is the
   order CRuby mixes the arguments of one call in */
static int mixin_splat_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int an = 0; const int *av = nt_call_args(nt, id, &an);
  if (an > 64) return 0;
  int args[64], mods[64], n = 0;
  memcpy(args, av, sizeof(int) * (size_t)an);
  MixList *m = ml_begin(c, id);
  /* (a plain argument is kept as written: an empty path marks it) */
  int kept[64], ok = 1;
  for (int i = 0; i < an && ok; i++) {
    if (nt_kind(nt, args[i]) == NK_SplatNode) {
      int from = m->n;
      ok = ml_list(m, nt_ref(nt, args[i], "expression"), id, 0);
      for (int j = from; j < m->n; j++) kept[j] = -1;
    }
    else if (m->n < 64) {
      int k = ml_const(m, args[i], id, m->path[m->n], sizeof m->path[0], NULL);
      ok = k == 'm' || k == 'b';
      kept[m->n++] = args[i];
    }
    else ok = 0;
  }
  n = ok ? m->n : 0;
  /* (mixed in from the last: a hook of one behind the first runs early) */
  for (int i = 1; i < n; i++) {
    if (m->quiet_redefined < 0) m->quiet_redefined = ml_quiet_redefined(c->nt);
    if (m->quiet_redefined || !ml_hooks_quiet(m, m->path[i])) n = 0;
  }
  for (int i = 0; i < n; i++) if (kept[i] < 0) ml_root(m, m->path[i], sizeof m->path[0]);
  for (int i = 0; i < n; i++) mods[i] = kept[i] >= 0 ? kept[i] : ml_node(c, m->path[i], id);
  if (n < 1) return 0;
  const int *par = lower_parents(c, lc);
  int list = par[id], bn = 0;
  const int *bs = nt_arr(nt, list, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + n));
  memcpy(nb, bs, sizeof(int) * (size_t)bn);
  int at = 0;
  while (at < bn && nb[at] != id) at++;
  memmove(nb + at + n, nb + at + 1, sizeof(int) * (size_t)(bn - at - 1));
  int recv = nt_ref(nt, id, "receiver");
  char mn[16]; snprintf(mn, sizeof mn, "%s", nt_str(nt, id, "name"));
  long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
  for (int i = 0; i < n; i++) {
    int call = nt_new_node(nt, "CallNode"), an2 = nt_new_node(nt, "ArgumentsNode");
    comp_grow_node_arrays(c);
    nt_node_set_str(nt, call, "name", mn);
    nt_node_set_arr(nt, an2, "arguments", &mods[n - 1 - i], 1);
    nt_node_set_ref(nt, call, "arguments", an2);
    if (recv >= 0) { int s = nt_new_node(nt, "SelfNode"); comp_grow_node_arrays(c); c->nscope[s] = c->nscope[id]; nt_node_set_ref(nt, call, "receiver", s); }
    int cs[2] = { call, an2 };
    for (int q = 0; q < 2; q++) {
      if (line) nt_node_set_int(nt, cs[q], "node_line", line);
      if (file) nt_node_set_int(nt, cs[q], "node_file", file);
      c->nscope[cs[q]] = c->nscope[id];
    }
    nb[at + i] = call;
  }
  nt_node_set_arr(nt, list, "body", nb, bn + n - 1);
  free(nb);
  return 1;
}
/* The statement of a class or module body (mixin_each_body_list) the each
   call id is, or whose value it is part of: id itself when it is the
   statement, else the statement the mixins go ahead of. *val (when given)
   says the each is a value. -1 when id is in no such statement, or is a
   value under a node the hoist would run out of turn (a condition, a
   block, a def), or after an operand that may have an effect. */
/* (a local written a value of no effect runs the same ahead of the mixins or after them) */
static int mixin_each_effect(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, n) == NK_LocalVariableWriteNode) return subtree_has_side_effect(c, nt_ref(nt, n, "value"));
  return subtree_has_side_effect(c, n);
}
static int mixin_each_host(Compiler *c, const NodeTable *nt, const int *par, int id, int *val) {
  if (!par) return -1;
  if (val) *val = 0;
  int ch = id;
  for (int p = par[id]; p >= 0; ch = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_StatementsNode && mixin_each_body_list(nt, par, p)) {
      if (val) *val = ch != id;
      return ch;
    }
    switch (k) {
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode:
    case NK_ConstantWriteNode: case NK_ParenthesesNode:
      break;
    case NK_StatementsNode: {
      /* (a parenthesized list: what comes ahead of it runs first anyway) */
      if (par[p] < 0 || nt_kind(nt, par[p]) != NK_ParenthesesNode) return -1;
      int sn = 0; const int *sb = nt_arr(nt, p, "body", &sn);
      for (int i = 0; i < sn && sb[i] != ch; i++) if (mixin_each_effect(c, sb[i])) return -1;
      break;
    }
    case NK_ArrayNode: case NK_ArgumentsNode: {
      int en = 0; const int *ev = nt_arr(nt, p, k == NK_ArrayNode ? "elements" : "arguments", &en);
      for (int i = 0; i < en && ev[i] != ch; i++) if (mixin_each_effect(c, ev[i])) return -1;
      break;
    }
    case NK_CallNode: {
      /* (as the receiver, or among the arguments, after a receiver of no effect; not the block) */
      if (nt_ref(nt, p, "block") == ch) return -1;
      int r = nt_ref(nt, p, "receiver");
      if (r >= 0 && r != ch && subtree_has_side_effect(c, r)) return -1;
      break;
    }
    default:
      return -1;
    }
  }
  return -1;
}
static int mixin_each_stmt(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  if (!nm || !sp_streq(nm, "each")) return 0;
  int blk = nt_ref(nt, id, "block"), rv = nt_ref(nt, id, "receiver"), an = 0;
  nt_call_args(nt, id, &an);
  if (rv < 0 || an || blk < 0) return 0;
  const int *par = lower_parents(c, lc);
  const char *mn = NULL; int pread = -1;
  int kind = mixin_each_block_mixin(c, nt, blk, &mn, &pread);
  if (!kind || mixin_each_host(c, nt, par, id, NULL) >= 0) return kind;
  /* elsewhere in a class or module body (under a condition inside an
     expression, `z = c && LIST.each { |m| include m }`, or after an
     operand that may have an effect), not in a def or a
     block: the mixins cannot go ahead of it, and leaving the call mixed in
     nothing */
  for (int p = par ? par[id] : -1; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_SingletonClassNode) return 0;
    if (nt_is_class_or_mod_kind(k)) return -2;
  }
  return 0;
}
int desugar_body_mixin_each_left(Compiler *c, LowerCtx *lc, int id) {
  return mixin_each_stmt(c, lc, id) > 0 || mixin_splat_stmt(c, lc, id);
}
/* Can the body of the each's block, its parameter pn, be unrolled into the
   class body once per module (mixin_each_unroll)? No jump that leaves the
   block (next, break, redo, retry, return), no yield, no local of the
   block's own written, and no inner block's parameter of pn's name. */
static int mixin_each_unroll_ok(const NodeTable *nt, int node, const char *pn, int level) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NextNode || k == NK_BreakNode || k == NK_RedoNode || k == NK_RetryNode || k == NK_ReturnNode ||
      k == NK_YieldNode || k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
  if (nt_is_lvar_kind(k)) {
    long long d = nt_int(nt, node, "depth", 0);
    if (nt_is_lvar_write_kind(k) && d == level) return 0;
    if (d < level && sp_streq(nt_str(nt, node, "name"), pn)) return 0;
  }
  int inner = level + (nt_is_block_kind(k) ? 1 : 0);
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (!mixin_each_unroll_ok(nt, ch, pn, inner)) return 0;
  return 1;
}
/* In a copy of the block's body moved into the class body: a read of the
   parameter becomes the module's constant, and an outer local is one
   scope nearer (depth above the copy's own level loses one). */
static void mixin_each_unroll_subst(Compiler *c, NodeTable *nt, int parent, int node, const char *pn, int mod, int level) {
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_lvar_kind(k)) {
    long long d = nt_int(nt, node, "depth", 0);
    if (k == NK_LocalVariableReadNode && d == level && sp_streq(nt_str(nt, node, "name"), pn) && parent >= 0) {
      int m = nt_clone_subtree(nt, mod);
      comp_grow_node_arrays(c);
      an_replace_child(c, parent, node, m);
      return;
    }
    if (d > level) nt_node_set_int(nt, node, "depth", d - 1);
  }
  int inner = level + (nt_is_block_kind(k) ? 1 : 0);
  int n = 0, kids[256], ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch) && n < 256; ) kids[n++] = ch;
  for (int i = 0; i < n; i++) mixin_each_unroll_subst(c, nt, node, kids[i], pn, mod, inner);
}
static int mixin_each_rewrite(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (mixin_splat_stmt(c, lc, id)) return mixin_splat_at(c, lc, id);
  int kind = mixin_each_stmt(c, lc, id);
  if (kind == -2) {
    unsupported_feature(c, id, "a mixin of each module a list holds (`LIST.each { |m| include m }`) inside an expression of a class body, under a condition or after an operand that may have an effect, is not supported (the mixin is resolved at compile time): write it as a statement");
    return 0;
  }
  if (kind < 1) return 0;
  int blk = nt_ref(nt, id, "block"), rv = nt_ref(nt, id, "receiver");
  const char *mn = NULL; int pread = -1;
  mixin_each_block_mixin(c, nt, blk, &mn, &pread);
  int mods[64];
  int n = mixin_each_list(ml_begin(c, rv), id, rv, mods, 64);
  if (n < 1) n = mixin_static_list(c, lc, rv, nt_ref(nt, blk, "body"), mods, 64);
  int body = nt_ref(nt, blk, "body");
  const char *pn = block_param_name(c, blk, 0);
  /* (any other body, the mixin nested in it or beside other statements:
     a copy of the body per module, its parameter read as the module) */
  int unroll = kind != 2 && n >= 1 && pn && mixin_each_unroll_ok(nt, body, pn, 0);
  if (kind != 2 && !unroll) n = -1;
  if (n < 1) {
    unsupported_feature(c, id, "a mixin of a module a block parameter holds, in a class body, is not supported unless the list is an Array literal of constants, or a constant the program writes once (the mixin is resolved at compile time)");
    return 0;
  }
  const int *lpar = lower_parents(c, lc);
  int val = 0, host = mixin_each_host(c, nt, lpar, id, &val);
  int pr = lpar[host], bn = 0;
  /* a value (`x = LIST.each { |m| include m }`): the mixins go ahead of
     the statement, and the call is its list, as the each answers */
  if (val) {
    int rd = nt_clone_subtree(nt, rv);
    comp_grow_node_arrays(c);
    long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
    if (line && !nt_int(nt, rd, "node_line", 0)) nt_node_set_int(nt, rd, "node_line", line);
    if (file && !nt_int(nt, rd, "node_file", 0)) nt_node_set_int(nt, rd, "node_file", file);
    c->nscope[rd] = c->nscope[id];
    an_replace_child(c, lpar[id], id, rd);
  }
  const int *bs = nt_arr(nt, pr, "body", &bn);
  int *nb = sp_xmalloc(sizeof(int) * (size_t)(bn + n + 1));
  int w = 0;
  for (int i = 0; i < bn; i++) {
    if (bs[i] != host) { nb[w++] = bs[i]; continue; }
    for (int k = 0; k < n && unroll; k++) {
      int base = nt->count;
      int cp = nt_clone_subtree(nt, body);
      comp_grow_node_arrays(c);
      mixin_each_unroll_subst(c, nt, -1, cp, pn, mods[k], 0);
      long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
      for (int j = base; j < nt->count; j++) {
        if (line && !nt_int(nt, j, "node_line", 0)) nt_node_set_int(nt, j, "node_line", line);
        if (file && !nt_int(nt, j, "node_file", 0)) nt_node_set_int(nt, j, "node_file", file);
        c->nscope[j] = c->nscope[id];
      }
      /* (each copy a begin, its statements a list of their own) */
      int bg = nt_new_node(nt, "BeginNode");
      comp_grow_node_arrays(c);
      nt_node_set_ref(nt, bg, "statements", cp);
      if (line) nt_node_set_int(nt, bg, "node_line", line);
      if (file) nt_node_set_int(nt, bg, "node_file", file);
      c->nscope[bg] = c->nscope[id];
      nb[w++] = bg;
    }
    for (int k = 0; k < n && !unroll; k++) {
      int call = nt_new_node(nt, "CallNode");
      int mod = nt_clone_subtree(nt, mods[k]);
      int an2 = nt_new_node(nt, "ArgumentsNode");
      comp_grow_node_arrays(c);
      nt_node_set_arr(nt, an2, "arguments", &mod, 1);
      nt_node_set_str(nt, call, "name", mn);
      nt_node_set_ref(nt, call, "arguments", an2);
      long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
      int cs[3] = { call, an2, mod };
      for (int q = 0; q < 3; q++) {
        if (line && !nt_int(nt, cs[q], "node_line", 0)) nt_node_set_int(nt, cs[q], "node_line", line);
        if (file && !nt_int(nt, cs[q], "node_file", 0)) nt_node_set_int(nt, cs[q], "node_file", file);
        c->nscope[cs[q]] = c->nscope[id];
      }
      nb[w++] = call;
    }
    if (val) { nb[w++] = host; continue; }
    /* (the each's value, the list, is the body's when it is the last statement) */
    if (i == bn - 1) {
      int rd = nt_clone_subtree(nt, rv);
      comp_grow_node_arrays(c);
      long long line = nt_int(nt, id, "node_line", 0), file = nt_int(nt, id, "node_file", 0);
      if (line && !nt_int(nt, rd, "node_line", 0)) nt_node_set_int(nt, rd, "node_line", line);
      if (file && !nt_int(nt, rd, "node_file", 0)) nt_node_set_int(nt, rd, "node_file", file);
      c->nscope[rd] = c->nscope[id];
      nt_node_set_int(nt, rd, "mixin_each_tail", 1);
      nb[w++] = rd;
    }
  }
  nt_node_set_arr(nt, pr, "body", nb, w);
  free(nb);
  return 1;
}
int desugar_body_mixin_each_at(Compiler *c, LowerCtx *lc, int id) {
  int current = ml_current(c->nt), builds = g_mix_builds;
  int r = mixin_each_rewrite(c, lc, id);
  if (current || g_mix_builds != builds) ml_keep(c, id);
  return r;
}
/* `class_exec(7) { |n| define_method(:seven) { n } }` as a statement of a
   class or module body, on self: the block runs once, there, with the
   arguments for its parameters and the class for self, which is
   `class_eval do n = 7; define_method(:seven) { n } end`. The block's
   parameters become its first statements, each assigned its argument, and
   the call the class_eval the passes below read. Left as it was, a block
   holding only a define_method compiled with the parameter never bound:
   the method answered nil. Taken where the block's parameters are plain
   required ones, as many as the arguments, and the arguments bind one to
   one (nt_argv_binds_one_to_one; a literal `*[a, b]` is a and b, spread as
   expand_literal_splat_args spreads it); anything else stays, and is
   refused as before. `class_eval do |k| .. end` hands its block the
   class the same way: `k = self` first. */
/* An argument moves into the block: a local of the body it was written in
   is one scope further out from there (depth 0 becomes 1; in a block of
   its own inside the argument, level deep, depth above level gains one). */
static void cea_into_block(NodeTable *nt, int node, int level) {
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || class_def_opens_frame(nt, node) || k == NK_SingletonClassNode) return;
  if (nt_is_lvar_kind(k)) {
    long long d = nt_int(nt, node, "depth", -1);
    if (d >= level) nt_node_set_int(nt, node, "depth", d + 1);
  }
  int inner = level + (nt_is_block_kind(k));
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) cea_into_block(nt, _ch, inner); }
}
int desugar_body_class_exec_args_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_CallNode || nt_safe_nav(nt, id)) return 0;
  const char *nm = nt_str(nt, id, "name");
  /* (class_eval and module_eval with a block hand it the class: `class_eval do |k| .. end`) */
  int ev = nm && is_class_eval_text_name(nm);
  if (!nm || !(ev || is_class_exec_name(nm))) return 0;
  int owner = lc->owner;
  NodeKind ok = owner >= 0 ? nt_kind(nt, owner) : NK_NilNode;
  if ((!nt_is_class_or_mod_kind(ok)) || class_def_body(nt, owner) != lc->body) return 0;
  int rv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  if ((rv >= 0 && nt_kind(nt, rv) != NK_SelfNode) || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int sa = nt_ref(nt, id, "arguments"), sac = 0, spread[64];
  const int *sav = sa >= 0 ? nt_arr(nt, sa, "arguments", &sac) : NULL;
  { int n = sav ? literal_splat_spread(nt, sav, sac, spread, 64) : -1;
    if (n >= 0) { sav = spread; sac = n; } }   /* (`*[a, b]` binds a and b, as expand_literal_splat_args spreads it) */
  if (ev ? sac != 0 : (sac < 1 || sac > 16)) return 0;
  /* (an empty `**h` passes no argument, which only the run time knows: that call stays refused) */
  if (!nt_argv_binds_one_to_one(nt, sav, sac) || nt_argv_has_kwsplat(nt, sav, sac)) return 0;
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  if (ps < 0 || nt_kind(nt, ps) != NK_ParametersNode) return 0;
  int rn = 0, on = 0, pn = 0, kn = 0, bln = 0;
  const int *rq = nt_arr(nt, ps, "requireds", &rn);
  nt_arr(nt, ps, "optionals", &on); nt_arr(nt, ps, "posts", &pn); nt_arr(nt, ps, "keywords", &kn);
  nt_arr(nt, bp, "locals", &bln);
  if (rn != (ev ? 1 : sac) || on || pn || kn || bln || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 ||
      nt_ref(nt, ps, "block") >= 0) return 0;
  for (int k = 0; k < rn; k++) if (nt_kind(nt, rq[k]) != NK_RequiredParameterNode || !nt_str(nt, rq[k], "name")) return 0;
  return 1;
}
int desugar_body_class_exec_args_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!desugar_body_class_exec_args_left(c, lc, id)) return 0;
  int blk = nt_ref(nt, id, "block"), bp = nt_ref(nt, blk, "parameters"), ps = nt_ref(nt, bp, "parameters");
  int sac = 0, rn = 0, spread[64];
  int sa0 = nt_ref(nt, id, "arguments");
  const int *sav = sa0 >= 0 ? nt_arr(nt, sa0, "arguments", &sac) : NULL;
  { int n = sav ? literal_splat_spread(nt, sav, sac, spread, 64) : -1;
    if (n >= 0) { sav = spread; sac = n; } }
  const int *rq = nt_arr(nt, ps, "requireds", &rn);
  int body = nt_ref(nt, blk, "body"), bn = 0;
  const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  if (body >= 0 && !bs) return 0;
  int *out = sp_xmalloc(sizeof(int) * (size_t)(rn + bn + 1));
  for (int k = 0; k < rn; k++) {
    char pn[256]; snprintf(pn, sizeof pn, "%s", nt_str(nt, rq[k], "name"));
    int arg = k < sac ? sav[k] : nt_new_node(nt, "SelfNode");   /* (class_eval's one parameter: the class) */
    if (arg < 0) { free(out); return 0; }
    if (k < sac) cea_into_block(nt, arg, 0);
    int w = nt_new_node(nt, "LocalVariableWriteNode");
    if (w < 0) { free(out); return 0; }
    nt_node_set_str(nt, w, "name", pn);
    nt_node_set_int(nt, w, "depth", 0);
    nt_node_set_ref(nt, w, "value", arg);
    nt_node_set_int(nt, w, "node_line", nt_int(nt, id, "node_line", 0));
    nt_node_set_int(nt, w, "node_file", nt_int(nt, id, "node_file", 0));
    out[k] = w;
  }
  for (int k = 0; k < bn; k++) out[rn + k] = bs[k];
  if (body < 0) {
    body = nt_new_node(nt, "StatementsNode");
    if (body < 0) { free(out); return 0; }
    nt_node_set_ref(nt, blk, "body", body);
  }
  nt_node_set_arr(nt, body, "body", out, rn + bn);
  free(out);
  nt_node_set_ref(nt, blk, "parameters", -1);
  nt_node_set_ref(nt, id, "arguments", -1);
  nt_node_set_str(nt, id, "name", "class_eval");
  comp_grow_node_arrays(c);
  return 1;
}
/* `class Inner < self` written in a class's body: self is that class,
   so the superclass names it (activerecord's Promise::Complete <
   Promise). Classes are registered under their last name, and the name
   resolves to the class inside its own body. In a module's body, or in
   `class << self`, self is no superclass and is refused below. */
int desugar_self_superclass_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *ntc = c->nt;
  /* the statement is a header, whose superclass ref the rewrite replaces;
     the body it stands in is any class's (a frame whose self is a class) */
  if (nt_kind(ntc, id) != NK_ClassNode || !class_def_is_class(ntc, lc->owner)) return 0;
  int sc = nt_ref(ntc, id, "superclass");
  return class_def_key(c, lc->owner) && sc >= 0 && nt_kind(ntc, sc) == NK_SelfNode;
}
int desugar_self_superclass_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntc = (NodeTable *)c->nt;
  if (!desugar_self_superclass_left(c, lc, id)) return 0;
  const char *pn = class_def_key(c, lc->owner);
  int sc = nt_ref(ntc, id, "superclass");
  int cr = nt_new_node(ntc, "ConstantReadNode");
  if (cr < 0) return 0;
  nt_node_set_str(ntc, cr, "name", pn);
  comp_grow_node_arrays(c);
  c->nscope[cr] = c->nscope[sc];
  nt_node_set_ref(ntc, id, "superclass", cr);
  return 1;
}
/* Classify the root of a constant reference or definition path:
   1 for a top-level anchored path (`::A`, `::A::B`, `Object::A`),
   0 for a relative path (`A`, `A::B`, or a plain ConstantWriteNode),
   -1 for an expression parent (`expr::A`) or an invalid node. */
static int const_path_root_kind(const NodeTable *nt, int id) {
  if (id < 0) return -1;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ConstantReadNode || k == NK_ConstantWriteNode) return 0;
  if (k != NK_ConstantPathNode) return -1;
  int cur = id;
  while (cur >= 0 && nt_kind(nt, cur) == NK_ConstantPathNode) {
    int p = nt_ref(nt, cur, "parent");
    if (p < 0) return 1;
    cur = p;
  }
  if (cur >= 0 && nt_kind(nt, cur) == NK_ConstantReadNode) {
    const char *nm = nt_str(nt, cur, "name");
    return nm && sp_streq(nm, "Object") ? 1 : 0;
  }
  return -1;
}

/* The class or module headers that enclose node at, nearest first, as the
   qualified paths they write (`module Faraday; module Retry`: "Faraday::Retry",
   then "Faraday"), and the header nodes in encl when it is not NULL. The
   superclass expression of a class is outside that class. Returns the
   count, at most cap, or -1 for a header it cannot read. */
int lexical_prefixes(const NodeTable *nt, const int *par, int at, char out[][256], int *encl, int cap) {
  int n = 0, prev = at;
  unsigned char is_abs[32];
  if (cap > 32) cap = 32;
  for (int a = par[at]; a >= 0 && n < cap; prev = a, a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k != NK_ClassNode && k != NK_ModuleNode) continue;
    if (k == NK_ClassNode && nt_ref(nt, a, "superclass") == prev) continue;
    int cp = nt_ref(nt, a, "constant_path");
    int rk = const_path_root_kind(nt, cp);
    char hdr[256] = "";
    if (rk >= 0) const_path_written(nt, cp, hdr, sizeof hdr);
    if (!hdr[0]) return -1;
    snprintf(out[n], 256, "%s", hdr);
    is_abs[n] = (unsigned char)(rk > 0);
    if (encl) encl[n] = a;
    n++;
  }
  /* each entry is qualified by the ones after it, unless rooted at top level */
  for (int i = n - 2; i >= 0; i--) {
    if (is_abs[i]) continue;
    char q[256];
    if (snprintf(q, sizeof q, "%s::%s", out[i + 1], out[i]) >= (int)sizeof q) return -1;
    snprintf(out[i], 256, "%s", q);
  }
  return n;
}

/* The qualified path class or constant definition id writes, in q; 0 if unreadable */
int def_qualified(const NodeTable *nt, const int *par, int id, char *q, size_t cap) {
  int cp = class_def_path(nt, id);
  if (cp < 0 && nt_kind(nt, id) == NK_ConstantWriteNode) cp = id;
  else if (cp < 0 && nt_kind(nt, id) == NK_ConstantPathWriteNode) cp = nt_ref(nt, id, "target");
  int rk = const_path_root_kind(nt, cp);
  char hdr[256] = "", ep[16][256];
  if (rk >= 0) {
    if (nt_kind(nt, cp) == NK_ConstantWriteNode) {
      const char *nm = nt_str(nt, cp, "name");
      if (nm) snprintf(hdr, sizeof hdr, "%s", nm);
    }
    else const_path_written(nt, cp, hdr, sizeof hdr);
  }
  if (!hdr[0]) return 0;
  if (rk > 0) return snprintf(q, cap, "%s", hdr) < (int)cap;
  int ne = lexical_prefixes(nt, par, id, ep, NULL, 16);
  if (ne < 0) return 0;
  return snprintf(q, cap, ne > 0 ? "%s::%s" : "%.0s%s", ne > 0 ? ep[0] : "", hdr) < (int)cap;
}

static int def_find_qualified(const NodeTable *nt, const int *par, const char *want) {
  int ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    char q[600];
    if (def_qualified(nt, par, id, q, sizeof q) && sp_streq(q, want)) return id;
  }
  return -1;
}

typedef struct {
  char **v;
  int n, cap;
} LexSeen;

static int lex_seen_has(const LexSeen *s, const char *q) {
  for (int i = 0; i < s->n; i++)
    if (sp_streq(s->v[i], q)) return 1;
  return 0;
}

static void lex_seen_add(LexSeen *s, const char *q) {
  SP_VEC_ENSURE(s->v, s->cap, s->n + 1, 16);
  s->v[s->n++] = sp_xstrdup(q);
}

static void lex_seen_free(LexSeen *s) {
  for (int i = 0; i < s->n; i++) free(s->v[i]);
  free(s->v);
  s->v = NULL; s->n = s->cap = 0;
}

static int lexical_def_depth(const NodeTable *nt, const int *par, int at, const char *path,
                             int is_abs, int depth, const LexSeen *avoid);

/* Walk the mixins (prepends, then includes in Ruby lookup order) and
   superclasses of qualified class/module cur_q, visiting each qualified name
   once, to find a constant definition matching `<ancestor>::<path>`. */
static int ancestor_const_dfs(const NodeTable *nt, const int *par, const char *cur_q,
                              const char *path, int depth,
                              LexSeen *seen, const LexSeen *avoid) {
  if (!cur_q || !cur_q[0] || lex_seen_has(seen, cur_q) || (avoid && lex_seen_has(avoid, cur_q))) return -1;
  lex_seen_add(seen, cur_q);

  int *mix_refs = NULL, nmix = 0, cmix = 0;
  int *sup_defs = NULL, *sup_scs = NULL, nsup = 0, csup = 0;
  int ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int pass = 0; pass < 2; pass++) {
    /* pass 0: prepends (higher precedence); pass 1: includes and superclasses */
    for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
      int is_cls = class_def_is_class(nt, id);
      int is_mod = !is_cls && class_def_is_module(nt, id);
      if (!is_cls && !is_mod) continue;
      char q[600];
      if (!def_qualified(nt, par, id, q, sizeof q) || !sp_streq(q, cur_q)) continue;
      int body = class_def_body(nt, id), bn = 0;
      const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int j = bn - 1; j >= 0; j--) {
        int prep = 0;
        const int *av = NULL;
        int an = mixin_stmt_args(nt, bb[j], &prep, &av);
        if (an <= 0 || (pass == 0 ? !prep : prep)) continue;
        for (int a = 0; a < an; a++) {
          if (av[a] < 0 || !nt_is_const_ref_kind(nt_kind(nt, av[a]))) continue;
          SP_VEC_ENSURE(mix_refs, cmix, nmix + 1, 8);
          mix_refs[nmix++] = av[a];
        }
      }
      if (pass == 1 && is_cls) {
        int sc = class_def_super(nt, id);
        if (sc >= 0 && nt_is_const_ref_kind(nt_kind(nt, sc))) {
          if (nsup >= csup) {
            csup = csup ? csup * 2 : 4;
            sup_defs = sp_xrealloc(sup_defs, (size_t)csup * sizeof *sup_defs);
            sup_scs = sp_xrealloc(sup_scs, (size_t)csup * sizeof *sup_scs);
          }
          sup_defs[nsup] = id;
          sup_scs[nsup] = sc;
          nsup++;
        }
      }
    }
  }

  int found = -1;
  for (int i = 0; i < nmix && found < 0; i++) {
    int ref = mix_refs[i];
    int mrk = const_path_root_kind(nt, ref);
    if (mrk < 0) continue;
    char mp[512] = "";
    const_path_written(nt, ref, mp, sizeof mp);
    int md = mp[0] ? lexical_def_depth(nt, par, ref, mp, mrk > 0, depth + 1, seen) : -1;
    if (md < 0 || !(class_def_is_class(nt, md) || class_def_is_module(nt, md))) continue;
    char mq[600];
    if (!def_qualified(nt, par, md, mq, sizeof mq) || lex_seen_has(seen, mq)) continue;
    char want[1200];
    if (snprintf(want, sizeof want, "%s::%s", mq, path) < (int)sizeof want) {
      int d = def_find_qualified(nt, par, want);
      if (d >= 0) { found = d; break; }
    }
    found = ancestor_const_dfs(nt, par, mq, path, depth, seen, avoid);
  }
  for (int i = 0; i < nsup && found < 0; i++) {
    int sc = sup_scs[i];
    int srk = const_path_root_kind(nt, sc);
    if (srk < 0) continue;
    char sp[512] = "";
    const_path_written(nt, sc, sp, sizeof sp);
    int sd = sp[0] ? lexical_def_depth(nt, par, sup_defs[i], sp, srk > 0, depth + 1, seen) : -1;
    if (sd < 0 || !class_def_is_class(nt, sd)) continue;
    char sq[600];
    if (!def_qualified(nt, par, sd, sq, sizeof sq) || lex_seen_has(seen, sq)) continue;
    char want[1200];
    if (snprintf(want, sizeof want, "%s::%s", sq, path) < (int)sizeof want) {
      int d = def_find_qualified(nt, par, want);
      if (d >= 0) { found = d; break; }
    }
    found = ancestor_const_dfs(nt, par, sq, path, depth, seen, avoid);
  }
  free(mix_refs);
  free(sup_defs);
  free(sup_scs);
  return found;
}

static int ancestor_const_def(const NodeTable *nt, const int *par, const char *start_q,
                              const char *path, int depth, const LexSeen *avoid) {
  LexSeen seen = { 0 };
  int d = ancestor_const_dfs(nt, par, start_q, path, depth, &seen, avoid);
  lex_seen_free(&seen);
  return d;
}

static int member_const_def(const NodeTable *nt, const int *par, const char *owner_q,
                            const char *rest, int depth, const LexSeen *avoid) {
  if (!owner_q || !owner_q[0] || !rest || !rest[0] || depth > 16) return -1;
  char direct[600];
  if (snprintf(direct, sizeof direct, "%s::%s", owner_q, rest) < (int)sizeof direct) {
    int d = def_find_qualified(nt, par, direct);
    if (d >= 0) return d;
  }
  const char *sep = strstr(rest, "::");
  if (sep) {
    char seg[256];
    size_t sl = (size_t)(sep - rest);
    if (sl > 0 && sl < sizeof seg) {
      memcpy(seg, rest, sl);
      seg[sl] = 0;
      int md = member_const_def(nt, par, owner_q, seg, depth + 1, avoid);
      if (md == -2) return -2;
      if (md >= 0) {
        if (!(class_def_is_class(nt, md) || class_def_is_module(nt, md))) return -2;
        char mq[600];
        if (def_qualified(nt, par, md, mq, sizeof mq)) {
          int sub = member_const_def(nt, par, mq, sep + 2, depth + 1, avoid);
          return sub >= 0 ? sub : -2;
        }
      }
    }
  }
  if (avoid && lex_seen_has(avoid, owner_q)) return -1;
  return ancestor_const_def(nt, par, owner_q, rest, depth, avoid);
}

/* The constant binding written as `path` (with `is_abs` marking a top-level
   anchor) at node `at`: for an absolute path, top-level lookup; for a relative
   path, enclosing lexical scopes first, then ancestors of the innermost
   enclosing class or module, then top-level fallback. Returns -2 when a
   multi-segment path's prefix resolves to a binding whose remaining segment is
   absent or unreachable. */
static int lexical_def_depth(const NodeTable *nt, const int *par, int at, const char *path,
                             int is_abs, int depth, const LexSeen *avoid) {
  if (!path || !path[0] || depth > 16) return -1;
  const char *sep = strstr(path, "::");
  if (is_abs) {
    int d = def_find_qualified(nt, par, path);
    if (d >= 0) return d;
    if (sep) {
      char head[256];
      size_t hl = (size_t)(sep - path);
      if (hl > 0 && hl < sizeof head) {
        memcpy(head, path, hl);
        head[hl] = 0;
        int hd = def_find_qualified(nt, par, head);
        if (hd >= 0) {
          if (!(class_def_is_class(nt, hd) || class_def_is_module(nt, hd))) return -2;
          char hq[600];
          if (def_qualified(nt, par, hd, hq, sizeof hq)) {
            int md = member_const_def(nt, par, hq, sep + 2, depth + 1, avoid);
            return md >= 0 ? md : -2;
          }
        }
      }
    }
    return -1;
  }
  if (sep) {
    char head[256];
    size_t hl = (size_t)(sep - path);
    if (hl > 0 && hl < sizeof head) {
      memcpy(head, path, hl);
      head[hl] = 0;
      int hd = lexical_def_depth(nt, par, at, head, 0, depth + 1, avoid);
      if (hd == -2) return -2;
      if (hd >= 0) {
        if (!(class_def_is_class(nt, hd) || class_def_is_module(nt, hd))) return -2;
        char hq[600];
        if (def_qualified(nt, par, hd, hq, sizeof hq)) {
          int md = member_const_def(nt, par, hq, sep + 2, depth + 1, avoid);
          return md >= 0 ? md : -2;
        }
      }
    }
  }
  char pre[16][256];
  int np = lexical_prefixes(nt, par, at, pre, NULL, 16);
  if (np < 0) return -1;
  for (int i = 0; i < np; i++) {
    char want[600];
    if (snprintf(want, sizeof want, "%s::%s", pre[i], path) < (int)sizeof want) {
      int d = def_find_qualified(nt, par, want);
      if (d >= 0) return d;
    }
  }
  if (np > 0 && !(avoid && lex_seen_has(avoid, pre[0]))) {
    int d = ancestor_const_def(nt, par, pre[0], path, depth, avoid);
    if (d >= 0 || d == -2) return d;
  }
  return def_find_qualified(nt, par, path);
}

static int lexical_class_def(const NodeTable *nt, const int *par, int at, const char *path, int is_abs) {
  return lexical_def_depth(nt, par, at, path, is_abs, 0, NULL);
}
/* Is n a bare constant that reads a class inside another (`module Cable; class Socket; end; Socket`), and not the
   top-level one of that name? `Socket = ::Socket` in the module is the top-level one again. */
int const_reads_nested_class(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_kind(nt, n) == NK_ConstantReadNode ? nt_str(nt, n, "name") : NULL;
  const int *par = nm ? comp_parent_map(c) : NULL;
  if (!par) return 0;
  int d = lexical_class_def(nt, par, n, nm, 0);
  char q[600];
  if (d == -2) return 1;
  if (d < 0 || !def_qualified(nt, par, d, q, sizeof q) || sp_streq(q, nm)) return 0;
  int v = nt_kind(nt, d) == NK_ConstantWriteNode ? nt_paren_single(nt, nt_ref(nt, d, "value")) : -1;
  if (v < 0 || const_path_root_kind(nt, v) != 1 || !sp_streq(nt_str(nt, v, "name"), nm)) return 1;
  /* (`::Socket`, or `Object::Socket` and `::Object::Socket` where that is the top-level Object) */
  int of = nt_ref(nt, v, "parent");
  const char *on = of >= 0 ? nt_str(nt, of, "name") : NULL;
  return of >= 0 && !(on && sp_streq(on, "Object") && nt_ref(nt, of, "parent") < 0 && !const_reads_nested_class(c, of));
}

static int class_qualified_super(const NodeTable *nt, const int *par, int def, int *owner_out) {
  int sc = class_def_super(nt, def);
  if (sc >= 0) { *owner_out = def; return sc; }
  char q[600];
  if (!def_qualified(nt, par, def, q, sizeof q)) return -1;
  int ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    char q2[600];
    if (class_def_is_class(nt, id) && def_qualified(nt, par, id, q2, sizeof q2) && sp_streq(q, q2)) {
      sc = class_def_super(nt, id);
      if (sc >= 0) { *owner_out = id; return sc; }
    }
  }
  return -1;
}

/* Does any definition of the class that `def` is one of (a reopening
   included) write a `new` of its own? */
static int struct_class_defines_new(const NodeTable *nt, const int *par, int def) {
  char q[600];
  if (!def_qualified(nt, par, def, q, sizeof q)) return struct_def_defines_new(nt, def);
  int ndk = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int dh = 0; dh < ndk; dh++) NT_FOREACH_KIND(nt, dk[dh], id) {
    char q2[600];
    if (class_def_is_class(nt, id) && def_qualified(nt, par, id, q2, sizeof q2) && sp_streq(q, q2) &&
        struct_def_defines_new(nt, id)) return 1;
  }
  return 0;
}

/* Does the constant node rv, resolved where it stands (by absolute lookup for
   `::` paths, or lexical, ancestor and top-level lookup for relative paths),
   resolve to a program class whose superclass chain is rooted at Struct? */
static int struct_maker_const(Compiler *c, int rv) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *name = nt_str(nt, rv, "name");
  if (!name) return 0;
  int rk = const_path_root_kind(nt, rv);
  if (rk < 0) return 0;
  const int *par = nt_parents(nt);
  char path[512] = "";
  const_path_written(nt, rv, path, sizeof path);
  int def = path[0] ? lexical_class_def(nt, par, rv, path, rk > 0) : -1;
  if (def == -2) return 0;
  if (def < 0) return rk > 0 ? 0 : struct_subclass_maker(nt, name, 0, 1);
  int *seen = NULL, nseen = 0, cseen = 0, res = 0;
  for (;;) {
    int dup = 0;
    for (int i = 0; i < nseen; i++) if (seen[i] == def) { dup = 1; break; }
    if (dup) break;
    SP_VEC_ENSURE(seen, cseen, nseen + 1, 16);
    seen[nseen++] = def;
    if (!class_def_is_class(nt, def)) break;
    if (struct_class_defines_new(nt, par, def)) break;
    const char *dn = class_def_name(nt, def);
    if (dn && struct_new_defined_on(nt, dn)) break;
    int sc_owner = def;
    int sc = class_qualified_super(nt, par, def, &sc_owner);
    if (sc < 0 || !nt_is_const_ref_kind(nt_kind(nt, sc))) break;
    int srk = const_path_root_kind(nt, sc);
    if (srk < 0) break;
    char sp[512] = "";
    const_path_written(nt, sc, sp, sizeof sp);
    int nd = sp[0] ? lexical_class_def(nt, par, sc_owner, sp, srk > 0) : -1;
    if (nd < 0) {
      res = nd == -1 && sp_streq(sp, "Struct");
      break;
    }
    def = nd;
  }
  free(seen);
  return res;
}
/* `RetryOptions = Options.new(:max, :interval)` where Options < Struct:
   the Struct.new class below Options, as in superclass position below */
/* the Struct subclass K a `X = K.new(..)` write at id makes a class below, or
   NULL; a class builder's write (`X = Class.new do ... end`) defines its
   class itself */
static const char *struct_new_write_class(Compiler *c, int id) {
  const NodeTable *ntc = c->nt;
  int v = nt_ref(ntc, id, "value");
  if (v < 0 || class_def_builder(ntc, id) >= 0 || nt_kind(ntc, v) != NK_CallNode || !nt_name_is(ntc, v, SYM_NEW)) return NULL;
  int rv = nt_ref(ntc, v, "receiver");
  if (rv < 0 || (!nt_is_const_ref_kind(nt_kind(ntc, rv)))) return NULL;
  return struct_maker_const(c, rv) ? nt_str(ntc, rv, "name") : NULL;
}
int desugar_struct_subclass_new_write_left(Compiler *c, LowerCtx *lc, int id) {
  return struct_new_write_class(c, id) != NULL;
}
int desugar_struct_subclass_new_write_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntc = (NodeTable *)c->nt;
  if (!struct_new_write_class(c, id)) return 0;
  int v = nt_ref(ntc, id, "value");
  int rv = nt_ref(ntc, v, "receiver");
  int st = nt_new_node(ntc, "ConstantReadNode");
  if (st < 0) return 0;
  nt_node_set_str(ntc, st, "name", "Struct");
  comp_grow_node_arrays(c);
  c->nscope[st] = c->nscope[rv];
  nt_node_set_ref(ntc, v, "receiver", st);
  nt_node_set_int(ntc, id, "struct_parent_node", rv);
  return 1;
}
/* Refuses the superclass expression of class header id, of the kind `what` */
void refuse_superclass_expr(Compiler *c, int id, const char *what) {
  const NodeTable *nt = c->nt;
  int ln = (int)nt_int(nt, id, "node_line", 0);
  const char *file = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
  if (!file || !*file) file = nt->source_file;
  if (!file || !*file) file = "source.rb";
  fprintf(stderr, "spinel: %s:%d: unsupported superclass expression (%s): "
                  "write the superclass as a constant\n", file, ln, what);
  exit(1);
}
/* A superclass is a constant or a call (`Struct.new(:a)`); the parser peels
   parentheses around one expression. Anything else -- `(A rescue B)`,
   `(x; Base)`, a local variable -- was read as no superclass and the class
   silently became a subclass of Object: refuse it. Of the calls, only the
   class makers are read: `Struct.new(..)`, `Data.define(..)`, and
   `Class.new` / `Class.new(Base)` without a block, whose anonymous class
   adds nothing, so the class inherits Base directly. Any other call
   (`class A < f`) was Object as well. */
int refuse_superclass_exprs_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntc = (NodeTable *)c->nt;
  int sc = class_def_super(ntc, id);
  if (sc < 0) return 0;
  NodeKind sk = nt_kind(ntc, sc);
  if (nt_is_const_ref_kind(sk)) return 0;
  const char *what = nt_type(ntc, sc);
  if (sk == NK_CallNode) {
    if (class_def_is_record_call(c->nt, sc)) return 0;
    int rv = nt_ref(ntc, sc, "receiver");
    const char *mn = nt_str(ntc, sc, "name");
    /* `class RetryOptions < Options.new(:max, :interval)` where Options <
       Struct: the Struct.new class below Options, which becomes its
       parent (#9292) */
    if (rv >= 0 && (nt_is_const_ref_kind(nt_kind(ntc, rv))) &&
        mn && sp_streq(mn, "new") && struct_maker_const(c, rv)) {
      int st = nt_new_node(ntc, "ConstantReadNode");
      if (st >= 0) {
        nt_node_set_str(ntc, st, "name", "Struct");
        comp_grow_node_arrays(c);
        c->nscope[st] = c->nscope[rv];
        nt_node_set_ref(ntc, sc, "receiver", st);
        nt_node_set_int(ntc, id, "struct_parent_node", rv);
        return 1;
      }
    }
    int ac; const int *av = nt_call_args(ntc, sc, &ac);
    if (rv >= 0 && nt_kind(ntc, rv) == NK_ConstantReadNode &&
        nt_name_is(ntc, rv, SYM_CLASS_CLS) && mn && sp_streq(mn, "new") &&
        nt_ref(ntc, sc, "block") < 0) {
      /* the anonymous class in between is remembered: reflection
         that would name it is refused (resolve_parents) */
      if (ac == 0) { nt_node_set_ref(ntc, id, "superclass", -1); nt_node_set_int(ntc, id, "anon_super", 1); return 1; }
      if (ac == 1 && (nt_kind(ntc, av[0]) == NK_ConstantReadNode ||
                      nt_kind(ntc, av[0]) == NK_ConstantPathNode)) {
        nt_node_set_ref(ntc, id, "superclass", av[0]);
        nt_node_set_int(ntc, id, "anon_super", 1);
        return 1;
      }
    }
    what = SUPERCLASS_CALL_WHAT;
  }
  refuse_superclass_expr(c, id, what);
  return 0;
}
/* A block written with its own rescue clause (`do ... rescue ... end`) has a
   BeginNode where every other block has a StatementsNode, so the body read as
   empty and the block's value was nil. Wrap it once here (#3710). */
int desugar_rescue_block_bodies_left(Compiler *c, LowerCtx *lc, int id) {
  int bd = nt_ref(c->nt, id, "body");
  return bd >= 0 && nt_kind(c->nt, bd) != NK_StatementsNode;
}
int desugar_rescue_block_bodies_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *ntm = (NodeTable *)c->nt;
  if (!desugar_rescue_block_bodies_left(c, lc, id)) return 0;
  int bd = nt_ref(ntm, id, "body");
  int st = nt_new_node(ntm, "StatementsNode");
  if (st < 0) return 0;
  nt_node_set_arr(ntm, st, "body", &bd, 1);
  nt_node_set_ref(ntm, id, "body", st);
  comp_grow_node_arrays(c);
  return 1;
}

void analyze_body_desugar_caches_free(void) {
  memset(cvr_reads, 0, sizeof cvr_reads);
  sp_strset_free_owned(&cvr_classes);
  sp_strset_free_owned(&cvr_hash_locals);
  for (int b = 0; b < CVR_N; b++) sp_strset_free_owned(&cvr_consts[b]);
  ml_free();
  g_mix_builds = 0;
}
