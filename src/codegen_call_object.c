/* codegen_call_object.c -- emit_call_body's arms of the Object protocol every value answers (identity, hash, nil?, ===, freeze / dup, instance_eval).
   Moved from emit_call_body (codegen_call.c) unchanged: each function holds
   a run of its arms, in their order, and answers 1 when one emitted the call
   (codegen_call_arms.h). */

#include "codegen_internal.h"
#include "codegen_poly.h"
#include "builtin_ops.h"
#include "repr.h"
#include "call_plan.h"
#include "codegen_call_arms.h"
#include "value_pos.h"
#include <ctype.h>

static int ivar_sub_declares(Compiler *c, int cid, const char *sym);

/* Table-driven lookup helpers for Object-protocol call arms. */
typedef struct {
  const char *method;
  uint8_t op;
} ObjNameOp;

static uint8_t obj_name_op(const ObjNameOp *tbl, size_t n, const char *s) {
  if (!s) return 0;
  for (size_t i = 0; i < n; i++)
    if (sp_streq(tbl[i].method, s)) return tbl[i].op;
  return 0;
}

#define OBJ_NAME_OP(tbl, s) obj_name_op((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s))

typedef struct {
  const char *method;
  uint8_t op;
  int8_t min_argc;
  int8_t max_argc;
  const char *lit;
} ObjArm;

static const ObjArm *obj_arm_find(const ObjArm *tbl, size_t n, const char *s, int argc) {
  if (!s) return NULL;
  for (size_t i = 0; i < n; i++) {
    if (argc >= tbl[i].min_argc && (tbl[i].max_argc < 0 || argc <= tbl[i].max_argc) &&
        sp_streq(tbl[i].method, s))
      return &tbl[i];
  }
  return NULL;
}

#define OBJ_ARM_FIND(tbl, s, argc) obj_arm_find((tbl), sizeof(tbl) / sizeof((tbl)[0]), (s), (argc))

/* The instance_eval / instance_exec blocks being spliced, innermost last:
   the block node and the self state around it. A lazy chain built outside
   a block and fused into it reads the self it was built under
   (ie_self_outside). own is the scope of the instance_eval call. A block
   spliced in a class method (ie_flip) moved the method's scope to an
   instance method of the receiver's class; flip_cm and flip_cls are the
   scope's own fields, and cls the receiver's class. */
static struct { CgSelfState outer; int blk, own, sc, flip_cm, flip_cls, cls; } ie_frames[32];
static int ie_nframes;
int ie_frame_depth(void) { return ie_nframes; }
/* Is node in a literal block an instance_eval being emitted runs in place, on the self it binds? */
int ie_frame_holds(Compiler *c, int node) {
  for (int i = ie_nframes - 1; i >= 0; i--) if (nt_subtree_contains(c->nt, ie_frames[i].blk, node)) return 1;
  return 0;
}
void ie_frame_depth_reset(int d) { ie_nframes = d; }
/* the frame of the outermost block node is outside of, plus one, or 0; a
   frame of another scope than node's (a method inlined into the block, or
   the method around one) is skipped */
int ie_self_outside(Compiler *c, int node, CgSelfState *out) {
  int last = -1, own = comp_scope_of(c, node)->idx;
  for (int i = ie_nframes - 1; i >= 0; i--) {
    if (ie_frames[i].own != own) continue;
    if (nt_subtree_contains(c->nt, ie_frames[i].blk, node)) break;
    last = i;
  }
  if (last < 0) return 0;
  *out = ie_frames[last].outer;
  return last + 1;
}
/* Put the scope a class-method frame moved back to the class method
   (outside) or to the receiver's class; the first call for a frame records
   the move (comp_scope_move_begin), and comp_scope_move_unwind ends it. */
void ie_frame_scope(Compiler *c, int frame, int outside, int *moved) {
  if (frame <= 0 || ie_frames[frame - 1].sc < 0) return;
  int f = frame - 1, s = ie_frames[f].sc;
  if (!*moved) { comp_scope_move_begin(c, s); *moved = 1; }
  c->scopes[s].is_cmethod = outside ? ie_frames[f].flip_cm : 0;
  c->scopes[s].class_id = outside ? ie_frames[f].flip_cls : ie_frames[f].cls;
  comp_touch_scope_shape(c, s);
}

/* ---- nil out of band: an emitter whose C result is an sp_oint / sp_ofloat
   leaves it bare when the node is one (node_is_oint: the dispatcher's
   consumer takes the oint) and otherwise reads it as the plain scalar through
   sp_oint_arg (TypeError for nil) -- the same wrap the dispatcher applies to an
   oint producer, applied here because this emitter decides the form. */

/* Is parameter k of m its keyword `freeze:`? */
static int copy_hook_freeze_kw(Compiler *c, const Scope *m, int k) {
  const NodeTable *nt = c->nt;
  if (!m->name || !sp_streq(m->name, "initialize_clone") || !m->pnames[k] || !sp_streq(m->pnames[k], "freeze")) return 0;
  int pn = m->def_node >= 0 ? nt_ref(nt, m->def_node, "parameters") : -1;
  int kn = 0; const int *kws = pn >= 0 ? nt_arr(nt, pn, "keywords", &kn) : NULL;
  for (int i = 0; i < kn; i++) if (nt_name_is(nt, kws[i], SYM_FREEZE)) return 1;
  return 0;
}
/* The hook receives the original plus any explicit freeze: keyword.
   A boxed clone carries the keyword at runtime (2 true, 3 false). Keep
   the default's prelude inside the branch that needs the default. */
static void emit_copy_hook_arg(Compiler *c, int id, Scope *m, int k, int freeze, const char *mode, Buf *b) {
  LocalVar *p = m->pnames[k] ? scope_local(m, m->pnames[k]) : NULL;
  TyKind t = p ? p->type : TY_UNKNOWN;
  if (k == m->kwrest_idx) {
    if (t != TY_SYM_POLY_HASH) return;
    int th = ++g_tmp;
    buf_printf(b, "({ sp_SymPolyHash *_t%d = sp_SymPolyHash_new(); ", th);
    if (freeze >= 0)
      buf_printf(b, "sp_SymPolyHash_set(_t%d, sp_sym_intern(\"freeze\"), sp_box_bool(%d)); ", th, freeze);
    else if (mode)
      buf_printf(b, "if (%s == 2 || %s == 3) sp_SymPolyHash_set(_t%d, sp_sym_intern(\"freeze\"), sp_box_bool(%s == 2)); ",
                 mode, mode, th, mode);
    buf_printf(b, "_t%d; })", th);
    return;
  }
  int kw = (t == TY_BOOL || t == TY_POLY) && copy_hook_freeze_kw(c, m, k);
  if (kw && freeze >= 0) {
    buf_printf(b, t == TY_POLY ? "sp_box_bool(%d)" : "%d", freeze);
    return;
  }
  if (k != m->rest_idx && (!m->pdefault || m->pdefault[k] < 0)) {
    unsupported_feature(c, id, "an initialize_copy with a second required parameter (dup and clone "
                               "hand it one argument: CRuby raises ArgumentError)");
    return;
  }
  if (!kw || !mode) {
    emit_arg_or_default(c, m, k, -1, b);
    return;
  }
  Buf pre = {0}, val = {0};
  CgPre sv = cg_pre_enter(&pre, 0);
  emit_arg_or_default(c, m, k, -1, &val);
  cg_pre_leave(sv);
  buf_printf(b, t == TY_POLY ? "(%s == 2 ? sp_box_bool(1) : %s == 3 ? sp_box_bool(0) : ({ "
                            : "(%s == 2 ? 1 : %s == 3 ? 0 : ({ ", mode, mode);
  buf_drain_to(&pre, b);
  buf_printf(b, "%s; }))", val.p ? val.p : "0");
  free(val.p);
}

/* Bind once in parameter order, inside the selected copy arm. A later
   default can read or update any earlier binding. No enclosing block
   belongs to the hook, even when the copy is itself a default. */
void emit_init_copy_call(Compiler *c, int id, Scope *m, const char *self, int pi, const char *arg0,
                         int freeze, const char *mode, Buf *b) {
  const char *nb = m->blk_param && *m->blk_param ? ", NULL" : "";
  if (m->nparams == 1) {
    buf_printf(b, "%s(%s, %s%s); ", mc_method(c, m), self, arg0, nb);
    return;
  }
  int uid = ++g_tmp, ren_base = g_ren.n;
  char (*names)[64] = sp_xcalloc((size_t)m->nparams, sizeof *names);
  buf_puts(b, "{ ");
  CgPre pre = cg_pre_enter(b, 0);
  ArmDflt saved = arm_dflt_proc_enter(self, m, "((sp_Proc *)NULL)");
  for (int k = 0; k < m->nparams; k++) {
    if (k == pi) {
      emit_pd_param_bind(c, m, k, uid, arg0, names[k], sizeof names[k]);
      continue;
    }
    Buf val = {0};
    emit_copy_hook_arg(c, id, m, k, freeze, mode, &val);
    if (val.p) emit_pd_param_bind(c, m, k, uid, val.p, names[k], sizeof names[k]);
    free(val.p);
  }
  emit_pd_cell_copyback(c, m, uid, names);
  g_ren.n = ren_base;
  arm_dflt_leave(saved);
  cg_pre_leave(pre);
  buf_printf(b, "%s(%s", mc_method(c, m), self);
  for (int k = 0; k < m->nparams; k++) if (*names[k]) buf_printf(b, ", %s", names[k]);
  buf_printf(b, "%s); } ", nb);
  free(names);
}

/* a bound String#between? / #clamp cannot hand sp_str_cmp_bytes as is; a
   boxed one (an Integer local under --int-overflow=promote) is converted at
   run time like the rest */
int str_cmp_bound_foreign(Compiler *c, int n) {
  TyKind t = repr_as_ty(c, n);
  NodeKind k = nt_kind(c->nt, n);
  return t == TY_POLY || k == NK_ArrayNode || k == NK_HashNode || (t != TY_STRING && !ty_is_unknown_or_void(t));
}

/* String#between?'s compare of the receiver _t<tv> with a String bound
   _t<tbnd>, which is NULL when the bound is nil: that is CRuby's comparison
   error, where the byte compare read it as "" and answered as if the bound
   were the empty String. */
static void emit_str_between_cmp(int tv, int tbnd, const char *op, Buf *b) {
  buf_printf(b, "(_t%d ? sp_str_cmp_bytes(_t%d, _t%d) %s 0"
                " : (sp_raise_cls(\"ArgumentError\", \"comparison of String with nil failed\"), FALSE))",
             tbnd, tv, tbnd, op);
}

/* See codegen_call_arms.h. */
int emit_main_text_call(Compiler *c, int id, Buf *b) {
  if (!cplan_main_text_call(c, id)) return 0;
  emit_text_conversion(c, id, repr_rendered(c, TY_STRING, 0), repr_rendered(c, repr_as_ty(c, id), native_handle_wanted(c, id)), CO_HOLD, "SPL(\"main\")", "main's display", b);
  return 1;
}

typedef enum { BO_SCALAR, BO_OPT, BO_BIGINT, BO_BOXED } BetweenOpndKind;
typedef struct { BetweenOpndKind kind; TyKind ty; int tmp; } BetweenOpnd;

/* Evaluate one between? operand inside the caller's statement expression
   (`g_pre = b`), preserving its raw representation (without raising on a nil
   receiver or nil/non-int bound yet) and GC-rooting heap values. */
static BetweenOpnd emit_between_bind_opnd(Compiler *c, int node, Repr r, TyKind t,
                                          int allow_bigint, int root, Buf *b) {
  BetweenOpnd o = { BO_BOXED, t, ++g_tmp };
  Buf eb = {0}, pre = {0};
  Buf *saved_pre = cg_pre_capture(&pre);
  if (allow_bigint && r.big) {
    o.kind = BO_BIGINT;
    emit_expr(c, node, &eb);
    cg_pre_restore(saved_pre);
    buf_drain_to(&pre, b);
    buf_printf(b, "sp_Bigint *_t%d = %s; ", o.tmp, eb.p ? eb.p : "NULL");
    if (root) { emit_gc_root_tmp(c, TY_BIGINT, o.tmp, b); buf_puts(b, " "); }
  } else if (oint_kind(t) && (r.kind == RK_OPT || cmp_operand_may_be_nil(c, node))) {
    o.kind = BO_OPT;
    emit_oint_expr(c, node, t, &eb);
    cg_pre_restore(saved_pre);
    buf_drain_to(&pre, b);
    buf_printf(b, "%s _t%d = %s; ", oint_ctype(t), o.tmp, eb.p ? eb.p : oint_nil(t));
  } else if (r.kind == RK_SCALAR && ty_is_int_or_float(t) && !r.big) {
    o.kind = BO_SCALAR;
    emit_scalar_operand(c, node, t == TY_FLOAT ? "SP_FLT(0.0)" : "0", &eb);
    cg_pre_restore(saved_pre);
    buf_drain_to(&pre, b);
    emit_ctype(c, t, b);
    buf_printf(b, " _t%d = %s; ", o.tmp, eb.p ? eb.p : "0");
  } else {
    emit_boxed(c, node, &eb);
    cg_pre_restore(saved_pre);
    buf_drain_to(&pre, b);
    buf_printf(b, "sp_RbVal _t%d = %s; ", o.tmp, eb.p ? eb.p : "sp_box_nil()");
    if (root) { emit_gc_root_tmp(c, TY_POLY, o.tmp, b); buf_puts(b, " "); }
  }
  free(eb.p);
  return o;
}

static void emit_between_cmp_bigint(Compiler *c, int tv, int arg, BetweenOpnd o, const char *op, Buf *b) {
  if (o.kind == BO_BIGINT) {
    if (!recv_never_nil(c, arg))
      buf_printf(b, "(_t%d ? sp_bigint_cmp(_t%d, _t%d) %s 0"
                    " : (sp_raise_cls(\"ArgumentError\", \"comparison of Integer with nil failed\"), FALSE))",
                 o.tmp, tv, o.tmp, op);
    else
      buf_printf(b, "sp_bigint_cmp(_t%d, _t%d) %s 0", tv, o.tmp, op);
  } else if (o.kind == BO_SCALAR && o.ty == TY_INT) {
    buf_printf(b, "sp_bigint_cmp(_t%d, sp_bigint_new_int(_t%d)) %s 0", tv, o.tmp, op);
  } else if (o.kind == BO_SCALAR && o.ty == TY_FLOAT) {
    buf_printf(b, "sp_poly_cmp_ck(sp_box_bigint(_t%d), sp_box_float(_t%d)) %s 0", tv, o.tmp, op);
  } else if (o.kind == BO_OPT && o.ty == TY_INT) {
    buf_printf(b, "(_t%d.nil ? (sp_raise_cls(\"ArgumentError\", \"comparison of Integer with nil failed\"), FALSE)"
                  " : sp_bigint_cmp(_t%d, sp_bigint_new_int(_t%d.v)) %s 0)",
               o.tmp, tv, o.tmp, op);
  } else if (o.kind == BO_OPT) {
    buf_printf(b, "(_t%d.nil ? (sp_raise_cls(\"ArgumentError\", \"comparison of Integer with nil failed\"), FALSE)"
                  " : sp_poly_cmp_ck(sp_box_bigint(_t%d), sp_box_float(_t%d.v)) %s 0)",
               o.tmp, tv, o.tmp, op);
  } else {
    buf_printf(b, "sp_poly_cmp_ck(sp_box_bigint(_t%d), _t%d) %s 0", tv, o.tmp, op);
  }
}

static void emit_between_cmp_scalar_val(int tv, TyKind rt, int otmp, TyKind oty, int opt, const char *op, Buf *b) {
  const char *sfx = opt ? ".v" : "";
  if (rt == TY_INT && oty == TY_FLOAT) {
    buf_printf(b, "({ int _c = sp_int_flt_cmp(_t%d, _t%d%s); "
                  "_c == 2 ? (sp_poly_cmp_fail(sp_box_int(_t%d), sp_box_float(_t%d%s)), FALSE) : (_c %s 0); })",
               tv, otmp, sfx, tv, otmp, sfx, op);
  } else if (rt == TY_FLOAT && oty == TY_INT) {
    const char *rev = op[0] == '<' ? ">=" : "<=";
    buf_printf(b, "({ int _c = sp_int_flt_cmp(_t%d%s, _t%d); "
                  "_c == 2 ? (sp_poly_cmp_fail(sp_box_float(_t%d), sp_box_int(_t%d%s)), FALSE) : (_c %s 0); })",
               otmp, sfx, tv, tv, otmp, sfx, rev);
  } else if (rt == TY_FLOAT && oty == TY_FLOAT) {
    buf_printf(b, "((_t%d != _t%d || _t%d%s != _t%d%s) "
                  "? (sp_poly_cmp_fail(sp_box_float(_t%d), sp_box_float(_t%d%s)), FALSE) : (_t%d %s _t%d%s))",
               tv, tv, otmp, sfx, otmp, sfx, tv, otmp, sfx, tv, op, otmp, sfx);
  } else {
    buf_printf(b, "(_t%d %s _t%d%s)", tv, op, otmp, sfx);
  }
}

static void emit_between_cmp_scalar(int tv, TyKind rt, BetweenOpnd o, const char *op, Buf *b) {
  if (o.kind == BO_SCALAR) {
    emit_between_cmp_scalar_val(tv, rt, o.tmp, o.ty, 0, op, b);
  } else if (o.kind == BO_OPT) {
    buf_printf(b, "(_t%d.nil ? (sp_raise_cls(\"ArgumentError\", \"comparison of %s with nil failed\"), FALSE) : ",
               o.tmp, rt == TY_FLOAT ? "Float" : "Integer");
    emit_between_cmp_scalar_val(tv, rt, o.tmp, o.ty, 1, op, b);
    buf_puts(b, ")");
  } else {
    buf_printf(b, "sp_poly_cmp_ck(%s(_t%d), _t%d) %s 0",
               rt == TY_FLOAT ? "sp_box_float" : "sp_box_int", tv, o.tmp, op);
  }
}

static void emit_between_pre_bind(Compiler *c, int node, TyKind rt, int boxed, int tmp) {
  Buf eb = {0};
  if (boxed) emit_boxed(c, node, &eb);
  else eb = expr_buf(c, node);
  emit_indent(g_pre, g_indent);
  if (boxed) buf_puts(g_pre, "sp_RbVal");
  else emit_ctype(c, rt, g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", tmp, eb.p ? eb.p : "");
  free(eb.p);
  emit_pre_root(c, boxed ? TY_POLY : rt, tmp);
}

static int emit_between_arm(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  if (argc != 2) return 0;
  if (emit_delegate_undef_arm(c, id, recv, argc, argv, b)) return 1;
  Repr r0 = repr_of(c, argv[0]), r1 = repr_of(c, argv[1]);
  TyKind t0 = r0.as_ty, t1 = r1.as_ty;
  /* String receiver with a foreign or boxed bound: evaluate receiver and both
     bounds up front in Ruby order, leaving only conversions/refusals inside `&&`
     so a false `self >= lo` never converts `hi`. */
  if (rt == TY_STRING && (str_cmp_bound_foreign(c, argv[0]) || str_cmp_bound_foreign(c, argv[1]) ||
                          t0 == TY_POLY || t1 == TY_POLY)) {
    int tv = ++g_tmp, tb[2], tc[2], isstr[2];
    for (int i = 0; i < 2; i++) { tb[i] = ++g_tmp; tc[i] = ++g_tmp; }
    buf_printf(b, "({ const char *_t%d = ", tv); emit_expr(c, recv, b);
    buf_puts(b, "; "); emit_gc_root_tmp(c, TY_STRING, tv, b); buf_puts(b, " ");
    for (int i = 0; i < 2; i++) {
      isstr[i] = (i == 0 ? t0 : t1) == TY_STRING;
      if (isstr[i]) {
        buf_printf(b, "const char *_t%d = ", tb[i]); emit_expr(c, argv[i], b);
        buf_puts(b, "; "); emit_gc_root_tmp(c, TY_STRING, tb[i], b); buf_puts(b, " ");
      }
      else emit_root_boxed_node(c, argv[i], tb[i], " ", b);
    }
    if (!recv_never_nil(c, recv)) { nil_recv_check("between?", tv, b); buf_puts(b, " "); }
    buf_puts(b, "(");
    for (int i = 0; i < 2; i++) {
      const char *op = i == 0 ? ">=" : "<=";
      if (i) buf_puts(b, " && ");
      if (isstr[i]) { emit_str_between_cmp(tv, tb[i], op, b); continue; }
      buf_printf(b, "({ const char *_t%d = ", tc[i]);
      emit_str_cmp_conv(c, argv[i], tb[i], b);
      buf_printf(b, "; _t%d ? sp_str_cmp_bytes(_t%d, _t%d) %s 0"
                    " : sp_str_cmp_other(_t%d, _t%d, %d) %s 0; })",
                 tc[i], tv, tc[i], op, tv, tb[i],
                 repr_of(c, argv[i]).kind == RK_BOXED || str_cmp_conv_shape(c, argv[i]), op);
    }
    buf_puts(b, "); })");
    return 1;
  }
  /* Plain String receiver: evaluate receiver and both bounds up front in order,
     rooting values that survive a later potentially-allocating operand. */
  if (rt == TY_STRING) {
    int tv = ++g_tmp, tlo = ++g_tmp, thi = ++g_tmp;
    int alo = operand_may_allocate(c, argv[0]), ahi = operand_may_allocate(c, argv[1]);
    buf_printf(b, "({ const char *_t%d = ", tv); emit_expr(c, recv, b); buf_puts(b, "; ");
    if (alo || ahi) { emit_gc_root_tmp(c, TY_STRING, tv, b); buf_puts(b, " "); }
    buf_printf(b, "const char *_t%d = ", tlo); emit_expr(c, argv[0], b); buf_puts(b, "; ");
    if (ahi) { emit_gc_root_tmp(c, TY_STRING, tlo, b); buf_puts(b, " "); }
    buf_printf(b, "const char *_t%d = ", thi); emit_expr(c, argv[1], b); buf_puts(b, "; ");
    if (!recv_never_nil(c, recv)) { nil_recv_check("between?", tv, b); buf_puts(b, " "); }
    buf_puts(b, "(");
    emit_str_between_cmp(tv, tlo, ">=", b);
    buf_puts(b, " && ");
    emit_str_between_cmp(tv, thi, "<=", b);
    buf_puts(b, "); })");
    return 1;
  }
  /* Bignum receiver or Integer receiver with a Bignum bound: evaluate receiver
     and both bounds up front in Ruby order (preserving nullable representations
     and GC roots inside `({ ... })`), check a nullable receiver after both
     bounds run, then convert and compare each bound lazily inside `&&`. */
  if (rt == TY_BIGINT || (rt == TY_INT && (r0.big || r1.big))) {
    Repr rr = repr_of(c, recv);
    buf_puts(b, "({ ");
    BetweenOpnd rv = emit_between_bind_opnd(c, recv, rr, rt, 1, 1, b);
    BetweenOpnd lo = emit_between_bind_opnd(c, argv[0], r0, t0, 1, 1, b);
    BetweenOpnd hi = emit_between_bind_opnd(c, argv[1], r1, t1, 1, 1, b);
    int tv;
    if (rv.kind == BO_BIGINT) {
      if (!recv_never_nil(c, recv)) { nil_recv_check("between?", rv.tmp, b); buf_puts(b, " "); }
      tv = rv.tmp;
    } else if (rv.kind == BO_OPT) {
      tv = ++g_tmp;
      buf_printf(b, "sp_Bigint *_t%d = sp_bigint_new_int(%s(_t%d, \"between?\")); ",
                 tv, oint_val(rt), rv.tmp);
      emit_gc_root_tmp(c, TY_BIGINT, tv, b); buf_puts(b, " ");
    } else {
      tv = ++g_tmp;
      buf_printf(b, "sp_Bigint *_t%d = sp_bigint_new_int(_t%d); ", tv, rv.tmp);
      emit_gc_root_tmp(c, TY_BIGINT, tv, b); buf_puts(b, " ");
    }
    buf_puts(b, "(");
    emit_between_cmp_bigint(c, tv, argv[0], lo, ">=", b);
    buf_puts(b, " && ");
    emit_between_cmp_bigint(c, tv, argv[1], hi, "<=", b);
    buf_puts(b, "); })");
    return 1;
  }
  /* Integer/Float with Rational/poly bound, or Symbol with non-Symbol bound:
     box all operands and compare via sp_poly_cmp_ck (#3232). */
  if ((ty_is_int_or_float(rt) &&
       (t0 == TY_RATIONAL || t1 == TY_RATIONAL || t0 == TY_POLY || t1 == TY_POLY)) ||
      (rt == TY_SYMBOL && (t0 != TY_SYMBOL || t1 != TY_SYMBOL))) {
    int ts = hoist_boxed_rooted(c, recv);
    int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
    buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)",
               ts, tlo, ts, thi);
    return 1;
  }
  if (ty_is_numeric(rt)) {
    Repr rr = repr_of(c, recv);
    buf_puts(b, "({ ");
    /* Evaluate receiver and both bounds up front in Ruby order inside `({ ... })`,
       preserving nullable representations so a nil receiver raises only after
       both bounds run and an unused nil upper bound never raises (#4567). */
    BetweenOpnd rv = emit_between_bind_opnd(c, recv, rr, rt, 0, 1, b);
    BetweenOpnd lo = emit_between_bind_opnd(c, argv[0], r0, t0, 0, 1, b);
    BetweenOpnd hi = emit_between_bind_opnd(c, argv[1], r1, t1, 0, 1, b);
    int tv = rv.tmp;
    if (rv.kind == BO_OPT) {
      tv = ++g_tmp;
      emit_ctype(c, rt, b);
      buf_printf(b, " _t%d = %s(_t%d, \"between?\"); ", tv, oint_val(rt), rv.tmp);
    }
    buf_puts(b, "(");
    emit_between_cmp_scalar(tv, rt, lo, ">=", b);
    buf_puts(b, " && ");
    emit_between_cmp_scalar(tv, rt, hi, "<=", b);
    buf_puts(b, "); })");
    return 1;
  }
  /* Comparable#between? on a poly receiver (or Comparable Hash) (#3170). */
  if ((rt == TY_POLY || (ty_is_hash(rt) && cplan_hash_comparable(c))) && !user_defines_or_reads(c, name)) {
    int ts = hoist_boxed_rooted(c, recv);
    int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
    /* (boxed where the call is: the builtin's part of a dispatch beside a program's Object#between?) */
    int boxed = repr_of(c, id).kind == RK_BOXED;
    buf_printf(b, "%s(sp_poly_recv_ck(_t%d, \"%s\"), "
                  "sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)%s",
               boxed ? "sp_box_bool(" : "", ts, name, ts, tlo, ts, thi, boxed ? ")" : "");
    c->args_in_call = recv;
    return 1;
  }
  /* Comparable user object with `<=>` (or Object's `<=>`). */
  if (ty_is_object(rt) && !call_answers(c, id, ty_object_class(rt), name, 0, NULL)) {
    int cid_b = ty_object_class(rt);
    int und_b = cplan_undef_at(c, id, cid_b, name);
    int between_undef = und_b > 0 || (und_b < 0 && cplan_undef_stops(c, id, cid_b, name));
    int between_sub = !cplan_builtin_call(c, id) && comp_subclass_answers(c, cid_b, name);
    MethodLookup ml_b = { .def_class = -1 };
    int mi_b = (!between_undef && !between_sub && class_is_comparable(c, cid_b))
               ? cplan_implied_target(c, id, recv, cid_b, "<=>", 0, &ml_b) : -1;
    int defcls_b = ml_b.def_class;
    if (mi_b >= 0 && user_cmp_invalid_ret(c, id, recv, cid_b) != TY_UNKNOWN)
      unsupported_feature(c, id, "Comparable operator on an object whose #<=> returns a non-Integer (protocol requires Integer or nil)");
    int obj_cmp_b = mi_b < 0 && !between_undef && !between_sub && class_is_comparable(c, cid_b);
    int boxed_bound = r0.kind == RK_BOXED || r0.untyped || r1.kind == RK_BOXED || r1.untyped;
    if ((mi_b >= 0 && (user_cmp_needs_check(c, id, recv, cid_b) || c->classes[cid_b].ary_str ||
                       c->scopes[mi_b].nparams != 1 || boxed_bound)) || obj_cmp_b) {
      int ts = hoist_boxed_rooted(c, recv);
      int tlo = hoist_boxed_rooted(c, argv[0]), thi = hoist_boxed_rooted(c, argv[1]);
      buf_printf(b, "(sp_poly_cmp_ck(_t%d, _t%d) >= 0 && sp_poly_cmp_ck(_t%d, _t%d) <= 0)",
                 ts, tlo, ts, thi);
      return 1;
    }
    if (mi_b >= 0) {
      int ts = ++g_tmp, tlo = ++g_tmp, thi = ++g_tmp;
      const char *cname = c->classes[defcls_b].c_name;
      Scope *cmp_sc = &c->scopes[mi_b];
      LocalVar *cp0 = cmp_sc->nparams > 0 && cmp_sc->pnames[0]
                      ? scope_local(cmp_sc, cmp_sc->pnames[0]) : NULL;
      int arg_poly = cp0 && cp0->type == TY_POLY;
      emit_between_pre_bind(c, recv, rt, 0, ts);
      emit_between_pre_bind(c, argv[0], rt, arg_poly, tlo);
      emit_between_pre_bind(c, argv[1], rt, arg_poly, thi);
      const char *cmp_fn = mc_method(c, cmp_sc);
      buf_printf(b, "(%s((sp_%s *)_t%d, _t%d) >= 0 && %s((sp_%s *)_t%d, _t%d) <= 0)",
                 cmp_fn, cname, ts, tlo, cmp_fn, cname, ts, thi);
      return 1;
    }
  }
  return 0;
}

static int emit_object_id_arm(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, TyKind rt) {
  if (!is_object_id_name(name) || recv < 0 || argc != 0 ||
      (ty_is_object(rt) && call_answers(c, id, ty_object_class(rt), name, 0, NULL)) ||
      cplan_boxed_own_call(c, id))
    return 0;
  /* a nullable Integer or Float whose nil flag is set is nil, whose id is nil's */
  if (ty_is_int_or_float(rt) && repr_has_opt(c, recv)) {
    char ref[24];
    buf_puts(b, "({ "); emit_sentinel_bind(c, rt, recv, ref, sizeof ref, b);
    emit_slot_truthy(rt, ref, b);
    if (rt == TY_INT) buf_printf(b, " ? (sp_int)(2*(uintptr_t)%s.v+1) : SP_NIL_OBJECT_ID; })", ref);
    else buf_printf(b, " ? sp_rbval_hash_key(sp_box_float(%s.v)) : SP_NIL_OBJECT_ID; })", ref);
  }
  /* (2n+1 in unsigned arithmetic: an Integer past half the range would overflow signed product) */
  else if (rt == TY_INT) { buf_puts(b, "((sp_int)(2*(uintptr_t)("); emit_expr(c, recv, b); buf_puts(b, ")+1))"); }
  else if (rt == TY_SYMBOL) { buf_puts(b, "SP_SYM_OBJECT_ID("); emit_expr(c, recv, b); buf_puts(b, ")"); }
  else if (rt == TY_NIL) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), SP_NIL_OBJECT_ID)"); }
  else if (rt == TY_BOOL) { buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") ? SP_TRUE_OBJECT_ID : SP_FALSE_OBJECT_ID)"); }
  else if (rt == TY_CLASS) {
    buf_puts(b, "sp_poly_object_id(sp_box_class("); emit_expr(c, recv, b); buf_puts(b, "))");
  }
  else if (rt == TY_POLY) {
    int boxed_ans = repr_of(c, id).kind == RK_BOXED;
    buf_puts(b, boxed_ans ? "sp_box_int(sp_poly_object_id(" : "sp_poly_object_id(");
    emit_expr(c, recv, b);
    buf_puts(b, boxed_ans ? "))" : ")");
  }
  else if (ty_is_string(rt) || (comp_recv_type(c, recv) == TY_STRING && repr_of(c, recv).may_nil)) {
    buf_puts(b, "sp_poly_object_id("); emit_boxed(c, recv, b); buf_puts(b, ")");
  }
  /* unboxed value structs have no identity: derive a stable Integer from value hash */
  else if (rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_RANGE || rt == TY_FLOAT_RANGE ||
           rt == TY_STR_RANGE || rt == TY_TIME || rt == TY_FLOAT) {
    buf_puts(b, "sp_rbval_hash_key("); emit_boxed(c, recv, b); buf_puts(b, ")");
  }
  else { buf_puts(b, "sp_identity_object_id("); emit_expr(c, recv, b); buf_puts(b, ")"); }
  return 1;
}

static int emit_hash_identity_arm(Compiler *c, int id, Buf *b, const char *name, int recv, int argc, TyKind rt) {
  if (!is_hash_name(name) || recv < 0 || argc != 0) return 0;
  /* builtin_only Object#hash (super) on a non-Struct program object: pointer identity */
  if (ty_is_object(rt) && cplan_builtin_call(c, id) && !c->classes[ty_object_class(rt)].is_struct) {
    buf_puts(b, repr_opt_producer(c, id) ? "sp_oint_of((sp_int)(uintptr_t)(" : "((sp_int)(uintptr_t)(");
    emit_expr(c, recv, b);
    buf_puts(b, "))");
    return 1;
  }
  if (rt == TY_POLY && cplan_boxed_own_call(c, id)) return 0;
  if (rt == TY_MATCHDATA) return 0;   /* MatchData has a dedicated content hash (#3014) */
  if (ty_is_object(rt) &&
      (call_answers(c, id, ty_object_class(rt), name, 0, NULL) || c->classes[ty_object_class(rt)].is_struct))
    return 0;
  int opt = repr_opt_producer(c, id);
  if (opt) buf_puts(b, "sp_oint_of(");
  buf_puts(b, "sp_rbval_hash_key("); emit_boxed(c, recv, b); buf_puts(b, ")");
  if (opt) buf_puts(b, ")");
  return 1;
}

