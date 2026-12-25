/* codegen_call_operator.c -- emit_call_body's operator arms: arithmetic, comparison and equality on the builtin kinds.
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "repr.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "holder.h"

/* Relational operator metadata shared by untyped, Hash, and poly comparisons. */
typedef struct {
  const char *op;
  const char *poly_fn;
  signed char hash_rel;
  unsigned char strict, flip;
} RelOp;

static const RelOp *find_rel_op(const char *op) {
  static const RelOp T[] = {
    { "<",  "sp_poly_lt", 0, 1, 0 },
    { "<=", "sp_poly_le", 1, 0, 0 },
    { ">",  "sp_poly_gt", 2, 1, 1 },
    { ">=", "sp_poly_ge", 3, 0, 1 },
  };
  if (!op) return NULL;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].op, op)) return &T[i];
  return NULL;
}

/* Bitwise and shift operator metadata shared by Bigint, Integer, and Bool arms. */
typedef struct {
  const char *op;
  const char *fn;       /* "and" / "or" / "xor" / "shl" / "shr" */
  const char *bool_op;  /* "&&" / "||" / "!=" for bool & | ^ */
  signed char bit_code; /* 0=&, 1=|, 2=^, -1=shift */
  unsigned char is_shift, is_shl, is_shr;
} BitOp;

static const BitOp *find_bit_op(const char *op) {
  static const BitOp T[] = {
    { "&",  "and", "&&", 0, 0, 0, 0 },
    { "|",  "or",  "||", 1, 0, 0, 0 },
    { "^",  "xor", "!=", 2, 0, 0, 0 },
    { "<<", "shl", NULL, -1, 1, 1, 0 },
    { ">>", "shr", NULL, -1, 1, 0, 1 },
  };
  if (!op) return NULL;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].op, op)) return &T[i];
  return NULL;
}

/* Poly binary arithmetic and named division dispatch table. */
enum {
  PBO_REOPEN = 1, /* eligible for emit_poly_reopened_binop (+ - * / %) */
  PBO_POW    = 2, /* ** (selects helper via poly_pow_fn(rt)) */
  PBO_NAMED  = 4, /* named division (only when !ty_is_numeric(rt) && !user_defines_or_reads) */
  PBO_UNBOX  = 8, /* unbox concrete scalar/array/complex result from sp_RbVal */
};
typedef struct {
  const char *op;
  const char *fn;
  unsigned char flags;
} PolyBinOp;

static const PolyBinOp *find_poly_binop(const char *op) {
  static const PolyBinOp T[] = {
    { "+",         "sp_poly_add",       PBO_REOPEN },
    { "-",         "sp_poly_sub",       PBO_REOPEN },
    { "*",         "sp_poly_mul",       PBO_REOPEN },
    { "/",         "sp_poly_div",       PBO_REOPEN },
    { "%",         "sp_poly_mod",       PBO_REOPEN },
    { "**",        NULL,                PBO_POW },
    { "quo",       "sp_poly_quo",       PBO_NAMED },
    { "fdiv",      "sp_poly_fdiv_v",    PBO_NAMED | PBO_UNBOX },
    { "div",       "sp_poly_div_m",     PBO_NAMED | PBO_UNBOX },
    { "divmod",    "sp_poly_divmod",    PBO_NAMED | PBO_UNBOX },
    { "modulo",    "sp_poly_modulo",    PBO_NAMED | PBO_UNBOX },
    { "remainder", "sp_poly_remainder", PBO_NAMED | PBO_UNBOX },
  };
  if (!op) return NULL;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].op, op)) return &T[i];
  return NULL;
}

/* ---- nil out of band: an emitter whose C result is an sp_oint / sp_ofloat
   leaves it bare when the node is one (node_is_oint: the dispatcher's
   consumer takes the oint) and otherwise reads it as the plain scalar through
   sp_oint_arg (TypeError for nil) -- the same wrap the dispatcher applies to an
   oint producer, applied here because this emitter decides the form. */
/* A call the analysis typed nil or void (`:s <=> 3`) has no number to
   unwrap: its oint is left bare, discarded or boxed as nil by the consumer. */
static int oint_unwrap_wanted(Compiler *c, int id) { return !repr_opt_producer(c, id) && oint_kind(repr_as_ty(c, id)); }
static void oint_unwrap_open(Compiler *c, int id, TyKind t, Buf *b) { if (oint_unwrap_wanted(c, id)) buf_printf(b, "%s(", oint_arg(t)); }
static void oint_unwrap_close(Compiler *c, int id, Buf *b) { if (oint_unwrap_wanted(c, id)) buf_puts(b, ")"); }
/* A plain answer where the call's consumer wants its oint form (the
   analysis marks the call nullable): wrapped as never nil. */

/* The receiver of an Integer bit operator. For a shift, an Integer slot
   that can hold nil (cmp_operand_may_be_nil) is tested first: nil has no
   << or >>, and a nil shifted as a number answered one (`>> 1` of a nil
   attribute answered -4611686018427387904). & | ^ are left as they
   were: the marking counts every typed array element read, and the test
   cost the bit-twiddling loops (nqueens) a branch per operand. */
static void emit_int_bit_recv(Compiler *c, int recv, TyKind rt, const char *conv,
                              const char *name, Buf *b) {
  if (rt != TY_INT || !is_shift_op(name) || !cmp_operand_may_be_nil(c, recv)) {
    /* (a variable's nil is tested where it is read as a number: the test
       names the operator, sp_oint_bitrecv) */
    if (rt == TY_INT && !is_shift_op(name) && nt_is_lvar_or_ivar_read_kind(nt_kind(c->nt, recv)) &&
        repr_opt_kind(c, recv) == TY_INT) {
      /* (only where the read is tested: one the flow knows holds an
         Integer reads the word as before) */
      Buf rb; memset(&rb, 0, sizeof rb);
      emit_poly_unboxed(c, recv, rt, conv, &rb);
      size_t rn = rb.p ? strlen(rb.p) : 0;
      if (rn > 13 && !strncmp(rb.p, "sp_oint_arg(", 12) && rb.p[rn - 1] == ')')
        buf_printf(b, "sp_oint_bitrecv(%.*s, \"%s\")", (int)(rn - 13), rb.p + 12, name);
      else buf_puts(b, rb.p ? rb.p : "");
      free(rb.p);
      return;
    }
    emit_poly_unboxed(c, recv, rt, conv, b);
    return;
  }
  (void)conv;
  emit_scalar_operand_op(c, recv, name, b);   /* NoMethodError for nil */
}

/* See codegen_internal.h. The receiver is evaluated before an allocating
   argument and rooted across it. A nullable String compared by identity
   with a box or nil takes this too. */
void emit_value_identity(Compiler *c, int recv, int arg, Buf *b) {
  int operand[2] = { recv, arg }, t[2];
  buf_puts(b, "({ ");
  for (int i = 0; i < 2; i++)
    t[i] = hold_operand(c, operand[i], TY_POLY, 1, ++g_tmp,
                        i == 0 && operand_may_allocate(c, arg), " ", b);
  buf_printf(b, "sp_poly_equal(_t%d, _t%d); })", t[0], t[1]);
}

/* An operand whose evaluation cannot raise: a variable read, a literal, a
   constant the program defines. */
static int cmp_operand_cannot_raise(Compiler *c, int id) {
  switch (nt_kind(c->nt, id)) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode:
    case NK_IntegerNode: case NK_FloatNode:
      return 1;
    case NK_ConstantReadNode:
      return subtree_is_pure_read(c, id);
    default:
      return 0;
  }
}

/* `recv OP arg` on two Integer or two Float values, at least one of which can
   be nil: each side that can is unwrapped where it is read, the left as the
   receiver (NoMethodError for nil), the right as the comparison's operand
   (the Comparable ArgumentError), unless the nil narrowing proved it non-nil
   (narl/narr).

   A Float element of an array the loop holds the header of reads nil-free in
   range instead, as under `+ - * /` (emit_nilfree_cmp_operand): only its
   out-of-range read unwraps, with the comparison's error. The left one
   raises before the right one is evaluated, so only against a right operand
   that cannot raise. The right one is evaluated after the left one has been
   unwrapped, so a nil on the left raises NoMethodError, as CRuby's dispatch
   does. */
static void emit_guarded_cmp(Compiler *c, int recv, int arg, const char *name, TyKind rt, TyKind cat,
                             int rawl, int rawr, int narl, int narr, Buf *b) {
  int tg = ++g_tmp;
  TyKind rht = (rt == TY_FLOAT || rt == TY_RATIONAL) ? TY_FLOAT : TY_INT;
  Buf lnf = {0}, rnf = {0};
  int fl = 0, fr = 0;
  if (rt == TY_FLOAT && cat == TY_FLOAT) {
    if (rawl && !narl && cmp_operand_cannot_raise(c, arg) && emit_nilfree_cmp_operand(c, recv, name, 1, NULL, &lnf))
      fl = 1;
    if (rawr && !narr && emit_nilfree_cmp_operand(c, arg, name, 0, NULL, &rnf))
      fr = 1;
  }
  /* a left that may be nil against a right that can raise: CRuby evaluates
     both before it dispatches, so each is held with its nil and unwrapped
     after both ran, the left first (NoMethodError), then the right (the
     Comparable ArgumentError) */
  if (!fl && !narl && cmp_operand_may_be_nil(c, recv) && !cmp_operand_cannot_raise(c, arg) && cat == rt) {
    int ro = !narr && cmp_operand_may_be_nil(c, arg);
    const char *ot = rt == TY_FLOAT ? "sp_ofloat" : "sp_oint", *pt = rt == TY_FLOAT ? "sp_float" : "sp_int";
    buf_printf(b, "({ %s _t%do = ", ot, tg); emit_oint_expr(c, recv, rt, b);
    if (ro) { buf_printf(b, "; %s _t%dro = ", ot, tg); emit_oint_expr(c, arg, rt, b); }
    else { buf_printf(b, "; %s _t%d_r = ", pt, tg); emit_expr(c, arg, b); }
    buf_printf(b, "; %s _t%d = %s(_t%do, \"%s\");", pt, tg, rt == TY_FLOAT ? "sp_ofloat_val" : "sp_oint_val", tg, name);
    if (ro) buf_printf(b, " %s _t%d_r = %s(_t%dro, \"%s\", \"%s\");", pt, tg,
                       rt == TY_FLOAT ? "sp_ofloat_cmp_opnd" : "sp_oint_cmp_opnd", tg, name, rt == TY_FLOAT ? "Float" : "Integer");
    buf_printf(b, " _t%d %s _t%d_r; })", tg, name, tg);
    free(lnf.p); free(rnf.p);
    return;
  }
  buf_printf(b, "({ %s _t%d = ", rt == TY_FLOAT ? "sp_float" : "sp_int", tg);
  if (fl) buf_puts(b, lnf.p);
  else if (!narl && cmp_operand_may_be_nil(c, recv)) emit_scalar_operand_op(c, recv, name, b);
  else emit_expr(c, recv, b);
  buf_printf(b, ", _t%d_r = ", tg);
  if (fr) buf_puts(b, rnf.p);
  else if (cat == TY_POLY) {
    buf_printf(b, "%s(", rht == TY_FLOAT ? "sp_poly_to_f" : "sp_poly_to_i");
    emit_expr(c, arg, b); buf_puts(b, ")");
  }
  else if (!narr && cmp_operand_may_be_nil(c, arg)) {
    buf_printf(b, "%s(", rt == TY_FLOAT ? "sp_ofloat_cmp_opnd" : "sp_oint_cmp_opnd");
    emit_oint_expr(c, arg, rt, b);
    buf_printf(b, ", \"%s\", \"%s\")", name, rt == TY_FLOAT ? "Float" : "Integer");
  }
  else emit_expr(c, arg, b);
  free(lnf.p);
  free(rnf.p);
  buf_printf(b, "; _t%d %s _t%d_r; })", tg, name, tg);
}

/* An element read `a[i]` of an Integer or Float array -- a plain call of
   [] with one argument -- whose oint a `<=>` reads: answers its receiver
   and index nodes, or 0. */
static int cmp_elem_read(Compiler *c, int node, TyKind t, int *arr, int *idx) {
  const NodeTable *nt = c->nt;
  if (nt_kind(nt, node) != NK_CallNode || nt_ref(nt, node, "block") >= 0) return 0;
  const char *nm = nt_str(nt, node, "name");
  if (!is_aref_name(nm)) return 0;
  int r = nt_ref(nt, node, "receiver"), ac = 0;
  int an = nt_ref(nt, node, "arguments");
  const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &ac) : NULL;
  if (r < 0 || ac != 1 || repr_as_ty(c, av[0]) != TY_INT) return 0;
  Repr rr = repr_of(c, r);
  if (rr.elem != (t == TY_FLOAT ? TY_FLOAT : TY_INT)) return 0;
  if (rr.kind == RK_BOXED || cplan_user(c, node).dispatch != CP_NONE) return 0;
  *arr = r; *idx = av[0];
  return 1;
}

/* The C test that boxed value `v` belongs to a builtin class on which the
   program defines its own <=> (`class Integer; def <=>(o) = ...; end`), or
   0 when it defines none: such a value takes the program's method through
   the boxed method dispatch, any other the runtime's compare
   (sp_poly_spaceship), which knows only the builtin one. */
static int poly_cmp_reopen_test(Compiler *c, int id, int recv, const char *v, char *out, size_t cap) {
  static const struct { int cls; const char *tags; } owners[] = {
    { CORE_INTEGER, "%s.tag == SP_TAG_INT || %s.tag == SP_TAG_BIGINT" },
    { CORE_FLOAT,   "%s.tag == SP_TAG_FLT" },
    { CORE_NUMERIC, "%s.tag == SP_TAG_INT || %s.tag == SP_TAG_BIGINT || %s.tag == SP_TAG_FLT" },
    { CORE_STRING,  "sp_rbval_is_string(%s)" },
    { CORE_SYMBOL,  "%s.tag == SP_TAG_SYM" },
    { CORE_TRUECLASS,  "(%s.tag == SP_TAG_BOOL && %s.v.i)" },
    { CORE_FALSECLASS, "(%s.tag == SP_TAG_BOOL && !%s.v.i)" },
  };
  size_t n = 0; out[0] = '\0';
  for (size_t i = 0; i < sizeof owners / sizeof owners[0]; i++) {
    int k = comp_core_class(c, owners[i].cls);
    if (k < 0) continue;
    int mi = owners[i].cls == CORE_STRING ? cplan_core_method(c, id, CORE_STRING, "<=>")
                                          : cplan_implied_target(c, id, recv, k, "<=>", 0, NULL);
    if (mi < 0) continue;
    char one[200];
    snprintf(one, sizeof one, owners[i].tags, v, v, v);
    n += (size_t)snprintf(out + n, n < cap ? cap - n : 0, "%s(%s)", n ? " || " : "", one);
  }
  return out[0] != '\0';
}
static int g_cmp_reopen_id = -1;

/* Integer shifts, <=>, the comparison and equality operators, and is_a? on a poly receiver */
/* `==` / `!=` where either side is an Integer or Float that can be nil:
   nil's own equality, as CRuby's (nil == x only for a nil x), where the
   plain compare unwrapped the nil and raised. Two numbers of one kind
   compare their values through sp_oint_eq / sp_ofloat_eq; an Integer
   against a Float through sp_int_flt_cmp, exact for every value; a boxed
   operand through sp_poly_eq. Any other operand kind is left to the
   general arm. Answers 1 when it emitted. */
static int emit_nil_aware_num_eq(Compiler *c, int id, const char *name, int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  if (recv < 0 || argc != 1 || !is_eq_or_ne(name)) return 0;
  if (!oint_kind(rt)) return 0;
  /* (a `!=` whose receiver's class the program gives an == is that ==, negated: emit_case_eq_call's arm) */
  if (name[0] == '!' && prim_reopened_eq(c, rt, id)) return 0;
  Repr ar = repr_of(c, argv[0]);
  TyKind at = ar.as_ty;
  int a_num = oint_kind(at), a_poly = ar.kind == RK_BOXED || at == TY_UNKNOWN;
  if (!a_num && !a_poly) return 0;
  if (!repr_has_opt(c, recv) && !(a_num && repr_has_opt(c, argv[0]))) return 0;
  int ne = name[0] == '!';
  /* (a reopened Integer#== or Float#== answers `!=` too, where the class has no != of its own: the call as
     `==`, negated, whose nil receiver answers nil's ==) */
  int rci = comp_core_class(c, rt == TY_INT ? CORE_INTEGER : CORE_FLOAT);
  int emi = rci >= 0 ? cplan_method_target(c, id, rci, "==", CT_OWN, NULL) : -1;
  if (emi >= 0) {
    if (!ne || cplan_has_method(c, id, rci, "!=", CT_OWN)) return 0;
    TyKind mr = c->scopes[emi].ret;
    if ((mr != TY_BOOL && mr != TY_POLY) || repr_method_ret_is_handle(&c->scopes[emi])) return 0;
    Buf eqb; memset(&eqb, 0, sizeof eqb);
    emit_as_equality(c, id, 0, &eqb);
    int boxed = repr_of(c, id).kind == RK_BOXED;
    buf_printf(b, "%s(!%s(%s))%s", boxed ? "sp_box_bool" : "", mr == TY_POLY ? "sp_poly_truthy" : "", eqb.p ? eqb.p : "0", "");
    free(eqb.p);
    return 1;
  }
  int tl = ++g_tmp, tr = ++g_tmp;
  /* against a number literal of the same kind: the flag and the value,
     with no oint built for the literal */
  NodeKind ak = nt_kind(c->nt, argv[0]);
  if (rt == at && !repr_has_opt(c, argv[0]) &&
      ((rt == TY_INT && ak == NK_IntegerNode) || (rt == TY_FLOAT && ak == NK_FloatNode))) {
    /* an element of an array a loop holds the header of (`flags[i] == 1`):
       below the nil-free length the slot itself is compared with the
       literal, which no nil equals; the rest reads it with its nil */
    const NodeTable *nt = c->nt;
    int er = nt_kind(nt, recv) == NK_CallNode && nt_name_is(nt, recv, SYM_AREF)
             && nt_ref(nt, recv, "block") < 0 ? nt_ref(nt, recv, "receiver") : -1;
    int ea = nt_ref(nt, recv, "arguments"), ean = 0;
    const int *eav = er >= 0 && ea >= 0 ? nt_arr(nt, ea, "arguments", &ean) : NULL;
    TyKind ert = er >= 0 ? repr_of(c, er).elem : TY_UNKNOWN;
    char hd[48], hl[48], hw[48];
    if (eav && ean == 1 && ert == rt &&
        (repr_as_ty(c, eav[0]) == TY_INT || hc_promoted_int(c, eav[0])) && !repr_has_opt(c, eav[0]) &&
        !view_nil_cold(c, er) &&
        hc_array(c, er, rt == TY_FLOAT, hd, hl, hw, sizeof hd)) {
      char hr[48]; hc_read_len(hd, hr, sizeof hr);
      const char *eq = ne ? "!=" : "==";
      char redo[160];
      buf_puts(b, "({ "); emit_int_index_late(c, eav[0], tl, redo, sizeof redo, b);
      buf_printf(b, "; SP_LIKELY((unsigned long long)_t%d < (unsigned long long)%s) ? (%s[_t%d] %s ", tl, hr, hd, tl, eq);
      emit_expr(c, argv[0], b);
      buf_printf(b, ") : %s({ %s _t%d = sp_%sArray_oget(", redo, oint_ctype(rt), tr, rt == TY_INT ? "Int" : "Float");
      emit_expr(c, er, b);
      buf_printf(b, ", _t%d); %s_t%d.nil %s _t%d.v %s ", tl, ne ? "" : "!", tr, ne ? "||" : "&&", tr, eq);
      emit_expr(c, argv[0], b);
      buf_printf(b, "; })%s; })", *redo ? ")" : "");
      return 1;
    }
    buf_printf(b, "({ %s _t%d = ", oint_ctype(rt), tl); emit_oint_expr(c, recv, rt, b);
    buf_printf(b, "; %s_t%d.nil %s _t%d.v %s ", ne ? "" : "!", tl, ne ? "||" : "&&", tl, ne ? "!=" : "==");
    emit_expr(c, argv[0], b);
    buf_puts(b, "; })");
    return 1;
  }
  buf_printf(b, "({ %s _t%d = ", oint_ctype(rt), tl); emit_oint_expr(c, recv, rt, b);
  if (a_poly) {
    buf_printf(b, "; sp_RbVal _t%d = ", tr); emit_boxed(c, argv[0], b);
    buf_printf(b, "; %s(_t%d.nil ? sp_poly_nil_p(_t%d) : sp_poly_eq(%s(_t%d.v), _t%d)); })",
               ne ? "!" : "", tl, tr, rt == TY_FLOAT ? "sp_box_float" : "sp_box_int", tl, tr);
    return 1;
  }
  buf_printf(b, "; %s _t%d = ", oint_ctype(at), tr); emit_oint_expr(c, argv[0], at, b);
  if (rt == at)
    buf_printf(b, "; %s%s(_t%d, _t%d); })", ne ? "!" : "", rt == TY_FLOAT ? "sp_ofloat_eq" : "sp_oint_eq", tl, tr);
  else if (rt == TY_INT)
    buf_printf(b, "; %s(_t%d.nil ? _t%d.nil : (!_t%d.nil && sp_int_flt_cmp(_t%d.v, _t%d.v) == 0)); })",
               ne ? "!" : "", tl, tr, tr, tl, tr);
  else
    buf_printf(b, "; %s(_t%d.nil ? _t%d.nil : (!_t%d.nil && sp_int_flt_cmp(_t%d.v, _t%d.v) == 0)); })",
               ne ? "!" : "", tl, tr, tr, tr, tl);
  return 1;
}

