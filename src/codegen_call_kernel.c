/* codegen_call_kernel.c -- the emitters of Kernel's functions (the BOPE_KERNEL_* rows of builtin_ops.c, reached
   through emit_kernel_fn by the stage of the emission chain), and emit_call_body's arms of control flow and the
   process environment. Each function holds a run of arms, in their order, and answers 1 when one emitted the
   call (codegen_call_arms.h). */

#define SP_CODEGEN_ALLOW_UNSUPPORTED
#include "codegen_internal.h"
#include "repr.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "implicit_calls.h"
#include "codegen_call_arms.h"

/* block_given?'s answer where call or node id stands, as a C condition: an
   inlined yielding method's block, a lowered one's __yblk__ parameter, a
   proc form's block, or a real function's named &blk (defined?(yield) asks
   the same) */
void emit_block_given_test(Compiler *c, int id, Buf *b) {
  const NodeTable *nt = c->nt;
  /* block_given? asks about the innermost method. An inlined yielding method
     (g_block_id >= 0) statically has a block, so fold to 1 even when the
     enclosing method is lowered; only a genuinely lowered scope inspects its
     runtime __yblk__ parameter. */
  if (g_cg.yield.block_id >= 0 && nt_pass_flag(nt, g_cg.yield.block_id, NT_PF_FWD_YIELD)) {
    /* the literal a forwarded `&b` became: ask about the enclosing
       method's block (see static_block_given_cond) */
    /* a proc form's own block, NULL where its caller gave none
       (fwd_yield_proc_form_block) */
    if (fwd_yield_proc_form_block(c)) buf_printf(b, "(%s != NULL)", g_cg.yield.proc_ref_fallback);
    else if (g_cg.yield.fallback >= 0 || g_cg.yield.proc_ref_fallback) buf_puts(b, "1");
    else if (g_cg.yield.lowered_fallback) {
      const char *sv = g_cg.fn.lowered_blk_name; g_cg.fn.lowered_blk_name = g_cg.yield.lowered_blk_fallback;
      buf_puts(b, "("); emit_yblk_ref(b); buf_puts(b, " != NULL)");
      g_cg.fn.lowered_blk_name = sv;
    }
    else buf_puts(b, "0");
  }
  else if (g_cg.yield.block_id >= 0) {
    buf_puts(b, "1");
  }
  else if (g_cg.fn.current_scope_is_lowered) {
    buf_puts(b, "("); emit_yblk_ref(b); buf_puts(b, " != NULL)");
  }
  /* A proc form receives its block as a parameter, so the question is a
     runtime one about that parameter -- folding to 0 answered `false` inside
     a method the caller had plainly given a block to (#3399). */
  else if (g_cg.yield.proc_ref) {
    buf_printf(b, "(%s != NULL)", g_cg.yield.proc_ref);
  }
  /* a real function that keeps its named &blk (see blk_param_escapes):
     the block is its parameter, present exactly when it is not NULL */
  else if (comp_scope_of(c, id) && comp_scope_of(c, id)->blk_param &&
           comp_scope_of(c, id)->blk_param[0] && !comp_scope_of(c, id)->yields) {
    /* through emit_local_ref: in a block the parameter may be a captured
       cell, not the method's own lv_ */
    Buf lb; memset(&lb, 0, sizeof lb);
    emit_local_ref(c, id, comp_scope_of(c, id)->blk_param, &lb);
    buf_printf(b, "(%s != NULL)", lb.p ? lb.p : "NULL");
    free(lb.p);
  }
  else {
    buf_puts(b, "0");
  }
}

/* Table-driven Kernel / ENV method dispatch. */
typedef struct {
  const char *method;
  uint8_t op;
} KernelOpRow;

static uint8_t kernel_op_find(const KernelOpRow *tbl, size_t n, const char *s) {
  if (!s) return 0;
  for (size_t i = 0; i < n; i++)
    if (sp_streq(s, tbl[i].method)) return tbl[i].op;
  return 0;
}

#define KERNEL_OP_FIND(tbl, s) kernel_op_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))

/* ---- nil out of band: an emitter whose C result is an sp_oint / sp_ofloat
   leaves it bare when the node is one (node_is_oint: the dispatcher's
   consumer takes the oint) and otherwise reads it as the plain scalar through
   sp_oint_arg (TypeError for nil) -- the same wrap the dispatcher applies to an
   oint producer, applied here because this emitter decides the form. */
/* The C text of a new empty value of kind t, the answer of Kernel#String,
   Array or Hash for nil. Answers 0 for a kind that has none here. */
static int kconv_empty_c(TyKind t, char *out, size_t n) {
  if (t == TY_STRING) snprintf(out, n, "sp_str_frozen_empty");
  else if (ty_is_ptr_array(t)) snprintf(out, n, "%s", ptr_array_new_c(t));
  else if (t == TY_POLY_ARRAY) snprintf(out, n, "sp_PolyArray_new()");
  else if (ty_is_array(t) && array_kind(t)) snprintf(out, n, "sp_%sArray_new()", array_kind(t));
  else if (ty_is_hash(t) && ty_hash_cname(t)) snprintf(out, n, "sp_%sHash_new()", ty_hash_cname(t));
  else return 0;
  return 1;
}

/* Kernel#Array / Kernel#Hash of a typed container that may be nil (a NULL
   pointer, such as a parameter whose default is nil): the container itself,
   or a new empty one of its kind for nil. Answers 0 when it emits nothing. */
static int emit_kconv_nil_empty(Compiler *c, int arg, Buf *b) {
  Repr ar = repr_of(c, arg);
  char nil_c[64];
  if (ar.kind == RK_BOXED || !kconv_empty_c(ar.as_ty, nil_c, sizeof nil_c)) return 0;
  /* (the repr's may_nil misses a nil-default parameter) */
  emit_null_guarded_call(c, arg, ar.as_ty, "", nil_c, b);
  return 1;
}


/* `*x` gathered into the PolyArray `_t<t>`: the items of the Array the splat
   makes of x (sp_splat_to_array), as one statement with no trailing space.
   0, and nothing written, for a splat with no operand (an anonymous `*`). */
int emit_poly_concat_splat(Compiler *c, int t, int splat, Buf *b) {
  int sx = nt_kind(c->nt, splat) == NK_SplatNode ? nt_ref(c->nt, splat, "expression") : -1;
  if (sx < 0) return 0;
  buf_printf(b, "sp_PolyArray_concat_into(_t%d, sp_splat_to_array(", t);
  emit_boxed(c, sx, b);
  buf_puts(b, "));");
  return 1;
}
/* argv[first..] gathered into a new rooted PolyArray _t<t>, a splat spread */
void emit_splat_args(Compiler *c, int t, int first, int argc, const int *argv, Buf *b) {
  emit_root_new(b, "sp_PolyArray", t, " ");
  for (int k = first; k < argc; k++) {
    if (emit_poly_concat_splat(c, t, argv[k], b)) { buf_puts(b, " "); continue; }
    buf_printf(b, "sp_PolyArray_push(_t%d, ", t);
    emit_boxed(c, argv[k], b);
    buf_puts(b, "); ");
  }
}

/* `p(*v)` / `p(a, *v)` as a value: how many arguments a splat gives is
   known only at run time. Gather them (a splat through sp_splat_to_array),
   print each one's inspect, and answer what Kernel#p does: nil for none, the
   argument for one, the array for more. */
/* the inspect a value-form p or pp prints with (pp_leaves_own_inspect) */
/* The line p writes an inspect result with: its byte count where the program has an inspect of its own, which
   may answer a String with a NUL byte in it (emit_p_one's, as a statement); a builtin inspect escapes the byte */
const char *p_line_fn(Compiler *c) {
  return any_class_defines(c, "inspect") ? "sp_p_line" : "sp_puts_line";
}
static const char *p_inspect_fn(Compiler *c, const char *name) {
  return pp_leaves_own_inspect(c, name) ? "sp_pp_inspect" : "sp_poly_inspect";
}
static int emit_p_splat_value(Compiler *c, const char *name, int is_p, int argc, const int *argv, Buf *b) {
  int t = ++g_tmp;
  buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", t, " ");
  for (int k = 0; k < argc; k++) {
    if (emit_poly_concat_splat(c, t, argv[k], b)) buf_puts(b, " ");
    else {
      buf_printf(b, "sp_PolyArray_push(_t%d, ", t);
      emit_boxed(c, argv[k], b);
      buf_puts(b, "); ");
    }
  }
  /* (in a program that freezes an IO: the inspect, then the check, then
     the write, and p checks once more, since p flushes) */
  if (emit_io_frozen(c))
    buf_printf(b, "for (sp_int _i%d = 0; _i%d < _t%d->len; _i%d++) { "
                  "const char *_s%d = %s(_t%d->data[_i%d]); sp_io_stdout_check_frozen(); sp_p_line(_s%d); } %s",
               t, t, t, t, t, p_inspect_fn(c, name), t, t, t, is_p ? "sp_io_stdout_check_frozen(); fflush(stdout); " : "");
  else
    buf_printf(b, "for (sp_int _i%d = 0; _i%d < _t%d->len; _i%d++) { "
                  "%s(%s(_t%d->data[_i%d])); } %s", t, t, t, t, p_line_fn(c), p_inspect_fn(c, name), t, t,
               is_p ? "fflush(stdout); " : "");
  buf_printf(b, "_t%d->len == 0 ? sp_box_nil() : _t%d->len == 1 ? _t%d->data[0] : sp_box_poly_array(_t%d); })",
             t, t, t, t);
  return 1;
}

/* A block parameter the conversion method takes but does not yield to is a
   parameter of its C function (emit_method_signature); the conversion passes
   none. */
static const char *kconv_blk_arg(const Compiler *c, int mi) {
  const Scope *s = &c->scopes[mi];
  return s->blk_param && s->blk_param[0] && !s->yields ? ", NULL" : "";
}
/* Is conversion method mi a def under a run-time condition (cond_conv_read), which the run-time hook asks the flag of? */
static int kconv_cond_made(const Compiler *c, int mi) {
  return c->scopes[mi].def_node >= 0 && nt_int(c->nt, c->scopes[mi].def_node, "cond_conv_read", -1) >= 0;
}
static int emit_kconv_obj_nil(Compiler *c, int arg, int ci, const char *m1, const char *m2, int want_array, Buf *b) {
  int host = ic_operand_host(c, arg);
  MethodLookup ml;
  int mi = cplan_implied_target(c, host, arg, ci, m1, 0, &ml), d = ml.def_class;
  if (mi < 0 && m2) { m1 = m2; mi = cplan_implied_target(c, host, arg, ci, m2, 0, &ml); d = ml.def_class; }
  if (mi < 0 || !repr_of(c, arg).may_nil) return 0;
  if (cplan_conv_by_hook(c, host, arg, ci, m1)) return 0;
  /* a method with a parameter is called by the runtime's hook, which fills its
     defaults or raises; the shortcut would call it with none */
  if (c->scopes[mi].nparams != 0 || kconv_cond_made(c, mi)) return 0;
  TyKind rt = (TyKind)c->scopes[mi].ret;
  /* Kernel#Array takes the method's answer only when it is typed an Array: any
     other goes through sp_kernel_array, which raises for an answer that is none;
     Kernel#Hash likewise, through sp_kernel_hash */
  if (want_array ? !ty_is_array(rt) : !ty_is_hash(rt)) return 0;
  /* (a yielding one's clone, given no block) */
  mi = scope_unspliced_fn(c, mi);
  if (mi < 0 || (TyKind)c->scopes[mi].ret != rt) return 0;
  char nil_c[64];
  if (!kconv_empty_c(rt, nil_c, sizeof nil_c)) return 0;
  const char *cn = c->classes[d].c_name;
  int t = ++g_tmp;
  buf_printf(b, "({ sp_%s *_t%d = (sp_%s *)(", cn, t, cn); emit_expr(c, arg, b);
  char tv[24];
  snprintf(tv, sizeof tv, "_t%d", t);
  Buf bs = {0};
  int bx = emit_arm_self_boxed(c, ci, d, tv, 0, &bs);
  buf_printf(b, "); SP_GC_ROOT(%s); %s ? %s(%s%s) : %s; })", tv, tv, mc_method(c, &c->scopes[mi]), bx ? bs.p : tv, kconv_blk_arg(c, mi), nil_c);
  free(bs.p);
  return 1;
}

/* Kernel.String applies the ordinary protocol to a boxed operand. A
   reopened Symbol uses the zero-argument targets of the conversion site,
   because a Symbol's immediate tag does not use the user-object bridge. */
