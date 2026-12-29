/* analyze_elab_check.c -- SPINEL_ELAB_CHECK, --dump-load-record, and
   --warn-conditional-def verification/dump helpers for the load record. */
#include "analyze_elab_internal.h"

/* ---- SPINEL_ELAB_CHECK ---- */
int elab_check_on(Compiler *c) { return lr_get(c)->check; }

LrCheck *lr_family(LoadRecord *r, const char *reader) {
  for (int i = 0; i < LR_CHECK_MAX; i++) {
    if (!r->fam[i].reader) r->fam[i].reader = reader;
    if (r->fam[i].reader == reader || sp_streq(r->fam[i].reader, reader)) return &r->fam[i];
  }
  return &r->fam[LR_CHECK_MAX - 1];
}

void lr_node_desc(Compiler *c, int id, char *buf, size_t sz) {
  const NodeTable *nt = c->nt;
  LoadRecord *r = elab_fresh(c);
  if (id < 0 || id >= r->n) { snprintf(buf, sz, "%d", id); return; }
  snprintf(buf, sz, "%d(%s line %d file %d at #%d)", id, nt_type(nt, id), (int)nt_int(nt, id, "node_line", 0),
           (int)nt_int(nt, id, "node_file", 0), r->at[id]);
}

/* The map the walk made as it went (was, wbits: each node's point at its
   first visit, -2 for one it did not reach) against the climb's */
void lr_check_map(Compiler *c, const int *was, const unsigned char *wbits) {
  LoadRecord *r = c->lrec;
  LrCheck *f = lr_family(r, "the walk's map");
  for (int id = 0; id < r->n; id++) {
    if (was[id] == -2) continue;
    f->asked++;
    if (was[id] == r->at[id] && wbits[id] == r->bits[id]) continue;
    f->differ++;
    if (r->shown++ >= LR_CHECK_SHOW) continue;
    char d[96];
    lr_node_desc(c, id, d, sizeof d);
    fprintf(stderr, "spinel-elab-check: map node=%s walk=#%d bits=%d\n", d, was[id], wbits[id]);
  }
}

/* The version call_target decided for call id in the call plan's frame
   (vi, found from class dc) against the one the map as it is answers (now,
   from ndc), asked while the pass that appends nodes then runs. A
   lowering that moves a call so that its version changes shows here. */
void elab_check_version(Compiler *c, int id, int vi, int dc, int now, int ndc) {
  LoadRecord *r = lr_get(c);
  LrCheck *f = lr_family(r, "the call plan's versions");
  f->asked++;
  if (vi == now && dc == ndc) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char d[96];
  lr_node_desc(c, id, d, sizeof d);
  fprintf(stderr, "spinel-elab-check: plan pass=%s node=%s version=%d/%d class=%d/%d (plan/now)\n",
          c->nt->pass ? c->nt->pass : "-", d, vi, now, dc, ndc);
}

/* The class elab_class_ref_at answered in its frame for reference node
   (ci) against the one the map as it is answers */
void lr_check_class_ref(Compiler *c, int node, int ci) {
  LoadRecord *r = c->lrec;
  LrCheck *f = lr_family(r, "class references in the frame");
  int now = lr_class_ref_at(c, node, NULL);
  f->asked++;
  if (ci == now) return;
  f->differ++;
  if (r->shown++ >= LR_CHECK_SHOW) return;
  char d[96];
  lr_node_desc(c, node, d, sizeof d);
  fprintf(stderr, "spinel-elab-check: class-ref pass=%s node=%s class=%d/%d (frame/now)\n",
          c->nt->pass ? c->nt->pass : "-", d, ci, now);
}

/* The record as --dump-load-record prints it */
char *lr_dump_text(Compiler *c) {
  FILE *f = tmpfile();
  if (!f) return NULL;
  elab_dump(c, f);
  long n = ftell(f);
  char *t = sp_xmalloc((size_t)n + 1);
  rewind(f);
  t[fread(t, 1, (size_t)n, f)] = 0;
  fclose(f);
  return t;
}

/* The record the walk made as it went (walked, as dumped) against the one
   made again after it */
void lr_check_walked(Compiler *c, const char *walked) {
  LoadRecord *r = c->lrec;
  char *again = lr_dump_text(c);
  LrCheck *f = lr_family(r, "the walk's record");
  f->asked++;
  if (again && !sp_streq(walked, again)) {
    f->differ++;
    const char *a = walked, *b = again;
    while (*a && *a == *b) a++, b++;
    while (a > walked && a[-1] != '\n') a--, b--;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: record walk=\"%.*s\" after=\"%.*s\"\n", (int)strcspn(a, "\n"), a, (int)strcspn(b, "\n"), b);
  }
  free(again);
}

