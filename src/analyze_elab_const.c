/* analyze_elab_const.c -- Constant keys and entity resolution from the
   load record (#10787). */
#include "analyze_elab_internal.h"

/* ---- Constant keys from the record (#10787) ----------------------------
   Each constant entity, a history keyed (owner, leaf) with a known owner,
   takes one key: the leaf, or, for a nested entity whose leaf another
   entity writes under another owner path (or a builtin class's leaf),
   the owner's Ruby path joined by `__`, then `__` and the leaf. The rule
   is asked of the record's entities, not of the lexical writes. */
typedef struct { int h, cls_ent; const char *name; char *path, *key; int sole; } LrKeyEnt;

/* The Ruby path of a constant owner (lr_const_owner's numbering), its
   segments joined by `__`; "" for main */
static void lr_owner_path(Compiler *c, int owner, char *buf, size_t n) {
  buf[0] = 0;
  int cls = owner > 0 ? owner - 2 : -owner - 2;
  if (cls < 0 || cls >= c->nclasses) return;
  /* the classes around it, out to the top level (a reopened Object's
     constants are top-level ones); a builtin's reopening gives no segment
     (`class Regexp::Syntax::V1_9_1`: Syntax__V1_9_1) */
  int chain[32], d = 0, obj = comp_core_class(c, CORE_OBJECT);
  const char *rn = NULL;   /* a class that carries its Ruby path (an aliased or rebased header): the path above it */
  const char *rcn = NULL;  /* ...and that class's C name */
  for (int k = cls; k >= 0 && k != obj && d < 32; k = c->classes[k].enclosing_class) {
    if (c->classes[k].ruby_name_cache) { rn = c->classes[k].ruby_name_cache; rcn = c->classes[k].name; break; }
    chain[d++] = k;
  }
  size_t o = 0;
  int head = 1;
  for (const char *p = rn; p && *p; head = 0) {
    const char *q = strstr(p, "::");
    size_t l = q ? (size_t)(q - p) : strlen(p);
    char seg[128]; snprintf(seg, sizeof seg, "%.*s", (int)l, p);
    p += l; if (q) p += 2;
    /* (a class the builtin's name qualifies, String__Report beside
       Hash::Report, keeps it: the two classes' constants are apart) */
    int qual = rcn && strncmp(rcn, seg, l) == 0 && rcn[l] == '_' && rcn[l + 1] == '_';
    if (head && !qual && (q || d) && (builtin_class_id(seg) != 0 || is_builtin_class_name(seg) || is_builtin_module_name(seg))) continue;
    if (o + l + 3 >= n) break;
    if (o) { buf[o++] = '_'; buf[o++] = '_'; }
    memcpy(buf + o, seg, l); o += l;
  }
  for (int i = d - 1; i >= 0; i--, head = 0) {
    const char *nm = c->classes[chain[i]].name, *leaf = nm;
    if (!nm) continue;
    for (const char *q = strstr(nm, "__"); q; q = strstr(q + 2, "__")) leaf = q + 2;
    if (head && i > 0 && leaf == nm && (builtin_class_id(nm) != 0 || is_builtin_class_name(nm) || is_builtin_module_name(nm))) continue;
    size_t l = strlen(leaf);
    if (o + l + 3 >= n) break;
    if (o) { buf[o++] = '_'; buf[o++] = '_'; }
    memcpy(buf + o, leaf, l); o += l;
  }
  buf[o] = 0;
}

static int lr_write_is_class(Compiler *c, int node) {
  NodeKind k = nt_kind(c->nt, node);
  return nt_is_class_or_mod_kind(k) || class_def_builder(c->nt, node) >= 0 || class_def_record(c->nt, node) >= 0;
}

/* The node whose name a write's key goes on: a path write's target */
static int lr_key_node(const NodeTable *nt, int node) {
  switch (nt_kind(nt, node)) {
    case NK_ConstantPathWriteNode: case NK_ConstantPathOrWriteNode: case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode: return nt_ref(nt, node, "target");
    case NK_ConstantWriteNode: case NK_ConstantOrWriteNode: case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode: case NK_ConstantTargetNode: case NK_ConstantPathTargetNode: return node;
    default: return -1;
  }
}

static int lr_key_ent_cmp(const void *a, const void *b) {
  const LrKeyEnt *x = a, *y = b;
  int o = strcmp(x->name, y->name);
  return o ? o : strcmp(x->path, y->path);
}

/* Is history h a path write's onto a Struct or Data holder (`Rim::LIMIT =
   v`) that a subclass of the holder writes too (an entity of the same leaf
   whose owner descends from it)? */
static int lr_holder_path_write(Compiler *c, const LrHist *h) {
  const NodeTable *nt = c->nt;
  const LoadRecord *r = c->lrec;
  int cls = h->b - 2, path = 0;
  if (cls < 0 || cls >= c->nclasses || c->classes[cls].def_node < 0 || class_def_record(nt, c->classes[cls].def_node) < 0) return 0;
  for (int v = 0; v < h->n && !path; v++) {
    NodeKind k = h->v[v].node >= 0 ? nt_kind(nt, h->v[v].node) : NK_NilNode;
    path = k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
           k == NK_ConstantPathOperatorWriteNode;
  }
  for (int i = 0; path && i < r->nhist; i++) {
    const LrHist *o = &r->hist[i];
    if (o == h || o->a != LR_KEY_CONST || o->b < 2 || !sp_streq(o->name, h->name)) continue;
    for (int k = lr_super(c, o->b - 2), d = 0; k >= 0 && d < 64; k = lr_super(c, k), d++) if (k == cls) return 1;
  }
  return 0;
}

