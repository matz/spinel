#include <stdlib.h>
/* codegen_call_method.c -- emit_call_body's arms of Method, UnboundMethod and Proc values.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"

#include "codegen_call_arms.h"

/* The legacy sp_int casts of the Method in _t<tr>, over the BOXED argument
   temps a promote call site holds, each unboxed to the kind call_arg_sig
   classified it as (a pointer laundered through the slot, as the legacy
   sites pass it), dispatched on the stamped return kind. */
static void emit_bm_legacy_casts_boxed(Compiler *c, int tr, int eargc, const int *argv, const int *atmp, Buf *b) {
  static const char *const rk[3] = { "sp_RbVal", "void", "sp_int" };
  buf_printf(b, "_t%d->legacy_ret == SP_BM_RET_POLY ? (", tr);
  for (int pass = 0; pass < 3; pass++) {
    if (pass == 1) buf_printf(b, ") : _t%d->legacy_ret == SP_BM_RET_NIL ? ((", tr);
    if (pass == 2) buf_printf(b, "), sp_box_nil()) : sp_bm_box_ret(_t%d, ", tr);
    buf_printf(b, "_t%d->recv_bound ? ", tr);
    for (int arm = 0; arm < 2; arm++) {
      if (arm) buf_puts(b, " : ");
      buf_printf(b, "((%s (*)(%s", rk[pass], arm == 0 ? "void *" : "");
      for (int k = 0; k < eargc; k++) buf_puts(b, arm == 0 || k ? ", sp_int" : "sp_int");
      if (arm != 0 && eargc == 0) buf_puts(b, "void");
      buf_printf(b, "))(uintptr_t)_t%d->fn)(", tr);
      if (arm == 0) buf_printf(b, "(void *)(uintptr_t)_t%d->self", tr);
      for (int k = 0; k < eargc; k++) {
        if (arm == 0 || k) buf_puts(b, ", ");
        TyKind pk = repr_as_ty(c, argv[k]);
        char tn[24]; snprintf(tn, sizeof tn, "_t%d", atmp[k]);
        if (pk == TY_NIL) { buf_puts(b, "0"); continue; }
        int hdl = (ty_is_string(pk));   /* (as abi_sig_token says) */
        buf_puts(b, hdl ? "(sp_int)(uintptr_t)sp_strface_h_bytes(" : proc_slot_is_ptr(pk) ? "(sp_int)(uintptr_t)(" : "(sp_int)(");
        emit_unbox_text(c, pk, tn, b);
        buf_puts(b, ")");
      }
      buf_puts(b, ")");
    }
  }
  buf_puts(b, ")");
}

/* One entry of Method#parameters: its kind and its name, len bytes at name
   (NULL: none) */
typedef struct { const char *kind, *name; size_t len; } MethodParam;
static void method_param_add_n(MethodParam **v, int *n, int *cap, const char *kind, const char *name, size_t len) {
  if (*n == *cap) {
    *cap = *cap ? *cap * 2 : 8;
    *v = sp_xrealloc(*v, sizeof(MethodParam) * (size_t)*cap);
  }
  (*v)[(*n)++] = (MethodParam){ kind, name, len };
}
typedef struct { MethodParam *entries; int n, cap; } MethodParams;
static void method_param_add(void *data, const char *kind, const char *name) {
  MethodParams *m = data;
  method_param_add_n(&m->entries, &m->n, &m->cap, kind, name, name ? strlen(name) : 0);
}

/* Is parameter `name` of pn one the `...` rewrite added (fwd_gen)? */
static int fwd_generated_param(const NodeTable *nt, int pn, const char *name, size_t len) {
  static const char *const KINDS[] = { "requireds", "posts" };
  for (int k = 0; k < 2 && pn >= 0; k++) {
    int n = 0; const int *ps = nt_arr(nt, pn, KINDS[k], &n);
    for (int i = 0; i < n; i++) {
      const char *pnm = nt_int(nt, ps[i], "fwd_gen", 0) ? nt_str(nt, ps[i], "name") : NULL;
      if (pnm && strlen(pnm) == len && !strncmp(pnm, name, len)) return 1;
    }
  }
  return 0;
}

static void method_params_parse(const char *p, MethodParam **v, int *n, int *cap);
static int method_params_of(Compiler *c, int pn4, MethodParam **out) {
  const NodeTable *nt = c->nt;
  MethodParams m = {0};
  *out = NULL;
  if (pn4 < 0) return 0;
  int ca = nt_int(nt, pn4, "cext_arity", -99);
  if (ca != -99) {
    int count = ca < 0 ? 1 : ca;
    for (int i = 0; i < count; i++) method_param_add(&m, ca < 0 ? "rest" : "req", NULL);
  }
  else an_each_parameter(nt, pn4, 1, method_param_add, &m);
  /* (a define_method block whose keywords its body binds from a **rest of its own, dm_block_keywords_to_rest:
     the keywords as written stand where that rest does) */
  const char *sig = nt_str(nt, pn4, "dm_kw_sig");
  if (sig) {
    MethodParam *v = NULL;
    int n = 0, cap = 0;
    for (int i = 0; i < m.n; i++) {
      MethodParam *e = &m.entries[i];
      if (sp_streq(e->kind, "keyrest") && e->name && e->len == 6 && !strncmp(e->name, "__dmkw", 6))
        method_params_parse(sig, &v, &n, &cap);
      else method_param_add_n(&v, &n, &cap, e->kind, e->name, e->len);
    }
    free(m.entries);
    *out = v;
    return n;
  }
  *out = m.entries;
  return m.n;
}

/* The parameters node of method mi: its def's, or a define_method's
   block's (inside its BlockParametersNode); -1 for none */
int scope_params_node(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  if (dn >= 0 && nt_kind(nt, dn) == NK_CallNode) dn = nt_ref(nt, dn, "block");
  int pn = dn >= 0 ? nt_ref(nt, dn, "parameters") : -1;
  return pn >= 0 && nt_kind(nt, pn) == NK_BlockParametersNode ? nt_ref(nt, pn, "parameters") : pn;
}

/* The entries of a list as sp_BoundMethod.params carries it, "kind[:name]"
   separated by spaces (builtin_method_params), onto v */
static void method_params_parse(const char *p, MethodParam **v, int *n, int *cap) {
  static const char *const KINDS[] = { "req", "opt", "rest", "keyreq", "key", "keyrest", "nokey", "block", NULL };
  while (*p) {
    size_t len = strcspn(p, " "), kl = strcspn(p, ": ");
    for (int k = 0; KINDS[k]; k++)
      if (strlen(KINDS[k]) == kl && strncmp(KINDS[k], p, kl) == 0)
        method_param_add_n(v, n, cap, KINDS[k], kl < len ? p + kl + 1 : NULL, kl < len ? len - kl - 1 : 0);
    p += len + (p[len] == ' ');
  }
}

/* The #parameters entries of method mi. A method made of an accessor
   (scope_of_accessor), or an
   accessor's wrapper (bam_accessor), answers CRuby's accessor list, not its synthesized def's: a writer's one
   parameter has no name ([[:req]]; a Struct member's is `_`,
   bam_struct_member), a reader has none ([]). A builtin's wrapper answers
   the list of the program's def it reaches instead of the builtin (a
   reopen's, cplan_bam_reopen_target), else CRuby's list for the method it
   stands for (builtin_method_params, by its owner), where the facts have
   one. Where the record cannot tell which of the two the Method stands for
   (a conditional reopen, a maker run before and after the def), it keeps
   the wrapper's own list, until a run-time version of the method tells. A
   method_missing Method (cplan_missing_guard) answers one anonymous rest,
   [[:rest]]. */
/* The class whose `new` wrapper mi stands for (bam_class_new: Class#new on a class of the program), -1 for any
   other scope */
static int bam_ctor_class(Compiler *c, int mi) {
  int dn = mi >= 0 && mi < c->nscopes ? c->scopes[mi].def_node : -1;
  return dn >= 0 ? (int)nt_int(c->nt, dn, "bam_ctor", 0) - 1 : -1;
}
static int scope_method_params(Compiler *c, int mi, MethodParam **out) {
  MethodParam *v = NULL;
  int n = 0, cap = 0, dn = mi >= 0 ? c->scopes[mi].def_node : -1, rd = cplan_bam_reopen_target(c, mi);
  const char *sym = mi >= 0 ? bam_builtin_sym(c, mi, NULL) : NULL, *own = NULL, *bp = NULL;
  /* (a method_missing Method's, and Class#new's on a class of the program: bam_class_new's wrapper) */
  if (mi >= 0 && (cplan_missing_guard(c, mi) >= 0 || bam_ctor_class(c, mi) >= 0)) {
    method_param_add_n(&v, &n, &cap, "rest", NULL, 0);
    *out = v;
    return n;
  }
  if (rd >= 0) return scope_method_params(c, rd, out);
  if (rd == -2) return method_params_of(c, scope_params_node(c, mi), out);
  if (sym && (nt_int(c->nt, dn, "bam_accessor", 0) || nt_int(c->nt, dn, "bam_reader", 0))) {
    if (name_is_plain_setter(sym)) method_param_add_n(&v, &n, &cap, "req", bam_struct_member(c, mi) ? "_" : NULL, 1);
    *out = v;
    return n;
  }
  /* (a private builtin's, Array.instance_method(:initialize)'s: builtin_private_method's list) */
  const BuiltinPrivMethod *pv;
  if (sym && (bam_owner(c, mi, &own), bp = builtin_method_params(own, sym, NULL)) == NULL && own &&
      (pv = builtin_private_method(own, sym)) && sp_streq(pv->owner, own))
    bp = pv->params;
  if (bp) {
    method_params_parse(bp, &v, &n, &cap);
    *out = v;
    return n;
  }
  /* (not the wrapper's own list: Enumerable's methods are C in CRuby, whose parameters follow the arity, and the facts list none) */
  int ea;
  if (sym && own && sp_streq(own, "Enumerable") && builtin_enumerable_arity(sym, &ea)) {
    for (int i = 0; i < (ea < 0 ? -ea - 1 : ea); i++) method_param_add_n(&v, &n, &cap, "req", NULL, 0);
    if (ea < 0) method_param_add_n(&v, &n, &cap, "rest", NULL, 0);
    *out = v;
    return n;
  }
  /* (nor for another builtin the facts list none for, NilClass's and TrueClass's own: C, by the arity the wrapper
     records) */
  int ba = sym && own && dn >= 0 ? (int)nt_int(c->nt, dn, "bam_arity", -1000) : -1000;
  if (ba != -1000) {
    for (int i = 0; i < (ba < 0 ? -ba - 1 : ba); i++) method_param_add_n(&v, &n, &cap, "req", NULL, 0);
    if (ba < 0) method_param_add_n(&v, &n, &cap, "rest", NULL, 0);
    *out = v;
    return n;
  }
  if (mi >= 0 && scope_of_accessor(&c->scopes[mi])) {
    for (int i = 0; i < c->scopes[mi].nparams; i++) method_param_add_n(&v, &n, &cap, "req", NULL, 0);
    *out = v;
    return n;
  }
  /* a `...` def the compiler rewrote (fwd_params): CRuby's list, the leading parameters then `*`, `**`, `&`,
     whatever the rewrite made of the rest */
  if (dn >= 0 && nt_int(c->nt, dn, "fwd_params", 0)) {
    MethodParam *w = NULL;
    int wn = method_params_of(c, scope_params_node(c, mi), &w);
    for (int i = 0; i < wn; i++) {
      const char *k = w[i].kind;
      if (!strcmp(k, "rest") || !strcmp(k, "keyrest") || !strcmp(k, "block")) continue;
      if (w[i].name && fwd_generated_param(c->nt, scope_params_node(c, mi), w[i].name, w[i].len)) continue;
      method_param_add_n(&v, &n, &cap, k, w[i].name, w[i].len);
    }
    free(w);
    method_param_add_n(&v, &n, &cap, "rest", "*", 1);
    method_param_add_n(&v, &n, &cap, "keyrest", "**", 2);
    method_param_add_n(&v, &n, &cap, "block", "&", 1);
    *out = v;
    return n;
  }
  return method_params_of(c, scope_params_node(c, mi), out);
}

/* The rules a Method's proc's #parameters follow, as the run time's
   SP_BM_PROC_PARAMS_* name them (proc_params_arg) */
enum { PROC_PARAMS_LIST, PROC_PARAMS_ARITY, PROC_PARAMS_PLAIN };
/* The def the statements node s of dispatcher mi calls as its one statement, by its scope; -1 for any other body */
static int cond_arm_scope(Compiler *c, int mi, int s) {
  const NodeTable *nt = c->nt;
  const Scope *d = &c->scopes[mi];
  int n = 0;
  const int *v = s >= 0 ? nt_arr(nt, s, "body", &n) : NULL;
  const char *cn = n == 1 && nt_kind(nt, v[0]) == NK_CallNode ? nt_str(nt, v[0], "name") : NULL;
  for (int k = 0; cn && k < c->nscopes; k++)
    if (k != mi && c->scopes[k].name && sp_streq(c->scopes[k].name, cn) && c->scopes[k].class_id == d->class_id &&
        c->scopes[k].is_cmethod == d->is_cmethod)
      return k;
  return -1;
}
/* The defs a dispatcher mi of defs a run-time condition chooses (cond_dispatch) picks from, each with the test
   that picks it, and in *els the one it calls where no test holds (-1: none). 0 for any other method, and where
   an arm is no def of its class. */
static int cond_dispatch_arms(Compiler *c, int mi, int *arms, int *preds, int cap, int *els) {
  const NodeTable *nt = c->nt;
  int def = mi >= 0 ? c->scopes[mi].def_node : -1, n = 0, na = 0;
  int body = def >= 0 && nt_int(nt, def, "cond_dispatch", 0) ? nt_ref(nt, def, "body") : -1;
  const int *st = body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", &n) : NULL;
  *els = -1;
  if (n != 1) return 0;
  int x = st[0];
  for (; x >= 0 && nt_kind(nt, x) == NK_IfNode; x = nt_ref(nt, x, "subsequent")) {
    int am = cond_arm_scope(c, mi, nt_ref(nt, x, "statements"));
    if (am < 0 || na == cap) return 0;
    arms[na] = am; preds[na++] = nt_ref(nt, x, "predicate");
  }
  if (x >= 0 && nt_kind(nt, x) == NK_ElseNode) *els = cond_arm_scope(c, mi, nt_ref(nt, x, "statements"));
  return na;
}
/* What a Method of mi says of its def (its arity, parameters, text or place), as f writes it for one method: for a
   dispatcher, whose own parameters are the compiler's, that of the def its tests pick where the Method is made */
enum { COND_ARMS_MAX = 16 };
typedef void (*DefFactFn)(Compiler *c, int mi, Buf *b, void *ud);
static void emit_def_fact(Compiler *c, int mi, DefFactFn f, void *ud, Buf *b) {
  int arms[COND_ARMS_MAX], preds[COND_ARMS_MAX], els, na = cond_dispatch_arms(c, mi, arms, preds, COND_ARMS_MAX, &els);
  if (na) buf_puts(b, "(");
  for (int k = 0; k < na; k++) {
    buf_puts(b, "(");
    emit_expr(c, preds[k], b);
    buf_puts(b, ") ? ");
    f(c, arms[k], b, ud);
    buf_puts(b, " : ");
  }
  f(c, na && els >= 0 ? els : mi, b, ud);
  if (na) buf_puts(b, ")");
}
/* Is a fact of mi's def one only the Method made at run time tells (emit_def_fact)? */
static int method_def_chosen(Compiler *c, int mi) {
  int arms[COND_ARMS_MAX], preds[COND_ARMS_MAX], els;
  return cond_dispatch_arms(c, mi, arms, preds, COND_ARMS_MAX, &els) > 0;
}

/* Which rule the #parameters of method mi's proc follow
   (sp_BoundMethod.proc_params): PROC_PARAMS_LIST for a Ruby body, the
   Method's own list; PROC_PARAMS_ARITY for none, the unnamed list of its
   arity; PROC_PARAMS_PLAIN where the bind site cannot tell which method
   the Method stands for, a plain proc's answer. A def or a define_method
   block has a Ruby body, and so has a builtin's wrapper that reaches one
   instead (cplan_bam_reopen_target). An accessor's wrapper (bam_accessor)
   and a method made of an accessor (attr_version) have none, nor a C
   extension's method (cext_arity), nor a method_missing Method
   (cplan_missing_guard: CRuby's calls method_missing, no body of its own),
   nor a builtin CRuby writes in C (builtin_method_params's C column; one
   the facts do not list is taken as C, as all but a few are). The record cannot tell for a wrapper that
   may reach a reopen's def or the builtin, until a run-time version of the
   method tells. */
static int method_proc_params(Compiler *c, int mi) {
  const char *own = NULL, *sym = mi >= 0 ? bam_builtin_sym(c, mi, NULL) : NULL;
  int in_c = 1, pn = mi >= 0 ? scope_params_node(c, mi) : -1, rd = cplan_bam_reopen_target(c, mi);
  if (mi < 0) return PROC_PARAMS_LIST;
  if (cplan_missing_guard(c, mi) >= 0) return PROC_PARAMS_ARITY;
  if (rd >= 0) return method_proc_params(c, rd);
  if (rd == -2) return PROC_PARAMS_PLAIN;
  if (scope_of_accessor(&c->scopes[mi]) || (pn >= 0 && nt_int(c->nt, pn, "cext_arity", -99) != -99)) return PROC_PARAMS_ARITY;
  if (!sym) return PROC_PARAMS_LIST;
  if (nt_int(c->nt, c->scopes[mi].def_node, "bam_accessor", 0)) return PROC_PARAMS_ARITY;
  bam_owner(c, mi, &own);
  builtin_method_params(own, sym, &in_c);
  return in_c ? PROC_PARAMS_ARITY : PROC_PARAMS_LIST;
}
/* The run time's name of rule pp, the argument of sp_bm_set_proc_params,
   or NULL for PROC_PARAMS_LIST, which a new Method has already */
static const char *proc_params_arg(int pp) {
  return pp == PROC_PARAMS_ARITY ? "SP_BM_PROC_PARAMS_ARITY" : pp == PROC_PARAMS_PLAIN ? "SP_BM_PROC_PARAMS_PLAIN" : NULL;
}

/* Push the entries v[0..n) onto the PolyArray _t<tr4>, as [kind, name], or
   [kind] for one with no name */
static void emit_method_params_pushes(const MethodParam *v, int n, int tr4, Buf *b) {
  for (int i = 0; i < n; i++) {
    int tp = ++g_tmp;
    buf_printf(b, " { sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                  " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", tp, tp, tp);
    emit_str_literal(b, v[i].kind);
    buf_puts(b, ")));");
    if (v[i].name) {
      buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", tp);
      emit_str_literal_n(b, v[i].name, v[i].len, 0);
      buf_puts(b, ")));");
    }
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_poly_array(_t%d)); }", tr4, tp);
  }
}

/* Push the #parameters entries of method mi onto the PolyArray _t<tr4>.
   Shared by Method#parameters and the reflection table
   (sp_refl_instance_method_parameters). */
void emit_scope_parameters_pushes(Compiler *c, int mi, int tr4, Buf *b) {
  MethodParam *v;
  int arms[COND_ARMS_MAX], preds[COND_ARMS_MAX], els, na = cond_dispatch_arms(c, mi, arms, preds, COND_ARMS_MAX, &els);
  for (int k = 0; k <= na; k++) {
    if (k < na) { buf_puts(b, " if ("); emit_expr(c, preds[k], b); buf_puts(b, ") {"); }
    int n = scope_method_params(c, k < na ? arms[k] : na && els >= 0 ? els : mi, &v);
    emit_method_params_pushes(v, n, tr4, b);
    free(v);
    if (k < na) buf_puts(b, " }\n else {");
  }
  for (int k = 0; k < na; k++) buf_puts(b, " }");
}

/* The def a method's #original_name and #source_location are of: the one a
   module's alias copies where dn is the def the alias was given
   (desugar_cond_include_aliases, ensure_module_alias_defs), else dn */
static int alias_src_def(const NodeTable *nt, int dn) {
  int src = (int)nt_int(nt, dn, "alias_src", 0) - 1;
  return src >= 0 ? src : dn;
}

/* The name method mi's def gives it, CRuby's #original_name; NULL where no
   def of the program names it: a define_method block (the copy an alias is
   names the method it copies), or a builtin's wrapper
   (desugar_builtin_method_obj), which stands for the builtin */
static const char *method_def_name(Compiler *c, int mi) {
  const NodeTable *nt = c->nt;
  int dn = c->scopes[mi].def_node;
  if (dn >= 0 && nt_kind(nt, dn) != NK_DefNode && c->scopes[mi].alias_of) return comp_scope_def_name(c, &c->scopes[mi]);
  if (dn < 0 || nt_kind(nt, dn) != NK_DefNode || bam_builtin_sym(c, mi, NULL)) return NULL;
  /* (a dispatcher's is its defs': an alias's names the method it was made of) */
  int arms[COND_ARMS_MAX], preds[COND_ARMS_MAX], els;
  if (cond_dispatch_arms(c, mi, arms, preds, COND_ARMS_MAX, &els) > 0 && c->scopes[arms[0]].def_node >= 0)
    dn = c->scopes[arms[0]].def_node;
  return comp_def_ruby_name(c, alias_src_def(nt, dn));
}

/* A class's name as a Method's rendering writes it */
static const char *method_desc_class_name(Compiler *c, int ci) {
  const char *rn = class_ruby_name(c, ci);
  return rn ? rn : c->classes[ci].name;
}

/* ...and as Class#inspect writes it: a keyword_init Struct class, or a subclass of one,
   carries `(keyword_init: true)` */
static const char *method_desc_inspect_name(Compiler *c, int ci) {
  const char *nm = method_desc_class_name(c, ci);
  if (!comp_class_kw_init(c, ci)) return nm;
  size_t n = strlen(nm) + 24;
  char *r = sp_xmalloc(n);
  snprintf(r, n, "%s(keyword_init: true)", nm);
  return r;
}

/* Has the owner class a newer method of the name the copy of an alias is a
   copy of (CRuby renders a class-side alias of a replaced body with the
   owner after the receiver's class) */
static int alias_orig_replaced(Compiler *c, const Scope *m, int owner, const char *orig) {
  int cur = orig ? cplan_method_target(c, -1, owner, orig, m->is_cmethod ? CT_CMETHOD : 0, NULL) : -1;
  return cur >= 0 && c->scopes[cur].def_node != m->def_node;
}

/* Format one Method#parameters entry as CRuby renders it in Method#inspect:
   `_`, `_=...`, `*`, `_:`, `_: ...`, `**`, `&` (or with its written name). */
typedef struct {
  const char *kind;
  const char *prefix;
  const char *suffix;
  const char *unnamed;
} ParamDescFmt;

static void emit_param_desc(Buf *d, const char *kind, size_t kl, const char *nm, int nl) {
  static const ParamDescFmt tbl[] = {
    { "req",     "",   "",      "_"      },
    { "opt",     "",   "=...",  "_=..."  },
    { "rest",    "*",  "",      "*"      },
    { "keyreq",  "",   ":",     "_:"     },
    { "key",     "",   ": ...", "_: ..." },
    { "keyrest", "**", "",      "**"     },
    { "block",   "&",  "",      "&"      },
  };
  for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
    if (strlen(tbl[i].kind) == kl && strncmp(kind, tbl[i].kind, kl) == 0) {
      if (nm) buf_printf(d, "%s%.*s%s", tbl[i].prefix, nl, nm, tbl[i].suffix);
      else buf_puts(d, tbl[i].unnamed);
      return;
    }
  }
}

/* "#<Method: Owner#name(a, b=..., *r, k:, o: ..., **kw, &blk)>" -- CRuby's
   Method#inspect rendering, built at compile time from the target scope and
   emitted as a C string literal; " file:line" is appended when positions
   were stamped (--line-map). The text grows with the parameter names, so it
   is built in a Buf: a fixed array cut it off, and wrote past its end once
   the names filled it.
   A bound Method of a module's copy names the receiver's class ahead of
   the module, as CRuby does: `C(V)#v` for an include's, `#<Class:C>(V)#v`
   for an extend's, the receiver's class being `from` (the class the maker
   searched, method_obj_from_class), else the class the copy is in. An
   alias node mn's Method made in a `class << self` is the singleton's,
   whatever it aliases: `C.vv(v)`, or `E(D).vv(v)` taken on a class below. */
static int method_source_pos(Compiler *c, int mi, const char **file, int *line);
/* The parts of a rendering only the run knows (sp_bm_expand_desc): a Class.new class named by no constant
   (SpinelAnon... in the text) writes its address, and so does the receiver of an object's singleton method
   (sgci, the synthesized singleton class that owns it): `#<Object:0x...>.sg(a)`. A leading \x01 marks
   the text. */
static char *method_desc_run_marks(Compiler *c, const char *text, int sgci) {
  Buf o; memset(&o, 0, sizeof o);
  const char *p = text;
  size_t pl = strlen("#<Method: ");
  if (sgci >= 0 && strncmp(text, "#<Method: ", pl) == 0) {
    const char *vn = class_ruby_name(c, sgci);
    size_t vl = vn ? strlen(vn) : 0;
    if (vn && strncmp(text + pl, vn, vl) == 0 && text[pl + vl] == '#') {
      buf_printf(&o, "#<Method: \x03%s\x04.", vn);
      p = text + pl + vl + 1;
    }
  }
  while (*p) {
    int ci = -1;
    if (!strncmp(p, "SpinelAnonClass", 15) && p[15] >= '0' && p[15] <= '9') {
      size_t k = 15;
      while (p[k] >= '0' && p[k] <= '9') k++;
      for (int i = 0; i < c->nclasses; i++)
        if (c->classes[i].name && strlen(c->classes[i].name) == k && !strncmp(c->classes[i].name, p, k)) { ci = i; break; }
      if (ci >= 0) { buf_printf(&o, "\x02%d;", ci); p += k; continue; }
    }
    buf_printf(&o, "%c", *p++);
  }
  char *r;
  if (o.p && (strchr(o.p, 2) || strchr(o.p, 3))) {
    size_t n = strlen(o.p);
    r = sp_xmalloc(n + 2);
    r[0] = 1; memcpy(r + 1, o.p, n + 1);
  }
  else r = sp_xstrdup(text);
  free(o.p);
  return r;
}
typedef struct { int mn, from; const char *sym; int unbound; } DescFact;
static void method_desc_fact(Compiler *c, int mi, Buf *b, void *ud);
/* The line of kernel.rb a public Kernel method CRuby 4.0.10 writes in Ruby is at, which its Method's rendering ends
   with (`<internal:kernel>:18`), or 0 */
static int kernel_rb_line(const char *name) {
  static const struct { const char *name; int line; } KRB[] = {
    { "class", 18 }, { "clone", 47 }, { "frozen?", 67 }, { "tap", 89 }, { "then", 121 }, { "yield_self", 121 },
    { "loop", 161 }, { "Float", 194 }, { "Integer", 287 } };
  for (size_t i = 0; i < sizeof KRB / sizeof KRB[0]; i++)
    if (sp_streq(name, KRB[i].name)) return KRB[i].line;
  return 0;
}
static void emit_method_desc_literal(Compiler *c, int mn, int mi, int from, const char *sym, int unbound, Buf *b) {
  DescFact x = { mn, from, sym, unbound };
  emit_def_fact(c, mi, method_desc_fact, &x, b);
}
static void method_desc_fact(Compiler *c, int mi, Buf *b, void *ud) {
  const DescFact *x = ud;
  int mn = x->mn, from = x->from, unbound = x->unbound;
  const char *sym = x->sym;
  Scope *m = &c->scopes[mi];
  /* a builtin's Method (a wrapper, desugar_builtin_method_obj) is the
     builtin's: its receiver's class with the owner after it where they
     differ (`SB(String)#upcase`; a super_method's has its owner alone,
     `String#concat`), and the builtin's list
     as CRuby writes a C method's (`_`, `*`), not the wrapper's own */
  const char *bsym = bam_builtin_sym(c, mi, NULL), *bown = NULL;
  /* Class#new on a class of the program (bam_class_new's wrapper): the
     class's singleton class with Class after it, `#<Class:K>(Class)#new(*)` */
  int ctor = bam_ctor_class(c, mi);
  if (ctor >= 0) {
    Buf d; memset(&d, 0, sizeof d);
    /* (a Struct's or a Data class's new and [] are its own singleton methods, which the class's making defines:
       `S.[](*)`) */
    const char *cs = nt_str(c->nt, m->def_node, "bam_sym");
    if ((c->classes[ctor].is_struct || c->classes[ctor].is_data) && cs) {
      if (unbound) buf_printf(&d, "#<UnboundMethod: #<Class:%s>#%s(*)>", method_desc_class_name(c, ctor), cs);
      else buf_printf(&d, "#<Method: %s.%s(*)>", method_desc_class_name(c, ctor), cs);
    }
    else if (unbound) buf_puts(&d, "#<UnboundMethod: Class#new(*)>");
    else buf_printf(&d, "#<Method: #<Class:%s>(Class)#new(*)>", method_desc_class_name(c, ctor));
    emit_str_literal(b, d.p);
    free(d.p);
    return;
  }
  if (bsym && m->def_node >= 0 && !nt_int(c->nt, m->def_node, "bam_accessor", 0) && cplan_bam_reopen_target(c, mi) == -1 &&
      (bam_owner(c, mi, &bown), bown)) {
    const char *rcn = NULL;
    int site = nt_int(c->nt, m->def_node, "bam_site", 0) - 1;
    int sr = site >= 0 ? nt_ref(c->nt, site, "receiver") : -1;
    TyKind srt = sr >= 0 ? repr_as_ty(c, sr) : TY_UNKNOWN;
    char first[64] = "";
    /* (a bind's: the class of the object it binds, `SB(String)#concat`) */
    if (from >= 0 && from < c->nclasses && !unbound && !comp_class_is_module(c, &c->classes[from]))
      rcn = method_desc_class_name(c, from);
    else if (ty_is_object(srt) && ty_object_class(srt) >= 0) rcn = method_desc_class_name(c, ty_object_class(srt));
    else {
      const char *bc = nt_str(c->nt, m->def_node, "bam_classes");
      if (bc) { size_t k = strcspn(bc, " "); if (k < sizeof first) { memcpy(first, bc, k); first[k] = 0; rcn = first; } }
    }
    Buf d; memset(&d, 0, sizeof d);
    buf_printf(&d, "#<%s: ", unbound ? "UnboundMethod" : "Method");
    if (rcn && strcmp(rcn, bown) != 0 && !unbound && !nt_int(c->nt, m->def_node, "bam_super", 0)) buf_printf(&d, "%s(%s)", rcn, bown);
    else buf_puts(&d, bown);
    buf_printf(&d, "#%s(", sym ? sym : bsym);
    MethodParam *v;
    int n = scope_method_params(c, mi, &v);
    for (int i = 0; i < n; i++) {
      if (i) buf_puts(&d, ", ");
      emit_param_desc(&d, v[i].kind, strlen(v[i].kind), v[i].name, (int)v[i].len);
    }
    free(v);
    buf_puts(&d, ")");
    /* (a private builtin CRuby writes in Ruby: its location, builtin_private_method) */
    const BuiltinPrivMethod *pv = !builtin_method_params(bown, bsym, NULL) ? builtin_private_method(bown, bsym) : NULL;
    if (pv && pv->loc && sp_streq(pv->owner, bown)) buf_printf(&d, " %s", pv->loc);
    /* (and a public Kernel method CRuby 4.0.10 writes in Ruby, kernel.rb: its location too) */
    else if (sp_streq(bown, "Kernel")) {
      int line = kernel_rb_line(sym ? sym : bsym);
      if (line) buf_printf(&d, " <internal:kernel>:%d", line);
    }
    buf_puts(&d, ">");
    emit_str_literal(b, d.p);
    free(d.p);
    return;
  }
  /* a method_missing Method's: its receiver's class, `(*)`, no position */
  if (cplan_missing_guard(c, mi) >= 0) {
    Buf d; memset(&d, 0, sizeof d);
    buf_printf(&d, "#<%s: %s#%s(*)>", unbound ? "UnboundMethod" : "Method", method_desc_class_name(c, m->class_id), sym);
    emit_str_literal(b, d.p);
    free(d.p);
    return;
  }
  const char *ow = "Object"; char sep = '#';
  int om = m->origin_module_ci - 1, owci = om >= 0 ? om : m->class_id, rc = from >= 0 ? from : m->class_id;
  /* an alias of an inherited def is a method of its own class made of the
     def, whose owner (as CRuby renders it) is the def's class */
  int ali = 0;
  if (om < 0 && m->alias_of) {
    int os = comp_def_oldest(c, m->def_node);
    if (os >= 0 && c->scopes[os].class_id >= 0) { owci = c->scopes[os].class_id; ali = 1; }
  }
  int asg = 0, ah = mn >= 0 && !unbound ? method_obj_alias_owner(c, mn, &asg) : -1;
  const char *bo = NULL;
  if (cplan_arm_text_else(c, mi)) (void)cplan_arm_builtin(c, mi, &bo, NULL);
  /* a builtin's __bam_ wrapper is a top-level def: its class_id is -1, and
     the owner the Method renders is the one it stands for (bam_owner) */
  int bam = 0;
  if (owci < 0) {
    const char *bn = NULL;
    int boci = bam_owner(c, mi, &bn);
    if (boci >= 0) { owci = boci; ow = method_desc_class_name(c, boci); }
    else if (bn) ow = bn;
    bam = bam_builtin_sym(c, mi, NULL) != NULL;
  }
  /* (an accessor's wrapper: the class of the object its site captures on, `K(M)#x`) */
  if (rc < 0 && bam && nt_int(c->nt, m->def_node, "bam_accessor", 0)) {
    int site = (int)nt_int(c->nt, m->def_node, "bam_site", 0) - 1, sr = site >= 0 ? nt_ref(c->nt, site, "receiver") : -1;
    TyKind srt = sr >= 0 ? repr_as_ty(c, sr) : TY_UNKNOWN;
    if (ty_is_object(srt)) rc = ty_object_class(srt);
  }
  if (owci >= 0) {
    ow = method_desc_class_name(c, owci);
    if (m->is_cmethod && om < 0) sep = '.';
  }
  Buf d; memset(&d, 0, sizeof d);
  const char *nm = sym ? sym : (m->name ? m->name : "?"), *orig = method_def_name(c, mi);
  buf_printf(&d, "#<%s: ", unbound ? "UnboundMethod" : "Method");
  if (ah >= 0 && asg) {
    sep = '.';
    buf_puts(&d, method_desc_class_name(c, rc >= 0 ? rc : ah));
    /* (an alias of a class method the owner has replaced names the owner after the receiver's class) */
    if (ali && rc >= 0 && rc != owci && alias_orig_replaced(c, m, owci, orig)) buf_printf(&d, "(%s)", ow);
    else if (rc >= 0 && rc != ah) buf_printf(&d, "(%s)", method_desc_class_name(c, ah));
  }
  /* (an UnboundMethod of a singleton method is the singleton class's: `#<Class:M>#ms`) */
  else if (unbound && sep == '.' && !bo) { buf_printf(&d, "#<Class:%s>", ow); sep = '#'; }
  /* (Kernel's text a version entry's else arm runs, cplan_arm_text_else: the builtin's Method, its owner after the
     receiver's class) */
  else if (bo && !unbound && rc >= 0) buf_printf(&d, "%s(%s)", method_desc_class_name(c, rc), bo);
  else if (bo) buf_puts(&d, bo);
  else if (om >= 0 && !unbound && rc >= 0)
    buf_printf(&d, m->is_cmethod ? "#<Class:%s>(%s)" : "%s(%s)", method_desc_inspect_name(c, rc), ow);
  /* ...and a bound Method of an alias's copy names the receiver's class ahead of the def's */
  else if (ali && !unbound && rc >= 0 && rc != owci && (!m->is_cmethod || alias_orig_replaced(c, m, owci, orig)))
    buf_printf(&d, "%s(%s)", method_desc_inspect_name(c, rc), ow);
  /* ...and so does a bound Method of a def its receiver's class inherits (`K(B)#x`; a class method's `K(B).x`) */
  else if (!unbound && rc >= 0 && owci >= 0 && rc != owci && is_descendant(c, rc, owci))
    buf_printf(&d, "%s(%s)", method_desc_inspect_name(c, rc), ow);
  /* ...as does one bound to a subclass instance of the owner its wrapper
     stands for (`S(String)`; the receiver's own class alone when it is the
     owner's) */
  else if (bam && !unbound && rc >= 0 && (owci < 0 || rc != owci))
    buf_printf(&d, "%s(%s)", method_desc_inspect_name(c, rc), ow);
  else buf_puts(&d, owci >= 0 ? method_desc_inspect_name(c, owci) : ow);
  buf_printf(&d, "%c%s", sep, nm);
  /* a Method named apart from its def (an alias's) writes the def's name
     after its own, `C#bar(foo)(...)`, as CRuby does */
  if (orig && strcmp(orig, nm) != 0) buf_printf(&d, "(%s)", orig);
  buf_puts(&d, "(");
  /* a builtin's wrapper's parameters are call plumbing (__bam_r and what
     the sites pass): CRuby writes a C method's as `()`, `(*)`, or one `_`
     a parameter for a fixed count, by the arity the fact resolved
     (bam_arity, method_scope_arity) */
  if (bam) {
    int ba;
    if (!method_scope_arity(c, mi, &ba) || ba < 0) buf_puts(&d, "*");
    else for (int i = 0; i < ba; i++) buf_printf(&d, "%s_", i ? ", " : "");
  }
  else
  for (int i = 0, native = nt_int(c->nt, m->def_node, "bam_native", 0); i < m->nparams; i++) {
    if (!m->pnames[i]) continue;
    if (i) buf_puts(&d, ", ");
    /* a method made of an accessor: its parameter has no name (`x=(_)`) */
    if (native || scope_of_accessor(m)) { buf_puts(&d, "_"); continue; }
    /* the name the program wrote, not the slot a rename gave a define_method's block parameter */
    const LocalVar *plv = scope_local(m, m->pnames[i]);
    const char *wn = plv ? lv_wname(plv) : m->pnames[i];
    if (i == m->rest_idx) buf_printf(&d, "*%s", wn);
    else if (i == m->kwrest_idx) buf_printf(&d, "**%s", wn);
    else if (callee_param_is_declared_kwarg(c, m, m->pnames[i]))
      buf_printf(&d, m->pdefault[i] >= 0 ? "%s: ..." : "%s:", wn);
    else if (m->pdefault[i] >= 0) buf_printf(&d, "%s=...", wn);
    else buf_puts(&d, wn);
  }
  /* the block parameter, last, as CRuby renders it (`&blk`; `&` anonymous);
     not the one a proc-form clone, a builtin's wrapper or a super's block forwarding takes, which the
     program never wrote */
  if (m->blk_param && !bam && !sp_streq(m->blk_param, "__pf_blk") && !sp_streq(m->blk_param, "__bam_b") &&
      !sp_streq(m->blk_param, "__sblk__")) {
    const LocalVar *blv = m->blk_param[0] ? scope_local(m, m->blk_param) : NULL;
    buf_printf(&d, "%s&%s", m->nparams ? ", " : "", (blv ? lv_wname(blv) : m->blk_param));
  }
  buf_puts(&d, ")");
  int ln = bo ? 0 : scope_def_line(c, m);
  const char *lf = scope_def_file(c, m);
  /* (an accessor's wrapper stands at its attr_* call, as its #source_location does) */
  if (!bo && nt_int(c->nt, m->def_node, "bam_accessor", 0) && method_source_pos(c, mi, &lf, &ln) <= 0) ln = 0;
  /* (a Struct member alias's def keeps the alias statement's position, which #source_location does not give) */
  if (!bo && nt_int(c->nt, m->def_node, "member_alias", 0)) ln = 0;
  char mapped[SP_OUT_PATH_MAX];
  if (ln > 0) buf_printf(&d, " %s:%d", codegen_out_path(lf, mapped, sizeof mapped), ln);
  buf_puts(&d, ">");
  char *marked = method_desc_run_marks(c, d.p, !unbound && om < 0 && owci >= 0 && c->classes[owci].is_singleton_of ? owci : -1);
  emit_str_literal(b, marked);
  free(marked);
  free(d.p);
}

/* Method#parameters of method mi as sp_BoundMethod.params carries it: a C
   string literal of "kind[:name]" entries separated by spaces */
static char *method_params_str(Compiler *c, int mi) {
  MethodParam *v;
  int n = scope_method_params(c, mi, &v);
  Buf d; memset(&d, 0, sizeof d);
  for (int i = 0; i < n; i++) {
    buf_printf(&d, "%s%s", i ? " " : "", v[i].kind);
    if (v[i].name) buf_printf(&d, ":%.*s", (int)v[i].len, v[i].name);
  }
  free(v);
  return d.p;
}
/* The global read (or its keyed read) whose Proc method mi runs as its body, where mi is a
   define_method of a Proc value (dmp_runtime_proc); -1 for any other */
int scope_dmp_gread(Compiler *c, int mi) {
  if (mi < 0 || mi >= c->nscopes) return -1;
  const NodeTable *nt = c->nt;
  /* (its body is the one statement `__ie_bind($g, self).call(...)`) */
  int bd = c->scopes[mi].body;
  if (bd >= 0 && nt_kind(nt, bd) == NK_BeginNode) bd = nt_ref(nt, bd, "statements");
  int n = 0; const int *st = bd >= 0 && nt_kind(nt, bd) == NK_StatementsNode ? nt_arr(nt, bd, "body", &n) : NULL;
  if (n != 1 || nt_kind(nt, st[0]) != NK_CallNode) return -1;
  int ib = nt_ref(nt, st[0], "receiver");
  if (ib < 0 || nt_kind(nt, ib) != NK_CallNode || nt_ref(nt, ib, "receiver") >= 0 ||
      !nt_name_is(nt, ib, SYM_U_IE_BIND)) return -1;
  int an = 0; const int *av = nt_call_args(nt, ib, &an);
  if (an != 2) return -1;
  if (nt_kind(nt, av[0]) == NK_GlobalVariableReadNode) return av[0];
  /* (a name an unrolled loop gave keys the global: `$g[:name]`) */
  int kn = 0; const int *kv = nt_kind(nt, av[0]) == NK_CallNode ? nt_call_args(nt, av[0], &kn) : NULL;
  int kr = kv ? nt_ref(nt, av[0], "receiver") : -1;
  return kn == 1 && kr >= 0 && nt_kind(nt, kr) == NK_GlobalVariableReadNode &&
         (nt_kind(nt, kv[0]) == NK_SymbolNode || nt_kind(nt, kv[0]) == NK_StringNode) ? av[0] : -1;
}
/* That Proc, as an sp_Proc * */
void emit_dmp_proc(Compiler *c, int g, Buf *b) {
  if (repr_as_ty(c, g) == TY_PROC && repr_of(c, g).kind != RK_BOXED) emit_expr(c, g, b);
  else { buf_puts(b, "sp_poly_to_proc("); emit_boxed(c, g, b); buf_puts(b, ")"); }
}
/* `, (sp_int)<arity>` of method mi for a Method's maker: -1 where none is
   known, the Proc's as a lambda for a define_method of a Proc value */
static void scope_arity_fact(Compiler *c, int mi, Buf *b, void *ud) {
  int ar, g = scope_dmp_gread(c, mi);
  (void)ud;
  if (g >= 0) { buf_puts(b, "sp_proc_lambda_arity("); emit_dmp_proc(c, g, b); buf_puts(b, ")"); }
  else if (method_scope_arity(c, mi, &ar)) buf_printf(b, "(sp_int)%d", ar);
  else buf_puts(b, "(sp_int)-1");
}
static void emit_scope_arity_arg(Compiler *c, int mi, Buf *b) {
  buf_puts(b, ", ");
  emit_def_fact(c, mi, scope_arity_fact, NULL, b);
}
static void method_params_fact(Compiler *c, int mi, Buf *b, void *ud) {
  (void)ud;
  int g = scope_dmp_gread(c, mi);
  if (g >= 0) { buf_puts(b, "sp_proc_lambda_params_text("); emit_dmp_proc(c, g, b); buf_puts(b, ")"); return; }
  char *p = method_params_str(c, mi);
  emit_str_literal(b, p ? p : "");
  free(p);
}
static void emit_method_params_literal(Compiler *c, int mi, Buf *b) { emit_def_fact(c, mi, method_params_fact, NULL, b); }

/* The builtin classes a boxed receiver's Method reads its arity and
   parameters by, and the test of each on the receiver _t<n> (twice) */
static const char *const BAM_RECV_CLS[] = {
  "String", "Array", "Hash", "Integer", "Float", "Symbol", "Range", "TrueClass", "FalseClass", "NilClass", NULL
};
static const char *const BAM_RECV_TST[] = {
  "sp_rbval_is_string(_t%d)",
  "_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)",
  "_t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id)",
  "_t%d.tag == SP_TAG_INT && _t%d.tag == SP_TAG_INT",
  "_t%d.tag == SP_TAG_FLT && _t%d.tag == SP_TAG_FLT",
  "_t%d.tag == SP_TAG_SYM && _t%d.tag == SP_TAG_SYM",
  "_t%d.tag == SP_TAG_OBJ && sp_poly_is_range_kind(_t%d.cls_id)",
  "_t%d.tag == SP_TAG_BOOL && _t%d.v.b",
  "_t%d.tag == SP_TAG_BOOL && !_t%d.v.b",
  "_t%d.tag == SP_TAG_NIL" };
/* BAM_RECV_TST[q] on _t<tv>, for a Method of sym: a builtin subclass instance whose class has its own sym
   (comp_bsub_own_classes) is boxed as its builtin, and passes the builtin's test; it is left to its class's arm */
static void emit_bam_recv_tst(Compiler *c, int q, int tv, const char *sym, Buf *b) {
  int n = 0;
  const int *ks = q <= 2 || q == 6 ? comp_bsub_own_classes(c, sym, &n) : NULL;
  if (!n) { buf_printf(b, BAM_RECV_TST[q], tv, tv); return; }
  buf_puts(b, "("); buf_printf(b, BAM_RECV_TST[q], tv, tv);
  buf_printf(b, ") && !({ int _bk = sp_bsub_cls_of(_t%d); ", tv);
  for (int i = 0; i < n; i++) buf_printf(b, "%s_bk == %d", i ? " || " : "", ks[i]);
  buf_puts(b, "; })");
}
/* The test that _t<tv> is an instance of class k: a builtin subclass's instance is boxed as its builtin, its class
   the scan's */
static void emit_bam_cls_test(Compiler *c, int tv, int k, Buf *b) {
  if (k >= 0 && k < c->nclasses && c->classes[k].ary_root > 0) buf_printf(b, "(sp_bsub_cls_of(_t%d) == %d)", tv, k);
  else buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)", tv, tv, k);
}
/* What emit_priv_recv_arms answers of a private builtin's Method */
enum { PRA_ARITY, PRA_PARAMS, PRA_DESC, PRA_OWNER };
static int emit_priv_recv_arms(Compiler *c, int site, const char *sym, int what, int tbr, Buf *b);

/* The test of the cells an arm of a version entry runs under: the tests
   cplan_method_arms gives it (an arm of an arm: both), `&&`-joined. Each
   is a condition (emit_cond), a C truth value: a cell no reachable
   statement writes (a prepend in a method an application never runs) is
   boxed, and its `== 1` emitted as a value is a boxed answer, which the
   `?:` the arms are chained by cannot test. */
void emit_arm_cells_test(Compiler *c, const int *t, Buf *b) {
  for (int k = 0, first = 1; k < 2; k++)
    if (t[k] >= 0) { if (!first) buf_puts(b, " && "); emit_cond(c, t[k], b); first = 0; }
}

/* The value one class's arm stands for, as f writes it for a method mi (-1:
   none, the wrapper's own). Where the capture finds an entry (a version
   only the run time picks) it is the entry's arms in order, each under the
   test of its cells (cplan_method_arms), as the Method of one class's
   receiver is made. */
typedef void (*ArmValueFn)(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud);
static void emit_arm_value(Compiler *c, int mn, const CplanClassArm *a, ArmValueFn f, void *ud, Buf *b) {
  if (a->kind != CP_CARM_ENTRY) { f(c, a, a->kind == CP_CARM_METHOD ? a->mi : -1, b, ud); return; }
  int to[2 * (VER_MAX_ARMS + 1)], tests[4 * (VER_MAX_ARMS + 1)], n = cplan_method_arms(c, a->mi, mn, to, tests);
  buf_puts(b, "(");
  for (int i = 0; i < n; i++) {
    const int *t = &tests[2 * i];
    if (t[0] < 0 && t[1] < 0) { f(c, a, to[i] == CPLAN_ARM_NONE ? -1 : to[i], b, ud); n = -1; break; }
    buf_puts(b, "(");
    emit_arm_cells_test(c, t, b);
    buf_puts(b, ") ? ");
    f(c, a, to[i] == CPLAN_ARM_NONE ? -1 : to[i], b, ud);
    buf_puts(b, " : ");
  }
  if (n >= 0) f(c, a, -1, b, ud);
  buf_puts(b, ")");
}

static void arm_params_fn(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  (void)a;
  if (method_def_chosen(c, mi)) { emit_method_params_literal(c, mi, b); return; }
  char *kp = mi >= 0 ? method_params_str(c, mi) : NULL;
  emit_str_literal(b, mi >= 0 ? (kp ? kp : "") : (const char *)ud);
  free(kp);
}
static void arm_arity_fn(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  int ar;
  (void)a;
  if (method_def_chosen(c, mi)) { emit_def_fact(c, mi, scope_arity_fact, NULL, b); return; }
  if (scope_dmp_gread(c, mi) >= 0) { buf_puts(b, "sp_proc_lambda_arity("); emit_dmp_proc(c, scope_dmp_gread(c, mi), b); buf_puts(b, ")"); return; }
  buf_printf(b, "(sp_int)%d", mi >= 0 && method_scope_arity(c, mi, &ar) ? ar : (int)(intptr_t)ud);
}
/* The classes that may answer sym as a class method, the ones a boxed capture's class side asks its site about: the
   candidates the name's memo keeps (comp_cmethod_candidates), found once per name and not per capture. `new` is each
   class's own (cplan_user_new), so every class is asked: NULL with *n the class count. */
static const PolyCand *wrapper_cmethod_classes(Compiler *c, const char *sym, int *n) {
  if (is_new_name(sym)) { *n = c->nclasses; return NULL; }
  return comp_cmethod_candidates(c, sym, n);
}
/* `test ? rendering : ` for each class whose class method sym a boxed capture's wrapper may hold (`k.method(:read)` on
   a Class value _t<tbr>), as the capture's source arm (emit_capture_source) names the method; its parameters and arity
   are emit_class_recv_arms's */
static void emit_wrapper_cmethod_desc(Compiler *c, int site, const char *sym, int tbr, int unbound, Buf *b) {
  if (site < 0 || !sym) return;
  int nk;
  const PolyCand *ks = wrapper_cmethod_classes(c, sym, &nk);
  for (int i = 0; i < nk; i++) {
    int k = ks ? ks[i].cls : i, cm = cplan_cmethod_target(c, site, k, sym, CT_CAPTURE);
    if (cm < 0) continue;
    buf_printf(b, "(_t%d.tag == SP_TAG_CLASS && _t%d.cls_id == %d) ? ", tbr, tbr, k);
    emit_method_desc_literal(c, -1, cm, k, sym, unbound, b);
    buf_puts(b, " : ");
  }
}

/* Class's or Module's own method sym as its Method answers: the arity, -2 for none the facts have, and the parameter
   list into ps. CRuby writes each in C, so its accepted counts tell both: unnamed ones, or a rest. */
static int class_own_builtin_arity(int mod, const char *sym, Buf *ps) {
  const SpAritySpec *r = builtin_arity_spec_find(mod ? "Module" : "Class", sym, 0, 0);
  if (!r) return -2;
  int n = r->min == r->max && r->min >= 0 ? r->min : -1;
  buf_puts(ps, n < 0 ? "rest" : "");
  for (int i = 0; i < n; i++) buf_puts(ps, i ? " req" : "req");
  return n;
}
/* The arms a class value in _t<tbr> takes of a boxed receiver's Method of sym made at node site, for its parameters or,
   with params 0, its arity: each class of the program with a class method of the name by that method's, any other by
   Class's own. fb is what the wrapper answers. */
static void emit_class_recv_arms(Compiler *c, int site, const char *sym, int tbr, int params, void *fb, Buf *b) {
  if (site < 0) return;
  int n = 0, ar[2];
  const PolyCand *cs = comp_cmethod_candidates_at(c, site, sym, &n);
  Buf ps[2]; memset(ps, 0, sizeof ps);
  for (int i = 0; i < 2; i++) ar[i] = class_own_builtin_arity(i, sym, &ps[i]);
  char tn[24], key[64];
  snprintf(tn, sizeof tn, "_t%d", tbr);
  class_value_key(c, -1, tn, key, sizeof key);
  for (int i = 0; i < n; i++) {
    MethodLookup ml = { .def_class = -1 };
    int k = cs[i].cls, m = comp_class_is_module(c, &c->classes[k]), mi = cplan_method_target(c, site, k, sym, CT_CMETHOD | CT_CAPTURE, &ml);
    if (mi < 0) continue;
    CplanClassArm a = { .kind = ml.kind == ML_ENTRY ? CP_CARM_ENTRY : CP_CARM_METHOD, .mi = mi, .cls = k };
    void *none = ar[m] < -1 ? fb : params ? (void *)(ps[m].p ? ps[m].p : "") : (void *)(intptr_t)ar[m];
    buf_printf(b, "(_t%d.tag == SP_TAG_CLASS && %s == %d) ? ", tbr, key, k);
    emit_arm_value(c, site, &a, params ? arm_params_fn : arm_arity_fn, none, b);
    buf_puts(b, " : ");
  }
  if (ar[0] >= -1) {
    buf_printf(b, "_t%d.tag == SP_TAG_CLASS ? ", tbr);
    if (params) emit_str_literal(b, ps[0].p ? ps[0].p : "");
    else buf_printf(b, "%d", ar[0]);
    buf_puts(b, " : ");
  }
  else if (params) {   /* (one of Kernel's, hash) */
    const char *own = builtin_method_owner("Class", sym), *kp = own ? builtin_method_params(own, sym, NULL) : NULL;
    if (kp) { buf_printf(b, "_t%d.tag == SP_TAG_CLASS ? ", tbr); emit_str_literal(b, kp); buf_puts(b, " : "); }
  }
  free(ps[0].p); free(ps[1].p);
}
static const char *poly_owner_of(const char *cls, const char *sym);
/* Does wrapper mi take an Integer that may be nil (bam_int_nil), and is its method on nil the builtin's? Then nil's
   facts of it: the owner, the arity and the parameter list. Every other fact of the wrapper is Integer's. */
static int int_nil_wrapper(Compiler *c, int mi) {
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1;
  return dn >= 0 && nt_int(c->nt, dn, "bam_int_nil", 0);
}
static int int_nil_facts(Compiler *c, int mi, const char *sym, const char **own, int *ar, Buf *ps) {
  if (!sym || !int_nil_wrapper(c, mi)) return 0;
  int site = (int)nt_int(c->nt, c->scopes[mi].def_node, "bam_site", 0) - 1;
  if (site < 0 || cplan_builtin_reopen_def(c, site, "NilClass", sym, NULL) != -1) return 0;
  *own = poly_owner_of("NilClass", sym);
  if (!*own && is_object_method_name(sym)) *own = "Kernel";   /* (<=>, which no owner row lists) */
  if (!*own) return 0;
  int mn = -1, mx = -1;
  const char *le = NULL, *he = NULL;
  builtin_class_arity_spec(sp_streq(*own, "NilClass") ? "NilClass" : "Object", sym, &mn, &mx, &le, &he);
  if (mn < 0) builtin_recv_arity_span(sym, &mn, &mx);
  *ar = mn >= 0 && mn == mx ? mn : -1;
  const char *kp = builtin_method_params(*own, sym, NULL);   /* (clone's `key:freeze`) */
  if (kp && *ar == 0 && !strncmp(kp, "key:", 4)) *ar = -1;
  if (!ps) return 1;
  if (kp) { buf_puts(ps, kp); return 1; }
  if (*ar < 0) buf_puts(ps, "rest");
  for (int i = 0; i < *ar; i++) buf_puts(ps, i ? " req" : "req");
  return 1;
}
/* The bind's test of such a receiver _t<tv>: nil has no method of a name only Integer answers, CRuby's NameError where
   the Method is made. */
static void emit_int_nil_capture_guard(Compiler *c, int id, int mi, const char *sym, int tv, Buf *b) {
  if (!sym || !int_nil_wrapper(c, mi) || poly_owner_of("NilClass", sym) || is_object_method_name(sym) ||
      cplan_builtin_reopen_def(c, id, "NilClass", sym, NULL) != -1 || call_target(c, id, -1, sym, CT_TOP | CT_CAPTURE, NULL) >= 0) return;
  buf_printf(b, "if (_t%d.tag == SP_TAG_NIL) sp_raise_cls(\"NameError\", sp_nomethod_class_msg(", tv);
  emit_str_literal(b, sym);
  buf_printf(b, ", _t%d)); ", tv);
}
/* Method#parameters of a boxed receiver's wrapper mi (bam_poly_wrapper) for method
   sym, by the class the receiver _t<tbr> has at run time, as its arity is
   read: a program class's def of sym, its accessor's list (a reader's
   none, a writer's one unnamed), or a builtin's list the facts have. The
   wrapper's own list, its receiver and a rest, is the call's plumbing; it
   answers only for a class none of these tells. */
static void emit_method_params_by_recv(Compiler *c, int mi, const char *sym, int tbr, Buf *b) {
  char *fallback = method_params_str(c, mi);
  const char *fb = fallback ? fallback : "";
  int dn = c->scopes[mi].def_node, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
  buf_puts(b, "(");
  const char *nown;
  int nar;
  Buf nps = {0};
  if (int_nil_facts(c, mi, sym, &nown, &nar, &nps)) {
    buf_printf(b, "_t%d.tag == SP_TAG_NIL ? ", tbr);
    emit_str_literal(b, nps.p ? nps.p : "");
    buf_puts(b, " : ");
  }
  free(nps.p);
  for (int q = 0; BAM_RECV_CLS[q]; q++) {
    /* (a program's reopening the class reaches answers for it, as the plan
       tells where the Method is made: its list is the wrapper's, fb) */
    const char *own = builtin_method_owner(BAM_RECV_CLS[q], sym);
    if (cplan_builtin_reopen_def(c, site, BAM_RECV_CLS[q], sym, own) != -1) continue;
    const char *bp = builtin_method_params(own ? own : BAM_RECV_CLS[q], sym, NULL);
    if (!bp || sp_streq(bp, fb)) continue;
    buf_puts(b, "("); emit_bam_recv_tst(c, q, tbr, sym, b); buf_puts(b, ") ? ");
    emit_str_literal(b, bp);
    buf_puts(b, " : ");
  }
  emit_priv_recv_arms(c, site, sym, PRA_PARAMS, tbr, b);
  emit_class_recv_arms(c, site, sym, tbr, 1, (void *)fb, b);
  int na;
  CplanClassArm *arms = cplan_capture_class_arms(c, site, sym, &na);
  for (int i = 0; i < na; i++) {
    /* (an arm that is the wrapper's own list says nothing: the fallback) */
    if (arms[i].kind != CP_CARM_ENTRY && !(arms[i].kind == CP_CARM_METHOD && method_def_chosen(c, arms[i].mi))) {
      char *kp = arms[i].kind == CP_CARM_METHOD ? method_params_str(c, arms[i].mi) : NULL;
      const char *p = arms[i].kind == CP_CARM_METHOD ? (kp ? kp : "") : arms[i].kind == CP_CARM_READER ? "" : "req";
      if (!sp_streq(p, fb)) {
        emit_bam_cls_test(c, tbr, arms[i].cls, b); buf_puts(b, " ? ");
        emit_str_literal(b, p);
        buf_puts(b, " : ");
      }
      free(kp);
      continue;
    }
    emit_bam_cls_test(c, tbr, arms[i].cls, b); buf_puts(b, " ? ");
    emit_arm_value(c, site, &arms[i], arm_params_fn, (void *)fb, b);
    buf_puts(b, " : ");
  }
  free(arms);
  /* a program class that takes sym from Enumerable, with no def of its own: CRuby's C method, whose list follows
     its arity (as method_params_of answers a Method made on such a class directly) */
  int ea;
  if (builtin_enumerable_arity(sym, &ea)) {
    Buf ep; memset(&ep, 0, sizeof ep);
    for (int i = 0; i < (ea < 0 ? -ea - 1 : ea); i++) buf_puts(&ep, i ? " req" : "req");
    if (ea < 0) buf_puts(&ep, ea < -1 ? " rest" : "rest");
    const char *el = ep.p ? ep.p : "";
    if (!sp_streq(el, fb))
      for (int k = 0; k < c->nclasses; k++) {
        if (!c->classes[k].instantiated || !an_class_includes_enumerable(c, k) ||
            cplan_has_method(c, -1, k, sym, 0)) continue;
        emit_bam_cls_test(c, tbr, k, b); buf_puts(b, " ? ");
        emit_str_literal(b, el);
        buf_puts(b, " : ");
      }
    free(ep.p);
  }
  emit_str_literal(b, fb);
  buf_puts(b, ")");
  free(fallback);
}

/* Method#owner of method mi as node mn makes the Method, the class value
   (cplan_method_owner); Object at the top level. A builtin's wrapper whose
   defining class or module no fact names stamps none, which a read of a
   local refuses (method_recv_owner_unknown). */
/* Does emit_method_owner_class stamp no owner for method mi: a builtin's wrapper no fact names the owner of? */
static int method_owner_unstamped(Compiler *c, int mn, int mi, int unbound) {
  const char *bn;
  int sg, ci = cplan_method_owner(c, mn, mi, unbound, &sg, &bn);
  return ci < 0 && !bn && bam_builtin_sym(c, mi, NULL);
}
static void emit_method_owner_class(Compiler *c, int mn, int mi, int unbound, Buf *b) {
  const char *bn;
  int sg, ci = cplan_method_owner(c, mn, mi, unbound, &sg, &bn);
  if (ci < 0 && !bn && bam_builtin_sym(c, mi, NULL)) buf_puts(b, "SP_CLASS_NIL");
  /* (a class a def in the reopened Class or Module prints: by its id, as a boxed one's inspect finds that def) */
  else if (bn && (comp_core_class(c, CORE_CLASS_REOPEN) >= 0 || module_reopen_class(c) >= 0) && cv_builtin_class_index(c, bn) < 0 && builtin_class_val_id(bn) < -1)
    buf_printf(b, "((sp_Class){%d, NULL})", builtin_class_val_id(bn));
  else if (bn || ci < 0) emit_builtin_class_value(c, bn ? bn : "Object", b);
  else if (sg) buf_printf(b, "((sp_Class){sp_sclass_id(%d), NULL})", ci);
  else buf_printf(b, "((sp_Class){%d, NULL})", ci);
}

/* The skip of builtin_method_class_canon_map: the program's reopening of
   cls may answer the name ahead of the builtin's method. */
typedef struct { Compiler *c; const char *name; } BmReopenSkip_;
static int bm_reopen_skip(void *ud, const char *cls) {
  BmReopenSkip_ *s = ud;
  return elab_reopen_answers(s->c, cls, s->name);
}
/* register_attr_versions accepts a 255-byte base, plus a writer
   suffix. Allow space for the owner and the class-side marker. */
enum { METHOD_IDENT_CAP = 256 + 64 };
/* An inherited alias has its own scope but still names the original
   declaration's slot. A synthesized member may have no declaration. */
static int accessor_declaration_class(Compiler *c, int mi) {
  int node = mi >= 0 ? c->scopes[mi].accessor_of - 1 : -1;
  return node >= 0 ? c->node_cbody[node] : -1;
}
/* A wrapper's address identifies its declaration, which determines
   source_location. Repeated accessors for the same slot instead compare
   by defining class and original reader or writer name, just as builtin
   wrappers share the identity of their underlying method. */
static const char *method_wrapper_ident(Compiler *c, int mn, int mi, int unbound, char *buf, size_t n) {
  const char *bn, *sym = mi >= 0 ? bam_builtin_sym(c, mi, NULL) : NULL;
  const Scope *m = mi >= 0 ? &c->scopes[mi] : NULL;
  if (m && (scope_of_accessor(m) || (sym && nt_int(c->nt, m->def_node, "bam_accessor", 0)))) {
    /* A fixed lookup can use a builtin wrapper where an alias has a
       synthesized scope. Both denote the same declared slot. */
    int home = accessor_declaration_class(c, mi);
    if (home < 0) home = sym ? bam_owner(c, mi, &bn) : m->class_id;
    const char *name = sym ? sym : nt_str(c->nt, m->def_node, "name");
    if (home >= 0 && name && (size_t)snprintf(buf, n, "@attr%d.%d#%s", home, m->is_cmethod, name) < n) return buf;
    return NULL;
  }
  /* (Class#new on a class of the program, bam_class_new's wrapper: one method, whichever class's Method it is) */
  if (bam_ctor_class(c, mi) >= 0) { snprintf(buf, n, "Class#new"); return buf; }
  if (!sym || cplan_method_owner(c, mn, mi, unbound, &(int){0}, &bn) >= 0 || !bn) return NULL;
  snprintf(buf, n, "%s#%s", bn, builtin_method_canonical(bn, sym));
  return buf;
}

/* Direct and parent captures use the same declaration key and hash. */
static void emit_wrapper_ident_open(Buf *b, const char *ident) {
  if (ident) buf_puts(b, "sp_bm_set_group(sp_bm_set_ident(");
}
static void emit_wrapper_ident_close(Buf *b, const char *ident) {
  if (!ident) return;
  buf_puts(b, ", ");
  emit_str_literal(b, ident);
  buf_printf(b, "), NULL, (sp_int)%uu)", builtin_name_group_hash(strchr(ident, '#') + 1));
}

/* The file and line of the def node dn, from the node position the #line
   machinery uses (under --no-line-map the line is 0) */
static void node_source_pos(const NodeTable *nt, int dn, const char **file, int *line) {
  const char *f = nt_file_path(nt, (int)nt_int(nt, dn, "node_file", 0));
  *file = f && *f ? f : nt->source_file ? nt->source_file : "";
  *line = (int)nt_int(nt, dn, "node_line", 0);
}

/* Where method mi stands, for #source_location, the one owner of the
   answer: 1 and its def's file and line, 0 for none (nil: a C extension's
   method, whose def node is the declarations' and marked cext_extension,
   CRuby gives none), or -1 where no
   fact tells: a builtin's wrapper (desugar_builtin_method_obj, bam_sym)
   stands for a method CRuby writes in C (nil) or in Ruby (an
   `<internal:...>` pair), which nothing records, and *file and *line are
   then the wrapper's own def's, line 0, as #source_location answered it
   before. An accessor's wrapper (bam_accessor) stands at the attr_* call
   its bind site meets (bam_src), a Struct member's or an alias's of a
   module's accessor at none. A boxed receiver's wrapper (bam_poly_wrapper)
   stamps the position of its target at capture (emit_capture_source). */
static int method_source_pos(Compiler *c, int mi, const char **file, int *line) {
  const NodeTable *nt = c->nt;
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1, known = 1;
  if (nt_int(nt, dn, "bam_native", 0) || nt_int(nt, dn, "bam_ctor", 0) || nt_int(nt, dn, "member_alias", 0)) return 0;
  /* (a forwarder standing for an alias of a builtin CRuby writes in C, fwd_orig_name: none) */
  if (dn >= 0 && nt_str(nt, dn, "fwd_orig_name")) return 0;
  if (bam_builtin_sym(c, mi, NULL)) {
    int src = (int)nt_int(nt, dn, "bam_src", -1);
    /* (a method_missing Method's is nil, as CRuby's) */
    if (src >= 0 || nt_int(nt, dn, "bam_accessor", 0) || cplan_missing_guard(c, mi) >= 0) dn = src;
    else known = -1;
  }
  if (dn < 0 || nt_int(nt, dn, "cext_extension", 0)) return 0;
  /* a method made of an accessor a module declares: CRuby reads an attr's
     position off the attr's own entry, which an alias of it does not share
     (cplan_accessor_met), so there is none */
  int home = accessor_declaration_class(c, mi);
  if (home >= 0 && comp_class_is_module(c, &c->classes[home])) return 0;
  node_source_pos(nt, alias_src_def(nt, dn), file, line);
  return known;
}
/* A #source_location's path: frozen, as CRuby's is */
static void emit_source_path_literal(Buf *b, const char *file) {
  char mapped[SP_OUT_PATH_MAX];
  file = codegen_out_path(file, mapped, sizeof mapped);
  emit_str_literal_n(b, file, strlen(file), 1);
}
/* A forwarding wrapper's source is the definition selected when it
   captures the receiver. Keep the two fields together under the same
   version test as the other Method metadata. */
typedef struct { int site, recv; const char *sym; } CaptureSource;

typedef struct { const CplanClassArm *a; const CaptureSource *src; } SourceFact;
static void source_fact(Compiler *c, int mi, Buf *b, void *ud) {
  const CplanClassArm *a = ((SourceFact *)ud)->a;
  const CaptureSource *src = ((SourceFact *)ud)->src;
  const char *file = NULL;
  int line = 0;
  if (a->kind == CP_CARM_READER || a->kind == CP_CARM_WRITER) {
    CplanAccessor acc;
    cplan_accessor_met(c, src->site, a->cls, src->sym, &acc);
    if (acc.pos == 1) node_source_pos(c->nt, acc.node, &file, &line);
  }
  else if (mi >= 0 && !bam_poly_wrapper(c, mi) && method_source_pos(c, mi, &file, &line) <= 0)
    file = NULL;
  buf_printf(b, "(_sf%d = ", src->recv);
  if (file) emit_source_path_literal(b, file);
  else buf_puts(b, "NULL");
  buf_printf(b, ", _sl%d = (sp_int)%d)", src->recv, file ? line : 0);
}
static void arm_source_fn(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  SourceFact x = { a, ud };
  emit_def_fact(c, mi, source_fact, &x, b);
}

static void emit_source_target(Compiler *c, CaptureSource *src, int mi, Buf *b) {
  CplanClassArm a = { -1, mi, mi >= 0 && c->scopes[mi].entry != ENTRY_NONE ? CP_CARM_ENTRY : CP_CARM_METHOD };
  emit_arm_value(c, src->site, &a, arm_source_fn, src, b);
}

static void emit_capture_source(Compiler *c, int site, const char *sym, int tv, Buf *b) {
  CaptureSource src = {site, tv, sym};
  buf_printf(b, "const char *_sf%d; sp_int _sl%d; ", tv, tv);
  int n;
  CplanClassArm *arms = cplan_capture_class_arms(c, site, sym, &n);
  /* Use the dispatch key for the captured name. A primitive reopening
     (notably TrueClass vs FalseClass) has no object cls_id in the box. */
  int key = ++g_tmp;
  if (n) {
    buf_printf(b, "int _t%d = ", key);
    emit_poly_plan_key(c, site, PPF_KEY_CLS0 | PPF_KEY_CLSV | PPF_KEY_PRIM, tv, sym, b);
    buf_printf(b, "; (void)_t%d; ", key);
  }
  for (int i = 0; i < n; i++) {
    int k = arms[i].cls;
    if (comp_class_is_module(c, &c->classes[k])) continue;
    buf_printf(b, "if (_t%d == %d) ", key, k);
    emit_arm_value(c, site, &arms[i], arm_source_fn, &src, b);
    buf_puts(b, "; else ");
  }
  free(arms);
  for (int k = 0; k < c->nclasses; k++) {
    int cm = cplan_cmethod_target(c, site, k, sym, CT_CAPTURE);
    if (cm < 0) continue;
    buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS && _t%d.cls_id == %d) ", tv, tv, k);
    emit_source_target(c, &src, cm, b);
    buf_puts(b, "; else ");
  }
  int root = cplan_capture_root_target(c, site, sym);
  for (int i = 0; BAM_RECV_CLS[i]; i++) {
    const char *cls = BAM_RECV_CLS[i], *own = builtin_method_owner(cls, sym);
    int target = cplan_builtin_reopen_def(c, site, cls, sym, own);
    if (target == root || (target < 0 && !own)) continue;
    buf_puts(b, "if ("); buf_printf(b, BAM_RECV_TST[i], tv, tv); buf_puts(b, ") ");
    emit_source_target(c, &src, target, b);
    buf_puts(b, "; else ");
  }
  emit_source_target(c, &src, root, b);
  buf_puts(b, "; ");
}

/* A Proc literal's #source_location path, the string `__FILE__` is in its
   file (spinel_parse.c's sp_required_file_path): a required file's
   absolute path, the main program's as given */
/* A Proc literal's #source_location line: where its block opens, as CRuby
   has it (`proc(` and `) do` on two lines take the second line; a `->`
   takes the line of its `{` or `do`) */
/* Is Proc literal `lit` a Symbol's to_proc: `&:name`, whose block the parse
   made (sym_proc_block), or `:name.to_proc` and `sym.to_proc`, which lower
   to a lambda marked stp_arity? CRuby's has no #source_location. */
int proc_literal_is_symbol(const NodeTable *nt, int lit) {
  if (lit < 0) return 0;
  if (nt_int(nt, lit, "stp_arity", 0)) return 1;
  int blk = nt_kind(nt, lit) == NK_BlockNode ? lit : nt_ref(nt, lit, "block");
  return blk >= 0 && nt_int(nt, blk, "sym_proc_block", 0);
}
int proc_literal_line(const NodeTable *nt, int lit) {
  if (nt_kind(nt, lit) == NK_LambdaNode)
    return (int)(nt_int(nt, lit, "node_line", 0) + nt_int(nt, lit, "open_line_delta", 0));
  int blk = nt_kind(nt, lit) == NK_BlockNode ? lit : nt_ref(nt, lit, "block");
  return (int)nt_int(nt, blk >= 0 ? blk : lit, "node_line", 0);
}
void emit_node_file_as_source(Compiler *c, int node, Buf *b) {
  int nf = (int)nt_int(c->nt, node, "node_file", 0);
  const char *fp = nf > 0 ? nt_file_path(c->nt, nf) : NULL;
  char *abs = fp ? realpath(fp, NULL) : NULL;
  const char *path = abs ? abs : fp ? fp : c->nt->source_file ? c->nt->source_file : "?";
  emit_source_path_literal(b, path);
  free(abs);
}

/* The descriptor arguments of sp_bound_method_new_d for method mi, which
   node mn (-1: none) makes the Method of, the class the maker searched
   being from (-1: none, method_obj_from_class): its rendering, its parameter
   list, its owner as the static #owner answers it (emit_method_owner_class),
   and the file and line of its def (NULL, 0 for none, as source_location's
   nil). The bind site knows each; the run time reads them from the fields,
   never from the rendering. */
typedef struct { const char *sym; int unbound; const char *fb; } DescArmCtx;
static void arm_desc_fn(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  const DescArmCtx *x = ud;
  if (mi >= 0) emit_method_desc_literal(c, -1, mi, a->cls, x->sym, x->unbound, b);
  else buf_puts(b, x->fb);
}
/* A builtin's Method rendering as CRuby writes a C method's: the
   receiver's class, its owner after it where they differ, and the list
   params gives ("req rest" -> `(_, *)`) */
static char *builtin_method_desc(const char *cls, const char *own, const char *sym, const char *params, int unbound) {
  Buf d; memset(&d, 0, sizeof d);
  buf_printf(&d, "#<%s: ", unbound ? "UnboundMethod" : "Method");
  if (own && strcmp(own, cls) != 0 && !unbound) buf_printf(&d, "%s(%s)", cls, own);
  else buf_puts(&d, own ? own : cls);
  buf_printf(&d, "#%s(", sym);
  for (const char *p = params; p && *p; ) {
    size_t n = strcspn(p, " ");
    const char *colon = memchr(p, ':', n);
    size_t kl = colon ? (size_t)(colon - p) : n;
    const char *nm = colon ? colon + 1 : NULL;
    int nl = colon ? (int)(n - kl - 1) : 0;
    if (p != params) buf_puts(&d, ", ");
    emit_param_desc(&d, p, kl, nm, nl);
    p += n;
    while (*p == ' ') p++;
  }
  buf_puts(&d, ")>");
  return d.p;
}
/* ...of a public method, with the location of one of Kernel's CRuby writes in Ruby */
static char *builtin_method_desc_at(const char *cls, const char *own, const char *sym, const char *params, int unbound) {
  char *d = builtin_method_desc(cls, own, sym, params, unbound);
  int line = own && sp_streq(own, "Kernel") ? kernel_rb_line(sym) : 0;
  if (!line) return d;
  size_t n = strlen(d);
  char *o = sp_xmalloc(n + 40);
  snprintf(o, n + 40, "%.*s <internal:kernel>:%d>", (int)(n - 1), d, line);
  free(d);
  return o;
}
/* A Range of any element kind: its builtin class is Range */
static int bm_range_ty(TyKind t) { return t == TY_RANGE || t == TY_FLOAT_RANGE || t == TY_STR_RANGE; }
/* A builtin held by value, which no Method's self slot holds as a pointer */
static int bm_value_struct_ty(TyKind t) { return bm_range_ty(t) || t == TY_COMPLEX || t == TY_RATIONAL; }
/* The builtin class of a typed receiver of a builtin's value (a String, an Integer, a Float, a Symbol,
   an Array, a Hash, a Range or a Time), NULL for any other receiver */
static const char *capture_value_builtin_cls(Compiler *c, int recv) {
  if (recv < 0 || repr_of(c, recv).kind == RK_BOXED) return NULL;
  TyKind t = repr_as_ty(c, recv);
  return t == TY_STRING ? "String" : t == TY_INT ? "Integer" : t == TY_FLOAT ? "Float" : t == TY_SYMBOL ? "Symbol"
       : ty_is_array(t) ? "Array" : ty_is_hash(t) ? "Hash" : bm_range_ty(t) ? "Range" : t == TY_TIME ? "Time" : NULL;
}
/* ...and for the private builtin methods: also an object of a class of the program whose chain has no
   builtin class but Object and no method of the name sym, which has Object's (*shown: the class
   #inspect names, the receiver's) */
static const char *capture_priv_lookup_cls(Compiler *c, int recv, const char *sym, const char **shown) {
  const char *v = capture_value_builtin_cls(c, recv);
  if (v || recv < 0 || repr_of(c, recv).kind == RK_BOXED) return *shown = v;
  TyKind t = repr_as_ty(c, recv);
  int k = ty_is_object(t) ? ty_object_class(t) : -1;
  if (k < 0 || k >= c->nclasses || class_builtin_parent(c, k) != -116 || singleton_visible_ci(c, k) != k ||
      cplan_has_method(c, -1, k, sym, 0)) return *shown = NULL;
  *shown = method_desc_class_name(c, k);
  return "Object";
}
/* The private builtin method (builtin_private_method) `recv.method(:sym)` binds where it finds no method
   of the program and no wrapper: the Method answers its owner, arity, parameters and #inspect, which
   the bind site stamps */
static const BuiltinPrivMethod *capture_private_builtin(Compiler *c, int id, int recv, int mi, const char *sym) {
  if (mi >= 0 || nt_int(c->nt, id, "public_capture", 0)) return NULL;
  const char *shown, *cls = capture_priv_lookup_cls(c, recv, sym, &shown);
  return cls && !elab_reopen_answers(c, cls, sym) ? builtin_private_method(cls, sym) : NULL;
}
/* ...its #inspect: `#<Method: Array#initialize(*)>`, `Integer(BasicObject)#initialize()`, with the
   location CRuby adds for one written in Ruby */
static char *private_builtin_desc(const char *cls, const BuiltinPrivMethod *pv, const char *sym, int unbound) {
  char *d = builtin_method_desc(cls, pv->owner, sym, pv->params, unbound);
  if (!pv->loc) return d;
  size_t n = strlen(d);
  char *o = sp_xmalloc(n + strlen(pv->loc) + 2);
  snprintf(o, n + strlen(pv->loc) + 2, "%.*s %s>", (int)(n - 1), d, pv->loc);
  free(d);
  return o;
}
/* One value of a private builtin's Method (builtin_private_method) of a receiver of class cls (shown:
   the name #inspect gives it) */
static void emit_priv_value(Compiler *c, const BuiltinPrivMethod *pv, const char *shown, const char *sym, int what, Buf *b) {
  if (what == PRA_ARITY) buf_printf(b, "(sp_int)%d", pv->arity);
  else if (what == PRA_PARAMS) emit_str_literal(b, pv->params);
  else if (what == PRA_OWNER) emit_builtin_class_value(c, pv->owner, b);
  else {
    char *ds = private_builtin_desc(shown, pv, sym, 0);
    emit_str_literal(b, ds);
    free(ds);
  }
}
/* The arms (`(test) ? value : `) a boxed receiver _t<tbr>'s Method of private builtin method sym (one
   builtin_private_method answers for Object: initialize, initialize_copy, ...) takes by the class the
   receiver has at run time, for the classes the facts answer for: a String, an Array, a Hash, an Integer,
   a Float, a Symbol, a Range, a Time or a plain Object, each where no reopening of the class defines the
   name, and an object of a class of the program that has no builtin class but Object in its chain and no
   method of the name. Any other keeps the wrapper's own answers, and no owner (the reader raises
   NotImplementedError). 0 (and nothing written) where sym is no such method, site the Method's maker */
static int emit_priv_recv_arms(Compiler *c, int site, const char *sym, int what, int tbr, Buf *b) {
  if (!sym || !builtin_private_method("Object", sym)) return 0;
  int nrecv = 0;
  while (BAM_RECV_CLS[nrecv]) nrecv++;
  static const char *const extra_cls[] = { "Time", "Object" };
  static const char *const extra_tst[] = { "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_TIME",
                                           "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_OBJECT" };
  for (int q = 0; q < nrecv + 2; q++) {
    const char *k = q < nrecv ? BAM_RECV_CLS[q] : extra_cls[q - nrecv];
    const char *tst = q < nrecv ? BAM_RECV_TST[q] : extra_tst[q - nrecv];
    if (cplan_builtin_reopen_def(c, site, k, sym, NULL) != -1) continue;
    const BuiltinPrivMethod *pv = builtin_private_method(k, sym);
    buf_puts(b, "("); buf_printf(b, tst, tbr, tbr); buf_puts(b, ") ? ");
    emit_priv_value(c, pv, k, sym, what, b);
    buf_puts(b, " : ");
  }
  const BuiltinPrivMethod *ov = builtin_private_method("Object", sym);
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *ci = &c->classes[k];
    if (!ci->name || comp_class_is_module(c, ci) || class_builtin_parent(c, k) != -116 || singleton_visible_ci(c, k) != k ||
        cplan_has_method(c, -1, k, sym, 0)) continue;
    if (ci->is_builtin_const) continue;
    emit_bam_cls_test(c, tbr, k, b); buf_puts(b, " ? ");
    emit_priv_value(c, ov, method_desc_class_name(c, k), sym, what, b);
    buf_puts(b, " : ");
  }
  /* (any other value by the builtin class it is, or is under, with a row of its own, a subclass ahead of its
     superclass: a Regexp, an exception, an IO ...; #inspect names the value's class, read at run time) */
  static const char *const by_kind[] = { "NoMethodError", "NoMatchingPatternKeyError", "FrozenError", "KeyError",
    "UncaughtThrowError", "Interrupt", "NameError", "SignalException", "SyntaxError", "SystemCallError", "SystemExit",
    "Exception", "File", "IO", "Dir", "Regexp", "Struct", "Data", "Set", "MatchData", "Enumerator", "Thread::Mutex",
    "Thread", "Random", "Class", "Module", NULL };
  for (int q = 0; by_kind[q]; q++) {
    const char *k = by_kind[q];
    if (cplan_builtin_reopen_def(c, site, k, sym, NULL) != -1) continue;
    const BuiltinPrivMethod *pv = builtin_private_method(k, sym);
    if (!pv) continue;
    buf_printf(b, "sp_poly_is_a_named(_t%d, \"%s\", 0) ? ", tbr, k);
    if (what != PRA_DESC) emit_priv_value(c, pv, k, sym, what, b);
    else {
      char *same = private_builtin_desc(pv->owner, pv, sym, 0), *other = private_builtin_desc("\x01", pv, sym, 0);
      Buf t = {0};
      for (const char *p = other; *p; p++) {
        if (*p == '\x01') buf_puts(&t, "%s");
        else if (*p == '%') buf_puts(&t, "%%");
        else { char ch[2] = { *p, 0 }; buf_puts(&t, ch); }
      }
      buf_printf(b, "(strcmp(sp_poly_class_name(_t%d), \"%s\") == 0 ? ", tbr, pv->owner);
      emit_str_literal(b, same);
      buf_puts(b, " : sp_sprintf(");
      emit_str_literal(b, t.p ? t.p : "");
      buf_printf(b, ", sp_poly_class_name(_t%d)))", tbr);
      free(t.p); free(same); free(other);
    }
    buf_puts(b, " : ");
  }
  return 1;
}
/* The class or module that defines builtin method sym of a class value, `A.method(:===)`'s owner: Class's superclass,
   Module's own, or the one every object takes it from. NULL where no fact names one. */
static const char *class_value_method_owner(const char *sym) {
  static const char *const of_class[] = { "superclass", "allocate", "new", "subclasses", "attached_object", NULL };
  static const char *const of_module[] = { "===", "==", "to_s", "inspect", "name", "ancestors", NULL };
  if (!sym) return NULL;
  for (int i = 0; of_class[i]; i++) if (sp_streq(sym, of_class[i])) return "Class";
  for (int i = 0; of_module[i]; i++) if (sp_streq(sym, of_module[i])) return "Module";
  return builtin_method_owner("Class", sym);
}
/* ...and is a class value's method of wrapper mi that builtin, whatever class the value is: no class method of the name,
   nor a def of it a reopening of Class or Module gives? */
static const char *class_value_builtin_owner(Compiler *c, int mi, const char *sym) {
  /* (a receiver of a known builtin class is no class value) */
  int dn = mi >= 0 ? c->scopes[mi].def_node : -1, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
  const char *own = dn >= 0 && !nt_str(c->nt, dn, "bam_classes") ? class_value_method_owner(sym) : NULL;
  int recv = site >= 0 ? nt_ref(c->nt, site, "receiver") : -1;
  int named = recv >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, recv));   /* (a class with one of its own took no wrapper) */
  return own && (named || !cplan_any_cmethod_at(c, -1, sym)) && !class_value_reopened(c, sym) && cplan_root_method(c, site, "Object", sym, NULL) < 0 ? own : NULL;
}
/* The rendering (#inspect) of a boxed receiver's wrapper mi (bam_poly_wrapper)
   for method sym, by the class the receiver _t<tbr> has at run time, as its
   parameters are (emit_method_params_by_recv): a program class's def of
   sym as a typed receiver's Method renders it, or a builtin's the facts
   have a list for. The wrapper's own rendering answers only for a class
   none of these tells. */
static void emit_method_desc_by_recv(Compiler *c, int mn, int mi, const char *sym, int unbound, int tbr, Buf *b) {
  Buf fbb; memset(&fbb, 0, sizeof fbb);
  emit_method_desc_literal(c, mn, mi, -1, sym, unbound, &fbb);
  int dn = c->scopes[mi].def_node, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
  char *fallback = method_params_str(c, mi);
  const char *fb = fallback ? fallback : "";
  buf_puts(b, "(");
  const char *nown;
  int nar;
  Buf nps = {0};
  if (int_nil_facts(c, mi, sym, &nown, &nar, &nps)) {
    buf_printf(b, "_t%d.tag == SP_TAG_NIL ? ", tbr);
    char *nd = builtin_method_desc_at("NilClass", nown, sym, nps.p, 0);
    emit_str_literal(b, nd);
    free(nd);
    buf_puts(b, " : ");
  }
  free(nps.p);
  for (int q = 0; BAM_RECV_CLS[q]; q++) {
    const char *own = builtin_method_owner(BAM_RECV_CLS[q], sym);
    if (cplan_builtin_reopen_def(c, site, BAM_RECV_CLS[q], sym, own) != -1) continue;
    const char *bp = builtin_method_params(own ? own : BAM_RECV_CLS[q], sym, NULL);
    if (!bp || sp_streq(bp, fb)) continue;
    char *ds = builtin_method_desc_at(BAM_RECV_CLS[q], own, sym, bp, unbound);
    buf_puts(b, "("); emit_bam_recv_tst(c, q, tbr, sym, b); buf_puts(b, ") ? ");
    emit_str_literal(b, ds);
    buf_puts(b, " : ");
    free(ds);
  }
  free(fallback);
  if (!unbound) emit_priv_recv_arms(c, site, sym, PRA_DESC, tbr, b);
  emit_wrapper_cmethod_desc(c, site, sym, tbr, unbound, b);
  const char *cown = unbound ? NULL : class_value_builtin_owner(c, mi, sym);
  if (cown) {
    Buf ps = {0};
    if (class_own_builtin_arity(0, sym, &ps) < -1) {
      const char *kp = builtin_method_params(cown, sym, NULL);
      buf_puts(&ps, kp ? kp : "");
    }
    char *ds = builtin_method_desc_at("#<Class:%s>", cown, sp_streq(sym, "inspect") ? "inspect(to_s)" : sym, ps.p, 0);
    /* (a module has no class of its own to name: `Module#===(_)`) */
    char *dm = builtin_method_desc_at("Module", cown, sp_streq(sym, "inspect") ? "inspect(to_s)" : sym, ps.p, 0);
    /* (the generated test answers the program's own modules; with none, the runtime's of the builtin ones) */
    for (int k = 0; k < c->nclasses && !g_cgp.needs_class_machinery; k++)
      if (!c->classes[k].is_builtin_const && comp_class_is_module(c, &c->classes[k])) g_cgp.needs_class_machinery = 1;
    buf_printf(b, "_t%d.tag == SP_TAG_CLASS ? (%s(sp_unbox_class(_t%d)) ? ", tbr,
               g_cgp.needs_class_machinery ? "sp_class_is_module_val" : "sp_builtin_class_is_module", tbr);
    emit_str_literal(b, dm);
    buf_puts(b, " : sp_sprintf(");
    emit_str_literal(b, ds);
    buf_printf(b, ", sp_class_val_name(_t%d))) : ", tbr);
    free(ds);
    free(dm);
    free(ps.p);
  }
  int na;
  CplanClassArm *arms = cplan_capture_class_arms(c, site, sym, &na);
  /* (an arm no def tells, an entry's arm of none, renders as the wrapper does: fbb, a C literal already) */
  DescArmCtx x = { sym, unbound, fbb.p ? fbb.p : "\"\"" };
  for (int i = 0; i < na; i++) {
    emit_bam_cls_test(c, tbr, arms[i].cls, b); buf_puts(b, " ? ");
    if (arms[i].kind == CP_CARM_WRITER || arms[i].kind == CP_CARM_READER) {
      /* an accessor's: `R(Owner)#x()` or `#x=(_)`, at the attr_* call it meets */
      CplanAccessor acc;
      cplan_accessor_met(c, site, arms[i].cls, sym, &acc);
      int own = acc.owner >= 0 ? acc.owner : arms[i].cls, ln = 0;
      const char *file = NULL;
      if (acc.node >= 0 && acc.pos) node_source_pos(c->nt, acc.node, &file, &ln);
      Buf d; memset(&d, 0, sizeof d);
      buf_printf(&d, "#<%s: ", unbound ? "UnboundMethod" : "Method");
      if (own != arms[i].cls && !unbound)
        buf_printf(&d, "%s(%s)", method_desc_inspect_name(c, arms[i].cls), method_desc_class_name(c, own));
      else buf_puts(&d, method_desc_inspect_name(c, own));
      buf_printf(&d, "#%s(%s)", sym, arms[i].kind == CP_CARM_WRITER ? "_" : "");
      if (ln > 0) buf_printf(&d, " %s:%d", file, ln);
      buf_puts(&d, ">");
      emit_str_literal(b, d.p);
      free(d.p);
    }
    else emit_arm_value(c, site, &arms[i], arm_desc_fn, &x, b);
    buf_puts(b, " : ");
  }
  free(arms);
  buf_puts(b, x.fb);
  free(fbb.p);
  buf_puts(b, ")");
}

/* A private builtin, or a class value's, can format the receiver's class name at run time.
   Keep the result across the remaining arguments and the allocation of
   the Method. The Method's scanner takes over from there. */
static int hold_method_desc(Compiler *c, int id, int mi, const char *sym, int tbr, Buf *b) {
  if (!sym || !(builtin_private_method("Object", sym) || class_value_builtin_owner(c, mi, sym))) return 0;
  int desc = ++g_tmp;
  buf_printf(b, "const char *_t%d = ", desc);
  emit_method_desc_by_recv(c, id, mi, sym, 0, tbr, b);
  buf_puts(b, "; ");
  emit_gc_root_tmp(c, TY_STRING, desc, b);
  return desc;
}

/* Method#owner of a boxed receiver's wrapper mi (bam_poly_wrapper) for builtin method sym, where no fact names the
   class or module that defines it: by the class the receiver _t<tbr> has at run time, the owner the builtin's
   table gives that class's sym (builtin_method_owner): a builtin class's by its test (BAM_RECV_TST) or its name,
   a program class's by its builtin root (Data's, Struct's or Object's) where it has no sym of its own. A class a
   program's reopening answers for, or one the table gives no owner, takes Object's, or none (nil). */
static const char *poly_owner_of(const char *cls, const char *sym) {
  /* (a true's or false's: the facts list the two classes' own methods under TrueClass) */
  if (is_boolean_class_name(cls)) return builtin_bool_method_owner(cls, sym);
  /* (a class's own by the arity facts, then the module's it takes it from (Array#each_slice is Enumerable's), then
     one the instance facts list as the class's own (NilClass#inspect), then Kernel's or BasicObject's) */
  const char *own = builtin_method_owner(cls, sym);
  if (own && !sp_streq(own, "Kernel") && !sp_streq(own, "BasicObject")) return own;
  return builtin_instance_method_known(cls, sym) ? cls : own;
}
static void emit_poly_owner_by_recv(Compiler *c, int mi, int site, const char *sym, int tbr, Buf *b) {
  /* (an Object's owner is the last arm's, and an arm of the same owner is left to it) */
  const char *fb = poly_owner_of("Object", sym);
  buf_puts(b, "(");
  /* (a Class value's own class method is its class's, as emit_wrapper_cmethod_desc names it) */
  int nk = 0;
  const PolyCand *ks = site >= 0 ? wrapper_cmethod_classes(c, sym, &nk) : NULL;
  for (int i = 0; i < nk; i++) {
    int k = ks ? ks[i].cls : i, cm = cplan_cmethod_target(c, site, k, sym, CT_CAPTURE);
    if (cm < 0) continue;
    buf_printf(b, "(_t%d.tag == SP_TAG_CLASS && _t%d.cls_id == %d) ? ", tbr, tbr, k);
    emit_method_owner_class(c, -1, cm, 0, b);
    buf_puts(b, " : ");
  }
  const char *cown = class_value_builtin_owner(c, mi, sym);
  if (cown && !(fb && sp_streq(cown, fb))) {
    buf_printf(b, "_t%d.tag == SP_TAG_CLASS ? ", tbr);
    emit_builtin_class_value(c, cown, b);
    buf_puts(b, " : ");
  }
  for (int q = 0; BAM_RECV_CLS[q]; q++) {
    const char *own = poly_owner_of(BAM_RECV_CLS[q], sym);
    if (!own || (fb && sp_streq(own, fb)) || cplan_builtin_reopen_def(c, site, BAM_RECV_CLS[q], sym, own) != -1) continue;
    buf_puts(b, "("); emit_bam_recv_tst(c, q, tbr, sym, b); buf_puts(b, ") ? ");
    emit_builtin_class_value(c, own, b);
    buf_puts(b, " : ");
  }
  const BuiltinClass *r;
  for (int i = 0; (r = builtin_class_at(i)) != NULL; i++) {
    if (!(r->flags & BC_CLASS) || !r->name) continue;
    int listed = 0;
    for (int q = 0; BAM_RECV_CLS[q] && !listed; q++) listed = sp_streq(BAM_RECV_CLS[q], r->name);
    const char *own = listed ? NULL : poly_owner_of(r->name, sym);
    if (!own || (fb && sp_streq(own, fb)) || sp_streq(r->name, "Object") || sp_streq(r->name, "BasicObject") ||
        cplan_builtin_reopen_def(c, site, r->name, sym, own) != -1) continue;
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id < 0 && !strcmp(sp_poly_class_name(_t%d), ", tbr, tbr, tbr);
    emit_str_literal(b, r->name);
    buf_puts(b, ")) ? ");
    emit_builtin_class_value(c, own, b);
    buf_puts(b, " : ");
  }
  for (int k = 0; k < c->nclasses; k++) {
    const ClassInfo *ki = &c->classes[k];
    if (!ki->instantiated || comp_class_is_module(c, ki) || cplan_has_method(c, -1, k, sym, 0)) continue;
    int dat = 0, sct = 0;
    for (int a = k; a >= 0 && a < c->nclasses; a = c->classes[a].parent) {
      dat = dat || c->classes[a].is_data;
      sct = sct || c->classes[a].is_struct;
    }
    const char *own = builtin_method_owner(dat ? "Data" : sct ? "Struct" : "Object", sym);
    if (!own || (fb && sp_streq(own, fb))) continue;
    emit_bam_cls_test(c, tbr, k, b); buf_puts(b, " ? ");
    emit_builtin_class_value(c, own, b);
    buf_puts(b, " : ");
  }
  if (fb) emit_builtin_class_value(c, fb, b);
  else buf_puts(b, "SP_CLASS_NIL");
  buf_puts(b, ")");
}

typedef struct {
  int unbound;
  int source;   /* bind and unbind carry the original source position */
  int recv, desc;  /* held receiver and rendering, zero for either one absent */
} MethodDescArgs;

static void source_file_fact(Compiler *c, int mi, Buf *b, void *ud) {
  const char *file = NULL;
  int line = 0;
  (void)ud;
  if (method_source_pos(c, mi, &file, &line) > 0) emit_source_path_literal(b, file);
  else buf_puts(b, "NULL");
}
static void source_line_fact(Compiler *c, int mi, Buf *b, void *ud) {
  const char *file = NULL;
  int line = 0;
  (void)ud;
  buf_printf(b, "(sp_int)%d", method_source_pos(c, mi, &file, &line) > 0 ? line : 0);
}
static void emit_method_desc_args(Compiler *c, int mn, int mi, int from, const char *sym, MethodDescArgs args, Buf *b) {
  int tbr = args.recv, unbound = args.unbound, source = args.source;
  if (args.desc) buf_printf(b, "_t%d", args.desc);
  else if (tbr > 0) emit_method_desc_by_recv(c, mn, mi, sym, unbound, tbr, b);
  else emit_method_desc_literal(c, mn, mi, from, sym, unbound, b);
  buf_puts(b, ", ");
  if (tbr > 0) emit_method_params_by_recv(c, mi, sym, tbr, b);
  else emit_method_params_literal(c, mi, b);
  buf_puts(b, ", ");
  /* (a private builtin's on a boxed receiver: the owner its class has, emit_priv_recv_arms) */
  int dn = c->scopes[mi].def_node, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
  if (tbr > 0 && !unbound && sym && builtin_private_method("Object", sym)) {
    buf_puts(b, "(");
    emit_priv_recv_arms(c, site, sym, PRA_OWNER, tbr, b);
    buf_puts(b, "SP_CLASS_NIL");
    buf_puts(b, ")");
  }
  else if (source > 0) {
    buf_printf(b, "(!sp_class_nil_p(_t%d->owner) ? _t%d->owner : ", source, source);
    emit_method_owner_class(c, mn, mi, unbound, b);
    buf_puts(b, ")");
  }
  else if (tbr > 0 && !unbound && sym && bam_poly_wrapper(c, mi) && method_owner_unstamped(c, mn, mi, unbound))
    emit_poly_owner_by_recv(c, mi, site, sym, tbr, b);
  else {
    const char *nown;
    int nar, nil_arm = tbr > 0 && !unbound && int_nil_facts(c, mi, sym, &nown, &nar, NULL);
    if (nil_arm) {
      buf_printf(b, "(_t%d.tag == SP_TAG_NIL ? ", tbr);
      emit_builtin_class_value(c, nown, b);
      buf_puts(b, " : ");
    }
    emit_method_owner_class(c, mn, mi, unbound, b);
    if (nil_arm) buf_puts(b, ")");
  }
  int line = 0;
  const char *file = NULL;
  if (source > 0) {
    buf_printf(b, ", _t%d->src_file, _t%d->src_line", source, source);
    return;
  }
  if (tbr > 0) {
    buf_printf(b, ", _sf%d, _sl%d", tbr, tbr);
    return;
  }
  if (method_def_chosen(c, mi)) {
    buf_puts(b, ", ");
    emit_def_fact(c, mi, source_file_fact, NULL, b);
    buf_puts(b, ", ");
    emit_def_fact(c, mi, source_line_fact, NULL, b);
    return;
  }
  if (bam_poly_wrapper(c, mi) || method_source_pos(c, mi, &file, &line) <= 0) {
    buf_puts(b, ", NULL, (sp_int)0");
    return;
  }
  buf_puts(b, ", ");
  emit_source_path_literal(b, file);
  buf_printf(b, ", (sp_int)%d", line);
}

/* Proc#parameters. parameters() follows the receiver's own nature; an explicit
   `lambda:` keyword forces the view (the body's comment). Any other argument
   is left to the arms after the lookup. */
int emit_op_proc_parameters(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  /* parameters() follows the receiver's own nature (mode -1); an explicit
     `lambda:` keyword forces the view: true -> lambda (kinds as stored),
     false -> proc (req remapped to opt at print), nil -> the receiver's own.
     Kinds are stored canonically, see the meta emitter. #2693 */
  int pmode = -1, pmode_ok = argc == 0;
  if (argc == 1) {
    pmode = proc_parameters_lambda_mode(nt, argc, argv);
    pmode_ok = pmode != -2;
  }
  if (pmode_ok) {
    buf_printf(b, "sp_proc_parameters_of("); emit_expr(c, recv, b);
    buf_printf(b, ", %d, (sp_sym)%d, (sp_sym)%d)",
               pmode, comp_sym_intern(c, "req"), comp_sym_intern(c, "opt"));
    return 1;
  }
  return 0;
}

/* Proc#source_location: [file, line] of the proc's literal. The receiver is
   the literal itself, or a local whose every same-scope write is one proc
   literal -- then that literal's definition site answers (#2649, #2720). */
int emit_op_proc_source_location(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int lit = -1;
  if (nt_type(nt, recv) && (nt_kind(nt, recv) == NK_LambdaNode || is_proc_create(c, recv)))
    lit = recv;
  else if (nt_kind(nt, recv) == NK_LocalVariableReadNode) {
    const char *vn = nt_str(nt, recv, "name");
    Scope *sc = vn ? comp_scope_of(c, recv) : NULL;
    for (int w = 0; vn && w < nt->count; w++) {
      if (nt_kind(nt, w) != NK_LocalVariableWriteNode) continue;
      const char *wn = nt_str(nt, w, "name");
      if (!wn || !sp_streq(wn, vn) || comp_scope_of(c, w) != sc) continue;
      int val = nt_ref(nt, w, "value");
      int is_lit = val >= 0 && nt_type(nt, val) &&
                   (nt_kind(nt, val) == NK_LambdaNode || is_proc_create(c, val));
      if (!is_lit || lit >= 0) { lit = -1; break; }   /* non-literal or second write */
      lit = val;
    }
  }
  if (lit >= 0 && (proc_literal_is_symbol(nt, lit) || proc_literal_line(nt, lit) <= 0)) {
    buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "); (sp_PolyArray *)NULL; })");
    return 1;
  }
  if (lit >= 0) {
    int nl = proc_literal_line(nt, lit);
    int ta = ++g_tmp;
    buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_str_new(", ta); emit_node_file_as_source(c, lit, b); buf_puts(b, "));");
    buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_int(%d));", ta, nl);
    buf_printf(b, " _t%d; })", ta);
    return 1;
  }
  /* (a Proc only the run time knows, a block parameter or a Proc in an
     ivar: the location its literal stamped, emit_proc_literal_here) */
  buf_puts(b, "sp_proc_source_location("); emit_expr(c, recv, b); buf_puts(b, ")");
  return 1;
}

static int method_held_targets(Compiler *c, int id, int mi, int mn, int *to);
static void emit_held_function(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  (void)ud;
  int fn = a->kind == CP_CARM_ENTRY ? cplan_held_function(c, a->cls, mi) : mi;
  if (fn < 0) buf_puts(b, "0");
  else buf_printf(b, "(sp_int)(uintptr_t)&%s", mc_method(c, &c->scopes[fn]));
}

/* Keep the wrapper for invocation. For a known user object the
   underlying function is the same equality key as a direct capture. */
static int emit_held_target(Compiler *c, int id, int mi, int box, Buf *b) {
  if (box <= 0) return 0;
  int n;
  CplanClassArm *arms = cplan_held_targets(c, mi, &n);
  if (n) {
    buf_puts(b, "sp_bm_set_held_target(");
    for (int i = 0; i < n; i++) {
      emit_bam_cls_test(c, box, arms[i].cls, b);
      buf_puts(b, " ? ");
      emit_arm_value(c, id, &arms[i], emit_held_function, NULL, b);
      buf_puts(b, " : ");
    }
    buf_puts(b, "0, ");
  }
  free(arms);
  return n > 0;
}

/* A bind or direct capture starts at its receiver's class. Read it
   from the same evaluated value, including a subclass in an inherited
   helper. A super_method starts at the selected parent instead. */
typedef struct { int cls, object, self, boxed; const char *self_cls; } MethodOrigin;
static void emit_method_origin(Compiler *c, int mi, MethodOrigin o, Buf *b) {
  int k = o.cls;
  if (o.self_cls) buf_printf(b, "(%s).cls_id", o.self_cls);
  else if (o.boxed > 0) {
    int owner = mi >= 0 ? c->scopes[mi].class_id : -1;
    if (owner >= 0 && class_is_exc_subclass(c, owner)) buf_printf(b, "sp_exc_user_cls_id(_t%d)", o.boxed);
    else if (owner >= 0 && comp_plain_class(c, owner))
      buf_printf(b, "sp_bm_object_class(_t%d)", o.boxed);
    else emit_obj_switch_key(c, o.boxed, b);
  }
  else if ((!o.object && !o.self) || k < 0 || (!class_has_subclass(c, k) && !c->classes[k].is_singleton_of) ||
           comp_class_is_module(c, &c->classes[k]) || c->classes[k].is_native_class ||
           is_builtin_reopen(c->classes[k].name)) buf_printf(b, "%d", k);
  else if (o.object && comp_plain_class(c, k))
    buf_printf(b, "sp_box_nullable_obj_dyn(_t%d, 0).cls_id", o.object);
  else if (o.object) {
    Buf ptr = {0};
    buf_printf(&ptr, "((sp_%s *)_t%d)", c->classes[k].c_name, o.object);
    buf_printf(b, "_t%d ? ", o.object);
    emit_obj_dispatch_key(c, k, ptr.p, b);
    buf_puts(b, " : -1");
    free(ptr.p);
  }
  else emit_obj_dispatch_key(c, k, g_cg.self.self, b);
}

/* Bind and unbind copy the selected definition. Only a bound Method
   keeps a lookup class, used for equality with a super_method. */
static int emit_method_definition(Compiler *c, int mi, int source, MethodOrigin o, Buf *b) {
  int copy = source > 0 && (c->has_capture_definitions || mi < 0 || bam_poly_wrapper(c, mi));
  int def = comp_capture_def_scope(c, mi);
  int original = !copy && !def ? cplan_alias_original(c, mi) : -1;
  /* Without a parent lookup or a changing receiver class there is
     no other origin to distinguish for the same object. */
  if (o.cls >= 0 && !class_has_subclass(c, o.cls) && !c->classes[o.cls].is_singleton_of &&
      an_calls_named_first(c, "super_method") < 0) o = (MethodOrigin){ .cls = -1 };
  if (!copy && !def && original < 0 && o.cls < 0 && !o.self_cls && o.boxed <= 0) return 0;
  if (original >= 0) buf_printf(b, "sp_bm_set_alias_target((sp_int)(uintptr_t)&%s, ", mc_method(c, &c->scopes[original]));
  else if (copy) buf_printf(b, "sp_bm_copy_definition(_t%d, ", source);
  else {
    buf_puts(b, "sp_bm_set_definition(");
    if (def) buf_printf(b, "&_sp_def_%d", def);
    else buf_puts(b, "NULL");
    buf_puts(b, ", ");
  }
  emit_method_origin(c, mi, o, b);
  buf_puts(b, ", ");
  return 1;
}

/* The UnboundMethod copy of the Method in _t<tvu> (its ident read ahead into
   _i<tvu>) for a known target tmu. */
static void emit_unbind_copy(Compiler *c, int mnu, int tmu, int tvu, Buf *b) {
  const char *pp = proc_params_arg(method_proc_params(c, tmu));
  /* (a boxed receiver's wrapper renders by its receiver's class, the one
     the source Method holds: emit_method_desc_by_recv) */
  int tbu = bam_poly_wrapper(c, tmu) ? ++g_tmp : 0;
  if (tbu)
    buf_printf(b, "({ sp_RbVal _t%d = _t%d->held ? sp_PolyArray_get((sp_PolyArray *)_t%d->self, 0) : sp_box_nil(); ",
               tbu, tvu, tvu);
  int definition = emit_method_definition(c, tmu, tvu, (MethodOrigin){ .cls = -1 }, b);
  buf_puts(b, "sp_bm_set_group(sp_bm_set_ident(");
  if (pp) buf_puts(b, "sp_bm_set_proc_params(");
  buf_printf(b, "sp_bm_set_unbound(sp_bm_set_abi(sp_bound_method_new_d(NULL, SP_BM_SELF_NONE, _t%d->fn, _t%d->name, _t%d->arity, ", tvu, tvu, tvu);
  /* (and a wrapper's name is the builtin's or the accessor's, not the __bam_N the maker's argument was renamed to) */
  const char *usym = method_sym_arg(c, mnu);
  if (usym && (tbu || strncmp(usym, "__bam_", 6) == 0)) usym = bam_builtin_sym(c, tmu, usym);
  emit_method_desc_args(c, mnu, tmu, -1, usym, (MethodDescArgs){ .unbound = 1, .recv = tbu, .source = tvu }, b);
  buf_printf(b, "), 0, _t%d->legacy_int_abi, _t%d->legacy_sig, _t%d->legacy_fixed, _t%d->legacy_rest, _t%d->legacy_ret, _t%d->poly_abi, _t%d->poly_fixed))", tvu, tvu, tvu, tvu, tvu, tvu, tvu);
  if (pp) buf_printf(b, ", %s)", pp);
  buf_printf(b, ", _i%d), _t%d->aliases, _t%d->hkey)", tvu, tvu, tvu);
  if (definition) buf_puts(b, ")");
  if (tbu) buf_puts(b, "; })");
}

static void emit_held_method_nil_test(int tr, const char *reader, Buf *b) {
  char hd[96];
  snprintf(hd, sizeof hd, nomethod_head(reader), reader);
  buf_printf(b, "if (!_t%d) sp_raise_cls(\"NoMethodError\", \"%s nil\"); ", tr, hd);
}
/* The opening `({ sp_BoundMethod *_t<tr> = recv; ` of a version entry's
   Method reader that takes no operands, rooted, with its nil test */
static void emit_held_method_open(Compiler *c, int recv, int tr, const char *reader, Buf *b) {
  buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", recv, tr, " ", b);
  emit_held_method_nil_test(tr, reader, b);
}

/* Method#unbind: the same target with no self, re-rendered as an
   UnboundMethod (#3249). */
int emit_op_method_unbind(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int mnu = method_recv_node(c, recv);
  int tmu = mnu >= 0 ? method_obj_target_mi(c, mnu) : -1;
  /* (a capture that may have bound a subclass's method, cplan_method_family: the descriptor of the one it holds) */
  int held[2 * (VER_MAX_ARMS + 1)], nh = 0;
  if (tmu >= 0 && cplan_method_family(c, mnu) && !(nh = method_held_targets(c, x->id, tmu, mnu, held))) return 0;
  /* (a target that is an entry over late layers stands for whichever method its run picked: the source Method's own
     owner, parameters and file are that method's, not the entry's) */
  if (tmu >= 0 && c->scopes[tmu].entry != ENTRY_NONE) tmu = -1;
  int tvu = ++g_tmp;
  /* The copy's allocation can collect the source before the remaining
     descriptor fields are read, in either C argument evaluation order. */
  emit_held_method_open(c, recv, tvu, "unbind", b);
  /* (an UnboundMethod has no #unbind, as emit_receiver_open says for #receiver) */
  buf_printf(b, "if (_t%d->unbound) sp_raise_poly_nomethod0(\"unbind\", sp_box_obj(_t%d, SP_BUILTIN_METHOD)); ", tvu, tvu);
  /* When the target is known only at run time, keep the held Method's
     descriptor or template, as for a boxed Method. */
  if (!nh && tmu < 0) {
    buf_printf(b, "sp_bm_unbind(_t%d); })", tvu);
    return 1;
  }
  buf_printf(b, "const char *_i%d = sp_bm_unbind_ident(_t%d); ", tvu, tvu);
  if (!nh) emit_unbind_copy(c, mnu, tmu, tvu, b);
  for (int i = 0; i < nh; i++) {
    if (i < nh - 1) buf_printf(b, "_t%d->fn == (sp_int)(uintptr_t)&%s ? ", tvu, mc_method(c, &c->scopes[held[i]]));
    emit_unbind_copy(c, mnu, held[i], tvu, b);
    if (i < nh - 1) buf_puts(b, " : ");
  }
  buf_puts(b, "; })");
  return 1;
}

/* The Method of the method pmip, one step up the chain of the Method in temp _t<tvp>, bound to its receiver: a
   yielding target is called through the clone that is emitted for it (#3399). */
static void emit_super_method_value_cls(Compiler *c, int tvp, int pmip, int sup_unb, const char *self, int self_cls, int taken, Buf *b);
/* (set while a boxed capture's class-side parent is made: the source Method is the wrapper's, bound to its receiver,
   where the class method's parent binds none) */
static int g_super_rb_none = 0;
static void emit_super_method_value_on(Compiler *c, int recv, int tvp, int pmip, int sup_unb, const char *self, Buf *b) {
  const int pfi = scope_proc_form_of(c, pmip), fmip = pfi >= 0 ? pfi : pmip;
  int dflt = c->scopes[fmip].class_id, known = method_node_recv_class(c, recv, -1);
  /* Specialize the printable descriptor for small families. The thunk reads
     the saved class even when the descriptor has no static lookup class. */
  int nds = 0;
  const int *ds = !sup_unb && !self && known < 0 && dflt >= 0 && cmethod_takes_self_cls(c, &c->scopes[fmip])
                    ? comp_descendants(c, dflt, &nds) : NULL;
  if (!ds || nds > 32) nds = 0;
  int *arm = nds ? sp_xmalloc(sizeof(int) * (size_t)nds) : NULL, na = 0;
  for (int i = 0; i < nds; i++) if (ds[i] != dflt) arm[na++] = ds[i];   /* (a copy: the thunks may add classes) */
  for (int i = 0; i < na; i++) {
    buf_printf(b, "(_t%d->self_kind == SP_BM_SELF_CLASS && _t%d->self_cls == %d ? ", tvp, tvp, arm[i]);
    emit_super_method_value_cls(c, tvp, pmip, sup_unb, self, arm[i], arm[i], b);
    buf_puts(b, " : ");
  }
  emit_super_method_value_cls(c, tvp, pmip, sup_unb, self, known >= 0 ? known : dflt, known, b);
  for (int i = 0; i < na; i++) buf_puts(b, ")");
  free(arm);
}
/* (taken: the class the source Method was looked up on, -1 where not known) */
static void emit_super_method_value_cls(Compiler *c, int tvp, int pmip, int sup_unb, const char *self, int self_cls, int taken, Buf *b) {
  const int pfi = scope_proc_form_of(c, pmip), fmip = pfi >= 0 ? pfi : pmip;
  const char *pp = proc_params_arg(method_proc_params(c, pmip));
  const Scope *parent = &c->scopes[pmip];
  int owner = parent->origin_module_ci ? parent->origin_module_ci - 1 : parent->class_id;
  MethodOrigin origin = { .cls = sup_unb ? -1 : owner };
  int definition = emit_method_definition(c, pmip, 0, origin, b);
  char idbuf[METHOD_IDENT_CAP];
  const char *ident = scope_of_accessor(parent) ? method_wrapper_ident(c, -1, pmip, sup_unb, idbuf, sizeof idbuf) : NULL;
  emit_wrapper_ident_open(b, ident);
  int keep_class = !sup_unb && c->scopes[pmip].is_cmethod && (taken >= 0 || !self);
  if (keep_class) buf_puts(b, "sp_bm_set_self_class(");
  if (pp) buf_puts(b, "sp_bm_set_proc_params(");
  buf_puts(b, sup_unb ? "sp_bm_set_unbound(" : "");
  if (self) buf_printf(b, "sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new_d(%s, (sp_int)(uintptr_t)&", self);
  else buf_printf(b, "sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new_d(_t%d->self, _t%d->self_kind, (sp_int)(uintptr_t)&", tvp, tvp);
  buf_puts(b, mc_method(c, &c->scopes[fmip]));
  buf_puts(b, ", ");
  emit_str_literal(b, comp_scope_user_name(&c->scopes[pmip]));
  emit_scope_arity_arg(c, pmip, b);
  buf_puts(b, ", ");
  /* (a class method's parent names the class the source Method was taken on ahead of its owner, `C(P).tag`) */
  int from = !sup_unb && c->scopes[pmip].is_cmethod ? taken : -1;
  emit_method_desc_args(c, -1, pmip, from, comp_scope_user_name(&c->scopes[pmip]), (MethodDescArgs){ .unbound = sup_unb }, b);
  buf_puts(b, ")");
  { char _s[8 * 64 + 1]; int _fx = 0, _rs = 0, _rt = 0, _pf = 0, _prt = 0;
    int _ab = method_legacy_int_abi(c, fmip, !sup_unb, _s, sizeof _s, &_fx, &_rs, &_rt);
    int _pa = method_poly_abi(c, fmip, !sup_unb, &_pf, &_prt);
    char _rbb[32]; snprintf(_rbb, sizeof _rbb, "_t%d->recv_bound", tvp);
    if (g_super_rb_none) snprintf(_rbb, sizeof _rbb, "0");
    /* the parent's binding is the source Method's: an instance method
       is receiver-bound, a class method is not */
    int _prb = c->scopes[pmip].class_id >= 0 && !c->scopes[pmip].is_cmethod;
    int _tmin = 0, _tmax = 0;
    const char *_th = sup_unb ? NULL : emit_method_thunk(c, fmip, _prb, self_cls, &_tmin, &_tmax);
    emit_bm_abi_args(b, _rbb, _ab, _s, _fx, _rs, _ab ? _rt : _prt, _pa, _pf, _th, _tmin, _tmax); }
  if (sup_unb) buf_puts(b, ")");
  if (pp) buf_printf(b, ", %s)", pp);
  if (keep_class && taken < 0) buf_printf(b, ", sp_bm_self_class(_t%d))", tvp);
  else if (keep_class) buf_printf(b, ", ((sp_Class){%d, NULL}))", taken);
  emit_wrapper_ident_close(b, ident);
  if (definition) buf_puts(b, ")");
}
typedef struct { int recv, source, unbound; const char *self; } SuperCapture;
static void emit_super_capture_arm(Compiler *c, const CplanClassArm *a, int mi, Buf *b, void *ud) {
  SuperCapture *sc = ud;
  if (mi < 0 || mi == a->mi) buf_puts(b, "(sp_BoundMethod *)NULL");
  else emit_super_method_value_on(c, sc->recv, sc->source, mi, sc->unbound, sc->self, b);
}

static void emit_super_target(Compiler *c, int parent, SuperCapture sc, Buf *b) {
  if (parent == CPLAN_ARM_NONE) buf_puts(b, "(sp_BoundMethod *)NULL");
  else if (parent == CPLAN_SUPER_UNMODELED)
    buf_puts(b, "(sp_raise_cls(\"NotImplementedError\", \"spinel: super_method of a dynamic instance_method capture with an unresolved parent is not modeled\"), (sp_BoundMethod *)NULL)");
  else if (c->scopes[parent].entry) {
    CplanClassArm a = { .kind = CP_CARM_ENTRY, .mi = parent };
    emit_arm_value(c, -1, &a, emit_super_capture_arm, &sc, b);
  }
  else emit_super_method_value_on(c, sc.recv, sc.source, parent, sc.unbound, sc.self, b);
}

static void emit_super_method_of(Compiler *c, int recv, int tvp, int pmip, Buf *b) {
  emit_super_target(c, pmip, (SuperCapture){ recv, tvp, method_expr_kind(c, recv) == MK_UNBOUND, NULL }, b);
}

/* The parent of a class's class method a boxed capture's wrapper may hold (`k.method(:read)` on a Class value):
   up is CPLAN_ARM_NONE where nothing is behind it, WRAPPER_UP_BUILTIN where a builtin's method is (Class's own
   `name`), whose Method no capture made, and CPLAN_SUPER_UNMODELED where the parent has versions or no function, or cmethod_step_unmodeled says so */
enum { WRAPPER_UP_BUILTIN = -1000 };
typedef struct { int cls, up; } WrapperParent;
/* Is a builtin's method behind the last class method of the name in cls's class chain: a class method of the builtin
   class it is under, or an instance method of Class or Module? */
static int cmethod_behind_is_builtin(Compiler *c, int cls, const char *sym) {
  int self = 0;
  const char *root = comp_super_builtin_root(c, cls, &self);
  return !root || builtin_singleton(root, sym, BSG_ANY).any ||
         builtin_super_owner(comp_class_is_module(c, &c->classes[cls]) ? "Module" : "Class", sym, 0);
}
/* Is the step from class method cm to its parent up (CPLAN_ARM_NONE: none) one the class value's super_method cannot
   take: a module extended into a class on the way has the name (a class's own method takes the place of the copy the
   extend made), or the parent's body depends on the class it runs on (instance variables, `new`, a class method k has
   its own of), which its function takes from its own class and not from the class value k? */
static int cmethod_step_unmodeled(Compiler *c, int k, int cm, int up, const char *sym) {
  int stop = up >= 0 ? c->scopes[up].class_id : -1;
  static const NodeKind iv[] = { NK_InstanceVariableReadNode, NK_InstanceVariableWriteNode, NK_InstanceVariableOperatorWriteNode,
                                 NK_InstanceVariableOrWriteNode, NK_InstanceVariableAndWriteNode, NK_InstanceVariableTargetNode };
  int has_new = 0;
  if (up >= 0 && stop != k && (nt_subtree_has_any_kind(c->nt, c->scopes[up].def_node, iv, (int)(sizeof iv / sizeof *iv)) ||
                               cmethod_needs_specialization(c, up, k, stop, &has_new) || has_new)) return 1;
  for (int j = c->scopes[cm].class_id, g = 0; j >= 0 && j != stop && g < c->nclasses; j = c->classes[j].parent, g++)
    for (int e = 0; e < c->classes[j].nextended_mods; e++) {
      int m = comp_method_in_class(c, c->classes[j].extended_mods[e], sym);
      if (m >= 0 && c->scopes[m].def_node != c->scopes[cm].def_node) return 1;
    }
  return 0;
}
/* The parents of the wrapper `mi`, one per class that has the method, *n of them. NULL where there is none. The
   caller frees it. */
static WrapperParent *wrapper_cmethod_parents(Compiler *c, int mi, int *n) {
  const NodeTable *nt = c->nt;
  int dn = c->scopes[mi].def_node, site = dn >= 0 ? (int)nt_int(nt, dn, "bam_site", 0) - 1 : -1, nk;
  const char *sym = dn >= 0 ? nt_str(nt, dn, "bam_sym") : NULL;
  *n = 0;
  if (site < 0 || !sym) return NULL;
  const PolyCand *ks = wrapper_cmethod_classes(c, sym, &nk);
  if (nk <= 0) return NULL;
  WrapperParent *r = sp_xmalloc(sizeof *r * (size_t)nk);
  for (int i = 0; i < nk; i++) {
    int k = ks ? ks[i].cls : i, cm = cplan_cmethod_target(c, site, k, sym, CT_CAPTURE), up;
    if (cm < 0) continue;
    int ok = cplan_boxed_super_step(c, cm, &up);
    /* (a version's cell is written for the readers the plan knows, which this is none of) */
    if (!ok || (up >= 0 && c->scopes[up].entry)) up = CPLAN_SUPER_UNMODELED;
    else if (ok < 0 || up < 0) up = cmethod_behind_is_builtin(c, k, sym) ? WRAPPER_UP_BUILTIN : CPLAN_ARM_NONE;
    if (up != WRAPPER_UP_BUILTIN && up != CPLAN_SUPER_UNMODELED && cmethod_step_unmodeled(c, k, cm, up, sym))
      up = CPLAN_SUPER_UNMODELED;
    r[(*n)++] = (WrapperParent){ k, up };
  }
  if (!*n) { free(r); return NULL; }
  return r;
}
/* `cond ? parent : ` for each class cup names, on the boxed receiver _t<trv> the wrapper Method _t<tvp> holds: the
   parent bound to the class value, `Parent(Root).read`, the class the capture was taken on its self */
static void emit_wrapper_cmethod_supers(Compiler *c, const WrapperParent *cup, int ncup, int src, int tvp, int trv, Buf *b) {
  /* (an UnboundMethod has let go of the class value that tells the parent) */
  if (ncup > 0)
    buf_printf(b, "_t%d && _t%d->unbound ? (sp_raise_cls(\"NotImplementedError\", \"spinel: super_method of an UnboundMethod of a class value's method is not supported\"), (sp_BoundMethod *)NULL) : ", tvp, tvp);
  for (int i = 0; i < ncup; i++) {
    int k = cup[i].cls, up = cup[i].up;
    buf_printf(b, "_t%d.tag == SP_TAG_CLASS && _t%d.cls_id == %d ? ", trv, trv, k);
    if (up == CPLAN_ARM_NONE) buf_puts(b, "(sp_BoundMethod *)NULL");
    else if (up == CPLAN_SUPER_UNMODELED) buf_puts(b, "(sp_raise_cls(\"NotImplementedError\", \"spinel: super_method of a class value's method whose parent Spinel does not resolve is not supported\"), (sp_BoundMethod *)NULL)");
    else if (up < 0) buf_puts(b, "(sp_raise_cls(\"NotImplementedError\", \"spinel: Method#super_method of a class method whose parent is a builtin's is not supported\"), (sp_BoundMethod *)NULL)");
    else {
      g_super_rb_none = 1;
      emit_super_method_value_cls(c, tvp, up, 0, "NULL, SP_BM_SELF_NONE", k, k, b);
      g_super_rb_none = 0;
    }
    buf_puts(b, " : ");
  }
}

/* The wrappers of the program's boxed captures (`k.method(:read)`) of a name some class has a class method of, *n of
   them: found once, and again only where the tables grew, not at each super_method. */
static const int *cmethod_wrappers(Compiler *c, int *n) {
  static const Compiler *of;
  static int nodes, nscopes, count, cap, *v;
  if (of != c || nodes != c->nt->count || nscopes != c->nscopes) {
    of = c; nodes = c->nt->count; nscopes = c->nscopes; count = 0;
    char *seen = sp_xcalloc((size_t)c->nscopes + 1, 1);
    for (int a = an_calls_named_first(c, "method"); a >= 0; a = an_calls_named_next(a)) {
      int mi = is_method_obj_call(c, a) && method_expr_kind(c, a) != MK_UNBOUND ? method_obj_target_mi(c, a) : -1, nk = 0;
      if (mi < 0 || seen[mi] || !bam_poly_wrapper(c, mi)) continue;
      seen[mi] = 1;
      int dn = c->scopes[mi].def_node;
      const char *sym = dn >= 0 ? nt_str(c->nt, dn, "bam_sym") : NULL;
      if (sym) wrapper_cmethod_classes(c, sym, &nk);
      if (nk <= 0) continue;
      SP_VEC_ENSURE(v, cap, count + 1, 8);
      v[count++] = mi;
    }
    free(seen);
  }
  *n = count;
  return v;
}

/* Boxed values and typed locals can both lose their unique capture
   site. Dispatch by the function and binding the Method actually holds. */
static int emit_held_super_method(Compiler *c, int recv, int boxed, Buf *b) {
  CplanBoxedSuper *arm;
  int n = cplan_boxed_super_methods(c, recv, &arm);
  /* (a boxed Method may hold a boxed capture's wrapper of a class method, `[k.method(:read)].first`: its parent is
     the class value's, by the class the wrapper holds) */
  int nw = 0, nwr = 0;
  const int *wr = boxed ? cmethod_wrappers(c, &nwr) : NULL;
  int *wm = sp_xcalloc((size_t)nwr + 1, sizeof *wm), *ncup = sp_xcalloc((size_t)nwr + 1, sizeof *ncup);
  WrapperParent **wcup = sp_xcalloc((size_t)nwr + 1, sizeof *wcup);
  for (int i = 0; i < nwr; i++) {
    /* (a capture only asked what it is, `k.method(:read).arity`, has a wrapper the C does not write, and no Method
       holds it) */
    if (!scope_written(c, &c->scopes[wr[i]])) continue;
    WrapperParent *cup = wrapper_cmethod_parents(c, wr[i], &ncup[nw]);
    if (!cup) continue;
    wm[nw] = wr[i]; wcup[nw++] = cup;
  }
  if (!n && !nw) { free(arm); free(wm); free(ncup); free(wcup); return 0; }
  int tv = boxed ? ++g_tmp : 0, tvp = ++g_tmp;
  if (boxed) {
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_BoundMethod *_t%d = _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD ? (sp_BoundMethod *)_t%d.v.p : NULL; "
                  "sp_box_nullable_obj((void *)(",
               tv, tvp, tv, tv, tv);
  }
  else emit_held_method_open(c, recv, tvp, "super_method", b);
  /* One function arm can cover captures on several subclasses. Only
     the value at this use can establish the receiver for the parent. */
  for (int i = 0; i < n; i++) {
    buf_printf(b, "_t%d && %s_t%d->unbound && ", tvp, arm[i].unbound ? "" : "!", tvp);
    char self[80];
    if (arm[i].held) {
      buf_printf(b, "sp_bm_super_fn(_t%d)", tvp);
      snprintf(self, sizeof self, "sp_bm_target_self(_t%d), _t%d->self_kind", tvp, tvp);
    }
    else buf_printf(b, "_t%d->fn", tvp);
    buf_printf(b, " == (sp_int)(uintptr_t)&%s ? ", mc_method(c, &c->scopes[arm[i].fn]));
    SuperCapture sc = { recv, tvp, arm[i].unbound, arm[i].held ? self : NULL };
    emit_super_target(c, arm[i].parent, sc, b);
    buf_puts(b, " : ");
  }
  for (int w = 0; w < nw; w++) {
    int trv = ++g_tmp;
    buf_printf(b, "_t%d && _t%d->fn == (sp_int)(uintptr_t)&%s ? ({ sp_RbVal _t%d = _t%d->held ? sp_PolyArray_get((sp_PolyArray *)_t%d->self, 0) : sp_box_nil(); ",
               tvp, tvp, mc_method(c, &c->scopes[wm[w]]), trv, tvp, tvp);
    emit_wrapper_cmethod_supers(c, wcup[w], ncup[w], recv, tvp, trv, b);
    buf_puts(b, "(sp_BoundMethod *)NULL; }) : ");
    free(wcup[w]);
  }
  if (boxed) buf_printf(b, "(sp_raise_nomethod(sp_nomethod_msg(\"super_method\", _t%d)), (sp_BoundMethod *)NULL)), SP_BUILTIN_METHOD); })", tv);
  else buf_puts(b, "(sp_raise_cls(\"NotImplementedError\", \"spinel: Method#super_method of a local that may hold more than one method is not supported\"), (sp_BoundMethod *)NULL); })");
  free(arm); free(wm); free(ncup); free(wcup);
  return 1;
}

/* A boxed receiver's initial capture holds a wrapper. Select its
   parent by the receiver class. Each subsequent super_method sees
   a regular Method and uses the saved function directly. */
static int emit_poly_capture_super_method(Compiler *c, int src, Buf *b) {
  const NodeTable *nt = c->nt;
  int mn = method_recv_node(c, src), mi = mn >= 0 ? method_obj_target_mi(c, mn) : -1;
  if (mi < 0 || !bam_poly_wrapper(c, mi) || method_expr_kind(c, src) == MK_UNBOUND) return 0;
  /* (a local holding a super_method's Method is no capture: its source is not read again) */
  if (nt_kind(nt, mn) == NK_CallNode && is_super_method_name(nt_str(nt, mn, "name"))) return 0;
  int na, live = 0;
  CplanClassArm *arms = cplan_poly_capture_classes(c, mi, &na);
  for (int i = 0; i < na; i++) {
    if (arms[i].kind != CP_CARM_METHOD) continue;
    if (arms[i].mi < 0) { arms[i].mi = CPLAN_ARM_NONE; continue; }
    int up;
    int ok = cplan_boxed_super_step(c, arms[i].mi, &up);
    if (!ok) { free(arms); return 0; }
    if (ok < 0) up = CPLAN_ARM_NONE;
    arms[i].mi = up;
    if (up >= 0) live = 1;
  }
  /* (the class side: a Class value's capture of its class method, `k.method(:read)`, whose parent is the
     superclass's class method, as the capture's source arm (emit_capture_source) names it) */
  int ncup;
  WrapperParent *cup = wrapper_cmethod_parents(c, mi, &ncup);
  if (!live && !ncup) { free(arms); return 0; }
  int tvp = ++g_tmp, trv = ++g_tmp;
  buf_printf(b, "({ sp_BoundMethod *_t%d = ", tvp);
  emit_expr(c, src, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = _t%d && _t%d->held ? sp_PolyArray_get((sp_PolyArray *)_t%d->self, 0) : sp_box_nil(); ",
             tvp, trv, tvp, tvp, tvp);
  for (int i = 0; i < na; i++) {
    if (arms[i].kind != CP_CARM_METHOD) continue;
    int up = arms[i].mi;
    if (up == CPLAN_ARM_NONE) continue;
    char self[96];
    snprintf(self, sizeof self, "_t%d.v.p, SP_BM_SELF_OBJ", trv);
    emit_bam_cls_test(c, trv, arms[i].cls, b); buf_puts(b, " ? ");
    emit_super_target(c, up, (SuperCapture){ src, tvp, 0, self }, b);
    buf_puts(b, " : ");
  }
  emit_wrapper_cmethod_supers(c, cup, ncup, src, tvp, trv, b);
  buf_puts(b, "(sp_BoundMethod *)NULL; })");
  free(arms); free(cup);
  return 1;
}

/* Is def node dn written under a condition of its body (an if, an unless, a case, a loop, a rescue), short of the
   class or module body it is in? */
static int super_method_def_under_cond(Compiler *c, int dn) {
  int n = 0;
  const int *par = elab_node_parents(c, &n);
  for (int q = dn < n ? par[dn] : -1; q >= 0 && q < n; q = par[q]) {
    NodeKind k = nt_kind(c->nt, q);
    if (nt_is_class_mod_def_kind(k) || k == NK_SingletonClassNode || nt_is_block_kind(k) || k == NK_LambdaNode) return 0;
    if (nt_is_cond_kind(k) || k == NK_WhileNode || k == NK_UntilNode || k == NK_RescueNode ||
        k == NK_AndNode || k == NK_OrNode)
      return 1;
  }
  return 0;
}
/* The module, among those class method mi's class includes, that defines mi's name only under a condition the run
   time decides (a lone def lowered to a dispatcher, cond_lone_disp, or one its module's body writes under a
   condition), or -1. Whether the module has the method where super_method asks is the branch's, which no cell of
   the Method's lookup reads. */
static int super_method_cond_module(Compiler *c, int mi) {
  const Scope *s = &c->scopes[mi];
  const char *name = s->name ? comp_scope_user_name(s) : NULL;
  if (!name || s->is_cmethod || s->class_id < 0) return -1;
  const ClassInfo *ci = &c->classes[s->class_id];
  for (int i = 0; i < ci->nincluded_mods; i++) {
    int m = ci->included_mods[i];
    for (int k = 1; m >= 0 && k < c->nscopes; k++) {
      const Scope *t = &c->scopes[k];
      if (t->class_id == m && !t->is_cmethod && t->name && t->def_node >= 0 && sp_streq(comp_scope_user_name(t), name) &&
          (nt_int(c->nt, t->def_node, "cond_lone_disp", 0) || super_method_def_under_cond(c, t->def_node)))
        return m;
    }
  }
  return -1;
}
/* Start above the captured definition. Read the parent's version cells
   at this lookup and bind the result to the original receiver. */
int emit_op_method_super_method(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int mnp = method_recv_node(c, recv);
  int imip = mnp >= 0 ? method_bound_copy(c, recv, method_obj_target_mi(c, mnp)) : -1;
  int cmod = imip >= 0 ? super_method_cond_module(c, imip) : -1;
  if (cmod >= 0) {
    emit_held_method_open(c, recv, ++g_tmp, "super_method", b);
    buf_printf(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: Method#super_method past %s#%s, which %s defines under a "
                  "condition only the run time decides, is not supported\"); (sp_BoundMethod *)NULL; })",
               c->classes[c->scopes[imip].class_id].name, comp_scope_user_name(&c->scopes[imip]), c->classes[cmod].name);
    return 1;
  }
  /* A capture on self may have bound an override. The saved function
     determines which class to start above, just as for an escaped Method. */
  if (imip >= 0 && (c->scopes[imip].entry == ENTRY_NONE || cplan_versioned_capture(c, imip)) &&
      cplan_method_family(c, mnp)) {
    if (emit_held_super_method(c, recv, 0, b)) return 1;
    unsupported_feature(c, x->id, "Method#super_method of a capture that may bind a subclass's method, whose parent a method body redefines");
    return 0;
  }
  int to[2 * (VER_MAX_ARMS + 1)], tests[4 * (VER_MAX_ARMS + 1)], after_own = 0;
  int n = imip >= 0 ? cplan_super_method_arms(c, imip, to, tests, &after_own) : 0;
  /* (the plan's arms: after the arm the Method is of, which its function tells, the next that is live; or the first) */
  if (n > 0 && after_own) {
    int tvp = ++g_tmp, tr = ++g_tmp, own = ++g_tmp;
    emit_held_method_open(c, recv, tvp, "super_method", b);
    buf_printf(b, "sp_BoundMethod *_t%d = NULL; int _t%d = 0;\n", tr, own);
    for (int i = 0; i < n; i++) {
      const int *t = &tests[2 * i];
      if (to[i] == CPLAN_ARM_NONE) {
        /* A live undef after the captured owner ends lookup at nil. */
        if (t[0] >= 0 || t[1] >= 0) {
          buf_printf(b, "if (!_t%d && _t%d && _t%d <= %d && (", tr, own, own, i);
          emit_arm_cells_test(c, t, b);
          buf_printf(b, ")) _t%d = %d;\n", own, n);
        }
        continue;
      }
      const int pf = scope_proc_form_of(c, to[i]), fm = pf >= 0 ? pf : to[i];
      int next = cplan_super_method_next(c, tests, n, i);
      buf_printf(b, "if (!_t%d) { if (!_t%d) { if (_t%d->fn == (sp_int)(uintptr_t)&%s) _t%d = %d; } else if (_t%d <= %d) ",
                 tr, own, tvp, mc_method(c, &c->scopes[fm]), own, next, own, i);
      if (t[0] >= 0 || t[1] >= 0) {
        buf_puts(b, "if (");
        emit_arm_cells_test(c, t, b);
        buf_puts(b, ") ");
      }
      buf_printf(b, "{ _t%d = ", tr);
      emit_super_method_of(c, recv, tvp, to[i], b);
      buf_puts(b, "; } }\n");
    }
    buf_printf(b, "_t%d; })", tr);
    return 1;
  }
  if (n > 0) {
    int tvp = ++g_tmp;
    emit_held_method_open(c, recv, tvp, "super_method", b);
    if (n == 1 && tests[0] < 0 && tests[1] < 0) {
      emit_super_method_of(c, recv, tvp, to[0], b);
      buf_puts(b, "; })");
    }
    else {
      int tr = ++g_tmp;
      buf_printf(b, "sp_BoundMethod *_t%d; ", tr);
      for (int i = 0; i < n; i++) {
        if (i) buf_puts(b, "else ");
        const int *t = &tests[2 * i];
        if (t[0] >= 0 || t[1] >= 0) {
          buf_puts(b, "if (");
          emit_arm_cells_test(c, t, b);
          buf_puts(b, ") ");
        }
        buf_printf(b, "{ _t%d = ", tr);
        emit_super_method_of(c, recv, tvp, to[i], b);
        buf_puts(b, "; }\n");
      }
      buf_printf(b, "_t%d; })", tr);
    }
  }
  else if (emit_poly_capture_super_method(c, recv, b)) return 1;
  else if (imip < 0 && (mnp < 0 || nt_name_is(c->nt, mnp, SYM_SUPER_METHOD)) &&
           emit_held_super_method(c, recv, 0, b)) return 1;
  else {
    /* A local some write of which names a method, and that may hold another
       (method_recv_node declines it), has no one parent to bind: the call
       raises where it runs. It answered nil, or the parent of the method
       the local did not hold. */
    const NodeTable *nt = c->nt;
    int *mns = NULL, src = recv;
    /* a copy or a re-binding holds what its receiver holds (`m.dup`), as
       method_recv_node sees through it */
    for (const char *wn; nt_kind(nt, src) == NK_CallNode && (wn = nt_str(nt, src, "name")) &&
         (is_object_copy(wn) || sp_streq(wn, "unbind") || sp_streq(wn, "bind")) &&
         nt_ref(nt, src, "receiver") >= 0; )
      src = nt_ref(nt, src, "receiver");
    int held = mnp < 0 ? method_recv_nodes(c, src, &mns) : 0;
    free(mns);
    /* Even with no next target the receiver can itself be nil. */
    emit_held_method_open(c, recv, ++g_tmp, "super_method", b);
    if (held > 0)
      buf_puts(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: Method#super_method of a local that may hold more than one method is not supported\"); ");
    buf_puts(b, "(sp_BoundMethod *)NULL; })");
  }
  return 1;
}

/* Is argument arg a boxed value of any kind? */
static int rr0_boxed(Compiler *c, int arg) { Repr r = repr_of(c, arg); return r.kind == RK_BOXED && r.as_ty == TY_POLY; }
/* UnboundMethod#bind(obj): the same target with obj as self. */
/* Set while a subclass arm of a family capture's bind is emitted, its
   argument's class tested at run time ahead of it (emit_op_method_bind) */
static int g_bind_owner_tested;
static int emit_method_bind_target(Compiler *c, const BopCtx *x, Buf *b, int t2, int cap, int source) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  /* (cap: the capture that made the UnboundMethod, where recv names none, emit_bind_held) */
  int mn2 = cap >= 0 ? cap : method_recv_node(c, recv);
  if (t2 < 0) return 0;
  /* (a guarded include's copy in a builtin, owned by its module: CRuby binds any value to it, which the copy's body,
     made for the builtin's values, does not take) */
  const char *gown = NULL;
  int grd = cplan_bam_reopen_target(c, t2), goci = grd >= 0 ? bam_owner(c, t2, &gown) : -1;
  TyKind ot = repr_as_ty(c, argv[0]);
  const char *gcls = builtin_class_of_type(ot);
  int gmod = goci >= 0 && comp_class_is_module(c, &c->classes[goci]);
  if (gmod && (!gcls || !sp_streq(gcls, c->classes[c->scopes[grd].class_id].name))) return 0;
  /* (its capture, `(K.include?(M) || raise(NameError, ...); capture)` behind the unbind, runs its test first: the
     bind reads only the method it names) */
  static int guard_done;
  int gsrc = recv;
  for (const char *wn; gmod && nt_kind(nt, gsrc) == NK_CallNode && (wn = nt_str(nt, gsrc, "name")) &&
       (is_object_copy(wn) || sp_streq(wn, "unbind")) && nt_ref(nt, gsrc, "receiver") >= 0; )
    gsrc = nt_ref(nt, gsrc, "receiver");
  int gb = gmod && !guard_done && nt_kind(nt, gsrc) == NK_ParenthesesNode ? nt_ref(nt, gsrc, "body") : -1, gn = 0;
  const int *gst = gb >= 0 && nt_kind(nt, gb) == NK_StatementsNode ? nt_arr(nt, gb, "body", &gn) : NULL;
  if (gn == 2) {
    buf_puts(b, "({ (void)(");
    emit_expr_for_effect(c, gst[0], b);
    buf_puts(b, "); ");
    guard_done = 1;
    int r = emit_method_bind_target(c, x, b, t2, cap, source);
    guard_done = 0;
    buf_puts(b, "; })");
    return r;
  }
  /* A held visibility entry can bind more narrowly than the inherited
     function it calls. Test the saved owner after evaluating obj once,
     keeping the function's original self ABI. */
  int cls = bind_user_owner(c, t2);
  int saved_owner = cap >= 0 && source > 0 && cls >= 0 && !c->classes[cls].is_native_class &&
                    !cplan_rt_site(c, cls) && !method_call_param_shift(c, x->id, t2) && !bam_poly_wrapper(c, t2);
  if (!gmod && !saved_owner && !g_bind_owner_tested && bind_owner_mismatch(c, t2, argv[0], ot)) {
    /* obj of another class: CRuby's TypeError, at bind time, whether or
       not the Method is ever called. It was bound and called as one. */
    buf_puts(b, "({ (void)(");
    emit_expr_for_effect(c, argv[0], b);
    buf_printf(b, "); sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); (sp_BoundMethod *)NULL; })",
               bind_owner_name(c, t2));
    return 1;
  }
  /* the argument a class-owned __bam_ wrapper cannot be proven an instance
     of: bind tests it at run time, as CRuby's does on every object. A
     module's own binds anything, and an ownerless wrapper's is no class's
     test (bind_runtime_check_owner). */
  const char *own = gmod ? NULL : bind_runtime_check_owner(c, t2, argv[0], ot);
  /* (an obj proven by its node that a held bind_call reads from its boxed temp: unboxed after the test, as any) */
  if (!own && cap >= 0 && source > 0 && c->scopes[t2].class_id < 0 && rr0_boxed(c, argv[0]) && !bam_poly_wrapper(c, t2))
    own = bind_owner_name(c, t2);
  /* a boxed obj bound to a method of a class of the program (an UnboundMethod held in a variable, emit_bind_held):
     the run tests it is an instance of the class or of one under it, and keeps its object pointer as the self */
  int user_own = -1;
  { int tc = c->scopes[t2].class_id;
    if (!own && tc >= 0 && rr0_boxed(c, argv[0]) && !comp_class_is_module(c, &c->classes[tc]) &&
        !c->classes[tc].is_builtin_const && !is_builtin_reopen(c->classes[tc].name) && !c->classes[tc].is_native_class &&
        !comp_ty_value_obj(c, ty_object(tc)) && !method_call_param_shift(c, x->id, t2) && !bam_poly_wrapper(c, t2)) {
      user_own = tc;
      own = bind_owner_name(c, t2);
    } }
  if (saved_owner) {
    user_own = cls;
    own = bind_owner_name(c, t2);
  }
  int unproven = own != NULL;
  /* The self a bound Method keeps, by the target's own ABI: a synthesized
     wrapper's leading parameter is its receiver slot, while a class-owned
     method's self follows the reopening's own convention -- a String's
     sp_String * handle, the RbVal a boxed-self reopening takes, the
     class's own value kind. A normal method's leading parameter is an
     argument, not self, and a zero-parameter method has no such slot at
     all, so pnames[0] cannot stand in for either of them. */
  TyKind ot_self = TY_UNKNOWN;
  /* (a String self the ABI takes as its sp_String * handle) */
  int ot_self_handle = 0;
  if (unproven) {
    if (method_call_param_shift(c, x->id, t2)) {
      Repr sr = repr_of_slot(c, scope_local(&c->scopes[t2], c->scopes[t2].pnames[0]));
      ot_self = sr.as_ty;
      ot_self_handle = sr.handle;
    }
    else if (repr_self_handle(c, t2)) { ot_self = TY_STRING; ot_self_handle = 1; }
    else if (user_own >= 0) ot_self = ty_object(user_own);
    else if (bind_user_owner(c, t2) >= 0) ot_self = ty_object(bind_user_owner(c, t2));
    else if (c->scopes[t2].class_id >= 0)
      ot_self = infer_builtin_self(c, c->scopes[t2].class_id);
  }
  /* the self a bound Method keeps, as the `.method` capture's table picks
     it: a rooted pointer (an object, a builtin's box), a String handle,
     or the scalar itself (an Integer, a Symbol, a true or false). A self
     no slot represents -- a poly, a boxed or inline value, a nil whose
     call the wrapper's parameter cannot type -- the bind still declines,
     as it declined every non-object before. */
  Repr rr = repr_of(c, argv[0]);
  const char *self_kind = "SP_BM_SELF_NONE";
  char self_kind_expr[320];
  int self_is_str = 0, self_rooted = 0, poly_self = 0;
  /* (the box a #receiver read back out of a container boxes the self by) */
  TyKind self_box_ty = TY_UNKNOWN;
  /* A boxed receiver's wrapper reads its self back out of a one-element
     PolyArray, and the Method says so, as the `.method` capture holds it */
  int bam_poly = bam_poly_wrapper(c, t2);
  /* A __bam_N wrapper whose parameter takes the string object's face
     reads its self as a sp_String *, so the self slot keeps that handle,
     not the raw bytes pointer -- the `.method` capture's own arm above. */
  int strbuf_self = !bam_poly && method_call_param_shift(c, x->id, t2) &&
    repr_of_slot(c, scope_local(&c->scopes[t2], c->scopes[t2].pnames[0])).handle;
  /* A builtin value the self slot has no kind for (a bignum, a Rational, a Range, a Float, a Time), bound to a method
     that takes its self boxed (Object's, Numeric's): the Method keeps the whole box, as a boxed Float's is kept */
  int tc2 = c->scopes[t2].class_id;
  int cell_self = !unproven && !bam_poly && !strbuf_self && tc2 >= 0 && c->classes[tc2].is_builtin_const &&
                  !method_call_param_shift(c, x->id, t2) && infer_builtin_self(c, tc2) == TY_POLY &&
                  rr.as_ty != TY_STRING && !ty_is_object(ot) && !ty_is_array(rr.as_ty) && !ty_is_hash(rr.as_ty) &&
                  rr.as_ty != TY_NIL && rr.as_ty != TY_POLY && rr.as_ty != TY_UNKNOWN &&
                  (rr.kind == RK_BOXED || (rr.as_ty != TY_BOOL && rr.as_ty != TY_SYMBOL && rr.as_ty != TY_INT));
  if (unproven && !bam_poly) {
    /* the boxed obj answers the instance test; the self it keeps is the
       same value in the ABI's own form -- a scalar kind's payload, an
       object pointer, a String handle. A boxed-self reopening's RbVal
       self has no one kind: the receiver box's tag picks it at run time
       (poly_self). A Float self has no void * slot form, as a typed bind
       declines it too. */
    if (ot_self == TY_INT)         self_kind = "SP_BM_SELF_INT";
    else if (ot_self == TY_BOOL)   self_kind = "SP_BM_SELF_BOOL";
    else if (ot_self == TY_SYMBOL) self_kind = "SP_BM_SELF_SYM";
    else if (ot_self == TY_FLOAT || ot_self == TY_UNKNOWN ||
             ty_is_struct_valued(ot_self) ||
             (ty_is_object(ot_self) && comp_ty_value_obj(c, ot_self))) return 0;
    else if (ot_self == TY_POLY) { self_kind = "SP_BM_SELF_OBJ"; poly_self = 1; }
    /* (a Regexp is the regexp engine's allocation, no GC object to root) */
    else { self_kind = "SP_BM_SELF_OBJ"; self_rooted = ot_self != TY_REGEX; self_box_ty = strbuf_self ? TY_STRING : TY_UNKNOWN; }
  }
  else if (bam_poly) { self_kind = "SP_BM_SELF_OBJ"; self_rooted = 1; }
  else if (strbuf_self) { self_kind = "SP_BM_SELF_OBJ"; self_rooted = 1; self_box_ty = TY_STRING; }
  else if (rr.as_ty == TY_STRING) { self_kind = "SP_BM_SELF_STR"; self_is_str = 1; self_rooted = 1; }
  else if (!cell_self && (ty_is_object(ot) || needs_root(rr.as_ty)) && rr.kind != RK_BOXED && rr.kind != RK_VOBJ) {
    self_kind = "SP_BM_SELF_OBJ"; self_rooted = 1;
    if (ty_is_array(rr.as_ty) || ty_is_hash(rr.as_ty)) self_box_ty = rr.as_ty;
  }
  else if (rr.as_ty == TY_BOOL && rr.kind != RK_BOXED) self_kind = "SP_BM_SELF_BOOL";
  else if (rr.as_ty == TY_SYMBOL && rr.kind != RK_BOXED) self_kind = "SP_BM_SELF_SYM";
  else if (rr.as_ty == TY_INT && rr.kind != RK_BOXED) self_kind = "SP_BM_SELF_INT";
  else if (cell_self) self_kind = "SP_BM_SELF_RBVAL";
  else return 0;
  /* The constructor allocates: hold the fresh `obj` (`...bind(C.new)`)
     in a rooted C temporary across it, or the only reference can be
     swept. Same shape as the `.method` and `.to_proc` captures. */
  int bt = ++g_tmp;
  buf_puts(b, "({ ");
  int tchk = -1;
  if (unproven) {
    /* obj runs once, boxed, and answers the owner's instance test before the
       Method is made -- the box is the self the bam_poly wrapper keeps */
    tchk = ++g_tmp;
    emit_root_boxed_node(c, argv[0], tchk, " ", b);
  }
  if (saved_owner) {
    buf_printf(b, "sp_Class _owner%d = sp_class_nil_p(_t%d->owner) ? (sp_Class){%d, NULL} : _t%d->owner; "
                  "if (_t%d.tag != SP_TAG_OBJ || !sp_poly_is_a(_t%d, _owner%d)) sp_raise_cls(\"TypeError\", "
                  "sp_sprintf(\"bind argument must be an instance of %%s\", sp_class_to_s(_owner%d))); ",
               bt, source, cls, source, tchk, tchk, bt, bt);
  } else if (unproven) {
    buf_puts(b, "if (!(");
    int ocid = user_own >= 0 ? user_own : comp_builtin_class_named(c, own);
    int ucid = user_own >= 0 ? -1 : bind_user_owner(c, t2);
    if (user_own >= 0) buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p && _t%d.cls_id == %d)", tchk, tchk, tchk, user_own);
    /* (a class of the program: its objects and those of the classes below it, by id) */
    else if (ucid >= 0) { buf_printf(b, "_t%d.tag == SP_TAG_OBJ && sp_poly_is_a(_t%d, (sp_Class){%d, NULL})", tchk, tchk, ucid); ocid = -1; }
    else { char _rn[24]; snprintf(_rn, sizeof _rn, "_t%d", tchk); emit_poly_isa_test(c, own, ocid, _rn, 0, b); }
    /* the builtin-name arm above tests the builtin's own tag or cls_id: a
       user class under the owner (`S2 < String` on a reopened String, an
       `A2 < Array` boxed as its Array) is an instance too, by cls_id */
    if (ocid >= 0) {
      char _rn[24]; snprintf(_rn, sizeof _rn, "_t%d", tchk);
      int any = 0;
      for (int k = 0; k < c->nclasses; k++) {
        if (k == ocid || !class_isa_user(c, k, ocid)) continue;
        buf_printf(b, "%s%s.tag == SP_TAG_OBJ && ", any ? " || (" : " || (", _rn);
        if (c->classes[k].ary_root > 0)
          buf_printf(b, "sp_bsub_cls_of(%s) == %d)", _rn, k);
        else buf_printf(b, "%s.cls_id == %d)", _rn, k);
        any = 1;
      }
    }
    buf_printf(b, ")) sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); ", own);
  }
  if (poly_self) {
    /* the tag the receiver box carries picks the kept self's kind: an
       Integer bound into an Object reopening keeps SP_BM_SELF_INT, a
       class value its class record (self_cls below carries its id) */
    snprintf(self_kind_expr, sizeof self_kind_expr,
      "(_t%d.tag == SP_TAG_INT ? SP_BM_SELF_INT : _t%d.tag == SP_TAG_BOOL ? SP_BM_SELF_BOOL : _t%d.tag == SP_TAG_SYM ? SP_BM_SELF_SYM : _t%d.tag == SP_TAG_CLASS ? SP_BM_SELF_CLASS : _t%d.tag == SP_TAG_FLT || _t%d.tag == SP_TAG_BIGINT ? SP_BM_SELF_RBVAL : SP_BM_SELF_OBJ)",
      tchk, tchk, tchk, tchk, tchk, tchk);
    self_kind = self_kind_expr;
  }
  if (bam_poly) {
    /* the receiver rides the self slot inside a one-element PolyArray,
       which the synthesized wrapper reads back as __bam_r[0] */
    int tbr = ++g_tmp;
    if (tchk >= 0) buf_printf(b, "sp_RbVal _t%d = _t%d; ", tbr, tchk);
    else tbr = hold_operand(c, argv[0], TY_POLY, 1, tbr, 1, " ", b);
    buf_printf(b, "void *_t%d = (void *)sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                " sp_PolyArray_push((sp_PolyArray *)_t%d, _t%d); ", bt, bt, bt, tbr);
  }
  else if (cell_self) {
    int tb = ++g_tmp;
    emit_root_boxed_node(c, argv[0], tb, " ", b);
    buf_printf(b, "void *_t%d = sp_bm_rbval_cell(_t%d); SP_GC_ROOT(_t%d); ", bt, tb, bt);
  }
  else {
    int tcell = -1;
    if (poly_self && tchk >= 0) {
      /* a boxed Float or bignum keeps its whole box in an sp_RbVal cell: no
         word in the self slot carries a double, nor a bignum's tag. The constructor's own alloc may
         collect, so the cell rides a rooted temp across it. */
      tcell = ++g_tmp;
      buf_printf(b, "void *_t%d = _t%d.tag == SP_TAG_FLT || _t%d.tag == SP_TAG_BIGINT ? sp_bm_rbval_cell(_t%d) : (void *)NULL; SP_GC_ROOT(_t%d); ",
                 tcell, tchk, tchk, tchk, tcell);
    }
    buf_printf(b, "void *_t%d = (void *)(", bt);
    if (tchk >= 0) {
      char _rn[24]; snprintf(_rn, sizeof _rn, "_t%d", tchk);
      if (poly_self)
        /* the payload word the self's tag-kind reads: the object pointer,
           the bool, or the int/sym value; a Float its RbVal cell; a class
           the SP_BM_SELF_CLASS convention (a name where only the name
           identifies it, NULL under the class id self_cls carries); a
           nil NULL, as a nil self reads as nil */
        buf_printf(b, "(_t%d.tag == SP_TAG_BOOL ? (void *)(sp_int)_t%d.v.b : _t%d.tag == SP_TAG_INT || _t%d.tag == SP_TAG_SYM ? (void *)_t%d.v.i : _t%d.tag == SP_TAG_FLT || _t%d.tag == SP_TAG_BIGINT ? _t%d : _t%d.tag == SP_TAG_CLASS ? (_t%d.cls_id == SP_CLASS_BY_NAME ? (void *)_t%d.v.s : (void *)NULL) : _t%d.tag == SP_TAG_NIL ? (void *)NULL : (void *)_t%d.v.p)",
                   tchk, tchk, tchk, tchk, tchk, tchk, tchk, tcell, tchk, tchk, tchk, tchk, tchk);
      else
        emit_unbox_repr(c, repr_rendered(c, ot_self, ot_self_handle), _rn, b);
    }
    else if (strbuf_self) emit_strbuf_handle_of(c, argv[0], b);
    else emit_expr(c, argv[0], b);
    buf_puts(b, "); ");
    if (self_rooted) buf_printf(b, "SP_GC_ROOT%s(_t%d); ", self_is_str ? "_STR" : "", bt);
  }
  const char *pp = proc_params_arg(method_proc_params(c, t2));
  /* a synthesized __bam_N forwarder is an implementation detail: the name
     the Method reports, and the identity two binds of one method share,
     are the builtin's own (bam_sym, method_wrapper_ident), as the unbound
     capture stamps them */
  const char *osym = bam_builtin_sym(c, t2, method_sym_arg(c, mn2));
  char idb[METHOD_IDENT_CAP];
  const char *ident = method_wrapper_ident(c, mn2, t2, 0, idb, sizeof idb);
  /* a held Method's receiver rides in the holder a new one of every bind:
     the Method says so, and == / hash read the receiver inside it */
  int held = bam_poly;
  /* the receiver's own box carries its class: stamp it so #receiver and a
     class-valued self box back under the class it was bound to (a
     subclass's own id, a builtin's tag), not a guessed one */
  int set_cls = (self_rooted && self_box_ty != TY_UNKNOWN) ||
                (tchk >= 0 && !bam_poly);
  /* a boxed obj a builtin subclass's instance may be: its rendering names that class ahead of the owner
     (`SB(String)#concat`), by the class its scan names; not super_method's bind (bsm_poly_recv), whose
     rendering is the owner's alone */
  int ddesc = 0;
  /* (a module's method bound renders its owner alone, `Kernel#hash`, as CRuby's bind does; a class's names the
     object's class ahead of it, `SB(String)#concat`) */
  const char *bind_own = NULL;
  bam_owner(c, t2, &bind_own);
  int bind_mod = bind_own && is_builtin_module_name(bind_own);
  int bind_from = !bind_mod && ty_is_object(ot) ? ty_object_class(ot) : -1;
  if (tchk >= 0 && !bind_mod && !ty_is_object(ot) && !nt_int(nt, x->id, "bsm_bind", 0)) {
    Buf base; memset(&base, 0, sizeof base);
    emit_method_desc_literal(c, mn2, t2, -1, osym, 0, &base);
    Buf arms; memset(&arms, 0, sizeof arms);
    for (int k = 0; k < c->nclasses; k++) {
      if (c->classes[k].ary_root <= 0 || comp_class_is_module(c, &c->classes[k])) continue;
      Buf lit; memset(&lit, 0, sizeof lit);
      emit_method_desc_literal(c, mn2, t2, k, osym, 0, &lit);
      if (lit.p && base.p && strcmp(lit.p, base.p) != 0) {
        buf_printf(&arms, "sp_bsub_cls_of(_t%d) == %d ? ", tchk, k);
        buf_puts(&arms, lit.p);
        buf_puts(&arms, " : ");
      }
      free(lit.p);
    }
    if (arms.p) {
      ddesc = ++g_tmp;
      buf_printf(b, "const char *_t%d = %s%s; ", ddesc, arms.p, base.p);
    }
    free(arms.p); free(base.p);
  }
  if (set_cls) buf_puts(b, "sp_bm_set_self_cls(");
  MethodOrigin origin = { .cls = bind_from, .object = !bam_poly && bind_from >= 0 ? bt : 0, .boxed = tchk };
  int definition = emit_method_definition(c, t2, source, origin, b);
  if (ident) buf_puts(b, "sp_bm_set_group(");
  if (held) buf_puts(b, "sp_bm_set_held(");
  if (ident) buf_puts(b, "sp_bm_set_ident(");
  if (pp) buf_puts(b, "sp_bm_set_proc_params(");
  buf_printf(b, "sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new_d(_t%d, %s, (sp_int)(uintptr_t)&", bt, self_kind);
  buf_puts(b, mc_method(c, &c->scopes[t2]));
  buf_puts(b, ", ");
  emit_str_literal(b, osym);
  emit_scope_arity_arg(c, t2, b);
  buf_puts(b, ", ");
  emit_method_desc_args(c, mn2, t2, bind_from, osym, (MethodDescArgs){ .source = source, .desc = ddesc }, b);
  buf_puts(b, ")");
  { char _s[8 * 64 + 1]; int _fx = 0, _rs = 0, _rt = 0, _pf = 0, _prt = 0;
    int _ab = method_legacy_int_abi(c, t2, 1, _s, sizeof _s, &_fx, &_rs, &_rt);
    int _pa = method_poly_abi(c, t2, 1, &_pf, &_prt);
    int _tmin = 0, _tmax = 0;
    const char *_th = emit_method_thunk(c, t2, 1, -1, &_tmin, &_tmax);
    emit_bm_abi_args(b, "1", _ab, _s, _fx, _rs, _ab ? _rt : _prt, _pa, _pf, _th, _tmin, _tmax); }
  if (pp) buf_printf(b, ", %s)", pp);
  if (ident) {
    buf_puts(b, ", ");
    emit_str_literal(b, ident);
    buf_puts(b, ")");
  }
  if (held) buf_puts(b, ")");
  if (ident) buf_printf(b, ", NULL, (sp_int)%uu)", builtin_name_group_hash(strchr(ident, '#') + 1));
  if (definition) buf_puts(b, ")");
  if (set_cls) {
    if (tchk >= 0 && !bam_poly) buf_printf(b, ", _t%d.cls_id)", tchk);
    else {
      /* (the temporary is a void *: a string-object handle is named as one,
         so the box is the handle's own and nothing allocates before the
         Method is rooted -- emit_bm_self_keep_close's shape) */
      char st[48];
      if (self_box_ty == TY_STRING) snprintf(st, sizeof st, "((sp_String *)_t%d)", bt);
      else snprintf(st, sizeof st, "_t%d", bt);
      buf_puts(b, ", (");
      emit_boxed_repr(c, repr_rendered(c, self_box_ty, self_box_ty == TY_STRING), st, b);
      buf_puts(b, ").cls_id)");
    }
  }
  buf_puts(b, "; })");
  return 1;
}

/* The methods a CP_SWITCH Method may hold, the one its fn names chosen by
   the readers in turn, the last taken without a test: a version entry's
   (cplan_method_held), or a capture's that may bind a subclass's method
   (method_obj_self_family): each subclass's, then the capture's own. 0
   where they do not fit in `to`. */
static int method_held_targets(Compiler *c, int id, int mi, int mn, int *to) {
  if (mi < 0) return 0;
  if (mn >= 0 && nt_name_is(c->nt, mn, SYM_SUPER_METHOD) && cplan_method_family(c, mn)) {
    CplanBoxedSuper *arms;
    int count = cplan_boxed_super_methods(c, mn, &arms);
    if (count > 2 * (VER_MAX_ARMS + 1)) {
      free(arms);
      unsupported_feature(c, id, "a Method reader on a capture whose method this many subclasses override");
      return 0;
    }
    for (int i = 0; i < count; i++) to[i] = arms[i].fn;
    free(arms);
    if (count) return count;
  }
  int *fc, *fm, nf = method_obj_self_family(c, mn, &fc, &fm);
  if (!nf) return cplan_method_held(c, mi, mn, to);
  int n = 0, cap = 2 * (VER_MAX_ARMS + 1);
  /* A subclass entry contributes its concrete functions, never the
     dispatcher. Keep the static capture last for the default arm. */
  for (int i = 0; i <= nf && n <= cap; i++) {
    int t = i < nf ? fm[i] : mi;
    int targets[2 * (VER_MAX_ARMS + 1)] = { t };
    int count = c->scopes[t].entry ? cplan_method_held(c, t, mn, targets) : 1;
    for (int k = 0; k < count; k++) {
      int fn = targets[k], dup = i < nf && fn == mi;
      for (int j = 0; j < n && !dup; j++) dup = to[j] == fn;
      if (dup) continue;
      if (n == cap) { n++; break; }
      to[n++] = fn;
    }
  }
  if (n > cap) {
    unsupported_feature(c, id, "a Method reader on a capture whose method this many subclasses override");
    n = 0;
  }
  free(fc); free(fm);
  return n;
}

/* Binding preserves the captured fn. The entry's target list supplies
   each definition's descriptor and ABI; its live cells are not read again. */
int emit_op_method_bind(Compiler *c, const BopCtx *x, Buf *b) {
  CallPlan plan = cplan_method_call(c, x->id);
  int mi = plan.mi;
  if (plan.dispatch != CP_SWITCH && (mi < 0 || !bam_poly_wrapper(c, mi)))
    return emit_method_bind_target(c, x, b, mi, -1, 0);
  /* A single boxed wrapper can stand for several definitions too.
     Hold the actual UnboundMethod before evaluating the new receiver. */
  size_t start = b->len;
  int argc, to[2 * (VER_MAX_ARMS + 1)], n = 1;
  if (plan.dispatch == CP_SWITCH) n = method_held_targets(c, x->id, mi, plan.method_node, to);
  else to[0] = mi;
  const int *argv = call_args(c->nt, x->id, &argc);
  int tr = ++g_tmp, vr;
  buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", x->recv, tr, " ", b);
  int rr = hold_operand(c, argv[0], repr_as_ty(c, argv[0]), 0, ++g_tmp, 1, " ", b);
  emit_held_method_nil_test(tr, nt_str(c->nt, x->id, "name"), b);
  vr = view_bind_temp(argv[0], rr);
  TyKind at = repr_as_ty(c, argv[0]);
  int family = cplan_method_family(c, plan.method_node);
  for (int i = 0; i < n; i++) {
    if (i < n - 1) buf_printf(b, "_t%d->fn == (sp_int)(uintptr_t)&%s ? ", tr, mc_method(c, &c->scopes[to[i]]));
    /* a subclass's method of a family capture, bound to an object typed as
       one of its superclasses: whether it is an instance of the subclass,
       or of one under it, is the run's to tell (CRuby's TypeError where not) */
    int tc = c->scopes[to[i]].class_id, tested = 0;
    if (family && i < n - 1 && tc >= 0 && ty_is_object(at) && ty_object_class(at) >= 0 &&
        is_descendant(c, tc, ty_object_class(at)) && bind_owner_mismatch(c, to[i], argv[0], at)) {
      int nd = 0;
      const int *ds = comp_descendants(c, tc, &nd);
      buf_printf(b, "(({ switch (_t%d ? (int)_t%d->cls_id : -1) { case %d:", rr, rr, tc);
      for (int j = 0; j < nd; j++) if (ds[j] != tc) buf_printf(b, " case %d:", ds[j]);
      buf_printf(b, " break; default: sp_raise_cls(\"TypeError\", \"bind argument must be an instance of %s\"); } }), ",
                 bind_owner_name(c, to[i]));
      tested = g_bind_owner_tested = 1;
    }
    int ok = emit_method_bind_target(c, x, b, to[i], -1, tr);
    g_bind_owner_tested = 0;
    if (!ok) {
      if (vr >= 0) view_unbind(vr);
      buf_erase(b, start, b->len - start);
      return 0;
    }
    if (tested) buf_puts(b, ")");
    if (i < n - 1) buf_puts(b, " : ");
  }
  view_unbind(vr);
  buf_puts(b, "; })");
  return 1;
}

/* <method>.to_proc wraps the bound method in a trampoline Proc. When the
   target method is statically known, emit a per-site trampoline that calls
   it with its real C signature (a top-level method has no self parameter;
   an object-bound one is invoked through a typed fn cast) and publishes the
   result boxed in _sp_proc_poly_ret -- the universal first-class-proc
   return ABI a later `.call` reads back. Falls back to the generic runtime
   trampoline when the target is unresolved. */
int emit_op_method_to_proc(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  CallPlan plan = cplan_method_call(c, x->id);
  int mn = plan.method_node, target = plan.mi;
  if (plan.dispatch == CP_DIRECT) {
    Scope *tm = &c->scopes[target];
    int np = tm->nparams;
    const char *tid = uid_new();
    /* a bound __bam wrapper carries param[0] in the Method's self slot:
       proc arg k maps to param[k + shift] */
    int shift = method_call_param_shift(c, mn, target);
    char mtpn[UNIT_TAG_MAX + 16]; snprintf(mtpn, sizeof mtpn, "_mtp_%s", tid);
    emit_method_tramp_fn(c, tm, shift, mtpn, 0, method_node_recv_class(c, recv, tm->class_id), NULL, NULL);
    /* arity: required count (minus the self-carried wrapper param),
       negative when the signature is variadic (the Scope folds
       optionals/rest into nparams > nrequired). */
    int m_arity = (np != tm->nrequired) ? -(tm->nrequired - shift + 1)
                                        : tm->nrequired - shift;
    /* The capture, the Method, which answers the proc's #parameters too
       (sp_method_proc_scan, sp_proc_parameters_of), is built before
       sp_proc_new_meta allocates the proc it goes into, and until the proc
       holds it the C argument slot is the only thing that does, so the
       proc's own allocation could collect it. */
    { int tcap = ++g_tmp;
      buf_printf(b, "({ void *_t%d = (void *)(", tcap);
      emit_expr(c, recv, b);
      buf_printf(b, "); SP_GC_ROOT(_t%d);", tcap);
      buf_printf(b, " sp_proc_new_meta((void *)_mtp_%s, _t%d, sp_method_proc_scan, ", tid, tcap);
      /* (of a def a run-time condition chose, or of a boxed receiver's class, the Method's own) */
      if (method_def_chosen(c, target) || bam_poly_wrapper(c, target)) buf_printf(b, "((sp_BoundMethod *)_t%d)->arity", tcap);
      else buf_printf(b, "%d", m_arity);
      buf_puts(b, ", TRUE, 0, NULL, NULL); })"); }
    return 1;
  }
  /* sp_method_to_proc allocates the proc and stores the Method as its
     capture; a fresh receiver Method (`self.class.method(:m).to_proc`) is
     otherwise unreachable and would be swept mid-allocation, leaving the
     proc's capture dangling. Root it across the constructor, the same shape
     as the per-site path above. */
  { int tp = ++g_tmp;
    buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", recv, tp, " ", b);
    buf_printf(b, "sp_method_to_proc(_t%d); })", tp); }
  return 1;
  return 0;
}

int emit_op_method_name(Compiler *c, const BopCtx *x, Buf *b) {
  int tr = ++g_tmp;
  emit_held_method_open(c, x->recv, tr, nt_str(c->nt, x->id, "name"), b);
  buf_printf(b, "sp_sym_intern(_t%d->name); })", tr);
  return 1;
}

/* Method#original_name: the name the target's def gives it (method_def_name),
   which an alias keeps whatever name the scope bound to it goes by (#3247);
   else the scope's own name. Falls back to #name for an unresolved target. */
int emit_op_method_original_name(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  int mn4 = method_recv_node(c, recv);
  int tg4 = mn4 >= 0 ? method_obj_target_mi(c, mn4) : -1;
  if (c->has_capture_definitions && (tg4 < 0 || c->scopes[tg4].entry != ENTRY_NONE)) {
    int t = ++g_tmp;
    emit_held_method_open(c, recv, t, "original_name", b);
    buf_printf(b, "sp_sym_intern(_t%d->definition ? _t%d->definition->name : _t%d->name); })", t, t, t);
    return 1;
  }
  if (tg4 >= 0 && c->scopes[tg4].name) {
    /* (a forwarder def of an alias of an inherited method (alias_forwarder)
       is no def the program wrote: its scope's name stays the answer there,
       or the name the forwarder records of the builtin it calls (fwd_orig_name),
       until the pass that makes the forwarder is deleted) */
    int fwd = c->scopes[tg4].def_node >= 0 && nt_int(c->nt, c->scopes[tg4].def_node, "alias_forwarder", 0);
    /* (a reader's forwarder records the builtin's name; a super forwarder, its super_target) */
    const char *def_name = !fwd ? method_def_name(c, tg4) :
      nt_str(c->nt, c->scopes[tg4].def_node, "fwd_orig_name") ? nt_str(c->nt, c->scopes[tg4].def_node, "fwd_orig_name") :
      nt_str(c->nt, c->scopes[tg4].def_node, "super_target");
    /* a boxed receiver's wrapper (bam_poly_wrapper) stands for the def each
       class the receiver may be of has: an alias's is the name its def
       gives, by the class the held receiver has at run time */
    if (bam_poly_wrapper(c, tg4)) {
      const char *sym = bam_builtin_sym(c, tg4, comp_scope_user_name(&c->scopes[tg4]));
      int dn = c->scopes[tg4].def_node, site = dn >= 0 ? (int)nt_int(c->nt, dn, "bam_site", 0) - 1 : -1;
      int na = 0;
      CplanClassArm *arms = sym ? cplan_capture_class_arms(c, site, sym, &na) : NULL;
      int tr = ++g_tmp, any = 0;
      for (int i = 0; i < na; i++) {
        if (arms[i].kind != CP_CARM_METHOD && arms[i].kind != CP_CARM_ENTRY) continue;
        const char *dnm = arms[i].mi >= 0 ? method_def_name(c, arms[i].mi) : NULL;
        if (!dnm || sp_streq(dnm, sym)) continue;
        if (!any) {
          buf_printf(b, "({ sp_RbVal _t%d = sp_bm_receiver(", tr); emit_expr(c, recv, b); buf_puts(b, "); ");
          any = 1;
        }
        emit_bam_cls_test(c, tr, arms[i].cls, b); buf_puts(b, " ? sp_sym_intern(");
        emit_str_literal(b, dnm);
        buf_puts(b, ") : ");
      }
      free(arms);
      if (any) {
        buf_puts(b, "sp_sym_intern("); emit_str_literal(b, sym); buf_puts(b, "); })");
        return 1;
      }
    }
    if (mn4 >= 0 && nt_name_is(c->nt, mn4, SYM_SUPER_METHOD))
      emit_held_method_open(c, recv, ++g_tmp, "original_name", b);
    else {
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "); ");
    }
    buf_puts(b, "sp_sym_intern(");
    emit_str_literal(b, def_name ? def_name : bam_builtin_sym(c, tg4, comp_scope_user_name(&c->scopes[tg4])));
    buf_puts(b, "); })");
  }
  else return emit_op_method_name(c, x, b);
  return 1;
}

/* Method#source_location: [file, line] of the target's def, from the same
   node position the #line machinery uses (#3247); mn is the node that
   makes the Method (-1: none). */
static int emit_method_source_target(Compiler *c, const BopCtx *x, Buf *b, int tg4, int mn) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  int dn4 = tg4 >= 0 ? c->scopes[tg4].def_node : -1;
  if (dn4 < 0) return 0;
  if (bam_poly_wrapper(c, tg4)) {
    buf_puts(b, "sp_bm_source_location(");
    emit_expr(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* under --no-line-map node_line is unstamped (0): still emit the pair so
     the program compiles; the line is 0 there */
  const char *file4 = NULL;
  int ln4 = 0;
  if (!method_source_pos(c, tg4, &file4, &ln4)) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), (sp_PolyArray *)NULL)");
    return 1;
  }
  if (method_def_chosen(c, tg4)) {
    buf_puts(b, "sp_bm_source_location(");
    emit_expr(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  int tr4 = ++g_tmp;
  buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
  buf_printf(b, "); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                " sp_PolyArray_push(_t%d, sp_box_str_new(", tr4, tr4, tr4);
  emit_source_path_literal(b, file4);
  buf_printf(b, ")); sp_PolyArray_push(_t%d, sp_box_int(%dLL)); _t%d; })", tr4, ln4, tr4);
  return 1;
}

int emit_op_method_source_location(Compiler *c, const BopCtx *x, Buf *b) {
  CallPlan plan = cplan_method_call(c, x->id);
  int mi = plan.mi;
  /* A Method no one node names (a local written two Methods): the position
     its bind site stamped, as #owner reads its owner (#3692), where each
     bind site stamps one */
  if (plan.dispatch != CP_SWITCH && plan.method_node < 0 && mi < 0) {
    if (!method_recv_stamped(c, x->recv)) return 0;
    buf_puts(b, "sp_bm_source_location(");
    emit_expr(c, x->recv, b);
    buf_puts(b, ")");
    return 1;
  }
  if (plan.dispatch != CP_SWITCH) return emit_method_source_target(c, x, b, mi, plan.method_node);
  /* a capture that may have bound a subclass's method (cplan_method_family):
     the position each arm of the capture stamped, which names no function a
     program that never calls the override may not have */
  if (mi >= 0 && cplan_method_family(c, plan.method_node)) {
    int tl = ++g_tmp;
    emit_held_method_open(c, x->recv, tl, "source_location", b);
    buf_printf(b, "sp_bm_source_location(_t%d); })", tl);
    return 1;
  }
  size_t start = b->len;
  int to[2 * (VER_MAX_ARMS + 1)], n = method_held_targets(c, x->id, mi, plan.method_node, to), tr = ++g_tmp;
  /* (an arm that is a builtin's Method, cplan_arm_builtin, has no position where CRuby writes the builtin in C, nil;
     one it writes in Ruby, or one no fact names, has a position no fact tells: as for such a builtin's Method) */
  int nil[2 * (VER_MAX_ARMS + 1)];
  for (int i = 0; i < n; i++)
    if (cplan_arm_builtin(c, to[i], NULL, &nil[i]) && !nil[i]) return 0;
  emit_held_method_open(c, x->recv, tr, "source_location", b);
  int vr = view_bind_temp(x->recv, tr);
  for (int i = 0; i < n; i++) {
    if (i < n - 1) buf_printf(b, "_t%d->fn == (sp_int)(uintptr_t)&%s ? ", tr, mc_method(c, &c->scopes[to[i]]));
    if (nil[i]) buf_puts(b, "(sp_PolyArray *)NULL");
    else if (!emit_method_source_target(c, x, b, to[i], plan.method_node)) {
      if (vr >= 0) view_unbind(vr);
      buf_erase(b, start, b->len - start);
      return 0;
    }
    if (i < n - 1) buf_puts(b, " : ");
  }
  view_unbind(vr);
  buf_puts(b, "; })");
  return 1;
}

/* Method/UnboundMethod#parameters: [[:req, :a], [:opt, :b], ...] built
   statically from the target's parameter list (#3247). */
int emit_op_method_parameters(Compiler *c, const BopCtx *x, Buf *b) {
  int recv = x->recv;
  CallPlan plan = cplan_method_call(c, x->id);
  int mn4 = plan.method_node, tg4 = plan.mi;
  if (plan.dispatch == CP_SWITCH) {
    int tr = ++g_tmp;
    emit_held_method_open(c, recv, tr, "parameters", b);
    buf_printf(b, "sp_bm_parameters(_t%d); })", tr);
    return 1;
  }
  /* A Method no one node names: the list it carries, as a poly one reads
     it (#3692); so does a boxed receiver's wrapper, whose bind site
     stamps the list of the method its receiver's class answers
     (emit_method_params_by_recv), where the wrapper's own lists its
     synthesized parameters */
  /* (and a private builtin's, which its bind site stamps: capture_private_builtin) */
  /* (and a def a run-time condition chose: the Method's own, emit_def_fact) */
  if (mn4 < 0 || (tg4 >= 0 && (bam_poly_wrapper(c, tg4) || method_def_chosen(c, tg4))) ||
      (tg4 < 0 && method_sym_arg(c, mn4) &&
       capture_private_builtin(c, mn4, nt_ref(c->nt, mn4, "receiver"), -1, method_sym_arg(c, mn4)))) {
    buf_puts(b, "sp_bm_parameters(");
    emit_expr(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  if (tg4 >= 0 && scope_dmp_gread(c, tg4) >= 0) {
    buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); sp_proc_parameters("); emit_dmp_proc(c, scope_dmp_gread(c, tg4), b); buf_puts(b, "); })");
    return 1;
  }
  if (tg4 >= 0) {
    int tr4 = ++g_tmp;
    buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "); sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", tr4, tr4);
    emit_scope_parameters_pushes(c, tg4, tr4, b);
    buf_printf(b, " _t%d; })", tr4);
    return 1;
  }
  return 0;
}

/* `instance_method(:sym)` on self (bare or `self.`) at mn, in a class method
   that takes the class it runs for (`_sp_cls`, cmethod_takes_self_cls): a
   subclass that runs the method binds its own `sym`. The arms a class value
   the run hands it picks (cplan_capture_class_arms): the subclasses with a
   method of the name of their own (its proc form where it yields), other
   than umi, the defining class's; *ktext the class value's C text. NULL
   with *na 0 for any other capture. The caller frees the arms. */
static CplanClassArm *capture_self_cls_arms(Compiler *c, int mn, int umi, const char **ktext, int *na) {
  const NodeTable *nt = c->nt;
  *na = 0; *ktext = NULL;
  if (mn < 0 || !nt_name_is(nt, mn, SYM_INSTANCE_METHOD) || !method_sym_arg(c, mn)) return NULL;
  int recv = nt_ref(nt, mn, "receiver");
  if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return NULL;
  Scope *ss = comp_scope_of(c, mn);
  if (!ss || !ss->is_cmethod || ss->class_id < 0 || !cmethod_takes_self_cls(c, ss)) return NULL;
  int sk = ss->class_id, n = 0, kept = 0;
  CplanClassArm *arms = cplan_capture_class_arms(c, mn, method_sym_arg(c, mn), &n);
  for (int i = 0; i < n; i++) {
    if (arms[i].kind != CP_CARM_METHOD || arms[i].mi < 0 || arms[i].cls == sk || !is_descendant(c, arms[i].cls, sk)) continue;
    int pf = scope_proc_form_of(c, arms[i].mi), ami = pf >= 0 ? pf : arms[i].mi;
    if (ami == umi || comp_scope_is_private_helper(c, ami)) continue;
    arms[i].mi = ami;
    arms[kept++] = arms[i];
  }
  if (!kept) { free(arms); return NULL; }
  *ktext = cmethod_self_cls(c, ss);
  *na = kept;
  return arms;
}
/* Method#owner of a Method made on a class value the program holds in a
   variable (`model.method(:primary_key)`), or on a boxed receiver (model an
   element of an Array of classes, an object whose class only the run time
   knows): the maker bound no method, and kept the class
   (sp_bm_set_self_class) or the boxed receiver in its self's one-element
   holder (sp_bm_set_held), so the receiver picks the owner at run time. A
   class value on the class side, among the classes of the program with a
   class method of the name at the capture (CT_CMETHOD | CT_CAPTURE),
   each arm the owner the method's facts name
   (emit_method_owner_class: a module an extend gave it, the class's own
   singleton class where it defines the method itself), then the program's
   inherited root method at the capture, or NameError where none answers; an instance of a
   class of the program on the instance side through the arms the plan
   gives the capture (cplan_capture_class_arms: a def's owner, an accessor's
   class). A version entry among the arms leaves the call as it was (0): its
   owner is a run-time test of its cells. A receiver that is neither (a
   builtin's) raises NotImplementedError: its owner is a class no fact names.
   1 when emitted. */
static int emit_method_owner_runtime_recv(Compiler *c, int mn, int target, int recv, Buf *b) {
  const NodeTable *nt = c->nt;
  int mrecv = mn >= 0 ? nt_ref(nt, mn, "receiver") : -1;
  /* (the name the maker spells: a boxed receiver's is its wrapper's, which stands for the method named bam_sym) */
  const char *sym = mn >= 0 ? method_sym_arg(c, mn) : NULL;
  if (sym && target >= 0) sym = bam_builtin_sym(c, target, sym);
  if (mrecv < 0 || !sym || !nt_name_has(nt, mn, BN_METHOD_OBJECT_MAKER) || nt_name_is2(nt, mn, SYM_INSTANCE_METHOD, SYM_PUBLIC_INSTANCE_METHOD))
    return 0;
  Repr rr = repr_of(c, mrecv);
  if (!((rr.kind == RK_STRUCT && rr.as_ty == TY_CLASS) || rr.kind == RK_BOXED)) return 0;
  int na = 0;
  CplanClassArm *arms = rr.kind == RK_BOXED ? cplan_capture_class_arms(c, mn, sym, &na) : NULL;
  for (int i = 0; i < na; i++)
    if (arms[i].kind == CP_CARM_ENTRY || (arms[i].kind == CP_CARM_METHOD && arms[i].mi < 0)) { free(arms); return 0; }
  int tr = ++g_tmp, tv = ++g_tmp, to = ++g_tmp;
  buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", recv, tr, " ", b);
  buf_printf(b, "sp_RbVal _t%d = _t%d->held ? sp_PolyArray_get((sp_PolyArray *)_t%d->self, 0) : _t%d->self_kind == SP_BM_SELF_CLASS ? sp_box_class(sp_bm_self_class(_t%d)) : sp_box_nil(); sp_Class _o%d = SP_CLASS_NIL; if (_t%d.tag == SP_TAG_CLASS) { switch (sp_unbox_class(_t%d).cls_id) {", tv, tr, tr, tr, tr, to, tv, tv);
  for (int k = 0; k < c->nclasses; k++) {
    if (comp_class_is_module(c, &c->classes[k])) continue;
    int mi = cplan_method_target(c, mn, k, sym, CT_CMETHOD | CT_CAPTURE, NULL);
    if (mi < 0) continue;
    buf_printf(b, " case %d: _o%d = ", k, to);
    emit_method_owner_class(c, mn, mi, 0, b);
    buf_puts(b, "; break;");
  }
  int root = cplan_root_method(c, mn, "Class", sym, NULL);
  if (root >= 0) {
    buf_printf(b, " default: _o%d = ", to);
    emit_method_owner_class(c, mn, root, 0, b);
    buf_puts(b, "; break;");
  }
  /* (one of Object's methods every class answers, the program's none: its builtin owner, BasicObject's equal?) */
  else if (class_value_method_owner(sym)) {
    buf_printf(b, " default: _o%d = ", to);
    emit_builtin_class_value(c, class_value_method_owner(sym), b);
    buf_puts(b, "; break;");
  }
  else {
    buf_puts(b, " default: sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '%s' for class '%s'\", ");
    emit_str_literal(b, sym);
    buf_printf(b, ", sp_class_val_name(_t%d)));", tv);
  }
  /* (a builtin subclass's instance by the class its scan names) */
  buf_puts(b, " } } else { switch (");
  emit_obj_switch_key(c, tv, b);
  buf_puts(b, ") {");
  for (int i = 0; i < na; i++) {
    buf_printf(b, " case %d: _o%d = ", arms[i].cls, to);
    if (arms[i].kind == CP_CARM_METHOD) emit_method_owner_class(c, mn, arms[i].mi, 0, b);
    else {
      CplanAccessor acc;
      cplan_accessor_met(c, mn, arms[i].cls, sym, &acc);
      buf_printf(b, "((sp_Class){%d, NULL})", acc.owner >= 0 ? acc.owner : arms[i].cls);
    }
    buf_puts(b, "; break;");
  }
  /* (a builtin subclass's instance no arm names answers by its builtin's method: that builtin's, or the module
     the facts name for it) */
  for (int k = 0; k < c->nclasses; k++) {
    if (c->classes[k].ary_root <= 0 || !c->classes[k].instantiated) continue;
    int dup = 0;
    for (int i = 0; i < na && !dup; i++) dup = arms[i].cls == k;
    if (dup) continue;
    int eb = comp_arysub_emb(c, k);
    static const char *const EMB[] = { "Array", "Hash", "String", "Time", "Range" };
    const char *bn = eb >= 0 && eb <= 4 ? EMB[eb] : NULL;
    if (!bn || !builtin_instance_method_known(bn, sym) || cplan_builtin_reopen_def(c, mn, bn, sym, NULL) != -1) continue;
    const char *own = builtin_method_owner(bn, sym);
    buf_printf(b, " case %d: _o%d = ", k, to);
    emit_builtin_class_value(c, own ? own : bn, b);
    buf_puts(b, "; break;");
  }
  free(arms);
  buf_printf(b, " default: sp_raise_cls(\"NotImplementedError\", \"spinel: Method#owner of a method of a builtin's, on a value "
                "whose class is known only at run time, is not supported\"); } } _o%d; })", to);
  return 1;
}
/* Method#owner (#2701). The creation site knows it: a user target's owner is its
   defining class; a builtin target's owner is the receiver's class. */
int emit_op_method_owner(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  CallPlan plan = cplan_method_call(c, x->id);
  int mn = plan.method_node, target = plan.mi;
  int unbound = mn >= 0 && nt_name_is2(nt, mn, SYM_INSTANCE_METHOD, SYM_PUBLIC_INSTANCE_METHOD);
  if (plan.dispatch == CP_SWITCH) {
    if (cplan_bam_string_guard(c, mn, target) >= 0 && method_recv_owner_unknown(c, recv)) return 0;
    int to[2 * (VER_MAX_ARMS + 1)], n = method_held_targets(c, x->id, target, mn, to), tr = ++g_tmp;
    /* (an arm that is a builtin's Method, cplan_arm_builtin, whose owner no fact names: as for such a builtin's Method) */
    const char *bo;
    for (int i = 0; i < n; i++)
      if (cplan_arm_builtin(c, to[i], &bo, NULL) && !bo) return 0;
    emit_held_method_open(c, recv, tr, "owner", b);
    for (int i = 0; i < n; i++) {
      if (i < n - 1) buf_printf(b, "_t%d->fn == (sp_int)(uintptr_t)&%s ? ", tr, mc_method(c, &c->scopes[to[i]]));
      emit_method_owner_class(c, mn, to[i], unbound, b);
      if (i < n - 1) buf_puts(b, " : ");
    }
    buf_puts(b, "; })");
    return 1;
  }
  /* a capture on self in a class method a subclass runs too: the Method
     made at run time names its owner (capture_self_cls_arms) */
  { int na; const char *kt; CplanClassArm *arms = capture_self_cls_arms(c, mn, target, &kt, &na);
    if (arms || (target < 0 && mn >= 0 && nt_name_is(nt, mn, SYM_SUPER_METHOD) && cplan_method_family(c, mn))) {
      free(arms);
      int tr = ++g_tmp;
      emit_held_method_open(c, recv, tr, "owner", b);
      buf_printf(b, "sp_bm_owner(_t%d); })", tr);
      return 1;
    } }
  int is_bam = bam_is_wrapper(c, target);
  int mrecv = mn >= 0 ? nt_ref(nt, mn, "receiver") : -1;
  /* (of an Integer that may be nil, the bind's: int_nil_facts) */
  if (int_nil_wrapper(c, target)) {
    int tr = ++g_tmp;
    emit_held_method_open(c, recv, tr, "owner", b);
    buf_printf(b, "sp_bm_owner(_t%d); })", tr);
    return 1;
  }
  const char *bown = NULL;
  /* main's own singleton method's owner is main's singleton class, which
     is not modeled: the compile warns, and the call raises
     NotImplementedError where it runs, after its receiver */
  if (is_bam && bam_main_singleton(c, target)) {
    warn_unrouted_call(c, x->id, "Method#owner of a method of main's singleton class");
    buf_puts(b, "(sp_raise_cls(\"NotImplementedError\", ({ (void)(");
    emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); \"spinel: Method#owner of a method of main's singleton class is not supported\"; })), ");
    emit_builtin_class_value(c, "Object", b);
    buf_puts(b, ")");
    return 1;
  }
  /* (a private builtin's on a boxed receiver, which the class the receiver has at run time owns: below) */
  int priv_poly = is_bam && bam_poly_wrapper(c, target) && !unbound && builtin_private_method("Object", bam_builtin_sym(c, target, NULL)) &&
                  mrecv >= 0 && repr_of(c, mrecv).kind == RK_BOXED;
  if (target >= 0 && !priv_poly && (!is_bam || cplan_bam_reopen_target(c, target) >= 0 || bam_owner(c, target, &bown) >= 0 || bown)) {
    /* a method a module provides is owned by that module, however many
       classes include it (#3662); a class method by its class's singleton;
       an alias by the class it was made in; an accessor's or a builtin's
       wrapper by what it stands for */
    int osg, ocid = cplan_method_owner(c, mn, target, unbound, &osg, &bown);
    const char *ocn = bown ? bown : ocid >= 0 ? (class_ruby_name(c, ocid) ? class_ruby_name(c, ocid)
                                                                     : c->classes[ocid].name) : "Object";
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, "), ");
    /* (a keyword_init Struct class, by its index: its inspect carries the suffix) */
    int kwc = osg ? -1 : ocid >= 0 ? ocid : bown ? comp_class_at_ruby_path(c, bown) : -1;
    if (osg) emit_method_owner_class(c, mn, target, unbound, b);
    else if (kwc >= 0 && comp_class_kw_init(c, kwc)) buf_printf(b, "((sp_Class){%d, NULL})", kwc);
    else emit_builtin_class_value(c, ocn, b);
    buf_puts(b, ")");
    return 1;
  }
  /* a private builtin's (initialize), which binds no wrapper: the class or module the facts name */
  const BuiltinPrivMethod *pv = !is_bam && target < 0 && mn >= 0 && method_sym_arg(c, mn)
                                ? capture_private_builtin(c, mn, mrecv, target, method_sym_arg(c, mn)) : NULL;
  if (pv) {
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, "), "); emit_builtin_class_value(c, pv->owner, b); buf_puts(b, ")");
    return 1;
  }
  if (mrecv >= 0) {
    TyKind mrt = repr_as_ty(c, mrecv);
    const char *mcls = mrt == TY_STRING ? "String" : mrt == TY_INT ? "Integer"
                     : mrt == TY_FLOAT ? "Float" : mrt == TY_SYMBOL ? "Symbol"
                     : ty_is_array(mrt) ? "Array" : ty_is_hash(mrt) ? "Hash"
                     : bm_range_ty(mrt) ? "Range" : mrt == TY_TIME ? "Time" : NULL;
    if (mcls) {
      /* the class or module that defines the method: Comparable's
         String#between?, Numeric's Integer#abs2, Kernel's String#frozen?;
         the receiver's class where the facts name none */
      const char *osym = is_bam ? bam_builtin_sym(c, target, NULL) : method_sym_arg(c, mn);
      const char *own = builtin_method_owner(mcls, osym);
      if (own) mcls = own;
      buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), "); emit_builtin_class_value(c, mcls, b); buf_puts(b, ")");
      return 1;
    }
  }
  /* A Method no one node names (a local re-written to another Method):
     the owner its bind site stamped, as a poly one reads it (#3692);
     none where a write's builtin stamps none */
  if (mn < 0) {
    if (method_recv_owner_unknown(c, recv)) return 0;
    buf_puts(b, "({ sp_Class _o = sp_bm_owner(");
    emit_expr(c, recv, b);
    buf_puts(b, "); sp_class_nil_p(_o) ? "); emit_builtin_class_value(c, "Object", b); buf_puts(b, " : _o; })");
    return 1;
  }
  /* (a private builtin's on a boxed receiver: the owner its bind site stamped by the receiver's class,
     emit_priv_recv_arms) */
  if (priv_poly) {
    int to = ++g_tmp;
    buf_printf(b, "({ sp_Class _o%d = sp_bm_owner(", to);
    emit_expr(c, recv, b);
    buf_printf(b, "); if (sp_class_nil_p(_o%d)) sp_raise_cls(\"NotImplementedError\", \"spinel: Method#owner of a method of a "
                  "builtin's, on a value whose class is known only at run time, is not supported\"); _o%d; })", to, to);
    return 1;
  }
  /* (after the arms the facts answer: a Method made on a class value or a boxed receiver the plan gave no target) */
  if (emit_method_owner_runtime_recv(c, mn, target, recv, b)) return 1;
  return 0;
}

/* Does a Method looked up on mrecv keep mrecv's value, which the program may
   rebind (a local's or an ivar's) before #receiver asks, or which a literal
   makes anew each time it runs (`[0].method(:push)`, whose receiver is the
   Array the pushes went to, no fresh `[0]`), or which a call answers
   (`Hash.new.method(:store)`, never to be called again)? A bound lookup
   keeps an object, a String, an Array or a Hash by its pointer, an Integer,
   a true or false and a Symbol by value and a boxed receiver in its holder
   (emit_method_obj_target), and a class value by sp_bm_set_self_class
   (emit_bm_self_keep_open); a by-value object, a Float or a Range keeps
   none. */
static int method_keeps_receiver(Compiler *c, int mrecv) {
  NodeKind k = nt_kind(c->nt, mrecv);
  Repr r = repr_of(c, mrecv);
  /* (a class value a call answers is not kept) */
  int call = k == NK_CallNode || k == NK_ParenthesesNode || k == NK_InterpolatedStringNode;
  if (call && r.kind == RK_STRUCT) return 0;
  if (!call && !nt_is_lvar_or_ivar_read_kind(k) && k != NK_ArrayNode && k != NK_HashNode && k != NK_StringNode) return 0;
  TyKind t = r.as_ty;
  if (r.kind == RK_STRUCT) return t == TY_CLASS;
  if (r.kind == RK_SCALAR) return t == TY_INT || t == TY_BOOL || t == TY_SYMBOL;
  if (repr_is_strbuf(r)) return t == TY_STRING;
  if (r.kind == RK_BOXED) return 1;
  return r.kind == RK_PTR && (ty_is_object(t) || ty_is_array(t) || ty_is_hash(t));
}

/* A reassigned local can hold an UnboundMethod even when its
   original target is known. Check the saved binding before reading self. */
static void emit_receiver_open(Compiler *c, int recv, int t, Buf *b) {
  emit_held_method_open(c, recv, t, "receiver", b);
  buf_printf(b, "if (_t%d->unbound) sp_raise_poly_nomethod0(\"receiver\", sp_box_obj(_t%d, SP_BUILTIN_METHOD)); ", t, t);
}

/* Method#receiver (#2701). The receiver re-emits when doing so cannot repeat a
   side effect (a literal or a local read) and the program cannot have
   rebound it since the lookup; a rebindable one the Method keeps is read
   back out of it. */
int emit_op_method_receiver(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  /* Unbinding keeps the target but drops the receiver. Check the
     binding before looking through it to the original capture. */
  if (method_expr_kind(c, recv) == MK_UNBOUND) {
    Buf unused = {0};
    emit_unread_value(c, x->id, &unused);
    emit_nomethod_raise(c, recv, 0, NULL, "receiver", unused.p, NULL, b);
    free(unused.p);
    return 1;
  }
  int mn = method_receiver_lookup(c, recv);
  int sup = mn >= 0 && mn != method_recv_node(c, recv);   /* (through a super_method, which may be nil) */
  int mrecv = mn >= 0 ? nt_ref(nt, mn, "receiver") : -1;
  /* (a Method whose lookup the program does not tell: the receiver it holds, boxed) */
  if (mrecv < 0 && repr_of(c, x->id).kind == RK_BOXED) {
    int tm = ++g_tmp;
    emit_receiver_open(c, recv, tm, b);
    buf_printf(b, "sp_bm_receiver(_t%d); })", tm);
    return 1;
  }
  if (mrecv < 0) return 0;
  if (c->has_capture_definitions && nt_is_const_ref_kind(nt_kind(nt, mrecv)) && repr_as_ty(c, mrecv) == TY_CLASS &&
      repr_as_ty(c, x->id) == TY_CLASS) {
    int t = ++g_tmp, cls = const_node_class_index(c, mrecv);
    if (cls < 0) return 0;
    emit_receiver_open(c, recv, t, b);
    buf_printf(b, "_t%d->self_kind == SP_BM_SELF_CLASS ? sp_bm_self_class(_t%d) : ((sp_Class){%d, NULL}); })", t, t, cls);
    return 1;
  }
  /* (a bound lookup's: a bind's receiver is its argument, and an unbound
     Method has none) */
  if (method_keeps_receiver(c, mrecv)) {
    int tm = ++g_tmp;
    char rv[48]; snprintf(rv, sizeof rv, "sp_bm_receiver(_t%d)", tm);
    emit_receiver_open(c, recv, tm, b);
    Repr kr = repr_of(c, mrecv);
    /* (an object slot's value is of its class or nil: the payload is the
       pointer, which needs no class check, nor the class bank such a check
       reads, sp_poly_unbox_cls) */
    if (kr.kind == RK_PTR && ty_is_object(kr.as_ty)) buf_printf(b, "(%s *)%s.v.p", class_ctype(c, ty_object_class(kr.as_ty)), rv);
    else if (kr.kind == RK_BOXED) buf_puts(b, rv);
    else emit_unbox_text(c, kr.as_ty, rv, b);
    buf_puts(b, "; })");
    return 1;
  }
  NodeKind mrk = nt_kind(nt, mrecv);
  int pure = (mrk == NK_LocalVariableReadNode ||
                      mrk == NK_IntegerNode || mrk == NK_FloatNode ||
                      nt_is_str_or_sym_kind(mrk) ||
                      mrk == NK_ArrayNode || mrk == NK_SelfNode ||
                      mrk == NK_NilNode || mrk == NK_TrueNode || mrk == NK_FalseNode ||
                      mrk == NK_InstanceVariableReadNode);
  /* (a super_method's Method may be nil: its own self is read, as below) */
  if (pure && !sup) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), ");
    emit_expr(c, mrecv, b); buf_puts(b, ")");
    return 1;
  }
  /* An expression receiver (`Calc.new(3).method(:add)`) must not be
     evaluated a second time -- and need not be: the Method object carries
     the self it bound (#3693). */
  Repr mr2 = repr_of(c, mrecv);
  TyKind mrt2 = mr2.as_ty;
  if (ty_is_object(mrt2) && mr2.kind != RK_VOBJ) {
    int trv = ++g_tmp;
    emit_receiver_open(c, recv, trv, b);
    buf_printf(b, "(sp_%s *)_t%d->self; })",
               c->classes[ty_object_class(mrt2)].c_name, trv);
    return 1;
  }
  return 0;
}

/* <method>.arity -> a compile-time constant from the target method's param
   shape, read straight off the DefNode's parameters node (the Scope counts
   fold keyword and post-rest params into nparams/nrequired, so they cannot
   reconstruct the arity). Per Ruby: a method is variadic (arity -(req + 1))
   if it has an optional positional, a rest `*`, a forwarding `...`, or a
   keyword block that is not mandatory; otherwise it reports its required
   count. Required positionals, post-splat requireds, and a *mandatory*
   keyword block (a required keyword, which counts as one fixed argument) all
   contribute to that required count. */
int emit_op_method_arity(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int recv = x->recv;
  CallPlan plan = cplan_method_call(c, x->id);
  int mn = plan.method_node, target = plan.mi;
  if (plan.dispatch == CP_SWITCH) {
    int tr = ++g_tmp;
    emit_held_method_open(c, recv, tr, "arity", b);
    buf_printf(b, "_t%d->arity; })", tr);
    return 1;
  }
  if (target >= 0 && scope_dmp_gread(c, target) >= 0) {
    buf_printf(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, "), sp_proc_lambda_arity("); emit_dmp_proc(c, scope_dmp_gread(c, target), b); buf_puts(b, "))");
    return 1;
  }
  /* (a capture on self in a class method a subclass runs too: the Method
     made at run time carries its arity, capture_self_cls_arms) */
  { int na; const char *kt; CplanClassArm *arms = capture_self_cls_arms(c, mn, target, &kt, &na);
    if (arms) { free(arms); buf_puts(b, "("); emit_expr(c, recv, b); buf_puts(b, ")->arity"); return 1; } }
  /* a builtin-receiver method object: the arity comes from the CRuby table
     keyed on the receiver's class and the literal method name (#2700). Such
     a method() was retargeted at a synthesized __bam_* wrapper, whose params
     are ABI plumbing, not the builtin's signature -- recover the original
     name from the wrapper body's tail call. */
  int is_bam = bam_is_wrapper(c, target);
  /* ...unless it reaches the program's def of the name instead (a reopen's,
     cplan_bam_reopen_target), whose arity it has */
  int rd = is_bam ? cplan_bam_reopen_target(c, target) : -1;
  if (rd >= 0) { target = rd; is_bam = 0; }
  /* a boxed receiver's wrapper: the Method carries the arity its receiver's
     run-time class gave it */
  if (bam_poly_wrapper(c, target) || method_def_chosen(c, target)) {
    buf_puts(b, "(");
    emit_expr(c, recv, b);
    buf_puts(b, ")->arity");
    return 1;
  }
  if ((target < 0 || is_bam) && mn >= 0) {
    const char *msym = method_sym_arg(c, mn);
    if (is_bam) msym = bam_builtin_sym(c, target, NULL);
    int mrecv = nt_ref(nt, mn, "receiver");
    TyKind mrt = mrecv >= 0 ? repr_as_ty(c, mrecv) : TY_UNKNOWN;
    const char *mcls = mrt == TY_STRING ? "String" : mrt == TY_INT ? "Integer"
                     : mrt == TY_FLOAT ? "Float" : mrt == TY_SYMBOL ? "Symbol"
                     : ty_is_array(mrt) ? "Array" : ty_is_hash(mrt) ? "Hash"
                     : bm_range_ty(mrt) ? "Range" : mrt == TY_TIME ? "Time" : NULL;
    /* a builtin subclass's instance (`class S < String`) has an object type,
       and `Klass.instance_method(:sym)` a class value for a receiver: the
       wrapper names the builtin whose method it captured (bam_owner) */
    if (!mcls && is_bam && c->scopes[target].def_node >= 0 &&
        (ty_is_object(mrt) || mrt == TY_CLASS))
      mcls = nt_str(nt, c->scopes[target].def_node, "bam_owner");
    int ba = 0, have_ba = 0;
    /* the arity its maker resolved is stamped on the wrapper (bam_arity):
       the class-keyed table below cannot name an owner the arity column
       leaves out (IO's methods are File's rows there) */
    if (is_bam && c->scopes[target].def_node >= 0) {
      int st = (int)nt_int(nt, c->scopes[target].def_node, "bam_arity", -99);
      if (st != -99) { ba = st; have_ba = 1; }
    }
    if (!have_ba && msym && mcls && builtin_method_arity(mcls, msym, &ba)) have_ba = 1;
    /* Comparable's methods, which the class's own table leaves out */
    else if (!have_ba && msym && mcls && builtin_comparable_owns(mcls, msym)) {
      ba = builtin_comparable_arity(msym);
      have_ba = 1;
    }
    /* ...and Numeric's, which Integer's and Float's leave out */
    else if (!have_ba && msym && mcls && builtin_numeric_owns(mcls, msym) && builtin_numeric_arity(msym, &ba)) have_ba = 1;
    /* ...and Enumerable's, which Array's and Hash's leave out */
    else if (!have_ba && msym && mcls && builtin_enumerable_owns(mcls, msym) && builtin_enumerable_arity(msym, &ba)) have_ba = 1;
    /* A receiverless Kernel wrapper (`method(:String)`) has no receiver
       class; the builtin's real arity is keyed under "Kernel" (#4395). */
    else if (!have_ba && is_bam && mrecv < 0 && msym && builtin_method_arity("Kernel", msym, &ba)) have_ba = 1;
    /* ...and a private one's (initialize), which binds no wrapper */
    else if (!have_ba && !is_bam && msym && capture_private_builtin(c, mn, mrecv, target, msym)) {
      ba = capture_private_builtin(c, mn, mrecv, target, msym)->arity;
      have_ba = 1;
    }
    if (have_ba) {
      /* evaluate for effect: the method()'s own receiver when the chain is
         inline (creating the bound method emits a non-void-castable
         expression), or the local read when the method object is var-held */
      buf_printf(b, "((void)(");
      if (mn == recv) { if (mrecv >= 0) emit_expr_for_effect(c, mrecv, b); else buf_puts(b, "0"); }
      else emit_expr_for_effect(c, recv, b);
      buf_printf(b, "), (sp_int)%d)", ba);
      return 1;
    }
  }
  if (target >= 0 && c->scopes[target].def_node >= 0) {
    int dn = c->scopes[target].def_node, native_arity;
    if (nt_int(nt, dn, "bam_native", 0) && method_scope_arity(c, target, &native_arity)) {
      buf_printf(b, "%d", native_arity);
      return 1;
    }
    int pn = scope_params_node(c, target);
    int ok = 1;
    int n_req = 0, n_opt = 0, n_post = 0;
    int has_rest = 0, has_forward = 0, kw_block = 0, has_req_kw = 0;
    if (pn >= 0) {
      nt_arr(c->nt, pn, "requireds", &n_req);
      nt_arr(c->nt, pn, "optionals", &n_opt);
      nt_arr(c->nt, pn, "posts", &n_post);
      /* a synthesized __bam_ wrapper's leading __bam_r is the bound receiver,
         not a real argument: the accessor/method it forwards to has one fewer
         required param (reader -> 0, writer -> 1) (#3110 follow-up) */
      if (bam_is_wrapper(c, target) && n_req > 0)
        n_req--;
      int rp = nt_ref(c->nt, pn, "rest");
      if (rp >= 0) {
        NodeKind rk = nt_kind(c->nt, rp);
        if (rk == NK_RestParameterNode) has_rest = 1;
        else ok = 0;  /* e.g. ImplicitRestNode: leave unsupported */
      }
      int kn = 0;
      const int *kws = nt_arr(c->nt, pn, "keywords", &kn);
      if (kn > 0) kw_block = 1;
      for (int i = 0; i < kn; i++) {
        NodeKind kk = nt_kind(c->nt, kws[i]);
        if (kk == NK_RequiredKeywordParameterNode) has_req_kw = 1;
      }
      /* (the keywords a define_method block's body binds: dm_block_keywords_to_rest) */
      const char *sig = nt_str(c->nt, pn, "dm_kw_sig");
      if (sig && strstr(sig, "keyreq:")) has_req_kw = 1;
      int kwrp = nt_ref(c->nt, pn, "keyword_rest");
      if (kwrp >= 0) {
        NodeKind kk = nt_kind(c->nt, kwrp);
        if (kk == NK_KeywordRestParameterNode) kw_block = 1;
        else if (kk == NK_ForwardingParameterNode) has_forward = 1;
      }
    }
    if (ok) {
      int req = n_req + n_post + (has_req_kw ? 1 : 0);
      int variadic = n_opt > 0 || has_rest || has_forward || (kw_block && !has_req_kw);
      int arity = variadic ? -(req + 1) : req;
      buf_printf(b, "%d", arity);
      return 1;
    }
  }
  /* A Method no one node names (a local re-written to another Method):
     the arity stamped on it at creation, as a poly one reads it (#3231) */
  if (mn < 0) {
    buf_puts(b, "(");
    emit_expr(c, recv, b);
    buf_puts(b, ")->arity");
    return 1;
  }
  /* A Method built at run time on a receiver of no static class --
     `callable.method(:call).arity`, activesupport's arity_of_callable over
     a proc or an object with #call -- binds no target the signature could
     be read from (the poly `method` above raises when reached). Answer per
     runtime class instead: a Proc's own arity, and each user class's
     method of that name from its signature; anything else is the
     NoMethodError the poly `method` would have raised. */
  if (target < 0 && mn >= 0 && nt_ref(nt, mn, "receiver") >= 0 &&
      repr_of(c, nt_ref(nt, mn, "receiver")).kind == RK_BOXED) {
    const char *msym = method_sym_arg(c, mn);
    if (msym) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, nt_ref(nt, mn, "receiver"), b); buf_puts(b, "; ");
      buf_printf(b, "_t%d.cls_id == SP_BUILTIN_PROC ? sp_proc_arity((sp_Proc *)_t%d.v.p)", t, t);
      int na;
      CplanClassArm *arms = cplan_capture_class_arms(c, mn, msym, &na);
      for (int i = 0; i < na; i++) {
        int a = 0;
        if (arms[i].kind == CP_CARM_ENTRY || (arms[i].kind == CP_CARM_METHOD && method_def_chosen(c, arms[i].mi))) {
          buf_puts(b, " : "); emit_bam_cls_test(c, t, arms[i].cls, b); buf_puts(b, " ? (sp_int)");
          emit_arm_value(c, mn, &arms[i], arm_arity_fn, (void *)(intptr_t)-1, b);
          continue;
        }
        if (arms[i].kind != CP_CARM_METHOD) continue;
        if (!method_scope_arity(c, arms[i].mi, &a)) continue;
        { buf_puts(b, " : "); emit_bam_cls_test(c, t, arms[i].cls, b); buf_printf(b, " ? (sp_int)%d", a); }
      }
      free(arms);
      buf_printf(b, " : (sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"undefined method '%s'\")[1])), (sp_int)0); })", msym);
      return 1;
    }
  }
  return 0;
}

/* Table-driven classification for callable invocation and composition operators. */
typedef enum {
  CALLABLE_OP_NONE = 0,
  CALLABLE_OP_CALL,
  CALLABLE_OP_PAREN,
  CALLABLE_OP_AREF,
  CALLABLE_OP_YIELD,
  CALLABLE_OP_EQQ,
  CALLABLE_OP_LSHIFT,
  CALLABLE_OP_RSHIFT,
} CallableOp;

static CallableOp lookup_callable_op(const char *s) {
  static const struct { const char *m; CallableOp op; } tbl[] = {
    { "call",  CALLABLE_OP_CALL },
    { "()",    CALLABLE_OP_PAREN },
    { "[]",    CALLABLE_OP_AREF },
    { "yield", CALLABLE_OP_YIELD },
    { "===",   CALLABLE_OP_EQQ },
    { "<<",    CALLABLE_OP_LSHIFT },
    { ">>",    CALLABLE_OP_RSHIFT },
  };
  if (!s) return CALLABLE_OP_NONE;
  for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++)
    if (sp_streq(tbl[i].m, s)) return tbl[i].op;
  return CALLABLE_OP_NONE;
}

/* calling a Method or a Proc (call / () / [] / ===), composing Procs (<< >>), and a Proc's
   own methods (its builtin-op rows, parameters, source_location) */
static int g_nil_eqq_node = -1;
/* The operand count of the program's own method a __bam_ wrapper calls on a builtin receiver, where the method
   requires all of them: another count is CRuby's ArgumentError. -1 where that is not known. */
static int bam_required_count(Compiler *c, int recv, int target) {
  TyKind rt = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN;
  const char *cn = rt == TY_NIL ? "NilClass" : recv >= 0 ? conv_wrong_cls_name(rt) : NULL;
  int k = cn ? comp_class_at_ruby_path(c, cn) : -1;
  if (k < 0) return -1;
  mtab_enter(c);   /* (the wrapper's own body, no call's read) */
  int def = -1, mi = comp_method_in_chain(c, k, bam_builtin_sym(c, target, ""), &def);
  mtab_leave(c);
  if (mi < 0 || c->scopes[mi].rest_idx >= 0 || c->scopes[mi].kwrest_idx >= 0 || c->scopes[mi].ps_nkw) return -1;
  for (int i = 0; i < c->scopes[mi].nparams; i++)
    if (c->scopes[mi].pdefault[i] >= 0) return -1;
  return c->scopes[mi].nparams;
}

int emit_call_callable_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  CallableOp cop = lookup_callable_op(name);
  /* `m === x` on a Method value that is nil (`super_method` with no
     super) is nil's own `===`, true for a nil argument. The receiver goes
     into a temp the call reads, so it is evaluated once. */
  if (cop == CALLABLE_OP_EQQ && argc == 1 && recv >= 0 && repr_of(c, recv).as_ty == TY_METHOD &&
      g_nil_eqq_node != id && g_argov.n < MAX_ARG_OVERRIDE) {
    Repr rr = repr_of(c, id);
    int boxed = rr.kind == RK_BOXED || rr.as_ty == TY_POLY;
    if (boxed || rr.as_ty == TY_BOOL) {
      int tq = ++g_tmp;
      Buf rq; memset(&rq, 0, sizeof rq); emit_expr(c, recv, &rq);
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_BoundMethod", tq, rq.p, "\n");
      free(rq.p);
      int ov = g_argov.n;
      view_bind_temp(recv, tq);
      /* an argument with an effect runs once, and both arms read it */
      Repr ar = repr_of(c, argv[0]);
      TyKind at = ar.kind == RK_BOXED ? TY_POLY : ar.as_ty;
      if (subtree_has_side_effect(c, argv[0]) && !ty_is_nil_void_or_unknown(at) &&
          g_argov.n < MAX_ARG_OVERRIDE) {
        /* (a nullable Integer or Float keeps its nil in its oint) */
        int so = oint_kind(at) && repr_opt_producer(c, argv[0]);
        int ta = ++g_tmp;
        Buf av; memset(&av, 0, sizeof av);
        if (so) emit_oint_expr(c, argv[0], at, &av); else emit_expr(c, argv[0], &av);
        emit_indent(g_pre, g_indent);
        if (so) buf_puts(g_pre, oint_ctype(at)); else emit_ctype(c, at, g_pre);
        buf_printf(g_pre, " _t%d = %s; ", ta, av.p ? av.p : "0");
        if (!so) emit_gc_root_tmp(c, at, ta, g_pre);
        buf_puts(g_pre, "\n");
        free(av.p);
        view_bind_temp_form(argv[0], ta, so);
      }
      /* a nil-valued one runs once for its effect; both arms read nil */
      else if (subtree_has_side_effect(c, argv[0]) && (ty_is_nil_or_void(at)) &&
               g_argov.n < MAX_ARG_OVERRIDE) {
        Buf av; memset(&av, 0, sizeof av); emit_expr_for_effect(c, argv[0], &av);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "(void)(%s);\n", av.p ? av.p : "0");
        free(av.p);
        view_bind(argv[0], "0");
      }
      int sv = g_nil_eqq_node; g_nil_eqq_node = id;
      Buf cb; memset(&cb, 0, sizeof cb); emit_expr(c, id, &cb);
      g_nil_eqq_node = sv;
      Buf ab; memset(&ab, 0, sizeof ab); emit_boxed(c, argv[0], &ab);
      view_unbind(ov);
      buf_printf(b, "(_t%d ? %s : %s((%s).tag == SP_TAG_NIL))", tq, cb.p ? cb.p : "sp_box_nil()",
                 boxed ? "sp_box_bool" : "", ab.p ? ab.p : "sp_box_nil()");
      free(cb.p); free(ab.p);
      return 1;
    }
  }
  /* <method>.call(args) / [] -> invoke the bound function. A top-level
     method ref calls its function directly; an object-bound Method casts
     fn through the (void *self, sp_int...) ABI, evaluating recv once. */
  CallPlan plan = {0};
  if (is_method_invoke(name)) plan = cplan_method_call(c, id);
  if (plan.method_call) {
    int mn = plan.method_node;
    int target = plan.dispatch == CP_SWITCH ? -1 : plan.mi;
    if (g_plan_check && target >= 0 && is_call_alias(name)) ucall_observe(c, id, target, c->scopes[target].class_id, 0);
    int target_recvless = (mn >= 0 && nt_ref(nt, mn, "receiver") < 0);
    /* A bare `method(:sym)` in an instance method names no receiver but binds
       the enclosing self: it is receiverless in syntax only, so it must take
       the object-bound arm (which passes _t->self and the fn cast) rather than
       the self-less direct call, which dropped self and did not compile. A
       top-level def and a class method stay self-less, but for a capture
       closed to its call (CallPlan.closed), which must run: its NameError. */
    int target_selfless = target_recvless && !plan.closed &&
        !(target >= 0 && c->scopes[target].class_id >= 0 && !c->scopes[target].is_cmethod);
    if (target >= 0 && target_selfless) {
      /* A top-level target is called the way its name would be: the ordinary
         argument lowering binds the site's arguments to the target's
         parameters -- an omitted optional takes its default, a rest parameter
         takes the surplus as one array, a keyword lands in its own slot, a
         splat spreads at run time -- and a count or keyword the target cannot
         take is CRuby's ArgumentError ahead of the call. Handed over one C
         argument per site argument, `def f(*a)` took a raw Integer in its
         array pointer, `def f(a, b = 2)` was a C call one argument short, and
         a wrong count was the C compiler's error. */
      Scope *tms = &c->scopes[target];
      buf_puts(b, mc_method(c, tms));
      buf_puts(b, "(");
      /* A bare method(:m) in an inherited class method binds its caller's class. */
      Scope *host = comp_scope_of(c, mn);
      const char *lead = host && host->is_cmethod && cmethod_takes_self_cls(c, host)
        ? emit_cmethod_class_value_arg(c, target, cmethod_self_cls(c, host), b)
        : emit_cmethod_self_cls_arg(c, target, host ? host->class_id : -1, NULL, b);
      emit_args_filled(c, target, nt_ref(nt, id, "arguments"), lead, b);
      emit_method_call_block(c, id, tms, *lead || tms->nparams > 0, b);
      buf_puts(b, ")");
      return 1;
    }
    if (target >= 0 && !method_call_param_shift(c, mn, target)) {
      emit_bound_method_call(c, id, recv, target, b);
      return 1;
    }
    /* What is left is a Method whose target is unresolved (`self.class.method(:m)`,
       a Method that arrived through a slot), a typed-array adapter
       (`<array>.method(:op)`), or the wrapper of a bound builtin
       (`"ab".method(:center)`), whose first parameter is the receiver the
       Method carries as self. The fn is cast through the wrapper's signature,
       or the ABI the bind site stamped, and called once. */
    int tr = ++g_tmp;
    Scope *tm = target >= 0 ? &c->scopes[target] : NULL;
    /* a bound __bam wrapper carries param[0] in the Method's self slot:
       call arg k is coerced to param[k + shift] */
    int shift = target >= 0 ? method_call_param_shift(c, mn, target) : 0;
    /* A binop wrapper (`__bam_r <op> __bam_a`) has a real operand parameter:
       a call without one is CRuby's ArgumentError, where it read the padding
       zero as the operand (`arr.method(:[]).call()` answered `arr[0]`). */
    int binop = tm && bam_binop_wrapper(c, tm->idx);
    /* a count the program's method does not take: the wrapper's cast dropped the extra operands, and a missing one
       read whatever the register held */
    int need = tm && shift == 1 && !nt_argv_has_splat(nt, argv, argc) ? bam_required_count(c, mn >= 0 ? nt_ref(nt, mn, "receiver") : -1, target) : -1;
    if (need >= 0 && argc != need) {
      char exp[16];
      arity_expected(exp, sizeof exp, need, need);
      emit_wrong_count(c, id, exp, 1, argc, NULL, b);
      return 1;
    }
    if (binop && argc < 1) {
      /* (an Array's or a String's [] takes one or two) */
      LocalVar *rlv0 = scope_local(tm, tm->pnames[0]);
      int slice0 = sp_streq(bam_builtin_sym(c, target, ""), "[]") && rlv0 &&
                   (ty_is_array(rlv0->type) || ty_is_string(rlv0->type));
      emit_wrong_count(c, id, slice0 ? "1..2" : "1", 1, 0, NULL, b);
      return 1;
    }
    /* More arguments than the wrapper's operands went to its C function as
       extra arguments, which wasm traps on (a native build ignored them).
       CRuby refuses the count: an operator takes one operand, an Array's or
       a String's [] one or two. A call with a splat is counted once the
       splat is spread (bop_flat below). */
    int bop_ops = 0, bop_min = 0, bop_max = 0, bop_slice = 0;
    if (binop) {
      LocalVar *rlv = scope_local(tm, tm->pnames[0]);
      bop_ops = bop_min = bop_max = tm->nparams - shift;
      /* (a String's handle too: a shared String the Method binds) */
      if (sp_streq(bam_builtin_sym(c, target, ""), "[]") && rlv &&
          (ty_is_array(rlv->type) || ty_is_string(rlv->type))) {
        bop_min = 1; bop_max = 2; bop_slice = bop_ops == 1;
      }
    }
    int bop_flat = binop && nt_argv_has_splat(nt, argv, argc);
    /* (an Array's or a String's [] given two, whose wrapper takes one operand: the slice of the receiver the
       Method holds, as `recv[a, b]` answers) */
    if (bop_slice && argc == 2 && !bop_flat && nt_ref(nt, id, "block") < 0) {
      int tb = ++g_tmp;
      Repr rp = repr_of(c, id);
      buf_printf(b, "({ sp_RbVal _t%d = ", tb); emit_boxed(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d_a = ", tb, tb); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d_a); sp_RbVal _t%d_b = ", tb, tb); emit_boxed(c, argv[1], b);
      buf_printf(b, "; sp_RbVal _t%d_r = sp_poly_slice_or_call(sp_bm_receiver((const sp_BoundMethod *)_t%d.v.p), _t%d_a, _t%d_b); ",
                 tb, tb, tb, tb);
      char rv[32]; snprintf(rv, sizeof rv, "_t%d_r", tb);
      /* (a String answer the call hands on as its handle, which the consumer reads: call_lifted_reads_bytes) */
      if (rp.kind != RK_BOXED && rp.kind != RK_NONE && rp.as_ty == TY_STRING && repr_native_call_handle(c, id))
        emit_unbox_repr(c, repr_rendered(c, TY_STRING, 1), rv, b);
      else if (rp.kind != RK_BOXED && rp.kind != RK_NONE) emit_unbox_repr(c, rp, rv, b);
      else buf_puts(b, rv);
      buf_puts(b, "; })");
      return 1;
    }
    /* (a class value's reader takes no argument: its wrapper would drop one) */
    if (argc > 0 && target >= 0 && tm->def_node >= 0 && nt_int(nt, tm->def_node, "bam_reader", 0) && !nt_argv_has_splat(nt, argv, argc)) {
      emit_wrong_count(c, id, "0", 1, -1, NULL, b);
      return 1;
    }
    if (binop && argc > bop_ops && !bop_flat) {
      char exp[16];
      arity_expected(exp, sizeof exp, bop_min, bop_max);
      emit_wrong_count(c, id, exp, 1, argc, NULL, b);
      return 1;
    }
    /* When the target is unresolved under promote, fall back to the poly ABI
       (sp_RbVal self/args/return) rather than the legacy sp_int ABI: every
       method is poly-signatured in promote, so a `(void*, sp_int)->sp_int`
       cast would truncate the boxed args and return to garbage. */
    int poly_abi = !tm && g_promote_mode;
    TyKind tret = tm ? (TyKind)tm->ret : (poly_abi ? TY_POLY : TY_INT);
    /* A typed-array adapter (`<array>.method(:op)`) has no target scope; its
       Ruby return is op-dependent. Read it from the same shared helper the
       bind site stamps SP_BM_RET_* from, so the call site casts the raw
       register to the array/String it really is instead of an Integer. The
       adapter's fixed arg count is needed too: a trailing splat expands
       against it below, instead of being passed as one sp_int argument (which
       emitted a `sp_int = sp_PolyArray *` initializer and did not compile). */
    int adapter_argc = -1;
    TyKind adapter_ty = TY_UNKNOWN;   /* the adapter's receiver array kind */
    int adapter_push = 0;             /* `<array>.method(:push)`, variadic */
    int adapter_set = 0;              /* `<array>.method(:[]=)`, index+value slots */
    if (!tm) {
      int arecv = mn >= 0 ? nt_ref(nt, mn, "receiver") : -1;
      const char *asym = mn >= 0 ? method_sym_arg(c, mn) : NULL;
      TyKind at = (arecv >= 0 && asym)
                    ? method_obj_adapter_ret(repr_as_ty(c, arecv), asym) : TY_UNKNOWN;
      if (at != TY_UNKNOWN) {
        adapter_ty = repr_as_ty(c, arecv);
        if (!g_promote_mode) tret = at;
        adapter_argc = sp_streq(asym, "[]=") ? 2 : 1;
        adapter_push = sp_streq(asym, "push");
        adapter_set = sp_streq(asym, "[]=");
      }
    }
    if (!is_scalar_ret(tret)) tret = TY_INT;  /* aggregate ret: raw carrier */
    /* A Method whose target the site cannot name -- a local written to more
       than one method (method_recv_node declines it; inference bound the
       arguments to each target through method_recv_nodes), one read out of
       a slot -- is called through the stamped fixed casts below, one C
       argument per site argument. That is the whole call only when it passes
       plain positionals: a splat went over as one argument (`q.call(*s, 2)`
       into `def m(*r, p1)` did not compile, and bound `[[1]]` under
       promote), keywords rode as a trailing positional the thunk had to
       guess at (`**nil` never refused them), and the block was dropped. Such
       a call lays its arguments out as the site wrote them and hands them,
       with the block, to the Method's trampoline, whose thunk binds them by
       the target's parameters (sp_bm_call_spread). */
    if (!tm && adapter_argc < 0 && bm_call_needs_layout(nt, id, argv, argc)) {
      emit_bm_spread_call(c, id, recv, argv, argc, b);
      return 1;
    }
    /* A trailing splat with a statically-known target expands into the
       remaining declared params from the splatted array (#3248); the
       effective arg count becomes the target's residual arity. A wrapper
       whose call sites disagree takes one rest instead (bam_rest), which the
       arguments fill whatever their shape. */
    int splat_at2 = -1;
    int any_splat_arg = 0;
    for (int k = 0; k < argc; k++) {
      NodeKind aty3_k = nt_kind(nt, argv[k]);
      if (aty3_k == NK_SplatNode) { splat_at2 = k; any_splat_arg = 1; break; }
    }
    int bam_rest = tm && tm->rest_idx >= 0;
    int eargc = argc, tsplat = 0;
    /* a splat anywhere in a call to an operator's wrapper: every argument
       is spread into one array, whose length is the count CRuby checks,
       and the operands are read from it */
    if (bop_flat) { eargc = bop_ops; splat_at2 = 0; }
    else if (!bam_rest && splat_at2 >= 0 && splat_at2 == argc - 1 && (tm || adapter_argc >= 0)) {
      eargc = tm ? (tm->nparams - shift) : adapter_argc;
      if (eargc < splat_at2) eargc = splat_at2;
    }
    else splat_at2 = -1;   /* mid-list splat / unknown target: old path */
    buf_printf(b, "({ sp_BoundMethod *_t%d = ", tr); emit_expr(c, recv, b); buf_puts(b, "; ");
    /* The Method is a fresh allocation and the defaults evaluated below in
       this frame allocate too (`b = "x" * 64, c = Array.new(400) { }`): a
       collection between the two freed the Method and the call jumped
       through a garbage fn. Root it for the length of the expression. */
    buf_printf(b, "SP_GC_ROOT(_t%d); ", tr);
    /* An unresolved target (`self.class.method(:m)`, any class value that is
       not a statically-known constant) binds with a NULL fn -- there is no
       callable address. Invoking it jumped through NULL; the poly-slot and
       first-class routes decline with NoMethodError, so decline the same way
       here instead of dereferencing it. */
    /* a Method value that holds nil (`super_method` with no super): the
       call is nil's, which has no method of the name (`===` is nil's own) */
    if (cop != CALLABLE_OP_EQQ)
      buf_printf(b, "if (!_t%d) sp_raise_cls(\"NoMethodError\", \"undefined method '%s' for nil\"); ", tr, name);
    buf_printf(b, "if (!_t%d->fn) sp_raise_cls(\"NoMethodError\","
                  " sp_sprintf(\"undefined method '%%s' for an instance of Object\","
                  " _t%d->name ? _t%d->name : \"?\")); ", tr, tr, tr);
    /* A typed-array `push` adapter is variadic in CRuby, but the synthesized
       adapter pushes exactly ONE value. The generic single-cast call below
       would silently drop every value after the first (`m.call(*[3, 4])`
       answered `m.call(3)`), so invoke it once per value, materializing the
       full (fixed + splatted) argument list for a runtime count. */
    /* An Integer Array stores a nil element, and the adapter's sp_int slot
       has none: a value that may be nil goes in boxed */
    int adapter_num = !tm && !poly_abi && adapter_ty == TY_INT_ARRAY;
    int adapter_nil_val = 0;
    if (adapter_num && !any_splat_arg && argc == (adapter_set ? 2 : 1) && (adapter_push || adapter_set)) {
      TyKind vt = repr_as_ty(c, argv[argc - 1]);
      adapter_nil_val = vt == TY_NIL || vt == TY_POLY || repr_has_opt(c, argv[argc - 1]);
    }
    if (adapter_push && (any_splat_arg || argc != 1 || adapter_nil_val)) {
      /* Every value is evaluated first, into one rooted array, as CRuby
         evaluates the arguments before push looks at its receiver: a frozen
         Array refuses only then, with no value too (the adapter, which
         checks, is called once per value) */
      int tflat = emit_bm_flat_args(c, argv, argc, b);
      const char *fk = array_kind(adapter_ty);
      if (fk)
        buf_printf(b, "{ sp_%sArray *_f = (sp_%sArray *)_t%d->self; if (_f && _f->frozen) sp_raise_frozen_array_at(_f, %s); } ",
                   fk, fk, tr, adapter_ty == TY_STR_ARRAY ? "SP_BUILTIN_STR_ARRAY" : "SP_BUILTIN_INT_ARRAY");
      int ti = ++g_tmp;
      buf_printf(b, "for (sp_int _t%d = 0; _t%d < _t%d->len; _t%d++) { sp_RbVal _e = _t%d->data[_t%d]; ",
                 ti, ti, tflat, ti, tflat, ti);
      if (poly_abi)
        buf_printf(b, "((sp_RbVal (*)(void *, sp_RbVal))(uintptr_t)_t%d->fn)((void *)_t%d->self, _e); ", tr, tr);
      else {
        char _ak = adapter_arg_kind(adapter_ty, 1, 0, 0);
        if (adapter_num)
          buf_printf(b, "if (_e.tag == SP_TAG_NIL) sp_IntArray_push_nil((sp_IntArray *)_t%d->self); else ", tr);
        buf_printf(b, "((sp_int (*)(void *, sp_int))(uintptr_t)_t%d->fn)((void *)_t%d->self, ", tr, tr);
        emit_adapter_arg_boxed("_e", _ak, b);
        buf_puts(b, "); ");
      }
      buf_puts(b, "} ");
      /* push answers the receiver array itself. An adapter call has no
         target scope, so the analyzer types `.call` poly and the caller may
         dispatch on the result; box it here like the generic Method-call
         ABI's sp_bm_box_ret arm. */
      {
        char expr[32]; snprintf(expr, sizeof expr, "_t%d->self", tr);
        emit_boxed_text(c, adapter_ty, expr, b);
      }
      buf_puts(b, "; })");
      return 1;
    }
    /* the wrapper's rest takes every argument, each splat spread into it */
    int *atmp = NULL, *bxtmp = NULL;
    char (*bxref)[24] = NULL;
    if (bam_rest) {
      /* (a target with a keyword rest after its rest, a wrapper that hands
         keywords on: the site's keywords go to it as a Hash, the rest of the
         arguments to the rest) */
      int kwr = tm->kwrest_idx >= 0 && tm->kwrest_idx == tm->rest_idx + 1 && tm->nparams == tm->kwrest_idx + 1;
      int kwh = kwr ? nt_argv_kwh(nt, argv, argc) : -1;
      atmp = (int *)sp_xcalloc(2, sizeof(int));
      atmp[0] = emit_bm_flat_args(c, argv, kwh >= 0 ? argc - 1 : argc, b);
      eargc = 1;
      if (kwr) atmp[eargc++] = emit_kwrest_collect(c, tm, kwh, -1, TY_UNKNOWN, nt_ref(nt, id, "arguments"));
      goto bm_emit_call;
    }
    if (bop_flat) {
      tsplat = emit_bm_flat_args(c, argv, argc, b);
      buf_printf(b, "if (_t%d->len != %d) sp_raise_arity(_t%d->len, %d, %d, NULL); ",
                 tsplat, bop_ops, tsplat, bop_min, bop_max);
    }
    else if (splat_at2 >= 0) {
      tsplat = ++g_tmp;
      emit_root_ptr_node(c, "sp_PolyArray", argv[splat_at2], tsplat, " ", b);
    }
    /* A typed-array adapter's synthesized C function has a fixed parameter
       count (one for `[]`, two for `[]=`), but the call's C cast is built
       from the supplied count: too few arguments leave its later parameters
       reading an undefined register, so `ia.method(:[]=).call(0)` and
       `.call(*[0])` mutated the array with a garbage element instead of
       raising. CRuby raises ArgumentError; check the count before the cast.
       `push` is variadic and handled above. */
    if (!tm && adapter_argc >= 0 && !adapter_push) {
      if (splat_at2 < 0) {
        if (argc < adapter_argc) {
          char am[128];
          arity_message(am, sizeof am, argc, adapter_argc, adapter_argc + 1, NULL);
          buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\"); %s; })", am, default_value_from_compiler(c, tret));
          return 1;
        }
      }
      else {
        char given[48]; snprintf(given, sizeof given, "_t%d->len + %d", tsplat, splat_at2);
        buf_printf(b, "if (%s < %d) ", given, adapter_argc);
        emit_arity_raise(b, given, adapter_argc, adapter_argc + 1, NULL);
        buf_puts(b, "; ");
      }
    }
    /* A count past the adapter's fixed one (`[]` given a start and a
       length, `[]=` a start, a length and a value), or an index that is no
       Integer (a Range, a nil), is no call of the adapter's C function, which
       took its first operands and dropped the rest (`s.call(0, 2, 9)` set
       index 0 to 2): the boxed arguments go to the adapter's thunk, which
       answers each count Array's op takes and raises ArgumentError for any
       other, as through a poly slot */
    if (!tm && adapter_argc >= 0 && !adapter_push && splat_at2 < 0 && argc <= 16 &&
        (argc > adapter_argc || repr_as_ty(c, argv[0]) != TY_INT ||
         (!poly_abi && repr_has_opt(c, argv[0])) || adapter_nil_val)) {
      if (!g_cgp.needs_proc_poly_argslot) {
        g_cgp.needs_proc_poly_argslot = 1;
        buf_puts(&g_pbuf.proc_protos, "extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];\n");
      }
      /* (each held first: an argument that calls a Method or a Proc of its
         own writes the same slots) */
      int bt[16];
      for (int k = 0; k < argc; k++) {
        bt[k] = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = ", bt[k]);
        emit_boxed(c, argv[k], b);
        buf_puts(b, "; ");
        emit_named_root(c, TY_POLY, "_t", bt[k], b);
        buf_puts(b, " ");
      }
      for (int k = 0; k < argc; k++)
        buf_printf(b, "_sp_proc_poly_args[%d] = _t%d; ", k, bt[k]);
      buf_printf(b, "sp_bm_call_boxed(_t%d, %d); })", tr, argc);
      return 1;
    }
    atmp = eargc ? (int *)sp_xcalloc((size_t)eargc, sizeof(int)) : NULL;
    /* the same argument, kept in its own C type, so the decline path can box
       it without evaluating the expression twice; -1 where there is none */
    bxtmp = eargc ? (int *)sp_xcalloc((size_t)eargc, sizeof(int)) : NULL;
    for (int k = 0; k < eargc; k++) bxtmp[k] = -1;
    /* only the unresolved-target lane can fall back to the trampoline */
    int bm_want_boxed = !tm && adapter_argc < 0 && !poly_abi && splat_at2 < 0;
    bxref = eargc ? (char (*)[24])sp_xcalloc((size_t)eargc, 24) : NULL;
    /* an Integer or Float argument holding its nil is kept boxed (its temp
       is the sp_RbVal), and only the boxed lane can carry its nil */
    char bxo[16] = {0};
    int any_bxo = 0;
    /* Hoist each argument into a temp so both call arms (self-ful / self-less)
       reference it without re-evaluating (#3252). */
    for (int k = 0; k < eargc; k++) {
      atmp[k] = ++g_tmp;
      if (splat_at2 >= 0 && k >= splat_at2 && !tm) {
        /* A typed-array adapter's every fixed slot rides the sp_int register
           (an StrArray element is laundered as its pointer), and a runtime
           splat has no per-position type here, so launder each element the
           same way sp_poly_callable_spread/sp_proc_call_spread do. The KIND
           is its ABSOLUTE adapter position (`k`), not its offset inside the
           splat: a fixed argument before the splat still occupies slot 0, so
           `sa.method(:[]=).call(0, *vals)` must tag the first splat element
           as the VALUE, not the index. Under promote the adapter is
           poly-signatured and takes the boxed element. */
        char el[64];
        snprintf(el, sizeof el, "sp_PolyArray_get(_t%d, %d)", tsplat, k - splat_at2);
        if (poly_abi) buf_printf(b, "sp_RbVal _t%d = %s; ", atmp[k], el);
        else {
          char _ak = adapter_arg_kind(adapter_ty, adapter_push, adapter_set, k);
          buf_printf(b, "sp_int _t%d = ", atmp[k]);
          emit_adapter_arg_boxed(el, _ak, b);
          buf_puts(b, "; ");
        }
      }
      else if (splat_at2 >= 0 && k >= splat_at2) {
        /* an expanded splat element, coerced to the wrapper's param type */
        LocalVar *pp = (k + shift < tm->nparams && tm->pnames)
                         ? scope_local(tm, tm->pnames[k + shift]) : NULL;
        Repr param = repr_of_slot(c, pp);
        TyKind pt3 = pp ? param.as_ty : TY_INT;
        int o3 = param.kind == RK_OPT;
        char el[64];
        snprintf(el, sizeof el, "sp_PolyArray_get(_t%d, %d)", tsplat, k - splat_at2);
        if (pp) emit_slot_ctype(c, pp, b); else emit_ctype(c, TY_INT, b);
        buf_printf(b, " _t%d = ", atmp[k]);
        if (pt3 == TY_POLY) buf_puts(b, el);
        else if (o3) buf_printf(b, "%s(%s)", oint_unbox(pt3), el);
        else emit_unbox_repr(c, repr_rendered(c, pt3, param.handle), el, b);
        buf_puts(b, "; ");
        emit_named_root_h(c, pt3, param.handle, "_t", atmp[k], b);
        buf_puts(b, " ");
      }
      else if (tm && k + shift < tm->nparams) {
        LocalVar *pp = scope_local(tm, tm->pnames[k + shift]);
        Repr param = repr_of_slot(c, pp);
        TyKind pt3 = pp ? param.as_ty : TY_INT;
        /* the parameter's own slot type: emit_arg_or_default fills an oint
           parameter with an oint */
        if (pp) emit_slot_ctype(c, pp, b); else emit_ctype(c, TY_INT, b);
        buf_printf(b, " _t%d = ", atmp[k]);
        emit_arg_or_default(c, tm, k + shift, argv[k], b);
        buf_puts(b, "; ");
        emit_named_root_h(c, pt3, param.handle, "_t", atmp[k], b);
        buf_puts(b, " ");
      }
      else if (poly_abi) { buf_printf(b, "sp_RbVal _t%d = ", atmp[k]); emit_boxed(c, argv[k], b); buf_puts(b, "; "); emit_named_root(c, TY_POLY, "_t", atmp[k], b); }
      else if (!tm && adapter_argc >= 0) {
        char _ak = adapter_arg_kind(adapter_ty, adapter_push, adapter_set, k);
        buf_printf(b, "sp_int _t%d = ", atmp[k]);
        emit_adapter_arg_static(c, argv[k], _ak, b);
      }
      else if (proc_slot_is_ptr(repr_as_ty(c, argv[k]))) {
        /* Hold the value in its own C type first, then launder. The raw
           sp_int carries no class, and the generic trampoline this site
           falls back to reads the BOXED argument channel -- so the boxed
           form has to come from the same single evaluation, not from a
           second one (an argument with a side effect must run once). */
        TyKind pk = repr_as_ty(c, argv[k]);
        bxtmp[k] = ++g_tmp;
        emit_ctype(c, pk, b); buf_printf(b, " _t%d = ", bxtmp[k]); emit_expr(c, argv[k], b); buf_puts(b, "; ");
        emit_named_root(c, pk, "_t", bxtmp[k], b); buf_puts(b, " ");
        /* The proc argument channel carries a String's handle. */
        int hdl = (ty_is_string(pk));
        buf_printf(b, "sp_int _t%d = (sp_int)(uintptr_t)(%s_t%d%s)", atmp[k], hdl ? "sp_strface_h_bytes(" : "", bxtmp[k], hdl ? ")" : "");
      }
      else {
        Repr pkr = repr_of(c, argv[k]);
        TyKind pk = pkr.as_ty;
        if (bm_want_boxed && k < 16 && oint_kind(pk) && repr_has_opt(c, argv[k])) {
          bxtmp[k] = ++g_tmp; bxo[k] = 1; any_bxo = 1;
          buf_printf(b, "sp_RbVal _t%d = %s(", bxtmp[k], pk == TY_FLOAT ? "sp_box_ofloat" : "sp_box_oint");
          emit_oint_expr(c, argv[k], pk, b); buf_puts(b, "); ");
          buf_printf(b, "sp_int _t%d = _t%d.v.i", atmp[k], bxtmp[k]);
        }
        else if (bm_want_boxed && !ty_is_nil_void_or_unknown(pk)) {
          bxtmp[k] = ++g_tmp;
          emit_ctype(c, pk, b); buf_printf(b, " _t%d = ", bxtmp[k]); emit_expr(c, argv[k], b); buf_puts(b, "; ");
          emit_named_root(c, pk, "_t", bxtmp[k], b); buf_puts(b, " ");
          buf_printf(b, "sp_int _t%d = ", atmp[k]);
          if (pkr.kind == RK_BOXED) buf_printf(b, "_t%d.v.i", bxtmp[k]);
          /* (a value held in a C struct, a Class, has no cast to the raw
             slot: the slot takes its box's payload, as a boxed one's) */
          else if (pkr.kind == RK_STRUCT) {
            char tv[24]; snprintf(tv, sizeof tv, "_t%d", bxtmp[k]);
            buf_puts(b, "("); emit_boxed_text(c, pk, tv, b); buf_puts(b, ").v.i");
          }
          else buf_printf(b, "(sp_int)(_t%d)", bxtmp[k]);
        }
        else {
          /* `nil` has no C value to hold in a typed temp -- its C type is
             void -- so it keeps the plain sp_int slot. The boxed channel
             still has everything it needs: the slot is the single
             evaluation, and the boxed form of nil is a constant. */
          buf_printf(b, "sp_int _t%d = ", atmp[k]); emit_expr(c, argv[k], b);
          if (bm_want_boxed && pk == TY_NIL) bxtmp[k] = atmp[k];
        }
      }
      buf_puts(b, "; ");
    }
    /* A top-level def has a self-less C ABI (fn(args)); an object-bound method
       is fn(self, args). The bound method carries a NULL self for the former. */
  bm_emit_call:;
    /* An unresolved target (a Method that arrived through a parameter or a
       slot) has no static return type: the bind site stamped the kind of its
       C return, and the call reads it the way the poly-slot arms do -- the
       sp_RbVal cast for a poly-returning target, the sp_int cast boxed by
       sp_bm_box_ret for every other -- so the value is a boxed poly rather
       than the raw register read as an Integer (a String answered its
       pointer, a poly two registers of garbage, #4445). The argument classes
       are checked against the stamp too when the call site can spell them;
       a target that cannot ride the cast raises the same NoMethodError the
       poly-slot call does instead of reading garbage. */
    int bm_dyn = !tm && !poly_abi;
    char bm_sig[8 * 64 + 1]; bm_sig[0] = 0;
    /* An over-arity typed-array adapter call (`arr.method(:[]=).call(0, 9,
       8)`) has no over-count to validate: the adapter's C function ignores
       operands past the slots it models, and its own per-slot emission
       already class-checks the modeled ones. Skipping the stamped-ABI gate
       here keeps that shape from raising; the boxing below still applies. */
    int bm_over_arity_adapter = adapter_argc >= 0 && eargc > adapter_argc;
    /* every argument kept a typed temp, so each can be boxed from the value
       already evaluated -- the precondition for handing them to the
       trampoline without evaluating anything a second time */
    /* A call with no arguments has nothing to box and no temps to hold it
       (they are allocated per argument): it can always take the boxed
       lane, which is how a target with an omitted optional is called
       (`q.call` on `def o(p = 51)`, which the zero-width stamp declines). */
    int bm_boxed_ok = bm_want_boxed && (eargc == 0 || (bxtmp && bxref)) && eargc <= 16;
    for (int k = 0; k < eargc && bm_boxed_ok; k++) {
      if (bxtmp[k] < 0) { bm_boxed_ok = 0; break; }
      snprintf(bxref[k], 24, "_t%d", bxtmp[k]);
    }
    int bm_sig_ok = bm_dyn && splat_at2 < 0 && !bm_over_arity_adapter && !any_bxo &&
                    call_arg_sig(c, argv, eargc, bm_sig, sizeof bm_sig);
    /* the promote counterpart of the legacy gate below: a dynamic target
       under promote is only callable through the sp_RbVal casts when its
       bind-time poly-ABI stamp says its C signature IS that (and at the
       exact fixed arity); anything else raises the same NoMethodError the
       legacy gate produces instead of reading garbage registers. An
       over-arity adapter call skips the gate for the same reason bm_sig_ok
       does: the extra operands are ignored by the adapter's C function. */
    int bm_poly_gate = poly_abi && splat_at2 < 0 && !bm_over_arity_adapter;
    if (bm_dyn) {
      if (bm_sig_ok) {
        /* The stamped legacy cast does not fit this Method. That is not the
           same as the Method being uncallable: its own thunk, or the poly
           ABI, may take exactly these arguments -- a Float where the site
           could only classify sp_int, a count the stamp does not carry. Hand
           the boxed arguments to the generic trampoline, which picks a lane
           and raises the NoMethodError itself when none fits, rather than
           refusing here on the strength of one lane's answer (#4542). */
        buf_printf(b, "!sp_bm_legacy_abi_ok(_t%d, %d, \"%s\") ? (", tr, eargc, bm_sig);
        if (bm_boxed_ok) {
          for (int k = 0; k < eargc; k++) {
            buf_printf(b, "_sp_proc_poly_args[%d] = ", k);
            emit_boxed_text(c, bxo[k] ? TY_POLY : repr_as_ty(c, argv[k]), bxref[k], b);
            buf_puts(b, ", ");
          }
          buf_printf(b, "sp_bm_call_boxed_kw(_t%d, %d, 1)", tr, eargc);
        }
        else buf_printf(b, "sp_raise_nomethod(sp_nomethod_msg(\"%s\", sp_box_obj(_t%d, SP_BUILTIN_METHOD))), sp_box_nil()", name, tr);
        buf_puts(b, ") : ");
      }
      else if (bm_boxed_ok) {
        /* No legacy signature could be built for this site at all: an
           argument the classifier cannot place in an sp_int slot -- a Float,
           a poly value -- means the legacy cast is not merely unlikely to
           fit, it is certainly wrong. Falling through to it read a Float's
           bits as an integer and `m.call(3.5)` answered false. There is
           nothing to test at run time here: go straight to the boxed lane. */
        for (int k = 0; k < eargc; k++) {
          buf_printf(b, "_sp_proc_poly_args[%d] = ", k);
          emit_boxed_text(c, bxo[k] ? TY_POLY : repr_as_ty(c, argv[k]), bxref[k], b);
          buf_puts(b, ", ");
        }
        buf_printf(b, "sp_bm_call_boxed_kw(_t%d, %d, 1); })", tr, eargc);
        free(atmp); free(bxtmp); free(bxref);
        return 1;
      }
      buf_printf(b, "_t%d->legacy_ret == SP_BM_RET_POLY ? (", tr);
    }
    if (bm_poly_gate) {
      /* The poly stamp not fitting is one lane's answer, as the legacy gate
         above says: the boxed arguments go to the generic trampoline, the
         Method's own thunk, which raises itself when nothing fits (a local
         re-written to a Method of another signature reaches this) */
      buf_printf(b, "!sp_bm_poly_abi_ok(_t%d, %d) ? (", tr, eargc);
      /* a target stamped only with the legacy ABI and no thunk (a bound
         builtin's __bam_ wrapper: `method(:puts)` in a local also written
         another Method) takes the legacy cast its stamp names, as the
         default build's gate does */
      int bm_leg = !tm && adapter_argc < 0 && call_arg_sig(c, argv, eargc, bm_sig, sizeof bm_sig);
      if (bm_leg) {
        buf_printf(b, "sp_bm_legacy_abi_ok(_t%d, %d, \"%s\") ? (", tr, eargc, bm_sig);
        emit_bm_legacy_casts_boxed(c, tr, eargc, argv, atmp, b);
        buf_puts(b, ") : (");
      }
      if (eargc <= 16 && !(tm == NULL && adapter_argc >= 0)) {
        for (int k = 0; k < eargc; k++) buf_printf(b, "_sp_proc_poly_args[%d] = _t%d, ", k, atmp[k]);
        /* an unresolved target's call is plain positionals here (the rest
           took the layout lane above): a trailing Hash is a positional */
        if (!tm) buf_printf(b, "sp_bm_call_boxed_kw(_t%d, %d, 1)", tr, eargc);
        else buf_printf(b, "sp_bm_call_boxed(_t%d, %d)", tr, eargc);
      }
      else buf_printf(b, "sp_raise_nomethod(sp_nomethod_msg(\"%s\", sp_box_obj(_t%d, SP_BUILTIN_METHOD))), sp_box_nil()", name, tr);
      if (bm_leg) buf_puts(b, ")");
      buf_puts(b, ") : (");
      /* the poly ABI shares the legacy stamps' ret kinds: dispatch the same
         three casts (poly / nil / int-boxed) over sp_RbVal argument slots */
      buf_printf(b, "_t%d->legacy_ret == SP_BM_RET_POLY ? (", tr);
    }
    /* A dynamic Method's target is called through the cast its stamped
       return kind names: the 16-byte poly return as sp_RbVal, a nil-returning
       target (C void) as void, everything else as the sp_int the legacy ABI
       carries. The void arm is not a nicety: wasm checks the callee's
       signature at the call and traps on an sp_int cast of a void function
       (a native target read a leftover register and boxed nil regardless). */
    static const int bm_passes[3] = { 0, 2, 1 };   /* poly, nil, int */
    int bm_kinds = bm_dyn || bm_poly_gate;   /* ret-kind-dispatched cast passes */
    /* a target that keeps the call's block takes it as the trailing
       sp_Proc * of its own signature (the __bam_ wrapper's &__bam_b) */
    int tm_takes_blk = tm && tm->blk_param && tm->blk_param[0] && !tm->yields;
    for (int pi = 0; pi < (bm_kinds ? 3 : 1); pi++) {
    int pass = bm_passes[pi];
    if (pass == 2) buf_printf(b, ") : _t%d->legacy_ret == SP_BM_RET_NIL ? ((", tr);
    if (pass == 1) buf_printf(b, "), sp_box_nil()) : sp_bm_box_ret(_t%d, ", tr);
    buf_printf(b, "_t%d->recv_bound ? ", tr);
    /* a target that answers its nil beside the value is called through
       that return type, and the call answers that oint where its consumer
       takes one (node_is_oint follows the target), else unwrapped (nil
       raises as a plain consumer's would) */
    int oret = !bm_kinds && tm && method_ret_is_oint(tm);
    int oret_unwrap = oret && !repr_opt_producer(c, id);
    for (int arm = 0; arm < 2; arm++) {
      if (arm) buf_puts(b, " : ");
      if (oret_unwrap) buf_printf(b, "%s(", oint_arg(tret));
      buf_puts(b, "((");
      if (bm_kinds) buf_puts(b, pass == 0 ? "sp_RbVal" : pass == 2 ? "void" : "sp_int");
      else if (oret) buf_puts(b, oint_ctype(tret));
      else emit_repr_ctype(c, repr_rendered(c, tret, tm != NULL && tret == TY_STRING), b);
      buf_puts(b, " (*)(");
      const char *sct = bm_self_ctype(c, tm, shift);
      if (arm == 0) buf_puts(b, sct);
      for (int k = 0; k < eargc; k++) {
        if (arm == 0 || k) buf_puts(b, ", ");
        if (tm && k + shift < tm->nparams) {
          /* the target's own C parameter type: an oint slot included */
          LocalVar *pp = scope_local(tm, tm->pnames[k + shift]);
          if (pp && pp->type != TY_UNKNOWN) emit_slot_ctype(c, pp, b); else emit_ctype(c, pp ? pp->type : TY_INT, b);
        }
        else if (poly_abi) buf_puts(b, "sp_RbVal");
        else buf_puts(b, "sp_int");
      }
      if (tm_takes_blk) buf_puts(b, arm == 0 || eargc > 0 ? ", sp_Proc *" : "sp_Proc *");
      else if (arm != 0 && eargc == 0) buf_puts(b, "void");
      buf_printf(b, "))(uintptr_t)_t%d->fn)(", tr);
      if (arm == 0) { char sx[32]; snprintf(sx, sizeof sx, "_t%d", tr); emit_bm_self_arg(sct, sx, b); }
      for (int k = 0; k < eargc; k++) {
        if (arm == 0 || k) buf_puts(b, ", ");
        buf_printf(b, "_t%d", atmp[k]);
      }
      if (tm_takes_blk) emit_method_call_block(c, id, tm, arm == 0 || eargc > 0, b);
      buf_puts(b, ")");
      if (oret_unwrap) buf_puts(b, ")");
    }
    if (pass == 1) buf_puts(b, ")");
    }
    if (bm_poly_gate) buf_puts(b, ")");
    buf_puts(b, "; })");
    free(atmp); free(bxtmp); free(bxref);
    return 1;
  }

  /* <proc>.call(args) / .() / [] / yield -> sp_proc_call with the sp_int[] ABI.
     (A `&block`-param `.call` is handled earlier by the inline path, whose
     receiver name matches g_block_param_name; this is the escaped-value case.) */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_PROC &&
      (is_call_or_yield(name) ||
       (cop == CALLABLE_OP_EQQ && argc == 1))) {
    Repr rtyr = repr_of(c, id);
    TyKind rty = rtyr.as_ty;       /* the call's result = proc's body return */
    /* `pr&.call(...)`: a nil proc answers nil and the call does not run. The
       receiver goes into a temp the call below reads (through the argument
       override), so it is evaluated once. Without this the nil receiver
       reached sp_proc_recv, which raises -- as `pr.call` should (#4844). */
    if (nt_safe_nav(nt, id) && g_cg.arm.sn_proc_node != id && g_argov.n < MAX_ARG_OVERRIDE) {
      int tq = ++g_tmp;
      Buf rq; memset(&rq, 0, sizeof rq); emit_expr(c, recv, &rq);
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_Proc", tq, rq.p, "\n");
      free(rq.p);
      view_bind_temp(recv, tq);
      int sv = g_cg.arm.sn_proc_node; g_cg.arm.sn_proc_node = id;
      Buf cb; memset(&cb, 0, sizeof cb);
      /* an Integer / Float answer is an sp_oint: nil for the skipped call,
         the call's own oint otherwise (`&.` makes this node an oint) */
      if (oint_kind(rty)) emit_oint_expr(c, id, rty, &cb); else emit_expr(c, id, &cb);
      g_cg.arm.sn_proc_node = sv;
      view_unbind(g_argov.n - 1);
      const char *nilv = rtyr.kind == RK_BOXED || rty == TY_UNKNOWN ? "sp_box_nil()"
                       : oint_kind(rty) ? oint_nil(rty) : default_value_from_compiler(c, rty);
      buf_printf(b, "(_t%d ? %s : %s)", tq, cb.p ? cb.p : nilv, nilv);
      free(cb.p);
      return 1;
    }
    /* a nil receiver raises NoMethodError, except for `===`, which nil
       answers itself (false) */
    int proc_nil_raises = cop != CALLABLE_OP_EQQ;
    const char *proc_meth = cop == CALLABLE_OP_AREF ? "[]"
                          : nt_str(nt, id, "written_name") ? nt_str(nt, id, "written_name")
                          : "call";
    /* A spread materializes the positional arguments and keyword hash.
       Capture the receiver first, then expand the arguments before an
       &expression can rebind the Proc or mutate the source Hash. */
    int spread_recv = -1, spread_args = -1;
    char kwp[24];
    if (call_args_need_spread(nt, argv, argc)) {
      Buf pr = expr_buf(c, recv);
      spread_recv = ++g_tmp;
      emit_indent(g_pre, g_indent);
      emit_root_ptr(g_pre, "sp_Proc", spread_recv, pr.p, "\n");
      free(pr.p);
      spread_args = emit_spread_args_kw(c, argv, argc, kwp, sizeof kwp);
    }
    /* `.call { |x| ... }`: the literal block rides the _sp_proc_blk
       side-channel to the callee's &block param (#2648), and so does a Proc
       passed with `&` (`pr.call(1, &b)`). It is handed to the call itself
       (sp_proc_call_blk), which sets the channel as it enters the body:
       published here, ahead of the arguments, it was taken by a `&b` proc
       an argument called, and left behind for the next `&b` body when this
       one took no block. The temp keeps it rooted for the call. */
    char blk_tmp[24] = "";
    {
      /* a forwarded `&blk` or `&` resolves as a Method call's does
         (forwarded_real_proc) */
      int cblk0 = nt_ref(nt, id, "block"), cblk = resolve_forwarded_block(c, cblk0);
      int cbx = cblk >= 0 && nt_kind(nt, cblk) == NK_BlockArgumentNode ? nt_ref(nt, cblk, "expression") : -1;
      Buf bpv; memset(&bpv, 0, sizeof bpv);
      const char *fwd = forwarded_real_proc(cblk0, cblk);
      if (fwd) buf_puts(&bpv, fwd);
      if (fwd || (cbx >= 0 && emit_block_arg_proc(c, cbx, &bpv))) {
        int tb = ++g_tmp;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d);%c", tb, bpv.p, tb, 10);
        snprintf(blk_tmp, sizeof blk_tmp, "_t%d", tb);
      }
      free(bpv.p);
      if (cblk >= 0 && nt_kind(nt, cblk) == NK_BlockNode) {
        int tb = ++g_tmp;
        /* render the proc value first: a capturing block's emission writes its
           own prelude (capture struct fill) to g_pre, which must land as whole
           statements before this line */
        Buf pv; memset(&pv, 0, sizeof pv);
        emit_proc_literal(c, cblk, &pv);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d);%c", tb, pv.p ? pv.p : "NULL", tb, 10);
        snprintf(blk_tmp, sizeof blk_tmp, "_t%d", tb);
        free(pv.p);
      }
    }
    if (spread_args >= 0) {
      buf_puts(b, blk_tmp[0] ? "((void)sp_proc_call_spread_blk(" : "((void)sp_proc_call_spread(");
      if (proc_nil_raises) buf_puts(b, "sp_proc_recv(");
      buf_printf(b, "_t%d", spread_recv);
      if (proc_nil_raises) buf_printf(b, ", \"%s\")", proc_meth);
      if (blk_tmp[0]) buf_printf(b, ", %s", blk_tmp);
      buf_printf(b, ", sp_box_poly_array(_t%d), %s), ", spread_args, kwp);
      emit_proc_ret_unbox(c, rty, b);
      buf_puts(b, ")");
      return 1;
    }
    /* Universal boxed return: the proc publishes its result in _sp_proc_poly_ret
       (see emit_proc_literal); evaluate the call for effect, then unbox the slot
       to the call's inferred type. */
    buf_puts(b, blk_tmp[0] ? "((void)sp_proc_call_blk(" : "((void)sp_proc_call(");
    if (proc_nil_raises) buf_puts(b, "sp_proc_recv(");
    /* The receiver and the argument list are two operands of ONE C call, and C
       does not order them. A receiver that is itself a call publishes into --
       and its callee's prologue then clears -- the same _sp_proc_poly_args
       slots this argument list writes. `o.call(f).call(x)` lost x that way:
       the argument was published, the receiver's own call ran afterwards and
       wiped the slot, and the inner lambda read nil (#4328). Evaluating a
       non-trivial receiver into a temp first is what orders it before the
       publish -- the same reason the arguments themselves are hoisted in
       emit_proc_call_args. */
    {
      NodeKind rk = nt_kind(nt, recv);
      if (nt_is_lvar_or_ivar_read_kind(rk) ||
          rk == NK_ConstantReadNode || rk == NK_SelfNode)
        emit_expr(c, recv, b);
      else {
        Repr rctr = repr_of(c, recv);
        TyKind rct = rctr.as_ty;
        Buf rb = expr_buf(c, recv);
        int tr = ++g_tmp;
        emit_indent(g_pre, g_indent);
        if (c_type_name(rct) || ty_is_object(rct)) emit_ctype(c, rct, g_pre);
        else buf_puts(g_pre, "sp_RbVal");
        buf_printf(g_pre, " _t%d = %s;\n", tr, rb.p ? rb.p : "");
        free(rb.p);
        emit_indent(g_pre, g_indent);
        if (rctr.kind == RK_BOXED) buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", tr);
        else buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
        buf_printf(b, "_t%d", tr);
      }
    }
    if (proc_nil_raises) buf_printf(b, ", \"%s\")", proc_meth);
    if (blk_tmp[0]) buf_printf(b, ", %s", blk_tmp);
    buf_puts(b, ", ");
    emit_proc_call_args(c, id, argc, argv, b, 1);  /* emits args + the closing `)` */
    buf_puts(b, ", ");
    emit_proc_ret_unbox(c, rty, b);
    buf_puts(b, ")");
    return 1;
  }

  /* Proc introspection: arity / lambda? read the sp_Proc metadata directly. */
  /* proc << proc / proc >> proc -> composed Proc. f<<g = f(g(x)) (outer f,
     inner g); f>>g = g(f(x)) (outer g, inner f). */
  if (recv >= 0 && argc == 1 && (is_shift_op(name)) &&
      (repr_as_ty(c, recv) == TY_PROC || repr_as_ty(c, recv) == TY_CURRY ||
       repr_of(c, recv).kind == RK_BOXED) &&
      (repr_as_ty(c, argv[0]) == TY_PROC || repr_as_ty(c, argv[0]) == TY_CURRY ||
       repr_of(c, argv[0]).kind == RK_BOXED) &&
      /* `<<` on a boxed receiver is far more often Array/String append, so a
         poly receiver composes only through `>>`, which nothing else spells */
      (repr_of(c, recv).kind != RK_BOXED || cop == CALLABLE_OP_RSHIFT) &&
      (repr_of(c, recv).kind != RK_BOXED || repr_of(c, argv[0]).kind != RK_BOXED)) {
    int fwd = cop == CALLABLE_OP_RSHIFT;
    /* Both operands are usually built right here (`f >> g` on two literal
       procs), and C does not order the two argument expressions -- whichever
       runs first is held by nothing while the second allocates, so a
       collection in between frees it. Evaluate them into rooted temps first. */
    int t1 = ++g_tmp, t2 = ++g_tmp;
    /* a Proc read out of a container arrives boxed: unwrap it (#3655) */
    #define SP_EMIT_PROC_OPERAND(nd_) do { \
      if (repr_of(c, (nd_)).kind == RK_BOXED) { \
        buf_puts(b, "sp_poly_to_proc("); emit_boxed(c, (nd_), b); buf_puts(b, ")"); \
      } \
      else if (repr_as_ty(c, (nd_)) == TY_CURRY) { \
        /* a curry accumulates arguments; composition threads Procs (#3864) */ \
        buf_puts(b, "sp_curry_to_proc("); emit_expr(c, (nd_), b); buf_puts(b, ")"); \
      } \
      else emit_expr(c, (nd_), b); \
    } while (0)
    buf_printf(b, "({ sp_Proc *_t%d = ", t1);
    if (fwd) SP_EMIT_PROC_OPERAND(argv[0]); else SP_EMIT_PROC_OPERAND(recv);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_Proc *_t%d = ", t1, t2);
    /* (a boxed receiver that is an UnboundMethod has no #>>: CRuby's NoMethodError, not its conversion) */
    if (fwd && repr_of(c, recv).kind == RK_BOXED) {
      int tu = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tu); emit_boxed(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p && "
                    "((sp_BoundMethod *)_t%d.v.p)->unbound) sp_raise_poly_nomethod0(\">>\", _t%d); sp_poly_to_proc(_t%d); })",
                 tu, tu, tu, tu, tu, tu, tu);
    }
    else if (fwd) SP_EMIT_PROC_OPERAND(recv); else SP_EMIT_PROC_OPERAND(argv[0]);
    #undef SP_EMIT_PROC_OPERAND
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_proc_compose(_t%d, _t%d); })", t2, t1, t2);
    return 1;
  }
  /* Composing something that can never answer #call (`f >> 1`): CRuby's
     Proc#>> refuses the operand up front. Both operands still evaluate,
     receiver first, before the raise. A reopened builtin with its own
     #call disarms the rule, mirroring the inference side. */
  if (recv >= 0 &&
      (repr_as_ty(c, recv) == TY_PROC || repr_as_ty(c, recv) == TY_CURRY ||
       repr_as_ty(c, recv) == TY_METHOD) &&
      argc == 1 && (is_shift_op(name)) &&
      ty_never_callable(repr_as_ty(c, argv[0])) &&
      !user_defines_or_reads(c, "call")) {
    buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, "); (void)("); emit_boxed(c, argv[0], b);
    buf_puts(b, "); sp_raise_cls(\"TypeError\", \"callable object is expected\");"
                " (sp_Proc *)NULL; })");
    return 1;
  }
  /* Proc's receiver-and-argument arms (arity, lambda?, inspect/to_s, the
     identity and state predicates, freeze/dup/clone/itself, to_proc,
     parameters, source_location): builtin-op rows (builtin_ops.c) */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_PROC &&
      emit_builtin_op(c, id, recv, TY_PROC, name, b)) return 1;
  return 0;
}

/* Method and UnboundMethod objects: instance_method, method(:sym), bind / bind_call, owner,
   original_name, arity, parameters, receiver, unbind, super_method, source_location, to_proc */
/* The test a method_missing Method mi's capture id runs first, the
   respond_to_missing? method q of mi's class (cplan_missing_guard) on the
   receiver held in _t<tmp> (-1: self), with include_private false for a
   public_method, as the head of a comma expression the caller closes:
   CRuby's NameError when it answers false */
static void emit_missing_guard(Compiler *c, int id, int mi, int q, int tmp, const char *sym, Buf *b) {
  buf_printf(b, "((void)(%s(", mc_method(c, &c->scopes[q]));
  if (tmp >= 0) buf_printf(b, "_t%d", tmp);
  else buf_puts(b, g_cg.self.self);
  buf_printf(b, ", %d) || (sp_raise_cls(\"NameError\", (&(\"\\xff\" \"undefined method '%s' for class '%s'\")[1])), 0)), ",
             !nt_int(c->nt, id, "public_capture", 0), sym, method_desc_class_name(c, c->scopes[mi].class_id));
}

/* A public capture rejects a real hidden method before any
   respond_to_missing? handling for a name the receiver lacks. */
static void emit_guarded_public_capture(Compiler *c, int id, const char *sym, int cls, int boxed_receiver, Buf *b) {
  if (!c->n_prepend_cells || !nt_int(c->nt, id, "public_capture", 0)) return;
  int key = 0;
  for (int k = boxed_receiver >= 0 ? 0 : cls; k >= 0 && k < c->nclasses; k++) {
    CplanCells cs;
    if (cplan_guarded_presence(c, k, sym, 0, &cs)) {
      if (boxed_receiver >= 0) {
        if (!key) {
          key = ++g_tmp;
          buf_printf(b, "int _t%d = ", key);
          emit_poly_dispatch_key(c, boxed_receiver, 1, 1, 0, b);
          buf_puts(b, "; ");
        }
        buf_printf(b, "if (_t%d == %d) { ", key, k);
      }
      int vis = ++g_tmp;
      buf_printf(b, "int _t%d = ", vis);
      emit_guarded_presence(c, &cs, b);
      buf_printf(b, "; if (_t%d & 6) { sp_exc_stage_name(", vis);
      emit_str_literal(b, sym);
      buf_printf(b, "); sp_exc_stage_recv(sp_box_class((sp_Class){%d})); "
                    "sp_raise_cls(\"NameError\", sp_sprintf(\"method '%%s' for class '%%s' is %%s\", \"", k);
      emit_c_escaped(b, sym);
      buf_puts(b, "\", \"");
      emit_c_escaped(b, method_desc_class_name(c, k));
      buf_printf(b, "\", _t%d == 4 ? \"private\" : \"protected\")); } ", vis);
      if (boxed_receiver >= 0) buf_puts(b, "} ");
    }
    if (boxed_receiver < 0) break;
  }
}

/* A public_method on a boxed receiver held in _t<tv>: a value of a class
   whose method of the name is private or protected where the capture runs
   raises CRuby's NameError, as the capture on an object of one class does
   (CallPlan.closed). A visibility only the run decides is not asked here. */
static void emit_boxed_public_capture_closed(Compiler *c, int id, const char *sym, int tv, Buf *b) {
  if (!sym || !nt_int(c->nt, id, "public_capture", 0)) return;
  /* (a method Ruby makes private wherever it is defined, whatever the value: its class's) */
  if (builtin_private_object_method(sym)) {
    buf_printf(b, "{ sp_exc_stage_recv(sp_box_class(sp_poly_class_val(_t%d))); sp_exc_stage_name(", tv);
    emit_str_literal(b, sym);
    buf_puts(b, "); sp_raise_cls(\"NameError\", sp_sprintf(\"method '%s' for class '%s' is private\", ");
    emit_str_literal(b, sym);
    buf_printf(b, ", sp_poly_class_name(_t%d))); } ", tv);
  }
  int n = 0, open = 0;
  CplanClassArm *arms = cplan_capture_class_arms(c, id, sym, &n);
  for (int i = 0; i < n; i++) {
    int k = arms[i].cls;
    if (arms[i].mi < 0 || c->scopes[arms[i].mi].is_cmethod) continue;
    int vis = cplan_method_vis(c, id, k, sym, 0, NULL);
    if (vis != SP_VIS_PRIVATE && vis != SP_VIS_PROTECTED) continue;
    /* (an exception subclass's object boxes as the builtin exception: its class is by name) */
    if (!open) {
      int exc = 0;
      for (int j = i; j < n && !exc; j++) exc = class_is_exc_subclass(c, arms[j].cls) && vis_words_always_run(c);
      buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ) switch (", tv);
      if (exc) buf_printf(b, "_t%d.cls_id == SP_BUILTIN_EXCEPTION ? sp_exc_user_cls_id(_t%d) : _t%d.cls_id", tv, tv, tv);
      else buf_printf(b, "_t%d.cls_id", tv);
      buf_puts(b, ") {");
    }
open = 1;
    buf_printf(b, " case %d: sp_exc_stage_recv(sp_box_class((sp_Class){%d})); sp_exc_stage_name(", k, k);
    emit_str_literal(b, sym);
    buf_puts(b, "); sp_raise_cls(\"NameError\", (&(\"\\xff\" \"method '\" \"");
    emit_c_escaped(b, sym);
    buf_puts(b, "\" \"' for class '\" \"");
    emit_c_escaped(b, method_desc_class_name(c, k));
    buf_printf(b, "\" \"' is %s\")[1])); break;", vis == SP_VIS_PRIVATE ? "private" : "protected");
  }
  if (open) buf_puts(b, " } ");
  free(arms);
}

/* A bind_call's call of the Method bound in block temp tr (recv read as
   it, view_bind_temp): what the call hoists (emit_bound_method_call,
   emit_bm_spread_call) goes in the block too, after the temp, where the
   temp is in scope */
static void emit_bound_call_in_block(Compiler *c, int id, Buf *b, const NodeTable *nt, int recv, int tr, int argc,
                                     const int *argv) {
  Buf pre = {0}, call = {0};
  Buf *sv_pre = g_pre;
  int sv_indent = g_indent;
  g_pre = &pre;
  g_indent = 0;
  int vr = view_bind_temp(recv, tr);
  emit_call_callable_arms(c, id, &call, nt, "call", recv, argc, argv);
  view_unbind(vr);
  g_pre = sv_pre;
  g_indent = sv_indent;
  buf_drain_to(&pre, b);
  buf_drain_to(&call, b);
}

/* What a Method keeps beside its self slot, around its constructor: a
   builtin bound by its pointer keeps its box's class id (sp_bm_set_self_cls),
   and a class value the program may rebind keeps itself
   (sp_bm_set_self_class), which #receiver reads back (method_keeps_receiver). */
static int method_keeps_class(Compiler *c, int recv) {
  return recv >= 0 && repr_of(c, recv).kind == RK_STRUCT && method_keeps_receiver(c, recv);
}
static void emit_bm_self_keep_open(Compiler *c, int recv, int set_cls, Buf *b) {
  if (set_cls) buf_puts(b, "sp_bm_set_self_cls(");
  if (method_keeps_class(c, recv)) buf_puts(b, "sp_bm_set_self_class(");
}
static void emit_bm_self_keep_close(Compiler *c, int recv, int set_cls, TyKind self_box_ty, int self_tmp, Buf *b) {
  if (method_keeps_class(c, recv)) { buf_puts(b, ", "); emit_expr(c, recv, b); buf_puts(b, ")"); }
  if (!set_cls) return;
  /* (the temporary is a void *: a String handle is named as one, so the
     box is the handle's own and nothing allocates before the Method is
     rooted) */
  char st[48];
  /* (a bare capture's self, emit_method_obj_target's self_sub: the self text of the body it is in, an inlined
     body's receiver's, as the self slot takes it) */
  if (!self_tmp) snprintf(st, sizeof st, "%s", g_cg.self.self ? g_cg.self.self : "self");
  else if (self_box_ty == TY_STRING) snprintf(st, sizeof st, "((sp_String *)_t%d)", self_tmp);
  else snprintf(st, sizeof st, "_t%d", self_tmp);
  buf_puts(b, ", (");
  emit_boxed_repr(c, repr_rendered(c, self_box_ty, self_box_ty == TY_STRING), st, b);
  buf_puts(b, ").cls_id)");
}

/* Does arm scope a take what dispatcher scope d takes, and answer as it does? */
static int cond_arm_same_shape(Compiler *c, const Scope *d, const Scope *a) {
  if (a->nparams != d->nparams || a->rest_idx != d->rest_idx || a->kwrest_idx != d->kwrest_idx ||
      a->ret != d->ret || a->is_cmethod != d->is_cmethod || a->yields || d->yields || a->blk_param || d->blk_param) return 0;
  for (int i = 0; i < a->nparams; i++) {
    LocalVar *la = scope_local((Scope *)a, a->pnames[i]), *ld = scope_local((Scope *)d, d->pnames[i]);
    if (!la || !ld || la->type != ld->type) return 0;
  }
  return 1;
}
/* The address of method mi a Method captures: for a dispatcher of defs a run-time condition chooses
   (cond_dispatch), the arm its cell selects where the capture runs, as CRuby's Method keeps the definition it
   was taken from (`(<cell> == 1 ? &arm1 : ... : &dispatcher)`), where every arm takes and answers as it does */
/* See codegen_internal.h. */
int cond_capture_arms(Compiler *c, int mi, int *arms, int *preds, int cap) {
  int els, na = cond_dispatch_arms(c, mi, arms, preds, cap, &els);
  for (int k = 0; k < na; k++)
    if (!scope_is_emitted(c, arms[k]) || !cond_arm_same_shape(c, &c->scopes[mi], &c->scopes[arms[k]])) return 0;
  return na;
}
static void emit_captured_fn(Compiler *c, int mi, Buf *b) {
  int arms[16], preds[16];
  int na = cond_capture_arms(c, mi, arms, preds, 16);
  if (!na) { buf_puts(b, "(sp_int)(uintptr_t)&"); buf_puts(b, mc_method(c, &c->scopes[mi])); return; }
  for (int k = 0; k < na; k++) {
    buf_puts(b, "((");
    emit_expr(c, preds[k], b);
    buf_printf(b, ") ? (sp_int)(uintptr_t)&%s : ", mc_method(c, &c->scopes[arms[k]]));
  }
  buf_printf(b, "(sp_int)(uintptr_t)&%s", mc_method(c, &c->scopes[mi]));
  for (int k = 0; k < na; k++) buf_puts(b, ")");
}
/* The unbound Method object of method umi, as `instance_method(:sym)` at id
   makes it: the same sp_BoundMethod with a NULL self, so name/arity/owner
   ride the Method arms; #bind supplies the self (#2676). */
static void emit_unbound_capture(Compiler *c, int id, int umi, Buf *b) {
  const char *pp = proc_params_arg(method_proc_params(c, umi));
  /* the same identity key a bound Method of the builtin carries
     (method_wrapper_ident): each capture makes its own wrapper, whose
     address cannot say that two UnboundMethods are one method */
  char uidb[METHOD_IDENT_CAP];
  const char *uident = method_wrapper_ident(c, id, umi, 1, uidb, sizeof uidb);
  int definition = emit_method_definition(c, umi, 0, (MethodOrigin){ .cls = -1 }, b);
  emit_wrapper_ident_open(b, uident);
  if (pp) buf_puts(b, "sp_bm_set_proc_params(");
  /* a synthesized __bam_N forwarder is an implementation detail: the name
     the UnboundMethod reports is the builtin's own, as Method#name does */
  const char *usym = method_sym_arg(c, id);
  const char *udisp = usym && strncmp(usym, "__bam_", 6) == 0 ? bam_builtin_sym(c, umi, usym) : usym;
  /* (a target no call reaches is not emitted, as for a bound Method's maker: the Method binds no address, and
     nothing can call it -- a class value's capture of a class no object of the program is an instance of) */
  int unemitted = !scope_is_emitted(c, umi);
  buf_puts(b, "sp_bm_set_unbound(sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new_d(NULL, SP_BM_SELF_NONE, ");
  if (unemitted) buf_puts(b, "(sp_int)0");
  else emit_captured_fn(c, umi, b);
  buf_puts(b, ", ");
  emit_str_literal(b, udisp);
  emit_scope_arity_arg(c, umi, b);
  buf_puts(b, ", ");
  emit_method_desc_args(c, id, umi, -1, udisp, (MethodDescArgs){ .unbound = 1 }, b);
  buf_puts(b, ")");
  { char _s[8 * 64 + 1]; int _fx = 0, _rs = 0, _rt = 0, _pf = 0, _prt = 0;
    int _ab = method_legacy_int_abi(c, umi, 0, _s, sizeof _s, &_fx, &_rs, &_rt);
    int _pa = method_poly_abi(c, umi, 0, &_pf, &_prt);
    /* an instance method binds at #bind, which stamps the bound thunk */
    int _tmin = 0, _tmax = 0;
    const char *_th = c->scopes[umi].is_cmethod && !unemitted ? emit_method_thunk(c, umi, 0, -1, &_tmin, &_tmax) : NULL;
    emit_bm_abi_args(b, "0", _ab, _s, _fx, _rs, _ab ? _rt : _prt, _pa, _pf, _th, _tmin, _tmax); }
  buf_puts(b, ")");
  if (pp) buf_printf(b, ", %s)", pp);
  emit_wrapper_ident_close(b, uident);
  if (definition) buf_puts(b, ")");
}
/* The thunk of a typed array's adapter (`<int or String array>.method(:op)`,
   op [] / []= / push; ki 0 for an Integer element, 1 for a String one, oi
   0 / 1 / 2 for the op), `_bmt_<kind>Array_<op>`: the call a poly slot
   makes with a count or a kind the adapter's stamped ABI does not take
   comes here with its arguments boxed. Each count Array's op takes answers
   as it does (an index or a Range, a start and a length; an index or a
   Range and a value, or a start, a length and a value; any number of
   values to push), and any other count is its ArgumentError. A value goes
   into the typed array through the store the adapter uses, so one the
   array cannot hold is the same refusal. */
static void emit_adapter_thunk(const char *bk, int ki, int oi) {
  static const char *const ops[3] = { "get", "set", "push" };
  const char *hs = typed_elem_store_sfx(array_kind_ty(bk));
  const char *unbox = ki == 0 ? "sp_poly_elem_i" : hs[0] ? "sp_poly_elem_e" : "sp_poly_elem_s";
  const char *boxarr = ki == 0 ? "sp_box_int_array" : "sp_box_str_array";
  if (ki == 2) unbox = "", boxarr = "sp_box_poly_array";
  if (!g_cgp.needs_proc_poly_argslot) {
    g_cgp.needs_proc_poly_argslot = 1;
    buf_puts(&g_pbuf.proc_protos, "extern SP_TLS sp_RbVal _sp_proc_poly_args[SP_PROC_ARG_SLOTS];\n");
  }
  buf_printf(&g_pbuf.proc_protos, "static sp_int _bmt_%sArray_%s(void *cap, sp_int argc, sp_int *args);\n", bk, ops[oi]);
  Buf *pb = &g_pbuf.procs;
  buf_printf(pb, "static sp_int _bmt_%sArray_%s(void *cap, sp_int argc, sp_int *args) {\n", bk, ops[oi]);
  buf_puts(pb, "  sp_BoundMethod *_m = (sp_BoundMethod *)cap; (void)args;\n"
               "  _sp_proc_kwpos = 0; _sp_proc_blk = NULL;\n");
  buf_printf(pb, "  sp_%sArray *_a = (sp_%sArray *)_m->self;\n", bk, bk);
  buf_puts(pb, "  sp_RbVal _r = sp_box_nil();\n");
  /* (push with no value still refuses a frozen Array, as CRuby's does: the
     store, which checks, is not reached then) */
  if (oi == 2)
    buf_printf(pb, "  if (_a && _a->frozen) sp_raise_frozen_array_at(_a, %s);\n",
               ki == 2 ? "SP_BUILTIN_POLY_ARRAY" : ki == 0 ? "SP_BUILTIN_INT_ARRAY" : "SP_BUILTIN_STR_ARRAY");
  if (oi == 0) {
    buf_printf(pb, "  if (argc == 1) _r = sp_poly_index_poly(%s(_a), sp_proc_arg(0));\n", boxarr);
    buf_printf(pb, "  else if (argc == 2) _r = sp_poly_slice(%s(_a), sp_poly_arg_int_chk(sp_proc_arg(0)),"
                   " sp_poly_arg_int_chk(sp_proc_arg(1)));\n", boxarr);
    buf_puts(pb, "  else sp_raise_arity(argc, 1, 2, NULL);\n");
  }
  else if (oi == 1) {
    Buf en = {0}; emit_elem_entry(&en, 0, array_kind_ty(bk), bk, ki == 0 ? "oset" : "set", "");
    buf_puts(pb, "  if (argc == 2) {\n"
                 "    sp_RbVal _k = sp_proc_arg(0); _r = sp_proc_arg(1);\n"
                 "    if (_k.tag == SP_TAG_OBJ && _k.v.p && sp_poly_is_range_kind(_k.cls_id))\n");
    buf_printf(pb, "      (void)sp_poly_splice_range(%s(_a), sp_range_ix_poly(_k), _r);\n", boxarr);
    buf_printf(pb, "    else %s(_a, sp_poly_arg_int_chk(_k), %s(_r));\n  }\n", en.p, unbox);
    buf_printf(pb, "  else if (argc == 3) {\n"
                   "    _r = sp_proc_arg(2);\n"
                   "    (void)sp_poly_splice(%s(_a), sp_poly_arg_int_chk(sp_proc_arg(0)),"
                   " sp_poly_arg_int_chk(sp_proc_arg(1)), _r);\n  }\n", boxarr);
    buf_puts(pb, "  else sp_raise_arity(argc, 2, 3, NULL);\n");
    free(en.p);
  }
  else if (ki == 2) {
    buf_puts(pb, "  for (sp_int _i = 0; _i < argc; _i++) sp_PolyArray_push(_a, sp_proc_arg(_i));\n");
    buf_puts(pb, "  _r = sp_box_nullable_obj(_a, SP_BUILTIN_POLY_ARRAY);\n");
  }
  else {
    Buf en = {0}; emit_elem_entry(&en, 0, array_kind_ty(bk), bk, ki == 0 ? "push_o" : "push", "");
    buf_printf(pb, "  for (sp_int _i = 0; _i < argc; _i++) %s(_a, %s(sp_proc_arg(_i)));\n", en.p, unbox);
    buf_printf(pb, "  _r = %s(_a);\n", boxarr);
    free(en.p);
  }
  buf_puts(pb, "  for (sp_int _i = 0; _i < argc && _i < SP_PROC_ARG_SLOTS; _i++) _sp_proc_poly_args[_i] = sp_box_nil();\n"
               "  _sp_proc_poly_ret = _r;\n"
               "  return 0;\n}\n");
}
/* The receiver is already held. A miss raises before allocating the
   Method, even if the caller never invokes it. */
static void emit_capture_miss(Compiler *c, int id, CplanCaptureGuard g, const char *sym, int tv, Buf *b) {
  /* a class value lacks the name where neither the Class surface nor a
     class method of the name, of any visibility, answers for it (the
     respond_to?(sym, true) a class value takes) */
  int cv = g.class_value;
  if (!g.n && !g.builtin && !cv && !g.ncells) return;
  buf_puts(b, "if (");
  /* (a class whose method of the name has cells: none where the run has made no version of it yet) */
  for (int i = 0; i < g.ncells; i++) {
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d && !(", tv, tv, g.cell_cls[i]);
    emit_cells_answer(c, &g.cells[i], b);
    buf_puts(b, ")) || ");
  }
  free(g.cell_cls);
  free(g.cells);
  if (!g.n && !g.builtin && !cv) buf_puts(b, "0");
  if (cv) {
    CplanPresList l;
    cplan_class_value_presence_mask(c, id, sym, 7, &l);
    buf_printf(b, "(_t%d.tag == SP_TAG_CLASS && !(sp_poly_responds_builtin(_t%d, ", tv, tv);
    emit_str_literal(b, sym);
    buf_puts(b, ")");
    class_value_responds(c, &l, tv, b);
    buf_puts(b, "))");
    cplan_presence_list_free(&l);
    if (g.n || g.builtin) buf_puts(b, " || ");
  }
  if (g.builtin) {
    buf_printf(b, "%s(_t%d, ", g.builtin == CP_BAM_NEVER ? "sp_poly_lacks_never_made" : "sp_poly_lacks_builtin_method", tv);
    emit_str_literal(b, sym);
    buf_puts(b, ")");
  }
  if (g.n) {
    if (g.builtin) buf_puts(b, " || ");
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && ({ int _miss = 0; switch (_t%d.cls_id) {", tv, tv);
    for (int i = 0; i < g.n; i++) buf_printf(b, " case %d:", g.missing[i]);
    buf_puts(b, " _miss = 1; } _miss; }))");
  }
  free(g.missing);
  buf_puts(b, ") sp_raise_cls(\"NameError\", sp_nomethod_class_msg(");
  emit_str_literal(b, sym);
  buf_printf(b, ", _t%d)); ", tv);
}

static void emit_capture_guard(Compiler *c, int id, int mi, const char *sym, int tv, Buf *b) {
  CplanCaptureGuard g = cplan_capture_guard(c, id, mi, sym);
  emit_capture_miss(c, id, g, sym, tv, b);
  if (!nt_int(c->nt, id, "public_capture", 0)) return;

  const char *kind = g.root_vis == SP_VIS_PROTECTED ? "protected" : "private";
  if (g.root_vis >= 0) {
    /* Select the visibility once, for both admission and the diagnostic. */
    int v = ++g_tmp;
    buf_printf(b, "if (_t%d.tag != SP_TAG_CLASS) { int _t%d = ", tv, v);
    for (int i = 0; i < g.noverrides; i++)
      { emit_bam_cls_test(c, tv, g.overrides[i].cls, b); buf_printf(b, " ? %d : ", g.overrides[i].vis); }
    free(g.overrides);
    for (int i = 0; BAM_RECV_CLS[i]; i++) {
      int vis = cplan_capture_builtin_vis(c, id, BAM_RECV_CLS[i], sym);
      if (vis < 0) continue;
      buf_puts(b, "("); emit_bam_recv_tst(c, i, tv, sym, b); buf_printf(b, ") ? %d : ", vis);
    }
    buf_printf(b, "sp_poly_responds_builtin(_t%d, ", tv);
    emit_str_literal(b, sym);
    buf_printf(b, ") ? %d : %d; if (_t%d != %d) { sp_exc_stage_recv(sp_box_class(sp_poly_class_val(_t%d))); sp_exc_stage_name(",
               SP_VIS_PUBLIC, g.root_vis, v, SP_VIS_PUBLIC, tv);
    emit_str_literal(b, sym);
    buf_puts(b, "); sp_raise_cls(\"NameError\", sp_sprintf(\"method '%s' for class '%s' is %s\", ");
    emit_str_literal(b, sym);
    buf_printf(b, ", sp_poly_class_name(_t%d), _t%d == %d ? \"protected\" : \"private\")); } } ", tv, v, SP_VIS_PROTECTED);
  }
  /* a public_method of a class value whose class method of the name is
     there but not public (private_class_method) is CRuby's NameError for
     its visibility */
  if (g.class_value || g.root_vis > SP_VIS_PUBLIC) {
    CplanPresList l;
    cplan_class_value_presence_mask(c, id, sym, 1, &l);
    buf_printf(b, "if (_t%d.tag == SP_TAG_CLASS && !(sp_poly_responds_builtin(_t%d, ", tv, tv);
    emit_str_literal(b, sym);
    buf_puts(b, ")");
    class_value_responds(c, &l, tv, b);
    cplan_presence_list_free(&l);
    /* The nearer singleton can be closed with a different visibility
       from the root. Ask the same presence plan for that visibility. */
    int other = g.root_vis == SP_VIS_PROTECTED ? SP_VIS_PRIVATE : SP_VIS_PROTECTED;
    cplan_class_value_presence_mask(c, id, sym, core_bit_of_vis(other), &l);
    buf_printf(b, ")) { if (_t%d.cls_id != SP_CLASS_BY_NAME) sp_exc_stage_recv(sp_box_class((sp_Class){sp_sclass_id(_t%d.cls_id)})); sp_exc_stage_name(", tv, tv);
    emit_str_literal(b, sym);
    buf_puts(b, "); sp_raise_cls(\"NameError\", sp_sprintf(\"method '%s' for class '#<Class:%s>' is %s\", ");
    emit_str_literal(b, sym);
    buf_printf(b, ", sp_class_val_display(_t%d), (0", tv);
    class_value_responds(c, &l, tv, b);
    cplan_presence_list_free(&l);
    buf_printf(b, ") ? \"%s\" : \"%s\")); } ", other == SP_VIS_PRIVATE ? "private" : "protected", kind);
  }
}
/* Table-driven classification for Method / UnboundMethod capture and bind_call arms. */
typedef enum {
  MOBJ_OP_NONE = 0,
  MOBJ_OP_INSTANCE_METHOD,
  MOBJ_OP_BIND_CALL,
  MOBJ_OP_METHOD,
} MethodObjOp;

static MethodObjOp lookup_method_obj_op(const char *s) {
  static const struct { const char *m; MethodObjOp op; } tbl[] = {
    { "instance_method", MOBJ_OP_INSTANCE_METHOD },
    { "bind_call",       MOBJ_OP_BIND_CALL },
    { "method",          MOBJ_OP_METHOD },
  };
  if (!s) return MOBJ_OP_NONE;
  for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++)
    if (sp_streq(tbl[i].m, s)) return tbl[i].op;
  return MOBJ_OP_NONE;
}

/* A non-class receiver misses the lookup itself. Its NoMethodError
   carries the literal name argument, even on an immediate bind_call. */
void emit_instance_lookup_nomethod(Compiler *c, int id, int tv, Buf *b) {
  const char *name = nt_str(c->nt, id, "name");
  if (!name) name = "instance_method";
  buf_printf(b, "sp_raise_nomethod(sp_nomethod_msg_args(\"%s\", _t%d, 1, (sp_RbVal[]){", name, tv);
  emit_boxed(c, nt_call_args(c->nt, id, &(int){0})[0], b);
  buf_puts(b, "})); ");
}

/* `k.instance_method(:m)` on a dynamic Class or a boxed receiver: a switch on
   the class id over every class of the program the value may be (poly_cls_value_reaches), each binding its own `m`
   as a constant's capture does; CRuby's NameError for a class of the program without it, NotImplementedError for
   a builtin class (and for public_instance_method, which no class value takes), and NoMethodError for a value
   that is no class. cplan_boxed_instance_name selects the captures that take this path. */
/* A lookup may reach the same builtin through several classes or
   versions. Report one refusal per site and defer only the affected
   arms, so an earlier user method remains callable. */
static void emit_unmodeled_builtin_capture(Compiler *c, int id, int *reported, Buf *b) {
  const char *msg = "instance_method of a builtin method on a class held in a variable is not supported";
  if (!defer_refusals_at(c, id)) unsupported_feature(c, id, msg);
  if (!*reported && !g_unsup.probe) unsupported_feature_in_place(c, id, msg);
  *reported = 1;
  buf_printf(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: %s\");", msg);
}
static int emit_boxed_class_instance_method(Compiler *c, int id, const char *name, int recv, int argc, Buf *b) {
  if (recv < 0) return 0;
  const char *sym = cplan_boxed_instance_name(c, id, name, repr_as_ty(c, recv), argc);
  if (!sym) return 0;
  int pub = sp_streq(name, "public_instance_method");
  int tv = ++g_tmp, tc = ++g_tmp, tr = ++g_tmp;
  char clv[24]; snprintf(clv, sizeof clv, "_cl%d", tc);
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_boxed(c, recv, b);
  /* (public_instance_method is no capture the program's classes make: its own gap, said where it runs) */
  if (pub) {
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_BoundMethod *_t%d = NULL; if (_t%d.tag == SP_TAG_CLASS) "
                  "sp_raise_cls(\"NotImplementedError\", \"spinel: public_instance_method on a class held in a variable is not modeled\");", tv, tr, tv);
  } else {
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_BoundMethod *_t%d = NULL; if (_t%d.tag == SP_TAG_CLASS) { sp_Class _cl%d = sp_unbox_class(_t%d); "
                  "if (sp_class_sclass_p(_cl%d)) sp_raise_cls(\"NotImplementedError\", \"spinel: the methods of a singleton class held in a variable are not modeled\"); switch (",
               tv, tr, tv, tc, tv, tc);
    emit_class_value_key(c, recv, clv, b);
    buf_puts(b, ") {");
    int reported = 0, may_miss = 0;
    CplanInstanceOwners owners = {0};
    for (int k = 0; k < c->nclasses; k++) {
      CplanInstanceArm arms[VER_MAX_ARMS];
      int n = cplan_boxed_instance_arms(c, id, k, sym, arms, &owners);
      if (!n) continue;
      CplanInstanceArm arm = arms[0];
      if (arm.kind == CP_IM_UNTOLD) {
        unsupported_feature(c, id, "a dynamic instance_method capture spanning an undef");
        continue;
      }
      /* (an entry that tells the versions apart at run time: no one method to bind) */
      if (arm.kind == CP_IM_ENTRY) {
        buf_printf(b, " case %d: sp_raise_cls(\"NotImplementedError\", \"spinel: %s of a method whose version the run picks, on a class held in a variable, is not modeled\"); break;", k, name);
        continue;
      }
      /* (a module's own method an include copied into each class that includes it: the body runs only as those
         copies, and none is emitted for the module itself to bind) */
      if (arm.kind == CP_IM_COPIED) {
        buf_printf(b, " case %d: sp_raise_cls(\"NotImplementedError\", \"spinel: %s of a module's method its includers copied, on a module held in a variable, is not modeled\"); break;", k, name);
        continue;
      }
      buf_printf(b, " case %d: ", k);
      for (int j = 0; j < n; j++) {
        const CplanInstanceArm *a = &arms[j];
        if (a->cell[0]) {
          buf_puts(b, j ? " else if (" : "if (");
          while (a->kind == CP_IM_GUARD) {
            emit_cell_match(c, a->cell, a->version, b);
            buf_puts(b, " && ");
            a = &arms[++j];
          }
          emit_instance_arm_match(c, a, b);
          buf_puts(b, ") { ");
        }
        else if (j) buf_puts(b, " else { ");
        if (a->kind == CP_IM_BUILTIN) emit_unmodeled_builtin_capture(c, id, &reported, b);
        else if (a->kind == CP_IM_METHOD) {
          buf_printf(b, "_t%d = ", tr);
          emit_unbound_capture(c, id, a->mi, b);
          buf_puts(b, ";");
          if (a->own) buf_printf(b, " _t%d->owner = _cl%d;", tr, tc);
          for (int f = 0; f < a->nforwards; f++) {
            if (f) buf_puts(b, " else");
            if (owners.items[f].cell[0]) {
              buf_puts(b, " if (");
              emit_cell_match(c, owners.items[f].cell, 1, b);
              buf_puts(b, ")");
            }
            buf_printf(b, " _t%d->owner = (sp_Class){%d, NULL};", tr, owners.items[f].owner);
            if (!owners.items[f].cell[0]) break;
          }
        }
        if (a->cell[0] || j) buf_puts(b, " }");
      }
      /* An undef stops even a builtin. Falling off the chain after
         remove_method can still expose a builtin ancestor. */
      int builtin = arm.builtin_fallback;
      if (builtin) {
        if (arm.cell[0]) buf_puts(b, " else ");
        emit_unmodeled_builtin_capture(c, id, &reported, b);
      }
      if (arm.cell[0] || (!builtin && arm.kind != CP_IM_METHOD)) may_miss = 1;
      buf_puts(b, " break;");
    }
    free(owners.items);
    /* a builtin class or module the receiver holds as a value (poly_recv_builtin_class_values), one the program does
       not reopen, whose rows and its ancestors' (refl_core_instance_methods) hold no method of the name: CRuby's
       NameError, the miss below. One that holds it keeps the default's NotImplementedError: its capture is a
       forwarder only a constant's call makes */
    int nbv = 0, bids[16];
    const int *bv = poly_recv_builtin_class_values(c, id, &nbv);
    if (nbv > 16) nbv = 0;
    if (nbv) memcpy(bids, bv, sizeof(int) * (size_t)nbv);
    for (int i = 0; i < nbv; i++) {
      const char *bcn = builtin_class_name_of_id(bids[i]);
      if (!bcn || comp_builtin_class_named(c, bcn) >= 0 || !core_class_ancestors(bcn)) continue;
      ReflNames r = {0};
      refl_core_instance_methods(c, bcn, (1 << SP_VIS_PUBLIC) | (1 << SP_VIS_PROTECTED) | (1 << SP_VIS_PRIVATE), 1, &r);
      int has = 0;
      for (int j = 0; j < r.n && !has; j++) has = sp_streq(r.v[j], sym);
      refl_free(&r);
      if (!has) { buf_printf(b, " case %d: break;", bids[i]); may_miss = 1; }
    }
    buf_printf(b, " default: sp_raise_cls(\"NotImplementedError\", sp_sprintf(\"spinel: %s of the builtin class %%s held in a variable is not modeled\", "
                  "sp_class_val_name(sp_box_class(_cl%d)))); }", name, tc);
    /* All returning arms set the captured method. Share one miss
       across classes, using the class value the lookup evaluated. */
    if (may_miss) {
      buf_printf(b, " if (!_t%d) ", tr);
      emit_instance_lookup_absent(c, id, sym, clv, b);
    }
    buf_puts(b, " }");
  }
  buf_puts(b, " else ");
  emit_instance_lookup_nomethod(c, id, tv, b);
  if (repr_of(c, id).kind == RK_BOXED) {
    char tt[24]; snprintf(tt, sizeof tt, "_t%d", tr);
    emit_boxed_text(c, TY_METHOD, tt, b);
  } else buf_printf(b, "_t%d", tr);
  buf_puts(b, "; })");
  return 1;
}

/* emit_method_bind_target with obj read from its boxed temp _t<to>: one builtin wrapper among several held ones takes
   an obj of any class, which it unboxes only once the test of its owner passed. */
static int emit_wrapper_bind_boxed(Compiler *c, const BopCtx *x, Buf *b, int obj, int mi, int capture, int src, int to) {
  int n0 = g_argov.n;
  view_bind(obj, "_t%d", to);
  int vo = view_push(c, obj, TY_POLY);
  int ok = emit_method_bind_target(c, x, b, mi, capture, src);
  view_pop(c, vo);
  view_unbind(n0);
  return ok;
}

/* `u.bind(obj)` on a boxed receiver (an UnboundMethod read out of a container): a value that is no UnboundMethod
   has no bind (CRuby's NoMethodError); else the method it holds, told by its function among those the program's
   captures take (cplan_held_methods), binds obj as a typed `bind` of that capture does (emit_method_bind_target:
   obj checked against its owner, the Method's call ABI stamped), one that takes a block by its proc form. A
   Method whose function is none of them raises NotImplementedError. 0, emitting nothing, for a receiver that is
   not boxed. */
static int emit_bind_held(Compiler *c, int id, int recv, const int *argv, int argc, Buf *b) {
  if (recv < 0 || argc != 1 || repr_of(c, recv).kind != RK_BOXED || nt_kind(c->nt, argv[0]) == NK_SplatNode ||
      an_user_defines_method(c, "bind")) return 0;
  int n;
  const CplanHeldMethod *targets = cplan_held_methods(c, &n);
  if (!n) return 0;
  int tu = ++g_tmp, tr = ++g_tmp;
  size_t start = b->len;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tu, " ", b);
  buf_printf(b, "if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p && ((sp_BoundMethod *)_t%d.v.p)->unbound)) sp_raise_nomethod(sp_nomethod_msg(\"bind\", _t%d)); sp_BoundMethod *_t%d = NULL; ", tu, tu, tu, tu, tu, tr);
  int source = ++g_tmp;
  buf_printf(b, "sp_BoundMethod *_t%d = (sp_BoundMethod *)_t%d.v.p; ", source, tu);
  BopCtx x = {0}; x.id = id; x.recv = recv;
  for (int i = 0; i < n; i++) {
    /* (a singleton method's bind has no typed form to share: the error below) */
    if (targets[i].singleton_ci) continue;
    buf_printf(b, "if (_t%d->fn == (sp_int)(uintptr_t)&%s) _t%d = ", source, mc_method(c, &c->scopes[targets[i].mi]), tr);
    int wrapper = c->scopes[targets[i].mi].class_id < 0, to = wrapper ? ++g_tmp : 0;
    if (wrapper) { buf_puts(b, "({ "); emit_root_boxed_node(c, argv[0], to, " ", b); }
    if (!(wrapper ? emit_wrapper_bind_boxed(c, &x, b, argv[0], targets[i].mi, targets[i].capture, source, to)
                  : emit_method_bind_target(c, &x, b, targets[i].mi, targets[i].capture, source))) {
      buf_erase(b, start, b->len - start);
      return 0;
    }
    if (wrapper) buf_puts(b, "; })");
    buf_puts(b, ";\nelse ");
  }
  buf_printf(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: bind of an UnboundMethod held in a variable, of a builtin method or one no arm is made for, is not modeled\"); ");
  if (repr_of(c, id).kind == RK_BOXED) {
    char tt[24]; snprintf(tt, sizeof tt, "_t%d", tr);
    emit_boxed_text(c, TY_METHOD, tt, b);
  } else buf_printf(b, "_t%d", tr);
  buf_puts(b, "; })");
  return 1;
}

/* The arm of a held bind_call whose UnboundMethod _t<tu> is builtin wrapper mi's: the wrapper bound to obj, boxed in
   _t<to>, then called with the rest, its boxed answer to _t<tr>. 0, emitting nothing, where the wrapper has no such bind. */
int emit_bind_call_wrapper(Compiler *c, int id, int recv, int mi, int capture, int tu, int to, int tr, const int *argv, int argc, Buf *b) {
  if (repr_of(c, id).kind != RK_BOXED || repr_of(c, recv).kind != RK_BOXED) return 0;
  size_t start = b->len;
  int tb = ++g_tmp, src = ++g_tmp;
  BopCtx x = {0}; x.id = id; x.recv = recv;
  buf_printf(b, "sp_BoundMethod *_t%d = (sp_BoundMethod *)_t%d.v.p; (void)_t%d; sp_BoundMethod *_t%d = ", src, tu, src, tb);
  int n0 = g_argov.n;
  if (!emit_wrapper_bind_boxed(c, &x, b, argv[0], mi, capture, src, to)) { buf_erase(b, start, b->len - start); return 0; }
  buf_printf(b, "; SP_GC_ROOT(_t%d); _t%d = ", tb, tr);
  view_bind(recv, "_t%d", tb);
  int vw = view_push(c, recv, TY_METHOD);
  Buf pre = {0}, call = {0};
  Buf *sv_pre = g_pre;
  g_pre = &pre;
  emit_call_callable_arms(c, id, &call, c->nt, "call", recv, argc - 1, argv + 1);
  g_pre = sv_pre;
  view_pop(c, vw);
  view_unbind(n0);
  buf_printf(b, "({ %s%s; });", pre.p ? pre.p : "", call.p ? call.p : "sp_box_nil()");
  free(pre.p); free(call.p);
  return 1;
}

static int emit_method_obj_target(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, int capture, const char *captured_name) {
  if (capture < 0 && emit_boxed_class_instance_method(c, id, name, recv, argc, b)) return 1;
  if (capture < 0 && sp_streq(name, "bind") && emit_bind_held(c, id, recv, argv, argc, b)) return 1;
  MethodObjOp mop = lookup_method_obj_op(name);
  /* Klass.instance_method(:sym) -> the unbound object (emit_unbound_capture) */
  if (mop == MOBJ_OP_INSTANCE_METHOD && method_sym_arg(c, id) != NULL) {
    int umi = capture;
    if (umi >= 0) {
      /* self in a class method a subclass runs too: the class the run hands
         the method (`_sp_cls`) binds its own `sym` where it has one of its
         own (capture_self_cls_arms), the defining class's otherwise */
      const char *ktext = NULL;
      int na = 0;
      CplanClassArm *arms = capture_self_cls_arms(c, id, umi, &ktext, &na);
      for (int i = 0; i < na; i++) {
        buf_printf(b, "(%s.cls_id == %d ? ", ktext, arms[i].cls);
        emit_unbound_capture(c, id, arms[i].mi, b);
        buf_puts(b, " : ");
      }
      free(arms);
      emit_unbound_capture(c, id, umi, b);
      for (int i = 0; i < na; i++) buf_puts(b, ")");
      return 1;
    }
  }
  /* Method#box: Spinel has no namespaces, so no method is ever boxed --
     nil, as CRuby answers for an unboxed method. Evaluate the receiver
     for effect (it may construct the Method). */
  /* Method's arms (box, inspect/to_s, name, eql?/equal?, dup/clone, unbind,
     super_method, bind, to_proc, original_name, source_location, owner,
     receiver, arity): builtin-op rows (builtin_ops.c) */
  /* A Method has no bind or bind_call (UnboundMethod's): CRuby's
     NoMethodError, after the receiver and the arguments have run, for nil
     where the Method is none (a super_method past the chain's end) */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_METHOD) {
    if (is_method_bind_name(name) && method_expr_kind(c, recv) == MK_BOUND) {
      if (g_plan_check) ucall_refused(id);
      int tr = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_BoundMethod", recv, tr, " ", b);
      for (int k = 0; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
      buf_printf(b, "sp_raise_cls(\"NoMethodError\", _t%d ? \"undefined method '%s' for an instance of Method\" : "
                 "\"undefined method '%s' for nil\"); %s; })", tr, name, name, default_value_from_compiler(c, repr_as_ty(c, id)));
      return 1;
    }
    if (emit_builtin_op(c, id, recv, TY_METHOD, name, b)) return 1;
  }
  /* An UNBOUND method is not callable: CRuby's NoMethodError (#2724). */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_METHOD &&
      is_call_alias(name) &&
      method_expr_kind(c, recv) == MK_UNBOUND) {
    if (g_plan_check) ucall_refused(id);
    buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
    buf_printf(b, "); sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"undefined method '%s' for an instance of UnboundMethod\")[1])); %s; })",
               name, default_value_from_compiler(c, repr_as_ty(c, id)));
    return 1;
  }
  /* UnboundMethod#bind_call(obj, args...) = bind(obj).call(args...): with a
     statically-known instance-method target, call it directly with obj as
     self (#3246), the arguments after obj bound as bind(obj).call binds
     them (emit_bind_call). */
  if (recv >= 0 && repr_of(c, recv).as_ty == TY_METHOD && mop == MOBJ_OP_BIND_CALL) {
    if (argc < 1) return 0;
    CallPlan plan = cplan_method_call(c, id);
    int t2 = plan.mi;
    /* (a wrapper's direct call counts obj among its arguments: another count goes to bind(obj).call below) */
    int need = t2 >= 0 && c->scopes[t2].class_id < 0 && !nt_argv_has_splat(nt, argv, argc) &&
               bam_builtin_sym(c, t2, NULL) ? bam_required_count(c, argv[0], t2) : -1;
    if ((need < 0 || argc - 1 == need) && emit_bind_call_target(c, id, recv, &plan, argv, argc, b)) return 1;
    /* ...and where no direct call fits (a boxed receiver's wrapper, whose
       obj rides a holder; an obj the record cannot prove an instance of the
       owner), bind(obj).call(args...) through the Method, which tests obj
       at run time */
    if (plan.dispatch == CP_SWITCH || t2 >= 0) {
      int tr = ++g_tmp;
      BopCtx x = {0}; x.id = id; x.recv = recv;
      size_t start = b->len;
      buf_printf(b, "({ sp_BoundMethod *_t%d = ", tr);
      if (emit_op_method_bind(c, &x, b)) {
        buf_printf(b, "; SP_GC_ROOT(_t%d); ", tr);
        emit_bound_call_in_block(c, id, b, nt, recv, tr, argc - 1, argv + 1);
        buf_puts(b, "; })");
        return 1;
      }
      buf_erase(b, start, b->len - start);
      if (plan.dispatch == CP_SWITCH) return 0;
    }
  }
  /* ...and on a boxed UnboundMethod, a test of the function it holds */
  if (mop == MOBJ_OP_BIND_CALL && !class_value_instance_method_sym(c, recv) && emit_bind_call_held(c, id, recv, argv, argc, b))
    return 1;
  /* ...and on a Class value known only at run time, a switch on its class */
  if (recv >= 0 && argc >= 1 && mop == MOBJ_OP_BIND_CALL && nt_kind(nt, argv[0]) != NK_SplatNode) {
    const char *cvsym = class_value_instance_method_sym(c, recv);
    /* a class with no arm to build is a gap, not the NameError */
    if (cvsym) refuse_from_plan(c, id, CRF_BIND_CALL, "refuse-bind-call");
    if (cvsym) {
      emit_bind_call_boxed(c, id, -1, nt_ref(nt, recv, "receiver"), cvsym, argv, argc, b);
      return 1;
    }
  }
  /* method(:sym) / <recv>.method(:sym) -> a bound Method object. */
  if (mop == MOBJ_OP_METHOD && method_sym_arg(c, id) != NULL &&
      (cplan_builtin_call(c, id) || !method_user_override_recv(c, id))) {
    const char *sym = captured_name ? captured_name : method_sym_arg(c, id);
    int mi = capture;
    if ((mi < 0 || method_obj_of_native_func(c, recv, sym)) &&
        emit_method_obj_on_constant(c, id, recv, sym, b)) return 1;
    /* A poly receiver has no statically-known class, so method_obj_target_mi
       resolves nothing (mi < 0), there is no callable address to bind, and
       the boxed sp_RbVal is not a C pointer: the `(void *)(<expr>)` self slot
       below did not even compile (`cannot convert to a pointer type`). This
       became reachable when a poly `.call` result is typed poly (#4395):
       `o = arr[0].call; o.method(:foo)` used to key off the user `call`'s
       return type and stayed concrete. Raise CRuby's NoMethodError instead of
       failing the build. A poly `<recv>.method` never bound a real target
       (the emitted fn was 0), so this only moves the failure from the C
       compiler to a clean runtime error. */
    int boxed_wrapper = bam_poly_wrapper(c, mi);
    /* A wrapper whose self is one class's instance, the receiver boxed by a write the bind did not see
       (`o = [o].map { |v| v }[0]`): an instance of that class binds through the wrapper, unboxed; any other
       value is the NameError below. */
    int wk = -1;
    TyKind wpt = TY_UNKNOWN;
    /* (the NameError names the method asked for, not the wrapper standing for it) */
    const char *usym = mi >= 0 && c->scopes[mi].def_node >= 0 ? nt_str(nt, c->scopes[mi].def_node, "bam_sym") : NULL;
    if (!usym) usym = sym;
    if (recv >= 0 && !captured_name && !boxed_wrapper && mi >= 0 && bam_recv_wrapper(c, mi) &&
        c->scopes[mi].nparams > 0 && repr_of(c, recv).kind == RK_BOXED) {
      LocalVar *pl = scope_local(&c->scopes[mi], c->scopes[mi].pnames[0]);
      wpt = pl ? repr_of_slot(c, pl).as_ty : TY_UNKNOWN;
      wk = ty_is_object(wpt) ? ty_object_class(wpt) : -1;
      if (wk >= 0 && (c->classes[wk].is_value_type || repr_of_slot(c, pl).kind == RK_BOXED)) wk = -1;
      if (pl && repr_of_slot(c, pl).kind == RK_BOXED) wpt = TY_UNKNOWN;
    }
    /* (a builtin's wrapper, its self a reference-backed builtin's value (an Enumerator the program's to_enum
       answers, held beside the block's value): that value binds through it, unboxed, as an instance's does) */
    const char *bid = wk < 0 && !ty_is_object(wpt) && wpt != TY_UNKNOWN && ty_null_is_nil(wpt) ? ty_nullable_builtin_id(wpt) : NULL;
    if (bid && !strncmp(bid, "SP_BUILTIN_", 11)) {
      int t = ++g_tmp, n0 = g_argov.n;
      char tn[24];
      snprintf(tn, sizeof tn, "_t%d", t);
      Buf ub = {0};
      emit_unbox_text(c, wpt, tn, &ub);
      buf_printf(b, "({ sp_RbVal _t%d = ", t);
      emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %s) ? ", t, t, t, bid);
      view_bind(recv, "%s", ub.p ? ub.p : tn);
      int vw = view_push(c, recv, wpt);
      int ok = emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, capture, captured_name);
      view_pop(c, vw);
      view_unbind(n0);
      free(ub.p);
      if (!ok) buf_puts(b, "(sp_BoundMethod *)0");
      buf_printf(b, " : ({ sp_raise_cls(\"NameError\", sp_nomethod_class_msg("); 
      emit_str_literal(b, usym);
      buf_printf(b, ", _t%d)); (sp_BoundMethod *)0; }); })", t);
      return 1;
    }
    /* (and a class's method_missing wrapper, which a capture on a boxed value takes behind its instance_of? test,
       desugar_missing_method_obj: an instance of the class binds through it, unboxed) */
    if (wk < 0 && recv >= 0 && !captured_name && mi >= 0 && cplan_capture_missing(c, id) >= 0 &&
        c->scopes[mi].name && !strncmp(c->scopes[mi].name, "__mm ", 5) &&
        repr_of(c, recv).kind == RK_BOXED && !c->scopes[mi].is_cmethod) {
      int mk = c->scopes[mi].class_id;
      if (mk >= 0 && mk < c->nclasses && !c->classes[mk].is_value_type) { wk = mk; wpt = ty_object(mk); }
    }
    /* (and a typed Array or Hash of the builtins', the receiver boxed where its Method's stores widened it to
       be: `->(s) { s.method(:<<).call("!") }.call(out)`. One holding that kind binds through the wrapper; one
       of another kind or class is the NameError below, as for an object) */
    char wbid[64] = "";
    Buf wct = {0};
    if (wk < 0 && wpt != TY_UNKNOWN && wpt != TY_POLY && (ty_is_array(wpt) || ty_is_hash(wpt)) &&
        embedded_box_id(wpt, wbid, sizeof wbid))
      emit_ctype(c, wpt, &wct);
    if (wk >= 0 || wct.p) {
      int t = ++g_tmp, n0 = g_argov.n;
      buf_printf(b, "({ sp_RbVal _t%d = ", t);
      emit_expr(c, recv, b);
      if (wk >= 0) {
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) ? ", t, t, t, wk);
        view_bind(recv, "((sp_%s *)_t%d.v.p)", c->classes[wk].c_name, t);
      }
      else {
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %s) ? ", t, t, t, wbid);
        view_bind(recv, "((%s)_t%d.v.p)", wct.p, t);
        free(wct.p);
      }
      int vw = view_push(c, recv, wpt);
      int ok = emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, capture, captured_name);
      view_pop(c, vw);
      view_unbind(n0);
      if (!ok) buf_puts(b, "(sp_BoundMethod *)0");
      buf_printf(b, " : ({ sp_raise_cls(\"NameError\", sp_nomethod_class_msg(");
      emit_str_literal(b, usym);
      buf_printf(b, ", _t%d)); (sp_BoundMethod *)0; }); })", t);
      return 1;
    }
    if (recv >= 0 && !captured_name && !boxed_wrapper && repr_of(c, recv).kind == RK_BOXED) {
      buf_puts(b, "({ sp_RbVal _rpm = ");
      emit_expr(c, recv, b);
      buf_puts(b, "; SP_GC_ROOT_RBVAL(_rpm); sp_raise_cls(\"NameError\", sp_nomethod_class_msg(");
      emit_str_literal(b, usym);
      buf_puts(b, ", _rpm)); (sp_BoundMethod *)0; })");
      return 1;
    }
    /* an ivar holding one class binds that class's method (method_obj_lookup)
       while the slot holds that class: a slot no write has reached is nil,
       whose lookup is CRuby's NameError */
    int ivk = mi >= 0 && recv >= 0 && nt_kind(nt, recv) == NK_InstanceVariableReadNode &&
              repr_as_ty(c, recv) == TY_CLASS && repr_of(c, recv).kind != RK_BOXED ? class_ivar_static_ci(c, recv) : -1;
    if (ivk >= 0) {
      int tk = ++g_tmp;
      buf_printf(b, "({ sp_Class _t%d = ", tk);
      emit_expr(c, recv, b);
      char tkn[24], key[64]; snprintf(tkn, sizeof tkn, "_t%d", tk);
      buf_printf(b, "; if (_t%d.name || %s != %d) sp_raise_cls(\"NameError\", sp_nomethod_class_msg(", tk, class_value_key(c, -1, tkn, key, sizeof key), ivk);
      emit_str_literal(b, sym);
      buf_printf(b, ", sp_box_class(_t%d))); ", tk);
    }
    /* bare method(:sym) on an instance method binds the current self */
    /* a method_missing Method (cplan_capture_missing) binds its receiver
       after its respond_to_missing? test */
    int mmq = cplan_missing_guard(c, mi);
    int self_bound = (recv < 0 && mi >= 0 && c->scopes[mi].class_id >= 0 &&
                      !c->scopes[mi].is_cmethod);
    /* Whether this Method's target can ride the legacy sp_int poly-call ABI.
       A typed-array adapter (mi < 0, bop below) is legacy in non-promote
       mode; an unresolved builtin (no callable address) must not claim it.
       `recv_bound` tells the classifier whether a __bam_ wrapper's self slot
       carries its first parameter: a receiver-bound builtin/accessor wrapper
       is wrapped with self, a receiverless Kernel wrapper with NULL self. */
    /* The target's C ABI takes the bound receiver in the leading slot: true
       for every non-class receiver (a value receiver of 0 has self == NULL but
       is still bound) and for a bare method(:sym) bound to the enclosing
       instance; false for a top-level method, a class method, or a
       receiverless Kernel wrapper. Persisted on the Method (#4395) because the
       raw `self != NULL` test cannot recover it later. */
    int recv_bound = recv >= 0 ? (repr_as_ty(c, recv) != TY_CLASS || boxed_wrapper) : (self_bound ? 1 : 0);
    /* (a top-level def a builtin value captures, `1.method(:fmt)`, method_obj_lookup: its function takes no self) */
    if (recv_bound && recv >= 0 && mi >= 0 && c->scopes[mi].class_id < 0 && !c->scopes[mi].is_cmethod && !boxed_wrapper &&
        !(c->scopes[mi].name && strncmp(c->scopes[mi].name, "__", 2) == 0) &&
        repr_of(c, recv).kind != RK_BOXED)
      recv_bound = 0;
    int mi_legacy = 0;
    char mi_sig[8 * 64 + 1]; mi_sig[0] = 0;
    int mi_fixed = 0, mi_rest = 0, mi_ret = 0, mi_poly = 0, mi_pfixed = 0, mi_pret = 0;
    /* A Method only asked what it is (`o.method(name).arity`) leaves its
       target unreached (cr_method_value_queried), so the target is not
       emitted: bind no address and stamp no call ABI. Nothing calls it. */
    int mi_unemitted = mi >= 0 && !scope_written(c, &c->scopes[mi]);
    if (mi >= 0 && !mi_unemitted) {
      mi_legacy = method_legacy_int_abi(c, mi, recv_bound,
                                        mi_sig, sizeof mi_sig, &mi_fixed, &mi_rest, &mi_ret);
      mi_poly = method_poly_abi(c, mi, recv_bound, &mi_pfixed, &mi_pret);
    }
    int bop_argc = -1;  /* typed-array adapter fixed-slot count, set below */
    int bop_rest = 0;   /* typed-array adapters have no rest slot */
    /* Keep in step with SP_BM_RET_* in lib/sp_proc.h: how the adapter's sp_int
       C return boxes back into a Ruby value. IntArray get/set return the int
       element; the other adapters launder the array or a String through the
       register and must not be boxed as Integers (#4395). */
    int bop_ret = 0;    /* SP_BM_RET_INT */
    int bop_is_adapter = 0;  /* target is a synthesized typed-array adapter */
    char bop_sig[8 * 64 + 1]; bop_sig[0] = 0;  /* typed-array adapter ABI signature */
    int bop_thunk = 0;  /* the adapter's thunk (emit_adapter_thunk) is bound */
    /* A Method bound to a class/module (Klass.method(:cmeth)) has no instance
       self -- the class value is not a heap pointer, so pass NULL. */
    const char *self_kind = "SP_BM_SELF_NONE";
    int self_is_str = 0, self_rooted = 0;
    /* (but a wrapper reads its receiver, a class too, from the self slot) */
    int self_receiver = (recv >= 0 && (repr_as_ty(c, recv) != TY_CLASS || boxed_wrapper));
    int self_tmp = 0;
    int tbr = 0, desc = 0;
    /* a builtin receiver bound by its pointer (a String handle, an Array, a
       Hash) has no class id in its first field: the Method keeps the box's,
       which #receiver read back out of a container boxes it by */
    TyKind self_box_ty = TY_UNKNOWN;
    if (self_receiver && boxed_wrapper) {
      /* the receiver rides the self slot inside a one-element PolyArray,
         which the synthesized wrapper reads back as __bam_r[0] */
      tbr = ++g_tmp;
      self_tmp = ++g_tmp;
      self_kind = "SP_BM_SELF_OBJ";
      self_rooted = 1;
      buf_puts(b, "({ "); tbr = hold_operand(c, recv, TY_POLY, 1, tbr, 1, " ", b);
      const char *bsym = bam_builtin_sym(c, mi, sym);
      emit_capture_source(c, id, bsym, tbr, b);
      emit_guarded_public_capture(c, id, bsym, -1, tbr, b);
      emit_boxed_public_capture_closed(c, id, bsym, tbr, b);
      /* (the test of the name a boxed receiver takes: the wrapper took the receiver boxed when it was made, so a
         receiver a later pass narrowed to its class, an instance of an anonymous class a local holds, is tested
         too, as the wrapper's plan says it may lack the name; left untested, `o.method(:foo)` of a foo nothing
         defines answered a Method) */
      if (bsym && (repr_of(c, recv).kind == RK_BOXED || repr_as_ty(c, recv) == TY_EXCEPTION || ty_is_object(repr_as_ty(c, recv))))
        emit_capture_guard(c, id, mi, bsym, tbr, b);
      emit_int_nil_capture_guard(c, id, mi, bsym, tbr, b);
      desc = hold_method_desc(c, id, mi, bsym, tbr, b);
      buf_printf(b, "void *_t%d = (void *)sp_PolyArray_new(); SP_GC_ROOT(_t%d);"
                    " sp_PolyArray_push((sp_PolyArray *)_t%d, _t%d); ", self_tmp, self_tmp, self_tmp, tbr);
    }
    else if (self_receiver &&
             (captured_name ||
              (method_call_param_shift(c, id, mi) &&
               repr_of_slot(c, scope_local(&c->scopes[mi], c->scopes[mi].pnames[0])).handle))) {
      /* Capture the representation the wrapper receives, including the
         root kind the Method's collector follows after construction. */
      self_tmp = ++g_tmp;
      self_kind = "SP_BM_SELF_OBJ";
      self_rooted = 1;
      self_box_ty = TY_STRING;
      buf_printf(b, "({ void *_t%d = (void *)(", self_tmp);
      emit_strbuf_handle_of(c, recv, b);
      buf_printf(b, "); SP_GC_ROOT(_t%d); ", self_tmp);
      if (captured_name && nil_fact_node(c, recv))
        buf_printf(b, "if (!_t%d) sp_raise_cls(\"NameError\", \"undefined method '%s' for class 'NilClass'\"); ",
                   self_tmp, sym);
    }
    else if (self_receiver) {
      Repr rr2 = repr_of(c, recv);
      TyKind rt2 = rr2.as_ty;
      /* A Method binds to whatever the receiver is, and a number is not a
         reference the collector can follow. */
      if (ty_is_string(rt2)) { self_kind = "SP_BM_SELF_STR"; self_is_str = 1; self_rooted = 1; }
      else if (needs_root(rt2) && rr2.kind != RK_BOXED && rr2.kind != RK_VOBJ) {
        self_kind = "SP_BM_SELF_OBJ"; self_rooted = 1;
        if (ty_is_array(rt2) || ty_is_hash(rt2)) self_box_ty = rt2;
        /* (and so does a builtin subclass's instance, whose struct starts with the builtin's value, not a class
           id: #receiver read it back as an Object) */
        else if (ty_is_object(rt2) && ty_object_class(rt2) >= 0 && ty_object_class(rt2) < c->nclasses &&
                 c->classes[ty_object_class(rt2)].ary_root > 0)
          self_box_ty = rt2;
      }
      /* (a true or a false is its value, which a #receiver read back out of a
         container answers by this kind) */
      else if (rt2 == TY_BOOL && rr2.kind != RK_BOXED) self_kind = "SP_BM_SELF_BOOL";
      /* (a Symbol is its id, which boxes back as a Symbol, not an Integer) */
      else if (rt2 == TY_SYMBOL && rr2.kind != RK_BOXED) self_kind = "SP_BM_SELF_SYM";
      /* (an Integer is its value, which #receiver read back out of a
         container boxes back as that Integer) */
      else if (rt2 == TY_INT && rr2.kind != RK_BOXED) self_kind = "SP_BM_SELF_INT";
      /* The constructor allocates and may collect: a fresh receiver
         (`M.new.method(:v)`) is otherwise unreachable and would be swept, so
         hold it in a rooted C temporary across the call -- the same shape as
         the `.to_proc` capture below. */
      if (self_rooted) {
        self_tmp = ++g_tmp;
        buf_printf(b, "({ void *_t%d = (void *)(", self_tmp);
        emit_expr(c, recv, b);
        buf_printf(b, "); SP_GC_ROOT%s(_t%d); ", self_is_str ? "_STR" : "", self_tmp);
        /* a receiver that may be nil (a NULL pointer here) has no method of
           the name: CRuby's NameError at the lookup, where a Method bound
           to NULL would call the method on it (#10719, e4) */
        if (nil_fact_node(c, recv))
          buf_printf(b, "if (!_t%d) sp_raise_cls(\"NameError\", \"undefined method '%s' for class 'NilClass'\"); ", self_tmp, sym);
      }
    }
    if (self_rooted && !captured_name && !boxed_wrapper && nt_int(nt, id, "public_capture", 0)) {
      TyKind receiver_type = repr_as_ty(c, recv);
      const char *bsym = bam_builtin_sym(c, mi, NULL);
      if (bsym && (ty_is_string(receiver_type)))
        emit_guarded_public_capture(c, id, bsym, comp_core_class(c, CORE_STRING), -1, b);
    }
    /* `<typed_array>.method(:op)` with no method scope: a per-(type, op)
       adapter (below), which takes the descriptor constructor for its
       owner, Array's */
    Repr br = repr_of(c, recv);
    const char *bk = ty_is_array(br.as_ty) ? array_kind(br.as_ty) : NULL;
    const char *bop = mi < 0 && bk && (br.elem == TY_INT || br.elem == TY_STRING) ? typed_array_adapter_op(sym) : NULL;
    /* (under --int-overflow=promote an Integer Array the analysis typed may
       be boxed by the end: the wrapper maker left its push to the adapter,
       which takes the boxed Array as it is) */
    if (!bop && mi < 0 && g_promote_mode && br.as_ty == TY_POLY_ARRAY && sp_streq(sym, "push")) { bop = "push"; bk = "Poly"; }
    /* (an adapter stands for Array's op, which CRuby writes in C) */
    int in_c = 1;
    if (bop) builtin_method_params("Array", sym, &in_c);
    const char *pp = proc_params_arg(mi >= 0 ? method_proc_params(c, mi) : bop && in_c ? PROC_PARAMS_ARITY : PROC_PARAMS_LIST);
    if (mmq >= 0 && (self_rooted || recv < 0)) emit_missing_guard(c, id, mi, mmq, self_rooted ? self_tmp : -1, sym, b);
    char identbuf[METHOD_IDENT_CAP];
    const char *ident = method_wrapper_ident(c, id, mi, 0, identbuf, sizeof identbuf);
    /* (a typed array's adapter stands for Array's method of that name, which
       CRuby writes in C: it takes the same key, or it would compare and hash
       by its own function against the same Method read back out of a container) */
    if (!ident && bop) { snprintf(identbuf, sizeof identbuf, "Array#%s", builtin_method_canonical("Array", sym)); ident = identbuf; }
    /* (a receiver whose element or key kinds no write fixed, `x = []` or `h = {}`,
       binds the builtin by its name alone, with no wrapper: its class is the
       static one, so its method takes the same key, and `x.method(:size)` and
       `x.method(:length)` are one method. A class whose subclass instance the
       slot may hold, or whose reopening may answer the name, is left out.) */
    if (!ident && mi < 0 && !bop && self_receiver && !boxed_wrapper && !program_has_arysub(c)) {
      TyKind st = repr_as_ty(c, recv);
      const char *scls = st == TY_STRING ? "String" : st == TY_SYMBOL ? "Symbol"
                       : ty_is_array(st) ? "Array" : ty_is_hash(st) ? "Hash" : NULL;
      const char *sown = scls && !elab_reopen_answers(c, scls, sym) ? builtin_method_owner(scls, sym) : NULL;
      if (sown) { snprintf(identbuf, sizeof identbuf, "%s#%s", sown, builtin_method_canonical(sown, sym)); ident = identbuf; }
    }
    /* (the holder a boxed receiver rides in is new on every call: the Method
       says so, and == / hash read the receiver inside it) */
    int held = self_receiver && boxed_wrapper;
    /* a held or builtin Method also carries the number every spelling of its
       name shares, and a typed one its owner's alias group, which a held
       Method finds its own written name in (sp_bm_set_group) */
    int grp = held || ident != NULL;
    /* (a bare `method(:m)` in an instance method of a builtin subclass, `class SafeBuffer < String`: self's struct
       starts with the builtin's value, not a class id, so the Method keeps the box's class too, which #receiver and
       a super_method's bind read back) */
    int self_sub = 0;
    if (recv < 0 && self_bound && self_box_ty == TY_UNKNOWN) {
      Scope *hs = comp_scope_of(c, id);
      int sk = hs && !hs->is_cmethod ? hs->class_id : -1;
      if (sk >= 0 && sk < c->nclasses && c->classes[sk].ary_root > 0) { self_box_ty = ty_object(sk); self_sub = 1; }
    }
    int set_cls = (self_rooted || self_sub) && !held && self_box_ty != TY_UNKNOWN;
    /* (Class#new's Method keeps the class it was taken from, its receiver: the capture's own constant is gone,
       bam_class_new) */
    int ctor_cls = bam_ctor_class(c, mi);
    /* The receiver belongs to the Method, even if its own body ignores it:
       a later super_method may need it after the lookup has escaped. */
    const char *self_cls = NULL;
    int singleton = ctor_cls < 0 && mi >= 0 && c->scopes[mi].is_cmethod;
    if (singleton && recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv)) && !method_keeps_class(c, recv))
      ctor_cls = const_node_class_index(c, recv);
    if (singleton && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)) {
      Scope *host = comp_scope_of(c, id);
      if (host && host->is_cmethod && cmethod_takes_self_cls(c, host)) self_cls = cmethod_self_cls(c, host);
      else ctor_cls = host && host->class_id >= 0 ? host->class_id : c->scopes[mi].class_id;
    }
    if (ctor_cls >= 0 || self_cls) buf_puts(b, "sp_bm_set_self_class(");
    /* (a held receiver rides in its holder, the self slot: a class value's is not put over it) */
    int keep_recv = held ? -1 : recv;
    emit_bm_self_keep_open(c, keep_recv, set_cls, b);
    int from = mi >= 0 ? method_obj_from_class(c, id) : -1;
    MethodOrigin origin = { .cls = ctor_cls >= 0 ? ctor_cls : from, .self_cls = self_cls,
                            .self = self_bound && !self_is_main_raw(c, id) };
    if (self_rooted && !held && recv >= 0 && ty_is_object(repr_as_ty(c, recv))) origin.object = self_tmp;
    int target = held && !ident && emit_held_target(c, id, mi, tbr, b);
    int definition = emit_method_definition(c, mi, 0, origin, b);
    if (grp) buf_puts(b, "sp_bm_set_group(");
    if (held) buf_puts(b, "sp_bm_set_held(");
    if (ident) buf_puts(b, "sp_bm_set_ident(");
    if (pp) buf_puts(b, "sp_bm_set_proc_params(");
    const BuiltinPrivMethod *priv = !bop ? capture_private_builtin(c, id, recv, mi, sym) : NULL;
    buf_puts(b, mi >= 0 || bop || priv ? "sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new_d(" : "sp_bm_set_thunk(sp_bm_set_abi(sp_bound_method_new(");
    if (self_rooted) buf_printf(b, "_t%d", self_tmp);
    else if (recv >= 0 && repr_as_ty(c, recv) == TY_CLASS) buf_puts(b, "NULL");
    /* (a Range, a Complex or a Rational is a value, not a pointer the self slot takes, nor a Float: one bound here
       has no wrapper (a private builtin's, or a name Float lacks), so the bind raises; its receiver runs for its effects -- as a statement ahead of the constructor, whose
       other argument holds the raise, as C does not order a call's arguments) */
    /* (nor is a receiver with no value, one that raises first (`a.method(:m)` with `a` undefined): it runs as a
       statement too, and the self slot is never read) */
    else if (recv >= 0 && (bm_value_struct_ty(repr_as_ty(c, recv)) || repr_as_ty(c, recv) == TY_FLOAT ||
                           ty_is_nil_void_or_unknown(repr_as_ty(c, recv))) &&
             repr_of(c, recv).kind != RK_BOXED) {
      Buf rv; memset(&rv, 0, sizeof rv);
      emit_expr(c, recv, &rv);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "(void)(%s);\n", rv.p ? rv.p : "0");
      free(rv.p);
      buf_puts(b, "(void *)NULL");
    }
    /* (a scalar's value through uintptr_t: a computed true's int, `Object.const_defined?(:X)`, is no constant C
       takes as a pointer without a warning) */
    else if (recv >= 0) {
      TyKind st = repr_as_ty(c, recv);
      int scalar = repr_of(c, recv).kind == RK_SCALAR && (st == TY_BOOL || st == TY_INT || st == TY_SYMBOL);
      buf_puts(b, scalar ? "(void *)(uintptr_t)(" : "(void *)("); emit_expr(c, recv, b); buf_puts(b, ")");
    }
    /* (on main, Object's method binds main: ML_OBJECT, method_obj_lookup) */
    /* (and a top level def's, taken where self is main: its #receiver is main) */
    else if ((self_bound || (mi >= 0 && c->scopes[mi].class_id < 0 && !c->scopes[mi].is_cmethod)) &&
             self_is_main_raw(c, id)) { buf_puts(b, "sp_main_self().v.p"); self_kind = "SP_BM_SELF_MAIN"; }
    else if (self_bound) { buf_printf(b, "(void *)%s", g_cg.self.self); self_kind = "SP_BM_SELF_OBJ"; }
    else buf_puts(b, "NULL");
    buf_printf(b, ", %s, ", self_kind);
    if (mi_unemitted) buf_puts(b, "(sp_int)0");
    else if (mi >= 0) emit_captured_fn(c, mi, b);
    else {
      /* `<typed_array>.method(:op)`: lower through a per-(type, op) adapter
         matching the Method dispatch ABI (optcarrot's
         `add_mappings(.., @ram, @ram.method(:[]=))` shape). */
      TyKind brt = br.as_ty;
      if (bop) {
        /* Under promote the adapter is emitted poly-signatured (sp_RbVal
           self/arg/return), so it claims the POLY stamp there -- its C
           signature IS the poly ABI -- and must not claim the legacy sp_int
           one; every poly arm (the call gates, the spread path's generic
           trampoline) then rides or declines it by the same stamp as any
           other target. */
        mi_legacy = g_promote_mode ? 0 : 1;
        bop_is_adapter = 1;
        bop_argc = (bop[0] == 's') ? 2 : 1;  /* set=2, get/push=1 */
        if (g_promote_mode) {
          mi_poly = 1;
          mi_pfixed = bop_argc;
        }
        /* memoized per (kind, op): emit the adapter once */
        static char bam_done[3][3];
        int ki = sp_streq(bk, "Poly") ? 2 : br.elem == TY_INT ? 0 : 1;
        int oi = bop[0] == 'g' ? 0 : bop[0] == 's' ? 1 : 2;
        /* The non-promote adapter's Ruby return comes from the shared helper
           (which also drives the analyzer's inferred type): an IntArray
           adapter answers the array for push and the int element otherwise;
           a StrArray adapter answers the array for push and the laundered
           String element for get/set. */
        TyKind art = method_obj_adapter_ret(brt, sym);
        bop_ret = art == TY_INT_ARRAY ? 2 /* SP_BM_RET_INT_ARRAY */
                : art == TY_STR_ARRAY ? 3 /* SP_BM_RET_STR_ARRAY */
                : art == TY_STRING    ? 11 /* SP_BM_RET_STRBUF */
                : 0 /* SP_BM_RET_INT */;
        /* The promote adapter returns sp_RbVal: the call reads it through
           the sp_RbVal cast, which the POLY kind names. Stamped with the
           kind above, the call took the sp_int cast and read the box's tag
           word as the array. */
        if (g_promote_mode) bop_ret = 5;   /* SP_BM_RET_POLY */
        /* A StrArray adapter launders its String element through the sp_int
           slot: the value is arg 1 of []= and arg 0 of push. The int array
           and the StrArray index are scalars. The stamped signature mirrors
           the call site's argument types, not the adapter's C parameter
           types (the element is laundered through an sp_int). */
        for (int _q = 0; _q < bop_argc; _q++) abi_sig_token(TY_INT, bop_sig + 8 * _q);
        if (ki == 1 && oi == 1) abi_sig_token(TY_STRING, bop_sig + 8);
        else if (ki == 1 && oi == 2) abi_sig_token(TY_STRING, bop_sig);
        else if (ki == 2) abi_sig_token(TY_POLY, bop_sig);
        bop_sig[8 * bop_argc] = 0;
        if (!bam_done[ki][oi]) {
          bam_done[ki][oi] = 1;
          const char *uncast = (ki == 0) ? "" : "(const char *)(uintptr_t)";
          if (ki == 2) {
            /* a boxed Array's push (promote only): the value goes in as it is */
            buf_printf(&g_pbuf.proc_protos, "static sp_RbVal _bam_PolyArray_push(void *a, sp_RbVal v);\n");
            buf_puts(&g_pbuf.procs, "static sp_RbVal _bam_PolyArray_push(void *a, sp_RbVal v) {\n"
                                    "  sp_PolyArray_push((sp_PolyArray *)a, v);\n"
                                    "  return sp_box_nullable_obj(a, SP_BUILTIN_POLY_ARRAY);\n}\n");
          }
          else if (g_promote_mode) {
            /* promote: bound methods are invoked through the poly ABI, so the
               adapter takes/returns sp_RbVal (boxing the int/string element). */
            /* an Integer element read that misses is nil: the oget's oint, boxed */
            const char *boxret = (ki == 0) ? "sp_box_oint" : "SP_SEBOX";
            const char *getfn  = (ki == 0) ? "sp_IntArray_oget" : "sp_StrArray_get_e";
            /* the element the typed array is asked to hold: its own kind
               or the refusal, never a coercion (#4481) */
            /* (an Array that holds the handle stores its row's `_e` entries, the value as its handle) */
            const char *hs     = typed_elem_store_sfx(array_kind_ty(bk));
            const char *unbox  = (ki == 0) ? "sp_poly_elem_i" : hs[0] ? "sp_poly_elem_e" : "sp_poly_elem_s";
            const char *boxarr = (ki == 0) ? "sp_box_int_array" : "sp_box_str_array";
            if (oi == 0) {
              buf_printf(&g_pbuf.proc_protos, "static sp_RbVal _bam_%sArray_get(void *a, sp_RbVal i);\n", bk);
              /* (a Range takes the span, as the thunk's one-argument form does) */
              buf_printf(&g_pbuf.procs, "static sp_RbVal _bam_%sArray_get(void *a, sp_RbVal i) {\n"
                                   "  if (i.tag == SP_TAG_OBJ && i.v.p && sp_poly_is_range_kind(i.cls_id))"
                                   " return sp_poly_index_poly(%s((sp_%sArray *)a), i);\n"
                                   "  return %s(%s((sp_%sArray *)a, sp_poly_arg_int_chk(i)));\n}\n",
                         bk, boxarr, bk, boxret, getfn, bk);
            }
            else if (oi == 1) {
              buf_printf(&g_pbuf.proc_protos, "static sp_RbVal _bam_%sArray_set(void *a, sp_RbVal i, sp_RbVal v);\n", bk);
              Buf en = {0}; emit_elem_entry(&en, 0, array_kind_ty(bk), bk, ki == 0 ? "oset" : "set", "");
              buf_printf(&g_pbuf.procs, "static sp_RbVal _bam_%sArray_set(void *a, sp_RbVal i, sp_RbVal v) {\n"
                                   "  if (i.tag == SP_TAG_OBJ && i.v.p && sp_poly_is_range_kind(i.cls_id))"
                                   " (void)sp_poly_splice_range(%s((sp_%sArray *)a), sp_range_ix_poly(i), v);\n"
                                   "  else %s((sp_%sArray *)a, sp_poly_arg_int_chk(i), %s(v));\n  return v;\n}\n",
                         bk, boxarr, bk, en.p, bk, unbox);
              free(en.p);
            }
            else {
              buf_printf(&g_pbuf.proc_protos, "static sp_RbVal _bam_%sArray_push(void *a, sp_RbVal v);\n", bk);
              Buf en = {0}; emit_elem_entry(&en, 0, array_kind_ty(bk), bk, ki == 0 ? "push_o" : "push", "");
              buf_printf(&g_pbuf.procs, "static sp_RbVal _bam_%sArray_push(void *a, sp_RbVal v) {\n"
                                   "  %s((sp_%sArray *)a, %s(v));\n  return %s(a);\n}\n", bk, en.p, bk, unbox, boxarr);
              free(en.p);
            }
          }
          else if (oi == 0) {
            buf_printf(&g_pbuf.proc_protos, "static sp_int _bam_%sArray_get(void *a, sp_int i);\n", bk);
            if (ki == 1)
              buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_get(void *a, sp_int i) {\n"
                                   "  return (sp_int)(uintptr_t)sp_StrArray_get_e((sp_StrArray *)a, i);\n}\n", bk);
            else
              buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_get(void *a, sp_int i) {\n"
                                   "  return sp_IntArray_get((sp_IntArray *)a, i);\n}\n", bk);
          }
          else if (oi == 1) {
            buf_printf(&g_pbuf.proc_protos, "static sp_int _bam_%sArray_set(void *a, sp_int i, sp_int v);\n", bk);
            /* Preserve the element handle across the callback. */
            if (ki == 1)
              buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_set(void *a, sp_int i, sp_int v) {\n"
                                   "  sp_%sArray_set_e((sp_%sArray *)a, i, (sp_String *)(uintptr_t)v);\n"
                                   "  return v;\n}\n", bk, bk, bk);
            else
            buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_set(void *a, sp_int i, sp_int v) {\n"
                                 "  sp_%sArray_set((sp_%sArray *)a, i, %sv);\n  return v;\n}\n", bk, bk, bk, uncast);
          }
          else {
            buf_printf(&g_pbuf.proc_protos, "static sp_int _bam_%sArray_push(void *a, sp_int v);\n", bk);
            if (ki == 1)
              buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_push(void *a, sp_int v) {\n"
                                   "  sp_%sArray_push_e((sp_%sArray *)a, (sp_String *)(uintptr_t)v);\n  return (sp_int)(uintptr_t)a;\n}\n", bk, bk, bk);
            else
            buf_printf(&g_pbuf.procs, "static sp_int _bam_%sArray_push(void *a, sp_int v) {\n"
                                 "  sp_%sArray_push((sp_%sArray *)a, %sv);\n  return (sp_int)(uintptr_t)a;\n}\n", bk, bk, bk, uncast);
          }
        }
        /* The adapter's thunk: a call through a poly slot of another count
           or kind than the stamped one (`[a.method(:push)][0].call(8, 9)`,
           `[a.method(:[])][0].call(0, 2)` or `.call(1..2)`) takes the
           boxed arguments and answers as Array's op does, a count the op
           cannot take being its ArgumentError, where it declined with
           NoMethodError. The element store keeps the adapter's refusal of
           a value the typed array cannot hold. */
        static char bmt_done[3][3];
        if (!bmt_done[ki][oi]) {
          bmt_done[ki][oi] = 1;
          emit_adapter_thunk(bk, ki, oi);
        }
        bop_thunk = 1;
        buf_printf(b, "(sp_int)(uintptr_t)&_bam_%sArray_%s", bk, bop);
      }
      else {
        /* An undefined name is CRuby's immediate NameError (#2752): with a
           concretely-typed receiver, accept only names the builtin table (or
           the universal Object surface) knows; everything else raises now,
           not at call time. A poly/unknown receiver keeps the lenient path.
           The message names the receiver's class, as CRuby's does
           ("for class 'NilClass'"), the program's own by its Ruby name. */
        TyKind nrt = recv >= 0 ? repr_as_ty(c, recv) : TY_UNKNOWN;
        const char *ncls = nrt == TY_STRING ? "String" : nrt == TY_INT ? "Integer"
                         : nrt == TY_FLOAT ? "Float" : nrt == TY_SYMBOL ? "Symbol"
                         : ty_is_array(nrt) ? "Array" : ty_is_hash(nrt) ? "Hash"
                         : bm_range_ty(nrt) ? "Range" : nrt == TY_TIME ? "Time"
                         : nrt == TY_BOOL || nrt == TY_NIL ? "Object"
                         : ty_is_object(nrt) ? "Object" : NULL;
        int nknown = 0, nba;
        if (ncls && builtin_method_arity(ncls, sym, &nba)) nknown = 1;
        if (builtin_object_method_known(sym)) nknown = 1;
        if (priv) nknown = 1;
        if (ncls && !nknown) {
          const char *shown = nrt == TY_NIL ? "NilClass" : ncls;
          int sing = 0;
          if (ty_is_object(nrt)) {
            int k = ty_object_class(nrt), vk = singleton_visible_ci(c, k);
            const char *rn = class_ruby_name(c, vk);
            shown = rn ? rn : c->classes[vk].name;
            sing = vk != k;
          }
          /* (NameError#receiver: the receiver's class, CRuby's; a singleton class or a true/false receiver stages none) */
          int rk = ty_is_object(nrt) ? ty_object_class(nrt) : builtin_class_id(shown);
          buf_puts(b, "(sp_int)(");
          if (!sing && nrt != TY_BOOL && (ty_is_object(nrt) || rk)) buf_printf(b, "sp_exc_stage_recv(sp_box_class((sp_Class){%d})), ", rk);
          /* (a builtin's private method, every object's: public_method finds it and refuses it, as CRuby does) */
          if (!sing && nt_int(nt, id, "public_capture", 0) && builtin_private_object_method(sym)) {
            buf_puts(b, "sp_exc_stage_name(");
            emit_str_literal(b, sym);
            buf_printf(b, "), sp_raise_cls(\"NameError\", sp_sprintf(\"method '%s' for class '%%s' is private\", ", sym);
            if (nrt == TY_BOOL) { buf_puts(b, "("); emit_expr(c, recv, b); buf_puts(b, ") ? \"TrueClass\" : \"FalseClass\""); }
            else buf_printf(b, "\"%s\"", shown);
            buf_puts(b, ")), 0)");
            goto bam_raise_done;
          }
          buf_puts(b, "sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '");
          buf_puts(b, sym);
          /* (an object's singleton class is named by the object, as CRuby names it: ClassInfo.is_singleton_of) */
          buf_puts(b, sing ? "' for class '#<Class:#<%s:0x%016llx>>'\", " : "' for class '%s'\", ");
          if (nrt == TY_BOOL) { buf_puts(b, "("); emit_expr(c, recv, b); buf_puts(b, ") ? \"TrueClass\" : \"FalseClass\""); }
          /* (an anonymous class is named by its display, `#<Class:0x...>`, as CRuby names it, not the compiler's own
             name for it: the constant it is assigned to later, if any, is known only at run time) */
          else if (!sing && ty_is_object(nrt) && comp_class_anonymous(c, singleton_visible_ci(c, ty_object_class(nrt))))
            buf_printf(b, "sp_class_display((sp_Class){%d})", singleton_visible_ci(c, ty_object_class(nrt)));
          else buf_printf(b, "\"%s\"", shown);
          if (sing) { buf_puts(b, ", (unsigned long long)(uintptr_t)("); emit_expr(c, recv, b); buf_puts(b, ")"); }
          buf_puts(b, ")), 0)");
        bam_raise_done:;
        }
        /* (a private builtin's: one whose call raises NotImplementedError, sp_bm_private_builtin_call) */
        else if (priv) buf_puts(b, "(sp_int)(uintptr_t)&sp_bm_private_builtin_call");
        else buf_puts(b, "(sp_int)0");  /* builtin/Kernel method: no callable address */
      }
    }
    buf_puts(b, ", ");
    /* a synthesized __bam_N forwarder is an implementation detail: Method#name
       must report the original method, recovered from the wrapper's body call */
    const char *disp = sym;
    if (bam_is_wrapper(c, mi)) disp = bam_builtin_sym(c, mi, sym);
    /* (a builtin's captured by an alias of it: named by the alias, rendered `alias(builtin)`) */
    const char *bal = mi >= 0 && c->scopes[mi].def_node >= 0 ? nt_str(nt, c->scopes[mi].def_node, "bam_alias") : NULL;
    char baldesc[256];
    if (bal) snprintf(baldesc, sizeof baldesc, "%s(%s)", bal, disp);
    emit_str_literal(b, bal ? bal : disp);
    { int ar;
      if (tbr > 0) {
        /* the builtin's own arity, by the class the receiver has at run
           time; the wrapper's parameters are the call sites' plumbing */
        int fallback = method_scope_arity(c, mi, &ar) ? ar : -1;
        int dn = c->scopes[mi].def_node, site = dn >= 0 ? (int)nt_int(nt, dn, "bam_site", 0) - 1 : -1;
        buf_puts(b, ", (sp_int)(");
        const char *nown;
        int nar;
        if (int_nil_facts(c, mi, disp, &nown, &nar, NULL)) buf_printf(b, "_t%d.tag == SP_TAG_NIL ? %d : ", tbr, nar);
        for (int q = 0; BAM_RECV_CLS[q]; q++) {
          int ba;
          if (!builtin_method_arity(BAM_RECV_CLS[q], disp, &ba)) continue;
          /* (a program's reopening the class reaches answers for it: the def's arity, the fallback, as its
             parameters are, emit_method_params_by_recv) */
          if (cplan_builtin_reopen_def(c, site, BAM_RECV_CLS[q], disp, builtin_method_owner(BAM_RECV_CLS[q], disp)) != -1)
            continue;
          buf_puts(b, "("); emit_bam_recv_tst(c, q, tbr, disp, b); buf_printf(b, ") ? %d : ", ba);
        }
        emit_priv_recv_arms(c, site, disp, PRA_ARITY, tbr, b);
        emit_class_recv_arms(c, site, disp, tbr, 0, (void *)(intptr_t)fallback, b);
        int na;
        CplanClassArm *arms = cplan_capture_class_arms(c, id, disp, &na);
        for (int i = 0; i < na; i++) {
          if (arms[i].kind == CP_CARM_ENTRY || (arms[i].kind == CP_CARM_METHOD && method_def_chosen(c, arms[i].mi))) {
            emit_bam_cls_test(c, tbr, arms[i].cls, b); buf_puts(b, " ? ");
            emit_arm_value(c, id, &arms[i], arm_arity_fn, (void *)(intptr_t)fallback, b);
            buf_puts(b, " : ");
            continue;
          }
          int ka = arms[i].kind == CP_CARM_METHOD ? (method_scope_arity(c, arms[i].mi, &ar) ? ar : fallback)
                 : arms[i].kind == CP_CARM_READER ? 0 : 1;
          if (ka != fallback)
            { emit_bam_cls_test(c, tbr, arms[i].cls, b); buf_printf(b, " ? %d : ", ka); }
        }
        free(arms);
        buf_printf(b, "%d)", fallback);
      }
      else if (mi >= 0 && method_def_chosen(c, mi)) emit_scope_arity_arg(c, mi, b);
      else if (mi >= 0 && method_scope_arity(c, mi, &ar)) buf_printf(b, ", (sp_int)%d", ar);
      else if (bop_is_adapter) {
        /* An adapter has no method scope: stamp CRuby's arity for the Array op
           it stands in for (`push`/`[]`/`[]=` are all -1). */
        int ba;
        if (builtin_method_arity("Array", sym, &ba)) buf_printf(b, ", (sp_int)%d", ba);
        else buf_puts(b, ", (sp_int)-1");
      }
      else if (priv) buf_printf(b, ", (sp_int)%d", priv->arity);
      else buf_puts(b, ", (sp_int)-1"); }
    if (mi >= 0) {
      buf_puts(b, ", ");
      emit_method_desc_args(c, id, mi, from, bal ? baldesc : disp, (MethodDescArgs){ .recv = tbr, .desc = desc }, b);
    }
    else if (bop) {
      /* (the facts name Array for each of the ops; none answered is nil) */
      const char *aown = builtin_method_owner("Array", sym);
      buf_puts(b, ", NULL, NULL, ");
      if (aown) emit_builtin_class_value(c, aown, b);
      else buf_puts(b, "SP_CLASS_NIL");
      buf_puts(b, ", NULL, (sp_int)0");
    }
    else if (priv) {
      const char *pcls = NULL;
      capture_priv_lookup_cls(c, recv, sym, &pcls);
      char *ds = private_builtin_desc(pcls, priv, sym, 0);
      buf_puts(b, ", ");
      emit_str_literal(b, ds);
      buf_puts(b, ", ");
      emit_str_literal(b, priv->params);
      buf_puts(b, ", ");
      emit_builtin_class_value(c, priv->owner, b);
      buf_puts(b, ", NULL, (sp_int)0");
      free(ds);
    }
    buf_puts(b, ")");
    { char _rbb[16]; snprintf(_rbb, sizeof _rbb, "%d", recv_bound);
      int _tmin = 0, _tmax = 0;
      const char *_th = mi >= 0 && !mi_unemitted ? emit_method_thunk(c, mi, recv_bound, method_node_recv_class(c, id, c->scopes[mi].class_id), &_tmin, &_tmax) : NULL;
      char _bth[48];
      if (mi < 0 && bop && bop_thunk) {
        /* (the thunk judges the count itself: any count reaches it) */
        snprintf(_bth, sizeof _bth, "_bmt_%sArray_%s", bk, bop);
        _th = _bth; _tmin = 0; _tmax = -1;
      }
      /* (a private builtin's: its call raises, whatever the count, sp_bm_private_builtin_thunk) */
      if (mi < 0 && priv) { _th = "sp_bm_private_builtin_thunk"; _tmin = 0; _tmax = -1; }
      emit_bm_abi_args(b, _rbb, mi_legacy, mi >= 0 ? mi_sig : bop_sig,
                       mi >= 0 ? mi_fixed : bop_argc, mi >= 0 ? mi_rest : bop_rest,
                       mi >= 0 ? (mi_legacy ? mi_ret : mi_pret) : bop_ret, mi_poly, mi_pfixed, _th, _tmin, _tmax); }
    if (pp) buf_printf(b, ", %s)", pp);
    if (ident) { buf_puts(b, ", "); emit_str_literal(b, ident); buf_puts(b, ")"); }
    if (held) buf_puts(b, ")");
    if (grp) {
      const char *own = NULL, *hash = strchr(ident ? ident : "", '#'), *al = NULL;
      char ownbuf[128];
      if (ident && hash && (size_t)(hash - ident) < sizeof ownbuf) {
        snprintf(ownbuf, sizeof ownbuf, "%.*s", (int)(hash - ident), ident);
        own = ownbuf;
        al = builtin_method_alias_group(own, hash + 1);
      }
      /* a held Method's receiver class is known only at run time: it
         carries, for each builtin class where its name has other spellings,
         the method the name calls there, and two held Methods of one
         receiver compare those (sp_bm_held_alias_same). A class whose
         reopening may answer the name first is left out. */
      char *map = NULL;
      if (held && !ident) {
        BmReopenSkip_ sk = { c, disp };
        map = builtin_method_class_canon_map(disp, bm_reopen_skip, &sk);
        al = map;
      }
      buf_puts(b, ", ");
      if (al) emit_str_literal(b, al); else buf_puts(b, "NULL");
      free(map);
      buf_printf(b, ", (sp_int)%uu)", builtin_name_group_hash(ident && hash ? hash + 1 : disp));
    }
    if (definition) buf_puts(b, ")");
    if (target) buf_puts(b, ")");
    emit_bm_self_keep_close(c, keep_recv, set_cls, self_box_ty, self_tmp, b);
    if (self_cls) buf_printf(b, ", %s)", self_cls);
    else if (ctor_cls >= 0) buf_printf(b, ", ((sp_Class){%d, NULL}))", ctor_cls);
    if (mmq >= 0 && (self_rooted || recv < 0)) buf_puts(b, ")");
    if (self_rooted) buf_puts(b, "; })");
    if (ivk >= 0) buf_puts(b, "; })");
    return 1;
  }
  /* `klass.instance_method(name).parameters` with a class or a name only the
     run time knows: the reflection table's answer */
  if (emit_refl_im_params_call(c, id, b)) return 1;
  /* Method/UnboundMethod#parameters: a builtin-op row of stage 1, which sits
     after the reflection arm above (it claims the same call) */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_METHOD &&
      emit_builtin_op_stage(c, id, recv, TY_METHOD, name, 1, b)) return 1;
  /* `method(:m).receiver.equal?(self)` / `== self` for a bare top-level
     method: the receiver IS the main object, so the identity test folds to
     true. There is no materialized main-object value to emit for the
     receiver alone, but the comparison's answer is static (#3245). */
  if (recv >= 0 && argc == 1 &&
      is_equality_name(name) &&
      nt_kind(nt, argv[0]) == NK_SelfNode &&
      nt_kind(nt, recv) == NK_CallNode &&
      nt_name_is(nt, recv, SYM_RECEIVER)) {
    int mrecv2 = nt_ref(nt, recv, "receiver");
    if (mrecv2 >= 0 && repr_as_ty(c, mrecv2) == TY_METHOD) {
      int mn3 = method_recv_node(c, mrecv2);
      int tg3 = mn3 >= 0 ? method_obj_target_mi(c, mn3) : -1;
      int bare3 = mn3 >= 0 && nt_ref(nt, mn3, "receiver") < 0;
      /* at top level (or any main-self context) a bare method's receiver is
         self; an instance-method context binds self too, same answer */
      if (tg3 >= 0 && bare3) {
        buf_puts(b, "((void)(");
        emit_expr_for_effect(c, mrecv2, b);
        buf_puts(b, "), (sp_bool)1)");
        return 1;
      }
    }
  }
  return 0;
}

/* CRuby's NameError for capture id, whose plan finds no method (CallPlan.absent), as a statement. A
   Class.new class is named as it prints at run time: by the constant written with it, once written
   (obj_default_name's display), the object obj's (C, NULL for none). A module whose singleton class
   is not made yet is named 'Module'. The method name is an argument of that format, not part of it:
   an operator's name may hold a `%`. A class that others inherit from is named by the class of the receiver
   (CP_ABSENT_RECV), read from obj, the C expression of an object whose head holds its class id. */
static void emit_capture_absent_raise(Compiler *c, int id, const char *mn, const CallPlan *plan, const char *obj, Buf *b) {
  if (plan->absent == CP_ABSENT_INST && plan->owner_ci >= 0) {
    char value[64];
    snprintf(value, sizeof value, "(sp_Class){%d}", plan->owner_ci);
    emit_instance_lookup_absent(c, id, mn, value, b);
    return;
  }
  int module = plan->absent == CP_ABSENT_MODULE;
  if (plan->absent == CP_ABSENT_RECV && obj) {
    buf_puts(b, "sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '%s' for class '%s'\", \"");
    emit_c_escaped(b, mn ? mn : "");
    buf_printf(b, "\", ({ sp_Class _k = {sp_obj_cls_id_of((void *)%s), NULL}; sp_class_display_fn ? sp_class_display_fn(_k) : sp_class_to_s(_k); })));", obj);
    return;
  }
  const char *cn = module ? "Module" : class_ruby_name(c, plan->owner_ci), *open = plan->absent == CP_ABSENT_SG ? "#<Class:" : "", *close = plan->absent == CP_ABSENT_SG ? ">" : "";
  /* (the name is escaped for the C literal: :"a\"b") */
  if (!module && comp_class_anonymous(c, plan->owner_ci)) {
    buf_printf(b, "sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '%%s' for class '%s%%s%s'\", \"", open, close);
    emit_c_escaped(b, mn ? mn : "");
    buf_puts(b, "\", sp_class_display((sp_Class){");
    emit_obj_class_id(c, plan->owner_ci, plan->absent == CP_ABSENT_SG ? NULL : obj, b);
    buf_puts(b, "})));");
    return;
  }
  if (!module && plan->owner_ci >= 0 && plan->owner_ci < c->nclasses)
    buf_printf(b, plan->absent == CP_ABSENT_SG ? "sp_exc_stage_recv(sp_box_class((sp_Class){sp_sclass_id(%d)})); " : "sp_exc_stage_recv(sp_box_class((sp_Class){%d})); ", plan->owner_ci);
  buf_puts(b, "sp_raise_cls(\"NameError\", (&(\"\\xff\" \"undefined method '\" \"");
  emit_c_escaped(b, mn ? mn : "");
  buf_printf(b, "\" \"' for class '%s%s%s'\")[1]));", open, cn ? cn : c->classes[plan->owner_ci].name, close);
}

/* ...and for a public_method capture whose method's visibility closes it to the capture (CallPlan.closed): `method
   'm' for class 'K' is private`, a class method's class named by its singleton class (`#<Class:K>`), the name staged
   for NameError#name as emit_guarded_public_capture stages it */
static void emit_capture_closed_raise(Compiler *c, const char *mn, const CallPlan *plan, Buf *b) {
  int sg = plan->closed_sg;
  /* (and NameError#receiver, the class, CRuby's, a class method's its singleton class) */
  if (plan->closed_cls >= 0 && plan->closed_cls < c->nclasses)
    buf_printf(b, sg ? "sp_exc_stage_recv(sp_box_class((sp_Class){sp_sclass_id(%d)})); " : "sp_exc_stage_recv(sp_box_class((sp_Class){%d})); ", plan->closed_cls);
  buf_puts(b, "sp_exc_stage_name(");
  emit_str_literal(b, mn ? mn : "");
  int mod = !sg && plan->closed_cls >= 0 && comp_class_is_module(c, &c->classes[plan->closed_cls]);
  buf_printf(b, "); sp_raise_cls(\"NameError\", sp_sprintf(\"method '%%s' for %s '%s%%s%s' is %s\", \"", mod ? "module" : "class", sg ? "#<Class:" : "",
             sg ? ">" : "", plan->closed == SP_VIS_PRIVATE ? "private" : "protected");
  emit_c_escaped(b, mn ? mn : "");
  buf_puts(b, "\", \"");
  emit_c_escaped(b, method_desc_class_name(c, plan->closed_cls));
  buf_puts(b, "\"));");
}

/* ...and for a capture on main, whose singleton class CRuby names by
   main's default inspect (`#<Class:#<Object:0x...>>`) */
static void emit_main_capture_absent_raise(Compiler *c, int id, Buf *b) {
  const char *mn = method_sym_arg(c, id);
  buf_puts(b, "sp_raise_cls(\"NameError\", sp_sprintf(\"undefined method '%s' for class '#<Class:#<Object:0x%016llx>>'\", \"");
  emit_c_escaped(b, mn ? mn : "");
  buf_puts(b, "\", (unsigned long long)(uintptr_t)sp_main_self().v.p));");
}

/* ...and for a name no object has, on whatever the receiver is at run
   time: main's singleton class for main, else as sp_nomethod_class_msg */
static void emit_capture_never_made_raise(Compiler *c, int id, int recv, Buf *b) {
  const char *mn = method_sym_arg(c, id);
  int t = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", t);
  if (recv >= 0) emit_boxed(c, recv, b);
  else emit_call_self_boxed(c, id, b);
  buf_printf(b, "; if (_t%d.v.p == sp_main_self().v.p) ", t);
  emit_main_capture_absent_raise(c, id, b);
  buf_puts(b, " sp_exc_stage_name(");
  emit_str_literal(b, mn);
  buf_puts(b, "); sp_raise_cls(\"NameError\", sp_nomethod_class_msg(");
  emit_str_literal(b, mn);
  buf_printf(b, ", _t%d)); ", t);
  emit_unread_value(c, id, b);
  buf_puts(b, "; })");
}

/* See codegen_call_arms.h. (a pointer's NULL is cast to the C type: a
   Method's fields are read off the value, `.name`) */
void emit_unread_value(Compiler *c, int id, Buf *b) {
  TyKind at = repr_as_ty(c, id);
  if (repr_of(c, id).kind == RK_PTR && c_bytes_type_name(at)) buf_printf(b, "(%s)NULL", c_bytes_type_name(at));
  else buf_puts(b, default_value_from_compiler(c, at));
}

static int emit_capture_plan(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, CallPlan plan);
static int emit_call_method_obj_arms_one(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv);

/* `method(:sym)` on self in an instance method, or on a local or an ivar
   holding an object, of a class others inherit from: CRuby looks sym up from
   the receiver's class at run time, so an instance of a subclass with a method
   of the name of its own (or one only the subclasses define) binds that one.
   A switch on the receiver's class id takes those subclasses
   (method_obj_self_family), each binding its own method; any other receiver
   takes the capture as its static class makes it. */
int emit_call_method_obj_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  int *fc = NULL, *fm = NULL, nf = method_obj_self_family(c, id, &fc, &fm);
  int on_self = recv < 0 || nt_kind(nt, recv) == NK_SelfNode;
  /* (a variable's object is read by its pointer: a boxed one keeps the capture's own path) */
  if (nf > 0 && !on_self && repr_of(c, recv).kind == RK_BOXED) nf = 0;
  if (nf == 0) {
    free(fc); free(fm);
    return emit_call_method_obj_arms_one(c, id, b, nt, name, recv, argc, argv);
  }
  size_t start = b->len;
  int tr = ++g_tmp, ok = 1, th = -1;
  char obj[64];
  buf_printf(b, "({ sp_BoundMethod *_t%d; ", tr);
  if (on_self) {
    snprintf(obj, sizeof obj, "%s", g_cg.self.self);
    buf_printf(b, "switch ((%s)->cls_id) { ", obj);
  }
  else {
    /* (a nil the variable holds takes the capture's own path, which raises CRuby's NameError for nil) */
    th = ++g_tmp;
    snprintf(obj, sizeof obj, "_t%d", th);
    buf_printf(b, "__auto_type %s = (", obj);
    emit_expr(c, recv, b);
    buf_printf(b, "); switch (%s ? (int)%s->cls_id : -1) { ", obj, obj);
  }
  for (int i = 0; i < nf && ok; i++) {
    buf_printf(b, "case %d: _t%d = ", fc[i], tr);
    if (c->scopes[fm[i]].entry) {
      CallPlan plan = cplan_method_target_plan(c, id, id, fm[i]);
      ok = emit_capture_plan(c, id, b, nt, name, recv, argc, argv, plan);
    }
    else ok = emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, fm[i], NULL);
    buf_puts(b, "; break; ");
  }
  if (ok) {
    buf_printf(b, "default: ");
    /* A class with no method of the name on its own chain, where only the
       subclasses below define one: CRuby's NameError at the capture,
       naming the receiver's class. (A Kernel or Object method every object
       answers keeps the capture's own path.) */
    const char *sym = method_sym_arg(c, id);
    if (method_obj_target_mi(c, id) < 0 && sym && !builtin_object_method_known(sym) &&
        !is_kernel_module_function(sym) && !kernel_private_method(sym)) {
      if (th >= 0) buf_printf(b, "if (%s) ", obj);
      buf_puts(b, "sp_raise_cls(\"NameError\", sp_nomethod_class_msg(");
      emit_str_literal(b, sym);
      buf_printf(b, ", sp_box_nullable_obj_dyn((void *)(%s), 0))); ", obj);
    }
    buf_printf(b, "_t%d = ", tr);
    ok = emit_call_method_obj_arms_one(c, id, b, nt, name, recv, argc, argv);
    buf_printf(b, "; break; } _t%d; })", tr);
  }
  free(fc); free(fm);
  if (!ok) buf_erase(b, start, b->len - start);
  return ok;
}

static int emit_call_method_obj_arms_one(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  refuse_from_plan(c, id, CRF_CAPTURE, "refuse-capture");
  CallPlan plan = cplan_method_call(c, id);
  /* no method of the name where it runs, or a public_method's of one its
     visibility closes to it (CallPlan.closed): CRuby's NameError, its
     receiver evaluated first (the capture's own; a reader's is its
     receiver's) */
  int closed = is_method_object_maker(name) && (plan.closed == SP_VIS_PRIVATE || plan.closed == SP_VIS_PROTECTED);
  /* self, or a variable's object, of a class with classes under it: the
     object may be of one of them, where the method may be public (`public
     :m` in a subclass) and whose name the NameError carries. The class the
     object has at the run decides, by its class id; the capture itself
     follows, as written. */
  static int g_capture_cls_guarded = -1;
  /* (not where the cells tell the visibility at the run, CP_CLOSED_RUN: the table's answer is not the run's) */
  if (is_method_object_maker(name) && nt_int(nt, id, "public_capture", 0) && g_capture_cls_guarded != id &&
      plan.closed != CP_CLOSED_RUN && (plan.mi < 0 || !c->scopes[plan.mi].is_cmethod)) {
    NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_SelfNode;
    const Scope *cs = comp_scope_of(c, id);
    int self_obj = (recv < 0 || rk == NK_SelfNode) && cs && cs->class_id >= 0 && !cs->is_cmethod && g_cg.self.self && g_cg.self.ie_class_id < 0;
    int var_obj = recv >= 0 && (rk == NK_LocalVariableReadNode || rk == NK_InstanceVariableReadNode) &&
                  ty_is_object(repr_as_ty(c, recv)) && repr_of(c, recv).kind == RK_PTR;
    /* (a variable that may be nil: the static answer names no class for it, and nil's own NameError follows) */
    int may_nil = var_obj && repr_of(c, recv).may_nil;
    int cls0 = self_obj ? cs->class_id : var_obj ? ty_object_class(repr_as_ty(c, recv)) : -1, nd = 0;
    const int *ds = cls0 >= 0 && !cplan_rt_family(c, cls0) && !comp_class_is_module(c, &c->classes[cls0])
                    ? comp_descendants(c, cls0, &nd) : NULL;
    const char *sym = method_sym_arg(c, id);
    int under = 0, any = 0;
    for (int j = 0; j < nd; j++) under |= ds[j] != cls0;
    for (int j = -1; (under || may_nil) && cls0 >= 0 && !cplan_rt_family(c, cls0) && sym && j < nd && !any; j++) {
      int k = j < 0 ? cls0 : ds[j], vis = cplan_method_vis(c, id, k, sym, 0, NULL);
      any = (vis == SP_VIS_PRIVATE || vis == SP_VIS_PROTECTED) && cplan_has_method(c, id, k, sym, CT_CAPTURE);
    }
    if (any) {
      size_t at = b->len;
      int tk = ++g_tmp;
      if (may_nil) {
        buf_printf(b, "({ sp_%s *_t%dp = (sp_%s *)(", c->classes[cls0].name, tk, c->classes[cls0].name);
        emit_expr(c, recv, b);
        buf_printf(b, "); sp_int _t%d = _t%dp ? _t%dp->cls_id : -1; switch (_t%d) {", tk, tk, tk, tk);
      }
      else {
        buf_printf(b, "({ sp_int _t%d = ((sp_%s *)(", tk, c->classes[cls0].name);
        if (self_obj) buf_puts(b, g_cg.self.self);
        else emit_expr(c, recv, b);
        buf_printf(b, "))->cls_id; switch (_t%d) {", tk);
      }
      int all = !may_nil;
      for (int j = -1; j < nd; j++) {
        int k = j < 0 ? cls0 : ds[j];
        if (j >= 0 && k == cls0) continue;
        int vis = cplan_method_vis(c, id, k, sym, 0, NULL);
        if ((vis != SP_VIS_PRIVATE && vis != SP_VIS_PROTECTED) || !cplan_has_method(c, id, k, sym, CT_CAPTURE)) { all = 0; continue; }
        buf_printf(b, " case %d: sp_exc_stage_name(", k);
        emit_str_literal(b, sym);
        buf_puts(b, "); sp_raise_cls(\"NameError\", (&(\"\\xff\" \"method '\" \"");
        emit_c_escaped(b, sym);
        buf_puts(b, "\" \"' for class '\" \"");
        emit_c_escaped(b, method_desc_class_name(c, k));
        buf_printf(b, "\" \"' is %s\")[1])); break;", vis == SP_VIS_PRIVATE ? "private" : "protected");
      }
      buf_puts(b, " } ");
      /* (every class closes it: nothing is captured) */
      if (all) { emit_unread_value(c, id, b); buf_puts(b, "; })"); return 1; }
      int sv = g_capture_cls_guarded;
      g_capture_cls_guarded = id;
      int ok = emit_call_method_obj_arms(c, id, b, nt, name, recv, argc, argv);
      g_capture_cls_guarded = sv;
      if (ok) { buf_puts(b, "; })"); return 1; }
      buf_erase(b, at, b->len - at);
    }
  }
  /* (a capture the guard above leads: the classes that close it raised there) */
  if (g_capture_cls_guarded == id) closed = 0;
  if ((plan.absent && plan.mi < 0 && is_method_object_maker(name)) || closed) {
    buf_puts(b, "({ ");
    /* (an object of a site class's family is held: its class names it) */
    char ho[24] = "";
    if (recv >= 0 && ty_is_object(repr_as_ty(c, recv)) && cplan_rt_family(c, plan.owner_ci)) {
      snprintf(ho, sizeof ho, "_t%d", ++g_tmp);
      buf_printf(b, "void *%s = (void *)(", ho); emit_expr(c, recv, b); buf_puts(b, "); ");
    }
    else if (recv >= 0) { buf_puts(b, "(void)("); emit_expr(c, recv, b); buf_puts(b, "); "); }
    if (closed) emit_capture_closed_raise(c, method_sym_arg(c, id), &plan, b);
    else if (plan.absent == CP_ABSENT_MAIN) emit_main_capture_absent_raise(c, id, b);
    else emit_capture_absent_raise(c, id, method_sym_arg(c, id), &plan, ho[0] ? ho : NULL, b);
    buf_puts(b, " ");
    emit_unread_value(c, id, b);
    buf_puts(b, "; })");
    return 1;
  }
  /* (a name nothing has, which the plan's receiver rules left open) */
  if (plan.mi < 0 && cplan_capture_never_made(c, id)) {
    emit_capture_never_made_raise(c, id, recv, b);
    return 1;
  }
  return emit_capture_plan(c, id, b, nt, name, recv, argc, argv, plan);
}

static int emit_capture_plan(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, CallPlan plan) {
  int wrapper = is_method_object_maker(name) ? plan.mi : -1;
  int string_guard = cplan_bam_string_guard(c, id, wrapper);
  int mi = string_guard >= 0 ? string_guard : wrapper;
  /* (a method's visibility the cells tell at the run, CP_CLOSED_RUN: their test first) */
  int run = is_method_object_maker(name) && plan.closed == CP_CLOSED_RUN;
  if ((mi < 0 || plan.dispatch != CP_SWITCH) && !run) return emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, mi, NULL);
  if (mi < 0 || plan.dispatch != CP_SWITCH) {
    size_t at = b->len;
    ViewMark mark = view_mark();
    buf_puts(b, "({ ");
    if (recv >= 0) {
      int rr = hold_operand(c, recv, repr_of(c, recv).as_ty, 0, ++g_tmp, 1, " ", b);
      view_bind_temp(recv, rr);
    }
    emit_capture_closed_cells(c, id, method_sym_arg(c, id), plan.closed_cls,
                              plan.closed_sg,
                              method_desc_class_name(c, plan.closed_cls), b);
    if (!emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, mi, NULL)) {
      view_unwind(mark);
      buf_erase(b, at, b->len - at);
      return 0;
    }
    view_unwind(mark);
    buf_puts(b, "; })");
    return 1;
  }
  const char *captured_name = string_guard >= 0 ? bam_builtin_sym(c, wrapper, NULL) : NULL;
  size_t start = b->len;
  ViewMark mark = view_mark();
  int to[2 * (VER_MAX_ARMS + 1)], tests[4 * (VER_MAX_ARMS + 1)], n = cplan_method_arms(c, mi, id, to, tests);
  int tr = ++g_tmp, boxed_receiver = -1, held = -1;
  buf_puts(b, "({ ");
  /* Evaluate and root the receiver before testing the cells. */
  if (recv >= 0) {
    int rr = hold_operand(c, recv, repr_as_ty(c, recv), 0, ++g_tmp, 1, " ", b);
    view_bind_temp(recv, rr);
    held = rr;
    if (repr_of(c, recv).kind == RK_BOXED) boxed_receiver = rr;
  }
  buf_printf(b, "sp_BoundMethod *_t%d; ", tr);
  if (captured_name && boxed_receiver >= 0) {
    buf_printf(b, "if (!sp_rbval_is_string(_t%d)) { _t%d = ", boxed_receiver, tr);
    if (!emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, wrapper, NULL)) {
      view_unwind(mark);
      buf_erase(b, start, b->len - start);
      return 0;
    }
    int string = ++g_tmp;
    buf_printf(b, "; } else { sp_String *_t%d = sp_poly_as_strbuf(_t%d); SP_GC_ROOT(_t%d); ",
               string, boxed_receiver, string);
    view_push(c, recv, TY_STRING);
    int bind = view_bind_temp(recv, string);
    if (bind >= 0) view_hold_handle(bind);
  }
  emit_guarded_public_capture(c, id, captured_name ? captured_name : method_sym_arg(c, id),
                              captured_name ? c->scopes[mi].class_id : plan.owner_ci,
                              captured_name ? -1 : boxed_receiver, b);
  if (run) emit_capture_closed_cells(c, id, method_sym_arg(c, id), plan.closed_cls,
                                     plan.closed_sg,
                                     method_desc_class_name(c, plan.closed_cls), b);
  for (int i = 0; i < n; i++) {
    if (i) buf_puts(b, "else ");
    /* (an arm of an arm: under both tests, cplan_method_arms) */
    const int *t = &tests[2 * i];
    if (t[0] >= 0 || t[1] >= 0) {
      buf_puts(b, "if (");
      emit_arm_cells_test(c, t, b);
      buf_puts(b, ") ");
    }
    /* no version live, where the entry's else arm finds no method: CRuby's
       NameError (CallPlan.absent) */
    if (t[0] < 0 && t[1] < 0 && plan.absent) {
      buf_puts(b, "{ ");
      /* (a nil receiver's class is NilClass, tested first, as the live arms test it) */
      if (held >= 0 && nil_fact_node(c, recv)) {
        buf_printf(b, "if (!_t%d) sp_raise_cls(\"NameError\", \"undefined method '", held);
        emit_c_escaped(b, method_sym_arg(c, id));
        buf_puts(b, "' for class 'NilClass'\"); ");
      }
      /* (the receiver's class, CP_ABSENT_RECV: the class its type names, or read from the head of its object, held
         or self: cplan_capture_recv_class) */
      CallPlan named = plan;
      char obj[64] = "";
      int read = 0, k = plan.absent == CP_ABSENT_RECV ? cplan_capture_recv_class(c, id, &read) : -1;
      if (read && held >= 0) snprintf(obj, sizeof obj, "_t%d", held);
      else if (read) snprintf(obj, sizeof obj, "%s", g_cg.self.self);
      else if (k >= 0) { named.absent = CP_ABSENT_INST; named.owner_ci = (short)k; }
      emit_capture_absent_raise(c, id, method_sym_arg(c, id), &named, obj[0] ? obj : NULL, b);
      buf_printf(b, " _t%d = NULL; }\n", tr);
      continue;
    }
    /* (no method there, CPLAN_ARM_NONE: the maker's NameError, as where no
       entry is made; on main's entry, naming main's singleton class) */
    if (to[i] == CPLAN_ARM_NONE && c->scopes[mi].class_id < 0) {
      buf_puts(b, "{ ");
      emit_main_capture_absent_raise(c, id, b);
      buf_printf(b, " _t%d = NULL; }\n", tr);
      continue;
    }
    if (to[i] == CPLAN_ARM_NONE && c->scopes[mi].class_id == comp_core_class(c, CORE_STRING)) {
      CallPlan missing = { .owner_ci = c->scopes[mi].class_id };
      buf_puts(b, "{ ");
      emit_capture_absent_raise(c, id, captured_name ? captured_name : method_sym_arg(c, id), &missing, NULL, b);
      buf_printf(b, " _t%d = NULL; }\n", tr);
      continue;
    }
    buf_printf(b, "{ _t%d = ", tr);
    /* (a yielding version is bound through its proc form, as method_obj_target_mi binds one, where the
       form runs the version's own def: a copy an include makes, not a later redefinition's clone) */
    int arm = to[i] == CPLAN_ARM_NONE ? -1 : cplan_capture_arm(c, id, to[i]), arm_pf = scope_proc_form_of(c, arm);
    int arm_src = arm_pf >= 0 ? proc_form_source(c, arm_pf) : -1;
    if (arm_src < 0 || c->scopes[arm_src].def_node != c->scopes[arm].def_node) arm_pf = -1;
    if (!emit_method_obj_target(c, id, b, nt, name, recv, argc, argv, arm_pf >= 0 ? arm_pf : arm, captured_name)) {
      view_unwind(mark);
      buf_erase(b, start, b->len - start);
      return 0;
    }
    buf_puts(b, "; }\n");
  }
  if (captured_name && boxed_receiver >= 0) buf_puts(b, "} ");
  view_unwind(mark);
  buf_printf(b, "_t%d; })", tr);
  return 1;
}

/* a Method or a Proc read out of a container widened to poly: name / owner / receiver, arity, and call / () / yield answered from the boxed value */
/* `slot.call(args) { ... }` (or `&b`) on a boxed callable: a bound Method
   enters its thunk with the block, and a Proc takes it on the block channel,
   both through sp_poly_callable_call_blk. The arguments were hoisted into
   the temps aptmp and published (pubs). The direct casts a Method takes
   without a block cannot hand one over. */
static void emit_poly_callable_blk_call(Compiler *c, int t, int argc, const int *argv, const int *aptmp,
                                        const TyKind *aptys, const char *pubs, int kwpos, int tblk, Buf *b) {
  if (pubs) { buf_puts(b, "("); buf_puts(b, pubs); }
  buf_printf(b, "sp_poly_callable_call_blk(_t%d, %d, (sp_int[%d]){", t, argc, argc > 16 ? argc : 16);
  for (int k = 0; k < argc; k++) {
    TyKind at = aptys ? aptys[k] : repr_as_ty(c, argv[k]);
    if (k) buf_puts(b, ", ");
    if (!aptmp) emit_expr(c, argv[k], b);
    else if (at == TY_POLY) buf_printf(b, "sp_poly_slot_arg(_t%d)", aptmp[k]);
    else if (proc_slot_is_ptr(at) || at == TY_PROC) buf_printf(b, "(sp_int)(uintptr_t)_t%d", aptmp[k]);
    else if (at == TY_FLOAT || proc_slot_via_poly(c, at)) buf_puts(b, "0");
    else buf_printf(b, "_t%d", aptmp[k]);
  }
  if (argc == 0) buf_puts(b, "0");
  buf_printf(b, "}, %d, _t%d)", kwpos, tblk);
  if (pubs) buf_puts(b, ")");
}
/* Does the program make an anonymous Struct or Data class, whose #name is
   nil (sp_class_name_or_nil) where its to_s and inspect print it? */
int comp_has_anon_struct_class(Compiler *c) {
  for (int k = 0; k < c->nclasses; k++)
    if (c->classes[k].is_anon_struct) return 1;
  return 0;
}

/* Method#original_name of a boxed value: a Method answers the name its
   def gives, which differs from the name it was taken by for an alias of
   the program's. Those are known here: by the name the Method carries and
   the class its receiver has at run time, each alias's def name; any other
   Method's is its own name. NoMethodError naming the class for a value
   that is no Method. */
static void emit_boxed_method_original_name(Compiler *c, int id, int recv, Buf *b) {
  int t = ++g_tmp, tm = ++g_tmp, tr = ++g_tmp;
  g_cgp.uses_symbols = 1;
  buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b);
  buf_printf(b, "; if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD)) "
                "sp_raise_nomethod(sp_nomethod_msg(\"original_name\", _t%d)); ", t, t, t);
  int boxed = repr_of(c, id).kind == RK_BOXED;
  buf_printf(b, "sp_BoundMethod *_t%d = (sp_BoundMethod *)_t%d.v.p; sp_RbVal _t%d = sp_bm_receiver(_t%d); (void)_t%d; "
                "%ssp_sym_intern(", tm, t, tr, tm, tr, boxed ? "sp_box_sym(" : "(");
  if (c->has_capture_definitions) buf_printf(b, "_t%d->definition ? _t%d->definition->name : ", tm, tm);
  /* (the names an alias of the program's gives, asked of every class: the
     def a class's lookup of the name meets, and the name that def gives) */
  for (int a = 0; a < c->nclasses; a++) {
    const ClassInfo *ai = &c->classes[a];
    for (int j = 0; j < ai->naliases; j++) {
      const char *an = ai->alias_new[j];
      if (!an || (ai->alias_sg && ai->alias_sg[j])) continue;
      int dup = 0;
      for (int a2 = 0; a2 <= a && !dup; a2++)
        for (int j2 = 0; j2 < (a2 == a ? j : c->classes[a2].naliases) && !dup; j2++)
          dup = c->classes[a2].alias_new[j2] && sp_streq(c->classes[a2].alias_new[j2], an);
      if (dup) continue;
      for (int k = 0; k < c->nclasses; k++) {
        int mi = cplan_method_target(c, -1, k, an, 0, NULL);
        const char *dnm = mi >= 0 ? method_def_name(c, mi) : NULL;
        if (!dnm || sp_streq(dnm, an)) continue;
        buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d && strcmp(_t%d->name, ", tr, tr, k, tm);
        emit_str_literal(b, an);
        buf_puts(b, ") == 0) ? ");
        emit_str_literal(b, dnm);
        buf_puts(b, " : ");
      }
    }
  }
  buf_printf(b, "_t%d->name)); })", tm);
}

/* Table-driven poly Method/Proc reader arms for emit_call_poly_callable_arms. */
typedef enum {
  POLY_MREAD_NONE = 0,
  POLY_MREAD_NAME,
  POLY_MREAD_OWNER,
  POLY_MREAD_RECEIVER,
  POLY_MREAD_ARITY,
} PolyMethodReadOp;

typedef struct {
  const char *method;
  PolyMethodReadOp op;
  uint8_t needs_methods;
} PolyMethodReadArm;

static const PolyMethodReadArm *lookup_poly_method_read(const char *s) {
  static const PolyMethodReadArm tbl[] = {
    { "name",     POLY_MREAD_NAME,     0 },
    { "owner",    POLY_MREAD_OWNER,    0 },
    { "receiver", POLY_MREAD_RECEIVER, 1 },
    { "arity",    POLY_MREAD_ARITY,    0 },
  };
  if (!s) return NULL;
  for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++)
    if (sp_streq(tbl[i].method, s)) return &tbl[i];
  return NULL;
}

/* A boxed value's callable surface: a Method read out of a container
   answers name, owner and receiver from its sp_BoundMethod; arity is a
   Method's or a Proc's, NoMethodError naming the receiver's class for
   any other value; call, (), yield and a bare [] call a boxed Proc or
   Method. */
int emit_call_poly_callable_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* A Method read out of a container widened to poly: answer from the
     sp_BoundMethod itself, which carries everything the compile-time arms
     read off the AST (#3692). */
  if (recv >= 0 && argc == 0 && name && sp_streq(name, "super_method") && repr_of(c, recv).kind == RK_BOXED &&
      !user_defines_or_reads(c, name) && emit_held_super_method(c, recv, 1, b)) return 1;
  if (recv >= 0 && argc == 0 && name && sp_streq(name, "original_name") && repr_of(c, recv).kind == RK_BOXED &&
      !user_defines_or_reads(c, name)) {
    emit_boxed_method_original_name(c, id, recv, b);
    return 1;
  }
  /* Method#box (the Ruby::Box a Method was defined in, nil outside any): a boxed Method's is nil, any other
     value's NoMethodError, as the typed row answers (builtin_ops.c) */
  if (recv >= 0 && argc == 0 && name && sp_streq(name, "box") && nt_ref(nt, id, "block") < 0 && !nt_safe_nav(nt, id) &&
      repr_of(c, recv).kind == RK_BOXED && repr_of(c, id).kind == RK_BOXED && !user_defines_or_reads(c, name)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; if (!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD)) sp_raise_nomethod(sp_nomethod_msg(\"box\", _t%d));"
                  " sp_box_nil(); })", t, t, t);
    return 1;
  }
  const PolyMethodReadArm *rm = (recv >= 0 && argc == 0 && repr_of(c, recv).kind == RK_BOXED)
                                  ? lookup_poly_method_read(name) : NULL;
  if (rm && rm->op != POLY_MREAD_ARITY &&
      /* #receiver is also an exception's, so take this arm only when the
         program builds Method objects at all and no user class owns the
         name (#3692) */
      (!rm->needs_methods || an_program_builds_methods(c)) &&
      /* #name also names a Class and an Encoding, #receiver an exception's:
         take this arm only where the result slot is the boxed one those other
         readings do not use */
      repr_of(c, id).kind == RK_BOXED) {
    /* A user READER owns the name just as a user method does: `attr_accessor
       :name` on a class this receiver could be makes the builtin arm the wrong
       answer, and the general cls_id dispatch does emit a reader arm. Counting
       methods alone let Method#name / Class#name claim the call and raise for
       an object whose class answers it perfectly well (#4036). */
    int has_user = user_defines_or_reads(c, name) ||
                   (!g_arm.builtin_arm && cplan_boxed_cmethod(c, id, name));
    if (!has_user) {
      /* a builtin's Method no fact names the owner of stamps none
         (emit_method_owner_class): an owner read it may reach refuses, as a
         local's does (method_recv_owner_unknown) */
      if (rm->op == POLY_MREAD_OWNER && method_recv_owner_unknown(c, recv))
        unsupported_feature(c, id, "Method#owner of a Method that may be a builtin's whose class or module "
                                   "no compile-time fact names (a true's or false's own method, a method of a "
                                   "value whose class is known only at run time) is not supported");
      int t = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b);
      buf_printf(b, "; _t%d.cls_id == SP_BUILTIN_METHOD ? ", t);
      switch (rm->op) {
      case POLY_MREAD_NAME: {
        /* a Class.new class has no name until a constant names it: nil; nor
           has an anonymous Struct or Data class */
        char cls_arm[220];
        if (c->has_anonymous_classes || comp_has_sclass_values(c) || comp_has_anon_struct_class(c))
          snprintf(cls_arm, sizeof cls_arm, "({ const char *_cn%d = sp_class_name_or_nil(sp_unbox_class(_t%d));"
                   " _cn%d ? sp_box_str_new(sp_str_frozen_name(_cn%d)) : sp_box_nil(); })", t, t, t, t);
        else snprintf(cls_arm, sizeof cls_arm, "sp_box_str_new(sp_str_frozen_name(sp_class_val_name(_t%d)))", t);
        g_cgp.uses_symbols = 1;   /* a NameError's name is a Symbol */
        buf_printf(b, "sp_box_sym(sp_sym_intern(((sp_BoundMethod *)_t%d.v.p)->name))"
                      " : _t%d.tag == SP_TAG_CLASS ? %s"
                      " : _t%d.tag == SP_TAG_ENCODING ? sp_box_str_new(sp_str_frozen_name(_t%d.v.s))"
                      " : _t%d.tag == SP_TAG_SYM ? sp_box_str_new(sp_sym_name_str((sp_sym)_t%d.v.i))"
                      " : (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(_t%d.cls_id)))"
                      " ? sp_exc_name_acc((sp_Exception *)_t%d.v.p)"
                      " : (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_THREAD && _t%d.v.p)"   /* a Thread's name or nil */
                      " ? sp_Thread_get_name((sp_thread *)_t%d.v.p)",
                   t, t, cls_arm, t, t, t, t, t, t, t, t, t, t, t, t, t);
        break;
      }
      case POLY_MREAD_OWNER:
        buf_printf(b, "sp_box_class(sp_bm_owner((sp_BoundMethod *)_t%d.v.p))", t);
        break;
      case POLY_MREAD_RECEIVER:
        /* the object the Method bound: a reference self carries its own class
           id in its first field, which is how any boxed object names its
           class; a true or a false is the value its kind says it is */
        /* (an UnboundMethod has no #receiver: emit_receiver_open) */
        buf_printf(b, "(((sp_BoundMethod *)_t%d.v.p)->unbound ? (sp_raise_poly_nomethod0(\"receiver\", _t%d), sp_box_nil()) : "
                      "sp_bm_receiver((sp_BoundMethod *)_t%d.v.p))"
                      " : (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_EXCEPTION || sp_is_exc_subclass_cls(_t%d.cls_id)))"
                      " ? sp_exc_receiver_acc((sp_Exception *)_t%d.v.p)", t, t, t, t, t, t, t, t);
        break;
      default:
        break;
      }
      /* a bare identifier (`x.instance_eval { name }`) is a NameError, as CRuby's is */
      if (nt_vcall(nt, id))
        buf_printf(b, " : (sp_raise_cls(\"NameError\", sp_stage_recv_msg(sp_sprintf(\"undefined local variable or method '%%s' for %%s\", "
                      "\"%s\", sp_nomethod_recv_desc(_t%d)), _t%d)), sp_box_nil()); })", name, t, t);
      else buf_printf(b, " : (sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), sp_box_nil()); })", name, t);
      return 1;
    }
  }
  /* poly_val.arity -- a Method read out of a container widened to poly. The
     arity was stamped onto the sp_BoundMethod at creation, so read it back
     (a non-Method poly here is a genuine NoMethodError, as before) (#3231),
     naming the receiver's class as CRuby's does. */
  if (rm && rm->op == POLY_MREAD_ARITY) {
    /* (a class method of the name too: the boxed value may be the class
       itself, `handler.arity` for sqlite3's aggregator class, which the
       dispatch's class-value arm answers) */
    int has_user_arity = 0;
    for (int _k = 0; _k < c->nclasses && !has_user_arity; _k++)
      if (call_answers(c, -1, _k, name, 0, NULL) || cplan_has_method(c, id, _k, name, CT_CMETHOD))
        has_user_arity = 1;
    if (!has_user_arity) {
      /* the site may be typed boxed (a C extension's stub answers a box):
         the count goes out boxed then */
      int boxed = repr_as_ty(c, id) == TY_POLY;
      int t = ++g_tmp;
      if (boxed) buf_puts(b, "sp_box_int(");
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b);
      /* (a curried Proc answers -1, as the typed one does) */
      buf_printf(b, "; _t%d.cls_id == SP_BUILTIN_METHOD ? ((sp_BoundMethod *)_t%d.v.p)->arity"
                    " : _t%d.cls_id == SP_BUILTIN_PROC ? sp_proc_arity((sp_Proc *)_t%d.v.p)"
                    " : _t%d.cls_id == SP_BUILTIN_CURRY ? (sp_int)-1"
                    " : (sp_raise_nomethod(sp_nomethod_msg(\"arity\", _t%d)), (sp_int)0); })",
                 t, t, t, t, t, t);
      if (boxed) buf_puts(b, ")");
      return 1;
    }
  }
  /* poly_val.call -- the poly value is a proc; unbox then call. Only applies
     when no user-defined class has a `call` method that could take THIS
     call: when one does, the poly method dispatch carries a callable pre-arm
     that routes a boxed Proc/Curry/Method through this same machinery, and
     the user classes take their switch arms (#4395). A user `call` whose
     required arity exceeds the site's argument count is no candidate there
     -- the dispatch counts candidates by `argc >= nrequired` and declines
     with none -- so stepping aside for it left the site at the unresolved
     raise, with no arm at all: one `def call(severity, time, progname,
     message)` on a log formatter turned every `pred.call(host, port)` on a
     Proc slot into NoMethodError. */
  /* Proc#yield is #call as well; a Method has no `yield`, so one read out
     of the slot raises NoMethodError, as anything else that is no Proc
     does (is_yield below). So is a Proc's or a Method's `[]` with no
     argument, which the index paths, all of one argument or more, never
     take: `fs[0][]` raised NoMethodError for a Proc. A String, an Array or
     a Hash there has raised its ArgumentError already (the arity guard),
     and a program class with a `[]` of its own keeps the dispatch. So does
     one with a class method of the name that has an arm there
     (cplan_cmethod_arm): its class-value dispatch tests for a Class first
     and emits the call again for anything else (g_cls_tag_skip), and there
     the Proc or the Method is called here. A class method nothing calls has
     no arm, so it leaves the call here. A `class << self` accessor of the
     name (`attr_accessor :call`) is read by the same dispatch, which comes
     back here for anything else. */
  CallableOp cop = lookup_callable_op(name);
  int is_aref0 = (cop == CALLABLE_OP_AREF) && argc == 0;
  if (recv >= 0 &&
      (cop == CALLABLE_OP_CALL || cop == CALLABLE_OP_PAREN || cop == CALLABLE_OP_YIELD || is_aref0) &&
      repr_of(c, recv).kind == RK_BOXED &&
      (g_cg.fn.cls_tag_skip == id || !cls_value_sg_accessor_named(c, name, argc))) {
    int has_user_call = 0;
    /* (a splat's count is the run's: any method of the name may take it) */
    /* (but beside `&blk` the general dispatch refuses a splat that is not
       the last positional, so such a call keeps the count check) */
    int splatted = call_args_need_spread(nt, argv, argc);
    if (splatted && nt_call_has_block_arg(nt, id)) {
      int npos = argc - (nt_argv_kwh(nt, argv, argc) >= 0);
      for (int a = 0; a < npos - 1; a++)
        if (nt_kind(nt, argv[a]) == NK_SplatNode) splatted = 0;
    }
    for (int _k = 0; _k < c->nclasses && !has_user_call; _k++) {
      int umi = cplan_method_target(c, id, _k, name, CT_OWN, NULL);
      int cmi = g_cg.fn.cls_tag_skip != id ? cplan_cmethod_arm(c, id, _k, name, NULL, NULL, NULL) : -1;
      if ((umi >= 0 && (is_aref0 || splatted || argc >= c->scopes[umi].nrequired)) ||
          (cmi >= 0 && (is_aref0 || splatted || argc >= c->scopes[cmi].nrequired)) ||
          (argc == 0 && call_attr_target(c, id, _k, name, CT_ATTR, NULL)))
        has_user_call = 1;
    }
    /* A call of any count: the slots are sized for it, and an argument past
       the channel's slots is published into the call's wide store, opened
       for it (sp_proc_wide_open). A call of more than 16 declined to the
       general dispatch, which raised NoMethodError. */
    if (!has_user_call) {
      int t = ++g_tmp;
      /* Render first, then write the line. emit_expr may need g_pre lines of
         its own -- a container literal builds itself there -- and writing
         straight into a half-built line spliced them into the MIDDLE of it,
         which is not C at all: `{ plain: ->(v){}, quoted: ->(v){} }[style].call`
         emitted the hash's construction inside the index call's argument list
         (#4065). */
      { Buf rvb; memset(&rvb, 0, sizeof rvb);
        emit_expr(c, recv, &rvb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", t, rvb.p ? rvb.p : "sp_box_nil()");
        free(rvb.p); }
      /* rooted: the arguments are evaluated after it and allocate (a lambda
         literal builds its proc), and a callable a call answered is held by
         nothing else */
      emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", t);
      /* `.yield`: the call below for a Proc or a curried one, and
         NoMethodError for anything else, a Method included */
      int is_yield = (cop == CALLABLE_OP_YIELD);
      char yield_else[96] = "";
      if (is_yield || is_aref0) {
        buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (_t%d.cls_id == SP_BUILTIN_PROC ||"
                      " _t%d.cls_id == SP_BUILTIN_CURRY", t, t, t, t);
        if (is_aref0) buf_printf(b, " || _t%d.cls_id == SP_BUILTIN_METHOD", t);
        buf_puts(b, ") ? ");
        snprintf(yield_else, sizeof yield_else,
                 " : (sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), sp_box_nil()))", name, t);
        /* (a Struct's and a Thread's [] miss an argument) */
        if (is_aref0) snprintf(yield_else, sizeof yield_else, " : (sp_poly_aref_none(_t%d), sp_box_nil()))", t);
      }
      /* the poly callable may be a Proc or a bound Method (different ABIs).
         Under promote the bound method is poly-signatured, so call it through
         the poly ABI and unbox the result back to the sp_int the Proc arm
         yields, keeping the ternary's two branches a single type. */
      int mabi_poly = g_promote_mode;
      const char *aty = mabi_poly ? "sp_RbVal" : "sp_int";
      /* A splat among the arguments makes the arg count dynamic: build the full
         (boxed) argument array and spread it, as the statically-typed Proc path
         does. The poly value may be a Proc, a Curry, or a bound Method, so the
         spread dispatches on the value's class (sp_poly_callable_spread): reading
         it as an sp_Proc made a Method call segfault (#3178, #4395). */
      {
        if (call_args_need_spread(nt, argv, argc)) {
          char kwp[24];
          int ta = emit_spread_args_kw(c, argv, argc, kwp, sizeof kwp);
          int tblk = nt_ref(nt, id, "block") >= 0 ? poly_call_blk_proc(c, id, -1) : -1;
          /* (a yielder's step of the spread values, as the hoisted arguments' below (yb): the spread holds the
             keywords as its last element where there are any, the Hash a yielder hands on) */
          char syelse[256];
          if (is_yield)
            snprintf(syelse, sizeof syelse, " : ((_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_YIELDER) ? "
                     "sp_yielder_yield_v(_t%d->len, _t%d->data) : %s)", t, t, ta, ta, yield_else + 3);
          const char *selse = is_yield ? syelse : yield_else;
          if (tblk >= 0)
            buf_printf(b, "sp_poly_callable_spread_blk(_t%d, sp_box_poly_array(_t%d), %s, _t%d)%s", t, ta, kwp, tblk, selse);
          else
            buf_printf(b, "sp_poly_callable_spread(_t%d, sp_box_poly_array(_t%d), %s)%s", t, ta, kwp, selse);
          return 1;
        }
      }
      /* Hoist every argument to a rooted temp and publish it (boxed) to the
         proc poly-arg side-channel, mirroring the general proc-call ABI. The
         callee may be a poly-signatured Proc whose params read from that
         side-channel (`cb.call(5)` where cb was read out of a container and its
         param unified to poly), so even an Integer arg must be published, not
         just left in the sp_int slot (#2883). A poly arg that is itself a
         side-effecting call is also evaluated exactly once this way (#2874).
         Promote hoists too: its arguments are mostly TY_POLY (the int
         widening), and the un-hoisted emission handed the raw sp_RbVal to the
         Proc arm's sp_int[16] slots -- the generated C did not compile -- while
         the absent publish left a poly-signatured Proc callee reading a stale
         side channel. The Method arm reads the same temps boxed, exactly as
         emit_poly_callable_prearm's PA_MARG does. */
      int *aptmp = argc ? sp_xcalloc(argc, sizeof(int)) : NULL;
      /* (each argument's kind as its temp holds it) */
      TyKind *aptys = argc ? sp_xcalloc(argc, sizeof(TyKind)) : NULL;
      if (aptmp && !aptys) { free(aptmp); aptmp = NULL; }
      Buf pubs; memset(&pubs, 0, sizeof pubs);
      /* `y.yield(...)` on a yielder read as a value: the one a Class value's
         Enumerator.new hands its block (an_pin_value_enum_yielders), or the
         static generator's read back out of an Array or `(x; y)`: the
         generator's step, ahead of the NoMethodError for any other value; its
         arguments boxed (yb) */
      int yv = is_yield;
      Buf yb; memset(&yb, 0, sizeof yb);
      if (yv) buf_printf(&yb, " : ((_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_YIELDER) ? sp_yielder_yield_v(%d, ", t, t, argc);
      if (yv && !aptmp) buf_puts(&yb, "NULL");
      if (yv && aptmp) buf_puts(&yb, "(sp_RbVal[]){");
      if (aptmp) {
        g_cgp.needs_proc_poly_argslot = 1;
        if (argc > SP_PROC_ARG_SLOTS) buf_printf(&pubs, "sp_proc_wide_open(%d), ", argc);
        for (int k = 0; k < argc; k++) {
          TyKind at = repr_as_ty(c, argv[k]);
          /* Reading a nullable number into a plain numeric temporary
             would coerce nil before the Proc or Method sees it. */
          int boxed_num = repr_nil_scalar(c, argv[k], at);
          if (boxed_num) at = TY_POLY;
          /* (an untyped empty `[]` is built as an Integer Array,
             emit_array_hash_literal_expr) */
          if (!ty_is_object(at) && !c_type_name(at) && nt_kind(nt, argv[k]) == NK_ArrayNode) at = TY_INT_ARRAY;
          aptys[k] = at;
          int storable = ty_is_object(at) || c_type_name(at) != NULL;
          aptmp[k] = ++g_tmp;
          /* the arg may spill setup into g_pre; emit into a private buffer
             first so it lands ahead of the temp declaration, not mid-line. */
          Buf inner = {0}, valb = {0};
          Buf *saved_pre = g_pre; g_pre = &inner;
          if (boxed_num) emit_boxed(c, argv[k], &valb);
          else emit_expr(c, argv[k], &valb);
          g_pre = saved_pre;
          if (inner.p) buf_puts(g_pre, inner.p);
          /* one the nil arm's head ran is its temp already, rooted ahead of the call */
          int held = storable && !boxed_num ? head_held_read(c, argv[k], valb.p) : -1;
          if (held >= 0) aptmp[k] = held;
          else {
            emit_indent(g_pre, g_indent);
            if (storable) emit_ctype(c, at, g_pre); else buf_puts(g_pre, "sp_int");
            buf_printf(g_pre, " _t%d = %s;\n", aptmp[k], valb.p ? valb.p : "0");
            if (at == TY_POLY) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT_RBVAL(_t%d);\n", aptmp[k]); }
            else if (proc_slot_is_ptr(at) || at == TY_PROC) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", aptmp[k]); }
          }
          int hold = proc_arg_box_hold(c, at, g_pre, g_indent);
          /* The publish belongs to THIS call, not to the statement above it:
             the side channel is one global array, and an argument that is
             itself a proc call writes it -- and its callee's prologue then
             clears it -- between a prelude publish and the call that reads it.
             `step.call(acc, fn.call(input))` lost acc that way, arriving nil
             (#4333). Collected here and emitted as a comma sequence
             immediately in front of the call, which is the shape
             emit_proc_call_args already uses for the same reason (#4059).
             The temps stay in the prelude: they are what the roots are on. */
          if (k < SP_PROC_ARG_SLOTS) buf_printf(&pubs, "_sp_proc_poly_args[%d] = ", k);
          else buf_printf(&pubs, "sp_proc_arg_set(%d, ", k);
          { char tn[24]; snprintf(tn, sizeof tn, "_t%d", aptmp[k]);
            if (storable) emit_proc_arg_boxed(c, at, tn, hold, &pubs); else buf_puts(&pubs, "sp_box_nil()");
            if (yv) {
              if (k) buf_puts(&yb, ", ");
              if (storable) emit_proc_arg_boxed(c, at, tn, hold, &yb); else buf_puts(&yb, "sp_box_nil()");
            } }
          buf_puts(&pubs, k < SP_PROC_ARG_SLOTS ? ", " : "), ");
          free(inner.p); free(valb.p);
        }
      }
      if (yv) {
        if (aptmp) buf_puts(&yb, "}");
        buf_printf(&yb, ") : %s)", yield_else + 3);   /* (the raise, and the parens it closes) */
      }
      const char *yelse = yv ? yb.p : yield_else;
      /* sp_poly_to_i for a bound Method's legacy slot, sp_poly_slot_i for
         the Proc's speculative one (see PA_SLOT) */
      const char *pc_conv = "sp_poly_to_i";
      #define EMIT_POLY_CALL_SLOT(k) do { \
        TyKind _at = aptys ? aptys[k] : repr_as_ty(c, argv[k]); \
        if (aptmp) { \
          if (_at == TY_POLY) buf_printf(b, "%s(_t%d)", pc_conv, aptmp[k]); \
          else if (proc_slot_is_ptr(_at) || _at == TY_PROC) buf_printf(b, "(sp_int)(uintptr_t)_t%d", aptmp[k]); \
          /* A value carried by the boxed side channel takes a placeholder in \
             the legacy sp_int slot: a Float does not fit the integer \
             register, and a struct-valued kind (Time, a Range, a Complex, a \
             Rational, a Class) does not convert to sp_int at all -- it \
             reached the slot verbatim and the C compiler refused the whole \
             program (#4804). The real value is published beside it. */ \
          else if (_at == TY_FLOAT || proc_slot_via_poly(c, _at)) buf_puts(b, "0"); \
          else buf_printf(b, "_t%d", aptmp[k]); \
        } \
        else emit_expr(c, argv[k], b); \
      } while (0)
      /* the promote Method arm takes the hoisted temp BOXED (its target is
         poly-signatured), the same shape as the prearm's PA_MARG */
      #define EMIT_POLY_CALL_MARG(k) do { \
        if (mabi_poly && aptmp) { \
          TyKind _at = aptys[k]; \
          if (_at == TY_POLY) buf_printf(b, "_t%d", aptmp[k]); \
          else { char _tn[24]; snprintf(_tn, sizeof _tn, "_t%d", aptmp[k]); \
                 emit_boxed_text(c, _at, _tn, b); } \
        } \
        else if (mabi_poly) emit_boxed(c, argv[k], b); \
        else if (aptmp && repr_as_ty(c, argv[k]) == TY_STRING) \
          buf_printf(b, one_face_is(aptmp[k], argv[k]) ? "(sp_int)(uintptr_t)_t%d" : "(sp_int)(uintptr_t)sp_strface_h_bytes(_t%d)", aptmp[k]); \
        else EMIT_POLY_CALL_SLOT(k); \
      } while (0)
      /* both arms yield a BOXED result now that the call types poly: the
         Method arm's legacy int ABI result boxes, the Proc arm reads the
         boxed return slot intact */
      /* The bound Method may wrap an instance method (self-ful C ABI:
         fn(self, args)) or a top-level def (self-less: fn(args)); the latter
         is created with a NULL self. Branch at run time so a top-level Method
         read out of a container is not invoked with a spurious leading self
         arg -- which would shift every real argument by one (#3231). */
      int tblk = nt_ref(nt, id, "block") >= 0 ? poly_call_blk_proc(c, id, -1) : -1;
      if (tblk >= 0) {
        emit_poly_callable_blk_call(c, t, argc, argv, aptmp, aptys, pubs.p, argc == 0 ? 0 :
                                    nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode ? 2 : 1, tblk, b);
        buf_puts(b, yelse);
        free(pubs.p); free(aptmp); free(aptys); free(yb.p);
        return 1;
      }
      if (pubs.p) { buf_puts(b, "("); buf_puts(b, pubs.p); }
      /* A Method whose target cannot read the argument class, or whose
         stamped per-position class differs, cannot be invoked through the
         cast below: its fn signature reads the arg registers as the wrong
         types (garbage or a crash). The bind sites stamp the target's class
         mask and arity, and a Method that does not match falls to the Proc
         arm's sp_poly_callable_call, which raises CRuby's NoMethodError.
         In promote mode every method is poly-signatured, so the flag is not
         consulted. */
      int method_ok = 1;
      char method_sig[8 * 64 + 1];
      method_sig[0] = 0;
      if (!mabi_poly) method_ok = call_arg_sig(c, argv, argc, method_sig, sizeof method_sig);
      /* The legacy box reads the Method's stamped Ruby return kind, so a
         typed-array adapter that answers an array/string is not mis-tagged as
         an Integer (#4395). */
      char boxopen[64];
      snprintf(boxopen, sizeof boxopen, "sp_bm_box_ret((sp_BoundMethod *)_t%d.v.p, ", t);
      if (mabi_poly)
        /* A NULL-fn Method (an unresolved class value) has no callable
           address, and a target whose signature is NOT the poly ABI (a
           Float parameter, a String return, a mismatched arity) would read
           the sp_RbVal registers as garbage: gate on the bind-time stamp so
           both fall to sp_poly_callable_call's NoMethodError instead. */
        buf_printf(b, "(_t%d.cls_id == SP_BUILTIN_METHOD && ((sp_BoundMethod *)_t%d.v.p)->fn"
                      " && sp_bm_poly_abi_ok((sp_BoundMethod *)_t%d.v.p, %d) ? (((sp_BoundMethod *)_t%d.v.p)->recv_bound ? ", t, t, t, argc, t);
      else {
        buf_printf(b, "(_t%d.cls_id == SP_BUILTIN_METHOD && ", t);
        if (method_ok) {
          emit_bm_legacy_ok(b, t, argc, method_sig);
          /* An Integer argument that may be nil is held boxed, and the slot
             has no nil: the cast handed the target 0. Its nil goes to the
             callable helper below, whose thunk reads the boxed argument. */
          for (int k = 0; aptmp && aptys && k < argc; k++)
            if (aptys[k] == TY_POLY && repr_as_ty(c, argv[k]) == TY_INT)
              buf_printf(b, " && _t%d.tag == SP_TAG_INT", aptmp[k]);
        }
        else buf_puts(b, "0");
        buf_printf(b, " ? (((sp_BoundMethod *)_t%d.v.p)->recv_bound ? ", t);
      }
      /* Two casts per receiver shape, as in emit_poly_callable_prearm --
         three passes in BOTH modes, keyed on the shared runtime ret kind:
         the nil (void) cast, the sp_int cast boxed by the stamped kind, and
         the sp_RbVal cast for a poly-returning target (a 16-byte struct
         return no sp_int cast can read). Only the ARGUMENT slots differ by
         mode (aty): promote's poly ABI still returns bool/Symbol/array/
         object kinds un-widened, and each takes its own cast. */
      /* self-ful arm: fn((void *)self, args...) */
      for (int pi = 0; pi < 3; pi++) {
        int pass = pi == 0 ? 2 : pi == 1 ? 0 : 1;   /* nil (void), int, poly */
        const char *rty = pass == 2 ? "void" : (pass == 0) ? "sp_int" : "sp_RbVal";
        const char *bo = (pass == 0) ? boxopen : "";
        if (pass != 1)
          buf_printf(b, pass == 2 ? "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret == SP_BM_RET_NIL ? (" : "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret != SP_BM_RET_POLY ? ", t);
        buf_printf(b, "%s((%s (*)(void *", bo, rty);
        for (int k = 0; k < argc; k++) buf_printf(b, ", %s", aty);
        buf_printf(b, "))(uintptr_t)((sp_BoundMethod *)_t%d.v.p)->fn)((void *)((sp_BoundMethod *)_t%d.v.p)->self", t, t);
        for (int k = 0; k < argc; k++) {
          buf_puts(b, ", ");
          EMIT_POLY_CALL_MARG(k);
        }
        buf_printf(b, ")%s", pass == 2 ? ", sp_box_nil())" : pass == 0 ? ")" : "");
        buf_puts(b, pass != 1 ? " : " : "))");
      }
      buf_puts(b, " : ");
      /* self-less arm: fn(args...) with no leading self */
      for (int pi = 0; pi < 3; pi++) {
        int pass = pi == 0 ? 2 : pi == 1 ? 0 : 1;   /* nil (void), int, poly */
        const char *rty = pass == 2 ? "void" : (pass == 0) ? "sp_int" : "sp_RbVal";
        const char *bo = (pass == 0) ? boxopen : "";
        if (pass != 1)
          buf_printf(b, pass == 2 ? "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret == SP_BM_RET_NIL ? (" : "(((sp_BoundMethod *)_t%d.v.p)->legacy_ret != SP_BM_RET_POLY ? ", t);
        buf_printf(b, "%s((%s (*)(", bo, rty);
        for (int k = 0; k < argc; k++) buf_printf(b, "%s%s", k ? ", " : "", aty);
        if (argc == 0) buf_puts(b, "void");
        buf_printf(b, "))(uintptr_t)((sp_BoundMethod *)_t%d.v.p)->fn)(", t);
        for (int k = 0; k < argc; k++) {
          if (k) buf_puts(b, ", ");
          EMIT_POLY_CALL_MARG(k);
        }
        buf_printf(b, ")%s", pass == 2 ? ", sp_box_nil())" : pass == 0 ? ")" : "");
        buf_puts(b, pass != 1 ? " : " : "))");
      }
      buf_puts(b, ")");
      /* the Proc publishes its result in _sp_proc_poly_ret (universal return
         ABI); evaluate for effect and read the boxed sp_RbVal intact, matching
         the Method branch's now-boxed result so the ternary's two arms are a
         single type. */
      /* through the callable helper, so a curried Proc in the slot takes its
         arguments instead of being read as an sp_Proc (#3885) */
      buf_printf(b, " : sp_poly_callable_call_kw(_t%d, %d, (sp_int[%d]){", t, argc, argc > 16 ? argc : 16);
      pc_conv = "sp_poly_slot_arg";
      for (int k = 0; k < argc; k++) {
        if (k) buf_puts(b, ", ");
        EMIT_POLY_CALL_SLOT(k);
      }
      if (argc == 0) buf_puts(b, "0");  /* C99: no empty initializer list */
      buf_printf(b, "}, %d))", argc == 0 ? 0 : nt_argv_kwh(nt, argv, argc) >= 0 ? 2 : 1);
      if (pubs.p) buf_puts(b, ")");
      buf_puts(b, yelse);
      free(pubs.p);
      #undef EMIT_POLY_CALL_MARG
      #undef EMIT_POLY_CALL_SLOT
      free(aptmp); free(aptys); free(yb.p);
      return 1;
    }
  }
  return 0;
}

/* a proc { } / lambda { } / Proc.new { } literal: a first-class Proc value */
int emit_call_proc_literal_arms(Compiler *c, int id, Buf *b, const NodeTable *nt) {
  /* proc {} / lambda {} / Proc.new {} literal -> a first-class Proc value.
     Guard with is_proc_literal so that any method call that returns TY_PROC
     and happens to have a block (e.g. wrap { }) is not mistaken for a literal. */
  if (repr_as_ty(c, id) == TY_PROC && nt_ref(nt, id, "block") >= 0) {
    int _pr_recv = nt_ref(nt, id, "receiver");
    const char *_pr_nm = nt_str(nt, id, "name");
    int is_literal = 0;
    if (_pr_recv < 0 && _pr_nm && is_proc_constructor(_pr_nm))
      is_literal = 1;
    if (!is_literal && _pr_recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, _pr_recv)) &&
        is_proc_new(nt_str(nt, _pr_recv, "name"), _pr_nm))
      is_literal = 1;
    if (is_literal) {
      /* proc(&x) / Proc.new(&x): the block is a forwarded proc, not a literal.
         Ruby returns that proc as-is (preserving its lambda? flag), so emit the
         forwarded expression directly rather than wrapping it in a fresh
         non-lambda proc. */
      int _blk = nt_call_block_arg(nt, id);
      if (_blk >= 0) {
        int _fwd = nt_ref(nt, _blk, "expression");
        /* forwarding the enclosing (inlined) method's block param
           (`Proc.new(&b)` inside `def make(&b)`): the real block is the
           one handed to the inline splice -- the literal, materialized
           there, or the proc the caller passed (forwarded_real_proc) --
           as the param's own name does not exist in the spliced context.
           None is CRuby's ArgumentError (`as_proc()` of
           `def as_proc(&b) = proc(&b)`) */
        int _fb = _fwd >= 0 ? resolve_forwarded_block(c, _blk) : _blk;
        if (_fb != _blk) {
          if (_fb >= 0) { emit_proc_literal(c, _fb, b); return 1; }
          const char *_rp = forwarded_real_proc(_blk, _fb);
          int tp = ++g_tmp;
          buf_printf(b, "({ sp_Proc *_t%d = %s; if (!_t%d)"
                        " sp_raise_cls(\"ArgumentError\", \"tried to create Proc object without a block\");"
                        " _t%d; })", tp, _rp ? _rp : "NULL", tp, tp);
          return 1;
        }
        if (_fwd >= 0 && repr_as_ty(c, _fwd) == TY_PROC) { emit_expr(c, _fwd, b); return 1; }
        /* a Method or a curry converts as `&m` does, to the lambda its
           to_proc answers (a fresh literal here yielded to no block: nil) */
        if (_fwd >= 0 && repr_as_ty(c, _fwd) == TY_METHOD) {
          buf_puts(b, "sp_method_to_proc("); emit_expr(c, _fwd, b); buf_puts(b, ")"); return 1;
        }
        if (_fwd >= 0 && repr_as_ty(c, _fwd) == TY_CURRY) {
          buf_puts(b, "sp_curry_to_proc("); emit_expr(c, _fwd, b); buf_puts(b, ")"); return 1;
        }
        /* a boxed one (the block argument's conversion, __blk_conv, of a
           value that may be no Proc): the Proc it holds, as it is, a
           Method's or a curry's Proc (sp_poly_to_proc), and nil's
           ArgumentError */
        if (_fwd >= 0 && repr_of(c, _fwd).kind == RK_BOXED) {
          int tp = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", tp); emit_boxed(c, _fwd, b);
          buf_printf(b, "; if (_t%d.tag == SP_TAG_NIL)"
                        " sp_raise_cls(\"ArgumentError\", \"tried to create Proc object without a block\");"
                        " sp_poly_to_proc(_t%d); })", tp, tp);
          return 1;
        }
        if (g_cg.yield.block_id >= 0) { emit_proc_literal(c, g_cg.yield.block_id, b); return 1; }
      }
      emit_proc_literal(c, id, b); return 1;
    }
  }
  return 0;
}

/* See codegen_internal.h. */
int emit_owner_class_test(Compiler *c, int recv, const char *name, int tv, int no_class_values, Buf *b) {
  int nl = cplan_send_split_owners(c, recv, name, NULL, 0), n = 0;
  const char **owners = nl ? sp_xmalloc(sizeof *owners * (size_t)nl) : NULL;
  if (nl && !owners) { fprintf(stderr, "spinel: out of memory\n"); exit(1); }
  if (nl) cplan_send_split_owners(c, recv, name, owners, nl);
  /* No class of the program is on the list: a program object is none of
     them and passes no test. No class whose boxed value carries a tag of its
     own (an Integer, a String) is: a value of a tag is none of them. Either
     skips the class name read (a call) for such values. */
  int nprog = 0, ntag = 0;
  for (int i = 0; i < nl; i++) {
    int s = builtin_core_class_slot(owners[i]);
    if (no_class_values && (s == CORE_MODULE || s == CORE_CLASS)) continue;
    nprog += comp_class_at_ruby_path(c, owners[i]) >= 0;
    ntag += builtin_boxed_by_tag(s);
  }
  /* a builtin class by its class id, which the value's class name comes
     with (sp_poly_class_name_id); a class of the program's under one by
     its name */
  int ti = 0, ts = 0;
  Buf names; memset(&names, 0, sizeof names);
  for (int i = 0; i < nl; i++) {
    int s = builtin_core_class_slot(owners[i]), bid = builtin_class_id(owners[i]);
    if (no_class_values && (s == CORE_MODULE || s == CORE_CLASS)) continue;
    if (b && !n) {
      ti = ++g_tmp; ts = ++g_tmp;
      if (!ntag || !nprog) buf_puts(b, "(");
      if (!ntag) buf_printf(b, "_t%d.tag == SP_TAG_OBJ && ", tv);
      if (!nprog && !ntag) buf_printf(b, "_t%d.cls_id < 0 && ", tv);
      else if (!nprog) buf_printf(b, "!(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id >= 0) && ", tv, tv);
      buf_printf(b, "({ int _t%d; const char *_t%d = sp_poly_class_name_id(_t%d, &_t%d); (void)_t%d; (0", ti, ts, tv, ti, ts);
    }
    if (b && bid) buf_printf(b, " || _t%d == %d", ti, bid);
    else if (b) buf_printf(&names, "%s\"%s\"", names.p ? ", " : "", owners[i]);
    n++;
  }
  free(owners);
  if (b && names.p) buf_printf(b, " || sp_str_in_list(_t%d, (const char *const[]){%s, NULL})", ts, names.p);
  if (b && n) buf_puts(b, !ntag || !nprog ? "); }))" : "); })");
  free(names.p);
  return n;
}

/* The class key of arm k of a send split's plan that the split's test takes
   (-1: none): a class of the program's, and a reopened builtin's unless the
   call is one the builtin's own emission answers (PPF_SURFACE). */
static int split_arm_key(Compiler *c, const PolyPlan *arms, int k, int surface) {
  int key = arms->arm[k].key;
  if (key < 0 || key >= c->nclasses) return -1;
  return surface && class_is_builtin_reopen(c, key) ? -1 : key;
}

int emit_send_blind(Compiler *c, int id, Buf *b) {
  if (nt_str(c->nt, id, "send_blind")) {
    const CallPlan plan = cplan_user(c, id);
    if ((plan.via == UC_SEND_BLIND && plan.mi >= 0 && c->scopes[plan.mi].class_id < 0) || plan.send_fallback >= 0)
      refuse_top_def_on_other_self(c, id, nt_str(c->nt, id, "name"));
    if (plan.via == UC_SEND_BLIND) { emit_method_call(c, id, b); return 1; }
    int smi = plan.send_fallback;
    if (smi >= 0) {
      int srcv = nt_ref(c->nt, id, "receiver");
      /* A boxed receiver answers by its class at run time: one whose class
         defines the name takes the dispatch, any other reaches the top-level
         def, Object's (the call is typed boxed for the two). The receiver
         runs once, into a temp both arms read, and the arguments that could
         run twice are run ahead of them. */
      if (g_arm.send_split != id && g_argov.n < MAX_ARG_OVERRIDE &&
          repr_of(c, id).kind == RK_BOXED) {
        int tv = ++g_tmp;
        tv = hold_operand_pre(c, srcv, TY_POLY, 1, tv, 1);
        int sac = 0; const int *sav = call_args(c->nt, id, &sac);
        int sv_argov = g_argov.n;
        view_bind_temp(srcv, tv);
        if (sav && sac > 0) emit_args_in_source_order(c, sav, sac, g_pre);
        /* The values the dispatch's arms take are the ones whose key (the
           switch's, emit_poly_plan_key) is an arm's: a program object by
           its class id, a value of a builtin the program reopens (`class
           Integer; def m`) by the class its key names, the reopening's or
           Numeric's. The test reads that key, so no value reaches the
           dispatch that no arm takes (a Rational beside a Numeric
           reopening), and none that one takes goes to the top-level def. */
        /* (with no class arm, no value takes it: the key is not read) */
        const PolyPlan arms = cplan_poly_arms(c, id);
        /* (a name the builtin emission of Object's surface answers, ahead of
           the dispatch, ignores a reopened builtin's method: that arm is no
           emission of the call, so its values stay where they went) */
        int surface = (arms.flags & PPF_SURFACE) != 0;
        int nkeys = 0;
        for (int k = 0; k < arms.n; k++) nkeys += split_arm_key(c, &arms, k, surface) >= 0;
        if (nkeys) {
          int kt = ++g_tmp;
          buf_printf(b, "((({ int _t%d = ", kt);
          emit_poly_plan_key(c, id, arms.flags & ~PPF_SEEN, tv, nt_str(c->nt, id, "name"), b);
          buf_printf(b, "; (0");
          for (int k = 0; k < arms.n; k++)
            if (split_arm_key(c, &arms, k, surface) >= 0)
              buf_printf(b, " || _t%d == %d", kt, arms.arm[k].key);
          buf_puts(b, "); })");
        }
        else buf_puts(b, "(((0)");
        /* a builtin value whose class below Object answers the name
           (Integer#to_s) takes the dispatch too: its method comes before
           the top-level def */
        /* ...and so does a class of the program under such a class
           (`class MyH < Hash` for `default`), by its name as the value's
           class name reads */
        { Buf lb; memset(&lb, 0, sizeof lb);
          if (emit_owner_class_test(c, srcv, nt_str(c->nt, id, "name"), tv, 0, &lb)) buf_printf(b, " || %s", lb.p);
          free(lb.p); }
        /* (a builtin's emitter may write its answer unboxed, sp_poly_to_s's
           String: boxed by its C type, as the other arm is) */
        /* Each arm keeps the setup its emitter writes (a hold of the
           receiver as a Hash for `default`) inside itself: hoisted ahead of
           the test, it ran, and raised, for a value of the other arm. */
        buf_puts(b, ") ? ({ ");
        int sv_split = view_push_arm(g_arm.pd_skip, g_arm.prbd_skip, g_arm.builtin_arm);
        g_arm.send_split = id;
        Buf dp = {0}, dv = {0};
        emit_split_pre(c, id, emit_expr, &dp, &dv);
        view_pop(c, sv_split);
        buf_printf(b, "%sSP_BI_BOX(%s); }) : ({ ", dp.p ? dp.p : "", dv.p ? dv.p : "0");
        free(dp.p); free(dv.p);
        Buf mp = {0}, mb = {0};
        emit_split_pre(c, id, emit_method_call, &mp, &mb);
        buf_puts(b, mp.p ? mp.p : "");
        emit_boxed_ret_call(c, &c->scopes[smi], mb.p ? mb.p : "0", b);
        free(mp.p); free(mb.p);
        buf_puts(b, "; }))");
        view_unbind(sv_argov);
        return 1;
      }
    }
  }

  return 0;
}