/* ---- --dump-load-record ---- */
void elab_dump(Compiler *c, FILE *out) {
  LoadRecord *r = elab_fresh(c);
  const NodeTable *nt = c->nt;
  fprintf(out, "load record: %d points, %d regions\n", r->nst, r->nregion);
  if (g_require_unread) fputs("unread files: possible\n", out);
  for (int e = 0; e < r->nst; e++) {
    const LrStmt *s = &r->st[e];
    int cp = nt_ref(nt, s->node, "constant_path");
    NodeKind sk = nt_kind(nt, s->node);
    const char *nm = cp >= 0 ? key_name(c, cp)
                     : sk == NK_LocalVariableReadNode || comp_is_local_write(sk) ? nt_wname(nt, s->node)   /* (the name written, not the slot) */
                     : key_name(c, s->node);
    fprintf(out, "%*sr%d #%d%s f%d %s%s%s line %d\n", 2 * s->depth, "", s->region, e, s->may ? " may" : "",
            s->file, nt_type(nt, s->node), nm ? " " : "", nm ? nm : "", (int)nt_int(nt, s->node, "node_line", 0));
  }
  /* when each placed block runs, as the syntax tells (elab_block_runs),
     where it tells more than "not known" */
  for (int id = 0; id < r->n; id++) {
    int pe = nt_kind(nt, id) == NK_PostExecutionNode, b = pe ? -1 : nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "block") : -1;
    int runs = r->at[id] < 0 || (!pe && (b < 0 || nt_kind(nt, b) != NK_BlockNode)) ? ELAB_BLK_UNKNOWN : elab_block_runs(c, id);
    if (runs != ELAB_BLK_UNKNOWN)
      fprintf(out, "block %s line %d: %s\n", pe ? "END" : nt_str(nt, id, "name"), (int)nt_int(nt, id, "node_line", 0),
              runs == ELAB_BLK_LATER ? "later" : runs == ELAB_BLK_NOW ? "now" : "assumed");
  }
  if (!r->recorded) return;
  lr_open_make(c);
  static const char *const kinds[] = { "def", "define_method", "reader", "writer", "alias", "copy", "undef", "remove", "vis", "write", "opaque" };
  static const char *const words[] = { "", "module_function", "public", "private", "protected" };
  static const char *const mixes[] = { "include", "extend", "prepend", "singleton_prepend" };
  static const char *const vars[] = { "$", "main ", "const " };
  for (int ci = LR_MAIN; ci + 1 < r->ncls; ci++) {
    const LrClass *k = lr_class(r, ci);
    if (!k || (!k->nopen && !k->nmix)) continue;
    fprintf(out, "class %s:", ci == LR_MAIN ? "main" : c->classes[ci].name);
    for (int i = 0; i < k->nopen; i++) fprintf(out, " body#%d", elab_point_of(c, k->open[i].node).seq);
    for (int i = 0; i < k->nmix; i++) {
      fprintf(out, " %s %s#%d", mixes[k->mix[i].kind], k->mix[i].mod >= 0 ? c->classes[k->mix[i].mod].name : "?",
              elab_point_of(c, k->mix[i].node).seq);
      /* (a mixin with no point: a method body's, with its extent, or one held unplaced) */
      if (k->mix[i].body) fprintf(out, " in def#%d", elab_point_of(c, k->mix[i].body).seq);
      else if (k->mix[i].unplaced) fputs(" unplaced", out);
    }
    fputc('\n', out);
  }
  /* each class entity, where a header makes it */
  for (int i = 0; i < r->nhdr; i++)
    if (r->hdr[i].want == LR_NEW)
      fprintf(out, "entity %s: owner %s leaf %s\n", lr_class_name(c, r->hdr[i].cls), lr_bown_core(r->hdr[i].owner) >= 0 ? builtin_class_at(lr_bown_core(r->hdr[i].owner))->name : lr_class_name(c, r->hdr[i].owner), r->hdr[i].leaf);
  if (r->nhist || r->nregion > 1) lr_run_points(c);
  for (int k = 1; k < r->nregion; k++)   /* the first statement of region 0 each other region's load may run on (lr_rta) */
    r->rentry[k] == LR_NEVER ? fprintf(out, "region %d: never\n", k) : r->rentry[k] == LR_POST ? fprintf(out, "region %d: entered post\n", k) : fprintf(out, "region %d: entered #%d\n", k, r->rentry[k]);
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a == LR_KEY_RUNS) {   /* only the forms that run the program's code */
      if (h->n && h->v[h->n - 1].vis != ELAB_NO)
        fprintf(out, "form #%d runs code%s\n", elab_point_of(c, h->b).seq, h->v[h->n - 1].vis == ELAB_YES && !h->v[h->n - 1].may ? "" : " (maybe)");
      continue;
    }
    if (lr_key_memo(h->a)) continue;
    if (h->a == LR_KEY_VIS) fprintf(out, "visibility in #%d:", elab_point_of(c, h->b).seq);
    else if (h->a == LR_KEY_OPAQUE) fprintf(out, "opaque %s:", h->b >= 2 ? c->classes[h->b - 2].name : "main");
    else if (h->a == LR_KEY_CONST && h->b <= LR_CORE_KEY0)
      fprintf(out, "const %s::%s:", builtin_class_at(LR_CORE_KEY0 - h->b)->name, h->name);
    else if (h->a == LR_KEY_CONST && h->b < 0)
      fprintf(out, "const #<Class:%s>::%s:", lr_class_name(c, -h->b - 2), h->name);
    else if (h->a < LR_MAIN) fprintf(out, "%s%s%s%s:", vars[-2 - h->a], h->b >= 2 ? c->classes[h->b - 2].name : "",
                                h->b >= 2 ? "::" : h->b == 0 && h->a == -2 - (int)ELAB_CONST ? "?::" : "", h->name);
    else fprintf(out, "%s%s%s:", h->a == LR_MAIN ? "main" : c->classes[h->a].name, h->b ? "." : "#", h->name);
    for (int j = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      fprintf(out, " %s#%d%s%s%s", kinds[v->kind], elab_point_of(c, v->node).seq, v->may ? " may" : "", v->nil ? " nil" : "",
              v->unplaced == LR_UNPLACED_LATER ? " unplaced-later" : v->unplaced ? " unplaced" : v->absent ? " absent" : "");
      if (v->body) {   /* a method body's (LrDef.body): its extent, from that body's first statement on */
        lr_run_points(c);
        fprintf(out, " in def#%d", elab_point_of(c, v->body).seq);
        int from = lr_def_from(r, v->body);   /* (0: a body lr_rta did not record, whose extent opens anywhere) */
        from == LR_NEVER ? fputs(" from=never", out) : from == LR_POST ? fputs(" from=post", out) : from ? fprintf(out, " from=#%d", from) : fputs(" from=?", out);
      }
      if (v->kind == LR_DEF && !v->body && h->a >= LR_MAIN && v->node < r->n && elab_method_versions(c, h->name) > 1)   /* lr_rta */
        lr_def_from(r, v->node) == LR_NEVER ? fputs(" runs=never", out) : lr_def_from(r, v->node) == LR_POST ? fputs(" runs=post", out) : fprintf(out, " runs=#%d", lr_def_from(r, v->node));
      if (v->kind == LR_ALIAS && v->target) {   /* the version the alias takes, as the query answers it */
        const LrDef *d = NULL;
        int o = elab_method_at(c, h->a, v->target, h->b, elab_point_of(c, v->node), &d);
        if (o == ELAB_YES && d) fprintf(out, " (%s: %s#%d)", v->target, kinds[d->kind], elab_point_of(c, d->node).seq);
        else fprintf(out, " (%s: %s)", v->target, o == ELAB_NO ? "none" : "unknown");
      }
      if (h->a == LR_KEY_VIS) fprintf(out, " %s", v->vis < 5 ? words[v->vis] : "?");
      else if (v->kind != LR_WRITE && v->kind != LR_OPAQUE && v->vis != SP_VIS_PUBLIC) fprintf(out, " %s", v->vis == SP_VIS_PRIVATE ? "private" : "protected");
    }
    if (h->a >= LR_MAIN)   /* what a query from a method body gets: as of the load phase's end */
      fprintf(out, " end=%s", (const char *[]){ "no", "yes", "unknown" }[elab_method_at(c, h->a, h->name, h->b, (LoadPoint){ -1, -1, -1 }, NULL)]);
    if (h->open) fputs(" open", out);
    fputc('\n', out);
  }
  /* a history with two versions or more: each one's interval, up to the
     next version or the region's end, and the versions its own name
     reaches over it (elab_method_span; idle: no statement in it may run
     code of the program's); the versions of the name in every history;
     whether the program names it */
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    int nv = 0;
    for (int j = 0; h->a >= LR_MAIN && j < h->n; j++) nv += lr_is_version(&h->v[j]);
    if (nv < 2) continue;
    fprintf(out, "versions %s%s%s:", h->a == LR_MAIN ? "main" : c->classes[h->a].name, h->b ? "." : "#", h->name);
    for (int j = 0, k = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      if (!lr_is_version(v)) continue;
      LoadPoint p = elab_point_of(c, v->node), end;
      int e = elab_version_end(c, h->a, h->name, h->b, v->node, &end);
      fprintf(out, "%s %s#%d", k++ ? "," : "", kinds[v->kind], p.seq);
      if (e == ELAB_UNKNOWN || p.region < 0) { fputs("..?", out); continue; }
      ElabWindow w = { p, e == ELAB_YES ? end : (LoadPoint){ p.region, r->rend[p.region] }, e == ELAB_YES, 0, 0 };
      if (e == ELAB_YES) fprintf(out, "..#%d", end.seq);
      else fputs("..end", out);
      const LrDef *d[4];
      int idle = 0, nd = lr_span(c, h->a, h->name, h->b, &w, d, 4, &idle, 0);
      fputs(" seen=", out);
      for (int q = 0; q < nd && q < 4; q++)
        if (d[q]) fprintf(out, "%s%s#%d", q ? "|" : "", kinds[d[q]->kind], elab_point_of(c, d[q]->node).seq);
        else fprintf(out, "%snone", q ? "|" : "");
      if (nd < 0) fputs("unknown", out);
      if (nd >= 0 && idle) fputs(" idle", out);
    }
    fprintf(out, "; %d of the name%s\n", elab_method_versions(c, h->name), elab_version_captured(c, h->name) ? ", named" : "");
  }
  /* each body's extent (LrExt), in node order, and where the post-load phase starts */
  lr_run_points(c);
  int np;
  const int *epar = elab_node_parents(c, &np);
  fprintf(out, "post: after #%d\n", r->rend[0] - 1);
  for (int id = 0; id < r->n && id < r->cextix; id++) {
    if (!r->extix[id]) continue;
    const LrExt *e = &r->ext[r->extix[id] - 1];
    int call = e->body == LR_B_BLOCK && id < np ? epar[id] : id;
    static const char *const bk[] = { "def", "lambda", "block", "END", "region" };
    const char *nm = e->body == LR_B_DEF ? nt_str(nt, id, "name") : e->body == LR_B_BLOCK && call >= 0 && nt_kind(nt, call) == NK_CallNode ? nt_str(nt, call, "name") : NULL;
    char f[24], u[24];
    snprintf(f, sizeof f, e->from == LR_NEVER ? "never" : e->from == LR_POST ? "post" : e->from ? "#%d" : "any", e->from);
    snprintf(u, sizeof u, e->sure == LR_NEVER ? "never" : e->sure == LR_POST ? "post" : "#%d", e->sure);
    fprintf(out, "extent %s%s%s line %d: from=%s sure=%s count=%s kept=%s\n", bk[e->body], nm ? " " : "", nm ? nm : "",
            (int)nt_int(nt, e->body == LR_B_REGION ? id : call >= 0 ? call : id, "node_line", 0), f, u,
            (const char *const[]){ "zero", "once", "many" }[e->count], e->kept ? "yes" : "no");
  }
}