/* The class of the program's whose Ruby name is the path p spells (a path
   through a builtin the program does not reopen, `Regexp::Syntax::Token`,
   which the record cannot step through), LR_UNKNOWN_CLASS for none */
/* ...where a relative path names a class under one of read's lexical scopes
   (`Constants::Open` in `module SQLite3`'s class Database), innermost first */
int lr_class_by_written_path_at(Compiler *c, ElabNames *nx, int p, int read) {
  const NodeTable *nt = c->nt;
  char path[512] = "", seg[QC_MAXDEPTH + 2][128];
  int n = 0;
  for (int q = p; q >= 0 && n < QC_MAXDEPTH + 2; q = nt_kind(nt, q) == NK_ConstantPathNode ? nt_ref(nt, q, "parent") : -1) {
    NodeKind k = nt_kind(nt, q);
    if (!nt_is_const_ref_kind(k)) return LR_UNKNOWN_CLASS;
    const char *w = lr_written_name(nt, q);
    if (!w) return LR_UNKNOWN_CLASS;
    snprintf(seg[n++], sizeof seg[0], "%s", w);
  }
  for (int i = n - 1; i >= 0; i--) {
    if (path[0]) strncat(path, "::", sizeof path - strlen(path) - 1);
    strncat(path, seg[i], sizeof path - strlen(path) - 1);
  }
  LoadRecord *r = c->lrec;
  int e = read >= 0 && read < r->n ? r->at[read] : -1;
  for (int g = e >= 0 ? r->st[e].frame : -1; g >= 0 && n > 1; g = r->st[g].frame) {
    NodeKind gk = nt_kind(nt, r->st[g].node);
    if (!nt_is_class_or_mod_kind(gk)) continue;
    int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
    const char *cn = ci >= 0 ? class_ruby_name(c, ci) : NULL;
    if (!cn) continue;
    char full[640]; snprintf(full, sizeof full, "%s::%s", cn, path);
    int k = lr_find_class(c, nx, 0, full, NULL);
    if (k >= 0) return k;
  }
  int nleaf = 0, leaf = LR_UNKNOWN_CLASS;
  if (path[0]) {
    int k = lr_find_class(c, nx, 0, path, NULL);
    if (k >= 0) return k;
    if (n == 1) leaf = lr_find_class(c, nx, 1, path, &nleaf);
  }
  /* a bare name (`UnicodeProperty`, found through an ancestor's module the
     record cannot place either): the one class of the program by that leaf */
  return nleaf == 1 ? leaf : LR_UNKNOWN_CLASS;
}

/* The entity a constant read names when the record cannot say whether it
   is bound yet (a write that may not have run, one in another region): the
   lookup's order, lexical scopes innermost first, then the innermost
   class's ancestors and Object's, the first history of the name with any
   write, sure or not. A scoped read (`A::X`) looks in A and its
   superclasses. NULL where none is. */
/* The history of `name` a module class cls mixes in holds, the latest
   mixin first as CRuby's lookup meets them; *cmod the module (a class
   index) when the mixin is a conditional one (`include M if flag`), which
   the run may not have made, else -1. NULL where none holds it. */
static const LrHist *lr_const_cand_mixins(Compiler *c, int cls, const char *name, int *cmod) {
  LoadRecord *r = c->lrec;
  LrClass *k = cls >= LR_MAIN ? lr_class(r, cls) : NULL;
  for (int i = k ? k->nmix - 1 : -1; i >= 0; i--) {
    LrMixin *m = &k->mix[i];
    if (m->kind != LR_INCLUDE && m->kind != LR_PREPEND) continue;
    int mm = lr_mixin_class(c, m);
    if (mm < 0 || mm == cls) continue;
    /* (a second include of a module an earlier one of the class mixed in for sure changes nothing: the module
       keeps its place, behind the mixins between them. A prepend of a module an include mixed in moves it) */
    int again = 0;
    for (int j = 0; j < i && !again; j++)
      again = k->mix[j].kind == m->kind && !k->mix[j].cond && !k->mix[j].may && lr_mixin_class(c, &k->mix[j]) == mm;
    if (again) continue;
    const LrHist *h = lr_hist(r, LR_KEY_CONST, lr_const_owner(mm), name, 0);
    if (h && h->n) { *cmod = m->cond ? mm : -1; return h; }
  }
  return NULL;
}

