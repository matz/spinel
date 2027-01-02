/* Compile-time evaluation over the node table (ct_eval.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ct_eval.h"
#include "types.h"
#include "builtin_names.h"

int is_builtin_class_name(const char *n);   /* analyze_util.c */

int sp_re_literal_match(const char *src, int len, int flags, const char *str, int slen);   /* re_lit_check.c */

static void *ct_grow(void *p, int *cap, int need, size_t elem) {
  if (need <= *cap) return p;
  int nc = *cap ? *cap * 2 : 8;
  while (nc < need) nc *= 2;
  void *r = sp_xrealloc(p, elem * (size_t)nc);
  *cap = nc;
  return r;
}

static char *ct_strdup(const char *s) {
  char *r = sp_xstrdup(s);
  return r;
}

void ct_env_ran(CtEnv *e, const char *cls, const char *meth) {
  for (int i = 0; i < e->nran; i++)
    if (strcmp(e->ran[i].cls, cls) == 0 && strcmp(e->ran[i].meth, meth) == 0) return;
  e->ran = ct_grow(e->ran, &e->cran, e->nran + 1, sizeof *e->ran);
  e->ran[e->nran].cls = ct_strdup(cls);
  e->ran[e->nran].meth = ct_strdup(meth);
  e->nran++;
}

int ct_same_string(const CtVal *a, const CtVal *b) {
  return a->k == CT_VALUE && b->k == CT_VALUE && a->mv.k == MV_STR && b->mv.k == MV_STR && a->mv.s == b->mv.s;
}

static void ct_env_relied(CtEnv *e, const char *meth) {
  for (int i = 0; i < e->nrelied; i++)
    if (e->relied[i].after == e->nfx && strcmp(e->relied[i].name, meth) == 0) return;
  e->relied = ct_grow(e->relied, &e->crelied, e->nrelied + 1, sizeof *e->relied);
  e->relied[e->nrelied].name = ct_strdup(meth);
  e->relied[e->nrelied].after = e->nfx;
  e->nrelied++;
}

static CtFx *ct_fx(CtEnv *e, CtFxKind k, int site) {
  e->fx = ct_grow(e->fx, &e->cfx, e->nfx + 1, sizeof *e->fx);
  CtFx *f = &e->fx[e->nfx++];
  memset(f, 0, sizeof *f);
  f->k = k; f->site = site; f->cls = -1; f->frame = e->frame;
  return f;
}

static void ct_fx_clear(CtFx *f) {
  for (int i = 0; i < f->nfold; i++) free(f->foldv[i]);
  free(f->fold); free(f->foldv);
  free(f->name);
  for (int i = 0; i < f->nattrs; i++) free(f->attrs[i]);
  free(f->attrs);
  free(f->on);
  free(f->snap);
  for (int i = 0; i < f->nround; i++) free(f->round[i].name);
  free(f->round);
}

/* define_method f runs in a loop's block: its own block runs later, and reads
   the locals of this round (the loop's parameter is a new one each round) */
static void ct_fx_round(const CtEnv *e, CtFx *f) {
  f->loops = e->blk;
  f->round = sp_xcalloc((size_t)e->nloc + 1, sizeof *f->round);
  for (int i = 0; i < e->nloc; i++) {
    CtRound *r = &f->round[f->nround++];
    r->name = ct_strdup(e->loc[i].name);
    r->nw = e->loc[i].nw;
    if (e->loc[i].v.k == CT_VALUE && !e->loc[i].v.stale) r->v = e->loc[i].v.mv;
    else if (e->loc[i].v.k == CT_CODE && e->loc[i].v.tmp) { r->v.k = MV_REF; r->v.i = -(long long)e->loc[i].v.tmp; }   /* (as ct_arg_element) */
    else r->lost = 1;
  }
}
/* A round of a loop is over: the locals of its block, the loop's parameters
   (own) and those from nloc0 on, stay as they are for the effects from nfx0 on. */
static void ct_round_over(CtEnv *e, int nfx0, int nloc0, const char *const *own, int nown) {
  for (int i = nfx0; i < e->nfx; i++) {
    CtFx *f = &e->fx[i];
    for (int k = 0; f->frame == e->frame && k < f->nround; k++) {
      CtRound *r = &f->round[k];
      int at = -1, mine = 0;
      for (int j = 0; j < e->nloc && at < 0; j++) if (!strcmp(e->loc[j].name, r->name)) at = j;
      if (r->done || at < 0) continue;
      r->lost |= e->loc[at].nw != r->nw;
      for (int j = 0; j < nown && !mine; j++) mine = !strcmp(own[j], r->name);
      r->done = mine || at >= nloc0;
    }
  }
}

/* f's statement runs where it stands: the locals it reads then */
static void ct_fx_snap(const CtEnv *e, CtFx *f) {
  f->snap = sp_xmalloc(sizeof *f->snap * (size_t)(e->nloc + 1));
  memcpy(f->snap, e->loc, sizeof *f->snap * (size_t)e->nloc);
  f->nsnap = e->nloc;
}

static CtLocal *ct_local(CtEnv *e, const char *name) {
  for (int i = 0; i < e->nloc; i++) if (strcmp(e->loc[i].name, name) == 0) return &e->loc[i];
  return NULL;
}

static int ct_decides_on_rstr(const NodeTable *nt, CtEnv *e, int id);
static int ct_mv_holds_rstr(const CtEnv *e, Mv m);
static int ct_step(CtEnv *e);
static void ct_drop_locals(CtEnv *e, int n);
static CtVal *ct_lookup(CtEnv *e, const char *name) {
  CtLocal *l = ct_local(e, name);
  return l ? &l->v : NULL;
}

/* `x.freeze` of an Array or Hash a local holds: the local's value is frozen
   from here on, which a write of it anew spells (ct_value_node) */
static void ct_mark_frozen(const NodeTable *nt, CtEnv *e, int rv) {
  if (nt_kind(nt, rv) != NK_LocalVariableReadNode || !nt_str(nt, rv, "name")) return;
  CtVal *lv = ct_lookup(e, nt_str(nt, rv, "name"));
  if (lv && lv->k == CT_VALUE) lv->mv.frozen = 1;
}

const CtLocal *ct_frame_local(const CtEnv *e, int frame, const char *name) {
  if (!name || frame < 0 || frame >= e->nframes) return NULL;
  const CtFrame *f = &e->frames[frame];
  for (int i = 0; i < f->nloc; i++) if (strcmp(f->loc[i].name, name) == 0) return &f->loc[i];
  return NULL;
}

/* local name = v, written by statement wr (-1: bound as a parameter) */
static int ct_env_write(CtEnv *e, const char *name, CtVal v, int wr) {
  CtLocal *o = ct_local(e, name);
  if (!o) {
    if (e->nloc >= 64) return 0;
    o = &e->loc[e->nloc++];
    memset(o, 0, sizeof *o);
    o->name = ct_strdup(name);
  }
  o->v = v;
  o->wr = wr;
  o->nw += wr >= 0;
  return 1;
}

int ct_env_set(CtEnv *e, const char *name, CtVal v) { return ct_env_write(e, name, v, -1); }

void ct_env_new_call(CtEnv *e) {
  for (int i = 0; i < e->nloc; i++) free(e->loc[i].name);
  e->nloc = 0;
}

static CtLocal *ct_ivar(CtEnv *e, const char *name) {
  for (int i = 0; name && i < e->nivar; i++) if (sp_streq(e->ivar[i].name, name)) return &e->ivar[i];
  return NULL;
}

/* instance variable l's value goes: a String it may have held is not seen
   in e->ivar from here on, but in e->lost (CtEnv.ivar_lost past
   CT_IVAR_LOST_MAX of them) */
#define CT_IVAR_LOST_MAX 64
static void ct_ivar_lose(CtEnv *e, const CtLocal *l) {
  if (l->v.k != CT_VALUE || (l->v.mv.k != MV_STR && l->v.mv.k != MV_ARR && l->v.mv.k != MV_HASH)) return;
  if (e->nlost == CT_IVAR_LOST_MAX) {
    e->ivar_lost = 1;
    return;
  }
  e->lost = ct_grow(e->lost, &e->clost, e->nlost + 1, sizeof *e->lost);
  e->lost[e->nlost++] = l->v;
}
static CtLocal *ct_ivar_new(CtEnv *e, const char *name) {
  e->ivar = ct_grow(e->ivar, &e->civar, e->nivar + 1, sizeof *e->ivar);
  CtLocal *l = &e->ivar[e->nivar++];
  memset(l, 0, sizeof *l);
  l->name = ct_strdup(name);
  l->wr = -1;
  return l;
}
void ct_env_ivar_seed(CtEnv *e, const char *name, CtVal v) {
  CtLocal *l = ct_ivar_new(e, name);
  l->v = v;
  l->nw++;
}
void ct_env_ivar_set(CtEnv *e, const char *name, CtVal v) {
  CtLocal *l = ct_ivar(e, name);
  if (!l) l = ct_ivar_new(e, name);
  ct_ivar_lose(e, l);
  l->v = v;
  l->nw++;
}

int ct_env_drop_past_raise(CtEnv *e) {
  if (!e->plain_raise_fx) return 0;
  while (e->nfx >= e->plain_raise_fx) ct_fx_clear(&e->fx[--e->nfx]);
  return 1;
}
void ct_env_free(CtEnv *e) {
  for (int i = 0; i < e->nivar; i++) free(e->ivar[i].name);
  free(e->ivar);
  ct_env_new_call(e);
  for (int i = 0; i < e->ncls; i++) free(e->cls[i].name);
  for (int i = 0; i < e->nfx; i++) ct_fx_clear(&e->fx[i]);
  for (int i = 0; i < e->nran; i++) { free((char *)e->ran[i].cls); free((char *)e->ran[i].meth); }
  for (int i = 0; i < e->nrelied; i++) free(e->relied[i].name);
  for (int i = 0; i < e->nesc; i++) free(e->esc[i].into);
  for (int i = 0; i < e->ncvs; i++) free(e->cvs[i]);
  for (int i = 0; i < e->ngone; i++) free(e->gone[i]);
  free(e->cvs); free(e->gone);
  free(e->esc); free(e->stale); free(e->rstr); free(e->lost);
  for (int i = 0; i < e->nframes; i++) {
    for (int j = 0; j < e->frames[i].nloc; j++) free(e->frames[i].loc[j].name);
    free(e->frames[i].loc);
  }
  free(e->cls); free(e->fx); free(e->ran); free(e->relied); free(e->frames);
  memset(e, 0, sizeof *e);
}

/* the core class whose methods a value's calls run */
static const char *ct_class_of(Mv v) {
  switch (v.k) {
  case MV_NIL: return "NilClass";
  case MV_TRUE: return "TrueClass";
  case MV_FALSE: return "FalseClass";
  case MV_INT: return "Integer";
  case MV_STR: return "String";
  case MV_SYM: return "Symbol";
  case MV_ARR: return "Array";
  case MV_HASH: return "Hash";
  case MV_FLT: return "Float";
  default: return NULL;
  }
}

static int ct_named(const CtEnv *e, const CtVal *v, CtNamed *out);
/* is v a constant the run knows by its read alone, one that reads the same where the call stands (CtEnv.self_const_stays) */
static int ct_const_stays(const CtEnv *e, const CtVal *v) {
  return v->k == CT_CONST && e->self_const_stays && e->self_const_stays(e->host, v->node);
}
/* May an Array, a Hash or a default hold v: a value the run knows, or a constant that stays, which it holds as an
   MV_REF of its read? */
static int ct_holdable(const CtEnv *e, CtVal *v) {
  if (v->k == CT_VALUE && v->mv.k != MV_REF) return 1;
  if (v->k == CT_VALUE && v->mv.i > 0) {
    CtVal x; memset(&x, 0, sizeof x);
    x.k = CT_CONST; x.node = (int)v->mv.i;
    return ct_const_stays(e, &x);
  }
  if (!ct_const_stays(e, v)) return 0;
  int read = v->node;
  memset(v, 0, sizeof *v);
  v->mv = mv_nil(); v->mv.k = MV_REF; v->mv.i = read;
  return 1;
}
/* is v true or false where a condition tests it (*truth)? A class or a module is true. */
static int ct_tested(const CtEnv *e, const CtVal *v, int *truth) {
  if (v->k == CT_VALUE && v->mv.k != MV_REF) { *truth = mv_truthy(v->mv); return 1; }
  *truth = 1;
  return ct_named(e, v, &(CtNamed){0});
}

/* a plain value (not a constant or a class), one the run may look at:
   not an MV_REF, whose value is not known */
static void ct_ivars_open(CtEnv *e);
static int ct_value(const NodeTable *nt, CtEnv *e, int node, Mv *out) {
  CtVal v;
  if (!ct_eval(nt, e, node, &v) || v.k != CT_VALUE || v.mv.k == MV_REF) return 0;
  *out = v.mv;
  return 1;
}

/* the arguments of call `call`, when every one is a plain positional one */
static const int *ct_args(const NodeTable *nt, int call, int *argc) {
  int an = nt_ref(nt, call, "arguments");
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", argc) : NULL;
  if (!av) { *argc = 0; return NULL; }
  for (int i = 0; i < *argc; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (nt_is_nonpos_arg_kind(k)) { *argc = -1; return NULL; }
  }
  return av;
}

/* the one statement of a StatementsNode, or -1 */
static int ct_single(const NodeTable *nt, int stmts) {
  int n = 0;
  const int *b = stmts >= 0 && nt_kind(nt, stmts) == NK_StatementsNode ? nt_arr(nt, stmts, "body", &n) : NULL;
  return b && n == 1 ? b[0] : -1;
}

/* the pattern argument of gsub / sub: a regexp literal with no options, or
   an ASCII String */
static int ct_pattern(const NodeTable *nt, CtEnv *e, int node, MvPat *pt) {
  memset(pt, 0, sizeof *pt);
  if (nt_kind(nt, node) == NK_RegularExpressionNode) {
    if (nt_regexp_opts(nt, node) & (NT_RE_IGNORE_CASE | NT_RE_EXTENDED | NT_RE_MULTI_LINE | NT_RE_ONCE)) return 0;
    const char *src = nt_str(nt, node, "unescaped");
    return src && mv_pat_regexp(src, src + strlen(src), pt);
  }
  Mv v;
  if (!ct_value(nt, e, node, &v) || v.k != MV_STR || !mv_ascii(v.s) || !v.s[0]) return 0;
  pt->lit = 1; pt->text = v.s; pt->tn = strlen(v.s);
  return 1;
}

/* Array#inspect and Hash#inspect call inspect on what they hold: the run
   relied on each class's inspect, which the program may have redefined */
static void ct_ran_inspect(CtEnv *e, Mv v) {
  if (ct_class_of(v)) ct_env_ran(e, ct_class_of(v), "inspect");
  for (int i = 0; (v.k == MV_ARR || v.k == MV_HASH) && i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) ct_ran_inspect(e, v.a[i]);
}

static int ct_named(const CtEnv *e, const CtVal *v, CtNamed *out);
static int ct_plain_operand(const NodeTable *nt, CtEnv *e, int node, CtVal *v);
static int ct_instance_of_named(CtEnv *e, const CtVal *v, const CtNamed *b);
/* the text of a String or Symbol's parts */
static int ct_parts(const NodeTable *nt, CtEnv *e, int node, MvBuf *b) {
  int pn = 0;
  const int *parts = nt_arr(nt, node, "parts", &pn);
  for (int i = 0; i < pn; i++) {
    NodeKind k = nt_kind(nt, parts[i]);
    if (k == NK_StringNode) {
      /* (a NUL in the bytes: Mv text ends at it, so the run does not
         follow such a String) */
      const char *t = nt_str(nt, parts[i], "content");
      if (t && strlen(t) != nt_str_len(nt, parts[i], "content")) return 0;
      mvb_puts(b, t ? t : "");
    }
    else if (k == NK_EmbeddedStatementsNode) {
      Mv v;
      int st = ct_single(nt, nt_ref(nt, parts[i], "statements"));
      CtVal cv;
      CtNamed cn;
      if (st >= 0 && ct_plain_operand(nt, e, st, &cv) && ct_named(e, &cv, &cn)) {   /* (a class: its name) */
        if (!e->self_class_plain(e->host, &cn, "to_s")) return 0;
        ct_env_ran(e, "Class", "to_s");
        mvb_puts(b, cn.name);
        continue;
      }
      if (st < 0 || !ct_value(nt, e, st, &v)) return 0;
      if (v.k == MV_HASH || v.k == MV_FLT) return 0;   /* (Hash#to_s is its inspect: not followed, nor a Float's) */
      if (v.k == MV_ARR) {
        if (!mv_inspect_exact(v)) return 0;
        ct_env_ran(e, "Array", "to_s");
        ct_ran_inspect(e, v);
        mv_inspect(v, b);
      }
      else {
        if (v.k != MV_STR && ct_class_of(v)) ct_env_ran(e, ct_class_of(v), "to_s");
        mv_to_s(v, b);
      }
    }
    else if (k == NK_InterpolatedStringNode) { if (!ct_parts(nt, e, parts[i], b)) return 0; }
    else return 0;
  }
  return 1;
}

/* is interpolated String `node` adjacent literals only ("a" "b") */
static int ct_literal_fold(const NodeTable *nt, int node) {
  int pn = 0;
  const int *parts = nt_arr(nt, node, "parts", &pn);
  for (int i = 0; i < pn; i++)
    if (nt_kind(nt, parts[i]) != NK_StringNode &&
        (nt_kind(nt, parts[i]) != NK_InterpolatedStringNode || !ct_literal_fold(nt, parts[i]))) return 0;
  return 1;
}

/* `Class.new(Constant)` without a block: a class of the evaluation's own */
static int ct_class_new(const NodeTable *nt, CtEnv *e, int call, CtVal *out) {
  int rv = nt_ref(nt, call, "receiver"), argc = 0;
  const int *av = ct_args(nt, call, &argc);
  if (rv < 0 || nt_kind(nt, rv) != NK_ConstantReadNode || !nt_name_is(nt, rv, SYM_CLASS_CLS) ||
      nt_ref(nt, call, "block") >= 0 || argc != 1) return 0;
  CtVal pv;
  if (!ct_eval(nt, e, av[0], &pv) || pv.k != CT_CONST) return 0;
  ct_env_ran(e, "Class", "new");
  e->cls = ct_grow(e->cls, &e->ccls, e->ncls + 1, sizeof *e->cls);
  e->cls[e->ncls].parent = pv.node;
  e->cls[e->ncls].name = NULL;
  memset(out, 0, sizeof *out);
  out->k = CT_CLASS; out->cls = e->ncls++;
  CtFx *f = ct_fx(e, CT_FX_CLASS_NEW, call);
  f->cls = out->cls;
  return 1;
}

/* is call `call` on self (no receiver, or `self`), a core method of it the
   frame lets run: macro mode only */
static int ct_self_core(const NodeTable *nt, CtEnv *e, int call, const char *name) {
  int rv = nt_ref(nt, call, "receiver");
  if (!(e->self_name && name && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && e->self_core(e->host, name))) return 0;
  ct_env_relied(e, name);
  return 1;
}

static int ct_run_macro_as(const NodeTable *nt, CtEnv *e, int call, int def, CtVal *value);

/* A macro on self called for its value (`kind` reading what `kind :box`
   kept): its frame runs, and must have no effect but its own locals'
   writes, which no statement of the call carries. A method taken is not
   such a write: its lookup may raise. Not known where an
   argument, or an instance variable its body may read, holds a String a
   statement left as written handed on (`s << "z"; ... if short?`) */
static int ct_macro_value(const NodeTable *nt, CtEnv *e, int call, int def, CtVal *out) {
  if (ct_decides_on_rstr(nt, e, nt_ref(nt, call, "arguments"))) return 0;
  for (int i = 0; i < e->nivar; i++) if (e->ivar[i].v.k == CT_VALUE && ct_mv_holds_rstr(e, e->ivar[i].v.mv)) return 0;
  int nfx = e->nfx, ok = ct_run_macro_as(nt, e, call, def, out) && !e->raised;
  e->raised = 0;
  for (int i = nfx; ok && i < e->nfx; i++) ok = e->fx[i].k == CT_FX_LOCAL && e->fx[i].val.k != CT_METHOD;
  while (e->nfx > nfx) ct_fx_clear(&e->fx[--e->nfx]);
  if (!ok) memset(out, 0, sizeof *out);
  return ok;
}

static int ct_truth(CtVal *out, int v) {
  memset(out, 0, sizeof *out);
  out->mv = mv_nil();
  out->mv.k = v ? MV_TRUE : MV_FALSE;
  return 1;
}
static int ct_cvar_set_here(const CtEnv *e, const char *name) {
  for (int i = 0; i < e->ncvs; i++) if (!strcmp(e->cvs[i], name)) return 1;
  return 0;
}
/* Is value v an instance of the core class or module that constant node cn names (*exact: of that class itself)? -1
   where the run does not know. */
static int ct_is_instance(const NodeTable *nt, CtEnv *e, Mv v, int cn, int eqq, int *exact) {
  static const char *const CLASSES[] = { "Array", "FalseClass", "Float", "Hash", "Integer", "Module", "NilClass", "Numeric", "Proc",
    "Range", "Regexp", "String", "Symbol", "Class", "TrueClass", NULL };
  const char *of = ct_class_of(v), *n = cn >= 0 && nt_kind(nt, cn) == NK_ConstantReadNode ? nt_str(nt, cn, "name") : NULL;
  if (!of || !n || !e->self_core_class || !e->self_core_class(e->host, cn, eqq)) return -1;
  /* (the run gave the class a constant of the name: `const_set(k, 1)`, k the name, or a text that holds it) */
  for (int i = 0; i < e->nfx; i++)
    if ((e->fx[i].k == CT_FX_CONST_SET && !strcmp(e->fx[i].name, n)) || (e->fx[i].k == CT_FX_EVAL && strstr(e->fx[i].name, n))) return -1;
  *exact = !strcmp(n, of);
  if (*exact || !strcmp(n, "Object") || !strcmp(n, "BasicObject")) return 1;
  if (!strcmp(n, "Numeric")) return v.k == MV_INT || v.k == MV_FLT;
  if (!strcmp(n, "Enumerable")) return v.k == MV_ARR || v.k == MV_HASH ? 1 : -1;   /* (a reopened class may include it) */
  if (!strcmp(n, "Comparable")) return v.k == MV_INT || v.k == MV_FLT || v.k == MV_STR || v.k == MV_SYM ? 1 : -1;
  for (int i = 0; CLASSES[i]; i++) if (!strcmp(n, CLASSES[i])) return 0;
  return -1;
}
/* the class whose === a core class's or module's constant node cn runs */
static const char *ct_eqq_owner(const NodeTable *nt, int cn) {
  const char *n = nt_str(nt, cn, "name");
  return n && (!strcmp(n, "Comparable") || !strcmp(n, "Enumerable")) ? "Module" : "Class";
}
/* the class variable name argument node spells, or NULL */
static const char *ct_cvar_name(const NodeTable *nt, CtEnv *e, int node, Mv *m) {
  if (!ct_value(nt, e, node, m) || (m->k != MV_STR && m->k != MV_SYM) || strlen(m->s) != m->slen ||
      m->slen < 3 || m->s[0] != '@' || m->s[1] != '@' || (m->s[2] >= '0' && m->s[2] <= '9')) return NULL;
  for (const char *p = m->s + 2; *p; p++)
    if (!(*p == '_' || (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))) return NULL;
  return m->s;
}
/* The calls CtEnv.more adds to those the evaluator answers: singleton_class?
   of the class whose body runs, block_given?, `caller_locations(..).first`,
   class_variable_defined? of a variable the run set, `/re/.match?(name)` and
   `v.nil?` of a hidden local's class. -1 for another call. */
static int ct_more_value(const NodeTable *nt, CtEnv *e, int call, const char *name, int rv, int argc, const int *av, CtVal *out) {
  int self = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
  if (nt_ref(nt, call, "block") >= 0 || argc < 0) return -1;
  if (self && argc == 0 && !strcmp(name, "singleton_class?")) return ct_self_core(nt, e, call, name) && ct_truth(out, 0);
  if (rv < 0 && argc == 0 && !strcmp(name, "block_given?"))
    return e->depth > 0 && ct_self_core(nt, e, call, name) && ct_truth(out, e->frames[e->frame].blk >= 0);
  if (self && argc == 1 && !strcmp(name, "class_variable_defined?")) {
    Mv m;
    const char *cv = ct_cvar_name(nt, e, av[0], &m);
    return cv && ct_self_core(nt, e, call, name) && ct_cvar_set_here(e, cv) && ct_truth(out, 1);
  }
  if (self) return -1;
  if (argc == 0 && !strcmp(name, "first") && nt_kind(nt, rv) == NK_CallNode && !strcmp(nt_str(nt, rv, "name"), "caller_locations")) {
    int ln = 0;
    const int *la = ct_args(nt, rv, &ln);
    if (!e->depth || nt_ref(nt, rv, "receiver") >= 0 || nt_ref(nt, rv, "block") >= 0 || ln < 1 || ln > 2) return 0;
    for (int i = 0; i < ln; i++) if (nt_kind(nt, la[i]) != NK_IntegerNode || nt_int(nt, la[i], "value", 0) != 1) return 0;
    if (!ct_self_core(nt, e, rv, "caller_locations")) return 0;
    ct_env_ran(e, "Array", "first");
    memset(out, 0, sizeof *out);
    out->k = CT_PLACE;
    out->node = e->frames[e->frame].call;
    return 1;
  }
  if (argc == 0 && !strcmp(name, "+@")) {
    CtVal r;
    if (!ct_eval(nt, e, rv, &r) || r.k != CT_VALUE || r.mv.k != MV_STR) return 0;
    ct_env_ran(e, "String", name);
    if (!r.mv.frozen) { *out = r; return 1; }
    memset(out, 0, sizeof *out);
    out->mv = mv_str(r.mv.s, r.mv.slen, MV_STR);
    out->mv.frozen = out->mv.lit = 0;
    return 1;
  }
  if (argc == 1 && !strcmp(name, "match?") && nt_kind(nt, rv) == NK_RegularExpressionNode) {
    Mv m;
    const char *src = nt_str(nt, rv, "unescaped");
    if (!src || (nt_regexp_opts(nt, rv) & (NT_RE_IGNORE_CASE | NT_RE_EXTENDED | NT_RE_MULTI_LINE | NT_RE_ONCE)) || !mv_ascii(src) ||
        !ct_value(nt, e, av[0], &m) || (m.k != MV_STR && m.k != MV_SYM) || !mv_ascii(m.s)) return 0;
    int hit = sp_re_literal_match(src, (int)strlen(src), 0, m.s, (int)strlen(m.s));
    if (hit < 0) return 0;
    ct_env_ran(e, "Regexp", name);
    return ct_truth(out, hit);
  }
  return -1;
}

/* The methods Array#name calls on the elements of r: a program's own would answer for them */
static void ct_ran_elements(CtEnv *e, Mv r, const char *name) {
  static const struct { const char *name, *calls[2]; } T[] = {
    { "flatten", { "to_ary", NULL } }, { "sort", { "<=>", NULL } }, { "uniq", { "hash", "eql?" } }, { "-", { "hash", "eql?" } },
    { "|", { "hash", "eql?" } }, { "union", { "hash", "eql?" } }, { "&", { "hash", "eql?" } } };
  for (size_t t = 0; t < sizeof T / sizeof T[0]; t++)
    for (int i = 0; !strcmp(T[t].name, name) && i < r.n; i++)
      for (int k = 0; k < 2; k++) {
        if (T[t].calls[k] && ct_class_of(r.a[i])) ct_env_ran(e, ct_class_of(r.a[i]), T[t].calls[k]);
        if (r.a[i].k == MV_ARR && T[t].calls[0][0] == 't' && !k) ct_ran_elements(e, r.a[i], name);
      }
}