/* ---- --warn-conditional-def: the definitions the load phase may not run ----

   A class's methods are fixed where every definition runs once, in order, as the program loads. One under a condition,
   in an iterator's block, in a block a method may keep, or in a method body is decided by the run instead: each reader
   of the class (a call, a listing, `respond_to?`, a constant's lookup, a hook) then asks a version cell or a dispatcher
   and not the class table. The record holds which those are (LrStmt.may, partial and kept; LrDef.body); this lists
   them, each once, with what decides it. */
CdWarn *g_cond_defs;
int g_ncond_defs;
static int g_ccond_defs;

/* The statement that opens the condition statement e runs under: the outermost one of e's frame in which e is still
   conditional, whose parent (up) holds the branch, the block or the rescued body. -1 where no statement does. */
static int lr_cond_host(const LoadRecord *r, int e) {
  int frame = r->st[e].frame;
  for (int u = r->st[e].up; u >= 0 && u != frame && r->st[u].frame == frame; e = u, u = r->st[u].up)
    if (!r->st[u].fmay && !r->st[u].fpartial) return u;
  return -1;
}
/* ...and where the condition is inside the definition's own statement (`x = c || (def m = 1)`), the nearest
   construct around it in the tree. -1 for none (a file only a conditional require loads). */
static int lr_cond_around(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  int np;
  const int *par = elab_node_parents(c, &np);
  for (int ch = node, p = node < np ? par[node] : -1; p >= 0 && p < np; ch = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefNode) return -1;
    if (k == NK_BlockNode) return par[p];
    int holds;
    if (nt_is_cond_kind(k)) holds = ch != nt_ref(nt, p, "predicate") && nt_pred_const(nt, nt_ref(nt, p, "predicate")) < 0;
    else if (k == NK_AndNode || k == NK_OrNode) holds = ch == nt_ref(nt, p, "right");
    else if (k == NK_BeginNode) holds = nt_ref(nt, p, "rescue_clause") >= 0;
    else holds = nt_is_loop_kind(k) || (nt_kind_traits(k) & NTK_LOGICAL_W) || k == NK_CaseNode || k == NK_CaseMatchNode || k == NK_RescueModifierNode;
    if (holds) return p;
  }
  return -1;
}
/* What the source calls the construct at node: "the `if`", "the block of `each`" */
static char *lr_cond_text(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  const char *t = NULL, *nm = NULL;
  char b[320];
  switch (nt_kind(nt, node)) {
    case NK_IfNode: t = "the `if`"; break;
    case NK_UnlessNode: t = "the `unless`"; break;
    case NK_CaseNode: case NK_CaseMatchNode: t = "the `case`"; break;
    case NK_WhileNode: t = "the `while` loop"; break;
    case NK_UntilNode: t = "the `until` loop"; break;
    case NK_ForNode: t = "the `for` loop"; break;
    case NK_AndNode: t = "the `&&`"; break;
    case NK_OrNode: t = "the `||`"; break;
    case NK_BeginNode: t = "the `begin` with a `rescue` clause"; break;
    case NK_RescueModifierNode: t = "the `rescue` modifier"; break;
    case NK_LambdaNode: t = "the lambda"; break;
    case NK_PostExecutionNode: t = "the `END` block"; break;
    case NK_DefNode: nm = nt_str(nt, node, "name"); if (nm) snprintf(b, sizeof b, "the body of `%s`", nm); break;
    case NK_CallNode:
      nm = nt_str(nt, node, "name");
      if (nm) snprintf(b, sizeof b, nt_ref(nt, node, "block") >= 0 ? "the block of `%s`" : "the call of `%s`", nm);
      break;
    default:
      if (nt_kind_traits(nt_kind(nt, node)) & NTK_OR_W) t = "the `||=`";
      else if (nt_kind_traits(nt_kind(nt, node)) & NTK_AND_W) t = "the `&&=`";
      break;
  }
  return t ? name_dup(t) : nm ? name_dup(b) : NULL;
}
/* Whether def node is an alias a pass wrote as a def: at the alias's place, with a body that is from elsewhere */
static int lr_def_of_alias(const NodeTable *nt, int node) {
  int b = nt_ref(nt, node, "body");
  long l = nt_int(nt, node, "node_line", 0), bl = b >= 0 ? nt_int(nt, b, "node_line", 0) : 0;
  if (l <= 0 || bl <= 0) return 0;
  if (nt_int(nt, node, "node_file", 0) != nt_int(nt, b, "node_file", 0) || bl < l || bl > nt_int(nt, node, "node_end_line", l)) return 1;
  return bl == l && nt_int(nt, b, "node_col", 0) < nt_int(nt, node, "node_col", 0);
}
/* What the source calls the definition at node; NULL for a form the source does not hold */
static char *lr_def_text(Compiler *c, int node) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  const char *nm = NULL, *pre = "";
  int cp = nt_ref(nt, node, "constant_path"), len = -1;
  if (k == NK_DefNode) {
    /* (a conditional def's arm, `m#__condN`: the name the program wrote) */
    nm = nt_str(nt, node, "name"); pre = lr_def_of_alias(nt, node) ? "alias " : "def ";
    if (nm && nt_pass_flag(nt, node, NT_PF_COND_ARM)) len = mf_arm_base_len(nm);
  }
  else if (k == NK_CallNode) nm = nt_str(nt, node, "name");
  else if (k == NK_AliasMethodNode) nm = "alias";
  else if (k == NK_UndefNode) nm = "undef";
  else if (k == NK_SingletonClassNode) nm = "class <<";
  else if (k == NK_ClassNode || k == NK_ModuleNode) {
    const char *leaf = NULL;   /* (the name as written, not the nested class's key) */
    elab_header_class(c, node, NULL, &leaf);
    nm = leaf ? leaf : cp >= 0 ? nt_key_name(nt, cp) : NULL; pre = k == NK_ClassNode ? "class " : "module ";
  }
  else {
    int t = nt_ref(nt, node, "target");   /* (`A::K = v`: the path it writes) */
    nm = nt_key_name(nt, t >= 0 && nt_kind(nt, t) == NK_ConstantPathNode ? t : node);
  }
  if (!nm) return NULL;
  if (len < 0) len = (int)strlen(nm);
  size_t n = strlen(pre) + (size_t)len + 1;
  char *t = sp_xmalloc(n);
  snprintf(t, n, "%s%.*s", pre, len, nm);
  return t;
}
static void lr_cond_note(Compiler *c, int node, CdWhen how, int why) {
  const NodeTable *nt = c->nt;
  int line = (int)nt_int(nt, node, "node_line", 0), file = (int)nt_int(nt, node, "node_file", 0);
  if (line <= 0) return;
  /* the program's own files, not lib/, builtins/ or a pre-installed package (as --warn-boxed-builtin) */
  int tier = nt_file_tier(nt, file);
  if (tier == SP_LIB_LIB || tier == SP_LIB_BUILTIN || tier == SP_LIB_PACKAGE) return;
  int col = (int)nt_int(nt, node, "node_col", 0);
  for (int i = 0; i < g_ncond_defs; i++)   /* (an attr form's names, a def's arm and its copies: one source position) */
    if (g_cond_defs[i].node == node || (g_cond_defs[i].line == line && g_cond_defs[i].col == col && g_cond_defs[i].file == file)) return;
  char *what = lr_def_text(c, node);
  if (!what) return;
  CdWarn d = { node, file, line, col, (int)nt_int(nt, node, "node_end_line", 0), (int)nt_int(nt, node, "node_end_col", 0), 0, 0, 0, how, what, NULL };
  if (why >= 0 && nt_int(nt, why, "node_line", 0) > 0 && (d.why = lr_cond_text(c, why))) {
    d.why_file = (int)nt_int(nt, why, "node_file", 0);
    d.why_line = (int)nt_int(nt, why, "node_line", 0);
    d.why_col = (int)nt_int(nt, why, "node_col", 0);
  }
  SP_VEC_ENSURE(g_cond_defs, g_ccond_defs, g_ncond_defs + 1, 16);
  g_cond_defs[g_ncond_defs++] = d;
}
/* The definition at node, which the body at body (0: none) or the statement holding it makes; may: its entry says it
   may not run where that statement does (LrDef.may, LrMixin.may) */