/* `5 == v` / `5 != v` where v may be nil and the program gives NilClass an ==: a number asks the operand's ==
   (num_equal), as sp_poly_eq_value does of a boxed pair. Answers 1 when it emitted. */
static int emit_num_eq_nil_reopened(Compiler *c, int id, const char *name, int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  if (recv < 0 || argc != 1 || !is_eq_or_ne(name) || repr_of(c, recv).kind == RK_BOXED) return 0;
  if (!ty_is_int_or_float(rt) && rt != TY_BIGINT) return 0;
  Repr ar = repr_of(c, argv[0]);
  if (ar.as_ty != TY_NIL && ar.kind != RK_BOXED && !ar.may_nil && !repr_has_opt(c, argv[0])) return 0;
  if (!prim_reopened_eq(c, TY_NIL, -1) || prim_reopened_eq(c, rt == TY_BIGINT ? TY_INT : rt, id) || cplan_user(c, id).mi >= 0)
    return 0;
  int ta = ++g_tmp, tb = ++g_tmp, boxed = repr_of(c, id).kind == RK_BOXED;
  buf_printf(b, "({ sp_RbVal _t%d = ", ta); emit_boxed(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", ta, tb); emit_boxed(c, argv[0], b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %ssp_poly_eq_value(_t%d, _t%d, %d)%s; })", tb, boxed ? "" : "sp_poly_truthy(", ta, tb,
             name[0] == '!', boxed ? "" : ")");
  return 1;
}

/* The equality arms ahead of emit_call_compare_arms' own: a nil-aware
   Integer or Float ==, and the String identity arms (a nullable String's
   NULL, a call's shared String answer) */
static int emit_compare_lead_arms(Compiler *c, int id, const char *name, int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  if (emit_delegate_undef_arm(c, id, recv, argc, argv, b)) return 1;
  if (emit_num_eq_nil_reopened(c, id, name, recv, argc, argv, rt, b)) return 1;
  if (emit_nil_aware_num_eq(c, id, name, recv, argc, argv, rt, b)) return 1;
  /* A nullable String's NULL is nil, whether held as text or a handle.
     The ordinary String arms assume a String even against nil or a box. */
  if (recv >= 0 && argc == 1 && is_identity_query(name) && is_equality_name(name) &&
      comp_recv_type(c, recv) == TY_STRING && repr_of(c, recv).may_nil &&
      (repr_of(c, argv[0]).kind == RK_BOXED || repr_as_ty(c, argv[0]) == TY_NIL ||
       (repr_of(c, argv[0]).may_nil && repr_as_ty(c, argv[0]) != TY_STRING))) {
    emit_value_identity(c, recv, argv[0], b);
    return 1;
  }
  return 0;
}

/* `<=>` on a boxed receiver of a class whose <=> the program defines takes
   the program's method (poly_cmp_reopen_test); the call is emitted again
   for that arm with this one skipped (g_cmp_reopen_id), which reaches the
   boxed method dispatch. The dispatch goes first, with the receiver bound
   to the held box: where it declines (no program method takes this
   argument), the runtime's compare stands, as before. Answers 0 when it
   emitted nothing. */
