/* analyze_desugar_sce.c -- a class body elaborated at compile time: a string
   class_eval whose text is known, `attr_accessor(*FLAGS)`, a body's loop
   over a literal table unrolled, the hooks a body's graft would bypass
   (sce_*), and the Forwardable / SingleForwardable lowering its steps run
   (fw_*). Moved from analyze_desugar.c unchanged. */
#include "builtin_ops.h"
#include "analyze_internal.h"
#include "ct_value.h"
#include "value_pos.h"
#include "value_origin.h"
#include "call_plan.h"
#include "sp_buf.h"
#include "sp_strtab.h"
#include "implied_calls.h"
#include "method_table_check.h"
#include "pre_const.h"
#include "ct_eval.h"
#include <stdio.h>
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>

/* Per-Compiler caches owned by analyze_desugar_sce.c (c->an_sce); allocated
   lazily on first use and released by analyze_sce_caches_free(c). */
typedef struct AnSceCaches {
  struct { const NodeTable *nt; int body, count, ans; unsigned version; unsigned long edits; } step_deleg;
  struct { const NodeTable *nt; int count, n, cap; unsigned ver, kver; int *ids; } dmu_reflect;
  struct { const NodeTable *nt; int upto; ANameHash names; } opens_cls;
  struct { const NodeTable *nt; unsigned cver, kver; int n, cap; int *ids; } core_reopen;
  struct {
    const NodeTable *nt;
    unsigned shape;
    int nclasses, done_mod, done_cls;
    ANameHash mod_names;
    ANameHash cls_names;
    char *cn;
  } bib;
} AnSceCaches;

static AnSceCaches *an_sce_get(Compiler *c) {
  if (!c->an_sce) {
    c->an_sce = sp_xcalloc(1, sizeof *c->an_sce);
    c->an_sce->step_deleg.body = -1;
  }
  return c->an_sce;
}

static void bib_reset(AnSceCaches *sc) {
  anh_free_owned(&sc->bib.mod_names);
  anh_free_owned(&sc->bib.cls_names);
  free(sc->bib.cn); sc->bib.cn = NULL;
  sc->bib.done_mod = sc->bib.done_cls = 0;
}

void analyze_sce_caches_free(Compiler *c) {
  AnSceCaches *sc = c->an_sce;
  if (!sc) return;
  free(sc->dmu_reflect.ids);
  anh_free(&sc->opens_cls.names);
  free(sc->core_reopen.ids);
  bib_reset(sc);
  free(sc);
  c->an_sce = NULL;
}

/* ---- a string class_eval whose text is known at compile time ----
   `class_eval <<-RUBY ... RUBY` in a class or module body, either plain or
   stamped out per element of a literal array:
     METHODS = %w[a b]
     METHODS.each do |m|
       class_eval <<-RUBY, __FILE__, __LINE__ + 1
         def #{m}(...) = dispatch(:#{m}, ...)
       RUBY
     end
   is the code it spells, so the text is built per element (an
   interpolation must be the loop variable, or its to_s / upcase /
   downcase / capitalize), parsed as CRuby parses an eval's text
   (sp_parse_snippet_in) and grafted into the body in place of the
   statement (sce_graft). The text runs in the body's frame: it reads and
   writes the body's locals, and the locals it makes are its own, named
   apart; `__LINE__` and `__FILE__` answer the eval's line and path, as its
   arguments give them, while the grafted nodes carry the site's line and
   file. A class_eval of known text among the text's statements is grafted
   in turn, in the frame the text makes. Anything else stays a runtime
   eval, which is refused as before. */
/* Are class_eval call st's file and line arguments ones the graft reads
   without running them (`__FILE__`, a string, `__LINE__`, `__LINE__ + 1`,
   an integer)? Its arguments in *av (*an of them, the text first) */
static int sce_eval_args(const NodeTable *nt, int st, const int **avp, int *anp) {
  int an = 0; int args = nt_ref(nt, st, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  *avp = av; *anp = an;
  if (an < 1 || an > 3 || !av) return 0;
  if (an >= 2 && nt_kind(nt, av[1]) != NK_SourceFileNode && nt_kind(nt, av[1]) != NK_StringNode) return 0;
  if (an >= 3) {
    int l = av[2];
    if (nt_kind(nt, l) == NK_CallNode) {
      const char *op = nt_str(nt, l, "name");
      int ln; const int *lv = nt_call_args(nt, l, &ln);
      int lr = nt_ref(nt, l, "receiver");
      if (!op || !(is_add_sub(op)) || ln != 1 || !lv || lr < 0 || nt_call_block_arg(nt, l) >= 0 ||
          nt_kind(nt, lr) != NK_SourceLineNode || nt_kind(nt, lv[0]) != NK_IntegerNode)
        return 0;
    }
    else if (nt_kind(nt, l) != NK_SourceLineNode && nt_kind(nt, l) != NK_IntegerNode) return 0;
  }
  return 1;
}
/* the class_eval call's string argument node, or -1 */
static int sce_eval_string(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "block") >= 0) return -1;
  int rcv = nt_ref(nt, st, "receiver");
  if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) return -1;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || !is_class_eval_text_name(nm)) return -1;
  int an = 0;
  const int *av = NULL;
  if (!sce_eval_args(nt, st, &av, &an)) return -1;
  NodeKind k = nt_kind(nt, av[0]);
  return k == NK_StringNode || k == NK_InterpolatedStringNode ? av[0] : -1;
}
static void sce_append(char **buf, size_t *len, size_t *cap, const char *t) {
  size_t tl = strlen(t);
  if (*len + tl + 1 > *cap) { *cap = (*len + tl + 1) * 2 + 64; *buf = (char *)sp_xrealloc(*buf, *cap); }
  memcpy(*buf + *len, t, tl); *len += tl; (*buf)[*len] = 0;
}
static int core_method_redefined(const NodeTable *nt, const char *cls, const char *name);
/* Is elem a name whose `inspect` is itself after the sigil: `:elem`, `"elem"`? */
static int sce_plain_name(const char *elem) {
  if (!isalpha((unsigned char)*elem) && *elem != '_') return 0;
  while (isalnum((unsigned char)*elem) || *elem == '_') elem++;
  if (*elem == '?' || *elem == '!') elem++;
  return !*elem;
}
/* the string's text with `var` (a block parameter) read as `elem`, whose
   `inspect` opens with `sigil` (':' a Symbol, '"' a String, 0 not known); NULL
   when an interpolation is anything else. Without a var, an interpolated
   constant in call position (`#{Racc_Main_Parsing_Routine}(_racc_setup(),
   false)`, racc's parser.rb: the constant holds the method's name) is the
   send of what the constant holds, `__send__(Racc_Main_Parsing_Routine,
   _racc_setup(), false)`, which reaches the private method the name spells
   as the eval'd call does. */
static char *sce_text(const NodeTable *nt, int str, const char *var, const char *elem, char sigil) {
  char *buf = NULL; size_t len = 0, cap = 0;
  sce_append(&buf, &len, &cap, "");
  if (nt_kind(nt, str) == NK_StringNode) {
    const char *t = nt_str(nt, str, "content");
    if (!t) { free(buf); return NULL; }
    sce_append(&buf, &len, &cap, t);
    return buf;
  }
  int pn = 0; const int *parts = nt_arr(nt, str, "parts", &pn);
  int skip = 0;   /* bytes of the next literal part a constant's send took */
  for (int i = 0; i < pn; i++) {
    NodeKind k = nt_kind(nt, parts[i]);
    if (k == NK_StringNode) {
      const char *t = nt_str(nt, parts[i], "content");
      if (!t) { free(buf); return NULL; }
      sce_append(&buf, &len, &cap, t + skip);
      skip = 0;
      continue;
    }
    if (k != NK_EmbeddedStatementsNode) { free(buf); return NULL; }
    int stmts = nt_ref(nt, parts[i], "statements");
    int sn = 0; const int *ss = stmts >= 0 ? nt_arr(nt, stmts, "body", &sn) : NULL;
    if (sn != 1) { free(buf); return NULL; }
    int e = ss[0];
    if (!var) {
      const char *next = i + 1 < pn && nt_kind(nt, parts[i + 1]) == NK_StringNode ? nt_str(nt, parts[i + 1], "content") : NULL;
      const char *cn = nt_kind(nt, e) == NK_ConstantReadNode ? nt_str(nt, e, "name") : NULL;
      if (!cn || !next || next[0] != '(') { free(buf); return NULL; }
      sce_append(&buf, &len, &cap, "__send__(");
      sce_append(&buf, &len, &cap, cn);
      if (next[1] == ')') { sce_append(&buf, &len, &cap, ")"); skip = 2; }
      else { sce_append(&buf, &len, &cap, ", "); skip = 1; }
      continue;
    }
    const char *conv = NULL;
    if (nt_kind(nt, e) == NK_CallNode && nt_ref(nt, e, "arguments") < 0 && nt_ref(nt, e, "block") < 0) {
      conv = nt_str(nt, e, "name"); e = nt_ref(nt, e, "receiver");
      if (!conv || (!sp_streq(conv, "to_s") && !sp_streq(conv, "upcase") && !sp_streq(conv, "downcase") &&
                    !sp_streq(conv, "capitalize") && !sp_streq(conv, "inspect"))) { free(buf); return NULL; }
    }
    if (e < 0 || nt_kind(nt, e) != NK_LocalVariableReadNode) { free(buf); return NULL; }
    const char *nm = nt_str(nt, e, "name");
    if (!nm || !sp_streq(nm, var)) { free(buf); return NULL; }
    if (conv && sp_streq(conv, "inspect")) {
      if (!sigil || !sce_plain_name(elem) || core_method_redefined(nt, sigil == ':' ? "Symbol" : "String", "inspect")) {
        free(buf);
        return NULL;
      }
      char q[2] = { sigil, 0 };
      sce_append(&buf, &len, &cap, q);
      sce_append(&buf, &len, &cap, elem);
      if (sigil == '"') sce_append(&buf, &len, &cap, q);
      continue;
    }
    char *v = sp_xstrdup(elem);
    if (conv && !sp_streq(conv, "to_s")) {
      /* by character in CRuby: only ASCII maps the same byte by byte */
      for (size_t q = 0; v[q]; q++) if ((unsigned char)v[q] >= 0x80) { free(v); free(buf); return NULL; }
      for (size_t q = 0; v[q]; q++) {
        if (sp_streq(conv, "upcase")) v[q] = (char)toupper((unsigned char)v[q]);
        else if (sp_streq(conv, "downcase")) v[q] = (char)tolower((unsigned char)v[q]);
        else if (sp_streq(conv, "capitalize")) v[q] = q == 0 ? (char)toupper((unsigned char)v[q]) : (char)tolower((unsigned char)v[q]);
      }
    }
    sce_append(&buf, &len, &cap, v);
    free(v);
  }
  return buf;
}
/* The literal text class_eval call `call` runs (the caller's to free), no interpolation in it; NULL for another */
char *sce_known_text(const NodeTable *nt, int call) {
  int an = 0, pn = 0; const int *av = NULL;
  if (nt_ref(nt, call, "block") >= 0 || !sce_eval_args(nt, call, &av, &an)) return NULL;
  NodeKind k = nt_kind(nt, av[0]);
  if (k != NK_StringNode && k != NK_InterpolatedStringNode) return NULL;
  const int *parts = k == NK_InterpolatedStringNode ? nt_arr(nt, av[0], "parts", &pn) : NULL;   /* (`<<~`: a part per line) */
  for (int i = 0; i < pn; i++) if (nt_kind(nt, parts[i]) != NK_StringNode) return NULL;
  return sce_text(nt, av[0], NULL, NULL, 0);
}
/* The operator of the `__LINE__ + k` / `__LINE__ - k` that is class_eval
   call site's third argument; NULL when it has another */
static const char *sce_line_op(const NodeTable *nt, int site) {
  int an = 0; int args = nt_ref(nt, site, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an < 3 || !av || nt_kind(nt, av[2]) != NK_CallNode) return NULL;
  const char *op = nt_str(nt, av[2], "name");
  return op && is_add_sub(op) ? op : NULL;
}
/* The line the eval's text starts on: the `__LINE__` / `__LINE__ + k` it is
   given, else the call's own line; -1 when the program has no lines. */
static long long sce_base_line(const NodeTable *nt, int site) {
  long long line = nt_int(nt, site, "node_line", -1);
  if (line < 0) return -1;
  int an = 0; int args = nt_ref(nt, site, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an < 3 || !av) return line;
  int a = av[2];
  long long k = 0;
  if (nt_kind(nt, a) == NK_CallNode &&
      (nt_name_is(nt, a, SYM_PLUS) || nt_name_is(nt, a, SYM_MINUS))) {
    int aa = nt_ref(nt, a, "arguments"); int kn = 0;
    const int *kv = aa >= 0 ? nt_arr(nt, aa, "arguments", &kn) : NULL;
    if (kn != 1 || !kv || nt_kind(nt, kv[0]) != NK_IntegerNode) return line;
    k = nt_int(nt, kv[0], "value", 0);
    if (nt_name_is(nt, a, SYM_MINUS)) k = -k;
    a = nt_ref(nt, a, "receiver");
  }
  if (a < 0 || nt_kind(nt, a) != NK_SourceLineNode) return line;
  return nt_int(nt, a, "start_line", line) + k;
}
/* The line the eval's text counts `__LINE__` from: its third argument
   (`__LINE__`, `__LINE__ + k`, an integer), else 1 */
static long long sce_eval_line(const NodeTable *nt, int site) {
  int an = 0; int args = nt_ref(nt, site, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an < 3 || !av) return 1;
  if (nt_kind(nt, av[2]) == NK_IntegerNode) return nt_int(nt, av[2], "value", 1);
  return sce_base_line(nt, site);
}
/* The path `__FILE__` answers in the eval's text: its second argument, a
   String or the site's `__FILE__`; NULL when it has none */
static const char *sce_eval_path(const NodeTable *nt, int site) {
  int an = 0; int args = nt_ref(nt, site, "arguments");
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an < 2 || !av) return NULL;
  NodeKind k = nt_kind(nt, av[1]);
  return k == NK_StringNode || k == NK_SourceFileNode ? nt_str(nt, av[1], "content") : NULL;
}

/* The frame an eval's text runs in, outermost scope first: each scope's
   locals, and the name each takes in the body the text is grafted into
   (to[i] NULL: a scope the graft leaves, an unrolled loop's block, or a
   name it does not keep, a hook's parameter). A hook's code runs in the
   hook's frame, its locals and those of the class_eval blocks the splice
   unwraps. A frame of no scope is one not known (code spliced from a block
   with parameters, or an includer's own block): text there may name no
   local outside its defs, nor make a call Prism could not tell from one. */
typedef struct SceScope { char **from, **to; int n; } SceScope;
typedef struct SceFrame { const SceScope *s; int n; } SceFrame;
static int sce_scope_find(const SceScope *sc, const char *nm) {
  for (int i = 0; i < sc->n; i++) if (sp_streq(sc->from[i], nm)) return i;
  return -1;
}
/* from is taken; to is from (the same name), NULL, or taken */
static int sce_scope_add(SceScope *sc, char *from, char *to) {
  sc->from = sp_xrealloc(sc->from, sizeof(char *) * (size_t)(sc->n + 1));
  sc->to = sp_xrealloc(sc->to, sizeof(char *) * (size_t)(sc->n + 1));
  sc->from[sc->n] = from;
  sc->to[sc->n] = to;
  return sc->n++;
}
/* a scope node's comma-joined locals, kept (reach) or not */
static void sce_scope_of(const NodeTable *nt, SceScope *sc, const char *locals, int reach) {
  for (const char *p = locals ? locals : ""; *p; ) {
    const char *e = strchr(p, ',');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    char *slot = strndup(p, l);
    const char *w = slot ? nt_slot_written(nt, slot) : NULL;
    char *nm = slot ? (w ? sp_xstrdup(w) : sp_xstrdup(slot)) : NULL;   /* the name the text writes */
    if (!nm || !slot) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
    if (!reach) { free(slot); slot = NULL; }
    sce_scope_add(sc, nm, slot);
    p += l + (e ? 1 : 0);
  }
}
static void sce_scope_free(SceScope *sc) {
  for (int i = 0; i < sc->n; i++) { if (sc->to[i] != sc->from[i]) free(sc->to[i]); free(sc->from[i]); }
  free(sc->from); free(sc->to);
}

static int sce_bare_visibility(const NodeTable *nt, int st);
/* One text read for the graft: its frame, its own locals and whether it
   reads what the graft cannot keep. An own local is named pfx_name; pfx is
   made at the text's first own local, so a text with none names nothing:
   __ev_<site>, with _<k> for element k of an unrolled list, or the text it
   stands in's own, with _<k> for its statement k. path, line and base: the eval's path, its line and the
   site's, which a class_eval in it counts its own from. */
typedef struct SceText {
  Compiler *c; const SceFrame *fr; SceScope own; int bad;
  int site, k; struct SceText *up;
  char pfx[96];
  const char *path; long long line, base;
} SceText;
static const char *sce_text_pfx(SceText *w) {
  if (w->pfx[0]) return w->pfx;
  if (w->up) snprintf(w->pfx, sizeof w->pfx, "%s_%d", sce_text_pfx(w->up), w->k);
  else if (w->k >= 0) snprintf(w->pfx, sizeof w->pfx, "__ev_%s_%d", comp_node_tag(w->c, w->site), w->k);
  else snprintf(w->pfx, sizeof w->pfx, "__ev_%s", comp_node_tag(w->c, w->site));
  return w->pfx;
}
/* a local of the text, at block depth nest outside its defs: its own one
   takes its name apart, a frame's one the name the body gives it, at the
   body's depth */
static void sce_text_local(NodeTable *t, int id, int nest, SceText *w) {
  const char *nm = nt_str(t, id, "name");
  int r = (int)nt_int(t, id, "depth", 0) - nest;
  if (!nm || w->fr->n == 0) { w->bad = 1; return; }
  if (r < 0) return;   /* a block's own */
  const char *to = NULL;
  if (r == 0) {
    int i = sce_scope_find(&w->own, nm);
    if (i < 0) {
      const char *pfx = sce_text_pfx(w);
      size_t l = strlen(pfx) + strlen(nm) + 2;
      char *nn = sp_xmalloc(l), *from = sp_xstrdup(nm);
      snprintf(nn, l, "%s_%s", pfx, nm);
      i = sce_scope_add(&w->own, from, nn);
    }
    to = w->own.to[i];
  }
  else if (r <= w->fr->n) {
    const SceScope *sc = &w->fr->s[w->fr->n - r];
    int i = sce_scope_find(sc, nm);
    to = i >= 0 ? sc->to[i] : NULL;
  }
  if (!to) { w->bad = 1; return; }
  if (!sp_streq(to, nm)) nt_set_local_name(t, id, to);   /* (the name the text wrote stays as its wname) */
  if (r > 0) nt_node_set_int(t, id, "depth", nest);
}
/* The subtree id of the text at block depth nest; in_def inside a def,
   class or module of the text, whose locals are its own. A call that reads
   the eval's frame, or (outside a def) its locals by name or the
   visibility the eval ends with, keeps the text out. */
static void sce_text_walk(NodeTable *t, int id, int nest, int in_def, SceText *w) {
  if (id < 0 || w->bad) return;
  NodeKind k = nt_kind(t, id);
  if (dmc_local_kind(k) >= 0) {
    if (!in_def) sce_text_local(t, id, nest, w);
  }
  else if (k == NK_CallNode) {
    const char *m = nt_str(t, id, "name");
    if (m && (is_eval_frame_reader(m) ||
              (!in_def && (is_local_reflection(m) || sce_bare_visibility(t, id) ||
                           (w->fr->n == 0 && nt_int(t, id, "vcall", 0)))))) {
      w->bad = 1;
      return;
    }
  }
  /* what a def, class or module evaluates where it stands: its receiver,
     its path and superclass, the object a singleton class opens */
  int ins = in_def, out1 = -1, out2 = -1;
  if (k == NK_DefNode) { ins = 1; out1 = nt_ref(t, id, "receiver"); }
  else if (nt_is_class_or_mod_kind(k)) {
    ins = 1; out1 = nt_ref(t, id, "constant_path"); out2 = nt_ref(t, id, "superclass");
  }
  else if (k == NK_SingletonClassNode) { ins = 1; out1 = nt_ref(t, id, "expression"); }
  int sub = nt_is_block_kind(k) ? nest + 1 : nest;
  for (int i = 0; i < nt_num_refs(t, id); i++) {
    int r = nt_ref_at(t, id, i);
    if (r >= 0 && (r == out1 || r == out2)) sce_text_walk(t, r, nest, in_def, w);
    else sce_text_walk(t, r, sub, ins, w);
  }
  for (int i = 0; i < nt_num_arrs(t, id); i++) {
    int an = 0;
    const int *av = nt_arr_at(t, id, i, &an);
    for (int j = 0; j < an; j++) sce_text_walk(t, av[j], sub, ins, w);
  }
}
/* Is the text's code (its statements ss, in its own table t) one the walk
   grafts where it reaches the class_eval, instead of the step ahead of the
   walk: defs of self's methods alone, each unasked by a folded definition
   query and none a hook, their bodies with no class, module, singleton
   class, alias, undef, constant, operator write or call that loads, defines
   or reflects, and none of the other shapes a step before the walk reads
   (host_prewalk_shape). A text of another shape is read by those steps
   (a method_defined? the step folds, a body local a closure shares, a
   builtin the step splices), so it is grafted ahead of them, as before. */
struct SceFacts;
/* Where the graft runs: under the walk (sce_walk_frame), where every text
   is grafted; in the step ahead of it (declare_class_eval_texts), which
   grafts none and reads each text's defs for the folds ahead of the walk;
   or over a splice (sce_span: a hook's body, a Class.new body), which
   grafts every text, as the walk reaches no class header for it. */
enum { SCE_SPAN, SCE_STEP, SCE_WALK };
static int sce_where = SCE_SPAN;
static int sce_step_stmt = -1;    /* (the body statement whose text the step reads: sce_pending_add) */

/* The names statement d of a text defines, as me_stmt_defines reads a
   statement of the class's body: a bare def's, alias_method's new name, the
   names attr_*, define_method and alias_method are given (a writer's with
   its `=`). Registered against the body statement the text is written in. */
static int fw_recv_valid(const char *s, size_t n);
static size_t fw_const_accessor(const NodeTable *nt, int id, char *buf, size_t cap);
static int fw_const_is_class_or_module(const NodeTable *nt, const int *par, int par_n, int stmts_id, const char *path, int depth);
static int fw_const_splat_names(const NodeTable *nt, const int *par, int par_n, int stmts_id, int stmt,
                                const char *cname, char ***out);
static int fw_body_const_names(const NodeTable *nt, int list_id, const char *cname, int loop_stmt, char ***out);
static int fw_program_defines_delegator(const NodeTable *nt);
static int fw_program_defines_def_hook(const NodeTable *nt);
static int fw_body_has_user_delegator_def(const NodeTable *nt, int id, int in_sclass);
static int fw_body_extends_forwardable(const NodeTable *nt, int id);
static int fw_class_uses_forwardable(const NodeTable *nt, const int *par, int par_n, int body_id);
static int fw_try_delegator_loop(Compiler *c, NodeTable *nt, const int *par, int par_n, int stmts_id, int stmt,
                                 int **out, int *nout, int *capout, int pending_stmt);

/* fw_body_has_user_delegator_def of the body a step's text stands in, kept while the table is as it was read
   (its count, version and edits): the step reads each text of a body for its defs and grafts none, so the
   texts of one body asked the same body over, once per text, the square of a class's texts
   (test/scale/splices.sh). */
static int sce_step_body_delegator_def(Compiler *c, const NodeTable *nt, int body) {
  AnSceCaches *sc = an_sce_get(c);
  if (sc->step_deleg.nt != nt || sc->step_deleg.body != body || sc->step_deleg.count != nt->count ||
      sc->step_deleg.version != nt->version || sc->step_deleg.edits != nt->edits) {
    sc->step_deleg.ans = fw_body_has_user_delegator_def(nt, body, 0);
    sc->step_deleg.nt = nt; sc->step_deleg.body = body; sc->step_deleg.count = nt->count;
    sc->step_deleg.version = nt->version; sc->step_deleg.edits = nt->edits;
  }
  return sc->step_deleg.ans;
}
static void sce_declare_stmt(Compiler *c, const NodeTable *t, int stmts_in, int d, int stmt, int body_id, int allow_fw) {
  NodeKind k = nt_kind(t, d);
  if (k == NK_DefNode) {
    if (nt_ref(t, d, "receiver") < 0 && nt_str(t, d, "name")) sce_pending_add(stmt, nt_str(t, d, "name"));
    return;
  }
  if (k == NK_AliasMethodNode) {
    int nn = nt_ref(t, d, "new_name");
    if (nn >= 0 && nt_kind(t, nn) == NK_SymbolNode && nt_str(t, nn, "value")) sce_pending_add(stmt, nt_str(t, nn, "value"));
    return;
  }
  const char *cn = k == NK_CallNode ? nt_str(t, d, "name") : NULL;
  if (!cn) return;
  int fw_plural = 0, fw_single = 0;
  if (allow_fw && nt_ref(t, d, "receiver") < 0 && an_forwardable_delegator_kind(cn, &fw_plural, &fw_single)) {
    if (fw_single) return;
    int an = 0; const int *av = nt_call_args(t, d, &an);
    if (an < 2) return;
    NodeKind rk = nt_kind(t, av[0]);
    const int *pm = c ? comp_parent_map(c) : NULL;
    char rbuf[256];
    const char *rv = NULL;
    if (rk == NK_SymbolNode) rv = nt_str(t, av[0], "value");
    else if (rk == NK_StringNode) rv = nt_str(t, av[0], "content");
    else if (rk == NK_SelfNode) rv = "self";
    else if (nt_is_const_ref_kind(rk)) {
      size_t rl = fw_const_accessor(t, av[0], rbuf, sizeof rbuf);
      if (rl > 0 && c && fw_const_is_class_or_module(c->nt, pm, c->nt->count, body_id, rbuf, 0))
        rv = rbuf;
    }
    if (!rv || !fw_recv_valid(rv, strlen(rv))) return;
    if (!fw_plural) {
      if (an > 3) return;
      NodeKind mk = nt_kind(t, av[1]);
      const char *mv = mk == NK_SymbolNode ? nt_str(t, av[1], "value") : mk == NK_StringNode ? nt_str(t, av[1], "content") : NULL;
      if (!mv || !mv[0]) return;
      int idx = an == 3 ? 2 : 1;
      NodeKind ak = nt_kind(t, av[idx]);
      const char *v = ak == NK_SymbolNode ? nt_str(t, av[idx], "value") : ak == NK_StringNode ? nt_str(t, av[idx], "content") : NULL;
      if (v && v[0]) sce_pending_add(stmt, v);
    } else {
      for (int a = 1; a < an; a++) {
        NodeKind ak = nt_kind(t, av[a]);
        if (ak == NK_SplatNode) {
          int ex = nt_ref(t, av[a], "expression");
          const char *snm = (ex >= 0 && nt_kind(t, ex) == NK_ConstantReadNode) ? nt_str(t, ex, "name") : NULL;
          char **cs = NULL;
          int ncs = 0;
          if (snm && stmts_in >= 0) ncs = fw_body_const_names(t, stmts_in, snm, d, &cs);
          if (ncs == 0 && snm && c && body_id >= 0)
            ncs = fw_const_splat_names(c->nt, pm, c->nt->count, body_id, stmt, snm, &cs);
          for (int j = 0; j < ncs; j++) {
            if (cs[j] && cs[j][0] && !is_forwardable_reserved_name(cs[j])) sce_pending_add(stmt, cs[j]);
            free(cs[j]);
          }
          free(cs);
          continue;
        }
        const char *v = ak == NK_SymbolNode ? nt_str(t, av[a], "value") : ak == NK_StringNode ? nt_str(t, av[a], "content") : NULL;
        if (v && v[0] && !is_forwardable_reserved_name(v)) sce_pending_add(stmt, v);
      }
    }
    return;
  }
  if (allow_fw && stmts_in >= 0 && is_each_name(cn) && nt_ref(t, d, "block") >= 0) {
    fw_try_delegator_loop(NULL, (NodeTable *)t, NULL, 0, stmts_in, d, NULL, NULL, NULL, stmt);
    return;
  }
  if (!is_attr_name(cn) && !is_define_method_name(cn) && !is_alias_method_name(cn)) return;
  int w = is_attr_writer_family(cn), r = !sp_streq(cn, "attr_writer");
  int an = 0; const int *av = nt_call_args(t, d, &an);
  for (int a = 0; a < an; a++) {
    NodeKind ak = nt_kind(t, av[a]);
    const char *v = ak == NK_SymbolNode ? nt_str(t, av[a], "value") : ak == NK_StringNode ? nt_str(t, av[a], "content") : NULL;
    if (!v) continue;
    if (r) sce_pending_add(stmt, v);
    if (w) { char buf[512]; snprintf(buf, sizeof buf, "%s=", v); sce_pending_add(stmt, buf); }
  }
}
static int sce_node_has_vis(const NodeTable *t, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(t, id);
  if (k == NK_DefNode || nt_is_module_body_kind(k)) return 0;
  if (k == NK_UndefNode || k == NK_AliasMethodNode) return 1;
  if (k == NK_CallNode) {
    int recv = nt_ref(t, id, "receiver");
    if (recv < 0 || nt_kind(t, recv) == NK_SelfNode) {
      const char *cn = nt_str(t, id, "name");
      if (cn && (visibility_of_name(cn) || is_undef_method_name(cn) || is_remove_method_name(cn) ||
                 sp_streq(cn, "include") || sp_streq(cn, "prepend") || is_alias_method_name(cn) ||
                 is_send_family(cn)))
        return 1;
    }
  }
  for (int j = 0, nr = nt_num_refs(t, id); j < nr; j++)
    if (sce_node_has_vis(t, nt_ref_at(t, id, j))) return 1;
  for (int j = 0, na = nt_num_arrs(t, id); j < na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(t, id, j, &_an);
    for (int q = 0; q < _an; q++)
      if (sce_node_has_vis(t, _ids[q])) return 1;
  }
  return 0;
}
static void sce_declare_consts_walk(const NodeTable *t, int id, int stmt, const char *pfx) {
  if (id < 0) return;
  NodeKind k = nt_kind(t, id);
  if (k == NK_DefNode || k == NK_SingletonClassNode) return;
  char next_pfx[512];
  const char *sub_pfx = pfx;
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    if (k == NK_ClassNode)
      sce_declare_consts_walk(t, nt_ref(t, id, "superclass"), stmt, pfx);
    int cp = nt_ref(t, id, "constant_path");
    char rel[256];
    int rooted = 0;
    if (cp >= 0 && nt_const_path_text(t, cp, rel, sizeof rel, NT_CP_WRITE | NT_CP_TARGET, &rooted)) {
      int w;
      if (rooted) w = snprintf(next_pfx, sizeof next_pfx, "::%s", rel);
      else if (pfx && pfx[0]) w = snprintf(next_pfx, sizeof next_pfx, "%s::%s", pfx, rel);
      else w = snprintf(next_pfx, sizeof next_pfx, "%s", rel);
      if (w >= 0 && w < (int)sizeof next_pfx) {
        sce_pending_const_add(stmt, next_pfx, 1);
        sub_pfx = next_pfx;
      }
    } else if (cp >= 0) {
      sce_declare_consts_walk(t, cp, stmt, pfx);
    }
    sce_declare_consts_walk(t, nt_ref(t, id, "body"), stmt, sub_pfx);
    return;
  }
  if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
      k == NK_ConstantAndWriteNode || k == NK_ConstantOperatorWriteNode ||
      k == NK_ConstantTargetNode) {
    const char *nm = nt_str(t, id, "name");
    if (nm && *nm) {
      int w = (pfx && pfx[0]) ? snprintf(next_pfx, sizeof next_pfx, "%s::%s", pfx, nm)
                              : snprintf(next_pfx, sizeof next_pfx, "%s", nm);
      if (w >= 0 && w < (int)sizeof next_pfx) sce_pending_const_add(stmt, next_pfx, 0);
    }
  } else if (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode ||
             k == NK_ConstantPathAndWriteNode || k == NK_ConstantPathOperatorWriteNode ||
             k == NK_ConstantPathTargetNode) {
    int tgt = (k == NK_ConstantPathTargetNode) ? id : nt_ref(t, id, "target");
    char rel[256];
    int rooted = 0;
    if (tgt >= 0 && nt_const_path_text(t, tgt, rel, sizeof rel, NT_CP_WRITE | NT_CP_TARGET, &rooted)) {
      int w;
      if (rooted) w = snprintf(next_pfx, sizeof next_pfx, "::%s", rel);
      else if (pfx && pfx[0]) w = snprintf(next_pfx, sizeof next_pfx, "%s::%s", pfx, rel);
      else w = snprintf(next_pfx, sizeof next_pfx, "%s", rel);
      if (w >= 0 && w < (int)sizeof next_pfx) sce_pending_const_add(stmt, next_pfx, 0);
    }
  } else if (k == NK_CallNode) {
    const char *cn = nt_str(t, id, "name");
    int rcv = nt_ref(t, id, "receiver");
    if (cn && sp_streq(cn, "const_set") && (rcv < 0 || nt_kind(t, rcv) == NK_SelfNode)) {
      int ac = 0; const int *av = nt_call_args(t, id, &ac);
      const char *nm = NULL;
      if (ac >= 1) {
        NodeKind ak = nt_kind(t, av[0]);
        if (ak == NK_SymbolNode) nm = nt_str(t, av[0], "value");
        else if (ak == NK_StringNode) nm = nt_str(t, av[0], "content");
      }
      int w;
      if (nm && *nm) {
        if (pfx && pfx[0]) w = snprintf(next_pfx, sizeof next_pfx, "%s::%s", pfx, nm);
        else w = snprintf(next_pfx, sizeof next_pfx, "%s", nm);
      } else if (pfx && pfx[0]) {
        w = snprintf(next_pfx, sizeof next_pfx, "%s::*", pfx);
      } else {
        w = snprintf(next_pfx, sizeof next_pfx, "*");
      }
      if (w >= 0 && w < (int)sizeof next_pfx) sce_pending_const_add(stmt, next_pfx, 0);
    }
  }
  for (int i = 0, nr = nt_num_refs(t, id); i < nr; i++)
    sce_declare_consts_walk(t, nt_ref_at(t, id, i), stmt, sub_pfx);
  for (int i = 0, na = nt_num_arrs(t, id); i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(t, id, i, &n);
    for (int j = 0; j < n; j++) sce_declare_consts_walk(t, ids[j], stmt, sub_pfx);
  }
}
/* The defs of a text's statements ss[0..sn), and of the class_eval texts
   among them, which run in the text's frame (parsed as the text was, for
   their names) */
static void sce_declare(Compiler *c, const NodeTable *t, int stmts_in, const int *ss, int sn, int stmt, int body_id,
                        const SnipFrame *sf, int allow_fw, int outer_blocked) {
  for (int i = 0; i < sn; i++) {
    if (sce_node_has_vis(t, ss[i])) sce_pending_vis_add(stmt);
    sce_declare_stmt(c, t, stmts_in, ss[i], stmt, body_id, allow_fw);
    int str = sce_eval_string(t, ss[i]);
    char *text = str >= 0 ? sce_text(t, str, NULL, NULL, 0) : NULL;
    NodeTable *in = text ? sp_parse_snippet_in(text, sf) : NULL;
    if (in) {
      int prog = in->root_id, stmts = prog >= 0 ? nt_ref(in, prog, "statements") : -1, n = 0;
      const int *sv = stmts >= 0 ? nt_arr(in, stmts, "body", &n) : NULL;
      if (stmts >= 0) sce_declare_consts_walk(in, stmts, stmt, "");
      int in_blocked = outer_blocked ||
                       (stmts >= 0 && nt_kind(in, stmts) == NK_StatementsNode &&
                        fw_body_has_user_delegator_def(in, stmts, 0));
      int in_allow = allow_fw && !in_blocked && !fw_program_defines_delegator(in);
      if (!in_allow && !in_blocked && stmts >= 0 && nt_kind(in, stmts) == NK_StatementsNode &&
          fw_body_extends_forwardable(in, stmts))
        in_allow = 1;
      sce_declare(c, in, stmts, sv, n, stmt, body_id, sf, in_allow, in_blocked);
      nt_free(in);
    } else if (str >= 0) {
      sce_pending_const_add(stmt, "*", 0);
    }
    free(text);
  }
}

/* Does the eval at site count its text's lines in the site's own file, `__FILE__, __LINE__ + 1`? */
static int sce_site_position(const NodeTable *nt, int site) {
  int an = 0;
  const int *av = nt_call_args(nt, site, &an);
  return an == 3 && nt_kind(nt, av[1]) == NK_SourceFileNode && nt_kind(nt, av[2]) != NK_IntegerNode;
}
/* Parse `text`, the eval at site, in frame fr and graft its statements into
   nt; up and k name its own locals apart (SceText). When `only_defs` is
   non-NULL, record whether every top-level statement is a receiverless `def`
   (and outside SCE_STEP return -1 without grafting when not). 0, or -1 when
   it does not parse or reads what the graft cannot keep; -2 for a text left
   to the walk. */
static int sce_graft(Compiler *c, const SceFrame *fr, SceText *up, int k, const char *text, int site,
                     const LoadPoint *at, int **out, int *n, int *only_defs) {
  if (only_defs) *only_defs = 0;
  NodeTable *nt = (NodeTable *)c->nt;
  if (!sce_site_position(nt, site)) c->def_pos_apart = 1;
  /* a macro's text runs where the macro was called (at), with the load
     record made: the line argument's `+` or `-` is Integer's, which the
     program may have defined by then. Only a definition the record shows
     ran declines; one it cannot decide (under a condition) keeps the fold,
     as before. The written graft runs ahead
     of the record and does not ask. */
  const char *lop = at ? sce_line_op(nt, site) : NULL;
  int ci = lop ? comp_core_class(c, CORE_INTEGER) : -1;
  if (ci >= 0 && elab_own_method_at(c, ci, lop, *at) == ELAB_YES) return -1;
  SceText w = { c, fr, { 0 }, 0, site, k, up, "", NULL, 0, 0 };
  /* `__FILE__` in a class_eval within an eval's text: that eval's path */
  char *dflt = NULL;
  long long base = sce_base_line(nt, site);
  if (up && up->path) {
    size_t dl = strlen(up->path) + 48;
    dflt = sp_xmalloc(dl);
    snprintf(dflt, dl, "(eval at %s:%lld)", up->path, up->line + base - up->base);
  }
  SnipScope *sv = fr->n ? (SnipScope *)sp_xmalloc(sizeof(SnipScope) * (size_t)fr->n) : NULL;
  for (int i = 0; i < fr->n; i++) { sv[i].names = (const char *const *)fr->s[i].from; sv[i].n = fr->s[i].n; }
  const char *path = sce_eval_path(nt, site);
  SnipFrame sf = { sv, fr->n, sce_eval_line(nt, site), path ? path : dflt, base,
                   (int)nt_int(nt, site, "node_file", -1) };
  NodeTable *tmp = sp_parse_snippet_in(text, &sf);
  free(sv); free(dflt);
  if (!tmp) return -1;
  int prog = tmp->root_id;
  int stmts = prog >= 0 ? nt_ref(tmp, prog, "statements") : -1;
  int sn = 0; const int *ss = stmts >= 0 ? nt_arr(tmp, stmts, "body", &sn) : NULL;
  if (only_defs) {
    /* Is each top-level statement a def with no receiver? Such a text runs
       nothing as the loop goes, so it cannot change a later element's guard. */
    int od = 1;
    for (int i = 0; od && i < sn; i++)
      od = nt_kind(tmp, ss[i]) == NK_DefNode && nt_ref(tmp, ss[i], "receiver") < 0;
    *only_defs = od;
    if (!od && sce_where != SCE_STEP) { nt_free(tmp); return -1; }
  }
  /* each node is the text's, which runs where the eval stood (node_eval):
     the load record places it as it places the program's own code */
  for (int i = 0; i < tmp->count; i++) {
    nt_node_set_int(tmp, i, "node_eval", 1);
    if (path) nt_node_set_str(tmp, i, "node_eval_file", path);
  }
  rtconst_note_text(c, tmp);
  w.path = tmp->source_file; w.line = sf.line; w.base = base;
  if (sce_where == SCE_STEP && stmts >= 0) sce_declare_consts_walk(tmp, stmts, sce_step_stmt, "");
  if (sce_where == SCE_STEP && sce_names_only) {   /* (a later text of a loop: its names alone) */
    sce_text_names_note(tmp, sce_step_stmt);
    nt_free(tmp);
    return -2;
  }
  if (sce_where == SCE_STEP) {   /* (the walk grafts it; the folds ahead of the walk read the statement as its defs) */
    SnipFrame nf = { NULL, 0, sf.line, NULL, sf.site_line, sf.site_file };   /* (sf's locals and path are freed above) */
    const int *pm = comp_parent_map(c);
    int body_id = (pm && sce_step_stmt >= 0 && sce_step_stmt < c->nt->count) ? pm[sce_step_stmt] : -1;
    int allow_fw = 1;
    int body_user_def = (body_id >= 0 && nt_kind(c->nt, body_id) == NK_StatementsNode &&
                         sce_step_body_delegator_def(c, c->nt, body_id)) ||
                        (stmts >= 0 && nt_kind(tmp, stmts) == NK_StatementsNode &&
                         fw_body_has_user_delegator_def(tmp, stmts, 0));
    if (body_user_def) {
      allow_fw = 0;
    } else if (fw_program_defines_delegator(c->nt) || fw_program_defines_delegator(tmp)) {
      int uses_fw = (body_id >= 0 && nt_kind(c->nt, body_id) == NK_StatementsNode &&
                     fw_class_uses_forwardable(c->nt, pm, c->nt->count, body_id)) ||
                    (stmts >= 0 && nt_kind(tmp, stmts) == NK_StatementsNode &&
                     fw_body_extends_forwardable(tmp, stmts));
      allow_fw = uses_fw;
    }
    sce_declare(c, tmp, stmts, ss, sn, sce_step_stmt, body_id, &nf, allow_fw, body_user_def);
    sce_text_names_note(tmp, sce_step_stmt);
    nt_free(tmp);
    return -2;
  }
  for (int i = 0; i < sn && !w.bad; i++)
    if (sce_eval_string(tmp, ss[i]) < 0) sce_text_walk(tmp, ss[i], 0, 0, &w);
  int ok = !w.bad;
  int hf = ok ? (int)nt_int(nt, site, "mixin_hook_frame", -1) : -1;
  if (hf >= 0 && stmts >= 0) elab_tag_mixin_hook_frame(tmp, stmts, hf);
  int fp = ok ? nt_int(nt, site, "feature_parent", -1) : -1;
  if (fp >= 0 && stmts >= 0) elab_tag_feature_parent(tmp, stmts, fp);
  int start = *n;
  /* a class_eval among the statements runs in this text's frame */
  SceScope *in = NULL;
  for (int i = 0; i < sn && ok; i++) {
    /* (the statement is the text's i-th, of the class_eval at site: its name) */
    int id = comp_import_subtree_from(c, tmp, ss[i], site, 'e', i);
    int str = id >= 0 ? sce_eval_string(nt, id) : -1;
    if (id < 0) ok = 0;
    else if (str < 0) xc_push(out, n, id);
    else {
      SceFrame inf = *fr;   /* a frame not known stays one not known */
      if (fr->n) {
        if (!in) {
          in = sp_xmalloc(sizeof(SceScope) * (size_t)(fr->n + 1));
          memcpy(in, fr->s, sizeof(SceScope) * (size_t)fr->n);
        }
        in[fr->n] = w.own;   /* as the text has it so far */
        inf.s = in;
        inf.n = fr->n + 1;
      }
      char *itext = sce_text(nt, str, NULL, NULL, 0);
      ok = itext && sce_graft(c, &inf, &w, i, itext, id, at, out, n, NULL) >= 0;
      free(itext);
    }
  }
  if (ok && *n > start) elab_note_eval_ids(c, tmp, (*out)[start]);
  free(in);
  sce_scope_free(&w.own);
  nt_free(tmp);
  return ok ? 0 : -1;
}
/* What the program does with each constant name, for sce_const_unmutated:
   its reads, its path reads (`A::NAME`), and the calls on a read of it that
   leave an Array as it is (BOP_READ_ARRAY_INTACT), its to_a calls apart. Made
   at the first ask, then brought up to the nodes appended since: the form
   and the splices of a step only append, so no ask rescans the program. */
typedef struct SceConsts {
  char **names;
  int n, cap;
  NameIdx ix;
  int *reads, *paths, *ro, *to_a, *escapes;
  int upto;   /* the nodes below it are counted */
} SceConsts;
static int sce_consts_slot(SceConsts *x, const char *name) {
  int i = name_idx_find(&x->ix, x->names, x->n, name);
  if (i >= 0) return i;
  if (x->n == x->cap) {
    x->cap = x->cap ? x->cap * 2 : 32;
    x->names = sp_xrealloc(x->names, sizeof(char *) * (size_t)x->cap);
    int **cols[] = { &x->reads, &x->paths, &x->ro, &x->to_a, &x->escapes };
    for (int c = 0; c < 5; c++) *cols[c] = sp_xrealloc(*cols[c], sizeof(int) * (size_t)x->cap);
    if (!x->names || !x->reads || !x->paths || !x->ro || !x->to_a || !x->escapes) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  }
  x->names[x->n] = sp_xstrdup(name);
  x->reads[x->n] = x->paths[x->n] = x->ro[x->n] = x->to_a[x->n] = x->escapes[x->n] = 0;
  return x->n++;
}
/* Is `v` a `map` call with a block of one required parameter whose single
   statement is a Symbol or String interpolation of literal text, the
   parameter, and the parameter through `tr` of literal Strings (the shape
   sce_fold_symbol_map folds)? Answers the parameter's name, the
   interpolation node and whether the block uses tr, where asked. */
static int sce_map_shape(const NodeTable *nt, int v, const char **pv_out, int *ex_out, int *tr_out) {
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || !nt_name_is(nt, v, SYM_MAP) ||
      nt_ref(nt, v, "arguments") >= 0) return 0;
  int blk = nt_ref(nt, v, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1, rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  const char *pv = rn == 1 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode ? nt_str(nt, rq[0], "name") : NULL;
  static const char *const OTHER[] = { "optionals", "posts", "keywords", NULL };
  for (int k = 0; pv && OTHER[k]; k++) { int n = 0; (void)nt_arr(nt, ps, OTHER[k], &n); if (n) pv = NULL; }
  if (pv && (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0)) pv = NULL;
  int bb = nt_ref(nt, blk, "body"), sn = 0;
  const int *ss = pv && bb >= 0 && nt_kind(nt, bb) == NK_StatementsNode ? nt_arr(nt, bb, "body", &sn) : NULL;
  if (sn != 1) return 0;
  int ex = ss[0];
  NodeKind ek = nt_kind(nt, ex);
  if (ek != NK_InterpolatedSymbolNode && ek != NK_InterpolatedStringNode) return 0;
  int pn = 0; const int *parts = nt_arr(nt, ex, "parts", &pn);
  if (pn < 1) return 0;
  /* the parts: literal text, the variable, or the variable through tr */
  int embedded = 0, tr_used = 0;
  for (int p = 0; p < pn; p++) {
    NodeKind pk = nt_kind(nt, parts[p]);
    if (pk == NK_StringNode) continue;
    if (pk != NK_EmbeddedStatementsNode) return 0;
    int es = nt_ref(nt, parts[p], "statements"), en = 0;
    const int *eb = es >= 0 ? nt_arr(nt, es, "body", &en) : NULL;
    if (en != 1) return 0;
    int e = eb[0];
    if (nt_kind(nt, e) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, e, "name"), pv)) { embedded++; continue; }
    if (nt_kind(nt, e) != NK_CallNode || !sp_streq(nt_str(nt, e, "name"), "tr") || nt_ref(nt, e, "block") >= 0) return 0;
    int er = nt_ref(nt, e, "receiver"), an = 0; const int *av = nt_call_args(nt, e, &an);
    if (er < 0 || nt_kind(nt, er) != NK_LocalVariableReadNode || !sp_streq(nt_str(nt, er, "name"), pv) ||
        an != 2 || nt_kind(nt, av[0]) != NK_StringNode || nt_kind(nt, av[1]) != NK_StringNode) return 0;
    embedded++; tr_used = 1;
  }
  if (!embedded) return 0;
  if (pv_out) *pv_out = pv;
  if (ex_out) *ex_out = ex;
  if (tr_out) *tr_out = tr_used;
  return 1;
}
static int core_method_redefined(const NodeTable *nt, const char *cls, const char *name);
/* The compiler whose pass of this file is running (set by its entries, sce_enter):
   core_class_prepended reads the calls by name from its index, and dmu_reflect_calls,
   sce_opens_class, and sce_core_reopenings look up per-Compiler caches via an_sce_get(g_sce_c). */
static Compiler *g_sce_c;
static Compiler *sce_enter(Compiler *c) { Compiler *was = g_sce_c; g_sce_c = c; return was; }
/* The constant that the getter `name` answers (`self.class::NAMES` is a call
   of one, desugar_self_const_get), or NULL */
static const char *sce_getter_of(const char *name) {
  if (!name) return NULL;
  return !strncmp(name, "__spinel_cgi_", 13) ? NULL : scg_getter_const(name);
}
/* Does read `id` of a constant hand the list itself on: `NAMES.to_a`, or an `each` / `each_with_index` whose
   value something reads (`NAMES.each { }.clear`, `(if t; NAMES.each { }; end).clear`)? A change may then come
   through the other value. */
static int sce_read_escapes(const NodeTable *nt, const int *par, int id) {
  int p = par[id];
  if (p < 0 || nt_kind(nt, p) != NK_CallNode || nt_ref(nt, p, "receiver") != id) return 0;
  const char *pm = nt_str(nt, p, "name");
  return pm && (is_to_a_name(pm) || (is_each_or_index(pm) && !ct_value_discarded(nt, par, p)));
}
static void sce_consts_catch_up(const NodeTable *nt, SceConsts *x) {
  for (int id = x->upto; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (nt_is_const_ref_kind(k)) {
      const char *cn = nt_str(nt, id, "name");
      if (!cn) continue;
      int i = sce_consts_slot(x, cn);   /* first: it may move the columns */
      if (k == NK_ConstantReadNode) {
        x->reads[i]++;
        /* (without the running pass's parent map, assume it does) */
        x->escapes[i] += !g_sce_c || g_sce_c->nt != nt || sce_read_escapes(nt, comp_parent_map(g_sce_c), id);
      }
      else x->paths[i]++;
      continue;
    }
    if (k == NK_WhenNode) {
      /* `when *NAMES`: the clause reads the elements and leaves the Array */
      int cn = 0; const int *cs = nt_arr(nt, id, "conditions", &cn);
      for (int j = 0; j < cn; j++) {
        int e = nt_kind(nt, cs[j]) == NK_SplatNode ? nt_ref(nt, cs[j], "expression") : -1;
        if (e < 0 || nt_kind(nt, e) != NK_ConstantReadNode || !nt_str(nt, e, "name")) continue;
        int i = sce_consts_slot(x, nt_str(nt, e, "name"));   /* first: it may move the columns */
        x->ro[i]++;
      }
      continue;
    }
    if (k == NK_DefNode && sce_getter_of(nt_str(nt, id, "name"))) {
      /* (a getter's own read is no use of the Array: its calls are) */
      int b = nt_ref(nt, id, "body"), bn = 0;
      const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
      if (bn != 1 || !nt_is_const_ref_kind(nt_kind(nt, bb[0])) || !nt_str(nt, bb[0], "name")) continue;
      int i = sce_consts_slot(x, nt_str(nt, bb[0], "name"));
      if (nt_kind(nt, bb[0]) == NK_ConstantReadNode) x->reads[i]--;
      else x->paths[i]--;
      continue;
    }
    if (k != NK_CallNode) continue;
    const char *got = sce_getter_of(nt_str(nt, id, "name"));
    if (got) {
      int i = sce_consts_slot(x, got);   /* first: it may move the columns */
      x->reads[i]++;
    }
    int r = nt_ref(nt, id, "receiver");
    if (r < 0) continue;
    const char *m = nt_str(nt, id, "name");
    const char *via = nt_kind(nt, r) == NK_CallNode ? sce_getter_of(nt_str(nt, r, "name")) : NULL;
    if (!via && !nt_is_const_ref_kind(nt_kind(nt, r))) continue;
    const char *cn = via ? via : nt_str(nt, r, "name");
    if (!cn || !m) continue;
    int i = sce_consts_slot(x, cn);
    if (via || nt_kind(nt, r) != NK_ConstantReadNode) {
      /* (`self.class::NAMES.include?(t)`: a read that hands the Array nowhere) */
      int pure = bop_name_has_reader(m, BOP_READ_ARRAY_INTACT) && !is_to_a_name(m) && !is_each_or_index(m) &&
                 !core_method_redefined(nt, "Array", m);
      if (via) x->ro[i] += pure;
      else x->paths[i] -= pure;
      continue;
    }
    /* (a reader that leaves the Array as it is, the builtin's: one a
       reopened Array gives of its own may change it; what a block does to
       the elements is nothing here, every literal String being frozen) */
    x->ro[i] += bop_name_has_reader(m, BOP_READ_ARRAY_INTACT) && !core_method_redefined(nt, "Array", m);
    x->to_a[i] += is_to_a_name(m);
  }
  x->upto = nt->count;
}
static void sce_consts_free(SceConsts *x) {
  for (int i = 0; i < x->n; i++) free(x->names[i]);
  free(x->names); free(x->reads); free(x->paths); free(x->ro); free(x->to_a); free(x->escapes);
  free(x->ix.slot);
  memset(x, 0, sizeof *x);
}
/* Is every read of constant `name` in the program the receiver of a call
   that leaves the Array as it is? Then its literal is what an each sees.
   But for `excused` reads the caller knows leave it as it is. With
   no_alias, a call that answers the Array itself (to_a) is a read that can
   change it later (`FLAGS.to_a << :c`): the attr splat reads the names once,
   ahead of anything that runs. */
static int sce_const_unmutated(const NodeTable *nt, SceConsts *x, const char *name, int excused, int no_alias) {
  sce_consts_catch_up(nt, x);
  int i = name_idx_find(&x->ix, x->names, x->n, name);
  if (i < 0) return excused == 0;
  if (x->paths[i]) return 0;
  return x->reads[i] - excused == x->ro[i] - (no_alias ? x->to_a[i] : 0);
}
/* Does a read of constant `name` hand the list itself on (sce_read_escapes)? Counted with the reads: a walk
   of the reads per ask grew as the loops times them. */
static int sce_const_list_escapes(const NodeTable *nt, SceConsts *x, const char *name) {
  sce_consts_catch_up(nt, x);
  int i = name_idx_find(&x->ix, x->names, x->n, name);
  return i >= 0 && x->escapes[i] > 0;
}
/* the element texts of an Array literal of Strings and Symbols (`%w(a b)`,
   `%i[a b]`, `["a", :b]`), or -1 */
static int sce_elems_symbols;   /* the last list sce_array_elems read held a Symbol */
static int sce_elems_strings;   /* and a String */
static int sce_array_elems(const NodeTable *nt, int v, const char ***out) {
  sce_elems_symbols = sce_elems_strings = 0;
  if (v < 0 || nt_kind(nt, v) != NK_ArrayNode) return -1;
  int en = 0; const int *els = nt_arr(nt, v, "elements", &en);
  const char **res = (const char **)malloc(sizeof(char *) * (size_t)(en > 0 ? en : 1));
  if (!res) return -1;
  for (int i = 0; i < en; i++) {
    NodeKind k = nt_kind(nt, els[i]);
    const char *t = k == NK_StringNode ? nt_str(nt, els[i], "content") : k == NK_SymbolNode ? nt_str(nt, els[i], "value") : NULL;
    if (!t || strlen(t) != nt_str_len(nt, els[i], k == NK_StringNode ? "content" : "value")) { free(res); return -1; }
    if (k == NK_SymbolNode) sce_elems_symbols = 1;
    else sce_elems_strings = 1;
    res[i] = t;
  }
  *out = res;
  return en;
}
/* the element texts (strings or symbols) of the literal array constant
   `name` is when statement `before` of `body` runs: written exactly once in
   this body, ahead of it, and never changed after (sce_const_unmutated).
   One written anywhere else could be shadowed by a superclass's or an
   enclosing scope's on the way, so only the body's own is read. -1 if not. */
static int lsp_write_value(const NodeTable *nt, int st, const char *name);
/* Is the write's value another write (`A = B = %w[a]`), so the table has a
   second name a change may come through? */
static int sce_write_aliased(const NodeTable *nt, int w) {
  int v = nt_ref(nt, w, "value");
  if (v < 0) return 0;
  NodeKind k = nt_kind(nt, v);
  return k == NK_ConstantWriteNode || k == NK_LocalVariableWriteNode || k == NK_InstanceVariableWriteNode ||
         k == NK_ClassVariableWriteNode || k == NK_GlobalVariableWriteNode || k == NK_ConstantPathWriteNode;
}
static int dmu_table_literal(const NodeTable *nt, int v, int *frozen);
/* Is the list write w gives constant `name` what an each sees: a frozen one of literals, whatever reads it (another
   class's constant of the name, which the program changes, among them), or one no read changes or hands on? */
static int sce_const_list_kept(const NodeTable *nt, SceConsts *x, int w, const char *name, int excused, int no_alias) {
  int frozen = 0;
  int tv = dmu_table_literal(nt, nt_ref(nt, w, "value"), &frozen);
  if (tv >= 0 && frozen && nt_kind(nt, tv) == NK_ArrayNode) return 1;
  return sce_const_unmutated(nt, x, name, excused, no_alias) && !sce_const_list_escapes(nt, x, name);
}
static int sce_const_elems(
const NodeTable *nt, SceConsts *x, int body, int before, const char *name, int excused,
                              const char ***out) {
  int w = -1;
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  for (int i = 0; i < bn; i++)
    if (nt_kind(nt, bb[i]) == NK_ConstantWriteNode && nt_str(nt, bb[i], "name") && sp_streq(nt_str(nt, bb[i], "name"), name)) {
      if (w >= 0 || i >= before) return -1;
      w = bb[i];
    }
  /* the attr splat (the only caller with excused reads) takes no alias */
  if (w < 0 || sce_write_aliased(nt, w) || !sce_const_list_kept(nt, x, w, name, excused, excused > 0)) return -1;
  /* (a list written `[..].freeze` is the literal only under the builtin's freeze) */
  int wv = nt_ref(nt, w, "value");
  if (wv >= 0 && nt_kind(nt, wv) == NK_CallNode && nt_name_is(nt, wv, SYM_FREEZE) && core_method_redefined(nt, "Array", "freeze")) return -1;
  return sce_array_elems(nt, lsp_write_value(nt, w, NULL), out);
}
/* the literal Array node the constant `name` is when statement `before` of
   `body` runs, under sce_const_elems's conditions; -1 if not */
static int sce_const_array(const NodeTable *nt, SceConsts *x, int body, int before, const char *name) {
  int w = -1;
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  for (int i = 0; i < bn; i++)
    if (nt_kind(nt, bb[i]) == NK_ConstantWriteNode && nt_str(nt, bb[i], "name") && sp_streq(nt_str(nt, bb[i], "name"), name)) {
      if (w >= 0 || i >= before) return -1;
      w = bb[i];
    }
  if (w < 0 || sce_write_aliased(nt, w) || !sce_const_list_kept(nt, x, w, name, 0, 0)) return -1;
  int wv = nt_ref(nt, w, "value");
  if (wv >= 0 && nt_kind(nt, wv) == NK_CallNode && nt_name_is(nt, wv, SYM_FREEZE) && core_method_redefined(nt, "Array", "freeze")) return -1;
  int v = lsp_write_value(nt, w, NULL);
  return v >= 0 && nt_kind(nt, v) == NK_ArrayNode ? v : -1;
}
/* `v.tr(from, to)` over literal from and to of plain characters (no range,
   no negation): the text of `s` with each character of from replaced by the
   character at its index in to, or to's last; 0 for a from the loop does
   not read */
static int sce_tr_text(const char *s, const char *from, const char *to, char *out, size_t cap) {
  size_t fl = strlen(from), tl = strlen(to), o = 0;
  if (!fl || !tl || from[0] == '^') return 0;
  /* (tr translates characters: a multibyte one in either operand is not one byte) */
  for (size_t k = 0; k < fl; k++) if ((unsigned char)from[k] >= 0x80) return 0;
  for (size_t k = 0; k < tl; k++) if ((unsigned char)to[k] >= 0x80) return 0;
  for (size_t k = 1; k + 1 < fl; k++) if (from[k] == '-') return 0;
  for (size_t k = 1; k + 1 < tl; k++) if (to[k] == '-') return 0;
  for (size_t k = 0; s[k]; k++) {
    if ((unsigned char)s[k] >= 0x80 || o + 1 >= cap) return 0;   /* ASCII texts only: a multibyte character is not one unit of tr here */
    const char *hit = strchr(from, s[k]);
    out[o++] = hit ? to[(size_t)(hit - from) < tl ? (size_t)(hit - from) : tl - 1] : s[k];
  }
  out[o] = 0;
  return 1;
}
/* `TABLE2 = TABLE1.map { |v| :"#{v.tr(?-, ?_)}" }` (or a String the block
   makes the same way, from v and literal parts), statement i of a class body
   with TABLE1 a literal Array of names the body holds (sce_const_elems):
   the write takes the literal Array the map answers, so a loop over TABLE2
   declares names (attr_each_expand) and the table reads as before. 0 when
   st is no such write. */
static int core_method_redefined(const NodeTable *nt, const char *cls, const char *name);
static int sce_fold_symbol_map(NodeTable *nt, SceConsts *x, int body, int i, int st) {
  if (nt_kind(nt, st) != NK_ConstantWriteNode) return 0;
  int v = nt_ref(nt, st, "value");
  if (v >= 0 && nt_kind(nt, v) == NK_CallNode && nt_name_is(nt, v, SYM_FREEZE) &&
      nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0) v = nt_ref(nt, v, "receiver");
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || !nt_name_is(nt, v, SYM_MAP) ||
      nt_ref(nt, v, "arguments") >= 0) return 0;
  int r = nt_ref(nt, v, "receiver"), ex = -1, tr_used = 0;
  const char *pv = NULL;
  if (r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !sce_map_shape(nt, v, &pv, &ex, &tr_used)) return 0;
  int symbol = nt_kind(nt, ex) == NK_InterpolatedSymbolNode;
  int pn = 0; const int *parts = nt_arr(nt, ex, "parts", &pn);
  /* (the map, and the tr the block may use, must be the builtin's: a reopened
     Array or String with its own answers something else) */
  if (core_method_redefined(nt, "Array", "map") || (tr_used && core_method_redefined(nt, "String", "tr"))) return 0;
  const char **els = NULL;
  int en = sce_const_elems(nt, x, body, i, nt_str(nt, r, "name"), 0, &els);
  if (en < 0) return 0;
  int *made = (int *)malloc(sizeof(int) * (size_t)(en > 0 ? en : 1));
  if (!made) { fprintf(stderr, "out of memory\n"); exit(1); }
  int ok = 1;
  for (int j = 0; j < en && ok; j++) {
    char text[512] = "", piece[256];
    size_t tlen = 0;
    for (int p = 0; p < pn && ok; p++) {
      const char *add = NULL;
      if (nt_kind(nt, parts[p]) == NK_StringNode) add = nt_str(nt, parts[p], "content");
      else {
        int e = nt_arr(nt, nt_ref(nt, parts[p], "statements"), "body", NULL)[0];
        if (nt_kind(nt, e) == NK_LocalVariableReadNode) add = els[j];
        else {
          int an = 0; const int *av = nt_call_args(nt, e, &an);
          if (!sce_tr_text(els[j], nt_str(nt, av[0], "content"), nt_str(nt, av[1], "content"), piece, sizeof piece)) ok = 0;
          add = piece;
        }
      }
      if (!ok || !add) { ok = 0; break; }
      size_t alen = strlen(add);
      if (tlen + alen + 1 > sizeof text) { ok = 0; break; }
      memcpy(text + tlen, add, alen + 1);
      tlen += alen;
    }
    if (!ok) break;
    int node = nt_new_node(nt, symbol ? "SymbolNode" : "StringNode");
    if (node < 0) { ok = 0; break; }
    nt_node_set_str(nt, node, symbol ? "value" : "content", text);
    made[j] = node;
  }
  if (ok) {
    int arr = nt_new_node(nt, "ArrayNode");
    if (arr < 0) ok = 0;
    else { nt_node_set_arr(nt, arr, "elements", made, en); nt_node_set_ref(nt, st, "value", arr); }
  }
  free(made); free(els);
  return ok;
}

/* ---- `attr_accessor(*FLAGS)` in a class or module body ----
   FLAGS = %i[a b]; attr_accessor(*FLAGS) declares a and b. With FLAGS an
   Array literal of Symbols or Strings written once in the body ahead of the
   call and never changed (sce_const_elems), the splat becomes those names,
   which the attr tables read. So does a local of the body (sce_local_elems),
   `names = %i[a b]; attr_accessor(*names)`: written by one statement ahead
   of the call and named by no other up to it. The call may be
   `singleton_class.attr_accessor(*FLAGS)`, or stand in the body's
   `class << self`. Any other splat is marked `attr_splat`: the call would
   declare nothing, so it is refused (feature_limit). */
static int attr_family(const char *nm) {
  return nm && (is_attr_name(nm));
}
/* Does the program def a method of attr family name nm (`def self.attr_accessor`, a module's
   `def attr_reader`)? A call of nm may reach it in place of Module's. */
static int attr_name_defined(const NodeTable *nt, const char *nm) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && sp_streq(dn, nm)) return 1;
  }
  /* (an alias of the name: `alias each clear`) */
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, d) {
    int nn = nt_ref(nt, d, "new_name");
    const char *v = nn >= 0 && nt_kind(nt, nn) == NK_SymbolNode ? nt_str(nt, nn, "value") : NULL;
    if (v && sp_streq(v, nm)) return 1;
  }
  /* (and a define_method or alias_method of the name: `define_method(:each) { }`) */
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    const char *cn = nt_str(nt, d, "name");
    int args = cn && (is_define_method_name(cn) || sp_streq(cn, "alias_method")) ? nt_ref(nt, d, "arguments") : -1, an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an >= 1 && (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode)) {
      const char *v = nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_SymbolNode ? "value" : "content");
      if (v && sp_streq(v, nm)) return 1;
    }
  }
  return 0;
}
/* ...or a removal or a visibility word whose names attr_splat_expand spells out the same way: Module's own (the
   program defines none of the name), which take a Symbol and a String alike. Where one is left with its splat it
   stays the call it was. */
static int splat_names_family(const NodeTable *nt, const char *nm) {
  if (attr_family(nm)) return 1;
  static const char *const words[] = { "remove_method", "undef_method", "private", "public", "protected", "module_function" };
  for (size_t w = 0; nm && w < sizeof words / sizeof words[0]; w++)
    if (sp_streq(nm, words[w])) return !attr_name_defined(nt, nm);
  return 0;
}
/* the `*NAME` arguments of attr calls in the program: reads of NAME that
   leave the Array as it is. One already spelled out stays in the table, cut
   off from the call (recorded in splat_done). */
static int attr_splat_reads(const NodeTable *nt, const SpBitset *splat_done, const char *name) {
  int n = 0;
  NtKindIter sp = nt_kind_iter_begin(nt, NK_SplatNode);
  while (nt_kind_iter_next(&sp)) {
    int e = nt_ref(nt, sp.id, "expression");
    if (sp_bits_test(splat_done, sp.id) && e >= 0 && sp_streq(nt_str(nt, e, "name"), name)) n++;
  }
  nt_kind_iter_close(&sp);
  NtKindIter it = nt_kind_iter_begin(nt, NK_CallNode);
  while (nt_kind_iter_next(&it)) {
    if (!attr_family(nt_str(nt, it.id, "name"))) continue;
    int an; const int *av = nt_call_args(nt, it.id, &an);
    for (int a = 0; a < an; a++) {
      int e = nt_kind(nt, av[a]) == NK_SplatNode ? nt_ref(nt, av[a], "expression") : -1;
      if (e >= 0 && nt_kind(nt, e) == NK_ConstantReadNode && sp_streq(nt_str(nt, e, "name"), name)) n++;
    }
  }
  nt_kind_iter_close(&it);
  return n;
}
/* self, none, or a bare `singleton_class`: the class's own accessors, which
   the attr tables read as `class << self` ones */
static int attr_splat_recv_ok(const NodeTable *nt, int rcv) {
  if (rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode) return 1;
  const char *nm = nt_kind(nt, rcv) == NK_CallNode ? nt_str(nt, rcv, "name") : NULL;
  return nm && sp_streq(nm, "singleton_class") && nt_ref(nt, rcv, "receiver") < 0 &&
         nt_ref(nt, rcv, "arguments") < 0 && nt_ref(nt, rcv, "block") < 0;
}
/* Does the subtree under id name local `name`, read or written? Not into a
   def, class or module, whose locals are their own. */
static int lsp_names_local(const NodeTable *nt, int id, const char *name) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (nt_is_class_mod_def_kind(k)) return 0;
  if (k == NK_LocalVariableReadNode || k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode ||
      k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode) {
    const char *nm = nt_str(nt, id, "name");
    if (nm && sp_streq(nm, name)) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, id); nt_child_next(nt, &_ci, &_ch); ) if (lsp_names_local(nt, _ch, name)) return 1; }
  return 0;
}
/* the Array literal statement st writes, through a chain of writes (`x = @x
   = [..]`), frozen or not; -1 if not one. With name, the chain must write
   local name. */
static int lsp_write_value(const NodeTable *nt, int st, const char *name) {
  int seen = !name, v = st;
  while (v >= 0) {
    NodeKind k = nt_kind(nt, v);
    if (k == NK_LocalVariableWriteNode) {
      const char *nm = nt_str(nt, v, "name");
      if (name && nm && sp_streq(nm, name)) seen = 1;
    } else if (k != NK_InstanceVariableWriteNode && k != NK_ClassVariableWriteNode &&
               k != NK_GlobalVariableWriteNode && k != NK_ConstantWriteNode) break;
    v = nt_ref(nt, v, "value");
  }
  if (!seen || v < 0) return -1;
  const char *cn = nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (cn && sp_streq(cn, "freeze") && nt_ref(nt, v, "receiver") >= 0 &&
      nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0)
    v = nt_ref(nt, v, "receiver");
  return nt_kind(nt, v) == NK_ArrayNode ? v : -1;
}
/* the element texts of the literal array local `name` holds when statement
   `before` of `body` runs: written by one statement of the body ahead of it,
   and named by no other statement up to the call (one could change it,
   `names << :c`, or rebind it). What follows the call cannot change what it
   declared. -1 if not. */
static int sce_local_elems(const NodeTable *nt, int body, int before, const char *name, const char ***out) {
  int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
  int w = -1;
  for (int i = 0; i < before && i < bn; i++) {
    if (!lsp_names_local(nt, bb[i], name)) continue;
    if (w >= 0) return -1;
    w = bb[i];
  }
  if (w < 0) return -1;
  int v = lsp_write_value(nt, w, name);
  if (v < 0 || lsp_names_local(nt, v, name)) return -1;
  return sce_array_elems(nt, v, out);
}
static int attr_splat_elems(const NodeTable *nt, SceConsts *x, const SpBitset *done, int body, int i,
                            int splat, const char ***out) {
  int e = nt_ref(nt, splat, "expression");
  NodeKind k = nt_kind(nt, e);
  if (k == NK_ConstantReadNode) {
    const char *cn = nt_str(nt, e, "name");
    return sce_const_elems(nt, x, body, i, cn, attr_splat_reads(nt, done, cn), out);
  }
  if (k == NK_LocalVariableReadNode) return sce_local_elems(nt, body, i, nt_str(nt, e, "name"), out);
  return k == NK_ArrayNode ? sce_array_elems(nt, e, out) : -1;
}
/* Conditional aliases need the names before attr_splat_expand runs.
   Ask the same question without rewriting the class body. */
int attr_splat_may_name(Compiler *c, int call, int splat, const char *name) {
  const NodeTable *nt = c->nt;
  int body = nt_parents((NodeTable *)nt)[call];
  if (nt_kind(nt, body) != NK_StatementsNode) return 1;
  int n = 0, i = 0;
  const int *bb = nt_arr(nt, body, "body", &n);
  while (i < n && bb[i] != call) i++;
  if (i == n) return 1;
  Compiler *was = sce_enter(c);
  SceConsts x = {0};
  SpBitset done = {0};
  const char **els = NULL;
  int count = attr_splat_elems(nt, &x, &done, body, i, splat, &els);
  int hit = count < 0;
  for (int j = 0; j < count && !hit; j++) hit = sp_streq(els[j], name);
  free(els);
  sce_consts_free(&x);
  g_sce_c = was;
  return hit;
}
/* the call's arguments with each `*CONST` / `*local` spelled out, or -1
   (marked); body and i: the class body and the statement the names are
   looked up before */
static int attr_splat_expand(NodeTable *nt, SceConsts *x, SpBitset *splat_done, int body, int i, int st) {
  int args = nt_ref(nt, st, "arguments"), an = 0;
  const int *av0 = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  int *av = (int *)malloc(sizeof(int) * (size_t)(an > 0 ? an : 1));
  if (!av) { fprintf(stderr, "out of memory\n"); exit(1); }
  if (an > 0) memcpy(av, av0, sizeof(int) * (size_t)an);
  int *out = NULL, no = 0, any = 0, ok = 1;
  for (int a = 0; a < an && ok; a++) {
    if (nt_kind(nt, av[a]) != NK_SplatNode) { xc_push(&out, &no, av[a]); continue; }
    any = 1;
    const char **els = NULL;
    int en = attr_splat_elems(nt, x, splat_done, body, i, av[a], &els);
    if (en < 0) { ok = 0; break; }
    for (int j = 0; j < en && ok; j++) {
      int sym = nt_new_node(nt, "SymbolNode");
      if (sym < 0) { ok = 0; break; }
      nt_node_set_str(nt, sym, "value", els[j]);
      nt_node_set_int(nt, sym, "node_line", nt_int(nt, st, "node_line", 0));
      xc_push(&out, &no, sym);
    }
    free(els);
    sp_bits_set(splat_done, av[a]);
  }
  free(av);
  if (!any) { free(out); return 0; }
  if (!ok) { free(out); if (attr_family(nt_str(nt, st, "name"))) nt_pass_flag_set(nt, st, NT_PF_ATTR_SPLAT); return 0; }
  nt_node_set_arr(nt, args, "arguments", out, no);
  free(out);
  return 1;
}
/* ---- a class body's loop over a literal table, unrolled -----------------
   `COLORS.each do |color, code| define_method(color) { ..code.. } end`, with
   COLORS a constant the body holds a Hash or an Array of literals (frozen or
   not), or the literal written in place: the loop becomes one copy of its
   block's body per entry, each read of a block variable the entry's literal.
   Every name define_method is then given is a literal, and a loop nested in
   the body over such a table (`"#{fg}_on_#{bg}"`) unrolls on the next round.
   Only a loop whose block holds no `next`, `break`, `redo` or `retry` of its
   own and writes none of its variables, and which defines a method or sets
   a constant (`const_set(name, Class.new(Base))`), is unrolled; the table's
   constant is written once, in the body ahead of the loop, and read elsewhere
   only where nothing can change it (anywhere, frozen). The
   loop's value, the table, is the last statement it leaves. The loops that
   set a constant unroll first (desugar_table_loop_const_sets), ahead of the
   builder lowering that notes
   what a `Class.new(parent)` held by a constant makes; the rest unroll late
   (desugar_table_loop_defines), once the steps between have put every body
   in place. A loop of the compile-time run's shape that sets a constant
   (`H.each { |k, v| const_set(v, Class.new(Base)) }`, H a constant the body
   gave a Hash literal: ct_try_loop) is the run's, which evaluates it whole
   at its point in the walk, or refuses it, as before; the unroll takes the
   other tables, an Array's, a literal's in place, a frozen Hash's. Of
   those, a loop unrolled for its const_sets alone must be closed over the
   entry (dmu_closed): one whose block keeps locals of its own (`klass =
   Class.new(parent); const_set(name, klass)`) stays as written, where the
   copies' constants would hold the locals, not the class builders their
   writes must. Every name a const_set gives must be a literal once the
   variables are the entry's (`n.gsub(/ /, "")` stays as written), a
   variable that names one read and never called on (`n << "x"` would
   change the entry, and the name with it), none a
   constant the program gives a value elsewhere (a `class M::One` ahead:
   const_set replaces it where a class definition would reopen it,
   ct_loop_consts_given_elsewhere), and the table's each must be the
   builtin one (ct_table_each_changed); else the loop stays as written,
   which Spinel refuses, as before. */

/* a literal an entry may be: copied into each place its variable is read */
static int dmu_leaf_literal(const NodeTable *nt, int v) {
  switch (nt_kind(nt, v)) {
    case NK_SymbolNode: case NK_StringNode: case NK_IntegerNode: case NK_FloatNode:
    case NK_NilNode: case NK_TrueNode: case NK_FalseNode:
      return 1;
    default:
      return 0;
  }
}
/* Are literals a and b the same Hash key (eql?): of one kind, and of one
   value? */
static int dmu_lit_same(const NodeTable *nt, int a, int b) {
  NodeKind k = nt_kind(nt, a);
  if (k != nt_kind(nt, b)) return 0;
  if (k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode) return 1;
  const char *x = k == NK_StringNode ? vis_arg_name(nt, a) : nt_str(nt, a, "value");
  const char *y = k == NK_StringNode ? vis_arg_name(nt, b) : nt_str(nt, b, "value");
  return x && y && sp_streq(x, y);
}
/* Does the program define Array#freeze or Hash#freeze again (a `freeze`
   that clears its receiver makes `[..].freeze` no table of its literals)? */
/* (asked once for a pass that unrolls, as each loop over a frozen table asks: -1 not yet, -2 no pass keeps it) */
static int dmu_freeze_kept = -2;
static int dmu_freeze_redefined(const NodeTable *nt) {
  if (dmu_freeze_kept >= 0) return dmu_freeze_kept;
  int r = core_method_redefined(nt, "Array", "freeze") || core_method_redefined(nt, "Hash", "freeze");
  if (dmu_freeze_kept == -1) dmu_freeze_kept = r;
  return r;
}
/* the Hash or Array literal of literals v is, through a `.freeze`; -1 if
   none. *frozen: the table was frozen */
static int dmu_table_literal_ex(const NodeTable *nt, int v, int *frozen, int keys);
static int dmu_table_literal(const NodeTable *nt, int v, int *frozen) { return dmu_table_literal_ex(nt, v, frozen, 0); }
/* (keys: a Hash's values are anything, as the loop reads its keys alone, `T.each_key`, or its copies read
   such a value where the table holds it, dmu_value_read) */
static int dmu_table_literal_ex(const NodeTable *nt, int v, int *frozen, int keys) {
  *frozen = 0;
  const char *cn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (cn && sp_streq(cn, "freeze") && nt_ref(nt, v, "receiver") >= 0 &&
      nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0) {
    /* (the builtin freeze: one the program defines again may change the table) */
    if (dmu_freeze_redefined(nt)) return -1;
    v = nt_ref(nt, v, "receiver"); *frozen = 1;
  }
  if (v < 0) return -1;
  int en = 0; const int *el;
  switch (nt_kind(nt, v)) {
    case NK_ArrayNode:
      el = nt_arr(nt, v, "elements", &en);
      for (int i = 0; i < en; i++) if (!dmu_leaf_literal(nt, el[i])) return -1;
      return v;
    case NK_HashNode:
      el = nt_arr(nt, v, "elements", &en);
      for (int i = 0; i < en; i++) {
        if (nt_kind(nt, el[i]) != NK_AssocNode) return -1;
        int kk = nt_ref(nt, el[i], "key"), vv = nt_ref(nt, el[i], "value");
        if (kk < 0 || vv < 0 || !dmu_leaf_literal(nt, kk) || (!keys && !dmu_leaf_literal(nt, vv))) return -1;
      }
      return v;
    default:
      return -1;
  }
}
/* The most variables a loop over a table of tuples takes (dmu_tuple_table) */
#define DMU_MAXV 8
/* An Array or Hash literal a tuple's Hash holds (not one a fold wrote,
   dmu_to_sym_list): one object, which every copy reads where the table
   holds it (dmu_place_hash) */
static int dmu_nested_lit(const NodeTable *nt, int v) {
  NodeKind k = nt_kind(nt, v);
  return (k == NK_ArrayNode || k == NK_HashNode) && !nt_int(nt, v, "dmu_folded", 0);
}
/* a literal a tuple's place may hold: a leaf literal, or an Array of leaf
   literals or a Hash of leaf keys (*box bit 1), which the copies may hand
   on only as a splat (dmu_splat_only); a Hash's values leaf literals, or
   Array or Hash literals (dmu_nested_lit, *box bit 2) */
static int dmu_tuple_place(const NodeTable *nt, int v, int *box) {
  if (dmu_leaf_literal(nt, v)) return 1;
  int en = 0, deep = 0; const int *el;
  switch (nt_kind(nt, v)) {
    case NK_ArrayNode:
      el = nt_arr(nt, v, "elements", &en);
      for (int i = 0; i < en; i++) if (!dmu_leaf_literal(nt, el[i])) return 0;
      *box |= 1;
      return 1;
    case NK_HashNode:
      el = nt_arr(nt, v, "elements", &en);
      for (int i = 0; i < en; i++) {
        if (nt_kind(nt, el[i]) != NK_AssocNode) return 0;
        int kk = nt_ref(nt, el[i], "key"), vv = nt_ref(nt, el[i], "value");
        if (kk < 0 || vv < 0 || !dmu_leaf_literal(nt, kk)) return 0;
        if (dmu_nested_lit(nt, vv)) deep = 1;
        else if (!dmu_leaf_literal(nt, vv)) return 0;
      }
      *box |= deep ? 3 : 1;
      return 1;
    default:
      return 0;
  }
}
/* The Array literal of tuples v is, through a `.freeze`: every entry an
   Array literal of n places, 2 <= n <= DMU_MAXV, each one a dmu_tuple_place
   (box[p]: some entry's place p is an Array or a Hash); -1 if none */
static int dmu_tuple_table(const NodeTable *nt, int v, int *n, int *box) {
  const char *cn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (cn && sp_streq(cn, "freeze") && nt_ref(nt, v, "receiver") >= 0 &&
      nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0) {
    if (dmu_freeze_redefined(nt)) return -1;
    v = nt_ref(nt, v, "receiver");
  }
  if (v < 0 || nt_kind(nt, v) != NK_ArrayNode) return -1;
  int en = 0; const int *el = nt_arr(nt, v, "elements", &en);
  if (en == 0) return -1;
  *n = -1;
  for (int p = 0; p < DMU_MAXV; p++) box[p] = 0;
  for (int i = 0; i < en; i++) {
    if (nt_kind(nt, el[i]) != NK_ArrayNode) return -1;
    int tn = 0; const int *tp = nt_arr(nt, el[i], "elements", &tn);
    if (tn < 2 || tn > DMU_MAXV || (*n >= 0 && tn != *n)) return -1;
    *n = tn;
    for (int p = 0; p < tn; p++) if (!dmu_tuple_place(nt, tp[p], &box[p])) return -1;
  }
  /* (a nested Array or Hash is read where a constant's table holds it: a
     literal's, a new table each time it runs, holds it nowhere to read) */
  for (int p = 0; p < *n; p++) if (box[p] & 2) return -1;
  return v;
}
/* Is every read of variable nm under node a splat's (`*nm`, `**nm`), which
   hands on a copy of what it holds? A def keeps its own locals */
static int dmu_splat_only(const NodeTable *nt, int node, const char *nm, int splatted) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 1;
  if (k == NK_LocalVariableReadNode) { const char *vn = nt_str(nt, node, "name"); return !vn || !sp_streq(vn, nm) || splatted; }
  /* (`v <<= x` calls the operator on what v holds, in place) */
  if (k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode) {
    const char *wn = nt_str(nt, node, "name");
    if (wn && sp_streq(wn, nm)) return 0;
  }
  int sp = (k == NK_SplatNode || k == NK_AssocSplatNode);
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); )
      if (!dmu_splat_only(nt, _ch, nm, sp && nt_kind(nt, _ch) == NK_LocalVariableReadNode)) return 0; }
  return 1;
}
/* Is the constant read by name nowhere but at r? (A tuple table's entries
   are Arrays another read could change, `T[0] << x`, or hand to a block) */
static int dmu_const_read_only_at(const NodeTable *nt, const char *cn, int r) {
  static const NodeKind K[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, K[q], id) { const char *nm = nt_str(nt, id, "name"); if (id != r && nm && sp_streq(nm, cn)) return 0; }
  return 1;
}
/* a call that reads a table and changes nothing of it */
static int dmu_reader_name(const char *nm) {
  static const char *const R[] = { "each", "each_pair", "each_key", "each_value", "each_with_index",
    "keys", "values", "key?", "has_key?", "include?", "member?", "fetch", "[]", "size", "length",
    "map", "select", "reject", "find", "any?", "all?", "count", "to_a", "first", "frozen?", NULL };
  return nm && str_in(nm, R);
}
/* Is w the one write of constant cn, and every other reference of it but
   skip one that cannot change the table it holds? (parents: the call each
   read is the receiver of, -1 for none) */
/* Is st a statement of a class or module body other than body? */
/* The last name of the class or module whose body is frame id's, NULL for
   one with none (a `Class.new` block, which opens no constant scope) */
static const char *dmu_owner_name(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k != NK_ClassNode && k != NK_ModuleNode) return NULL;
  int cp = nt_ref(nt, id, "constant_path");
  return cp >= 0 && (nt_kind(nt, cp) == NK_ConstantReadNode || nt_kind(nt, cp) == NK_ConstantPathNode) ? nt_str(nt, cp, "name") : NULL;
}
/* What the refs of one constant name hold against an ask of it
   (dmu_const_settled): refs that are neither a read nor a plain write, plain
   writes no other owner's body excuses, plain writes by the owner that does,
   and reads which are not a reader's receiver. */
typedef struct { int other, loose, bad, excused; } DmuName;
/* The nodes below n0 that write or read a constant, filed by the hash of the name as a round of
   dmu_unroll_loops finds them (made at the round's first ask): a loop the round unrolls only blanks
   nodes below n0, so a node that refers to the name when asked is among those filed, and the ask reads
   each again. A walk of every node per loop over a constant grew as the loops times the program.
   With them, made once for the round: the class or module a statement or a body is in, the names
   given to another class or module, and each constant name's DmuName. */
typedef struct {
  int nb; int *head, *next; unsigned *hv;
  int n, alias_made, any_alias, nnames, cnames;
  int *frame_of, *stmt_of;   /* body -> its class or module; statement -> the body it stands in (else -1) */
  SpStrIntMap aliased, names, owned, reader;
  DmuName *name;
} DmuConsts;
static const char *dmu_const_ref_name(const NodeTable *nt, int id);
static void dmu_frames_build(const NodeTable *nt, DmuConsts *x) {
  int n = x->n = nt->count;
  x->frame_of = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  x->stmt_of = sp_xmalloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
  for (int i = 0; i < n; i++) x->frame_of[i] = x->stmt_of[i] = -1;
  for (int id = 0; id < n; id++) {
    if (!class_def_opens_frame(nt, id)) continue;
    int b = class_def_body(nt, id);
    if (b < 0) continue;
    if (x->frame_of[b] < 0) x->frame_of[b] = id;
    if (nt_kind(nt, b) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, b, "body", &bn);
    for (int i = 0; i < bn; i++) if (bb[i] >= 0 && x->stmt_of[bb[i]] < 0) x->stmt_of[bb[i]] = b;
  }
}
/* The owner of a body (a reopening of it, `class ::C`, writes the same constant, so a body of another owner's name only;
   a file's top level is Object's, and an owner told no other way, a `Class.new` block, which opens no constant scope,
   excuses nothing) */
static const char *dmu_body_owner(const NodeTable *nt, DmuConsts *x, int body) {
  const char *own = body >= 0 && body < x->n && x->frame_of[body] >= 0 ? dmu_owner_name(nt, x->frame_of[body]) : NULL;
  for (int i = 0; !own && i < nt_nroots(nt); i++)
    if (nt_ref(nt, nt_root(nt, i), "statements") == body) own = "Object";
  return own;
}
/* Does the program give name nm to another class or module, or another
   name to it (`D = C`: a `class D` body is C's then)? */
static int dmu_owner_taken(const NodeTable *nt, DmuConsts *x, const char *nm) {
  if (!x->alias_made) {
    x->alias_made = 1;
    /* (a plain write, `D = C`, or a path's, `Holder::D = C`) */
    static const NodeKind K[] = { NK_ConstantWriteNode, NK_ConstantPathWriteNode };
    for (int q = 0; q < 2; q++)
      NT_FOREACH_KIND(nt, K[q], id) {
        int v = nt_ref(nt, id, "value");
        if (v < 0 || (nt_kind(nt, v) != NK_ConstantReadNode && nt_kind(nt, v) != NK_ConstantPathNode)) continue;
        const char *wn = dmu_const_ref_name(nt, id), *vn = nt_str(nt, v, "name");
        if (!wn || !vn) x->any_alias = 1;
        else {
          sp_strint_put_copy(&x->aliased, wn, 1, 64);
          sp_strint_put_copy(&x->aliased, vn, 1, 64);
        }
      }
  }
  return x->any_alias || sp_strint_get(&x->aliased, nm, 0);
}
static int dmu_other_body_stmt(const NodeTable *nt, DmuConsts *x, int st, int body) {
  /* (the owner of body: a reopening of it, `class ::C`, writes the same
     constant, so a body of another owner's name only; a file's top level
     is Object's, and an owner told no other way, a `Class.new` block,
     which opens no constant scope, excuses nothing) */
  if (!x->frame_of) dmu_frames_build(nt, x);
  const char *own = dmu_body_owner(nt, x, body);
  if (!own || dmu_owner_taken(nt, x, own)) return 0;
  int b = st >= 0 && st < x->n ? x->stmt_of[st] : -1;
  if (b < 0 || b == body) return 0;
  const char *on = dmu_owner_name(nt, x->frame_of[b]);
  return on && !sp_streq(on, own) && !dmu_owner_taken(nt, x, on);
}
/* The name a node writes or reads a constant by (a path write's by its target), else NULL */
static const char *dmu_const_ref_name(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  int t = k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode ||
                  k == NK_ConstantPathOperatorWriteNode ? nt_ref(nt, id, "target") : -1;
  return t >= 0 ? nt_str(nt, t, "name")
                : (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode ||
                   k == NK_ConstantOperatorWriteNode || k == NK_ConstantAndWriteNode ||
                   k == NK_ConstantReadNode || k == NK_ConstantTargetNode || k == NK_ConstantPathTargetNode) ? nt_str(nt, id, "name") : NULL;
}
/* The nodes below n0 that write or read a constant, filed by the hash of the name as a round of
   dmu_unroll_loops finds them (made at the round's first ask): a loop the round unrolls only blanks
   nodes below n0, so a node that refers to the name when asked is among those filed, and the ask reads
   each again. A walk of every node per loop over a constant grew as the loops times the program. */
static void dmu_consts_build(const NodeTable *nt, int n0, DmuConsts *x) {
  int nb = 64;
  while (nb < n0 / 4) nb <<= 1;
  x->nb = nb;
  x->head = sp_xmalloc(sizeof(int) * (size_t)nb);
  x->next = sp_xmalloc(sizeof(int) * (size_t)(n0 > 0 ? n0 : 1));
  x->hv = sp_xmalloc(sizeof(unsigned) * (size_t)(n0 > 0 ? n0 : 1));
  for (int b = 0; b < nb; b++) x->head[b] = -1;
  for (int id = n0 - 1; id >= 0; id--) {   /* (from the last: each chain reads in id order) */
    const char *nm = dmu_const_ref_name(nt, id);
    if (!nm) continue;
    x->hv[id] = sp_strhash(nm);
    int b = (int)(x->hv[id] & (unsigned)(nb - 1));
    x->next[id] = x->head[b]; x->head[b] = id;
  }
}
static void dmu_consts_free(DmuConsts *x) {
  free(x->head); free(x->next); free(x->hv); free(x->frame_of); free(x->stmt_of); free(x->name);
  sp_strint_free_owned(&x->aliased);
  sp_strint_free_owned(&x->names);
  sp_strint_free_owned(&x->reader);
  sp_strint_free_owned(&x->owned);
  memset(x, 0, sizeof *x);
}
/* Does the program reach constant cn by reflection, where a read of it by
   name does not show (`C.const_get(:TABLE).clear`, a const_set or a
   remove_const of the name, or of a path ending in it, or of a name
   computed at run time)? A receiverless const_set or remove_const of a
   computed name changes a constant of its own self alone: when the table is
   one its body writes and reads first (own, the body's class or module's
   last name), such a call in a class or module body of another name, reached
   through a builtin iterator's blocks only (an iterator of the name the
   program does not define), or a const_set in the loop's own
   block (blk), whose names the unroll folds to literals and checks
   (dmu_unroll_one), is not asked. */
static const char *dmu_frame_name(const NodeTable *nt, int frame) {
  int cp = frame >= 0 ? nt_ref(nt, frame, "constant_path") : -1;
  if (cp < 0) return NULL;
  NodeKind k = nt_kind(nt, cp);
  return k == NK_ConstantReadNode || k == NK_ConstantPathNode ? nt_str(nt, cp, "name") : NULL;
}
static int dmu_self_elsewhere(const NodeTable *nt, const int *par, int id, int blk, const char *own) {
  static const char *const IT[] = { "each", "each_pair", "each_with_index", "map", "times", NULL };
  for (int from = id, q = par[id]; q >= 0; from = q, q = par[q]) {
    if (q == blk) return 1;
    NodeKind k = nt_kind(nt, q);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      const char *fn = from == nt_ref(nt, q, "body") ? dmu_frame_name(nt, q) : NULL;
      return fn && !sp_streq(fn, own);
    }
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_LambdaNode) return 0;
    if (k == NK_BlockNode) {
      int call = par[q];
      const char *cm = call >= 0 && nt_kind(nt, call) == NK_CallNode && nt_ref(nt, call, "block") == q ? nt_str(nt, call, "name") : NULL;
      /* (an iterator the program defines may run the block with another self) */
      if (!cm || !str_in(cm, IT) || nt_ref(nt, call, "receiver") < 0 || attr_name_defined(nt, cm)) return 0;
    }
  }
  return 0;
}
/* The calls dmu_const_reflected asks of, by name alone: gathered once and kept until the table adds a node,
   rewrites a name or changes a kind, as every loop over a table asks (a walk of every call per loop grew as
   the loops times the calls). What a call passes is read at each ask. */
/* the calls that reach a constant by reflection */
static const char *const DMU_REFLECT[] = { "const_get", "const_set", "remove_const", "const_source_location", NULL };
/* (a pass that unrolls only adds copies and empties blocks: the list takes the new nodes) */
static int dmu_reflect_grows = 0;
static const int *dmu_reflect_calls(const NodeTable *nt, int *n) {
  static const char *const *const R = DMU_REFLECT;
  AnSceCaches *sc = an_sce_get(g_sce_c);
  int grown = dmu_reflect_grows == 2 && sc->dmu_reflect.nt == nt && sc->dmu_reflect.count <= nt->count;
  if (grown || sc->dmu_reflect.nt != nt || sc->dmu_reflect.count != nt->count ||
      sc->dmu_reflect.ver != nt->version || sc->dmu_reflect.kver != nt->kind_retype_ver) {
    int from = grown ? sc->dmu_reflect.count : 0;
    if (!grown) sc->dmu_reflect.n = 0;
    for (int id = from; id < nt->count; id++) {
      if (nt_kind(nt, id) != NK_CallNode) continue;
      const char *nm = nt_str(nt, id, "name");
      /* (and the sends that may call one: dmu_const_reflected reads the name sent) */
      if (!nm || (!str_in(nm, R) && !sp_streq(nm, "send") && !sp_streq(nm, "__send__") && !sp_streq(nm, "public_send"))) continue;
      SP_VEC_ENSURE(sc->dmu_reflect.ids, sc->dmu_reflect.cap, sc->dmu_reflect.n + 1, 16);
      sc->dmu_reflect.ids[sc->dmu_reflect.n++] = id;
    }
    sc->dmu_reflect.nt = nt; sc->dmu_reflect.count = nt->count;
    sc->dmu_reflect.ver = nt->version; sc->dmu_reflect.kver = nt->kind_retype_ver;
    if (dmu_reflect_grows == 1) dmu_reflect_grows = 2;
  }
  *n = sc->dmu_reflect.n;
  return sc->dmu_reflect.ids;
}
/* Does def d only answer a literal or an instance variable (`def get = @zone`): whatever it runs on is left as it
   is, and handed to no one? */
static int dmu_def_answers_plain(const NodeTable *nt, int d) {
  int b = nt_ref(nt, d, "body"), n = 0;
  if (nt_ref(nt, d, "parameters") >= 0) return 0;
  if (b < 0) return 1;
  if (nt_kind(nt, b) != NK_StatementsNode) return 0;
  const int *v = nt_arr(nt, b, "body", &n);
  for (int i = 0; i < n; i++)
    switch (nt_kind(nt, v[i])) {
    case NK_InstanceVariableReadNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_IntegerNode:
    case NK_SymbolNode: case NK_StringNode: break;
    default: return 0;
    }
  return 1;
}
/* May a method the program defines under name m run on a constant's Array, Hash or String, or on a class: one of a module
   (which may be mixed in), of Object, of a block's class, of the file's top level, or a singleton one of an object?
   One a class of the program's own defines (`def self.m` and `class << self` too) does not. With cls, m is called
   on a class, which finds a singleton method of its own or of a class above it. */
static int dmu_def_reaches(const NodeTable *nt, const int *par, const char *m, int cls) {
  static const char *const OWN[] = { "Array", "Hash", "String", "Object", "BasicObject", "Class", "Module", NULL };
  static const NodeKind K[] = { NK_DefNode, NK_AliasMethodNode, NK_CallNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, K[q], d) {
      const char *dn = NULL;
      int an = 0;
      if (K[q] == NK_DefNode) dn = !cls && dmu_def_answers_plain(nt, d) ? NULL : nt_str(nt, d, "name");
      else if (K[q] == NK_AliasMethodNode) dn = an_literal_name(nt, nt_ref(nt, d, "new_name"));
      else {
        /* (any call the name is spelled to: define_method, alias_method, a send of either, def_delegator) */
        const int *av = nt_call_args(nt, d, &an);
        for (int i = 0; i < an && !dn; i++) { const char *w = an_literal_name(nt, av[i]); if (w && sp_streq(w, m)) dn = w; }
        if (dn && nt_name_is(nt, d, SYM_RESPOND_TO_P)) dn = NULL;
        /* (a package's `native_share "new", ..` tells of a C function, and defines nothing) */
        if (dn && nt_ref(nt, d, "receiver") < 0 && sp_streq(nt_str(nt, d, "name"), "native_share") && !attr_name_defined(nt, "native_share")) dn = NULL;
      }
      if (!dn || !sp_streq(dn, m)) continue;
      /* (`Array.define_method(:m)`, as `def ARR.m`: on another object, wherever it is written) */
      int on = K[q] == NK_AliasMethodNode ? -1 : nt_ref(nt, d, "receiver"), own = 0;
      if (on >= 0 && nt_kind(nt, on) != NK_SelfNode) return 1;
      for (int a = par[d]; a >= 0 && !own; a = par[a]) {
        NodeKind k = nt_kind(nt, a);
        if (k == NK_SingletonClassNode && nt_kind(nt, nt_ref(nt, a, "expression")) == NK_SelfNode) { on = a; continue; }
        if (k == NK_ModuleNode && on >= 0) own = 1;
        else if (k == NK_ModuleNode || nt_is_block_kind(k) || k == NK_SingletonClassNode) return 1;
        else if (k == NK_ClassNode) {
          int cp = nt_ref(nt, a, "constant_path");
          const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
          if (!cn || (on < 0 ? str_in(cn, OWN) : cls)) return 1;
          own = 1;
        }
      }
      if (!own) return 1;
    }
  return 0;
}
static const char *const DMU_ERROR_READS[] = { "receiver", "args", NULL };
/* Is local v written anywhere inside node n (a block or a def, its parameters' defaults too, or one nested in it)? */
static int dmu_local_written_in(const NodeTable *nt, const int *par, int n, const char *v) {
  for (int id = 0; id < nt->count; id++) {
    if (!nt_is_lvar_write_kind(nt_kind(nt, id)) || !sp_streq(nt_str(nt, id, "name"), v)) continue;
    for (int a = par[id]; a >= 0; a = par[a]) if (a == n) return 1;
  }
  return 0;
}
/* Is argument a a name that is neither receiver nor args, spelled by a literal or the parameter of a block that an
   `each` over an Array of such literals runs (`[:a, :b].each { |n| obj.send(n) }`)? */
static int dmu_lit_arg_ok(const NodeTable *nt, const int *par, int a) {
  NodeKind k = nt_kind(nt, a);
  if (k == NK_SymbolNode || k == NK_StringNode) { const char *w = an_literal_name(nt, a); return w && !str_in(w, DMU_ERROR_READS); }
  if (k != NK_LocalVariableReadNode || nt_int(nt, a, "depth", 0) != 0) return 0;
  const char *v = nt_str(nt, a, "name");
  int b = par[a];
  while (b >= 0 && nt_kind(nt, b) != NK_BlockNode && nt_kind(nt, b) != NK_DefNode && !nt_is_class_or_mod_kind(nt_kind(nt, b)))
    b = par[b];
  if (!v || b < 0 || nt_kind(nt, b) != NK_BlockNode || par[b] < 0 || nt_kind(nt, par[b]) != NK_CallNode ||
      nt_ref(nt, par[b], "block") != b || !nt_name_is(nt, par[b], SYM_EACH))
    return 0;
  int bp = nt_ref(nt, b, "parameters");
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  int rn = 0; const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  if (rn != 1 || nt_kind(nt, rq[0]) != NK_RequiredParameterNode || !sp_streq(nt_str(nt, rq[0], "name"), v) ||
      dmu_local_written_in(nt, par, b, v))
    return 0;
  int r = nt_ref(nt, par[b], "receiver"), en = 0;
  const int *ev = r >= 0 && nt_kind(nt, r) == NK_ArrayNode ? nt_arr(nt, r, "elements", &en) : NULL;
  if (!ev) return 0;
  for (int i = 0; i < en; i++) {
    NodeKind ek = nt_kind(nt, ev[i]);
    const char *w = ek == NK_SymbolNode || ek == NK_StringNode ? an_literal_name(nt, ev[i]) : NULL;
    if (!w || str_in(w, DMU_ERROR_READS)) return 0;
  }
  return 1;
}
/* Does the program take a Method of a name it computes (`o.method(n)`)? */
static int dmu_looks_up_computed(const NodeTable *nt) {
  static const char *const M[] = { "method", "public_method", "singleton_method", "instance_method",
    "public_instance_method", NULL };
  NT_FOREACH_KIND(nt, NK_CallNode, c) {
    if (!str_in(nt_str(nt, c, "name"), M)) continue;
    int an = 0; const int *av = nt_call_args(nt, c, &an);
    if (an >= 1 && !an_literal_name(nt, av[0])) return 1;
  }
  return 0;
}
/* Does the name a send computes come only from such literals: a required parameter, never written (a default
   included), of the one def of its name, which every call of that name passes one of (dmu_lit_arg_ok)? No literal
   spells the def's name, so no send calls it but by that name: one whose name the program computes takes it from
   literals too, which dmu_error_read asks of each, and a Method of a computed name (`method(n).call`) leaves
   none of them literal. */
static int dmu_send_name_literal(const NodeTable *nt, const int *par, int a) {
  if (nt_kind(nt, a) != NK_LocalVariableReadNode || nt_int(nt, a, "depth", 0) != 0) return 0;
  const char *v = nt_str(nt, a, "name");
  int d = par[a];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode && nt_kind(nt, d) != NK_BlockNode && !nt_is_class_or_mod_kind(nt_kind(nt, d)))
    d = par[d];
  if (!v || d < 0 || nt_kind(nt, d) != NK_DefNode || dmu_local_written_in(nt, par, d, v)) return 0;
  const char *dn = nt_str(nt, d, "name");
  int ps = nt_ref(nt, d, "parameters"), rn = 0, at = -1;
  const int *rq = ps >= 0 && nt_kind(nt, ps) == NK_ParametersNode ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  for (int i = 0; i < rn; i++)
    if (nt_kind(nt, rq[i]) == NK_RequiredParameterNode && sp_streq(nt_str(nt, rq[i], "name"), v)) at = i;
  int on = 0;
  if (!dn || at < 0 || nt_ref(nt, ps, "rest") >= 0 || (nt_arr(nt, ps, "optionals", &on), on > 0)) return 0;
  NT_FOREACH_KIND(nt, NK_DefNode, o) if (o != d && sp_streq(nt_str(nt, o, "name"), dn)) return 0;
  NT_FOREACH_KIND(nt, NK_SymbolNode, w) if (sp_streq(nt_str(nt, w, "value"), dn)) return 0;
  NT_FOREACH_KIND(nt, NK_StringNode, w) if (sp_streq(nt_str(nt, w, "content"), dn)) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, c) {
    if (!sp_streq(nt_str(nt, c, "name"), dn)) continue;
    int an = 0; const int *av = nt_call_args(nt, c, &an);
    if (at >= an || (nt_ref(nt, c, "block") >= 0 && nt_kind(nt, nt_ref(nt, c, "block")) == NK_BlockArgumentNode)) return 0;
    for (int i = 0; i <= at; i++) if (nt_kind(nt, av[i]) == NK_SplatNode || nt_kind(nt, av[i]) == NK_KeywordHashNode) return 0;
    if (!dmu_lit_arg_ok(nt, par, av[at])) return 0;
  }
  return !dmu_looks_up_computed(nt);
}
/* Does a send of v at id only forward what a method_missing was asked (`def method_missing(n, *a) = @t.send(n, *a)`):
   its own name parameter, never written, its answer the method's own? A call elsewhere spells or computes the
   name, and keeps the answer or not. A method_missing the program reaches by itself (a call or a Symbol of it, a
   super with arguments, a Method of a name it computes) may be given any name. */
static int dmu_send_forwards_missing(const NodeTable *nt, const int *par, int id, int v) {
  static const char mm[] = "method_missing";
  if (nt_kind(nt, v) != NK_LocalVariableReadNode) return 0;
  const char *n = nt_str(nt, v, "name");
  int b = par[id], d = b >= 0 ? par[b] : -1, bn = 0, rn = 0;
  if (!n || d < 0 || nt_kind(nt, b) != NK_StatementsNode || nt_kind(nt, d) != NK_DefNode || nt_ref(nt, d, "body") != b ||
      !sp_streq(nt_str(nt, d, "name"), mm) || dmu_local_written_in(nt, par, d, n)) return 0;
  const int *bv = nt_arr(nt, b, "body", &bn);
  int ps = nt_ref(nt, d, "parameters");
  const int *rq = ps >= 0 && nt_kind(nt, ps) == NK_ParametersNode ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  if (bn < 1 || bv[bn - 1] != id || rn < 1 || nt_kind(nt, rq[0]) != NK_RequiredParameterNode ||
      !sp_streq(nt_str(nt, rq[0], "name"), n)) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, c) if (sp_streq(nt_str(nt, c, "name"), mm)) return 0;
  /* (`when :method_missing` only compares) */
  NT_FOREACH_KIND(nt, NK_SymbolNode, y)
    if (sp_streq(nt_str(nt, y, "value"), mm) && (par[y] < 0 || nt_kind(nt, par[y]) != NK_WhenNode)) return 0;
  NT_FOREACH_KIND(nt, NK_StringNode, y) if (sp_streq(nt_str(nt, y, "content"), mm)) return 0;
  NT_FOREACH_KIND(nt, NK_SuperNode, z) {
    int f = par[z];
    while (f >= 0 && nt_kind(nt, f) != NK_DefNode) f = par[f];
    if (f >= 0 && sp_streq(nt_str(nt, f, "name"), mm)) return 0;
  }
  return !dmu_looks_up_computed(nt);
}
static int dmu_answer_kept_at(const NodeTable *nt, const int *par, int id);
/* Is Symbol k the key of a keyword that makes one of Ruby's own errors (`NoMethodError.new(msg, :m, receiver: x)`)?
   Its `new` takes the name and hands it to no one, but where the program reopens the class or redefines `new`. */
static int dmu_error_new_key(const NodeTable *nt, const int *par, int k) {
  static const char *const E[] = { "NameError", "NoMethodError", "FrozenError", "KeyError", NULL };
  int a = par[k], h = a >= 0 ? par[a] : -1, as = h >= 0 ? par[h] : -1, c = as >= 0 ? par[as] : -1;
  if (c < 0 || nt_kind(nt, a) != NK_AssocNode || nt_ref(nt, a, "key") != k || nt_kind(nt, h) != NK_KeywordHashNode ||
      nt_kind(nt, as) != NK_ArgumentsNode || nt_kind(nt, c) != NK_CallNode) return 0;
  const char *m = nt_str(nt, c, "name");
  int r = nt_ref(nt, c, "receiver");
  if (!m || !sp_streq(m, "new") || r < 0 || nt_kind(nt, r) != NK_ConstantReadNode || !str_in(nt_str(nt, r, "name"), E)) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, d) {
    int cp = nt_ref(nt, d, "constant_path");
    const char *n = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (n && (str_in(n, E) || sp_streq(n, "Exception") || sp_streq(n, "StandardError"))) return 0;
  }
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, d) if (str_in(nt_str(nt, d, "name"), E)) return 0;
  /* (`NoMethodError.prepend(M)`, a send of it, a define_singleton_method: any call on one but its `new`) */
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    int q = nt_ref(nt, d, "receiver");
    if (q >= 0 && nt_is_const_ref_kind(nt_kind(nt, q)) && str_in(nt_str(nt, q, "name"), E) && !nt_name_is(nt, d, SYM_NEW)) return 0;
  }
  return !dmu_def_reaches(nt, par, "new", 0);
}
/* Does the program read what a NameError holds and keep it (`e.receiver << x`, `e.args`, a send of either name,
   Symbol or String spelled, or of a name it computes from anything but literals)? A call of a name the receiver
   does not have hands the receiver and the arguments on that way. A read only tested or asked
   (`e.receiver.equal?(recv)`) hands on nothing. */
static int dmu_error_read(const NodeTable *nt, const int *par) {
  static const NodeTable *memo_nt; static unsigned memo_ver; static int memo_count = -1, memo, busy;
  if (busy) return 1;
  if (memo_nt == nt && memo_ver == nt->version && memo_count == nt->count) return memo;
  busy = 1;
  int r = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *m = nt_str(nt, id, "name");
    if (str_in(m, DMU_ERROR_READS) && dmu_answer_kept_at(nt, par, id)) { r = 1; break; }
    if (m && (sp_streq(m, "send") || sp_streq(m, "__send__") || sp_streq(m, "public_send"))) {
      int an = 0; const int *av = nt_call_args(nt, id, &an);
      if (an < 1 || (!an_literal_name(nt, av[0]) && !dmu_send_name_literal(nt, par, av[0]) &&
                     !dmu_send_forwards_missing(nt, par, id, av[0]))) { r = 1; break; }
    }
  }
  if (!r) NT_FOREACH_KIND(nt, NK_SymbolNode, id) if (str_in(nt_str(nt, id, "value"), DMU_ERROR_READS) && !dmu_error_new_key(nt, par, id)) { r = 1; break; }
  if (!r) NT_FOREACH_KIND(nt, NK_StringNode, id) if (str_in(nt_str(nt, id, "content"), DMU_ERROR_READS)) { r = 1; break; }
  busy = 0;
  memo_nt = nt; memo_ver = nt->version; memo_count = nt->count; memo = r;
  return r;
}
/* Does a call of m on a constant's Array, Hash or String leave it as it is and hand it to no one: a question of
   the builtin's, or a name none of them has (`new`, `json_create`: NoMethodError) where no one reads the error's receiver? */
static int dmu_asks_only(const NodeTable *nt, const int *par, const char *m) {
  static const char *const Q[] = { "is_a?", "kind_of?", "instance_of?", "respond_to?", "nil?", "frozen?", "!", "class",
    "object_id", "equal?", "<", "<=", ">", ">=", NULL };
  if (!m) return 0;
  if (!str_in(m, Q) && (core_method_vis("Array", m, 1, NULL) || core_method_vis("Hash", m, 1, NULL) ||
                        core_method_vis("String", m, 1, NULL) || dmu_error_read(nt, par)))
    return 0;
  return !dmu_def_reaches(nt, par, m, 0) && !dmu_def_reaches(nt, par, "method_missing", 0) &&
         !dmu_def_reaches(nt, par, "respond_to_missing?", 0);
}
/* the def, class, module or file whose locals node id names: one a def's receiver, a class's path or superclass, or
   a `class <<`'s object reads is the frame's around it */
int dmu_local_frame(const NodeTable *nt, const int *par, int id) {
  int a = par[id];
  for (int from = id; a >= 0 && par[a] >= 0; from = a, a = par[a]) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_DefNode ? nt_ref(nt, a, "receiver") != from
                        : (k == NK_SingletonClassNode || nt_is_class_or_mod_kind(k)) && nt_ref(nt, a, "body") == from) break;
  }
  return a;
}
static int dmu_answer_kept(const NodeTable *nt, const int *par, int id, int depth);
/* Is r always a String: a literal, or a `gsub(a, b)` or `sub(a, b)`, which only String has? */
static int dmu_makes_string(const NodeTable *nt, int r) {
  if (nt_kind(nt, r) == NK_StringNode || nt_kind(nt, r) == NK_InterpolatedStringNode) return 1;
  const char *m = nt_kind(nt, r) == NK_CallNode ? nt_str(nt, r, "name") : NULL;
  int an = 0; const int *av = m ? nt_call_args(nt, r, &an) : NULL;
  if (!m || (!sp_streq(m, "gsub") && !sp_streq(m, "sub")) || nt_ref(nt, r, "receiver") < 0 || an != 2) return 0;
  for (int i = 0; i < an; i++) if (nt_kind(nt, av[i]) == NK_SplatNode) return 0;
  return !attr_name_defined(nt, m);
}
/* Does r always make an Array of its own: a literal, or a String's split? One the program defines on another
   object (`def self.split`) counts unless the receiver is a String. */
static int dmu_makes_array(const NodeTable *nt, const int *par, int r) {
  if (r < 0) return 0;
  if (nt_kind(nt, r) == NK_ArrayNode) return 1;
  const char *m = nt_kind(nt, r) == NK_CallNode ? nt_str(nt, r, "name") : NULL;
  int o = m ? nt_ref(nt, r, "receiver") : -1;
  return o >= 0 && sp_streq(m, "split") && nt_ref(nt, r, "block") < 0 && !ct_table_each_changed(nt, par, nt->count, "String", "split") &&
         (dmu_makes_string(nt, o) || !attr_name_defined(nt, "split"));
}
/* Does an `each` call throw away its block's value (`list.each { |p| m = m.const_get(p) }`)? Array's own does.
   An Enumerator's need not (`list.map.each { }` collects it), nor one the program defines, so the receiver is
   an Array dmu_makes_array sees made, or a local every write of which is one. */
static int dmu_each_drops_block_value(const NodeTable *nt, const int *par, int call) {
  static const NodeKind W[] = { NK_LocalVariableOperatorWriteNode, NK_LocalVariableOrWriteNode,
    NK_LocalVariableAndWriteNode, NK_LocalVariableTargetNode, NK_RequiredParameterNode, NK_OptionalParameterNode,
    NK_RestParameterNode, NK_RequiredKeywordParameterNode, NK_OptionalKeywordParameterNode,
    NK_KeywordRestParameterNode, NK_BlockParameterNode, NK_BlockLocalVariableNode };
  if (!nt_name_is(nt, call, SYM_EACH) || ct_table_each_changed(nt, par, nt->count, "Array", "each")) return 0;
  int r = nt_ref(nt, call, "receiver");
  if (r < 0 || nt_kind(nt, r) != NK_LocalVariableReadNode) return dmu_makes_array(nt, par, r);
  const char *v = nt_str(nt, r, "name");
  int frame = dmu_local_frame(nt, par, r), made = 0;
  if (!v) return 0;
  for (size_t q = 0; q < sizeof W / sizeof *W; q++)
    NT_FOREACH_KIND(nt, W[q], w) {
      const char *n = nt_str(nt, w, "name");
      if (n && sp_streq(n, v) && dmu_local_frame(nt, par, w) == frame) return 0;
    }
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, w) {
    const char *n = nt_str(nt, w, "name");
    if (!n || !sp_streq(n, v) || dmu_local_frame(nt, par, w) != frame) continue;
    if (!dmu_makes_array(nt, par, nt_ref(nt, w, "value"))) return 0;
    made = 1;
  }
  return made;
}
/* the locals dmu_answer_kept_at may still follow: a chain of copies fans out (`b = a; c = b`), and past the bound
   the answer counts as kept */
static int dmu_local_budget;
/* May local v of frame hand on the object it holds? */
static int dmu_local_kept(const NodeTable *nt, const int *par, int frame, const char *v, int depth) {
  if (--dmu_local_budget < 0) return 1;
  /* (`v <<= x` and its kin call v's own method; a bare super hands every parameter on) */
  static const NodeKind W[] = { NK_LocalVariableOperatorWriteNode, NK_LocalVariableOrWriteNode, NK_LocalVariableAndWriteNode };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, W[q], w)
      if (sp_streq(nt_str(nt, w, "name"), v) && dmu_local_frame(nt, par, w) == frame) return 1;
  NT_FOREACH_KIND(nt, NK_ForwardingSuperNode, z) if (dmu_local_frame(nt, par, z) == frame) return 1;
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r)
    if (sp_streq(nt_str(nt, r, "name"), v) && dmu_local_frame(nt, par, r) == frame && dmu_answer_kept(nt, par, r, depth + 1))
      return 1;
  return 0;
}
/* May argument id of call hand its object on? Not where the call is one of a class's (`Struct.create(id)`) whose
   every def of the name, in the program, takes it as a required parameter that is not kept (none: the call raises). */
static int dmu_arg_kept(const NodeTable *nt, const int *par, int call, int id, int depth) {
  const char *m = nt_str(nt, call, "name");
  int r = nt_ref(nt, call, "receiver"), an = 0, at = -1;
  const char *cn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
  if (!m || !cn || !core_class_ancestors(cn) || core_method_name_any(m) || builtin_cmethod_name_any(m)) return 1;
  static const NodeKind W[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
    NK_ConstantOperatorWriteNode, NK_ConstantTargetNode };
  for (int q = 0; q < 5; q++) NT_FOREACH_KIND(nt, W[q], w) if (sp_streq(nt_str(nt, w, "name"), cn)) return 1;
  const int *av = nt_call_args(nt, call, &an);
  for (int i = 0; i < an && at < 0; i++) {
    if (nt_kind(nt, av[i]) == NK_SplatNode) return 1;
    if (av[i] == id) at = i;
  }
  if (at < 0 || dmu_def_reaches(nt, par, "method_missing", 1) || dmu_error_read(nt, par)) return 1;
  /* (the name given a method by a word: an alias, a define_method, a delegator) */
  NT_FOREACH_KIND(nt, NK_SymbolNode, w) if (sp_streq(nt_str(nt, w, "value"), m)) return 1;
  NT_FOREACH_KIND(nt, NK_StringNode, w) if (sp_streq(nt_str(nt, w, "content"), m)) return 1;
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (!sp_streq(nt_str(nt, d, "name"), m)) continue;
    int ps = nt_ref(nt, d, "parameters"), rn = 0;
    const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
    const char *v = at < rn && nt_kind(nt, rq[at]) == NK_RequiredParameterNode ? nt_str(nt, rq[at], "name") : NULL;
    if (!v || dmu_local_kept(nt, par, d, v, depth)) return 1;
  }
  return 0;
}
/* May the value of expression id, which may be the object a constant holds, be changed or handed on to code that
   changes it? Not where it is thrown away, tested, or asked what a class is asked (dmu_asks_only), itself or by
   every read of the local it is kept in. */
static int dmu_answer_kept(const NodeTable *nt, const int *par, int id, int depth) {
  for (int p; depth < 8; id = p) {
    p = par[id];
    if (p < 0) return 1;
    switch (nt_kind(nt, p)) {
    case NK_StatementsNode: {
      int n = 0; const int *b = nt_arr(nt, p, "body", &n);
      if (n > 0 && b[n - 1] != id) return 0;
      break;
    }
    case NK_ProgramNode: return 0;
    case NK_BlockNode:
      /* (the block's value, which its call's `each` throws away) */
      return par[p] < 0 || nt_kind(nt, par[p]) != NK_CallNode || nt_ref(nt, par[p], "block") != p ||
             !dmu_each_drops_block_value(nt, par, par[p]);
    case NK_BeginNode: case NK_ParenthesesNode: case NK_ElseNode: case NK_RescueNode: case NK_OrNode: break;
    case NK_AndNode: if (nt_ref(nt, p, "left") == id) return 0; break;
    case NK_IfNode: case NK_UnlessNode: if (nt_ref(nt, p, "predicate") == id) return 0; break;
    case NK_LocalVariableWriteNode: {
      const char *v = nt_str(nt, p, "name");
      if (!v || dmu_local_kept(nt, par, dmu_local_frame(nt, par, p), v, depth)) return 1;
      break;
    }
    case NK_CallNode: return nt_ref(nt, p, "receiver") != id || !dmu_asks_only(nt, par, nt_str(nt, p, "name"));
    case NK_ArgumentsNode:
      return par[p] < 0 || nt_kind(nt, par[p]) != NK_CallNode || dmu_arg_kept(nt, par, par[p], id, depth);
    default: return 1;
    }
  }
  return 1;
}
static int dmu_answer_kept_at(const NodeTable *nt, const int *par, int id) {
  int outer = dmu_local_budget;
  dmu_local_budget = 64;
  int r = dmu_answer_kept(nt, par, id, 0);
  dmu_local_budget = outer;
  return r;
}
/* See analyze_internal.h. */
int sce_const_get_defined(const NodeTable *nt) {
  if (attr_name_defined(nt, "const_get")) return 1;
  /* (any other call the name is spelled to may define it, a delegator or `send(:define_method, :const_get)`; not
     the send that calls it, nor a question) */
  NT_FOREACH_KIND(nt, NK_CallNode, d) {
    const char *cn = nt_str(nt, d, "name");
    if (!cn || sp_streq(cn, "respond_to?")) continue;
    int an = 0; const int *av = nt_call_args(nt, d, &an);
    for (int i = is_send_family(cn) ? 1 : 0; i < an; i++) {
      const char *w = an_literal_name(nt, av[i]);
      if (w && sp_streq(w, "const_get")) return 1;
    }
  }
  return 0;
}
int sce_const_get_kept(const NodeTable *nt, const int *par, int id) {
  return sce_const_get_defined(nt) || dmu_answer_kept_at(nt, par, id);
}
/* Does the program reach constant cn by reflection, to write it or to change the Array or Hash it holds? A
   const_get writes nothing: one of any name matters where its answer may be changed (dmu_answer_kept), and none
   does where the table is frozen, of leaf literals. */
static int dmu_const_reflected(const NodeTable *nt, const char *cn, const int *par, int blk, const char *own, int frozen) {
  size_t cl = strlen(cn);
  int nr = 0;
  const int *rc = dmu_reflect_calls(nt, &nr);
  for (int i = 0; i < nr; i++) {
    int id = rc[i];
    const char *nm = nt_str(nt, id, "name");
    int an = 0; const int *av = nm ? nt_call_args(nt, id, &an) : NULL;
    /* (`send(:const_set, :T, ..)` and its kin: the name sent, the rest its arguments) */
    if (nm && an >= 1 && (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send"))) {
      const char *sm = an_literal_name(nt, av[0]);
      if (sm && str_in(sm, DMU_REFLECT)) { nm = sm; av++; an--; }
      /* (a name sent the source does not tell, `send(op, :T, ..)`: one of
         these where its first argument names the constant) */
      else if (!sm && an >= 2) { nm = "const_set"; av++; an--; if (!an_literal_name(nt, av[0])) continue; }
    }
    if (!nm || !str_in(nm, DMU_REFLECT)) continue;
    if (an < 1) continue;
    /* (one the program defines, on any class, may do more: `def self.const_get(n) = super.clear`, a
       define_singleton_method) */
    if (sp_streq(nm, "const_get") && (frozen || (!attr_name_defined(nt, "const_get") && !dmu_def_reaches(nt, par, "const_get", 1) &&
                                              !dmu_answer_kept_at(nt, par, id))))
      continue;
    NodeKind k = nt_kind(nt, av[0]);
    const char *an0 = k == NK_SymbolNode ? nt_str(nt, av[0], "value") : k == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!an0 && own && (sp_streq(nm, "const_set") || sp_streq(nm, "remove_const")) && nt_ref(nt, id, "receiver") < 0 &&
        dmu_self_elsewhere(nt, par, id, sp_streq(nm, "const_set") ? blk : -2, own)) continue;
    if (!an0) return 1;
    size_t al = strlen(an0);
    if (sp_streq(an0, cn) || (al > cl + 2 && sp_streq(an0 + al - cl, cn) && an0[al - cl - 1] == ':' && an0[al - cl - 2] == ':')) return 1;
  }
  return 0;
}
/* Is the read id of an unfrozen table anything but the receiver of a reader (rn, NULL for none) the program leaves the
   builtin's (a reopened Array's `map` that clears its receiver changes the table)? */
static int dmu_bad_reader(const NodeTable *nt, DmuConsts *x, const char *rn) {
  if (!dmu_reader_name(rn)) return 1;
  int v = sp_strint_get(&x->reader, rn, 0);
  if (!v) {
    v = core_method_redefined(nt, "Array", rn) || core_method_redefined(nt, "Hash", rn) ? 2 : 1;
    sp_strint_put_copy(&x->reader, rn, v, 64);
  }
  return v == 2;
}
static int dmu_bad_read(const NodeTable *nt, DmuConsts *x, const int *recv_of, int id) {
  return dmu_bad_reader(nt, x, recv_of[id] >= 0 ? nt_str(nt, recv_of[id], "name") : NULL);
}
/* What the filed ref id of constant cn adds to the name's counts, `by` 1 or -1 (-1 takes it out of an ask) */
static void dmu_name_add(const NodeTable *nt, DmuConsts *x, const int *recv_of, int at, const char *cn, int id, int by) {
  DmuName *a = &x->name[at];
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ConstantReadNode) { if (dmu_bad_read(nt, x, recv_of, id)) a->bad += by; return; }
  if (k != NK_ConstantWriteNode) { a->other += by; return; }
  if (!x->frame_of) dmu_frames_build(nt, x);
  int b = id < x->n ? x->stmt_of[id] : -1;
  const char *on = b >= 0 ? dmu_owner_name(nt, x->frame_of[b]) : NULL;
  if (!on || dmu_owner_taken(nt, x, on)) { a->loose += by; return; }
  a->excused += by;
  char key[512];
  snprintf(key, sizeof key, "%s\x01%s", cn, on);
  sp_strint_put_copy(&x->owned, key, sp_strint_get(&x->owned, key, 0) + by, 64);
}
/* 1 where the name's counts leave nothing against an ask (w and skip aside); else the refs are gone through */
static int dmu_name_clear(const NodeTable *nt, DmuConsts *x, const int *recv_of, int body, const char *cn, int w, int skip, int frozen) {
  unsigned h = sp_strhash(cn);
  int at = sp_strint_get(&x->names, cn, 0) - 1;
  if (at < 0) {
    if (x->nnames == x->cnames) { x->cnames = x->cnames ? 2 * x->cnames : 16; x->name = sp_xrealloc(x->name, sizeof *x->name * (size_t)x->cnames); }
    at = x->nnames++;
    memset(&x->name[at], 0, sizeof x->name[at]);
    sp_strint_put_copy(&x->names, cn, at + 1, 64);
    for (int id = x->head[h & (unsigned)(x->nb - 1)]; id >= 0; id = x->next[id]) {
      const char *nm = x->hv[id] == h ? dmu_const_ref_name(nt, id) : NULL;
      if (nm && sp_streq(nm, cn)) dmu_name_add(nt, x, recv_of, at, cn, id, 1);
    }
  }
  int out[2] = { w, skip == w ? -1 : skip };
  for (int i = 0; i < 2; i++) {
    const char *nm = out[i] >= 0 ? dmu_const_ref_name(nt, out[i]) : NULL;
    if (nm && sp_streq(nm, cn)) dmu_name_add(nt, x, recv_of, at, cn, out[i], -1);
  }
  if (!x->frame_of) dmu_frames_build(nt, x);
  const char *own = dmu_body_owner(nt, x, body);
  int mine = x->name[at].excused;
  if (own && !dmu_owner_taken(nt, x, own)) {
    char key[512];
    snprintf(key, sizeof key, "%s\x01%s", cn, own);
    mine = sp_strint_get(&x->owned, key, 0);
  }
  int clear = !x->name[at].other && !x->name[at].loose && !mine && (frozen || !x->name[at].bad);
  for (int i = 0; i < 2; i++) {
    const char *nm = out[i] >= 0 ? dmu_const_ref_name(nt, out[i]) : NULL;
    if (nm && sp_streq(nm, cn)) dmu_name_add(nt, x, recv_of, at, cn, out[i], 1);
  }
  return clear;
}
static int dmu_const_settled(const NodeTable *nt, DmuConsts *x, const int *recv_of, int n0, int body, const char *cn, int w,
                             int skip, int frozen, const int *par, int blk, const char *own) {
  if (!x->head) dmu_consts_build(nt, n0, x);
  if (dmu_const_reflected(nt, cn, par, blk, own, frozen)) return 0;
  if (dmu_name_clear(nt, x, recv_of, body, cn, w, skip, frozen)) return 1;
  unsigned h = sp_strhash(cn);
  for (int id = x->head[h & (unsigned)(x->nb - 1)]; id >= 0; id = x->next[id]) {
    if (x->hv[id] != h) continue;
    NodeKind k = nt_kind(nt, id);
    const char *nm = dmu_const_ref_name(nt, id);
    if (!nm || !sp_streq(nm, cn) || id == w || id == skip) continue;
    /* another class's or module's own constant of the name, written as a
       statement of its body: not this one */
    if (k == NK_ConstantWriteNode && dmu_other_body_stmt(nt, x, id, body)) continue;
    if (k != NK_ConstantReadNode) return 0;
    if (frozen) continue;
    /* a read of the unfrozen table only as the receiver of a reader */
    if (dmu_bad_read(nt, x, recv_of, id)) return 0;
  }
  return 1;
}
/* The call that node id is the receiver of, or -1 */
static int dmu_receiver_call(const NodeTable *nt, const int *par, int id) {
  int p = par[id];
  return p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == id ? p : -1;
}
static int dmu_dropped(Compiler *c, int n, int depth);
/* May read id of an unfrozen table hand the table itself to code that puts another value in an entry
   (`T.each_pair { }[:a] = v`)? One that is no reader's receiver does, and an iteration whose answer, the table, is kept;
   without a block that is an Enumerator, whose own readers make a new value. */
static int dmu_read_hands_on(Compiler *c, DmuConsts *x, const int *par, int id) {
  const NodeTable *nt = c->nt;
  static const char *const SELF[] = { "each", "each_pair", "each_key", "each_value", "each_with_index", NULL };
  int call = dmu_receiver_call(nt, par, id);
  const char *nm = call >= 0 ? nt_str(nt, call, "name") : NULL;
  if (par[id] < 0 || (call >= 0 && par[call] < 0)) return 0;   /* (left over from a loop unrolled ahead) */
  if (dmu_bad_reader(nt, x, nm)) return 1;
  if (!str_in(nm, SELF)) return 0;
  int up = nt_ref(nt, call, "block") < 0 ? dmu_receiver_call(nt, par, call) : -1;
  const char *un = up >= 0 ? nt_str(nt, up, "name") : NULL;
  if (dmu_reader_name(un) && !str_in(un, SELF)) return 0;
  return !dmu_dropped(c, call, 0) && dmu_answer_kept_at(nt, par, call);
}
/* ...any read of the constant cn but skip, by its name or by a path (`C::T`) */
static int dmu_table_handed_on(Compiler *c, DmuConsts *x, const char *cn, int skip) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  static const NodeKind K[] = { NK_ConstantReadNode, NK_ConstantPathNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, K[q], id) {
      const char *nm = nt_str(nt, id, "name");
      if (id != skip && nm && sp_streq(nm, cn) && dmu_read_hands_on(c, x, par, id)) return 1;
    }
  return 0;
}
/* Does the program store into the Array or Hash that node n answers: as the receiver of a call that is no reader
   (`T.each { }[:b] = 2`) or of an indexed write, through a local n is written to, or through another iteration, which
   answers it again? (A use that hands it on, as an argument or as a method's value, is not followed.) */
static int dmu_answer_stored(Compiler *c, DmuConsts *x, const int *par, int n, int depth) {
  const NodeTable *nt = c->nt;
  static const char *const SELF[] = { "each", "each_pair", "each_key", "each_value", "each_with_index", "each_entry", "reverse_each", "freeze", "itself", NULL };
  int p = par[n];
  while (p >= 0 && (nt_kind(nt, p) == NK_ParenthesesNode || nt_kind(nt, p) == NK_StatementsNode)) {
    int bn = 0;
    const int *b = nt_arr(nt, p, "body", &bn);
    if (nt_kind(nt, p) == NK_StatementsNode && (bn < 1 || b[bn - 1] != n)) return 0;
    n = p;
    p = par[p];
  }
  if (p < 0 || depth > 4) return 0;
  NodeKind k = nt_kind(nt, p);
  if (nt_kind_traits(k) & NTK_INDEX_W) return nt_ref(nt, p, "receiver") == n;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, p, "name");
    if (nt_ref(nt, p, "receiver") != n) return 0;
    if (str_in(nm, SELF)) return dmu_answer_stored(c, x, par, p, depth + 1);
    return dmu_bad_reader(nt, x, nm);
  }
  if (k != NK_LocalVariableWriteNode || nt_ref(nt, p, "value") != n) return 0;
  const char *ln = nt_str(nt, p, "name");
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, r)
    if (ln && nt_str_is(nt, r, "name", ln) && par[r] >= 0 && dmu_answer_stored(c, x, par, r, depth + 1)) return 1;
  return 0;
}
/* ...what an iteration of the constant cn, but for the read skip, answers */
static int dmu_table_answer_stored(Compiler *c, DmuConsts *x, const char *cn, int skip) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  static const char *const ITER[] = { "each", "each_pair", "each_key", "each_value", "each_with_index", "each_entry", "reverse_each", NULL };
  NT_FOREACH_KIND(nt, NK_ConstantReadNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int call = id != skip && nm && sp_streq(nm, cn) && par[id] >= 0 ? dmu_receiver_call(nt, par, id) : -1;
    if (call >= 0 && par[call] >= 0 && nt_ref(nt, call, "block") >= 0 && str_in(nt_str(nt, call, "name"), ITER) &&
        dmu_answer_stored(c, x, par, call, 0)) return 1;
  }
  return 0;
}
static int dmu_is_name(const char *nm, const char *const *names, int nn) {
  for (int i = 0; nm && i < nn; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Does node write a local of the loop's block itself (Prism's depth: the
   scopes out from the write's own, nest the blocks between)? Each run of the
   block has its own, nil until written and captured apart by a block inside;
   the unrolled copies would share one local of the class body. */
static int dmu_own_local_write(const NodeTable *nt, int node, int nest) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 0;
  if (nt_is_lvar_write_kind(k) && nt_int(nt, node, "depth", 0) == nest) return 1;
  int d = nest + (nt_is_block_kind(k));
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dmu_own_local_write(nt, _ch, d)) return 1; }
  return 0;
}
/* Does node hold a `next`, `break`, `redo` or `retry` of the loop's own
   block (depth 0: none inside a block or a method of the body), or a write
   of one of the names? A method's body is its own scope. */
static int dmu_blocked(const NodeTable *nt, int node, const char *const *names, int nn, int depth) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 0;
  if (depth == 0 && (k == NK_NextNode || k == NK_BreakNode || k == NK_RedoNode || k == NK_RetryNode)) return 1;
  /* (a while or until inside: its own break and next are taken as the
     block's, which only declines the loop) */
  if ((nt_is_lvar_write_kind(k)) && dmu_is_name(nt_str(nt, node, "name"), names, nn)) return 1;
  int d = depth + (nt_is_block_kind(k));
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dmu_blocked(nt, _ch, names, nn, d)) return 1; }
  return 0;
}
/* How many define_methods node calls (outside a method of the body), each
   a name and a block literal, the form a literal name makes a method of,
   and const_sets of a name and a value, the form a literal name sets a
   constant through; -1 where a define_method is another (a Proc or a Method
   as the body, `&blk`), which unrolled would only be refused once per entry.
   `want`: which of the two are counted (DMU_*) */
enum { DMU_DEFINES = 1, DMU_CONST_SETS = 2, DMU_MACROS = 4 };
/* (DMU_MACROS) the names the program defines as a class's or a module's own
   method, or as a module's method a class may extend: a class body's call
   of one with no receiver or on self is a macro the walk may run
   (ct_macro_form), which a copy per entry hands literal arguments, as it
   does an attr_* call (whose names a copy writes as literals) */
static const ANameHash *dmu_macro_names;
static int dmu_defines(const NodeTable *nt, int node, int want) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 0;
  int n = 0;
  if (k == NK_CallNode && (want & DMU_MACROS) && dmu_macro_names) {
    const char *mn = nt_str(nt, node, "name");
    int mr = nt_ref(nt, node, "receiver");
    if (mn && (mr < 0 || nt_kind(nt, mr) == NK_SelfNode) && (anh_has(dmu_macro_names, mn) || attr_family(mn))) n = 1;
  }
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    if (nm && sp_streq(nm, "define_method")) {
      int args = nt_ref(nt, node, "arguments"), an = 0, blk = nt_ref(nt, node, "block");
      if (args >= 0) (void)nt_arr(nt, args, "arguments", &an);
      if (an != 1 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
      if (want & DMU_DEFINES) n = 1;
    }
    else if (nm && sp_streq(nm, "alias_method") && (want & DMU_DEFINES)) {
      /* (the frame's own: `alias_method("convert_#{i}".to_sym, :convert_em)`) */
      int args = nt_ref(nt, node, "arguments"), an = 0, recv = nt_ref(nt, node, "receiver");
      if (args >= 0) (void)nt_arr(nt, args, "arguments", &an);
      if ((recv < 0 || nt_kind(nt, recv) == NK_SelfNode) && an == 2 && nt_ref(nt, node, "block") < 0) n = 1;
    }
    else if (nm && sp_streq(nm, "const_set") && (want & DMU_CONST_SETS)) {
      int args = nt_ref(nt, node, "arguments"), an = 0, recv = nt_ref(nt, node, "receiver");
      if (args >= 0) (void)nt_arr(nt, args, "arguments", &an);
      /* the frame's own (receiverless, or on self): one on another receiver
         writes that receiver's constant, which the questions asked of the
         loop's own path (ct_loop_consts_given_elsewhere) do not cover */
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return -1;
      if (an == 2 && nt_ref(nt, node, "block") < 0) n = 1;
    }
  }
  for (int j = 0; j < nt_num_refs(nt, node); j++) {
    int d = dmu_defines(nt, nt_ref_at(nt, node, j), want);
    if (d < 0) return -1;
    n += d;
  }
  for (int j = 0; j < nt_num_arrs(nt, node); j++) {
    int an = 0; const int *ids = nt_arr_at(nt, node, j, &an);
    for (int m = 0; m < an; m++) {
      int d = dmu_defines(nt, ids[m], want);
      if (d < 0) return -1;
      n += d;
    }
  }
  return n;
}
/* Is the block body under node closed over the loop's variables names: no
   local written, none read but them? (a def inside keeps its own locals) */
static int dmu_closed(const NodeTable *nt, int node, const char *const *names, int nn) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 1;
  if (k == NK_LocalVariableWriteNode || k == NK_LocalVariableOperatorWriteNode || k == NK_LocalVariableOrWriteNode ||
      k == NK_LocalVariableAndWriteNode || k == NK_LocalVariableTargetNode) return 0;
  if (k == NK_LocalVariableReadNode && !dmu_is_name(nt_str(nt, node, "name"), names, nn)) return 0;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (!dmu_closed(nt, _ch, names, nn)) return 0; }
  return 1;
}
/* `defined?(v)` (or `defined?((v))`) of a loop variable live here: a copy
   binds it, so CRuby's answer is "local-variable", not the literal's
   "expression" */
static int dmu_defined_live(const NodeTable *nt, int ch, const char *const *names, int nn, const int *lv) {
  if (ch < 0 || nt_kind(nt, ch) != NK_DefinedNode) return 0;
  int v = nt_paren_single((NodeTable *)nt, nt_ref(nt, ch, "value"));
  const char *rn = v >= 0 && nt_kind(nt, v) == NK_LocalVariableReadNode ? nt_str(nt, v, "name") : NULL;
  for (int i = 0; rn && i < nn; i++) if (lv[i] && sp_streq(rn, names[i])) return 1;
  return 0;
}
static int dmu_local_var_str(NodeTable *nt) {
  int s = nt_new_node(nt, "StringNode");
  nt_node_set_str(nt, s, "content", "local-variable");
  nt_node_set_int(nt, s, "fzl", 1);
  return s;
}
/* Put a copy of lits[i] where node's subtree reads names[i] (live[i]: the
   name is not shadowed here) */
static void dmu_subst(NodeTable *nt, int node, const char *const *names, const int *lits, int nn,
                      const int *live) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return;
  int own[DMU_MAXV];
  const int *lv = live;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_block_kind(k)) {
    int pr = nt_ref(nt, node, "parameters");
    for (int i = 0; i < nn; i++) own[i] = live[i] && !nt_subtree_has_name(nt, pr, names[i]);
    lv = own;
  }
  int nr = nt_num_refs(nt, node);
  for (int j = 0; j < nr; j++) {
    int ch = nt_ref_at(nt, node, j);
    if (ch < 0) continue;
    if (dmu_defined_live(nt, ch, names, nn, lv)) { nt_replace_child(nt, node, ch, dmu_local_var_str(nt)); continue; }
    if (nt_kind(nt, ch) == NK_LocalVariableReadNode) {
      const char *nm = nt_str(nt, ch, "name");
      for (int i = 0; nm && i < nn; i++)
        if (lv[i] && sp_streq(nm, names[i])) { nt_replace_child(nt, node, ch, nt_clone_subtree(nt, lits[i])); break; }
      continue;
    }
    dmu_subst(nt, ch, names, lits, nn, lv);
  }
  int na = nt_num_arrs(nt, node);
  for (int j = 0; j < na; j++) {
    int an = 0; const int *ids0 = nt_arr_at(nt, node, j, &an);
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an > 0 ? an : 1));
    if (an > 0) memcpy(ids, ids0, sizeof(int) * (size_t)an);
    for (int m = 0; m < an; m++) {
      int ch = ids[m];
      if (ch < 0) continue;
      if (dmu_defined_live(nt, ch, names, nn, lv)) { nt_replace_child(nt, node, ch, dmu_local_var_str(nt)); continue; }
      if (nt_kind(nt, ch) == NK_LocalVariableReadNode) {
        const char *nm = nt_str(nt, ch, "name");
        for (int i = 0; nm && i < nn; i++)
          if (lv[i] && sp_streq(nm, names[i])) { nt_replace_child(nt, node, ch, nt_clone_subtree(nt, lits[i])); break; }
        continue;
      }
      dmu_subst(nt, ch, names, lits, nn, lv);
    }
    free(ids);
  }
}
/* In an unrolled copy, a keyword splat of what is now a Hash literal of
   Symbol keys (`**opts` of a tuple's `{default: nil}`) written as the
   keywords themselves (`default: nil`), as the call reads them: the form a
   class-body macro's call is followed in (ct_macro_form) */
static void dmu_inline_kwsplats(NodeTable *nt, int node) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return;
  if (nt_kind(nt, node) == NK_KeywordHashNode) {
    int en = 0; const int *el = nt_arr(nt, node, "elements", &en);
    int any = 0;
    for (int i = 0; i < en; i++) {
      int hv = nt_kind(nt, el[i]) == NK_AssocSplatNode ? nt_ref(nt, el[i], "value") : -1;
      if (hv < 0 || nt_kind(nt, hv) != NK_HashNode) continue;
      int hn = 0; const int *he = nt_arr(nt, hv, "elements", &hn);
      int ok = 1;
      for (int m = 0; m < hn && ok; m++) {
        int kk = nt_kind(nt, he[m]) == NK_AssocNode ? nt_ref(nt, he[m], "key") : -1;
        ok = kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode;
      }
      if (ok) any = 1;
    }
    if (any) {
      int *out = NULL, no = 0;
      for (int i = 0; i < en; i++) {
        int hv = nt_kind(nt, el[i]) == NK_AssocSplatNode ? nt_ref(nt, el[i], "value") : -1;
        int hn = 0; const int *he = hv >= 0 && nt_kind(nt, hv) == NK_HashNode ? nt_arr(nt, hv, "elements", &hn) : NULL;
        int ok = hv >= 0 && nt_kind(nt, hv) == NK_HashNode;   /* (an empty Hash's splat: no pairs) */
        for (int m = 0; ok && m < hn; m++) {
          int kk = nt_kind(nt, he[m]) == NK_AssocNode ? nt_ref(nt, he[m], "key") : -1;
          ok = kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode;
        }
        if (ok) for (int m = 0; m < hn; m++) xc_push(&out, &no, he[m]);
        else xc_push(&out, &no, el[i]);
      }
      /* a key the pairs repeat keeps its first place and takes its last
         value, as the call's keywords would have it (a keyword rest lists
         the keys in that order): where both values are literals, which run
         nothing, the later pair takes the earlier one's place. One that
         runs code stays where it is, and the macro form declines the call
         as before */
      for (int i = 0; i < no; i++) {
        int ki = nt_kind(nt, out[i]) == NK_AssocNode ? nt_ref(nt, out[i], "key") : -1;
        const char *kn = ki >= 0 && nt_kind(nt, ki) == NK_SymbolNode ? nt_str(nt, ki, "value") : NULL;
        int vi = ki >= 0 ? nt_ref(nt, out[i], "value") : -1;
        if (!kn || vi < 0 || !dmu_leaf_literal(nt, vi)) continue;
        for (int j = i + 1; j < no; j++) {
          /* (a splat or a computed key between may give the key itself:
             the later pair must stay after it) */
          int kj = nt_kind(nt, out[j]) == NK_AssocNode ? nt_ref(nt, out[j], "key") : -1;
          if (kj < 0 || nt_kind(nt, kj) != NK_SymbolNode) break;
          if (!sp_streq(nt_str(nt, kj, "value"), kn)) continue;
          int vj = nt_ref(nt, out[j], "value");
          if (vj < 0 || !dmu_leaf_literal(nt, vj)) break;
          out[i] = out[j];
          memmove(&out[j], &out[j + 1], sizeof(int) * (size_t)(no - j - 1));
          no--; j--;
        }
      }
      nt_node_set_arr(nt, node, "elements", out, no);
      free(out);
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) dmu_inline_kwsplats(nt, _ch); }
}
/* (kept for one run of dmu_unroll_loops: each loop with an own local asks, and a walk per loop grew as the
   loops times the program. The one name a run can add is a copy's folded one, dmu_fold_names) */
static int dmu_runs_code = -1;
static int dmu_hook_name(const char *n) { return n && (sp_streq(n, "method_added") || sp_streq(n, "singleton_method_added")); }
/* A define_method or const_set in an unrolled copy whose name is now a
   literal written in pieces (`"on_#{:red}"`, `"#{"Load"}Error"`): the name as
   one Symbol, as a literal name is */
static void dmu_fold_names(Compiler *c, int node) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return;
  const char *fn = nt_kind(nt, node) == NK_CallNode ? nt_str(nt, node, "name") : NULL;
  if (fn && ((sp_streq(fn, "define_method") && nt_ref(nt, node, "receiver") < 0) || sp_streq(fn, "const_set"))) {
    int args = nt_ref(nt, node, "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    NodeKind k = an >= 1 ? nt_kind(nt, av[0]) : NK_NONE;
    if (k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode) {
      char *nm = dm_eval_name(c, av[0], NULL, -1);
      if (nm) {
        int sym = nt_new_node(nt, "SymbolNode");
        if (sym >= 0) {
          nt_node_set_str(nt, sym, "value", nm);
          nt_node_set_int(nt, sym, "node_line", nt_int(nt, av[0], "node_line", 0));
          nt_node_set_int(nt, sym, "node_file", nt_int(nt, av[0], "node_file", 0));
          nt_replace_child(nt, args, av[0], sym);
          if (dmu_hook_name(nm)) dmu_runs_code = 1;
          comp_grow_node_arrays(c);
        }
        free(nm);
      }
    }
  }
  /* an alias_method's two names, each a literal written in pieces, or such a
     String turned to a Symbol (`"convert_#{"b"}".to_sym`): one Symbol each */
  if (fn && sp_streq(fn, "alias_method") &&
      (nt_ref(nt, node, "receiver") < 0 || nt_kind(nt, nt_ref(nt, node, "receiver")) == NK_SelfNode)) {
    int args = nt_ref(nt, node, "arguments"), an = 0;
    const int *av0 = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    int av[2] = { an >= 1 ? av0[0] : -1, an >= 2 ? av0[1] : -1 };
    for (int i = 0; an == 2 && i < 2; i++) {
      int v = av[i];
      NodeKind k = nt_kind(nt, v);
      if (k == NK_CallNode) {
        const char *cn = nt_str(nt, v, "name");
        int r = nt_ref(nt, v, "receiver"), ca = nt_ref(nt, v, "arguments"), cb = nt_ref(nt, v, "block");
        if (!cn || !(sp_streq(cn, "to_sym") || sp_streq(cn, "intern")) || r < 0 || ca >= 0 || cb >= 0) continue;
        NodeKind rk = nt_kind(nt, r);
        if (rk != NK_StringNode && rk != NK_InterpolatedStringNode) continue;
        /* (a program's own String#to_sym or #intern answers what it does) */
        if (core_method_redefined(nt, "String", cn)) continue;
        v = r;
      }
      else if (k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) continue;
      char *nm = dm_eval_name(c, v, NULL, -1);
      if (!nm) continue;
      int sym = nt_new_node(nt, "SymbolNode");
      if (sym >= 0) {
        nt_node_set_str(nt, sym, "value", nm);
        nt_node_set_int(nt, sym, "node_line", nt_int(nt, av[i], "node_line", 0));
        nt_node_set_int(nt, sym, "node_file", nt_int(nt, av[i], "node_file", 0));
        nt_replace_child(nt, args, av[i], sym);
        if (dmu_hook_name(nm)) dmu_runs_code = 1;
        comp_grow_node_arrays(c);
      }
      free(nm);
    }
  }
  for (int j = 0; j < nt_num_refs(nt, node); j++) dmu_fold_names(c, nt_ref_at(nt, node, j));
  for (int j = 0; j < nt_num_arrs(nt, node); j++) {
    int an = 0; const int *ids0 = nt_arr_at(nt, node, j, &an);
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an > 0 ? an : 1));
    if (an > 0) memcpy(ids, ids0, sizeof(int) * (size_t)an);
    for (int m = 0; m < an; m++) dmu_fold_names(c, ids[m]);
    free(ids);
  }
}
/* Mark in nameof[i] each of the block's variables names[i] read in the
   name of a const_set under node (`const_set(n, ..)`, `"#{n}Error"`): the
   variables whose entry a copy's name is */
static void dmu_name_vars(const NodeTable *nt, int node, const char *const *names, int nn, int *nameof, int in_name) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return;
  NodeKind k = nt_kind(nt, node);
  if (in_name && k == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, node, "name");
    for (int i = 0; vn && i < nn; i++) if (sp_streq(vn, names[i])) nameof[i] = 1;
    return;
  }
  if (k == NK_CallNode && nt_name_is(nt, node, SYM_CONST_SET)) {
    int args = nt_ref(nt, node, "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an == 2) dmu_name_vars(nt, av[0], names, nn, nameof, 1);
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) dmu_name_vars(nt, _ch, names, nn, nameof, in_name); }
}
/* Is a variable marked in nameof the receiver of a call under node (`n <<
   "x"` ahead of `const_set(n, ..)`: CRuby changes the entry, and the name
   with it, where a copy would change a literal of its own)? */
static int dmu_name_var_receiver(const NodeTable *nt, int node, const char *const *names, const int *nameof, int nn) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return 0;
  if (nt_kind(nt, node) == NK_CallNode) {
    int r = nt_ref(nt, node, "receiver");
    const char *vn = r >= 0 && nt_kind(nt, r) == NK_LocalVariableReadNode ? nt_str(nt, r, "name") : NULL;
    for (int i = 0; vn && i < nn; i++) if (nameof[i] && sp_streq(vn, names[i])) return 1;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dmu_name_var_receiver(nt, _ch, names, nameof, nn)) return 1; }
  return 0;
}
/* The table's entry e, of its elements el[0..en), as the block's literals
   (lits[0]; lits[1] the value, for a Hash): 1, or 0 for a Hash's repeated
   key, which is one entry, where it was first written, with the value
   written last (the later entries of one are not the table's) */
static int dmu_entry_lits(const NodeTable *nt, int hash, const int *el, int en, int e, int *lits) {
  if (hash < 0) {   /* (a tuple, its places one variable each: dmu_tuple_table) */
    int tn = 0; const int *tp = nt_arr(nt, el[e], "elements", &tn);
    for (int p = 0; p < tn && p < DMU_MAXV; p++) lits[p] = tp[p];
    return 1;
  }
  if (!hash) { lits[0] = el[e]; return 1; }
  int last = e;
  for (int f = 0; f < e; f++) if (dmu_lit_same(nt, nt_ref(nt, el[f], "key"), nt_ref(nt, el[e], "key"))) return 0;
  for (int f = e + 1; f < en; f++) if (dmu_lit_same(nt, nt_ref(nt, el[e], "key"), nt_ref(nt, el[f], "key"))) last = f;
  lits[0] = nt_ref(nt, el[e], "key"); lits[1] = nt_ref(nt, el[last], "value");
  return 1;
}
static void dmu_push_name(char ***out, int *no, char *nm) {
  char **v = sp_xrealloc(*out, sizeof **out * (size_t)(*no + 1));
  v[(*no)++] = nm;
  *out = v;
}
/* The names the const_sets under node give once names[i] reads lits[i]
   (live[i]: not shadowed here), pushed on *out: 1, or 0 where one is no
   literal then (`n.gsub(/ /, "")`). A name written in pieces folds as
   dmu_fold_names folds it, on a copy of the name alone, which no root
   reaches. */
static int dmu_const_set_names(Compiler *c, int node, const char *const *names, const int *lits, int nn,
                               const int *live, char ***out, int *no) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return 1;
  int own[DMU_MAXV];
  const int *lv = live;
  NodeKind k = nt_kind(nt, node);
  if (nt_is_block_kind(k)) {
    int pr = nt_ref(nt, node, "parameters");
    for (int i = 0; i < nn; i++) own[i] = live[i] && !nt_subtree_has_name(nt, pr, names[i]);
    lv = own;
  }
  if (k == NK_CallNode && nt_name_is(nt, node, SYM_CONST_SET)) {
    int an; const int *av = nt_call_args(nt, node, &an);
    if (an == 2 && nt_ref(nt, node, "block") < 0) {
      int a0 = av[0];
      NodeKind ak = nt_kind(nt, a0);
      char *nm = NULL;
      if (ak == NK_LocalVariableReadNode) {
        const char *vn = nt_str(nt, a0, "name");
        for (int i = 0; vn && i < nn && !nm; i++)
          if (lv[i] && sp_streq(vn, names[i])) nm = dm_eval_name(c, lits[i], NULL, -1);
      }
      else if (ak == NK_InterpolatedStringNode || ak == NK_InterpolatedSymbolNode) {
        int copy = nt_clone_subtree(nt, a0);
        comp_grow_node_arrays(c);
        dmu_subst(nt, copy, names, lits, nn, lv);
        comp_grow_node_arrays(c);
        nm = dm_eval_name(c, copy, NULL, -1);
      }
      else nm = dm_eval_name(c, a0, NULL, -1);   /* a String or Symbol literal, or none */
      if (!nm) return 0;
      dmu_push_name(out, no, nm);
    }
  }
  for (int j = 0; j < nt_num_refs(nt, node); j++)
    if (!dmu_const_set_names(c, nt_ref_at(nt, node, j), names, lits, nn, lv, out, no)) return 0;
  for (int j = 0; j < nt_num_arrs(nt, node); j++) {
    int an = 0; const int *ids0 = nt_arr_at(nt, node, j, &an);
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an > 0 ? an : 1));
    if (an > 0) memcpy(ids, ids0, sizeof(int) * (size_t)an);
    int ok = 1;
    for (int m = 0; m < an && ok; m++) ok = dmu_const_set_names(c, ids[m], names, lits, nn, lv, out, no);
    free(ids);
    if (!ok) return 0;
  }
  return 1;
}
/* ---- a constant some other body or file gave its value -------------------
   `NAMES.each { |n| define_method(n) { .. } }` and `define_method(NAME) {
   .. }` read a constant the class body itself need not write: one of a
   module around it, of the top level, of a file required ahead, or one a
   path names (`Names::KEY`). dmu_wide_const answers the write whose value
   such a read reads, where the source alone tells it: every write of the
   name in the program is a plain `NAME = value` statement of a class body,
   a module body or a file's top level (none in a method, a block or a
   branch, none through a path, an `||=`, a multiple assignment or a
   const_set, no class or module of the name), the one the read finds as
   CRuby's lookup does is the only one of its owner, and it has run by the
   time the read does: it is a statement ahead of the one that holds the
   read in a body both are in, or of a file whose require (a statement of a
   file's top level, the file's only require) is. A constant only a
   superclass or an included module holds is not followed. */
typedef struct {
  int built;
  int cross;          /* files' top-level statements are numbered */
  int *seq, nseq;     /* a file's top-level statement -> where it runs, -1 unknown */
  int dyn_set;        /* the program sets or removes a constant by a name not written */
  int *sets, nsets;   /* the const_set / remove_const calls of a written name */
} DmuWide;
static void dmu_wide_free(DmuWide *x) { free(x->seq); free(x->sets); memset(x, 0, sizeof *x); }
/* a file's top-level statements, 0 for none */
static const int *dmu_file_stmts(const NodeTable *nt, int f, int *n) {
  *n = 0;
  int r = f >= 0 && f < nt_nroots(nt) ? nt_root(nt, f) : -1;
  int st = r >= 0 && nt_kind(nt, r) == NK_ProgramNode ? nt_ref(nt, r, "statements") : -1;
  return st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", n) : NULL;
}
/* Is ld a require that is a statement of a file's top level? */
static int dmu_plain_load(const NodeTable *nt, const int *par, int ld) {
  const char *m = nt_str(nt, ld, "method"), *how = nt_str(nt, ld, "how");
  if (!m || !how || !(sp_streq(m, "require") || sp_streq(m, "require_relative")) || !sp_streq(how, "file")) return 0;
  int p = par[ld];
  return p >= 0 && nt_kind(nt, p) == NK_StatementsNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_ProgramNode;
}
static void dmu_seq_file(const NodeTable *nt, const int *par, DmuWide *x, const unsigned char *loose, unsigned char *seen, int f, int *ctr) {
  int n = 0; const int *st = dmu_file_stmts(nt, f, &n);
  for (int i = 0; i < n; i++) {
    if (nt_kind(nt, st[i]) == NK_LoadNode && dmu_plain_load(nt, par, st[i])) {
      int t = (int)nt_int(nt, st[i], "target_file", -1);
      if (t > 0 && t < nt_nroots(nt) && !loose[t] && !seen[t]) { seen[t] = 1; dmu_seq_file(nt, par, x, loose, seen, t, ctr); }
    }
    if (st[i] >= 0 && st[i] < x->nseq) x->seq[st[i]] = (*ctr)++;
  }
}
static void dmu_wide_build(Compiler *c, DmuWide *x) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  x->built = 1;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !(sp_streq(nm, "const_set") || sp_streq(nm, "remove_const"))) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    NodeKind k = an >= 1 ? nt_kind(nt, av[0]) : NK_NONE;
    if (k != NK_SymbolNode && k != NK_StringNode) { x->dyn_set = 1; continue; }
    x->sets = sp_xrealloc(x->sets, sizeof(int) * (size_t)(x->nsets + 1));
    x->sets[x->nsets++] = av[0];
  }
  /* where each top-level statement runs: the entry's in order, a required
     file's at its require. A file some other require may run (one in a
     body, a branch or a method, a computed one, a load or an autoload),
     and the files that one requires, are not numbered. */
  int nf = nt_nroots(nt);
  x->nseq = nt->count;
  x->seq = sp_xmalloc(sizeof(int) * (size_t)(x->nseq > 0 ? x->nseq : 1));
  for (int i = 0; i < x->nseq; i++) x->seq[i] = -1;
  unsigned char *loose = sp_xcalloc((size_t)nf + 1, 1), *seen = sp_xcalloc((size_t)nf + 1, 1);
  int open = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) if (require_is_computed(nt, id)) { open = 1; break; }
  int *lfile = NULL, *ltarget = NULL, nl = 0;
  NT_FOREACH_KIND(nt, NK_LoadNode, ld) {
    if (prog_load_open(nt, ld)) open = 1;
    int nc = prog_load_ncand(nt, ld);
    for (int k = 0; k < nc; k++) { int cf = prog_load_cand(nt, ld, k); if (cf > 0 && cf < nf) loose[cf] = 1; }
    int t = (int)nt_int(nt, ld, "target_file", -1);
    if (t <= 0 || t >= nf) continue;
    if (!dmu_plain_load(nt, par, ld)) loose[t] = 1;
    int r = ld;
    while (par[r] >= 0) r = par[r];
    lfile = sp_xrealloc(lfile, sizeof(int) * (size_t)(nl + 1));
    ltarget = sp_xrealloc(ltarget, sizeof(int) * (size_t)(nl + 1));
    lfile[nl] = nt_kind(nt, r) == NK_ProgramNode ? (int)nt_int(nt, r, "load_file", -1) : -1;
    ltarget[nl++] = t;
  }
  for (int again = 1; again; ) {
    again = 0;
    for (int i = 0; i < nl; i++)
      if (!loose[ltarget[i]] && (lfile[i] < 0 || lfile[i] >= nf || loose[lfile[i]])) { loose[ltarget[i]] = 1; again = 1; }
  }
  if (!open) {
    int ctr = 0;
    seen[0] = 1;
    dmu_seq_file(nt, par, x, loose, seen, 0, &ctr);
    x->cross = 1;
  }
  free(lfile); free(ltarget); free(loose); free(seen);
}
/* the full name of class or module definition k ("A::B"): 1, or 0 where a
   singleton class or a path that is not constants alone is around it */
int dmu_class_path(const NodeTable *nt, const int *par, int k, char *buf, size_t cap) {
  buf[0] = '\0';
  for (int a = k; a >= 0; a = par[a]) {
    NodeKind ak = nt_kind(nt, a);
    if (ak == NK_SingletonClassNode) return 0;
    if (!nt_is_class_or_mod_kind(ak)) continue;
    char seg[512];
    int cp = nt_ref(nt, a, "constant_path"), rooted = 0;
    if (!nt_const_path_text(nt, cp, seg, sizeof seg, 0, &rooted)) return 0;
    size_t slen = strlen(seg), blen = strlen(buf), sep = blen ? 2 : 0;
    if (slen + sep + blen + 1 > cap) return 0;
    memmove(buf + slen + sep, buf, blen + 1);
    memcpy(buf, seg, slen);
    if (sep) { buf[slen] = ':'; buf[slen + 1] = ':'; }
    if (rooted) break;
  }
  return 1;
}
/* The class or module definition constant write w is a statement of the
   body of (-1: a file's top level): 1, or 0 where w is no such statement.
   chain_b / chain_s: the bodies around w that run to their end as their
   statement runs, innermost first, and the statement of each that holds w */
enum { DMU_CHAIN = 16 };
static int dmu_write_owner(const NodeTable *nt, const int *par, int w, int *owner, int *chain_b, int *chain_s, int *nchain) {
  int s = w, n = 0;
  *owner = -1;
  for (;;) {
    int b = par[s];
    if (b < 0 || nt_kind(nt, b) != NK_StatementsNode || n >= DMU_CHAIN) return 0;
    chain_b[n] = b; chain_s[n++] = s;
    int k = par[b];
    if (k < 0) return 0;
    if (nt_kind(nt, k) == NK_ProgramNode) break;
    if (!nt_is_class_or_mod_kind(nt_kind(nt, k)) || class_def_body(nt, k) != b) return 0;
    if (n == 1) *owner = k;
    s = k;
  }
  *nchain = n;
  return 1;
}
static int dmu_stmt_index(const NodeTable *nt, int body, int st) {
  int n = 0; const int *b = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) if (b[i] == st) return i;
  return -1;
}
static int dmu_path_suffix(const char *full, const char *p) {
  size_t lf = strlen(full), lp = strlen(p);
  return lf >= lp && sp_streq(full + lf - lp, p) && (lf == lp || (lf >= lp + 2 && full[lf - lp - 1] == ':'));
}
/* The write constant read ref (a ConstantReadNode, or a ConstantPathNode)
   reads, by the rule above; -1 for none */
static int dmu_wide_const(Compiler *c, DmuWide *x, int ref) {
  const NodeTable *nt = c->nt;
  if (ref < 0) return -1;
  NodeKind rk = nt_kind(nt, ref);
  const char *cn = nt_str(nt, ref, "name");
  if (!cn || (rk != NK_ConstantReadNode && rk != NK_ConstantPathNode)) return -1;
  if (!x->built) dmu_wide_build(c, x);
  if (x->dyn_set) return -1;
  for (int i = 0; i < x->nsets; i++) {
    const char *sn = vis_arg_name(nt, x->sets[i]);
    if (!sn || sp_streq(sn, cn)) return -1;
  }
  const int *par = comp_parent_map(c);
  /* no class or module of the name, and every write a plain one */
  static const NodeKind DEFS[] = { NK_ClassNode, NK_ModuleNode };
  for (int d = 0; d < 2; d++)
    NT_FOREACH_KIND(nt, DEFS[d], id) {
      int cp = nt_ref(nt, id, "constant_path");
      const char *ln = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      if (ln && sp_streq(ln, cn)) return -1;
    }
  static const NodeKind OTHER[] = { NK_ConstantOrWriteNode, NK_ConstantOperatorWriteNode, NK_ConstantAndWriteNode, NK_ConstantTargetNode };
  for (int d = 0; d < 4; d++)
    NT_FOREACH_KIND(nt, OTHER[d], id) { const char *nm = nt_str(nt, id, "name"); if (nm && sp_streq(nm, cn)) return -1; }
  static const NodeKind PATHW[] = { NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode, NK_ConstantPathOperatorWriteNode, NK_ConstantPathAndWriteNode };
  for (int d = 0; d < 4; d++)
    NT_FOREACH_KIND(nt, PATHW[d], id) {
      int t = nt_ref(nt, id, "target");
      const char *nm = t >= 0 ? nt_str(nt, t, "name") : NULL;
      if (!nm || sp_streq(nm, cn)) return -1;
    }
  NT_FOREACH_KIND(nt, NK_ConstantPathTargetNode, id) { const char *nm = nt_str(nt, id, "name"); if (!nm || sp_streq(nm, cn)) return -1; }
  int *ws = NULL, nw = 0;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || !sp_streq(nm, cn)) continue;
    ws = sp_xrealloc(ws, sizeof(int) * (size_t)(nw + 1));
    ws[nw++] = id;
  }
  int w = -1, wn = 0, top_n = 0;   /* (wn: w's index among the writes, for a path's) */
  int cb[DMU_CHAIN], cs[DMU_CHAIN], cnn = 0, ok = nw > 0;
  char (*wp)[512] = sp_xmalloc(sizeof *wp * (size_t)(nw > 0 ? nw : 1));
  int *wo = sp_xmalloc(sizeof(int) * (size_t)(nw > 0 ? nw : 1));
  for (int i = 0; i < nw && ok; i++) {
    int tb[DMU_CHAIN], ts[DMU_CHAIN], tn = 0;
    wp[i][0] = '\0';
    if (!dmu_write_owner(nt, par, ws[i], &wo[i], tb, ts, &tn)) ok = 0;
    else if (wo[i] >= 0 && !dmu_class_path(nt, par, wo[i], wp[i], sizeof wp[i])) ok = 0;
    else if (wo[i] < 0) top_n++;
  }
  if (ok && rk == NK_ConstantReadNode) {
    /* the bodies around the read, innermost first, then the top level */
    for (int a = par[ref]; a >= 0 && ok && w < 0; a = par[a]) {
      NodeKind ak = nt_kind(nt, a);
      if (ak == NK_SingletonClassNode) continue;
      if (!nt_is_class_or_mod_kind(ak)) continue;
      char ap[512];
      if (!dmu_class_path(nt, par, a, ap, sizeof ap)) { ok = 0; break; }
      int hit = 0;
      for (int i = 0; i < nw; i++) if (wo[i] >= 0 && sp_streq(wp[i], ap)) { w = ws[i]; hit++; }
      if (hit > 1) ok = 0;
    }
    /* the top level's, which a constant of a superclass or a module would
       be found ahead of: only where the program writes no other */
    if (ok && w < 0) { if (top_n == 1 && nw == 1) w = ws[0]; else ok = 0; }
  }
  else if (ok) {
    int pp = nt_ref(nt, ref, "parent");
    char pt[512];
    if (pp < 0) { if (top_n == 1) { for (int i = 0; i < nw; i++) if (wo[i] < 0) w = ws[i]; } else ok = 0; }
    else if (!nt_const_path_text(nt, pp, pt, sizeof pt, 0, NULL)) ok = 0;
    else {
      int hit = 0;
      for (int i = 0; i < nw; i++) if (wo[i] >= 0 && dmu_path_suffix(wp[i], pt)) { w = ws[i]; wn = i; hit++; }
      if (hit != 1) ok = 0;
      /* the path names one module of the program only */
      const char *leaf = nt_str(nt, pp, "name");
      for (int d = 0; d < 2 && ok; d++)
        NT_FOREACH_KIND(nt, DEFS[d], id) {
          int cp = nt_ref(nt, id, "constant_path");
          const char *ln = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
          char dp[512];
          if (!ln || !leaf || !sp_streq(ln, leaf)) continue;
          if (!dmu_class_path(nt, par, id, dp, sizeof dp) || !sp_streq(dp, wp[wn])) { ok = 0; break; }
        }
    }
  }
  free(wp); free(wo); free(ws);
  if (!ok || w < 0) return -1;
  /* it has run by the time the read does */
  int o;
  if (!dmu_write_owner(nt, par, w, &o, cb, cs, &cnn)) return -1;
  int top = -1;
  for (int a = ref; par[a] >= 0; a = par[a]) {
    int p = par[a];
    if (nt_kind(nt, p) != NK_StatementsNode) continue;
    if (par[p] >= 0 && nt_kind(nt, par[p]) == NK_ProgramNode) top = a;
    for (int i = 0; i < cnn; i++)
      if (cb[i] == p) {
        if (a == cs[i]) return -1;
        int iw = dmu_stmt_index(nt, p, cs[i]), iu = dmu_stmt_index(nt, p, a);
        return iw >= 0 && iu >= 0 && iw < iu ? w : -1;
      }
  }
  /* another file's: by where the two top-level statements run */
  int wt = cs[cnn - 1];
  if (!x->cross || top < 0 || top >= x->nseq || wt >= x->nseq || x->seq[top] < 0 || x->seq[wt] < 0) return -1;
  return x->seq[wt] < x->seq[top] ? w : -1;
}
/* the Symbol, String or Integer literal constant write w gives, through a
   `.freeze`; -1 for another value */
static int dmu_name_literal(const NodeTable *nt, int w) {
  int v = nt_ref(nt, w, "value");
  const char *cn = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (cn && sp_streq(cn, "freeze") && nt_ref(nt, v, "receiver") >= 0 && nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0)
    v = nt_ref(nt, v, "receiver");
  if (v < 0) return -1;
  NodeKind k = nt_kind(nt, v);
  return k == NK_SymbolNode || k == NK_StringNode || k == NK_IntegerNode ? v : -1;
}
/* `define_method(NAME) { .. }`, `define_method("#{PREFIX}_x") { .. }`: each
   constant of the name that holds a Symbol, a String or (in an
   interpolation) an Integer literal, by dmu_wide_const's rule, becomes the
   literal, and a name that is all literals then becomes one Symbol, as a
   name written so is. A name some other piece of which only the run tells
   stays as written. */
static int dmu_const_names(Compiler *c, DmuWide *x) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, *calls = NULL, nc = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *fn = nt_str(nt, id, "name");
    if (!fn || !sp_streq(fn, "define_method")) continue;
    int recv = nt_ref(nt, id, "receiver"), an = 0;
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) continue;
    const int *av = nt_call_args(nt, id, &an);
    NodeKind k = an >= 1 ? nt_kind(nt, av[0]) : NK_NONE;
    if (k != NK_ConstantReadNode && k != NK_ConstantPathNode && k != NK_InterpolatedStringNode && k != NK_InterpolatedSymbolNode) continue;
    calls = sp_xrealloc(calls, sizeof(int) * (size_t)(nc + 1));
    calls[nc++] = id;
  }
  for (int i = 0; i < nc; i++) {
    int args = nt_ref(nt, calls[i], "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 1) continue;
    int a0 = av[0];
    NodeKind k = nt_kind(nt, a0);
    if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
      int w = dmu_wide_const(c, x, a0);
      int v = w >= 0 ? dmu_name_literal(nt, w) : -1;
      if (v < 0 || nt_kind(nt, v) == NK_IntegerNode) continue;
      int cp = nt_clone_subtree(nt, v);
      comp_grow_node_arrays(c);
      if (cp < 0) continue;
      nt_replace_child(nt, args, a0, cp);
      changed = 1;
      continue;
    }
    /* the interpolations that are one constant (found first: an edit
       replaces the parent map a lookup reads) */
    int pn = 0; const int *parts = nt_arr(nt, a0, "parts", &pn);
    int *holder = sp_xmalloc(sizeof(int) * (size_t)(pn > 0 ? pn : 1) * 3), nh = 0;
    for (int m = 0; m < pn; m++) {
      if (nt_kind(nt, parts[m]) != NK_EmbeddedStatementsNode) continue;
      int body = nt_ref(nt, parts[m], "statements"), bn = 0;
      const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
      if (bn != 1 || !nt_is_const_ref_kind(nt_kind(nt, bb[0]))) continue;
      int w = dmu_wide_const(c, x, bb[0]);
      int v = w >= 0 ? dmu_name_literal(nt, w) : -1;
      if (v < 0) continue;
      holder[nh * 3] = body; holder[nh * 3 + 1] = bb[0]; holder[nh * 3 + 2] = v; nh++;
    }
    for (int m = 0; m < nh; m++) {
      int v = holder[m * 3 + 2], cp;
      if (nt_kind(nt, v) == NK_IntegerNode) {
        char buf[32]; snprintf(buf, sizeof buf, "%lld", (long long)nt_int(nt, v, "value", 0));
        cp = nt_new_node(nt, "StringNode");
        if (cp >= 0) {
          nt_node_set_str(nt, cp, "content", buf);
          nt_node_set_int(nt, cp, "node_line", nt_int(nt, holder[m * 3 + 1], "node_line", 0));
          nt_node_set_int(nt, cp, "node_file", nt_int(nt, holder[m * 3 + 1], "node_file", 0));
        }
      }
      else cp = nt_clone_subtree(nt, v);
      comp_grow_node_arrays(c);
      if (cp < 0) continue;
      nt_replace_child(nt, holder[m * 3], holder[m * 3 + 1], cp);
      changed = 1;
    }
    free(holder);
    if (nh) {
      char *nm = dm_eval_name(c, a0, NULL, -1);
      if (nm) {
        int sym = nt_new_node(nt, "SymbolNode");
        if (sym >= 0) {
          nt_node_set_str(nt, sym, "value", nm);
          nt_node_set_int(nt, sym, "node_line", nt_int(nt, a0, "node_line", 0));
          nt_node_set_int(nt, sym, "node_file", nt_int(nt, a0, "node_file", 0));
          nt_replace_child(nt, args, a0, sym);
          comp_grow_node_arrays(c);
        }
        free(nm);
      }
    }
  }
  free(calls);
  return changed;
}
/* Does the program give each_with_index a method of its own, or reopen
   Enumerable, whose each_with_index an Array runs (builtins/ aside)? Asked
   with Array#each's own question (ct_table_each_changed), which the
   builtin's loop runs through. */
static int dmu_each_with_index_changed(const NodeTable *nt) {
  static const NodeKind K[] = { NK_DefNode, NK_AliasMethodNode, NK_SymbolNode, NK_StringNode, NK_ModuleNode, NK_ClassNode };
  for (int d = 0; d < 6; d++)
    NT_FOREACH_KIND(nt, K[d], id) {
      if (nt_file_tier(nt, (int)nt_int(nt, id, "node_file", 0)) == SP_LIB_BUILTIN) continue;
      const char *nm = d == 0 ? nt_str(nt, id, "name")
                     : d == 1 ? nt_str(nt, nt_ref(nt, id, "new_name"), "value")
                     : d <= 3 ? vis_arg_name(nt, id)
                     : nt_str(nt, nt_ref(nt, id, "constant_path"), "name");
      if (nm && sp_streq(nm, d >= 4 ? "Enumerable" : "each_with_index")) return 1;
    }
  return 0;
}
/* an Integer literal e, at loop st's place: the index each_with_index
   gives an entry */
static int dmu_index_lit(Compiler *c, int st, int e) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n = nt_new_node(nt, "IntegerNode");
  if (n < 0) return -1;
  nt_node_set_int(nt, n, "value", e);
  nt_node_set_int(nt, n, "node_line", nt_int(nt, st, "node_line", 0));
  nt_node_set_int(nt, n, "node_file", nt_int(nt, st, "node_file", 0));
  comp_grow_node_arrays(c);
  return n;
}
/* The loop statement st of a class body, unrolled into *out (its
   statements, then the table): 1, or 0 where it is no such loop. body and
   at: the body and st's index there, the table's constant looked up ahead
   of it. want: what the block must do for the loop to unroll (DMU_*).
   each_changed: whether the program changes Array#each, Hash#each and
   Hash#each_pair (by hash * 2 + pair; -1 until asked), kept over the pass.
   wn and wv: the constants the body's statements ahead of st write, each
   name's writes in statement order (wv by wn's index), which
   dmu_unroll_loops keeps as it walks the body: a scan of the statements
   ahead per loop grew as the square of a body's loops. */
/* ---- tables of tuples written as expressions: `FULL = [[..]] + BASE`, and
   a place's `TYPES.map(&:to_sym)` ---- */
/* Does node id hang from a file's tree (not a copy or a fold let go of,
   which never runs)? */
static int dmu_rooted(const NodeTable *nt, const int *par, int id) {
  int top = id;
  for (int q = par[id], guard = 0; q >= 0 && guard < 100000; q = par[q], guard++) top = q;
  for (int i = 0; i < nt_nroots(nt); i++) if (nt_root(nt, i) == top) return 1;
  return 0;
}
/* Is block ba `&:to_sym`, or the block an earlier pass writes for it, one
   variable and its to_sym (`{ |x| x.to_sym }`)? */
static int dmu_to_sym_block(const NodeTable *nt, int ba) {
  if (nt_kind(nt, ba) == NK_BlockArgumentNode) {
    int sy = nt_ref(nt, ba, "expression");
    const char *sv = sy >= 0 && nt_kind(nt, sy) == NK_SymbolNode ? nt_str(nt, sy, "value") : NULL;
    return sv && sp_streq(sv, "to_sym");
  }
  if (nt_kind(nt, ba) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, ba, "parameters");
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  if (ps < 0) return 0;
  /* (one variable and nothing else: an optional's default runs code) */
  static const char *const OTHER[] = { "optionals", "posts", "keywords", NULL };
  for (int i = 0; OTHER[i]; i++) { int on = 0; (void)nt_arr(nt, ps, OTHER[i], &on); if (on) return 0; }
  if (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0) return 0;
  int rn = 0; const int *rq = nt_arr(nt, ps, "requireds", &rn);
  const char *x = rn == 1 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode ? nt_str(nt, rq[0], "name") : NULL;
  int body = nt_ref(nt, ba, "body"), sn = 0;
  const int *ss = x && body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &sn) : NULL;
  if (sn != 1 || nt_kind(nt, ss[0]) != NK_CallNode) return 0;
  const char *m = nt_str(nt, ss[0], "name");
  int rv = nt_ref(nt, ss[0], "receiver");
  return m && sp_streq(m, "to_sym") && nt_ref(nt, ss[0], "arguments") < 0 && nt_ref(nt, ss[0], "block") < 0 &&
         rv >= 0 && nt_kind(nt, rv) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, rv, "name"), x);
}
/* The Array literal of Symbols `CONST.map(&:to_sym)` (v) gives, CONST an
   Array of Strings or Symbols the source alone tells (dmu_const_settled), and
   map, Symbol#to_proc and to_sym the builtin ones; -1 if none */
static int dmu_to_sym_list(Compiler *c, DmuConsts *dc, DmuWide *wx, const int *recv_of, int n0, int v, int build) {
  NodeTable *nt = (NodeTable *)c->nt;
  const char *m = v >= 0 && nt_kind(nt, v) == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (!m || !sp_streq(m, "map") || nt_ref(nt, v, "arguments") >= 0) return -1;
  int r = nt_ref(nt, v, "receiver"), ba = nt_ref(nt, v, "block");
  if (r < 0 || ba < 0 || !dmu_to_sym_block(nt, ba)) return -1;
  if (core_method_redefined(nt, "Array", "map") || core_method_redefined(nt, "Symbol", "to_proc") ||
      core_method_redefined(nt, "String", "to_sym") || core_method_redefined(nt, "Symbol", "to_sym")) return -1;
  if (nt_kind(nt, r) != NK_ConstantReadNode && nt_kind(nt, r) != NK_ConstantPathNode) return -1;
  const char *cn = nt_str(nt, r, "name");
  int w = cn ? dmu_wide_const(c, wx, r) : -1;
  if (w < 0) return -1;
  int frozen = 0, tv = dmu_table_literal(nt, nt_ref(nt, w, "value"), &frozen);
  if (tv < 0 || nt_kind(nt, tv) != NK_ArrayNode) return -1;
  const int *par = comp_parent_map(c);
  if (!dmu_const_settled(nt, dc, recv_of, n0, par[w], cn, w, r, frozen, par, -1, NULL)) return -1;
  /* (every other read of the unfrozen Array, by name or path: the receiver
     of a reader that hands back neither the Array nor an entry, a String
     a reader may change) */
  if (!frozen) {
    static const NodeKind K[] = { NK_ConstantReadNode, NK_ConstantPathNode };
    static const char *const SAFE[] = { "include?", "member?", "size", "length", "count", "empty?", "frozen?", NULL };
    for (int q = 0; q < 2; q++)
      NT_FOREACH_KIND(nt, K[q], id) {
        const char *pn = nt_str(nt, id, "name");
        /* (a read no parent holds, one a fold or an unroll let go of, runs never) */
        if (id == r || !pn || !sp_streq(pn, cn) || par[id] == w || !dmu_rooted(nt, par, id)) continue;
        int rc = id < n0 ? recv_of[id] : -1;
        const char *rm = rc >= 0 ? nt_str(nt, rc, "name") : NULL;
        if (rm && sp_streq(rm, "map") && nt_ref(nt, rc, "block") >= 0 && dmu_to_sym_block(nt, nt_ref(nt, rc, "block"))) continue;
        if (!rm || !str_in(rm, SAFE) || nt_ref(nt, rc, "block") >= 0 || core_method_redefined(nt, "Array", rm)) return -1;
      }
  }
  int en = 0; const int *el0 = nt_arr(nt, tv, "elements", &en);
  char **vals = sp_xmalloc(sizeof *vals * (size_t)(en > 0 ? en : 1));
  for (int i = 0; i < en; i++) {
    NodeKind k = nt_kind(nt, el0[i]);
    const char *t = k == NK_SymbolNode ? nt_str(nt, el0[i], "value") : NULL;
    if (t && strlen(t) != nt_str_len(nt, el0[i], "value")) t = NULL;   /* (a NUL among its bytes) */
    if (k == NK_StringNode) {
      /* (its bytes, no NUL among them: a Symbol's name is a C string here) */
      const char *ct = nt_str(nt, el0[i], "content");
      if (ct && strlen(ct) == nt_str_len(nt, el0[i], "content")) t = ct;
    }
    if (!t) { for (int j = 0; j < i; j++) free(vals[j]); free(vals); return -1; }
    vals[i] = sp_xstrdup(t);
  }
  if (!build) { for (int i = 0; i < en; i++) free(vals[i]); free(vals); return 0; }
  int line = (int)nt_int(nt, v, "node_line", 0);
  int *ids = sp_xmalloc(sizeof(int) * (size_t)(en > 0 ? en : 1));
  for (int i = 0; i < en; i++) {
    ids[i] = nt_new_node(nt, "SymbolNode");
    nt_node_set_str(nt, ids[i], "value", vals[i]);
    nt_node_set_int(nt, ids[i], "node_line", line);
    free(vals[i]);
  }
  free(vals);
  int a = nt_new_node(nt, "ArrayNode");
  nt_node_set_arr(nt, a, "elements", ids, en);
  nt_node_set_int(nt, a, "node_line", line);
  nt_node_set_int(nt, a, "dmu_folded", 1);   /* (a copy's own: dmu_nested_lit) */
  free(ids);
  return a;
}
/* The tuples table expression v gives, pushed on *out (n places each; box,
   nstr as dmu_tuple_table and the Strings among its leaves): Array literals of
   tuples, through `.freeze`, joined by the builtin Array#+, and constants that
   hold such (checked by dmu_tuple_const_ok). fold (2: asked only, nothing built): a Hash place's value may
   be `CONST.map(&:to_sym)`, an Array of its own, only in a tuple that this
   table alone reaches (one the constant read by the loop writes in place,
   read nowhere else), as CRuby's tuple holds one Array that a second reader
   would share */
static int dmu_tuple_const_ok(Compiler *c, DmuConsts *dc, DmuWide *wx, const int *recv_of, int n0, const char *cn, int w, int skip,
                              int n, const int *box, int nstr, int depth, int blk, const char *own);
static int dmu_tuple_expr(Compiler *c, DmuConsts *dc, DmuWide *wx, const int *recv_of, int n0, int v, int fold, int depth,
                          int *n, int *box, int *nstr, int **out, int *no, int **ops, int *nops) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (v < 0 || depth > 4) return 0;
  NodeKind k = nt_kind(nt, v);
  const char *m = k == NK_CallNode ? nt_str(nt, v, "name") : NULL;
  if (m && sp_streq(m, "freeze") && nt_ref(nt, v, "receiver") >= 0 && nt_ref(nt, v, "arguments") < 0 && nt_ref(nt, v, "block") < 0)
    return !dmu_freeze_redefined(nt) && dmu_tuple_expr(c, dc, wx, recv_of, n0, nt_ref(nt, v, "receiver"), fold, depth, n, box, nstr, out, no, ops, nops);
  if (m && sp_streq(m, "+")) {
    int an = 0; const int *av = nt_call_args(nt, v, &an);
    int rv = nt_ref(nt, v, "receiver"), a0 = an == 1 ? av[0] : -1;
    if (rv < 0 || a0 < 0 || nt_ref(nt, v, "block") >= 0 || core_method_redefined(nt, "Array", "+")) return 0;
    return dmu_tuple_expr(c, dc, wx, recv_of, n0, rv, fold, depth + 1, n, box, nstr, out, no, ops, nops) &&
           dmu_tuple_expr(c, dc, wx, recv_of, n0, a0, fold, depth + 1, n, box, nstr, out, no, ops, nops);
  }
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode) {
    /* (another constant's tuples: reached by its own reads too, so no fold) */
    const char *cn = nt_str(nt, v, "name");
    int w = cn ? dmu_wide_const(c, wx, v) : -1;
    if (w < 0) return 0;
    if (!dmu_tuple_expr(c, dc, wx, recv_of, n0, nt_ref(nt, w, "value"), 0, depth + 1, n, box, nstr, out, no, ops, nops)) return 0;
    /* (asked by the caller once the whole table is known: dmu_tuple_const_ok) */
    int had = *nops;
    xc_push(ops, nops, w); xc_push(ops, nops, v);
    return *nops == had + 2;
  }
  if (k != NK_ArrayNode) return 0;
  int en = 0; const int *el0 = nt_arr(nt, v, "elements", &en);
  if (en == 0) return 0;
  int *el = sp_xmalloc(sizeof(int) * (size_t)en);
  memcpy(el, el0, sizeof(int) * (size_t)en);
  int ok = 1;
  for (int i = 0; i < en && ok; i++) {
    if (nt_kind(nt, el[i]) != NK_ArrayNode) { ok = 0; break; }
    int tn = 0; const int *tp0 = nt_arr(nt, el[i], "elements", &tn);
    if (tn < 2 || tn > DMU_MAXV || (*n >= 0 && tn != *n)) { ok = 0; break; }
    *n = tn;
    int tp[DMU_MAXV]; memcpy(tp, tp0, sizeof(int) * (size_t)tn);
    int tuple = el[i];
    for (int p = 0; p < tn && ok; p++) {
      if (dmu_tuple_place(nt, tp[p], &box[p])) {
        if (nt_kind(nt, tp[p]) == NK_StringNode) (*nstr)++;
        continue;
      }
      /* a Hash of leaf keys whose values are leaves or `CONST.map(&:to_sym)` */
      if (!fold || nt_kind(nt, tp[p]) != NK_HashNode) { ok = 0; break; }
      int hn = 0; const int *he0 = nt_arr(nt, tp[p], "elements", &hn);
      int *he = sp_xmalloc(sizeof(int) * (size_t)(hn > 0 ? hn : 1));
      if (hn > 0) memcpy(he, he0, sizeof(int) * (size_t)hn);
      int *sub = sp_xmalloc(sizeof(int) * (size_t)(hn > 0 ? hn : 1));
      int deep = 0;
      for (int j = 0; j < hn && ok; j++) {
        sub[j] = -1;
        int kk = nt_kind(nt, he[j]) == NK_AssocNode ? nt_ref(nt, he[j], "key") : -1;
        int vv = kk >= 0 ? nt_ref(nt, he[j], "value") : -1;
        if (kk < 0 || vv < 0 || !dmu_leaf_literal(nt, kk)) { ok = 0; break; }
        if (dmu_leaf_literal(nt, vv)) continue;
        if (dmu_nested_lit(nt, vv)) { deep = 1; continue; }
        if ((sub[j] = dmu_to_sym_list(c, dc, wx, recv_of, n0, vv, fold != 2)) < 0) ok = 0;
      }
      if (ok) box[p] |= deep ? 3 : 1;
      if (ok && fold != 2) {   /* (2: asked only, nothing built) */
        /* the tuple, copied with the Symbols in place of the map */
        if (tuple == el[i]) tuple = nt_clone_subtree(nt, el[i]);
        int cn2 = 0; const int *ctp = nt_arr(nt, tuple, "elements", &cn2);
        int ch = ctp[p];
        int chn = 0; const int *che0 = nt_arr(nt, ch, "elements", &chn);
        int *che = sp_xmalloc(sizeof(int) * (size_t)(chn > 0 ? chn : 1));
        if (chn > 0) memcpy(che, che0, sizeof(int) * (size_t)chn);
        for (int j = 0; j < hn && j < chn; j++)
          if (sub[j] >= 0) nt_replace_child(nt, che[j], nt_ref(nt, che[j], "value"), sub[j]);
        free(che);
      }
      free(he); free(sub);
    }
    if (ok) { int had = *no; xc_push(out, no, tuple); ok = *no == had + 1; }
  }
  free(el);
  return ok;
}
/* How many times node reads local nm (a def has its own) */
static int dmu_name_reads(const NodeTable *nt, int node, const char *nm) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return 0;
  int n = nt_kind(nt, node) == NK_LocalVariableReadNode && sp_streq(nt_str(nt, node, "name"), nm);
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) n += dmu_name_reads(nt, _ch, nm); }
  return n;
}
/* Does node read one of the block's variables names inside a block, a
   lambda, a def or a while, until or for loop of its own (run more than once, or later: a folded Array
   there would be a fresh one each time, where CRuby's tuple holds one)? */
static int dmu_names_nested(const NodeTable *nt, int node, const char *const *names, int nn, int in) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  int d = in || nt_is_block_kind(k) || k == NK_DefNode || k == NK_WhileNode || k == NK_UntilNode || k == NK_ForNode;
  if (d && k == NK_LocalVariableReadNode && dmu_is_name(nt_str(nt, node, "name"), names, nn)) return 1;
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dmu_names_nested(nt, _ch, names, nn, d)) return 1; }
  return 0;
}
/* Is node n's value thrown away: a statement another follows, or the last of
   a class or module body whose own value is thrown away, or of a file? (A
   loop's value is the table: kept, it hands the table on.) */
static int dmu_dropped(Compiler *c, int n, int depth) {
  const NodeTable *nt = c->nt;
  if (comp_value_dropped(c, n)) return 1;
  const int *par = comp_parent_map(c);
  int st = par[n];
  if (st < 0 || nt_kind(nt, st) != NK_StatementsNode || depth > 8) return 0;
  int sn = 0; const int *ss = nt_arr(nt, st, "body", &sn);
  if (sn == 0 || ss[sn - 1] != n) return 0;
  int owner = par[st];
  if (owner < 0 || nt_kind(nt, owner) == NK_ProgramNode) return 1;
  if ((nt_kind(nt, owner) == NK_ClassNode || nt_kind(nt, owner) == NK_ModuleNode) && nt_ref(nt, owner, "body") == st)
    return dmu_dropped(c, owner, depth + 1);
  return 0;
}
/* May the program read a table of tuples at id besides the loop the unroll
   takes? As the receiver of another builtin `each` whose block takes the
   tuple apart into n variables and hands each Array or Hash place on only as
   a splat (a copy, as here), or as an operand of the builtin Array#+ (through
   more `+` and a `.freeze`) whose result a constant holds that is read so in
   turn. A table holding a String (no copy, and a reader may change it) is
   read nowhere else. */
static int dmu_tuple_read_ok(Compiler *c, DmuConsts *dc, DmuWide *wx, const int *recv_of, int n0, int id, int n, const int *box,
                             int nstr, int depth) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = comp_parent_map(c);
  int p = par[id];
  /* (a read an unroll wrote of the object a tuple's Hash holds, dmu_place_hash:
     it hands on no tuple, and no String a copy holds apart) */
  if (nt_int(nt, id, "dmu_path", 0)) return 1;
  if (nstr || p < 0 || depth > 4) return 0;
  /* (the value an unrolled loop leaves, the table: 1 where it is thrown
     away, as the loop's was when unrolled) */
  int lv = (int)nt_int(nt, id, "dmu_loop_value", 0);
  if (lv) return lv == 1;
  const char *m = nt_kind(nt, p) == NK_CallNode ? nt_str(nt, p, "name") : NULL;
  if (m && sp_streq(m, "each") && nt_ref(nt, p, "receiver") == id) {
    int b = nt_ref(nt, p, "block");
    if (nt_ref(nt, p, "arguments") >= 0 || b < 0 || nt_kind(nt, b) != NK_BlockNode || core_method_redefined(nt, "Array", "each") ||
        !dmu_dropped(c, p, 0)) return 0;
    int bp = nt_ref(nt, b, "parameters");
    int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
    if (ps < 0) return 0;
    static const char *const OTHER[] = { "optionals", "posts", "keywords", NULL };
    for (int i = 0; OTHER[i]; i++) { int on = 0; (void)nt_arr(nt, ps, OTHER[i], &on); if (on) return 0; }
    if (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0) return 0;
    int rn = 0; const int *rq = nt_arr(nt, ps, "requireds", &rn);
    if (rn != n) return 0;
    int body = nt_ref(nt, b, "body");
    /* (a splat calls to_a or to_hash on the place itself: the builtin ones only) */
    int conv = core_method_redefined(nt, "Hash", "to_a") || core_method_redefined(nt, "Hash", "to_hash") ||
               core_method_redefined(nt, "Array", "to_a") || core_method_redefined(nt, "Array", "to_hash");
    for (int i = 0; i < rn; i++) {
      const char *vn = nt_kind(nt, rq[i]) == NK_RequiredParameterNode ? nt_str(nt, rq[i], "name") : NULL;
      if (!vn) return 0;
      if (box[i] && (conv || !dmu_splat_only(nt, body, vn, 0))) return 0;
    }
    return 1;
  }
  /* an operand of `+`: the receiver, or the one argument */
  int call = -1;
  if (m && sp_streq(m, "+") && nt_ref(nt, p, "receiver") == id) call = p;
  else if (nt_kind(nt, p) == NK_ArgumentsNode && par[p] >= 0 && nt_kind(nt, par[p]) == NK_CallNode &&
           nt_ref(nt, par[p], "arguments") == p) {
    const char *pm = nt_str(nt, par[p], "name");
    int an = 0; (void)nt_call_args(nt, par[p], &an);
    if (pm && sp_streq(pm, "+") && an == 1 && nt_ref(nt, par[p], "receiver") >= 0) call = par[p];
  }
  if (call < 0 || nt_ref(nt, call, "block") >= 0 || core_method_redefined(nt, "Array", "+")) return 0;
  int q = call;
  for (;;) {
    int up = par[q];
    if (up < 0) return 0;
    const char *um = nt_kind(nt, up) == NK_CallNode ? nt_str(nt, up, "name") : NULL;
    if (um && sp_streq(um, "+") && nt_ref(nt, up, "receiver") == q && nt_ref(nt, up, "block") < 0) { q = up; continue; }
    if (um && sp_streq(um, "freeze") && nt_ref(nt, up, "receiver") == q && nt_ref(nt, up, "arguments") < 0 &&
        !dmu_freeze_redefined(nt)) { q = up; continue; }
    if (nt_kind(nt, up) == NK_ArgumentsNode && par[up] >= 0) {
      int u2 = par[up];
      const char *u2m = nt_kind(nt, u2) == NK_CallNode ? nt_str(nt, u2, "name") : NULL;
      int an = 0; (void)(u2m ? nt_call_args(nt, u2, &an) : NULL);
      if (u2m && sp_streq(u2m, "+") && an == 1 && nt_ref(nt, u2, "block") < 0) { q = u2; continue; }
      return 0;
    }
    if (nt_kind(nt, up) == NK_ConstantWriteNode && nt_ref(nt, up, "value") == q) {
      const char *cn2 = nt_str(nt, up, "name");
      /* (the whole value a table expression: every `+` an Array's own, its
         operands tables of tuples, so no `+` or to_ary of the program's runs) */
      int n2 = -1, box2[DMU_MAXV] = { 0 }, nstr2 = 0, *tl2 = NULL, ntl2 = 0, *ops2 = NULL, nops2 = 0;
      int ex = dmu_tuple_expr(c, dc, wx, recv_of, n0, q, 2, depth + 1, &n2, box2, &nstr2, &tl2, &ntl2, &ops2, &nops2);
      free(tl2); free(ops2);
      if (!ex || n2 != n) return 0;
      return cn2 && dmu_tuple_const_ok(c, dc, wx, recv_of, n0, cn2, up, -1, n, box, nstr, depth + 1, -1, NULL);
    }
    return 0;
  }
}
/* Is cn, written once at w, a table of tuples the source alone tells: no
   other write, no reflection, and every read but skip one dmu_tuple_read_ok
   takes (blk, own: the loop's, as dmu_const_reflected asks) */
static int dmu_tuple_const_ok(Compiler *c, DmuConsts *dc, DmuWide *wx, const int *recv_of, int n0, const char *cn, int w, int skip,
                              int n, const int *box, int nstr, int depth, int blk, const char *own) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *par = comp_parent_map(c);
  if (depth > 4) return 0;
  if (!dc->head) dmu_consts_build(nt, n0, dc);
  if (dmu_const_reflected(nt, cn, par, blk, own, 0)) return 0;
  /* (the write's own value, the table, thrown away: `x = (T = [[..]])` hands it on) */
  if (!dmu_dropped(c, w, 0)) return 0;
  int wbody = par[w];
  /* (every node of the table, those the round's earlier unrolls made too:
     a copy may read or write the name) */
  static const NodeKind K[] = { NK_ConstantReadNode, NK_ConstantPathNode, NK_ConstantWriteNode, NK_ConstantOrWriteNode,
    NK_ConstantOperatorWriteNode, NK_ConstantAndWriteNode, NK_ConstantTargetNode, NK_ConstantPathTargetNode };
  for (size_t q = 0; q < sizeof K / sizeof *K; q++)
    NT_FOREACH_KIND(nt, K[q], id) {
      const char *nm = nt_str(nt, id, "name");
      if (!nm || !sp_streq(nm, cn) || id == w || id == skip || par[id] == w || !dmu_rooted(nt, par, id)) continue;
      NodeKind k = nt_kind(nt, id);
      if (k == NK_ConstantWriteNode && dmu_other_body_stmt(nt, dc, id, wbody)) continue;
      if ((k != NK_ConstantReadNode && k != NK_ConstantPathNode) || !dmu_tuple_read_ok(c, dc, wx, recv_of, n0, id, n, box, nstr, depth))
        return 0;
    }
  return 1;
}
/* `recv[arg]` */
static int dmu_aref(NodeTable *nt, int recv, int arg, int line) {
  int call = nt_new_node(nt, "CallNode"), args = nt_new_node(nt, "ArgumentsNode");
  nt_node_set_arr(nt, args, "arguments", &arg, 1);
  nt_node_set_str(nt, call, "name", "[]");
  nt_node_set_ref(nt, call, "receiver", recv);
  nt_node_set_ref(nt, call, "arguments", args);
  nt_node_set_ref(nt, call, "block", -1);
  nt_node_set_int(nt, call, "node_line", line);
  return call;
}
static int dmu_int_node(NodeTable *nt, int v, int line) {
  int id = nt_new_node(nt, "IntegerNode");
  nt_node_set_int(nt, id, "value", v);
  nt_node_set_int(nt, id, "node_line", line);
  return id;
}
/* Hash literal h, place p of entry e of the table the loop's receiver r
   reads, for the copies to read: each nested Array or Hash literal it holds
   (dmu_nested_lit) written as a read of that object where the table holds
   it, `{default: T[e][p][:default]}` for `{default: []}` -- the one Array
   CRuby's tuple hands every reader, which a literal in each copy would
   make anew. The read is marked as answering that object wherever the
   body reads it (ct_ref: the table is written once and changed by no read
   of it, dmu_tuple_const_ok), and as a read of the table that hands on no
   tuple (dmu_path, which a later unroll's dmu_tuple_read_ok takes). */
static int dmu_place_hash(Compiler *c, int r, int e, int p, int h) {
  NodeTable *nt = (NodeTable *)c->nt;
  int line = (int)nt_int(nt, r, "node_line", 0);
  int hn = 0; const int *he0 = nt_arr(nt, h, "elements", &hn);
  int *he = sp_xmalloc(sizeof(int) * (size_t)(hn > 0 ? hn : 1));
  if (hn > 0) memcpy(he, he0, sizeof(int) * (size_t)hn);
  int *el = sp_xmalloc(sizeof(int) * (size_t)(hn > 0 ? hn : 1));
  for (int j = 0; j < hn; j++) {
    int kk = nt_ref(nt, he[j], "key"), vv = nt_ref(nt, he[j], "value"), v;
    if (dmu_nested_lit(nt, vv)) {
      int head = nt_clone_subtree(nt, r);
      nt_node_set_int(nt, head, "dmu_path", 1);
      v = dmu_aref(nt, head, dmu_int_node(nt, e, line), line);
      v = dmu_aref(nt, v, dmu_int_node(nt, p, line), line);
      v = dmu_aref(nt, v, nt_clone_subtree(nt, kk), line);
      nt_node_set_int(nt, v, "ct_ref", 1);
    }
    else v = nt_clone_subtree(nt, vv);
    el[j] = nt_new_node(nt, "AssocNode");
    nt_node_set_ref(nt, el[j], "key", nt_clone_subtree(nt, kk));
    nt_node_set_ref(nt, el[j], "value", v);
  }
  int out = nt_new_node(nt, "HashNode");
  nt_node_set_arr(nt, out, "elements", el, hn);
  nt_node_set_int(nt, out, "node_line", line);
  free(he); free(el);
  comp_grow_node_arrays(c);
  return out;
}
/* Value v of the Hash the loop's receiver r reads, under key: itself where it is a leaf literal, else `T[key]`,
   the one object CRuby's block variable holds, for the copies to read (as dmu_place_hash's reads) */
static int dmu_value_read(Compiler *c, int r, int key, int v) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (dmu_leaf_literal(nt, v)) return v;
  int head = nt_clone_subtree(nt, r);
  nt_node_set_int(nt, head, "dmu_path", 1);
  int rd = dmu_aref(nt, head, nt_clone_subtree(nt, key), (int)nt_int(nt, r, "node_line", 0));
  nt_node_set_int(nt, rd, "ct_ref", 1);
  comp_grow_node_arrays(c);
  return rd;
}
/* The locals a table loop's block writes itself (`n = "s_#{m}"`), each by
   one statement of the block; every copy has its own (dmu_own_rename). */
typedef struct { const char *name[DMU_MAXV]; int n; } DmuOwn;
/* Is each mention of an own local under node one the copies can rename: at
   the depth of the block's own scope, not in a call that reads locals by
   name? in_name: node is a value or a define_method's name, where a read is
   an interpolated part alone (`n << "?"` would change the name). */
static int dmu_own_ok(const NodeTable *nt, int node, const DmuOwn *o, int nest, int in_name) {
  if (node < 0) return 1;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) return 1;
  if (k == NK_LocalVariableReadNode || nt_is_lvar_write_kind(k)) {
    if (dmu_is_name(nt_str(nt, node, "name"), o->name, o->n) &&
        (in_name || k != NK_LocalVariableReadNode || nt_int(nt, node, "depth", 0) != nest)) return 0;
  }
  if (k == NK_CallNode) {
    const char *m = nt_str(nt, node, "name");
    if (m && (sp_streq(m, "binding") || sp_streq(m, "eval") || sp_streq(m, "local_variables"))) return 0;
  }
  if (in_name && k == NK_EmbeddedStatementsNode) {
    int st = nt_ref(nt, node, "statements"), n = 0;
    const int *ss = st >= 0 ? nt_arr(nt, st, "body", &n) : NULL;
    if (n == 1 && nt_kind(nt, ss[0]) == NK_LocalVariableReadNode) return nt_int(nt, ss[0], "depth", 0) == nest || !dmu_is_name(nt_str(nt, ss[0], "name"), o->name, o->n);
  }
  int d = nest + (nt_is_block_kind(k));
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (!dmu_own_ok(nt, _ch, o, d, in_name)) return 0; }
  return 1;
}
/* May a define_method run code of the program: a hook of the name written
   anywhere (`def method_added`, `alias_method :method_added, :m`), or a
   define_method of the program's own? */
static int dmu_define_runs_code(const NodeTable *nt) {
  if (dmu_runs_code >= 0) return dmu_runs_code;
  static const NodeKind K[] = { NK_DefNode, NK_SymbolNode, NK_StringNode };
  static const char *const KEY[] = { "name", "value", "content" };
  for (int q = 0; q < 3; q++)
    NT_FOREACH_KIND(nt, K[q], id) {
      const char *n = nt_str(nt, id, KEY[q]);
      if (dmu_hook_name(n) || (!q && n && sp_streq(n, "define_method"))) return dmu_runs_code = 1;
    }
  return dmu_runs_code = 0;
}
/* Is value v of literals and local reads alone, so that it runs no method
   (`"#{n}_b"`, `[n, 0]`)? text: v is interpolated, and its to_s must be a
   String's, a Symbol's or an Integer's. ss[0..sn): the block's statements,
   whose writes tell what an own local holds. */
static int dmu_plain_value(const NodeTable *nt, int v, const int *ss, int sn, int text) {
  switch (nt_kind(nt, v)) {
  case NK_StringNode: case NK_SymbolNode: case NK_IntegerNode: return 1;
  case NK_FloatNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: return !text;
  case NK_LocalVariableReadNode: {
    if (!text) return 1;
    if (nt_int(nt, v, "depth", 0) != 0) return 0;
    for (int i = 0; i < sn; i++)
      if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode && sp_streq(nt_str(nt, ss[i], "name"), nt_str(nt, v, "name"))) {
        NodeKind k = nt_kind(nt, nt_ref(nt, ss[i], "value"));
        return k == NK_StringNode || k == NK_SymbolNode || k == NK_IntegerNode || k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode;
      }
    return 1;   /* (the block's variable: the entry's literal) */
  }
  case NK_InterpolatedStringNode: case NK_InterpolatedSymbolNode: {
    int n = 0; const int *p = nt_arr(nt, v, "parts", &n);
    for (int i = 0; i < n; i++) {
      int x = p[i];
      if (nt_kind(nt, x) == NK_EmbeddedStatementsNode) {
        int st = nt_ref(nt, x, "statements"), k = 0;
        const int *b = st >= 0 ? nt_arr(nt, st, "body", &k) : NULL;
        if (k != 1) return 0;
        x = b[0];
      }
      if (!dmu_plain_value(nt, x, ss, sn, 1)) return 0;
    }
    return 1;
  }
  case NK_ArrayNode: {
    int n = 0; const int *e = nt_arr(nt, v, "elements", &n);
    for (int i = 0; i < n; i++) if (!dmu_plain_value(nt, e[i], ss, sn, 0)) return 0;
    return !text;
  }
  default: return 0;
  }
}
/* Does node read an own local? */
static int dmu_own_read(const NodeTable *nt, int node, const DmuOwn *o) {
  if (node < 0) return 0;
  if (nt_kind(nt, node) == NK_LocalVariableReadNode) return dmu_is_name(nt_str(nt, node, "name"), o->name, o->n);
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (dmu_own_read(nt, _ch, o)) return 1; }
  return 0;
}
/* The own locals of the block's body into *o: 1 where it writes none, or
   where it holds only plain writes of them, one each, and define_methods of
   a name and a block; 0 for another body. */
static int dmu_own_locals(const NodeTable *nt, int bbody, DmuOwn *o) {
  o->n = 0;
  if (!dmu_own_local_write(nt, bbody, 0)) return 1;
  int sn = 0; const int *ss = nt_arr(nt, bbody, "body", &sn);
  for (int i = 0; i < sn; i++) {
    if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode) {
      const char *nm = nt_str(nt, ss[i], "name");
      if (!nm || o->n == DMU_MAXV || dmu_is_name(nm, o->name, o->n)) return 0;
      o->name[o->n++] = nm;
    }
    else if (nt_kind(nt, ss[i]) != NK_CallNode || !nt_name_is(nt, ss[i], SYM_DEFINE_METHOD) || nt_ref(nt, ss[i], "receiver") >= 0) return 0;
  }
  int first = sn, last = -1;   /* (the first define_method, and the last whose name reads an own local) */
  for (int i = 0; i < sn; i++) {
    if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode) continue;
    if (first == sn) first = i;
    if (dmu_own_read(nt, nt_ref(nt, ss[i], "arguments"), o)) last = i;
  }
  /* a method the block has defined may change the String a later name is
     made of (`n << "z"`): nothing may call it in between */
  for (int i = first; i < last; i++)
    if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode && !dmu_plain_value(nt, nt_ref(nt, ss[i], "value"), ss, sn, 0)) return 0;
  for (int i = 0; i < sn; i++) {
    if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode) {
      if (!dmu_own_ok(nt, nt_ref(nt, ss[i], "value"), o, 0, 1)) return 0;
      continue;
    }
    int args = nt_ref(nt, ss[i], "arguments"), an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an != 1) return 0;
    int bare = nt_kind(nt, av[0]) == NK_LocalVariableReadNode && nt_int(nt, av[0], "depth", 0) == 0;
    if ((!bare && !dmu_own_ok(nt, av[0], o, 0, 1)) || !dmu_own_ok(nt, nt_ref(nt, ss[i], "block"), o, 0, 0)) return 0;
  }
  return last < 0 || !dmu_define_runs_code(nt);
}
/* In a copy of the body, write what the own locals hold into the names its
   define_methods are given: 0 where a name is no literal then. */
static int dmu_own_names(Compiler *c, int copy, const DmuOwn *o) {
  NodeTable *nt = (NodeTable *)c->nt;
  int val[DMU_MAXV], live[DMU_MAXV] = { 0 }, nv = 0, ok = 1;
  int sn = 0; const int *s0 = nt_arr(nt, copy, "body", &sn);
  int *ss = sp_xmalloc(sizeof(int) * (size_t)(sn > 0 ? sn : 1));
  if (sn > 0) memcpy(ss, s0, sizeof(int) * (size_t)sn);
  for (int i = 0; ok && i < sn; i++) {
    if (nt_kind(nt, ss[i]) == NK_LocalVariableWriteNode) {
      val[nv] = nt_clone_subtree(nt, nt_ref(nt, ss[i], "value"));
      dmu_subst(nt, val[nv], o->name, val, nv, live);
      live[nv++] = 1;
      continue;
    }
    int args = nt_ref(nt, ss[i], "arguments"), an = 0;
    dmu_subst(nt, args, o->name, val, nv, live);
    comp_grow_node_arrays(c);
    const int *av = nt_arr(nt, args, "arguments", &an);
    NodeKind k = nt_kind(nt, av[0]);
    if (k == NK_SymbolNode || k == NK_StringNode) continue;
    char *nm = k == NK_InterpolatedStringNode || k == NK_InterpolatedSymbolNode ? dm_eval_name(c, av[0], NULL, -1) : NULL;
    ok = nm != NULL;
    free(nm);
  }
  for (int i = 0; i < nv; i++) nt_subtree_blank(nt, val[i]);
  free(ss);
  return ok;
}
/* Name the own locals under node apart from the other copies': pfx + name. */
static void dmu_own_rename(NodeTable *nt, int node, const DmuOwn *o, const char *pfx) {
  if (node < 0 || nt_kind(nt, node) == NK_DefNode) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_LocalVariableReadNode || k == NK_LocalVariableWriteNode) {
    const char *nm = nt_str(nt, node, "name");
    if (dmu_is_name(nm, o->name, o->n)) {
      size_t z = strlen(pfx) + strlen(nm) + 1;
      char *to = sp_xmalloc(z);
      snprintf(to, z, "%s%s", pfx, nm);
      nt_node_set_str(nt, node, "name", to);
      free(to);
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) dmu_own_rename(nt, _ch, o, pfx); }
}
/* `st`, a statement of a class body, and the statement lists of its branches: an `if`'s, `unless`'s or
   `case`'s, at any depth. A loop there defines where its branch runs. */
static void dmu_branch_lists(const NodeTable *nt, int st, int **out, int *no) {
  if (st < 0) return;
  NodeKind k = nt_kind(nt, st);
  if (k == NK_StatementsNode) {
    xc_push(out, no, st);
    int n = 0; const int *b = nt_arr(nt, st, "body", &n);
    for (int i = 0; i < n; i++) dmu_branch_lists(nt, b[i], out, no);
  }
  else if (k == NK_IfNode || k == NK_UnlessNode || k == NK_WhenNode || k == NK_ElseNode) {
    dmu_branch_lists(nt, nt_ref(nt, st, "statements"), out, no);
    if (k == NK_IfNode) dmu_branch_lists(nt, nt_ref(nt, st, "subsequent"), out, no);
    if (k == NK_UnlessNode) dmu_branch_lists(nt, nt_ref(nt, st, "else_clause"), out, no);
  }
  else if (k == NK_CaseNode) {
    int n = 0; const int *w = nt_arr(nt, st, "conditions", &n);
    for (int i = 0; i < n; i++) dmu_branch_lists(nt, w[i], out, no);
    dmu_branch_lists(nt, nt_ref(nt, st, "else_clause"), out, no);
  }
}

static int dmu_visibility_word(const char *m) {
  return visibility_of_name(m) || sp_streq(m, "private_class_method") || sp_streq(m, "public_class_method") ||
         sp_streq(m, "module_function");
}
/* the elements of the literal Array a statement loops over, -1 where it is no such loop */
static int dmu_loop_elements(const NodeTable *nt, int st, const int **el) {
  if (nt_kind(nt, st) != NK_CallNode) return -1;
  int blk = nt_ref(nt, st, "block"), r = nt_ref(nt, st, "receiver");
  if (blk < 0 || r < 0 || nt_kind(nt, r) != NK_ArrayNode) return -1;
  int n = 0; *el = nt_arr(nt, r, "elements", &n);
  return n;
}
/* The names the visibility words of the class bodies spell, each opening of a class together: NULL where a word's
   argument is no literal. A bare word is asked of the body it stands in (dmu_bare_ahead). */
typedef struct { const char *cls, *name; } DmuVis;
typedef struct { DmuVis *v; int n, cap; } DmuVisList;
static const char *dmu_vis_class(const NodeTable *nt, int node) {
  const char *k = class_def_name(nt, node), *seg;
  if (!k) return "";
  seg = strrchr(k, ':');
  return seg ? seg + 1 : k;
}
/* The argument a visibility word's names start at, -1 for any other call (`send(:private, :b)`: the word is the
   first argument, which may be computed) */
static int dmu_vis_from(const NodeTable *nt, int node) {
  if (nt_kind(nt, node) != NK_CallNode) return -1;
  const char *m = nt_str(nt, node, "name");
  int r = nt_ref(nt, node, "receiver"), an = 0;
  if (!m || (r >= 0 && nt_kind(nt, r) != NK_SelfNode && !nt_is_const_ref_kind(nt_kind(nt, r)))) return -1;
  if (sp_streq(m, "send") || sp_streq(m, "__send__") || sp_streq(m, "public_send")) {
    const int *av = nt_call_args(nt, node, &an);
    const char *w = an > 0 ? an_literal_name(nt, av[0]) : NULL;
    return an > 0 && (!w || dmu_visibility_word(w)) ? 1 : -1;
  }
  return dmu_visibility_word(m) ? 0 : -1;
}
static void dmu_vis_gather(const NodeTable *nt, int node, const char *cls, DmuVisList *out) {
  if (node < 0 || nt_is_class_or_mod_kind(nt_kind(nt, node))) return;
  int from = dmu_vis_from(nt, node), an = 0;
  if (from >= 0) {
    const int *av = nt_call_args(nt, node, &an);
    for (int a = from; a < an; a++) {
      SP_VEC_ENSURE(out->v, out->cap, out->n + 1, 16);
      out->v[out->n].cls = cls;
      out->v[out->n++].name = nt_kind(nt, av[a]) == NK_DefNode ? nt_str(nt, av[a], "name") : an_literal_name(nt, av[a]);
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) dmu_vis_gather(nt, ch, cls, out);
}
static int dmu_vis_cmp(const void *a, const void *b) {
  const DmuVis *x = a, *y = b;
  int d = strcmp(x->cls, y->cls);
  return d ? d : strcmp(x->name ? x->name : "", y->name ? y->name : "");
}
static void dmu_vis_build(const NodeTable *nt, DmuVisList *out) {
  for (int id = 0; id < nt->count; id++)
    if (class_def_opens_frame(nt, id)) dmu_vis_gather(nt, class_def_body(nt, id), dmu_vis_class(nt, id), out);
  if (out->n > 1) qsort(out->v, (size_t)out->n, sizeof *out->v, dmu_vis_cmp);
}
/* May a word of class cls name `name` (any name, for NULL)? */
static int dmu_vis_names(const DmuVisList *w, const char *cls, const char *name) {
  int lo = 0, hi = w->n;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (strcmp(w->v[mid].cls, cls) < 0) lo = mid + 1;
    else hi = mid;
  }
  if (lo >= w->n || !sp_streq(w->v[lo].cls, cls)) return 0;
  if (!name || !w->v[lo].name) return 1;   /* (a word of no literal sorts first) */
  DmuVis key = { cls, name };
  return bsearch(&key, w->v, (size_t)w->n, sizeof *w->v, dmu_vis_cmp) != NULL;
}
/* May a word of class cls name a method loop `node` defines? el and ne are the elements of the loop node stands
   in, var its variable; *defines counts the definers met */
static int dmu_loop_named(const NodeTable *nt, int node, const DmuVisList *w, const char *cls, const int *el, int ne,
                          const char *var, int *defines) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode) { ++*defines; return dmu_vis_names(w, cls, nt_str(nt, node, "name")); }
  if (k == NK_CallNode) {
    const char *m = nt_str(nt, node, "name");
    if (m && is_define_method_name(m)) {
      int an = 0;
      const int *av = nt_call_args(nt, node, &an);
      const char *name = an > 0 ? an_literal_name(nt, av[0]) : NULL;
      const char *read = an > 0 && nt_kind(nt, av[0]) == NK_LocalVariableReadNode ? nt_str(nt, av[0], "name") : NULL;
      ++*defines;
      if (name || !read || !var || ne <= 0 || !sp_streq(read, var)) return dmu_vis_names(w, cls, name);
      for (int e = 0; e < ne; e++)
        if (dmu_vis_names(w, cls, an_literal_name(nt, el[e]))) return 1;
      return 0;
    }
    int blk = nt_ref(nt, node, "block"), r = nt_ref(nt, node, "receiver");
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode) {
      int bp = nt_ref(nt, blk, "parameters");
      int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
      int rn = 0; const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
      var = rn == 1 ? nt_str(nt, rq[0], "name") : NULL;
      ne = r >= 0 && nt_kind(nt, r) == NK_ArrayNode ? (el = nt_arr(nt, r, "elements", &ne), ne) : -1;
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (dmu_loop_named(nt, ch, w, cls, el, ne, var, defines)) return 1;
  return 0;
}
/* Does a bare word of the body stand ahead of (or in) one of the loops marked? */
static int dmu_bare_ahead(const NodeTable *nt, int node, const int *loops, int nloops, int *bare) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode) return 0;
  int from = dmu_vis_from(nt, node), an = 0;
  if (from >= 0) {
    nt_call_args(nt, node, &an);
    if (an <= from) *bare = 1;
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); )
    if (dmu_bare_ahead(nt, ch, loops, nloops, bare)) return 1;
  for (int i = 0; *bare && i < nloops; i++)
    if (loops[i] == node) return 1;
  return 0;
}
/* Can something of class frame `id` set the visibility of a method a loop in one of its branches (lists but the
   first) defines? Those loops stay as written then. */
static int dmu_branch_visibility(const NodeTable *nt, int id, const int *lists, int nlists, const DmuVisList *w) {
  const char *cls = dmu_vis_class(nt, id);
  if (nt_kind(nt, id) == NK_SingletonClassNode) return 1;
  int *loops = NULL, nloops = 0, kept = 0;
  for (int l = 1; l < nlists && !kept; l++) {
    int n = 0; const int *st = nt_arr(nt, lists[l], "body", &n);
    for (int i = 0; i < n && !kept; i++) {
      int blk = nt_kind(nt, st[i]) == NK_CallNode ? nt_ref(nt, st[i], "block") : -1;
      if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) continue;
      int defines = 0;
      xc_push(&loops, &nloops, st[i]);
      kept = dmu_loop_named(nt, st[i], w, cls, NULL, -1, NULL, &defines) || (!defines && dmu_vis_names(w, cls, NULL));
    }
  }
  int bare = 0;
  if (nloops && !kept) kept = dmu_bare_ahead(nt, class_def_body(nt, id), loops, nloops, &bare);
  free(loops);
  return kept;
}
/* Does the loop's body choose what it defines (a condition outside the define_methods' blocks)? A copy in a
   branch of the class body would not keep the choice, so such a loop stays as written. */
static int dmu_chooses(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_IfNode || k == NK_UnlessNode || k == NK_CaseNode || k == NK_AndNode || k == NK_OrNode ||
      k == NK_WhileNode || k == NK_UntilNode) return 1;
  if (k == NK_BlockNode) return 0;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) if (dmu_chooses(nt, ch)) return 1;
  return 0;
}

/* A copy of the loop's body stands one block out: a local outside the loop's block, nest the blocks between, is one
   scope nearer */
static void dmu_lift_locals(NodeTable *nt, int node, int nest) {
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_DefNode || nt_is_class_or_mod_kind(k)) return;
  if (k == NK_LocalVariableReadNode || nt_is_lvar_write_kind(k)) {
    int d = (int)nt_int(nt, node, "depth", 0);
    if (d > nest) nt_node_set_int(nt, node, "depth", d - 1);
  }
  int in = nest + (nt_is_block_kind(k));
  for (int j = 0; j < nt_num_refs(nt, node); j++) dmu_lift_locals(nt, nt_ref_at(nt, node, j), in);
  for (int j = 0; j < nt_num_arrs(nt, node); j++) {
    int an = 0; nt_arr_at(nt, node, j, &an);
    for (int m = 0; m < an; m++) dmu_lift_locals(nt, nt_arr_at(nt, node, j, &an)[m], in);
  }
}
enum { DMU_KEYS = 1, DMU_VALUES = 2 };
/* dmu_entry_lits for a loop over one side of a Hash (dmu_hash_side): its one variable is the key or the value */
static int dmu_side_lits(const NodeTable *nt, int hash, int side, const int *el, int en, int e, int *lits) {
  int ok = dmu_entry_lits(nt, hash, el, en, e, lits);
  if (ok && side == DMU_VALUES) lits[0] = lits[1];
  return ok;
}
/* A loop over one side of a Hash: DMU_KEYS for `T.each_key { |k| }` and `T.keys.each { |k| }`, DMU_VALUES for each_value
   and values.each, else 0. *r: the Hash, T */
static int dmu_hash_side(const NodeTable *nt, const char *nm, int *r) {
  if (sp_streq(nm, "each_key")) return DMU_KEYS;
  if (sp_streq(nm, "each_value")) return DMU_VALUES;
  const char *rn = sp_streq(nm, "each") && *r >= 0 && nt_kind(nt, *r) == NK_CallNode ? nt_str(nt, *r, "name") : NULL;
  int side = !rn ? 0 : sp_streq(rn, "keys") ? DMU_KEYS : sp_streq(rn, "values") ? DMU_VALUES : 0;
  if (!side || nt_ref(nt, *r, "arguments") >= 0 || nt_ref(nt, *r, "block") >= 0 || nt_ref(nt, *r, "receiver") < 0 || nt_safe_nav(nt, *r)) return 0;
  *r = nt_ref(nt, *r, "receiver");
  return side;
}
/* A loop over a list its receiver computes (`STATES.values.flat_map(&:keys).uniq.each { |ev| .. }`): the constants it reads
   are resolved as a table's own, and what one holds must be what its write gave it when the loop runs. */
typedef struct { Compiler *c; DmuConsts *dc; DmuWide *wx; const ANameHash *wn; const int *wv, *recv_of; int n0, body, st, blk, strs; } DmuList;   /* strs: one of them holds a String that is not frozen */
/* The levels of objects in v that may change, v's own aside: 0 for a leaf, one more for each Array or Hash, and for a String
   that is not frozen */
static int dmu_levels(Mv v) {
  if (v.k == MV_STR) return !v.frozen;
  if (v.k != MV_ARR && v.k != MV_HASH) return 0;
  int d = 0;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) { int x = dmu_levels(v.a[i]); if (x > d) d = x; }
  return d + 1;
}
/* Does node id run after the loop st has its list (in the loop, or in a later statement of the body)? */
static int dmu_after_list(const NodeTable *nt, const int *par, int body, int st, int id) {
  while (id >= 0 && id != st && par[id] != body) id = par[id];
  return id >= 0 && (id == st || dmu_stmt_index(nt, body, id) > dmu_stmt_index(nt, body, st));
}
/* Is an Array among the objects `down` levels below v? */
static int dmu_array_at(Mv v, int down) {
  if (v.k != MV_ARR && v.k != MV_HASH) return 0;
  if (!down) return v.k == MV_ARR;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) if (dmu_array_at(v.a[i], down - 1)) return 1;
  return 0;
}
/* Is node id a literal whose `==`, `eql?` and `hash` are the core's: a scalar, a String, an Array of those? */
static int dmu_core_equality(const NodeTable *nt, int id) {
  NodeKind k = nt_kind(nt, id);
  if (k == NK_ArrayNode) {
    int n = 0;
    const int *e = nt_arr(nt, id, "elements", &n);
    for (int i = 0; i < n; i++) if (!dmu_core_equality(nt, e[i])) return 0;
    return 1;
  }
  return k == NK_SymbolNode || k == NK_StringNode || k == NK_IntegerNode || k == NK_FloatNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode;
}
/* Does the program redefine the equality of a core class a literal may be of? */
static int dmu_equality_redefined(const NodeTable *nt) {
  static const char *const on[] = { "Array", "Hash", "String", "Symbol", "Integer", "Float", "NilClass", "TrueClass", "FalseClass", NULL };
  static const char *const eq[] = { "==", "eql?", "hash", NULL };
  for (int i = 0; on[i]; i++)
    for (int j = 0; eq[j]; j++) if (core_method_redefined(nt, on[i], eq[j])) return 1;
  return 0;
}
/* Does v hold a String that is not frozen? */
static int dmu_loose_str(Mv v) {
  if (v.k == MV_STR) return !v.frozen;
  for (int i = 0; (v.k == MV_ARR || v.k == MV_HASH) && i < (v.k == MV_HASH ? 2 : 1) * v.n; i++) if (dmu_loose_str(v.a[i])) return 1;
  return 0;
}
/* Has a Hash in v an Array or a Hash for a key? */
static int dmu_box_keys(Mv v) {
  if (v.k != MV_ARR && v.k != MV_HASH) return 0;
  for (int i = 0; i < (v.k == MV_HASH ? 2 : 1) * v.n; i++)
    if (dmu_box_keys(v.a[i]) || (v.k == MV_HASH && i % 2 == 0 && (v.a[i].k == MV_ARR || v.a[i].k == MV_HASH))) return 1;
  return 0;
}
/* Does the use of node id, which holds v, hand none of its objects on: a reader that answers none, or an element's
   read whose answer is used so? `a[i]` of an Array is an element for a literal index alone: a Range answers an Array */
static int dmu_use_keeps(const NodeTable *nt, DmuConsts *x, const int *par, int id, Mv v) {
  int all = dmu_levels(v), levels = all;
  static const char *const NONE[] = { "key?", "has_key?", "include?", "member?", "size", "length", "empty?", "keys", NULL };
  for (; levels > 0; levels--) {
    id = dmu_receiver_call(nt, par, id);
    const char *nm = id >= 0 && nt_ref(nt, id, "block") < 0 ? nt_str(nt, id, "name") : NULL;
    if (!nm || core_method_redefined(nt, "Array", nm) || core_method_redefined(nt, "Hash", nm) || core_method_redefined(nt, "String", nm)) return 0;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    /* (a search gives the elements to the `==` of what it looks for, a Hash its keys to the `eql?`, which may be the program's) */
    int box_keys = dmu_box_keys(v);
    for (int i = 0; i < an; i++)
      if (nt_kind(nt, av[i]) == NK_SplatNode ||
          (((levels > 1 && str_in(nm, (const char *const[]){ "include?", "member?", NULL })) || box_keys) &&
           (!dmu_core_equality(nt, av[i]) || dmu_equality_redefined(nt)))) return 0;
    if (str_in(nm, NONE)) return 1;
    if (sp_streq(nm, "dig")) levels -= an - 1;
    else if (an != 1 || !(sp_streq(nm, "[]") || sp_streq(nm, "fetch"))) return 0;
    else if (sp_streq(nm, "[]") && nt_kind(nt, av[0]) != NK_IntegerNode && dmu_array_at(v, all - levels)) return 0;
  }
  return 1;
}
/* (CtEnv.self_const) the value constant read `node` names where the loop runs */
static int dmu_list_const(void *host, int node, Mv *out) {
  DmuList *l = host;
  const NodeTable *nt = l->c->nt;
  const char *cn = nt_kind(nt, node) == NK_ConstantReadNode ? nt_str(nt, node, "name") : NULL;
  int wi = cn ? anh_find(l->wn, cn) : -1, w = wi >= 0 ? l->wv[wi] : cn ? dmu_wide_const(l->c, l->wx, node) : -1;
  if (w < 0 || nt_kind(nt, w) != NK_ConstantWriteNode) return 0;
  const int *par = comp_parent_map(l->c);
  Mv v;
  if (!ct_pure_value(nt, par, nt_ref(nt, w, "value"), NULL, NULL, &v)) return 0;
  const char *own = wi >= 0 ? dmu_frame_name(nt, par[l->body]) : NULL;
  int box = v.k == MV_ARR || v.k == MV_HASH, fixed = !mv_holds_mutable(v) && (box ? v.frozen : v.k != MV_STR || v.frozen);
  if (!box || !dmu_const_settled(nt, l->dc, l->recv_of, l->n0, wi >= 0 ? l->body : par[w], cn, w, node, v.frozen, par, l->blk, own)) return 0;
  if (!fixed) {
    /* (the objects it holds: no other read of it that may run ahead of the loop hands one on) */
    if (dmu_const_reflected(nt, cn, par, l->blk, own, 0)) return 0;
    NT_FOREACH_KIND(nt, NK_ConstantPathNode, id) { const char *pn = nt_str(nt, id, "name"); if (pn && sp_streq(pn, cn)) return 0; }
    NT_FOREACH_KIND(nt, NK_ConstantReadNode, id) {
      const char *pn = nt_str(nt, id, "name");
      if (id != node && pn && sp_streq(pn, cn) && par[id] >= 0 && !dmu_after_list(nt, par, l->body, l->st, id) &&
          !dmu_use_keeps(nt, l->dc, par, id, v)) return 0;
    }
  }
  l->strs |= dmu_loose_str(v);
  *out = v;
  return 1;
}
/* May a read of a Hash hand its key to a block of the program's: a `Hash.new { |h, k| }`, a default_proc? */
static int dmu_hash_default_runs(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *nm = nt_str(nt, id, "name");
    if (!nm || nt_int(nt, id, "node_bi", 0)) continue;
    if (sp_streq(nm, "default_proc=") || (sp_streq(nm, "new") && nt_ref(nt, id, "block") >= 0 && nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, id, "receiver"))) &&
                                          sp_streq(nt_str(nt, nt_ref(nt, id, "receiver"), "name"), "Hash"))) return 1;
  }
  return 0;
}
/* Is node id a constant that the program writes as a Hash literal alone (`{..}`, `{..}.freeze`)? `X[n]` of another value may
   be a Proc's call, or a Method's */
static int dmu_hash_const(const NodeTable *nt, int id) {
  const char *nm = nt_kind(nt, id) == NK_ConstantReadNode ? nt_str(nt, id, "name") : NULL;
  int n = 0;
  for (int w = 0; nm && w < nt->count; w++) {
    NodeKind k = nt_kind(nt, w);
    const char *wn = k == NK_NONE || k == NK_ConstantReadNode || k == NK_CallNode ? NULL : nt_str(nt, w, "name");
    if (!wn || !sp_streq(wn, nm)) continue;
    int v = k == NK_ConstantWriteNode ? nt_ref(nt, w, "value") : -1;
    if (v >= 0 && nt_kind(nt, v) == NK_CallNode && nt_name_is(nt, v, SYM_FREEZE) && !core_method_redefined(nt, "Hash", "freeze")) v = nt_ref(nt, v, "receiver");
    if (v < 0 || nt_kind(nt, v) != NK_HashNode) return 0;
    n++;
  }
  return n > 0;
}
/* Does every read of the loop's variable nm under node only look at the String it holds, so that a copy of it in each
   place is as good: interpolated, the name a definition takes, the key of a read, the receiver of a reader? */
static int dmu_str_only_read(const NodeTable *nt, const int *par, int blk, const char *nm) {
  static const char *const on[] = { "to_sym", "intern", "==", "!=", "eql?", "size", "length", "empty?", "start_with?", "end_with?",
    "include?", "match?", "+", "upcase", "downcase", "capitalize", "sub", "gsub", "tr", "split", "delete_suffix", "delete_prefix",
    "chomp", "strip", "inspect", "hash", NULL };
  static const char *const given[] = { "define_method", "define_singleton_method", "attr_reader", "attr_writer", "attr_accessor",
    "const_set", "const_get", "send", "public_send", "__send__", "respond_to?", "instance_variable_get", "instance_variable_set",
    "instance_variable_defined?", "[]", "fetch", "key?", "has_key?", "include?", "member?", "==", "!=", "eql?", "puts", "print", NULL };
  NT_FOREACH_KIND(nt, NK_LocalVariableReadNode, v) {
    const char *vn = nt_str(nt, v, "name");
    if (!vn || !sp_streq(vn, nm) || !nt_subtree_contains(nt, blk, v)) continue;
    int p = par[v], up = p >= 0 ? par[p] : -1, an = 0;
    if (p >= 0 && nt_kind(nt, p) == NK_StatementsNode && up >= 0 && nt_kind(nt, up) == NK_EmbeddedStatementsNode) continue;
    if (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == v && str_in(nt_str(nt, p, "name"), on) &&
        !core_method_redefined(nt, "String", nt_str(nt, p, "name"))) continue;
    if (up >= 0 && nt_kind(nt, p) == NK_ArgumentsNode && nt_kind(nt, up) == NK_CallNode && str_in(nt_str(nt, up, "name"), given) &&
        nt_call_args(nt, up, &an)[0] == v && !prog_defines_method_named(nt, nt_str(nt, up, "name"))) {
      /* (`h.fetch(n) { |k| }` and a default block are given the String itself) */
      const char *un = nt_str(nt, up, "name");
      if (!(sp_streq(un, "fetch") && nt_ref(nt, up, "block") >= 0) && 
          !(sp_streq(un, "[]") && (!dmu_hash_const(nt, nt_ref(nt, up, "receiver")) || dmu_hash_default_runs(nt)))) continue;
    }
    return 0;
  }
  return 1;
}
/* May the program tell a String from a copy of it: does it call, on any receiver, a method that changes one in place or
   asks which object it is? */
static int dmu_strings_told_apart(const NodeTable *nt) {
  static const char *const names[] = { "<<", "concat", "replace", "insert", "prepend", "clear", "setbyte", "force_encoding",
    "encode!", "slice!", "squeeze!", "tr!", "tr_s!", "delete!", "sub!", "gsub!", "upcase!", "downcase!", "capitalize!", "swapcase!",
    "reverse!", "succ!", "next!", "chomp!", "chop!", "strip!", "lstrip!", "rstrip!", "delete_prefix!", "delete_suffix!",
    "unicode_normalize!", "scrub!", "append_as_bytes", "bytesplice", "equal?", "object_id", "__id__", "compare_by_identity", "frozen?", "freeze",
    "instance_variable_set", NULL };
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k == NK_NONE || nt_int(nt, id, "node_bi", 0)) continue;
    /* (`v <<= x`; `v[0] += x`, `v[0] ||= x`, `v[0], w = x`; `&:clear`) */
    const char *op = nt_str(nt, id, "binary_operator");
    if ((op && sp_streq(op, "<<")) || (k == NK_SymbolNode && nt_str(nt, id, "value") && str_in(nt_str(nt, id, "value"), names))) return 1;
    int iw = k == NK_IndexOperatorWriteNode || k == NK_IndexOrWriteNode || k == NK_IndexAndWriteNode || k == NK_IndexTargetNode;
    if (k != NK_CallNode && !iw) continue;
    const char *nm = iw ? "[]=" : nt_str(nt, id, "name");
    if (!nm) continue;
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    /* (a call by a name the run gives may be any) */
    if (sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send") || sp_streq(nm, "method") || sp_streq(nm, "public_method")) {
      NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NONE;
      const char *s = ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
      if (ak != NK_SymbolNode && (!s || str_in(s, names))) return 1;
    }
    /* (one writes into the String it is given: `pack(t, buffer: s)`, `read(n, s)`, `StringIO.new(s)`) */
    static const char *const fills[] = { "pack", "read", "readpartial", "sysread", "pread", "read_nonblock", "recv", NULL };
    if (an >= 2 && str_in(nm, fills)) return 1;
    if (an >= 1 && (sp_streq(nm, "new") || sp_streq(nm, "open")) && nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, id, "receiver"))) &&
        sp_streq(nt_str(nt, nt_ref(nt, id, "receiver"), "name"), "StringIO")) return 1;
    if (iw) { if (an != 1 || nt_kind(nt, av[0]) != NK_SymbolNode) return 1; continue; }
    if (sp_streq(nm, "[]=") ? (an != 2 || nt_kind(nt, av[0]) != NK_SymbolNode) : str_in(nm, names)) {
      /* (a constant's table that is frozen where it is written is no String) */
      NodeKind rk = nt_kind(nt, nt_ref(nt, id, "receiver"));
      if (sp_streq(nm, "freeze") && (rk == NK_HashNode || rk == NK_ArrayNode)) continue;
      return 1;
    }
  }
  return 0;
}
static int dmu_unroll_one(Compiler *c, DmuConsts *dc, DmuWide *wx, const ANameHash *wn, const int *wv, const int *recv_of, int n0, int body, int at, int st, int want, int *each_changed,
                          int **out, int *no) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (nt_kind(nt, st) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, st, "name");
  int windex = nm && sp_streq(nm, "each_with_index");   /* (an Array's: the entry and its index) */
  int blk = nt_ref(nt, st, "block"), r = nt_ref(nt, st, "receiver"), listed = r;
  int side = nm ? dmu_hash_side(nt, nm, &r) : 0;
  if (!nm || !(sp_streq(nm, "each") || sp_streq(nm, "each_pair") || windex || side) || nt_ref(nt, st, "arguments") >= 0) return 0;
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode || r < 0) return 0;
  int frozen = 0, tv = -1, run_shape = 0, tuple = 0, computed = 0, tbox[DMU_MAXV];
  int held = 0;   /* (some value of the Hash is read where the table holds it: dmu_value_read) */
  int dropped = dmu_dropped(c, st, 0);   /* (the loop's value, the table, thrown away) */
  if (side && !dropped) return 0;
  const char *tcn = NULL;   /* (the table's constant, when a constant holds it) */
  if (nt_kind(nt, r) == NK_ConstantReadNode || nt_kind(nt, r) == NK_ConstantPathNode) {
    const char *cn = nt_str(nt, r, "name");
    int wi = cn && nt_kind(nt, r) == NK_ConstantReadNode ? anh_find(wn, cn) : -1;   /* (the last write of the name ahead of st) */
    int w = wi >= 0 ? wv[wi] : -1, wbody = body;
    if (w < 0) {
      /* some other body's or file's constant (dmu_wide_const), asked of a
         loop that defines or sets something only */
      if (!cn || dmu_defines(nt, nt_ref(nt, blk, "body"), want) <= 0) return 0;
      w = dmu_wide_const(c, wx, r);
      if (w < 0) return 0;
      wbody = comp_parent_map(c)[w];
    }
    run_shape = wi >= 0 && nt_kind(nt, nt_ref(nt, w, "value")) == NK_HashNode;
    tv = dmu_table_literal_ex(nt, nt_ref(nt, w, "value"), &frozen, side == DMU_KEYS);
    /* (a Hash of other values too, `{path: %w[. lib]}`, which the copies read where the table holds them: a
       constant of this body, so the name means it in a method's body too, and a loop that sets no constant) */
    if (tv < 0 && wi >= 0 && (want & DMU_DEFINES) && dmu_defines(nt, nt_ref(nt, blk, "body"), want & ~DMU_CONST_SETS) > 0 &&
        dmu_defines(nt, nt_ref(nt, blk, "body"), DMU_CONST_SETS) == 0 && !core_method_redefined(nt, "Hash", "[]")) {
      tv = dmu_table_literal_ex(nt, nt_ref(nt, w, "value"), &frozen, 1);
      held = tv >= 0;
    }
    const char *own = wi >= 0 ? dmu_frame_name(nt, comp_parent_map(c)[body]) : NULL;
    if (tv < 0 && side) return 0;
    if (tv < 0) {
      /* (a table of tuples, `T = [[:a, :string, {default: 1}], ..]`, or one
         written as an expression of such, `[[..]] + BASE`: read elsewhere
         only as dmu_tuple_read_ok takes) */
      int *tl = NULL, ntl = 0, nstr = 0, *ops = NULL, nops = 0;
      tuple = -1;
      for (int p = 0; p < DMU_MAXV; p++) tbox[p] = 0;
      /* (a fold only where this loop alone reads the tuple, at the class
         body's level: dmu_names_nested) */
      int fold = dropped && dmu_const_read_only_at(nt, cn, r);
      if (fold) {
        int bp0 = nt_ref(nt, blk, "parameters");
        int ps0 = bp0 >= 0 && nt_kind(nt, bp0) == NK_BlockParametersNode ? nt_ref(nt, bp0, "parameters") : -1;
        int pn0 = 0; const int *pr0 = ps0 >= 0 ? nt_arr(nt, ps0, "requireds", &pn0) : NULL;
        const char *pnames[DMU_MAXV]; int pk = 0;
        for (int i = 0; i < pn0 && pk < DMU_MAXV; i++) { const char *x = nt_str(nt, pr0[i], "name"); if (x) pnames[pk++] = x; }
        int bb0 = nt_ref(nt, blk, "body");
        int bn0 = 0; const int *bs0 = bb0 >= 0 && nt_kind(nt, bb0) == NK_StatementsNode ? nt_arr(nt, bb0, "body", &bn0) : NULL;
        for (int i = 0; fold && i < bn0; i++) if (dmu_names_nested(nt, bs0[i], pnames, pk, 0)) fold = 0;
        /* (each variable read once: two reads, two copies of the folded Array,
           where CRuby's are one) */
        for (int i = 0; fold && i < pk; i++) if (dmu_name_reads(nt, bb0, pnames[i]) > 1) fold = 0;
      }
      int ok = dmu_tuple_expr(c, dc, wx, recv_of, n0, nt_ref(nt, w, "value"), fold, 0,
                              &tuple, tbox, &nstr, &tl, &ntl, &ops, &nops) &&
               dmu_tuple_const_ok(c, dc, wx, recv_of, n0, cn, w, r, tuple, tbox, nstr, 0, blk, own) &&
               /* (read elsewhere too: this loop's value, the table, is thrown away) */
               (dmu_const_read_only_at(nt, cn, r) || dropped);
      /* each constant the expression reads, as the table's own is asked (its
         read here, an operand of `+`, asked again through this constant) */
      for (int i = 0; ok && i + 1 < nops; i += 2)
        ok = dmu_tuple_const_ok(c, dc, wx, recv_of, n0, nt_str(nt, ops[i + 1], "name"), ops[i], -1, tuple, tbox, nstr, 1, -1, NULL);
      free(ops);
      if (!ok) { free(tl); return 0; }
      tv = nt_new_node(nt, "ArrayNode");
      nt_node_set_arr(nt, tv, "elements", tl, ntl);
      free(tl);
      comp_grow_node_arrays(c);
      tcn = cn;
    }
    else {
    if (!dmu_const_settled(nt, dc, recv_of, n0, wbody, cn, w, r, frozen, comp_parent_map(c), blk, own)) return 0;
    /* (the copies read an entry each time they run, so none may come to hold another object) */
    if (held && !frozen && (!dropped || dmu_table_handed_on(c, dc, cn, r))) return 0;
    if (!held && !frozen && dmu_table_answer_stored(c, dc, cn, r)) return 0;   /* (they are of the literal's entries) */
    tcn = cn;
    if (wi < 0 && !frozen)   /* (a path's read of the table may change it) */
      NT_FOREACH_KIND(nt, NK_ConstantPathNode, id) { const char *pn = nt_str(nt, id, "name"); if (id != r && pn && sp_streq(pn, cn)) return 0; }
    }
  }
  else {
    /* (written here, its values run ahead of the loop: literals only) */
    tv = dmu_table_literal(nt, r, &frozen);
    if (tv < 0 && !side) tv = dmu_tuple_table(nt, r, &tuple, tbox);
    NodeKind lk = nt_kind(nt, listed);
    if (tv < 0 && dropped && (lk == NK_CallNode || lk == NK_ParenthesesNode) && (sp_streq(nm, "each") || windex) &&
        dmu_defines(nt, nt_ref(nt, blk, "body"), want) > 0) {
      DmuList l = { c, dc, wx, wn, wv, recv_of, n0, body, st, blk, 0 };
      tv = ct_pure_list(nt, comp_parent_map(c), listed, dmu_list_const, &l);
      comp_grow_node_arrays(c);
      tuple = side = 0;
      /* (a String the list makes, `map(&:to_s)`, is one object that all reads share) */
      int en = 0;
      const int *ev = tv >= 0 ? nt_arr(nt, tv, "elements", &en) : NULL;
      int made = 0;
      for (int i = 0; i < en; i++) made |= nt_kind(nt, ev[i]) == NK_StringNode && !nt_int(nt, ev[i], "fzl", 0);
      int vp = nt_ref(nt, nt_ref(nt, blk, "parameters"), "parameters"), vn = 0;
      const int *vq = vp >= 0 ? nt_arr(nt, vp, "requireds", &vn) : NULL;
      /* (one a constant holds as well may change there after the loop) */
      if (made && vn && dmu_strings_told_apart(nt) && (l.strs || !dmu_str_only_read(nt, comp_parent_map(c), nt_ref(nt, blk, "body"), nt_str(nt, vq[0], "name")))) return 0;
      computed = tv >= 0;
    }
  }
  if (tv < 0) return 0;
  int hash = nt_kind(nt, tv) == NK_HashNode;
  if (tuple && (windex || sp_streq(nm, "each_pair"))) return 0;
  if (!hash && sp_streq(nm, "each_pair")) return 0;
  if (hash && windex) return 0;
  if (side && !hash) return 0;
  /* the block's variables: required ones only, one for an Array's entry,
     the key and the value for a Hash's, one for each place of a tuple's */
  int bp = nt_ref(nt, blk, "parameters");
  int ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1;
  if (bp >= 0 && nt_kind(nt, bp) != NK_BlockParametersNode) return 0;
  int rn = 0; const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  static const char *const OTHER[] = { "optionals", "posts", "keywords", NULL };
  for (int i = 0; ps >= 0 && OTHER[i]; i++) { int n = 0; (void)nt_arr(nt, ps, OTHER[i], &n); if (n) return 0; }
  if (ps >= 0 && (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0)) return 0;
  if (rn != (side ? 1 : hash || windex ? 2 : tuple ? tuple : 1)) return 0;
  const char *names[DMU_MAXV];
  for (int i = 0; i < rn; i++) {
    if (nt_kind(nt, rq[i]) != NK_RequiredParameterNode || !(names[i] = nt_str(nt, rq[i], "name"))) return 0;
  }
  int bbody = nt_ref(nt, blk, "body");
  if (bbody < 0 || nt_kind(nt, bbody) != NK_StatementsNode) return 0;
  int sclass = nt_kind(nt, comp_parent_map(c)[body]) == NK_SingletonClassNode;
  if (dmu_defines(nt, bbody, want) <= 0 || dmu_blocked(nt, bbody, names, rn, 0)) return 0;
  DmuOwn own_l;
  if (!dmu_own_locals(nt, bbody, &own_l)) return 0;
  /* (a `class << self` body: its define_methods alone) */
  if (sclass && (dmu_defines(nt, bbody, DMU_DEFINES) <= 0 || dmu_defines(nt, bbody, DMU_CONST_SETS) > 0)) return 0;
  /* a tuple's Array or Hash, copied to each read, is handed on only as a
     splat, a copy of its own, as CRuby's read would be */
  /* (a splat of a Hash calls its to_a, of a keyword splat its to_hash: one
     the program defines again may change the Hash each copy holds apart) */
  int conv = tuple && (core_method_redefined(nt, "Hash", "to_a") || core_method_redefined(nt, "Hash", "to_hash") ||
                       core_method_redefined(nt, "Array", "to_a") || core_method_redefined(nt, "Array", "to_hash"));
  for (int p = 0; tuple && p < rn; p++) if (tbox[p] && (conv || !dmu_splat_only(nt, bbody, names[p], 0))) return 0;
  /* a loop of the compile-time run's shape that sets a constant is the
     run's, taken or refused there */
  int sets = dmu_defines(nt, bbody, DMU_CONST_SETS) > 0;
  if (sets && run_shape) return 0;
  /* for its const_sets alone: only a block closed over the entry */
  if (dmu_defines(nt, bbody, want & DMU_DEFINES) <= 0 && !dmu_closed(nt, bbody, names, rn)) return 0;
  /* the table's each must be the builtin one */
  int ci = hash * 2 + (sp_streq(nm, "each_pair") || windex ? 1 : 0);   /* (1: an Array's each_with_index) */
  if (each_changed[ci] < 0)
    each_changed[ci] = windex ? dmu_each_with_index_changed(nt) || ct_table_each_changed(nt, comp_parent_map(c), nt->count, "Array", "each")
                              : ct_table_each_changed(nt, comp_parent_map(c), nt->count, hash ? "Hash" : "Array", nm);
  if (each_changed[ci]) return 0;
  /* (each_key's own, or keys and the each of the Array it answers) */
  if (side && (ct_table_each_changed(nt, comp_parent_map(c), nt->count, "Hash", listed == r ? nm : nt_str(nt, listed, "name")) ||
               (listed != r && ct_table_each_changed(nt, comp_parent_map(c), nt->count, "Array", "each")))) return 0;
  /* (a nested Array or Hash a tuple's Hash holds is read where the
     table is: a constant's, dmu_tuple_table) */
  int deep = 0;
  for (int p = 0; tuple > 0 && p < tuple; p++) deep |= tbox[p] & 2;
  if (deep && nt_kind(nt, r) != NK_ConstantReadNode && nt_kind(nt, r) != NK_ConstantPathNode) return 0;
  /* (through the builtin Array#[] and Hash#[], which the loop's `each`
     never calls: one the program defines again may answer otherwise) */
  if (deep && (core_method_redefined(nt, "Array", "[]") || core_method_redefined(nt, "Hash", "[]"))) return 0;
  /* ...where the loop ran, the body's own statements reading it: not a
     block, def or loop of its own, which may run later, when the name may
     reach another constant (a `TP` the class defines after the loop) */
  if (deep) {
    const char *dn[DMU_MAXV]; int nd = 0;
    for (int p = 0; p < rn; p++) if (tbox[p] & 2) dn[nd++] = names[p];
    int sn = 0; const int *ss = nt_arr(nt, bbody, "body", &sn);
    for (int i = 0; i < sn; i++) if (dmu_names_nested(nt, ss[i], dn, nd, 0)) return 0;
  }
  int en = 0; const int *el0 = nt_arr(nt, tv, "elements", &en);
  int *el = sp_xmalloc(sizeof(int) * (size_t)(en > 0 ? en : 1));
  if (en > 0) memcpy(el, el0, sizeof(int) * (size_t)en);
  int live[DMU_MAXV];
  for (int i = 0; i < DMU_MAXV; i++) live[i] = 1;
  /* a loop that sets constants: every name a literal once the variables
     are the entry's, and none a constant the program gives a value
     elsewhere, else the loop stays as written */
  if (sets) {
    /* a variable that names a constant is read, never called on: a call
       may change the entry (`n << "x"`), and the name with it */
    int nameof[DMU_MAXV] = { 0 };
    dmu_name_vars(nt, bbody, names, rn, nameof, 0);
    if (dmu_name_var_receiver(nt, bbody, names, nameof, rn)) { free(el); return 0; }
    char **cn = NULL; int ncn = 0, ok = 1;
    for (int e = 0; e < en && ok; e++) {
      int lits[DMU_MAXV];
      if (windex) lits[1] = dmu_index_lit(c, st, e);
      if (dmu_side_lits(nt, tuple ? -1 : hash, side, el, en, e, lits)) ok = dmu_const_set_names(c, bbody, names, lits, rn, live, &cn, &ncn);
    }
    if (ok) ok = !ct_loop_consts_given_elsewhere(nt, comp_parent_map(c), nt->count, st, (const char *const *)cn, ncn);
    for (int i = 0; ok && tcn && i < ncn; i++) if (sp_streq(cn[i], tcn)) ok = 0;   /* (the table's own name) */
    for (int i = 0; i < ncn; i++) free(cn[i]);
    free(cn);
    if (!ok) { free(el); return 0; }
  }
  /* a name made of an own local must be a literal for each entry */
  for (int e = 0; own_l.n && e < en; e++) {
    int lits[DMU_MAXV];
    if (windex) lits[1] = dmu_index_lit(c, st, e);
    if (!dmu_side_lits(nt, tuple ? -1 : hash, side, el, en, e, lits)) { free(el); return 0; }
    int at_v = side ? 0 : 1, was = held ? lits[at_v] : -1;
    if (held) lits[at_v] = dmu_value_read(c, r, nt_ref(nt, el[e], "key"), was);
    int copy = nt_clone_subtree(nt, bbody);
    dmu_subst(nt, copy, names, lits, rn, live);
    comp_grow_node_arrays(c);
    int ok = dmu_own_names(c, copy, &own_l);
    nt_subtree_blank(nt, copy);
    if (held && lits[at_v] != was) nt_subtree_blank(nt, lits[at_v]);
    if (!ok) { free(el); return 0; }
  }
  for (int e = 0; e < en; e++) {
    int lits[DMU_MAXV];
    if (!dmu_side_lits(nt, tuple ? -1 : hash, side, el, en, e, lits)) continue;
    if (windex && (lits[1] = dmu_index_lit(c, st, e)) < 0) continue;
    int made[DMU_MAXV], nmade = 0;
    for (int p = 0; deep && p < rn; p++)
      if ((tbox[p] & 2) && nt_kind(nt, lits[p]) == NK_HashNode) lits[p] = made[nmade++] = dmu_place_hash(c, r, e, p, lits[p]);
    if (held) {
      int at_v = side ? 0 : 1, rd = dmu_value_read(c, r, nt_ref(nt, el[e], "key"), lits[at_v]);
      if (rd != lits[at_v]) lits[at_v] = made[nmade++] = rd;
    }
    int copy = nt_clone_subtree(nt, bbody);
    comp_grow_node_arrays(c);
    dmu_subst(nt, copy, names, lits, rn, live);
    comp_grow_node_arrays(c);
    /* (the Hashes and reads the copy read: no root reaches them, nor should a walk by id) */
    for (int m = 0; m < nmade; m++) nt_subtree_blank(nt, made[m]);
    if (tuple) dmu_inline_kwsplats(nt, copy);
    if (own_l.n) {
      char pfx[96];
      snprintf(pfx, sizeof pfx, "__dmu_%s_%d_", comp_node_tag(c, st), e);
      dmu_own_names(c, copy, &own_l);
      dmu_own_rename(nt, copy, &own_l, pfx);
    }
    dmu_fold_names(c, copy);
    dmu_lift_locals(nt, copy, 0);
    int cn = 0; const int *cs = nt_arr(nt, copy, "body", &cn);
    for (int m = 0; m < cn; m++) xc_push(out, no, cs[m]);
    /* the statements are the class body's now: the copy, which no root
       reaches, lets go of them, or a parent map would still name it their
       parent and a row below would not see them in the body */
    nt_node_set_arr(nt, copy, "body", NULL, 0);
  }
  free(el);
  /* the loop's value: the table (a computed list, whose value nothing takes, has been worked out: run again behind the
     copies, it would read what they changed) */
  if (computed) nt_subtree_blank(nt, r);
  else {
    xc_push(out, no, r);
    nt_node_set_int(nt, r, "dmu_loop_value", dropped ? 1 : 2);
  }
  /* the block leaves the program: a pass that walks the table by id must
     not read its definers or locals as the program's */
  nt_subtree_blank(nt, blk);
  /* (the block may have held the only mention of a hook: the next ask looks again) */
  if (dmu_runs_code == 1) dmu_runs_code = -1;
  return 1;
}
static int dmu_unroll_loops_run(Compiler *c, int want);
static int dmu_unroll_loops(Compiler *c, int want) {
  Compiler *was = sce_enter(c);
  int r = dmu_unroll_loops_run(c, want);
  g_sce_c = was;
  return r;
}
/* Is id a `class << self` whose self is a class or module, or main: in a
   class body or in a `def self.m`? In an instance method or a block, self
   may be any object. */
static int dmu_class_self(const NodeTable *nt, const int *par, int id) {
  if (nt_kind(nt, id) != NK_SingletonClassNode) return 0;
  int e = nt_ref(nt, id, "expression");
  if (e < 0 || nt_kind(nt, e) != NK_SelfNode) return 0;
  for (int from = id, q = par[id]; q >= 0; from = q, q = par[q]) {
    NodeKind k = nt_kind(nt, q);
    if (nt_is_class_or_mod_kind(k)) return 1;
    if (k == NK_SingletonClassNode) return 0;   /* (the singleton class's own) */
    if (k == NK_DefNode) return nt_ref(nt, q, "receiver") >= 0 && nt_kind(nt, nt_ref(nt, q, "receiver")) == NK_SelfNode;
    if (nt_is_block_kind(k)) {
      int def = par[q] >= 0 ? par[par[q]] : -1;   /* (`K = Class.new do .. end`) */
      return def >= 0 && class_def_opens_frame(nt, def) && class_def_body(nt, def) == from;
    }
  }
  return 1;
}
/* Does node, or anything under it, read or write a constant? */
static int dmu_mentions_const(const NodeTable *nt, int node) {
  if (node < 0) return 0;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_ConstantReadNode || k == NK_ConstantPathNode || dmu_const_ref_name(nt, node)) return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) if (dmu_mentions_const(nt, ch)) return 1;
  return 0;
}
/* May loop st be unrolled in the round that has unrolled another of its
   body? Its table is written in place, so it asks nothing of the
   constants; or it is a constant's and the copies made so far name none,
   so what the round knows of the constants still holds. */
static int dmu_stands_alone(const NodeTable *nt, int st, int named) {
  if (nt_kind(nt, st) != NK_CallNode) return 0;
  int r = nt_ref(nt, st, "receiver");
  if (r < 0) return 0;
  NodeKind k = nt_kind(nt, r);
  return k == NK_ArrayNode || k == NK_HashNode || (!named && (k == NK_ConstantReadNode || k == NK_ConstantPathNode));
}
static int dmu_unroll_loops_run(Compiler *c, int want) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  /* (asked of the table as the pass finds it: a loop a round unlinked has
     no parent, and its unspelled definers would read as the top level's) */
  int each_changed[4] = { -1, -1, -1, -1 };
  DmuWide wx = { 0 };
  if (want & DMU_DEFINES) { changed |= dmu_const_names(c, &wx); dmu_wide_free(&wx); }
  ANameHash macros = { 0 };
  if (want & DMU_MACROS) {
    const int *par = comp_parent_map(c);
    NT_FOREACH_KIND(nt, NK_DefNode, id) {
      const char *dn = nt_str(nt, id, "name");
      if (!dn || nt_file_tier(nt, (int)nt_int(nt, id, "node_file", 0)) == SP_LIB_BUILTIN) continue;
      int own = nt_ref(nt, id, "receiver") >= 0;
      for (int q = par[id]; !own && q >= 0; q = par[q]) {
        NodeKind qk = nt_kind(nt, q);
        if (qk == NK_DefNode || qk == NK_ClassNode || qk == NK_SingletonClassNode) { own = qk == NK_SingletonClassNode; break; }
        if (qk == NK_ModuleNode) { own = 1; break; }
      }
      if (own && !anh_has(&macros, dn)) anh_add(&macros, dn);
    }
    dmu_macro_names = &macros;
  }
  dmu_runs_code = -1;
  dmu_freeze_kept = -1;
  dmu_reflect_grows = 1;   /* (1: gathered whole at the first ask) */
  DmuVisList vis = { 0 };
  dmu_vis_build(nt, &vis);
  /* (a round unrolls each loop of a body that stands alone, one of the others; a loop leaves the program as
     it is unrolled, so a round with nothing to unroll comes) */
  for (;;) {
    int any = 0;
    int n0 = nt->count;
    /* the call each node is the receiver of */
    int *recv_of = sp_xmalloc(sizeof(int) * (size_t)(n0 > 0 ? n0 : 1));
    for (int i = 0; i < n0; i++) recv_of[i] = -1;
    for (int i = 0; i < n0; i++)
      if (nt_kind(nt, i) == NK_CallNode) { int r = nt_ref(nt, i, "receiver"); if (r >= 0 && r < n0) recv_of[r] = i; }
    DmuConsts dc = { 0 };
    for (int id = 0; id < n0; id++) {
      if (!class_def_opens_frame(nt, id) && !((want & DMU_DEFINES) && nt_kind(nt, id) == NK_SingletonClassNode && dmu_class_self(nt, comp_parent_map(c), id))) continue;
      int frame = class_def_body(nt, id);
      if (frame < 0 || nt_kind(nt, frame) != NK_StatementsNode) continue;
      int *lists = NULL, nlists = 0;
      dmu_branch_lists(nt, frame, &lists, &nlists);
      /* (the loops of a body whose branches set visibility stay as they are) */
      if (nlists > 1 && dmu_branch_visibility(nt, id, lists, nlists, &vis)) nlists = 1;
      for (int l = 0; l < nlists; l++) {
      int body = lists[l];
      int bn = 0; const int *bb0 = nt_arr(nt, body, "body", &bn);
      int *bb = sp_xmalloc(sizeof(int) * (size_t)(bn > 0 ? bn : 1));
      if (bn > 0) memcpy(bb, bb0, sizeof(int) * (size_t)bn);
      int *out = NULL, no = 0, hit = 0, named = 0;   /* (named: the copies read or write a constant) */
      ANameHash wn = { 0 };   /* the constants the statements so far write, and each write */
      int *wv = NULL, cwv = 0;
      for (int i = 0; i < bn; i++) {
        int *part = NULL, np = 0;
        int blk = l && nt_kind(nt, bb[i]) == NK_CallNode ? nt_ref(nt, bb[i], "block") : -1;
        int chooses = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && dmu_chooses(nt, nt_ref(nt, blk, "body"));
        if (!chooses && bb[i] < n0 && (!hit || dmu_stands_alone(nt, bb[i], named)) && dmu_unroll_one(c, &dc, &wx, &wn, wv, recv_of, n0, body, i, bb[i], want, each_changed, &part, &np)) {
          for (int m = 0; m < np; m++) xc_push(&out, &no, part[m]);
          /* (the last is the table, but for a computed list) */
          for (int m = 0; m < np && !named; m++) named = !(m == np - 1 && nt_int(nt, part[m], "dmu_loop_value", 0)) && dmu_mentions_const(nt, part[m]);
          hit = 1;
          dmu_wide_free(&wx);   /* (the copies may set constants, and the statements moved) */
        }
        else xc_push(&out, &no, bb[i]);
        free(part);
        if (nt_kind(nt, bb[i]) == NK_ConstantWriteNode && nt_str(nt, bb[i], "name")) {
          anh_add(&wn, nt_str(nt, bb[i], "name"));
          SP_VEC_ENSURE(wv, cwv, wn.n, 16);
          wv[wn.n - 1] = bb[i];
        }
      }
      anh_free(&wn); free(wv);
      if (hit) { nt_node_set_arr(nt, body, "body", out, no); any = changed = 1; }
      free(out); free(bb);
      }
      free(lists);
    }
    free(recv_of);
    dmu_consts_free(&dc);
    dmu_wide_free(&wx);
    if (!any) break;
  }
  /* a copy's name may read a constant beside the entry (`"#{n}_#{SUFFIX}"`) */
  if ((want & DMU_DEFINES) && changed) { changed |= dmu_const_names(c, &wx); dmu_wide_free(&wx); }
  dmu_freeze_kept = -2;
  dmu_reflect_grows = 0;
  dmu_macro_names = NULL;
  anh_free(&macros);
  free(vis.v);
  return changed;
}
int desugar_table_loop_const_sets(Compiler *c) { return dmu_unroll_loops(c, DMU_CONST_SETS); }
int desugar_table_loop_defines(Compiler *c) { return dmu_unroll_loops(c, DMU_DEFINES | DMU_CONST_SETS | DMU_MACROS); }

/* Does the program give core class cls a method `name` of its own (`class
   Array; def each`, an alias, a define_method or an alias_method of the
   name, Symbol or String spelled, in a reopened cls)? The table loop's
   receiver is a literal Array or a constant holding one, and its names are
   literal Strings, so only Array's each and map, and String's tr, can be
   anything but the builtin's; a program's own class with an `each` (an
   Enumerable of its own) does not reach the loop. */
/* Does node `s` of a reopened class's body, or anything under it short of
   another class, module or singleton class (which define on another
   class), define a method `name` on the class: a def, an alias, a
   define_method or an alias_method of the name, Symbol or String spelled,
   wherever it stands, under a `begin`, an `if` or in a method's body? */
static int sce_defines_in(const NodeTable *nt, int s, const char *name) {
  if (s < 0 || s >= nt->count) return 0;
  NodeKind sk = nt_kind(nt, s);
  if (sk == NK_ClassNode || sk == NK_ModuleNode || sk == NK_SingletonClassNode) return 0;
  if (sk == NK_DefNode && nt_ref(nt, s, "receiver") < 0 && sp_streq(nt_str(nt, s, "name"), name)) return 1;
  if (sk == NK_AliasMethodNode) {
    const char *nn = an_literal_name(nt, nt_ref(nt, s, "new_name"));
    if (nn && sp_streq(nn, name)) return 1;
  }
  if (sk == NK_CallNode && nt_ref(nt, s, "receiver") < 0 &&
      (is_define_method_name(nt_str(nt, s, "name")) || nt_name_is(nt, s, SYM_ALIAS_METHOD))) {
    int an = 0; const int *av = nt_call_args(nt, s, &an);
    const char *mn = an >= 1 ? an_literal_name(nt, av[0]) : NULL;
    if (mn && sp_streq(mn, name)) return 1;
  }
  for (int j = 0, nr = nt_num_refs(nt, s); j < nr; j++)
    if (sce_defines_in(nt, nt_ref_at(nt, s, j), name)) return 1;
  for (int j = 0, na = nt_num_arrs(nt, s); j < na; j++) {
    int n = 0; const int *ids = nt_arr_at(nt, s, j, &n);
    for (int k = 0; k < n; k++) if (sce_defines_in(nt, ids[k], name)) return 1;
  }
  return 0;
}
/* Does call id put a module ahead of builtin class cls's own methods (core_class_prepended)? */
static int ccp_call_ahead(const NodeTable *nt, const int *par, int id, const char *cls) {
  const char *m = nt_str(nt, id, "name");
  /* (`cls.send(:prepend, M)` and its kin) */
  if (m && (sp_streq(m, "send") || sp_streq(m, "__send__") || sp_streq(m, "public_send"))) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    const char *sm = an >= 1 ? an_literal_name(nt, av[0]) : NULL;
    if (!sm || (!sp_streq(sm, "prepend") && !sp_streq(sm, "refine"))) return 0;
    int rv = nt_ref(nt, id, "receiver");
    const char *rn = rv >= 0 && (nt_kind(nt, rv) == NK_ConstantReadNode || nt_kind(nt, rv) == NK_ConstantPathNode) ? nt_str(nt, rv, "name") : NULL;
    if (!rn || sp_streq(rn, cls)) return 1;
    return 0;
  }
  if (!m || (!sp_streq(m, "prepend") && !sp_streq(m, "refine"))) return 0;
  int rv = nt_ref(nt, id, "receiver");
  /* (a receiverless or self prepend: in a block, `Array.class_eval { prepend
     M }`, its self is not told here; else in cls's body, at any depth) */
  if (sp_streq(m, "prepend") && (rv < 0 || nt_kind(nt, rv) == NK_SelfNode)) {
    for (int q = par[id]; q >= 0; q = par[q]) {
      NodeKind qk = nt_kind(nt, q);
      if (nt_is_block_kind(qk) || qk == NK_SingletonClassNode) return 1;
      if (qk == NK_ClassNode || qk == NK_ModuleNode) {
        const char *on = dmu_owner_name(nt, q);
        if (!on || sp_streq(on, cls)) return 1;
        break;
      }
    }
    return 0;
  }
  if (sp_streq(m, "refine")) {
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    const char *rn = an >= 1 && (nt_kind(nt, av[0]) == NK_ConstantReadNode || nt_kind(nt, av[0]) == NK_ConstantPathNode) ?
                     nt_str(nt, av[0], "name") : NULL;
    if (rn && sp_streq(rn, cls)) return 1;
    return 0;
  }
  if (rv >= 0) {
    const char *rn = nt_kind(nt, rv) == NK_ConstantReadNode || nt_kind(nt, rv) == NK_ConstantPathNode ? nt_str(nt, rv, "name") : NULL;
    if (rn && sp_streq(rn, cls)) return 1;
  }
  return 0;
}
/* Does the program put a module ahead of builtin class cls's own methods:
   a `prepend` in a body of cls, `cls.prepend(M)`, or `refine cls`? (Any
   of its methods may be the module's then.) */
/* Does a `class` of the program's end in `name`? A program that reopens no
   such class is told at once: the names are read once, and then from the
   nodes appended since, so an ask for each element of each loop walks no
   node. */
static int sce_opens_class(const NodeTable *nt, const char *name) {
  AnSceCaches *sc = an_sce_get(g_sce_c);
  if (sc->opens_cls.nt != nt || sc->opens_cls.upto > nt->count) {
    anh_free(&sc->opens_cls.names);
    memset(&sc->opens_cls.names, 0, sizeof sc->opens_cls.names);
    sc->opens_cls.nt = nt;
    sc->opens_cls.upto = 0;
  }
  for (; sc->opens_cls.upto < nt->count; sc->opens_cls.upto++) {
    if (nt_kind(nt, sc->opens_cls.upto) != NK_ClassNode) continue;
    int cp = nt_ref(nt, sc->opens_cls.upto, "constant_path");
    const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (cn && !anh_has(&sc->opens_cls.names, cn)) anh_add(&sc->opens_cls.names, cn);
  }
  return anh_has(&sc->opens_cls.names, name);
}
static int core_class_prepended(const NodeTable *nt, const char *cls) {
  const int *par = nt_parents((NodeTable *)nt);
  if (g_sce_c && g_sce_c->nt == nt) {
    static const char *const N[] = { "send", "__send__", "public_send", "prepend", "refine" };
    for (int q = 0; q < 5; q++)
      for (int id = an_calls_named_first(g_sce_c, N[q]); id >= 0; id = an_calls_named_next(id))
        if (ccp_call_ahead(nt, par, id, cls)) return 1;
  }
  else {
    NT_FOREACH_KIND(nt, NK_CallNode, id) if (ccp_call_ahead(nt, par, id, cls)) return 1;
  }
  if (!sce_opens_class(nt, cls)) return 0;
  NT_FOREACH_KIND(nt, NK_ClassNode, k) {
    int cp = nt_ref(nt, k, "constant_path");
    const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (!cn || !sp_streq(cn, cls)) continue;
    int b = nt_ref(nt, k, "body"), bn = 0;
    const int *bs = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
    for (int i = 0; i < bn; i++)
      if (nt_kind(nt, bs[i]) == NK_CallNode && nt_str(nt, bs[i], "name") && sp_streq(nt_str(nt, bs[i], "name"), "prepend") &&
          (nt_ref(nt, bs[i], "receiver") < 0 || nt_kind(nt, nt_ref(nt, bs[i], "receiver")) == NK_SelfNode)) return 1;
  }
  return 0;
}
/* The class nodes named for a builtin class core_method_redefined is asked of, listed again only after a
   class header or a kind changes (a walk of every class per loop over a table grew as the loops times the
   classes) */
static const int *sce_core_reopenings(const NodeTable *nt, int *n) {
  static const char *const CORE[] = { "Array", "Hash", "String", "Symbol", NULL };
  AnSceCaches *sc = an_sce_get(g_sce_c);
  if (sc->core_reopen.nt != nt || sc->core_reopen.cver != nt->const_ver || sc->core_reopen.kver != nt->kind_retype_ver) {
    sc->core_reopen.n = 0;
    NT_FOREACH_KIND(nt, NK_ClassNode, k) {
      int cp = nt_ref(nt, k, "constant_path");
      const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
      if (!cn || !str_in(cn, CORE)) continue;
      SP_VEC_ENSURE(sc->core_reopen.ids, sc->core_reopen.cap, sc->core_reopen.n + 1, 8);
      sc->core_reopen.ids[sc->core_reopen.n++] = k;
    }
    sc->core_reopen.nt = nt; sc->core_reopen.cver = nt->const_ver; sc->core_reopen.kver = nt->kind_retype_ver;
  }
  *n = sc->core_reopen.n;
  return sc->core_reopen.ids;
}
static int core_method_redefined(const NodeTable *nt, const char *cls, const char *name) {
  if (!sce_opens_class(nt, cls)) return core_class_prepended(nt, cls);
  int nr = 0;
  const int *rc = sce_core_reopenings(nt, &nr);
  for (int i = 0; i < nr; i++) {
    int k = rc[i];
    int cp = nt_ref(nt, k, "constant_path");
    const char *cn = cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    if (!cn || !sp_streq(cn, cls) || (nt_kind(nt, cp) == NK_ConstantPathNode && nt_ref(nt, cp, "parent") >= 0)) continue;
    if (sce_defines_in(nt, nt_ref(nt, k, "body"), name)) return 1;
  }
  return core_class_prepended(nt, cls);
}
/* attr_each_expand's end: `call` takes a copy of each of the table's en names
   and stands in body before statement i, which keeps the loop's value r (in
   the write `capture`, where there is one) */
static void attr_each_place(NodeTable *nt, int body, int i, int call, int args, const int *el, int en,
                            int capture, int r) {
  int *names = (int *)malloc(sizeof(int) * (size_t)en);
  if (!names) { fprintf(stderr, "out of memory\n"); exit(1); }
  for (int e = 0; e < en; e++) names[e] = nt_clone_subtree(nt, el[e]);
  nt_node_set_arr(nt, args, "arguments", names, en);
  free(names);
  int bn = 0; const int *b0 = nt_arr(nt, body, "body", &bn);
  int *nb = (int *)malloc(sizeof(int) * (size_t)(bn + 1));
  if (!nb) { fprintf(stderr, "out of memory\n"); exit(1); }
  for (int k = 0, o = 0; k < bn; k++) {
    if (k == i) { nb[o++] = call; if (capture >= 0) nt_node_set_ref(nt, capture, "value", r); nb[o++] = capture >= 0 ? capture : r; }
    else nb[o++] = b0[k];
  }
  nt_node_set_arr(nt, body, "body", nb, bn + 1);
  free(nb);
}
/* `[:a, "b"].each { |v| attr_accessor v }`, statement i of a class body:
   the one call with the literals as its names, then the table (the loop's
   value); 0 when st is no such loop */
static int attr_each_expand(NodeTable *nt, SceConsts *x, int body, int i, int st) {
  /* (a class body whose value is read: its last statement's value is written
     to a global first; `NAMES = %i(a b).each(&method(:attr_reader))` writes the
     loop's value, the table, to a constant) */
  int capture = nt_kind(nt, st) == NK_GlobalVariableWriteNode || nt_kind(nt, st) == NK_ConstantWriteNode ? st : -1;
  if (capture >= 0) st = nt_ref(nt, capture, "value");
  if (st < 0 || nt_kind(nt, st) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, st, "name");
  int r = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
  if (!nm || !sp_streq(nm, "each") || nt_ref(nt, st, "arguments") >= 0 || r < 0 || blk < 0) return 0;
  /* the table: the literal, or a constant the body gave one (`(NAMES).each` too) */
  int tbl = r;
  if (nt_kind(nt, tbl) == NK_ParenthesesNode) {
    int pb = nt_ref(nt, tbl, "body"), pn = 0;
    const int *pp = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pn) : NULL;
    if (pn != 1) return 0;
    tbl = pp[0];
  }
  if (nt_kind(nt, tbl) == NK_ConstantReadNode) tbl = sce_const_array(nt, x, body, i, nt_str(nt, tbl, "name"));
  if (tbl < 0 || nt_kind(nt, tbl) != NK_ArrayNode) return 0;
  int en = 0; const int *el = nt_arr(nt, tbl, "elements", &en);
  if (en < 1) return 0;
  for (int e = 0; e < en; e++)
    if (nt_kind(nt, el[e]) != NK_SymbolNode && nt_kind(nt, el[e]) != NK_StringNode) return 0;
  /* `.each(&method(:attr_reader))`: the block that calls the method with each name */
  if (nt_kind(nt, blk) == NK_BlockArgumentNode) {
    int mc = nt_ref(nt, blk, "expression"), man = 0;
    const int *mav = mc >= 0 && nt_kind(nt, mc) == NK_CallNode ? nt_call_args(nt, mc, &man) : NULL;
    if (!mav || !nt_name_is(nt, mc, SYM_METHOD) || nt_ref(nt, mc, "receiver") >= 0 ||
        nt_ref(nt, mc, "block") >= 0 || man != 1 || nt_kind(nt, mav[0]) != NK_SymbolNode ||
        !attr_family(nt_str(nt, mav[0], "value"))) return 0;
    const char *an = nt_str(nt, mav[0], "value");
    /* (and `method` itself must be Object's: a class with a `method` of its own hands over something else) */
    if (attr_name_defined(nt, an) || attr_name_defined(nt, "method") || core_method_redefined(nt, "Array", "each")) return 0;
    int call = nt_new_node(nt, "CallNode"), args = nt_new_node(nt, "ArgumentsNode");
    if (call < 0 || args < 0) return 0;
    nt_node_set_str(nt, call, "name", an);
    nt_node_set_int(nt, call, "ignore_visibility", 1);
    nt_node_set_ref(nt, call, "receiver", -1);
    nt_node_set_ref(nt, call, "block", -1);
    nt_node_set_ref(nt, call, "arguments", args);
    attr_each_place(nt, body, i, call, args, el, en, capture, r);
    return 1;
  }
  if (nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters"), ps = bp >= 0 ? nt_ref(nt, bp, "parameters") : -1, rn = 0;
  const int *rq = ps >= 0 ? nt_arr(nt, ps, "requireds", &rn) : NULL;
  const char *v = rn == 1 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode ? nt_str(nt, rq[0], "name") : NULL;
  /* (one required variable: a default, a splat or a keyword runs code or binds otherwise) */
  static const char *const OTHER[] = { "optionals", "posts", "keywords", NULL };
  for (int k = 0; v && ps >= 0 && OTHER[k]; k++) { int n = 0; (void)nt_arr(nt, ps, OTHER[k], &n); if (n) v = NULL; }
  if (v && (nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0)) v = NULL;
  int bb = nt_ref(nt, blk, "body"), sn = 0;
  const int *ss = v && bb >= 0 && nt_kind(nt, bb) == NK_StatementsNode ? nt_arr(nt, bb, "body", &sn) : NULL;
  if (sn != 1 || nt_kind(nt, ss[0]) != NK_CallNode || !attr_family(nt_str(nt, ss[0], "name")) ||
      nt_ref(nt, ss[0], "receiver") >= 0 || nt_ref(nt, ss[0], "block") >= 0) return 0;
  /* (a method of the program's of the name takes each call as written) */
  if (attr_name_defined(nt, nt_str(nt, ss[0], "name")) || core_method_redefined(nt, "Array", "each")) return 0;
  int call = ss[0], args = nt_ref(nt, call, "arguments"), an = 0;
  const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
  if (an != 1 || nt_kind(nt, av[0]) != NK_LocalVariableReadNode || !nt_str(nt, av[0], "name") ||
      !sp_streq(nt_str(nt, av[0], "name"), v)) return 0;
  attr_each_place(nt, body, i, call, args, el, en, capture, r);
  return 1;
}
static int desugar_attr_const_splat_run(Compiler *c);
int desugar_attr_const_splat(Compiler *c) {
  Compiler *was = sce_enter(c);
  int r = desugar_attr_const_splat_run(c);
  g_sce_c = was;
  return r;
}
static int desugar_attr_const_splat_run(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  SceConsts consts = {0};
  SpBitset splat_done = {0};
  for (int id = 0; id < n0; id++) {
    if (!class_def_opens_frame(nt, id)) continue;
    int body = class_def_body(nt, id);
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; const int *bb = nt_arr(nt, body, "body", &bn);
    for (int i = 0; i < bn; i++) {
      int st = bb[i];
      if (nt_kind(nt, st) == NK_SingletonClassNode) {
        /* the body's `class << self`: its attr calls read the body's constants */
        int x = nt_ref(nt, st, "expression"), sb = nt_ref(nt, st, "body");
        if (x < 0 || nt_kind(nt, x) != NK_SelfNode || sb < 0 || nt_kind(nt, sb) != NK_StatementsNode) continue;
        int sn = 0; const int *ss = nt_arr(nt, sb, "body", &sn);
        for (int j = 0; j < sn; j++) {
          if (nt_kind(nt, ss[j]) != NK_CallNode || !splat_names_family(nt, nt_str(nt, ss[j], "name"))) continue;
          int rcv = nt_ref(nt, ss[j], "receiver");
          if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) continue;
          changed |= attr_splat_expand(nt, &consts, &splat_done, body, i, ss[j]);
          ss = nt_arr(nt, sb, "body", &sn);
        }
        bb = nt_arr(nt, body, "body", &bn);
        continue;
      }
      if (nt_kind(nt, st) == NK_ConstantWriteNode && sce_fold_symbol_map(nt, &consts, body, i, st)) changed = 1;
      if ((nt_kind(nt, st) == NK_CallNode || nt_kind(nt, st) == NK_GlobalVariableWriteNode || nt_kind(nt, st) == NK_ConstantWriteNode) &&
          attr_each_expand(nt, &consts, body, i, st)) {
        changed = 1;
        bb = nt_arr(nt, body, "body", &bn);
        st = bb[i];
      }
      if (nt_kind(nt, st) != NK_CallNode || !splat_names_family(nt, nt_str(nt, st, "name"))) continue;
      if (!attr_splat_recv_ok(nt, nt_ref(nt, st, "receiver"))) continue;
      changed |= attr_splat_expand(nt, &consts, &splat_done, body, i, st);
      bb = nt_arr(nt, body, "body", &bn);   /* new nodes may have moved the table */
    }
  }
  /* a splat left anywhere else (another receiver, a value, a method body) */
  NtKindIter it = nt_kind_iter_begin(nt, NK_CallNode);
  while (nt_kind_iter_next(&it)) {
    if (!attr_family(nt_str(nt, it.id, "name"))) continue;
    int an; const int *av = nt_call_args(nt, it.id, &an);
    if (nt_argv_has_splat(nt, av, an)) { nt_pass_flag_set(nt, it.id, NT_PF_ATTR_SPLAT); continue; }
    /* a name the program computes (a block's variable, a parameter, a
       local) declares nothing where the call runs: refused where it is
       reachable (attr_name), so a class method the compile-time runner
       folds, which is not emitted, keeps working */
    int rcv = nt_ref(nt, it.id, "receiver");
    if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) continue;
    int computed = 0;
    /* (`attr :x, false`: attr's trailing flag is no name) */
    int flag = sp_streq(nt_str(nt, it.id, "name"), "attr") && an == 2 &&
               (nt_kind(nt, av[1]) == NK_TrueNode || nt_kind(nt, av[1]) == NK_FalseNode);
    for (int a = 0; a < an - flag && !computed; a++)
      computed = nt_kind(nt, av[a]) != NK_SymbolNode && nt_kind(nt, av[a]) != NK_StringNode;
    if (computed && !attr_name_defined(nt, nt_str(nt, it.id, "name"))) nt_pass_flag_set(nt, it.id, NT_PF_ATTR_NAME);
  }
  nt_kind_iter_close(&it);
  sp_bits_free(&splat_done);
  sce_consts_free(&consts);
  return changed;
}
/* A program that gives class_eval / module_eval a method of its own, or
   hooks what a graft does (method_added, singleton_method_added,
   const_added), is grafted nowhere: the splice would bypass the override or
   the hook). */
static int sce_name_reflective(const char *nm) {
  static const char *const NAMES[] = { "class_eval", "module_eval", "method_added",
    "singleton_method_added", "const_added", NULL };
  if (!nm) return 0;
  if (*nm == ':') nm++;
  return str_in(nm, NAMES);
}
/* What the questions below ask of the whole program, read once: the class
   and module bodies and the constant reads by name, and the constants
   given a value. Nodes a graft adds are read on the next question. */
typedef struct { ANameHash h; int *node; int cap; } SceNamed;
typedef struct {
  int upto, cap;
  int *holder;          /* body node -> its class or module, else -1 */
  SceNamed defs, refs;
  SceNamed cwrites;     /* constant name -> each node that gives it a value */
  SpStrSet writes;
  SpStrIntMap reach;    /* class name -> does a scoped hook reach it */
} SceIx;
static void sce_named_add(SceNamed *x, const char *nm, int node) {
  if (!nm) return;
  anh_add(&x->h, nm);
  if (x->h.n > x->cap) {
    x->cap = x->h.n * 2;
    x->node = sp_xrealloc(x->node, sizeof *x->node * (size_t)x->cap);
  }
  x->node[x->h.n - 1] = node;
}
static void sce_ix_update(SceIx *x, const NodeTable *nt) {
  if (nt->count <= x->upto) return;
  if (nt->count > x->cap) {
    int cap = nt->count * 2;
    x->holder = sp_xrealloc(x->holder, sizeof *x->holder * (size_t)cap);
    for (int i = x->cap; i < cap; i++) x->holder[i] = -1;
    x->cap = cap;
  }
  int ndk = 0, stale = 0;
  const NodeKind *dk = class_def_kinds(&ndk);
  for (int n = x->upto; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    for (int d = 0; d < ndk; d++) {
      if (k != dk[d]) continue;
      sce_named_add(&x->defs, class_def_name(nt, n), n);
      int body = class_def_body(nt, n);
      if (body >= 0) x->holder[body] = n;
      stale = 1;
      break;
    }
    if (nt_is_const_ref_kind(k)) sce_named_add(&x->refs, nt_str(nt, n, "name"), n);
    const char *t = nt_type(nt, n);
    if (t && strncmp(t, "Constant", 8) == 0 && (strstr(t, "Write") || strstr(t, "Target"))) {
      int target = nt_ref(nt, n, "target");
      const char *nm = nt_str(nt, target >= 0 ? target : n, "name");
      if (nm) sp_strset_add_ref(&x->writes, nm, 16);
      sce_named_add(&x->cwrites, nm, n);
      stale = 1;
    }
  }
  x->upto = nt->count;
  if (stale) sp_strint_free_refs(&x->reach);
}
static void sce_ix_free(SceIx *x) {
  free(x->holder);
  anh_free(&x->defs.h);
  free(x->defs.node);
  anh_free(&x->refs.h);
  free(x->refs.node);
  anh_free(&x->cwrites.h);
  free(x->cwrites.node);
  sp_strset_free_refs(&x->writes);
  sp_strint_free_refs(&x->reach);
  memset(x, 0, sizeof *x);
}
/* Is some body of `nm` a `class` (kind NK_ClassNode) or `module` statement? */
static int sce_written_as(const SceIx *x, const NodeTable *nt, const char *nm, NodeKind kind) {
  for (int i = anh_find(&x->defs.h, nm); i >= 0; i = x->defs.h.next[i])
    if (nt_kind(nt, x->defs.node[i]) == kind) return 1;
  return 0;
}
/* An instance method of Kernel, Object or BasicObject: what a plain object
   reaches. A class or module finds Module's own class_eval (and hooks)
   first, so such a def overrides nothing a class body's graft runs --
   activesupport's Kernel#class_eval is this. */
static int sce_def_below_module(const Compiler *c, const NodeTable *nt, int def) {
  if (nt_ref(nt, def, "receiver") >= 0) return 0;
  static const NodeKind HOLDERS[] = { NK_ModuleNode, NK_ClassNode };
  for (int h = 0; h < 2; h++) {
    NtKindIter it = nt_kind_iter_begin(nt, HOLDERS[h]);
    int found = 0;
    while (!found && nt_kind_iter_next(&it)) {
      int cp = nt_ref(nt, it.id, "constant_path");
      if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode) continue;
      const char *cn = key_name(c, cp);
      if (!cn || !(h == 0 ? sp_streq(cn, "Kernel")
                          : (sp_streq(cn, "Object") || sp_streq(cn, "BasicObject")))) continue;
      int body = class_def_body(nt, it.id), bn = 0;
      const int *bb = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
      for (int i = 0; i < bn && !found; i++) found = bb[i] == def;
    }
    nt_kind_iter_close(&it);
    if (found) return 1;
  }
  return 0;
}
/* the same, the holder found by the def's parent */
static int sce_def_below_module_at(const Compiler *c, const SceIx *x, const NodeTable *nt, const int *par, int def) {
  if (nt_ref(nt, def, "receiver") >= 0) return 0;
  int up = par[def];
  int holder = up >= 0 && nt_kind(nt, up) == NK_StatementsNode ? x->holder[up] : -1;
  if (holder < 0) return 0;
  NodeKind k = nt_kind(nt, holder);
  int cp = k == NK_ModuleNode || k == NK_ClassNode ? nt_ref(nt, holder, "constant_path") : -1;
  if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode) return 0;
  const char *cn = key_name(c, cp);
  return cn && (k == NK_ModuleNode ? sp_streq(cn, "Kernel")
                                   : sp_streq(cn, "Object") || sp_streq(cn, "BasicObject"));
}
/* Could a call naming its method by a value (`undef_method m`) reach the
   class_eval a class body calls? That one is Module's, so only a call whose
   self is Module, Class or a singleton class can: one in a `class << x`
   body or in `class Module` / `class Class`'s own body, or one with an
   explicit receiver. A bare call anywhere else -- a blank-slate class
   undefining its instance methods, a Module method changing the module it
   is called on -- changes some module's instance methods. `ctx`: 1 inside
   a singleton class or Module/Class body, 0 elsewhere; a def resets it. */
static int sce_computed_reaches_module(const NodeTable *nt, int n, int ctx, int depth) {
  if (n < 0 || depth > 4000) return 0;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_DefNode) ctx = 0;
  else if (k == NK_SingletonClassNode) ctx = 1;
  else if (class_def_is_class(nt, n) || class_def_is_module(nt, n)) {
    const char *cn = class_def_bare_name(nt, n);
    ctx = class_def_is_class(nt, n) && (is_module_const_name(cn) || is_class_const_name(cn));
  }
  else if (k == NK_CallNode) {
    const char *m = nt_str(nt, n, "name");
    if (m && (sp_streq(m, "alias_method") || sp_streq(m, "define_singleton_method") ||
              sp_streq(m, "remove_method") || sp_streq(m, "undef_method"))) {
      int an; const int *av = nt_call_args(nt, n, &an);
      NodeKind ak = an >= 1 && av ? nt_kind(nt, av[0]) : NK_NONE;
      if (an >= 1 && !nt_is_str_or_sym_kind(ak)) {
        int r = nt_ref(nt, n, "receiver");
        if (ctx || (r >= 0 && nt_kind(nt, r) != NK_SelfNode)) return 1;
      }
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (sce_computed_reaches_module(nt, _ch, ctx, depth + 1)) return 1; }
  return 0;
}
/* Does the program define, alias, undefine or compute a method whose name
   `named` accepts, where a class or module would reach it? */
static int sce_program_defines_nodefs(const NodeTable *nt, int (*named)(const char *));
static int sce_program_defines(const Compiler *c, const NodeTable *nt, int (*named)(const char *)) {
  int hit = 0;
  NtKindIter it = nt_kind_iter_begin(nt, NK_DefNode);
  while (!hit && nt_kind_iter_next(&it))
    hit = named(nt_str(nt, it.id, "name")) && !sce_def_below_module(c, nt, it.id);
  nt_kind_iter_close(&it);
  return hit || sce_program_defines_nodefs(nt, named);
}
/* the aliases, undefs and define_method-family calls of sce_program_defines */
static int sce_program_defines_nodefs(const NodeTable *nt, int (*named)(const char *)) {
  int hit = 0;
  NtKindIter it = nt_kind_iter_begin(nt, NK_AliasMethodNode);
  while (!hit && nt_kind_iter_next(&it)) {
    int nn = nt_ref(nt, it.id, "new_name");
    hit = nn >= 0 && named(nt_str(nt, nn, "value"));
  }
  nt_kind_iter_close(&it);
  it = nt_kind_iter_begin(nt, NK_UndefNode);
  while (!hit && nt_kind_iter_next(&it)) {
    int un = 0; const int *uv = nt_arr(nt, it.id, "names", &un);
    for (int q = 0; q < un && !hit; q++) hit = named(nt_str(nt, uv[q], "value"));
  }
  nt_kind_iter_close(&it);
  it = nt_kind_iter_begin(nt, NK_CallNode);
  while (!hit && nt_kind_iter_next(&it)) {
    const char *m = nt_str(nt, it.id, "name");
    int dm = m && sp_streq(m, "define_method");
    if (!m || !(dm || sp_streq(m, "alias_method") || sp_streq(m, "define_singleton_method") ||
                sp_streq(m, "remove_method") || sp_streq(m, "undef_method")))
      continue;
    int args = nt_ref(nt, it.id, "arguments"); int an = 0;
    const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &an) : NULL;
    if (an < 1 || !av) continue;
    NodeKind k = nt_kind(nt, av[0]);
    if (k == NK_SymbolNode) hit = named(nt_str(nt, av[0], "value"));
    else if (k == NK_StringNode) hit = named(nt_str(nt, av[0], "content"));
  }
  nt_kind_iter_close(&it);
  /* a computed name could be any of them, where it can reach Module's */
  for (int r = 0; r < nt_nroots(nt) && !hit; r++) hit = sce_computed_reaches_module(nt, nt_root(nt, r), 0, 0);   /* each file's tree */
  return hit;
}
/* ---- the hooks a class body's graft would bypass, by where they live ----
   A def of a reflective name is the whole program's concern only where any
   class or module may reach it. One a class or module defines on itself --
   in its `class << self`, or as `def self.method_added` -- runs for that
   module and, for a class, its subclasses; the instance methods of a class
   that no class or module is an instance of (anything but Module, Class and
   their subclasses) run for none. So ActiveSupport::Subscriber's own
   method_added leaves a Logger's class_eval text grafted. */
typedef struct { const char **v; int n, cap; SpStrSet set; } SceScoped;
static int sce_scoped_has(const SceScoped *sc, const char *nm) { return nm && sp_strset_has(&sc->set, nm); }
static void sce_scoped_add(SceScoped *sc, const char *nm) {
  if (!sp_strset_add_ref(&sc->set, nm, 16)) return;
  if (sc->n >= sc->cap) {
    sc->cap = sc->cap ? sc->cap * 2 : 8;
    sc->v = sp_xrealloc(sc->v, sizeof *sc->v * (size_t)sc->cap);
  }
  sc->v[sc->n++] = nm;
}
static void sce_scoped_free(SceScoped *sc) {
  free(sc->v);
  sp_strset_free_refs(&sc->set);
  memset(sc, 0, sizeof *sc);
}
/* Is a class named `nm` Module or Class, or does some class of that name
   descend from one (by the superclass constants the program writes)? */
static int sce_class_is_module_kind(const SceIx *x, const NodeTable *nt, const char *nm, int depth) {
  if (!nm || depth > 32) return 1;
  if (sp_streq(nm, "Module") || sp_streq(nm, "Class")) return 1;
  int hit = 0;
  for (int i = anh_find(&x->defs.h, nm); i >= 0 && !hit; i = x->defs.h.next[i]) {
    int id = x->defs.node[i];
    if (!class_def_is_class(nt, id)) continue;
    int sup = class_def_super(nt, id);
    if (sup < 0) continue;
    NodeKind sk = nt_kind(nt, sup);
    if (!nt_is_const_ref_kind(sk)) { hit = 1; break; }
    hit = sce_class_is_module_kind(x, nt, nt_str(nt, sup, "name"), depth + 1);
  }
  return hit;
}
/* Where hook def `def` runs: 0 for any class or module (the whole program),
   1 for the class or module named *scope only (and its subclasses), 2 for
   none. Only a def directly in a body is placed; any other stays 0. */
static int sce_hook_def_scope(const SceIx *x, const NodeTable *nt, const int *par, int def, const char **scope) {
  int rcv = nt_ref(nt, def, "receiver");
  if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) return 0;
  int up = par[def];
  if (up < 0) return 0;
  int holder = nt_kind(nt, up) == NK_StatementsNode ? x->holder[up] : -1;
  const char *hn = holder >= 0 && class_def_opens_frame(nt, holder) ? class_def_name(nt, holder) : NULL;
  if (hn) {
    /* `def self.method_added` in K's body: K's own */
    if (rcv >= 0) { *scope = hn; return 1; }
    /* a class's instance method: no module's unless the class is one */
    return class_def_is_class(nt, holder) && !sce_class_is_module_kind(x, nt, hn, 0) ? 2 : 0;
  }
  if (rcv >= 0) return 0;
  /* `class << self` directly in K's body */
  int sc = nt_kind(nt, up) == NK_StatementsNode ? par[up] : up;
  if (sc < 0 || nt_kind(nt, sc) != NK_SingletonClassNode) return 0;
  int ex = nt_ref(nt, sc, "expression"), sb = par[sc];
  if (ex < 0 || nt_kind(nt, ex) != NK_SelfNode || sb < 0 || nt_kind(nt, sb) != NK_StatementsNode) return 0;
  holder = x->holder[sb];
  hn = holder >= 0 && class_def_opens_frame(nt, holder) ? class_def_name(nt, holder) : NULL;
  if (!hn) return 0;
  *scope = hn;
  return 1;
}
/* ---- the classes a module's hook reaches ----
   An instance `def method_added` in module M runs for the classes and
   modules that extend M and for their subclasses. M is followed by its
   name through `extend`, through `include` and `prepend` into other
   modules, and through `base.extend M` in another module's included,
   prepended, extended or inherited hook. M, and a module that mixes it in,
   may be written only as its own `module` statement, a mixin statement of a
   class or module body, or that `base.extend M`: any other use of the name
   leaves the hook on the whole program. */
enum { HR_INCLUDE = 1, HR_EXTEND = 2, HR_INHERIT = 4 };
typedef struct {
  const NodeTable *nt; const int *par; const SceIx *ix; SceScoped carriers, owners; SpStrSet asked; SceScoped *out;
  int recipients;   /* collecting who a hook's owner is mixed into */
  int param_def, param_written;   /* the last hook def hr_hook_param read */
} HookReach;
static int hr_users(HookReach *h, const char *owner, int kind);

/* `name` gets the carriers' methods by `kind` (include or extend). */
static int hr_target(HookReach *h, const char *name, int kind) {
  if (sp_streq(name, "Object") || sp_streq(name, "BasicObject") || sp_streq(name, "Kernel")) return 0;
  if (sce_class_is_module_kind(h->ix, h->nt, name, 0)) return 0;
  /* (a hook runs for whoever mixes its owner in, by either call) */
  if (kind == HR_EXTEND || h->recipients) {
    sce_scoped_add(h->out, name);
  }
  if (kind != HR_EXTEND && sce_written_as(h->ix, h->nt, name, NK_ModuleNode)) sce_scoped_add(&h->carriers, name);
  return 1;
}
/* The class or module body that node n runs in (`sclass`: through
   `class << self`), -1 where n is under a def, a block or the top level. */
static int hr_body_of(const HookReach *h, int n, int *sclass) {
  *sclass = 0;
  for (int a = h->par[n]; a >= 0; a = h->par[a]) {
    NodeKind k = nt_kind(h->nt, a);
    if (k == NK_DefNode || k == NK_BlockNode || k == NK_LambdaNode) return -1;
    if (k == NK_SingletonClassNode) {
      int ex = nt_ref(h->nt, a, "expression");
      if (*sclass || ex < 0 || nt_kind(h->nt, ex) != NK_SelfNode) return -1;
      *sclass = 1;
    }
    if (k == NK_ClassNode || k == NK_ModuleNode) return a;
  }
  return -1;
}
/* The hook def of a module's or class's own that node n is in, with the
   owner's name and the kind of mixing it hears of; -1 for none. */
static int hr_hook_of(const HookReach *h, int n, const char **owner, int *kind) {
  const NodeTable *nt = h->nt;
  int def = h->par[n];
  while (def >= 0 && nt_kind(nt, def) != NK_DefNode) def = h->par[def];
  if (def < 0) return -1;
  const char *dn = nt_str(nt, def, "name");
  *kind = !dn ? 0 : sp_streq(dn, "included") || sp_streq(dn, "prepended") ? HR_INCLUDE :
          sp_streq(dn, "extended") ? HR_EXTEND : sp_streq(dn, "inherited") ? HR_INHERIT : 0;
  int rcv = nt_ref(nt, def, "receiver"), sclass = 0, body = hr_body_of(h, def, &sclass);
  if (!*kind || body < 0 || (rcv >= 0 ? sclass || nt_kind(nt, rcv) != NK_SelfNode : !sclass)) return -1;
  *owner = class_def_name(nt, body);
  return *owner ? def : -1;
}
/* Is local `nm` written or declared again under node n (`first` is the
   parameter itself)? */
static int hr_local_written(const NodeTable *nt, int n, int first, const char *nm) {
  const char *t = nt_type(nt, n), *on = nt_str(nt, n, "name");
  if (n != first && t && on && sp_streq(on, nm) && nt_kind(nt, n) != NK_LocalVariableReadNode &&
      (strncmp(t, "LocalVariable", 13) == 0 || strstr(t, "Parameter")))
    return 1;
  int ch;
  for (NtChildIter ci = nt_children(nt, n); nt_child_next(nt, &ci, &ch); )
    if (hr_local_written(nt, ch, first, nm)) return 1;
  return 0;
}
/* Is local read `rd` the first parameter of hook `def`, which nothing
   writes or shadows? */
static int hr_hook_param(HookReach *h, int def, int rd) {
  const NodeTable *nt = h->nt;
  if (nt_kind(nt, rd) != NK_LocalVariableReadNode) return 0;
  const char *nm = nt_str(nt, rd, "name");
  int pn = nt_ref(nt, def, "parameters"), rn = 0;
  const int *reqs = pn >= 0 ? nt_arr(nt, pn, "requireds", &rn) : NULL;
  if (!nm || rn < 1 || !nt_str(nt, reqs[0], "name") || !sp_streq(nt_str(nt, reqs[0], "name"), nm)) return 0;
  if (h->param_def != def) {
    h->param_def = def;
    h->param_written = hr_local_written(nt, def, reqs[0], nm);
  }
  return !h->param_written;
}
/* Does `call`, a mixin of `kind`, mix its arguments only into what can be
   named? Those are added. */
static int hr_mixed_into(HookReach *h, int call, int kind) {
  const NodeTable *nt = h->nt;
  int rcv = nt_ref(nt, call, "receiver");
  if (rcv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rcv))) return hr_target(h, nt_str(nt, rcv, "name"), kind);
  if (rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode) {
    int sclass = 0, body = hr_body_of(h, call, &sclass);
    const char *bn = body >= 0 ? class_def_name(nt, body) : NULL;
    return bn && hr_target(h, bn, sclass ? HR_EXTEND : kind);
  }
  const char *owner = NULL;
  int hk = 0, def = hr_hook_of(h, call, &owner, &hk);
  if (def < 0 || !hr_hook_param(h, def, rcv)) return 0;
  SceScoped *out = h->out;
  sce_scoped_add(&h->owners, owner);
  if (hk == HR_INHERIT) return hr_target(h, owner, kind);
  /* (the hook's parameter is whoever included, or extended, the owner:
     what its own targets would be for this mixin) */
  size_t klen = strlen(owner) + 32;
  char *key = sp_xmalloc(klen);
  snprintf(key, klen, "%d:%d:%s", hk, kind, owner);
  int fresh = sp_strset_add_copy(&h->asked, key, 16);
  free(key);
  if (!fresh) return 1;
  SceScoped users = { 0 };
  SceScoped carried = h->carriers;
  h->carriers = (SceScoped){ 0 };
  h->out = &users;
  int was = h->recipients;
  h->recipients = 1;
  int ok = hr_users(h, owner, hk);
  h->recipients = was;
  SceScoped mods = h->carriers;
  h->carriers = carried;
  h->out = out;
  for (int i = 0; ok && i < users.n; i++) ok = hr_target(h, users.v[i], kind);
  for (int i = 0; ok && i < mods.n; i++) ok = hr_target(h, mods.v[i], kind);
  sce_scoped_free(&users);
  sce_scoped_free(&mods);
  return ok;
}
/* Is `call` a statement directly in a class or module body? */
static int hr_body_stmt(const HookReach *h, int call) {
  int p = h->par[call], b = p >= 0 && nt_kind(h->nt, p) == NK_StatementsNode ? h->par[p] : -1;
  return b >= 0 && (nt_kind(h->nt, b) == NK_ClassNode || nt_kind(h->nt, b) == NK_ModuleNode);
}
/* Is `call` a literal mixin of the carrier at argument node n: `extend M` in
   a body, or `base.extend M` in a hook? */
static int hr_literal_mixin(HookReach *h, int call) {
  const NodeTable *nt = h->nt;
  const char *m = nt_str(nt, call, "name");
  if (!m || !(sp_streq(m, "extend") || sp_streq(m, "include") || sp_streq(m, "prepend"))) return 0;
  int rcv = nt_ref(nt, call, "receiver");
  if (rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode) {
    if (!hr_body_stmt(h, call)) return 0;
  }
  else {
    const char *owner = NULL;
    int hk = 0, def = hr_hook_of(h, call, &owner, &hk);
    if (def < 0 || !hr_hook_param(h, def, rcv)) return 0;
  }
  return hr_mixed_into(h, call, sp_streq(m, "extend") ? HR_EXTEND : HR_INCLUDE);
}
/* Does `m`, sent to a module, answer the module? */
static int hr_answers_self(const char *m) {
  static const char *const SELF[] = { "itself", "then", "yield_self", "tap", "freeze", "binding", "dup", "clone",
    "extend", "include", "prepend", NULL };
  return m && str_in(m, SELF);
}
/* Every use of the constant `name`, a carrier (owner 0) or a hook's owner
   (kind: the mixing its hook hears of). 0 where one may carry it anywhere. */
static int hr_uses(HookReach *h, const char *name, int owner_kind) {
  const NodeTable *nt = h->nt;
  for (int i = anh_find(&h->ix->refs.h, name); i >= 0; i = h->ix->refs.h.next[i]) {
    int n = h->ix->refs.node[i];
    int p = h->par[n];
    if (p < 0) continue;
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_ConstantPathNode && nt_ref(nt, p, "parent") == n) continue;
    if (!owner_kind) {
      if (pk == NK_ModuleNode && nt_ref(nt, p, "constant_path") == n) continue;
      int call = pk == NK_ArgumentsNode ? h->par[p] : -1;
      if (call < 0 || nt_kind(nt, call) != NK_CallNode || !hr_literal_mixin(h, call)) return 0;
      continue;
    }
    if ((pk == NK_ModuleNode || pk == NK_ClassNode) && nt_ref(nt, p, "constant_path") == n) continue;
    if (pk == NK_ClassNode && nt_ref(nt, p, "superclass") == n) {
      const char *cn = class_def_name(nt, p);
      if (owner_kind == HR_INHERIT && (!cn || !hr_target(h, cn, HR_EXTEND))) return 0;
      continue;
    }
    if (pk == NK_CallNode && nt_ref(nt, p, "receiver") == n) {
      const char *m = nt_str(nt, p, "name");
      if (!m) return 0;
      if (sp_streq(m, "===")) continue;
      /* (a hook's owner answers its own methods; mixing and calling a hook
         by hand are what would carry it elsewhere) */
      /* (and a mixin into it, as a statement: its own argument is followed) */
      if (is_mixin_call(m) && nt_kind(nt, h->par[p]) == NK_StatementsNode) continue;
      if (hr_answers_self(m) || is_send_or_method(m) || sp_streq(m, "included") || sp_streq(m, "extended") ||
          sp_streq(m, "prepended") || sp_streq(m, "inherited") || sp_streq(m, "append_features") ||
          sp_streq(m, "prepend_features") || sp_streq(m, "extend_object"))
        return 0;
      continue;
    }
    if (pk != NK_ArgumentsNode) return 0;
    int call = h->par[p], an = 0, at = 0;
    if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
    const char *m = nt_str(nt, call, "name");
    const int *av = nt_call_args(nt, call, &an);
    if (m && is_send_family(m) && an > 1) {
      m = nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
      at = 1;
    }
    if (!m) return 0;
    /* (a comparison mixes nothing) */
    static const char *const COMPARE[] = { "is_a?", "kind_of?", "instance_of?", "===", "==", "!=", "<", "<=",
      ">", ">=", "<=>", "include?", "equal?", NULL };
    if (str_in(m, COMPARE)) continue;
    if (!is_mixin_call(m) || an <= at) return 0;
    int kind = sp_streq(m, "extend") ? HR_EXTEND : HR_INCLUDE;
    if (kind != owner_kind) continue;
    if (!hr_mixed_into(h, call, kind)) return 0;
  }
  return 1;
}
static int hr_users(HookReach *h, const char *owner, int kind) { return hr_uses(h, owner, kind); }
/* May a carrier, or a hook's owner, be had other than by its constant: by a
   name in a String or a Symbol, as `self` in its own body, by a hook called
   by hand, or by reflection where a mixin takes a value that is no
   constant? */
static int hr_named(const HookReach *h, const char *s) {
  const char *colon = strrchr(s, ':'), *tail = colon ? colon + 1 : s;
  if (sce_scoped_has(&h->carriers, tail) || sce_scoped_has(&h->owners, tail)) return 1;
  if (!strstr(s, "extend") && !strstr(s, "include")) return 0;
  for (int l = 0; l < 2; l++) {
    const SceScoped *names = l ? &h->owners : &h->carriers;
    for (int i = 0; i < names->n; i++)
      if (strstr(s, names->v[i])) return 1;
  }
  return 0;
}
static int hr_self_leaks(const HookReach *h, int n) {
  const NodeTable *nt = h->nt;
  int p = h->par[n], sclass = 0;
  if (p < 0 || nt_kind(nt, p) == NK_SingletonClassNode || nt_kind(nt, p) == NK_DefNode) return 0;
  if (nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == n) {
    /* (`self.attr_accessor :x`, `self.flag = 1`: what it answers is dropped) */
    const char *pm = nt_str(nt, p, "name");
    if (!pm || pm[strlen(pm) - 1] == '=' || hr_body_stmt(h, p)) return 0;
  }
  int call = nt_kind(nt, p) == NK_ArgumentsNode ? h->par[p] : -1;
  const char *m = call >= 0 ? nt_str(nt, call, "name") : NULL;
  int a = p;
  while (a >= 0 && nt_kind(nt, a) != NK_ModuleNode && nt_kind(nt, a) != NK_ClassNode &&
         !(nt_kind(nt, a) == NK_DefNode && nt_ref(nt, a, "receiver") < 0))
    a = h->par[a];
  if (a < 0 || nt_kind(nt, a) == NK_ClassNode) return 0;
  /* (in an instance method `self` is an object, unless it is mixed in) */
  int instance = nt_kind(nt, a) == NK_DefNode;
  if (instance) {
    while (a >= 0 && nt_kind(nt, a) != NK_ModuleNode && nt_kind(nt, a) != NK_ClassNode) a = h->par[a];
    if (a < 0 || nt_kind(nt, a) == NK_ClassNode) return 0;
    if (hr_body_of(h, n, &sclass) < 0 && !(m && is_mixin_call(m))) return 0;
  }
  const char *bn = class_def_name(nt, a);
  if (bn && !sce_scoped_has(&h->carriers, bn) && !sce_scoped_has(&h->owners, bn)) return 0;
  /* (`extend self`) */
  return instance || !bn || !m || !sp_streq(m, "extend") || nt_ref(nt, call, "receiver") >= 0 ||
         (sce_scoped_has(&h->carriers, bn) && !sce_scoped_has(h->out, bn));
}
static int hr_leaks(const HookReach *h) {
  const NodeTable *nt = h->nt;
  int computed = 0, reflects = 0;
  for (int n = 0; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_StringNode || k == NK_SymbolNode) {
      const char *s = nt_str(nt, n, k == NK_StringNode ? "content" : "value");
      if (s && hr_named(h, s)) return 1;
    }
    else if (k == NK_SelfNode) {
      if (hr_self_leaks(h, n)) return 1;
    }
    else if (k == NK_CallNode) {
      const char *m = nt_str(nt, n, "name");
      if (!m) continue;
      int an = 0, at = 0, rcv = nt_ref(nt, n, "receiver"), sclass = 0;
      /* (`X = itself` in a carrier's body) */
      if (rcv < 0 && hr_answers_self(m) && !hr_body_stmt(h, n)) {
        int body = hr_body_of(h, n, &sclass);
        const char *bn = body >= 0 ? class_def_name(nt, body) : NULL;
        if (bn && sce_scoped_has(&h->carriers, bn)) return 1;
      }
      const int *av = nt_call_args(nt, n, &an);
      if (is_send_family(m) && an > 0 && nt_kind(nt, av[0]) == NK_SymbolNode) {
        m = nt_str(nt, av[0], "value");
        at = 1;
      }
      if (!m) continue;
      if (an > at && (rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode || at) &&
          (sp_streq(m, "included") || sp_streq(m, "extended") || sp_streq(m, "prepended") ||
           sp_streq(m, "inherited") || sp_streq(m, "append_features") || sp_streq(m, "extend_object")))
        return 1;
      if (is_mixin_call(m))
        for (int i = at; i < an; i++)
          if (!nt_is_const_ref_kind(nt_kind(nt, av[i])) && nt_kind(nt, av[i]) != NK_SelfNode) computed = 1;
      if (sp_streq(m, "constants") || sp_streq(m, "ancestors") || sp_streq(m, "included_modules") ||
          sp_streq(m, "each_object") || sp_streq(m, "nesting") ||
          (sp_streq(m, "const_get") && (an <= at || (nt_kind(nt, av[at]) != NK_SymbolNode && nt_kind(nt, av[at]) != NK_StringNode))))
        reflects = 1;
    }
  }
  return computed && reflects;
}
/* Hook `def`, an instance method of a module's body: its module becomes a
   carrier. 0 where the def is not one. */
static int hr_add_hook(HookReach *h, int def) {
  const NodeTable *nt = h->nt;
  int a = nt_ref(nt, def, "receiver") >= 0 ? -1 : h->par[def];
  while (a >= 0 && nt_kind(nt, a) == NK_StatementsNode) a = h->par[a];
  const char *mn = a >= 0 && nt_kind(nt, a) == NK_ModuleNode ? class_def_name(nt, a) : NULL;
  if (!mn || sp_streq(mn, "Kernel")) return 0;
  sce_scoped_add(&h->carriers, mn);
  return 1;
}
/* Add to h->out the classes and modules the carriers' hooks reach. 0 where
   they are not known. */
static int sce_module_hooks_reach(HookReach *h) {
  int ok = 1, had = h->out->n;
  for (int i = 0; ok && i < h->carriers.n; i++) ok = hr_uses(h, h->carriers.v[i], 0);
  if (ok) ok = !hr_leaks(h);
  if (ok && h->out->n > had) sce_scoped_add(h->out, "*");
  return ok;
}
/* sce_program_defines for the reflective names, but a def scoped to one
   class or module is put in *sc instead of counting for the program */
static int sce_program_reflects_scoped(const Compiler *c, const NodeTable *nt, SceIx *x, SceScoped *sc) {
  sce_ix_update(x, nt);
  const int *par = nt_parents((NodeTable *)nt);
  HookReach h = { nt, par, x, { 0 }, { 0 }, { 0 }, sc, 0, -1, 0 };
  int hit = 0;
  NtKindIter it = nt_kind_iter_begin(nt, NK_DefNode);
  while (!hit && nt_kind_iter_next(&it)) {
    if (!sce_name_reflective(nt_str(nt, it.id, "name")) || sce_def_below_module_at(c, x, nt, par, it.id)) continue;
    const char *scope = NULL;
    int where = sce_hook_def_scope(x, nt, par, it.id, &scope);
    if (where == 1) sce_scoped_add(sc, scope);
    else if (where == 0) hit = !hr_add_hook(&h, it.id);
  }
  nt_kind_iter_close(&it);
  if (!hit && h.carriers.n) hit = !sce_module_hooks_reach(&h);
  sce_scoped_free(&h.carriers);
  sce_scoped_free(&h.owners);
  sp_strset_free_owned(&h.asked);
  if (hit) return 1;
  /* the aliases, undefs and calls naming one, which place nothing */
  return sce_program_defines_nodefs(nt, sce_name_reflective);
}
/* May a const_set or remove_const write constant sn: one naming sn, or one whose name is not in the text (also the
   name of const_set as a value, an_const_set_any)? The names
   written and the unnamed case are gathered once per node table while its count and version hold. */
static int sce_reflect_may_write(const NodeTable *nt, const char *sn) {
  static const NodeTable *memo_nt;
  static NtStamp memo_st;
  static int memo_count = -1, memo_any;
  static SpStrSet memo_names;
  if (memo_nt != nt || memo_count != nt->count || !nt_stamp_holds(nt, memo_st)) {
    sp_strset_clear_owned(&memo_names);
    const int *par = nt_parents((NodeTable *)nt);
    int any = an_const_set_any(nt, par, nt->count);
    NT_FOREACH_KIND(nt, NK_CallNode, w) {
      if (any) break;
      const char *cn = nt_str(nt, w, "name"), *set = NULL;
      if (!cn) continue;
      if (an_const_set_call(nt, w, &set)) { if (!set) any = 1; else sp_strset_add_copy(&memo_names, set, 16); continue; }
    }
    memo_nt = nt; memo_st = nt_stamp(nt); memo_count = nt->count; memo_any = any;
  }
  return memo_any || sp_strset_has(&memo_names, sn);
}
/* Is node v a literal that is never a class: a number, a String, a Symbol, nil, true, false, an Array or a Hash? */
static int sce_value_no_class(const NodeTable *nt, int v) {
  switch (nt_kind(nt, v)) {
    case NK_IntegerNode: case NK_FloatNode: case NK_StringNode: case NK_SymbolNode: case NK_NilNode:
    case NK_TrueNode: case NK_FalseNode: case NK_ArrayNode: case NK_HashNode: return 1;
    default: return 0;
  }
}
/* The one write that gives superclass constant `sn` a value, where the program writes sn once and has no class or
   module body of that name (a body's name is the class the body makes, `Mid`, whatever a module's `Mid = Plain`
   holds); -1 for none */
static int sce_single_write(const SceIx *x, const NodeTable *nt, const char *sn) {
  int w = -1;
  for (int i = anh_find(&x->cwrites.h, sn); i >= 0; i = x->cwrites.h.next[i]) {
    int n = x->cwrites.node[i];
    /* (a write of a literal that is no class, `Q::X = 5`, cannot hold a class with a hook) */
    int v = nt_kind(nt, n) == NK_ConstantWriteNode || nt_kind(nt, n) == NK_ConstantPathWriteNode ? nt_ref(nt, n, "value") : -1;
    if (v >= 0 && sce_value_no_class(nt, v)) continue;
    if (w >= 0) return -1;
    w = n;
  }
  if (w < 0 || nt_kind(nt, w) != NK_ConstantWriteNode || anh_find(&x->defs.h, sn) >= 0) return -1;
  /* (a const_set or remove_const may write sn too: one of sn, or one whose name is not in the text) */
  if (sce_reflect_may_write(nt, sn)) return -1;
  return w;
}
/* The constant a superclass constant `sn` holds where its one write is a plain constant (`Alias = HookBase`):
   that constant's name; NULL for any other */
static const char *sce_alias_of(const SceIx *x, const NodeTable *nt, const char *sn) {
  int w = sce_single_write(x, nt, sn);
  int v = w >= 0 ? nt_ref(nt, w, "value") : -1;
  return v >= 0 && nt_is_const_ref_kind(nt_kind(nt, v)) ? nt_str(nt, v, "name") : NULL;
}
/* Has `sn` a class or module body that is not one of its constant writes (`class A` beside `A = HookBase`; a write
   `X = Class.new` is its own body)? */
static int sce_body_besides_writes(const SceIx *x, const char *sn) {
  for (int i = anh_find(&x->defs.h, sn); i >= 0; i = x->defs.h.next[i]) {
    int d = x->defs.node[i], own = 0;
    for (int j = anh_find(&x->cwrites.h, sn); j >= 0 && !own; j = x->cwrites.h.next[j]) own = x->cwrites.node[j] == d;
    if (!own) return 1;
  }
  return 0;
}
static int sce_class_reaches(SceIx *x, const NodeTable *nt, const SceScoped *sc, const char *hn, int depth);
/* May a constant superclass `sn` that the program gives a value hold a class a hook in sc reaches? Its one write
   `X = Struct.new(:a)` or `X = Data.define(:a)` with no block makes a class below Struct or Data (whose own hooks
   run another way, so only Object's and BasicObject's count); `X =
   Class.new(Base)` with no block one below Base (no argument: below Object). Any other value, or a name written more
   than once, may hold any class. */
static int sce_value_may_reach(SceIx *x, const NodeTable *nt, const SceScoped *sc, const char *sn, int depth) {
  if (depth > 64) return 1;
  int w = sce_single_write(x, nt, sn);
  int v = w >= 0 ? nt_ref(nt, w, "value") : -1;
  if (v < 0 || nt_kind(nt, v) != NK_CallNode || nt_ref(nt, v, "block") >= 0) return 1;
  int r = nt_ref(nt, v, "receiver");
  const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
  const char *m = nt_str(nt, v, "name");
  if (!rn || !m) return 1;
  /* (Struct's and Data's own hooks run for such a class another way, as for `class Y < Struct.new(:a)`) */
  if ((sp_streq(rn, "Struct") && sp_streq(m, "new")) || (sp_streq(rn, "Data") && sp_streq(m, "define")))
    return sce_scoped_has(sc, "Object") || sce_scoped_has(sc, "BasicObject");
  if (sce_scoped_has(sc, rn)) return 1;
  int ac = 0; const int *av = nt_call_args(nt, v, &ac);
  if (sp_streq(rn, "Class") && sp_streq(m, "new")) {
    if (ac == 0) return sce_scoped_has(sc, "Object") || sce_scoped_has(sc, "BasicObject");
    if (ac != 1 || nt_kind(nt, av[0]) != NK_ConstantReadNode) return 1;
    const char *bn = nt_str(nt, av[0], "name");
    if (!bn || sce_scoped_has(sc, bn)) return 1;
    if (anh_find(&x->defs.h, bn) >= 0) return sce_class_reaches(x, nt, sc, bn, depth + 1);
    return sp_strset_has(&x->writes, bn) ? sce_value_may_reach(x, nt, sc, bn, depth + 1) : 0;
  }
  return 1;
}
/* May superclass `sn` be a class a module's hook reaches that no body of its
   name shows? ("*" in sc: a module's hook is among them.) Only a class written
   by name with a `class` statement is followed: a constant given a value
   (`Q = P`, `Q ||= P`, `X = Struct.new(:a)`) or a builtin may be any class. */
static int sce_super_unseen(const SceIx *x, const NodeTable *nt, const SceScoped *sc, const char *sn) {
  if (!sce_scoped_has(sc, "*")) return 0;
  if (!sn) return 1;
  if (sce_scoped_has(sc, "Object") || sce_scoped_has(sc, "BasicObject")) return 1;
  if (sp_streq(sn, "Object") || sp_streq(sn, "BasicObject")) return 0;
  if (builtin_class_known(sn) || sp_strset_has(&x->writes, sn)) return 1;
  return !sce_written_as(x, nt, sn, NK_ClassNode);
}
/* Does a class named `hn`, or one it descends from, have a hook scoped to
   it? By the superclasses the program writes, through every body of the
   name; kept by name. */
static int sce_class_reaches(SceIx *x, const NodeTable *nt, const SceScoped *sc, const char *hn, int depth) {
  if (sce_scoped_has(sc, hn)) return 1;
  if (depth > 4000) return 0;
  int hit = sp_strint_get(&x->reach, hn, -1);
  if (hit >= 0) return hit;
  sp_strint_put_ref(&x->reach, hn, 0, 64);   /* (a cycle ends here) */
  hit = 0;
  for (int i = anh_find(&x->defs.h, hn); i >= 0 && !hit; i = x->defs.h.next[i]) {
    int id = x->defs.node[i];
    if (!class_def_is_class(nt, id)) continue;
    int sup = class_def_super(nt, id);
    if (sup < 0) continue;
    NodeKind sk = nt_kind(nt, sup);
    if (!nt_is_const_ref_kind(sk)) { hit = sc->n > 0; break; }
    const char *sn = nt_str(nt, sup, "name");
    /* (a constant holding a class, `Alias = HookBase`, is that class) */
    for (int d = 0; sn && d < 16; d++) {
      if (sce_scoped_has(sc, sn)) break;
      const char *an = sce_alias_of(x, nt, sn);
      if (!an) break;
      sn = an;
    }
    if (sce_scoped_has(sc, sn) || (sc->n > 0 && sce_super_unseen(x, nt, sc, sn))) { hit = 1; break; }
    /* (a name that is both a constant given a value and a class or module body, `module Q; A = HookBase; end` beside
       `class A`: which one a header reads is the lexical lookup's, which this check does not do) */
    if (sc->n > 0 && sn && sp_strset_has(&x->writes, sn) && sce_body_besides_writes(x, sn)) { hit = 1; break; }
    /* (a constant given another value, `X = Class.new(HookBase)`, may hold a class with a hook of its own too) */
    if (sc->n > 0 && sn && anh_find(&x->defs.h, sn) < 0 && sp_strset_has(&x->writes, sn) &&
        sce_value_may_reach(x, nt, sc, sn, depth)) { hit = 1; break; }
    for (int j = anh_find(&x->defs.h, sn); sn && j >= 0 && !hit; j = x->defs.h.next[j])
      if (class_def_is_class(nt, x->defs.node[j])) {
        hit = sce_class_reaches(x, nt, sc, sn, depth + 1);
        break;
      }
  }
  sp_strint_put_ref(&x->reach, hn, hit, 64);
  return hit;
}
/* Does class or module body `holder` see a hook scoped to a class in sc:
   its own, or one of a class it descends from? */
static int sce_scoped_reaches(SceIx *x, const NodeTable *nt, const SceScoped *sc, int holder) {
  const char *hn = class_def_name(nt, holder);
  if (!hn) return sc->n > 0;
  if (sce_scoped_has(sc, hn)) return 1;
  if (!class_def_is_class(nt, holder)) return 0;
  sce_ix_update(x, nt);
  return sce_class_reaches(x, nt, sc, hn, 0);
}
/* the same of class_eval / module_eval / class_exec / module_exec */
static int sce_name_eval_family(const char *nm) {
  if (nm && *nm == ':') nm++;
  return nm && is_class_eval_family(nm);
}
/* Is def an instance method written in the body of a program class other
   than Module or Class (`class Q; def class_eval = ...; end`)? Its objects
   are Q's, never a class, so a class's own class_eval does not reach it. */
static int sce_def_plain_class_instance(const NodeTable *nt, const int *parent, int def) {
  if (nt_ref(nt, def, "receiver") >= 0) return 0;
  int a = parent[def];
  while (a >= 0) {
    NodeKind k = nt_kind(nt, a);
    if (k == NK_StatementsNode || k == NK_ArgumentsNode || k == NK_BeginNode ||
        (k == NK_CallNode && nt_ref(nt, a, "receiver") < 0 && nt_ref(nt, a, "block") < 0)) { a = parent[a]; continue; }
    break;
  }
  if (a < 0 || nt_kind(nt, a) != NK_ClassNode) return 0;
  const char *cn = class_def_bare_name(nt, a);
  return cn && !sp_streq(cn, "Module") && !sp_streq(cn, "Class");
}
/* sce_program_defines for the class_eval family on a class constant, which
   also leaves out a plain class's instance method of the name */
int sce_program_owns_class_eval(const Compiler *c, const NodeTable *nt) {
  int hit = 0;
  const int *parent = NULL;
  NtKindIter it = nt_kind_iter_begin(nt, NK_DefNode);
  while (!hit && nt_kind_iter_next(&it)) {
    if (!sce_name_eval_family(nt_str(nt, it.id, "name")) || sce_def_below_module(c, nt, it.id)) continue;
    if (!parent) parent = nt_parents_pin(nt);
    hit = !sce_def_plain_class_instance(nt, parent, it.id);
  }
  nt_kind_iter_close(&it);
  if (parent) nt_parents_unpin(nt);
  return hit || sce_program_defines_nodefs(nt, sce_name_eval_family);
}
/* See analyze_internal.h. */
int an_program_owns_class_eval(Compiler *c) {
  return sce_program_owns_class_eval(c, c->nt);
}
/* a bare `private` / `protected` / `public` / `module_function`: a def
   spliced after it takes that visibility, a class_eval'd one does not */
static int sce_bare_visibility(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "arguments") >= 0) return 0;
  const char *m = nt_str(nt, st, "name");
  return m && visibility_of_name(m);
}
/* `m(&nil)` passes no block: it is the blockless call. The `&nil` stayed a
   block argument, and each arm that only asks "is there a block" took the
   block form -- `"e".bytes(&nil)` answered the receiver, `[3, 1].sort(&nil)`
   and `s.split(" ", &nil)` did not build (#7412). Dropped here, ahead of
   every pass, so the call is read as it is written without one.
   Not for super: `super(&nil)` passes no block where a bare `super(...)`
   hands the caller's own block on, so there the &nil is meaningful. */
int desugar_nil_block_arg_left(Compiler *c, LowerCtx *lc, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int ex = nt_ref(nt, blk, "expression");
  return ex >= 0 && nt_kind(nt, ex) == NK_NilNode;
}
int desugar_nil_block_arg_at(Compiler *c, LowerCtx *lc, int id) {
  if (!desugar_nil_block_arg_left(c, lc, id)) return 0;
  nt_node_set_ref((NodeTable *)c->nt, id, "block", -1);
  return 1;
}

/* `include M unless include?(M)` (Rails's AttributeMethods#alias_attribute
   includes its AliasResolution so; a large application program writes it in
   class bodies and in the class_eval blocks of its included hooks):
   Module#include leaves a module already in the ancestry
   where it is, so the guard changes nothing and the statement is the
   include. The passes read a body's includes as its own statements, and
   under the guard the include was never one: the module's methods were not
   the class's, and a call of one on self was unresolved ("unsupported
   call", NotImplementedError where it ran). Lowered to the include ahead
   of every pass, marked for the load record: Ruby runs M's included hook
   at every `include M`, and the guard is what spares a second run where M
   is an ancestor already, so there the record registers no mixin and fires
   no hook. The same constant on both sides, as written; a bare include?
   and include, which ask and change self. */
/* the same constant, as written: `M` and `M`, `A::M` and `A::M` */
static int guarded_include_same_const(const NodeTable *nt, int a, int b) {
  if (a < 0 || b < 0 || nt_kind(nt, a) != nt_kind(nt, b) || !nt_kind_is_constant(nt_kind(nt, a))) return 0;
  const char *na = nt_str(nt, a, "name"), *nb = nt_str(nt, b, "name");
  if (!na || !nb || !sp_streq(na, nb)) return 0;
  if (nt_kind(nt, a) == NK_ConstantReadNode) return 1;
  int pa = nt_ref(nt, a, "parent"), pb = nt_ref(nt, b, "parent");
  if (pa < 0 && pb < 0) return 1;
  return guarded_include_same_const(nt, pa, pb);
}
static int guarded_include_parts(const NodeTable *nt, int id, int *inc) {
  if (nt_kind(nt, id) != NK_UnlessNode || nt_ref(nt, id, "else_clause") >= 0) return 0;
  int pred = nt_ref(nt, id, "predicate"), sts = nt_ref(nt, id, "statements");
  if (pred < 0 || sts < 0 || nt_kind(nt, sts) != NK_StatementsNode) return 0;
  int n = 0; const int *b = nt_arr(nt, sts, "body", &n);
  if (n != 1) return 0;
  int st = b[0];
  const char *pn = nt_kind(nt, pred) == NK_CallNode ? nt_str(nt, pred, "name") : NULL;
  const char *sn = nt_kind(nt, st) == NK_CallNode ? nt_str(nt, st, "name") : NULL;
  if (!pn || !sn || !sp_streq(pn, "include?") || !sp_streq(sn, "include")) return 0;
  if (nt_ref(nt, pred, "receiver") >= 0 || nt_ref(nt, pred, "block") >= 0 ||
      nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 0;
  int pa = nt_ref(nt, pred, "arguments"), sa = nt_ref(nt, st, "arguments"), pc = 0, sc = 0;
  const int *pv = pa >= 0 ? nt_arr(nt, pa, "arguments", &pc) : NULL;
  const int *sv = sa >= 0 ? nt_arr(nt, sa, "arguments", &sc) : NULL;
  if (pc != 1 || sc != 1 || !nt_kind_is_constant(nt_kind(nt, pv[0])) || !nt_kind_is_constant(nt_kind(nt, sv[0]))) return 0;
  if (!guarded_include_same_const(nt, pv[0], sv[0])) return 0;
  *inc = st;
  return 1;
}
/* Does the subtree under node define `include?`: a def of the name (bare or
   with a receiver), or a define_method / define_singleton_method with the
   literal name, anywhere below, under an if or a loop too, but not in a
   nested class or module body (whose own defs are theirs) */
static int guarded_include_defines_deep(const NodeTable *nt, int node, int depth) {
  if (node < 0 || depth > 64) return 0;
  NodeKind k = nt_kind(nt, node);
  if (depth && (nt_is_class_or_mod_kind(k))) return 0;
  if (k == NK_DefNode) return nt_name_is(nt, node, SYM_INCLUDE_P);
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, node, "name");
    if (nm && (sp_streq(nm, "define_method") || sp_streq(nm, "define_singleton_method"))) {
      int an = 0; const int *av = nt_call_args(nt, node, &an);
      const char *lit = an >= 1 ? vis_arg_name(nt, av[0]) : NULL;
      if (lit && sp_streq(lit, "include?")) return 1;
    }
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, node); nt_child_next(nt, &_ci, &_ch); ) if (guarded_include_defines_deep(nt, _ch, depth + 1)) return 1; }
  return 0;
}
/* Is `name` among the n names? */
static int guarded_include_named(const char *const *names, int n, const char *name) {
  for (int i = 0; i < n; i++) if (sp_streq(names[i], name)) return 1;
  return 0;
}
/* Does a module the program extends a class or module with (`extend Policy`,
   `K.extend Policy`), or a module such a module includes, define `include?`
   as an instance method? The class's singleton gains it, and a class body's
   bare `include?` asks it. Modules by their last name. */
static int guarded_include_extended_answers(const NodeTable *nt) {
  enum { CAP = 4096 };
  const char *names[CAP]; int n = 0;
  NT_FOREACH_KIND(nt, NK_CallNode, s) {
    const char *nm = nt_str(nt, s, "name");
    int r = nt_ref(nt, s, "receiver");
    if (!nm || !sp_streq(nm, "extend") || (r >= 0 && !nt_kind_is_constant(nt_kind(nt, r)) && nt_kind(nt, r) != NK_SelfNode)) continue;
    int an = 0; const int *av = nt_call_args(nt, s, &an);
    for (int a = 0; a < an && n < CAP; a++) {
      const char *cn = nt_kind_is_constant(nt_kind(nt, av[a])) ? nt_str(nt, av[a], "name") : NULL;
      if (cn && !guarded_include_named(names, n, cn)) names[n++] = cn;
    }
  }
  /* the modules those include, and theirs, to a fixpoint */
  for (int grew = 1; grew && n < CAP;) {
    grew = 0;
    NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
      const char *mn = class_def_name(nt, m);
      if (!mn || !guarded_include_named(names, n, mn)) continue;
      int bn = 0; const int *bb = nt_arr(nt, class_def_body(nt, m), "body", &bn);
      for (int j = 0; j < bn; j++) {
        const char *sn = nt_kind(nt, bb[j]) == NK_CallNode && nt_ref(nt, bb[j], "receiver") < 0 ? nt_str(nt, bb[j], "name") : NULL;
        if (!sn || (!sp_streq(sn, "include") && !sp_streq(sn, "prepend"))) continue;
        int an = 0; const int *av = nt_call_args(nt, bb[j], &an);
        for (int a = 0; a < an && n < CAP; a++) {
          const char *cn = nt_kind_is_constant(nt_kind(nt, av[a])) ? nt_str(nt, av[a], "name") : NULL;
          if (cn && !guarded_include_named(names, n, cn)) { names[n++] = cn; grew = 1; }
        }
      }
    }
  }
  if (!n) return 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    const char *mn = class_def_name(nt, m);
    if (mn && guarded_include_named(names, n, mn) && guarded_include_defines_deep(nt, class_def_body(nt, m), 0)) return 1;
  }
  return 0;
}
/* Not where the program answers `include?` itself -- a `def self.include?`,
   a singleton class's (under an if or a loop in it too), a define_method or
   define_singleton_method of the literal name, a reopened Module's or
   Class's, or an instance method of a module the program extends something
   with (or of a module such a module includes): the guard asks that method,
   and its answer decides (test/include_guarded_by_own_include_p.rb,
   test/include_guarded_by_extended_include_p.rb). Nor where the program
   defines `include` so (a `def self.include`): the guard is what spares that
   method a call where the module is in already. (Such a method that calls
   super is refused anyway: a class's ancestors are fixed at compile time.) */
int desugar_guarded_include_gate(Compiler *c, LowerCtx *lc) {
  (void)lc;
  const NodeTable *nt = c->nt;
  if (cb_program_defines(nt, "include?", NULL) || cb_program_defines(nt, "include", NULL) || guarded_include_extended_answers(nt)) return 0;
  NT_FOREACH_KIND(nt, NK_SingletonClassNode, sc)
    if (guarded_include_defines_deep(nt, nt_ref(nt, sc, "body"), 0)) return 0;
  NT_FOREACH_KIND(nt, NK_CallNode, s) {
    const char *nm = nt_str(nt, s, "name");
    if (!nm || !sp_streq(nm, "define_singleton_method")) continue;
    int an = 0; const int *av = nt_call_args(nt, s, &an);
    const char *lit = an >= 1 ? vis_arg_name(nt, av[0]) : NULL;
    if (lit && sp_streq(lit, "include?")) return 0;
  }
  return 1;
}
/* the shape as a statement (one of a statement list: a body's, a block's, a
   def's): its value is nil where the guard skips the include, and a value
   read (`r = (include M unless include?(M))`, whose parentheses hold a
   statement list of their own, an argument) keeps the guard. Not in a
   `class << self` body: the guard asks the singleton class there, which the
   hoist of that body turns into an extend of the class. */
static int guarded_include_stmt(Compiler *c, LowerCtx *lc, int id) {
  const int *par = lower_parents(c, lc);
  int p = par ? par[id] : -1;
  if (p < 0 || nt_kind(c->nt, p) != NK_StatementsNode) return 0;
  int pp = par[p];
  return pp < 0 || (nt_kind(c->nt, pp) != NK_ParenthesesNode && nt_kind(c->nt, pp) != NK_SingletonClassNode);
}
int desugar_guarded_include_left(Compiler *c, LowerCtx *lc, int id) {
  int inc;
  return guarded_include_parts(c->nt, id, &inc) && guarded_include_stmt(c, lc, id);
}
int desugar_guarded_include_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int inc, pred = nt_ref(nt, id, "predicate");
  if (!guarded_include_parts(nt, id, &inc) || !guarded_include_stmt(c, lc, id)) return 0;
  int args = nt_ref(nt, inc, "arguments");
  long long at[3] = { nt_int(nt, inc, "node_line", 0), nt_int(nt, inc, "node_file", 0), nt_int(nt, inc, "node_col", 0) };
  /* the arguments move to the statement; the include's and the guard's own
     nodes are left as nothing, so no scan of the table reads them as calls */
  nt_node_set_ref(nt, inc, "arguments", -1);
  nt_node_reset(nt, inc, "NilNode");
  nt_node_reset(nt, pred, "NilNode");
  nt_node_reset(nt, id, "CallNode");
  nt_node_set_str(nt, id, "name", "include");
  nt_node_set_ref(nt, id, "arguments", args);
  /* the load record reads the mark: where M is an ancestor already, the
     include runs nothing, and no hook fires (lr_mixes_in) */
  nt_node_set_int(nt, id, "guarded_include", 1);
  nt_node_set_int(nt, id, "node_line", at[0]);
  nt_node_set_int(nt, id, "node_file", at[1]);
  nt_node_set_int(nt, id, "node_col", at[2]);
  return 1;
}

/* `undef_method :method_missing rescue nil`, a statement of a class body,
   where nothing else in the program undefines or removes method_missing:
   every class has the method (BasicObject's), so the undef always finds it,
   the rescue never runs, and the statement is the undef_method the load
   record takes. */
/* The class body ClassNode n is in, or -1 */
static int undef_rescued_class_of(Compiler *c, LowerCtx *lc, int n) {
  const int *par = lower_parents(c, lc);
  for (int p = par ? par[n] : -1; p >= 0; p = par[p]) {
    NodeKind pk = nt_kind(c->nt, p);
    if (pk == NK_ClassNode) return p;
    if (pk == NK_ModuleNode || pk == NK_SingletonClassNode || pk == NK_DefNode) return -1;
  }
  return -1;
}
/* Might an edit other than call x (an undef_method, remove_method or undef of
   method_missing) take the method away from the class ClassNode k makes before
   x runs: one in k's body or in a class its superclass chain names (by the
   constants the class statements write), or one the scan cannot place? */
static int undef_rescued_taken_above(Compiler *c, LowerCtx *lc, int k, int x) {
  const NodeTable *nt = c->nt;
  const char *chain[17]; int nch = 0;
  chain[nch++] = class_def_name(nt, k);
  for (int q = k; nch < 17;) {
    int sup = nt_ref(nt, q, "superclass");
    if (sup < 0) break;
    if (nt_kind(nt, sup) != NK_ConstantReadNode) return 1;
    const char *sn = nt_str(nt, sup, "name");
    chain[nch++] = sn;
    int next = -1;
    NT_FOREACH_KIND(nt, NK_ClassNode, d) {
      const char *dn = class_def_name(nt, d);
      if (dn && sn && sp_streq(dn, sn) && nt_ref(nt, d, "superclass") >= 0) { next = d; break; }
    }
    if (next < 0) break;
    q = next;
  }
  NT_FOREACH_KIND(nt, NK_UndefNode, u) { (void)u; return 1; }
  NT_FOREACH_KIND(nt, NK_CallNode, e) {
    if (e == x) continue;
    const char *en = nt_str(nt, e, "name");
    if (!en || (!sp_streq(en, "undef_method") && !sp_streq(en, "remove_method"))) continue;
    int ok = 1, en_ac = 0; const int *eav = nt_call_args(nt, e, &en_ac);
    for (int j = 0; j < en_ac; j++) {
      const char *a = vis_arg_name(nt, eav[j]);
      if (!a) return 1;
      if (sp_streq(a, METHOD_MISSING_NAME)) ok = 0;
    }
    if (ok) continue;
    int ek = undef_rescued_class_of(c, lc, e);
    const char *en2 = ek >= 0 ? class_def_name(nt, ek) : NULL;
    if (!en2) return 1;
    for (int i = 0; i < nch; i++) if (chain[i] && sp_streq(chain[i], en2)) return 1;
  }
  return 0;
}
static int undef_rescued_parts(Compiler *c, LowerCtx *lc, int id, int *call) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, id) != NK_RescueModifierNode) return 0;
  int x = nt_ref(nt, id, "expression"), r = nt_ref(nt, id, "rescue_expression");
  if (x < 0 || r < 0 || nt_kind(nt, x) != NK_CallNode || nt_kind(nt, r) != NK_NilNode) return 0;
  const char *nm = nt_str(nt, x, "name");
  int recv = nt_ref(nt, x, "receiver");
  if (!nm || !sp_streq(nm, "undef_method") || nt_ref(nt, x, "block") >= 0 ||
      (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode)) return 0;
  const int *par = lower_parents(c, lc);
  int p = par ? par[id] : -1;
  if (p < 0 || nt_kind(nt, p) != NK_StatementsNode) return 0;
  int k = par[p];
  if (k < 0 || nt_kind(nt, k) != NK_ClassNode || nt_ref(nt, k, "body") != p) return 0;
  int ac = 0; const int *av = nt_call_args(nt, x, &ac);
  if (ac == 0) return 0;
  for (int i = 0; i < ac; i++) {
    const char *m = vis_arg_name(nt, av[i]);
    if (!m || (nt_kind(nt, av[i]) != NK_SymbolNode && nt_kind(nt, av[i]) != NK_StringNode)) return 0;
    /* (method_missing alone: a plain undef of another builtin name on a class of the
       program, `undef_method :to_s`, still leaves the builtin's answer) */
    if (!sp_streq(m, METHOD_MISSING_NAME)) return 0;
    if (undef_rescued_taken_above(c, lc, k, x)) return 0;
  }
  *call = x;
  return 1;
}
/* Not where the program defines its own undef_method, or a method_undefined
   hook (which may raise what the rescue would take). */
int desugar_undef_rescued_gate(Compiler *c, LowerCtx *lc) {
  (void)lc;
  return !cb_program_defines(c->nt, "undef_method", NULL) && !cb_program_defines(c->nt, "method_undefined", NULL);
}
int desugar_undef_rescued_left(Compiler *c, LowerCtx *lc, int id) {
  int x;
  return undef_rescued_parts(c, lc, id, &x);
}
int desugar_undef_rescued_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  int x;
  if (!undef_rescued_parts(c, lc, id, &x)) return 0;
  int recv = nt_ref(nt, x, "receiver"), args = nt_ref(nt, x, "arguments");
  const char *nm = nt_str(nt, x, "name");
  long long at[3] = { nt_int(nt, x, "node_line", 0), nt_int(nt, x, "node_file", 0), nt_int(nt, x, "node_col", 0) };
  int r = nt_ref(nt, id, "rescue_expression");
  /* the call's parts move to the statement; its own node and the rescue's are left as nothing */
  nt_node_set_ref(nt, x, "arguments", -1);
  nt_node_set_ref(nt, x, "receiver", -1);
  nt_node_reset(nt, x, "NilNode");
  if (r >= 0) nt_node_reset(nt, r, "NilNode");
  nt_node_reset(nt, id, "CallNode");
  nt_node_set_str(nt, id, "name", nm);
  nt_node_set_ref(nt, id, "receiver", recv);
  nt_node_set_ref(nt, id, "arguments", args);
  nt_node_set_int(nt, id, "node_line", at[0]);
  nt_node_set_int(nt, id, "node_file", at[1]);
  nt_node_set_int(nt, id, "node_col", at[2]);
  return 1;
}

/* How many times subtree n writes local `name` (an assignment or a target of
   one, at any depth, a block's included: a block shares its scope's locals);
   a call of binding, through which a local may be written, counts as two. A
   def, class or module body nested in n starts locals of its own: its
   writes bind another local of the name. Its header runs in n's scope,
   though: a class's path and superclass, a module's path, the object of a
   `class << x`, a def's receiver. */
static int const_local_writes(const NodeTable *nt, int n, const char *name, int root) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (n != root && (k == NK_DefNode || nt_is_class_or_mod_kind(k) || k == NK_SingletonClassNode)) {
    if (k == NK_DefNode) return const_local_writes(nt, nt_ref(nt, n, "receiver"), name, root);
    if (k == NK_SingletonClassNode) return const_local_writes(nt, nt_ref(nt, n, "expression"), name, root);
    return const_local_writes(nt, nt_ref(nt, n, "constant_path"), name, root) +
           (k == NK_ClassNode ? const_local_writes(nt, nt_ref(nt, n, "superclass"), name, root) : 0);
  }
  int w = 0;
  switch (k) {
    case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
    case NK_LocalVariableOperatorWriteNode: case NK_LocalVariableTargetNode:
      w += sp_streq(nt_str(nt, n, "name"), name);
      break;
    case NK_CallNode:
      if (nt_name_is(nt, n, SYM_BINDING)) w += 2;
      break;
    default: break;
  }
  for (int i = 0, nr = nt_num_refs(nt, n); i < nr; i++) w += const_local_writes(nt, nt_ref_at(nt, n, i), name, root);
  for (int i = 0, na = nt_num_arrs(nt, n); i < na; i++) {
    int m = 0;
    const int *ids = nt_arr_at(nt, n, i, &m);
    for (int j = 0; j < m; j++) w += const_local_writes(nt, ids[j], name, root);
  }
  return w;
}

/* Is v a constant read that runs nothing: `M`, `A::M`, `::M` (each
   parent a constant too, not `factory::M`, whose call a copy would run
   again)? */
static int const_local_static_ref(const NodeTable *nt, int v) {
  while (v >= 0 && nt_kind(nt, v) == NK_ConstantPathNode) v = nt_ref(nt, v, "parent");
  return v < 0 || nt_kind(nt, v) == NK_ConstantReadNode;
}
/* A statement `x = <static constant>`: its constant node, or -1. */
static int const_local_write_value(const NodeTable *nt, int w) {
  if (nt_kind(nt, w) != NK_LocalVariableWriteNode || nt_int(nt, w, "depth", 0) != 0) return -1;
  int v = nt_ref(nt, w, "value");
  return v >= 0 && nt_is_const_ref_kind(nt_kind(nt, v)) && const_local_static_ref(nt, v) ? v : -1;
}

/* For argument arg of a mixin statement at bb[at]: a local the same
   statement list wrote from a constant, `m = M`, at the same depth, with
   only such writes of locals between it and the mixin (nothing between
   rebinds M, so M names at the mixin the module m holds), and which its
   scope writes no other value to. Its constant node, or -1. */
static int const_local_mixin_value(const NodeTable *nt, const int *bb, int at, int scope, int arg) {
  if (nt_kind(nt, arg) != NK_LocalVariableReadNode || nt_int(nt, arg, "depth", 0) != 0) return -1;
  const char *ln = nt_str(nt, arg, "name");
  for (int i = at - 1; ln && i >= 0; i--) {
    int v = const_local_write_value(nt, bb[i]);
    if (v < 0) return -1;
    if (!sp_streq(nt_str(nt, bb[i], "name"), ln)) continue;
    return const_local_writes(nt, scope, ln, scope) == 1 ? v : -1;
  }
  return -1;
}

/* `include m` (extend, prepend; on a receiver too: `base.include m`) as a
   statement, some argument of it a local const_local_mixin_value finds the
   constant of. Action View's UrlHelper hook writes
   `navigation_helper = NavigationHelper; base.include navigation_helper`, so
   that a documentation tool does not read the include as a dependency. The
   call's statement list, its index there and the locals' scope, or 0. */
static int const_local_mixin_site(Compiler *c, LowerCtx *lc, int call, const int **bb, int *at, int *scope) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  if (!nm || !(sp_streq(nm, "include") || sp_streq(nm, "extend") || sp_streq(nm, "prepend"))) return 0;
  int ac = 0;
  const int *av = nt_call_args(nt, call, &ac);
  const int *par = lower_parents(c, lc);
  int list = par ? par[call] : -1;
  if (ac < 1 || list < 0 || nt_kind(nt, list) != NK_StatementsNode) return 0;
  int bn = 0;
  *bb = nt_arr(nt, list, "body", &bn);
  *at = -1;
  for (int i = 0; i < bn && *at < 0; i++) if ((*bb)[i] == call) *at = i;
  if (*at < 0) return 0;
  int s = par[list];
  while (s >= 0 && !nt_is_scope_owner_kind(nt_kind(nt, s)) && nt_kind(nt, s) != NK_BlockNode &&
         nt_kind(nt, s) != NK_LambdaNode && nt_kind(nt, s) != NK_ProgramNode)
    s = par[s];
  if (s < 0) return 0;
  *scope = s;
  for (int a = 0; a < ac; a++) if (const_local_mixin_value(nt, *bb, *at, s, av[a]) >= 0) return 1;
  return 0;
}
int desugar_const_local_mixin_left(Compiler *c, LowerCtx *lc, int id) {
  const int *bb;
  int at, scope;
  return const_local_mixin_site(c, lc, id, &bb, &at, &scope);
}
/* every such argument takes a copy of its constant node */
int desugar_const_local_mixin_at(Compiler *c, LowerCtx *lc, int id) {
  NodeTable *nt = (NodeTable *)c->nt;
  const int *bb;
  int at, scope;
  if (!const_local_mixin_site(c, lc, id, &bb, &at, &scope)) return 0;
  int args = nt_ref(nt, id, "arguments"), ac = 0;
  const int *av = nt_arr(nt, args, "arguments", &ac);
  int *nv = sp_xmalloc(sizeof(int) * (size_t)ac * 2), *vals = nv + ac, changed = 0;
  memcpy(nv, av, sizeof(int) * (size_t)ac);
  /* (every argument's constant first: a clone may move the table bb reads) */
  for (int a = 0; a < ac; a++) vals[a] = const_local_mixin_value(nt, bb, at, scope, nv[a]);
  for (int a = 0; a < ac; a++) {
    int k = vals[a] >= 0 ? nt_clone_subtree(nt, vals[a]) : -1;
    if (k >= 0) nv[a] = k, changed = 1;
  }
  if (changed) nt_node_set_arr(nt, args, "arguments", nv, ac);
  free(nv);
  return changed;
}

/* What the graft asks of the whole program, once per step (HostStep): a
   program that hooks or reopens what a graft would bypass grafts nothing,
   asked at the step's first candidate (sce_program_reflects_scoped), and
   the classes whose own hooks see their definitions. */
struct SceFacts {
  int gate;          /* -1 until asked */
  SceScoped scoped;
  SceIx ix;
  SceConsts consts;
  /* the body whose statements below vis_upto were last read for a bare
     visibility call, and whether one was: the splices of a step into one
     body come in order, so each reads on from the last */
  int vis_body, vis_upto, vis;
};
static struct SceFacts *sce_facts(HostStep *h) {
  if (!h->sce) {
    h->sce = sp_xcalloc(1, sizeof *h->sce);
    h->sce->gate = -1;
    h->sce->vis_body = -1;
  }
  return h->sce;
}
void sce_facts_free(struct SceFacts *f) {
  if (!f) return;
  sce_scoped_free(&f->scoped);
  sce_ix_free(&f->ix);
  sce_consts_free(&f->consts);
  free(f);
}
/* Does a literal part of the String to evaluate, str, contain the name? */
static int sce_text_mentions(const NodeTable *nt, int str, const char *name) {
  if (nt_kind(nt, str) == NK_StringNode) return strstr(nt_str(nt, str, "content") ? nt_str(nt, str, "content") : "", name) != NULL;
  int pn = 0; const int *parts = nt_kind(nt, str) == NK_InterpolatedStringNode ? nt_arr(nt, str, "parts", &pn) : NULL;
  for (int q = 0; parts && q < pn; q++) {
    const char *t = nt_kind(nt, parts[q]) == NK_StringNode ? nt_str(nt, parts[q], "content") : NULL;
    if (t && strstr(t, name)) return 1;
  }
  return 0;
}
/* Does the program give Symbol or String a conversion of its own that the text str runs on the loop variable:
   Symbol#to_s for a plain `#{n}` (a String's interpolation calls nothing), and to_s, upcase, downcase or
   capitalize of either for a part that is a call? The graft writes the element's text with the builtin's. */
static int sce_name_conversion_changed(const NodeTable *nt, int str) {
  static const char *const CONV[] = { "to_s", "upcase", "downcase", "capitalize", NULL };
  int pn = 0, calls = 0;
  const int *parts = str >= 0 && nt_kind(nt, str) == NK_InterpolatedStringNode ? nt_arr(nt, str, "parts", &pn) : NULL;
  for (int q = 0; parts && q < pn; q++) {
    if (nt_kind(nt, parts[q]) != NK_EmbeddedStatementsNode) continue;
    int es = nt_ref(nt, parts[q], "statements"), en = 0;
    const int *eb = es >= 0 ? nt_arr(nt, es, "body", &en) : NULL;
    if (en != 1 || nt_kind(nt, eb[0]) != NK_LocalVariableReadNode) calls = 1;
  }
  if (core_method_redefined(nt, "Symbol", "to_s")) return 1;
  for (int k = 0; calls && CONV[k]; k++)
    if (core_method_redefined(nt, "Symbol", CONV[k]) || core_method_redefined(nt, "String", CONV[k])) return 1;
  return 0;
}
/* The statements body[at..at + n) of a class or module body (owner's): a
   class_eval of text known now becomes the text's statements, in place,
   run in the frame whose locals are `locals` (comma-joined; NULL: a frame
   not known), of which the frame does not keep `gone`: the owner's for its
   own code, a hook's for the code a hook spliced. A bare `private` before
   them, in the body as written (not one a graft brought in), keeps every
   graft out. The count the n statements become; *changed when the body
   changed. */
/* The public methods of a String (what `"x".respond_to?(name)` answers true for in the CRuby this follows) */
static int sce_string_responds(const char *nm) {
  static const char *const names[] = { "!", "!=", "!~", "%", "*", "+", "+@", "-@", "<", "<<", "<=", "<=>", "==", "===", "=~", ">", ">=", "[]", "[]=", "__id__", "__send__", "append_as_bytes", "ascii_only?", "b", "between?", "byteindex", "byterindex", "bytes", "bytesize", "byteslice", "bytesplice", "capitalize", "capitalize!", "casecmp", "casecmp?", "center", "chars", "chomp", "chomp!", "chop", "chop!", "chr", "clamp", "class", "clear", "clone", "codepoints", "concat", "count", "crypt", "dedup", "define_singleton_method", "delete", "delete!", "delete_prefix", "delete_prefix!", "delete_suffix", "delete_suffix!", "display", "downcase", "downcase!", "dump", "dup", "each_byte", "each_char", "each_codepoint", "each_grapheme_cluster", "each_line", "empty?", "encode", "encode!", "encoding", "end_with?", "enum_for", "eql?", "equal?", "extend", "force_encoding", "freeze", "frozen?", "getbyte", "grapheme_clusters", "gsub", "gsub!", "hash", "hex", "include?", "index", "insert", "inspect", "instance_eval", "instance_exec", "instance_of?", "instance_variable_defined?", "instance_variable_get", "instance_variable_set", "instance_variables", "intern", "is_a?", "itself", "kind_of?", "length", "lines", "ljust", "lstrip", "lstrip!", "match", "match?", "method", "methods", "next", "next!", "nil?", "object_id", "oct", "ord", "partition", "prepend", "private_methods", "protected_methods", "public_method", "public_methods", "public_send", "remove_instance_variable", "replace", "respond_to?", "reverse", "reverse!", "rindex", "rjust", "rpartition", "rstrip", "rstrip!", "scan", "scrub", "scrub!", "send", "setbyte", "singleton_class", "singleton_method", "singleton_methods", "size", "slice", "slice!", "split", "squeeze", "squeeze!", "start_with?", "strip", "strip!", "sub", "sub!", "succ", "succ!", "sum", "swapcase", "swapcase!", "tap", "then", "to_c", "to_enum", "to_f", "to_i", "to_r", "to_s", "to_str", "to_sym", "tr", "tr!", "tr_s", "tr_s!", "undump", "unicode_normalize", "unicode_normalize!", "unicode_normalized?", "unpack", "unpack1", "upcase", "upcase!", "upto", "valid_encoding?", "yield_self", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* The leaf name node i writes a constant under, or NULL; *value its value, -1 where the write does not say one */
static const char *sce_const_written(const NodeTable *nt, int i, int *value) {
  NodeKind k = nt_kind(nt, i);
  *value = -1;
  if (k == NK_ConstantTargetNode || k == NK_ConstantPathTargetNode) return nt_str(nt, i, "name");
  if (k == NK_ConstantWriteNode || k == NK_ConstantOrWriteNode || k == NK_ConstantAndWriteNode) {
    *value = nt_ref(nt, i, "value");
    return nt_str(nt, i, "name");
  }
  if (k == NK_ConstantPathWriteNode || k == NK_ConstantPathOrWriteNode || k == NK_ConstantPathAndWriteNode) {
    int t = nt_ref(nt, i, "target");
    *value = nt_ref(nt, i, "value");
    return t >= 0 ? nt_str(nt, t, "name") : NULL;
  }
  return NULL;
}
/* The names the guarded graft's check asks about, each table sorted by name: the constant writes, the modules
   include, prepend and extend name, the classes and modules opened, and the local variable writes. Built once
   per guarded loop. seen marks a name already followed in the running query. */
typedef struct { const char *name; int node, value; unsigned seen; } SceEnt;
typedef struct { SceEnt *e; int n, cap; } SceTab;
static struct { SceTab consts, aliases, mixes, opens, locals; unsigned stamp, mix_stamp; int unread, own_new; } g_sce_idx;
static void sce_tab_add(SceTab *t, const char *name, int node, int value) {
  if (!name) return;
  if (t->n == t->cap) {
    t->cap = t->cap ? t->cap * 2 : 64;
    t->e = sp_xrealloc(t->e, sizeof(SceEnt) * (size_t)t->cap);
  }
  t->e[t->n++] = (SceEnt){ name, node, value, 0 };
}
static int sce_ent_cmp(const void *a, const void *b) {
  const SceEnt *x = a, *y = b;
  int d = strcmp(x->name, y->name);
  return d ? d : x->node - y->node;
}
/* the first entry of name, or -1 */
static int sce_tab_find(const SceTab *t, const char *name) {
  int lo = 0, hi = t->n;
  while (lo < hi) {
    int m = lo + (hi - lo) / 2;
    if (strcmp(t->e[m].name, name) < 0) lo = m + 1; else hi = m;
  }
  return lo < t->n && sp_streq(t->e[lo].name, name) ? lo : -1;
}
static void sce_idx_free(void) {
  free(g_sce_idx.consts.e); free(g_sce_idx.aliases.e); free(g_sce_idx.mixes.e); free(g_sce_idx.opens.e); free(g_sce_idx.locals.e);
  memset(&g_sce_idx, 0, sizeof g_sce_idx);
}
/* The name `send(:name, ...)` calls, else the call's own; *at the first argument that is the callee's */
static const char *sce_sent_name(const NodeTable *nt, int i, int *at) {
  const char *cn = nt_str(nt, i, "name");
  int an = 0;
  const int *av = nt_call_args(nt, i, &an);
  *at = 0;
  if (cn && (sp_streq(cn, "send") || sp_streq(cn, "__send__") || sp_streq(cn, "public_send")) && an > 0 &&
      (nt_kind(nt, av[0]) == NK_SymbolNode || nt_kind(nt, av[0]) == NK_StringNode))
    *at = 1, cn = nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_SymbolNode ? "value" : "content");
  return cn;
}
static int sce_local_kind(NodeKind k) {
  return k == NK_LocalVariableWriteNode || k == NK_LocalVariableTargetNode || k == NK_LocalVariableAndWriteNode ||
         k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableOperatorWriteNode || k == NK_BlockLocalVariableNode ||
         k == NK_BlockParameterNode || k == NK_KeywordRestParameterNode || k == NK_OptionalKeywordParameterNode ||
         k == NK_OptionalParameterNode || k == NK_RequiredKeywordParameterNode || k == NK_RequiredParameterNode ||
         k == NK_RestParameterNode;
}
static void sce_idx_build(const NodeTable *nt) {
  sce_idx_free();
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    int v = -1;
    const char *w = sce_const_written(nt, i, &v);
    if (w) sce_tab_add(&g_sce_idx.consts, w, i, v);
    if (w && v >= 0 && (nt_kind(nt, v) == NK_ConstantReadNode || nt_kind(nt, v) == NK_ConstantPathNode))
      sce_tab_add(&g_sce_idx.aliases, nt_str(nt, v, "name"), i, -1);   /* (keyed by the name given away) */
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int cp = nt_ref(nt, i, "constant_path");
      if (cp >= 0) sce_tab_add(&g_sce_idx.opens, nt_str(nt, cp, "name"), i, -1);
    }
    else if (sce_local_kind(k))
      sce_tab_add(&g_sce_idx.locals, nt_str(nt, i, "name"), i, k == NK_LocalVariableWriteNode ? nt_ref(nt, i, "value") : -1);
    else if (k == NK_DefNode && nt_ref(nt, i, "receiver") >= 0 && sp_streq(nt_str(nt, i, "name"), "new"))
      g_sce_idx.own_new = 1;
    if (k != NK_CallNode) continue;
    int at = 0, an = 0;
    const char *cn = sce_sent_name(nt, i, &at);
    const int *av = nt_call_args(nt, i, &an);
    if (!cn) continue;
    if (sp_streq(cn, "const_set") && an == at + 2) {
      NodeKind ak = nt_kind(nt, av[at]);
      w = ak == NK_SymbolNode ? nt_str(nt, av[at], "value") : ak == NK_StringNode ? nt_str(nt, av[at], "content") : NULL;
      if (w) sce_tab_add(&g_sce_idx.consts, w, i, av[at + 1]);
      else g_sce_idx.unread = 1;
    }
    else if (sp_streq(cn, "include") || sp_streq(cn, "prepend") || sp_streq(cn, "extend"))
      for (int a = at; a < an; a++) {
        NodeKind ak = nt_kind(nt, av[a]);
        if (ak == NK_ConstantReadNode || ak == NK_ConstantPathNode) sce_tab_add(&g_sce_idx.mixes, nt_str(nt, av[a], "name"), i, -1);
      }
  }
  SceTab *tabs[] = { &g_sce_idx.consts, &g_sce_idx.aliases, &g_sce_idx.mixes, &g_sce_idx.opens, &g_sce_idx.locals };
  for (int t = 0; t < 5; t++) if (tabs[t]->n) qsort(tabs[t]->e, (size_t)tabs[t]->n, sizeof(SceEnt), sce_ent_cmp);
}
/* A literal, which is never String or an ancestor */
static int sce_literal_value(NodeKind k) {
  return k == NK_StringNode || k == NK_InterpolatedStringNode || k == NK_IntegerNode || k == NK_FloatNode ||
         k == NK_SymbolNode || k == NK_ArrayNode || k == NK_HashNode || k == NK_RangeNode ||
         k == NK_RegularExpressionNode || k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode;
}
/* `Struct.new(...)`, `Class.new(...)` or `Data.define(...)`: a class of its own */
static int sce_fresh_class(const NodeTable *nt, int v) {
  if (v < 0 || nt_kind(nt, v) != NK_CallNode) return 0;
  const char *cn = nt_str(nt, v, "name");
  int rcv = nt_ref(nt, v, "receiver");
  const char *rn = rcv >= 0 && nt_kind(nt, rcv) == NK_ConstantReadNode ? nt_str(nt, rcv, "name") : NULL;
  if (!cn || !rn || sce_tab_find(&g_sce_idx.consts, rn) >= 0) return 0;
  return sp_streq(cn, "new") ? sp_streq(rn, "Struct") || sp_streq(rn, "Class")
                             : sp_streq(cn, "define") && sp_streq(rn, "Data");
}
/* May the constant named n hold String or an ancestor of it? By each write of that name, wherever it is
   (`S = String`, `Box::S ||= String`); a value that is neither a literal, a new class nor another constant may,
   and so may a name a multiple assignment or an unreadable const_set gives. */
static int sce_const_may_be_string(const NodeTable *nt, const char *n) {
  static const char *const open_cls[] = { "String", "Object", "Kernel", "BasicObject", "Comparable", NULL };
  for (int j = 0; open_cls[j]; j++) if (sp_streq(n, open_cls[j])) return 1;
  if (g_sce_idx.unread) return 1;
  int i = sce_tab_find(&g_sce_idx.consts, n);
  if (i < 0 || g_sce_idx.consts.e[i].seen == g_sce_idx.stamp) return 0;
  g_sce_idx.consts.e[i].seen = g_sce_idx.stamp;
  for (; i < g_sce_idx.consts.n && sp_streq(g_sce_idx.consts.e[i].name, n); i++) {
    int v = g_sce_idx.consts.e[i].value;
    NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
    if (v >= 0 && (sce_literal_value(vk) || sce_fresh_class(nt, v))) continue;
    if (v < 0 || (vk != NK_ConstantReadNode && vk != NK_ConstantPathNode)) return 1;
    if (sce_const_may_be_string(nt, nt_str(nt, v, "name"))) return 1;
  }
  return 0;
}
static int sce_names_string_class(const NodeTable *nt, int cp) {
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NilNode;
  const char *n = k == NK_ConstantReadNode || k == NK_ConstantPathNode ? nt_str(nt, cp, "name") : NULL;
  g_sce_idx.stamp++;
  return n && sce_const_may_be_string(nt, n);
}
static int sce_name_in(const char *n, const char *const *list) {
  for (int j = 0; n && list[j]; j++) if (sp_streq(n, list[j])) return 1;
  return 0;
}
/* The name of cp where it is a top-level constant as written (`Module`, `::Class`), else NULL */
static const char *sce_meta_name(const NodeTable *nt, int cp) {
  NodeKind k = cp >= 0 ? nt_kind(nt, cp) : NK_NilNode;
  if (k != NK_ConstantReadNode && !(k == NK_ConstantPathNode && nt_ref(nt, cp, "parent") < 0)) return NULL;
  const char *n = nt_str(nt, cp, "name");
  return n && (sp_streq(n, "Module") || sp_streq(n, "Class") || sp_streq(n, CLASS_REOPEN_NAME)) ? n : NULL;
}
static int sce_body_acts_on_string(const NodeTable *nt, int d, const int *par);
/* Is module `name` mixed into String, an ancestor, Module or Class, or into a module that is? */
static int sce_mixed_into_string(const NodeTable *nt, const char *name, const int *par) {
  if (!name) return 0;
  /* (`X = Me; include X` mixes Me in) */
  for (int k = sce_tab_find(&g_sce_idx.aliases, name);
       k >= 0 && k < g_sce_idx.aliases.n && sp_streq(g_sce_idx.aliases.e[k].name, name); k++) {
    if (g_sce_idx.aliases.e[k].seen == g_sce_idx.mix_stamp) continue;
    g_sce_idx.aliases.e[k].seen = g_sce_idx.mix_stamp;
    int v = -1;
    if (sce_mixed_into_string(nt, sce_const_written(nt, g_sce_idx.aliases.e[k].node, &v), par)) return 1;
  }
  int m = sce_tab_find(&g_sce_idx.mixes, name);
  if (m < 0 || g_sce_idx.mixes.e[m].seen == g_sce_idx.mix_stamp) return 0;
  g_sce_idx.mixes.e[m].seen = g_sce_idx.mix_stamp;
  for (; m < g_sce_idx.mixes.n && sp_streq(g_sce_idx.mixes.e[m].name, name); m++) {
    int i = g_sce_idx.mixes.e[m].node;
    int rcv = nt_ref(nt, i, "receiver");
    if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) {
      if (sce_names_string_class(nt, rcv) || sce_meta_name(nt, rcv)) return 1;
      continue;
    }
    int d = par[i];
    while (d >= 0 && nt_kind(nt, d) != NK_ClassNode && nt_kind(nt, d) != NK_ModuleNode) d = par[d];
    if (d < 0 || sce_body_acts_on_string(nt, d, par)) return 1;
  }
  return 0;
}
/* May a method or statement in the class or module body d change what a String answers? */
static int sce_body_acts_on_string(const NodeTable *nt, int d, const int *par) {
  int cp = nt_ref(nt, d, "constant_path");
  if (sce_names_string_class(nt, cp)) return 1;
  if (sce_meta_name(nt, cp)) {
    for (int o = par[d]; o >= 0; o = par[o])   /* (`module Digest; class Class` is another class) */
      if (nt_kind(nt, o) == NK_ClassNode || nt_kind(nt, o) == NK_ModuleNode) return nt_kind(nt, cp) == NK_ConstantPathNode;
    return 1;
  }
  return nt_kind(nt, d) == NK_ModuleNode && cp >= 0 && sce_mixed_into_string(nt, nt_str(nt, cp, "name"), par);
}
static int sce_body_acts(const NodeTable *nt, int d, const int *par) {
  g_sce_idx.mix_stamp++;
  return sce_body_acts_on_string(nt, d, par);
}
/* Is the class or module name also assigned through a path, or by anything but `NAME = OtherConstant`? */
static int sce_name_reassigned(const NodeTable *nt, const char *name) {
  for (int i = name ? sce_tab_find(&g_sce_idx.consts, name) : -1;
       i >= 0 && i < g_sce_idx.consts.n && sp_streq(g_sce_idx.consts.e[i].name, name); i++) {
    int v = g_sce_idx.consts.e[i].value, w = g_sce_idx.consts.e[i].node;
    NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
    if (nt_kind(nt, w) != NK_ConstantWriteNode) return 1;
    if (vk != NK_ConstantReadNode && vk != NK_ConstantPathNode && !sce_fresh_class(nt, v)) return 1;
  }
  return 0;
}
/* a top-level def of nm makes a private method of Object, which hides an inherited String method */
static int sce_top_level_def(const NodeTable *nt, const char *nm, const int *par) {
  for (int i = 0; i < nt->count; i++) {
    if (nt_kind(nt, i) != NK_DefNode || nt_ref(nt, i, "receiver") >= 0 || !sp_streq(nt_str(nt, i, "name"), nm)) continue;
    int d = par[i];
    while (d >= 0 && !nt_is_class_or_mod_kind(nt_kind(nt, d)) && nt_kind(nt, d) != NK_SingletonClassNode) d = par[d];
    if (d < 0) return 1;
  }
  return 0;
}
/* The public methods a String has from Kernel, Object, Comparable and BasicObject */
static int sce_string_inherits(const char *nm) {
  static const char *const names[] = { "!", "!=", "!~", "<", "<=", ">", ">=", "__id__", "__send__", "between?", "clamp", "class", "clone", "define_singleton_method", "display", "enum_for", "equal?", "extend", "frozen?", "instance_eval", "instance_exec", "instance_of?", "instance_variable_defined?", "instance_variable_get", "instance_variable_set", "instance_variables", "is_a?", "itself", "kind_of?", "method", "methods", "nil?", "object_id", "private_methods", "protected_methods", "public_method", "public_methods", "public_send", "remove_instance_variable", "respond_to?", "send", "singleton_class", "singleton_method", "singleton_methods", "tap", "then", "to_enum", "yield_self", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* Is cp a bare constant naming a class or module the program opens or makes, other than String and its
   ancestors, and written by nothing else? A qualified receiver (`Box::S`) may be another constant of that
   last name. */
static int sce_names_own_class(const NodeTable *nt, int cp, const int *par) {
  if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode || sce_names_string_class(nt, cp) || sce_meta_name(nt, cp)) return 0;
  const char *n = nt_str(nt, cp, "name");
  g_sce_idx.mix_stamp++;
  if (!n || g_sce_idx.unread || sce_mixed_into_string(nt, n, par)) return 0;
  int w = sce_tab_find(&g_sce_idx.consts, n);
  if (w < 0) return sce_tab_find(&g_sce_idx.opens, n) >= 0;
  for (; w < g_sce_idx.consts.n && sp_streq(g_sce_idx.consts.e[w].name, n); w++)
    if (!sce_fresh_class(nt, g_sce_idx.consts.e[w].value)) return 0;
  return 1;
}
/* Is e `new` in a class method of the program's own class, or `Own.new`? */
static int sce_new_of_own(const NodeTable *nt, int e, const int *par) {
  if (e < 0 || g_sce_idx.own_new || nt_kind(nt, e) != NK_CallNode || !sp_streq(nt_str(nt, e, "name"), "new")) return 0;
  int rcv = nt_ref(nt, e, "receiver");
  if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) return sce_names_own_class(nt, rcv, par);
  int d = par[e];
  while (d >= 0 && nt_kind(nt, d) != NK_DefNode) d = par[d];
  if (d < 0 || nt_ref(nt, d, "receiver") < 0 || nt_kind(nt, nt_ref(nt, d, "receiver")) != NK_SelfNode) return 0;
  while (d >= 0 && nt_kind(nt, d) != NK_ClassNode && nt_kind(nt, d) != NK_ModuleNode) d = par[d];
  return d >= 0 && nt_kind(nt, d) == NK_ClassNode && !sce_body_acts(nt, d, par);
}
/* Is e known to be an instance of a program class: such a `new`, or a local each of whose writes is one? */
static int sce_own_instance(const NodeTable *nt, int e, const int *par) {
  if (e < 0) return 0;
  if (nt_kind(nt, e) != NK_LocalVariableReadNode) return sce_new_of_own(nt, e, par);
  const char *n = nt_str(nt, e, "name");
  int i = n ? sce_tab_find(&g_sce_idx.locals, n) : -1;
  if (i < 0) return 0;
  for (; i < g_sce_idx.locals.n && sp_streq(g_sce_idx.locals.e[i].name, n); i++)
    if (!sce_new_of_own(nt, g_sce_idx.locals.e[i].value, par)) return 0;
  return 1;
}
static const char *const sce_eval_family[] = { "class_eval", "module_eval", "class_exec", "module_exec",
                                               "instance_eval", "instance_exec", "refine", NULL };
/* May node i act on String or an ancestor when it names no receiver: at the top level (Object), in a class or
   module body of one, or in an eval block on a receiver that is not the program's own class? */
static int sce_self_may_be_string(const NodeTable *nt, int i, const int *par) {
  for (int d = par[i]; d >= 0; d = par[d]) {
    NodeKind k = nt_kind(nt, d);
    if (k == NK_ClassNode || k == NK_ModuleNode) return sce_body_acts(nt, d, par);
    if (k == NK_CallNode && nt_ref(nt, d, "block") >= 0 && sp_streq(nt_str(nt, d, "name"), "new")) {
      int rcv = nt_ref(nt, d, "receiver");
      if (rcv >= 0 && nt_kind(nt, rcv) == NK_ConstantReadNode && sp_streq(nt_str(nt, rcv, "name"), "Module")) return 1;
    }
    if (k == NK_CallNode && sce_name_in(nt_str(nt, d, "name"), sce_eval_family)) {
      int rcv = nt_ref(nt, d, "receiver");
      if (rcv >= 0 && nt_kind(nt, rcv) != NK_SelfNode) return !sce_names_own_class(nt, rcv, par);
    }
  }
  return 1;
}
/* Does a def of nm, a respond_to_missing? or method_missing def, or an alias stand where it can reach a String?
   A body of another program class or module may hold any of them. (define_method and alias_method are calls,
   which sce_string_untouched reads.) */
static int sce_program_defs_name(const NodeTable *nt, const char *nm, const int *par) {
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    if (k == NK_DefNode) {
      const char *dn = nt_str(nt, i, "name");
      if (nt_ref(nt, i, "receiver") >= 0 || !dn) continue;
      /* (json gives Object a to_json that no body written here shows) */
      if (sp_streq(dn, nm) && sp_streq(nm, "to_json")) return 1;
      if ((sp_streq(dn, nm) || sp_streq(dn, "respond_to_missing?") || sp_streq(dn, "method_missing")) &&
          sce_self_may_be_string(nt, i, par))
        return 1;
    }
    else if (k == NK_AliasMethodNode && sce_self_may_be_string(nt, i, par)) return 1;
  }
  return 0;
}
/* Is the value of the loop statement st used: as the last statement of a class or module body whose value is
   read or tested (`x = class B; ...; end`, `if (class B; ...; end)`)? The graft leaves that body another value
   than the loop's list. */
static int sce_body_value_read(const NodeTable *nt, const int *par, int st) {
  for (int cur = st, p = par[st]; p >= 0; cur = p, p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_StatementsNode) {
      int n = 0;
      const int *sv = nt_arr(nt, p, "body", &n);
      if (n && sv[n - 1] != cur) return 0;
    }
    else if (k == NK_ProgramNode) return 0;
    else if (k == NK_IfNode || k == NK_UnlessNode) {
      if (nt_ref(nt, p, "predicate") == cur) return 1;
    }
    else if (!nt_is_class_or_mod_kind(k) && k != NK_SingletonClassNode && k != NK_ElseNode && k != NK_BeginNode &&
             k != NK_ParenthesesNode)
      return 1;
  }
  return 0;
}
/* Is str one literal whose code only makes a proc that assigns and reads variables (`proc { |m| $~ = m }`)? It
   can then define and change nothing. */
static int sce_inert_eval_text(const NodeTable *nt, int str) {
  if (str < 0 || nt_kind(nt, str) != NK_StringNode || !nt_str(nt, str, "content")) return 0;
  SnipFrame sf = { .line = 1, .path = "(eval)" };
  NodeTable *in = sp_parse_snippet_in(nt_str(nt, str, "content"), &sf);
  if (!in) return 0;
  int ok = 1;
  for (int i = 0; ok && i < in->count; i++) {
    NodeKind k = nt_kind(in, i);
    if (k == NK_CallNode) {
      const char *cn = nt_str(in, i, "name");
      int an = 0;
      (void)nt_call_args(in, i, &an);
      ok = cn && nt_ref(in, i, "receiver") < 0 && an == 0 && (sp_streq(cn, "proc") || sp_streq(cn, "lambda"));
    }
    else ok = k == NK_ProgramNode || k == NK_StatementsNode || k == NK_BlockNode || k == NK_BlockParametersNode ||
              k == NK_ParametersNode || k == NK_RequiredParameterNode || k == NK_GlobalVariableWriteNode ||
              k == NK_GlobalVariableReadNode || k == NK_LocalVariableReadNode || k == NK_NilNode;
  }
  nt_free(in);
  return ok;
}
/* Is i a `private`, `protected`, `public` or `module_function` with nothing after it, a statement of a class or
   module body? It changes only what is defined under it. */
static int sce_bare_section(const NodeTable *nt, int i) {
  if (nt_kind(nt, i) != NK_CallNode || nt_ref(nt, i, "receiver") >= 0 || nt_ref(nt, i, "block") >= 0) return 0;
  const char *cn = nt_str(nt, i, "name");
  int an = 0;
  (void)nt_call_args(nt, i, &an);
  return cn && an == 0 && (sp_streq(cn, "private") || sp_streq(cn, "protected") || sp_streq(cn, "public") ||
                           sp_streq(cn, "module_function"));
}
/* Does a body that can reach a String hold only defs, and sections with no String method defined under them? */
static int sce_body_only_adds(const NodeTable *nt, int body) {
  if (nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0, hidden = 0;
  const int *st = nt_arr(nt, body, "body", &n);
  for (int j = 0; j < n; j++) {
    if (sce_bare_section(nt, st[j])) { hidden = !sp_streq(nt_str(nt, st[j], "name"), "public"); continue; }
    if (nt_kind(nt, st[j]) != NK_DefNode) return 0;
    const char *dn = nt_str(nt, st[j], "name");
    if (hidden && (!dn || sce_string_responds(dn) || sce_string_inherits(dn))) return 0;
  }
  return 1;
}
static int sce_module_name(const NodeTable *nt, const char *name) {
  for (int i = name ? sce_tab_find(&g_sce_idx.opens, name) : -1;
       i >= 0 && i < g_sce_idx.opens.n && sp_streq(g_sce_idx.opens.e[i].name, name); i++)
    if (nt_kind(nt, g_sce_idx.opens.e[i].node) == NK_ModuleNode) return 1;
  return 0;
}
/* Is what a String answers to respond_to? surely as CRuby's own classes have it? No visibility call, bare
   visibility section, attr_*, undef or removal reaches String or an ancestor, and no reopening of one holds
   anything but defs. */
static int sce_string_untouched(const NodeTable *nt, const int *par) {
  static const char *const unknown[] = { "private", "protected", "public", "attr", "attr_reader", "attr_writer",
                                         "attr_accessor", "undef_method", "remove_method", "alias_method",
                                         "define_method", NULL };
  static const char *const more[] = { "module_function", "include", "prepend", "extend", NULL };
  static const char *const answers[] = { "respond_to?", "respond_to_missing?", "method_missing", NULL };
  static const char *const getters[] = { "method", "public_method", "instance_method", "public_instance_method", NULL };
  for (int i = 0; i < nt->count; i++) {
    NodeKind k = nt_kind(nt, i);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      int body = nt_ref(nt, i, "body"), cp = nt_ref(nt, i, "constant_path");
      if (cp >= 0 && sce_name_reassigned(nt, nt_str(nt, cp, "name"))) return 0;
      if (body < 0 || !sce_body_acts(nt, i, par)) continue;
      if (!sce_body_only_adds(nt, body)) return 0;
    }
    else if (k == NK_DefNode) {
      /* (a String asks these of each ancestor) */
      if (nt_ref(nt, i, "receiver") < 0 && sce_name_in(nt_str(nt, i, "name"), answers) && sce_self_may_be_string(nt, i, par))
        return 0;
    }
    else if (k == NK_UndefNode) {
      if (sce_self_may_be_string(nt, i, par)) return 0;
    }
    else if (k == NK_CallNode) {
      const char *cn = nt_str(nt, i, "name");
      if (!cn) continue;
      /* (a section of a body is read with its body, above) */
      if (sce_bare_section(nt, i) && par[i] >= 0 && par[par[i]] >= 0 &&
          (nt_kind(nt, par[par[i]]) == NK_ClassNode || nt_kind(nt, par[par[i]]) == NK_ModuleNode))
        continue;
      int rcv = nt_ref(nt, i, "receiver"), an = 0;
      const int *av = nt_call_args(nt, i, &an);
      int self_rcv = rcv < 0 || nt_kind(nt, rcv) == NK_SelfNode;
      int on_string = !self_rcv && (sce_names_string_class(nt, rcv) || sce_meta_name(nt, rcv));
      int sent = 0;
      if (sp_streq(cn, "send") || sp_streq(cn, "__send__") || sp_streq(cn, "public_send")) {
        NodeKind ak = an > 0 ? nt_kind(nt, av[0]) : NK_NilNode;
        cn = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
        if (!cn) {
          if (on_string) return 0;
          /* (a computed name handed a module of the program may mix it in) */
          for (int a = 1; a < an; a++)
            if ((nt_kind(nt, av[a]) == NK_ConstantReadNode || nt_kind(nt, av[a]) == NK_ConstantPathNode) &&
                sce_module_name(nt, nt_str(nt, av[a], "name"))) return 0;
          continue;
        }
        sent = 1;
      }
      if (sp_streq(cn, "eval") && !(sent == 0 && an == 1 && sce_inert_eval_text(nt, av[0]))) return 0;
      /* (nor is what these put into the class they are handed read) */
      if (sp_streq(cn, "append_features") || sp_streq(cn, "prepend_features") ||
          sp_streq(cn, "extend_object")) return 0;
      if (sp_streq(cn, "refine") && an > sent) {
        NodeKind ak = nt_kind(nt, av[sent]);
        if ((ak != NK_ConstantReadNode && ak != NK_ConstantPathNode) || sce_names_string_class(nt, av[sent])) return 0;
      }
      if (sce_name_in(cn, getters) && an > sent) {
        NodeKind ak = nt_kind(nt, av[sent]);
        const char *of = ak == NK_SymbolNode ? nt_str(nt, av[sent], "value")
                         : ak == NK_StringNode ? nt_str(nt, av[sent], "content") : NULL;
        if (of && (sce_name_in(of, unknown) || sce_name_in(of, more))) return 0;
      }
      /* (an eval of a String or a passed block on a receiver that may hold String; a literal block is read where
         it stands) */
      if (sce_name_in(cn, sce_eval_family) && !self_rcv && !sce_names_own_class(nt, rcv, par) &&
          !sce_own_instance(nt, rcv, par)) {
        int blk = nt_ref(nt, i, "block");
        if (on_string || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
      }
      if (!sce_name_in(cn, unknown) && !sce_name_in(cn, more)) continue;
      if (sp_streq(cn, "include") || sp_streq(cn, "prepend") || sp_streq(cn, "extend")) {
        /* a module named by a constant is read where it is written (sce_mixed_into_string); any other is not */
        int named = 1;
        for (int a = sent; a < an; a++) {
          NodeKind ak = nt_kind(nt, av[a]);
          if (ak != NK_ConstantReadNode && ak != NK_ConstantPathNode && ak != NK_SelfNode) named = 0;
        }
        for (int a = sent; named && a < an; a++)
          for (int w = nt_kind(nt, av[a]) == NK_SelfNode ? -1 : sce_tab_find(&g_sce_idx.consts, nt_str(nt, av[a], "name"));
               w >= 0 && w < g_sce_idx.consts.n && sp_streq(g_sce_idx.consts.e[w].name, nt_str(nt, av[a], "name")); w++) {
            int v = g_sce_idx.consts.e[w].value;
            NodeKind vk = v >= 0 ? nt_kind(nt, v) : NK_NilNode;
            int module_new = vk == NK_CallNode && sp_streq(nt_str(nt, v, "name"), "new");
            if (vk != NK_ConstantReadNode && vk != NK_ConstantPathNode && !module_new) named = 0;
          }
        if (self_rcv) { if (!named && sce_self_may_be_string(nt, i, par)) return 0; }
        else if (on_string) return 0;
        /* (a module of the program, or a new one, put into a value that may be String) */
        else if (!sce_names_own_class(nt, rcv, par) && !sce_own_instance(nt, rcv, par))
          for (int a = sent; a < an; a++)
            if (sce_names_own_class(nt, av[a], par) || (nt_kind(nt, av[a]) == NK_CallNode && sp_streq(nt_str(nt, av[a], "name"), "new")))
              return 0;
        continue;
      }
      if (self_rcv) {
        if (sce_self_may_be_string(nt, i, par)) return 0;
      }
      else if (on_string || (sce_name_in(cn, unknown) && !sce_names_own_class(nt, rcv, par))) return 0;
    }
  }
  return 1;
}
/* `if V.respond_to?(V)` around the one class_eval statement of an each block over names (Rails' SafeBuffer: the
   loop's V names a String method or not): the class_eval statement, or -1. V is the block's parameter var. */
static int sce_respond_guard(const NodeTable *nt, int st, const char *var) {
  if (!var || nt_kind(nt, st) != NK_IfNode || nt_ref(nt, st, "subsequent") >= 0) return -1;
  int pred = nt_ref(nt, st, "predicate"), sts = nt_ref(nt, st, "statements");
  if (pred < 0 || sts < 0 || nt_kind(nt, sts) != NK_StatementsNode || nt_kind(nt, pred) != NK_CallNode) return -1;
  const char *pn = nt_str(nt, pred, "name");
  int rcv = nt_ref(nt, pred, "receiver"), an = 0; const int *av = nt_call_args(nt, pred, &an);
  if (!pn || !sp_streq(pn, "respond_to?") || rcv < 0 || an != 1 || !av || nt_ref(nt, pred, "block") >= 0 ||
      nt_call_block_arg(nt, pred) >= 0) return -1;
  if (nt_kind(nt, rcv) != NK_LocalVariableReadNode || nt_kind(nt, av[0]) != NK_LocalVariableReadNode) return -1;
  const char *a = nt_str(nt, rcv, "name"), *b = nt_str(nt, av[0], "name");
  if (!a || !b || !sp_streq(a, var) || !sp_streq(b, var)) return -1;
  int n = 0; const int *body = nt_arr(nt, sts, "body", &n);
  return n == 1 ? body[0] : -1;
}

static int sce_body(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals,
                    const char *gone, int *changed) {
  NodeTable *nt = (NodeTable *)c->nt;
  struct SceFacts *f = sce_facts(h);
  int bn = 0; const int *bb0 = nt_arr(nt, body, "body", &bn);
  if (at < 0 || n <= 0 || at + n > bn) return n;
  int vis = 0, from = 0;
  if (f->vis_body == body && f->vis_upto <= at) { vis = f->vis; from = f->vis_upto; }
  for (int i = from; i < at; i++) vis |= sce_bare_visibility(nt, bb0[i]);
  int *bb = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(bb, bb0 + at, sizeof(int) * (size_t)n);
  int *nb = NULL, nbn = 0, any = 0;
  SceScope scope = { 0 };   /* the frame, read at the first graft */
  int framed = 0, known = locals != NULL;
  for (int i = at; i < at + n; i++) {
    int st = bb[i - at];
    int *ins = NULL, nins = 0, ok = 0;
    vis |= sce_bare_visibility(nt, st);
    int str = vis ? -1 : sce_eval_string(nt, st);
    int each = !vis && str < 0 && nt_kind(nt, st) == NK_CallNode && nt_name_is(nt, st, SYM_EACH) && nt_ref(nt, st, "arguments") < 0;
    if ((str >= 0 || each) && f->gate < 0) f->gate = sce_program_reflects_scoped(c, nt, &f->ix, &f->scoped);
    if (f->gate > 0 || ((str >= 0 || each) && f->scoped.n > 0 && sce_scoped_reaches(&f->ix, nt, &f->scoped, owner))) { str = -1; each = 0; }
    if ((str >= 0 || each) && known && !framed) {
      sce_scope_of(nt, &scope, locals, 1);
      int g = gone ? sce_scope_find(&scope, gone) : -1;
      if (g >= 0) scope.to[g] = NULL;
    }
    framed |= str >= 0 || each;
    SceFrame fr = { &scope, known };
    sce_step_stmt = st;
    if (str >= 0) {
      char *text = sce_text(nt, str, NULL, NULL, 0);
      if (text) {
        int r = sce_graft(c, &fr, NULL, -1, text, st, NULL, &ins, &nins, NULL);
        ok = r >= 0;
        if (sce_where == SCE_STEP && r != -2) sce_pending_const_add(st, "*", 0);
        free(text);
      } else if (sce_where == SCE_STEP) {
        sce_pending_const_add(st, "*", 0);
      }
    }
    else if (each) {
      /* CONST.each do |v| class_eval "..." end, or %w(a b).each */
      int recv = nt_ref(nt, st, "receiver"), blk = nt_ref(nt, st, "block");
      const char *cname = recv >= 0 && nt_kind(nt, recv) == NK_ConstantReadNode ? nt_str(nt, recv, "name") : NULL;
      int bbody = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
      int pn = blk >= 0 ? nt_ref(nt, blk, "parameters") : -1;
      int inner = pn >= 0 ? nt_ref(nt, pn, "parameters") : -1;
      int rn = 0; const int *reqs = inner >= 0 ? nt_arr(nt, inner, "requireds", &rn) : NULL;
      const char *var = rn == 1 && reqs && nt_kind(nt, reqs[0]) == NK_RequiredParameterNode ? nt_str(nt, reqs[0], "name") : NULL;
      /* (one required parameter and no other: an optional one's default runs with the block, which the graft
         drops) */
      static const char *const MORE[] = { "optionals", "posts", "keywords", NULL };
      for (int m = 0; var && MORE[m]; m++) { int on = 0; (void)nt_arr(nt, inner, MORE[m], &on); if (on) var = NULL; }
      if (var && (nt_ref(nt, inner, "rest") >= 0 || nt_ref(nt, inner, "keyword_rest") >= 0 || nt_ref(nt, inner, "block") >= 0)) var = NULL;
      /* (the each that runs the block is the builtin Array's) */
      if (var && ct_table_each_changed_now(nt, "Array", "each")) var = NULL;
      int sn = 0; const int *ss = bbody >= 0 && nt_kind(nt, bbody) == NK_StatementsNode ? nt_arr(nt, bbody, "body", &sn) : NULL;
      int estr = sn == 1 ? sce_eval_string(nt, ss[0]) : -1;
      /* (an `if var.respond_to?(var)` around it: each element is asked here, of a String's builtin methods, the
         ones String does not answer for left out) */
      int guard = -1;
      if (estr < 0 && sn == 1 && var) {
        guard = sce_respond_guard(nt, ss[0], var);
        estr = guard >= 0 ? sce_eval_string(nt, guard) : -1;
        /* (nor a name the program may define: the list is of a String's methods as CRuby has them) */
        if (estr >= 0) sce_idx_build(nt);
        if (estr >= 0 && sce_program_defs_name(nt, "", comp_parent_map(c))) estr = -1;
        if (estr >= 0 && !sce_string_untouched(nt, comp_parent_map(c))) estr = -1;
        /* (the graft leaves no loop to answer its list) */
        if (estr >= 0 && (!ct_value_discarded(nt, comp_parent_map(c), st) ||
                          sce_body_value_read(nt, comp_parent_map(c), st))) estr = -1;
      }
      /* (and the text of an element is the builtin conversion's) */
      if (var && estr >= 0 && sce_name_conversion_changed(nt, estr)) var = NULL;
      /* (and the text leaves the list alone: one that names it may change it as the loop runs) */
      if (var && estr >= 0 && cname && sce_text_mentions(nt, estr, cname)) var = NULL;
      /* CONST.each, or the same over a literal list (`%w(a b).each`) */
      const char **elems = NULL;
      int ne = cname ? sce_const_elems(nt, &f->consts, body, i, cname, 0, &elems)
             : recv >= 0 ? sce_array_elems(nt, recv, &elems) : -1;
      /* (a constant another body or file gave its value, dmu_wide_const: a frozen list of names, or one the program
         only reads) */
      if (ne < 0 && cname && var && estr >= 0) {
        DmuWide wx = { 0 };
        int w = dmu_wide_const(c, &wx, recv), frozen = 0;
        dmu_wide_free(&wx);
        int tv = w >= 0 && !sce_write_aliased(nt, w) ? dmu_table_literal(nt, nt_ref(nt, w, "value"), &frozen) : -1;
        if (tv >= 0 && nt_kind(nt, tv) == NK_ArrayNode &&
            (frozen ? !ct_table_each_changed_now(nt, "Array", "freeze")
                    : sce_const_unmutated(nt, &f->consts, cname, 0, 1) && !sce_const_list_escapes(nt, &f->consts, cname)))
          ne = sce_array_elems(nt, tv, &elems);
      }
      /* (a Symbol list asks Symbol's methods, not String's) */
      if (guard >= 0 && ne >= 0 && sce_elems_symbols) ne = -1;
      if (var && estr >= 0 && ne >= 0) {
        /* the block's locals, which the graft outside it leaves */
        SceScope bs[2] = { scope, { 0 } };
        if (known) sce_scope_of(nt, &bs[1], nt_str(nt, blk, "locals"), 0);
        SceFrame bfr = { bs, known ? 2 : 0 };
        ok = 1;
        int texts = 0;   /* (a name the guard skips has no text) */
        /* (a mixed list's elements do not tell which each is) */
        char sigil = sce_elems_symbols == sce_elems_strings ? 0 : sce_elems_symbols ? ':' : '"';
        for (int e = 0; e < ne && (ok || sce_where == SCE_STEP); e++) {
          if (guard >= 0 && sce_string_inherits(elems[e]) && sce_top_level_def(nt, elems[e], comp_parent_map(c))) ok = 0;
          if (guard >= 0 && !sce_string_responds(elems[e])) {
            /* (a method of that name the program defines may be a String's: not decided here) */
            if (sce_program_defs_name(nt, elems[e], comp_parent_map(c))) ok = 0;
            continue;
          }
          char *text = sce_text(nt, estr, var, elems[e], sigil);
          /* the first step grafts nothing (-2), and reads each text of the
             loop for its names: a text it cannot make or parse leaves the
             statement unreadable to the load record */
          int only_defs = 1;
          sce_names_only = sce_where == SCE_STEP && texts++ > 0;
          int r = text ? sce_graft(c, &bfr, NULL, e, text, guard >= 0 ? guard : ss[0], NULL, &ins, &nins,
                                   guard >= 0 ? &only_defs : NULL) : -1;
          sce_names_only = 0;
          if (r < 0 || (guard >= 0 && !only_defs)) ok = 0;
          if (sce_where == SCE_STEP && r != -2) {
            sce_text_names_fail(st);
            sce_pending_const_add(st, "*", 0);
          }
          free(text);
        }
        sce_scope_free(&bs[1]);
      }
      sce_idx_free();
      free(elems);
    }
    if (ok) { for (int j = 0; j < nins; j++) xc_push(&nb, &nbn, ins[j]); any = 1; }
    else xc_push(&nb, &nbn, st);
    free(ins);
  }
  /* (a loop that grafts nothing leaves no statement, and nbn may be 0) */
  if (any) {
    /* the body with the range's statements in place of the n it had */
    int on = 0; const int *ob = nt_arr(nt, body, "body", &on);
    int *all = sp_xmalloc(sizeof(int) * (size_t)(on - n + nbn));
    memcpy(all, ob, sizeof(int) * (size_t)at);
    if (nbn) memcpy(all + at, nb, sizeof(int) * (size_t)nbn);
    memcpy(all + at + nbn, ob + at + n, sizeof(int) * (size_t)(on - at - n));
    nt_node_set_arr(nt, body, "body", all, on - n + nbn);
    free(all);
    *changed = 1;
    n = nbn;
  }
  f->vis_body = body;
  f->vis_upto = at + n;
  f->vis = vis;
  sce_scope_free(&scope);
  free(nb); free(bb);
  return n;
}

/* Is frame a `class << self` that is a statement of a class or module body, whose texts define the class's
   singleton methods? One in a method's body or in another `class << self` opens the singleton class of an object
   the source does not say. */
static int sce_self_sclass(Compiler *c, int frame) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, frame) != NK_SingletonClassNode || nt_kind(nt, nt_ref(nt, frame, "expression")) != NK_SelfNode) return 0;
  const int *par = comp_parent_map(c);
  int p = par[frame], g = p >= 0 ? par[p] : -1;
  return g >= 0 && nt_kind(nt, p) == NK_StatementsNode && nt_is_class_or_mod_kind(nt_kind(nt, g)) &&
         class_def_body(nt, g) == p;
}
/* The graft over the body of class header frame, as the registration's walk
   reaches it: statement by statement, the statements a text becomes lowered
   with the steps run so far (host_lower_now). Every text written in the
   body is grafted here (the step ahead of the walk reads their defs and
   grafts none: declare_class_eval_texts). */
static int sce_walk_frame_run(Compiler *c, HostStep *h, int frame);
int sce_walk_frame(Compiler *c, HostStep *h, int frame) {
  Compiler *was = sce_enter(c);
  int r = sce_walk_frame_run(c, h, frame);
  g_sce_c = was;
  return r;
}
static int sce_walk_frame_run(Compiler *c, HostStep *h, int frame) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeKind k = nt_kind(nt, frame);
  if (!h || (!nt_is_class_or_mod_kind(k) && !sce_self_sclass(c, frame))) return 0;
  int body = nt_ref(nt, frame, "body"), changed = 0;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  const char *ls = nt_str(nt, frame, "locals");
  /* (the text's nodes keep the pass tag the step that grafted them had, the
     names it gives them with it: the same C as then) */
  const char *pass = nt_set_pass(nt, "desugar_static_class_eval");
  sce_where = SCE_WALK;
  for (int i = 0;; i++) {
    int bn = 0; nt_arr(nt, body, "body", &bn);
    if (i >= bn) break;
    int ch = 0;
    int n = sce_body(c, h, frame, body, i, 1, ls ? ls : "", NULL, &ch);
    if (ch) {
      changed = 1;
      host_lower_now(c, h, frame, body, i, n, frame);   /* (the text runs in the body's frame: its locals are the body's) */
      enum_sites_after_graft(c, h, body, i, n);   /* (a builtin's Ruby implementation the text calls: its site's copy) */
    }
    i += n - 1;
  }
  sce_where = SCE_SPAN;
  nt_set_pass(nt, pass);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* The first step: the class_eval texts written in class and module bodies
   are the walk's to graft (sce_walk_frame); here each is read for the names
   its defs give the class (sce_declare), which the folds ahead of the walk
   ask about (desugar_engine_branches, desugar_def_unless_method_defined, the
   method_defined? fold of a builtin's reopening). The tree is not changed. */
static int declare_class_eval_texts_run(Compiler *c, HostStep *h);
int declare_class_eval_texts(Compiler *c, HostStep *h) {
  Compiler *was = sce_enter(c);
  int r = declare_class_eval_texts_run(c, h);
  g_sce_c = was;
  return r;
}
static int declare_class_eval_texts_run(Compiler *c, HostStep *h) {
  NodeTable *nt = (NodeTable *)c->nt;
  int n0 = nt->count, changed = 0;
  sce_pending_clear();
  sce_text_names_clear();
  sce_where = SCE_STEP;
  for (int id = 0; id < n0; id++) {
    NodeKind k = nt_kind(nt, id);
    if (!nt_is_class_or_mod_kind(k) && !sce_self_sclass(c, id)) continue;
    int body = nt_ref(nt, id, "body");
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) continue;
    int bn = 0; nt_arr(nt, body, "body", &bn);
    const char *ls = nt_str(nt, id, "locals");
    sce_body(c, h, id, body, 0, bn, ls ? ls : "", NULL, &changed);
  }
  sce_where = SCE_SPAN;
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* The graft on reach of a splice: the statements body[at..at + n), which a step
   put into owner's body, run in a frame of the locals `locals` but `gone`
   (NULL: not known). The count the n statements become. A class or
   module body among them was grafted with the program's: a hook's body,
   a method's, defines none, and a class_eval block the splice unwraps and
   the block a Class.new body was made of were the program's. */
static int sce_span_run(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone);
int sce_span(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone) {
  Compiler *was = sce_enter(c);
  int r = sce_span_run(c, h, owner, body, at, n, locals, gone);
  g_sce_c = was;
  return r;
}
static int sce_span_run(Compiler *c, HostStep *h, int owner, int body, int at, int n, const char *locals, const char *gone) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0;
  if (class_def_opens_frame(nt, owner)) n = sce_body(c, h, owner, body, at, n, locals, gone, &changed);
  if (changed) comp_grow_node_arrays(c);
  return n;
}

/* The statements `text` becomes as the code of class_eval call `site`
   (a macro's, whose text the evaluator computed) run in owner's body: parsed
   with the site's file and line arguments, in a frame not known (the
   macro's, whose locals the body does not have), into *out (*n), where the
   macro was called (at). 0, or -1 where the graft does not take it, as it
   would not take the same text written at the site (or, for a line argument
   that adds with an Integer#+ the record shows changed at `at`, as the
   written one does not ask); nothing is placed. */
static int sce_graft_text_run(Compiler *c, HostStep *h, int owner, const char *text, int site, LoadPoint at, int **out, int *n);
int sce_graft_text(Compiler *c, HostStep *h, int owner, const char *text, int site, LoadPoint at, int **out, int *n) {
  Compiler *was = sce_enter(c);
  int r = sce_graft_text_run(c, h, owner, text, site, at, out, n);
  g_sce_c = was;
  return r;
}
static int sce_graft_text_run(Compiler *c, HostStep *h, int owner, const char *text, int site, LoadPoint at, int **out, int *n) {
  const NodeTable *nt = c->nt;
  struct SceFacts *f = sce_facts(h);
  const int *av = NULL;
  int an = 0;
  if (!sce_eval_args(nt, site, &av, &an)) return -1;
  if (f->gate < 0) f->gate = sce_program_reflects_scoped(c, nt, &f->ix, &f->scoped);
  if (f->gate > 0 || (f->scoped.n > 0 && sce_scoped_reaches(&f->ix, nt, &f->scoped, owner))) return -1;
  SceFrame fr = { NULL, 0 };
  int r = sce_graft(c, &fr, NULL, -1, text, site, &at, out, n, NULL);
  comp_grow_node_arrays(c);
  return r;
}

/* `self.class` in an instance method of a reopened builtin -- a Hash, an
   Array, a String -- is that builtin: no program class may derive from one
   (the declaration is refused), so self is never anything else. Spelled as
   the constant, `self.class.new` builds the builtin (activesupport's
   Hash#extract! collects into `self.class.new`); resolved to the reopening
   it named a user class of its own, with no constructor or struct. A
   Numeric, Comparable or Object reopening serves several classes and keeps
   its run-time answer. Where the program has a String subclass, self in the
   String reopening may be an instance of it, and a bare `self.class` is
   read off the box (bsc_subclassed); `self.class.new` builds the
   builtin, as the class value's constructor does not take String's
   arguments. An Array or Hash subclass of the program's keeps the bare
   `self.class` too, and there `self.class.new` without a block is the
   class value's `new`, which builds the subclass: Active Support's
   Hash#deep_transform_keys on a HashWithIndifferentAccess collects into
   one (bsc_new_on_class_value). */
static int bsc_new_on_class_value(const NodeTable *nt, int call, const char *cn) {
  int ac = 0; (void)nt_call_args(nt, call, &ac);
  return (sp_streq(cn, "Array") || sp_streq(cn, "Hash") || sp_streq(cn, "Time") || sp_streq(cn, "Range") || (sp_streq(cn, "String") && !ac)) && nt_ref(nt, call, "block") < 0;
}
/* The names the program gives a value as constants (`S = String`, `M::S ||= String`), into *set */
static void bsc_assigned_names(const NodeTable *nt, SpStrSet *set) {
  static const NodeKind kinds[] = { NK_ConstantWriteNode, NK_ConstantOrWriteNode, NK_ConstantAndWriteNode,
                                    NK_ConstantOperatorWriteNode, NK_ConstantPathWriteNode, NK_ConstantPathOrWriteNode,
                                    NK_ConstantPathAndWriteNode, NK_ConstantPathOperatorWriteNode, NK_ConstantTargetNode,
                                    NK_ConstantPathTargetNode };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
    NT_FOREACH_KIND(nt, kinds[k], w) {
      int t = nt_ref(nt, w, "target");
      const char *wn = nt_str(nt, t >= 0 ? t : w, "name");
      if (wn) sp_strset_add_ref(set, wn, 16);
    }
}
static int bsc_subclassed(Compiler *c, const char *cn) {
  const NodeTable *nt = c->nt;
  if (!is_string_class_name(cn) && !sp_streq(cn, "Array") && !sp_streq(cn, "Hash") && !sp_streq(cn, "Time") && !sp_streq(cn, "Range")) return 0;
  SpStrSet assigned; memset(&assigned, 0, sizeof assigned);
  int have = 0, hit = 0;
  for (int n = comp_kind_first(c, NK_ClassNode); n >= 0 && !hit; n = comp_kind_next(c, n)) {
    int sup = nt_kind(nt, n) == NK_ClassNode ? class_def_super(nt, n) : -1;
    const char *sn = sup >= 0 && nt_is_const_ref_kind(nt_kind(nt, sup)) ? nt_str(nt, sup, "name") : NULL;
    if (!sn) continue;
    if (sp_streq(sn, cn)) hit = 1;
    /* (a constant given a value, `S = String` then `class MyS < S`, may hold cn) */
    else {
      if (!have) { bsc_assigned_names(nt, &assigned); have = 1; }
      hit = sp_strset_has(&assigned, sn);
    }
  }
  sp_strset_free_refs(&assigned);
  return hit;
}
static int bsc_builtin_one_class(const char *cn) {
  static const char *const B[] = { "String", "Array", "Hash", "Symbol", "Integer", "Float",
    "Range", "Regexp", "Time", "Proc", "NilClass", "TrueClass", "FalseClass", NULL };
  for (int i = 0; B[i]; i++) if (sp_streq(cn, B[i])) return 1;
  return 0;
}
static int bsc_self_class(const NodeTable *nt, int n) {
  if (n < 0 || nt_kind(nt, n) != NK_CallNode) return 0;
  const char *nm = nt_str(nt, n, "name");
  int r = nt_ref(nt, n, "receiver");
  return nm && sp_streq(nm, "class") && nt_ref(nt, n, "arguments") < 0 && nt_ref(nt, n, "block") < 0 &&
         (r < 0 || nt_kind(nt, r) == NK_SelfNode);
}
static void bsc_to_const(NodeTable *nt, int n, const char *cn) {
  /* (the read keeps the call's line, so the record answers it where
     the call stood) */
  nt_node_reset_keep_loc(nt, n, "ConstantReadNode");
  nt_node_set_str(nt, n, "name", cn);
}
/* Where a Time or String subclass's instance may be self, what a question on self answers (is_a?, a case's arms, dup)
   depends on the value's own class: self is read as a boxed value there (box_self), as one held in a variable is */
static int bsc_box_self(NodeTable *nt, int n) {
  if (n < 0 || nt_kind(nt, n) != NK_SelfNode || nt_int(nt, n, "box_self", 0)) return 0;
  nt_node_set_int(nt, n, "box_self", 1);
  return 1;
}
static int bsc_question_name(const char *nm) {
  static const char *const Q[] = { "is_a?", "kind_of?", "instance_of?", "dup", "clone", NULL };
  for (int i = 0; nm && Q[i]; i++) if (sp_streq(nm, Q[i])) return 1;
  return 0;
}
static int bsc_box_questions(NodeTable *nt, int n, NodeKind k) {
  if (k == NK_CaseNode) return bsc_box_self(nt, nt_ref(nt, n, "predicate"));
  const char *nm = k == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  int ac = 0, r = nm ? nt_ref(nt, n, "receiver") : -1;
  const int *av = nm ? nt_call_args(nt, n, &ac) : NULL;
  if (nm && sp_streq(nm, "===") && r >= 0 && ac == 1) return bsc_box_self(nt, av[0]);
  if (!bsc_question_name(nm)) return 0;
  if (r >= 0) return bsc_box_self(nt, r);
  int s = nt_new_node(nt, "SelfNode");
  if (s < 0) return 0;
  nt_node_set_int(nt, s, "node_line", nt_int(nt, n, "node_line", 0));
  nt_node_set_int(nt, s, "node_file", nt_int(nt, n, "node_file", 0));
  nt_node_set_ref(nt, n, "receiver", s);
  return bsc_box_self(nt, s);
}
static int bsc_walk(NodeTable *nt, int n, const char *cn, int keep_bare) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  /* another class, a singleton body or a nested def has a self of its own */
  if (nt_is_module_body_kind(k)) return 0;
  if (k == NK_DefNode && nt_ref(nt, n, "receiver") >= 0) return 0;
  /* a block or a lambda may run under another self (instance_eval,
     instance_exec, define_method, or a proc handed to one later), which
     only the run time knows */
  if (nt_is_block_kind(k)) return 0;
  int changed = 0;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    if (bsc_self_class(nt, n) && !keep_bare) {
      bsc_to_const(nt, n, cn);
      return 1;
    }
    if (keep_bare && is_new_name(nm) && bsc_self_class(nt, r) && !bsc_new_on_class_value(nt, n, cn)) {
      bsc_to_const(nt, r, cn);
      changed = 1;
    }
  }
  if (keep_bare && (sp_streq(cn, "Time") || sp_streq(cn, "String"))) changed |= bsc_box_questions(nt, n, k);
  int nr = nt_num_refs(nt, n); int refs[64]; if (nr > 64) nr = 64;
  for (int j = 0; j < nr; j++) refs[j] = nt_ref_at(nt, n, j);
  for (int j = 0; j < nr; j++) changed |= bsc_walk(nt, refs[j], cn, keep_bare);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int an = 0; const int *src = nt_arr_at(nt, n, j, &an);
    if (an <= 0) continue;  /* an empty array's ids may be NULL: memcpy from NULL is UB */
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
    memcpy(ids, src, sizeof(int) * (size_t)an);
    for (int q = 0; q < an; q++) changed |= bsc_walk(nt, ids[q], cn, keep_bare);
    free(ids);
  }
  return changed;
}
/* A module's `def class` may be Regexp's: `self.class` there stays a call,
   which raises where it runs (emit_regexp_mixin_raise). */
static int bsc_class_kept(const NodeTable *nt, const char *cn) {
  if (!sp_streq(cn, "Regexp")) return 0;
  NT_FOREACH_KIND(nt, NK_ModuleNode, m) {
    int body = nt_ref(nt, m, "body"), n = 0;
    const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
    for (int i = 0; i < n; i++)
      if (nt_kind(nt, st[i]) == NK_DefNode && nt_ref(nt, st[i], "receiver") < 0 &&
          sp_streq(nt_str(nt, st[i], "name"), "class"))
        return 1;
  }
  return 0;
}
/* The same rewrite on a module method an include copied into the reopened
   builtin cn (register_includes clones the body per includer, so the
   module's own body keeps its run-time `self.class`). */
int desugar_included_self_class(Compiler *c, int body, const char *cn) {
  if (!cn || !bsc_builtin_one_class(cn) || bsc_class_kept(c->nt, cn)) return 0;
  int changed = bsc_walk((NodeTable *)c->nt, body, cn, bsc_subclassed(c, cn));
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* Whether the program defines instance method `nm` in the reopened builtin
   cn or in a module (which may be mixed into it): the bare call is left to
   the ordinary resolution then. Incrementally cached in ANameHash tables on
   c->an_sce so repeated checks while walking cloned module methods stay O(1). */
static int bib_user_defines(Compiler *c, const char *cn, const char *nm) {
  AnSceCaches *sc = an_sce_get(c);
  unsigned shape = comp_class_shape_gen();
  if (sc->bib.nt != c->nt || sc->bib.shape != shape ||
      sc->bib.nclasses != c->nclasses || sc->bib.done_mod > c->nscopes ||
      c->scope_min_dirty < sc->bib.done_mod) {
    bib_reset(sc);
    sc->bib.nt = c->nt;
    sc->bib.shape = shape; sc->bib.nclasses = c->nclasses;
  }
  for (int k = sc->bib.done_mod; k < c->nscopes; k++) {
    const Scope *s = &c->scopes[k];
    if (s->is_cmethod || !s->name || s->def_node < 0 || s->class_id < 0 || s->class_id >= c->nclasses) continue;
    if (comp_class_is_module(c, &c->classes[s->class_id]) && !anh_has(&sc->bib.mod_names, s->name))
      anh_add(&sc->bib.mod_names, sp_xstrdup(s->name));
  }
  sc->bib.done_mod = c->nscopes;
  if (!sc->bib.cn || !sp_streq(sc->bib.cn, cn)) {
    anh_free_owned(&sc->bib.cls_names);
    free(sc->bib.cn); sc->bib.cn = sp_xstrdup(cn);
    sc->bib.done_cls = 0;
  }
  for (int k = sc->bib.done_cls; k < c->nscopes; k++) {
    const Scope *s = &c->scopes[k];
    if (s->is_cmethod || !s->name || s->def_node < 0 || s->class_id < 0 || s->class_id >= c->nclasses) continue;
    ClassInfo *k2 = &c->classes[s->class_id];
    if (k2->name && sp_streq(k2->name, cn) && !anh_has(&sc->bib.cls_names, s->name))
      anh_add(&sc->bib.cls_names, sp_xstrdup(s->name));
  }
  sc->bib.done_cls = c->nscopes;
  c->scope_min_dirty = c->nscopes;
  if (anh_has(&sc->bib.cls_names, nm)) return 1;
  /* (Regexp's and MatchData's own shadows a module's copy, so a module's def
     of the name leaves the bare call the builtin's) */
  if (sp_streq(cn, "Regexp") || sp_streq(cn, "MatchData")) return 0;
  return anh_has(&sc->bib.mod_names, nm);
}
static int bib_walk(Compiler *c, int n, const char *cn) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_module_body_kind(k)) return 0;
  if (k == NK_DefNode && nt_ref(nt, n, "receiver") >= 0) return 0;
  int changed = 0, skip_blk = -1;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    int blk = nt_ref(nt, n, "block");
    /* A block passed to a self-rebinding call (instance_eval, class_eval,
       define_method, Class.new, ...) runs under a different `self`, so do
       not rewrite bare calls inside it; ordinary iterator/closure blocks
       keep `self` (and block-param shadowing is already LocalVariableReadNode). */
    const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && is_block_self_call(rn, nm)) skip_blk = blk;
    if (r < 0 && nm && builtin_instance_method_known(cn, nm) && !builtin_instance_method_known("Object", nm) &&
        !bib_user_defines(c, cn, nm)) {
      int self = nt_new_node(nt, "SelfNode");
      nt_node_set_int(nt, self, "node_line", nt_int(nt, n, "node_line", 0));
      nt_node_set_int(nt, self, "node_file", nt_int(nt, n, "node_file", 0));
      nt_node_set_int(nt, self, "node_col", nt_int(nt, n, "node_col", 0));
      nt_set_self_receiver(nt, n, self);   /* (a bare call it spells with its self, no written `self.`) */
      changed = 1;
    }
  }
  int nr = nt_num_refs(nt, n); int refs[64]; if (nr > 64) nr = 64;
  for (int j = 0; j < nr; j++) refs[j] = nt_ref_at(nt, n, j);
  for (int j = 0; j < nr; j++) if (refs[j] != skip_blk) changed |= bib_walk(c, refs[j], cn);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int an = 0; const int *src = nt_arr_at(nt, n, j, &an);
    if (an <= 0) continue;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
    memcpy(ids, src, sizeof(int) * (size_t)an);
    for (int q = 0; q < an; q++) changed |= bib_walk(c, ids[q], cn);
    free(ids);
  }
  return changed;
}
/* A bare call of the builtin's own method (`strip`) in a module method an
   include or prepend copied into the reopened builtin cn names it on self, as
   a def written in the reopening resolves it; the module's own body, run on
   its other includers, keeps the bare call. */
int desugar_included_bare_builtin(Compiler *c, int body, const char *cn) {
  if (!cn || !(bsc_builtin_one_class(cn) || sp_streq(cn, "MatchData"))) return 0;
  int changed = bib_walk(c, body, cn);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* The instance method names the program's exception classes and modules give, gathered once for the pass and
   asked by name: `named` the classes' defs and Symbols (attr_reader, alias, define_method) and the modules'; `hidden` the names one of them passes to `private` or `protected`, `probed` those the program
   calls under a `defined?`. */
typedef struct { SpStrIntMap named, hidden, probed; int built; } ExcNames;
static void exc_gather_hidden(const NodeTable *nt, int n, ExcNames *x) {
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ArrayNode) {
    int en = 0; const int *el = nt_arr(nt, n, "elements", &en);
    for (int i = 0; i < en; i++) exc_gather_hidden(nt, el[i], x);
  }
  else if (nt_is_str_or_sym_kind(k)) {
    const char *v = nt_str(nt, n, k == NK_SymbolNode ? "value" : "content");
    if (v) sp_strint_put_copy(&x->hidden, v, 1, 64);
  }
}
static void exc_gather_probed(const NodeTable *nt, int n, ExcNames *x) {
  if (n < 0) return;
  const char *nm = nt_kind(nt, n) == NK_CallNode ? nt_str(nt, n, "name") : NULL;
  if (nm) sp_strint_put_copy(&x->probed, nm, 1, 64);
  int ch;
  for (NtChildIter it = nt_children(nt, n); nt_child_next(nt, &it, &ch); ) exc_gather_probed(nt, ch, x);
}
/* the names under node n, short of a nested class or module */
static void exc_gather_names(const NodeTable *nt, int n, ExcNames *x) {
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_module_body_kind(k)) return;
  if (k == NK_DefNode) {
    const char *dn = nt_str(nt, n, "name");
    if (nt_ref(nt, n, "receiver") < 0 && dn) {
      sp_strint_put_copy(&x->named, dn, 1, 64);
    }
    return;
  }
  if (k == NK_SymbolNode) {
    const char *v = nt_str(nt, n, "value");
    if (v) sp_strint_put_copy(&x->named, v, 1, 64);
  }
  const char *m = k == NK_CallNode && nt_ref(nt, n, "receiver") < 0 ? nt_str(nt, n, "name") : NULL;
  if (m && (sp_streq(m, "private") || sp_streq(m, "protected"))) {
    int an = 0; const int *av = nt_call_args(nt, n, &an);
    for (int i = 0; i < an; i++) exc_gather_hidden(nt, av[i], x);
  }
  for (int j = 0, nr = nt_num_refs(nt, n); j < nr; j++)
    exc_gather_names(nt, nt_ref_at(nt, n, j), x);
  for (int j = 0, na = nt_num_arrs(nt, n); j < na; j++) {
    int an = 0; const int *ids = nt_arr_at(nt, n, j, &an);
    for (int q = 0; q < an; q++) exc_gather_names(nt, ids[q], x);
  }
}
/* The exception classes are those whose written superclass is a builtin exception, and then, name by name,
   those written under one of them. */
static void exc_names_build(const NodeTable *nt, ExcNames *x) {
  x->built = 1;
  int n = nt->count, nq = 0;
  int *queue = sp_xmalloc(sizeof(int) * (size_t)(n + 1)), *next = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
  SpStrIntMap under = { 0 };   /* superclass name -> the first class node written under it, plus one */
  for (int m = 0; m < n; m++) {
    if (nt_kind(nt, m) == NK_DefinedNode) exc_gather_probed(nt, m, x);
    if (class_def_is_module(nt, m)) { exc_gather_names(nt, class_def_body(nt, m), x); continue; }
    int sup = class_def_is_class(nt, m) ? class_def_super(nt, m) : -1;
    const char *sn = sup >= 0 ? nt_str(nt, sup, "name") : NULL;
    if (!sn) continue;
    if (is_exc_name(sn)) queue[nq++] = m;
    else {
      next[m] = sp_strint_get(&under, sn, 0);
      sp_strint_put_copy(&under, sn, m + 1, 64);
    }
  }
  SpStrIntMap seen = { 0 };
  for (int q = 0; q < nq; q++) {
    int m = queue[q];
    exc_gather_names(nt, class_def_body(nt, m), x);
    const char *cn = class_def_name(nt, m);
    if (!cn || sp_strint_get(&seen, cn, 0)) continue;
    sp_strint_put_copy(&seen, cn, 1, 64);
    for (int u = sp_strint_get(&under, cn, 0); u; u = next[u - 1]) queue[nq++] = u - 1;
  }
  sp_strint_free_owned(&under);
  sp_strint_free_owned(&seen);
  free(queue);
  free(next);
}
/* Does an exception class of the program's, or a module, define instance method nm, so that `self.nm` calls it
   as the bare call does? Not where `self.` may differ: a name whose visibility one of them changes or that stands
   under a `defined?`, a name Object or Kernel defines, and an argument to a method of Exception's own. */
static int exc_reopen_overridable(Compiler *c, ExcNames *x, const char *nm, int has_args) {
  static const char *const own[] = { "==", "backtrace", "backtrace_locations", "cause", "detailed_message",
    "exception", "full_message", "inspect", "message", "respond_to?", "set_backtrace", "to_s", NULL };
  for (int i = 0; has_args && own[i]; i++)
    if (sp_streq(nm, own[i])) return 0;
  /* (a name Object or Kernel defines is not asked about on self) */
  if (is_object_method_name(nm)) return 0;
  if (!x->built) exc_names_build(c->nt, x);
  if (sp_strint_get(&x->hidden, nm, 0) || sp_strint_get(&x->probed, nm, 0)) return 0;
  return sp_strint_get(&x->named, nm, 0);
}
static int exc_bare_walk(Compiler *c, ExcNames *x, int n) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  /* (a name under `defined?` stays bare: on self it asks the visibility too) */
  if (nt_is_module_body_kind(k) || k == NK_DefNode || k == NK_DefinedNode) return 0;
  int changed = 0, skip_blk = -1;
  if (k == NK_CallNode) {
    const char *nm = nt_str(nt, n, "name");
    int r = nt_ref(nt, n, "receiver");
    int blk = nt_ref(nt, n, "block");
    const char *rn = r >= 0 && nt_kind(nt, r) == NK_ConstantReadNode ? nt_str(nt, r, "name") : NULL;
    if (blk >= 0 && nt_kind(nt, blk) == NK_BlockNode && is_block_self_call(rn, nm)) skip_blk = blk;
    if (r < 0 && nm && exc_reopen_overridable(c, x, nm, nt_ref(nt, n, "arguments") >= 0)) {
      int self = nt_new_node(nt, "SelfNode");
      nt_node_set_int(nt, self, "node_line", nt_int(nt, n, "node_line", 0));
      nt_node_set_int(nt, self, "node_file", nt_int(nt, n, "node_file", 0));
      nt_node_set_int(nt, self, "node_col", nt_int(nt, n, "node_col", 0));
      nt_set_self_receiver(nt, n, self);
      changed = 1;
    }
  }
  for (int j = 0, nr = nt_num_refs(nt, n); j < nr; j++)
    if (nt_ref_at(nt, n, j) != skip_blk) changed |= exc_bare_walk(c, x, nt_ref_at(nt, n, j));
  for (int j = 0, na = nt_num_arrs(nt, n); j < na; j++) {
    int an = 0; const int *src = nt_arr_at(nt, n, j, &an);
    if (an <= 0) continue;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)an);
    memcpy(ids, src, sizeof(int) * (size_t)an);
    for (int q = 0; q < an; q++) changed |= exc_bare_walk(c, x, ids[q]);
    free(ids);
  }
  return changed;
}
/* A bare call in a method of a reopened builtin exception class runs on self, whose class may be a subclass that
   defines the name: it is spelled on self, as `self.name` dispatches. */
int desugar_exc_reopen_bare_calls(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  char *top = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  for (int r = 0; r < nt_nroots(nt); r++) bsc_mark_toplevel(nt, nt_root(nt, r), top);
  ExcNames names = { 0 };
  for (int n = 0; n < n0; n++) {
    if (nt_kind(nt, n) != NK_ClassNode || !top[n]) continue;
    int cp = nt_ref(nt, n, "constant_path"), body = nt_ref(nt, n, "body");
    if (cp < 0 || body < 0 || nt_kind(nt, cp) != NK_ConstantReadNode) continue;
    const char *cn = key_name(c, cp);
    if (!cn || !is_exc_name(cn)) continue;
    int bn = 0; const int *sts = nt_arr(nt, body, "body", &bn);
    for (int i = 0; i < bn; i++) {
      int d = (sts = nt_arr(nt, body, "body", &bn))[i];
      if (nt_kind(nt, d) != NK_DefNode || nt_ref(nt, d, "receiver") >= 0) continue;
      changed |= exc_bare_walk(c, &names, nt_ref(nt, d, "body"));
    }
  }
  free(top);
  sp_strint_free_owned(&names.named);
  sp_strint_free_owned(&names.hidden);
  sp_strint_free_owned(&names.probed);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}

/* Mark the class bodies not nested in another class or module: a
   program's own `Foo::String` shares the builtin's name but is a class of
   its own, with subclasses allowed. */
void bsc_mark_toplevel(NodeTable *nt, int n, char *top) {
  if (n < 0) return;
  NodeKind k = nt_kind(nt, n);
  if (k == NK_ClassNode) { top[n] = 1; return; }
  if (k == NK_ModuleNode || k == NK_SingletonClassNode || k == NK_DefNode) return;
  for (int j = 0, _nr = nt_num_refs(nt, n); j < _nr; j++) bsc_mark_toplevel(nt, nt_ref_at(nt, n, j), top);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, n, j, &_an);
    for (int q = 0; q < _an; q++) bsc_mark_toplevel(nt, _ids[q], top);
  }
}
int desugar_builtin_reopen_self_class(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count;
  char *top = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  for (int r = 0; r < nt_nroots(nt); r++) bsc_mark_toplevel(nt, nt_root(nt, r), top);   /* each file's tree */
  for (int n = 0; n < n0; n++) {
    if (nt_kind(nt, n) != NK_ClassNode || !top[n]) continue;
    int cp = nt_ref(nt, n, "constant_path");
    if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode) continue;
    const char *cn = key_name(c, cp);
    if (!cn || !bsc_builtin_one_class(cn) || bsc_class_kept(nt, cn)) continue;
    int keep_bare = bsc_subclassed(c, cn);
    char cname[64]; snprintf(cname, sizeof cname, "%s", cn);
    int b = nt_ref(nt, n, "body");
    int bn = 0; const int *bs = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
    for (int k = 0; k < bn; k++) {
      int st = bs[k];
      if (nt_kind(nt, st) != NK_DefNode || nt_ref(nt, st, "receiver") >= 0) continue;
      changed |= bsc_walk(nt, nt_ref(nt, st, "body"), cname, keep_bare);
    }
  }
  free(top);
  return changed;
}

/* A bare constructor call in a class method of a reopened Time -- `at`,
   `now`, `utc`, ... -- is Time's own (self is Time there), as is a name the
   reopening's `class << self` aliases one to before defining it
   (activesupport's `alias_method :at_without_coercion, :at`). Spelled with
   the receiver, the call reaches the builtin; bare, it was refused. */
static int tsc_ctor(const char *nm) {
  static const char *const C[] = { "at", "now", "utc", "gm", "local", "mktime", NULL };
  for (int i = 0; C[i]; i++) if (sp_streq(nm, C[i])) return 1;
  return 0;
}
typedef struct { const char *name[32]; const char *target[32]; int n; const char *defs[128]; int nd; const char *rebound[32]; int nb; } TscNames;
static int tsc_defined(const TscNames *t, const char *nm) {
  for (int i = 0; i < t->nd; i++) if (sp_streq(t->defs[i], nm)) return 1;
  return 0;
}
static const char *tsc_target(const TscNames *t, const char *nm) {
  if (tsc_defined(t, nm)) return NULL;
  if (tsc_ctor(nm)) return nm;
  for (int i = 0; i < t->n; i++) if (sp_streq(t->name[i], nm)) return t->target[i];
  return NULL;
}
static int tsc_walk(NodeTable *nt, int n, const TscNames *t) {
  if (n < 0) return 0;
  NodeKind k = nt_kind(nt, n);
  if (nt_is_scope_owner_kind(k)) return 0;
  if (nt_is_block_kind(k)) return 0;   /* may run under another self */
  int changed = 0;
  if (k == NK_CallNode && nt_ref(nt, n, "receiver") < 0) {
    const char *nm = nt_str(nt, n, "name");
    const char *tg = nm ? tsc_target(t, nm) : NULL;
    if (tg) {
      int r = nt_new_node(nt, "ConstantReadNode");
      if (r >= 0) {
        nt_node_set_str(nt, r, "name", "Time");
        nt_node_set_int(nt, r, "root_anchored", 1);
        nt_node_set_ref(nt, n, "receiver", r);
        if (!sp_streq(tg, nm)) {
          nt_node_set_str(nt, n, "name", tg);
          /* (an alias keeps the builtin where a second alias takes over the name) */
          for (int k = 0; k < t->nb; k++)
            if (sp_streq(t->rebound[k], tg)) { nt_mark_builtin_call(nt, n); break; }
        }
        changed = 1;
      }
    }
  }
  int nr = nt_num_refs(nt, n); int refs[64]; if (nr > 64) nr = 64;
  for (int j = 0; j < nr; j++) refs[j] = nt_ref_at(nt, n, j);
  for (int j = 0; j < nr; j++) changed |= tsc_walk(nt, refs[j], t);
  for (int j = 0, _na = nt_num_arrs(nt, n); j < _na; j++) {
    int an = 0; const int *src = nt_arr_at(nt, n, j, &an);
    if (an <= 0) continue;
    int *ids = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
    memcpy(ids, src, sizeof(int) * (size_t)an);
    for (int q = 0; q < an; q++) changed |= tsc_walk(nt, ids[q], t);
    free(ids);
  }
  return changed;
}
/* The class-method names the body defines (`def self.x`, defs in `class <<
   self`) and the singleton aliases of a constructor made before any def of
   the constructor's name. */
static void tsc_collect(NodeTable *nt, int body, int in_sg, TscNames *t) {
  int bn = 0; const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int k = 0; k < bn; k++) {
    int st = bs[k];
    NodeKind sk = nt_kind(nt, st);
    if (sk == NK_DefNode && (in_sg || nt_ref(nt, st, "receiver") >= 0) && t->nd < 128) {
      const char *dn = nt_str(nt, st, "name");
      if (dn) t->defs[t->nd++] = dn;
    }
    else if (sk == NK_SingletonClassNode) tsc_collect(nt, nt_ref(nt, st, "body"), 1, t);
    else if (in_sg && sk == NK_CallNode && nt_ref(nt, st, "receiver") < 0) {
      const char *cn = nt_str(nt, st, "name");
      int a = nt_ref(nt, st, "arguments"); int an = 0;
      const int *av = a >= 0 ? nt_arr(nt, a, "arguments", &an) : NULL;
      if (cn && sp_streq(cn, "alias_method") && an == 2 &&
          nt_kind(nt, av[0]) == NK_SymbolNode && nt_kind(nt, av[1]) == NK_SymbolNode && t->n < 32) {
        const char *nw = nt_str(nt, av[0], "value"), *od = nt_str(nt, av[1], "value");
        if (nw && od && tsc_ctor(od) && !tsc_defined(t, od)) { t->name[t->n] = nw; t->target[t->n] = od; t->n++; }
        /* (`alias_method :at, :at_with`: the name is the program's from here) */
        if (nw && tsc_ctor(nw) && t->nd < 128) t->defs[t->nd++] = nw;
        if (nw && tsc_ctor(nw) && t->nb < 32) t->rebound[t->nb++] = nw;
      }
    }
  }
}
static void tsc_rewrite(NodeTable *nt, int body, int in_sg, const TscNames *t, int *changed) {
  int bn = 0; const int *bs = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int k = 0; k < bn; k++) {
    int st = bs[k];
    NodeKind sk = nt_kind(nt, st);
    if (sk == NK_DefNode && (in_sg || nt_ref(nt, st, "receiver") >= 0)) *changed |= tsc_walk(nt, nt_ref(nt, st, "body"), t);
    else if (sk == NK_SingletonClassNode) tsc_rewrite(nt, nt_ref(nt, st, "body"), 1, t, changed);
  }
}
/* The body of the block a call gives Time's class_eval or module_eval, or -1:
   `def self.x` there is Time's class method too, wherever the call stands. */
static int tsc_class_eval_body(const NodeTable *nt, int id, int nested) {
  if (!nt_name_is2(nt, id, SYM_CLASS_EVAL, SYM_MODULE_EVAL)) return -1;
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  NodeKind rk = nt_kind(nt, recv);
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return -1;
  if (rk == NK_ConstantReadNode) {
    if (nested && !nt_int(nt, recv, "root_anchored", 0)) return -1;
  } else if (rk != NK_ConstantPathNode || nt_ref(nt, recv, "parent") >= 0) return -1;
  const char *rn = nt_str(nt, recv, "name");
  return rn && sp_streq(rn, "Time") ? nt_ref(nt, blk, "body") : -1;
}
int desugar_time_singleton_bare_ctor(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  int changed = 0, n0 = nt->count, nested = 0;
  char *top = sp_xcalloc((size_t)(n0 > 0 ? n0 : 1), 1);
  for (int r = 0; r < nt_nroots(nt); r++) bsc_mark_toplevel(nt, nt_root(nt, r), top);   /* each file's tree */
  TscNames t; memset(&t, 0, sizeof t);
  /* desugar_root_scoped_constants records names shadowed in a class or module. */
  for (int k = 0; k < c->n_rsc_names && !nested; k++) nested = sp_streq(c->rsc_names[k], "Time");
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    if (n >= n0) break;
    int body = tsc_class_eval_body(nt, n, nested);
    if (body >= 0) tsc_collect(nt, body, 0, &t);
  }
  for (int n = 0; n < n0; n++) {
    if (nt_kind(nt, n) != NK_ClassNode || !top[n]) continue;
    int cp = nt_ref(nt, n, "constant_path");
    if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode || !key_name(c, cp) ||
        !sp_streq(key_name(c, cp), "Time")) continue;
    tsc_collect(nt, nt_ref(nt, n, "body"), 0, &t);
  }
  for (int n = 0; n < n0; n++) {
    if (nt_kind(nt, n) != NK_ClassNode || !top[n]) continue;
    int cp = nt_ref(nt, n, "constant_path");
    if (cp < 0 || nt_kind(nt, cp) != NK_ConstantReadNode || !key_name(c, cp) ||
        !sp_streq(key_name(c, cp), "Time")) continue;
    tsc_rewrite(nt, nt_ref(nt, n, "body"), 0, &t, &changed);
  }
  NT_FOREACH_KIND(nt, NK_CallNode, n) {
    if (n >= n0) break;
    int body = tsc_class_eval_body(nt, n, nested);
    if (body >= 0) tsc_rewrite(nt, body, 0, &t, &changed);
  }
  free(top);
  return changed;
}

/* ---- Forwardable / SingleForwardable lowering (load phase) ---- */

int an_forwardable_delegator_kind(const char *nm, int *plural, int *single) {
  if (!nm) return 0;
  size_t len = strlen(nm);
  int pl = len > 0 && nm[len - 1] == 's';
  size_t bl = pl ? len - 1 : len;
  int sg = bl == 20 && memcmp(nm, "def_single_delegator", 20) == 0;
  if (!sg && !(bl == 13 && memcmp(nm, "def_delegator", 13) == 0) &&
      !(bl == 22 && memcmp(nm, "def_instance_delegator", 22) == 0))
    return 0;
  if (plural) *plural = pl;
  if (single) *single = sg;
  return 1;
}

static int fw_str_method_name(const char *s, size_t n) {
  size_t e = n;
  if (e > 1 && (s[e - 1] == '?' || s[e - 1] == '!' || s[e - 1] == '=')) e--;
  if (e == 0 || (s[0] >= '0' && s[0] <= '9')) return 0;
  for (size_t i = 0; i < e; i++)
    if (!sp_word_char(s[i]) && (unsigned char)s[i] < 0x80) return 0;
  return 1;
}

static int fw_splat_elem_name(const char *s, size_t n) {
  if (n == 0 || n >= 160) return 0;
  if (n == 2 && s[0] == '<' && s[1] == '<') return 1;
  size_t e = n;
  if (e > 1 && (s[e - 1] == '?' || s[e - 1] == '!' || s[e - 1] == '=')) e--;
  if (e == 0) return 0;
  for (size_t i = 0; i < e; i++) if (!sp_word_char(s[i])) return 0;
  return 1;
}

/* Validate an accessor spelling before building nodes: returns 1 for a valid
   receiver, 2 if it is a constant/constant-path, 0 otherwise. */
static int fw_recv_valid(const char *s, size_t n) {
  if (n == 0) return 0;
  size_t dot = 0;
  for (size_t k = 1; k + 1 < n; k++) if (s[k] == '.') dot = k;
  if (dot) {
    const char *m = s + dot + 1;
    size_t ml = n - dot - 1;
    size_t me = ml > 1 && (m[ml - 1] == '?' || m[ml - 1] == '!') ? ml - 1 : ml;
    if (me == 0 || (m[0] >= '0' && m[0] <= '9')) return 0;
    for (size_t j = 0; j < me; j++) if (!sp_word_char(m[j])) return 0;
    return fw_recv_valid(s, dot) ? 1 : 0;
  }
  size_t last = 0;
  for (size_t k = 1; k + 1 < n; k++) if (s[k] == ':' && s[k + 1] == ':') last = k;
  if (last) {
    const char *t = s + last + 2;
    size_t tl = n - last - 2;
    if (tl == 0 || t[0] < 'A' || t[0] > 'Z') return 0;
    for (size_t j = 0; j < tl; j++) if (!sp_word_char(t[j])) return 0;
    return fw_recv_valid(s, last) == 2 ? 2 : 0;
  }
  if (n > 2 && s[0] == ':' && s[1] == ':')
    return fw_recv_valid(s + 2, n - 2) == 2 ? 2 : 0;
  size_t i = s[0] == '@' ? 1 : 0, e = n;
  if (i == 0 && n > 1 && (s[n - 1] == '?' || s[n - 1] == '!')) e = n - 1;
  if (i >= e || (s[i] >= '0' && s[i] <= '9')) return 0;
  for (size_t k = i; k < e; k++) if (!sp_word_char(s[k])) return 0;
  if (i == 0 && s[0] >= 'A' && s[0] <= 'Z' && e == n) return 2;
  return 1;
}

static int fw_new_at(NodeTable *nt, const char *type, int at) {
  int id = nt_new_node(nt, type);
  if (id >= 0 && at >= 0) nt_copy_loc(nt, id, at);
  return id;
}

static int fw_new_lvar(NodeTable *nt, const char *name, int at) {
  int id = fw_new_at(nt, "LocalVariableReadNode", at);
  if (id >= 0) nt_node_set_str(nt, id, "name", name);
  return id;
}

static int fw_new_stmts(NodeTable *nt, int stmt, int at) {
  int id = fw_new_at(nt, "StatementsNode", at);
  if (id >= 0) nt_node_set_arr(nt, id, "body", &stmt, 1);
  return id;
}

static int fw_new_call(NodeTable *nt, int recv, const char *name, int arg, int vcall, int at) {
  int id = fw_new_at(nt, "CallNode", at);
  if (id < 0) return -1;
  if (recv >= 0) nt_node_set_ref(nt, id, "receiver", recv);
  nt_node_set_str(nt, id, "name", name);
  if (vcall) nt_set_vcall(nt, id, 1);
  if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) nt_set_ignore_visibility(nt, id, 1);
  if (arg >= 0) {
    int an = fw_new_at(nt, "ArgumentsNode", at);
    nt_node_set_arr(nt, an, "arguments", &arg, 1);
    nt_node_set_ref(nt, id, "arguments", an);
  }
  return id;
}

/* Copy slice s[0..n) into stack buf when it fits, else heap-allocate. */
static char *fw_slice_cstr(const char *s, size_t n, char *buf, size_t cap) {
  char *out = n < cap ? buf : (char *)sp_xmalloc(n + 1);
  memcpy(out, s, n);
  out[n] = '\0';
  return out;
}

/* Build receiver AST nodes in NodeTable for validated accessor `s[0..n)`. */
static int fw_build_recv(NodeTable *nt, const char *s, size_t n, int at) {
  size_t dot = 0;
  for (size_t k = 1; k + 1 < n; k++) if (s[k] == '.') dot = k;
  if (dot) {
    int recv = fw_build_recv(nt, s, dot, at);
    char mbuf[256];
    char *m = fw_slice_cstr(s + dot + 1, n - dot - 1, mbuf, sizeof mbuf);
    int call = fw_new_call(nt, recv, m, -1, 0, at);
    if (m != mbuf) free(m);
    return call;
  }
  size_t last = 0;
  for (size_t k = 1; k + 1 < n; k++) if (s[k] == ':' && s[k + 1] == ':') last = k;
  if (last) {
    int parent = fw_build_recv(nt, s, last, at);
    int cp = fw_new_at(nt, "ConstantPathNode", at);
    char tbuf[256];
    char *t = fw_slice_cstr(s + last + 2, n - last - 2, tbuf, sizeof tbuf);
    nt_node_set_ref(nt, cp, "parent", parent);
    nt_node_set_str(nt, cp, "name", t);
    if (t != tbuf) free(t);
    return cp;
  }
  if (n > 2 && s[0] == ':' && s[1] == ':') {
    int cp = fw_new_at(nt, "ConstantPathNode", at);
    char tbuf[256];
    char *t = fw_slice_cstr(s + 2, n - 2, tbuf, sizeof tbuf);
    nt_node_set_str(nt, cp, "name", t);
    if (t != tbuf) free(t);
    return cp;
  }
  if (n == 4 && memcmp(s, "self", 4) == 0) return fw_new_at(nt, "SelfNode", at);
  if (n == 3 && memcmp(s, "nil", 3) == 0) return fw_new_at(nt, "NilNode", at);
  if (n == 4 && memcmp(s, "true", 4) == 0) return fw_new_at(nt, "TrueNode", at);
  if (n == 5 && memcmp(s, "false", 5) == 0) return fw_new_at(nt, "FalseNode", at);
  char buf[256];
  char *nm = fw_slice_cstr(s, n, buf, sizeof buf);
  int res;
  if (s[0] == '@') {
    res = fw_new_at(nt, "InstanceVariableReadNode", at);
    nt_node_set_str(nt, res, "name", nm);
  } else if (s[0] >= 'A' && s[0] <= 'Z' && s[n - 1] != '?' && s[n - 1] != '!') {
    res = fw_new_at(nt, "ConstantReadNode", at);
    nt_node_set_str(nt, res, "name", nm);
  } else {
    int vcall = !(n > 1 && (s[n - 1] == '?' || s[n - 1] == '!'));
    res = fw_new_call(nt, -1, nm, -1, vcall, at);
  }
  if (nm != buf) free(nm);
  return res;
}

/* The name a call's argument k spells, or NULL (none, or one known only at run time) */
static const char *fw_arg_name(const NodeTable *nt, int call, int k) {
  int n = 0;
  const int *a = nt_call_args(nt, call, &n);
  return k < n ? an_literal_name(nt, a[k]) : NULL;
}
/* Does call id pass a block, or keywords (`keywords`), or a `...` that may hold either? */
static int fw_call_gives(const NodeTable *nt, int id, int keywords) {
  int n = 0;
  const int *a = nt_call_args(nt, id, &n);
  if (n > 0 && nt_kind(nt, a[n - 1]) == NK_ForwardingArgumentsNode) return 1;
  if (!keywords) return nt_ref(nt, id, "block") >= 0;
  return n > 0 && nt_kind(nt, a[n - 1]) == NK_KeywordHashNode;
}
/* May a block, or keywords (`keywords`), reach the method `name`: does the program give one to a call of the name, by a
   send too, or to another name of it (an alias, a delegator's), take the method as an object, or run a super in a def of
   the name? */
static int fw_name_given(Compiler *c, const int *par, int par_n, const char *name, int keywords, int depth) {
  static const char *const sends[] = { "send", "__send__", "public_send" };
  static const char *const takes[] = { "method", "public_method", "instance_method", "public_instance_method" };
  static const char *const renames[] = { "alias_method", "def_delegator", "def_instance_delegator", "def_single_delegator" };
  const NodeTable *nt = c->nt;
  if (depth > 8) return 1;
  for (int id = an_calls_named_first(c, name); id >= 0; id = an_calls_named_next(id))
    if (fw_call_gives(nt, id, keywords)) return 1;
  for (int i = 0; i < 3; i++)
    for (int id = an_calls_named_first(c, sends[i]); id >= 0; id = an_calls_named_next(id)) {
      if (!fw_call_gives(nt, id, keywords)) continue;
      const char *nm = fw_arg_name(nt, id, 0);
      if (!nm || sp_streq(nm, name)) return 1;
    }
  for (int i = 0; i < 4; i++)
    for (int id = an_calls_named_first(c, takes[i]); id >= 0; id = an_calls_named_next(id)) {
      const char *nm = fw_arg_name(nt, id, 0);
      if (nm && sp_streq(nm, name)) return 1;
    }
  for (int i = 0; i < 4; i++)
    for (int id = an_calls_named_first(c, renames[i]); id >= 0; id = an_calls_named_next(id)) {
      const char *old = fw_arg_name(nt, id, 1), *nw = fw_arg_name(nt, id, i ? 2 : 0);
      if (old && nw && sp_streq(old, name) && !sp_streq(nw, name) &&
          fw_name_given(c, par, par_n, nw, keywords, depth + 1)) return 1;
    }
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) {
    int on = nt_ref(nt, id, "old_name"), nn = nt_ref(nt, id, "new_name");
    const char *old = on >= 0 ? an_literal_name(nt, on) : NULL, *nw = nn >= 0 ? an_literal_name(nt, nn) : NULL;
    if (old && nw && sp_streq(old, name) && !sp_streq(nw, name) &&
        fw_name_given(c, par, par_n, nw, keywords, depth + 1)) return 1;
  }
  static const NodeKind supers[] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int i = 0; i < 2; i++)
    NT_FOREACH_KIND(nt, supers[i], id) {
      int p = id;
      while (p >= 0 && p < par_n && nt_kind(nt, p) != NK_DefNode) p = par[p];
      const char *dn = p >= 0 && p < par_n ? nt_str(nt, p, "name") : NULL;
      if (dn && sp_streq(dn, name)) return 1;
    }
  return 0;
}

/* Synthesize one forwarding DefNode: `als` delegating to `meth` of `r`,
   handing on the block of its call where one may be given (`given`), and
   its keywords as keywords where one is given some (`keywords`), as
   Forwardable's own, marked ruby2_keywords, does. */
static int fw_build_def(NodeTable *nt, int given, int keywords, const char *r, size_t rl, const char *meth, size_t ml,
                        const char *als, size_t al, int single, int at) {
  int d = fw_new_at(nt, "DefNode", at);
  nt_node_set_str(nt, d, "name", als);
  if (at >= 0) nt_node_set_int(nt, d, "fw_from", at);
  if (single) nt_node_set_ref(nt, d, "receiver", fw_new_at(nt, "SelfNode", at));
  int ps = fw_new_at(nt, "ParametersNode", at);
  nt_node_set_ref(nt, d, "parameters", ps);
  int body;
  if (al > 1 && als[al - 1] == '=' && sp_word_char(als[al - 2])) {
    int vp = fw_new_at(nt, "RequiredParameterNode", at);
    nt_node_set_str(nt, vp, "name", "_fw_v");
    nt_node_set_arr(nt, ps, "requireds", &vp, 1);
    nt_node_set_str(nt, d, "locals", "_fw_v");
    int target_writer = ml > 1 && meth[ml - 1] == '=' && sp_word_char(meth[ml - 2]);
    body = fw_new_call(nt, fw_build_recv(nt, r, rl, at), meth, fw_new_lvar(nt, "_fw_v", at), 0, at);
    if (target_writer) nt_set_attr_write(nt, body, 1);
  } else {
    int rp = fw_new_at(nt, "RestParameterNode", at);
    nt_node_set_str(nt, rp, "name", "_fw_a");
    nt_node_set_ref(nt, ps, "rest", rp);
    /* (one that hands its arguments on to the same name of an ivar or a
       method's value takes the counts of whatever it reaches:
       splat_builtin_spec_range; a constant's is a class method, whose
       counts are its own) */
    if (ml == al && memcmp(meth, als, al) == 0 && rl > 0 && (r[0] == '@' || r[0] == '_' || (r[0] >= 'a' && r[0] <= 'z')))
      nt_node_set_int(nt, d, "fw_same", 1);
    int blk = given || (ml == 4 && memcmp(meth, "each", 4) == 0) || (ml > 5 && memcmp(meth, "each_", 5) == 0);
    if (keywords) {
      int kp = fw_new_at(nt, "KeywordRestParameterNode", at);
      nt_node_set_str(nt, kp, "name", "_fw_k");
      nt_node_set_ref(nt, ps, "keyword_rest", kp);
    }
    if (blk) {
      int bp = fw_new_at(nt, "BlockParameterNode", at);
      nt_node_set_str(nt, bp, "name", "_fw_b");
      nt_node_set_ref(nt, ps, "block", bp);
      nt_node_set_str(nt, d, "locals", keywords ? "_fw_a,_fw_k,_fw_b" : "_fw_a,_fw_b");
    } else {
      nt_node_set_str(nt, d, "locals", keywords ? "_fw_a,_fw_k" : "_fw_a");
    }
    int arm[2] = { -1, -1 };
    for (int wb = 0; wb < 1 + blk; wb++) {
      int zero = fw_new_at(nt, "IntegerNode", at);
      nt_node_set_int(nt, zero, "value", 0);
      int len = fw_new_call(nt, fw_new_lvar(nt, "_fw_a", at), "length", -1, 0, at);
      int pred = fw_new_call(nt, len, "==", zero, 0, at);
      int c0 = fw_new_call(nt, fw_build_recv(nt, r, rl, at), meth, -1, 0, at);
      int sp = fw_new_at(nt, "SplatNode", at);
      nt_node_set_ref(nt, sp, "expression", fw_new_lvar(nt, "_fw_a", at));
      int c1 = fw_new_call(nt, fw_build_recv(nt, r, rl, at), meth, sp, 0, at);
      int c2 = -1;   /* the call where keywords came */
      if (keywords) {
        int s2 = fw_new_at(nt, "SplatNode", at), as = fw_new_at(nt, "AssocSplatNode", at);
        nt_node_set_ref(nt, s2, "expression", fw_new_lvar(nt, "_fw_a", at));
        nt_node_set_ref(nt, as, "value", fw_new_lvar(nt, "_fw_k", at));
        int args[2] = { s2, fw_new_at(nt, "KeywordHashNode", at) };
        nt_node_set_arr(nt, args[1], "elements", &as, 1);
        c2 = fw_new_call(nt, fw_build_recv(nt, r, rl, at), meth, s2, 0, at);
        nt_node_set_arr(nt, nt_ref(nt, c2, "arguments"), "arguments", args, 2);
        nt_node_set_int(nt, c2, "fw_keywords", 1);
      }
      if (wb) {
        int cs[3] = { c0, c1, c2 };
        for (int k = 0; k < 2 + keywords; k++) {
          int ba = fw_new_at(nt, "BlockArgumentNode", at);
          nt_node_set_ref(nt, ba, "expression", fw_new_lvar(nt, "_fw_b", at));
          nt_node_set_ref(nt, cs[k], "block", ba);
        }
      }
      int f = fw_new_at(nt, "IfNode", at);
      nt_node_set_ref(nt, f, "predicate", pred);
      nt_node_set_ref(nt, f, "statements", fw_new_stmts(nt, c0, at));
      int el = fw_new_at(nt, "ElseNode", at);
      nt_node_set_ref(nt, el, "statements", fw_new_stmts(nt, c1, at));
      nt_node_set_ref(nt, f, "subsequent", el);
      if (keywords) {
        int kf = fw_new_at(nt, "IfNode", at), ke = fw_new_at(nt, "ElseNode", at);
        int none = fw_new_call(nt, fw_new_lvar(nt, "_fw_k", at), "empty?", -1, 0, at);
        nt_mark_builtin_call(nt, none);
        nt_node_set_ref(nt, kf, "predicate", none);
        nt_node_set_ref(nt, kf, "statements", fw_new_stmts(nt, f, at));
        nt_node_set_ref(nt, ke, "statements", fw_new_stmts(nt, c2, at));
        nt_node_set_ref(nt, kf, "subsequent", ke);
        f = kf;
      }
      arm[wb] = f;
    }
    if (blk) {
      int g = fw_new_at(nt, "IfNode", at);
      int bg = fw_new_call(nt, -1, "block_given?", -1, 1, at);
      nt_mark_builtin_call(nt, bg);
      nt_node_set_ref(nt, g, "predicate", bg);
      nt_node_set_ref(nt, g, "statements", fw_new_stmts(nt, arm[1], at));
      int ge = fw_new_at(nt, "ElseNode", at);
      nt_node_set_ref(nt, ge, "statements", fw_new_stmts(nt, arm[0], at));
      nt_node_set_ref(nt, g, "subsequent", ge);
      body = g;
    } else {
      body = arm[0];
    }
  }
  nt_node_set_ref(nt, d, "body", fw_new_stmts(nt, body, at));
  return d;
}

static size_t fw_const_accessor(const NodeTable *nt, int id, char *buf, size_t cap) {
  return nt_const_path_text(nt, id, buf, cap,
                            NT_CP_WRITTEN_NAME | NT_CP_STRIP_OBJECT | NT_CP_PREFIX_ROOT, NULL)
             ? strlen(buf) : 0;
}

static size_t fw_owner_path(const NodeTable *nt, const int *par, int par_n, int stmts_id, char *buf, size_t cap) {
  if (!par) return 0;
  for (int p = (stmts_id >= 0 && stmts_id < par_n) ? par[stmts_id] : -1;
       p >= 0 && p < par_n; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk == NK_DefNode || pk == NK_BlockNode || pk == NK_LambdaNode || pk == NK_SingletonClassNode)
      return 0;
    if (pk == NK_ClassNode || pk == NK_ModuleNode)
      return fw_const_accessor(nt, nt_ref(nt, p, "constant_path"), buf, cap);
  }
  return 0;
}

static size_t fw_interp_sym_text(const NodeTable *nt, int id, const char *var, const char *elem,
                                 char *buf, size_t cap) {
  if (id < 0 || !var || nt_kind(nt, id) != NK_InterpolatedSymbolNode) return 0;
  int np = 0;
  const int *parts = nt_arr(nt, id, "parts", &np);
  size_t o = 0;
  for (int i = 0; i < np; i++) {
    int p = parts[i];
    NodeKind pk = nt_kind(nt, p);
    const char *add = NULL;
    size_t al = 0;
    if (pk == NK_StringNode) {
      add = nt_str(nt, p, "content");
      if (!add) return 0;
      al = strlen(add);
    } else if (pk == NK_EmbeddedStatementsNode) {
      int st = nt_ref(nt, p, "statements");
      int sn = 0;
      const int *sb = st >= 0 && nt_kind(nt, st) == NK_StatementsNode ? nt_arr(nt, st, "body", &sn) : NULL;
      if (sn != 1 || nt_kind(nt, sb[0]) != NK_LocalVariableReadNode) return 0;
      const char *vn = nt_str(nt, sb[0], "name");
      if (!vn || !sp_streq(vn, var)) return 0;
      add = elem; al = strlen(elem);
    } else {
      return 0;
    }
    if (o + al + 1 > cap) return 0;
    memcpy(buf + o, add, al); o += al;
  }
  buf[o] = '\0';
  return o;
}

typedef struct { const char *name; int hit; int writes_only; int skip_nested_unqual; } FwConstScan;

static NtWalkAction fw_const_scan_cb(const NodeTable *nt, int id, int depth, void *ud) {
  FwConstScan *w = (FwConstScan *)ud;
  if (w->hit) return NT_WALK_STOP;
  NodeKind k = nt_kind(nt, id);
  const char *cn = NULL;
  switch (k) {
    case NK_ConstantReadNode: if (w->writes_only || (w->skip_nested_unqual && depth > 0)) return NT_WALK_CONTINUE; cn = nt_str(nt, id, "name"); break;
    case NK_ConstantPathNode: if (w->writes_only) return NT_WALK_CONTINUE; cn = nt_str(nt, id, "name"); break;
    case NK_ConstantWriteNode: if (w->skip_nested_unqual && depth > 0) return NT_WALK_CONTINUE; cn = nt_str(nt, id, "name"); break;
    case NK_ConstantPathWriteNode: {
      int tgt = nt_ref(nt, id, "target");
      if (tgt >= 0 && nt_kind(nt, tgt) == NK_ConstantPathNode) cn = nt_str(nt, tgt, "name");
      break;
    }
    case NK_ConstantOrWriteNode:
    case NK_ConstantAndWriteNode:
    case NK_ConstantOperatorWriteNode:
    case NK_ConstantTargetNode:
      if (w->skip_nested_unqual && depth > 0) return NT_WALK_CONTINUE;
      cn = nt_str(nt, id, "name");
      break;
    case NK_ConstantPathTargetNode:
      cn = nt_str(nt, id, "name");
      break;
    case NK_ConstantPathOrWriteNode:
    case NK_ConstantPathAndWriteNode:
    case NK_ConstantPathOperatorWriteNode: {
      int tgt = nt_ref(nt, id, "target");
      if (tgt >= 0 && nt_kind(nt, tgt) == NK_ConstantPathNode) cn = nt_str(nt, tgt, "name");
      break;
    }
    case NK_CallNode: {
      const char *mn = nt_str(nt, id, "name");
      if (mn && is_code_eval_name(mn) && nt_ref(nt, id, "block") < 0) {
        int an = 0; const int *av = nt_call_args(nt, id, &an);
        if (an >= 1) {
          const char *sv = nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
          if (!sv || strstr(sv, w->name)) { w->hit = 1; return NT_WALK_STOP; }
        }
      }
      return NT_WALK_CONTINUE;
    }
    default: return NT_WALK_CONTINUE;
  }
  if (cn && sp_streq(cn, w->name)) { w->hit = 1; return NT_WALK_STOP; }
  return NT_WALK_CONTINUE;
}

static int fw_subtree_names_const(const NodeTable *nt, int root, const char *name, int writes_only) {
  FwConstScan s = { name, 0, writes_only, 0 };
  nt_walk_preorder(nt, root, fw_const_scan_cb, &s);
  return s.hit;
}

static int fw_subtree_names_qual_const(const NodeTable *nt, int root, const char *name) {
  NodeKind rk = nt_kind(nt, root);
  int skip_unqual = rk == NK_ModuleNode || (rk == NK_ClassNode && nt_ref(nt, root, "superclass") < 0);
  FwConstScan s = { name, 0, 0, skip_unqual };
  nt_walk_preorder(nt, root, fw_const_scan_cb, &s);
  return s.hit;
}

static int fw_names_array(const NodeTable *nt, int v, int allow_each_method) {
  while (v >= 0) {
    NodeKind k = nt_kind(nt, v);
    if (k == NK_ArrayNode) return v;
    if (k == NK_ParenthesesNode) {
      int b = nt_ref(nt, v, "body"), bn = 0;
      const int *bb = b >= 0 && nt_kind(nt, b) == NK_StatementsNode ? nt_arr(nt, b, "body", &bn) : NULL;
      if (bn != 1) return -1;
      v = bb[0];
      continue;
    }
    if (k == NK_CallNode) {
      const char *m = nt_str(nt, v, "name");
      int rv = nt_ref(nt, v, "receiver"), blk = nt_ref(nt, v, "block");
      if (!m || rv < 0 || nt_ref(nt, v, "arguments") >= 0) return -1;
      if (strcmp(m, "freeze") == 0) {
        if (blk >= 0) return -1;
        v = rv; continue;
      }
      if (allow_each_method && strcmp(m, "each") == 0) {
        if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return -1;
        int ex = nt_ref(nt, blk, "expression");
        if (ex < 0 || nt_kind(nt, ex) != NK_CallNode) return -1;
        const char *mm = nt_str(nt, ex, "name");
        int an = 0;
        const int *av = nt_call_args(nt, ex, &an);
        if (!mm || !sp_streq(mm, METHOD_NAME) || nt_ref(nt, ex, "receiver") >= 0 ||
            nt_ref(nt, ex, "block") >= 0 || an != 1 || nt_kind(nt, av[0]) != NK_SymbolNode ||
            !is_attr_name(nt_str(nt, av[0], "value")))
          return -1;
        v = rv; continue;
      }
      return -1;
    }
    return -1;
  }
  return -1;
}

static int fw_extract_array_names(const NodeTable *nt, int arr, int splat_check, char ***out) {
  int ne = 0;
  const int *els = nt_arr(nt, arr, "elements", &ne);
  if (ne <= 0) return -1;
  char **names = sp_xmalloc(sizeof *names * (size_t)ne);
  for (int i = 0; i < ne; i++) {
    NodeKind ek = nt_kind(nt, els[i]);
    const char *key = ek == NK_SymbolNode ? "value" : ek == NK_StringNode ? "content" : NULL;
    const char *s = key ? nt_str(nt, els[i], key) : NULL;
    size_t sl = key ? nt_str_len(nt, els[i], key) : 0;
    if (!s || sl == 0 || strlen(s) != sl || (splat_check && !fw_splat_elem_name(s, sl))) {
      for (int k = 0; k < i; k++) free(names[k]);
      free(names);
      return -1;
    }
    names[i] = sp_xstrdup(s);
  }
  *out = names;
  return ne;
}

/* Resolve `*CONST` in `def_delegators ..., *CONST` inside `stmts_id` using AST
   nodes: CONST must have one write in the same non-top-level body ahead of
   `stmt`, no other writes or mutating/reflective uses in the file, and a
   literal Symbol/String Array (optionally `.freeze`). */
static int fw_const_splat_names(const NodeTable *nt, const int *par, int par_n, int stmts_id, int stmt,
                                const char *cname, char ***out) {
  if (!cname || stmts_id < 0 || stmts_id >= par_n || par[stmts_id] < 0 ||
      nt_kind(nt, par[stmts_id]) == NK_ProgramNode)
    return -1;
  int bn = 0;
  const int *bb = nt_arr(nt, stmts_id, "body", &bn);
  int wnode = -1, wi = -1, at = bn;
  for (int i = 0; i < bn; i++) {
    if (bb[i] == stmt) { at = i; break; }
    const char *wn = nt_kind(nt, bb[i]) == NK_ConstantWriteNode ? nt_str(nt, bb[i], "name") : NULL;
    if (wn && sp_streq(wn, cname)) {
      if (wnode >= 0) return -1;
      wnode = bb[i]; wi = i;
    }
  }
  if (wnode < 0 || at >= bn) return -1;
  int arr = fw_names_array(nt, nt_ref(nt, wnode, "value"), 0);
  if (arr < 0) return -1;
  /* def_delegators reads the names when it runs. With nothing but defs
     between the constant's literal write and it, no code runs in between,
     so nothing anywhere else in the file -- a later const_set, a computed
     const_get (Active Support's constantize), a mutating read -- can
     change the names it reads. A def runs code only through a definition
     hook: where the program defines method_added or
     singleton_method_added, which may change the names, a def is no
     inert statement. */
  { int inert = 1, hooked = -1;
    for (int i = wi + 1; i < at && inert; i++) {
      inert = nt_kind(nt, bb[i]) == NK_DefNode;
      if (inert && hooked < 0) hooked = fw_program_defines_def_hook(nt);
      if (hooked > 0) inert = 0;
    }
    if (inert) return fw_extract_array_names(nt, arr, 1, out); }
  int all_syms = 1;
  { int en = 0; const int *ev = nt_arr(nt, arr, "elements", &en);
    for (int j = 0; j < en; j++) if (nt_kind(nt, ev[j]) != NK_SymbolNode) { all_syms = 0; break; } }
  static const char *const ro_arr_sym[] = {
    "each", "each_with_index", "include?", "map", "size", "length", "first", "last",
    "join", "freeze", "frozen?", "dup", "any?", "all?", "none?", "count",
    "index", "sort", "min", "max", "inspect", "to_s", "empty?", NULL
  };
  static const char *const ro_arr_str[] = {
    "include?", "size", "length", "join", "freeze", "frozen?", "index",
    "inspect", "to_s", "empty?", NULL
  };
  const char *const *ro_arr = all_syms ? ro_arr_sym : ro_arr_str;
  static const char *const reflect[] = { "const_get", "const_set", "remove_const", NULL };
  long long fno = nt_int(nt, wnode, "node_src_file", 0);
  if (fno <= 0) fno = nt_int(nt, wnode, "node_file", 0);
  long long sfno = nt_int(nt, stmt, "node_src_file", 0);
  if (sfno <= 0) sfno = nt_int(nt, stmt, "node_file", 0);
  int lim = nt->count < par_n ? nt->count : par_n;
  for (int i = 0; i < lim; i++) {
    if (par[i] < 0 && i != nt->root_id) continue;
    NodeKind k = nt_kind(nt, i);
    long long nf = nt_int(nt, i, "node_src_file", 0);
    if (nf <= 0) nf = nt_int(nt, i, "node_file", 0);
    if (k == NK_NONE || (nf != fno && nf != sfno)) continue;
    switch (k) {
      case NK_ConstantWriteNode:
      case NK_ConstantOrWriteNode:
      case NK_ConstantAndWriteNode:
      case NK_ConstantOperatorWriteNode:
      case NK_ConstantTargetNode:
      case NK_ConstantPathTargetNode: {
        const char *nm = nt_str(nt, i, "name");
        if (i != wnode && nm && sp_streq(nm, cname)) return -1;
        break;
      }
      case NK_ConstantPathNode: {
        const char *nm = nt_str(nt, i, "name");
        if (nm && sp_streq(nm, cname)) return -1;
        break;
      }
      case NK_ConstantPathWriteNode:
      case NK_ConstantPathOrWriteNode:
      case NK_ConstantPathAndWriteNode:
      case NK_ConstantPathOperatorWriteNode: {
        int tgt = nt_ref(nt, i, "target");
        const char *nm = tgt >= 0 ? nt_str(nt, tgt, "name") : NULL;
        if (nm && sp_streq(nm, cname)) return -1;
        break;
      }
      case NK_ConstantReadNode: {
        const char *nm = nt_str(nt, i, "name");
        if (nm && sp_streq(nm, cname)) {
          int p = par[i];
          if (p >= 0 && nt_kind(nt, p) == NK_SplatNode) {
            if (all_syms) break;
            int pp = p < par_n ? par[p] : -1;
            int ppp = (pp >= 0 && pp < par_n) ? par[pp] : -1;
            if (ppp == stmt) break;
            return -1;
          }
          const char *pm = (p >= 0 && nt_kind(nt, p) == NK_CallNode && nt_ref(nt, p, "receiver") == i)
                           ? nt_str(nt, p, "name") : NULL;
          if (pm && str_in(pm, ro_arr)) {
            /* `each` / `each_with_index` return the receiver array, so reject
               them when their return value is used by an enclosing expression
               (e.g. `METHODS.each { ... } << :last`). */
            if (is_each_or_index(pm) &&
                (p >= par_n || par[p] < 0 || nt_kind(nt, par[p]) != NK_StatementsNode))
              return -1;
            break;
          }
          return -1;
        }
        break;
      }
      case NK_CallNode: {
        const char *nm = nt_str(nt, i, "name");
        if (nm && str_in(nm, reflect)) {
          int an = 0; const int *av = nt_call_args(nt, i, &an);
          NodeKind ak = an >= 1 ? nt_kind(nt, av[0]) : NK_NONE;
          const char *lit = ak == NK_SymbolNode ? nt_str(nt, av[0], "value")
                          : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
          if (!lit || sp_streq(lit, cname)) return -1;
        }
        if (i != stmt && nm && is_code_eval_name(nm) && nt_ref(nt, i, "block") < 0) {
          int an = 0; const int *av = nt_call_args(nt, i, &an);
          if (an >= 1) {
            const char *sv = nt_kind(nt, av[0]) == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
            if (!sv || strstr(sv, cname)) return -1;
          }
        }
        break;
      }
      case NK_SymbolNode:
      case NK_StringNode: {
        const char *val = k == NK_SymbolNode ? nt_str(nt, i, "value") : nt_str(nt, i, "content");
        if (val && sp_streq(val, cname)) return -1;
        break;
      }
      default:
        break;
    }
  }
  return fw_extract_array_names(nt, arr, 1, out);
}

/* Returns >0 (count of names) when `cname` is a single literal array write in
   `list_id` ahead of `loop_stmt`, 0 when `cname` is not mentioned locally in
   `list_id`, and -1 when `cname` is written/mentioned locally but rejected. */
static int fw_body_const_names(const NodeTable *nt, int list_id, const char *cname, int loop_stmt, char ***out) {
  if (!cname) return 0;
  int bn = 0;
  const int *bb = nt_arr(nt, list_id, "body", &bn);
  int w = -1, at = bn, saw = 0;
  for (int i = 0; i < bn; i++) {
    int s = bb[i];
    if (s == loop_stmt) { at = i; continue; }
    if (!fw_subtree_names_const(nt, s, cname, 0)) continue;
    saw = 1;
    const char *wn = nt_kind(nt, s) == NK_ConstantWriteNode ? nt_str(nt, s, "name") : NULL;
    if (w >= 0 || !wn || !sp_streq(wn, cname)) return -1;
    w = i;
  }
  if (!saw) return 0;
  if (w < 0 || w >= at) return -1;
  int arr = fw_names_array(nt, nt_ref(nt, bb[w], "value"), 1);
  return arr >= 0 ? fw_extract_array_names(nt, arr, 0, out) : -1;
}

static int fw_body_class_body(const NodeTable *nt, int list_id, const char *owner, int loop_stmt) {
  if (!owner) return -1;
  int bn = 0;
  const int *bb = nt_arr(nt, list_id, "body", &bn);
  int found = -1;
  for (int i = 0; i < bn; i++) {
    int s = bb[i];
    if (s == loop_stmt) break;
    NodeKind sk = nt_kind(nt, s);
    if (sk != NK_ClassNode && sk != NK_ModuleNode) continue;
    int cp = nt_ref(nt, s, "constant_path");
    const char *cn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
    if (!cn || !sp_streq(cn, owner)) continue;
    if (found >= 0) return -1;
    int body = nt_ref(nt, s, "body");
    if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return -1;
    found = body;
  }
  return found;
}

/* Full enclosing namespace prefix for node `id` (walking ClassNode/ModuleNode
   parents via `par[]`), e.g. "API::Sub" or "" at top level. Returns 1 on fit,
   0 if the prefix overflows `cap` (leaving `buf` empty). */
int fw_enclosing_prefix(const NodeTable *nt, const int *par, int par_n, int id, char *buf, size_t cap) {
  if (!cap) return 0;
  buf[0] = '\0';
  if (!par || id < 0 || id >= par_n) return 1;
  /* Parents arrive inside out. Keep the completed suffix at the end so
     each namespace can use all remaining space, regardless of depth. */
  size_t start = cap;
  for (int p = par[id]; p >= 0 && p < par_n; p = par[p]) {
    NodeKind pk = nt_kind(nt, p);
    if (pk != NK_ClassNode && pk != NK_ModuleNode) continue;
    int cp = nt_ref(nt, p, "constant_path");
    size_t sep = start < cap ? 2 : 0;
    if (start <= sep) { buf[0] = '\0'; return 0; }
    int rooted = 0;
    if (!nt_const_path_text(nt, cp, buf, start - sep, NT_CP_WRITTEN_NAME | NT_CP_STRIP_OBJECT, &rooted))
      return 0;
    size_t len = strlen(buf);
    start -= sep;
    if (sep) memcpy(buf + start, "::", sep);
    start -= len;
    memmove(buf + start, buf, len);
    if (rooted) break;
  }
  memmove(buf, buf + start, cap - start);
  buf[cap - start] = '\0';
  return 1;
}

/* Full qualified path of a ClassNode, ModuleNode, ConstantWriteNode, or
   ConstantPathWriteNode (including enclosing namespaces unless root-anchored). */
static void fw_decl_qual_path(const NodeTable *nt, const int *par, int par_n, int node, char *buf, size_t cap) {
  buf[0] = '\0';
  NodeKind k = nt_kind(nt, node);
  int cp = node, rooted = 0;
  unsigned flags = NT_CP_WRITTEN_NAME | NT_CP_STRIP_OBJECT;
  if (k == NK_ClassNode || k == NK_ModuleNode) cp = nt_ref(nt, node, "constant_path");
  else if (k == NK_ConstantPathWriteNode) cp = nt_ref(nt, node, "target");
  else if (k == NK_ConstantWriteNode) flags = NT_CP_WRITE;
  else return;
  /* The root marker controls lookup but takes no space in the identity. */
  char local[256];
  if (!nt_const_path_text(nt, cp, local, sizeof local, flags, &rooted)) return;
  if (!rooted && !fw_enclosing_prefix(nt, par, par_n, node, buf, cap)) return;
  size_t pre = strlen(buf), sep = pre ? 2 : 0, len = strlen(local);
  if (pre + sep + len >= cap) { buf[0] = '\0'; return; }
  if (sep) memcpy(buf + pre, "::", sep);
  memcpy(buf + pre + sep, local, len + 1);
}

/* Check whether RHS `v` (written at `w`) defines a class/module constant. */
static int fw_write_val_is_class(const NodeTable *nt, const int *par, int par_n, int w, int v, int depth) {
  if (v < 0) return 0;
  NodeKind vk = nt_kind(nt, v);
  if (vk == NK_CallNode) {
    int r = nt_ref(nt, v, "receiver");
    const char *mn = nt_str(nt, v, "name");
    const char *rn = (r >= 0 && nt_is_const_ref_kind(nt_kind(nt, r))) ? nt_str(nt, r, "name") : NULL;
    return mn && rn && is_class_builder(rn, mn);
  }
  if (nt_is_const_ref_kind(vk)) {
    char vbuf[256];
    size_t vl = fw_const_accessor(nt, v, vbuf, sizeof vbuf);
    int ws = (par && w < par_n) ? par[w] : -1;
    return vl > 0 && fw_const_is_class_or_module(nt, par, par_n, ws, vbuf, depth + 1);
  }
  return 0;
}

/* Classify an exact qualified constant path `cand` against program declarations
   and writes. Returns 1 if `cand` binds to a class/module, 0 if it binds to a
   non-class value, and -1 if no declaration/write in the program matches `cand`. */
int fw_classify_exact_const(const NodeTable *nt, const int *par, int par_n, const char *cand, int depth) {
  int saw_write = 0, all_class_writes = 1;
  NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
    char qn[256];
    fw_decl_qual_path(nt, par, par_n, w, qn, sizeof qn);
    if (!sp_streq(qn, cand)) continue;
    saw_write = 1;
    if (!fw_write_val_is_class(nt, par, par_n, w, nt_ref(nt, w, "value"), depth)) all_class_writes = 0;
  }
  NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
    char qn[256];
    fw_decl_qual_path(nt, par, par_n, w, qn, sizeof qn);
    if (!sp_streq(qn, cand)) continue;
    saw_write = 1;
    if (!fw_write_val_is_class(nt, par, par_n, w, nt_ref(nt, w, "value"), depth)) all_class_writes = 0;
  }
  NT_FOREACH_KIND(nt, NK_CallNode, cid) {
    const char *mn = nt_str(nt, cid, "name");
    if (!mn || !is_const_set_name(mn) || nt_ref(nt, cid, "block") >= 0) continue;
    int an = 0; const int *av = nt_call_args(nt, cid, &an);
    if (an != 2) continue;
    NodeKind a0k = nt_kind(nt, av[0]);
    const char *cn = a0k == NK_SymbolNode ? nt_str(nt, av[0], "value")
                   : a0k == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (!cn || !cn[0]) continue;
    int rv = nt_ref(nt, cid, "receiver");
    char qn[256] = "";
    if (rv < 0 || nt_kind(nt, rv) == NK_SelfNode) {
      char pre[256];
      if (!fw_enclosing_prefix(nt, par, par_n, cid, pre, sizeof pre)) continue;
      if (pre[0]) snprintf(qn, sizeof qn, "%s::%s", pre, cn);
      else snprintf(qn, sizeof qn, "%s", cn);
    } else if (nt_is_const_ref_kind(nt_kind(nt, rv))) {
      char rbuf[256];
      if (!fw_const_accessor(nt, rv, rbuf, sizeof rbuf)) continue;
      const char *rp = (rbuf[0] == ':' && rbuf[1] == ':') ? rbuf + 2 : rbuf;
      snprintf(qn, sizeof qn, "%s::%s", rp, cn);
    } else continue;
    if (!sp_streq(qn, cand)) continue;
    saw_write = 1;
    if (!fw_write_val_is_class(nt, par, par_n, cid, av[1], depth)) all_class_writes = 0;
  }
  if (saw_write) return all_class_writes;
  NT_FOREACH_KIND(nt, NK_ClassNode, cid) {
    char qn[256];
    fw_decl_qual_path(nt, par, par_n, cid, qn, sizeof qn);
    if (sp_streq(qn, cand)) return 1;
  }
  NT_FOREACH_KIND(nt, NK_ModuleNode, mid) {
    char qn[256];
    fw_decl_qual_path(nt, par, par_n, mid, qn, sizeof qn);
    if (sp_streq(qn, cand)) return 1;
  }
  return -1;
}

/* True when constant accessor `path` (written inside `stmts_id`) names a class
   or module rather than a value constant holding an accessor spelling (e.g.
   `TARGET = :@items`). Resolves lexical scopes from innermost outward before
   falling back to builtins. */
static int fw_const_is_class_or_module(const NodeTable *nt, const int *par, int par_n, int stmts_id,
                                       const char *path, int depth) {
  if (!path || !*path || depth > 8) return 0;
  if (path[0] == ':' && path[1] == ':') {
    const char *bp = path + 2;
    int r = fw_classify_exact_const(nt, par, par_n, bp, depth);
    if (r >= 0) return r;
    return builtin_core_class_slot(bp) >= 0 || is_builtin_class_name(bp) || is_builtin_module_name(bp);
  }
  char scope[256] = "";
  if (par && stmts_id >= 0 && stmts_id < par_n) {
    if (!fw_enclosing_prefix(nt, par, par_n, stmts_id, scope, sizeof scope)) return 0;
  }
  size_t sl = strlen(scope);
  while (sl > 0) {
    char cand[512];
    snprintf(cand, sizeof cand, "%.*s::%s", (int)sl, scope, path);
    int r = fw_classify_exact_const(nt, par, par_n, cand, depth);
    if (r >= 0) return r;
    const char *sep = NULL;
    for (size_t i = sl; i >= 2; i--)
      if (scope[i - 2] == ':' && scope[i - 1] == ':') { sep = scope + i - 2; break; }
    sl = sep ? (size_t)(sep - scope) : 0;
  }
  int r = fw_classify_exact_const(nt, par, par_n, path, depth);
  if (r >= 0) return r;
  return builtin_core_class_slot(path) >= 0 || is_builtin_class_name(path) || is_builtin_module_name(path);
}

/* Match/lower one `def_*delegator(s)` call `stmt` (inside `stmts_id`, with
   optional loop substitution `var` -> `elem`). When `out` is NULL, validates
   only without creating nodes (c is read only with it). Returns 1 if matched/lowered, 0 otherwise. */
static int fw_try_delegator(Compiler *c, NodeTable *nt, const int *par, int par_n, int stmts_id, int stmt,
                            const char *var, const char *elem,
                            int **out, int *nout, int *capout, int pending_stmt) {
  if (nt_kind(nt, stmt) != NK_CallNode) return 0;
  if (nt_ref(nt, stmt, "receiver") >= 0 || nt_ref(nt, stmt, "block") >= 0) return 0;
  int plural = 0, single = 0;
  if (!an_forwardable_delegator_kind(nt_str(nt, stmt, "name"), &plural, &single)) return 0;
  int argc = 0;
  const int *argv = nt_call_args(nt, stmt, &argc);
  if (argc < 2) return 0;
  char rbuf[256];
  const char *r = NULL;
  size_t rl = 0;
  int a0 = argv[0];
  NodeKind a0k = nt_kind(nt, a0);
  if (a0k == NK_SymbolNode || a0k == NK_StringNode) {
    const char *ak_key = a0k == NK_SymbolNode ? "value" : "content";
    r = nt_str(nt, a0, ak_key);
    rl = r ? strlen(r) : 0;
    if (r && nt_str_len(nt, a0, ak_key) != rl) r = NULL;
  } else if (nt_is_const_ref_kind(a0k)) {
    rl = fw_const_accessor(nt, a0, rbuf, sizeof rbuf);
    if (rl > 0 && fw_const_is_class_or_module(nt, par, par_n, stmts_id, rbuf, 0)) r = rbuf;
  } else if (a0k == NK_SelfNode) {
    rl = fw_owner_path(nt, par, par_n, stmts_id, rbuf, sizeof rbuf);
    r = rbuf;
  }
  if (!r || rl == 0 || !fw_recv_valid(r, rl)) return 0;
  int ncap = argc + 8, n = 0, ok = 1;
  char **names = sp_xmalloc(sizeof *names * (size_t)ncap);
  for (int i = 1; i < argc && ok; i++) {
    int a = argv[i];
    NodeKind ak = nt_kind(nt, a);
    const char *s = NULL;
    size_t sl = 0;
    char ibuf[160];
    char **cs = NULL;
    int ncs = 0;
    if (ak == NK_SymbolNode) {
      s = nt_str(nt, a, "value");
      sl = s ? strlen(s) : 0;
      if (sl > 0 && nt_str_len(nt, a, "value") == sl && s[0] != '@' && s[0] != '$') ncs = 1;
      else ok = 0;
    } else if (ak == NK_InterpolatedSymbolNode && var) {
      sl = fw_interp_sym_text(nt, a, var, elem, ibuf, sizeof ibuf);
      if (sl > 0 && ibuf[0] != '@' && ibuf[0] != '$') { s = ibuf; ncs = 1; }
      else ok = 0;
    } else if (ak == NK_StringNode) {
      s = nt_str(nt, a, "content");
      sl = s ? strlen(s) : 0;
      if (sl > 0 && nt_str_len(nt, a, "content") == sl && fw_str_method_name(s, sl)) ncs = 1;
      else ok = 0;
    } else if (ak == NK_SplatNode) {
      int ex = nt_ref(nt, a, "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_ConstantReadNode) {
        ncs = fw_const_splat_names(nt, par, par_n, stmts_id, stmt, nt_str(nt, ex, "name"), &cs);
        if (ncs <= 0) ok = 0;
      } else ok = 0;
    } else {
      ok = 0;
    }
    for (int j = 0; j < ncs && ok; j++) {
      SP_VEC_ENSURE(names, ncap, n + 1, 16);
      names[n++] = cs ? cs[j] : sp_xstrdup(s);
    }
    if (!ok && cs) { for (int j = 0; j < ncs; j++) free(cs[j]); }
    free(cs);
  }
  if (ok && (n == 0 || (!plural && n > 2))) ok = 0;
  if (ok && pending_stmt >= 0 && !single) {
    if (!plural) sce_pending_add(pending_stmt, names[n - 1]);
    else {
      for (int i = 0; i < n; i++)
        if (!is_forwardable_reserved_name(names[i])) sce_pending_add(pending_stmt, names[i]);
    }
  }
  if (ok && out) {
    char *rcopy = sp_xmalloc(rl + 1);
    memcpy(rcopy, r, rl); rcopy[rl] = '\0';
    if (!plural) {
      int def = fw_build_def(nt, fw_name_given(c, par, par_n, names[n - 1], 0, 0),
                             fw_name_given(c, par, par_n, names[n - 1], 1, 0), rcopy, rl, names[0], strlen(names[0]),
                             names[n - 1], strlen(names[n - 1]), single, stmt);
      SP_VEC_ENSURE(*out, *capout, *nout + 1, 16);
      (*out)[(*nout)++] = def;
    } else {
      for (int i = 0; i < n; i++) {
        if (is_forwardable_reserved_name(names[i])) continue;
        int def = fw_build_def(nt, fw_name_given(c, par, par_n, names[i], 0, 0),
                               fw_name_given(c, par, par_n, names[i], 1, 0), rcopy, rl, names[i], strlen(names[i]),
                               names[i], strlen(names[i]), single, stmt);
        SP_VEC_ENSURE(*out, *capout, *nout + 1, 16);
        (*out)[(*nout)++] = def;
      }
    }
    free(rcopy);
  }
  for (int i = 0; i < n; i++) free(names[i]);
  free(names);
  return ok;
}

/* Match/lower `(Owner::)CONST.each { |name| def_*delegators ... }` inside `stmts_id`. */
static int fw_try_delegator_loop(Compiler *c, NodeTable *nt, const int *par, int par_n, int stmts_id, int stmt,
                                 int **out, int *nout, int *capout, int pending_stmt) {
  if (nt_kind(nt, stmt) != NK_CallNode) return 0;
  const char *mn = nt_str(nt, stmt, "name");
  if (!mn || strcmp(mn, "each") != 0) return 0;
  int rv = nt_ref(nt, stmt, "receiver"), blk = nt_ref(nt, stmt, "block");
  if (rv < 0 || nt_ref(nt, stmt, "arguments") >= 0 || blk < 0 || nt_kind(nt, blk) != NK_BlockNode) return 0;
  int bp = nt_ref(nt, blk, "parameters");
  int ps = bp >= 0 && nt_kind(nt, bp) == NK_BlockParametersNode ? nt_ref(nt, bp, "parameters") : -1;
  if (ps < 0 || nt_kind(nt, ps) != NK_ParametersNode) return 0;
  int nr = 0, no = 0, np = 0, nk = 0;
  const int *req = nt_arr(nt, ps, "requireds", &nr);
  nt_arr(nt, ps, "optionals", &no);
  nt_arr(nt, ps, "posts", &np);
  nt_arr(nt, ps, "keywords", &nk);
  if (nr != 1 || no || np || nk || nt_ref(nt, ps, "rest") >= 0 ||
      nt_ref(nt, ps, "keyword_rest") >= 0 || nt_ref(nt, ps, "block") >= 0 ||
      nt_kind(nt, req[0]) != NK_RequiredParameterNode)
    return 0;
  int bbody = nt_ref(nt, blk, "body"), bsn = 0;
  const int *bs = bbody >= 0 && nt_kind(nt, bbody) == NK_StatementsNode ? nt_arr(nt, bbody, "body", &bsn) : NULL;
  if (bsn <= 0) return 0;
  int tbl = rv;
  while (tbl >= 0 && nt_kind(nt, tbl) == NK_ParenthesesNode) {
    int pb = nt_ref(nt, tbl, "body"), pbn = 0;
    const int *pbb = pb >= 0 && nt_kind(nt, pb) == NK_StatementsNode ? nt_arr(nt, pb, "body", &pbn) : NULL;
    if (pbn != 1) return 0;
    tbl = pbb[0];
  }
  char **names = NULL;
  int n = -1;
  NodeKind tk = nt_kind(nt, tbl);
  if (tk == NK_ConstantReadNode) {
    n = fw_body_const_names(nt, stmts_id, nt_str(nt, tbl, "name"), stmt, &names);
  } else if (tk == NK_ConstantPathNode) {
    int tp = nt_ref(nt, tbl, "parent");
    if (tp < 0 || nt_kind(nt, tp) != NK_ConstantReadNode) return 0;
    const char *owner = nt_str(nt, tp, "name"), *cn = nt_str(nt, tbl, "name");
    int inner = fw_body_class_body(nt, stmts_id, owner, stmt);
    if (inner >= 0) n = fw_body_const_names(nt, inner, cn, -1, &names);
    int obn = 0;
    const int *obb = nt_arr(nt, stmts_id, "body", &obn);
    for (int i = 0; n >= 0 && i < obn; i++) {
      int s = obb[i];
      if (s == stmt) continue;
      NodeKind sk = nt_kind(nt, s);
      int ow_hit = fw_subtree_names_const(nt, s, owner, 1);
      int is_owner_body = (sk == NK_ClassNode || sk == NK_ModuleNode) && nt_ref(nt, s, "body") == inner;
      int is_owner_reopen = !is_owner_body && (sk == NK_ClassNode || sk == NK_ModuleNode) &&
                            nt_ref(nt, s, "constant_path") >= 0 &&
                            nt_kind(nt, nt_ref(nt, s, "constant_path")) == NK_ConstantReadNode &&
                            nt_str(nt, nt_ref(nt, s, "constant_path"), "name") &&
                            sp_streq(nt_str(nt, nt_ref(nt, s, "constant_path"), "name"), owner);
      int cn_hit = !ow_hit && !is_owner_body &&
                   (is_owner_reopen ? fw_subtree_names_const(nt, s, cn, 0) : fw_subtree_names_qual_const(nt, s, cn));
      if (ow_hit || cn_hit) {
        for (int k = 0; k < n; k++) free(names[k]);
        free(names); names = NULL; n = -1;
      }
    }
  }
  if (n <= 0) { free(names); return 0; }
  const char *var = nt_str(nt, req[0], "name");
  int ok = 1;
  for (int e = 0; e < n && ok; e++)
    for (int i = 0; i < bsn && ok; i++)
      ok = fw_try_delegator(c, nt, par, par_n, stmts_id, bs[i], var, names[e], NULL, NULL, NULL, -1);
  if (ok && (out || pending_stmt >= 0)) {
    /* copy bs[] and var before emitting new nodes into nt */
    char *vcopy = sp_xstrdup(var);
    int *bscopy = sp_xmalloc(sizeof(int) * (size_t)bsn);
    memcpy(bscopy, bs, sizeof(int) * (size_t)bsn);
    for (int e = 0; e < n; e++)
      for (int i = 0; i < bsn; i++)
        fw_try_delegator(c, nt, par, par_n, stmts_id, bscopy[i], vcopy, names[e], out, nout, capout, pending_stmt);
    free(bscopy);
    free(vcopy);
  }
  for (int k = 0; k < n; k++) free(names[k]);
  free(names);
  return ok;
}

static int fw_stmts_has_candidate(const NodeTable *nt, int id) {
  int bn = 0;
  const int *bb = nt_arr(nt, id, "body", &bn);
  for (int i = 0; i < bn; i++) {
    int s = bb[i];
    if (nt_kind(nt, s) != NK_CallNode) continue;
    const char *nm = nt_str(nt, s, "name");
    if (nt_ref(nt, s, "receiver") < 0 && an_forwardable_delegator_kind(nm, NULL, NULL)) return 1;
    if (nm && strcmp(nm, "each") == 0 && nt_ref(nt, s, "block") >= 0) return 1;
  }
  return 0;
}

int desugar_forwardable_delegators_gate(Compiler *c, LowerCtx *lc) {
  const NodeTable *nt = c->nt;
  int start = lc ? lc->fw_gate_scanned : 0;
  for (int id = start; id < nt->count; id++) {
    if (nt_kind(nt, id) == NK_CallNode && nt_ref(nt, id, "receiver") < 0 &&
        an_forwardable_delegator_kind(nt_str(nt, id, "name"), NULL, NULL))
      return 1;
  }
  if (lc) lc->fw_gate_scanned = nt->count;
  return 0;
}

static int fw_body_has_user_delegator_def(const NodeTable *nt, int id, int in_sclass) {
  int bn = 0;
  const int *bb = nt_arr(nt, id, "body", &bn);
  for (int i = 0; i < bn; i++) {
    NodeKind k = nt_kind(nt, bb[i]);
    if (k == NK_DefNode && an_forwardable_delegator_kind(nt_str(nt, bb[i], "name"), NULL, NULL)) {
      int has_recv = nt_ref(nt, bb[i], "receiver") >= 0;
      if (in_sclass ? !has_recv : has_recv) return 1;
    }
    if (!in_sclass && k == NK_SingletonClassNode) {
      int sb = nt_ref(nt, bb[i], "body");
      int ex = nt_ref(nt, bb[i], "expression");
      if (ex >= 0 && nt_kind(nt, ex) == NK_SelfNode &&
          sb >= 0 && nt_kind(nt, sb) == NK_StatementsNode && fw_body_has_user_delegator_def(nt, sb, 1))
        return 1;
    }
  }
  return 0;
}

static int fw_body_extends_forwardable(const NodeTable *nt, int id) {
  int bn = 0;
  const int *bb = nt_arr(nt, id, "body", &bn);
  for (int i = 0; i < bn; i++) {
    if (nt_kind(nt, bb[i]) != NK_CallNode || nt_ref(nt, bb[i], "receiver") >= 0) continue;
    const char *nm = nt_str(nt, bb[i], "name");
    if (!nm || (!is_extend_name(nm) && !is_include_name(nm))) continue;
    int an = 0; const int *av = nt_call_args(nt, bb[i], &an);
    for (int a = 0; a < an; a++) {
      NodeKind ak = nt_kind(nt, av[a]);
      if (!nt_is_const_ref_kind(ak)) continue;
      const char *mn = nt_str(nt, av[a], "name");
      if (mn && is_forwardable_mod_name(mn)) return 1;
    }
  }
  return 0;
}

/* Resolve superclass reference `ref` written at `ctx_node` to its exact
   qualified class path in `out` (following single-write constant aliases).
   Returns 1 when a matching ClassNode exists in `nt`, 0 otherwise. */
static int fw_resolve_super_qual(const NodeTable *nt, const int *par, int par_n,
                                 int ctx_node, int ref, char *out, size_t cap) {
  for (int ah = 0; ah < 8 && ref >= 0; ah++) {
    char raw[256];
    if (!fw_const_accessor(nt, ref, raw, sizeof raw)) return 0;
    char scope[256] = "";
    int anchored = (raw[0] == ':' && raw[1] == ':');
    const char *tail = anchored ? raw + 2 : raw;
    if (!anchored && !fw_enclosing_prefix(nt, par, par_n, ctx_node, scope, sizeof scope)) return 0;
    size_t sl = strlen(scope);
    int matched_alias_w = -1, matched_alias_v = -1, matched_cls = 0;
    for (;;) {
      char cand[512];
      if (sl > 0) snprintf(cand, sizeof cand, "%.*s::%s", (int)sl, scope, tail);
      else snprintf(cand, sizeof cand, "%s", tail);
      int has_cls = 0;
      NT_FOREACH_KIND(nt, NK_ClassNode, cid) {
        char qn[256];
        fw_decl_qual_path(nt, par, par_n, cid, qn, sizeof qn);
        if (sp_streq(qn, cand)) { has_cls = 1; break; }
      }
      if (has_cls) {
        if (strlen(cand) >= cap) return 0;
        snprintf(out, cap, "%s", cand);
        matched_cls = 1;
        break;
      }
      int nw = 0, aw = -1, av = -1;
      NT_FOREACH_KIND(nt, NK_ConstantWriteNode, w) {
        char qn[256];
        fw_decl_qual_path(nt, par, par_n, w, qn, sizeof qn);
        if (!sp_streq(qn, cand)) continue;
        nw++; aw = w; av = nt_ref(nt, w, "value");
      }
      NT_FOREACH_KIND(nt, NK_ConstantPathWriteNode, w) {
        char qn[256];
        fw_decl_qual_path(nt, par, par_n, w, qn, sizeof qn);
        if (!sp_streq(qn, cand)) continue;
        nw++; aw = w; av = nt_ref(nt, w, "value");
      }
      if (nw > 0) {
        if (nw != 1 || av < 0 || !nt_is_const_ref_kind(nt_kind(nt, av))) return 0;
        matched_alias_w = aw;
        matched_alias_v = av;
        break;
      }
      if (sl == 0) return 0;
      const char *sep = NULL;
      for (size_t i = sl; i >= 2; i--)
        if (scope[i - 2] == ':' && scope[i - 1] == ':') { sep = scope + i - 2; break; }
      sl = sep ? (size_t)(sep - scope) : 0;
    }
    if (matched_cls) return 1;
    ctx_node = matched_alias_w;
    ref = matched_alias_v;
  }
  return 0;
}

static int fw_class_uses_forwardable(const NodeTable *nt, const int *par, int par_n, int body_id) {
  int ext = fw_body_extends_forwardable(nt, body_id);
  int cls = (body_id >= 0 && body_id < par_n) ? par[body_id] : -1;
  /* Check other openings of the same class/module in load order; a singleton
     override in an earlier/other opening suppresses Forwardable lowering even
     when this opening calls `extend Forwardable`. */
  if (cls >= 0 && (nt_kind(nt, cls) == NK_ClassNode || nt_kind(nt, cls) == NK_ModuleNode)) {
    char cqn[256];
    fw_decl_qual_path(nt, par, par_n, cls, cqn, sizeof cqn);
    if (cqn[0]) {
      NodeKind ck = nt_kind(nt, cls);
      int sup_cls = (ck == NK_ClassNode && nt_ref(nt, cls, "superclass") >= 0) ? cls : -1;
      NT_FOREACH_KIND(nt, ck, oid) {
        char oqn[256];
        fw_decl_qual_path(nt, par, par_n, oid, oqn, sizeof oqn);
        if (!sp_streq(oqn, cqn)) continue;
        int ob = nt_ref(nt, oid, "body");
        if (ob >= 0 && ob != body_id && nt_kind(nt, ob) == NK_StatementsNode) {
          if (fw_body_has_user_delegator_def(nt, ob, 0)) return 0;
          if (oid < cls && fw_body_extends_forwardable(nt, ob)) ext = 1;
        }
        if (ck == NK_ClassNode && sup_cls < 0 && nt_ref(nt, oid, "superclass") >= 0) sup_cls = oid;
      }
      if (ext) return 1;
      if (ck == NK_ClassNode && sup_cls >= 0) cls = sup_cls;
    } else {
      /* Without an owner identity we cannot rule out a singleton override. */
      return 0;
    }
  } else if (ext) return 1;
  for (int hop = 0; hop < 16 && cls >= 0 && nt_kind(nt, cls) == NK_ClassNode; hop++) {
    int sup = nt_ref(nt, cls, "superclass");
    if (sup < 0 || !nt_is_const_ref_kind(nt_kind(nt, sup))) break;
    char sqn[256];
    if (!fw_resolve_super_qual(nt, par, par_n, cls, sup, sqn, sizeof sqn)) break;
    int next_cls = -1, sup_ext = 0;
    NT_FOREACH_KIND(nt, NK_ClassNode, cid) {
      char oqn[256];
      fw_decl_qual_path(nt, par, par_n, cid, oqn, sizeof oqn);
      if (!sp_streq(oqn, sqn)) continue;
      int cb = nt_ref(nt, cid, "body");
      if (cb >= 0 && nt_kind(nt, cb) == NK_StatementsNode) {
        if (fw_body_has_user_delegator_def(nt, cb, 0)) return 0;
        if (fw_body_extends_forwardable(nt, cb)) sup_ext = 1;
      }
      if (next_cls < 0 && nt_ref(nt, cid, "superclass") >= 0) next_cls = cid;
    }
    if (sup_ext) return 1;
    cls = next_cls;
  }
  return 0;
}

/* Does the program define a hook a def runs (method_added, singleton_method_added)? */
static int fw_program_defines_def_hook(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    const char *dn = nt_str(nt, d, "name");
    if (dn && (sp_streq(dn, "method_added") || sp_streq(dn, "singleton_method_added"))) return 1;
  }
  return 0;
}

static int fw_program_defines_delegator(const NodeTable *nt) {
  NT_FOREACH_KIND(nt, NK_DefNode, d) {
    if (an_forwardable_delegator_kind(nt_str(nt, d, "name"), NULL, NULL)) return 1;
  }
  return 0;
}

static int fw_lower_stmts(Compiler *c, LowerCtx *lc, int id, int dry_run) {
  NodeTable *nt = (NodeTable *)c->nt;
  if (!fw_stmts_has_candidate(nt, id)) return 0;
  if (fw_body_has_user_delegator_def(nt, id, 0)) return 0;
  const int *par = lower_parents(c, lc);
  int par_n = lc->parent_n;
  if (fw_program_defines_delegator(nt) && !fw_class_uses_forwardable(nt, par, par_n, id)) return 0;
  int bn = 0;
  const int *bb = nt_arr(nt, id, "body", &bn);
  int *orig = sp_xmalloc(sizeof(int) * (size_t)(bn + 1));
  memcpy(orig, bb, sizeof(int) * (size_t)bn);
  int *out = NULL, nout = 0, capout = 0;
  int *replaced = NULL, nrep = 0, crep = 0;
  int any = 0;
  for (int i = 0; i < bn; i++) {
    int st = orig[i];
    int hit = dry_run
      ? (fw_try_delegator(c, nt, par, par_n, id, st, NULL, NULL, NULL, NULL, NULL, -1) ||
         fw_try_delegator_loop(c, nt, par, par_n, id, st, NULL, NULL, NULL, -1))
      : 0;
    if (dry_run) {
      if (hit) { free(orig); return 1; }
      continue;
    }
    int from = nout;
    if (fw_try_delegator(c, nt, par, par_n, id, st, NULL, NULL, &out, &nout, &capout, -1) ||
        fw_try_delegator_loop(c, nt, par, par_n, id, st, &out, &nout, &capout, -1)) {
      if (!any) {
        /* prepend earlier untouched statements before newly emitted defs */
        int added = nout - from;
        int need = i + added;
        if (need > 0) {
          SP_VEC_ENSURE(out, capout, need, 16);
          if (added > 0) memmove(out + i, out + from, sizeof(int) * (size_t)added);
          if (i > 0) memcpy(out, orig, sizeof(int) * (size_t)i);
        }
        nout = need;
        any = 1;
      }
      SP_VEC_ENSURE(replaced, crep, nrep + 1, 8);
      replaced[nrep++] = st;
    } else if (any) {
      SP_VEC_ENSURE(out, capout, nout + 1, 16);
      out[nout++] = st;
    }
  }
  free(orig);
  if (any) {
    nt_node_set_arr(nt, id, "body", out, nout);
    for (int i = 0; i < nrep; i++) nt_subtree_blank(nt, replaced[i]);
  }
  free(out);
  free(replaced);
  return any;
}

int desugar_forwardable_delegators_at(Compiler *c, LowerCtx *lc, int id) {
  return fw_lower_stmts(c, lc, id, 0);
}

int desugar_forwardable_delegators_left(Compiler *c, LowerCtx *lc, int id) {
  return fw_lower_stmts(c, lc, id, 1);
}

/* ---- alias_method with a name only the run tells ----

   Such a call is in no class table, so no alias is made. Where the class itself defines a method of the new name,
   that method would go on answering it: the call sets a flag for the name instead, and the method raises
   NotImplementedError at its entry while the flag stands. A later definition of the name clears the flag. */

typedef struct { char *body_key, *a; int flag; } AsName;   /* a method of a class with a run-time alias_method */
typedef struct { const char *a, *b; } AsPair;              /* a literal alias such a class makes */
typedef struct {
  Compiler *c;
  NodeTable *nt;
  /* The keys below are as_key's: a side and a class, and after \x1f a method's name */
  ANameHash captured;          /* names another name or an object reaches as they stand */
  ANameHash ids;               /* each method a class defines, in order: its index is its flag */
  ANameHash runs;              /* the (class, side) with a run-time alias_method */
  ANameHash seen;              /* ...and those whose first one the rewrite has passed */
  AsName *names;
  AsPair *pairs;
  int nnames, npairs, cnames, cpairs;
  ANameIndex by_body, by_alias;   /* names by (class, side); pairs by (class, side, either name) */
  char **keys;                 /* the keys held by the tables */
  int nkeys, ckeys;
  ANameHash opened;            /* each class and module key met */
  ANameHash cond_names;        /* names some class defines under a condition or in a block, by name alone */
  ANameHash no_attr;           /* names whose instance attributes stay as written: a module's, and those of a class
                                  that may be an exception */
  ANameHash copied;            /* methods left as they stand: copied by module_function, or also defined under a
                                  condition or in a block, where the order of the definitions is not known */
  char **node_key;             /* a class or module node's key */
  int nnode_key;
  int gather;                  /* 0: note the keys and the runs; 1: their classes' names and pairs */
  int ntmp;
  int lit_new;                 /* a run-time alias_method gives a literal new name (as_unknown_alias_def) */
} AliasStale;

static char *as_key(const char *key, int side, const char *name) {
  Buf b = {0};
  buf_printf(&b, "%d%s", side, key);
  if (name) buf_printf(&b, "\x1f%s", name);
  return b.p;
}

static char *as_keep(AliasStale *s, char *k) {
  if (s->nkeys == s->ckeys) s->keys = sp_xrealloc(s->keys, sizeof *s->keys * (size_t)(s->ckeys = s->ckeys ? s->ckeys * 2 : 16));
  return s->keys[s->nkeys++] = k;
}

static int as_find(const ANameHash *h, const char *key, int side, const char *name) {
  char *k = as_key(key, side, name);
  int i = anh_find(h, k);
  free(k);
  return i;
}

static int as_runs(const AliasStale *s, const char *key, int side) { return as_find(&s->runs, key, side, NULL) >= 0; }

static void as_add_name(AliasStale *s, const char *key, int side, const char *a) {
  if (!a || anh_has(&s->captured, a)) return;
  char *k = as_key(key, side, a);
  if (anh_has(&s->ids, k) || anh_has(&s->copied, k)) { free(k); return; }
  anh_add(&s->ids, as_keep(s, k));
  if (!as_runs(s, key, side)) return;
  if (s->nnames == s->cnames) s->names = sp_xrealloc(s->names, sizeof *s->names * (size_t)(s->cnames = s->cnames ? s->cnames * 2 : 8));
  s->names[s->nnames] = (AsName){ as_keep(s, as_key(key, side, NULL)), strdup(a), s->ids.n - 1 };
  ani_add(&s->by_body, s->names[s->nnames].body_key, s->nnames);
  s->nnames++;
}

static void as_add_pair(AliasStale *s, const char *key, int side, const char *a, const char *b) {
  if (!a || !b || !as_runs(s, key, side)) return;
  if (s->npairs == s->cpairs) s->pairs = sp_xrealloc(s->pairs, sizeof *s->pairs * (size_t)(s->cpairs = s->cpairs ? s->cpairs * 2 : 8));
  s->pairs[s->npairs] = (AsPair){ a, b };
  ani_add(&s->by_alias, as_keep(s, as_key(key, side, a)), s->npairs);
  if (!sp_streq(a, b)) ani_add(&s->by_alias, as_keep(s, as_key(key, side, b)), s->npairs);
  s->npairs++;
}


/* the statement st, or the one argument a visibility word wraps */
static int as_unwrapped(const NodeTable *nt, int st) {
  if (nt_kind(nt, st) != NK_CallNode || nt_ref(nt, st, "receiver") >= 0) return st;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  const char *w = nt_str(nt, st, "name");
  if (an == 1 && (sp_streq(w, "public") || sp_streq(w, "private") || sp_streq(w, "protected") ||
                  sp_streq(w, "private_class_method") || sp_streq(w, "public_class_method"))) return av[0];
  return st;
}

static int as_is_call(const NodeTable *nt, int node, const char *name) {
  return nt_kind(nt, node) == NK_CallNode && nt_ref(nt, node, "receiver") < 0 && sp_streq(nt_str(nt, node, "name"), name);
}

/* a literal name, or a splat of an Array of them */
static int as_spelled(const NodeTable *nt, int node) {
  if (nt_kind(nt, node) != NK_SplatNode) return an_literal_name(nt, node) != NULL;
  int list = nt_ref(nt, node, "expression"), n = 0;
  if (list < 0 || nt_kind(nt, list) != NK_ArrayNode) return 0;
  const int *el = nt_arr(nt, list, "elements", &n);
  for (int i = 0; i < n; i++)
    if (!an_literal_name(nt, el[i])) return 0;
  return 1;
}

/* the two names a spelled alias_method gives, its splats flattened; 0 for any other count */
static int as_pair_names(const NodeTable *nt, int call, const char *name[2]) {
  int an = 0, k = 0;
  const int *av = nt_call_args(nt, call, &an);
  for (int i = 0; i < an; i++) {
    if (!as_spelled(nt, av[i])) return 0;
    int n = 1;
    const int *el = &av[i];
    if (nt_kind(nt, av[i]) == NK_SplatNode) el = nt_arr(nt, nt_ref(nt, av[i], "expression"), "elements", &n);
    for (int j = 0; j < n; j++, k++)
      if (k < 2) name[k] = an_literal_name(nt, el[j]);
  }
  return k == 2;
}

/* an alias_method whose names the class table cannot read */
static int as_runtime_alias(const NodeTable *nt, int st) {
  int call = as_unwrapped(nt, st), an = 0;
  if (!as_is_call(nt, call, "alias_method") || nt_ref(nt, call, "block") >= 0) return -1;
  const int *av = nt_call_args(nt, call, &an);
  if (!nt_argv_has_splat(nt, av, an) && an != 2) return -1;
  for (int i = 0; i < an; i++)
    if (!as_spelled(nt, av[i])) return call;
  return -1;
}

/* ...of a literal new name and an old one only the run tells (`alias_method :head, name`): that literal, else NULL */
static const char *as_unknown_old(const NodeTable *nt, int call) {
  int an = 0;
  const int *av = nt_call_args(nt, call, &an);
  return an == 2 && an_literal_name(nt, av[0]) && !as_spelled(nt, av[1]) ? an_literal_name(nt, av[0]) : NULL;
}

/* 1 for attr_reader, 2 for attr_writer, 3 for attr_accessor, else 0 */
static int as_attr(const NodeTable *nt, int st) {
  if (as_is_call(nt, st, "attr_reader") || as_is_call(nt, st, "attr")) return 1;
  if (as_is_call(nt, st, "attr_writer")) return 2;
  return as_is_call(nt, st, "attr_accessor") ? 3 : 0;
}

/* the body a `define_method(:name) { }` statement gives its method, else -1 */
static int as_define_method(const NodeTable *nt, int st, const char **name) {
  int an = 0, blk;
  if (!as_is_call(nt, st, "define_method") || (blk = nt_ref(nt, st, "block")) < 0 ||
      nt_kind(nt, blk) != NK_BlockNode) return -1;
  const int *av = nt_call_args(nt, st, &an);
  *name = an == 1 ? an_literal_name(nt, av[0]) : NULL;
  return *name ? blk : -1;
}

/* the bodies around a statement, innermost first */
typedef struct AsCref { const char *key; const struct AsCref *up; } AsCref;

/* the class a header's path names, read in cref; false for one the text does not say */
static int as_path_key(AliasStale *s, const AsCref *cref, int path, Buf *out) {
  const NodeTable *nt = s->nt;
  const char *name = nt_key_name(nt, path);
  if (!name) return 0;
  if (nt_kind(nt, path) == NK_ConstantPathNode) {
    int parent = nt_ref(nt, path, "parent");
    if (parent >= 0 && nt_kind(nt, parent) == NK_SelfNode) buf_printf(out, "%s::", cref ? cref->key : "Object");
    else if (parent >= 0 && nt_kind(nt, parent) == NK_ConstantPathNode) {
      if (!as_path_key(s, cref, parent, out)) return 0;
      buf_puts(out, "::");
    }
    else if (parent >= 0) {   /* (`A::B`: the A the bodies around it hold, else the top level's) */
      const char *head = nt_kind(nt, parent) == NK_ConstantReadNode ? nt_str(nt, parent, "name") : NULL;
      if (!head) return 0;
      const char *found = NULL;
      for (const AsCref *r = cref; r && !found; r = r->up) {
        Buf in = {0};
        buf_printf(&in, "%s::%s", r->key, head);
        int i = anh_find(&s->opened, in.p);
        if (i >= 0) found = s->opened.key[i];
        free(in.p);
      }
      buf_printf(out, "%s::", found ? found : head);
    }
  }
  buf_puts(out, name);
  return 1;
}

/* the key of the class or module node opens, noted for the later passes */
static const char *as_class_key(AliasStale *s, const AsCref *cref, int node) {
  if (node >= s->nnode_key) return NULL;
  if (s->gather || s->node_key[node]) return s->node_key[node];
  int path = class_def_path(s->nt, node);
  if (path < 0) return NULL;
  Buf k = {0};
  if (cref && nt_kind(s->nt, path) != NK_ConstantPathNode) buf_printf(&k, "%s::", cref->key);
  if (!as_path_key(s, cref, path, &k)) { free(k.p); return NULL; }
  if (strncmp(k.p, "Object::", 8) == 0) memmove(k.p, k.p + 8, strlen(k.p + 8) + 1);
  s->node_key[node] = as_keep(s, k.p);
  if (!anh_has(&s->opened, k.p)) anh_add(&s->opened, k.p);
  return k.p;
}

/* `module_function`, bare or naming methods: the module answers each with the body it had then, so no guard */
static void as_note_copied(AliasStale *s, const char *key, int st, int *after) {
  const NodeTable *nt = s->nt;
  int an = 0;
  const int *av = nt_call_args(nt, st, &an);
  if (as_is_call(nt, st, "module_function")) {
    if (!an) *after = 1;
    for (int i = 0; i < an; i++)
      if (an_literal_name(nt, av[i])) anh_add(&s->copied, as_keep(s, as_key(key, 0, an_literal_name(nt, av[i]))));
  }
  else if (!an && (as_is_call(nt, st, "public") || as_is_call(nt, st, "private") || as_is_call(nt, st, "protected"))) *after = 0;
  else if (*after) {
    const char *nm = NULL;
    st = as_unwrapped(nt, st);
    if (nt_kind(nt, st) == NK_DefNode && nt_ref(nt, st, "receiver") < 0) nm = nt_str(nt, st, "name");
    else as_define_method(nt, st, &nm);
    if (nm) anh_add(&s->copied, as_keep(s, as_key(key, 0, nm)));
  }
}

static void as_leave(AliasStale *s, const char *key, int side, const char *name) {
  if (!name) return;
  if (!anh_has(&s->cond_names, name)) anh_add(&s->cond_names, as_keep(s, strdup(name)));
  if (key) anh_add(&s->copied, as_keep(s, as_key(key, side, name)));
}

/* the definitions node holds other than as a statement of a class body */
static void as_note_conditional(AliasStale *s, const AsCref *cref, const char *key, int side, int node) {
  const NodeTable *nt = s->nt;
  if (node < 0) return;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_ClassNode || k == NK_ModuleNode) {
    const char *in = as_class_key(s, cref, node);
    if (!in) return;
    AsCref r = { in, cref };
    as_note_conditional(s, &r, in, 0, class_def_body(nt, node));
    return;
  }
  if (k == NK_DefNode) {
    int recv = nt_ref(nt, node, "receiver");
    const char *base = nt_str(nt, node, "cond_base");
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)
      as_leave(s, key, recv < 0 ? side : 1, base ? base : nt_str(nt, node, "name"));
    return;
  }
  if (k == NK_SingletonClassNode) side = 1;
  if (k == NK_CallNode && nt_ref(nt, node, "receiver") < 0) {
    int attr = as_attr(nt, node), an = 0;
    const int *av = nt_call_args(nt, node, &an);
    if (sp_streq(nt_str(nt, node, "name"), "define_method") && an > 0) as_leave(s, key, side, an_literal_name(nt, av[0]));
    for (int i = 0; attr && i < an; i++) {
      const char *base = an_literal_name(nt, av[i]);
      if (base && (attr & 1)) as_leave(s, key, side, base);
      if (base && (attr & 2)) {
        char *w = setter_name_of(base);
        as_leave(s, key, side, w);
        free(w);
      }
    }
  }
  int ch;
  for (NtChildIter ci = nt_children(nt, node); nt_child_next(nt, &ci, &ch); ) as_note_conditional(s, cref, key, side, ch);
}

/* note the class body `body` of key, on its instance side or its singleton's, and the classes it opens */
static void as_collect(AliasStale *s, const AsCref *cref, const char *key, int side, int body) {
  const NodeTable *nt = s->nt;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return;
  int n = 0, copies = 0;
  const int *st = nt_arr(nt, body, "body", &n);
  for (int i = 0; i < n; i++) {
    int d = as_unwrapped(nt, st[i]);
    NodeKind k = nt_kind(nt, st[i]);
    if (!s->gather && key && side == 0) as_note_copied(s, key, st[i], &copies);
    if (k == NK_ClassNode || k == NK_ModuleNode) {
      const char *in = as_class_key(s, cref, st[i]);
      if (!in) continue;
      AsCref r = { in, cref };
      as_collect(s, &r, in, 0, class_def_body(nt, st[i]));
    }
    else if (k == NK_SingletonClassNode) {
      int x = nt_ref(nt, st[i], "expression");
      if (!key || side || x < 0 || nt_kind(nt, x) != NK_SelfNode) continue;
      Buf meta = {0};   /* (a class written in `class << self` is the singleton's, not key's) */
      buf_printf(&meta, "%s::<self>", key);
      AsCref r = { meta.p, cref };
      as_collect(s, &r, key, 1, nt_ref(nt, st[i], "body"));
      free(meta.p);
    }
    else if (!s->gather && (!key || !(as_attr(nt, d) || (nt_kind(nt, d) == NK_DefNode && !nt_pass_flag(nt, d, NT_PF_COND_ARM)) ||
                                      as_define_method(nt, d, &(const char *){ NULL }) >= 0 || as_runtime_alias(nt, st[i]) >= 0))) {
      as_note_conditional(s, cref, key, side, st[i]);
    }
    else if (!key) continue;
    else if (!s->gather) {
      int ra = as_runtime_alias(nt, st[i]);
      if (ra >= 0 && !as_runs(s, key, side)) anh_add(&s->runs, as_keep(s, as_key(key, side, NULL)));
      if (ra >= 0 && ra == st[i] && as_unknown_old(nt, ra)) s->lit_new = 1;
    }
    else if (nt_kind(nt, d) == NK_DefNode) {
      int recv = nt_ref(nt, d, "receiver");
      if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)
        as_add_name(s, key, recv < 0 ? side : 1, nt_str(nt, d, "name"));
    }
    else if (as_runtime_alias(nt, st[i]) >= 0) continue;
    else if (k == NK_AliasMethodNode) {
      int nn = nt_ref(nt, st[i], "new_name"), on = nt_ref(nt, st[i], "old_name");
      as_add_pair(s, key, side, an_literal_name(nt, nn), an_literal_name(nt, on));
    }
    else if (as_is_call(nt, d, "alias_method")) {
      const char *name[2];
      if (as_pair_names(nt, d, name)) as_add_pair(s, key, side, name[0], name[1]);
    }
    else {
      const char *nm = NULL;
      int attr = as_attr(nt, d), an = 0;
      const int *av = attr ? nt_call_args(nt, d, &an) : NULL;
      for (int j = 0; j < an; j++) {
        const char *base = an_literal_name(nt, av[j]);
        if (!base) continue;
        if (attr & 1) as_add_name(s, key, side, base);
        if (attr & 2) {
          char *w = setter_name_of(base);
          as_add_name(s, key, side, w);
          free(w);
        }
      }
      if (as_define_method(nt, d, &nm) >= 0) as_add_name(s, key, side, nm);
    }
  }
}

static int as_gvar(AliasStale *s, const char *type, const char *prefix, int n, int value, int at) {
  char nm[40];
  snprintf(nm, sizeof nm, "$%s%d", prefix, n);
  int id = fw_new_at(s->nt, type, at);
  nt_node_set_str(s->nt, id, "name", nm);
  if (value >= 0) nt_node_set_ref(s->nt, id, "value", value);
  return id;
}

static int as_flag_write(AliasStale *s, int flag, int on, int at) {
  return as_gvar(s, "GlobalVariableWriteNode", "__al_stale", flag, fw_new_at(s->nt, on ? "TrueNode" : "FalseNode", at), at);
}

static int as_if(AliasStale *s, int pred, int stmt, int at) {
  int id = fw_new_at(s->nt, "IfNode", at);
  nt_node_set_ref(s->nt, id, "predicate", pred);
  nt_node_set_ref(s->nt, id, "statements", fw_new_stmts(s->nt, stmt, at));
  return id;
}

/* put the raise the name's flag asks for at the head of node's body */
static void as_guard(AliasStale *s, int node, const char *key, int side, const char *name) {
  NodeTable *nt = s->nt;
  int flag = as_find(&s->ids, key, side, name);
  if (flag < 0) return;
  Buf msg = {0};
  buf_printf(&msg, "%s%s%s: alias_method with a name known only at run time redefined this method "
                   "(use a literal Symbol or String)", key, side ? "." : "#", name);
  int kernel = fw_new_at(nt, "ConstantReadNode", node);
  nt_node_set_str(nt, kernel, "name", "Kernel");
  int av[2] = { fw_new_at(nt, "ConstantReadNode", node), nt_new_str_like(nt, node, msg.p) };
  nt_node_set_str(nt, av[0], "name", "NotImplementedError");
  int call = fw_new_call(nt, kernel, "raise", -1, 0, node), args = fw_new_at(nt, "ArgumentsNode", node);
  nt_node_set_arr(nt, args, "arguments", av, 2);
  nt_node_set_ref(nt, call, "arguments", args);
  int guard = as_if(s, as_gvar(s, "GlobalVariableReadNode", "__al_stale", flag, -1, node), call, node);
  free(msg.p);
  int body = nt_ref(nt, node, "body"), n = 0;
  if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
    const int *old = nt_arr(nt, body, "body", &n);
    int *nb = sp_xmalloc(sizeof(int) * (size_t)(n + 1));
    nb[0] = guard;
    if (n) memcpy(nb + 1, old, sizeof(int) * (size_t)n);
    nt_node_set_arr(nt, body, "body", nb, n + 1);
    free(nb);
  }
  else {
    int nb[2] = { guard, body };
    int stmts = fw_new_at(nt, "StatementsNode", node);
    nt_node_set_arr(nt, stmts, "body", nb, body >= 0 ? 2 : 1);
    nt_node_set_ref(nt, node, "body", stmts);
  }
}

typedef struct { int *v; int n, cap; } AsList;
static void as_push(AsList *l, int id) {
  if (l->n == l->cap) l->v = sp_xrealloc(l->v, sizeof(int) * (size_t)(l->cap = l->cap ? l->cap * 2 : 16));
  l->v[l->n++] = id;
}

/* a definition of name has run: its flag clears, once an alias_method may have set it */
static void as_clear(AliasStale *s, AsList *out, const char *key, int side, const char *name, int at) {
  if (as_find(&s->seen, key, side, NULL) < 0) return;
  int flag = as_find(&s->ids, key, side, name);
  if (flag >= 0) as_push(out, as_flag_write(s, flag, 0, at));
}

/* is `old` the method `name` already: the same name, or a literal alias of it either way */
static int as_to_s_is_not(AliasStale *s, int gv, const char *name, int at) {
  NodeTable *nt = s->nt;
  int rd = as_gvar(s, "GlobalVariableReadNode", "__al_old", gv, -1, at);
  return fw_new_call(nt, fw_new_call(nt, rd, "to_s", -1, 0, at), "!=", nt_new_str_like(nt, at, name), 0, at);
}

static int as_and(AliasStale *s, int left, int right, int at) {
  int id = fw_new_at(s->nt, "AndNode", at);
  nt_node_set_ref(s->nt, id, "left", left);
  nt_node_set_ref(s->nt, id, "right", right);
  return id;
}

/* the statements an alias_method with a run-time name becomes: its names evaluated, then a flag per method */
static void as_alias(AliasStale *s, AsList *out, const char *key, int side, int call) {
  NodeTable *nt = s->nt;
  int an = 0;
  const int *av0 = nt_call_args(nt, call, &an);
  int splat = nt_argv_has_splat(nt, av0, an);
  int t = ++s->ntmp, val[2] = { av0[0], an > 1 ? av0[1] : av0[0] };
  if (splat) {   /* (one Array of the whole argument list, its splats evaluated once) */
    int *args = sp_xmalloc(sizeof(int) * (size_t)an);
    memcpy(args, av0, sizeof(int) * (size_t)an);
    int arr = fw_new_at(nt, "ArrayNode", call);
    nt_node_set_arr(nt, arr, "elements", args, an);
    free(args);
    as_push(out, as_gvar(s, "GlobalVariableWriteNode", "__al_args", t, arr, call));
    for (int i = 0; i < 2; i++) {
      int ix = fw_new_at(nt, "IntegerNode", call);
      nt_node_set_int(nt, ix, "value", i);
      val[i] = fw_new_call(nt, as_gvar(s, "GlobalVariableReadNode", "__al_args", t, -1, call), "[]", ix, 0, call);
    }
  }
  as_push(out, as_gvar(s, "GlobalVariableWriteNode", "__al_new", t, val[0], call));
  as_push(out, as_gvar(s, "GlobalVariableWriteNode", "__al_old", t, val[1], call));
  char *of = as_key(key, side, NULL);
  for (int i = ani_first(&s->by_body, of); i < s->by_body.n && sp_streq(s->by_body.e[i].name, of); i++) {
    const AsName *m = &s->names[s->by_body.e[i].v];
    int rd = as_gvar(s, "GlobalVariableReadNode", "__al_new", t, -1, call);
    int pred = fw_new_call(nt, fw_new_call(nt, rd, "to_s", -1, 0, call), "==", nt_new_str_like(nt, call, m->a), 0, call);
    pred = as_and(s, pred, as_to_s_is_not(s, t, m->a, call), call);
    char *named = as_key(key, side, m->a);
    for (int p = ani_first(&s->by_alias, named); p < s->by_alias.n && sp_streq(s->by_alias.e[p].name, named); p++) {
      const AsPair *q = &s->pairs[s->by_alias.e[p].v];
      pred = as_and(s, pred, as_to_s_is_not(s, t, sp_streq(q->a, m->a) ? q->b : q->a, call), call);
    }
    free(named);
    as_push(out, as_if(s, pred, as_flag_write(s, m->flag, 1, call), call));
  }
  free(of);
}

/* The method an alias_method of a literal new name and an old one only the run tells makes, `call` (as_unknown_old):
   defined where the call runs, its body unknown, so it raises NotImplementedError when called. -1 where the text
   does not parse */
static int as_unknown_alias_def(AliasStale *s, int call, const char *key, int side, const char *nw) {
  NodeTable *nt = s->nt;
  SnipFrame sf; memset(&sf, 0, sizeof sf); sf.line = 1;
  NodeTable *tmp = sp_parse_snippet_in("def m(*, **, &)\n  Kernel.raise(NotImplementedError, \"\")\nend\n", &sf);
  if (!tmp) return -1;
  int st = nt_ref(tmp, tmp->root_id, "statements"), tn = 0;
  const int *ts = st >= 0 ? nt_arr(tmp, st, "body", &tn) : NULL;
  int from = nt->count, d = tn == 1 ? comp_import_subtree(s->c, tmp, ts[0]) : -1;
  nt_free(tmp);
  if (d < 0) return -1;
  for (int id = from; id < nt->count; id++) nt_copy_loc(nt, id, call);   /* (its raise is the call's line) */
  nt_node_set_str(nt, d, "name", nw);
  Buf msg = {0};
  buf_printf(&msg, "%s%s%s: alias_method of a method whose name is known only at run time "
                   "(use a literal Symbol or String)", key, side ? "." : "#", nw);
  int body = nt_ref(nt, d, "body"), bn = 0;
  const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  int an = 0;
  const int *av = bn == 1 ? nt_call_args(nt, bb[0], &an) : NULL;
  if (an == 2 && nt_kind(nt, av[1]) == NK_StringNode) nt_node_set_str(nt, av[1], "content", msg.p);
  free(msg.p);
  return d;
}

/* The same for an alias_method no class body holds: one with a receiver (`base.alias_method :head, name` in a
   hook) or one in a class_eval block. Its class is the run's, so the method it makes is a define_method on the
   call's receiver, after the call. Answers whether a body changed. */
static int as_unknown_alias_elsewhere(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  static const char *const evals[] = { "class_eval", "module_eval", "class_exec", "module_exec", NULL };
  int any = 0;
  for (int cl = an_calls_named_first(c, "alias_method"); cl >= 0 && !any; cl = an_calls_named_next(cl))
    any = nt_ref(nt, cl, "block") < 0 && as_unknown_old(nt, cl) != NULL;
  if (!any) return 0;
  char *in_eval = sp_xcalloc((size_t)nt->count, 1);
  for (int e = 0; evals[e]; e++)
    for (int cl = an_calls_named_first(c, evals[e]); cl >= 0; cl = an_calls_named_next(cl)) {
      int blk = nt_ref(nt, cl, "block"), body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
      if (body >= 0 && body < nt->count) in_eval[body] = 1;
    }
  AsList bodies = {0};
  NT_FOREACH_KIND(nt, NK_StatementsNode, b) as_push(&bodies, b);
  int changed = 0;
  for (int bi = 0; bi < bodies.n; bi++) {
    int b = bodies.v[bi], n = 0, mark = nt->count;
    const int *st0 = nt_arr(nt, b, "body", &n);
    AsList out = {0};
    int mine = 0;
    for (int i = 0; i < n; i++) {
      int call = st0[i];
      const char *nw = nt_kind(nt, call) == NK_CallNode && sp_streq(nt_str(nt, call, "name"), "alias_method") &&
                       nt_ref(nt, call, "block") < 0 ? as_unknown_old(nt, call) : NULL;
      int recv = nw ? nt_ref(nt, call, "receiver") : -1;
      as_push(&out, call);
      if (!nw || (recv < 0 && !(b < mark && in_eval[b]))) continue;
      SnipFrame sf; memset(&sf, 0, sizeof sf); sf.line = 1;
      NodeTable *tmp = sp_parse_snippet_in("define_method(:m) { |*, **, &| Kernel.raise(NotImplementedError, \"\") }\n", &sf);
      if (!tmp) continue;
      int ss = nt_ref(tmp, tmp->root_id, "statements"), tn = 0;
      const int *ts = ss >= 0 ? nt_arr(tmp, ss, "body", &tn) : NULL;
      int from = nt->count, d = tn == 1 ? comp_import_subtree(c, tmp, ts[0]) : -1;
      nt_free(tmp);
      if (d < 0) continue;
      Buf msg = {0};
      buf_printf(&msg, "%s: alias_method of a method whose name is known only at run time "
                       "(use a literal Symbol or String)", nw);
      for (int id = from; id < nt->count; id++) {
        nt_copy_loc(nt, id, call);   /* (its raise is the call's line) */
        if (nt_kind(nt, id) == NK_SymbolNode) nt_node_set_str(nt, id, "value", nw);
        if (nt_kind(nt, id) == NK_StringNode) nt_node_set_str(nt, id, "content", msg.p);
      }
      free(msg.p);
      if (recv >= 0) nt_node_set_ref(nt, d, "receiver", nt_clone_subtree(nt, recv));
      as_push(&out, d);
      mine = 1;
    }
    if (mine) {
      nt_node_set_arr(nt, b, "body", out.v, out.n);
      comp_stamp_nodes_from(c, mark, b);
      changed = 1;
    }
    free(out.v);
  }
  free(bodies.v);
  free(in_eval);
  return changed;
}

/* rewrite the class body `body` of key and the classes it opens, in the order they run: a definition takes back
   only a name an alias_method before it may have set. Answers whether a body changed. */
static int as_rewrite(AliasStale *s, const AsCref *cref, const char *key, int side, int body) {
  NodeTable *nt = s->nt;
  if (body < 0 || nt_kind(nt, body) != NK_StatementsNode) return 0;
  int n = 0;
  const int *st0 = nt_arr(nt, body, "body", &n);
  if (n < 1) return 0;
  /* (a `def self.x` stands in the instance side's body) */
  int mine = key && (as_runs(s, key, side) || (side == 0 && as_runs(s, key, 1)));
  char *body_key = key ? as_key(key, side, NULL) : NULL;
  int changed = 0, mark = nt->count;
  int *st = sp_xmalloc(sizeof(int) * (size_t)n);
  memcpy(st, st0, sizeof(int) * (size_t)n);
  AsList out = {0};
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, st[i]);
    int x = k == NK_SingletonClassNode ? nt_ref(nt, st[i], "expression") : -1;
    if (k == NK_ClassNode || k == NK_ModuleNode || (key && !side && x >= 0 && nt_kind(nt, x) == NK_SelfNode)) {
      as_push(&out, st[i]);
      Buf meta = {0};
      if (x >= 0) buf_printf(&meta, "%s::<self>", key);
      const char *in = x >= 0 ? meta.p : as_class_key(s, cref, st[i]);
      if (!in) continue;
      AsCref r = { in, cref };
      comp_stamp_nodes_from(s->c, mark, body);
      changed |= x >= 0 ? as_rewrite(s, &r, key, 1, nt_ref(nt, st[i], "body"))
                        : as_rewrite(s, &r, in, 0, class_def_body(nt, st[i]));
      mark = nt->count;
      free(meta.p);
      continue;
    }
    if (!mine) { as_push(&out, st[i]); continue; }
    int d = as_unwrapped(nt, st[i]), ra = as_runtime_alias(nt, st[i]), attr = as_attr(nt, d), blk;
    const char *dm = NULL;
    if (ra >= 0) {
      if (!anh_has(&s->seen, body_key)) anh_add(&s->seen, as_keep(s, strdup(body_key)));
      int first = ani_first(&s->by_body, body_key);
      /* (the call stays after its flags: the record of definitions reads it as one that may define names, and
         codegen emits nothing for it) */
      if (first < s->by_body.n && sp_streq(s->by_body.e[first].name, body_key))
        as_alias(s, &out, key, side, nt_clone_subtree(nt, ra));
      as_push(&out, st[i]);
      const char *nw = ra == st[i] ? as_unknown_old(nt, ra) : NULL;
      int made = nw ? as_unknown_alias_def(s, ra, key, side, nw) : -1;
      if (made >= 0) as_push(&out, made);
    }
    else if (nt_kind(nt, d) == NK_DefNode) {
      int recv = nt_ref(nt, d, "receiver"), dside = recv < 0 ? side : 1;
      as_push(&out, st[i]);
      if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) continue;
      if (!as_runs(s, key, dside)) continue;
      char *nm = strdup(nt_str(nt, d, "name"));
      as_guard(s, d, key, dside, nm);
      as_clear(s, &out, key, dside, nm, d);
      free(nm);
    }
    else if (attr && as_runs(s, key, side)) {
      int an = 0;
      const int *av0 = nt_call_args(nt, d, &an);
      char *wrap = d != st[i] ? strdup(nt_str(nt, st[i], "name")) : NULL;   /* (a visibility word goes on each def) */
      int *av = sp_xmalloc(sizeof(int) * (size_t)(an + 1));
      if (an) memcpy(av, av0, sizeof(int) * (size_t)an);
      const char *bare = strrchr(key, ':');
      bare = bare ? bare + 1 : key;
      int all = an > 0 && (side || !(anh_has(&s->no_attr, bare) || is_builtin_exception_name(bare)));
      for (int j = 0; j < an; j++) {
        const char *base = an_literal_name(nt, av[j]);
        char *set = base ? setter_name_of(base) : NULL;
        all = all && base && !((attr & 1) && (anh_has(&s->cond_names, base) || as_find(&s->copied, key, side, base) >= 0)) &&
              !((attr & 2) && (anh_has(&s->cond_names, set) || as_find(&s->copied, key, side, set) >= 0));
        free(set);
      }
      if (!all) as_push(&out, st[i]);
      for (int j = 0; all && j < an; j++)
        for (int w = 0; w < 2; w++) {
          if (!(attr & (1 << w))) continue;
          char *base = strdup(an_literal_name(nt, av[j]));
          int def = attr_as_def(nt, d, base, w);
          char *nm = strdup(nt_str(nt, def, "name"));
          if (side) {
            /* (a `class << self` attribute: a singleton method, as a def there is) */
            nt_node_set_ref(nt, def, "receiver", -1);
          }
          as_push(&out, wrap ? fw_new_call(nt, -1, wrap, def, 0, def) : def);
          as_guard(s, def, key, side, nm);
          as_clear(s, &out, key, side, nm, def);
          free(nm);
          free(base);
        }
      free(wrap);
      free(av);
    }
    else if ((blk = as_define_method(nt, d, &dm)) >= 0 && as_runs(s, key, side)) {
      as_push(&out, st[i]);
      char *nm = strdup(dm);
      as_guard(s, blk, key, side, nm);
      as_clear(s, &out, key, side, nm, blk);
      free(nm);
    }
    else as_push(&out, st[i]);
  }
  if (mine) {
    nt_node_set_arr(nt, body, "body", out.v, out.n);
    comp_stamp_nodes_from(s->c, mark, body);
    changed = 1;
  }
  free(out.v);
  free(st);
  free(body_key);
  return changed;
}

/* A name another name or an object reaches as it stands (`alias ww w`, `instance_method(:w)`): the guard in its
   body would stop that one too, which CRuby leaves running, so the method gets none */
static void as_note_captured(AliasStale *s) {
  const NodeTable *nt = s->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *old = NULL;
    if (k == NK_AliasMethodNode) old = an_literal_name(nt, nt_ref(nt, id, "old_name"));
    else if (k == NK_CallNode) {
      const char *m = nt_str(nt, id, "name");
      int an = 0;
      const int *av = nt_call_args(nt, id, &an);
      const char *name[2];
      if (m && sp_streq(m, "alias_method") && an == 2) old = an_literal_name(nt, av[1]);
      else if (m && sp_streq(m, "alias_method")) old = as_pair_names(nt, id, name) ? name[1] : NULL;
      else if (m && an == 1 && (sp_streq(m, "method") || sp_streq(m, "instance_method") ||
                                sp_streq(m, "public_method") || sp_streq(m, "public_instance_method")))
        old = an_literal_name(nt, av[0]);
    }
    if (old && !anh_has(&s->captured, old)) anh_add(&s->captured, as_keep(s, strdup(old)));
  }
}

/* by the bare name, on the wide side: the superclass is not resolved here */
static void as_note_no_attr(AliasStale *s) {
  const NodeTable *nt = s->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *ty = nt_type(nt, id), *name = NULL;
    if (k == NK_ModuleNode || (k == NK_ClassNode && nt_ref(nt, id, "superclass") >= 0)) name = class_def_bare_name(nt, id);
    else if (ty && !strncmp(ty, "Constant", 8) && (strstr(ty, "Write") || strstr(ty, "Target"))) {
      int path = strstr(ty, "Path") ? nt_ref(nt, id, "target") : -1;
      name = nt_str(nt, path >= 0 ? path : id, "name");
    }
    if (name && !anh_has(&s->no_attr, name)) anh_add(&s->no_attr, as_keep(s, strdup(name)));
  }
}

int desugar_alias_runtime_names(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  unsigned long long work = nt_work_now();
  NT_FOREACH_KIND(nt, NK_DefNode, d) { const char *dn = nt_str(nt, d, "name"); if (dn && sp_streq(dn, "alias_method")) return 0; }
  if (nt->root_id < 0 || nt_kind(nt, nt->root_id) != NK_ProgramNode) return 0;
  int elsewhere = as_unknown_alias_elsewhere(c);
  int run = an_calls_named_first(c, "alias_method");
  while (run >= 0 && as_runtime_alias(nt, run) < 0) run = an_calls_named_next(run);
  if (run < 0) { nt_work_step("desugar_alias_runtime_names", work); return elsewhere; }
  AliasStale s = { .c = c, .nt = nt };
  int top = nt_ref(nt, nt->root_id, "statements");
  s.nnode_key = nt->count;
  s.node_key = sp_xcalloc((size_t)nt->count, sizeof *s.node_key);
  as_collect(&s, NULL, NULL, 0, top);
  int changed = 0;
  if (s.runs.n) {
    as_note_captured(&s);
    as_note_no_attr(&s);
    s.gather = 1;
    as_collect(&s, NULL, NULL, 0, top);
    ani_sort(&s.by_body);
    ani_sort(&s.by_alias);
  }
  if (s.ids.n || s.lit_new) changed = as_rewrite(&s, NULL, NULL, 0, top);
  for (int i = 0; i < s.nnames; i++) free(s.names[i].a);
  for (int i = 0; i < s.nkeys; i++) free(s.keys[i]);
  ANameHash *held[] = { &s.captured, &s.ids, &s.runs, &s.seen, &s.opened, &s.copied, &s.cond_names, &s.no_attr };
  for (int k = 0; k < 8; k++) anh_free(held[k]);
  free(s.node_key);
  ani_free(&s.by_body);
  ani_free(&s.by_alias);
  free(s.keys);
  free(s.names);
  free(s.pairs);
  nt_work_step("desugar_alias_runtime_names", work);
  return changed | elsewhere;
}
/* `private :m` in a reopened class, m a method its superclass or a module gives it: CRuby puts an entry of the class's
   own there, `def m(<m's parameters>) = super` with that visibility, when the word runs, unless the method has that
   visibility already. Written so ahead of the class's first word that makes one, it is a version of the class's like any def of a reopening: the calls before it, and a
   later word of the superclass's, find what CRuby does. An attr's method that such a def, or a def of a reopened
   subclass's, stands over is written as the def it is (attr_words_to_defs), which the versions fall back on. */
typedef struct { int node, k, open; } LvwDef;                /* one definer of a name: a def, an attr word, ..., in opening `open` of class k */
typedef struct { int node, open, k, vis; const char *name; } LvwWord;   /* a word's name, in opening `open` of class k */
typedef struct { int sup, nopen, inc, rec, at; } LvwClass;   /* `sup`: the superclass's constant, -1 for none, -2 for any other;
   `rec`: the Struct.new or Data.define call a constant's write makes it of or its header names as the superclass, or -1; `at`: that
   write or class node */
typedef struct { int con, next; } LvwInc;                    /* a module a class includes; the class's next */
typedef struct {
  Compiler *c; const NodeTable *nt; const int *par;
  ANameHash paths;                                           /* the classes and modules by full name, owned; k[] runs along it */
  LvwClass *k; int nk, ck;
  LvwInc *inc; int ninc, cinc;
  int *of, *open;                                            /* of each class or module node: its class + 1, which opening it is */
  int *ord, nord;                                            /* each node's place in the program's order */
  unsigned char *vis;                                        /* the visibility (SP_VIS_* + 1) a def or an attr word starts with */
  LvwWord *w; int nw, cw;
  LvwDef *d; int nd, cd;
  ANameIndex by, wby;                                        /* d[] by the name each makes, and w[] by name */
  char **own; int nown, cown;                                /* the writers' names, owned */
} Lvw;
/* The class or module that encloses node id with no def, block or singleton class between, or -1 */
static int lvw_body_of(const Lvw *x, int id) {
  for (int p = x->par[id]; p >= 0; p = x->par[p]) {
    NodeKind k = nt_kind(x->nt, p);
    if (nt_is_class_or_mod_kind(k)) return p;
    if (k == NK_BlockNode && x->of[x->par[p]]) return x->par[p];   /* (a Struct.new's or Data.define's: lvw_record) */
    if (k == NK_DefNode || k == NK_SingletonClassNode || k == NK_BlockNode || k == NK_LambdaNode || k == NK_ProgramNode) return -1;
  }
  return -1;
}
/* The class constant `con`, read in the body of class at, names; -1 for one the program does not open */
static int lvw_resolve(const Lvw *x, int con, int at) {
  char t[512], full[1100], pre[512];
  int rooted = 0;
  if (con < 0 || !nt_const_path_text(x->nt, con, t, sizeof t, 0, &rooted)) return -1;
  if (rooted) return anh_find(&x->paths, t);
  snprintf(pre, sizeof pre, "%s", at >= 0 ? x->paths.key[at] : "");
  for (;;) {
    snprintf(full, sizeof full, "%s%s%s", pre, *pre ? "::" : "", t);
    int k = anh_find(&x->paths, full);
    if (k >= 0 || !*pre) return k;
    char *cut = NULL;
    for (char *s = strstr(pre, "::"); s; s = strstr(s + 2, "::")) cut = s;
    if (cut) *cut = '\0'; else *pre = '\0';
  }
}
/* The class above class k in the program, or -1 */
static int lvw_super(const Lvw *x, int k) {
  if (x->k[k].sup < 0) return -1;
  int sup = lvw_resolve(x, x->k[k].sup, strstr(x->paths.key[k], "::") ? k : -1);
  return sup == k ? -1 : sup;
}
/* The words of a class's or module's body, opening `open` of class k, and what its defs start with */
static void lvw_words(Lvw *x, int body, int k, int open) {
  const NodeTable *nt = x->nt;
  int bn = 0, cur = SP_VIS_PUBLIC;
  const int *b = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &bn) : NULL;
  for (int s = 0; s < bn; s++) {
    int an = 0, v = nt_kind(nt, b[s]) == NK_CallNode && nt_ref(nt, b[s], "receiver") < 0 ? visibility_of_name(nt_str(nt, b[s], "name")) : 0;
    int vis = v == BVIS_PRIVATE ? SP_VIS_PRIVATE : v == BVIS_PROTECTED ? SP_VIS_PROTECTED : SP_VIS_PUBLIC;
    const int *av = v ? nt_call_args(nt, b[s], &an) : NULL;
    if (!v) x->vis[b[s]] = (unsigned char)(cur + 1);
    else if (!an) cur = vis;
    for (int a = 0; a < an && v != BVIS_MODULE_FUNCTION; a++) {
      const char *nm = sym_or_str_literal(nt, av[a]);
      x->vis[av[a]] = (unsigned char)(vis + 1);
      if (!nm || !strncmp(nm, "initialize", 10) || sp_streq(nm, "respond_to_missing?") || sp_streq(nm, "method_missing")) continue;
      SP_VEC_ENSURE(x->w, x->cw, x->nw + 1, 16);
      ani_add(&x->wby, nm, x->nw);
      x->w[x->nw++] = (LvwWord){ b[s], open, k, vis, nm };
    }
  }
}
/* The class of full name `path`, new where the program has not opened it yet */
static int lvw_class(Lvw *x, const char *path) {
  int i = anh_find(&x->paths, path);
  if (i >= 0) return i;
  SP_VEC_ENSURE(x->k, x->ck, x->nk + 1, 16);
  anh_add(&x->paths, sp_xstrdup(path));
  x->k[x->nk] = (LvwClass){ -1, 0, -1, -1, -1 };
  return x->nk++;
}
/* The record call `rec`, which makes class i at node `at`: its block is of the class's first opening, and its members'
   accessors are methods the class has from there on */
static void lvw_record(Lvw *x, int rec, int i, int at) {
  const NodeTable *nt = x->nt;
  int blk = nt_ref(nt, rec, "block"), body = blk >= 0 && nt_kind(nt, blk) == NK_BlockNode ? nt_ref(nt, blk, "body") : -1;
  x->of[rec] = i + 1;
  x->open[rec] = 0;
  x->k[i].rec = rec;
  x->k[i].at = at;
  if (body >= 0) lvw_words(x, body, i, x->open[rec]);
}
/* ...one a constant is given, in the body of a class or at the top level */
static void lvw_record_const(Lvw *x, int id, int rec) {
  int at = lvw_body_of(x, id);
  char path[512];
  for (int p = x->par[id]; at < 0 && p >= 0; p = x->par[p])
    if (nt_kind(x->nt, p) != NK_StatementsNode && nt_kind(x->nt, p) != NK_ProgramNode) return;
  if (at >= 0 && (!x->of[at] || !nt_is_class_or_mod_kind(nt_kind(x->nt, at)))) return;
  snprintf(path, sizeof path, "%s%s%s", at >= 0 ? x->paths.key[x->of[at] - 1] : "", at >= 0 ? "::" : "", nt_str(x->nt, id, "name"));
  int i = lvw_class(x, path);
  if (!x->k[i].nopen++) lvw_record(x, rec, i, id);
}
/* `K.class_eval do ... end` at the top level, or a bare class_eval in K's body, on a class the program has opened: its
   block is an opening of the class */
static void lvw_class_eval(Lvw *x, int id) {
  const NodeTable *nt = x->nt;
  int r = nt_ref(nt, id, "receiver"), b = nt_ref(nt, id, "block"), an = 0, k = -1;
  if (b < 0 || nt_kind(nt, b) != NK_BlockNode || !is_class_eval_family(nt_str(nt, id, "name")) || nt_ref(nt, b, "parameters") >= 0) return;
  (void)nt_call_args(nt, id, &an);
  if (an || x->par[id] < 0 || nt_kind(nt, x->par[id]) != NK_StatementsNode) return;
  int in = lvw_body_of(x, id), up = x->par[x->par[id]];
  if (r < 0 || nt_kind(nt, r) == NK_SelfNode) k = in >= 0 && in == up ? x->of[in] - 1 : -1;
  else if (up >= 0 && nt_kind(nt, up) == NK_ProgramNode) k = lvw_resolve(x, r, -1);
  if (k < 0) return;
  x->of[id] = k + 1;
  x->open[id] = x->k[k].nopen++;
  lvw_words(x, nt_ref(nt, b, "body"), k, x->open[id]);
}
/* The openings under node id, in the program's order */
static void lvw_openings(Lvw *x, int id) {
  const NodeTable *nt = x->nt;
  NodeKind k = nt_kind(nt, id);
  char path[512];
  x->ord[id] = x->nord++;
  if (nt_is_class_or_mod_kind(k) && dmu_class_path(nt, x->par, id, path, sizeof path)) {
    int i = lvw_class(x, path);
    int sup = k == NK_ClassNode ? nt_ref(nt, id, "superclass") : -1;
    x->of[id] = i + 1;
    x->open[id] = x->k[i].nopen++;
    if (sup >= 0) x->k[i].sup = nt_is_const_ref_kind(nt_kind(nt, sup)) ? sup : -2;
    if (class_def_is_record_call(nt, sup) && !x->open[id]) lvw_record(x, sup, i, id);
    lvw_words(x, class_def_body(nt, id), i, x->open[id]);
  }
  else if (k == NK_ConstantWriteNode && class_def_record(nt, id) >= 0) lvw_record_const(x, id, class_def_record(nt, id));
  else if (k == NK_CallNode) lvw_class_eval(x, id);
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) lvw_openings(x, ch);
}
static int lvw_def_add(Lvw *x, int node) {
  int b = lvw_body_of(x, node);
  if (b < 0 || !x->of[b]) return -1;
  SP_VEC_ENSURE(x->d, x->cd, x->nd + 1, 16);
  x->d[x->nd] = (LvwDef){ node, x->of[b] - 1, x->open[b] };
  return x->nd++;
}
/* `name`= in x's own names */
static const char *lvw_writer_name(Lvw *x, const char *name) {
  char buf[300];
  snprintf(buf, sizeof buf, "%s=", name);
  SP_VEC_ENSURE(x->own, x->cown, x->nown + 1, 16);
  return x->own[x->nown++] = sp_xstrdup(buf);
}
/* What makes the program's methods, by the names each makes: the defs, the attr words, and any other statement */
static void lvw_definers(Lvw *x) {
  static const char *const words[] = { "define_method", "alias_method", "undef_method", "remove_method", NULL };
  static const char *const mix[] = { "include", "prepend", NULL };
  const NodeTable *nt = x->nt;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *w = k == NK_DefNode || k == NK_CallNode ? nt_str(nt, id, "name") : NULL;
    int an = 0, d;
    if (k == NK_DefNode) { if (w && nt_ref(nt, id, "receiver") < 0 && (d = lvw_def_add(x, id)) >= 0) ani_add(&x->by, w, d); }
    else if (k == NK_AliasMethodNode) {
      const char *nn = an_literal_name(nt, nt_ref(nt, id, "new_name"));
      if (nn && (d = lvw_def_add(x, id)) >= 0) ani_add(&x->by, nn, d);
    }
    else if (k == NK_UndefNode) {
      const int *av = nt_arr(nt, id, "names", &an);
      for (int a = 0; a < an; a++) {
        const char *v = an_literal_name(nt, av[a]);
        if (v && (d = lvw_def_add(x, id)) >= 0) ani_add(&x->by, v, d);
      }
    }
    else if (k == NK_CallNode && w && nt_ref(nt, id, "receiver") < 0) {
      int attr = sp_streq(w, "attr_reader") || sp_streq(w, "attr") ? 1 : sp_streq(w, "attr_writer") ? 2 : sp_streq(w, "attr_accessor") ? 3 : 0;
      const int *av = nt_call_args(nt, id, &an);
      if (str_in(w, mix)) {
        int b = lvw_body_of(x, id);
        for (int a = 0; b >= 0 && x->of[b] && a < an; a++) {
          if (!nt_is_const_ref_kind(nt_kind(nt, av[a]))) continue;
          SP_VEC_ENSURE(x->inc, x->cinc, x->ninc + 1, 16);
          x->inc[x->ninc] = (LvwInc){ av[a], x->k[x->of[b] - 1].inc };
          x->k[x->of[b] - 1].inc = x->ninc++;
        }
        continue;
      }
      if ((!attr && !str_in(w, words)) || (d = lvw_def_add(x, id)) < 0) continue;
      if (!attr && an > 1 && (sp_streq(w, "define_method") || sp_streq(w, "alias_method"))) an = 1;
      for (int a = 0; a < an; a++) {
        const char *v = sym_or_str_literal(nt, av[a]);
        if (!v) continue;
        if (attr != 2) ani_add(&x->by, v, d);
        if (attr & 2) ani_add(&x->by, lvw_writer_name(x, v), d);
      }
    }
  }
  for (int k = 0; k < x->nk; k++) {
    const char *mem[256];
    int rec = x->k[k].rec, n = rec >= 0 ? struct_member_names(x->c, rec, mem, 256) : 0;
    if (!n) continue;
    SP_VEC_ENSURE(x->d, x->cd, x->nd + 1, 16);
    x->d[x->nd] = (LvwDef){ rec, k, 0 };
    for (int m = 0; m < n; m++) {
      ani_add(&x->by, mem[m], x->nd);
      if (!class_def_record_is_data(nt, rec)) ani_add(&x->by, lvw_writer_name(x, mem[m]), x->nd);
    }
    x->nd++;
  }
  ani_sort(&x->by);
  ani_sort(&x->wby);
}
/* What definer d makes `name` as: 1 a def, 2 an attr's reader, 3 its writer, 4 another way */
static int lvw_makes(const Lvw *x, const LvwDef *d, const char *name) {
  if (nt_kind(x->nt, d->node) == NK_DefNode) return 1;
  const char *w = nt_kind(x->nt, d->node) == NK_CallNode ? nt_str(x->nt, d->node, "name") : "";
  if (strncmp(w, "attr", 4) && !class_def_is_record_call(x->nt, d->node)) return 4;
  return name[strlen(name) - 1] == '=' ? 3 : 2;
}
/* The shape of parameter list ps, in buf: its kinds, and its keywords' names. 0 for one a copy cannot carry: a
   destructured parameter, or a default that is no literal, which reads its own class's names. */
static int lvw_shape(const NodeTable *nt, int ps, char *buf, size_t cap) {
  static const char *const lists[] = { "requireds", "optionals", "posts", "keywords" };
  static const char *const ones[] = { "rest", "keyword_rest", "block" };
  size_t at = 0;
  buf[0] = '\0';
  for (int l = 0; ps >= 0 && l < 4; l++) {
    int n = 0;
    const int *v = nt_arr(nt, ps, lists[l], &n);
    for (int i = 0; i < n; i++) {
      NodeKind k = nt_kind(nt, v[i]);
      int val = k == NK_OptionalParameterNode || k == NK_OptionalKeywordParameterNode ? nt_ref(nt, v[i], "value") : -1;
      NodeKind vk = val >= 0 ? nt_kind(nt, val) : NK_NilNode;
      if (val < 0 ? k != NK_RequiredParameterNode && k != NK_RequiredKeywordParameterNode
                  : vk != NK_NilNode && vk != NK_TrueNode && vk != NK_FalseNode && vk != NK_IntegerNode && vk != NK_FloatNode &&
                    vk != NK_StringNode && vk != NK_SymbolNode) return 0;
      int w = snprintf(buf + at, cap - at, "%d%c%s,", l, val >= 0 ? '=' : ' ', l == 3 ? nt_str(nt, v[i], "name") : "");
      if (w < 0 || (size_t)w >= cap - at) return 0;
      at += (size_t)w;
    }
  }
  for (int o = 0; ps >= 0 && o < 3; o++) {
    int p = nt_ref(nt, ps, ones[o]);
    if (p < 0) continue;
    if (nt_kind(nt, p) == NK_ForwardingParameterNode || at + 2 >= cap) return 0;
    buf[at++] = (char)('a' + o), buf[at] = '\0';
  }
  return 1;
}
/* What defines a name for a class's instances through its chain */
typedef struct { int from, how, attr; char shape[512]; } LvwFound;   /* one definer, what it makes (lvw_makes), 4 where
   their shapes differ or one is of another kind; and whether an attr is one of them */
/* ...class k's chain, its own definers left out at depth 0 */
static void lvw_inherited(const Lvw *x, int k, const char *name, int depth, LvwFound *f) {
  if (k < 0 || depth > 32) return;
  for (int e = depth ? ani_first(&x->by, name) : x->by.n; e < x->by.n && sp_streq(x->by.e[e].name, name); e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    char s[512] = "";
    if (d->k != k) continue;
    int m = lvw_makes(x, d, name);
    f->attr |= m == 2 || m == 3;
    if (m == 1 && !lvw_shape(x->nt, nt_ref(x->nt, d->node, "parameters"), s, sizeof s)) m = 4;
    if (m == 3) snprintf(s, sizeof s, "0 ,");
    if (f->how && strcmp(s, f->shape)) m = 4;
    if (!f->how) { f->how = m; f->from = d->node; memcpy(f->shape, s, sizeof s); }
    else if (m == 4) f->how = m;
  }
  for (int i = x->k[k].inc; i >= 0; i = x->inc[i].next) lvw_inherited(x, lvw_resolve(x, x->inc[i].con, k), name, depth + 1, f);
  lvw_inherited(x, lvw_super(x, k), name, depth + 1, f);
}
/* The def of `name` that stands for what f found, at the def's or the attr's place in the source */
static int lvw_def_build(Compiler *c, const char *name, const LvwFound *f) {
  NodeTable *nt = (NodeTable *)c->nt;
  NodeTable *tmp = sp_parse_snippet(f->how == 4 ? "def m(*, **, &) = super\n" : f->how == 3 ? "def m(v) = super\n" : "def m = super\n");
  int st = tmp ? nt_ref(tmp, tmp->root_id, "statements") : -1, tn = 0;
  const int *ts = st >= 0 ? nt_arr(tmp, st, "body", &tn) : NULL;
  int def = tn == 1 ? comp_import_subtree(c, tmp, ts[0]) : -1;
  nt_free(tmp);
  if (def < 0) return -1;
  nt_node_set_str(nt, def, "name", name);
  int ps = f->how == 1 ? nt_ref(nt, f->from, "parameters") : -1;
  if (ps >= 0) nt_node_set_ref(nt, def, "parameters", nt_clone_subtree(nt, ps));
  nt_node_set_int(nt, def, "node_line", nt_int(nt, f->from, "node_line", 0));
  nt_node_set_int(nt, def, "node_file", nt_int(nt, f->from, "node_file", -1));
  return def;
}
/* Does a definer of class k's own make `name` ahead of the def or word at node at? One that takes the name away
   (remove_method, undef) or copies it counts wherever it stands. */
static int lvw_own_ahead(const Lvw *x, int k, const char *name, int at) {
  for (int e = ani_first(&x->by, name); e < x->by.n && sp_streq(x->by.e[e].name, name); e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    if (d->k == k && (x->ord[d->node] < x->ord[at] || lvw_makes(x, d, name) == 4)) return 1;
  }
  return 0;
}
/* Does an attr word of class k's own, or the record call that makes it, make `name`? */
static int lvw_own_attr(const Lvw *x, int k, const char *name) {
  for (int e = ani_first(&x->by, name); e < x->by.n && sp_streq(x->by.e[e].name, name); e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    if (d->k == k && nt_kind(x->nt, d->node) != NK_DefNode && lvw_makes(x, d, name) != 4) return 1;
  }
  return 0;
}
/* The visibility `name` has for class k's instances at place `at` of the program, by the last def or word ahead of it
   in the nearest class of the chain that has one (k's own left out at depth 0); -1 where none is there, -2 where a
   statement of another kind, an undef or an alias, may tell */
static int lvw_vis_at(const Lvw *x, int k, const char *name, int at, int depth) {
  if (k < 0 || depth > 32) return -1;
  int last = -1, vis = -1;
  for (int e = depth ? ani_first(&x->by, name) : x->by.n; e < x->by.n && sp_streq(x->by.e[e].name, name); e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    int o = x->ord[d->node];
    if (d->k == k && lvw_makes(x, d, name) == 4) return -2;
    if (d->k == k && o < at && o > last) last = o, vis = x->vis[d->node] ? x->vis[d->node] - 1 : SP_VIS_PUBLIC;
  }
  for (int e = depth ? ani_first(&x->wby, name) : x->wby.n; e < x->wby.n && sp_streq(x->wby.e[e].name, name); e++) {
    const LvwWord *w = &x->w[x->wby.e[e].v];
    if (w->k == k && x->ord[w->node] < at && x->ord[w->node] > last) last = x->ord[w->node], vis = w->vis;
  }
  for (int i = x->k[k].inc; vis == -1 && i >= 0; i = x->inc[i].next) vis = lvw_vis_at(x, lvw_resolve(x, x->inc[i].con, k), name, at, depth + 1);
  return vis != -1 ? vis : lvw_vis_at(x, lvw_super(x, k), name, at, depth + 1);
}
/* Does the statement at id stand inside anything but class and module bodies, a class_eval's block among them? */
static int lvw_under_condition(const Lvw *x, int id) {
  for (int p = x->par[id]; p >= 0; p = x->par[p]) {
    NodeKind k = nt_kind(x->nt, p);
    int call = k == NK_BlockNode ? x->par[p] : -1;
    if (call >= 0 && x->of[call] && is_class_eval_family(nt_str(x->nt, call, "name"))) { p = call; continue; }
    if (!nt_is_class_or_mod_kind(k) && k != NK_StatementsNode && k != NK_ProgramNode) return 1;
  }
  return 0;
}
/* The defs of the words, in made[] (+ 1), and the attrs' names to write as defs */
static void lvw_plan(Lvw *x, int *made, ANameHash *attrs) {
  ANameHash done = {0}, late = {0};
  /* (a call of a private attr's method may go to a method_missing, which the versions of a def answer for) */
  int hook = ani_first(&x->by, "method_missing") < x->by.n;
  char key[700];
  for (int i = 0; i < x->nw; i++) {
    /* (a word under a condition may not run, and a protected entry is open to the superclass's instances, as its method
       is: the visibility cells answer for both) */
    if (x->w[i].vis == SP_VIS_PROTECTED || lvw_under_condition(x, x->w[i].node)) {
      snprintf(key, sizeof key, "%d %s", x->w[i].k, x->w[i].name);
      if (!anh_has(&done, key)) anh_add(&done, sp_xstrdup(key));
      continue;
    }
    if (!x->w[i].open) continue;
    if (lvw_own_attr(x, x->w[i].k, x->w[i].name) &&
        (hook || lvw_vis_at(x, x->w[i].k, x->w[i].name, x->ord[x->w[i].node], 1) != x->w[i].vis)) anh_add(attrs, x->w[i].name);
    snprintf(key, sizeof key, "%d %s", x->w[i].k, x->w[i].name);
    if (!anh_has(&late, key)) anh_add(&late, sp_xstrdup(key));
  }
  for (int i = 0; i < x->nw; i++) {
    const LvwWord *w = &x->w[i];
    LvwFound f = { .from = -1 };
    snprintf(key, sizeof key, "%d %s", w->k, w->name);
    if (!anh_has(&late, key) || anh_has(&done, key)) continue;   /* (only a name that a reopening's word names) */
    int own = lvw_own_ahead(x, w->k, w->name, w->node), vis = own ? -1 : lvw_vis_at(x, w->k, w->name, x->ord[w->node], 0);
    if (!own && (vis < 0 || vis == w->vis)) continue;   /* (no entry: the next word may make one) */
    anh_add(&done, sp_xstrdup(key));
    if (!own) lvw_inherited(x, w->k, w->name, 0, &f);
    if (!f.how) continue;
    if (f.attr) anh_add(attrs, w->name);
    made[i] = lvw_def_build(x->c, w->name, &f) + 1;
  }
  anh_free_owned(&done);
  anh_free_owned(&late);
}
/* ...and those a def in a reopened subclass stands over */
static void lvw_plan_defs(const Lvw *x, ANameHash *attrs) {
  ANameHash made = {0};
  for (int e = 0; e < x->by.n; e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    if (lvw_makes(x, d, x->by.e[e].name) != 4 && nt_kind(x->nt, d->node) != NK_DefNode) anh_add(&made, x->by.e[e].name);
  }
  for (int e = 0; e < x->by.n; e++) {
    const LvwDef *d = &x->d[x->by.e[e].v];
    const char *name = x->by.e[e].name;
    LvwFound f = { .from = -1 };
    /* (a def under a condition may not run) */
    if (!d->open || !x->vis[d->node] || nt_kind(x->nt, d->node) != NK_DefNode || !anh_has(&made, name) || anh_has(attrs, name)) continue;
    if (!lvw_own_ahead(x, d->k, name, d->node)) lvw_inherited(x, d->k, name, 0, &f);
    else f.attr = x->k[d->k].rec >= 0 && lvw_own_attr(x, d->k, name);   /* (a member's accessor is no entry of its own) */
    if (f.attr) anh_add(attrs, name);
  }
  anh_free(&made);
}
/* The members' accessors among `attrs`, written as defs: not where a class written over the record call defines the name
   itself, whose `super` is the accessor */
static int lvw_members_to_defs(const Lvw *x, const ANameHash *attrs) {
  int changed = 0;
  /* (the accessor stands at no line, and its writer's parameter has no name) */
  if (an_calls_named_first(x->c, "source_location") >= 0 || an_calls_named_first(x->c, "parameters") >= 0) return 0;
  for (int k = 0; k < x->nk; k++) {
    if (x->k[k].rec < 0) continue;
    ANameHash take = {0};
    for (int i = 0; i < attrs->n; i++) {
      const char *name = attrs->key[i];
      int member = 0, own = 0;
      for (int e = ani_first(&x->by, name); e < x->by.n && sp_streq(x->by.e[e].name, name); e++) {
        const LvwDef *d = &x->d[x->by.e[e].v];
        if (d->k == k && d->node == x->k[k].rec) member = 1;
        else if (d->k == k) own = 1;
      }
      if (member && !(own && nt_kind(x->nt, x->k[k].at) == NK_ClassNode)) anh_add(&take, name);
    }
    if (take.n) changed |= record_members_to_defs(x->c, x->k[k].at, x->k[k].rec, &take);
    anh_free(&take);
  }
  return changed;
}
int desugar_reopened_visibility_words(Compiler *c) {
  NodeTable *nt = (NodeTable *)c->nt;
  Lvw x = { .c = c, .nt = nt, .par = comp_parent_map(c) };
  int n = nt->count + 1, late = 0, changed = 0;
  /* (super_method tells a def of the class's own from an entry, or an attr's method, that is none) */
  if (an_calls_named_first(c, "super_method") >= 0) return 0;
  NT_FOREACH_KIND(nt, NK_SymbolNode, y) if (sp_streq(nt_str(nt, y, "value"), "super_method")) return 0;
  x.of = sp_xcalloc((size_t)n, sizeof *x.of);
  x.open = sp_xcalloc((size_t)n, sizeof *x.open);
  x.ord = sp_xcalloc((size_t)n, sizeof *x.ord);
  x.vis = sp_xcalloc((size_t)n, 1);
  lvw_openings(&x, nt->root_id);
  for (int i = 0; i < x.nk && !late; i++) late = x.k[i].nopen > 1;
  if (late) {
    ANameHash attrs = {0};
    int *made = sp_xcalloc((size_t)x.nw + 1, sizeof *made);
    lvw_definers(&x);
    lvw_plan_defs(&x, &attrs);
    lvw_plan(&x, made, &attrs);
    for (int i = 0; i < x.nw; i++) {
      if (made[i] <= 0) continue;
      int list = x.par[x.w[i].node], bn = 0, at = 0;
      const int *b = nt_arr(nt, list, "body", &bn);
      while (at < bn && b[at] != x.w[i].node) at++;
      nt_arr_insert(nt, list, "body", at, made[i] - 1);
      changed = 1;
    }
    if (attrs.n) changed |= lvw_members_to_defs(&x, &attrs) | attr_words_to_defs(c, &attrs);
    anh_free(&attrs);
    free(made);
  }
  for (int i = 0; i < x.nown; i++) free(x.own[i]);
  ani_free(&x.by);
  ani_free(&x.wby);
  free(x.own); free(x.k); free(x.inc); free(x.of); free(x.open); free(x.ord); free(x.vis); free(x.w); free(x.d);
  anh_free_owned(&x.paths);
  if (changed) comp_grow_node_arrays(c);
  return changed;
}