static void lr_cond_def(Compiler *c, int node, int body, int may) {
  LoadRecord *r = c->lrec;
  const NodeTable *nt = c->nt;
  if (node < 0 || node >= r->n) return;
  if (body > 0 || (r->bits[node] & LR_LATE)) {
    int np;
    const int *par = elab_node_parents(c, &np);
    /* the body run later that holds it, and the outermost class body in that one, which stands for its statements */
    int cls = node, at = node < np ? par[node] : -1;
    for (; at >= 0 && at < np && at != body; at = par[at]) {
      NodeKind k = nt_kind(nt, at);
      if (body <= 0 && (k == NK_DefNode || k == NK_LambdaNode || k == NK_PostExecutionNode)) break;
      if (body <= 0 && k == NK_BlockNode && par[at] >= 0 && elab_block_runs(c, par[at]) <= ELAB_BLK_UNKNOWN) break;
      if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) cls = at;
    }
    if (at >= 0 && at < np && nt_kind(nt, at) == NK_BlockNode) at = par[at];
    lr_cond_note(c, cls, CDH_LATER, at);
    return;
  }
  int e = r->at[node];
  if (e < 0) return;
  /* a class body that may not run decides for all its statements: it is named, once, and they are not */
  while (!r->st[e].fmay && !r->st[e].fpartial && (r->st[e].may || r->st[e].partial) && r->st[e].frame >= 0) {
    e = r->st[e].frame;
    node = r->st[e].node;
  }
  LrStmt b;
  const LrStmt *s = lr_form_facts(c, node, &r->st[e], &b);
  if (!s->may && !s->partial) {
    if (may) lr_cond_note(c, node, CDH_COND, lr_cond_around(c, node));
    return;
  }
  int host = lr_cond_host(r, e);
  lr_cond_note(c, node, s->kept ? CDH_KEPT : s->may ? CDH_COND : CDH_ITER, host >= 0 ? r->st[host].node : lr_cond_around(c, node));
}
static int lr_cond_cmp(const void *a, const void *b) {
  const CdWarn *x = a, *y = b;
  return x->file != y->file ? (x->file < y->file ? -1 : 1) : x->line != y->line ? (x->line < y->line ? -1 : 1) : x->col - y->col;
}
void elab_note_conditional_defs(Compiler *c) {
  LoadRecord *r = elab_fresh(c);
  const NodeTable *nt = c->nt;
  if (!r->recorded) return;
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    int consts = h->a == -2 - (int)ELAB_CONST;
    if (h->a < LR_MAIN && h->a != LR_KEY_VIS && !consts) continue;
    for (int j = 0; j < h->n; j++) {
      const LrDef *v = &h->v[j];
      NodeKind k = nt_kind(nt, v->node);
      /* (a dispatcher over a conditional def's arms is no def of the program's: its arms are) */
      if (k == NK_DefNode && (nt_pass_flag(nt, v->node, NT_PF_COND_LONE_DISP) || nt_int(nt, v->node, "bind_helper", 0))) continue;
      /* (`K ||= v` leaves K set whether it writes or not: only what holds it decides) */
      int or_w = k == NK_ConstantOrWriteNode || k == NK_ConstantPathOrWriteNode;
      lr_cond_def(c, v->node, v->body, v->may && !or_w);
    }
  }
  for (int ci = LR_MAIN; ci + 1 < r->ncls; ci++) {
    const LrClass *k = lr_class(r, ci);
    for (int i = 0; k && i < k->nmix; i++) lr_cond_def(c, k->mix[i].node, k->mix[i].body, k->mix[i].may);
    for (int i = 0; k && i < k->nopen; i++) lr_cond_def(c, k->open[i].node, 0, 0);
  }
  /* a declaration in a lambda or a proc of a class body, bare or on `self`: one the record holds no entry of */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    int recv = nt_ref(nt, id, "receiver");
    if (id < r->n && (r->bits[id] & (LR_LATE | LR_BODY)) == LR_LATE && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) &&
        sc_declaration(nt_str(nt, id, "name")))
      lr_cond_def(c, id, 0, 0);
  }
  if (g_ncond_defs) qsort(g_cond_defs, (size_t)g_ncond_defs, sizeof *g_cond_defs, lr_cond_cmp);
}