int emit_op_kernel_string(Compiler *c, const BopCtx *x, Buf *b) {
  int argc = x->argc;
  const int *argv = x->argv ? x->argv : call_args(c->nt, x->id, &argc);
  int arg = argv[0], sym = comp_core_class(c, CORE_SYMBOL);
  int str = sym >= 0 ? cplan_method_target(c, x->id, sym, "to_str", CT_IMPLIED, NULL) : -1;
  MethodLookup lookup = { .def_class = -1 };
  int text = sym >= 0 ? cplan_method_target(c, x->id, sym, "to_s", CT_IMPLIED, &lookup) : -1;
  int text_undef = lookup.kind == ML_NONE && lookup.why == MLW_UNDEF;
  if (str < 0 && text < 0 && !text_undef) {
    buf_puts(b, "sp_poly_as_strbuf(sp_kernel_string(");
    emit_boxed(c, arg, b);
    buf_puts(b, "))");
    return 1;
  }
  int tv = ++g_tmp, tr = ++g_tmp;
  char argtext[56];
  snprintf(argtext, sizeof argtext, "(sp_sym)_t%d.v.i", tv);
  buf_printf(b, "({ sp_RbVal _t%d = ", tv);
  emit_boxed(c, arg, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = sp_box_nil(); SP_GC_ROOT_RBVAL(_t%d); ", tv, tr, tr);
  buf_printf(b, "if (_t%d.tag == SP_TAG_SYM) { ", tv);
  Buf str_live = {0}, text_live = {0}, text_gone = {0};
  emit_implied_entry_test(c, str, 0, &str_live);
  emit_implied_entry_test(c, text, 0, &text_live);
  emit_implied_entry_test(c, text, 1, &text_gone);
  if (str >= 0) {
    if (str_live.p) buf_printf(b, "if (%s) ", str_live.p);
    buf_printf(b, "_t%d = ", tr);
    emit_zero_arg_boxed_call(c, str, argtext, b);
    buf_printf(b, "; if (!sp_str_cmp_conv(_t%d, _t%d)) { ", tr, tv);
  }
  if (text >= 0) {
    if (text_live.p) buf_printf(b, "if (%s) { ", text_live.p);
    buf_printf(b, "_t%d = sp_kernel_string_to_s_result(_t%d, ", tr, tv);
    emit_zero_arg_boxed_call(c, text, argtext, b);
    buf_puts(b, "); ");
    if (text_live.p) buf_puts(b, "}\nelse ");
  }
  if (text < 0 || text_live.p) {
    if (text_gone.p) buf_printf(b, "if (%s) ", text_gone.p);
    if (text_undef || text_gone.p)
      buf_puts(b, "{ sp_raise_cls(\"TypeError\", \"can't convert Symbol into String\"); } ");
    if (text_gone.p) buf_puts(b, "\nelse ");
    if (!text_undef) buf_printf(b, "{ _t%d = sp_kernel_string(_t%d); } ", tr, tv);
  }
  free(str_live.p);
  free(text_live.p);
  free(text_gone.p);
  if (str >= 0) buf_puts(b, "} ");
  buf_printf(b, "}\nelse { _t%d = sp_kernel_string(_t%d); } sp_poly_as_strbuf(_t%d); })", tr, tv, tr);
  return 1;
}

/* See codegen_internal.h. */
int emit_dispatch_row_answer(Compiler *c, int id, const int *atmp, int natmp, TyKind ret, Buf *b) {
  int argc = 0;
  const int *argv = call_args(c->nt, id, &argc);
  const char *name = nt_str(c->nt, id, "name");
  int ov = g_argov.n;
  if (atmp)
    for (int a = 0; a < argc && a < natmp; a++)
      /* (a keyword argument has no temp of its own, atmp[a] is 0: its values have theirs) */
      if (atmp[a] > 0 && subtree_has_side_effect(c, argv[a])) view_bind_temp(argv[a], atmp[a]);
  /* The result is the dispatch's, so do not observe the row as the full call.
     What the emission hoists (a keyword Hash built from the operands) reads
     the operands' temps, which the dispatch declares: it runs here, in the
     arm, and not ahead of the dispatch. */
  Buf pre = {0}, ans = {0};
  Buf *sv_pre = g_pre;
  g_pre = &pre;
  int ok = emit_builtin_kernel_dispatch_arm(c, id, name, ret, &ans);
  g_pre = sv_pre;
  view_unbind(ov);
  if (ok && pre.p && pre.len) buf_printf(b, "({ %s %s; })", pre.p, ans.p ? ans.p : "0");
  else if (ok && ans.p) buf_puts(b, ans.p);
  free(pre.p); free(ans.p);
  return ok;
}

/* Does Kernel's function `name` answer call id (the answer cplan_kernel_fn gives for the emission): receiverless,
   or, for a conversion, on a receiver the program defines no method of the name on? */
static int kernel_fn_reaches(Compiler *c, int id, int recv, const char *name) {
  return cplan_kernel_fn_reaches(c, id, recv, name, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
}

/* Kernel#Integer, #Float, #Array and #Hash (BOPE_KERNEL_CONV) */
int emit_op_kernel_conv(Compiler *c, const BopCtx *x, Buf *b) {
  enum { KCONV_NONE = 0, KCONV_INTEGER, KCONV_FLOAT, KCONV_ARRAY, KCONV_HASH };
  static const KernelOpRow k_conv_ops[] = {
    {"Integer", KCONV_INTEGER},
    {"Float",   KCONV_FLOAT},
    {"Array",   KCONV_ARRAY},
    {"Hash",    KCONV_HASH},
  };
  const NodeTable *nt = c->nt;
  int id = x->id;
  const char *name = x->name;
  if (!kernel_fn_reaches(c, id, x->recv, name)) return 0;
  uint8_t op = KERNEL_OP_FIND(k_conv_ops, name);
  if (!op) return 0;
  int args = nt_ref(nt, id, "arguments");
  int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  /* `exception: false` asks for nil instead of a raise. The keyword hash is
     not a positional argument: passed through as one it reached the base
     slot as a pointer (#3718). */
  int kconv_noraise = 0;
  if (ac > 0 && (op == KCONV_INTEGER || op == KCONV_FLOAT)) {
    NodeKind lk = nt_kind(nt, av[ac - 1]);
    if (lk == NK_KeywordHashNode) {
      int en = 0; const int *el = nt_arr(nt, av[ac - 1], "elements", &en);
      for (int e = 0; e < en; e++) {
        int k = nt_ref(nt, el[e], "key"), v = nt_ref(nt, el[e], "value");
        NodeKind kk = nt_kind(nt, k);
        const char *kn = (kk == NK_SymbolNode) ? nt_str(nt, k, "value") : NULL;
        NodeKind vt_k = nt_kind(nt, v);
        if (kn && sp_streq(kn, "exception") && vt_k == NK_FalseNode)
          kconv_noraise = 1;
      }
      ac--;   /* the rest of this arm counts positionals only */
    }
  }
  /* A splat that reaches the function whole: the arm of a send whose receiver may also be a class with a method of
     the name taking a rest, which keeps the splat for that method (expand_static_splat_args leaves it), so Kernel's
     arm had the Array as its one argument. The count is the run time's, each element an argument. */
  if (!kconv_noraise && ac == 1 && av && nt_kind(nt, av[0]) == NK_SplatNode && (op == KCONV_INTEGER || op == KCONV_FLOAT)) {
    int ta = ++g_tmp;
    Repr kr = repr_of(c, id);
    buf_printf(b, "({ sp_PolyArray *_ka%d = ", ta); emit_expr(c, av[0], b);
    buf_printf(b, "; SP_GC_ROOT(_ka%d); sp_arity_check(_ka%d->len, 1, %d, NULL); ", ta, ta, op == KCONV_INTEGER ? 2 : 1);
    if (op == KCONV_INTEGER) {
      const char *fn = kr.big ? "sp_poly_Integer_big" : kr.kind == RK_BOXED ? "sp_kernel_Integer_val" : "sp_poly_Integer_ex";
      int ko = !kr.big && kr.kind != RK_BOXED && kr.as_ty == TY_INT;
      /* (the value read first and held: the base's #to_int runs after it, as CRuby reads its arguments in order,
         and may change the Array) */
      buf_printf(b, "sp_RbVal _kv%d = sp_PolyArray_get(_ka%d, 0); SP_GC_ROOT_RBVAL(_kv%d); "
                    "sp_int _kb%d = _ka%d->len > 1 ? sp_poly_arg_int_chk(sp_PolyArray_get(_ka%d, 1)) : 0; ",
                 ta, ta, ta, ta, ta, ta);
      buf_printf(b, "%s%s(_kv%d, _kb%d, 1)%s; })", ko ? "sp_oint_arg(" : "", fn, ta, ta, ko ? ")" : "");
    }
    else {
      int fb = kr.kind == RK_BOXED;
      buf_printf(b, "%ssp_poly_Float(sp_PolyArray_get(_ka%d, 0))%s; })", fb ? "sp_box_float(" : "", ta, fb ? ")" : "");
    }
    return 1;
  }
  switch (op) {
  case KCONV_INTEGER:
    if (kconv_noraise && (ac == 1 || ac == 2)) {
      TyKind at0 = repr_of(c, av[0]).as_ty;
      if (at0 == TY_STRING) {
        int promo = repr_of(c, id).kind == RK_BOXED;   /* promote mode: a Bignum past sp_int */
        if (!promo) oint_open(c, id, TY_INT, b);
        buf_puts(b, promo ? "sp_str_to_i_promote(" : "sp_str_to_i_lenient_base("); emit_expr(c, av[0], b); buf_puts(b, ", ");
        if (ac == 2) emit_int_expr(c, av[1], b); else buf_puts(b, "0");
        buf_puts(b, promo ? ", 2)" : ")");
        if (!promo) oint_close(c, id, b);
        return 1;
      }
      /* with a base only a String converts, so a number is nil here */
      /* (an Integer that can be nil hands its nil on: Integer(nil, exception: false) is nil) */
      if (at0 == TY_INT && ac == 1) { oint_open(c, id, TY_INT, b); emit_oint_expr(c, av[0], TY_INT, b); oint_close(c, id, b); return 1; }
      if (at0 == TY_BIGINT && ac == 1) { emit_kconv_call(c, id, av, ac, 0, b); return 1; }
      /* a user object, a boxed value that may hold one, a Float (NaN and
         Infinity are nil, CRuby's FloatDomainError swallowed), a Rational or
         a Complex converts through the runtime's Kernel#Integer path, nil for every
         failure */
      /* (any value but nil may convert through the program's #to_int at the roots) */
      if (ty_is_object(at0) || at0 == TY_POLY || ((at0 == TY_FLOAT || at0 == TY_RATIONAL || at0 == TY_COMPLEX) && ac == 1) ||
          (ac == 1 && at0 != TY_NIL && prog_has_root_conv(c, "to_int"))) {
        /* the runtime answers an sp_oint for an Integer-typed call */
        int ko = repr_of(c, id).as_ty == TY_INT;
        if (ko) oint_open(c, id, TY_INT, b);
        emit_kconv_call(c, id, av, ac, 0, b);
        if (ko) oint_close(c, id, b);
        return 1;
      }
      oint_open(c, id, TY_INT, b); buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, "), sp_oint_nil())"); oint_close(c, id, b);
      return 1;
    }
    if (ac == 1) {
      TyKind at = repr_of(c, av[0]).as_ty;
      /* An empty `{}` / `[]` literal carries no type of its own, so it reached
         the untyped pass-through and the container pointer was answered as the
         integer (#3888). It is a container either way. */
      { NodeKind ek = nt_kind(nt, av[0]);
        if (at == TY_UNKNOWN && (ek == NK_HashNode || ek == NK_KeywordHashNode || ek == NK_ArrayNode))
          at = TY_POLY_ARRAY; }
      /* A nullable Integer or Float whose nil flag is set is nil, and nil
         does not convert: CRuby's TypeError, where the nil passed through as
         a number (or, as a Float, raised FloatDomainError on the NaN that
         held it). */
      /* Under --int-overflow=promote the call answers a box (a Float past
         sp_int is a Bignum), and the guard boxes its answer the same way. */
      Repr result = repr_of(c, id);
      TyKind rt9 = result.as_ty;
      if ((at == TY_INT || at == TY_FLOAT) && (rt9 == TY_INT || result.kind == RK_BOXED) &&
          repr_has_opt(c, av[0])) {
        char ref[24];
        buf_puts(b, "({ "); emit_sentinel_bind(c, at, av[0], ref, sizeof ref, b);
        buf_puts(b, "if (!"); emit_slot_truthy(at, ref, b);
        buf_puts(b, ") sp_raise_cls(\"TypeError\", \"can't convert nil into Integer\"); ");
        if (at == TY_INT) buf_printf(b, result.kind == RK_BOXED ? "sp_box_int(%s.v); })" : "%s.v; })", ref);
        else buf_printf(b, result.kind == RK_BOXED ? "sp_poly_flo_domain_ck(%s.v); sp_box_f_to_int(%s.v); })"
                                          : "sp_poly_flo_domain_ck(%s.v); sp_float_fit_i(%s.v); })", ref, ref);
      }
      /* Integer reads the bytes of a String argument, including a
         local holding $& under --int-overflow=promote. */
      else if (at == TY_STRING && repr_of(c, id).kind == RK_BOXED) {   /* promote mode: a Bignum past sp_int */
        buf_puts(b, "sp_str_to_i_promote(");
        emit_expr(c, av[0], b);
        buf_puts(b, ", 0, 1)");
      }
      else if (at == TY_STRING) {
        buf_puts(b, "sp_str_to_i_strict(");
        emit_expr(c, av[0], b);
        buf_puts(b, ")");
      }
      /* a Float truncates, and NaN or an infinity is CRuby's FloatDomainError
         rather than the C cast's undefined value */
      else if (at == TY_FLOAT) {
        int tf = ++g_tmp;
        buf_printf(b, "({ sp_float _t%d = ", tf); emit_expr(c, av[0], b);
        buf_printf(b, repr_of(c, id).kind == RK_BOXED
                        ? "; sp_poly_flo_domain_ck(_t%d); sp_box_f_to_int(_t%d); })"
                        : "; sp_poly_flo_domain_ck(_t%d); sp_float_fit_i(_t%d); })", tf, tf);
      }
      else if (at == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, "), sp_raise_cls(\"TypeError\", \"can't convert nil into Integer\"), (sp_int)0)"); }  /* #2514 */
      else if (at == TY_BIGINT) emit_kconv_call(c, id, av, ac, 1, b);
      /* (boxed, promote mode's: a String past sp_int is a Bignum) */
      else if (at == TY_POLY && repr_of(c, id).kind == RK_BOXED) emit_kconv_call(c, id, av, ac, 1, b);
      else if (at == TY_POLY) { buf_puts(b, "sp_poly_Integer("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      else if (at == TY_INT || at == TY_UNKNOWN) { buf_puts(b, "("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      /* Kernel#Integer converts anything answering #to_int, and a Rational or
         a Complex with no imaginary part are among them (#3888): the Integer
         slot's own conversion, which truncates the Rational exactly where the
         trip through a double lost the low digits of a large one. */
      else if (node_num_own_to_int(c, av[0])) {
        buf_puts(b, "sp_poly_Integer("); emit_boxed(c, av[0], b); buf_puts(b, ")");
      }
      else if (at == TY_RATIONAL || at == TY_COMPLEX) emit_int_expr(c, av[0], b);
      /* a user object converts through its own #to_int, #to_str and #to_i,
         each answer judged by the runtime as CRuby judges it; a class whose
         #to_int or #to_i answers a Bignum types the call as one */
      else if (ty_is_object(at)) {
        /* the strict form never answers nil: its sp_oint unwrapped */
        int ko = repr_of(c, id).as_ty == TY_INT;
        if (ko) buf_puts(b, "sp_oint_arg(");
        emit_kconv_call(c, id, av, ac, 1, b);
        if (ko) buf_puts(b, ")");
      }
      else if (at != TY_NIL && prog_has_root_conv(c, "to_int")) {
        /* (unless the program defines one at the roots, which the runtime calls) */
        buf_puts(b, "sp_poly_Integer("); emit_boxed(c, av[0], b); buf_puts(b, ")");
      }
      else {
        /* an Array, Hash, Range or Symbol has no to_int: CRuby's TypeError,
           not the value reinterpreted as an integer (#3717); nil, true and
           false name themselves, as sp_convert_src_name spells them for the
           boxed path */
        buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
        buf_puts(b, "), sp_raise_cls(\"TypeError\", sp_sprintf(\"can't convert %s into Integer\", sp_convert_src_name(");
        emit_boxed(c, av[0], b);
        buf_puts(b, "))), (sp_int)0)");
      }
      return 1;
    }
    if (ac == 2) {
      TyKind at = repr_of(c, av[0]).as_ty;
      if (at == TY_STRING) {
        int promo = repr_of(c, id).kind == RK_BOXED;   /* promote mode: a Bignum past sp_int */
        buf_puts(b, promo ? "sp_str_to_i_promote(" : "sp_str_to_i_strict_base("); emit_expr(c, av[0], b);
        /* Integer("5", nil) is CRuby's TypeError, not base 0 */
        buf_puts(b, ", "); emit_int_expr(c, av[1], b); buf_puts(b, promo ? ", 1)" : ")");
      }
      /* only a String converts with a base, and whether a boxed value or a
         user object is one -- a plain String, a shared handle, an object's
         #to_str -- the runtime decides, raising CRuby's ArgumentError for
         anything else (#2515) */
      else {
        int ko = repr_of(c, id).as_ty == TY_INT;
        if (ko) buf_puts(b, "sp_oint_arg(");
        emit_kconv_call(c, id, av, ac, 1, b);
        if (ko) buf_puts(b, ")");
      }
      return 1;
    }
    return 0;
  case KCONV_FLOAT:
    if (kconv_noraise && ac == 1) {
      TyKind at0 = repr_of(c, av[0]).as_ty;
      /* every arm answers an sp_ofloat: nil for a rejected value */
      oint_open(c, id, TY_FLOAT, b);
      if (at0 == TY_STRING) { buf_puts(b, "sp_str_to_f_lenient("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      else if (at0 == TY_INT) { buf_puts(b, "sp_ofloat_of((sp_float)("); emit_expr(c, av[0], b); buf_puts(b, "))"); }
      else if (at0 == TY_FLOAT) { buf_puts(b, "sp_ofloat_of("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      else if (ty_is_object(at0) || at0 == TY_POLY || at0 == TY_RATIONAL || at0 == TY_COMPLEX) {
        buf_puts(b, "sp_poly_Float_ex("); emit_boxed(c, av[0], b); buf_puts(b, ", 0)");
      }
      else { buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, "), sp_ofloat_nil())"); }
      oint_close(c, id, b);
      return 1;
    }
    if (ac == 1) {
      TyKind at = repr_of(c, av[0]).as_ty;
      { NodeKind ek = nt_kind(nt, av[0]);
        if (at == TY_UNKNOWN && (ek == NK_HashNode || ek == NK_KeywordHashNode || ek == NK_ArrayNode))
          at = TY_POLY_ARRAY; }
      /* the Float twin of Integer's nullable arm above */
      if ((at == TY_INT || at == TY_FLOAT) && repr_has_opt(c, av[0])) {
        char ref[24];
        buf_puts(b, "({ "); emit_sentinel_bind(c, at, av[0], ref, sizeof ref, b);
        buf_puts(b, "if (!"); emit_slot_truthy(at, ref, b);
        buf_printf(b, ") sp_raise_cls(\"TypeError\", \"can't convert nil into Float\"); (sp_float)%s.v; })", ref);
      }
      else if (at == TY_STRING) { buf_puts(b, "sp_str_to_f_strict("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      else if (at == TY_INT) { buf_puts(b, "((sp_float)("); emit_expr(c, av[0], b); buf_puts(b, "))"); }
      else if (at == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b); buf_puts(b, "), sp_raise_cls(\"TypeError\", \"can't convert nil into Float\"), 0.0)"); }  /* #2514 */
      else if (at == TY_POLY) { buf_puts(b, "sp_poly_Float("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      else if (at == TY_FLOAT || at == TY_UNKNOWN) { buf_puts(b, "("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
      /* Kernel#Float converts anything answering #to_f, and a Rational or a
         Complex with no imaginary part are among them (#3888). */
      else if (at == TY_RATIONAL) {
        buf_puts(b, "sp_rational_to_f("); emit_expr(c, av[0], b); buf_puts(b, ")");
      }
      /* a Complex is Complex#to_f: its real part, or RangeError naming it
         for an imaginary part that is not an exact zero */
      else if (at == TY_COMPLEX) {
        buf_puts(b, "sp_complex_to_f("); emit_expr(c, av[0], b); buf_puts(b, ")");
      }
      /* a user object converts through its own #to_f, the answer judged by
         the runtime as CRuby judges it */
      else if (ty_is_object(at)) {
        /* the strict form never answers nil: its sp_ofloat unwrapped */
        int fo = repr_of(c, id).as_ty == TY_FLOAT;
        if (fo) buf_puts(b, "sp_ofloat_arg(");
        buf_puts(b, "sp_poly_Float_ex("); emit_boxed(c, av[0], b); buf_puts(b, ", 1)");
        if (fo) buf_puts(b, ")");
      }
      else {
        /* a Boolean, Symbol, Array or Hash has no #to_f: CRuby's TypeError,
           not the value reinterpreted as a double (#3888) */
        buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
        buf_puts(b, "), sp_raise_cls(\"TypeError\", sp_sprintf(\"can't convert %s into Float\", sp_convert_src_name(");
        emit_boxed(c, av[0], b);
        buf_puts(b, "))), SP_FLT(0.0))");
      }
      return 1;
    }
    return 0;
  case KCONV_ARRAY: {
    /* an argument already typed as an array is returned as-is (identity and
       element type preserved); a statically scalar argument wraps into a typed
       one-element array (matching the precise inference); everything else
       routes through the runtime coercion, which yields a poly array. */
    TyKind at = repr_as_ty(c, av[0]);
    /* a boxed call answers boxed: an Array as itself, of any kind (a splice may hand a typed value
       where the call is typed boxed, as #each's yield in an Enumerable class) */
    if (repr_as_ty(c, id) == TY_POLY) {
      buf_puts(b, "sp_kernel_array_v("); emit_boxed(c, av[0], b); buf_puts(b, ")");
      return 1;
    }
    /* one that may be nil (a NULL pointer) answers a new [] of its kind */
    if (ty_is_array(at) && emit_kconv_nil_empty(c, av[0], b)) {}
    else if (ty_is_array(at)) emit_expr(c, av[0], b);
    else if (at == TY_RANGE) {
      /* Array(range) enumerates it */
      int tr6 = ++g_tmp;
      buf_printf(b, "({ sp_Range _t%d = ", tr6); emit_expr(c, av[0], b);
      buf_printf(b, "; sp_range_to_ia(_t%d); })", tr6);
    }
    else if (ty_is_hash(at) && ty_hash_cname(at)) {
      /* Array(hash) is the pair list */
      buf_puts(b, "sp_enum_items_from(");
      emit_boxed(c, av[0], b);
      buf_puts(b, ")");
    }
    else if (at == TY_STRING && repr_as_ty(c, id) == TY_POLY_ARRAY) {
      /* The inferred boxed element keeps its shared String handle. */
      int t = ++g_tmp;
      buf_printf(b, "({ sp_String *_t%d = ", t); emit_strbuf_handle_of(c, av[0], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_kernel_array(sp_box_nullable_obj(_t%d, SP_BUILTIN_STRBUF)); })", t, t);
    }
    else if (at == TY_INT || at == TY_FLOAT || at == TY_STRING) {
      const char *ak = array_kind(ty_array_of(at));
      int t = ++g_tmp;
      /* a nullable Integer or Float whose nil flag is set is nil, and
         Array(nil) is empty: the element goes in only when it is one */
      if (at != TY_STRING && repr_has_opt(c, av[0])) {
        char ref[24];
        buf_puts(b, "({ "); emit_sentinel_bind(c, at, av[0], ref, sizeof ref, b);
        buf_printf(b, "sp_%sArray *_t%d = sp_%sArray_new(); SP_GC_ROOT(_t%d); if (", ak, t, ak, t);
        emit_slot_truthy(at, ref, b);
        buf_printf(b, ") sp_%sArray_push(_t%d, %s.v); _t%d; })", ak, t, ref, t);
        return 1;
      }
      buf_printf(b, "({ sp_%sArray *_t%d = sp_%sArray_new(); SP_GC_ROOT(_t%d); ", ak, t, ak, t);
      if (at == TY_STRING && node_may_be_null_nil(c, av[0])) {
        /* a String that may be nil (a NULL handle): Array(nil) is [] */
        int ts = ++g_tmp;
        buf_printf(b, "sp_String *_t%d = ", ts); emit_strbuf_handle_of(c, av[0], b);
        buf_printf(b, "; if (_t%d) ", ts);
        emit_array_entry(b, ak, "push"); buf_printf(b, "(_t%d, _t%d)", t, ts);
      }
      else if (at == TY_STRING) {
        emit_array_entry(b, ak, "push"); buf_printf(b, "(_t%d, ", t);
        emit_strbuf_handle_of(c, av[0], b);
        buf_puts(b, ")");
      }
      else {
        emit_elem_entry(b, 0, array_kind_ty(ak), ak, "push", ""); buf_printf(b, "(_t%d, ", t);
        if (at == TY_INT) emit_int_expr(c, av[0], b); else emit_float_expr(c, av[0], b);
        buf_puts(b, ")");
      }
      buf_printf(b, "; _t%d; })", t);
    }
    else if (ty_is_object(at) && emit_kconv_obj_nil(c, av[0], ty_object_class(at), "to_ary", "to_a", 1, b)) {}
    /* Kernel#Array asks the object for #to_ary, then #to_a (#3721) */
    else if (ty_is_object(at) &&
             (cplan_implied_target(c, id, av[0], ty_object_class(at), "to_ary", 0, NULL) >= 0 ||
              cplan_implied_target(c, id, av[0], ty_object_class(at), "to_a", 0, NULL) >= 0)) {
      int acid = ty_object_class(at);
      const char *anm = cplan_implied_target(c, id, av[0], acid, "to_ary", 0, NULL) >= 0 ? "to_ary" : "to_a";
      MethodLookup aml = { .def_class = -1 };
      int ami = cplan_implied_target(c, id, av[0], acid, anm, 0, &aml), adef = aml.def_class;
      /* a method typed to answer no Array (a String, a poly value, nil among
         its answers) is asked by the runtime, which raises CRuby's TypeError
         for an answer that is no Array and tries to_a for nil; and a method
         with a parameter is called by the runtime's hook, which fills its
         defaults or raises CRuby's ArgumentError for one it cannot fill */
      if (!ty_is_array((TyKind)c->scopes[ami].ret) || c->scopes[ami].nparams != 0 || kconv_cond_made(c, ami) ||
          cplan_conv_by_hook(c, id, av[0], acid, anm)) {
        buf_puts(b, "sp_kernel_array("); emit_boxed(c, av[0], b); buf_puts(b, ")");
        return 1;
      }
      Buf as = {0}, abox = {0};
      if (expr_is_held_ref(c, av[0])) {
        emit_expr(c, av[0], &as);
        if (emit_arm_self_boxed(c, acid, adef, as.p, 0, &abox)) buf_printf(b, "%s(%s", mc_method(c, &c->scopes[ami]), abox.p);
        else buf_printf(b, "%s((sp_%s *)(%s)", mc_method(c, &c->scopes[ami]), c->classes[adef].c_name, as.p);
        buf_printf(b, "%s)", kconv_blk_arg(c, ami));
      }
      else {
        /* rooted, as Kernel#String roots its #to_str receiver */
        char tv[24];
        snprintf(tv, sizeof tv, "_t%d", ++g_tmp);
        buf_printf(b, "({ sp_%s *%s = (sp_%s *)(", c->classes[adef].c_name, tv, c->classes[adef].c_name);
        emit_expr(c, av[0], b);
        int bx = emit_arm_self_boxed(c, acid, adef, tv, 0, &abox);
        buf_printf(b, "); SP_GC_ROOT(%s); %s(%s%s); })", tv, mc_method(c, &c->scopes[ami]), bx ? abox.p : tv, kconv_blk_arg(c, ami));
      }
      free(as.p); free(abox.p);
    }
    /* (a yield typed by the program block, inlined with a block that answers nil: the call keeps its kind) */
    else if (at == TY_NIL && ty_is_array(repr_as_ty(c, id)) && repr_as_ty(c, id) != TY_POLY_ARRAY) {
      buf_puts(b, "({ "); emit_expr_for_effect(c, av[0], b);
      buf_printf(b, "; sp_%sArray_new(); })", array_kind(repr_as_ty(c, id)));
    }
    else { buf_puts(b, "sp_kernel_array("); emit_boxed(c, av[0], b); buf_puts(b, ")"); }
    return 1;
  }
  case KCONV_HASH: {
    /* Kernel#Hash: nil or [] -> {}, a Hash is returned as-is, anything else is
       a TypeError (unlike Array, no per-element wrapping). */
    Repr ar = repr_of(c, av[0]);
    TyKind at = ar.as_ty;
    int empty_arr_lit = 0;
    if (nt_kind(nt, av[0]) == NK_ArrayNode) {
      int _en = 0; nt_arr(nt, av[0], "elements", &_en);
      empty_arr_lit = (_en == 0);
    }
    /* `{}` types as no hash variant at all, so the hash test below missed it
       and an empty Hash literal was rejected as unconvertible (#3746) */
    if (nt_type(nt, av[0]) &&
        (nt_is_hash_kind(nt_kind(nt, av[0])))) {
      int _hn = 0; nt_arr(nt, av[0], "elements", &_hn);
      if (_hn == 0) empty_arr_lit = 1;
    }
    /* a Hash is itself; one that may be nil (a NULL pointer, such as a
       parameter whose default is nil) answers a new {} of its kind */
    if (ty_is_hash(at) && emit_kconv_nil_empty(c, av[0], b)) {}
    else if (ty_is_hash(at)) { emit_expr(c, av[0], b); }
    /* a Hash subclass instance is itself (kconv_hash_kind types it poly);
       only a nil answers a new {} */
    else if (ty_is_object(at) && comp_ary_is_hash(c, ty_object_class(at))) {
      int th = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, av[0], th, " ", b);
      buf_printf(b, "_t%d.tag == SP_TAG_NIL ? sp_box_obj(sp_PolyPolyHash_new(), SP_BUILTIN_POLY_POLY_HASH) : _t%d; })", th, th);
    }
    else if (ty_is_object(at) && emit_kconv_obj_nil(c, av[0], ty_object_class(at), "to_hash", NULL, 0, b)) {}
    /* an object answers through its own #to_hash (#3721) */
    else if (ty_is_object(at) &&
             cplan_implied_target(c, id, av[0], ty_object_class(at), "to_hash", 0, NULL) >= 0) {
      int hci = ty_object_class(at);
      MethodLookup hml = { .def_class = -1 };
      int hmi = cplan_implied_target(c, id, av[0], hci, "to_hash", 0, &hml), hdef = hml.def_class;
      if (cplan_hash_conv_at_run(c, hmi) || cplan_conv_by_hook(c, id, av[0], hci, "to_hash")) {
        buf_puts(b, "sp_kernel_hash("); emit_boxed(c, av[0], b); buf_puts(b, ")");
        return 1;
      }
      int hfn = scope_unspliced_fn(c, hmi);   /* (a yielding one's clone, given no block) */
      if (hfn < 0 || c->scopes[hfn].ret != c->scopes[hmi].ret) {
        refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
        return 0;
      }
      if (hfn == hmi && sp_streq(c->scopes[hmi].name, "to_hash")) buf_printf(b, "sp_%s_to_hash(", c->classes[hdef].c_name);
      else { buf_puts(b, mc_method(c, &c->scopes[hfn])); buf_puts(b, "("); }
      Buf hs = {0}, hbox = {0};
      emit_expr(c, av[0], &hs);
      const char *blk = kconv_blk_arg(c, hfn);
      if (emit_arm_self_boxed(c, hci, hdef, hs.p, 0, &hbox)) buf_printf(b, "%s%s)", hbox.p, blk);
      else buf_printf(b, "(sp_%s *)(%s)%s)", c->classes[hdef].c_name, hs.p, blk);
      free(hs.p); free(hbox.p);
    }
    else if (cplan_hash_conv_roots(c, id, av[0], at)) { buf_puts(b, "sp_kernel_hash("); emit_boxed(c, av[0], b); buf_puts(b, ")"); }
    else if (at == TY_NIL || empty_arr_lit) {
      /* result type is TY_POLY_POLY_HASH: emit the raw hash pointer */
      buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
      buf_puts(b, "), sp_PolyPolyHash_new())");
    }
    else if (ar.kind == RK_BOXED) { buf_puts(b, "sp_kernel_hash("); emit_expr(c, av[0], b); buf_puts(b, ")"); }
    else { buf_puts(b, "((void)sp_kernel_hash("); emit_boxed(c, av[0], b); buf_puts(b, "), sp_PolyPolyHash_new())"); }
    return 1;
  }
  default: return 0;
  }
}

/* Kernel#format and #sprintf (BOPE_KERNEL_FORMAT) */
int emit_op_kernel_format(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id;
  if (!kernel_fn_reaches(c, id, x->recv, x->name)) return 0;
  int args = nt_ref(nt, id, "arguments");
  int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  if (ac == 1 &&
      nt_kind(nt, av[0]) == NK_SplatNode) {
    /* format(*args): the array's head is the format string */
    int sfx = nt_ref(nt, av[0], "expression");
    if (sfx >= 0) {
      buf_puts(b, "sp_str_format_splat(");
      emit_boxed(c, sfx, b);
      buf_puts(b, ")");
      return 1;
    }
  }
  /* format() with no format string: CRuby's ArgumentError. `Kernel.format`
     reaches here bare (desugar_kernel_recv), as does the arm a boxed
     receiver's `x.format` takes for a Kernel value read in the program
     (desugar_class_value_builtin_cmethod); it was refused, and the refusal
     took the whole statement with it */
  if (ac == 0) {
    TyKind ft = repr_as_ty(c, id);
    if (ft == TY_UNKNOWN || ft == TY_VOID) ft = TY_STRING;
    buf_printf(b, "(sp_raise_cls(\"ArgumentError\", \"too few arguments\"), %s)", default_value_from_compiler(c, ft));
    return 1;
  }
  /* `format(*args)`: the format is the splat's first element (as printf's, codegen_stmt.c) */
  if (nt_kind(c->nt, av[0]) == NK_SplatNode) {
    int tpa = ++g_tmp, tfv = ++g_tmp;
    buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); ", tpa, tpa);
    emit_push_format_arg_list(c, av, ac, tpa, b);
    buf_printf(b, "if (_t%d->len == 0) sp_raise_cls(\"ArgumentError\", \"too few arguments\"); ", tpa);
    buf_printf(b, "sp_RbVal _t%d = sp_PolyArray_shift(_t%d); SP_GC_ROOT_RBVAL(_t%d); ", tfv, tpa, tfv);
    buf_printf(b, "sp_str_format_polyarr(sp_poly_arg_str_chk(_t%d), _t%d); })", tfv, tpa);
    return 1;
  }
  /* format(fmt, *args) -> sp_str_format_polyarr(fmt, poly_arr) */
  int tf = ++g_tmp, ta = ++g_tmp;
  /* Emit the format into a local buffer BEFORE opening the `const char
     *_t =` line: a format that is itself a call rooting its operands
     pushes those statements to g_pre, which must land ahead of this
     declaration, not inside its initializer (the args below do the same,
     #1498 / #1508). */
  Buf fb; memset(&fb, 0, sizeof fb);
  emit_str_expr(c, av[0], &fb);
  emit_indent(g_pre, g_indent);
  /* rooted too: a #to_str's answer lives on the heap, and every arg
     below boxes */
  emit_root_cstr(g_pre, tf, fb.p ? fb.p : "", "\n");
  free(fb.p);
  emit_pre_format_args(c, av, ac, ta);
  /* a nil format is CRuby's TypeError. The check sits at the call site, as
     String#%'s does (codegen_call_string.c): sp_str_format_polyarr's body is
     optcarrot-layout-sensitive. Only a format whose representation may be nil
     (repr_of's may_nil) is checked. */
  if (!repr_of(c, av[0]).may_nil)
    buf_printf(b, "%s(_t%d, _t%d)", str_format_fn(c, av[0]), tf, ta);
  else
    buf_printf(b, "%s(sp_str_arg_not_nil(_t%d), _t%d)", str_format_fn_lit(NULL), tf, ta);
  return 1;
  return 0;
}

/* Kernel#rand and #srand (BOPE_KERNEL_RAND) */
int emit_op_kernel_rand(Compiler *c, const BopCtx *x, Buf *b) {
  enum { KRAND_NONE = 0, KRAND_RAND, KRAND_SRAND };
  static const KernelOpRow k_rand_ops[] = {
    {"rand",  KRAND_RAND},
    {"srand", KRAND_SRAND},
  };
  const NodeTable *nt = c->nt;
  int id = x->id;
  const char *name = x->name;
  if (!kernel_fn_reaches(c, id, x->recv, name)) return 0;
  uint8_t op = KERNEL_OP_FIND(k_rand_ops, name);
  if (!op) return 0;
  int args = nt_ref(nt, id, "arguments");
  int ac = 0; const int *av = args >= 0 ? nt_arr(nt, args, "arguments", &ac) : NULL;
  switch (op) {
  case KRAND_RAND: {
    if (ac == 0) { buf_puts(b, "sp_krand_float()"); return 1; }
    Repr a0r = repr_of(c, av[0]);
    if (a0r.range == TY_FLOAT) {   /* rand(1.0..10.0) -> Float, or nil if empty */
      int tr = ++g_tmp;
      buf_printf(b, "({ sp_FloatRange _t%d = ", tr); emit_expr(c, av[0], b);
      buf_printf(b, "; sp_rand_frange_v(sp_random_default_get(), _t%d, 1); })", tr);
      return 1;
    }
    if (a0r.range == TY_INT) {
      NodeKind atype_k = nt_kind(nt, av[0]);
      int islit = atype_k == NK_RangeNode;
      int lo = islit ? nt_ref(nt, av[0], "left") : -1;
      int hi = islit ? nt_ref(nt, av[0], "right") : -1;
      /* an endless/beginless range has no finite span -> Errno::EDOM (#2544) */
      if (islit && (lo < 0 || hi < 0)) {
        buf_puts(b, "(sp_raise_cls(\"Errno::EDOM\", \"Domain error - rand\"), (sp_int)0)");
        return 1;
      }
      /* either bound a Float draws a Float; an Integer begin keeps the end
         as written (sp_range_end_num) */
      int is_float = (lo >= 0 && repr_as_ty(c, lo) == TY_FLOAT) || (hi >= 0 && repr_as_ty(c, hi) == TY_FLOAT);
      int is_const_int = islit && !is_float && lo >= 0 && hi >= 0 &&
          nt_kind(nt, lo) == NK_IntegerNode &&
          nt_kind(nt, hi) == NK_IntegerNode;
      /* a statically empty/reversed int range -> nil (#2519) */
      if (is_const_int) {
        long long lov = nt_int(nt, lo, "value", 0);
        long long hiv = nt_int(nt, hi, "value", 0);
        int excl = nt_range_excl(nt, av[0]);
        if (excl ? hiv <= lov : hiv < lov) { buf_puts(b, "sp_box_nil()"); return 1; }
      }
      int tr = ++g_tmp;
      buf_printf(b, "({ sp_Range _t%d = ", tr); emit_expr(c, av[0], b); buf_puts(b, "; ");
      if (is_const_int)
        buf_printf(b, "sp_Random_rand_range(sp_random_default_get(), _t%d); })", tr);
      else
        /* a range with non-literal or Float ends can be empty at run time ->
           nil, like CRuby, open -> Errno::EDOM, and an end written as a
           Float draws a Float: the result is a poly (#3221, sp_rand_range_v) */
        buf_printf(b, "sp_rand_range_v(sp_random_default_get(), _t%d, 1); })", tr);
      return 1;
    }
    /* rand(int): 0 behaves like rand() (a Float in [0,1)); a nonzero magnitude
       gives an Integer in [0, |n|) (#2518). A literal folds to the exact form.
       Not a literal past the TARGET's Integer, though: on a 32-bit build
       `rand(0x100000000)` is a Bignum bound, which the analyzer types
       TY_BIGINT, and folding it here emitted sp_krand_below of the saturated
       sp_int -- so `rand(0x100000000).to_s(36)` (CRuby's own Dir::Tmpname
       shape) fed an sp_int to sp_bigint_to_s_base and the C build stopped.
       Fall through to the Bignum arm below, which the 64-bit build already
       takes for a literal past int64. */
    if (nt_kind(nt, av[0]) == NK_IntegerNode &&
        !repr_of(c, av[0]).big) {
      long long v = nt_int(nt, av[0], "value", 0);
      if (v == 0) { buf_puts(b, "sp_krand_float()"); return 1; }
      long long m = v < 0 ? -v : v;
      buf_printf(b, "sp_krand_below(%lldLL)", m);
      return 1;
    }
    /* A Float bound truncates to an integer (rand(3.5) draws over [0,3)), but
       a non-finite bound (Infinity/NaN) raises FloatDomainError rather than
       casting garbage to an integer (#3049); evaluate into a double first so
       the finiteness check precedes the narrowing cast. */
    if (repr_as_ty(c, av[0]) == TY_FLOAT) {
      buf_puts(b, "sp_rand_poly(sp_random_default_get(), sp_box_float(");
      emit_float_expr(c, av[0], b);
      buf_puts(b, "), 1)");
      return 1;
    }
    /* rand(Bignum bound): a uniform Bigint in [0, |bound|) off the shared
       default stream (#3058) */
    if (repr_of(c, av[0]).big) {
      buf_puts(b, "sp_bigint_rand(sp_random_default_get(), sp_bigint_abs_v(");
      emit_expr(c, av[0], b); buf_puts(b, "))");
      return 1;
    }
    /* a boxed argument draws by its run-time kind: a Range or Float Range
       held in a mixed slot was converted to an Integer bound and raised;
       an Integer that can be nil draws a Float for nil, as rand() does.
       (A public_send that reaches this arm is one whose privacy raise the
       owner cannot name for the self it runs on: an instance_eval arm's
       builtin value, or a call ahead of a late def of the name. It keeps
       master's conversion, a TypeError for nil, until the raise renders
       there.) */
    if (node_num_own_to_int(c, av[0])) {
      buf_puts(b, "sp_rand_poly(sp_random_default_get(), "); emit_boxed(c, av[0], b); buf_puts(b, ", 1)");
      return 1;
    }
    ReprKind a0k = repr_of(c, av[0]).kind;
    if (a0k == RK_BOXED || (a0k == RK_OPT && !nt_vis_enforce(nt, id))) {
      buf_puts(b, "sp_rand_poly(sp_random_default_get(), "); emit_boxed(c, av[0], b); buf_puts(b, ", 1)");
      return 1;
    }
    /* a dynamic Integer argument may be 0 at run time (a Float [0,1)) or
       nonzero (an Integer [0,|n|)), so the result is boxed and chosen at
       run time (#2549). */
    int tn = ++g_tmp;
    buf_printf(b, "({ sp_int _t%d = ", tn);
    emit_int_expr(c, av[0], b);
    buf_printf(b, "; _t%d == INTPTR_MIN"
                  " ? sp_rand_poly(sp_random_default_get(), sp_box_int(_t%d), 1)"
                  " : (_t%d == 0"
                  " ? sp_box_float(sp_krand_float())"
                  " : sp_box_int(sp_krand_below(_t%d < 0 ? -_t%d : _t%d))); })",
               tn, tn, tn, tn, tn, tn);
    return 1;
  }
  case KRAND_SRAND:
    /* srand returns the PREVIOUS seed (#2517). */
    if (ac == 0) { buf_puts(b, "sp_kernel_srand(sp_Random_new_seed())"); return 1; }
    buf_puts(b, "sp_kernel_srand("); emit_seed_expr(c, av[0], b); buf_puts(b, ")");
    return 1;
  default: return 0;
  }
}

/* Kernel#fork, #at_exit, #sleep, #exit, #exit! and #abort (BOPE_KERNEL_PROCESS) */
int emit_op_kernel_process(Compiler *c, const BopCtx *x, Buf *b) {
  enum {
    KPROC_NONE = 0, KPROC_FORK, KPROC_AT_EXIT, KPROC_SLEEP,
    KPROC_EXIT, KPROC_EXIT_BANG, KPROC_ABORT
  };
  static const KernelOpRow k_proc_ops[] = {
    {"fork",    KPROC_FORK},
    {"at_exit", KPROC_AT_EXIT},
    {"sleep",   KPROC_SLEEP},
    {"exit",    KPROC_EXIT},
    {"exit!",   KPROC_EXIT_BANG},
    {"abort",   KPROC_ABORT},
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc = x->argc;
  const char *name = x->name;
  uint8_t op = KERNEL_OP_FIND(k_proc_ops, name);
  if (!op) return 0;
  const int *argv = call_args(nt, id, &argc);
  switch (op) {
  case KPROC_FORK:
    if (recv >= 0) return 0;
    /* fork { ... }: the block runs in the child, as the proc it is
       (sp_kernel_fork_blk); the parent's value is the child's pid */
    if (nt_ref(nt, id, "block") >= 0) {
      buf_puts(b, "sp_kernel_fork_blk(");
      if (!emit_forwarded_proc_arg(c, nt_ref(nt, id, "block"), b)) emit_proc_literal(c, id, b);
      buf_puts(b, ")");
      return 1;
    }
    /* fork with no block: both processes go on from the call; the parent
       is handed the child's pid, the child nil (sp_kernel_fork_plain) */
    if (argc == 0 && !cplan_kernel_owned(c, id, g_cg.self.ie_class_id, g_cg.self.emitting_class_id)) {
      buf_puts(b, "sp_kernel_fork_plain()");
      return 1;
    }
    return 0;

  case KPROC_AT_EXIT: {
    /* at_exit { ... } -> register the block as a Proc; sp_at_exit_run runs
       the hooks in reverse order, from main()'s tail and from every other path
       that ends the program. The registration expression evaluates to the proc;
       sp_at_exit_push locks the table in the threaded build. */
    /* `END { }` (the parser's at_exit marked end_once) is Kernel's whatever
       the program defines, and registers its block the first time it runs
       only, as CRuby does */
    if (recv >= 0 || nt_ref(nt, id, "block") < 0) return 0;
    int end_once = nt_int(nt, id, "end_once", 0);
    g_cgp.needs_at_exit = 1;
    int to = end_once ? ++g_tmp : 0;
    /* END's value is nil: the registering expression is run for its effect.
       The first-time flag is swapped atomically, so two threads that run
       the same END register it once */
    if (end_once) buf_printf(b, "({ static int _t%d; if (!SP_ATOMIC_EXCHANGE(&_t%d, 1, __ATOMIC_ACQ_REL)) { ", to, to);
    buf_puts(b, "sp_at_exit_push(");
    /* (`at_exit(&pr)` registers the Proc the expression holds, not a block of its own;
       a spliced method's `&b` is the block its caller handed it, or none) */
    int ablk0 = nt_ref(nt, id, "block"), ablk = resolve_forwarded_block(c, ablk0);
    const char *afwd = forwarded_real_proc(ablk0, ablk);
    if (ablk < 0) buf_puts(b, afwd ? afwd : "NULL");
    else if (ablk != ablk0) { if (!emit_forwarded_proc_arg(c, ablk, b)) emit_proc_literal(c, ablk, b); }
    else if (!emit_forwarded_proc_arg(c, ablk0, b)) emit_proc_literal(c, id, b);
    buf_puts(b, ")");
    if (end_once) buf_puts(b, "; } 0; })");
    return 1;
  }

  case KPROC_SLEEP: {
    /* sleep(seconds) / Kernel.sleep(seconds) / ::Kernel.sleep(seconds) */
    if (recv >= 0 &&
        !(nt_type(nt, recv) &&
          nt_is_const_ref_kind(nt_kind(nt, recv)) &&
          nt_name_is(nt, recv, SYM_KERNEL)))
      return 0;
    /* a bare sleep, and sleep(nil), sleep until Thread#wakeup */
    if (argc == 0) { buf_puts(b, "(sp_sleep_forever(), (sp_int)0)"); return 1; }
    Repr sr = repr_of(c, argv[0]);
    TyKind st = sr.as_ty;
    if (st == TY_NIL) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "), sp_sleep_forever(), (sp_int)0)");
      return 1;
    }
    buf_puts(b, "((void)sp_sleep(");
    if (sr.kind == RK_OPT && (st == TY_INT || st == TY_FLOAT)) {   /* a nullable number: its nil sleeps until #wakeup, as a literal nil does */
      int tn = ++g_tmp;
      buf_printf(b, "({ %s _t%d = ", st == TY_INT ? "sp_oint" : "sp_ofloat", tn); emit_oint_expr(c, argv[0], st, b);
      buf_printf(b, "; _t%d.nil ? (sp_sleep_forever(), SP_FLT(0.0)) : (sp_float)_t%d.v; })", tn, tn);
    }
    else if (st == TY_INT) { buf_puts(b, "(sp_float)"); emit_expr(c, argv[0], b); }
    else if (sr.kind == RK_BOXED) {   /* a boxed nil sleeps until #wakeup, as a literal nil does */
      int tn = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", tn); emit_expr(c, argv[0], b);
      buf_printf(b, "; _t%d.tag == SP_TAG_NIL ? (sp_sleep_forever(), SP_FLT(0.0))"
                 " : _t%d.tag == SP_TAG_BIGINT ? (sp_raise_cls(\"RangeError\", \"bignum too big to convert into 'long'\"), SP_FLT(0.0))"
                 " : sp_poly_time_interval(_t%d); })", tn, tn, tn);
    }
    else if (st == TY_BIGINT) {   /* (one of a small value is an Integer's) */
      int tn = ++g_tmp;
      buf_printf(b, "({ sp_float _t%d = ", tn); emit_float_expr(c, argv[0], b);
      buf_printf(b, "; if (_t%d >= 9223372036854775808.0 || _t%d < -9223372036854775808.0)"
                    " sp_raise_cls(\"RangeError\", \"bignum too big to convert into 'long'\"); _t%d; })", tn, tn, tn);
    }
    else if (st == TY_BOOL) {
      buf_puts(b, "({ sp_raise_cls(\"TypeError\", (");
      emit_expr(c, argv[0], b);
      buf_puts(b, ") ? \"can't convert TrueClass into time interval\""
                  " : \"can't convert FalseClass into time interval\"); 0.0; })");
    }
    else if (st != TY_FLOAT && conv_cls_name_of(c, st)) {
      /* rb_time_interval's wording, which names the class -- not the Float
         slot's ("can't convert String into time interval") */
      if (sr.kind == RK_PTR) {   /* a pointer slot holding nil sleeps until #wakeup */
        int tn = ++g_tmp;
        buf_printf(b, "({ const void *_t%d = (const void *)(", tn); emit_expr(c, argv[0], b);
        buf_printf(b, "); _t%d ? (sp_raise_cls(\"TypeError\", \"can't convert %s into time interval\"), 0.0) : (sp_sleep_forever(), 0.0); })",
                   tn, conv_cls_name_of(c, st));
      }
      else {
        buf_puts(b, "({ (void)("); emit_expr_for_effect(c, argv[0], b);
        buf_printf(b, "); sp_raise_cls(\"TypeError\", \"can't convert %s into time interval\"); 0.0; })",
                   conv_cls_name_of(c, st));
      }
    }
    else emit_float_expr(c, argv[0], b);
    buf_puts(b, "), (sp_int)0)");
    return 1;
  }

  case KPROC_EXIT:
  case KPROC_EXIT_BANG: {
    /* A bare `exit` inside a class that defines its own `exit` reader/method is
       that member, not Kernel#exit (Ruby's implicit-self dispatch prefers the
       defined method) -- fall through to the normal resolution (#3207). */
    if (recv >= 0) return 0;
    Scope *xsc = comp_scope_of(c, id);
    int xcls = xsc ? xsc->class_id : -1;
    if (xcls >= 0 && call_answers(c, id, xcls, name, 0, NULL)) return 0;
    /* exit raises a rescuable SystemExit (#2761); exit! terminates directly.
       A boolean status maps true -> 0, false -> 1, as in CRuby; none is 0
       for exit and 1 for exit!. */
    const char *xfn = op == KPROC_EXIT_BANG ? "exit" : "sp_exit_raise";
    if (argc == 0) { buf_printf(b, "({ %s(%d); (sp_int)0; })", xfn, op == KPROC_EXIT_BANG); return 1; }
    /* a poly status (e.g. a widened attr read or poly-hash get) must be
       unboxed -- (int)(sp_RbVal) is a struct cast, a cc error. */
    Repr xr = repr_of(c, argv[0]);
    TyKind xt = xr.as_ty;
    if (xr.kind == RK_BOXED) { buf_printf(b, "({ %s(sp_poly_exit_status(", xfn); emit_expr(c, argv[0], b); buf_puts(b, ")); (sp_int)0; })"); }
    else if (xt == TY_BOOL) { buf_printf(b, "({ %s((", xfn); emit_expr(c, argv[0], b); buf_puts(b, ") ? 0 : 1); (sp_int)0; })"); }
    else { buf_printf(b, "({ %s((int)(", xfn); emit_int_expr(c, argv[0], b); buf_puts(b, ")); (sp_int)0; })"); }
    return 1;
  }

  case KPROC_ABORT:
    if (recv >= 0) return 0;
    /* abort raises a rescuable SystemExit(1) after writing the message to
       stderr (#3077) */
    buf_puts(b, "({ ");
    emit_abort_call(c, argc >= 1 ? argv[0] : -1, b);
    buf_puts(b, "; (sp_int)0; })");
    return 1;

  default: return 0;
  }
}

/* Kernel#select, #gets, #readline and #readlines (BOPE_KERNEL_INPUT) */
int emit_op_kernel_input(Compiler *c, const BopCtx *x, Buf *b) {
  enum { KIN_NONE = 0, KIN_SELECT, KIN_GETS, KIN_READLINE, KIN_READLINES };
  static const KernelOpRow k_input_ops[] = {
    {"select",    KIN_SELECT},
    {"gets",      KIN_GETS},
    {"readline",  KIN_READLINE},
    {"readlines", KIN_READLINES},
  };
  int id = x->id, recv = x->recv, argc = x->argc;
  const char *name = x->name;
  uint8_t op = KERNEL_OP_FIND(k_input_ops, name);
  if (!op) return 0;
  const int *argv = call_args(c->nt, id, &argc);
  /* Kernel's private select is IO.select, after user methods (Kernel.select
     reaches here bare: desugar_kernel_recv drops the receiver). */
  if (op == KIN_SELECT)
    return recv < 0 ? emit_io_select(c, argc, argv, b) : 0;

  if (!kernel_fn_reaches(c, id, recv, name)) return 0;
  /* Kernel#readlines is ARGF.readlines: every line left, under the
     separator, limit and chomp: it is given */
  if (op == KIN_READLINES) {
    if (!emit_argf_line_args(c, name, argc, argv, b)) buf_puts(b, "sp_argf_readlines()");
    return 1;
  }
  /* Kernel#gets reads the next line of ARGF, as `ARGF.gets` does; nil at
     end of input. Only the bare form (a separator, limit or `chomp:`
     would be dropped here), and only in the programs comp_bare_gets_is_argf
     admits (a send's, cplan_send_kernel_fn, on a receiver with Kernel):
     inference reads the same answer, so the two never disagree. */
  if (argc != 0 || !comp_bare_gets_is_argf(c, id, cplan_send_kernel_fn(c, id))) return 0;
  switch (op) {
  case KIN_GETS:
    buf_puts(b, "sp_argf_gets()");
    return 1;
  case KIN_READLINE: {
    /* Kernel#readline is ARGF.readline: the same line, and EOFError where
       gets answers nil (#7201) */
    int tl = ++g_tmp;
    buf_printf(b, "({ const char *_t%d = sp_argf_gets(); if (!_t%d) sp_raise_cls(\"EOFError\", \"end of file reached\"); _t%d; })",
               tl, tl, tl);
    return 1;
  }
  default: return 0;
  }
}

/* Kernel#global_variables: the supported builtin globals, then every
   other global the program writes (a read or a write of it, or the new
   name of an `alias $new $old`), each once, as Symbols in a new Array.
   The list is fixed at compile time, so a name is listed whether or not
   its assignment has run. The builtin globals a read of which spinel
   refuses ($-0, $-F, $-W, $-a, $-l, $-p, $., $<, $=, $> and $@) are
   left out, as docs/limitations.md says. */
static int emit_global_variables(Compiler *c, Buf *b) {
  static const char *const builtin[] = {
    "$!", "$\"", "$$", "$&", "$'", "$*", "$+", "$,", "$-d", "$-i", "$-v", "$-w",
    "$/", "$0", "$:", "$;", "$?", "$DEBUG", "$FILENAME", "$LOADED_FEATURES",
    "$LOAD_PATH", "$PROGRAM_NAME", "$VERBOSE", "$\\", "$_", "$`", "$stderr",
    "$stdin", "$stdout", "$~", "$-I", NULL
  };
  static const char *const refused[] = {
    "$-0", "$-F", "$-W", "$-a", "$-l", "$-p", "$.", "$<", "$=", "$>", "$@", NULL
  };
  const NodeTable *nt = c->nt;
  const char **names = NULL;
  int n = 0, cap = 0;
  for (int i = 0; builtin[i]; i++) {
    if (n == cap) { cap = cap ? cap * 2 : 64; names = sp_xrealloc(names, sizeof *names * (size_t)cap); }
    names[n++] = builtin[i];
  }
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    const char *nm = NULL;
    if (k == NK_GlobalVariableReadNode || k == NK_GlobalVariableWriteNode ||
        k == NK_GlobalVariableOperatorWriteNode || k == NK_GlobalVariableTargetNode ||
        k == NK_GlobalVariableOrWriteNode || k == NK_GlobalVariableAndWriteNode)
      nm = nt_str(nt, id, "name");
    else if (k == NK_AliasGlobalVariableNode) {
      int nw = nt_ref(nt, id, "new_name");
      nm = nw >= 0 ? nt_str(nt, nw, "name") : NULL;
    }
    if (!nm || nm[0] != '$' || !strncmp(nm, "$__spinel", 9)) continue;
    int seen = 0;
    for (int i = 0; refused[i] && !seen; i++) seen = sp_streq(nm, refused[i]);
    for (int i = 0; i < n && !seen; i++) seen = sp_streq(nm, names[i]);
    if (seen) continue;
    if (n == cap) { cap = cap ? cap * 2 : 64; names = sp_xrealloc(names, sizeof *names * (size_t)cap); }
    names[n++] = nm;
  }
  int t = ++g_tmp;
  buf_puts(b, "({ ");
  emit_root_new(b, "sp_PolyArray", t, " ");
  for (int i = 0; i < n; i++) {
    buf_printf(b, "sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", t);
    emit_str_literal(b, names[i]);
    buf_puts(b, "))); ");
  }
  buf_printf(b, "_t%d; })", t);
  free(names);
  return 1;
}

/* Kernel#__dir__, #__method__, #__callee__, #block_given?, #global_variables,
   #freeze and #frozen? (BOPE_KERNEL_INTROSPECT) */
int emit_op_kernel_introspect(Compiler *c, const BopCtx *x, Buf *b) {
  enum {
    KINT_NONE = 0, KINT_DIR, KINT_METHOD, KINT_CALLEE,
    KINT_FREEZE, KINT_FROZEN_P, KINT_BLOCK_GIVEN_P, KINT_GLOBAL_VARIABLES
  };
  static const KernelOpRow k_introspect_ops[] = {
    {"__dir__",          KINT_DIR},
    {"__method__",       KINT_METHOD},
    {"__callee__",       KINT_CALLEE},
    {"freeze",           KINT_FREEZE},
    {"frozen?",          KINT_FROZEN_P},
    {"block_given?",     KINT_BLOCK_GIVEN_P},
    {"global_variables", KINT_GLOBAL_VARIABLES},
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv;
  const char *name = x->name;
  uint8_t op = KERNEL_OP_FIND(k_introspect_ops, name);
  switch (op) {
  case KINT_DIR: {
    /* __dir__ -> the source file's directory (compile-time literal, mirroring
       the legacy generator). */
    if (recv >= 0) return 0;
    /* a required file's own directory, which the parser stamped (#4839) */
    char dir[1024];
    an_node_dir(nt, id, dir, sizeof dir);
    char mapped[SP_OUT_PATH_MAX];
    emit_str_literal(b, codegen_out_path(dir, mapped, sizeof mapped));
    return 1;
  }

  case KINT_METHOD:
  case KINT_CALLEE: {
    /* __method__ / __callee__ -> the enclosing method's name as a symbol
       (nil at the top level) */
    if (recv >= 0) return 0;
    Scope *s = comp_scope_of(c, id);
    /* __callee__ names the ALIAS the call spelled, which only the call site
       knows: an alias shares the definition's one function. The prologue took
       the channel; fall back to the definition's name when nothing wrote it
       (a direct call, or a path with no write). __method__ always answers the
       definition's name (#3729). */
    /* (a method a prepend or an extend moved behind another of its name
       runs under a shadow name, `__prep 0 go`: the name as written) */
    /* (and one an alias captured ahead of a redefinition runs under the
       alias, alias_capture_earlier_def: the name its def has) */
    const char *mn = s ? comp_scope_def_name(c, s) : NULL;
    /* (a proc form's name carries its "#pf" mark for super, comp_scope_def_name:
       the method's name is the one written, as CRuby answers it through
       `target.send(name, &block)`) */
    char pfb[320];
    size_t mnl = mn ? strlen(mn) : 0;
    if (s && s->is_proc_form && mnl > 3 && strcmp(mn + mnl - 3, "#pf") == 0) {
      snprintf(pfb, sizeof pfb, "%.*s", (int)(mnl - 3), mn);
      mn = pfb;
    }
    /* (a method an alias of an inherited def made runs under the alias's
       own name, which no call site writes: the scope's) */
    if (mn && mn[0] && op == KINT_CALLEE) {
      const char *base = s->def_node >= 0 && !s->alias_of ? nt_str(c->nt, s->def_node, "cond_base") : NULL;
      buf_printf(b, "(_sp_cal ? sp_sym_intern(_sp_cal) : (sp_sym)%d)", comp_sym_intern(c, base ? base : comp_scope_user_name(s)));
    } else if (mn && mn[0]) buf_printf(b, "(sp_sym)%d", comp_sym_intern(c, mn));
    else buf_puts(b, "sp_box_nil()");
    return 1;
  }

  case KINT_FREEZE:
  case KINT_FROZEN_P: {
    /* Bareword Object#freeze / frozen? (implicit self) inside an instance
       method: heap-represented instances carry real frozen state in the GC
       header (the analyze observation pass forces any freeze-touched class to
       heap representation), so the defensive-freeze idiom
       (`def initialize; ...; freeze; end`) sets the bit and `frozen?` reads it
       back. A class that defines its own freeze/frozen? keeps its method; a
       value-type self (unreachable for observed classes) keeps the identity
       no-op for freeze and the loud reject for frozen?. */
    if (recv >= 0) return 0;
    Scope *s = comp_scope_of(c, id);
    int scid = s ? s->class_id : -1;
    int body = emit_self_class_body(c, id);
    if (body >= 0 || (scid >= 0 && s->is_cmethod)) {
      int levels;
      if (body >= 0 && elab_word_singleton(c, id, &levels) >= 0) {
        refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
        return 1;
      }
      if (cplan_has_method(c, id, body >= 0 ? body : scid, name, CT_CMETHOD)) return 0;
      emit_class_frozen_call(c, id, -1, body, op == KINT_FREEZE, b);
      return 1;
    }
    if (scid >= 0 && !cplan_has_method(c, id, scid, name, 0)) {
      if (!c->classes[scid].is_value_type) {
        int arg = nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode;
        if (arg) {
          buf_puts(b, "({ ");
          emit_ignored_block_arg(c, id, b);
        }
        if (op == KINT_FREEZE)
          buf_printf(b, "((sp_%s *)sp_gc_freeze((void *)%s))",
                     c->classes[scid].c_name, g_cg.self.self ? g_cg.self.self : "self");
        else
          buf_printf(b, "sp_gc_is_frozen((void *)%s)", g_cg.self.self ? g_cg.self.self : "self");
        if (arg) buf_puts(b, "; })");
        return 1;
      }
      if (op == KINT_FREEZE) {
        buf_puts(b, g_cg.self.self ? g_cg.self.self : "self");
        return 1;
      }
    }
    return 0;
  }

  case KINT_BLOCK_GIVEN_P: {
    /* block_given? / self.block_given? -> true inside an inlined yielding
       method (we only inline when a block is present). In a lowered yielding
       method the block is the `__yblk__` proc parameter, which is non-NULL
       exactly when the caller passed a block, so test it directly. */
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
    int arg = nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode;
    /* (a class of the program's that defines the name can leave the call boxed) */
    int boxed = repr_of(c, id).kind == RK_BOXED;
    if (boxed) buf_puts(b, "sp_box_bool(");
    if (arg) {
      buf_puts(b, "({ ");
      emit_ignored_block_arg(c, id, b);
    }
    emit_block_given_test(c, id, b);
    if (arg) buf_puts(b, "; })");
    if (boxed) buf_puts(b, ")");
    return 1;
  }

  case KINT_GLOBAL_VARIABLES:
    if (recv >= 0 && nt_kind(nt, recv) != NK_SelfNode) return 0;
    return emit_global_variables(c, b);

  default: return 0;
  }
}

/* Kernel#puts, #print, #p, #pp, #putc, #warn and #printf as a value (BOPE_KERNEL_OUTPUT) */
int emit_op_kernel_output(Compiler *c, const BopCtx *x, Buf *b) {
  enum {
    KOUT_NONE = 0, KOUT_PUTS, KOUT_PRINT, KOUT_P, KOUT_PP,
    KOUT_WARN, KOUT_PRINTF, KOUT_PUTC
  };
  static const KernelOpRow k_output_ops[] = {
    {"puts",   KOUT_PUTS},
    {"print",  KOUT_PRINT},
    {"p",      KOUT_P},
    {"pp",     KOUT_PP},
    {"warn",   KOUT_WARN},
    {"printf", KOUT_PRINTF},
    {"putc",   KOUT_PUTC},
  };
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc = x->argc;
  const char *name = x->name;
  const int *argv = call_args(nt, id, &argc);
  /* (a block that can't be dropped leaves the call refused) */
  int has_blk = !(recv < 0 ? an_output_block_ok(c, id) : nt_ref(nt, id, "block") < 0);
  if (recv < 0 && !has_blk) refuse_unredirected_output(c, id);
  if (recv >= 0) return 0;
  uint8_t op = KERNEL_OP_FIND(k_output_ops, name);
  switch (op) {
  case KOUT_PUTS:
  case KOUT_PRINT:
    /* Kernel#puts / #print as an expression: run the statement emitters inside
       a statement-expression and yield nil (their Ruby value). */
    if (has_blk) return 0;
    buf_puts(b, "({ ");
    if (argc == 0 && op == KOUT_PUTS)
      buf_printf(b, "%sputchar('\\n'); ", emit_io_frozen(c) ? "sp_io_stdout_check_frozen(); " : "");
    if (!emit_output_spilled(c, id, name, argc, argv, b, 0)) {
      for (int k = 0; k < argc; k++) {
        if (op == KOUT_PUTS) emit_puts_one(c, argv[k], b, 0);
        else emit_print_one(c, argv[k], b, 0);
      }
      if (g_cgp.uses_ors && op == KOUT_PRINT) buf_puts(b, " sp_print_ors();");
    }
    buf_puts(b, " sp_box_nil(); })");
    return 1;

  case KOUT_P:
  case KOUT_PP: {
    if (has_blk) return 0;
    int is_p = (op == KOUT_P);
    /* Kernel#p as an expression: print the argument's inspect, yield the
       argument as the value (statement position has its own emitter). The
       value is boxed once, printed through the poly inspect (which consults
       the user-object hook), and unboxed back to the static type. */
    if (nt_argv_has_splat(nt, argv, argc))
      return emit_p_splat_value(c, name, is_p, argc, argv, b);
    /* p(a, b, ...) as a value: prints each argument's inspect, returns the
       argument array. */
    if (argc >= 2) {
      int t = ++g_tmp;
      buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", t, " ");
      for (int k = 0; k < argc; k++) {
        buf_printf(b, "sp_PolyArray_push(_t%d, ", t);
        emit_boxed(c, argv[k], b);
        buf_puts(b, "); ");
      }
      /* (in a program that freezes an IO: the inspect, then the check, then
         the write, and p checks once more, since p flushes) */
      if (emit_io_frozen(c))
        buf_printf(b, "for (sp_int _i%d = 0; _i%d < _t%d->len; _i%d++) { "
                      "const char *_s%d = %s(_t%d->data[_i%d]); sp_io_stdout_check_frozen(); sp_p_line(_s%d); } %s_t%d; })",
                   t, t, t, t, t, p_inspect_fn(c, name), t, t, t,
                   is_p ? "sp_io_stdout_check_frozen(); fflush(stdout); " : "", t);
      else
        buf_printf(b, "for (sp_int _i%d = 0; _i%d < _t%d->len; _i%d++) { "
                      "%s(%s(_t%d->data[_i%d])); } %s_t%d; })",
                   t, t, t, t, p_line_fn(c), p_inspect_fn(c, name), t, t, is_p ? "fflush(stdout); " : "", t);
      return 1;
    }
    if (argc == 1) {
      TyKind at = repr_of(c, argv[0]).as_ty;
      /* (an argument and a call with no type of their own, a value the
         analysis made of the argument (`(held; Array.new)`), written to a
         typed variable: read as the variable's type, which the write does
         not convert) */
      if (ty_is_unknown_or_void(at) && ty_is_unknown_or_void(repr_of(c, id).as_ty) && repr_of(c, id).kind != RK_BOXED) {
        VpUp up;
        vp_climb(nt, codegen_node_parents(c, id), id, VPS_ALL & ~VP_WRITES, &up);
        if (up.kind == VPU_ENDED && up.parent >= 0 && vp_is_value_edge(nt, up.parent, up.node, VP_WRITES)) {
          Repr wr = repr_of(c, up.parent);
          if (wr.kind != RK_BOXED && !ty_is_nil_void_or_unknown(wr.as_ty)) at = wr.as_ty;
        }
      }
      int t = ++g_tmp;
      buf_puts(b, "({ "); t = hold_operand(c, argv[0], TY_POLY, 1, t, 1, " ", b);
      if (emit_io_frozen(c))
        buf_printf(b, "{ const char *_s%d = %s(_t%d); sp_io_stdout_check_frozen(); sp_p_line(_s%d); } %s", t, p_inspect_fn(c, name), t, t,
                   is_p ? "sp_io_stdout_check_frozen(); fflush(stdout); " : "");
      else
        buf_printf(b, "%s(%s(_t%d)); %s", p_line_fn(c), p_inspect_fn(c, name), t,
                   is_p ? "fflush(stdout); " : "");   /* p flushes, as CRuby's does */
      char tv[16]; snprintf(tv, sizeof tv, "_t%d", t);
      /* a nullable number printed and handed on answers its oint */
      /* (the call's own value boxed, where its argument is typed: a yield's
         value at one site of a yielding method whose `p yield` answers every
         site's, boxed) */
      /* (an argument with no type, one that raises before it has a value
         (`p Foo::Missing`), hands on the box: its reader holds it as one) */
      if (at == TY_UNKNOWN || (repr_of(c, id).kind == RK_BOXED && repr_of(c, argv[0]).kind != RK_BOXED)) buf_puts(b, tv);
      /* (an argument of no type, a call that raises before it answers: its
         box, as such a call's own value is) */
      else if (ty_is_unknown_or_void(at) && ty_is_unknown_or_void(repr_of(c, id).as_ty)) buf_puts(b, tv);
      else if (oint_kind(at) && repr_opt_producer(c, id)) buf_printf(b, "%s(%s)", oint_unbox(at), tv);
      /* (an object boxed just above needs no check of its class, which a program with no other boxed value lacks) */
      else if (ty_is_object(at) && repr_as_ty(c, argv[0]) == at && c->classes[ty_object_class(at)].ary_root <= 0)
        buf_printf(b, "%s(%s *)%s.v.p%s", comp_ty_value_obj(c, at) ? "(*" : "(", class_ctype(c, ty_object_class(at)), tv, ")");
      else emit_unbox_text(c, at, tv, b);
      buf_puts(b, "; })");
      return 1;
    }
    /* p() / pp() with 0 args: run the statement emitter and yield nil. */
    break;
  }

  case KOUT_WARN:
    /* a warn's messages rendered as one String, each as puts writes it, for
       the write desugar_std_stream_bare_warn sends it to */
    if (nt_int(nt, id, "warn_text", 0) == 3) {
      /* with keywords or a splat: the statement emitter leaves it in _wsink */
      buf_puts(b, "({ const char *_wsink = NULL; ");
      emit_output_call(c, id, recv, b, 0);
      buf_puts(b, "_wsink; })");
      return 1;
    }
    if (nt_int(nt, id, "warn_text", 0)) {
      int ta = ++g_tmp;
      buf_puts(b, "({ "); emit_root_cstr(b, ta, "sp_str_empty", " ");
      /* nil while $VERBOSE is nil (warn_text 2: the program assigns it):
         the messages run and nothing renders them, so no to_s does */
      HolderRef vh;
      int gated = nt_int(nt, id, "warn_text", 0) == 2 && holder_gvar(c, "VERBOSE", &vh) &&
                  (vh.r.as_ty == TY_POLY || vh.r.as_ty == TY_NIL);
      for (int k = 0; k < argc; k++) {
        if (gated) {
          int tv = ++g_tmp;
          buf_puts(b, "{ ");
          emit_root_boxed_node(c, argv[k], tv, " ", b);
          if (vh.r.as_ty == TY_POLY)
            buf_printf(b, "if (!sp_poly_nil_p(gv_VERBOSE)) _t%d = sp_str_concat(_t%d, sp_poly_warn_text(_t%d)); ", ta, ta, tv);
          else buf_printf(b, "(void)_t%d; ", tv);
          buf_puts(b, "} ");
          continue;
        }
        buf_printf(b, "_t%d = sp_str_concat(_t%d, sp_poly_warn_text(", ta, ta);
        emit_boxed(c, argv[k], b);
        buf_puts(b, ")); ");
      }
      if (gated) {
        if (vh.r.as_ty == TY_POLY) buf_printf(b, "if (sp_poly_nil_p(gv_VERBOSE)) _t%d = NULL; ", ta);
        else buf_printf(b, "_t%d = NULL; ", ta);
      }
      buf_printf(b, "_t%d; })", ta);
      return 1;
    }
    if (has_blk) return 0;
    break;

  case KOUT_PRINTF:
    if (has_blk) return 0;
    break;

  case KOUT_PUTC:
    if (has_blk || argc != 1) return 0;
    break;

  default: return 0;
  }
  /* Kernel#warn / #printf / #putc / p() as an expression: run the statement
     emitter inside a statement-expression and yield the Ruby value (nil for
     warn/printf/p(), the argument for putc). */
  buf_puts(b, "({ ");
  int mark = g_argov.n;
  if (op == KOUT_PUTC) {   /* (its argument is written and answered: run once) */
    CgPre sv = cg_pre_enter(b, 0);
    hold_and_bind_pre(c, argv[0], 1);
    cg_pre_leave(sv);
  }
  emit_output_call(c, id, recv, b, 0);
  if (op == KOUT_PUTC) emit_expr(c, argv[0], b);
  else buf_puts(b, "sp_box_nil()");
  view_unbind(mark);
  buf_puts(b, "; })");
  return 1;
}

static int emit_kflow_int_temp(Compiler *c, int node) {
  int tmp = ++g_tmp;
  Buf nb = {0};
  emit_int_expr(c, node, &nb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_int _t%d = %s;\n", tmp, nb.p ? nb.p : "0");
  free(nb.p);
  return tmp;
}

static int emit_kflow_caller(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  /* Kernel#caller / caller(start) / caller(start, len) -> the current stack
     (method-granularity, via sp_caller_now). Bare `caller` is `caller(1)`.
     Also accepts caller(0..n) / caller(0...n) -- a Range literal with
     integer endpoints -- and rewrites it to the (start, len) form. */
  if (recv >= 0) return 0;
  /* Range literal: caller(lo..hi) or caller(lo...hi) -> caller(lo, len). */
  if (argc == 1 && nt_kind(c->nt, argv[0]) == NK_RangeNode) {
    int rid = argv[0];
    int left = nt_ref(c->nt, rid, "left");
    int right = nt_ref(c->nt, rid, "right");
    int excl = nt_range_excl(c->nt, rid);
    if (left >= 0 && right >= 0) {
      Repr ltyr = repr_of(c, left);
      Repr rtyr = repr_of(c, right);
      /* A boxed endpoint (a value out of a poly slot; under
         --int-overflow=promote every Integer local and method answer)
         is read through the checked unbox, which raises CRuby's TypeError
         for a non-Integer, where the gate refused the program (#4766). */
      if ((ltyr.as_ty == TY_INT || ltyr.kind == RK_BOXED) &&
          (rtyr.as_ty == TY_INT || rtyr.kind == RK_BOXED)) {
        /* Evaluate left and right into temps in source order so a
           side-effecting endpoint (e.g. caller(foo()..bar())) runs each
           call exactly once, left before right. */
        int lt = emit_kflow_int_temp(c, left);
        int rt = emit_kflow_int_temp(c, right);
        buf_printf(b, "sp_caller(_t%d, 1, (_t%d - _t%d%s))", lt, rt, lt, excl ? "" : " + 1");
        return 1;
      }
    }
    unsupported_feature(c, id,
      "caller(Range) only supports Range literals with integer endpoints "
      "(e.g. caller(0..5)); pass start and length instead: caller(start, len)");
  }
  /* Non-literal Range argument: compile error instead of a runtime
     crash with "no implicit conversion of Range into Integer". */
  if (argc >= 1 && repr_of(c, argv[0]).range == TY_INT)
    unsupported_feature(c, id,
      "caller(Range) only supports Range literals with integer endpoints "
      "(e.g. caller(0..5)); pass start and length instead: caller(start, len)");
  buf_puts(b, "sp_caller(");
  if (argc >= 1) emit_int_expr(c, argv[0], b); else buf_puts(b, "1");
  if (argc == 2) { buf_puts(b, ", 1, "); emit_int_expr(c, argv[1], b); }
  else buf_puts(b, ", 0, 0");
  buf_puts(b, ")");
  return 1;
}

static int emit_kflow_loop(Compiler *c, int id, int recv, Buf *b) {
  /* (Kernel#loop with or without a block: cplan_kernel_loop is the block form) */
  if (recv >= 0 || !cplan_bare_kernel(c, id)) return 0;
  int blk = nt_ref(c->nt, id, "block");
  if (blk < 0) {
    /* blockless `loop` is an infinite Enumerator yielding nil (#3236). The
       full `loop.with_index.<terminal>` chain over an infinite generator is not
       wired yet (it is unsupported for endless ranges too), but the bare
       Enumerator and its #next / #first / #take / #each work. */
    buf_puts(b, "sp_loop_enum()");
    return 1;
  }
  TyKind bt = repr_as_ty(c, id);
  /* a value-less `break` (or none at all) makes the loop's value nil:
     ride the poly slot so the nil default is the result */
  if (bt == TY_UNKNOWN || bt == TY_NIL) bt = TY_POLY;
  int t = ++g_tmp;
  emit_indent(g_pre, g_indent); emit_ctype(c, bt, g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", t,
             bt == TY_RANGE ? "(sp_Range){0}" : default_value_from_compiler(c, bt));
  /* rooted like the while form's: a `break <v>` stores it here and then
     runs the ensure bodies it leaves, which may allocate */
  if (ty_gc_holds_refs(c, bt)) {
    emit_indent(g_pre, g_indent);
    emit_gc_root_tmp_refs_h(c, bt, 1, t, g_pre);
    buf_puts(g_pre, "\n");
  }
  /* Kernel#loop rescues StopIteration to terminate; wrap in a setjmp,
     unless nothing in the body can raise one (loop_may_stop) */
  int frame = loop_may_stop(c, id), ind = g_indent + (frame ? 1 : 0);
  if (frame) {
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_exc_enter();\n");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "if (setjmp(sp_exc_stack[sp_exc_top-1]) == 0) {\n");
  }
  emit_indent(g_pre, ind); buf_puts(g_pre, "for (;;) {\n");
  /* The frame this loop opened is live for its body: a `return` from
     inside must pop it (see the statement-form loop). The break base is
     taken AFTER the bump -- a `break` leaves through the code below the
     loop, which pops that frame itself. */
  if (frame) g_cg.fn.exc_frame_depth++;
  CgLoopState sv_loop = cg_loop_enter();
  g_cg.loop.brk_ser_var = NULL;  /* break here targets this loop */
  g_cg.loop.res_poly = (bt == TY_POLY);   /* box a scalar `break <v>` into the poly slot */
  char lb_buf[32]; snprintf(lb_buf, sizeof lb_buf, "_t%d", t);
  g_cg.loop.break_var = lb_buf;
  g_cg.loop.break_ty = bt;
  int lbody = kernel_loop_body(c, id, blk);
  /* (it may run for good, as the statement form's: another thread, a signal and the exit wait on its polls) */
  emit_loop_polls(c, lbody, g_pre, ind + 1, 1, g_loop_poll.poll_nest + 1, 0);
  emit_stmts(c, lbody, g_pre, ind + 1);
  if (frame) g_cg.fn.exc_frame_depth--;
  cg_loop_leave(sv_loop);
  emit_indent(g_pre, ind); buf_puts(g_pre, "}\n");
  if (frame) {
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "SP_EXC_POP(1);\n");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "else {\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_exc_top--;\n");
    emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_gc_nroots = sp_exc_rootmark[sp_exc_top]; sp_rescue_sp = sp_rescue_mark[sp_exc_top];\n");
    /* a non-local unwind (a break to a scope outside the loop) passes
       through, as in the statement form (codegen_iter.c) */
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "if (sp_unwind_kind != SP_UNWIND_NONE) sp_unwind_resume();\n");
    emit_indent(g_pre, g_indent + 1);
    buf_puts(g_pre, "if (!sp_exc_cls_matches((const char *)sp_last_exc_cls, \"StopIteration\")) { sp_pending_exc_obj = sp_exc_obj[sp_exc_top]; sp_bt_keep = 1; sp_raise_cls(sp_exc_cls[sp_exc_top], sp_exc_msg[sp_exc_top]); }\n");
    /* the loop's value is the exhausted iteration's result (#3588) */
    if (bt == TY_POLY) {
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "if (sp_exc_obj[sp_exc_top]) _t%d = ((sp_Exception *)sp_exc_obj[sp_exc_top])->result;\n", t);
    }
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  }
  buf_printf(b, "_t%d", t);
  return 1;
}

static void emit_kflow_catch_bind_param(Compiler *c, int arg, const char *pnm,
                                        LocalVar *lv, int is_handle) {
  Buf vb = {0};
  if (lv->type == TY_POLY) emit_boxed(c, arg, &vb);
  else if (is_handle) emit_strbuf_value(c, arg, &vb);
  else emit_expr(c, arg, &vb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "lv_%s = %s;\n", rename_local(pnm), vb.p ? vb.p : "");
  free(vb.p);
}

static int emit_kflow_catch_tag(Compiler *c, int blk, int argc, const int *argv, int t) {
  const NodeTable *nt = c->nt;
  int tag_kind = 0;
  /* a tag the block takes that is neither a literal nor a variable read
     (`catch(Pt.new) { |t| t }`): run it once into the parameter and make
     the tag of that, as emit_catch_tag makes one of the value; the
     parameter was left nil, and a method called on it segfaulted */
  const char *ctp0 = argc == 1 ? block_param_name(c, blk, 0) : NULL;
  NodeKind ctk = argc == 1 ? nt_kind(nt, argv[0]) : NK_NONE;
  Scope *ccbs = ctp0 ? comp_scope_of(c, blk) : NULL;
  LocalVar *cclv = ccbs ? scope_local(ccbs, ctp0) : NULL;
  TyKind cpt = cclv ? cclv->type : TY_UNKNOWN;
  int cpth = cclv ? repr_of_slot(c, cclv).handle : 0;
  int plain_tag = ctk == NK_SymbolNode || ctk == NK_StringNode ||
                  ctk == NK_IntegerNode || ctk == NK_LocalVariableReadNode;
  int expr_tag = ctp0 && cclv && (!plain_tag || (ctk == NK_StringNode && cpth)) &&
                 (cpt == TY_POLY || ty_is_object(cpt) || cpt == TY_INT || cpt == TY_SYMBOL || cpt == TY_STRING);
  if (expr_tag) {
    const char *lv = rename_local(ctp0);
    emit_kflow_catch_bind_param(c, argv[0], ctp0, cclv, cpth);
    emit_indent(g_pre, g_indent);
    if (cpt == TY_POLY) {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = sp_catch_tag_of(lv_%s, &sp_catch_tag_kind[sp_catch_top]);\n", lv);
      tag_kind = -1;
    }
    else if (ty_is_object(cpt)) {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = lv_%s ? (const char *)(void *)lv_%s : (const char *)&sp_catch_nil_tag;\n", lv, lv);
      tag_kind = 1;
    }
    else if (cpt == TY_INT) {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = (const char *)(intptr_t)(lv_%s);\n", lv);
      tag_kind = 1;
    }
    else if (cpt == TY_SYMBOL) {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = sp_sym_to_s(lv_%s);\n", lv);
      tag_kind = 0;
    }
    else if (cpth) {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = (const char *)(void *)lv_%s;\n", lv);
      tag_kind = 3;
    }
    else {
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = lv_%s;\n", lv);
      tag_kind = 2;
    }
  }
  else if (argc == 1) {
    Buf tgb = {0};
    tag_kind = emit_catch_tag(c, argv[0], &tgb);
    emit_indent(g_pre, g_indent);
    if (tag_kind < 0)   /* a boxed tag: its kind is the value's, decided at run time */
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = sp_catch_tag_of(%s, &sp_catch_tag_kind[sp_catch_top]);\n", tgb.p ? tgb.p : "sp_box_nil()");
    else
      buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = %s;\n", tgb.p ? tgb.p : "");
    free(tgb.p);
    /* the block takes the tag it was given (a literal, or a variable
       read again: neither runs anything) */
    if (ctp0 && plain_tag && cclv && cclv->type != TY_UNKNOWN)
      emit_kflow_catch_bind_param(c, argv[0], ctp0, cclv, cpth);
  }
  else {
    /* `catch { |tag| ... }`: mint a fresh, content-unique heap tag per
       entry (CRuby mints a new Object; a serial-unique name string gives
       the same only-this-invocation matching). Rooted for the body's
       duration -- the body can allocate. */
    int th = ++g_tmp;
    emit_indent(g_pre, g_indent);
    /* (the tag is a handle, which the block parameter holds and a
       throw hands on as one, so the catch registers the handle itself,
       matched by identity as a handle) */
    buf_printf(g_pre, "sp_String *_t%d = sp_String_new_shared(sp_sprintf(\"#<catch:%%lld>\", (long long)++sp_catch_seq)); ", th);
    emit_gc_root_tmp_h(c, TY_STRING, 1, th, g_pre);
    buf_puts(g_pre, "\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_ctag%d = (const char *)(void *)_t%d; (void)_ctag%d;\n", t, th, t);
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_catch_tag[sp_catch_top] = _ctag%d;\n", t);
    /* matched by identity, as the block parameter holding this very tag
       is: a copy of it (`tag.dup`) is another object */
    tag_kind = 3;
    const char *bp0 = block_param_name(c, blk, 0);
    if (bp0) {
      Scope *csc = comp_scope_of(c, blk);
      LocalVar *clv = csc ? scope_local(csc, bp0) : NULL;
      emit_indent(g_pre, g_indent);
      /* (one representation: in the parameter slot's face) */
      Repr crp = repr_of_slot(c, clv);
      int clh = crp.handle;
      /* (a slot the body also writes another kind to holds the tag boxed,
         its handle itself) */
      if (crp.kind == RK_BOXED)
        buf_printf(g_pre, "lv_%s = sp_box_obj(_t%d, SP_BUILTIN_STRBUF);\n", rename_local(bp0), th);
      else
        buf_printf(g_pre, "lv_%s = %s_t%d%s;\n", rename_local(bp0),
                   str_handle_face_open(clh), th, str_handle_face_close(clh));
    }
  }
  return tag_kind;
}

static int emit_kflow_catch(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  /* catch(:tag) { ... [throw :tag, val] ... } as expression: a setjmp scope
     whose value is the block's last expression, or the thrown value. */
  if (recv >= 0 || !cplan_bare_kernel(c, id)) return 0;
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0) return 0;
  TyKind bt = repr_of(c, id).as_ty;
  /* NIL: a body whose tail is a break-less loop; ride the int slot (0). */
  int was_nil_typed = bt == TY_UNKNOWN || bt == TY_VOID || bt == TY_NIL;
  if (was_nil_typed) bt = TY_INT;
  int ptr = proc_slot_is_ptr(bt);
  int t = ++g_tmp;
  /* a number answer that can be nil (a thrown nil, a nullable tail, a
     bare `throw` into a nil-typed catch riding the int slot) is held
     with its nil beside the value */
  int opt_prod = repr_opt_producer(c, id);
  int c_oint = oint_kind(bt) && (was_nil_typed || opt_prod);
  emit_indent(g_pre, g_indent);
  if (c_oint) buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(bt), t, oint_nil(bt));
  else { emit_ctype(c, bt, g_pre); buf_printf(g_pre, " _t%d = %s;\n", t, default_value_from_compiler(c, bt)); }
  /* the temp holds the value until the surrounding expression reads it,
     past whatever an operand after this one hoists (the begin value's
     temp, emit_expr); in front of the catch, so the landing's watermark
     restore keeps the root. A catch that is its statement, all that a write
     stores or a return's one value is read at once and takes none. */
  if (ty_gc_holds_refs(c, bt) && !hoisted_value_is_stmt(c, id)) {
    emit_indent(g_pre, g_indent); emit_gc_root_tmp_refs(c, bt, t, g_pre); buf_puts(g_pre, "\n");
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_catch_check_depth();\n");
  int tag_kind = emit_kflow_catch_tag(c, blk, argc, argv, t);
  if (tag_kind >= 0) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "sp_catch_tag_kind[sp_catch_top] = %d;\n", tag_kind);
  }
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "sp_catch_val[sp_catch_top] = sp_box_nil();\n");
  /* record the exception-handler depth at this catch's entry so a `throw`
     can run intervening `ensure` blocks before delivering here. */
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_catch_exc_top[sp_catch_top] = sp_exc_top;\n");
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_catch_rootmark[sp_catch_top] = sp_gc_nroots;\n");
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "sp_catch_top++;\n");
  emit_jump_handler_save(g_pre, g_indent, t);
  /* A throw can leave a method with a Proc return home at this same
     exception depth. Restore the chain that was live at catch entry. */
  emit_indent(g_pre, g_indent); buf_printf(g_pre, "sp_proc_home *_cph%d = sp_proc_ret_head;\n", t);
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "if (setjmp(sp_catch_stack[sp_catch_top-1]) == 0) {\n");
  /* the entry is dropped on any way out of the block but the throw's
     longjmp (sp_catch_scope_end): a `return` there leaves past the pop */
  emit_indent(g_pre, g_indent + 1);
  buf_printf(g_pre, "int SP_CLEANUP(sp_catch_scope_end) _ccg%d = sp_catch_top - 1; (void)_ccg%d;\n", t, t);
  /* a bare break in a catch body keeps today's C-break behavior */
  const char *sv_cser = g_cg.loop.brk_ser_var; g_cg.loop.brk_ser_var = NULL;
  int body = nt_ref(nt, blk, "body");
  int bn = 0; const int *bb = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
  emit_block_lead(c, body, bn - 1, g_pre, g_indent + 1);
  if (bn > 0) {
    int last = bb[bn - 1];
    int last_throw = cplan_kernel_diverges(c, last, g_cg.self.ie_class_id, g_cg.self.emitting_class_id);
    Repr lr = repr_of(c, last);
    TyKind lt = lr.as_ty;
    /* TY_NIL includes a tail `loop { throw ... }` (a break-less loop
       infers nil): it produces no value to store, only effects. */
    if (last_throw || lt == TY_VOID || lt == TY_UNKNOWN || lt == TY_NIL) {
      emit_stmt(c, last, g_pre, g_indent + 1);
    }
    else {
      /* build the value into its own buffer first: emitting it straight
         into g_pre let a nested construct (another catch) append ITS
         statements in the middle of the assignment (#3706) */
      Buf cvb = {0};
      int sv_ind = g_indent; g_indent = g_indent + 1;
      if (bt == TY_POLY && lr.kind != RK_BOXED) emit_boxed(c, last, &cvb);
      else if (c_oint) emit_oint_expr(c, last, bt, &cvb);
      else if (bt != TY_POLY && lr.kind == RK_BOXED) {
        Buf ub = {0}; emit_expr(c, last, &ub);
        emit_unbox_text(c, bt, ub.p ? ub.p : "sp_box_nil()", &cvb);
        free(ub.p);
      }
      /* (an object of a class below the catch's value's: the store spells the cast) */
      else emit_expr_slot(c, last, bt, &cvb);
      g_indent = sv_ind;
      emit_indent(g_pre, g_indent + 1);
      buf_printf(g_pre, "_t%d = %s;\n", t, cvb.p ? cvb.p : "0");
      free(cvb.p);
    }
  }
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_catch_top--;\n");
  g_cg.loop.brk_ser_var = sv_cser;
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "else {\n");
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_catch_top--;\n");
  emit_indent(g_pre, g_indent + 1); buf_puts(g_pre, "sp_gc_nroots = sp_catch_rootmark[sp_catch_top];\n");
  emit_indent(g_pre, g_indent + 1); buf_printf(g_pre, "sp_proc_ret_head = _cph%d;\n", t);
  emit_jump_handler_restore(g_pre, g_indent + 1, t);
  emit_indent(g_pre, g_indent + 1);
  /* a kind with an unbox of its own reads through it (emit_unbox_text): a
     String thrown as a mutable String's box carries the handle, not the
     bytes, and an Array box may hold another kind */
  if (ptr && !ty_traits_of(bt)) {
    buf_printf(g_pre, "_t%d = (", t); emit_ctype(c, bt, g_pre);
    buf_printf(g_pre, ")sp_catch_val[sp_catch_top].v.p;\n");
  }
  else if (bt == TY_POLY) {
    buf_printf(g_pre, "_t%d = sp_catch_val[sp_catch_top];\n", t);
  }
  else if (c_oint) {
    buf_printf(g_pre, "_t%d = %s(sp_catch_val[sp_catch_top]);\n", t, oint_unbox(bt));
  }
  else {
    buf_printf(g_pre, "_t%d = ", t);
    emit_unbox_nilable_text(c, bt, "sp_catch_val[sp_catch_top]", g_pre);
    buf_puts(g_pre, ";\n");
  }
  emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n");
  /* a nil-typed catch held its slot as the oint only to take a bare
     throw's nil: its consumer reads the int slot as before */
  if (c_oint && !opt_prod) buf_printf(b, "_t%d.v", t);
  else buf_printf(b, "_t%d", t);
  return 1;
}