static const LrHist *lr_const_cand(Compiler *c, ElabNames *nx, int node, const char *name, int *cmod, int *ccls,
                                   const LrHist **alt) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  const LrHist *h;
  *cmod = *ccls = -1;
  *alt = NULL;
  if (!name) return NULL;
  if (nt_kind(nt, node) == NK_ConstantPathNode && !lr_root_read(nt, node)) {
    int par = nt_ref(nt, node, "parent"), pc = par >= 0 ? lr_class_ref_at(c, par, NULL) : LR_MAIN;
    if (pc < LR_MAIN && par >= 0) pc = lr_class_by_written_path_at(c, nx, par, node);
    for (int d = 0; pc >= LR_MAIN && d < 64; pc = pc == LR_MAIN ? LR_UNKNOWN_CLASS : lr_super(c, pc), d++)
      if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(pc), name, 0)) && h->n) return h;
    return NULL;
  }
  int e = node >= 0 && node < r->n ? r->at[node] : -1, first = LR_MAIN;
  if (e < 0) return NULL;
  if (!lr_root_read(nt, node)) {
    int hc = (int)nt_int(nt, node, "hook_cref", 0) - 1, switched = 0;
    for (int g = lr_cref_step(c, r->st[e].frame, hc, &switched); g >= 0;
         g = lr_cref_step(c, r->st[g].frame, hc, &switched)) {
      NodeKind k = nt_kind(nt, r->st[g].node);
      if (k == NK_SingletonClassNode) {
        int owner = lr_singleton_owner(c, g);
        if (owner && (h = lr_hist(r, LR_KEY_CONST, owner, name, 0)) && h->n) return h;
        continue;
      }
      if (!nt_is_class_or_mod_kind(k)) continue;
      int ci = elab_header_class(c, r->st[g].node, NULL, NULL);
      if (ci < 0) return NULL;
      if (first == LR_MAIN) first = ci;
      if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(ci), name, 0)) && h->n) return h;
    }
  }
  /* (the innermost class's ancestors: its mixins, then each superclass and
     its mixins, then Object's. A conditional mixin's (`include M if flag`)
     is the read's only where nothing after it in the lookup has the name:
     the read then asks at run time whether the class holds the module,
     *cmod; with a later one, that one is read, as before) */
  /* (a later one, where the conditional mixin's is the read's: *alt, read
     where the class does not hold the module) */
  const LrHist *ch = NULL;
  int cm = -1, m;
  if (first != LR_MAIN && (h = lr_const_cand_mixins(c, first, name, &m))) {
    if (m < 0) return h;
    ch = h; cm = m;
  }
  const LrHist *later = NULL;
  for (int cls = first == LR_MAIN ? LR_UNKNOWN_CLASS : lr_super(c, first), d = 0; cls >= 0 && d < 64 && !later; cls = lr_super(c, cls), d++) {
    if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(cls), name, 0)) && h->n) later = h;
    else if ((h = lr_const_cand_mixins(c, cls, name, &m))) {
      if (m < 0 || ch) later = h;
      else { ch = h; cm = m; }
    }
  }
  const LrHist *mh = NULL;
  if (!later) {
    if ((h = lr_hist(r, LR_KEY_CONST, lr_const_owner(LR_MAIN), name, 0)) && h->n) later = h;
    else if (!lr_object_has_from_start(name)) {
      /* (Object's mixins: a top-level include is recorded on Object's class) */
      int oc = comp_core_class(c, CORE_OBJECT);
      mh = lr_const_cand_mixins(c, LR_MAIN, name, &m);
      if (!mh && oc >= 0 && oc != first) mh = lr_const_cand_mixins(c, oc, name, &m);
      if (mh && (m < 0 || ch)) later = mh;
    }
  }
  if (later) {
    if (!ch || first == LR_MAIN) return later;
    if (first != LR_MAIN) { *cmod = cm; *ccls = first; *alt = later; }
    return ch;
  }
  if (!ch && mh) { ch = mh; cm = m; }
  if (ch && first != LR_MAIN) { *cmod = cm; *ccls = first; }
  return ch;
}

/* The record's constant entities, sorted by leaf and then owner path, each
   value entity with its key (a class's entity has none) */