/* Array m's elements, each beside its place from `from` on, as each_with_index and with_index hand them */
static Mv ct_with_index(Mv m, long long from) {
  Mv v = mv_nil();
  v.k = MV_ARR; v.n = m.n; v.a = sp_xcalloc((size_t)m.n + 1, sizeof(Mv));
  for (int i = 0; i < m.n; i++) {
    Mv p = mv_nil();
    p.k = MV_ARR; p.n = 2; p.a = sp_xcalloc(3, sizeof(Mv));
    p.a[0] = m.a[i];
    p.a[1] = mv_nil(); p.a[1].k = MV_INT; p.a[1].i = from + i;
    v.a[i] = p;
  }
  return v;
}
/* the required parameters of block blk, which takes no other kind, into *n; NULL for another block */
static const int *ct_block_params(const NodeTable *nt, int blk, int *n) {
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1, m = 0;
  static const char *const kinds[] = { "optionals", "posts", "keywords" }, *const rests[] = { "rest", "keyword_rest", "block" };
  *n = 0;
  for (int i = 0; ps >= 0 && i < 3; i++) { nt_arr(nt, ps, kinds[i], &m); if (m || nt_ref(nt, ps, rests[i]) >= 0) return NULL; }
  if (bp >= 0) { m = 0; nt_arr(nt, bp, "locals", &m); if (m) return NULL; }
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", n) : NULL;
  for (int i = 0; req && i < *n; i++) if (nt_kind(nt, req[i]) != NK_RequiredParameterNode || !nt_str(nt, req[i], "name")) return NULL;
  return *n && *n <= 8 ? req : NULL;
}

/* `list.map { |x| expr }` and its kin, on an Array or a Hash the run knows and with a block (or `&:name`) of one
   expression it evaluates for every element, which does nothing but answer. The statement's own effect is what its
   caller does with the value. 0 for another call. */
enum { CT_MAP, CT_FLAT_MAP, CT_FILTER_MAP, CT_SELECT, CT_REJECT, CT_FIND, CT_ANY, CT_ALL, CT_NONE, CT_TO_H, CT_T_VALUES, CT_T_KEYS };
static int ct_block_op(const char *name) {
  static const struct { const char *name; int op; } T[] = { { "map", CT_MAP }, { "collect", CT_MAP }, { "flat_map", CT_FLAT_MAP },
    { "filter_map", CT_FILTER_MAP }, { "select", CT_SELECT }, { "filter", CT_SELECT }, { "reject", CT_REJECT }, { "find", CT_FIND },
    { "detect", CT_FIND }, { "any?", CT_ANY }, { "all?", CT_ALL }, { "none?", CT_NONE }, { "to_h", CT_TO_H },
    { "transform_values", CT_T_VALUES }, { "transform_keys", CT_T_KEYS } };
  for (size_t i = 0; name && i < sizeof T / sizeof T[0]; i++) if (!strcmp(T[i].name, name)) return T[i].op;
  return -1;
}
static int ct_block_value(const NodeTable *nt, CtEnv *e, int call, const char *name, int rv, CtVal *out) {
  int op = ct_block_op(name), blk = nt_ref(nt, call, "block"), body = -1, rn = 0, indexed = 0;
  const int *req = NULL;
  CtVal rval;
  /* (`list.each_with_index.map { |x, i| }` and `list.map.with_index { |x, i| }`) */
  if (rv >= 0 && nt_kind(nt, rv) == NK_CallNode && nt_ref(nt, rv, "block") < 0 && nt_ref(nt, rv, "arguments") < 0 && nt_ref(nt, rv, "receiver") >= 0) {
    const char *in = nt_str(nt, rv, "name");
    if (in && op >= 0 && !strcmp(in, "each_with_index")) indexed = 1;
    else if (in && !strcmp(name, "with_index") && ct_block_op(in) >= 0 && ct_block_op(in) <= CT_REJECT) { indexed = 2; op = ct_block_op(in); }
    if (indexed) {
      ct_env_ran(e, "Array", in);
      ct_env_ran(e, "Enumerator", name);
      rv = nt_ref(nt, rv, "receiver");
    }
  }
  if (op < 0 || !e->self_macro || ct_decides_on_rstr(nt, e, rv) || !ct_eval(nt, e, rv, &rval) || rval.k != CT_VALUE ||
      (rval.mv.k != MV_ARR && (rval.mv.k != MV_HASH || indexed)) || rval.mv.n > 64 || mv_holds_ref(rval.mv)) return 0;
  int hash = rval.mv.k == MV_HASH;
  if ((op == CT_T_VALUES || op == CT_T_KEYS) && !hash) return 0;
  const char *sym = NULL;
  if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int x = nt_ref(nt, blk, "expression");
    sym = x >= 0 && nt_kind(nt, x) == NK_SymbolNode ? nt_str(nt, x, "value") : NULL;
    if (!sym || indexed) return 0;
  }
  else {
    req = ct_block_params(nt, blk, &rn);
    body = ct_single(nt, nt_ref(nt, blk, "body"));
    if (!req || body < 0) return 0;
  }
  const Mv src = rval.mv;
  Mv a = src, v = mv_nil();
  if (indexed) a = ct_with_index(src, 0);
  if (hash && op != CT_T_VALUES && op != CT_T_KEYS && !mv_call("to_a", src, 0, mv_nil(), &a)) return 0;
  if (a.k == MV_HASH && !mv_call(op == CT_T_VALUES ? "values" : "keys", src, 0, mv_nil(), &a)) return 0;
  int cap = a.n, ok = 1, shared = rval.shared || rval.tmp != 0, nloc0 = e->nloc, yields = e->yields, done = 0, had[8] = { 0 };
  v.k = MV_ARR; v.a = sp_xcalloc((size_t)cap + 1, sizeof(Mv));
  CtLocal sv[8];
  for (int k = 0; k < rn; k++) {
    CtLocal *o = ct_local(e, nt_str(nt, req[k], "name"));
    if (o) { sv[k] = *o; had[k] = 1; }
  }
  Mv found = mv_nil();
  if (op == CT_ANY || op == CT_ALL || op == CT_NONE) found.k = op == CT_ANY ? MV_FALSE : MV_TRUE;
  e->yields = 0;
  if (req) e->blk++;
  for (int i = 0; ok && !done && i < a.n; i++) {
    CtVal y;
    Mv el = a.a[i];
    memset(&y, 0, sizeof y);
    ok = ct_step(e);
    if (!ok) break;
    if (sym) {
      ok = mv_call(sym, el, 0, mv_nil(), &y.mv) && ct_class_of(el);
      if (ok) { ct_env_ran(e, ct_class_of(el), sym); ct_ran_inspect(e, el); if (el.k == MV_ARR) ct_ran_elements(e, el, sym); }
    }
    else {
      /* (several parameters take an Array apart; another value is asked for to_ary) */
      if (rn > 1 && el.k != MV_ARR && ct_class_of(el)) ct_env_ran(e, ct_class_of(el), "to_ary");
      for (int k = 0; ok && k < rn; k++) {
        CtVal x;
        memset(&x, 0, sizeof x);
        x.mv = rn == 1 ? el : el.k == MV_ARR ? (k < el.n ? el.a[k] : mv_nil()) : k ? mv_nil() : el;
        x.shared = shared && (x.mv.k == MV_ARR || x.mv.k == MV_HASH || (x.mv.k == MV_STR && !x.mv.frozen));
        ok = ct_env_set(e, nt_str(nt, req[k], "name"), x);
      }
      ok = ok && ct_eval(nt, e, body, &y) && y.k == CT_VALUE && y.mv.k != MV_REF && y.mv.k != MV_UNDEF && !y.tmp;
    }
    if (!ok) break;
    shared |= y.shared;
    /* (the element a select, reject or find takes: with_index's is the list's own, a pair's the pair) */
    Mv keep = indexed == 2 ? src.a[i] : el;
    int t = mv_truthy(y.mv);
    if (op == CT_FIND) { if (t) { found = keep; done = 1; } continue; }
    if (op == CT_ANY || op == CT_ALL || op == CT_NONE) {
      if (t == (op != CT_ALL)) { found.k = op == CT_ANY ? MV_TRUE : MV_FALSE; done = 1; }
      continue;
    }
    if (op == CT_SELECT || op == CT_REJECT) { if (t == (op == CT_SELECT)) v.a[v.n++] = keep; continue; }
    if (op == CT_FILTER_MAP && !t) continue;
    if (op == CT_TO_H && (y.mv.k != MV_ARR || y.mv.n != 2)) { ok = 0; break; }
    int many = op == CT_FLAT_MAP && y.mv.k == MV_ARR;
    if (op == CT_FLAT_MAP && !many && ct_class_of(y.mv)) ct_env_ran(e, ct_class_of(y.mv), "to_ary");
    if (v.n + (many ? y.mv.n : 1) > cap) {
      cap = 2 * cap + (many ? y.mv.n : 1);
      v.a = sp_xrealloc(v.a, sizeof(Mv) * (size_t)(cap + 1));
    }
    for (int k = 0; k < (many ? y.mv.n : 1); k++) v.a[v.n++] = many ? y.mv.a[k] : y.mv;
  }
  if (req) e->blk--;
  e->yields = yields;
  for (int k = 0; k < rn; k++) if (had[k]) *ct_local(e, nt_str(nt, req[k], "name")) = sv[k];
  ct_drop_locals(e, nloc0);
  if (!ok) return 0;
  /* a Hash of the pairs taken, or of the keys and values made: a key a Hash literal would not take is not followed */
  if (op == CT_TO_H || op == CT_T_VALUES || op == CT_T_KEYS || (hash && (op == CT_SELECT || op == CT_REJECT))) {
    Mv h = mv_hash(v.n);
    h.n = 0;
    for (int i = 0; i < v.n; i++) {
      Mv k = op == CT_T_VALUES ? src.a[2 * i] : op == CT_T_KEYS ? v.a[i] : v.a[i].a[0];
      Mv x = op == CT_T_VALUES ? v.a[i] : op == CT_T_KEYS ? src.a[2 * i + 1] : v.a[i].a[1];
      if (k.k == MV_ARR || k.k == MV_HASH || k.k == MV_FLT || (k.k == MV_STR && !(k.lit && k.frozen))) return 0;
      int at = 0;
      while (at < h.n && !mv_eq(h.a[2 * at], k)) at++;
      if (at == h.n) { h.a[2 * at] = k; h.n++; }
      h.a[2 * at + 1] = x;
    }
    v = h;
  }
  if (!indexed) ct_env_ran(e, hash ? "Hash" : "Array", name);
  else if (indexed == 1) ct_env_ran(e, "Array", "each");
  memset(out, 0, sizeof *out);
  out->mv = op >= CT_FIND && op <= CT_NONE ? found : v;
  out->shared = out->mv.k == MV_STR ? shared && !out->mv.frozen : shared && (out->mv.k == MV_ARR || out->mv.k == MV_HASH) && (op == CT_FIND || mv_holds_mutable(out->mv));
  return 1;
}

/* Is node id a value read and nothing more: a literal, a local, an instance variable, or an Array of them? */
static int ct_only_reads(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  int n = 0;
  const int *el = k == NK_ArrayNode ? nt_arr(nt, id, "elements", &n) : k == NK_ArgumentsNode ? nt_arr(nt, id, "arguments", &n) : NULL;
  for (int i = 0; i < n; i++) if (!ct_only_reads(nt, el[i])) return 0;
  return el || id < 0 || k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_SelfNode || k == NK_IntegerNode ||
         k == NK_FloatNode || k == NK_SymbolNode || k == NK_StringNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode || k == NK_ArrayNode;
}
/* The value an argument of a store hands on: `Array(x)`, Kernel's, may be x itself */
static int ct_store_arg(const NodeTable *nt, CtEnv *e, int id) {
  const char *an = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int n = 0;
  if (!an || strcmp(an, "Array") || nt_ref(nt, id, "receiver") >= 0 || nt_ref(nt, id, "block") >= 0 || !ct_self_core(nt, e, id, an)) return id;
  const int *av = nt_call_args(nt, id, &n);
  return n == 1 ? av[0] : id;
}
/* The instance variable `@table ||= {}` (or `[]`) writes; NULL for another node or another value */
static const char *ct_empty_or_write(const NodeTable *nt, int id) {
  if (nt_kind(nt, id) != NK_InstanceVariableOrWriteNode) return NULL;
  int v = nt_ref(nt, id, "value"), en = 0;
  if (nt_kind(nt, v) != NK_HashNode && nt_kind(nt, v) != NK_ArrayNode) return NULL;
  nt_arr(nt, v, "elements", &en);
  return en ? NULL : nt_str(nt, id, "name");
}
/* a Symbol or String node's text, NULL for any other */
static const char *ct_word_text(const NodeTable *nt, int id) {
  NodeKind k = id >= 0 ? nt_kind(nt, id) : NK_NilNode;
  return k == NK_SymbolNode ? nt_str(nt, id, "value") : k == NK_StringNode ? nt_str(nt, id, "content") : NULL;
}
/* Is node id a constant's read, where every write of a constant of its name in the program gives it an Array or a Hash
   written there (`LIST = []`, `TABLE = Hash.new { ... }`)? */
static int ct_const_container(const NodeTable *nt, int id) {
  const char *nm = nt_kind(nt, id) == NK_ConstantReadNode ? nt_str(nt, id, "name") : NULL;
  static const NodeKind others[] = { NK_ConstantOrWriteNode, NK_ConstantAndWriteNode, NK_ConstantOperatorWriteNode, NK_ConstantTargetNode,
                                     NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathAndWriteNode,
                                     NK_ConstantPathOperatorWriteNode, NK_ConstantPathTargetNode };
  int found = 0;
  if (!nm) return 0;
  /* (a constant of the name written in any other way, or by a const_set, may be the one read) */
  for (size_t q = 0; q < sizeof others / sizeof *others; q++)
    NT_FOREACH_KIND(nt, others[q], w) {
      int t = nt_ref(nt, w, "target");
      const char *wn = nt_str(nt, t >= 0 ? t : w, "name");
      if (!wn || !strcmp(wn, nm)) return 0;
    }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    int n = 0;
    const char *mk = nt_str(nt, k, "name");
    const int *av = mk && !strcmp(mk, "const_set") ? nt_call_args(nt, k, &n) : NULL;
    const char *wn = n > 0 ? ct_word_text(nt, av[0]) : NULL;
    if (n > 0 && wn && !strcmp(wn, nm)) return 0;
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    const char *wn = nt_str(nt, w, "name");
    if (!wn || strcmp(wn, nm)) continue;
    int v = nt_ref(nt, w, "value"), rv = nt_kind(nt, v) == NK_CallNode ? nt_ref(nt, v, "receiver") : -1;
    const char *cn = nt_kind(nt, rv) == NK_ConstantReadNode ? nt_str(nt, rv, "name") : NULL, *mn = cn ? nt_str(nt, v, "name") : NULL;
    if (nt_kind(nt, v) != NK_ArrayNode && nt_kind(nt, v) != NK_HashNode &&
        !(mn && !strcmp(mn, "new") && (!strcmp(cn, "Array") || !strcmp(cn, "Hash")))) return 0;
    found = 1;
  }
  return found;
}
/* Is holder nm (CtEnv.esc) a constant, not an instance variable or a local? */
static int ct_const_word(const char *nm) { return nm[0] != '@' && nm[0] != '_' && !(nm[0] >= 'a' && nm[0] <= 'z'); }
/* The stores ct_store_only takes: they change their receiver alone, and define nothing whatever it is */
static int ct_plain_store(const char *nm) {
  static const char *const S[] = { "<<", "[]=", "push", "append", "unshift", "concat", "store", "merge!", "update", NULL };
  for (int i = 0; nm && S[i]; i++) if (strcmp(S[i], nm) == 0) return 1;
  return 0;
}
/* Is def d a statement of the body of a class the program names itself, no builtin one's? */
static int ct_def_of_own_class(const NodeTable *nt, int d) {
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    int n = 0, body = nt_ref(nt, k, "body"), cp = nt_ref(nt, k, "constant_path");
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (b[i] == d) return nt_kind(nt, cp) == NK_ConstantReadNode && !is_builtin_class_name(nt_str(nt, cp, "name"));
  }
  return 0;
}
/* May the program have a method nm of its own: is it a def's name, an alias's, or one a call that makes methods names?
   With `core`, one that an object of a builtin class may have. */
static int ct_program_names_method(const NodeTable *nt, const char *nm, int core) {
  static const char *const makers[] = { "alias_method", "define_method", "define_singleton_method", "attr_reader", "attr_accessor",
                                        "attr", "def_delegator", "def_delegators", "def_instance_delegator", "def_instance_delegators", NULL };
  NT_FOREACH_KIND(nt, NK_DefNode, d) { const char *dn = nt_str(nt, d, "name"); if (dn && !strcmp(dn, nm) && !(core && ct_def_of_own_class(nt, d))) return 1; }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, a) {
    const char *an = ct_word_text(nt, nt_ref(nt, a, "new_name"));
    if (!an || !strcmp(an, nm)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *mk = nt_str(nt, k, "name");
    if (!mk || !str_in(mk, makers)) continue;
    int n = 0;
    const int *av = nt_call_args(nt, k, &n);
    for (int i = 0; i < n; i++) { const char *an = ct_word_text(nt, av[i]); if (an && !strcmp(an, nm)) return 1; }
  }
  return 0;
}
/* May store nm run a method of the program's own on an argument, which may do anything: one that gives the Array, Hash
   or String it adds (`list.concat(x)`, `table.update(x)`, `text << x`), or a key's hash or eql? (`table[x] = 1`)? With
   `core`, an argument of a builtin class. */
static int ct_store_converts(const NodeTable *nt, const char *nm, int core) {
  int text = !strcmp(nm, "concat") || !strcmp(nm, "<<"), hash = !strcmp(nm, "merge!") || !strcmp(nm, "update");
  if ((hash || !strcmp(nm, "[]=") || !strcmp(nm, "store")) &&
      (ct_program_names_method(nt, "hash", core) || ct_program_names_method(nt, "eql?", core))) return 1;
  int at = !strcmp(nm, "[]=");   /* (`list[x] = 1` asks x for to_int, `list[0, 1] = x` for to_ary) */
  if (!text && !hash && !at) return 0;
  return ct_program_names_method(nt, "method_missing", core) || ct_program_names_method(nt, "respond_to_missing?", core) ||
         ct_program_names_method(nt, hash ? "to_hash" : at ? "to_int" : "to_str", core) ||
         ((at || !strcmp(nm, "concat")) && ct_program_names_method(nt, "to_ary", core));
}
/* ...and may Kernel's Array(x), which asks x for to_ary and to_a, Enumerable's of its each? */
static int ct_array_converts(const NodeTable *nt, int core) {
  static const char *const asked[] = { "to_ary", "to_a", "each", "method_missing", "respond_to_missing?", NULL };
  for (int i = 0; asked[i]; i++) if (ct_program_names_method(nt, asked[i], core)) return 1;
  return 0;
}
/* Is node v a literal of a class that has store nm: an Array for push, a Hash for update, either for []=? */
static int ct_literal_stores(const NodeTable *nt, int v, const char *nm) {
  static const char *const hash[] = { "store", "merge!", "update", NULL };
  NodeKind k = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
  return !strcmp(nm, "[]=") ? k == NK_ArrayNode || k == NK_HashNode : k == (str_in(nm, hash) ? NK_HashNode : NK_ArrayNode);
}
/* Does holder iv, an instance variable or a constant, hold an object of a class that has store nm whatever wrote it: is
   each write of the name in the program one of such a literal, and may no writer method or instance_variable_set write
   it? (ct_const_container has asked a constant's other writes.) */
static int ct_holder_stores(const NodeTable *nt, const char *iv, const char *nm) {
  static const char *const writers[] = { "attr_accessor", "attr_writer", "attr", NULL };
  static const NodeKind writes[] = { NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode, NK_ConstantWriteNode,
                                     NK_InstanceVariableAndWriteNode, NK_InstanceVariableOperatorWriteNode, NK_InstanceVariableTargetNode };
  int found = 0;
  for (size_t q = 0; q < sizeof writes / sizeof *writes; q++)
    NT_FOREACH_KIND(nt, writes[q], w) {
      const char *wn = nt_str(nt, w, "name");
      if (!wn || strcmp(wn, iv)) continue;
      if (q > 2 || !ct_literal_stores(nt, nt_ref(nt, w, "value"), nm)) return 0;
      found = 1;
    }
  if (iv[0] != '@') return found;
  NT_FOREACH_KIND(nt, NK_CallNode, k) {
    const char *mk = nt_str(nt, k, "name");
    if (mk && !strcmp(mk, "instance_variable_set")) return 0;
    if (!mk || !str_in(mk, writers)) continue;
    int n = 0;
    const int *av = nt_call_args(nt, k, &n);
    for (int i = 0; i < n; i++) { const char *an = ct_word_text(nt, av[i]); if (!an || !strcmp(an, iv + 1)) return 0; }
  }
  return found;
}
/* Is statement stmt a store into an object self holds and nothing more (`@seen << name`, `(@seen ||= []) << name`,
   `table[name] = Array(to)`)? The holder's name: the instance variable written there, or the one a macro's method
   answers that does nothing else (`def self.table = (@table ||= {})`, an attr_reader's), or a constant
   (`LIST << names`), where the program writes no method of the store's name. NULL for any other. */
static const char *ct_store_holder(const NodeTable *nt, CtEnv *e, int stmt) {
  if (nt_kind(nt, stmt) != NK_CallNode || nt_ref(nt, stmt, "block") >= 0) return NULL;
  const char *nm = nt_str(nt, stmt, "name"), *rn;
  int rv = nt_ref(nt, stmt, "receiver"), n = 0, def;
  if (!ct_plain_store(nm) || rv < 0) return NULL;
  if (ct_program_names_method(nt, nm, 0) || ct_store_converts(nt, nm, 1)) return NULL;
  const int *av = nt_call_args(nt, stmt, &n);
  int asks = ct_store_converts(nt, nm, 0);
  for (int i = 0; i < n; i++) {
    Mv g;
    int a = nt_kind(nt, av[i]) == NK_SplatNode ? nt_ref(nt, av[i], "expression") : av[i], in = ct_store_arg(nt, e, a);
    if (in != a && ct_array_converts(nt, 1)) return NULL;
    /* (an object the run holds without knowing it may be one of that class) */
    if ((asks || (in != a && ct_array_converts(nt, 0))) && (!ct_value(nt, e, in, &g) || mv_holds_ref(g))) return NULL;
    Mv m;
    /* (`all.push(*names)`, of an Array the run knows) */
    if (a != av[i] ? !ct_value(nt, e, a, &m) || m.k != MV_ARR || !ct_only_reads(nt, a) : !ct_only_reads(nt, in)) return NULL;
  }
  if (nt_kind(nt, rv) == NK_InstanceVariableReadNode || ct_const_container(nt, rv)) return nt_str(nt, rv, "name");
  int in = rv;
  while (in >= 0 && nt_kind(nt, in) == NK_ParenthesesNode) in = ct_single(nt, nt_ref(nt, in, "body"));
  if (ct_empty_or_write(nt, in)) return ct_empty_or_write(nt, in);
  rn = nt_kind(nt, rv) == NK_CallNode && e->self_macro ? nt_str(nt, rv, "name") : NULL;
  if (!rn || nt_ref(nt, rv, "receiver") >= 0 || nt_ref(nt, rv, "arguments") >= 0 || nt_ref(nt, rv, "block") >= 0) return NULL;
  if ((def = e->self_macro(e->host, rn)) < 0)
    return e->self_reader && e->self_reader(e->host, rn) &&
           snprintf(e->store_iv, sizeof e->store_iv, "@%s", rn) < (int)sizeof e->store_iv ? e->store_iv : NULL;
  int one = ct_single(nt, nt_ref(nt, def, "body"));
  while (one >= 0 && nt_kind(nt, one) == NK_ParenthesesNode) one = ct_single(nt, nt_ref(nt, one, "body"));
  if (one >= 0 && nt_kind(nt, one) == NK_InstanceVariableOrWriteNode) return ct_empty_or_write(nt, one);
  return one >= 0 && nt_kind(nt, one) == NK_InstanceVariableReadNode ? nt_str(nt, one, "name") : NULL;
}
/* ...and one whose holder answers the store itself, not by a method_missing of the program's */
static const char *ct_store_only(const NodeTable *nt, CtEnv *e, int stmt) {
  const char *held = ct_store_holder(nt, e, stmt);
  return held && ct_program_names_method(nt, "method_missing", 0) && !ct_holder_stores(nt, held, nt_str(nt, stmt, "name")) ? NULL : held;
}
/* Is node id a value read, or a String of values read (`"#{name} #{type}"`)? */
static int ct_only_prints(const NodeTable *nt, int id) {
  int n = 0;
  if (nt_kind(nt, id) == NK_EmbeddedStatementsNode) return ct_only_reads(nt, ct_single(nt, nt_ref(nt, id, "statements")));
  if (nt_kind(nt, id) != NK_InterpolatedStringNode) return ct_only_reads(nt, id);
  const int *p = nt_arr(nt, id, "parts", &n);
  for (int i = 0; i < n; i++) if (!ct_only_prints(nt, p[i])) return 0;
  return 1;
}
/* Is statement stmt Kernel's puts, print or p of values read, in a program with no method of its own that writing one
   out calls (to_s and its like)? */
static int ct_output_only(const NodeTable *nt, CtEnv *e, int stmt) {
  static const char *const asked[] = { "to_s", "inspect", "to_ary", "to_str", "write", "method_missing", "respond_to_missing?", NULL };
  const char *nm = nt_kind(nt, stmt) == NK_CallNode ? nt_str(nt, stmt, "name") : NULL;
  int n = 0;
  if (!is_stmt_output_name(nm) || nt_ref(nt, stmt, "receiver") >= 0 || nt_ref(nt, stmt, "block") >= 0 || !ct_self_core(nt, e, stmt, nm)) return 0;
  const int *av = nt_call_args(nt, stmt, &n);
  for (int i = 0; i < n; i++) if (!ct_only_prints(nt, av[i])) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, d) if (str_in(nt_str(nt, d, "name"), asked)) return 0;
  return 1;
}
/* May effect f of a run, a statement left as written, define a method? */
int ct_fx_may_define(const NodeTable *nt, CtEnv *e, const CtFx *f) {
  return f->k != CT_FX_RESIDUAL || !(ct_store_only(nt, e, f->site) || ct_output_only(nt, e, f->site));
}

/* `__method__`, and what tells a value's class: `v.is_a?(Symbol)`, `Symbol === v`. -1 for another call. */
static int ct_class_value(const NodeTable *nt, CtEnv *e, int call, const char *name, int rv, int argc, const int *av, CtVal *out) {
  int self = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
  if (rv < 0 && argc == 0 && !strcmp(name, "__method__")) {   /* the macro's own name, an alias's call too */
    const char *dn = e->depth > 0 && e->frames[e->frame].def >= 0 ? nt_str(nt, e->frames[e->frame].def, "name") : NULL;
    if (!dn || !ct_self_core(nt, e, call, name)) return 0;
    memset(out, 0, sizeof *out);
    out->mv = mv_str(dn, strlen(dn), MV_SYM);
    return 1;
  }
  if (self) return -1;
  int isa = !strcmp(name, "is_a?") || !strcmp(name, "kind_of?"), inst = !strcmp(name, "instance_of?");
  int eqq = !strcmp(name, "===") && nt_kind(nt, rv) == NK_ConstantReadNode;
  if (argc == 1 && (isa || inst || eqq)) {
    Mv v;
    int exact = 0, is = ct_value(nt, e, eqq ? av[0] : rv, &v) ? ct_is_instance(nt, e, v, eqq ? rv : av[0], eqq, &exact) : -1;
    if (is < 0) return eqq ? -1 : 0;
    ct_env_ran(e, eqq ? ct_eqq_owner(nt, rv) : ct_class_of(v), name);
    return ct_truth(out, inst ? exact : is);
  }
  return -1;
}

