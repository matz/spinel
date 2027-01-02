/* The recorder's literal declaration contract becomes ordinary Ruby AST
 * before scope registration. Method lookup, reachability and call plans then
 * see the same definitions as Ruby-written methods. */
#include "analyze_internal.h"
#include "sp_buf.h"
#include "cext_bridge.h"
#include <ctype.h>

static const char *text(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) != NK_StringNode)
    unsupported_feature(c, site, "C extension declarations require literal strings");
  return nt_str(c->nt, n, "content");
}
static long long integer(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) == NK_IntegerNode) return nt_int(c->nt, n, "value", 0);
  if (nt_kind(c->nt, n) == NK_CallNode && nt_name_is(c->nt, n, SYM_UMINUS))
    return -integer(c, site, nt_ref(c->nt, n, "receiver"));
  unsupported_feature(c, site, "C extension declarations require literal integers");
}
static int boolean(Compiler *c, int site, int n) {
  if (nt_kind(c->nt, n) == NK_TrueNode) return 1;
  if (nt_kind(c->nt, n) == NK_FalseNode) return 0;
  unsupported_feature(c, site, "C extension declarations require literal booleans");
}
static void need(Compiler *c, int site, int actual, int expected) {
  if (actual != expected) unsupported_feature(c, site, "invalid C extension declaration argument count");
}
static void path(Compiler *c, int site, const char *s) {
  const char *p = s;
  for (;;) {
    if (!p || !isupper((unsigned char)*p))
      unsupported_feature(c, site, "invalid C extension constant path");
    while (isalnum((unsigned char)*p) || *p == '_') p++;
    if (!*p) return;
    if (p[0] != ':' || p[1] != ':')
      unsupported_feature(c, site, "invalid C extension constant path");
    p += 2;
  }
}
/* `*` and `?` over a method name (a recipe's computed_names) */
static int cext_glob(const char *g, const char *s) {
  if (!*g) return !*s;
  if (*g == '*') return cext_glob(g + 1, s) || (*s && cext_glob(g, s + 1));
  return *s && (*g == '?' || *g == *s) && cext_glob(g + 1, s + 1);
}
static void symbol(Buf *b, const char *s) {
  buf_puts(b, ":'");
  for (const char *p = s; *p; p++) {
    if (*p == '\'' || *p == '\\') buf_puts(b, "\\");
    buf_putn(b, p, 1);
  }
  buf_puts(b, "'");
}
static void name_add(char ***names, int *count, const char *name) {
  *names = sp_xrealloc(*names, sizeof(char *) * (size_t)(*count + 1));
  (*names)[(*count)++] = name ? sp_xstrdup(name) : NULL;
}
static void graft(Compiler *c, int site, Buf *b, int ext, int slot, int arity, const char *constant) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeTable *tmp = sp_parse_snippet(b->p ? b->p : "nil");
  if (!tmp) unsupported_feature(c, site, "invalid recorder declaration");
  int st = nt_ref(tmp, tmp->root_id, "statements");
  int ns = 0; const int *nodes = nt_arr(tmp, st, "body", &ns);
  if (ns != 1) unsupported_feature(c, site, "recorder declaration must produce one statement");
  int root = comp_import_subtree(c, tmp, nodes[0]);
  nt_free(tmp);
  if (root < 0) unsupported_feature(c, site, "cannot import recorder declaration");
  int line = nt_int(nt, site, "node_line", 1), file = nt_int(nt, site, "node_file", -1);
  for (int i = root; i < nt->count; i++) {
    nt_node_set_int(nt, i, "node_line", line);
    if (file >= 0) nt_node_set_int(nt, i, "node_file", file);
    if (nt_kind(nt, i) == NK_CallNode) {
      const char *name = nt_str(nt, i, "name");
      if (name && !strncmp(name, "__cext_", 7)) {
        nt_node_set_int(nt, i, "cext_synthetic", 1);
        if (sp_streq(name, "__cext_ivars")) nt_node_set_int(nt, i, "cext_ivars", 1);
      }
    }
    if (constant && nt_kind(nt, i) == NK_ConstantWriteNode) nt_node_set_str(nt, i, "name", constant);
    if (slot >= 0 && nt_kind(nt, i) == NK_ParametersNode) nt_node_set_int(nt, i, "cext_arity", arity);
    if (slot >= 0 && nt_kind(nt, i) == NK_ArrayNode) nt_node_set_int(nt, i, "cext_args", 1);
    if (slot >= 0 && nt_kind(nt, i) == NK_DefNode) {
      nt_node_set_int(nt, i, "cext_extension", ext + 1);
      nt_node_set_int(nt, i, "cext_function", slot);
      nt_node_set_int(nt, i, "cext_arity", arity);
    }
  }
  elab_swap_nodes(c, site, root);
  nt_node_reset(nt, root, "NilNode");
  free(b->p);
  memset(b, 0, sizeof(*b));
}
/* Does module or class header `id` of the program open the constant path `want`? */
static int header_opens(Compiler *c, int id, const char *want) {
  const NodeTable *nt = c->nt;
  const int *parent = comp_parent_map(c);
  size_t end = strlen(want);   /* what is not matched yet, read from the leaf outwards */
  for (int q = id; q >= 0; q = parent[q]) {
    if (!nt_is_class_or_mod_kind(nt_kind(nt, q))) continue;
    if (!end) return 0;
    for (int cp = nt_ref(nt, q, "constant_path"); cp >= 0; cp = nt_ref(nt, cp, "parent")) {
      if (!nt_is_const_ref_kind(nt_kind(nt, cp))) return 0;
      const char *leaf = nt_str(nt, cp, "name");
      size_t n = leaf ? strlen(leaf) : 0;
      if (!n || n > end || memcmp(want + end - n, leaf, n)) return 0;
      end -= n;
      if (end) {
        if (end < 3 || memcmp(want + end - 2, "::", 2)) return 0;
        end -= 2;
      }
      if (nt_kind(nt, cp) == NK_ConstantReadNode) break;
      if (nt_ref(nt, cp, "parent") < 0) return end == 0;
    }
  }
  return end == 0;
}
static int program_module(Compiler *c, const char *name) {
  NT_FOREACH_KIND(c->nt, NK_ModuleNode, id) if (header_opens(c, id, name)) return 1;
  return 0;
}
static int owner_module(const Compiler *c, const char *name) {
  for (int i = c->n_cext_classes - 1; i >= 0; i--)
    if (sp_streq(c->cext_classes[i].path, name)) return c->cext_classes[i].module;
  return is_builtin_module_const_name(name);
}
static void owner_open(Compiler *c, int site, Buf *b, const char *name) {
  path(c, site, name);
  buf_printf(b, "%s %s\n", owner_module(c, name) ? "module" : "class", name);
}
/* 1 for Rational, 2 for Complex, both for Numeric, 0 for another constant */
static int numeric_class_bits(const NodeTable *nt, int cp) {
  const char *cn = cp >= 0 && nt_is_const_ref_kind(nt_kind(nt, cp)) ? nt_str(nt, cp, "name") : NULL;
  return !cn ? 0 : sp_streq(cn, "Rational") ? 1 : sp_streq(cn, "Complex") ? 2 : sp_streq(cn, "Numeric") ? 3 : 0;
}
/* ...of the class that ClassNode id of the program opens: `class Numeric` in a module's or a class's body is a class of
   its own, and one of builtins/numeric.rb, which a subclass of Numeric loads, is not the program's */