/* The record's visibility of each instance method at the end of the load
   phase against the class's own table (comp_method_vis), which the
   visibility pass fills after the scope walk: asked at the end of analysis
   (analyze_program), after every pass that makes or copies scopes, which the
   mixin lookup reads. */
void elab_check_visibility(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  for (int i = 0; i < r->nhist; i++) {
    const LrHist *h = &r->hist[i];
    if (h->a < 0 || h->b || h->a >= c->nclasses) continue;
    int rec = elab_method_vis_at(c, h->a, h->name, 0, (LoadPoint){ -1, -1, -1 }), now = comp_method_vis(&c->classes[h->a], h->name);
    if (rec < 0) continue;
    LrCheck *f = lr_family(r, "method visibility");
    f->asked++;
    if (rec == now) continue;
    f->differ++;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: visibility %s#%s now=%d record=%d\n", c->classes[h->a].name, h->name, now, rec);
  }
  /* ...and of each method a class has only from a module it includes,
     against the visibility the class table finds up the class's chain */
  for (int ci = 0; ci < c->nclasses && ci + 1 < r->ncls; ci++) {
    const LrClass *k = lr_class(r, ci);
    for (int j = 0; k && j < k->nmix; j++) {
      if (k->mix[j].mod < 0 || elab_mix_on_singleton(k->mix[j].kind)) continue;
      for (int i = 0; i < r->nhist; i++) {
        const LrHist *h = &r->hist[i];
        if (h->a != k->mix[j].mod || h->b || lr_hist(r, ci, 0, h->name, 0)) continue;
        int rec = elab_method_vis_at(c, ci, h->name, 0, (LoadPoint){ -1, -1, -1 }), now = comp_method_vis_in_chain(c, ci, h->name);
        if (rec < 0) continue;
        LrCheck *f = lr_family(r, "method visibility through a mixin");
        f->asked++;
        if (rec == now) continue;
        f->differ++;
        if (r->shown++ < LR_CHECK_SHOW)
          fprintf(stderr, "spinel-elab-check: visibility %s#%s (from %s) now=%d record=%d\n", c->classes[ci].name, h->name,
                  c->classes[h->a].name, now, rec);
      }
    }
  }
}