/* The class or module v is, one a constant names (an argument's, `field :a, Integer`): 0 for another value */
static int ct_named(const CtEnv *e, const CtVal *v, CtNamed *out) {
  int ref = v->k == CT_VALUE && v->mv.k == MV_REF, tmp = v->k == CT_CODE ? v->tmp : ref && v->mv.i < 0 ? (int)-v->mv.i : 0;
  int node = v->k == CT_CONST ? v->node : ref && v->mv.i > 0 ? (int)v->mv.i : -1;
  if (!e->self_macro || !e->self_class) return 0;
  for (int i = e->nfx - 1; tmp && i >= 0; i--) if (e->fx[i].k == CT_FX_CODE && e->fx[i].cls == tmp) { node = e->fx[i].block; break; }
  return node >= 0 && e->self_class(e->host, node, out);
}
/* Is node a reader's call on a local, with a literal argument at most (`types.first`, `opts[:type]`)? */
static int ct_plain_read(const NodeTable *nt, int node) {
  int n = 0, r = nt_kind(nt, node) == NK_CallNode ? nt_ref(nt, node, "receiver") : -1;
  if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode || nt_ref(nt, node, "block") >= 0) return 0;
  const int *a = ct_args(nt, node, &n);
  return !n || (n == 1 && (nt_kind(nt, a[0]) == NK_SymbolNode || nt_kind(nt, a[0]) == NK_IntegerNode || nt_kind(nt, a[0]) == NK_StringNode));
}
/* The value of node, a read of a constant or a local or a literal, whose evaluation runs nothing: 0 for another node */
static int ct_plain_operand(const NodeTable *nt, CtEnv *e, int node, CtVal *v) {
  NodeKind k = nt_kind(nt, node);
  return (nt_is_const_ref_kind(k) || k == NK_LocalVariableReadNode || k == NK_SymbolNode || k == NK_StringNode || k == NK_IntegerNode ||
          k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode || ct_plain_read(nt, node)) && ct_eval(nt, e, node, v);
}
/* Is value v, of which the run knows its class or that it is a class itself, an instance of class b: 1, 0, or -1 */
static int ct_instance_of_named(CtEnv *e, const CtVal *v, const CtNamed *b) {
  CtNamed a = { -1, NULL };
  if (ct_named(e, v, &a)) {
    static const char *const above[] = { "Class", "Module", "Object", "BasicObject", "Kernel" };
    for (int i = 0; b->cls < 0 && i < 5; i++) if (!strcmp(above[i], b->name)) return i || !a.mod;
    return b->cls < 0 && !b->mod ? 0 : -1;   /* (a module may be mixed into Class) */
  }
  a = (CtNamed){ -1, v->k == CT_VALUE ? ct_class_of(v->mv) : NULL };
  return a.name ? e->self_class_below(e->host, &a, b) : -1;
}
/* A call that asks a class about itself or another value (`type == Integer`, `type <= Numeric`, `type.name`,
   `[Integer, Float].include?(type)`), or a known value about its class (`v.is_a?(Hash)`): -1 for another call */
static int ct_class_asked(const NodeTable *nt, CtEnv *e, const char *name, int rv, int argc, const int *av, CtVal *out) {
  CtVal r, a;
  CtNamed rn, an;
  int in = !strcmp(name, "include?") || !strcmp(name, "member?"), n = 0;
  static const char *const asks[] = { "==", "!=", "===", "<", "<=", ">", ">=", "equal?", "eql?", "is_a?", "kind_of?", "include?", "member?",
                                      "nil?", "!", "name", "to_s", "inspect", NULL };
  int known = 0;
  for (int i = 0; asks[i] && !known; i++) known = !strcmp(asks[i], name);
  if (!known || !e->self_macro || !e->self_class || argc < 0 || argc > 1) return -1;
  int lit = nt_kind(nt, rv) == NK_ArrayNode;
  if (in && argc == 1 && (lit || nt_kind(nt, rv) == NK_LocalVariableReadNode)) {
    CtVal l;
    const int *el = lit ? nt_arr(nt, rv, "elements", &n) : NULL;
    int some = 0, hit = 0;
    if (!lit && (!ct_eval(nt, e, rv, &l) || l.k != CT_VALUE || l.stale || l.mv.k != MV_ARR)) return -1;
    if (!lit) n = l.mv.n;
    if (!ct_plain_operand(nt, e, av[0], &a)) return -1;
    int ak = ct_named(e, &a, &an);
    if (!ak && (a.k != CT_VALUE || !ct_class_of(a.mv))) return -1;
    for (int i = 0; i < n; i++) {
      if (!lit) { memset(&r, 0, sizeof r); r.mv = l.mv.a[i]; }
      else if (!ct_plain_operand(nt, e, el[i], &r)) return -1;
      int rk = ct_named(e, &r, &rn);
      if (!rk && (r.k != CT_VALUE || r.mv.k == MV_REF)) return -1;
      if (rk && !e->self_class_plain(e->host, &rn, "==")) return -1;
      some |= rk;
      hit |= rk && ak ? rn.cls == an.cls && !strcmp(rn.name, an.name) : !rk && !ak && mv_eq(r.mv, a.mv);
    }
    if (!some && !ak) return -1;   /* (values alone: the Array's own way) */
    ct_env_ran(e, "Array", name);
    ct_env_ran(e, "Class", "==");
    return ct_truth(out, hit);
  }
  if (!ct_plain_operand(nt, e, rv, &r)) return -1;
  int rk = ct_named(e, &r, &rn), ak = argc && ct_plain_operand(nt, e, av[0], &a) ? ct_named(e, &a, &an) ? 1 : 0 : -1;
  if (!rk) {
    int isa = !strcmp(name, "is_a?") || !strcmp(name, "kind_of?");
    if (ak != 1 || r.k != CT_VALUE || r.stale || !ct_class_of(r.mv)) return -1;
    if (isa) {
      int is = ct_instance_of_named(e, &r, &an);
      if (is < 0) return -1;   /* (ct_class_value may tell) */
      ct_env_ran(e, ct_class_of(r.mv), name);
      return ct_truth(out, is);
    }
    int ne = !strcmp(name, "!=");
    if (!ne && strcmp(name, "==") && strcmp(name, "equal?") && strcmp(name, "eql?")) return -1;
    ct_env_ran(e, ct_class_of(r.mv), name);
    if (ne) ct_env_ran(e, ct_class_of(r.mv), "==");
    return ct_truth(out, ne);
  }
  if (!e->self_class_plain(e->host, &rn, name)) return 0;
  ct_env_ran(e, "Class", name);
  if (!argc) {
    if (!strcmp(name, "nil?") || !strcmp(name, "!")) return ct_truth(out, 0);
    if (strcmp(name, "name") && strcmp(name, "to_s") && strcmp(name, "inspect")) return -1;
    if (!e->self_class_plain(e->host, &rn, "inspect") || !e->self_class_plain(e->host, &rn, "to_s")) return 0;
    memset(out, 0, sizeof *out);
    out->mv = mv_str(rn.name, strlen(rn.name), MV_STR);
    out->mv.frozen = is_class_name_name(name);
    return 1;
  }
  if (ak < 0 || (!ak && (a.k != CT_VALUE || !ct_class_of(a.mv)))) return -1;
  int same = ak && rn.cls == an.cls && !strcmp(rn.name, an.name);
  if (!strcmp(name, "==") || !strcmp(name, "equal?") || !strcmp(name, "eql?")) return ct_truth(out, same);
  if (!strcmp(name, "!=")) {
    ct_env_ran(e, "Class", "==");
    return e->self_class_plain(e->host, &rn, "==") && ct_truth(out, !same);
  }
  if (!strcmp(name, "===")) {
    int is = ct_instance_of_named(e, &a, &rn);
    return is >= 0 && ct_truth(out, is);
  }
  if (!ak) return 0;
  if (!strcmp(name, "is_a?") || !strcmp(name, "kind_of?")) {
    int is = ct_instance_of_named(e, &r, &an);
    return is >= 0 && ct_truth(out, is);
  }
  int lt = name[0] == '<', le = name[1] == '=' && !name[2];
  if ((!lt && name[0] != '>') || (name[1] && !le)) return -1;   /* (a pair that is not related answers nil) */
  int up = e->self_class_below(e->host, lt ? &rn : &an, lt ? &an : &rn), down = e->self_class_below(e->host, lt ? &an : &rn, lt ? &rn : &an);
  if (up < 0 || down < 0) return 0;
  if (!up && !down) { memset(out, 0, sizeof *out); out->mv = mv_nil(); return 1; }
  return ct_truth(out, same ? le : up);
}

static int ct_eval_call(const NodeTable *nt, CtEnv *e, int call, CtVal *out) {
  const char *name = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver"), argc = 0;
  const int *av = ct_args(nt, call, &argc);
  if (e->self_macro && name && nt_ref(nt, call, "block") < 0 && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode)) {
    int def = e->self_macro(e->host, name);
    if (def >= 0) {
      ct_env_relied(e, name);
      return ct_macro_value(nt, e, call, def, out);
    }
  }
  if (name && nt_ref(nt, call, "block") < 0) {
    int k = rv >= 0 ? ct_class_asked(nt, e, name, rv, argc, av, out) : -1;
    if (k < 0) k = ct_class_value(nt, e, call, name, rv, argc, av, out);
    if (k >= 0) return k;
  }
  if (e->more && name) {
    int k = ct_more_value(nt, e, call, name, rv, argc, av, out);
    if (k >= 0) return k;
  }
  /* respond_to?(:name) of self, asked before a definition (`unless respond_to?(:registry)`): what the run has
     defined so far, and what the class answered before the call. Code left as written, or a text, may define it */
  if (name && argc == 1 && !strcmp(name, "respond_to?") && e->self_responds && nt_ref(nt, call, "block") < 0 &&
      ct_self_core(nt, e, call, name)) {
    Mv m;
    if (!ct_value(nt, e, av[0], &m) || (m.k != MV_SYM && m.k != MV_STR)) return 0;
    for (int i = e->nfx - 1; i >= 0; i--) {
      const CtFx *f = &e->fx[i];
      if (f->k == CT_FX_DEFINE_METHOD && f->sg == 1 && !strcmp(f->name, m.s)) return ct_truth(out, 1);
      if (f->on && !strcmp(f->name, m.s)) return 0;   /* (a module self may extend) */
      if ((f->k == CT_FX_RESIDUAL && ct_fx_may_define(nt, e, f)) || f->k == CT_FX_EVAL || (f->k == CT_FX_CODE && !f->names && !f->nfold) ||
          (f->k == CT_FX_ATTR && f->sg)) return 0;
    }
    int r = e->self_responds(e->host, m.s);
    return r >= 0 && ct_truth(out, r);
  }
  /* method_defined?(:name) of self (`attr_reader n unless method_defined?(n)`), in the same way; with false, of the
     class's own methods */
  if (name && (argc == 1 || (argc == 2 && nt_kind(nt, av[1]) == NK_FalseNode)) && !strcmp(name, "method_defined?") && e->self_method_defined && nt_ref(nt, call, "block") < 0 &&
      ct_self_core(nt, e, call, name)) {
    Mv m;
    if (!ct_value(nt, e, av[0], &m) || (m.k != MV_SYM && m.k != MV_STR)) return 0;
    for (int i = e->nfx - 1; i >= 0; i--) {
      const CtFx *f = &e->fx[i];
      if ((f->k == CT_FX_RESIDUAL && ct_fx_may_define(nt, e, f)) || f->k == CT_FX_EVAL || (f->k == CT_FX_CODE && !f->names && !f->nfold)) return 0;
      if (f->under) return 0;
      if (f->on && !strcmp(f->name, m.s)) return 0;   /* (a module self may include) */
      if (f->sg || (f->k != CT_FX_DEFINE_METHOD && f->k != CT_FX_ATTR)) continue;
      /* (a name a visibility word or an alias takes: not told here) */
      if (f->k == CT_FX_ATTR && !is_attr_reader_family(f->name) && !is_attr_writer_family(f->name)) {
        for (int k = 0; k < f->nattrs; k++) if (!strcmp(f->attrs[k], m.s)) return 0;
        continue;
      }
      if (f->k == CT_FX_DEFINE_METHOD) { if (!strcmp(f->name, m.s)) return ct_truth(out, 1); continue; }
      for (int k = 0; k < f->nattrs; k++) {
        size_t l = strlen(f->attrs[k]);
        if (is_attr_reader_family(f->name) && !strcmp(f->attrs[k], m.s)) return ct_truth(out, 1);
        if (is_attr_writer_family(f->name) && !strncmp(f->attrs[k], m.s, l) && !strcmp(m.s + l, "=")) return ct_truth(out, 1);
      }
    }
    int r = e->self_method_defined(e->host, m.s, argc == 1);
    return r >= 0 && ct_truth(out, r);
  }
  /* the frame's class's name, which Module#name answers frozen */
  if (name && argc == 0 && nt_ref(nt, call, "block") < 0 && is_name_reader(name) && ct_self_core(nt, e, call, name)) {
    memset(out, 0, sizeof *out);
    out->mv = mv_str(e->self_name, strlen(e->self_name), MV_STR);
    out->mv.frozen = is_class_name_name(name);
    return 1;
  }
  /* Kernel#Array of an Array is that Array (ActionCable's `Array(identifiers).each`) */
  if (name && argc == 1 && !strcmp(name, "Array") && nt_ref(nt, call, "block") < 0 && ct_self_core(nt, e, call, name)) {
    CtVal a;
    if (!ct_eval(nt, e, av[0], &a) || a.k != CT_VALUE || a.mv.k == MV_REF || a.mv.k == MV_UNDEF || a.mv.k == MV_HASH) return 0;
    ct_env_ran(e, "Kernel", name);
    if (a.mv.k != MV_ARR) {   /* (of nil an empty one, of another value one that holds it: it answers no to_ary nor to_a) */
      Mv v = mv_nil();
      v.k = MV_ARR; v.a = sp_xcalloc(2, sizeof(Mv));
      if (a.mv.k != MV_NIL) {
        v.a[v.n++] = a.mv;
        if (!ct_class_of(a.mv)) return 0;
        ct_env_ran(e, ct_class_of(a.mv), "to_ary");
        ct_env_ran(e, ct_class_of(a.mv), "to_a");
      }
      a.shared = (a.shared || a.tmp) && mv_holds_mutable(v);
      a.tmp = 0;
      a.mv = v;
    }
    *out = a;
    return 1;
  }
  if (name && rv >= 0 && nt_kind(nt, rv) != NK_SelfNode && argc == 0 && nt_ref(nt, call, "block") >= 0)
    return ct_block_value(nt, e, call, name, rv, out);
  if (!name || rv < 0 || nt_kind(nt, rv) == NK_SelfNode || argc < 0 || nt_ref(nt, call, "block") >= 0) return 0;
  /* an entry of a Hash local whose Arrays and Hashes a statement left as
     written may have changed (CtVal.inner): one that is none of them, or
     its absence, answers as the run knows it */
  if (argc == 1 && nt_kind(nt, rv) == NK_LocalVariableReadNode && nt_str(nt, rv, "name")) {
    static const char *const R[] = { "[]", "fetch", "key?", "has_key?", "include?", "member?", NULL };
    int reader = 0;
    for (int i = 0; R[i] && !reader; i++) reader = !strcmp(name, R[i]);
    CtVal *lv = reader && nt_int(nt, rv, "depth", 0) <= e->blk ? ct_lookup(e, nt_str(nt, rv, "name")) : NULL;
    if (lv && lv->k == CT_VALUE && lv->stale && lv->inner && lv->mv.k == MV_HASH && !(e->more && ct_mv_holds_rstr(e, lv->mv))) {
      Mv key, val;
      if (!ct_value(nt, e, av[0], &key) || key.k == MV_ARR || key.k == MV_HASH || key.k == MV_UNDEF) return 0;
      int found = mv_hash_get(lv->mv, key, &val);
      memset(out, 0, sizeof *out);
      if (!strcmp(name, "[]") || !strcmp(name, "fetch")) {
        if (!found) { if (!strcmp(name, "fetch")) return 0; out->mv = mv_nil(); }
        else if (val.k == MV_ARR || val.k == MV_HASH || val.k == MV_UNDEF || val.k == MV_REF || (val.k == MV_STR && !val.frozen)) return 0;
        else out->mv = val;
      }
      else { memset(&out->mv, 0, sizeof out->mv); out->mv.k = found ? MV_TRUE : MV_FALSE; }
      ct_env_ran(e, "Hash", name);
      return 1;
    }
  }
  if (is_new_name(name)) return ct_class_new(nt, e, call, out);
  CtVal rval, aval;
  memset(out, 0, sizeof *out);
  if (!ct_eval(nt, e, rv, &rval) || rval.k != CT_VALUE || rval.mv.k == MV_REF) return 0;
  Mv r = rval.mv;
  if (argc == 2 && is_substitution(name) && r.k == MV_STR && mv_ascii(r.s)) {
    MvPat pt; Mv rep;
    if (!ct_pattern(nt, e, av[0], &pt) || !ct_value(nt, e, av[1], &rep) || rep.k != MV_STR) return 0;
    ct_env_ran(e, "String", name);
    return mv_sub(r, &pt, rep.s, name[0] == 'g', &out->mv);
  }
  /* `opts.fetch(:key, default)`: the default where the Hash holds no such key, both arguments' values taken */
  if (argc == 2 && r.k == MV_HASH && !strcmp(name, "fetch")) {
    CtVal d;
    Mv key;
    if (!ct_value(nt, e, av[0], &key) || mv_holds_ref(key) || !ct_eval(nt, e, av[1], &d) || !ct_holdable(e, &d)) return 0;
    ct_env_ran(e, "Hash", name);
    if (!mv_hash_get(r, key, &out->mv)) { *out = d; return 1; }
    if ((rval.shared || rval.tmp) && (out->mv.k == MV_ARR || out->mv.k == MV_HASH || (out->mv.k == MV_STR && !out->mv.frozen))) out->shared = 1;
    return 1;
  }
  memset(&aval, 0, sizeof aval);
  if (argc > 1 || (argc == 1 && (!ct_eval(nt, e, av[0], &aval) || aval.k != CT_VALUE || aval.mv.k == MV_REF))) return 0;
  if ((r.k == MV_ARR || r.k == MV_HASH) && is_freeze_name(name) && (rval.tmp || rval.shared) && !r.frozen) return 0;
  if (!mv_call(name, r, argc, aval.mv, &out->mv)) return 0;
  if ((r.k == MV_STR && !strcmp(name, "to_s")) || (r.k == MV_HASH && !strcmp(name, "to_h")) || (r.k == MV_ARR && !strcmp(name, "to_a")) ||
      ((r.k == MV_ARR || r.k == MV_HASH) && is_freeze_name(name))) {
    out->tmp = rval.tmp;
    out->shared = rval.shared;
  }
  else if ((r.k == MV_ARR || r.k == MV_HASH) &&
           (out->mv.k == MV_ARR || out->mv.k == MV_HASH || (out->mv.k == MV_STR && !out->mv.frozen))) {
    int elem = !strcmp(name, "first") || !strcmp(name, "last") || !strcmp(name, "[]") || !strcmp(name, "fetch");
    if (elem && argc == 1 && out->mv.k == MV_ARR && is_endpoint_first(name)) elem = 0;   /* (`first(n)` is a new Array) */
    if (elem && (rval.shared || rval.tmp)) out->shared = 1;
    else if (!elem && mv_holds_mutable(out->mv) && (rval.shared || rval.tmp || (argc == 1 && (aval.shared || aval.tmp))))
      out->shared = 1;
  }
  if ((r.k == MV_ARR || r.k == MV_HASH) && (!strcmp(name, "inspect") || !strcmp(name, "to_s") || !strcmp(name, "join")))
    ct_ran_inspect(e, r);   /* (what it holds is inspected too) */
  if (r.k == MV_ARR) ct_ran_elements(e, r, name);
  if ((r.k == MV_ARR || r.k == MV_HASH) && is_freeze_name(name)) ct_mark_frozen(nt, e, rv);
  if (ct_class_of(r)) ct_env_ran(e, ct_class_of(r), name);
  return 1;
}

/* The value a condition tests: a class is true */
static int ct_test(const NodeTable *nt, CtEnv *e, int node, Mv *out) {
  CtVal v;
  if (!ct_eval(nt, e, node, &v)) return 0;
  if (v.k == CT_VALUE && v.mv.k != MV_REF) { *out = v.mv; return 1; }
  *out = mv_nil();
  out->k = MV_TRUE;
  return ct_named(e, &v, &(CtNamed){0});
}

int ct_eval(const NodeTable *nt, CtEnv *e, int node, CtVal *out) {
  memset(out, 0, sizeof *out);
  if (node < 0) { out->mv = mv_nil(); return 1; }
  /* (a read its maker marks as answering one object wherever the class
     body reads it: that object, its value not known) */
  if (nt_int(nt, node, "ct_ref", 0)) { out->mv.k = MV_REF; out->mv.i = node; return 1; }
  switch (nt_kind(nt, node)) {
  case NK_NilNode: out->mv = mv_nil(); return 1;
  case NK_TrueNode: out->mv = mv_nil(); out->mv.k = MV_TRUE; return 1;
  case NK_FalseNode: out->mv = mv_nil(); out->mv.k = MV_FALSE; return 1;
  case NK_IntegerNode:
    if (nt_str(nt, node, "bigval")) return 0;   /* a Bignum */
    out->mv = mv_nil(); out->mv.k = MV_INT; out->mv.i = nt_int(nt, node, "value", 0);
    return 1;
  case NK_FloatNode: {
    const char *t = nt_content(nt, node);
    if (!t || !*t) return 0;
    out->mv = mv_str(t, strlen(t), MV_FLT);
    return 1;
  }
  case NK_StringNode: case NK_SymbolNode: {
    int str = nt_kind(nt, node) == NK_StringNode;
    const char *t = nt_str(nt, node, str ? "content" : "value");
    if (!t || strlen(t) != nt_str_len(nt, node, str ? "content" : "value")) return 0;   /* (a NUL: ct_parts) */
    out->mv = mv_str(t, strlen(t), str ? MV_STR : MV_SYM);
    /* a frozen literal is the literal of its bytes; an unfrozen one (the
       file's pragma off) a new String each time it runs */
    out->mv.frozen = out->mv.lit = str && nt_int(nt, node, "fzl", 0) != 0;
    return 1;
  }
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode: {
    MvBuf b = {0};
    int ok = ct_parts(nt, e, node, &b);
    if (ok) out->mv = mv_str(b.p ? b.p : "", b.len, nt_kind(nt, node) == NK_InterpolatedStringNode ? MV_STR : MV_SYM);
    free(b.p);
    /* adjacent literals ("a" "b") are one literal, frozen as a literal is */
    if (ok && nt_kind(nt, node) == NK_InterpolatedStringNode && ct_literal_fold(nt, node))
      out->mv.frozen = out->mv.lit = nt_int(nt, node, "fzl", 0) != 0;
    return ok;
  }
  case NK_ArrayNode: {
    int en = 0, any_shared = 0;
    const int *el = nt_arr(nt, node, "elements", &en);
    out->mv = mv_nil(); out->mv.k = MV_ARR; out->mv.n = en;
    out->mv.a = sp_xcalloc((size_t)en + 1, sizeof(Mv));
    for (int i = 0; i < en; i++) {
      CtVal ev;
      if (nt_kind(nt, el[i]) == NK_SplatNode || !ct_eval(nt, e, el[i], &ev) || !ct_holdable(e, &ev)) return 0;
      out->mv.a[i] = ev.mv;
      any_shared |= ev.shared || ev.tmp != 0;
    }
    if (any_shared && mv_holds_mutable(out->mv)) out->shared = 1;
    return 1;
  }
  /* a Hash literal of keys the evaluator compares (nil, true, false, an
     Integer, a Symbol, a frozen String literal) and values it knows; a
     repeated key keeps its first place and its last value, as CRuby's does */
  case NK_HashNode: {
    int en = 0, any_shared = 0;
    const int *el = nt_arr(nt, node, "elements", &en);
    out->mv = mv_hash(en); out->mv.n = 0;
    for (int i = 0; i < en; i++) {
      Mv k; CtVal vv;
      if (nt_kind(nt, el[i]) != NK_AssocNode || !ct_value(nt, e, nt_ref(nt, el[i], "key"), &k) ||
          !ct_eval(nt, e, nt_ref(nt, el[i], "value"), &vv) || !ct_holdable(e, &vv) ||
          k.k == MV_ARR || k.k == MV_HASH || k.k == MV_UNDEF || k.k == MV_FLT || (k.k == MV_STR && !(k.lit && k.frozen)))
        return 0;
      int at = out->mv.n;
      for (int j = 0; j < out->mv.n; j++) if (mv_eq(out->mv.a[2 * j], k)) at = j;
      if (at == out->mv.n) out->mv.n++;
      out->mv.a[2 * at] = k; out->mv.a[2 * at + 1] = vv.mv;
      any_shared |= vv.shared || vv.tmp != 0;
    }
    if (any_shared && mv_holds_mutable(out->mv)) out->shared = 1;
    return 1;
  }
  case NK_ConstantReadNode: case NK_ConstantPathNode: {
    Mv cv;
    if (e->self_const && e->self_const(e->host, node, &cv)) {   /* (a value the constant holds: one object) */
      /* (one a method a send of a computed name ran may have changed since: ct_residual_opaque) */
      if (e->opaque && (cv.k == MV_ARR || cv.k == MV_HASH || (cv.k == MV_STR && !cv.frozen))) return 0;
      if (e->more && ct_mv_holds_rstr(e, cv)) return 0;
      out->mv = cv; out->shared = 1;
      return 1;
    }
    out->k = CT_CONST; out->node = node;
    return 1;
  }
  case NK_LocalVariableReadNode: {
    const char *nm = nt_str(nt, node, "name");
    CtVal *v = nm && nt_int(nt, node, "depth", 0) <= e->blk ? ct_lookup(e, nm) : NULL;
    if (!v || v->stale || (e->more && v->k == CT_VALUE && ct_mv_holds_rstr(e, v->mv))) return 0;
    *out = *v;
    return 1;
  }
  case NK_ParenthesesNode: {
    int b = nt_ref(nt, node, "body");
    if (b >= 0 && nt_kind(nt, b) == NK_StatementsNode) b = ct_single(nt, b);
    return b >= 0 && ct_eval(nt, e, b, out);
  }
  case NK_AndNode: case NK_OrNode: {
    CtVal lv;
    if (ct_decides_on_rstr(nt, e, nt_ref(nt, node, "left")) || !ct_eval(nt, e, nt_ref(nt, node, "left"), &lv) ||
        ((lv.k != CT_VALUE || lv.mv.k == MV_REF) && !ct_named(e, &lv, &(CtNamed){0}))) return 0;
    if (lv.k != CT_VALUE || lv.mv.k == MV_REF) {   /* (a class is true) */
      if (nt_kind(nt, node) == NK_AndNode) return ct_eval(nt, e, nt_ref(nt, node, "right"), out);
      *out = lv;
      return 1;
    }
    if ((nt_kind(nt, node) == NK_AndNode) != mv_truthy(lv.mv)) { *out = lv; return 1; }
    return ct_eval(nt, e, nt_ref(nt, node, "right"), out);
  }
  case NK_IfNode: {
    /* `c ? a : b`, and an if whose arms are one expression each */
    Mv pv;
    if (ct_decides_on_rstr(nt, e, nt_ref(nt, node, "predicate")) || !ct_test(nt, e, nt_ref(nt, node, "predicate"), &pv)) return 0;
    int arm = nt_ref(nt, node, "statements");
    if (!mv_truthy(pv)) {
      int el = nt_ref(nt, node, "subsequent");
      if (el < 0) { out->mv = mv_nil(); return 1; }
      if (nt_kind(nt, el) != NK_ElseNode) return ct_eval(nt, e, el, out);
      arm = nt_ref(nt, el, "statements");
    }
    if (arm < 0) { out->mv = mv_nil(); return 1; }
    int one = ct_single(nt, arm);
    return one >= 0 && ct_eval(nt, e, one, out);
  }
  case NK_CallNode: return ct_eval_call(nt, e, node, out);
  case NK_YieldNode: {
    /* the call's block, run once more: its value is a hidden local's */
    int blk = e->depth ? e->frames[e->frame].blk : -1;
    if (!e->more || !e->yields || blk < 0 || nt_ref(nt, node, "arguments") >= 0) return 0;
    CtFx *f = ct_fx(e, CT_FX_CODE, node);
    f->block = blk;
    f->cls = ++e->ntmp;
    out->k = CT_CODE; out->tmp = f->cls; out->node = -1;
    ct_ivars_open(e);
    return 1;
  }
  case NK_InstanceVariableReadNode: {
    /* self's, in a macro's frame: as the class body and the run left it */
    if (!e->self_name) return 0;
    const CtLocal *l = ct_ivar(e, nt_str(nt, node, "name"));
    if (l ? (l->v.k == CT_VALUE && (l->v.mv.k == MV_UNDEF || (e->more && ct_mv_holds_rstr(e, l->v.mv)))) : e->ivar_open) return 0;
    e->ivar_used = e->nfx;
    if (l) *out = l->v;
    else out->mv = mv_nil();
    return 1;
  }
  case NK_DefinedNode: {
    /* defined?(@x) of self's, in a macro's frame */
    int v = nt_ref(nt, node, "value");
    if (!e->self_name || v < 0 || nt_kind(nt, v) != NK_InstanceVariableReadNode) return 0;
    const CtLocal *l = ct_ivar(e, nt_str(nt, v, "name"));
    /* (one a run forgot may have been removed there, as the read path declines it) */
    if (l ? l->v.k == CT_VALUE && l->v.mv.k == MV_UNDEF : e->ivar_open) return 0;
    e->ivar_used = e->nfx;
    out->mv = l ? mv_str("instance-variable", 17, MV_STR) : mv_nil();
    if (l) out->mv.frozen = 1;
    return 1;
  }
  default: return 0;
  }
}

