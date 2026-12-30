/* prelude.c -- builtin methods with a block, written in Ruby.

   src/prelude.rb defines them; tools/prelude_gen.rb makes it a C string.
   fx_builtin_call asks fx_prelude_find for a builtin method that takes a
   block when no builtin of Fluxpinel takes it, before it stops. The first
   such call parses the prelude. A method of it is a method of the program
   for the walker, but no class of the program holds it: the program does
   not see it, and a call of a builtin method does not look for it. So the
   other calls keep their speed (a reopened builtin class slows each call
   on its values). */

static const char fx_prelude_src[] =
#include "prelude.inc"
    ;

typedef struct {
  const char *cls;   /* the builtin class of the receiver */
  FxMethod *m;
  int of_class;      /* `def self.name`: the receiver is the class itself */
} FxPreludeMethod;

static struct {
  int parsed;
  FxPreludeMethod *items;
  int n, cap;
} fx_prelude;

static void fx_prelude_add(const char *cls, FxMethod *m, int of_class) {
  if (fx_prelude.n == fx_prelude.cap) {
    fx_prelude.cap = fx_prelude.cap ? fx_prelude.cap * 2 : 32;
    fx_prelude.items = realloc(fx_prelude.items, sizeof *fx_prelude.items * (size_t)fx_prelude.cap);
  }
  fx_prelude.items[fx_prelude.n++] = (FxPreludeMethod){ cls, m, of_class };
}

/* The names of the calls with a receiver in the bodies of the prelude's Enumerable: the methods they may send to
   an Array or a Hash (fx_enum_helpers_builtin). self.each is the object's own. */
static struct { sp_sym *names; int n, cap; } fx_enum_calls;

static bool fx_enum_calls_note(const pm_node_t *node, void *data) {
  (void)data;
  if (!PM_NODE_TYPE_P(node, PM_CALL_NODE)) return true;
  const pm_call_node_t *c = (const pm_call_node_t *)node;
  if (!c->receiver || PM_NODE_TYPE_P(c->receiver, PM_SELF_NODE)) return true;
  sp_sym s = fx_sym(c->name);
  for (int i = 0; i < fx_enum_calls.n; i++)
    if (fx_enum_calls.names[i] == s) return true;
  if (fx_enum_calls.n == fx_enum_calls.cap) {
    fx_enum_calls.cap = fx_enum_calls.cap ? fx_enum_calls.cap * 2 : 32;
    fx_enum_calls.names = realloc(fx_enum_calls.names, sizeof *fx_enum_calls.names * (size_t)fx_enum_calls.cap);
  }
  fx_enum_calls.names[fx_enum_calls.n++] = s;
  return true;
}

/* Each `class C ... end` of the top level, and each def in it. A def with
   a receiver (`def self.name`) is a class method of C. */
static void fx_prelude_parse(void) {
  fx_prelude.parsed = 1;
  size_t len = sizeof fx_prelude_src - 1;
  char *buf = malloc(len + 1);
  memcpy(buf, fx_prelude_src, len + 1);
  FxSource *s;
  const char *err = fx_parse("<internal:fluxpinel>", "<internal:fluxpinel>", buf, len, &s);
  if (err) {
    fprintf(stderr, "fluxpinel: the prelude does not parse: %s\n", err);
    _exit(2);
  }
  const pm_statements_node_t *top = ((const pm_program_node_t *)s->root)->statements;
  for (size_t i = 0; top && i < top->body.size; i++) {
    const pm_node_t *n = top->body.nodes[i];
    if (!PM_NODE_TYPE_P(n, PM_CLASS_NODE)) continue;
    const pm_class_node_t *c = (const pm_class_node_t *)n;
    if (!PM_NODE_TYPE_P(c->constant_path, PM_CONSTANT_READ_NODE) || !c->body ||
        !PM_NODE_TYPE_P(c->body, PM_STATEMENTS_NODE))
      continue;
    const char *cls = sp_sym_to_s(fx_sym(((const pm_constant_read_node_t *)c->constant_path)->name));
    const pm_statements_node_t *body = (const pm_statements_node_t *)c->body;
    for (size_t j = 0; j < body->body.size; j++) {
      if (!PM_NODE_TYPE_P(body->body.nodes[j], PM_DEF_NODE)) continue;
      const pm_def_node_t *d = (const pm_def_node_t *)body->body.nodes[j];
      FxMethod *m = fx_method_new(FX_M_DEF, fx_sym(d->name), d, 0, L.object);
      m->lexical = L.object;
      fx_prelude_add(cls, m, d->receiver != NULL);
      if (!strcmp(cls, "Enumerable")) pm_visit_node(body->body.nodes[j], fx_enum_calls_note, NULL);
    }
  }
}