static int emit_kflow_throw(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  /* throw :tag[, val] -> non-local jump to the matching catch scope. */
  if (recv >= 0) return 0;
  int tag_kind = 0;
  Buf tb = {0};
  if (argc >= 1) tag_kind = emit_catch_tag(c, argv[0], &tb);
  else buf_puts(&tb, "(&(\"\\xff\")[1])");
  /* (a throw read as a value, `"#{throw :x}"`, is its type's zero, or
     nil, after the jump that never returns) */
  TyKind vt = repr_as_ty(c, id);
  buf_puts(b, "({ ");
  if (tag_kind < 0) buf_printf(b, "sp_throw_boxed(%s, ", tb.p ? tb.p : "sp_box_nil()");
  else buf_printf(b, "sp_throw(%s, %d, ", tb.p ? tb.p : "", tag_kind);
  free(tb.p);
  if (argc >= 2) emit_boxed(c, argv[1], b);
  else buf_puts(b, "sp_box_nil()");
  buf_puts(b, ")");
  buf_printf(b, "; %s; })", vt == TY_VOID || vt == TY_UNKNOWN || vt == TY_NIL ? "sp_box_nil()" : raise_tail_value_c(c, vt));
  return 1;
}

static int emit_kflow_backtick(Compiler *c, int id, int recv, const char *name,
                               const int *argv, Buf *b) {
  const NodeTable *nt = c->nt;
  /* `("cmd"): Kernel#` itself, which a backtick literal is beside a def of
     ` (desugar_user_backtick), where self does not reach that def (nor a
     module the top level includes or main extends, as inference asks), and
     Kernel.`("cmd"), and self's in a poly self dispatch's builtin default */
  if (nt_kind(nt, argv[0]) == NK_SplatNode ||
      repr_of(c, argv[0]).as_ty != TY_STRING ||
      !(recv < 0 ? !cplan_has_method(c, id, -1, name, CT_INCLUDED)
                 : an_kernel_backtick_recv(c, id, recv, 0, view_builtin_arm_call(id))))
    return 0;
  /* self in the default can be a BasicObject subclass's instance, which
     has no Kernel#`: it raises, as CRuby does */
  Buf gb = {0};
  if (recv >= 0 && view_builtin_arm_call(id)) {
    Buf rb = {0};
    emit_expr(c, recv, &rb);
    const char *rv = rb.p ? rb.p : "sp_box_nil()";
    int nbl = 0, *bl = an_blank_slates_lacking(c, "`", &nbl);
    for (int i = 0; i < nbl; i++)
      buf_printf(&gb, "%s(%s.tag == SP_TAG_OBJ && %s.cls_id == %d)", gb.p ? " || " : "", rv, rv, bl[i]);
    free(bl);
    if (gb.p)
      buf_printf(b, "((%s) ? ((void)sp_raise_nomethod(sp_nomethod_msg(\"`\", %s)), (const char *)NULL) : ", gb.p, rv);
    free(rb.p);
  }
  buf_puts(b, "sp_backtick(");
  emit_str_expr(c, argv[0], b);
  buf_puts(b, gb.p ? "))" : ")");
  free(gb.p);
  return 1;
}

