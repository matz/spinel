/* codegen_call_string.c -- emit_call_body's arms of String and Regexp.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "order_plan.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "value_pos.h"
#include "codegen_call_arms.h"
#include "implicit_calls.h"

/* a Regexp literal's match / match? / ===, the match family on a String, gsub, and String#% */
/* Does a Regexp matcher's operand convert at run time (sp_re_operand)? A
   String or nil goes in as it is, and an object whose class has a #to_str
   converts at compile time (emit_str_expr_nilable calls it); everything else
   -- a boxed value, a Symbol, an object with no #to_str, a number -- takes
   CRuby's reg_operand: a Symbol by its name, a #to_str found at run time, or
   the TypeError naming the operand's class. */
static int re_operand_at_runtime(Compiler *c, int arg, TyKind a0) {
  if (a0 == TY_STRING || a0 == TY_NIL) return 0;
  if (ty_is_object(a0) && cplan_implied_target(c, ic_operand_host(c, arg), arg, ty_object_class(a0), "to_str", 0, NULL) >= 0) return 0;
  return 1;
}
/* A matcher's operand as the `const char *` subject; `strict` is
   sp_re_operand's (all but === raise on a non-String). */
static void emit_re_subject(Compiler *c, int arg, TyKind a0, int strict, Buf *b) {
  if (!re_operand_at_runtime(c, arg, a0)) { emit_str_expr_nilable(c, arg, b); return; }
  buf_puts(b, "sp_re_operand("); emit_boxed(c, arg, b); buf_printf(b, ", %d)", strict);
}
/* Is the match position `pos` a plain Integer, which needs no conversion? */
static int match_pos_is_int(Compiler *c, int pos) {
  Repr r = repr_of(c, pos);
  return r.as_ty == TY_INT && r.kind != RK_BOXED && !r.big && !repr_has_opt(c, pos) && !node_may_be_nil(c, pos);
}
/* `fn(pat, subject, pos)`: the subject's text is read, and a value that is
   no String converted, once the position ran, which may change either (its
   conversion too: a program's to_int). */
static void emit_re_subject_at(Compiler *c, const char *fn, const char *pat, int arg, TyKind a0,
                               int pos, Buf *b) {
  int str = a0 == TY_STRING;
  if (!re_operand_at_runtime(c, arg, a0) && !(str && (subtree_has_side_effect(c, pos) || !match_pos_is_int(c, pos)))) {
    buf_printf(b, "%s(%s, ", fn, pat); emit_str_expr_nilable(c, arg, b);
    buf_puts(b, ", "); emit_int_expr(c, pos, b); buf_puts(b, ")");
    return;
  }
  buf_puts(b, "({ ");
  Buf *pre = g_pre, at = {0};
  g_pre = b;
  int subject = hold_operand(c, arg, str ? TY_STRING : TY_POLY, !str, ++g_tmp, 1, " ", b), position = ++g_tmp;
  emit_int_expr(c, pos, &at);
  g_pre = pre;
  buf_printf(b, "sp_int _t%d = %s; ", position, at.p ? at.p : "0");
  buf_printf(b, str ? "%s(%s, sp_strbuf_read(_t%d), _t%d); })" : "%s(%s, sp_re_operand(_t%d, 1), _t%d); })",
             fn, pat, subject, position);
  free(at.p);
}

/* Hold the subject through evaluation and integer coercion of the position.
   Read its bytes only when the matcher is ready to consume them. */
static void emit_string_match_at(Compiler *c, int recv, TyKind rt, const char *pattern,
                                 const Buf *pattern_setup, int pos, int is_match_p, Buf *b) {
  int boxed = rt != TY_STRING;
  buf_puts(b, "({ ");
  Buf *pre = g_pre;
  g_pre = b;
  int subject = hold_operand(c, recv, boxed ? TY_POLY : TY_STRING, boxed, ++g_tmp, 1, " ", b);
  char pattern_temp[32];
  if (pattern_setup) {
    if (pattern_setup->p) buf_puts(b, pattern_setup->p);
    int t = ++g_tmp;
    buf_printf(b, "mrb_regexp_pattern *_t%d = %s; ", t, pattern);
    snprintf(pattern_temp, sizeof pattern_temp, "_t%d", t);
    pattern = pattern_temp;
  }
  int int_pos = match_pos_is_int(c, pos);   /* (else boxed, for the matcher to convert) */
  int position = hold_operand(c, pos, int_pos ? TY_INT : TY_POLY, !int_pos, ++g_tmp, 1, " ", b);
  g_pre = pre;
  if (boxed) {
    buf_printf(b, is_match_p ? "sp_poly_match_p_at_%s(_t%d, %s, _t%d); })" : "sp_poly_match_data_at_%s(_t%d, %s, _t%d); })",
               int_pos ? "int" : "arg", subject, pattern, position);
    return;
  }
  if (!recv_never_nil(c, recv))
    buf_printf(b, "if (!sp_strbuf_read(_t%d)) sp_nil_recv(\"%s\"); ",
               subject, is_match_p ? "match?" : "match");
  buf_printf(b, "if (!%s) sp_re_nil_pattern(); ", pattern);
  int offset = position;
  if (!int_pos) buf_printf(b, "sp_int _t%d = sp_poly_arg_int_chk(_t%d); ", offset = ++g_tmp, position);
  buf_printf(b, "%s(%s, sp_strbuf_read(_t%d), _t%d); })",
             is_match_p ? "sp_str_re_match_p_at" : "sp_re_matchdata_at",
             pattern, subject, offset);
}

static void emit_string_match_p_at(Compiler *c, int recv, TyKind rt, const char *pattern,
                                  const Buf *pattern_setup, int pos, Buf *b) {
  emit_string_match_at(c, recv, rt, pattern, pattern_setup, pos, 1, b);
}

static void emit_match_pack_args(Compiler *c, int t_args, int start, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  for (int k = start; k < argc; k++) {
    Buf step_pre = {0}, step_val = {0};
    g_pre = &step_pre;
    NodeKind ak = nt_kind(nt, argv[k]);
    if (ak == NK_SplatNode) {
      int so = nt_ref(nt, argv[k], "expression");
      if (so >= 0) emit_boxed(c, so, &step_val);
      else emit_splat_operand_array(c, argv[k], &step_val);
      g_pre = b;
      if (step_pre.p && step_pre.len) buf_puts(b, step_pre.p);
      if (so >= 0) {
        int ts = ++g_tmp;
        buf_printf(b, "sp_RbVal _t%d = sp_splat_to_array(%s); sp_PolyArray_concat_into(_t%d, _t%d); ",
                   ts, step_val.p ? step_val.p : "sp_box_nil()", t_args, ts);
      }
      else {
        int ts = ++g_tmp;
        buf_printf(b, "sp_PolyArray *_t%d = %s; if (_t%d) sp_PolyArray_append_all(_t%d, _t%d); ",
                   ts, step_val.p ? step_val.p : "NULL", ts, t_args, ts);
      }
    } else if (ak == NK_KeywordHashNode) {
      emit_boxed(c, argv[k], &step_val);
      g_pre = b;
      if (step_pre.p && step_pre.len) buf_puts(b, step_pre.p);
      int tk = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = %s; ", tk, step_val.p ? step_val.p : "sp_box_nil()");
      emit_gc_root_tmp(c, TY_POLY, tk, b);
      buf_printf(b, " if (sp_poly_length(_t%d) > 0) sp_PolyArray_push(_t%d, _t%d); ", tk, t_args, tk);
    } else {
      emit_boxed(c, argv[k], &step_val);
      g_pre = b;
      if (step_pre.p && step_pre.len) buf_puts(b, step_pre.p);
      int tv = ++g_tmp;
      buf_printf(b, "sp_RbVal _t%d = %s; sp_PolyArray_push(_t%d, _t%d); ",
                 tv, step_val.p ? step_val.p : "sp_box_nil()", t_args, tv);
    }
    free(step_pre.p);
    free(step_val.p);
  }
}

static void emit_string_matchdata_multi(Compiler *c, int recv, TyKind rt, const char *pat,
                                        const Buf *pattern_setup, int argc, const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  if (argc == 2 && nt_kind(nt, argv[1]) != NK_SplatNode && nt_kind(nt, argv[1]) != NK_KeywordHashNode) {
    emit_string_match_at(c, recv, rt, pat, pattern_setup, argv[1], 0, b);
    return;
  }
  buf_puts(b, "({ ");
  Buf *pre = g_pre;
  g_pre = b;
  int subject = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  char pattern_temp[32];
  if (pattern_setup) {
    if (pattern_setup->p) buf_puts(b, pattern_setup->p);
    int t = ++g_tmp;
    buf_printf(b, "mrb_regexp_pattern *_t%d = %s; ", t, pat);
    snprintf(pattern_temp, sizeof pattern_temp, "_t%d", t);
    pat = pattern_temp;
  }
  if (argc == 1) {
    g_pre = pre;
    buf_printf(b, "sp_poly_match_data_re(_t%d, %s); })", subject, pat);
    return;
  }
  int t_args = ++g_tmp;
  emit_root_new(b, "sp_PolyArray", t_args, " ");
  emit_match_pack_args(c, t_args, 1, argc, argv, b);
  g_pre = pre;
  buf_printf(b, "sp_poly_match_data_splat_arg(_t%d, %s, _t%d); })", subject, pat, t_args);
}

static void emit_re_recv_matchdata(Compiler *c, const char *pat, int argc, const int *argv, TyKind a0, Buf *b) {
  const NodeTable *nt = c->nt;
  if (argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode && nt_kind(nt, argv[0]) != NK_KeywordHashNode) {
    buf_printf(b, "sp_re_matchdata(%s, ", pat); emit_re_subject(c, argv[0], a0, 1, b); buf_puts(b, ")");
    return;
  }
  buf_puts(b, "({ ");
  Buf *pre = g_pre;
  g_pre = b;
  if (argc == 2 && nt_kind(nt, argv[0]) != NK_SplatNode &&
      nt_kind(nt, argv[1]) != NK_SplatNode && nt_kind(nt, argv[1]) != NK_KeywordHashNode) {
    /* (a String's bytes are read once the position ran, which may change it) */
    int str = a0 == TY_STRING && match_pos_is_int(c, argv[1]);
    int subject = hold_operand(c, argv[0], str ? TY_STRING : TY_POLY, !str, ++g_tmp, 1, " ", b);
    int position = hold_operand(c, argv[1], str ? TY_INT : TY_POLY, !str, ++g_tmp, 1, " ", b);
    g_pre = pre;
    if (str)   /* (a nil pattern or subject takes the general form) */
      buf_printf(b, "%s && sp_strbuf_read(_t%d) ? sp_re_matchdata_at(%s, sp_strbuf_read(_t%d), _t%d) : "
                    "sp_re_matchdata_at_arg(%s, sp_box_nil(), sp_box_int(_t%d)); })",
                 pat, subject, pat, subject, position, pat, position);
    else buf_printf(b, "sp_re_matchdata_at_arg(%s, _t%d, _t%d); })", pat, subject, position);
    return;
  }
  int t_args = ++g_tmp;
  emit_root_new(b, "sp_PolyArray", t_args, " ");
  emit_match_pack_args(c, t_args, 0, argc, argv, b);
  g_pre = pre;
  buf_printf(b, "sp_re_matchdata_splat_arg(%s, _t%d); })", pat, t_args);
}

/* A `match` the String arms answer: its MatchData (or NULL), boxed where
   the call itself is typed boxed (a receiver known only at run time, whose
   slot took the box), as the value's other readers take it. */
void emit_gvar_lastline_boxed(Compiler *c, Buf *b) {
  const char *urn = comp_resolve_gvar(c, "_");
  HolderRef gh;
  if (!holder_gvar(c, urn, &gh)) { buf_puts(b, "sp_box_nil()"); return; }
  if (gh.r.as_ty == TY_POLY) buf_printf(b, "gv_%s", urn);
  else if (gh.r.handle) buf_printf(b, "sp_box_nullable_obj((void *)gv_%s, SP_BUILTIN_STRBUF)", urn);
  else if (gh.r.as_ty == TY_STRING) buf_printf(b, "sp_box_nullable_str_new(gv_%s)", urn);
  else buf_puts(b, "sp_box_nil()");
}

static void emit_matchdata_as_call(Compiler *c, int id, const char *md, Buf *b) {
  if (repr_of(c, id).kind == RK_BOXED) emit_boxed_text(c, TY_MATCHDATA, md ? md : "NULL", b);
  else buf_puts(b, md ? md : "NULL");
}

/* Only these untyped literals are known to be arrays. Boxing any other
   untyped node as nil would silently change the format argument. */
static int format_untyped_array(Compiler *c, int a0n) {
  const NodeTable *nt = c->nt;
  NodeKind ak0 = nt_kind(nt, a0n);
  int lit = ak0 == NK_ArrayNode;
  if (!lit && ak0 == NK_CallNode && nt_name_is(nt, a0n, SYM_NEW) &&
      nt_ref(nt, a0n, "block") < 0) {
    int nr = nt_ref(nt, a0n, "receiver"), nac = 0;
    call_args(nt, a0n, &nac);
    lit = nr >= 0 && nt_kind(nt, nr) == NK_ConstantReadNode &&
          nt_name_is(nt, nr, SYM_ARRAY) && nac == 0;
  }
  return lit;
}

static void emit_format_list(Compiler *c, int arg, TyKind at, Buf *b) {
  if (at == TY_POLY_ARRAY) { emit_expr(c, arg, b); return; }
  if (array_kind(at)) {
    const char *kind = at == TY_STR_ARRAY ? "SP_BUILTIN_STR_ARRAY"
                     : at == TY_FLOAT_ARRAY ? "SP_BUILTIN_FLT_ARRAY" : "SP_BUILTIN_INT_ARRAY";
    buf_puts(b, typed_array_src_held(c, arg) ? "sp_typed_to_poly((void *)(" : "sp_typed_to_poly_unheld((void *)(");
    emit_expr(c, arg, b);
    buf_printf(b, "), %s)", kind);
    return;
  }
  if (cplan_type_made_to_ary(c, at)) {   /* (spread where the hooks give an Array, one argument where they give nil) */
    buf_puts(b, "sp_format_args(sp_poly_ary_operand_strict("); emit_boxed(c, arg, b); buf_puts(b, "))");
    return;
  }
  if (at == TY_POLY || ty_is_object(at) || at == TY_UNKNOWN) {
    buf_puts(b, "sp_format_args("); emit_boxed(c, arg, b); buf_puts(b, ")");
    return;
  }
  /* Boxing a value such as a Range can allocate even for a pure read.
     Take an immediate before creating the list. Otherwise keep the list
     live across evaluation and boxing of the argument. */
  int runs = boxed_operand_allocates_beside(c, arg);
  int first = runs && !repr_box_holds_heap(c, arg);
  buf_puts(b, "({ ");
  if (first) {
    buf_puts(b, "sp_RbVal _fv = ");
    emit_boxed(c, arg, b);
    buf_puts(b, "; ");
  }
  buf_puts(b, "sp_PolyArray *_fa = sp_PolyArray_new(); ");
  if (runs && !first) buf_puts(b, "SP_GC_ROOT(_fa); ");
  buf_puts(b, "sp_PolyArray_push(_fa, ");
  if (first) buf_puts(b, "_fv");
  else emit_boxed(c, arg, b);
  buf_puts(b, "); _fa; })");
}

static int emit_named_format(Compiler *c, int recv, int arg, Buf *b) {
  const NodeTable *nt = c->nt;
  /* named references ("%<name>spec" / "%{name}") reading from a symbol-keyed
     hash. Handled when the format is a string literal, so each name resolves
     to a compile-time symbol id; the looked-up values are pushed in order and
     the rewritten positional format reuses sp_str_format_polyarr. */
  const char *fmt = nt_str(nt, recv, "content");
  const char *names[64]; int name_len[64];
  Buf rew; memset(&rew, 0, sizeof rew);
  int nref = fmt ? parse_named_format(fmt, &rew, names, name_len, 64) : -1;
  if (nref >= 0) {
    int th = ++g_tmp, ta = ++g_tmp;
    buf_puts(b, "({ "); th = hold_operand(c, arg, TY_POLY, 1, th, 1, " ", b);
    emit_root_new(b, "sp_PolyArray", ta, " ");
    for (int k = 0; k < nref; k++) {
      char disp[132];  /* "{name}" / "<name>"; the name itself is < 128 */
      memcpy(disp, names[k], (size_t)name_len[k]); disp[name_len[k]] = 0;
      char nm[128];
      memcpy(nm, disp + 1, (size_t)(name_len[k] - 2)); nm[name_len[k] - 2] = 0;
      buf_printf(b, "sp_PolyArray_push(_t%d, sp_fmt_hash_fetch(_t%d, (sp_sym)%d, ",
                 ta, th, comp_sym_intern(c, nm));
      emit_str_literal(b, disp);
      buf_puts(b, ")); ");
    }
    buf_printf(b, "%s(", str_format_fn_lit(rew.p ? rew.p : ""));
    emit_str_literal(b, rew.p ? rew.p : "");
    buf_printf(b, ", _t%d); })", ta);
    free(rew.p);
    return 1;
  }
  free(rew.p);
  return 0;
}