static LrKeyEnt *lr_key_entities(Compiler *c, int *pne) {
  LoadRecord *r = c->lrec;
  LrKeyEnt *es = sp_xcalloc((size_t)r->nhist + 1, sizeof *es);
  int ne = 0;
  char buf[512];
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a != LR_KEY_CONST || h->b == 0) continue;
    int cls_ent = 0;
    for (int v = 0; v < h->n; v++) if (h->v[v].node >= 0 && lr_write_is_class(c, h->v[v].node)) cls_ent = 1;
    lr_owner_path(c, h->b, buf, sizeof buf);
    es[ne++] = (LrKeyEnt){ i, cls_ent, h->name, sp_xstrdup(buf), NULL, 0 };
  }
  qsort(es, (size_t)ne, sizeof *es, lr_key_ent_cmp);
  for (int i = 0, g0 = 0, g1 = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    /* the entities of the leaf, [g0, g1): es is sorted by leaf, then path */
    if (i == g1) {
      g0 = i;
      for (g1 = i + 1; g1 < ne && sp_streq(r->hist[es[g1].h].name, h->name); g1++) ;
    }
    int nested = es[i].path[0] != 0;
    if (es[i].cls_ent) {
      /* a value written over a class the owner declares, where the write
         cannot run (lr_over_write_runs), takes a slot of its own beside a
         namesake */
      if (nested && !lr_over_write_runs(c, h) &&
          !(sp_streq(es[g0].path, es[i].path) && sp_streq(es[g1 - 1].path, es[i].path))) {
        size_t len = (size_t)snprintf(NULL, 0, "__over_%d__%s", es[i].h, h->name) + 1;
        es[i].key = sp_xmalloc(len);
        snprintf(es[i].key, len, "__over_%d__%s", es[i].h, h->name);
      }
      continue;
    }
    int collide = 0, sgc = 0;
    collide = !sp_streq(es[g0].path, es[i].path) || !sp_streq(es[g1 - 1].path, es[i].path);
    /* a singleton's constant beside its class's own of the leaf */
    for (int j = g0; h->b < 0 && j < g1 && !sgc; j++) sgc = j != i && r->hist[es[j].h].b == -h->b;
    /* (a nested constant of a builtin's name, or of one the runtime defines, `ARGV`: a read outside means that one) */
    if (!collide && nested && (builtin_class_id(h->name) != 0 || is_runtime_const_name(h->name))) collide = 1;
    /* a Struct or Data holder's constant a subclass also writes keeps its
       leaf: `self::NAME` in the holder's block stays a read through the
       class value (desugar_holder_block_self_const), which finds it so */
    if (collide && nested && h->b > 0 && lr_holder_path_write(c, h)) collide = 0;
    /* The key identifies a slot. Truncating a long leaf can make
       different constants share storage, even under the same owner. */
    if (sgc || (collide && nested)) {
      const char *sep = sgc ? "__singleton__" : "__";
      size_t len = strlen(es[i].path) + strlen(sep) + strlen(h->name) + 1;
      es[i].key = sp_xmalloc(len);
      snprintf(es[i].key, len, "%s%s%s", es[i].path, sep, h->name);
    }
    /* A loaded library class such as Addrinfo owns its top-level
       name even without a runtime class id. Give its nested namesake
       a private slot. Local__Addrinfo can itself be a Ruby constant
       or the qualified key of a different entity. */
    else if (nested && g1 == g0 + 1 && is_loaded_stdlib_class(h->name)) {
      es[i].sole = 1;
      size_t len = (size_t)snprintf(NULL, 0, "__const_%d__%s", es[i].h, h->name) + 1;
      es[i].key = sp_xmalloc(len);
      snprintf(es[i].key, len, "__const_%d__%s", es[i].h, h->name);
    }
    else es[i].key = sp_xstrdup(h->name);
  }
  *pne = ne;
  return es;
}
/* By node, the key of the value constant a write of the record writes
   (the key elab_const_keys gives it), NULL elsewhere: an array of
   nt->count entries the caller frees with its strings */
char **elab_const_key_map(Compiler *c) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  char **m = sp_xcalloc((size_t)nt->count + 1, sizeof *m);
  if (!r || !r->recorded) return m;
  int ne = 0;
  LrKeyEnt *es = lr_key_entities(c, &ne);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    for (int v = 0; es[i].key && v < h->n; v++) {
      int n = h->v[v].node, kn = n >= 0 ? lr_key_node(nt, n) : -1;
      if (es[i].cls_ent && (n < 0 || lr_write_is_class(c, n))) continue;
      if (n >= 0 && n < nt->count && !m[n]) m[n] = sp_xstrdup(es[i].key);
      if (kn >= 0 && kn < nt->count && !m[kn]) m[kn] = sp_xstrdup(es[i].key);
    }
  }
  for (int i = 0; i < ne; i++) { free(es[i].path); free(es[i].key); }
  free(es);
  return m;
}
int elab_cmx_bi_marks;   /* (analyze.h) */
/* Is node in a body of `class Object` the program writes, at any depth: the lexical lookup reaches Object's constants there */
static int lr_in_object_body(Compiler *c, int node) {
  LoadRecord *r = c->lrec;
  LoadPoint p = elab_point_from(c, node);
  int hc = (int)nt_int(c->nt, node, "hook_cref", 0) - 1, switched = 0;
  for (int g = p.region < 0 ? -1 : lr_cref_step(c, r->st[p.seq].frame, hc, &switched); g >= 0; g = lr_cref_step(c, r->st[g].frame, hc, &switched))
    if (nt_kind(c->nt, r->st[g].node) == NK_ClassNode && lr_object_table(c, elab_header_class(c, r->st[g].node, NULL, NULL))) return 1;
  return 0;
}
/* Is bare read id, of the value constant KEY whose write may not have run (`IO = Flags if flag` in a module), the
   builtin of the name where it has not: no other constant of the program's comes later in the lookup */