static int emit_cmp_reopen_arm(Compiler *c, int id, int recv, const int *argv, Buf *b) {
  char rtest[640], rv[32];
  int rt0 = ++g_tmp;
  snprintf(rv, sizeof rv, "_t%d", rt0);
  if (g_cmp_reopen_id == id || g_argov.n >= MAX_ARG_OVERRIDE ||
      !poly_cmp_reopen_test(c, id, recv, rv, rtest, sizeof rtest))
    return 0;
  int mk = view_bind_temp(recv, rt0);
  int sv = g_cmp_reopen_id; g_cmp_reopen_id = id;
  Buf db; memset(&db, 0, sizeof db);
  Buf *svp = g_pre; Buf dpre; memset(&dpre, 0, sizeof dpre); g_pre = &dpre;
  int ok = emit_poly_method_dispatch(c, id, &db);
  g_pre = svp;
  g_cmp_reopen_id = sv;
  view_unbind(mk);
  if (ok && !(dpre.p && dpre.p[0])) {
    int cmp_poly = repr_of(c, id).kind == RK_BOXED;
    buf_printf(b, "({ sp_RbVal %s = ", rv); emit_boxed(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT_RBVAL(%s); (%s) ? (%s) : ", rv, rtest, db.p ? db.p : "0");
    if (cmp_poly) buf_puts(b, "sp_box_oint("); else oint_unwrap_open(c, id, TY_INT, b);
    buf_printf(b, "sp_poly_spaceship(%s, ", rv); emit_boxed(c, argv[0], b); buf_puts(b, ")");
    if (cmp_poly) buf_puts(b, ")"); else oint_unwrap_close(c, id, b);
    buf_puts(b, "; })");
    free(db.p); free(dpre.p);
    return 1;
  }
  free(db.p); free(dpre.p);
  return 0;
}

/* `<=>` of two element reads of arrays of one kind (a comparator's
   `keys[a] <=> keys[b]`): each array and index is held once, and where both
   arrays hold no nil and both indices are in range the two elements are
   loaded and compared plain, with no nil flag; any other case reads each
   with its nil (oget). Answers 0, emitting nothing, for other operands. */
static int emit_cmp_two_elem_reads(Compiler *c, int id, int recv, int arg, TyKind lrt, TyKind lat, int ta, int tb, Buf *b) {
  int la, li, ra, ri;
  if (!(lrt == lat && (ty_is_int_or_float(lrt)) &&
        cmp_elem_read(c, recv, lrt, &la, &li) && cmp_elem_read(c, arg, lat, &ra, &ri)))
    return 0;
  const char *k = lrt == TY_FLOAT ? "Float" : "Int";
  const char *off = lrt == TY_FLOAT ? "" : "->start";
  oint_unwrap_open(c, id, TY_INT, b);
  buf_printf(b, "({ sp_%sArray *_a%d = ", k, ta); emit_expr(c, la, b);
  buf_printf(b, "; sp_int _i%d = ", ta); emit_int_expr(c, li, b);
  buf_printf(b, "; sp_%sArray *_a%d = ", k, tb); emit_expr(c, ra, b);
  buf_printf(b, "; sp_int _i%d = ", tb); emit_int_expr(c, ri, b);
  buf_printf(b, "; SP_LIKELY(_a%d && !_a%d->nilbits && (unsigned long long)_i%d < (unsigned long long)_a%d->len &&"
                " _a%d && !_a%d->nilbits && (unsigned long long)_i%d < (unsigned long long)_a%d->len) ? ",
             ta, ta, ta, ta, tb, tb, tb, tb);
  char la_t[64], lb_t[64];
  if (*off) {
    snprintf(la_t, sizeof la_t, "_a%d->data[_a%d->start + _i%d]", ta, ta, ta);
    snprintf(lb_t, sizeof lb_t, "_a%d->data[_a%d->start + _i%d]", tb, tb, tb);
  }
  else {
    snprintf(la_t, sizeof la_t, "_a%d->data[_i%d]", ta, ta);
    snprintf(lb_t, sizeof lb_t, "_a%d->data[_i%d]", tb, tb);
  }
  if (lrt == TY_FLOAT)
    buf_printf(b, "({ sp_float _x%d = %s, _y%d = %s; (isnan((sp_float)_x%d) || isnan((sp_float)_y%d)) ? sp_oint_nil()"
                  " : sp_oint_of((sp_int)((_x%d > _y%d) - (_x%d < _y%d))); })",
               ta, la_t, ta, lb_t, ta, ta, ta, ta, ta, ta);
  else
    buf_printf(b, "({ sp_int _x%d = %s, _y%d = %s; sp_oint_of((_x%d > _y%d) - (_x%d < _y%d)); })",
               ta, la_t, ta, lb_t, ta, ta, ta, ta);
  /* the rest: each element with its nil, nil <=> nil 0, a nil and a
     number nil */
  const char *ot = oint_ctype(lrt);
  buf_printf(b, " : ({ %s _o%d = sp_%sArray_oget(_a%d, _i%d), _o%d = sp_%sArray_oget(_a%d, _i%d);",
             ot, ta, k, ta, ta, tb, k, tb, tb);
  buf_printf(b, " (_o%d.nil || _o%d.nil) ? ((_o%d.nil && _o%d.nil) ? sp_oint_of(0) : sp_oint_nil()) : ",
             ta, tb, ta, tb);
  if (lrt == TY_FLOAT)
    buf_printf(b, "(isnan((sp_float)_o%d.v) || isnan((sp_float)_o%d.v)) ? sp_oint_nil()"
                  " : sp_oint_of((sp_int)((_o%d.v > _o%d.v) - (_o%d.v < _o%d.v))); }); })",
               ta, tb, ta, tb, ta, tb);
  else
    buf_printf(b, "sp_oint_of((_o%d.v > _o%d.v) - (_o%d.v < _o%d.v)); }); })", ta, tb, ta, tb);
  oint_unwrap_close(c, id, b);
  return 1;
}

/* is_a? / kind_of? / instance_of? against a class the static type cannot
   tell apart from its sibling, asked of the runtime object: Queue and
   SizedQueue (its bound), Enumerator::Chain and ::Product (its flag). 1 when
   it emitted. Kept out of emit_call_compare_arms for its length. */
static int emit_isa_runtime_flag_class(Compiler *c, const NodeTable *nt, const char *name, TyKind eff_rt,
                                       int recv, const int *argv, Buf *b) {
  /* Queue and SizedQueue are one runtime object told apart by its bound, so
     these two cannot be answered statically from TY_QUEUE alone -- a
     SizedQueue reported false for its own class (#3466). */
  { char qbuf[192]; int qci = -1;
    const char *qcn = isa_match_class(c, argv[0], qbuf, sizeof qbuf, &qci);
    if (!qcn) qcn = key_name(c, argv[0]);
    if (qcn && (qci < 0 || class_is_builtin_class_reopen(c, qci)) &&
        !strncmp(qcn, "Thread::", 8) && is_thread_class_name(qcn + 8))
      qcn += 8;
    if (eff_rt == TY_QUEUE && qcn && (qci < 0 || class_is_builtin_class_reopen(c, qci)) &&
        (is_queue_class_name(qcn))) {
      int tq3 = ++g_tmp;
      int want_sized = sp_streq(qcn, "SizedQueue");
      buf_printf(b, "({ sp_queue *_t%d = ", tq3); emit_expr(c, recv, b);
      /* is_a?(Queue) is true for both (SizedQueue < Queue); instance_of? and
         is_a?(SizedQueue) read the bound. */
      if (!want_sized && !is_instance_of_query(name))
        buf_printf(b, class_test_null_nil(c, recv, eff_rt) ? "; (sp_bool)(_t%d != NULL); })" : "; (void)_t%d; (sp_bool)1; })", tq3);
      else if (class_test_null_nil(c, recv, eff_rt))
        buf_printf(b, "; (sp_bool)(_t%d && (sp_Queue_max(_t%d) > 0) == %d); })", tq3, tq3, want_sized ? 1 : 0);
      else
        buf_printf(b, "; (sp_bool)((sp_Queue_max(_t%d) > 0) == %d); })", tq3, want_sized ? 1 : 0);
      return 1;
    }
    /* A Monitor is a Mutex with its reentrant flag on, so TY_MUTEX alone
       cannot tell Monitor from Thread::Mutex either; neither class is the
       other's ancestor, so each query reads the flag. */
    if (eff_rt == TY_MUTEX && qcn && (qci < 0 || class_is_builtin_class_reopen(c, qci)) &&
        (sp_streq(qcn, "Mutex") || (sp_streq(qcn, "Monitor") && sp_feature_enabled("monitor")))) {
      buf_puts(b, "sp_mutex_is_monitor("); emit_expr(c, recv, b);
      buf_printf(b, ", %d)", sp_streq(qcn, "Monitor") ? 1 : 0);
      return 1;
    } }
  /* A chain and a product are one Enumerator object told apart by a flag
     (is_chain / is_product), as #class reads it, so is_a?(Enumerator::Chain)
     and is_a?(Enumerator::Product) are asked at run time; from TY_ENUMERATOR
     alone they folded to false. Both classes are leaves under Enumerator,
     so instance_of? asks the same. */
  if (eff_rt == TY_ENUMERATOR) {
    char eqbuf[192];
    int eci = -1;
    const char *eq = isa_match_class(c, argv[0], eqbuf, sizeof eqbuf, &eci);
    const char *fld = NULL;
    if (eq && (eci < 0 || class_is_builtin_class_reopen(c, eci)))
      fld = builtin_enumerator_flag_field(eci >= 0 ? class_ruby_name(c, eci) : eq);
    if (!fld && eci < 0 && nt_kind(nt, argv[0]) == NK_ConstantPathNode &&
        const_node_class_ref(c, argv[0]) == CLASS_REF_NONE &&
        !const_node_builtin_name(c, argv[0])) {
      int epar = nt_ref(nt, argv[0], "parent");
      const char *ecn = nt_str(nt, argv[0], "name");
      const char *epbn = epar >= 0 ? const_node_builtin_name(c, epar) : NULL;
      if (!epbn && epar >= 0 && nt_kind(nt, epar) == NK_ConstantReadNode &&
          const_node_class_ref(c, epar) == CLASS_REF_NONE)
        epbn = nt_str(nt, epar, "name");
      if (epbn && ecn) {
        char pbuf[192];
        snprintf(pbuf, sizeof pbuf, "%s::%s", epbn, ecn);
        fld = builtin_enumerator_flag_field(pbuf);
      }
    }
    if (fld) {
      int te = ++g_tmp;
      buf_printf(b, "({ sp_Enumerator *_t%d = ", te); emit_expr(c, recv, b);
      buf_printf(b, "; (sp_bool)(_t%d && _t%d->%s); })", te, te, fld);
      return 1;
    }
    if (is_instance_of_query(name) && eq && (eci < 0 || class_is_builtin_class_reopen(c, eci)) &&
        builtin_core_class_slot(eq) == CORE_ENUMERATOR) {
      int te = ++g_tmp;
      buf_printf(b, "({ sp_Enumerator *_t%d = ", te); emit_expr(c, recv, b);
      buf_printf(b, "; (sp_bool)(_t%d && !_t%d->is_chain && !_t%d->is_product && !_t%d->is_aseq); })", te, te, te, te);
      return 1;
    }
  }
  if (eff_rt == TY_METHOD) {
    char mbuf[192];
    int mci = -1;
    const char *mcn = isa_match_class(c, argv[0], mbuf, sizeof mbuf, &mci);
    if (!mcn) mcn = key_name(c, argv[0]);
    if (mcn && (mci < 0 || class_is_builtin_class_reopen(c, mci)) &&
        (sp_streq(mcn, "Method") || sp_streq(mcn, "UnboundMethod"))) {
      int tm = ++g_tmp;
      buf_printf(b, "({ sp_BoundMethod *_t%d = ", tm); emit_expr(c, recv, b);
      buf_printf(b, "; (sp_bool)(_t%d && %s_t%d->unbound); })",
                 tm, sp_streq(mcn, "UnboundMethod") ? "" : "!", tm);
      return 1;
    }
  }
  return 0;
}

/* Does a program class (not a reopened builtin) answer the kind query
   `name` with a method of its own? The chain lookup sees an alias and an
   inherited definition, as the dispatch's arm count and the analyzer's
   answer type (an_user_ret_disagrees) do: a query a class only aliased
   (`def is_a?(k) ...; alias kind_of? is_a?`) was typed by the analyzer as
   the dispatch's box, while this asked for a def of the name itself,
   found none, and the static class test below put a bare C truth value
   where the box was expected. */
static int kind_query_overridden(Compiler *c, int id, const char *name) {
  for (int k = 0; k < c->nclasses; k++)
    if (!is_builtin_reopen(c->classes[k].name) && cplan_has_method(c, id, k, name, 0)) return 1;
  return 0;
}
/* Is kind query `id` on a boxed receiver the general dispatch's? When a
   program class defines the query, an instance of it reached through the
   box answers with its own method, which the class tests below never ask;
   the dispatch's arms reach it, and answer every other value with the
   builtin test -- by emitting this same call again as its builtin arm
   (g_pd_skip), which the tests below are then for. */
static int kind_query_to_dispatch(Compiler *c, int id, const char *name, TyKind rt) {
  return rt == TY_POLY && g_arm.pd_skip != id && kind_query_overridden(c, id, name);
}

/* Does `<`, `<=`, `>` or `>=` (`name`) find no method on a receiver of the
   builtin type rt, whatever it holds at run time: true or false, or one of
   the classes with no `<=>` of their own (obj_cmp_by_identity: Regexp,
   Exception, Proc, ...), none of which has Comparable or the operators.
   Only while the program cannot give one: no method of it takes the name
   (a def, an alias, method_missing, ...), no Comparable reaches a builtin
   class or module (a reopened Regexp, Object or Kernel) or an exception
   class, which an Exception-typed value may be an instance of, and no
   include or prepend at the top level (which gives Object the module) may
   bring Comparable in: one of Comparable itself or of a module the record
   does not know, one reaching it, also one under a condition. */
static int builtin_recv_lacks_cmp(Compiler *c, TyKind rt, const char *name) {
  if (rt != TY_BOOL && !obj_cmp_by_identity(rt)) return 0;
  if (!an_name_binder_free(c, name)) return 0;
  for (int k = 0; k < c->nclasses; k++)
    if (comp_comparable_reaches(c, k) &&
        (class_is_exc_subclass(c, k) || is_native_class_name(c->classes[k].name))) return 0;
  int nmx = 0;
  const LrMixin *mx = elab_class_mixins(c, -1, &nmx);
  for (int i = 0; i < nmx; i++)
    if (mx[i].kind != LR_EXTEND && (mx[i].mod < 0 || comp_comparable_reaches(c, mx[i].mod))) return 0;
  return 1;
}

/* `<`, `<=`, `>` or `>=` on such a receiver (builtin_recv_lacks_cmp):
   CRuby's NoMethodError once the argument has run. An `e >= 0` in a method
   only a computed `send(name, e)` may reach was refused, though CRuby runs
   the program and raises only if the call is made. Asked ahead of the
   operand arms, in emit_call_operator_arms and emit_call_compare_arms: a
   boxed argument (an Integer under --int-overflow=promote) took the
   run-time compare, which raised ArgumentError. Answers whether it emitted
   the call. */
static int emit_builtin_recv_cmp_raise(Compiler *c, const char *name, int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  if (recv < 0 || argc != 1 || !find_rel_op(name) ||
      !builtin_recv_lacks_cmp(c, rt, name)) return 0;
  int tv = hoist_boxed_rooted(c, recv);
  buf_puts(b, "({ (void)(");
  emit_expr_for_effect(c, argv[0], b);
  buf_printf(b, "); (sp_bool)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), 0); })", name, tv);
  return 1;
}

/* `<`, `<=`, `>`, `>=` on a receiver with no static type (an unresolved
   call, a slot the fixpoint could not settle): it still has a boxed form,
   so compare at run time, as the arithmetic operators do (#3781). */
static int emit_untyped_recv_cmp(Compiler *c, const char *name, int recv, int arg, Buf *b) {
  const RelOp *ro = find_rel_op(name);
  int tp = ++g_tmp;
  buf_puts(b, "({ "); tp = hold_operand(c, recv, TY_POLY, 1, tp, 1, " ", b);
  buf_printf(b, "%s(_t%d, ", ro ? ro->poly_fn : "sp_poly_ge", tp);
  emit_boxed(c, arg, b); buf_puts(b, "); })");
  return 1;
}

/* The element walk of a boxed quantifier (any?, all?, none?, one?) over
   receiver temp _t<ta>: the statements that count its truthy elements (with a
   pattern temp tp > 0, the ones it matches with ===) into _t<tcnt>, out of
   _t<tn>, and in ans the answer to read after them. The boxed call's own arm
   and the poly dispatch's default arm (codegen_poly_plan.c) both walk it. */
void emit_poly_quantifier_walk(Compiler *c, int id, int ta, int tp, int tn, int tcnt, int ti,
                               const char *name, char *ans, size_t cap, Buf *b) {
  emit_poly_iter_obj_reject(c, id, ta, name, b);
  emit_poly_iter_obj_normalize(c, id, ta, b);
  /* the same receiver check the each emitter makes: nil is no collection,
     and a zero-length loop answered `nil.any?` false and `nil.all?` true
     (#4485). It walks what the spliced each loops walk
     (sp_poly_iter_walk): a String Range has no element read by index, and
     the walk read it as empty, so ("a".."c").any? answered false */
  buf_printf(b, "sp_poly_iter_check(_t%d, \"%s\"); ", ta, name);
  { int tw = ++g_tmp;
    emit_root_rbvalf(b, tw, " ", "sp_poly_iter_walk(_t%d)", ta);
    ta = tw; }
  typedef enum { PQ_ANY, PQ_ALL, PQ_NONE, PQ_ONE } PolyQuantOp;
  static const struct { const char *m; PolyQuantOp op; } Q[] = {
    { "any?",  PQ_ANY },
    { "all?",  PQ_ALL },
    { "none?", PQ_NONE },
    { "one?",  PQ_ONE },
  };
  PolyQuantOp qop = PQ_ONE;
  if (name) {
    for (size_t i = 0; i < sizeof Q / sizeof Q[0]; i++)
      if (sp_streq(Q[i].m, name)) { qop = Q[i].op; break; }
  }
  /* (the length read at every step: a walker's grows as it is read; and
     the walk stops where the answer is settled, as CRuby's does, so an
     endless one answers) */
  char go[64];
  if (qop == PQ_ALL) snprintf(go, sizeof go, "_t%d == _t%d", tcnt, tn);
  else snprintf(go, sizeof go, "_t%d < %d", tcnt, qop == PQ_ONE ? 2 : 1);
  if (tp > 0) {
    /* a pattern of the program's may change the Hash it is asked over: marked
       as walked, as each marks it, so storing a key raises, and followed by
       the keys it had at the start, so deleting an entry skips no other */
    int th = ++g_tmp, tm = ++g_tmp, te = ++g_tmp;
    buf_printf(b, "int _t%d = _t%d.tag == SP_TAG_OBJ && sp_poly_is_hash_kind(_t%d.cls_id);"
                  " int SP_CLEANUP(sp_hash_iter_leave) _t%d = _t%d ? sp_poly_recur_push(SP_POLY_RECUR_HASH_ITER, _t%d.v.p, NULL)"
                  " : sp_poly_recur_save();", th, ta, ta, tm, th, ta);
    buf_printf(b, " sp_hash_cursor _cur%d = {0}; SP_GC_ROOT(_cur%d.hashes);"
                  " sp_PolyArray *_keys%d = _t%d ? sp_hash_snapshot_begin(_t%d, &_cur%d) : NULL; SP_GC_ROOT(_keys%d); ",
               ti, ti, ti, th, ta, ti, ti);
    emit_root_rbval(b, te, NULL, " ");
    buf_printf(b, "sp_int _t%d = 0; sp_int _t%d = 0;"
                  " for (sp_int _t%d = 0; %s && _t%d < (_t%d ? sp_PolyArray_length(_keys%d) : sp_poly_arr_len_ex(_t%d)); _t%d++) {",
               tn, tcnt, ti, go, ti, th, ti, ta, ti);
    buf_printf(b, " if (_t%d) { if (!sp_hash_snapshot_value(_t%d, &_cur%d, _keys%d->data[_t%d], &_t%d)) continue;"
                  " _t%d = sp_poly_entry_pair(_keys%d->data[_t%d], _t%d); }"
                  " else _t%d = sp_poly_each_elem(_t%d, _t%d);",
               th, ta, ti, ti, ti, te, te, ti, ti, te, te, ta, ti);
    buf_printf(b, " _t%d++; if (sp_poly_case_eq_match(_t%d, _t%d)) _t%d++; } ", tn, tp, te, tcnt);
  }
  else {
    buf_printf(b, "sp_int _t%d = 0; sp_int _t%d = 0;"
                  " for (sp_int _t%d = 0; %s && _t%d < sp_poly_arr_len_ex(_t%d); _t%d = ++_t%d)"
                  " if (sp_poly_truthy(sp_poly_each_elem(_t%d, _t%d))) _t%d++; ",
               tn, tcnt, ti, go, ti, ta, ti, tn, ta, ti, tcnt);
  }
  switch (qop) {
    case PQ_ANY:  snprintf(ans, cap, "_t%d > 0", tcnt); break;
    case PQ_ALL:  snprintf(ans, cap, "_t%d == _t%d", tcnt, tn); break;
    case PQ_NONE: snprintf(ans, cap, "_t%d == 0", tcnt); break;
    case PQ_ONE:  snprintf(ans, cap, "_t%d == 1", tcnt); break;
  }
}

/* Integer and Bignum bitwise/shift operator arms (&, |, ^, <<, >>). */
static int emit_int_bit_arms(Compiler *c, int id, const NodeTable *nt, const char *name,
                             int recv, int argc, const int *argv, TyKind rt, Buf *b) {
  if (recv < 0 || argc != 1) return 0;
  const BitOp *bo = find_bit_op(name);
  if (!bo) return 0;
  /* a literal `<<` whose result overflowed int64 (`1 << 64`): the node is typed
     bigint, but the int receiver would otherwise emit a UB C `1LL << 64LL`.
     Promote to a bigint shift. */
  if (bo->is_shl && rt == TY_INT && repr_of(c, id).big) {
    if (emit_bigint_shift_lit(c, id, b)) return 1;   /* both sides literal */
    buf_puts(b, "sp_bigint_shl(sp_bigint_new_int(");
    emit_expr(c, recv, b);
    buf_puts(b, "), ");
    emit_int_expr(c, argv[0], b);
    buf_puts(b, ")");
    return 1;
  }

  /* bitwise ops on a bignum receiver: arbitrary precision via sp_bigint_*.
     &/|/^ take a bigint second operand (an int/poly mask is promoted);
     <</>> take an int64 shift amount. The result stays a bignum -- a masked
     value can still exceed int64 (`bignum & MASK64`). */
  if (rt == TY_BIGINT) {
    Repr a0r = repr_of(c, argv[0]);
    if (emit_int_operand_fail(c, id, recv, argv[0], bo->is_shift, b)) return 1;
    /* Both operands are heap Bignums, and either side may allocate (and so
       collect) while the other is being evaluated -- the C operand order is
       unspecified besides. Evaluate left then right into rooted temps. */
    int tbl = ++g_tmp, tbr = ++g_tmp;
    if (bo->is_shift) {
      buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_Bigint", recv, tbl, " ", b);
      buf_printf(b, "int64_t _t%d = ", tbr);
      if (a0r.big) { buf_puts(b, "sp_bigint_shift_count("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else emit_int_expr(c, argv[0], b);
      buf_printf(b, "; sp_bigint_%s(_t%d, _t%d); })", bo->fn, tbl, tbr);
    }
    else if (a0r.kind == RK_BOXED && !a0r.big) {
      /* a boxed operand may be a program object (its #coerce answers the
         pair), a Rational or a Complex: the boxed operator, as on the
         Integer path. sp_poly_as_bigint read such an object as 0. */
      buf_printf(b, "({ sp_Bigint *_t%d = ", tbl); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_RbVal _t%d = ", tbl, tbr); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_poly_as_bigint(sp_poly_bitop(sp_box_bigint(_t%d), _t%d, %d)); })",
                 tbr, tbl, tbr, bo->bit_code);
    }
    else {
      buf_printf(b, "({ sp_Bigint *_t%d = ", tbl); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tbl, tbr);
      if (a0r.big) emit_expr(c, argv[0], b);
      else if (a0r.kind == RK_BOXED) { buf_puts(b, "sp_poly_as_bigint("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      else if (!emit_bigint_lit(c, argv[0], b)) { buf_puts(b, "sp_bigint_new_int("); emit_int_expr(c, argv[0], b); buf_puts(b, ")"); }
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_%s(_t%d, _t%d); })", tbr, bo->fn, tbl, tbr);
    }
    return 1;
  }
  /* integer bitwise operators. A poly receiver is coerced to int (the matching
     inference types these TY_INT); `<<` on a poly is handled earlier as the
     ambiguous shift/append via sp_poly_shl, so only &,|,^,>> reach here. */
  if (rt == TY_INT || (rt == TY_POLY && bo->is_shr)) {
    Repr a0r = repr_of(c, argv[0]);
    TyKind at0 = a0r.as_ty;
    /* A `<<`/`>>` by a NEGATIVE (or >= word width) count is UB as a bare C shift
       -- Ruby shifts the other way for a negative count. Only a constant literal
       in that range takes the sp_int_shl/shr path; a non-constant count stays a
       direct C shift (the hot idiom, e.g. optcarrot's `hi << sweep_shift`, whose
       counts are always small and non-negative -- routing it through a branchy
       helper cost ~4% fps). */
    int is_shift = bo->is_shift;
    /* a boxed receiver is read as the Integer it must be; nil has no such
       operator (NoMethodError) */
    char rcv_conv[48]; snprintf(rcv_conv, sizeof rcv_conv, "sp_poly_recv_i(\"%s\", ", name);
    /* a non-integer operand raises TypeError, as CRuby (#2421) -- except that
       the SHIFT operators accept a Float count and truncate it via to_int
       (`10 << 2.9` is 40); the bitwise &/|/^ still reject a Float. */
    /* &, | and ^ with a program object (its #coerce answers the pair), a
       Rational or a Complex (CRuby's TypeError), or a boxed operand that may
       be one: the boxed operator, which asks the coercion as every other
       Integer operator does */
    if (!is_shift && (ty_is_object(at0) || at0 == TY_RATIONAL || at0 == TY_COMPLEX ||
                      (a0r.kind == RK_BOXED && at0 == TY_POLY))) {
      Buf ob; memset(&ob, 0, sizeof ob);
      buf_puts(&ob, "sp_poly_bitop(");
      emit_boxed(c, recv, &ob); buf_puts(&ob, ", ");
      emit_boxed(c, argv[0], &ob);
      buf_printf(&ob, ", %d)", bo->bit_code);
      if (repr_of(c, id).kind == RK_BOXED) buf_puts(b, ob.p);
      else emit_unbox_text(c, repr_as_ty(c, id), ob.p, b);
      free(ob.p);
      return 1;
    }
    if (emit_int_operand_fail(c, id, recv, argv[0], is_shift, b)) return 1;
    /* &, | and ^ with a Bignum operand promote (#2422). `&` too: a negative
       receiver is sign-extended forever, so `-1 & 0xFFFFFFFFFFFFFFFF` is that
       whole mask, not -1. */
    if (!is_shift && a0r.big) {
      /* the promoted receiver is a fresh Bignum: root it while the operand
         (which may run arbitrary code, and allocate) is evaluated */
      int tpl = ++g_tmp, tpr = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = sp_bigint_new_int(", tpl);
      emit_int_bit_recv(c, recv, rt, rcv_conv, name, b);
      buf_printf(b, "); SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tpl, tpr);
      emit_expr(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_bigint_%s(_t%d, _t%d); })", tpr, bo->fn, tpl, tpr);
      return 1;
    }
    /* --int-overflow=promote: an int `<<` the inference could not prove exact
       (either operand a runtime value) is typed TY_POLY -- the result can
       escape the word and must carry a Bignum. sp_poly_shl promotes exactly
       there and boxes the small results; sp_int_shl / sp_int_shl_ck below
       carry the raise/wrap contracts and must not serve this call (the _ck
       helper raised "use --int-overflow=promote" in promote mode itself, and
       an in-word count wrapped silently). Keyed on the cached node type so
       the two halves of the compiler cannot drift. */
    if (g_promote_mode && is_shift && rt == TY_INT &&
        repr_of(c, id).kind == RK_BOXED) {
      buf_printf(b, "sp_poly_%s(", bo->fn);
      emit_boxed(c, recv, b);
      buf_puts(b, ", ");
      emit_boxed(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    NodeKind aty0_k = nt_kind(nt, argv[0]);
    int lit_shift = aty0_k == NK_IntegerNode;
    long long litc = lit_shift ? nt_int(nt, argv[0], "value", 0) : 0;
    /* Every literal `<<` goes through sp_int_shl, whose overflow check is
       the only one there is: the raw C shift below has none, and `x << 9`
       wrapped to 0 past 2^55 (and past 2^23 on a 32-bit sp_int) in a mode
       whose contract is to raise. A literal `>>` cannot overflow and keeps
       the raw shift; a count outside the word joins the helper either way. */
    if (is_shift && lit_shift && (litc < 0 || litc >= 64 || bo->is_shl)) {
      buf_printf(b, "sp_int_%s(", bo->fn);
      emit_int_bit_recv(c, recv, rt, rcv_conv, name, b);
      buf_printf(b, ", %lldLL)", litc);
      return 1;
    }
    if (is_shift && !lit_shift) {
      /* a runtime shift count: range-checked (negative shifts the other way,
         past-the-word raises) via a single-compare fast path (#2423) */
      buf_printf(b, "sp_int_%s_ck(", bo->fn);
      emit_int_bit_recv(c, recv, rt, rcv_conv, name, b);
      buf_puts(b, ", ");
      if (a0r.kind == RK_BOXED) { buf_puts(b, "sp_poly_bit_operand("); emit_expr(c, argv[0], b); buf_puts(b, ", 1)"); }
      else if (at0 == TY_FLOAT) { buf_puts(b, "sp_float_to_i_checked("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      /* a Bignum count saturates (sp_bigint_shift_count): every bit leaves */
      else if (repr_of(c, argv[0]).big) { buf_puts(b, "sp_bigint_shift_count("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      /* a count that may be nil: "no implicit conversion of nil into Integer" */
      else if (!emit_int_opnd_maybe_nil(c, argv[0], 1, b)) emit_int_expr(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    /* A POLY receiver keeps its width: `sp_poly_to_i(x) >> n` truncated a
       bignum to int64 and then shifted arithmetically (#3371). */
    if (is_shift && rt == TY_POLY) {
      buf_printf(b, "sp_poly_%s(", bo->fn);
      emit_boxed(c, recv, b);
      buf_puts(b, ", ");
      emit_boxed(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    /* `<<` on a signed value is undefined behavior when the receiver is
       negative (`-8 << 1`); do the shift on the unsigned bit pattern and
       reinterpret -- same two's-complement result, well-defined, no runtime
       cost (a bare reinterpret). `>>` stays a signed (arithmetic) shift, which
       matches Ruby and is only implementation-defined, not UB. */
    int shl_neg_safe = bo->is_shl;
    buf_puts(b, "(");
    if (shl_neg_safe) buf_puts(b, "(sp_int)((uint64_t)(");
    emit_int_bit_recv(c, recv, rt, rcv_conv, name, b);
    if (shl_neg_safe) buf_puts(b, ")");
    buf_printf(b, " %s ", name);
    if (a0r.kind == RK_BOXED) {
      buf_puts(b, "sp_poly_bit_operand("); emit_expr(c, argv[0], b); buf_printf(b, ", %d)", is_shift);
    }
    /* A literal wider than int64 (a 64-bit mask like 0xFFFFFFFFFFFFFFFF) is
       typed as a bigint; the result slot is int, so take its low-64 bit pattern
       (sp_bigint_to_int truncates) -- this is the xorshift/64-bit-mask idiom. */
    else if (a0r.big) {
      /* (a shift count saturates instead: sp_bigint_shift_count) */
      buf_puts(b, is_shift ? "sp_bigint_shift_count(" : "sp_bigint_to_int("); emit_expr(c, argv[0], b); buf_puts(b, ")");
    }
    else if (ty_is_unknown_or_void(at0)) emit_int_expr(c, argv[0], b);
    /* an operand that may be nil: the coercion TypeError, or a shift
       count's conversion one */
    else if (emit_int_opnd_maybe_nil(c, argv[0], is_shift, b)) { }
    else emit_expr(c, argv[0], b);
    if (shl_neg_safe) buf_puts(b, ")");
    buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* NilClass receiver dispatch table (boolean ops, conversions, match, equality, kind query). */
static int emit_nil_recv_arms(Compiler *c, const NodeTable *nt, const char *name,
                              int recv, int argc, const int *argv, Buf *b) {
  typedef enum {
    NIL_CONST0,  /* argc == 0: ((void)(recv), <val>) */
    NIL_CONST1,  /* argc == 1: ((void)(recv), (void)(arg0), <val>) */
    NIL_BIT_AND, /* argc == 1: ((void)(recv), (void)(boxed arg0), 0) */
    NIL_BIT_OR,  /* argc == 1: ((void)(recv), sp_poly_truthy(boxed arg0)) */
    NIL_SAME,    /* argc == 1: ((void)(recv), (boxed arg0).tag == SP_TAG_NIL) */
  } NilOp;
  static const struct {
    const char *m;
    signed char argc;
    NilOp op;
    const char *val;
  } T[] = {
    /* nil & / | / ^ are BOOLEAN ops (nil is false): & is always false, | and ^
       are the argument's truthiness -- not integer bitwise (#2401). */
    { "&",           1, NIL_BIT_AND, NULL },
    { "|",           1, NIL_BIT_OR,  NULL },
    { "^",           1, NIL_BIT_OR,  NULL },
    /* nil.inspect is a new String each call, which a later `<<` changes. */
    { "inspect",     0, NIL_CONST0,  "sp_str_dup(SPL(\"nil\"))" },
    { "to_s",        0, NIL_CONST0,  "sp_str_frozen_empty" },
    { "nil?",        0, NIL_CONST0,  "1" },
    { "to_i",        0, NIL_CONST0,  "(sp_int)0" },
    { "to_f",        0, NIL_CONST0,  "SP_FLT(0.0)" },
    { "to_r",        0, NIL_CONST0,  "sp_rational_new(0, 1)" },
    { "rationalize", 0, NIL_CONST0,  "sp_rational_new(0, 1)" },
    /* nil.rationalize takes an epsilon of any kind and ignores it; evaluated after recv. */
    { "rationalize", 1, NIL_CONST1,  "sp_rational_new(0, 1)" },
    /* nil =~ anything is nil; nil !~ anything is true (#2385). */
    { "=~",          1, NIL_CONST1,  "0" },
    { "!~",          1, NIL_CONST1,  "1" },
    { "to_c",        0, NIL_CONST0,  "sp_complex_new(0, 0, 0)" },
    { "to_a",        0, NIL_CONST0,  "sp_PolyArray_new()" },
    { "to_h",        0, NIL_CONST0,  "sp_SymPolyHash_new()" },
    { "===",         1, NIL_SAME,    NULL },
    { "equal?",      1, NIL_SAME,    NULL },
    { "eql?",        1, NIL_SAME,    NULL },
  };
  if (name) {
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
      if (T[i].argc != argc || !sp_streq(T[i].m, name)) continue;
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      switch (T[i].op) {
        case NIL_CONST0:
          buf_printf(b, "), %s)", T[i].val);
          return 1;
        case NIL_CONST1:
          buf_puts(b, "), (void)("); emit_expr_for_effect(c, argv[0], b);
          buf_printf(b, "), %s)", T[i].val);
          return 1;
        case NIL_BIT_AND:
          buf_puts(b, "), (void)("); emit_boxed(c, argv[0], b);
          buf_puts(b, "), 0)");
          return 1;
        case NIL_BIT_OR:
          buf_puts(b, "), sp_poly_truthy("); emit_boxed(c, argv[0], b);
          buf_puts(b, "))");
          return 1;
        case NIL_SAME:
          buf_puts(b, "), ("); emit_boxed(c, argv[0], b);
          buf_puts(b, ").tag == SP_TAG_NIL)");
          return 1;
      }
    }
  }
  if (argc == 1 && is_kind_query(name)) {
    const char *cn = isa_const_name(nt, argv[0]);
    int is_nil_cls = cn && builtin_core_class_slot(cn) == CORE_NILCLASS;
    int yes = is_nil_cls || (cn && !is_instance_of_query(name) && is_object_base_name(cn));
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_printf(b, "), %d)", yes);
    return 1;
  }
  return 0;
}

static const char *const nil_compare_ops[] = { "<", "<=", ">", ">=" };

/* the operators a definition or an alias of `name` may give nil, a bit each: all for `<=>` and method_missing */
static unsigned nil_compare_bits(const char *name) {
  if (sp_streq(name, "<=>") || sp_streq(name, "method_missing")) return 15;
  for (int i = 0; i < 4; i++) if (sp_streq(name, nil_compare_ops[i])) return 1u << i;
  return 0;
}

/* (a name that cannot be read is taken for every one) */
static unsigned nil_alias_bits(const NodeTable *nt, int name) {
  if (name < 0 || (nt_kind(nt, name) != NK_SymbolNode && nt_kind(nt, name) != NK_StringNode)) return 15;
  const char *n = nt_str(nt, name, nt_kind(nt, name) == NK_StringNode ? "content" : "value");
  return n ? nil_compare_bits(n) : 15;
}

/* The relational operators the program may give nil: all where it reopens NilClass, else those Object or Kernel
   defines, or an alias anywhere names */
static unsigned nil_compare_given(Compiler *c) {
  if (comp_builtin_class_named(c, "NilClass") >= 0) return 15;
  unsigned given = 0;
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_AliasMethodNode, id) given |= nil_alias_bits(nt, nt_ref(nt, id, "new_name"));
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *m = nt_str(nt, id, "name");
    if (!m) continue;
    int an = 0; const int *av = nt_call_args(nt, id, &an);
    int first = 0;
    if (sp_streq(m, "send") || sp_streq(m, "__send__") || sp_streq(m, "public_send")) {
      const char *sent = an > 0 ? nt_str(nt, av[0], nt_kind(nt, av[0]) == NK_StringNode ? "content" : "value") : NULL;
      if (!sent || !sp_streq(sent, "alias_method")) continue;
      first = 1;
    }
    else if (!sp_streq(m, "alias_method")) continue;
    if (first < an) given |= nil_alias_bits(nt, av[first]);
  }
  for (int i = 0; i < c->nscopes; i++) {
    const Scope *s = &c->scopes[i];
    if (!s->name || !s->def_node) continue;
    unsigned bits = nil_compare_bits(s->name);
    if (!bits || comp_scope_is_prelude(c, i)) continue;
    const char *cn = s->class_id >= 0 ? c->classes[s->class_id].name : NULL;
    if (s->class_id < 0 || (cn && (sp_streq(cn, "Object") || sp_streq(cn, "Kernel") || sp_streq(cn, "BasicObject"))))
      given |= bits;
  }
  return given;
}

/* whether the program may give nil the relational operator `op`. The answer for the four is kept: nothing an
   emission does adds a definition or an alias */
static int program_gives_nil_compare(Compiler *c, const char *op) {
  if (!c->nil_compare_given) c->nil_compare_given = 16 | nil_compare_given(c);
  return (c->nil_compare_given & nil_compare_bits(op)) != 0;
}

int emit_call_compare_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (emit_compare_lead_arms(c, id, name, recv, argc, argv, rt, b)) return 1;
  if (emit_builtin_recv_cmp_raise(c, name, recv, argc, argv, rt, b)) return 1;
  if (emit_int_bit_arms(c, id, nt, name, recv, argc, argv, rt, b)) return 1;

  /* Blockless any?/all?/none?/one? on a BOXED receiver: walk the elements and
     count the truthy ones, the way the typed-array arms do. A widened array
     (an element read, a destructured multi-value return) had no arm at all and
     raised NoMethodError naming Array, the class that defines them (#3967).
     A pattern argument counts the elements it matches with === instead, as
     the typed arms do; it is evaluated after the receiver, before the walk. */
  if (recv >= 0 && nt_ref(nt, id, "block") < 0 && rt == TY_POLY &&
      (argc == 0 || (argc == 1 && nt_kind(nt, argv[0]) != NK_SplatNode &&
                     nt_kind(nt, argv[0]) != NK_KeywordHashNode)) &&
      is_quantifier(name) &&
      !user_defines_or_reads(c, name)) {
    int ta = ++g_tmp, tn = ++g_tmp, tcnt = ++g_tmp, ti = ++g_tmp, tp = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", ta); emit_boxed(c, recv, b);
    if (argc == 1) {
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", ta, tp); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d)", tp);
    }
    char ans[96];
    buf_puts(b, "; ");
    emit_poly_quantifier_walk(c, id, ta, argc == 1 ? tp : -1, tn, tcnt, ti, name, ans, sizeof ans, b);
    buf_printf(b, "%s; })", ans);
    return 1;
  }

  /* any?/all?/none?/one?(Class) over an array: Class === element membership,
     a stage-5 builtin-op row (builtin_ops.c) */
  if (recv >= 0 && ty_is_array(rt) && emit_builtin_op_stage(c, id, recv, rt, name, 5, b)) return 1;
  if (recv >= 0 && argc == 1 && is_spaceship_name(name)) {
    /* the receiver's own settled type where the dispatch type is poly */
    TyKind lrt = (ty_is_untyped(rt)) ? repr_as_ty(c, recv) : rt;
    Repr latr = repr_of(c, argv[0]);
    TyKind lat = latr.as_ty;
    /* NULL in a String slot is nil, including nil <=> nil == 0. */
    if (lrt == TY_STRING && (lat == TY_STRING || lat == TY_NIL) &&
        !(nt_kind(nt, recv) == NK_StringNode && nt_kind(nt, argv[0]) == NK_StringNode)) {
      int tr = ++g_tmp, ta = ++g_tmp;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      if (boxed) buf_puts(b, "sp_box_oint("); else oint_unwrap_open(c, id, TY_INT, b);
      /* (hold receiver as sp_String * while evaluating the argument so an
         argument that grows it in place is reflected when bytes are read) */
      TyKind rvk = store_value_kind(c, recv);
      int hold_h = nt_kind(nt, recv) != NK_StringNode && (rvk == TY_STRING || rvk == TY_POLY);
      buf_printf(b, "({ %s _t%d = (", hold_h ? "sp_String *" : "const char *", tr);
      emit_coerce_into(c, recv, repr_rendered(c, TY_STRING, hold_h), CO_HOLD, "a comparison operand", b);
      buf_puts(b, "); ");
      if (operand_may_allocate(c, argv[0])) buf_printf(b, "SP_GC_ROOT(_t%d); ", tr);
      buf_printf(b, "const char *_t%d = (", ta);
      emit_coerce(c, argv[0], TY_STRING, CO_HOLD, "a comparison operand", b);
      buf_printf(b, "); !_t%d || !_t%d ? ((const void *)_t%d == (const void *)_t%d ? sp_oint_of(0) : sp_oint_nil())"
                    " : sp_oint_of((sp_int)sp_str_cmp_bytes(%s_t%d%s, _t%d)); })",
                 tr, ta, tr, ta, hold_h ? "sp_strbuf_read(" : "", tr, hold_h ? ")" : "", ta);
      if (boxed) buf_puts(b, ")"); else oint_unwrap_close(c, id, b);
      return 1;
    }
    /* a boxed receiver against an object of the program's: a String there
       compares by String#<=>'s inverse rule (sp_str_cmp_obj, as the typed
       String arm below), anything else by the boxed <=> */
    if ((lrt == TY_POLY || ty_is_untyped(lrt)) && repr_of(c, recv).kind == RK_BOXED &&
        ty_is_object(lat) && latr.kind != RK_VOBJ) {
      /* (a builtin class's <=> the program reopens answers first, as below) */
      if (lrt == TY_POLY && emit_cmp_reopen_arm(c, id, recv, argv, b)) return 1;
      int boxed = repr_of(c, id).kind == RK_BOXED;
      int ta = hoist_boxed_rooted(c, recv), tb = hoist_boxed_rooted(c, argv[0]);
      /* (a boxed answer keeps a program <=>'s own value, a Bignum, a Float
         or a Rational: sp_poly_spaceship_v) */
      if (boxed)
        buf_printf(b, "(sp_rbval_is_string(_t%d) ? sp_box_oint(sp_str_cmp_obj(sp_rbval_string_bytes(_t%d), _t%d)) : sp_poly_spaceship_v(_t%d, _t%d))",
                   ta, ta, tb, ta, tb);
      else {
        oint_unwrap_open(c, id, TY_INT, b);
        buf_printf(b, "(sp_rbval_is_string(_t%d) ? sp_str_cmp_obj(sp_rbval_string_bytes(_t%d), _t%d) : sp_poly_spaceship(_t%d, _t%d))",
                   ta, ta, tb, ta, tb);
        oint_unwrap_close(c, id, b);
      }
      return 1;
    }
    /* nil <=> nil is 0; nil <=> anything-else is nil (#2383), unless the program gives NilClass its own */
    if (lrt == TY_NIL && cplan_core_method(c, id, CORE_NILCLASS, name) < 0) {
      oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), (void)("); emit_boxed(c, argv[0], b);
      buf_printf(b, "), %s)", lat == TY_NIL ? "sp_oint_of(0)" : "sp_oint_nil()");
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Float <=> Rational: compare by float value, agreeing with the operators
       (<, <=, ...) that already coerce (#2596). The reverse direction works. */
    if (lrt == TY_FLOAT && lat == TY_RATIONAL) {
      int ta = ++g_tmp, tb = ++g_tmp;
      oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "({ sp_float _t%d = ", ta); emit_expr(c, recv, b);
      buf_printf(b, "; sp_float _t%d = sp_rational_to_f(", tb); emit_expr(c, argv[0], b);
      buf_printf(b, "); isnan(_t%d) ? sp_oint_nil() : sp_oint_of((sp_int)((_t%d > _t%d) - (_t%d < _t%d))); })",
                 ta, ta, tb, ta, tb);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* ...and Rational <=> Float, nil for a NaN */
    if (lrt == TY_RATIONAL && lat == TY_FLOAT) {
      int ta = ++g_tmp, tb = ++g_tmp;
      oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "({ sp_float _t%d = sp_rational_to_f(", ta); emit_expr(c, recv, b);
      buf_printf(b, "); sp_float _t%d = ", tb); emit_float_expr(c, argv[0], b);
      buf_printf(b, "; isnan(_t%d) ? sp_oint_nil() : sp_oint_of((sp_int)((_t%d > _t%d) - (_t%d < _t%d))); })",
                 tb, ta, tb, ta, tb);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Float <=> Bignum (either side): compared by value, exactly
       (sp_bigint_cmp_f); a raw >/< on the sp_Bigint* pointer would be
       ill-typed C (#3009), and a double round-trip called a bignum equal to
       every Float within half an ulp of it. A NaN answers nil. */
    if ((lrt == TY_FLOAT && latr.big) || (lrt == TY_BIGINT && lat == TY_FLOAT)) {
      int tc = ++g_tmp, tl = ++g_tmp, tr = ++g_tmp, tb = lrt == TY_BIGINT ? tl : tr;
      oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "({ %s_t%d = ", lrt == TY_BIGINT ? "sp_Bigint *" : "sp_float ", tl);
      emit_expr(c, recv, b);
      if (lrt == TY_BIGINT) buf_printf(b, "; SP_GC_ROOT(_t%d)", tl);
      buf_printf(b, "; %s_t%d = ", lrt == TY_BIGINT ? "sp_float " : "sp_Bigint *", tr);
      emit_expr(c, argv[0], b);
      /* (a NULL Bignum is nil, which answers nil) */
      buf_printf(b, "; int _t%d = _t%d ? sp_bigint_cmp_f(_t%d, _t%d) : 2; _t%d == 2 ? sp_oint_nil() : sp_oint_of((sp_int)(%s_t%d)); })",
                 tc, tb, tb, tb == tl ? tr : tl, tc, lrt == TY_BIGINT ? "" : "-", tc);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Bignum <=> Rational (either side), by value */
    if ((lrt == TY_BIGINT || latr.big || lat == TY_BIGINT) && (lrt == TY_RATIONAL || lat == TY_RATIONAL)) {
      Buf cb; memset(&cb, 0, sizeof cb);
      if (emit_bigint_rational_cmp(c, recv, argv[0], NULL, &cb)) {
        /* (a nil Bignum's 2 is nil) */
        if (bigint_rational_cmp_may_nil(c, recv, argv[0])) {
          int tr = ++g_tmp;
          oint_unwrap_open(c, id, TY_INT, b);
          buf_printf(b, "({ sp_int _t%d = %s; _t%d == 2 ? sp_oint_nil() : sp_oint_of(_t%d); })", tr, cb.p, tr, tr);
          oint_unwrap_close(c, id, b);
        }
        else {
          oint_lift_open(c, id, TY_INT, b);
          buf_puts(b, cb.p);
          oint_lift_close(c, id, b);
        }
        free(cb.p);
        return 1;
      }
      free(cb.p);
    }
    /* Bignum <=> (either side): compare by value, not the pointer identity a
       raw `>`/`<` on the sp_Bigint* would give (always -1) (#2581) */
    if ((lrt == TY_BIGINT || latr.big) &&
        (lrt == TY_INT || lrt == TY_BIGINT) && (lat == TY_INT || latr.big)) {
      int tc = ++g_tmp;
      int nl = bigint_node_may_nil(c, recv) || bigint_node_may_nil(c, argv[0]);
      if (nl) oint_unwrap_open(c, id, TY_INT, b); else oint_lift_open(c, id, TY_INT, b);
      buf_printf(b, "({ int _t%d = sp_bigint_cmp%s(", tc, nl ? "_nilable" : "");
      if (lrt == TY_BIGINT) emit_expr(c, recv, b);
      else if (!emit_bigint_lit(c, recv, b)) { buf_puts(b, "sp_bigint_new_int("); emit_expr(c, recv, b); buf_puts(b, ")"); }
      buf_puts(b, ", ");
      if (latr.big) emit_expr(c, argv[0], b);
      else if (!emit_bigint_lit(c, argv[0], b)) { buf_puts(b, "sp_bigint_new_int("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
      if (nl) buf_printf(b, "); _t%d == 2 ? sp_oint_nil() : sp_oint_of((sp_int)_t%d); })", tc, tc);
      else buf_printf(b, "); (sp_int)((_t%d > 0) - (_t%d < 0)); })", tc, tc);
      if (nl) oint_unwrap_close(c, id, b); else oint_lift_close(c, id, b);
      return 1;
    }
    if (ty_is_numeric(lrt) && ty_is_numeric(lat)) {
      int ta = ++g_tmp, tb = ++g_tmp;
      /* a nullable side: nil <=> n and n <=> nil are nil, nil <=> nil is 0
         (#4567). Both sides are read as their oint, each a number only
         where its flag is clear. */
      int nl = cmp_operand_may_be_nil(c, recv), nr = cmp_operand_may_be_nil(c, argv[0]);
      if (nl && nr && emit_cmp_two_elem_reads(c, id, recv, argv[0], lrt, lat, ta, tb, b)) return 1;
      oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "({ ");
      if (nl) { buf_printf(b, "%s _o%d = ", oint_ctype(lrt), ta); emit_oint_expr(c, recv, lrt, b); buf_puts(b, "; "); }
      if (nr) { buf_printf(b, "%s _o%d = ", oint_ctype(lat), tb); emit_oint_expr(c, argv[0], lat, b); buf_puts(b, "; "); }
      emit_ctype(c, lrt, b); buf_printf(b, " _t%d = ", ta);
      if (nl) buf_printf(b, "_o%d.v", ta); else emit_expr(c, recv, b);
      buf_puts(b, "; "); emit_ctype(c, lat, b); buf_printf(b, " _t%d = ", tb);
      if (nr) buf_printf(b, "_o%d.v", tb); else emit_expr(c, argv[0], b);
      buf_puts(b, "; ");
      if (nl || nr) {
        char lnil[24], rnil[24];
        if (nl) snprintf(lnil, sizeof lnil, "_o%d.nil", ta); else snprintf(lnil, sizeof lnil, "0");
        if (nr) snprintf(rnil, sizeof rnil, "_o%d.nil", tb); else snprintf(rnil, sizeof rnil, "0");
        buf_printf(b, "(%s || %s) ? ((%s && %s) ? sp_oint_of(0) : sp_oint_nil()) : ", lnil, rnil, lnil, rnil);
      }
      /* an Integer against a Float compares exactly (#7505); a NaN answers 2 */
      if ((lrt == TY_INT && lat == TY_FLOAT) || (lrt == TY_FLOAT && lat == TY_INT)) {
        buf_printf(b, "({ int _c = sp_int_flt_cmp(_t%d, _t%d); _c == 2 ? sp_oint_nil() : sp_oint_of((sp_int)%s_c); }); })",
                   lrt == TY_INT ? ta : tb, lrt == TY_INT ? tb : ta, lrt == TY_INT ? "" : "-");
      }
      /* a NaN operand makes <=> nil, not 0 (#2315); only floats can be NaN */
      else if (lrt == TY_FLOAT || lat == TY_FLOAT)
        buf_printf(b, "(isnan((sp_float)_t%d) || isnan((sp_float)_t%d)) ? sp_oint_nil()"
                      " : sp_oint_of((sp_int)((_t%d > _t%d) - (_t%d < _t%d))); })", ta, tb, ta, tb, ta, tb);
      else
        buf_printf(b, "sp_oint_of((_t%d > _t%d) - (_t%d < _t%d)); })", ta, tb, ta, tb);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* an Integer or Float against an object of the program's: Integer's own
       <=> (a program's Object#<=> is not its), which asks the operand's
       #coerce and answers nil without one, as the boxed comparison does */
    if ((lrt == TY_INT || lrt == TY_FLOAT || lrt == TY_BIGINT) && ty_is_object(lat) && latr.kind != RK_VOBJ) {
      int boxed = repr_of(c, id).kind == RK_BOXED;
      int ta = hoist_boxed_rooted(c, recv), tb = hoist_boxed_rooted(c, argv[0]);
      if (boxed) buf_puts(b, "sp_box_oint("); else oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "sp_poly_spaceship(_t%d, _t%d)", ta, tb);
      if (boxed) buf_puts(b, ")"); else oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Array#<=> against an object of the program's that has no #to_ary: nil
       (rb_check_array_type), with the operands run */
    if (ty_is_array(lrt) && ty_is_object(lat) && latr.kind != RK_VOBJ &&
        !call_answers(c, -1, ty_object_class(lat), "to_ary", 0, NULL) &&
        cplan_core_method(c, id, CORE_OBJECT, "to_ary") < 0) {
      int boxed = repr_of(c, id).kind == RK_BOXED;
      if (!boxed) oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, boxed ? "), sp_box_nil())" : "), sp_oint_nil())");
      if (!boxed) oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Symbol#<=> is defined only between Symbols; a String (or any other
       non-Symbol) operand is not comparable and answers nil (#3081). A Symbol
       receiver can reach here typed as a string (it prints as its name), so
       ask the receiver's own type rather than trusting lrt alone. */
    if ((lrt == TY_SYMBOL || repr_as_ty(c, recv) == TY_SYMBOL) &&
        lat != TY_SYMBOL && lat != TY_POLY && !latr.untyped) {
      oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "), sp_oint_nil())");
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* CRuby's String#<=> asks a non-String operand for #to_str
       (rb_check_string_type) and compares the strings. There was no arm for
       an object operand at all, so the call fell through to the object
       dispatch below and raised NoMethodError naming String#<=> itself.

       Only a CONVERTING class enters here, which is what makes the NULL
       fallback below mean one thing: a #to_str that answered nil. An operand
       whose class answers no usable #to_str keeps that NoMethodError. CRuby
       has an answer for it -- nil, or -(other <=> self) when the class
       defines #<=> (rb_invcmp) -- but that answer is Object#<=>'s rule, not
       this conversion, and giving it here would also silence the classes this
       rule deliberately declines (a #to_str with parameters, one returning an
       Integer, one that raises), each of which CRuby answers differently
       again. It goes as its own change. The ordered operators and #between?
       below DO reach their fallback for a class with no #to_str, because
       there a failed comparison is CRuby's own answer. */
    if (lrt == TY_STRING && str_cmp_conv_shape(c, argv[0])) {
      int tr, to, ts, tc = ++g_tmp;
      int boxed_out = repr_of(c, id).kind == RK_BOXED;
      Buf rb = expr_buf(c, recv);
      if (boxed_out) buf_puts(b, "sp_box_oint("); else oint_unwrap_open(c, id, TY_INT, b);
      emit_str_cmp_prologue(c, rb.p ? rb.p : "", argv[0], &tr, &to, &ts, NULL, b);
      buf_printf(b, "({ int _t%d = sp_str_cmp_bytes(_t%d, _t%d);"
                    " sp_oint_of((sp_int)((_t%d > 0) - (_t%d < 0))); }) : sp_oint_nil(); })",
                 tc, tr, ts, tc, tc);
      if (boxed_out) buf_puts(b, ")"); else oint_unwrap_close(c, id, b);
      free(rb.p);
      return 1;
    }
    /* ... and the answer that comment deferred. An operand whose class has no
       usable #to_str does not enter the conversion above, and CRuby does not
       stop there either: rb_str_cmp_m falls back to rb_invcmp, which asks the
       OPERAND to compare itself against the string and negates the answer,
       nil when the class has no `<=>` of its own or answers nil with one.
       `"abc" <=> obj` raised NoMethodError naming String#<=>, a method String
       has, for every such class.
       sp_str_cmp_obj carries the rule, and the emitter is where it has to be
       decided: a Symbol receiver is boxed as its NAME, so the runtime cannot
       tell `:s <=> obj` -- which CRuby answers nil, as every non-String
       receiver does -- from this. The Symbol arm above declines a poly
       operand, which is exactly the pair that would be confused, so the
       receiver is asked for its own inferred type here too. */
    /* Is this receiver a Symbol wearing a String's type? A Symbol renders as
       its name, and by here the desugar has already turned `:s` into
       `:s.to_s`, a CallNode whose own type is TY_STRING -- so neither the
       node kind nor the inferred type says Symbol on its own. All three
       spellings are asked. */
    { NodeKind rvt_s_k = nt_kind(nt, recv);
      int recv_is_sym = (repr_as_ty(c, recv) == TY_SYMBOL) ||
                        (rvt_s_k == NK_SymbolNode);
      if (!recv_is_sym && rvt_s_k == NK_CallNode) {
        const char *rcn = nt_str(nt, recv, "name");
        int rr = nt_ref(nt, recv, "receiver");
        NodeKind rrk = nt_kind(nt, rr);
        if (rcn && is_to_s_name(rcn) &&
            ((rrk == NK_SymbolNode) || (rr >= 0 && repr_as_ty(c, rr) == TY_SYMBOL)))
          recv_is_sym = 1;
      }
    if (lrt == TY_STRING && !recv_is_sym &&
        !str_cmp_conv_shape(c, argv[0]) &&
        (ty_is_object(lat) || ty_is_untyped(lat))) {
      int boxed_out = repr_of(c, id).kind == RK_BOXED;
      if (boxed_out) buf_puts(b, "sp_box_oint("); else oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "sp_str_cmp_obj("); emit_expr(c, recv, b);
      buf_puts(b, ", "); emit_boxed(c, argv[0], b); buf_puts(b, ")");
      if (boxed_out) buf_puts(b, ")"); else oint_unwrap_close(c, id, b);
      return 1;
    } }
    if (lrt == TY_STRING && lat == TY_STRING) {
      int tc = ++g_tmp;
      oint_lift_open(c, id, TY_INT, b);
      /* (the receiver held rooted across an operand that may allocate, as
         the ordered operators hold it) */
      int a0 = nt_paren_single(c->nt, argv[0]);
      if (a0 >= 0 && nt_kind(c->nt, a0) == NK_CallNode) {
        int tr = ++g_tmp;
        buf_printf(b, "({ __auto_type _t%d = (", tr); emit_expr(c, recv, b);
        buf_printf(b, "); SP_GC_ROOT(_t%d); int _t%d = sp_str_cmp_bytes(_t%d, ", tr, tc, tr); emit_expr(c, argv[0], b);
      }
      else { buf_printf(b, "({ int _t%d = sp_str_cmp_bytes(", tc); emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b); }
      buf_printf(b, "); (sp_int)((_t%d > 0) - (_t%d < 0)); })", tc, tc);
      oint_lift_close(c, id, b);
      return 1;
    }
    if (lrt == TY_SYMBOL && lat == TY_SYMBOL) {
      int tc = ++g_tmp, ta = ++g_tmp, tb = ++g_tmp;
      buf_printf(b, "({ sp_sym _t%d = ", ta); emit_expr(c, recv, b);
      buf_printf(b, "; sp_sym _t%d = ", tb); emit_expr(c, argv[0], b);
      buf_printf(b, "; int _t%d = strcmp(sp_sym_to_s(_t%d), sp_sym_to_s(_t%d));"
                    " (_t%d > 0) - (_t%d < 0); })", tc, ta, tb, tc, tc);
      return 1;
    }
    if (lrt == TY_TIME) {
      Repr a0tr = repr_of(c, argv[0]);
      TyKind a0t = a0tr.as_ty;
      if (a0t == TY_TIME) {
        int ta = ++g_tmp, tb = ++g_tmp;
        buf_puts(b, "({ SP_TIME_TMP(_t"); buf_printf(b, "%d) = ", ta); emit_expr(c, recv, b);
        buf_printf(b, "; SP_TIME_TMP(_t%d) = ", tb); emit_expr(c, argv[0], b);
        buf_printf(b, "; (sp_int)sp_time_cmp(_t%d, _t%d); })", ta, tb);
        return 1;
      }
      /* Time <=> non-Time is nil (poly result). A poly operand is checked at
         run time; a concrete non-Time operand is unconditionally nil. */
      if (a0tr.kind == RK_BOXED || a0t == TY_UNKNOWN || comp_ty_is_timesub(c, a0t)) {
        int ta = ++g_tmp, tb = ++g_tmp;
        buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", ta); emit_expr(c, recv, b);
        buf_printf(b, "; sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b);
        buf_printf(b, "; (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_TIME) ? "
                      "sp_box_int(sp_time_cmp(_t%d, (sp_Time *)_t%d.v.p)) : sp_box_nil(); })",
                   tb, tb, ta, tb);
        return 1;
      }
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "); (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "); sp_box_nil(); })");
      return 1;
    }
    /* Array <=> Array: lexicographic element-wise compare, or nil when an
       element pair is incomparable. Covers every builtin array kind via the
       boxed accessor. An empty `[]` literal is TY_UNKNOWN but still an array
       (`[] <=> []` is 0) (#2984). */
    int rlit0 = nt_kind(nt, recv) == NK_ArrayNode;
    int alit0 = nt_kind(nt, argv[0]) == NK_ArrayNode;
    /* (a typed Array that is nil, an unset attribute's, compares as nil does:
       0 with nil, else nil) */
    if ((ty_is_array(lrt) || (rlit0 && lrt == TY_UNKNOWN)) &&
        (ty_is_array(lat) || lat == TY_NIL || (alit0 && latr.untyped))) {
      int ta = ++g_tmp, tb = ++g_tmp, tk = ++g_tmp, tr = ++g_tmp;
      oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "({ sp_RbVal _t%d = ", ta); emit_boxed(c, recv, b);
      buf_printf(b, "; sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b);
      buf_printf(b, "; sp_bool _t%d = 0; sp_int _t%d = 0; if (_t%d.tag == SP_TAG_NIL || _t%d.tag == SP_TAG_NIL)"
                    " _t%d = _t%d.tag == _t%d.tag; else _t%d = sp_poly_arr_cmp(_t%d, _t%d, &_t%d);"
                    " _t%d ? sp_oint_of(_t%d) : sp_oint_nil(); })", tk, tr, ta, tb, tk, ta, tb, tr, ta, tb, tk, tk, tr);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Poly operands (`@n <=> other.n` with int ivars widened to poly in promote
       mode): tag-dispatch via sp_poly_cmp, not the object-receiver path, which
       would misread a boxed int as a user-class pointer and recurse here. */
    if (lrt == TY_POLY && emit_cmp_reopen_arm(c, id, recv, argv, b)) return 1;
    /* A real number against a Complex: the number's <=> coerces the Complex
       and compares the real parts (sp_poly_complex_cmp), where the concrete
       incomparable arm below answered nil. */
    int real_vs_cx = lat == TY_COMPLEX && !latr.untyped &&
                     (ty_is_numeric(lrt) || lrt == TY_RATIONAL);
    if (lrt == TY_POLY || latr.kind == RK_BOXED || real_vs_cx) {
      /* sp_poly_spaceship answers nil for incomparable runtime operands (an
         oint with its nil flag set) but 0 for identical singletons --
         `nil <=> nil` is 0 even though the two are not "comparable" in the
         Comparable sense. */
      /* The helper answers an sp_oint. Where the expression's own type is
         poly -- a `<=>` whose method has a `return nil` guard, so the slot is
         sp_RbVal -- box it, or the raw compare goes out through an sp_RbVal
         signature and the build fails (#3498). */
      int cmp_poly = repr_of(c, id).kind == RK_BOXED;
      if (cmp_poly) {
        /* a program <=> answering a Bignum hands it on whole */
        emit_poly_cmp_ordered(c, "sp_poly_spaceship_v", recv, argv[0], b);
        return 1;
      }
      oint_unwrap_open(c, id, TY_INT, b);
      emit_poly_cmp_ordered(c, "sp_poly_spaceship", recv, argv[0], b);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* Statically incomparable concrete operands (1 <=> "a"): Ruby answers
       nil. User objects fall through to their own #<=> dispatch. A nullable
       Integer or Float receiver against nil is the exception: with its nil
       flag set it is nil, and nil <=> nil is 0. */
    if ((ty_is_int_or_float(lrt)) && lat == TY_NIL && repr_has_opt(c, recv)) {
      char ref[24];
      oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "({ "); emit_sentinel_bind(c, lrt, recv, ref, sizeof ref, b);
      buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[0], b); buf_puts(b, "); ");
      emit_slot_truthy(lrt, ref, b);
      buf_puts(b, " ? sp_oint_nil() : sp_oint_of(0); })");
      oint_unwrap_close(c, id, b);
      return 1;
    }
    /* A Hash has no <=> of its own: Object#<=> answers 0 for the same object or
       an equal one, and nil otherwise. Re-enter as == under TARGET_REPLACE so a
       reopened Hash#== takes effect, and convert its result to Ruby truthiness. */
    if (ty_is_hash(lrt)) {
      int target = view_push_target(c, id, "==", TARGET_REPLACE);
      CplanReopenArm arm = cplan_reopen_arm(c, id);
      TyKind eq_ret = TY_BOOL;
      if (arm.kind != REOPEN_NONE) {
        int eq_mi = arm.mi;
        int pf = c->scopes[eq_mi].yields ? scope_proc_form_of(c, eq_mi) : -1;
        if (pf >= 0) eq_mi = pf;
        if (method_is_void(&c->scopes[eq_mi])) eq_ret = TY_VOID;
        else if (pf >= 0 && oint_kind(c->scopes[eq_mi].ret) && method_ret_is_oint(&c->scopes[eq_mi])) eq_ret = TY_POLY;
        else eq_ret = c->scopes[eq_mi].ret;
      }
      int ret = view_push(c, id, eq_ret);
      Buf eqb; memset(&eqb, 0, sizeof eqb);
      if (ty_is_unknown_or_void(eq_ret)) {
        buf_puts(&eqb, "(("); emit_expr_for_effect(c, id, &eqb); buf_puts(&eqb, "), 0)");
      } else {
        emit_cond(c, id, &eqb);
      }
      view_pop(c, ret);
      view_pop(c, target);
      int boxed = repr_of(c, id).kind == RK_BOXED;
      if (boxed) buf_puts(b, "sp_box_oint(");
      else oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "((%s) ? sp_oint_of(0) : sp_oint_nil())", eqb.p ? eqb.p : "0");
      if (boxed) buf_puts(b, ")");
      else oint_unwrap_close(c, id, b);
      free(eqb.p);
      return 1;
    }
    /* A Regexp, a Proc, a Thread and the other classes with no <=> of their
       own: 0 for the same object, nil for another. (Object#<=> also answers 0
       for an equal one, which needs each class's ==; that stays nil.) An
       operand of another concrete type is not the same object, except that an
       Exception held as the builtin type may be an instance of a class of the
       program. The receiver is rooted while the operand is evaluated, which
       may allocate. */
    if (obj_cmp_by_identity(lrt) && !latr.untyped && !object_defines_cmp(c) &&
        !(lrt == TY_EXCEPTION && exc_subclass_defines_cmp(c))) {
      int exc_inst = lrt == TY_EXCEPTION && latr.exc && lat != TY_EXCEPTION;
      if (lat != lrt && !exc_inst) {
        oint_unwrap_open(c, id, TY_INT, b);
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_puts(b, "), (void)("); emit_expr_for_effect(c, argv[0], b);
        buf_puts(b, "), sp_oint_nil())");
        oint_unwrap_close(c, id, b);
        return 1;
      }
      int ta = ++g_tmp, tb = ++g_tmp;
      const char *ct = c_type_name(lrt);
      oint_unwrap_open(c, id, TY_INT, b);
      buf_printf(b, "({ %s_t%d = ", ct, ta); emit_expr(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); ", ta);
      buf_printf(b, "%s_t%d = ", exc_inst ? "void *" : ct, tb);
      if (exc_inst) buf_puts(b, "(void *)(");
      emit_expr(c, argv[0], b);
      if (exc_inst) buf_puts(b, ")");
      buf_printf(b, "; (void *)_t%d == (void *)_t%d ? sp_oint_of(0) : sp_oint_nil(); })", ta, tb);
      oint_unwrap_close(c, id, b);
      return 1;
    }
    if (lrt != TY_UNKNOWN && !latr.untyped &&
        !ty_is_object(lrt) && !ty_is_object(lat)) {
      oint_unwrap_open(c, id, TY_INT, b);
      buf_puts(b, "((void)(");
      emit_expr_for_effect(c, recv, b);
      buf_puts(b, "), (void)(");
      emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "), sp_oint_nil())");
      oint_unwrap_close(c, id, b);
      return 1;
    }
  }
  if (recv >= 0 && argc == 1 &&
      is_cmp_op(name)) {
    if (emit_bigint_rational_cmp(c, recv, argv[0], name, b)) return 1;
    if ((rt == TY_BIGINT || repr_of(c, argv[0]).big) &&
        emit_float_bigint_cmp(c, recv, argv[0], name, b)) return 1;
    if ((rt == TY_BIGINT || repr_of(c, argv[0]).big) &&
        bigint_cmp_operand_ok(rt) && bigint_cmp_operand_ok(repr_as_ty(c, argv[0]))) {
      if (emit_bigint_cmp_inexact(c, recv, argv[0], name, b)) return 1;
      buf_printf(b, "(sp_bigint_cmp(");
      emit_bigint_operand(c, recv, b);
      buf_puts(b, ", ");
      emit_bigint_operand(c, argv[0], b);
      buf_printf(b, ") %s 0)", name);
      return 1;
    }
    if (ty_is_numeric(rt)) {
      /* a statically non-numeric operand (nil, a string, ...) raises the
         Comparable ArgumentError instead of comparing against a coerced 0 */
      Repr catr = repr_of(c, argv[0]);
      TyKind cat = catr.as_ty;
      if (cat == TY_NIL || cat == TY_STRING || cat == TY_BOOL || cat == TY_SYMBOL) {
        const char *cn9 = rt == TY_FLOAT ? "Float" : rt == TY_RATIONAL ? "Rational" : "Integer";
        const char *an9 = cat == TY_NIL ? "nil" : cat == TY_STRING ? "String"
                        : cat == TY_SYMBOL ? "Symbol" : "boolean";
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_puts(b, "), (void)("); emit_expr_for_effect(c, argv[0], b);
        buf_printf(b, "), sp_raise_cls(\"ArgumentError\", \"comparison of %s with %s failed\"), 0)",
                   cn9, an9);
        return 1;
      }
      /* ...and one typed a container or a program object (an Array, a Hash,
         a Range, a String Array, a Class), which CRuby names by its class: compared
         as C numbers, the pointer met the double and the C did not build */
      if (cat == TY_CLASS || ty_is_array(cat) || ty_is_hash(cat) || cat == TY_RANGE || cat == TY_FLOAT_RANGE || cat == TY_STR_RANGE ||
          (ty_is_object(cat) && !comp_ty_value_obj(c, cat))) {
        const char *cn9 = rt == TY_FLOAT ? "Float" : rt == TY_RATIONAL ? "Rational" : "Integer";
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_printf(b, "), sp_raise_cls(\"ArgumentError\", sp_sprintf(\"comparison of %s with %%s failed\", sp_cmperr_desc(", cn9);
        emit_boxed(c, argv[0], b);
        buf_puts(b, "))), 0)");
        return 1;
      }
      TyKind rht9 = (rt == TY_FLOAT || rt == TY_RATIONAL) ? TY_FLOAT : TY_INT;
      /* An Integer or Float slot can hold nil (an ivar written nil, a
         `--rbs` `Integer?`, a hash read). Every arithmetic helper tests for
         it, but the comparison compared it as a number: `nil > 0` answered
         false where CRuby raises. The test is emitted only when an operand
         can carry nil: a literal, an arithmetic result (its
         helper raised already) and a length never do, which keeps a loop's
         `i < n` as it was when `i` counts from a literal (#4567). */
      /* A read the nil narrowing proves non-nil drops only its own half of
         the test: the other operand keeps the half it had wherever the
         variable can hold nil at all. That half is what told gcc the other
         value is no nil either, which `best.nil? || x > best` needs to split
         its loop after the first element; without it the loop retests
         `best` on every pass (18% more instructions). */
      int rawl9 = nullable_int_value_raw(c, recv), rawr9 = cat == rt && nullable_int_value_raw(c, argv[0]);
      int narl9 = rawl9 && !cmp_operand_may_be_nil(c, recv);
      int narr9 = rawr9 && !cmp_operand_may_be_nil(c, argv[0]);
      int guard9 = rt == rht9 && (ty_is_int_or_float(rt)) &&
                   (cat == rt || catr.kind == RK_BOXED) && (rawl9 || rawr9) &&
                   !((narl9 || nt_kind(c->nt, recv) == NK_IntegerNode || nt_kind(c->nt, recv) == NK_FloatNode) &&
                     (narr9 || nt_kind(c->nt, argv[0]) == NK_IntegerNode || nt_kind(c->nt, argv[0]) == NK_FloatNode));
      /* An Integer against a Float compares as C does, each side its own
         kind, so each is tested for its own nil: `nil > 1` on a Float
         slot, `nil < 2.0` on an Integer one, answered as numbers. */
      int mixed9 = (rt == TY_INT && cat == TY_FLOAT) || (rt == TY_FLOAT && cat == TY_INT);
      int mln = mixed9 && cmp_operand_may_be_nil(c, recv);
      int mrn = mixed9 && cmp_operand_may_be_nil(c, argv[0]);
      if (mln || mrn) {
        int tg = ++g_tmp;
        char lv[32], rv[32];
        snprintf(lv, sizeof lv, "_t%d", tg);
        snprintf(rv, sizeof rv, "_t%d_r", tg);
        Buf ap = {0}, av = {0};
        emit_split_pre(c, argv[0], emit_expr, &ap, &av);
        /* a nil left side has no `<` (NoMethodError), a nil right side is
           Comparable's ArgumentError naming the left class */
        buf_printf(b, "({ %s %s = ", rt == TY_FLOAT ? "sp_float" : "sp_int", lv);
        if (mln) emit_scalar_operand_op(c, recv, name, b); else emit_expr(c, recv, b);
        buf_printf(b, "; %s%s %s = ", ap.p ? ap.p : "", cat == TY_FLOAT ? "sp_float" : "sp_int", rv);
        if (mrn) { buf_printf(b, "%s(", cat == TY_FLOAT ? "sp_ofloat_cmp_opnd" : "sp_oint_cmp_opnd"); emit_oint_expr(c, argv[0], cat, b); buf_printf(b, ", \"%s\", \"%s\")", name, rt == TY_FLOAT ? "Float" : "Integer"); }
        else buf_puts(b, av.p ? av.p : "0");
        free(ap.p); free(av.p);
        buf_puts(b, "; ");
        emit_int_flt_rel(b, rt == TY_INT ? lv : rv, rt == TY_INT ? rv : lv, rt == TY_INT, name);
        buf_puts(b, "; })");
        return 1;
      }
      if (guard9) {
        emit_guarded_cmp(c, recv, argv[0], name, rt, cat, rawl9, rawr9, narl9, narr9, b);
        return 1;
      }
      if (mixed9 && emit_int_float_cmp(c, recv, argv[0], name, b)) return 1;
      buf_puts(b, "(");
      emit_expr(c, recv, b);
      buf_printf(b, " %s ", name);
      /* a poly or unresolved-call (raise-all token) right operand against a
         numeric left: coerce it to the comparison's numeric type so the C `>=`
         does not compare an sp_int with an sp_RbVal (`len >= x.megabytes`, an
         unresolved Rails method). */
      if (catr.kind == RK_BOXED) {
        buf_printf(b, "%s(", rht9 == TY_FLOAT ? "sp_poly_to_f" : "sp_poly_to_i");
        emit_expr(c, argv[0], b); buf_puts(b, ")");
      }
      else if (ty_is_unknown_or_void(cat))
        emit_unresolved_coerced(c, argv[0], rht9, b);
      else emit_expr(c, argv[0], b);
      buf_puts(b, ")");
      return 1;
    }
    if (rt == TY_STRING) {
      TyKind sat = repr_as_ty(c, argv[0]);
      /* Comparable's relational operators are built on <=>, which answers nil
         against a non-String: that is an ArgumentError, not a comparison
         against the operand reinterpreted as a char pointer (#3592) */
      NodeKind lk = nt_kind(c->nt, argv[0]);
      /* (an immediate is named by its inspect, any other value by its class;
         a user object and a boxed operand may convert, below) */
      int imm = sat == TY_INT || sat == TY_FLOAT || sat == TY_NIL || sat == TY_BOOL || sat == TY_SYMBOL;
      int cls = lk == NK_ArrayNode || lk == NK_HashNode ||
                (!imm && sat != TY_STRING && sat != TY_POLY && !ty_is_object(sat) && !ty_is_unknown_or_void(sat));
      /* (a nil String raises for the operator itself, unless the program gives nil one) */
      int nilchk = !recv_never_nil(c, recv) && !program_gives_nil_compare(c, name);
      if (imm || cls) {
        if (!nilchk) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); }
        else {
          int tr = ++g_tmp, to = ++g_tmp;
          buf_printf(b, "({ const char *_t%d = ", tr); emit_expr(c, recv, b);
          buf_printf(b, "; SP_GC_ROOT_STR(_t%d); sp_RbVal _t%d = ", tr, to); emit_boxed(c, argv[0], b);
          buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); if (SP_UNLIKELY(!_t%d)) sp_nil_recv(\"%s\"); sp_raise_cls(\"ArgumentError\", sp_sprintf("
                        "\"comparison of String with %%s failed\", %s(_t%d))); (_Bool)0; })",
                     to, tr, name, cls ? "sp_cmperr_desc" : "sp_poly_inspect", to);
          return 1;
        }
        buf_printf(b, "), sp_raise_cls(\"ArgumentError\", sp_sprintf("
                      "\"comparison of String with %%s failed\", %s(", cls ? "sp_cmperr_desc" : "sp_poly_inspect");
        emit_boxed(c, argv[0], b);
        buf_puts(b, "))), FALSE)");
        return 1;
      }
      /* A user object: the <=> these are built on asks it for #to_str first,
         so one that answers a string compares, and one that answers none is
         the same failed comparison as above -- which CRuby names by its class
         rather than its inspect (sp_cmperr_desc makes that distinction).
         Lowered as a byte compare, the object's pointer went to
         sp_str_cmp_bytes and the build failed -- or, before that, compared as
         bytes (found by matz reviewing #4265). Both halves are one arm: the
         refusal is the conversion answering NULL, so it is raised where the
         <=> that failed is, not eagerly in front of it. */
      if (ty_is_object(sat)) {
        int tr, to, ts;
        Buf rb = expr_buf(c, recv);
        emit_str_cmp_prologue(c, rb.p ? rb.p : "", argv[0], &tr, &to, &ts, nilchk ? name : NULL, b);
        buf_printf(b, "sp_str_cmp_bytes(_t%d, _t%d) %s 0"
                      " : (sp_raise_cls(\"ArgumentError\", sp_sprintf("
                      "\"comparison of String with %%s failed\","
                      " sp_cmperr_desc(_t%d))), FALSE); })",
                   tr, ts, name, to);
        free(rb.p);
        return 1;
      }
      /* A receiver that is a fresh String (`"b".dup`) ahead of an operand
         that may allocate (a call, `("abc".scan(/\\w/).join)`): the receiver
         is held rooted while the operand runs, or a collection there freed
         it before the compare. The operand-order wrapper holds both where
         it takes the call; a parenthesized operand it leaves to here. */
      int a0 = nt_paren_single(c->nt, argv[0]);
      if (a0 >= 0 && nt_kind(c->nt, a0) == NK_CallNode) {
        int tr = ++g_tmp;
        buf_printf(b, "({ __auto_type _t%d = (", tr); emit_expr(c, recv, b);
        buf_printf(b, "); SP_GC_ROOT(_t%d); (%s(_t%d, ", tr, nilchk ? "sp_str_rel_bytes" : "sp_str_cmp_bytes", tr);
        emit_expr(c, argv[0], b);
        if (nilchk) buf_printf(b, ", \"%s\"", name);
        buf_printf(b, ") %s 0); })", name);
        return 1;
      }
      buf_printf(b, "(%s(", nilchk ? "sp_str_rel_bytes" : "sp_str_cmp_bytes");
      emit_expr(c, recv, b); buf_puts(b, ", "); emit_expr(c, argv[0], b);
      if (nilchk) buf_printf(b, ", \"%s\"", name);
      buf_printf(b, ") %s 0)", name);
      return 1;
    }
    /* Time comparison via sp_time_cmp; a relational against a non-Time operand
       raises ArgumentError (CRuby's Comparable, its <=> having returned nil). */
    if (rt == TY_TIME) {
      if (repr_as_ty(c, argv[0]) == TY_TIME) {
        int tt = ++g_tmp, tu = ++g_tmp;
        buf_puts(b, "({ SP_TIME_TMP(_t"); buf_printf(b, "%d) = ", tt); emit_expr(c, recv, b);
        buf_printf(b, "; SP_TIME_TMP(_t%d) = ", tu); emit_expr(c, argv[0], b);
        buf_printf(b, "; sp_time_cmp(_t%d, _t%d) %s 0; })", tt, tu, name);
        return 1;
      }
      /* a poly operand is a Time or not at run time (#4465); a Time
         subclass instance boxes as its Time */
      Repr tar = repr_of(c, argv[0]);
      if (tar.kind == RK_BOXED || tar.untyped || comp_ty_is_timesub(c, tar.as_ty)) {
        int tt = ++g_tmp, tu = ++g_tmp;
        buf_puts(b, "({ SP_TIME_TMP(_t"); buf_printf(b, "%d) = ", tt); emit_expr(c, recv, b);
        buf_printf(b, "; sp_RbVal _t%d = ", tu); emit_boxed(c, argv[0], b);
        buf_printf(b, "; sp_poly_time_cmp_arg(_t%d, _t%d) %s 0; })", tt, tu, name);
        return 1;
      }
      buf_puts(b, "({ (void)("); emit_expr_for_effect(c, recv, b);
      buf_puts(b, "); (void)("); emit_expr_for_effect(c, argv[0], b);
      buf_puts(b, "); sp_raise_cls(\"ArgumentError\", \"comparison of Time with an incompatible value failed\"); 0; })");
      return 1;
    }
    /* An object whose class defines the comparison operator itself (e.g.
       Set#< aliased to proper_subset?): dispatch to the user method. */
    if (ty_is_object(rt)) {
      int cid5 = ty_object_class(rt);
      if (cplan_has_method(c, id, cid5, name, 0)) {
        Buf selfb = emit_cmp_self(c, recv, rt, NULL);
        emit_dispatch(c, cid5, name, selfb.p, nt_ref(nt, id, "arguments"), -1, b);
        free(selfb.p);
        return 1;
      }
    }
    /* Comparable: object with a user `<=>` method but no direct `<` etc.,
       and the module included (class_is_comparable); without it the call
       has no method */
    if (ty_is_object(rt)) {
      int cid4 = ty_object_class(rt);
      if (!cplan_has_method(c, id, cid4, name, 0) &&
          cplan_implied_target(c, id, recv, cid4, "<=>", 0, NULL) >= 0 && class_is_comparable(c, cid4)) {
        if (user_cmp_invalid_ret(c, id, recv, cid4) != TY_UNKNOWN)
          unsupported_feature(c, id, "Comparable operator on an object whose #<=> returns a non-Integer (protocol requires Integer or nil)");
        /* a `<=>` that can return nil: check it -- incomparable raises the
           Comparable ArgumentError instead of comparing a garbage value */
        if (user_cmp_needs_check(c, id, recv, cid4)) {
          /* a Time subclass instance boxes as its Time, and the boxed
             comparison would read it as one, not ask its own <=> */
          if (comp_ary_is_time(c, cid4))
            unsupported_feature(c, id, "Comparable operator on a Time subclass whose own #<=> may answer nil or a Bignum");
          int ta = hoist_boxed_rooted(c, recv), tb2 = hoist_boxed_rooted(c, argv[0]);
          buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) %s 0)", ta, tb2, name);
          return 1;
        }
        Buf selfb = emit_cmp_self(c, recv, rt, NULL);
        buf_puts(b, "(");
        emit_delegated_dispatch(c, id, recv, cid4, "<=>", selfb.p, nt_ref(nt, id, "arguments"), -1, b);
        buf_printf(b, " %s 0)", name);
        free(selfb.p);
        return 1;
      }
    }
    /* Comparable on a class whose `<=>` is the one Object answers (its own
       default, or one the program writes on Object): the boxed comparison
       asks it at run time, and its nil raises the Comparable ArgumentError */
    if (ty_is_object(rt) && !cplan_has_method(c, id, ty_object_class(rt), name, 0) &&
        class_is_comparable(c, ty_object_class(rt))) {
      int ta = hoist_boxed_rooted(c, recv), tb2 = hoist_boxed_rooted(c, argv[0]);
      buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) %s 0)", ta, tb2, name);
      return 1;
    }
    /* an object whose class has no such method and no Comparable to supply
       it (a `<=>` alone gives none): CRuby's NoMethodError, raised once the
       argument has run */
    if (ty_is_object(rt) && !cplan_has_method(c, id, ty_object_class(rt), name, 0)) {
      int tv = hoist_boxed_rooted(c, recv);
      buf_puts(b, "({ (void)(");
      emit_expr_for_effect(c, argv[0], b);
      buf_printf(b, "); (sp_bool)(sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)), 0); })", name, tv);
      return 1;
    }
    /* Hash subset/superset: < <= > >= over any hash-variant pairing. An empty
       `{}` literal operand (TY_UNKNOWN) is an empty hash all the same (#2399). */
    {
      TyKind h_rt = rt, h_a0 = repr_as_ty(c, argv[0]);
      if (h_rt == TY_UNKNOWN && nt_type(nt, recv) &&
          (nt_is_hash_kind(nt_kind(nt, recv))) &&
          ({ int _n = 0; nt_arr(nt, recv, "elements", &_n); _n == 0; })) h_rt = TY_STR_POLY_HASH;
      if (h_a0 == TY_UNKNOWN && nt_type(nt, argv[0]) &&
          (nt_is_hash_kind(nt_kind(nt, argv[0]))) &&
          ({ int _n = 0; nt_arr(nt, argv[0], "elements", &_n); _n == 0; })) h_a0 = TY_STR_POLY_HASH;
      const RelOp *hro = find_rel_op(name);
      if (ty_is_hash(h_rt) && argc == 1 && ty_is_hash(h_a0) && hro) {
        buf_puts(b, "sp_poly_hash_subset(");
        if (hro->flip) { emit_boxed(c, argv[0], b); buf_puts(b, ", "); emit_boxed(c, recv, b); }
        else { emit_boxed(c, recv, b); buf_puts(b, ", "); emit_boxed(c, argv[0], b); }
        buf_printf(b, ", %d)", hro->strict);
        return 1;
      }
      /* any other argument: the boxed relation converts it with to_hash
         (a program object's own #to_hash) or raises CRuby's TypeError */
      if (ty_is_hash(h_rt) && argc == 1 && hro) {
        int ta = hoist_boxed_rooted(c, recv), tb2 = hoist_boxed_rooted(c, argv[0]);
        buf_printf(b, "sp_poly_hash_rel(_t%d, _t%d, %d)", ta, tb2, hro->hash_rel);
        return 1;
      }
    }
    if (rt == TY_UNKNOWN) return emit_untyped_recv_cmp(c, name, recv, argv[0], b);
    /* a Symbol against an operand that is no Symbol: its builtin-op row
       (the boxed compare, which raises CRuby's comparison error) */
    if (rt == TY_SYMBOL && emit_builtin_op(c, id, recv, TY_SYMBOL, name, b)) return 1;
    /* a nil receiver whose call the plan proves raises (nil has no `<`):
       the general call's missing-method gate, as for arithmetic
       (emit_array_arith_call) */
    if (recv >= 0 && repr_as_ty(c, recv) == TY_NIL) {
      char own[128];
      if (cplan_unrouted(c, id, own, sizeof own, NULL) == CU_RAISES) return 0;
    }
    unsupported(c, id, "comparison");
  }

  /* concrete builtin receiver: is_a?/kind_of?/instance_of? is known at compile
     time (evaluate the receiver for side effects, then yield the constant). */
  if (recv >= 0 && argc == 1 &&
      is_kind_query(name) &&
      isa_const_name(nt, argv[0])) {
    /* `[]` and a bare `Array.new` are arrays even when their element type (and
       so the inferred type) is still UNKNOWN -- treat them as such for the fold. */
    TyKind eff_rt = rt;
    if (eff_rt == TY_UNKNOWN) {
      NodeKind rvk = nt_kind(nt, recv);
      if (rvk == NK_ArrayNode) eff_rt = TY_POLY_ARRAY;
      else if (rvk == NK_CallNode && nt_name_is(nt, recv, SYM_NEW)) {
        int rr = nt_ref(nt, recv, "receiver");
        if (rr >= 0 && nt_kind(nt, rr) == NK_ConstantReadNode &&
            nt_name_is(nt, rr, SYM_ARRAY)) eff_rt = TY_POLY_ARRAY;
      }
    }
    /* a bool receiver's class depends on its VALUE: true is a TrueClass,
       false a FalseClass (ty_matches_class carries only the type) */
    char kbuf[192]; int kcls = -1;
    const char *kcn = isa_match_class(c, argv[0], kbuf, sizeof kbuf, &kcls);
    const char *bcn = kcn ? kcn : key_name(c, argv[0]);
    if (rt == TY_BOOL && bcn && (kcls < 0 || class_is_builtin_class_reopen(c, kcls)) && is_boolean_class_name(bcn)) {
      buf_puts(b, "(("); emit_expr(c, recv, b);
      buf_printf(b, ") %s 0)", sp_streq(bcn, "TrueClass") ? "!=" : "==");
      return 1;
    }
    if (emit_isa_runtime_flag_class(c, nt, name, eff_rt, recv, argv, b)) return 1;
    /* (the class the constant names: an alias's is the class it holds) */
    if (!kcn) kcn = nt_str(nt, argv[0], "name");
    int inst_of = is_instance_of_query(name);
    int yes = ty_matches_class(c, eff_rt, kcn, kcls, inst_of);
    /* an Integer or a Float reads its nil flag at run time, as nil?
       does: the nullable-value analysis does not see every way nil reaches
       one (a method's parameter only nil is passed to, a splat of a boxed
       Array), and folded, a nil answered true to is_a?(Integer). A nullable
       String slot holds nil as NULL and answers the same way. */
    if (emit_scalar_class_test(c, recv, eff_rt, kcn, kcls, inst_of, b)) return 1;
    if (yes >= 0 && oint_kind(eff_rt) && repr_has_opt(c, recv)) {
      /* a number that can be nil: nil's own answer where it is one
         (`Integer === nil` false, `nil.is_a?(Object)` true; uncertain NilClass
         reopenings test membership at run time) */
      int nilyes = ty_matches_class(c, TY_NIL, kcn, kcls, inst_of);
      int nil_rt = nilyes < 0 && kcls >= 0 && !inst_of &&
                   builtin_reopen_includes_module(c, kcls);
      if (nilyes < 0) nilyes = 0;
      if (nil_rt) g_cgp.needs_class_machinery = 1;
      int tq = ++g_tmp;
      buf_printf(b, "({ %s _t%d = ", oint_ctype(eff_rt), tq); emit_oint_expr(c, recv, eff_rt, b);
      if (nil_rt)
        buf_printf(b, "; _t%d.nil ? sp_poly_is_a(sp_box_nil(), ((sp_Class){%d, NULL})) : %d; })", tq, kcls, yes);
      else
        buf_printf(b, "; _t%d.nil ? %d : %d; })", tq, nilyes, yes);
      return 1;
    }
    if (yes >= 0) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_printf(b, "), %d)", yes); return 1; }
    if (kcls >= 0 && !ty_is_object(eff_rt) && eff_rt != TY_POLY &&
        eff_rt != TY_CLASS && eff_rt != TY_EXCEPTION && eff_rt != TY_IO &&
        eff_rt != TY_UNKNOWN && eff_rt != TY_VOID &&
        !inst_of && builtin_reopen_includes_module(c, kcls)) {
      g_cgp.needs_class_machinery = 1;
      int t = ++g_tmp;
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_boxed(c, recv, b);
      buf_printf(b, "; sp_poly_is_a(_t%d, ((sp_Class){%d, NULL})); })", t, kcls);
      return 1;
    }
  }

  /* poly.is_a?(class_var) where the argument is a TY_CLASS typed expression.
     Skip if argv[0] is a ConstantReadNode: the fast-path below handles builtins.
     A typed builtin receiver (`5.is_a?(k)`, `nil.is_a?(k)`) is boxed and asked
     the same way: it had no arm, and raised NoMethodError or answered false. */
  int builtin_rt = rt != TY_POLY && !ty_is_object(rt) && rt != TY_CLASS && rt != TY_UNKNOWN &&
                   rt != TY_VOID && rt != TY_EXCEPTION && rt != TY_IO;
  if (recv >= 0 && (rt == TY_POLY || builtin_rt) && argc == 1 &&
      is_kind_query(name) && !kind_query_to_dispatch(c, id, name, rt) &&
      (repr_as_ty(c, argv[0]) == TY_CLASS || repr_of(c, argv[0]).kind == RK_BOXED) &&
      nt_kind(nt, argv[0]) != NK_ConstantReadNode) {
    int t = ++g_tmp, k = ++g_tmp;
    /* the call typed as a box (a program class's own kind query may answer
       other than true or false, #8653): the bool answer boxed for it */
    int boxed_ans = repr_of(c, id).kind == RK_BOXED;
    if (boxed_ans) buf_puts(b, "sp_box_bool(");
    buf_printf(b, "({ sp_RbVal _t%d = ", t);
    if (rt == TY_POLY) emit_expr(c, recv, b); else emit_boxed(c, recv, b);
    buf_printf(b, "; ");
    if (builtin_rt) buf_printf(b, "SP_GC_ROOT_RBVAL(_t%d); ", t);
    /* a class read out of a boxed slot is checked: CRuby's TypeError */
    buf_printf(b, "sp_Class _t%d = ", k);
    if (repr_of(c, argv[0]).kind == RK_BOXED) { buf_puts(b, "sp_isa_class_arg("); emit_expr(c, argv[0], b); buf_puts(b, ")"); }
    else emit_expr(c, argv[0], b);
    buf_printf(b, "; ");
    int inst_of = is_instance_of_query(name);
    /* (is_a? asks the class's ancestry, where a module of the program's a
       reopened builtin includes is found: `{}.is_a?(m)`) */
    if (builtin_rt && !inst_of) {
      g_cgp.needs_class_machinery = 1;
      buf_printf(b, "sp_poly_is_a(_t%d, _t%d); })", t, k);
    }
    else if (builtin_rt)
      buf_printf(b, "sp_poly_is_a_dyn(_t%d, sp_box_class(_t%d), %d); })",
                 t, k, inst_of);
    else if (inst_of) {
      /* a rescued exception boxes under SP_BUILTIN_EXCEPTION, which names no
         class: its own class name is the one to compare */
      buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_EXCEPTION && _t%d.v.p) ? "
                    "strcmp(((sp_Exception *)_t%d.v.p)->cls_name, sp_class_to_s(_t%d)) == 0 : "
                    "sp_class_eq(sp_poly_get_class(_t%d), _t%d)", t, t, t, t, k, t, k);
      /* (the compiler's name of a class each run of a `Class.new` site makes afresh, which only the
         compiler's own tests name: an instance of any class the site made, by the box's site id) */
      NodeKind ak = nt_kind(nt, argv[0]);
      int kc = ak == NK_ConstantReadNode || ak == NK_ConstantPathNode ? const_node_class_index(c, argv[0]) : -1;
      if (kc >= 0 && cplan_rt_site(c, kc) && sp_streq(nt_str(nt, argv[0], "name"), c->classes[kc].name))
        buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)", t, t, kc);
      /* A boxed receiver keeps its singleton class id. Count it with
         its visible class unless the singleton itself answers the call. */
      int target = (int)nt_int(nt, id, "iof_rebound", 0) - 1;
      if (target >= 0) {
        const char *skip = nt_str(nt, id, "iof_skip");
        for (int ci = 0; ci < c->nclasses; ci++)
          if (c->classes[ci].is_singleton_of == target + 1 && !iof_skip_has(skip, ci))
            buf_printf(b, " || (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d)", t, t, ci);
      }
      buf_puts(b, "; })");
    }
    else
      buf_printf(b, "sp_poly_is_a(_t%d, _t%d); })", t, k);
    if (boxed_ans) buf_puts(b, ")");
    return 1;
  }

  /* poly.is_a?(Class) / kind_of?: runtime tag/cls_id check, unless the
     call is the general dispatch's (kind_query_to_dispatch) */
  if (recv >= 0 && rt == TY_POLY && argc == 1 &&
      is_kind_query(name) && !kind_query_to_dispatch(c, id, name, rt)) {
    char cnq[192]; int cid = -1;
    const char *cn = isa_match_class(c, argv[0], cnq, sizeof cnq, &cid);
    if (cn) {
      int t = ++g_tmp;
      /* the call typed as a box, as above (a program class's own `is_a?`
         answering other than true or false, aliased as `kind_of?`, types
         every poly receiver's kind query so): the test's bool boxed for
         it, where the C took an int for the sp_RbVal */
      int boxed_ans = repr_of(c, id).kind == RK_BOXED;
      if (boxed_ans) buf_puts(b, "sp_box_bool(");
      buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b); buf_printf(b, "; ");
      char v[32]; snprintf(v, sizeof v, "_t%d", t);
      if (cid >= 0 || !nt_int(nt, id, "mo_isa", 0) || !emit_guard_kind_test(cn, v, b))
        emit_poly_isa_test(c, cn, cid, v, is_instance_of_query(name), b);
      buf_puts(b, boxed_ans ? "; }))" : "; })");
      return 1;
    }
  }

  /* nil receiver: nil.inspect -> "nil", nil.to_s -> "", nil.nil? -> true.
     Evaluate the receiver for side effects, then yield the constant. */
  if (recv >= 0 && rt == TY_NIL && emit_nil_recv_arms(c, nt, name, recv, argc, argv, b))
    return 1;
  /* boolean receiver & | ^ with a non-boolean operand: logical ops on the
     operand's truthiness (an Integer operand included -- 0 is truthy) */
  if (recv >= 0 && rt == TY_BOOL && argc == 1) {
    const BitOp *bo = find_bit_op(name);
    if (bo && !bo->is_shift && repr_as_ty(c, argv[0]) != TY_BOOL) {
      int tb3 = ++g_tmp;
      buf_printf(b, "({ sp_bool _t%d = ", tb3); emit_expr(c, recv, b);
      buf_printf(b, "; sp_bool _a%d = sp_poly_truthy(", tb3);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "); (_t%d %s _a%d); })", tb3, bo->bool_op, tb3);
      return 1;
    }
  }
  /* `Comparable === x` / `Enumerable === x`: the module names no class object
     spinel carries, so the call fell through to the poly dispatch and raised
     NoMethodError. It is the is_a? question with the operands swapped, which
     the boxed value answers at run time (#3871). */
  if (recv >= 0 && argc == 1 && is_case_eq(name) &&
      nt_kind(nt, recv) == NK_ConstantReadNode && nt_str(nt, recv, "name")) {
    const char *mcn = nt_str(nt, recv, "name");
    if ((is_comparable_module_name(mcn) || is_enumerable_module_name(mcn)) &&
        comp_builtin_class_named(c, mcn) < 0) {
      buf_puts(b, "sp_poly_kind_of_builtin(");
      emit_boxed(c, argv[0], b);
      buf_printf(b, ", \"%s\")", mcn);
      return 1;
    }
  }
  /* a Bignum === a Float, or the other way round: Integer#=== and Float#=== are ==, decided exactly */
  if (recv >= 0 && argc == 1 && is_case_eq(name) &&
      emit_float_bigint_cmp(c, recv, argv[0], "==", b)) return 1;
  /* true/false receiver: equal?/eql?/=== are value identity */
  if (recv >= 0 && rt == TY_BOOL && argc == 1 &&
      (is_eql_or_equal(name) || is_case_eq(name))) {
    int tb2 = ++g_tmp;
    buf_printf(b, "({ sp_bool _t%d = ", tb2); emit_expr(c, recv, b);
    buf_printf(b, "; sp_RbVal _tb%d = ", tb2); emit_boxed(c, argv[0], b);
    buf_printf(b, "; (_tb%d.tag == SP_TAG_BOOL && _tb%d.v.b == (_t%d != 0)); })", tb2, tb2, tb2);
    return 1;
  }
  /* a Bignum eql? an Integer (either side a Bignum): both are Integers, so
     eql? is their value equality */
  if (recv >= 0 && argc == 1 && is_eql_or_equal(name) && !is_equal_name(name)) {
    Repr er = repr_of(c, recv), ea = repr_of(c, argv[0]);
    int rbig = er.as_ty == TY_BIGINT || er.big, abig = ea.as_ty == TY_BIGINT || ea.big;
    /* (an unboxed Bignum receiver eql? a boxed operand, a promote-mode
       Rational: Integer#eql? at run time) */
    if (rbig && er.kind != RK_BOXED && ea.kind == RK_BOXED) {
      int tq = ++g_tmp;
      buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tq, " ", b);
      buf_printf(b, "sp_poly_eql(_t%d, ", tq);
      emit_boxed(c, argv[0], b); buf_puts(b, "); })");
      return 1;
    }
    if ((rbig || abig) && (rbig || er.as_ty == TY_INT) && (abig || ea.as_ty == TY_INT) &&
        er.kind != RK_BOXED && ea.kind != RK_BOXED) {
      /* (a nilable Integer's nil is a NULL operand: nil eql? a Bignum is
         false, nil eql? nil true) */
      int tq = ++g_tmp, tu = ++g_tmp;
      buf_printf(b, "({ sp_Bigint *_t%d = ", tq); emit_bigint_operand(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT(_t%d); sp_Bigint *_t%d = ", tq, tu);
      emit_bigint_operand(c, argv[0], b);
      buf_printf(b, "; (_t%d && _t%d) ? sp_bigint_cmp(_t%d, _t%d) == 0 : _t%d == _t%d; })", tq, tu, tq, tu, tq, tu);
      return 1;
    }
  }
  /* a typed Bignum equal? anything: the identity of the boxed values (a
     Bignum is a heap object, as CRuby's is) */
  if (recv >= 0 && argc == 1 && is_equal_name(name) && rt == TY_BIGINT && repr_of(c, recv).kind != RK_BOXED) {
    int tq = ++g_tmp;
    buf_puts(b, "({ "); emit_root_boxed_node(c, recv, tq, " ", b);
    buf_printf(b, "sp_poly_equal(_t%d, ", tq);
    emit_boxed(c, argv[0], b); buf_puts(b, "); })");
    return 1;
  }
  /* Symbol receiver: equal?/eql? compare the interned id */
  /* A statically-typed user object is_a? the universal ancestors */
  if (recv >= 0 && ty_is_object(rt) && argc == 1 &&
      is_kind_query(name) && !is_instance_of_query(name)) {
    const char *acn = nt_kind(nt, argv[0]) == NK_ConstantReadNode
                        ? key_name(c, argv[0]) : NULL;
    if (acn && is_object_root(acn)) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 1)");
      return 1;
    }
  }
  return 0;
}