static int emit_string_percent(Compiler *c, int id, int recv, int arg, TyKind at, Buf *b) {
  NodeKind k = nt_kind(c->nt, recv);
  if (ty_is_hash(at) && k == NK_StringNode && emit_named_format(c, recv, arg, b)) return 1;
  /* a poly RHS may hold an Array (spread across the directives) or a scalar
     (a one-element list) -- the distinction is only known at runtime. An
     object of a class of the program's that is no Array and has no to_ary
     is one argument, whose %s is its to_s, as CRuby formats it boxed. */
  int plain_obj = ty_is_object(at) && class_builtin_parent(c, ty_object_class(at)) == -116 &&
                  (cplan_implied_target(c, id, arg, ty_object_class(at), "to_ary", 0, NULL) < 0 || cplan_type_made_to_ary(c, at));
  if (!(at == TY_POLY_ARRAY || array_kind(at) || at == TY_POLY || plain_obj ||
        (at == TY_UNKNOWN && format_untyped_array(c, arg)) ||
        at == TY_INT || at == TY_FLOAT || at == TY_STRING || at == TY_SYMBOL ||
        at == TY_NIL || at == TY_BOOL || at == TY_RATIONAL || at == TY_COMPLEX ||
        at == TY_BIGINT || at == TY_CLASS || ty_is_hash(at) || ty_is_range(at) || at == TY_REGEX))
    return 0;

  const char *fn = str_format_fn(c, recv);
  FormatHold hold = str_format_hold(c, recv, arg);
  int check = k != NK_StringNode && k != NK_InterpolatedStringNode;
  if (hold == FMT_DIRECT && !check) {
    buf_printf(b, "%s(", fn);
    emit_expr(c, recv, b);
    buf_puts(b, ", ");
    emit_format_list(c, arg, at, b);
    buf_puts(b, ")");
    return 1;
  }

  /* Even an inert argument may raise before the nil receiver does. */
  int t = ++g_tmp;
  buf_printf(b, "({ %s *_t%d = ", hold == FMT_HANDLE ? "sp_String" : "const char", t);
  if (hold == FMT_HANDLE) emit_strbuf_handle_of(c, recv, b);
  else emit_expr(c, recv, b);
  buf_puts(b, "; ");
  if (hold != FMT_DIRECT) buf_printf(b, "SP_GC_ROOT(_t%d); ", t);
  /* Setup statements for the argument must follow the receiver too. */
  Buf setup = {0}, list = {0};
  Buf *pre = cg_pre_capture(&setup);
  emit_format_list(c, arg, at, &list);
  cg_pre_restore(pre);
  buf_drain_to(&setup, b);
  int a = ++g_tmp;
  buf_printf(b, "sp_PolyArray *_t%d = %s; ", a, list.p);
  free(list.p);
  if (check) {
    buf_printf(b, "if (!_t%d) sp_nil_recv(\"%%\"); ", t);
    view_nil_test_written(c, recv);
  }
  buf_printf(b, "%s(", fn);
  if (hold == FMT_HANDLE) buf_printf(b, "sp_strbuf_read(_t%d)", t);
  else buf_printf(b, "_t%d", t);
  buf_printf(b, ", _t%d); })", a);
  return 1;
}

static int emit_call_regexp_arms_inner(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0);
/* The match family on a receiver whose pattern runs code (`(x; s) =~
   (y; /b/)`): the receiver runs first, as CRuby evaluates it, and the
   pattern after it, though the arms below set the pattern up ahead of the
   statement (the runtime takes it first). The receiver is held in a temp
   ahead of the pattern's setup and read from it; an arm that declines
   leaves the prelude as it was (#11506). */
