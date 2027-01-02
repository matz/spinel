/* prism_eval.c -- the parse-side evaluator.
 *
 * The value a Prism expression has when the compiler can know it: nil, true,
 * false, an Integer, a String, a Symbol and an Array of these, with the
 * interpolation, `||`, `&&`, `if`, parentheses, local reads and the methods
 * ct_value.c runs (mv_call, mv_sub) that compile-time code uses. It walks
 * Prism's nodes where ct_eval.c walks the node table's, and computes with the
 * same values (ct_value.h): the parse needs it before the node table exists
 * (constant-branch folding, load-path writes, and computed require paths).
 *
 * A context holds the active Prism parser and the locals bound so far.
 * Caller-specific nodes (compile-time constants, `defined?`, custom call
 * evaluation) are supplied through optional hooks. Answers 0 where the value
 * is not known for certain. */
#include <stdlib.h>
#include <string.h>
#include "spinel_parse_internal.h"

/* `File.join` of Strings: a "/" between them, none doubled */
static int pev_file_join(Mv *v, int n, Mv *out) {
  MvBuf b = {0};
  for (int i = 0; i < n; i++) {
    if (v[i].k != MV_STR) { free(b.p); return 0; }
    const char *s = v[i].s;
    size_t len = strlen(s);
    if (i) { while (b.len && b.p[b.len - 1] == '/') b.len--; if (b.p) b.p[b.len] = 0; mvb_puts(&b, "/"); while (*s == '/') { s++; len--; } }
    mvb_putn(&b, s, len);
  }
  *out = mv_str(b.p ? b.p : "", b.len, MV_STR);
  free(b.p);
  return 1;
}

/* the path forms of a context that has a directory (PevCtx.dir): 1 and the
   value, 0 when not known, -1 when the call is none of them */
static int pev_path_call_1(PevCtx *c, pm_call_node_t *n, SpPmPathCall kind, Mv *out) {
  if (kind == SP_PM_PATH_NONE) return -1;
  if (kind == SP_PM_PATH_DIR) { *out = mv_str(c->dir, strlen(c->dir), MV_STR); return 1; }
  if (kind == SP_PM_PATH_FREEZE) return pev_eval(c, n->receiver, out);
  pm_node_list_t *args = &n->arguments->arguments;
  size_t argc = args->size;
  if (argc > 16) return -1;
  /* `File.expand_path("../x", __FILE__)`: __FILE__ is read as a directory,
     so its first `..` is the file's own directory and x is beside it */
  if (kind == SP_PM_PATH_EXPAND_FILE) {
    Mv lit;
    if (!pev_eval(c, args->nodes[0], &lit) || lit.k != MV_STR) return 0;
    if (lit.s[0] == '/') { *out = lit; return 1; }
    if (strcmp(lit.s, "..") == 0) { *out = mv_str(c->dir, strlen(c->dir), MV_STR); return 1; }
    if (strncmp(lit.s, "../", 3) != 0) return 0;
    Mv pair[2] = { mv_str(c->dir, strlen(c->dir), MV_STR), mv_str(lit.s + 3, strlen(lit.s + 3), MV_STR) };
    return pev_file_join(pair, 2, out);
  }
  Mv v[16];
  for (size_t i = 0; i < argc; i++) {
    if (PM_NODE_TYPE(args->nodes[i]) == PM_SPLAT_NODE || !pev_eval(c, args->nodes[i], &v[i])) return 0;
    if (v[i].k != MV_STR) {
      c->raises |= c->own && v[i].k == MV_NIL && (kind == SP_PM_PATH_JOIN || (kind == SP_PM_PATH_EXPAND && !i));
      return 0;
    }
    /* (`~` is a home directory) */
    if (c->home && kind == SP_PM_PATH_EXPAND && v[i].s[0] == '~') {
      if (v[i].s[1] && v[i].s[1] != '/') return 0;
      MvBuf b = {0};
      mvb_puts(&b, c->home);
      mvb_puts(&b, v[i].s + 1);
      v[i] = mv_str(b.p, b.len, MV_STR);
      free(b.p);
    }
    if (c->expand && kind == SP_PM_PATH_EXPAND && v[i].s[0] == '~') return 0;
  }
  if (kind == SP_PM_PATH_JOIN) return pev_file_join(v, (int)argc, out);
  /* `File.expand_path(path)` of an absolute path (`File.dirname(__FILE__)`):
     the path; a relative one is read against the current directory, which
     only the run time knows */
  if (argc == 1) {
    if (v[0].s[0] != '/') return 0;
    *out = v[0];
    return 1;
  }
  /* `File.expand_path(path, dir)` of a path under the directory it is given */
  if (v[0].s[0] == '/') { *out = v[0]; return 1; }
  Mv pair[2] = { v[1], v[0] };
  return pev_file_join(pair, 2, out);
}
static int pev_path_call(PevCtx *c, pm_call_node_t *n, Mv *out) {
  SpPmPathCall kind = sp_pm_path_call(c->parser, n);
  int ok = pev_path_call_1(c, n, kind, out);
  if (ok != 1 || !c->expand || (kind != SP_PM_PATH_EXPAND && kind != SP_PM_PATH_EXPAND_FILE)) return ok;
  char *s = sp_xstrdup(out->s);
  c->expand(s);
  *out = mv_str(s, strlen(s), MV_STR);
  free(s);
  return 1;
}