static int numeric_class_opened(const NodeTable *nt, int id) {
  int cp = nt_ref(nt, id, "constant_path"), bits = numeric_class_bits(nt, cp);
  if (!bits || nt_int(nt, id, "node_bi", 0)) return 0;
  if (nt_kind(nt, cp) == NK_ConstantPathNode) return nt_ref(nt, cp, "parent") < 0 ? bits : 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) if (nt_subtree_contains(nt, m, id)) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) if (k != id && nt_subtree_contains(nt, k, id)) return 0;
  return bits;
}
static int to_int_name(const char *s, int with_to_i) {
  return s && (sp_streq(s, "to_int") || (with_to_i && sp_streq(s, "to_i")));
}
static int class_edit_word(const char *s) {
  static const char *const w[] = { "prepend", "include", "class_eval", "module_eval", "class_exec", "module_exec", "define_method",
                                   "alias_method", "undef_method", "remove_method", "send", "__send__", "public_send", NULL };
  for (int i = 0; s && w[i]; i++) if (sp_streq(s, w[i])) return 1;
  return 0;
}
/* Is statement id of a class body `undef to_int` or `undef_method :to_int`? */
static int undefs_to_int(const NodeTable *nt, int id) {
  int n = 0; const int *av = NULL;
  if (nt_kind(nt, id) == NK_UndefNode) av = nt_arr(nt, id, "names", &n);
  else if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0 && nt_str(nt, id, "name") &&
           sp_streq(nt_str(nt, id, "name"), "undef_method")) av = nt_call_args(nt, id, &n);
  for (int i = 0; av && i < n; i++)
    if (nt_kind(nt, av[i]) == NK_SymbolNode && to_int_name(nt_str(nt, av[i], "value"), 0)) return 1;
  return 0;
}
/* Does the program define to_int in the body of `class Rational`, `class Complex` or `class Numeric`? Which of them do is
   told in cext_to_int_own, and which undefine it in cext_to_int_undef. What else changes the to_int of one is told in
   cext_to_int_edits: a def of to_i, which Numeric#to_int calls, a def that is no plain statement of the body, an alias,
   and a mixin or an eval where the program has a to_int or a to_i. */
static int numeric_defs_to_int(Compiler *c) {
  const NodeTable *nt = c->nt;
  int own = 0, spelled = 0, edits = 0, undef = 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) spelled |= !nt_int(nt, d, "node_bi", 0) && to_int_name(nt_str(nt, d, "name"), 1);
  NT_FOREACH_KIND(nt, NK_SymbolNode, d) spelled |= !nt_int(nt, d, "node_bi", 0) && to_int_name(nt_str(nt, d, "value"), 1);
  if (!spelled) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id)
    if (class_edit_word(nt_str(nt, id, "name"))) edits |= numeric_class_bits(nt, nt_ref(nt, id, "receiver"));
  NT_FOREACH_KIND(nt, NK_ClassNode, id) {
    int bits = numeric_class_opened(nt, id), body = nt_ref(nt, id, "body"), n = 0, cls = bits == 3 ? 4 : bits;
    if (!bits || body < 0) continue;
    const int *st = nt_arr(nt, body, "body", &n);
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, st[i]) == NK_DefNode && nt_ref(nt, st[i], "receiver") < 0) {
        if (to_int_name(nt_str(nt, st[i], "name"), 0)) own |= cls;
        else if (cls != 4 && to_int_name(nt_str(nt, st[i], "name"), 1)) edits |= bits;   /* (each has a to_i before Numeric's) */
      }
      else if (undefs_to_int(nt, st[i])) undef |= cls;
      else if (nt_kind(nt, st[i]) != NK_DefNode) {
        NT_FOREACH_KIND(nt, NK_DefNode, d)
          if (to_int_name(nt_str(nt, d, "name"), 1) && nt_subtree_contains(nt, st[i], d)) edits |= bits;
        NT_FOREACH_KIND(nt, NK_SymbolNode, d)
          if (to_int_name(nt_str(nt, d, "value"), 1) && nt_subtree_contains(nt, st[i], d)) edits |= bits;
        const char *word = nt_kind(nt, st[i]) == NK_CallNode ? nt_str(nt, st[i], "name") : NULL;
        if (class_edit_word(word) && nt_ref(nt, st[i], "receiver") < 0) edits |= bits;
      }
  }
  if (own & undef) edits |= ((own & undef) & 4) ? 3 : own & undef;   /* the later of the two holds */
  c->cext_to_int_edits = edits; c->cext_to_int_own = own; c->cext_to_int_undef = undef;
  return own;
}
/* NUM2LONG and its kin send such a to_int, so it gets the stub that a send in the extension's own C has, declared after
   the first extension's header. */
static void declare_to_int_stub(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!numeric_defs_to_int(c)) return;
  int at = -1, st = -1;
  NT_FOREACH_KIND(nt, NK_StatementsNode, id) {
    int n = 0; const int *body = nt_arr(nt, id, "body", &n);
    for (int i = 0; i < n; i++) {
      const char *name = nt_kind(nt, body[i]) == NK_CallNode ? nt_str(nt, body[i], "name") : NULL;
      if (name && sp_streq(name, "__cext_extension") && (at < 0 || body[i] < at)) { at = body[i]; st = id; }
    }
  }
  if (at < 0) return;
  NodeTable *tmp = sp_parse_snippet("__cext_stub(0, \"to_int\", 0)");
  int n = 0; const int *roots = tmp ? nt_arr(tmp, nt_ref(tmp, tmp->root_id, "statements"), "body", &n) : NULL;
  int stub = n == 1 ? comp_import_subtree(c, tmp, roots[0]) : -1;
  if (tmp) nt_free(tmp);
  if (stub < 0) unsupported_feature(c, at, "cannot declare the C extension stub of to_int");
  int nb = 0; const int *body = nt_arr(nt, st, "body", &nb);
  int *grown = sp_xmalloc(sizeof(int) * (size_t)(nb + 1)), k = 0;
  for (int i = 0; i < nb; i++) { grown[k++] = body[i]; if (body[i] == at) grown[k++] = stub; }
  nt_node_set_arr(nt, st, "body", grown, k);
  free(grown);
}
/* Does Object's to_int, where desugar_builtin_reopen_methods puts the def of `class Rational`, test self for cn? */
static int object_to_int_tests(Compiler *c, const char *cn) {
  const NodeTable *nt = c->nt;
  int oc = comp_core_class(c, CORE_OBJECT), mi = oc >= 0 ? comp_method_in_class(c, oc, "to_int") : -1;
  if (mi < 0) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int n = 0; const int *av = id < c->node_cap && c->nscope[id] == mi ? nt_call_args(nt, id, &n) : NULL;
    if (n == 1 && nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), "is_a?") &&
        nt_kind(nt, nt_ref(nt, id, "receiver")) == NK_SelfNode && nt_kind(nt, av[0]) == NK_ConstantReadNode &&
        sp_streq(nt_str(nt, av[0], "name"), cn)) return 1;
  }
  return 0;
}
/* How NUM2LONG and its kin convert a value of the builtin class cn (sp_cext.h), NULL for the builtin's own to_int */
const char *cext_numeric_to_int_route(Compiler *c, const char *cn, int bit) {
  if (c->cext_to_int_edits & bit) return "SP_CEXT_TO_INT_REFUSED";
  if ((c->cext_to_int_own & bit) && object_to_int_tests(c, cn)) return "SP_CEXT_TO_INT_SENT";
  if (c->cext_to_int_undef & bit) return "SP_CEXT_TO_INT_NONE";
  return c->cext_to_int_own & 4 ? "SP_CEXT_TO_INT_SENT" : c->cext_to_int_undef & 4 ? "SP_CEXT_TO_INT_NONE" : NULL;
}
/* rb_funcall(a, '+', 1, b) uses the character code as the Symbol ID.
   Fill the low slots with builtin method names before assigning IDs. */
