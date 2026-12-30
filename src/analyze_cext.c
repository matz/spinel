/* The recorder's literal declaration contract becomes ordinary Ruby AST
 * before scope registration. Method lookup, reachability and call plans then
 * see the same definitions as Ruby-written methods. */
#include "analyze_internal.h"
#include "codegen_internal.h"
#include "cext_bridge.h"
#include <ctype.h>
#include "builtin_ops.h"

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
      if (name && !strncmp(name, "__cext_", 7)) nt_node_set_int(nt, i, "cext_synthetic", 1);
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
static const char *numeric_to_int_route(Compiler *c, const char *cn, int bit) {
  if (c->cext_to_int_edits & bit) return "SP_CEXT_TO_INT_REFUSED";
  if ((c->cext_to_int_own & bit) && object_to_int_tests(c, cn)) return "SP_CEXT_TO_INT_SENT";
  if (c->cext_to_int_undef & bit) return "SP_CEXT_TO_INT_NONE";
  return c->cext_to_int_own & 4 ? "SP_CEXT_TO_INT_SENT" : c->cext_to_int_undef & 4 ? "SP_CEXT_TO_INT_NONE" : NULL;
}
void emit_cext_to_int_routes(Compiler *c, Buf *b) {
  const char *r = numeric_to_int_route(c, "Rational", 1), *x = numeric_to_int_route(c, "Complex", 2);
  if (r) buf_printf(b, "sp_cext_rational_to_int = %s;\n", r);
  if (x) buf_printf(b, "sp_cext_complex_to_int = %s;\n", x);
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

void desugar_cext_decls(Compiler *c) {
  if (!c->nt->has_cext_decls) return;
  declare_to_int_stub(c);
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, ext = -1, operators = 0;
  for (int site = 0; site < n0; site++) {
    if (nt_kind(nt, site) != NK_CallNode || nt_ref(nt, site, "receiver") >= 0) continue;
    const char *name0 = nt_str(nt, site, "name");
    if (!name0 || strncmp(name0, "__cext_", 7)) continue;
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
        c->cext_classes[q] = (CextClass){sp_xstrdup(cn), mod, ext, -1, site};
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
        if (kind == 9 ? argc != 0 : (kind < 0 || kind > 8 || argc < 0 || (kind == 8 && !argc) || ((kind == 6 || kind == 7) && argc != 1)))
          unsupported_feature(c, site, "invalid C extension dispatch stub");
        int idx = c->n_cext_stubs++;
        c->cext_stubs = sp_xrealloc(c->cext_stubs, sizeof(CextStub) * (size_t)c->n_cext_stubs);
        c->cext_stubs[idx] = (CextStub){sp_xstrdup(key), kind, argc, site};
        buf_printf(&b, "def __cext_dispatch_%d(r", idx);
        if (kind == 5 || kind == 7) buf_puts(&b, ", name");
        for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
        buf_puts(&b, ", &block)\n__cext_box(block)\n__cext_box(");
        if (kind == 9) {
          /* A blank instance, with no arguments or forwarded block. */
          buf_puts(&b, "r.allocate");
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
          if (kernel) buf_puts(&b, "block ? ");
          buf_puts(&b, "r.__cext_target(");
          for (int j = 0; j < argc; j++) buf_printf(&b, "%sa%d", j ? ", " : "", j);
          buf_puts(&b, argc ? ", &block)" : "&block)");
          if (kernel) {
            buf_puts(&b, " : r.__send__("); symbol(&b, key);
            for (int j = 0; j < argc; j++) buf_printf(&b, ", a%d", j);
            buf_puts(&b, ")");
          }
        } else if (kind == 6) {
          /* a spread send: the arguments as one Array (rb_apply, and a
           * rb_funcallv whose count the extension computes) */
          buf_puts(&b, "r.__cext_target(*a0, &block)");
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

static void known_name(char ***names, int *count, const char *name) {
  if (!name) return;
  for (int i = 0; i < *count; i++) if (sp_streq((*names)[i], name)) return;
  *names = sp_xrealloc(*names, sizeof(char *) * (size_t)(*count + 1));
  (*names)[(*count)++] = sp_xstrdup(name);
}
static void emit_missing_cext_send(Compiler *c, Buf *b) {
  char **names = NULL; int count = 0;
  for (int i = 0; i < c->nscopes; i++) if (c->scopes[i].class_id >= 0)
    known_name(&names, &count, c->scopes[i].name);
  for (int i = 0; i < bop_row_count(); i++)   /* an internal row is the compiler's, not a method */
    if (!(bop_row(i)->flags & BOPF_INTERNAL)) known_name(&names, &count, bop_row(i)->name);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    for (int j = 0; j < ci->naliases; j++) known_name(&names, &count, ci->alias_new[j]);
    for (int j = 0; j < ci->nreaders; j++) known_name(&names, &count, ci->readers[j]);
    for (int j = 0; j < ci->nwriters; j++) {
      Buf name = {0}; buf_printf(&name, "%s=", ci->writers[j]);
      known_name(&names, &count, name.p); free(name.p);
    }
  }
  buf_puts(b, "if (kind == 0) { static const char *const known[] = {\n");
  for (int i = 0; i < count; i++) { emit_str_literal(b, names[i]); buf_puts(b, ",\n"); free(names[i]); }
  free(names);
  buf_puts(b, "NULL}; for (int i = 0; known[i]; i++) if (!strcmp(key, known[i]))\n"
              "sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"C extension called %s with %d argument%s, \"\n"
              "\"a call missing from the compiled send table\", key, argc, argc == 1 ? \"\" : \"s\")); }\n");
}
/* Keep the generated switch in emit_literal_stubs in sync. */
static unsigned dispatch_name_hash(const char *s) {
  size_t n = strlen(s);
  return n ? ((unsigned char)s[0] * 7u + (unsigned char)s[n / 2] * 5u + (unsigned char)s[n - 1] * 3u + (unsigned)n) & 255 : 0;
}
/* the method index and hash of each literal name's stub, for the two switches */
typedef struct { int mi; unsigned hash; } DispatchCase;
static int dispatch_case_order(const void *a, const void *b) {
  const DispatchCase *x = a, *y = b;
  if (x->hash != y->hash) return x->hash < y->hash ? -1 : 1;
  return (x->mi > y->mi) - (x->mi < y->mi);
}
static CextStub *scope_stub(Compiler *c, int mi) {
  Scope *sc = &c->scopes[mi];
  int idx = sc->def_node >= 0 ? nt_int(c->nt, sc->def_node, "cext_stub", 0) - 1 : -1;
  return idx < 0 ? NULL : &c->cext_stubs[idx];
}
/* spread: the sends of a literal name with a count no stub has, through the
 * stub that takes an Array; otherwise each stub for its own kind and count */
static void emit_literal_stubs(Compiler *c, Buf *b, int spread) {
  DispatchCase *cases = sp_xmalloc(sizeof *cases * (size_t)(c->nscopes + 1));
  int n = 0;
  for (int mi = 1; mi < c->nscopes; mi++) {
    CextStub *stub = scope_stub(c, mi);
    if (!stub || (spread ? stub->kind != 6 : stub->kind == 9 || stub->kind == 7 || stub->kind == 5)) continue;
    cases[n++] = (DispatchCase){mi, dispatch_name_hash(stub->key)};
  }
  /* Keep the short comparison chains in small extensions. */
  int indexed = n >= 8;
  if (indexed) {
    qsort(cases, (size_t)n, sizeof *cases, dispatch_case_order);
    buf_puts(b, "{ const size_t len = key ? strlen(key) : 0; const unsigned char *const name = (const unsigned char *)key;\n"
                "const unsigned hash = len ? (name[0] * 7u + name[len / 2] * 5u + name[len - 1] * 3u + (unsigned)len) & 255 : 0;\n");
    buf_puts(b, spread ? "if (kind == 0) switch (hash) {\n" : "switch (hash) {\n");
  }
  for (int i = 0; i < n; i++) {
    CextStub *stub = scope_stub(c, cases[i].mi);
    if (indexed && (!i || cases[i].hash != cases[i - 1].hash))
      buf_printf(b, "%scase %u:\n", i ? "break;\n" : "", cases[i].hash);
    if (spread) buf_puts(b, indexed ? "if (!strcmp(key, " : "if (kind == 0 && !strcmp(key, ");
    else buf_printf(b, "if (kind == %d && argc == %d && !strcmp(key, ", stub->kind, stub->argc);
    emit_str_literal(b, stub->key);
    if (spread)
      buf_puts(b, ")) { sp_PolyArray *spread = sp_PolyArray_new(); SP_GC_ROOT(spread);\n"
                  "for (int i = 0; i < argc; i++) sp_PolyArray_push(spread, argv[i]);\nreturn ");
    else buf_puts(b, ")) return ");
    buf_puts(b, mc_method(c, &c->scopes[cases[i].mi]));
    if (spread) buf_puts(b, "(r, sp_box_poly_array(spread), block); }\n");
    else {
      buf_puts(b, "(r");
      for (int j = 0; j < stub->argc; j++) buf_printf(b, ", argv[%d]", j);
      buf_puts(b, ", block);\n");
    }
  }
  if (indexed) buf_puts(b, "break;\ndefault: break; } }\n");
  free(cases);
}
/* Stubs have ordinary call plans and representations; this table only adapts
 * the boxed external ABI to their permanently boxed parameters. */
void emit_cext_dispatch(Compiler *c, Buf *b) {
  if (!c->n_cext_extensions) return;
  /* rb_obj_alloc uses the Class allocation primitive even when the class
     overrides .allocate. The stub above keeps the possible layouts live. */
  int alloc = 0;
  for (int i = 0; i < c->n_cext_stubs; i++)
    if (c->cext_stubs[i].kind == 9) { alloc = 1; break; }
  if (alloc) buf_puts(b, "static sp_RbVal sp_cls_allocate(sp_RbVal);\n");
  buf_puts(b, "static sp_RbVal _sp_cext_dispatch(int kind, const char *key, sp_RbVal r, int argc, const sp_RbVal *argv, sp_Proc *block) {\n");
  if (alloc) buf_puts(b, "if (kind == 9) return sp_cls_allocate(r);\n");
  /* Literal names first; a computed name the literal table does not hold
   * then goes to the send of its arity. */
  emit_literal_stubs(c, b, 0);
  for (int mi = 1; mi < c->nscopes; mi++) {
    CextStub *stub = scope_stub(c, mi);
    if (!stub || stub->kind != 5) continue;
    buf_printf(b, "if (kind == 0 && argc == %d) return %s(r, sp_box_sym(sp_sym_intern(key))", stub->argc, mc_method(c, &c->scopes[mi]));
    for (int j = 0; j < stub->argc; j++) buf_printf(b, ", argv[%d]", j);
    buf_puts(b, ", block);\n");
  }
  /* then the sends with a count no stub has: of a literal name, and of a
   * computed one, sent or applied, through the computed spread stub */
  emit_literal_stubs(c, b, 1);
  for (int mi = 1; mi < c->nscopes; mi++) {
    CextStub *stub = scope_stub(c, mi);
    if (!stub || stub->kind != 7) continue;
    buf_printf(b, "if (kind == 6 && argc == 1) return %s(r, sp_box_sym(sp_sym_intern(key)), argv[0], block);\n", mc_method(c, &c->scopes[mi]));
    buf_puts(b, "if (kind == 0) { sp_PolyArray *spread = sp_PolyArray_new(); SP_GC_ROOT(spread);\n"
                "for (int i = 0; i < argc; i++) sp_PolyArray_push(spread, argv[i]);\nreturn ");
    buf_printf(b, "%s(r, sp_box_sym(sp_sym_intern(key)), sp_box_poly_array(spread), block); }\n", mc_method(c, &c->scopes[mi]));
  }
  emit_missing_cext_send(c, b);
  buf_puts(b, "sp_raise_cls(\"NoMethodError\", \"C extension dispatch has no compiled stub\");\n}\n");
}