static Mv *pev_lookup_n(PevVar *vars, int n, const char *name, size_t len) {
  for (int i = n - 1; i >= 0; i--)
    if (strlen(vars[i].name) == len && memcmp(vars[i].name, name, len) == 0)
      return &vars[i].v;
  return NULL;
}

/* Set `name` in a table of `cap` variables; 0 when it was full and the name is new */
static int pev_set(PevVar *vars, int *n, int cap, const char *name, Mv v) {
  Mv *p = pev_lookup_n(vars, *n, name, strlen(name));
  if (p) { *p = v; return 1; }
  if (*n >= cap) return 0;
  vars[*n].name = sp_xstrdup(name); vars[*n].v = v; (*n)++;
  return 1;
}
/* Bind local `name` in an evaluation: its table full makes the evaluation untrusted (`full`) */
void pev_bind(PevCtx *c, const char *name, Mv v) {
  if (!c->loc || !pev_set(c->loc, &c->nloc, c->loc_cap, name, v)) c->full = 1;
}


static int pev_eval_list(PevCtx *c, pm_node_list_t *l, Mv *out) {
  Mv v; memset(&v, 0, sizeof v); v.k = MV_ARR;
  v.a = sp_xcalloc(l->size + 1, sizeof(Mv)); v.n = (int)l->size;
  for (size_t i = 0; i < l->size; i++) {
    if (PM_NODE_TYPE(l->nodes[i]) == PM_SPLAT_NODE || !pev_eval(c, l->nodes[i], &v.a[i])) {
      free(v.a);
      return 0;
    }
  }
  *out = v;
  return 1;
}

/* the value of a string-ish node's parts */
static int pev_eval_parts(PevCtx *c, pm_node_list_t *parts, MvBuf *b) {
  for (size_t i = 0; i < parts->size; i++) {
    pm_node_t *p = parts->nodes[i];
    if (PM_NODE_TYPE(p) == PM_STRING_NODE) {
      pm_string_node_t *s = (pm_string_node_t *)p;
      mvb_putn(b, (const char *)pm_string_source(&s->unescaped), pm_string_length(&s->unescaped));
    }
    else if (PM_NODE_TYPE(p) == PM_EMBEDDED_STATEMENTS_NODE) {
      pm_embedded_statements_node_t *e = (pm_embedded_statements_node_t *)p;
      if (!e->statements || e->statements->body.size != 1) return 0;
      Mv v;
      if (!pev_eval(c, e->statements->body.nodes[0], &v)) return 0;
      if (v.k == MV_ARR) { if (!mv_inspect_exact(v)) return 0; mv_inspect(v, b); }
      else mv_to_s(v, b);
    }
    else if (PM_NODE_TYPE(p) == PM_INTERPOLATED_STRING_NODE) {
      if (!pev_eval_parts(c, &((pm_interpolated_string_node_t *)p)->parts, b)) return 0;
    }
    else return 0;
  }
  return 1;
}

static int pev_pattern(pm_node_t *n, PevCtx *c, MvPat *pt) {
  memset(pt, 0, sizeof *pt);
  if (PM_NODE_TYPE(n) == PM_REGULAR_EXPRESSION_NODE) {
    pm_regular_expression_node_t *re = (pm_regular_expression_node_t *)n;
    if (n->flags & (PM_REGULAR_EXPRESSION_FLAGS_IGNORE_CASE | PM_REGULAR_EXPRESSION_FLAGS_EXTENDED |
                    PM_REGULAR_EXPRESSION_FLAGS_MULTI_LINE | PM_REGULAR_EXPRESSION_FLAGS_ONCE)) return 0;
    const char *ps = (const char *)pm_string_source(&re->unescaped);
    return mv_pat_regexp(ps, ps + pm_string_length(&re->unescaped), pt);
  }
  Mv v;
  if (!pev_eval(c, n, &v) || v.k != MV_STR || !mv_ascii(v.s) || !v.s[0]) return 0;
  pt->lit = 1; pt->text = v.s; pt->tn = strlen(v.s);
  return 1;
}

/* Does nil raise NoMethodError for call `n`, a method the evaluator knows? Not for nil's own, or one that the program
   gives Object. */