static int emit_kflow_trap(Compiler *c, int id, int recv, int argc, const int *argv, Buf *b) {
  /* trap(...) / Signal.trap(...): install the handler (a string command or a
     proc/block), validate the designator, and return the previous handler
     (#2736, #2737, #2749). */
  if (argc < 1) return 0;
  const NodeTable *nt = c->nt;
  int is_trap = (recv < 0);
  if (!is_trap && nt_is_const_ref_kind(nt_kind(nt, recv))) {
    const char *rn = nt_str(nt, recv, "name");
    if (rn && sp_streq(rn, "Signal")) is_trap = 1;
  }
  if (!is_trap) return 0;
  g_cgp.uses_symbols = 1;   /* :INT designators resolve through the sym table */
  /* (the signal first and rooted: C runs a call's arguments in no fixed order, and either one may allocate) */
  int ts = ++g_tmp;
  buf_puts(b, "({ ");
  emit_root_boxed_node(c, argv[0], ts, " ", b);
  buf_printf(b, "sp_signal_trap(_t%d, ", ts);
  if (nt_ref(nt, id, "block") >= 0) {
    buf_puts(b, "sp_box_proc(");
    emit_proc_literal(c, id, b);
    buf_puts(b, ")");
  }
  else if (argc >= 2) emit_boxed(c, argv[1], b);
  else buf_puts(b, "sp_box_str_new((&(\"\\xff\" \"DEFAULT\")[1]))");
  buf_puts(b, "); })");
  return 1;
}