/* `x + y` on a boxed x where the program reopens Integer or Float with
   that operator (`class Integer; alias_method :+, :plus_tenfold; end`): a
   value of the reopened class calls the program's method, any other the
   runtime helper, which knows only the builtin operator. Answers 0 when no
   Integer / Float reopening defines the name. */
static int emit_poly_reopened_binop(Compiler *c, int id, const char *name, int recv, int arg, Buf *b) {
  const PolyBinOp *po = find_poly_binop(name);
  if (!po || !(po->flags & PBO_REOPEN)) return 0;
  const char *pfn = po->fn;
  int mis[2] = { -1, -1 };
  static const int cn[2] = { CORE_INTEGER, CORE_FLOAT };
  for (int i = 0; i < 2; i++) {
    int k = comp_core_class(c, cn[i]);
    if (k < 0 || !class_is_prim_reopen(c, k)) continue;
    MethodLookup ml = { .def_class = -1 };
    int mi = cplan_method_target(c, id, k, name, 0, &ml);
    int defc = ml.def_class >= 0 ? ml.def_class : (mi >= 0 ? c->scopes[mi].class_id : -1);
    if (mi < 0 || defc != k) continue;
    if (!c->scopes[mi].reachable || scope_is_shadowed(c, mi) || c->scopes[mi].is_transplanted_source) continue;
    mi = scope_unspliced_fn(c, mi);
    if (mi < 0 || c->scopes[mi].yields || c->scopes[mi].nparams != 1 || c->scopes[mi].rest_idx >= 0) continue;
    mis[i] = mi;
  }
  if (mis[0] < 0 && mis[1] < 0) return 0;
  int ta = ++g_tmp, tb = ++g_tmp, tr = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, ta, " ", b);
  emit_root_boxed_node(c, arg, tb, " ", b);
  buf_printf(b, "sp_RbVal _t%d; ", tr);
  for (int i = 0; i < 2; i++) {
    if (mis[i] < 0) continue;
    Scope *ks = &c->scopes[mis[i]];
    buf_printf(b, "if (_t%d.tag == %s) { ", ta, i == 0 ? "SP_TAG_INT" : "SP_TAG_FLT");
    Buf cb; memset(&cb, 0, sizeof cb);
    buf_puts(&cb, mc_method(c, ks));
    buf_printf(&cb, "(_t%d.v.%s, ", ta, i == 0 ? "i" : "f");
    LocalVar *pv = ks->pnames && ks->pnames[0] ? scope_local(ks, ks->pnames[0]) : NULL;
    Repr param = repr_of_slot(c, pv);
    TyKind pt = pv ? param.as_ty : TY_POLY;
    char tbn[24]; snprintf(tbn, sizeof tbn, "_t%d", tb);
    if (ty_is_untyped(pt)) buf_puts(&cb, tbn);
    else if (param.kind == RK_OPT) buf_printf(&cb, "%s(%s)", oint_unbox(pt), tbn);
    else emit_unbox_repr(c, repr_rendered(c, pt, param.handle), tbn, &cb);
    buf_puts(&cb, bridge_blk_arg(c, mis[i]));
    buf_puts(&cb, ")");
    buf_printf(b, "_t%d = ", tr);
    if (method_is_void(ks)) buf_printf(b, "(%s, sp_box_nil())", cb.p ? cb.p : "");
    else if ((TyKind)ks->ret == TY_POLY) buf_puts(b, cb.p ? cb.p : "");
    else emit_boxed_ret_call(c, ks, cb.p ? cb.p : "", b);
    free(cb.p);
    buf_puts(b, "; } else ");
  }
  buf_printf(b, "_t%d = %s(_t%d, _t%d); ", tr, pfn, ta, tb);
  /* the consumer's form: the boxed value, or unboxed into its slot */
  Repr wr = repr_of(c, id);
  TyKind want = wr.as_ty;
  char trn[24]; snprintf(trn, sizeof trn, "_t%d", tr);
  if (wr.kind == RK_BOXED || want == TY_UNKNOWN) buf_puts(b, trn);
  else if (oint_kind(want) && repr_opt_producer(c, id)) buf_printf(b, "%s(%s)", oint_unbox(want), trn);
  else emit_unbox_text(c, want, trn, b);
  buf_puts(b, "; })");
  return 1;
}