static int lr_const_may_be_builtin(Compiler *c, int id, const char *key) {
  const char *nm = nt_str(c->nt, id, "name");
  if (!nm || strstr(nm, "::") || !(is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_builtin_exception_name(nm))) return 0;
  /* (a class under BasicObject has no Object on its chain to find the builtin in) */
  const Scope *es = comp_scope_of(c, id);
  int cls = es && es->class_id >= 0 ? es->class_id : c->node_cbody && id < c->node_cap ? c->node_cbody[id] : -1;
  if (cls >= 0 && !lr_object_chain(c, cls) && !lr_in_object_body(c, id)) return 0;
  int n = 0;
  ElabConstFallback *f = elab_const_fallbacks(c, id, key, &n);
  free(f);
  return n == 1;
}
void elab_const_keys(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  const NodeTable *nt = c->nt;
  ElabNames nx = {0};   /* (the classes by name, for the reads the record cannot bind: lr_const_cand) */
  int ne = 0;
  LrKeyEnt *es = lr_key_entities(c, &ne);
  /* Populate colliding value-constant leaf set directly from entities (no "__" splitting). */
  anh_free_owned(&r->ccollide);
  ani_free(&r->csole);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    if (!es[i].cls_ent && es[i].key && !sp_streq(es[i].key, h->name) && !anh_has(&r->ccollide, h->name)) {
      const char *leaf = sp_xstrdup(h->name);
      anh_add(&r->ccollide, leaf);
      /* lr_key_entities already ordered these by leaf. */
      if (es[i].sole) ani_add(&r->csole, leaf, i);
    }
  }
  /* the reads: the write each resolves to, by the record, and that write's ConstId */
  int *ent = sp_xcalloc((size_t)nt->count + 1, sizeof *ent);
  int *hist_to_ent = sp_xcalloc((size_t)r->nhist + 1, sizeof *hist_to_ent);
  for (int i = 0; i < ne; i++) {
    const LrHist *h = &r->hist[es[i].h];
    if (!hist_to_ent[es[i].h]) hist_to_ent[es[i].h] = i + 1;
    for (int v = 0; v < h->n; v++) if (h->v[v].node >= 0 && h->v[v].node < nt->count) ent[h->v[v].node] = i + 1;
  }
  unsigned char *skip = sp_xcalloc((size_t)nt->count + 1, 1);
  int *rent = sp_xcalloc((size_t)nt->count + 1, sizeof *rent);   /* by read: the entity + 1 it names */
  unsigned char *may = sp_xcalloc((size_t)nt->count + 1, 1);     /* a bare read of an entity whose write may not have run */
  int *ra = NULL, nra = 0, cra = 0;   /* root-anchored ::X reads of colliding leaves to normalize */
  if (!ent || !skip || !rent) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  NT_FOREACH_KIND(nt, NK_ConstantPathNode, id) {
    int pa = nt_ref(nt, id, "parent");
    if (pa >= 0) skip[pa] = 1;
  }
  static const NodeKind cmk[] = { NK_ClassNode, NK_ModuleNode };
  for (int ki = 0; ki < 2; ki++)
    NT_FOREACH_KIND(nt, cmk[ki], id) {
      int cp = nt_ref(nt, id, "constant_path");
      if (cp >= 0) skip[cp] = 1;
    }
  static const NodeKind pwk[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                  NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode };
  for (int ki = 0; ki < 4; ki++)
    NT_FOREACH_KIND(nt, pwk[ki], id) {
      int kn = nt_ref(nt, id, "target");
      if (kn >= 0 && kn != id) skip[kn] = 1;
    }
  /* the leaves value constants are written under, once: a path's parent asks
     about cmx_bi (below) only where its name is one, and a builtin's */
  ANameHash vleaf; memset(&vleaf, 0, sizeof vleaf);
  for (int i = 0; i < ne; i++)
    if (!es[i].cls_ent && es[i].key && es[i].name && !anh_has(&vleaf, es[i].name)) anh_add(&vleaf, es[i].name);
  static const NodeKind crk[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int ki = 0; ki < 2; ki++) {
    NodeKind k = crk[ki];
    NT_FOREACH_KIND(nt, k, id) {
      /* (a path's parent is read as the class it names; only cmx_bi below is asked of it) */
      int ppar = 0;
      if (skip[id] && k == NK_ConstantReadNode && !lr_root_read(nt, id)) {
        const char *pn = nt_str(nt, id, "name");
        ppar = pn && anh_has(&vleaf, pn) &&
               (is_builtin_class_name(pn) || is_builtin_module_name(pn) || is_builtin_exception_name(pn));
      }
      if (skip[id] && !ppar) continue;
      const char *nm = lr_written_name(nt, id);
      if (k == NK_ConstantPathNode && nt_ref(nt, id, "parent") < 0 && nm && anh_has(&r->ccollide, nm)) {
        SP_VEC_ENSURE(ra, cra, nra + 1, 16);
        ra[nra++] = id;
      }
      if (id >= r->n || r->at[id] < 0) continue;   /* (no point: the name as written) */
      if (k == NK_ConstantPathNode && (io_const_path_kept(c, id) || const_path_on_builtin_own(c, id))) continue;
      if (ppar) {
        const LrDef *pd = NULL;
        if (lr_const_at(c, id, nm, elab_point_of(c, id), &pd, LR_KEY_CONST) == ELAB_YES && pd) continue;
        int cmod = -1, ccls = -1;
        const LrHist *alt = NULL;
        const LrHist *ch = lr_const_cand(c, &nx, id, nm, &cmod, &ccls, &alt);
        int hi = ch ? hist_to_ent[(int)(ch - r->hist)] - 1 : -1;
        if (hi >= 0 && !es[hi].cls_ent && es[hi].key && cmod < 0) { rent[id] = hi + 1; may[id] = 1; }
        if (hi >= 0 && !es[hi].cls_ent && es[hi].key && cmod >= 0 && ccls >= 0 && !alt && nm && !strstr(nm, "::") &&
            (is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_builtin_exception_name(nm))) {
          nt_node_set_int((NodeTable *)nt, id, "cmx_mod", cmod + 1);
          nt_node_set_int((NodeTable *)nt, id, "cmx_cls", ccls + 1);
          { nt_pass_flag_set((NodeTable *)nt, id, NT_PF_CMX_BI); elab_cmx_bi_marks++; }
          rent[id] = hi + 1;
        }
        continue;
      }
      const LrDef *d = NULL;
      int o;
      if (k == NK_ConstantReadNode && !lr_root_read(nt, id)) o = lr_const_at(c, id, nm, elab_point_of(c, id), &d, LR_KEY_CONST);
      else {
        int par = k == NK_ConstantPathNode ? nt_ref(nt, id, "parent") : -1, pc = LR_MAIN;
        LoadPoint p = elab_point_of(c, id);
        if (par >= 0) pc = lr_class_ref_at(c, par, NULL);
        /* (a parent whose every write is a header of one class, which may not have run: the read past it raises
           NameError where none ran, and is that class's where one did) */
        if (pc == LR_UNKNOWN_CLASS && par >= 0) {
          int one = lr_may_header_ref(c, par);
          if (one >= 0) pc = one;
        }
        o = pc < LR_MAIN ? ELAB_UNKNOWN : lr_const_in(c, pc, nm, p, p.region < 0, pc == LR_MAIN, &d, 0, LR_KEY_CONST);
      }
      if (o != ELAB_YES || !d) {
        /* a read the record cannot bind yet names the entity the lookup
           meets first (lr_const_cand) */
        int cmod = -1, ccls = -1;
        const LrHist *alt = NULL;
        const LrHist *ch = lr_const_cand(c, &nx, id, nm, &cmod, &ccls, &alt);
        int hi = ch ? hist_to_ent[(int)(ch - r->hist)] - 1 : -1;
        int ai = alt ? hist_to_ent[(int)(alt - r->hist)] - 1 : -1;
        if (hi >= 0 && !es[hi].cls_ent && es[hi].key) {
          rent[id] = hi + 1;
          may[id] = cmod < 0 && k == NK_ConstantReadNode && !lr_root_read(nt, id);
          /* (a module a conditional include or prepend brings: the read
             asks at run time whether the class holds it, emit_const_slot_read;
             where it does not, the constant later in the lookup, cmx_alt) */
          if (cmod >= 0 && k == NK_ConstantReadNode) {
            nt_node_set_int((NodeTable *)nt, id, "cmx_mod", cmod + 1);
            nt_node_set_int((NodeTable *)nt, id, "cmx_cls", ccls >= 0 ? ccls + 1 : 0);
            if (ai >= 0 && !es[ai].cls_ent && es[ai].key) nt_node_set_int((NodeTable *)nt, id, "cmx_alt", ai + 1);
            /* (nothing later in the lookup of the program's: a builtin class or module of the name, Errno, is the
               read where the class does not hold the module, cmx_bi) */
            else if (!alt && nm && !strstr(nm, "::") &&
                     (is_builtin_class_name(nm) || is_builtin_module_name(nm) || is_builtin_exception_name(nm)))
              { nt_pass_flag_set((NodeTable *)nt, id, NT_PF_CMX_BI); elab_cmx_bi_marks++; }
          }
        }
        continue;
      }
      int ei = d->node >= 0 && d->node < nt->count ? ent[d->node] - 1 : -1;
      if (ei < 0 || es[ei].cls_ent || !es[ei].key) continue;
      rent[id] = ei + 1;
    }
  }
  free(hist_to_ent);
  /* the entities and the dense node_const map, kept for the slots and the
     readers that ask by node (elab_const_node_id / elab_const_node_key) */
  for (int i = 0; i < r->nckey; i++) free(r->ckey[i]);
  free(r->ckey); free(r->cdiffers); free(r->cent); free(r->cwown);
  r->ckey = sp_xcalloc((size_t)ne + 1, sizeof *r->ckey);
  r->cdiffers = sp_xcalloc((size_t)ne + 1, 1);
  r->cent = sp_xcalloc((size_t)nt->count + 1, sizeof *r->cent);
  r->cwown = sp_xcalloc((size_t)nt->count + 1, sizeof *r->cwown);
  r->nckey = ne; r->ncent = nt->count; r->ckey_gen++;
  for (int i = 0; i < ne; i++) {
    if (es[i].key) {
      r->ckey[i] = sp_xstrdup(es[i].key);
      r->cdiffers[i] = !sp_streq(es[i].key, r->hist[es[i].h].name);
    }
  }
  /* Normalize root-anchored `::X` of colliding value-constant leaves to bare
     root-anchored ConstantReadNode so builtin/top-level dispatch sees them. */
  for (int i = 0; i < nra; i++) {
    nt_node_set_type((NodeTable *)nt, ra[i], "ConstantReadNode");
    nt_node_set_int((NodeTable *)nt, ra[i], "root_anchored", 1);
  }
  free(ra);
  /* Populate cwown, cent, and dense NodeTable.const_id[] in one pass. */
  nt_const_id_clear((NodeTable *)nt);
  for (int id = 0; id < nt->count; id++) {
    int we = ent[id], kn = -1;
    if (we) {
      int own = r->hist[es[we - 1].h].b;
      kn = lr_key_node(nt, id);
      r->cwown[id] = own;
      if (kn >= 0 && kn < nt->count) r->cwown[kn] = own;
    }
    int ei = we ? we - 1 : rent[id] - 1;
    if (ei < 0 || !r->ckey[ei] || (es[ei].cls_ent && lr_write_is_class(c, id))) continue;
    r->cent[id] = ei + 1;
    nt_const_id_set((NodeTable *)nt, id, ei);
    /* (and the node that carries a write's name: a path write's target) */
    if (kn >= 0 && kn < nt->count && kn != id && !r->cent[kn]) {
      r->cent[kn] = ei + 1;
      nt_const_id_set((NodeTable *)nt, kn, ei);
    }
  }
  for (int id = 0; id < nt->count; id++) {
    if (may[id] && lr_const_may_be_builtin(c, id, r->ckey[rent[id] - 1])) {
      nt_pass_flag_set((NodeTable *)nt, id, NT_PF_CMX_BI);
      elab_cmx_bi_marks++;
    }
    /* (a parent read as the class it names takes no entity) */
    else if (may[id] && skip[id]) { r->cent[id] = 0; nt_const_id_set((NodeTable *)nt, id, -1); }
  }
  free(rent); free(may);
  r->slot_builds = -1;
  nt_version_bump_unnoted((NodeTable *)nt);
  free(ent); free(skip); anh_free(&vleaf);
  elab_names_end(&nx);
  for (int i = 0; i < ne; i++) { free(es[i].path); free(es[i].key); }
  free(es);
}