/* Kernel#caller, #caller_locations, #loop, #catch, #throw, `, #system and #trap (BOPE_KERNEL_FLOW, stage 1) */
int emit_op_kernel_flow(Compiler *c, const BopCtx *x, Buf *b) {
  enum {
    KFLOW_NONE = 0, KFLOW_CALLER, KFLOW_CALLER_LOCATIONS, KFLOW_LOOP,
    KFLOW_CATCH, KFLOW_THROW, KFLOW_BACKTICK, KFLOW_SYSTEM, KFLOW_TRAP
  };
  static const KernelOpRow k_flow_ops[] = {
    {"caller",           KFLOW_CALLER},
    {"caller_locations", KFLOW_CALLER_LOCATIONS},
    {"loop",             KFLOW_LOOP},
    {"catch",            KFLOW_CATCH},
    {"throw",            KFLOW_THROW},
    {"`",                KFLOW_BACKTICK},
    {"system",           KFLOW_SYSTEM},
    {"trap",             KFLOW_TRAP},
  };
  int id = x->id, recv = x->recv, argc = x->argc;
  const char *name = x->name;
  uint8_t op = KERNEL_OP_FIND(k_flow_ops, name);
  if (!op) return 0;
  const int *argv = call_args(c->nt, id, &argc);
  switch (op) {
  case KFLOW_CALLER:
    return emit_kflow_caller(c, id, recv, argc, argv, b);
  case KFLOW_CALLER_LOCATIONS:
    /* caller_locations: no runtime frame stack in AOT builds (as with `caller`),
       so this is an empty array of locations -- an Array, never nil. The (start,
       length) arguments are still evaluated for their side effects, as CRuby
       evaluates them before the call; the `(void)` casts keep a literal arg from
       tripping -Wunused-value. */
    if (recv >= 0) return 0;
    buf_puts(b, "(");
    for (int ai = 0; ai < argc; ai++) {
      buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[ai], b); buf_puts(b, "), ");
    }
    buf_puts(b, "sp_PolyArray_new())");
    return 1;
  case KFLOW_LOOP:
    return emit_kflow_loop(c, id, recv, b);
  case KFLOW_CATCH:
    return emit_kflow_catch(c, id, recv, argc, argv, b);
  case KFLOW_THROW:
    return emit_kflow_throw(c, id, recv, argc, argv, b);
  case KFLOW_BACKTICK:
    return emit_kflow_backtick(c, id, recv, name, argv, b);
  case KFLOW_SYSTEM:
    /* system(cmd, ...) expr: run, and answer true, false or nil */
    if (recv >= 0) return 0;
    emit_system_call(c, id, argv, argc, b);
    return 1;
  case KFLOW_TRAP:
    return emit_kflow_trap(c, id, recv, argc, argv, b);
  default:
    return 0;
  }
}