int emit_call_regexp_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0) {
  NodeKind rk = recv >= 0 ? nt_kind(nt, recv) : NK_NONE;
  int first = g_pre && recv >= 0 && argc >= 1 && is_match_family(name) && !ty_is_unknown_or_void(rt) &&
              rk != NK_SelfNode && rk != NK_StringNode && rk != NK_SymbolNode && rk != NK_NilNode &&
              rk != NK_RegularExpressionNode && nt_kind(nt, argv[0]) != NK_RegularExpressionNode &&
              subtree_has_side_effect(c, argv[0]) && g_argov.n < MAX_ARG_OVERRIDE;
  if (!first) return emit_call_regexp_arms_inner(c, id, b, nt, name, recv, argc, argv, rt, a0);
  size_t mark = g_pre->len;
  int t0 = g_tmp, sv = g_argov.n, tr = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (rt == TY_STRING) {
    hold_string_handle_decl(c, recv, tr, 1, &rb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s\n", rb.p ? rb.p : "");
    ran_first_bind_read(recv, tr);
  }
  else if (oint_kind(rt) && repr_opt_producer(c, recv)) {
    emit_oint_expr(c, recv, rt, &rb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(rt), tr, rb.p ? rb.p : "0");
    view_bind_temp_form(recv, tr, 1);
  }
  else {
    emit_expr(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    emit_ctype(c, rt, g_pre);
    buf_printf(g_pre, " _t%d = %s; ", tr, rb.p ? rb.p : "0");
    emit_gc_root_tmp(c, rt, tr, g_pre);
    buf_puts(g_pre, "\n");
    view_bind_temp(recv, tr);
  }
  free(rb.p);
  int held = g_tmp - t0;
  int r = emit_call_regexp_arms_inner(c, id, b, nt, name, recv, argc, argv, rt, a0);
  view_unbind(sv);
  /* (declined: the prelude and the temps the hold took are given back, so
     the path that takes the call numbers its temps as before) */
  if (!r) { g_pre->len = mark; if (g_pre->p) g_pre->p[mark] = 0; g_tmp -= held; }
  return r;
}
static void emit_match_block_tail(Compiler *c, int id, int tm, int tr2, Buf *b) {
  const NodeTable *nt = c->nt;
  int mblk = nt_ref(nt, id, "block");
  /* (an `&` no forward made a literal block of: its callable is run, or the MatchData answered where it is nil) */
  if (nt_kind(nt, mblk) == NK_BlockArgumentNode) {
    char md[32]; snprintf(md, sizeof md, "_t%d", tm);
    Buf box = {0};
    emit_boxed_text(c, TY_MATCHDATA, md, &box);
    buf_printf(b, "); SP_GC_ROOT(_t%d); ", tm);
    int tp = emit_block_proc_temp(c, mblk, b);
    buf_printf(b, "_t%d && _t%d ? sp_penum_call1(_t%d, %s) : %s; })", tm, tp, tp, box.p, box.p);
    free(box.p);
    return;
  }
  char md[32], dest[32];
  snprintf(md, sizeof md, "_t%d", tm); snprintf(dest, sizeof dest, "_t%d", tr2);
  buf_printf(b, "); sp_RbVal %s = sp_box_nil(); SP_GC_ROOT_RBVAL(%s); if (%s) {\n", dest, dest, md);
  /* (the block's own calls are not the arm's: step_arm_begin) */
  int arm = step_arm_begin();
  CgPre pre = cg_pre_enter(b, g_indent);
  const char *p0 = block_param_name(c, mblk, 0);
  emit_scalar_member(c, mblk, p0, p0 ? rename_local(p0) : NULL, TY_MATCHDATA, md, b, g_indent);
  emit_block_value_into(c, mblk, dest, 1, BV_DEST_DEFAULT, g_indent);
  cg_pre_leave(pre);
  step_arm_end(c, arm);
  buf_printf(b, "} %s; })", dest);
}

static void emit_numeric_match_nomethod(Compiler *c, int id, const char *name, int recv, TyKind rt, Buf *b) {
  if (sp_streq(name, "!~")) name = "=~";   /* (Kernel#!~ calls =~) */
  const char *tn = rt == TY_FLOAT ? "Float" : "Integer";
  const char *dv = default_value_from_compiler(c, repr_as_ty(c, id));
  buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
  buf_printf(b, "), (sp_raise_cls(\"NoMethodError\", \"undefined method '%s' for an instance of %s\"), %s))",
             name, tn, dv ? dv : "sp_box_nil()");
}

static void emit_str_re_matchdata(Compiler *c, int id, const char *pat, const Buf *pattern_setup,
                                  int recv, TyKind rt, int argc, const int *argv, Buf *b) {
  Buf mb; memset(&mb, 0, sizeof mb);
  int plain = argc == 1 && !pattern_setup && yield_site_type(c, recv) != TY_POLY;
  int never_nil = plain && recv_never_nil(c, recv);
  if (plain && (rt == TY_STRING || (never_nil && rt != TY_POLY && rt != TY_NIL && rt != TY_BOOL))) {
    /* recv is the subject string; a nil (`@message.subject.match(/re/)`)
       raises as match?'s does */
    buf_printf(&mb, "sp_re_matchdata(%s, %s", pat, never_nil ? "" : "sp_nil_recv_named(");
    emit_str_expr(c, recv, &mb);
    buf_puts(&mb, never_nil ? ")" : ", \"match\"))");
  } else {
    emit_string_matchdata_multi(c, recv, rt, pat, pattern_setup, argc, argv, &mb);
  }
  emit_matchdata_as_call(c, id, mb.p, b);
  free(mb.p);
}

static void emit_poly_eq_tilde_body(int tv, const char *pat, Buf *b) {
  buf_printf(b, "(sp_rbval_is_string(_t%d) ? sp_re_match_poly(%s, sp_rbval_string_bytes(_t%d))"
                " : _t%d.tag == SP_TAG_SYM ? sp_re_match_poly(%s, sp_sym_to_s((sp_sym)_t%d.v.i))"
                " : _t%d.tag == SP_TAG_NIL ? sp_box_nil()"
                " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX ? (sp_raise_cls(\"TypeError\", \"no implicit conversion of Regexp into String\"), sp_box_nil())"
                " : (sp_raise_nomethod(sp_nomethod_msg(\"=~\", _t%d)), sp_box_nil()))",
             tv, pat, tv, tv, pat, tv, tv, tv, tv, tv);
}

static void emit_poly_ne_tilde(Compiler *c, int id, const char *pat, int recv, int root, Buf *b) {
  int tv = ++g_tmp;
  /* (the answer is a C truth value; where the call's slot is boxed, as a
     condition read through sp_poly_truthy is, it is boxed, as match? is) */
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
  buf_puts(b, ";");
  if (root) buf_printf(b, " SP_GC_ROOT_RBVAL(_t%d);", tv);
  buf_printf(b, " (sp_bool)(sp_rbval_is_string(_t%d) ? sp_re_match(%s, sp_rbval_string_bytes(_t%d)) < 0"
                " : _t%d.tag == SP_TAG_SYM ? sp_re_match(%s, sp_sym_to_s((sp_sym)_t%d.v.i)) < 0"
                " : _t%d.tag == SP_TAG_NIL ? 1"
                " : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX ? (sp_raise_cls(\"TypeError\", \"no implicit conversion of Regexp into String\"), 0)"
                " : (sp_raise_nomethod(sp_nomethod_msg(\"=~\", _t%d)), 0)); })",
             tv, pat, tv, tv, pat, tv, tv, tv, tv, tv);
  if (boxed) buf_puts(b, ")");
}

static int emit_regex_dyn_pat(Compiler *c, int node, int fallback_regex, Buf *rp) {
  int ok = emit_regex_pat_to_buf(c, node, rp) && rp->p;
  /* Fallback: TY_REGEX local/constant/inline Regexp.new -- value IS the mrb_regexp_pattern* */
  if (!ok && fallback_regex) {
    int tv = ++g_tmp;
    Buf eb = {0};
    emit_expr(c, node, &eb);  /* may itself append pre-code to g_pre */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = %s;\n", tv, eb.p ? eb.p : "NULL");
    free(eb.p);
    free(rp->p);
    memset(rp, 0, sizeof *rp);
    buf_printf(rp, "_t%d", tv);
    ok = 1;
  }
  return ok && rp->p;
}

typedef struct { const char *name; int op; } NameOpRow;

static int lookup_name_op(const NameOpRow *rows, size_t n, const char *name) {
  if (!name) return 0;
  for (size_t i = 0; i < n; i++)
    if (sp_streq(rows[i].name, name)) return rows[i].op;
  return 0;
}

enum { RLA_MATCH_P_1, RLA_CASE_EQ, RLA_MATCH_P_2, RLA_MATCH_OP, RLA_TILDE, RLA_SOURCE, RLA_UNARY_FN };
typedef struct { const char *name; signed char argc; unsigned char op; const char *fn; } RegexpLitArm;

static const RegexpLitArm *lookup_regexp_lit_arm(const char *name, int argc) {
  static const RegexpLitArm arms[] = {
    { "match?",          1, RLA_MATCH_P_1, NULL },
    { "===",             1, RLA_CASE_EQ,   NULL },
    { "match?",          2, RLA_MATCH_P_2, NULL },
    { "=~",              1, RLA_MATCH_OP,  NULL },
    { "~",               0, RLA_TILDE,     NULL },
    { "source",          0, RLA_SOURCE,    NULL },
    { "options",         0, RLA_UNARY_FN,  "sp_re_options" },
    { "encoding",        0, RLA_UNARY_FN,  "sp_re_encoding_box" },
    { "fixed_encoding?", 0, RLA_UNARY_FN,  "sp_re_fixed_encoding_p" },
  };
  if (!name) return NULL;
  for (size_t i = 0; i < sizeof(arms) / sizeof(arms[0]); i++)
    if (arms[i].argc == argc && sp_streq(arms[i].name, name)) return &arms[i];
  return NULL;
}

enum { RUA_NULL_GUARDED, RUA_TILDE };
typedef struct { const char *name; unsigned char op; const char *fn, *nil_fallback; } RegexpUnaryArm;

static const RegexpUnaryArm *lookup_regexp_unary_arm(const char *name) {
  static const RegexpUnaryArm arms[] = {
    { "inspect", RUA_NULL_GUARDED, "sp_re_inspect_str", "SPL(\"nil\")" },
    { "to_s",    RUA_NULL_GUARDED, "sp_re_to_s_str",    "sp_str_empty" },
    { "~",       RUA_TILDE,        NULL,                NULL },
  };
  if (!name) return NULL;
  for (size_t i = 0; i < sizeof(arms) / sizeof(arms[0]); i++)
    if (sp_streq(arms[i].name, name)) return &arms[i];
  return NULL;
}

enum { MOP_NONE = 0, MOP_EQ_TILDE, MOP_NE_TILDE, MOP_MATCH_P, MOP_MATCH, MOP_CASE_EQ, MOP_GSUB };

static int lookup_match_op(const char *name) {
  static const NameOpRow rows[] = {
    { "=~", MOP_EQ_TILDE }, { "!~", MOP_NE_TILDE }, { "match?", MOP_MATCH_P },
    { "match", MOP_MATCH }, { "===", MOP_CASE_EQ },
    { "gsub", MOP_GSUB }, { "gsub!", MOP_GSUB },
  };
  return lookup_name_op(rows, sizeof(rows) / sizeof(rows[0]), name);
}

/* `rx.match?(x)` and `rx.match?(x, pos)`: `pat` the pattern's C text. The
   call is held boxed where its receiver is (a constant holding a Regexp, in a
   program whose native class has a match? of another answer: StringScanner's
   length), and the answer is boxed there. */
static void emit_re_match_p(Compiler *c, int id, const char *pat, const int *argv, int argc, TyKind a0, Buf *b) {
  int boxed = repr_of(c, id).kind == RK_BOXED;
  if (boxed) buf_puts(b, "sp_box_bool(");
  if (argc == 2) emit_re_subject_at(c, "sp_re_match_p_at", pat, argv[0], a0, argv[1], b);
  else { buf_printf(b, "sp_re_match_p(%s, ", pat); emit_re_subject(c, argv[0], a0, 1, b); buf_puts(b, ")"); }  /* nil subject: no match */
  if (boxed) buf_puts(b, ")");
}

/* `poly.match?(pat)` for either a precompiled literal pattern (`arg_node >= 0`,
   `pat_c` = `re_pat_name(are)`) or a dynamic pattern (`arg_node < 0`, `pat_c` =
   C expression yielding `mrb_regexp_pattern *`). */
static void emit_poly_match_p_body(Compiler *c, int recv, const char *pat_c, int arg_node, Buf *b) {
  int ts = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", ts); emit_expr(c, recv, b);
  buf_puts(b, "; "); emit_gc_root_tmp(c, TY_POLY, ts, b);
  char pat_buf[24];
  const char *pat_ref;
  if (arg_node < 0) {
    int tq = ++g_tmp;
    buf_printf(b, " mrb_regexp_pattern *_t%d = %s;", tq, pat_c);
    snprintf(pat_buf, sizeof pat_buf, "_t%d", tq);
    pat_ref = pat_buf;
  }
  else {
    pat_ref = pat_c;
  }
  buf_printf(b, " (sp_bool)(sp_rbval_is_string(_t%d) ? sp_re_match_p(%s, sp_rbval_string_bytes(_t%d))"
                " : _t%d.tag == SP_TAG_SYM ? sp_re_match_p(%s, sp_sym_to_s((sp_sym)_t%d.v.i))"
                " : (sp_poly_match_check(_t%d, \"match?\", 1, (sp_RbVal[]){",
             ts, pat_ref, ts, ts, pat_ref, ts, ts);
  if (arg_node >= 0) emit_boxed(c, arg_node, b);
  else emit_boxed_text(c, TY_REGEX, pat_ref, b);
  buf_puts(b, "}), 0)); })");
}

/* Precompiled regex literal receiver arms: /re/.match?, ===, =~, ~, source, unary fns. */
static int emit_re_lit_recv_arm(Compiler *c, int id, const char *name, int recv,
                                int argc, const int *argv, TyKind a0, Buf *b) {
  int rre = re_lit_index(c, recv);
  const RegexpLitArm *rla = rre >= 0 ? lookup_regexp_lit_arm(name, argc) : NULL;
  if (!rla) return 0;
  switch (rla->op) {
  case RLA_MATCH_P_1:
  case RLA_MATCH_P_2: {
    char pn[32]; snprintf(pn, sizeof pn, "%s", re_pat_name(rre));
    emit_re_match_p(c, id, pn, argv, rla->op == RLA_MATCH_P_2 ? 2 : 1, a0, b);
    return 1;
  }
  case RLA_CASE_EQ:
    if (a0 == TY_STRING) { buf_printf(b, "(sp_re_match(%s, ", re_pat_name(rre)); emit_expr(c, argv[0], b); buf_puts(b, ") >= 0)"); }
    else { buf_printf(b, "sp_re_case_eq(%s, ", re_pat_name(rre)); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
    return 1;
  case RLA_MATCH_OP:
    if (a0 == TY_STRING) {
      buf_printf(b, "sp_re_match_poly(%s, ", re_pat_name(rre)); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    return 0;
  case RLA_TILDE:
    buf_printf(b, "sp_poly_tilde(sp_box_nullable_obj((void *)%s, SP_BUILTIN_REGEX), ", re_pat_name(rre));
    emit_gvar_lastline_boxed(c, b);
    buf_puts(b, ")");
    return 1;
  case RLA_SOURCE:
    /* A //n literal's text is BINARY when an escape spells a high byte. */
    if (g_re.flg[rre] & 32) buf_printf(b, "sp_re_source_str(%s)", re_pat_name(rre));
    else emit_str_literal(b, g_re.src[rre]);
    return 1;
  case RLA_UNARY_FN:
    buf_printf(b, "%s(%s)", rla->fn, re_pat_name(rre));
    return 1;
  }
  return 0;
}

/* Regexp value receiver builtin-ops, cross-type comparisons, and unary readers;
   plus IO/Dir Object protocol ahead of generic fallbacks. */
static int emit_re_val_recv_arms(Compiler *c, int id, const char *name, int recv,
                                 int argc, const int *argv, TyKind rt, TyKind a0, Buf *b) {
  if (recv < 0) return 0;
  if (rt == TY_REGEX) {
    if (emit_builtin_op(c, id, recv, TY_REGEX, name, b)) return 1;
    /* A Regexp is never equal to an operand of any other non-boxed type (#3632). */
    if (argc == 1 && is_class_compare(name) &&
        a0 != TY_REGEX && repr_of(c, argv[0]).kind != RK_BOXED) {
      int ne = !is_equality_name(name);
      if (a0 == TY_NIL && !is_eql_or_equal(name)) {
        int tn = ++g_tmp;
        buf_printf(b, "({ void *_t%d = (void *)(", tn); emit_expr(c, recv, b); buf_puts(b, "); (void)(");
        emit_boxed(c, argv[0], b);
        buf_printf(b, "); _t%d %s NULL; })", tn, ne ? "!=" : "==");
        return 1;
      }
      emit_voided_operands(c, recv, argv[0], ne ? 1 : 0, b);
      return 1;
    }
    if (argc == 0) {
      const RegexpUnaryArm *rua = lookup_regexp_unary_arm(name);
      if (rua) {
        if (rua->op == RUA_NULL_GUARDED) {
          emit_null_guarded_call(c, recv, TY_REGEX, rua->fn, rua->nil_fallback, b);
          return 1;
        }
        int tr = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = sp_box_nullable_obj((void *)(", tr);
        emit_expr(c, recv, b);
        buf_puts(b, "), SP_BUILTIN_REGEX); ");
        emit_gc_root_tmp(c, TY_POLY, tr, b);
        buf_printf(b, " sp_poly_tilde(_t%d, ", tr);
        emit_gvar_lastline_boxed(c, b);
        buf_puts(b, "); })");
        return 1;
      }
    }
    return 0;
  }
  /* IO/Dir share of Object's protocol ahead of generic spaceship / to_s (#2799). */
  if ((rt == TY_IO || rt == TY_DIR) &&
      ((argc == 0 && is_to_s_name(name)) || (argc == 1 && is_spaceship_name(name)) ||
       (rt == TY_IO && argc == 1 && is_equality_name(name))) &&
      emit_native_object_protocol(c, id, b)) return 1;
  return 0;
}

/* str.gsub(pattern) / str.gsub!(pattern) with no block -> Enumerator over matches. */
static int emit_str_gsub_enum_arm(Compiler *c, int id, const NodeTable *nt, const char *name,
                                  int recv, int argc, const int *argv, TyKind rt, TyKind a0, Buf *b) {
  if (recv < 0 || (rt != TY_STRING && rt != TY_POLY) || argc != 1 ||
      nt_ref(nt, id, "block") >= 0 || repr_as_ty(c, id) != TY_ENUMERATOR) return 0;
  int gre = re_lit_index(c, argv[0]);
  int pat_boxed = repr_of(c, argv[0]).kind == RK_BOXED;
  int bad = a0 == TY_NIL || str_pattern_always_wrong(c, argv[0]);
  if (!bad && gre < 0 && a0 != TY_REGEX && a0 != TY_STRING && !pat_boxed && !pattern_is_str_obj(c, argv[0]))
    return 0;
  int tsrc = ++g_tmp, tpat = ++g_tmp;
  buf_puts(b, "({ ");
  emit_root_boxed_node(c, recv, tsrc, " ", b);
  emit_root_boxed_node(c, argv[0], tpat, " ", b);
  if (bad) {
    buf_printf(b, "sp_enum_bad_gsub(_t%d, _t%d, \"%s\"); })", tsrc, tpat, name);
    return 1;
  }
  int tsg = ++g_tmp;
  /* a literal receiver still answers the Enumerator, as ruby/spec calls it */
  int literal_enum = nt_kind(nt, recv) == NK_StringNode;
  emit_root_cstrf(b, tsg, " ", "sp_poly_recv_s%s(_t%d, \"%s\")",
                  name[4] == '!' && !literal_enum ? "_mut" : "", tsrc, name);
  /* a boxed pattern of a wrong class raises when the Enumerator is walked (a stored one's is boxed) */
  if (pat_boxed)
    buf_printf(b, "sp_poly_no_pattern(_t%d) ? sp_enum_bad_gsub(_t%d, _t%d, \"%s\") : ", tpat, tsrc, tpat, name);
  /* The source is the receiver, which gsub!'s walk changes: a variable's own String; a literal's text, unfrozen;
     any other receiver as a copy of its text. */
  buf_puts(b, "sp_enum_gsub_new(");
  if (nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv))) buf_printf(b, "_t%d", tsrc);
  else if (literal_enum) buf_printf(b, "sp_box_str_new(sp_str_dup(_t%d))", tsg);
  else buf_printf(b, "sp_box_str_new(_t%d)", tsg);
  buf_printf(b, ", _t%d, \"%s\"); })", tpat, name);
  return 1;
}

/* String/poly receiver match family (=~, !~, match?, match) with a precompiled
   regex literal or String pattern argument. */
static int emit_str_lit_match_arms(Compiler *c, int id, const NodeTable *nt, const char *name,
                                   int mop, int recv, int argc, const int *argv,
                                   TyKind rt, TyKind a0, Buf *b) {
  if (recv < 0 || argc < 1 || rt == TY_SYMBOL || rt == TY_NIL || ty_is_object(rt) ||
      !is_match_family(name)) return 0;
  int are = re_lit_index(c, argv[0]);
  int rpoly = ty_is_untyped(rt);
  if (ty_is_numeric(rt)) {
    emit_numeric_match_nomethod(c, id, name, recv, rt, b);
    return 1;
  }
  if (are >= 0) {
    switch (mop) {
    case MOP_EQ_TILDE:
      if (rt == TY_STRING) {
        buf_printf(b, "sp_re_match_poly(%s, ", re_pat_name(are)); emit_expr(c, recv, b); buf_puts(b, ")");
        return 1;
      }
      if (rpoly) {
        /* Self-contained statement-expression for condition positions (#3187). */
        int tv = ++g_tmp;
        buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
        buf_puts(b, "; "); emit_poly_eq_tilde_body(tv, re_pat_name(are), b); buf_puts(b, "; })");
        return 1;
      }
      return 0;
    case MOP_NE_TILDE:
      if (rt != TY_STRING && !rpoly) return 0;
      if (rpoly) { emit_poly_ne_tilde(c, id, re_pat_name(are), recv, 0, b); return 1; }
      buf_printf(b, "(sp_re_match(%s, ", re_pat_name(are)); emit_expr(c, recv, b); buf_puts(b, ") < 0)");
      return 1;
    case MOP_MATCH_P:
      if (rpoly && (cplan_boxed_own_arm(c, name, argc) || argc > 2)) return -1;
      if (argc == 2 && (rpoly || rt == TY_STRING)) {
        char pattern[32]; snprintf(pattern, sizeof pattern, "%s", re_pat_name(are));
        int boxed = repr_of(c, id).kind == RK_BOXED;
        if (boxed) buf_puts(b, "sp_box_bool(");
        emit_string_match_p_at(c, recv, rt, pattern, NULL, argv[1], b);
        if (boxed) buf_puts(b, ")");
        return 1;
      }
      if (rpoly) {
        int boxed = repr_of(c, id).kind == RK_BOXED;
        if (boxed) buf_puts(b, "sp_box_bool(");
        emit_poly_match_p_body(c, recv, re_pat_name(are), argv[0], b);
        if (boxed) buf_puts(b, ")");
        return 1;
      }
      if (rt == TY_STRING && argc == 1) {
        int nullable = !recv_never_nil(c, recv);
        buf_printf(b, "sp_re_match_p(%s, %s", re_pat_name(are), nullable ? "sp_nil_recv_named(" : "");
        emit_expr(c, recv, b);
        buf_puts(b, nullable ? ", \"match?\"))" : ")");
        return 1;
      }
      return 0;
    case MOP_MATCH: {
      if (rpoly && cplan_boxed_own_arm(c, name, argc)) return -1;
      int mblk = nt_ref(nt, id, "block");
      if (mblk >= 0) {
        int tm = ++g_tmp, tr2 = ++g_tmp;
        buf_printf(b, "({ sp_MatchData *_t%d = (", tm);
        emit_string_matchdata_multi(c, recv, rt, re_pat_name(are), NULL, argc, argv, b);
        emit_match_block_tail(c, id, tm, tr2, b);
        return 1;
      }
      emit_str_re_matchdata(c, id, re_pat_name(are), NULL, recv, rt, argc, argv, b);
      return 1;
    }
    default:
      return 0;
    }
  }
  /* String#match?/#match with a String (or #to_str object) pattern argument. */
  if ((mop == MOP_MATCH_P || mop == MOP_MATCH) && ty_is_string(rt) &&
      (a0 == TY_STRING ||
       (argc == 1 && ty_is_object(a0) && nt_ref(nt, id, "block") < 0 &&
        obj_tree_has_to_str(c, argv[0], a0)))) {
    int mp = mop == MOP_MATCH_P;
    if (argc == 2 &&
        (repr_as_ty(c, argv[1]) == TY_INT || yield_site_type(c, argv[1]) == TY_POLY) &&
        nt_kind(nt, argv[1]) != NK_SplatNode &&
        nt_ref(nt, id, "block") < 0) {
      int tr = ++g_tmp, ts = ++g_tmp, tp = ++g_tmp;
      Buf mb; memset(&mb, 0, sizeof mb);
      buf_puts(&mb, "({ "); emit_root_str_node(c, recv, 0, tr, " ", &mb);
      emit_root_str_node(c, argv[0], 0, ts, " ", &mb);
      buf_printf(&mb, "sp_int _t%d = ", tp); emit_int_expr(c, argv[1], &mb);
      buf_puts(&mb, "; ");
      if (!recv_never_nil(c, recv)) { nil_recv_check(name, tr, &mb); buf_puts(&mb, " "); }
      buf_printf(&mb, "%s(re_compile(_t%d, (int64_t)sp_str_byte_len(sp_re_pattern_src(_t%d)), sp_re_union_str_flag(_t%d)), _t%d, _t%d); })",
                 mp ? "sp_re_match_p_at" : "sp_re_matchdata_at", ts, ts, ts, tr, tp);
      if (mp && repr_of(c, id).kind == RK_BOXED) emit_boxed_text(c, TY_BOOL, mb.p, b);
      else if (mp) buf_puts(b, mb.p);
      else emit_matchdata_as_call(c, id, mb.p, b);
      free(mb.p);
      return 1;
    }
    if (argc == 1) {
      int ts = ++g_tmp;
      const char *fn = mp ? "sp_re_match_p" : "sp_re_matchdata";
      int tr = !recv_never_nil(c, recv) && (mp || nt_kind(nt, argv[0]) != NK_StringNode) ? ++g_tmp : 0;
      if (tr) {
        buf_printf(b, "({ const char *_t%d = ", tr); emit_expr(c, recv, b);
        buf_puts(b, "; "); emit_gc_root_tmp(c, TY_STRING, tr, b); buf_puts(b, " ");
      }
      buf_printf(b, "({ const char *_t%d = ", ts); emit_str_expr(c, argv[0], b);
      buf_puts(b, "; ");
      if (tr) { nil_recv_check(mp ? "match?" : "match", tr, b); buf_puts(b, " "); }
      buf_printf(b, "mrb_regexp_pattern *_t%dp = re_compile(_t%d, (int64_t)sp_str_byte_len(sp_re_pattern_src(_t%d)), sp_re_union_str_flag(_t%d)); ",
                 ts, ts, ts, ts);
      buf_printf(b, "%s(_t%dp, ", fn, ts);
      if (tr) buf_printf(b, "_t%d); }); })", tr);
      else { emit_expr(c, recv, b); buf_puts(b, "); })"); }
      return 1;
    }
  }
  return 0;
}

/* /re/.match(str[, pos]) [{ |m| ... }] on a precompiled regex literal receiver. */
static int emit_re_lit_match_recv_arm(Compiler *c, int id, const NodeTable *nt,
                                      int recv, int argc, const int *argv, TyKind a0, Buf *b) {
  int rre = re_lit_index(c, recv);
  if (rre < 0) return 0;
  int mblk = nt_ref(nt, id, "block");
  if (mblk >= 0) {
    /* /re/.match(str[, pos]) { |m| body } (#3642). */
    int tm = ++g_tmp, tr2 = ++g_tmp;
    buf_printf(b, "({ sp_MatchData *_t%d = (", tm);
    emit_re_recv_matchdata(c, re_pat_name(rre), argc, argv, a0, b);
    emit_match_block_tail(c, id, tm, tr2, b);
    return 1;
  }
  emit_re_recv_matchdata(c, re_pat_name(rre), argc, argv, a0, b);
  return 1;
}

/* Dynamic pattern in argument position (str.match?(/dyn/), str =~ rx, etc.). */
static int emit_re_dyn_arg_arms(Compiler *c, int id, const NodeTable *nt, const char *name,
                                int mop, int recv, int argc, const int *argv,
                                TyKind rt, TyKind a0, Buf *b) {
  if (recv < 0 || argc < 1) return 0;
  NodeKind a0k = nt_kind(nt, argv[0]);
  int is_interp_arg = a0k == NK_InterpolatedRegularExpressionNode && !ty_is_object(rt);
  int is_regex_val_arg = !is_interp_arg && a0 == TY_REGEX &&
                         nt_type(nt, argv[0]) && a0k != NK_RegularExpressionNode &&
                         !ty_is_object(rt);
  int poly_claimed = rt == TY_POLY &&
                     (mop == MOP_MATCH_P || mop == MOP_MATCH) &&
                     cplan_boxed_own_arm(c, name, argc);
  if ((!is_interp_arg && !is_regex_val_arg) || poly_claimed || !is_match_family(name)) return 0;

  size_t pre_mark = g_pre->len;
  int mblk = nt_ref(nt, id, "block");
  int dyn_block_match = mop == MOP_MATCH && mblk >= 0 && !ty_is_numeric(rt);
  int position_call = (argc == 2 && mop == MOP_MATCH_P &&
                       (rt == TY_STRING || rt == TY_SYMBOL || rt == TY_POLY || rt == TY_UNKNOWN || rt == TY_REGEX)) ||
                      (mop == MOP_MATCH && !ty_is_numeric(rt) &&
                       (argc >= 2 || dyn_block_match || rt == TY_POLY || rt == TY_NIL || rt == TY_BOOL));
  Buf pattern_setup = {0};
  Buf *outer_pre = g_pre;
  if (position_call) g_pre = &pattern_setup;
  Buf rp = {0};
  int rp_ok = emit_regex_dyn_pat(c, argv[0], is_regex_val_arg, &rp);
  g_pre = outer_pre;
  int handled = 0;
  if (rp_ok && rp.p) {
    if (ty_is_numeric(rt)) {
      emit_numeric_match_nomethod(c, id, name, recv, rt, b);
      handled = 1;
    }
    else switch (mop) {
    case MOP_MATCH_P:
      if (argc == 1 || argc == 2) {
        int bx = repr_of(c, id).kind == RK_BOXED;
        if (bx) buf_puts(b, "sp_box_bool(");
        if (argc == 2)
          emit_string_match_p_at(c, recv, rt, rp.p, position_call ? &pattern_setup : NULL, argv[1], b);
        else if (rt == TY_SYMBOL) {
          buf_printf(b, "sp_re_match_p(%s, sp_sym_to_s(", rp.p); emit_expr(c, recv, b); buf_puts(b, "))");
        }
        else if (rt == TY_POLY) {
          emit_poly_match_p_body(c, recv, rp.p, -1, b);
        }
        else if (rt == TY_STRING && !recv_never_nil(c, recv) &&
                 subtree_has_side_effect(c, argv[0]) && !arg_ran_first(argv[0], 0)) {
          int tr = ++g_tmp, tq = ++g_tmp;
          buf_printf(b, "({ const char *_t%d = ", tr); emit_str_expr(c, recv, b); buf_puts(b, "; ");
          if (operand_may_allocate(c, argv[0])) { emit_gc_root_tmp(c, TY_STRING, tr, b); buf_puts(b, " "); }
          buf_printf(b, "mrb_regexp_pattern *_t%d = %s; ", tq, rp.p);
          nil_recv_check("match?", tr, b);
          buf_printf(b, " sp_re_match_p(_t%d, _t%d); })", tq, tr);
        }
        else {
          int nn = rt == TY_STRING && !recv_never_nil(c, recv);
          buf_printf(b, "sp_re_match_p(%s, %s", rp.p, nn ? "sp_nil_recv_named(" : "");
          emit_str_expr(c, recv, b); buf_puts(b, nn ? ", \"match?\"))" : ")");
        }
        if (bx) buf_puts(b, ")");
        handled = 1;
      }
      break;
    case MOP_EQ_TILDE:
      if (rt == TY_STRING) {
        buf_printf(b, "sp_re_match_poly(%s, ", rp.p); emit_expr(c, recv, b); buf_puts(b, ")");
        handled = 1;
      }
      else if (rt == TY_POLY) {
        int tv = ++g_tmp;
        emit_indent(g_pre, g_indent);
        buf_printf(g_pre, "sp_RbVal _t%d = ", tv); emit_expr(c, recv, g_pre); buf_puts(g_pre, ";\n");
        emit_poly_eq_tilde_body(tv, rp.p, b);
        handled = 1;
      }
      break;
    case MOP_NE_TILDE:
      if (argc == 1) {
        if (rt == TY_POLY) { emit_poly_ne_tilde(c, id, rp.p, recv, 1, b); handled = 1; }
        else if (rt == TY_STRING) {
          buf_printf(b, "(sp_re_match(%s, ", rp.p); emit_expr(c, recv, b); buf_puts(b, ") < 0)");
          handled = 1;
        }
      }
      break;
    case MOP_MATCH:
      if (mblk >= 0) {
        int tm = ++g_tmp, tr2 = ++g_tmp;
        buf_printf(b, "({ sp_MatchData *_t%d = (", tm);
        emit_string_matchdata_multi(c, recv, rt, rp.p, position_call ? &pattern_setup : NULL, argc, argv, b);
        emit_match_block_tail(c, id, tm, tr2, b);
        handled = 1;
      }
      else if (argc >= 1) {
        emit_str_re_matchdata(c, id, rp.p, position_call ? &pattern_setup : NULL, recv, rt, argc, argv, b);
        handled = 1;
      }
      break;
    default:
      break;
    }
  }
  free(pattern_setup.p);
  free(rp.p);
  if (!handled) {
    /* Roll back pattern prelude if no arm handled the call. */
    g_pre->len = pre_mark; if (g_pre->p) g_pre->p[pre_mark] = 0;
  }
  return handled;
}

/* Dynamic pattern in receiver position (rx.match?(str), rx === x, rx =~ str, etc.). */
static int emit_re_dyn_recv_arms(Compiler *c, int id, const NodeTable *nt,
                                 int mop, int recv, int argc, const int *argv,
                                 TyKind rt, TyKind a0, Buf *b) {
  NodeKind rk = nt_kind(nt, recv);
  int is_interp_recv = rk == NK_InterpolatedRegularExpressionNode;
  int is_regex_lv_recv = !is_interp_recv && recv >= 0 && rt == TY_REGEX;
  if (!is_interp_recv && !is_regex_lv_recv) return 0;
  Buf rp = {0};
  if (!emit_regex_dyn_pat(c, recv, is_regex_lv_recv, &rp)) return 0;
  int handled = 0;
  switch (mop) {
  case MOP_MATCH_P:
    if (argc == 1 || argc == 2) {
      emit_re_match_p(c, id, rp.p, argv, argc, a0, b);
      handled = 1;
    }
    break;
  case MOP_CASE_EQ:
    if (argc == 1) {
      if (re_operand_at_runtime(c, argv[0], a0)) {
        buf_printf(b, "sp_re_case_eq(%s, ", rp.p); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      }
      else {
        int t = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", t); emit_str_expr_nilable(c, argv[0], b);
        buf_puts(b, "; "); emit_gc_root_tmp(c, TY_STRING, t, b);
        buf_printf(b, " sp_re_case_eq_cstr(%s, _t%d); })", rp.p, t);
      }
      handled = 1;
    }
    break;
  case MOP_EQ_TILDE:
    if (argc == 1) {
      if (a0 == TY_STRING) {
        buf_printf(b, "sp_re_match_poly(%s, ", rp.p); emit_expr(c, argv[0], b); buf_puts(b, ")");
      }
      else if (a0 == TY_NIL) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_re_clear_last_match(), sp_box_nil())");
      }
      else {
        buf_printf(b, "sp_re_match_poly(%s, ", rp.p); emit_re_subject(c, argv[0], a0, 1, b); buf_puts(b, ")");
      }
      handled = 1;
    }
    break;
  case MOP_NE_TILDE:
    if (argc == 1) {
      if (a0 == TY_STRING) {
        buf_printf(b, "sp_re_nomatch(%s, ", rp.p); emit_expr(c, argv[0], b); buf_puts(b, ")");
      }
      else if (a0 == TY_NIL) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_re_clear_last_match(), (sp_bool)1)");
      }
      else {
        buf_printf(b, "sp_re_nomatch(%s, ", rp.p); emit_re_subject(c, argv[0], a0, 1, b); buf_puts(b, ")");
      }
      handled = 1;
    }
    break;
  case MOP_MATCH:
    if (argc >= 1 && nt_ref(nt, id, "block") >= 0) {
      int tm = ++g_tmp, tr2 = ++g_tmp;
      buf_printf(b, "({ sp_MatchData *_t%d = (", tm);
      emit_re_recv_matchdata(c, rp.p, argc, argv, a0, b);
      emit_match_block_tail(c, id, tm, tr2, b);
      handled = 1;
    }
    else if (argc >= 1) {
      emit_re_recv_matchdata(c, rp.p, argc, argv, a0, b);
      handled = 1;
    }
    break;
  default:
    break;
  }
  free(rp.p);
  return handled;
}