/* Does a reopened builtin class other than Integer and Float (which
   emit_poly_reopened_binop answers) define operator name itself (`class
   Time; def +(o)`, `class String; alias_method :+, :plus`)? A boxed
   receiver then takes the method dispatch, whose arms run the program's
   method for a value of that class, not the runtime's builtin operator. */
static int poly_binop_reopened_elsewhere(Compiler *c, int id, const char *name) {
  int ki = comp_core_class(c, CORE_INTEGER), kf = comp_core_class(c, CORE_FLOAT);
  for (int k = 0; k < c->nclasses; k++) {
    if (k == ki || k == kf || !class_is_builtin_reopen(c, k)) continue;
    MethodLookup ml = { .def_class = -1 };
    int mi = cplan_method_target(c, id, k, name, 0, &ml);
    int defc = ml.def_class >= 0 ? ml.def_class : (mi >= 0 ? c->scopes[mi].class_id : -1);
    if (mi >= 0 && defc == k) return 1;
  }
  return 0;
}

/* A nullable Bigint holds nil or an Integer. Only their overrides matter. */
static int bigint_not_overridden(Compiler *c, int id) {
  static const int roots[] = { CORE_NILCLASS, CORE_INTEGER, CORE_NUMERIC, CORE_COMPARABLE,
                              CORE_OBJECT, CORE_KERNEL, CORE_BASIC_OBJECT, -1 };
  int top = comp_name_responder(c, -1, "!", 0);
  if (top >= 0 && !c->scopes[top].is_cmethod) return 1;
  for (int r = 0; roots[r] >= 0; r++) {
    int k = comp_core_class(c, roots[r]);
    if (k < 0) continue;
    if (cplan_undef_stops(c, id, k, "!") || comp_name_responder(c, k, "!", 0) >= 0 ||
        comp_native_method_find(c, k, "!", 0, 0) >= 0) return 1;
    /* The load record also holds prepends to builtin modules such as Kernel.
       With no output slots, any version or an unknown chain returns -1. */
    if (elab_chain_versions(c, k, 0, "!", NULL, 0) != 0) return 1;
    ClassInfo *cl = &c->classes[k];
    for (int i = 0; i < cl->naliases; i++)
      if ((!cl->alias_sg || !cl->alias_sg[i]) && sp_streq(cl->alias_new[i], "!")) return 1;
  }
  return 0;
}