/* Is k the key of a value written over a class (lr_key_entities)? A read of
   the name is the class's, so the lookups of value constants pass it by. */
static int lr_over_class_key(const char *k) { return !strncmp(k, "__over_", 7); }

/* Does a descendant of class cls write leaf `name` as its own value
   constant? A read of `self::NAME` from cls's class method then goes by
   the run-time class (const_get_recv_class_for, the switch of
   codegen_expr.c). A class entity it writes (`class NAME`) is not one. */
int elab_const_descendant_writes(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !name || cls < 0) return 0;
  for (int k = 0; k < c->nclasses; k++) {
    if (k == cls) continue;
    int anc = 0;
    for (int x = c->classes[k].parent, d = 0; x >= 0 && d < 64 && !anc; x = c->classes[x].parent, d++) anc = x == cls;
    const LrHist *h = anc ? lr_hist(r, LR_KEY_CONST, lr_const_owner(k), name, 0) : NULL;
    /* (a value's write: one elab_const_keys keyed as a value entity) */
    for (int j = 0; h && j < h->n; j++) {
      int n = h->v[j].node, ei = n >= 0 && n < r->ncent ? r->cent[n] - 1 : -1;
      if (ei >= 0 && ei < r->nckey && r->ckey[ei] && !lr_over_class_key(r->ckey[ei])) return 1;
    }
  }
  return 0;
}
static const char *lr_const_value_key(const LoadRecord *r, const LrHist *h) {
  for (int j = 0; h && j < h->n; j++) {
    int n = h->v[j].node;
    int ei = n >= 0 && n < r->ncent ? r->cent[n] - 1 : -1;
    if (ei >= 0 && ei < r->nckey && r->ckey[ei] && !lr_over_class_key(r->ckey[ei])) return r->ckey[ei];
  }
  return NULL;
}
/* The key of the value constant class cls (LR_MAIN for Object's own) holds
   under leaf `name`: the entity of the record's constant history of (cls,
   name), through the key elab_const_keys gave its writes; NULL for none
   (no write of it, or an entity it keyed as a class) */