static int emit_call_regexp_arms_inner(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0) {
  int mop = lookup_match_op(name);
  /* (a boxed value that is no String, Symbol, nil or Regexp has the program's Object#=~ or #!~, or its own class's:
     the dispatch's) */
  if ((mop == MOP_EQ_TILDE || mop == MOP_NE_TILDE) && argc == 1 && recv >= 0 && rt == TY_POLY && !g_arm.builtin_arm) {
    const char *ahead[CPLAN_ROOT_AHEAD];
    int nahead = 0;
    if (cplan_root_default(c, id, ahead, NULL, CPLAN_ROOT_AHEAD, &nahead) >= 0 || an_user_defines_method(c, name)) return 0;
  }
  if (emit_re_lit_recv_arm(c, id, name, recv, argc, argv, a0, b)) return 1;
  if (emit_re_val_recv_arms(c, id, name, recv, argc, argv, rt, a0, b)) return 1;
  if (mop == MOP_GSUB && emit_str_gsub_enum_arm(c, id, nt, name, recv, argc, argv, rt, a0, b)) return 1;
  {
    int r = emit_str_lit_match_arms(c, id, nt, name, mop, recv, argc, argv, rt, a0, b);
    if (r) return r > 0;
  }
  if (mop == MOP_MATCH && argc >= 1 &&
      emit_re_lit_match_recv_arm(c, id, nt, recv, argc, argv, a0, b)) return 1;
  if (emit_re_dyn_arg_arms(c, id, nt, name, mop, recv, argc, argv, rt, a0, b)) return 1;
  if (emit_re_dyn_recv_arms(c, id, nt, mop, recv, argc, argv, rt, a0, b)) return 1;
  if (recv >= 0 && rt == TY_STRING && is_mod_operator(name) && argc == 1)
    return emit_string_percent(c, id, recv, argv[0], a0, b);
  return 0;
}

enum { RCA_NONE = 0, RCA_LAST_MATCH_0, RCA_LAST_MATCH_1, RCA_TRY_CONVERT, RCA_TIMEOUT, RCA_ESCAPE, RCA_UNION, RCA_LINEAR_TIME, RCA_COMPILE };
typedef struct { const char *name; signed char min_argc, max_argc; unsigned char op; } RegexpClassArm;

static int lookup_regexp_class_arm(const char *name, int argc) {
  static const RegexpClassArm arms[] = {
    { "last_match",   0,  0, RCA_LAST_MATCH_0 },
    { "last_match",   1,  1, RCA_LAST_MATCH_1 },
    { "try_convert",  1,  1, RCA_TRY_CONVERT  },
    { "timeout",      0, -1, RCA_TIMEOUT      },
    { "timeout=",     0, -1, RCA_TIMEOUT      },
    { "escape",       1,  1, RCA_ESCAPE       },
    { "quote",        1,  1, RCA_ESCAPE       },
    { "union",        0, -1, RCA_UNION        },
    { "linear_time?", 1,  1, RCA_LINEAR_TIME  },
    { "compile",      1, -1, RCA_COMPILE      },
  };
  if (!name) return RCA_NONE;
  for (size_t i = 0; i < sizeof(arms) / sizeof(arms[0]); i++) {
    const RegexpClassArm *a = &arms[i];
    if (argc >= a->min_argc && (a->max_argc < 0 || argc <= a->max_argc) && sp_streq(a->name, name))
      return a->op;
  }
  return RCA_NONE;
}