/* String concatenation, unary -@ +@ ~ !, element stores and the arithmetic on a poly operand */
/* A block given to a builtin push, append or unshift with no argument:
   these never call a block, so it can be left out when nothing in it runs
   in CRuby either. That holds for a literal block, for `&nil` and a lambda
   literal, and for a local or instance variable read whose type is Proc
   (or nil). Any other `&x` keeps the generic dispatch, because CRuby
   calls its to_proc (or raises TypeError) before the call. A local that
   holds nil on some path is boxed, so it keeps that dispatch too. */
static int mutator0_block_droppable(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int blk = nt_ref(nt, id, "block");
  if (blk < 0 || nt_kind(nt, blk) == NK_BlockNode) return 1;
  if (nt_kind(nt, blk) != NK_BlockArgumentNode) return 0;
  int ex = nt_ref(nt, blk, "expression");
  if (ex < 0) return 0;
  NodeKind ek = nt_kind(nt, ex);
  if (ek == NK_NilNode || ek == NK_LambdaNode) return 1;
  if (!nt_is_lvar_or_ivar_read_kind(ek)) return 0;
  TyKind et = repr_as_ty(c, ex);
  return et == TY_PROC || et == TY_NIL;
}

static void emit_poly_tilde_call(Compiler *c, int id, int recv, Buf *b) {
  int tr = ++g_tmp;
  Buf tb = {0};
  buf_puts(&tb, "({ "); emit_root_boxed_node(c, recv, tr, " ", &tb);
  buf_printf(&tb, "sp_poly_tilde(_t%d, ", tr);
  emit_gvar_lastline_boxed(c, &tb);
  buf_puts(&tb, "); })");
  Repr wr = repr_of(c, id);
  if (wr.kind == RK_BOXED) buf_puts(b, tb.p);
  else emit_unbox_text(c, wr.as_ty, tb.p, b);
  free(tb.p);
}