static int pev_nil_raises(PevCtx *c, const pm_call_node_t *n, const pm_constant_t *name) {
  static const char *const has[] = { "nil?", "!", "to_s", "inspect", "==", "!=", "to_h", "to_a", "freeze", "|", "&", "dup" };
  Mv any;
  if ((n->base.flags & PM_CALL_NODE_FLAGS_SAFE_NAVIGATION) || mv_call_index((const char *)name->start, name->length) < 0) return 0;
  for (size_t i = 0; i < sizeof has / sizeof *has; i++) if (sp_pm_name_is(c->parser, n->name, has[i])) return 0;
  return !c->own(c, "Object", name, &any);
}
static int pev_eval_call(PevCtx *c, pm_call_node_t *n, Mv *out) {
  if (n->block) return 0;
  const pm_constant_t *own = c->own ? sp_pm_constant(c->parser, n->name) : NULL;
  if (c->dir) {
    SpPmPathCall kind = own ? sp_pm_path_call(c->parser, n) : SP_PM_PATH_NONE;
    if (kind != SP_PM_PATH_NONE && kind != SP_PM_PATH_FREEZE && c->own(c, n->receiver ? "File." : "Object", own, out)) return 1;
    int pr = pev_path_call(c, n, out);
    if (pr >= 0) return pr;
  }
  pm_node_list_t *args = n->arguments ? &n->arguments->arguments : NULL;
  size_t argc = args ? args->size : 0;
  if (!n->receiver || PM_NODE_TYPE(n->receiver) == PM_SELF_NODE || argc > 2) return 0;
  Mv r;
  if (!pev_eval(c, n->receiver, &r)) return 0;
  const char *cls = r.k == MV_STR ? "String" : r.k == MV_ARR ? "Array" : r.k == MV_SYM ? "Symbol" : r.k == MV_INT ? "Integer" : NULL;
  if (own && cls && c->own(c, cls, own, out)) return 1;
  if (own && r.k == MV_NIL && pev_nil_raises(c, n, own)) { c->raises = 1; return 0; }
  if (c->own_calls) {
    const pm_constant_t *nm = sp_pm_constant(c->parser, n->name);
    int k = mv_call_index((const char *)nm->start, nm->length);
    if (k >= 0 && c->own_calls[k]) c->own_call = 1;
  }
  if (argc == 2) {
    int is_gsub = sp_pm_name_is(c->parser, n->name, "gsub");
    if ((is_gsub || sp_pm_name_is(c->parser, n->name, "sub")) && r.k == MV_STR && mv_ascii(r.s)) {
      MvPat pt; Mv rep;
      if (pev_pattern(args->nodes[0], c, &pt) && pev_eval(c, args->nodes[1], &rep) && rep.k == MV_STR)
        return mv_sub(r, &pt, rep.s, is_gsub, out);
    }
    return 0;
  }
  Mv a0; memset(&a0, 0, sizeof a0);
  if (argc == 1 && !pev_eval(c, args->nodes[0], &a0)) return 0;
  if (own && r.k == MV_STR && a0.k == MV_NIL && argc == 1 && sp_pm_name_is(c->parser, n->name, "+")) { c->raises = 1; return 0; }
  char *name = sp_pool_str(c->parser, n->name);
  int ok = mv_call(name, r, (int)argc, a0, out);
  free(name);
  return ok;
}