/* Regexp's class methods: last_match, try_convert, timeout, escape / quote, union, linear_time? and compile */
int emit_call_regexp_class_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (const_recv_core_class(c, recv) != CORE_REGEXP) return 0;
  switch (lookup_regexp_class_arm(name, argc)) {
  case RCA_LAST_MATCH_0:
    /* Regexp.last_match -> the last MatchData ($~), or nil */
    buf_puts(b, "sp_re_last_matchdata()");
    return 1;
  case RCA_TRY_CONVERT:
    /* Regexp.try_convert(x) -> x if it is a Regexp, else nil */
    if (repr_as_ty(c, argv[0]) == TY_REGEX) {
      buf_puts(b, "sp_box_regexp((void *)("); emit_expr(c, argv[0], b); buf_puts(b, "))");
    }
    else if (emit_try_convert_boxed(c, "Regexp", argv[0], b)) {}
    else {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
    }
    return 1;
  case RCA_TIMEOUT:
    /* No match is stopped by the timeout; the value is kept for the getter. */
    {
      int want = sp_streq(name, "timeout=") ? 1 : 0, splat = 0;
      for (int i = 0; i < argc; i++) splat |= nt_kind(nt, argv[i]) == NK_SplatNode || arg_may_be_no_keywords(c, argv[i]);
      if (splat) {   /* (how many it gives, only the run tells) */
        int t = ++g_tmp;
        buf_puts(b, "({ "); emit_splat_args(c, t, 0, argc, argv, b);
        buf_printf(b, "sp_arity_check(_t%d->len, %d, %d, NULL); ", t, want, want);
        if (want) buf_printf(b, "sp_re_set_timeout(_t%d->data[0]); })", t);
        else buf_puts(b, "sp_re_timeout(); })");
      }
      else if (argc != want) {
        buf_puts(b, "(");
        for (int i = 0; i < argc; i++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[i], b); buf_puts(b, "), "); }
        buf_printf(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given %d, expected %d)\"), sp_box_nil())", argc, want);
      }
      else if (!want) buf_puts(b, "sp_re_timeout()");
      else { buf_puts(b, "sp_re_set_timeout("); emit_boxed(c, argv[0], b); buf_puts(b, ")"); }
    }
    return 1;
  case RCA_LAST_MATCH_1: {
    /* Regexp.last_match(n) -> nth capture group string, or whole match for n=0 */
    NodeKind ak = nt_kind(nt, argv[0]);
    if (ak == NK_IntegerNode) {
      long long idx = nt_int(nt, argv[0], "value", 0);
      if (idx == 0) { buf_puts(b, "sp_re_match_str"); return 1; }
      if (idx >= 1 && idx <= 9) { buf_printf(b, "sp_re_captures[%d]", (int)idx); return 1; }
      /* a negative group counts back from the last match's last group */
      if (idx < 0) {
        int tg = ++g_tmp;
        buf_printf(b, "({ sp_int _t%d = sp_re_group_nth(%lldLL); sp_re_capture(_t%d); })", tg, idx, tg);
        return 1;
      }
      buf_printf(b, "sp_re_capture(%lldLL)", idx);
      return 1;
    }
    /* a name selects a named group of the pattern that last matched; it was
       read through the integer slot, where the pointer became a wild index
       (#3653) */
    TyKind lmat = repr_as_ty(c, argv[0]);
    if (nt_is_str_or_sym_kind(ak)) {
      buf_puts(b, "sp_re_named_capture(sp_re_last_pat, ");
      if (ak == NK_SymbolNode) emit_str_literal(b, nt_str(nt, argv[0], "value"));
      else emit_expr(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (lmat == TY_STRING || lmat == TY_SYMBOL) {
      buf_puts(b, "sp_re_named_capture(sp_re_last_pat, ");
      if (lmat == TY_SYMBOL) { buf_puts(b, "sp_sym_to_s("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else emit_expr(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    /* (a boxed one may be a name or an index: the run time tells) */
    if (lmat == TY_POLY) {
      buf_puts(b, "sp_re_last_group_v("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    /* (an operand of another kind is converted only after a match exists, as
       CRuby's: Regexp.last_match(Object.new) is nil with no last match, and
       the TypeError after one; the boxed read asks in that order) */
    if (lmat != TY_INT) {
      buf_puts(b, "sp_re_last_group_v("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    int tv = ++g_tmp;
    emit_indent(g_pre, g_indent);
    { Buf ib_; memset(&ib_, 0, sizeof ib_); emit_int_expr(c, argv[0], &ib_); buf_printf(g_pre, "sp_int _t%d = %s;\n", tv, ib_.p ? ib_.p : "0"); free(ib_.p); }
    buf_printf(b, "((_t%d = sp_re_group_nth(_t%d)) == 0 ? sp_re_match_str : sp_re_capture(_t%d))",
               tv, tv, tv);
    return 1;
  }
  case RCA_ESCAPE: {
    /* Regexp.escape / Regexp.quote -> escape special regex characters */
    Repr rar = repr_of(c, argv[0]);
    TyKind _re_at = rar.as_ty;
    if (rar.kind == RK_BOXED) { buf_puts(b, "sp_re_escape_operand("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else if (_re_at == TY_SYMBOL) {
      /* rb_reg_operand takes a Symbol by its name -- Regexp.escape(:"a.b")
         is "a\\.b" -- where the #to_str protocol of the String slot would
         refuse it (Regexp.union really does refuse a Symbol; escape does not) */
      buf_puts(b, "sp_re_escape(sp_sym_to_s("); emit_expr(c, argv[0], b); buf_puts(b, "))");
    }
    else { buf_puts(b, "sp_re_escape("); emit_str_expr(c, argv[0], b); buf_puts(b, ")"); }
    return 1;
  }
  case RCA_UNION: {
    /* Regexp.union(pat, ...) -> a pattern matching the alternation of its operands.
       A String operand is regexp-escaped; a Regexp operand (literal or a constant
       bound to one) contributes its source wrapped in CRuby's `(?on-off:src)` option
       group so its flags survive; a single Array argument is expanded into its
       elements. A Regexp built at run time (`Regexp.compile(s)`, a value held
       in a variable) keeps its source too, and joins by the same #to_s form. */
    CplanRegexpUnion ru = cplan_regexp_union_plan(c, argc, argv);
    const int *ops = ru.ops;
    int nops = ru.nops;
    switch (ru.kind) {
    case RGU_ARRAY_EXPR: {
      if (repr_of(c, ru.ua).elem != TY_STRING) { buf_puts(b, "sp_re_union_boxed("); emit_boxed(c, ru.ua, b); buf_puts(b, ")"); return 1; }
      buf_puts(b, "sp_re_union_array(sp_StrArray_to_poly_fmt("); emit_expr(c, ru.ua, b); buf_puts(b, "))");
      return 1;
    }
    case RGU_GATHER: {
      int ta = ++g_tmp;
      buf_puts(b, "({");
      emit_gather_call_args(c, ops, nops, ta, b);
      buf_printf(b, " sp_re_union_gathered(_t%d, %d); })", ta, ru.splat);
      return 1;
    }
    case RGU_BOXED_ARG:
      buf_puts(b, "sp_re_union_boxed("); emit_expr(c, ru.ua, b); buf_puts(b, ")");
      return 1;
    case RGU_LIT_PAT:
      if (emit_regex_pat_to_buf(c, ops[0], b)) return 1;
      break;
    case RGU_REGEX_EXPR:
      emit_expr(c, ops[0], b);
      return 1;
    case RGU_BOXED_OP:
      buf_puts(b, nt_kind(nt, argv[0]) == NK_SplatNode ? "sp_re_union_boxed(" : "sp_re_union_one(");
      emit_expr(c, ops[0], b); buf_puts(b, ")");
      return 1;
    case RGU_OTHER_OP:
      buf_puts(b, "sp_re_union_one("); emit_boxed(c, ops[0], b); buf_puts(b, ")");
      return 1;
    case RGU_MULTI:
      break;
    }
    refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
    int ts = ++g_tmp, tp = ++g_tmp, tf = ++g_tmp;
    /* the flags the operands give the union: a BINARY one makes it BINARY */
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "uint32_t _t%d = 0;\n", tf);
    for (int i = 0; i < nops; i++) {
      Buf ab; memset(&ab, 0, sizeof ab);
      const char *resrc = re_lit_src(c, ops[i]);
      if (resrc) {
        /* Regexp operand. CRuby splices each operand's #to_s form
           `(?on-off:src)` -- an inline option group carrying its flags -- for
           EVERY Regexp operand in a multi-operand union, flagged or not
           (Regexp.union(/a/, /b/) == /(?-mix:a)|(?-mix:b)/, #2624). */
        int rli = re_lit_index(c, ops[i]);
        if (rli >= 0)
          buf_printf(&ab, "sp_re_union_part((void *)%s, &_t%d)", re_pat_name(rli), tf);
        else
          emit_str_literal(&ab, resrc);
      }
      else {
        Repr ar = repr_of(c, ops[i]);
        TyKind at = ar.as_ty;
        if (ar.kind == RK_BOXED) { buf_puts(&ab, "sp_re_union_operand_f("); emit_expr(c, ops[i], &ab); buf_printf(&ab, ", &_t%d)", tf); }
        /* any other kind is checked boxed: a Symbol or a number among
           several operands is CRuby's TypeError */
        else if (at != TY_STRING && at != TY_REGEX) { buf_puts(&ab, "sp_re_union_operand_f("); emit_boxed(c, ops[i], &ab); buf_printf(&ab, ", &_t%d)", tf); }
        /* a Regexp built at run time: its (?on-off:src) form, as a literal's */
        else if (at == TY_REGEX) { buf_puts(&ab, "sp_re_union_part((void *)("); emit_expr(c, ops[i], &ab); buf_printf(&ab, "), &_t%d)", tf); }
        else { buf_puts(&ab, "sp_re_union_part_str("); emit_expr(c, ops[i], &ab); buf_printf(&ab, ", &_t%d)", tf); }
      }
      emit_indent(g_pre, g_indent);
      /* rooted: the next operand's to_s or escape allocates while the
         joined source is held */
      if (i == 0) emit_root_cstr(g_pre, ts, ab.p ? ab.p : "\"\"", "\n");
      /* byte-wise: sp_sprintf's %s would end the branch at an embedded NUL */
      else buf_printf(g_pre, "_t%d = sp_re_alt_join(_t%d, %s);\n", ts, ts, ab.p ? ab.p : "\"\"");
      free(ab.p);
    }
    /* an empty union (`Regexp.union()` or `Regexp.union([])`) never matches */
    if (nops == 0) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "const char *_t%d = \"(?!)\";\n", ts); }
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "mrb_regexp_pattern *_t%d = sp_re_unfrozen(re_compile(_t%d, (int64_t)(_t%d ? sp_str_byte_len(_t%d) : 0), _t%d));\n",
               tp, ts, ts, ts, tf);
    buf_printf(b, "_t%d", tp);
    return 1;
  }
  case RCA_LINEAR_TIME:
    /* Regexp.linear_time?(re) -> whether re matches in linear time. A literal arg
       is inspected for a backreference (the construct that defeats it); a
       non-literal regexp value defaults to true (the answer for backref-free
       patterns, which is the supported domain). */
    if (nt_kind(nt, argv[0]) == NK_RegularExpressionNode)
      buf_puts(b, re_src_has_backref(nt_str(nt, argv[0], "unescaped")) ? "FALSE" : "TRUE");
    /* a pattern reached through a variable, or given as a String source, is
       inspected at run time rather than assumed linear (#3684) */
    else if (repr_as_ty(c, argv[0]) == TY_STRING) {
      buf_puts(b, "sp_re_src_linear_time("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    }
    else if (repr_as_ty(c, argv[0]) == TY_REGEX) {
      buf_puts(b, "sp_re_src_linear_time(sp_re_source((void *)(");
      emit_expr(c, argv[0], b); buf_puts(b, ")))");
    }
    /* ...and so is one a boxed slot holds, a Regexp or a String source, any other raising */
    else if (repr_of(c, argv[0]).kind == RK_BOXED || repr_of(c, argv[0]).untyped) {
      buf_puts(b, "sp_poly_re_linear_time("); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    }
    else { buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), TRUE)"); }
    return 1;
  case RCA_COMPILE:
    /* Regexp.compile is an alias for Regexp.new, and compiles as it does: a
       String source held boxed is read as a String, a Regexp is copied */
    emit_regexp_new(c, argc, argv, b);
    return 1;
  case RCA_NONE:
    break;
  }
  return 0;
}

enum { SBI_NONE = 0, SBI_LINE, SBI_CHAR, SBI_CLUSTER, SBI_BYTE, SBI_CODEPOINT };

static int lookup_str_block_iter(const char *name) {
  static const NameOpRow rows[] = {
    { "each_line", SBI_LINE }, { "lines", SBI_LINE }, { "each_char", SBI_CHAR },
    { "chars", SBI_CHAR }, { "each_byte", SBI_BYTE }, { "bytes", SBI_BYTE },
    { "codepoints", SBI_CODEPOINT }, { "each_grapheme_cluster", SBI_CLUSTER },
    /* (a written each_codepoint is codepoints by the time it is emitted; one
       a send retargets after that desugar keeps its name) */
    { "each_codepoint", SBI_CODEPOINT },
  };
  return lookup_name_op(rows, sizeof(rows) / sizeof(rows[0]), name);
}

/* Symbol and true / false receivers' methods, a String's block iterators (each_char, each_line, chars, lines, bytes, ...), then the scalar builtins (emit_scalar_call) */
int emit_call_symbol_bool_string_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  /* symbol receiver methods */
  if (recv >= 0 && rt == TY_SYMBOL) {
    /* the arms that read only the receiver and the arguments: builtin-op
       rows (builtin_ops.c) */
    if (emit_builtin_op(c, id, recv, TY_SYMBOL, name, b)) return 1;
    /* string-surface methods over the symbol's name; succ re-interns a symbol,
       index/slice yield a substring (or nil), the predicates yield a bool. */
    if ((is_slice_alias(name)) && argc == 1 &&
        nt_kind(c->nt, argv[0]) == NK_RangeNode) {
      /* :s[a..b] / :s[a...b] over the name; a beginless/endless bound is 0 /
         the name length. The name is materialized once to avoid re-evaluating
         the receiver for an endless range. */
      int rn = argv[0];
      int excl = nt_range_excl(c->nt, rn);
      int lo = nt_ref(c->nt, rn, "left"), hi = nt_ref(c->nt, rn, "right");
      int t = ++g_tmp;
      buf_printf(b, "({ const char *_t%d = sp_sym_to_s(", t); emit_expr(c, recv, b);
      char none_hi[64];
      snprintf(none_hi, sizeof none_hi, "(sp_int)sp_str_length(_t%d)", t);
      buf_printf(b, "); sp_str_sub_range_r(_t%d, ", t);
      if (lo >= 0) emit_int_range_end(c, lo, hi, "0", b); else buf_puts(b, "0");
      buf_puts(b, ", ");
      if (hi >= 0) { emit_int_range_end(c, hi, lo, none_hi, b); buf_printf(b, ", %d); })", excl); }
      else buf_printf(b, "(sp_int)sp_str_length(_t%d), 0); })", t);
      return 1;
    }
    if ((is_slice_alias(name)) && argc == 1 &&
        (repr_as_ty(c, argv[0]) == TY_INT || repr_of(c, argv[0]).kind == RK_BOXED)) {
      buf_puts(b, "sp_str_char_at_or_nil(sp_sym_to_s("); emit_expr(c, recv, b); buf_puts(b, "), ");
      emit_int_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (is_match_p_name(name) && argc == 1) {
      int rre = re_lit_index(c, argv[0]);
      if (rre >= 0) {
        buf_printf(b, "(sp_re_match(%s, sp_sym_to_s(", re_pat_name(rre)); emit_expr(c, recv, b);
        buf_puts(b, ")) >= 0)");
        return 1;
      }
    }
  }

  /* boolean receiver methods */
  if (recv >= 0 && rt == TY_BOOL) {
    if (is_text_conversion(name)) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") ? sp_str_frozen_true : sp_str_frozen_false)");
      return 1;
    }
    if (is_bit_op(name)) {
      buf_puts(b, "("); emit_expr(c, recv, b); buf_printf(b, " %s ", name); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
  }

  /* str.each_char / each_line / chars / lines / bytes / codepoints { |x| ... } -> iterate, return self. */
  int sbi = (recv >= 0 && rt == TY_STRING && nt_ref(nt, id, "block") >= 0)
            ? lookup_str_block_iter(name) : SBI_NONE;
  if (sbi != SBI_NONE && (sbi != SBI_LINE || string_line_args(c, argc, argv))) {
    int block = nt_ref(nt, id, "block");
    /* The loop below runs a literal block's body. A block argument that
       reached here (`s.bytes(&pr)`, `s.chars(&b)` for a method's own &b)
       has none: the plan refuses it (CRF_CALL_SHAPE). */
    refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
    int body = nt_ref(nt, block, "body");
    /* the parameter's C name, which an inlined yield renames, and its own,
       which the scope knows it by */
    const char *p0n = block_param_name(c, block, 0), *p0 = p0n ? rename_local(p0n) : NULL;
    int ts = ++g_tmp, ti = ++g_tmp;
    int is_line = sbi == SBI_LINE;
    int is_byte = sbi == SBI_BYTE;
    int is_cp = sbi == SBI_CODEPOINT;
    /* grapheme_clusters and each_grapheme_cluster walk clusters, in their
       own name */
    int graph = sbi == SBI_CLUSTER || (sbi == SBI_CHAR && node_is_grapheme(nt, id));
    const char *nm_ech = graph ? nt_str(nt, id, "written_name") : name;
    if (!nm_ech) nm_ech = name;
    Scope *cs_ech = p0 ? comp_scope_of(c, id) : NULL;
    LocalVar *clv_ech = (p0 && cs_ech) ? scope_local(cs_ech, p0n) : NULL;
    int p0_box_poly_ech = clv_ech && clv_ech->type == TY_POLY;
    /* a parameter the analysis made a shared handle (the line is stored
       where an append reaches it): each line is a fresh String, so it is a
       fresh handle */
    int p0_handle_ech = clv_ech && repr_of_slot(c, clv_ech).handle;
    /* The loop below reads the receiver on every turn -- as its bound, and as
       the string it takes the next character or byte out of -- and the block
       between two turns may allocate. A temporary receiver (`array.join.
       each_char { }`) has no other holder at that point, so the temp is a
       root, the way the array iterators root their hoisted receiver. */
    /* One representation: the iterator answers its receiver, whose handle
       is held ahead of the loop (a block can rebind the variable: an ivar,
       a class variable, a global) and its payload's view answered, which
       is the String itself where it is stored. each_char walks a copy of
       the bytes (sp_strbuf_read_own); each_byte reads the handle's */
    int th_ech = 0;
    Buf hb_ech; memset(&hb_ech, 0, sizeof hb_ech);
    int tr_line = 0, ts_line = 0, tc_line = 0, n_line = 0;
    if (is_line) emit_string_line_operands(c, recv, argc, argv, &tr_line, &ts_line, &tc_line, &n_line, b);
    else {
      emit_str_form_handle(c, recv, &hb_ech);
      th_ech = ++g_tmp;
      buf_puts(b, "({ "); emit_root_ptr(b, "sp_String", th_ech, hb_ech.p, " ");
      if (!recv_never_nil(c, recv)) buf_printf(b, "if (!_t%d) sp_nil_recv(\"%s\"); ", th_ech, nm_ech);
      if (!is_byte && !is_cp) emit_root_cstrf(b, ts, " ", "sp_strbuf_read_own(_t%d)", th_ech);
    }
    free(hb_ech.p);
    /* Save outer variable before loop to restore it afterward */
    int tsv_ech = 0;
    if (p0 && clv_ech) {
      tsv_ech = ++g_tmp;
      Buf sv_ech; memset(&sv_ech, 0, sizeof sv_ech); emit_ctype(c, clv_ech->type, &sv_ech);
      /* (one representation: the slot's own type, whichever face it holds) */
      buf_printf(b, "%s _t%d = lv_%s; ", "__auto_type", tsv_ech, p0); free(sv_ech.p);
    }
    if (is_line) {
      int line = emit_string_line_loop_start(tr_line, ts_line, tc_line, n_line, name, b);
      if (p0) {
        if (p0_box_poly_ech) buf_printf(b, "lv_%s = SP_SEBOX(_t%d); ", p0, line);
        else if (p0_handle_ech) buf_printf(b, "lv_%s = _t%d; ", p0, line);
        else buf_printf(b, "lv_%s = sp_strbuf_read(_t%d); ", p0, line);
      }
    }
    /* each_byte reads the String's current bytes on every turn, as CRuby's
       rb_str_enumerate_bytes does: bytes the block appends are yielded too,
       and emptying the String ends the loop. each_codepoint walks a
       single-byte String (binary, or 7-bit at the call) the same way, and
       any other String's codepoints as they were at the call
       (sp_str_codepoints_walk answers NULL for the byte walk) */
    else if (is_byte || is_cp) {
      int tc = 0;
      char bound[160], elem[160];
      if (is_cp) {
        tc = ++g_tmp;
        emit_root_ptrf(b, "sp_IntArray", tc, " ", "sp_str_codepoints_walk(_t%d)", th_ech);
        snprintf(bound, sizeof bound, "(_t%d ? sp_IntArray_length(_t%d) : (sp_int)sp_str_byte_len(sp_String_cstr(_t%d)))", tc, tc, th_ech);
        snprintf(elem, sizeof elem, "(_t%d ? sp_codepoints_walk_at(_t%d, _t%d) : (sp_int)(unsigned char)sp_String_cstr(_t%d)[_t%d])", tc, tc, ti, th_ech, ti);
      }
      else {
        snprintf(bound, sizeof bound, "(sp_int)sp_str_byte_len(sp_String_cstr(_t%d))", th_ech);
        snprintf(elem, sizeof elem, "(sp_int)(unsigned char)sp_String_cstr(_t%d)[_t%d]", th_ech, ti);
      }
      buf_printf(b, "for (sp_int _t%d = 0; _t%d < %s; _t%d++) { ", ti, ti, bound, ti);
      if (p0) {
        if (p0_box_poly_ech) buf_printf(b, "lv_%s = sp_box_int(%s); ", p0, elem);
        /* (a slot that holds its nil takes the Integer as its oint) */
        else if (clv_ech && slot_is_oint(clv_ech)) buf_printf(b, "lv_%s = sp_oint_of(%s); ", p0, elem);
        else buf_printf(b, "lv_%s = %s; ", p0, elem);
      }
      /* (a block that takes no codepoint still stops at a broken one) */
      else if (is_cp) buf_printf(b, "(void)%s; ", elem);
    }
    else {
      /* walked by byte offset, each turn stepping over one character: taking
         the i-th character counted the string from its start every turn once
         a multibyte character made it not fixed width, quadratic in its length */
      int tn = ++g_tmp;
      if (graph) buf_printf(b, "size_t _t%d = sp_str_gcluster_end(_t%d, sp_str_byte_len(_t%d)); ", tn, ts, ts);
      else buf_printf(b, "size_t _t%d = sp_str_byte_len(_t%d); ", tn, ts);
      buf_printf(b, "for (size_t _t%d = 0; _t%d < _t%d; ) { ", ti, ti, tn);
      if (p0) {
        char step[96];
        snprintf(step, sizeof step, "%s(_t%d, _t%d, &_t%d)",
                 graph ? "sp_str_gcluster_step" : "sp_str_char_step", ts, tn, ti);
        if (p0_box_poly_ech) buf_printf(b, "lv_%s = sp_box_str_new(%s); ", p0, step);
        else if (p0_handle_ech) buf_printf(b, "lv_%s = sp_String_new_shared(%s); ", p0, step);
        else buf_printf(b, "lv_%s = %s; ", p0, step);
      }
      else buf_printf(b, "_t%d += %s(_t%d, _t%d, _t%d); ", ti,
                      graph ? "sp_str_gcluster_width" : "sp_str_char_width", ts, tn, ti);
    }
    emit_iter_loop_stmts(c, body, b, 0);
    if (p0 && tsv_ech > 0) buf_printf(b, " lv_%s = _t%d;", p0, tsv_ech);
    Repr answer = repr_of(c, id);
    if (is_line && answer.kind == RK_BOXED && !native_handle_wanted(c, id)) buf_printf(b, " } _t%d; })", tr_line);
    else if (is_line && native_handle_wanted(c, id)) buf_printf(b, " } sp_poly_as_strbuf(_t%d); })", tr_line);
    else if (is_line) buf_printf(b, " } sp_poly_recv_s(_t%d, \"%s\"); })", tr_line, name);
    else if (native_handle_wanted(c, id)) buf_printf(b, " } _t%d; })", th_ech);
    else buf_printf(b, " } sp_strbuf_read(_t%d); })", th_ech);
    return 1;
  }

  if (emit_or_take_back(c, id, b, emit_scalar_call)) return 1;
  return 0;
}

/* Symbol#encoding (US-ASCII when the name is pure ASCII, UTF-8 otherwise), and equal? / eql? between two Symbols */
int emit_call_symbol_misc_arms(Compiler *c, Buf *b, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  /* Symbol#encoding: US-ASCII when the name is pure ASCII, UTF-8 otherwise */
  if (recv >= 0 && rt == TY_SYMBOL && argc == 0 && sp_streq(name, "encoding")) {
    int te = ++g_tmp;
    buf_printf(b, "({ const char *_t%d = sp_sym_to_s(", te);
    emit_expr(c, recv, b);
    buf_printf(b, "); int _a%d = 1; for (const char *_p%d = _t%d; *_p%d; _p%d++)"
                  " if ((unsigned char)*_p%d >= 0x80) { _a%d = 0; break; }"
                  " sp_box_encoding(_a%d ? sp_encoding_us_ascii() : sp_encoding_utf8()); })",
               te, te, te, te, te, te, te, te);
    return 1;
  }
  if (recv >= 0 && rt == TY_SYMBOL && argc == 1 &&
      (is_eql_or_equal(name)) &&
      repr_as_ty(c, argv[0]) == TY_SYMBOL) {
    buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == (");
    emit_expr(c, argv[0], b); buf_puts(b, "))");
    return 1;
  }
  return 0;
}

/* Invalid and boxed patterns share the runtime check; analysis has already
   settled whether each match is a String or a captures array. */
int emit_op_string_scan_checked(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  TyKind t = repr_as_ty(c, argv[0]);
  if (t == TY_STRING || t == TY_REGEX || t == TY_UNKNOWN) return 0;
  buf_printf(b, "%s(%s, ", repr_as_ty(c, x->id) == TY_POLY_ARRAY ? "sp_scan_boxed_poly" : "sp_scan_boxed", x->rtext);
  emit_boxed(c, argv[0], b);
  buf_puts(b, ")");
  return 1;
}

/* String#scrub { |bytes| ... }: the receiver's valid runs copied through,
   and each invalid sequence (sp_str_scrub_bad) handed to the block, whose
   answer replaces it: a String, converted as CRuby's implicit conversion
   does, and valid UTF-8 (sp_str_scrub_repl). A replacement argument besides
   the block is CRuby's ArgumentError unless it is nil. An ASCII-8BIT
   receiver has no invalid sequence: the walk is skipped, the block never
   runs, and the answer is sp_str_scrub's ASCII-8BIT copy, as in CRuby. */
int emit_op_string_scrub_block(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int block = nt_ref(nt, x->id, "block");
  int pass = block >= 0 && nt_kind(nt, block) == NK_BlockArgumentNode;
  if (block < 0 || (!pass && nt_kind(nt, block) != NK_BlockNode)) return 0;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  int ts = ++g_tmp, tl = ++g_tmp, tp = ++g_tmp, tout = ++g_tmp, tb = ++g_tmp, tn = ++g_tmp, tbin = ++g_tmp;
  /* Evaluate the receiver, argument and & expression before dispatch.
     The receiver check still precedes the argument/block conflict. */
  int tr = 0, ta = 0, proc = 0, owner = 0;
  if (x->rt == TY_POLY) {
    Buf rb = {0}; emit_expr(c, x->recv, &rb);
    tr = ++g_tmp;
    emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, tr, rb.p, "\n");
    free(rb.p);
  } else {
    emit_indent(g_pre, g_indent); emit_root_cstrf(g_pre, ts, "\n", "%s", x->rtext);
  }
  /* An argument or & expression may grow the original receiver or
     rebind its variable. Keep the handle, then read its current bytes. */
  if (!tr) {
    owner = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_String", owner, "\n", "sp_str_fd_owner(_t%d)", ts);
  }
  if (argc == 1 && nt_kind(nt, argv[0]) != NK_NilNode) {
    Buf ab = {0}; emit_boxed(c, argv[0], &ab);
    ta = ++g_tmp;
    emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, ta, ab.p ? ab.p : "sp_box_nil()", "\n");
    free(ab.p);
  }
  if (pass) proc = emit_block_proc_temp(c, block, g_pre);
  if (tr) {
    owner = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptrf(g_pre, "sp_String", owner, "\n", "sp_poly_recv_strbuf(_t%d, \"scrub\")", tr);
    emit_indent(g_pre, g_indent);
    emit_root_cstrf(g_pre, ts, "\n", "sp_strbuf_read(_t%d)", owner);
  } else if (argc || pass) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d) _t%d = sp_strbuf_read(_t%d);\n", owner, ts, owner);
  }
  if (ta) {
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "if (");
    if (proc) buf_printf(g_pre, "_t%d && ", proc);
    buf_printf(g_pre, "!sp_poly_nil_p(_t%d)) sp_raise_cls(\"ArgumentError\", \"both of block and replacement given\");\n", ta);
  }
  emit_indent(g_pre, g_indent);
  if (proc) buf_printf(g_pre, "if (_t%d) ", proc);
  buf_printf(g_pre, "sp_str_coderange_checked(_t%d);\n", ts);
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "int _t%d = sp_str_scrub_copy_only(_t%d)", tbin, ts);
  if (proc) buf_printf(g_pre, " || !_t%d", proc);
  buf_puts(g_pre, ";\n");
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = _t%d ? 0 : (sp_int)sp_str_byte_len(_t%d), _t%d = 0;\n", tl, tbin, ts, tp);
  emit_indent(g_pre, g_indent); emit_root_ptr(g_pre, "sp_String", tout, "sp_String_new(\"\")", "\n");
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "while (_t%d < _t%d) {\n", tp, tl);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_int _t%d, _t%d = sp_str_scrub_bad(_t%d, _t%d, _t%d, &_t%d);\n", tn, tb, ts, tl, tp, tn);
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append_bin(_t%d, sp_str_substr(_t%d, _t%d, _t%d - _t%d));\n", tout, ts, tp, tb, tp);
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "if (_t%d >= _t%d) break;\n", tb, tl);
  Buf vb = {0};
  if (proc) {
    buf_printf(&vb, "sp_penum_call1(_t%d, sp_box_str_new(sp_str_substr(_t%d, _t%d, _t%d)))", proc, ts, tb, tn);
  } else {
    const char *p0 = block_param_name(c, block, 0);
    if (p0) {
      Scope *ps = comp_scope_of(c, block);
      LocalVar *plv = ps ? scope_local(ps, p0) : NULL;
      int box = plv && plv->type == TY_POLY;
      /* a parameter held as a shared handle takes a fresh
         String of the match */
      int hnd = !box && plv && repr_of_slot(c, plv).handle;
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "lv_%s = %ssp_str_substr(_t%d, _t%d, _t%d)%s;\n",
                 rename_local(p0), box ? "sp_box_str_new(" : hnd ? "sp_strface_h_bytes(" : "", ts, tb, tn,
                 (box || hnd) ? ")" : "");
    }
    int save = g_indent; g_indent++;
    IterStep st; emit_iter_step_open(c, block, 1, g_indent, &st);
    emit_iter_step_tail(c, &st, &vb);
    g_indent = save;
  }
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "sp_String_append_bin(_t%d, sp_scrub_yielded(_t%d, _t%d, _t%d, %s));\n",
             tout, owner, ts, tl, vb.p ? vb.p : "sp_box_nil()");
  free(vb.p);
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "_t%d = _t%d + _t%d;\n", tp, tb, tn);
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  buf_printf(b, "(_t%d ? sp_str_scrub(_t%d, ", tbin, ts);
  if (proc && ta) buf_printf(b, "sp_poly_arg_str_chk_nil(_t%d)", ta);
  else buf_puts(b, "0");
  buf_printf(b, ") : _t%d->data)", tout);
  return 1;
}