static int emit_nil_p_and_empty_lit_arm(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                        const char *name, int recv, int argc, const int *argv,
                                        TyKind rt, int is_nil_p) {
  if (recv < 0) return 0;
  /* nil? on a string: a nullable string carries NULL; stage-2 builtin-op row */
  if (rt == TY_STRING && emit_builtin_op_stage(c, id, recv, rt, name, 2, b)) return 1;
  if (argc == 0 && is_nil_p) {
    if (oint_kind(rt)) {
      if (repr_has_opt(c, recv)) { buf_puts(b, "(("); emit_oint_expr(c, recv, rt, b); buf_puts(b, ").nil)"); }
      else { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)"); }
      return 1;
    }
    if (ty_is_array(rt) || ty_is_hash(rt) ||
        rt == TY_FIBER || rt == TY_PROC || rt == TY_CURRY || rt == TY_RANDOM ||
        rt == TY_METHOD || rt == TY_IO || rt == TY_TIME ||
        rt == TY_MATCHDATA || rt == TY_REGEX || rt == TY_EXCEPTION || rt == TY_BIGINT) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == NULL)");
      return 1;
    }
    if (rt == TY_SYMBOL) {
      buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == (sp_sym)-1)");
      return 1;
    }
    if (rt == TY_RANGE || rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_BOOL || rt == TY_CLASS) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)");
      return 1;
    }
  }
  NodeKind rk = nt_kind(nt, recv);
  /* predicates and counts on an empty array literal fold to constants */
  if (rk == NK_ArrayNode) {
    int n = 0; nt_arr(nt, recv, "elements", &n);
    if (n == 0) {
      static const ObjArm empty_ary_arms[] = {
        {"count",  1, 0, 1, "0"},
        {"all?",   1, 0, 1, "1"},
        {"none?",  1, 0, 1, "1"},
        {"any?",   1, 0, 1, "0"},
        {"one?",   1, 0, 1, "0"},
        {"nil?",   1, 0, 0, "0"},
        {"empty?", 1, 0, 0, "1"},
      };
      const ObjArm *ea = OBJ_ARM_FIND(empty_ary_arms, name, argc);
      if (ea) { buf_puts(b, ea->lit); return 1; }
    }
  }
  /* folds on an empty hash literal */
  if (nt_type(nt, recv) && nt_is_hash_kind(rk)) {
    int n = 0; nt_arr(nt, recv, "elements", &n);
    if (n == 0) {
      enum { EH_LIT = 1, EH_TO_H, EH_SUM, EH_MINMAX };
      static const ObjArm empty_hash_arms[] = {
        {"nil?",    EH_LIT,    0, 0, "0"},
        {"frozen?", EH_LIT,    0, 0, "0"},
        {"any?",    EH_LIT,    0, 0, "0"},
        {"empty?",  EH_LIT,    0, 0, "1"},
        {"min",     EH_LIT,    0, 0, "sp_box_nil()"},          /* empty: nil (#2406) */
        {"max",     EH_LIT,    0, 0, "sp_box_nil()"},          /* empty: nil (#2406) */
        {"to_h",    EH_TO_H,   0, 0, "sp_StrPolyHash_new()"},  /* {}.to_h == {} (#2410) */
        {"sum",     EH_SUM,    0, 1, NULL},
        {"minmax",  EH_MINMAX, 0, 0, NULL},
      };
      const ObjArm *eh = OBJ_ARM_FIND(empty_hash_arms, name, argc);
      if (eh) {
        switch (eh->op) {
        case EH_LIT:
          buf_puts(b, eh->lit);
          return 1;
        case EH_TO_H:
          if (nt_ref(nt, id, "block") < 0) { buf_puts(b, eh->lit); return 1; }
          break;
        case EH_SUM:
          if (nt_ref(nt, id, "block") < 0) {
            int hst_boxed = repr_of(c, id).kind == RK_BOXED;
            if (argc == 0) buf_puts(b, hst_boxed ? "sp_box_int(0)" : "0");
            else if (hst_boxed) emit_boxed(c, argv[0], b);
            else emit_expr(c, argv[0], b);
            return 1;
          }
          break;
        case EH_MINMAX: {
          int t2 = ++g_tmp;
          buf_puts(b, "({ "); emit_root_new(b, "sp_PolyArray", t2, " ");
          buf_printf(b, "sp_PolyArray_push(_t%d, sp_box_nil()); sp_PolyArray_push(_t%d, sp_box_nil()); _t%d; })",
                     t2, t2, t2);
          return 1;
        }
        }
      }
      if (argc == 1 && is_kind_query(name)) {
        char hq[192];
        int hci = -1;
        const char *cn = isa_match_class(c, argv[0], hq, sizeof hq, &hci);
        int is_h = cn && builtin_core_class_slot(cn) == CORE_HASH && (hci < 0 || class_is_builtin_class_reopen(c, hci));
        buf_puts(b, is_h ? "1" : "0");
        return 1;
      }
    }
  }
  return 0;
}

static int emit_class_case_eq_arm(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                  const char *name, int recv, int argc, const int *argv, TyKind rt) {
  (void)id;
  if (recv < 0 || argc != 1 || !is_case_eq(name) || !nt_type(nt, recv)) return 0;
  /* a constant holding a value (`M = Object.new; def M.===`, `R = 1..3`) is that value's #=== */
  if (rt != TY_CLASS && rt != TY_UNKNOWN) return 0;
  NodeKind rk = nt_kind(nt, recv);
  int ok = rk == NK_ConstantReadNode || (rk == NK_ConstantPathNode && nt_ref(nt, recv, "parent") < 0);
  if (!ok && rk == NK_ConstantPathNode) {
    char prq[192];
    const char *prn = const_node_builtin_name(c, recv);
    if (!prn) prn = isa_const_qualname(nt, recv, prq, sizeof prq);
    /* (Enumerator::Chain has no id, only a name) */
    ok = prn && (builtin_class_id(prn) != 0 || is_builtin_exception_name(prn) || builtin_enumerator_flag_field(prn));
  }
  if (!ok) return 0;
  char rq[192];
  int rci = -1;
  const char *cn = isa_match_class(c, recv, rq, sizeof rq, &rci);
  if (!cn) return 0;
  Repr at2r = repr_of(c, argv[0]);
  TyKind at2 = at2r.as_ty;
  /* An IO's handle tells its class (IO, File, a socket, a File::Stat, or nil
     when it is NULL) at run time, so it is asked, as is_a? asks it. Before
     the nullable test, which knows only IO and nil. A module the program
     mixes into a builtin asks the class machinery. */
  if (at2 == TY_IO && at2r.kind != RK_BOXED) {
    if (rci >= 0 && builtin_reopen_includes_module(c, rci)) {
      g_cgp.needs_class_machinery = 1;
      buf_puts(b, "sp_poly_is_a("); emit_boxed(c, argv[0], b); buf_puts(b, ", ");
      emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    if (rci < 0 || class_is_builtin_class_reopen(c, rci) || class_is_builtin_module_reopen(c, rci)) {
      buf_puts(b, "sp_io_is_a("); emit_expr(c, argv[0], b); buf_printf(b, ", \"%s\")", cn);
      return 1;
    }
  }
  if (emit_scalar_class_test(c, argv[0], at2, cn, rci, 0, b)) return 1;
  NodeKind ak = nt_kind(nt, argv[0]);
  int is_builtin_open = rci < 0 || class_is_builtin_class_reopen(c, rci);
  if (is_immediate_class_name(cn) && is_builtin_open) {
    int yn = -1, cslot = builtin_core_class_slot(cn);
    if (cslot == CORE_NILCLASS && at2 == TY_CLASS && !nt_is_const_ref_kind(ak)) {
      buf_puts(b, "sp_class_nil_p("); emit_expr(c, argv[0], b); buf_puts(b, ")");
      return 1;
    }
    if (cslot == CORE_NILCLASS)
      yn = (at2 == TY_NIL || ak == NK_NilNode) ? 1 :
           (at2 != TY_POLY && at2 != TY_EXCEPTION && !ty_is_object(at2) ? 0 : -1);
    else if (cslot == CORE_TRUECLASS)
      yn = (ak == NK_TrueNode) ? 1 : (ak == NK_FalseNode) ? 0 : (at2 != TY_BOOL && at2 != TY_POLY ? 0 : -1);
    else
      yn = (ak == NK_FalseNode) ? 1 : (ak == NK_TrueNode) ? 0 : (at2 != TY_BOOL && at2 != TY_POLY ? 0 : -1);
    if (yn >= 0) { buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_printf(b, "), %d)", yn); return 1; }
  }
  if (at2 == TY_EXCEPTION && (is_exc_name(cn) || is_builtin_class_name(cn))) {
    const char *en = (rci >= 0 && !class_is_builtin_reopen(c, rci)) ? class_ruby_name(c, rci) : cn;
    buf_puts(b, "sp_exc_is_a("); emit_expr(c, argv[0], b);
    buf_printf(b, ", \"%s\")", en ? en : cn);
    return 1;
  }
  if (at2 == TY_METHOD && at2r.kind != RK_BOXED && is_builtin_open &&
      (sp_streq(cn, "Method") || sp_streq(cn, "UnboundMethod"))) {
    int tm = ++g_tmp;
    buf_printf(b, "({ sp_BoundMethod *_t%d = ", tm); emit_expr(c, argv[0], b);
    buf_printf(b, "; (sp_bool)(_t%d && %s_t%d->unbound); })",
               tm, sp_streq(cn, "UnboundMethod") ? "" : "!", tm);
    return 1;
  }
  if ((at2 == TY_MUTEX || at2 == TY_QUEUE) && at2r.kind != RK_BOXED && is_builtin_open) {
    const char *qn = !strncmp(cn, "Thread::", 8) && is_thread_class_name(cn + 8) ? cn + 8 : cn;
    if (at2 == TY_MUTEX && (sp_streq(qn, "Mutex") || (sp_streq(qn, "Monitor") && sp_feature_enabled("monitor")))) {
      buf_puts(b, "sp_mutex_is_monitor("); emit_expr(c, argv[0], b);
      buf_printf(b, ", %d)", sp_streq(qn, "Monitor") ? 1 : 0);
      return 1;
    }
    if (at2 == TY_QUEUE && is_queue_class_name(qn)) {
      buf_puts(b, "sp_queue_is_sized("); emit_expr(c, argv[0], b);
      buf_printf(b, ", %d)", sp_streq(qn, "Queue") ? -1 : 1);
      return 1;
    }
  }
  /* a Chain, a Product and an ArithmeticSequence are Enumerators told apart by a flag, as is_a? asks it */
  const char *fld = at2 == TY_ENUMERATOR && at2r.kind != RK_BOXED && is_builtin_open
                      ? builtin_enumerator_flag_field(rci >= 0 ? class_ruby_name(c, rci) : cn) : NULL;
  if (fld) {
    int te = ++g_tmp;
    buf_printf(b, "({ sp_Enumerator *_t%d = ", te); emit_expr(c, argv[0], b);
    buf_printf(b, "; (sp_bool)(_t%d && _t%d->%s); })", te, te, fld);
    return 1;
  }
  int yes = ty_matches_class(c, at2, cn, rci, 0);
  if (yes >= 0) {
    buf_puts(b, "((void)("); emit_expr_for_effect(c, argv[0], b); buf_printf(b, "), %d)", yes);
    return 1;
  }
  if (ty_is_object(at2) || (rci >= 0 && at2r.kind != RK_BOXED && builtin_reopen_includes_module(c, rci))) {
    g_cgp.needs_class_machinery = 1;
    buf_puts(b, "sp_poly_is_a("); emit_boxed(c, argv[0], b); buf_puts(b, ", ");
    emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  if (at2r.kind == RK_BOXED) {
    int tv = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, argv[0], b); buf_printf(b, "; ");
    char v[32]; snprintf(v, sizeof v, "_t%d", tv);
    emit_poly_isa_test(c, cn, rci, v, 0, b);
    buf_puts(b, "; })");
    return 1;
  }
  return 0;
}

/* between?, object_id / __id__, hash, nil? and === on a receiver whose kind decides them */
int emit_call_identity_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  enum { IDOP_NONE = 0, IDOP_BETWEEN, IDOP_NIL_P };
  static const ObjNameOp id_ops[] = {
    {"between?", IDOP_BETWEEN},
    {"nil?",     IDOP_NIL_P},
  };
  uint8_t idop = OBJ_NAME_OP(id_ops, name);
  if (idop == IDOP_BETWEEN && emit_between_arm(c, id, b, name, recv, argc, argv, rt)) return 1;
  if (emit_object_id_arm(c, id, b, name, recv, argc, rt)) return 1;
  if (emit_hash_identity_arm(c, id, b, name, recv, argc, rt)) return 1;
  if (emit_nil_p_and_empty_lit_arm(c, id, b, nt, name, recv, argc, argv, rt, idop == IDOP_NIL_P)) return 1;
  if (emit_class_case_eq_arm(c, id, b, nt, name, recv, argc, argv, rt)) return 1;
  return 0;
}

/* Whether a block run on a value with no instance variable layout reads
   its self: a `self` or a call with no receiver, which dispatches on it.
   Its instance variables read nil there and do not read the value. */
static int ie_value_body_reads_self(const NodeTable *nt, int id) {
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_SelfNode || (k == NK_CallNode && nt_ref(nt, id, "receiver") < 0)) return 1;
  int nr = nt_num_refs(nt, id);
  for (int i = 0; i < nr; i++)
    if (ie_value_body_reads_self(nt, nt_ref_at(nt, id, i))) return 1;
  int na = nt_num_arrs(nt, id);
  for (int i = 0; i < na; i++) {
    int n = 0; const int *ids = nt_arr_at(nt, id, i, &n);
    for (int j = 0; j < n; j++)
      if (ie_value_body_reads_self(nt, ids[j])) return 1;
  }
  return 0;
}

/* Whether the boxed receiver of instance_exec's non-object splice is a
   heap value nothing else holds: a value that boxes as an immediate (an
   Integer, a Float, a Symbol, true/false, nil, a Class) is not; a by-value
   kind (a Range, a Time) boxes into a new object; any other is fresh when
   its expression can allocate and no variable holds it. */
static int ie_value_box_fresh(Compiler *c, int recv, TyKind t) {
  if (t == TY_UNKNOWN || t == TY_VOID || t == TY_NIL || t == TY_INT || t == TY_FLOAT ||
      t == TY_SYMBOL || t == TY_BOOL || t == TY_CLASS) return 0;
  if (!needs_root(t)) return 1;
  return operand_may_allocate(c, recv) && !expr_is_held_ref(c, recv);
}

/* The node whose split (emit_ie_own_split) is being written, and which
   side: 1 the class-id dispatch, 2 the builtin's splice */
static int g_ie_split_node = -1, g_ie_split_side = 0;
/* Is id's split writing the builtin's side? */
int ie_split_builtin_side(int id) { return g_ie_split_node == id && g_ie_split_side == 2; }
/* `o.instance_exec(v) { }` on a boxed receiver that may be an instance of
   a class defining instance_exec itself (cplan_ie_poly_own): that class's
   method through the class-id dispatch, and the builtin's splice for any
   other value, the receiver read once and the value boxed. Without the
   split the splice answered for every value, and the class's own method
   was never called. */
static int emit_ie_own_split(Compiler *c, int id, int recv, Buf *b) {
  int tv = hoist_boxed_rooted(c, recv), tr = ++g_tmp;
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tr, NULL, "\n");
  const char *name = nt_str(c->nt, id, "name");
  int all_own = cplan_ie_poly_all_own(c, id), plain = cplan_ie_plain(c, id);
  Buf cond = {0}, obj_cond = {0}, bi_cond = {0};
  int n_obj = 0, n_bi = 0;
  if (!all_own) {
    char vref[32];
    snprintf(vref, sizeof vref, "_t%d", tv);
    int nk = 0;
    const int *ks = cplan_ie_own_cands(c, name, &nk);
    for (int q = 0; q < nk; q++) {
      int k = ks[q];
      if (cplan_ie_own_class(c, id, k)) {
        if (!c->classes[k].instantiated) continue;
        /* (an Array, Hash or String subclass's instance carries the builtin's id; one whose method calls super, which
           reaches no builtin there, is left to the builtin's side) */
        int mi = cplan_ie_own_mi(c, id, k, name), def = mi >= 0 ? c->scopes[mi].def_node : -1;
        int sub = c->classes[k].ary_root > 0 && !plain && !(def >= 0 && (nt_subtree_has_kind(c->nt, def, NK_SuperNode) ||
                                                                          nt_subtree_has_kind(c->nt, def, NK_ForwardingSuperNode)));
        buf_printf(&obj_cond, sub ? "%ssp_bsub_cls_of(_t%d) == %d" : "%s_t%d.cls_id == %d", n_obj++ ? " || " : "", tv, k);
      } else if (!plain && k >= 0 && k < c->nclasses && is_builtin_reopen(c->classes[k].name) &&
                 !comp_class_is_module(c, &c->classes[k]) &&
                 k != comp_core_class(c, CORE_BASIC_OBJECT) &&
                 cplan_ie_target(c, id, k, name, 0, NULL) >= 0) {
        Buf tb = {0};
        if (emit_poly_isa_test(c, c->classes[k].name, k, vref, 0, &tb) && tb.p)
          buf_printf(&bi_cond, "%s(%s)", n_bi++ ? " || " : "", tb.p);
        free(tb.p);
      }
    }
    if (n_obj && n_bi)
      buf_printf(&cond, "(_t%d.tag == SP_TAG_OBJ && (%s)) || %s", tv, obj_cond.p, bi_cond.p);
    else if (n_obj)
      buf_printf(&cond, "_t%d.tag == SP_TAG_OBJ && (%s)", tv, obj_cond.p);
    else if (n_bi)
      buf_puts(&cond, bi_cond.p);
  }
  free(obj_cond.p); free(bi_cond.p);
  if (nt_ref(c->nt, id, "block") >= 0 && cplan_ie_big(c, id, name) == IE_BIG_SELF) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (_t%d.tag == SP_TAG_BIGINT) sp_raise_cls(\"NotImplementedError\", "
                      "\"spinel: Integer#%s of the program with a block on a boxed Bignum\");\n", tv, name);
  }
  int n = n_obj + n_bi;
  int sv_node = g_ie_split_node, sv_side = g_ie_split_side;
  Repr call_r = repr_of(c, id);
  int vw_res = !plain && call_r.kind != RK_BOXED && !ty_is_untyped(call_r.as_ty) ? view_push(c, id, TY_POLY) : -1;
  int vs = view_bind_temp(recv, tv);
  int first_side = (all_own || n) ? 1 : 2;
  int last_side = all_own ? 1 : 2;
  for (int side = first_side; side <= last_side; side++) {
    Buf ab = {0}, vb = {0};
    CgPre sv_pre = cg_pre_enter(&ab, g_indent + 1);
    g_ie_split_node = id; g_ie_split_side = side;
    emit_call(c, id, &vb);
    cg_pre_leave(sv_pre);
    emit_indent(g_pre, g_indent);
    if (all_own) buf_puts(g_pre, "{\n");
    else if (side == 1) buf_printf(g_pre, "if (%s) {\n", cond.p);
    else if (n) buf_puts(g_pre, "else {\n");
    else buf_puts(g_pre, "{\n");
    buf_puts(g_pre, ab.p ? ab.p : "");
    emit_indent(g_pre, g_indent + 1);
    buf_printf(g_pre, "_t%d = %s;\n", tr, vb.p ? vb.p : "sp_box_nil()");
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");
    free(ab.p); free(vb.p);
  }
  view_unbind(vs);
  if (vw_res >= 0) view_pop(c, vw_res);
  g_ie_split_node = sv_node; g_ie_split_side = sv_side;
  free(cond.p);
  char trb[24]; snprintf(trb, sizeof trb, "_t%d", tr);
  if (plain || call_r.kind == RK_BOXED || ty_is_untyped(call_r.as_ty)) buf_puts(b, trb);
  else if (call_r.opt_producer) emit_unbox_nilable_repr(c, call_r, trb, b);
  else emit_unbox_repr(c, call_r, trb, b);
  return 1;
}

enum { IEOP_NONE = 0, IEOP_EVAL, IEOP_EXEC };

/* Run the arguments of a builtin instance_exec that raises for its missing block: a splat's conversion may raise first
   (an Enumerator's block, an endless Range). */
static void emit_ie_args_raising(Compiler *c, const int *av, int an) {
  for (int i = 0; i < an; i++) {
    emit_args_run_raising(c, av + i, 1);
    int x = nt_kind(c->nt, av[i]) == NK_SplatNode ? nt_ref(c->nt, av[i], "expression") : -1;
    TyKind t = x < 0 ? TY_NIL : repr_as_ty(c, x);
    if (ty_is_nil_or_void(t) || t == TY_POLY || ty_is_array(t) || ty_is_hash(t)) continue;
    Buf sb = {0};
    emit_splat_operand_array(c, x, &sb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "(void)%s;\n", sb.p ? sb.p : "0");
    free(sb.p);
  }
}
static void emit_ie_no_block_raise(Compiler *c, int id, int is_exec, Buf *b) {
  buf_puts(b, "(");
  emit_no_block_raise(is_exec, b);
  buf_puts(b, ", ");
  emit_ie_param_default(c, repr_as_ty(c, id), b);
  buf_puts(b, ")");
}

static void ie_nonobj_pop_ctx(Compiler *c, int nsnap, CgLoopState sv_nloop, CgYieldState sv_nyield, int nblk_fwd,
                              BiRen *nbi, CgSelfBind sv_sb, int sv_nil_ie, int nie_frame) {
  view_pop(c, nsnap);
  cg_loop_leave(sv_nloop);
  g_cg.yield = sv_nyield;
  if (nblk_fwd) { bi_method_side(nbi); ren_copy_free(&nbi->k); }
  cg_self_unbind(sv_sb);
  g_cg.self.ie_nil_ivars = sv_nil_ie;
  if (nie_frame >= 0) ie_nframes = nie_frame;
}

/* instance_eval / instance_exec on a non-object receiver (nil, scalar, Class)
   with a resolved literal BlockNode (#2956). */
static void emit_ie_nonobj_block(Compiler *c, int id, const NodeTable *nt, int recv,
                                 TyKind nrt, int nblk, int nblk_fwd, int nexec, Buf *b) {
  int nbp = nt_ref(nt, nblk, "parameters");
  int niac; const int *niav = nt_call_args(nt, id, &niac);
  int nbody = nt_ref(nt, nblk, "body");
  int nbn = 0; const int *nbb = nbody >= 0 ? nt_arr(nt, nbody, "body", &nbn) : NULL;
  /* A class method's own self keeps its ivars, and so does main at the top
     level (`instance_exec { @x }`); any other non-object has no ivar layout
     so reads yield nil and writes are refused. */
  int on_main = ie_on_main(c, id);
  int own_self = (on_main || (nrt == TY_CLASS && nt_kind(nt, recv) == NK_SelfNode)) &&
                 !g_cg.self.ie_nil_ivars && g_cg.self.ie_class_id < 0;
  int body_cls = on_main ? -1 : -2 - id;   /* (what the ie map says of the body: main's is not rebound) */
  {
    int w = own_self ? -1 : ie_body_ivar_write(nt, nbody);
    if (w < 0 && !own_self) w = ie_body_ivar_write(nt, nt_ref(nt, nblk, "parameters"));
    if (w >= 0)
      unsupported_feature(c, w, "an instance variable written in a block that instance_exec or instance_eval runs "
                                "on a value with no instance variable layout (nil, a builtin value, Object.new): "
                                "the value has no slot to hold it at run time");
  }
  int tself = ++g_tmp;
  Repr call_result = repr_of(c, id);
  int is_cls_ie = (nrt == TY_CLASS);
  {
    Buf rb; memset(&rb, 0, sizeof rb);
    if (is_cls_ie) {
      emit_expr(c, recv, &rb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_Class _t%d = %s;\n", tself, rb.p ? rb.p : "((sp_Class){0})");
    } else {
      emit_boxed(c, recv, &rb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "sp_RbVal _t%d = %s;\n", tself, rb.p ? rb.p : "sp_box_nil()");
    }
    free(rb.p);
    if (!is_cls_ie && g_cg.arm.ie_poly_node != id && ie_value_box_fresh(c, recv, nrt) &&
        ie_value_body_reads_self(nt, nblk) && operand_may_allocate(c, nblk)) {
      emit_indent(g_pre, g_indent); emit_gc_root_tmp(c, TY_POLY, tself, g_pre); buf_puts(g_pre, "\n");
    }
  }
  int sv_nargov = g_argov.n;
  CgSelfState ie_outer = g_cg.self;
  int sv_nil_ie = g_cg.self.ie_nil_ivars; g_cg.self.ie_nil_ivars = 0;
  if (nexec) emit_args_off_self(c, niav, niac, g_pre);
  g_cg.self.ie_nil_ivars = own_self ? 0 : id + 1;
  BiRen nbi = { .cs_nren = g_ren.n, .ie_exec = nexec };
  nbi.bi_nren = nblk_fwd && g_cg.yield.block_nren < nbi.cs_nren ? g_cg.yield.block_nren : nbi.cs_nren;
  nbi.cnt = nbi.cs_nren - nbi.bi_nren;
  /* (instance_eval's one argument is the receiver, which has run) */
  if (nexec || nbp >= 0) {
    int narg = recv >= 0 ? recv : id;
    Buf bb; memset(&bb, 0, sizeof bb);
    char dselfb[32]; snprintf(dselfb, sizeof dselfb, "_t%d", tself);
    CgSelfBind sv_dsb = cg_self_bind(dselfb, is_cls_ie ? NULL : ".", g_cg.self.emitting_class_id);
    int dsnap = view_push_ie_body(c, nbody, body_cls, -1, 0);
    ViewMark vm = view_mark();
    if (!nexec) vm = view_bind_typed_temp(c, narg, tself, is_cls_ie ? TY_CLASS : TY_POLY);
    emit_block_binds(c, nblk, nexec ? niav : &narg, nexec ? niac : 1, &bb, g_indent, 0, nblk_fwd ? &nbi : NULL);
    if (!nexec) view_unwind(vm);
    view_pop(c, dsnap);
    cg_self_unbind(sv_dsb);
    buf_drain_to(&bb, g_pre);
  }
  view_unbind(sv_nargov);

  Repr nbtr = repr_of(c, nbn > 0 ? nbb[nbn - 1] : -1);
  TyKind nbt = nbn > 0 ? nbtr.as_ty : TY_NIL;
  char selfb[32]; snprintf(selfb, sizeof selfb, "_t%d", tself);
  CgSelfBind sv_sb = cg_self_bind(selfb, is_cls_ie ? NULL : ".", g_cg.self.emitting_class_id);
  int nie_frame = ie_nframes < 32 ? ie_nframes++ : -1;
  if (nie_frame >= 0) {
    ie_frames[nie_frame].outer = ie_outer; ie_frames[nie_frame].blk = nblk;
    ie_frames[nie_frame].own = comp_scope_of(c, id)->idx; ie_frames[nie_frame].sc = -1;
  }
  CgLoopState sv_nloop = g_cg.loop;
  CgYieldState sv_nyield = g_cg.yield;
  if (nblk_fwd) {
    bi_block_side(&nbi);
    if (g_cg.yield.block_brk_var && !cplan_ie_plain(c, id)) {
      g_cg.loop.brk_ser_var = g_cg.yield.block_brk_var;
      g_cg.loop.brk_ensure_base = g_cg.yield.block_brk_ebase;
      g_cg.loop.brk_exc_base = g_cg.yield.block_brk_exc_base;
      g_cg.loop.brk_rescue_base = g_cg.yield.block_brk_rescue_base;
      g_cg.yield.block_brk_var = g_cg.yield.blk_brk_fallback;
      g_cg.yield.block_brk_ebase = g_cg.yield.blk_brk_efallback;
    }
    g_cg.yield.block_id = g_cg.yield.fallback; g_cg.yield.fallback = -1;
    g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
    g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
  }
  int nsnap = view_push_ie_body(c, nbody, body_cls, -1, 0);
  if (nbn > 0 && vp_first_jump(nt, nbody, VJ_NEXT) >= 0) {
    int tr = ++g_tmp;
    char trb[24]; snprintf(trb, sizeof trb, "_t%d", tr);
    emit_indent(g_pre, g_indent); emit_root_rbval(g_pre, tr, "sp_box_nil()", "\n");
    emit_block_value_into(c, nblk, trb, 1, BV_DEST_DEFAULT, g_indent);
    ie_nonobj_pop_ctx(c, nsnap, sv_nloop, sv_nyield, nblk_fwd, &nbi, sv_sb, sv_nil_ie, nie_frame);
    if (call_result.kind == RK_BOXED || ty_is_untyped(call_result.as_ty)) buf_puts(b, trb);
    else if (call_result.opt_producer) emit_unbox_nilable_repr(c, call_result, trb, b);
    else emit_unbox_repr(c, call_result, trb, b);
    return;
  }
  emit_block_lead(c, nbody, nbn - 1, g_pre, g_indent);
  if (nbn == 0) {
    ie_nonobj_pop_ctx(c, nsnap, sv_nloop, sv_nyield, nblk_fwd, &nbi, sv_sb, sv_nil_ie, nie_frame);
    buf_puts(b, "sp_box_nil()");
    return;
  }
  int nscalar = is_scalar_ret(nbt) && !ty_is_nil_void_or_unknown(nbt);
  int cls_fwd_tail = 0;
  if (is_cls_ie && nblk_fwd && call_forwards_own_block(c, id)) {
    Scope *fsc = comp_scope_of(c, id);
    int fmi = fsc ? (int)(fsc - c->scopes) : -1;
    cls_fwd_tail = fmi >= 0 && node_is_scope_tail(c, fmi, id);
  }
  int nbox = (cls_fwd_tail ? g_cg.fn.res.poly : call_result.kind == RK_BOXED) && nbtr.kind != RK_BOXED;
  if (nscalar && oint_kind(nbt) && (call_result.opt_producer || (cls_fwd_tail && g_cg.fn.res.oint) || nbox)) {
    int tr = ++g_tmp;
    Buf vb; memset(&vb, 0, sizeof vb);
    emit_oint_expr(c, nbb[nbn - 1], nbt, &vb);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(nbt), tr, vb.p ? vb.p : oint_nil(nbt)); free(vb.p);
    ie_nonobj_pop_ctx(c, nsnap, sv_nloop, sv_nyield, nblk_fwd, &nbi, sv_sb, sv_nil_ie, nie_frame);
    if (nbox) buf_printf(b, "%s(_t%d)", oint_box(nbt), tr);
    else buf_printf(b, "_t%d", tr);
  }
  else if (nscalar) {
    int tr = ++g_tmp;
    int nres_h = nbt == TY_STRING && !nbox && native_handle_wanted(c, id);
    Buf vb; memset(&vb, 0, sizeof vb);
    if (nres_h) emit_strbuf_handle_of(c, nbb[nbn - 1], &vb);
    else vb = expr_buf(c, nbb[nbn - 1]);
    emit_indent(g_pre, g_indent); emit_repr_ctype(c, repr_rendered(c, nbt, nres_h), g_pre);
    if (nres_h) {
      buf_printf(g_pre, " _t%d = %s; ", tr, vb.p ? vb.p : "NULL");
      emit_gc_root_tmp_h(c, TY_STRING, 1, tr, g_pre); buf_puts(g_pre, "\n");
    }
    else buf_printf(g_pre, " _t%d = %s;\n", tr, vb.p ? vb.p : "0");
    free(vb.p);
    ie_nonobj_pop_ctx(c, nsnap, sv_nloop, sv_nyield, nblk_fwd, &nbi, sv_sb, sv_nil_ie, nie_frame);
    char trb[24]; snprintf(trb, sizeof trb, "_t%d", tr);
    if (nbox) emit_boxed_text(c, nbt, trb, b);
    else buf_puts(b, trb);
  }
  else {
    Buf vb = expr_buf(c, nbb[nbn - 1]);
    ie_nonobj_pop_ctx(c, nsnap, sv_nloop, sv_nyield, nblk_fwd, &nbi, sv_sb, sv_nil_ie, nie_frame);
    if (nbox && vb.p) { emit_indent(g_pre, g_indent); buf_printf(g_pre, "%s;\n", vb.p); }
    buf_printf(b, "%s", vb.p && !nbox ? vb.p : "sp_box_nil()"); free(vb.p);
  }
}

/* Non-object receiver (e.g. TY_CLASS) forwarding &block when caller passed no
   block, a runtime proc (g_cg.yield.proc_ref), or a stored proc. */
static int emit_ie_nonobj_block_arg(Compiler *c, int id, const NodeTable *nt, int recv,
                                    int argc, TyKind nrt, int nblk, int nexec, Buf *b) {
  if (nblk < 0 && g_cg.yield.proc_ref) {
    int an; const int *av = nt_call_args(nt, id, &an);
    int sv_nargov = g_argov.n;
    Repr t_repr = repr_of(c, id); TyKind t = t_repr.as_ty;
    Buf rb, eb; memset(&rb, 0, sizeof rb); memset(&eb, 0, sizeof eb);
    int tr = ++g_tmp, tp = ++g_tmp;
    emit_boxed(c, recv, &rb);
    emit_indent(g_pre, g_indent);
    emit_root_rbval(g_pre, tr, rb.p, "\n");
    if (nexec) emit_args_off_self(c, av, an, g_pre);
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_Proc", tp, g_cg.yield.proc_ref, "\n");
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (!_t%d) { ", tp);
    emit_no_block_raise(nexec, g_pre);
    buf_puts(g_pre, "; }\n");
    char ref[64]; snprintf(ref, sizeof ref, "%s(_t%d, _t%d)", ie_bind_fn(nt, id), tp, tr);
    const char *sv = g_cg.yield.proc_ref; g_cg.yield.proc_ref = ref;
    if (nexec) emit_yield_proc_call(c, id, t, b, g_indent, 1);
    else {
      buf_printf(&eb, "sp_penum_call1(%s, _t%d)", ref, tr);
      if (t_repr.kind == RK_BOXED || t == TY_UNKNOWN) buf_puts(b, eb.p); else emit_unbox_text(c, t, eb.p, b);
    }
    g_cg.yield.proc_ref = sv;
    view_unbind(sv_nargov);
    free(rb.p); free(eb.p);
    return 1;
  }
  if (nblk < 0 && (nexec || argc == 0) && !g_cg.fn.current_scope_is_lowered) {
    int sv_nargov = g_argov.n;
    if (recv >= 0) {
      Buf rb = {0};
      emit_expr_for_effect(c, recv, &rb);
      emit_indent(g_pre, g_indent);
      buf_printf(g_pre, "(void)(%s);\n", rb.p ? rb.p : "0");
      free(rb.p);
    }
    if (nexec) {
      int an; const int *av = nt_call_args(nt, id, &an);
      if (cplan_ie_plain(c, id)) emit_args_off_self(c, av, an, g_pre);
      else emit_ie_args_raising(c, av, an);
    }
    view_unbind(sv_nargov);
    emit_ie_no_block_raise(c, id, nexec, b);
    return 1;
  }
  if (nblk >= 0 && nt_kind(nt, nblk) == NK_BlockArgumentNode && nrt == TY_CLASS &&
      emit_ie_untraced(c, id, recv, nblk, b))
    return 1;
  return 0;
}

/* Bind block parameters for an object-receiver instance_eval/exec splice. */
static void emit_ie_obj_binds(Compiler *c, int id, const NodeTable *nt, int recv, int blk,
                              uint8_t ieop, int ie_tramp, int cls_id, int tr) {
  int is_exec = ie_tramp ? (ie_tramp == 2) : (ieop == IEOP_EXEC);
  int iac; const int *iav = nt_call_args(nt, id, &iac);
  int ie_kwhash = ie_call_kwhash(c, id);
  if (ie_kwhash >= 0) iac -= 1;
  int sv_nargov = g_argov.n;
  Buf bb; memset(&bb, 0, sizeof bb);
  if (is_exec) {
    /* (a trampoline's own arguments, a parameter's read as what the caller passed for it: none is a splat) */
    int tac = ie_tramp ? ie_tramp_effective_argc(c, id) : -1, yc = 0;
    int *tav = tac >= 0 ? sp_xmalloc(sizeof(int) * (size_t)(tac + 1)) : NULL;
    for (int a; yc < tac && (a = ie_tramp_effective_arg(c, id, yc)) >= 0; yc++) tav[yc] = a;
    emit_block_binds(c, blk, tav ? tav : iav, tav ? yc : iac + (ie_kwhash >= 0), &bb, g_indent, 0, NULL);
    free(tav);
  }
  else if (nt_ref(nt, blk, "parameters") >= 0) {
    /* (instance_eval's one argument is the receiver, which has run: the call stands for a self that is not written) */
    int arg = recv >= 0 ? recv : id;
    ViewMark vm = view_bind_typed_temp(c, arg, tr, ty_object(cls_id));
    emit_block_binds(c, blk, &arg, 1, &bb, g_indent, 0, NULL);
    view_unwind(vm);
  }
  buf_drain_to(&bb, g_pre);
  view_unbind(sv_nargov);
}

/* Emit the body of an object-receiver instance_eval/exec splice. */
static void emit_ie_obj_body(Compiler *c, int id, const NodeTable *nt, int blk_body,
                             const int *ie_bb, int ie_bn, int ie_blk_fwd, int fwd_brk,
                             TyKind body_ty, int scalar_res, int res_oint, int res_h, int tres) {
  int last_as_stmt = g_cg.self.ie_discard_value && !scalar_res;
  NodeKind ie_tk = nt_kind(nt, ie_bb[ie_bn - 1]);
  if (ie_tk == NK_NextNode || (ie_tk == NK_BreakNode && (!nt_call_has_block_arg(nt, id) || fwd_brk)) ||
      (!scalar_res && ie_tk == NK_CallNode && elab_body_mixin_guarded(c, ie_bb[ie_bn - 1]))) last_as_stmt = 1;
  int upto = last_as_stmt ? ie_bn : ie_bn - 1;
  int saved_discard = g_cg.self.ie_discard_value; g_cg.self.ie_discard_value = 0;
  int ie_bn_wrap = vp_first_jump(nt, blk_body, fwd_brk ? VJ_NEXT : (VJ_BREAK | VJ_NEXT)) >= 0;
  CgLoopState sv_loop = ie_bn_wrap ? cg_loop_enter() : g_cg.loop;
  if (fwd_brk) {
    g_cg.loop.brk_ser_var = g_cg.yield.block_brk_var;
    g_cg.loop.brk_ensure_base = g_cg.yield.block_brk_ebase;
    g_cg.loop.brk_exc_base = g_cg.yield.block_brk_exc_base;
    g_cg.loop.brk_rescue_base = g_cg.yield.block_brk_rescue_base;
  }
  else {
    g_cg.loop.brk_ser_var = NULL;
  }
  g_cg.loop.res_poly = (scalar_res && body_ty == TY_POLY);
  g_cg.loop.next_oint = res_oint;
  g_cg.loop.next_ty = res_oint ? body_ty : res_h ? TY_STRING : TY_UNKNOWN;
  g_cg.loop.next_handle = res_h;
  char bvbuf[32];
  if (ie_bn_wrap) {
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "do {\n"); g_indent++;
    if (scalar_res) {
      snprintf(bvbuf, sizeof bvbuf, "_t%d", tres);
      g_cg.loop.break_var = bvbuf; g_cg.loop.next_var = bvbuf; g_cg.loop.break_ty = body_ty;
    }
    else { g_cg.loop.break_var = NULL; g_cg.loop.next_var = NULL; }
  }
  /* Forwarded block body runs in its definition site's block context (#11649). */
  CgYieldState sv_yield = g_cg.yield;
  if (ie_blk_fwd) {
    g_cg.yield.block_id = g_cg.yield.fallback; g_cg.yield.fallback = -1;
    g_cg.yield.block_param_name = g_cg.yield.block_owner_param_name;
    g_cg.yield.block_owner_param_name = g_cg.yield.fallback_param_name;
    if (fwd_brk) {
      g_cg.yield.block_brk_var = g_cg.yield.blk_brk_fallback;
      g_cg.yield.block_brk_ebase = g_cg.yield.blk_brk_efallback;
    }
  }
  emit_block_lead(c, blk_body, upto, g_pre, g_indent);
  if (!last_as_stmt) {
    Buf vb; memset(&vb, 0, sizeof vb);
    if (scalar_res && body_ty == TY_POLY) emit_boxed(c, ie_bb[ie_bn - 1], &vb);
    else if (res_oint) emit_oint_expr(c, ie_bb[ie_bn - 1], body_ty, &vb);
    else if (res_h) emit_strbuf_handle_of(c, ie_bb[ie_bn - 1], &vb);
    else emit_expr(c, ie_bb[ie_bn - 1], &vb);
    emit_indent(g_pre, g_indent);
    if (!scalar_res) {
      if (vb.p) buf_printf(g_pre, "%s;\n", vb.p);
    }
    else {
      snprintf(bvbuf, sizeof bvbuf, "_t%d", tres);
      buf_printf(g_pre, "%s = ", bvbuf);
      emit_slot_value_text(vb.p ? vb.p : "0", bvbuf, body_ty == TY_POLY, g_pre);
      buf_puts(g_pre, ";\n");
    }
    free(vb.p);
  }
  g_cg.yield = sv_yield;
  if (ie_bn_wrap) {
    g_indent--; emit_indent(g_pre, g_indent); buf_puts(g_pre, "} while (0);\n");
  }
  cg_loop_leave(sv_loop);
  g_cg.self.ie_discard_value = saved_discard;
}