/* Kernel#require and #require_relative that reach codegen as a CallNode
   (BOPE_KERNEL_REQUIRE, stage 4): normal requires are lowered to LoadNodes
   by spinel_parse.c; a CallNode that still reaches here (for example a
   rewritten send or a non-path argument) searches sp_load_candidates through
   sp_require_search when computed, or returns false (0). The load model
   places no file at such a call, so the search is unplaced: it does not run
   a file that defines (prog_file_defines) ahead of the file's literal load. */
int emit_op_kernel_require(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id;
  if (x->recv >= 0) return 0;
  if (require_is_computed(nt, id)) {
    int ac = 0; const int *av = call_args(nt, id, &ac);
    int rel = is_require_relative_name(nt_str(nt, id, "name"));
    const char *eval_fp = rel ? nt_str(nt, id, "node_eval_file") : NULL;
    if (rel && !eval_fp && nt_int(nt, id, "node_eval", 0)) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, av[0], b);
      buf_puts(b, "), sp_raise_cls(\"LoadError\", \"cannot infer basepath\"), 0)");
      return 1;
    }
    Repr ar = repr_of(c, av[0]);
    buf_puts(b, "sp_require_search(sp_str_or_empty(");
    if (ar.as_ty == TY_STRING) emit_expr(c, av[0], b);
    else { buf_puts(b, "sp_poly_arg_path("); emit_boxed(c, av[0], b); buf_puts(b, ")"); }
    buf_puts(b, "), sp_load_candidates, sp_nload_candidates, ");
    if (rel) {
      const char *fp = eval_fp;
      if (!fp) {
        long long sf = nt_int(nt, id, "node_src_file", -1);
        int f = (int)(sf >= 0 ? sf : nt_int(nt, id, "node_file", -1));
        fp = f >= 0 && f < nt_nroots(nt) ? nt_str(nt, nt_root(nt, f), "file_path") : NULL;
      }
      const char *sl = fp ? strrchr(fp, '/') : NULL;
      if (sl) {
        size_t dlen = sl == fp ? 1 : (size_t)(sl - fp);
        int esc_tilde = fp[0] == '~';
        char *dir = sp_xmalloc((esc_tilde ? 2 : 0) + dlen + 1);
        if (esc_tilde) { dir[0] = '.'; dir[1] = '/'; }
        memcpy(dir + (esc_tilde ? 2 : 0), fp, dlen);
        dir[(esc_tilde ? 2 : 0) + dlen] = '\0';
        emit_str_literal(b, dir);
        free(dir);
      }
      else buf_puts(b, "NULL");
      buf_puts(b, ", 1, 1, sp_Kernel_require_relative)");
    }
    else buf_puts(b, "NULL, 0, 1, sp_Kernel_require)");
    return 1;
  }
  buf_puts(b, "0");
  return 1;
}