/* An unbound prepend operand can emit a prelude of its own. Capture each
   operand and its prelude together before concatenating their values. */
static void emit_string_prepend_ordered(Compiler *c, int recv_tmp, int argc,
                                        const int *argv, Buf *b) {
  int *temps = sp_xmalloc(sizeof(int) * argc);
  buf_printf(b, " SP_GC_ROOT(_t%d);", recv_tmp);
  for (int j = 0; j < argc; j++) {
    Buf arg = {0};
    Buf *pre = g_pre;
    g_pre = b;
    emit_str_expr(c, argv[j], &arg);
    g_pre = pre;
    temps[j] = ++g_tmp;
    buf_printf(b, " const char *_t%d = %s; SP_GC_ROOT(_t%d);",
               temps[j], arg.p, temps[j]);
    free(arg.p);
  }
  int result = ++g_tmp;
  buf_printf(b, " const char *_t%d = ", result);
  for (int j = 0; j < argc; j++) buf_puts(b, j ? "sp_str_concat(" : "sp_str_prepend_concat(");
  buf_printf(b, "_t%d", temps[0]);
  for (int j = 1; j < argc; j++) buf_printf(b, ", _t%d)", temps[j]);
  buf_printf(b, ", sp_String_cstr(_t%d)); sp_String_set_bin%s(_t%d, _t%d);",
             recv_tmp, prepend_enc(c), recv_tmp, result);
  free(temps);
}

int emit_string_handle_append(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, const int *argv) {
  /* The zero-argument row still checks frozen state and answers self,
     including when an outer call has held the receiver as a handle. */
  if (argc == 0 && is_string_append_or_prepend(name) &&
      bop_answers_self(TY_STRING, name, argc, 0) == BOPF_SELF) {
    Buf ref; memset(&ref, 0, sizeof ref);
    if (strbuf_recv_handle(c, id, nt_paren_single(c->nt, recv), &ref)) {
      int t = ++g_tmp;
      buf_printf(b, "({ sp_String *_t%d = %s; if (sp_String_is_frozen(_t%d)) "
                    "sp_raise_frozen_str(sp_String_cstr(_t%d)); ", t, ref.p, t, t);
      free(ref.p);
      if (native_handle_wanted(c, id)) buf_printf(b, "_t%d; })", t);
      else buf_printf(b, "sp_strbuf_read(_t%d); })", t);
      return 1;
    }
  }
  if (is_string_append_or_prepend(name) && argc >= 1) {
    /* a STRBUF-promoted local (repeated `<<`) appends in place: the read
       form sp_String_cstr(lv) is not an lvalue, so the generic write-back
       below would emit an invalid assignment (#2020). prepend replaces the
       buffer with args-then-contents, keeping the handle stable (#3227). */
    { Buf sref0; memset(&sref0, 0, sizeof sref0);
      int sr = nt_paren_single(c->nt, recv);
      /* or a route over a handle (`(+s) << x`), which
         appends to the String it hands on */
      int hr0 = strbuf_recv_handle(c, id, sr, &sref0);
      if (hr0) {
        int tb2 = ++g_tmp;
        buf_printf(b, "({ sp_String *_t%d = ", tb2);
        buf_puts(b, sref0.p);
        free(sref0.p);
        buf_puts(b, ";");
        /* (prepend builds its text with sp_str_concat, which allocates) */
        emit_route_recv_root(c, hr0, tb2, argc, is_append_concat(name) ? argv : NULL, TY_STRING, b);
        if (!is_append_concat(name)) {
          int ordered = 0;
          for (int j = 0; j < argc && argc > 1; j++)
            if (!subtree_is_pure_read(c, argv[j])) ordered = 1;
          if (ordered) emit_string_prepend_ordered(c, tb2, argc, argv, b);
          else {
            int tp3 = ++g_tmp;
            buf_printf(b, " const char *_t%d = ", tp3);
            for (int j = 0; j < argc; j++) buf_puts(b, j ? "sp_str_concat(" : "sp_str_prepend_concat(");
            emit_str_expr(c, argv[0], b);
            for (int j = 1; j < argc; j++) { buf_puts(b, ", "); emit_str_expr(c, argv[j], b); buf_puts(b, ")"); }
            buf_printf(b, ", sp_String_cstr(_t%d)); sp_String_set_bin%s(_t%d, _t%d);", tb2, prepend_enc(c), tb2, tp3);
          }
        }
        else if (is_concat_name(name) && argc >= 2) {
          /* Value position takes the same argument snapshots as a
             statement before an alias of the receiver can grow. */
          char ref[48];
          snprintf(ref, sizeof ref, "_t%d", tb2);
          emit_str_concat_handle(c, ref, argc, argv, b, 0);
        }
        else {
          for (int j = 0; j < argc; j++) {
            { char rt[48], rf[24]; Buf ab; memset(&ab, 0, sizeof ab);
              snprintf(rt, sizeof rt, "sp_String_cstr(_t%d)", tb2); snprintf(rf, sizeof rf, "_t%d", tb2);
              if (argc == 1) emit_str_append_arg_immediate(c, argv[j], rt, &ab);
              else emit_str_append_arg(c, argv[j], rt, &ab);
              buf_puts(b, " "); emit_str_append_text(c, argv[j], b, rf, ab.p ? ab.p : "sp_str_empty"); free(ab.p); }
            buf_puts(b, ";");
          }
        }
        /* an append marked to hand out the handle (`r = obj.buf << x`)
           answers the receiver itself; otherwise its String read */
        if (native_handle_wanted(c, id)) buf_printf(b, " _t%d; })", tb2);
        else buf_printf(b, " sp_strbuf_read(_t%d); })", tb2);
        return 1;
      }
    }
  }
  return 0;
}

int emit_op_poly_case_options(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int recv = x->recv;
  const char *name = x->name;
  const NodeTable *nt = c->nt;
  /* upcase / downcase / capitalize / swapcase given options, on a boxed
     String or Symbol: the arms below map it as they do with none, and the
     options are checked as on a typed receiver (emit_case_opts_guard) -- a
     literal :ascii alone picks the ASCII mapping and needs no check. With no
     arm the call raised NoMethodError naming String. A splat's options,
     known only at run time, are gathered into one list and checked as
     the other operands are (`x.public_send(:upcase, *opts)`). */
  if (!user_defines_or_reads(c, name)) {
    int spread = nt_argv_has_splat(nt, argv, argc);
    int plain_args = !nt_argv_has(nt, argv, argc, NT_ARG_KEYWORDS | NT_ARG_BLOCK);
    if (plain_args) {
      const char *sfx = case_map_suffix(c, argc, argv);
      int tv = ++g_tmp;
      buf_puts(b, "({ ");
      tv = hold_operand(c, recv, TY_POLY, 0, tv, 1, " ", b);
      int turkic_rt = 0;
      if (!*sfx) {
        int literals = 1;
        for (int i = 0; i < argc; i++)
          if (nt_kind(nt, argv[i]) != NK_SymbolNode) literals = 0;
        int *ta = sp_xcalloc((size_t)argc + 1, sizeof *ta);
        /* the operand list the two checks read: the held operands, or the
           splat's gathered list */
        Buf ol; memset(&ol, 0, sizeof ol);
        if (spread) {
          int tl = ++g_tmp;
          emit_gather_call_args(c, argv, argc, tl, b);
          buf_printf(&ol, "_t%d->len, _t%d->data", tl, tl);
        }
        else if (!literals) {
          int first = g_tmp + 1;
          g_tmp += argc;
          for (int i = 0; i < argc; i++) ta[i] = hold_operand(c, argv[i], TY_POLY, 1, first + i, 1, " ", b);
          buf_printf(&ol, "%d, (sp_RbVal[]){", argc);
          for (int i = 0; i < argc; i++) buf_printf(&ol, "%s_t%d", i ? ", " : "", ta[i]);
          buf_puts(&ol, "}");
        }
        else {
          buf_printf(&ol, "%d, (sp_RbVal[]){", argc);
          for (int i = 0; i < argc; i++) { if (i) buf_puts(&ol, ", "); emit_boxed(c, argv[i], &ol); }
          buf_puts(&ol, "}");
        }
        if (!literals) {
          turkic_rt = 1;
          buf_printf(b, "sp_case_opts_is_turkic(%s) ? sp_poly_case_conv(_t%d, _t%d.tag == SP_TAG_SYM ? sp_str_%s_turkic_sym : sp_str_%s_turkic, \"%s\") : ({ ",
                     ol.p, tv, tv, name, name, name);
        }
        buf_printf(b, "if (sp_rbval_is_string(_t%d) || _t%d.tag == SP_TAG_SYM) "
                      "sp_case_opts_check(%s, %s, _t%d); ", tv, tv, ol.p, x->op->arg, tv);
        free(ol.p);
        free(ta);
      }
      if (sp_streq(sfx, "_turkic")) buf_printf(b, "sp_poly_case_conv(_t%d, _t%d.tag == SP_TAG_SYM ? sp_str_%s_turkic_sym : sp_str_%s_turkic, \"%s\"); })", tv, tv, name, name, name);
      else buf_printf(b, "sp_poly_case_conv(_t%d, sp_str_%s%s, \"%s\")%s; })", tv, name, sfx, name, turkic_rt ? "; })" : "");
      return 1;
    }
  }
  return 0;
}

static int str_mut_open(Compiler *c, const BopCtx *x, int *nilchk, Buf *b);
static void str_mut_nil_check(const BopCtx *x, int t, int nilchk, Buf *b);

/* Boxed slice! arguments select the same overloads as typed arguments.
   The receiver's handle is taken first (str_mut_open, which roots it while
   the operand can rebind its slot), as the row takes it, then the argument
   is evaluated once and rooted -- or read where it ran first -- and each
   arm is the row over that handle (x->t0 its temp, which tells the row it
   is an arm). With a second argument (`slice!(x, n)`, two) only a Regexp
   and an Integer take one: any other value goes to the Integer arm, which
   raises TypeError as CRuby does. */
static int emit_string_slice_poly(Compiler *c, const BopCtx *x, int arg, int two, Buf *b) {
  if (repr_of(c, arg).kind != RK_BOXED) return 0;
  int id = x->id, chk, th = str_mut_open(c, x, &chk, b);
  char rt[32];
  snprintf(rt, sizeof rt, "_t%d", th);
  BopCtx arm = *x;
  arm.rtext = rt; arm.t0 = th;
  int ta = ++g_tmp, tr = ++g_tmp;
  buf_printf(b, " ({ sp_RbVal _t%d = ", ta); emit_boxed(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); const char *_t%d; ",
             ta, tr);
  int bind;
  ViewMark v;
  /* the second argument runs before either form reads the first */
  ViewMark second = view_mark();
  if (two) {
    int argc;
    const int *argv = call_args(c->nt, id, &argc);
    if (!arg_ran_first(argv[1], 0)) {
      /* held as what it is, an Integer or a box (the row converts it) */
      Repr r1 = repr_of(c, argv[1]);
      int bx = r1.kind == RK_BOXED || r1.as_ty != TY_INT || r1.kind == RK_OPT || r1.may_nil;
      int t2 = hold_operand(c, argv[1], bx ? TY_POLY : TY_INT, bx, ++g_tmp, 1, " ", b);
      view_bind_typed_temp(c, argv[1], t2, bx ? TY_POLY : TY_INT);
    }
  }
  /* a nil receiver raises once the arguments ran, before the form is picked */
  str_mut_nil_check(x, th, chk, b);
  buf_puts(b, " ");
  if (!two) {
    buf_printf(b, "if (sp_rbval_is_string(_t%d)) { _t%d = ", ta, tr);
    v = bind_boxed_index_arm(c, arg, ta, TY_STRING);
    emit_op_string_slice(c, &arm, b);
    view_unwind(v);
    buf_puts(b, "; }\nelse ");
  }
  buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_REGEX) { _t%d = ", ta, ta, tr);
  v = bind_boxed_index_arm(c, arg, ta, TY_REGEX);
  emit_op_string_slice(c, &arm, b);
  view_unwind(v);
  if (!two) {
    buf_printf(b, "; }\nelse if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_RANGE) { _t%d = ", ta, ta, tr);
    v = bind_boxed_index_arm(c, arg, ta, TY_RANGE);
    emit_op_string_slice(c, &arm, b);
    view_unwind(v);
  }
  /* the Integer form takes the box, converted after its frozen check */
  buf_printf(b, "; }\nelse { _t%d = ", tr);
  bind = view_bind_temp(arg, ta);
  emit_op_string_slice(c, &arm, b);
  view_unbind(bind);
  buf_printf(b, "; } _t%d; }); })", tr);
  view_unwind(second);
  return 1;
}

/* Is node n's value a String no other name can hold: an interpolation, a
   copy of a frozen literal (`+"abc"`, BOPF_SELF_CLASS), or a builtin String
   method that answers a String of its own (no SELF-like flag on its row,
   the String family's BSH_PURE share)? A mutator's change of it is seen by
   nobody.

   A yield receiver (a per-call-site-inlined builtin call on it, kilau
   K-035) answers the SAME question about the expression this specific
   site's block actually tails in -- the inlined copy substitutes that
   expression for `yield` one-for-one, so its freshness is the question's
   answer too, not a reason to decline outright the way every OTHER name
   in this file's dispatch treats a yield receiver (falling through to the
   unresolved-call gate). yield_answering_block finds that block. */
int str_fresh_value(Compiler *c, int n) {
  const NodeTable *nt = c->nt;
  switch (vp_one(nt, n, VPS_NONE | VP_PARENS_ONLY, &n)) {
  case VP1_NODE: break;
  case VP1_NIL: return 0;
  case VP1_MANY: return 0;
  }
  if (nt_kind(nt, n) == NK_InterpolatedStringNode) return 1;
  if (nt_kind(nt, n) == NK_YieldNode) {
    TyKind next; int carried;
    int blk = yield_answering_block(c, &next, &carried);
    int body = blk >= 0 ? nt_ref(nt, blk, "body") : -1, bn = 0;
    const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
    /* (a `next v` answers v, whatever the tail is) */
    if (bn <= 0 || next != TY_UNKNOWN) return 0;
    int tail = bb[bn - 1];
    return nt_kind(nt, tail) == NK_YieldNode ? 0 : str_fresh_value(c, tail);
  }
  if (nt_kind(nt, n) != NK_CallNode || nt_ref(nt, n, "block") >= 0 || repr_as_ty(c, n) != TY_STRING) return 0;
  int r = nt_ref(nt, n, "receiver");
  const char *nm = nt_str(nt, n, "name");
  if (r < 0 || !nm || repr_as_ty(c, r) != TY_STRING || comp_builtin_kind_reopen_mi(c, n, TY_STRING, nm) >= 0)
    return 0;
  int self = bop_answers_self(TY_STRING, nm, call_plain_argc(c, n), 0);
  if (self & BOPF_SELF_CLASS) {
    switch (vp_one(nt, r, VPS_NONE | VP_PARENS_ONLY, &r)) {
    case VP1_NODE: return nt_kind(nt, r) == NK_StringNode;
    case VP1_NIL: return 0;
    case VP1_MANY: return 0;
    }
  }
  return (self == 0 || self == BOPF_COPY_CLASS) && !str_self_call(nt, n) && bop_share(TY_STRING, nm) == BSH_PURE;
}

/* String#dedup is -@, and sp_str_uminus_val raises under -@: a nil
   receiver raises under dedup (#9347). The receiver the nil fact says is
   never nil keeps the plain call. */