/* May binding the parameters of an instance_eval block blk run or allocate something before the receiver, its one
   argument, is held by the one that takes it: a default, a rest's Array, a to_ary? Not for a plain parameter alone. */
static int ie_binds_before_recv(const NodeTable *nt, int blk) {
  int bp = nt_ref(nt, blk, "parameters");
  if (bp < 0) return 0;
  if (nt_kind(nt, bp) == NK_NumberedParametersNode) return nt_int(nt, bp, "maximum", 0) > 1;
  int pn = nt_ref(nt, bp, "parameters"), nr = 0, no = 0, np = 0, nk = 0;
  if (pn < 0) return 0;
  const int *rq = nt_arr(nt, pn, "requireds", &nr);
  nt_arr(nt, pn, "optionals", &no);
  nt_arr(nt, pn, "posts", &np);
  nt_arr(nt, pn, "keywords", &nk);
  return !(nr == 1 && nt_kind(nt, rq[0]) == NK_RequiredParameterNode && !no && !np && !nk && nt_ref(nt, pn, "rest") < 0 &&
           nt_ref(nt, pn, "keyword_rest") < 0);
}
/* Object-receiver instance_eval/exec block splice with rebound self & ivars. */
static void emit_ie_obj_splice(Compiler *c, int id, const NodeTable *nt, int recv,
                               uint8_t ieop, int ie_tramp, int ie_self_cls, int blk,
                               int ie_fwd_boxed, int ie_blk_fwd, TyKind rtype, Buf *b) {
  int blk_body = nt_ref(nt, blk, "body");
  int ie_bn = 0; const int *ie_bb = blk_body >= 0 ? nt_arr(nt, blk_body, "body", &ie_bn) : NULL;
  int cls_id = ty_object_class(rtype);
  int plain = cplan_ie_plain(c, id), fwd_brk = !plain && ie_blk_fwd && g_cg.yield.block_brk_var != NULL;
  TyKind body_ty = ie_bn > 0 ? repr_as_ty(c, ie_bb[ie_bn - 1]) : TY_NIL;
  TyKind bn_ty = ie_splice_value_ty_flags(c, blk_body, fwd_brk ? VJ_NEXT : (VJ_BREAK | VJ_NEXT));
  if (bn_ty != TY_UNKNOWN)
    body_ty = (body_ty == TY_NIL || body_ty == TY_UNKNOWN) ? bn_ty : ty_unify(body_ty, bn_ty);
  int scalar_res = is_scalar_ret(body_ty) && !ty_is_nil_void_or_unknown(body_ty);
  int res_oint = scalar_res && oint_kind(body_ty) &&
                 ((ie_bn > 0 && repr_opt_producer(c, ie_bb[ie_bn - 1])) || repr_opt_producer(c, id));
  int tr = ++g_tmp, tres = ++g_tmp;
  int self_is_val = c->classes[cls_id].is_value_type;
  Buf rb; memset(&rb, 0, sizeof rb);
  if (ie_self_cls >= 0) buf_puts(&rb, g_cg.self.self);
  else emit_expr(c, recv, &rb);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "sp_%s %s_t%d = %s;\n", c->classes[cls_id].c_name,
             self_is_val ? "" : "*", tr,
             rb.p ? rb.p : (self_is_val ? "{0}" : "NULL"));
  free(rb.p);
  /* (a local's receiver and a method's own self too where the parameters are bound first: a default may assign the
     variable that holds it; and a variable's where the body, a parameter's default, or what they
     call, may; the call's arguments ran ahead, with the receiver held) */
  if (!self_is_val && g_cg.arm.ie_poly_node != id &&
      ((ie_self_cls < 0 && fiber_body_uses_self(c, blk) && operand_may_allocate(c, blk) &&
        ((operand_may_allocate(c, recv) && !expr_is_held_ref(c, recv)) || read_rebound_by(c, recv, blk_body) ||
         read_rebound_by(c, recv, nt_ref(nt, blk, "parameters")))) ||
       (!(ie_tramp ? ie_tramp == 2 : ieop == IEOP_EXEC) && ie_binds_before_recv(nt, blk)))) {
    emit_indent(g_pre, g_indent); emit_gc_root_tmp(c, rtype, tr, g_pre); buf_puts(g_pre, "\n");
  }
  int res_h = scalar_res && body_ty == TY_STRING && native_handle_wanted(c, id);
  if (res_oint) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "%s _t%d = %s;\n", oint_ctype(body_ty), tres, oint_nil(body_ty));
  }
  else if (scalar_res) {
    emit_indent(g_pre, g_indent); emit_repr_ctype(c, repr_rendered(c, body_ty, res_h), g_pre);
    if (res_h) {
      buf_printf(g_pre, " _t%d = NULL; ", tres);
      emit_gc_root_tmp_h(c, TY_STRING, 1, tres, g_pre); buf_puts(g_pre, "\n");
    }
    else buf_printf(g_pre, " _t%d;\n", tres);
  }
  /* Evaluate caller arguments under caller's self before switching self. */
  int ie_sv_argov = g_argov.n;
  {
    int iac0 = 0; const int *iav0 = nt_call_args(nt, id, &iac0);
    emit_args_off_self(c, iav0, iac0, g_pre);
  }
  char selfbuf[320]; snprintf(selfbuf, sizeof selfbuf, "_t%d", tr);
  int ie_frame = ie_nframes < 32 ? ie_nframes++ : -1;
  if (ie_frame >= 0) {
    ie_frames[ie_frame].outer = g_cg.self; ie_frames[ie_frame].blk = blk;
    ie_frames[ie_frame].own = comp_scope_of(c, id)->idx; ie_frames[ie_frame].sc = -1;
  }
  CgIeGuard sv_ie = cg_ie_enter(selfbuf, self_is_val ? "." : "->", cls_id, g_cg.self.ie_nil_ivars);
  Scope *ie_sc = comp_scope_of(c, id);
  int ie_flip = ie_sc && ie_sc->is_cmethod;
  int ie_sv_cm = ie_flip ? ie_sc->is_cmethod : 0, ie_sv_cls = ie_flip ? ie_sc->class_id : -1;
  if (ie_flip && ie_frame >= 0) {
    ie_frames[ie_frame].sc = (int)(ie_sc - c->scopes);
    ie_frames[ie_frame].flip_cm = ie_sv_cm; ie_frames[ie_frame].flip_cls = ie_sv_cls; ie_frames[ie_frame].cls = cls_id;
  }
  if (ie_flip) {
    comp_scope_move_begin(c, (int)(ie_sc - c->scopes));
    ie_sc->is_cmethod = 0; comp_touch_scope_shape(c, ie_sc->idx);
    ie_sc->class_id = cls_id; comp_touch_scope_shape(c, ie_sc->idx);
  }
  emit_ie_obj_binds(c, id, nt, recv, blk, ieop, ie_tramp, cls_id, tr);
  view_unbind(ie_sv_argov);
  if (ie_bn > 0)
    emit_ie_obj_body(c, id, nt, blk_body, ie_bb, ie_bn, ie_blk_fwd, fwd_brk, body_ty, scalar_res, res_oint, res_h, tres);
  if (ie_flip) {
    ie_sc->is_cmethod = ie_sv_cm; comp_touch_scope_shape(c, ie_sc->idx);
    ie_sc->class_id = ie_sv_cls; comp_touch_scope_shape(c, ie_sc->idx);
    comp_scope_move_end();
  }
  cg_ie_leave(sv_ie);
  if (ie_frame >= 0) ie_nframes = ie_frame;

  /* the call boxed for a forwarded block whose sites answer different kinds
     (ie_fwd_boxed), or for a yield in its own block, takes this site's value
     boxed, a nil block's as nil */
  int ie_own_boxed = !nt_call_has_block_arg(nt, id) && !g_cg.self.ie_discard_value && g_cg.arm.ie_poly_node != id;
  Repr ie_call_repr = repr_of(c, ie_fwd_boxed || ie_own_boxed ? id : -1);
  if (scalar_res && ie_call_repr.kind == RK_BOXED && body_ty != TY_POLY) {
    char tv[32]; snprintf(tv, sizeof tv, "_t%d", tres);
    if (res_oint) buf_printf(b, "%s(%s)", oint_box(body_ty), tv);
    else emit_boxed_text(c, body_ty, tv, b);
  }
  else if (scalar_res) buf_printf(b, "_t%d", tres);
  else if (ie_call_repr.kind == RK_BOXED && ty_is_nil_or_void(body_ty)) buf_puts(b, "sp_box_nil()");
  else if (ie_bn > 0 && (nt_kind(nt, ie_bb[ie_bn - 1]) == NK_ReturnNode ||
                         (fwd_brk && nt_kind(nt, ie_bb[ie_bn - 1]) == NK_BreakNode))) {
    Repr cr = repr_of(c, id);
    TyKind ct = cr.as_ty;
    if (cr.kind == RK_BOXED && !plain) buf_puts(b, "sp_box_nil()");
    else if (ct == rtype) buf_printf(b, "_t%d", tr);
    else if (ty_is_nil_or_void(ct) || ct == TY_UNKNOWN) buf_puts(b, "0");
    else if (!plain && oint_kind(ct) && cr.opt_producer) buf_puts(b, oint_nil(ct));
    else emit_ie_param_default(c, ct, b);
  }
  else buf_printf(b, "_t%d", tr);  /* statement use: value is the receiver */
}

/* instance_eval / instance_exec with a block, run with the receiver as self (direct, or through a trampoline) */
int emit_call_instance_eval_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc) {
  static const ObjNameOp ie_ops[] = {
    {"instance_eval", IEOP_EVAL},
    {"instance_exec", IEOP_EXEC},
  };
  uint8_t ieop = OBJ_NAME_OP(ie_ops, name);
  int ie_direct = recv >= 0 && ieop != IEOP_NONE;
  /* (the class-id dispatch side of a split: the call is the program's method) */
  if (ie_direct && g_ie_split_node == id && g_ie_split_side == 1) return 0;
  int orig_blk = nt_ref(nt, id, "block");
  /* Fast exit: non-direct calls (implicit-self or trampoline) require a block. */
  if (!ie_direct && orig_blk < 0) return 0;
  TyKind recv_t = TY_UNKNOWN;
  int have_recv_t = 0;
  if (ie_direct) {
    Repr recv_r = repr_of(c, recv);
    recv_t = recv_r.as_ty;
    have_recv_t = 1;
    int nexec = (ieop == IEOP_EXEC), plain = cplan_ie_plain(c, id);
    if (g_ie_split_node != id &&
        (orig_blk >= 0 || (!plain && (nexec || argc == 0) && !elab_name_has_undef(c, name))) &&
        recv_r.kind == RK_BOXED && cplan_ie_poly_own(c, id))
      return emit_ie_own_split(c, id, recv, b);
    /* a nested block's ivars are its own receiver's */
    if (g_cg.self.ie_nil_ivars && g_cg.self.ie_nil_ivars != id + 1) {
      int sv_nil = g_cg.self.ie_nil_ivars; g_cg.self.ie_nil_ivars = 0;
      emit_call(c, id, b);
      g_cg.self.ie_nil_ivars = sv_nil;
      return 1;
    }
    if (g_cg.arm.ie_poly_node != id && recv_r.kind == RK_BOXED && emit_ie_poly(c, id, b))
      return 1;
    int nblk = orig_blk;
    int own_nonobj = (plain || !g_arm.builtin_arm) && !ty_is_object(recv_t) && recv_t != TY_POLY &&
                     cplan_ie_recv(c, id, recv, recv_t) == IE_RUN_OWN;
    if (!own_nonobj && !ty_is_object(recv_t)) nblk = resolve_forwarded_block(c, nblk);
    int nblk_fwd = (nblk != orig_blk);
    if (!own_nonobj && !ty_is_object(recv_t) && nblk >= 0 && nt_kind(nt, nblk) == NK_BlockNode) {
      emit_ie_nonobj_block(c, id, nt, recv, recv_t, nblk, nblk_fwd, nexec, b);
      return 1;
    }
    if (!own_nonobj && !ty_is_object(recv_t) && orig_blk >= 0 && nt_kind(nt, orig_blk) == NK_BlockArgumentNode &&
        emit_ie_nonobj_block_arg(c, id, nt, recv, argc, recv_t, nblk, nexec, b))
      return 1;
    if (!plain && !own_nonobj && !ty_is_object(recv_t) && orig_blk < 0 && (nexec || argc == 0) &&
        !elab_name_has_undef(c, name) &&
        (recv_t != TY_POLY || (g_ie_split_node == id && g_ie_split_side == 2))) {
      int cls_cm = 0;
      if (recv_t == TY_CLASS) comp_cmethod_candidates(c, name, &cls_cm);
      if (!cls_cm) {
        int sv_nargov = g_argov.n;
        if (recv >= 0) {
          Buf rb = {0};
          emit_expr_for_effect(c, recv, &rb);
          emit_indent(g_pre, g_indent);
          buf_printf(g_pre, "(void)(%s);\n", rb.p ? rb.p : "0");
          free(rb.p);
        }
        if (nexec) {
          int an; const int *av = nt_call_args(nt, id, &an);
          emit_ie_args_raising(c, av, an);
        }
        view_unbind(sv_nargov);
        emit_ie_no_block_raise(c, id, nexec, b);
        return 1;
      }
    }
  }
  int ie_tramp = 0;
  int ie_self_cls = -1;
  if (!ie_direct && recv < 0) {
    ie_self_cls = ie_implicit_self_class(c, id);
    if (ie_self_cls >= 0) ie_direct = 1;
    if (ie_self_cls >= 0 && g_cg.self.emitting_class_id >= 0 && g_cg.self.emitting_class_id != ie_self_cls &&
        is_descendant(c, g_cg.self.emitting_class_id, ie_self_cls)) {
      ie_self_cls = g_cg.self.emitting_class_id;
      if (!cplan_ie_plain(c, id) && cplan_ie_own_class(c, id, ie_self_cls)) {
        ie_self_cls = -1;
        ie_direct = 0;
      }
    }
  }
  if (!ie_direct)
    ie_tramp = cplan_ie_trampoline(c, id, recv, name, &ie_self_cls);
  if (!ie_direct && !ie_tramp) return 0;

  if (recv >= 0 && !have_recv_t) recv_t = repr_as_ty(c, recv);

  int blk = nt_ref(nt, id, "block");
  int ie_fwd_boxed = 0, ie_blk_fwd = 0;
  if (nt_call_has_block_arg(nt, id) && call_forwards_own_block(c, id) &&
      g_cg.arm.ie_poly_node != id && (recv < 0 || recv_t != TY_POLY)) {
    Scope *fsc = comp_scope_of(c, id);
    int fmi = fsc ? (int)(fsc - c->scopes) : -1;
    ie_fwd_boxed = fmi >= 0 && !node_is_scope_tail(c, fmi, id) &&
                   (yield_value_diverges(c, fmi) || yield_boxed_site(c, fmi) ||
                    (!cplan_ie_plain(c, id) && !g_cg.self.ie_discard_value && repr_of(c, id).kind == RK_BOXED));
  }
  if (nt_call_has_block_arg(nt, id)) {
    if (emit_ie_proc(c, id, recv, ie_self_cls, blk, ie_direct ? 0 : ie_tramp, b)) return 1;
    if (ie_direct && recv >= 0 && nt_pass_flag(nt, id, NT_PF_IE_USITE) && emit_ie_untraced(c, id, recv, blk, b)) return 1;
    if (ie_direct && recv >= 0 && emit_ie_non_proc_block(c, id, recv, blk, b)) return 1;
    int is_exec = (ieop == IEOP_EXEC);
    if (g_cg.yield.block_id < 0 && ie_direct && recv < 0 && (is_exec || argc == 0) &&
        resolve_forwarded_block(c, blk) < 0 && !g_cg.yield.proc_ref && !g_cg.fn.current_scope_is_lowered) {
      emit_ie_no_block_raise(c, id, is_exec, b);
      return 1;
    }
    blk = g_cg.yield.block_id;
    ie_blk_fwd = blk >= 0;
  }
  TyKind rtype = ie_self_cls >= 0 ? ty_object(ie_self_cls) : recv_t;
  if (blk >= 0 && ty_is_object(rtype) &&
      (ie_tramp || !cplan_has_method(c, id, ty_object_class(rtype), name, 0))) {
    emit_ie_obj_splice(c, id, nt, recv, ieop, ie_tramp, ie_self_cls, blk, ie_fwd_boxed, ie_blk_fwd, rtype, b);
    return 1;
  }
  return 0;
}

/* dup / clone of a cid receiver as a boxed copy at run time: `dup_fn` is
   sp_cext_duplicate for a C-extension class, sp_poly_dup for a module (self
   in a module's method is any includer's instance, and the module itself has
   no struct to copy nor a pool to allocate from: sp_poly_dup copies the
   run-time class's struct by its header and runs its initialize_copy) */
static int emit_cext_copy(Compiler *c, int recv, int cid, int freeze_mode, const char *name, Repr repr,
                          const char *dup_fn, Buf *b) {
  int nil_arm = repr.may_nil && !view_nil_tested(c, recv);
  const char *cls = c->classes[cid].c_name;
  int source = 0, copy = 0;
  if (nil_arm) {
    source = ++g_tmp; copy = ++g_tmp;
    buf_printf(b, "({ sp_%s *_t%d = ", cls, source); emit_expr(c, recv, b);
    buf_printf(b, "; SP_GC_ROOT(_t%d); sp_%s *_t%d = NULL; ", source, cls, copy);
    if (freeze_mode == 0)
      buf_printf(b, "if (!_t%d) sp_raise_cls(\"ArgumentError\", \"can't unfreeze NilClass\"); ", source);
    buf_printf(b, "if (_t%d) _t%d = ", source, copy);
  }
  buf_printf(b, "((sp_%s *)(", cls);
  buf_puts(b, freeze_mode >= 0 ? "sp_poly_clone_freeze(" : dup_fn);
  if (freeze_mode < 0) buf_puts(b, "(");
  if (nil_arm) buf_printf(b, "sp_box_obj(_t%d, %d)", source, cid);
  else emit_boxed(c, recv, b);
  buf_printf(b, ", %d)).v.p)", freeze_mode >= 0 ? freeze_mode : is_clone_name(name));
  if (nil_arm) buf_printf(b, "; _t%d; })", copy);
  return 1;
}

/* the supers a hook's def writes, the rewritten ones included */
static NtWalkAction count_copy_super(const NodeTable *nt, int id, int depth, void *ud) {
  (void)depth;
  /* (defined?(super) calls nothing) */
  if (nt_kind(nt, id) == NK_DefinedNode) {
    int v = nt_ref(nt, id, "value");
    if (v >= 0 && nt_is_super_kind(nt_kind(nt, v))) return NT_WALK_SKIP;
  }
  if (nt_is_super_kind(nt_kind(nt, id)) || nt_int(nt, id, "copy_super_any", 0)) ++*(int *)ud;
  return NT_WALK_CONTINUE;
}

/* Is copy hook scope s of the one shape run on a StringIO subclass's copy:
   one required parameter (initialize_clone's `freeze:`, with a literal
   default, beside it),
   and a super of that parameter as the body's first statement, so the
   binding's own copy is made ahead of anything done to the copy */
static int stringio_copy_hook_shape(Compiler *c, int s) {
  const NodeTable *nt = c->nt;
  int def = c->scopes[s].def_node;
  if (def < 0 || nt_kind(nt, def) != NK_DefNode) return 0;
  int ps = nt_ref(nt, def, "parameters");
  if (ps < 0) return 0;
  int nreq = 0, nopt = 0, npost = 0, nkw = 0;
  const int *req = nt_arr(nt, ps, "requireds", &nreq);
  nt_arr(nt, ps, "optionals", &nopt);
  nt_arr(nt, ps, "posts", &npost);
  const int *kw = nt_arr(nt, ps, "keywords", &nkw);
  if (nreq != 1 || nopt || npost || nt_ref(nt, ps, "rest") >= 0 || nt_ref(nt, ps, "keyword_rest") >= 0 ||
      nt_ref(nt, ps, "block") >= 0 || nt_kind(nt, req[0]) != NK_RequiredParameterNode) return 0;
  for (int k = 0; k < nkw; k++) {
    if (!sp_streq(c->scopes[s].name, "initialize_clone") || nt_kind(nt, kw[k]) != NK_OptionalKeywordParameterNode ||
        !sp_streq(nt_str(nt, kw[k], "name"), "freeze")) return 0;
    /* (a default that runs code would run it on the copy ahead of super) */
    NodeKind dk = nt_kind(nt, nt_ref(nt, kw[k], "value"));
    if (dk != NK_NilNode && dk != NK_TrueNode && dk != NK_FalseNode) return 0;
  }
  /* (a second super would copy over what was done to the copy since the first) */
  int supers = 0;
  nt_walk_preorder(nt, def, count_copy_super, &supers);
  if (supers != 1) return 0;
  int body = nt_ref(nt, def, "body"), n = 0;
  if (body >= 0 && nt_kind(nt, body) == NK_StatementsNode) {
    const int *st = nt_arr(nt, body, "body", &n);
    body = n > 0 ? st[0] : -1;
  }
  if (body < 0) return 0;
  /* (desugar_copy_hook_supers marks the super it rewrote) */
  if (nt_int(nt, body, "copy_super_node", 0)) return 1;
  return nt_is_super_kind(nt_kind(nt, body)) && super_passes_copy_original(c, body, c->scopes[s].pnames[0]);
}

static int stringio_copy_hook_fn(Compiler *c, int id, int cid, const char *hook, int *defcls) {
  int def = -1, m = cplan_copy_hook_fn(c, id, cid, hook, &def);
  if (defcls) *defcls = def;
  return m;
}

/* the module whose def copy hook scope s runs, or -1 (an including class's scope is its own) */
static int copy_hook_module(Compiler *c, int s) {
  for (int k = 0; k < c->nscopes; k++)
    if (c->scopes[k].def_node == c->scopes[s].def_node && c->scopes[k].class_id >= 0 &&
        comp_class_is_module(c, &c->classes[c->scopes[k].class_id])) return c->scopes[k].class_id;
  return -1;
}

/* Is scope s a def of one of the two copy hooks, in class k or in a module it includes? (An entry over the versions of
   one is none: each version is asked for itself.) */
static int stringio_copy_def(Compiler *c, int s, int k, const char *const hooks[2]) {
  const Scope *sc = &c->scopes[s];
  return sc->name && !sc->is_cmethod && sc->entry == ENTRY_NONE && sc->class_id >= 0 &&
         (sc->class_id == k || (comp_class_is_module(c, &c->classes[sc->class_id]) && class_includes_module(c, k, sc->class_id))) &&
         (sp_streq(sc->name, hooks[0]) || sp_streq(sc->name, hooks[1]));
}
/* Why a dup or clone of a StringIO subclass (cid) cannot run its copy hooks as
   CRuby does, or NULL where it can: the hooks run only where the program's
   code is all of the shape above and the class they are chosen by is the
   object's, or the copy would skip a hook or run one on a copy CRuby leaves
   uninitialized. */
static const char *stringio_sub_copy_refusal(Compiler *c, int id, int cid, const char *name, int argc) {
  int root = c->classes[cid].nsub_root - 1;
  if (root < 0 || root == cid || !sp_streq(c->classes[root].name, "StringIO")) return NULL;
  const char *hooks[2] = { is_clone_name(name) ? "initialize_clone" : "initialize_dup", "initialize_copy" };
  int own[2], odef[2];
  for (int h = 0; h < 2; h++) own[h] = stringio_copy_hook_fn(c, id, cid, hooks[h], &odef[h]);
  for (int d = 0; d < c->nclasses; d++) {
    if (d == cid || !is_descendant(c, d, cid)) continue;
    for (int h = 0; h < 2; h++)
      if (stringio_copy_hook_fn(c, id, d, hooks[h], NULL) != own[h])
        return "dup or clone of a StringIO subclass whose own subclass has another copy hook";
  }
  if (own[0] < 0 && own[1] < 0) {
    /* (a hook that takes no one object, `(*)`, is not found above) */
    int cls = -1;
    for (int k = cid; k >= 0 && k != root && cls < 0; k = c->classes[k].parent)
      for (int s = 1; s < c->nscopes && cls < 0; s++) if (stringio_copy_def(c, s, k, hooks)) cls = k;
    if (cls < 0) return NULL;
  }
  if (argc > 0) return "clone with arguments of a StringIO subclass that has a copy hook";
  int ok = 1;
  for (int k = cid; k >= 0 && k != root; k = c->classes[k].parent) {
    for (int h = 0; h < 2; h++) {
      int m = stringio_copy_hook_fn(c, id, k, hooks[h], NULL);
      if (m >= 0 && c->scopes[m].entry == ENTRY_NONE) ok = ok && stringio_copy_hook_shape(c, m);
    }
    /* (a hook of the class or of a module it includes, which a super may reach) */
    for (int s = 1; s < c->nscopes; s++) if (stringio_copy_def(c, s, k, hooks)) ok = ok && stringio_copy_hook_shape(c, s);
  }
  if (!ok) return "dup or clone of a StringIO subclass whose copy hook is not a plain parameter and a super as its first statement";
  /* (a module's super was rewritten for the module, not for the class that includes it: with another hook def
     beside it, one of the two is skipped) */
  int ndefs = 0, def0 = -1, in_module = 0;
  for (int k = cid; k >= 0 && k != root && ndefs < 2; k = c->classes[k].parent)
    for (int s = 1; s < c->nscopes; s++) {
      if (!stringio_copy_def(c, s, k, hooks) || c->scopes[s].def_node == def0) continue;
      if (ndefs++ == 0) def0 = c->scopes[s].def_node;
      in_module |= copy_hook_module(c, s) >= 0;
    }
  if (ndefs > 1 && in_module) return "dup or clone of a StringIO subclass with a module's copy hook beside another copy hook";
  /* (a parent's initialize_dup or initialize_clone, rewritten to the initialize_copy its class has) */
  /* (and a module's, whose super was rewritten for the module, not for the class that includes it) */
  if (own[0] >= 0 && own[1] >= 0 && own[0] != own[1] && odef[0] != odef[1] && is_descendant(c, odef[1], odef[0]))
    return "dup or clone of a StringIO subclass whose initialize_copy is below its initialize_dup or initialize_clone";
  return NULL;
}

/* A copy whose receiver's type is the subclass is refused at compile time, one
   no probe of an arm may drop: the arm left out would copy the object by
   another route, past its hooks. A boxed copy is made as any boxed object's. */
void check_stringio_sub_copy(Compiler *c, int id, int cid, const char *name, int argc) {
  const char *why = stringio_sub_copy_refusal(c, id, cid, name, argc);
  if (!why) return;
  g_unsup.probe = 0;
  unsupported_feature(c, id, why);
}

/* The copy hook of a subclass of a native class, run on the copy the binding
   made: `initialize_dup` / `initialize_clone`, else `initialize_copy`. The
   copy is complete here, so the super that reaches the binding's own copy
   does nothing. */
void emit_native_sub_copy_hook(Compiler *c, int id, int cid, const char *name, int ts, int td, int tz, Buf *b) {
  int defcls = -1, pi;
  int ic = cplan_copy_hook_fn(c, id, cid, is_clone_name(name) ? "initialize_clone" : "initialize_dup", &defcls);
  if (ic < 0) return;
  Scope *m = &c->scopes[ic];
  LocalVar *original = arm_arg_local(c, m, &pi);
  TyKind ictp = original ? original->type : TY_UNKNOWN;
  int star = init_copy_takes_star(m);
  if (!star && !ty_is_object(ictp) && ictp != TY_POLY) {
    if (sp_streq(c->classes[c->classes[cid].nsub_root - 1].name, "StringIO"))
      unsupported_feature(c, id, "dup or clone of a StringIO subclass whose copy hook takes no object");
    return;
  }
  char copyself[64], a0[320], boxed[64];
  snprintf(copyself, sizeof copyself, "((sp_%s *)_t%d)", c->classes[defcls].c_name, td);
  snprintf(boxed, sizeof boxed, "sp_box_obj(_t%d, _t%d->cls_id)", ts, ts);
  if (star) { init_copy_star_arg(boxed, a0, sizeof a0); pi = 0; }
  else if (ictp == TY_POLY) snprintf(a0, sizeof a0, "%s", boxed);
  else snprintf(a0, sizeof a0, "(sp_%s *)_t%d", c->classes[ty_object_class(ictp)].c_name, ts);
  buf_printf(b, " SP_GC_ROOT(_t%d); ", td);
  /* (the freeze: keyword of clone, as a boxed clone hands it: 2 true, 3 false) */
  char mode[96];
  snprintf(mode, sizeof mode, "(_t%d.tag == SP_TAG_BOOL ? (sp_poly_truthy(_t%d) ? 2 : 3) : 0)", tz, tz);
  emit_init_copy_call(c, id, m, copyself, pi, a0, -1, tz >= 0 ? mode : NULL, b);
}

/* `_t<td> = ` a copy of the object _t<to> points at, as a class cid
   receiver: the struct of its run-time class, which a method of cid
   inherited by a subclass (Base#with's `dup` on a Var) reaches, and which
   is larger than cid's. Copying cid's struct alone dropped the subclass's
   instance variables. */
static void emit_obj_struct_copy(Compiler *c, int cid, int to, int td, Buf *b) {
  ClassInfo *dci = &c->classes[cid];
  const char *cn = dci->c_name;
  int any = 0;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *kc = &c->classes[k];
    if (k == cid || !kc->instantiated || kc->is_value_type || kc->is_native_class ||
        !is_descendant(c, k, cid) || comp_class_is_module(c, kc)) continue;
    if (!any) buf_printf(b, "switch (_t%d->cls_id) { ", to);
    any = 1;
    /* in a proc body, written ahead of the subclass's pool (emit_pool_fwd) */
    emit_pool_fwd(c, k);
    buf_printf(b, "case %d: { sp_%s *_n = SP_POOL_NEW(%s, %s%s%s); *_n = *(sp_%s *)_t%d; _t%d = (sp_%s *)_n; break; } ",
               k, kc->c_name, kc->c_name, class_needs_scan(kc) ? "sp_" : "", class_needs_scan(kc) ? kc->c_name : "NULL",
               class_needs_scan(kc) ? "__gc_scan" : "", kc->c_name, to, td, cn);
  }
  if (any) buf_puts(b, "default: { ");
  buf_printf(b, "_t%d = SP_POOL_NEW(%s, %s%s%s); *_t%d = *_t%d; ", td, cn,
             class_needs_scan(dci) ? "sp_" : "", class_needs_scan(dci) ? cn : "NULL",
             class_needs_scan(dci) ? "__gc_scan" : "", td, to);
  if (any) buf_puts(b, "} } ");
}

/* A copy hook whose parameters start with `*` gets the original in an Array: `*` alone, a version entry's `*r, **k`,
   or beside keywords that each have a default. */
int init_copy_takes_star(const Scope *m) {
  if (!m || m->nparams < 1 || m->rest_idx != 0) return 0;
  for (int i = 1; i < m->nparams; i++) if (i != m->kwrest_idx && (!m->pdefault || m->pdefault[i] < 0)) return 0;
  return 1;
}
void init_copy_star_arg(const char *boxed, char *out, size_t n) {
  snprintf(out, n, "({ sp_PolyArray *_ia = sp_PolyArray_new(); SP_GC_ROOT(_ia); sp_PolyArray_push(_ia, %s); _ia; })", boxed);
}

/* The hook ic (defined at defcls) on the copy _t<td> of the original _t<to>, an instance of class cid. */
static void emit_copy_hook_on(Compiler *c, int id, int ic, int defcls, int cid, int to, int td, int freeze, Buf *b) {
  if (ic < 0) return;
  Scope *m = &c->scopes[ic];
  int pi;
  LocalVar *original = arm_arg_local(c, m, &pi);
  TyKind ictp = original ? original->type : TY_UNKNOWN;
  int star = init_copy_takes_star(m);
  /* (a parameter the seeding pass typed as any object class: it unifies to a common ancestor when both a
     parent and a subclass are dup'd, and the original is cast to it. TY_POLY: boxed) */
  if (!star && !ty_is_object(ictp) && ictp != TY_POLY) return;
  char self[160], a0[320], boxed[64];
  snprintf(self, sizeof self, "((sp_%s *)_t%d)", c->classes[defcls].c_name, td);
  /* (the object's own class, which a subclass that inherits the hook carries; an exception's cls_id is not set,
     and its hook runs only on an object of exactly cid) */
  if (class_is_exc_subclass(c, cid)) snprintf(boxed, sizeof boxed, "sp_box_obj(_t%d, %d)", to, cid);
  else snprintf(boxed, sizeof boxed, "sp_box_obj(_t%d, _t%d->cls_id)", to, to);
  if (star) { init_copy_star_arg(boxed, a0, sizeof a0); pi = 0; }
  else if (ictp == TY_POLY) snprintf(a0, sizeof a0, "%s", boxed);
  else snprintf(a0, sizeof a0, "(sp_%s *)_t%d", c->classes[ty_object_class(ictp)].c_name, to);
  emit_init_copy_call(c, id, m, self, pi, a0, freeze, NULL, b);
}

/* The copy's hook, picked by the class the object has: a subclass of cid may define its own, which a dup
   in an inherited method runs. */