static void place_operator_symbols(Compiler *c) {
  for (int i = 0; c->nsymbols <= '~' && i < bop_row_count(); i++)
    if (!(bop_row(i)->flags & BOPF_INTERNAL)) comp_sym_intern(c, bop_row(i)->name);
  if (c->nsymbols <= '~') unsupported_feature(c, c->nt->root_id, "too few builtin names to place C operator IDs");
  for (const char *op = "+-*/%<>!~^&|`"; *op; op++) {
    int at = *op, from = comp_sym_intern_n(c, op, 1);
    char *name = c->symbols[at];
    size_t len = c->symbol_lens[at];
    c->symbols[at] = c->symbols[from];
    c->symbol_lens[at] = 1;
    c->symbols[from] = name;
    c->symbol_lens[from] = len;
  }
}

/* The C methods declared so far, for the super method rb_call_super reaches:
   the method of the same name and scope on the nearest ancestor class the
   same extension declared, which is also a C method. */
typedef struct { int ext, singleton, slot, arity; char *owner, *name; } CextMethodSeen;
static CextMethodSeen *cext_methods_seen;
static int n_cext_methods_seen;
static const char *cext_class_parent(const Compiler *c, int ext, const char *cn) {
  for (int q = c->n_cext_classes - 1; q >= 0; q--)
    if (c->cext_classes[q].extension == ext && sp_streq(c->cext_classes[q].path, cn)) return c->cext_classes[q].parent;
  return NULL;
}
/* A `when` of the glob stub's case for a method name the glob matches, once each */
static void glob_when(Buf *b, char ***seen, int *nseen, const char *key, const char *dn, int argc) {
  if (!dn || !cext_glob(key, dn)) return;
  for (int q = 0; q < *nseen; q++) if (sp_streq((*seen)[q], dn)) return;
  *seen = sp_xrealloc(*seen, sizeof(char *) * (size_t)(*nseen + 1));
  (*seen)[(*nseen)++] = sp_xstrdup(dn);
  buf_puts(b, "when "); symbol(b, dn); buf_puts(b, " then r.__send__("); symbol(b, dn);
  for (int j = 0; j < argc; j++) buf_printf(b, ", a%d", j);
  buf_puts(b, ", &block)\n");
}
static void record_cext_super(Compiler *c, int ext, const char *cn, const char *mn, int singleton, int slot, int arity) {
  (void)c;
  cext_methods_seen = sp_xrealloc(cext_methods_seen, sizeof(CextMethodSeen) * (size_t)(n_cext_methods_seen + 1));
  cext_methods_seen[n_cext_methods_seen++] = (CextMethodSeen){ext, singleton, slot, arity, sp_xstrdup(cn), sp_xstrdup(mn)};
}
/* Once every method is registered (an Init may define a subclass's method
 * before its parent's): each slot's super is the method of its name the
 * extension defined last on the nearest ancestor. */