/* The method name of the prelude for the receiver r, or NULL. Numeric
   serves Integer and Float, and its step an object of a subclass of the
   program too. IO serves each IO of the runtime (a File
   too). */
static const FxMethod *fx_prelude_find(sp_RbVal r, const char *name) {
  if (!fx_prelude.parsed) fx_prelude_parse();
  sp_sym s = sp_sym_intern(name);
  /* a class method (`def self.name`): the receiver is that builtin class */
  if (r.tag == SP_TAG_CLASS) {
    const FxClass *k = fx_class_value(r);
    for (int i = 0; k && i < fx_prelude.n; i++) {
      const FxPreludeMethod *p = &fx_prelude.items[i];
      if (p->of_class && p->m->name == s && !strcmp(p->cls, k->name)) return p->m;
    }
    return NULL;
  }
  /* The prelude indexes an inherited method by its builtin class. */
  const FxClass *base = r.tag == SP_TAG_OBJ && r.v.p ? fx_lookup_class(r) : NULL;
  while (base && base->cls_id >= FX_CLS_BASE) base = base->super;
  const char *cls = base ? base->name : sp_poly_class_name(r);
  int num = fx_is_integer(r) || r.tag == SP_TAG_FLT || (!strcmp(name, "step") && fx_is_numeric_obj(r));
  int io = r.tag == SP_TAG_OBJ && r.cls_id == SP_BUILTIN_IO && r.v.p;
  for (int i = 0; i < fx_prelude.n; i++) {
    const FxPreludeMethod *p = &fx_prelude.items[i];
    if (p->of_class || p->m->name != s) continue;
    if (!strcmp(p->cls, cls) || (num && !strcmp(p->cls, "Numeric")) || (io && !strcmp(p->cls, "IO"))) return p->m;
  }
  return NULL;
}

/* `__fx_gap__ "what"`: the prelude stops at a case that it does not
   write. It is out of line, as fx_prelude_call is. */
static __attribute__((noinline, cold)) void fx_prelude_gap(const char *name, int argc, sp_RbVal *argv) {
  if (argc == 1 && !strcmp(name, "__fx_gap__")) fx_gap(sp_poly_arg_str_chk(argv[0]));
}

/* Whether the prelude has the method name for r, for respond_to?. */
static int fx_prelude_has(sp_RbVal r, const char *name) {
  if (fx_is_stat(r)) return 0;
  return fx_prelude_find(r, name) != NULL;
}

/* Whether the Array and Hash methods that the bodies of the prelude's
   Enumerable call are the builtin ones. A program that gives its own, or an
   alias of another builtin in its place, takes the walk in C. */
static int fx_enum_helpers_builtin(void) {
  if (!fx_prelude.parsed) fx_prelude_parse();
  const FxClass *ks[2] = { fx_builtin("Array"), fx_builtin("Hash") };
  for (int i = 0; i < fx_enum_calls.n; i++) {
    sp_sym s = fx_enum_calls.names[i];
    for (int j = 0; j < 2; j++) {
      const FxMethod *m = fx_find_method(ks[j], s);
      if (m && (m->kind != FX_M_BUILTIN || (m->builtin != FX_NO_SYM && m->builtin != s))) return 0;
    }
  }
  return 1;
}

/* Calls the Enumerable method name of the prelude on r, an object with its
   own each. */
static int fx_prelude_enum_call(sp_RbVal r, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                                sp_RbVal *out) {
  if (!fx_prelude.parsed) fx_prelude_parse();
  sp_sym s = sp_sym_intern(name);
  for (int i = 0; i < fx_prelude.n; i++) {
    const FxPreludeMethod *p = &fx_prelude.items[i];
    if (p->m->name != s || strcmp(p->cls, "Enumerable")) continue;
    *out = fx_invoke_b(p->m, r, argc, argv, blk);
    return 1;
  }
  return 0;
}

/* Calls the method name of the prelude on r, when there is one. It is out
   of line: the inlining of fx_builtin_call stays as it was. */
static __attribute__((noinline, cold)) int fx_prelude_call(sp_RbVal r, const char *name, int argc,
                                                            sp_RbVal *argv, const FxBlock *blk, sp_RbVal *out) {
  const FxMethod *m = fx_prelude_find(r, name);
  if (!m) return 0;
  *out = fx_invoke_b(m, r, argc, argv, blk);
  return 1;
}