static void emit_copy_hooks(Compiler *c, int id, const char *hook, int cid, int ic, int defcls, int to, int td,
                            int freeze, Buf *b) {
  int any = 0;
  for (int k = 0; k < c->nclasses; k++) {
    ClassInfo *kc = &c->classes[k];
    if (k == cid || !kc->instantiated || kc->is_value_type || kc->is_native_class || kc->is_singleton_of ||
        !is_descendant(c, k, cid) || comp_class_is_module(c, kc)) continue;
    int kdef = -1, ki = cplan_copy_hook_fn(c, id, k, hook, &kdef);
    if (ki == ic) continue;
    if (!any) buf_printf(b, "switch (_t%d->cls_id) { ", td);
    any = 1;
    buf_printf(b, "case %d: ", k);
    emit_copy_hook_on(c, id, ki, kdef, k, to, td, freeze, b);
    buf_puts(b, " break; ");
  }
  if (any) buf_puts(b, "default: ");
  emit_copy_hook_on(c, id, ic, defcls, cid, to, td, freeze, b);
  if (any) buf_puts(b, " break; } ");
}

/* A dup (clone 0) or clone (freeze: its keyword's 1 or 0, -1 for none) of an exception on a receiver typed as a subclass with a copy hook: the exception's
   copy, then the hook on it. Only an object of exactly that class runs it: one of a subclass, held there (self
   in a parent's method), is copied without, since the hook would see it as the parent. 0 for no hook. */
int emit_exc_copy_with_hooks(Compiler *c, int id, int recv, int clone, int freeze, Buf *b) {
  TyKind rt = repr_of(c, recv).as_ty;
  if (!ty_is_object(rt) || !class_is_exc_subclass(c, ty_object_class(rt))) return 0;
  int cid = ty_object_class(rt), defcls = -1, below = 0;
  int ic = cplan_copy_hook_fn(c, id, cid, clone ? "initialize_clone" : "initialize_dup", &defcls);
  if (ic < 0) return 0;
  for (int k = 0; k < c->nclasses && !below; k++) below = k != cid && is_descendant(c, k, cid);
  int to = ++g_tmp, td = ++g_tmp;
  const char *cn = c->classes[cid].c_name, *rn = class_ruby_name(c, cid);
  buf_printf(b, "({ sp_%s *_t%d = ", cn, to);
  emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_t%d); sp_%s *_t%d = (sp_%s *)sp_exc_dup((sp_Exception *)_t%d); SP_GC_ROOT(_t%d); "
                "if (_t%d", to, cn, td, cn, to, td, td);
  /* (the object's class by name: its cls_id is not set for a class of the program's) */
  if (below) {
    buf_printf(b, " && !strcmp(_t%d->cls_name, ", td);
    emit_str_literal(b, rn ? rn : c->classes[cid].name);
    buf_puts(b, ")");
  }
  buf_puts(b, ") { ");
  emit_copy_hook_on(c, id, ic, defcls, cid, to, td, freeze, b);
  buf_puts(b, "} ");
  /* (clone keeps the frozen state, set once the hook has written the copy) */
  if (freeze == 1) buf_printf(b, "if (_t%d) sp_gc_freeze(_t%d); ", td, td);
  else if (clone && freeze < 0) buf_printf(b, "if (_t%d && sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", td, to, td);
  buf_printf(b, "_t%d; })", td);
  return 1;
}

/* Is class k one of the program's whose objects run a clone it defines?
   With a literal freeze: (lit), a `clone(...)` which calls super is left to
   the runtime's copy: its super hands on no keyword. */
static int class_has_own_clone(Compiler *c, int id, int k, int lit) {
  if (class_is_builtin_reopen(c, k)) return 0;
  MethodLookup ml = { .def_class = -1 };
  int mi = cplan_method_target(c, id, k, "clone", 0, &ml);
  return mi >= 0 && !(lit && cplan_def_forwards(c, &c->scopes[mi]) && scope_calls_super(c, mi));
}
static int g_clone_dispatch_id = -1;   /* the call being emitted again as the program's */

/* x.clone(freeze: _) on a boxed x: an object of a class with its own clone
   takes the call, any other value is copied by the runtime. The keyword is
   the node `fval`, or `fz` (1, 0, -1 for nil) where it is -1. */
static void emit_boxed_clone_freeze(Compiler *c, int id, int recv, int fval, int fz, Buf *b) {
  int own = 0;
  for (int k = 0; k < c->nclasses && !own; k++) own = class_has_own_clone(c, id, k, fval < 0);
  int tv = ++g_tmp;
  buf_printf(b, "({ sp_RbVal _t%d = ", tv); emit_expr(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT_RBVAL(_t%d); ", tv);
  if (own) {
    buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && (0", tv);
    for (int k = 0; k < c->nclasses; k++)
      if (class_has_own_clone(c, id, k, fval < 0)) buf_printf(b, " || _t%d.cls_id == %d", tv, k);
    buf_puts(b, ")) ? ({ ");
    Buf pre = {0, 0, 0}, call = {0, 0, 0};
    Buf *sv_pre = g_pre; g_pre = &pre;
    int vs = view_bind_temp(recv, tv), sv_id = g_clone_dispatch_id;
    g_clone_dispatch_id = id;
    emit_boxed(c, id, &call);
    g_clone_dispatch_id = sv_id;
    view_unbind(vs);
    g_pre = sv_pre;
    if (pre.p) buf_puts(b, pre.p);
    buf_printf(b, " %s; }) : ", call.p);
    free(pre.p); free(call.p);
  }
  /* (the keyword's own prelude stays in this branch, so it runs once) */
  Buf pre = {0, 0, 0}, kw = {0, 0, 0};
  Buf *sv_pre = g_pre; g_pre = &pre;
  if (fval < 0) buf_printf(&kw, "%d", fz);
  else { buf_puts(&kw, "sp_clone_freeze_kw("); emit_boxed(c, fval, &kw); buf_puts(&kw, ")"); }
  g_pre = sv_pre;
  buf_printf(b, "({ %s sp_poly_clone_freeze(_t%d, %s); }); })", pre.p ? pre.p : "", tv, kw.p);
  free(pre.p); free(kw.p);
}

enum {
  FDM_NONE = 0,
  FDM_FREEZE,
  FDM_FROZEN_P,
  FDM_DUP,
  FDM_CLONE,
  FDM_ITSELF,
  FDM_TO_H,
  FDM_NIL_P,
  FDM_THEN,
};

static int fd_is_self_copy_op(uint8_t fdm) {
  return fdm == FDM_FREEZE || fdm == FDM_DUP || fdm == FDM_CLONE || fdm == FDM_ITSELF;
}

static int fd_obj_owns_method(Compiler *c, int id, TyKind rt, const char *name) {
  MethodLookup ml = { .def_class = -1 };
  return !cplan_builtin_call(c, id) && ty_is_object(rt) &&
         call_answers(c, -1, ty_object_class(rt), name, 0, &ml);
}

/* `x.itself`, freeze, dup or clone (is_self_copy) of an Integer or a Float
   that may be nil, where the plan binds no method of the program's to the
   call (another class's `itself` is no target): the call answers its
   receiver's oint, nil included (node_is_oint), which the caller unwraps as
   it needs. A yield is typed nil where this site's block answers nil: the
   oint is of the call's own kind then. */
static int emit_self_copy_oint(Compiler *c, int id, int recv, Buf *b) {
  TyKind t = repr_as_ty(c, recv);
  if (t == TY_NIL) t = repr_as_ty(c, id);
  if (!oint_kind(t) || !repr_opt_producer(c, id)) return 0;
  CallPlan kp = cplan_user(c, id);
  if (kp.mi >= 0 || kp.dispatch != CP_NONE) return 0;
  emit_oint_expr(c, recv, t, b);
  return 1;
}

/* Stage-1 builtin-op rows (Range, Regexp, Array, Hash) plus oint self-copy /
   frozen?, empty array/hash literal freeze, and Hash[h] shallow copy. */
static int emit_fd_stage1_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                               const char *name, int recv, int argc, uint8_t fdm,
                               Repr rr, TyKind rt) {
  if (argc == 0 && nt_ref(nt, id, "block") < 0) {
    if (fd_is_self_copy_op(fdm) && emit_self_copy_oint(c, id, recv, b)) return 1;
    /* frozen? is true of an Integer or a Float that may be nil, and of nil */
    if (fdm == FDM_FROZEN_P && oint_kind(rt) && repr_opt_producer(c, recv)) {
      CallPlan kp = cplan_user(c, id);
      if (kp.mi < 0 && kp.dispatch == CP_NONE) {
        buf_puts(b, "((void)("); emit_oint_expr(c, recv, rt, b); buf_puts(b, "), 1)");
        return 1;
      }
    }
  }
  if ((rt == TY_RANGE || rt == TY_FLOAT_RANGE || rt == TY_STR_RANGE || rt == TY_REGEX) &&
      emit_builtin_op_stage(c, id, recv, rt, name, 1, b)) return 1;
  /* freeze / frozen? on an array set/read the struct's frozen flag: builtin-op
     rows of the same stage (builtin_ops.c) */
  if (rr.kind != RK_BOXED) {
    TyKind ak = (rr.elem == TY_POLY || array_kind(rt)) ? rt : TY_UNKNOWN;
    /* An empty array literal infers TY_UNKNOWN and emits as sp_IntArray_new(),
       so it reads them as an Integer array; without this `[].freeze` dropped
       the call and `[].freeze.frozen?` answered false (#3828). */
    if (ak == TY_UNKNOWN && is_empty_array_lit(nt, recv)) ak = TY_INT_ARRAY;
    if (ak != TY_UNKNOWN && emit_builtin_op_stage(c, id, recv, ak, name, 1, b)) return 1;
    /* An empty hash literal is typed by context too, and its freeze fell
       through every arm the same way (#3828). Its frozen bit lives in the GC
       header, so the emitted pointer keeps its own type. */
    if (ak == TY_UNKNOWN && argc == 0 && fdm == FDM_FREEZE) {
      int hen = 0;
      if (nt_is_hash_kind(nt_kind(nt, recv)) &&
          (nt_arr(nt, recv, "elements", &hen), hen == 0)) {
        int ht = ++g_tmp;
        buf_printf(b, "({ __auto_type _t%d = ", ht);
        emit_expr(c, recv, b);
        buf_printf(b, "; sp_gc_freeze((void *)_t%d); _t%d; })", ht, ht);
        return 1;
      }
    }
  }
  /* Hash[h] of one Hash: a new Hash of its pairs, where h.to_h (the
     rewrite) answers h itself; the copy takes no default, as CRuby's */
  if (fdm == FDM_TO_H && argc == 0 && nt_ref(nt, id, "block") < 0 &&
      nt_pass_flag(nt, id, NT_PF_HASH_BRACKETS) && ty_is_hash(rt) &&
      ty_hash_cname(rt) && repr_as_ty(c, id) == rt) {
    const char *hn = ty_hash_cname(rt);
    int t = ++g_tmp;
    char init[64];
    snprintf(init, sizeof init, "sp_%sHash_new()", hn);
    buf_puts(b, "({ ");
    emit_root_ptr_kind(b, hn, "Hash", t, init, " ");
    buf_printf(b, "sp_%sHash_replace(_t%d, ", hn, t);
    emit_expr(c, recv, b); buf_puts(b, "); })");
    return 1;
  }
  /* freeze / frozen? on hashes use the GC-header frozen bit, and to_h is the
     hash itself: builtin-op rows of the same stage */
  if (ty_is_hash(rt) && emit_builtin_op_stage(c, id, recv, rt, name, 1, b)) return 1;
  return 0;
}

/* frozen? on immutable scalars, String handles, and boxed receivers; String#freeze. */
static int emit_fd_freeze_frozen_arms(Compiler *c, int recv, int argc, uint8_t fdm,
                                      Repr rr, TyKind rt, Buf *b) {
  if (argc != 0) return 0;
  /* frozen? on immutable value types is always true in Ruby semantics.
     TY_STRING uses a runtime check because dup/String.new produce unfrozen strings. */
  if (fdm == FDM_FROZEN_P) {
    if (rt == TY_INT || rt == TY_FLOAT || rt == TY_SYMBOL || rt == TY_BOOL ||
        rt == TY_NIL || rt == TY_COMPLEX || rt == TY_RATIONAL || rt == TY_BIGINT) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 1)");
      return 1;
    }
    if (ty_is_string(rt)) {
      buf_puts(b, "sp_String_is_frozen(");
      emit_str_form_handle(c, recv, b);
      buf_puts(b, ")");
      return 1;
    }
    /* a class of the program's own `frozen?` answers for its objects: the
       boxed dispatch reaches it, and the builtin's for the rest */
    if (rr.kind == RK_BOXED && !an_user_defines_method(c, "frozen?")) {
      buf_puts(b, "sp_poly_frozen("); emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
  }
  if (fdm == FDM_FREEZE && ty_is_string(rt)) {
    int t = ++g_tmp;
    buf_printf(b, "({ sp_String *_t%d = ", t);
    emit_str_form_handle(c, recv, b);
    buf_puts(b, "; "); emit_gc_root_tmp_h(c, TY_STRING, 1, t, b);
    buf_printf(b, " sp_String_freeze(_t%d); sp_str_freeze_val(sp_strbuf_read(_t%d)); })", t, t);
    return 1;
  }
  return 0;
}

/* Parse optional literal `freeze: true/false/nil` keyword on clone.
   Sets *freeze_mode to -1 (not given, or nil), 0 (false), or 1 (true). */
static int fd_parse_clone_freeze_kw(const NodeTable *nt, int id, uint8_t fdm, int *freeze_mode) {
  int dargc; const int *dargv = nt_call_args(nt, id, &dargc);
  *freeze_mode = -1;
  if (dargc == 0) return 1;
  if (dargc == 1 && dargv && fdm == FDM_CLONE &&
      nt_kind(nt, dargv[0]) == NK_KeywordHashNode) {
    int kn = 0; const int *kel = nt_arr(nt, dargv[0], "elements", &kn);
    if (kn == 1 && nt_kind(nt, kel[0]) == NK_AssocNode) {
      int kk = nt_ref(nt, kel[0], "key"), kv = nt_ref(nt, kel[0], "value");
      if (kk >= 0 && nt_kind(nt, kk) == NK_SymbolNode &&
          nt_str(nt, kk, "value") && sp_streq(nt_str(nt, kk, "value"), "freeze") && kv >= 0) {
        NodeKind kvk = nt_kind(nt, kv);
        if (kvk == NK_TrueNode)  { *freeze_mode = 1; return 1; }
        if (kvk == NK_FalseNode) { *freeze_mode = 0; return 1; }
        if (kvk == NK_NilNode) return 1;
      }
    }
  }
  return 0;
}

/* The same for a clone, id, whose name the caller read */
int clone_freeze_literal(const NodeTable *nt, int id, int *freeze) { return fd_parse_clone_freeze_kw(nt, id, FDM_CLONE, freeze); }

/* The copy d of an instance of cid, a class whose instance is its Array, Hash, String, Time or Range, frozen where cond
   holds and (o not NULL) the original o is frozen */
void emit_arysub_copy_freeze(Compiler *c, int cid, const char *cond, const char *o, const char *d, Buf *b) {
  int ary = comp_ary_is_array_proper(c, cid);
  buf_printf(b, "if (%s", cond);
  if (o) buf_printf(b, ary ? " && %s->ary.frozen" : " && sp_gc_is_frozen(%s)", o);
  buf_printf(b, ary ? ") %s->ary.frozen = 1;" : comp_ary_is_range(c, cid) ? ") sp_rangesub_set_frozen(&%s->ary, 1);" : ") sp_gc_freeze(%s);", d);
}
static void emit_arysub_init_copy_arg(Compiler *c, int id, uint8_t fdm, TyKind rt, int freeze_mode,
                                      int ic, int defcls, int t, int d, Buf *b) {
  Scope *m = &c->scopes[ic];
  int pi;
  LocalVar *original = arm_arg_local(c, m, &pi);
  TyKind ictp = original ? original->type : TY_UNKNOWN;
  int star = init_copy_takes_star(m);
  if (!star && !ty_is_object(ictp) && ictp != TY_POLY) {
    unsupported_feature(c, id, "an initialize_copy of an Array or Hash subclass whose parameter "
                               "is not typed as the class is not supported yet");
    return;
  }
  char copyself[64];
  snprintf(copyself, sizeof copyself, "((sp_%s *)_t%d)", c->classes[defcls].c_name, d);
  Buf a0; memset(&a0, 0, sizeof a0);
  if (star || ictp == TY_POLY) {
    buf_printf(&a0, "sp_box_obj(_t%d, ", t);
    arysub_box_id(c, rt, &a0);
    buf_puts(&a0, ")");
  }
  else buf_printf(&a0, "(sp_%s *)_t%d", c->classes[ty_object_class(ictp)].c_name, t);
  if (star) {
    size_t n = strlen(a0.p) + 160;
    char *arg = sp_xmalloc(n);
    init_copy_star_arg(a0.p, arg, n);
    free(a0.p);
    a0.p = arg;
    pi = 0;
  }
  emit_init_copy_call(c, id, m, copyself, pi, a0.p, fdm == FDM_CLONE ? freeze_mode : -1, NULL, b);
  free(a0.p);
}

/* dup/clone of a builtin subclass instance (sp_X__dup + copy hook). */
static void emit_fd_arysub_copy(Compiler *c, int id, int recv, uint8_t fdm,
                                TyKind rt, int freeze_mode, Buf *b) {
  typedef struct { int mi; int dc; } SgCopyLink;
  int cid = ty_object_class(rt), t = ++g_tmp, d = ++g_tmp;
  const char *cn = c->classes[cid].c_name;
  int vis = singleton_visible_ci(c, cid);
  int defcls = -1, vis_ic = -1, vis_defcls = -1;
  const char *hook = fdm == FDM_DUP ? "initialize_dup" : "initialize_clone";
  int ic = cplan_copy_hook_fn(c, id, cid, hook, &defcls);
  int sg_hook = fdm == FDM_CLONE && ic >= 0 && defcls >= 0 && c->classes[defcls].is_singleton_of;
  SgCopyLink *links = NULL;
  int nlinks = 0, cap = 0;
  if (sg_hook) {
    for (int cur = cid; cur >= 0 && cur != vis && c->classes[cur].is_singleton_of; ) {
      int dc = -1, mi = cplan_copy_hook_fn(c, id, cur, hook, &dc);
      if (mi < 0 || dc < 0 || !c->classes[dc].is_singleton_of) break;
      if (nlinks == cap) {
        cap = cap ? cap * 2 : 4;
        links = sp_xrealloc(links, (size_t)cap * sizeof *links);
      }
      links[nlinks++] = (SgCopyLink){ mi, dc };
      cur = c->classes[dc].parent;
    }
    vis_ic = cplan_copy_hook_fn(c, id, vis, hook, &vis_defcls);
  }
  int staged = ic >= 0, vis_staged = sg_hook && vis_ic >= 0;
  int plain_mode = fdm == FDM_DUP ? 0 : freeze_mode < 0 ? 1 : freeze_mode ? 3 : 2;
  int sg_on = -1;
  buf_printf(b, "({ sp_%s *_t%d = ", cn, t);
  emit_expr(c, recv, b);
  buf_puts(b, "; "); emit_gc_root_tmp(c, rt, t, b);
  if (sg_hook) {
    sg_on = ++g_tmp;
    buf_printf(b, " int _t%d = _t%d && sp_class_le((sp_Class){_t%d->cls_id}, (sp_Class){%d});",
               sg_on, t, t, links[nlinks - 1].dc);
  }
  char mode_expr[64];
  if (sg_hook && !vis_staged)
    snprintf(mode_expr, sizeof mode_expr, "(_t%d ? -2 : %d)", sg_on, plain_mode);
  else
    snprintf(mode_expr, sizeof mode_expr, "%d", fdm == FDM_DUP ? (staged ? -1 : 0) : staged ? -2 : plain_mode);
  buf_printf(b, " sp_%s *_t%d = !_t%d ? NULL : ", cn, d, t);
  for (int k = 0; k < c->nclasses; k++)
    if (k != cid && is_descendant(c, k, cid) && c->classes[k].instantiated)
      buf_printf(b, "_t%d->cls_id == %d ? (sp_%s *)sp_%s__dup(_t%d, %s) : ",
                 t, k, cn, c->classes[k].c_name, t, mode_expr);
  buf_printf(b, "(sp_%s *)sp_%s__dup(_t%d, %s); ", cn, cn, t, mode_expr);
  emit_gc_root_tmp(c, rt, d, b); buf_puts(b, " ");
  /* the original handed as the parameter's class, or boxed -- as its
     Array or Hash, its class read back off its scan -- to a parameter
     the program also hands other values; the other parameters take
     their defaults (emit_init_copy_call) */
  if (sg_hook) {
    buf_printf(b, "if (_t%d) { ", d);
    for (int i = 0; i < nlinks; i++) {
      buf_printf(b, "%sif (sp_class_le((sp_Class){_t%d->cls_id}, (sp_Class){%d})) { ",
                 i ? "else " : "", t, links[i].dc);
      emit_arysub_init_copy_arg(c, id, fdm, rt, freeze_mode, links[i].mi, links[i].dc, t, d, b);
      buf_puts(b, "} ");
    }
    if (vis_ic >= 0) {
      buf_puts(b, "else { ");
      emit_arysub_init_copy_arg(c, id, fdm, rt, freeze_mode, vis_ic, vis_defcls, t, d, b);
      buf_puts(b, "} ");
    }
    buf_puts(b, "} ");
  }
  else if (ic >= 0) {
    buf_printf(b, "if (_t%d) { ", d);
    emit_arysub_init_copy_arg(c, id, fdm, rt, freeze_mode, ic, defcls, t, d, b);
    buf_puts(b, "} ");
  }
  if (staged && fdm == FDM_CLONE && freeze_mode != 0) {
    char tn[16], dn[16], cond[48];
    snprintf(tn, sizeof tn, "_t%d", t);
    snprintf(dn, sizeof dn, "_t%d", d);
    if (sg_hook && !vis_staged) snprintf(cond, sizeof cond, "_t%d && _t%d", d, sg_on);
    else snprintf(cond, sizeof cond, "_t%d", d);
    emit_arysub_copy_freeze(c, cid, cond, freeze_mode < 0 ? tn : NULL, dn, b);
    buf_puts(b, " ");
  }
  free(links);
  buf_printf(b, "_t%d; })", d);
}

/* clone of a native-bound object: the copy its binding makes, frozen as
   the receiver is or as `freeze:` says, as CRuby's clone. */
static int emit_fd_native_clone(Compiler *c, int recv, const char *name,
                                Repr rr, TyKind rt, int freeze_mode, Buf *b) {
  int ncid = ty_object_class(rt);
  int nm = comp_native_method_find(c, ncid, name, 0, 0);
  if (nm < 0 || !sp_streq(c->native_methods[nm].ret, "self")) return 0;
  int to = ++g_tmp, td = ++g_tmp;
  buf_puts(b, "({ "); emit_ctype(c, rt, b); buf_printf(b, " _t%d = ", to);
  emit_expr(c, recv, b);
  buf_puts(b, "; "); emit_gc_root_tmp(c, rt, to, b); buf_puts(b, " ");
  /* (nil's clone is nil, and clone(freeze: false) of it CRuby's ArgumentError) */
  int nil_arm = rr.may_nil && !view_nil_tested(c, recv);
  if (nil_arm && freeze_mode == 0)
    buf_printf(b, "if (SP_UNLIKELY(_t%d == NULL)) sp_raise_cls(\"ArgumentError\", \"can't unfreeze NilClass\"); ", to);
  emit_ctype(c, rt, b);
  if (nil_arm) buf_printf(b, " _t%d = _t%d ? %s(_t%d) : NULL; ", td, to, c->native_methods[nm].csym, to);
  else buf_printf(b, " _t%d = %s(_t%d); ", td, c->native_methods[nm].csym, to);
  if (freeze_mode == 1) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
  else if (freeze_mode < 0) buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", to, td);
  buf_printf(b, "_t%d; })", td);
  return 1;
}

/* dup/clone of a user (pointer) object: allocate a fresh instance, shallow-copy
   the struct (cls_id + all ivars), run initialize_copy / dup / clone hooks,
   and propagate frozen state. */
static int emit_fd_user_obj_copy(Compiler *c, int id, int recv, const char *name,
                                 uint8_t fdm, Repr rr, TyKind rt, int freeze_mode, Buf *b) {
  int cid = ty_object_class(rt);
  /* native-bound classes have no generated pool/struct copy; their dup
     dispatches to a declared native_method instead */
  if (class_is_exc_subclass(c, cid) || c->classes[cid].is_native_class || c->classes[cid].nsub_root > 0)
    return 0;
  if (c->classes[cid].cext_extension)
    return emit_cext_copy(c, recv, cid, freeze_mode, name, rr, "sp_cext_duplicate", b);
  /* self in a module's method (the module included into Object): the
     copy below allocated the module's own struct, which has no pool
     (`sp_M_pool_recycle` undeclared) and whose layout drops the
     includer's instance variables */
  if (comp_class_is_module(c, &c->classes[cid]))
    return emit_cext_copy(c, recv, cid, freeze_mode, name, rr, "sp_poly_dup", b);

  /* #dup drops the singleton methods, so the copy is an instance of the
     class Ruby sees (#3739). It keeps the singleton struct, whose
     layout is a superset of that class's: an instance variable only
     the singleton's methods (or instance_variable_set) wrote is the
     object's too. */
  int dup_desingleton = fdm == FDM_DUP && c->classes[cid].is_singleton_of;
  int dup_cls = dup_desingleton ? singleton_visible_ci(c, cid) : cid;
  ClassInfo *dci = &c->classes[cid];
  const char *cn = dci->c_name;
  int defcls = -1;
  const char *hook = fdm == FDM_DUP ? "initialize_dup" : "initialize_clone";
  int ic = cplan_copy_hook_fn(c, id, dup_cls, hook, &defcls);
  int to = ++g_tmp, td = ++g_tmp;
  /* A receiver that may be nil is NULL then, and nil's dup and clone
     answer nil itself: the struct copy read through NULL (SIGSEGV).
     clone(freeze: false) is CRuby's ArgumentError for nil, which
     cannot be unfrozen. The copy and its hook run only for an object. */
  int nil_arm = rr.may_nil && !view_nil_tested(c, recv);
  emit_pool_fwd(c, cid);
  buf_printf(b, "({ sp_%s *_t%d = ", cn, to);
  emit_expr(c, recv, b);
  buf_puts(b, "; "); emit_gc_root_tmp(c, rt, to, b); buf_puts(b, " ");
  if (nil_arm) {
    emit_root_ptr_kind(b, cn, "", td, NULL, " ");
    if (freeze_mode == 0)
      buf_printf(b, "if (SP_UNLIKELY(_t%d == NULL)) sp_raise_cls(\"ArgumentError\", \"can't unfreeze NilClass\"); ", to);
    buf_printf(b, "if (SP_LIKELY(_t%d != NULL)) { ", to);
    emit_obj_struct_copy(c, cid, to, td, b);
  }
  else {
    buf_printf(b, "sp_%s *_t%d = NULL; ", cn, td);
    emit_obj_struct_copy(c, cid, to, td, b);
    emit_gc_root_tmp(c, rt, td, b); buf_puts(b, " ");
  }
  /* The struct copy carries the ORIGINAL's cls_id, which for a singleton
     receiver is the synthesized subclass: the copy then answered that
     class's methods at run time (#4043). #dup drops them, so the copy
     is an instance of the class Ruby sees. */
  /* (one whose methods may give it accessors of its own keeps the class id, and none of them) */
  if (sg_self_family(c, cid)) { if (fdm == FDM_DUP) buf_printf(b, "_t%d->_sp_sgdefs = 0; _t%d->_sp_sgrepl = 0; ", td, td); }
  else if (dup_desingleton) buf_printf(b, "_t%d->cls_id = %d; ", td, dup_cls);
  /* the names a computed instance_variable_set put in the original's
     table come along, as its declared ivars do (#8219) */
  if (dci->computed_ivar_set)
    buf_printf(b, "sp_bivar_copy_obj((const void *)_t%d, (const void *)_t%d); ", to, td);
  emit_copy_hooks(c, id, hook, dup_cls, ic, defcls, to, td, fdm == FDM_CLONE ? freeze_mode : -1, b);
  /* clone copies the receiver's frozen state (dup never does); an
     explicit `freeze:` overrides (#2625, #2626). A Data instance is
     frozen by construction and stays so through EVERY copy -- CRuby's
     Data#dup and clone(freeze: false) both return a frozen value (#2716). */
  if (dci->is_data) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
  else if (fdm == FDM_CLONE) {
    if (freeze_mode == 1) buf_printf(b, "sp_gc_freeze(_t%d); ", td);
    else if (freeze_mode < 0) buf_printf(b, "if (sp_gc_is_frozen(_t%d)) sp_gc_freeze(_t%d); ", to, td);
  }
  if (nil_arm) buf_puts(b, "} ");
  buf_printf(b, "_t%d; })", td);
  return 1;
}

/* The copy itself, with clone's literal freeze: (-1 for none or nil) */
static int emit_fd_object_copy_as(Compiler *c, int id, const char *name, int recv, uint8_t fdm, Repr rr, TyKind rt,
                                  int freeze_mode, Buf *b) {
  if (comp_ty_ary_root(c, rt) >= 0) {
    emit_fd_arysub_copy(c, id, recv, fdm, rt, freeze_mode, b);
    return 1;
  }
  if (fdm == FDM_CLONE && ty_is_object(rt) && rr.kind != RK_VOBJ &&
      c->classes[ty_object_class(rt)].is_native_class && c->classes[ty_object_class(rt)].nsub_root <= 0 &&
      emit_fd_native_clone(c, recv, name, rr, rt, freeze_mode, b))
    return 1;
  if (ty_is_object(rt) && rr.kind != RK_VOBJ &&
      emit_fd_user_obj_copy(c, id, recv, name, fdm, rr, rt, freeze_mode, b))
    return 1;
  return 0;
}
/* dup/clone of Array/Hash subclasses, native-bound objects, and user objects. */
static int emit_fd_object_copy(Compiler *c, int id, Buf *b, const NodeTable *nt,
                               const char *name, int recv, uint8_t fdm,
                               Repr rr, TyKind rt) {
  if (fdm != FDM_DUP && fdm != FDM_CLONE) return 0;
  /* a generated READER of the name owns it, as in CRuby (#4190), and so
     does a method the class defines itself: Nokogiri's Node#dup is a deep
     copy, and the built-in shallow copy took its place (#5450). Not for
     a call an alias captured the builtin for (builtin_only). */
  if (fd_obj_owns_method(c, id, rt, name)) return 0;
  if (rt == TY_POLY && an_user_defines_method(c, name)) return 0;
  /* a StringIO that carries singleton methods: the binding's copy has the native part only */
  if (ty_is_object(rt) && rr.kind != RK_VOBJ && c->classes[ty_object_class(rt)].is_singleton_of &&
      c->classes[ty_object_class(rt)].nsub_root > 0 &&
      sp_streq(c->classes[c->classes[ty_object_class(rt)].nsub_root - 1].name, "StringIO"))
    unsupported_feature(c, id, "dup or clone of an instance of a native class that has singleton methods");
  int freeze_mode = -1;
  if (!fd_parse_clone_freeze_kw(nt, id, fdm, &freeze_mode)) {
    /* (a value only the run gives, where a program's clone keeps the call from being split over its values: a copy for
       each, of a receiver that is read with no effect) */
    int an = 0, fval = -1, cid = ty_is_object(rt) ? ty_object_class(rt) : -1;
    const int *av = nt_call_args(nt, id, &an);
    if (an == 1 && fdm == FDM_CLONE && nt_kind(nt, av[0]) == NK_KeywordHashNode) fval = kwh_lookup(nt, av[0], "freeze");
    if (fval < 0 || cid < 0 || rr.kind == RK_VOBJ || c->classes[cid].is_native_class ||
        !(nt_kind(nt, recv) == NK_SelfNode || nt_is_lvar_or_ivar_read_kind(nt_kind(nt, recv)))) return 0;
    for (int k = 0; k < c->nclasses; k++)
      if (is_descendant(c, k, cid) && class_has_own_clone(c, id, k, 0)) return 0;
    Buf cp[3] = {{0}};
    int ok = 1, tm = ++g_tmp;
    for (int m = -1; m < 2; m++) {
      Buf pre = {0};
      Buf *sv = cg_pre_capture(&pre);
      ok &= emit_fd_object_copy_as(c, id, name, recv, fdm, rr, rt, m, &cp[m + 1]);
      cg_pre_restore(sv);
      ok &= !pre.p || !*pre.p;
      free(pre.p);
    }
    if (ok) {
      buf_printf(b, "({ int _t%d = sp_clone_freeze_kw(", tm);
      emit_boxed(c, fval, b);
      buf_printf(b, "); _t%d == 1 ? %s : _t%d == 0 ? %s : %s; })", tm, cp[2].p, tm, cp[1].p, cp[0].p);
    }
    for (int m = 0; m < 3; m++) free(cp[m].p);
    return ok;
  }
  return emit_fd_object_copy_as(c, id, name, recv, fdm, rr, rt, freeze_mode, b);
}

/* Time#dup / Time#clone (with optional keyword arguments). */
static void emit_fd_time_copy(Compiler *c, int id, const NodeTable *nt,
                              int recv, uint8_t fdm, Buf *b) {
  int kn = 0, kv = -1; const int *kav = nt_call_args(nt, id, &kn);
  if (kn == 1 && fdm == FDM_CLONE && nt_kind(nt, kav[0]) == NK_KeywordHashNode) {
    int en = 0; (void)nt_arr(nt, kav[0], "elements", &en);
    if (en == 1) kv = kwh_lookup(nt, kav[0], "freeze");
  }
  if (kv >= 0) {
    int t = ++g_tmp;
    buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; sp_time_clone_freeze(_t%d, ", t); emit_boxed(c, kv, b); buf_puts(b, "); })");
    return;
  }
  if (kn == 1 && fdm == FDM_CLONE && nt_kind(nt, kav[0]) == NK_KeywordHashNode) {
    int t = ++g_tmp;
    buf_printf(b, "({ SP_TIME_TMP(_t%d) = ", t); emit_expr(c, recv, b);
    buf_printf(b, "; sp_time_clone_kw(_t%d, ", t); emit_boxed(c, kav[0], b);
    buf_puts(b, "); })");
    return;
  }
  buf_puts(b, fdm == FDM_CLONE ? "sp_time_clone(" : "sp_time_dup(");
  emit_expr(c, recv, b); buf_puts(b, ")");
}

/* 0-arg dup/clone of a boxed receiver, honoring Data freeze and site-local copy hooks. */
static void emit_fd_boxed_dup(Compiler *c, int id, int recv, int is_clone, Buf *b) {
  /* (a Data's copy is frozen, as CRuby's: the program's Data classes by their class ids) */
  int nd = 0;
  for (int k = 0; k < c->nclasses; k++) nd += c->classes[k].is_data;
  /* (a class whose copy hook the call has not met yet, a reopening further down defining it: its copy here runs
     none, the run's hook set aside across it) */
  int noff = 0;
  for (int k = 0; k < c->nclasses; k++) noff += user_init_copy_off_at(c, id, k, is_clone);
  int td = nd ? ++g_tmp : -1;
  if (nd) buf_printf(b, "({ sp_RbVal _t%d = ", td);
  if (noff) {
    int tv = ++g_tmp, th = ++g_tmp, tr = ++g_tmp, to = ++g_tmp;
    buf_printf(b, "({ sp_RbVal _t%d = ", tv);
    emit_expr(c, recv, b);
    buf_puts(b, "; "); emit_gc_root_tmp(c, TY_POLY, tv, b);
    buf_printf(b, " void (*_t%d)(sp_RbVal, sp_RbVal, int) = sp_user_init_copy_hook_lib; "
                  "int _t%d = _t%d.tag == SP_TAG_OBJ && (0", th, to, tv);
    for (int k = 0; k < c->nclasses; k++)
      if (user_init_copy_off_at(c, id, k, is_clone)) buf_printf(b, " || _t%d.cls_id == %d", tv, k);
    buf_printf(b, "); if (_t%d) sp_user_init_copy_hook_lib = NULL; ", to);
    /* (a clone of a frozen object is frozen past its hook, which runs below) */
    if (is_clone) emit_root_rbvalf(b, tr, " ", "sp_poly_copy(_t%d, !_t%d, 1)", tv, to);
    else emit_root_rbvalf(b, tr, " ", "sp_poly_dup(_t%d, 0)", tv);
    buf_printf(b, "sp_user_init_copy_hook_lib = _t%d; ", th);
    /* (and the hook the call has in its place: the entry over the versions, which reads the cells) */
    char cp[32], ob[24], op[32];
    snprintf(cp, sizeof cp, "_t%d.v.p", tr); snprintf(ob, sizeof ob, "_t%d", tv); snprintf(op, sizeof op, "_t%d.v.p", tv);
    for (int k = 0; k < c->nclasses; k++) {
      if (!user_init_copy_off_at(c, id, k, is_clone)) continue;
      Buf call; memset(&call, 0, sizeof call);
      if (emit_user_init_copy_at(c, id, k, is_clone, cp, ob, op, &call))
        buf_printf(b, "if (_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == %d) { %s } ", tr, tr, k, call.p);
      free(call.p);
    }
    if (is_clone) buf_printf(b, "if (_t%d && sp_gc_is_frozen(_t%d.v.p)) sp_gc_freeze(_t%d.v.p); ", to, tv, tr);
    buf_printf(b, "_t%d; })", tr);
  }
  else {
    buf_puts(b, "sp_poly_dup(");
    emit_expr(c, recv, b);
    buf_printf(b, ", %d)", is_clone);
  }
  if (nd) {
    buf_printf(b, "; if (_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (0", td, td);
    for (int k = 0; k < c->nclasses; k++) if (c->classes[k].is_data) buf_printf(b, " || _t%d.cls_id == %d", td, k);
    buf_printf(b, ")) sp_gc_freeze(_t%d.v.p); _t%d; })", td, td);
  }
}