static void resolve_cext_supers(Compiler *c) {
  for (int i = 0; i < n_cext_methods_seen; i++) {
    CextMethodSeen *me = &cext_methods_seen[i];
    CextExtension *e = &c->cext_extensions[me->ext];
    int depth = 0;
    for (const char *p = cext_class_parent(c, me->ext, me->owner); p && depth < 64; p = cext_class_parent(c, me->ext, p), depth++) {
      for (int k = n_cext_methods_seen - 1; k >= 0; k--) {
        CextMethodSeen *m = &cext_methods_seen[k];
        if (m->ext != me->ext || m->singleton != me->singleton || !sp_streq(m->owner, p) || !sp_streq(m->name, me->name)) continue;
        e->supers = sp_xrealloc(e->supers, sizeof(int) * 2 * (size_t)(me->slot + 1));
        for (int s = e->nsupers; s <= me->slot; s++) e->supers[2 * s] = e->supers[2 * s + 1] = -1;
        if (e->nsupers < me->slot + 1) e->nsupers = me->slot + 1;
        e->supers[2 * me->slot] = m->slot; e->supers[2 * me->slot + 1] = m->arity;
        depth = 64; break;
      }
    }
  }
}
void desugar_cext_decls(Compiler *c) {
  if (!c->nt->has_cext_decls) return;
  declare_to_int_stub(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, ext = -1, operators = 0;
  /* The files that continue an extension another file declared (a computed
     name's stubs) go after every other: a program may require one ahead of
     the file that requires the extension's own declarations. */
  int *cont_file = NULL, ncont = 0;
  for (int site = 0; site < n0; site++)
    if (nt_kind(nt, site) == NK_CallNode && nt_ref(nt, site, "receiver") < 0 && nt_str(nt, site, "name") &&
        sp_streq(nt_str(nt, site, "name"), "__cext_extension_continue")) {
      cont_file = sp_xrealloc(cont_file, sizeof(int) * (size_t)(ncont + 1));
      cont_file[ncont++] = nt_int(nt, site, "node_file", -1);
    }
  for (int pass = 0; pass < (ncont ? 2 : 1); pass++)
  for (int site = 0; site < n0; site++) {
    if (nt_kind(nt, site) != NK_CallNode || nt_ref(nt, site, "receiver") >= 0) continue;
    const char *name0 = nt_str(nt, site, "name");
    if (!name0 || strncmp(name0, "__cext_", 7)) continue;
    if (ncont) {
      int f = nt_int(nt, site, "node_file", -1), in_cont = 0;
      for (int q = 0; q < ncont; q++) in_cont |= cont_file[q] == f;
      if (in_cont != pass) continue;
    }
    char *name = sp_xstrdup(name0);
    int an = nt_ref(nt, site, "arguments"), ac = 0;
    const int *av0 = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
    int *av = sp_xmalloc(sizeof(int) * (size_t)(ac + 1));
    if (ac) memcpy(av, av0, sizeof(int) * (size_t)ac);
    Buf b = {0}; int slot = -1, arity = 0;
    const char *constant = NULL;
    if (sp_streq(name, "__cext_extension")) {
      /* (and, from a recorder that knows them, the host's facts: closed, errinfo, the constant paths read by
         a literal name; cext-record.rb's host_facts. The class facts do not read them yet) */
      if (ac != 3) need(c, site, ac < 5 ? ac : 5, 5);
      const char *en = text(c, site, av[0]), *init = text(c, site, av[1]);
      if (integer(c, site, av[2]) != 1) unsupported_feature(c, site, "unsupported C extension manifest version");
      if (strncmp(init, "Init_", 5)) unsupported_feature(c, site, "invalid C extension initializer");
      for (const char *p = init; *p; p++)
        if (!isalnum((unsigned char)*p) && *p != '_') unsupported_feature(c, site, "invalid C extension initializer");
      for (int q = 0; q < c->n_cext_extensions; q++)
        if (sp_streq(c->cext_extensions[q].name, en)) unsupported_feature(c, site, "duplicate C extension manifest");
      ext = c->n_cext_extensions++;
      c->cext_extensions = sp_xrealloc(c->cext_extensions, sizeof(CextExtension) * (size_t)c->n_cext_extensions);
      c->cext_extensions[ext] = (CextExtension){sp_xstrdup(en), sp_xstrdup(init), 0, 0, 0, 0, NULL, 0};
      if (ac >= 5) {
        CextExtension *e = &c->cext_extensions[ext];
        e->host_known = 1;
        e->host_closed = boolean(c, site, av[3]);
        e->host_errinfo = boolean(c, site, av[4]);
        e->host_paths = ac > 5 ? sp_xmalloc(sizeof(char *) * (size_t)(ac - 5)) : NULL;
        for (int q = 5; q < ac; q++) {
          const char *hp = text(c, site, av[q]);
          path(c, site, hp);
          e->host_paths[e->nhost_paths++] = sp_xstrdup(hp);
        }
      }
      buf_printf(&b, "__cext_init(%d)", ext);
    } else if (sp_streq(name, "__cext_extension_continue")) {
      /* a later file's declarations of an extension a file before declared
         (the stubs of a computed name, which a program requires on its own) */
      need(c, site, ac, 1);
      const char *en = text(c, site, av[0]);
      ext = -1;
      for (int q = 0; q < c->n_cext_extensions; q++) if (sp_streq(c->cext_extensions[q].name, en)) ext = q;
      if (ext < 0) unsupported_feature(c, site, "C extension declarations continue an extension no file declared");
      buf_puts(&b, "nil");
    } else {
      if (ext < 0) unsupported_feature(c, site, "C extension declaration precedes its manifest header");
      if (sp_streq(name, "__cext_reference")) {
        need(c, site, ac, 1);
        const char *cn=text(c,site,av[0]);path(c,site,cn);
        int q=c->n_cext_classes++;
        c->cext_classes=sp_xrealloc(c->cext_classes,sizeof(CextClass)*(size_t)c->n_cext_classes);
        c->cext_classes[q]=(CextClass){sp_xstrdup(cn),program_module(c,cn),-1,-1,site};
        buf_printf(&b,"%s\n",cn);
      } else if (sp_streq(name, "__cext_class") || sp_streq(name, "__cext_module")) {
        int mod = sp_streq(name, "__cext_module"); need(c, site, ac, mod ? 1 : 2);
        const char *cn = text(c, site, av[0]); path(c, site, cn);
        const char *parent = mod ? NULL : text(c, site, av[1]); if (parent) path(c, site, parent);
        int q = c->n_cext_classes++;
        c->cext_classes = sp_xrealloc(c->cext_classes, sizeof(CextClass) * (size_t)c->n_cext_classes);
        c->cext_classes[q] = (CextClass){sp_xstrdup(cn), mod, ext, -1, site, NULL, parent ? sp_xstrdup(parent) : NULL};
        buf_printf(&b, "%s %s", mod ? "module" : "class", cn);
        if (parent) buf_printf(&b, " < %s", parent);
        buf_puts(&b, "\nend\n");
      } else if (sp_streq(name, "__cext_struct")) {
        if (ac < 3) need(c, site, ac, 3);
        const char *cn = text(c, site, av[0]), *anonymous = text(c, site, av[1]);
        path(c, site, cn); path(c, site, anonymous);
        int q = c->n_cext_classes++;
        c->cext_classes = sp_xrealloc(c->cext_classes, sizeof(CextClass) * (size_t)c->n_cext_classes);
        c->cext_classes[q] = (CextClass){sp_xstrdup(cn), 0, ext, -1, site, sp_xstrdup(anonymous)};
        buf_printf(&b, "%s = Struct.new(", cn);
        for (int m = 3; m < ac; m++) {
          if (m > 3) buf_puts(&b, ", ");
          symbol(&b, text(c, site, av[m]));
        }
        buf_puts(&b, ")\n");
        /* the bridge keeps the value of the constant Init bound it to, which this line defines */
        if (boolean(c, site, av[2])) {
          const char *key = strrchr(cn, ':');
          name_add(&c->cext_extensions[ext].constant_names, &c->cext_extensions[ext].constants, key ? key + 1 : cn);
        }
      } else if (sp_streq(name, "__cext_method")) {
        need(c, site, ac, 6);
        const char *cn = text(c, site, av[0]); (void)text(c, site, av[1]);
        const char *scope = text(c, site, av[2]), *vis = text(c, site, av[3]);
        arity = (int)integer(c, site, av[4]); slot = (int)integer(c, site, av[5]);
        if (arity < -2 || arity > 15 || slot != c->cext_extensions[ext].slots)
          unsupported_feature(c, site, "unsupported C extension arity or registration order");
        name_add(&c->cext_extensions[ext].slot_names, &c->cext_extensions[ext].slots, text(c, site, av[1]));
        if (!sp_streq(scope, "instance") && !sp_streq(scope, "singleton")) unsupported_feature(c, site, "invalid C extension method scope");
        if (!sp_streq(vis, "private") && !sp_streq(vis, "public") &&
            !(sp_streq(vis, "protected") && sp_streq(scope, "instance")))
          unsupported_feature(c, site, "invalid C extension visibility");
        if (sp_streq(vis, "private") && sp_streq(scope, "singleton"))
          unsupported_feature(c, site, "private C extension singleton methods are unsupported");
        record_cext_super(c, ext, cn, text(c, site, av[1]), sp_streq(scope, "singleton"), slot, arity);
        owner_open(c, site, &b, cn);
        if (!sp_streq(vis, "public")) buf_printf(&b, "%s ", vis);
        buf_printf(&b, "def %s__cext_method(", sp_streq(scope, "singleton") ? "self." : "");
        /* Fixed arguments must use ordinary arity validation; the double-underscore
         * convention exempts compiler forwarding slots from those checks. */
        if (arity < 0) buf_puts(&b, "*__cext_args");
        else for (int j = 0; j < arity; j++) buf_printf(&b, "%s_cext_a%d", j ? ", " : "", j);
        buf_puts(&b, arity == 0 ? "&__cext_block)\n" : ", &__cext_block)\n");
        buf_printf(&b, "__cext_invoke(%d, %d, self, ", ext, slot);
        if (arity < 0) buf_puts(&b, "__cext_args");
        else {
          buf_puts(&b, "[");
          for (int j = 0; j < arity; j++) buf_printf(&b, "%s_cext_a%d", j ? ", " : "", j);
          buf_puts(&b, "]");
        }
        buf_puts(&b, ", __cext_block)\nend\nend\n");
      } else if (sp_streq(name, "__cext_allocator")) {
        need(c, site, ac, 2); const char *cn = text(c, site, av[0]);
        int alloc = (int)integer(c, site, av[1]);
        if (alloc != c->cext_extensions[ext].slots) unsupported_feature(c, site, "invalid C extension allocator registration order");
        name_add(&c->cext_extensions[ext].slot_names, &c->cext_extensions[ext].slots, NULL);
        int found = 0;
        for (int q = 0; q < c->n_cext_classes; q++) if (sp_streq(c->cext_classes[q].path, cn)) {
          c->cext_classes[q].allocator = alloc; c->cext_classes[q].extension = ext; found = 1;
        }
        if (!found) unsupported_feature(c, site, "C extension allocator needs a manifest class");
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_undef_allocator")) {
        /* No allocator: instances come only from TypedData_Make_Struct /
         * TypedData_Wrap_Struct in C, and Ruby's new and allocate raise as
         * CRuby's do for a class whose allocator is undefined. */
        need(c, site, ac, 1); const char *cn = text(c, site, av[0]);
        int found = 0;
        for (int q = 0; q < c->n_cext_classes; q++) if (sp_streq(c->cext_classes[q].path, cn) && !c->cext_classes[q].module) {
          c->cext_classes[q].allocator = -2; c->cext_classes[q].extension = ext; found = 1;
        }
        if (!found) unsupported_feature(c, site, "C extension allocator needs a manifest class");
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_undef_method")) {
        /* Only initialize / initialize_copy of a class without an allocator:
         * new, allocate, dup and clone raise before either could run, so
         * their absence is not observable. Any other undef is refused, as
         * Module#undef_method is. */
        need(c, site, ac, 2);
        const char *cn = text(c, site, av[0]), *mn = text(c, site, av[1]);
        int undefined_allocator = 0;
        for (int q = 0; q < c->n_cext_classes; q++)
          if (sp_streq(c->cext_classes[q].path, cn) && c->cext_classes[q].allocator == -2) undefined_allocator = 1;
        if (!undefined_allocator || (!sp_streq(mn, "initialize") && !sp_streq(mn, "initialize_copy")))
          unsupported_feature(c, site, "rb_undef_method is supported only for initialize and initialize_copy of a class whose allocator is undefined");
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_alias")) {
        need(c, site, ac, 3); owner_open(c, site, &b, text(c, site, av[0]));
        buf_puts(&b, "alias_method "); symbol(&b, text(c, site, av[1])); buf_puts(&b, ", "); symbol(&b, text(c, site, av[2])); buf_puts(&b, "\nend\n");
      } else if (sp_streq(name, "__cext_attribute")) {
        need(c, site, ac, 4); owner_open(c, site, &b, text(c, site, av[0]));
        int r = boolean(c, site, av[2]), w = boolean(c, site, av[3]);
        if (r || w) { buf_printf(&b, "attr_%s ", r && w ? "accessor" : r ? "reader" : "writer"); symbol(&b, text(c, site, av[1])); }
        buf_puts(&b, "\nend\n");
      } else if (sp_streq(name, "__cext_include") || sp_streq(name, "__cext_prepend") || sp_streq(name, "__cext_extend")) {
        need(c, site, ac, 2); owner_open(c, site, &b, text(c, site, av[0]));
        const char *mod = text(c, site, av[1]); path(c, site, mod);
        buf_printf(&b, "%s %s\nend\n", name + 7, mod);
      } else if (sp_streq(name, "__cext_ivar") || sp_streq(name, "__cext_eval") || sp_streq(name, "__cext_constant_reads")) {
        need(c, site, ac, sp_streq(name, "__cext_constant_reads") ? 0 : 1);
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_link")) {
        /* A bundled package's extension, built by make (packages/<pkg>/
           build/cext): the archive to link, relative to the declaration
           file, and the libraries it needs (`;`-separated). The driver takes
           the `_mt` variant of the archive for a threaded program. */
        need(c, site, ac, 2);
        const char *archive = text(c, site, av[0]), *libs = text(c, site, av[1]);
        const char *file = nt_file_path(nt, (int)nt_int(nt, site, "node_file", -1));
        /* root-relative, as native_obj's paths are (the driver resolves them
           beside lib/, RUN_ONE_TEST from the tree's root): from the file's
           last "packages/" on, with the archive's `..` folded */
        const char *pk = NULL;
        for (const char *q = file; q && (q = strstr(q, "/packages/")); q++) pk = q + 1;
        char path[2048];
        if (archive[0] == '/' || !pk) snprintf(path, sizeof path, "%s", archive);
        else {
          const char *slash = strrchr(pk, '/');
          snprintf(path, sizeof path, "%.*s/%s", (int)(slash - pk), pk, archive);
          /* fold each "seg/../" */
          for (char *dd; (dd = strstr(path, "/../")); ) {
            char *seg = dd;
            while (seg > path && seg[-1] != '/') seg--;
            memmove(seg, dd + 4, strlen(dd + 4) + 1);
          }
        }
        int seen = 0;
        for (int k = 0; k < c->n_native_objs; k++) if (sp_streq(c->native_objs[k].path, path)) seen = 1;
        if (!seen) {
          c->native_objs = ffi_grow(c->native_objs, c->n_native_objs, &c->c_native_objs, 8, sizeof(NativeObj));
          int oi = c->n_native_objs++;
          c->native_objs[oi].mod = sp_xstrdup("cext");
          c->native_objs[oi].path = sp_xstrdup(path);
          c->native_objs[oi].feat = sp_xstrdup("");
        }
        if (libs[0]) {
          int li = -1;
          for (int k = 0; k < c->n_ffi_libs; k++) if (sp_streq(c->ffi_libs[k].mod, "cext")) li = k;
          if (li < 0) {
            c->ffi_libs = ffi_grow(c->ffi_libs, c->n_ffi_libs, &c->c_ffi_libs, 8, sizeof(FfiLib));
            c->ffi_libs[c->n_ffi_libs].mod = sp_xstrdup("cext");
            c->ffi_libs[c->n_ffi_libs].names = sp_xstrdup(libs);
            c->n_ffi_libs++;
          }
          else ffi_semi_append(&c->ffi_libs[li].names, libs);
        }
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_stub")) {
        need(c, site, ac, 3);
        int kind = (int)integer(c, site, av[0]), argc = (int)integer(c, site, av[2]);
        const char *key = text(c, site, av[1]);
        if (kind == 11) {
          if (argc != 1 || !sp_streq(key, "new")) unsupported_feature(c, site, "invalid C extension Struct allocation");
        } else if (kind == 9 || kind == 10 ? argc != 0 : (kind < 0 || kind > 8 || argc < 0 || (kind == 8 && !argc) || ((kind == 6 || kind == 7) && argc != 1)))
          unsupported_feature(c, site, "invalid C extension dispatch stub");
        int idx = c->n_cext_stubs++;
        c->cext_stubs = sp_xrealloc(c->cext_stubs, sizeof(CextStub) * (size_t)c->n_cext_stubs);
        c->cext_stubs[idx] = (CextStub){sp_xstrdup(key), kind, argc, site};
        buf_printf(&b, "def __cext_dispatch_%d(r", idx);
        if (kind == 5 || kind == 7) buf_puts(&b, ", name");
        for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
        buf_puts(&b, ", &block)\n__cext_box(block)\n__cext_box(");
        if (kind == 10) {
          /* rb_obj_instance_variables bypasses Ruby overrides. */
          buf_puts(&b, "__cext_ivars(r)");
        } else if (kind == 9) {
          /* A blank instance, with no arguments or forwarded block. */
          buf_puts(&b, "r.allocate");
        } else if (kind == 5 && key[0]) {
          /* ...whose names the recipe bounds by a glob (racc's _reduce_*): a
           * send of each method of the program the glob matches, by name */
          buf_puts(&b, "case name\n");
          char **seen = NULL; int nseen = 0;
          NT_FOREACH_KIND(nt, NK_DefNode, d) glob_when(&b, &seen, &nseen, key, nt_str(nt, d, "name"), argc);
          /* (an alias is a method of its own name, as is a define_method's) */
          NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) glob_when(&b, &seen, &nseen, key, an_literal_name(nt, nt_ref(nt, d, "new_name")), argc);
          NT_FOREACH_KIND(nt, NK_CallNode, d) {
            const char *cn = nt_str(nt, d, "name");
            int args = nt_ref(nt, d, "arguments"), n = 0;
            if (!cn || args < 0 || (!sp_streq(cn, "alias_method") && !sp_streq(cn, "define_method"))) continue;
            const int *av = nt_arr(nt, args, "arguments", &n);
            if (n >= 1) glob_when(&b, &seen, &nseen, key, an_literal_name(nt, av[0]), argc);
          }
          /* ...and the ones a String the program evaluates defines (a racc
             parser's `module_eval(<<'.,.,')` of each `def _reduce_N`) */
          NT_FOREACH_KIND(nt, NK_StringNode, sn) {
            const char *txt = nt_str(nt, sn, "content");
            for (const char *p = txt ? strstr(txt, "def ") : NULL; p; p = strstr(p + 4, "def ")) {
              if (p != txt && !isspace((unsigned char)p[-1]) && p[-1] != ';') continue;
              const char *q = p + 4; while (*q == ' ') q++;
              size_t len = 0; while (isalnum((unsigned char)q[len]) || q[len] == '_' || q[len] == '?' || q[len] == '!') len++;
              if (!len || len > 200) continue;
              char dn[256]; memcpy(dn, q, len); dn[len] = 0;
              glob_when(&b, &seen, &nseen, key, dn, argc);
            }
          }
          /* (no method of those names: a `case` needs a `when`, and the stub a
             value for the dispatch to answer, so a `when` no name matches) */
          if (!nseen) buf_puts(&b, "when :__cext_no_method then nil\n");
          for (int q = 0; q < nseen; q++) free(seen[q]);
          free(seen);
          buf_puts(&b, "else raise NoMethodError, \"undefined method '#{name}' for the C extension's send\"\nend");
        } else if (kind == 5) {
          /* An ID the extension computed from a Symbol: sent as Ruby sends a
           * computed name, over the methods the program defines. */
          buf_puts(&b, "r.__send__(name");
          for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
          buf_puts(&b, ", &block)");
        } else if (kind == 8) {
          buf_puts(&b, "r.new(");
          for (int j = 0; j < argc - 1; j++) buf_printf(&b, "a%d, ", j);
          buf_printf(&b, "**a%d)", argc - 1);
        } else if (kind == 0 && sp_streq(key, "__cext_respond_to?")) {
          /* Given a name and include_all, rb_obj_respond_to: include_all is
             passed where the object's own respond_to? takes it. Given the name
             alone, whether rb_check_funcall calls it: after the object's own
             respond_to?, the method or the program's method_missing is there.
             nil where the method_missing alone could tell. */
          buf_puts(&b, argc == 1 ?
            "(takes = __cext_respond_arity(r)\n"
            "if takes > 2 then own = false\n"
            "elsif takes == 2 then own = r.__cext_own(a0, true)\n"
            "elsif takes == 1 then own = r.__cext_own(a0)\n"
            "else own = true\nend\n"
            "hooks = __cext_respond_hooks(r)\n"
            "if takes <= 2 then own && (r.__cext_table(a0, true) || (hooks >= 2 && r.__cext_asked(a0, true) && hooks == 3) || (hooks == 1 && (takes != 0 || nil)))\n" :
            argc == 2 ?
            "(takes = __cext_respond_arity(r)\n"
            "if takes == 0 then r.__cext_table(a0, a1) || (__cext_respond_hooks(r) >= 2 && r.__cext_asked(a0, a1))\n"
            "elsif takes == 1 || !a1 then r.__cext_own(a0)\n"
            "elsif takes == 2 then r.__cext_own(a0, a1)\n" : "nil");
          if (argc == 1 || argc == 2)
            buf_puts(&b, "else ::Kernel.raise(::ArgumentError, \"respond_to? must accept 1 or 2 arguments (requires #{takes})\")\nend)");
        } else if (kind == 0) {
          /* Forwarding &nil hides a private Kernel fallback on a boxed receiver. */
          int kernel = kernel_private_method(key);
          /* A Symbol from C: its Proc sends the name, which the program spells.
             A BasicObject has __send__ alone, which calls a private method too. */
          if (!argc && sp_streq(key, "to_proc") && !an_user_defines_method(c, key))
            buf_puts(&b, "r.is_a?(::Symbol) ? lambda { |x, *a, **o, &k|\n"
                         "if ::Object === x then x.public_send(r, *a, **o, &k)\n"
                         "else\nc = ::Kernel.instance_method(:class).bind_call(x)\n"
                         "w = c.private_method_defined?(r) ? \"private\" : c.protected_method_defined?(r) ? \"protected\" : nil\n"
                         "::Kernel.raise(::NoMethodError, \"#{w} method '#{r}' called for an instance of #{c}\") if w\n"
                         "x.__send__(r, *a, **o, &k)\nend } : ");
          /* initialize answers nothing a caller reads (rb_obj_call_init
             drops it): the stub answers nil after it */
          int init = sp_streq(key, "initialize");
          if (init) buf_puts(&b, "(");
          if (kernel) buf_puts(&b, "block ? ");
          buf_puts(&b, "r.__cext_target(");
          for (int j = 0; j < argc; j++) buf_printf(&b, "%sa%d", j ? ", " : "", j);
          buf_puts(&b, argc ? ", &block)" : "&block)");
          if (kernel) {
            buf_puts(&b, " : r.__send__("); symbol(&b, key);
            for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
            buf_puts(&b, ")");
          }
          if (init) buf_puts(&b, "; nil)");
        } else if (kind == 6 || kind == 11) {
          /* a spread send: the arguments as one Array (rb_apply, and a
           * rb_funcallv whose count the extension computes) */
          if (sp_streq(key, "initialize")) buf_puts(&b, "(r.__cext_target(*a0, &block); nil)");
          else buf_puts(&b, "r.__cext_target(*a0, &block)");
        } else if (kind == 7) {
          /* ...of a name the extension computed as well */
          buf_puts(&b, "r.__send__(name, *a0, &block)");
        } else if (kind == 1 || kind == 2) {
          buf_printf(&b, "r.instance_variable_%s(", kind == 1 ? "get" : "set"); symbol(&b, key);
          buf_puts(&b, kind == 1 ? ")" : ", a0)");
        } else if (kind == 3) {
          path(c, site, key); buf_printf(&b, "r.const_get("); symbol(&b, key); buf_puts(&b, ")");
        } else buf_printf(&b, "begin\n%s\nend", key);
        buf_puts(&b, ")\nend\n");
      } else if (sp_streq(name, "__cext_operator_ids")) {
        need(c, site, ac, 0);
        if (!operators) place_operator_symbols(c);
        operators = 1;
        buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_literal_id")) {
        need(c, site, ac, 1); symbol(&b, text(c, site, av[0]));
      } else if (sp_streq(name, "__cext_funcall_arity")) {
        need(c, site, ac, 1); (void)integer(c, site, av[0]); buf_puts(&b, "nil");
      } else if (sp_streq(name, "__cext_constant")) {
        need(c, site, ac, 6);
        const char *cn = text(c, site, av[0]), *key = text(c, site, av[1]);
        path(c, site, cn); path(c, site, key);
        if (strstr(key, "::")) unsupported_feature(c, site, "C extension constant key must be a single name");
        int idx = c->cext_extensions[ext].constants;
        name_add(&c->cext_extensions[ext].constant_names, &c->cext_extensions[ext].constants, key);
        if (!sp_streq(cn, "Object")) owner_open(c, site, &b, cn);
        /* BEGIN and END are keywords at the start of a statement. Give
           the imported assignment its recorded name after parsing. */
        if (sp_streq(key, "BEGIN") || sp_streq(key, "END")) constant = key;
        buf_printf(&b, "%s = __cext_constant_value(%d, %d)\n", constant ? "Cext_constant" : key, ext, idx);
        if (!sp_streq(cn, "Object")) buf_puts(&b, "end\n");
      } else unsupported_feature(c, site, "unknown C extension declaration");
    }
    int imported = nt->count;
    graft(c, site, &b, ext, slot, arity, constant);
    if (sp_streq(name, "__cext_stub")) {
      nt_node_set_int(nt, site, "cext_extension", ext + 1);
      nt_node_set_int(nt, site, "cext_stub", c->n_cext_stubs);
      CextStub *stub = &c->cext_stubs[c->n_cext_stubs - 1];
      for (int j = imported; j < nt->count; j++) if (nt_kind(nt, j) == NK_CallNode &&
          nt_str(nt, j, "name") && sp_streq(nt_str(nt, j, "name"), "__cext_target")) {
        nt_node_set_str(nt, j, "name", stub->key);
        if (stub->kind == 11) nt_node_set_int(nt, j, "cext_struct_alloc", 1);
        /* CRuby's rb_funcall is a function call (CALL_FCALL): it reaches a private method */
        nt_set_ignore_visibility(nt, j, 1);
      }
      /* (the stub of __cext_respond_to?: the object's own respond_to?, the
         method table's answer alone, and its respond_to_missing?) */
      static const struct { const char *in, *name; } asks[] = {
        { "__cext_own", "respond_to?" }, { "__cext_table", "respond_to?" }, { "__cext_asked", "respond_to_missing?" } };
      for (int j = imported; j < nt->count; j++) for (int a = 0; a < 3; a++)
        if (nt_kind(nt, j) == NK_CallNode && nt_str(nt, j, "name") && sp_streq(nt_str(nt, j, "name"), asks[a].in)) {
          nt_node_set_str(nt, j, "name", asks[a].name);
          nt_set_ignore_visibility(nt, j, 1);
          if (a < 2) nt_pass_flag_set(nt, j, NT_PF_RTM_OR);   /* (respond_to_missing? is asked by itself) */
          if (a == 1) nt_mark_builtin_call(nt, j);
          else nt_node_set_int(nt, j, "cext_respond_ask", a + 1);
          break;
        }
      for (int j = imported; j < nt->count; j++) if (nt_kind(nt, j) == NK_DefNode) {
        nt_node_set_int(nt, j, "cext_extension", ext + 1);
        nt_node_set_int(nt, j, "cext_stub", c->n_cext_stubs);
      }
    }
    if (slot >= 0) {
      const char *mn = text(c, site, av[1]);
      for (int j = imported; j < nt->count; j++)
        if (nt_kind(nt, j) == NK_DefNode) nt_node_set_str(nt, j, "name", mn);
    }
    free(av); free(name);
  }
  free(cont_file);
  resolve_cext_supers(c);
  if (c->n_cext_extensions) comp_grow_node_arrays(c);
}
int cext_host_closed(const Compiler *c) {
  if (!c->n_cext_extensions) return 0;
  for (int e = 0; e < c->n_cext_extensions; e++)
    if (!c->cext_extensions[e].host_known || !c->cext_extensions[e].host_closed) return 0;
  return 1;
}
int cext_scope(const Compiler *c, int mi) {
  return c->n_cext_extensions && mi >= 0 && mi < c->nscopes && c->scopes[mi].def_node >= 0 &&
    nt_int(c->nt, c->scopes[mi].def_node, "cext_extension", 0) != 0;
}
static int constant_owned_in_chain(Compiler *c, int owner, const char *key) {
  if (owner == CG_NONE) return 0;
  if (const_owned_by_class(c, owner, key)) return 1;
  for (int cid = owner, n = 0; cid >= 0 && n < c->nclasses; n++, cid = c->classes[cid].parent)
    if (const_owned_by_class(c, cid, key)) return 1;
  return const_owned_by_class(c, comp_core_class(c, CORE_OBJECT), key);
}
static void builtin_constant_read(Compiler *c, int call, int mi) {
  NodeTable *nt = (NodeTable *)c->nt;
  int ac; const int *av = nt_call_args(nt, call, &ac);
  if (ac != 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return;
  const char *key = nt_str(nt, av[0], "value");
  int recv = nt_ref(nt, call, "receiver");
  int owner = const_get_recv_class(c, call, recv);
  /* the receiver's spelling for the builtin test below: a class's name, or a
     constant receiver's own (Object not reopened, a builtin module) */
  const char *oname = owner >= 0 ? c->classes[owner].name : owner != CG_NONE ? nt_str(nt, recv, "name") : NULL;
  int value = -1;
  int cls;
  const char *source = const_get_resolve(c, owner, key, &cls);
  if (source && !constant_owned_in_chain(c, owner, key)) {
    nt_node_set_int(nt, call, "cext_const_missing", 1); return;
  }
  if (source) {
    value = nt_new_node(nt, "ConstantReadNode"); nt_node_set_str(nt, value, "name", source);
  } else if (
      (builtin_class_id(key) || is_builtin_module_const_name(key) || is_builtin_exception_name(key))) {
    value = nt_new_node(nt, "ConstantReadNode"); nt_node_set_str(nt, value, "name", key);
  } else if (oname && (builtin_class_id(oname) || is_builtin_module_const_name(oname))) {
    value = nt_new_node(nt, "ConstantPathNode"); nt_node_set_str(nt, value, "name", key);
    nt_node_set_ref(nt, value, "parent", recv);
    comp_grow_node_arrays(c); c->nscope[value] = mi;
    if (!infer_cext_builtin_constant(c, value)) value = -1;
  }
  if (value >= 0) {
    comp_grow_node_arrays(c); c->nscope[value] = mi;
    nt_node_set_int(nt, call, "cext_const_node", value + 1);
  }
}
void cext_resolve_constant(Compiler *c, int call) {
  if (nt_int(c->nt, call, "cext_const_node", 0)) return;
  int ac; const int *av = nt_call_args(c->nt, call, &ac);
  if (ac != 1 || nt_kind(c->nt, av[0]) != NK_SymbolNode) return;
  const char *key = nt_str(c->nt, av[0], "value");
  int recv = nt_ref(c->nt, call, "receiver");
  int cls;
  if (!const_get_resolve(c, const_get_recv_class(c, call, recv), key, &cls)) return;
  Scope *scope = comp_scope_of(c, call);
  if (scope) builtin_constant_read(c, call, (int)(scope - c->scopes));
}
static void lower_constant_stub(Compiler *c, int mi) {
  Scope *sc = &c->scopes[mi];
  int index = nt_int(c->nt, sc->def_node, "cext_stub", 0) - 1;
  if (index < 0 || c->cext_stubs[index].kind != 3 ||
      nt_int(c->nt, sc->def_node, "cext_const_lowered", 0)) return;
  const char *key = c->cext_stubs[index].key;
  Buf body = {0};
  buf_puts(&body, "def __cext_constant_stub(r)\n");
  int opened = 0;
  for (int k = 0; k < c->nclasses; k++) {
    const char *cn = class_ruby_name(c, k);
    if (!cn) continue;
    buf_printf(&body, "%s r == __cext_class_key(\"%s\")\n__cext_box(%s.const_get(", opened++ ? "elsif" : "if", cn, cn);
    symbol(&body, key); buf_puts(&body, "))\n");
  }
  static const char *const core[] = {"Object", "BasicObject", "Class", "Module", "String", "Array", "Hash", "Integer", "Float", "IO", NULL};
  for (int i = 0; core[i]; i++) {
    buf_printf(&body, "%s r == %s\n__cext_box(%s.const_get(", opened++ ? "elsif" : "if", core[i], core[i]);
    symbol(&body, key); buf_puts(&body, "))\n");
  }
  for (int i = 0; i < c->n_cext_stubs; i++) {
    const char *cn = c->cext_stubs[i].key;
    if (c->cext_stubs[i].kind != 3 || (!builtin_class_id(cn) && !is_builtin_module_const_name(cn))) continue;
    buf_printf(&body, "elsif r == %s\n__cext_box(%s.const_get(", cn, cn);
    symbol(&body, key); buf_puts(&body, "))\n");
  }
  if (opened) buf_puts(&body, "else\n");
  buf_puts(&body, "__cext_box(Object.const_get("); symbol(&body, key); buf_puts(&body, "))\n");
  if (opened) buf_puts(&body, "end");
  buf_puts(&body, "\nend");
  NodeTable *tmp = sp_parse_snippet(body.p);
  if (!tmp) unsupported_feature(c, sc->def_node, "invalid C extension constant stub");
  int st = nt_ref(tmp, tmp->root_id, "statements"), n = 0;
  const int *roots = nt_arr(tmp, st, "body", &n);
  int start = c->nt->count;
  int tmp_body = n == 1 ? nt_ref(tmp, roots[0], "body") : -1;
  int root = tmp_body >= 0 ? comp_import_subtree(c, tmp, tmp_body) : -1;
  nt_free(tmp); free(body.p);
  if (root < 0) unsupported_feature(c, sc->def_node, "invalid C extension constant stub");
  nt_node_set_ref((NodeTable *)c->nt, sc->def_node, "body", root); { sc->body = root; comp_touch_scope(sc->idx); }
  nt_node_set_int((NodeTable *)c->nt, sc->def_node, "cext_const_lowered", 1);
  comp_grow_node_arrays(c);
  for (int id = start; id < c->nt->count; id++) {
    c->nscope[id] = mi;
    if (nt_kind(c->nt, id) == NK_CallNode && nt_name_is(c->nt, id, SYM_CONST_GET)) {
      nt_node_set_int((NodeTable *)c->nt, id, "cext_const_read", 1);
      builtin_constant_read(c, id, mi);
    }
    if (nt_kind(c->nt, id) == NK_CallNode && nt_str(c->nt, id, "name") &&
        (sp_streq(nt_str(c->nt, id, "name"), "__cext_box") || sp_streq(nt_str(c->nt, id, "name"), "__cext_class_key")))
      nt_node_set_int((NodeTable *)c->nt, id, "cext_synthetic", 1);
  }
}
void register_cext_layouts(Compiler *c) {
  if (!c->n_cext_extensions) return;
  for (int mi = 0; mi < c->nscopes; mi++) if (cext_scope(c, mi)) {
    Scope *s = &c->scopes[mi];
    if (nt_int(c->nt, s->def_node, "cext_stub", 0)) { s->is_ext_entry = 1; lower_constant_stub(c, mi); }
    for (int p = 0; p < s->nparams; p++) {
      LocalVar *lv = scope_local(s, s->pnames[p]);
      if (lv) lv_set_type(lv, p == s->rest_idx ? TY_POLY_ARRAY : TY_POLY);
    }
  }
  /* A Ruby method C may call publishes an opaque VALUE. Pin its return
   * before inference, so ordinary callers and call plans see that same box;
   * only methods named by the literal send table cross this boundary. */
  for (int q = 0; q < c->n_cext_stubs; q++) {
    CextStub *stub = &c->cext_stubs[q];
    if (stub->kind != 0) continue;
    for (int mi = 1; mi < c->nscopes; mi++) {
      Scope *s = &c->scopes[mi];
      if (s->class_id < 0 || !s->name || !sp_streq(s->name, stub->key)) continue;
      scope_set_ret(s, TY_POLY); s->ret_rbs_seeded = 1;
    }
  }
  for (int q = 0; q < c->n_cext_classes; q++) {
    CextClass *cc = &c->cext_classes[q];
    int cid = -1;
    for (int k = 0; k < c->nclasses; k++) {
      const char *ruby_name = class_ruby_name(c, k);
      if (ruby_name && sp_streq(ruby_name, cc->path)) { cid = k; break; }
    }
    /* (a class declared in a file no live require reaches, dropped under
       `require "sqlite3"` in an untaken RUBY_ENGINE
       branch; nothing makes it, and nothing of it runs) */
    if (cid < 0 && prog_node_in_dropped_file(c, cc->site)) continue;
    /* The runtime supplies IO and File, and socket classes once socket is loaded. */
    if (cid < 0 && cc->extension < 0 && io_family_name(cc->path)) continue;
    if (cid < 0) unsupported_feature(c, c->nt->root_id, "C extension class was not registered");
    /* -2: the allocator is undefined, so instances come only from
     * TypedData_Make_Struct / TypedData_Wrap_Struct; the layout is the same */
    if (cc->allocator >= 0 || cc->allocator == -2) {
      c->classes[cid].cext_layout = 1;
      c->classes[cid].instantiated = 1; comp_instantiated_gen++; comp_touch_class(cid);
      c->classes[cid].cext_extension = cc->extension + 1;
      c->classes[cid].cext_allocator = cc->allocator >= 0 ? cc->allocator : -1;
    }
  }
}

void inherit_cext_layouts(Compiler *c) {
  for (int round = 0; round < c->nclasses; round++) {
    int changed = 0;
    for (int k = 0; k < c->nclasses; k++) {
      ClassInfo *ci = &c->classes[k];
      if (ci->cext_extension || ci->parent < 0) continue;
      ClassInfo *parent = &c->classes[ci->parent];
      if (!parent->cext_extension) continue;
      ci->cext_extension = parent->cext_extension;
      ci->cext_allocator = parent->cext_allocator;
      changed = 1;
    }
    if (!changed) break;
  }
  for (int k = 0; k < c->nclasses; k++) if (c->classes[k].cext_extension) {
    if (c->classes[k].ary_root > 0 || class_is_exc_subclass(c, k))
      unsupported_feature(c, c->classes[k].def_node, "TypedData cannot use an embedded builtin layout");
    int top = k;
    while (c->classes[top].parent >= 0) top = c->classes[top].parent;
    for (int q = 0; q < c->nclasses; q++)
      for (int a = q; a >= 0; a = c->classes[a].parent)
        if (a == top) { c->classes[q].cext_layout = 1; break; }
  }
}