/* The class table's entry of name in v[0..n): its kind (kinds, else 1),
   0 for none */
static int lr_table_has(char **v, const int *kinds, int n, const char *name) {
  for (int i = 0; i < n; i++) if (sp_streq(v[i], name)) return kinds ? kinds[i] : 1;
  return 0;
}

enum { LR_SF_READER, LR_SF_WRITER, LR_SF_UNDEF, LR_SF_COPY, LR_SF_ALIAS, LR_SF_VIS, LR_SF_N };

/* The fields in mask of one name on class side (cls, sg): the class
   table's (k) against the record's (s, NULL for none). A writer goes by
   its base name, and a Struct member's is the builder's, not a body's; an
   alias with another original counts 2. */
static void lr_check_name(Compiler *c, ClassInfo *k, int cls, int sg, const char *name, const ElabSurface *s, int mask) {
  const char *fam[] = { "the record's surface: readers", "the record's surface: writers", "the record's surface: undefs",
                               /* the table's are the registration's, from the record's copies
                                  (conditional-def arms by their own rule) */
                               "the record's surface: module_function copies",
                               "the record's surface: aliases",
                               "the record's surface: visibility" };
  int now[LR_SF_N] = { 0 }, rec[LR_SF_N] = { 0 }, nl = (int)strlen(name), w = nl > 1 && name[nl - 1] == '=';
  if (cls >= 0) {
    char *base = w ? name_dup(name) : NULL;
    if (w) base[nl - 1] = '\0';
    now[LR_SF_READER] = !w && (sg ? comp_is_sg_reader(k, name) : comp_is_own_reader(k, name));
    now[LR_SF_WRITER] = w && (sg ? comp_is_sg_writer(k, base)
                                 : comp_is_writer(k, base) && !(k->is_struct && comp_is_reader(k, base) && !comp_is_own_reader(k, base)));
    free(base);
    now[LR_SF_UNDEF] = !sg && lr_table_has(k->undefs, NULL, k->nundefs, name);
    int mf = 0;   /* a module_function copy: the table keeps its instance side's privacy as the Scope's flag */
    for (int i = 0; i < c->nscopes && !mf; i++)
      mf = c->scopes[i].is_module_function && c->scopes[i].class_id == cls && sp_streq(c->scopes[i].name, name);
    /* ...or, for a copy of a method the module holds under another name or
       through an include, a class method of its own (mf_copy_entries) */
    now[LR_SF_COPY] = sg && (mf || (s && s->copy && comp_cmethod_in_class(c, cls, name) >= 0));
    int v = sg ? lr_table_has(k->cm_vis_names, k->cm_vis_kinds, k->ncm_vis, name) : lr_table_has(k->vis_names, k->vis_kinds, k->nvis, name);
    /* ...and an initialize's by its name: a public entry in the table may be
       a public section's, which those keep */
    now[LR_SF_VIS] = v ? v : (!sg && mf) || lr_kin_name(name, sg) ? SP_VIS_PRIVATE : SP_VIS_PUBLIC;
  }
  const char *old = NULL;
  for (int i = 0; i < k->naliases; i++) if (!!k->alias_sg[i] == sg && sp_streq(k->alias_new[i], name)) old = k->alias_old[i];
  now[LR_SF_ALIAS] = old != NULL;
  if (s && cls >= 0) {
    rec[LR_SF_READER] = s->reader; rec[LR_SF_WRITER] = s->writer; rec[LR_SF_UNDEF] = s->undef && !sg;
    rec[LR_SF_COPY] = s->copy && sg; rec[LR_SF_VIS] = s->vis > 0 ? s->vis : 0;
  }
  if (s && s->alias) rec[LR_SF_ALIAS] = old && !sp_streq(old, s->alias) ? 2 : 1;
  LoadRecord *r = c->lrec;
  for (int j = 0; j < LR_SF_N; j++) {
    if (!(mask >> j & 1) || (!now[j] && !rec[j])) continue;
    LrCheck *f = lr_family(r, fam[j]);
    f->asked++;
    if (now[j] == rec[j]) continue;
    f->differ++;
    if (r->shown++ < LR_CHECK_SHOW)
      fprintf(stderr, "spinel-elab-check: surface %s %s%s%s now=%d record=%d\n", fam[j] + sizeof "the record's surface:",
              cls == LR_MAIN ? "main" : k->name, sg ? "." : "#", name, now[j], rec[j]);
  }
}