/* A definer whose value a class body reads, `id`, neither runs the program's method_added nor sees that its class is
   frozen: NotImplementedError ahead of its value there. 0 outside a class body. (A method body's definer is refused
   by the analysis.) */
static int emit_value_definer_refusal(Compiler *c, int id, Buf *b) {
  int cls = self_class_body(c, id);
  if (cls < 0) return 0;
  int hook = elab_names_method(c, "method_added") || elab_names_method(c, "singleton_method_added");
  if (!hook) buf_printf(b, "if (sp_class_frozen_id(%d)) ", cls);
  buf_printf(b, "sp_raise_cls(\"NotImplementedError\", \"spinel: a method definition whose value is read is not supported %s\"); ",
             hook ? "in a program that may define method_added" : "on a frozen class");
  return 1;
}
int emit_call_kernel_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  /* a receiverless builtin the rows name (BOP_KERNEL): the desugared ENV snapshot */
  if (cplan_kernel_row(c, id, name)) {
    /* (a send's explicit receiver runs first, for its effect) */
    int ext = recv >= 0 && nt_kind(nt, recv) != NK_SelfNode;
    if (ext) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), "); }
    if (emit_builtin_op(c, id, -1, BOP_KERNEL, name, b)) {
      if (ext) buf_puts(b, ")");
      return 1;
    }
  }
  if (emit_kernel_fn(c, id, recv, name, 0, b)) return 1;
  /* `x = private def m ... end` in a class body: the visibility was recorded
     at analysis time and the def is emitted with the class; the value is the
     name, the Array of names, or nil for the bare form (the class itself for
     private_class_method). */
  /* (a word inside an expression, `c && public(:m)`, writes its
     visibility cell as it runs, cplan_vis_cell_after: ahead of its value,
     which reads nothing) */
  {
    int vk = vis_decl_call(c, id), cw = 0, vskip = 0;
    if (vk) {
      vis_word_call(nt, id, &vskip);   /* (a sent word's names past the name it sends) */
      argv += vskip, argc -= vskip;
      if (argc == 1 && attr_decl_call(c, argv[0])) {
        Buf wb = {0}, no = {0};
        int refuse = emit_value_definer_refusal(c, id, &no);
        if (refuse) buf_printf(b, "({ %s", no.p);
        free(no.p);
        cw = emit_vis_word_absent(c, id, 0, &wb) || emit_vis_cell_write(c, id, &wb);
        if (cw) {
          int ta = ++g_tmp;
          buf_printf(b, "({ sp_PolyArray *_t%d = ", ta);
          emit_expr(c, argv[0], b);
          buf_printf(b, "; (void)(%s); _t%d; })", wb.p, ta);
        }
        else emit_expr(c, argv[0], b);
        if (refuse) buf_puts(b, "; })");
        free(wb.p);
        return 1;
      }
      Buf pre = {0};
      for (int i = 0; i < argc; i++) {
        if (!dm_decl_call(c, argv[i])) continue;
        if (!pre.len) emit_value_definer_refusal(c, id, &pre);
        emit_env_store(c, argv[i], &pre, 0);
        Buf dw = {0};
        if (emit_vis_cell_write(c, argv[i], &dw)) buf_printf(&pre, "%s; ", dw.p);
        free(dw.p);
      }
      /* (one that names a method the class has none of raises NameError where it runs, as its statement does) */
      Buf wb = {0};
      cw = emit_vis_word_absent(c, id, 0, &wb) || emit_vis_cell_write(c, id, &wb);
      if (pre.len) {
        buf_printf(b, "({ %s", pre.p);
        if (cw) buf_printf(b, "(void)(%s); ", wb.p);
      }
      else if (cw) buf_printf(b, "(%s, ", wb.p);
      free(wb.p);
      if (vk == VIS_DECL_NIL) buf_puts(b, "0");
      else if (vk == VIS_DECL_SELF) {
        Scope *sc = g_cg.self.class_body_id < 0 ? comp_scope_of(c, id) : NULL;
        int rv = nt_ref(nt, id, "receiver");
        if (sc && sc->is_cmethod && sc->class_id >= 0 && (sc->yields || cmethod_takes_self_cls(c, sc)) &&
            (rv < 0 || nt_kind(nt, rv) == NK_SelfNode))
          buf_puts(b, cmethod_self_cls(c, sc));
        else
          buf_printf(b, "((sp_Class){%d})", vis_decl_class(c, id));
      }
      else if (vk == VIS_DECL_STR) emit_expr(c, argv[0], b);
      else if (vk == VIS_DECL_SYM) {
        const char *dmn = dm_decl_call(c, argv[0]);
        const char *vn = nt_kind(nt, argv[0]) == NK_DefNode ? nt_str(nt, argv[0], "name")
                       : dmn ? dmn : nt_str(nt, argv[0], "value");
        buf_printf(b, "((sp_sym)%d)", comp_sym_intern(c, vn ? vn : ""));
      }
      else if (vk == VIS_DECL_ARRAY) {
        int en = argc; const int *ev = argv;
        if (argc == 1 && nt_kind(nt, argv[0]) == NK_ArrayNode) ev = nt_arr(nt, argv[0], "elements", &en);
        int ta = ++g_tmp;
        buf_printf(b, "({ sp_PolyArray *_t%d = sp_PolyArray_new();", ta);
        for (int i = 0; i < en; i++) {
          const char *dmn = dm_decl_call(c, ev[i]);
          const char *vn = nt_kind(nt, ev[i]) == NK_DefNode ? nt_str(nt, ev[i], "name")
                         : dmn ? dmn : nt_str(nt, ev[i], "value");
          if (nt_kind(nt, ev[i]) == NK_StringNode) {
            buf_printf(b, " sp_PolyArray_push(_t%d, ", ta);
            emit_boxed(c, ev[i], b);
            buf_puts(b, ");");
          }
          else
            buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym((sp_sym)%d));", ta, comp_sym_intern(c, vn ? vn : ""));
        }
        buf_printf(b, " _t%d; })", ta);
      }
      if (pre.len) buf_puts(b, "; })");
      else if (cw) buf_puts(b, ")");
      free(pre.p);
      return 1;
    }
  }

  /* `r = define_method(:m) { ... }` or `c && define_method(:m) { ... }`:
     the method scope was registered at analysis time; store any captured
     environment, write any inline version or visibility cells, and return
     the method name as a Symbol. */
  {
    const char *dmn = dm_decl_call(c, id);
    if (dmn) {
      Buf envb = {0}, wb = {0};
      emit_value_definer_refusal(c, id, &envb);
      emit_env_store(c, id, &envb, 0);
      int cw = emit_vis_cell_write(c, id, &wb);
      if (envb.len || cw) {
        buf_puts(b, "({ ");
        if (envb.len) buf_puts(b, envb.p);
        if (cw) buf_printf(b, "%s; ", wb.p);
        buf_printf(b, "((sp_sym)%d); })", comp_sym_intern(c, dmn));
      }
      else buf_printf(b, "((sp_sym)%d)", comp_sym_intern(c, dmn));
      free(envb.p); free(wb.p);
      return 1;
    }
  }

  /* `r = attr_accessor :a` in a class body: the definitions were made at
     analysis time; the value is the Array of the method names, readers
     before writers per name ([:a, :a=]). A writer's name is a symbol the
     program did not spell, so it is interned at run time. */
  if (attr_decl_call(c, id)) {
    enum { KATTR_READ = 1, KATTR_WRITE = 2 };
    static const KernelOpRow k_attr_ops[] = {
      {"attr",          KATTR_READ},
      {"attr_reader",   KATTR_READ},
      {"attr_writer",   KATTR_WRITE},
      {"attr_accessor", KATTR_READ | KATTR_WRITE},
    };
    uint8_t ak = KERNEL_OP_FIND(k_attr_ops, name);
    if (!ak) ak = KATTR_READ;
    int ta = ++g_tmp;
    Buf wb = {0};
    int cw = emit_vis_cell_write(c, id, &wb);
    buf_printf(b, "({ ");
    if (cw) buf_printf(b, "%s; ", wb.p);
    free(wb.p);
    buf_printf(b, "sp_PolyArray *_t%d = sp_PolyArray_new();", ta);
    for (int i = 0; i < argc; i++) {
      const char *an = nt_str(nt, argv[i], "value");
      if (!an) an = "";
      if (ak & KATTR_READ)
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym((sp_sym)%d));", ta, comp_sym_intern(c, an));
      if (ak & KATTR_WRITE) {
        size_t wl = strlen(an) + 2;
        char *wn = sp_xmalloc(wl);
        snprintf(wn, wl, "%s=", an);
        buf_printf(b, " sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(", ta);
        emit_str_literal(b, wn);
        buf_puts(b, ")));");
        free(wn);
      }
    }
    buf_printf(b, " _t%d; })", ta);
    return 1;
  }
  if ((is_remove_method_name(name) || is_undef_method_name(name)) &&
      emit_body_remove_undef(c, id, b, 0, 1))
    return 1;
  if ((is_undef_method_name(name) || is_remove_method_name(name)) && emit_dedit_undef(c, id, b)) return 1;

  return 0;
}

/* Does ENV name or value node v need CRuby's run-time check for an
   embedded NUL? A String literal without one, or nil, does not. */
static int env_str_checked(const Compiler *c, int v) {
  if (nt_kind(c->nt, v) == NK_NilNode) return 0;
  const char *s = nt_kind(c->nt, v) == NK_StringNode ? nt_str(c->nt, v, "content") : NULL;
  return !s || strlen(s) != nt_str_len(c->nt, v, "content");
}
/* ENV name or value (value != 0) node v as a C string, checked */
static void emit_env_str(Compiler *c, int v, int value, Buf *b) {
  if (env_str_checked(c, v)) buf_puts(b, "sp_env_chk(");
  emit_str_expr(c, v, b);
  if (env_str_checked(c, v)) buf_printf(b, ", %d)", value);
}
/* The ordinary operand holders keep both Ruby objects through the write. */
static void emit_env_store_value(Compiler *c, int id, const int *argv, TyKind face, int face_h, Buf *b) {
  buf_puts(b, "({ ");
  int key = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
  int value = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, 1, " ", b);
  if (face == TY_STRING && face_h) buf_puts(b, "sp_strface_h_box(");
  else if (face == TY_STRING) buf_puts(b, "sp_strface_b_box(");
  buf_printf(b, "sp_env_aset(_t%d, _t%d, %d)%s; })", key, value, nt_attr_write(c->nt, id),
             face == TY_STRING ? ")" : "");
}
/* env_delete_block_value is defined in analyze_util.c. */

enum {
  ENV_OP_NONE = 0,
  ENV_OP_AREF,        /* [] */
  ENV_OP_ASET,        /* []= / store */
  ENV_OP_FETCH,       /* fetch */
  ENV_OP_KEY_P,       /* key? / has_key? / include? / member? */
  ENV_OP_DELETE,      /* delete */
  ENV_OP_CLASS,       /* class */
  ENV_OP_LIT0,        /* frozen? / clear / shift / to_s / freeze */
  ENV_OP_COPY,        /* dup / clone */
  ENV_OP_MERGE,       /* update / merge! / replace */
  ENV_OP_FILTER,      /* keep_if / select! / filter! / reject! / delete_if */
  ENV_OP_SIZE         /* size / count / length */
};

enum {
  ENVF_STR_KEY = 1 << 0,  /* scalar key raises TypeError */
  ENVF_ARITY1  = 1 << 1,  /* argc != 1 raises ArgumentError */
  ENVF_REPLACE = 1 << 2,  /* replace (flag=1, no block form) */
  ENVF_KEEP    = 1 << 3,  /* keep_if / select! / filter! */
  ENVF_OPTN    = 1 << 4   /* select! / filter! / reject! */
};

typedef struct {
  const char *method;
  uint8_t op;
  uint8_t flags;
  const char *lit;
} EnvArm;