const char *elab_const_owned_key(Compiler *c, int cls, const char *name) {
  LoadRecord *r = c->lrec;
  if (!r || !r->ckey || !name) return NULL;
  /* (the program's Object, reopened, writes main's constants) */
  if (cls >= 0 && cls == comp_core_class(c, CORE_OBJECT)) cls = LR_MAIN;
  const LrHist *h = lr_hist(r, LR_KEY_CONST, lr_const_owner(cls), name, 0);
  return lr_const_value_key(r, h);
}

typedef struct {
  Compiler *c;
  const char *name, *current;
  ElabConstFallback *entries;
  LrMixinPath *path;
  int n, cap, below_object;
} LrConstFallbacks;

/* A class entity has no value slot. Stop there, and never pass it
   to reach an unrelated value farther down the chain. */
static int lr_const_fallback_owner(void *ud, int owner, int sg) {
  LrConstFallbacks *f = ud;
  Compiler *c = f->c;
  (void)sg;
  if (f->below_object && lr_object_table(c, owner)) return LR_W_STOP;
  LoadRecord *r = c->lrec;
  const LrHist *h = lr_hist(r, LR_KEY_CONST, lr_const_owner(lr_object_as_main(c, owner)), f->name, 0);
  if (!h || !h->n) return 0;
  const char *key = lr_const_value_key(r, h);
  if (!key) return LR_W_STOP;
  if (!f->n && !sp_streq(key, f->current)) return 0;
  /* Only the load record knows the edges into a nested module. Keep
     the outer site so the runtime tests the whole path, including any
     other live route to the same module. */
  int site = -1, guarded = 0;
  for (const LrMixinPath *p = f->path; p; p = p->outer) {
    site = p->owner;
    if (elab_mixin_anc_late(c, site, p->edge)) guarded = 1;
  }
  /* The same owner can be both lexical and inherited. */
  for (int i = 0; i < f->n; i++) if (f->entries[i].key == key) return 0;
  f->entries = lr_grow(f->entries, &f->cap, f->n, sizeof *f->entries);
  f->entries[f->n++] = (ElabConstFallback){ key, guarded ? site : -1, owner };
  return 0;
}
static int lr_const_fallback_mixin(void *ud, int cls, int ref) {
  (void)ud; (void)cls; (void)ref;
  return 0;   /* no program owner, hence no value slot */
}