static int pev_eval_node(PevCtx *c, pm_node_t *n, Mv *out) {
  if (!n) { *out = mv_nil(); return 1; }
  switch (PM_NODE_TYPE(n)) {
  case PM_NIL_NODE: *out = mv_nil(); return 1;
  case PM_TRUE_NODE: *out = mv_nil(); out->k = MV_TRUE; return 1;
  case PM_FALSE_NODE: *out = mv_nil(); out->k = MV_FALSE; return 1;
  case PM_INTEGER_NODE: {
    pm_integer_t *iv = &((pm_integer_node_t *)n)->value;
    if (sp_pm_int_overflows(iv)) return 0;
    *out = mv_nil(); out->k = MV_INT;
    out->i = sp_pm_int_value(iv);
    return 1;
  }
  case PM_STRING_NODE: {
    pm_string_node_t *s = (pm_string_node_t *)n;
    if (c->borrow_str) {
      *out = mv_nil(); out->k = MV_STR;
      out->s = (char *)pm_string_source(&s->unescaped);
      out->slen = pm_string_length(&s->unescaped);
      return 1;
    }
    *out = mv_str((const char *)pm_string_source(&s->unescaped), pm_string_length(&s->unescaped), MV_STR);
    return 1;
  }
  case PM_SYMBOL_NODE: {
    if (c->pre_mode) return 0;
    pm_symbol_node_t *s = (pm_symbol_node_t *)n;
    *out = mv_str((const char *)pm_string_source(&s->unescaped), pm_string_length(&s->unescaped), MV_SYM);
    return 1;
  }
  case PM_INTERPOLATED_STRING_NODE: case PM_INTERPOLATED_SYMBOL_NODE: {
    if (c->pre_mode) return 0;
    pm_node_list_t *parts = PM_NODE_TYPE(n) == PM_INTERPOLATED_STRING_NODE
      ? &((pm_interpolated_string_node_t *)n)->parts : &((pm_interpolated_symbol_node_t *)n)->parts;
    MvBuf b = {0};
    if (!pev_eval_parts(c, parts, &b)) { free(b.p); return 0; }
    *out = mv_str(b.p ? b.p : "", b.len, PM_NODE_TYPE(n) == PM_INTERPOLATED_STRING_NODE ? MV_STR : MV_SYM);
    free(b.p);
    return 1;
  }
  case PM_ARRAY_NODE: return c->pre_mode ? 0 : pev_eval_list(c, &((pm_array_node_t *)n)->elements, out);
  case PM_LOCAL_VARIABLE_READ_NODE: {
    if (c->pre_mode || c->nloc == 0) return 0;
    const pm_constant_t *nm = sp_pm_constant(c->parser, ((pm_local_variable_read_node_t *)n)->name);
    Mv *v = pev_lookup_n(c->loc, c->nloc, (const char *)nm->start, nm->length);
    if (!v) return 0;
    *out = *v; return 1;
  }
  /* caller-specific reads: constants, `defined?` */
  case PM_DEFINED_NODE:
  case PM_CONSTANT_READ_NODE: case PM_CONSTANT_PATH_NODE:
    return c->hooks && c->hooks->node && c->hooks->node(c, n, out);
  case PM_PARENTHESES_NODE: {
    pm_node_t *b = ((pm_parentheses_node_t *)n)->body;
    if (!b) { *out = mv_nil(); return 1; }
    if (PM_NODE_TYPE(b) == PM_STATEMENTS_NODE) {
      pm_statements_node_t *s = (pm_statements_node_t *)b;
      if (s->body.size != 1) return 0;
      b = s->body.nodes[0];
    }
    return pev_eval(c, b, out);
  }
  case PM_STATEMENTS_NODE: {
    pm_statements_node_t *s = (pm_statements_node_t *)n;
    return s->body.size == 1 ? pev_eval(c, s->body.nodes[0], out) : 0;
  }
  case PM_AND_NODE: case PM_OR_NODE: {
    pm_node_t *l = PM_NODE_TYPE(n) == PM_AND_NODE ? ((pm_and_node_t *)n)->left : ((pm_or_node_t *)n)->left;
    pm_node_t *r = PM_NODE_TYPE(n) == PM_AND_NODE ? ((pm_and_node_t *)n)->right : ((pm_or_node_t *)n)->right;
    Mv lv;
    if (!pev_eval(c, l, &lv)) return 0;
    if ((PM_NODE_TYPE(n) == PM_AND_NODE) != mv_truthy(lv)) { *out = lv; return 1; }
    return pev_eval(c, r, out);
  }
  /* __LINE__ / __FILE__ are the macro source's: kept as written */
  case PM_SOURCE_LINE_NODE: case PM_SOURCE_FILE_NODE: return 0;
  case PM_CALL_NODE:
    return (c->hooks && c->hooks->call)
      ? c->hooks->call(c, (pm_call_node_t *)n, out)
      : pev_eval_call(c, (pm_call_node_t *)n, out);
  case PM_IF_NODE: {
    if (c->pre_mode) return 0;
    /* `c ? a : b`, and an if whose arms are one expression each */
    pm_if_node_t *in = (pm_if_node_t *)n;
    Mv pv;
    if (!pev_eval(c, in->predicate, &pv)) return 0;
    pm_statements_node_t *arm = in->statements;
    if (!mv_truthy(pv)) {
      pm_node_t *e = in->subsequent;
      if (!e) { *out = mv_nil(); return 1; }
      if (PM_NODE_TYPE(e) != PM_ELSE_NODE) return pev_eval(c, e, out);
      arm = ((pm_else_node_t *)e)->statements;
    }
    if (!arm) { *out = mv_nil(); return 1; }
    if (arm->body.size != 1) return 0;
    return pev_eval(c, arm->body.nodes[0], out);
  }
  default: return 0;
  }
}

int pev_eval(PevCtx *c, pm_node_t *n, Mv *out) {
  if (c->depth > 64) return 0;
  c->depth++;
  int ok = pev_eval_node(c, n, out);
  c->depth--;
  if (ok && c->null_byte && (out->k == MV_STR || out->k == MV_SYM) && strlen(out->s) != out->slen) {
    c->null_byte = 2;
    return 0;
  }
  return ok;
}