static const EnvArm *env_arm_find(const char *s) {
  static const EnvArm tbl[] = {
    {"[]",        ENV_OP_AREF,   ENVF_STR_KEY | ENVF_ARITY1, NULL},
    {"[]=",       ENV_OP_ASET,   ENVF_STR_KEY,               NULL},
    {"store",     ENV_OP_ASET,   ENVF_STR_KEY,               NULL},
    {"fetch",     ENV_OP_FETCH,  ENVF_STR_KEY,               NULL},
    {"key?",      ENV_OP_KEY_P,  ENVF_STR_KEY | ENVF_ARITY1, NULL},
    {"has_key?",  ENV_OP_KEY_P,  ENVF_STR_KEY | ENVF_ARITY1, NULL},
    {"include?",  ENV_OP_KEY_P,  ENVF_STR_KEY | ENVF_ARITY1, NULL},
    {"member?",   ENV_OP_KEY_P,  ENVF_STR_KEY | ENVF_ARITY1, NULL},
    {"delete",    ENV_OP_DELETE, ENVF_STR_KEY,               NULL},
    {"class",     ENV_OP_CLASS,  0,                          NULL},
    {"frozen?",   ENV_OP_LIT0,   0, "((sp_bool)0)"},
    {"clear",     ENV_OP_LIT0,   0, "sp_env_clear()"},
    {"shift",     ENV_OP_LIT0,   0, "sp_env_shift()"},
    {"to_s",      ENV_OP_LIT0,   0, "(&(\"\\xff\" \"ENV\")[1])"},
    {"freeze",    ENV_OP_LIT0,   0, "(sp_raise_cls(\"TypeError\", (&(\"\\xff\" \"cannot freeze ENV\")[1])), sp_box_nil())"},
    {"dup",       ENV_OP_COPY,   0, NULL},
    {"clone",     ENV_OP_COPY,   0, NULL},
    {"update",    ENV_OP_MERGE,  0, NULL},
    {"merge!",    ENV_OP_MERGE,  0, NULL},
    {"replace",   ENV_OP_MERGE,  ENVF_REPLACE, NULL},
    {"keep_if",   ENV_OP_FILTER, ENVF_KEEP, NULL},
    {"select!",   ENV_OP_FILTER, ENVF_KEEP | ENVF_OPTN, NULL},
    {"filter!",   ENV_OP_FILTER, ENVF_KEEP | ENVF_OPTN, NULL},
    {"reject!",   ENV_OP_FILTER, ENVF_OPTN, NULL},
    {"delete_if", ENV_OP_FILTER, 0, NULL},
    {"size",      ENV_OP_SIZE,   0, NULL},
    {"count",     ENV_OP_SIZE,   0, NULL},
    {"length",    ENV_OP_SIZE,   0, NULL},
  };
  if (!s) return NULL;
  for (size_t i = 0; i < sizeof tbl / sizeof tbl[0]; i++)
    if (sp_streq(s, tbl[i].method)) return &tbl[i];
  return NULL;
}

static void emit_env_arity_err(Compiler *c, int id, int eac, const int *eav, const char *expected, Buf *b) {
  buf_puts(b, "(");
  for (int q = 0; q < eac; q++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, eav[q], b); buf_puts(b, "), "); }
  buf_printf(b, "(sp_raise_cls(\"ArgumentError\","
                " (&(\"\\xff\" \"wrong number of arguments (given %d, expected %s)\")[1])), %s)",
             eac, expected, default_value_from_compiler(c, repr_of(c, id).as_ty));
  buf_puts(b, ")");
}

/* control flow and the process: caller, eval, caller_locations, loop, catch / throw, system, trap, Fiber storage reads, and ENV */
int emit_call_kernel_flow_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv) {
  if (emit_kernel_fn(c, id, recv, name, 1, b)) return 1;
  /* eval(string) / Kernel.eval(string): a hard AOT boundary (see helper). */
  if (emit_text_eval_hole(c, id, b)) return 1;
  if (diagnose_eval_call(c, id)) return 1;
  /* Fiber[:k] / Fiber.current[:k] -> sp_Fiber_storage_get */
  if (recv >= 0 && argc == 1 && is_aref_name(name) && fiber_storage_recv(c, nt, recv)) {
    buf_puts(b, "sp_Fiber_storage_get(sp_fiber_current, ");
    emit_fiber_storage_key(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }
  /* ENV direct arms: identity, copy refusal, mutators, arity and key-type
     validation (#2743, #2746, #2747, #2765, #2766, #2773). */
  {
    int erecv = nt_ref(nt, id, "receiver");
    /* (a receiver typed ENV that runs code: the arms below answer from the environment and would drop it) */
    if (erecv >= 0 && repr_as_ty(c, erecv) == TY_ENV && !env_value_recv(c, erecv, TY_ENV))
      unsupported_feature(c, id, "a call on ENV through an expression that runs code (a method answering ENV) is not supported yet; "
                                 "hold ENV in a variable or call it on ENV itself");
    if (env_value_recv(c, erecv, repr_as_ty(c, erecv))) {
      const char *enm = nt_str(nt, id, "name");
      const EnvArm *earm = env_arm_find(enm);
      int eac = 0; const int *eav = call_args(nt, id, &eac);
      if (earm) {
        if (earm->op == ENV_OP_ASET && eac == 2) {
          emit_env_store_value(c, id, eav, repr_of(c, id).kind == RK_BOXED ? TY_POLY : TY_STRING, 0, b);
          return 1;
        }
        /* scalar keys to these readers raise TypeError. */
        if (eac >= 1 && (earm->flags & ENVF_STR_KEY)) {
          TyKind kt = repr_of(c, eav[0]).as_ty;
          const char *kcn = kt == TY_SYMBOL ? "Symbol" : kt == TY_INT ? "Integer"
                          : kt == TY_FLOAT ? "Float" : kt == TY_BOOL ? "TrueClass"
                          : kt == TY_NIL ? "nil" : NULL;
          if (kcn) {
            buf_printf(b, "(sp_raise_cls(\"TypeError\","
                          " (&(\"\\xff\" \"no implicit conversion of %s into String\")[1])), %s)",
                       kcn, default_value_from_compiler(c, repr_of(c, id).as_ty));
            return 1;
          }
        }
        /* arity: the key predicates and [] take exactly 1 (#2831) */
        if (eac != 1 && (earm->flags & ENVF_ARITY1)) {
          emit_env_arity_err(c, id, eac, eav, "1", b);
          return 1;
        }
        switch (earm->op) {
        case ENV_OP_FETCH:
          /* arity: fetch takes 1..2 (#2773) */
          if ((eac == 0 || eac > 2) && nt_ref(nt, id, "block") < 0) {
            emit_env_arity_err(c, id, eac, eav, "1..2", b);
            return 1;
          }
          break;
        case ENV_OP_CLASS:
          if (eac == 0) {
            emit_builtin_class_value(c, "Object", b);   /* ENV is an Object singleton */
            return 1;
          }
          break;
        case ENV_OP_LIT0:
          if (eac == 0) {
            buf_puts(b, earm->lit);
            return 1;
          }
          break;
        case ENV_OP_COPY:
          if (eac == 0) {
            buf_printf(b, "(sp_raise_cls(\"TypeError\","
                          " (&(\"\\xff\" \"Cannot %s ENV, use ENV.to_h to get a copy of ENV as a hash\")[1])), sp_box_nil())",
                       enm);
            return 1;
          }
          break;
        case ENV_OP_MERGE:
          if (eac != 1) break;
          /* update/merge! with a conflict block: the block resolves keys already
             present in the environment (#2998) */
          if (nt_ref(nt, id, "block") >= 0) {
            if (earm->flags & ENVF_REPLACE) break;
            /* a block passed as a proc (`&pr`, `&proc { }`) is that proc; a
               literal one is built here. Built as a literal, `&pr` gave a proc
               with no body and every conflict read nil. */
            int bt = nt_call_has_block_arg(nt, id) ? poly_call_blk_proc(c, id, -1) : -1;
            /* a hash of any other variant (a shared String value, nil, an
               Integer, `{}`), or something a hash may be, goes boxed, as the
               blockless arm below takes it; either way rooted, as building the
               proc after it allocates */
            int boxed = !repr_hash_is(repr_of(c, eav[0]), TY_STRING, TY_STRING);
            int tn = ++g_tmp;
            if (boxed) {
              buf_puts(b, "({ "); emit_root_boxed_node(c, eav[0], tn, " ", b);
              buf_printf(b, "sp_env_update_v_blk(_t%d, ", tn);
            }
            else {
              buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_StrStrHash", eav[0], tn, " ", b);
              buf_printf(b, "sp_env_update_h_blk(_t%d, ", tn);
            }
            if (bt >= 0) buf_printf(b, "_t%d", bt);
            else emit_proc_literal(c, id, b);
            buf_puts(b, "); })");
            return 1;
          }
          else {
            int repl = (earm->flags & ENVF_REPLACE) ? 1 : 0;
            Repr hr2 = repr_of(c, eav[0]);
            if (repr_hash_is(hr2, TY_STRING, TY_STRING)) {
              buf_puts(b, "sp_env_update_h(");
              emit_expr(c, eav[0], b);
              buf_printf(b, ", %d)", repl);
              return 1;
            }
            /* a hash of any other variant (an empty `{}` too), or something a
               hash may be: boxed, so the run time checks each pair -- a nil value
               deletes, and a key or value that is not a String raises CRuby's
               TypeError */
            buf_puts(b, "sp_env_update_v(");
            emit_boxed(c, eav[0], b);
            buf_printf(b, ", %d)", repl);
            return 1;
          }
        case ENV_OP_FILTER:
          if (eac == 0 && nt_ref(nt, id, "block") >= 0) {
            int keep2 = (earm->flags & ENVF_KEEP) != 0;
            /* the bang trio answers nil when nothing changed (#2844) */
            int optn = (earm->flags & ENVF_OPTN) != 0;
            buf_printf(b, "sp_env_filter_bang%s(", optn ? "_opt" : "");
            emit_proc_literal(c, id, b);
            buf_printf(b, ", %d)", keep2);
            return 1;
          }
          break;
        case ENV_OP_DELETE:
          /* ENV.delete(k): the removed value (or nil); with a block, a missing key
             yields the block's value instead of nil (#2999) */
          if (eac == 1) {
            int t1 = ++g_tmp, t2 = ++g_tmp;
            int dblk = nt_ref(nt, id, "block");
            int dpoly = repr_of(c, id).kind == RK_BOXED;
            int dhandle = native_handle_wanted(c, id) && repr_native_call_handle(c, id);
            int result = dpoly || dhandle ? ++g_tmp : t2;
            /* a variable's handle is read as a copy of its
               bytes, which reach unsetenv past sp_env_str's allocation */
            Buf kref; memset(&kref, 0, sizeof kref);
            int key_handle = strbuf_slot_text(c, eav[0], &kref);
            /* a key the operand builds (`ENV.delete(key(1))`) is a new String
               nothing else holds, and it too reaches unsetenv past that
               allocation; a variable's or a literal's is held where it is */
            int key_new = !key_handle && operand_allocates_beside(c, eav[0]);
            buf_printf(b, "({ const char *_t%d = ", t1); emit_env_str(c, eav[0], 0, b);
            if (key_handle || key_new) buf_printf(b, "; SP_GC_ROOT(_t%d)", t1);
            buf_printf(b, "; const char *_t%d = getenv(_t%d);"
                          " _t%d = _t%d ? sp_env_str(_t%d) : NULL;"
                          " unsetenv(_t%d); ", t2, t1, t2, t2, t2, t1);
            if (dhandle) buf_printf(b, "sp_String *_t%d = sp_String_new_shared(_t%d); ", result, t2);
            else if (dpoly) buf_printf(b, "sp_RbVal _t%d = sp_box_str_new(_t%d); ", result, t2);
            if (dblk >= 0) {
              const char *dp0 = block_param_name(c, dblk, 0);
              int dbody = nt_ref(nt, dblk, "body");
              int dbn = 0; const int *dbb = dbody >= 0 ? nt_arr(nt, dbody, "body", &dbn) : NULL;
              int dval = dbn > 0 ? dbb[dbn - 1] : -1;
              buf_printf(b, "if (!_t%d) { ", t2);
              if (dp0) {
                /* shadow-declare the block param in this stmt-expr scope with its
                   analyzed type (it may not be a declared local here) */
                LocalVar *dlv = scope_local(comp_scope_of(c, id), dp0);
                TyKind dpt = dlv ? dlv->type : TY_STRING;
                if (dpt != TY_STRING && dpt != TY_POLY)
                  unsupported_feature(c, id, "ENV.delete is not supported: its block parameter cannot carry the String key; see docs/limitations.md");
                if (repr_of_slot(c, dlv).handle) {
                  if (!key_handle && !key_new && nt_kind(nt, eav[0]) != NK_StringNode) buf_printf(b, "SP_GC_ROOT(_t%d); ", t1);
                  buf_printf(b, "sp_String *lv_%s = ", rename_local(dp0));
                  if (key_handle) buf_puts(b, kref.p);
                  else buf_printf(b, "sp_String_new_shared(_t%d)", t1);
                  buf_printf(b, "; SP_GC_ROOT(lv_%s); ", rename_local(dp0));
                }
                else if (dpt == TY_POLY && key_handle)
                  buf_printf(b, "sp_RbVal lv_%s = sp_box_nullable_obj(%s, SP_BUILTIN_STRBUF); SP_GC_ROOT_RBVAL(lv_%s); ",
                             rename_local(dp0), kref.p, rename_local(dp0));
                else if (dpt == TY_POLY)
                  buf_printf(b, "sp_RbVal lv_%s = sp_box_str_new(_t%d); SP_GC_ROOT_RBVAL(lv_%s); ",
                             rename_local(dp0), t1, rename_local(dp0));
                else
                  buf_printf(b, "const char *lv_%s = _t%d; (void)lv_%s; ",
                             rename_local(dp0), t1, rename_local(dp0));
              }
              emit_block_lead(c, dbody, dbn - 1, b, 0);
              if (dval >= 0) {
                Buf dpre = {0}, dv = {0};
                CgPre sv_dp = cg_pre_enter(&dpre, 0);
                if (dhandle) emit_strbuf_handle_of(c, dval, &dv);
                else emit_coerce(c, dval, dpoly ? TY_POLY : TY_STRING, CO_HOLD, "an ENV.delete block result", &dv);
                cg_pre_leave(sv_dp);
                buf_drain_to(&dpre, b);
                /* (a block ending in a break leaves no value) */
                if (dpoly && nt_kind(nt, dval) == NK_BreakNode) buf_printf(b, "(void)(%s); ", dv.p ? dv.p : "0");
                else buf_printf(b, "_t%d = %s; ", result, dv.p ? dv.p : "NULL");
                free(dv.p);
              }
              buf_puts(b, "} ");
            }
            free(kref.p);
            buf_printf(b, "_t%d; })", result);
            return 1;
          }
          break;
        default: break;
        }
      }
    }
  }
  if (recv >= 0 && env_value_recv(c, recv, repr_of(c, recv).as_ty)) {
    const EnvArm *narm = env_arm_find(name);
    if (narm) switch (narm->op) {
    case ENV_OP_AREF:
      /* ENV[key] -> getenv */
      if (argc == 1) {
        buf_puts(b, "sp_env_str(getenv("); emit_env_str(c, argv[0], 0, b); buf_puts(b, "))");
        return 1;
      }
      break;
    case ENV_OP_SIZE:
      /* ENV.size/count/length -> environ entry count */
      if (argc == 0) {
        buf_puts(b, "sp_env_size()");
        return 1;
      }
      break;
    case ENV_OP_KEY_P:
      /* ENV.key?/has_key?/include?/member?(key) -> getenv presence test */
      if (argc == 1) {
        buf_puts(b, "(getenv("); emit_env_str(c, argv[0], 0, b); buf_puts(b, ") != NULL)");
        return 1;
      }
      break;
    case ENV_OP_FETCH:
      /* ENV.fetch(key, default) -> getenv with fallback */
      if (argc >= 1) {
        /* The call's type is String joined with the default's: a String or
           nil default keeps the nullable string, any other default boxes both
           arms. (The block form is the ENV snapshot's Hash#fetch, #2742.) */
        int fpoly = repr_of(c, id).kind == RK_BOXED;
        int fhandle = native_handle_wanted(c, id) && repr_native_call_handle(c, id);
        int tk = ++g_tmp, tky = ++g_tmp, tv = ++g_tmp, td = ++g_tmp;
        buf_printf(b, "({ const char *_t%d = ", tky); emit_str_expr(c, argv[0], b);
        /* a key the operand builds is held across a default that can allocate */
        if (argc >= 2 && operand_allocates_beside(c, argv[0]) && operand_allocates_beside(c, argv[1]))
          buf_printf(b, "; SP_GC_ROOT(_t%d)", tky);
        /* the default is an argument: it evaluates whether or not the
           variable is set, before the lookup */
        if (argc >= 2) {
          buf_puts(b, "; "); emit_repr_ctype(c, repr_rendered(c, fpoly ? TY_POLY : TY_STRING, fhandle), b);
          buf_printf(b, " _t%d = ", td);
          if (fhandle) emit_strbuf_handle_of(c, argv[1], b);
          else if (fpoly) emit_boxed(c, argv[1], b);
          else emit_expr(c, argv[1], b);
          if (fhandle) buf_printf(b, "; SP_GC_ROOT(_t%d)", td);
        }
        /* the name is checked after the default evaluates, as CRuby does */
        buf_printf(b, "; const char *_t%d = getenv(%s_t%d%s); ", tk, env_str_checked(c, argv[0]) ? "sp_env_chk(" : "",
                   tky, env_str_checked(c, argv[0]) ? ", 0)" : "");
        emit_repr_ctype(c, repr_rendered(c, fpoly ? TY_POLY : TY_STRING, fhandle), b);
        buf_printf(b, " _t%d = _t%d ? ", tv, tk);
        if (fhandle) buf_printf(b, "sp_String_new_shared(sp_env_str(_t%d)) : ", tk);
        else if (fpoly) buf_printf(b, "sp_box_str_new(sp_env_str(_t%d)) : ", tk);
        else buf_printf(b, "sp_env_str(_t%d) : ", tk);
        if (argc >= 2) buf_printf(b, "_t%d", td);
        else
          /* no default: CRuby raises KeyError naming the key. Route it through
             sp_raise_key_not_found_whole so the key is staged for #key (#3027);
             ENV's names the whole key, where Hash#fetch's cuts it short. */
          buf_printf(b, "(sp_raise_key_not_found_whole(sp_box_str_new(_t%d)), %s)", tky,
                     fhandle ? "(sp_String *)0" : fpoly ? "sp_box_nil()" : "(const char *)0");
        buf_printf(b, "; _t%d; })", tv);
        return 1;
      }
      break;
    default: break;
    }
  }
  return 0;
}
