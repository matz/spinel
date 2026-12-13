/* codegen_call_ctor.c -- the emission of `.new`: a native binding's
   constructor, Time's, a user class's dispatch arms and its block, Struct
   and Data, a class value's `new`, `super` in a `self.new`, the builtin
   exceptions and containers (emit_new_call_arms, emit_class_new_call).
   Moved from codegen_call.c unchanged. */

#include "codegen_internal.h"
#include "sp_strtab.h"
#include "order_plan.h"
#include "method_table_check.h"
#include "implicit_calls.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "repr.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "value_pos.h"
#include <ctype.h>

/* A native binding's :float, :bool or :string? argument from a value of any
   representation, as emit_ffi_num_arg converts an ffi_func's: a boxed value
   is converted and checked, nil raises the TypeError the other specs raise
   (a :string? takes it as NULL). A boxed value went in raw before and the C
   did not compile; a nil was a silent 0.0 or false (#9092). 0 for any other
   spec, which the caller emits as before. */
int emit_native_value_arg(Compiler *c, const char *spec, int node, Buf *b) {
  if (!spec) return 0;
  Repr ar = repr_of(c, node);
  TyKind at = ar.as_ty;
  if (sp_streq(spec, "float") || sp_streq(spec, "double")) {
    emit_ffi_num_arg(c, node, at, "double", 1, b);
    return 1;
  }
  if (sp_streq(spec, "bool")) {
    if (ar.kind != RK_BOXED && at != TY_NIL) return 0;
    emit_ffi_num_arg(c, node, at, "bool", 0, b);
    return 1;
  }
  if (sp_streq(spec, "string?")) {
    if (ar.kind == RK_BOXED) { buf_puts(b, "sp_poly_arg_str_or_null("); emit_expr(c, node, b); buf_puts(b, ")"); }
    else if (at == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, node, b); buf_puts(b, "), (const char *)NULL)"); }
    else emit_str_expr(c, node, b);
    return 1;
  }
  return 0;
}

/* A native declaration's argument spec is a contract: the C symbol takes that
   representation and nothing converts to it at the call. An argument whose
   static type cannot be the declared one puts a pointer in a scalar slot (or
   the reverse), which the C compiler then reports against the generated file
   -- a message about `sp_X_new` that says nothing the Ruby author can act on.
   Refuse it here instead, naming the position and both types. A poly, nil or
   unresolved argument is not settled and stays on the existing path. */
void native_arg_check(Compiler *c, int id, const char *what, NativeMethod *m,
                      int argc, const int *argv) {
  for (int ai = 0; ai < m->nargs && ai < argc; ai++) {
    const char *spec = m->args[ai];
    if (!spec || sp_streq(spec, "any") || sp_streq(spec, "ptr") ||
        sp_streq(spec, "pointer") || sp_streq(spec, "regexp") || sp_streq(spec, "text")) continue;
    TyKind want = ffi_spec_to_ty(spec);
    Repr gr = repr_of(c, argv[ai]);
    TyKind got = gr.as_ty;
    if (want == TY_UNKNOWN || gr.untyped || got == TY_POLY || got == TY_NIL) continue;
    /* a machine scalar needs a machine scalar, and a C string needs a string:
       everything else at this boundary is a pointer of some other shape */
    int want_scalar = (want == TY_INT || want == TY_FLOAT || want == TY_BOOL);
    int got_scalar = (got == TY_INT || got == TY_FLOAT || got == TY_BOOL ||
                      got == TY_SYMBOL || got == TY_BIGINT);
    int bad = (want_scalar && !got_scalar) ||
              (want == TY_STRING && !ty_is_string(got));
    /* a user object crosses this boundary only through the implicit
       conversion protocol, and only when its class really defines the
       conversion: the typed-slot emitters then call #to_str / #to_int
       directly, so the emitted C is well-typed. A class defining neither
       keeps the diagnostic below -- the class is settled here, so the call
       could only ever raise, and naming the position beats a run-time
       TypeError the author has to reach first. */
    if (bad && (want == TY_STRING || want == TY_INT) &&
        obj_conv_method(c, argv[ai], got, want == TY_STRING ? "to_str" : "to_int",
                        want, NULL) >= 0) bad = 0;
    if (!bad) continue;
    char msg[256];
    snprintf(msg, sizeof msg, "%s `%s` argument %d (declared :%s, given %s)",
             what, m->csym ? m->csym : "?", ai + 1, spec, ty_name(got));
    unsupported(c, id, msg);
  }
}

/* The tail a :rest binding takes after its fixed arguments: the count of the
   remaining arguments and a compound-literal array of them, boxed. */
void emit_native_rest_args(Compiler *c, const NativeMethod *m, int argc, const int *argv, Buf *b) {
  if (!m->rest) return;
  int n = argc > m->nargs ? argc - m->nargs : 0;
  buf_printf(b, ", %d, ", n);
  if (n == 0) { buf_puts(b, "NULL"); return; }
  buf_puts(b, "(sp_RbVal[]){");
  for (int a = m->nargs; a < argc; a++) {
    if (a > m->nargs) buf_puts(b, ", ");
    emit_boxed(c, argv[a], b);
  }
  buf_puts(b, "}");
}

/* native (C-backed) class constructor: call the declared C symbol with the
   assigned cls_id first (runtime cls_id == class index), then the args in
   their native representation. The returned pointer is GC-allocated by the
   package. Shared by every `.new` shape (ConstantRead, ConstantPath). */
/* a constructor whose object keeps the String it is
   handed (`native_share ... "keeps"`), when the rule shares the String the
   object keeps: its handle form, handed the handle of the variable the
   String is in, or with no argument making a String of its own. A String
   no variable holds (a literal, a call's answer) has no other name: the
   plain form's copy of it is what the program can see. 0 otherwise. */
/* A subclass's construction (#9269): the native class's constructor runs
   as its in-place twin (`_new` read `_init`) on this object, an expression
   of the subclass's type, which keeps the class it was given */
void emit_native_ctor_head(Compiler *c, const char *csym, int ci, Buf *b) {
  const char *nw = g_native_into ? strstr(csym, "_new") : NULL;
  if (!nw) { buf_printf(b, "%s(%d", csym, ci); return; }
  buf_printf(b, "%.*s_init%s((%s *)(%s), (%s)->cls_id", (int)(nw - csym), csym, nw + 4,
             c->classes[ci].c_struct, g_native_into, g_native_into);
}
static int emit_native_share_ctor(Compiler *c, int id, int ci, const NativeMethod *m, int argc, const int *argv,
                                  Buf *b) {
  /* (a super in a subclass's initialize, g_native_into: the instance's own
     holder tells whether the String it keeps is shared, a super statement's
     value being unrecorded, #9258) */
  Scope *ms = g_native_into && nt_kind(c->nt, id) == NK_SuperNode ? comp_scope_of(c, id) : NULL;
  (void)ms;
  if (!(m->share & NSH_KEEPS) || !m->share_csym || m->rest)
    return 0;
  Buf hb; memset(&hb, 0, sizeof hb);
  if (m->nargs > 0 && (argc < 1 || !emit_handle_var_ref(c, argv[0], &hb))) { free(hb.p); return 0; }
  emit_native_ctor_head(c, m->share_csym, ci, b);
  for (int ai = 0; ai < m->nargs && ai < argc; ai++) {
    buf_puts(b, ", ");
    if (ai == 0) buf_puts(b, hb.p);
    else if (ffi_spec_to_ty(m->args[ai]) == TY_STRING) emit_str_expr(c, argv[ai], b);
    else emit_expr(c, argv[ai], b);
  }
  free(hb.p);
  buf_puts(b, ")");
  return 1;
}
/* a method that keeps the String it is handed from then on
   (`native_share "string=", ... "keeps"`), where the rule shares the String
   the object keeps: its handle form, handed the String's handle as a
   member store hands it on (emit_strbuf_handle_of; the seal checks that
   route, SHFL_MEMBER). Its value is that handle (the handle form answers
   it) where the assignment is taken as one, else the String read out of it
   (native_assign_keeps, as an attribute assignment's value is its argument).
   0 otherwise. */
int emit_native_share_keeps(Compiler *c, int id, int recv, const NativeMethod *m, int argc, const int *argv, Buf *b) {
  if (m->kind != 0 || !(m->share & NSH_KEEPS) || !m->share_csym || m->rest || m->nargs != 1 ||
      argc != 1)
    return 0;
  int shr = native_assign_keeps(c, id) != NULL;
  Buf hb; memset(&hb, 0, sizeof hb);
  buf_printf(&hb, "%s(", m->share_csym);
  emit_expr(c, recv, &hb);
  buf_puts(&hb, ", ");
  emit_strbuf_handle_of(c, argv[0], &hb);
  buf_puts(&hb, ")");
  if (shr) emit_native_assign_read(c, id, hb.p, b);
  else buf_printf(b, "sp_strbuf_read(%s)", hb.p);
  free(hb.p);
  return 1;
}
int emit_native_ctor(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b) {
  if (ci < 0 || !c->classes[ci].is_native_class) return 0;
  TyKind natys[8];
  int nta = argc < 8 ? argc : 8;
  for (int a = 0; a < nta; a++) natys[a] = repr_as_ty(c, argv[a]);
  int nn = comp_native_method_find_typed(c, ci, "new", argc, 1, nta == argc ? natys : NULL);
  if (nn < 0) return 0;
  if (emit_native_splat_call(c, id, ci, "new", -1, argc, argv, b)) return 1;
  if (emit_native_count_mismatch(c, id, ci, "new", 1, -1, argc, argv, b)) return 1;
  NativeMethod *m = &c->native_methods[nn];
  native_arg_check(c, id, "native constructor", m, argc, argv);
  if (emit_native_share_ctor(c, id, ci, m, argc, argv, b)) return 1;
  emit_native_ctor_head(c, m->csym, ci, b);
  for (int ai = 0; ai < m->nargs && ai < argc; ai++) {
    buf_puts(b, ", ");
    TyKind aw = ffi_spec_to_ty(m->args[ai]);
    if (sp_streq(m->args[ai], "any")) emit_boxed(c, argv[ai], b);
    else if (sp_streq(m->args[ai], "text")) emit_to_s_expr(c, argv[ai], b);
    /* the typed-slot emitters carry the implicit conversion protocol
       (poly unboxing, #to_str / #to_int on a user object) */
    else if (emit_native_value_arg(c, m->args[ai], argv[ai], b)) ;
    else if (aw == TY_STRING) emit_str_expr(c, argv[ai], b);
    else if (aw == TY_INT) emit_int_expr(c, argv[ai], b);
    else emit_expr(c, argv[ai], b);
  }
  emit_native_rest_args(c, m, argc, argv, b);
  buf_puts(b, ")");
  (void)id;
  return 1;
}

/* Positional-arity bounds initialize initm accepts (the one a `new` runs,
   cplan_hook_target), for the `.new` arity check. Returns 1 and fills
   [*pmin,*pmax] only when the arity is a fixed positional window we can
   enforce: no `initialize` (initm -1: Object#initialize, arity 0), or an
   `initialize` with only required/optional positionals. Returns 0 --
   don't enforce -- when `initialize` has a rest (`*a`), any keyword params, a
   `**kwrest`, or `...` forwarding, since those accept variable/keyword arg
   counts that argc alone can't validate. */
static int class_new_pos_arity(Compiler *c, int initm, int *pmin, int *pmax) {
  if (initm < 0) { *pmin = 0; *pmax = 0; return 1; }
  int def = c->scopes[initm].def_node;
  if (def < 0) return 0;
  int pn = nt_ref(c->nt, def, "parameters");
  if (pn < 0) { *pmin = 0; *pmax = 0; return 1; }
  /* Any rest / keyword / kwrest / forwarding param makes the count variable. */
  if (nt_ref(c->nt, pn, "rest") >= 0 || nt_ref(c->nt, pn, "keyword_rest") >= 0)
    return 0;
  int kn = 0; nt_arr(c->nt, pn, "keywords", &kn);
  if (kn > 0) return 0;
  int rn = 0; nt_arr(c->nt, pn, "requireds", &rn);
  int on = 0; nt_arr(c->nt, pn, "optionals", &on);
  int postn = 0; nt_arr(c->nt, pn, "posts", &postn);
  *pmin = rn + postn;
  *pmax = rn + postn + on;
  return 1;
}
/* (codegen_internal.h) */
int class_new_arity_window(Compiler *c, int initm, int *pmin, int *pmax) {
  if (class_new_pos_arity(c, initm, pmin, pmax)) return 1;
  int def = c->scopes[initm].def_node;
  int pn = def >= 0 ? nt_ref(c->nt, def, "parameters") : -1;
  int rn = 0, on = 0, postn = 0;
  if (pn < 0) { *pmin = *pmax = 0; return 0; }
  nt_arr(c->nt, pn, "requireds", &rn);
  nt_arr(c->nt, pn, "optionals", &on);
  nt_arr(c->nt, pn, "posts", &postn);
  *pmin = rn + postn;
  *pmax = rn + postn + on;
  return 0;
}

/* Whether a seconds field may carry a fraction: a Float, a Rational, or a
   boxed value that may hold one (#2638). */
static int time_sec_fractional(Compiler *c, int node) {
  Repr r = repr_of(c, node);
  return r.as_ty == TY_RATIONAL || r.as_ty == TY_FLOAT || r.as_ty == TY_POLY;
}

/* A fractional seconds field as the whole seconds a civil constructor takes,
   with its nanoseconds stored in the int32_t temp _t<ts> (sp_time_sec_split_*). */
static void emit_time_sec_whole(Compiler *c, int node, int ts, Buf *b) {
  Repr r = repr_of(c, node);
  if (r.as_ty == TY_RATIONAL) { buf_puts(b, "sp_time_sec_split_r("); emit_expr(c, node, b); }
  else if (r.kind == RK_BOXED) { buf_puts(b, "sp_poly_time_sec_split("); emit_boxed(c, node, b); }
  else { buf_puts(b, "sp_time_sec_split_f("); emit_expr(c, node, b); }
  buf_printf(b, ", &_t%d)", ts);
}

/* Emit an unconditional ArgumentError raise into the prelude when `argc`
   positional args cannot satisfy initialize `initm` -- MRI raises at the
   `.new` site. Skips the check when the call carries a splat or a keyword hash
   (argc is not the true positional count), or when the arity is variable.
   Returns 1 if a raise was emitted (caller still emits the -- now dead --
   construction so the expression stays well-typed). */
/* Time.new(...) with a ZONE argument (the 7th positional, or `in:`): the civil
   fields are read in that zone. A name ("UTC"/"Z"), an offset string in any of
   CRuby's spellings, or an Integer offset -- resolved at run time so a variable
   works too (#3697); a zone known only at run time may also be a whole-second
   Float or Rational, or nil, which reads the fields in local time. The fields
   are evaluated first, in order, then the zone, as CRuby does. Emits a
   statement expression; `npos` positional fields. A nonzero `ts` is the
   temp the seconds field's fraction goes to (emit_time_sec_whole). */
static void emit_time_civil_zoned(Compiler *c, int *argv, int npos, int zone, int ts, Buf *b) {
  int tz = ++g_tmp, tu = ++g_tmp, tt = ++g_tmp, tl = ++g_tmp, tf = ++g_tmp;
  TyKind zt = repr_as_ty(c, zone);
  buf_printf(b, "({ int64_t _t%d[6];", tf);
  for (int i = 0; i < 6; i++) {
    buf_printf(b, " _t%d[%d] = ", tf, i);
    if (i < npos) {
      Repr fitr = repr_of(c, argv[i]);
      TyKind fit = fitr.as_ty;
      if (i == 5 && ts) emit_time_sec_whole(c, argv[i], ts, b);
      else if (fit == TY_STRING && i == 1) { buf_puts(b, "sp_time_month_arg("); emit_expr(c, argv[i], b); buf_puts(b, ")"); }
      else if (fit == TY_STRING) { buf_puts(b, "sp_time_str_field("); emit_expr(c, argv[i], b); buf_puts(b, ")"); }
      else if (fitr.kind == RK_BOXED || fit == TY_UNKNOWN) { buf_puts(b, "sp_poly_time_field("); emit_boxed(c, argv[i], b); buf_printf(b, ", %d)", i); }
      else emit_int_expr(c, argv[i], b);
    }
    else buf_puts(b, i == 1 || i == 2 ? "1" : "0");
    buf_puts(b, ";");
  }
  buf_printf(b, " int _t%d = 0, _t%d = 0; int64_t _t%d = ", tu, tl, tz);
  if (zt == TY_STRING) { buf_printf(b, "sp_time_zone_arg_off("); emit_expr(c, zone, b); buf_printf(b, ", &_t%d)", tu); }
  else if (zt == TY_INT) emit_int_expr(c, zone, b);
  else {
    int tb2 = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tb2); emit_boxed(c, zone, b);
    buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? (_t%d = 1, (int64_t)0) : sp_time_zone_val_off(_t%d, &_t%d); })",
               tb2, tl, tb2, tu);
  }
  buf_printf(b, "; SP_TIME_TMP(_t%d) = _t%d ? sp_time_new(_t%d[0], _t%d[1], _t%d[2], _t%d[3], _t%d[4], _t%d[5])"
                " : sp_time_new_off(_t%d[0], _t%d[1], _t%d[2], _t%d[3], _t%d[4], _t%d[5], _t%d ? 0 : _t%d);",
             tt, tl, tf, tf, tf, tf, tf, tf, tf, tf, tf, tf, tf, tf, tu, tz);
  buf_printf(b, " if (_t%d) { _t%d->is_utc = 1; _t%d->utc_off = 0; } _t%d; })", tu, tt, tt, tt);
}

/* The tail of Time.at(..., in: zone) and Time.now(in: zone): re-read the
   instant in temp _t<ts> in the zone the keyword names -- a name, an Integer
   offset or an offset string, whatever their types; nil keeps local time
   (#3696, #3698). Closes the statement expression the caller opened. */
void emit_time_in_zone(Compiler *c, int ts, int zone, Buf *b) {
  TyKind zt = repr_as_ty(c, zone);
  if (zt == TY_STRING) { buf_printf(b, " sp_time_in_zone_s(_t%d, ", ts); emit_expr(c, zone, b); buf_puts(b, "); })"); }
  else if (zt == TY_INT) { buf_printf(b, " sp_time_in_zone_i(_t%d, ", ts); emit_int_expr(c, zone, b); buf_puts(b, "); })"); }
  else {
    buf_printf(b, " sp_time_in_zone_v(_t%d, ", ts); emit_boxed(c, zone, b); buf_puts(b, ", 0); })");
  }
}

/* Civil-argument Time constructor forms, shared by `Time.new(...)` (via the
   generic constant-new path) and Time.local/mktime/utc/gm. Up to 6 civil
   fields with CRuby's defaults (month/day 1, rest 0); a 7th positional
   argument is the utc_offset for Time.new but the usec-of-second count for
   the named class methods. Returns 1 when it emitted. */
static int emit_time_civil_fields(Compiler *c, const int *argv, int argc, int is_utc, int is_new,
                                  int ts, Buf *b);
static int emit_time_civil_argv(Compiler *c, const int *argv, int argc, int is_utc, int is_new, Buf *b);
/* Is `kh` a keyword hash of Time.new's own keywords, `in:` and `precision:`
   alone, each a Symbol key? */
static int time_new_keywords(Compiler *c, int kh) {
  const NodeTable *nt = c->nt;
  int en = 0;
  if (kh < 0 || nt_kind(nt, kh) != NK_KeywordHashNode) return 0;
  const int *el = nt_arr(nt, kh, "elements", &en);
  for (int i = 0; i < en; i++) {
    int key = nt_kind(nt, el[i]) == NK_AssocNode ? nt_ref(nt, el[i], "key") : -1;
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn || (!sp_streq(kn, "in") && !sp_streq(kn, "precision"))) return 0;
  }
  return en > 0;
}
int emit_time_civil_ctor(Compiler *c, int id, int is_utc, int is_new, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc;
  const int *argv = call_args(nt, id, &argc);
  int kh = is_new && argc >= 1 && time_new_keywords(c, argv[argc - 1]) ? argv[argc - 1] : -1;
  int prec = kh >= 0 ? struct_kwarg_value(c, kh, "precision") : -1;
  int inv = kh >= 0 ? struct_kwarg_value(c, kh, "in") : -1;
  /* Time.new(in: zone) with no fields: the current instant in that zone, as
     Time.now(in: zone) reads it; a `precision:` beside it is evaluated and
     has no use */
  if (kh >= 0 && argc == 1) {
    int ts = ++g_tmp;
    buf_puts(b, "({ ");
    if (prec >= 0) { emit_expr_for_effect(c, prec, b); buf_puts(b, "; "); }
    buf_printf(b, "SP_TIME_TMP(_t%d) = sp_time_now();", ts);
    if (inv >= 0) emit_time_in_zone(c, ts, inv, b);
    else buf_printf(b, " _t%d; })", ts);
    return 1;
  }
  /* `precision:` reads only the string form's fraction: the civil form
     evaluates it and makes the time of the fields, as CRuby does. (A lone
     field that is, or may be, a String keeps the keyword.) */
  int npos = argc - 1;
  if (prec >= 0 && inv < 0 && npos >= 1 && npos <= 7 &&
      !(npos == 1 && (repr_as_ty(c, argv[0]) == TY_STRING || repr_of(c, argv[0]).kind == RK_BOXED ||
                      repr_as_ty(c, argv[0]) == TY_UNKNOWN))) {
    int tr = ++g_tmp;
    Buf fb = {0};
    if (!emit_time_civil_argv(c, argv, npos, is_utc, is_new, &fb)) { free(fb.p); return 0; }
    buf_printf(b, "({ SP_TIME_TMP(_t%d) = %s; ", tr, fb.p);
    free(fb.p);
    emit_expr_for_effect(c, prec, b);
    buf_printf(b, "; _t%d; })", tr);
    return 1;
  }
  return emit_time_civil_argv(c, argv, argc, is_utc, is_new, b);
}
static int emit_time_civil_argv(Compiler *c, const int *argv, int argc, int is_utc, int is_new, Buf *b) {
  const NodeTable *nt = c->nt;
  /* Time.new("YYYY-MM-DD HH:MM:SS[.frac][ zone]") string-parsing form */
  if (is_new && argc == 1 && repr_as_ty(c, argv[0]) == TY_STRING) {
    buf_puts(b, "sp_time_parse(");
    emit_expr(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* Time.new(str, in: zone): the keyword's zone reads a string that carries
     none; one the string carries wins, and the keyword is then evaluated but
     never converted, as CRuby has it */
  if (is_new && argc == 2 && repr_as_ty(c, argv[0]) == TY_STRING && nt_argv_kwh(nt, argv, argc) >= 0) {
    int inv = struct_kwarg_value(c, argv[1], "in");
    if (inv >= 0) {
      int tsv = ++g_tmp, tu = ++g_tmp, tl = ++g_tmp, tz = ++g_tmp, tk = ++g_tmp, th = ++g_tmp;
      TyKind zt = repr_as_ty(c, inv);
      buf_printf(b, "({ const char *_t%d = ", tsv); emit_expr(c, argv[0], b);
      if (zt == TY_STRING) { buf_printf(b, "; const char *_t%d = ", tk); emit_expr(c, inv, b); }
      else if (zt == TY_INT) { buf_printf(b, "; int64_t _t%d = ", tk); emit_int_expr(c, inv, b); }
      else { buf_printf(b, "; sp_RbVal _t%d = ", tk); emit_boxed(c, inv, b); }
      buf_printf(b, "; int _t%d = sp_time_str_has_zone(_t%d); int _t%d = 0, _t%d = 0; int64_t _t%d = 0;",
                 th, tsv, tu, tl, tz);
      buf_printf(b, " if (!_t%d) ", th);
      if (zt == TY_STRING) buf_printf(b, "_t%d = sp_time_zone_arg_off(_t%d, &_t%d);", tz, tk, tu);
      else if (zt == TY_INT) buf_printf(b, "_t%d = _t%d;", tz, tk);
      else buf_printf(b, "{ if (_t%d.tag == SP_TAG_NIL) _t%d = 1; else _t%d = sp_time_zone_val_off(_t%d, &_t%d); }",
                      tk, tl, tz, tk, tu);
      buf_printf(b, " sp_time_parse_in(_t%d, _t%d ? 0 : _t%d ? 1 : 2, _t%d); })", tsv, tl, tu, tz);
      return 1;
    }
  }
  /* ...and a boxed one that is a String when it runs (`Time.new(*fields)`
     with one field, Time.new_splat's arm): parsed as the string form, any
     other value read as the year */
  if (is_new && argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode && repr_of(c, argv[0]).kind == RK_BOXED) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_boxed(c, argv[0], b);
    buf_printf(b, "; sp_rbval_is_string(_t%d) ? sp_time_parse(sp_rbval_string_bytes(_t%d)) : sp_time_new(sp_poly_time_field(_t%d, 0), 1, 1, 0, 0, 0); })", tv, tv, tv);
    return 1;
  }
  /* a splat leaves the count, and so the form, to run time */
  if (!is_new && nt_argv_has_splat(nt, argv, argc) && !nt_argv_has_keywords(nt, argv, argc)) {
    int ta = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", ta, ta);
    for (int i = 0; i < argc; i++) {
      if (nt_kind(nt, argv[i]) == NK_SplatNode) {
        int so = nt_ref(nt, argv[i], "expression");
        buf_printf(b, " sp_PolyArray_append_all(_t%d, ", ta);
        emit_splat_operand_array(c, so >= 0 ? so : argv[i], b);
      }
      else {
        buf_printf(b, " sp_PolyArray_push(_t%d, ", ta);
        emit_boxed(c, argv[i], b);
      }
      buf_puts(b, ");");
    }
    buf_printf(b, " sp_time_civil_list(_t%d, %d); })", ta, is_utc ? 1 : 0);
    return 1;
  }
  /* the 10-argument reversed form (sec, min, hour, day, mon, year, wday,
     yday, isdst, tz) accepted by the named class methods */
  if (!is_new && argc == 10) {
    buf_printf(b, "sp_time_new%s(", is_utc ? "_utc" : "");
    for (int i = 5; i >= 0; i--) {
      emit_int_expr(c, argv[i], b);
      if (i) buf_puts(b, ", ");
    }
    buf_puts(b, ")");
    return 1;
  }
  if (argc < 1 || argc > 7) return 0;
  /* a fractional seconds field (a Float or a Rational): the constructor
     takes the whole seconds and the nanoseconds are set after it (#2638).
     For the named class methods only the six-field form, as a 7th argument
     is their usec. */
  int npos = is_new && argc >= 2 && nt_argv_kwh(nt, argv, argc) >= 0 ? argc - 1 : argc;
  if ((is_new ? npos >= 6 : argc == 6) && time_sec_fractional(c, argv[5])) {
    int ts = ++g_tmp;
    buf_printf(b, "({ int32_t _t%d = 0; SP_TIME_TMP(_t%da) = ", ts, ts);
    emit_time_civil_fields(c, argv, argc, is_utc, is_new, ts, b);
    buf_printf(b, "; _t%da->tv_nsec = _t%d; _t%da; })", ts, ts, ts);
    return 1;
  }
  return emit_time_civil_fields(c, argv, argc, is_utc, is_new, 0, b);
}

/* The civil constructor forms after the special ones of emit_time_civil_ctor:
   the in: keyword, a 7th positional zone or usec, and the plain fields. A
   nonzero `ts` takes the seconds field through emit_time_sec_whole. */
static int emit_time_civil_fields(Compiler *c, const int *argv, int argc, int is_utc, int is_new,
                                  int ts, Buf *b) {
  const NodeTable *nt = c->nt;
  /* Time.new(y[, mo[, d[, h[, mi[, s]]]]], in: <off>): the `in:` keyword is
     the utc_offset, same as the 7th positional (#2718). */
  if (is_new && argc >= 2 && argc <= 7 &&
      nt_argv_kwh(nt, argv, argc) >= 0) {
    int inv = struct_kwarg_value(c, argv[argc - 1], "in");
    if (inv >= 0) {
      int npos = argc - 1;
      /* any zone spelling, resolved at run time (#3697) */
      if (repr_as_ty(c, inv) != TY_INT) {
        emit_time_civil_zoned(c, (int *)argv, npos, inv, ts, b);
        return 1;
      }
      buf_puts(b, "sp_time_new_off(");
      for (int i = 0; i < 6; i++) {
        if (i) buf_puts(b, ", ");
        if (i < npos) {
          Repr fit_repr = repr_of(c, argv[i]);
          TyKind fit = fit_repr.as_ty;
          if (i == 5 && ts) emit_time_sec_whole(c, argv[i], ts, b);
          else if (fit == TY_STRING) { buf_puts(b, "sp_time_str_field("); emit_expr(c, argv[i], b); buf_puts(b, ")"); }
          else if (fit_repr.kind == RK_BOXED || fit == TY_UNKNOWN) { buf_puts(b, "sp_poly_time_field("); emit_boxed(c, argv[i], b); buf_printf(b, ", %d)", i); }
          else emit_int_expr(c, argv[i], b);
        }
        else buf_puts(b, i == 1 || i == 2 ? "1" : "0");   /* mo/d default 1; h/mi/s 0 */
      }
      buf_puts(b, ", ");
      emit_int_expr(c, inv, b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* the 7th positional is the zone: any spelling, resolved at run time (#3697) */
  if (argc == 7 && is_new && repr_as_ty(c, argv[6]) != TY_INT) {
    emit_time_civil_zoned(c, (int *)argv, 6, argv[6], ts, b);
    return 1;
  }
  if (argc == 7 && is_new) buf_puts(b, "sp_time_new_off(");
else if (argc == 7) {
    /* a Rational subsecond (usec) has no int64 slot; route it through the
       float helper via sp_rational_to_f (#3091) */
    Repr utr = repr_of(c, argv[6]);
    TyKind ut = utr.as_ty;
    /* a boxed one is any real number, read through the same float helper */
    buf_printf(b, "%s(sp_time_new%s(",
               (ut == TY_FLOAT || ut == TY_RATIONAL || utr.kind == RK_BOXED) ? "sp_time_with_usec_f" : "sp_time_with_usec",
               is_utc ? "_utc" : "");
  }
else buf_printf(b, "sp_time_new%s(", is_utc ? "_utc" : "");
  for (int i = 0; i < 6; i++) {
    if (i) buf_puts(b, ", ");
    if (i < argc) {
      /* a numeric-string civil field is coerced to its Integer value, as CRuby
         does (Time.utc("2020", "3", "4")); a poly field unboxes. (#2689) */
      Repr fr = repr_of(c, argv[i]);
      TyKind fit = fr.as_ty;
      /* the month field also takes an English month name (#3703) */
      if (i == 5 && ts) emit_time_sec_whole(c, argv[i], ts, b);
      else if (fit == TY_STRING && i == 1) { buf_puts(b, "sp_time_month_arg("); emit_expr(c, argv[i], b); buf_puts(b, ")"); }
      else if (fit == TY_STRING) { buf_puts(b, "sp_time_str_field("); emit_expr(c, argv[i], b); buf_puts(b, ")"); }
      else if (fr.kind == RK_BOXED || fit == TY_UNKNOWN) { buf_puts(b, "sp_poly_time_field("); emit_boxed(c, argv[i], b); buf_printf(b, ", %d)", i); }
      else if (fit == TY_NIL) buf_puts(b, (i == 1 || i == 2) ? "1" : "0");  /* a nil field is its default */
      else emit_int_expr(c, argv[i], b);
    }
    else buf_puts(b, (i == 1 || i == 2) ? "1" : "0");
  }
  if (argc == 7) {
    buf_puts(b, is_new ? ", " : "), ");
    if (repr_of(c, argv[6]).kind == RK_BOXED) {
      buf_puts(b, "sp_poly_to_f_with_rational("); emit_expr(c, argv[6], b); buf_puts(b, ")");
    }
    else if (repr_as_ty(c, argv[6]) == TY_RATIONAL) {
      buf_puts(b, "sp_rational_to_f("); emit_expr(c, argv[6], b); buf_puts(b, ")");
    }
    else emit_expr(c, argv[6], b);
  }
  buf_puts(b, ")");
  return 1;
}

static int emit_no_param_arity(Compiler *c, const int *argv, int argc, int always, Buf *b);
/* The ArgumentError a construction `new` (call id of class ci) raises
   for the count its initialize, as the plan binds it (cplan_hook_target),
   does not take: written into pre after the arguments run; 0 where none
   is raised. */
static int emit_new_arity_check(Compiler *c, int id, int ci, int argc, const int *argv, Buf *pre) {
  const NodeTable *nt = c->nt;
  MethodLookup iml = { .def_class = -1 };
  int initm = cplan_hook_target(c, id, ci, "initialize", &iml);
  /* (BasicObject's initialize, the plan's ML_NONE, takes no argument in any
     form: a splat's elements or keywords, counted as they run,
     emit_no_param_arity; the construction then passes it none. An answer
     the tables give unproved, as for a class whose constant also holds a
     value (MLW_HELD) or whose chain defines initialize where the record
     cannot place it (MLW_UNPLACED), checks nothing here) */
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) {
    if (iml.kind != ML_NONE) return 0;
    Buf ab; memset(&ab, 0, sizeof ab);
    int r = emit_no_param_arity(c, argv, argc, 0, &ab);
    if (!r) {
      free(ab.p);
      unsupported_feature(c, id, "construction with an anonymous splat outside a rest method");
    }
    if (ab.p) {
      emit_indent(pre, g_indent);
      buf_printf(pre, "%s;\n", ab.p);
    }
    free(ab.p);
    return r;
  }
  int lo, hi;
  if (!class_new_pos_arity(c, initm, &lo, &hi)) return 0;
  if (argc >= lo && argc <= hi) return 0;
  char am[128];
  arity_message(am, sizeof am, argc, lo, hi, NULL);
  /* CRuby runs the arguments before it counts them: `K.new(log(1), log(2))`
     into `initialize(a)` logs both, then raises. The raise sat ahead of
     them, so neither ran. */
  for (int a = 0; a < argc; a++) {
    Buf vb; memset(&vb, 0, sizeof vb);
    emit_expr(c, argv[a], &vb);
    emit_indent(pre, g_indent);
    buf_printf(pre, "(void)(%s);\n", vb.p ? vb.p : "0");
    free(vb.p);
  }
  emit_indent(pre, g_indent);
  buf_printf(pre, "sp_raise_cls(\"ArgumentError\", \"%s\");\n", am);
  return 1;
}

/* Does this initialize's parameter `idx` default to an expression that reads
   the object being constructed -- self, an ivar, or an implicit-self call the
   class answers? Such a default cannot be emitted at the call site: there is no
   instance there yet. (A reader asks the plan with no site: the default runs at
   every construction, the ones after an attr_reader of the name has run too.) */
int ctor_default_reads_self(Compiler *c, Scope *m, int node, int depth) {
  if (node < 0 || depth > 60) return 0;
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, node);
  if (k == NK_NONE) return 0;
  if (k == NK_SelfNode || k == NK_InstanceVariableReadNode) return 1;
  if (k == NK_CallNode && nt_ref(nt, node, "receiver") < 0 && m->class_id >= 0) {
    const char *cn = nt_str(nt, node, "name");
    if (cn && (call_target(c, node, m->class_id, cn, 0, NULL) >= 0 ||
               call_attr_target(c, -1, m->class_id, cn, CT_ATTR, NULL) ||
               builtin_instance_method_known(c->classes[m->class_id].name, cn))) return 1;
  }
  for (int i = 0, _nr = nt_num_refs(nt, node); i < _nr; i++)
    if (ctor_default_reads_self(c, m, nt_ref_at(nt, node, i), depth + 1)) return 1;
  for (int i = 0, _na = nt_num_arrs(nt, node); i < _na; i++) {
    int _an = 0; const int *_ids = nt_arr_at(nt, node, i, &_an);
    for (int j = 0; j < _an; j++)
      if (ctor_default_reads_self(c, m, _ids[j], depth + 1)) return 1;
  }
  return 0;
}

/* True when a `.new` supplying `argc` positional args leaves a parameter whose
   default reads the instance. Those constructions allocate first and run
   initialize with the fresh object in scope (emit_ctor_alloc_init). */
int ctor_needs_self_defaults(Compiler *c, int initm, int argc) {
  if (initm < 0) return 0;
  Scope *m = &c->scopes[initm];
  if (m->is_cmethod || m->class_id < 0 || m->yields) return 0;
  /* A keyword is left out by name, which a count cannot say: `new(**h)`,
     or `new(z: 1)` that raises for its unknown key, reached the default of
     `initialize(k1: @d)` all the same, rendered at the call site on the
     caller's self (at the top level, on none). */
  for (int i = 0; i < m->nparams; i++)
    if (m->pdefault[i] >= 0 &&
        (callee_param_is_declared_kwarg(c, m, m->pnames[i]) || arg_slot_for_param(c, m, i, argc) < 0) &&
        ctor_default_reads_self(c, m, m->pdefault[i], 0)) return 1;
  return 0;
}

/* One constructor argument of a `k.new(...)` dispatch arm, `val` its text.
   The arm spells each argument inline, so a default reading an earlier
   parameter (`initialize(t, k: t.size)`) emitted the callee's `lv_t` at the
   call site, where nothing declares it. With `pd_uid` set (the constructor
   has such a default) the value is bound to a local in `pdpre` and the
   parameter renamed to it, as a direct call does (#4431); the rename is
   registered after the binding, so only a later default reads it. */
void ctor_arm_arg(Compiler *c, Scope *is, int j, const char *val, int pd_uid,
                         Buf *pdpre, Buf *args) {
  const char *pn = is && is->pnames ? is->pnames[j] : NULL;
  LocalVar *pv = pn ? scope_local(is, pn) : NULL;
  if (!pd_uid || !pn || g_nren >= MAX_RENAME) {
    buf_puts(args, val);
    return;
  }
  TyKind pt = pv && pv->type != TY_UNKNOWN ? pv->type : TY_POLY;
  /* the parameter's own slot type (an oint slot included) */
  if (pv && pv->type != TY_UNKNOWN) emit_slot_ctype(c, pv, pdpre); else emit_ctype(c, pt, pdpre);
  buf_printf(pdpre, " lv__pd%d_%d = %s; ", pd_uid, j, val);
  if (needs_root(pt))
    buf_printf(pdpre, pt == TY_POLY ? "SP_GC_ROOT_RBVAL(lv__pd%d_%d); " : "SP_GC_ROOT(lv__pd%d_%d); ",
               pd_uid, j);
  buf_printf(args, "lv__pd%d_%d", pd_uid, j);
  /* a captured parameter is read by a later default through its cell */
  char pdn[48]; snprintf(pdn, sizeof pdn, "_pd%d_%d", pd_uid, j);
  emit_pd_cell_alias_into(c, pv, pdn, pdpre, 0);
  ren_push(pn, "_pd%d_%d", pd_uid, j);
}

/* Does an initialize take `argc` positional arguments? A required keyword
   cannot be given by a positional call. */
int ctor_arm_takes(Compiler *c, Scope *is, int argc) {
  int req = 0, tot = 0;
  for (int j = 0; j < is->nparams; j++) {
    if (j == is->rest_idx || j == is->kwrest_idx) continue;
    int dflt = is->pdefault && is->pdefault[j] >= 0;
    if (!is->pnames || !is->pnames[j]) return 0;
    if (callee_param_is_declared_kwarg(c, is, is->pnames[j])) {
      if (!dflt) return 0;
      continue;
    }
    tot++;
    if (!dflt) req++;
  }
  return argc >= req && (is->rest_idx >= 0 || argc <= tot);
}

/* Parameter j of initialize `is` in a positional `k.new(...)` arm, from the
   boxed argument temps `atmp` by the call's layout L (arg_layout over its
   plain positionals): an argument unboxed to the parameter's type, the rest
   packing what the layout leaves it into an array declared and rooted in
   `pdpre`, the arm's statement prefix, an empty Hash for a **kwrest no
   keyword reaches, a default for anything else. An arm that placed the
   arguments by its own index arithmetic had to be told apart for an
   initialize with a rest or an optional ahead of a required parameter. */
void emit_ctor_arm_param(Compiler *c, Scope *is, int j, const ArgLayout *L, const int *atmp,
                                Buf *pdpre, Buf *out) {
  LocalVar *pp = is->pnames && is->pnames[j] ? scope_local(is, is->pnames[j]) : NULL;
  Repr pslot = pp && pp->type != TY_UNKNOWN ? repr_of_slot(c, pp) : (Repr){ .as_ty = TY_POLY };
  TyKind pt = pslot.as_ty;
  int pt_h = pslot.handle;
  if (L->from[j] == ARG_REST) {
    int ra = ++g_tmp;
    buf_printf(pdpre, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", ra, ra);
    for (int a = j; a < L->rest_argc - is->npost_rest; a++)
      buf_printf(pdpre, "sp_PolyArray_push(_t%d, _t%d); ", ra, atmp[a]);
    char rt[24]; snprintf(rt, sizeof rt, "_t%d", ra);
    if (pt == TY_POLY) emit_boxed_text(c, TY_POLY_ARRAY, rt, out);
    else buf_puts(out, rt);
    return;
  }
  /* An empty **kwrest's Hash, and a default that builds a value, are new
     objects the constructor's allocation could free before initialize
     takes them: each is made into a rooted temp in pdpre, as the rest's
     Array is, and the argument reads the temp. */
  if (j == is->kwrest_idx) {
    int th = ++g_tmp;
    const char *hk = pt == TY_POLY_POLY_HASH ? "PolyPoly" : "SymPoly";
    buf_printf(pdpre, "sp_%sHash *_t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d); ", hk, th, hk, th);
    char ht[24]; snprintf(ht, sizeof ht, "_t%d", th);
    if (pt == TY_POLY) emit_boxed_text(c, TY_SYM_POLY_HASH, ht, out);
    else buf_puts(out, ht);
    return;
  }
  if (L->from[j] != ARG_NODE) {
    if (!is->pdefault || is->pdefault[j] < 0 || !subtree_may_allocate(c, is->pdefault[j]) ||
        !(ty_gc_rootable(c, pt) || pt == TY_POLY) || (pp && slot_is_oint(pp))) {
      emit_arg_or_default(c, is, j, -1, out);
      return;
    }
    Buf db; memset(&db, 0, sizeof db);
    emit_arg_or_default(c, is, j, -1, &db);
    int td = ++g_tmp;
    emit_ctype_h(c, pt, pt_h, pdpre);
    buf_printf(pdpre, " _t%d = %s; ", td, db.p ? db.p : "");
    emit_gc_root_tmp_h(c, pt, pt_h, td, pdpre);
    buf_puts(pdpre, " ");
    buf_printf(out, "_t%d", td);
    free(db.p);
    return;
  }
  char at[24]; snprintf(at, sizeof at, "_t%d", atmp[L->arg[j]]);
  if (pt == TY_POLY) buf_puts(out, at);
  /* a parameter slot that holds its nil takes the box with it */
  else if (oint_kind(pt) && pp && slot_is_oint(pp)) buf_printf(out, "%s(%s)", oint_unbox(pt), at);
  else emit_unbox_text_h(c, pt, pt_h, at, out);
}

/* The `**` rest of initialize `is` in an arm whose `argc` arguments are
   keywords named by the members of Data class d (data_new_kw_class): the
   Hash of those no keyword parameter takes, from the boxed temps `atmp`,
   made in `pdpre` as emit_ctor_arm_param makes the empty one. */
void emit_ctor_arm_data_kwrest(Compiler *c, const ClassInfo *d, Scope *is, int argc, const int *atmp,
                               Buf *pdpre, Buf *out) {
  const char *rn = is->pnames ? is->pnames[is->kwrest_idx] : NULL;
  LocalVar *pp = rn ? scope_local(is, rn) : NULL;
  TyKind pt = pp && pp->type != TY_UNKNOWN ? pp->type : TY_POLY;
  int any = pt == TY_POLY_POLY_HASH, th = ++g_tmp;
  const char *hk = any ? "PolyPoly" : "SymPoly";
  buf_printf(pdpre, "sp_%sHash *_t%d = sp_%sHash_new(); SP_GC_ROOT(_t%d); ", hk, th, hk, th);
  for (int a = 0; a < argc && a < d->nmembers; a++) {
    const char *mn = d->ivars[a] + 1;
    if (callee_param_is_declared_kwarg(c, is, mn)) continue;
    buf_printf(pdpre, any ? "sp_PolyPolyHash_set(_t%d, sp_box_sym((sp_sym)%d), _t%d); "
                          : "sp_SymPolyHash_set(_t%d, (sp_sym)%d, _t%d); ", th, comp_sym_intern(c, mn), atmp[a]);
  }
  char ht[24]; snprintf(ht, sizeof ht, "_t%d", th);
  if (pt == TY_POLY) emit_boxed_text(c, TY_SYM_POLY_HASH, ht, out);
  else buf_puts(out, ht);
}

/* Is some parameter of `is` concretely typed and its argument concretely
   typed otherwise? The unbox would read the argument's bits as the
   parameter's type: `initialize(a = 1, b = 2)` types `a` Int, so `k.new("x")`
   on it must not select this class. */
static int ctor_arm_incompat_as(Compiler *c, Scope *is, const ArgLayout *L, const int *argv, int upcast);
int ctor_arm_incompat(Compiler *c, Scope *is, const ArgLayout *L, const int *argv) {
  return ctor_arm_incompat_as(c, is, L, argv, 0);
}
/* upcast: an object of a subclass fits a parameter of its ancestor's class, as a layout from the call's own
   nodes passes it (the hoisted arms' unbox reads the boxed object by the parameter's exact class) */
static int ctor_arm_incompat_as(Compiler *c, Scope *is, const ArgLayout *L, const int *argv, int upcast) {
  for (int j = 0; is && argv && j < is->nparams; j++) {
    if (L->from[j] != ARG_NODE) continue;
    LocalVar *cp = is->pnames && is->pnames[j] ? scope_local(is, is->pnames[j]) : NULL;
    TyKind ptc = cp ? repr_of_slot(c, cp).as_ty : TY_POLY;
    TyKind atc = repr_as_ty(c, argv[L->arg[j]]);
    /* A nil fits a parameter whose slot holds a nil of its own: an Integer
       or Float the nil marking made an oint (RK_OPT; emit_ctor_arm_param
       unboxes the box with its nil), a String, Array or Hash whose NULL is
       its nil (RK_PTR), or an object the marking made nilable
       (obj_nilable: the calls on it test for nil; an unmarked one's
       methods would run on NULL). `self.new(nil)` in a class method and
       `self.class.new(nil, ...)` with subclasses dispatch here, and the
       class lost its arm to the NoMethodError default. */
    if (atc == TY_NIL && cp) {
      ReprKind pk = repr_of_slot(c, cp).kind;
      if (pk == RK_OPT || (pk == RK_PTR && (!ty_is_object(ptc) || cp->obj_nilable))) continue;
    }
    if (upcast && ty_is_object(ptc) && ty_is_object(atc) &&
        is_descendant(c, ty_object_class(atc), ty_object_class(ptc))) continue;
    if (!ty_is_untyped(ptc) && !ty_is_untyped(atc) && ptc != atc)
      return 1;
  }
  return 0;
}

/* The allocation half of emit_ctor_alloc_init: declares `_tN` holding the
   uninitialized object (rooted), built for the class value cls
   (emit_obj_alloc_expr), and answers N. */
int ctor_alloc_decl(Compiler *c, int cid, const char *rtid, Buf *b) {
  int is_val = comp_ty_value_obj(c, ty_object(cid));
  int t = ++g_tmp;
  buf_printf(b, "sp_%s %s_t%d = ", c->classes[cid].c_name, is_val ? "" : "*", t);
  emit_obj_alloc_expr(c, cid, rtid, b);
  buf_puts(b, "; ");
  if (!is_val) buf_printf(b, "SP_GC_ROOT(_t%d); ", t);
  return t;
}

/* The object in `_tN` as the pointer initialize initm takes, a string the
   caller frees. An INHERITED #initialize takes the defining class's pointer:
   without the cast the C compiler is handed a subclass pointer, which clang
   rejects outright (#3890). The struct layouts share their prefix, as every
   other inherited-call site here assumes. The defaults a construction leaves
   out read the object as that pointer too (g_ctor_self): they are typed in
   the defining class, and `kind: self.class` declared a temporary of its
   pointer type for the subclass's object. */
char *ctor_self_text(Compiler *c, int cid, int initm, int t) {
  int initcls = initm >= 0 ? c->scopes[initm].class_id : cid;
  Buf s; memset(&s, 0, sizeof s);
  if (initcls != cid && !comp_ty_value_obj(c, ty_object(cid)))
    buf_printf(&s, "((sp_%s *)_t%d)", c->classes[initcls].c_name, t);
  else
    buf_printf(&s, "_t%d", t);
  return s.p;
}

/* Is initialize `initm` a version entry no call reached (Scope.reachable)? It has no function of its own, and its C
   name is a reachable entry's of another count (mc_number_entry numbers the reachable ones): the arm of a Class-value
   `new` over every class of the program named it with its own arguments, and the C did not compile (`k.new(a, b)`
   beside a 4-argument construction of a class whose initialize has versions). */
static int ctor_entry_unreached(Compiler *c, int initm) {
  return initm >= 0 && c->scopes[initm].entry != ENTRY_NONE && !c->scopes[initm].reachable;
}
/* The initialize half: runs initialize initm on the object in `_tN`
   (ctor_self_text), `args` each led by ", "; none for initm -1, a site
   the plan answers no initialize of the program's at (BasicObject's runs). */
static void ctor_init_call(Compiler *c, int cid, int initm, int t, const char *args, Buf *b) {
  int is_val = comp_ty_value_obj(c, ty_object(cid));
  /* (an entry no call reached: the arm raises NotImplementedError saying so, where CRuby's versions might take the
     count, ctor_entry_unreached) */
  if (ctor_entry_unreached(c, initm)) {
    const char *cn = class_ruby_name(c, cid);
    char msg[400];
    snprintf(msg, sizeof msg, "new of %s, whose initialize has versions the run chooses among, with arguments no "
             "construction of it was seen with", cn ? cn : c->classes[cid].name);
    buf_puts(b, "sp_raise_cls(\"NotImplementedError\", \"");
    emit_c_escaped(b, msg);
    buf_puts(b, "\"); ");
    return;
  }
  char *self = ctor_self_text(c, cid, initm, t);
  if (initm >= 0) buf_printf(b, "%s(%s%s%s); ", mc_method(c, &c->scopes[initm]), is_val ? "&" : "", self, args);
  free(self);
  /* These paths bypass the constructor wrapper, which freezes a Data. */
  if (c->classes[cid].is_data) buf_printf(b, "sp_gc_freeze(_t%d); ", t);
}
/* Does construction id of class ci allocate the object and run initm on
   it itself (emit_ctor_alloc_init), as the plan answers (cplan_ctor_run:
   CTOR_ALLOC, or CTOR_BASIC for none), where for CTOR_NEW it calls the
   class's constructor sp_<ci>_new? */
int ctor_run_allocates(Compiler *c, int id, CtorRun run) {
  switch (run) {
  case CTOR_NEW:
    return 0;
  case CTOR_ALLOC:
  case CTOR_BASIC:
    return 1;
  case CTOR_REFUSE:
    unsupported_feature(c, id, "a construction of a class whose initialize takes optional parameters and is redefined "
                               "(a later `def initialize`), where the construction may run before or after the "
                               "redefinition: the constructor would run the last definition; give the definitions the "
                               "same parameters with no defaults");
  }
  return 1;
}

int ctor_site_allocates(Compiler *c, int id, int ci, int initm) {
  return ctor_run_allocates(c, id, cplan_ctor_run(c, id, ci, initm));
}

/* A construction of class ci at site id, its arguments argsn, that
   allocates (ctor_site_allocates) for the site's plan (CTOR_ALLOC for a
   different initialize of the program's, or CTOR_BASIC for none): the
   allocation and that initialize, into b (rtid: the class the object is
   built for); 0, with nothing spelled, where the constructor runs it
   (CTOR_NEW) */
int emit_ctor_site_alloc(Compiler *c, int id, int ci, int argsn, const char *rtid, Buf *b) {
  int initm = cplan_hook_target(c, id, ci, "initialize", NULL);
  if (!ctor_site_allocates(c, id, ci, initm)) return 0;
  if (initm < 0 && c->classes[ci].is_struct) {
    int argc = 0; const int *argv = call_args(c->nt, id, &argc);
    return emit_struct_new_call(c, id, ci, argc, argv, b);
  }
  if (initm < 0 && class_is_exc_subclass(c, ci)) {
    int argc = 0; const int *argv = call_args(c->nt, id, &argc);
    emit_exc_new_no_init(c, id, ci, argc, argv, b);
    return 1;
  }
  if (initm < 0 && argsn >= 0) {
    int argc = 0; const int *argv = nt_arr(c->nt, argsn, "arguments", &argc);
    if (argc > 0) {
      Buf apre = {0};
      CgPre sv_pre = cg_pre_enter(&apre, 0);
      emit_new_arity_check(c, id, ci, argc, argv, &apre);
      cg_pre_leave(sv_pre);
      if (apre.p && apre.len) {
        buf_printf(b, "({ %s", apre.p);
        emit_ctor_alloc_init(c, ci, initm, argsn, id, rtid, b);
        buf_puts(b, "; })");
        free(apre.p);
        return 1;
      }
      free(apre.p);
    }
  }
  emit_ctor_alloc_init(c, ci, initm, argsn, id, rtid, b);
  return 1;
}

/* The `case` of a `k.new(...)` dispatch arm for class `ci`: construct with
   `args` into `_t<rt2>`, boxed. `pre` (NULL for none) holds the arm's own
   bindings, which put the arm in a block. With `self_t` >= 0 the object was
   already allocated into `_t<self_t>` (a default reads it) and initialize
   initm runs on it. The object is built for the class value cls
   (emit_ctor_rt_arg). */
/* The nil bytes a Struct arm sets for the arguments it was given that turn
   out nil (`k.new("x", nil)`), statements on `_s` (emit_ctor_arm_case) */
void emit_ctor_arm_case(Compiler *c, int id, int ci, int initm, int rt2, int self_t, const char *pre,
                               const char *args, int given, const char *rtid, Buf *b) {
  const char *cn = c->classes[ci].c_name;
  /* A version the constructor does not run (ctor_site_allocates: the site's plan
     answers none, or another one) runs on the object allocated here, as
     emit_ctor_alloc_init runs it; a Struct's none is its members
     constructor (emit_struct_members_ctor_name). */
  int members = initm < 0 && c->classes[ci].is_struct;
  Buf apre; memset(&apre, 0, sizeof apre);
  if (self_t < 0 && !members && ctor_site_allocates(c, id, ci, initm)) {
    if (pre) buf_puts(&apre, pre);
    self_t = ctor_alloc_decl(c, ci, rtid, &apre);
    pre = apre.p;
  }
  Buf ctor; memset(&ctor, 0, sizeof ctor);
  if (members) emit_struct_members_ctor_name(c, ci, &ctor);
  else buf_printf(&ctor, "sp_%s_new", cn);
  /* (a site class's constructor takes the class first, and its
     initialize does not) */
  Buf ra; memset(&ra, 0, sizeof ra);
  const char *rl = emit_ctor_rt_arg(c, ci, rtid, &ra);
  if (args[0]) buf_printf(&ra, "%s%s", rl, args);
  const char *cargs = ra.p ? ra.p : "";
  /* a Struct built from `given` arguments: the members past them are nil,
     their nil bytes set as the direct `S.new` sets them (#9093) */
  Buf fills; memset(&fills, 0, sizeof fills);
  if (given >= 0 && self_t < 0 && !c->classes[ci].is_value_type) struct_nil_fill_stmts(c, ci, given, "_s->", &fills);
  if (g_arm_member_fills && g_arm_member_fills[0] && self_t < 0 && !c->classes[ci].is_value_type)
    buf_puts(&fills, g_arm_member_fills);
  if (fills.p) {
    buf_printf(b, "case %d: { %ssp_%s *_s = %s(%s); %s_t%d=sp_box_obj(_s,", ci, pre ? pre : "", cn, ctor.p, cargs, fills.p, rt2);
    arysub_box_id(c, ty_object(ci), b);
    buf_puts(b, "); } break;");
    free(fills.p); free(ctor.p); free(apre.p); free(ra.p);
    return;
  }
  buf_printf(b, "case %d: ", ci);
  if (pre) buf_printf(b, "{ %s", pre);
  Buf obj; memset(&obj, 0, sizeof obj);
  if (self_t >= 0) {
    Buf ia; memset(&ia, 0, sizeof ia);
    if (args[0]) buf_printf(&ia, ", %s", args);
    ctor_init_call(c, ci, initm, self_t, ia.p ? ia.p : "", b);
    free(ia.p);
    buf_printf(&obj, "_t%d", self_t);
  }
  else buf_printf(&obj, "%s(%s)", ctor.p, cargs);
  if (c->classes[ci].is_value_type) buf_printf(b, "_t%d=sp_box_vobj_%s(%s);", rt2, cn, obj.p);
  else {
    /* an Array subclass instance is boxed as its Array (arysub_box_id) */
    buf_printf(b, "_t%d=sp_box_obj(%s,", rt2, obj.p);
    arysub_box_id(c, ty_object(ci), b);
    buf_puts(b, ");");
  }
  buf_puts(b, pre ? " } break;" : " break;");
  free(obj.p); free(ctor.p); free(apre.p); free(ra.p);
}

/* `Klass.new(args)` where an omitted default reads the instance: allocate the
   object (no initialize), then run initialize with self bound to it, so the
   default sees the object CRuby would have evaluated it on. Answers the object
   (a pointer, or the struct itself for a value-type class). */
static void ctor_alloc_init(Compiler *c, int cid, int initm, int argsNode, const int *argv, int argc,
                            int call_id, const char *rtid, Buf *b);
int ctor_init_takes_block(Compiler *c, int initm);
void emit_ctor_alloc_init(Compiler *c, int cid, int initm, int argsNode, int call_id, const char *rtid, Buf *b) {
  ctor_alloc_init(c, cid, initm, argsNode, NULL, 0, call_id, rtid, b);
}

/* The same over the arguments `argv` (`raise Cls, msg` constructs with the
   message alone), for a construction with no block. */
void emit_ctor_alloc_init_argv(Compiler *c, int cid, int initm, const int *argv, int argc, int argsNode,
                               const char *rtid, Buf *b) {
  ctor_alloc_init(c, cid, initm, argsNode, argv, argc, -1, rtid, b);
}

static void ctor_alloc_init(Compiler *c, int cid, int initm, int argsNode, const int *argv, int argc,
                            int call_id, const char *rtid, Buf *b) {
  int is_val = comp_ty_value_obj(c, ty_object(cid));
  /* a yielding version has no function of its own: its proc-form clone
     runs it, on the site's proc or on none (yield then raises
     LocalJumpError), the arguments laid out for the clone */
  int pf = initm >= 0 && c->scopes[initm].yields ? scope_proc_form_of(c, initm) : -1;
  if (pf >= 0) initm = pf;
  buf_puts(b, "({ ");
  int t = ctor_alloc_decl(c, cid, rtid, b);
  char *selftxt = ctor_self_text(c, cid, initm, t);
  const char *sv_cs = g_ctor_self, *sv_csd = g_ctor_self_deref;
  g_ctor_self = selftxt;
  g_ctor_self_deref = is_val ? "." : "->";
  /* A default that has to hoist a statement (a rooted temp for an allocating
     expression) must hoist it INSIDE this statement expression: the enclosing
     prelude runs before the object exists. */
  Buf apre = {0}, args = {0};
  CgPre sv_pre = cg_pre_enter(&apre, 0);
  if (initm >= 0 && argv) emit_args_filled_argv(c, initm, argv, argc, argsNode, ", ", &args);
  else if (initm >= 0) emit_args_filled(c, initm, argsNode, ", ", &args);
  /* its `&blk`: the call's block, or none for a construction with no call
     of its own (`raise Cls, msg`) */
  if (initm >= 0 && call_id >= 0) emit_ctor_block_slot(c, call_id, initm, ", ", &args);
  else if (ctor_init_takes_block(c, initm)) buf_puts(&args, ", NULL");
  cg_pre_leave(sv_pre);
  buf_drain_to(&apre, b);
  ctor_init_call(c, cid, initm, t, args.p ? args.p : "", b);
  free(args.p);
  g_ctor_self = sv_cs; g_ctor_self_deref = sv_csd;
  free(selftxt);
  buf_printf(b, "_t%d; })", t);
}

/* The ivar, class variable or global slot a node is being written into, or
   TY_UNKNOWN. `@h = Hash.new(0)` pins the SLOT (its later `[]` uses decide the
   variant) while the Hash.new node itself has no receiver use and no value
   position of its own, so it stayed untyped and the constructor emitted the
   "no such method" refusal -- into an ivar whose C type was already the hash
   it refused to build (#4291). `@h ||= Hash.new(0)`, `@@h ||= ...` and
   `$h ||= ...` pin it the same way. */
static TyKind write_slot_ty_of(Compiler *c, int id, NodeKind kind) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, kind, w) {
    if (nt_ref(nt, w, "value") != id) continue;
    if (kind == NK_InstanceVariableWriteNode || kind == NK_InstanceVariableOrWriteNode) {
      Scope *ws = comp_scope_of(c, w);
      if (!ws || ws->class_id < 0) return TY_UNKNOWN;
    }
    HolderRef h;
    return holder_of_node(c, w, &h) ? h.r.as_ty : TY_UNKNOWN;
  }
  return TY_UNKNOWN;
}
static TyKind write_slot_ty(Compiler *c, int id) {
  static const NodeKind kinds[] = {
    NK_InstanceVariableWriteNode, NK_InstanceVariableOrWriteNode,
    NK_ClassVariableOrWriteNode, NK_GlobalVariableOrWriteNode };
  for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
    TyKind t = write_slot_ty_of(c, id, kinds[k]);
    if (t != TY_UNKNOWN) return t;
  }
  return TY_UNKNOWN;
}

/* ctor_needs_self_defaults for a construction over `argv`: a splat's count
   is the run time's, so any optional may be left to its default. A keyword
   hash does not supply a positional argument that would skip the default. */
int ctor_needs_self_defaults_argv(Compiler *c, int initm, const int *argv, int argc) {
  int pos_argc = argc - nt_argv_has_keywords(c->nt, argv, argc);
  return ctor_needs_self_defaults(c, initm, nt_argv_has_splat(c->nt, argv, argc) ? 0 : pos_argc);
}

/* Does any class have an attribute writer for `name` (`pos=` from
   `attr_accessor :pos`, a Struct member)? Writers are kept under the base
   name, which the arm's method and reader test does not ask. */
int attr_writer_named(Compiler *c, int id, int cls, const char *name) {
  char base[256];
  if (!setter_base_name(name, base, sizeof base)) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if ((cls < 0 || k == cls) && call_attr_target(c, id, k, base, CT_ATTR | CT_WRITER, NULL)) return 1;
  return 0;
}

/* A File::Stat rides in the same boxed handle as an IO (its mode "stat" or
   "lstat") and answers none of the IO methods: CRuby's NoMethodError. */
void emit_stat_handle_nomethod(int th, int tv, const char *name, Buf *b) {
  buf_printf(b, "if (_t%d->mode && (strcmp(_t%d->mode, \"stat\") == 0 || "
                "strcmp(_t%d->mode, \"lstat\") == 0)) sp_raise_poly_nomethod(\"%s\", _t%d); ",
             th, th, th, name, tv);
}
/* The reverse: File::Stat's own methods, which a File, a pipe or a standard
   stream does not have: CRuby's NoMethodError for any handle not a stat's. */
void emit_stat_handle_only(int th, const char *name, Buf *b) {
  buf_printf(b, "if (!(_t%d->mode && (strcmp(_t%d->mode, \"stat\") == 0 || "
                "strcmp(_t%d->mode, \"lstat\") == 0))) "
                "sp_raise_poly_nomethod(\"%s\", sp_box_obj(_t%d, SP_BUILTIN_IO)); ",
             th, th, th, name, th);
}

/* The descriptor controls a boxed IO answers, at CRuby's arities: pos= and
   flock one argument, sysseek and fcntl one or two, advise one to three. */
int boxed_desc_control_arity(const char *name, int argc) {
  if (sp_streq(name, "pos=") || sp_streq(name, "flock")) return argc == 1;
  if (sp_streq(name, "sysseek") || sp_streq(name, "fcntl")) return argc >= 1 && argc <= 2;
  if (sp_streq(name, "advise")) return argc >= 1 && argc <= 3;
  return 0;
}

/* A splat operand as a poly array: an Array kept, and anything else -- a
   boxed operand that is an Array only at run time, nil, a scalar -- spread
   by Ruby's rule (nil to [], any other value to [v]). */
/* `node` may also be an anonymous `*` itself (a SplatNode with no operand),
   which forwards the enclosing method's rest array. */
int splat_operand_ok(Compiler *c, int node) {
  if (nt_kind(c->nt, node) == NK_SplatNode) {
    Buf ab; memset(&ab, 0, sizeof ab);
    int ok = emit_anon_rest_ref(c, node, &ab);
    free(ab.p);
    return ok;
  }
  TyKind t = repr_as_ty(c, node);
  /* an empty `[]` carries no element type and stays untyped; emit_boxed
     gives it the poly form, as the method binders' splat takes it */
  int n = 0;
  if (t == TY_UNKNOWN && nt_kind(c->nt, node) == NK_ArrayNode) {
    nt_arr(c->nt, node, "elements", &n);
    if (n == 0) return 1;
  }
  return ty_is_array(t) || t == TY_POLY || splat_operand_is_scalar(t);
}
void emit_splat_operand_array(Compiler *c, int node, Buf *b) {
  if (nt_kind(c->nt, node) == NK_SplatNode && emit_anon_rest_ref(c, node, b)) return;
  int spread = !ty_is_array(repr_as_ty(c, node));
  buf_puts(b, spread ? "sp_poly_to_poly_array(sp_splat_to_array(" : "sp_poly_to_poly_array(");
  emit_boxed(c, node, b);
  buf_puts(b, spread ? "))" : ")");
}
void emit_one_arg(Compiler *c, int arg, int boxed, Buf *b) {
  if (nt_kind(c->nt, arg) != NK_SplatNode) { if (boxed) emit_boxed(c, arg, b); else emit_expr(c, arg, b); return; }
  int so = nt_ref(c->nt, arg, "expression"), t = ++g_tmp;
  char el[40]; snprintf(el, sizeof el, "_t%d->data[0]", t);
  buf_printf(b, "({ sp_PolyArray *_t%d = ", t);
  emit_splat_operand_array(c, so >= 0 ? so : arg, b);
  buf_printf(b, "; sp_arity_check(_t%d->len, 1, 1, NULL); ", t);
  if (boxed) buf_puts(b, el); else emit_unbox_text(c, repr_as_ty(c, arg), el, b);
  buf_puts(b, "; })");
}

/* Can a boxed IO's printf gather its arguments into one list? Not past a
   `**` argument, several forms of which have no boxed value (an anonymous
   `**`, `**nil`, a String-keyed merge), nor past a splat with no array form;
   those calls keep the general dispatch, which never emits them. */
int boxed_printf_list_ok(Compiler *c, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  for (int k = 0; k < argc; k++) {
    if (nt_kind(nt, argv[k]) == NK_KeywordHashNode) {
      int ne = 0; const int *el = nt_arr(nt, argv[k], "elements", &ne);
      for (int e = 0; e < ne; e++)
        if (nt_kind(nt, el[e]) == NK_AssocSplatNode) return 0;
    }
    if (nt_kind(nt, argv[k]) == NK_SplatNode) {
      int so = nt_ref(nt, argv[k], "expression");
      if (!splat_operand_ok(c, so >= 0 ? so : argv[k])) return 0;
    }
  }
  return 1;
}

/* A Data's member names as a C array, for sp_data_new_check. */
static void emit_data_members(ClassInfo *cls, Buf *b) {
  buf_puts(b, "(const char *const[]){");
  for (int a = 0; a < cls->nmembers; a++) buf_printf(b, "%s\"%s\"", a ? ", " : "", cls->ivars[a] + 1);
  if (cls->nmembers == 0) buf_puts(b, "\"\"");
  buf_puts(b, "}");
}
/* `X.new(*arr)` on a Struct or Data class: the array spread across the
   members at run time. Data requires an exact count; Struct nil-fills a short
   array and rejects a long one (#2971); a keyword_init Struct takes no
   positionals at all. */
static void emit_struct_spread_new(Compiler *c, ClassInfo *cls, const char *arr, int kw_init, Buf *b) {
  int tsa = ++g_tmp, tln = ++g_tmp;
  buf_printf(b, "({ sp_PolyArray *_t%d = %s", tsa, arr);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_int _t%d = sp_PolyArray_length(_t%d);", tsa, tln, tsa);
  if (kw_init) {
    char gv[32]; snprintf(gv, sizeof gv, "_t%d", tln);
    buf_puts(b, " ");
    emit_arity_check(b, gv, 0, 0, NULL);
    buf_puts(b, ";");
  }
  else if (cls->is_data) {
    buf_printf(b, " if (_t%d != %d) sp_data_new_check(_t%d, sp_box_nil(), ", tln, cls->nmembers, tln);
    emit_data_members(cls, b);
    buf_printf(b, ", %d);", cls->nmembers);
  }
  else
    buf_printf(b, " if (_t%d > %d) sp_raise_cls(\"ArgumentError\", (&(\"\\xff\" \"struct size differs\")[1]));", tln, cls->nmembers);
  int ci = (int)(cls - c->classes), has_nil = 0;
  for (int a = 0; a < cls->nmembers; a++)
    if (oint_kind(cls->ivar_types[a]) && ivar_has_nilbit(c, ci, a)) { has_nil = 1; break; }
  int ts = has_nil ? ++g_tmp : -1;
  if (has_nil) buf_printf(b, " sp_%s *_t%d = ", cls->c_name, ts);
  else buf_puts(b, " ");
  emit_struct_members_ctor_name(c, ci, b);
  buf_puts(b, "(");
  for (int a = 0; a < cls->nmembers; a++) {
    if (a) buf_puts(b, ", ");
    char elem[96];
    snprintf(elem, sizeof elem, "(%d < _t%d ? sp_PolyArray_get(_t%d, %d) : sp_box_nil())", a, tln, tsa, a);
    TyKind ivt = cls->ivar_types[a];
    if (ivt == TY_POLY) buf_puts(b, elem);
    else if (oint_kind(ivt) && ivar_has_nilbit(c, ci, a)) buf_printf(b, "%s(%s).v", oint_unbox(ivt), elem);
    else emit_unbox_text_h(c, ivt, repr_ivar_is_handle(ivt), elem, b);
  }
  if (has_nil) {
    char pfx[40]; snprintf(pfx, sizeof pfx, "_t%d->", ts);
    buf_puts(b, "); ");
    for (int a = 0; a < cls->nmembers; a++) {
      if (!oint_kind(cls->ivar_types[a]) || !ivar_has_nilbit(c, ci, a)) continue;
      char bs[200]; ivar_nilbit_set(c, ci, a, pfx, bs, sizeof bs);
      buf_printf(b, "if (%d >= _t%d || sp_PolyArray_get(_t%d, %d).tag == SP_TAG_NIL) %s; ", a, tln, tsa, a, bs);
    }
    buf_printf(b, "_t%d; })", ts);
  }
  else buf_puts(b, "); })");
}
static void emit_struct_splat_new(Compiler *c, ClassInfo *cls, int psplat, int kw_init, Buf *b) {
  Buf ab; memset(&ab, 0, sizeof ab);
  emit_splat_operand_array(c, psplat, &ab);
  emit_struct_spread_new(c, cls, ab.p ? ab.p : "sp_PolyArray_new()", kw_init, b);
  free(ab.p);
}
/* The elements of a `*[a, b]` operand written as an Array literal with no
   splat of its own, which spread as those arguments would: their count, or
   -1 for any other operand. An empty literal has no element type to take an
   array form from. */
static int splat_literal_elements(const NodeTable *nt, int op, const int **els) {
  if (op < 0 || nt_kind(nt, op) != NK_ArrayNode) return -1;
  int n = 0; const int *el = nt_arr(nt, op, "elements", &n);
  for (int e = 0; e < n; e++)
    if (nt_kind(nt, el[e]) == NK_SplatNode) return -1;
  if (els) *els = el;
  return n;
}
/* Keywords, in rooted temp `kt`, a Data is given beside a `*` whose
   elements are gathered in array temp `ta`: judged as CRuby judges them
   once the count is known (sp_data_new_check) -- beside positionals, or by
   name -- and, holding a key, the members in their order, as though
   written positionally. */
int emit_struct_kw_hash(Compiler *c, int kwh);
static void emit_data_spread_kw(ClassInfo *cls, int ta, int kt, Buf *ab) {
  buf_printf(ab, " if (sp_poly_length(_t%d) > 0) { sp_data_new_check(_t%d->len, _t%d, ", kt, ta, kt);
  emit_data_members(cls, ab);
  buf_printf(ab, ", %d);", cls->nmembers);
  for (int m = 0; m < cls->nmembers; m++)
    buf_printf(ab, " sp_PolyArray_push(_t%d, sp_kw_member_val(_t%d, \"%s\"));", ta, kt, cls->ivars[m] + 1);
  buf_puts(ab, " }");
}
/* Keywords, in rooted temp `kt`, a Struct taking them (keyword_init: true,
   or unspecified) is given beside a `*` whose elements are gathered in array
   temp `ta`: whether they are keywords is the run time's, as the count is.
   CRuby takes a call of keywords alone as keywords, so with no positional
   they bind the members by name, checked as it checks them
   (sp_kw_splat_check), pushed in the members' order as though written
   positionally: `S.new(*[], k1: 1)` is `S.new(k1: 1)`, where it was given 1.
   Beside a positional a keyword_init Struct is given one more argument, and
   any other takes them as its next member, a Hash. A keyword_init Struct
   given positionals alone is given too many. */
static void emit_struct_spread_kw(ClassInfo *cls, int kw_init, int ta, int kt, Buf *ab) {
  buf_printf(ab, " if (sp_poly_length(_t%d) > 0) { if (_t%d->len == 0) { _t%d = sp_kw_splat_check(_t%d, ",
             kt, ta, kt, kt);
  emit_data_members(cls, ab);
  buf_printf(ab, ", %d, NULL, 0);", cls->nmembers);
  for (int m = 0; m < cls->nmembers; m++)
    buf_printf(ab, " sp_PolyArray_push(_t%d, sp_kw_member_val(_t%d, \"%s\"));", ta, kt, cls->ivars[m] + 1);
  if (kw_init) buf_printf(ab, " }\nelse sp_raise_arity(_t%d->len + 1, 0, 0, NULL); }", ta);
  else buf_printf(ab, " }\nelse sp_PolyArray_push(_t%d, _t%d); }", ta, kt);
  if (kw_init) buf_printf(ab, "\nelse sp_arity_check(_t%d->len, 0, 0, NULL);", ta);
}
/* `X.new(0, *rest)` / `X.new(*mid, last)`: positionals beside a splat. The
   count is still only known at run time, so gather every argument into one
   array in order and spread that, as a sole splat does. Returns 0 (emitting
   nothing) when a splat operand has no array form. */
static int emit_struct_mixed_splat_new(Compiler *c, ClassInfo *cls, const int *argv, int argc,
                                       int kw_init, Buf *b) {
  const NodeTable *nt = c->nt;
  for (int a = 0; a < argc; a++) {
    if (nt_kind(nt, argv[a]) != NK_SplatNode) continue;
    int op = nt_ref(nt, argv[a], "expression");
    if (cls->is_data && splat_literal_elements(nt, op, NULL) >= 0) continue;
    if (!splat_operand_ok(c, op >= 0 ? op : argv[a])) return 0;
  }
  /* Each argument goes into the array as its own statement ahead of the
     call, in source order: a value that hoists statements of its own (a
     keyword hash that merges a repeated key) then still runs after the
     arguments before it. */
  int ta = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);\n", ta, ta);
  for (int a = 0; a < argc; a++) {
    Buf ab; memset(&ab, 0, sizeof ab);
    if (nt_kind(nt, argv[a]) == NK_SplatNode) {
      int op = nt_ref(nt, argv[a], "expression");
      const int *lel = NULL;
      int nl = cls->is_data ? splat_literal_elements(nt, op, &lel) : -1;
      for (int e = 0; e < nl; e++) {
        Buf eb; memset(&eb, 0, sizeof eb);
        emit_boxed(c, lel[e], &eb);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_PolyArray_push(_t%d, %s);\n", ta, eb.p ? eb.p : "sp_box_nil()");
        free(eb.p);
      }
      if (nl < 0) {
        buf_printf(&ab, "sp_PolyArray_append_all(_t%d, ", ta);
        emit_splat_operand_array(c, op >= 0 ? op : argv[a], &ab);
        buf_puts(&ab, ");");
      }
    }
    else if (nt_kind(nt, argv[a]) == NK_KeywordHashNode && cls->is_data) {
      /* keywords a Data is given beside a `*`, merged in source order into
         one hash that takes any key (emit_struct_kw_hash), are judged as
         CRuby judges them once the count is known: beside positionals, or
         by name */
      emit_data_spread_kw(cls, ta, emit_struct_kw_hash(c, argv[a]), &ab);
    }
    else if (nt_kind(nt, argv[a]) == NK_KeywordHashNode && cls->kw_init != -1) {
      /* keywords a Struct taking them is given beside a `*`, merged in
         source order into one hash that takes any key, bind by name when
         the `*` leaves no positional (emit_struct_spread_kw) */
      emit_struct_spread_kw(cls, kw_init, ta, emit_struct_kw_hash(c, argv[a]), &ab);
      kw_init = 0;   /* judged there */
    }
    else if (nt_kind(nt, argv[a]) == NK_KeywordHashNode && kwh_only_spreads(nt, argv[a])) {
      /* `**` spreads alone are no argument when they are empty:
         `S.new(*[1], **{})` is `S.new(1)`, and holding a key they are one
         more member, or one more argument a keyword_init Struct counts. */
      Buf kb; memset(&kb, 0, sizeof kb);
      if (emit_kwh_spread_arg(c, argv[a], &kb)) {
        int kt = ++g_tmp;
        buf_printf(&ab, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);"
                        " if (sp_poly_length(_t%d) > 0) sp_PolyArray_push(_t%d, _t%d);",
                   kt, kb.p ? kb.p : "sp_box_nil()", kt, kt, ta, kt);
      }
      free(kb.p);
    }
    else {
      Buf eb; memset(&eb, 0, sizeof eb);
      emit_boxed(c, argv[a], &eb);
      buf_printf(&ab, "sp_PolyArray_push(_t%d, %s);", ta, eb.p ? eb.p : "sp_box_nil()");
      free(eb.p);
    }
    if (ab.p && ab.p[0]) {
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "%s\n", ab.p);
    }
    free(ab.p);
  }
  char arr[32]; snprintf(arr, sizeof arr, "_t%d", ta);
  emit_struct_spread_new(c, cls, arr, kw_init, b);
  return 1;
}

/* Can `initialize` (scope initm) take this call: the positional count within
   its required..required+optional range (or any, with a rest), every literal
   keyword one it names (or a **rest), and every required keyword supplied
   (or a **splat that might supply it)? Read off the def's own parameter
   lists, which say which of pnames are keywords. A `*splat` has a run-time
   length: the positionals beside it only bound the count from above, and the
   layout checks the rest when the call runs. */
int init_accepts_kw_call(Compiler *c, int initm, const int *argv, int argc) {
  const NodeTable *nt = c->nt;
  Scope *sc = &c->scopes[initm];
  int pn = sc->def_node >= 0 ? nt_ref(nt, sc->def_node, "parameters") : -1;
  int nreq = 0, nopt = 0, npost = 0, nkw = 0;
  const int *kws = NULL;
  int has_rest = 0, has_kwrest = 0;
  if (pn >= 0) {
    nt_arr(nt, pn, "requireds", &nreq);
    nt_arr(nt, pn, "optionals", &nopt);
    nt_arr(nt, pn, "posts", &npost);
    kws = nt_arr(nt, pn, "keywords", &nkw);
    has_rest = nt_ref(nt, pn, "rest") >= 0;
    has_kwrest = nt_ref(nt, pn, "keyword_rest") >= 0;
  }
  int npos = 0, kwsplat = 0, kwh = -1, psplat = 0;
  for (int a = 0; a < argc; a++) {
    NodeKind k = nt_kind(nt, argv[a]);
    if (k == NK_KeywordHashNode) kwh = argv[a];
    else if (k == NK_BlockArgumentNode) continue;
    else if (k == NK_SplatNode) psplat = 1;
    else npos++;
  }
  /* No keywords taken: literal keywords are one more positional, a Hash */
  if (kwh >= 0 && nkw == 0 && !has_kwrest) {
    int ne0 = 0; const int *els0 = nt_arr(nt, kwh, "elements", &ne0);
    int lit = ne0 > 0;
    for (int e = 0; e < ne0 && lit; e++) lit = nt_kind(nt, els0[e]) != NK_AssocSplatNode;
    if (lit) {
      npos++;
      if (!psplat && npos < nreq + npost) return 0;
      return has_rest || npos <= nreq + npost + nopt;
    }
    /* Only `**` spreads: a non-empty hash is one more positional, a Hash
       (`k.new(**h)` into `def initialize(opts)`), an empty one none, as a
       direct call binds it; the layout gathers the count at run time
       (kwh_gathers) and raises for the count that does not fit. */
    if (kwh_only_spreads(nt, kwh)) {
      if (!psplat && npos + 1 < nreq + npost) return 0;
      return has_rest || npos <= nreq + npost + nopt;
    }
  }
  if (!psplat && npos < nreq + npost) return 0;
  if (!has_rest && npos > nreq + npost + nopt) return 0;
  int ne = 0;
  const int *els = kwh >= 0 ? nt_arr(nt, kwh, "elements", &ne) : NULL;
  for (int e = 0; e < ne; e++) {
    if (nt_kind(nt, els[e]) == NK_AssocSplatNode) { kwsplat = 1; continue; }
    int key = nt_ref(nt, els[e], "key");
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    if (!kn) return 0;
    int known = has_kwrest;
    for (int i = 0; i < nkw && !known; i++) {
      const char *pn2 = nt_str(nt, kws[i], "name");
      if (pn2 && sp_streq(pn2, kn)) known = 1;
    }
    if (!known) return 0;
  }
  if (!kwsplat)
    for (int i = 0; i < nkw; i++) {
      if (nt_kind(nt, kws[i]) != NK_RequiredKeywordParameterNode) continue;
      const char *pn2 = nt_str(nt, kws[i], "name");
      int given = 0;
      for (int e = 0; e < ne && !given; e++) {
        int key = nt_ref(nt, els[e], "key");
        const char *kn = key >= 0 ? nt_str(nt, key, "value") : NULL;
        if (kn && pn2 && sp_streq(kn, pn2)) given = 1;
      }
      if (!given) return 0;
    }
  /* No keywords taken: only a `**h` that turns out empty can reach it, which
     the static layout already handles (an empty splat adds nothing). A
     literal keyword there was rejected above as unknown (#4849). */
  if (nkw == 0 && !has_kwrest && ne > 0 && !kwsplat) return 0;
  return 1;
}

/* `klass.new(..., k: v)` on a class known only at run time, the receiver a
   Class value (boxed = 0) or a boxed value (boxed = 1). One arm per class
   whose initialize takes this call's shape, the arguments laid out as a call
   to that initialize would be -- keywords by name, defaults filled -- with
   emit_args_filled, which a static `K.new(...)` uses. The arguments are
   evaluated inside the arm taken, so once. */
/* Does this initialize take keywords at all (named or **rest)? */
static int init_takes_keywords(Compiler *c, int initm) {
  const NodeTable *nt = c->nt;
  int pn = c->scopes[initm].def_node >= 0 ? nt_ref(nt, c->scopes[initm].def_node, "parameters") : -1;
  if (pn < 0) return 0;
  int nkw = 0; nt_arr(nt, pn, "keywords", &nkw);
  return nkw > 0 || nt_ref(nt, pn, "keyword_rest") >= 0;
}

void emit_ctor_block_slot(Compiler *c, int id, int initm, const char *lead, Buf *b);

/* The block a constructor call hands its initialize's `&blk`: a literal
   block as a proc, a forwarded `&h` resolved against the site it was
   inlined into (resolve_forwarded_block), a proc value, or NULL. The
   dispatches below hoist it once as _t<g_ctor_blk_tmp>. Each spelling of
   `new` wrote its own subset of this: the Class-value dispatches passed NULL
   whatever the call carried, and bare `new(&h)` in a class method left the
   slot out, so the C did not compile. */
void emit_ctor_block_value(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  if (g_ctor_blk_tmp >= 0) { buf_printf(b, "_t%d", g_ctor_blk_tmp); return; }
  int blk0 = id >= 0 ? nt_ref(nt, id, "block") : -1, blk = resolve_forwarded_block(c, blk0);
  /* (a `&blk` the inlined body forwards, its caller having passed a proc: `build(k, &pr)` with
     `def build(k, &blk) = k.new(&blk)`. Resolved, it names no block, and the constructor was handed NULL) */
  const char *fwd = forwarded_real_proc(blk0, blk);
  if (fwd) { buf_puts(b, fwd); return; }
  NodeKind bk = nt_kind(nt, blk);
  if (bk == NK_BlockNode) { emit_proc_literal(c, blk, b); return; }
  Scope *bs = blk < 0 && (nt_is_super_kind(nt_kind(nt, id))) ? comp_scope_of(c, id) : NULL;
  if (bs && bs->blk_param && bs->blk_param[0]) { buf_printf(b, "lv_%s", rename_local(bs->blk_param)); return; }
  if (bk != NK_BlockArgumentNode) { buf_puts(b, "NULL"); return; }
  int bexpr = nt_ref(nt, blk, "expression");
  if (nt_kind(nt, bexpr) == NK_NilNode) { buf_puts(b, "NULL"); return; }
  /* a proc value threads itself into the stored `&blk`; a boxed one (read
     out of a poly slot) or a Method converts to its sp_Proc * */
  if (bexpr >= 0 && emit_block_arg_proc(c, bexpr, b)) return;
  /* an anonymous `&` forwards the enclosing method's own proc */
  if (bexpr < 0) emit_forwarded_proc_arg(c, blk, b);
  /* a block of an unmodeled static type: refuse rather than thread NULL,
     which a later @blk.call would misread */
  else unsupported(c, id, "forwarding a block of this type into a stored-block initialize");
}

int ctor_init_takes_block(Compiler *c, int initm) {
  if (initm < 0) return 0;
  Scope *is = &c->scopes[initm];
  return is->blk_param && is->blk_param[0] && !is->yields;
}

static int subtree_sees_block(const NodeTable *nt, int node, const char *bname) {
  NodeKind k = nt_kind(nt, node);
  switch (k) {
    case NK_NONE: case NK_DefNode: case NK_ClassNode: case NK_ModuleNode:
    case NK_SingletonClassNode:
    /* the kinds that had no enumerator while this arm read them as NK_NONE */
    case NK_ArgumentsNode: case NK_BlockLocalVariableNode: case NK_CallOperatorWriteNode: case NK_EnsureNode:
    case NK_FindPatternNode: case NK_ForwardingParameterNode: case NK_ImplicitNode: case NK_ImplicitRestNode:
    case NK_ItLocalVariableReadNode: case NK_ItParametersNode: case NK_MatchWriteNode:
    case NK_NoKeywordsParameterNode: case NK_ProgramNode: case NK_RequiredKeywordParameterNode:
    case NK_UnsupportedNode: case NK_WhenNode: return 0;
    case NK_BlockArgumentNode: case NK_YieldNode: case NK_SuperNode:
    case NK_ForwardingSuperNode: case NK_ForwardingArgumentsNode: return 1;
    case NK_CallNode: {
      const char *nm = nt_str(nt, node, "name");
      if (nt_ref(nt, node, "receiver") < 0 && nm &&
          (sp_streq(nm, "block_given?") || sp_streq(nm, "iterator?") || sp_streq(nm, "binding")))
        return 1;
      break;
    }
    default: {
      const char *nm = nt_str(nt, node, "name");
      if (nt_is_lvar_kind(nt_kind(nt, node)) && nm && sp_streq(nm, bname)) return 1;
    }
  }
  int nr = nt_num_refs(nt, node);
  for (int i = 0; i < nr; i++)
    if (subtree_sees_block(nt, nt_ref_at(nt, node, i), bname)) return 1;
  int na = nt_num_arrs(nt, node);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, node, i, &n);
    for (int j = 0; j < n; j++) if (subtree_sees_block(nt, ids[j], bname)) return 1;
  }
  return 0;
}

static int ctor_init_uses_block(Compiler *c, int initm) {
  Scope *is = &c->scopes[initm];
  int pn = is->def_node >= 0 ? nt_ref(c->nt, is->def_node, "parameters") : -1;
  return subtree_sees_block(c->nt, is->body, is->blk_param) ||
         subtree_sees_block(c->nt, pn, is->blk_param);
}

/* Hoist the call's block into a rooted temp at the head of a dispatch's
   statement expression, so each arm passes the one proc. Returns the
   previous g_ctor_blk_tmp for the caller to restore. Only a dispatch with
   an arm that takes the proc makes one: an arm splicing the block into a
   yielding initialize runs it with the new object as self, a body the
   caller's self need not be able to compile. The builtin arms (`Array.new(n)
   { }`, `Hash.new { }`) take the proc too, so a dispatch no class splices
   into makes it for them, and so does one whose class value may be a
   builtin's (ctor_recv_may_be_builtin): without it, `[Hash, K].first.new
   { }` beside a K whose initialize yields built a Hash with no default
   proc. Each class's initialize here is the one its arm
   runs (cplan_new_arm_initialize): none at a site before the class defines
   one. */
static int ctor_block_spliceable(Compiler *c, int id);
int ctor_block_splices(Compiler *c, int id);
/* May the class value `new` call id is on be a builtin class (cls_fact's
   bc), whose arm takes the block as a proc? */
static int ctor_recv_may_be_builtin(Compiler *c, int id) {
  int recv = nt_ref(c->nt, id, "receiver");
  const ClsSet *cs = recv >= 0 ? cls_fact_node(c, recv) : NULL;
  return !cs || cs->all || cs->bc;
}
/* The call each hoisted block temp was made for (hoist_ctor_block): g_ctor_blk_tmp is restored by number alone, and
   while a dispatch's arguments are written it is the enclosing dispatch's. The latest record of a temp's number is
   the current one (a function's temps start over). */
static int (*g_ctor_blk_owner)[2];
static int g_n_ctor_blk_owner, g_cap_ctor_blk_owner;
static void ctor_blk_owner_note(int t, int id) {
  SP_VEC_ENSURE(g_ctor_blk_owner, g_cap_ctor_blk_owner, g_n_ctor_blk_owner + 1, 64);
  g_ctor_blk_owner[g_n_ctor_blk_owner][0] = t;
  g_ctor_blk_owner[g_n_ctor_blk_owner++][1] = id;
}
/* The temp call id's own dispatch hoisted its block into, or -1 */
int ctor_blk_tmp_of(int id) {
  int t = g_ctor_blk_tmp;
  if (t < 0) return -1;
  for (int i = g_n_ctor_blk_owner - 1; i >= 0; i--)
    if (g_ctor_blk_owner[i][0] == t) return g_ctor_blk_owner[i][1] == id ? t : -1;
  return -1;
}
int hoist_ctor_block(Compiler *c, int id, Buf *b) {
  int sv = g_ctor_blk_tmp;
  g_ctor_blk_tmp = -1;
  if (nt_ref(c->nt, id, "block") < 0) return sv;
  int takes = 0;
  for (int k = 0; k < c->nclasses && !takes; k++) {
    int im = cplan_new_arm_initialize(c, id, k);
    takes = ctor_init_takes_block(c, im) && ctor_init_uses_block(c, im);
  }
  if (!takes && ctor_block_spliceable(c, id) && ctor_block_splices(c, id) && !ctor_recv_may_be_builtin(c, id)) return sv;
  Buf pb; memset(&pb, 0, sizeof pb);
  emit_ctor_block_value(c, id, &pb);
  int t = ++g_tmp;
  buf_printf(b, "sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); ", t, pb.p ? pb.p : "NULL", t);
  free(pb.p);
  g_ctor_blk_tmp = t;
  ctor_blk_owner_note(t, id);
  return sv;
}

static int ctor_block_spliceable(Compiler *c, int id) {
  int blk = nt_ref(c->nt, id, "block");
  return blk >= 0 && nt_kind(c->nt, resolve_forwarded_block(c, blk)) == NK_BlockNode;
}

static int ctor_block_inline_entry(Compiler *c, int id, int im) {
  if (im < 0 || c->scopes[im].entry == ENTRY_NONE) return 0;
  int blk = nt_ref(c->nt, id, "block");
  if (blk < 0) return 1;
  if (nt_kind(c->nt, blk) != NK_BlockArgumentNode) return 0;
  int bexpr = nt_ref(c->nt, blk, "expression");
  return bexpr >= 0 && nt_kind(c->nt, bexpr) == NK_NilNode;
}

static int ctor_block_by_proc(Compiler *c, int id, int ci);

int ctor_block_splices(Compiler *c, int id) {
  int spliceable = ctor_block_spliceable(c, id);
  for (int k = 0; k < c->nclasses; k++) {
    int im = cplan_new_arm_initialize(c, id, k);
    if (im < 0 || !c->scopes[im].yields || c->classes[k].is_struct) continue;
    if (spliceable || ctor_block_inline_entry(c, id, im) ||
        (c->scopes[im].entry != ENTRY_NONE && ctor_block_by_proc(c, id, k)))
      return 1;
  }
  return 0;
}

/* Does class ci's arm of a Class-value `new` dispatch refuse this call's block? Each arm hands it to its class's
   `&blk` (emit_ctor_block_slot); a yielding initialize has no such slot, and takes a literal spliced into its arm or,
   as a proc, its proc form. One with neither cannot take the block the call passes: its arm raises (the other
   classes' arms stand: a class the receiver could be, whose initialize yields, once declined the whole dispatch,
   and a program beside an instance method `new` read nil for the object). */
/* Does class ci's yielding initialize take this call's block as a proc?
   A `&pr` (not a literal the arm splices) and a proc-form clone. */
static int ctor_block_by_proc(Compiler *c, int id, int ci) {
  int blk = nt_ref(c->nt, id, "block");
  return blk >= 0 && nt_kind(c->nt, blk) == NK_BlockArgumentNode && ctor_init_proc_form(c, ci) >= 0;
}

/* Does call id's `&b` forward the block of a body spliced around it, whose caller gave none (no literal, no real
   proc: resolve_forwarded_block, forwarded_real_proc)? Then the call passes no block, as `&nil` does. */
static int ctor_block_forwards_none(Compiler *c, int id) {
  int blk = nt_ref(c->nt, id, "block");
  if (blk < 0 || nt_kind(c->nt, blk) != NK_BlockArgumentNode) return 0;
  int rb = resolve_forwarded_block(c, blk);
  return rb < 0 && !forwarded_real_proc(blk, rb);
}

int ctor_block_arm_refused(Compiler *c, int id, int ci) {
  int blk = nt_ref(c->nt, id, "block");
  if (blk < 0 || ctor_block_spliceable(c, id)) return 0;
  /* (nor a `&b` that forwards no block: `def build(k, *a, &b) = k.new(*a, &b)` spliced at `build(Pt, 1)`) */
  if (ctor_block_forwards_none(c, id)) return 0;
  /* (`&nil` passes no block, as ctor_block_inline_entry reads it) */
  if (nt_kind(c->nt, blk) == NK_BlockArgumentNode && nt_ref(c->nt, blk, "expression") >= 0 &&
      nt_kind(c->nt, nt_ref(c->nt, blk, "expression")) == NK_NilNode) return 0;
  if (comp_class_is_module(c, &c->classes[ci])) return 0;
  /* (a class whose own `self.new` the call reaches takes the block there: its arm is the user dispatch's) */
  if (cplan_user_new(c, id, ci) >= 0) return 0;
  int im = cplan_new_arm_initialize(c, id, ci);
  return im >= 0 && c->scopes[im].yields && !ctor_block_by_proc(c, id, ci) && !ctor_struct_proc_block(c, id, ci);
}

/* The trailing block slot of a class's constructor: an initialize that keeps
   a named `&blk` (and does not yield) takes it as a C parameter. Leaving it
   out put a call with too few arguments into every such arm -- a class the
   receiver was never going to be stopped the build (#4855). `lead` is the
   separator after the positional arguments. */
/* "" when the argument list is still empty (nothing written since the open
   paren), ", " otherwise -- the separator emit_ctor_block_slot needs when the
   caller cannot count what emit_args_filled wrote. */
const char *ctor_blk_lead(const Buf *b) {
  size_t n = b->p ? strlen(b->p) : 0;
  return (n && b->p[n - 1] != '(') ? ", " : "";
}
void emit_ctor_block_slot(Compiler *c, int id, int initm, const char *lead, Buf *b) {
  if (!ctor_init_takes_block(c, initm)) return;
  buf_puts(b, lead);
  if (!ctor_init_uses_block(c, initm)) { buf_puts(b, "NULL"); return; }
  /* A proc made at the call is held by nothing until initialize roots its
     `&blk`, and sp_X_new allocates the object first: it goes into a temp
     declared and rooted in the enclosing frame, assigned in place, as a
     dispatch's hoist_ctor_block holds it. */
  if (g_ctor_blk_tmp < 0 && g_pre && ctor_block_fresh(c, id)) {
    Buf pb; memset(&pb, 0, sizeof pb);
    emit_ctor_block_value(c, id, &pb);
    int t = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_Proc *_t%d = NULL;\n", t);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", t);
    buf_printf(b, "(_t%d = %s)", t, pb.p ? pb.p : "NULL");
    free(pb.p);
    return;
  }
  emit_ctor_block_value(c, id, b);
}

/* The arm of a dynamic `new` (call id) for class ci that splices the
   yielding initialize the plan answers for the arm (cplan_new_arm_initialize),
   as emit_ctor_yield_inline does at a static one with the site's: 0, for
   the caller to lay the arm out, when that answer is none, does not yield,
   or is not the site's (an arm no value reaches). cls: the class value
   the arm builds for (emit_ctor_rt_arg). */
int emit_ctor_splice_arm(Compiler *c, int id, int ci, int rt2, const char *rtid, Buf *b) {
  int initm = cplan_new_arm_initialize(c, id, ci);
  if (initm < 0 || initm != cplan_hook_target(c, id, ci, "initialize", NULL) || !c->scopes[initm].yields ||
      comp_class_is_module(c, &c->classes[ci])) return 0;
  /* a proc known only at run time (`k.new(x, &pr)`, the `&` a `...`
     forward passes) goes to the initialize's proc form, as at a static site;
     a yielding version entry has no emitted C function at all, so a blockless
     or `&nil` call splices it inline via emit_ctor_yield_inline. */
  /* A Struct's (or Data's) constructor only allocates: its members are set by the spliced body alone, so a
     blockless or `&nil` call splices it too, where the yield never runs. A block it would run is the site's, typed
     for every class the arms build, not for this one's members: no arm, as before. A proc it yields to
     (ctor_struct_proc_block) is the run's, called with the object as built: the splice takes it too. */
  int sblock = nt_ref(c->nt, id, "block"), sbx = sblock >= 0 && nt_kind(c->nt, sblock) == NK_BlockArgumentNode ? nt_ref(c->nt, sblock, "expression") : -1;
  int snone = sblock < 0 || (sbx >= 0 && nt_kind(c->nt, sbx) == NK_NilNode) || ctor_block_forwards_none(c, id);
  if (c->classes[ci].is_struct && !snone && !ctor_struct_proc_block(c, id, ci)) return 0;
  int by_proc = !ctor_block_spliceable(c, id) && !ctor_block_inline_entry(c, id, initm) && !c->classes[ci].is_struct;
  if (by_proc && !ctor_block_by_proc(c, id, ci)) return 0;
  Buf apre = {0}, yb = {0};
  Buf *sv_pre = g_pre; g_pre = &apre;
  int ok = by_proc ? emit_ctor_new_with_proc(c, id, ci, rtid, &yb) : emit_ctor_yield_inline(c, id, ci, rtid, &yb);
  g_pre = sv_pre;
  if (ok && yb.p) {
    buf_printf(b, "case %d: { %s_t%d=", ci, apre.p ? apre.p : "", rt2);
    if (c->classes[ci].is_value_type)
      buf_printf(b, "sp_box_vobj_%s(%s); } break; ", c->classes[ci].c_name, yb.p);
    else {
      buf_printf(b, "sp_box_obj(%s, ", yb.p);
      arysub_box_id(c, ty_object(ci), b);
      buf_puts(b, "); } break; ");
    }
  }
  else unsupported(c, id, "splicing this block into a yielding initialize on a Class value");
  free(apre.p); free(yb.p);
  return 1;
}

/* A plain Struct's generated constructor takes up to one argument per
   member, nil-filling the rest; Data and a keyword_init Struct do not. */
int struct_nil_fills(const ClassInfo *k) {
  return k->is_struct && !k->is_data && k->kw_init <= 0;
}

/* Appends the names to `out`, joined by ", ", each prefixed by `pre` (":"
   for CRuby's missing-keyword list). */
static void arity_names(char *out, size_t n, const char *pre, const char *const *names, int nn) {
  for (int i = 0; i < nn; i++) {
    size_t l = strlen(out);
    snprintf(out + l, n - l, "%s%s%s", i ? ", " : "", pre, names[i]);
  }
}

/* The ArgumentError CRuby raises when class ci's constructor is given `argc`
   positional arguments and nothing else, written into `msg`; 0 when that
   call constructs, or when the constructor is not one whose arity the
   compiler knows (a module, an exception or builtin subclass, `...`). */
int ctor_arity_error(Compiler *c, int ci, int initm, int argc, char *msg, size_t n) {
  const NodeTable *nt = c->nt;
  ClassInfo *k = &c->classes[ci];
  if (comp_class_is_module(c, k)) return 0;
  msg[0] = 0;
  if (initm < 0) {
    if (k->is_struct) {
      int nm = k->nmembers;
      if (nm <= 0) return 0;
      if (k->is_data) {
        if (argc > nm) {
          arity_message(msg, n, argc, 0, nm, NULL);
          return 1;
        }
        if (argc < nm) {
          char names[512] = "";
          arity_names(names, sizeof names, ":", (const char *const *)k->readers + argc, nm - argc);
          kw_error_message(msg, n, "missing", nm - argc, names);
          return 1;
        }
        return 0;
      }
      if (k->kw_init > 0 && argc > 0) {
        arity_message(msg, n, argc, 0, 0, NULL);
        return 1;
      }
      return 0;
    }
    if (argc == 0) return 0;
    if (class_is_exc_subclass(c, ci)) {
      if (argc == 1 || class_is_sysexit(c, ci) || class_takes_exc_attrs(c, ci)) return 0;
      arity_message(msg, n, argc, 0, 1, NULL);
      return 1;
    }
    for (int p = ci, guard = 0; p >= 0 && guard < 256; p = c->classes[p].parent, guard++) {
      int dn = c->classes[p].def_node;
      if (dn < 0) return 0;
      if (c->classes[p].parent < 0 && class_def_super(nt, dn) >= 0) return 0;
    }
    arity_message(msg, n, argc, 0, 0, NULL);
    return 1;
  }
  int dn = c->scopes[initm].def_node;
  if (dn < 0 || nt_kind(nt, dn) != NK_DefNode) return 0;
  /* a Data's own initialize takes the arguments as keywords named by the
     members (data_new_kw_class), and no positional: more of them than
     members is Data's count, a required keyword none of them names is
     missing, and then a member no keyword takes is unknown */
  int dk = data_new_kw_class(c, ci, initm, argc);
  const ClassInfo *d = dk >= 0 ? &c->classes[dk] : NULL;
  if (d && argc > d->nmembers) {
    arity_message(msg, n, argc, 0, d->nmembers, NULL);
    return 1;
  }
  int npos = d ? 0 : argc;
  int pn = nt_ref(nt, dn, "parameters");
  int req = 0, opt = 0, rest = 0, nkw = 0;
  const char *kws[32];
  if (pn >= 0) {
    int nr = 0, np2 = 0, nk = 0;
    nt_arr(nt, pn, "requireds", &nr);
    nt_arr(nt, pn, "posts", &np2);
    nt_arr(nt, pn, "optionals", &opt);
    req = nr + np2;
    rest = nt_ref(nt, pn, "rest") >= 0;
    int kr = nt_ref(nt, pn, "keyword_rest");
    if (kr >= 0 && nt_kind(nt, kr) == NK_ForwardingParameterNode) return 0;
    const int *kwn = nt_arr(nt, pn, "keywords", &nk);
    for (int i = 0; i < nk; i++) {
      if (nt_kind(nt, kwn[i]) != NK_RequiredKeywordParameterNode) continue;
      const char *kn = nt_str(nt, kwn[i], "name");
      if (!kn || nkw == (int)(sizeof kws / sizeof kws[0])) return 0;
      if (d && data_member_arg(d, kn, argc) >= 0) continue;
      kws[nkw++] = kn;
    }
  }
  if (npos < req || (!rest && npos > req + opt)) {
    char kw[256];
    arity_kw_suffix(c, pn, kw, sizeof kw);
    arity_message(msg, n, npos, req, rest ? -1 : req + opt, kw);
    return 1;
  }
  if (nkw) {
    char names[512] = "";
    arity_names(names, sizeof names, ":", kws, nkw);
    kw_error_message(msg, n, "missing", nkw, names);
    return 1;
  }
  if (d && c->scopes[initm].kwrest_idx < 0) {
    char names[512] = "";
    int nu = 0;
    for (int a = 0; a < argc && a < d->nmembers; a++) {
      if (callee_param_is_declared_kwarg(c, &c->scopes[initm], d->ivars[a] + 1)) continue;
      char iv[300]; snprintf(iv, sizeof iv, ":%s", d->ivars[a] + 1);
      kw_names_add(names, sizeof names, &nu, iv);
    }
    if (nu) {
      kw_error_message(msg, n, "unknown", nu, names);
      return 1;
    }
  }
  return 0;
}

/* CtorArityArm: codegen_call_arms.h */
/* CtorArityArms: codegen_call_arms.h */

void ctor_arity_add(CtorArityArms *g, int ci, const char *msg) {
  CtorArityArm *a = NULL;
  for (int i = 0; i < g->narms && !a; i++)
    if (sp_streq(g->arms[i].msg, msg)) a = &g->arms[i];
  if (!a) {
    g->arms = sp_xrealloc(g->arms, (size_t)(g->narms + 1) * sizeof *g->arms);
    a = &g->arms[g->narms++];
    snprintf(a->msg, sizeof a->msg, "%s", msg);
    a->cis = NULL; a->ncis = 0;
  }
  a->cis = sp_xrealloc(a->cis, (size_t)(a->ncis + 1) * sizeof *a->cis);
  a->cis[a->ncis++] = ci;
}

void ctor_arity_emit(CtorArityArms *g, Buf *b) {
  for (int i = 0; i < g->narms; i++) {
    for (int j = 0; j < g->arms[i].ncis; j++) buf_printf(b, "case %d: ", g->arms[i].cis[j]);
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\"); break; ", g->arms[i].msg);
    free(g->arms[i].cis);
  }
  free(g->arms);
  g->arms = NULL; g->narms = 0;
}

/* A call whose arms lay the arguments out from the call's own nodes
   (emit_class_value_new_kw: keywords, or a block the arms splice): a class
   whose positional parameters cannot hold them has no arm, as the hoisted
   arms leave it out (ctor_arm_incompat). Its parameters were typed
   from the classes the call's class facts list; the switch reaches every
   class whose value escapes, and converting the argument to such a
   parameter's type refused the program. */
static int ctor_call_args_incompat(Compiler *c, int id, Scope *is) {
  const NodeTable *nt = c->nt;
  int argc = 0; const int *argv = call_args(nt, id, &argc);
  if (argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_BlockArgumentNode) argc--;
  if (!is || argc <= 0 || nt_argv_has_splat(nt, argv, argc)) return 0;
  for (int a = 0; a < argc; a++)
    if (nt_kind(nt, argv[a]) == NK_ForwardingArgumentsNode) return 0;
  int kwh = nt_argv_kwh(nt, argv, argc);
  if (kwh >= 0 && nt_argv_has_kwsplat(nt, argv, argc)) return 0;
  int npos = kwh >= 0 ? argc - 1 : argc, req = 0, tot = 0;
  for (int j = 0; j < is->nparams; j++) {
    if (j == is->rest_idx || j == is->kwrest_idx || !is->pnames || !is->pnames[j] ||
        callee_param_is_declared_kwarg(c, is, is->pnames[j])) continue;
    tot++;
    if (!is->pdefault || is->pdefault[j] < 0) req++;
  }
  /* (a count the method cannot take keeps its arm, whose own check raises CRuby's ArgumentError) */
  if (npos < req || (is->rest_idx < 0 && npos > tot)) return 0;
  ArgLayout L;
  arg_layout(c, is, argv, npos, kwh, 0, &L);
  int bad = ctor_arm_incompat_as(c, is, &L, argv, 1);
  arg_layout_free(&L);
  return bad;
}

/* A class that defines its own `self.new` is built by it, whatever it
   answers: `k.new(...)` on a Class value calls that method, as a static
   `K.new(...)` always has. The `new` dispatches below gave every class a
   constructor arm, so the user method was never reached -- and when some
   class defined one, the generic class-method switch took the call instead,
   with no arm for the classes that construct normally and a result typed
   from the user methods alone (a String one failed in C). Emits the arm for
   class `ci` into the switch whose result is the boxed `_t<rt2>`, and
   returns 1; returns 0 when the class has no `self.new` of its own, or the
   call does not reach it (call_target: a version entry's else arm pinned to
   the builtin, or a call that runs before every def of it).
   `hoisted` says the arguments are already the boxed temps `atmp`, else they
   are laid out from the call's own argument list (keywords, a splat).
   cls: the switch's class value, the method's receiving class. */
int emit_user_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp,
                             int hoisted, int rt2, const char *cls, Buf *b) {
  int kmi = cplan_user_new(c, id, ci);
  if (kmi < 0) return 0;
  /* (a class the call cannot reach has no arm of its own `new`) */
  if (cls_fact_excludes_class_value(c, nt_ref(c->nt, id, "receiver"), ci) || !dynamic_new_may_reach(c, id, ci)) return 1;
  Scope *ks = &c->scopes[kmi];
  if (!scope_has_callable_symbol(c, kmi)) return 1;   /* no symbol: the default raises */
  if (!hoisted && ctor_call_args_incompat(c, id, ks)) return 1;
  /* A `self.new` that YIELDS has no proc parameter to hand the block to --
     it is spliced at its yields, which this arm cannot do. One that keeps a
     named `&blk` takes it as a trailing C parameter, exactly as a stored-block
     initialize does (emit_ctor_block_slot), so the arm passes it below. */
  if (ks->yields)
    unsupported(c, id, "`new` on a Class value reaching a user `self.new` that yields");
  /* A sole keyword hash reaches the hoisting emitters (it is the Struct
     member form there) as one boxed temp; a method declaring keywords binds
     them from it by name, and its positionals from the rest. */
  int cargc = 0; const int *cargv = call_args(c->nt, id, &cargc);
  int kw_temp = -1, pos_argc = argc;
  if (hoisted && argc > 0 && cargv && cargc == argc &&
      nt_argv_kwh(c->nt, cargv, cargc) >= 0) {
    for (int a = 0; a < ks->nparams; a++)
      if (ks->pnames && ks->pnames[a] && callee_param_is_declared_kwarg(c, ks, ks->pnames[a]))
        { kw_temp = atmp[argc - 1]; pos_argc = argc - 1; break; }
  }
  if (hoisted && ks->kwrest_idx >= 0 && kw_temp >= 0)
    unsupported(c, id, "`new` on a Class value reaching a user `self.new` with a keyword rest");
  if (hoisted) {
    int req = 0, tot = 0;
    for (int a = 0; a < ks->nparams; a++) {
      if (a == ks->rest_idx || a == ks->kwrest_idx) continue;
      if (!ks->pnames || !ks->pnames[a] || callee_param_is_declared_kwarg(c, ks, ks->pnames[a])) continue;
      tot++;
      if (!ks->pdefault || ks->pdefault[a] < 0) req++;
    }
    if (pos_argc < req || (ks->rest_idx < 0 && pos_argc > tot)) {
      char kw[256], am[512];
      scope_arity_kw_suffix(c, ks, kw, sizeof kw);
      arity_message(am, sizeof am, pos_argc, req, ks->rest_idx >= 0 ? -1 : tot, kw);
      buf_printf(b, "case %d: sp_raise_cls(\"ArgumentError\", \"%s\"); break; ", ci, am);
      return 1;
    }
  }
  Buf cb = {0}, apre = {0};
  /* Every required keyword the call leaves out is named in one message, as
     CRuby names them, before any binds: with no keyword hash, all of them;
     with one, those it lacks when it runs. */
  if (hoisted) {
    char miss[512] = ""; int nmiss = 0;
    Buf al = {0}, rl = {0};
    for (int a = 0; a < ks->nparams; a++) {
      const char *pn = ks->pnames ? ks->pnames[a] : NULL;
      if (!pn || !callee_param_is_declared_kwarg(c, ks, pn)) continue;
      buf_printf(&al, "\"%s\", ", pn);
      if (ks->pdefault && ks->pdefault[a] >= 0) continue;
      buf_printf(&rl, "\"%s\", ", pn);
      char iv[300]; snprintf(iv, sizeof iv, ":%s", pn);
      kw_names_add(miss, sizeof miss, &nmiss, iv);
    }
    if (nmiss && kw_temp < 0) {
      char km[600];
      kw_error_message(km, sizeof km, "missing", nmiss, miss);
      buf_printf(&apre, "sp_raise_cls(\"ArgumentError\", \"%s\"); ", km);
    }
    else if (nmiss)
      buf_printf(&apre, "sp_kwargs_verify(_t%d, (const char *const[]){%s0}, (const char *const[]){%s0},"
                        " (const char *const[]){0}, 0); ", kw_temp, al.p, rl.p);
    free(al.p); free(rl.p);
  }
  buf_puts(&cb, mc_method(c, ks));
  buf_puts(&cb, "(");
  /* the receiving class is the one this arm's case selected (#4217) */
  const char *lead = emit_cmethod_self_cls_arg(c, kmi, ci, cls, &cb);
  if (hoisted) {
    /* a default reading an earlier parameter (`def self.new(a, b = a)`)
       reads it bound to a local of the arm, as an initialize arm's does
       (ctor_arm_arg): spelled inline, it read the method's own `lv_a` at the
       call site, where nothing declares it */
    int pd_uid = default_refs_earlier_param(c, ks) ? ++g_tmp : 0, pd_base = g_nren;
    Buf *sv_pre = g_pre;
    if (pd_uid) g_pre = &apre;
    ArgLayout L;
    arg_layout(c, ks, NULL, pos_argc, -1, 0, &L);
    for (int a = 0; a < ks->nparams; a++) {
      buf_puts(&cb, a ? ", " : lead);
      LocalVar *pp = ks->pnames && ks->pnames[a] ? scope_local(ks, ks->pnames[a]) : NULL;
      Repr pslot = pp ? repr_of_slot(c, pp) : (Repr){ .as_ty = TY_POLY };
      TyKind pt = pslot.as_ty;
      int pt_h = pslot.handle;
      if (pt == TY_UNKNOWN) pt = TY_POLY;
      const char *pn = ks->pnames ? ks->pnames[a] : NULL;
      Buf ub; memset(&ub, 0, sizeof ub);
      if (pn && callee_param_is_declared_kwarg(c, ks, pn)) {
        int dflt = ks->pdefault && ks->pdefault[a] >= 0;
        if (kw_temp < 0) {
          if (dflt) emit_arg_or_default(c, ks, a, -1, &ub);
          else buf_printf(&ub, "(sp_raise_cls(\"ArgumentError\", \"missing keyword: :%s\"), %s)",
                          pn, pt_h ? "NULL" : default_value_from_compiler(c, pt));
        }
        else {
          buf_printf(&ub, "({ sp_bool _kwf; sp_RbVal _kwv = sp_poly_hash_probe(_t%d,"
                          " sp_box_sym(sp_sym_intern(\"%s\")), &_kwf); _kwf ? ", kw_temp, pn);
          if (pt == TY_POLY) buf_puts(&ub, "_kwv");
          else emit_unbox_text_h(c, pt, pt_h, "_kwv", &ub);
          buf_puts(&ub, " : ");
          if (dflt) emit_arg_or_default(c, ks, a, -1, &ub);
          else buf_printf(&ub, "(sp_raise_cls(\"ArgumentError\", \"missing keyword: :%s\"), %s)",
                          pn, pt_h ? "NULL" : default_value_from_compiler(c, pt));
          buf_puts(&ub, "; })");
        }
      }
      /* the positionals by the call's layout: a *rest takes what the
         parameters around it leave, those ahead of it first, the posts from
         the tail */
      else emit_ctor_arm_param(c, ks, a, &L, atmp, &apre, &ub);
      ctor_arm_arg(c, ks, a, ub.p ? ub.p : "", pd_uid, &apre, &cb);
      free(ub.p);
    }
    arg_layout_free(&L);
    g_nren = pd_base;
    g_pre = sv_pre;
  }
  else {
    /* the layout's own statements belong to this arm, as in the
       constructor arms of emit_class_value_new_kw */
    Buf *sv_pre = g_pre; g_pre = &apre;
    emit_args_filled(c, kmi, nt_ref(c->nt, id, "arguments"), lead, &cb);
    g_pre = sv_pre;
  }
  /* the trailing block slot, as emit_ctor_block_slot appends it for a
     stored-block initialize */
  if (ks->blk_param && ks->blk_param[0] && !ks->yields) {
    buf_puts(&cb, (cb.p && cb.p[strlen(cb.p) - 1] != '(') ? ", " : lead);
    emit_ctor_block_value(c, id, &cb);
  }
  buf_puts(&cb, ")");
  TyKind kr = (TyKind)ks->ret;
  buf_printf(b, "case %d: { %s", ci, apre.p ? apre.p : "");
  if (ty_is_nil_or_void(kr) || method_is_void(ks))
    buf_printf(b, "%s; _t%d = sp_box_nil(); } break; ", cb.p ? cb.p : "", rt2);
  else {
    buf_printf(b, "_t%d = ", rt2);
    if (ty_is_untyped(kr)) buf_puts(b, cb.p ? cb.p : "sp_box_nil()");
    else emit_boxed_text_h(c, kr, repr_method_ret_is_handle(ks), cb.p ? cb.p : "", b);
    buf_puts(b, "; } break; ");
  }
  free(cb.p); free(apre.p);
  return 1;
}

/* The builtin arms and the default of a Class-value `new` switch on the
   class `_t<kt>` (an sp_Class, or a boxed value when `boxed`), writing the
   boxed result to `_t<rt2>`: String, Array, Hash and Object construct
   through sp_builtin_class_new; a builtin exception class, BasicObject,
   Random, Range, Time, Proc, Enumerator and the Thread primitives (Queue,
   SizedQueue, Mutex, ConditionVariable) through sp_class_value_new_fallback,
   which raises NoMethodError for any other.
   Each arm runs `pre` and then passes `argc_txt` boxed arguments at
   `argv_txt`; the block is the hoisted g_ctor_blk_tmp. */
static void emit_builtin_new_arms_text(Compiler *c, const char *pre, const char *argc_txt,
                                       const char *argv_txt, int rt2, int kt, int boxed, Buf *b) {
  static const struct { const char *name; char kind; } bnew[] = {
    { "String", 'S' }, { "Array", 'A' }, { "Hash", 'H' }, { "Object", 'O' },
  };
  char blk[24] = "NULL";
  if (g_ctor_blk_tmp >= 0) snprintf(blk, sizeof blk, "_t%d", g_ctor_blk_tmp);
  for (size_t k = 0; k < sizeof bnew / sizeof bnew[0]; k++) {
    buf_printf(b, "case %d: ", builtin_class_id(bnew[k].name));
    /* a reopened builtin (`class String ... end`) names the class by its
       own class index, and the user-class arms skip it */
    int emi = -1;
    for (int ci = 0; ci < c->nclasses; ci++)
      if (is_builtin_reopen(c->classes[ci].name) && sp_streq(c->classes[ci].name, bnew[k].name)) {
        buf_printf(b, "case %d: ", ci);
        if (emi < 0) emi = cplan_builtin_init_empty(c, ci);
      }
    /* (the program's empty initialize runs in place of the builtin's: the
       empty value, once the arguments bind to its parameters, as the call
       written on the class builds it) */
    if (emi >= 0) {
      int req = 0, tot = 0;
      positional_arity(c, &c->scopes[emi], &req, &tot);
      int max = c->scopes[emi].rest_idx >= 0 ? -1 : tot;
      buf_printf(b, "{ %s", pre);
      if (max < 0) buf_printf(b, "if ((%s) < %d) sp_raise_arity(%s, %d, -1, NULL); ", argc_txt, req, argc_txt, req);
      else buf_printf(b, "if ((%s) < %d || (%s) > %d) sp_raise_arity(%s, %d, %d, NULL); ", argc_txt, req, argc_txt, max, argc_txt, req, max);
      buf_printf(b, "_t%d = sp_builtin_class_new('%c', 0, NULL, NULL); } break; ", rt2, bnew[k].kind);
      continue;
    }
    buf_printf(b, "{ %s_t%d = sp_builtin_class_new('%c', %s, %s, %s); } break; ",
               pre, rt2, bnew[k].kind, argc_txt, argv_txt, blk);
  }
  /* (the call's block goes along, for Proc.new and Enumerator.new; a call
     with none keeps the blockless form) */
  const char *fb = g_ctor_blk_tmp >= 0 ? "sp_class_value_new_fallback_blk" : "sp_class_value_new_fallback";
  char fblk[32] = "";
  if (g_ctor_blk_tmp >= 0) snprintf(fblk, sizeof fblk, ", %s", blk);
  if (boxed)
    buf_printf(b, "default: { %s_t%d = %s(_t%d, _t%d.tag == SP_TAG_CLASS ? "
                  "sp_class_to_s(sp_unbox_class(_t%d)) : NULL, %s, %s%s); } ",
               pre, rt2, fb, kt, kt, kt, argc_txt, argv_txt, fblk);
  else
    buf_printf(b, "default: { %s_t%d = %s(sp_box_class(_t%d), sp_class_to_s(_t%d), %s, %s%s); } ",
               pre, rt2, fb, kt, kt, argc_txt, argv_txt, fblk);
}

/* The arm of a Class-value `new` switch for a user exception class without
   its own initialize: built as the static `MyError.new(msg)` is. The
   arguments are `argc_txt` boxed values at `argv_txt` (a count known only at
   run time for a spread array), the message `a0` the first of them; `pre`
   runs first in the arm. With `argc` >= 0 the count is that constant. The
   initialize is the one the plan answers at the `new` (call id): none
   before the class defines one. */
static int exc_sub_new_arm_text(Compiler *c, int id, int ci, int argc, const char *argc_txt, const char *argv_txt,
                                const char *a0, const char *pre, int rt2, Buf *b) {
  if (!class_is_exc_subclass(c, ci) || cplan_new_arm_initialize(c, id, ci) >= 0) return 0;
  const char *cn = class_ruby_name(c, ci); if (!cn) cn = c->classes[ci].name;
  if (class_is_sysexit(c, ci)) {
    Buf alloc; memset(&alloc, 0, sizeof alloc);
    const char *dim = "sp_Exception";
    emit_sysexit_alloc(c, ci, &dim, &alloc);
    buf_printf(b, "case %d: { %s%s *_e = %s; SP_GC_ROOT(_e); sp_sysexit_super((sp_Exception *)_e, %s, %s); ",
               ci, pre, dim, alloc.p, argc_txt, argc == 0 ? "NULL" : argv_txt);
    free(alloc.p);
    buf_printf(b, "_t%d = sp_box_obj(_e, %d); } break; ", rt2, ci);
    return 1;
  }
  if (class_takes_exc_attrs(c, ci) && argc != 0 && argc != 1) {
    if (argc < 0) return 0;   /* (a spread array: the caller's own arm) */
    Buf alloc; memset(&alloc, 0, sizeof alloc);
    const char *dim = "sp_Exception";
    emit_sysexit_alloc(c, ci, &dim, &alloc);
    buf_printf(b, "case %d: { %s%s *_e = %s; SP_GC_ROOT(_e); sp_exc_attrs_super((sp_Exception *)_e, %s, %s, sp_box_nil()); "
                  "_t%d = sp_box_obj(_e, %d); } break; ", ci, pre, dim, alloc.p, argc_txt, argv_txt, rt2, ci);
    free(alloc.p);
    return 1;
  }
  if (class_is_syserr(c, ci)) {
    /* SystemCallError#initialize(msg = nil, func = nil): the errno text */
    buf_printf(b, "case %d: { %sconst char *_m = sp_syserr_msg_a(\"%s\", %s, %s); ", ci, pre, cn, argc_txt,
               argc == 0 ? "NULL" : argv_txt);
  }
  else {
    buf_printf(b, "case %d: { %ssp_dyn_new_arity(%s, 1); const char *_m = ", ci, pre, argc_txt);
    if (argc != 0)
      buf_printf(b, "%s.tag == SP_TAG_NIL ? (&(\"\\xff\")[1]) : sp_exc_msg_given("
                    "sp_rbval_is_string(%s) ? sp_rbval_string_bytes(%s) : sp_poly_to_s(%s)); ", a0, a0, a0, a0);
    else buf_puts(b, "(&(\"\\xff\")[1]); ");
  }
  if (comp_inst_ivar_count(&c->classes[ci]) > 0)
    buf_printf(b, "_t%d = sp_box_obj(sp_exc_new_sub_sized(sizeof(sp_%s), \"%s\", _m), %d); } break; ",
               rt2, c->classes[ci].c_name, cn, ci);
  else
    buf_printf(b, "_t%d = sp_box_obj(sp_exc_new_sub(\"%s\", \"%s\", _m), %d); } break; ",
               rt2, cn, exc_builtin_parent(c, ci), ci);
  return 1;
}
int emit_exc_sub_new_arm(Compiler *c, int id, int ci, int argc, const int *atmp, int rt2, Buf *b) {
  Buf av; memset(&av, 0, sizeof av);
  buf_puts(&av, "(sp_RbVal[]){");
  for (int a = 0; a < argc; a++) buf_printf(&av, "%s_t%d", a ? ", " : "", atmp[a]);
  buf_puts(&av, "}");
  char an[24], a0[24] = "";
  snprintf(an, sizeof an, "%d", argc);
  if (argc > 0) snprintf(a0, sizeof a0, "_t%d", atmp[0]);
  int r = exc_sub_new_arm_text(c, id, ci, argc, an, av.p, a0, "", rt2, b);
  free(av.p);
  return r;
}
/* The arm of `k.new(...)` on a class value for String subclass ci with no
   initialize or `new` of its own: String's `new` builds the String from the
   boxed arguments (argv_txt: C text of argc of them; kw: the last is the
   keywords' Hash, capacity: and encoding:), and a blank instance of ci takes
   its contents, as the constant `S.new("x")` does. The arm had been left out,
   and the call raised NoMethodError. */
int emit_strsub_new_arm(Compiler *c, int id, int ci, int argc, const char *pre, const char *argv_txt, int kw, int rt2, Buf *b) {
  ClassInfo *k = &c->classes[ci];
  if (!k->ary_str || comp_ary_root(c, ci) < 0 || comp_class_is_module(c, k) || !class_has_ctor(k) ||
      cplan_new_arm_initialize(c, id, ci) >= 0 || cplan_user_new(c, id, ci) >= 0 || !dynamic_new_may_reach(c, id, ci))
    return 0;
  buf_printf(b, "case %d: { %s sp_RbVal _b = ", ci, pre ? pre : "");
  if (kw) {
    buf_puts(b, "sp_class_value_new_fallback_kw(sp_box_class(");
    emit_builtin_class_value(c, "String", b);
    buf_printf(b, "), \"String\", %d, %s, NULL); ", argc, argv_txt);
  }
  else buf_printf(b, "sp_builtin_class_new('S', %d, %s, NULL); ", argc, argv_txt);
  buf_printf(b, "SP_GC_ROOT_RBVAL(_b); sp_String *_s = (sp_String *)(sp_%s__alloc()); SP_GC_ROOT(_s); "
                "sp_poly_replace_any(sp_box_nullable_obj((void *)_s, SP_BUILTIN_STRBUF), _b); _t%d = sp_box_obj(_s, ",
             k->c_name, rt2);
  arysub_box_id(c, ty_object(ci), b);
  buf_puts(b, "); } break; ");
  return 1;
}
/* The same arm for `k.new(*args)`: the elements of the spread array `_t<tsa>`
   are the arguments; `pre` makes that array. */
static int emit_exc_sub_new_arm_splat(Compiler *c, int id, int ci, int tsa, const char *pre, int rt2, Buf *b) {
  char an[32], av[32], a0[96];
  snprintf(an, sizeof an, "_t%d->len", tsa);
  snprintf(av, sizeof av, "_t%d->data", tsa);
  snprintf(a0, sizeof a0, "(_t%d->len > 0 ? _t%d->data[0] : sp_box_nil())", tsa, tsa);
  return exc_sub_new_arm_text(c, id, ci, -1, an, av, a0, pre, rt2, b);
}

/* `raise k, msg` / `raise k` with the class in a variable is `raise k.new(msg)`,
   as the constant form is: a user exception class with an initialize of its
   own is constructed through it, so its `super("...")` sets the message. The
   runtime helper, which only has the class name, takes every other value. */
void emit_raise_class_value(Compiler *c, int id, int kn, int mn, Buf *b) {
  int argc = mn >= 0 ? 1 : 0;
  int kt = ++g_tmp, mt = ++g_tmp, rt = ++g_tmp;
  buf_puts(b, "({ "); kt = hold_operand(c, kn, TY_POLY, 1, kt, 1, " ", b);
  if (mn >= 0) {
    mt = hold_operand(c, mn, TY_POLY, 1, mt, 1, " ", b);
  }
  char ktn[24]; snprintf(ktn, sizeof ktn, "_t%d", kt);
  buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); if (_t%d.tag == SP_TAG_CLASS) switch (", rt, kt);
  emit_class_value_key(c, kn, ktn, b); buf_puts(b, ") {");
  CtorArityArms aerr = {0};
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (is_builtin_reopen(c->classes[ci].name) || c->classes[ci].is_native_class) continue;
    if (!class_is_exc_subclass(c, ci) || !class_has_ctor(&c->classes[ci])) continue;
    int initm = cplan_new_arm_initialize(c, id, ci);
    if (initm < 0 || !c->scopes[initm].reachable) continue;
    Scope *is = &c->scopes[initm];
    char am[256];
    if (ctor_arity_error(c, ci, initm, argc, am, sizeof am)) { ctor_arity_add(&aerr, ci, am); continue; }
    if ((is->yields && ctor_init_proc_form(c, ci) < 0) || ctor_needs_self_defaults(c, initm, argc)) continue;
    if (!ctor_arm_takes(c, is, argc)) continue;
    int pd_uid = default_refs_earlier_param(c, is) ? ++g_tmp : 0, pd_base = g_nren;
    Buf pdpre = {0}, ab = {0};
    Buf *sv_pre = g_pre;
    if (pd_uid) g_pre = &pdpre;
    ArgLayout L;
    arg_layout(c, is, NULL, argc, -1, 0, &L);
    for (int j = 0; j < is->nparams; j++) {
      if (j) buf_puts(&ab, ", ");
      Buf ub; memset(&ub, 0, sizeof ub);
      emit_ctor_arm_param(c, is, j, &L, &mt, &pdpre, &ub);
      ctor_arm_arg(c, is, j, ub.p ? ub.p : "", pd_uid, &pdpre, &ab);
      free(ub.p);
    }
    arg_layout_free(&L);
    g_nren = pd_base;
    g_pre = sv_pre;
    if (ctor_init_takes_block(c, initm)) buf_puts(&ab, is->nparams > 0 ? ", NULL" : "NULL");
    emit_ctor_arm_case(c, id, ci, initm, rt, -1, pdpre.p, ab.p ? ab.p : "", -1, NULL, b);
    free(pdpre.p); free(ab.p);
  }
  ctor_arity_emit(&aerr, b);
  buf_printf(b, "default: break; } if (_t%d.tag == SP_TAG_OBJ) %s(sp_Exception *)_t%d.v.p); ",
             rt, raise_fn("sp_raise_exc"), rt);
  /* (a String message is kept as its handle, sp_raise_poly_msg_h) */
  if (mn >= 0) buf_printf(b, "%s_t%d, _t%d); })", raise_fn("sp_raise_poly_msg_h"), kt, mt);
  else buf_printf(b, "%s_t%d); })", raise_fn("sp_raise_poly"), kt);
}

/* The same, for arguments hoisted into the boxed temps `atmp`. */
void emit_builtin_new_arms(Compiler *c, int argc, const int *atmp, int rt2, int kt, int boxed,
                                  Buf *b) {
  Buf ab; memset(&ab, 0, sizeof ab);
  if (argc == 0) buf_puts(&ab, "NULL");
  else {
    buf_puts(&ab, "(sp_RbVal[]){");
    for (int a = 0; a < argc; a++) buf_printf(&ab, "%s_t%d", a ? ", " : "", atmp[a]);
    buf_puts(&ab, "}");
  }
  char nb[24]; snprintf(nb, sizeof nb, "%d", argc);
  emit_builtin_new_arms_text(c, "", nb, ab.p, rt2, kt, boxed, b);
  free(ab.p);
}

static TyKind struct_member_slot_type(ClassInfo *k, const char *name);

/* The value of a `**h` argument element, boxed; an anonymous `**` is the
   enclosing method's own keyword rest. */
static void emit_kwsplat_boxed(Compiler *c, int id, int el, Buf *b) {
  int sv = nt_ref(c->nt, el, "value");
  if (sv >= 0) { emit_boxed(c, sv, b); return; }
  Scope *es = comp_scope_of(c, id);
  const char *kn = (es && es->kwrest_idx >= 0) ? es->pnames[es->kwrest_idx] : NULL;
  LocalVar *kl = kn ? scope_local(es, kn) : NULL;
  if (!kl) { buf_puts(b, "sp_box_nil()"); return; }
  Buf lr; memset(&lr, 0, sizeof lr);
  emit_local_ref(c, el, kn, &lr);
  emit_boxed_text(c, kl->type, lr.p ? lr.p : "0", b);
  free(lr.p);
}

/* For `k.new(*r, **h)`: raise CRuby's ArgumentError when h is not empty,
   the keywords being one argument more than the `len` positionals a
   constructor taking none of them has. */
static void emit_kwsplat_empty_check(Compiler *c, int id, int kwh, const char *len, Buf *b) {
  int en = 0; const int *els = nt_arr(c->nt, kwh, "elements", &en);
  for (int e = 0; e < en; e++) {
    char given[96]; snprintf(given, sizeof given, "(%s) + 1", len);
    buf_puts(b, "if (sp_poly_length(");
    emit_kwsplat_boxed(c, id, els[e], b);
    buf_puts(b, ") != 0) ");
    emit_arity_raise(b, given, 0, 0, NULL);
    buf_puts(b, "; ");
  }
}

/* (a class made at run time switches as its site class, sp_rtclass.h) */
static const char *class_value_key_form(Compiler *c, int recv) {
  return cplan_class_value_may_be_rt(c, recv) ? "sp_rtclass_site(%s.cls_id)" : "%s.cls_id";
}
/* See codegen_call_arms.h. */
const char *class_value_key(Compiler *c, int recv, const char *val, char *out, size_t n) {
  snprintf(out, n, class_value_key_form(c, recv), val);
  return out;
}
void emit_class_value_key(Compiler *c, int recv, const char *val, Buf *b) {
  buf_printf(b, class_value_key_form(c, recv), val);
}

/* See codegen_call_arms.h. */
void emit_class_value_new_switch(Compiler *c, int recv, int rt2, int kt, int boxed, SwitchRtId *sid, Buf *b) {
  char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
  buf_printf(b, "sp_RbVal _t%d = sp_box_nil(); ", rt2);
  /* (the id a site class's arm builds for, bound once: emit_ctor_rt_arg) */
  if (sid) {
    *sid = (SwitchRtId){ .at = b->len, .kt = kt, .tok = -1, .up = g_arm.rt_switch };
    if (c->has_rt_classes) {
      snprintf(sid->name, sizeof sid->name, "_t%d", ++g_tmp);
      sid->text = sid->name;
      sid->tok = view_push_rt_switch(sid);
    }
  }
  /* (a class boxed by its name, an object's #class read back out of a
     boxed slot, switches on the id of the program's class of that name) */
  if (boxed && g_emit_class_names) {
    int k = ++g_tmp;
    buf_printf(b, "sp_int _t%d = _t%d.tag == SP_TAG_CLASS ? ", k, kt); emit_class_value_key(c, recv, kv, b);
    buf_printf(b, " : -1; "
                  "if (_t%d == SP_CLASS_BY_NAME) { _t%d = -1; for (sp_int _j = 0; _j < %d; _j++) { "
                  "const char *_s = sp_class_to_s((sp_Class){_j, NULL}); "
                  "if (_s && _s[0] && _t%d.v.s && !strcmp(_s, _t%d.v.s)) { _t%d = _j; break; } } } ",
               k, k, c->nclasses, kt, kt, k);
    buf_printf(b, "switch (_t%d) {", k);
  }
  else if (boxed) {
    buf_printf(b, "switch (_t%d.tag == SP_TAG_CLASS ? ", kt); emit_class_value_key(c, recv, kv, b); buf_puts(b, " : -1) {");
  }
  else { buf_puts(b, "switch("); emit_class_value_key(c, recv, kv, b); buf_puts(b, "){"); }
}
/* See codegen_call_arms.h. */
void bind_switch_rt_id(Compiler *c, SwitchRtId *sid, Buf *b) {
  if (sid->tok >= 0) view_pop(c, sid->tok);
  if (!sid->read) return;
  char decl[64]; snprintf(decl, sizeof decl, "sp_int %s = _t%d.cls_id; ", sid->text, sid->kt);
  buf_insert_at(b, sid->at, decl);
}

int emit_struct_new_call(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
/* Push argument arg, boxed and rooted, onto the arguments array _t<tsa>
   (tsa < 0: evaluate it only); its statements stay in b. */
static void emit_ctor_arg_push(Compiler *c, int arg, int tsa, Buf *b) {
  Buf vpre = {0}, v = {0};
  Buf *sv_pre = g_pre; g_pre = &vpre;
  emit_boxed(c, arg, &v);
  g_pre = sv_pre;
  int t = ++g_tmp;
  buf_printf(b, "%s sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", vpre.p ? vpre.p : "", t, v.p ? v.p : "sp_box_nil()", t);
  if (tsa >= 0) buf_printf(b, "sp_PolyArray_push(_t%d, _t%d); ", tsa, t);
  free(vpre.p); free(v.p);
}

int emit_new_vis_arm(Compiler *c, int id, int ci, int eval_args, Buf *b) {
  const char *nm = nt_int(c->nt, id, "index_ctor", 0) ? "[]" : "new";
  if (comp_class_is_module(c, &c->classes[ci]) || cplan_cmethod_visible(c, id, ci, nm)) return 0;
  int vis = cplan_method_vis(c, id, ci, nm, CPV_CMETHOD, NULL);
  const char *cn = class_ruby_name(c, ci) ? class_ruby_name(c, ci) : c->classes[ci].name;
  buf_printf(b, "case %d: { ", ci);
  if (eval_args) {
    int vac = 0;
    const int *vav = call_args(c->nt, id, &vac);
    for (int k = 0; k < vac; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, vav[k], b); buf_puts(b, "); "); }
  }
  buf_printf(b, "sp_raise_cls(\"NoMethodError\", (&(\"\\xff\" \"%s method '%s' called for class %s\")[1])); } break; ",
             vis == SP_VIS_PRIVATE ? "private" : "protected", nm, cn ? cn : "?");
  return 1;
}

static int struct_kw_splat_ok(Compiler *c, int id, int ci, int initm, int argc, const int *argv,
                              int sole_splat, int kw_splat) {
  const NodeTable *nt = c->nt;
  ClassInfo *k = &c->classes[ci];
  int sole_kwh = argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode;
  int plain_pos = sole_splat < 0 && kw_splat < 0 &&
                  !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_FORWARDING | NT_ARG_BLOCK);
  if (initm >= 0) return 0;
  if (plain_pos) {
    if (!dynamic_new_may_reach(c, id, ci)) return 0;
    if ((k->is_data && argc != k->nmembers) || (!k->is_data && k->kw_init > 0 && argc > 0) ||
        (!k->is_data && argc > k->nmembers))
      return 1;
    for (int a = 0; a < argc && a < k->nmembers; a++) {
      TyKind ivt = k->ivar_types[a];
      if (ty_is_untyped(ivt)) continue;
      Repr ar = repr_of(c, argv[a]);
      if (ar.kind == RK_BOXED || ar.as_ty == ivt) continue;
      if ((nt_kind(nt, argv[a]) == NK_NilNode || ar.as_ty == TY_NIL) &&
          (ty_is_int_or_float(ivt) || ty_null_is_nil(ivt) ||
           (ty_is_object(ivt) && !c->classes[ty_object_class(ivt)].is_value_type))) continue;
      if (ty_is_array(ivt) && !ty_is_obj_array(ivt) && nt_kind(nt, argv[a]) == NK_ArrayNode) {
        int en = 0; nt_arr(nt, argv[a], "elements", &en);
        if (en == 0) continue;
      }
      return 0;
    }
    return 1;
  }
  return sole_splat >= 0 ? splat_operand_ok(c, sole_splat)
           : (sole_kwh || (kw_splat >= 0 && splat_operand_ok(c, kw_splat))) && k->nreaders > 0 && dynamic_new_may_reach(c, id, ci) &&
             (k->is_data || k->kw_init >= 0 ||
              struct_member_slot_type(k, k->readers[0]) == TY_POLY);
}

int class_value_new_kw_handles_struct(Compiler *c, int id, int ci) {
  const NodeTable *nt = c->nt;
  ClassInfo *k = &c->classes[ci];
  if (!k->is_struct || is_builtin_reopen(k->name) || k->is_native_class || !class_has_ctor(k)) return 0;
  int argc = 0; const int *argv = call_args(nt, id, &argc);
  int sole_splat = argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode ? nt_ref(nt, argv[0], "expression") : -1;
  if (argc == 1 && sole_splat < 0 && nt_kind(nt, argv[0]) == NK_SplatNode) sole_splat = argv[0];
  int kw_splat = -1;
  if (argc == 2 && nt_kind(nt, argv[0]) == NK_SplatNode && nt_kind(nt, argv[1]) == NK_KeywordHashNode &&
      nt_kwh_splats_only(nt, argv[1])) {
    kw_splat = nt_ref(nt, argv[0], "expression");
    if (kw_splat < 0) kw_splat = argv[0];
  }
  int initm = cplan_new_arm_initialize(c, id, ci);
  if (initm < 0 || c->scopes[initm].yields)
    return struct_kw_splat_ok(c, id, ci, initm, argc, argv, sole_splat, kw_splat);
  int lkw0 = nt_argv_kwh(nt, argv, argc);
  int kw_funds = lkw0 >= 0 && kwh_only_spreads(nt, lkw0) && !init_takes_keywords(c, initm) &&
                 !nt_argv_has_splat(nt, argv, argc) &&
                 !kwh_gathers(c, &c->scopes[initm], lkw0, argv, argc - 1);
  if (kw_funds) {
    int req = 0, post = 0;
    int pn0 = c->scopes[initm].def_node >= 0 ? nt_ref(nt, c->scopes[initm].def_node, "parameters") : -1;
    if (pn0 >= 0) { nt_arr(nt, pn0, "requireds", &req); nt_arr(nt, pn0, "posts", &post); }
    kw_funds = argc - 1 < req + post;
  }
  if (kw_funds || !init_accepts_kw_call(c, initm, argv, argc)) return k->instantiated;
  return nt_argv_has_splat(nt, argv, argc) || dynamic_new_may_reach(c, id, ci);
}

void emit_class_value_new_kw(Compiler *c, int id, int recv, int boxed, Buf *b) {
  const NodeTable *nt = c->nt;
  const unsigned char *only = poly_new_only_for(id);
  int argc; const int *argv = call_args(nt, id, &argc);
  int kt = ++g_tmp, rt2 = ++g_tmp;
  /* (the value the switch is on, which an arm's object is built for) */
  char kv[24]; snprintf(kv, sizeof kv, "_t%d", kt);
  buf_printf(b, "({ %s _t%d = ", boxed ? "sp_RbVal" : "sp_Class", kt); emit_expr(c, recv, b);
  buf_puts(b, "; ");
  int sv_cbt = hoist_ctor_block(c, id, b);
  SwitchRtId sid; emit_class_value_new_switch(c, recv, rt2, kt, boxed, &sid, b);
  const char *rtid = sid.text;
  /* the operand of a sole `*splat`, or the SplatNode itself for an anonymous
     `*` forwarding the method's rest (`k.new(*)`) */
  int sole_splat = argc == 1 && nt_kind(nt, argv[0]) == NK_SplatNode ? nt_ref(nt, argv[0], "expression") : -1;
  if (argc == 1 && sole_splat < 0 && nt_kind(nt, argv[0]) == NK_SplatNode) sole_splat = argv[0];
  /* `k.new(*r, **h)`, as a `...` forward becomes: the rest spreads as a sole
     splat does, into a constructor that takes no keywords once h is checked
     empty */
  int kw_splat = -1, kw_hash = -1;
  if (argc == 2 && nt_kind(nt, argv[0]) == NK_SplatNode && nt_kind(nt, argv[1]) == NK_KeywordHashNode) {
    if (nt_kwh_splats_only(nt, argv[1])) {
      kw_hash = argv[1];
      kw_splat = nt_ref(nt, argv[0], "expression");
      if (kw_splat < 0) kw_splat = argv[0];
    }
  }
  int spl = sole_splat >= 0 ? sole_splat : kw_splat;
  for (int ci = 0; ci < c->nclasses; ci++) {
    if (is_builtin_reopen(c->classes[ci].name) || c->classes[ci].is_native_class) continue;
    if (only && !only[ci]) continue;
    if (emit_new_vis_arm(c, id, ci, 1, b)) continue;
    /* (a class whose yielding initialize cannot take the block: its arm raises, as the positional form's does) */
    if (ctor_block_arm_refused(c, id, ci)) { ctor_block_refused_arm(c, id, ci, 1, b); continue; }
    if (emit_user_new_arm(c, id, ci, argc, NULL, 0, rt2, kv, b)) continue;
    if (!class_has_ctor(&c->classes[ci])) continue;
    /* the initialize the plan answers at the site: none before the class
       defines one */
    int initm = cplan_new_arm_initialize(c, id, ci);
    /* a String subclass with no initialize of its own: String's new takes
       the positionals and the keywords' Hash, last */
    if (initm < 0 && spl < 0 && argc > 0 && c->classes[ci].ary_str && !nt_argv_has_splat(nt, argv, argc)) {
      int plain = 1;
      for (int a = 0; a < argc; a++) {
        int ak = nt_kind(nt, argv[a]);
        if (ak == NK_ForwardingArgumentsNode || ak == NK_BlockArgumentNode || (ak == NK_KeywordHashNode && a != argc - 1)) plain = 0;
      }
      if (plain) {
        int ta = ++g_tmp;
        Buf pre = {0}, av = {0};
        buf_printf(&pre, "sp_RbVal _t%d[%d]; ", ta, argc);
        for (int a = 0; a < argc; a++) {
          buf_printf(&pre, "_t%d[%d] = ", ta, a); emit_boxed(c, argv[a], &pre); buf_puts(&pre, "; ");
        }
        buf_printf(&av, "_t%d", ta);
        int done = emit_strsub_new_arm(c, id, ci, argc, pre.p, av.p, nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode, rt2, b);
        free(pre.p); free(av.p);
        if (done) continue;
      }
    }
    /* A Struct or Data class's generated constructor, reached with a sole
       `*args`, a sole keyword hash, or both spread (`k.new(*r, **h)`, as a
       forward passes them on): the arm builds it as the static
       `S.new(...)` does (emit_struct_new_call), the members from the array
       or by keyword -- the hash itself as the first member of a
       keyword_init: false Struct that can hold it -- its statements in the
       arm. The arms this had read the members out of a literal hash only, so
       `k.new(**h)` raised NoMethodError. A splat of no array form, and keywords
       into a class the call cannot reach (whose members were not typed from
       them), have no arm. One with its own initialize is laid out below; a
       yielding one is spliced into its arm, as at a static site. */
    if (c->classes[ci].is_struct && initm >= 0 && c->scopes[initm].yields && emit_ctor_splice_arm(c, id, ci, rt2, rtid, b)) continue;
    if (c->classes[ci].is_struct && (initm < 0 || c->scopes[initm].yields)) {
      if (!struct_kw_splat_ok(c, id, ci, initm, argc, argv, sole_splat, kw_splat)) continue;
      Buf apre = {0}, val = {0};
      Buf *sv_pre = g_pre; g_pre = &apre;
      emit_struct_new_call(c, id, ci, argc, argv, &val);
      g_pre = sv_pre;
      buf_printf(b, "case %d: { %s _t%d = ", ci, apre.p ? apre.p : "", rt2);
      emit_boxed_text(c, ty_object(ci), val.p ? val.p : "0", b);
      buf_puts(b, "; } break; ");
      free(apre.p); free(val.p);
      continue;
    }
    /* a class below KeyError and its like reads the keywords itself */
    if (initm < 0 && class_takes_exc_attrs(c, ci)) {
      if (cplan_user_new(c, id, ci) >= 0) continue;
      Buf val = {0}, apre = {0};
      Buf *sv_pre = g_pre; g_pre = &apre;
      emit_exc_attrs_new(c, id, ci, argc, argv, &val);
      g_pre = sv_pre;
      buf_printf(b, "case %d: { %s _t%d = sp_box_obj(%s, %d); } break; ", ci, apre.p ? apre.p : "", rt2, val.p, ci);
      free(apre.p); free(val.p);
      continue;
    }
    /* No initialize at all: the arguments go into one array as an
       initialize that takes none receives them -- the spread's elements or
       the positionals, then one Hash for literal keywords, or for keywords
       spread from a Hash that is not empty. `k.new(*[])` and `k.new(**{})`
       construct, and any element is one argument too many. (An arm for
       arguments other than a spread is laid out only for a class the call
       can construct, whose builtin initialize takes no argument -- one, the
       message, for an exception class -- as ctor_arity_error says: not for
       an Array subclass, say.) */
    if (initm < 0) {
      int np = spl >= 0 ? 0 : argc, kwh = spl >= 0 ? kw_hash : -1, kn = 0, plain = 1, lit = 0;
      if (np > 0 && nt_kind(nt, argv[np - 1]) == NK_KeywordHashNode) {
        kwh = argv[--np];
        lit = !kwh_only_spreads(nt, kwh);
      }
      for (int a = 0; a < np; a++) {
        int ak = nt_kind(nt, argv[a]);
        if (ak == NK_SplatNode || ak == NK_KeywordHashNode || ak == NK_ForwardingArgumentsNode) plain = 0;
      }
      if (kwh >= 0) nt_arr(nt, kwh, "elements", &kn);
      int exc = class_is_exc_subclass(c, ci);
      char am[160];
      if ((spl >= 0 ? !splat_operand_ok(c, spl)
                    : !plain || argc == 0 || !dynamic_new_may_reach(c, id, ci) ||
                      !ctor_arity_error(c, ci, -1, exc ? 2 : 1, am, sizeof am)) ||
          comp_class_is_module(c, &c->classes[ci]) || cplan_user_new(c, id, ci) >= 0) continue;
      /* an exception class takes the array's first element as its message,
         as Exception#initialize(msg = nil) does; a non-empty `**h` after the
         positionals is one more, a Hash (one spread only, and no literal
         keywords: no arm builds that Hash) */
      if (exc) {
        if (lit || (spl < 0 && kn > 1)) continue;
        int tsa = ++g_tmp;
        Buf spre = {0}, sv = {0};
        Buf *sv_pre = g_pre; g_pre = &spre;
        if (spl >= 0) emit_splat_operand_array(c, spl, &sv);
        g_pre = sv_pre;
        Buf pre; memset(&pre, 0, sizeof pre);
        buf_printf(&pre, "%s sp_PolyArray *_t%d = %s; SP_GC_ROOT(_t%d); ",
                   spre.p ? spre.p : "", tsa, sv.p ? sv.p : "sp_PolyArray_new()", tsa);
        for (int a = 0; a < np; a++) emit_ctor_arg_push(c, argv[a], tsa, &pre);
        if (spl < 0 && kn == 1) {
          int ht = ++g_tmp;
          buf_printf(&pre, "sp_RbVal _t%d = ", ht);
          emit_kwsplat_boxed(c, id, nt_arr(nt, kwh, "elements", &kn)[0], &pre);
          buf_printf(&pre, "; SP_GC_ROOT_RBVAL(_t%d); if (sp_poly_length(_t%d) != 0) sp_PolyArray_push(_t%d, _t%d); ",
                     ht, ht, tsa, ht);
        }
        else if (kwh >= 0) {
          char len[48]; snprintf(len, sizeof len, "_t%d->len", tsa);
          emit_kwsplat_empty_check(c, id, kwh, len, &pre);
        }
        emit_exc_sub_new_arm_splat(c, id, ci, tsa, pre.p, rt2, b);
        free(spre.p); free(sv.p); free(pre.p);
        continue;
      }
      int tsa = ++g_tmp;
      buf_printf(b, "case %d: { sp_PolyArray *_t%d = ", ci, tsa);
      if (spl >= 0) emit_splat_operand_array(c, spl, b);
      else buf_puts(b, "sp_PolyArray_new()");
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", tsa);
      for (int a = 0; a < np; a++) emit_ctor_arg_push(c, argv[a], tsa, b);
      if (lit) {
        const int *els = nt_arr(nt, kwh, "elements", &kn);
        for (int e = 0; e < kn; e++) {
          int key = nt_kind(nt, els[e]) == NK_AssocNode ? nt_ref(nt, els[e], "key") : -1;
          int val = nt_ref(nt, els[e], "value");
          if (key >= 0) emit_ctor_arg_push(c, key, -1, b);
          if (val >= 0) emit_ctor_arg_push(c, val, -1, b);
        }
        char given[48]; snprintf(given, sizeof given, "sp_PolyArray_length(_t%d) + 1", tsa);
        emit_arity_raise(b, given, 0, 0, NULL);
        buf_puts(b, "; ");
      }
      else if (kwh >= 0) {
        char len[48]; snprintf(len, sizeof len, "sp_PolyArray_length(_t%d)", tsa);
        emit_kwsplat_empty_check(c, id, kwh, len, b);
      }
      { char given[48]; snprintf(given, sizeof given, "sp_PolyArray_length(_t%d)", tsa);
        emit_arity_check(b, given, 0, 0, NULL);
        buf_printf(b, "; _t%d=", rt2); }
      /* (an initialize the constructor runs and the site does not: the
         object alone) */
      Buf obj; memset(&obj, 0, sizeof obj);
      if (!ctor_site_allocates(c, id, ci, -1)) {
        buf_printf(&obj, "sp_%s_new(", c->classes[ci].c_name);
        emit_ctor_rt_arg(c, ci, rtid, &obj);
        buf_puts(&obj, ")");
      }
      else emit_obj_alloc_expr(c, ci, rtid, &obj);
      if (c->classes[ci].is_value_type)
        buf_printf(b, "sp_box_vobj_%s(%s); } break; ", c->classes[ci].c_name, obj.p);
      else {
        buf_printf(b, "sp_box_obj(%s, ", obj.p);
        arysub_box_id(c, ty_object(ci), b);
        buf_puts(b, "); } break; ");
      }
      free(obj.p);
      continue;
    }
    /* A `**h` alone funding a positional the call is short of binds only
       where the layout can place the Hash (kwh_gathers): a parameter typed
       from this class's own callers as, say, an Integer cannot hold it. */
    int lkw0 = nt_argv_kwh(nt, argv, argc);
    int kw_funds = lkw0 >= 0 && kwh_only_spreads(nt, lkw0) && !init_takes_keywords(c, initm) &&
                   !nt_argv_has_splat(nt, argv, argc) &&
                   !kwh_gathers(c, &c->scopes[initm], lkw0, argv, argc - 1);
    if (kw_funds) {
      int req = 0, post = 0;
      int pn0 = c->scopes[initm].def_node >= 0 ? nt_ref(nt, c->scopes[initm].def_node, "parameters") : -1;
      if (pn0 >= 0) { nt_arr(nt, pn0, "requireds", &req); nt_arr(nt, pn0, "posts", &post); }
      kw_funds = argc - 1 < req + post;
    }
    if (kw_funds || !init_accepts_kw_call(c, initm, argv, argc)) {
      /* the class exists and constructs, just not with these arguments:
         CRuby's ArgumentError, not the NoMethodError of the default */
      if (c->classes[ci].instantiated) {
        /* Into an initialize taking no keywords, literal keywords are one
           positional Hash: its count is CRuby's message. */
        char am[512]; am[0] = 0;
        int npos = 0, has_spread = nt_argv_has_splat(nt, argv, argc) || nt_argv_has_kwsplat(nt, argv, argc);
        for (int a = 0; a < argc; a++)
          if (nt_kind(nt, argv[a]) != NK_BlockArgumentNode) npos++;
        if (has_spread || init_takes_keywords(c, initm) ||
            !ctor_arity_error(c, ci, initm, npos, am, sizeof am))
          snprintf(am, sizeof am, "wrong arguments for %s#initialize", c->classes[ci].name);
        buf_printf(b, "case %d: sp_raise_cls(\"ArgumentError\", \"%s\"); break; ", ci, am);
      }
      continue;
    }
    /* A class this call cannot construct: the analysis bound the arguments
       into the initialize of each class it can reach, and left this one's
       parameters to its own callers, so laying the arguments out for it
       could pass them in the wrong C type. A splat binds every class, and
       keeps every arm. */
    if (!nt_argv_has_splat(nt, argv, argc) && !dynamic_new_may_reach(c, id, ci)) continue;
    if (emit_ctor_splice_arm(c, id, ci, rt2, rtid, b)) continue;
    if (ctor_call_args_incompat(c, id, &c->scopes[initm])) continue;
    /* the layout's own statements (a keyword check, a hoisted argument)
       belong to this arm: ahead of the switch every arm's check ran for
       every class, and one class's keywords were unknown to the next */
    Buf apre = {0}, aval = {0};
    Buf *sv_pre = g_pre; g_pre = &apre;
    /* An initialize that takes no keywords, reached with `**h`: the layout
       drops the splat, which is right only when h is empty. A non-empty one
       is one argument too many, CRuby's ArgumentError (#4849) -- unless the
       layout judges it itself (kwh_gathers): a positional parameter takes
       it, or the gather's count refuses it. */
    int lkwh = nt_argv_kwh(nt, argv, argc);
    if (!init_takes_keywords(c, initm) &&
        !kwh_gathers(c, &c->scopes[initm], lkwh, argv, lkwh >= 0 ? argc - 1 : argc)) {
      int npos = 0, nreq = 0, nopt = 0;
      for (int a = 0; a < argc; a++) {
        NodeKind ak = nt_kind(nt, argv[a]);
        if (ak != NK_KeywordHashNode && ak != NK_BlockArgumentNode) npos++;
      }
      int pn = c->scopes[initm].def_node >= 0 ? nt_ref(nt, c->scopes[initm].def_node, "parameters") : -1;
      if (pn >= 0) { nt_arr(nt, pn, "requireds", &nreq); nt_arr(nt, pn, "optionals", &nopt); }
      char kw[256], am[512];
      arity_kw_suffix(c, pn, kw, sizeof kw);
      arity_message(am, sizeof am, npos + 1, nreq, nreq + nopt, kw);
      for (int a = 0; a < argc; a++) {
        if (nt_kind(nt, argv[a]) != NK_KeywordHashNode) continue;
        int en = 0; const int *els = nt_arr(nt, argv[a], "elements", &en);
        for (int e = 0; e < en; e++) {
          if (nt_kind(nt, els[e]) != NK_AssocSplatNode) continue;
          buf_puts(&apre, "if (sp_poly_length(");
          emit_kwsplat_boxed(c, id, els[e], &apre);
          buf_printf(&apre, ") != 0) sp_raise_cls(\"ArgumentError\", \"%s\"); ", am);
        }
      }
    }
    /* a default reading the instance runs on the allocated object, and so
       does a version the constructor does not run */
    if (ctor_site_allocates(c, id, ci, initm) || ctor_needs_self_defaults(c, initm, 0)) {
      g_pre = sv_pre;
      buf_printf(b, "case %d: { %s _t%d=", ci, apre.p ? apre.p : "", rt2);
      buf_printf(b, c->classes[ci].is_value_type ? "sp_box_vobj_%s(" : "sp_box_obj(",
                 c->classes[ci].c_name);
      emit_ctor_alloc_init(c, ci, initm, nt_ref(nt, id, "arguments"), id, rtid, b);
      if (c->classes[ci].is_value_type) buf_puts(b, "); } break; ");
      else buf_printf(b, ", %d); } break; ", ci);
      free(apre.p); free(aval.p);
      continue;
    }
    emit_args_filled(c, initm, nt_ref(nt, id, "arguments"), emit_ctor_rt_arg(c, ci, rtid, &aval), &aval);
    /* the constructor's &block slot, as in the positional arms: a `**`
       forwarded here left it out (#4882) */
    emit_ctor_block_slot(c, id, initm, aval.p && aval.p[0] ? ", " : "", &aval);
    g_pre = sv_pre;
    buf_printf(b, "case %d: { %s _t%d=", ci, apre.p ? apre.p : "", rt2);
    if (c->classes[ci].is_value_type)
      buf_printf(b, "sp_box_vobj_%s(sp_%s_new(%s)); } break; ", c->classes[ci].c_name,
                 c->classes[ci].c_name, aval.p ? aval.p : "");
    else {
      buf_printf(b, "sp_box_obj(sp_%s_new(%s), ", c->classes[ci].c_name, aval.p ? aval.p : "");
      arysub_box_id(c, ty_object(ci), b);
      buf_puts(b, "); } break; ");
    }
    free(apre.p); free(aval.p);
  }
  /* When `only` is set (emit_boxed_class_aref), the caller already guarded the
     switch to the admitted Struct/Data classes and every one has a `case` arm;
     emitting a builtin fallback in the unreachable `default:` would hoist
     keyword/splat args into `g_pre` and evaluate them twice. */
  if (only) {
    buf_printf(b, "default: sp_raise_nomethod(sp_nomethod_msg(\"[]\", _t%d)); } _t%d; })", kt, rt2);
  }
  /* `k.new(*args)`: a builtin class takes the spread array's elements */
  else if (spl >= 0 && splat_operand_ok(c, spl)) {
    int tsa = ++g_tmp;
    Buf spre = {0}, sv = {0};
    Buf *sv_pre = g_pre; g_pre = &spre;
    emit_splat_operand_array(c, spl, &sv);
    g_pre = sv_pre;
    Buf pre; memset(&pre, 0, sizeof pre);
    buf_printf(&pre, "%s sp_PolyArray *_t%d = %s; SP_GC_ROOT(_t%d); ",
               spre.p ? spre.p : "", tsa, sv.p ? sv.p : "sp_PolyArray_new()", tsa);
    if (sole_splat < 0) {
      char len[48]; snprintf(len, sizeof len, "_t%d->len", tsa);
      emit_kwsplat_empty_check(c, id, kw_hash, len, &pre);
    }
    char an[32], av[32];
    snprintf(an, sizeof an, "_t%d->len", tsa);
    snprintf(av, sizeof av, "_t%d->data", tsa);
    emit_builtin_new_arms_text(c, pre.p, an, av, rt2, kt, boxed, b);
    buf_printf(b, "} _t%d; })", rt2);
    free(spre.p); free(sv.p); free(pre.p);
  }
  /* `k.new(a, key: v)` on a builtin class: the positionals and the Hash of
     the keywords, last, to sp_class_value_new_fallback_kw (Time.new's `in:`;
     a `new` with no keywords takes the Hash as one more argument) */
  else if (spl < 0 && argc > 0 && nt_kind(nt, argv[argc - 1]) == NK_KeywordHashNode &&
           !nt_argv_has_splat(nt, argv, argc)) {
    int ta = ++g_tmp;
    buf_printf(b, "default: { sp_RbVal _t%d[%d]; ", ta, argc);
    for (int a = 0; a < argc; a++) {
      buf_printf(b, "_t%d[%d] = ", ta, a); emit_boxed(c, argv[a], b); buf_puts(b, "; ");
    }
    char blk[24] = "NULL";
    if (g_ctor_blk_tmp >= 0) snprintf(blk, sizeof blk, "_t%d", g_ctor_blk_tmp);
    if (boxed)
      buf_printf(b, "_t%d = sp_class_value_new_fallback_kw(_t%d, _t%d.tag == SP_TAG_CLASS ? "
                    "sp_class_to_s(sp_unbox_class(_t%d)) : NULL, %d, _t%d, %s); } } _t%d; })",
                 rt2, kt, kt, kt, argc, ta, blk, rt2);
    else
      buf_printf(b, "_t%d = sp_class_value_new_fallback_kw(sp_box_class(_t%d), sp_class_to_s(_t%d), %d, _t%d, %s); } } _t%d; })",
                 rt2, kt, kt, argc, ta, blk, rt2);
  }
  /* `k.new(a, b) { }` that came here for a class whose initialize the
     block is spliced into (ctor_block_splices): a builtin class takes the
     positionals and the hoisted block, as in the positional dispatch.
     Without its arms, `[Array, K].first.new(3) { }` raised NoMethodError
     for Array. (Only where the class value may be a builtin's, as the
     hoist asks: ctor_recv_may_be_builtin.) */
  else if (spl < 0 && !nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_KEYWORDS | NT_ARG_BLOCK) &&
           ctor_block_splices(c, id) && ctor_recv_may_be_builtin(c, id)) {
    int ta = ++g_tmp;
    Buf pre = {0};
    Buf *sv_pre = g_pre; g_pre = &pre;
    Buf vals = {0};
    for (int a = 0; a < argc; a++) {
      buf_printf(&vals, "_t%d[%d] = ", ta, a); emit_boxed(c, argv[a], &vals); buf_puts(&vals, "; ");
    }
    g_pre = sv_pre;
    Buf head = {0};
    if (argc) buf_printf(&head, "sp_RbVal _t%d[%d]; %s%s", ta, argc, pre.p ? pre.p : "", vals.p ? vals.p : "");
    char an[16], av[24];
    snprintf(an, sizeof an, "%d", argc);
    if (argc) snprintf(av, sizeof av, "_t%d", ta); else snprintf(av, sizeof av, "NULL");
    emit_builtin_new_arms_text(c, head.p ? head.p : "", an, av, rt2, kt, boxed, b);
    buf_printf(b, "} _t%d; })", rt2);
    free(pre.p); free(vals.p); free(head.p);
  }
  else if (boxed)
    buf_printf(b, "default: sp_raise_nomethod(sp_nomethod_msg(\"new\", _t%d)); } _t%d; })", kt, rt2);
  else
    buf_printf(b, "default: sp_raise_nomethod(sp_nomethod_msg(\"new\", sp_box_class(_t%d))); } _t%d; })", kt, rt2);
  bind_switch_rt_id(c, &sid, b);
  g_ctor_blk_tmp = sv_cbt;
}

/* The type of the member slot `@name` of class `k`, TY_POLY when untyped. */
static TyKind struct_member_slot_type(ClassInfo *k, const char *name) {
  char mvn[300]; snprintf(mvn, sizeof mvn, "@%s", name);
  int mvi = comp_member_index(k, mvn);
  return (mvi >= 0 && k->ivar_types[mvi] != TY_UNKNOWN) ? k->ivar_types[mvi] : TY_POLY;
}

/* One construction of class `ci` for `super` in a `self.new` (Class#new):
   the call's arguments laid out for ci's initialize, or with a bare `super`
   the method's own parameters, in order. */
/* Emit the body of a bare `super` in `self.new` calling an `ar = -1`
   (`*r, **k [, &blk]`) initialize version entry `is` on a freshly allocated
   instance of `ci`. */
static void emit_super_new_entry_alloc(Compiler *c, int ci, Scope *s, Scope *is,
                                       int fwd_only, const char *rtid, Buf *b) {
  const char *restn = s->rest_idx >= 0 ? s->pnames[s->rest_idx] : NULL;
  const char *kwn = s->kwrest_idx >= 0 ? s->pnames[s->kwrest_idx] : NULL;
  buf_puts(b, "({ ");
  int t = ctor_alloc_decl(c, ci, rtid, b);
  int ra = ++g_tmp;
  if (fwd_only && restn) {
    buf_printf(b, "sp_PolyArray *_t%d = lv_%s; ", ra, rename_local(restn));
  } else {
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", ra, ra);
    for (int i = 0; i < s->nparams; i++) {
      if (i == s->rest_idx || i == s->kwrest_idx) continue;
      if (s->pnames[i] && callee_param_is_declared_kwarg(c, s, s->pnames[i])) continue;
      LocalVar *sv = s->pnames[i] ? scope_local(s, s->pnames[i]) : NULL;
      Repr sr = sv ? repr_of_slot(c, sv) : (Repr){ .as_ty = TY_POLY };
      TyKind st = sr.as_ty == TY_UNKNOWN ? TY_POLY : sr.as_ty;
      Buf ln; memset(&ln, 0, sizeof ln); buf_printf(&ln, "lv_%s", rename_local(s->pnames[i]));
      buf_printf(b, "sp_PolyArray_push(_t%d, ", ra);
      if (st == TY_POLY) buf_puts(b, ln.p);
      else if (slot_is_oint(sv)) buf_printf(b, "%s(%s)", oint_box(st), ln.p);
      else emit_boxed_text_h(c, st, sr.handle, ln.p, b);
      buf_puts(b, "); ");
      free(ln.p);
    }
  }
  int kh = ++g_tmp;
  int dst_any = kwrest_any_key(c, is);
  int src_any = kwn && kwrest_any_key(c, s);
  if (fwd_only && kwn && dst_any == src_any) {
    buf_printf(b, "%s *_t%d = lv_%s; ", dst_any ? "sp_PolyPolyHash" : "sp_SymPolyHash", kh, rename_local(kwn));
  } else {
    const char *hk = dst_any ? "sp_PolyPolyHash" : "sp_SymPolyHash";
    buf_printf(b, "%s *_t%d = %s_new(); SP_GC_ROOT(_t%d); ", hk, kh, hk, kh);
    if (fwd_only && kwn) {
      int tsrc = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = sp_box_obj(lv_%s, %s); ", tsrc, rename_local(kwn),
                 src_any ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
      buf_printf(b, "for (sp_int _ki = 0, _kn = sp_poly_length(_t%d); _ki < _kn; _ki++) { "
                    "sp_RbVal _kk, _kv; sp_poly_hash_pair(_t%d, _ki, &_kk, &_kv); ", tsrc, tsrc);
      if (dst_any) buf_printf(b, "sp_PolyPolyHash_set(_t%d, _kk, _kv); } ", kh);
      else buf_printf(b, "if (_kk.tag == SP_TAG_SYM) sp_SymPolyHash_set(_t%d, (sp_sym)_kk.v.i, _kv); "
                         "else sp_raise_cls(\"ArgumentError\", sp_sprintf(\"unknown keyword: %%s\", sp_poly_inspect(_kk))); } ", kh);
    }
  }
  Buf args; memset(&args, 0, sizeof args);
  buf_printf(&args, ", _t%d, _t%d", ra, kh);
  if (is->blk_param && is->blk_param[0] && !is->yields) {
    if (s->blk_param && s->blk_param[0]) buf_printf(&args, ", lv_%s", rename_local(s->blk_param));
    else buf_puts(&args, ", NULL");
  }
  ctor_init_call(c, ci, (int)(is - c->scopes), t, args.p ? args.p : "", b);
  free(args.p);
  buf_printf(b, "_t%d; })", t);
}

/* A bare `super` in a `self.new` that only forwards (`*a, **k, &blk`):
   build class `ci` from the rest array and the keyword-rest hash the wrapper
   holds, which is what the explicit `super(*a, **k, &blk)` spelling does.
   When `alloc` is set, allocates the object and invokes `initm` directly. */
static void emit_super_new_forward(Compiler *c, int id, int ci, Scope *s,
                                   int initm, int alloc, const char *rtid, Buf *b) {
  ClassInfo *k = &c->classes[ci];
  if (initm < 0) {
    if (alloc) {
      buf_puts(b, "({ ");
      const char *restn = s->rest_idx >= 0 ? s->pnames[s->rest_idx] : NULL;
      const char *kwn = s->kwrest_idx >= 0 ? s->pnames[s->kwrest_idx] : NULL;
      if (restn || kwn) {
        buf_puts(b, "sp_int _sn_n = ");
        if (restn) buf_printf(b, "sp_PolyArray_length(lv_%s)", rename_local(restn));
        else buf_puts(b, "0");
        if (kwn) buf_printf(b, " + (sp_poly_length(sp_box_obj(lv_%s, %s)) > 0 ? 1 : 0)",
                            rename_local(kwn), kwrest_any_key(c, s) ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH");
        buf_puts(b, "; if (_sn_n != 0) sp_arity_check(_sn_n, 0, 0, NULL); ");
      }
      int t = ctor_alloc_decl(c, ci, rtid, b);
      ctor_init_call(c, ci, -1, t, "", b);
      buf_printf(b, "_t%d; })", t);
      return;
    }
    buf_printf(b, "sp_%s_new(", k->c_name);
    emit_ctor_rt_arg(c, ci, rtid, b);
    buf_puts(b, ")");
    return;
  }
  Scope *is = &c->scopes[initm];
  if (alloc && is->yields)
    unsupported_feature(c, id, "bare super in `self.new` reaching a yielding non-constructor initialize");
  if (alloc && is->rest_idx >= 0 && is->kwrest_idx >= 0) {
    emit_super_new_entry_alloc(c, ci, s, is, 1, rtid, b);
    return;
  }
  const char *restn = s->rest_idx >= 0 ? s->pnames[s->rest_idx] : NULL;
  const char *kwn = s->kwrest_idx >= 0 ? s->pnames[s->kwrest_idx] : NULL;
  /* The wrapper's own rest and keyword-rest, spelled before any of the
     renames below can shadow them. */
  Buf rest_c = {0}, kw_c = {0};
  buf_setf(&rest_c, "%s", restn ? rename_local(restn) : "");
  buf_setf(&kw_c, "%s", kwn ? rename_local(kwn) : "");
  /* Each parameter is bound in order, as a call binds them, so a default
     that reads an earlier one -- `message: "#{old_const} is deprecated!"`,
     activesupport's DeprecatedConstantProxy -- reads that value. Spelled
     straight into the constructor call, the default named the callee's own
     parameter, which the wrapper has no local for. */
  int uid = ++g_tmp, ren_base = g_nren;
  buf_puts(b, "({ ");
  for (int i = 0; i < is->nparams; i++) {
    const char *pn = is->pnames ? is->pnames[i] : NULL;
    LocalVar *dv = pn ? scope_local(is, pn) : NULL;
    Repr dr = dv ? repr_of_slot(c, dv) : (Repr){ .as_ty = TY_POLY };
    TyKind dt = dr.as_ty;
    int dt_h = dr.handle;
    if (dt == TY_UNKNOWN) dt = TY_POLY;
    Buf vb; memset(&vb, 0, sizeof vb);
    if (pn && callee_param_is_declared_kwarg(c, is, pn) && kwn) {
      buf_puts(&vb, "({ sp_bool _kwh; sp_RbVal _kwr = sp_poly_hash_probe(sp_box_obj(lv_");
      buf_printf(&vb, "%s, %s), sp_box_sym(sp_sym_intern(\"%s\")), &_kwh); _kwh ? ", kw_c.p,
                 kwrest_any_key(c, s) ? "SP_BUILTIN_POLY_POLY_HASH" : "SP_BUILTIN_SYM_POLY_HASH", pn);
      if (dt == TY_POLY) buf_puts(&vb, "_kwr");
      else if (slot_is_oint(dv)) buf_printf(&vb, "%s(_kwr)", oint_unbox(dt));
      else emit_unbox_text_h(c, dt, dt_h, "_kwr", &vb);
      buf_puts(&vb, " : ");
      emit_arg_or_default(c, is, i, -1, &vb);
      buf_puts(&vb, "; })");
    }
    else if ((pn && callee_param_is_declared_kwarg(c, is, pn)) || !restn) {
      emit_arg_or_default(c, is, i, -1, &vb);
    }
    else {
      int pos = 0;
      for (int j = 0; j < i; j++)
        if (!(is->pnames && is->pnames[j] && callee_param_is_declared_kwarg(c, is, is->pnames[j]))) pos++;
      Buf elem; memset(&elem, 0, sizeof elem);
      buf_printf(&elem, "sp_PolyArray_get(lv_%s, %d)", rest_c.p, pos);
      Buf db; memset(&db, 0, sizeof db);
      emit_arg_or_default(c, is, i, -1, &db);
      Buf eb; memset(&eb, 0, sizeof eb);
      if (dt == TY_POLY) buf_puts(&eb, elem.p);
      else if (slot_is_oint(dv)) buf_printf(&eb, "%s(%s)", oint_unbox(dt), elem.p);
      else emit_unbox_text_h(c, dt, dt_h, elem.p, &eb);
      buf_printf(&vb, "(sp_PolyArray_length(lv_%s) > %d ? %s : %s)",
                 rest_c.p, pos, eb.p ? eb.p : "sp_box_nil()", db.p ? db.p : "0");
      free(db.p); free(eb.p); free(elem.p);
    }
    if (slot_is_oint(dv)) buf_puts(b, oint_ctype(dt));
    else emit_ctype_h(c, dt, dt_h, b);
    buf_printf(b, " lv__sn%d_%d = %s; ", uid, i, vb.p ? vb.p : "0");
    /* a value bound here (a default's new String) is held while the next
       parameter's default and the constructor allocate */
    { char ln[48]; snprintf(ln, sizeof ln, "lv__sn%d_%d", uid, i);
      if (!slot_is_oint(dv) && ty_gc_holds_refs(c, dt)) { emit_gc_root_var_refs_h(c, dt, dt_h, ln, b); buf_puts(b, " "); } }
    free(vb.p);
    if (pn && g_nren < MAX_RENAME) {
      ren_push(pn, "_sn%d_%d", uid, i);
    }
  }
  g_nren = ren_base;
  free(rest_c.p); free(kw_c.p);
  if (alloc) {
    int t = ctor_alloc_decl(c, ci, rtid, b);
    Buf args; memset(&args, 0, sizeof args);
    for (int i = 0; i < is->nparams; i++) buf_printf(&args, ", lv__sn%d_%d", uid, i);
    if (is->blk_param && is->blk_param[0] && !is->yields) {
      if (s->blk_param && s->blk_param[0]) buf_printf(&args, ", lv_%s", rename_local(s->blk_param));
      else buf_puts(&args, ", NULL");
    }
    ctor_init_call(c, ci, initm, t, args.p ? args.p : "", b);
    free(args.p);
    buf_printf(b, "_t%d; })", t);
    return;
  }
  buf_printf(b, "sp_%s_new(", k->c_name);
  const char *lead = emit_ctor_rt_arg(c, ci, rtid, b);
  for (int i = 0; i < is->nparams; i++) buf_printf(b, "%slv__sn%d_%d", i ? ", " : lead, uid, i);
  /* the wrapper's own `&blk`, which a bare super forwards; emit_ctor_block_slot
     reads the CALL's block node and a ForwardingSuperNode has none */
  if (is->blk_param && is->blk_param[0] && !is->yields) {
    buf_puts(b, is->nparams > 0 ? ", " : lead);
    if (s->blk_param && s->blk_param[0]) buf_printf(b, "lv_%s", rename_local(s->blk_param));
    else buf_puts(b, "NULL");
  }
  buf_puts(b, "); })");
}

/* super in `self.new` of an exception subclass with no initialize of its
   own: Exception#initialize's, built as Klass.new(...) builds it
   (emit_exc_new_no_init). A bare super passes the method's parameters,
   each read as a local and the rest spread; a keyword rest is refused.
   0 for a bare super with keyword parameters, which the general path takes. */
static int emit_super_exc_no_init(Compiler *c, int id, int ci, Buf *b) {
  NodeTable *nt = (NodeTable *)c->nt;
  int argc = 0;
  if (nt_kind(nt, id) != NK_ForwardingSuperNode) {
    int argsn = nt_ref(nt, id, "arguments");
    const int *argv = argsn >= 0 ? nt_arr(nt, argsn, "arguments", &argc) : NULL;
    emit_exc_new_no_init(c, id, ci, argc, argv, b);
    return 1;
  }
  Scope *s = comp_scope_of(c, id);
  if (!s) return 0;
  /* (Exception#initialize takes no keywords, and ignores a block) */
  if (s->kwrest_idx >= 0) unsupported(c, id, "bare super in an exception's `self.new` with a keyword-rest parameter");
  for (int i = 0; i < s->nparams; i++)
    if (!s->pnames[i] || callee_param_is_declared_kwarg(c, s, s->pnames[i])) return 0;
  int *pv = s->nparams > 0 ? sp_xmalloc(sizeof(int) * (size_t)s->nparams) : NULL, *rd = s->nparams > 0 ? sp_xmalloc(sizeof(int) * (size_t)s->nparams) : NULL;
  for (int i = 0; i < s->nparams; i++) {
    rd[i] = pv[i] = nt_new_node(nt, "LocalVariableReadNode");
    nt_node_set_str(nt, pv[i], "name", s->pnames[i]);
    /* (the rest parameter goes on spread, as `super(*args)`) */
    if (i == s->rest_idx) { pv[i] = nt_new_node(nt, "SplatNode"); nt_node_set_ref(nt, pv[i], "expression", rd[i]); }
  }
  comp_grow_node_arrays(c);
  for (int i = 0; i < s->nparams; i++) {
    LocalVar *lv = scope_local(s, s->pnames[i]);
    c->nscope[pv[i]] = c->nscope[rd[i]] = c->nscope[id];
    TyKind pt = lv && lv->type != TY_UNKNOWN ? lv->type : TY_POLY;
    comp_set_ntype(c, rd[i], pt);
  }
  emit_exc_new_no_init(c, id, ci, s->nparams, pv, b);
  free(pv); free(rd);
  return 1;
}

/* Emit positional argument `i` for bare `super` in `self.new` (`s` -> `is`). */
static void emit_super_new_pos_arg(Compiler *c, Scope *s, Scope *is, int i, Buf *b) {
  if (i >= s->nparams) { emit_arg_or_default(c, is, i, -1, b); return; }
  LocalVar *sv = scope_local(s, s->pnames[i]);
  LocalVar *dv = scope_local(is, is->pnames[i]);
  Repr sr = sv ? repr_of_slot(c, sv) : (Repr){ .as_ty = TY_POLY };
  Repr dr = dv ? repr_of_slot(c, dv) : (Repr){ .as_ty = TY_POLY };
  TyKind st = sr.as_ty == TY_UNKNOWN ? TY_POLY : sr.as_ty;
  TyKind dt = dr.as_ty == TY_UNKNOWN ? TY_POLY : dr.as_ty;
  int so = slot_is_oint(sv), d_o = slot_is_oint(dv);
  Buf ln; memset(&ln, 0, sizeof ln); buf_printf(&ln, "lv_%s", rename_local(s->pnames[i]));
  if (so && d_o) buf_puts(b, ln.p);
  else if (so && dt == TY_POLY) buf_printf(b, "%s(%s)", oint_box(st), ln.p);
  else if (so) buf_printf(b, "%s(%s)", oint_arg(st), ln.p);
  else if (d_o && st == TY_POLY) buf_printf(b, "%s(%s)", oint_unbox(dt), ln.p);
  else if (d_o && st == TY_NIL) buf_puts(b, oint_nil(dt));
  else if (d_o) buf_printf(b, "%s(%s)", oint_of(dt), ln.p);
  else if (dt == TY_POLY && st != TY_POLY) emit_boxed_text_h(c, st, sr.handle, ln.p, b);
  else if (st == TY_POLY && dt != TY_POLY) emit_unbox_text_h(c, dt, dr.handle, ln.p, b);
  else if (dt == TY_STRING && dr.handle && st == TY_STRING && !sr.handle) buf_printf(b, "sp_strface_h_bytes(%s)", ln.p);
  else if (dt == TY_STRING && !dr.handle && st == TY_STRING && sr.handle) buf_printf(b, "sp_strbuf_read(%s)", ln.p);
  else buf_puts(b, ln.p);
  free(ln.p);
}

/* (cls: the receiving class, which the object is built for: emit_ctor_rt_arg) */
static void emit_super_new_ctor(Compiler *c, int id, int ci, const char *rtid, Buf *b) {
  const NodeTable *nt = c->nt;
  ClassInfo *k = &c->classes[ci];
  /* (a reopened builtin exception has no struct of its own: its `self.new`
     typed an `sp_NoMethodError` the C side never declared, K-056) */
  if (k->is_struct || k->is_native_class || class_is_exc_reopen(c, ci))
    unsupported(c, id, "super in `self.new` of a Struct, Data, exception or native class");
  int initm = cplan_hook_target(c, -1, ci, "initialize", NULL);
  if (initm < 0 && class_is_exc_subclass(c, ci) && emit_super_exc_no_init(c, id, ci, b)) return;
  int argsn = nt_ref(nt, id, "arguments");
  int argc = 0; if (argsn >= 0) nt_arr(nt, argsn, "arguments", &argc);
  if (nt_kind(nt, id) == NK_ForwardingSuperNode) {
    Scope *s = comp_scope_of(c, id);
    int site_initm = cplan_hook_target(c, id, ci, "initialize", NULL);
    int alloc = ctor_site_allocates(c, id, ci, site_initm);
    int use_initm = alloc ? site_initm : initm;
    /* A pure forwarder -- `def self.new(*a, **k, &blk) ... super end` -- means
       exactly what `super(*a, **k, &blk)` means, and that spelling already
       compiles. Fill the constructor (or allocated initialize) from the rest
       array and the keyword-rest hash the wrapper is holding. Anything else
       mixed in (named parameters beside the splats) keeps the refusal: there
       is no one mapping then. */
    int ob = s->blk_param && s->blk_param[0] && !sp_streq(s->blk_param, "__sblk__");
    int fwd_only = (s->rest_idx >= 0 || s->kwrest_idx >= 0 || ob);
    if (fwd_only) {
      for (int i = 0; i < s->nparams; i++)
        if (i != s->rest_idx && i != s->kwrest_idx) { fwd_only = 0; break; }
    }
    if (fwd_only) { emit_super_new_forward(c, id, ci, s, use_initm, alloc, rtid, b); return; }
    if (s->rest_idx >= 0 || s->kwrest_idx >= 0 || ob)
      unsupported(c, id, "bare super in `self.new` with a rest, keyword-rest or block parameter");
    for (int i = 0; i < s->nparams; i++)
      if (s->pnames[i] && callee_param_is_declared_kwarg(c, s, s->pnames[i]))
        unsupported(c, id, "bare super in `self.new` with keyword parameters");
    Scope *is = use_initm >= 0 ? &c->scopes[use_initm] : NULL;
    if (alloc && is && is->yields)
      unsupported_feature(c, id, "bare super in `self.new` reaching a yielding non-constructor initialize");
    if (alloc && is && is->rest_idx >= 0 && is->kwrest_idx >= 0) {
      emit_super_new_entry_alloc(c, ci, s, is, 0, rtid, b);
      return;
    }
    int inp = is ? is->nparams : 0;
    int ireq = is ? is->nrequired : 0;
    if (alloc && is && (is->rest_idx >= 0 || is->kwrest_idx >= 0))
      unsupported_feature(c, id, "bare super in `self.new` reaching a non-constructor initialize with `*rest` or `**kwrest`");
    if (s->nparams > inp || s->nparams < ireq || (is && (is->rest_idx >= 0 || is->kwrest_idx >= 0))) {
      char am[128];
      arity_message(am, sizeof am, s->nparams, ireq, inp, NULL);
      buf_printf(b, "(sp_raise_cls(\"ArgumentError\", \"%s\"), %s)", am, default_value_from_compiler(c, ty_object(ci)));
      return;
    }
    if (alloc) {
      buf_puts(b, "({ ");
      int t = ctor_alloc_decl(c, ci, rtid, b);
      char *selftxt = use_initm >= 0 ? ctor_self_text(c, ci, use_initm, t) : NULL;
      const char *sv_cs = g_ctor_self, *sv_csd = g_ctor_self_deref;
      if (selftxt) { g_ctor_self = selftxt; g_ctor_self_deref = comp_ty_value_obj(c, ty_object(ci)) ? "." : "->"; }
      int uid = ++g_tmp, ren_base = g_nren;
      Buf args = {0};
      for (int i = 0; i < inp; i++) {
        /* Push renames for `self.new`'s forwarded params only once all of them
           have been read, so overlapping names like `self.new(a, b)` ->
           `initialize(b, a)` never shadow `self.new`'s own parameters. */
        if (i == s->nparams) {
          for (int j = 0; j < s->nparams; j++)
            if (is->pnames && is->pnames[j] && g_nren < MAX_RENAME) ren_push(is->pnames[j], "_snp%d_%d", uid, j);
        }
        const char *pn = is->pnames ? is->pnames[i] : NULL;
        LocalVar *dv = pn ? scope_local(is, pn) : NULL;
        Repr dr = dv ? repr_of_slot(c, dv) : (Repr){ .as_ty = TY_POLY };
        TyKind dt = dr.as_ty == TY_UNKNOWN ? TY_POLY : dr.as_ty;
        Buf apre = {0}, aval = {0};
        CgPre svp = cg_pre_enter(&apre, 0);
        emit_super_new_pos_arg(c, s, is, i, &aval);
        cg_pre_leave(svp);
        if (apre.p && apre.p[0]) buf_puts(b, apre.p);
        if (slot_is_oint(dv)) buf_puts(b, oint_ctype(dt));
        else emit_ctype_h(c, dt, dr.handle, b);
        buf_printf(b, " lv__snp%d_%d = %s; ", uid, i, aval.p ? aval.p : "0");
        if (!slot_is_oint(dv) && ty_gc_holds_refs(c, dt)) {
          char ln[48]; snprintf(ln, sizeof ln, "lv__snp%d_%d", uid, i);
          emit_gc_root_var_refs_h(c, dt, dr.handle, ln, b); buf_puts(b, " ");
        }
        buf_printf(&args, ", lv__snp%d_%d", uid, i);
        if (i >= s->nparams && pn && g_nren < MAX_RENAME) ren_push(pn, "_snp%d_%d", uid, i);
        free(apre.p); free(aval.p);
      }
      g_nren = ren_base;
      g_ctor_self = sv_cs; g_ctor_self_deref = sv_csd;
      free(selftxt);
      if (is && is->blk_param && is->blk_param[0] && !is->yields) {
        if (s->blk_param && s->blk_param[0]) buf_printf(&args, ", lv_%s", rename_local(s->blk_param));
        else buf_puts(&args, ", NULL");
      }
      ctor_init_call(c, ci, use_initm, t, args.p ? args.p : "", b);
      free(args.p);
      buf_printf(b, "_t%d; })", t);
      return;
    }
    int by_pf = is && is->yields && ctor_init_proc_form(c, ci) >= 0;
    buf_printf(b, "sp_%s_new%s(", k->c_name, by_pf ? "_blk" : "");
    const char *lead = emit_ctor_rt_arg(c, ci, rtid, b);
    for (int i = 0; i < inp; i++) {
      buf_puts(b, i ? ", " : lead);
      emit_super_new_pos_arg(c, s, is, i, b);
    }
    if (by_pf) {
      buf_puts(b, inp > 0 ? ", " : lead);
      if (s->blk_param && s->blk_param[0]) buf_printf(b, "lv_%s", rename_local(s->blk_param));
      else buf_puts(b, "NULL");
    }
    else emit_ctor_block_slot(c, id, initm, inp > 0 ? ", " : lead, b);
    buf_puts(b, ")");
    return;
  }
  /* A splat or a keyword splat carries a count nobody knows here:
     `super(*a, **k)` forwarding an empty rest and an empty kwrest is zero
     arguments at run time, and counting the two nodes raised ArgumentError
     on a call that is correct. */
  int sp_unknown_argc = 0;
  if (argsn >= 0) {
    int sac = 0; const int *sav = nt_arr(nt, argsn, "arguments", &sac);
    if (nt_argv_has(nt, sav, sac, NT_ARG_SPLAT | NT_ARG_KEYWORDS)) sp_unknown_argc = 1;
  }
  if (initm < 0 && argc > 0 && !sp_unknown_argc) {
    char am[128];
    arity_message(am, sizeof am, argc, 0, 0, NULL);
    buf_printf(b, "(sp_raise_cls(\"ArgumentError\", \"%s\"), %s)", am, default_value_from_compiler(c, ty_object(ci)));
    return;
  }
  /* (a version the constructor does not run: on the allocated object) */
  if (emit_ctor_site_alloc(c, id, ci, argsn, rtid, b)) return;
  if (initm >= 0 && ctor_needs_self_defaults(c, initm, sp_unknown_argc ? 0 : argc)) {
    emit_ctor_alloc_init(c, ci, initm, argsn, id, rtid, b);
    return;
  }
  if (emit_ctor_yield_inline(c, id, ci, rtid, b) || emit_ctor_new_with_proc(c, id, ci, rtid, b)) return;
  buf_printf(b, "sp_%s_new(", k->c_name);
  Buf ab; memset(&ab, 0, sizeof ab);
  const char *lead = emit_ctor_rt_arg(c, ci, rtid, &ab);
  if (initm >= 0) emit_args_filled(c, initm, argsn, lead, &ab);
  emit_ctor_block_slot(c, id, initm, ab.p && ab.p[0] ? ", " : "", &ab);
  buf_puts(b, ab.p ? ab.p : "");
  buf_puts(b, ")");
  free(ab.p);
}

/* `super` in a `self.new` whose ancestors define no class method `new` is
   Class#new: allocate the receiving class and run its initialize. A class
   with no descendant can only receive the call itself; otherwise the method
   takes the receiving class (cmethod_takes_self_cls) and each class it can
   be gets an arm, the result an object of the method's class, or boxed
   as the super's representation is (comp_super_class_new_boxed). */
void emit_super_class_new(Compiler *c, int id, Buf *b) {
  Scope *s = comp_scope_of(c, id);
  int own = s->class_id, nd = 0;
  const int *ds = comp_descendants(c, own, &nd);
  int nr = comp_new_receivers(c, own);
  /* A spliced class method already has the receiving class at its site;
     there is no function parameter _sp_cls in the enclosing body. */
  /* (the receiving class the object is built for: the method's, or the
     class value the splice's self holds) */
  char rid[256];
  const char *cls = ctor_rt_id(cmethod_takes_self_cls(c, s) ? cmethod_self_cls(c, s) : NULL, rid, sizeof rid);
  if (s->yields && g_self && g_emitting_class_id >= 0) {
    if (g_emitting_class_id != own) buf_printf(b, "(%s *)", class_ctype(c, own));
    emit_super_new_ctor(c, id, g_emitting_class_id, cls, b);
    return;
  }
  if (!nr) { emit_super_new_ctor(c, id, own, cls, b); return; }
  int boxed = repr_of(c, id).kind == RK_BOXED, rt = ++g_tmp;
  if (boxed) buf_printf(b, "({ sp_RbVal _t%d = sp_box_nil(); switch (", rt);
  else buf_printf(b, "({ %s *_t%d = NULL; switch (", class_ctype(c, own), rt);
  emit_class_value_key(c, -1, "_sp_cls", b); buf_puts(b, ") {");
  for (int d = -1; d < nd; d++) {
    int k = d < 0 ? own : ds[d];
    if (d >= 0 && !comp_new_receiver(c, k)) continue;
    /* (an argument's prelude runs in its arm alone: a splat's `shift` once) */
    Buf cb = {0}, pb = {0};
    CgPre sv_pre = cg_pre_enter(&pb, 0);
    emit_super_new_ctor(c, id, k, cls, &cb);
    cg_pre_leave(sv_pre);
    buf_printf(b, " case %d: { %s_t%d = ", k, pb.p ? pb.p : "", rt);
    if (!boxed) buf_printf(b, "(%s *)%s", class_ctype(c, own), cb.p ? cb.p : "NULL");
    else if (c->classes[k].is_value_type) buf_printf(b, "sp_box_vobj_%s(%s)", c->classes[k].c_name, cb.p ? cb.p : "");
    else { buf_printf(b, "sp_box_obj(%s, ", cb.p ? cb.p : "NULL"); arysub_box_id(c, ty_object(k), b); buf_puts(b, ")"); }
    buf_puts(b, "; } break;");
    free(cb.p); free(pb.p);
  }
  buf_printf(b, " default: break; } _t%d; })", rt);
}

/* The C text of `vnode` as the value of member `a` of a Struct/Data, in the
   member's own slot type: what sp_<S>_new takes for it, before any rooting. */
static void emit_struct_member_value(Compiler *c, ClassInfo *cls, int a, int vnode, Buf *mv) {
  const NodeTable *nt = c->nt;
  TyKind ivt = cls->ivar_types[a];
  int ivt_h = repr_ivar_is_handle(ivt);
  /* an empty `[]` member value has no element type of its own and
     would fall back to an IntArray, mismatching the member type that
     another construction fixed (#3359) */
  int mt_empty = ty_is_array(ivt) && !ty_is_obj_array(ivt) &&
                 nt_kind(nt, vnode) == NK_ArrayNode;
  if (mt_empty) { int en3 = 0; nt_arr(nt, vnode, "elements", &en3); mt_empty = (en3 == 0); }
  if (mt_empty) {
    const char *mk = (ivt == TY_POLY_ARRAY) ? "Poly" : array_kind(ivt);
    if (mk) buf_printf(mv, "sp_%sArray_new()", mk);
    else emit_expr(c, vnode, mv);
  }
  else if (ivt == TY_POLY && repr_of(c, vnode).kind != RK_BOXED) emit_boxed(c, vnode, mv);
  /* a String member a mutation reaches through another name: the handle */
  else if (ivt_h && repr_of(c, vnode).kind != RK_BOXED)
    emit_strbuf_ivar_store(c, vnode, mv);
  /* The reverse of that box: a POLY value into a CONCRETE member
     slot. A member name a second class also defines makes the read
     a poly dispatch, whose value is an sp_RbVal, while the
     synthesized constructor's parameter is the member's own C type
     -- so the call did not compile, naming a line in
     <spinel-synthesized> (#4348). */
  else if (!ty_is_untyped(ivt) &&
           repr_of(c, vnode).kind == RK_BOXED) {
    Buf pv; memset(&pv, 0, sizeof pv);
    emit_expr(c, vnode, &pv);
    emit_unbox_text_h(c, ivt, ivt_h, pv.p ? pv.p : "sp_box_nil()", mv);
    free(pv.p);
  }
  /* an unresolved call's raise token is an sp_RbVal; coerce it to
     the member's slot type as every ordinary argument site does, or
     the C build stops at a line past the file's end with neither
     the method nor the call named (#4216). A non-token value
     emits unchanged. */
  /* a nil member value into a scalar slot is the slot's nil
     (the member joined nil with an Integer or a Float) */
  else if ((ty_is_int_or_float(ivt)) &&
           (nt_kind(nt, vnode) == NK_NilNode || repr_as_ty(c, vnode) == TY_NIL)) {
    /* a member with a nil bit takes 0, the bit set after the construction
       (emit_struct_new_call); one without has the slot's own nil */
    if (ivar_has_nilbit(c, (int)(cls - c->classes), a)) {
      if (nt_kind(nt, vnode) != NK_NilNode) { buf_puts(mv, "((void)("); emit_expr_for_effect(c, vnode, mv); buf_puts(mv, "), "); }
      buf_puts(mv, ivt == TY_FLOAT ? "0.0" : "0");
      if (nt_kind(nt, vnode) != NK_NilNode) buf_puts(mv, ")");
    }
    else emit_expr_slot(c, vnode, ivt, mv);
  }
  else emit_unresolved_coerced(c, vnode, ivt, mv);
}

/* `vnode` as member `a`, evaluated into a rooted temp of the member's type
   in g_pre, where the arguments of a construction run ahead of the check
   on them. Returns the temp's id. */
static int emit_struct_member_temp(Compiler *c, ClassInfo *cls, int a, int vnode) {
  TyKind mt = cls->ivar_types[a];
  int mt_h = repr_ivar_is_handle(mt);
  Buf lv; memset(&lv, 0, sizeof lv); emit_struct_member_value(c, cls, a, vnode, &lv);
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_ctype_h(c, mt, mt_h, g_pre);
  buf_printf(g_pre, " _t%d = %s;", t, lv.p ? lv.p : mt_h ? "NULL" : default_value_from_compiler(c, mt));
  if (mt == TY_POLY) buf_printf(g_pre, " SP_GC_ROOT_RBVAL(_t%d);", t);
  else if (mt == TY_STR_RANGE) buf_printf(g_pre, " SP_GC_ROOT_SRANGE(_t%d);", t);
  else if (comp_ty_value_obj(c, mt)) { buf_puts(g_pre, " "); emit_gc_root_tmp_refs(c, mt, t, g_pre); }
  else if (needs_root(mt)) buf_printf(g_pre, " SP_GC_ROOT(_t%d);", t);
  buf_puts(g_pre, "\n");
  free(lv.p);
  return t;
}

/* True when the literal keywords of `kwh` into the Data or Struct `cls`
   bind only at run time, from the constructor's merged hash: a key that is
   not a Symbol names its member there -- a String by name, a Struct's
   other key by index -- and a member's key written twice binds its last
   value, every value evaluated in source order, as CRuby binds them. */
static int struct_kw_binds_late(Compiler *c, ClassInfo *cls, int kwh) {
  const NodeTable *nt = c->nt;
  int n = 0; const int *el = nt_arr(nt, kwh, "elements", &n);
  for (int e = 0; e < n; e++) {
    if (nt_kind(nt, el[e]) != NK_AssocNode) continue;
    int key = nt_ref(nt, el[e], "key");
    if (nt_kind(nt, key) != NK_SymbolNode) return 1;
    const char *kn = nt_str(nt, key, "value");
    char ivn[256]; snprintf(ivn, sizeof ivn, "@%s", kn);
    if (comp_member_index(cls, ivn) < 0) continue;
    for (int e2 = e + 1; e2 < n; e2++) {
      int k2 = nt_ref(nt, el[e2], "key");
      if (nt_kind(nt, el[e2]) == NK_AssocNode && nt_kind(nt, k2) == NK_SymbolNode &&
          sp_streq(nt_str(nt, k2, "value"), kn)) return 1;
    }
  }
  return 0;
}
/* The keywords of a Data or Struct construction, `kwh`, merged in source
   order into one hash that takes any key (emit_ds_hash_merge), boxed into
   a rooted temp: its id. */
int emit_struct_kw_hash(Compiler *c, int kwh) {
  TyKind mty; int mh = emit_ds_hash_merge(c, kwh, 1, &mty);
  char mhn[32]; snprintf(mhn, sizeof mhn, "_t%d", mh);
  int ht = ++g_tmp;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_RbVal _t%d = ", ht);
  emit_boxed_text(c, mty, mhn, g_pre);
  buf_printf(g_pre, "; SP_GC_ROOT_RBVAL(_t%d);\n", ht);
  return ht;
}
/* The keyword hash in temp `ht` checked against the members of `cls` as
   CRuby checks it (sp_kw_splat_check), which leaves in `ht` the hash the
   members read. With `kwh`, a member one of its literal keys names is
   given; with -1 every key is in the hash. */
static void emit_struct_kw_check(Compiler *c, ClassInfo *cls, int ht, int kwh) {
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "_t%d = sp_kw_splat_check(_t%d, (const char *const[]){", ht, ht);
  for (int a = 0; a < cls->nmembers; a++) buf_printf(g_pre, "%s\"%s\"", a ? ", " : "", cls->ivars[a] + 1);
  if (cls->nmembers == 0) buf_puts(g_pre, "\"\"");
  buf_puts(g_pre, "}, ");
  buf_printf(g_pre, "%d, (const unsigned char[]){", cls->nmembers);
  for (int a = 0; a < cls->nmembers; a++)
    buf_printf(g_pre, "%s%d", a ? ", " : "", kwh >= 0 && struct_kwarg_value(c, kwh, cls->ivars[a] + 1) >= 0);
  if (cls->nmembers == 0) buf_puts(g_pre, "0");
  buf_printf(g_pre, "}, %d);\n", cls->is_data ? 1 : 0);
}
/* Member `a` of `cls` read out of the keyword hash in temp `ht`, in the
   type every key that may name it brings (struct_new_types_members): nil
   when no key names it or the last one is nil. */
/* the keyword hash temp the last struct construction read its members
   from (emit_struct_kw_member), for emit_struct_new_call to set the nil
   bits of the members it left nil; -1 when none */
static int g_struct_kw_ht = -1;
void emit_struct_kw_member(Compiler *c, ClassInfo *cls, int a, int ht, Buf *b) {
  char gv[256];
  snprintf(gv, sizeof gv, "sp_kw_member_val(_t%d, \"%s\")", ht, cls->ivars[a] + 1);
  /* the generated constructor takes a number member plain: a member with a
     nil bit takes the value (its nil bit set after construction from the
     same hash), one without raises for nil */
  if (oint_kind(cls->ivar_types[a]) && ivar_has_nilbit(c, (int)(cls - c->classes), a)) {
    buf_printf(b, "%s(%s).v", oint_unbox(cls->ivar_types[a]), gv);
    g_struct_kw_ht = ht;
  }
  else if (oint_kind(cls->ivar_types[a])) emit_unbox_text(c, cls->ivar_types[a], gv, b);
  else { TyKind ivt = cls->ivar_types[a]; emit_unbox_nilable_text_h(c, ivt, repr_ivar_is_handle(ivt), gv, b); }
}
/* Argument arg run for its effect into b as a statement (then `inc`,
   when not NULL). The setup lines its emission hoists (g_pre) go into b
   too, just ahead of it: the arguments run in their order, as CRuby runs
   them. */
static void emit_arg_effect_stmt(Compiler *c, int arg, const char *inc, Buf *b) {
  Buf vb, *sv = g_pre;
  memset(&vb, 0, sizeof vb);
  g_pre = b;
  emit_boxed(c, arg, &vb);
  g_pre = sv;
  buf_printf(b, "(void)(%s); %s", vb.p ? vb.p : "0", inc ? inc : "");
  free(vb.p);
}
/* The arguments argv of a call into a callee that takes none of them
   (BasicObject's initialize, a keyword_init Struct's positionals), run in
   order into b as statements, then CRuby's ArgumentError for the count
   they pass: each splat's elements (any explicit operand boxed through
   sp_splat_to_array when !always), and keywords one Hash where they hold
   a key, a `**` spread's counted as it runs. With always, raised whatever
   the count; else for a count past none. 0, emitting nothing, where an
   anonymous splat has no enclosing rest (splat_operand_ok) and !always. b
   is a statement context: what an argument's emission hoists goes into it
   just before that argument, so a keyword Hash built ahead of the call
   no longer runs before the positionals. */
static int emit_no_param_arity(Compiler *c, const int *argv, int argc, int always, Buf *b) {
  const NodeTable *nt = c->nt;
  int dyn = 0;
  for (int e2 = 0; e2 < argc; e2++) {
    int ak = nt_kind(nt, argv[e2]);
    if (ak == NK_SplatNode) {
      int op = nt_ref(nt, argv[e2], "expression");
      if (op < 0 ? !splat_operand_ok(c, argv[e2])
                 : always && splat_literal_elements(nt, op, NULL) < 0 && !splat_operand_ok(c, op)) {
        dyn = -1;
        break;
      }
      dyn = 1;
    }
    else if (ak == NK_KeywordHashNode && kwh_only_spreads(nt, argv[e2])) dyn = 1;
  }
  if (dyn < 0 && !always) return 0;
  if (dyn <= 0) {
    for (int e2 = 0; e2 < argc; e2++) emit_arg_effect_stmt(c, argv[e2], NULL, b);
    if (!argc && !always) return 1;
    char am[128];
    arity_message(am, sizeof am, argc, 0, 0, NULL);
    buf_puts(b, "sp_raise_cls(\"ArgumentError\", ");
    emit_str_literal(b, am);
    buf_puts(b, ")");
    return 1;
  }
  int tg = ++g_tmp;
  char inc[32]; snprintf(inc, sizeof inc, "_t%d++; ", tg);
  buf_printf(b, "sp_int _t%d = 0; ", tg);
  for (int e2 = 0; e2 < argc; e2++) {
    int ak = nt_kind(nt, argv[e2]);
    if (ak != NK_SplatNode && !(ak == NK_KeywordHashNode && kwh_only_spreads(nt, argv[e2]))) {
      emit_arg_effect_stmt(c, argv[e2], inc, b);
      continue;
    }
    int op = ak == NK_SplatNode ? nt_ref(nt, argv[e2], "expression") : -1;
    const int *lel = NULL;
    int nl = ak == NK_SplatNode ? splat_literal_elements(nt, op, &lel) : -1;
    for (int e = 0; e < nl; e++) emit_arg_effect_stmt(c, lel[e], inc, b);
    if (nl >= 0) continue;
    /* (a spread counted as it runs: its hoisted setup goes ahead of it in b too) */
    Buf kb, *sv = g_pre;
    memset(&kb, 0, sizeof kb);
    g_pre = b;
    if (ak == NK_SplatNode) emit_splat_operand_array(c, op >= 0 ? op : argv[e2], &kb);
    int kw = ak != NK_SplatNode && emit_kwh_spread_arg(c, argv[e2], &kb);
    g_pre = sv;
    if (ak == NK_SplatNode) buf_printf(b, "_t%d += sp_PolyArray_length(%s); ", tg, kb.p ? kb.p : "");
    else if (kw) buf_printf(b, "_t%d += sp_poly_length(%s) > 0; ", tg, kb.p);
    free(kb.p);
  }
  char gv[32]; snprintf(gv, sizeof gv, "_t%d", tg);
  if (always) emit_arity_raise(b, gv, 0, 0, NULL);
  else emit_arity_check(b, gv, 0, 0, NULL);
  return 1;
}
/* What a Data or Struct construction `ci.new(argv)` answers before its
   members bind, where its generated constructor builds it (`kwh` its sole
   keyword hash, or -1 when it has none or a keyword_init: false Struct
   takes it as a positional): a call CRuby refuses raises its
   ArgumentError once every argument has run, and a positional `*` spreads
   across the members. Emits the whole construction and answers 1 for
   those; otherwise answers 0, emitting nothing, with the count of
   literal keys naming no member in `*nunk` and whether the keywords bind
   late (struct_kw_binds_late) in `*late`. The receiver `S.new(...)` and
   the bare `new` of a class method share it. */
int emit_struct_new_early(Compiler *c, int ci, int argc, const int *argv, int kwh,
                                 int *nunk_out, int *late_out, Buf *b) {
  const NodeTable *nt = c->nt;
  ClassInfo *cls = &c->classes[ci];
  int kw_splat = nt_hash_has_splat(nt, kwh);
  /* a keyword_init Struct takes keywords and nothing else: CRuby answers
     "wrong number of arguments" for a positional call, where these were
     being bound to the members in order. A splat's count is the run time's
     (`K.new(*[])` is no argument): the spread below checks it. */
  int spreads = nt_argv_has_splat(nt, argv, argc);
  for (int a = 0; spreads && a < argc; a++)
    if (nt_kind(nt, argv[a]) == NK_SplatNode) {
      int op = nt_ref(nt, argv[a], "expression");
      if (!splat_operand_ok(c, op >= 0 ? op : argv[a])) spreads = 0;
    }
  if (kwh < 0 && argc > 0 && cls->kw_init > 0 && !cls->is_data && !spreads) {
    /* The count CRuby gives is that of the arguments the call really
       passes: keywords are one Hash when they hold a key (`S.new(1,
       **nil)` is given 1). With a `**` among them it is counted as they
       run. */
    buf_puts(b, "({ ");
    emit_no_param_arity(c, argv, argc, 1, b);
    buf_printf(b, "; (sp_%s *)0; })", cls->c_name);
    return 1;
  }
  /* a keyword whose name is not a member is an ArgumentError for Data and
     for a Struct taking keywords -- keyword_init: true, or unspecified
     with keywords alone (#3079). Every argument is evaluated first, in
     order, and each such key is named in CRuby's words: Data's
     `unknown keyword: :z` / `unknown keywords: :z, :w`, a Struct's
     `unknown keywords: z, w`; a key written twice is named once, where
     it last appears, and a Data member no key names is missing ahead of
     them all. Beside a `**` the keys it brings, and so a Data
     member none names, are known only at run time, where CRuby names a
     missing member ahead of an unknown key: such a key goes into the
     merged hash the run-time check judges (below), as does a literal
     key that is not a Symbol (struct_kw_binds_late). */
  int nunk = 0, nonsym = 0;
  if (kwh >= 0 && cls->kw_init != -1) {
    int data_words = cls->is_data;
    int nke = 0; const int *elke = nt_arr(nt, kwh, "elements", &nke);
    Buf unk; memset(&unk, 0, sizeof unk);
    int plain = 1;
    const char **unames = sp_xmalloc(sizeof(char *) * (size_t)(nke > 0 ? nke : 1));
    size_t *ulens = sp_xmalloc(sizeof(size_t) * (size_t)(nke > 0 ? nke : 1));
    int cut = 0;
    for (int e = 0; e < nke; e++) {
      if (nt_kind(nt, elke[e]) != NK_AssocNode) continue;
      int key = nt_ref(nt, elke[e], "key");
      NodeKind kty_k = nt_kind(nt, key);
      const char *kn = (kty_k == NK_SymbolNode) ? nt_str(nt, key, "value") : NULL;
      if (!kn) { nonsym = 1; continue; }
      /* (a key with a NUL byte, `"a\0": 1`, is no member's name) */
      size_t klen = nt_str_len(nt, key, "value");
      int nul = strlen(kn) != klen;
      char ivn[256]; snprintf(ivn, sizeof ivn, "@%s", kn);
      if (!nul && comp_member_index(cls, ivn) >= 0) continue;
      int seen = 0;
      for (int e2 = e + 1; e2 < nke && !seen; e2++) {
        int k2 = nt_ref(nt, elke[e2], "key");
        seen = k2 >= 0 && nt_kind(nt, k2) == NK_SymbolNode &&
               nt_str_len(nt, k2, "value") == klen && !memcmp(nt_str(nt, k2, "value"), kn, klen);
      }
      if (seen) continue;
      if (data_words && (nul || !sym_name_plain(kn))) plain = 0;
      unames[nunk] = kn;
      ulens[nunk] = klen;
      /* (a Struct's message is a C string in CRuby: it ends at the NUL) */
      if (!cut) buf_printf(&unk, "%s%s%s", nunk ? ", " : "", data_words ? ":" : "", kn);
      if (nul) cut = 1;
      nunk++;
    }
    if (nunk && !kw_splat && !nonsym) {
      buf_puts(b, "({ ");
      for (int e2 = 0; e2 < nke; e2++) {
        /* a computed key runs before its value, as in CRuby */
        int kk = nt_ref(nt, elke[e2], "key");
        if (kk >= 0 && nt_kind(nt, kk) != NK_SymbolNode && nt_kind(nt, kk) != NK_StringNode) {
          buf_puts(b, "(void)("); emit_boxed(c, kk, b); buf_puts(b, "); ");
        }
        int vv = nt_ref(nt, elke[e2], "value");
        if (vv >= 0) { buf_puts(b, "(void)("); emit_boxed(c, vv, b); buf_puts(b, "); "); }
      }
      /* A Data names a member no key names ahead of any unknown key,
         as CRuby checks the missing ones first; a Struct has no missing
         member. Known here when every key is a Symbol literal. */
      Buf miss; memset(&miss, 0, sizeof miss);
      int nmiss = 0, sym_keys = nt_kwh_symbol_keys(nt, kwh);
      for (int a = 0; cls->is_data && sym_keys && a < cls->nmembers; a++)
        if (struct_kwarg_value(c, kwh, cls->ivars[a] + 1) < 0)
          buf_printf(&miss, "%s:%s", nmiss++ ? ", " : "", cls->ivars[a] + 1);
      /* The names go into a C string literal, escaped. Data names a key
         by its inspect, which quotes one that is not a plain identifier
         (`:"q\"z"`); that one is inspected at run time. */
      const char *pl = (nunk > 1 || !data_words) ? "s" : "";
      buf_puts(b, "sp_raise_cls(\"ArgumentError\", ");
      if (nmiss) {
        char km[1024];
        kw_error_message(km, sizeof km, "missing", nmiss, miss.p);
        emit_str_literal(b, km);
      }
      else if (plain) {
        /* a Struct's own wording is always plural (rb_struct_initialize_m) */
        char km[1024];
        kw_error_message(km, sizeof km, "unknown", *pl ? 2 : 1, unk.p);
        emit_str_literal(b, km);
      }
      else {
        buf_printf(b, "sp_sprintf(\"unknown keyword%s: ", pl);
        for (int u = 0; u < nunk; u++) buf_puts(b, u ? ", %s" : "%s");
        buf_puts(b, "\"");
        for (int u = 0; u < nunk; u++) {
          if (strlen(unames[u]) != ulens[u]) {
            char iv[300]; kw_key_inspect_n(unames[u], ulens[u], 1, iv, sizeof iv);
            buf_puts(b, ", "); emit_str_literal(b, iv);
            continue;
          }
          buf_puts(b, ", sp_sym_inspect_name(");
          emit_str_literal(b, unames[u]);
          buf_puts(b, ")");
        }
        buf_puts(b, ")");
      }
      buf_printf(b, "); (sp_%s *)0; })", cls->c_name);
      free(unk.p); free(unames); free(ulens); free(miss.p);
      return 1;
    }
    free(unk.p); free(unames); free(ulens);
  }
  int late = kwh >= 0 && cls->kw_init != -1 && struct_kw_binds_late(c, cls, kwh);
  /* `X.new(*arr)`: a sole positional splat spreads the array across the
     members at run time -- static arity can't see the count, so it would
     otherwise raise ArgumentError. Data requires an exact count; Struct
     nil-fills a short array and rejects a long one. (#2971) */
  {
    int psplat = (kwh < 0 && argc == 1 &&
                  nt_kind(nt, argv[0]) == NK_SplatNode) ? nt_ref(nt, argv[0], "expression") : -1;
    int kwi = cls->kw_init > 0 && !cls->is_data;
    /* any operand with an array form, as the gather takes it: `S.new(*[])`
       and `S.new(*nil)` bound the splat as one member */
    if (psplat >= 0 && splat_operand_ok(c, psplat)) {
      emit_struct_splat_new(c, cls, psplat, kwi, b);
      return 1;
    }
    if (kwh < 0 && argc > 1 && nt_argv_has_splat(nt, argv, argc) &&
        emit_struct_mixed_splat_new(c, cls, argv, argc, kwi, b))
      return 1;
  }
  /* Data.new validates its arguments strictly (unlike Struct, which
     nil-fills): exact positional count, or a keyword for every member and
     no extras; a mix of positional and keyword is an error. A `**splat`
     has non-literal keys, so its check is deferred to run time (#2661),
     as is that of the other keywords the merged hash below takes. */
  if (cls->is_data) {
    int mixed = 0;
    for (int a = 0; kwh < 0 && a < argc; a++)
      if (nt_kind(nt, argv[a]) == NK_KeywordHashNode) mixed = 1;
    int bad = 0;
    if (!kw_splat && !late) {
      if (kwh < 0) bad = mixed || argc != cls->nmembers;
      else {
        int present = 0;
        for (int a = 0; a < cls->nmembers; a++)
          if (struct_kwarg_value(c, kwh, cls->ivars[a] + 1) >= 0) present++;
        int nk1; nt_arr(nt, kwh, "elements", &nk1);
        bad = present != cls->nmembers || nk1 != cls->nmembers;
      }
    }
    if (bad) {
      /* Every argument runs first, in order, a `**` operand converting
         where it stands, and the error is CRuby's: positionals beside
         keywords are `wrong number of arguments (given N, expected 0)`,
         the keywords counting as one Hash; positionals alone are too
         many, `(given N, expected 0..M)`, or too few, and the members
         they leave are missing, as are those keywords alone leave
         unnamed. Keywords that
         are only `**` operands count only when a key comes out of them
         at run time; with none the positionals stand alone, and build
         the Data when they are all its members. A positional `*` leaves
         the count unknown. */
      int npos = kwh >= 0 ? 0 : argc - mixed, lit_kw = 0, spread = 0;
      for (int a = 0; a < argc; a++) {
        if (nt_kind(nt, argv[a]) == NK_SplatNode) spread = 1;
        int nk2 = 0; const int *els2 = nt_kind(nt, argv[a]) == NK_KeywordHashNode ? nt_arr(nt, argv[a], "elements", &nk2) : NULL;
        for (int i = 0; i < nk2; i++) if (nt_kind(nt, els2[i]) == NK_AssocNode) lit_kw = 1;
      }
      Buf msg; memset(&msg, 0, sizeof msg);
      if (spread) buf_puts(&msg, "wrong number of arguments");
      else if (mixed && lit_kw) {
        char am[128];
        arity_message(am, sizeof am, npos + 1, 0, 0, NULL);
        buf_puts(&msg, am);
      }
      else if (kwh < 0) {
        char am[512];
        if (ctor_arity_error(c, ci, -1, npos, am, sizeof am)) buf_puts(&msg, am);
        /* a Data of no members, which ctor_arity_error leaves alone */
        else if (npos > cls->nmembers) {
          char am[128];
          arity_message(am, sizeof am, npos, 0, 0, NULL);
          buf_puts(&msg, am);
        }
      }
      else {
        Buf miss; memset(&miss, 0, sizeof miss);
        int nmiss = 0;
        for (int a = 0; a < cls->nmembers; a++)
          if (struct_kwarg_value(c, kwh, cls->ivars[a] + 1) < 0)
            buf_printf(&miss, "%s:%s", nmiss++ ? ", " : "", cls->ivars[a] + 1);
        char km[1024];
        if (nmiss) { kw_error_message(km, sizeof km, "missing", nmiss, miss.p); buf_puts(&msg, km); }
        else buf_puts(&msg, "wrong number of arguments");
        free(miss.p);
      }
      if (mixed && !lit_kw && !spread) {
        int *pt = sp_xcalloc((size_t)(npos > 0 ? npos : 1), sizeof(int));
        for (int a = 0; a < npos; a++) {
          if (a < cls->nmembers) { pt[a] = emit_struct_member_temp(c, cls, a, argv[a]); continue; }
          Buf ev; memset(&ev, 0, sizeof ev); emit_boxed(c, argv[a], &ev);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", ev.p ? ev.p : "0");
          free(ev.p);
        }
        TyKind mty; int mh = emit_ds_hash_merge(c, argv[npos], 1, &mty);
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "if (sp_PolyPolyHash_length(_t%d)) sp_raise_cls(\"ArgumentError\", ", mh);
        char am[128];
        arity_message(am, sizeof am, npos + 1, 0, 0, NULL);
        emit_str_literal(g_pre, am);
        buf_puts(g_pre, ");\n");
        if (msg.p) {
          emit_indent(g_pre, g_indent);
          buf_puts(g_pre, "sp_raise_cls(\"ArgumentError\", ");
          emit_str_literal(g_pre, msg.p);
          buf_puts(g_pre, ");\n");
        }
        emit_struct_members_ctor_name(c, (int)(cls - c->classes), b);
        buf_puts(b, "(");
        for (int a = 0; a < cls->nmembers; a++) {
          if (a) buf_puts(b, ", ");
          if (!msg.p) buf_printf(b, "_t%d", pt[a]);
          else buf_puts(b, default_value_from_compiler(c, cls->ivar_types[a]));
        }
        buf_puts(b, ")");
        free(pt); free(msg.p);
        return 1;
      }
      buf_puts(b, "({ ");
      for (int a = 0; a < argc; a++) {
        if (nt_kind(nt, argv[a]) != NK_KeywordHashNode) {
          buf_puts(b, "(void)("); emit_boxed(c, argv[a], b); buf_puts(b, "); ");
          continue;
        }
        int nk2; const int *els2 = nt_arr(nt, argv[a], "elements", &nk2);
        for (int i = 0; i < nk2; i++) {
          /* a computed key runs before its value, as in CRuby */
          int kk = nt_ref(nt, els2[i], "key"), vv = nt_ref(nt, els2[i], "value");
          if (kk >= 0 && nt_kind(nt, kk) != NK_SymbolNode && nt_kind(nt, kk) != NK_StringNode) {
            buf_puts(b, "(void)("); emit_boxed(c, kk, b); buf_puts(b, "); ");
          }
          if (vv >= 0 && nt_kind(nt, els2[i]) == NK_AssocSplatNode) emit_kw_splat_operand_inline(c, vv, b);
          else if (vv >= 0) { buf_puts(b, "(void)("); emit_boxed(c, vv, b); buf_puts(b, "); "); }
        }
      }
      buf_puts(b, "sp_raise_cls(\"ArgumentError\", ");
      emit_str_literal(b, msg.p);
      buf_puts(b, "); ");
      emit_struct_members_ctor_name(c, (int)(cls - c->classes), b);
      buf_puts(b, "(");
      for (int a = 0; a < cls->nmembers; a++) { if (a) buf_puts(b, ", "); buf_puts(b, default_value_from_compiler(c, cls->ivar_types[a])); }
      buf_puts(b, "); })");
      free(msg.p);
      return 1;
    }
  }
  /* A Struct's trailing `**` spreads alone are one more positional
     member when they hold a key at run time and none when they are
     empty: `S.new(1, **{})` is `S.new(1)`. */
  int spread_tail = kwh < 0 && argc > 1 && !cls->is_data && cls->kw_init != 1 &&
                    kwh_only_spreads(c->nt, argv[argc - 1]);
  /* more positional args than members is a struct-size ArgumentError
     (fewer are allowed for Struct: nil fill); evaluate args first for
     any side effects, then raise before constructing */
  if (kwh < 0 && argc > cls->nmembers && !(spread_tail && argc - 1 == cls->nmembers)) {
    buf_puts(b, "({ ");
    for (int a2 = 0; a2 < argc; a2++) { buf_puts(b, "(void)("); emit_boxed(c, argv[a2], b); buf_puts(b, "); "); }
    buf_puts(b, "sp_raise_cls(\"ArgumentError\", (&(\"\\xff\" \"struct size differs\")[1])); ");
    emit_struct_members_ctor_name(c, (int)(cls - c->classes), b);
    buf_puts(b, "(");
    for (int a2 = 0; a2 < cls->nmembers; a2++) {
      if (a2) buf_puts(b, ", ");
      buf_puts(b, default_value_from_compiler(c, cls->ivar_types[a2]));
    }
    buf_puts(b, "); })");
    return 1;
  }
  *nunk_out = nunk;
  *late_out = late;
  return 0;
}
/* `S.new(...)` on a Struct or Data class `ci`: its own initialize, or the
   generated constructor taking the members positionally or by keyword. A
   Class-value `new` builds each Struct arm with it, as the constant form
   builds the one class. */
/* Do the literal keys of `kwh` name members of `cls` out of the members'
   order, which is the order emit_struct_new_call renders them in? */
static int struct_kwh_out_of_order(Compiler *c, const ClassInfo *cls, int kwh) {
  const NodeTable *nt = c->nt;
  int n = 0, last = -1;
  const int *els = kwh >= 0 ? nt_arr(nt, kwh, "elements", &n) : NULL;
  for (int i = 0; i < n; i++) {
    int key = nt_kind(nt, els[i]) == NK_AssocNode ? nt_ref(nt, els[i], "key") : -1;
    const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
    for (int a = 0; kn && a < cls->nmembers; a++) {
      if (!sp_streq(cls->ivars[a] + 1, kn)) continue;
      if (a < last) return 1;
      last = a;
      break;
    }
  }
  return 0;
}

static int emit_struct_new_call_members(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b);
/* Struct.new / Data.new: the members, constructed by
   emit_struct_new_call_members. A member with a nil bit (an Integer or Float
   member some construction leaves nil) takes its argument's value, and the
   bit is set after the construction where the argument was nil -- or where
   the construction leaves the member out (`S.new(1)` of two). The
   constructor keeps its plain signature. */
int emit_struct_new_call(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  ClassInfo *cls = &c->classes[ci];
  int scust = cplan_hook_target(c, id, ci, "initialize", NULL);
  if (scust >= 0 && c->scopes[scust].reachable) return emit_struct_new_call_members(c, id, ci, argc, argv, b);
  int kwh = (argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode && cls->kw_init != -1) ? argv[0] : -1;
  int ok_plain = 1;
  if (nt_argv_has(nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK)) ok_plain = 0;
  int kn = 0; const int *ke = kwh >= 0 ? nt_arr(nt, kwh, "elements", &kn) : NULL;
  /* (a computed key names its member only at run time) */
  for (int e = 0; e < kn; e++)
    if (nt_kind(nt, ke[e]) != NK_AssocNode || nt_kind(nt, nt_ref(nt, ke[e], "key")) != NK_SymbolNode) ok_plain = 0;
  int otmp[64], omem[64], on = 0, unset[64], un = 0;
  int bind0 = -1;
  /* the members that take an argument with its nil, by member; the
     argument values in source order (a keyword hash's, or the positional
     ones) */
  int mval[64]; for (int m = 0; m < 64; m++) mval[m] = -1;
  for (int m = 0; ok_plain && m < cls->nmembers && m < 64; m++) {
    if (!oint_kind(cls->ivar_types[m]) || !ivar_has_nilbit(c, ci, m)) continue;
    int v = -1;
    if (kwh >= 0) {
      for (int e = 0; e < kn; e++) {
        int key = nt_ref(nt, ke[e], "key");
        const char *kv = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
        if (kv && sp_streq(kv, cls->ivars[m] + 1)) v = nt_ref(nt, ke[e], "value");
      }
      if (v < 0 && !cls->is_data) { unset[un++] = m; continue; }
    }
    else if (m < argc) v = argv[m];
    else { if (!cls->is_data) unset[un++] = m; continue; }
    if (v < 0) continue;
    /* a nil (literal or typed) member: 0 in the constructor, the bit set */
    if (nt_kind(nt, v) == NK_NilNode || repr_as_ty(c, v) == TY_NIL) { unset[un++] = m; continue; }
    int boxed = repr_of(c, v).kind == RK_BOXED;
    if (!repr_has_opt(c, v) && !boxed) continue;
    mval[m] = v;
  }
  int sv[64], sn = 0;
  if (ok_plain) {
    if (kwh >= 0) { for (int e = 0; e < kn && sn < 64; e++) sv[sn++] = nt_ref(nt, ke[e], "value"); }
    else for (int a = 0; a < argc && sn < 64; a++) sv[sn++] = argv[a];
  }
  /* A member argument with a side effect is held too, and so is every
     argument with one ahead of it: they run in their source order, ahead of
     the construction, as CRuby runs them (`D.new(a: f(0), b: g)`) */
  int last_eff = -1;
  for (int i = 0; i < sn; i++)
    for (int m = 0; m < cls->nmembers && m < 64; m++)
      if (mval[m] == sv[i] && subtree_has_side_effect(c, sv[i])) last_eff = i;
  for (int i = 0; i < sn; i++) {
    int v = sv[i], m = -1;
    for (int q = 0; q < cls->nmembers && q < 64; q++) if (mval[q] == v) m = q;
    if (m < 0) {
      /* a plain argument with a side effect ahead of a held member one */
      if (i > last_eff || !subtree_has_side_effect(c, v)) continue;
      Repr vr = repr_of(c, v);
      TyKind vt = vr.as_ty;
      int t = ++g_tmp;
      Buf vb; memset(&vb, 0, sizeof vb); emit_expr(c, v, &vb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "__typeof__(%s) _t%d = %s;", vb.p ? vb.p : "0", t, vb.p ? vb.p : "0");
      if (vr.kind == RK_BOXED) buf_printf(g_pre, " SP_GC_ROOT_RBVAL(_t%d);", t);
      else if (vt == TY_STRING) buf_printf(g_pre, " SP_GC_ROOT_STR(_t%d);", t);
      else if (comp_ty_value_obj(c, vt)) { buf_puts(g_pre, " "); emit_gc_root_tmp_refs(c, vt, t, g_pre); }
      else if (needs_root(vt)) buf_printf(g_pre, " SP_GC_ROOT(_t%d);", t);
      buf_puts(g_pre, "\n");
      free(vb.p);
      int sl = view_bind_temp(v, t);
      if (bind0 < 0) bind0 = sl;
      continue;
    }
    if (subtree_has_side_effect(c, v) && i > last_eff) continue;
    int boxed = repr_of(c, v).kind == RK_BOXED;
    int t = ++g_tmp;
    /* the value first, into its own buffer: a prelude it needs (an Array
       literal it reads an element of) goes ahead of the declaration */
    Buf ob; memset(&ob, 0, sizeof ob);
    emit_oint_expr(c, v, cls->ivar_types[m], &ob);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(cls->ivar_types[m]), t, ob.p ? ob.p : oint_nil(cls->ivar_types[m]));
    free(ob.p);
    /* a boxed argument is read back boxed by the member's unbox: its value */
    int sl = boxed ? view_bind(v, "%s(_t%d.v)", cls->ivar_types[m] == TY_FLOAT ? "sp_box_float" : "sp_box_int", t)
                   : view_bind(v, "_t%d.v", t);
    if (bind0 < 0) bind0 = sl;
    otmp[on] = t; omem[on] = m; on++;
  }
  /* (a member argument the positional / keyword walk above did not reach --
     a value listed twice -- keeps the plain path) */
  Buf inner; memset(&inner, 0, sizeof inner);
  int sv_kwht = g_struct_kw_ht; g_struct_kw_ht = -1;
  int r = emit_struct_new_call_members(c, id, ci, argc, argv, &inner);
  int kwht = g_struct_kw_ht; g_struct_kw_ht = sv_kwht;
  if (bind0 >= 0) view_unbind(bind0);
  if (on == 0 && un == 0 && kwht < 0) { buf_puts(b, inner.p ? inner.p : ""); free(inner.p); return r; }
  int ts = ++g_tmp;
  buf_printf(b, "({ sp_%s *_t%d = %s; ", cls->c_name, ts, inner.p ? inner.p : "NULL");
  char pfx[40]; snprintf(pfx, sizeof pfx, "_t%d->", ts);
  /* members read out of a keyword hash: nil where the hash left them nil */
  for (int m = 0; kwht >= 0 && m < cls->nmembers; m++) {
    if (!oint_kind(cls->ivar_types[m]) || !ivar_has_nilbit(c, ci, m)) continue;
    char bs[200]; ivar_nilbit_set(c, ci, m, pfx, bs, sizeof bs);
    buf_printf(b, "if (sp_kw_member_val(_t%d, \"%s\").tag == SP_TAG_NIL) %s; ", kwht, cls->ivars[m] + 1, bs);
  }
  for (int k = 0; k < on; k++) {
    char bs[200]; ivar_nilbit_set(c, ci, omem[k], pfx, bs, sizeof bs);
    buf_printf(b, "if (_t%d.nil) %s; ", otmp[k], bs);
  }
  for (int k = 0; k < un; k++) {
    char bs[200]; ivar_nilbit_set(c, ci, unset[k], pfx, bs, sizeof bs);
    buf_printf(b, "%s; ", bs);
  }
  buf_printf(b, "_t%d; })", ts);
  free(inner.p);
  return r;
}

static int emit_struct_new_call_members(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
    /* Struct.new members: positional args, or keyword args mapping each
       member by name; each coerced to the member ivar type. */
    ClassInfo *cls = &c->classes[ci];
    /* A struct with a custom `initialize` override delegates to it: the
       .new args are that initialize's params (not one-per-member), so call
       the constructor with the args filled to its signature. */
    int scust = cplan_hook_target(c, id, ci, "initialize", NULL);
    if (scust >= 0 && c->scopes[scust].reachable && c->scopes[scust].yields) {
      /* a yielding custom initialize (yield / block_given? / a called &blk)
         runs its body inlined at the .new site -- the body drives the block
         and calls super to set the members. Without this the member-wise
         path below runs on the raw args, dropping the block and the body. */
      if (emit_ctor_yield_inline(c, id, ci, NULL, b)) return 1;
      /* a declined inline must not silently fall through to member-wise
         construction (which drops the block); reject loudly instead. */
      unsupported(c, id, "yielding Struct/Data initialize with a non-inlinable body");
    }
    if (scust >= 0 && c->scopes[scust].reachable && !c->scopes[scust].yields) {
      /* a default reading the instance runs on the allocated object, as a
         class's does: in the call it read the caller's self; and a version
         the constructor does not run is called on the allocated object */
      if (ctor_site_allocates(c, id, ci, scust) || ctor_needs_self_defaults_argv(c, scust, argv, argc)) {
        emit_ctor_alloc_init(c, ci, scust, nt_ref(nt, id, "arguments"), id, NULL, b);
        return 1;
      }
      buf_printf(b, "sp_%s_new(", cls->c_name);
      emit_args_filled(c, scust, nt_ref(nt, id, "arguments"), "", b);
      emit_ctor_block_slot(c, id, scust, ctor_blk_lead(b), b);
      buf_puts(b, ")");
      return 1;
    }
    int kwh = (argc == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode) ? argv[0] : -1;
    /* A keyword_init: false Struct takes its keywords as one positional
       Hash, its first member: a key naming a member binds nothing and a
       key naming none is no error. Literal keywords alone are that Hash
       as a positional argument; with a `**` they merge into it below. */
    int kw_splat = nt_hash_has_splat(nt, kwh);
    if (cls->kw_init == -1 && !kw_splat) kwh = -1;
    int nunk, late;
    if (emit_struct_new_early(c, ci, argc, argv, kwh, &nunk, &late, b)) return 1;
    /* CRuby runs every argument before the constructor sees one, and the
       members below render in member order, a heap one hoisted ahead of the
       call: arguments that can observe one another -- two with an effect, a
       read a later one can change, or keywords with an effect written out of
       the members' order -- run first, in source order, into temps the
       members read, each `**` operand converted where it stands
       (emit_args_run): `S.new(@v, f(2))` read what f left in @v, and
       `Q.new(y: f(2), x: @v)` read @v ahead of f */
    int argov_saved = g_n_argov;
    if (args_order_matters(c, argv, argc, NULL, 0) ||
        (kwh >= 0 && subtree_has_side_effect(c, kwh) && struct_kwh_out_of_order(c, cls, kwh)))
      emit_args_run(c, argv, argc);
    /* the same test emit_struct_new_early's size check made */
    int spread_tail = kwh < 0 && argc > 1 && !cls->is_data && cls->kw_init != 1 &&
                      kwh_only_spreads(nt, argv[argc - 1]);
    /* a `**h` keyword splat: pull each member from the splatted hash at run
       time by its symbol name (variant-agnostic getter). (#2704) */
    int splat_h = -1;
    if (kwh >= 0) {
      int nks; const int *elss = nt_arr(nt, kwh, "elements", &nks);
      for (int i = 0; i < nks; i++)
        if (nt_kind(nt, elss[i]) == NK_AssocSplatNode)
          splat_h = nt_ref(nt, elss[i], "value");
    }
    /* The `**h` is evaluated once, ahead of the members it fills (each
       read the expression again), and a Data or keyword Struct checks
       its keys against the members the way CRuby does: a Data member no
       key names is missing, a key naming no member is unknown (#5175).
       The literal keywords beside it go into temps of their members'
       types along with it, in source order, and the check follows them
       all, as CRuby evaluates every argument before the constructor
       looks at one: a value left in the call ran after the hash, and not
       at all when the check raised. Keywords from several sources that
       may name the same member -- two `**` operands, or a literal key
       ahead of one -- merge into one hash in source order, a later key
       winning, and the members and the check read that hash alone; the
       splat above named only the last operand. So do the keywords beside
       a literal key naming no member or not a Symbol, which the check
       judges with the hash's own, and those of a keyword_init: false
       Struct, whose first member the merged hash is. That hash takes any
       key: a String one names a member as a Symbol does (the members
       read sp_kw_member_val), and a keyword_init: false Struct keeps it.
       Literal keywords alone merge too when they bind late. */
    int splat_tmp = -1;
    int *lit_tmp = NULL;
    int merged = (splat_h >= 0 && (cls->kw_init == -1 || nunk || kwh_sources_overlap(nt, kwh))) || late;
    if (splat_h >= 0 || merged) {
      lit_tmp = sp_xmalloc(sizeof(int) * (size_t)(cls->nmembers > 0 ? cls->nmembers : 1));
      for (int a = 0; a < cls->nmembers; a++) lit_tmp[a] = -1;
      if (merged) splat_tmp = emit_struct_kw_hash(c, kwh);
      int nkp; const int *elsp = nt_arr(nt, kwh, "elements", &nkp);
      for (int i = 0; i < nkp && !merged; i++) {
        int vv = nt_ref(nt, elsp[i], "value");
        if (vv == splat_h) {
          Buf hv0; memset(&hv0, 0, sizeof hv0); emit_boxed(c, splat_h, &hv0);
          splat_tmp = ++g_tmp;
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);\n",
                     splat_tmp, hv0.p ? hv0.p : "sp_box_nil()", splat_tmp);
          free(hv0.p);
          char stn[32]; snprintf(stn, sizeof stn, "_t%d", splat_tmp);
          /* the members read the converted operand: a user object's
             #to_hash answer (sp_kw_splat_conv) */
          if (repr_of(c, splat_h).kind == RK_BOXED) emit_kw_splat_conv_temp(c, stn);
          else emit_kw_splat_conv_check(c, kw_splat_checked_boxed(c, splat_h) ? TY_POLY : repr_as_ty(c, splat_h), stn);
          continue;
        }
        for (int a = 0; vv >= 0 && a < cls->nmembers; a++) {
          if (struct_kwarg_value(c, kwh, cls->ivars[a] + 1) != vv) continue;
          lit_tmp[a] = emit_struct_member_temp(c, cls, a, vv);
        }
      }
      if (cls->is_data || cls->kw_init != -1) emit_struct_kw_check(c, cls, splat_tmp, merged ? -1 : kwh);
    }
    /* the spreads past the last member: evaluated after the members,
       and too many arguments when they hold a key */
    int spread_over = spread_tail && argc - 1 == cls->nmembers ? ++g_tmp : -1;
    if (spread_over >= 0) buf_printf(b, "({ sp_%s *_t%d = ", cls->c_name, spread_over);
    /* How many member values are made in the constructor's own argument
       list by something that allocates: a converted literal or read, the
       spread hash, a member read out of a keyword splat, or a value that
       is neither hoisted into a rooted temp nor a plain read (a call that
       answers a scalar)? The constructor roots its parameters before it
       allocates the object, so one such value is held by then; with two,
       the second can collect the first. */
    int made = 0;
    for (int a = 0; a < cls->nmembers && made < 2; a++) {
      int vnode = -1;
      TyKind mt = cls->ivar_types[a];
      if (kwh >= 0) vnode = merged ? -1 : struct_kwarg_value(c, kwh, cls->ivars[a] + 1);
      else if (a < argc) vnode = argv[a];
      if (lit_tmp && lit_tmp[a] >= 0) continue;
      if (spread_tail && a == argc - 1) made += !arg_wants_root(c, mt, -1);
      else if (vnode < 0) made += splat_tmp >= 0;
      /* (a value that ran first is a temp; its box for a poly member copies a
         Rational, Complex or Range into a new cell all the same) */
      else if (arg_ran_first(vnode, argov_saved)) made += arg_read_boxes_cell(c, mt, vnode);
      else if (!arg_wants_root(c, mt, vnode))
        made += arg_read_converts_h(c, mt, repr_ivar_is_handle(mt), vnode) || arg_read_boxes_cell(c, mt, vnode) ||
                (operand_may_allocate(c, vnode) && !subtree_is_plain_value(c, vnode));
    }
    emit_struct_members_ctor_name(c, (int)(cls - c->classes), b);
    buf_puts(b, "(");
    for (int a = 0; a < cls->nmembers; a++) {
      if (a) buf_puts(b, ", ");
      int vnode = -1;
      if (kwh >= 0) vnode = merged ? -1 : struct_kwarg_value(c, kwh, cls->ivars[a] + 1);
      else if (a < argc) vnode = argv[a];
      TyKind ivt = cls->ivar_types[a];
      int ivt_h = repr_ivar_is_handle(ivt);
      if (lit_tmp && lit_tmp[a] >= 0) buf_printf(b, "_t%d", lit_tmp[a]);
      else if (spread_tail && a == argc - 1) {
        /* the spread hash, or nil when it came out empty */
        Buf kb; memset(&kb, 0, sizeof kb);
        if (emit_kwh_spread_arg(c, vnode, &kb)) {
          int kt = ++g_tmp;
          char hv[64];
          snprintf(hv, sizeof hv, "(sp_poly_length(_t%d) ? _t%d : sp_box_nil())", kt, kt);
          Buf mv; memset(&mv, 0, sizeof mv);
          buf_printf(&mv, "({ sp_RbVal _t%d = %s; ", kt, kb.p ? kb.p : "sp_box_nil()");
          emit_unbox_text_h(c, ivt, ivt_h, hv, &mv);
          buf_puts(&mv, "; })");
          if (arg_wants_root(c, ivt, -1))
            emit_rooted_operand_h(c, ivt, ivt_h, -1, mv.p, b);
          else buf_puts(b, mv.p);
          free(mv.p);
        }
        else buf_puts(b, ivt_h ? "NULL" : default_value_from_compiler(c, ivt));
        free(kb.p);
      }
      else if (vnode >= 0) {
        /* Hoist a heap-backed member value into a rooted temp: a sibling
           member expression evaluated after it can collect (`Outer.new(
           Inner.new(i), body(i))`), and sp_<S>_new's own entry root comes
           too late for that -- by then the value it roots is already
           dangling and the next mark reads freed memory (#4049). */
        Buf mv; memset(&mv, 0, sizeof mv);
        emit_struct_member_value(c, cls, a, vnode, &mv);
        int first = arg_ran_first(vnode, argov_saved);
        if (!first && arg_wants_root(c, ivt, vnode))
          emit_rooted_operand_h(c, ivt, ivt_h, -1, mv.p ? mv.p : "", b);
        /* a literal or a bare read wrapped in a handle of its own: as fresh
           as a call's answer, and held where it stands (arg_read_converts)
           when another value of the list can collect it */
        else if (!first && made >= 2 && mv.p && ivt_h &&
                 arg_read_converts_h(c, TY_STRING, 1, vnode))
          emit_rooted_conversion_h(c, TY_STRING, 1, mv.p, b);
        /* (and so is a read a poly member boxes into a new cell, or a value
           that ran first, whose box is a new cell too) */
        else if (made >= 2 && mv.p && arg_read_boxes_cell(c, ivt, vnode))
          emit_rooted_conversion(c, TY_POLY, mv.p, b);
        else buf_puts(b, mv.p ? mv.p : "");
        free(mv.p);
      }
      else if (splat_tmp >= 0 && cls->kw_init == -1) {
        /* the merged hash, or nil when no keyword came (`**{}`, `**nil`),
           and nil for the members after it */
        char hv[128];
        snprintf(hv, sizeof hv, "(sp_poly_length(_t%d) ? _t%d : sp_box_nil())", splat_tmp, splat_tmp);
        if (a == 0) emit_unbox_text_h(c, ivt, ivt_h, hv, b);
        else buf_puts(b, ivt_h ? "NULL" : default_value_from_compiler(c, ivt));
      }
      else if (splat_tmp >= 0) emit_struct_kw_member(c, cls, a, splat_tmp, b);
      else buf_puts(b, ivt_h ? "NULL" : default_value_from_compiler(c, ivt));
    }
    buf_puts(b, ")");
    if (spread_over >= 0) {
      Buf kb; memset(&kb, 0, sizeof kb);
      buf_puts(b, "; ");
      if (emit_kwh_spread_arg(c, argv[argc - 1], &kb))
        buf_printf(b, "if (sp_poly_length(%s) > 0) sp_raise_cls(\"ArgumentError\","
                      " (&(\"\\xff\" \"struct size differs\")[1])); ", kb.p);
      buf_printf(b, "_t%d; })", spread_over);
      free(kb.p);
    }
    free(lit_tmp);
    view_unbind(argov_saved);
    return 1;
}

/* Whether the subtree reads local `nm`, counting the read an operator,
   `||=` or `&&=` write makes of its own target. */
static int subtree_reads_local_nm(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LocalVariableReadNode || k == NK_LocalVariableOperatorWriteNode ||
      k == NK_LocalVariableOrWriteNode || k == NK_LocalVariableAndWriteNode) {
    const char *n = nt_str(nt, id, "name");
    if (n && sp_streq(n, nm)) return 1;
  }
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (subtree_reads_local_nm(nt, nt_ref_at(nt, id, i), nm)) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (subtree_reads_local_nm(nt, ids[j], nm)) return 1;
  }
  return 0;
}

/* Whether a block needs its locals made fresh at the
   top of every run: a captured (cell-backed) parameter or local always does,
   since a block kept past its run holds the cell it was built with; an
   uncaptured local only when a run can read it before writing it (`x ||= v`,
   a conditional first write). A block whose every local is first written by
   a plain top-level assignment is left as it was -- a reset there is a dead
   store. */
static int masgn_targets_local_nm(const NodeTable *nt, int id, const char *nm) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_LocalVariableTargetNode) return nt_str(nt, id, "name") && sp_streq(nt_str(nt, id, "name"), nm);
  if (k == NK_SplatNode) return masgn_targets_local_nm(nt, nt_ref(nt, id, "expression"), nm);
  if (k != NK_MultiWriteNode && k != NK_MultiTargetNode) return 0;
  static const char *const sides[] = { "lefts", "rights" };
  for (int s = 0; s < 2; s++) {
    int n = 0; const int *ts = nt_arr(nt, id, sides[s], &n);
    for (int i = 0; i < n; i++) if (masgn_targets_local_nm(nt, ts[i], nm)) return 1;
  }
  return masgn_targets_local_nm(nt, nt_ref(nt, id, "rest"), nm);
}
int stmts_read_local_first(const NodeTable *nt, int stmts, const char *nm) {
  int bn = 0; const int *bb = stmts >= 0 ? nt_arr(nt, stmts, "body", &bn) : NULL;
  for (int j = 0; j < bn; j++) {
    if (nt_kind(nt, bb[j]) == NK_LocalVariableWriteNode && nt_str(nt, bb[j], "name") &&
        sp_streq(nt_str(nt, bb[j], "name"), nm) &&
        !subtree_reads_local_nm(nt, nt_ref(nt, bb[j], "value"), nm))
      return 0;
    if (nt_kind(nt, bb[j]) == NK_MultiWriteNode && masgn_targets_local_nm(nt, bb[j], nm) &&
        !subtree_reads_local_nm(nt, bb[j], nm))
      return 0;
    if (nt_kind(nt, bb[j]) == NK_BeginNode && nt_ref(nt, bb[j], "rescue_clause") < 0 &&
        nt_ref(nt, bb[j], "else_clause") < 0 && !subtree_reads_local_nm(nt, nt_ref(nt, bb[j], "ensure_clause"), nm)) {
      int r = stmts_read_local_first(nt, nt_ref(nt, bb[j], "statements"), nm);
      if (r >= 0) return r;
      continue;
    }
    if (subtree_reads_local_nm(nt, bb[j], nm)) return 1;
  }
  return -1;
}
static int block_needs_fresh_locals(Compiler *c, int blk) {
  const NodeTable *nt = c->nt;
  int nloc = 0;
  const char *const *locs = nt_scope_locals(nt, blk, &nloc);
  if (nloc == 0) return 0;
  Scope *sc = comp_scope_of(c, blk);
  int body = nt_ref(nt, blk, "body");
  int params = nt_ref(nt, blk, "parameters");
  for (int li = 0; li < nloc; li++) {
    const char *nm = locs[li];
    LocalVar *lv = sc ? scope_local(sc, nm) : NULL;
    if (lv && lv->is_cell) return 1;
    if (lv && lv->type != TY_UNKNOWN && !subtree_has_param_named_pub(c, params, nm) &&
        stmts_read_local_first(nt, body, nm) == 1)
      return 1;
  }
  return 0;
}
void emit_block_fresh_locals(Compiler *c, int blk, Buf *b, int indent) {
  if (blk >= 0 && block_needs_fresh_locals(c, blk)) emit_block_locals_reset(c, blk, b, indent);
}
void emit_spliced_block_fresh_locals(Compiler *c, int blk, Buf *b, int indent) {
  int nloc = 0;
  const char *const *locs = nt_scope_locals(c->nt, blk, &nloc);
  int params = nt_ref(c->nt, blk, "parameters");
  for (int li = 0; li < nloc; li++)
    if (subtree_has_param_named_pub(c, params, locs[li])) emit_param_cell_fresh(c, blk, locs[li], b, indent);
  emit_block_fresh_locals(c, blk, b, indent);
}

/* The reopening of builtin exception class ci (`class KeyError; def
   initialize(msg = "no key") super("wrapped: " + msg) end`) defining its
   own initialize that call id runs: the index of that method, or -1. */
int exc_reopen_initialize(Compiler *c, int id, int ci) {
  if (!class_is_exc_reopen(c, ci)) return -1;
  int mi = cplan_hook_target(c, id, ci, "initialize", NULL);
  return (mi >= 0 && c->scopes[mi].class_id == ci && c->scopes[mi].reachable) ? mi : -1;
}

/* The initialize a program's reopening gives an exception built as the
   builtin class named cn: its own reopening's, else the nearest one above it
   (ArgumentError.new under a reopened StandardError#initialize), or -1. */
int exc_builtin_reopen_initialize(Compiler *c, int id, const char *cn, int argc, const int *argv) {
  int rci = comp_builtin_class_named(c, cn);
  int rim = rci >= 0 ? exc_reopen_initialize(c, id, rci) : -1;
  if (rim >= 0) return rim;
  /* the SystemCallError family builds its errno message first and runs the
     reopening above on that (syserr_reinit_initialize) */
  if (is_syserr_family_name(cn)) return -1;
  /* The reopening above gets the arguments as its own initialize takes them,
     which is the message alone. A class whose own initialize takes more
     (NameError's name, KeyError's key: and receiver:, SystemExit's status)
     reads them natively and then calls super with the message: with more than
     a message, or a splat or keywords, the native arms keep the call and the
     reopening is left out, as before it was looked for. */
  const NodeTable *nt = c->nt;
  if (argc > 1 || exc_init_takes_own_args(cn)) return -1;
  for (int i = 0; i < argc; i++) {
    NodeKind k = nt_kind(nt, argv[i]);
    if (k == NK_KeywordHashNode || k == NK_SplatNode) return -1;
  }
  int mi = exc_reopen_initialize_above(c, cn, 0, -1);
  /* a yielding initialize has no function of its own: emit_exc_reopen_construct_as
     calls its proc-form clone. One without a clone would name a function that
     is not emitted: such a call keeps the native construction, as before the
     reopening was looked for */
  return mi >= 0 && (!c->scopes[mi].yields || scope_proc_form_of(c, mi) >= 0) ? mi : -1;
}

/* Shared lookup for a reopened ancestor `initialize` wrapped around a native
   exception construction: `native_only` restricts the owning ancestor to
   StandardError/Exception (native-armed exceptions); otherwise any ancestor
   outside the SystemCallError family qualifies. */
static int exc_reinit_initialize_above(Compiler *c, int id, const char *cn, int native_only) {
  int rci = comp_builtin_class_named(c, cn);
  if (rci >= 0 && exc_reopen_initialize(c, id, rci) >= 0) return -1;
  int mi = exc_reopen_initialize_above(c, cn, 0, -1);
  if (mi < 0) return -1;
  int oc = c->scopes[mi].class_id;
  if (oc < 0) return -1;
  if (native_only ? !(sp_streq(c->classes[oc].name, "StandardError") || sp_streq(c->classes[oc].name, "Exception"))
                  : is_syserr_family_name(c->classes[oc].name)) return -1;
  /* the version this call runs, as a program's own `.new` does */
  int sv = cplan_hook_target(c, id, oc, "initialize", NULL);
  if (sv >= 0 && c->scopes[sv].class_id == oc && c->scopes[sv].reachable) mi = sv;
  if (c->scopes[mi].yields) {
    int pf = scope_proc_form_of(c, mi);
    if (pf < 0) return -1;
    mi = pf;
  }
  Buf probe = {0};
  int ok = emit_reinit_init_text(c, mi, "_p", "_m", &probe);
  free(probe.p);
  return ok ? mi : -1;
}

/* See codegen_call_arms.h. A reopening of the class itself or of a class of the
   SystemCallError family (SystemCallError, Errno::*) reads the arguments as the
   call wrote them, so those keep their construction as before (-1). */
int syserr_reinit_initialize(Compiler *c, int id, const char *cn) {
  if (!cn || !is_syserr_family_name(cn)) return -1;
  return exc_reinit_initialize_above(c, id, cn, 0);
}
void syserr_reinit_open(int *t, Buf *b) {
  *t = ++g_tmp;
  buf_printf(b, "({ sp_Exception *_t%d = (sp_Exception *)(", *t);
}
/* The close of a construction a reopened initialize runs on: the native construction (opened by
   syserr_reinit_open) is held in _t<t>, and the initialize runs on it. A SystemCallError family's message is
   the one the runtime built from the errno, the argument of the initialize (given_msg < 0). A native
   construction of a class whose own initialize reads the arguments (KeyError, NameError ...) hands its
   super the message the call gave, as given_msg says: 0, none (the initialize takes no argument), 1, the
   message the construction kept, NULL being a nil given. call_id >= 0 hands the call's block on. */
static void reinit_close(Compiler *c, int initm, int t, int given_msg, int call_id, Buf *b) {
  char self[32], msg[32];
  snprintf(self, sizeof self, "_t%d", t);
  snprintf(msg, sizeof msg, "_m%d", t);
  Buf arm = {0};
  emit_reinit_init_text_ex(c, initm, self, given_msg == 0 ? NULL : msg, given_msg > 0, call_id, &arm);
  if (given_msg < 0)
    /* the runtime built the errno message: it is the one argument, and the
       initialize's super sets the one the exception keeps */
    buf_printf(b, "); SP_GC_ROOT(_t%d); const char *_m%d = sp_msg_heapify(sp_exc_message(_t%d)); SP_GC_ROOT_STR(_m%d); "
                  "_t%d->msg_h = NULL; _t%d->msg = NULL;%s _t%d; })",
               t, t, t, t, t, t, arm.p ? arm.p : "", t);
  else if (given_msg == 0)
    buf_printf(b, "); SP_GC_ROOT(_t%d); _t%d->msg_h = NULL; _t%d->msg = NULL;%s _t%d; })",
               t, t, t, arm.p ? arm.p : "", t);
  else
    /* the message as the call gave it, not as it reads (an unset one reads as the class name) */
    buf_printf(b, "); SP_GC_ROOT(_t%d); const char *_m%d = sp_msg_heapify(sp_exc_msg_text(_t%d)); SP_GC_ROOT_STR(_m%d); "
                  "_t%d->msg_h = NULL; _t%d->msg = NULL;%s _t%d; })",
               t, t, t, t, t, t, arm.p ? arm.p : "", t);
  free(arm.p);
}
void syserr_reinit_close(Compiler *c, int initm, int t, Buf *b) { reinit_close(c, initm, t, -1, -1, b); }

/* emit_syserr_family_new, then a reopening above SystemCallError run on the message it built */
int emit_syserr_family_new_reopened(Compiler *c, int id, const char *cn, int argc, const int *argv, Buf *b) {
  int sri = syserr_reinit_initialize(c, id, cn), srt = 0;
  if (sri >= 0) syserr_reinit_open(&srt, b);
  if (!emit_syserr_family_new(c, id, cn, argc, argv, b)) return 0;
  if (sri >= 0) syserr_reinit_close(c, sri, srt, b);
  return 1;
}

/* Build the runtime's exception of the reopened class ci and run the
   reopening's initialize on it: from the call's argument list (args >= 0),
   or from one message node (the raise forms, `raise Cls, msg` and `raise
   "msg"`; -1 = none, `raise Cls`). Its `super(msg)` sets the message (the
   exception-initialize super arm); without one the message stays the class
   name, as CRuby's Exception#initialize leaves it.
   A raise form is Cls.exception(msg), so new(msg): the message binds as
   the one argument of a call does (`initialize(prefix = "p", message)`
   takes it as message), and an initialize that cannot take one argument,
   or none, raises CRuby's ArgumentError once the message has run. Filling
   the first slot with the message and the rest with their defaults ran
   the body with the message in the wrong slot, or with a required
   parameter it was never given.
   An explicit `cause:` is not staged while the initialize runs: the
   raise's own call stages it once the exception is built (raise_fn). */
/* The same for the builtin exception class named cname, whose initialize is
   the one of a reopening above it (cname's own reopening, or a builtin's it
   descends from: ArgumentError.new under a reopened StandardError#initialize). */
void emit_exc_reopen_construct_as(Compiler *c, const char *cname, int initm, int args, int msg_node, int call_id, Buf *b) {
  /* a yielding initialize has no function of its own: its proc-form clone
     runs it, on the call's block or on none (the same choice ctor_alloc_init
     makes for a program's exception class) */
  int pf = c->scopes[initm].yields ? scope_proc_form_of(c, initm) : -1;
  if (pf >= 0) initm = pf;
  Scope *im = &c->scopes[initm];
  int lo, hi, argc = msg_node >= 0;
  if (args < 0 && class_new_pos_arity(c, initm, &lo, &hi) && (argc < lo || argc > hi)) {
    char am[128];
    arity_message(am, sizeof am, argc, lo, hi, NULL);
    buf_puts(b, "({ ");
    if (argc) { buf_puts(b, "(void)("); emit_expr(c, msg_node, b); buf_puts(b, "); "); }
    buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"%s\"); (sp_Exception *)0; })", am);
    return;
  }
  int te = ++g_tmp;
  buf_printf(b, "({ sp_Exception *_t%d = sp_exc_new(\"%s\", (&(\"\\xff\")[1])); SP_GC_ROOT(_t%d); ", te, cname, te);
  /* sp_exc_new marks a receiver and a key as recorded: the native arms clear
     them, so `.key` / `.receiver` raise until an initialize records one */
  if (is_exc_receiver_kw_class(cname))
    buf_printf(b, "_t%d->has_recv = 0; ", te);
  if (sp_streq(cname, "KeyError")) buf_printf(b, "_t%d->has_key = 0; ", te);
  /* a default that reads `self` (`msg = self.class.name`) reads the exception
     being built, not the caller's self; a statement it has to hoist goes inside
     this statement expression, as ctor_alloc_init puts it, since the enclosing
     prelude runs before the exception exists */
  char selfb[32];
  snprintf(selfb, sizeof selfb, "_t%d", te);
  const char *sv_cs = g_ctor_self, *sv_csd = g_ctor_self_deref;
  g_ctor_self = selfb; g_ctor_self_deref = "->";
  Buf apre, abuf;
  memset(&apre, 0, sizeof apre); memset(&abuf, 0, sizeof abuf);
  CgPre sv_pre = cg_pre_enter(&apre, 0);
  if (args >= 0) emit_args_filled(c, initm, args, ", ", &abuf);
  else emit_args_filled_argv(c, initm, argc ? &msg_node : NULL, argc, -1, ", ", &abuf);
  /* the call's own block goes to the initialize's `&blk`; a raise form has none */
  if (call_id >= 0) emit_ctor_block_slot(c, call_id, initm, ", ", &abuf);
  else if (ctor_init_takes_block(c, initm)) buf_puts(&abuf, ", NULL");
  cg_pre_leave(sv_pre);
  g_ctor_self = sv_cs; g_ctor_self_deref = sv_csd;
  buf_drain_to(&apre, b);
  buf_printf(b, "%s(_t%d%s); _t%d; })", mc_method(c, im), te, abuf.p ? abuf.p : "", te);
  free(abuf.p);
}

/* Klass.try_convert(x) on a boxed x: whether x already is one of the
   class is known only at run time, so the runtime answers by the class's
   name, as it does for a class known only at run time. A typed x the
   emitters below answer statically. */
/* An Array, Hash or String subclass instance (emb as comp_arysub_emb) is
   one already: its builtin's try_convert answers it as it is, and never
   calls the class's own conversion. */
static int try_convert_arysub(Compiler *c, int arg, int emb, Buf *b) {
  TyKind at = repr_as_ty(c, arg);
  if (comp_ty_ary_root(c, at) < 0 || comp_arysub_emb(c, ty_object_class(at)) != emb) return 0;
  emit_boxed(c, arg, b);
  return 1;
}

/* A program object (typed as its class) goes the same way: the runtime
   calls its #to_ary, #to_hash or #to_regexp through the generated bridges. */
int emit_try_convert_boxed(Compiler *c, const char *cname, int arg, Buf *b) {
  if (repr_of(c, arg).kind != RK_BOXED && !ty_is_object(repr_as_ty(c, arg))) return 0;
  buf_printf(b, "sp_poly_class_try_convert(sp_box_class_name(SPL(\"%s\")), ", cname);
  emit_boxed(c, arg, b);
  buf_puts(b, ")");
  return 1;
}

/* A user exception subclass with no initialize: the generated constructor,
   its first argument the message. Klass.new(...) and a bare new(...) in a
   class method both build with it. */
void emit_exc_new_no_init(Compiler *c, int id, int ci, int argc, const int *argv, Buf *b) {
  if (class_is_sysexit(c, ci)) { emit_sysexit_new(c, id, ci, argc, argv, b); return; }
  /* a splat's count is the run time's: sp_exc_attrs_super reads the
     gathered arguments as the class's initialize does, and a class of none
     of its families as Exception#initialize alone (one message at most) */
  int splat = nt_argv_has_splat(c->nt, argv, argc) && !class_is_syserr(c, ci) &&
              !exc_init_takes_own_args(exc_builtin_parent(c, ci));
  if (splat || (class_takes_exc_attrs(c, ci) && (argc > 1 || nt_argv_kwh(c->nt, argv, argc) >= 0))) {
    emit_exc_attrs_new(c, id, ci, argc, argv, b);
    return;
  }
  if (emit_exc_extra_args(c, id, ci, argc, argv, b)) return;
  /* An ivar-bearing subclass needs its dedicated struct size --
     sp_exc_new_sub would only allocate the base (#2772). */
  const char *cn2 = class_ruby_name(c, ci); if (!cn2) cn2 = c->classes[ci].name;
  const char *par = exc_builtin_parent(c, ci);
  Buf mh; memset(&mh, 0, sizeof mh);
  int mk, hm = !class_is_syserr(c, ci) && argc >= 1 && repr_as_ty(c, argv[0]) == TY_STRING &&
               exc_msg_hold(c, argv[0], b, &mh, &mk);
  if (hm) buf_printf(b, "((sp_%s *)sp_exc_attach_msg(", comp_inst_ivar_count(&c->classes[ci]) > 0 ? c->classes[ci].c_name : "Exception");
  if (comp_inst_ivar_count(&c->classes[ci]) > 0)
    buf_printf(b, "((sp_%s *)sp_exc_new_sub_sized(sizeof(sp_%s), \"%s\", ",
               c->classes[ci].c_name, c->classes[ci].c_name, cn2);
  else
    buf_printf(b, "sp_exc_new_sub(\"%s\", \"%s\", ", cn2, par);
  if (class_is_syserr(c, ci)) {
    /* SystemCallError#initialize: the errno text, " - msg" */
    char lead[192]; snprintf(lead, sizeof lead, "\"%s\", ", cn2);
    emit_syserr_call(c, id, "sp_syserr_msg_a", lead, argc, argv, b);
  }
  else if (argc >= 1) {
    /* an explicitly given message stays, even empty (#3713) */
    if (repr_as_ty(c, argv[0]) == TY_STRING) {
      buf_puts(b, "sp_exc_msg_given("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    }
    else {
      int mt2 = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", mt2); emit_boxed(c, argv[0], b);
      buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? (&(\"\\xff\")[1])"
                    " : sp_exc_msg_given(sp_poly_to_s(_t%d)); })", mt2, mt2);
    }
  }
  else buf_puts(b, "(&(\"\\xff\")[1])");
  buf_puts(b, comp_inst_ivar_count(&c->classes[ci]) > 0 ? "))" : ")");
  if (hm) buf_printf(b, ", %s))", mh.p);
  if (hm) exc_msg_release(b, mk);
  free(mh.p);
}

/* Is call id's `&` argument a value typed nil (`&(log(x); nil)`)? It
   passes no block: Array.new builds as with none, and a count is checked
   as the bare call's (arity_call_block); the operand still runs, after the
   arguments (emit_array_new_blk_effect, emit_builtin_arity_guard). The
   analyzer's test too (infer_type of Array.new). */
int block_arg_typed_nil(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int fe = nt_ref(nt, blk, "expression");
  return fe >= 0 && repr_as_ty(c, fe) == TY_NIL;
}
/* Does that nil-typed `&` operand of call id run anything at the arm:
   code bound as written, or a check that does not go ahead of the call
   (emit_call_non_proc_block)? */
static int array_new_blk_effect_runs(Compiler *c, int id) {
  int fe = nt_ref(c->nt, nt_ref(c->nt, id, "block"), "expression");
  const char *cn;
  if (fe < 0) return 0;
  if (cplan_block_arg_value(c, id, &cn) == CB_BINDS) return !order_operand_inert(c, id, fe, 0);
  return nt_safe_nav(c->nt, id) || !np_check_ahead_ok(c, id, fe);
}
/* Run call id's nil-typed `&` operand for its effect, at g_indent in
   g_pre: what it puts ahead of itself goes there first. */
static void emit_array_new_blk_effect(Compiler *c, int id) {
  Buf eb; memset(&eb, 0, sizeof eb);
  emit_block_arg_check_staged(c, id, &eb);
  if (eb.p) {
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, eb.p[0] == ' ' ? eb.p + 1 : eb.p);
    buf_puts(g_pre, "\n");
  }
  free(eb.p);
}

/* Array.new(x) of an Array x is a copy of it (#7449): of a typed one by its
   kind's copy constructor, and of a boxed x decided at run time -- a copy
   when it is an Array, else x nils, as Array.new(n) builds. 0 for any other
   x, which the size arm takes. nb_id >= 0 is a call whose nil-typed `&`
   operand runs code: it runs after x and ahead of the copy. */
static int emit_array_new_from_value(Compiler *c, int arg, int nb_id, Buf *b) {
  /* an empty literal has no element kind to say it is an Array: its copy
     is an empty Array, as Array.new with no argument builds */
  if (is_empty_array_lit(c->nt, arg)) {
    if (nb_id >= 0) emit_array_new_blk_effect(c, nb_id);
    buf_puts(b, "sp_PolyArray_new()");
    return 1;
  }
  Repr ar = repr_of(c, arg);
  TyKind at = ar.as_ty;
  if (array_new_copies(at)) {
    /* (x is held ahead of the `&` operand, which may rebind it) */
    int th = nb_id >= 0 ? hold_operand_pre(c, arg, at, 0, ++g_tmp, 1) : -1;
    if (nb_id >= 0) emit_array_new_blk_effect(c, nb_id);
    buf_printf(b, "sp_%sArray_dup(", ar.elem == TY_POLY ? "Poly" : array_kind(at));
    if (an_ary_viewed(c, arg)) {
      /* an Array subclass instance viewed as its Array is a pointer that
         holds nil as NULL (`t = c ? T.new : nil`), which is no size */
      int t = ++g_tmp;
      buf_printf(b, "({ %s _t%d = ", c_type_name(at), t);
      if (th >= 0) buf_printf(b, "_t%d", th);
      else emit_expr(c, arg, b);
      buf_printf(b, "; if (!_t%d) sp_raise_cls(\"TypeError\", \"no implicit conversion from nil to integer\"); _t%d; })", t, t);
    }
    else if (th >= 0) buf_printf(b, "_t%d", th);
    else emit_expr(c, arg, b);
    buf_puts(b, ")");
    return 1;
  }
  if (ar.kind != RK_BOXED) return 0;
  int tv = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
  tv = hold_operand_pre(c, arg, TY_POLY, 0, tv, 1);
  if (nb_id >= 0) emit_array_new_blk_effect(c, nb_id);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_PolyArray *_t%d = NULL; SP_GC_ROOT(_t%d);\n", tr, tr);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)) _t%d = sp_PolyArray_dup(sp_poly_to_poly_array(_t%d));\n",
             tv, tv, tr, tv);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "else { sp_int _t%d = sp_ary_new_size_chk(sp_poly_arg_int_chk(_t%d));"
                    " _t%d = sp_PolyArray_new(); for (sp_int _i = 0; _i < _t%d; _i++) sp_PolyArray_push(_t%d, sp_box_nil()); }\n",
             ti, tv, tr, ti, tr);
  buf_printf(b, "_t%d", tr);
  return 1;
}

/* The locals a forwarded default block (`def mk(&b) = Hash.new(&b)`, mk
   inlined) writes that nothing outside it reads or writes: a bare default
   function declares only the hash and the key, and those locals were
   declared in the caller's frame, where the function cannot see them. A
   local the caller shares stays as it was: the function has no cell of it. */
static void emit_dproc_block_locals(Compiler *c, int blk, const char *hp, const char *kp, Buf *pb) {
  NodeTable *nt = (NodeTable *)c->nt;
  Scope *s = comp_scope_of(c, blk);
  if (!s) return;
  int n = 0;
  int *ids = nt_subtree_ids(nt, &blk, 1, &n);
  char *in = calloc((size_t)nt->count + 1, 1);
  if (!ids || !in) { free(ids); free(in); return; }
  for (int i = 0; i < n; i++) in[ids[i]] = 1;
  for (int i = 0; i < n; i++) {
    NodeKind k = nt_kind(nt, ids[i]);
    /* ... and the parameters of a block it runs (`k.each_char { |ch| }`), which the walk binds as locals of this frame */
    if (k != NK_LocalVariableWriteNode && k != NK_LocalVariableTargetNode && k != NK_LocalVariableOperatorWriteNode &&
        k != NK_LocalVariableOrWriteNode && k != NK_LocalVariableAndWriteNode && k != NK_RequiredParameterNode) continue;
    const char *nm = nt_str(nt, ids[i], "name");
    if (!nm || (hp && sp_streq(nm, hp)) || (kp && sp_streq(nm, kp))) continue;
    int first = 1;
    for (int j = 0; j < i && first; j++) {
      NodeKind kj = nt_kind(nt, ids[j]);
      if ((kj == NK_LocalVariableWriteNode || kj == NK_LocalVariableTargetNode || kj == NK_LocalVariableOperatorWriteNode ||
           kj == NK_LocalVariableOrWriteNode || kj == NK_LocalVariableAndWriteNode || kj == NK_RequiredParameterNode) &&
          nt_str(nt, ids[j], "name") && sp_streq(nt_str(nt, ids[j], "name"), nm)) first = 0;
    }
    if (!first) continue;
    int shared = 0, si = (int)(s - c->scopes);
    for (int m = comp_lvw_first_sc(c, si, nm); m >= 0 && !shared; m = comp_lvw_next_sc(c, m)) {
      if (in[m]) continue;
      const char *mn = nt_str(nt, m, "name");
      if (mn && sp_streq(mn, nm) && comp_scope_of(c, m) == s) shared = 1;
    }
    for (int e = comp_vsite_first(c, VS_READ, NK_LocalVariableReadNode, nm, si); e >= 0 && !shared; e = comp_vsite_next(c, e)) {
      int m = comp_vsite_node(c, e);
      if (m < 0 || in[m]) continue;
      const char *mn = nt_str(nt, m, "name");
      if (mn && sp_streq(mn, nm) && comp_scope_of(c, m) == s) shared = 1;
    }
    LocalVar *lv = shared ? NULL : scope_local(s, nm);
    if (!lv || lv->is_cell) continue;
    declare_local(c, pb, lv, 0);
  }
  free(ids); free(in);
}

/* A .new call (and the default-hash form): user classes, Struct and Data, the builtin constructors (emit_class_new_call's arms, in their order) */
/* Hash.new(&pr): the block argument is the default proc, a Proc held as
   itself (emit_block_arg_proc), which the hash's default calls through
   sp_dyn_hash_dproc as it calls a block Hash.new lowered to a proc. A nil
   one (a method's `&b` given no block) is no default proc. The block-literal
   arm splices a body, and a block argument has none: its default answered
   nil. */
/* The Hash variant of a Hash.new that is the value of a local's write typed
   a Hash, where the node itself was not: `h = Hash.new(0).tap { }` is
   lowered to the write of the receiver and the block's statements after it,
   and the variant pinned on the tap went to the write, not to the receiver.
   TY_UNKNOWN for a node not such a value. */
static TyKind hash_new_local_write_ty(Compiler *c, int id) {
  const int *par = comp_parent_map(c);
  int p = par ? par[id] : -1;
  if (p < 0 || nt_kind(c->nt, p) != NK_LocalVariableWriteNode || nt_ref(c->nt, p, "value") != id) return TY_UNKNOWN;
  TyKind t = repr_as_ty(c, p);
  return ty_is_hash(t) ? t : TY_UNKNOWN;
}
static void emit_hash_new_kw_verify(int thw, Buf *b) {
  int tf = ++g_tmp, tcv = ++g_tmp;
  buf_printf(b, "sp_kwargs_verify(_t%d, (const char *const[]){\"capacity\", 0}, (const char *const[]){0}, (const char *const[]){0}, 1); ", thw);
  buf_printf(b, "sp_bool _t%d = 0; sp_RbVal _t%d = sp_poly_hash_get_pair_val(_t%d, sp_box_sym(sp_sym_intern(\"capacity\")), &_t%d); "
                "if (_t%d) (void)sp_poly_arg_int_chk(_t%d); ",
             tf, tcv, thw, tf, tf, tcv);
}
static int emit_hash_new_block_arg(Compiler *c, int id, int argc, Buf *b) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return 0;
  if (argc > 0) {
    int an = 0; const int *av = call_args(nt, id, &an);
    int pos = 0, arg0 = -1;
    for (int ai = 0; ai < an; ai++) {
      NodeKind ak = nt_kind(nt, av[ai]);
      if (ak == NK_SplatNode || ak == NK_ForwardingArgumentsNode) return 0;
      if (ak != NK_KeywordHashNode) { if (pos == 0) arg0 = av[ai]; pos++; }
    }
    if (pos > 0 && nt_kind(nt, blk) != NK_BlockArgumentNode) {
      int hcap = nt_ref(nt, id, "hash_capacity"), thw = -1;
      buf_puts(b, "({ ");
      for (int ai = 0; ai < an; ai++) {
        Buf ab, ap; memset(&ab, 0, sizeof ab); memset(&ap, 0, sizeof ap);
        Buf *sp = g_pre; g_pre = &ap;
        if (nt_kind(nt, av[ai]) == NK_KeywordHashNode) emit_boxed(c, av[ai], &ab);
        else emit_expr_for_effect(c, av[ai], &ab);
        g_pre = sp;
        if (ap.len) buf_puts(b, ap.p);
        if (nt_kind(nt, av[ai]) == NK_KeywordHashNode) {
          thw = ++g_tmp;
          buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", thw, ab.p ? ab.p : "sp_box_nil()", thw);
        }
        else if (ab.len) { buf_puts(b, "(void)("); buf_puts(b, ab.p); buf_puts(b, "); "); }
        free(ap.p); free(ab.p);
      }
      if (thw >= 0) emit_hash_new_kw_verify(thw, b);
      if (hcap >= 0) emit_hash_new_capacity_check(c, hcap, b);
      buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected 0)\"); (sp_PolyPolyHash *)NULL; })", pos);
      return 1;
    }
    if (pos > 0 && nt_kind(nt, blk) == NK_BlockArgumentNode) {
      int hcap = nt_ref(nt, id, "hash_capacity");
      int fwd = resolve_forwarded_block(c, blk);
      int ex = fwd == blk ? nt_ref(nt, blk, "expression") : -1;
      Buf pb, pp; memset(&pb, 0, sizeof pb); memset(&pp, 0, sizeof pp);
      Buf *sv_pre = g_pre; g_pre = &pp;
      int ex_ok = fwd == blk && ex >= 0 && emit_block_arg_proc(c, ex, &pb);
      g_pre = sv_pre;
      if (ex_ok) {
        int tp = ++g_tmp, tv = ++g_tmp, thw = -1;
        buf_puts(b, "({ ");
        /* Evaluate all positional and keyword operands in Ruby order before `&ex`. */
        for (int ai = 0; ai < an; ai++) {
          Buf ab, ap; memset(&ab, 0, sizeof ab); memset(&ap, 0, sizeof ap);
          Buf *sp = g_pre; g_pre = &ap;
          if (pos == 1 && av[ai] == arg0) emit_boxed(c, arg0, &ab);
          else if (nt_kind(nt, av[ai]) == NK_KeywordHashNode) emit_boxed(c, av[ai], &ab);
          else emit_expr_for_effect(c, av[ai], &ab);
          g_pre = sp;
          if (ap.len) buf_puts(b, ap.p);
          if (pos == 1 && av[ai] == arg0)
            buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", tv, ab.p ? ab.p : "sp_box_nil()", tv);
          else if (nt_kind(nt, av[ai]) == NK_KeywordHashNode) {
            thw = ++g_tmp;
            buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", thw, ab.p ? ab.p : "sp_box_nil()", thw);
          }
          else if (ab.len) { buf_puts(b, "(void)("); buf_puts(b, ab.p); buf_puts(b, "); "); }
          free(ap.p); free(ab.p);
        }
        if (pp.len) buf_puts(b, pp.p);
        buf_printf(b, "sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); ", tp, pb.p, tp);
        /* CRuby validates keywords (unknown keys, then capacity: Integer)
           before raising default-beside-block ArgumentError. */
        if (thw >= 0) emit_hash_new_kw_verify(thw, b);
        if (pos == 1) {
          buf_printf(b, "if (_t%d) { ", tp);
          if (hcap >= 0) emit_hash_new_capacity_check(c, hcap, b);
          buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 1, expected 0)\"); } sp_PolyPolyHash_new_with_default(_t%d); })", tv);
        }
        else {
          if (hcap >= 0) emit_hash_new_capacity_check(c, hcap, b);
          buf_printf(b, "sp_raise_cls(\"ArgumentError\", _t%d ? \"wrong number of arguments (given %d, expected 0)\" : \"wrong number of arguments (given %d, expected 0..1)\"); (sp_PolyPolyHash *)NULL; })", tp, pos, pos);
        }
        free(pb.p); free(pp.p);
        return 1;
      }
      free(pb.p); free(pp.p);
    }
  }
  if (argc != 0 || nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  /* an inlined method's `&b` forwards its caller's block, a literal the arm
     below takes, or none */
  int fwd = resolve_forwarded_block(c, blk);
  if (fwd != blk) {
    if (fwd >= 0) return 0;
    buf_puts(b, "sp_PolyPolyHash_new()");
    return 1;
  }
  int ex = nt_ref(nt, blk, "expression");
  Buf pb; memset(&pb, 0, sizeof pb);
  if (ex < 0 || !emit_block_arg_proc(c, ex, &pb)) { free(pb.p); return 0; }
  int tp = ++g_tmp;
  buf_printf(b, "({ sp_Proc *_t%d = %s; SP_GC_ROOT(_t%d); _t%d ? sp_PolyPolyHash_new_dproc(sp_dyn_hash_dproc, (void *)_t%d) : sp_PolyPolyHash_new(); })",
             tp, pb.p, tp, tp, tp);
  free(pb.p);
  return 1;
}

/* Is Array.new(n, fill)'s fill held only in its C temp across the array's
   allocation: a fresh handle box, or an object the
   operand builds where it stands (`Array.new(2, {})`, `Array.new(3, "x#{i}")`),
   which that allocation freed before the first push? A numeric fill holds no
   reference, and a variable's or a constant's is held where it is. */
static int array_fill_held_only_here(Compiler *c, int fill, int fh, const char *k) {
  NodeKind fk = nt_kind(c->nt, fill);
  if (repr_var_read_kind(fk)) return 0;
  if (fh) return 1;
  return !is_numeric_literal_tag(k) && operand_allocates_beside(c, fill);
}

/* Regexp.new(src [, opts]), and Regexp.compile, its alias: the pattern
   into a temp, its source handed over by length */
void emit_regexp_new(Compiler *c, int argc, const int *argv, Buf *b) {
  int tp = ++g_tmp, ts = ++g_tmp;
  /* Regexp.new(/re/): copying an existing Regexp reuses its source text and
     options (a second arg is ignored by CRuby in that case). Reading the
     source via sp_re_source avoids treating the pattern pointer as a
     C string (which yielded a garbage source, #2528). */
  if (repr_as_ty(c, argv[0]) == TY_REGEX) {
    Buf rv; memset(&rv, 0, sizeof rv);
    emit_expr(c, argv[0], &rv);
    /* the pattern once, and its source by its length: the source is the
       engine's own C string, with no tag byte for sp_str_byte_len to
       read, and one holding a NUL was cut there */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "void *_t%d = (void *)(%s);\n", ts, rv.p ? rv.p : "0");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = re_compile(sp_re_source(_t%d), (int64_t)sp_re_source_len(_t%d), sp_re_raw_flags(_t%d));\n",
               tp, ts, ts, ts);
    free(rv.p);
    buf_printf(b, "_t%d", tp);
    return;
  }
  /* A boxed argument is a Regexp or a String only at run time: a Regexp
     box is copied as above (the options it carries, any second argument
     ignored as CRuby ignores it), anything else reads as the String. It
     read as a String throughout, and a Regexp raised TypeError. */
  if (repr_of(c, argv[0]).kind == RK_BOXED) {
    int tv = ++g_tmp;
    Buf bv; memset(&bv, 0, sizeof bv);
    emit_boxed(c, argv[0], &bv);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);\n", tv, bv.p ? bv.p : "sp_box_nil()", tv);
    /* the options are evaluated whatever the pattern is, and converted
       only for a String: a Regexp ignores them, unknown letters and all */
    int to = -1;
    if (argc >= 2) {
      to = ++g_tmp;
      Buf ob; memset(&ob, 0, sizeof ob);
      emit_boxed(c, argv[1], &ob);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d);\n", to, ob.p ? ob.p : "sp_box_nil()", to);
      free(ob.p);
    }
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d;\n", tp);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX) { void *_t%d = _t%d.v.p; "
                      "_t%d = re_compile(sp_re_source(_t%d), (int64_t)sp_re_source_len(_t%d), sp_re_raw_flags(_t%d)); }\n",
               tv, tv, ts, tv, tp, ts, ts, ts);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "else { const char *_t%d = sp_poly_arg_str_chk(_t%d); "
                      "_t%d = re_compile(_t%d, (int64_t)(_t%d ? sp_str_byte_len(_t%d) : 0), ",
               ts, tv, tp, ts, ts, ts);
    if (to >= 0) buf_printf(g_pre, "sp_re_opts_from_poly(_t%d)); }\n", to);
    else buf_puts(g_pre, "0); }\n");
    free(bv.p);
    buf_printf(b, "_t%d", tp);
    return;
  }
  /* Emit the pattern value into a local buffer first: an interpolated arg
     whose embedded call roots its own args pushes those decls to g_pre,
     which must land as whole statements BEFORE this temp's decl line, not
     inside its initializer. */
  Buf pv; memset(&pv, 0, sizeof pv);
  emit_str_expr(c, argv[0], &pv);   /* Regexp.new(nil) is CRuby's TypeError */
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "const char *_t%d = %s;\n", ts, pv.p ? pv.p : "\"\"");
  free(pv.p);
  /* the option arg (Integer bits, or a truthy value == IGNORECASE) maps to
     the internal flag bits (#3055) */
  Buf flagbuf; memset(&flagbuf, 0, sizeof flagbuf);
  emit_re_opts_flags(c, argc, argv, &flagbuf);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "mrb_regexp_pattern *_t%d = re_compile(_t%d, (int64_t)(_t%d ? sp_str_byte_len(_t%d) : 0), %s);\n",
             tp, ts, ts, ts, flagbuf.p ? flagbuf.p : "0");
  free(flagbuf.p);
  buf_printf(b, "_t%d", tp);
}

/* Array.new(n, v)'s size n, written into g_pre ahead of the fill v, as
   CRuby evaluates it first. CRuby converts it (#to_int, a boxed value's
   check, nil's TypeError) only after v ran, so a size that is no plain
   Integer, beside a fill that can run code, is held as it is in _t<*ts>,
   and array_new_size_convert converts it after the fill: answers 1, or 2
   for a nilable Integer (`s.index(x)`), held as its oint, as read as a
   plain value its nil raised ahead of the fill. Any other size goes into
   the sp_int _t<tn> converted (answers 0). */
/* (A fill with no effect of its own is still read before the conversion
   when the size's #to_int, asked at the size it converts, may change what
   it reads, a global or an ivar the method writes; only a literal reads the
   same either way.) */
static int array_fill_reads_same_after(Compiler *c, int size, int fill) {
  if (subtree_has_side_effect(c, fill)) return 0;
  NodeKind k = nt_kind(c->nt, fill);
  if (k == NK_IntegerNode || k == NK_FloatNode || k == NK_StringNode || k == NK_SymbolNode ||
      k == NK_NilNode || k == NK_TrueNode || k == NK_FalseNode)
    return 1;
  return !prog_has_conv_method(c, size, "to_int", TY_INT);
}
static int array_new_size_hold(Compiler *c, int size, int fill, int after, int tn, int *ts) {
  Repr sr = repr_of(c, size);
  /* (after: code of the program's runs between the size and the call, a
     `&` operand typed nil, so the size converts after it, as CRuby's) */
  int late = (after || !array_fill_reads_same_after(c, size, fill)) && nt_kind(c->nt, size) != NK_SplatNode &&
             g_n_argov < MAX_ARG_OVERRIDE &&
             (sr.kind == RK_BOXED || sr.big || repr_opt_kind(c, size) == TY_INT ||
              repr_as_ty(c, size) != TY_INT);
  if (!late) {
    Buf nb; memset(&nb, 0, sizeof nb); emit_int_expr(c, size, &nb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_int _t%d = %s;\n", tn, nb.p ? nb.p : "");
    free(nb.p);
    return 0;
  }
  *ts = hold_operand_pre_repr(c, size, sr, ++g_tmp, 1);
  return sr.kind == RK_OPT && sr.as_ty == TY_INT ? 2 : 1;
}
/* The size array_new_size_hold held in _t<ts> (form 1, or 2 for its oint),
   converted into the sp_int _t<tn> where CRuby converts it; then the
   indent of the line after it. */
static void array_new_size_convert(Compiler *c, int size, int form, int ts, int tn) {
  int slot = form == 2 ? view_bind_temp_o(size, ts) : view_bind_temp(size, ts);
  Buf nb; memset(&nb, 0, sizeof nb); emit_int_expr(c, size, &nb);
  view_unbind(slot);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", tn, nb.p ? nb.p : "0");
  free(nb.p);
  emit_indent(g_pre, g_indent);
}

/* Whether `Cls.new(...)` on the builtin exception cn has its arguments read by the run time, as initialize
   reads them: a splat's count is the run time's (the classes whose initialize takes arguments of its own
   keep their arms), and so is a `**h` keyword hash of the classes that take key: and receiver: (K-061: the
   arm that reads literal keywords recorded neither the key nor the receiver of a `**h`). */
static int exc_new_args_at_run_time(const NodeTable *nt, const char *cn, int argc, const int *argv) {
  return (nt_argv_has_splat(nt, argv, argc) && !exc_init_takes_own_args(cn)) ||
         (nt_argv_has_kwsplat(nt, argv, argc) && exc_attrs_family_name(cn));
}
/* Array.new(n) with a block filling a fresh result (_tr, of kind k): the
   walk over i in [0, n) runs inside an outer loop of runs of up to
   SP_FRESH_CAP, each run's slots made ahead of it (sp_<k>Array_fresh_to);
   opens both loops (the caller closes both) and leaves g_indent inside the
   inner one's body less one, as the plain walk's header does. */
static void array_new_fresh_runs(const char *k, int tr, int tn, int ti, int trun, int tend) {
  buf_printf(g_pre, "for (sp_int _t%d = 0, _t%d; _t%d < _t%d; _t%d = _t%d) {\n", trun, tend, trun, tn, trun, tend);
  g_indent++;
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "_t%d = _t%d - _t%d > SP_FRESH_CAP ? _t%d + SP_FRESH_CAP : _t%d;\n", tend, tn, trun, trun, tn);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (_t%d > _t%d->len) sp_%sArray_fresh_to(_t%d, _t%d, _t%d);\n", tend, tr, k, tr, tend, tn);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "for (sp_int _t%d = _t%d; _t%d < _t%d; _t%d++) {\n", ti, trun, ti, tend, ti);
}

/* The block's result waits through ensure before the Array takes it. Its
   carrier uses the element storage representation, including String handles. */
static TyKind array_new_next_slot(Compiler *c, const char *k, TyKind at, TyKind elem, int nilable, int tmp, int *out_h) {
  TyKind et = sp_streq(k, "Poly") ? TY_POLY : elem;
  TyKind held = typed_elem_held(at);
  int eh = typed_elem_is_handle(at);
  if (held != TY_UNKNOWN) et = held;
  emit_indent(g_pre, g_indent);
  if (sp_streq(k, "Ptr")) { et = TY_UNKNOWN; eh = 0; buf_printf(g_pre, "void *_t%d = NULL; SP_GC_ROOT(_t%d);\n", tmp, tmp); }
  else if (et == TY_POLY) { eh = 0; buf_printf(g_pre, "sp_RbVal _t%d = sp_box_nil();\n", tmp); }
  else if (nilable) { eh = 0; buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(et), tmp, oint_nil(et)); }
  else { emit_ctype_h(c, et, eh, g_pre); buf_printf(g_pre, " _t%d = %s;\n", tmp, eh ? "NULL" : default_value_from_compiler(c, et)); }
  if (ty_gc_rootable(c, et)) { emit_indent(g_pre, g_indent); emit_gc_root_tmp_h(c, et, eh, tmp, g_pre); buf_puts(g_pre, "\n"); }
  if (out_h) *out_h = eh;
  return et;
}

static int emit_new_call_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, int *out);

/* A builtin exception whose own initialize reads more than the message (NameError's name, NoMethodError's
   args, KeyError's and FrozenError's key: and receiver:, SystemExit's status ...) is built by a native arm.
   CRuby's initialize of those reads its arguments and then calls super with the message alone, so a
   reopening of StandardError#initialize (or Exception's) runs on that message. The initialize it would
   run, or -1: a reopening between the class and StandardError (NameError's under NoMethodError) is handed
   other arguments, so those keep the construction they had. */
static int native_exc_reinit_initialize(Compiler *c, int id, const char *cn) {
  if (!(exc_init_takes_own_args(cn) || is_exc_receiver_kw_class(cn))) return -1;
  return exc_reinit_initialize_above(c, id, cn, 1);
}
/* Whether `Cls.new(...)` on the native-armed exception cn gives a message: CRuby's initialize of those
   classes takes the keywords, the name, the args and a status off the arguments and calls super with what is
   left, so none left is a super without an argument. A first argument that is a status (an Integer or
   true/false) is SystemExit's, not its message. */
static int native_exc_msg_given(Compiler *c, const char *cn, int argc, const int *argv) {
  const NodeTable *nt = c->nt;
  int kwh = nt_argv_kwh(nt, argv, argc);
  int pos = argc - (kwh >= 0 ? 1 : 0);
  if (pos >= 1 && sp_streq(cn, "SystemExit")) {
    TyKind t = repr_as_ty(c, argv[0]);
    if (t == TY_INT || t == TY_BOOL) pos--;
  }
  return pos >= 1;
}
/* the call whose native construction the reopening wraps (its arms are asked again inside) */
static int g_native_reinit_id = -1;

/* `Cls.new(...)` on the builtin exception cn: a reopening's own initialize runs on the runtime's exception
   (not for the error a dispatcher's no-method arm builds, builtin_new); else a native arm builds it and a
   reopening above runs on its message (native_exc_reinit_initialize). 1 = the call is emitted into b. */
static int emit_builtin_exc_new_reopened(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name,
                                         int recv, const char *cn, int argc, const int *argv, int *out) {
  if (nt_int(nt, id, "builtin_new", 0)) return 0;
  int rim = exc_builtin_reopen_initialize(c, id, cn, argc, argv);
  if (rim >= 0) { emit_exc_reopen_construct_as(c, cn, rim, nt_ref(nt, id, "arguments"), -1, id, b); *out = 1; return 1; }
  if (g_native_reinit_id == id) return 0;
  int sri = native_exc_reinit_initialize(c, id, cn);
  if (sri < 0) return 0;
  /* the native arms run again for this call, into a buffer of their own: their text is wrapped only if
     one of them took the call */
  Buf in; memset(&in, 0, sizeof in);
  g_native_reinit_id = id;
  int r = emit_new_call_arms(c, id, &in, nt, name, recv, argc, argv, out);
  g_native_reinit_id = -1;
  if (r && in.p) {
    int t = 0;
    syserr_reinit_open(&t, b);
    buf_puts(b, in.p);
    reinit_close(c, sri, t, native_exc_msg_given(c, cn, argc, argv), id, b);
  }
  free(in.p);
  return r;
}

/* The argument list of a constructor call `sp_<ci>_new(...)` for the call
   id, built for the class value cls: a site class's class first
   (emit_ctor_rt_arg), then initialize initm's arguments, then an explicit
   `&blk` on a non-yielding initialize as a trailing sp_Proc* (the
   constructor accepts and forwards it). */
void emit_ctor_new_args(Compiler *c, int id, int ci, int initm, const char *rtid, Buf *b) {
  const char *lead = emit_ctor_rt_arg(c, ci, rtid, b);
  if (initm < 0) return;
  emit_args_filled(c, initm, nt_ref(c->nt, id, "arguments"), lead, b);
  emit_ctor_block_slot(c, id, initm, c->scopes[initm].nparams > 0 ? ", " : lead, b);
}

/* See codegen_call_arms.h. */
/* The class value a `new` on receiver recv naming class ci builds for
   (emit_ctor_rt_arg), into out (n bytes): for a site class, the
   receiver's own value, a constant or a local that may hold a class made at
   run time; NULL for any other class. */
const char *ctor_recv_rtid(Compiler *c, int ci, int recv, char *out, size_t n) {
  if (ci < 0 || !cplan_rt_site(c, ci)) return NULL;
  Buf rb; memset(&rb, 0, sizeof rb);
  emit_expr(c, recv, &rb);
  const char *id = rb.p ? ctor_rt_id(rb.p, out, n) : NULL;
  free(rb.p);
  return id;
}

/* Is the self expression `e` a C identifier (`self`, or the temporary an
   initialize inlined at its `new` writes its object into)? A Hash.new
   default block takes a pointer self by it. */
static int dproc_self_is_ident(const char *e) {
  if (!e || !*e || (*e >= '0' && *e <= '9')) return 0;
  for (const char *p = e; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_')) return 0;
  return 1;
}
/* A local statically holding one class constant dispatches like the
   constant itself (`k = Klass; k.new(...)`), boxed to match the poly type
   of a class-variable construction (#2653). */
static int emit_static_local_new_call(Compiler *c, int id, int ci, int recv, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  CtorPlan cp = cplan_ctor(c, id, ci, 0);
  if (cp.kind == CK_NONE) return 0;
  char rcb[256]; const char *rcls = ctor_recv_rtid(c, ci, recv, rcb, sizeof rcb);
  if (cp.is_native && emit_native_ctor(c, id, ci, argc, argv, b)) return 1;
  if (cp.is_struct) return 0;
  if (!cp.is_module && !cp.is_exc)
    emit_new_arity_check(c, id, ci, argc, argv, g_pre);
  if (ctor_run_allocates(c, id, cp.run) || ctor_needs_self_defaults_argv(c, cp.initm, argv, argc)) {
    buf_printf(b, cp.is_value ? "sp_box_vobj_%s(" : "sp_box_obj(", c->classes[ci].c_name);
    emit_ctor_alloc_init(c, ci, cp.initm, nt_ref(nt, id, "arguments"), id, rcls, b);
    if (cp.is_value) buf_puts(b, ")");
    else { buf_puts(b, ", "); arysub_box_id(c, ty_object(ci), b); buf_puts(b, ")"); }
    return 1;
  }
  if (cp.is_value) buf_printf(b, "sp_box_vobj_%s(sp_%s_new(", c->classes[ci].c_name, c->classes[ci].c_name);
  else buf_printf(b, "sp_box_obj(sp_%s_new(", c->classes[ci].c_name);
  emit_ctor_new_args(c, id, ci, cp.initm, rcls, b);
  if (cp.is_value) buf_puts(b, "))");
  else { buf_puts(b, "), "); arysub_box_id(c, ty_object(ci), b); buf_puts(b, ")"); }
  return 1;
}
static int emit_new_call_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, int *out) {
  if (!(recv >= 0 && (is_hash_constructor(name)))) return 0;
  NodeKind rk = nt_kind(nt, recv);
  int bcv_kept = nt_int(nt, id, "bcv_kept", 0);
  /* a local statically holding one class constant dispatches like the
     constant itself (k = Klass; k.new(...)) */
  if (!bcv_kept && rk == NK_LocalVariableReadNode && class_var_static_ci(c, recv) >= 0 &&
      emit_static_local_new_call(c, id, class_var_static_ci(c, recv), recv, argc, argv, b)) {
    *out = 1; return 1;
  }
  if (nt_is_const_ref_kind(rk) ||
      (!bcv_kept && rk == NK_LocalVariableReadNode && class_var_static_ci(c, recv) >= 0) ||
      (rk == NK_CallNode && class_def_is_record_call(nt, recv))) {
    int ci = rk == NK_LocalVariableReadNode ? class_var_static_ci(c, recv)
           : rk == NK_CallNode ? anon_struct_ci_for_value(c, recv)
                                                    : const_node_class_index(c, recv);
    char rcb[256]; const char *rcls = ctor_recv_rtid(c, ci, recv, rcb, sizeof rcb);
    /* a reopened builtin (`class String; def ...`) with no user-defined
       self.new keeps its builtin constructor: fall past the user-ctor logic
       to the builtin cn handler below (#3109). The error a dispatcher's
       no-method arm builds (builtin_new) names ::NoMethodError / ::NameError
       where a nested definition shadows the name: that path is the builtin's too. */
    const char *bcn_new = const_recv_builtin_name(c, recv);
    int allow_reopen = rk == NK_ConstantReadNode || nt_int(nt, id, "builtin_new", 0) || bcn_new != NULL;
    CtorPlan cp = cplan_ctor(c, id, ci, allow_reopen);
    if (cp.kind != CK_NONE && cp.kind != CK_REOPEN_BUILTIN) {
      /* native (C-backed) class: the declared constructor (see emit_native_ctor) */
      if (cp.is_native && emit_native_ctor(c, id, ci, argc, argv, b)) { *out = 1; return 1; }
      if (cp.is_struct) refuse_from_plan(c, id, CRF_RECORD_NEW, "refuse-record-new");
      switch (cp.kind) {
      case CK_RECORD:
        *out = emit_struct_new_call(c, id, ci, argc, argv, b);
        return 1;
      case CK_EXC:
        /* a yielding initialize takes this site's block the way any class's does */
        if (cp.initm >= 0 && c->scopes[cp.initm].yields && nt_ref(nt, id, "block") >= 0 &&
            (emit_ctor_yield_inline(c, id, ci, NULL, b) || emit_ctor_new_with_proc(c, id, ci, NULL, b))) { *out = 1; return 1; }
        if (cp.initm >= 0 && (ctor_run_allocates(c, id, cp.run) || ctor_needs_self_defaults_argv(c, cp.initm, argv, argc)))
          emit_ctor_alloc_init(c, ci, cp.initm, nt_ref(nt, id, "arguments"), id, NULL, b);
        else if (cp.initm >= 0) {
          buf_printf(b, "sp_%s_new(", c->classes[ci].c_name);
          emit_args_filled(c, cp.initm, nt_ref(nt, id, "arguments"), "", b);
          emit_ctor_block_slot(c, id, cp.initm, c->scopes[cp.initm].nparams > 0 ? ", " : "", b);
          buf_puts(b, ")");
        }
        else emit_exc_new_no_init(c, id, ci, argc, argv, b);
        *out = 1;
        return 1;
      case CK_USER_NEW:
        /* user-defined def self.new takes precedence over the constructor:
           the receiving class rides in when the body reads it (#4217) */
        buf_puts(b, mc_method(c, &c->scopes[cp.user_new]));
        buf_puts(b, "(");
        { const char *ld = emit_cmethod_self_cls_arg(c, cp.user_new, ci, rcls, b);
          emit_args_filled(c, cp.user_new, nt_ref(nt, id, "arguments"), ld, b);
          emit_ctor_block_slot(c, id, cp.user_new, ctor_blk_lead(b), b); }
        buf_puts(b, ")");
        *out = 1;
        return 1;
      case CK_NATIVE_SUB: {
        /* a subclass of a native class with no initialize of the program's
           (#9269): allocated, then set up by the in-place twin of the native
           constructor the arguments select */
        int t = ++g_tmp;
        char tn[32]; snprintf(tn, sizeof tn, "_t%d", t);
        Buf ib = {0};
        const char *sv = g_native_into;
        g_native_into = tn;
        int ok = emit_native_ctor(c, id, c->classes[ci].nsub_root - 1, argc, argv, &ib);
        g_native_into = sv;
        if (ok) {
          const char *cn = c->classes[ci].c_name;
          buf_printf(b, "({ sp_%s *%s = sp_%s_new(); SP_GC_ROOT(%s); %s; %s; })", cn, tn, cn, tn, ib.p, tn);
          free(ib.p);
          *out = 1;
          return 1;
        }
        free(ib.p);
      }
      /* fall through to ordinary construction if no native overload matched */
      case CK_OBJECT:
        /* yielding initialize: inline its body at the call site (the block
           feeds the yields; the emitted constructor only allocates) */
        if (emit_ctor_yield_inline(c, id, ci, rcls, b) || emit_ctor_new_with_proc(c, id, ci, rcls, b)) { *out = 1; return 1; }
        /* Extra/missing positional args to a fixed-arity initialize raise
           ArgumentError at the .new site, as in MRI; the check emits the raise
           into the prelude and the (dead) construction below keeps the type. */
        emit_new_arity_check(c, id, ci, argc, argv, g_pre);
        /* a default reading the instance runs on the allocated object, and a
           version the constructor does not run on it too */
        if (ctor_run_allocates(c, id, cp.run) || ctor_needs_self_defaults_argv(c, cp.initm, argv, argc)) {
          emit_ctor_alloc_init(c, ci, cp.initm, nt_ref(nt, id, "arguments"), id, rcls, b);
          *out = 1;
          return 1;
        }
        buf_printf(b, "sp_%s_new(", c->classes[ci].c_name);
        emit_ctor_new_args(c, id, ci, cp.initm, rcls, b);
        buf_puts(b, ")");
        *out = 1;
        return 1;
      case CK_MODULE:
        /* A module has no `new`: `M.new(v)` is CRuby's NoMethodError, once
           the arguments have run in source order. */
        emit_args_run(c, argv, argc);
        buf_puts(b, "(");
        buf_printf(b, "sp_raise_cls(\"NoMethodError\", \"undefined method 'new' for module %s\")",
                   class_ruby_name(c, ci) ? class_ruby_name(c, ci) : c->classes[ci].name);
        emit_raise_placeholder(c, id, b);
        *out = 1;
        return 1;
      default: break;
      }
    }
    /* a builtin exception by its whole path (Errno::ENOENT) or builtin alias */
    const char *cn = superclass_builtin_exc_name(c, nt, recv);
    if (!cn) cn = const_recv_builtin_name(c, recv); if (!cn) cn = nt_str(nt, recv, "name");
    if (cn && is_exc_name(cn)) {
      /* a reopening's own initialize runs on the runtime's exception, but
         not for the error a dispatcher's no-method arm builds (builtin_new) */
      if (emit_builtin_exc_new_reopened(c, id, b, nt, name, recv, cn, argc, argv, out)) return 1;
      /* SystemCallError#initialize builds the message from the errno:
         Errno::ENOENT.new("x") is "No such file or directory - x", and
         SystemCallError.new("x", 2) an Errno::ENOENT */
      if (emit_syserr_family_new_reopened(c, id, cn, argc, argv, b)) { *out = 1; return 1; }
      /* `.new(*a)`: how many arguments the splat gives is the run time's,
         which reads them as initialize does. The classes whose initialize
         takes arguments of its own keep their arms below. */
      if (exc_new_args_at_run_time(nt, cn, argc, argv)) {
        emit_exc_new_runtime_args(c, id, -1, cn, argc, argv, b);
        { *out = 1; return 1; }
      }
      /* SignalException.new(sig) / Interrupt.new(msg?): the message is the
         SIG-name and #signo is carried (#2762) */
      if (sp_streq(cn, "SignalException")) {
        if (argc == 0) {
          buf_puts(b, "((sp_Exception *)(sp_raise_cls(\"ArgumentError\","
                      " \"wrong number of arguments (given 0, expected 1..2)\"), NULL))");
          { *out = 1; return 1; }
        }
        if (argc >= 2) {
          /* SignalException.new(signo, msg): the message overrides SIG<name>
             (Integer signal form only, checked at runtime) (#3073) */
          buf_puts(b, "sp_signal_exc_new_m(");
          emit_boxed(c, argv[0], b);
          buf_puts(b, ", ");
          emit_exc_msg_arg(c, argv[1], b);
          buf_puts(b, ")");
          { *out = 1; return 1; }
        }
        buf_puts(b, "sp_signal_exc_new(");
        emit_boxed(c, argv[0], b);
        buf_puts(b, ")");
        { *out = 1; return 1; }
      }
      if (sp_streq(cn, "Interrupt")) {
        buf_puts(b, "sp_interrupt_new(");
        emit_exc_msg_arg(c, argc >= 1 ? argv[0] : -1, b);
        buf_puts(b, ")");
        { *out = 1; return 1; }
      }
      /* UncaughtThrowError.new(tag, value) requires both arguments; fewer
         raises ArgumentError like CRuby (#3088) */
      if (sp_streq(cn, "UncaughtThrowError") && argc < 2) {
        buf_printf(b, "((sp_Exception *)(sp_raise_cls(\"ArgumentError\","
                      " \"wrong number of arguments (given %d, expected 2)\"), NULL))", argc);
        { *out = 1; return 1; }
      }
      /* SystemExit.new(status = true, msg = "exit"): a leading Integer or
         boolean is the status; a String is the message (#2761) */
      if (sp_streq(cn, "SystemExit")) {
        emit_sysexit_new(c, id, -1, argc, argv, b);
        { *out = 1; return 1; }
      }
      /* trailing `key:`/`receiver:` keywords (KeyError.new(msg, key:,
         receiver:), NameError.new(msg, receiver:)): carry them for the
         introspection accessors (#2753, #2754). NoMatchingPatternKeyError
         takes key: and matchee:, kept where the receiver is. */
      int pm_key = sp_streq(cn, "NoMatchingPatternKeyError");
      if (nt_argv_kwh(nt, argv, argc) >= 0) {
        int kn2 = 0;
        const int *kel2 = nt_arr(nt, argv[argc - 1], "elements", &kn2);
        int key_v = -1, recv_v = -1, other = 0;
        for (int ke = 0; ke < kn2; ke++) {
          NodeKind kk = nt_kind(nt, kel2[ke]);
          int kk2 = (kk == NK_AssocNode) ? nt_ref(nt, kel2[ke], "key") : -1;
          const char *knm = (kk2 >= 0 && nt_kind(nt, kk2) == NK_SymbolNode)
                              ? nt_str(nt, kk2, "value") : NULL;
          if (knm && sp_streq(knm, "key")) key_v = nt_ref(nt, kel2[ke], "value");
          else if (knm && sp_streq(knm, pm_key ? "matchee" : "receiver")) recv_v = nt_ref(nt, kel2[ke], "value");
          else other = 1;
        }
        if (!other && key_v < 0 && recv_v >= 0 && is_name_error_class(cn)) {
          emit_name_error_new_kw(c, cn, argc, argv, recv_v, b);
          { *out = 1; return 1; }
        }
        if (!other && (key_v >= 0 || recv_v >= 0)) {
          int te3 = ++g_tmp;
          buf_printf(b, "({ sp_Exception *_t%d = sp_exc_new(\"%s\", ", te3, cn);
          emit_exc_msg_arg(c, argc >= 2 ? argv[0] : -1, b);
          buf_printf(b, "); SP_GC_ROOT(_t%d);", te3);
          if (key_v >= 0) {
            buf_printf(b, " _t%d->xkey = ", te3);
            emit_boxed(c, key_v, b); buf_puts(b, ";");
          }
          else if (sp_streq(cn, "KeyError") || pm_key) buf_printf(b, " _t%d->has_key = 0;", te3);
          if (recv_v < 0) buf_printf(b, " _t%d->has_recv = 0;", te3);
          if (recv_v >= 0) {
            buf_printf(b, " _t%d->xrecv = ", te3);
            emit_boxed(c, recv_v, b);
            buf_printf(b, "; _t%d->has_recv = 1;", te3);
          }
          buf_printf(b, " _t%d; })", te3);
          { *out = 1; return 1; }
        }
      }
      /* NameError.new(msg, name) / NoMethodError.new(msg, name): carry the
         missing name for the #name accessor (rooted across the alloc). */
      if (argc >= 2 && is_name_error_class(cn)) {
        /* NoMethodError.new(msg, name, args): the third argument is the
           failed call's argument list, read back by #args (#3042). */
        int tn2 = ++g_tmp, te2 = ++g_tmp, ta2 = -1;
        int has_args = argc >= 3 && is_no_method_error_class(cn);
        buf_printf(b, "({ sp_RbVal _t%d = ", tn2);
        emit_boxed(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", tn2);
        if (has_args) {
          ta2 = ++g_tmp;
          buf_printf(b, " sp_RbVal _t%d = ", ta2);
          emit_boxed(c, argv[2], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", ta2);
        }
        buf_printf(b, " sp_Exception *_t%d = sp_exc_new(\"%s\", ", te2, cn);
        emit_expr(c, argv[0], b);
        buf_printf(b, "); _t%d->xname = _t%d;", te2, tn2);
        /* NameError.new(msg, name) records no receiver, and #receiver
           raises rather than answering nil for it (#3036) */
        buf_printf(b, " _t%d->has_recv = 0;", te2);
        if (has_args) buf_printf(b, " _t%d->xkey = _t%d;", te2, ta2);
        /* NoMethodError.new(msg, name, args, private): the fourth argument
           drives #private_call? (#3042) */
        if (argc >= 4 && is_no_method_error_class(cn)) {
          buf_printf(b, " _t%d->priv_call = ", te2);
          emit_cond(c, argv[3], b);
          buf_puts(b, ";");
        }
        buf_printf(b, " _t%d; })", te2);
        { *out = 1; return 1; }
      }
      /* builtin exception class .new(msg): any object can be the message,
         a non-String coerces via to_s (#2741). Built this way it recorded
         neither a key nor a receiver, and the accessors for those raise
         rather than answering nil (#3030). */
      int clr_recv = is_exc_receiver_kw_class(cn) || pm_key;
      int clr_key = sp_streq(cn, "KeyError") || pm_key;
      int tex = clr_recv || clr_key ? ++g_tmp : 0;
      if (tex) buf_printf(b, "({ sp_Exception *_t%d = ", tex);
      Buf mh; memset(&mh, 0, sizeof mh);
      int mk, hm = argc >= 1 && repr_as_ty(c, argv[0]) == TY_STRING && exc_msg_hold(c, argv[0], b, &mh, &mk);
      if (hm) buf_puts(b, "((sp_Exception *)sp_exc_attach_msg(");
      buf_printf(b, "sp_exc_new(\"%s\", ", cn);
      if (argc >= 1) {
        /* an explicitly given message stays, even empty; only a message-less
           .new falls back to the class name (#3713) */
        if (repr_as_ty(c, argv[0]) == TY_STRING) {
          buf_puts(b, "sp_exc_msg_given("); emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else {
          /* nil is not a message: it falls back to the class name like the
             no-argument form, while an empty string stays empty (#3812) */
          int mt = ++g_tmp;
          buf_printf(b, "({ sp_RbVal _t%d = ", mt); emit_boxed(c, argv[0], b);
          buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? (&(\"\\xff\")[1])"
                        " : sp_exc_msg_given(sp_poly_to_s(_t%d)); })", mt, mt);
        }
      }
      else buf_puts(b, "(&(\"\\xff\")[1])");
      buf_puts(b, ")");
      if (hm) buf_printf(b, ", %s))", mh.p);
      if (hm) exc_msg_release(b, mk);
      free(mh.p);
      if (tex) {
        buf_puts(b, ";");
        if (clr_recv) buf_printf(b, " _t%d->has_recv = 0;", tex);
        if (clr_key) buf_printf(b, " _t%d->has_key = 0;", tex);
        buf_printf(b, " _t%d; })", tex);
      }
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "String")) {
      /* String.new(str = "", capacity:, encoding:): always a mutable heap copy.
         The capacity/encoding keyword arguments are hints that do not change
         the value, so the content is the leading positional argument (when it
         is not itself the keyword hash). emit_str_expr emits it as a plain
         `const char *` for sp_str_dup_external, unboxing a poly-typed
         argument through sp_poly_arg_str_chk (which raises TypeError like
         CRuby for a non-String, non-to_str value). */
      NodeKind a0k = argc >= 1 ? nt_kind(nt, argv[0]) : NK_NONE;
      int has_content = argc >= 1 && a0k != NK_KeywordHashNode;
      /* sp_str_dup, not sp_str_dup_external: the argument is a spinel
         string, whose length is in its header. _external sizes with strlen,
         which is right for a C string from getenv and wrong here -- it cut
         String.new("a\0b") down to one byte while the same literal kept all
         three, so a copy silently lost data a literal did not. */
      /* `encoding:` does change the value: String.new(encoding: BINARY)
         is an ASCII-8BIT buffer, whose appended Integers are bytes
         (#5538). It tags the copy the way force_encoding would. */
      int kwh = nt_argv_kwh(nt, argv, argc);
      int enc_kw = -1, cap_kw = -1, kw_dyn = 0, nbad = 0;
      char bad_keys[200]; bad_keys[0] = 0;
      if (kwh >= 0) {
        int en = 0; const int *el = nt_arr(nt, argv[argc - 1], "elements", &en);
        for (int e = 0; e < en; e++) {
          int key = nt_kind(nt, el[e]) == NK_AssocNode ? nt_ref(nt, el[e], "key") : -1;
          const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
          if (!kn) { kw_dyn = 1; break; }
          if (sp_streq(kn, "encoding")) enc_kw = nt_ref(nt, el[e], "value");
          else if (sp_streq(kn, "capacity")) cap_kw = nt_ref(nt, el[e], "value");
          else {
            char insp[128];
            kw_key_inspect(kn, 1, insp, sizeof insp);
            kw_names_add(bad_keys, sizeof bad_keys, &nbad, insp);
          }
        }
      }
      if (!kw_dyn && nbad > 0) {
        int en = 0; const int *el = nt_arr(nt, argv[argc - 1], "elements", &en);
        buf_puts(b, "({ ");
        if (has_content) {
          int a0 = a0k == NK_SplatNode ? nt_ref(nt, argv[0], "expression") : argv[0];
          Buf eb, ep; memset(&eb, 0, sizeof eb); memset(&ep, 0, sizeof ep);
          Buf *sp = g_pre; g_pre = &ep;
          if (a0 >= 0) emit_expr_for_effect(c, a0, &eb);
          g_pre = sp;
          if (ep.len) buf_puts(b, ep.p);
          if (eb.len) { buf_puts(b, "(void)("); buf_puts(b, eb.p); buf_puts(b, "); "); }
          free(ep.p); free(eb.p);
        }
        for (int e = 0; e < en; e++) {
          Buf eb, ep; memset(&eb, 0, sizeof eb); memset(&ep, 0, sizeof ep);
          Buf *sp = g_pre; g_pre = &ep;
          emit_expr_for_effect(c, nt_ref(nt, el[e], "value"), &eb);
          g_pre = sp;
          if (ep.len) buf_puts(b, ep.p);
          if (eb.len) { buf_puts(b, "(void)("); buf_puts(b, eb.p); buf_puts(b, "); "); }
          free(ep.p); free(eb.p);
        }
        char msg[256];
        kw_error_message(msg, sizeof msg, "unknown", nbad, bad_keys);
        emit_poly_arity_raise(b, msg);
        buf_puts(b, " sp_str_empty_binary(); })");
        { *out = 1; return 1; }
      }
      Buf nb, nbp; memset(&nb, 0, sizeof nb); memset(&nbp, 0, sizeof nbp);
      Buf *nb_sv = g_pre;
      if (kw_dyn || cap_kw >= 0) g_pre = &nbp;
      /* String.new(*a): the content is the splat's one element, none is
         the empty String, and more raise ArgumentError. Taken as the one
         argument it was, the splatted Array went to the String slot. */
      if (has_content && a0k == NK_SplatNode &&
          (argc == 1 || (argc == 2 && nt_kind(nt, argv[1]) == NK_KeywordHashNode))) {
        int ta = ++g_tmp;
        buf_printf(&nb, "({ sp_PolyArray *_t%d = sp_poly_to_poly_array(sp_splat_to_array(", ta);
        emit_boxed(c, nt_ref(nt, argv[0], "expression"), &nb);
        buf_printf(&nb, ")); SP_GC_ROOT(_t%d); if (_t%d->len > 1) sp_raise_arity(_t%d->len, 0, 1, 0);"
                        " _t%d->len ? sp_str_dup(sp_poly_arg_str_chk(sp_PolyArray_get(_t%d, 0)))"
                        " : sp_str_empty_binary(); })", ta, ta, ta, ta, ta);
      }
      else if (has_content) { buf_puts(&nb, "sp_str_dup("); emit_str_expr(c, argv[0], &nb); buf_puts(&nb, ")"); }
      else buf_puts(&nb, "sp_str_empty_binary()");
      g_pre = nb_sv;
      if (kw_dyn) {
        /* Dynamic `**kw` or computed key: evaluate positional content first,
           build the boxed keyword hash, validate against encoding:/capacity:,
           check capacity: is an Integer, and apply encoding: if given. */
        int ts = ++g_tmp, thw = ++g_tmp, tf = ++g_tmp, tv = ++g_tmp, tm = ++g_tmp;
        Buf kb, kp; memset(&kb, 0, sizeof kb); memset(&kp, 0, sizeof kp);
        Buf *sp = g_pre; g_pre = &kp;
        emit_boxed(c, argv[argc - 1], &kb);
        g_pre = sp;
        buf_puts(b, "({ ");
        if (nbp.len) buf_puts(b, nbp.p);
        buf_printf(b, "const char *_t%d = %s; SP_GC_ROOT(_t%d); ", ts, nb.p ? nb.p : "sp_str_empty_binary()", ts);
        if (kp.len) buf_puts(b, kp.p);
        buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", thw, kb.p ? kb.p : "sp_box_nil()", thw);
        buf_printf(b, "sp_kwargs_verify(_t%d, (const char *const[]){\"encoding\", \"capacity\", 0}, (const char *const[]){0}, (const char *const[]){0}, 1); ", thw);
        buf_printf(b, "sp_bool _t%d = 0; sp_RbVal _t%d = sp_poly_hash_get_pair_val(_t%d, sp_box_sym(sp_sym_intern(\"capacity\")), &_t%d); "
                      "if (_t%d) (void)sp_poly_arg_int_chk(_t%d); ", tf, tv, thw, tf, tf, tv);
        buf_printf(b, "_t%d = 0; _t%d = sp_poly_hash_get_pair_val(_t%d, sp_box_sym(sp_sym_intern(\"encoding\")), &_t%d); "
                      "if (_t%d) { int _t%d = sp_force_encoding_mode(_t%d); if (_t%d == 1) sp_str_as_binary(_t%d); else if (_t%d == 0) sp_str_as_text(_t%d); } "
                      "_t%d; })", tf, tv, thw, tf, tf, tm, tv, tm, ts, tm, ts, ts);
        free(kb.p); free(kp.p);
      }
      else if (cap_kw >= 0) {
        /* Evaluate positional content, then every keyword value in Ruby source order,
           then validate capacity: as Integer and apply encoding: if given. */
        int ts = ++g_tmp, tc = -1, te = -1;
        int en = 0; const int *el = nt_arr(nt, argv[argc - 1], "elements", &en);
        buf_puts(b, "({ ");
        if (nbp.len) buf_puts(b, nbp.p);
        buf_printf(b, "const char *_t%d = %s; SP_GC_ROOT(_t%d); ", ts, nb.p ? nb.p : "sp_str_empty_binary()", ts);
        for (int e = 0; e < en; e++) {
          const char *kn = nt_str(nt, nt_ref(nt, el[e], "key"), "value");
          int ev = nt_ref(nt, el[e], "value");
          Buf eb, ep; memset(&eb, 0, sizeof eb); memset(&ep, 0, sizeof ep);
          Buf *sp = g_pre; g_pre = &ep;
          emit_boxed(c, ev, &eb);
          g_pre = sp;
          if (ep.len) buf_puts(b, ep.p);
          int tv = ++g_tmp;
          buf_printf(b, "sp_RbVal _t%d = %s; SP_GC_ROOT_RBVAL(_t%d); ", tv, eb.p ? eb.p : "sp_box_nil()", tv);
          if (kn && sp_streq(kn, "capacity")) tc = tv;
          else if (kn && sp_streq(kn, "encoding")) te = tv;
          free(ep.p); free(eb.p);
        }
        if (tc >= 0) buf_printf(b, "(void)sp_poly_arg_int_chk(_t%d); ", tc);
        if (te >= 0) {
          int tm = ++g_tmp;
          buf_printf(b, "int _t%d = sp_force_encoding_mode(_t%d); if (_t%d == 1) sp_str_as_binary(_t%d); else if (_t%d == 0) sp_str_as_text(_t%d); ",
                     tm, te, tm, ts, tm, ts);
        }
        buf_printf(b, "_t%d; })", ts);
      }
      else if (enc_kw >= 0) emit_str_force_encoding(c, "force_encoding", nb.p ? nb.p : "", &enc_kw, 1, b);
      else buf_puts(b, nb.p ? nb.p : "");
      free(nb.p); free(nbp.p);
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Object") && argc == 0) {
      buf_puts(b, "sp_box_obj(sp_Object_new(), SP_BUILTIN_OBJECT)");
      { *out = 1; return 1; }
    }
    /* BasicObject.new: the same blank instance, tagged with the root's
       cls_id so #class answers BasicObject (#2658) */
    if (cn && sp_streq(cn, "BasicObject") && argc == 0) {
      buf_puts(b, "sp_box_obj(sp_Object_new(), SP_BUILTIN_BASIC_OBJECT)");
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Mutex")) { buf_puts(b, "sp_Mutex_new()"); { *out = 1; return 1; } }
    /* Monitor is a Mutex with reentrancy on: `m.synchronize { m.synchronize
       { } }` is what it is for, and a plain Mutex raises ThreadError there.
       Gated like the docs say -- CRuby only defines Monitor after
       `require "monitor"`. */
    if (cn && sp_streq(cn, "Monitor") && sp_feature_enabled("monitor")) {
      buf_puts(b, "sp_Monitor_new()"); { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "ConditionVariable")) {
      buf_puts(b, "sp_CondVar_new()"); { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Enumerator") && nt_ref(nt, id, "block") >= 0) {
      /* Enumerator.new(size) { |y| ... }: a fiber-backed generator where
         `y << v` lowers to a Fiber.yield. The optional leading arg is the
         #size (a value or a callable), stored on the enumerator. */
      emit_fiber_new(c, id, b, 1, argc >= 1 ? argv[0] : -1);
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Thread") && nt_ref(nt, id, "block") < 0) {
      /* Thread.new without a block is a ThreadError, not a NameError (#2978) */
      buf_printf(b, "(sp_raise_cls(\"ThreadError\", (&(\"\\xff\" \"must be called with a block\")[1])), %s)",
                 default_value_from_compiler(c, repr_as_ty(c, id)));
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Fiber") && nt_ref(nt, id, "block") < 0) {
      buf_printf(b, "(sp_raise_cls(\"ArgumentError\", (&(\"\\xff\" \"tried to create Proc object without a block\")[1])), %s)",
                 default_value_from_compiler(c, repr_as_ty(c, id)));
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Thread") && nt_ref(nt, id, "block") >= 0) {
      /* Thread.new(arg): an eager green thread wrapping a fiber built exactly
         like a Fiber.new block (the block result lands in fiber->yielded_value,
         read back by #value). Thread.new's arguments become the block's
         params on entry; they are handed to the scheduler as the thread arg. */
      /* __FILE__/__LINE__ resolve through the emitted #line directives to
         the Ruby creation site, which #inspect carries (#3126) */
      /* The fiber and the argument are both allocations, and each is the
         other's sibling argument: a root taken inside a statement expression
         is popped at its closing brace, before the sibling is evaluated, so
         the argument array of `Thread.new(lo, hi) { |a, b| }` sat unrooted
         through the fiber's allocation and a collection there freed it --
         the next Thread.new was handed the same array, and two threads ran
         with one's arguments. Both go into temps rooted for the whole call. */
      int tfb = ++g_tmp, targ = ++g_tmp;
      buf_printf(b, "({ sp_Fiber *_t%d = ", tfb);
      emit_fiber_new(c, id, b, 0, -1);
      buf_printf(b, "; SP_GC_ROOT(_t%d);", tfb);
      /* The block takes the arguments as a first resume hands them over
         (emit_fiber_pass_call): none is nil, one is itself, more are packed
         into a poly array, and pass_argc says how many there were, so that
         |a| takes the first of several and |*r| all of them, and one Array
         spreads over |a, b| (#2976); Thread.new(args, &x) calls x with them.
         A splat is spread at run time, and the count is known only then.
         Keywords are the last value, and pass_kw says so. */
      if (nt_argv_kwh(nt, argv, argc) >= 0) buf_printf(b, " _t%d->pass_kw = 1;", tfb);
      if (nt_argv_has_splat(nt, argv, argc)) {
        int tpa = ++g_tmp;
        buf_printf(b, " sp_RbVal _t%d = ", targ);
        emit_fiber_pass_spread(c, argc, argv, tpa, b);
        buf_printf(b, " _t%d->pass_argc = (int)_n%d;"
                      " _n%d == 0 ? sp_box_nil() : _n%d == 1 ? sp_PolyArray_get(_t%d, 0) : sp_box_poly_array(_t%d); })",
                   tfb, tpa, tpa, tpa, tpa, tpa);
      }
      else {
        buf_printf(b, " _t%d->pass_argc = %d; sp_RbVal _t%d = ", tfb, argc, targ);
        emit_fiber_pass_value(c, argc, argv, b);
      }
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Thread_spawn_fiber_at(_t%d, _t%d", targ, tfb, targ);
      /* the Ruby creation site, straight from the node -- the C __FILE__
         macro would name the generated C under --no-line-map (#3126) */
      {
        const char *bpath = c->nt->source_file;
        int bln = (int)nt_int(nt, id, "node_line", 0);
        buf_puts(b, ", \"");
        emit_c_escaped(b, bpath && *bpath ? bpath : "source.rb");
        buf_printf(b, "\", %d); })", bln);
      }
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Fiber") && nt_ref(nt, id, "block") >= 0) {
      /* the Ruby creation site, which #inspect carries (as Thread's does) */
      const char *fpath = c->nt->source_file;
      /* Fiber.new(blocking: x): evaluated first, as CRuby does, and kept
         rooted while the fiber is allocated */
      int fbl = -1;
      if (nt_argv_kwh(nt, argv, argc) >= 0) {
        int kwn = 0; const int *kwels = nt_arr(nt, argv[argc - 1], "elements", &kwn);
        int e = kwh_elem_named(c, kwn, kwels, "blocking");
        if (e >= 0) fbl = nt_ref(nt, kwels[e], "value");
      }
      int tbl = 0, tfb = 0;
      if (fbl >= 0) {
        tbl = ++g_tmp; tfb = ++g_tmp;
        buf_puts(b, "({ "); tbl = hold_operand(c, fbl, TY_POLY, 1, tbl, 1, " ", b);
        buf_printf(b, "sp_Fiber *_t%d = ", tfb);
      }
      /* Fiber.new(storage: x): the store it starts with */
      int fst = -1;
      if (nt_argv_kwh(nt, argv, argc) >= 0) {
        int kwn = 0; const int *kwels = nt_arr(nt, argv[argc - 1], "elements", &kwn);
        int e = kwh_elem_named(c, kwn, kwels, "storage");
        if (e >= 0) fst = nt_ref(nt, kwels[e], "value");
      }
      /* storage: is evaluated first, as CRuby does, and stays rooted
         while the fiber is allocated */
      int tst = 0;
      if (fst >= 0) {
        tst = ++g_tmp;
        buf_puts(b, "({ "); tst = hold_operand(c, fst, TY_POLY, 1, tst, 1, " ", b);
        buf_puts(b, "sp_Fiber_with_storage(");
      }
      buf_puts(b, "sp_Fiber_at(");
      emit_fiber_new(c, id, b, 0, -1);
      buf_puts(b, ", \"");
      emit_c_escaped(b, fpath && *fpath ? fpath : "source.rb");
      buf_printf(b, "\", %d)", (int)nt_int(nt, id, "node_line", 0));
      if (tst) buf_printf(b, ", _t%d); })", tst);
      if (tfb) buf_printf(b, "; _t%d->blocking = sp_poly_truthy(_t%d); _t%d; })", tfb, tbl, tfb);
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Queue")) { emit_queue_new(c, argc, argv, b); { *out = 1; return 1; } }
    if (cn && sp_streq(cn, "SizedQueue") && argc == 1) {
      buf_puts(b, "sp_SizedQueue_new("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Random")) {
      if (argc >= 1) {
        Repr a0r = repr_of(c, argv[0]);
        TyKind a0t = a0r.as_ty;
        /* A Bignum seed (Random.new(2**70)) folds to its low 64 bits --
           the PRNG state only holds 64 bits of seed anyway. */
        int is_big = a0r.big;
        /* A Float seed truncates to an integer (CRuby's Float#to_i); a plain
           (sp_int) cast is UB when out of range (Random.new(1e300)), giving
           a non-reproducible seed. sp_Random_new_float truncates in range and
           folds the float's bits otherwise -- always deterministic. */
        if (a0t == TY_FLOAT) {
          buf_puts(b, "sp_Random_new_float("); emit_expr(c, argv[0], b); buf_puts(b, ")");
        }
        else {
          buf_puts(b, "sp_Random_new(");
          if (is_big) { buf_puts(b, "sp_bigint_to_int("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
          else emit_seed_expr(c, argv[0], b);
          buf_puts(b, ")");
        }
      }
      else {
        /* no seed: auto-seed uniquely (time alone repeats within a second) */
        buf_puts(b, "sp_Random_new_auto()");
      }
      { *out = 1; return 1; }
    }
    /* Hash.new / Hash.new(default) whose variant was pinned on the node
       (argument position pins PolyPoly): construct that variant directly.
       `Hash.new(0).tap { }` is lowered to a local's write of the receiver,
       which holds the variant: the constructor takes it from there
       (hash_new_local_write_ty). */
    if (cn && sp_streq(cn, "Hash") && nt_ref(nt, id, "block") < 0 &&
        (ty_is_hash(repr_as_ty(c, id)) ||
         ty_is_hash(write_slot_ty(c, id)) || ty_is_hash(hash_new_local_write_ty(c, id)))) {
      TyKind ht = ty_is_hash(repr_as_ty(c, id)) ? repr_as_ty(c, id)
                : ty_is_hash(write_slot_ty(c, id)) ? write_slot_ty(c, id) : hash_new_local_write_ty(c, id);
      const char *hcn = ty_hash_cname(ht);
      if (argc == 0 || nt_kind(nt, argv[0]) == NK_NilNode) buf_printf(b, "sp_%sHash_new()", hcn);
      else emit_hash_new_with_default(c, ht, argv[0], b);
      { *out = 1; return 1; }
    }
    /* Hash.new { |hash, key| default } -> a PolyPolyHash with a default-proc
       function computing the missing-key value. PolyPoly boxes each key by
       value, so a symbol key round-trips as a symbol (inspect renders `a:`),
       a string as a string, etc. -- faithful for the dynamically-keyed hash a
       default block implies. */
    if (cn && sp_streq(cn, "Hash") && nt_ref(nt, id, "block") >= 0) {
      if (emit_hash_new_block_arg(c, id, argc, b)) { *out = 1; return 1; }
      if (hash_new_block_is_proc(c, id)) {
        /* A block that needs a frame of its own is a real proc, as analysis
           decided (hash_new_block_is_proc), with its captures in cells; the
           hash's default calls it through sp_dyn_hash_dproc, the trampoline a
           Hash constructed through a Class value already uses, and marks it
           through dproc_self. */
        int tp = ++g_tmp;
        buf_printf(b, "({ sp_Proc *_t%d = ", tp);
        emit_proc_literal(c, id, b);
        buf_printf(b, "; SP_GC_ROOT(_t%d); sp_PolyPolyHash_new_dproc(sp_dyn_hash_dproc, (void *)_t%d); })", tp, tp);
        { *out = 1; return 1; }
      }
      int hblk = resolve_forwarded_block(c, nt_ref(nt, id, "block"));
      int hbody = nt_ref(nt, hblk, "body");
      const char *hp = block_param_name(c, hblk, 0);
      const char *kp = block_param_name(c, hblk, 1);
      const char *dn = uid_new();
      /* Built into a buffer of its own and appended once complete, as a
         proc literal's function is: a nested default block's function
         written straight into g_procs landed in the middle of this one. */
      Buf dproc_buf; memset(&dproc_buf, 0, sizeof dproc_buf);
      Buf *pb = &dproc_buf;
      /* If the default block runs inside an instance/class method, thread
         that receiver in as `self` so the block can call instance methods
         or read ivars (the enclosing self is named `self` with `->`
         deref). Value-typed / top-level enclosers carry no usable pointer
         self, so pass NULL there. (#1379) */
      /* An initialize inlined at its `new` (a `super() { |h, k| @x[k] }`
         in a Hash subclass's) has its self in a temporary of the caller's
         function (`_t3`): the call passes that pointer, and the body reads
         it as `self`, as for a method's own. */
      /* (the method's own self, or the temporary of an inlined initialize
         for a block that initialize, or one above it, writes: a caller's
         block that the initialize forwards (`super(&b)`) reads the self of
         the code that wrote it, even a method of the same class, not the
         temporary) */
      Scope *dps = comp_scope_of(c, hblk);
      int dp_reopen_ok = g_emitting_class_id >= 0 &&
                         (!class_is_builtin_reopen(c, g_emitting_class_id) ||
                          (c->classes[g_emitting_class_id].name &&
                           (sp_streq(c->classes[g_emitting_class_id].name, "Time") ||
                            sp_streq(c->classes[g_emitting_class_id].name, "Fiber"))));
      int dp_self = (dp_reopen_ok && g_self && g_self_deref && sp_streq(g_self_deref, "->") &&
                     dproc_self_is_ident(g_self) && dps && !dps->is_cmethod &&
                     (dps->class_id == g_emitting_class_id || is_descendant(c, g_emitting_class_id, dps->class_id)) &&
                     (sp_streq(g_self, "self") || (dps->name && is_initialize_name(dps->name))));
      char *dp_self_at = dp_self ? sp_xstrdup(g_self) : NULL;
      /* (the struct is named by the class's C name: a long name is hashed) */
      const char *dp_cls = dp_self ? c->classes[g_emitting_class_id].c_name : NULL;
      /* A value-typed class's method holds self by value: the hash takes a
         heap copy (its box's), which the function reads back by value, as
         the method's own `self` */
      const char *dp_val = !dp_self && g_emitting_class_id >= 0 && g_self && sp_streq(g_self, "self") &&
                           comp_ty_value_obj(c, ty_object(g_emitting_class_id)) ? c->classes[g_emitting_class_id].c_name : NULL;
      buf_printf(pb, "static sp_RbVal _sp_hash_dproc_%s(sp_PolyPolyHash *_self_h, sp_RbVal _key, void *_dproc_self) {\n", dn);
      if (dp_self) buf_printf(pb, "  sp_%s *self = (sp_%s *)_dproc_self; (void)self;\n", dp_cls, dp_cls);
      else if (dp_val) buf_printf(pb, "  sp_%s self = *(sp_%s *)_dproc_self; (void)self;\n", dp_val, dp_val);
      else buf_puts(pb, "  (void)_dproc_self;\n");
      if (hp) {
        /* a caller's block an inlined method forwards (`Hash.new(&b)`) had
           its parameters typed as that method's yield binds them: boxed */
        Scope *hs = comp_scope_of(c, hblk);
        LocalVar *hlv = hs ? scope_local(hs, hp) : NULL;
        if (hlv && hlv->type == TY_POLY)
          buf_printf(pb, "  sp_RbVal lv_%s = sp_box_obj(_self_h, SP_BUILTIN_POLY_POLY_HASH); (void)lv_%s;\n", rename_local(hp), rename_local(hp));
        else buf_printf(pb, "  sp_PolyPolyHash *lv_%s = _self_h; (void)lv_%s;\n", rename_local(hp), rename_local(hp));
      }
      if (kp) buf_printf(pb, "  sp_RbVal lv_%s = _key; (void)lv_%s;\n", rename_local(kp), rename_local(kp));
      if (hblk != nt_ref(nt, id, "block")) emit_dproc_block_locals(c, hblk, hp, kp, pb);
      const char *sv_self = g_self;
      if (dp_self) g_self = "self";
      CgPre sv_pre = cg_pre_enter(pb, 1);
      ahead_body_enter(c);
      int bn = 0; const int *bb = hbody >= 0 ? nt_arr(nt, hbody, "body", &bn) : NULL;
      /* a `next <v>` answers the missing key: the body writes a slot the
         function returns, where a bare `continue` had no loop to leave */
      if (bn > 0 && vp_first_jump(c->nt, hbody, VJ_NEXT) >= 0) {
        int vtmp = ++g_tmp;
        char dst[32]; snprintf(dst, sizeof dst, "_t%d", vtmp);
        emit_indent(pb, 1); buf_printf(pb, "sp_RbVal %s = sp_box_nil();\n", dst);
        emit_block_value_into(c, hblk, dst, 1, 1);
        emit_indent(pb, 1); buf_printf(pb, "return %s;\n", dst);
        bn = 0;
      }
      else if (bn == 0) { emit_indent(pb, 1); buf_puts(pb, "return sp_box_nil();\n"); }
      for (int k = 0; k < bn - 1; k++) emit_stmt(c, bb[k], pb, 1);
      if (bn > 0) {
        int last = bb[bn - 1];
        Buf vexpr = {0}, vpre = {0};
        Buf *svp = g_pre; g_pre = &vpre;
        if (repr_of(c, last).kind == RK_BOXED) emit_expr(c, last, &vexpr);
        else emit_boxed(c, last, &vexpr);
        g_pre = svp;
        buf_drain_to(&vpre, pb);
        emit_indent(pb, 1);
        buf_printf(pb, "return %s;\n", vexpr.p ? vexpr.p : "sp_box_nil()");
        free(vexpr.p);
      }
      ahead_body_leave(c);
      cg_pre_leave(sv_pre); g_self = sv_self;
      buf_puts(pb, "}\n");
      if (dp_val) {
        buf_drain_to(&dproc_buf, &g_procs);
        /* (the copy is rooted across the hash's own allocation, which runs
           before the constructor stores it) */
        int tv = ++g_tmp;
        buf_printf(b, "({ void *_t%d = sp_box_vobj_%s(self).v.p; SP_GC_ROOT(_t%d); "
                      "sp_PolyPolyHash_new_dproc(_sp_hash_dproc_%s, _t%d); })", tv, dp_val, tv, dn, tv);
        *out = 1; return 1;
      }
      buf_drain_to(&dproc_buf, &g_procs);
      if (dp_self && sp_streq(dp_self_at, "self")) buf_printf(b, "sp_PolyPolyHash_new_dproc(_sp_hash_dproc_%s, (void *)self)", dn);
      else if (dp_self) buf_printf(b, "sp_PolyPolyHash_new_dproc(_sp_hash_dproc_%s, (void *)(%s))", dn, dp_self_at);
      else buf_printf(b, "sp_PolyPolyHash_new_dproc(_sp_hash_dproc_%s, NULL)", dn);
      free(dp_self_at);
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Regexp") && argc >= 1) { emit_regexp_new(c, argc, argv, b); *out = 1; return 1; }
    /* A `&` value typed nil passes no block: Array.new(2, &(log; nil)) is
       Array.new(2), where the block's arm below, with no body to run,
       filled nothing and the operand never ran. The blockless arms run it
       after the arguments, as CRuby evaluates it ahead of the call. */
    int an_nilblk = cn && sp_streq(cn, "Array") && block_arg_typed_nil(c, id);
    int an_eff = an_nilblk && array_new_blk_effect_runs(c, id);
    int anblk = an_nilblk ? -1 : nt_ref(nt, id, "block");
    /* Array.new's `&b` checked where the call runs (emit_call_non_proc_block)
       is nil when it gets here: a Proc or a Method value became a block of
       its own (desugar_value_callable_forwards), and the check raised
       TypeError for a value with no to_proc. Nil passes no block, so
       Array.new(2, &b) is Array.new(2), where the block's arm below, with
       no body to run, filled nothing. */
    const char *ancn;
    if (cn && sp_streq(cn, "Array") && anblk >= 0 && nt_kind(nt, anblk) == NK_BlockArgumentNode &&
        nt_ref(nt, anblk, "expression") >= 0 && cplan_block_arg(c, id, &ancn) == CB_CHECK)
      anblk = -1;
    if (cn && sp_streq(cn, "Array") && argc == 0 && anblk < 0) {
      if (an_eff) emit_array_new_blk_effect(c, id);
      buf_puts(b, "sp_PolyArray_new()"); { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Array") && argc == 1 && anblk < 0 &&
        emit_array_new_from_value(c, argv[0], an_eff ? id : -1, b)) { *out = 1; return 1; }
    if (cn && sp_streq(cn, "Array") && argc == 1 && anblk < 0) {
      /* Array.new(n) -> PolyArray of n nils */
      int tn = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
      if (an_eff) {
        /* the size held, the `&` operand run, then the size converted */
        int ts = -1, size_form = array_new_size_hold(c, argv[0], -1, 1, tn, &ts);
        emit_array_new_blk_effect(c, id);
        if (size_form) array_new_size_convert(c, argv[0], size_form, ts, tn);
        else emit_indent(g_pre, g_indent);
      }
      else {
        Buf nb; memset(&nb, 0, sizeof nb); emit_int_expr(c, argv[0], &nb);  /* poly size -> int (spinel-dev#24) */
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_int _t%d = ", tn); buf_puts(g_pre, nb.p ? nb.p : "0"); buf_puts(g_pre, ";\n");
        free(nb.p);
        emit_indent(g_pre, g_indent);
      }
      buf_printf(g_pre, "sp_ary_new_size_chk(_t%d);\n", tn);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_PolyArray *_t%d = sp_PolyArray_new();\n", tr);
      emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_PolyArray_push(_t%d, sp_box_nil());\n",
                 ti, ti, tn, ti, tr);
      buf_printf(b, "_t%d", tr); { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Array") && anblk >= 0) {
      /* Array.new(n) { |i| body } / Array.new(0) { body } */
      int blk = nt_ref(nt, id, "block");
      Repr ar = repr_of(c, id);
      TyKind at = ar.as_ty;
      /* A narrowed pointer array (an int-array table, an object array) is an
         sp_PtrArray of unboxed element pointers. Without this arm the slot
         was declared sp_PtrArray * and handed an sp_PolyArray * -- so the
         narrowing that makes the nested int table cheap could not be used at
         all, and every read of it stayed boxed. */
      const char *k = (ar.elem == TY_POLY) ? "Poly"
                    : ty_is_ptr_array(at)   ? "Ptr" : array_kind(at);
      if (!k) k = "Poly";
      int tn = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
      int bbody = nt_ref(nt, blk, "body");
      int bn = 0; const int *bb = bbody >= 0 ? nt_arr(nt, bbody, "body", &bn) : NULL;
      const char *ip = block_param_name(c, blk, 0);
      const char *irn = ip ? rename_local(ip) : NULL;
      Buf nb; memset(&nb, 0, sizeof nb);
      if (argc >= 1) emit_int_expr(c, argv[0], &nb);  /* poly size -> int (spinel-dev#24) */
      emit_indent(g_pre, g_indent);
      if (argc >= 1) { buf_printf(g_pre, "sp_int _t%d = ", tn); buf_puts(g_pre, nb.p ? nb.p : "0"); buf_puts(g_pre, ";\n"); }
      else { buf_printf(g_pre, "sp_int _t%d = 0;\n", tn); }
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_ary_new_size_chk(_t%d);\n", tn);
      free(nb.p);
      /* an Integer or Float result whose values each go in through the
         plain store of its kind (not one that can be nil) is made at its
         full length and each value stored into its slot, as a while loop's
         `r[i] = v` stores, where a push wrote the length per element and
         grew the buffer from 16 (sp_<k>Array_new_fresh, _store_fresh); an
         object or boxed result, whose store keeps the write barrier, gains
         nothing by it and appends as before.
         The slots are made a run of up to SP_FRESH_CAP at a time
         (_fresh_to), an outer loop around the walk: a block that throws or
         raises early pays for one run, not for n slots it never fills. A
         `break` of the block is no C break (it would leave the inner loop
         only), so a block with one appends as before */
      int fresh = bn > 0 && bb && is_numeric_literal_tag(k) && !*nil_store_sfx(c, k, bb[bn - 1]) &&
                  !(vp_first_jump(nt, bbody, VJ_NEXT) >= 0 && block_jump_may_be_nil(c, bbody, VJ_NEXT)) &&
                  vp_first_jump(c->nt, bbody, VJ_BREAK) < 0;
      emit_indent(g_pre, g_indent);
      int trun = fresh ? ++g_tmp : -1, tend = fresh ? ++g_tmp : -1;
      if (fresh) buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_fresh(_t%d < SP_FRESH_CAP ? _t%d : SP_FRESH_CAP);\n", k, tr, k, tn, tn);
      else buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", k, tr, k);
      emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
      emit_indent(g_pre, g_indent);
      if (fresh) array_new_fresh_runs(k, tr, tn, ti, trun, tend);
      else buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) {\n", ti, ti, tn, ti);
      g_indent++;
      if (irn) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_int lv_%s = _t%d;\n", irn, ti); }
      /* a `next v` in the block is that element's value: the body runs in
         a do/while(0) that `next` leaves after storing v in the slot the
         push reads, as the yielding iterators route it */
      /* (a narrowed pointer array holds unboxed element pointers: its slot
         is a `void *`, which every element pointer and a nil converts to) */
      int an_next = bn > 0 && bb && vp_first_jump(nt, bbody, VJ_NEXT) >= 0;
      CgLoopState sv_loop = g_cg.loop;
      char anbuf[32]; int anv = 0;
      /* an Integer or Float tail that can be nil is pushed with its nil: the
         slot (and the `next` slot) is its oint */
      int tail_o = bn > 0 && bb && (sp_streq(k, "Int") || sp_streq(k, "Float")) &&
                   (nil_store_sfx(c, k, bb[bn - 1])[0] || (an_next && block_jump_may_be_nil(c, bbody, VJ_NEXT)));
      if (an_next) {
        anv = ++g_tmp;
        snprintf(anbuf, sizeof anbuf, "_t%d", anv);
        int eth = 0;
        TyKind et = array_new_next_slot(c, k, at, ar.elem, tail_o, anv, &eth);
        emit_indent(g_pre, g_indent); buf_puts(g_pre, "do {\n");
        g_indent++;
        sv_loop = cg_loop_enter();
        g_ie_next_var = anbuf; g_ie_res_poly = et == TY_POLY;
        g_ie_next_ty = et;
        g_ie_next_handle = eth;
        g_ie_next_oint = tail_o && oint_kind(et);   /* the slot is the oint: `next` stores that form */
      }
      if (bn > 0 && bb) {
        TyKind elem_t = ty_array_elem(at);
        Buf vb; memset(&vb, 0, sizeof vb);
        /* the statements before the tail run for their effect alone */
        emit_iter_step_lead(c, bbody, bn - 1, g_pre, g_indent);
        /* (one representation: a String Array holds the String the tail
           answers, its handle, where its bytes became a new one) */
        int tail_hdl = typed_elem_is_handle(at) && !tail_o && !nil_store_sfx(c, k, bb[bn - 1])[0];
        if (tail_o) emit_oint_expr(c, bb[bn - 1], elem_t, &vb);
        else if (tail_hdl) emit_strbuf_handle_of(c, bb[bn - 1], &vb);
        else emit_expr(c, bb[bn - 1], &vb);
        if (an_next) {
          /* the tail lands in the slot too; the push below reads the slot */
          Buf tb; memset(&tb, 0, sizeof tb);
          Repr vt0r = repr_of(c, bb[bn - 1]);
          TyKind vt0 = vt0r.as_ty;
          if (g_ie_res_poly && vt0r.kind != RK_BOXED) emit_boxed_text(c, vt0 == TY_UNKNOWN ? TY_NIL : vt0, vb.p ? vb.p : "sp_box_nil()", &tb);
          else buf_puts(&tb, vb.p ? vb.p : "0");
          emit_indent(g_pre, g_indent); buf_printf(g_pre, "_t%d = %s;\n", anv, tb.p ? tb.p : "0");
          free(tb.p); free(vb.p);
          memset(&vb, 0, sizeof vb);
          buf_printf(&vb, "_t%d", anv);
          g_indent--;
          emit_indent(g_pre, g_indent); buf_puts(g_pre, "} while (0);\n");
          cg_loop_leave(sv_loop);
        }
        emit_indent(g_pre, g_indent);
        if (sp_streq(k, "Poly")) {
          buf_printf(g_pre, "sp_PolyArray_push(_t%d, ", tr);
          Repr vr = repr_of(c, bb[bn - 1]);
          TyKind vt = vr.as_ty;
          if (an_next) buf_puts(g_pre, vb.p ? vb.p : "sp_box_nil()");   /* the next slot is boxed already */
          else if (vt == TY_UNKNOWN) {
            /* comp_ntype may return UNKNOWN for e.g. empty [] literals.
               emit_boxed handles those correctly (no extra g_pre side effects
               for side-effect-free expressions like empty array literals). */
            Buf bx; memset(&bx, 0, sizeof bx);
            emit_boxed(c, bb[bn - 1], &bx);
            buf_puts(g_pre, bx.p ? bx.p : "sp_box_nil()");
            free(bx.p);
          }
          else if (vr.kind != RK_BOXED) emit_boxed_text(c, vt, vb.p ? vb.p : "sp_box_nil()", g_pre);
          else buf_puts(g_pre, vb.p ? vb.p : "sp_box_nil()");
          buf_puts(g_pre, ");\n");
        }
        else if (sp_streq(k, "Ptr"))
          buf_printf(g_pre, "sp_PtrArray_push(_t%d, (void *)(%s));\n", tr, vb.p ? vb.p : "0");
        /* (one representation: the tail may be the handle or its bytes; a String Array holds the handle) */
        else if (tail_hdl) {
          buf_printf(g_pre, "sp_StrArray_push_e(_t%d, %s);\n", tr, vb.p ? vb.p : "(sp_String *)NULL");
        }
        else if (fresh) buf_printf(g_pre, "sp_%sArray_store_fresh(_t%d, _t%d, %s);\n", k, tr, ti, vb.p ? vb.p : "");
        else { buf_printf(g_pre, "sp_%sArray_push%s(_t%d, %s);\n", k, tail_o ? "_nilable" : nil_store_sfx(c, k, bb[bn - 1]), tr, vb.p ? vb.p : ""); }
        free(vb.p);
      }
      g_indent--;
      emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
      if (fresh) { g_indent--; emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n"); }
      buf_printf(b, "_t%d", tr);
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "Array") && argc == 2) {
      /* Array.new(n, v) -> n copies of v; a narrowed pointer array (an
         object array, a table of rows) holds v's unboxed pointer n times */
      Repr ar = repr_of(c, id);
      TyKind at = ar.as_ty;
      const char *k = (ar.elem == TY_POLY) ? "Poly"
                    : ty_is_ptr_array(at) ? "Ptr" : array_kind(at);
      if (k) {
        int tn = ++g_tmp, tv = ++g_tmp, tr = ++g_tmp, ti = ++g_tmp;
        /* The size goes into an `sp_int` temp; coerce a poly size expression
           (e.g. `nrows * ncols` where a factor widened to poly -> sp_poly_mul,
           which returns sp_RbVal) through sp_poly_to_i. spinel-dev#24. */
        /* (the size is held before the fill emits what it puts ahead of
           itself, an Array or Hash literal's elements: CRuby evaluates the
           size first; array_new_size_hold) */
        int ts = -1, size_form = array_new_size_hold(c, argv[0], argv[1], an_eff, tn, &ts);
        /* a fill stored as the shared handle is boxed as
           its handle, one object in every slot, as a literal's element is */
        int fh = array_fill_boxes_handle(c, id, argv[1]);
        /* an Integer or Float fill value that can be nil is held as its oint */
        int fo = is_numeric_literal_tag(k) && *nil_store_sfx(c, k, argv[1]);
        int fill_str_h = !fh && !fo && ar.elem == TY_STRING && sp_streq(k, "Str");
        Buf vb; memset(&vb, 0, sizeof vb);
        if (fh) emit_boxed(c, argv[1], &vb);
        else if (fo) emit_oint_expr(c, argv[1], ty_array_elem(at), &vb);
        else if (fill_str_h) emit_strbuf_handle_of(c, argv[1], &vb);
        else vb = expr_buf(c, argv[1]);
        emit_indent(g_pre, g_indent);
        if (ar.elem == TY_POLY) {
          buf_printf(g_pre, "sp_RbVal _t%d = ", tv);
          Repr fvtr = repr_of(c, argv[1]);
          TyKind fvt = fvtr.as_ty;
          NodeKind fvk = nt_kind(nt, argv[1]);
          int fv_en = 0;
          if (fvk == NK_ArrayNode || fvk == NK_HashNode)
            nt_arr(nt, argv[1], "elements", &fv_en);
          /* an empty container literal types UNKNOWN: box the container
             itself (ONE object, aliased into every slot like CRuby) */
          if (fvt == TY_UNKNOWN && fvk == NK_ArrayNode && fv_en == 0)
            buf_puts(g_pre, "sp_box_poly_array(sp_PolyArray_new())");
          else if (fvt == TY_UNKNOWN && fvk == NK_HashNode && fv_en == 0)
            buf_puts(g_pre, "sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH)");
          else if (fvtr.kind != RK_BOXED && !fh) emit_boxed_text(c, fvt, vb.p ? vb.p : "sp_box_nil()", g_pre);
          else buf_puts(g_pre, vb.p ? vb.p : "sp_box_nil()");
        }
        /* a nil fills the new array with nils (sp_IntArray_new_nil) */
        else if (fo) {
          buf_printf(g_pre, "%s _t%d = ", oint_ctype(ty_array_elem(at)), tv);
          buf_puts(g_pre, vb.p ? vb.p : oint_nil(ty_array_elem(at)));
        }
        /* (one representation: a String Array is filled with the one
           String's handle, the same object in every slot, as CRuby's is) */
        else if (fill_str_h) {
          buf_printf(g_pre, "sp_String *_t%d = %s", tv, vb.p ? vb.p : "NULL");
        }
        else {
          emit_ctype(c, ar.elem, g_pre);
          buf_printf(g_pre, " _t%d = ", tv); buf_puts(g_pre, vb.p ? vb.p : "");
        }
        int str_fill_h = ar.elem == TY_STRING && typed_elem_is_handle(at);
        buf_puts(g_pre, ";\n");
        emit_indent(g_pre, g_indent);
        /* (a size converted after the fill runs #to_int, which can drop the
           fill's other holder and collect: the fill is rooted across it) */
        int fill_ref = !fo && !is_numeric_literal_tag(k) &&
                       (fh || ar.elem == TY_POLY || str_fill_h || ty_gc_rootable(c, ar.elem));
        /* (and across a `&` operand typed nil, which runs after it) */
        if (array_fill_held_only_here(c, argv[1], fh, k) || ((size_form || an_eff) && fill_ref)) { emit_gc_root_tmp_h(c, fh || ar.elem == TY_POLY ? TY_POLY : ar.elem, !(fh || ar.elem == TY_POLY) && str_fill_h, tv, g_pre); buf_puts(g_pre, "\n"); emit_indent(g_pre, g_indent); }
        if (an_eff) { emit_array_new_blk_effect(c, id); emit_indent(g_pre, g_indent); }
        /* the size is checked after the fill ran, as CRuby evaluates both
           arguments before Array.new looks at them (CodeRabbit on #10019) */
        if (size_form) array_new_size_convert(c, argv[0], size_form, ts, tn);
        buf_printf(g_pre, "if (_t%d < 0) sp_raise_cls(\"ArgumentError\", \"negative array size\");\n", tn);
        emit_indent(g_pre, g_indent);
        if (fo) {
          buf_printf(g_pre, "sp_%sArray *_t%d = _t%d.nil ? sp_%sArray_new_nil(_t%d) : sp_%sArray_new_fill(_t%d, _t%d.v);\n",
                     k, tr, tv, k, tn, k, tn, tv);
          emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
        }
        else if (is_numeric_literal_tag(k)) {
          buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new_fill(_t%d, _t%d);\n", k, tr, k, tn, tv);
          emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
        }
        else {
          buf_printf(g_pre, "sp_%sArray *_t%d = sp_%sArray_new();\n", k, tr, k);
          emit_indent(g_pre, g_indent); buf_printf(g_pre, "SP_GC_ROOT(_t%d);\n", tr);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "for (sp_int _t%d = 0; _t%d < _t%d; _t%d++) sp_%sArray_push%s(_t%d, _t%d);\n",
                     ti, ti, tn, ti, k, str_fill_h ? typed_elem_store_sfx(at) : "", tr, tv);
        }
        free(vb.p);
        buf_printf(b, "_t%d", tr);
        { *out = 1; return 1; }
      }
    }
    if (cn && sp_streq(cn, "Time")) {
      if (argc == 0) { buf_puts(b, "sp_time_now()"); { *out = 1; return 1; } }
      if (emit_time_civil_ctor(c, id, 0, 1, b)) { *out = 1; return 1; }
      unsupported(c, id, "Time.new argument form");
      { *out = 1; return 1; }
    }
    /* File.new is File.open: handled by the File class-method block in the
       later dispatch (#2779). Dir.new likewise (#2821). */
    if (cn && (sp_streq(cn, "File") || sp_streq(cn, "Dir"))) { *out = 0; return 1; }
    /* TCPServer.new(host, port) / (port), with NULL for a nil host;
       TCPSocket.new(host, port), which connect_timeout: bounds. The handle
       IS an sp_File with a socket-kind mode label (#2922). */
    if (cn && sp_streq(cn, "TCPServer") && sp_feature_required("socket") && argc >= 1) {
      buf_puts(b, "sp_sock_tcp_server(");
      if (argc >= 2) { emit_native_value_arg(c, "string?", argv[0], b); buf_puts(b, ", "); emit_int_expr(c, argv[1], b); }
      else { buf_puts(b, "NULL, "); emit_int_expr(c, argv[0], b); }
      buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "TCPSocket") && sp_feature_required("socket") && argc >= 2) {
      if (emit_tcp_connect_timeout(c, argc, argv, b)) { *out = 1; return 1; }
      buf_puts(b, "sp_sock_tcp_client(");
      emit_str_expr(c, argv[0], b); buf_puts(b, ", ");
      emit_int_expr(c, argv[1], b);
      buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    /* UDPSocket.new / UDPSocket.new(Socket::AF_INET6) */
    if (cn && sp_streq(cn, "UDPSocket") && sp_feature_required("socket") && argc <= 1) {
      buf_puts(b, "sp_sock_udp_new(");
      if (argc == 1) emit_sock_family_arg(c, argv[0], 1, b); else buf_puts(b, "0");
      buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    /* Socket.new(domain, type, protocol) */
    if (cn && sp_streq(cn, "Socket") && sp_feature_required("socket") && argc >= 2) {
      buf_puts(b, "sp_sock_new(");
      emit_sock_family_arg(c, argv[0], 1, b); buf_puts(b, ", ");
      emit_sock_family_arg(c, argv[1], 0, b); buf_puts(b, ", ");
      if (argc >= 3) emit_int_expr(c, argv[2], b); else buf_puts(b, "0");
      buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "UNIXServer") && sp_feature_required("socket") && argc == 1) {
      buf_puts(b, "sp_sock_unix_server("); emit_str_expr(c, argv[0], b); buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    if (cn && sp_streq(cn, "UNIXSocket") && sp_feature_required("socket") && argc == 1) {
      buf_puts(b, "sp_sock_unix_connect("); emit_str_expr(c, argv[0], b); buf_puts(b, ")");
      { *out = 1; return 1; }
    }
    /* OpenStruct.new(k: v, ..) / OpenStruct.new({k => v}) -- a dynamic
       member bag backed by a symbol->value hash (#3135). Members are set
       later via `o.k=`/`o[:k]=`; the ctor seeds from a literal keyword hash
       or hash literal with symbol keys. */
    if (cn && sp_streq(cn, "OpenStruct") && sp_feature_required("ostruct")) {
      int seed = -1;
      if (argc == 1 && nt_is_hash_kind(nt_kind(nt, argv[0]))) seed = argv[0];
      if (argc == 0 || (argc == 1 && seed >= 0)) {
        int th = ++g_tmp;
        buf_printf(b, "({ sp_SymPolyHash *_h%d = sp_SymPolyHash_new(); SP_GC_ROOT(_h%d);", th, th);
        if (seed >= 0) {
          int en = 0;
          const int *els = nt_arr(nt, seed, "elements", &en);
          for (int e = 0; e < en; e++) {
            int key = nt_ref(nt, els[e], "key");
            int val = nt_ref(nt, els[e], "value");
            if (key < 0 || val < 0) continue;
            NodeKind kk = nt_kind(nt, key);
            buf_printf(b, " sp_SymPolyHash_set(_h%d, ", th);
            if (kk == NK_SymbolNode) {
              const char *kn = nt_str(nt, key, "value");
              buf_printf(b, "sp_sym_intern(\"%s\")", kn ? kn : "");
            }
            else {
              buf_puts(b, "sp_sym_intern(sp_poly_to_s("); emit_boxed(c, key, b); buf_puts(b, "))");
            }
            buf_puts(b, ", "); emit_boxed(c, val, b); buf_puts(b, ");");
          }
        }
        buf_printf(b, " sp_OpenStruct_new_from(_h%d); })", th);
        { *out = 1; return 1; }
      }
      /* a runtime hash argument (a variable / expression): seed the member
         table from its entries at runtime (#3194). */
      if (argc == 1 && (ty_is_hash(repr_as_ty(c, argv[0])) ||
                        repr_of(c, argv[0]).kind == RK_BOXED)) {
        buf_puts(b, "sp_openstruct_from_poly("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
        { *out = 1; return 1; }
      }
      unsupported(c, id, "OpenStruct.new argument form");
      { *out = 1; return 1; }
    }
    /* `.new` on a constant Spinel could not resolve -- not a user class, not a
       builtin/stdlib class handled above (Mutex, Thread, etc. return earlier).
       It is either a genuine undefined constant or a real stdlib class Spinel
       doesn't implement (Pathname, OpenStruct, IPAddr, ...). Either way the
       object can't work, so raise NameError rather than silently degrade to an
       inert 0 whose methods then return nil (a program that used it would
       diverge from CRuby with no signal). Mirrors the value-position read of an
       unresolved constant. The raise expression is int-typed, so an ivar slot
       assigned from it still compiles. */
    if (cn) {
      TyKind nret = repr_as_ty(c, id);
      const char *ndflt = (is_scalar_ret(nret) && nret != TY_UNKNOWN)
                          ? default_value_from_compiler(c, nret) : "sp_box_nil()";
      /* the placeholder of a pointer object is typed: a bare NULL is void *,
         and a field read on it (`Holder::Pt.new(1).x`) names no member of it */
      char ndptr[160];
      if (ty_is_object(nret) && !comp_ty_value_obj(c, nret) && ty_object_class(nret) < c->nclasses) {
        snprintf(ndptr, sizeof ndptr, "((%s *)NULL)", class_ctype(c, ty_object_class(nret)));
        ndflt = ndptr;
      }
      /* A constant that IS a known builtin class (a socket class Spinel
         recognizes but whose constructor it has not implemented) exists --
         the METHOD is what is missing, so say so. Only a genuinely undefined
         constant keeps the NameError. */
      if (builtin_class_id(cn) != 0 || is_builtin_module_name(cn))
        buf_printf(b, "(sp_raise_cls(\"NoMethodError\", \"undefined method 'new' for %s %s\"), %s)",
                   is_builtin_module_name(cn) ? "module" : "class", cn, ndflt);
      else {
        /* a path whose parent holds no such member is named as written
           (Holder::Target, though a top-level Target exists, #10577; and
           Other::Top2, though M holds a Top2) */
        char wn[512] = "";
        if ((comp_class_c_name_exists(c, cn) || comp_const(c, cn)) && const_node_class_index(c, recv) < 0)
          const_path_written(nt, recv, wn, sizeof wn);
        /* a scoped path is read first: the read raises with the parent's
           name (AS::Missing, and AS::Nope for AS::Nope::Deep), as the path
           does outside a `new` */
        int par = nt_kind(nt, recv) == NK_ConstantPathNode ? nt_ref(nt, recv, "parent") : -1;
        if (!wn[0] && par >= 0) {
          buf_puts(b, "((void)(");
          emit_expr_for_effect(c, recv, b);
          buf_puts(b, "), ");
        }
        else buf_puts(b, "(");
        buf_printf(b, "sp_raise_cls(\"NameError\", \"uninitialized constant %s\"), %s)",
                   wn[0] ? wn : cn, ndflt);
      }
      { *out = 1; return 1; }
    }
  }
  return 0;
}

int emit_class_new_call(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  const char *name = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver");
  int argc;
  const int *argv = call_args(nt, id, &argc);
  /* Symbol receiver: the case conversions and succ/next stay SYMBOLS
     (round-trip through the name text and re-intern); to_s and friends
     keep their existing string paths. */
  if (recv >= 0 && repr_as_ty(c, recv) == TY_SYMBOL && argc == 0 &&
      nt_ref(nt, id, "block") < 0) {
    const char *symfn = NULL;
    if (sp_streq(name, "upcase")) symfn = "sp_str_upcase";
    else if (sp_streq(name, "downcase")) symfn = "sp_str_downcase";
    else if (sp_streq(name, "capitalize")) symfn = "sp_str_capitalize";
    else if (sp_streq(name, "swapcase")) symfn = "sp_str_swapcase";
    else if (is_succ_alias(name)) symfn = "sp_str_succ";
    if (symfn) {
      buf_printf(b, "sp_sym_intern(%s(sp_sym_to_s(", symfn);
      emit_expr(c, recv, b);
      buf_puts(b, ")))");
      return 1;
    }
  }
  /* Hash[k: v] desugared to a bare hash literal: emit the receiver */
  if (recv >= 0 && sp_streq(name, "__hash_brackets_kw")) {
    emit_expr(c, recv, b);
    return 1;
  }
  /* Hash[*args]: the runtime reads the list as Hash[]'s arguments */
  if (recv >= 0 && sp_streq(name, "__hash_brackets_splat")) {
    buf_puts(b, "sp_hash_brackets_splat(");
    emit_boxed(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  /* Hash[] with no arguments constructs an empty hash. */
  if (recv >= 0 && sp_streq(name, "[]") && argc == 0 &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Hash")) {
    buf_puts(b, "sp_StrPolyHash_new()");
    return 1;
  }
  /* <StructClass>.members at the class level: the member symbol list,
     where the call reaches no program `members` (call_target: none, or
     one defined only after the call) */
  if (recv >= 0 && sp_streq(name, "members") && argc == 0) {
    int mci = record_recv_class(c, recv);
    if (mci >= 0 && call_target(c, id, mci, name, CT_CMETHOD, NULL) < 0) {
      ClassInfo *mcl = &c->classes[mci];
      int rm = ++g_tmp;
      buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d);", rm, rm);
      for (int i = 0; i < mcl->nmembers; i++)
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym((sp_sym)%d));", rm, comp_sym_intern(c, mcl->ivars[i] + 1));
      buf_printf(b, " _t%d; })", rm);
      return 1;
    }
  }
  /* StructClass.keyword_init?, where the call reaches no program one
     (call_target) -> whether the struct was defined keyword_init: true
     (a Data class is not keyword-init in CRuby's sense: keyword_init? is nil, but
     spinel has no separate nil-class answer here, so report false). */
  if (recv >= 0 && sp_streq(name, "keyword_init?") && argc == 0) {
    int kci = record_recv_class(c, recv);
    if (kci >= 0 && call_target(c, id, kci, name, CT_CMETHOD, NULL) < 0) {
      int kw = c->classes[kci].kw_init;
      buf_puts(b, kw == 1 ? "sp_box_bool(TRUE)" : kw == -1 ? "sp_box_bool(FALSE)" : "sp_box_nil()");
      return 1;
    }
  }
  /* Class.new(args) -> sp_<Class>_new(args) */
  /* Array.try_convert(x): x if it is array-like (statically an array type),
     else nil. Result is array-or-nil -> poly (#2325). */
  if (recv >= 0 && sp_streq(name, "try_convert") && argc == 1 &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Array")) {
    TyKind at = repr_as_ty(c, argv[0]);
    if (ty_is_array(at)) { emit_boxed(c, argv[0], b); return 1; }
    if (try_convert_arysub(c, argv[0], 0, b)) return 1;
    if (emit_try_convert_boxed(c, "Array", argv[0], b)) return 1;
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
    return 1;
  }
  /* Integer.try_convert(x): x if it is an Integer, else nil (#2585). */
  if (recv >= 0 && sp_streq(name, "try_convert") && argc == 1 &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") && sp_streq(nt_str(nt, recv, "name"), "Integer")) {
    TyKind at = repr_as_ty(c, argv[0]);
    if (at == TY_INT || at == TY_BIGINT) { emit_boxed(c, argv[0], b); return 1; }
    if (emit_try_convert_boxed(c, "Integer", argv[0], b)) return 1;
    /* a Float converts via to_int (truncates; Inf/NaN raises FloatDomainError) */
    if (at == TY_FLOAT) {
      buf_puts(b, g_promote_mode ? "sp_box_f_to_int(" : "sp_box_int(sp_float_to_i_checked(");
      emit_expr(c, argv[0], b);
      buf_puts(b, g_promote_mode ? ")" : "))");
      return 1;
    }
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
    return 1;
  }
  /* Hash.try_convert(x): the hash itself, nil for a non-hash. (The
     ruby2_keywords_hash pair is a documented compile-time reject, #2846.) */
  if (recv >= 0 && argc == 1 &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      key_name(c, recv) && sp_streq(key_name(c, recv), "Hash") &&
      sp_streq(name, "try_convert")) {
    TyKind at = repr_as_ty(c, argv[0]);
    if (ty_is_hash(at)) { emit_boxed(c, argv[0], b); return 1; }
    if (try_convert_arysub(c, argv[0], 1, b)) return 1;
    if (emit_try_convert_boxed(c, "Hash", argv[0], b)) return 1;
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
    return 1;
  }
  /* String.try_convert(x) / IO.try_convert(x): the value when it already is
     one, else nil. String's calls a user object's #to_str (private or not), as
     CRuby's rb_check_string_type does, through the conversion bridge
     (sp_poly_check_str): its String answer, or nil. IO's calls no #to_io. */
  if (recv >= 0 && argc == 1 && sp_streq(name, "try_convert") &&
      nt_kind(nt, recv) == NK_ConstantReadNode &&
      nt_str(nt, recv, "name") &&
      (sp_streq(nt_str(nt, recv, "name"), "String") || sp_streq(nt_str(nt, recv, "name"), "IO"))) {
    int want_str = sp_streq(nt_str(nt, recv, "name"), "String");
    TyKind at = repr_as_ty(c, argv[0]);
    int ok = want_str ? (ty_is_string(at)) : (at == TY_IO);
    if (ok) { emit_boxed(c, argv[0], b); return 1; }
    if (want_str && try_convert_arysub(c, argv[0], 2, b)) return 1;
    if (want_str && (ty_is_object(at) || repr_of(c, argv[0]).kind == RK_BOXED)) {
      buf_puts(b, "sp_poly_check_str_box(");
      emit_boxed(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (emit_try_convert_boxed(c, nt_str(nt, recv, "name"), argv[0], b)) return 1;
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
    return 1;
  }
  { int r; if (emit_new_call_arms(c, id, b, nt, name, recv, argc, argv, &r)) return r; }
  return 0;
}