void emit_string_lines_array(Compiler *c, int recv, int argc, const int *argv, Buf *b) {
  int tr, ts, tc, n;
  emit_string_line_operands(c, recv, argc, argv, &tr, &ts, &tc, &n, b);
  buf_printf(b, "sp_poly_string_lines(_t%d, _t%d, _t%d, _t%d, \"lines\"); })", tr, ts, tc, n);
}

/* Keep the receiver in its box across argument evaluation and #to_str. */
void emit_string_casecmp(Compiler *c, int recv, int arg, int predicate, Buf *b) {
  buf_puts(b, "({ ");
  int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
  int ta = hold_operand(c, arg, TY_POLY, 1, ++g_tmp, 1, " ", b);
  buf_printf(b, "sp_poly_casecmp(_t%d, _t%d, %d); })", tr, ta, predicate);
}

int emit_op_string_casecmp(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (x->rtext || argc != 1 || nt_kind(c->nt, argv[0]) == NK_SplatNode) return 0;
  emit_string_casecmp(c, x->recv, argv[0], is_casecmp_predicate(x->name), b);
  return 1;
}

int emit_op_string_lines(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  if (x->rtext || !string_line_args(c, argc, argv)) return 0;
  emit_string_lines_array(c, x->recv, argc, argv, b);
  return 1;
}

int emit_op_string_dedup(Compiler *c, const BopCtx *x, Buf *b) {
  int named = !recv_never_nil(c, x->recv);
  buf_printf(b, "sp_str_uminus_val(%s", named ? "sp_nil_recv_named(" : "");
  if (x->rtext) buf_puts(b, x->rtext);
  else emit_expr(c, x->recv, b);
  buf_printf(b, "%s)", named ? ", \"dedup\")" : "");
  return 1;
}

/* ---- String#[]=, #insert, #clear, #slice! and #bytesplice (stage 7) ----
   A String slot holds the String's handle, so these rows change the String
   where it lives: the receiver's handle is taken once, before the arguments
   run (CRuby evaluates the receiver first), and its bytes are spliced in
   place (sp_String_splice_chars, sp_String_splice_bytes: the tail moves),
   which every name holding the String sees: a variable, an ivar, self in
   a reopened String, an element, a call's answer, the temp a `&.` tested,
   the String a bang on a held chain answers. A String no name holds (a
   call's fresh answer) is changed in a handle of its own, which nobody else
   reads.

   Every operand runs once, in Ruby's order -- the receiver, then the
   arguments left to right -- before any check the method makes (StrMutOp);
   the checks and conversions then come in the order CRuby makes them,
   reading the held operands. */

/* Opens `({ sp_String *_t<t> = <the receiver's handle>;` and answers t. A
   slot hands over its own handle (strbuf_recv_handle: a variable's, a
   captured cell's, a route's over one); any other receiver is the handle
   of its value (sp_strface_h_bytes finds the String a payload view belongs to),
   rooted while the arguments allocate -- a slot's too when an argument can
   run code. *nilchk says whether the handle can be nil, for
   str_mut_nil_check once the arguments ran. */
static int str_mut_open(Compiler *c, const BopCtx *x, int *nilchk, Buf *b) {
  int t = ++g_tmp;
  Buf hb = {0};
  int hr = x->rtext ? 0 : strbuf_recv_handle(c, x->id, x->recv, &hb);
  buf_printf(b, "({ sp_String *_t%d = ", t);
  if (x->rtext) buf_printf(b, x->t0 ? "%s" : "sp_strface_h_bytes(%s)", x->rtext);
  else if (hr) buf_puts(b, hb.p ? hb.p : "NULL");
  else emit_strbuf_handle_of(c, x->recv, b);
  buf_puts(b, ";");
  free(hb.p);
  /* (an argument that runs code can rebind the slot, `@s.insert(m, v)`
     with m setting @s, and the row changes the String it took) */
  int argc, runs = 0;
  const int *argv = call_args(c->nt, x->id, &argc);
  for (int i = 0; i < argc && !runs; i++) runs = subtree_has_side_effect(c, argv[i]);
  if (hr != 1 || runs) buf_printf(b, " SP_GC_ROOT(_t%d);", t);
  *nilchk = !hr && repr_of(c, x->recv).may_nil;
  return t;
}

/* A nil receiver raises NoMethodError for the row's name, after the
   arguments ran, as CRuby dispatches */
static void str_mut_nil_check(const BopCtx *x, int t, int nilchk, Buf *b) {
  if (nilchk) buf_printf(b, " if (SP_UNLIKELY(!_t%d)) sp_nil_recv_raise(\"%s\");", t, x->op->name);
}

/* `_t<t>`'s bytes, the String the row reads */
static void str_mut_bytes(Buf *b, int t) { buf_printf(b, "sp_String_cstr(_t%d)", t); }

/* What insert and clear answer, the receiver: the handle where the call's
   value is kept as one, else its bytes, the payload view every face macro
   finds the handle of */
static void str_mut_self_answer(Compiler *c, const BopCtx *x, int t, Buf *b) {
  if (native_handle_wanted(c, x->id)) buf_printf(b, " _t%d; })", t);
  else buf_printf(b, " sp_strbuf_read(_t%d); })", t);
}

/* An operand of these rows. One that can run code, or read what a later
   operand can change, is held in _t<t> by hold_operand -- a String as its
   handle, its bytes taken where they are used; a boxed value, or an index
   that is not an Integer, boxed -- and an operand held typed is bound to
   its temp (view_bind), so the emitters below read the temp where they
   convert it. t < 0 for an operand read where it is used: a literal, one
   the call's operand order already ran, a pure read no later operand can
   change. */
typedef struct { int node, t, boxed; } StrMutOp;

static int str_mut_inert(Compiler *c, int n, int later_effects) {
  switch (nt_kind(c->nt, n)) {
  case NK_StringNode: case NK_IntegerNode: case NK_FloatNode: case NK_NilNode: case NK_SymbolNode:
  case NK_TrueNode: case NK_FalseNode: case NK_RegularExpressionNode:
  case NK_SplatNode:   /* insert's `*r`, read where the splice takes it (emit_str_insert_text) */
    return 1;
  default:
    return arg_ran_first(n, 0) || (!later_effects && subtree_is_pure_read(c, n));
  }
}

/* Holds argv[i] into *o. As an index (as_index), an Integer stays an
   sp_int and any other value is held boxed, for the conversion CRuby's
   NUM2LONG makes (str_mut_index); otherwise the operand is held as what it
   is. A pure read is left where it is used unless a later operand can
   change what it reads, or, with `changed`, code runs between its turn and
   its use anyway (a conversion of an operand ahead of it). */
static void str_mut_hold_as(Compiler *c, int id, const int *argv, int argc, int i, int as_index, int changed,
                            StrMutOp *o, Buf *b) {
  int n = argv[i], later = changed;
  if (!later) {
    if (op_order_visited(c, id)) {
      const OpSlot *os = op_slot_of(c, id, n);
      later = os && os->at == OPA_HOLD;
    }
    else {
      for (int j = i + 1; j < argc && !later; j++) later |= subtree_has_side_effect(c, argv[j]);
    }
  }
  Repr r = repr_of(c, n);
  TyKind ty = r.as_ty;
  int boxed = r.kind == RK_BOXED || ty == TY_POLY || ty == TY_NIL || ty == TY_VOID || ty == TY_UNKNOWN ||
              yield_site_type(c, n) == TY_POLY;
  if (as_index && !(ty == TY_INT && r.kind != RK_OPT && !r.may_nil)) boxed = 1;
  o->node = n; o->t = -1; o->boxed = boxed;
  if (str_mut_inert(c, n, later)) return;
  buf_puts(b, " ");
  o->t = hold_operand(c, n, boxed ? TY_POLY : ty, boxed, ++g_tmp, 1, "", b);
  if (!boxed) view_bind_temp(n, o->t);
}
static void str_mut_hold(Compiler *c, int id, const int *argv, int argc, int i, int as_index, StrMutOp *o, Buf *b) {
  str_mut_hold_as(c, id, argv, argc, i, as_index, 0, o, b);
}

/* The sp_int index operand o reads as: an Integer as it is; any other
   value through CRuby's implicit conversion (sp_poly_arg_int_chk: a Float
   truncated, a #to_int, and nil, a String or a Range CRuby's TypeError) */
static void str_mut_index(Compiler *c, const StrMutOp *o, Buf *b) {
  if (o->t >= 0 && o->boxed) buf_printf(b, "sp_poly_arg_int_chk(_t%d)", o->t);
  else if (!o->boxed) emit_int_expr(c, o->node, b);
  else { buf_puts(b, "sp_poly_arg_int_chk("); emit_boxed(c, o->node, b); buf_puts(b, ")"); }
}

/* o's value boxed */
static void str_mut_boxed(Compiler *c, const StrMutOp *o, Buf *b) {
  if (o->t >= 0 && o->boxed) buf_printf(b, "_t%d", o->t);
  else emit_boxed(c, o->node, b);
}

/* Converts value operand o to the bytes the splice takes, into a rooted
   `_s<n>`, and answers n: a String as it is, an object by its #to_str, and
   any other value raises CRuby's TypeError (sp_str_aset_rep, where the
   String-slot conversion would splice in a Class's or an Encoding's to_s).
   The caller places it where CRuby converts the value. */
static int str_mut_convert(Compiler *c, const StrMutOp *o, int recv, Buf *b) {
  int ts = ++g_tmp;
  /* (an object's #to_str renders here, inline, rooted as _s<ts>: collected
     into the call's conversion hold (conv_hold_begin), it was declared in
     front of the row, ahead of the hold of the operand it reads) */
  ConvHold *hold0 = g_conv.hold;
  g_conv.hold = NULL;
  if (recv >= 0) {
    if (!o->boxed && ty_is_object(repr_as_ty(c, o->node)))
      buf_printf(b, " int _one%d = sp_str_aset_single_byte(_t%d);", ts, recv);
    else
      buf_printf(b, " int _one%d = 0;", ts);
  }
  buf_printf(b, " const char *_s%d = ", ts);
  /* (insert's `*r` takes out its one element, whatever the splat reads as) */
  if (o->boxed && nt_kind(c->nt, o->node) != NK_SplatNode) {
    if (recv >= 0) buf_printf(b, "sp_str_aset_rep_at(_t%d, ", recv);
    else buf_puts(b, "sp_str_aset_rep(");
    str_mut_boxed(c, o, b);
    if (recv >= 0) buf_printf(b, ", &_one%d", ts);
    buf_puts(b, ")");
  }
  else emit_str_insert_text(c, o->node, b);
  buf_printf(b, "; SP_GC_ROOT_STR(_s%d);", ts);
  g_conv.hold = hold0;
  return ts;
}

/* The value of `x[k] = v`: the right-hand object itself, whatever the
   method did with it, read from its hold in the representation the call's
   value is kept in */
static void str_mut_value_answer(Compiler *c, const BopCtx *x, const StrMutOp *o, Buf *b) {
  Repr w = repr_of(c, x->id);
  int wbox = w.kind == RK_BOXED || w.as_ty == TY_POLY;
  buf_puts(b, " ");
  if (o->t >= 0 && o->boxed) {
    char tn[24];
    snprintf(tn, sizeof tn, "_t%d", o->t);
    if (wbox || ty_is_unknown_or_void(w.as_ty)) buf_puts(b, tn);
    else emit_unbox_text(c, w.as_ty, tn, b);
  }
  else if (wbox) emit_boxed(c, o->node, b);
  else if (w.handle) emit_strbuf_handle_of(c, o->node, b);
  else emit_expr(c, o->node, b);
  buf_puts(b, "; })");
}

/* `splice`, a call that changes `_t<t>` where it lives
   (sp_String_splice_chars or sp_String_splice_match): it raises its
   IndexError first and FrozenError after it, the order CRuby checks them in
   for []= and insert, and leaves the String in the encoding the
   compatibility rule picked (an ASCII-only binary receiver takes a UTF-8
   value's) */
static void str_mut_set(Buf *b, const char *splice) {
  buf_printf(b, " %s;", splice);
}

/* The forms of `[]=`, which CRuby picks by the key's class: an Integer
   index, a Range, a Regexp, a String, and with three operands a Regexp's
   group or a start and a length. Any other key (a Float, nil, a boxed one)
   picks its form at run time, by its class (sp_str_aset_box_key), and so
   does a boxed first of three (sp_str_aset_box_key3). */
enum { SA_INDEX, SA_RANGE, SA_RE, SA_STR, SA_BOX, SA_RE_N, SA_SPAN, SA_BOX_N };

/* The pattern text of a Regexp key: a literal's compiled pattern, or the
   held value's */
static void str_mut_pattern(Compiler *c, int re, int key, Buf *b) {
  if (re >= 0) buf_printf(b, "%s", re_pat_name(re));
  else emit_expr(c, key, b);
}

int emit_op_string_aset(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int re = re_lit_index(c, argv[0]);
  Repr r0 = repr_of(c, argv[0]);
  TyKind k0 = r0.kind == RK_BOXED ? TY_POLY : repr_as_ty(c, argv[0]);
  int rx = re >= 0 || k0 == TY_REGEX;
  int form = argc == 3 ? (rx ? SA_RE_N : k0 == TY_POLY ? SA_BOX_N : SA_SPAN)
           : rx ? SA_RE : k0 == TY_RANGE ? SA_RANGE : k0 == TY_STRING ? SA_STR
           : k0 == TY_INT && r0.kind != RK_OPT && !r0.may_nil ? SA_INDEX : SA_BOX;
  int chk, t = str_mut_open(c, x, &chk, b), mark = g_argov.n;
  StrMutOp k[2], v;
  for (int i = 0; i < argc - 1; i++)
    str_mut_hold_as(c, x->id, argv, argc, i, i == 1 || form == SA_INDEX || form == SA_SPAN || form == SA_BOX || form == SA_BOX_N,
                    i == 0 && form == SA_RE_N && re < 0, &k[i], b);
  str_mut_hold(c, x->id, argv, argc, argc - 1, 0, &v, b);
  str_mut_nil_check(x, t, chk, b);
  Buf sp = {0}, cs = {0};
  str_mut_bytes(&cs, t);
  int tn = ++g_tmp, ts;
  switch (form) {
  case SA_BOX:
    /* the key's class picks the form, each checked in CRuby's order */
    buf_printf(b, " (void)sp_str_aset_box_key(_t%d, ", t);
    str_mut_boxed(c, &k[0], b); buf_puts(b, ", "); str_mut_boxed(c, &v, b);
    buf_puts(b, ");");
    break;
  case SA_BOX_N:
    buf_printf(b, " (void)sp_str_aset_box_key3(_t%d, ", t);
    str_mut_boxed(c, &k[0], b); buf_puts(b, ", "); str_mut_boxed(c, &k[1], b);
    buf_puts(b, ", "); str_mut_boxed(c, &v, b);
    buf_puts(b, ");");
    break;
  case SA_INDEX:
    /* s[i] = v: the character at i (-len..len, len appends); the value is
       converted before the index is checked */
    buf_printf(b, " sp_int _t%d = ", tn); str_mut_index(c, &k[0], b); buf_puts(b, ";");
    ts = str_mut_convert(c, &v, t, b);
    buf_printf(&sp, "sp_String_splice_chars(_t%d, _t%d, 1, _s%d, _one%d, 0)", t, tn, ts, ts);
    break;
  case SA_RANGE:
    /* s[range] = v: the range's character span (a negative length inserts);
       a beginless bound is 0 and an endless one the last index. A start
       outside the String is CRuby's RangeError, naming the Range, ahead of
       the value's conversion */
    buf_printf(b, " sp_Range _r%d = ", tn); emit_expr(c, argv[0], b);
    buf_printf(b, "; sp_int _a%d, _n%d; sp_str_aset_range_span(_r%d, (sp_int)sp_str_length(%s), &_a%d, &_n%d);",
               tn, tn, tn, cs.p, tn, tn);
    ts = str_mut_convert(c, &v, t, b);
    buf_printf(&sp, "sp_String_splice_chars(_t%d, _a%d, _n%d, _s%d, _one%d, 0)", t, tn, tn, ts, ts);
    break;
  case SA_RE:
  case SA_RE_N:
    /* s[/re/] = v and s[/re/, n] = v: group n (0, the match) of the first
       match, its span found and checked as CRuby checks it (sp_re_nth_span)
       before v is converted */
    if (form == SA_RE_N) { buf_printf(b, " sp_int _t%d = ", tn); str_mut_index(c, &k[1], b); buf_puts(b, ";"); }
    buf_printf(b, " sp_int _b%d, _e%d; sp_re_nth_span(", tn, tn);
    str_mut_pattern(c, re, argv[0], b);
    buf_printf(b, ", %s, ", cs.p);
    if (form == SA_RE_N) buf_printf(b, "_t%d", tn); else buf_puts(b, "0");
    buf_printf(b, ", &_b%d, &_e%d);", tn, tn);
    ts = str_mut_convert(c, &v, -1, b);
    buf_printf(&sp, "sp_String_splice_match(_t%d, _b%d, _e%d - _b%d, _s%d)", t, tn, tn, tn, ts);
    break;
  case SA_STR:
    /* s["sub"] = v: the first occurrence; none raises IndexError, before v
       is converted */
    buf_printf(b, " const char *_k%d = ", tn); emit_str_expr(c, argv[0], b);
    buf_printf(b, "; SP_GC_ROOT_STR(_k%d);", tn);
    buf_printf(b, " sp_oint _a%d = sp_str_index_opt(%s, _k%d);"
                  " if (_a%d.nil) sp_raise_cls(\"IndexError\", \"string not matched\");", tn, cs.p, tn, tn);
    buf_printf(b, " sp_int _n%d = (sp_int)sp_str_length(_k%d);", tn, tn);
    ts = str_mut_convert(c, &v, t, b);
    buf_printf(&sp, "sp_String_splice_chars(_t%d, _a%d.v, _n%d, _s%d, _one%d, 0)", t, tn, tn, ts, ts);
    break;
  default:
    /* s[start, len] = v: the start and the length are converted, and a
       negative length raises, before the value is (rb_str_update) */
    buf_printf(b, " sp_int _t%d = ", tn); str_mut_index(c, &k[0], b);
    buf_printf(b, "; sp_int _l%d = ", tn); str_mut_index(c, &k[1], b); buf_puts(b, ";");
    buf_printf(b, " if (_l%d < 0) sp_raise_cls(\"IndexError\", sp_sprintf(\"negative length %%lld\", (long long)_l%d));", tn, tn);
    ts = str_mut_convert(c, &v, t, b);
    buf_printf(&sp, "sp_String_splice_chars(_t%d, _t%d, _l%d, _s%d, _one%d, 0)", t, tn, tn, ts, ts);
    break;
  }
  if (sp.p) str_mut_set(b, sp.p);
  str_mut_value_answer(c, x, &v, b);
  view_unbind(mark);
  free(sp.p); free(cs.p);
  return 1;
}