/* does `when` value w match v */
static int ct_when_matches(const NodeTable *nt, CtEnv *e, int w, const CtVal *pv, int *hit) {
  CtVal cv;
  CtNamed cn;
  int cls = pv->k != CT_VALUE;
  if (ct_plain_operand(nt, e, w, &cv) && ct_named(e, &cv, &cn)) {   /* (`when Integer`: is the value one?) */
    int is = ct_instance_of_named(e, pv, &cn);
    if (is >= 0 && e->self_class_plain(e->host, &cn, "===")) {
      ct_env_ran(e, "Class", "===");
      *hit = is;
      return 1;
    }
    if (cls) return 0;
  }
  if (cls) {
    if (!ct_value(nt, e, w, &cv.mv) || (cv.mv.k != MV_INT && cv.mv.k != MV_STR && cv.mv.k != MV_SYM && cv.mv.k != MV_NIL && cv.mv.k != MV_TRUE && cv.mv.k != MV_FALSE)) return 0;
    ct_env_ran(e, ct_class_of(cv.mv), "===");
    *hit = 0;
    return 1;
  }
  Mv v = pv->mv;
  int exact, isa = ct_is_instance(nt, e, v, w, 1, &exact);
  if (isa >= 0) { ct_env_ran(e, ct_eqq_owner(nt, w), "==="); *hit = isa; return 1; }
  if (mv_holds_float(v)) return 0;
  if (nt_kind(nt, w) == NK_RangeNode) {
    Mv lo, hi;
    int l = nt_ref(nt, w, "left"), r = nt_ref(nt, w, "right");
    if (l < 0 || r < 0 || !ct_value(nt, e, l, &lo) || !ct_value(nt, e, r, &hi) || lo.k != MV_INT || hi.k != MV_INT) return 0;
    ct_env_ran(e, "Range", "===");
    *hit = v.k == MV_INT && v.i >= lo.i && (nt_range_excl(nt, w) ? v.i < hi.i : v.i <= hi.i);
    return 1;
  }
  Mv wv;
  if (!ct_value(nt, e, w, &wv) || (wv.k != MV_INT && wv.k != MV_STR && wv.k != MV_SYM && wv.k != MV_NIL &&
                                   !(e->self_macro && (wv.k == MV_TRUE || wv.k == MV_FALSE)))) return 0;
  ct_env_ran(e, ct_class_of(wv), "===");
  *hit = mv_eq(v, wv);
  return 1;
}

/* a name attr_* accepts: an identifier, without ? ! or = (CRuby's
   NameError otherwise) */
static int ct_attr_name(const char *s) {
  size_t n = s ? strlen(s) : 0;
  return n && mv_sym_plain(s) && !strchr("?!=", s[n - 1]);
}

/* is rv self's singleton class: `singleton_class` on self, Kernel's, or
   `(class << self; self; end)`, which desugar_singleton_body_self spells
   `(class << self; end; self.singleton_class)` */
static int ct_self_singleton(const NodeTable *nt, CtEnv *e, int rv) {
  int bn = 0;
  const int *bb = NULL;
  switch (nt_kind(nt, rv)) {
  case NK_CallNode:
    return nt_name_is(nt, rv, SYM_SINGLETON_CLASS) && nt_ref(nt, rv, "arguments") < 0 &&
           nt_ref(nt, rv, "block") < 0 && ct_self_core(nt, e, rv, nt_str(nt, rv, "name"));
  case NK_SingletonClassNode:
    return nt_kind(nt, nt_ref(nt, rv, "expression")) == NK_SelfNode && nt_kind(nt, ct_single(nt, nt_ref(nt, rv, "body"))) == NK_SelfNode;
  case NK_ParenthesesNode:
    if (nt_kind(nt, nt_ref(nt, rv, "body")) == NK_StatementsNode) bb = nt_arr(nt, nt_ref(nt, rv, "body"), "body", &bn);
    for (int i = 0; i + 1 < bn; i++) {   /* an empty `class << self; end` before it runs nothing */
      int sb = nt_ref(nt, bb[i], "body"), sn = 0;
      if (sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode) nt_arr(nt, sb, "body", &sn);
      if (nt_kind(nt, bb[i]) != NK_SingletonClassNode || nt_kind(nt, nt_ref(nt, bb[i], "expression")) != NK_SelfNode ||
          (sb >= 0 && (nt_kind(nt, sb) != NK_StatementsNode || sn))) return 0;
    }
    return bn > 0 && ct_self_singleton(nt, e, bb[bn - 1]);
  default: return 0;
  }
}

enum { CT_ARGS = 16, CT_MACRO_DEPTH = 16, CT_STEPS_MAX = 4096 };

static int ct_step(CtEnv *e) {
  if (!e->self_name) return 1;
  if (++e->steps <= CT_STEPS_MAX) return 1;
  e->dead = 1;
  return 0;
}

/* The values of call `call`'s arguments in the caller's frame: the
   positional ones into pv (*np), a trailing keyword hash's into kn / kv
   (*nk), CT_ARGS of each at most. 0 for one not known, or of another kind
   (a splat, `**`, a block argument, a repeated key) */
/* argument node's value into *v. With CtEnv.more, one of the class body's
   call that the run does not know, or that is an object two class variables
   may share, is a hidden local's, written where the call stands */
static int ct_arg_value(const NodeTable *nt, CtEnv *e, int node, CtVal *v) {
  int eval_ok = ct_eval(nt, e, node, v);
  int known = eval_ok && v->k == CT_VALUE, stays = eval_ok && ct_const_stays(e, v);
  if (!e->more) return known || stays;
  if (known && (v->mv.k != MV_ARR && v->mv.k != MV_HASH && v->mv.k != MV_REF && (v->mv.k != MV_STR || (v->mv.frozen && v->mv.lit)))) return 1;
  if (e->depth) return eval_ok && (v->k == CT_VALUE || v->k == CT_CODE || v->k == CT_PLACE || stays);
  if (!known) {
    int cls = eval_ok && ct_named(e, v, &(CtNamed){0});   /* (a class's name: its read runs nothing) */
    int read = stays ? v->node : -1;
    memset(v, 0, sizeof *v); v->k = CT_CODE; v->node = read;
    if (!stays && !cls) ct_ivars_open(e);
  }
  CtFx *f = ct_fx(e, CT_FX_CODE, node);
  f->block = node;
  f->cls = v->tmp = ++e->ntmp;
  f->names = known || stays;
  return 1;
}
static int ct_call_values(const NodeTable *nt, CtEnv *e, int call, CtVal *pv, int *np, const char **kn, CtVal *kv, int *nk) {
  int ac; const int *av = nt_call_args(nt, call, &ac);
  *np = *nk = 0;
  for (int i = 0; i < ac; i++) {
    NodeKind k = nt_kind(nt, av[i]);
    if (k == NK_KeywordHashNode && i == ac - 1) {
      int en = 0;
      const int *el = nt_arr(nt, av[i], "elements", &en);
      for (int j = 0; j < en; j++) {
        int key = nt_kind(nt, el[j]) == NK_AssocNode ? nt_ref(nt, el[j], "key") : -1;
        const char *kname = nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
        if (!kname || strlen(kname) != nt_str_len(nt, key, "value")) return 0;   /* (a NUL: ct_parts) */
        if (*nk >= CT_ARGS || !ct_arg_value(nt, e, nt_ref(nt, el[j], "value"), &kv[*nk])) return 0;
        for (int q = 0; q < *nk; q++) if (strcmp(kn[q], kname) == 0) return 0;
        kn[(*nk)++] = kname;
      }
      continue;
    }
    if (k == NK_SplatNode) {   /* (`*syms`: the Array's entries) */
      Mv m;
      if (!ct_value(nt, e, nt_ref(nt, av[i], "expression"), &m) || m.k != MV_ARR || *np + m.n > CT_ARGS) return 0;
      for (int j = 0; j < m.n; j++) { memset(&pv[*np], 0, sizeof *pv); pv[*np].shared = 1; pv[(*np)++].mv = m.a[j]; }
      continue;
    }
    if (nt_is_nonpos_arg_kind(k) || *np >= CT_ARGS ||
        !ct_arg_value(nt, e, av[i], &pv[*np])) return 0;
    (*np)++;
  }
  return 1;
}

/* ...a bare super's: the parameters of the def that runs, as they stand, a rest's elements and a `**rest`'s pairs apart */
static int ct_zsuper_values(const NodeTable *nt, CtEnv *e, CtVal *pv, int *np, const char **kn, CtVal *kv, int *nk) {
  static const char *const arrs[] = { "requireds", "optionals", "rest", "keywords", "keyword_rest" };
  int ps = nt_ref(nt, e->frames[e->frame].def, "parameters"), posts = 0;
  *np = *nk = 0;
  if (ps < 0) return 1;
  nt_arr(nt, ps, "posts", &posts);
  if (posts) return 0;
  for (int a = 0; a < 5; a++) {
    int one = a == 2 || a == 4 ? nt_ref(nt, ps, arrs[a]) : -1, n = one >= 0;
    const int *v = a == 2 || a == 4 ? &one : nt_arr(nt, ps, arrs[a], &n);
    for (int i = 0; i < n; i++) {
      const char *nm = nt_str(nt, v[i], "name");
      const CtVal *x = nm ? ct_lookup(e, nm) : NULL;
      if (!x || x->stale || (x->k != CT_VALUE && a != 0 && a != 1 && a != 3) || x->k == CT_BLOCK) return 0;
      if (a == 2) {
        if (x->mv.k != MV_ARR || *np + x->mv.n > CT_ARGS) return 0;
        for (int j = 0; j < x->mv.n; j++) { memset(&pv[*np], 0, sizeof *pv); pv[*np].shared = 1; pv[(*np)++].mv = x->mv.a[j]; }
      }
      else if (a == 4) {
        if (x->mv.k != MV_HASH || *nk + x->mv.n > CT_ARGS) return 0;
        for (int j = 0; j < x->mv.n; j++) {
          if (x->mv.a[2 * j].k != MV_SYM) return 0;
          memset(&kv[*nk], 0, sizeof *kv);
          kv[*nk].shared = 1; kv[*nk].mv = x->mv.a[2 * j + 1];
          kn[(*nk)++] = x->mv.a[2 * j].s;
        }
      }
      else if (a == 3) { if (*nk >= CT_ARGS) return 0; kn[*nk] = nm; kv[(*nk)++] = *x; }
      else { if (*np >= CT_ARGS) return 0; pv[(*np)++] = *x; }
    }
  }
  return 1;
}

/* Bind def's parameters in the running frame, as CRuby does: required
   ones, then optional ones (a default evaluated in the frame, after the
   parameters before it), then keywords (a required one must be passed, and
   every key passed must be one); a rest takes the positionals left over as
   an Array, each a value the evaluator knows (`def forward(*names, to:)`);
   a `**kwargs` takes the keywords left over as a Hash of Symbols; a `&block`
   is nil, as the call passes none (the callers see to that). 0 for a
   parameter of another kind (post, an anonymous `*`, `**` or `&`, `**nil`,
   `...`) or a call it does not take. */
/* A parameter bound to an Array or a Hash: the statements the caller keeps
   may read the object, which the call's statements then write once, where
   the macro's own local writes are written (ct_promote). A local effect at
   the parameter's node, which ct_fx_stmt spells as a literal of its values. */
/* does a local of the frame running (other than `except`) or an instance
   variable of self the run knows share an Array or Hash with m */
static int ct_held(const CtEnv *e, Mv m, const char *except) {
  if (m.k != MV_ARR && m.k != MV_HASH) return 0;
  for (int i = 0; i < e->nloc; i++)
    if (e->loc[i].v.k == CT_VALUE && !(except && strcmp(e->loc[i].name, except) == 0) && mv_shares(e->loc[i].v.mv, m)) return 1;
  for (int i = 0; i < e->nivar; i++) if (e->ivar[i].v.k == CT_VALUE && mv_shares(e->ivar[i].v.mv, m)) return 1;
  return 0;
}

/* does value m hold String object str, itself or inside an Array or Hash
   (past a depth or a number of containers, it may) */
static int ct_mv_has_str(Mv m, const char *str, int depth, int *budget) {
  if (m.k == MV_STR) return m.s == str;
  if (m.k != MV_ARR && m.k != MV_HASH) return 0;
  if (depth > 16 || --*budget < 0) return 1;
  int n = m.k == MV_HASH ? 2 * m.n : m.n;
  for (int i = 0; i < n; i++) if (ct_mv_has_str(m.a[i], str, depth + 1, budget)) return 1;
  return 0;
}
/* does a local of the frame running (other than `except`) or an instance
   variable of self the run knows hold String object str, itself or in a
   container */
static int ct_str_held(const CtEnv *e, const char *str, const char *except) {
  for (int i = 0; i < e->nloc; i++) {
    int budget = 4096;
    if (e->loc[i].v.k == CT_VALUE && !(except && strcmp(e->loc[i].name, except) == 0) &&
        ct_mv_has_str(e->loc[i].v.mv, str, 0, &budget)) return 1;
  }
  for (int i = 0; i < e->nivar; i++) {
    int budget = 4096;
    if (e->ivar[i].v.k == CT_VALUE && ct_mv_has_str(e->ivar[i].v.mv, str, 0, &budget)) return 1;
  }
  return 0;
}
/* does anything but a local itself hold String object str: an instance
   variable of self, or an Array or Hash a local or one of those holds
   (`n = @tag`, `n = o[0]`) */
static int ct_str_held_outside(const CtEnv *e, const char *str) {
  for (int i = 0; i < e->nloc + e->nivar; i++) {
    const CtVal *v = i < e->nloc ? &e->loc[i].v : &e->ivar[i - e->nloc].v;
    int budget = 4096;
    if (v->k == CT_VALUE && (i >= e->nloc || v->mv.k != MV_STR) && ct_mv_has_str(v->mv, str, 0, &budget)) return 1;
  }
  return 0;
}
/* is v a String the caller holds too: one object, which a fresh literal of
   its bytes would not be */
static int ct_val_str_held(const CtEnv *e, CtVal v) {
  return v.k == CT_VALUE && v.mv.k == MV_STR && ct_str_held(e, v.mv.s, NULL);
}

static void ct_param_holder(CtEnv *e, int param, const char *name, CtVal v) {
  /* (a String no one else holds, one the caller made for the call
     (`attribute("#{name}_id")`): the statements the caller keeps write it
     afresh, as ct_local_made writes a String local, `+"bytes"` -- bytes
     with no NUL, which the literal would end at) */
  if (e->self_macro && v.k == CT_VALUE && v.mv.k == MV_STR && !v.mv.frozen && !v.shared && strlen(v.mv.s) == v.mv.slen &&
      !ct_str_held(e, v.mv.s, name)) {
    CtFx *f = ct_fx(e, CT_FX_LOCAL, param);
    f->name = ct_strdup(name);
    f->val = v;
    ct_fx_snap(e, f);
    return;
  }
  /* (a default naming a parameter before it, `b: a`: one object, which two
     literals would not be; the frame's locals are the parameters bound so far) */
  /* (an MV_REF's read answers the one object however often it is written: whoever else holds it) */
  if (!e->self_macro || v.k != CT_VALUE || (v.mv.k != MV_REF && ((v.mv.k != MV_ARR && v.mv.k != MV_HASH) || v.shared || ct_held(e, v.mv, name)))) return;
  CtFx *f = ct_fx(e, CT_FX_LOCAL, param);
  f->name = ct_strdup(name);
  f->val = v;
  ct_fx_snap(e, f);
}

static NtWalkAction ct_yields_cb(const NodeTable *nt, int id, int depth, void *ud);
/* Argument v as an element of the Hash or Array a parameter takes: its value, or, where the run does not know it,
   the hidden local that holds it. 0 for another. */
static int ct_arg_element(CtEnv *e, CtVal v, Mv *out) {
  if (v.k == CT_VALUE) { *out = v.mv; return 1; }
  if (v.k != CT_CODE || !v.tmp) return 0;
  /* (a constant's too: the element reads the local, whose write then stays) */
  for (int i = 0; i < e->nfx; i++) if (e->fx[i].k == CT_FX_CODE && e->fx[i].cls == v.tmp) e->fx[i].names = 0;
  memset(out, 0, sizeof *out);
  out->k = MV_REF; out->i = -(long long)v.tmp;
  return 1;
}
/* ...and the local such an element is handed to: the hidden local's value, as a parameter's */
static CtVal ct_element_val(CtVal v) {
  if (v.k != CT_VALUE || v.mv.k != MV_REF || v.mv.i >= 0) return v;
  int tmp = (int)-v.mv.i;
  memset(&v, 0, sizeof v);
  v.k = CT_CODE; v.tmp = tmp;
  return v;
}
/* The Hash of the keywords not taken, by their Symbols in the call's order. 0 where one's value has no element. */
static int ct_kw_hash(CtEnv *e, const char **kn, const CtVal *kv, int nk, const int *taken, CtVal *h) {
  memset(h, 0, sizeof *h);
  h->mv = mv_hash(nk); h->mv.n = 0;
  int any_shared = 0;
  for (int q = 0; q < nk; q++) {
    if (taken[q]) continue;
    if (!ct_arg_element(e, kv[q], &h->mv.a[2 * h->mv.n + 1])) return 0;
    h->mv.a[2 * h->mv.n] = mv_str(kn[q], strlen(kn[q]), MV_SYM);
    any_shared |= kv[q].k == CT_VALUE && (kv[q].shared || kv[q].tmp != 0);
    h->mv.n++;
  }
  h->shared = any_shared && mv_holds_mutable(h->mv);   /* (as a literal Hash: ct_eval) */
  return 1;
}
/* *d: the hidden local that holds expression node's value, written where the call stands */
static void ct_hidden_value(CtEnv *e, int node, CtVal *d) {
  memset(d, 0, sizeof *d);
  d->k = CT_CODE; d->node = -1;
  CtFx *f = ct_fx(e, CT_FX_CODE, node);
  f->block = node;
  f->cls = d->tmp = ++e->ntmp;
  f->in_def = 1;
}
/* The value of a parameter's default, or of a local's write. A class by name (`type = String`) is one the run does not
   know: a hidden local's, as an argument's (ct_arg_value), written where the call stands if the name reads the same
   class there. A parameter's stays the constant itself where that reads the same (ct_const_stays). */
static int ct_default_value(const NodeTable *nt, CtEnv *e, int node, int param, CtVal *d) {
  if (!ct_eval(nt, e, node, d)) return 0;
  if (d->k == CT_VALUE || (param && ct_const_stays(e, d))) return 1;
  if (!e->more || d->k != CT_CONST || nt_kind(nt, node) != NK_ConstantReadNode) return 0;
  ct_hidden_value(e, node, d);
  return 1;
}
/* Is node an expression only the run time answers, which reads nothing of the frame or of self: `rand`, `rand(6)`,
   `ENV["HOME"]`? */
int ct_run_value(const NodeTable *nt, int node) {
  int n = 0, r = nt_kind(nt, node) == NK_CallNode ? nt_ref(nt, node, "receiver") : -1;
  if (nt_kind(nt, node) != NK_CallNode || nt_ref(nt, node, "block") >= 0) return 0;
  if (r < 0 ? strcmp(nt_str(nt, node, "name"), "rand")
            : nt_kind(nt, r) != NK_ConstantReadNode || strcmp(nt_str(nt, r, "name"), "ENV") || strcmp(nt_str(nt, node, "name"), "[]")) return 0;
  const int *a = ct_args(nt, node, &n);
  for (int i = 0; i < n; i++)
    if (nt_kind(nt, a[i]) != NK_IntegerNode && nt_kind(nt, a[i]) != NK_FloatNode && nt_kind(nt, a[i]) != NK_StringNode) return 0;
  return n == 1 || r < 0;
}
static int ct_bind_params(const NodeTable *nt, CtEnv *e, int def, const CtVal *pv, int np, const char **kn, const CtVal *kv, int nk) {
  int nfx0 = e->nfx;
  int ps = nt_ref(nt, def, "parameters"), rn = 0, on = 0, kw = 0, pn = 0, used = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  const int *opt = ps >= 0 ? nt_arr(nt, ps, "optionals", &on) : NULL;
  const int *kws = ps >= 0 ? nt_arr(nt, ps, "keywords", &kw) : NULL;
  if (ps >= 0) nt_arr(nt, ps, "posts", &pn);
  int rest = ps >= 0 ? nt_ref(nt, ps, "rest") : -1, krest = ps >= 0 ? nt_ref(nt, ps, "keyword_rest") : -1;
  int bp = ps >= 0 ? nt_ref(nt, ps, "block") : -1;
  const char *rname = rest >= 0 && nt_kind(nt, rest) == NK_RestParameterNode ? nt_str(nt, rest, "name") : NULL;
  const char *kwrest = krest >= 0 && nt_kind(nt, krest) == NK_KeywordRestParameterNode ? nt_str(nt, krest, "name") : NULL;
  const char *bname = bp >= 0 && nt_kind(nt, bp) == NK_BlockParameterNode ? nt_str(nt, bp, "name") : NULL;
  int taken[CT_ARGS] = {0};
  /* (a def with no keyword parameter takes the call's keywords as one Hash, its last positional; `**nil` takes none) */
  CtVal pk[CT_ARGS + 1];
  if (nk && !kw && krest < 0) {
    if (np) memcpy(pk, pv, (size_t)np * sizeof *pv);
    if (!ct_kw_hash(e, kn, kv, nk, taken, &pk[np])) return 0;
    pv = pk; np++; nk = 0;
  }
  if (pn || (rest >= 0 && !rname) || (krest >= 0 && !kwrest) || (bp >= 0 && !bname) ||
      np < rn || (np > rn + on && rest < 0) || (nk && !kw && !kwrest))
    return 0;
  for (int i = 0; i < rn; i++)
    if (nt_kind(nt, req[i]) != NK_RequiredParameterNode || !nt_str(nt, req[i], "name") ||
        !ct_env_set(e, nt_str(nt, req[i], "name"), pv[i])) return 0;
    else ct_param_holder(e, req[i], nt_str(nt, req[i], "name"), pv[i]);
  for (int i = 0; i < on; i++) {
    CtVal d;
    const char *pname = nt_str(nt, opt[i], "name");
    if (rn + i < np) d = pv[rn + i];
    else if (!ct_default_value(nt, e, nt_ref(nt, opt[i], "value"), 1, &d)) return 0;
    if (nt_kind(nt, opt[i]) != NK_OptionalParameterNode || !pname || !ct_env_set(e, pname, d)) return 0;
    ct_param_holder(e, opt[i], pname, d);
  }
  if (rname) {
    int from = rn + on, cnt = np > from ? np - from : 0;
    CtVal r; memset(&r, 0, sizeof r);
    r.mv = mv_nil(); r.mv.k = MV_ARR; r.mv.n = cnt;
    r.mv.a = sp_xcalloc((size_t)cnt + 1, sizeof(Mv));
    for (int i = 0; i < cnt; i++) {
      if (!ct_arg_element(e, pv[from + i], &r.mv.a[i])) return 0;
      r.shared |= pv[from + i].k == CT_VALUE && (pv[from + i].shared || pv[from + i].tmp != 0);
    }
    r.shared = r.shared && mv_holds_mutable(r.mv);   /* (a new Array: the elements alone are another's) */
    if (!ct_env_set(e, rname, r)) return 0;
    ct_param_holder(e, rest, rname, r);
  }
  for (int i = 0; i < kw; i++) {
    const char *kname = nt_str(nt, kws[i], "name");
    int q = 0;
    while (kname && q < nk && strcmp(kn[q], kname) != 0) q++;
    CtVal d;
    if (!kname) return 0;
    if (q < nk) { d = kv[q]; used++; taken[q] = 1; }
    else if (nt_kind(nt, kws[i]) != NK_OptionalKeywordParameterNode ||
             !ct_default_value(nt, e, nt_ref(nt, kws[i], "value"), 1, &d)) return 0;
    if (!ct_env_set(e, kname, d)) return 0;
    ct_param_holder(e, kws[i], kname, d);
  }
  if (kwrest) {   /* the keywords no keyword parameter took, in the call's order */
    CtVal h;
    if (!ct_kw_hash(e, kn, kv, nk, taken, &h) || !ct_env_set(e, kwrest, h)) return 0;
    ct_param_holder(e, krest, kwrest, h);
  }
  if (bname) {
    /* nil where the call passes no block; the class body's block literal
       where it passes one (only the outermost call: a macro another runs
       is run only where it is passed none) */
    int cb = e->frames[e->frame].blk;
    CtVal b; memset(&b, 0, sizeof b); b.mv = mv_nil();
    if (cb >= 0) { b.k = CT_BLOCK; b.node = cb; b.mv.k = MV_UNDEF; b.stale = 1; }
    else if (cb < -1) return 0;
    if (!ct_env_set(e, bname, b)) return 0;
    /* (the Proc CRuby makes of it once: a block that reads it later, a define_method's, reads the local the call's
       statements write it to, as an Array's: ct_param_holder) */
    if (b.k == CT_BLOCK && e->self_macro) {
      CtFx *f = ct_fx(e, CT_FX_LOCAL, bp);
      f->name = ct_strdup(bname);
      f->val = b;
      ct_fx_snap(e, f);
    }
  }
  /* a block the macro takes by no parameter: yield and block_given? are
     not followed */
  else if (e->frames[e->frame].blk != -1 &&
           !(e->more && e->frames[e->frame].blk >= 0 && nt_walk_preorder(nt, nt_ref(nt, def, "body"), ct_yields_cb, NULL)) &&
           /* (the class's own define_method hands it to Module's, by its super) */
           !(e->self_macro && e->frames[e->frame].blk >= 0 && is_define_method_name(nt_str(nt, def, "name")) &&
             !nt_walk_preorder(nt, nt_ref(nt, def, "body"), ct_yields_cb, NULL))) return 0;
  /* (a String parameter a later default holds too, `holder = [s]`: one
     object, which a fresh literal of its bytes would not be -- unpromoted) */
  for (int i = e->nfx - 1; i >= nfx0; i--) {
    CtFx *f = &e->fx[i];
    if (f->k != CT_FX_LOCAL || f->val.k != CT_VALUE || f->val.mv.k != MV_STR || !ct_str_held(e, f->val.mv.s, f->name)) continue;
    ct_fx_clear(f);
    memmove(f, f + 1, sizeof *f * (size_t)(e->nfx - i - 1));
    e->nfx--;
  }
  return kwrest || used == nk;
}

/* Run macro def `def` for call `call` in a frame of its own; the caller's
   locals wait meanwhile, and the frame keeps its locals as its body left
   them, which the blocks it hands out read */