/* The class table's own entries, as the registration leaves them (before
   a superclass's or a module's are copied in), against the record's
   surface (elab_class_surface), on every class side the record holds:
   each field of the record's names, then the table's names the record
   has no entry of, once per field. main's aliases are the Toplevel
   class's. */
void elab_check_surface(Compiler *c) {
  LoadRecord *r = c->lrec;
  if (!r || !r->recorded) return;
  int tl = c->toplevel_class;
  for (int cls = LR_MAIN; cls < c->nclasses; cls++)
    for (int sg = 0; sg < 2 && lr_class(r, cls) && (cls >= 0 || tl >= 0); sg++) {
      ClassInfo *k = &c->classes[cls >= 0 ? cls : tl];
      int n;
      const ElabSurface *v = elab_class_surface(c, cls, sg, &n);
      for (int i = 0; i < n; i++) lr_check_name(c, k, cls, sg, v[i].name, &v[i], -1);
      char **ls[] = { sg ? k->sg_readers : k->own_readers, sg ? k->sg_writers : k->writers, k->undefs, NULL, k->alias_new,
                      sg ? k->cm_vis_names : k->vis_names };
      int ln[] = { sg ? k->nsg_readers : k->nown_readers, sg ? k->nsg_writers : k->nwriters, sg ? 0 : k->nundefs,
                   sg && cls >= 0 ? c->nscopes : 0, k->naliases, sg ? k->ncm_vis : k->nvis };
      for (int f = cls >= 0 ? 0 : LR_SF_ALIAS; f < LR_SF_N; f++)
        for (int i = 0; i < ln[f]; i++) {
          const Scope *sc = f == LR_SF_COPY ? &c->scopes[i] : NULL;
          if ((f == LR_SF_ALIAS && !!k->alias_sg[i] != sg) || (sc && !(sc->is_module_function && sc->class_id == cls))) continue;
          char nm[256];
          snprintf(nm, sizeof nm, "%s%s", f == LR_SF_COPY ? sc->name : ls[f][i], f == LR_SF_WRITER ? "=" : "");
          const LrHist *h = lr_hist(r, cls, sg, nm, 0);
          ElabSurface e;
          if (!h || !lr_surface_of(c, h, &e)) lr_check_name(c, k, cls, sg, nm, NULL, 1 << f);
        }
    }
}