/* Whether freeze on a value of type rt modifies real GC-header / object state
   and therefore must not take the identity shortcut. */
static int fd_freeze_stateful(TyKind rt) {
  if (ty_is_object(rt)) return 1;
  switch (rt) {
  case TY_POLY:
  case TY_MUTEX:     case TY_QUEUE:      case TY_CONDVAR:
  case TY_FIBER:     case TY_THREAD:     case TY_RANDOM:
  case TY_DIR:       case TY_ADDRINFO:   case TY_IO:
  case TY_ENUMERATOR: case TY_METHOD:    case TY_OPENSTRUCT:
  case TY_CURRY:     case TY_MATCHDATA:  case TY_EXCEPTION:
  case TY_TIME:
    return 1;
  default:
    return 0;
  }
}

/* Identity / self-copy methods (freeze, dup, clone, itself) on values that are
   not claimed by a user override or earlier object-copy arm. */
static int emit_fd_self_copy_arms(Compiler *c, int id, Buf *b, const NodeTable *nt,
                                  const char *name, int recv, int argc, uint8_t fdm,
                                  Repr rr, TyKind rt) {
  if (!fd_is_self_copy_op(fdm)) return 0;
  /* a generated READER or user method on the class owns it (#4190, #5450);
     not for a call an alias captured the builtin for (builtin_only).
     A boxed receiver of a name the program defines takes the per-class
     dispatch (except itself while a method of the name calls super). */
  if (fd_obj_owns_method(c, id, rt, name)) return 0;
  /* (a class known where the call is -- a constant, or self for freeze, dup and clone -- whose own class
     method of the name answers; a class body's `itself` is still taken for the class) */
  if (!cplan_builtin_call(c, id) && rt == TY_CLASS &&
      (fdm != FDM_ITSELF || nt_is_const_ref_kind(nt_kind(nt, recv))) &&
      class_recv_user_cmethod(c, id, recv, name) >= 0) return 0;
  if (!cplan_builtin_call(c, id) && argc == 0 && rr.kind == RK_BOXED && user_defines_or_reads(c, name) &&
      (fdm != FDM_ITSELF || !user_defines_calls_super(c, name))) return 0;
  /* (a boxed receiver that may hold a class with a class method of the name, `def self.dup`, beside a class
     whose instance method of it is never made: the class-method dispatch's) */
  if (!cplan_builtin_call(c, id) && nt_kind(nt, recv) != NK_SelfNode && rr.kind == RK_BOXED &&
      !g_arm.builtin_arm && g_cg.fn.cls_tag_skip != id && cplan_boxed_cmethod(c, id, name)) return 0;
  /* main is an Object: a method Object's chain holds (a module
     `Object.include` gave it, `Mine#clone`) answers ahead of Kernel's */
  if (!cplan_builtin_call(c, id) && nt_kind(nt, recv) == NK_SelfNode && self_is_main_raw(c, recv) &&
      cplan_core_method(c, id, CORE_OBJECT, name) >= 0) return 0;

  int is_dup_clone = fdm == FDM_DUP || fdm == FDM_CLONE;
  int recv_native = ty_is_object(rt) &&
                    (c->classes[ty_object_class(rt)].is_native_class ||
                     c->classes[ty_object_class(rt)].nsub_root > 0);   /* #9269 */
  int freeze_stateful = fdm == FDM_FREEZE && fd_freeze_stateful(rt);

  /* itself is pure identity for every receiver, hashes included; the
     hash exclusion below is for freeze/dup/clone, which need real
     handling on the reference types */
  if (argc == 0 && fdm == FDM_ITSELF) { emit_expr_as_value_of(c, recv, id, b); return 1; }
  /* a Class or Module's dup and clone are a new anonymous class or module
     with the receiver's methods, which a compiled program cannot make */
  if (is_dup_clone && rt == TY_CLASS && rr.kind != RK_BOXED)
    unsupported_feature(c, id, "dup or clone of a Class or Module (a new anonymous copy of it)");
  /* a Time is a reference: dup and clone answer a new Time, which a later
     localtime / utc changes apart from the receiver */
  if (is_dup_clone && rt == TY_TIME && rr.kind != RK_BOXED) {
    emit_fd_time_copy(c, id, nt, recv, fdm, b);
    return 1;
  }
  /* clone(freeze: _) on an immutable value is the value itself; the
     keyword can't unfreeze what has no mutable state (#2379) */
  if (argc == 1 && fdm == FDM_CLONE &&
      (rt == TY_INT || rt == TY_FLOAT || rt == TY_BOOL ||
       rt == TY_NIL || rt == TY_SYMBOL ||
       rt == TY_RATIONAL || rt == TY_COMPLEX || rt == TY_BIGINT)) {
    int dn2; const int *dv2 = nt_call_args(nt, id, &dn2);
    if (dn2 == 1 && nt_kind(nt, dv2[0]) == NK_KeywordHashNode) {
      /* clone(freeze: false) on an always-frozen immediate can't produce an
         unfrozen copy: CRuby raises ArgumentError. freeze: true / nil (and a
         non-immediate like Range) return the value. (#2597) */
      int fval = kwh_lookup(nt, dv2[0], "freeze");
      NodeKind fk = fval >= 0 ? nt_kind(nt, fval) : NK_NONE;
      const char *icn = rt == TY_FLOAT ? "Float" : rt == TY_SYMBOL ? "Symbol"
                      : rt == TY_NIL ? "NilClass"
                      : (rt == TY_INT || rt == TY_BIGINT) ? "Integer" : NULL;
      if (fk == NK_FalseNode && icn) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
        buf_printf(b, "), (sp_raise_cls(\"ArgumentError\", \"can't unfreeze %s\"), %s))",
                   icn, default_value_from_compiler(c, rt));
        return 1;
      }
      emit_expr_as_value_of(c, recv, id, b); return 1;
    }
  }
  /* dup/clone of a boxed plain object copies (Object.new included); the
     identity shortcut would alias the original and o.dup == o would
     misreport true */
  if (argc == 0 && is_dup_clone && rr.kind == RK_BOXED) {
    emit_fd_boxed_dup(c, id, recv, fdm == FDM_CLONE ? 1 : 0, b);
    return 1;
  }
  /* clone(freeze: <literal>) on a poly receiver: the immutability of the
     runtime value decides whether `freeze: false` raises, so dispatch on the
     tag at runtime (#3033) */
  if (argc == 1 && fdm == FDM_CLONE && rr.kind == RK_BOXED && g_clone_dispatch_id != id) {
    int cn; const int *cv = nt_call_args(nt, id, &cn);
    if (cn == 1 && cv && nt_kind(nt, cv[0]) == NK_KeywordHashNode) {
      int fval = kwh_lookup(nt, cv[0], "freeze");
      NodeKind fk = fval >= 0 ? nt_kind(nt, fval) : NK_NONE;
      /* (a value known only at run time, where a program's clone keeps the call from being split over its
         values: true, false or nil, checked as it runs) */
      int lit = fk == NK_FalseNode || fk == NK_TrueNode || fk == NK_NilNode;
      if (lit || fval >= 0) {
        emit_boxed_clone_freeze(c, id, recv, lit ? -1 : fval,
                                fk == NK_FalseNode ? 0 : fk == NK_TrueNode ? 1 : -1, b);
        return 1;
      }
    }
  }
  if (argc != 0) return 0;
  /* IO#dup/#clone: a new handle on its own dup(2) of the descriptor */
  if (is_dup_clone && rt == TY_IO) {
    buf_puts(b, "sp_File_dup("); emit_expr(c, recv, b); buf_printf(b, ", %d)", fdm == FDM_CLONE ? 1 : 0);
    return 1;
  }
  /* Arrays of objects and tables of numeric rows both store pointers. */
  if (fdm == FDM_DUP && ty_is_ptr_array(rt) && rr.kind != RK_BOXED) {
    buf_puts(b, "sp_PtrArray_dup("); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  /* Dir#dup allocates a distinct, closed object with no path. */
  if (fdm == FDM_DUP && rt == TY_DIR) {
    buf_puts(b, "sp_dir_dup_handle("); emit_expr(c, recv, b); buf_puts(b, ")");
    return 1;
  }
  /* Proc#dup/#clone: a distinct shallow copy (#3048) */
  if (is_dup_clone && rt == TY_PROC) {
    buf_puts(b, "sp_proc_dup("); emit_expr(c, recv, b); buf_printf(b, ", %d)", fdm == FDM_CLONE ? 1 : 0);
    return 1;
  }
  if (!freeze_stateful && !ty_is_hash(rt) &&
      !(is_dup_clone && (rt == TY_STRING || ty_is_array(rt) || recv_native))) {
    emit_expr_as_value_of(c, recv, id, b); return 1;
  }
  if (rt == TY_STRING && is_dup_clone) {
    /* clone preserves the frozen state; dup always returns an unfrozen copy.
       sp_str_dup, not dup_external: byte_len-aware, carries embedded NULs.
       A shared String handle keeps its frozen flag on the handle, and reads
       back as a fresh copy that never carries it: clone asks the handle,
       as frozen? does, or the clone of a frozen String came back unfrozen. */
    Buf clref; memset(&clref, 0, sizeof clref);
    if (fdm == FDM_CLONE && strbuf_slot_text(c, recv, &clref)) {
      int th = ++g_tmp;
      buf_printf(b, "({ sp_String *_t%d = %s; !_t%d ? (const char *)NULL :"
                    " sp_String_is_frozen(_t%d) ? sp_str_frozen_copy(sp_String_cstr(_t%d)) : sp_str_dup(sp_String_cstr(_t%d)); })",
                 th, clref.p, th, th, th, th);
      free(clref.p);
      return 1;
    }
    free(clref.p);
    buf_printf(b, "%s(", fdm == FDM_CLONE ? "sp_str_clone_val" : "sp_str_dup");
    emit_expr(c, recv, b);
    buf_puts(b, ")");
    return 1;
  }
  return 0;
}

/* then / yield_self: pass receiver to block, return block result (or a
   1-element Enumerator when called with no block and no arguments). */
static int emit_fd_then(Compiler *c, int id, Buf *b, const NodeTable *nt,
                        const char *name, int recv, TyKind rt) {
  if (ty_is_object(rt) && cplan_has_method(c, id, ty_object_class(rt), name, 0)) return 0;
  if (rt == TY_POLY && !g_arm.builtin_arm && user_defines_or_reads(c, name)) return 0;
  int blk = nt_ref(nt, id, "block");
  /* with NO block, an enumerator of one element -- the receiver (#4028),
     named `then` for either name, as CRuby's yield_self is then's alias */
  if (blk < 0 && nt_ref(nt, id, "arguments") < 0) {
    buf_puts(b, "sp_enum_of_one(");
    emit_boxed(c, recv, b);
    buf_puts(b, ", SPL(\"then\"))");
    return 1;
  }
  if (blk < 0) return 0;
  const char *bp0 = block_param_name(c, blk, 0); if (bp0) bp0 = rename_local(bp0);
  int blk_body = nt_ref(nt, blk, "body");
  int then_bn = 0; const int *then_bb = blk_body >= 0 ? nt_arr(nt, blk_body, "body", &then_bn) : NULL;
  if (then_bn < 1) return 0;
  Scope *tsc = bp0 ? comp_scope_of(c, blk) : NULL;
  LocalVar *tlv0 = (tsc && bp0) ? scope_local(tsc, bp0) : NULL;
  Repr tlvr = tlv0 ? repr_of_slot(c, tlv0) : (Repr){ .kind = RK_NONE, .as_ty = TY_UNKNOWN };
  int recv_h = (rt == TY_STRING);
  int use_shadow_th = tlv0 && (tlvr.as_ty != rt || tlvr.handle != recv_h) && rt != TY_UNKNOWN;
  int then_view = use_shadow_th ? view_push_iteration(c, blk, rt, -1) : -1;
  /* the tail's type as the arm typed it (the fact just applied), or
     as the analysis settled it */
  TyKind body_ty = repr_as_ty(c, then_bb[then_bn - 1]);
  int tr = ++g_tmp, tres = ++g_tmp;
  Buf rb; memset(&rb, 0, sizeof rb);
  /* (a receiver with no type, one that raises before it has a value (`(p x.missing).then { }`),
     is held boxed: its C type is no slot's) */
  int recv_untyped = rt == TY_UNKNOWN;
  if (recv_h) emit_strbuf_handle_of(c, recv, &rb);
  else if (recv_untyped) emit_boxed(c, recv, &rb);
  else rb = expr_buf(c, recv);
  emit_indent(g_pre, g_indent); emit_repr_ctype(c, repr_rendered(c, recv_untyped ? TY_POLY : rt, recv_h), g_pre);
  buf_printf(g_pre, " _t%d = %s;", tr, rb.p ? rb.p : ""); free(rb.p);
  if (recv_h) { buf_puts(g_pre, " "); emit_gc_root_tmp_h(c, TY_STRING, 1, tr, g_pre); }
  buf_puts(g_pre, "\n");
  /* Declare tres at outer scope so it is visible after any shadow block */
  emit_indent(g_pre, g_indent); emit_ctype(c, body_ty, g_pre);
  buf_printf(g_pre, " _t%d;\n", tres);
  int bodyIndent = g_indent;
  if (use_shadow_th) {
    emit_indent(g_pre, g_indent); buf_puts(g_pre, "{\n");
    bodyIndent = g_indent + 1;
    emit_indent(g_pre, bodyIndent); emit_repr_ctype(c, repr_rendered(c, rt, recv_h), g_pre);
    buf_printf(g_pre, " lv_%s = _t%d;\n", bp0, tr);
  }
  else if (bp0) {
    emit_indent(g_pre, g_indent); buf_printf(g_pre, "lv_%s = _t%d;\n", bp0, tr);
  }
  for (int j = 0; j < then_bn - 1; j++) emit_stmt(c, then_bb[j], g_pre, bodyIndent);
  int save_ind = g_indent; g_indent = bodyIndent;
  Buf vb = expr_buf(c, then_bb[then_bn - 1]);
  g_indent = save_ind;
  emit_indent(g_pre, bodyIndent); buf_printf(g_pre, "_t%d = %s;\n", tres, vb.p ? vb.p : "0"); free(vb.p);
  if (use_shadow_th) { emit_indent(g_pre, g_indent); buf_puts(g_pre, "}\n"); }
  if (then_view >= 0) view_pop(c, then_view);
  buf_printf(b, "_t%d", tres);
  return 1;
}

int emit_call_freeze_dup_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc) {
  if (recv < 0) return 0;
  static const ObjNameOp fd_ops[] = {
    {"freeze",     FDM_FREEZE},
    {"frozen?",    FDM_FROZEN_P},
    {"dup",        FDM_DUP},
    {"clone",      FDM_CLONE},
    {"itself",     FDM_ITSELF},
    {"to_h",       FDM_TO_H},
    {"nil?",       FDM_NIL_P},
    {"then",       FDM_THEN},
    {"yield_self", FDM_THEN},
  };
  uint8_t fdm = OBJ_NAME_OP(fd_ops, name);
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;

  if (emit_fd_stage1_arms(c, id, b, nt, name, recv, argc, fdm, rr, rt)) return 1;
  if (emit_fd_freeze_frozen_arms(c, recv, argc, fdm, rr, rt, b)) return 1;
  if (emit_fd_object_copy(c, id, b, nt, name, recv, fdm, rr, rt)) return 1;

  /* nil? on a pointer-backed Enumerator: NULL encodes nil, as elsewhere */
  if (argc == 0 && fdm == FDM_NIL_P && rt == TY_ENUMERATOR) {
    buf_puts(b, "("); emit_expr(c, recv, b); buf_puts(b, " == NULL)");
    return 1;
  }

  if (emit_fd_self_copy_arms(c, id, b, nt, name, recv, argc, fdm, rr, rt)) return 1;
  if (fdm == FDM_THEN && emit_fd_then(c, id, b, nt, name, recv, rt)) return 1;
  return 0;
}

/* `x&.freeze` over a receiver that hands on the shared
   handle (a variable's, a write's, an attribute assignment's): the guard
   holds that handle, not a copy of its bytes, so the freeze reaches every
   name of the String, and the call answers it (or its frozen face), or nil. */
static int emit_safe_nav_freeze_handle(Compiler *c, int id, const char *name, int recv, Buf *b) {
  if (g_cg.arm.sn_skip == id || !is_freeze_name(name) || call_plain_argc(c, id) != 0 ||
      nt_ref(c->nt, id, "block") >= 0 || cplan_user(c, id).dispatch != CP_NONE) return 0;
  /* a receiver a caller already holds as the handle (emit_bang_self_handle
     binds it) is taken as it is */
  if (!ty_is_string(repr_as_ty(c, recv)))
    return 0;
  /* (held inline: the receiver can name a temp of the expression around it) */
  int t = ++g_tmp;
  buf_printf(b, "({ sp_String *_sn%d = ", t);
  emit_strbuf_handle_of(c, recv, b);
  buf_printf(b, "; SP_GC_ROOT(_sn%d); ", t);
  if (native_handle_wanted(c, id))
    buf_printf(b, "_sn%d ? sp_String_freeze(_sn%d) : (sp_String *)NULL; })", t, t);
  else
    buf_printf(b, "_sn%d ? sp_str_freeze_val(sp_strbuf_read(sp_String_freeze(_sn%d))) : (const char *)NULL; })", t, t);
  return 1;
}

/* Does subtree n provably run no code of the program's, and assign no
   variable named `nm` of the kind of read node `rk` (any local, instance,
   class or global variable)? A whitelist: literals, variable reads, the
   statements, conditions and array literals around them, an interpolation of
   plain values, and a call of a builtin on plain values -- a receiver and
   arguments that pass ty_runs_no_code, no block, no name the program
   defines, none that dispatches by name (send, method, the reflective
   setters). Anything else may run a user method (to_s, ===, ==, <=>, inspect,
   a setter, method_missing, a proc) that reassigns a variable with no
   assignment in sight. */
static int sn_reflective_name(const char *s) {
  static const char *const names[] = {
    "send", "public_send", "__send__", "method", "public_method", "instance_variable_set",
    "class_variable_set", "instance_eval", "instance_exec", "class_eval", "module_eval", "class_exec",
    "module_exec", "eval", "binding", "define_method", "const_set", "set_trace_func", "tap", "then",
    "yield_self", "extend", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(names[i], s)) return 1;
  return 0;
}
static int sn_runs_no_code(Compiler *c, int n, NodeKind rk, const char *nm, int *wrote) {
  const NodeTable *nt = c->nt;
  if (n < 0) return 1;
  NodeKind k = nt_kind(nt, n);
  uint32_t t = nt_kind_traits(k);
  if (nt_is_read_or_lit_kind(k) && k != NK_ConstantPathNode) return 1;
  if ((t & NTK_VAR_SLOT) && (t & NTK_ASSIGN_W) && !((t & NTK_AND_W) && !(t & NTK_LOCAL))) {
    /* (a write of the receiver's own variable: the read is not the String the call has) */
    const char *wn = nt_str(nt, n, "name");
    uint32_t rslot = rk == NK_LocalVariableReadNode ? NTK_LOCAL
                   : rk == NK_InstanceVariableReadNode ? NTK_IVAR
                   : rk == NK_ClassVariableReadNode ? NTK_CVAR : NTK_GVAR;
    if ((t & rslot) && (!wn || !nm || sp_streq(wn, nm))) { *wrote = 1; return 0; }
  } else switch (k) {
    case NK_StatementsNode: case NK_ParenthesesNode: case NK_IfNode: case NK_UnlessNode:
    case NK_ElseNode: case NK_AndNode: case NK_OrNode: case NK_ArrayNode:
      break;
    case NK_InterpolatedStringNode: {
      int pn = 0; const int *ps = nt_arr(nt, n, "parts", &pn);
      for (int i = 0; i < pn; i++) {
        if (nt_kind(nt, ps[i]) == NK_StringNode) continue;
        if (nt_kind(nt, ps[i]) != NK_EmbeddedStatementsNode) return 0;
        int body = nt_ref(nt, ps[i], "statements"), bn = 0;
        const int *bv = body >= 0 ? nt_arr(nt, body, "body", &bn) : NULL;
        if (!sn_runs_no_code(c, body, rk, nm, wrote) || bn < 1 || !ty_runs_no_code(repr_as_ty(c, bv[bn - 1]))) return 0;
      }
      return 1;
    }
    case NK_CallNode: {
      const char *cn = nt_str(nt, n, "name");
      int recv = nt_ref(nt, n, "receiver");
      if (nt_ref(nt, n, "block") >= 0) return 0;
      /* (an element read of a variable or constant, `names[0]`, runs the program's
         `[]` or a Hash's default block only when there is one) */
      int plain = call_is_scalar_op(c, n) || call_is_field_read(c, n) ||
                  (cn && is_aref_name(cn) && recv >= 0 &&
                   (nt_kind(nt, recv) == NK_LocalVariableReadNode || nt_kind(nt, recv) == NK_InstanceVariableReadNode ||
                    nt_kind(nt, recv) == NK_GlobalVariableReadNode || nt_kind(nt, recv) == NK_ConstantReadNode) &&
                   !any_class_defines(c, "[]") && !prog_has_hash_default_block(c));
      if (!plain && (!cn || recv < 0 || sn_reflective_name(cn) || !ty_runs_no_code(repr_as_ty(c, recv)) ||
                     cplan_has_method(c, n, -1, cn, CT_TOP) || cplan_builtin_reopened_defines(c, cn)))
        return 0;
      int ac; const int *av = nt_call_args(nt, n, &ac);
      if (!sn_runs_no_code(c, recv, rk, nm, wrote)) return 0;
      for (int i = 0; i < ac; i++) {
        NodeKind ak = nt_kind(nt, av[i]);
        if (!plain && (nt_is_nonpos_arg_kind(ak) ||
                       !ty_runs_no_code(repr_as_ty(c, av[i]))))
          return 0;
        if (!sn_runs_no_code(c, av[i], rk, nm, wrote)) return 0;
      }
      return 1;
    }
    default:
      return 0;
  }
  { int _ch; for (NtChildIter _ci = nt_children(nt, n); nt_child_next(nt, &_ci, &_ch); ) if (!sn_runs_no_code(c, _ch, rk, nm, wrote)) return 0; }
  return 1;
}

/* The String receiver `recv` of the `&.` call id, whose arguments can change
   a String in place (operand_may_change_string, or a proc): CRuby evaluates
   the receiver first, and the call sees the change. When the receiver is a
   variable and the arguments provably run no code of the program's and do
   not assign it (sn_runs_no_code), the result is 1: the call reads the
   variable again after them, where the guard's bytes were read before. Code
   that does run (a to_s, a setter, a proc) can reassign the variable with no
   assignment in sight, and then the call keeps the guard's bytes, as it did;
   a computed-name send is left to the operand order it had before its guard
   (3): that binds a state read ahead of an argument that can reassign it, and
   reads a local after a method that changes its parameter in place. 2 when the
   receiver is a call publishing a shared handle: the guard holds that handle,
   which is the receiver whatever the arguments run, and the call reads its
   String after them. Otherwise 0 (in the default build a call's String answer
   has no variable to read again). */
static int sn_args_run_late(Compiler *c, int id, int recv) {
  const NodeTable *nt = c->nt;
  int argc = 0;
  const int *argv = call_args(nt, id, &argc);
  int chg = 0, nd = 0;
  nt_arr(nt, id, "dyn_send_arms", &nd);
  for (int i = 0; i < argc; i++) {
    if (nt_kind(nt, argv[i]) == NK_BlockArgumentNode) continue;
    /* (a proc an argument calls can change it; a send's name is a symbol
       read, which runs none unless it changes a String itself) */
    chg |= operand_may_change_string(c, argv[i]) || (!(nd && i == 0) && subtree_may_run_proc(c, argv[i]));
  }
  NodeKind k = nt_kind(nt, recv);
  int var = k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode ||
            k == NK_GlobalVariableReadNode;
  /* An argument may rebind the variable without mutating its String. */
  if (!chg && !(var && argc > 0)) return 0;
  if (var) {
    const char *vn = nt_str(nt, recv, "name");
    int plain = 1, wrote = 0;
    for (int i = 0; i < argc && plain; i++) plain = sn_runs_no_code(c, argv[i], k, vn, &wrote);
    if (plain) return chg ? 1 : 0;
    /* Hold the original receiver and read its bytes after the arguments. */
    return 2;
  }
  return 2;
}
/* Emit the result of a safe-nav guard: an inline ternary when the value arm
   hoisted no statements into `pre`, or a statement `if (ok_cond)` into `g_pre`
   holding a rooted result temp `_t<rsv>` (or void when `no_value` is set). */
static void emit_sn_guarded_result(Compiler *c, const char *nil_cond, const char *ok_cond,
                                   const char *nilv, const char *val, const char *pre,
                                   TyKind slot_ty, int slot_h, int no_value, Buf *b) {
  int has_pre = pre && pre[0];
  if (!has_pre) {
    if (no_value)
      buf_printf(b, "(%s ? %s : ((void)(%s), %s))", nil_cond, nilv, val ? val : "0", nilv);
    else
      buf_printf(b, "(%s ? %s : (%s))", nil_cond, nilv, val ? val : "");
    return;
  }
  if (no_value) {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "if (%s) {\n", ok_cond);
    buf_puts(g_pre, pre);
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "  (void)(%s);\n", val ? val : "");
    emit_indent(g_pre, g_indent);
    buf_puts(g_pre, "}\n");
    buf_puts(b, nilv);
    return;
  }
  int rsv = ++g_tmp;
  emit_indent(g_pre, g_indent);
  if (oint_kind(slot_ty)) buf_puts(g_pre, oint_ctype(slot_ty));
  else emit_repr_ctype(c, repr_rendered(c, slot_ty, slot_h), g_pre);
  buf_printf(g_pre, " _t%d = %s;\n", rsv, nilv);
  if (ty_gc_holds_refs(c, slot_ty))
    emit_gc_root_tmp_lines_h(c, slot_ty, slot_h, rsv, g_indent, g_pre);
  else {
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "(void)_t%d;\n", rsv);
  }
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "if (%s) {\n", ok_cond);
  buf_puts(g_pre, pre);
  emit_indent(g_pre, g_indent);
  buf_printf(g_pre, "  _t%d = (%s);\n", rsv, val ? val : "");
  emit_indent(g_pre, g_indent);
  buf_puts(g_pre, "}\n");
  buf_printf(b, "_t%d", rsv);
}

/* Guaranteed-nil receiver (`nil&.foo` or a nil-only local with a block):
   run receiver side effects if any, then answer the call's nil value. */
static void emit_sn_nil_recv(Compiler *c, int id, int recv, int lzsrc, TyKind idt, Buf *b) {
  int opt = repr_opt_producer(c, id);
  if (lzsrc < 0 && subtree_has_side_effect(c, recv)) {
    buf_puts(b, "((void)(");
    emit_expr(c, recv, b);
    const char *dv = opt ? oint_nil(idt) : default_value_from_compiler(c, idt);
    buf_printf(b, "), %s)", dv ? dv : "0");
    return;
  }
  const char *dv = opt ? oint_nil(idt) : default_value_from_compiler(c, idt);
  buf_puts(b, dv ? dv : "0");
}

/* Fast inline guard for poly builtins that answer an unboxed scalar: box the
   value arm to match `sp_box_nil()` (#3899). Returns 0 if the arm hoists
   statements or does not apply, letting the general boxed guard handle it. */
static int emit_sn_boxed_scalar_fast(Compiler *c, int id, const NodeTable *nt,
                                     const char *name, int recv, TyKind rrt, Buf *b) {
  if (g_cg.arm.sn_skip == id || nt_ref(nt, id, "block") >= 0) return 0;
  TyKind nat = cg_natural_type(c, id);
  int boxit = (nat != TY_POLY && nat != TY_UNKNOWN && nat != TY_VOID &&
               !ty_is_array(nat) && nat != TY_STRING);
  if (!boxit || user_defines_or_reads(c, name)) return 0;
  int tsn = ++g_tmp;
  size_t b0 = b->len;
  int hoisted = 0;
  buf_printf(b, "({ sp_RbVal _sn_%d = ", tsn); emit_expr(c, recv, b);
  buf_printf(b, "; _sn_%d.tag == SP_TAG_NIL ? sp_box_nil() : ", tsn);
  if (g_argov.n < MAX_ARG_OVERRIDE) {
    view_bind(recv, "_sn_%d", tsn);
    int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
    /* Re-enter with the call's NATURAL type so dispatches that read it render
       the unboxed answer `emit_boxed_text` expects, and with `recv` viewed as
       TY_POLY so its emitter unboxes `_sn_`. */
    int vw = view_push(c, id, nat);
    int vr = rrt != TY_POLY ? view_push(c, recv, TY_POLY) : -1;
    Buf vb = {0}, pb = {0};
    Buf *sv_pre = g_pre; g_pre = &pb;
    emit_expr(c, id, &vb);
    g_pre = sv_pre;
    hoisted = pb.len > 0;
    free(pb.p);
    if (vr >= 0) view_pop(c, vr);
    view_pop(c, vw);
    g_cg.arm.sn_skip = sv_skip;
    view_unbind(g_argov.n - 1);
    if (!hoisted) emit_boxed_text(c, nat, vb.p ? vb.p : "", b);
    free(vb.p);
  }
  else emit_expr(c, id, b);
  if (!hoisted) {
    buf_puts(b, "; })");
    return 1;
  }
  b->len = b0;
  if (b->p) b->p[b0] = '\0';
  return 0;
}

/* General safe-nav guard for a boxed (`RK_BOXED`) receiver (#3269, #4070). */
static void emit_sn_boxed_guard(Compiler *c, int id, const NodeTable *nt,
                                int recv, TyKind rrt, TyKind idt, Buf *b) {
  int tsn = ++g_tmp;
  int ret2_h = native_handle_wanted(c, id);
  TyKind ret2 = ret2_h ? TY_STRING : idt;
  Buf rsn = expr_buf(c, recv);
  emit_indent(g_pre, g_indent);
  emit_root_rbval(g_pre, tsn, rsn.p, "\n");
  free(rsn.p);
  /* Whether the answer can hold a nil in its own C slot (oint, String, Array,
     or a heap GC pointer) so both arms share that slot unboxed. */
  int sn_gcptr = (ret2_h || ty_gc_rootable(c, ret2)) && ret2 != TY_POLY &&
                 (ret2 != TY_STRING || ret2_h) && !ty_is_array(ret2) && !ty_is_struct_valued(ret2);
  int sn_ptr = (ret2 == TY_INT || ret2 == TY_FLOAT || ret2 == TY_STRING ||
                ty_is_array(ret2) || sn_gcptr);
  Buf nb = {0}, vb2 = {0}, preb = {0};
  if (oint_kind(ret2)) buf_puts(&nb, oint_nil(ret2));
  else if (ret2 == TY_STRING && !ret2_h) buf_puts(&nb, "((const char *)NULL)");
  else if (ty_is_array(ret2)) {
    const char *ak = repr_array_cname(ret2);
    buf_printf(&nb, "((sp_%sArray *)NULL)", ak ? ak : "Poly");
  }
  else if (sn_gcptr) {
    buf_puts(&nb, "((");
    emit_repr_ctype(c, repr_rendered(c, ret2, ret2_h), &nb);
    buf_puts(&nb, ")NULL)");
  }
  else buf_puts(&nb, "sp_box_nil()");
  Buf *sv_pre = g_pre;
  g_pre = &preb;
  if (g_argov.n < MAX_ARG_OVERRIDE) {
    view_bind(recv, "_t%d", tsn);
    int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
    TyKind natg = ret2 == TY_POLY ? cg_natural_type(c, id) : ret2;
    const char *cnm = nt_str(nt, id, "name");
    if (ret2 == TY_POLY && natg == TY_POLY &&
        !user_defines_or_reads(c, cnm) && ty_poly_hash_face_name(cnm)) {
      int fv = view_push_face(recv, TY_POLY_POLY_HASH);
      TyKind fac = cg_natural_type(c, id);
      view_pop(c, fv);
      if ((ty_is_array(fac) || fac == TY_ENUMERATOR) &&
          an_poly_concrete(c, id, cnm, fac) == fac) natg = fac;
    }
    if (ret2 == TY_POLY && natg == TY_POLY && nt_ref(nt, id, "block") < 0 &&
        nt_ref(nt, id, "arguments") < 0 && poly_blockless_enum_name(cnm) &&
        cplan_targets(c, id, NULL, 0) == 0 && !cplan_boxed_own_call(c, id))
      natg = TY_ENUMERATOR;
    int gbox = (!sn_ptr && ret2 == TY_POLY && natg != TY_POLY && !ty_is_unknown_or_void(natg));
    int vr = rrt != TY_POLY ? view_push(c, recv, TY_POLY) : -1;
    if (oint_kind(ret2)) emit_oint_expr(c, id, ret2, &vb2);
    else if (sn_ptr) emit_expr(c, id, &vb2);
    else if (gbox) {
      Buf gvb = {0};
      int vw = view_push(c, id, natg);
      emit_expr(c, id, &gvb);
      view_pop(c, vw);
      emit_boxed_text(c, natg, gvb.p ? gvb.p : "", &vb2);
      free(gvb.p);
    }
    else emit_boxed(c, id, &vb2);
    if (vr >= 0) view_pop(c, vr);
    g_cg.arm.sn_skip = sv_skip;
    view_unbind(g_argov.n - 1);
  }
  else unsupported_feature(c, id, "`&.` calls nested this deep");   /* override table full: no slot for the receiver */
  g_pre = sv_pre;
  char nilc[40], okc[40];
  snprintf(nilc, sizeof nilc, "_t%d.tag == SP_TAG_NIL", tsn);
  snprintf(okc, sizeof okc, "_t%d.tag != SP_TAG_NIL", tsn);
  emit_sn_guarded_result(c, nilc, okc, nb.p ? nb.p : "sp_box_nil()", vb2.p, preb.p,
                         sn_ptr ? ret2 : TY_POLY, sn_ptr ? ret2_h : 0, 0, b);
  free(nb.p); free(vb2.p); free(preb.p);
}

/* Hoist and root the guarded concrete receiver temp `_t<tsn>` into `g_pre`
   and format its nil test into `nilt`. Returns `tsn`. */