static int ct_run_macro_as(const NodeTable *nt, CtEnv *e, int call, int def, CtVal *value);
static void ct_locals_opaque(CtEnv *e);
static void ct_residual_opaque(CtEnv *e);
static void ct_residual_forgets(const NodeTable *nt, CtEnv *e, int stmt, int plain);
static void ct_cvars_forget(CtEnv *e);
static void ct_residual_touches(CtEnv *e, int stmt);
static int ct_run_macro(const NodeTable *nt, CtEnv *e, int call, int def) { return ct_run_macro_as(nt, e, call, def, NULL); }

/* run the macro def for call in a frame of its own; with value, its value
   too: what a `return` gave, or its last statement's, which the frame's
   locals answer (0 when neither is known) */
/* the block literal call passes the macro it runs: its own, or the one the
   running frame's block parameter holds (`&blk`); -1 for none, -2 for another */
static int ct_block_passed(const NodeTable *nt, CtEnv *e, int call) {
  int blk = nt_ref(nt, call, "block");
  if (blk < 0) return -1;
  if (nt_kind(nt, blk) == NK_BlockNode) return e->depth ? -2 : blk;
  int x = nt_kind(nt, blk) == NK_BlockArgumentNode ? nt_ref(nt, blk, "expression") : -1;
  /* (a super's in the class's own define_method: the one use of the block on the first try) */
  CtVal *v = (e->more || nt_is_super_kind(nt_kind(nt, call))) && nt_kind(nt, x) == NK_LocalVariableReadNode && nt_int(nt, x, "depth", 0) <= e->blk ? ct_lookup(e, nt_str(nt, x, "name")) : NULL;
  return !v ? -2 : v->k == CT_BLOCK ? v->node : v->k == CT_VALUE && v->mv.k == MV_NIL ? -1 : -2;
}
static NtWalkAction ct_yields_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  return nt_kind(nt, id) == NK_YieldNode ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static int ct_effect_answer(const CtEnv *e, const CtFx *f, CtVal *out);
static int ct_names_answer(const NodeTable *nt, const CtFx *f);
/* What the frame's last statement, which has run, answers: the names an attr_* word or a super that reaches Module's
   declared, a define_method's name, nil for a puts, or its value */
static int ct_frame_answer(const NodeTable *nt, CtEnv *e, int st, CtVal *value) {
  int n = 0;
  if (nt_kind(nt, st) == NK_ParenthesesNode) {
    int body = nt_ref(nt, st, "body");
    const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    if (n) return ct_frame_answer(nt, e, b[n - 1], value);
  }
  const CtFx *f = e->nfx ? &e->fx[e->nfx - 1] : NULL;
  if (f && f->site == st && (ct_names_answer(nt, f) || f->k == CT_FX_DEFINE_METHOD ||
                             (f->k == CT_FX_RESIDUAL && nt_kind(nt, st) == NK_CallNode && !strcmp(nt_str(nt, st, "name"), "puts") &&
                              ct_self_core(nt, e, st, "puts")))) {
    memset(value, 0, sizeof *value);
    value->mv = mv_nil();
    return f->k == CT_FX_RESIDUAL || ct_effect_answer(e, f, value);
  }
  return ct_eval(nt, e, st, value);
}
static int ct_run_macro_as(const NodeTable *nt, CtEnv *e, int call, int def, CtVal *value) {
  int body = nt_ref(nt, def, "body"), np = 0, nk = 0, blk0 = e->blk;
  CtVal pv[CT_ARGS], kv[CT_ARGS];
  const char *kn[CT_ARGS];
  int given = e->give_blk - 1, passed = given >= 0 ? given : ct_block_passed(nt, e, call);
  e->give_blk = 0;
  if (!ct_step(e) || e->depth >= CT_MACRO_DEPTH || (body >= 0 && nt_kind(nt, body) != NK_StatementsNode) ||
      !(nt_kind(nt, call) == NK_ForwardingSuperNode ? ct_zsuper_values(nt, e, pv, &np, kn, kv, &nk) : ct_call_values(nt, e, call, pv, &np, kn, kv, &nk)))
    return 0;
  /* an Array or Hash argument the caller's local or self's instance
     variable holds too (`inner(items)`, `build(@names)`, `inner(opts[:x])`):
     the one object, which a literal in the callee's statements would not
     be (ct_param_holder leaves it unpromoted; a kept read of it then
     declines the form) */
  for (int i = 0; i < np; i++) pv[i].shared |= ct_held(e, pv[i].mv, NULL) || ct_val_str_held(e, pv[i]);
  for (int i = 0; i < nk; i++) kv[i].shared |= ct_held(e, kv[i].mv, NULL) || ct_val_str_held(e, kv[i]);
  CtLocal *saved = sp_xmalloc(sizeof *saved * (size_t)(e->nloc + 1));
  int nsaved = e->nloc, caller = e->frame, nstale0 = e->nstale, opaque0 = e->opaque;
  memcpy(saved, e->loc, sizeof *saved * (size_t)nsaved);
  e->nloc = 0;
  e->frames = ct_grow(e->frames, &e->cframes, e->nframes + 1, sizeof *e->frames);
  int f = e->nframes++;
  e->frames[f].def = def;
  e->frames[f].call = call;
  e->frames[f].blk = passed;
  e->frames[f].blk_call = given >= 0 ? call : -1;
  e->frames[f].parent = e->depth ? caller : -1;
  e->frames[f].loc = NULL;
  e->frames[f].nloc = 0;
  e->frame = f;
  e->depth++;
  e->blk = 0;
  int returning = e->returning;
  CtVal ret = e->ret;
  e->returning = 0;
  int ok = ct_bind_params(nt, e, def, pv, np, kn, kv, nk) && ct_exec(nt, e, body);
  if (ok && value) {
    int sn = 0;
    const int *ss = body >= 0 ? nt_arr(nt, body, "body", &sn) : NULL;
    if (e->returning) *value = e->ret;
    else if (!sn) { memset(value, 0, sizeof *value); value->mv = mv_nil(); }
    else ok = ct_frame_answer(nt, e, ss[sn - 1], value);
  }
  e->returning = returning;
  e->ret = ret;
  e->depth--;
  e->blk = blk0;
  e->frame = caller;
  e->frames[f].loc = sp_xmalloc(sizeof(CtLocal) * (size_t)(e->nloc + 1));
  memcpy(e->frames[f].loc, e->loc, sizeof(CtLocal) * (size_t)e->nloc);
  e->frames[f].nloc = e->nloc;
  memcpy(e->loc, saved, sizeof *saved * (size_t)nsaved);
  e->nloc = nsaved;
  free(saved);
  /* (an Array or Hash the caller passed, which a statement of the callee's
     left as written may have changed: the caller's locals holding it are
     stale as the callee's were; a local whose contents alone are stale, its
     entries still read, is asked of the objects the callee made stale) */
  for (int i = 0; i < e->nloc; i++) {
    int inner = e->loc[i].v.stale && e->loc[i].v.inner;
    if (e->loc[i].v.stale && !inner) continue;
    for (int j = inner ? nstale0 : 0; j < e->nstale && (inner ? e->loc[i].v.inner : !e->loc[i].v.stale); j++)
      if (e->loc[i].v.k == CT_VALUE && mv_shares(e->loc[i].v.mv, e->stale[j])) { e->loc[i].v.stale = 1; e->loc[i].v.inner = 0; }
  }
  /* (and every Array, Hash and unfrozen String the caller holds, where the
     callee left a statement that may reach a send of a computed name) */
  if (e->opaque != opaque0) ct_locals_opaque(e);
  return ok;
}

int ct_macro_call(const NodeTable *nt, CtEnv *e, int call, CtVal *value) {
  const char *name = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver");
  int blk = nt_ref(nt, call, "block");
  if (!e->self_macro || !name || (blk >= 0 && nt_kind(nt, blk) != NK_BlockNode) ||
      (rv >= 0 && nt_kind(nt, rv) != NK_SelfNode && !nt_int(nt, call, "self_call", 0))) return 0;
  int def = e->self_macro(e->host, name);
  return def >= 0 && ct_run_macro_as(nt, e, call, def, value);
}

/* name argument `arg` is written as the Symbol `name` where f's code runs */
static void ct_fold_name(CtFx *f, int arg, const char *name) {
  f->fold = sp_xrealloc(f->fold, sizeof *f->fold * (size_t)(f->nfold + 1));
  f->foldv = sp_xrealloc(f->foldv, sizeof *f->foldv * (size_t)(f->nfold + 1));
  f->fold[f->nfold] = arg;
  f->foldv[f->nfold++] = ct_strdup(name);
}

/* The sends on self in code `id` whose method name the run knows: each
   name argument is noted (f->fold), to be written as the Symbol where the
   code runs, which the send then names at compile time */
static void ct_fold_sends(const NodeTable *nt, CtEnv *e, CtFx *f, int id) {
  if (id < 0) return;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_callable_kind(k)) return;
  if (k == NK_CallNode && is_send_family(nt_str(nt, id, "name")) && nt_ref(nt, id, "block") < 0) {
    int rv = nt_ref(nt, id, "receiver"), argc = 0;
    const int *av = ct_args(nt, id, &argc);
    Mv mn;
    if ((rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && argc >= 1 && nt_kind(nt, av[0]) != NK_SymbolNode &&
        ct_value(nt, e, av[0], &mn) && (mn.k == MV_SYM || mn.k == MV_STR) && mn.s[0] && mv_sym_plain(mn.s))
      ct_fold_name(f, av[0], mn.s);
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) ct_fold_sends(nt, e, f, nt_ref_at(nt, id, i));
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) ct_fold_sends(nt, e, f, v[j]);
  }
}

/* Is node v `new(...)` on self, Class's? */
static int ct_self_new(const NodeTable *nt, CtEnv *e, int v) {
  const char *nm = nt_kind(nt, v) == NK_CallNode && nt_ref(nt, v, "block") < 0 ? nt_str(nt, v, "name") : NULL;
  return e->self_macro && nm && !strcmp(nm, "new") && ct_self_core(nt, e, v, nm);
}
/* Is node v `instance_method(name)` on self, Module's, with a name the run knows (*name)? */
static int ct_self_instance_method(const NodeTable *nt, CtEnv *e, int v, Mv *name) {
  int argc = 0;
  if (!e->self_macro || v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0) return 0;
  const char *nm = nt_str(nt, v, "name");
  const int *av = ct_args(nt, v, &argc);
  return nm && !strcmp(nm, "instance_method") && argc == 1 && ct_self_core(nt, e, v, nm) && ct_value(nt, e, av[0], name) &&
         (name->k == MV_SYM || name->k == MV_STR) && name->s[0] && mv_sym_plain(name->s);
}

/* Is node v a lambda or a proc made of a block written there: `->(x) { }`, `lambda { }`, `proc { }`? */
static int ct_proc_literal(const NodeTable *nt, CtEnv *e, int v) {
  if (!e->self_macro || v < 0) return 0;
  if (nt_kind(nt, v) == NK_LambdaNode) return 1;
  const char *nm = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  int blk = nm ? nt_ref(nt, v, "block") : -1;
  return blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && nt_ref(nt, v, "receiver") < 0 && nt_ref(nt, v, "arguments") < 0 &&
         (!strcmp(nm, "lambda") || !strcmp(nm, "proc")) && ct_self_core(nt, e, v, nm);
}

/* a constant name const_set accepts and the program could have written */
static int ct_const_name(Mv n) {
  if ((n.k != MV_STR && n.k != MV_SYM) || !n.s[0] || n.s[0] < 'A' || n.s[0] > 'Z' || !mv_sym_plain(n.s)) return 0;
  char last = n.s[strlen(n.s) - 1];
  return last != '?' && last != '!' && last != '=';
}

static int ct_exec_one(const NodeTable *nt, CtEnv *e, int n);
static int ct_round_cell(const NodeTable *nt, CtEnv *e, const int *body, int n, int j);
static int ct_leave_stmt(const NodeTable *nt, CtEnv *e, int stmt, int nfx);
/* class_variable_set call `call` on self, under cond */
static int ct_cvar_set(const NodeTable *nt, CtEnv *e, int call, CtCvarCond cond) {
  int argc = 0;
  const int *av = ct_args(nt, call, &argc);
  Mv m; CtVal v;
  const char *cv = argc == 2 ? ct_cvar_name(nt, e, av[0], &m) : NULL;
  if (!cv || !ct_self_core(nt, e, call, "class_variable_set") || !ct_eval(nt, e, av[1], &v)) return 0;
  if (v.k != CT_CODE && v.k != CT_VALUE) return 0;
  /* (an object the macro made has one place it is written at: only the hidden local's may be set twice) */
  if (v.k == CT_VALUE && !v.tmp && v.mv.k != MV_NIL && v.mv.k != MV_TRUE && v.mv.k != MV_FALSE && v.mv.k != MV_INT && v.mv.k != MV_SYM && v.mv.k != MV_FLT &&
      !(v.mv.k == MV_STR && v.mv.frozen && v.mv.lit)) return 0;
  CtFx *f = ct_fx(e, CT_FX_CVAR_SET, call);
  f->name = ct_strdup(cv);
  f->val = v;
  f->cond = cond;
  if (!ct_cvar_set_here(e, cv)) {
    e->cvs = ct_grow(e->cvs, &e->ccvs, e->ncvs + 1, sizeof *e->cvs);
    e->cvs[e->ncvs++] = ct_strdup(cv);
  }
  return 1;
}
static int ct_is_self_call(const NodeTable *nt, int id, const char *name) {
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  int rv = nm ? nt_ref(nt, id, "receiver") : -1;
  return nm && !strcmp(nm, name) && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) && nt_ref(nt, id, "block") < 0;
}
/* `class_variable_set(N, v) unless [v.nil? &&] class_variable_defined?(N)`:
   what the run does not know of the condition is asked where the statement
   stands. -1 for another statement. */
static int ct_cvar_unless(const NodeTable *nt, CtEnv *e, int n) {
  int st = ct_single(nt, nt_ref(nt, n, "statements")), pr = nt_ref(nt, n, "predicate"), nil = -1, an = 0;
  if (!ct_is_self_call(nt, st, "class_variable_set") || nt_ref(nt, n, "else_clause") >= 0) return -1;
  if (nt_kind(nt, pr) == NK_AndNode) { nil = nt_ref(nt, pr, "left"); pr = nt_ref(nt, pr, "right"); }
  if (!ct_is_self_call(nt, pr, "class_variable_defined?")) return -1;
  const int *av = ct_args(nt, pr, &an);
  Mv a, b;
  const char *asked = an == 1 ? ct_cvar_name(nt, e, av[0], &a) : NULL;
  av = ct_args(nt, st, &an);
  const char *set = an == 2 ? ct_cvar_name(nt, e, av[0], &b) : NULL;
  if (!asked || !set || strcmp(asked, set) || !ct_self_core(nt, e, pr, "class_variable_defined?")) return 0;
  int made = ct_cvar_set_here(e, set);
  Mv v;
  if (nil < 0 || ct_value(nt, e, nil, &v)) {
    if (nil >= 0 && !mv_truthy(v)) return ct_cvar_set(nt, e, st, CT_CV_ALWAYS);
    return made || ct_cvar_set(nt, e, st, CT_CV_UNDEFINED);
  }
  /* (`v.nil?` of the value set, a hidden local's) */
  int x = nt_kind(nt, nil) == NK_CallNode && nt_name_is(nt, nil, SYM_NIL_P) && nt_ref(nt, nil, "block") < 0 ? nt_ref(nt, nil, "receiver") : -1;
  CtVal l, s;
  if (x < 0 || nt_ref(nt, nil, "arguments") >= 0 || !ct_eval(nt, e, x, &l) || !ct_eval(nt, e, av[1], &s) || l.k != CT_CODE || s.k != CT_CODE ||
      l.tmp != s.tmp) return 0;
  return ct_cvar_set(nt, e, st, made ? CT_CV_VALUE : CT_CV_VALUE_OR_UNDEFINED);
}
/* the names of the locals from n on, dropped: a snapshot may hold them */
static void ct_drop_locals(CtEnv *e, int n) {
  while (e->nloc > n) {
    e->gone = ct_grow(e->gone, &e->cgone, e->ngone + 1, sizeof *e->gone);
    e->gone[e->ngone++] = e->loc[--e->nloc].name;
  }
}
/* The statements CtEnv.more adds. A loop is followed whole, or the run ends
   (dead). -1 for another statement. */
enum { CT_TUPLE_MAX = 8 };
static int ct_more_stmt(const NodeTable *nt, CtEnv *e, int call, const char *name, int rv, int argc, const int *av, int blk) {
  int self = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
  if (self && argc == 2 && blk < 0 && !strcmp(name, "class_variable_set")) return ct_cvar_set(nt, e, call, CT_CV_ALWAYS);
  if (!strcmp(name, "<<") && argc == 1 && blk < 0 && rv >= 0) {
    /* `d << x` (and `d << x << y`) on a local's own Array or String, which no
       other local, variable or statement holds: the local's next value */
    const char *nm = nt_kind(nt, rv) == NK_LocalVariableReadNode ? nt_str(nt, rv, "name") : NULL;
    if (!nm) {
      if (nt_kind(nt, rv) != NK_CallNode || !nt_name_is(nt, rv, SYM_LSHIFT)) return -1;
      int ln = 0, lr = nt_ref(nt, rv, "receiver");
      const int *la = ct_args(nt, rv, &ln);
      if (ln != 1 || nt_ref(nt, rv, "block") >= 0 || lr < 0 || ct_more_stmt(nt, e, rv, "<<", lr, 1, la, -1) != 1) return 0;
      while (nt_kind(nt, rv) == NK_CallNode) rv = nt_ref(nt, rv, "receiver");
      nm = nt_str(nt, rv, "name");
    }
    CtVal *l = nm && nt_int(nt, rv, "depth", 0) <= e->blk ? ct_lookup(e, nm) : NULL;
    Mv x;
    if (!l || l->k != CT_VALUE || l->stale || l->shared || l->tmp || l->mv.frozen || (l->mv.k != MV_ARR && l->mv.k != MV_STR) ||
        ct_mv_holds_rstr(e, l->mv) || !ct_value(nt, e, av[0], &x)) return 0;
    CtVal v = *l;
    if (l->mv.k == MV_ARR) {
      if (ct_held(e, l->mv, nm) || (x.k == MV_STR ? !(x.frozen && x.lit) && ct_str_held(e, x.s, "") : x.k == MV_ARR || x.k == MV_HASH || x.k == MV_UNDEF))
        return 0;
      for (int i = 0; i < e->nesc; i++) if (mv_shares(e->esc[i].obj, l->mv)) return 0;
      v.mv.a = sp_xcalloc((size_t)l->mv.n + 2, sizeof(Mv));
      memcpy(v.mv.a, l->mv.a, sizeof(Mv) * (size_t)l->mv.n);
      v.mv.a[v.mv.n++] = x;
      ct_env_ran(e, "Array", "<<");
    }
    else {
      if (x.k != MV_STR || ct_str_held(e, l->mv.s, nm) || ct_decides_on_rstr(nt, e, rv)) return 0;
      MvBuf b = {0};
      mvb_putn(&b, l->mv.s, l->mv.slen);
      mvb_putn(&b, x.s, x.slen);
      v.mv = mv_str(b.p ? b.p : "", b.len, MV_STR);
      free(b.p);
      ct_env_ran(e, "String", "<<");
    }
    CtFx *f = ct_fx(e, CT_FX_LOCAL, call);
    f->name = ct_strdup(nm);
    f->val = v;
    ct_fx_snap(e, f);
    return ct_env_write(e, nm, v, call);
  }
  /* `names.map!(&:to_sym)` and its kin on a local's own Array: the local's next value is the plain method's */
  static const char *const own[][2] = { { "map!", "map" }, { "collect!", "map" }, { "select!", "select" }, { "filter!", "select" },
    { "reject!", "reject" }, { "uniq!", "uniq" }, { "flatten!", "flatten" }, { "compact!", "compact" }, { "sort!", "sort" }, { "reverse!", "reverse" } };
  for (size_t i = 0; i < sizeof own / sizeof own[0]; i++) {
    if (strcmp(name, own[i][0])) continue;
    const char *nm = rv >= 0 && nt_kind(nt, rv) == NK_LocalVariableReadNode ? nt_str(nt, rv, "name") : NULL;
    CtVal *l = nm && argc == 0 && nt_int(nt, rv, "depth", 0) <= e->blk ? ct_lookup(e, nm) : NULL, v;
    if (!l || l->k != CT_VALUE || l->mv.k != MV_ARR || l->stale || l->shared || l->tmp || l->mv.frozen || ct_mv_holds_rstr(e, l->mv) ||
        mv_holds_mutable(l->mv) || ct_held(e, l->mv, nm)) return 0;
    for (int k = 0; k < e->nesc; k++) if (mv_shares(e->esc[k].obj, l->mv)) return 0;
    memset(&v, 0, sizeof v);
    if (blk >= 0 ? !ct_block_value(nt, e, call, own[i][1], rv, &v) : i < 5 || !mv_call(own[i][1], l->mv, 0, mv_nil(), &v.mv)) return 0;
    /* (the value is written anew, so it holds no object another local does) */
    for (int k = 0; k < v.mv.n; k++) {
      Mv x = v.mv.a[k];
      if (x.k == MV_ARR || x.k == MV_HASH || x.k == MV_UNDEF || (x.k == MV_STR && !(x.frozen && x.lit) && ct_str_held(e, x.s, ""))) return 0;
    }
    if (blk < 0) ct_ran_elements(e, l->mv, own[i][1]);
    ct_env_ran(e, "Array", name);
    CtFx *f = ct_fx(e, CT_FX_LOCAL, call);
    f->name = ct_strdup(nm);
    f->val = v;
    ct_fx_snap(e, f);
    return ct_env_write(e, nm, v, call);
  }
  if ((!strcmp(name, "each") || !strcmp(name, "each_with_index") || !strcmp(name, "each_pair")) && argc == 0 && rv >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    int wi = !strcmp(name, "each_with_index"), pairs = !strcmp(name, "each_pair"), bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int rn = 0, sn = 0, bb = nt_ref(nt, blk, "body"), other = 0;
    const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
    const int *body = bb >= 0 && nt_kind(nt, bb) == NK_StatementsNode ? nt_arr(nt, bb, "body", &sn) : NULL;
    static const char *const kinds[] = { "optionals", "posts", "keywords" };
    for (int i = 0; ps >= 0 && i < 3; i++) { int n = 0; nt_arr(nt, ps, kinds[i], &n); other |= n; }
    if (bp >= 0) { int n = 0; nt_arr(nt, bp, "locals", &n); other |= n; }
    CtVal arrv;
    e->dead = 1;   /* (until the loop is done) */
    if (rn < 1 + wi || rn > (wi ? 2 : CT_TUPLE_MAX) || other || (bb >= 0 && !body) || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "block") >= 0 ||
        nt_ref(nt, ps, "keyword_rest") >= 0 || ct_decides_on_rstr(nt, e, rv) || !ct_eval(nt, e, rv, &arrv) ||
        arrv.k != CT_VALUE || (arrv.mv.k != MV_ARR && arrv.mv.k != MV_HASH) || arrv.mv.n > 64) return 0;
    Mv arr = arrv.mv;
    /* (a Hash's round takes a key and its value) */
    int hash = arr.k == MV_HASH, cells = hash ? 2 * arr.n : arr.n;
    if (hash ? rn != 2 || wi : pairs) return 0;
    int arr_shared = arrv.shared || arrv.tmp != 0;
    ct_env_ran(e, hash ? "Hash" : "Array", "each");
    if (wi || pairs) ct_env_ran(e, hash ? "Hash" : "Array", name);
    int nloc0 = e->nloc, nfx0 = e->nfx, had[CT_TUPLE_MAX] = { 0 };
    CtLocal sv[CT_TUPLE_MAX];
    const char *own[CT_TUPLE_MAX];
    for (int k = 0; k < rn; k++) {
      if (nt_kind(nt, req[k]) != NK_RequiredParameterNode || !(own[k] = nt_str(nt, req[k], "name"))) return 0;
      CtLocal *o = ct_local(e, own[k]);
      if (o) { sv[k] = *o; had[k] = 1; }
    }
    e->blk++; e->looping++;
    for (int i = 0; i < arr.n && !e->returning; i++) {
      if (!ct_step(e)) return 0;
      /* (the block's own locals start anew each round) */
      ct_drop_locals(e, nloc0);
      for (int k = 0; k < rn; k++) {
        /* (several parameters take an Array's elements apart) */
        Mv x = hash ? arr.a[2 * i + k] : arr.a[i];
        int apart = !hash && !wi && rn > 1;
        /* (one not known may be an Array) */
        if (apart && x.k == MV_REF) return 0;
        /* (another value is asked for to_ary, which the program may define) */
        if (apart && x.k != MV_ARR && ct_class_of(x)) ct_env_ran(e, ct_class_of(x), "to_ary");
        if (apart) x = x.k == MV_ARR ? (k < x.n ? x.a[k] : mv_nil()) : k ? mv_nil() : x;
        if (wi && k) { x = mv_nil(); x.k = MV_INT; x.i = i; }
        CtVal v; memset(&v, 0, sizeof v);
        v.mv = x;
        v.shared = (arr_shared || hash || apart) && (x.k == MV_ARR || x.k == MV_HASH || (x.k == MV_STR && !x.frozen));
        if (!ct_env_set(e, own[k], ct_element_val(v))) return 0;
      }
      e->dead = 0;
      for (int j = 0; j < sn && !e->returning && !e->leaves; j++) {
        int nfx = e->nfx;
        if (ct_round_cell(nt, e, body, sn, j)) continue;
        if (ct_exec_one(nt, e, body[j]) && !e->dead && !e->raised) continue;
        if (!ct_leave_stmt(nt, e, body[j], nfx)) { e->dead = 1; return 0; }
      }
      e->dead = 1;
      int stop = e->leaves == 2;
      e->leaves = 0;
      ct_round_over(e, nfx0, nloc0, own, rn);
      /* (a round that changes the list the loop walks) */
      Mv now;
      if (!e->returning && (!ct_value(nt, e, rv, &now) || now.k != arr.k || now.n != arr.n)) return 0;
      for (int q = 0; !e->returning && q < cells; q++) if (!mv_eq(now.a[q], arr.a[q])) return 0;
      if (stop) break;
    }
    e->blk--; e->looping--;
    for (int i = nfx0; i < e->nfx; i++) e->fx[i].looped = 1;
    ct_drop_locals(e, nloc0);
    for (int k = 0; k < rn && arr.n; k++) if (had[k]) *ct_local(e, own[k]) = sv[k];
    e->dead = 0;
    return 1;
  }
  return -1;
}

/* the call whose place `text, l.path, l.lineno` gives the text, l a local that
   holds it (CT_PLACE); -1 for other arguments */
static int ct_place_args(const NodeTable *nt, CtEnv *e, int argc, const int *av) {
  int at = -1;
  for (int i = 1; i < argc; i++) {
    int x = nt_kind(nt, av[i]) == NK_CallNode ? nt_ref(nt, av[i], "receiver") : -1;
    const char *nm = x >= 0 ? nt_str(nt, av[i], "name") : NULL;
    if (!nm || strcmp(nm, i == 1 ? "path" : "lineno") || nt_ref(nt, av[i], "arguments") >= 0 || nt_ref(nt, av[i], "block") >= 0 ||
        nt_kind(nt, x) != NK_LocalVariableReadNode || nt_int(nt, x, "depth", 0) > e->blk) return -1;
    CtVal *l = ct_lookup(e, nt_str(nt, x, "name"));
    if (!l || l->k != CT_PLACE || (at >= 0 && at != l->node)) return -1;
    at = l->node;
  }
  return at;
}

/* is node a define_method or attr_* call, whose value names the methods it makes? */
static int ct_defines_named(const NodeTable *nt, int node) {
  if (nt_kind(nt, node) != NK_CallNode) return 0;
  const char *nm = nt_int(nt, node, "define_method_name", 0) == 1 ? nt_str(nt, node, "dm_name") : nt_str(nt, node, "name");
  return nm && (is_define_method_name(nm) || is_attr_reader_family(nm) || is_attr_writer_family(nm));
}

/* Adds the names value m gives, an Array's where it is a splat's, to list *v (*n of them, room for *cap): 0 where it is
   no name (attr: 1 of an attribute, 2 a Symbol). */