int emit_op_string_insert(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  int chk, t = str_mut_open(c, x, &chk, b), mark = g_argov.n;
  StrMutOp a, v;
  str_mut_hold(c, x->id, argv, argc, 0, 1, &a, b);
  str_mut_hold(c, x->id, argv, argc, 1, 0, &v, b);
  str_mut_nil_check(x, t, chk, b);
  /* the index converts first (a Float truncated toward zero, anything but
     an Integer CRuby's TypeError), then the value */
  int ti = ++g_tmp;
  buf_printf(b, " sp_int _t%d = ", ti); str_mut_index(c, &a, b); buf_puts(b, ";");
  int ts = str_mut_convert(c, &v, -1, b);
  /* insert(i, x): x spliced in at i; -1 appends, and any other negative i
     counts from the end and inserts after that character (i + 1); an index
     past the ends raises IndexError */
  Buf sp; memset(&sp, 0, sizeof sp);
  buf_printf(&sp, "sp_String_splice_chars(_t%d, _t%d == -1 ? (sp_int)sp_str_length(sp_String_cstr(_t%d)) :"
                  " _t%d < 0 ? _t%d + 1 : _t%d, 0, _s%d, 0, 0)", t, ti, t, ti, ti, ti, ts);
  str_mut_set(b, sp.p);
  str_mut_self_answer(c, x, t, b);
  view_unbind(mark);
  free(sp.p);
  return 1;
}

/* bytesplice(start, len, str[, str_start, str_len]) and (range, str[,
   str_range]): the receiver's handle is taken before the arguments run,
   every argument runs (str_mut_hold_as) before any converts, a nil receiver
   then raises NoMethodError, and the arguments convert as
   emit_bytesplice_in_place orders them, reading what the holds kept. The
   bytes are spliced in place (sp_String_splice_bytes): its span checks
   and the encoding check first, then FrozenError, as CRuby's
   str_check_beg_len and str_modify_keep_cr come. Answers the receiver; a
   call shape bytesplice_form_ok does not take is left to the other
   routes. */
int emit_op_string_bytesplice(Compiler *c, const BopCtx *x, Buf *b) {
  int argc;
  const int *argv = call_args(c->nt, x->id, &argc);
  /* (four, which CRuby takes in no form: its ArgumentError where the splice would run, after the operands) */
  int four = argc == 4 && !nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_KEYWORDS);
  if (!four && !bytesplice_form_ok(c, argv, argc)) return 0;
  int chk, t = str_mut_open(c, x, &chk, b), mark = g_argov.n;
  /* (a held boxed operand is bound too: the conversions below read the
     node, and must read the value its hold kept, not run it again. Every
     operand after the first is held even where it reads as pure, `idx[0]`
     or `@n`: the conversions run in order after the holds, and one ahead of
     it -- the String's #to_str, a boxed index's #to_int -- can change what
     it reads, where Ruby has read it already.) */
  for (int i = 0; i < argc; i++) {
    StrMutOp o;
    str_mut_hold_as(c, x->id, argv, argc, i, 0, i > 0, &o, b);
    if (o.t >= 0 && o.boxed) view_bind_temp(o.node, o.t);
  }
  str_mut_nil_check(x, t, chk, b);
  char h[24], rs[48];
  snprintf(h, sizeof h, "_t%d", t);
  snprintf(rs, sizeof rs, "sp_String_cstr(_t%d)", t);
  /* (a #to_str renders here, inline, as str_mut_convert renders it: in the
     call's conversion hold it would be declared ahead of the row) */
  ConvHold *hold0 = g_conv.hold;
  g_conv.hold = NULL;
  buf_puts(b, " (void)");
  if (four) buf_puts(b, "sp_raise_cls(\"ArgumentError\", \"wrong number of arguments (given 4, expected 2, 3, or 5)\")");
  else emit_bytesplice_in_place(c, argv, argc, rs, h, b);
  buf_puts(b, ";");
  g_conv.hold = hold0;
  str_mut_self_answer(c, x, t, b);
  view_unbind(mark);
  return 1;
}

/* A String method over the call's whole operand list, a splat's among them,
   that the runtime takes as one array of values (fn(h, argc, argv[, extra])):
   the receiver's handle first, then every operand boxed, or a splat's list
   gathered with the others (emit_gather_call_args), then the run-time check
   of a `&` argument (emit_block_arg_check_staged), then the nil receiver's
   NoMethodError, then the call; the answer is the receiver. A boxed
   receiver (the BOP_BOXED_FALLBACK row) is checked to be a String. */
static int emit_str_operand_list(Compiler *c, const BopCtx *x, const char *fn, const char *extra, Buf *b) {
  int argc, chk = 0, t, a = ++g_tmp;
  const int *argv = call_args(c->nt, x->id, &argc);
  int boxed = x->op->recv == BOP_BOXED_FALLBACK;
  if (boxed && cplan_boxed_own_arm(c, x->name, argc)) return 0;
  if (boxed) {
    t = ++g_tmp;
    buf_puts(b, "({ ");
    if (x->rtext) buf_printf(b, "sp_RbVal _t%d = %s", t, x->rtext);
    else {
      Buf rb = {0}, *sv_pre = g_pre;
      g_pre = b;
      emit_boxed(c, x->recv, &rb);
      g_pre = sv_pre;
      buf_printf(b, " sp_RbVal _t%d = %s", t, rb.p ? rb.p : "sp_box_nil()");
      free(rb.p);
    }
    buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d);", t);
  } else t = str_mut_open(c, x, &chk, b);
  int splat = nt_argv_has_splat(c->nt, argv, argc);
  if (splat) {
    Buf *sv_pre = g_pre;
    g_pre = b;
    emit_gather_call_args(c, argv, argc, a, b);
    g_pre = sv_pre;
  }
  else if (argc) {
    buf_printf(b, " sp_RbVal _t%d[%d];", a, argc);
    for (int i = 0; i < argc; i++) {
      Buf ab = {0}, *sv_pre = g_pre;
      buf_puts(b, " ");
      g_pre = b;
      emit_boxed(c, argv[i], &ab);
      g_pre = sv_pre;
      buf_printf(b, " _t%d[%d] = %s; SP_GC_ROOT_RBVAL(_t%d[%d]);", a, i, ab.p ? ab.p : "sp_box_nil()", a, i);
      free(ab.p);
    }
  }
  emit_block_arg_check_staged(c, x->id, b);
  if (boxed) {
    buf_printf(b, " if (!sp_strface_b_box(_t%d)) sp_raise_poly_nomethod(\"%s\", _t%d);"
                  " %s((sp_String *)_t%d.v.p, ", t, x->name, t, fn, t);
  } else {
    str_mut_nil_check(x, t, chk, b);
    buf_printf(b, " %s(_t%d, ", fn, t);
  }
  if (splat) buf_printf(b, "_t%d->len, _t%d->data%s);", a, a, extra);
  else if (argc) buf_printf(b, "%d, _t%d%s);", argc, a, extra);
  else buf_printf(b, "0, NULL%s);", extra);
  if (boxed) buf_printf(b, " _t%d; })", t);
  else str_mut_self_answer(c, x, t, b);
  return 1;
}

/* out.append_as_bytes(src.byteslice(start, len)) on a typed String, src a
   typed String and start and len Integers: the bytes are appended from src
   in place (sp_strbuf_append_byteslice), where the slice was a copy made
   for the one append. The operands run in the call's order: out, src,
   start, len. The bounds run no code of the program's, so src's bytes are
   the same when the append reads them; `src&.byteslice` takes the
   operand-list path, where a nil src makes the argument nil. */
static int emit_append_byteslice(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int argc;
  const int *argv = call_args(nt, x->id, &argc);
  if (argc != 1 || x->op->recv == BOP_BOXED_FALLBACK || nt_ref(nt, x->id, "block") >= 0) return 0;
  int sl = argv[0];
  if (nt_kind(nt, sl) != NK_CallNode || !sp_streq(nt_str(nt, sl, "name"), "byteslice") ||
      nt_ref(nt, sl, "block") >= 0 || nt_safe_nav(nt, sl) || user_defines_or_reads(c, "byteslice")) return 0;
  int src = nt_ref(nt, sl, "receiver"), sn;
  const int *sv = call_args(nt, sl, &sn);
  if (src < 0 || sn != 2) return 0;
  Repr sr = repr_of(c, src);
  if (!ty_is_string(sr.as_ty) || sr.kind == RK_BOXED) return 0;
  for (int i = 0; i < 2; i++) {
    Repr vr = repr_of(c, sv[i]);
    if (vr.as_ty != TY_INT || vr.kind == RK_BOXED || vr.opt_producer ||
        subtree_has_side_effect(c, sv[i])) return 0;
  }
  int chk, t = str_mut_open(c, x, &chk, b), ts = ++g_tmp, to = ++g_tmp, tl = ++g_tmp;
  buf_puts(b, " "); emit_root_str_node(c, src, 0, ts, " ", b);
  buf_printf(b, "sp_int _t%d = ", to); emit_expr(c, sv[0], b);
  buf_printf(b, "; sp_int _t%d = ", tl); emit_expr(c, sv[1], b);
  buf_printf(b, "; if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"byteslice\");", ts);
  str_mut_nil_check(x, t, chk, b);
  buf_printf(b, " sp_strbuf_append_byteslice(_t%d, _t%d, _t%d, _t%d);", t, ts, to, tl);
  str_mut_self_answer(c, x, t, b);
  return 1;
}

int emit_op_string_append_as_bytes(Compiler *c, const BopCtx *x, Buf *b) {
  if (emit_append_byteslice(c, x, b)) return 1;
  return emit_str_operand_list(c, x, "sp_strbuf_append_as_bytes", "", b);
}

/* concat(*parts) and prepend(*parts): the spread forms (BOPF_SPREAD), which
   convert the operands at run time (sp_strbuf_concat_list) */
int emit_op_string_concat_list(Compiler *c, const BopCtx *x, Buf *b) {
  return emit_str_operand_list(c, x, "sp_strbuf_concat_list", ", 0", b);
}
int emit_op_string_prepend_list(Compiler *c, const BopCtx *x, Buf *b) {
  return emit_str_operand_list(c, x, "sp_strbuf_concat_list", ", 1", b);
}

int emit_op_string_clear(Compiler *c, const BopCtx *x, Buf *b) {
  /* emptied in place (a frozen String raises, an empty one too) */
  int chk, t = str_mut_open(c, x, &chk, b);
  str_mut_nil_check(x, t, chk, b);
  buf_printf(b, " sp_String_set_bin(_t%d, (&(\"\\xff\")[1]));", t);   /* its encoding kept */
  str_mut_self_answer(c, x, t, b);
  return 1;
}

/* String#slice!: the part it cuts (a new String) or nil. CRuby checks the
   receiver is not frozen first, hit or miss, after the arguments ran, and
   converts them after that. The form is picked by the first operand's
   class: a Regexp (with a group, given two), a String or a Range alone;
   anything else is an index (a Float truncated, nil and the like CRuby's
   TypeError), and with two operands the start of a span. */
int emit_op_string_slice(Compiler *c, const BopCtx *x, Buf *b) {
  int id = x->id, argc;
  const int *argv = call_args(c->nt, id, &argc);
  /* a boxed first argument picks its form at run time (emit_string_slice_poly),
     also one that ran first; each arm re-enters here (x->t0) with it bound,
     as a box for the Integer form */
  if (!x->t0 && emit_string_slice_poly(c, x, argv[0], argc == 2, b)) return 1;
  int re = re_lit_index(c, argv[0]);
  Repr r0 = repr_of(c, argv[0]);
  TyKind k0 = r0.kind == RK_BOXED ? TY_POLY : repr_as_ty(c, argv[0]);
  int rx = re >= 0 || k0 == TY_REGEX;
  int sform = argc == 1 && k0 != TY_POLY && str_index_is_text(c, argv[0]), rform = argc == 1 && k0 == TY_RANGE;
  int chk, t = str_mut_open(c, x, &chk, b), mark = g_argov.n;
  StrMutOp a0, a1;
  str_mut_hold_as(c, x->id, argv, argc, 0, !(rx || sform || rform), rx && argc == 2 && re < 0, &a0, b);
  if (argc == 2) str_mut_hold(c, x->id, argv, argc, 1, 1, &a1, b);
  str_mut_nil_check(x, t, chk, b);
  buf_printf(b, " if (sp_String_is_frozen(_t%d)) sp_raise_frozen_str(_t%d->data);", t, t);
  Buf cs; memset(&cs, 0, sizeof cs);
  str_mut_bytes(&cs, t);
  if (sform) {
    /* slice!(str): its first occurrence removed; the answer is a new
       String with its bytes */
    int tk = ++g_tmp;
    buf_puts(b, " "); emit_root_str_node(c, argv[0], 0, tk, "", b);
    /* Share String#[]'s compatibility and byte search. Its result is
       already a copy, even when the key is the receiver itself. */
    buf_printf(b, " const char *_hit%d = sp_String_cstr_nil(sp_str_slice_key(%s, _t%d));"
                  " SP_GC_ROOT_STR(_hit%d); if (_hit%d) {", tk, cs.p, tk, tk, tk);
    /* sub would set `$~`, which slice! leaves alone; a program that never
       reads it has sub record nothing */
    if (g_cgp.reads_match_regs)
      buf_printf(b, " sp_String_set_bin(_t%d, sp_str_remove_first(%s, _hit%d)); }", t, cs.p, tk);
    else
      buf_printf(b, " sp_String_set_bin(_t%d, sp_str_sub(%s, _hit%d, (&(\"\\xff\")[1]))); }", t, cs.p, tk);
    buf_printf(b, " _hit%d; })", tk);
  }
  else if (rx && argc == 1) {
    /* slice!(/re/): the first match removed (sp_re_match fills
       sp_re_match_str with it) */
    int tm = ++g_tmp;
    buf_printf(b, " sp_int _t%d = sp_re_match(", tm); str_mut_pattern(c, re, argv[0], b);
    buf_printf(b, ", %s); const char *_hit%d = _t%d >= 0 ? sp_re_match_str : NULL;"
                  " if (_hit%d) sp_String_set_bin(_t%d, sp_str_splice_re(", cs.p, tm, tm, tm, t);
    str_mut_pattern(c, re, argv[0], b);
    buf_printf(b, ", %s, (&(\"\\xff\")[1]))); _hit%d; })", cs.p, tm);
  }
  else if (rx) {
    /* slice!(/re/, n): the nth group of the first match removed, its own
       span (sp_re_caps), which is not always its first occurrence (#3543) */
    int tn = ++g_tmp, th = ++g_tmp;
    buf_printf(b, " sp_int _t%d = ", tn); str_mut_index(c, &a1, b); buf_puts(b, ";");
    buf_printf(b, " const char *_t%d = sp_re_match(", th); str_mut_pattern(c, re, argv[0], b);
    buf_printf(b, ", %s) >= 0"
                  " ? ((_t%d = sp_re_group_nth(_t%d)) == 0 ? sp_re_match_str"
                  "    : sp_re_capture(_t%d)) : NULL;",
               cs.p, tn, tn, tn);
    buf_printf(b, " if (_t%d) {"
                  " sp_int _b = sp_re_positions()[2 * _t%d], _e = sp_re_positions()[2 * _t%d + 1];"
                  " sp_String_splice_bytes(_t%d, _b, _e - _b, NULL, 0, 0, 1); }"
                  " _t%d; })",
               th, tn, tn, t, th);
  }
  else {
    /* slice!(i), slice!(start, len), slice!(range): the part removed, by
       characters, or nil; one index takes a character, so it must be
       inside, where a span may start at the end ("") */
    int tb = ++g_tmp, tl = ++g_tmp, tn = ++g_tmp, tr = ++g_tmp;
    int span = argc == 2 || rform;
    buf_printf(b, " sp_int _t%d, _t%d;", tb, tl);
    if (rform) {
      int trg = ++g_tmp;
      buf_printf(b, " sp_Range _t%d = sp_range_ix(", trg); emit_expr(c, argv[0], b); buf_puts(b, ");");
      buf_printf(b, " sp_int _t%d = (sp_int)sp_str_length(%s);", tn, cs.p);
      /* a beginless Range starts at the beginning, an endless one runs to
         the end of the String */
      buf_printf(b, " _t%d = _t%d.first == INTPTR_MIN ? 0 : _t%d.first < 0 ? _t%d.first + _t%d : _t%d.first;",
                 tb, trg, trg, trg, tn, trg);
      buf_printf(b, " _t%d = _t%d.last == INTPTR_MAX ? _t%d - _t%d :"
                    " (_t%d.last < 0 ? _t%d.last + _t%d : _t%d.last) - _t%d + (_t%d.excl ? 0 : 1);",
                 tl, trg, tn, tb, trg, trg, tn, trg, tb, trg);
      buf_printf(b, " if (_t%d < 0) _t%d = 0;", tl, tl);
    }
    else {
      buf_printf(b, " _t%d = ", tb); str_mut_index(c, &a0, b);
      buf_printf(b, "; _t%d = ", tl);
      if (argc == 2) str_mut_index(c, &a1, b); else buf_puts(b, "1");
      buf_printf(b, "; sp_int _t%d = (sp_int)sp_str_length(%s);", tn, cs.p);
      buf_printf(b, " if (_t%d < 0) _t%d += _t%d;", tb, tb, tn);
    }
    buf_printf(b, " const char *_t%d = NULL;"
                  " if (_t%d >= 0 && _t%d %s _t%d && _t%d >= 0) {"
                  " if (_t%d > _t%d - _t%d) _t%d = _t%d - _t%d;"
                  " _t%d = sp_str_sub_range(%s, _t%d, _t%d); SP_GC_ROOT_STR(_t%d);"
                  " sp_String_splice_chars(_t%d, _t%d, _t%d, NULL, 0, 1); }"
                  " _t%d; })",
               tr,
               tb, tb, span ? "<=" : "<", tn, tl,
               tl, tn, tb, tl, tn, tb,
               tr, cs.p, tb, tl, tr,
               t, tb, tl,
               tr);
  }
  view_unbind(mark);
  free(cs.p);
  return 1;
}