ElabConstFallback *elab_const_fallbacks(Compiler *c, int node, const char *current, int *n) {
  *n = 0;
  const char *name = nt_str(c->nt, node, "name");
  if (!name || !current || nt_int(c->nt, node, "root_anchored", 0)) return NULL;
  LoadPoint p = elab_point_from(c, node);
  if (p.region < 0) return NULL;
  LoadRecord *r = c->lrec;
  LrConstFallbacks f = { .c = c, .name = name, .current = current };
  /* Lexical owners precede the innermost class's ancestors. An
     explicit Object is lexical even below BasicObject. */
  int first = LR_UNKNOWN_CLASS;
  LrWalker w = { .own = lr_const_fallback_owner, .mixin = lr_const_fallback_mixin, .path = &f.path };
  /* `C::X` asks C and its ancestors, short of Object */
  if (nt_kind(c->nt, node) == NK_ConstantPathNode) {
    int pn = nt_ref(c->nt, node, "parent");
    first = pn >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, pn)) ? const_node_class_index(c, pn) : LR_UNKNOWN_CLASS;
    if (first < 0 || first == comp_core_class(c, CORE_OBJECT)) return NULL;
    f.below_object = 1;
    if (!lr_const_fallback_owner(&f, first, 0)) lr_walk(c, &w, &f, first, 0, 0);
    goto done;
  }
  int hc = (int)nt_int(c->nt, node, "hook_cref", 0) - 1, switched = 0;
  for (int g = lr_cref_step(c, r->st[p.seq].frame, hc, &switched); g >= 0;
       g = lr_cref_step(c, r->st[g].frame, hc, &switched)) {
    int header = r->st[g].node;
    if (!nt_is_class_or_mod_kind(nt_kind(c->nt, header))) continue;
    int cls = elab_header_class(c, header, NULL, NULL);
    if (cls < 0 || lr_const_fallback_owner(&f, cls, 0)) goto done;
    if (first < 0) first = cls;
  }
  /* Start with the first lexical owner's mixins. The ordinary ancestor
     walk also visits each inherited owner's mixins before its parent. */
  if (first >= 0) {
    f.below_object = class_below_object(c, first);
    if (!lr_walk(c, &w, &f, first, 0, 0) && !f.below_object) lr_const_fallback_owner(&f, LR_MAIN, 0);
  }
done:
  *n = f.n;
  return f.entries;
}
/* The class a constant write (its node or its target) puts the constant on,
   as the record found it: Object's own is the program's reopened Object.
   -2 for none: a singleton's, an owner the record does not know, Object
   not reopened. */
int elab_const_write_owner(Compiler *c, int node) {
  const LoadRecord *r = c->lrec;
  if (!r || !r->cwown || node < 0 || node >= r->ncent || r->cwown[node] <= 0) return -2;
  int cls = r->cwown[node] - 2;
  if (cls == LR_MAIN) cls = comp_core_class(c, CORE_OBJECT);
  return cls >= 0 ? cls : -2;
}
/* Does a constant write (its node or its target) put its constant on a
   singleton's table, as the record found it (`class << self; N = v`)? */
int elab_const_write_on_singleton(Compiler *c, int node) {
  const LoadRecord *r = c->lrec;
  return r && r->cwown && node >= 0 && node < r->ncent && r->cwown[node] < 0;
}
/* The key of the value constant entity node is a write of or a read
   names, as elab_const_keys found it; NULL for none (a class's, one the
   record does not bind, a node made since) */
int elab_const_keys_gen(Compiler *c) { return c->lrec ? c->lrec->ckey_gen : 0; }
static const char *const_entity_key(const LoadRecord *r, int cid) {
  return r && r->ckey && cid >= 0 && cid < r->nckey ? r->ckey[cid] : NULL;
}
int elab_const_node_id(Compiler *c, int node) {
  if (!c || !c->lrec) return -1;
  int cid = nt_const_id(c->nt, node);
  return const_entity_key(c->lrec, cid) ? cid : -1;
}
const char *elab_const_mixin_fallback(Compiler *c, int node) {
  return const_entity_key(c->lrec, (int)nt_int(c->nt, node, "cmx_alt", 0) - 1);
}
int elab_const_id_differs(Compiler *c, int cid) {
  LoadRecord *r = c ? c->lrec : NULL;
  return r && r->cdiffers && cid >= 0 && cid < r->nckey && r->cdiffers[cid] != 0;
}
/* A receiver known only at run time can still read or write the
   program's single value slot by its Ruby name. */
const char *elab_const_sole_key(Compiler *c, const char *leaf) {
  LoadRecord *r = c->lrec;
  if (!r || !leaf || !r->csole.n) return NULL;
  int i = ani_first(&r->csole, leaf);
  return i < r->csole.n && sp_streq(r->csole.e[i].name, leaf) ? r->ckey[r->csole.e[i].v] : NULL;
}
int elab_const_leaf_collides(Compiler *c, const char *leaf) {
  LoadRecord *r = c ? c->lrec : NULL;
  return r && leaf && anh_has(&r->ccollide, leaf);
}
const char *elab_const_node_key(Compiler *c, int node) {
  int cid = elab_const_node_id(c, node);
  return cid >= 0 ? c->lrec->ckey[cid] : NULL;
}

/* See analyze.h. */
const char *key_name(const Compiler *c, int n) {
  int ec = comp_node_explicit_class(c, n);
  if (ec >= 0 && c->classes[ec].name) return c->classes[ec].name;
  return nt_key_name(c->nt, n);
}