static int ct_names_add(Mv m, int splat, int attr, char ***v, int *n, int *cap) {
  if (splat && m.k != MV_ARR) return 0;
  int cnt = splat ? m.n : 1;
  for (int j = 0; j < cnt; j++) {
    Mv x = splat ? m.a[j] : m;
    if ((x.k != MV_SYM && (x.k != MV_STR || attr == 2)) || !(attr == 1 ? ct_attr_name(x.s) : x.s[0] != 0)) return 0;
    SP_VEC_ENSURE(*v, *cap, *n + 1, 8);
    (*v)[(*n)++] = ct_strdup(x.s);
  }
  return 1;
}
/* A visibility word's one argument, or the one a splat gives (`*[[:a, :b]]`), may be an Array of the names. */
static Mv ct_lone_names(Mv m, int splat) { return splat && m.k == MV_ARR && m.n == 1 && m.a[0].k == MV_ARR ? m.a[0] : m; }
/* The names the arguments of `call`, an attr_* call (attr, ct_names_add) or a visibility word, give, a splat's Array
   (`attr_reader(*names)`) spelled out: an array of *n of them, NULL where one is not known. A bare super gives the
   parameters of the def that runs, as they stand. */
static char **ct_word_names(const NodeTable *nt, CtEnv *e, int call, int attr, int *n) {
  int ok = 1, cap = 4, argc = 0;
  char **v = sp_xcalloc((size_t)cap, sizeof *v);
  *n = 0;
  if (nt_kind(nt, call) == NK_ForwardingSuperNode) {
    static const char *const arrs[] = { "requireds", "optionals", "posts", "keywords" };
    int ps = nt_ref(nt, e->frames[e->frame].def, "parameters"), rest = ps >= 0 ? nt_ref(nt, ps, "rest") : -1;
    ok = ps < 0 || nt_ref(nt, ps, "keyword_rest") < 0;
    for (int a = 0; a < 4 && ok && ps >= 0; a++) {
      int pn = 0;
      const int *pv = nt_arr(nt, ps, arrs[a], &pn);
      ok = a < 2 || !pn;
      for (int i = 0; i < pn + (a == 1 && rest >= 0) && ok; i++) {
        const char *nm = nt_str(nt, i < pn ? pv[i] : rest, "name");
        const CtVal *x = nm ? ct_lookup(e, nm) : NULL;
        ok = x && x->k == CT_VALUE && !x->stale && ct_names_add(attr == 2 && i == pn && !*n ? ct_lone_names(x->mv, 1) : x->mv, i == pn || (attr == 2 && pn == 1 && rest < 0 && x->mv.k == MV_ARR), attr, &v, n, &cap);
      }
    }
  }
  else {
    const int *av = nt_call_args(nt, call, &argc);
    for (int i = 0; i < argc && ok; i++) {
      int splat = nt_kind(nt, av[i]) == NK_SplatNode, alone = argc == 1 && attr == 2;
      Mv m;
      ok = (splat || !nt_is_nonpos_arg_kind(nt_kind(nt, av[i]))) &&
           ct_value(nt, e, splat ? nt_ref(nt, av[i], "expression") : av[i], &m) && ct_names_add(alone ? ct_lone_names(m, splat) : m, splat || (alone && m.k == MV_ARR), attr, &v, n, &cap);
    }
  }
  if (ok) return v;
  for (int i = 0; i < *n; i++) free(v[i]);
  free(v);
  *n = 0;
  return NULL;
}
/* Does ct_effect_answer tell what the call effect f stands for answers? */
static int ct_names_answer(const NodeTable *nt, const CtFx *f) {
  if (f->sg) return 0;
  return f->k == CT_FX_ATTR ? is_attr_name(f->name) || (nt_is_super_kind(nt_kind(nt, f->site)) && is_class_body_word_name(f->name)) : f->k == CT_FX_DEFINE_METHOD && f->passed;
}
/* What the word of effect f answers: the Array of Symbols of an attr_*, each name's reader and writer; the name
   alias_method and define_method make; the one name a visibility word is given, or the Array of them; nil for
   private_constant */
static Mv ct_attr_answer(const CtFx *f) {
  Mv v = mv_nil();
  if (f->k == CT_FX_DEFINE_METHOD) return mv_str(f->name, strlen(f->name), MV_SYM);
  if (is_alias_method_name(f->name)) return mv_str(f->attrs[0], strlen(f->attrs[0]), MV_SYM);
  int vis = visibility_of_name(f->name) != 0;
  if (vis && f->nattrs == 1) return mv_str(f->attrs[0], strlen(f->attrs[0]), MV_SYM);
  if (!vis && !is_attr_name(f->name)) return v;
  v.k = MV_ARR;
  v.a = sp_xcalloc((size_t)f->nattrs * 2 + 1, sizeof(Mv));
  for (int i = 0; i < f->nattrs; i++) {
    size_t n = strlen(f->attrs[i]);
    if (vis || is_attr_reader_family(f->name)) v.a[v.n++] = mv_str(f->attrs[i], n, MV_SYM);
    if (!is_attr_writer_family(f->name)) continue;
    char *w = sp_xmalloc(n + 2);
    memcpy(w, f->attrs[i], n);
    memcpy(w + n, "=", 2);
    v.a[v.n++] = mv_str(w, n + 1, MV_SYM);
    free(w);
  }
  return v;
}
/* ...as a value: the class itself for remove_method and undef_method. 0 where no node can read it. */
static int ct_effect_answer(const CtEnv *e, const CtFx *f, CtVal *out) {
  memset(out, 0, sizeof *out);
  if (f->k != CT_FX_ATTR || !is_method_removal_name(f->name)) { out->mv = ct_attr_answer(f); return 1; }
  out->mv.k = MV_REF;
  out->mv.i = e->self_read ? e->self_read(e->host) : -1;
  return out->mv.i >= 0;
}
/* A super in the program's method of an attr_* name (`def self.attr_accessor(*names) ... super`) that reaches Module's
   own, which declares the names it is given. */
static int ct_exec_super(const NodeTable *nt, CtEnv *e, int call) {
  const char *name = e->self_macro && e->depth ? nt_str(nt, e->frames[e->frame].def, "name") : NULL;
  int blk = nt_ref(nt, call, "block"), n = 0;
  int to = name && (blk < 0 || is_define_method_name(name)) && e->self_super ? e->self_super(e->host, e->frames[e->frame].def) : -1;
  if (to >= 0) {   /* (the program's next method of the name, a macro that runs in a frame of its own. A block goes on to it: not followed) */
    if (blk >= 0 || e->frames[e->frame].blk != -1) return 0;
    ct_env_relied(e, name);
    return ct_run_macro(nt, e, call, to);
  }
  int attr = is_attr_name(name), dm = name && is_define_method_name(name);
  if (to != CT_SUPER_CORE || !(attr || is_class_body_word_name(name))) return 0;
  /* (the block define_method takes: the caller's own, which the super hands on) */
  if (dm) blk = blk < 0 ? e->frames[e->frame].blk : ct_block_passed(nt, e, call);
  if (dm && (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || e->blk)) return 0;
  char **v = ct_word_names(nt, e, call, attr ? 1 : visibility_of_name(name) ? 2 : 0, &n);
  if (!v) return 0;
  if (!attr && (dm ? n != 1 : is_alias_method_name(name) ? n != 2 : !n)) {
    while (n > 0) free(v[--n]);
    free(v);
    return 0;
  }
  if (!n) { free(v); return 1; }
  if (dm) {
    CtFx *f = ct_fx(e, CT_FX_DEFINE_METHOD, call);
    f->name = v[0];
    f->block = blk;
    f->passed = 1;
    int at = e->frame;
    while (e->frames[at].blk_call < 0 && e->frames[at].blk == blk && e->frames[at].parent >= 0) at = e->frames[at].parent;
    if (e->frames[at].blk_call >= 0) { f->passed = 2; f->site = e->frames[at].blk_call; f->frame = e->frames[at].parent; }
    free(v);
    return 1;
  }
  CtFx *f = ct_fx(e, CT_FX_ATTR, call);
  f->name = ct_strdup(name);
  f->attrs = v;
  f->nattrs = n;
  return 1;
}

static NtWalkAction ct_frame_reads_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth; (void)ud;
  NodeKind k = nt_kind(nt, id);
  return k == NK_LocalVariableReadNode || k == NK_SelfNode || k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode || k == NK_BlockNode ||
         k == NK_YieldNode || k == NK_DefinedNode || nt_is_super_kind(k) || (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0)
         ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
/* `super if ENV["X"]` in the class's own attr_* method, the condition one the run decides that reads nothing of the
   frame's: what it declares, under the condition where the call stands */
static int ct_cond_super(const NodeTable *nt, CtEnv *e, int n) {
  int is_if = nt_kind(nt, n) == NK_IfNode, st = nt_ref(nt, n, "statements"), sn = 0, pred = nt_ref(nt, n, "predicate"), nfx0 = e->nfx;
  const int *ss = st >= 0 ? nt_arr(nt, st, "body", &sn) : NULL;
  if (!e->self_macro || e->blk || sn != 1 || !nt_is_super_kind(nt_kind(nt, ss[0])) || nt_ref(nt, n, is_if ? "subsequent" : "else_clause") >= 0 ||
      nt_walk_preorder(nt, pred, ct_frame_reads_cb, NULL)) return 0;
  if (!ct_exec_super(nt, e, ss[0]) || e->nfx != nfx0 + 1 || e->fx[nfx0].k != CT_FX_ATTR || e->fx[nfx0].under) return 0;
  e->fx[nfx0].under = is_if ? pred + 1 : -(pred + 1);
  return 1;
}
static NtWalkAction ct_names_local_cb(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  const char *nm = nt_str(nt, id, "name");
  /* (a define_method made a refusal keeps its block aside, which the walk does not see) */
  if (nt_kind(nt, id) == NK_CallNode) return nt_int(nt, id, "define_method_name", 0) == 1 ? NT_WALK_STOP : NT_WALK_CONTINUE;
  return nm && nt_kind(nt, id) != NK_SymbolNode && !strcmp(nm, (const char *)ud) ? NT_WALK_STOP : NT_WALK_CONTINUE;
}
static NtWalkAction ct_writes_local_cb(const NodeTable *nt, int id, int depth, void *ud) {
  return nt_kind(nt, id) == NK_LocalVariableReadNode ? NT_WALK_CONTINUE : ct_names_local_cb(nt, id, depth, ud);
}
/* Statement j of a loop's block, `cache = {}` or `cache = []`, where of the statements after it only the blocks of
   define_method calls read the local, and nothing writes it: each round makes an object of its own, which a hidden local
   holds. 1 when run. */
static int ct_round_cell(const NodeTable *nt, CtEnv *e, const int *body, int n, int j) {
  int w = body[j], v = nt_kind(nt, w) == NK_LocalVariableWriteNode && !nt_int(nt, w, "depth", 0) ? nt_ref(nt, w, "value") : -1, vn = 0, read = 0;
  const char *nm = v >= 0 ? nt_str(nt, w, "name") : NULL;
  if (!nm || !e->more || !e->self_macro || (nt_kind(nt, v) != NK_HashNode && nt_kind(nt, v) != NK_ArrayNode)) return 0;
  nt_arr(nt, v, "elements", &vn);
  if (vn) return 0;
  for (int i = 0; i < n; i++) {
    int st = body[i], call = nt_kind(nt, st) == NK_CallNode, kept = call && nt_int(nt, st, "define_method_name", 0) == 1;
    if (i == j || (!kept && !nt_walk_preorder(nt, st, ct_names_local_cb, (void *)nm))) continue;
    const char *cn = !call ? NULL : nt_str(nt, st, kept ? "dm_name" : "name");
    int blk = !cn || !is_define_method_name(cn) ? -1 : kept ? (int)nt_int(nt, st, "dm_block", -1) : nt_ref(nt, st, "block");
    int args = kept ? (int)nt_int(nt, st, "dm_args", -1) : nt_ref(nt, st, "arguments"), recv = nt_ref(nt, st, "receiver");
    if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) ||
        (args >= 0 && nt_walk_preorder(nt, args, ct_names_local_cb, (void *)nm)) ||
        nt_walk_preorder(nt, blk, ct_writes_local_cb, (void *)nm)) return 0;
    if (!nt_walk_preorder(nt, blk, ct_names_local_cb, (void *)nm)) continue;
    if (i < j) return 0;
    read = 1;
  }
  if (!read) return 0;
  CtFx *f = ct_fx(e, CT_FX_CODE, w);
  f->block = v;
  f->cls = ++e->ntmp;
  CtVal x; memset(&x, 0, sizeof x);
  x.mv = mv_nil(); x.mv.k = MV_REF; x.mv.i = -(long long)f->cls;
  return ct_env_write(e, nm, x, w);
}

/* the statement call `call`: one of the effects the evaluator follows */
static int ct_exec_call(const NodeTable *nt, CtEnv *e, int call) {
  const char *name = nt_str(nt, call, "name");
  int rv = nt_ref(nt, call, "receiver"), argc = 0;
  const int *av = ct_args(nt, call, &argc);
  int blk = nt_ref(nt, call, "block");
  /* the method define_method makes on self, by a name the frame computes;
     its block is the caller's to take. In a method body the scope walk
     makes such a call a refusal (define_method_name 1), which keeps what
     the call was (dm_name, dm_args, dm_block) */
  if (e->self_name && nt_int(nt, call, "define_method_name", 0) == 1) {
    int da = (int)nt_int(nt, call, "dm_args", -1);
    name = nt_str(nt, call, "dm_name");
    av = da >= 0 ? nt_arr(nt, da, "arguments", &argc) : NULL;
    blk = (int)nt_int(nt, call, "dm_block", -1);
  }
  int sg = is_define_singleton_method_name(name);
  /* `define_method(name, -> { })`: the lambda is the body, as a block is */
  int lam = name && argc == 2 && blk < 0 && nt_kind(nt, av[1]) == NK_LambdaNode;
  if (lam) { blk = av[1]; argc = 1; }
  /* `singleton_class.define_method(name) { }`: the singleton class's own, a Class's */
  int on_sclass = e->self_name && argc == 1 && blk >= 0 && rv >= 0 && nt_kind(nt, rv) == NK_CallNode && is_define_method_name(name) &&
                  ct_self_singleton(nt, e, rv);
  if (on_sclass) { sg = 1; ct_env_ran(e, "Class", name); }
  /* `Gen.define_method(name) { }`, Gen a class or module of the program's: that one's own */
  CtNamed on = { -1, NULL, 0 };
  int sent = e->self_macro && argc == 2 && rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv)) && is_send_family(name) &&
             nt_kind(nt, av[0]) == NK_SymbolNode && is_define_method_name(nt_str(nt, av[0], "value"));
  const char *sender = name;
  if (sent) name = nt_str(nt, av[0], "value"), av++, argc = 1;
  if (e->self_macro && argc == 1 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv)) &&
      is_define_method_name(name) && !nt_safe_nav(nt, call)) {
    CtVal k;
    if (!ct_eval(nt, e, rv, &k) || !ct_named(e, &k, &on) || on.cls < 0 || !e->self_class_plain(e->host, &on, name) ||
        (sent && !e->self_class_plain(e->host, &on, sender))) on.cls = -1;
    else sg = 2, ct_env_ran(e, "Class", name);
    if (on.cls >= 0 && sent) ct_env_ran(e, "Class", sender);
  }
  if (sent && on.cls < 0) name = sender, av--, argc = 2;
  if (name && argc == 1 && blk >= 0 && (nt_kind(nt, blk) == NK_BlockNode || lam) && (is_define_method_name(name) || sg) &&
      (on_sclass || on.cls >= 0 || ct_self_core(nt, e, call, name))) {
    Mv mn;
    if (!ct_value(nt, e, av[0], &mn) || (mn.k != MV_SYM && mn.k != MV_STR) || !mn.s[0]) return 0;
    /* (a loop over a literal list, whose methods the scope walk made: collect_dm_each_unroll) */
    if (nt_int(nt, call, "dm_unrolled", 0)) return 0;
    CtFx *f = ct_fx(e, CT_FX_DEFINE_METHOD, call);
    f->name = ct_strdup(mn.s);
    f->block = blk;
    f->sg = sg;
    f->on = on.cls >= 0 ? ct_strdup(on.name) : NULL;
    f->lam = lam;
    if (e->blk) ct_fx_round(e, f);
    return 1;
  }
  if (lam) { blk = -1; argc = 2; }
  /* another macro on self: what its frame does, this one does */
  /* (a macro's own block literal to the class's own define_method: the super there hands it on) */
  int give = e->self_macro && e->depth && !e->blk && argc == 1 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && is_define_method_name(name) &&
             !nt_int(nt, call, "define_method_name", 0);
  if (e->self_macro && name && (blk < 0 || give || (e->more && ct_block_passed(nt, e, call) > -2)) && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode)) {
    int def = e->self_macro(e->host, name);
    if (def >= 0) {
      ct_env_relied(e, name);
      if (give) e->give_blk = blk + 1;
      int nfx0 = e->nfx, ok = ct_run_macro(nt, e, call, def), defines = 0, left = 0;
      for (int i = nfx0; ok && i < e->nfx; i++) {
        left |= e->fx[i].k == CT_FX_RESIDUAL;
        defines |= e->fx[i].k != CT_FX_RESIDUAL && e->fx[i].k != CT_FX_LOCAL;
      }
      /* A frame that defines nothing and leaves statements as written
         leaves the call itself as written instead: it runs where the
         caller's call stands, its arguments the values bound here, and
         does what CRuby's does (a `declare_attribute(name)` whose method
         writes the class's state, as a statement the caller can let run) */
      if (ok && left && !defines) {
        if (e->raised) {
          for (int i = nfx0; i < e->nfx; i++) e->raise_unsure |= e->fx[i].k == CT_FX_RESIDUAL && e->fx[i].site != e->raise_at;
          e->raise_at = call;
        }
        while (e->nfx > nfx0) ct_fx_clear(&e->fx[--e->nfx]);
        for (int i = 0; i < e->nrelied; i++) if (e->relied[i].after > nfx0) e->relied[i].after = nfx0;
        if (e->ivar_used > nfx0) e->ivar_used = nfx0;
        if (e->blk && e->raised) { e->dead = 1; return 0; }   /* (as ct_leave_stmt: a raise in a round ends the run) */
        CtFx *f = ct_fx(e, CT_FX_RESIDUAL, call);
        ct_fx_snap(e, f);
        if (e->blk) ct_fx_round(e, f);
      }
      return ok;
    }
  }
  if (e->more && name) {
    int k = ct_more_stmt(nt, e, call, name, rv, argc, av, blk);
    if (k >= 0) return k;
  }
  /* `a.each { |x| ... }` (or each_with_index) over an Array the frame knows:
     the block's statements run per element, each a call followed here; one
     not followed undoes the loop, which is then left as written */
  if (e->self_name && name && (!strcmp(name, "each") || !strcmp(name, "each_with_index")) && argc == 0 &&
      rv >= 0 && blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
    int wi = name[4] != 0, bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
    int rn = 0, sn = 0, on = 0;
    const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
    int bb = nt_ref(nt, blk, "body");
    if (bb >= 0 && nt_kind(nt, bb) != NK_StatementsNode) return 0;   /* (a rescue or ensure in the block) */
    const int *body = bb >= 0 ? nt_arr(nt, bb, "body", &sn) : NULL;
    if (ps >= 0) nt_arr(nt, ps, "optionals", &on);
    Mv arr;
    int kn = 0, ln = 0;
    if (ps >= 0) nt_arr(nt, ps, "keywords", &kn);
    if (bp >= 0) nt_arr(nt, bp, "locals", &ln);   /* (`|n; x|`: a block-local x, nil in the block) */
    if (rn != 1 + wi || on || kn || ln || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "block") >= 0 ||
        nt_ref(nt, ps, "keyword_rest") >= 0 || !ct_value(nt, e, rv, &arr) || arr.k != MV_ARR || arr.n > 64) return 0;
    /* (a program's own Array#each or each_with_index would change what the loop does: ct_macro_core_changed) */
    ct_env_ran(e, "Array", "each");
    if (wi) ct_env_ran(e, "Array", name);
    const char *pn[2];
    for (int k = 0; k < rn; k++) {
      pn[k] = nt_kind(nt, req[k]) == NK_RequiredParameterNode ? nt_str(nt, req[k], "name") : NULL;
      if (!pn[k]) return 0;
    }
    /* (a frame local the block's parameter shadows is as it was after the loop, its writes too) */
    CtLocal sv[2]; int had[2] = {0, 0};
    for (int k = 0; k < rn; k++) { CtLocal *o = ct_local(e, pn[k]); if (o) { sv[k] = *o; had[k] = 1; } }
    /* (and self's instance variables, which a macro the block calls may write, where the loop is undone) */
    int niv0 = e->nivar;
    CtLocal *iv0 = niv0 ? sp_xmalloc(sizeof *iv0 * (size_t)niv0) : NULL;
    if (niv0 && !iv0) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    if (niv0) memcpy(iv0, e->ivar, sizeof *iv0 * (size_t)niv0);
    int nfx0 = e->nfx, nloc0 = e->nloc, ok = 1;
    e->blk++; e->looping++;
    for (int i = 0; i < arr.n && ok; i++) {
      if (!ct_step(e)) { ok = 0; break; }
      CtVal v; memset(&v, 0, sizeof v);
      v.mv = arr.a[i];
      ok = ct_env_set(e, pn[0], ct_element_val(v));
      if (ok && wi) { v.mv = mv_nil(); v.mv.k = MV_INT; v.mv.i = i; ok = ct_env_set(e, pn[1], v); }
      for (int j = 0; j < sn && ok; j++) ok = ct_step(e) && nt_kind(nt, body[j]) == NK_CallNode && ct_exec_call(nt, e, body[j]);
      if (ok) ct_round_over(e, nfx0, nloc0, pn, rn);
    }
    e->blk--; e->looping--;
    /* (what the loop's calls define; not a statement left as written, nor a local) */
    for (int i = nfx0; ok && i < e->nfx; i++) ok = e->fx[i].k == CT_FX_ATTR || e->fx[i].k == CT_FX_DEFINE_METHOD;
    for (int k = 0; k < rn && arr.n > 0; k++) {
      CtLocal *o = ct_local(e, pn[k]);
      if (!o) continue;
      if (had[k]) { o->v = sv[k].v; o->wr = sv[k].wr; o->nw = sv[k].nw; continue; }
      /* (a name no local had before the loop is the block's alone: unbound after it) */
      int at = (int)(o - e->loc);
      free(o->name);
      memmove(&e->loc[at], &e->loc[at + 1], sizeof *e->loc * (size_t)(e->nloc - at - 1));
      e->nloc--;
    }
    if (!ok) {
      while (e->nfx > nfx0) ct_fx_clear(&e->fx[--e->nfx]);
      /* (a name the undone loop relied on was relied on before nfx0 effects: ct_relied_redefined reads that many) */
      for (int i = 0; i < e->nrelied; i++) if (e->relied[i].after > nfx0) e->relied[i].after = nfx0;
      if (e->ivar_used > nfx0) e->ivar_used = nfx0;
      /* (the loop left as written runs its calls at run time, which may write any of self's
         instance variables: none is known after it) */
      for (int i = 0; i < e->nivar; i++) ct_ivar_lose(e, &e->ivar[i]);
      while (e->nivar > niv0) free(e->ivar[--e->nivar].name);
      for (int i = 0; i < niv0; i++) {
        /* (the whole value: a class's or a constant's tag stays readable without its mv) */
        memset(&e->ivar[i].v, 0, sizeof e->ivar[i].v);
        e->ivar[i].v.mv = mv_undef(); e->ivar[i].wr = iv0[i].wr; e->ivar[i].nw = iv0[i].nw;
      }
      e->ivar_open = 1;
    }
    free(iv0);
    return ok;
  }
  /* attr_* of self or of its singleton class, by names the frame computes */
  if (e->self_name && name && argc && blk < 0 && (is_attr_reader_family(name) || is_attr_writer_family(name))) {
    sg = rv >= 0 && nt_kind(nt, rv) != NK_SelfNode;
    if (sg ? !ct_self_singleton(nt, e, rv) : !ct_self_core(nt, e, call, name)) return 0;
    int nn;
    char **v = ct_word_names(nt, e, call, 1, &nn);
    if (!v) return 0;
    if (!nn) { free(v); return 1; }   /* (`attr_reader(*[])` declares nothing) */
    if (sg) ct_env_ran(e, "Class", name);   /* the singleton class's own: a Class's */
    CtFx *f = ct_fx(e, CT_FX_ATTR, call);
    f->name = ct_strdup(name);
    f->attrs = v;
    f->nattrs = nn;
    f->sg = sg;
    return 1;
  }
  /* `private name`, `private define_method(name) { }`, `private attr_reader(name)` and their kin: the word
     is written back with the names it gives a visibility, after what its argument defines */
  if (e->self_macro && argc && blk < 0 && visibility_of_name(name) > BVIS_MODULE_FUNCTION && ct_self_core(nt, e, call, name)) {
    int nfx0 = e->nfx, n = 0, ok = 1;
    char **v = NULL;
    /* (`private(*attr_reader(name))`: the names are the splat's Array) */
    int an = 0, def = -1;
    const int *all = nt_call_args(nt, call, &an);
    if (an == 1) def = nt_kind(nt, all[0]) == NK_SplatNode ? nt_ref(nt, all[0], "expression") : all[0];
    if (def >= 0 && ct_defines_named(nt, def) && (def == all[0] || is_attr_name(nt_str(nt, def, "name")))) {
      ok = ct_exec_call(nt, e, def) && e->nfx == nfx0 + 1 && !e->fx[nfx0].sg &&
           (e->fx[nfx0].k == CT_FX_DEFINE_METHOD || e->fx[nfx0].k == CT_FX_ATTR);
      const CtFx *d = ok ? &e->fx[nfx0] : NULL;
      int m = !ok ? 0 : d->k == CT_FX_DEFINE_METHOD ? 1 : d->nattrs;
      v = sp_xcalloc((size_t)m * 2 + 1, sizeof *v);
      for (int i = 0; i < m; i++) {
        const char *dn = d->k == CT_FX_DEFINE_METHOD ? d->name : d->attrs[i];
        if (d->k == CT_FX_DEFINE_METHOD || is_attr_reader_family(d->name)) v[n++] = ct_strdup(dn);
        if (d->k == CT_FX_ATTR && is_attr_writer_family(d->name)) {
          size_t w = strlen(dn) + 2;
          v[n] = sp_xcalloc(w, 1);
          snprintf(v[n++], w, "%s=", dn);
        }
      }
    }
    else {
      v = ct_word_names(nt, e, call, 0, &n);
      ok = v && n > 0;
    }
    if (!ok) {
      while (n > 0) free(v[--n]);
      free(v);
      while (e->nfx > nfx0) ct_fx_clear(&e->fx[--e->nfx]);   /* (the statement stays whole: its argument runs in it) */
      return 0;
    }
    CtFx *f = ct_fx(e, CT_FX_ATTR, call);
    f->name = ct_strdup(name);
    f->attrs = v;
    f->nattrs = n;
    return 1;
  }
  /* self's alias_method or remove_method, by names the frame computes */
  if (e->self_macro && name && blk < 0 && ((argc == 2 && !strcmp(name, "alias_method")) || (argc >= 1 && is_remove_method_name(name))) &&
      ct_self_core(nt, e, call, name)) {
    char **v = sp_xcalloc((size_t)argc, sizeof *v);
    int ok = 1;
    for (int i = 0; i < argc && ok; i++) {
      Mv mn;
      ok = ct_value(nt, e, av[i], &mn) && (mn.k == MV_SYM || mn.k == MV_STR) && mn.s[0];
      if (ok) v[i] = ct_strdup(mn.s);
    }
    if (!ok) {
      for (int i = 0; i < argc; i++) free(v[i]);
      free(v);
      return 0;
    }
    CtFx *f = ct_fx(e, CT_FX_ATTR, call);
    f->name = ct_strdup(name);
    f->attrs = v;
    f->nattrs = argc;
    return 1;
  }
  /* self's body's code, as text the frame computes; the caller parses it
     with the call's file and line */
  if (e->self_macro && name && argc >= 1 && argc <= 3 && blk < 0 && is_class_eval_text_name(name) &&
      ct_self_core(nt, e, call, name)) {
    Mv t;
    if (ct_decides_on_rstr(nt, e, av[0]) || !ct_value(nt, e, av[0], &t) || t.k != MV_STR) return 0;
    int place = e->more && argc > 1 ? ct_place_args(nt, e, argc, av) : -1;
    CtFx *tf = ct_fx(e, CT_FX_EVAL, call);
    tf->block = place;
    tf->name = ct_strdup(t.s);
    ct_fx_snap(e, tf);   /* (the frame's locals a bare name of the text reads: ct_text_names) */
    return 1;
  }
  if (!name || argc < 0 || blk >= 0) return 0;
  int self_recv = rv < 0 || nt_kind(nt, rv) == NK_SelfNode;
  if (self_recv && argc == 2 && is_const_set_name(name)) {
    Mv cn; CtVal v;
    if (!ct_value(nt, e, av[0], &cn) || !ct_const_name(cn)) return 0;
    /* a macro's value the evaluator does not know is its code, run where
       the call stands (vcode) */
    int known = ct_eval(nt, e, av[1], &v) && v.k != CT_METHOD;   /* (an object a local holds: that local) */
    if (!known && !e->self_name) return 0;
    ct_env_ran(e, "Class", name);
    CtFx *f = ct_fx(e, CT_FX_CONST_SET, call);
    f->name = ct_strdup(cn.s);
    if (!known) {
      f->vcode = av[1] + 1; ct_fx_snap(e, f); ct_fold_sends(nt, e, f, av[1]);
      if (e->self_sends_computed && e->self_sends_computed(e->host, av[1])) ct_residual_opaque(e);
      else ct_residual_touches(e, av[1]);
      return 1;
    }
    f->val = v;
    /* an anonymous class takes the first name it is given */
    if (v.k == CT_CLASS && !e->cls[v.cls].name) { e->cls[v.cls].name = ct_strdup(cn.s); f->names = 1; }
    return 1;
  }
  if (!self_recv && argc == 2 && is_ivar_set_name(name)) {
    CtVal r, v; Mv iv;
    if (!ct_eval(nt, e, rv, &r) || r.k != CT_CLASS || !ct_value(nt, e, av[0], &iv) ||
        (iv.k != MV_SYM && iv.k != MV_STR) || iv.s[0] != '@' || iv.s[1] == '@' || !mv_sym_plain(iv.s + 1) ||
        !ct_eval(nt, e, av[1], &v)) return 0;
    ct_env_ran(e, "Class", name);
    CtFx *f = ct_fx(e, CT_FX_IVAR_SET, call);
    f->cls = r.cls; f->name = ct_strdup(iv.s); f->val = v;
    return 1;
  }
  if (!self_recv && argc == 2 && is_index_assign(name) &&
      (nt_is_const_ref_kind(nt_kind(nt, rv)))) {
    CtVal k, v;
    /* (a key whose value is not known: the Hash's own tests look at it) */
    if (!ct_eval(nt, e, av[0], &k) || !ct_eval(nt, e, av[1], &v) || mv_holds_ref(k.mv)) return 0;
    CtFx *f = ct_fx(e, CT_FX_INDEX_SET, call);
    f->recv.k = CT_CONST; f->recv.node = rv; f->key = k; f->val = v;
    return 1;
  }
  if (!self_recv && argc == 0 && is_freeze_name(name)) {
    /* a value the code holds: a String frozen here keeps its literal (lit).
       One the evaluation made may be held by other locals too, which this
       local's value would not tell: not followed. */
    CtVal r;
    if (!ct_eval(nt, e, rv, &r) || r.k != CT_VALUE || (r.mv.k != MV_STR && r.mv.k != MV_INT && r.mv.k != MV_SYM) ||
        (r.mv.k == MV_STR && !r.mv.lit && !r.mv.frozen)) return 0;
    ct_env_ran(e, ct_class_of(r.mv), name);
    if (nt_kind(nt, rv) == NK_LocalVariableReadNode && nt_str(nt, rv, "name")) {
      CtVal *lv = ct_lookup(e, nt_str(nt, rv, "name"));
      if (lv) lv->mv.frozen = 1;
    }
    return 1;
  }
  return 0;
}