static int emit_sn_concrete_recv_tmp(Compiler *c, int id, int recv, TyKind rrt,
                                     int sn_obj, int sn_scalar, int sn_cont, int sn_ptr, int sn_cls,
                                     int *out_late, int *out_hold, int *out_tsh, int *out_tsb,
                                     char *nilt, size_t nilt_sz) {
  int tsn = ++g_tmp;
  int plain_str = rrt == TY_STRING && !sn_obj && !sn_scalar && !sn_cont;
  int sn_hold = plain_str && repr_call_returns_handle(c, recv);
  int sn_late = plain_str ? sn_args_run_late(c, id, recv) : 0;
  int tsh = -1, tsb = -1;
  Buf rsn = {0};
  if ((sn_late == 2 && !sn_hold) || sn_hold) {
    Buf hb = {0};
    emit_strbuf_handle_of(c, nt_paren_single(c->nt, recv), &hb);
    tsh = ++g_tmp;
    emit_indent(g_pre, g_indent);
    emit_root_ptr(g_pre, "sp_String", tsh, hb.p, "\n");
    free(hb.p);
    buf_printf(&rsn, "_t%d ? %s(_t%d) : (const char *)NULL",
               tsh, sn_hold ? "sp_String_cstr" : "sp_strbuf_read", tsh);
  }
  else if (sn_scalar) emit_oint_expr(c, recv, rrt, &rsn);
  else rsn = expr_buf(c, recv);

  emit_indent(g_pre, g_indent);
  if (sn_obj)
    emit_root_ptr_kind(g_pre, c->classes[ty_object_class(rrt)].c_name, NULL, tsn, rsn.p, "\n");
  else if (sn_scalar)
    buf_printf(g_pre, "%s _t%d = %s; %s _snv%d = _t%d.v;\n", oint_ctype(rrt), tsn,
               rsn.p ? rsn.p : oint_nil(rrt), c_type_name(rrt), tsn, tsn);
  else if (sn_cls)
    buf_printf(g_pre, "sp_Class _t%d = %s;\n", tsn, rsn.p ? rsn.p : "SP_CLASS_NIL");
  else if (sn_cont || sn_ptr) {
    emit_ctype(c, rrt, g_pre);
    buf_printf(g_pre, " _t%d = %s;", tsn, rsn.p ? rsn.p : "NULL");
    emit_operand_root(c, rrt, 0, tsn, g_pre);
    buf_puts(g_pre, "\n");
  }
  else
    emit_root_cstr(g_pre, tsn, rsn.p, "\n");
  free(rsn.p);

  if (sn_hold && !sn_late) {
    tsb = ++g_tmp;
    emit_indent(g_pre, g_indent);
    buf_printf(g_pre, "const char *_t%d = _t%d; (void)_t%d;\n", tsb, tsn, tsb);
  }
  if (sn_scalar) snprintf(nilt, nilt_sz, "_t%d.nil", tsn);
  else if (sn_cls) snprintf(nilt, nilt_sz, "sp_class_nil_p(_t%d)", tsn);
  else snprintf(nilt, nilt_sz, "_t%d == NULL", tsn);
  *out_late = sn_late; *out_hold = sn_hold; *out_tsh = tsh; *out_tsb = tsb;
  return tsn;
}

/* Safe-nav guard for nullable concrete receivers: heap objects, Strings,
   optional scalars (oint), typed containers, nullable pointers, and Class. */
static int emit_sn_concrete_guard(Compiler *c, int id, const NodeTable *nt,
                                  int recv, Repr rrr, TyKind idt, Buf *b) {
  TyKind rrt = rrr.as_ty;
  int sn_obj = ty_is_object(rrt) && rrr.kind != RK_VOBJ;
  int sn_scalar = oint_kind(rrt) && repr_has_opt(c, recv);
  int sn_cont = needs_root(rrt) && rrt != TY_POLY && rrt != TY_STRING && !ty_is_object(rrt);
  int sn_ptr = ty_null_is_nil(rrt) && rrt != TY_POLY && rrt != TY_STRING &&
               rrr.kind != RK_VOBJ && node_may_be_null_nil(c, recv);
  int sn_cls = rrt == TY_CLASS && rrr.kind != RK_BOXED && node_may_be_null_nil(c, recv);
  if (!(sn_obj || rrt == TY_STRING || sn_scalar || sn_cont || sn_ptr || sn_cls) ||
      g_cg.arm.sn_skip == id)
    return 0;

  int ret2_h = native_handle_wanted(c, id) || typed_elem_read_raw(rrt, id);
  TyKind ret2 = ret2_h ? TY_STRING : idt;
  int sn_late = 0, sn_hold = 0, tsh = -1, tsb = -1;
  char nilt[64], okc[72];
  int tsn2 = emit_sn_concrete_recv_tmp(c, id, recv, rrt, sn_obj, sn_scalar, sn_cont, sn_ptr, sn_cls,
                                       &sn_late, &sn_hold, &tsh, &tsb, nilt, sizeof nilt);
  Buf vbs = {0}, preb2 = {0};
  Buf *sv_pre = g_pre;
  g_pre = &preb2;
  if (g_argov.n < MAX_ARG_OVERRIDE) {
    int sn_base = g_argov.n, sn_argc = 0;
    const int *sn_argv = call_args(nt, id, &sn_argc);
    if (sn_late == 1 || sn_late == 2) emit_args_before_range_ends(c, sn_argv, sn_argc, &preb2);
    if (sn_late == 2) ran_first_bind_read(recv, tsh);
    else if (sn_late) {}
    else if (sn_hold) ran_first_bind(recv, tsb, tsh);
    else (void)(sn_scalar ? view_bind(recv, "_snv%d", tsn2) : view_bind(recv, "_t%d", tsn2));
    int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
    TyKind nat2 = ret2 == TY_POLY ? cg_natural_type(c, id) : ret2;
    int sn_box = (ret2 == TY_POLY && nat2 != TY_POLY && !ty_is_unknown_or_void(nat2));
    int vw = sn_box ? view_push(c, id, nat2) : -1;
    Buf vb = {0};
    if (oint_kind(ret2)) emit_oint_expr(c, id, ret2, &vb);
    else if (ret2_h && !sn_box) emit_strbuf_handle_of(c, id, &vb);
    else emit_expr(c, id, &vb);
    if (vw >= 0) view_pop(c, vw);
    g_cg.arm.sn_skip = sv_skip;
    view_unbind(sn_base);
    if (sn_box) emit_boxed_text(c, nat2, vb.p ? vb.p : "", &vbs);
    else buf_puts(&vbs, vb.p ? vb.p : "");
    free(vb.p);
  }
  else unsupported_feature(c, id, "`&.` calls nested this deep");   /* override table full: no slot for the receiver */
  g_pre = sv_pre;

  /* Compute nilv after emit_expr so default_value_from_compiler's rotating
     static buffer for value objects cannot be clobbered while emitting vbs. */
  const char *nilv;
  if (ret2 == TY_POLY) nilv = "sp_box_nil()";
  else if (oint_kind(ret2)) nilv = oint_nil(ret2);
  else if (ret2_h) nilv = "((sp_String *)NULL)";
  else if (ret2 == TY_STRING) nilv = "((const char *)NULL)";
  else {
    const char *dv = default_value_from_compiler(c, ret2);
    nilv = dv ? dv : "0";
  }
  int no_value = !ty_is_object(ret2) && !oint_kind(ret2) && !c_type_name(ret2);
  snprintf(okc, sizeof okc, "!(%s)", nilt);
  emit_sn_guarded_result(c, nilt, okc, nilv, vbs.p, preb2.p, ret2, ret2_h, no_value, b);
  free(vbs.p); free(preb2.p);
  return 1;
}

/* safe navigation (&.): a nil receiver answers nil, any other the call, guarded by a nil test */
int emit_call_safe_nav_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv) {
  if (recv < 0 || !comp_safe_nav(c, id)) return 0;
  int lzsrc = an_lazy_sn_guard_src(c, id);
  if (lzsrc >= 0) recv = lzsrc;
  Repr rrr = repr_of(c, recv), idr = repr_of(c, id);
  TyKind rrt = rrr.as_ty, idt = idr.as_ty;
  int only_nil = 0;
  if (rrr.kind == RK_BOXED && nt_ref(nt, id, "block") >= 0 &&
      nt_kind(nt, recv) == NK_LocalVariableReadNode && idt == TY_NIL) {
    LocalVar *lv = scope_local(comp_scope_of(c, recv), nt_str(nt, recv, "name"));
    only_nil = lv && lv->nil_only;
  }
  if (rrt == TY_NIL || only_nil) {
    emit_sn_nil_recv(c, id, recv, lzsrc, idt, b);
    return 1;
  }
  if (emit_safe_nav_freeze_handle(c, id, name, recv, b)) return 1;
  if (rrr.kind == RK_BOXED) {
    if (idr.kind == RK_BOXED && emit_sn_boxed_scalar_fast(c, id, nt, name, recv, rrt, b))
      return 1;
    if (g_cg.arm.sn_skip != id) {
      emit_sn_boxed_guard(c, id, nt, recv, rrt, idt, b);
      return 1;
    }
  }
  if (emit_sn_concrete_guard(c, id, nt, recv, rrr, idt, b)) return 1;
  /* Non-nullable concrete receivers still need their natural answer boxed when
     safe-nav widened the call result to poly (#4070). */
  if (idr.kind == RK_BOXED && g_cg.arm.sn_skip != id) {
    TyKind nat3 = cg_natural_type(c, id);
    if (nat3 != TY_POLY && nat3 != TY_UNKNOWN && nat3 != TY_VOID) {
      int sv_skip = g_cg.arm.sn_skip; g_cg.arm.sn_skip = id;
      int vw = view_push(c, id, nat3);
      Buf vb3 = {0};
      emit_expr(c, id, &vb3);
      view_pop(c, vw);
      g_cg.arm.sn_skip = sv_skip;
      emit_boxed_text(c, nat3, vb3.p ? vb3.p : "", b);
      free(vb3.p);
      return 1;
    }
  }
  return 0;
}
/* A read that can be rendered twice: a local, an ivar or self. */
static int plain_read_node(const NodeTable *nt, int node) {
  NodeKind k = nt_kind(nt, node);
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_SelfNode;
}

/* Kernel#=== is rb_equal: the same heap object is === to itself before
   its class's own #== runs, so `k === k` answers true even when that #==
   answers false. Only for operands read from a slot, which render twice
   with no effect; 0 otherwise, or when the class keeps no identity (a value
   type), has no #== of its own answering a boolean or a boxed value, or the
   argument cannot hold the receiver. */
static int emit_case_eq_identity(Compiler *c, int id, int recv, Buf *b) {
  const NodeTable *nt = c->nt;
  TyKind rt = repr_as_ty(c, recv);
  int argc = 0; const int *argv = call_args(nt, id, &argc);
  Repr ar = repr_of(c, argv[0]);
  TyKind at = ar.as_ty;
  int mi = cplan_implied_target(c, id, argv[0], ty_object_class(rt), "==", 0, NULL);
  if (mi < 0 || comp_ty_value_obj(c, rt) ||
      !(ty_is_object(at) || at == TY_POLY) || comp_ty_value_obj(c, at) ||
      !plain_read_node(nt, recv) || !plain_read_node(nt, argv[0])) return 0;
  Buf rb = expr_buf(c, recv), ab = expr_buf(c, argv[0]);
  if (ar.kind == RK_BOXED)
    buf_printf(b, "((%s).tag == SP_TAG_OBJ && (%s).v.p == (void *)(%s) || ",
               ab.p ? ab.p : "", ab.p ? ab.p : "", rb.p ? rb.p : "");
  else buf_printf(b, "((void *)(%s) == (void *)(%s) || ", ab.p ? ab.p : "", rb.p ? rb.p : "");
  free(rb.p); free(ab.p);
  /* a #== answering a boxed value is read for its truth, as rb_equal does */
  /* The condition path also reads scalar and nullable answers by their truth. */
  /* (asked first of the delegate's emitter, which tests a receiver that may be nil before it runs an == of any kind) */
  if (!emit_delegated_equality(c, id, 0, b)) {
    int ret = view_push(c, id, delegated_eq_type(c, id, ty_object_class(rt), "==", mi));
    emit_as_equality(c, id, 1, b);
    view_pop(c, ret);
  }
  buf_puts(b, ")");
  return 1;
}
/* The respond_to? a `defined?(recv.m)` asks (desugar_defined_method_call)
   of an object below BasicObject, which has no respond_to?: whether its class
   chain has a public m, or BasicObject does, as CRuby's lookup finds it. The
   receiver is evaluated for its effects. */
static int emit_blank_slate_defined_ask(Compiler *c, int id, int recv, int ci, Buf *b) {
  const NodeTable *nt = c->nt;
  int ac; const int *av = nt_call_args(nt, id, &ac);
  const char *m = ac == 1 && nt_kind(nt, av[0]) == NK_SymbolNode ? nt_str(nt, av[0], "value") : NULL;
  CplanPresence pr = { 0 };
  if (m) cplan_table_presence(c, ci, CT_REACH, m, &pr);
  int yes = m && ((cplan_has_method(c, -1, ci, m, CT_METHODS) && pr.vis == SP_VIS_PUBLIC) ||
                  call_attr_target(c, -1, ci, m, 0, NULL) || call_attr_target(c, -1, ci, m, CT_ATTR | CT_WRITER, NULL) ||
                  (basicobject_own_method(m) && !is_initialize_name(m) && !is_method_missing_method(m)));
  /* (a receiver that may hold nil answers by NilClass there) */
  if (m && repr_of(c, recv).may_nil && !view_nil_tested(c, recv)) {
    int nil_prog, nil_too = cplan_nil_responds_static(c, id, m, ac, av, &nil_prog);
    buf_printf(b, "({ void *_bsr%d = (void *)(", id);
    emit_expr(c, recv, b);
    buf_printf(b, "); _bsr%d ? %d : ", id, yes);
    if (nil_prog && nil_too != 2) buf_printf(b, "%d", nil_too);
    else {
      buf_puts(b, "sp_poly_responds_builtin(sp_box_nil(), ");
      emit_str_literal(b, m);
      buf_puts(b, ")");
    }
    buf_puts(b, "; })");
    return 1;
  }
  buf_puts(b, "((void)(");
  emit_expr_for_effect(c, recv, b);
  buf_printf(b, "), %d)", yes);
  return 1;
}




/* The statements of a class, module or program node, *n of them. */
static const int *plain_body(const NodeTable *nt, int node, int *n) {
  *n = 0;
  int body = nt_ref(nt, node, nt_kind(nt, node) == NK_ProgramNode ? "statements" : "body");
  return body >= 0 && nt_kind(nt, body) == NK_StatementsNode ? nt_arr(nt, body, "body", n) : NULL;
}
/* A statement of a class body that cannot leave it: a def, or an include
   or an attribute declaration with names only. */
static int plain_body_stmt(const NodeTable *nt, int st) {
  NodeKind k = nt_kind(nt, st);
  if (k == NK_DefNode) return nt_ref(nt, st, "receiver") < 0;
  if (k != NK_CallNode || nt_ref(nt, st, "receiver") >= 0 || nt_ref(nt, st, "block") >= 0) return 0;
  const char *nm = nt_str(nt, st, "name");
  if (!nm || !(sp_streq(nm, "include") || sp_streq(nm, "attr_reader") || sp_streq(nm, "attr_accessor"))) return 0;
  int an; const int *av = nt_call_args(nt, st, &an);
  for (int i = 0; i < an; i++) {
    NodeKind a = nt_kind(nt, av[i]);
    if (a != NK_ConstantReadNode && a != NK_SymbolNode) return 0;
  }
  return 1;
}
/* Is st, a statement of body, reached with nothing before it that can leave
   the body? */
static int body_reaches(const NodeTable *nt, const int *body, int n, int st) {
  for (int i = 0; i < n; i++) {
    if (body[i] == st) return 1;
    if (!plain_body_stmt(nt, body[i])) return 0;
  }
  return 0;
}
/* The main file's class or module `name`, written at its top level, that
   holds statement st (st < 0: the include of module `mod`, whose node is
   then answered), else -1. */
/* A node of the source, or one a `module Kernel` reopening was lowered to
   where it stood. A class_eval's reopening at the program's start is neither. */
static int written_there(const Compiler *c, int n) {
  return n < c->parsed_nodes || nt_pass_flag(c->nt, n, NT_PF_NODE_IN_PLACE);
}
static int top_body_stmt(const Compiler *c, const char *name, int st, const char *mod) {
  const NodeTable *nt = c->nt;
  int tn; const int *top = plain_body(nt, nt->root_id, &tn);
  long long main_file = nt_int(nt, nt->root_id, "node_file", 0);
  for (int t = 0; t < tn; t++) {
    int cls = top[t];
    if (!written_there(c, cls) || nt_int(nt, cls, "node_file", 0) != main_file) continue;
    NodeKind k = nt_kind(nt, cls);
    int bn = 0; const int *body = NULL;
    int include_at_top = mod && k == NK_CallNode && sp_streq(name, "Object");
    if (include_at_top) { body = &top[t]; bn = 1; }
    else {
      if (k != NK_ClassNode && k != NK_ModuleNode) continue;
      int cp = nt_ref(nt, cls, "constant_path");
      const char *cn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
      if (!cn || !sp_streq(cn, name)) continue;
      body = plain_body(nt, cls, &bn);
    }
    for (int i = 0; i < bn; i++) {
      if (!mod) {
        if (body[i] == st && body_reaches(nt, body, bn, st)) return st;
        continue;
      }
      const char *nm = nt_kind(nt, body[i]) == NK_CallNode ? nt_str(nt, body[i], "name") : NULL;
      if (!nm || !sp_streq(nm, "include") || nt_ref(nt, body[i], "receiver") >= 0) continue;
      int an; const int *av = nt_call_args(nt, body[i], &an);
      for (int a = 0; a < an; a++)
        if (nt_kind(nt, av[a]) == NK_ConstantReadNode && sp_streq(nt_str(nt, av[a], "name"), mod) &&
            (include_at_top || body_reaches(nt, body, bn, body[i]))) return body[i];
    }
  }
  return -1;
}
/* The name a Symbol or String literal spells, else NULL. */
static const char *literal_name(const NodeTable *nt, int n) {
  if (n < 0) return NULL;
  if (nt_kind(nt, n) == NK_SymbolNode) return nt_str(nt, n, "value");
  return nt_kind(nt, n) == NK_StringNode ? nt_str(nt, n, "content") : NULL;
}
/* Can the program take a placed def of `name` out of force: a remove or
   undef that names it or computes the name, an alias or define_method onto
   it, or a second def of it outside the program's own classes? */
static int root_def_may_be_replaced(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  for (int n = 0; n < nt->count; n++) {
    NodeKind k = nt_kind(nt, n);
    if (k == NK_UndefNode) {
      int an = 0; const int *av = nt_arr(nt, n, "names", &an);
      for (int i = 0; i < an; i++) {
        const char *s = literal_name(nt, av[i]);
        if (!s || sp_streq(s, name)) return 1;
      }
    }
    else if (k == NK_AliasMethodNode) {
      const char *s = literal_name(nt, nt_ref(nt, n, "new_name"));
      if (!s || sp_streq(s, name)) return 1;
    }
    else if (k == NK_CallNode) {
      const char *m = nt_str(nt, n, "name");
      int an = 0; const int *av = nt_call_args(nt, n, &an);
      /* (`send(:remove_method, :<=>)` too) */
      if (m && an > 0 && is_send_family(m)) { m = literal_name(nt, av[0]); av++; an--; }
      if (!m || an == 0) continue;
      int removes = is_remove_method_name(m) || is_undef_method_name(m);
      if (!removes && !is_alias_method_name(m) && !is_define_method_name(m)) continue;
      for (int i = 0; i < (removes ? an : 1); i++) {
        const char *s = literal_name(nt, av[i]);
        if (!s || sp_streq(s, name)) return 1;
      }
    }
  }
  /* (a copy an include or a Kernel lowering made stands where its source does) */
  long long line = -1, col = -1, file = -1;
  for (int i = 0; i < c->nscopes; i++) {
    const Scope *sc = &c->scopes[i];
    if (sc->def_node < 0 || sc->is_cmethod || !sc->name || !sp_streq(sc->name, name)) continue;
    int k = sc->class_id;
    if (k >= 0 && !comp_class_is_module(c, &c->classes[k]) && !class_is_builtin_reopen(c, k)) continue;
    long long l = nt_int(nt, sc->def_node, "node_line", 0), o = nt_int(nt, sc->def_node, "node_col", 0),
              f = nt_int(nt, sc->def_node, "node_file", 0);
    if (line >= 0 && (l != line || o != col || f != file)) return 1;
    line = l; col = o; file = f;
  }
  return 0;
}
/* Is call id written below n in the main file, by line and then column? A
   method body above a def or an include may run before it. */
static int written_above(const NodeTable *nt, int n, int id) {
  if (nt_int(nt, id, "node_file", 0) != nt_int(nt, nt->root_id, "node_file", 0)) return 0;
  long long il = nt_int(nt, id, "node_line", 0), nl = nt_int(nt, n, "node_line", 0);
  return il > nl || (il == nl && nt_int(nt, id, "node_col", 0) >= nt_int(nt, n, "node_col", 0));
}
/* Is Object's or Kernel's `name` proved to answer call id on cls? The def is
   a plain statement of Object's or Kernel's body at the main file's top
   level, or of a module those include there, ahead of the call. Anywhere
   else the builtin's keeps the call. */
static int root_def_in_force(Compiler *c, int id, const char *cls, const char *name) {
  int mi = cplan_root_method(c, id, cls, name, NULL);
  if (mi < 0) return 0;
  const NodeTable *nt = c->nt;
  int dn = c->scopes[mi].def_node;
  if (dn < 0 || cplan_runs_before_def_node(c, id, dn) || root_def_may_be_replaced(c, name)) return 0;
  if (!written_above(nt, dn, id)) return 0;
  if (top_body_stmt(c, "Object", dn, NULL) >= 0 || top_body_stmt(c, "Kernel", dn, NULL) >= 0) return 1;
  int tn; const int *top = plain_body(nt, nt->root_id, &tn);
  for (int t = 0; t < tn; t++) {
    if (!written_there(c, top[t]) || nt_kind(nt, top[t]) != NK_ModuleNode) continue;
    int cp = nt_ref(nt, top[t], "constant_path");
    const char *mn = cp >= 0 && nt_kind(nt, cp) == NK_ConstantReadNode ? nt_str(nt, cp, "name") : NULL;
    if (!mn || sp_streq(mn, "Kernel") || top_body_stmt(c, mn, dn, NULL) < 0) continue;
    int inc = top_body_stmt(c, "Object", -1, mn);
    if (inc < 0) inc = top_body_stmt(c, "Kernel", -1, mn);
    if (inc >= 0 && written_above(nt, inc, id) && !cplan_runs_before_def_node(c, id, inc)) return 1;
  }
  return 0;
}
/* Proc#=== / Method#=== / boxed case-equality (#3683, #3818, #3963, #6179). */
static int emit_obj_proc_case_eq(Compiler *c, int id, int pr, const char *pn,
                                 Repr prr, TyKind prt, Buf *b) {
  const NodeTable *nt = c->nt;
  int pc; const int *pv = nt_call_args(nt, id, &pc);
  /* (a `&.` receiver that can be nil waits for its guard: taken here, a nil
     ran the argument and answered false) */
  if (pr < 0 || !is_case_eq(pn) || pc != 1 || sn_guard_pending(c, id) ||
      (prr.kind != RK_BOXED && prt != TY_PROC) || user_defines_or_reads(c, "==="))
    return 0;
  /* The ANSWER is the proc's return value, not whether it was truthy (#3818). */
  int tp3 = ++g_tmp;
  Buf pb3 = {0};
  Buf rb3 = {0};
  emit_boxed(c, pr, &rb3);
  buf_puts(&pb3, "({ ");
  /* Root the boxed receiver across argument evaluation and the dispatch call. */
  emit_root_rbval(&pb3, tp3, rb3.p ? rb3.p : "sp_box_nil()", " ");
  free(rb3.p);
  /* (`q&.===(x)` on a nil q asks no == the program gives NilClass) */
  if (nt_safe_nav(c->nt, id) && prim_reopened_eq(c, TY_NIL, -1)) buf_printf(&pb3, "_t%d.tag == SP_TAG_NIL ? sp_box_nil() : ", tp3);
  buf_printf(&pb3, "_t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_PROC ? ", tp3, tp3);
  Buf ab3 = {0};
  emit_boxed(c, pv[0], &ab3);
  /* A by-value struct's box is held for the Proc it is handed to. */
  Buf hb3 = {0};
  int th3 = proc_arg_box_hold(c, repr_as_ty(c, pv[0]), &hb3, 0);
  if (th3 >= 0) {
    buf_puts(&pb3, "({ "); buf_puts(&pb3, hb3.p);
    buf_printf(&pb3, "_t%d = ", th3); buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
    buf_printf(&pb3, "; sp_penum_call1((sp_Proc *)_t%d.v.p, _t%d); }", tp3, th3);
  }
  else {
    buf_printf(&pb3, "%s((sp_Proc *)_t%d.v.p, ",
               nt_kind(c->nt, pv[0]) == NK_KeywordHashNode ? "sp_penum_call_kw" : "sp_penum_call1", tp3);
    buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
  }
  free(hb3.p);
  /* Method#=== calls the method too, as its `[]` does (#6179). */
  if (prr.kind == RK_BOXED) {
    buf_printf(&pb3, ") : _t%d.tag == SP_TAG_OBJ && _t%d.cls_id == SP_BUILTIN_METHOD && _t%d.v.p"
                     " ? sp_poly_call_aref(_t%d, ", tp3, tp3, tp3, tp3);
    buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
  }
  /* Everything else dispatches case-equality on the receiver's runtime class (#3963). */
  buf_printf(&pb3, ") : sp_poly_case_eq_val%s(_t%d, ",
             nt_int(nt, id, "node_bi", 0) && !scope_is_quantifier_body(c, comp_scope_of(c, id)) ? "" : "_match", tp3);
  buf_puts(&pb3, ab3.p ? ab3.p : "sp_box_nil()");
  free(ab3.p);
  buf_puts(&pb3, "); })");
  emit_unbox_text(c, repr_as_ty(c, id), pb3.p ? pb3.p : "sp_box_nil()", b);
  free(pb3.p);
  return 1;
}

/* User class override of `!` or `!=` (#3740, #3819, #4733). */
static int emit_obj_neg_override(Compiler *c, int id, int nr2, const char *nn2,
                                 Repr nrr, TyKind nrt, Buf *b) {
  static const ObjNameOp neg_ops[] = { {"!", 1}, {"!=", 1} };
  if (nr2 < 0 || !OBJ_NAME_OP(neg_ops, nn2) || !ty_is_object(nrt)) return 0;
  const NodeTable *nt = c->nt;
  int na2 = nt_ref(nt, id, "arguments");
  int nc2 = 0; const int *nv2 = na2 >= 0 ? nt_arr(nt, na2, "arguments", &nc2) : NULL;
  int nd = ty_object_class(nrt);
  MethodLookup ml = { .def_class = nd };
  int nmi2 = cplan_method_target(c, id, nd, nn2, 0, &ml);
  Scope *nm2 = nmi2 >= 0 ? &c->scopes[nmi2] : NULL;
  /* (a yielding one has no function: the general call path inlines it) */
  if (nmi2 < 0 || nm2->yields) return 0;
  int plain = nm2->nparams == nc2 && nc2 <= 1 && nm2->rest_idx < 0 && nm2->kwrest_idx < 0 &&
              (nc2 == 0 || (nm2->pdefault[0] < 0 && !callee_has_kwarg(c, nm2, nm2->pnames[0])));
  int nval = nrr.kind == RK_VOBJ;
  int nht = (!plain || operand_may_allocate(c, nr2)) && !nval && !expr_is_held_ref(c, nr2) ? ++g_tmp : 0;
  if (nht) {
    Buf init = {0};
    buf_printf(&init, "(sp_%s *)(", c->classes[ml.def_class].c_name);
    emit_expr(c, nr2, &init);
    buf_puts(&init, ")");
    buf_puts(b, "({ ");
    emit_root_ptr_kind(b, c->classes[ml.def_class].c_name, NULL, nht, init.p, " ");
    free(init.p);
  }
  buf_printf(b, "%s(", mc_method(c, nm2));
  Buf nself = {0}, nbox = {0};
  if (nht) buf_printf(&nself, "_t%d", nht); else emit_expr(c, nr2, &nself);
  if (emit_arm_self_boxed(c, nd, ml.def_class, nself.p, 0, &nbox)) buf_puts(b, nbox.p);
  else {
    if (!nval) buf_printf(b, "(sp_%s *)", c->classes[ml.def_class].c_name);
    buf_printf(b, "(%s)", nself.p);
  }
  free(nself.p); free(nbox.p);
  if (!plain) emit_args_filled(c, nmi2, na2, ", ", b);
  else if (nc2 == 1) {
    buf_puts(b, ", ");
    if (nm2->nparams >= 1) emit_arg_or_default(c, nm2, 0, nv2[0], b);
    else emit_expr(c, nv2[0], b);
  }
  buf_puts(b, nht ? "); })" : ")");
  return 1;
}

/* Float#equal? compares IEEE-754 bit patterns so NaN.equal?(NaN) is true
   and -0.0.equal?(0.0) is false (#3650). */
static int emit_obj_float_equal(Compiler *c, int id, int eqr, const char *eqn,
                                Repr eqrr, TyKind eqrt, Buf *b) {
  if (eqr < 0 || !eqn || !is_equal_name(eqn) || eqrt != TY_FLOAT) return 0;
  int eqc; const int *eqv = nt_call_args(c->nt, id, &eqc);
  if (eqc != 1 || !eqv) return 0;
  Repr a0r = repr_of(c, eqv[0]);
  if (a0r.as_ty != TY_FLOAT) return 0;
  int t1 = ++g_tmp, t2 = ++g_tmp;
  if (eqrr.kind == RK_OPT || a0r.kind == RK_OPT) {
    buf_printf(b, "({ sp_ofloat _t%d = ", t1); emit_oint_expr(c, eqr, TY_FLOAT, b);
    buf_printf(b, "; sp_ofloat _t%d = ", t2); emit_oint_expr(c, eqv[0], TY_FLOAT, b);
    buf_printf(b, "; (sp_bool)((_t%d.nil || _t%d.nil) ? (_t%d.nil && _t%d.nil) : memcmp(&_t%d.v, &_t%d.v, sizeof _t%d.v) == 0); })",
               t1, t2, t1, t2, t1, t2, t1);
    return 1;
  }
  buf_printf(b, "({ sp_float _t%d = ", t1); emit_expr(c, eqr, b);
  buf_printf(b, "; sp_float _t%d = ", t2); emit_expr(c, eqv[0], b);
  buf_printf(b, "; (sp_bool)(memcmp(&_t%d, &_t%d, sizeof _t%d) == 0); })", t1, t2, t1);
  return 1;
}

/* Statically-resolved `obj.extend(Mod)` / `obj.define_singleton_method(:m)`
   activates the synthesized singleton subclass at runtime (#4084). */
static int emit_obj_singleton_edit(Compiler *c, int id, int crecv, TyKind crt, Buf *b) {
  if (!cplan_singleton_edit_resolved(c, id)) return 0;
  int sgci = sg_activates_ci(c, id);
  if (sgci < 0 && ty_is_object(crt) && c->classes[ty_object_class(crt)].is_singleton_of &&
      !c->classes[ty_object_class(crt)].is_value_type)
    sgci = ty_object_class(crt);
  if (sgci >= 0) {
    int dsm_sym = repr_as_ty(c, id) == TY_SYMBOL;   /* its name, as the analysis typed it */
    if (dsm_sym) buf_puts(b, "(");
    buf_puts(b, "((void)"); emit_sg_frozen_check(c, sgci, id, crecv, b);
    buf_puts(b, ", (void)("); emit_sg_mark(c, sgci, id, crecv, b);
    buf_puts(b, "))");
    if (dsm_sym) {
      int na = 0; const int *av = call_args(c->nt, id, &na);
      const char *sn = nt_kind(c->nt, av[0]) == NK_StringNode ? nt_str(c->nt, av[0], "content") : NULL;
      buf_puts(b, ", ");
      if (sn) buf_printf(b, "(sp_sym)%d", comp_sym_intern(c, sn));
      else emit_expr(c, av[0], b);
      buf_puts(b, ")");
    }
    return 1;
  }
  buf_puts(b, "((void)("); emit_expr_for_effect(c, crecv, b); buf_puts(b, "))");
  return 1;
}

/* Blank-slate instance (class X < BasicObject): reject non-BasicObject methods
   that are neither defined nor answered by Kernel include (#2703). */
static int emit_obj_blank_slate(Compiler *c, int id, int bsrecv, const char *bsnm,
                                TyKind bsrt, Buf *b) {
  const NodeTable *nt = c->nt;
  int bsask = nt_int(nt, id, "defined_ask", 0) != 0;
  int bsbi = cplan_builtin_call(c, id);
  if (!bsnm || !ty_is_object(bsrt) || (!bsask && bsbi)) return 0;
  int bsci = ty_object_class(bsrt);
  if (bsci < 0 || !class_is_blank_slate(c, bsci)) return 0;
  if (elab_class_includes_kernel(c, singleton_visible_ci(c, bsci))) return 0;
  if (bsask && (bsbi || !cplan_has_method(c, id, bsci, bsnm, 0)))
    return emit_blank_slate_defined_ask(c, id, bsrecv, bsci, b);
  if (bsbi || basicobject_own_method(bsnm) ||
      cplan_has_method(c, id, bsci, bsnm, 0) ||
      call_attr_target(c, id, bsci, bsnm, CT_ATTR, NULL) ||
      call_attr_target(c, id, bsci, bsnm, CT_ATTR | CT_WRITER, NULL))
    return 0;
  const char *bscn = class_ruby_name(c, bsci) ? class_ruby_name(c, bsci) : c->classes[bsci].name;
  int bsac = 0; call_args(nt, id, &bsac);
  int bsv = nt_kind(nt, bsrecv) == NK_SelfNode && bsac == 0 && nt_ref(nt, id, "block") < 0 && nt_vcall(nt, id);
  buf_puts(b, "({ ");
  int bst = c->classes[bsci].is_singleton_of ? ++g_tmp : 0;
  emit_missing_operand(c, bsrecv, bst, b);
  emit_raise_operands(c, id, 0, 0, b);
  const char *bsw = bsv ? "undefined local variable or method" : "undefined method";
  char head[200]; snprintf(head, sizeof head, "%s '%s' for an instance of ", bsw, c_lit_text(bsnm));
  buf_printf(b, "sp_raise_cls(\"%s\", ", bsv ? "NameError" : "NoMethodError");
  if (bst) buf_printf(b, "(_t%d.tag == SP_TAG_OBJ && _t%d.v.p && (int)*(sp_int *)_t%d.v.p == %d) ? "
                         "sp_sprintf(\"%s '%%s' for #<%%s:0x%%016llx>\", \"%s\", \"%s\", "
                         "(unsigned long long)(uintptr_t)_t%d.v.p) : ",
                      bst, bst, bst, bsci, bsw, c_lit_text(bsnm), c_lit_text(bscn), bst);
  if (!anon_class_text(c, bsci, NULL, head, b)) buf_printf(b, "(&(\"\\xff\" \"%s%s\")[1])", head, c_lit_text(bscn));
  Repr bsr = repr_of(c, id);
  buf_printf(b, "); %s; })", bsr.kind == RK_BOXED || bsr.kind == RK_NONE
                               ? "sp_box_nil()" : default_value_from_compiler(c, bsr.as_ty));
  return 1;
}

/* Small CRuby-exact arms for immediate receivers: <=>, =~ / !~,
   TrueClass/FalseClass/NilClass.new, and clone(freeze: false) (#2732, #2733,
   #2751, #2764). */