typedef enum {
  OPK_NONE = 0,
  OPK_CLEAR,
  OPK_DEFAULT_PROC_SET,
  OPK_SHL,
  OPK_PUSH,
  OPK_TILDE,
  OPK_EVEN_P,
  OPK_ODD_P,
  OPK_NOT,
  OPK_CMP,
  OPK_FDIV,
} OperKind;

static OperKind oper_kind(const char *m) {
  static const struct { const char *name; OperKind kind; } T[] = {
    { "clear",         OPK_CLEAR },
    { "default_proc=", OPK_DEFAULT_PROC_SET },
    { "<<",            OPK_SHL },
    { "push",          OPK_PUSH },
    { "~",             OPK_TILDE },
    { "even?",         OPK_EVEN_P },
    { "odd?",          OPK_ODD_P },
    { "!",             OPK_NOT },
    { "<=>",           OPK_CMP },
    { "fdiv",          OPK_FDIV },
  };
  if (!m) return OPK_NONE;
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (sp_streq(T[i].name, m)) return T[i].kind;
  return OPK_NONE;
}

int emit_call_operator_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt, TyKind a0) {
  /* An operator override owns its poly arm before the builtin protocol's
     delegation. The existing dispatch reads each arm's planned target. */
  if (cplan_poly_operator_ret(c, id) != TY_UNKNOWN && emit_poly_method_dispatch(c, id, b)) return 1;

  OperKind ok = oper_kind(name);

  /* String#concat with no arguments returns the receiver unchanged (#2309):
     a stage-1 builtin-op row (builtin_ops.c); the shared handle's arm stays */
  if (recv >= 0 && rt == TY_STRING && emit_builtin_op_stage(c, id, recv, rt, name, 1, b)) return 1;
  /* String#clear consumed as a value: empty the assignable receiver in place
     and yield the now-empty string (#2332) */
  if (recv >= 0 && (ty_is_string(rt)) && ok == OPK_CLEAR && argc == 0) {
    /* A shared-mutable receiver owns a buffer: empty it in place and answer
       the same string, as CRuby does. Its read is a copy out of the handle,
       not an lvalue, so the reassignment below did not even compile. */
    { Buf srefC; memset(&srefC, 0, sizeof srefC);
      if (strbuf_slot_text(c, recv, &srefC)) {
        int tC2 = ++g_tmp;
        /* marked to hand out the handle (`r = obj.buf.clear`): the
           receiver itself, as for the appends */
        buf_printf(b, "({ sp_String *_t%d = %s; sp_String_set_bin(_t%d, (&(\"\\xff\")[1]));",
                   tC2, srefC.p, tC2);
        free(srefC.p);
        if (native_handle_wanted(c, id)) buf_printf(b, " _t%d; })", tC2);
        else buf_printf(b, " sp_strbuf_read(_t%d); })", tC2);
        return 1;
      } }
    NodeKind rk = nt_kind(nt, recv);
    if (str_mut_var_recv(c, recv)) {
      /* a fresh unfrozen empty: the shared frozen "" would make a later
         mutation of the cleared receiver raise */
      buf_puts(b, "({ sp_str_check_mutable("); emit_expr(c, recv, b);
      buf_puts(b, "); "); emit_recv_lvalue(c, recv, b); buf_puts(b, " = sp_str_from_bytes(\"\", 0); ");
      emit_expr(c, recv, b); buf_puts(b, "; })");
      return 1;
    }
    /* a direct literal receiver is frozen: FrozenError, as CRuby */
    if (rk == NK_StringNode) {
      buf_puts(b, "((const char *)(sp_raise_frozen_str(");
      emit_expr(c, recv, b);
      buf_puts(b, "), (&(\"\\xff\")[1])))");
      return 1;
    }
  }
  /* A boxed receiver whose class may define the sign itself goes to the
     method dispatch, whose default arm comes back here for the builtin
     kinds (user_defines_or_reads answers 0 inside it) */
  if ((is_unary_sign(name)) && recv >= 0 && argc == 0 && !ty_is_object(rt) &&
      !(rt == TY_POLY && user_defines_or_reads(c, name))) {
    if (rt == TY_POLY) {
      /* a value with no sign of its own raises NoMethodError */
      buf_puts(b, name[0] == '-' ? "sp_poly_neg_chk(" : "sp_poly_uplus_chk(");
      emit_expr(c, recv, b); buf_puts(b, ")");
    }
    else if (rt == TY_STRING) {
      /* +str is str itself unless it is frozen, else a mutable copy (so a
         later <</concat/upcase! mutates it); -str returns a FROZEN string
         (#2331). The copy is sp_str_dup, not sp_str_dup_external: the latter
         sizes it with strlen, which truncated an embedded NUL (#3473). */
      /* (one representation: the receiver read as its bytes, whatever its face) */
      if (name[0] == '+') { buf_puts(b, "sp_str_uplus("); emit_expr_face(c, recv, TY_STRING, b); buf_puts(b, ")"); }
      else { buf_puts(b, "sp_str_uminus_val("); emit_expr_face(c, recv, TY_STRING, b); buf_puts(b, ")"); }  /* frozen recv: identity (#2369) */
    }
    /* nil, true, false, a Symbol, a container, a Range and a Time have no
       sign: NoMethodError, as CRuby raises. The C `+x`/`-x` of such a slot
       answered it (nil printed for `+true`) or did not build. */
    else if (rt == TY_NIL || rt == TY_BOOL || rt == TY_SYMBOL || ty_is_array(rt) || ty_is_hash(rt) ||
             rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_TIME) {
      TyKind ret = repr_as_ty(c, id);
      buf_printf(b, "(sp_raise_poly_nomethod(\"%s\", ", name);
      emit_boxed(c, recv, b);
      /* the value after the raise is never reached; it only types the
         expression: true/false and a Symbol keep the C `-x` their slot took
         before (a narrowed arm that never runs reads it as an Integer),
         anything else the call's own type */
      int unset = ty_is_nil_void_or_unknown(ret);
      if (rt == TY_BOOL || rt == TY_SYMBOL) {
        buf_printf(b, "), (%c", name[0]);
        emit_expr(c, recv, b);
        buf_puts(b, "))");
      }
      else
        buf_printf(b, "), %s)", unset ? "sp_box_nil()" : default_value_from_compiler(c, ret));
    }
    else if (rt == TY_BIGINT) {
      /* -@ negates via 0 - b (no unary neg on a bigint pointer); +@ is self (#2304).
         The operand is evaluated into a rooted temp first: the two arguments
         of sp_bigint_sub are unsequenced, and a fresh 0 made before an
         operand that allocates (a method call) was collected by that call. */
      if (name[0] == '-') {
        int t = ++g_tmp;
        buf_puts(b, "({ "); emit_root_ptr_node(c, "sp_Bigint", recv, t, " ", b);
        buf_printf(b, "sp_bigint_sub(sp_bigint_new_int(0), _t%d); })", t);
      }
      else emit_expr(c, recv, b);
    }
    else {
      /* +@ is the receiver itself: a value that can be nil passes through
         as its oint where the call's consumer takes one (unwrapped, nil's
         TypeError, otherwise) */
      /* (promote: -(-2**63) is the Bignum where the analysis typed it boxed) */
      int boxneg = rt == TY_INT && repr_of(c, id).kind == RK_BOXED;
      if (name[0] == '+' && (ty_is_int_or_float(rt)) && repr_has_opt(c, recv)) {
        oint_unwrap_open(c, id, rt, b); emit_oint_expr(c, recv, rt, b); oint_unwrap_close(c, id, b);
      }
      /* a nullable Integer or Float slot's nil has no -@ */
      /* an Integer's -@ is the mode's checked negation: -(-2**63) leaves
         the word (RangeError in raise mode) */
      else if (name[0] == '-' && rt == TY_INT && cmp_operand_may_be_nil(c, recv)) {
        buf_puts(b, boxneg ? "sp_poly_neg(sp_box_int(" : "sp_int_neg("); emit_scalar_operand_op(c, recv, name, b);
        buf_puts(b, boxneg ? "))" : ")");
      }
      else if (name[0] == '-' && rt == TY_FLOAT && cmp_operand_may_be_nil(c, recv)) {
        buf_printf(b, "(%c", name[0]); emit_scalar_operand_op(c, recv, name, b); buf_puts(b, ")");
      }
      /* the arms above emit the receiver themselves: an emit hoists a
         call's arguments, so emitting it once more ran them twice.
         `-(-7)` puts the two signs side by side, and C reads `--7LL` as a
         pre-decrement of a literal and rejects it. A space separates them;
         the common `-x` keeps its tight spelling (#4008). */
      else {
        Buf ub; memset(&ub, 0, sizeof ub); emit_expr(c, recv, &ub);
        const char *ut = ub.p ? ub.p : "";
        if (name[0] == '-' && rt == TY_INT) buf_printf(b, boxneg ? "sp_poly_neg(sp_box_int(%s))" : "sp_int_neg(%s)", ut);
        else buf_printf(b, "(%c%s%s)", name[0], ut[0] == name[0] ? " " : "", ut);
        free(ub.p);
      } }
    return 1;
  }
  /* h.default_proc = <a Proc value>: install a trampoline that drives the
     Proc, so any callable works (#3563) -- a lambda literal included, which
     is a Proc of its own like any other and keeps its own body's typing,
     `return` and preludes. */
  Repr hrr = repr_of(c, recv);
  if (recv >= 0 && ok == OPK_DEFAULT_PROC_SET && argc == 1 &&
      (repr_hash_is(hrr, TY_STRING, TY_POLY) || repr_hash_is(hrr, TY_SYMBOL, TY_POLY) ||
       repr_hash_is(hrr, TY_POLY, TY_POLY))) {
    /* a value that is not statically a Proc (nil, a Proc among other
       classes, or an Integer): nil clears the default proc, a Proc (or
       Method) installs, anything else is CRuby's TypeError (a lambda of an
       arity other than 2 too, sp_default_proc_chk) */
    int dp_boxed = repr_as_ty(c, argv[0]) != TY_PROC;
    TyKind hrt = hrr.as_ty;
    const char *hn2 = ty_hash_cname(hrt);
    int th2 = ++g_tmp, tp2 = ++g_tmp;
    buf_printf(b, "({ sp_%sHash *_t%d = ", hn2, th2); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d)", th2);
    int tv2 = ++g_tmp;
    if (dp_boxed) {
      buf_printf(b, "; sp_RbVal _t%d = ", tv2); emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_Proc *_t%d = sp_poly_default_proc_arg(_t%d", tv2, tp2, tv2);
    }
    else { buf_printf(b, "; sp_Proc *_t%d = sp_default_proc_chk(", tp2); emit_expr(c, argv[0], b); }
    buf_printf(b, "); if (_t%d && sp_gc_is_frozen(_t%d)) sp_raise_frozen_hash_at(_t%d, %s);",
               th2, th2, th2, hash_box_cls(hrt));
    /* An assignment's value in Ruby is the RIGHT-HAND SIDE: `h.default_proc
       = p` answers the proc, not the hash, which would land a sp_XHash * in
       whatever slot the expression feeds -- a Proc * one here (#3833). */
    Repr vt2r = repr_of(c, id);
    TyKind vt2 = vt2r.as_ty;
    int ans = (vt2 == TY_PROC || vt2r.kind == RK_BOXED || vt2 == TY_UNKNOWN) ? tp2 : th2;
    /* (the proc replaces a default value, as CRuby's does; nil clears it) */
    buf_printf(b, " _t%d->dproc = _t%d ? %s : NULL; _t%d->dproc_self = (void *)_t%d; _t%d->default_v = sp_box_nil();"
                  " sp_gc_wb((void *)_t%d); ",
               th2, tp2, hash_proc_callback(hrt), th2, tp2, th2, th2);
    if (dp_boxed && (vt2r.kind == RK_BOXED || vt2 == TY_POLY || vt2 == TY_UNKNOWN)) buf_printf(b, "_t%d; })", tv2);
    else buf_printf(b, "_t%d; })", ans);
    return 1;
  }
  /* String#[]= (and insert, clear, slice!) change the receiver's String in
     place through its handle; []= answers the right-hand object (the String
     rows of stage 7) */
  if (recv >= 0 && (ty_is_string(rt)) &&
      emit_builtin_op_stage(c, id, recv, TY_STRING, name, 7, b)) return 1;
  /* poly `push` with no argument in expression position: an array answers
     itself (a frozen one raises FrozenError), a queue its ArgumentError (sp_poly_queue_push_n), anything else
     NoMethodError -- the dispatch with arguments covers the other counts.
     append and unshift with no argument are Array's alone: the same, with
     no queue arm. A reader of the name (attr_*, Struct member) in any class
     keeps the generic dispatch, as a def of it does; that dispatch's own
     builtin arm (g_poly_builtin_arm), where the value is no instance of
     such a class, takes this arm back. */
  if (recv >= 0 && rt == TY_POLY && argc == 0 && mutator0_block_droppable(c, id) &&
      is_array_self_mutator0(name) &&
      (g_arm.builtin_arm || (!an_user_defines_method(c, name) && !comp_name_reader_any(c, name)))) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", t); emit_expr(c, recv, b);
    if (ok == OPK_PUSH) buf_printf(b, "; if (!sp_poly_queue_push_n(_t%d, 0, (sp_RbVal[]){sp_box_nil()}) &&", t);
    else buf_puts(b, "; if (");
    buf_printf(b, " !(_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id)))"
                  " sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d));"
                  " if (_t%d.tag == SP_TAG_OBJ && sp_poly_is_array_kind(_t%d.cls_id) && sp_poly_frozen(_t%d)) sp_raise_frozen_array_v(_t%d); _t%d; })", t, t, name, t, t, t, t, t, t);
    return 1;
  }
  if (recv >= 0) {
    switch (ok) {
      case OPK_SHL:
        /* poly `<<` in expression position: sp_poly_shl dispatches on the runtime tag
           (Integer#<< shift -> boxed int, Array#push append -> the array) and returns
           a poly either way, matching the statement-level path. */
        if (rt == TY_POLY && argc == 1) {
          /* (a `<<` a subclass of String, Array or Hash defines: its method first;
             a builtin-only call such as `super` into String#<< bypasses hooks) */
          buf_puts(b, cplan_builtin_call(c, id) ? "sp_poly_shl_builtin("
                    : bsub_op_call(c, id, name) ? "sp_poly_bsub_op(\"<<\", sp_poly_shl, "
                                                : "sp_poly_shl(");
          emit_expr(c, recv, b); buf_puts(b, ", ");
          emit_boxed(c, argv[0], b); buf_puts(b, ")");
          c->args_in_call = recv;
          return 1;
        }
        break;
      case OPK_TILDE:
        /* unary ~: Integer bitwise complement, or boxed Integer/Bignum/Regexp#~ */
        /* (a boxed receiver whose class may define `~` itself goes to the
           method dispatch, as the signs do; its default arm comes back here) */
        if (argc == 0 && (rt == TY_INT || (rt == TY_POLY && !user_defines_or_reads(c, name)))) {
          if (rt == TY_POLY) emit_poly_tilde_call(c, id, recv, b);
          /* an Integer that may be nil: nil has no `~` (NoMethodError), where the
             strict read raised the argument's TypeError (#7444) */
          else { buf_puts(b, "(~"); emit_scalar_operand_op(c, recv, "~", b); buf_puts(b, ")"); }
          return 1;
        }
        break;
      case OPK_EVEN_P:
      case OPK_ODD_P:
        /* poly parity predicates: Integer-only in Ruby, so truncation cannot lose a
           value that legally reaches them and the int coercion stays correct.
           zero?/positive?/negative? are NOT handled here: this arm ran ahead of
           emit_poly_call and shadowed sp_poly_zero_p and friends, which dispatch on
           the runtime tag. Truncating first answered every |v| < 1 as zero (0.004
           came back zero? -> true, positive? -> false), read a bigint through a
           wrapped int64, and hid a user class's own zero?. */
        /* ...when the call answers a bool: one typed boxed has a program class's
           even?/odd? beside the Integer's, which the boxed dispatch reaches (its
           Integer arm views the call as bool and comes back here) */
        if (rt == TY_POLY && argc == 0 && repr_of(c, id).kind != RK_BOXED) {
          buf_printf(b, "sp_poly_parity_p(");
          emit_expr(c, recv, b);
          buf_printf(b, ", \"%s\", %d)", name, ok == OPK_ODD_P);
          return 1;
        }
        break;
      case OPK_NOT:
        if (argc == 0) {
          /* A user-defined #! wins over truthiness. The generic arms below cast the
             receiver to a pointer, which for a value-type object is not even a
             conversion the C accepts (#3819). */
          if (ty_is_object(rt)) {
            int bmi = cplan_method_target(c, id, ty_object_class(rt), "!", 0, NULL);
            if (bmi >= 0) {
              buf_puts(b, "(");
              buf_puts(b, mc_method(c, &c->scopes[bmi]));
              buf_puts(b, "(");
              emit_expr(c, recv, b);
              buf_puts(b, "))");
              return 1;
            }
          }
          /* Ruby truthiness: only nil and false are falsy. `!x` negates the same
             per-type truthiness emit_cond uses -- a poly / nullable scalar / nullable
             pointer can be falsy, so the result is not unconditionally false. */
          /* A yield's type is its first call site's block's, and another site's
             block may answer another kind (nil at one, an Integer or false at the
             next): the value is boxed by the site it runs at, and asked. */
          int ry = nt_paren_single(c->nt, recv);
          if (ry >= 0 && nt_kind(c->nt, ry) == NK_YieldNode && !ty_is_object(rt) &&
              (g_arm.builtin_arm || !user_defines_or_reads(c, "!"))) {
            /* (the call itself is boxed where a site's block gives a value whose
               own `!` may answer anything) */
            int bx = repr_of(c, id).kind == RK_BOXED;
            buf_puts(b, bx ? "sp_box_bool(!sp_poly_truthy(" : "(!sp_poly_truthy("); emit_boxed(c, recv, b); buf_puts(b, "))");
            return 1;
          }
          if (rt == TY_BOOL) { buf_puts(b, "(!"); emit_expr(c, recv, b); buf_puts(b, ")"); }
          /* (nil is always falsy, but the receiver still runs: `!yield`,
             `!puts(x)`) */
          else if (rt == TY_NIL) {
            if (nt_kind(c->nt, recv) == NK_NilNode) buf_puts(b, "1");
            else { buf_puts(b, "(("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 1)"); }
          }
          else if (rt == TY_POLY) {
            if (!g_arm.builtin_arm && user_defines_or_reads(c, "!")) return 0;
            buf_puts(b, "(!sp_poly_truthy("); emit_expr(c, recv, b); buf_puts(b, "))");
          }
          else if (oint_kind(rt)) { buf_puts(b, "(!"); emit_oint_truthy(c, recv, rt, b); buf_puts(b, ")"); }
          else if (rt == TY_CLASS) { buf_puts(b, "sp_class_nil_p("); emit_expr(c, recv, b); buf_puts(b, ")"); }
          /* a by-value object has no pointer to null-check and is never falsy (#2633) */
          else if (ty_is_object(rt) && comp_ty_value_obj(c, rt)) {
            buf_puts(b, "(("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)");
          }
          else if (rt == TY_STRING || ty_is_array(rt) || ty_is_hash(rt) || ty_is_object(rt) ||
                   (rt == TY_BIGINT && !bigint_not_overridden(c, id)) || rt == TY_PROC ||
                   rt == TY_MATCHDATA || rt == TY_EXCEPTION || rt == TY_FIBER || rt == TY_IO) {
            buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == 0)");  /* NULL pointer is falsy */
          }
          else { buf_puts(b, "(("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)"); }  /* always-truthy -> false */
          return 1;
        }
        break;
      case OPK_CMP:
        /* default Object#<=>: 0 when the operands are the same object or ==, nil
           otherwise. Only for a reference user object with no user `<=>` (#2686). */
        /* (nor one a class below defines: the general call dispatches on the
           class the object is, where a Gold held as a Coin compared as
           Object's) */
        if (argc == 1 && ty_is_object(rt) &&
            !comp_ty_value_obj(c, rt) && !cplan_has_method(c, id, ty_object_class(rt), "<=>", 0) &&
            !cplan_overridden(c, ty_object_class(rt), "<=>", 0) &&
            comp_native_method_find(c, ty_object_class(rt), "<=>", 1, 0) < 0) {
          const ClassInfo *rci = &c->classes[ty_object_class(rt)];
          const char *cn = rci->c_name;
          /* a class whose == is not identity (its own, or a Struct's or a Data's
             field-wise one): CRuby's rb_equal, the same object first, then ==;
             and a boxed operand, which may be the object itself */
          if (rci->is_struct || rci->is_data || cplan_has_method(c, id, ty_object_class(rt), "==", 0) ||
              cplan_overridden(c, ty_object_class(rt), "==", 0) || repr_of(c, argv[0]).kind == RK_BOXED) {
            int ta = ++g_tmp, tb = ++g_tmp;
            buf_puts(b, "({ "); emit_root_boxed_node(c, recv, ta, " ", b);
            emit_root_boxed_node(c, argv[0], tb, " ", b);
            buf_printf(b, "sp_poly_rb_equal(_t%d, _t%d) ? sp_box_int(0) : sp_box_nil(); })", ta, tb);
          }
          else if (repr_as_ty(c, argv[0]) == rt) {
            int ta = ++g_tmp, tb = ++g_tmp;
            buf_printf(b, "({ sp_%s *_t%d = ", cn, ta); emit_expr(c, recv, b);
            buf_printf(b, "; sp_%s *_t%d = ", cn, tb); emit_expr(c, argv[0], b);
            buf_printf(b, "; _t%d == _t%d ? sp_box_int(0) : sp_box_nil(); })", ta, tb);
          }
          else {
            /* a different-class operand is never the same object: nil */
            buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), (void)(");
            emit_boxed(c, argv[0], b); buf_puts(b, "), sp_box_nil())");
          }
          return 1;
        }
        break;
      case OPK_FDIV:
        /* Numeric#fdiv on a boxed receiver when Complex cannot reach it: both
           operands as Floats, a Float out (#3767). Ahead of the poly arithmetic
           below, which answers boxed (and handles Complex#fdiv). */
        if (argc == 1 && rt == TY_POLY && repr_as_ty(c, id) == TY_FLOAT &&
            (!an_program_makes_complex(c, nt) || !cls_fact_may_hold_builtin(c, recv, CORE_COMPLEX))) {
          buf_puts(b, "sp_poly_fdiv("); emit_boxed(c, recv, b); buf_puts(b, ", ");
          emit_boxed(c, argv[0], b); buf_puts(b, ")");
          return 1;
        }
        break;
      default:
        break;
    }
  }
  /* poly arithmetic: sp_poly_<op>(boxed, boxed) -> a (poly) result.
     `str + poly` / `str * poly` are string concat/repeat (handled below as
     sp_str_concat/sp_str_repeat with the poly operand coerced), not poly
     arithmetic, so let them fall through. */
  if (recv >= 0 && argc == 1 && (rt == TY_POLY || a0 == TY_POLY) &&
      rt != TY_TIME &&  /* Time +/- a poly is Time arithmetic (emit_array_arith_call, #2456) */
      rt != TY_STR_RANGE &&  /* a String Range % is its step, whatever the stride's type */
      !(rt == TY_STRING && (is_add_or_mul(name))) &&
      !((ty_is_array(rt) || rt == TY_POLY_ARRAY) && is_mul_op(name)) &&
      /* `arr - x` is a set difference, served by the set-op arms with their
         run-time Array coercion; routing it here reached sp_poly_sub, which
         has no array case and answered "no implicit conversion of Array into
         Array" on two real Arrays (#3475) */
      !((ty_is_array(rt) || rt == TY_POLY_ARRAY) && is_minus_op(name))) {
    if (rt == TY_POLY && poly_binop_reopened_elsewhere(c, id, name) && emit_poly_method_dispatch(c, id, b)) return 1;
    if (rt == TY_POLY && emit_poly_reopened_binop(c, id, name, recv, argv[0], b)) return 1;
    const PolyBinOp *po = find_poly_binop(name);
    const char *pfn = NULL;
    if (po) {
      if (po->flags & PBO_POW) pfn = poly_pow_fn(repr_has_opt(c, recv) ? TY_POLY : rt);   /* (a number that may be nil has no `**` then) */
      /* The named divisions belong here too -- but only for a receiver that has
         no arm of its own. A Rational answered NoMethodError for `quo` the
         moment the other operand was boxed, for a name its own `/` already
         served; a typed Integer or Float, by contrast, already reaches a
         direct scalar helper (`17.remainder(x)` is sp_iremainder over an
         unboxed argument), and routing it through the boxed dispatch instead
         would box the receiver, call the generic helper and unbox the result
         -- correct, and three operations worse, on a path that was fine. */
      else if (!(po->flags & PBO_NAMED) || (!ty_is_numeric(rt) && !user_defines_or_reads(c, name)))
        pfn = po->fn;
    }

    if (pfn) {
      /* The receiver's value is a C temporary until the call runs, and the
         ARGUMENT is evaluated in between. When that argument can allocate, a
         collection lands with the receiver held nowhere the root scan can see
         it -- and a chained `a + b + c` makes the receiver a freshly built
         string, so it is swept and the concat reads freed memory (#3396).
         Hoist it into a rooted temp first. Only when the argument can
         allocate: otherwise nothing can collect in the window. */
      /* A user operator whose OTHER operand is poly runs through the boxed
         path, but the fixpoint may still have settled this call's own type on
         the one class that defines it (`(a % o).value` with `%` answering an
         Int64). The value is an sp_RbVal here, so unbox it to the type the
         reader on it expects (#3781). */
      TyKind pres = repr_as_ty(c, id);
      /* --plan-check: the boxed operator dispatches at run time to every
         class's own operator of the name: each is an arm, compared with the
         operator inference bound the call to (a call it bound none for is a
         poly operation, not a binding) */
      if (g_plan_check && c->ucall_inf[id].via != UC_NONE)
        for (int k = 0; k < c->nclasses; k++) {
          /* (resolved as the dispatch resolves it, an alias of the name
             included: activesupport's `alias_method :+, :plus_with_duration`
             in Date dispatches to plus_with_duration) */
          MethodLookup ml = { .def_class = -1 };
          int kmi = cplan_method_target(c, id, k, name, 0, &ml);
          if (kmi >= 0 && ml.def_class == k) ucall_observe(c, id, kmi, k, 1);
        }
      Buf pcall; memset(&pcall, 0, sizeof pcall);
      /* (an operator a subclass of String, Array or Hash defines: its
         method first, sp_poly_bsub_op) */
      char bfn[96];
      if (is_arith_op(name) && bsub_op_call(c, id, name)) {
        snprintf(bfn, sizeof bfn, "sp_poly_bsub_op(\"%s\", %s, ", name, pfn);
        bfn[sizeof bfn - 1] = 0;
      }
      else snprintf(bfn, sizeof bfn, "%s(", pfn);
      /* (and so does boxing a Rational, Complex, Range, or struct read into a new
         cell: `half(3) * b`, with b a Rational, box_copies_struct / repr_box_allocates) */
      if (subtree_may_allocate(c, argv[0]) || box_copies_struct(c, argv[0]) || repr_box_allocates(c, repr_of(c, argv[0]))) {
        int th = hold_operand_pre(c, recv, TY_POLY, 1, ++g_tmp, 1);
        buf_printf(&pcall, "%s_t%d, ", bfn, th); emit_boxed(c, argv[0], &pcall); buf_puts(&pcall, ")");
      }
      else {
        buf_puts(&pcall, bfn); emit_boxed(c, recv, &pcall);
        buf_puts(&pcall, ", "); emit_boxed(c, argv[0], &pcall); buf_puts(&pcall, ")");
      }
      if (ty_is_object(pres)) emit_unbox_text(c, pres, pcall.p ? pcall.p : "sp_box_nil()", b);
      /* (a class's own operator answers any kind: a String for `column + value`) */
      else if (ty_is_object(rt) && !ty_is_nil_void_or_unknown(pres) && repr_of(c, id).kind != RK_BOXED)
        emit_unbox_repr(c, repr_rendered(c, pres, native_handle_wanted(c, id) || repr_native_call_handle(c, id)),
                        pcall.p ? pcall.p : "sp_box_nil()", b);
      /* The named divisions all answer boxed, while inference gives the call
         whatever class the receiver's own arm promises -- an Integer for
         `div` and for `remainder` on an Integer receiver, a pair for
         `divmod`, a Float where a Float operand decides it. Coerce the boxed
         answer to that, or the generated C is handed an sp_RbVal where a
         scalar belongs. The operators above never needed this: they are
         typed poly wherever they reach here. */
      else if (po->flags & PBO_UNBOX) {
        if (pres == TY_COMPLEX) emit_unbox_text(c, pres, pcall.p ? pcall.p : "sp_box_nil()", b);
        else {
          const char *unbox = pres == TY_INT ? "sp_poly_to_i("
                            : pres == TY_FLOAT ? "sp_poly_to_f("
                            : pres == TY_POLY_ARRAY ? "sp_poly_to_poly_array("
                            : NULL;
          if (unbox) {
            buf_puts(b, unbox); buf_puts(b, pcall.p ? pcall.p : "sp_box_nil()"); buf_puts(b, ")");
          }
          else buf_puts(b, pcall.p ? pcall.p : "sp_box_nil()");
        }
      }
      else buf_puts(b, pcall.p ? pcall.p : "sp_box_nil()");
      free(pcall.p);
      c->args_in_call = recv;
      return 1;
    }
    if (emit_builtin_recv_cmp_raise(c, name, recv, argc, argv, rt, b)) return 1;
    const RelOp *ro = find_rel_op(name);
    const char *cfn = ro ? ro->poly_fn : NULL;
    /* a program's class whose operator answers one kind other than a bool (a query's `column < value`), beside a boxed
       argument: the dispatch's answer, unboxed to the call's own type */
    Repr rel = repr_of(c, id);
    if (cfn && rel.kind != RK_BOXED && ty_is_object(rt) && rel.as_ty != TY_BOOL && !ty_is_nil_void_or_unknown(rel.as_ty) &&
        user_defines_or_reads(c, name)) {
      char lead[16]; snprintf(lead, sizeof lead, "\"%s\", ", name);
      int aic = c->args_in_call;
      Buf call; memset(&call, 0, sizeof call);
      emit_poly_call2_ordered(c, "sp_poly_relop_v", lead, recv, argv[0], &call);
      int handle = native_handle_wanted(c, id) || repr_native_call_handle(c, id);
      emit_unbox_repr(c, repr_rendered(c, rel.as_ty, handle), call.p ? call.p : "sp_box_nil()", b);
      free(call.p);
      c->args_in_call = aic;
      return 1;
    }
    /* a boxed receiver that may hold a class with its own operator, `def self.<(o)`: a class value takes the
       class-method dispatch (emit_poly_cls_value_prearm), any other value the builtin comparison */
    if (cfn && rt == TY_POLY && (repr_of(c, id).kind == RK_BOXED || repr_as_ty(c, id) == TY_BOOL) && !g_arm.builtin_arm &&
        g_cg.fn.cls_tag_skip != id && cplan_boxed_cmethod(c, id, name)) {
      int tv = ++g_tmp, ta = ++g_tmp, tr = ++g_tmp, bx = repr_of(c, id).kind == RK_BOXED;
      /* (any other value: the builtin comparison, or the dispatch over the program's operators) */
      char other[160];
      if (!bx) snprintf(other, sizeof other, "%s(_t%d, _t%d)", cfn, tv, ta);
      else if (user_defines_or_reads(c, name)) snprintf(other, sizeof other, "sp_poly_relop_v(\"%s\", _t%d, _t%d)", name, tv, ta);
      else snprintf(other, sizeof other, "sp_box_bool(%s(_t%d, _t%d))", cfn, tv, ta);
      buf_printf(b, "({ sp_RbVal _t%d = ", tv);
      emit_boxed(c, recv, b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); sp_RbVal _t%d = ", tv, ta);
      emit_boxed(c, argv[0], b);
      buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); %s _t%d = %s; ", ta, bx ? "sp_RbVal" : "sp_bool", tr, bx ? "sp_box_nil()" : "0");
      int atmp[1] = { ta };
      TyKind aty[1] = { TY_POLY };
      int sv = g_cg.fn.cls_tag_skip;
      Buf pb; memset(&pb, 0, sizeof pb);
      int arms = emit_poly_cls_value_prearm(c, id, name, 1, atmp, aty, NULL, NULL, NULL, tv, tr, bx ? TY_POLY : TY_BOOL, -1, &pb);
      g_cg.fn.cls_tag_skip = sv;
      /* (a class with no operator of its own answers Module's: the switch's default, a NoMethodError there) */
      char miss[160];
      snprintf(miss, sizeof miss, " default: sp_raise_nomethod(sp_nomethod_msg(\"%s\", _t%d)); break;", name, tv);
      const char *at = pb.p ? strstr(pb.p, miss) : NULL;
      if (at) {
        buf_printf(b, "%.*s", (int)(at - pb.p), pb.p);
        buf_printf(b, " default: _t%d = %s; break;", tr, other);
        buf_puts(b, at + strlen(miss));
      }
      else buf_puts(b, pb.p ? pb.p : "");
      free(pb.p);
      if (arms) buf_puts(b, "{ ");
      buf_printf(b, "_t%d = %s; ", tr, other);
      if (arms) buf_puts(b, "} ");
      buf_printf(b, "_t%d; })", tr);
      return 1;
    }
    /* a user operator that answers a non-bool goes through the dispatch */
    if (cfn && repr_of(c, id).kind == RK_BOXED && user_defines_or_reads(c, name)) {
      char lead[16]; snprintf(lead, sizeof lead, "\"%s\", ", name);
      int aic = c->args_in_call;
      emit_poly_call2_ordered(c, "sp_poly_relop_v", lead, recv, argv[0], b);
      c->args_in_call = aic;   /* (a program's operator answers, not a raise) */
      return 1;
    }
    if (cfn) {
      /* typed boxed for a program's operator that answers more than a bool,
         but in a dispatch's builtin arm the builtin comparison answers: its
         bool is boxed for the readers of the call's boxed type */
      int bx = repr_of(c, id).kind == RK_BOXED;
      if (bx) buf_puts(b, "sp_box_bool(");
      emit_poly_cmp_ordered(c, cfn, recv, argv[0], b);
      if (bx) buf_puts(b, ")");
      return 1;
    }
  }

  /* Array#* (join): arr * sep_str -> elements joined by the separator: a
     stage-4 builtin-op row (builtin_ops.c) */
  if (recv >= 0 && ty_is_array(rt) && emit_builtin_op_stage(c, id, recv, rt, name, 4, b)) return 1;
  return 0;
}