static int ct_exec_one(const NodeTable *nt, CtEnv *e, int n) {
  if (!ct_step(e)) return 0;
  switch (nt_kind(nt, n)) {
  case NK_LocalVariableOrWriteNode: {   /* `location ||= caller_locations(1, 1).first` */
    const char *nm = nt_str(nt, n, "name");
    CtVal *l = e->self_macro && nm && nt_int(nt, n, "depth", 0) == 0 && !e->blk ? ct_lookup(e, nm) : NULL, v;
    if (l && (l->k == CT_BLOCK || l->k == CT_METHOD)) return 1;   /* (`conv ||= ->(v) { v }` where the call passes a block) */
    if (l && l->k == CT_VALUE && (l->mv.k == MV_NIL || l->mv.k == MV_FALSE) && ct_proc_literal(nt, e, nt_ref(nt, n, "value"))) {
      memset(&v, 0, sizeof v);
      v.k = CT_METHOD;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
      return ct_env_write(e, nm, v, n);
    }
    /* `type ||= String`, `limit ||= 3`: what it holds is a class, or nil or false, and the value a constant that stays or a plain one */
    int truth;
    if (l && !l->stale && ct_tested(e, l, &truth)) {
      if (truth) return 1;
      if (ct_eval(nt, e, nt_ref(nt, n, "value"), &v) &&
          (ct_const_stays(e, &v) || (v.k == CT_VALUE && (v.mv.k == MV_NIL || v.mv.k == MV_TRUE || v.mv.k == MV_FALSE || v.mv.k == MV_INT || v.mv.k == MV_SYM ||
                                                        (v.mv.k == MV_STR && v.mv.frozen && v.mv.lit))))) {
        CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
        f->name = ct_strdup(nm);
        f->val = v;
        ct_fx_snap(e, f);
        return ct_env_write(e, nm, v, n);
      }
    }
    if (!e->more || !l || (l->k == CT_VALUE && l->stale) || (l->k != CT_VALUE && l->k != CT_PLACE)) return 0;
    if (l->k == CT_VALUE && l->mv.k == MV_REF) return 0;   /* (an object of a table, which may be nil or false) */
    if (l->k == CT_PLACE || mv_truthy(l->mv)) return 1;
    if (!ct_eval(nt, e, nt_ref(nt, n, "value"), &v) || (v.k != CT_PLACE && (v.k != CT_VALUE || v.mv.k == MV_STR || v.mv.k == MV_ARR || v.mv.k == MV_HASH)))
      return 0;
    CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
    f->name = ct_strdup(nm);
    f->val = v;
    ct_fx_snap(e, f);
    return ct_env_write(e, nm, v, n);
  }
  case NK_InstanceVariableWriteNode: {
    /* self's, in a macro's frame: the run follows the value, and the
       statement runs as written where the call stands (a residual) */
    CtVal v;
    if (!e->self_name || !nt_str(nt, n, "name")) return 0;
    if (!ct_eval(nt, e, nt_ref(nt, n, "value"), &v)) { memset(&v, 0, sizeof v); v.mv.k = MV_UNDEF; }
    ct_env_ivar_set(e, nt_str(nt, n, "name"), v);
    return 0;
  }
  case NK_LocalVariableOperatorWriteNode: {   /* `list -= [:id]`: the local's next value, a new object that is written anew */
    const char *nm = nt_str(nt, n, "name"), *op = nt_str(nt, n, "binary_operator");
    int d = (int)nt_int(nt, n, "depth", 0);
    CtVal *l = e->self_macro && nm && op && (d == 0 || (e->more && d <= e->blk)) ? ct_lookup(e, nm) : NULL, v;
    Mv a;
    if (!l || l->k != CT_VALUE || l->stale || ct_mv_holds_rstr(e, l->mv) || !ct_value(nt, e, nt_ref(nt, n, "value"), &a) || a.k == MV_REF) return 0;
    Mv r = l->mv;
    memset(&v, 0, sizeof v);
    if (!mv_call(op, r, 1, a, &v.mv) || mv_holds_mutable(v.mv) || !ct_class_of(r)) return 0;
    if (r.k == MV_ARR) ct_ran_elements(e, r, op);
    ct_env_ran(e, ct_class_of(r), op);
    CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
    f->name = ct_strdup(nm);
    f->val = v;
    ct_fx_snap(e, f);
    return ct_env_write(e, nm, v, n);
  }
  case NK_MultiWriteNode: {   /* `first, *rest = names`, of locals and an Array the run knows */
    int ln = 0, rn = 0, sp = nt_ref(nt, n, "rest"), to = sp >= 0 && nt_kind(nt, sp) == NK_SplatNode ? nt_ref(nt, sp, "expression") : -1;
    const int *lv = nt_arr(nt, n, "lefts", &ln);
    CtVal a;
    nt_arr(nt, n, "rights", &rn);
    if (!e->self_macro || e->blk || rn || (sp >= 0 && (to < 0 || nt_kind(nt, to) != NK_LocalVariableTargetNode)) ||
        !ct_eval(nt, e, nt_ref(nt, n, "value"), &a) || a.k != CT_VALUE || a.mv.k != MV_ARR || mv_holds_mutable(a.mv)) return 0;
    for (int i = 0; i < ln; i++) if (nt_kind(nt, lv[i]) != NK_LocalVariableTargetNode) return 0;
    for (int i = 0; i < ln + (to >= 0); i++) {
      const char *nm = nt_str(nt, i < ln ? lv[i] : to, "name");
      CtVal v;
      memset(&v, 0, sizeof v);
      if (i < ln) v.mv = i < a.mv.n ? a.mv.a[i] : mv_nil();
      else {
        Mv cut = mv_nil();
        cut.k = MV_INT; cut.i = ln;
        if (!mv_call("drop", a.mv, 1, cut, &v.mv)) return 0;
      }
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
      if (!ct_env_write(e, nm, v, n)) return 0;
    }
    return 1;
  }
  case NK_NextNode: case NK_BreakNode:   /* of a loop's block the run is in */
    if (!e->more || !e->blk || nt_ref(nt, n, "arguments") >= 0) return 0;
    e->leaves = nt_kind(nt, n) == NK_NextNode ? 1 : 2;
    return 1;
  case NK_ReturnNode: {   /* a macro's frame's: it answers the frame's value */
    if (!e->self_macro) return 0;
    int an; const int *av = nt_call_args(nt, n, &an);
    if (an > 1 || (an == 1 && nt_kind(nt, av[0]) == NK_SplatNode)) return 0;
    CtVal v;
    memset(&v, 0, sizeof v);
    v.mv = mv_nil();
    if (an == 1 && !ct_eval(nt, e, av[0], &v)) return 0;
    e->ret = v;
    e->returning = 1;
    return 1;
  }
  case NK_LocalVariableWriteNode: {
    const char *nm = nt_str(nt, n, "name");
    CtVal v;
    if (!nm || (nt_int(nt, n, "depth", 0) != 0 && !(e->more && nt_int(nt, n, "depth", 0) <= e->blk))) return 0;   /* a local of the scope around the block */
    Mv mn;
    if (nt_int(nt, n, "depth", 0) == 0 && !e->blk && ct_self_instance_method(nt, e, nt_ref(nt, n, "value"), &mn)) {
      memset(&v, 0, sizeof v);
      v.k = CT_METHOD;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      int argc = 0;
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fold_name(f, ct_args(nt, nt_ref(nt, n, "value"), &argc)[0], mn.s);
      ct_fx_snap(e, f);
      return ct_env_write(e, nm, v, n);
    }
    /* (in a loop's block, `old = instance_method(n)`: each round takes a method of its own, which a hidden local holds) */
    if (e->more && e->blk && nt_int(nt, n, "depth", 0) == 0 && ct_self_instance_method(nt, e, nt_ref(nt, n, "value"), &mn)) {
      CtFx *f = ct_fx(e, CT_FX_CODE, n);
      int argc = 0;
      f->block = nt_ref(nt, n, "value");
      f->cls = ++e->ntmp;
      ct_fold_name(f, ct_args(nt, f->block, &argc)[0], mn.s);
      memset(&v, 0, sizeof v);
      v.mv = mv_nil(); v.mv.k = MV_REF; v.mv.i = -(long long)f->cls;
      return ct_env_write(e, nm, v, n);
    }
    /* (the call's block, under another name: `conv ||= ->(v) { v }` moves the parameter to a local of its own) */
    const CtVal *from = nt_int(nt, n, "depth", 0) == 0 && !e->blk && e->self_macro && nt_kind(nt, nt_ref(nt, n, "value")) == NK_LocalVariableReadNode
                        ? ct_lookup(e, nt_str(nt, nt_ref(nt, n, "value"), "name")) : NULL;
    if (from && from->k == CT_BLOCK) {
      v = *from;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
      return ct_env_write(e, nm, v, n);
    }
    if (nt_int(nt, n, "depth", 0) == 0 && !e->blk && e->self_macro && e->more && nt_kind(nt, nt_ref(nt, n, "value")) == NK_ConstantReadNode &&
        ct_default_value(nt, e, nt_ref(nt, n, "value"), 0, &v) && v.k == CT_CODE) return ct_env_write(e, nm, v, n);
    if (nt_int(nt, n, "depth", 0) == 0 && !e->blk && e->self_macro && e->more && ct_run_value(nt, nt_ref(nt, n, "value"))) {
      ct_hidden_value(e, nt_ref(nt, n, "value"), &v);
      return ct_env_write(e, nm, v, n);
    }
    /* (an object of the class, `item = new(name)`: made there whether the kept code reads it or not, and its
       initialize may do what a statement left as written may) */
    if (nt_int(nt, n, "depth", 0) == 0 && !e->blk && e->more && ct_self_new(nt, e, nt_ref(nt, n, "value"))) {
      int made = nt_ref(nt, n, "value");
      memset(&v, 0, sizeof v);
      v.k = CT_METHOD;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      f->runs = 1;
      ct_fx_snap(e, f);
      ct_residual_forgets(nt, e, made, 0);
      ct_cvars_forget(e);
      if (e->self_sends_computed && e->self_sends_computed(e->host, made)) ct_residual_opaque(e);
      else ct_residual_touches(e, made);
      return ct_env_write(e, nm, v, n);
    }
    /* (a lambda or a proc written there: the object the local holds, which the kept code calls) */
    if (nt_int(nt, n, "depth", 0) == 0 && !e->blk && ct_proc_literal(nt, e, nt_ref(nt, n, "value"))) {
      memset(&v, 0, sizeof v);
      v.k = CT_METHOD;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
      return ct_env_write(e, nm, v, n);
    }
    /* `made = attr_accessor(*names)`, and a super that reaches it: what it declares, and an Array of the names */
    int val = nt_ref(nt, n, "value"), nfx0 = e->nfx;
    if (e->self_macro && !e->blk && val >= 0 && (nt_is_super_kind(nt_kind(nt, val)) || (ct_defines_named(nt, val) && is_attr_name(nt_str(nt, val, "name"))))) {
      if (!(nt_is_super_kind(nt_kind(nt, val)) ? ct_exec_super(nt, e, val) : ct_exec_call(nt, e, val)) || e->nfx != nfx0 + 1 ||
          !ct_names_answer(nt, &e->fx[nfx0]) || !ct_effect_answer(e, &e->fx[nfx0], &v)) return 0;
      CtFx *f = ct_fx(e, CT_FX_LOCAL, val);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
      return ct_env_write(e, nm, v, val);
    }
    e->yields = e->more;
    int known = ct_eval(nt, e, nt_ref(nt, n, "value"), &v);
    e->yields = 0;
    if (!known) return 0;
    if (e->self_macro) {   /* the caller may run it as written */
      /* (a String something else holds is that object, not a new one of its bytes: ct_local_made) */
      if (v.k == CT_VALUE && v.mv.k == MV_STR && !v.mv.frozen) v.shared |= ct_str_held_outside(e, v.mv.s);
      CtFx *f = ct_fx(e, CT_FX_LOCAL, n);
      f->name = ct_strdup(nm);
      f->val = v;
      ct_fx_snap(e, f);
    }
    return ct_env_write(e, nm, v, n);
  }
  case NK_IfNode: case NK_UnlessNode: {
    int is_if = nt_kind(nt, n) == NK_IfNode;
    Mv pv;
    if (e->more && !is_if) {
      int k = ct_cvar_unless(nt, e, n);
      if (k >= 0) return k;
    }
    /* (`if block` / `unless block` of the macro's block parameter where the call passes a block literal: a Proc,
       which is true) */
    int pn = nt_ref(nt, n, "predicate");
    const char *pnm = pn >= 0 && nt_kind(nt, pn) == NK_LocalVariableReadNode ? nt_str(nt, pn, "name") : NULL;
    CtVal *pl = pnm ? ct_lookup(e, pnm) : NULL;
    if (pl && pl->k == CT_BLOCK) { memset(&pv, 0, sizeof pv); pv.k = MV_TRUE; }
    else
    if (ct_decides_on_rstr(nt, e, nt_ref(nt, n, "predicate")) || !ct_test(nt, e, nt_ref(nt, n, "predicate"), &pv)) return ct_cond_super(nt, e, n);
    if (mv_truthy(pv) == is_if) return ct_exec(nt, e, nt_ref(nt, n, "statements"));
    int el = nt_ref(nt, n, is_if ? "subsequent" : "else_clause");
    if (el < 0) return 1;
    if (nt_kind(nt, el) == NK_ElseNode) return ct_exec(nt, e, nt_ref(nt, el, "statements"));
    return ct_exec_one(nt, e, el);
  }
  case NK_CaseNode: {
    CtVal v;
    int pred = nt_ref(nt, n, "predicate"), wn = 0;
    if (pred < 0 || ct_decides_on_rstr(nt, e, n) || !ct_eval(nt, e, pred, &v) ||
        (v.k == CT_VALUE ? v.mv.k == MV_REF : !ct_named(e, &v, &(CtNamed){0}))) return 0;
    const int *ws = nt_arr(nt, n, "conditions", &wn);
    for (int i = 0; i < wn; i++) {
      if (nt_kind(nt, ws[i]) != NK_WhenNode) return 0;
      int cn = 0;
      const int *cs = nt_arr(nt, ws[i], "conditions", &cn);
      for (int j = 0; j < cn; j++) {
        int hit = 0;
        if (!ct_when_matches(nt, e, cs[j], &v, &hit)) return 0;
        if (hit) return ct_exec(nt, e, nt_ref(nt, ws[i], "statements"));
      }
    }
    int el = nt_ref(nt, n, "else_clause");
    return el >= 0 ? ct_exec(nt, e, nt_ref(nt, el, "statements")) : 1;
  }
  case NK_SuperNode: case NK_ForwardingSuperNode: return ct_exec_super(nt, e, n);
  case NK_CallNode: {
    if (ct_exec_call(nt, e, n)) return 1;
    /* a core method's answer on a value (`[..].join("_")`, a body's value
       read by its caller): followed when the evaluator knows it */
    int rv = nt_ref(nt, n, "receiver");
    CtVal v;
    if (!e->self_macro || rv < 0 || nt_kind(nt, rv) == NK_SelfNode) return 0;
    if (nt_name_is(nt, n, SYM_FREEZE) && nt_ref(nt, n, "block") < 0) {
      /* `x.freeze` of an Array or Hash as a statement: the object's frozen
         state is the run time's, so the statement runs as written where the
         call stands (a residual); the value is frozen from here on */
      Mv r;
      if (ct_value(nt, e, rv, &r) && (r.k == MV_ARR || r.k == MV_HASH)) {
        if (ct_class_of(r)) ct_env_ran(e, ct_class_of(r), "freeze");   /* (a program's own Array#freeze would do more) */
        ct_mark_frozen(nt, e, rv);
        return 0;
      }
    }
    return ct_eval(nt, e, n, &v) && v.k == CT_VALUE;
  }
  /* an expression that does nothing but answer (a body's value, read by
     the caller), followed when the evaluator knows it */
  case NK_InstanceVariableReadNode: case NK_LocalVariableReadNode: case NK_DefinedNode:
  case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode:
  case NK_OrNode: case NK_AndNode: {
    CtVal v;
    return e->self_macro && ct_eval(nt, e, n, &v);
  }
  default: return 0;
  }
}

/* A statement left as written runs where the call stands: the instance
   variables of self it names it may write, or change the objects they hold
   (`@defaults[name] = d`), as may the locals it reads whose Array or Hash
   an instance variable also holds. The run knows none of those after it. */
static void ct_ivar_forget(CtEnv *e, const char *name) {
  CtVal v; memset(&v, 0, sizeof v); v.mv = mv_undef();
  if (name) ct_env_ivar_set(e, name, v);
}
/* a method that reads its receiver and changes nothing of it */
int ct_readonly_call(const char *nm) {
  static const char *const R[] = {
    "[]", "fetch", "key?", "has_key?", "include?", "member?", "dig", "empty?", "size", "length", "count", "keys", "values",
    "any?", "none?", "all?", "to_h", "to_a", "merge", "slice", "except", "first", "last", "each", "each_pair", "each_with_index",
    "map", "select", "filter", "reject", "filter_map", "inspect", "to_s", "dup", "nil?", "==", "!=", "frozen?", "join", "compact",
    "flatten", "uniq", "sort", "sort_by", "min", "max", "sum", "find", "detect", "index", "find_index", "values_at",
    "fetch_values", "transform_values", "transform_keys", "invert", "key", "group_by", "partition", "reduce", "inject", "freeze",
    "each_with_object", "zip", "take", "drop", "reverse", "class", "is_a?", "kind_of?", "respond_to?", "hash", "eql?", "equal?",
    NULL };
  for (int i = 0; nm && R[i]; i++) if (strcmp(R[i], nm) == 0) return 1;
  return 0;
}
/* a read-only method whose answer is not its receiver and holds nothing
   of what its receiver holds (a Boolean, an Integer, a new String, a class).
   Any other read-only method's answer may be the receiver itself (`to_h` of
   a Hash, `each`), an object it holds (`[]`, `first`, `fetch`), or a new
   Array or Hash of those (`values`, `select`, `dup`): where the answer
   goes, the receiver's object goes too */
int ct_scalar_call(const char *nm) {
  static const char *const S[] = {
    "key?", "has_key?", "include?", "member?", "empty?", "size", "length", "count", "any?", "none?", "all?", "nil?", "==", "!=",
    "frozen?", "index", "find_index", "inspect", "to_s", "join", "class", "is_a?", "kind_of?", "respond_to?", "hash", "eql?",
    "equal?", NULL };
  for (int i = 0; nm && S[i]; i++) if (strcmp(S[i], nm) == 0) return 1;
  return 0;
}
/* a method that stores its arguments in its receiver */
static int ct_store_call(const char *nm) {
  static const char *const S[] = { "[]=", "<<", "push", "append", "store", "unshift", "prepend", "insert", "merge!", "update",
                                   "concat", "replace", NULL };
  for (int i = 0; nm && S[i]; i++) if (strcmp(S[i], nm) == 0) return 1;
  return 0;
}
/* ...one that copies what its argument holds, not the argument itself */
static int ct_copy_call(const char *nm) {
  static const char *const S[] = { "concat", "replace", "merge!", "update", NULL };
  for (int i = 0; nm && S[i]; i++) if (strcmp(S[i], nm) == 0) return 1;
  return 0;
}
static int ct_literal_kind(NodeKind k);
/* the instance variable or frame local node id reads, by name (`(@names ||= [])`, too); NULL for another node */
static const char *ct_holder(const NodeTable *nt, int id) {
  if (id < 0) return NULL;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_InstanceVariableOrWriteNode) return ct_literal_kind(nt_kind(nt, nt_ref(nt, id, "value"))) ? nt_str(nt, id, "name") : NULL;
  return k == NK_InstanceVariableReadNode || k == NK_LocalVariableReadNode ? nt_str(nt, id, "name") : NULL;
}
static int ct_literal_kind(NodeKind k) {
  return k == NK_ArrayNode || k == NK_HashNode || k == NK_StringNode || k == NK_SymbolNode || k == NK_IntegerNode || k == NK_FloatNode ||
         k == NK_InterpolatedStringNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode;
}
/* does node id read an instance variable or local named nm, anywhere under it */
static int ct_names_holder(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  const char *h = ct_holder(nt, id);
  if (h && strcmp(h, nm) == 0) return 1;
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) if (ct_names_holder(nt, nt_ref_at(nt, id, i), nm)) return 1;
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) if (ct_names_holder(nt, v[j], nm)) return 1;
  }
  return 0;
}
/* The run no longer knows the contents of Array or Hash m: a statement
   left as written may change it, or an Array or Hash it holds (its
   contents are still the one object, which the call's statements write
   once: CtVal.stale). Nor those of a local or instance variable sharing an
   Array or Hash with it: one holding m (`x = parts; x << "y"`; `opts` when
   `opts[:names]` is written), one m holds (`arr = opts[:names]` when `opts`
   is written), or one holding what m holds. A caller's local restored
   later is marked from e->stale (ct_run_macro_as). */
static void ct_stale_obj(CtEnv *e, Mv m) {
  if (m.k != MV_ARR && m.k != MV_HASH) return;
  for (int i = 0; i < e->nivar; i++)
    if (e->ivar[i].v.k == CT_VALUE && mv_shares(e->ivar[i].v.mv, m)) ct_ivar_forget(e, e->ivar[i].name);
  for (int i = 0; i < e->nloc; i++)
    if (e->loc[i].v.k == CT_VALUE && mv_shares(e->loc[i].v.mv, m)) { e->loc[i].v.stale = 1; e->loc[i].v.inner = 0; }
  e->stale = ct_grow(e->stale, &e->cstale, e->nstale + 1, sizeof *e->stale);
  e->stale[e->nstale++] = m;
}
static void ct_local_stale(CtEnv *e, const char *nm) {
  CtVal *v = nm ? ct_lookup(e, nm) : NULL;
  if (v && v->k == CT_VALUE) ct_stale_obj(e, v->mv);
}
/* Does node read a local holding a String a statement left as written
   handed on (CtEnv.rstr)? The run went on knowing the bytes it held
   before, which that code may have changed (`s << "z"`, a method of the
   program's appending to its argument): a branch decided on them may not
   be the one CRuby takes, and is left to run as written. A local holding
   such a String inside an Array or Hash (`a = [s]; s << "z"; if a[0] ==
   "ab"`) is read the same way. */
static int ct_mv_holds_rstr(const CtEnv *e, Mv m) {
  if (m.k != MV_STR && m.k != MV_ARR && m.k != MV_HASH) return 0;
  if (e->rstr_all) return 1;
  for (int i = 0; i < e->nrstr; i++) {
    int budget = 4096;
    if (ct_mv_has_str(m, e->rstr[i], 0, &budget)) return 1;
  }
  return 0;
}
/* remember the unfrozen Strings m is or holds as handed on; past a depth,
   a number of elements (budget, NULL for a String alone) or a number of
   Strings remembered, any String may be among them */