static int emit_obj_immediate_arms(Compiler *c, int id, int rv0, const char *nm0,
                                   TyKind rt0, Buf *b) {
  enum { IMM_NONE = 0, IMM_CMP, IMM_MATCH, IMM_NEW, IMM_CLONE };
  static const ObjNameOp imm_ops[] = {
    {"<=>",   IMM_CMP},
    {"=~",    IMM_MATCH},
    {"!~",    IMM_MATCH},
    {"new",   IMM_NEW},
    {"clone", IMM_CLONE},
  };
  const NodeTable *nt = c->nt;
  int ac0 = 0; const int *av0 = call_args(nt, id, &ac0);
  switch (OBJ_NAME_OP(imm_ops, nm0)) {
  case IMM_CMP:
    /* true <=> true is 0; nil <=> nil is 0; any other bool/nil pairing is nil (a NilClass#<=> of the program's
       answers for nil, and Object's or Kernel's for each of them) */
    if (ac0 == 1 && (rt0 == TY_BOOL || (rt0 == TY_NIL && cplan_core_method(c, id, CORE_NILCLASS, nm0) < 0)) &&
        !root_def_in_force(c, id, core_class_name(rt0 == TY_NIL ? CORE_NILCLASS : CORE_FALSECLASS), nm0)) {
      Repr at0r = repr_of(c, av0[0]);
      TyKind at0 = at0r.as_ty;
      if (rt0 == TY_BOOL && at0 == TY_BOOL) {
        int t1 = ++g_tmp, t2 = ++g_tmp;
        buf_printf(b, "({ sp_int _t%d = ", t1); emit_expr(c, rv0, b);
        buf_printf(b, "; sp_int _t%d = ", t2); emit_expr(c, av0[0], b);
        buf_printf(b, "; (_t%d != 0) == (_t%d != 0) ? sp_box_int(0) : sp_box_nil(); })", t1, t2);
        return 1;
      }
      if (rt0 == TY_NIL && at0 == TY_NIL) {
        buf_puts(b, "((void)("); emit_expr_for_effect(c, rv0, b); buf_puts(b, "), (void)(");
        emit_expr_for_effect(c, av0[0], b); buf_puts(b, "), sp_box_int(0))");
        return 1;
      }
      if (at0r.kind == RK_BOXED || at0 == TY_UNKNOWN || (rt0 == TY_NIL && (at0 == TY_STRING || ty_is_array(at0)))) {
        buf_puts(b, "sp_box_oint(");
        emit_poly_cmp_ordered(c, "sp_poly_spaceship", rv0, av0[0], b);
        buf_puts(b, ")");
        return 1;
      }
      buf_puts(b, "((void)("); emit_expr_for_effect(c, rv0, b); buf_puts(b, "), (void)(");
      emit_expr_for_effect(c, av0[0], b); buf_puts(b, "), sp_box_nil())");
      return 1;
    }
    break;
  case IMM_MATCH:
    if (ac0 == 1 && rt0 == TY_BOOL && !diag_user_defines(c, id, "=~")) {
      int t1 = ++g_tmp;
      buf_printf(b, "({ sp_int _t%d = ", t1); emit_expr(c, rv0, b);
      buf_printf(b, "; (void)("); emit_expr_for_effect(c, av0[0], b);
      buf_printf(b, "); sp_raise_cls(\"NoMethodError\", _t%d ?"
                    " (&(\"\\xff\" \"undefined method '=~' for true\")[1])"
                    " : (&(\"\\xff\" \"undefined method '=~' for false\")[1])); 0; })", t1);
      return 1;
    }
    break;
  case IMM_NEW:
    if (rv0 >= 0 && nt_kind(nt, rv0) == NK_ConstantReadNode) {
      const char *cn0 = key_name(c, rv0);
      if (cn0 && is_immediate_class_name(cn0)) {
        buf_printf(b, "(sp_raise_cls(\"NoMethodError\","
                      " (&(\"\\xff\" \"undefined method 'new' for class %s\")[1])), 0)", cn0);
        return 1;
      }
    }
    break;
  case IMM_CLONE:
    if (ac0 == 1 &&
        (rt0 == TY_BOOL || rt0 == TY_NIL || rt0 == TY_INT || rt0 == TY_SYMBOL || rt0 == TY_FLOAT) &&
        nt_kind(nt, av0[0]) == NK_KeywordHashNode) {
      int fv = struct_kwarg_value(c, av0[0], "freeze");
      if (fv >= 0 && nt_kind(nt, fv) == NK_FalseNode) {
        TyKind ret_ty = repr_as_ty(c, id);
        const char *icn = rt0 == TY_NIL ? "NilClass" : rt0 == TY_INT ? "Integer"
                        : rt0 == TY_SYMBOL ? "Symbol" : rt0 == TY_FLOAT ? "Float" : NULL;
        if (icn) {
          buf_printf(b, "({ (void)("); emit_expr_for_effect(c, rv0, b);
          buf_printf(b, "); sp_raise_cls(\"ArgumentError\","
                        " (&(\"\\xff\" \"can't unfreeze %s\")[1])); %s; })",
                     icn, default_value_from_compiler(c, ret_ty));
          return 1;
        }
        int t1 = ++g_tmp;
        buf_printf(b, "({ sp_int _t%d = ", t1); emit_expr(c, rv0, b);
        buf_printf(b, "; sp_raise_cls(\"ArgumentError\", _t%d ?"
                      " (&(\"\\xff\" \"can't unfreeze TrueClass\")[1])"
                      " : (&(\"\\xff\" \"can't unfreeze FalseClass\")[1])); %s; })",
                   t1, default_value_from_compiler(c, ret_ty));
        return 1;
      }
    }
    break;
  default:
    break;
  }
  return 0;
}

/* `nil === x`, and `x === y` where x may be nil, beside a NilClass#== of the program: nil's === is that == (true's and
   false's are TrueClass's and FalseClass's) */
static int emit_reopened_nil_case_eq(Compiler *c, int id, Buf *b) {
  int recv = nt_ref(c->nt, id, "receiver"), argc = 0;
  const int *argv = nt_call_args(c->nt, id, &argc);
  if (recv < 0 || argc != 1 || !is_case_eq(view_call_name(c, id)) || nt_safe_nav(c->nt, id) || cplan_builtin_call(c, id) || (repr_of(c, recv).as_ty == TY_NIL && cplan_user(c, id).mi >= 0) ||
      nt_ref(c->nt, id, "block") >= 0 || nt_argv_has(c->nt, argv, argc, NT_ARG_SPLAT | NT_ARG_BLOCK | NT_ARG_FORWARDING)) return 0;
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (rr.kind == RK_BOXED) return 0;
  if (!const_eqq_reopened(c, recv)) {
    int family = ty_is_int_or_float(rt) || rt == TY_STRING || rt == TY_SYMBOL || ty_is_array(rt) || ty_is_hash(rt) ||
                 (ty_is_object(rt) && cplan_method_target(c, id, ty_object_class(rt), "===", 0, NULL) < 0);
    if (!family || view_nil_tested(c, recv) || !(rr.may_nil || repr_has_opt(c, recv)) || !prim_reopened_eq(c, TY_NIL, -1)) return 0;
  }
  int ta = ++g_tmp, tb = ++g_tmp;
  buf_puts(b, "({ "); emit_root_boxed_node(c, recv, ta, " ", b);
  buf_printf(b, "sp_RbVal _t%d = ", tb); emit_boxed(c, argv[0], b);
  buf_printf(b, "; %s(_t%d, _t%d); })", repr_of(c, id).kind == RK_BOXED ? "sp_poly_case_eq_val" : "sp_poly_case_eq", ta, tb);
  return 1;
}

/* the Object protocol ahead of the builtin arms: Proc#===, initialize_copy, a class's own ! and !=, Float#equal?, each_slice / each_cons over a user Enumerable, Kernel#===, define_singleton_method on a local, the documented limits, a BasicObject instance, itself, and the immediate receivers' CRuby-exact arms */
int emit_call_object_override_arms(Compiler *c, int id, Buf *b, const NodeTable *nt) {
  if (emit_reopened_nil_case_eq(c, id, b)) return 1;
  int recv = nt_ref(nt, id, "receiver");
  const char *cnm = nt_str(nt, id, "name");
  Repr rr = repr_of(c, recv);
  TyKind rt = rr.as_ty;
  if (emit_obj_proc_case_eq(c, id, recv, cnm, rr, rt, b)) return 1;
  /* Object#initialize_copy: every object inherits it, and the default just
     answers self. A class that defines its own keeps its dispatch (#3753). */
  if (recv >= 0 && cnm && is_initialize_copy_name(cnm) && ty_is_object(rt)) {
    int ic_c; const int *ic_v = nt_call_args(nt, id, &ic_c);
    if (ic_c == 1 && !cplan_has_method(c, id, ty_object_class(rt), "initialize_copy", CT_METHODS)) {
      buf_puts(b, "((void)("); emit_expr_for_effect(c, ic_v[0], b); buf_puts(b, "), ");
      emit_expr(c, recv, b); buf_puts(b, ")");
      return 1;
    }
  }
  const char *vnm = view_call_name(c, id);
  if (emit_obj_neg_override(c, id, recv, vnm, rr, rt, b)) return 1;
  if (emit_obj_float_equal(c, id, recv, cnm, rr, rt, b)) return 1;
  /* each_slice/each_cons over a user Enumerable: run the redirected call for
     its side effects and yield the original receiver (#2981). */
  {
    static int self_res_active = -1;
    int sr = nt_int(nt, id, "enum_self_result", -1);
    if (sr >= 0 && self_res_active != id && !(id != g_cg.loop.brk_skip_id && call_breaks(c, id))) {
      int prev = self_res_active;
      self_res_active = id;
      int bound = iter_recv_bind_once(c, sr);
      buf_puts(b, "((void)("); emit_call(c, id, b); buf_puts(b, "), ");
      emit_expr(c, sr, b); buf_puts(b, ")");
      if (bound) view_unbind(g_argov.n - 1);
      self_res_active = prev;
      return 1;
    }
  }
  /* An object that does not define #=== inherits Kernel#===, which delegates
     to #==. Both infer as Bool, so the node's cached type stays right when we
     re-dispatch under the #== name (#3018). Not when a subclass defines
     #===: the object may be that subclass, and the call dispatches at run
     time, its other classes answering Kernel#=== (#4023). Delegated here,
     the subclass's #=== was skipped, and the analysis, which types that
     dispatch boxed, disagreed with the Bool written. */
  if (is_case_eq(vnm) && recv >= 0 && ty_is_object(rt)) {
    int eac = 0; call_args(nt, id, &eac);
    if (eac == 1 &&
        !cplan_has_method(c, id, ty_object_class(rt), vnm, CT_METHODS) &&
        (cplan_builtin_call(c, id) || !comp_subclass_answers(c, ty_object_class(rt), "==="))) {
      if (emit_case_eq_identity(c, id, recv, b)) return 1;
      if (emit_delegated_equality(c, id, 0, b)) return 1;
      /* (a superclass's == kept on a class that answers == by Comparable's: refused as it is on self, delegated_eq_type) */
      CplanObjectEq keq = cplan_object_equality(c, id, rt, "==", 0, 0);
      if (keq.kept && keq.mi >= 0 && ty_is_unknown_or_void(delegated_eq_type(c, id, ty_object_class(rt), "==", keq.mi)))
        unsupported_feature(c, id, "=== over a yielding or raising == beside a Comparable subclass");
      /* (read for its truth, whatever kind the classes below answer, as emit_case_eq_identity reads it) */
      int eci = ty_object_class(rt), emi = cplan_implied_target(c, id, -1, eci, "==", 0, NULL);
      int eret = emi >= 0 ? view_push(c, id, delegated_eq_type(c, id, eci, "==", emi)) : -1;
      emit_as_equality(c, id, 1, b);
      if (eret >= 0) view_pop(c, eret);
      return 1;
    }
  }
  if (emit_obj_singleton_edit(c, id, recv, rt, b)) return 1;
  /* Documented limit on a cvr_arm (`Class.new` / `Module.new` on a held class). */
  if (nt_int(nt, id, "cvr_arm", 0)) {
    const CallPlan lim = cplan_refuse(c, id);
    int cnew = cplan_class_new(c, id, NULL);
    if ((lim.dispatch == CP_REFUSE && lim.rfrom == CRF_LIMIT) || cnew == CNEW_MIXED || cnew == CNEW_REFUSED) {
      Repr idr = repr_of(c, id);
      buf_puts(b, "({ sp_raise_cls(\"NotImplementedError\", \"spinel: ");
      emit_c_escaped(b, lim.dispatch == CP_REFUSE && lim.rfrom == CRF_LIMIT ? lim.msg
                        : "Class.new or Module.new on a held class is not supported here (see docs/limitations.md)");
      buf_printf(b, "\"); %s; })", idr.kind == RK_BOXED || idr.kind == RK_NONE
                                     ? "sp_box_nil()" : default_value_from_compiler(c, idr.as_ty));
      return 1;
    }
  }
  if (diagnose_unsupported_call(c, id)) return 1;
  if (emit_obj_blank_slate(c, id, recv, cnm, rt, b)) return 1;
  /* Object#itself is the receiver unless overridden or shadowed by a reader (#4190). */
  if (cnm && is_itself_name(cnm) && recv >= 0 && nt_ref(nt, id, "block") < 0 &&
      !(rt == TY_CLASS && sn_guard_pending(c, id))) {
    int ac0 = 0; call_args(nt, id, &ac0);
    if (ac0 == 0 && emit_self_copy_oint(c, id, recv, b)) return 1;
    if (ac0 == 0 && (cplan_builtin_call(c, id) ||
        (!diag_user_defines(c, id, "itself") &&
         !(ty_is_object(rt) && call_attr_target(c, -1, ty_object_class(rt), "itself", 0, NULL))))) {
      emit_expr_as_value_of(c, recv, id, b);
      return 1;
    }
  }
  return emit_obj_immediate_arms(c, id, recv, cnm, rt, b);
}

/* printing a value: $stderr.puts / print, and to_s / inspect / nil? on an object no arm above answered */
int emit_call_print_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  enum {
    PRM_NONE = 0,
    PRM_PUTS,
    PRM_PRINT,
    PRM_FLUSH,
    PRM_WRITE,
    PRM_INSPECT,
    PRM_TO_S,
    PRM_NIL_P,
  };
  static const ObjNameOp print_ops[] = {
    {"puts",     PRM_PUTS},
    {"print",    PRM_PRINT},
    {"flush",    PRM_FLUSH},
    {"write",    PRM_WRITE},
    {"syswrite", PRM_WRITE},
    {"inspect",  PRM_INSPECT},
    {"to_s",     PRM_TO_S},
    {"nil?",     PRM_NIL_P},
  };
  if (recv < 0) return 0;
  uint8_t prm = OBJ_NAME_OP(print_ops, name);
  if (!prm) return 0;
  /* $stderr.puts / $stderr.print: emit to stderr */
  if (argc >= 0 && nt_kind(nt, recv) == NK_GlobalVariableReadNode) {
    const char *gvnm = nt_str(nt, recv, "name");
    /* a stream slot that can hold a non-IO reads boxed: its call goes
       through the receiver's own class (StringIO#puts), not to the fd */
    if (gvnm && (is_standard_output_global(gvnm)) && !std_stream_boxed(c, gvnm)) {
      int is_err = gvnm[1] == 's' && gvnm[2] == 't' && gvnm[3] == 'd' && gvnm[4] == 'e';
      const char *fd = is_err ? "stderr" : "stdout";
      switch (prm) {
      case PRM_PUTS:
      case PRM_PRINT: {
        int want_nl = (prm == PRM_PUTS);
        /* Join with the comma operator so the whole thing stays a single C
           expression -- valid both as a statement and in value position (a
           return/if-else arm). puts adds a newline after each argument. */
        for (int k = 0; k < argc; k++) {
          if (k > 0) buf_puts(b, ", ");
          TyKind at = repr_as_ty(c, argv[k]);
          if (at == TY_STRING) { buf_printf(b, "fputs("); emit_expr(c, argv[k], b); buf_printf(b, ", %s)", fd); }
          else if (at == TY_INT) { buf_printf(b, "fprintf(%s, \"%%lld\", (long long)(", fd); emit_expr(c, argv[k], b); buf_puts(b, "))"); }
          else { buf_printf(b, "fputs(sp_poly_to_s("); emit_expr(c, argv[k], b); buf_printf(b, "), %s)", fd); }
          if (want_nl) buf_printf(b, ", fputc('\\n', %s)", fd);
        }
        if (argc == 0 && want_nl) buf_printf(b, "fputc('\\n', %s)", fd);
        return 1;
      }
      case PRM_FLUSH:
        buf_printf(b, "fflush(%s)", fd);
        return 1;
      case PRM_WRITE:
        /* IO#write: write each arg (stringified), return total bytes written. */
        buf_puts(b, "({ sp_int _w = 0; ");
        for (int k = 0; k < argc; k++) {
          int sk9 = repr_as_ty(c, argv[k]) == TY_STRING;
          buf_puts(b, "{ const char *_s = ");
          if (sk9) emit_expr(c, argv[k], b);
          else { buf_puts(b, "sp_poly_to_s("); emit_boxed(c, argv[k], b); buf_puts(b, ")"); }
          /* A String's own byte count, so `$stdout.write(bin)` writes what
             `io = $stdout; io.write(bin)` does -- the same method answering
             differently depending on how the receiver is spelled is worse than
             either answer. A stringified value keeps strlen: sp_poly_to_s can
             return an unmarked static class/symbol name. */
          buf_printf(b, "; _w += _s ? (sp_int)fwrite(_s, 1, %s, %s) : 0; } ",
                     sk9 ? "sp_str_byte_len(_s)" : "strlen(_s)", fd);
        }
        buf_puts(b, "_w; })");
        return 1;
      default:
        break;
      }
    }
  }
  if (argc != 0) return 0;
  /* Last-resort fallbacks for inspect/to_s/nil? on unresolved receivers.
     The test array_unresolved_inspect_no_segv expects "[]" when an
     unsupported method chains into inspect. Emit a safe nil-degrade
     rather than aborting the compiler. */
  switch (prm) {
  case PRM_INSPECT:
  case PRM_TO_S:
    /* (an undef of the name that has run where the call runs: the call's NoMethodError, not the default text) */
    if (ty_is_object(rt) && !cplan_builtin_call(c, id) &&
        cplan_undef_proved(c, id, ty_object_class(rt), name))
      return 0;
    if (ty_is_object(rt) && !comp_ty_value_obj(c, rt)) {
      if (prm == PRM_INSPECT) {
        /* default Object#inspect: the generated per-class ivar walk */
        int pv = ++g_tmp;
        char pn[24]; snprintf(pn, sizeof pn, "_oi%d", pv);
        buf_printf(b, "({ void *%s = (void *)(", pn);
        emit_expr(c, recv, b); buf_printf(b, "); %s ? ", pn);
        emit_obj_default_inspect(c, ty_object_class(rt), pn, b);
        buf_puts(b, " : \"nil\"; })");
        return 1;
      }
      /* default Object#to_s: #<Name:0xADDR> */
      int dcid = ty_object_class(rt);
      char drn[512], darg[512];
      /* (an object of a site class's family is held: its class names it) */
      if (cplan_rt_family(c, dcid)) {
        char ho[24]; snprintf(ho, sizeof ho, "_t%d", ++g_tmp);
        obj_default_name(c, dcid, ho, drn, sizeof drn, darg, sizeof darg);
        buf_printf(b, "({ void *%s = (void *)(", ho); emit_expr(c, recv, b);
        buf_printf(b, "); sp_sprintf(\"#<%s:0x%%016llx>\", %s(unsigned long long)(uintptr_t)%s); })", drn, darg, ho);
        return 1;
      }
      obj_default_name(c, dcid, NULL, drn, sizeof drn, darg, sizeof darg);
      buf_printf(b, "sp_sprintf(\"#<%s:0x%%016llx>\", %s(unsigned long long)(uintptr_t)(", drn, darg);
      emit_expr(c, recv, b); buf_puts(b, "))");
      return 1;
    }
    if (rt == TY_MUTEX || rt == TY_QUEUE || rt == TY_CONDVAR) {
      emit_handle_inspect(c, recv, rt, b);
      return 1;
    }
    if (ty_is_ptr_array(rt) || ty_is_obj_array(rt)) {
      buf_puts(b, "sp_poly_inspect("); emit_boxed(c, recv, b); buf_puts(b, ")");
      return 1;
    }
    /* The nil-degrade placeholders must still emit the receiver: a chain like
       `cell.id.inspect` whose receiver is itself an unresolved call then reaches
       that call's own diagnostic (a compile-time NoMethodError) instead of
       silently printing "[]" with the whole receiver dropped. */
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b);
    buf_puts(b, prm == PRM_INSPECT ? "), \"[]\")" : "), \"\")");
    return 1;
  case PRM_NIL_P:
    /* nil? on an object type: a value-type object is never nil; a heap object
       reference is nil exactly when its pointer is NULL. */
    if (ty_is_object(rt)) {
      if (comp_ty_value_obj(c, rt)) { buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), 0)"); }
      else { buf_puts(b, "(("); emit_expr(c, recv, b); buf_puts(b, ") == NULL)"); }
      return 1;
    }
    return 0;
  default:
    return 0;
  }
}

/* A literal name that is an ivar's as written: `@`, then a letter, `_` or
   a multibyte character, then those or digits. Any other name is checked
   when it runs. */
static int bivar_plain_name(const char *n) {
  if (!n || n[0] != '@') return 0;
  const unsigned char *p = (const unsigned char *)n + 1;
  if (!(isalpha(*p) || *p == '_' || *p >= 0x80)) return 0;
  for (; *p; p++) if (!(isalnum(*p) || *p == '_' || *p >= 0x80)) return 0;
  return 1;
}

/* The name an ivar access names, as an sp_sym: a plain Symbol literal is
   one; anything else is held and checked as #7522's reflection checks it
   (sp_ivar_name_check: NameError for no ivar's name, TypeError for neither
   a Symbol nor a String), then interned. */
static void emit_bivar_name(Compiler *c, int arg, int tr, Buf *b) {
  if (nt_kind(c->nt, arg) == NK_SymbolNode) {
    const char *s = nt_str(c->nt, arg, "value");
    if (s && strlen(s) == nt_str_len(c->nt, arg, "value") && bivar_plain_name(s)) {
      emit_expr(c, arg, b);
      return;
    }
  }
  int tn = ++g_tmp;
  buf_puts(b, "({ "); tn = hold_operand(c, arg, TY_POLY, 1, tn, 1, " ", b);
  buf_printf(b, "sp_sym_intern(sp_ivar_name_check(_t%d, _t%d)); })", tn, tr);
}

/* Both arguments have run. Validate the held name once and publish its
   ID before either the map store or the frozen receiver's exception. */
static void emit_bivar_set_name(Compiler *c, int id, int arg, int tn, int tr, const char *key, Buf *b) {
  buf_printf(b, "sp_sym %s = sp_sym_intern(sp_ivar_name_check(_t%d, _t%d)); ", key, tn, tr);
  NodeKind k = nt_kind(c->nt, arg);
  if (k == NK_StringNode) emit_ivar_set_id(c, id, b);
  else if (k != NK_SymbolNode) emit_computed_ivar_ids(c, key, b);
}

/* An ivar access the runtime's map answers (sp_bivar_*): the receiver, the
   name and the value run first, in that order; a set answers its value in
   the call's representation. */
static int emit_bivar_table_op(Compiler *c, const BopCtx *x, char op, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, argc;
  const int *argv = call_args(nt, id, &argc);
  int tv = ++g_tmp;
  buf_puts(b, "({ "); tv = hold_operand(c, x->recv, TY_POLY, 1, tv, 1, " ", b);
  if (op == 'l') { buf_printf(b, "sp_bivar_list(_t%d); })", tv); return 1; }
  char res[48];
  if (op == 's') {
    int tn = hold_operand(c, argv[0], TY_POLY, 1, ++g_tmp, 1, " ", b);
    int val = hold_operand(c, argv[1], TY_POLY, 1, ++g_tmp, 1, " ", b);
    char key[32];
    snprintf(key, sizeof key, "_k%d", tv);
    emit_bivar_set_name(c, id, argv[0], tn, tv, key, b);
    buf_printf(b, "sp_bivar_set(_t%d, %s, _t%d); ", tv, key, val);
    snprintf(res, sizeof res, "_t%d", val);
  }
  else {
    buf_printf(b, "sp_sym _k%d = ", tv); emit_bivar_name(c, argv[0], tv, b); buf_puts(b, "; ");
    if (op == 'd') { buf_printf(b, "sp_bivar_defined(_t%d, _k%d); })", tv, tv); return 1; }
    snprintf(res, sizeof res, op == 'r' ? "sp_bivar_remove(_t%d, _k%d)" : "sp_bivar_get(_t%d, _k%d)", tv, tv);
  }
  Repr rp = repr_of(c, id);
  if (rp.kind != RK_BOXED && rp.kind != RK_NONE) emit_unbox_text(c, rp.as_ty, res, b);
  else buf_puts(b, res);
  buf_puts(b, "; })");
  return 1;
}

/* The dead value after that raise, in the C form call `id` already has:
   boxed, an oint that carries its nil, or the plain zero of its type. */
const char *ivar_raise_tail(Compiler *c, int id) {
  return raise_tail_value_node(c, id);
}
void emit_held_obj_box(Compiler *c, int cid, const char *ptr, Buf *b) {
  if (comp_ty_value_obj(c, ty_object(cid))) buf_puts(b, "sp_box_nil()");
  else emit_boxed_text(c, ty_object(cid), ptr, b);
}
void emit_ivar_bad_name_call(Compiler *c, int recv, const int *argv, int argc, const char *sym, const char *tail, Buf *b) {
  char rv[24];
  int tv = ++g_tmp;
  buf_puts(b, "({ ");
  if (recv >= 0) { tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b); snprintf(rv, sizeof rv, "_t%d", tv); }
  for (int k = 1; k < argc; k++) { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
  emit_ivar_name_error(c, b, sym, argv[0], recv >= 0 ? rv : NULL);
  buf_printf(b, "; %s; })", tail);
}
void emit_ivar_name_error(Compiler *c, Buf *b, const char *sym, int arg, const char *recv) {
  size_t n = strlen(sym ? sym : "") + 64;
  char *msg = sp_xmalloc(n);
  snprintf(msg, n, "'%s' is not allowed as an instance variable name", sym ? sym : "");
  /* NameError#name is the name as passed, a Symbol or a String */
  NodeKind ak = arg >= 0 ? nt_kind(c->nt, arg) : NK_NONE;
  const char *stage = ak == NK_SymbolNode ? "(sp_exc_stage_name(" : ak == NK_StringNode ? "(sp_exc_stage_name_str(" : NULL;
  buf_puts(b, "sp_raise_cls(\"NameError\", ");
  if (recv) buf_printf(b, "(sp_exc_stage_recv(%s), ", recv);
  if (stage) { buf_puts(b, stage); emit_str_literal(b, sym ? sym : ""); buf_puts(b, "), "); }
  emit_str_literal(b, msg);
  if (stage) buf_puts(b, ")");
  if (recv) buf_puts(b, ")");
  buf_puts(b, ")");
  free(msg);
}

int emit_op_ivar_reflection(Compiler *c, const BopCtx *x, Buf *b) {
  const NodeTable *nt = c->nt;
  int id = x->id, recv = x->recv, argc;
  const int *argv = call_args(nt, id, &argc);
  TyKind rt = repr_of(c, recv).ty;
  /* a builtin class's own ivar, and the reflection on a value whose ivars
     the runtime's map holds once the program can store one */
  if (x->op->arg[0] == 'b') return emit_bivar_table_op(c, x, x->op->arg[1], b);
  if ((c->bivar_table || ext_classes_on()) && ty_bivar_keyed(rt)) return emit_bivar_table_op(c, x, x->op->arg[0], b);
  /* A set raises on a frozen kind, or is refused where no ivar slot exists.
     The receiver and arguments run first, including before a bad name. */
  int is_set = x->op->arg[0] == 's';
  int is_rem = x->op->arg[0] == 'r';
  int frozen_kind = rt == TY_INT || rt == TY_FLOAT || rt == TY_BOOL || rt == TY_NIL || rt == TY_SYMBOL ||
                    rt == TY_BIGINT || rt == TY_RANGE;
  if (is_set && !frozen_kind)
    unsupported_feature(c, id, "instance_variable_set on a String, an Array or a Hash: Spinel lays out no "
                               "instance variables for a builtin value, so the variable has no slot to live in");
  NodeKind a0k = argc >= 1 ? nt_kind(nt, argv[0]) : NK_NONE;
  const char *sym_key = a0k == NK_SymbolNode ? "value" : a0k == NK_StringNode ? "content" : NULL;
  const char *sym = sym_key ? nt_str(nt, argv[0], sym_key) : NULL;
  if (sym && strlen(sym) != nt_str_len(nt, argv[0], sym_key)) sym = NULL;
  int tv = ++g_tmp;
  buf_puts(b, "({ "); tv = hold_operand(c, recv, TY_POLY, 1, tv, 1, " ", b);
  int tn = -1;
  for (int k = 0; k < argc; k++) {
    if (k == 0 && !sym) {
      tn = ++g_tmp;
      tn = hold_operand(c, argv[k], TY_POLY, 1, tn, 1, " ", b);
    }
    else { buf_puts(b, "(void)("); emit_expr_for_effect(c, argv[k], b); buf_puts(b, "); "); }
  }
  if (tn >= 0 && is_set) {
    char syv[32];
    snprintf(syv, sizeof syv, "_sy%d", tn);
    emit_bivar_set_name(c, id, argv[0], tn, tv, syv, b);
  }
  else if (tn >= 0 && is_rem) buf_printf(b, "sp_sym _k%d = sp_sym_intern(sp_ivar_name_check(_t%d, _t%d)); ", tv, tn, tv);
  else if (tn >= 0) buf_printf(b, "sp_ivar_name_check(_t%d, _t%d); ", tn, tv);
  /* a literal name that is no ivar name is NameError before anything else */
  if (argc >= 1 && sym && !ivar_name_ok(sym)) {
    char rv[24]; snprintf(rv, sizeof rv, "_t%d", tv);
    emit_ivar_name_error(c, b, sym, argv[0], rv); buf_puts(b, "; ");
  }
  if (is_set && sym) emit_ivar_set_id(c, id, b);
  /* the prefix is rooted: the receiver's inspect allocates before the
     message is built, and a collection there freed it */
  if (is_set)
    buf_printf(b, "const char *_w%d = sp_str_concat((&(\"\\xff\" \"can't modify frozen \")[1]), "
                  "sp_poly_class_name(_t%d)); SP_GC_ROOT_STR(_w%d); sp_raise_frozen_obj(_t%d, _w%d); ",
               tv, tv, tv, tv, tv);
  else if (is_rem) {
    buf_printf(b, "sp_bivar_frozen_check(_t%d); ", tv);
    if (tn >= 0) buf_printf(b, "sp_ivar_not_defined(_k%d, _t%d); ", tv, tv);
    else if (sym && ivar_name_ok(sym)) buf_printf(b, "sp_ivar_not_defined(sp_sym_intern(\"%s\"), _t%d); ", c_lit_text(sym), tv);
  }
  if (x->op->arg[0] == 'l') buf_puts(b, "sp_PolyArray_new(); })");
  else if (x->op->arg[0] == 'd') buf_puts(b, "(sp_bool)0; })");
  else if (is_rem) buf_printf(b, "%s; })", ivar_raise_tail(c, id));
  else {
    /* A raising set still needs the settled result's C representation. */
    Repr rp = repr_of(c, id);
    const char *nv = nil_value(rp.as_ty);
    buf_printf(b, "%s; })", nv ? nv : default_value(rp.as_ty));
  }
  return 1;
}

/* Kernel#display (to_s with no newline, answering nil), and instance_variable_defined? on a statically typed object, answered from its layout */
int emit_call_display_ivar_arms(Compiler *c, int id, Buf *b, const NodeTable *nt, const char *name, int recv, int argc, const int *argv, TyKind rt) {
  enum { DIM_NONE = 0, DIM_DISPLAY, DIM_IVAR_DEFINED_P };
  static const ObjNameOp dim_ops[] = {
    {"display",                    DIM_DISPLAY},
    {"instance_variable_defined?", DIM_IVAR_DEFINED_P},
  };
  if (recv < 0) return 0;
  uint8_t dim = OBJ_NAME_OP(dim_ops, name);
  /* Kernel#display prints to_s with no newline, returns nil */
  if (dim == DIM_DISPLAY && argc == 0 &&
      /* the class's own `display`, a generated reader (#4190) or a def,
         owns the name, as in CRuby */
      !(ty_is_object(repr_as_ty(c, recv)) &&
        (call_answers(c, -1, ty_object_class(repr_as_ty(c, recv)), name, 0, NULL))) &&
      !(repr_as_ty(c, recv) == TY_POLY && an_user_defines_method(c, name))) {
    /* Struct#to_s IS inspect in CRuby ("#<struct Point x=1, y=2>"); the
       boxed sp_poly_to_s default would print the bare-object form */
    TyKind drt2 = repr_as_ty(c, recv);
    if (ty_is_object(drt2) && c->classes[ty_object_class(drt2)].is_struct &&
        cplan_implied_target(c, id, recv, ty_object_class(drt2), "to_s", 0, NULL) < 0 &&
        cplan_implied_target(c, id, recv, ty_object_class(drt2), "inspect", 0, NULL) < 0) {
      Buf obj = expr_buf(c, recv);
      buf_puts(b, "((void)sp_print_str_bin(");
      emit_obj_display(c, recv, ty_object_class(drt2), DISPLAY_TO_S, obj.p, b);
      buf_puts(b, "))");
      free(obj.p);
      return 1;
    }
    buf_puts(b, "((void)sp_print_str_bin(sp_poly_to_s(");
    emit_boxed(c, recv, b);
    buf_puts(b, ")))");
    return 1;
  }
  if ((ty_builtin_ivar_less(rt) || is_bivar_access(name)) && cplan_core_method(c, id, CORE_OBJECT, name) < 0 &&
      emit_builtin_op(c, id, recv, BOP_IVAR_LESS, name, b)) return 1;
  if (rt == TY_EXCEPTION && emit_exc_ivar_call(c, id, name, recv, b)) return 1;
  /* instance_variable_defined?(:@x / '@x') on a statically-typed object:
     the layout answers at compile time */
  if (dim == DIM_IVAR_DEFINED_P && argc == 1 &&
      ty_is_object(rt) && !comp_call_reaches_own(c, id, ty_object_class(rt), name) && nt_type(nt, argv[0]) &&
      (nt_kind(nt, argv[0]) == NK_SymbolNode || nt_kind(nt, argv[0]) == NK_StringNode)) {
    const char *ivn = nt_kind(nt, argv[0]) == NK_SymbolNode
                        ? nt_str(nt, argv[0], "value") : nt_str(nt, argv[0], "content");
    int dcid = ty_object_class(rt);
    /* a name that is no ivar name raises, the receiver evaluated first */
    if (!ivar_name_ok(ivn)) {
      emit_ivar_bad_name_call(c, recv, argv, 1, ivn, "(sp_bool)0", b);
      return 1;
    }
    /* (an object's own: a class-level ivar is the class object's) */
    HolderRef dh;
    int div = holder_ivar_slot(c, dcid, ivn, IVS_INST, &dh) ? dh.idx : -1;
    /* (a Struct member is no ivar, #2849) */
    int have = div >= 0 && !(c->classes[dcid].is_struct && div < c->classes[dcid].nmembers);
    /* one nothing has set yet is not defined (ivar_set_kind) */
    if (have && ((ivar_set_kind(c, dcid, ivn) & 1) || poly_ivar_unset_marked(c, dcid, div))) {
      int tro = ++g_tmp;
      char ex[160], tb[256];
      /* (a value-type object is held by value, but its initialize takes self as a pointer) */
      int vo = comp_ty_value_obj(c, rt);
      if (vo && nt_kind(nt, recv) == NK_SelfNode && repr_scope_abi(c, comp_scope_of(c, id)->idx).self_kind != SA_SELF_VOBJ) vo = 0;
      snprintf(ex, sizeof ex, vo ? "_t%d.iv_%s" : "_t%d->iv_%s", tro, iv_c(ivn + 1));
      buf_printf(b, "({ sp_%s %s_t%d = ", c->classes[dcid].c_name, vo ? "" : "*", tro); emit_expr(c, recv, b);
      buf_printf(b, "; (sp_bool)%s; })", ivar_set_test(c, dcid, ivn, ex, tb, sizeof tb));
      return 1;
    }
/* a name a class under it declares: the object's class answers */
if (!have && !comp_ty_value_obj(c, rt) && ivar_sub_declares(c, dcid, ivn))
  return emit_object_ivar_defined_computed(c, recv, dcid, argv[0], b);
/* a name the class does not declare: in the object's table, where a
   computed instance_variable_set may have put it (#8219) */
if (!have && c->classes[dcid].computed_ivar_set && !comp_ty_value_obj(c, rt)) {
      buf_printf(b, "sp_bivar_defined_p((const void *)("); emit_expr(c, recv, b);
      buf_printf(b, "), sp_sym_intern(\"%s\"))", c_lit_text(ivn));
      return 1;
    }
    buf_puts(b, "((void)("); emit_expr_for_effect(c, recv, b); buf_printf(b, "), %d)", have);
    return 1;
  }
  return 0;
}

/* The statements that put the names of the ivars of class k's object obj
   that are assigned into the Array arr (made here when create), in the
   order the class lists them: its rank order, or its static order. */
static void ivar_list_fill_impl(Compiler *c, int k, const char *obj, const char *arr, int create, int with_dyn, Buf *b) {
  ClassInfo *ivc = &c->classes[k];
  if (create) buf_printf(b, " %s = sp_PolyArray_new();", arr);
  /* a ranked class lists them in the order they were first assigned */
  int ranked = (ivar_order(c, k) == IVAR_ORD_RANKS);
  if (ranked) {
    buf_puts(b, " ");
    emit_ivar_order_open(c, k, obj, b);
  }
  int nord, *ord = ivar_listing_order_new(c, k, &nord);
  /* Data/Struct members are NOT @-instance variables in CRuby (#2849) */
  for (int jj = ivc->is_struct ? ivc->nmembers : 0; jj < nord; jj++) {
    int ji = ord[jj];
    if (ivar_compiler_private(ivc->ivars[ji])) {   /* (the compiler's own, which no list shows) */
      if (ranked) buf_printf(b, "case %d: break; ", jj);
      continue;
    }
    char ex[200], tb[300];
    snprintf(ex, sizeof ex, "%s->iv_%s", obj, iv_c(ivc->ivars[ji] + 1));
    const char *set = ranked ? NULL : ivar_set_test(c, k, ivc->ivars[ji], ex, tb, sizeof tb);
    if (ranked) buf_printf(b, "case %d:", jj);
    if (set) buf_printf(b, " if %s", set);
    buf_printf(b, " sp_PolyArray_push(%s, sp_box_sym(sp_sym_intern(\"%s\")));", arr, c_lit_text(ivc->ivars[ji]));
    if (ranked) buf_puts(b, " break; ");
  }
  free(ord);
  if (ranked) emit_ivar_order_close(b);
  /* and the names a computed instance_variable_set put in its table (#8219) */
  if (with_dyn && ivc->computed_ivar_set && !ivc->is_value_type)
    buf_printf(b, " sp_bivar_names_into(%s, (const void *)%s);", arr, obj);
}
void emit_ivar_list_fill(Compiler *c, int k, const char *obj, const char *arr, int create, Buf *b) {
  ivar_list_fill_impl(c, k, obj, arr, create, 1, b);
}
/* ...the declared ones alone: what sp_bivar_nstatic counts to place a new computed name among them */
void emit_ivar_list_fill_declared(Compiler *c, int k, const char *obj, const char *arr, int create, Buf *b) {
  ivar_list_fill_impl(c, k, obj, arr, create, 0, b);
}

/* A receiver typed as class cid may be an instance of a class below it, which
   lists its own ivars, in an order of its own: does one below list more of
   them than cid, or those of cid's in another order (a rank-ordered family
   lists by rank in every class)? A `K.new` is an instance of K itself. */
static int ivar_list_mixed(Compiler *c, int recv, int cid) {
  ClassInfo *ci = &c->classes[cid];
  if (ci->is_value_type || ci->is_struct) return 0;
  if (recv >= 0 && nt_kind(c->nt, recv) == NK_CallNode && nt_name_is(c->nt, recv, SYM_NEW)) {
    int r = nt_ref(c->nt, recv, "receiver");
    if (r >= 0 && nt_kind(c->nt, r) == NK_ConstantReadNode && const_node_class_index(c, r) == cid &&
        cplan_user_new(c, recv, cid) < 0) return 0;
  }
  int ranked = (ivar_order(c, cid) == IVAR_ORD_RANKS);
  int nbase, *base = ivar_listing_order_new(c, cid, &nbase), mixed = 0;
  for (int d = 0; d < c->nclasses && !mixed; d++) {
    if (d == cid || !is_descendant(c, d, cid) || !c->classes[d].instantiated) continue;
    if (comp_inst_ivar_count(&c->classes[d]) != nbase) { mixed = 1; break; }
    if (ranked) continue;
    int nod, *od = ivar_listing_order_new(c, d, &nod);
    for (int i = 0; i < nbase && !mixed; i++) mixed = base[i] != od[i];
    free(od);
  }
  free(base);
  return mixed;
}

/* The class id the exception that the C pointer text `p` holds is of
   (sp_exc_user_cls_id): an exception's cls_id field is not its class's. */
void emit_exc_user_cls_id(const char *p, Buf *b) {
  buf_printf(b, "sp_exc_user_cls_id(sp_box_obj((void *)%s, SP_BUILTIN_EXCEPTION))", p);
}

/* A presence test or dynamic ivar lookup reads the receiver after allocating
   the result Array, so a heap receiver stays rooted across that allocation. */
int emit_object_ivar_list(Compiler *c, int recv, int ivcid, Buf *b) {
  ClassInfo *ivc = &c->classes[ivcid];
  int tia = ++g_tmp;
  /* an ivar nothing has set yet is not listed (ivar_set_kind): its
     slot is read off the receiver, held once */
  int any1 = 0;
  for (int ji = ivc->is_struct ? ivc->nmembers : 0; ji < ivc->nivars; ji++) {
    if (!comp_ivar_on(ivc, ji, IVS_INST)) continue;
    int kind = ivar_set_kind(c, ivcid, ivc->ivars[ji]);
    any1 |= (kind & 1) || poly_ivar_unset_marked(c, ivcid, ji);
  }
  int ranked = (ivar_order(c, ivcid) == IVAR_ORD_RANKS);
  if (ranked) any1 = 1;
  /* a computed instance_variable_set can reach the class: the names in the
     object's table follow its declared ones (#8219) */
  int tbl = ivc->computed_ivar_set && !ivc->is_value_type;
  int tro = any1 || tbl ? ++g_tmp : -1;
  /* A class below lists in an order of its own: the object's class decides */
  if (ivar_list_mixed(c, recv, ivcid)) {
    tro = ++g_tmp;
    /* the class is read before the Array is allocated; the object only after,
       so it is rooted only if an arm tests the assignment of an ivar */
    int reads = 0;
    for (int d = 0; d < c->nclasses; d++) {
      if (d != ivcid && (!is_descendant(c, d, ivcid) || !c->classes[d].instantiated)) continue;
      reads |= (ivar_order(c, d) == IVAR_ORD_RANKS) | c->classes[d].computed_ivar_set;
      for (int j = 0; j < c->classes[d].nivars; j++)
        if (comp_ivar_on(&c->classes[d], j, IVS_INST))
          reads |= (ivar_set_kind(c, d, c->classes[d].ivars[j]) & 1) || poly_ivar_unset_marked(c, d, j);
    }
    buf_printf(b, "({ sp_%s *_t%d = ", ivc->c_name, tro); emit_expr(c, recv, b);
    /* (an exception's own class is the one its name keys to) */
    if (class_is_exc_subclass(c, ivcid))
      { char xp[24]; snprintf(xp, sizeof xp, "_t%d", tro);
        buf_printf(b, "; int _t%dc = ", tro); emit_exc_user_cls_id(xp, b); buf_puts(b, ";"); }
    else buf_printf(b, "; int _t%dc = _t%d->cls_id;", tro, tro);
    if (reads) buf_printf(b, " SP_GC_ROOT(_t%d);", tro);
    buf_printf(b, " sp_PolyArray *_t%d = sp_PolyArray_new(); SP_GC_ROOT(_t%d); switch (_t%dc) {", tia, tia, tro);
    char an[32]; snprintf(an, sizeof an, "_t%d", tia);
    for (int d = 0; d < c->nclasses; d++) {
      if (d != ivcid && (!is_descendant(c, d, ivcid) || !c->classes[d].instantiated)) continue;
      char ob[64]; snprintf(ob, sizeof ob, "((sp_%s *)_t%d)", c->classes[d].c_name, tro);
      buf_printf(b, d == ivcid ? " default:" : " case %d:", d);
      emit_ivar_list_fill(c, d, ob, an, 0, b);
      buf_puts(b, " break;");
    }
    buf_printf(b, " } _t%d; })", tia);
    return 1;
  }
  /* A by-value object's tests read a local copy; self is one only outside
     initialize, where it is passed by address. */
  int self_ptr = recv >= 0 && nt_kind(c->nt, recv) == NK_SelfNode && g_cg.self.self_deref && !strcmp(g_cg.self.self_deref, "->");
  if (any1 && ivc->is_value_type && !self_ptr) {
    buf_printf(b, "({ sp_%s _t%dv = ", ivc->c_name, tro); emit_expr(c, recv, b);
    buf_printf(b, "; sp_%s *_t%d = &_t%dv;", ivc->c_name, tro, tro);
  }
  else if (any1 || tbl) { buf_printf(b, "({ sp_%s *_t%d = ", ivc->c_name, tro); emit_expr(c, recv, b); buf_puts(b, ";"); }
  else { buf_printf(b, "({ (void)("); emit_expr_for_effect(c, recv, b); buf_puts(b, ");"); }
  if ((any1 || tbl) && !ivc->is_value_type) buf_printf(b, " SP_GC_ROOT(_t%d);", tro);
  buf_puts(b, " "); emit_root_new(b, "sp_PolyArray", tia, " ");
  /* a ranked class lists them in the order they were first assigned */
  if (ranked) {
    char ob[32]; snprintf(ob, sizeof ob, "_t%d", tro);
    emit_ivar_order_open(c, ivcid, ob, b);
  }
  int nord, *ord = ivar_listing_order_new(c, ivcid, &nord);
  /* Data/Struct members are NOT @-instance variables in CRuby (#2849) */
  for (int jj = ivc->is_struct ? ivc->nmembers : 0; jj < nord; jj++) {
    int ji = ord[jj];
    if (ivar_compiler_private(ivc->ivars[ji])) {   /* (the compiler's own, which no list shows) */
      if (ranked) buf_printf(b, "case %d: break; ", jj);
      continue;
    }
    char ex[160], tb[256];
    snprintf(ex, sizeof ex, "_t%d->iv_%s", tro, iv_c(ivc->ivars[ji] + 1));
    const char *set = any1 && !ranked ? ivar_set_test(c, ivcid, ivc->ivars[ji], ex, tb, sizeof tb) : NULL;
    if (ranked) buf_printf(b, "case %d: ", jj);
    if (set) buf_printf(b, "if %s ", set);
    buf_printf(b, "sp_PolyArray_push(_t%d, sp_box_sym(sp_sym_intern(\"%s\"))); ", tia, c_lit_text(ivc->ivars[ji]));
    if (ranked) buf_puts(b, "break; ");
  }
  free(ord);
  if (ranked) { emit_ivar_order_close(b); buf_puts(b, " "); }
  if (tbl) buf_printf(b, "sp_bivar_names_into(_t%d, (const void *)_t%d); ", tia, tro);
  buf_printf(b, "_t%d; })", tia);
  return 1;
}

/* remove_instance_variable(:@x) of a layout slot, on a receiver of class
   cid: the value it held. Where presence is known (ivar_set_kind 1 or 3)
   an ivar never assigned raises NameError, as CRuby's does, and the
   removed one reads nil and unassigned after; elsewhere the slot cannot be
   undefined and keeps its value. An Integer or Float field with a nil byte
   answers its value with its nil (as node id's form takes it), and a
   removal sets the byte. */
static void ivar_remove_oint_result(Compiler *c, int id, TyKind t, int tv, Buf *b) {
  if (id >= 0 && repr_of(c, id).kind == RK_BOXED) buf_printf(b, "%s(_t%d); })", oint_box(t), tv);
  else if (id >= 0 && repr_opt_producer(c, id)) buf_printf(b, "_t%d; })", tv);
  else buf_printf(b, "%s(_t%d); })", oint_arg(t), tv);
}
/* (the receiver is node recv, or with `held` the C pointer text of one a
   poly arm already holds) */
static void ivar_remove_recv(Compiler *c, int recv, const char *held, Buf *b) {
  if (held) buf_puts(b, held); else emit_expr(c, recv, b);
}
void emit_object_ivar_remove(Compiler *c, int id, int recv, const char *held, TyKind rt, int cid, const char *sym, Buf *b) {
  int val = comp_ty_value_obj(c, rt);
  int kind = val ? 2 : ivar_set_kind(c, cid, sym);
  HolderRef h;
  int iv = holder_ivar_named(c, cid, sym, IVS_INST | IVS_CLASS, &h) ? h.idx : -1;
  TyKind t = h.r.as_ty;
  int t_h = h.r.handle;
  int nb = !val && oint_kind(t) && ivar_has_nilbit(c, cid, iv);
  if (kind != 1 && kind != 3) {
    if (nb) {
      int to = ++g_tmp, tv = ++g_tmp;
      char objp[40]; snprintf(objp, sizeof objp, "_t%d->", to);
      char bt[320]; ivar_nilbit_test(c, cid, iv, objp, bt, sizeof bt);
      buf_printf(b, "({ sp_%s *_t%d = ", c->classes[cid].c_name, to); ivar_remove_recv(c, recv, held, b);
      buf_printf(b, "; %s _t%d = ((%s){ _t%d->iv_%s, (%s) != 0 }); ", oint_ctype(t), tv, oint_ctype(t), to, iv_c(sym + 1), bt);
      ivar_remove_oint_result(c, id, t, tv, b);
      return;
    }
    buf_puts(b, "("); ivar_remove_recv(c, recv, held, b);
    buf_printf(b, ")%siv_%s", val ? "." : "->", iv_c(sym + 1));
    return;
  }
  const char *nilv = nil_value(t) ? nil_value(t) : default_value_from_compiler(c, t);
  int tr = ++g_tmp, tv = ++g_tmp;
  char obj[32], ex[160], tb[256];
  snprintf(obj, sizeof obj, "_t%d", tr);
  snprintf(ex, sizeof ex, "_t%d->iv_%s", tr, iv_c(sym + 1));
  buf_printf(b, "({ sp_%s *_t%d = ", c->classes[cid].c_name, tr); ivar_remove_recv(c, recv, held, b); buf_puts(b, "; ");
  emit_frozen_obj_guard(c, cid, obj, b);
  buf_printf(b, "if (!%s) sp_ivar_not_defined(sp_sym_intern(\"%s\"), ", ivar_set_test(c, cid, sym, ex, tb, sizeof tb), c_lit_text(sym));
  emit_held_obj_box(c, cid, obj, b);
  buf_puts(b, "); ");
  if (nb) {
    char objp[40]; snprintf(objp, sizeof objp, "_t%d->", tr);
    char bt[320], bs[320];
    ivar_nilbit_test(c, cid, iv, objp, bt, sizeof bt);
    ivar_nilbit_set(c, cid, iv, objp, bs, sizeof bs);
    buf_printf(b, "%s _t%d = ((%s){ %s, (%s) != 0 }); %s = 0; %s; ", oint_ctype(t), tv, oint_ctype(t), ex, bt, ex, bs);
  }
  else {
    emit_repr_ctype(c, repr_rendered(c, t, t_h), b);
    buf_printf(b, " _t%d = %s; SP_GC_STORE_STATIC(%s, (%s)); ", tv, ex, ex, nilv);
  }
  if (kind == 3) buf_printf(b, "_t%d->_sp_set_%s = FALSE; ", tr, iv_c(sym + 1));
  if (nb) ivar_remove_oint_result(c, id, t, tv, b);
  else buf_printf(b, "_t%d; })", tv);
}

static void emit_ivar_id_cell(Compiler *c, const LocalVar *g, Buf *b) {
  buf_printf(b, repr_of_slot(c, g).kind == RK_BOXED ? "gv_%s = sp_box_int(1LL); " : "gv_%s = 1LL; ", g->name);
}

/* CRuby interns a valid name after evaluating both arguments, before
   checking whether the receiver accepts the write. */
void emit_ivar_set_id(Compiler *c, int id, Buf *b) {
  const LocalVar *g = cplan_ivar_id_write(c, id);
  if (g) emit_ivar_id_cell(c, g, b);
}

/* Compare the validated name without interning the other candidates. */
void emit_computed_ivar_ids(Compiler *c, const char *syv, Buf *b) {
  int cursor = 0;
  const char *name;
  const LocalVar *g;
  while ((g = cplan_next_computed_ivar_id(c, &cursor, &name))) {
    buf_printf(b, "if (!strcmp(sp_sym_to_s(%s), \"", syv);
    emit_c_escaped_n(b, name, strlen(name));
    buf_puts(b, "\")) ");
    emit_ivar_id_cell(c, g, b);
  }
}

static int emit_data_ivar_set(Compiler *c, int id, int recv, int value, int cid, Buf *b) {
  const char *dn = class_ruby_name(c, cid) ? class_ruby_name(c, cid) : c->classes[cid].name;
  int td = ++g_tmp;
  buf_puts(b, "({ "); td = hold_operand(c, recv, TY_POLY, 1, td, 1, " ", b);
  buf_puts(b, "(void)(");
  emit_boxed(c, value, b);
  buf_puts(b, "); ");
  emit_ivar_set_id(c, id, b);
  buf_printf(b, "sp_raise_frozen_obj(_t%d, (&(\"\\xff\" \"can't modify frozen %s\")[1])); ", td, dn);
  Repr rp = repr_of(c, id);
  TyKind rt9 = rp.as_ty;
  buf_printf(b, "%s; })", rp.kind == RK_BOXED || rp.kind == RK_NONE ? "sp_box_nil()" : default_value(rt9));
  return 1;
}

/* The value of an instance_variable_set into a shared String handle slot:
   the handle the store made, which a dropped value or
   one taken as the handle uses as it is. A call whose value is asked as a
   String reads it instead; the handle written where a const char * was
   expected printed garbage. */
static int ivar_set_slot_read(Compiler *c, int id, TyKind mt) {
  if (!repr_storage_is_handle(mt)) return 0;
  Repr rp = repr_of(c, id);
  return rp.as_ty == TY_STRING && rp.kind != RK_BOXED && !comp_value_dropped(c, id);
}

/* The receiver of an instance_variable_set, taken into `_t<t>` before the
   value is built: building it can collect, so a receiver nothing else holds
   (`(a || b)`, a `case`, a call the operand order did not bind) is rooted.
   A local, an ivar and self (`held`) are held where they live -- the
   operand order binds one that a later operand can reassign. The
   shared receiver helper checks ownership of any bound read. */
static void emit_ivar_set_recv(Compiler *c, int recv, int cid, int t, int held, Buf *b) {
  if (held) { emit_expr(c, recv, b); buf_puts(b, "; "); }
  else emit_recv_rooted(c, recv, t, ty_object(cid), b);
}

/* Hold the receiver and value before the frozen check and write.
   Reflection-only slots also keep an assigned bit beside their value. */
static void emit_reflect_ivar_set(Compiler *c, int id, int recv, int value, int cid,
                                  const char *sym, TyKind mt, int is_val, int ptr_self, Buf *b) {
  int tr = ++g_tmp, tv = ++g_tmp;
  buf_printf(b, "({ sp_%s *_t%d = ", c->classes[cid].c_name, tr);
  /* (a value object lives on the stack, behind a pointer in its initialize: never rooted) */
  if (is_val && !ptr_self) buf_puts(b, "&(");
  emit_expr(c, recv, b);
  if (is_val && !ptr_self) buf_puts(b, ")");
  buf_puts(b, "; ");
  if (!is_val) buf_printf(b, "SP_GC_ROOT(_t%d); ", tr);
  /* a number field with a nil bit takes the value with its nil */
  HolderRef h;
  int iv = holder_ivar_named(c, cid, sym, IVS_INST | IVS_CLASS, &h) ? h.idx : -1;
  int nb = oint_kind(mt) && iv >= 0 && ivar_has_nilbit(c, cid, iv);
  int mt_h = repr_storage_is_handle(mt);
  if (nb) buf_printf(b, "%s _t%d = ", oint_ctype(mt), tv); else { emit_storage_ctype(c, mt, b); buf_printf(b, " _t%d = ", tv); }
  if (nb) emit_oint_expr(c, value, mt, b);
  else if (mt_h) {
    /* Run the value's prelude after holding the write receiver. */
    Buf rhs = {0}, pre = {0}, *outer_pre = g_pre;
    g_pre = &pre;
    emit_strbuf_value(c, value, &rhs);
    g_pre = outer_pre;
    if (pre.len) buf_printf(b, "({ %s%s; })", pre.p, rhs.p);
    else buf_puts(b, rhs.p);
    free(rhs.p);
    free(pre.p);
  }
  else if (emit_array_into_poly_slot(c, mt, value, b)) { }
  else emit_coerce(c, value, mt, CO_HOLD, "an instance variable write", b);
  buf_puts(b, "; ");
  char obj[32], val[32];
  snprintf(obj, sizeof obj, "_t%d", tr);
  snprintf(val, sizeof val, "_t%d", tv);
  emit_gc_root_var_h(c, mt, mt_h, val, b);
  emit_ivar_set_id(c, id, b);
  emit_frozen_obj_guard(c, cid, obj, b);
  char mk[300];
  const char *mark = ivar_set_mark(c, cid, sym, obj, "->", mk, sizeof mk);
  if (nb) {
    char objp[40]; snprintf(objp, sizeof objp, "%s->", obj);
    /* the helper answers the value and keeps the bit; the field takes it */
    buf_printf(b, "%s->iv_%s = ", obj, iv_c(sym + 1));
    emit_ivar_text_nilbit(c, cid, iv, objp, val, b);
    buf_printf(b, "; %s ", mark ? mark : "");
  }
  else buf_printf(b, "%s->iv_%s = %s; %s ", obj, iv_c(sym + 1), val, mark ? mark : "");
  Repr rp = repr_of(c, id);
  /* the call answers the value: with its nil where the consumer takes the
     oint, boxed with it, or unwrapped */
  if (nb && rp.kind == RK_BOXED) buf_printf(b, "%s(%s)", oint_box(mt), val);
  else if (nb) { oint_open(c, id, mt, b); buf_puts(b, val); oint_close(c, id, b); }
  else if (ivar_set_slot_read(c, id, mt)) emit_strbuf_node_read(c, id, val, b);
  else if (mt_h && rp.as_ty == TY_STRING && rp.kind != RK_BOXED) buf_puts(b, val);
  /* (a statement's value nobody reads: no conversion into the call's type) */
  else if (view_discarded(c, id)) buf_puts(b, "0");
  else emit_text_conversion(c, id, repr_rendered(c, mt, mt_h), repr_rendered(c, rp.as_ty, 0), CO_HOLD, val, "an instance variable write result", b);
  buf_puts(b, "; })");
}

/* After a store into a number field with a nil bit (objp: the receiver
   text up to the field): the call's value is the field read back with its
   bit, boxed or as the oint, or the field for a plain consumer (a discarded
   value must not raise on the nil it stored); closes the
   statement expression. */
static void emit_nilbit_store_answer(Compiler *c, int id, int cid, int iv, const char *objp, Buf *b) {
  TyKind t = c->classes[cid].ivar_types[iv];
  char bt[320]; ivar_nilbit_test(c, cid, iv, objp, bt, sizeof bt);
  char ov[800]; snprintf(ov, sizeof ov, "((%s) ? %s : %s(%siv_%s))", bt, oint_nil(t), oint_of(t), objp,
                         iv_c(c->classes[cid].ivars[iv] + 1));
  buf_puts(b, "; ");
  if (repr_of(c, id).kind == RK_BOXED) buf_printf(b, "%s(%s)", oint_box(t), ov);
  else if (repr_opt_producer(c, id)) buf_puts(b, ov);
  else buf_printf(b, "%siv_%s", objp, iv_c(c->classes[cid].ivars[iv] + 1));   /* a plain consumer (or none) */
  buf_puts(b, "; })");
}

/* Literal ivar access depends on the class layout and member boundary,
   not just the receiver kind and argument kinds of a builtin row. */
/* Does a class under cid whose instances cid's methods can hold
   (ivar_name_sub_reach) declare the ivar `sym`, which cid's layout lacks?
   A literal-name reflection on a cid-typed receiver then asks the object's
   own class, as the computed name's does: the subclass's field holds what
   its `@x =`, or a computed instance_variable_set, wrote. */
static int ivar_sub_declares(Compiler *c, int cid, const char *sym) {
  for (int k = 0; k < c->nclasses; k++) {
    if (!ivar_name_sub_reach(c, k, cid)) continue;
    ClassInfo *ck = &c->classes[k];
    HolderRef h;
    if (holder_ivar_slot(c, k, sym, IVS_INST, &h) && !(ck->is_struct && h.idx < ck->nmembers))
      return 1;
  }
  return 0;
}

int emit_object_ivar_call(Compiler *c, int id, const char *name, int recv, TyKind rt,
                          int cid, int argc, const int *argv, Buf *b) {
  enum { IVC_NONE = 0, IVC_GET, IVC_SET, IVC_DEFINED_P };
  static const ObjNameOp ivc_ops[] = {
    {"instance_variable_get",      IVC_GET},
    {"instance_variable_set",      IVC_SET},
    {"instance_variable_defined?", IVC_DEFINED_P},
  };
  const NodeTable *nt = c->nt;
  uint8_t op = OBJ_NAME_OP(ivc_ops, name);
  if (!op) return 0;
  refuse_from_plan(c, id, CRF_CALL_SHAPE, "refuse-call-shape");
  if ((op == IVC_GET || op == IVC_SET) &&
      argc >= 1 && nt_type(nt, argv[0]) &&
      (nt_kind(nt, argv[0]) == NK_SymbolNode || nt_kind(nt, argv[0]) == NK_StringNode)) {
    NodeKind a0k = nt_kind(nt, argv[0]);
    const char *sym = a0k == NK_SymbolNode
                        ? nt_str(nt, argv[0], "value") : nt_str(nt, argv[0], "content");
    int is_set = (op == IVC_SET);
    int is_val = repr_of(c, recv).kind == RK_VOBJ;
    NodeKind rk = nt_kind(nt, recv);
    /* (a value object's self where the method takes it by pointer, as its initialize does: the field access a
       plain `@x = v` writes through g_self_deref; still a value object, so never rooted) */
    int ptr_self = is_val && (recv < 0 || rk == NK_SelfNode) && g_cg.self.self_deref && sp_streq(g_cg.self.self_deref, "->");
    int recv_lvalue = (rk == NK_LocalVariableReadNode ||
                              rk == NK_InstanceVariableReadNode || rk == NK_SelfNode);
    /* A name that is no ivar name (`"bad"`, `:@1`) raises NameError at
       run time, after the receiver and a set's value are evaluated. */
    if (!ivar_name_ok(sym)) {
      /* (a set keeps its value's type: `@1` reads as a slot to the analysis) */
      emit_ivar_bad_name_call(c, recv, argv, is_set && argc >= 2 ? 2 : 1, sym, ivar_raise_tail(c, id), b);
      return 1;
    }
    if (is_set && c->classes[cid].is_data) return emit_data_ivar_set(c, id, recv, argv[1], cid, b);
    int mi = -1;
    /* Data/Struct members live in the layout but are NOT @-instance
       variables in CRuby: a get answers nil, not the member (#2849) */
    for (int i = c->classes[cid].is_struct ? c->classes[cid].nmembers : 0; i < c->classes[cid].nivars; i++)
      if (comp_ivar_on(&c->classes[cid], i, IVS_INST) && sp_streq(c->classes[cid].ivars[i], sym)) { mi = i; break; }
    if (mi >= 0) {
      TyKind mt = c->classes[cid].ivar_types[mi];
      int mt_h = repr_storage_is_handle(mt);
      const char *acc = is_val && !ptr_self ? "." : "->";
      if (is_set) {
        /* A frozen check and ID publication both need the value held
           before the store. Share reflection's operand ordering. */
        if (mt_h || ivar_set_kind(c, cid, sym) == 3 || (!is_val && c->classes[cid].freeze_observed) ||
            cplan_ivar_id_write(c, id)) {
          emit_reflect_ivar_set(c, id, recv, argv[1], cid, sym, mt, is_val, ptr_self, b);
          return 1;
        }
        if (oint_kind(mt) && ivar_has_nilbit(c, cid, mi) && (!is_val || ptr_self)) {
          /* the bit beside the field: the receiver held in a temp for the
             two writes, rooted unless held as for the plain store (a value
             object's self, on the stack, never) */
          int tfo = ++g_tmp;
          buf_printf(b, "({ sp_%s *_t%d = ", c->classes[cid].c_name, tfo);
          emit_ivar_set_recv(c, recv, cid, tfo, recv_lvalue || ptr_self, b);
          buf_printf(b, "char objp_unused_%d = 0; (void)objp_unused_%d; ", tfo, tfo);
          char objp[40]; snprintf(objp, sizeof objp, "_t%d->", tfo);
          buf_printf(b, "%siv_%s = ", objp, iv_c(c->classes[cid].ivars[mi] + 1));
          emit_ivar_value_nilbit(c, cid, mi, objp, argv[1], b);
          emit_nilbit_store_answer(c, id, cid, mi, objp, b);
          return 1;
        }
        /* The receiver is taken into a temp first (emit_ivar_set_recv) and
           the store is a statement of its own, with the slot read after it
           as the call's value: the
           write-barrier pass puts a statement's barrier after the value is
           built, while an assignment inside an expression takes a wrapper
           that can run the barrier first. A receiver held already keeps
           the expression where no barrier is at stake: a value object, a
           slot that holds no reference, or a dropped value, whose
           parenthesised statement takes its barrier after the value. */
        int held = recv_lvalue || arg_ran_first(recv, 0);
        int ref_slot = needs_root(mt) || mt == TY_STR_RANGE;
        int stmt = !is_val && (!held || (ref_slot && !comp_value_dropped(c, id)));
        Buf lhs; memset(&lhs, 0, sizeof lhs);
        if (stmt) {
          int trp = ++g_tmp;
          buf_printf(b, "({ sp_%s *_t%d = ", c->classes[cid].c_name, trp);
          emit_ivar_set_recv(c, recv, cid, trp, recv_lvalue, b);
          buf_printf(&lhs, "_t%d->iv_%s", trp, iv_c(sym + 1));
          buf_printf(b, "%s = ", lhs.p);
        }
        else {
          buf_puts(b, "(("); emit_expr(c, recv, b);
          buf_printf(b, ")%siv_%s = ", acc, iv_c(sym + 1));
        }
        if (mt == TY_POLY) emit_boxed(c, argv[1], b);
        else if (oint_kind(mt) && nt_kind(nt, argv[1]) == NK_NilNode) {
          /* nil into a plain Integer / Float field (no nil bit): the slot cannot hold it */
          buf_printf(b, "%s(%s)", oint_arg(mt), oint_nil(mt));
        }
        /* nil into a scalar slot is the nil it holds beside the value, not
           the zero value the literal emits as */
        else if (nt_kind(nt, argv[1]) == NK_NilNode && nil_value(mt)) buf_puts(b, nil_value(mt));
        /* a typed array into the general Array slot, rebuilt as an
           `@x = v` write does */
        else if (emit_array_into_poly_slot(c, mt, argv[1], b)) { }
        else emit_coerce(c, argv[1], mt, CO_HOLD, "an instance variable write", b);
        if (stmt) buf_printf(b, "; %s; })", lhs.p);
        else buf_puts(b, ")");
        free(lhs.p);
      }
      else if (mt_h && native_handle_wanted(c, id)) {
        /* the caller asked for the HANDLE (a demand, or the read marked as
           the handle itself), not a reading of it. The out-of-line reader
           answers the same way for the same demand;
           inlined, it copied regardless, so `obj.reader.equal?(x)` compared
           two fresh copies and answered false for one object (#4363). */
        buf_puts(b, "("); emit_expr(c, recv, b);
        buf_printf(b, ")%siv_%s", acc, iv_c(sym + 1));
      }
      else if (mt_h) {
        /* a shared-mutable slot reads out as a GC copy; the raw handle
           must not leak into a plain string context (#3227) */
        int tvG = ++g_tmp;
        buf_printf(b, "({ sp_String *_t%d = (", tvG);
        emit_expr(c, recv, b);
        buf_printf(b, ")%siv_%s; sp_strbuf_read(_t%d); })", acc, iv_c(sym + 1), tvG);
      }
      /* a number field with a nil bit reads with it: the oint where the
         call's consumer takes one, boxed nil, or unwrapped */
      else if (oint_kind(mt) && ivar_has_nilbit(c, cid, mi)) {
        int tg = ++g_tmp;
        char objp[48]; snprintf(objp, sizeof objp, "_t%d%s", tg, acc);
        char bit[400]; ivar_nilbit_test(c, cid, mi, objp, bit, sizeof bit);
        Repr rg = repr_of(c, id);
        buf_printf(b, "({ sp_%s %s_t%d = (", c->classes[cid].c_name, is_val ? "" : "*", tg);
        emit_expr(c, recv, b);
        buf_printf(b, "); %s _o%d = { %siv_%s, (%s) != 0 }; ", oint_ctype(mt), tg, objp, iv_c(sym + 1), bit);
        if (rg.kind == RK_BOXED) buf_printf(b, "%s(_o%d); })", oint_box(mt), tg);
        else { oint_open(c, id, mt, b); buf_printf(b, "_o%d", tg); oint_close(c, id, b); buf_puts(b, "; })"); }
      }
      else {
        buf_puts(b, "("); emit_expr(c, recv, b);
        buf_printf(b, ")%siv_%s", acc, iv_c(sym + 1));
      }
      return 1;
    }
    /* A valid `@`-name not in the layout: get reads as nil (CRuby returns nil
       for an unset ivar); set has no field to write under the fixed layout. */
    if (is_set) {
      /* an ivar of a Struct member's name, in the object's table */
      if (recv >= 0 && !is_val && c->classes[cid].is_struct && c->classes[cid].computed_ivar_set) {
        Repr rp = repr_of(c, id);
        int ts = ++g_tmp;
        char val[24]; snprintf(val, sizeof val, "_t%d", ts);
        buf_puts(b, "({ "); int tr = hold_operand(c, recv, TY_POLY, 1, ++g_tmp, 1, " ", b);
        buf_printf(b, "sp_RbVal %s = ", val); emit_boxed(c, argv[1], b);
        buf_printf(b, "; SP_GC_ROOT_RBVAL(%s); ", val);
        emit_ivar_set_id(c, id, b);
        buf_printf(b, "sp_bivar_set(_t%d, sp_sym_intern(\"%s\"), %s); ", tr, c_lit_text(sym), val);
        if (rp.kind == RK_BOXED || rp.kind == RK_NONE) buf_puts(b, val);
        else if (oint_kind(rp.as_ty)) { oint_open(c, id, rp.as_ty, b); buf_printf(b, "%s(%s)", oint_unbox(rp.as_ty), val); oint_close(c, id, b); }
        else emit_unbox_text(c, rp.as_ty, val, b);
        buf_puts(b, "; })");
        return 1;
      }
      /* refused above by CRF_CALL_SHAPE; never silently degrade to NoMethodError */
      fprintf(stderr, "spinel: internal error: CRF_CALL_SHAPE missed ivar refusal at node %d\n", id);
      abort();
    }
/* a name a class under it declares: the object's class answers */
if (recv >= 0 && !is_val && ivar_sub_declares(c, cid, sym))
  return emit_object_ivar_get_computed(c, id, NULL, recv, cid, argv[0], b);
/* unless a computed write may have put the name in the object's table (#8219) */
if (recv >= 0 && !is_val && c->classes[cid].computed_ivar_set) {
      int tg = ++g_tmp;
      char pv[24], ivn[24]; snprintf(pv, sizeof pv, "_t%d", tg); snprintf(ivn, sizeof ivn, "_ivg%d", tg);
      buf_printf(b, "({ sp_%s *%s = ", c->classes[cid].c_name, pv); emit_expr(c, recv, b);
      buf_printf(b, "; sp_RbVal %s = sp_bivar_get(", ivn); emit_boxed_text(c, ty_object(cid), pv, b);
      buf_printf(b, ", sp_sym_intern(\"%s\")); ", c_lit_text(sym));
      emit_ivar_reflect_answer(c, id, ivn, b);
      return 1;
    }
    if (recv >= 0) { buf_puts(b, "(("); emit_expr_for_effect(c, recv, b); buf_puts(b, "), sp_box_nil())"); }
    else buf_puts(b, "sp_box_nil()");
    return 1;
  }
  /* computed-name ivar reflection over the class's ivars and object table (#8219) */
  if (argc >= 1 && recv >= 0 && nt_ref(nt, id, "block") < 0 &&
      nt_kind(nt, argv[0]) != NK_SymbolNode && nt_kind(nt, argv[0]) != NK_StringNode &&
      !comp_call_reaches_own(c, id, cid, name)) {
    switch (op) {
    case IVC_GET:
      if (argc == 1) return emit_object_ivar_get_computed(c, id, NULL, recv, cid, argv[0], b);
      break;
    case IVC_DEFINED_P:
      if (argc == 1) return emit_object_ivar_defined_computed(c, recv, cid, argv[0], b);
      break;
    case IVC_SET:
      if (argc == 2) return emit_object_ivar_set_computed(c, id, recv, cid, argv[0], argv[1], b);
      break;
    }
  }
  return 0;
}