#define CT_RSTR_MAX 4096
static void ct_rstr_add(CtEnv *e, Mv m, int depth, int *budget) {
  if (m.k == MV_STR) {
    if (m.frozen) return;
    if ((budget && --*budget < 0) || e->nrstr >= CT_RSTR_MAX) { e->rstr_all = 1; return; }
    for (int i = 0; i < e->nrstr; i++) if (e->rstr[i] == m.s) return;
    e->rstr = ct_grow(e->rstr, &e->crstr, e->nrstr + 1, sizeof *e->rstr);
    e->rstr[e->nrstr++] = m.s;
    return;
  }
  if (m.k != MV_ARR && m.k != MV_HASH) return;
  if (!budget || depth > 16 || --*budget < 0) { e->rstr_all = 1; return; }
  int n = m.k == MV_HASH ? 2 * m.n : m.n;
  for (int i = 0; i < n; i++) ct_rstr_add(e, m.a[i], depth + 1, budget);
}
static int ct_decides_on_rstr(const NodeTable *nt, CtEnv *e, int id) {
  if (id < 0 || (!e->nrstr && !e->rstr_all)) return 0;
  if (nt_kind(nt, id) == NK_LocalVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    CtVal *v = nm ? ct_lookup(e, nm) : NULL;
    return v && v->k == CT_VALUE && ct_mv_holds_rstr(e, v->mv);
  }
  if (nt_kind(nt, id) == NK_InstanceVariableReadNode) {
    const char *nm = nt_str(nt, id, "name");
    const CtLocal *l = nm ? ct_ivar(e, nm) : NULL;
    return l && l->v.k == CT_VALUE && ct_mv_holds_rstr(e, l->v.mv);
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) if (ct_decides_on_rstr(nt, e, nt_ref_at(nt, id, i))) return 1;
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) if (ct_decides_on_rstr(nt, e, v[j])) return 1;
  }
  return 0;
}
static void ct_escape(CtEnv *e, Mv obj, const char *into, int direct) {
  e->esc = ct_grow(e->esc, &e->cesc, e->nesc + 1, sizeof *e->esc);
  e->esc[e->nesc].obj = obj;
  e->esc[e->nesc].into = ct_strdup(into);
  e->esc[e->nesc++].direct = direct;
}
/* the methods that show value m, its own and those of what it holds, ran */
static void ct_shown(CtEnv *e, Mv m, int depth) {
  const char *cn = ct_class_of(m);
  if (cn) { ct_env_ran(e, cn, "to_s"); ct_env_ran(e, cn, "inspect"); }
  if ((m.k != MV_ARR && m.k != MV_HASH) || depth > 16) return;
  for (int i = 0, n = (m.k == MV_HASH ? 2 : 1) * m.n; i < n; i++) ct_shown(e, m.a[i], depth + 1);
}
static int ct_prints_known(const NodeTable *nt, CtEnv *e, int id);
/* ...for each entry of an Array it knows (`names.each { |n| puts n }`) */
static int ct_prints_each(const NodeTable *nt, CtEnv *e, int id) {
  int blk = nt_ref(nt, id, "block"), bp = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "parameters") : -1;
  int ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1, body = ps >= 0 ? nt_ref(nt, blk, "body") : -1, rn = 0, sn = 0, an = 0, more = 0;
  const int *req = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL, *ss = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &sn) : NULL;
  const char *pn = rn == 1 && nt_kind(nt, req[0]) == NK_RequiredParameterNode ? nt_str(nt, req[0], "name") : NULL;
  static const char *const other[] = { "optionals", "keywords", "posts" };
  for (int i = 0; ps >= 0 && i < 3; i++) { int n = 0; nt_arr(nt, ps, other[i], &n); more += n; }
  if (bp >= 0) { int n = 0; nt_arr(nt, bp, "locals", &n); more += n; }
  ct_args(nt, id, &an);
  Mv arr;
  if (!pn || !sn || an || more || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0 || nt_safe_nav(nt, id) ||
      ct_lookup(e, pn) || !ct_value(nt, e, nt_ref(nt, id, "receiver"), &arr) || arr.k != MV_ARR || arr.n > 64) return 0;
  int ok = 1, nloc = e->nloc;
  e->blk++;
  for (int i = 0; i < arr.n && ok; i++) {
    CtVal v; memset(&v, 0, sizeof v);
    v.mv = arr.a[i];
    ok = ct_env_set(e, pn, ct_element_val(v));
    for (int j = 0; j < sn && ok; j++) ok = ct_step(e) && ct_prints_known(nt, e, ss[j]);
  }
  e->blk--;
  ct_drop_locals(e, nloc);
  if (ok) ct_env_ran(e, "Array", "each");
  return ok;
}
/* Does node id write values the run knows with Kernel's puts, print or p (`puts "#{name} #{names}"`)? It changes
   and keeps nothing. */
static int ct_prints_known(const NodeTable *nt, CtEnv *e, int id) {
  int an = 0;
  if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") >= 0 && !strcmp(nt_str(nt, id, "name"), "each")) return ct_prints_each(nt, e, id);
  const char *nm = nt_kind(nt, id) == NK_CallNode ? nt_str(nt, id, "name") : NULL;
  if (!nm || !is_stmt_output_name(nm) || nt_ref(nt, id, "receiver") >= 0 || nt_ref(nt, id, "block") >= 0) return 0;
  const int *av = ct_args(nt, id, &an);
  if (an < 0 || !ct_self_core(nt, e, id, nm)) return 0;
  for (int i = 0; i < an; i++) {
    Mv m;
    if (!ct_value(nt, e, av[i], &m) || mv_holds_ref(m)) return 0;
    ct_shown(e, m, 0);
  }
  return 1;
}
/* Phase one of a statement left as written: may it change an object that
   escaped from an earlier one? A call of a method that is not read-only
   on self (a method of the program's: anything), on a value the run does
   not hold (a call's answer, a constant, a block's parameter), a call with a
   block on a holder, or a store on a holder an object escaped
   into (`@opts[:x] = 1` after `@opts = kwargs`, `@params[n][1][:x] = 1`
   after `@params[n] = [type, kwargs]`): the objects that escaped there are
   stale, in every local holding them. A store into a holder changes the
   holder alone, so only an object that is the holder's value itself
   (direct) is changed by it. */
static void ct_residual_mutates(const NodeTable *nt, CtEnv *e, int id) {
  if (id < 0) return;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode ||
      (e->nesc && ct_prints_known(nt, e, id))) return;
  if (k == NK_CallNode && e->nesc && (!ct_readonly_call(nt_str(nt, id, "name")) || nt_ref(nt, id, "block") >= 0)) {
    int rv = nt_ref(nt, id, "receiver");
    const char *h = ct_holder(nt, rv);
    int store = ct_store_call(nt_str(nt, id, "name")) && nt_ref(nt, id, "block") < 0;
    /* (a local the frame does not hold -- a block's parameter, `v << :b` in
       `@saved.each_pair { |_, v| ... }`, or one the statement writes -- may be
       anything that escaped; a call with a block on a holder hands the block
       what the holder holds) */
    if (h && h[0] != '@' && !ct_lookup(e, h)) h = NULL;
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode || (!h && !ct_literal_kind(nt_kind(nt, rv)))) {
      for (int i = 0; i < e->nesc; i++) ct_stale_obj(e, e->esc[i].obj);
    }
    else if (h)
      for (int i = 0; i < e->nesc; i++)
        /* (what a constant holds, a variable may: `t = LIST`) */
        if (ct_const_word(e->esc[i].into) || (strcmp(e->esc[i].into, h) == 0 && (!store || e->esc[i].direct))) ct_stale_obj(e, e->esc[i].obj);
    /* (a receiver that is a call on a holder the objects escaped into: `@params[n][1]`) */
    if (rv >= 0 && !h && !ct_literal_kind(nt_kind(nt, rv)))
      for (int i = 0; i < e->nesc; i++) if (ct_names_holder(nt, rv, e->esc[i].into)) ct_stale_obj(e, e->esc[i].obj);
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) ct_residual_mutates(nt, e, nt_ref_at(nt, id, i));
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) ct_residual_mutates(nt, e, v[j]);
  }
}
/* Phase two: where does the statement take the frame's Arrays and Hashes,
   and which of self's instance variables does it name? A read as the
   receiver of a read-only method whose answer is a scalar (`opts.key?(k)`,
   `names.size`) or under a splat of scalars (the callee gets a copy)
   changes nothing.
   One stored -- the value of an instance variable or local write, an
   argument of a store into a holder (`@params[name] = [type, kwargs]`),
   itself or inside an Array or Hash the statement makes -- escaped into
   that holder, as did the Arrays or Hashes a splat of it hands on
   (`[*opts[:items]]`); so did the receiver of a read-only method whose answer may
   be it or hold what it holds (`@opts = opts.to_h`, `@first = names[0]`).
   Any other read -- a plain argument of a call (the callee may change it),
   the receiver of a method that is not read-only (`parts << x`, a store
   into the local itself), the holder an accessor chain under such a call
   starts from (`opts[:names] << x`), the receiver of a call with a block
   (the block takes what it is given anywhere) -- is stale at once. An
   instance variable the statement names is not known after it, and the
   Array or Hash it held goes where a local's would.
   mut: the node is the receiver of such a call, or of an accessor under one */
typedef struct { const char *into; int direct, keep, arg, mut; } CtResCtx;
/* code the run does not follow may have removed a class variable it set */
static void ct_cvars_forget(CtEnv *e) {
  while (e->ncvs) free(e->cvs[--e->ncvs]);
}
/* code that may run any method of the program's with the class as self ran:
   none of self's instance variables is known after it, and the objects they
   held, and those that escaped into them, may have changed */
static void ct_ivars_open(CtEnv *e) {
  ct_cvars_forget(e);
  for (int i = 0; i < e->nivar; i++) {
    Mv m = e->ivar[i].v.k == CT_VALUE ? e->ivar[i].v.mv : mv_undef();
    if (m.k == MV_STR) ct_rstr_add(e, m, 0, NULL);
    if (m.k == MV_ARR || m.k == MV_HASH) { int budget = 4096; ct_rstr_add(e, m, 0, &budget); ct_stale_obj(e, m); }
    ct_ivar_forget(e, e->ivar[i].name);
  }
  /* (and what escaped into them, an ivar forgotten since included: `@saved = opts`) */
  for (int i = 0; i < e->nesc; i++) ct_stale_obj(e, e->esc[i].obj);
  e->ivar_open = 1;
}
/* The frame's locals after such code: each Array or Hash may be one it was
   handed or reached (an instance variable's, read into the local before:
   `s = @sfx; go(:z)`), and is stale. An unfrozen String is handed on
   (CtEnv.rstr): the run decides no branch on it, and a method named by it
   is guarded where the call stands (ct_str_guarded). A caller's are marked
   when its callee's frame ends (ct_run_macro_as) */
static void ct_locals_opaque(CtEnv *e) {
  for (int i = 0; i < e->nloc; i++) {
    CtVal *v = &e->loc[i].v;
    if (v->k != CT_VALUE) continue;
    if (v->mv.k == MV_STR) ct_rstr_add(e, v->mv, 0, NULL);
    if (v->mv.k != MV_ARR && v->mv.k != MV_HASH) continue;
    int budget = 4096;
    ct_rstr_add(e, v->mv, 0, &budget);
    ct_stale_obj(e, v->mv);
    v->stale = 1; v->inner = 0;
  }
}
/* A statement left as written that may reach a send of a computed name
   (CtEnv.self_sends_computed): the send runs a method the program picks
   at run time, which may change any object it can reach, as a block run
   with the class as self may, and more: an Array, Hash or String the
   macro holds, wherever it came from */
static void ct_residual_opaque(CtEnv *e) {
  ct_ivars_open(e);
  ct_locals_opaque(e);
  e->opaque++;
}
/* A statement left as written calls code the run does not follow
   (`Base.flip`, `declare(name)`): an instance variable of self that code
   writes is not known after it, nor is one it reads that holds an object,
   which it may change (`Base.list << x`), or any local that holds the same */
static void ct_residual_touches(CtEnv *e, int stmt) {
  const char *const *nm = NULL;
  const unsigned char *wr = NULL;
  if (!e->self_touches) return;
  int n = e->self_touches(e->host, stmt, &nm, &wr);
  if (n < 0) { ct_residual_opaque(e); return; }
  for (int i = 0; i < n; i++) {
    const CtLocal *l = ct_ivar(e, nm[i]);
    Mv m = l && l->v.k == CT_VALUE ? l->v.mv : mv_undef();
    int obj = m.k == MV_ARR || m.k == MV_HASH || (m.k == MV_STR && !m.frozen);
    if (!wr[i] && !obj) continue;
    if (m.k == MV_STR) ct_rstr_add(e, m, 0, NULL);
    if (m.k == MV_ARR || m.k == MV_HASH) { int budget = 4096; ct_rstr_add(e, m, 0, &budget); ct_stale_obj(e, m); }
    for (int j = 0; j < e->nesc; j++) if (strcmp(e->esc[j].into, nm[i]) == 0) ct_stale_obj(e, e->esc[j].obj);
    ct_ivar_forget(e, nm[i]);
  }
}
static void ct_residual_takes(const NodeTable *nt, CtEnv *e, int id, CtResCtx x) {
  if (id < 0) return;
  NodeKind k = nt_kind(nt, id);
  CtResCtx top = { NULL, 0, 0, 0, 0 }, in = x;
  switch (k) {
  case NK_DefNode: case NK_ClassNode: case NK_ModuleNode: case NK_SingletonClassNode: return;
  case NK_InstanceVariableReadNode: {
    /* its Array or Hash goes where a local's would (`@b = @a; @b[:k] = v`);
       a read the receiver of a scalar read-only method (`@a.size`) changes
       nothing and the variable stays known. One the run does not know
       hands on what escaped into it (`@b = @a` after `@a = opts`, `@a`
       forgotten since): the objects escape into the new holder, or are
       stale where the read is not kept */
    const char *nm = nt_str(nt, id, "name");
    const CtLocal *l = nm ? ct_ivar(e, nm) : NULL;
    Mv m = l && l->v.k == CT_VALUE ? l->v.mv : mv_undef();
    if (x.keep || !nm) return;
    if (m.k == MV_STR) ct_rstr_add(e, m, 0, NULL);   /* (a local may hold it too: `@s = s; Reg.add(@s)`) */
    if (m.k == MV_ARR || m.k == MV_HASH) {
      int budget = 4096;
      ct_rstr_add(e, m, 0, &budget);
      if (x.into) ct_escape(e, m, x.into, x.direct);
      else ct_stale_obj(e, m);
    }
    else if (m.k == MV_UNDEF)
      for (int i = 0, n = e->nesc; i < n; i++) {
        if (strcmp(e->esc[i].into, nm) != 0) continue;
        if (x.into) ct_escape(e, e->esc[i].obj, x.into, x.direct && e->esc[i].direct);
        else ct_stale_obj(e, e->esc[i].obj);
      }
    ct_ivar_forget(e, nm);
    return;
  }
  case NK_InstanceVariableWriteNode: case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableOrWriteNode:
  case NK_InstanceVariableAndWriteNode:
    ct_ivar_forget(e, nt_str(nt, id, "name"));
    in = top; in.into = x.mut ? NULL : nt_str(nt, id, "name"); in.direct = 1;   /* (`(@a = names) << x` changes the value) */
    ct_residual_takes(nt, e, nt_ref(nt, id, "value"), in);
    return;
  case NK_InstanceVariableTargetNode: ct_ivar_forget(e, nt_str(nt, id, "name")); return;
  case NK_LocalVariableWriteNode: case NK_LocalVariableOperatorWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
    in = top; in.into = x.mut ? NULL : nt_str(nt, id, "name"); in.direct = 1;
    ct_residual_takes(nt, e, nt_ref(nt, id, "value"), in);
    return;
  case NK_LocalVariableReadNode: {
    const char *nm = nt_str(nt, id, "name");
    CtVal *v = nm ? ct_lookup(e, nm) : NULL;
    /* (the call's block, which a call passed it may run here with the class
       as self: any of self's instance variables it may write, as a method
       it calls may (`@flag = true` is the class's ivar setter by then), and
       change the objects they hold. None is known after it) */
    if (v && v->k == CT_BLOCK) {
      ct_ivars_open(e);
      return;
    }
    if (v && v->k == CT_VALUE && v->mv.k == MV_STR && !v->mv.frozen && !x.keep) {
      ct_rstr_add(e, v->mv, 0, NULL);
      return;
    }
    if (!v || v->k != CT_VALUE || (v->mv.k != MV_ARR && v->mv.k != MV_HASH) || x.keep) return;
    /* (the Strings it holds are handed on with it: `Reg.add(a)` may append to `a[0]`) */
    { int budget = 4096; ct_rstr_add(e, v->mv, 0, &budget); }
    if (x.into) ct_escape(e, v->mv, x.into, x.direct);
    else ct_local_stale(e, nm);
    return;
  }
  case NK_CallNode: {
    if (!x.into && !x.arg && !x.mut && ct_prints_known(nt, e, id)) return;
    int rv = nt_ref(nt, id, "receiver"), an = 0, blk = nt_ref(nt, id, "block");
    const char *nm = nt_str(nt, id, "name"), *h = ct_holder(nt, rv);
    const int *av = nt_call_args(nt, id, &an);
    CtResCtx r = top, a = top;
    /* (a store into a holder: the holder's own object changes, and the arguments escape into it) */
    if (h && ct_store_call(nm)) { a.into = h; a.direct = 1; }
    else {
      a.arg = 1;
      if (x.mut || blk >= 0 || !ct_readonly_call(nm)) r.mut = 1;
      else if (ct_scalar_call(nm) || !(x.into || x.arg || x.keep)) r.keep = 1;   /* (an answer dropped goes nowhere) */
      else { r = x; r.direct = x.into ? 1 : x.direct; }   /* the answer may be the receiver: it goes where the answer goes */
    }
    ct_residual_takes(nt, e, rv, r);
    for (int i = 0; i < an; i++) {
      Mv m;
      if (h && ct_copy_call(nm) && ct_value(nt, e, av[i], &m) && (m.k == MV_ARR || m.k == MV_HASH) && !mv_holds_container(m)) {
        int budget = 4096;   /* (its Strings are handed on, as a splat's are) */
        ct_rstr_add(e, m, 0, &budget);
      }
      else ct_residual_takes(nt, e, av[i], a);
    }
    if (blk >= 0) ct_residual_takes(nt, e, nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : blk, top);
    return;
  }
  case NK_SplatNode: case NK_AssocSplatNode: {
    /* the callee or the new Array gets a copy of the Array or Hash, but its
       elements themselves: one holding an Array or Hash goes where the
       splat goes, not as the holder's value (direct); one of scalars alone
       is kept */
    int ex = nt_ref(nt, id, k == NK_SplatNode ? "expression" : "value");
    CtVal v;
    in = x; in.direct = 0;
    if (ct_eval(nt, e, ex, &v) && v.k == CT_VALUE && (v.mv.k == MV_ARR || v.mv.k == MV_HASH)) {
      /* (the Strings among the elements are handed on themselves: `Reg.add(*args)` may append to `args[0]`) */
      int budget = 4096;
      ct_rstr_add(e, v.mv, 0, &budget);
      if (!mv_holds_container(v.mv)) in.keep = 1;
      /* a local's Array or Hash, spread into a call that goes nowhere else
         (`proxy.add(name, **opts)`): the callee's copy holds the same
         elements, so the Arrays and Hashes among them are stale, but the
         local's own entries are as they were (CtVal.inner: a read of an
         entry that is no container still answers) */
      else if (!x.into && nt_kind(nt, ex) == NK_LocalVariableReadNode && nt_str(nt, ex, "name")) {
        CtVal *lv = ct_lookup(e, nt_str(nt, ex, "name"));
        int was = !lv || lv->stale;
        for (int i = 0, n = (v.mv.k == MV_HASH ? 2 : 1) * v.mv.n; i < n; i++)
          if (v.mv.a[i].k == MV_ARR || v.mv.a[i].k == MV_HASH) ct_stale_obj(e, v.mv.a[i]);
        lv = ct_lookup(e, nt_str(nt, ex, "name"));
        if (lv && !was && lv->k == CT_VALUE) { lv->stale = 1; lv->inner = 1; }
        return;
      }
    }
    ct_residual_takes(nt, e, ex, in);
    return;
  }
  case NK_ArrayNode: case NK_HashNode: case NK_KeywordHashNode: case NK_AssocNode: in.direct = 0; break;
  case NK_EmbeddedStatementsNode: {
    /* (`"#{names}"`: the bytes of an Array or Hash of values the run knows, which its own to_s reads) */
    int one = ct_single(nt, nt_ref(nt, id, "statements"));
    Mv m;
    if (nt_kind(nt, one) != NK_LocalVariableReadNode || !ct_value(nt, e, one, &m) || mv_holds_ref(m)) break;
    ct_shown(e, m, 0);
    return;
  }
  default: break;
  }
  for (int i = 0, nr = nt_num_refs(nt, id); i < nr; i++) ct_residual_takes(nt, e, nt_ref_at(nt, id, i), in);
  for (int i = 0, na = nt_num_arrs(nt, id); i < na; i++) {
    int n = 0;
    const int *v = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++) ct_residual_takes(nt, e, v[j], in);
  }
}
/* statement stmt, left as written, ran: what the run knows after it.
   plain: a write of self's instance variable whose value the run holds */
static void ct_residual_forgets(const NodeTable *nt, CtEnv *e, int stmt, int plain) {
  if (!e->self_name) return;
  ct_residual_mutates(nt, e, stmt);
  if (!plain) { ct_residual_takes(nt, e, stmt, (CtResCtx){ NULL, 0, 0, 0, 0 }); return; }
  CtResCtx in = { nt_str(nt, stmt, "name"), 1, 0, 0, 0 };
  ct_residual_takes(nt, e, nt_ref(nt, stmt, "value"), in);
}

/* ...for a store into the object self's instance variable, or the constant, iv holds (ct_store_only): that object alone
   changes, and what is stored may be reached through it from now on */
static void ct_store_forgets(const NodeTable *nt, CtEnv *e, int stmt, const char *iv) {
  int n = 0;
  const int *av = nt_call_args(nt, stmt, &n);
  const CtLocal *l = ct_ivar(e, iv);
  if (l && l->v.k == CT_VALUE && (l->v.mv.k == MV_ARR || l->v.mv.k == MV_HASH)) ct_stale_obj(e, l->v.mv);
  /* (the variable may hold what a constant does, `@last = LISTS.last`; a constant's own value, written where it is
     (ct_const_container), is nothing that was stored) */
  int into_const = ct_const_word(iv);
  for (int i = 0; i < e->nesc && !into_const; i++)
    if (ct_const_word(e->esc[i].into) || (strcmp(e->esc[i].into, iv) == 0 && e->esc[i].direct)) ct_stale_obj(e, e->esc[i].obj);
  int copies = ct_copy_call(nt_str(nt, stmt, "name"));
  for (int i = 0; i < n; i++) {
    int a = ct_store_arg(nt, e, av[i]);
    Mv m;
    if (copies && ct_value(nt, e, a, &m) && (m.k == MV_ARR || m.k == MV_HASH) && !mv_holds_container(m)) {
      int budget = 4096;   /* (its elements are stored, not the Array or Hash itself) */
      ct_rstr_add(e, m, 0, &budget);
    }
    else ct_residual_takes(nt, e, a, (CtResCtx){ iv, 1, 0, 0, 0 });
  }
  if (!into_const) ct_ivar_forget(e, iv);
}

/* Is statement n Kernel#raise on self (`raise ArgumentError, "..."`)? What
   the macro, and the macros that called it, hold after it does not run. */
static int ct_raises(const NodeTable *nt, CtEnv *e, int n) {
  const char *name = nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  int raises = name && (strcmp(name, "raise") == 0 || strcmp(name, "fail") == 0) && nt_ref(nt, n, "block") < 0 &&
               ct_self_core(nt, e, n, name);
  if (raises && e->raise_plain && !e->plain_raise_fx) e->plain_raise_fx = e->nfx + 1;
  return raises && !e->raise_plain;
}

/* does a local of the frame running or an instance variable of self hold an
   object the program can change that value m is, or holds */
static int ct_mutable_held(const CtEnv *e, Mv m, int *budget) {
  if (m.k == MV_STR) return !m.frozen && ct_str_held(e, m.s, NULL);
  if (m.k != MV_ARR && m.k != MV_HASH) return 0;
  if (--*budget < 0 || ct_held(e, m, NULL)) return 1;
  int n = m.k == MV_HASH ? 2 * m.n : m.n;
  for (int i = 0; i < n; i++) if (ct_mutable_held(e, m.a[i], budget)) return 1;
  return 0;
}
typedef struct { const CtFx *f; } CtSnapRead;
static NtWalkAction ct_reads_mutable_cb(const NodeTable *nt, int id, int depth, void *ud) {
  const CtFx *f = ((CtSnapRead *)ud)->f;
  const char *nm = nt_kind(nt, id) == NK_LocalVariableReadNode ? nt_str(nt, id, "name") : NULL;
  (void)depth;
  for (int i = 0; nm && i < f->nsnap; i++)
    if (!strcmp(f->snap[i].name, nm) && f->snap[i].v.k == CT_VALUE &&
        (mv_holds_mutable(f->snap[i].v.mv) || f->snap[i].v.mv.k == MV_ARR || f->snap[i].v.mv.k == MV_HASH ||
         (f->snap[i].v.mv.k == MV_STR && !f->snap[i].v.mv.frozen))) return NT_WALK_STOP;
  return NT_WALK_CONTINUE;
}
/* May a constant the run set, in a loop or with a loop running now, hold an object the program can change that the
   run goes on reading? Code the run does not follow may change it through
   the constant (`const_set(:S, s); change; define_method(s) { }`). */
static int ct_const_shares(const NodeTable *nt, const CtEnv *e) {
  for (int i = 0; i < e->nfx; i++) {
    const CtFx *f = &e->fx[i];
    if (f->k != CT_FX_CONST_SET || !(e->looping || f->looped)) continue;
    CtSnapRead r = { f };
    int budget = 4096;
    if (f->vcode) { if (nt_walk_preorder(nt, f->vcode - 1, ct_reads_mutable_cb, &r)) return 1; }
    else if (f->val.k != CT_VALUE) continue;
    else if (f->frame != e->frame ? f->val.mv.k == MV_ARR || f->val.mv.k == MV_HASH || (f->val.mv.k == MV_STR && !f->val.mv.frozen)
                                  : ct_mutable_held(e, f->val.mv, &budget)) return 1;
  }
  return 0;
}

/* In a macro's frame, a statement not followed runs as written where the
   call stands, if the caller can let it: what it did (the effects from nfx
   on) is undone. One in a loop's block does so in each round, and reads the
   round's locals (ct_fx_round); a raise there ends the run. */
static int ct_leave_stmt(const NodeTable *nt, CtEnv *e, int stmt, int nfx) {
  if (e->dead || (e->more && e->nfx > nfx)) { e->dead = 1; return 0; }
  if (!e->self_macro || nt_kind(nt, stmt) == NK_ReturnNode) return 0;   /* (a return is the frame's, not the class body's) */
  while (e->nfx > nfx) ct_fx_clear(&e->fx[--e->nfx]);
  if (e->blk && (e->raised || nt_kind(nt, stmt) != NK_CallNode)) { e->dead = 1; return 0; }
  if (ct_const_shares(nt, e)) { e->dead = 1; return 0; }
  e->raised = 0;
  CtFx *f = ct_fx(e, CT_FX_RESIDUAL, stmt);
  ct_fx_snap(e, f);
  if (e->blk) ct_fx_round(e, f);
  if (ct_raises(nt, e, stmt)) {
    if (e->blk) { e->dead = 1; return 0; }
    e->raised = stmt + 1; e->raise_at = stmt; e->raise_unsure = 0;
    return 1;
  }
  const char *iv = e->self_name ? ct_store_only(nt, e, stmt) : NULL;
  if (iv) ct_store_forgets(nt, e, stmt, iv);
  else ct_residual_forgets(nt, e, stmt, nt_kind(nt, stmt) == NK_InstanceVariableWriteNode);
  ct_cvars_forget(e);
  if (iv) return 1;
  if (nt_kind(nt, stmt) == NK_InstanceVariableWriteNode &&
      nt_kind(nt, nt_ref(nt, stmt, "value")) == NK_LocalVariableReadNode)
    ; /* ct_exec_one already updated e->ivar and ct_residual_forgets handled escapes; no calls to scan */
  else if (e->self_sends_computed && e->self_sends_computed(e->host, stmt)) ct_residual_opaque(e);
  else ct_residual_touches(e, stmt);
  return 1;
}

int ct_exec(const NodeTable *nt, CtEnv *e, int stmts) {
  if (stmts < 0) return 1;
  if (nt_kind(nt, stmts) != NK_StatementsNode) return 0;
  int n = 0;
  const int *b = nt_arr(nt, stmts, "body", &n);
  for (int i = 0; i < n && !e->returning && !e->leaves && !e->raised; i++) {
    int nfx = e->nfx;
    if (ct_exec_one(nt, e, b[i]) && !e->dead) continue;
    if (!ct_leave_stmt(nt, e, b[i], nfx)) return 0;
  }
  return 1;
}
